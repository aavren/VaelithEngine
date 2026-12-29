#include <Vaelith.hpp>

void OnTriggerEnter(Object other) {
    if (other.Name() != "Player")
        return;
    FindObject("HUD").SetText("Demo complete! R resets");
    Log("Gameplay demo complete");
}
