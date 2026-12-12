"""Compare generated pointer events, polling and subpixel accumulation."""
import argparse
import os
from pathlib import Path
import shlex
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("reference", type=Path)
parser.add_argument("ported", type=Path)
args = parser.parse_args()
base, port = [d.resolve() for d in (args.reference, args.ported)]
if (base / "libSDL3.a").samefile(port / "libSDL3.a"):
    parser.error("provide separate reference and downstream builds")
cc = [*shlex.split(os.environ.get("CC", "cc")), "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror"]
env = {k: v for k, v in os.environ.items() if not k.startswith("SDL_")}
env.update(SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy")
record = struct.Struct("=12I")

with tempfile.TemporaryDirectory() as t:
    binary = Path(t) / "mouse"

    def run(build):
        config, = build.glob("include-config-*/build_config/SDL_build_config.h")
        probe = ["-DCHECK_RUSTV", "-I", build / "rustv"] if build == port else []
        subprocess.run([*cc, *probe, "-I", ROOT / "upstream/include", "-I", ROOT / "upstream/src",
                        "-I", config.parent, ROOT / "tests/mouse.c", build / "libSDL3.a",
                        "-lm", "-ldl", "-pthread", "-o", binary], check=True)
        return subprocess.check_output([binary], env=env, timeout=60)

    expected, actual = run(base), run(port)
    if expected != actual:
        for n, (a, b) in enumerate(zip(record.iter_unpack(expected), record.iter_unpack(actual))):
            if a != b:
                raise SystemExit(f"mouse mismatch at record {n+1}\nSDL  {a}\nport {b}")
        raise SystemExit(f"unequal trace sizes {len(expected)} and {len(actual)}")
    frames, motions, clicks, wheels, transforms, *_ = record.unpack(actual[-record.size:])
    assert frames > 32000 and motions > 30000 and clicks > 8000 and wheels == 18000 and transforms > 8000
    assert len(actual) == record.size * (frames + motions + clicks + wheels + 1)
    print(f"{frames:,} polls, {motions:,} motions, {clicks:,} button events, {wheels:,} wheel events, "
          f"{transforms:,} custom transforms matched")
