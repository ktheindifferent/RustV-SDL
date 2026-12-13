"""Compare SDL pixel formats, palettes and color conversions with RustV-SDL."""
import argparse
import ctypes as c
import itertools
import os
from pathlib import Path
import random
import re
import shlex
import subprocess
import tempfile

from compare import Compare

ROOT = Path(__file__).resolve().parents[1]
U = c.c_uint32
Byte = c.c_uint8
Color = Byte * 4
Ptr = c.c_void_p


class Palette(c.Structure):
    _fields_ = [("ncolors", c.c_int), ("colors", c.POINTER(Color)),
                ("version", U), ("refcount", c.c_int)]


def compare_formats(test, formats, cases):
    test.bind("GetMasksForPixelFormat", U, *([Ptr] * 5))
    test.bind("GetPixelFormatForMasks", c.c_int, U, U, U, U, result=U)
    test.bind("GetPixelFormatDetails", U, result=Ptr)

    def get(method):
        out = [U(0xbadef00d) for _ in range(5)]
        ok = method(fmt, *map(c.byref, out))
        return ok, tuple(value.value for value in out)

    def details(method):
        value = method(fmt)
        return c.string_at(value, 32) if value else None

    rng = random.Random(0x341401)
    # Include all orders and layouts, valid or not. Avoid passing fabricated
    # format details to SDL_MapRGBA, which assumes sane shift counts.
    grid = (0x10002000 | kind << 24 | order << 20 | layout << 16 | size
            for kind, order, layout, size in itertools.product(range(4, 8), range(16), range(16), range(2, 5)))
    candidates = set(formats).union(grid, (rng.getrandbits(32) for _ in range(cases)))
    reverse = {(16, 0x003f, 0x07c0, 0xf800, 0)}
    for fmt in sorted(candidates):
        test.check("GetMasksForPixelFormat", get, hex(fmt))
        test.check("GetPixelFormatDetails", details, hex(fmt))
        if fmt in formats:
            ok, masks = get(test.libs[0].SDL_GetMasksForPixelFormat)
            assert ok
            for bits in (-1, 0, 1, 2, 4, 8, 12, 15, 16, 24, 30, 32, 64):
                for lane in range(1, 5):
                    for value in (0, masks[lane], masks[lane] ^ 1):
                        reverse.add((bits, *masks[1:lane], value, *masks[lane + 1:]))
    for values in sorted(reverse):
        test.check("GetPixelFormatForMasks", lambda fn: fn(*values), values)
    print(f"{len(candidates):,} formats with full details and {len(reverse):,} inverse masks matched")


def compare_colors(test, formats, cases):
    rng = random.Random(0x341402)
    start = test.count
    for n, suffix in ((3, "RGB"), (4, "RGBA")):
        test.bind("Map" + suffix, Ptr, Ptr, *([Byte] * n), result=U)
        test.bind("Get" + suffix, U, Ptr, Ptr, *([Ptr] * n), result=None)

        def get(fn):
            out = Color(41, 42, 43, 44)
            fn(pixel, details, palette, *(c.byref(out, i) if write & (1 << i) else None for i in range(n)))
            return bytes(out)

        def put(fn):
            return fn(details, palette, *rgba[:n])

        # These records are read-only. Both libraries see exactly the same input.
        for fmt, name in [(None, "null"), *formats.items()]:
            details = test.libs[0].SDL_GetPixelFormatDetails(fmt) if fmt is not None else None
            indexed = name.startswith("INDEX")
            for size in ([0, 1, 2, 16, 256, 257] if indexed else [0]):
                data = (Color * size).from_buffer_copy(rng.randbytes(size * 4))
                if size >= 2:
                    data[0] = Color(90, 10, 30, 128)
                    data[1] = Color(90, 10, 32, 128)
                palette = c.pointer(Palette(size, data, 1, 1)) if size else None
                for j in range(max(256, cases // len(formats))):
                    if j < 256:
                        # Exhaust each 8-bit input channel, including the 10-bit lookup.
                        rgba = j, 255 - j, j ^ 85, (j * 3) & 255
                    else:
                        rgba = tuple(rng.randbytes(4))
                    if indexed and j < 3:
                        rgba = (90, 10, j + 30, 128)
                    test.check("Map" + suffix, put, (name, size, rgba))
                    if j < 16:
                        pixel = [0, 1, size, max(0, size - 1), 0xffffffff][j % 5]
                        write = j
                    elif indexed:
                        pixel, write = j & 255, 15
                    else:
                        pixel, write = (rng.getrandbits(32) if j % 2 else put(getattr(test.libs[0], "SDL_Map" + suffix))), 15
                    test.check("Get" + suffix, get, (name, size, pixel, write))
    print(f"{test.count - start:,} color operations matched, including indexed, 10-bit and absent channels")


def compare_internal(reference, port, formats, cases):
    if reference.samefile(port):
        raise ValueError("choose two different static libraries")
    with tempfile.TemporaryDirectory() as folder:
        def capture(library):
            exe = Path(folder) / "colors"
            subprocess.run([*shlex.split(os.getenv("CC", "cc")), "-std=c99", "-O2", "-Wall",
                            "-Wextra", "-Werror", "-I", ROOT / "upstream/include", ROOT / "tests/colors.c",
                            library, "-lm", "-ldl", "-pthread", "-o", exe], check=True)
            env = dict(os.environ)
            env.pop("SDL_DYNAMIC_API", None)
            return subprocess.check_output([exe, str(cases), *map(str, formats)], env=env).splitlines()

        lefthand = capture(reference)
        righthand = capture(port)
        for row, (left, right) in enumerate(zip(lefthand, righthand, strict=True)):
            if left != right:
                raise AssertionError(f"internal color case {row}\nreference {left!r}\nport      {right!r}")
        matrices = 32 * 32 + 32 * 16 * 7 * 6
        assert len(lefthand) == matrices + cases + len(formats) + 1
        print(f"{matrices:,} color matrices matched, including null results and signed zero")
        print(f"{cases:,} internal transfer, primaries and palette cases matched byte for byte")


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("reference", type=Path, help="directory with libSDL3.so and libSDL3.a")
    cli.add_argument("port", type=Path)
    cli.add_argument("--cases", type=int, default=10000)
    args = cli.parse_args()
    if args.cases < 1:
        cli.error("choose a positive case count")
    header = (ROOT / "upstream/include/SDL3/SDL_pixels.h").read_text()
    formats = {0: "UNKNOWN"}
    formats.update({int(code, 16): name for name, code in
                    re.findall(r"SDL_PIXELFORMAT_(\w+)\s+=\s+(0x[\da-fA-F]+)u", header)})
    assert len(formats) >= 60
    test = Compare(args.reference / "libSDL3.so", args.port / "libSDL3.so")
    compare_formats(test, formats, args.cases)
    compare_colors(test, formats, args.cases)
    compare_internal(args.reference / "libSDL3.a", args.port / "libSDL3.a", formats, args.cases)


if __name__ == "__main__":
    main()
