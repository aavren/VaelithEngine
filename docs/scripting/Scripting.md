# C++ scripting

Vaelith gameplay scripts are ordinary C++23 files. Include `<Vaelith.hpp>`, define the callbacks you need, and attach the file to an object. There is no Lua runtime.

```cpp
#include <Vaelith.hpp>

void Start() {
    self.position = {0, 2, 0};
}

void Update() {
    if (IsKeyDown(KEY_W))
        self.position.z -= 3 * DeltaTime();
}

void FixedUpdate() {
    self.MoveCharacter({1, 0, 0}, IsActionDown("sprint"));
}
```

Each attachment is its own shared library, so global variables are not shared between objects. Callbacks are optional. A missing function is skipped. An exception disables that attachment and is written to the log; other scripts keep running. A compile error stops play and leaves the source file unchanged.

A `.lua` path is not loaded. The file is left on disk and the log says to rewrite it as C++.

## Callbacks

The host calls these names. Define only the ones you use.

| Function | When it runs |
| --- | --- |
| `Start()` | Once when the attachment starts. |
| `Update()` | Once per frame. Read one-shot input here. |
| `FixedUpdate()` | Before each physics step. Move characters and apply physics here. |
| `OnCollisionEnter(Object)` | A new solid contact. Both objects are notified. |
| `OnCollisionStay(Object)` | While a solid contact remains. |
| `OnCollisionExit(Object)` | After a solid contact separates. |
| `OnTriggerEnter(Object)` | A new trigger overlap. |
| `OnTriggerStay(Object)` | While a trigger overlap remains. |
| `OnTriggerExit(Object)` | After a trigger overlap ends. |
| `OnUI(std::string_view)` | A UI action, including while paused. |
| `OnDestroy()` | When the attachment or play session stops. |

`self` is the attached object. `FindObject("Name")` returns another object, or an empty object when the name is missing. Check it with `if (object)` before use. Positions, rotations and scale are local. Rotations are degrees. The camera looks along local negative Z, with Y up.

`Destroy()` removes the object after the current callback phase, including descendants. `LoadScene("level.scene")` requests a project-relative scene. Paths that escape the asset directory are ignored.

## Input, physics and scenes

`IsKeyDown(KEY_W)` and `IsKeyPressed(KEY_SPACE)` use the same physical key codes as the editor. `IsMouseDown(MOUSE_LEFT)` uses button 0. `IsActionDown("sprint")` and `IsActionPressed("hop")` read the project's input actions. `GetMouseDelta()` is the mouse movement since the last frame. `CaptureMouse(true)` hides the cursor for a first-person camera.

`MoveCharacter(direction, run)` and `Jump(speed)` require a dynamic body and a Character controller. Call them from `FixedUpdate`. Let the body settle on a solid floor before jumping. Collision is discrete, so keep a fast object from moving farther in one tick than the wall is thick.

`Raycast(start, end, ignore)` returns the first object hit, or an empty object. Layers and masks are 16-bit flags. A collision requires each collider's mask to contain a bit from the other's layer.

Persistent entities, and their descendants, are copied into the next scene. Scripts restart, so durable values belong in components such as UI text. Read and write them with `Text()` and `SetText()`.

The examples are the shortest working reference:

| Project | Scripts |
| --- | --- |
| Sandbox | [player.cpp](../../examples/Sandbox/assets/player.cpp), [spin.cpp](../../examples/Sandbox/assets/spin.cpp) |
| TwoD | [player.cpp](../../examples/TwoD/assets/player.cpp) |
| Showcase | [orbit.cpp](../../examples/Showcase/assets/orbit.cpp) |
| GameplayDemo | [player.cpp](../../examples/GameplayDemo/assets/player.cpp), [gem.cpp](../../examples/GameplayDemo/assets/gem.cpp), [portal.cpp](../../examples/GameplayDemo/assets/portal.cpp), [goal.cpp](../../examples/GameplayDemo/assets/goal.cpp) |

Clangd reads `assets/compile_commands.json`, which the editor refreshes when scripts change. Hover and completion use the comments in `include/Vaelith.hpp`.
