#!/usr/bin/env python3
"""Compile a native RustV program against a configured RustV-SDL build."""
# SPDX-License-Identifier: Zlib
import argparse
import os
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory

TARGETS = {
    "linux": ("x86_64-unknown-linux-gnu", None),
    "linux-arm64": ("aarch64-unknown-linux-gnu", "aarch64-linux-gnu-gcc"),
    "windows": ("x86_64-pc-windows-gnu", "x86_64-w64-mingw32-gcc"),
    "android": ("aarch64-linux-android", None),
    "android-x86_64": ("x86_64-linux-android", None),
    "wasm": ("wasm32-unknown-emscripten", "emcc"),
}


def lower(compiler, source, work):
    if source.is_dir():
        tree = work / "modules"
        subprocess.run([compiler, "project", "emit", source, "-o", tree, "--modules-only"],
                       check=True)
        return tree / "main.rs"
    code = work / "main.rs"
    with code.open("wb") as stream:
        subprocess.run([compiler, "project", "lower", source], stdout=stream, check=True)
    return code


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="direct build configured with -DRUSTV_SDL_BINDINGS=ON")
    parser.add_argument("source", type=Path, help="a native .rv file or a directory with main.rv")
    parser.add_argument("-o", "--output", type=Path, required=True)
    parser.add_argument("-O", action="store_true", help="optimize the application")
    parser.add_argument("--linker", help="override the target linker")
    args = parser.parse_args()

    folder = args.build.resolve()
    cache = folder / "CMakeCache.txt"
    if not cache.is_file():
        parser.error("Configure the SDL build with cmake -S port/cmake -B BUILD -DRUSTV_SDL_BINDINGS=ON")
    config = dict(re.findall(r"^(\w+):\w+=(.*)$", cache.read_text(), re.M))
    platform = config.get("RUSTV_SDL_TARGET")
    if platform not in TARGETS or config.get("RUSTV_SDL_BINDINGS", "").upper() not in ("1", "ON", "YES", "TRUE"):
        parser.error("Select a direct RustV-SDL build with -DRUSTV_SDL_BINDINGS=ON")
    source = args.source.resolve()
    entry = source / "main.rv" if source.is_dir() else source
    if not entry.is_file() or entry.suffix != ".rv":
        parser.error("Choose a native .rv file or a directory containing main.rv")
    if args.output.resolve() == entry:
        parser.error("The executable and source must have different paths")

    sdk = os.getenv("RUSTV_SDK")
    compiler = (os.getenv("RUSTV_COMPILER") or config.get("RUSTV_COMPILER")
                or (Path(sdk) / "rustv1" if sdk else "rustv1"))
    backend = os.getenv("RUSTV_NATIVE_RUSTC") or config.get("RUSTV_NATIVE_RUSTC") or "rustc"
    triple, linker = TARGETS[platform]
    if platform.startswith("android") and not args.linker:
        ndk = os.getenv("ANDROID_NDK_HOME") or os.getenv("ANDROID_NDK_ROOT")
        if not ndk:
            parser.error("Set ANDROID_NDK_HOME or supply --linker for Android")
        linker = Path(ndk) / "toolchains/llvm/prebuilt/linux-x86_64/bin" / f"{triple}21-clang"

    subprocess.run(["cmake", "--build", folder, "--target", "SDL3-rustv", "--parallel",
                    os.getenv("CMAKE_BUILD_PARALLEL_LEVEL") or "4"], check=True)
    command = [backend, "--edition=2024", "--extern", f"sdl3_sys={folder}/libsdl3_sys.rlib"]
    if platform != "linux":
        command += ["--target", triple]
    if args.linker or linker:
        command += ["-C", f"linker={args.linker or linker}"]
    if platform == "windows" or platform.startswith("android"):
        command += ["-L", f"native={folder}"]
    if args.O:
        command.append("-O")
    with TemporaryDirectory(prefix="rustv-sdl-") as directory:
        code = lower(compiler, source, Path(directory))
        subprocess.run([*command, code, "-o", args.output], check=True)


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as error:
        sys.exit(error.returncode)
