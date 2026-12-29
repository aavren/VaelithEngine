# Vaelith handover

Use `recovery/vaelith` and check `RECOVERY.md` before continuing. The original source is at `92689a3`. Build with `./build.sh test` in a graphical session. On this machine the local tools are under `~/.cache/vae-tools/usr`. Add its bin and lib to PATH and LD_LIBRARY_PATH, its prefix to CMAKE_PREFIX_PATH and lib/pkgconfig to PKG_CONFIG_PATH.

The editor owns an edit document and a separate play copy. Both hosts use `engine/game/Simulation.cpp`, with callbacks and deferred entity deletion in `engine/scripting/Scripts.cpp`. Keep the Lua path working for existing .vaelith projects.

Native scripts use the existing Script.path field with a .cpp extension. NativeBuild.cpp compiles one module per source and Native.cpp binds its callbacks to the shared gameplay context. The export tool stages native modules beside the assets. Test this with a converted GameplayDemo. Native code runs inside the player or editor process, so only open trusted projects.

The Linux export smoke verifies the native module is staged and checks player diagnostics. Multiplayer uses the engine networking demo. Keep the existing Lua examples for older projects and regression tests.

Editor integration lives in editor/Editor.cpp and editor/code/. The Code workspace has a project-wide explorer in editor/code/Explorer.cpp. It lists sources from listCodeFiles(), not from scene attachments. Run the editor without arguments for the project manager or use `--project examples/GameplayDemo/GameplayDemo.vaelith --code player.cpp` to open Code. Scene and Code use separate dock layouts. The editor generates assets/compile_commands.json, including headers, for clangd. Keep clangd on PATH. `make build`, `make install` and `make update` wrap the release build and install under ~/.local unless PREFIX is set. The desktop launcher here uses build-release and the local tool prefix. Test with `ctest --test-dir build --output-on-failure`, then repeat for build-release and build-sanitize. The current native cache lives under the Vaelith configuration directory.

This checkout has an ignored .local/toolchain symlink to ~/.cache/vae-tools. The build script detects it automatically. The application launcher is ~/.local/share/applications/vaelith.desktop. The GitHub repository remains aavren/BreezeEngine. The checked-in product name and .vaelith extension are Vaelith.
