"""Compare software triangle operations with stock SDL, including error cases."""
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
options = parser.parse_args()
base, port = [d.resolve() for d in (options.reference, options.ported)]
if (base / "libSDL3.a").samefile(port / "libSDL3.a"):
    parser.error("provide separate reference and downstream builds")
header = struct.Struct("=14i")
cc = [*shlex.split(os.environ.get("CC", "cc")), "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror"]


def run(path, build):
    config, = build.glob("include-config-*/build_config/SDL_build_config.h")
    binary = path.parent / "triangle"
    subprocess.run([*cc, "-I", ROOT / "upstream/include", "-I", ROOT / "upstream/src",
                    "-I", config.parent, ROOT / "tests/triangle.c", build / "libSDL3.a",
                    "-lm", "-ldl", "-pthread", "-o", binary], check=True)
    with path.open("wb") as trace:
        subprocess.run([binary], stdout=trace, check=True, timeout=90)


with tempfile.TemporaryDirectory() as temp:
    original = Path(temp) / "reference"
    actual = Path(temp) / "ported"
    run(original, base)
    run(actual, port)
    total = errors = 0
    with original.open("rb") as a, actual.open("rb") as b:
        for case in range(49152):
            left = header.unpack(a.read(header.size))
            right = header.unpack(b.read(header.size))
            original_error = a.read(left[-2])
            port_error = b.read(right[-2])
            if left != right or original_error != port_error:
                raise SystemExit(f"triangle {case} metadata\nSDL  {left} {original_error}\nport {right} {port_error}")
            errors += int(not left[-3])
            length = left[-1]
            before, after = a.read(length), b.read(length)
            assert left[0] == case and len(before) == len(after) == length
            if before != after:
                first = next(i for i in range(length) if before[i] != after[i])
                raise SystemExit(f"triangle {case} {left}\nbyte {first}: {before[first]} vs {after[first]}")
            total += length
        assert not a.read(1) and not b.read(1)
    assert errors > 0
print(f"49,152 triangles matched SDL across {total:,} bytes, including {errors:,} error cases")
