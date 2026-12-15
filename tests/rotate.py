"""Compare every rotation output byte, including the indexed row padding."""
import argparse
import os
from pathlib import Path
import shlex
import struct
import subprocess
import tempfile

from software_records import private_config

ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("reference", type=Path)
parser.add_argument("ported", type=Path)
options = parser.parse_args()
base, port = [d.resolve() for d in (options.reference, options.ported)]
if (base / "libSDL3.a").samefile(port / "libSDL3.a"):
    parser.error("provide separate reference and downstream builds")
header = struct.Struct("=4I2i6I5d")
cc = [*shlex.split(os.environ.get("CC", "cc")), "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror"]


def run(path, build):
    config = private_config(build, base)
    cmd = ["-DCHECK_RUSTV", "-I", build / "rustv"] if build == port else []
    binary = path.parent / "rotate"
    subprocess.run([*cc, *cmd, "-I", ROOT / "upstream/include", "-I", ROOT / "upstream/src",
                    "-I", config.parent, ROOT / "tests/rotate.c", build / "libSDL3.a",
                    "-lm", "-ldl", "-pthread", "-o", binary], check=True)
    with path.open("wb") as trace:
        subprocess.run([binary], stdout=trace, check=True, timeout=90)


with tempfile.TemporaryDirectory() as temp:
    original = Path(temp) / "reference"
    actual = Path(temp) / "ported"
    run(original, base)
    run(actual, port)
    total = 0
    with original.open("rb") as a, actual.open("rb") as b:
        for case in range(32768):
            left, right = a.read(header.size), b.read(header.size)
            expected = header.unpack(left)
            if left != right:
                raise SystemExit(f"rotation {case} metadata\nSDL  {expected}\nport {header.unpack(right)}")
            length = expected[11]
            before, after = a.read(length), b.read(length)
            assert expected[0] == case and len(before) == len(after) == length
            if before != after:
                first = next(i for i in range(length) if before[i] != after[i])
                raise SystemExit(f"rotation {case} {expected}\nbyte {first}: {before[first]} vs {after[first]}")
            total += length
        assert not a.read(1) and not b.read(1)
print(f"32,768 rotations matched SDL across {total:,} bytes, bounds, factors, color keys and blend modes")
