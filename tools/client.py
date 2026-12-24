#!/usr/bin/env python3
"""Compile a native RustV program against a configured RustV-SDL build."""
# SPDX-License-Identifier: Zlib
import argparse
import fcntl
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
from urllib.parse import quote

TARGETS = {
    "linux": ("x86_64-unknown-linux-gnu", None),
    "linux-riscv64": ("riscv64gc-unknown-linux-gnu", "riscv64-linux-gnu-gcc"),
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


def build_web(command, code, output):
    # Keep generated sidecars apart from ordinary hand-written JavaScript.
    script = code.parent / (output.stem + ".rustv.js")
    options = ("ALLOW_MEMORY_GROWTH=1", "MAX_WEBGL_VERSION=2",
               "GL_ENABLE_GET_PROC_ADDRESS=1", "EXIT_RUNTIME=1")
    flags = [f"-Clink-arg=-s{option}" for option in options]
    subprocess.run([*command, *flags, code, "-o", script], check=True)
    binary = script.with_suffix(".wasm")
    template = Path(__file__).resolve().parents[1] / "bindings/web/shell.html"
    shell = template.read_text(encoding="utf-8").replace("@RUSTV_SDL_SCRIPT@", quote(script.name))
    for source in (script, binary):
        shutil.copyfile(source, output.with_name(source.name))
    output.write_text(shell, encoding="utf-8")
    print(f"Serve {output.name}, {script.name} and {binary.name} together over HTTP")


def validate_outputs(parser, requested, folder, platform, entry):
    """Protect the input and the configured SDL tree before invoking the toolchain."""
    outputs = [requested]
    if requested.suffix.lower() == ".html":
        outputs.extend(requested.with_suffix(s) for s in (".rustv.js", ".rustv.wasm"))
    elif platform == "wasm" and requested.suffix.lower() == ".js":
        # Emscripten writes this alongside the requested JavaScript file.
        outputs.append(requested.with_suffix(".wasm"))

    protected = {(folder / name).resolve() for name in (
        "libSDL3.so", "libsdl3_sys.rlib", "SDL3.dll", "libSDL3.a", "libSDL3.dll.a", "SDL3.lib",
        "rustv-sdl.objects", "rustv-sdl.toml", "rustv-bindings.toml",
        "CMakeCache.txt", "build.ninja", "Makefile", "cmake_install.cmake",
    )}
    protected.add((Path(__file__).resolve().parents[1] / "bindings/web/shell.html").resolve())
    directories = [(folder / name).resolve() for name in ("rustv", "CMakeFiles", ".rustv-android")]
    entry = entry.resolve()
    seen = set()
    for target in outputs:
        output = target.resolve()
        if output in seen:
            parser.error("The HTML, JavaScript and WebAssembly files must be distinct")
        seen.add(output)
        if output == entry or (target.is_file() and ".rv" in (target.suffix, output.suffix)):
            parser.error("The executable cannot overwrite a RustV source file")
        versioned = output.parent == folder and output.name.startswith("libSDL3.so.")
        if versioned or output in protected or any(output.is_relative_to(path) for path in directories):
            parser.error("Choose an output outside the SDL build inputs")
        if output.exists() and not output.is_file():
            parser.error(f"Expected a file path for {target}")
        # Linkers and copyfile can truncate another name for this inode.
        if output.is_file() and output.stat().st_nlink > 1:
            parser.error(f"Choose an output without hard links for {target}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="direct build configured with -DRUSTV_SDL_BINDINGS=ON")
    parser.add_argument("source", type=Path, help="a native .rv file or a directory with main.rv")
    parser.add_argument("-o", "--output", type=Path, required=True,
                        help="executable path, a local Android .apk, or an Emscripten .js or .html")
    parser.add_argument("-O", action="store_true", help="optimize the application")
    parser.add_argument("--linker", help="override the target linker")
    parser.add_argument("--app-id", help="Android package name for a local .apk output")
    args = parser.parse_args()

    folder = args.build.resolve()
    if not folder.is_dir():
        parser.error(f"Missing SDL build directory {folder}")
    # A parallel Cargo invocation may reconfigure and replace the archive,
    # its bindings and the cache. Keep them together through the final link.
    lock = os.open(folder, os.O_DIRECTORY | os.O_RDONLY)
    try:
        fcntl.flock(lock, fcntl.LOCK_EX)
        build(parser, args, folder, lock)
    finally:
        os.close(lock)


def build(parser, args, folder, lock):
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
    apk = args.output.suffix.lower() == ".apk"
    web = args.output.suffix.lower() == ".html"
    validate_outputs(parser, args.output, folder, platform, entry)
    if web and platform != "wasm":
        parser.error("An .html output requires a wasm SDL build")
    if web and any(c in args.output.stem for c in "%?#"):
        parser.error("Choose an HTML filename without URL delimiters %, ? or #")
    if apk and not platform.startswith("android"):
        parser.error("An .apk output requires an android or android-x86_64 SDL build")
    if args.app_id is not None and not apk:
        parser.error("--app-id requires an .apk output")
    if apk:
        from android_apk import build_apk, find_sdk, validate_id
        package = "local.rustv.sdl" if args.app_id is None else args.app_id
        validate_id(package)
        android_sdk = find_sdk(config.get("CMAKE_PROJECT_VERSION"))

    sdk = os.getenv("RUSTV_SDK")
    # The emitted modules must use the toolchain that created the binding.
    # Fall back to the shell for older build trees without cached tool paths.
    compiler = (config.get("RUSTV_COMPILER") or os.getenv("RUSTV_COMPILER")
                or (Path(sdk) / "rustv1" if sdk else "rustv1"))
    backend = config.get("RUSTV_NATIVE_RUSTC") or os.getenv("RUSTV_NATIVE_RUSTC") or "rustc"
    triple, linker = TARGETS[platform]
    if platform.startswith("android") and not args.linker:
        ndk = os.getenv("ANDROID_NDK_HOME") or os.getenv("ANDROID_NDK_ROOT")
        if not ndk:
            parser.error("Set ANDROID_NDK_HOME or supply --linker for Android")
        linker = Path(ndk) / "toolchains/llvm/prebuilt/linux-x86_64/bin" / f"{triple}21-clang"

    subprocess.run(["cmake", "--build", folder, "--target", "SDL3-rustv", "--parallel",
                    os.getenv("CMAKE_BUILD_PARALLEL_LEVEL") or "4"], check=True, pass_fds=(lock,))
    command = [backend, "--edition=2024", "--extern", f"sdl3_sys={folder}/libsdl3_sys.rlib"]
    if platform != config.get("rv_host_target", "linux"):
        command += ["--target", triple]
    else:
        linker = None
    if args.linker or linker:
        command += ["-C", f"linker={args.linker or linker}"]
    if platform == "windows" or platform.startswith("android"):
        command += ["-L", f"native={folder}"]
    if args.O:
        command.append("-O")
    with TemporaryDirectory(prefix="rustv-sdl-") as directory:
        code = lower(compiler, source, Path(directory))
        args.output.parent.mkdir(parents=True, exist_ok=True)
        if apk:
            build_apk(compiler, command, code, folder, platform, android_sdk, package, args.output)
        elif web:
            build_web(command, code, args.output)
        else:
            subprocess.run([*command, code, "-o", args.output], check=True)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as error:
        sys.exit(str(error))
    except subprocess.CalledProcessError as error:
        sys.exit(error.returncode)
