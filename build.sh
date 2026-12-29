#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
# Optional project-local toolchain for installations without system-wide build tools.
if [[ -d .local/toolchain/usr/bin ]]; then
    prefix="$PWD/.local/toolchain/usr"
    export PATH="$prefix/bin:$PATH"
    export LD_LIBRARY_PATH="$prefix/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
    export CMAKE_PREFIX_PATH="$prefix${CMAKE_PREFIX_PATH:+:$CMAKE_PREFIX_PATH}"
    export PKG_CONFIG_PATH="$prefix/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
fi
action="${1:-debug}"
if [[ $# -gt 0 ]]; then shift; fi
case "$action" in
    clean) rm -rf -- build build-release build-sanitize; exit 0 ;;
    debug|run|runtime|test|network) dir=build; kind=Debug ;;
    release|export) dir=build-release; kind=Release ;;
    sanitize) dir=build-sanitize; kind=Debug ;;
    *) echo "Usage: ./build.sh [debug|release|run|runtime|test|sanitize|network|export|clean] [arguments]" >&2; exit 2 ;;
esac
for tool in cmake ninja curl python3 pkg-config; do
    command -v "$tool" >/dev/null || { echo "Missing $tool. See README.md for dependencies." >&2; exit 1; }
done
extra=()
if [[ $action == sanitize ]]; then extra+=(-DVAELITH_SANITIZE=ON); fi
cmake -S . -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE="$kind" "${extra[@]}"
cmake --build "$dir" --parallel "${JOBS:-3}"
case "$action" in
    run) exec "$dir/vaelith_editor" "$@" ;;
    runtime) exec "$dir/vaelith_runtime" "$@" ;;
    network) exec "$dir/vaelith_network" "$@" ;;
    test|sanitize) ctest --test-dir "$dir" --output-on-failure "$@" ;;
    export) exec python3 tools/export.py "$@" ;;
esac
