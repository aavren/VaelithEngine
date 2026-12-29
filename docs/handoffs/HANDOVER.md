# Vaelith handover

The checkout is `~/VaelithEngine`. The remote is `https://github.com/aavren/VaelithEngine.git`. The first public prerelease is `v0.1.0-alpha.1`. It is alpha, tested on Arch Linux x86_64, and is not a universal package.

`tools/package_linux.py` builds `dist/VaelithEngine/` from `build-release/`. Binaries use `$ORIGIN/../lib`. `resourceRoot()` finds `shaders/` beside the executable, in the parent of `bin/`, or in `share/vaelith`. Script builds search `VAELITH_CXX`, the baked compiler, then `g++` and `clang++`. GLM is the baked path, `resourceRoot()/include`, or `/usr/include`.

`install.sh` and `uninstall.sh` are the user-local installer. They do not use sudo and do not delete `~/.config/vaelith` or projects. The desktop entry is `vaelith-engine.desktop`.

Release packaging is also described in `.github/workflows/release.yml`. Graphical tests need this machine's GPU. Do not claim another distribution works until that package has been launched there.

Build with `./build.sh release` or `./build.sh test`. The local tools remain `~/.cache/vae-tools`. `./build.sh` adds them to `PATH` and `LD_LIBRARY_PATH`.
