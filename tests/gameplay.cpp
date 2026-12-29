#include "engine/game/Simulation.hpp"
#include "engine/physics/Physics.hpp"
#include "engine/scripting/Native.hpp"
#include "engine/scene/Files.hpp"
#include "engine/terrain/Terrain.hpp"

#include <AL/al.h>
#include <AL/alc.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <limits>
#include <random>
#include <sstream>
#include <sndfile.h>
#include <stdexcept>

namespace {
using namespace vaelith;

void check(bool condition, const char* message) {
    if (!condition)
        throw std::runtime_error(message);
}

bool near(float a, float b, float tolerance = 0.001f) {
    return std::abs(a - b) < tolerance;
}

struct Assets {
    fs::path root =
        fs::temp_directory_path() / ("vaelith-gameplay-" + std::to_string(std::random_device{}()));
    Assets() { check(fs::create_directory(root), "temporary assets directory"); }
    ~Assets() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
    void script(const std::string& path, const std::string& text) const { writeText(root / path, text); }
};

Entity& floor(Scene& scene) {
    auto& entity = scene.create("Floor");
    entity.collider = Collider{};
    entity.transform.position = {0, -0.5f, 0};
    entity.transform.scale = {80, 1, 80};
    return entity;
}

Entity& dynamic(Scene& scene, glm::vec3 position, ColliderType type = ColliderType::Box) {
    auto& entity = scene.create("Body");
    entity.body = Rigidbody{};
    entity.collider = Collider{type};
    entity.transform.position = position;
    return entity;
}

void tick(Simulation& game, int steps, Input input = {}) {
    for (int i = 0; i < steps; ++i)
        game.update(1.0f / 60, input);
}

void dynamics(const Assets& assets) {
    Scene scene;
    const auto& ground = floor(scene);
    auto& box = dynamic(scene, {-3, 4, 0});
    auto& ball = dynamic(scene, {0, 4, 0}, ColliderType::Sphere);
    auto& player = dynamic(scene, {3, 4, 0}, ColliderType::Capsule);
    player.collider->size = {0.8f, 1.8f, 0.8f};
    player.body->lockRotation = true;
    auto& falling = scene.create("No collider");
    falling.body = Rigidbody{};
    auto& moving = scene.create("Platform");
    moving.collider = Collider{};
    moving.body = Rigidbody{BodyType::Kinematic};
    moving.transform.position = {8, 4, 0};
    Simulation game;
    game.start(scene, assets.root);
    auto hit = game.raycast({0, 6, 0}, {0, -1, 0});
    check(hit && hit->id == ball.id && near(hit->point.y, 4.5f), "sphere ray hit");
    hit = game.raycast({0, 6, 0}, {0, -1, 0}, ball.id);
    check(hit && hit->id == ground.id && near(hit->normal.y, 1), "ignore ID and return normal");
    check(!game.raycast({0, 1, 0}, {0, 1, 0}), "empty ray");

    game.update(1.0f / 120, {});
    check(near(box.transform.position.y, 4), "fractional tick waits");
    game.update(1.0f / 120, {});
    check(near(box.body->velocity.y, -9.81f / 60), "one fixed step");
    game.pause(true);
    tick(game, 30);
    check(near(box.body->velocity.y, -9.81f / 60), "pause freezes simulation");
    game.pause(false);
    tick(game, 180);
    check(near(box.transform.position.y, 0.5f, 0.02f), "box stops at floor");
    check(near(ball.transform.position.y, 0.5f, 0.02f), "sphere stops at floor");
    check(near(player.transform.position.y, 0.9f, 0.02f), "capsule stops at floor");
    check(player.transform.rotation == glm::vec3(0), "rotation lock");
    check(falling.transform.position.y < -10, "body without a collider falls");
    check(near(moving.transform.position.y, 4), "kinematic body ignores gravity");
    moving.transform.position.x += 3;
    game.update(0, {});
    hit = game.raycast({11, 6, 0}, {11, 2, 0});
    check(hit && hit->id == moving.id, "kinematic transform synchronized before next fixed step");
    game.stop();
    check(!game.raycast({0, 1, 0}, {0, -1, 0}), "physics released");
}

void contacts(const Assets& assets) {
    Scene scene;
    auto& ground = floor(scene);
    ground.body = Rigidbody{BodyType::Static};
    ground.body->restitution = 1;
    auto& ball = dynamic(scene, {0, 2, 0}, ColliderType::Sphere);
    ball.body->restitution = 0.9f;
    auto& trigger = scene.create("Trigger");
    trigger.collider = Collider{};
    trigger.collider->trigger = true;
    trigger.transform.position = {0, 1, 0};
    trigger.collider->layer = 4;
    Physics physics(scene, assets.root);
    physics.sync();
    auto triggerHit = physics.raycast({0, 1.6f, 0}, {0, -1, 0}, ball.id, 4);
    check(triggerHit && triggerHit->id == trigger.id, "layer mask selects trigger");
    check(!physics.raycast({0, 1.6f, 0}, {0, -1, 0}, ball.id, 4, false), "ray excludes triggers");
    int enters = 0;
    bool bounced = false;
    for (int i = 0; i < 70; ++i) {
        for (auto event : physics.step(1.0f / 60))
            if (event.trigger && event.first == ball.id && event.second == trigger.id)
                ++enters;
        bounced |= ball.body->velocity.y > 2;
    }
    check(enters == 1, "trigger fires once through continuous overlap");
    check(bounced, "restitution bounces a falling sphere");
    scene.destroy(trigger.id);
    ball.body->restitution = 0;
    ball.body->velocity = {5, 0, 0};
    ball.transform.position.y = 0.5f;
    for (int i = 0; i < 60; ++i)
        physics.step(1.0f / 60);
    check(ball.body->velocity.x < 4.9f, "friction slows sliding");
    check(physics.grounded(ball.id), "ground normal detected");
    ball.collider->mask = 0;
    for (int i = 0; i < 60; ++i)
        physics.step(1.0f / 60);
    check(ball.transform.position.y < -2, "collision mask prevents contact");
    check(!physics.grounded(ball.id), "grounded resets after separation");
}

void terrain(const Assets& assets) {
    Scene scene;
    auto& ground = scene.create("Terrain");
    ground.terrain = Terrain{};
    ground.terrain->chunkSize = 8;
    ground.transform.position = {3, -2, 7};
    ground.transform.scale = {1, 2, 1};
    HeightField height(*ground.terrain, assets.root);
    const float expected = height.sample(-16, 3) * 2 - 2;
    auto& player = dynamic(scene, {-13, expected + 4, 10}, ColliderType::Capsule);
    player.body->lockRotation = true;
    Simulation game;
    game.start(scene, assets.root);
    const auto hit = game.raycast({-13, expected + 7, 10}, {-13, expected - 2, 10}, player.id);
    check(hit && hit->id == ground.id && near(hit->point.y, expected, 0.01f),
          "terrain vertex matches height function");
    tick(game, 120);
    check(player.transform.position.y > expected - 2, "player lands outside camera tiles");
    ground.terrain->height = 0;
    game.update(0, {});
    auto flat = game.raycast({3, 6, 7}, {3, -6, 7});
    check(flat && near(flat->point.y, -2), "edited terrain rebuilds collision data");
}

void scripting(const Assets& assets) {
    assets.script("player.cpp", R"(
#include <Vaelith.hpp>
int frames = 0;
void Start() {
    CaptureMouse(true);
    auto marker = CreateObject("Marker");
    marker.position = {1, 2, 3};
    marker.scale = {2, 2, 2};
    if (!FindObject("Marker")) Log("marker missing");
    LoadScene("../bad.scene");
}
void Update() {
    ++frames;
    if (IsKeyPressed(KEY_W) && IsKeyDown(KEY_W) && IsMousePressed(MOUSE_LEFT) && IsMouseDown(MOUSE_LEFT)) {
        auto delta = GetMouseDelta();
        FindObject("Marker").rotation = {delta.x, delta.y, float(frames)};
    }
    if (IsKeyPressed(KEY_SPACE)) self.Jump(5);
}
void FixedUpdate() {
    static int steps = 0;
    if (++steps == 1 && Raycast({0, 5, 0}, {0, -1, 0}, self.id).Name() != "Floor")
        Log("raycast miss");
}
void OnCollisionEnter(Object other) {
    if (other.Name() == "Floor") FindObject("HUD").SetText("1");
}
void OnUI(std::string_view action) {
    if (action == "go") {
        LoadScene("next.scene");
        FindObject("Marker").Destroy();
    }
}
void OnDestroy() { FindObject("HUD").SetText("stopped"); }
)");
    assets.script("next.scene", "{}");
    Scene scene;
    floor(scene);
    auto& player = dynamic(scene, {0, 1, 0}, ColliderType::Capsule);
    player.body->lockRotation = true;
    player.script = Script{"player.cpp"};
    auto& hud = scene.create("HUD");
    hud.ui = UIElement{};
    Simulation game;
    game.start(scene, assets.root);
    check(game.wantsMouseCapture(), "mouse capture requested");
    auto* marker = scene.find("Marker");
    check(marker && marker->transform.position == glm::vec3(1, 2, 3), "Start creates an object");
    Input input;
    input.keys['W'] = input.pressed['W'] = true;
    input.buttons[0] = input.clicked[0] = true;
    input.delta = {5, 10};
    input.wheel = 1;
    tick(game, 1, input);
    check(marker->transform.rotation == glm::vec3(5, 10, 1), "keyboard and mouse input");
    tick(game, 90);
    check(hud.ui->text == "1", "collision callback fires once");
    input = {};
    input.pressed[32] = true; // GLFW space
    tick(game, 1, input);
    check(player.body->velocity.y > 4, "grounded jump");
    game.event("go");
    check(game.takeSceneRequest() == "next.scene" && game.takeSceneRequest().empty(),
          "consume scene request once");
    check(!scene.find("Marker"), "deferred entity removal");
    game.stop();
    check(hud.ui->text == "stopped", "OnDestroy runs at shutdown");
}

void failures(const Assets& assets) {
    assets.script("runtime.cpp", R"(
#include <Vaelith.hpp>
#include <stdexcept>
void Update() { throw std::runtime_error("script failed"); }
)");
    assets.script("good.cpp", R"(
#include <Vaelith.hpp>
void Update() { self.position.x += 1; }
)");
    assets.script("legacy.lua", "function OnUpdate() end\n");
    auto preserved = readText(assets.root / "legacy.lua");
    Scene scene;
    for (auto path : {"runtime.cpp", "../unsafe.cpp", "missing.cpp", "legacy.lua"})
        scene.create().script = Script{path};
    auto& valid = scene.create();
    valid.script = Script{"good.cpp"};
    clearLog();
    Simulation game;
    game.start(scene, assets.root);
    tick(game, 2);
    check(valid.transform.position.x == 2, "broken scripts isolated");
    check(readText(assets.root / "legacy.lua") == preserved, "legacy lua file preserved");
    auto errors = messages();
    auto logged = [&](std::string_view fragment) {
        return std::ranges::any_of(errors, [&](const auto& message) {
            return message.level == Level::Error && message.text.contains(fragment);
        });
    };
    check(logged("no longer supported") && logged("legacy.lua"), "legacy lua explains the migration");
    check(logged("script failed"), "runtime exception logged");
    check(logged("unsafe.cpp") && logged("missing.cpp"), "unsafe and missing scripts logged");
    game.stop();
    assets.script("broken.cpp", "this is not valid C++\n");
    Scene rejectedScene;
    rejectedScene.create().script = Script{"broken.cpp"};
    bool rejected = false;
    try {
        Simulation other;
        other.start(rejectedScene, assets.root);
    } catch (const std::exception& e) {
        rejected = std::string(e.what()).find("broken.cpp") != std::string::npos;
    }
    check(rejected, "invalid C++ prevents play");
    check(readText(assets.root / "broken.cpp").contains("not valid"), "failed compile left the source");
    fs::remove(assets.root / "broken.cpp");
}

void animation(const Assets& assets) {
    Scene scene;
    auto& e = scene.create();
    e.animator = Animator{};
    e.animator->speed = 2;
    e.sprite = SpriteRenderer{};
    e.sprite->columns = 3;
    e.sprite->rows = 2;
    e.sprite->fps = 12;
    e.emitter = ParticleEmitter{};
    e.emitter->rate = 60;
    e.emitter->limit = 4;
    e.emitter->spread = 0;
    e.emitter->lifetime = 0.5f;
    e.emitter->texture = "spark.png";
    e.transform.position = {0, 3, 0};
    Simulation game;
    game.start(scene, assets.root);
    tick(game, 20);
    check(near(e.animator->time, 2.0f / 3), "animator time in seconds");
    check(e.sprite->frame == 4, "sprite sheet advances");
    check(game.particles().size() == 4, "emitter limit");
    const auto& particle = game.particles().front();
    check(particle.position.y > 3 && particle.size < e.emitter->startSize && particle.texture == "spark.png",
          "particle integration and draw list");
    e.animator->playing = false;
    e.emitter->rate = 0;
    tick(game, 30);
    check(game.particles().empty(), "particle lifetime expires");
    check(near(e.animator->time, 2.0f / 3) && e.sprite->frame == 4, "paused animator, looping sprite");
}

void audio(const Assets& assets) {
    SF_INFO format{};
    format.channels = 2;
    format.samplerate = 44100;
    format.format = SF_FORMAT_WAV | SF_FORMAT_PCM_16;
    auto* output = sf_open((assets.root / "tone.wav").c_str(), SFM_WRITE, &format);
    check(output, "create audio fixture");
    std::vector<short> samples(44100 * 2, 0);
    const auto written = sf_writef_short(output, samples.data(), 44100);
    sf_close(output);
    check(written == 44100, "write audio fixture");
    Scene scene;
    auto& listener = scene.create("View");
    listener.listener = true;
    listener.transform.position = {1, 2, 3};
    auto& source = scene.create("Sound");
    source.audio = AudioSource{"tone.wav"};
    source.audio->loop = true;
    Simulation game;
    game.volumes(0.5f, 0.25f, 0.75f);
    game.start(scene, assets.root);
    check(alcGetCurrentContext() != nullptr, "OpenAL context");
    float master = 0;
    alGetListenerf(AL_GAIN, &master);
    check(near(master, 0.5f), "master volume");
    glm::vec3 position;
    alGetListener3f(AL_POSITION, &position.x, &position.y, &position.z);
    check(position == listener.transform.position, "listener position");
    game.pause(true);
    game.pause(false);
    game.stopAudio(source.id);
    game.play(source.id);
    source.audio->spatial = false;
    source.audio->music = true;
    tick(game, 1);
    check(alGetError() == AL_NO_ERROR, "spatial downmix and stereo music");
    game.stop();
    check(alcGetCurrentContext() == nullptr, "audio context released");
}

void examples(const Assets& assets) {
    Scene scene;
    floor(scene);
    auto& camera = scene.create("Camera");
    camera.camera = Camera{};
    auto& player = dynamic(scene, {0, 1, 0}, ColliderType::Capsule);
    player.name = "Player";
    player.collider->size = {0.8f, 1.8f, 0.8f};
    player.mesh = MeshRenderer{};
    player.body->lockRotation = true;
    player.script = Script{"player.cpp"};
    auto& spinner = scene.create("Spinner");
    spinner.mesh = MeshRenderer{};
    spinner.collider = Collider{};
    spinner.transform.position = {0, 1, -1};
    spinner.script = Script{"spin.cpp"};
    auto& health = scene.create("Health");
    health.ui = UIElement{};
    health.ui->type = Widget::Progress;
    Simulation game;
    game.start(scene, resourceRoot() / "examples/Sandbox/assets");
    check(game.wantsMouseCapture(), "sandbox requests mouse");
    tick(game, 60);
    check(near(camera.transform.position.x - player.transform.position.x, 0.8f, 0.01f),
          "shoulder view offsets camera");
    game.event("interact");
    check(spinner.mesh->material.color.r > 0.9f, "camera aims at spinner in third person");
    Input input;
    input.pressed['V'] = true;
    input.pressed['E'] = true;
    tick(game, 1, input);
    check(!player.mesh->visible, "first-person view hides the player");
    check(spinner.mesh->material.color.r < 0.5f, "interaction changes spinner");
    game.event("view");
    check(player.mesh->visible, "UI switches view");
    input = {};
    input.keys['D'] = true;
    input.pressed[32] = true;
    input.delta.x = -120;
    tick(game, 1, input);
    check(near(player.transform.rotation.y, 18), "character faces camera yaw");
    check(player.body->velocity.y > 4 && player.body->velocity.x > 3, "sandbox movement");
    tick(game, 120);
    auto& hazard = scene.create("Ball");
    hazard.collider = Collider{ColliderType::Sphere};
    hazard.transform.position = player.transform.position + glm::vec3(0.7f, 0, 0);
    tick(game, 1);
    check(near(health.ui->value, 0.8f), "collision damages player");
    scene.destroy(hazard.id);
    tick(game, 120);
    check(health.ui->value > 0.8f && health.ui->value < 1, "player recovers health");
    tick(game, 180);
    check(health.ui->value == 1, "health recovers fully");
    for (int i = 0; i < 5; ++i) {
        auto& crate = scene.create("Crate");
        crate.collider = Collider{};
        crate.transform.position = player.transform.position + glm::vec3(0.7f, 0, 0);
        tick(game, 1);
        scene.destroy(crate.id);
        if (i < 4)
            tick(game, 89);
    }
    check(health.ui->value == 1 && player.transform.position == glm::vec3(0, 1, 0),
          "depleted health returns player to spawn");
    auto& crate = scene.create("Crate");
    crate.collider = Collider{};
    crate.transform.position = player.transform.position + glm::vec3(0.7f, 0, 0);
    tick(game, 1);
    check(health.ui->value == 1, "respawn grace period");
    scene.destroy(crate.id);
    game.stop();
    spinner.script.reset();
    player.transform.position = {0, 1, 0};
    player.body->velocity = {};
    assets.script("player.cpp", readText(resourceRoot() / "examples/TwoD/assets/player.cpp"));
    player.script = Script{"player.cpp"};
    assets.script("main.scene", "{}");
    auto& score = scene.create("Score");
    score.ui = UIElement{};
    auto& energy = scene.create("Energy");
    energy.ui = UIElement{};
    energy.ui->type = Widget::Progress;
    for (int i = 1; i <= 3; ++i) {
        auto& star = scene.create("Star " + std::to_string(i));
        star.collider = Collider{};
        star.collider->trigger = true;
        star.sprite = SpriteRenderer{};
        star.transform.position = {float(i - 1), float(i) * 0.6f, 0};
    }
    game.start(scene, assets.root);
    check(score.ui->text == "Stars 0/3" && energy.ui->value == 0, "initial score");
    tick(game, 60);
    check(!scene.find("Star 1") && near(energy.ui->value, 1.0f / 3), "first pickup removed");
    tick(game, 20, input);
    check(player.transform.position.x > 1 && player.transform.position.y > 1, "2D movement and jump");
    tick(game, 10, input);
    check(!scene.find("Star 2") && !scene.find("Star 3"), "remaining pickups removed");
    check(score.ui->text.starts_with("All stars") && energy.ui->value == 1, "victory HUD");
    player.transform.position.y = -8;
    input = {};
    input.pressed['R'] = true;
    game.update(0, input);
    check(game.takeSceneRequest() == "main.scene", "replay requests initial scene");
    check(player.transform.position == glm::vec3(-6, -2.5f, 0) && player.body->velocity == glm::vec3(0),
          "fall respawn");
    game.stop();
    player.script.reset();
    auto& light = scene.create("Light");
    light.light = Light{};
    light.script = Script{"orbit.cpp"};
    game.start(scene, resourceRoot() / "examples/Showcase/assets");
    tick(game, 60);
    check(near(glm::length(glm::vec2(light.transform.position.x, light.transform.position.z)), 3.5f),
          "showcase orbit radius");
}

void contactLifecycle(const Assets& assets) {
    assets.script("lifecycle.cpp", R"(
#include <Vaelith.hpp>
#include <string>
int te = 0, ts = 0, tx = 0, ce = 0, cs = 0, cx = 0;
void publish() {
    FindObject("HUD").SetText(std::to_string(te) + "/" + std::to_string(ts) + "/" + std::to_string(tx) + " " +
                               std::to_string(ce) + "/" + std::to_string(cs) + "/" + std::to_string(cx));
}
void OnTriggerEnter(Object other) { if (other.Name() == "Gate") { ++te; publish(); } }
void OnTriggerStay(Object other) { if (other.Name() == "Gate") { ++ts; publish(); } }
void OnTriggerExit(Object other) { if (other.Name() == "Gate") { ++tx; publish(); } }
void OnCollisionEnter(Object other) { if (other.Name() == "Floor") { ++ce; publish(); } }
void OnCollisionStay(Object other) { if (other.Name() == "Floor") { ++cs; publish(); } }
void OnCollisionExit(Object other) { if (other.Name() == "Floor") { ++cx; publish(); } }
)");
    Scene scene;
    auto& ground = floor(scene);
    ground.body = Rigidbody{BodyType::Static};
    auto& gate = scene.create("Gate");
    gate.collider = Collider{};
    gate.collider->trigger = true;
    gate.collider->size = {2, 2, 2};
    gate.transform.position = {0, 3, 0};
    auto& box = dynamic(scene, {0, 6, 0});
    box.collider->size = {0.5f, 0.5f, 0.5f};
    box.body->lockRotation = true;
    box.script = Script{"lifecycle.cpp"};
    auto& hud = scene.create("HUD");
    hud.ui = UIElement{};
    Simulation game;
    game.start(scene, assets.root);
    tick(game, 140);
    // Parse counts from the HUD text: enter/stay/exit pairs.
    auto parse = [&](const std::string& text) {
        std::istringstream in(text);
        std::string first, second;
        in >> first >> second;
        return std::pair{first, second};
    };
    auto [triggerCounts, collisionCounts] = parse(hud.ui->text);
    auto parseTriple = [](const std::string& text, int& a, int& b, int& c) {
        check(std::sscanf(text.c_str(), "%d/%d/%d", &a, &b, &c) == 3, "lifecycle counts parse");
    };
    int te = 0, ts = 0, tx = 0, ce = 0, cs = 0, cx = 0;
    parseTriple(triggerCounts, te, ts, tx);
    parseTriple(collisionCounts, ce, cs, cx);
    check(te == 1 && ts >= 2 && tx == 1, "trigger enter, stay and exit lifecycle");
    check(ce == 1 && cs >= 10 && cx == 0, "collision enter and stay lifecycle");
    box.transform.position = {0, 8, 0};
    box.body->velocity = {};
    tick(game, 2);
    auto [trigger2, collision2] = parse(hud.ui->text);
    parseTriple(trigger2, te, ts, tx);
    parseTriple(collision2, ce, cs, cx);
    check(cx == 1 && ce == 1, "collision exit fires once after separation");
    game.stop();
}

void physicsQueries(const Assets& assets) {
    Scene scene;
    auto& ground = floor(scene);
    auto& box = dynamic(scene, {0, 0.5f, 0});
    box.name = "Box";
    box.body->lockRotation = true;
    check(near(scene.gravity.y, -9.81f, 0.001f), "default gravity");
    Physics physics(scene, assets.root);
    physics.sync();
    scene.gravity = {0, -5, 0};
    physics.sync();
    auto hit = physics.sphereCast(0.25f, {5, 3, 0}, {5, -1, 0});
    check(hit && hit->id == ground.id && hit->normal.y > 0.9f, "spherecast hits the floor");
    auto miss = physics.sphereCast(0.25f, {5, 3, 0}, {5, 10, 0}, ground.id, 0, false);
    check(!miss, "masked spherecast misses");
    scene.gravity = {0, -9.81f, 0};
    physics.sync();
    bool entered = false, found = false;
    for (int step = 0; step < 8 && !found; ++step) {
        physics.step(1.f / 60);
        for (const auto& event : physics.events())
            if (event.phase == ContactPhase::Enter &&
                ((event.first == ground.id && event.second == box.id) ||
                 (event.first == box.id && event.second == ground.id)))
                entered = true;
        for (auto contact : physics.contacts())
            if ((contact.first == ground.id && contact.second == box.id) ||
                (contact.first == box.id && contact.second == ground.id))
                found = contact.trigger == false;
    }
    check(found, "physics contacts include the floor");
    check(entered, "physics events include the enter");
    check(near(scene.gravity.y, -9.81f, 0.001f), "gravity restored");
}

void characterController(const Assets& assets) {
    assets.script("controller.cpp", R"(
#include <Vaelith.hpp>
void FixedUpdate() {
    float forward = (IsActionDown("go") ? 1.f : 0.f) - (IsActionDown("back") ? 1.f : 0.f);
    self.MoveCharacter({forward, 0, 0}, IsActionDown("sprint"));
    if (IsActionPressed("hop")) self.Jump();
}
)");
    Scene scene;
    floor(scene);
    auto& hero = dynamic(scene, {0, 1, 0}, ColliderType::Capsule);
    hero.collider->size = {0.8f, 1.8f, 0.8f};
    hero.body->lockRotation = true;
    hero.character = CharacterController{};
    hero.character->walkSpeed = 4;
    hero.character->runSpeed = 8;
    hero.character->jumpSpeed = 6;
    hero.character->acceleration = 40;
    hero.script = Script{"controller.cpp"};
    Simulation game;
    game.setInputActions({{"go", {"L"}}, {"back", {"J"}}, {"sprint", {"LeftShift"}}, {"hop", {"K"}}});
    game.start(scene, assets.root);
    tick(game, 15);
    check(near(hero.transform.position.y, 0.9f, 0.03f) && scene.find("Floor"), "character settles grounded");
    Input input;
    input.keys['L'] = true;
    tick(game, 60, input);
    const float walkX = hero.transform.position.x;
    check(walkX > 2.5f && walkX < 4.2f, "character controller walk speed");
    input.keys['L'] = true;
    input.keys[340] = true; // GLFW_KEY_LEFT_SHIFT
    tick(game, 30, input);
    const float runDelta = hero.transform.position.x - walkX;
    check(runDelta > 3.0f && runDelta < 4.5f, "character controller run speed");
    input = {};
    tick(game, 30, input);
    check(near(hero.body->velocity.x, 0, 0.1f), "character controller decelerates");
    input.pressed['K'] = true;
    tick(game, 1, input);
    check(hero.body->velocity.y > 5.5f, "character controller jump when grounded");
    input = {};
    input.pressed['K'] = true;
    tick(game, 1, input);
    check(hero.body->velocity.y < 6.0f, "character controller ignores airborne jump");
    tick(game, 90);
    input = {};
    input.keys['J'] = true;
    tick(game, 45, input);
    const float backStart = hero.transform.position.x;
    tick(game, 15, input);
    check(hero.transform.position.x < backStart - 0.5f, "character controller moves backward");
    input = {};
    input.keys['L'] = true;
    input.keys[340] = true;
    tick(game, 60, input);
    check(hero.body->velocity.x > 6.0f, "custom run action binding maps to configurable key");
    game.stop();
}

void prefabsAndPersistence(const Assets& assets) {
    Scene source;
    auto& frame = source.create("Crate");
    frame.mesh = MeshRenderer{};
    frame.collider = Collider{};
    frame.transform.position = {1, 2, 3};
    auto& lid = source.create("Lid");
    lid.parent = frame.id;
    lid.transform.position = {0, 1, 0};
    const fs::path prefabFile = assets.root / "crate.prefab";
    savePrefab(source, frame.id, prefabFile);

    Scene scene;
    floor(scene);
    PrefabOverrides overrides;
    overrides.name = "Crate A";
    overrides.transform = Transform{};
    overrides.transform->position = {4, 0.5f, 0};
    const Id first = instantiate(scene, prefabFile, overrides, assets.root);
    auto* instance = scene.find(first);
    check(instance && instance->name == "Crate A" && instance->prefab == "crate.prefab",
          "prefab instance keeps path override");
    check(instance->transform.position == glm::vec3(4, 0.5f, 0), "prefab transform override");
    check(instance->mesh && instance->collider, "prefab components copied");
    int children = 0;
    for (const auto& [id, entity] : scene.entities)
        if (entity.parent == first && entity.name == "Lid")
            ++children;
    check(children == 1, "prefab child hierarchy copied");
    const Id second = instantiate(scene, prefabFile);
    check(scene.find(second)->name == "Crate" && scene.find(second)->transform.position == glm::vec3(1, 2, 3),
          "default prefab instantiation");

    Scene changed = loadScene(prefabFile);
    Id sourceRoot = 0;
    for (const auto& [id, entity] : changed.entities)
        if (!entity.parent)
            sourceRoot = id;
    check(sourceRoot != 0, "prefab single root");
    changed.find(sourceRoot)->mesh->material.color = {1, 0, 0, 1};
    auto& handle = changed.create("Handle");
    handle.parent = sourceRoot;
    saveScene(changed, prefabFile);
    check(updatePrefabInstance(scene, first, prefabFile), "prefab instance refresh");
    auto* refreshed = scene.find(first);
    check(refreshed && refreshed->name == "Crate A" && refreshed->transform.position == glm::vec3(4, 0.5f, 0),
          "prefab refresh preserves root overrides");
    check(refreshed && refreshed->prefab == "crate.prefab" && refreshed->mesh &&
              refreshed->mesh->material.color.r == 1,
          "prefab refresh copies updated components");
    int refreshedLid = 0, refreshedHandle = 0;
    for (const auto& [id, entity] : scene.entities) {
        if (entity.parent == first && entity.name == "Lid")
            ++refreshedLid;
        if (entity.parent == first && entity.name == "Handle")
            ++refreshedHandle;
    }
    check(refreshedLid == 1 && refreshedHandle == 1, "prefab refresh rebuilds children");
    check(!updatePrefabInstance(scene, 999999, prefabFile), "missing prefab instance rejected");

    const fs::path sceneFile = assets.root / "prefab.scene";
    saveScene(scene, sceneFile);
    Scene roundTrip = loadScene(sceneFile);
    check(roundTrip.find(first)->prefab == "crate.prefab", "prefab path serialized");

    Scene from;
    auto& hud = from.create("HUD");
    hud.persistent = true;
    hud.ui = UIElement{};
    hud.ui->text = "kept";
    auto& attached = from.create("Child");
    attached.parent = hud.id;
    attached.transform.position = {2, 0, 0};
    (void)from.create("Transient");
    Scene next;
    (void)next.create("Existing");
    carryPersistent(from, next);
    auto* carried = next.find("HUD");
    check(carried && carried->persistent && carried->ui && carried->ui->text == "kept",
          "persistent entity copied to next scene");
    check(carried && carried->id != hud.id, "persistent ID remapped on conflict");
    auto* carriedChild = next.find("Child");
    check(carriedChild && carriedChild->parent == (carried ? carried->id : 0),
          "persistent descendants keep parent mapping");
    check(!next.find("Transient"), "non-persistent entities are not carried");
    check(next.find("Existing"), "next scene entities preserved");
    saveScene(next, sceneFile);
    Scene persisted = loadScene(sceneFile);
    check(persisted.find("HUD") && persisted.find("HUD")->persistent, "persistent flag serialized");
}

void projectSettings() {
    const fs::path directory =
        fs::temp_directory_path() / ("vaelith-project-" + std::to_string(std::random_device{}()));
    auto project = Project::create(directory, "Settings");
    check(project.inputActions.contains("move_forward"), "default input actions installed");
    project.graphics.shadowSize = 2048;
    project.graphics.bloom = 0.5f;
    project.graphics.fxaa = true;
    project.graphics.toneMapping = false;
    project.audio.master = 0.4f;
    project.audio.music = 0.3f;
    project.audio.effects = 0.6f;
    project.physics.gravity = {0, -4.5f, 0};
    project.physics.tickRate = 90;
    project.network.port = 28001;
    project.network.tickRate = 20;
    project.inputActions["dash"] = {"E", "F"};
    project.save();
    auto loaded = Project::open(project.file);
    check(loaded.graphics.shadowSize == 2048 && loaded.graphics.bloom == 0.5f && loaded.graphics.fxaa &&
              !loaded.graphics.toneMapping,
          "project graphics settings round trip");
    check(near(loaded.audio.master, 0.4f) && near(loaded.audio.music, 0.3f) &&
              near(loaded.audio.effects, 0.6f),
          "project audio settings round trip");
    check(loaded.physics.gravity.y == -4.5f && loaded.physics.tickRate == 90,
          "project physics settings round trip");
    check(loaded.network.port == 28001 && loaded.network.tickRate == 20,
          "project network settings round trip");
    check(loaded.inputActions.contains("dash") && loaded.inputActions.at("dash").size() == 2,
          "project input actions round trip");
    bool rejected = false;
    try {
        loaded.inputActions["dash"] = {"not-a-real-key"};
        loaded.save();
    } catch (const std::exception&) {
        rejected = true;
    }
    check(rejected, "unknown input action key rejected");
    rejected = false;
    try {
        loaded.inputActions["dash"] = {"E"};
        loaded.network.port = 0;
        loaded.save();
    } catch (const std::exception&) {
        rejected = true;
    }
    check(rejected, "invalid project port rejected");
    rejected = false;
    try {
        loaded.network.port = 28001;
        loaded.physics.gravity = {0, 0, 0};
        loaded.physics.gravity.x = std::numeric_limits<float>::quiet_NaN();
        loaded.save();
    } catch (const std::exception&) {
        rejected = true;
    }
    check(rejected, "non-finite project gravity rejected");
    std::error_code ec;
    fs::remove_all(directory, ec);
}

void nativeScripts() {
    Assets assets;
    assets.script("speed.hpp", "constexpr float speed = 2;\n");
    assets.script("move.cpp", R"(
#include <Vaelith.hpp>
#include "speed.hpp"
int count = 0;
void Start() {
    self.position = {0, 2, 0};
    if (FindObject("Marker")) FindObject("Marker").scale = {2, 2, 2};
}
void Update() {
    if (IsKeyPressed(KEY_CAPS_LOCK)) self.rotation.y = ++count;
    if (IsKeyDown(KEY_W)) self.position.z -= speed * DeltaTime();
    if (IsMousePressed(MOUSE_LEFT)) self.rotation.x = 1;
}
void FixedUpdate() { self.position.x += FixedDeltaTime(); }
)");
    auto first = buildNative(assets.root);
    check(first.success && first.compiled == 1, first.output.c_str());
    check(buildNative(assets.root).cached == 1, "unchanged native source cached");
    assets.script("speed.hpp", "constexpr float speed = 3;\n");
    check(buildNative(assets.root).compiled == 1, "header invalidates native build");
    auto scene = deserialize(serialize([] {
        Scene source;
        source.create("Marker");
        source.create("One").script = Script{"move.cpp"};
        source.create("Two").script = Script{"move.cpp"};
        return source;
    }()));
    Simulation game;
    game.start(scene, assets.root);
    Input input;
    input.keys['W'] = true;
    input.pressed[280] = true;
    tick(game, 2, input);
    for (auto name : {"One", "Two"}) {
        const auto& transform = scene.find(name)->transform;
        check(near(transform.position.y, 2) && near(transform.position.z, -.1f), "native transform");
        check(near(transform.position.x, 2.f/60) && transform.rotation.y == 2, "independent script state");
    }
    check(scene.find("Marker")->transform.scale.x == 2, "native object lookup");
    game.stop();
    assets.script("move.cpp", "#include <Vaelith.hpp>\nvoid Update() { broken; }\n");
    auto broken = buildNative(assets.root);
    check(!broken.success && broken.output.contains("move.cpp:2:"), "native error location");
}

void gameplayDemo() {
    auto project = Project::open(resourceRoot() / "examples/GameplayDemo/GameplayDemo.vaelith");
    check(project.defaultScene == "main.scene" && project.network.port == 28100,
          "gameplay demo project settings");
    check(project.inputActions.at("run") == std::vector<std::string>{"LeftShift"},
          "gameplay demo input actions");
    auto apply = [&](Scene& target) {
        target.graphics.shadowSize = project.graphics.shadowSize;
        target.graphics.bloom = project.graphics.bloom;
        target.graphics.fxaa = project.graphics.fxaa;
        target.graphics.toneMapping = project.graphics.toneMapping;
        target.gravity = project.physics.gravity;
    };
    auto scene = loadScene(project.start());
    apply(scene);
    check(scene.find("Crate") && scene.find("Crate")->prefab == "crate.prefab",
          "gameplay demo prefab instance metadata");
    Simulation game;
    game.setFixedRate(project.physics.tickRate);
    game.setInputActions(project.inputActions);
    game.start(scene, project.root());
    game.volumes(project.audio.master, project.audio.music, project.audio.effects);
    tick(game, 20);
    Input input;
    input.pressed[32] = true;
    tick(game, 1, input);
    auto* hero = scene.find("Player");
    check(hero && hero->body->velocity.y > 4.0f, "gameplay demo character jump action");
    tick(game, 90);
    input = {};
    input.keys['D'] = true;
    std::string request;
    for (int i = 0; i < 240 && request.empty(); ++i) {
        tick(game, 1, input);
        request = game.takeSceneRequest();
    }
    check(request == "level2.scene", "gameplay demo portal switches scene");
    check(!scene.find("Gem 1") && !scene.find("Gem 2"), "gameplay demo gems collected");
    check(scene.find("HUD") && scene.find("HUD")->ui->text == "Gems 2/2",
          "gameplay demo HUD score");
    game.stop();
    auto next = loadScene(assetPath(project.root(), request));
    carryPersistent(scene, next);
    apply(next);
    game.start(next, project.root());
    check(next.find("HUD") && next.find("HUD")->ui->text == "Gems 2/2",
          "gameplay demo persistent HUD carried across scenes");
    check(next.find("Player")->transform.position.x < -3, "level2 starts player at entrance");
    input = {};
    input.keys['D'] = true;
    for (int i = 0; i < 240; ++i) {
        tick(game, 1, input);
        if (next.find("HUD")->ui->text.starts_with("Demo complete"))
            break;
    }
    check(next.find("HUD")->ui->text == "Demo complete! R resets", "gameplay demo goal reached");
    input = {};
    input.pressed['R'] = true;
    tick(game, 1, input);
    request = game.takeSceneRequest();
    check(request == "main.scene", "gameplay demo reset switches back to start scene");
    game.stop();
    auto replay = loadScene(assetPath(project.root(), request));
    carryPersistent(next, replay);
    apply(replay);
    check(replay.find("HUD")->ui->text == "Gems 0/2" && replay.find("Gem 1") && replay.find("Gem 2"),
          "gameplay demo reset restores score and gems");
}

void shippedProjects() {
    auto sandbox = Project::open(resourceRoot() / "examples/Sandbox/Sandbox.vaelith");
    auto scene = loadScene(sandbox.start());
    Simulation game;
    game.start(scene, sandbox.root());
    tick(game, 60);
    game.event("interact");
    check(scene.find("Spinner")->mesh->material.color.r > 0.9f, "shipped sandbox aims at spinner on spawn");
    game.stop();

    auto platformer = Project::open(resourceRoot() / "examples/TwoD/TwoD.vaelith");
    scene = loadScene(platformer.start());
    game.start(scene, platformer.root());
    tick(game, 60);
    Input input;
    input.keys['D'] = true;
    for (int frames : {40, 51, 53}) {
        input.pressed[32] = true;
        tick(game, 1, input);
        input.pressed[32] = false;
        tick(game, frames - 1, input);
        tick(game, 50);
    }
    check(scene.find("Energy")->ui->value == 1, "all three stars reachable in the shipped level");
}

} // namespace

int main() {
    try {
        Assets assets;
        dynamics(assets);
        contacts(assets);
        terrain(assets);
        scripting(assets);
        failures(assets);
        animation(assets);
        audio(assets);
        examples(assets);
        contactLifecycle(assets);
        physicsQueries(assets);
        characterController(assets);
        prefabsAndPersistence(assets);
        projectSettings();
        nativeScripts();
        gameplayDemo();
        shippedProjects();
        std::cout << "Gameplay tests passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Gameplay test failed: " << e.what() << '\n';
        return 1;
    }
}
