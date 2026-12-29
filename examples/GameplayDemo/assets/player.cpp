#include <Vaelith.hpp>

// Project settings map these actions to WASD, arrows, Shift, Space and R.
namespace {
Vec3 spawn;
}

void Start() {
    spawn = self.position;
    MainCamera().rotation = {-19, 0, 0};
}

void FixedUpdate() {
    float x = IsActionDown("move_right") - IsActionDown("move_left");
    float z = IsActionDown("move_back") - IsActionDown("move_forward");
    self.MoveCharacter({x, 0, z}, IsActionDown("run"));
    if (IsActionPressed("jump"))
        self.Jump();
}

void Update() {
    MainCamera().position = self.position + Vec3{0, 3.4f, 9.5f};
    if (IsActionPressed("reset")) {
        FindObject("HUD").SetText("Gems 0/2");
        LoadScene("main.scene");
    } else if (self.position.y < -6) {
        self.position = spawn;
        self.SetVelocity({0, 0, 0});
    }
}
