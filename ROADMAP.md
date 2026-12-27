# Vaelith development roadmap

1. Build on Linux with CMake and Ninja. Establish a value-based scene, diagnostic log, input, window and OpenGL rendering path. Test context creation, shaders, primitives and offscreen rendering.
2. Connect a docking editor to those same scenes and render targets. Test selection, hierarchy, component editing, history, file round trips and restoration.
3. Share fixed-step Bullet simulation, Lua, audio, cameras and project loading between play mode and a standalone player. Exercise a playable sandbox.
4. Add materials, light and shadow, post-processing, imports, animation and particles. Check image output on hardware.
5. Exercise streaming terrain, sprites, HUD, prefabs, replication and Linux export with small projects.
6. Verify clean and incremental builds, sanitizers, editor interactions and packaged player. Publish measured results, screenshots and learning guides.

Keep editor-only dependencies out of the player. A later Windows port should replace platform-specific file, packaging and profiling details. A future Vulkan backend can own its own rendering resources behind the scene-level renderer contract.

## Milestone status

1. **Foundations — complete.** CMake/Ninja build with pinned deps, value-based ECS/scene, logging, `Window` input (including UTF-8 text), OpenGL 4.6 Core loader/renderer, shaders, primitives and offscreen targets are implemented and covered by core/window/graphics tests.
2. **Docking editor — complete.** Docking workspace, hierarchy with search, multi-selection (duplicate/delete/gizmo transforms), inspector, asset browser with search/type filters and material live previews, undo/redo, safe round trips, play/pause/stop restoration, gizmos, drag-and-drop parenting/import, model-aware framing, non-destructive Animator preview with loop/speed controls, scene statistics, persistent preferences and clear EDIT/PLAY/PAUSED state are implemented. `editor_smoke` covers viewports, duplicating/undoing multi-selection edits, undoable drag-drop parenting, play/pause/resize/restore.
3. **Shared simulation and standalone runtime — complete.** Editor play mode and `vaelith_runtime` share `Simulation`, Bullet, Lua, audio and project loading; Sandbox/TwoD/Showcase/GameplayDemo are playable and covered by gameplay/runtime smoke tests. Runtime includes a keyboard-editable developer console, F3 profiler overlay with rolling frame graph, collider debug visualization and configured gravity/project settings.
4. **Materials, rendering, imports, animation, particles — complete for current scope.** PBR/Lit/Toon/Unlit materials, normal/spec maps, shadows, bloom, FXAA, tone mapping, OBJ/glTF/GLB import, skeletal animation/blending, particles and terrain render in captures on GTX 1050 Ti.
5. **World features, networking, prefabs and Linux export — complete for current scope.** Terrain streaming, sprites/tilemaps, HUD, prefab overrides/refresh, persistent entities across scene switches, project settings, configurable input actions, combined GameplayDemo, authoritative integrated ENet replication (runtime server/client, Lua bindings, console, editor playtest panel) and automated export smoke are implemented and tested.
6. **Verification, packaging and guides — complete for current scope.** 12 CTest entries pass in clean Debug, Release and ASan/UBSan builds: core, console, gameplay, graphics, network, window, terrain, editor_smoke, runtime_smoke, gameplay_runtime_smoke, export_smoke, network_smoke. Two-process multiplayer runtime smoke passed. `README.md`, `docs/Gameplay.md`, `docs/Dependencies.md`, `PROGRESS.md` and `HANDOVER.md` are current. Working tree remains uncommitted for review.

## Later work (out of current scope)

- Commit/review the accumulated working tree; push only with permission.
- Optional Windows port and Vulkan renderer backend behind the scene-level renderer contract.
- Broader visual regression captures and performance documentation on additional hardware.
- Richer client-side prediction/script startup and dedicated-server packaging if multiplayer grows beyond the current presentation-only client model.
