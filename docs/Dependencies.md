# Dependencies and redistribution notes

Vaelith uses individual libraries. No other game engine is embedded. The Linux player dynamically uses the system GLFW 3, OpenAL Soft, libsndfile, zlib, minizip, glibc and GCC runtime libraries, and needs an OpenGL 4.6 Core driver with a working Wayland or X11 connection. Run `ldd ./play` on a trusted local build to inspect exact ABI requirements. A matching Arch Linux environment is the intended target. Linux export copies the player and data. It does not redistribute system shared libraries or GPU drivers.

## Local and generated inputs

| Library | Version used here | Role | License |
|---|---|---|---|
| GLFW | 3.5.1 | Window and input | zlib |
| GLM | 1.0.3 | Math | MIT option |
| OpenAL Soft | 1.25.2 | Device, listener and sources | LGPL 2.0 or later |
| libsndfile | 1.2.2 | Decode audio | LGPL 2.1 or later |
| zlib / minizip | system | Assimp compression | zlib |
| GLAD | 2.0.8 generator | OpenGL Core 4.6 loader with KHR_debug | MIT, Khronos notices in generated files |
| Noto Sans Regular | 2.015 | Game text and editor type | SIL Open Font License 1.1, bundled under fonts |

GLAD was generated from the v2.0.8 source archive (SHA-256 `44f06f9195427c7017f5028d0894f57eb216b0a8f7c4eda7ce883732aeb2d0fc`) using
`python -m glad --reproducible --api gl:core=4.6 --extensions GL_KHR_debug --out-path third_party/glad c`. The loader sources are checked in, so the generator is unnecessary for normal builds.

## Project-local downloads

The complete URLs and SHA-256 digests are in `cmake/sources.lock`. The first configure downloads the archives into `.deps/`, checks their bytes and extracts each into a separate directory. Subsequent builds reuse this cache. CMake does not install them system-wide.

| Library | Pin | Role | License |
|---|---|---|---|
| Dear ImGui | v1.91.9b-docking | Editor UI | MIT |
| ImGuizmo | 5b473bc30438dc128520b90b688745bca85c4a91 | Editor gizmos | MIT |
| stb | 21866938dc8288aec83f31bb02e655a0d3847cd7 | Image loading, screenshot encoding, font atlas | MIT option |
| Bullet | 3.25 | Physics, collision and linear math | zlib |
| Assimp | v5.4.3 | OBJ, glTF and GLB import | BSD 3-clause, bundled dependency notices included |
| Lua | 5.4.8 | Gameplay scripts | MIT |
| ENet | v1.3.18 | Local networking | MIT |
| nlohmann/json | v3.11.3 | Projects, scenes and settings | MIT |

Notices live under `third_party/licenses/`, `third_party/glad/` and `fonts/`. The exported directory includes copies under `licenses/` and `fonts/`. The editor-only ImGui and ImGuizmo libraries are excluded from the runtime link.

The sample geometry, rig, sprite art, textures, and sounds were made for this repository. Their generators are in `tools/examples/` and `tools/make_animation.py`. Assimp test assets are not used in the projects.
