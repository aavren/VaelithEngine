#pragma once
#include "engine/core/Core.hpp"
#include "engine/scene/Scene.hpp"
#include <memory>
namespace vae {
struct SimStats {
    double physicsMs = 0, scriptMs = 0;
};
struct Hit {
    Id id = 0;
    glm::vec3 point{0}, normal{0};
};
class Simulation {
  public:
    Simulation();
    ~Simulation();
    void start(Scene& scene, const fs::path& assets);
    void stop();
    void pause(bool paused);
    void update(float dt, const Input& input);
    SimStats stats() const;
    const std::vector<Particle>& particles() const;
    std::optional<Hit> raycast(glm::vec3 start, glm::vec3 end, Id ignore = 0) const;
    void play(Id id);
    void stopAudio(Id id);
    void volumes(float master, float music, float effects);
    void event(const std::string& action); // OnUI(action)
    std::string takeSceneRequest();        // consume relative path
    bool wantsMouseCapture() const;        // Lua capture_mouse
  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace vae
