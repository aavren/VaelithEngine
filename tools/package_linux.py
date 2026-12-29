#!/usr/bin/env python3
"""Build a relocatable Linux x86_64 directory, tarball and optional AppImage."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import stat
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
VERSION = "0.1.0-alpha.1"
NAME = f"VaelithEngine-{VERSION}-linux-x86_64"


def run(command, **kwargs):
    subprocess.run(command, check=True, **kwargs)


def copy_tree(source, destination):
    if destination.exists():
        shutil.rmtree(destination)

    def ignore(directory, names):
        skipped = {".cache", ".vaelith-native", "__pycache__", "compile_commands.json"}
        return [name for name in names if name in skipped or name.startswith(".")]
    shutil.copytree(source, destination, symlinks=False, ignore=ignore)
    for path in destination.rglob("*"):
        mode = path.stat().st_mode
        path.chmod(mode | stat.S_IROTH | (stat.S_IXOTH if path.is_dir() or mode & stat.S_IXUSR else 0))


SYSTEM_LIBRARIES = {
    "libc.so.6", "libm.so.6", "libdl.so.2", "libpthread.so.0", "librt.so.1",
    "libstdc++.so.6", "libgcc_s.so.1", "libz.so.1", "libsndfile.so.1",
    "ld-linux-x86-64.so.2",
}


def needed_libraries(binary):
    text = subprocess.check_output(["readelf", "-d", str(binary)], text=True)
    names = []
    for line in text.splitlines():
        if "NEEDED" in line and "[" in line:
            names.append(line.split("[", 1)[1].split("]", 1)[0])
    resolved = {}
    env = os.environ.copy()
    toolchain = Path.home() / ".cache/vae-tools/usr/lib"
    if toolchain.is_dir():
        env["LD_LIBRARY_PATH"] = str(toolchain) + ((":" + env["LD_LIBRARY_PATH"]) if env.get("LD_LIBRARY_PATH") else "")
    listing = subprocess.check_output(["ldd", str(binary)], text=True, env=env)
    for line in listing.splitlines():
        if "=>" not in line:
            continue
        name, rest = line.split("=>", 1)
        name = name.strip()
        path = rest.strip().split()[0]
        if path.startswith("/"):
            resolved[name] = Path(path)
    missing = [name for name in names if name not in SYSTEM_LIBRARIES and name not in resolved]
    if missing:
        raise SystemExit("Could not resolve " + ", ".join(missing))
    return {name: resolved[name] for name in names if name not in SYSTEM_LIBRARIES}


def stage_package(stage, editor, runtime, glm):
    if stage.exists():
        shutil.rmtree(stage)
    for folder in ["bin", "lib", "include", "share/applications", "share/icons/hicolor",
                   "docs", "licenses", "templates"]:
        (stage / folder).mkdir(parents=True)
    shutil.copy2(editor, stage / "bin/vaelith_editor")
    shutil.copy2(runtime, stage / "bin/vaelith_runtime")
    for binary in ["vaelith_editor", "vaelith_runtime"]:
        os.chmod(stage / "bin" / binary, 0o755)
    for name, source in needed_libraries(editor).items():
        shutil.copy2(source.resolve(), stage / "lib" / name)
    copy_tree(ROOT / "shaders", stage / "shaders")
    copy_tree(ROOT / "fonts", stage / "fonts")
    copy_tree(ROOT / "include", stage / "include")
    if not (glm / "glm.hpp").is_file():
        raise SystemExit(f"GLM headers not found in {glm}")
    copy_tree(glm, stage / "include/glm")
    copy_tree(ROOT / "examples", stage / "examples")
    for document in ["GETTING_STARTED.md", "scripting/Scripting.md", "architecture/Dependencies.md",
                     "editor/Editor.md", "vaelith.svg", "vaelith.png"]:
        source = ROOT / "docs" / document
        target = stage / "docs" / document
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, target)
    copy_tree(ROOT / "third_party/licenses", stage / "licenses")
    shutil.copy2(ROOT / "packaging/BUNDLED.txt", stage / "licenses/BUNDLED.txt")
    minizip = Path("/usr/share/licenses/minizip/LICENSE")
    if not minizip.is_file():
        minizip = Path.home() / ".cache/vae-tools/usr/share/licenses/minizip/LICENSE"
    if minizip.is_file():
        shutil.copy2(minizip, stage / "licenses/minizip.txt")
    shutil.copy2(ROOT / "templates/NewScript.cpp", stage / "templates/NewScript.cpp")
    write_wrappers(stage)
    install_icons(stage / "share/icons/hicolor")
    desktop = stage / "share/applications/vaelith-engine.desktop"
    desktop.write_text(desktop_text("vaelith"))
    (stage / "README.md").write_text(package_readme())
    (stage / "VERSION").write_text(VERSION + "\n")


def write_wrappers(stage):
    editor = """#!/bin/sh
# Follow a symlink in ~/.local/bin back to the real install.
source=$0
while [ -L "$source" ]; do
    link=$(readlink "$source")
    case "$link" in
        /*) source=$link ;;
        *) source=$(CDPATH= cd -- "$(dirname "$source")" && pwd)/$link ;;
    esac
done
root=$(CDPATH= cd -- "$(dirname "$source")/.." && pwd)
export LD_LIBRARY_PATH="$root/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec "$root/bin/vaelith_editor" "$@"
"""
    player = editor.replace("vaelith_editor", "vaelith_runtime")
    (stage / "bin/vaelith").write_text(editor)
    (stage / "bin/vaelith-player").write_text(player)
    os.chmod(stage / "bin/vaelith", 0o755)
    os.chmod(stage / "bin/vaelith-player", 0o755)


def desktop_text(executable):
    text = (ROOT / "packaging/vaelith-engine.desktop").read_text()
    return text.replace("Exec=vaelith %f", f"Exec={executable} %f")


def install_icons(hicolor):
    svg = ROOT / "docs/vaelith.svg"
    branding = ROOT / "docs/branding"
    sizes = {
        16: branding / "vaelith-16.png",
        32: branding / "vaelith-32.png",
        128: branding / "vaelith-128.png",
    }
    for size in (16, 32, 48, 64, 128, 256, 512):
        folder = hicolor / f"{size}x{size}/apps"
        folder.mkdir(parents=True, exist_ok=True)
        target = folder / "vaelith.png"
        if size in sizes and sizes[size].is_file():
            shutil.copy2(sizes[size], target)
        else:
            run(["rsvg-convert", "-w", str(size), "-h", str(size), str(svg), "-o", str(target)])
    scalable = hicolor / "scalable/apps"
    scalable.mkdir(parents=True, exist_ok=True)
    shutil.copy2(svg, scalable / "vaelith.svg")


def package_readme():
    return f"""# Vaelith Engine {VERSION}

This is an alpha Linux x86_64 build. It was packaged on Arch Linux. It needs a
glibc new enough for that build, plus the system libraries listed below. It is
not a universal Linux package.

Launch the editor from this directory:

```sh
./bin/vaelith
./bin/vaelith examples/Sandbox/Sandbox.vaelith
```

The player is `./bin/vaelith-player`.

## System requirements

- Linux x86_64
- OpenGL 4.6
- X11 or Wayland, and a working GPU driver
- zlib (`libz.so.1`) and libsndfile
- For scripts: g++ or clang++, clangd and clang-format
- GLM headers are included

Arch Linux:

```sh
sudo pacman -S --needed libsndfile zlib clang glm
```

Debian or Ubuntu names, if this build's glibc is new enough to start:

```sh
sudo apt install libsndfile1 zlib1g clang clangd clang-format g++ libglm-dev
```

Do not copy these libraries over the system copies. User projects and settings
in `~/.config/vaelith` are not part of this directory.
"""


def checksum(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def make_appimage(stage, destination):
    tool = Path(tempfile.gettempdir()) / "appimagetool-x86_64.AppImage"
    if not tool.is_file():
        url = "https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage"
        run(["curl", "--fail", "--location", "--silent", "--show-error", url, "--output", str(tool)])
        tool.chmod(tool.stat().st_mode | stat.S_IEXEC)
    with tempfile.TemporaryDirectory(prefix="vaelith-appimage-") as tmp:
        app = Path(tmp) / "AppDir"
        usr = app / "usr"
        shutil.copytree(stage, usr)
        (usr / "bin/vaelith").unlink()
        (usr / "bin/vaelith-player").unlink()
        apprun = """#!/bin/sh
here=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
export LD_LIBRARY_PATH="$here/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export PATH="$here/usr/bin:$PATH"
exec "$here/usr/bin/vaelith_editor" "$@"
"""
        (app / "AppRun").write_text(apprun)
        os.chmod(app / "AppRun", 0o755)
        (app / "vaelith-engine.desktop").write_text(desktop_text("vaelith_editor"))
        shutil.copy2(usr / "share/icons/hicolor/256x256/apps/vaelith.png", app / "vaelith.png")
        env = os.environ.copy()
        env["ARCH"] = "x86_64"
        run([str(tool), str(app), str(destination)], env=env)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", action="store_true", help="configure and build Release first")
    parser.add_argument("--output", type=Path, default=ROOT / "dist")
    parser.add_argument("--glm", type=Path, default=Path.home() / ".cache/vae-tools/usr/include/glm")
    parser.add_argument("--skip-appimage", action="store_true")
    args = parser.parse_args()
    if args.build:
        run([str(ROOT / "build.sh"), "release"])
    editor = ROOT / "build-release/vaelith_editor"
    runtime = ROOT / "build-release/vaelith_runtime"
    if not editor.is_file() or not runtime.is_file():
        raise SystemExit("Release binaries are missing. Run ./build.sh release or pass --build.")
    output = args.output
    output.mkdir(parents=True, exist_ok=True)
    stage = output / "VaelithEngine"
    stage_package(stage, editor, runtime, args.glm)
    archive = output / f"{NAME}.tar.gz"
    if archive.exists():
        archive.unlink()
    run(["tar", "-C", str(output), "-czf", str(archive), "VaelithEngine"])
    sums = [f"{checksum(archive)}  {archive.name}"]
    appimage = output / f"{NAME}.AppImage"
    if not args.skip_appimage:
        if appimage.exists():
            appimage.unlink()
        make_appimage(stage, appimage)
        sums.append(f"{checksum(appimage)}  {appimage.name}")
    (output / "SHA256SUMS").write_text("\n".join(sums) + "\n")
    print(archive)
    if appimage.exists():
        print(appimage)


if __name__ == "__main__":
    main()
