"""Exercise the same virtual gamepad against two separately loaded SDL builds."""
import argparse
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

from slice_probe import build_slice_probe

ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("reference", type=Path)
parser.add_argument("ported", type=Path)
parser.add_argument("--steps", type=int, default=65536)
parser.add_argument("--no-virtual", action="store_true",
                    help="check the portable parser and public database without a virtual driver")
parser.add_argument("--compiler", type=Path, help="also verify virtual control masks and HID report bounds")
args = parser.parse_args()
if not 256 <= args.steps <= 65536:
    parser.error("use 256 to 65536 steps")
base, port = [d.resolve() for d in (args.reference, args.ported)]
if (base / "libSDL3.so").samefile(port / "libSDL3.so"):
    parser.error("provide separate reference and downstream builds")

with tempfile.TemporaryDirectory() as t:
    if args.compiler:
        for name in ("virtual_gamepad", "hid_input"):
            probe = Path(t) / name
            build_slice_probe(args.compiler, name, probe)
            subprocess.run([probe], check=True)
    binary = Path(t) / "gamepad"
    flags = [*shlex.split(os.environ.get("CC", "cc")), "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror"]
    subprocess.run([*flags, "-I", port / "rustv", ROOT / "tests/gamepad_bounds.c",
                    port / "rustv/rustv_sdl.o", "-lm", "-o", binary], check=True)
    subprocess.run([binary], check=True)
    def compile_probe(name):
        subprocess.run([*flags, "-I", ROOT / "upstream/include", ROOT / "tests" / name,
                        "-L", base, "-lSDL3", "-o", binary], check=True)

    def run(build):
        env = dict(os.environ, SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy",
                   LD_LIBRARY_PATH=str(build), SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS="1",
                   SDL_GAMECONTROLLERCONFIG="", SDL_GAMECONTROLLERCONFIG_FILE="")
        env.pop("SDL_DYNAMIC_API", None)
        return subprocess.check_output([binary, str(args.steps)], env=env).splitlines()

    compile_probe("gamepad_hints.c")
    expected, actual = run(base), run(port)
    if not actual or actual != expected:
        raise SystemExit("gamepad hint comparison failed")
    print(actual[-1].decode())
    if args.no_virtual:
        raise SystemExit(0)

    compile_probe("virtual_gamepad.c")
    expected, actual = run(base), run(port)
    for n, (a, b) in enumerate(zip(expected, actual, strict=True)):
        if a != b:
            raise SystemExit(f"virtual layout mismatch at line {n + 1}\nSDL  {a!r}\nport {b!r}")
    controls = sum(line.startswith(b"controls ") for line in actual)
    assert controls == 192
    print(f"{controls} sparse virtual layouts matched, including button mapping and trigger rest values")

    compile_probe("gamepad.c")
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
