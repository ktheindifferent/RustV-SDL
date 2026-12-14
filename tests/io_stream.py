"""Compare fixed, read-only and dynamic streams with unmodified SDL."""
import argparse
import os
import subprocess
from pathlib import Path
import struct
import tempfile

from software_records import ROOT, fallback, run

FIELDS = struct.Struct("=6Q")


def records(stream):
    while entry := stream.read(FIELDS.size):
        fields = FIELDS.unpack(entry)
        size, error = fields[-2:]
        payload = stream.read(size + error)
        assert len(payload) == size + error
        yield fields, payload[:size], payload[size:]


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
    flags = []
    if args.sanitize:
        # This translation unit also contains SDL's original fd callbacks.
        flags = ["-Wno-error=sign-compare", "-Wno-error=unused-parameter",
                 "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-omit-frame-pointer",
                 "-I", ROOT / "upstream/src/io", "-I", ROOT / "port/adapter", *fallback(port, "io", port / "rustv/RustV_iostream.c")]
    with tempfile.TemporaryDirectory() as temp:
        a, b = Path(temp) / "original", Path(temp) / "downstream"
        run(a, reference, "io_stream")
        run(b, port, "io_stream", flags)
        with a.open("rb") as left, b.open("rb") as right:
            total = 0
            for i, (x, y) in enumerate(zip(records(left), records(right), strict=True)):
                if x != y:
                    raise AssertionError((i, x[0], y[0], x[1][:24], y[1][:24], x[2], y[2]))
                total += 1
        expected = 3 * 129 * 161 + 3 * (2 * 3 + 4 * (4 + 6 + 10)) + 2
        assert total == expected, total
        print(f"Matched {total:,} stream operations including partial words, properties and file data")
        run(a, reference, "io_file", ["-DREFERENCE"])
        run(b, port, "io_file", flags)
        assert a.read_bytes() == b"ABCDCDCD" and b.read_bytes() == b"ABCDEFGH"
        print("Corrected repeated two-byte writes and checked 240 read/write pairs, retries and ownership")
        if args.compiler:
            folder = Path(temp)
            slices = folder / "slices.rs"
            exe = folder / "io_slices"
            subprocess.run([args.compiler.resolve(), "emit-sync", "--slices",
                            *sorted((ROOT / "port/src").glob("*.rv")), "-o", slices], check=True)
            subprocess.run(["rustc", "--edition=2021", "-C", "opt-level=1", "-C", "overflow-checks=on",
                            ROOT / "tests/io_stream.rs", "-o", exe], check=True,
                           env={**os.environ, "RUSTV_SLICES": str(slices)})
            subprocess.run([exe], check=True, timeout=60)


if __name__ == "__main__":
    main()
