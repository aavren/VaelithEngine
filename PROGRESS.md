# Vaelith progress

The original Debug build on Arch Linux with GCC 16.2 and NVIDIA OpenGL 4.6 passed 11/12 CTest entries. Graphics expected an empty pick after culling a cube, but the ground remained pickable. The revised test checks that the cube disappears and returns when culling is disabled.
The scatter test now stages quartz.obj and waits for streamed geometry. The texture lifetime check restores the Showcase asset root. Debug CTest passed 12/12 after these fixture fixes.

## Native gameplay

Added include/Vaelith.hpp, per-attachment Linux modules, compiler caching and a packaging path. Debug gameplay, gameplay_runtime_smoke and export_smoke passed. Gameplay tests cover native compilation, header invalidation, isolated counters, scene round trips, input, transforms and broken source locations. The export smoke still uses Lua at this milestone.

## Examples and export

Sandbox, TwoD, Showcase and GameplayDemo now use native scripts. Added horizontal movement preserving vertical velocity. Debug CTest passed 12/12, including the two-stage GameplayDemo, Sandbox interaction, TwoD star collection and Linux export with staged C++ modules. Lua sources remain available for compatibility.
