"""Compare software-renderer records including API errors and guard bytes."""
import argparse
import os
from pathlib import Path
import shlex
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
header = struct.Struct("=14i")
cc = [*shlex.split(os.environ.get("CC", "cc")), "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror"]


def uses_native(build, group):
    members = subprocess.check_output(["ar", "t", build / "libSDL3.a"], text=True).splitlines()
    return f"rustv_{group}.o" in members


def fallback(build, group, *sources):
    """Only instrument a C implementation if the archive actually uses it."""
    return [] if uses_native(build, group) else list(sources)


def private_config(build, reference=None):
    """Choose the C build's private SDL configuration for an ABI probe."""
    pattern = "include-config-*/build_config/SDL_build_config.h"
    headers = list(build.glob(pattern))
    # The direct RustV build has no SDL C configuration of its own.
    if not headers and reference is not None:
        headers = list(reference.glob(pattern))
    if len(headers) != 1:
        raise ValueError(f"Expected one SDL_build_config.h for {build}, found {headers}")
    return headers[0]


def run(path, build, test, extra_flags=(), *, reference=None):
    config = private_config(build, reference)
    binary = path.parent / test
    subprocess.run([*cc, *extra_flags, "-I", ROOT / "upstream/include", "-I", ROOT / "upstream/src",
                    "-I", build / "rustv",
                    "-I", config.parent, ROOT / f"tests/{test}.c", build / "libSDL3.a",
                    "-lm", "-ldl", "-pthread", "-o", binary], check=True)
    with path.open("wb") as trace:
        subprocess.run([binary], stdout=trace, check=True, timeout=90)


def compare(test, count, label, *, expect_errors=True, reference_flags=(), negative="error"):
    parser = argparse.ArgumentParser(description=f"Compare {label} with stock SDL")
    parser.add_argument("reference", type=Path)
    parser.add_argument("ported", type=Path)
    options = parser.parse_args()
    base, port = [d.resolve() for d in (options.reference, options.ported)]
    if (base / "libSDL3.a").samefile(port / "libSDL3.a"):
        parser.error("provide separate reference and downstream builds")
    with tempfile.TemporaryDirectory() as temp:
        original = Path(temp) / "reference"
        actual = Path(temp) / "ported"
        run(original, base, test, reference_flags)
        run(actual, port, test, reference=base)
        total = errors = 0
        with original.open("rb") as a, actual.open("rb") as b:
            for case in range(count):
                left = header.unpack(a.read(header.size))
                right = header.unpack(b.read(header.size))
                original_error = a.read(left[-2])
                port_error = b.read(right[-2])
                if left != right or original_error != port_error:
                    raise SystemExit(f"{test} {case} metadata\nSDL  {left} {original_error}\nport {right} {port_error}")
                errors += int(not left[-3])
                length = left[-1]
                before, after = a.read(length), b.read(length)
                assert left[0] == case and len(before) == len(after) == length
                if before != after:
                    first = next(i for i in range(length) if before[i] != after[i])
                    raise SystemExit(f"{test} {case} {left}\nbyte {first}: {before[first]} vs {after[first]}")
                total += length
            assert not a.read(1) and not b.read(1)
        assert (errors > 0) == expect_errors, errors
    print(f"{count:,} {label} matched SDL across {total:,} bytes, including {errors:,} {negative} cases")
    return port
