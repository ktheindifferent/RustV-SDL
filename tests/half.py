"""Exercise binary16 conversion in the actual RustV-SDL object."""
import argparse
import ctypes as ct
import math
import os
from pathlib import Path
import shlex
import struct
import subprocess
import tempfile


def decode(bits):
    return struct.unpack(">e", bits.to_bytes(2, "big"))[0]


def check(lib):
    read = lib.rv_sdl_from_half
    read.argtypes = [ct.c_uint64]
    read.restype = ct.c_float
    write = lib.rv_sdl_to_half
    write.argtypes = [ct.c_float]
    write.restype = ct.c_uint64
    for word in range(65536):
        expected = decode(word)
        value = read(word)
        if math.isnan(expected):
            assert math.isnan(value), word
            assert write(value) == (word | 0x200), word  # quiet the NaN
        else:
            assert struct.pack(">f", value) == struct.pack(">f", expected), word
            assert write(expected) == word, word

    # Probe both neighbors of every rounding boundary, including the
    # transition to normal values and the tie that overflows to infinity.
    count = 0
    for lo in range(0x7c00):
        hi = lo + 1
        mid = (decode(lo) + (decode(hi) if hi < 0x7c00 else 65536.0)) / 2
        bits = int.from_bytes(struct.pack(">f", mid), "big")
        for offset, rounded in [(-1, lo), (0, lo + (lo & 1)), (1, hi)]:
            sample = struct.unpack(">f", (bits + offset).to_bytes(4, "big"))[0]
            assert write(sample) == rounded, (lo, offset, sample)
            assert write(-sample) == (rounded | 0x8000), (lo, offset, -sample)
            count += 2
    print(f"65,536 half words and {count:,} positive and negative boundary values passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="directory containing rustv/rustv_sdl.o")
    target = parser.parse_args().build / "rustv/rustv_sdl.o"
    with tempfile.TemporaryDirectory() as work:
        path = Path(work) / "half.so"
        subprocess.run([*shlex.split(os.environ.get("CC", "cc")), "-shared", target,
                        "-lm", "-o", path], check=True)
        check(ct.CDLL(str(path)))
