# Vaelith progress

The original Debug build on Arch Linux with GCC 16.2 and NVIDIA OpenGL 4.6 passed 11/12 CTest entries. Graphics expected an empty pick after culling a cube, but the ground remained pickable. The revised test checks that the cube disappears and returns when culling is disabled.
The scatter test now stages quartz.obj and waits for streamed geometry. The texture lifetime check restores the Showcase asset root. Debug CTest passed 12/12 after these fixture fixes.
