# Vaelith progress

Status describes the strongest evidence obtained so far. Implementation, compilation, tests and visually checking an actual frame are separate steps.

| Area | Status | Notes |
| --- | --- | --- |
| Environment | Tested | Omarchy, GCC 16.2, GLFW 3.5, NVIDIA OpenGL 4.6 via glxinfo |
| Dependency build | Compiled | Fixed missing minizip include hint on Arch. Checksums in cmake/sources.lock |
| Window and OpenGL | Tested | Two native Wayland GLFW lifecycles, 320 × 200 center pixel RGB 32,127,223 on NVIDIA. GTK warns when GLFW initializes twice in one process. |
| ECS and serialization | Tested | Transform hierarchy, cycles, duplicate, delete, component queries, all-component JSON round trip, prefab remap, invalid files, safe saves and path containment |
| Renderer | Visually verified | OpenGL frame captures on GTX 1050 Ti. TwoD with shadows off exposed invalid sampler state to fix. |
| Editor | In progress | |
| Standalone runtime | Visually verified | 2D and Sandbox loaded, rendered and captured. Showcase first run correctly displayed the missing-model fallback while the animated GLB was pending. |
| Physics, Lua, particles and audio | Tested | Bullet, scripts and gameplay suite passed. OpenAL null driver. |
| Advanced rendering | In progress | |
| Terrain | Tested | Seed changes, streaming, LOD edges, triangle winding, travel and cancellation. Terrain visible in Sandbox. |
| Game UI and 2D | Visually verified | Original sprite sheet, tiles, dusk landscape, HUD, collectible stars. |
| Multiplayer and Linux export | In progress | |
| Tests and guides | In progress | |
