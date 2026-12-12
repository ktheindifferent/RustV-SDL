"""Compare the official SDL3 functions in a reference and a RustV-SDL build."""
import argparse
import ctypes as c
import itertools
import os
from pathlib import Path
import random
import struct


class Compare:
    def __init__(self, reference, port):
        if reference.samefile(port):
            raise ValueError("supply two different shared libraries")
        os.environ.pop("SDL_DYNAMIC_API", None)
        self.libs = [c.CDLL(str(path.resolve()), mode=c.RTLD_LOCAL) for path in (reference, port)]
        if self.libs[0]._handle == self.libs[1]._handle:
            raise ValueError("reference and port must be independently loaded")
        self.count = 0
        for lib in self.libs:
            lib.SDL_GetError.restype = c.c_char_p
            lib.SDL_ClearError.restype = c.c_ubyte
            assert lib.SDL_GetVersion() == 3004014

    def bind(self, name, *args, result=c.c_ubyte):
        for lib in self.libs:
            method = getattr(lib, "SDL_" + name)
            method.argtypes = args
            method.restype = result

    def check(self, name, call, context):
        def read(lib):
            lib.SDL_ClearError()
            result = call(getattr(lib, "SDL_" + name))
            return result, lib.SDL_GetError()

        left, right = map(read, self.libs)
        if left != right:
            raise AssertionError(f"{name} for {context!r}\nreference {left}\nport {right}")
        self.count += 1


def rectangles(test, count, real):
    rng = random.Random(0x3414)
    suffix = "Float" if real else ""
    coord = c.c_float if real else c.c_int
    ptr = c.POINTER(coord)
    rect = coord * 4
    has = "HasRectIntersection" + suffix
    overlap = "GetRectIntersection" + suffix
    union = "GetRectUnion" + suffix
    points = "GetRectEnclosingPoints" + suffix
    clip = "GetRectAndLineIntersection" + suffix
    test.bind(has, ptr, ptr)
    for op in (overlap, union):
        test.bind(op, ptr, ptr, ptr)
    test.bind(clip, ptr, ptr, ptr, ptr, ptr)
    test.bind(points, ptr, c.c_int, ptr, ptr)

    def pair(method):
        out = rect(12, 34, 56, 78)
        return method(a, b, out), bytes(out)

    def line(method):
        line_args = [coord(value) if value is not None else None for value in xy]
        return method(a, *line_args), [bytes(p) if p is not None else None for p in line_args]

    def enclose(method):
        out = rect(12, 34, 56, 78) if measure else None
        return method(cloud, size, mask, out), bytes(out) if out is not None else None

    def sample():
        if real:
            return rng.uniform(-320.0, 320.0)
        return rng.randint(-320, 320)

    def extent():
        if rng.randrange(20) == 0:
            return rng.choice([0, -1, 1, -5, 25])
        return abs(sample())

    for i in range(count):
        a = rect(sample(), sample(), extent(), extent())
        b = rect(sample(), sample(), extent(), extent())
        if i % 7 == 0:
            b[0] = a[0] + a[2]
        if i % 11 == 0:
            b[1] = a[1] + a[3]
        if i % 13 == 0:
            b = rect(*a)
        if i % 41 == 0:
            a[0] = rng.choice([-1073741824, 1073741823, 1073741824, 2147483647])
        context = (i, tuple(a), tuple(b))
        test.check(has, lambda method: method(a, b), context)
        test.check(overlap, pair, context)
        test.check(union, pair, context)
        xy = [sample() for _ in range(4)]
        if i % 5 == 0:
            xy[0] = xy[2]
        if i % 9 == 0:
            xy[1] = xy[3]
        test.check(clip, line, (context, xy))
        size = 1 + rng.randrange(16)
        cloud = (coord * (2 * size))(*(sample() for _ in range(2 * size)))
        # Avoid overflowing the reference C library's int addition in clip.x + clip.w.
        mask = b if i % 3 else None
        measure = i % 4 != 0
        test.check(points, enclose, (context, tuple(cloud)))

    # Check null pointer errors in order, including untouched output cells.
    original = rect(2, 3, 4, 5)
    for a, b in [(None, original), (original, None), (None, None)]:
        test.check(has, lambda method: method(a, b), "null input")
        test.check(overlap, pair, "null input")
        test.check(union, pair, "null input")
    for op in (overlap, union):
        test.check(op, lambda method: method(original, original, None), "null result")
    for empty in range(5):
        a = original if empty < 4 else None
        xy = [None if i == empty else i for i in range(4)]
        test.check(clip, line, ("null line pointer", empty))
    for cloud, size in [(original, -1), (original, 0), (None, 0), (None, 1)]:
        mask, measure = None, True
        test.check(points, enclose, ("bad point array", size))


def audio(test, count):
    rng = random.Random(0x128)
    test.bind("MixAudio", c.c_void_p, c.c_void_p, c.c_int, c.c_uint32, c.c_float)
    fence = bytes.fromhex("fecafededaedbeef")

    def case(fmt, volume, source, initial, alias=False):
        def mix(method):
            out = c.create_string_buffer(fence + initial + fence)
            inp = out if alias else c.create_string_buffer(fence + source + fence)
            ok = method(c.byref(out, len(fence)), c.byref(inp, len(fence)),
                        fmt, len(source), volume)
            assert out.raw.startswith(fence) and out.raw.endswith(fence + b"\0")
            if not alias:
                assert inp.raw == fence + source + fence + b"\0"
            return ok, out.raw

        assert len(source) == len(initial)
        test.check("MixAudio", mix, (hex(fmt), volume, alias, source[:32], initial[:32]))

    # Exercise every source and destination sample combination in a single call.
    for fmt in (0x0008, 0x8008):
        for gain in range(129):
            case(fmt, gain / 128.0, bytes(range(256)) * 256,
                 b"".join(bytes([i]) * 256 for i in range(256)))

    volumes = (0, 0.002, 1/256, 3/256, 0.25, 0.5, 0.75, 255/256, 1)
    for fmt in (0x0008, 0x8008, 0x8010, 0x9010, 0x8020, 0x9020, 0x8120, 0x9120, 0, 0xffff):
        for volume in volumes:
            case(fmt, volume, b"", b"")
            case(fmt, volume, b"\0\x80\xff\x7f" * 5, b"\xff\x7f\0\x80" * 5)
        for i in range(count // 10 + 1):
            size = rng.randrange(259)

            def samples():
                if fmt not in (0x8120, 0x9120):
                    return rng.randbytes(size)
                n = size // 4
                values = [rng.uniform(-2.0, 2.0) for _ in range(n)]
                if n > 0:
                    values[0] = rng.choice([-1.0, -0.0, 0.0, 1.0])
                endian = ">" if fmt == 0x9120 else "<"
                return struct.pack(f"{endian}{n}f", *values) + rng.randbytes(size % 4)

            volume = rng.choice(volumes) if i % 2 else rng.random()
            case(fmt, volume, samples(), samples(), alias=(i % 7 == 0))


def blends(test):
    name = "ComposeCustomBlendMode"
    test.bind(name, *([c.c_int] * 6), result=c.c_uint32)
    factors = range(1, 11)
    operations = range(1, 6)
    half = list(itertools.product(factors, factors, operations))
    for color, alpha in itertools.product(half, repeat=2):
        values = color + alpha
        test.check(name, lambda method: method(*values), values)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("port", type=Path)
    parser.add_argument("--cases", type=int, default=10000)
    args = parser.parse_args()
    if args.cases < 1:
        raise ValueError("cases must be positive")
    test = Compare(args.reference, args.port)
    for real in (False, True):
        rectangles(test, args.cases, real)
    print(f"{test.count:,} SDL rectangle calls matched, including output bytes and errors")
    before = test.count
    audio(test, args.cases)
    print(f"{test.count - before:,} SDL audio mixes matched, including every 8-bit pair at all 129 gains")
    before = test.count
    blends(test)
    print(f"{test.count - before:,} SDL blend combinations matched")


if __name__ == "__main__":
    main()
