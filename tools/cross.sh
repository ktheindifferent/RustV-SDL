#!/bin/sh
# Build the static library and (on Windows) DLL with the engine's device set.
# The reference uses the same source and configuration without the overlay.
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd -P)
source_dir="${SDL3_SOURCE_DIR:-$root/upstream}"
case "$#/${3:-}" in
    2/|3/--reference) ;;
    *) echo "usage: $0 wasm|windows BUILD_DIR [--reference]" >&2; exit 2 ;;
esac
target=$1
build=$2
reference=${3:-}
if ! test -f "$source_dir/CMakeLists.txt"; then
    echo "Point SDL3_SOURCE_DIR at the SDL 3.4.14 source tree." >&2
    exit 1
fi
# Keep the cache for the two different source lists separate.
if test -f "$build/CMakeCache.txt"; then
    if grep -q '^CMAKE_PROJECT_SDL3_INCLUDE:.*RustVSDL\.cmake$' "$build/CMakeCache.txt"; then
        cached=
    else
        cached=--reference
    fi
    if test "$cached" != "$reference"; then
        echo "Use separate build directories for stock and RustV-SDL." >&2
        exit 1
    fi
fi
set -- cmake -G Ninja -S "$source_dir" -B "$build" -DCMAKE_BUILD_TYPE=Release \
    -DSDL_STATIC=ON -DSDL_TESTS=OFF -DSDL_HIDAPI=OFF -DSDL_HAPTIC=OFF \
    -DSDL_CAMERA=OFF -DSDL_POWER=OFF -DSDL_SENSOR=OFF -DSDL_DIALOG=OFF \
    -DSDL_TRAY=OFF -DSDL_JOYSTICK=ON -DSDL_ASSERTIONS=release
if test -z "$reference"; then
    driver="${RUSTV_COMPILER:-${RUSTV_SDK:+$RUSTV_SDK/rustv1}}"
    driver=$(command -v "${driver:-rustv1}" || true)
    if test -z "$driver"; then
        echo "Set RUSTV_COMPILER or RUSTV_SDK to use RustV 0.0.2." >&2
        exit 1
    fi
    set -- "$@" "-DCMAKE_PROJECT_SDL3_INCLUDE=$root/port/cmake/RustVSDL.cmake" \
        "-DRUSTV_COMPILER=$(realpath "$driver")"
    if test -n "${RUSTV_NATIVE_RUSTC:-}"; then
        set -- "$@" "-DRUSTV_NATIVE_RUSTC=$RUSTV_NATIVE_RUSTC"
    fi
fi
case "$target" in
    wasm)
        emcmake "$@" -DSDL_SHARED=OFF
        cmake --build "$build" --target SDL3-static ;;
    windows)
        "$@" "-DCMAKE_TOOLCHAIN_FILE=$root/port/cmake/Win64.cmake" -DSDL_SHARED=ON
        cmake --build "$build" --target SDL3-static SDL3-shared ;;
    *)
        echo "Choose wasm or windows." >&2
        exit 2 ;;
esac
