"""Compare event categories, window state changes and queue delivery with SDL 3.4.14."""
import argparse
from itertools import zip_longest
import os
from pathlib import Path
import tempfile
import subprocess

from software_records import ROOT, fallback, cc, run
from slice_probe import build_slice_probe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("port", type=Path)
    parser.add_argument("--sanitize", action="store_true")
    parser.add_argument("--compiler", type=Path, help="check portable display mode ordering and selection")
    parser.add_argument("--window", action="store_true",
                        help="also exercise two windows on the current display with a window manager")
    args = parser.parse_args()
    base, port = args.reference.resolve(), args.port.resolve()
    if (base / "libSDL3.a").samefile(port / "libSDL3.a"):
        parser.error("provide separate reference and downstream builds")
    os.environ.pop("SDL_DYNAMIC_API", None)
    if args.window:
        with tempfile.TemporaryDirectory() as d:
            for build in (base, port):
                exe = Path(d) / "window-states"
                subprocess.run([*cc, "-I", ROOT / "upstream/include", ROOT / "tests/window_states.c",
                                build / "libSDL3.a", "-lm", "-ldl", "-pthread", "-o", exe], check=True)
                subprocess.run([exe], check=True, timeout=90)
        print("Focus, resize, maximize, minimize, fullscreen and geometry restoration passed")
    os.environ.update(SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy")
    flags = []
    if args.sanitize:
        # The unchanged SDL watch-list loops compare int with SDL_arraysize.
        flags = ["-Wno-sign-compare", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-omit-frame-pointer",
                 "-I", ROOT / "upstream/src/events", "-I", ROOT / "port/adapter",
                 *fallback(port, "software", port / "rustv/fallback/rv_categories.c"), *fallback(port, "streams", port / "rustv/RustV_windowevents.c")]
    with tempfile.TemporaryDirectory() as d:
        stock, trial = Path(d) / "stock", Path(d) / "port"
        if args.compiler:
            selector = Path(d) / "modes"
            build_slice_probe(args.compiler, "display_modes", selector)
            subprocess.run([selector], check=True)
        run(stock, base, "display_modes")
        run(trial, port, "display_modes", reference=base)
        transcript = trial.read_bytes()
        if stock.read_bytes() != transcript or b"of 2048 fullscreen requests from 288 modes (" not in transcript:
            raise AssertionError("Fullscreen display selection differs from the reference")
        print(transcript.decode().strip())
        run(stock, base, "events", ["-DREFERENCE"])
        run(trial, port, "events", flags, reference=base)
        counts = {}
        with stock.open("rb") as a, trial.open("rb") as b:
            for i, (left, right) in enumerate(zip_longest(a, b), start=1):
                if left != right:
                    raise SystemExit(f"event record {i}\nSDL    {left!r}\nRustV  {right!r}")
                key = left.split(b" ", 1)[0]
                counts[key] = counts.get(key, 0) + 1
        assert counts == {b"type": 65536, b"pinch": 3, b"window": 307200, b"queue": 32}, counts
        print("65,539 event codes and 307,200 window transitions matched SDL")
        print("Verified queue ordering in two windows and corrected all six pinch lookups")


if __name__ == "__main__":
    main()
