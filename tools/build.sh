#!/bin/sh
# Configures and builds the port on Linux. Output: SWATGST and SWATGST_Videos in out/build/linux-release (or
# $SWAT_BUILD_DIR), with libdxcompiler.so and the compiler folder they need beside them. Needs clang, lld, cmake, ninja,
# git and the development packages SDL builds against; README.md lists them. Arguments go to the build, such as -j 8.
# Do not build one checkout on Windows and on Linux: both write to the generated folder.
set -e
root="$(cd "$(dirname "$0")/.." && pwd)"
for xbe in default.xbe swat.xbe; do
    [ -f "$root/assets/$xbe" ] && continue
    echo "assets/$xbe is missing: extract it from your disc image first:"
    echo "  python3 tools/xiso.py extract <your disc image.iso> assets"
    exit 1
done
cd "$root"
build="${SWAT_BUILD_DIR:-out/build/linux-release}"
[ -f "$build/build.ninja" ] || cmake --preset linux-release -B "$build"
cmake --build "$build" "$@"
echo BUILD OK
