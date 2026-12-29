#include <Vaelith.hpp>
#include <algorithm>
#include <cmath>

namespace {
Vec3 spawn;
float yaw = 0, pitch = -10;
float health = 1;
double recoveryDelay = 0;
bool firstPerson = false;

void respawn() {
    self.position = spawn;
    self.SetVelocity({0, 0, 0});
    health = 1;
    recoveryDelay = 2;
}

void placeCamera() {
    auto camera = MainCamera();
    Vec3 eyes = self.position + Vec3{0, 0.65f, 0};
    camera.rotation = {pitch, yaw, 0};
    if (firstPerson) {
        camera.position = eyes;
        self.SetVisible(false);
        return;
    }

    // Follow over the right shoulder. Shorten the boom when a wall blocks it.
    float angle = glm::radians(yaw);
    float tilt = glm::radians(pitch);
    Vec3 right{std::cos(angle), 0, -std::sin(angle)};
    Vec3 forward{-std::sin(angle) * std::cos(tilt), std::sin(tilt), -std::cos(angle) * std::cos(tilt)};
    Vec3 boom = right * 0.8f - forward * 3.8f;
    float reach = 1;
    while (reach > 0 && Raycast(eyes, eyes + boom * reach, self.id))
        reach -= 0.1f;
    camera.position = eyes + boom * std::max(0.f, reach);
    self.SetVisible(reach > 0.2f);

    // Keep both views pointed at the same spot in front of the player.
    float distance = 2.8f + 3.8f * reach;
    float shoulder = 0.8f * reach;
    float horizontal = distance * std::cos(tilt);
    camera.rotation.y += glm::degrees(std::atan2(shoulder, horizontal));
    camera.rotation.x = glm::degrees(std::atan2(forward.y * distance, std::hypot(horizontal, shoulder)));
}

void switchView() {
    firstPerson = !firstPerson;
    FindObject("Status").SetText(firstPerson ? "First person" : "Third person");
    placeCamera();
}
}

void Start() {
    spawn = self.position;
    CaptureMouse(true);
    placeCamera();
}

void Update() {
    if (self.position.y < -12)
        respawn();
    if (recoveryDelay > 0)
        recoveryDelay -= DeltaTime();
    else
        health = std::min(1.f, health + 0.06f * DeltaTime());
    FindObject("Health").SetProgress(health);

    auto mouse = GetMouseDelta();
    yaw -= mouse.x * 0.15f;
    pitch = std::clamp(pitch - mouse.y * 0.15f, -75.f, 75.f);
    self.rotation = {0, yaw, 0};
    if (IsKeyPressed(KEY_V))
        switchView();
    if (IsKeyPressed(KEY_SPACE) && self.Jump(5.5f))
        self.PlayAudio();
    placeCamera();
}

void FixedUpdate() {
    float right = IsKeyDown(KEY_D) - IsKeyDown(KEY_A);
    float ahead = IsKeyDown(KEY_W) - IsKeyDown(KEY_S);
    float speed = IsKeyDown(KEY_LEFT_SHIFT) ? 7.f : 4.f;
    speed /= std::max(1.f, std::hypot(right, ahead));
    float angle = glm::radians(yaw);
    self.Move(speed * (right * std::cos(angle) - ahead * std::sin(angle)),
              speed * (-right * std::sin(angle) - ahead * std::cos(angle)));
}

void OnCollisionEnter(Object other) {
    if (recoveryDelay > 0 || (other.Name() != "Ball" && other.Name() != "Crate"))
        return;
    health -= 0.2f;
    recoveryDelay = 1.5f;
    if (health < 0.001f)
        respawn();
    FindObject("Health").SetProgress(health);
}

void OnUI(std::string_view action) {
    if (action == "view")
        switchView();
}
