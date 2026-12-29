#pragma once
#include "engine/scene/Scene.hpp"
#include <map>
#include <random>

namespace vaelith {

class Particles {
  public:
    void step(const Scene& scene, float dt);
    const std::vector<Particle>& drawList() const { return output; }

  private:
    struct LiveParticle {
        glm::vec3 position, velocity;
        float age, lifetime;
    };
    struct Stream {
        float remainder = 0;
        std::vector<LiveParticle> live;
    };
    std::map<Id, Stream> streams;
    std::mt19937 random{42};
    std::vector<Particle> output;
    glm::vec3 randomPoint(EmissionShape shape);
};

} // namespace vaelith
