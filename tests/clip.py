"""Compare portable RustV conversion with x86-64 SDL clips and streams."""
import argparse
import os
from pathlib import Path
import shlex
import subprocess
from tempfile import TemporaryDirectory

from slice_probe import build_slice_probe

ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("reference", type=Path)
parser.add_argument("objects", type=Path, help="directory with rustv_sdl.o and rustv_sdl.h")
parser.add_argument("--short", type=int, default=50000)
parser.add_argument("--long", type=int, default=1000)
parser.add_argument("--stream", action="store_true", help="compare each block and the full recording")
parser.add_argument("--compiler", type=Path, help="also test the safe-slice interface with overflow checks")
args = parser.parse_args()
source = "clip_stream.c" if args.stream else "clip.c"
env = dict(os.environ, SDL_AUDIO_DRIVER="dummy", SDL_VIDEO_DRIVER="dummy")
env.pop("SDL_DYNAMIC_API", None)
env.pop("SDL_CPU_FEATURE_MASK", None)
with TemporaryDirectory() as tmp:
    probe = Path(tmp) / "clip"
    subprocess.run([
        *shlex.split(os.environ.get("CC", "cc")), "-O2", "-std=c99", "-Wall", "-Wextra",
        "-Werror", "-I", ROOT / "upstream/include", "-I", args.objects,
        ROOT / "tests" / source, args.reference / "libSDL3.a", args.objects / "rustv_sdl.o",
        "-lm", "-ldl", "-pthread", "-o", probe,
    ], check=True)
    subprocess.run([probe, str(args.short), str(args.long)], env=env, check=True)
    if args.compiler:
        binary = Path(tmp) / "clip-slices"
        build_slice_probe(args.compiler, "clip_stream", binary, env=env)
        subprocess.run([binary], check=True, timeout=60)
