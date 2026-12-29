#pragma once
#include "engine/scripting/Scripts.hpp"
#include "engine/networking/Network.hpp"
#include <map>
#include <set>

namespace vaelith {

// One play session. Native modules reach it through vaelith::Host.
struct ScriptContext {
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

} // namespace vaelith
