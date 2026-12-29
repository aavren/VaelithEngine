#include "engine/game/Simulation.hpp"
#include "engine/audio/Audio.hpp"
#include "engine/particles/Particles.hpp"
#include "engine/physics/Physics.hpp"
#include "engine/scripting/Scripts.hpp"
#include "engine/scripting/Native.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <map>

namespace vaelith {
namespace {

using Clock = std::chrono::steady_clock;
double elapsed(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

struct Session {
    Scene& scene;
    Physics physics;
    Audio audio;
    net::Network& network;
    Scripts scripts;
    Particles particles;
    std::map<Id, double> spriteTime;
    SimStats stats;
    bool paused = false;
    double accumulator = 0;
    double interval = 1.0 / 60.0;

    Session(Scene& scene, const fs::path& assets, net::Network& network, int tickRate,
            const std::map<std::string, std::vector<std::string>>* inputActions)
        : scene(scene), physics(scene, assets), audio(scene, assets), network(network),
          scripts(scene, assets, physics, audio, &network, inputActions),
          interval(1.0 / std::clamp(tickRate, 10, 240)) {
    }

    void animate(float dt) {
        for (auto& entity : scene.with(&Entity::animator)) {
            auto& animator = *entity.animator;
            if (animator.playing)
                animator.time += dt * animator.speed;
        }
        std::erase_if(spriteTime, [&](const auto& entry) {
            auto* entity = scene.find(entry.first);
            return !entity || !entity->sprite;
        });
        for (auto& entity : scene.with(&Entity::sprite)) {
            auto& sprite = *entity.sprite;
            if (sprite.fps <= 0 || !std::isfinite(sprite.fps))
                continue;
            const auto count = int64_t(sprite.columns) * sprite.rows;
            if (sprite.columns <= 0 || sprite.rows <= 0 || count > std::numeric_limits<int>::max())
                continue;
            double& remainder = spriteTime[entity.id];
            remainder += dt * double(sprite.fps);
            const auto frames = int64_t(std::fmod(std::floor(remainder), double(count)));
            remainder -= std::floor(remainder);
            sprite.frame = int((std::max(sprite.frame, 0) + frames) % count);
        }
    }

    void update(float dt, const Input& input) {
        stats = {};
        if (!std::isfinite(dt) || dt < 0)
            return;
        // Bound catch-up after a breakpoint or a long window stall.
        dt = std::min(dt, 0.1f);
        auto start = Clock::now();
        // Pump networking before gameplay. Clients are presentation-only: the server
        // simulates scripts, physics and authoritative transforms. While paused we still
        // service connections so peers can join, leave and see status changes.
        const Input idle{};
        auto netStart = Clock::now();
        network.update(paused ? 0.f : dt, paused ? idle : input);
        stats.networkMs += elapsed(netStart);
        if (paused) {
            start = Clock::now();
            audio.sync();
            stats.audioMs += elapsed(start);
            return;
        }
        if (network.isClient()) {
            animate(dt);
            start = Clock::now();
            audio.sync();
            stats.audioMs += elapsed(start);
            return;
        }
        scripts.update(dt, input);
        stats.scriptMs += elapsed(start);
        accumulator += dt;
        while (accumulator >= interval) {
            start = Clock::now();
            scripts.fixed(float(interval));
            stats.scriptMs += elapsed(start);

            start = Clock::now();
            physics.step(float(interval));
            stats.physicsMs += elapsed(start);

            start = Clock::now();
            scripts.contacts(physics.events());
            stats.scriptMs += elapsed(start);
            start = Clock::now();
            particles.step(scene, float(interval));
            stats.particlesMs += elapsed(start);
            accumulator -= interval;
        }
        // Scripts can move a kinematic body or delete an entity between ticks.
        start = Clock::now();
        physics.sync();
        stats.physicsMs += elapsed(start);
        animate(dt);
        start = Clock::now();
        audio.sync();
        stats.audioMs += elapsed(start);
    }
};

} // namespace

struct Simulation::Impl {
    std::unique_ptr<Session> session;
    net::Network network;
    std::map<std::string, std::vector<std::string>> inputActions;
    int tickRate = 60;
    float master = 1, music = 1, effects = 1;
};

Simulation::Simulation() : impl(std::make_unique<Impl>()) {}
Simulation::~Simulation() {
    stop();
}

void Simulation::start(Scene& scene, const fs::path& assets, bool scriptsBuilt) {
    if (!scriptsBuilt) {
        auto result = buildNative(assets);
        if (!result.success)
            throw std::runtime_error(result.output);
    }
    stop();
    impl->network.bind(&scene);
    auto session =
        std::make_unique<Session>(scene, assets, impl->network, impl->tickRate, &impl->inputActions);
    session->physics.sync();
    session->audio.volumes(impl->master, impl->music, impl->effects);
    session->audio.sync();
    session->scripts.setFixedDelta(float(session->interval));
    session->scripts.start();
    session->physics.sync();
    session->audio.sync();
    impl->session = std::move(session);
}

void Simulation::stop() {
    if (impl->session) {
        impl->session->scripts.stop();
        impl->network.disconnect();
        impl->session.reset();
        impl->network.bind(nullptr);
    }
}

void Simulation::pause(bool paused) {
    if (impl->session) {
        impl->session->paused = paused;
        impl->session->audio.pause(paused);
    }
}

void Simulation::update(float dt, const Input& input) {
    if (impl->session)
        impl->session->update(dt, input);
}

void Simulation::setFixedRate(int hz) {
    impl->tickRate = std::clamp(hz, 10, 240);
    if (impl->session) {
        impl->session->interval = 1.0 / impl->tickRate;
        impl->session->scripts.setFixedDelta(float(impl->session->interval));
    }
}

void Simulation::setInputActions(std::map<std::string, std::vector<std::string>> actions) {
    impl->inputActions = std::move(actions);
}

SimStats Simulation::stats() const {
    return impl->session ? impl->session->stats : SimStats{};
}

const std::vector<Particle>& Simulation::particles() const {
    static const std::vector<Particle> empty;
    return impl->session ? impl->session->particles.drawList() : empty;
}

std::optional<Hit> Simulation::raycast(glm::vec3 start, glm::vec3 end, Id ignore) const {
    if (!impl->session)
        return std::nullopt;
    return impl->session->physics.raycast(start, end, ignore);
}

void Simulation::play(Id id) {
    if (impl->session)
        impl->session->audio.play(id);
}

void Simulation::stopAudio(Id id) {
    if (impl->session)
        impl->session->audio.stop(id);
}

void Simulation::volumes(float master, float music, float effects) {
    impl->master = master;
    impl->music = music;
    impl->effects = effects;
    if (impl->session)
        impl->session->audio.volumes(master, music, effects);
}

void Simulation::event(const std::string& action) {
    if (impl->session && !action.empty())
        impl->session->scripts.ui(action);
}

std::string Simulation::takeSceneRequest() {
    return impl->session ? impl->session->scripts.takeSceneRequest() : std::string{};
}

bool Simulation::wantsMouseCapture() const {
    return impl->session && !impl->session->paused && impl->session->scripts.captureMouse();
}

net::Network& Simulation::network() {
    return impl->network;
}

} // namespace vaelith
