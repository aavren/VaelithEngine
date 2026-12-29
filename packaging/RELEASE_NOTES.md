Vaelith Engine is an alpha Linux game engine for native C++23 games. This is not a production release.

## This build

- Editor, standalone player and example projects.
- Obsidian interface and the geometric V mark.
- Native scripts through `include/Vaelith.hpp`.
- Code completion and clang-format on save when those tools are installed.
- Linux x86_64 tarball and AppImage.

## Install

Inspect `install.sh`, then run it. It installs into `~/.local/opt/vaelith-engine` and adds `~/.local/bin/vaelith`. It does not need sudo and does not touch existing projects.

The AppImage can be launched directly. If FUSE is unavailable, extract it with `--appimage-extract` and run `squashfs-root/AppRun`.

## Requirements

Tested on Arch Linux x86_64 with OpenGL 4.6. Other distributions were not tested. The editor needs a GPU driver, X11 or Wayland, zlib and libsndfile. Script compilation needs g++ or clang++, and completion needs clangd and clang-format.

## Limits

Linux only. No Windows or Vulkan build. A script crash or infinite loop can stop the editor. Lua projects are not loaded. This prerelease was built on the maintainer's Arch machine unless a later asset says otherwise.
