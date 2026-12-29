# Your first Vaelith game

This guide uses the starter cube as a player. You will build a small physics scene, attach a C++ script and export a Linux game. Open only projects you trust. Native scripts run with the same permissions as the editor.

## 1. Build and launch

Use a Linux desktop with OpenGL 4.6 Core. On Arch Linux, install the build tools and system libraries.

```sh
sudo pacman -S --needed base-devel cmake ninja python curl pkgconf glfw glm openal libsndfile zlib minizip clang noto-fonts
git clone https://github.com/aavren/VaelithEngine.git
cd VaelithEngine
make build
make install
~/.local/bin/vaelith
```

`make install` puts the editor and player under `~/.local` and registers the launcher. `make update` rebuilds and replaces that copy. The first build downloads and checks the pinned dependencies. If you already have the checkout, start in its directory. A checkout with a local toolchain under `.local/toolchain/usr` can use `./build.sh` directly. The editor uses `clangd` from PATH for completion and navigation. Ctrl++ and Ctrl+- scale the interface. When Code has focus they scale the code font instead. Ctrl+0 resets the active scale. Both values are saved.

## 2. Create a project

Choose **New project**, select a parent directory and enter `FirstGame`. The editor creates `FirstGame/FirstGame.vaelith` and an `assets` directory. The starter scene contains Cube, Ground, Sun and Camera. Save scene changes with **Ctrl+S** while the Scene workspace has focus.

## 3. Add an object

Choose **Create → 3D objects → Sphere**. Select the sphere in Hierarchy, press **F2** and name it `Beacon`. In Inspector set Position to `2, 0.5, 0`. Right-click the sphere and choose **Add component → Collider**. Set its type to Sphere. A collider without a Rigidbody acts as a static obstacle.

## 4. Attach a script

Right-click **Cube** in Hierarchy and choose **Create and attach C++ script**. Enter `Player.cpp` and confirm. The editor opens the file in Code. A script attachment stores a path relative to the project's assets.

Code has its own project explorer. It lists C++ sources under assets, including scripts that are not attached to an object, plus nested folders and the project file. Search filters the list. Double-click or select a file to open it. Right-click to create a script, header or folder, rename, delete, reveal the file, or attach it to the selected object. Completion opens while you type. Ctrl+S formats the active C++ file with clang-format and saves it. Scene, Game and Code keep open files, unsaved edits and caret positions when you switch.

## 5. Move the player

Replace the template with this script. The engine calls `FixedUpdate` once per physics tick. The movement helper handles acceleration and running speed.

```cpp
#include <Vaelith.hpp>

void FixedUpdate() {
    float x = IsKeyDown(KEY_D) - IsKeyDown(KEY_A);
    float z = IsKeyDown(KEY_S) - IsKeyDown(KEY_W);
    self.MoveCharacter({x, 0, z}, IsKeyDown(KEY_LEFT_SHIFT));
    if (IsKeyPressed(KEY_SPACE))
        self.Jump();
}

void OnCollisionEnter(Object other) {
    Log("Touched " + other.Name());
}
```

Press **Ctrl+S** in Code to save scripts. Type `self.` to explore object members. Inside `IsKeyPressed(`, use **Ctrl+Space** to request completion, arrow keys to navigate, **Tab** or **Enter** to accept and **Escape** to dismiss. The Code toolbar has **Shortcuts** for changing bindings.

## 6. Add physics

Select **Cube**. It already has a box collider. Use **Add component** to add **Rigidbody** and **Character controller**. Keep the body Dynamic and enable **Lock rotation**. Ground already has a static body and collider. Return to Scene and press **Ctrl+S** to save the attachments and components.

Use **View → Physics colliders** to inspect contact shapes. For collectibles, enable **Trigger** on a collider and handle `OnTriggerEnter(Object other)` instead of a solid collision. See the [gem script](../examples/GameplayDemo/assets/gem.cpp) for a working example.

## 7. Run the game

Press **F5**. The editor saves open scripts, builds changed sources and runs a copy of the scene. Click Game for keyboard input. Move with WASD, hold Shift to run and press Space to jump after landing. Move into the sphere and check Console for `Touched Beacon`.

**F6** pauses or resumes. **Shift+F5** stops and restores the edit scene. If compilation fails, select a diagnostic in Problems to jump to the source. Fix the line and press F5 again. Use **Build** to check scripts without entering play.

## 8. Export a standalone game

Save the scene and scripts first. From the repository directory, adjust the project path if you chose a different parent. Use a fresh output directory.

```sh
./build.sh export "$HOME/FirstGame/FirstGame.vaelith" dist/FirstGame
dist/FirstGame/play
```

The export builds the Release player and stages the project, scripts, compiled modules, assets, shaders, fonts and dependency notices. The destination machine needs the matching Linux shared libraries and OpenGL driver listed in [Dependencies](architecture/Dependencies.md). The player uses the packaged modules. Re-export after editing source files.

## Next steps

Open **GameplayDemo** for input actions, trigger pickups and scene changes, **Sandbox** for terrain and camera controls, or **TwoD** for a platformer. The [public API](../include/Vaelith.hpp) lists the available functions. `Start()`, `Update()` and `FixedUpdate()` are optional. Each attachment gets its own script globals. Use `FindObject("Camera")` for named objects and check the returned object before using its properties. Look it up again after deletion or a scene change.
