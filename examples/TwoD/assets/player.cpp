#include <Vaelith.hpp>

namespace {
int stars = 0;

void updateHUD() {
    auto message = "Stars " + std::to_string(stars) + "/3";
    if (stars == 3)
        message = "All stars collected!  R to replay";
    FindObject("Score").SetText(message);
    FindObject("Energy").SetProgress(stars / 3.f);
}
}

void Start() {
    updateHUD();
}

void OnTriggerEnter(Object other) {
    if (other.Name().starts_with("Star ")) {
        other.Destroy();
        ++stars;
        updateHUD();
    }
}

void Update() {
    if (self.position.y < -7) {
        self.position = {-6, -2.5f, 0};
        self.SetVelocity({0, 0, 0});
    }
    if (stars == 3 && IsKeyPressed(KEY_R))
        LoadScene("main.scene");
    if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_UP))
        self.Jump(6);
}

void FixedUpdate() {
    bool left = IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT);
    bool right = IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT);
    self.Move((right - left) * 4.f, 0);
}
