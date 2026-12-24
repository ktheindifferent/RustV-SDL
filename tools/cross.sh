#!/bin/sh
# Build static and platform shared libraries with the engine's device set.
# The reference uses the same source and configuration without the overlay.
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd -P)
source_dir="${SDL3_SOURCE_DIR:-$root/upstream}"
usage() {
    echo "usage: $0 wasm|windows|android|android-x86_64 BUILD_DIR [--reference] [--all-devices]" >&2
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
        --all-devices) devices=ON ;;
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
        echo "Set RUSTV_COMPILER or RUSTV_SDK to use RustV 0.1.0-dev." >&2
        exit 1
    fi
    set -- "$@" "-DCMAKE_PROJECT_SDL3_INCLUDE=$root/port/cmake/RustVSDL.cmake" \
        "-DRUSTV_COMPILER=$(realpath "$driver")"
    if test -n "${RUSTV_NATIVE_RUSTC:-}"; then
        set -- "$@" "-DRUSTV_NATIVE_RUSTC=$RUSTV_NATIVE_RUSTC"
    fi
fi
case "$target" in
    android|android-x86_64)
        abi=arm64-v8a
        if test "$target" = android-x86_64; then abi=x86_64; fi
        if test -f "$build/CMakeCache.txt" &&
           ! grep -q "^ANDROID_ABI:[^=]*=$abi\$" "$build/CMakeCache.txt"; then
            echo "Use a separate build directory for each Android ABI." >&2
            exit 1
        fi
        ndk="${ANDROID_NDK_HOME:-${ANDROID_NDK_ROOT:-}}"
        if ! test -f "$ndk/build/cmake/android.toolchain.cmake"; then
            echo "Set ANDROID_NDK_HOME to the Android NDK." >&2
            exit 1
        fi
        ndk=$(realpath "$ndk")
        archive="$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-ar"
        if ! test -x "$archive"; then
            echo "The Android preset requires the Linux x86-64 NDK." >&2
            exit 1
        fi
        "$@" "-DCMAKE_TOOLCHAIN_FILE=$ndk/build/cmake/android.toolchain.cmake" \
            -DANDROID_ABI="$abi" -DANDROID_PLATFORM=android-21 -DSDL_SHARED=ON \
            -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON \
            "-DCMAKE_SHARED_LINKER_FLAGS=-Wl,-z,max-page-size=16384,-z,common-page-size=16384"
        set -- SDL3-static SDL3-shared
        if test "$devices" = ON; then
            set -- "$@" SDL3_test
        fi
        cmake --build "$build" --target "$@" ;;
    wasm)
        emcmake "$@" -DSDL_SHARED=OFF
        set -- SDL3-static
        if test "$devices" = ON; then
            set -- "$@" SDL3_test
        fi
        cmake --build "$build" --target "$@" ;;
    windows)
        # Use the native Windows HID driver. Host pkg-config may otherwise
        # choose a Unix libusb that is unusable by a Windows binary.
        "$@" "-DCMAKE_TOOLCHAIN_FILE=$root/port/cmake/Win64.cmake" \
            -DSDL_HIDAPI_LIBUSB=OFF -DSDL_SHARED=ON
        set -- SDL3-static SDL3-shared
        if test "$devices" = ON; then
            set -- "$@" SDL3_test
        fi
        cmake --build "$build" --target "$@" ;;
    *)
        echo "Choose wasm, windows, android or android-x86_64." >&2
        exit 2 ;;
esac

# A custom CMake configuration may use a subset of the port. The cross
# presets promise a complete library, so reject unrecognized driver sets,
# unported source files and duplicate members even for incremental builds.
if test -z "$reference"; then
    set -- sdl native software math
    case "$target" in
        android|android-x86_64) set -- "$@" android_args android_runtime ;;
        wasm) archive=emar; set -- "$@" web_args web_runtime web_threads web_services ;;
        windows) archive=x86_64-w64-mingw32-ar; set -- "$@" dynamic win_runtime ;;
    esac
    expected=$(printf 'rustv_%s.o\n' "$@" | LC_ALL=C sort)
    members=$("$archive" t "$build/libSDL3.a")
    if test "$(printf '%s\n' "$members" | LC_ALL=C sort)" != "$expected"; then
        echo "Incomplete RustV-SDL $target archive. Check the SDL version and driver configuration in $build." >&2
        exit 1
    fi
    echo "Verified all $# RustV objects in $build/libSDL3.a"
fi
