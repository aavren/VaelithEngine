#include "engine/particles/Particles.hpp"

#include <algorithm>
#include <cmath>

namespace vaelith {

glm::vec3 Particles::randomPoint(EmissionShape shape) {
    if (shape == EmissionShape::Point)
        return glm::vec3(0);
    std::uniform_real_distribution<float> distribution(-1, 1);
    glm::vec3 point;
    do {
        point = {distribution(random), distribution(random), distribution(random)};
    } while (shape == EmissionShape::Sphere && glm::dot(point, point) > 1);
    return point;
}

void Particles::step(const Scene& scene, float dt) {
    std::erase_if(streams, [&](const auto& entry) {
        auto* entity = scene.find(entry.first);
        return !entity || !entity->emitter;
    });
    output.clear();
    constexpr int maxParticles = 100000;
    int remaining = maxParticles;
    for (const auto& [id, entity] : scene.entities) {
        if (!entity.emitter)
            continue;
        const auto& emitter = *entity.emitter;
        auto& stream = streams[id];
        for (auto& particle : stream.live) {
            particle.age += dt;
            particle.velocity += emitter.gravity * dt;
            particle.position += particle.velocity * dt;
        }
        std::erase_if(stream.live, [](const auto& particle) { return particle.age >= particle.lifetime; });

        const int limit = std::clamp(emitter.limit, 0, remaining);
        if (int(stream.live.size()) > limit)
            stream.live.resize(limit);
        float rate = std::isfinite(emitter.rate) ? std::clamp(emitter.rate, 0.0f, float(maxParticles)) : 0;
        stream.remainder += dt * rate;
        const int count = int(stream.remainder);
        stream.remainder -= count;
        const int births = std::min(count, limit - int(stream.live.size()));
        if (births > 0 && emitter.lifetime > 0) {
            const auto world = scene.world(id);
            for (int i = 0; i < births; ++i) {
                glm::vec3 offset = randomPoint(emitter.shape) * 0.5f;
                glm::vec3 position = world * glm::vec4(offset, 1);
                glm::vec3 velocity = emitter.velocity + emitter.spread * randomPoint(EmissionShape::Sphere);
                stream.live.push_back({position, velocity, 0, emitter.lifetime});
            }
        }
        remaining -= int(stream.live.size());
        for (const auto& particle : stream.live) {
            float t = particle.age / particle.lifetime;
            output.push_back({particle.position, glm::mix(emitter.startColor, emitter.endColor, t),
                              glm::mix(emitter.startSize, emitter.endSize, t), emitter.texture});
        }
    }
}

} // namespace vaelith
