#!/usr/bin/env python3
"""Exercise the shared RustV-SDL Vulkan lifecycle without loading a GPU driver."""
# SPDX-License-Identifier: Zlib
import argparse
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
ADAPTER = ROOT / "port/adapter"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--library", type=Path, help="Linux direct libSDL3.a for the image fault tests")
    args = parser.parse_args()
    compiler = os.environ.get("RUSTV_COMPILER") or "rustv1"
    backend = os.environ.get("RUSTV_NATIVE_RUSTC") or "rustc"
    sources = [ADAPTER / "SDL_gpu_surface.rv", ROOT / "tests/vulkan_surface.rv"]
    flags = []
    if args.library:
        sources.extend(ADAPTER / f"{name}.rv" for name in
                       ("vulkan_layout", "linux_assert", "SDL_gpu_vulkan", "SDL_gpu_backend", "SDL_gpu_images",
                        "SDL_gpu_swapchain", "SDL_gpu_window", "SDL_gpu_present",
                        "SDL_gpu_storage", "SDL_gpu_submit"))
        sources.extend(ROOT / f"tests/{name}.rv" for name in ("vulkan_images", "vulkan_swapchain", "vulkan_window", "vulkan_present", "vulkan_submit"))
        flags.extend(["--cfg", "vk_driver_tests", "-C", "opt-level=1",
                      "-C", f"link-arg={args.library.resolve(strict=True)}",
                      "-C", "link-arg=-Wl,--wrap=SDL_calloc_REAL,--wrap=SDL_free_REAL",
                      "-C", "link-arg=-Wl,--wrap=SDL_realloc_REAL,--wrap=SDL_SetPointerProperty_REAL",
                      "-l", "dl", "-l", "m", "-l", "pthread"])
    with TemporaryDirectory() as folder:
        work = Path(folder)
        for source in sources:
            with (work / source.with_suffix(".rs").name).open("wb") as output:
                subprocess.run([compiler, "project", "lower", source], stdout=output, check=True)
        if args.library:
            # A nested module can supply driver callbacks without widening the public ABI.
            with (work / "SDL_gpu_vulkan.rs").open("a") as parent:
                parent.write("\npub use backend::fault;\n")
            with (work / "SDL_gpu_backend.rs").open("a") as driver:
                driver.write('\n#[path = "vulkan_images.rs"] pub mod fault;\n')
        subprocess.run([backend, "--edition=2024", "vulkan_surface.rs", *flags, "-o", "probe"],
                       cwd=work, check=True)
        env = dict(os.environ, SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy")
        subprocess.run([work / "probe"], cwd=work, env=env, check=True, timeout=20)


if __name__ == "__main__":
    main()
