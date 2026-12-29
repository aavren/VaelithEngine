# Vaelith handover

The product, namespace, headers, targets and project extension are Vaelith. The GitHub repository and local checkout should be `VaelithEngine`. History was not rewritten. A `.lua` script is rejected with a migration message and the file is left on disk.

Build with `./build.sh test` in a graphical session. On this machine the local tools are under `~/.cache/vae-tools/usr`. Add its bin and lib to PATH and LD_LIBRARY_PATH, its prefix to CMAKE_PREFIX_PATH and lib/pkgconfig to PKG_CONFIG_PATH. The ignored `.local/toolchain` symlink points there. The launcher is `~/.local/share/applications/vaelith.desktop`.

The editor owns an edit document and a separate play copy. Both hosts use `engine/game/Simulation.cpp`. Script callbacks and deferred deletion live in `engine/scripting/Scripts.cpp`. `ScriptContext` in `engine/scripting/Context.hpp` is the play-session state. `Native.cpp` binds one module per attachment. Do not reintroduce a Lua runtime.

Ctrl+S in Code formats the active C++ file with clang-format, then saves it. Ctrl+Shift+S saves all. Ctrl+Shift+I formats the document. Ctrl+K formats the selection. Formatting is one undo step. A missing clang-format saves the file and reports that. Completion ranks identifiers in `editor/code/Match.hpp` and replaces the typed range, so `key_caps` becomes `KEY_CAPS_LOCK`. Do not call `SetNextWindowFocus` every frame or rebuild the dock from tab visibility.

Editor scale and code font scale persist in `editor.json`, from 75% to 200%. Fonts are rebuilt on the next frame. Those shortcuts do not run while gameplay owns the keyboard.

Run the editor without arguments for the project manager, or use `--project examples/GameplayDemo/GameplayDemo.vaelith --code player.cpp`. Test with `ctest --test-dir build --output-on-failure`. Current docs live in `docs/`. This file and `PROGRESS.md` are the current handover. Older recovery notes are in `docs/handoffs/archive/`.
