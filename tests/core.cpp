#include "engine/scene/Files.hpp"
#include <iostream>
#include <random>
#include <stdexcept>
using namespace vaelith;
namespace {
void check(bool ok, const char* why) {
    if (!ok)
        throw std::runtime_error(why);
}
template <typename F> void shouldFail(F fn) {
    try {
        fn();
    } catch (const std::exception&) {
        return;
    }
    throw std::runtime_error("Invalid input accepted");
}
struct Scratch {
    fs::path path = fs::current_path() / ".local" / std::to_string(std::random_device{}());
    Scratch() {
        if (!fs::create_directories(path))
            throw std::runtime_error("Test directory already in use");
    }
    ~Scratch() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};
void hierarchy() {
    Scene scene;
    auto& a = scene.create("Parent");
    auto& b = scene.create("Child");
    auto& c = scene.create("Leaf");
    a.transform = {{1, 2, 3}, {12, 32, 14}, {2, 2, 2}};
    b.transform = {{5, -2, 7}, {-10, 15, -32}, {2, 4, 0.5f}};
    auto expected = scene.world(b.id);
    check(scene.reparent(b.id, a.id), "reparent");
    for (int col = 0; col < 4; col++)
        check(glm::length(scene.world(b.id)[col] - expected[col]) < 0.0001f, "TRS changed");
    check(scene.reparent(c.id, b.id, false) && !scene.reparent(a.id, c.id), "cycle rejection");
    check(!scene.reparent(b.id, 9999), "missing parent");
    check(scene.reparent(b.id, 0) && !b.parent, "unparent");
    auto copy = scene.duplicate(b.id);
    check(scene.entities.size() == 5 && scene.find(copy + 1)->parent == copy, "deep copy");
    scene.destroy(copy);
    check(scene.entities.size() == 3 && scene.find(c.id), "recursive deletion");
    a.transform.scale.x = 0;
    check(!scene.reparent(b.id, a.id), "singular inverse");
    check(!b.parent, "failed reparent changed child");
    check(!scene.duplicate(0), "invalid duplicate");
    b.mesh.emplace();
    for (auto& e : scene.with(&Entity::mesh))
        e.mesh->shape = Shape::Sphere;
    check(b.mesh->shape == Shape::Sphere && !a.mesh, "component query");
}
void files(const fs::path& dir) {
    Project p = Project::create(dir / "project", "Sand & Sea");
    shouldFail([&] { Project::create(dir / "project", "Another"); });
    shouldFail([&] { Project::create(dir / "other", "../bad"); });
    auto open = Project::open(p.file);
    check(p.file == open.file && p.start() == open.start(), "project round trip");
    auto scene = loadScene(p.start());
    auto& e = scene.create("All fields • Ω");
    e.parent = 1;
    e.transform.scale = {-0.1f, 0.4f, 1};
    e.mesh.emplace().material.texture = "sky.png";
    e.sprite.emplace().columns = 2;
    e.tilemap.emplace().tiles = {3};
    e.light.emplace().type = LightType::Spot;
    e.camera.emplace().orthographic = true;
    e.body.emplace().mass = 4;
    e.collider.emplace().trigger = true;
    e.audio.emplace().music = true;
    e.listener = true;
    e.emitter.emplace().shape = EmissionShape::Sphere;
    e.animator.emplace().speed = 3;
    e.script.emplace().path = "spin.lua";
    e.network.emplace().id = 17;
    e.network->owner = 2;
    e.network->interpolate = false;
    e.terrain.emplace().seed = 57;
    e.ui.emplace().text = "Save me!";
    auto gone = scene.create().id;
    scene.destroy(gone);
    saveScene(scene, p.start());
    auto restored = loadScene(p.start());
    check(serialize(restored) == serialize(scene), "full scene round trip");
    auto& r = *restored.find(e.id);
    check(r.parent == 1 && r.mesh->material.texture == "sky.png" && r.collider->trigger &&
              r.tilemap->tiles[0] == 3 && r.ui->text == "Save me!" && r.terrain->seed == 57 && r.listener &&
              r.body->mass == 4 && r.animator->speed == 3 && r.network && r.network->id == 17 &&
              r.network->owner == 2 && !r.network->interpolate,
          "component persistence");
    check(restored.create().id > gone, "deleted ID reused after save");
    auto prefab = p.root() / "test.prefab";
    savePrefab(scene, 1, prefab);
    Id root = instantiate(scene, prefab);
    check(root > gone && scene.find(root + 1)->parent == root, "prefab ID remapping");
    saveMaterial(e.mesh->material, p.root() / "test.mat");
    check(loadMaterial(p.root() / "test.mat").texture == "sky.png", "material round trip");
    auto original = readText(p.start());
    e.parent = e.id;
    shouldFail([&] { saveScene(scene, p.start()); });
    check(readText(p.start()) == original, "failed save changed file");
    check(assetPath(p.root(), "../secrets").empty() && assetPath(p.root(), p.start()).empty(),
          "absolute or escaped asset");
    fs::create_directory_symlink(dir, p.root() / "exit");
    check(assetPath(p.root(), "exit/private").empty(), "symlink escape");
    p.defaultScene = "../escape.scene";
    shouldFail([&] { p.save(); });
}
void codeFiles(const fs::path& dir) {
    auto assets = dir / "assets";
    fs::create_directories(assets / "nested");
    fs::create_directories(assets / "build");
    fs::create_directories(assets / ".cache");
    writeText(assets / "player.cpp", "void Update() {}\n");
    writeText(assets / "nested" / "helper.hpp", "#pragma once\n");
    writeText(assets / "notes.lua", "-- loose\n");
    writeText(assets / "compile_commands.json", "[]\n");
    writeText(assets / "build" / "generated.cpp", "int x;\n");
    writeText(assets / ".cache" / "hidden.cpp", "int y;\n");
    writeText(dir / "Game.vaelith", "{}\n");
    auto listed = listCodeFiles(assets);
    auto has = [&](const char* name) {
        return std::ranges::any_of(listed, [&](const fs::path& file) { return file.filename() == name; });
    };
    check(has("player.cpp") && has("helper.hpp") && has("notes.lua") && has("Game.vaelith"),
          "project sources missing from code listing");
    check(!has("generated.cpp") && !has("hidden.cpp") && !has("compile_commands.json"),
          "generated sources included in code listing");
    bool nested = std::ranges::any_of(listed, [](const fs::path& file) {
        return file.filename() == "helper.hpp" && file.parent_path().filename() == "nested";
    });
    check(nested, "nested source was not discovered");
}
void invalidScenes() {
    for (
        auto bad :
        {"{}", R"({"format":"vaelith.scene","version":2,"entities":[]})",
         R"({"format":"vaelith.scene","version":1,"entities":[{"name":"bad","id":1,"parent":3}]})",
         R"({"format":"vaelith.scene","version":1,"entities":[{"name":"bad","id":2},{"name":"bad","id":2}]})",
         R"({"format":"vaelith.scene","version":1,"entities":[{"name":"bad","id":2,"mesh":{"shape":-1}}]})",
         R"({"format":"vaelith.scene","version":1,"entities":[{"name":"bad","id":1,"transform":{"position":[0,1e99,0]}}]})"})
        shouldFail([&] { deserialize(bad); });
}
} // namespace
int main() try {
    Scratch scratch;
    hierarchy();
    files(scratch.path);
    codeFiles(scratch.path);
    invalidScenes();
    std::cout << "Scene, ECS, prefabs, validation and project I/O passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
