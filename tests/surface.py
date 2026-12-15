"""Check filled, flipped and premultiplied surfaces including every padding byte."""
import argparse
import ctypes as c
import itertools
from pathlib import Path
import random
import struct
import subprocess
import tempfile

from compare import Compare
from slice_probe import build_slice_probe

Rect = c.c_int * 4
P = c.c_void_p
I = c.c_int
U = c.c_uint32


def equal(label, left, right, context):
    if left == right:
        return
    if isinstance(left[-1], bytes) and left[-1] != right[-1]:
        index = next(i for i, (a, b) in enumerate(zip(left[-1], right[-1])) if a != b)
        span = slice(max(0, index - 4), index + 12)
        raise AssertionError(f"{label} {context!r} at byte {index}\n"
                             f"reference {left[-1][span].hex()}\nport      {right[-1][span].hex()}")
    raise AssertionError(f"{label} {context!r}\nreference {left[:-1]}\nport      {right[:-1]}")


def surfaces(test, cases):
    test.bind("CreateSurfaceFrom", I, I, U, P, I, result=P)
    test.bind("DestroySurface", P, result=None)
    test.bind("SetSurfaceClipRect", P, P)
    test.bind("FillSurfaceRects", P, P, I, U)
    test.bind("FillSurfaceRect", P, P, U)
    test.bind("FlipSurface", P, I)
    rng = random.Random(0x53444c)
    # Indexed 1, 2, 4 and 8, RGB332, 565, 24-bit, XRGB8888, ARGB8888,
    # RGBA8888, 10-bit, 16-bit arrays, half float and full float.
    formats = [0x11200100, 0x1c200200, 0x12200400, 0x13000801,
               0x14110801, 0x15151002, 0x17101803, 0x17401803,
               0x16161804, 0x16362004, 0x16462004, 0x16372004,
               0x18103006, 0x18204008, 0x1a204008, 0x1b208010]

    def create(lib):
        data = c.create_string_buffer(seed)
        surface = lib.SDL_CreateSurfaceFrom(w, h, fmt, c.byref(data, first), pitch)
        if not surface:
            raise AssertionError((hex(fmt), w, h, pitch, lib.SDL_GetError()))
        return lib, data, surface

    def step(item, action, args):
        lib, data, surface = item
        lib.SDL_ClearError()
        result = getattr(lib, "SDL_" + action)(surface, *args)
        return result, lib.SDL_GetError(), data.raw

    def box():
        return Rect(rng.randint(-w, w), rng.randint(-h, h), rng.randint(-2, w * 2), rng.randint(-2, h * 2))

    operations = 0
    for index in range(cases):
        fmt = formats[index % len(formats)]
        w = rng.choice([1, 2, 3, 15, 16, 32, 65, rng.randint(1, 129)])
        h = rng.randint(1, 22)
        bits, size = (fmt >> 8) & 255, fmt & 255
        pitch = size * w if size else (w * bits + 7) // 8
        pitch += rng.randrange(5) * max(1, size)
        first = 16 + rng.randrange(4) * 4
        seed = rng.randbytes(first + pitch * h + 20)
        left, right = map(create, test.libs)
        context = index, hex(fmt), w, h, pitch
        boxes = (Rect * 6)(*(box() for _ in range(6)))
        if index % 7 == 0:
            boxes[2] = Rect(2147483647, 0, 1, 1)
        if index % 3 == 0:
            boxes[4] = Rect(0, 1, w, 5)
        color = rng.getrandbits(min(32, size * 8 or bits))
        actions = [("FillSurfaceRect", (None, color)),
                   ("SetSurfaceClipRect", (box() if index % 4 else None,)),
                   ("FillSurfaceRects", (boxes, rng.choice([-1, 0, 1, 4, 6]), color >> 1)),
                   ("FillSurfaceRect", (box(), color >> 2)),
                   ("FlipSurface", (rng.randrange(5),)),
                   ("FlipSurface", (1,)), ("FlipSurface", (2,)), ("FlipSurface", (3,))]
        try:
            for action, args in actions:
                equal(action, step(left, action, args), step(right, action, args), context)
                operations += 1
        finally:
            for lib, data, ptr in (left, right):
                lib.SDL_DestroySurface(ptr)
    print(f"{operations:,} fill, clip and flip calls matched with guard bytes and padding")


def premultiply(test, cases):
    test.bind("PremultiplyAlpha", I, I, U, P, I, U, P, I, c.c_bool)
    rng = random.Random(0x8888)
    formats = [0x16362004, 0x16762004, 0x16462004, 0x16862004, 0x1b308010, 0x1b608010]
    pairs = list(itertools.product(formats, repeat=2))

    def make_data(fmt, pitch):
        count = (16 + pitch * h + 16) // 4
        if fmt in formats[-2:]:
            return struct.pack(f"={count}f", *(rng.random() * 1.5 for _ in range(count)))
        return rng.randbytes(count * 4)

    def run(lib):
        source = c.create_string_buffer(source_seed)
        target = source if shared else c.create_string_buffer(target_seed)
        lib.SDL_ClearError()
        ok = lib.SDL_PremultiplyAlpha(w, h, src, c.byref(source, 16 + (h-1)*sp if up else 16), -sp if up else sp,
                                      dst, c.byref(target, 16 + (h-1)*dp if down else 16), -dp if down else dp,
                                      linear)
        if not ok:
            raise AssertionError((context, lib.SDL_GetError()))
        if not shared:
            assert source.raw[:-1] == source_seed
        return ok, lib.SDL_GetError(), target.raw

    for index in range(cases):
        src, dst = pairs[(index // 2) % len(pairs)]
        if index % 2:
            src = dst = rng.choice(formats)
        linear = bool(rng.randrange(2))
        shared = src == dst and bool(rng.randrange(2))
        direct = src == dst and (src in formats[-2:]) == linear
        up = direct and bool(rng.randrange(2))
        down = up if shared else direct and bool(rng.randrange(2))
        w, h = rng.randint(1, 37), rng.randint(1, 9)
        sp = (src & 255) * w + rng.randrange(4) * 4
        dp = sp if shared else (dst & 255) * w + rng.randrange(4) * 4
        source_seed = make_data(src, sp)
        target_seed = make_data(dst, dp)
        context = index, hex(src), hex(dst), linear, shared, up, down, w, h
        equal("PremultiplyAlpha", *map(run, test.libs), context)
    print(f"{cases:,} alpha conversions matched including float, in-place, linear light and reversed rows")


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("reference", type=Path)
    cli.add_argument("port", type=Path)
    cli.add_argument("--cases", type=int, default=2000)
    cli.add_argument("--compiler", type=Path, help="also check 32-bit and 64-bit RGB pitches")
    args = cli.parse_args()
    if args.cases < 1:
        cli.error("choose a positive case count")
    test = Compare(args.reference, args.port)
    if args.compiler:
        with tempfile.TemporaryDirectory() as folder:
            binary = Path(folder) / "surface_layout"
            build_slice_probe(args.compiler, "surface_layout", binary)
            subprocess.run([binary], check=True)
    surfaces(test, args.cases)
    premultiply(test, args.cases)


if __name__ == "__main__":
    main()
