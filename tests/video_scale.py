"""Compare video surface resizing and check the exact area of chroma updates."""
import argparse
import ctypes as c
from pathlib import Path
import random

from stretch import attach, copy, Compare, Rect, I, P, U, equal

RGB = 0x16161804
FORMATS = ("YV12", "IYUV", "YUY2", "UYVY", "YVYU", "NV12", "NV21")
PACKED = ("YUY2", "UYVY", "YVYU")


def layout(name, w, h, padding):
    pitch = 4 * ((w + 1) // 2) if name in PACKED else w
    return w, h, int.from_bytes(name.encode("ascii"), "little"), pitch + padding


def length(surface):
    w, h, fmt, pitch = surface
    name = fmt.to_bytes(4, "little").decode("ascii")
    return pitch * h + (0 if name in PACKED else 2 * ((pitch + 1) // 2) * ((h + 1) // 2))


def convert(lib, source, src, fmt, pitch, size):
    w, h, original, stride = src
    data = c.create_string_buffer(source)
    target = c.create_string_buffer(b"!" * (64 + size))
    assert lib.SDL_ConvertPixels(w, h, original, c.byref(data, 32), stride, fmt,
                                 c.byref(target, 32), pitch), lib.SDL_GetError()
    assert target.raw[:32] == target.raw[-33:-1] == b"!" * 32
    return target.raw[:-1]


def rgba(lib, data, surface):
    w, h, _, _ = surface
    return convert(lib, data, surface, RGB, 4 * w, w * h * 4), (w, h, RGB, 4 * w)


def samples(name, surface, x, y):
    # Offsets for one luma value and the two chroma values shared with
    # the surrounding 2x1 or 2x2 pixels. Pitches can differ between frames.
    _, height, _, pitch = surface
    if name in PACKED:
        group = 32 + y * pitch + 4 * (x // 2)
        off = int(name == "UYVY")
        return group + 2 * (x % 2) + off, group + 1 - off, group + 3 - off
    luma = 32 + y * pitch + x
    half = (pitch + 1) // 2
    first = 32 + pitch * height
    at = (y // 2) * half + x // 2
    if name.startswith("NV"):
        return luma, first + 2 * at, first + 2 * at + 1
    return luma, first + at, first + at + half * ((height + 1) // 2)


def run(test):
    ref, port = test.libs
    attach(test)
    test.bind("ConvertPixels", I, I, U, P, I, U, P, I)
    rng = random.Random(0x5c41e)
    full = part = 0
    for name in FORMATS:
        for n in range(144):
            sw, sh, w, h = (rng.randint(4, 24) for _ in range(4))
            s = layout(name, sw, sh, n % 5)
            d = layout(name, w, h, (n // 2) % 5)
            before = rng.randbytes(length(s) + 64)
            original = rng.randbytes(length(d) + 64)
            mode = n % 3
            crop = Rect(1, 0, sw - 1, sh - 1) if n % 2 else None
            if n % 4 == 0:
                args = (before, original, s, d, crop, None, mode)
                expected = copy(ref, *args)
                got = copy(port, *args)
                assert expected[0], (name, s, d, expected[1])
                equal("full video", expected, got, (name, n, s, d))
                full += 1
            else:
                x, y = rng.randrange(w), rng.randrange(h)
                area = Rect(x, y, rng.randint(1, w-x), rng.randint(1, h-y))
                # Use stock SDL on full RGB frames, then select individual
                # samples. Never pass a cropped YUV destination to stock SDL.
                input_rgb, source = rgba(ref, before, s)
                output_rgb, target = rgba(ref, original, d)
                ok, msg, frame = copy(ref, input_rgb, output_rgb, source, target, crop, area, mode)
                assert ok, msg
                tight = layout(name, w, h, 0)
                rendered = convert(ref, frame, target, d[2], tight[-1], length(tight))
                want = bytearray(original)
                for row in range(y, y + area[3]):
                    for col in range(x, x + area[2]):
                        a = samples(name, tight, col, row)
                        b = samples(name, d, col, row)
                        for i, j in zip(a, b):
                            want[j] = rendered[i]
                got = copy(port, before, original, s, d, crop, area, mode)
                equal("video crop", (1, b"", bytes(want)), got, (name, n, s, d, tuple(area)))
                part += 1
    print(f"Verified {full} full and {part} partial frames in {len(FORMATS)} video formats")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("port", type=Path)
    args = parser.parse_args()
    run(Compare(args.reference, args.port))
