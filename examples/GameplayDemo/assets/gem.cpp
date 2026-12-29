#include <Vaelith.hpp>

// Both gems share this script. The persistent HUD carries the score into level two.
void OnTriggerEnter(Object other) {
    if (other.Name() != "Player")
        return;

    auto hud = FindObject("HUD");
    int count = hud.Text() == "Gems 1/2" ? 2 : 1;
    hud.SetText("Gems " + std::to_string(count) + "/2");
    Log("Collected gem " + std::to_string(count) + "/2");
    self.Destroy();
}
