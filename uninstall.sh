#!/bin/sh
# Remove the user-local Vaelith Engine installation. Projects and settings stay.
set -eu
prefix="${HOME}/.local/opt/vaelith-engine"
bindir="${HOME}/.local/bin"
data="${XDG_DATA_HOME:-$HOME/.local/share}"

if [ "${1:-}" = "--prefix" ]; then
    prefix="${2:?prefix required}"
fi

rm -f "$bindir/vaelith" "$bindir/vaelith-player"
rm -f "$data/applications/vaelith-engine.desktop" "$data/applications/vaelith.desktop"
rm -f "$data/mime/packages/vaelith-engine.xml" "$data/mime/packages/vaelith.xml"
rm -f "$data/icons/hicolor/scalable/apps/vaelith.svg"
find "$data/icons/hicolor" -path '*/apps/vaelith.png' -delete 2>/dev/null || true
rm -rf "$prefix" "${prefix}.new" "${prefix}.previous"
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "$data/applications" || true
fi
if command -v update-mime-database >/dev/null 2>&1; then
    update-mime-database "$data/mime" || true
fi
echo "Removed the Vaelith application installation."
echo "Projects and ~/.config/vaelith were left in place."
