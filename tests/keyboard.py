"""Compare SDL keyboard lookup, keyboard state and synthetic input traces."""
import argparse
import os
from pathlib import Path
import shlex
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
flags = [*shlex.split(os.environ.get("CC", "cc")), "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror"]
env = dict(os.environ, SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy")
for var in ("SDL_DYNAMIC_API", "SDL_KEYCODE_OPTIONS"):
    env.pop(var, None)

with tempfile.TemporaryDirectory() as t:
    binary = Path(t) / "keyboard"

    def run(build):
        subprocess.run([*flags, "-I", ROOT / "upstream/include", ROOT / "tests/keyboard.c",
                        build / "libSDL3.a", "-lm", "-ldl", "-pthread", "-o", binary], check=True)
        return subprocess.check_output([binary], env=env).splitlines()

    expected, actual = run(base), run(port)
    if expected != actual:
        for n, (a, b) in enumerate(zip(expected, actual)):
            if a != b:
                raise SystemExit(f"keyboard digest mismatch at line {n+1}\nSDL  {a!r}\nport {b!r}")
        raise SystemExit(f"unequal trace lengths {len(expected)} and {len(actual)}")
    assert sum(line.startswith(b"default ") for line in actual) == 512
    assert sum(line.startswith(b"custom ") for line in actual) == 32
    assert sum(line.startswith(b"hints ") for line in actual) == 8 * 21
    assert sum(line.startswith(b"unicode ") for line in actual) == 272
    print(f"33,554,432 default key lookups, 32 custom layouts, 168 maps with 14 hints each, Unicode and {int(actual[-1].split()[1])} events matched")
