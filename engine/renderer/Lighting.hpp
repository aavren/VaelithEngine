#pragma once
#include "engine/renderer/Program.hpp"
#include "engine/renderer/Targets.hpp"
#include <array>

namespace vaelith::gl {
class Lighting {
public:
    Lighting();
    void prepare(const Scene& scene,const View& view);
    void bind(Program& program) const;
    std::array<glm::mat4,4> cascadeVP{glm::mat4(1),glm::mat4(1),glm::mat4(1),glm::mat4(1)};
    glm::vec4 cascadeSplits{1,1,1,1};
    glm::mat4 shadowVP{1}; // first cascade, kept for tooling compatibility
    int cascades=0;
    std::unique_ptr<ShadowBuffer> shadow;
private:
    // Each vec4 is aligned to the std140 block used in surface.frag.
    struct GpuLight {
        glm::vec4 positionType,directionCosine,radianceRange;
    };
    static constexpr int limit=16;
    Buffer lights;
    Texture fallbackDepth;
    int count=0,shadowCaster=-1;
};
}
