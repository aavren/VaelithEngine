# Vaelith handover

## Starting state

- Branch `main`, 4 commits (`c65cc4a`, `8133a79`, `9cb4252`, `1b908e7`).
- Working tree contains extensive uncommitted/untracked implementation from prior milestones: full editor, renderer modules, physics, audio, Lua scripting, particles, networking, animation, assets, examples, tools, shaders, docs and tests. Preserve all of it; nothing has been committed or pushed.
- Baseline tests before this pass covered 6 suites and manual editor/runtime smoke. This pass completed milestones 1–6 verification and closed the remaining editor, networking, physics, prefab/persistence, project settings, demo and packaging gaps.

## Work completed

### Milestone 1 — integrated authoritative networking
- Added generalized replication in `engine/networking/Network.*` with shared ENet init (`Enet.hpp`), while preserving legacy `engine/networking/Local.*` demo and tests.
- `NetworkIdentity` scene component (`id`, `owner`, `replicated`, `interpolate`) with JSON serialization/validation and Lua `has(id, "network")`.
- Server-authoritative `Simulation` integration: reliable control/lifecycle on channel 0, unreliable input/snapshots on channel 1, ownership/authority, transform sync, spawn/destroy replication, configurable tick rate and snapshot interpolation. Clients are presentation-only (scripts/physics paused while `network.isClient()`).
- Runtime CLI `--server/--client/--tick-rate`, console commands `net`, `host`, `connect`, `disconnect`, `replicate`; profiler/statistics network role/status/peers/ping/packet/byte/rejected counters; editor **Multiplayer playtest** panel.
- Lua bindings: `network_role`, `network_status`, `is_server`, `is_client`, `local_player`, `network_id`, `network_owner`, `has_authority`, `replicate`, `set_owner`.
- Expanded `tests/network.cpp` and added two-process runtime server/client smoke over `127.0.0.1`. `examples/Multiplayer/` project is the integrated two-instance arena; `examples/Multiplayer/main.cpp` remains a legacy loopback demo.

### Milestone 2 — editor gaps
- Non-destructive Animator preview using separate `previewTime/previewLoop/previewSpeed` state applied only during Scene render, with loop/speed controls and Stop preview; never mutates document/dirty/undo.
- Multi-selection (`Document::multiSelection`) with Ctrl/Shift-click toggling, snapshotted in undo history; duplicate/delete operate on selected roots; gizmo transforms handle multiple selected roots with a shared delta and skip selected descendants.
- Hierarchy search, drag-and-drop parenting with undo coverage in `editor_smoke`, asset browser search/type filters, material live previews/thumbnails, scene statistics table (component counts, selection, runtime/network stats), persistent editor preferences, EDIT/PLAY/PAUSED viewport badges and window title indicators.

### Milestone 3 — console and profiler
- `vae::Console` supports UTF-8-safe editing, Left/Right caret, Home/End, Delete/Backspace, Ctrl+A/E/U/K/W, Up/Down history, Tab command and argument completion, severity filtering and bounded input.
- Runtime/editor console integration; runtime commands include `help`, `clear`, `stats`, `pause`, `resume`, `restart`, `scene`, `entities`, `timescale`, `filter`, `profiler`, `colliders`, `gravity`, `net`, `host`, `connect`, `disconnect`, `replicate`, `quit`.
- Profiler overlay (`--profiler`/F3) shows frame/CPU/GPU/physics/Lua/network/audio/particles timings, draws/triangles/culling/assets/entities, network stats, resident memory on Linux and a rolling 60-frame time graph; avoids synchronous GPU stalls and per-frame allocations.
- Lua telemetry uses engine timing; tests cover console editing/completion/filtering.

### Milestone 4 — physics and gameplay
- `Physics::step` keeps enter-only compatibility; `Physics::events()` exposes `ContactEvent` with `Enter/Stay/Exit`. `Scripts::contacts()` dispatches `OnCollisionEnter/Stay/Exit` and `OnTriggerEnter/Stay/Exit`.
- Added `sphereCast`, `contacts()`, configurable `scene.gravity`, layers/masks and trigger filtering.
- `CharacterController` component (`walkSpeed`, `runSpeed`, `jumpSpeed`, `acceleration`, `airControl`) requiring a dynamic body; `Physics::characterMove/characterJump` and Lua `character_move/character_jump`.
- Lua bindings: `spherecast`, `contacts`, `contact_events`, `gravity`, `set_gravity`, `character_move`, `character_jump`, `has("character")`, `has("persistent")`.
- Runtime `--physics-debug`, F4 toggle, console `colliders` and `gravity`; renderer collider outline verification.
- `tests/gameplay.cpp` covers contact lifecycle, physics queries and character controller.

### Milestone 5 — prefabs, persistence, settings and demo
- Prefabs store source path in `Entity::prefab`; `PrefabOverrides` supports root name/transform overrides on instantiate; `updatePrefabInstance` refreshes children/components while preserving root ID/name/transform/persistent/prefab fields.
- Persistent entities/descendants carry across scene switches in runtime, Lua `load_scene` and editor scene change. `carryPersistent` reserves destination and kept IDs and allocates fresh IDs on conflicts.
- Project settings extended and validated for graphics, audio, physics gravity/tick rate, networking defaults and `inputActions`; editable in editor **Project settings** and applied by standalone runtime (including after scene changes).
- Lua `action_down/action_pressed` resolve project action bindings with built-in defaults; key names normalized via `keyCodeFromName`.
- Added `examples/GameplayDemo/` with `GameplayDemo.vaelith`, `main.scene`, `level2.scene`, `crate.prefab`, `player.lua`, `gem.lua`, `portal.lua`, `goal.lua`; persistent HUD score uses `get_text`/`set_text`; `R` resets score and returns to `main.scene`.
- `tests/gameplay.cpp` covers prefab overrides/update, persistent carry ID collisions, project settings persistence/validation and full `gameplayDemo` flow.

### Milestone 6 — verification and packaging
- Added `tools/export_smoke.py` and `export_smoke` CTest: exports GameplayDemo with the built runtime via `tools/export.py`, checks staged `game.vaelith`/`assets/main.scene`, and runs packaged `play --hidden --smoke --frames 30`.
- Added `gameplay_runtime_smoke` CTest running GameplayDemo hidden with `--physics-debug --profiler`.
- Added `cmake/lsan.supp` suppressions for process-lifetime desktop/Wayland library caches (fontconfig, D-Bus, GLib/GTK/GDK, libdecor, GLFW, Wayland, expat, pango, AT-SPI); Vaelith code remains leak-checked under ASan/UBSan.
- Updated `README.md`, `PROGRESS.md`, `ROADMAP.md`, `docs/Gameplay.md` and this handover.

## Architecture decisions

- Legacy `engine/networking/Local` API/behavior is preserved; generalized integrated replication lives in `engine/networking/Network.*` and `Simulation`.
- Server binds `ENET_HOST_ANY` and reports `0.0.0.0:<port>`; tests/runtime connect to `127.0.0.1`.
- Clients are presentation-only; authoritative simulation stays on the server with unreliable snapshot interpolation on channel 1.
- Editor preview state is separate from document state and restored after rendering, avoiding dirty/undo pollution.
- Multi-selection is stored in `Document` and snapshotted in history; transform gizmo applies delta to selected roots only.
- Physics contact compatibility preserved via two surfaces (`step()` enter-only events vs `events()` full lifecycle).
- Persistent carry remaps conflicts using reserved IDs; prefab instance refresh uses `insert_or_assign` to handle reserved placeholder slots correctly.
- Runtime overlays use existing `Canvas`/temporary scene; console logic is UI-agnostic and unit-testable.

## Build and test results (verified)

```sh
./build.sh clean && ./build.sh debug     # clean Debug succeeded
ctest --test-dir build --output-on-failure          # 12/12 passed
./build.sh release                                  # succeeded
ctest --test-dir build-release --output-on-failure  # 12/12 passed
./build.sh sanitize                                 # ASan/UBSan build + tests: 12/12 passed
```

CTest suites: `core`, `console`, `gameplay`, `graphics`, `network`, `window`, `terrain`, `editor_smoke`, `runtime_smoke`, `gameplay_runtime_smoke`, `export_smoke`, `network_smoke`.

Additional manual checks:
- `ALSOFT_DRIVERS=null ./build/vaelith_runtime examples/GameplayDemo/GameplayDemo.vaelith --hidden --smoke --frames 24 --screenshot /tmp/opencode/gameplay-demo.png` rendered on GTX 1050 Ti OpenGL 4.6; screenshot reviewed.
- Two-process multiplayer smoke: runtime server on port 27999 and client `127.0.0.1:27999`, both `--hidden --no-vsync --smoke`; both exited 0, server logged `Network server listening on 0.0.0.0:27999`.
- `editor_smoke` now covers multi-selection duplicate/undo and undoable drag-drop parenting in addition to viewports/play/pause/resize/restore.

## Tested features

- Core ECS/serialization, prefab overrides/update, persistent carry, project settings validation, path safety.
- Console parsing/editing, UTF-8 boundaries, completion, history, severity filtering, error trapping.
- Physics contact lifecycle, ray/sphere queries, triggers, layers/masks, character controller, gravity, gameplay scripts, scene switching, prefab crate and GameplayDemo flow.
- Integrated ENet networking: host/join/disconnect, replication, ownership, interpolation, tick rate, Lua bindings and two-process smoke.
- Graphics/window/terrain suites, hidden editor/runtime smoke renders, GameplayDemo runtime smoke and automated export/package smoke.

## Known limitations

- Connected clients are presentation-only: scripts/physics do not run locally and client-spawned entities do not automatically start scripts. This is an intentional simplification of the authoritative model.
- Terrain collision tiles load near active cameras/bodies; distant rays may miss unloaded tiles.
- Physics uses discrete collision detection; fast small objects need sufficient wall thickness or movement limits.
- Editor animation preview is temporary/non-destructive and does not persist previewed time.
- LeakSanitizer suppressions hide only known process-lifetime caches in desktop/Wayland libraries; no suppressions target Vaelith frames.
- No Windows port or Vulkan backend yet (out of scope). No commits or pushes made.

## Unfinished work and exact next task

No milestone tasks are currently outstanding. For the next session:
1. Review the full working tree (`git status`, `git diff --stat`) and decide what to commit; do not push without explicit permission.
2. If multiplayer grows, consider client-side prediction/script startup on spawn and dedicated-server packaging.
3. Optional polish: visual regression captures/performance docs on more hardware.

Relevant files: `engine/networking/`, `engine/game/Simulation.*`, `engine/physics/Physics.*`, `engine/scene/Files.*`, `engine/scripting/`, `editor/`, `runtime/main.cpp`, `examples/GameplayDemo/`, `tests/`, `CMakeLists.txt`, `tools/export_smoke.py`, `docs/Gameplay.md`, `README.md`, `PROGRESS.md`, `ROADMAP.md`, `HANDOVER.md`.
