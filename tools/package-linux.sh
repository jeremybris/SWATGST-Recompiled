#!/bin/bash
# Packs a player release for Linux from a finished build (tools/build.sh): SWATGST-<version>-Linux-x64.tar.xz in the
# folder above tools. The system and processor are in the name so launchers pick the file by them.
#
#   tools/package-linux.sh v0.1.0 [--llvm /usr/lib/llvm-15]
#
# The archive holds the two executables, libdxcompiler.so, the compiler folder they build the game's code with, and an
# empty assets folder. It holds NO game code and NO game data: SWATGST.so and SWATGST_Videos.so (translated from the
# game's programs) and the compiler's work folder are left out; the executable builds them on the player's PC from
# their own disc image at its first start.
#
# --llvm names an LLVM install (the folder with bin/clang and bin/ld.lld). Its clang and lld go into compiler/llvm
# with the libraries they load, so the player needs no compiler of their own; without it the release uses the
# player's clang. Build, and take LLVM, on the oldest system the release should run on: the glibc there is the oldest
# it runs with. Stripping the executables keeps the symbols the game's code binds to; their debug information goes.
set -euo pipefail
version="${1:?usage: package-linux.sh <version> [--llvm <dir>]}"
llvm=""
if [ "${2:-}" = "--llvm" ]; then llvm="${3:?--llvm needs a folder}"; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
build="${SWAT_BUILD_DIR:-$root/out/build/linux-release}"
name="SWATGST-$version-Linux-x64"
exes="SWATGST SWATGST_Videos"
for exe in $exes; do [ -x "$build/$exe" ] || { echo "Build first (tools/build.sh)."; exit 1; }; done

stage_parent="$(mktemp -d)"
trap 'rm -rf "$stage_parent"' EXIT
stage="$stage_parent/$name"
mkdir -p "$stage/assets" "$stage/compiler"
for exe in $exes; do
    cp "$build/$exe" "$stage/"
    strip --strip-debug "$stage/$exe"
done
cp "$build/libdxcompiler.so" "$stage/"
# the compiler folder without its work folder (generated game code)
for item in "$build"/compiler/*; do
    case "$(basename "$item")" in
        work | llvm | LLVM-LICENSE.txt) ;;
        *) cp -r "$item" "$stage/compiler/" ;;
    esac
done
cp "$root/sdk/THIRD_PARTY.txt" "$root/sdk/LICENSE" "$stage/compiler/"
cp "$root/docs/README-release-linux.txt" "$stage/README.txt"
# RecompLauncher reads this from the top of the archive, beside the executable: it must be in every release
cp "$root/recomplauncher.json" "$stage/"
cp "$root/LICENSE" "$stage/"

if [ -n "$llvm" ]; then
    mkdir -p "$stage/compiler/llvm/bin" "$stage/compiler/llvm/lib"
    cp -L "$llvm/bin/clang" "$stage/compiler/llvm/bin/clang"
    cp -L "$llvm/bin/ld.lld" "$stage/compiler/llvm/bin/ld.lld"
    # Every library they load except the C and C++ runtimes, which each system has its own of. The programs look in
    # ../lib first (their RUNPATH is $ORIGIN/../lib); for what those libraries load in turn, the game starts the
    # two with LD_LIBRARY_PATH on that folder (game_code_linux.cpp).
    for tool in clang ld.lld; do
        ldd "$stage/compiler/llvm/bin/$tool" | awk '$3 ~ /^\// { print $3 }' | while read -r lib; do
            case "$(basename "$lib")" in
                libc.so.* | libm.so.* | libdl.so.* | libpthread.so.* | librt.so.* | libstdc++.so.* | libgcc_s.so.* | ld-linux*) ;;
                *) cp -Ln "$lib" "$stage/compiler/llvm/lib/" ;;
            esac
        done
    done
    for tool in clang ld.lld; do
        readelf -d "$stage/compiler/llvm/bin/$tool" | grep -q 'ORIGIN/../lib' ||
            { echo "$tool does not look for its libraries in ../lib: this LLVM cannot be bundled as it is."; exit 1; }
    done
    cp "$root/sdk/tools/LLVM-LICENSE.txt" "$stage/compiler/llvm/"
fi
chmod +x "$stage/SWATGST" "$stage/SWATGST_Videos" "$stage/compiler/xbe_recomp"

# nothing derived from the game may be in the package
bad="$(find "$stage" -type f \( -name 'SWATGST*.so' -o -iname '*.xbe' -o -iname '*.iso' -o -name 'x86_recomp*' \
    -o -path '*/work/*' -o -path '*/generated/*' \))"
[ -z "$bad" ] || { echo "Game-derived files in the package: $bad"; exit 1; }

out="$root/$name.tar.xz"
rm -f "$out"
tar -C "$stage_parent" --owner=0 --group=0 -cf - "$name" | xz -T4 -6 > "$out"
echo "$out  $(du -h "$out" | cut -f1)"
