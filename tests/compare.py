"""Compare the official SDL3 functions in a reference and a RustV-SDL build."""
import argparse
import ctypes as c
import os
from pathlib import Path
import random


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


if __name__ == "__main__":
    main()
