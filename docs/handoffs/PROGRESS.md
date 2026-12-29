# Vaelith progress

The original Debug build on Arch Linux with GCC 16.2 and NVIDIA OpenGL 4.6 passed 11/12 CTest entries. Graphics expected an empty pick after culling a cube, but the ground remained pickable. The revised test checks that the cube disappears and returns when culling is disabled.
The scatter test now stages quartz.obj and waits for streamed geometry. The texture lifetime check restores the Showcase asset root. Debug CTest passed 12/12 after these fixture fixes.

## Native gameplay

Added include/Vaelith.hpp, per-attachment Linux modules, compiler caching and a packaging path. Debug gameplay, gameplay_runtime_smoke and export_smoke passed. Gameplay tests cover native compilation, header invalidation, isolated counters, scene round trips, input, transforms and broken source locations. The export smoke still uses Lua at this milestone.

## Examples and export

Sandbox, TwoD, Showcase and GameplayDemo now use native scripts. Added horizontal movement preserving vertical velocity. Debug CTest passed 12/12, including the two-stage GameplayDemo, Sandbox interaction, TwoD star collection and Linux export with staged C++ modules. Lua sources remain available for compatibility.

## Editor and IDE

Added a project manager, compact graphite workspace, hierarchy script actions, native templates, docked Code and Problems panels, clangd, asynchronous F5 and desktop integration. Verified project creation, attaching Spin.cpp, play and stop using queued ImGui input in the running editor. Verified signature help and key suggestions, accepting with Tab, saving, compiling and cache reuse. Debug, Release and ASan/UBSan each passed all 12 CTest entries. Desktop entry validation passed and GIO recognized .vaelith files.

## Editor refinement

The Code workspace now has a project-wide explorer. It lists attached and unattached sources, nested folders, headers and the project file, and can create, rename, delete, reveal and attach files. Scene and Code keep separate dock layouts without discarding open editors. The theme is matte graphite with desaturated cyan reserved for selection. `IsMouseDown` and `IsMousePressed` use the existing button indices. `make build`, `make install` and `make update` are available. Debug CTest passed 12/12 after the explorer, theme and mouse API changes. Screenshots were captured from the running editor and Sandbox player on this machine.

## Obsidian and stability

Frequent editor flicker came from forcing the Code tab to take focus every frame and rebuilding the dock whenever that disagreed with the selected tab. Workspace switches are now one-shot toolbar actions. Viewport framebuffers ignore one-pixel docking jitter, and the renderer restores polygon mode and color masks before ImGui draws. The interface is Obsidian: #111111 graphite with muted purple only for selection and focus. The mark is a geometric V in docs/vaelith.svg and docs/vaelith.png. Editor scale and code font scale persist from 75% to 200%. Ctrl++ and Ctrl+- follow keyboard focus, and they do not run while gameplay owns the keyboard. Debug frame diffs after the fix showed only status-bar and console updates, not panel flashing.

## C++ only

The C++ namespace is `vaelith`. Lua is no longer a gameplay language. A `.lua` attachment logs a migration message and leaves the file untouched. Example scenes already used `.cpp` scripts; the old `.lua` copies were removed. Gameplay tests cover native lifecycle, contacts, character control, legacy rejection and a failed compile that does not delete the source. Format on save uses clang-format, keeps the caret, and is undoable. Completion matches case, underscores and CamelCase and replaces the typed identifier. Debug CTest passed 13/13, including the new completion tests.

## Public prerelease

v0.1.0-alpha.1 packages a relocatable Linux editor and player. Resource lookup no longer requires the source checkout when shaders sit beside the install root. Script compilation finds a system C++23 compiler when the build-machine compiler path is absent. The installer, AppImage and tarball are described in tools/package_linux.py and install.sh. The published binary is an Arch Linux build, not a claim of broader compatibility.

## Documentation

Captured the project manager, Showcase, the Code workspace, live key completion and three playable examples from the running engine on Arch Linux with a GTX 1050 Ti. The guide script compiled and logged its collision with Ground in both the Release runtime and a standalone export. The local toolchain path passed `./build.sh test` with 12/12 tests.
