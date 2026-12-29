#include "engine/scripting/Bindings.hpp"

#include "engine/scripting/Native.hpp"
#include <cstdlib>
#include <variant>
#include <stdexcept>
#include <utility>

namespace vae::lua {
namespace {

void* allocate(void* context, void* data, size_t oldSize, size_t newSize) {
    auto& instance = *static_cast<Instance*>(context);
    if (!data)
        oldSize = 0; // Lua passes a type tag for new allocations.
    if (!newSize) {
        instance.bytes -= oldSize;
        std::free(data);
        return nullptr;
    }
    constexpr size_t limit = 8 * 1024 * 1024;
    if (newSize > limit - (instance.bytes - oldSize))
        return nullptr;
    void* memory = std::realloc(data, newSize);
    if (memory)
        instance.bytes = instance.bytes - oldSize + newSize;
    return memory;
}

void instructionLimit(lua_State* state, lua_Debug*) {
    if ((instance(state).instructions -= 1000) <= 0)
        luaL_error(state, "instruction limit exceeded");
}

int trace(lua_State* state) {
    const char* message = lua_tostring(state, 1);
    luaL_traceback(state, state, message ? message : "Lua error", 1);
    return 1;
}

// Initialization and callback lookup both run inside protected calls. Even a
// script that runs out of memory while constructing arguments fails locally.
int initialize(lua_State* state) {
    const luaL_Reg libraries[] = {{"_G", luaopen_base},       {"math", luaopen_math},
                                  {"string", luaopen_string}, {"table", luaopen_table},
                                  {"utf8", luaopen_utf8},     {nullptr, nullptr}};
    for (auto* lib = libraries; lib->name; ++lib) {
        luaL_requiref(state, lib->name, lib->func, 1);
        lua_pop(state, 1);
    }
    // Lua disables instruction hooks while running finalizers. Keep scripts from
    // installing an unbounded __gc callback via setmetatable.
    for (auto name :
         {"dofile", "loadfile", "load", "collectgarbage", "pcall", "xpcall", "print", "setmetatable"}) {
        lua_pushnil(state);
        lua_setglobal(state, name);
    }
    registerFunctions(state);
    lua_pushinteger(state, lua_Integer(instance(state).id));
    lua_setglobal(state, "self");
    return 0;
}

int dispatch(lua_State* state) {
    const auto& script = instance(state);
    lua_getglobal(state, script.callback);
    if (lua_isnil(state, -1))
        return 0;
    int args = 0;
    if (script.action) {
        lua_pushlstring(state, script.action->data(), script.action->size());
        args = 1;
    } else if (script.other) {
        lua_pushinteger(state, lua_Integer(script.other));
        args = 1;
    } else if (std::string_view(script.callback) == "OnUpdate" ||
               std::string_view(script.callback) == "OnFixedUpdate") {
        lua_pushnumber(state, script.game.dt);
        args = 1;
    }
    lua_call(state, args, 0);
    return 0;
}

} // namespace

Instance::Instance(Game& game, Id id, const std::string& path) : game(game), id(id), path(path) {
    try {
        auto file = assetPath(game.assets, path);
        if (file.empty() || file.extension() != ".lua")
            throw std::runtime_error("expected a project-relative .lua path");
        if (fs::file_size(file) > 1024 * 1024)
            throw std::runtime_error("script is larger than 1 MiB");
        const auto text = readText(file);
        state = lua_newstate(allocate, this);
        if (!state)
            throw std::runtime_error("could not initialize Lua");
        *static_cast<Instance**>(lua_getextraspace(state)) = this;
        run(initialize);
        if (failed)
            return;
        if (luaL_loadbufferx(state, text.data(), text.size(), path.c_str(), "t") != LUA_OK) {
            fail(lua_tostring(state, -1));
            return;
        }
        run(nullptr);
    } catch (const std::exception& e) {
        fail(e.what());
    }
}

Instance::~Instance() {
    if (state)
        lua_close(state);
}

void Instance::fail(const std::string& reason) {
    failed = true;
    capture = false;
    error("Lua " + path + " (entity " + std::to_string(id) + "): " + reason);
}

void Instance::run(lua_CFunction entry) {
    instructions = 200000;
    lua_sethook(state, instructionLimit, LUA_MASKCOUNT, 1000);
    lua_pushcfunction(state, trace);
    if (entry)
        lua_pushcfunction(state, entry);
    else
        lua_insert(state, -2); // Already loaded the chunk, put the trace handler beneath it.
    if (lua_pcall(state, 0, 0, 1) != LUA_OK) {
        const char* message = lua_tostring(state, -1);
        fail(message ? message : "unknown script error");
    }
    lua_settop(state, 0);
}

void Instance::call(const char* function, Id otherId, const std::string* uiAction) {
    if (failed)
        return;
    callback = function;
    other = otherId;
    action = uiAction;
    run(dispatch);
}

} // namespace vae::lua

namespace vae {

struct Attachment {
    std::string path;
    std::variant<std::monostate, lua::Instance, NativeScript> instance;

    Attachment(lua::Game& game, Id id, const std::string& source)
        : path(source) {
        if (fs::path(source).extension() == ".cpp")
            instance.emplace<NativeScript>(game, id, source);
        else
            instance.emplace<lua::Instance>(game, id, source);
    }

    void call(const char* function, Id other = 0, const std::string* action = nullptr) {
        if (auto* script = std::get_if<lua::Instance>(&instance))
            script->call(function, other, action);
        else
            std::get<NativeScript>(instance).call(function, other, action);
    }

    bool capture() const {
        if (auto* script = std::get_if<lua::Instance>(&instance))
            return script->capture;
        return std::get<NativeScript>(instance).capturesMouse();
    }
};

struct Scripts::Impl {
    fs::path assets;
    lua::Game game;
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

Scripts::Scripts(Scene& scene, const fs::path& assets, Physics& physics, Audio& audio,
                 net::Network* network,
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

} // namespace vae
