#include <Vaelith.hpp>
#include <cmath>

// Animate the light independently of the camera.
void Update() {
    static float angle = 0;
    angle += 0.7f * DeltaTime();
    self.position = {3.5f * std::cos(angle), 1, 3.5f * std::sin(angle)};
}
