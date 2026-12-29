#include "engine/scripting/Scripts.hpp"

#include "engine/core/Core.hpp"
#include "engine/scripting/Context.hpp"
#include "engine/scripting/Native.hpp"
#include <memory>
#include <utility>

namespace vaelith {

struct Attachment {
    std::string path;
    std::unique_ptr<NativeScript> script;

    Attachment(ScriptContext& game, Id id, const std::string& source) : path(source) {
        auto extension = fs::path(source).extension();
        if (extension == ".lua") {
            error("Lua scripting is no longer supported. Rewrite " + source +
                  " as C++ and include <Vaelith.hpp>. The file was left unchanged.");
            return;
        }
        if (extension != ".cpp" && extension != ".cc" && extension != ".cxx") {
            error("Unsupported script " + source +
                  ". Vaelith scripts are C++ files that include <Vaelith.hpp>. The file was left unchanged.");
            return;
        }
        script = std::make_unique<NativeScript>(game, id, source);
    }

    void call(const char* function, Id other = 0, const std::string* action = nullptr) {
        if (script)
            script->call(function, other, action);
    }

    bool capture() const { return script && script->capturesMouse(); }
};

struct Scripts::Impl {
    fs::path assets;
    ScriptContext game;
    std::map<Id, Attachment> instances;

    Impl(Scene& scene, const fs::path& root, Physics& physics, Audio& audio, net::Network* network,
         const std::map<std::string, std::vector<std::string>>* inputActions)
        : assets(root), game{scene, assets, physics, audio, network, inputActions} {}

    void flush() {
        // Keep entities readable through OnDestroy, including children of a removed parent.
        while (!game.destroy.empty()) {
            auto removed = std::exchange(game.destroy, {});
            for (const auto& [id, entity] : game.scene.entities) {
                for (auto* parent = game.scene.find(entity.parent); parent;
                     parent = game.scene.find(parent->parent)) {
                    if (removed.contains(parent->id)) {
                        removed.insert(id);
                        break;
                    }
                }
            }
            for (auto id : removed) {
                auto it = instances.find(id);
                if (it != instances.end()) {
                    it->second.call("OnDestroy");
                    instances.erase(it);
                }
            }
            for (auto id : removed)
                game.scene.destroy(id);
        }
    }

    void start() {
        for (auto it = instances.begin(); it != instances.end();) {
            auto* entity = game.scene.find(it->first);
            if (!entity || !entity->script || entity->script->path != it->second.path) {
                it->second.call("OnDestroy");
                it = instances.erase(it);
            } else {
                ++it;
            }
        }
        // Snapshot new scripts. Anything created during OnStart can start next frame.
        std::vector<Id> pending;
        for (const auto& entity : game.scene.with(&Entity::script))
            if (!instances.contains(entity.id) && !entity.script->path.empty())
                pending.push_back(entity.id);
        for (auto id : pending) {
            if (game.destroy.contains(id))
                continue;
            const auto& path = game.scene.find(id)->script->path;
            auto [it, inserted] = instances.try_emplace(id, game, id, path);
            it->second.call("OnStart");
        }
        flush();
    }

    void notify(const char* callback, const std::string* action = nullptr) {
        for (auto& [id, script] : instances)
            if (!game.destroy.contains(id))
                script.call(callback, 0, action);
        flush();
    }

    void collision(Id receiver, Id other, const char* callback) {
        auto it = instances.find(receiver);
        if (it != instances.end() && !game.destroy.contains(receiver))
            it->second.call(callback, other);
    }
};

Scripts::Scripts(Scene& scene, const fs::path& assets, Physics& physics, Audio& audio, net::Network* network,
                 const std::map<std::string, std::vector<std::string>>* inputActions)
    : impl(std::make_unique<Impl>(scene, assets, physics, audio, network, inputActions)) {}
Scripts::~Scripts() = default;
void Scripts::start() {
    impl->start();
}
void Scripts::update(float dt, const Input& input) {
    impl->game.input = input;
    impl->game.dt = impl->game.frameDt = dt;
    impl->start();
    impl->notify("OnUpdate");
}
void Scripts::setFixedDelta(float dt) {
    impl->game.fixedDt = dt;
}
void Scripts::fixed(float dt) {
    impl->game.dt = dt;
    impl->notify("OnFixedUpdate");
}
void Scripts::collisions(const std::vector<Collision>& events) {
    for (auto [first, second, trigger] : events) {
        const char* callback = trigger ? "OnTriggerEnter" : "OnCollisionEnter";
        impl->collision(first, second, callback);
        impl->collision(second, first, callback);
    }
    impl->flush();
}
void Scripts::contacts(const std::vector<ContactEvent>& events) {
    for (const auto& event : events) {
        const char* callback = nullptr;
        if (event.trigger) {
            switch (event.phase) {
            case ContactPhase::Enter: callback = "OnTriggerEnter"; break;
            case ContactPhase::Stay: callback = "OnTriggerStay"; break;
            case ContactPhase::Exit: callback = "OnTriggerExit"; break;
            }
        } else {
            switch (event.phase) {
            case ContactPhase::Enter: callback = "OnCollisionEnter"; break;
            case ContactPhase::Stay: callback = "OnCollisionStay"; break;
            case ContactPhase::Exit: callback = "OnCollisionExit"; break;
            }
        }
        impl->collision(event.first, event.second, callback);
        impl->collision(event.second, event.first, callback);
    }
    impl->flush();
}
void Scripts::ui(const std::string& action) {
    impl->notify("OnUI", &action);
}
void Scripts::stop() {
    impl->game.stopping = true;
    for (auto& [id, script] : impl->instances)
        script.call("OnDestroy");
    impl->instances.clear();
    impl->flush();
}
bool Scripts::captureMouse() const {
    for (const auto& [id, script] : impl->instances)
        if (script.capture())
            return true;
    return false;
}
std::string Scripts::takeSceneRequest() {
    return std::exchange(impl->game.sceneRequest, {});
}

} // namespace vaelith
