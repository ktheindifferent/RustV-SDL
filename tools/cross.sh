#!/bin/sh
# Build the static library and (on Windows) DLL with the engine's device set.
# The reference uses the same source and configuration without the overlay.
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd -P)
source_dir="${SDL3_SOURCE_DIR:-$root/upstream}"
usage() {
    echo "usage: $0 wasm|windows BUILD_DIR [--reference] [--all-devices (wasm only)]" >&2
    exit 2
}
test "$#" -ge 2 || usage
target=$1
build=$2
shift 2
reference=
devices=OFF
for option do
    case "$option" in
        --reference) reference=--reference ;;
        --all-devices) test "$target" = wasm || usage; devices=ON ;;
        *) usage ;;
    esac
done
if ! test -f "$source_dir/CMakeLists.txt"; then
    echo "Point SDL3_SOURCE_DIR at the SDL 3.4.14 source tree." >&2
    exit 1
fi
# Keep build trees separate when changing the source list or device set.
if test -f "$build/CMakeCache.txt"; then
    if grep -q '^CMAKE_PROJECT_SDL3_INCLUDE:.*RustVSDL\.cmake$' "$build/CMakeCache.txt"; then
        cached=
    else
        cached=--reference
    fi
    if ! grep -q "^SDL_HAPTIC:BOOL=$devices\$" "$build/CMakeCache.txt"; then
        echo "Use separate build directories for different device sets." >&2
        exit 1
    fi
    if test "$cached" != "$reference"; then
        echo "Use separate build directories for stock and RustV-SDL." >&2
        exit 1
    fi
fi
set -- cmake -G Ninja -S "$source_dir" -B "$build" -DCMAKE_BUILD_TYPE=Release \
    -DSDL_STATIC=ON -DSDL_TESTS=OFF -DSDL_JOYSTICK=ON -DSDL_ASSERTIONS=release \
    "-DSDL_HAPTIC=$devices" "-DSDL_HIDAPI=$devices"
if test "$devices" = ON; then
    set -- "$@" -DSDL_VIRTUAL_JOYSTICK=ON -DSDL_TEST_LIBRARY=ON
else
    set -- "$@" -DSDL_CAMERA=OFF -DSDL_POWER=OFF -DSDL_SENSOR=OFF \
        -DSDL_DIALOG=OFF -DSDL_TRAY=OFF
fi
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
        set -- SDL3-static
        if test "$devices" = ON; then
            set -- "$@" SDL3_test
        fi
        cmake --build "$build" --target "$@" ;;
    windows)
        "$@" "-DCMAKE_TOOLCHAIN_FILE=$root/port/cmake/Win64.cmake" -DSDL_SHARED=ON
        cmake --build "$build" --target SDL3-static SDL3-shared ;;
    *)
        echo "Choose wasm or windows." >&2
        exit 2 ;;
esac
