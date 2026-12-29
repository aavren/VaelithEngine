#!/bin/sh
# Install Vaelith Engine for the current user. Inspect this file before running it.
# It does not use sudo and does not change package-manager configuration.
set -eu

repo="aavren/VaelithEngine"
version=""
prefix="${HOME}/.local/opt/vaelith-engine"
bindir="${HOME}/.local/bin"
data="${XDG_DATA_HOME:-$HOME/.local/share}"

usage() {
    cat <<'EOF'
Usage: install.sh [--version TAG] [--prefix DIR]

Downloads a published Vaelith Engine prerelease, checks SHA-256, and installs
it for the current user. Existing projects and ~/.config/vaelith are kept.

  --version TAG   Install a specific tag, such as v0.1.0-alpha.1
  --prefix DIR    Install somewhere other than ~/.local/opt/vaelith-engine
EOF
}

while [ $# -gt 0 ]; do
    case "$1" in
        --version) version="${2:?version required}"; shift 2 ;;
        --prefix) prefix="${2:?prefix required}"; shift 2 ;;
        -h|--help) usage; exit 0 ;;
        *) echo "Unknown argument: $1" >&2; usage >&2; exit 2 ;;
    esac
done

os=$(uname -s)
arch=$(uname -m)
if [ "$os" != "Linux" ] || [ "$arch" != "x86_64" ]; then
    echo "This package is Linux x86_64 only. Detected ${os} ${arch}." >&2
    exit 1
fi
for tool in curl tar sha256sum python3; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "Missing $tool. Install it with your package manager and run this script again." >&2
        exit 1
    fi
done

api="https://api.github.com/repos/${repo}/releases"
if [ -z "$version" ]; then
    version=$(curl --fail --silent --show-error --location "$api" \
        | python3 -c 'import json,sys
releases=json.load(sys.stdin)
stable=[item["tag_name"] for item in releases if not item.get("draft") and not item.get("prerelease")]
pre=[item["tag_name"] for item in releases if not item.get("draft")]
chosen=stable[0] if stable else (pre[0] if pre else "")
if not chosen:
    raise SystemExit("No published release")
print(chosen)')
fi
case "$version" in
    v*) tag="$version" ;;
    *) tag="v$version" ;;
esac
base="https://github.com/${repo}/releases/download/${tag}"
archive_name="VaelithEngine-${tag#v}-linux-x86_64.tar.gz"
tmpdir=$(mktemp -d)
trap 'rm -rf "$tmpdir"' EXIT INT TERM

echo "Downloading ${archive_name}"
if ! curl --fail --location --retry 3 -H 'Cache-Control: no-cache' --output "$tmpdir/archive.tar.gz" "$base/$archive_name"; then
    echo "Could not download $base/$archive_name" >&2
    exit 1
fi
if ! curl --fail --location --retry 3 -H 'Cache-Control: no-cache' --output "$tmpdir/SHA256SUMS" "$base/SHA256SUMS"; then
    echo "Could not download the checksum file." >&2
    exit 1
fi
expected=$(python3 - "$archive_name" "$tmpdir/SHA256SUMS" <<'PY'
import sys
name, path = sys.argv[1:]
for line in open(path):
    digest, filename = line.split()
    if filename == name:
        print(digest)
        break
else:
    raise SystemExit(f"{name} is not listed in SHA256SUMS")
PY
)
actual=$(sha256sum "$tmpdir/archive.tar.gz" | awk '{print $1}')
if [ "$expected" != "$actual" ]; then
    echo "Checksum mismatch. Expected $expected, got $actual." >&2
    exit 1
fi

extract="$tmpdir/extract"
mkdir -p "$extract"
tar -C "$extract" -xzf "$tmpdir/archive.tar.gz"
payload="$extract/VaelithEngine"
if [ ! -x "$payload/bin/vaelith" ]; then
    echo "The archive does not contain VaelithEngine/bin/vaelith." >&2
    exit 1
fi

stage="${prefix}.new"
previous="${prefix}.previous"
rm -rf "$stage"
mkdir -p "$(dirname "$prefix")"
cp -a "$payload" "$stage"
if [ -d "$prefix" ]; then
    rm -rf "$previous"
    mv "$prefix" "$previous"
fi
if ! mv "$stage" "$prefix"; then
    if [ -d "$previous" ] && [ ! -d "$prefix" ]; then
        mv "$previous" "$prefix"
    fi
    echo "Could not replace $prefix. The previous installation was kept." >&2
    exit 1
fi
rm -rf "$previous"

mkdir -p "$bindir" "$data/applications" "$data/mime/packages" "$data/icons/hicolor"
ln -sfn "$prefix/bin/vaelith" "$bindir/vaelith"
ln -sfn "$prefix/bin/vaelith-player" "$bindir/vaelith-player"
if [ -d "$prefix/share/icons/hicolor" ]; then
    cp -a "$prefix/share/icons/hicolor/." "$data/icons/hicolor/"
fi
sed "s|^Exec=vaelith %f|Exec=$prefix/bin/vaelith %f|" \
    "$prefix/share/applications/vaelith-engine.desktop" \
    > "$data/applications/vaelith-engine.desktop"
cat > "$data/mime/packages/vaelith-engine.xml" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<mime-info xmlns="http://www.freedesktop.org/standards/shared-mime-info">
  <mime-type type="application/x-vaelith-project">
    <comment>Vaelith project</comment>
    <glob pattern="*.vaelith"/>
    <icon name="vaelith"/>
  </mime-type>
</mime-info>
EOF
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "$data/applications" || true
fi
if command -v update-mime-database >/dev/null 2>&1; then
    update-mime-database "$data/mime" || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -f -t "$data/icons/hicolor" >/dev/null 2>&1 || true
fi

echo
echo "Installed Vaelith Engine ${tag} to $prefix"
echo "Launch: $bindir/vaelith"
missing=""
command -v g++ >/dev/null 2>&1 || command -v clang++ >/dev/null 2>&1 || missing="$missing compiler"
command -v clangd >/dev/null 2>&1 || missing="$missing clangd"
command -v clang-format >/dev/null 2>&1 || missing="$missing clang-format"
ldconfig -p 2>/dev/null | grep -q 'libsndfile.so.1' || missing="$missing libsndfile"
if [ -n "$missing" ]; then
    echo "Missing development or runtime pieces:$missing"
    echo "Arch Linux: sudo pacman -S --needed base-devel clang libsndfile zlib"
    echo "Debian or Ubuntu: sudo apt install g++ clangd clang-format libsndfile1 zlib1g"
    echo "The editor still starts. Script compilation and completion need the missing tools."
fi
echo "This build was tested on Arch Linux. Other distributions are not claimed."
