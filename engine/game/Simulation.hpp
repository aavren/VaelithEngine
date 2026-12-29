#pragma once
#include "engine/core/Core.hpp"
#include "engine/networking/Network.hpp"
#include "engine/scene/Scene.hpp"
#include <map>
#include <memory>
#include <string>
#include <vector>
namespace vaelith {
struct SimStats {
    double physicsMs = 0, scriptMs = 0, networkMs = 0, audioMs = 0, particlesMs = 0;
};
struct Hit {
    Id id = 0;
    glm::vec3 point{0}, normal{0};
};
class Simulation {
  public:
    Simulation();
    ~Simulation();
    void start(Scene& scene, const fs::path& assets, bool scriptsBuilt = false);
    void stop();
    void pause(bool paused);
    void update(float dt, const Input& input);
    void setFixedRate(int hz); // fixed physics/script step, 10..240 Hz (default 60)
    void setInputActions(std::map<std::string, std::vector<std::string>> actions);
    SimStats stats() const;
    const std::vector<Particle>& particles() const;
    std::optional<Hit> raycast(glm::vec3 start, glm::vec3 end, Id ignore = 0) const;
    void play(Id id);
    void stopAudio(Id id);
    void volumes(float master, float music, float effects);
    void event(const std::string& action); // OnUI(action)
    std::string takeSceneRequest();        // consume relative path
    bool wantsMouseCapture() const;        // script CaptureMouse
    net::Network& network();               // server/client session bound to this scene
  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace vaelith
