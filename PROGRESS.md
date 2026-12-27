# Vaelith progress

Status describes the strongest evidence obtained so far. Implementation, compilation, tests and visually checking an actual frame are separate steps.

| Area | Status | Notes |
| --- | --- | --- |
| Environment | Tested | Omarchy, GCC 16.2, GLFW 3.5, NVIDIA OpenGL 4.6 via glxinfo |
| Dependency build | Compiled | Fixed missing minizip include hint on Arch. Checksums in cmake/sources.lock |
| Window and OpenGL | Tested | Two native Wayland GLFW lifecycles, 320 × 200 center pixel RGB 32,127,223 on NVIDIA. GTK warns when GLFW initializes twice in one process. |
| ECS and serialization | In progress | Value-owned entity records and TRS hierarchy |
| Renderer | In progress | |
| Editor | In progress | |
| Gameplay and runtime | In progress | |
| Advanced rendering | In progress | |
| Extended systems | Not started | |
| Tests and guides | In progress | |
