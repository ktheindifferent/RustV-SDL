#!/bin/sh
# Run from the consuming Cargo project. Use a separate dependency cache so
# a normal cargo build can never accidentally pick up a custom SDL archive.
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd -P)
backend=$(command -v "${RUSTV_NATIVE_RUSTC:-${RUSTC:-rustc}}" || true)
if test -z "$backend" || ! test -x "$backend"; then
    echo "Set RUSTV_NATIVE_RUSTC to an executable Rust backend." >&2
    exit 1
fi
# Preserve the name of rustup's rustc proxy when making the path absolute.
case "$backend" in
    /*) ;;
    *) backend="$PWD/$backend" ;;
esac
export RUSTV_NATIVE_RUSTC="$backend"
host=$("$backend" -vV | sed -n 's/^host: //p')
case "$host" in
    x86_64-unknown-linux-gnu) ;;
    aarch64-unknown-linux-gnu|riscv64gc-unknown-linux-gnu)
        if test "${RUSTV_SDL_DIRECT:-0}" != 1; then
            echo "Use RUSTV_SDL_DIRECT=1 on $host." >&2; exit 1
        fi ;;
    *) echo "No local SDL port for $host." >&2; exit 1 ;;
esac
if test -n "${RUSTV_COMPILER:-}"; then
    driver=$(command -v "$RUSTV_COMPILER" || true)
elif test -n "${RUSTV_SDK:-}"; then
    driver="$RUSTV_SDK/rustv1"
else
    driver=$(command -v rustv1 || true)
fi
if test -z "$driver" || ! test -x "$driver" || ! test -x "$(dirname "$driver")/rustv-import"; then
    echo "Set RUSTV_COMPILER to a RustV 0.1.0-dev driver with rustv-import alongside it." >&2
    exit 1
fi
RUSTV_COMPILER=$(realpath "$driver")
export RUSTV_COMPILER
export CARGO_TARGET_DIR="${RUSTV_SDL_TARGET_DIR:-$PWD/target/rustv-sdl}"
case ${RUSTV_SDL_BINDINGS:-0} in
    0|1) ;;
    *) echo "RUSTV_SDL_BINDINGS must be 0 or 1." >&2; exit 2 ;;
esac
case ${RUSTV_SDL_DIRECT:-0} in
    0)
        if test "${RUSTV_SDL_BINDINGS:-0}" = 1; then
            echo "RustV bindings require RUSTV_SDL_DIRECT=1." >&2
            exit 2
        fi ;;
    1)
        # Select the host, CARGO_BUILD_TARGET or an explicit target. Ignore
        # application and test arguments following Cargo's "--".
        triple=''
        next=''
        for arg do
            if test -n "$next"; then
                triple=$arg
                next=
                continue
            fi
            case "$arg" in
                --) break ;;
                --target|--target=*)
                    if test -n "$triple"; then
                        echo "Build one RustV-SDL target at a time." >&2
                        exit 2
                    fi
                    case "$arg" in
                        --target) next=1 ;;
                        *) triple=${arg#--target=} ;;
                    esac ;;
            esac
        done
        if test -n "$next"; then
            echo "Missing target after --target." >&2
            exit 2
        fi
        triple=${triple:-${CARGO_BUILD_TARGET:-$host}}
        case "$triple" in
            x86_64-unknown-linux-gnu) target=linux ;;
            aarch64-unknown-linux-gnu) target=linux-arm64 ;;
            riscv64gc-unknown-linux-gnu) target=linux-riscv64 ;;
            aarch64-linux-android) target=android ;;
            x86_64-linux-android) target=android-x86_64 ;;
            x86_64-pc-windows-gnu|x86_64-pc-windows-msvc) target=windows ;;
            wasm32-unknown-emscripten) target=wasm ;;
            *) echo "No direct Cargo binding for $triple." >&2; exit 2 ;;
        esac
        profile=${RUSTV_SDL_PROFILE:-engine}
        case "$profile" in
            engine|full) ;;
            *) echo "RUSTV_SDL_PROFILE must be engine or full." >&2; exit 2 ;;
        esac
        build=${RUSTV_SDL_DIRECT_DIR:-$CARGO_TARGET_DIR/direct/$target-$profile}
        # Reserve stdout for Cargo's JSON stream. Always refresh the input
        # digest before Cargo decides which bindings and programs to reuse.
        # Serialize writers to this build tree, including tools/client.py.
        # Release the lock before Cargo can launch a long-lived application.
        mkdir -p -- "$build"
        configure_direct() {
            flock -x 9
            env -u CMAKE_TOOLCHAIN_FILE cmake -S "$root/port/cmake" -B "$build" -G Ninja \
                -DRUSTV_SDL_TARGET="$target" -DRUSTV_SDL_PROFILE="$profile" \
                -DRUSTV_COMPILER="$RUSTV_COMPILER" -DRUSTV_NATIVE_RUSTC="$backend" \
                -DRUSTV_SDL_CARGO_BUILD=ON \
                -DRUSTV_SDL_BINDINGS="${RUSTV_SDL_BINDINGS:-0}" >&2
            cmake --build "$build" --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-4}" \
                --target SDL3-static SDL3-cargo >&2
        }
        configure_direct 9<"$build"
        if test "$target" = windows; then
            if ! grep -Fxq "[target.$triple.SDL3]" "$build/rustv-sdl.toml"; then
                echo "No import library for $triple. Install llvm-dlltool for MSVC." >&2
                exit 1
            fi
            # Some engines link SDL themselves with sdl3-sys's no-link feature.
            # Resolve relative paths before Cargo enters a package directory.
            LANTERN_SDL3_LIB_DIR=$(CDPATH='' cd -- "$build" && pwd -P)
            export LANTERN_SDL3_LIB_DIR
            echo "Use the matching runtime DLL: $LANTERN_SDL3_LIB_DIR/SDL3.dll" >&2
        fi
        # Cargo plugins launch their own cargo check. Pass the SDL
        # settings to Clippy itself, which forwards them to that child.
        # A global --config before clippy is lost at the plugin boundary.
        command=
        if test "${1:-}" = clippy; then
            command=clippy
            shift
        fi
        if test "${RUSTV_SDL_BINDINGS:-0}" = 1; then
            set -- --config "$build/rustv-bindings.toml" "$@"
        fi
        if test "$command" = clippy; then
            exec cargo clippy --config "$build/rustv-sdl.toml" "$@"
        fi
        exec cargo --config "$build/rustv-sdl.toml" "$@" ;;
    *) echo "RUSTV_SDL_DIRECT must be 0 or 1." >&2; exit 2 ;;
esac

export CMAKE_TOOLCHAIN_FILE_x86_64_unknown_linux_gnu="$root/port/cmake/Cargo.cmake"
export CMAKE_TOOLCHAIN_FILE_wasm32_unknown_emscripten="$root/port/cmake/EmCargo.cmake"
export CMAKE_TOOLCHAIN_FILE_x86_64_linux_android="$root/port/cmake/android.toolchain.cmake"
export CMAKE_TOOLCHAIN_FILE_aarch64_linux_android="$root/port/cmake/android.toolchain.cmake"
exec env "CMAKE_TOOLCHAIN_FILE_x86_64-unknown-linux-gnu=$CMAKE_TOOLCHAIN_FILE_x86_64_unknown_linux_gnu" \
    "CMAKE_TOOLCHAIN_FILE_wasm32-unknown-emscripten=$CMAKE_TOOLCHAIN_FILE_wasm32_unknown_emscripten" \
    "CMAKE_TOOLCHAIN_FILE_x86_64-linux-android=$CMAKE_TOOLCHAIN_FILE_x86_64_linux_android" \
    "CMAKE_TOOLCHAIN_FILE_aarch64-linux-android=$CMAKE_TOOLCHAIN_FILE_aarch64_linux_android" \
    cargo "$@"
