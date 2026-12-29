#pragma once
#include "engine/scene/Scene.hpp"
#include "engine/core/Core.hpp"
#include <optional>
#include <utility>

namespace vaelith::editor {
struct OrbitCamera {
    glm::vec3 eye{7,5,8};
    float yaw=-132,pitch=-22,focusDistance=10;
    Camera lens;
    void reset(const Scene& scene);
    // Local bounds let imported models frame around their real extents instead of their pivot.
    void frame(const Scene& scene, Id selection,
               std::optional<std::pair<glm::vec3,glm::vec3>> localBounds = {});
    void navigate(const Input& input,float dt,float speed,float sensitivity,bool look,bool pan);
    glm::vec3 forward() const;
    View matrices(float aspect) const;
    glm::vec3 placement(glm::vec2 mouse,glm::vec2 size) const;
};
}
