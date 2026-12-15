"""Compare event masks, filtered reads, peeks, flushes and polling boundaries."""
import argparse
from itertools import zip_longest
import os
import shlex
from pathlib import Path
import subprocess
import tempfile

from software_records import ROOT, fallback, private_config, run
from slice_probe import build_slice_probe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("port", type=Path)
    parser.add_argument("--sanitize", action="store_true")
    parser.add_argument("--compiler", type=Path, help="check portable device polling deadlines")
    args = parser.parse_args()
    base, port = args.reference.resolve(), args.port.resolve()
    if (base / "libSDL3.a").samefile(port / "libSDL3.a"):
        parser.error("provide separate reference and downstream builds")
    os.environ.update(SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy")
    os.environ.pop("SDL_DYNAMIC_API", None)
    flags = []
    if args.sanitize:
        # SDL's original hint callbacks ignore parameters, and its timer constants are unsigned.
        flags = ["-Wno-unused-parameter", "-Wno-sign-compare", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-omit-frame-pointer",
                 "-I", ROOT / "upstream/src/events", "-I", ROOT / "port/adapter", *fallback(port, "streams", port / "rustv/RustV_events.c")]
        config = private_config(port, base)
        if "#define HAVE_DBUS_DBUS_H 1" in config.read_text():
            flags += shlex.split(subprocess.check_output(["pkg-config", "--cflags", "dbus-1"], text=True))
    with tempfile.TemporaryDirectory() as d:
        stock, trial = Path(d) / "stock", Path(d) / "port"
        binary = Path(d) / "event_queue"
        if args.compiler:
            deadline = Path(d) / "deadline"
            build_slice_probe(args.compiler, "event_deadline", deadline)
            subprocess.run([deadline], check=True)
        run(stock, base, "event_description")
        run(trial, port, "event_description", reference=base)
        if not stock.stat().st_size or trial.read_bytes() != stock.read_bytes():
            raise SystemExit("SDL_GetEventDescription transcript differs")
        print(trial.read_text().splitlines()[-1])
        run(stock, base, "event_queue")
        baseline = subprocess.check_output([binary, "oversized"], timeout=10)
        run(trial, port, "event_queue", flags, reference=base)
        assert subprocess.check_output([binary, "oversized"], timeout=10) == b"0 32768\n"
        print("Oversized reservation then one ID, stock SDL returned", baseline.decode().strip(),
              "and RustV-SDL returned 0 32768")
        counts = {}
        with stock.open("rb") as a, trial.open("rb") as b:
            for i, (left, right) in enumerate(zip_longest(a, b), start=1):
                if left != right:
                    raise SystemExit(f"event record {i}\nSDL    {left!r}\nRustV  {right!r}")
                key = left.split(b" ", 1)[0]
                counts[key] = counts.get(key, 0) + 1
        assert counts == {b"mask": 65536, b"pad": 12, b"queue": 30000}, counts
        print("65,536 event masks, 12 gamepad dependencies and 30,000 queue operations match")
        for _ in range(16):
            assert subprocess.check_output([binary, "reserve"], timeout=30) == (
                b"allocated 32768 unique event IDs with 8 threads\n")
        print("Eight threads claimed all 32,768 event IDs exactly once in each of 16 trials")


if __name__ == "__main__":
    main()
