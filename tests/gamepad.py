"""Exercise the same virtual gamepad against two separately loaded SDL builds."""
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
parser.add_argument("--steps", type=int, default=65536)
args = parser.parse_args()
if not 256 <= args.steps <= 65536:
    parser.error("use 256 to 65536 steps")
base, port = [d.resolve() for d in (args.reference, args.ported)]
if (base / "libSDL3.so").samefile(port / "libSDL3.so"):
    parser.error("provide separate reference and downstream builds")

with tempfile.TemporaryDirectory() as t:
    binary = Path(t) / "gamepad"
    flags = [*shlex.split(os.environ.get("CC", "cc")), "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror"]
    subprocess.run([*flags, "-I", port / "rustv", ROOT / "tests/gamepad_bounds.c",
                    port / "rustv/rustv_sdl.o", "-lm", "-o", binary], check=True)
    subprocess.run([binary], check=True)
    subprocess.run([*flags,
                    "-I", ROOT / "upstream/include", ROOT / "tests/gamepad.c", "-L", base, "-lSDL3",
                    "-o", binary], check=True)

    def run(build):
        env = dict(os.environ, SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy",
                   LD_LIBRARY_PATH=str(build), SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS="1",
                   SDL_GAMECONTROLLERCONFIG="", SDL_GAMECONTROLLERCONFIG_FILE="")
        env.pop("SDL_DYNAMIC_API", None)
        return subprocess.check_output([binary, str(args.steps)], env=env).splitlines()

    expected, actual = run(base), run(port)
    if actual != expected:
        for n, (a, b) in enumerate(zip(expected, actual)):
            if a != b:
                raise SystemExit(f"gamepad trace mismatch at line {n+1}\nSDL  {a!r}\nport {b!r}")
        raise SystemExit(f"unequal trace lengths {len(expected)} and {len(actual)}")
    frames = sum(line.startswith(b"tick ") for line in actual)
    events = sum(int(line.split()[2]) for line in actual if line.startswith(b"events "))
    maps = sum(line.startswith(b"map ") for line in actual)
    assert maps == 6 and frames == 2 * args.steps + 4 * min(4096, args.steps)
    print(f"Gamepad names, labels, {maps} mappings, {frames} frames and {events} events match SDL")
