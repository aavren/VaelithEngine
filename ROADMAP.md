# Vaelith development roadmap

1. Build on Linux with CMake and Ninja. Establish a value-based scene, diagnostic log, input, window and OpenGL rendering path. Test context creation, shaders, primitives and offscreen rendering.
2. Connect a docking editor to those same scenes and render targets. Test selection, hierarchy, component editing, history, file round trips and restoration.
3. Share fixed-step Bullet simulation, Lua, audio, cameras and project loading between play mode and a standalone player. Exercise a playable sandbox.
4. Add materials, light and shadow, post-processing, imports, animation and particles. Check image output on hardware.
5. Exercise streaming terrain, sprites, HUD, prefabs, local ENet replication and Linux export with small projects.
6. Verify clean and incremental builds, sanitizers, editor interactions and packaged player. Publish measured results, screenshots and learning guides.

Keep editor-only dependencies out of the player. A later Windows port should replace platform-specific file, packaging and profiling details. A future Vulkan backend can own its own rendering resources behind the scene-level renderer contract.
