#!/usr/bin/env python3
"""Test GPU and Vulkan renderer shader selection and lifetime without a graphics driver."""
# SPDX-License-Identifier: Zlib
import argparse
import os
from pathlib import Path
import shlex
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
ADAPTER = ROOT / "port/adapter"
UPSTREAM = ROOT / "upstream"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--windows", action="store_true", help="test SPIR-V and DXIL with the Win64 backend")
    parser.add_argument("--runner", help="executable runner, e.g. wine for a Win64 build")
    args = parser.parse_args()
    rustv = os.environ.get("RUSTV_COMPILER", "rustv1")
    backend = os.environ.get("RUSTV_NATIVE_RUSTC", "rustc")
    compiler = "x86_64-w64-mingw32-gcc" if args.windows else "cc"
    cc = shlex.split(os.environ.get("CC", compiler))
    runner = shlex.split(args.runner) if args.runner else []
    layouts = ("win_runtime_layout",) if args.windows else ("video_layout", "linux_stat")
    target = ["--target", "x86_64-pc-windows-gnu"] if args.windows else []
    flags = ["-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
             "-I", UPSTREAM / "include", "-I", UPSTREAM / "src",
             "-I", UPSTREAM / "include/build_config"]
    if not args.windows:
        flags.extend(["-DSDL_GPU_VULKAN=1", "-DSDL_VIDEO_RENDER_GPU=1", "-DSDL_VIDEO_RENDER_VULKAN=1"])
    with TemporaryDirectory() as temp:
        work = Path(temp)
        for name in ("api_names", *layouts, "SDL_shaders_gpu", "SDL_gpu_programs",
                     "SDL_shaders_vulkan", "SDL_vulkan_programs"):
            with (work / f"{name}.rs").open("wb") as output:
                subprocess.run([rustv, "project", "lower", ADAPTER / f"{name}.rv"],
                               stdout=output, check=True)
        (work / "driver.rs").write_text(
            "#![no_std]\n"
            "#![allow(non_snake_case,non_camel_case_types,non_upper_case_globals,unused,unsafe_op_in_unsafe_fn)]\n"
            "#[macro_use] mod api_names;\n"
            f'#[path = "{layouts[0]}.rs"] mod layout;\n'
            "mod SDL_shaders_gpu;\n"
            "mod SDL_shaders_vulkan;\n")
        subprocess.run([backend, "--edition=2024", "--crate-type=lib", "-O", "-Cpanic=abort",
                        *target, "--emit=obj", "driver.rs", "-o", "shaders.o"], cwd=work, check=True)
        reference = ["-Wno-sign-compare", UPSTREAM / "src/render/gpu/SDL_shaders_gpu.c",
                     UPSTREAM / "src/render/vulkan/SDL_shaders_vulkan.c"]
        for name, sources in [("reference", reference), ("rustv", ["-DRUSTV_PORT", "shaders.o"])]:
            exe = work / (name + (".exe" if args.windows else ""))
            subprocess.run([*cc, *flags, ROOT / "tests/gpu_shaders.c", *sources, "-o", exe],
                           cwd=work, check=True)
            print(f"{name} GPU renderer", flush=True)
            subprocess.run([*runner, exe], cwd=work, check=True, timeout=90)


if __name__ == "__main__":
    main()
