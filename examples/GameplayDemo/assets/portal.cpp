#include <Vaelith.hpp>

void OnTriggerEnter(Object other) {
    if (other.Name() != "Player")
        return;
    if (FindObject("HUD").Text() == "Gems 2/2")
        LoadScene("level2.scene");
    else
        Log("The gate needs both gems.");
}
