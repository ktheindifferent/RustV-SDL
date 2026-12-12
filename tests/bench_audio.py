"""Measure the median processing cost of 1024 interleaved audio frames."""

import argparse
import os
from pathlib import Path
from statistics import median
import subprocess
from tempfile import TemporaryDirectory

from audio import compile_probe

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("reference", type=Path)
parser.add_argument("port", type=Path)
args = parser.parse_args()


def measure(program):
    env = dict(os.environ, SDL_AUDIO_DRIVER="dummy", SDL_VIDEO_DRIVER="dummy")
    env.pop("SDL_DYNAMIC_API", None)
    groups = {}
    for line in subprocess.check_output([program], env=env, text=True).splitlines():
        name, time = line.split()
        groups.setdefault(name, []).append(float(time))
    assert len(groups) == 7 and all(len(series) == 9 for series in groups.values())
    return {name: median(series) for name, series in groups.items()}


with TemporaryDirectory() as temp:
    a = compile_probe(args.reference, Path(temp) / "original", "bench_audio.c")
    b = compile_probe(args.port, Path(temp) / "port", "bench_audio.c")
    original, port = measure(a), measure(b)
    print("Median microseconds for 1024 frames (44100 to 48000 for resampling)")
    print("Operation            SDL      RustV-SDL")
    for name in original:
        print(f"{name:13} {original[name]:10.3f} {port[name]:14.3f}")
