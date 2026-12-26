"""Compare the port to a pinned plain SDL build, including non-SIMD rounding."""

import argparse
import os
import shlex
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory, TemporaryFile

ROOT = Path(__file__).resolve().parents[1]


def compile_probe(source, output, file="audio.c"):
    subprocess.run([
        *shlex.split(os.environ.get("CC", "cc")), "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror",
        "-I", ROOT / "upstream/include", ROOT / "tests" / file,
        source / "libSDL3.a", "-lm", "-ldl", "-pthread", "-o", output,
    ], check=True)
    return output


def compare(probes, env, mode, cases, runner=()):
    with TemporaryFile() as reference, TemporaryFile() as port, TemporaryFile() as mapped:
        corrected = 0
        if mode == "stream":
            subprocess.run([*runner, probes[0], "mapped", str(cases)], env=env, stdout=mapped, check=True)
            mapped.seek(0)
        for program, stream in zip(probes, (reference, port)):
            subprocess.run([*runner, program, mode, str(cases)], env=env, stdout=stream, check=True)
            stream.seek(0)
        for trial in range(-1, cases):
            a, b = reference.readline(), port.readline()
            if a != b or not a.endswith(b"\n"):
                raise SystemExit(f"{mode} trial {trial}, metadata mismatch {a!r} vs {b!r}")
            if mode == "stream" and mapped.readline() != a:
                raise SystemExit(f"stream trial {trial}, pre-mapping changed the frame counts")
            if trial == -1:
                cpu = a.decode().strip()[2:]
                if env.get("SDL_CPU_FEATURE_MASK") == "-all" and cpu != "sse2=0 neon=0":
                    raise SystemExit(f"failed to select scalar conversions ({cpu})")
            n = int(a.split(b" ", 1)[0])
            left, right = reference.read(n), port.read(n)
            if len(left) != n or len(right) != n:
                raise SystemExit(f"truncated output at trial {trial}")
            if mode == "stream":
                expected = mapped.read(n)
                if len(expected) != n:
                    raise SystemExit(f"truncated pre-mapped output at trial {trial}")
                corrected += left != expected
                left = expected
            if left != right:
                offset = next(k for k in range(n) if left[k] != right[k])
                start = offset - offset % 4
                raise SystemExit(
                    f"{mode} trial {trial}, {cpu}, {a.decode().strip()} at byte {offset}\n"
                    f"SDL   {left[start:start+24].hex(' ')}\n"
                    f"RustV {right[start:start+24].hex(' ')}"
                )
        if reference.read(1) or port.read(1) or mapped.read(1):
            raise SystemExit(f"unexpected extra output after trial {cases}")
        print(f"{mode} {cpu}, {cases:,} comparisons passed", flush=True)
        if mode == "stream":
            print(f"{corrected:,} corrected channel maps verified against pre-mapped SDL input", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("port", type=Path)
    parser.add_argument("--cases", type=int, default=20000)
    parser.add_argument("--mode", choices=("all", "internal", "pipeline", "rates", "resample", "audio", "stream"), default="all")
    parser.add_argument("--runner", default="", help="interpreter and arguments for cross-built probes")
    args = parser.parse_args()
    runner = shlex.split(args.runner)
    if args.reference.samefile(args.port):
        parser.error("two different SDL builds required")
    if args.cases < 1:
        parser.error("--cases must be positive")
    env = dict(os.environ, SDL_AUDIO_DRIVER="dummy", SDL_VIDEO_DRIVER="dummy")
    env.pop("SDL_DYNAMIC_API", None)
    env.pop("SDL_CPU_FEATURE_MASK", None)
    with TemporaryDirectory() as temp:
        probes = [
            compile_probe(args.reference, Path(temp) / "reference"),
            compile_probe(args.port, Path(temp) / "port"),
        ]
        for mode in ("internal", "pipeline", "rates", "resample", "audio", "stream"):
            if args.mode in ("all", mode):
                compare(probes, env, mode, args.cases, runner)
                compare(probes, dict(env, SDL_CPU_FEATURE_MASK="-all"), mode, args.cases, runner)


if __name__ == "__main__":
    main()
