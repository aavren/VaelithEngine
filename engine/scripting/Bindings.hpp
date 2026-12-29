#pragma once
#include "engine/scripting/Scripts.hpp"
#include "engine/networking/Network.hpp"
#include <lua.hpp>
#include <map>
#include <set>

namespace vae::lua {

struct Game {
    Scene& scene;
    const fs::path& assets;
    Physics& physics;
    Audio& audio;
    net::Network* network = nullptr;
    const std::map<std::string, std::vector<std::string>>* inputActions = nullptr;
    Input input{};
    float dt = 0, frameDt = 0, fixedDt = 1.f / 60;
    bool stopping = false;
    std::set<Id> destroy{};
    std::string sceneRequest{};
};

struct Instance {
    Game& game;
    Id id;
    std::string path;
    bool capture = false;
    bool failed = false;
    lua_State* state = nullptr;
    size_t bytes = 0;
    int instructions = 0;
    const char* callback = nullptr;
    const std::string* action = nullptr;
    Id other = 0;

    Instance(Game& game, Id id, const std::string& path);
    ~Instance();
    void call(const char* function, Id other = 0, const std::string* action = nullptr);
    void run(lua_CFunction entry);
    void fail(const std::string& reason);
};

inline Instance& instance(lua_State* state) {
    return **static_cast<Instance**>(lua_getextraspace(state));
}

void registerFunctions(lua_State* state);
} // namespace vae::lua
