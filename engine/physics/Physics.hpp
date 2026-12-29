#pragma once
#include "engine/game/Simulation.hpp"
#include <memory>

namespace vaelith {

enum class ContactPhase { Enter, Stay, Exit };
struct Collision {
    Id first, second;
    bool trigger;
};
struct ContactEvent {
    Id first = 0, second = 0;
    bool trigger = false;
    ContactPhase phase = ContactPhase::Enter;
};

// A single Bullet world, with the Scene as the source of truth for authored changes.
class Physics {
  public:
    Physics(Scene& scene, const fs::path& assets);
    ~Physics();
    void sync();
    // Advance one fixed step. Returns new solid/trigger contacts (enter events).
    std::vector<Collision> step(float dt);
    // Enter, stay and exit events produced by the last step.
    const std::vector<ContactEvent>& events() const;
    // Solid and trigger pairs currently overlapping after the last step.
    std::vector<Collision> contacts() const;
    std::optional<Hit> raycast(glm::vec3 start, glm::vec3 end, Id ignore = 0, int mask = 65535,
                               bool triggers = true) const;
    std::optional<Hit> sphereCast(float radius, glm::vec3 start, glm::vec3 end, Id ignore = 0,
                                  int mask = 65535, bool triggers = true) const;
    bool grounded(Id id) const;
    bool force(Id id, glm::vec3 value, bool impulse);
    // CharacterController helpers: desired planar movement is applied at the next fixed step.
    bool characterMove(Id id, glm::vec3 direction, bool run);
    bool characterJump(Id id);

  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace vaelith
