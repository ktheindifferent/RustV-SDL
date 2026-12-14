#!/bin/sh
# Run from the consuming Cargo project. Use a separate dependency cache so
# a normal cargo build can never accidentally pick up a custom SDL archive.
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd -P)
case "$(rustc -vV | sed -n 's/^host: //p')" in
    x86_64-unknown-linux-gnu) ;;
    *) echo "The local SDL port requires x86_64-unknown-linux-gnu." >&2; exit 1 ;;
esac
if test -n "${RUSTV_COMPILER:-}"; then
    driver=$(command -v "$RUSTV_COMPILER" || true)
elif test -n "${RUSTV_SDK:-}"; then
    driver="$RUSTV_SDK/rustv1"
else
    driver=$(command -v rustv1 || true)
fi
if test -z "$driver" || ! test -x "$driver" || ! test -x "$(dirname "$driver")/rustv-import"; then
    echo "Set RUSTV_COMPILER to a RustV 0.0.2 driver with rustv-import alongside it." >&2
    exit 1
fi
RUSTV_COMPILER=$(realpath "$driver")
export RUSTV_COMPILER
export CMAKE_TOOLCHAIN_FILE_x86_64_unknown_linux_gnu="$root/port/cmake/Cargo.cmake"
export CMAKE_TOOLCHAIN_FILE_wasm32_unknown_emscripten="$root/port/cmake/EmCargo.cmake"
export CMAKE_TOOLCHAIN_FILE_aarch64_linux_android="$root/port/cmake/android.toolchain.cmake"
export CARGO_TARGET_DIR="${RUSTV_SDL_TARGET_DIR:-$PWD/target/rustv-sdl}"
exec env "CMAKE_TOOLCHAIN_FILE_x86_64-unknown-linux-gnu=$CMAKE_TOOLCHAIN_FILE_x86_64_unknown_linux_gnu" \
    "CMAKE_TOOLCHAIN_FILE_wasm32-unknown-emscripten=$CMAKE_TOOLCHAIN_FILE_wasm32_unknown_emscripten" \
    "CMAKE_TOOLCHAIN_FILE_aarch64-linux-android=$CMAKE_TOOLCHAIN_FILE_aarch64_linux_android" \
    cargo "$@"
