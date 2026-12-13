"""Compare RGB conversion with a separate, statically linked SDL reference."""
import argparse
import os
from pathlib import Path
import shlex
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path, help="unmodified build containing libSDL3.a")
    parser.add_argument("port", type=Path, help="downstream build containing rustv/rustv_sdl.o")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    kernels = args.port / "rustv"
    library = args.reference / "libSDL3.a"
    if library.samefile(args.port / "libSDL3.a"):
        parser.error("provide different reference and downstream builds")
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "convert"
        subprocess.run([*shlex.split(os.getenv("CC", "cc")), "-std=c11", "-O2", "-Wall",
                        "-Wextra", "-Werror", "-I", root / "upstream/include", "-I", kernels,
                        root / "tests/convert.c", kernels / "rustv_sdl.o", library, "-lm", "-ldl",
                        "-pthread", "-o", exe], check=True)
        env = dict(os.environ)
        env.pop("SDL_DYNAMIC_API", None)
        env.pop("SDL_CPU_FEATURE_MASK", None)
        subprocess.run([exe], env=env, check=True, timeout=180)
        env["SDL_CPU_FEATURE_MASK"] = "-all"
        subprocess.run([exe], env=env, check=True, timeout=180)
        config, = args.reference.glob("include-config-*/build_config/SDL_build_config.h")
        subprocess.run([*shlex.split(os.getenv("CC", "cc")), "-std=c11", "-O2", "-Wall",
                        "-Wextra", "-Werror", "-I", root / "upstream/include", "-I", kernels,
                        "-I", root / "upstream/src", "-I", config.parent, root / "tests/window.c",
                        kernels / "rustv_sdl.o", library, "-lm", "-ldl", "-pthread", "-o", exe],
                       check=True)
        subprocess.run([exe], env=env, check=True, timeout=180)


if __name__ == "__main__":
    main()
