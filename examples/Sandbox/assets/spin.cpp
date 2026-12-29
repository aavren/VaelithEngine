#include <Vaelith.hpp>
#include <cmath>

namespace {
bool spinning = true;

void interact() {
    // Cast along the camera's forward direction, ignoring the player.
    auto camera = MainCamera();
    float yaw = glm::radians(camera.rotation.y);
    float pitch = glm::radians(camera.rotation.x);
    Vec3 forward{-std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
    auto hit = Raycast(camera.position, camera.position + forward * 8.f, FindObject("Player").id);
    if (hit.id != self.id)
        return;

    spinning = !spinning;
    self.SetColor(spinning ? Vec3{0.2f, 0.8f, 1} : Vec3{1, 0.5f, 0.15f});
}
}

void Update() {
    if (IsKeyPressed(KEY_E))
        interact();
    if (spinning)
        self.rotation.y += 60 * DeltaTime();
}

void OnUI(std::string_view action) {
    if (action == "interact")
        interact();
}
