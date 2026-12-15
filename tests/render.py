"""Compare the logical rectangles, pointer events and software output of two SDL builds."""
import argparse
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

from slice_probe import build_slice_probe


def read(probe, library, cases):
    env = dict(os.environ, SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy",
               LD_LIBRARY_PATH=str(library.resolve().parent))
    env.pop("SDL_DYNAMIC_API", None)
    env.pop("SDL_RENDER_DRIVER", None)
    deps = subprocess.check_output(["ldd", probe], env=env, text=True)
    line, = [line for line in deps.splitlines() if "libSDL3.so" in line]
    linked = line.split(" => ", 1)[1].rsplit(" (", 1)[0]
    if not library.samefile(linked):
        raise AssertionError(f"wrong SDL library for {library}\n{deps}")
    return subprocess.check_output([probe, str(cases)], text=True, env=env).splitlines()


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("reference", type=Path)
    cli.add_argument("port", type=Path)
    cli.add_argument("--cases", type=int, default=1000)
    cli.add_argument("--compiler", type=Path, help="also check portable grid coordinates with --grid")
    mode = cli.add_mutually_exclusive_group()
    mode.add_argument("--grid", action="store_true", help="compare nine-slice textures and surfaces")
    mode.add_argument("--geometry", action="store_true", help="exercise clipped indexed triangle batches")
    args = cli.parse_args()
    if args.compiler and not args.grid:
        cli.error("--compiler requires --grid")
    if args.cases < 1 or args.reference.samefile(args.port):
        raise ValueError("choose a positive case count and two different libraries")
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as folder:
        source = "geometry" if args.geometry else "grid" if args.grid else "render"
        probe = Path(folder) / source
        subprocess.run([*shlex.split(os.getenv("CC", "cc")), "-O2", "-std=c99",
                        "-Wall", "-Wextra", "-Werror", "-I", root / "upstream/include",
                        root / "tests" / (source + ".c"), args.reference, "-o", probe], check=True)
        left = read(probe, args.reference, args.cases)
        right = read(probe, args.port, args.cases)
        for i, (a, b) in enumerate(zip(left, right, strict=True)):
            if a != b:
                raise AssertionError(f"case {i}\nreference {a}\nport      {b}")
        assert len(left) == ({"render": 3, "grid": 2, "geometry": 1}[source]) * args.cases
        images = {row.split(" image ")[1] for row in left if " image " in row}
        if args.cases >= 100 and len(images) < 5:
            raise AssertionError("insufficient variety in rendered output")
        if args.grid:
            if args.compiler:
                binary = Path(folder) / "texture_grid"
                build_slice_probe(args.compiler, "texture_grid", binary)
                subprocess.run([binary], check=True)
            assert all(" surface image " in row for row in left[1::2])
            print(f"{args.cases:,} surface panels and {args.cases:,} textures matched, "
                  f"including {args.cases // 2:,} tiled textures")
            return
        if args.geometry:
            print(f"{len(left):,} geometry frame hashes matched across {4 * len(left):,} triangles")
            return
        print(f"{len(left):,} viewports with mouse and touch events matched, "
              f"including {sum(' image ' in row for row in left):,} frame hashes")


if __name__ == "__main__":
    main()
