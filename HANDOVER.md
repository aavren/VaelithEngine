# Vaelith handover

Use `recovery/vaelith` and check `RECOVERY.md` before continuing. The original source is at `92689a3`. Build with `./build.sh test` in a graphical session. On this machine the local tools are under `~/.cache/vae-tools/usr`. Add its bin and lib to PATH and LD_LIBRARY_PATH, its prefix to CMAKE_PREFIX_PATH and lib/pkgconfig to PKG_CONFIG_PATH.

The editor owns an edit document and a separate play copy. Both hosts use `engine/game/Simulation.cpp`, with callbacks and deferred entity deletion in `engine/scripting/Scripts.cpp`. Keep the Lua path working for existing .vaelith projects.

Native scripts use the existing Script.path field with a .cpp extension. NativeBuild.cpp compiles one module per source and Native.cpp binds its callbacks to the shared gameplay context. The export tool stages native modules beside the assets. Test this with a converted GameplayDemo. Native code runs inside the player or editor process, so only open trusted projects.

The Linux export smoke verifies the native module is staged and checks player diagnostics. Multiplayer uses the engine networking demo. Keep the existing Lua examples for older projects and regression tests.
