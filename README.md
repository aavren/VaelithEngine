<p align="center"><img src="docs/vaelith.svg" width="72" alt="Vaelith"></p>

# Vaelith Engine

Vaelith is a C++23 game engine for Linux. Build a scene, attach a C++ file to an object and press F5 to play. The editor and standalone player share the same simulation, renderer and project format.

[Getting started](GETTING_STARTED.md) · [Gameplay](docs/Gameplay.md) · [API](include/Vaelith.hpp) · [Dependencies](docs/Dependencies.md) · [Roadmap](ROADMAP.md)

![Vaelith editor showing the Celestial Foundry scene, hierarchy and inspector](docs/screenshots/editor.webp)

## Build and run

Use an X11 or Wayland desktop with OpenGL 4.6 Core, CMake 3.25+, Python 3.12+, Ninja and a C++23 compiler. Install dependencies on Arch Linux and launch the editor from the checkout.

```sh
sudo pacman -S --needed base-devel cmake ninja python curl pkgconf glfw glm openal libsndfile zlib minizip clang noto-fonts
./build.sh debug
./build.sh run
```

The first configure fetches pinned dependencies into `.deps/` and verifies SHA-256 checksums. The [project manager](docs/screenshots/manager.webp) lists recent projects and examples. Choose **New project** for a starter scene or open a `.vaelith` file. Only open trusted projects because native code executes in the editor process.

```sh
./build.sh run examples/GameplayDemo/GameplayDemo.vaelith --code player.cpp
./build.sh test
./build.sh sanitize
./build.sh export examples/GameplayDemo/GameplayDemo.vaelith dist/GameplayDemo
dist/GameplayDemo/play
```

The Linux export includes the player, compiled modules and game data. Use a fresh destination and install the matching [system libraries](docs/Dependencies.md) on the target machine. Run `python3 tools/install-desktop.py` after a Release build to register the launcher and project file type.

## Write a script

Right-click an object in Hierarchy and choose **Create and attach C++ script**. Each attachment has its own global variables. Callbacks are optional. This script moves an object along its local Z axis.

```cpp
#include <Vaelith.hpp>

void Start() {
    self.position = {0, 2, 0};
}

void Update() {
    if (IsKeyDown(KEY_W))
        self.position.z -= 3 * DeltaTime();
}
```

Use `FixedUpdate()` for physics and `OnTriggerEnter(Object other)` for pickups. The [beginner guide](GETTING_STARTED.md) walks through movement, collisions and export.

![Code workspace with the GameplayDemo character controller](docs/screenshots/ide.webp)

[Keyboard completion in the running editor](docs/screenshots/completion.webp)

| Shortcut | Action |
| --- | --- |
| F5 / F6 / Shift+F5 | Build and play / pause or resume / stop and restore |
| Ctrl+S | Save the scene or open scripts in the active workspace |
| Q / W / E / R | Select / move / rotate / scale |
| F / right mouse / middle mouse | Frame selection / fly / pan |
| Ctrl+P / Ctrl+F | Find a project file / search and replace in Code |
| Ctrl+Space / Tab / Escape | Complete / accept / dismiss |
| F12 / Shift+F12 | Definition / references |

## Examples

| [Sandbox](examples/Sandbox/Sandbox.vaelith) | [TwoD](examples/TwoD/TwoD.vaelith) |
| --- | --- |
| ![Third-person terrain gameplay](docs/screenshots/sandbox.webp) | ![Sprite platformer with three stars](docs/screenshots/platformer.webp) |
| WASD, mouse, Shift, Space, V to switch cameras, E to interact | A/D or arrows, Space to jump, R to replay |

- [GameplayDemo](examples/GameplayDemo/GameplayDemo.vaelith) has a character controller, trigger gems and a persistent HUD across two scenes. [Gameplay capture](docs/screenshots/gameplay.webp)
- [Showcase](examples/Showcase/Showcase.vaelith) demonstrates materials, lighting, animation and post-processing.
- [Multiplayer](examples/Multiplayer/Multiplayer.vaelith) demonstrates server-authoritative ENet replication.

## Engine and repository

- `editor/` contains docking, scene tools, undo history, asset management and the integrated C++ editor. Clangd supplies semantic completion, diagnostics, hover and navigation.
- `engine/` contains the scene model, OpenGL renderer, Bullet physics, audio, particles, terrain streaming and networking. Import OBJ and glTF models or build 2D worlds with sprites and tilemaps.
- `include/Vaelith.hpp` exposes the native API. Existing Lua projects still run. `runtime/` contains the standalone host.
- `examples/`, `tests/` and `tools/` contain sample projects, CTest suites and Linux packaging.

A project has a `.vaelith` file and an assets directory containing scenes, scripts and resources. The editor generates `assets/compile_commands.json` for clangd. Keep generated files out of version control.

## Current limits

Linux is the tested target. Windows and Vulkan are future work. Native exceptions are reported per attachment, but a crash or infinite loop can take down the host. Code supports UTF-8 files up to 2 MiB. Navigation covers project files and the public API. Connected clients use replicated state, and terrain collision loads near active cameras and bodies. See [verification](PROGRESS.md) and [remaining work](ROADMAP.md).

## License

The repository has no top-level engine license. Third-party libraries and fonts carry their own [license notices](docs/Dependencies.md).
