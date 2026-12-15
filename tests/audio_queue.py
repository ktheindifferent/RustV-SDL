"""Validate audio queue ownership and channel routing against an independent sample order."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from slice_probe import build_slice_probe
from software_records import ROOT, fallback, cc


def build_probe(build, reference, source, path, flags):
    # Direct builds omit the private headers. Use the matching reference
    # configuration in that case. The overlay supplies its own configuration.
    pattern = "include-config-*/build_config/SDL_build_config.h"
    config, = list(build.glob(pattern)) or reference.glob(pattern)
    subprocess.run([*cc, "-I", ROOT / "upstream/include", "-I", ROOT / "upstream/src",
                    "-I", build / "rustv", "-I", config.parent, *flags, ROOT / source,
                    build / "libSDL3.a", "-lm", "-ldl", "-pthread", "-o", path], check=True)


def run(directory, reference, port, sanitize, compiler):
    env = dict(os.environ, SDL_AUDIO_DRIVER="dummy", SDL_VIDEO_DRIVER="dummy")
    env.pop("SDL_DYNAMIC_API", None)
    env.pop("SDL_CPU_FEATURE_MASK", None)
    flags = []
    if sanitize:
        # Stock SDL has an unused callback length and compares int with sizeof(float).
        flags = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-omit-frame-pointer",
                 "-Wno-unused-parameter", "-Wno-sign-compare", "-I", ROOT / "upstream/src/audio", "-I", ROOT / "port/adapter",
                 *fallback(port, "streams", port / "rustv/RustV_audioqueue.c", port / "rustv/RustV_audiocvt.c")]
    for name, build in [("SDL", reference), ("RustV-SDL", port)]:
        probe = directory / "route"
        extra = ["-DREFERENCE"] if build == reference else flags
        build_probe(build, reference, "tests/audio_route.c", probe, extra)
        for kind, system in [("default", env), ("scalar", dict(env, SDL_CPU_FEATURE_MASK="-all"))]:
            print(f"{name} {kind}", flush=True)
            subprocess.run([probe], check=True, timeout=90, env=system)

    # Exercise the internal queue with unaligned chunk sizes. The target
    # also checks private API failures outside the normal stream contract.
    probe = directory / "queue"
    build_probe(port, reference, "tests/audio_queue.c", probe, flags)
    subprocess.run([probe], check=True, timeout=30, env=env)
    if compiler:
        binary = directory / "queue-probe"
        build_slice_probe(compiler, "audio_queue", binary, env=env)
        subprocess.run([binary], check=True, timeout=60)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("ported", type=Path)
    parser.add_argument("--sanitize", action="store_true")
    parser.add_argument("--compiler", type=Path)
    args = parser.parse_args()
    reference, port = args.reference.resolve(), args.ported.resolve()
    if (reference / "libSDL3.a").samefile(port / "libSDL3.a"):
        parser.error("provide separate reference and downstream builds")
    with tempfile.TemporaryDirectory() as temp:
        run(Path(temp), reference, port, args.sanitize, args.compiler)


if __name__ == "__main__":
    main()
