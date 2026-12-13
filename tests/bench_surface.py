"""Report game canvas CPU timings. Compare on an otherwise idle system."""
import argparse
import os
from pathlib import Path
import shlex
from statistics import median
import subprocess
import tempfile

from render import read

cli = argparse.ArgumentParser(description=__doc__)
cli.add_argument("reference", type=Path)
cli.add_argument("port", type=Path)
mode = cli.add_mutually_exclusive_group()
mode.add_argument("--scale", type=int, choices=range(1, 7), default=4)
mode.add_argument("--triangles", action="store_true", help="time two triangles covering the 320 by 180 canvas")
mode.add_argument("--draw", action="store_true", help="time point batches, line strips and full-canvas blends")
mode.add_argument("--blit", action="store_true", help="time color conversions and a modulated surface blend")
mode.add_argument("--packed", action="store_true", help="time packed RGB and keyed copies")
mode.add_argument("--alpha", action="store_true", help="time per-pixel and constant opacity")
mode.add_argument("--rle", action="store_true", help="time cached full and cropped sprite draws")
args = cli.parse_args()
if args.reference.samefile(args.port):
    cli.error("two different SDL libraries required")


def times(lines):
    groups = {}
    for row in lines:
        key, text = row.split()
        groups.setdefault(key, []).append(float(text))
    assert len(groups) == (5 if args.triangles else 6) and all(len(values) == 7 for values in groups.values())
    return {key: median(values) for key, values in groups.items()}


root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as folder:
    probe = Path(folder) / "profile"
    source = ("bench_rle.c" if args.rle else "bench_triangle.c" if args.triangles else "bench_draw.c" if args.draw
              else "bench_blit.c" if args.blit or args.packed or args.alpha else "bench_surface.c")
    flags = ["-DPACKED"] if args.packed else ["-DALPHA"] if args.alpha else []
    subprocess.run([*shlex.split(os.getenv("CC", "cc")), *flags, "-O2", "-std=c99",
                    "-Wall", "-Wextra", "-Werror", "-I", root / "upstream/include",
                    root / "tests" / source, args.reference, "-o", probe], check=True)
    original, port = (times(read(probe, lib, args.scale)) for lib in (args.reference, args.port))
    if args.triangles:
        print("320x180, median CPU milliseconds per pair of triangles")
    elif args.draw:
        print("320x180, median CPU milliseconds for 1024 points, a 320-vertex path or one full fill")
    elif args.packed:
        print("320x180, median CPU milliseconds per packed or keyed copy")
    elif args.alpha:
        print("320x180, median CPU milliseconds per alpha blend")
    elif args.rle:
        print("Median CPU microseconds per cached draw, 320x180 or 8 rows of a 320x4096 surface")
    elif args.blit:
        print("320x180, median CPU milliseconds for one conversion or modulated blend")
    else:
        print(f"320x180 to {320*args.scale}x{180*args.scale}, median milliseconds per operation")
    print("Operation       SDL        RustV-SDL")
    for key in original:
        print(f"{key:10} {original[key]:10.4f} {port[key]:13.4f}")
