<p align="center"><img src="docs/vaelith.svg" width="72" alt="Vaelith"></p>

# Vaelith Engine

Vaelith is a C++23 game engine for Linux. Build a scene, attach a C++ file to an object and press F5 to play. The editor and standalone player share the same simulation, renderer and project format.

[Getting started](docs/GETTING_STARTED.md) · [Scripting](docs/scripting/Scripting.md) · [Editor](docs/editor/Editor.md) · [API](include/Vaelith.hpp) · [Dependencies](docs/architecture/Dependencies.md) · [Roadmap](docs/ROADMAP.md)

![Vaelith editor in the Obsidian theme, showing the Celestial Foundry scene](docs/screenshots/editor.webp)

## Install

The current prerelease is [v0.1.0-alpha.1](https://github.com/aavren/VaelithEngine/releases/tag/v0.1.0-alpha.1). It is an alpha build tested on Arch Linux x86_64 with OpenGL 4.6. It is not a universal Linux package.

Inspect the installer, then run it. It does not need sudo and does not change existing projects.

```sh
curl -fsSL -o install.sh https://github.com/aavren/VaelithEngine/releases/download/v0.1.0-alpha.1/install.sh
less install.sh
sh install.sh
vaelith
```

Or download the [AppImage](https://github.com/aavren/VaelithEngine/releases/download/v0.1.0-alpha.1/VaelithEngine-0.1.0-alpha.1-linux-x86_64.AppImage), mark it executable and launch it. If FUSE is missing, run it with `--appimage-extract` and start `squashfs-root/AppRun`.

Script compilation needs `g++` or `clang++`. Completion needs `clangd`, and format-on-save needs `clang-format`. On Arch Linux: `sudo pacman -S --needed base-devel clang libsndfile zlib`. The editor says so when a tool is missing.

## Build from source

Use an X11 or Wayland desktop with OpenGL 4.6 Core, CMake 3.25+, Python 3.12+, Ninja and a C++23 compiler. Install dependencies on Arch Linux and launch the editor from the checkout.

```sh
sudo pacman -S --needed base-devel cmake ninja python curl pkgconf glfw glm openal libsndfile zlib minizip clang noto-fonts
make build
make install
```

`make build` compiles a Release build. `make install` installs it for the current user under `~/.local` and registers the desktop launcher. `make update` rebuilds and replaces that installation. Use `sudo make install PREFIX=/usr/local` for a system-wide copy. `./build.sh` remains available for Debug, tests and export.

The first configure fetches pinned dependencies into `.deps/` and verifies SHA-256 checksums. The [project manager](docs/screenshots/manager.webp) lists recent projects and examples. The interface is Obsidian: graphite panels with muted purple only for selection and focus. Ctrl++ and Ctrl+- scale the editor, or the code font when Code is focused. Ctrl+0 resets. Scale is saved in editor preferences. Choose **New project** for a starter scene or open a `.vaelith` file. Only open trusted projects because native code executes in the editor process.

```sh
./build.sh run examples/GameplayDemo/GameplayDemo.vaelith --code player.cpp
./build.sh test
./build.sh sanitize
./build.sh export examples/GameplayDemo/GameplayDemo.vaelith dist/GameplayDemo
dist/GameplayDemo/play
```

The Linux export includes the player, compiled modules and game data. Use a fresh destination and install the matching [system libraries](docs/architecture/Dependencies.md) on the target machine. `make install` registers the launcher. `python3 tools/install-desktop.py` does the same after a Release build.

## Write a script

Open **Code** to browse every script in the project, including files that are not attached to an object. The explorer shows nested folders, headers and project files, and can create, rename, delete or attach a script. Right-click an object in Hierarchy and choose **Create and attach C++ script** to start from the scene instead. Each attachment has its own global variables. Callbacks are optional. This script moves an object along its local Z axis.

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

Use `FixedUpdate()` for physics and `OnTriggerEnter(Object other)` for pickups. `IsMouseDown(MOUSE_LEFT)` reads the same button indices as the editor. Completion appears as you type, and Ctrl+S formats the file with clang-format before saving. The [beginner guide](docs/GETTING_STARTED.md) walks through movement, collisions and export.

![Code workspace with the GameplayDemo character controller](docs/screenshots/ide.webp)

[Keyboard completion in the running editor](docs/screenshots/completion.webp)

| Shortcut | Action |
| --- | --- |
| F5 / F6 / Shift+F5 | Build and play / pause or resume / stop and restore |
| Ctrl+S / Ctrl+Shift+S | Format and save the active script, or save the scene / save all scripts |
| Q / W / E / R | Select / move / rotate / scale |
| F / right mouse / middle mouse | Frame selection / fly / pan |
| Ctrl+P / Ctrl+F | Find a project file / search and replace in Code |
| Ctrl+Space / Tab / Escape | Complete / accept / dismiss |
| Ctrl++ / Ctrl+- / Ctrl+0 | Scale the editor, or the code font when Code is focused |
| F12 / Shift+F12 | Definition / references |

## Examples

| [Sandbox](examples/Sandbox/Sandbox.vaelith) | [TwoD](examples/TwoD/TwoD.vaelith) |
| --- | --- |
| ![Third-person terrain gameplay](docs/screenshots/sandbox.webp) | ![Sprite platformer with three stars](docs/screenshots/platformer.webp) |
| WASD, mouse, Shift, Space, V to switch cameras, E to interact | A/D or arrows, Space to jump, R to replay |

The Game tab is the embedded gameplay viewport. Scene and Code keep separate layouts, and open scripts stay put when you switch.

![Sandbox running in the editor viewport](docs/screenshots/viewport.webp)

- [GameplayDemo](examples/GameplayDemo/GameplayDemo.vaelith) has a character controller, trigger gems and a persistent HUD across two scenes. [Gameplay capture](docs/screenshots/gameplay.webp)
- [Showcase](examples/Showcase/Showcase.vaelith) demonstrates materials, lighting, animation and post-processing.
- [Multiplayer](examples/Multiplayer/Multiplayer.vaelith) demonstrates server-authoritative ENet replication.

## Engine and repository

- `editor/` contains docking, scene tools, undo history, asset management and the integrated C++ editor. Clangd supplies semantic completion, diagnostics, hover and navigation.
- `engine/` contains the scene model, OpenGL renderer, Bullet physics, audio, particles, terrain streaming and networking. Import OBJ and glTF models or build 2D worlds with sprites and tilemaps.
- `include/Vaelith.hpp` is the public C++ API. Gameplay scripts are native modules. Lua projects are not loaded; the source file is left in place and the log explains how to rewrite it. `runtime/` contains the standalone host.
- `examples/`, `tests/` and `tools/` contain sample projects, CTest suites and Linux packaging.

A project has a `.vaelith` file and an assets directory containing scenes, scripts and resources. The editor generates `assets/compile_commands.json` for clangd. Keep generated files out of version control.

## Current limits

This is an alpha. Linux x86_64 is the tested target, and the published binary was tested on Arch Linux. Windows and Vulkan are future work. Other distributions were not tested. Native exceptions are reported per attachment, but a crash or infinite loop can take down the host. Code supports UTF-8 files up to 2 MiB. Navigation covers project files and the public API. Connected clients use replicated state, and terrain collision loads near active cameras and bodies. Clone from `https://github.com/aavren/VaelithEngine.git`. See [verification](docs/handoffs/PROGRESS.md) and [remaining work](docs/ROADMAP.md).

## License

The repository has no top-level engine license. Third-party libraries and fonts carry their own [license notices](docs/architecture/Dependencies.md).
