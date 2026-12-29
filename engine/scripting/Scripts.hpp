#pragma once
#include "engine/audio/Audio.hpp"
#include "engine/physics/Physics.hpp"

namespace vae {
namespace net {
class Network;
}

// One independent Lua state or native module per scripted entity. All callbacks run on the game thread.
class Scripts {
  public:
    Scripts(Scene& scene, const fs::path& assets, Physics& physics, Audio& audio,
            net::Network* network = nullptr,
            const std::map<std::string, std::vector<std::string>>* inputActions = nullptr);
    ~Scripts();
    void start();
    void update(float dt, const Input& input);
    void fixed(float dt);
    void setFixedDelta(float dt);
    void collisions(const std::vector<Collision>& events);
    void contacts(const std::vector<ContactEvent>& events);
    void ui(const std::string& action);
    void stop();
    bool captureMouse() const;
    std::string takeSceneRequest();

  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace vae
