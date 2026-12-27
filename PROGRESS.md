# Vaelith progress

Status describes the strongest evidence obtained so far. Implementation, compilation, tests and visually checking an actual frame are separate steps.

| Area | Status | Notes |
| --- | --- | --- |
| Environment | Tested | Omarchy, GCC 16.2, GLFW 3.5, NVIDIA OpenGL 4.6 on a GTX 1050 Ti via Wayland |
| Dependency build | Compiled | Fixed missing minizip include hint on Arch. Checksums in `cmake/sources.lock` |
| Window and OpenGL | Tested | Two native Wayland GLFW lifecycles, 320 × 200 center pixel RGB 32,127,223 on NVIDIA. GTK/libdecor/fontconfig/D-Bus keep process-lifetime caches on Wayland; suppressed only for LeakSanitizer. |
| ECS and serialization | Tested | Transform hierarchy, cycles, duplicate, delete, component queries, all-component JSON round trip, prefab remap/update/overrides, persistent entity carry, invalid files, safe saves and path containment |
| Renderer | Visually verified | OpenGL frame captures on GTX 1050 Ti. Shadows, Lit/Toon/PBR/Unlit materials, normal/spec maps, bloom, FXAA, tone mapping, terrain, skeletal animation, sprites, tilemaps, HUD, collider debug outlines and viewport picking. |
| Editor | Tested / visually verified | Docking workspace, hierarchy search, multi-selection, inspector, asset browser search/type filters and material previews, console, profiler, scene statistics, project settings, multiplayer playtest, gizmos, undo/redo, play/pause/stop, drag-and-drop parenting/import, model-aware framing and non-destructive animation preview. `editor_smoke` passes and screenshots were reviewed. |
| Animation | Tested | Named clip/blend dropdowns, duration, clamped scrub slider, loop/speed preview controls and edit-mode preview using temporary state that does not mutate the document. |
| Standalone runtime | Tested / visually verified | Sandbox, TwoD, Showcase and GameplayDemo load, render and capture. Shared `Simulation`, pause, scene reload/switch with persistent entities, UV-safe developer console with caret/editing/completion/history/severity filtering, F3 profiler overlay with per-system timings, network stats, resident memory and rolling 60-frame graph, F4/`--physics-debug` colliders, configurable gravity and project settings. `runtime_smoke` and `gameplay_runtime_smoke` pass. |
| Physics, Lua, particles and audio | Tested | Fixed-step Bullet with configurable gravity and tick rate, layers/masks, triggers, Enter/Stay/Exit contact lifecycle, raycast/spherecast/contacts queries, CharacterController component, Lua 5.4 bindings, particle emitters and OpenAL audio (null driver in tests). |
| Game UI and 2D | Visually verified | Sprite sheets, tilemaps, HUD widgets, progress bars, persistent HUD score in GameplayDemo. |
| Terrain | Tested | Seed changes, streaming, LOD edges, triangle winding, travel and cancellation. Terrain visible in Sandbox. |
| Networking | Tested | Server-authoritative ENet replication integrated into `Simulation` and runtime: host/connect/disconnect, spawn/destroy, transform sync, ownership/authority, snapshot interpolation, configurable tick rate, Lua bindings, runtime console commands, editor playtest panel, ping/packet stats and `tests/network.cpp` integration tests. Legacy `engine/networking/Local` demo remains intact. |
| Prefabs, persistence and project settings | Tested | Prefab source metadata, root overrides, refresh (`updatePrefabInstance`), persistent entity/descendant carry across scene switches with ID collision remapping, project graphics/audio/physics/network settings and configurable input actions validated on save/open and applied by the runtime/editor. |
| GameplayDemo | Tested | Combined two-scene demo (`examples/GameplayDemo`) with character controller, project input actions, trigger gems, prefab crate, portal scene switch, persistent HUD and goal reset; automated `gameplayDemo` test, runtime smoke and export smoke pass. |
| Multiplayer and Linux export | Tested | Unit/integration tests plus two-process runtime server/client smoke over `127.0.0.1`; `tools/export.py` stages a standalone player and `export_smoke` CTest exports and launches GameplayDemo. |
| Tests and guides | Tested | **12/12 CTest entries pass** in Debug, Release and ASan/UBSan builds: core, console, gameplay, graphics, network, window, terrain, editor_smoke, runtime_smoke, gameplay_runtime_smoke, export_smoke, network_smoke. `README.md`, `HANDOVER.md`, `PROGRESS.md`, `ROADMAP.md` and `docs/Gameplay.md` updated. |

## Milestone summary

- **Milestone 1 (networking foundation)**: runtime `--server/--client/--tick-rate`, console net commands, profiler network status, Multiplayer example project, editor playtest panel, server-authoritative replication, ownership, interpolation, Lua bindings and integration tests. Legacy loopback `Local` API preserved.
- **Milestone 2 (editor gaps)**: non-destructive animation preview with loop/speed controls, multi-selection duplicate/delete/transform gizmo handling, hierarchy search, drag-and-drop parenting with undo coverage, asset browser search/type filters, material live preview/thumbnails, scene statistics, persistent editor preferences and EDIT/PLAY/PAUSED badges/title.
- **Milestone 3 (console/profiler)**: UTF-8-safe console caret/Home/End/Delete/word ops/history/Tab command and argument completion/severity filtering/network commands; runtime and editor integration; profiler frame-time history graph, per-system timings, network packet/latency stats and measurable resident memory without synchronous GPU stalls.
- **Milestone 4 (physics/gameplay)**: contact Enter/Stay/Exit events and Lua callbacks, raycast/spherecast/contacts queries, layers/masks, triggers, character controller, configurable gravity and collider debug visualization.
- **Milestone 5 (usability/demo)**: prefab overrides/source metadata/refresh, persistent entity carry, scene switching from runtime/Lua/editor, project settings for graphics/audio/physics/network, configurable input actions and GameplayDemo.
- **Milestone 6 (verification)**: clean Debug and Release builds, full CTest in Debug/Release/ASan+UBSan, hidden-window editor/runtime/multiplayer smoke runs, automated export smoke CTest and documentation updates. No regressions found.

## Latest verification results

Commands run from `/home/avren/Vaelith`:

- `./build.sh clean && ./build.sh debug` — succeeded from a clean tree.
- `./build.sh release` — succeeded; latest incremental rebuild after final edits succeeded.
- `ctest --test-dir build --output-on-failure` — **12/12 passed**.
- `ctest --test-dir build-release --output-on-failure` — **12/12 passed**.
- `./build.sh sanitize` — ASan+UBSan build succeeded; CTest run **12/12 passed**. `cmake/lsan.supp` suppresses leaks only from system desktop/libGLFW caches; Vaelith code remains leak-checked.
- `ALSOFT_DRIVERS=null ./build/vaelith_runtime examples/GameplayDemo/GameplayDemo.vaelith --hidden --smoke --frames 24 --screenshot /tmp/opencode/gameplay-demo.png` — rendered 800×480 with GTX 1050 Ti OpenGL 4.6; screenshot reviewed.
- Two-process runtime smoke with `examples/Multiplayer/Multiplayer.vaelith` (`--server 27999` and `--client 127.0.0.1:27999`, hidden/no-vsync/smoke) — both exited 0; server logged `Network server listening on 0.0.0.0:27999`.
- `tools/export_smoke.py` (as `export_smoke` CTest) — staged GameplayDemo and the packaged `play` ran 30 hidden smoke frames successfully.

## Known issues / limitations

- While connected as a network client, local gameplay scripts and physics are paused (presentation-only); entities spawned on clients do not automatically start scripts. Server processes all authoritative simulation.
- Terrain physics collision tiles are loaded only near active cameras and moving bodies; rays far from loaded tiles may miss.
- Physics uses discrete collision detection; fast small objects need reasonable wall thickness or limits per tick.
- Editor animation preview is intentionally non-destructive temporary state applied only during Scene rendering; it does not commit time changes to the document.
- LeakSanitizer needs `cmake/lsan.supp` for process-lifetime caches in GTK/GDK, libdecor, GLFW, fontconfig, D-Bus and GLib on this Wayland desktop.
- Working tree contains extensive uncommitted/untracked implementation from multiple passes; nothing has been committed or pushed.

## Blockers

- None for milestones 1–6 verification.
