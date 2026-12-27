# Vaelith Engine

Vaelith is a Linux desktop game engine written in modern C++23. It combines a docking editor, an OpenGL 4.6 renderer, Bullet physics, Lua gameplay scripting, OpenAL audio, particles, game UI, terrain streaming, authoritative ENet multiplayer and a standalone runtime built from the same scene model.

## Features

- **Scene and assets**: value-based ECS scene format, JSON scenes/projects/materials, prefabs with root overrides and refresh, stable IDs, safe saves, persistent entities across scene changes and OBJ/glTF/GLB import.
- **Rendering**: OpenGL 4.6 Core with shadow maps, Lit/Toon/PBR/Unlit materials, normal and specular maps, bloom, FXAA, tone mapping, sky, grid, markers, sprites, tilemaps, collider debug overlays and viewport picking.
- **Editor**: docking workspace with Scene and Game viewports, hierarchy search, multi-selection, inspector, asset browser with search/type filters and material previews, live console, profiler, scene statistics, project settings, gizmos, undo/redo, drag-and-drop parenting/import, non-destructive animation preview and clear EDIT/PLAY/PAUSED state.
- **Animation and gameplay**: skeletal animations with blending, fixed-step Bullet physics, contact Enter/Stay/Exit callbacks, raycasts, spherecasts, triggers, layers/masks, character controller, configurable gravity, Lua 5.4 scripting, configurable input actions, audio, particles, sprites/HUD and streaming terrain.
- **Multiplayer**: server-authoritative ENet replication integrated into `Simulation` and the runtime with hosting/joining, spawn/destroy/transform sync, ownership, interpolation, ping/packet stats, Lua bindings, runtime console commands and an editor playtest panel.
- **Runtime**: standalone player with pause, scene switching with persistent entities, in-game developer console, profiler overlay with rolling frame graph and physics debug view.
- **Testing and export**: Debug/Release builds, 12 CTest suites including editor/runtime/multiplayer/export smoke tests, ASan/UBSan build and Linux export staging.

## Requirements

- Linux with a Wayland or X11 session and an OpenGL 4.6 Core GPU driver
- CMake 3.25+, Ninja, Python 3.12+, pkg-config and a C++23 compiler
- System development packages: GLFW 3.4+, GLM, OpenAL Soft, libsndfile, zlib/minizip

Dependencies that are not system-provided (Dear ImGui, ImGuizmo, stb, Bullet, Assimp, Lua, ENet, nlohmann/json, GLAD) are fetched with pinned URLs and SHA-256 checks into `.deps/` on first configure. See [docs/Dependencies.md](docs/Dependencies.md).

Tested on Omarchy/Arch Linux with GCC 16.2, NVIDIA OpenGL 4.6 on a GTX 1050 Ti via Wayland.

## Build and run

```sh
./build.sh debug                 # Configure and build Debug
./build.sh release               # Configure and build Release
./build.sh run                   # Launch the editor (extra arguments are passed through)
./build.sh run examples/Showcase/Showcase.vaelith
./build.sh runtime examples/GameplayDemo/GameplayDemo.vaelith
./build.sh test                  # Run all CTest suites
./build.sh sanitize              # Build with ASan/UBSan and run tests
./build.sh network               # Launch the legacy two-client local ENet demo
./build.sh clean                 # Remove build directories
```

You can also drive CMake directly:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel 3
ctest --test-dir build --output-on-failure
```

## Examples

| Project | Description | Controls |
| --- | --- | --- |
| [Sandbox](examples/Sandbox/Sandbox.vaelith) | Physics character on streamed terrain with audio and spinning objects | WASD, Shift, mouse, Space, V, E |
| [TwoD](examples/TwoD/TwoD.vaelith) | 2D platformer with sprites, tilemaps, HUD and collectible stars | A/D or arrows, Space/Up, R |
| [Showcase](examples/Showcase/Showcase.vaelith) | PBR, shadows, post-processing, skeletal animation and orbiting light | Automatic |
| [GameplayDemo](examples/GameplayDemo/GameplayDemo.vaelith) | Character controller, input actions, trigger gems, gate scene switch, prefab crate and persistent HUD across two scenes | WASD/arrows, Shift, Space, R |
| [Multiplayer](examples/Multiplayer/main.cpp) | Legacy standalone local ENet clients; the `.vaelith` project is also used for runtime `--server` / `--client` testing | WASD/arrows |

## Editor and runtime controls

**Editor:** open a `.vaelith` project, select an entity and press F5 to play. Escape releases the mouse, F6 pauses/resumes and Shift+F5 stops play. Ctrl/Shift-click entities in the hierarchy or scene to multi-select them; duplicate, delete and the transform gizmo apply to selected roots. Drag an entity onto another to parent it (drop on the scene heading to unparent). The Animator inspector offers loop/speed controls and a non-destructive preview in the Scene viewport that restores the authored time. **Project > Project settings** edits graphics, audio, physics, networking and input actions; **Project > Multiplayer playtest** hosts or joins sessions from the editor.

**Runtime:** run a project with `./build/vaelith_runtime <project.vaelith>`. Escape toggles pause and F5 reloads the default scene. Press F3 to toggle the performance overlay (per-system timings, network stats, resident memory and a rolling 60-frame graph), F4 to toggle collider outlines, and the backtick key (`` ` ``) to open the developer console, or start with `--console`/`--profiler`/`--physics-debug`. Console commands: `help`, `clear`, `stats`, `pause`, `resume`, `restart`, `scene <path>`, `entities [filter]`, `timescale <0..4>`, `filter [info|warning|error|all|none] [on|off]`, `profiler [on|off|toggle]`, `colliders [on|off|toggle]`, `gravity [x y z]`, `net`, `host [port]`, `connect <host[:port]>`, `disconnect`, `replicate [enabled]` and `quit`. The console supports caret movement, Home/End, Delete, history, Tab command/argument completion and severity filtering.

**Multiplayer runtime:** `vaelith_runtime <project.vaelith> --server [port]` hosts; `--client host[:port]` joins; `--tick-rate N` overrides the project network tick rate. The editor Space/Game viewport shows a coloured border and PLAYING/PAUSED badge while the window title shows `[EDIT]`, `[PLAY]` or `[PAUSED]`.

Common command-line options for editor/runtime tools: `--width W`, `--height H`, `--frames N`, `--screenshot file.png`, `--hidden`, `--no-vsync`, `--smoke`, `--play`, `--console`, `--profiler`, `--physics-debug`, `--server [port]`, `--client host[:port]`, `--tick-rate N` and `--project path`. `--smoke` exercises a short automated frame sequence and is used by CTest.

## Tests

CTest runs 12 suites: unit/integration tests for core, console, gameplay, graphics, network, window and terrain, plus hidden-window smoke tests for `vaelith_editor`, `vaelith_runtime`, `vaelith_runtime` with GameplayDemo, a staged Linux export (`export_smoke`) and `vaelith_network`. Tests that use audio run with OpenAL's null driver. Under `./build.sh sanitize`, tests run with ASan/UBSan and `cmake/lsan.supp` to ignore process-lifetime caches kept by desktop libraries (fontconfig, D-Bus, GTK/GDK, libdecor, GLFW); Vaelith code remains leak-checked.

```sh
ctest --test-dir build --output-on-failure
```

## Export

Stage a standalone Linux game directory with the release runtime and project assets:

```sh
./build.sh release
./build.sh export examples/GameplayDemo/GameplayDemo.vaelith dist/GameplayDemo
dist/GameplayDemo/play --hidden --smoke --frames 24   # verify the staged player
```

The exported directory contains `play`, assets, shaders, fonts, licenses and dependency notes. `export_smoke` runs this flow automatically as a CTest using the built runtime. Only open trusted projects and scripts.

## Documentation

- [docs/Gameplay.md](docs/Gameplay.md): scripting API, physics, input actions, prefabs, persistence, multiplayer, console and example controls
- [docs/Dependencies.md](docs/Dependencies.md): dependency versions, licenses and redistribution
- [PROGRESS.md](PROGRESS.md): current implementation and verified test status
- [ROADMAP.md](ROADMAP.md): milestone status and remaining work
- [HANDOVER.md](HANDOVER.md): current handover notes and next tasks
