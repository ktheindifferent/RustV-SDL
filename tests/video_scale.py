"""Check full-frame and cropped video scaling, including 10-bit P010."""
import argparse
from pathlib import Path
import random

from stretch import attach, copy, Compare, Rect, I, P, U, equal
from video import Frame, SRGB, HDR, SPACES, RGB, RGB10, VIDEO, decode, pack, convert


def surface(f):
    return f.w, f.h, f.fmt, f.pitch


def rgb(ref, data, frame):
    target = Frame(RGB, frame.w, frame.h, 0)
    deep = frame.name == "P010"
    fmt = Frame(RGB10, frame.w, frame.h, 0) if deep else target
    # The original decoder can wrap on extreme samples. Compute a
    # saturated reference pixel, then let SDL handle HDR to sRGB.
    colors = decode(frame, 4 if deep else 1, data[32:-32])
    pixels = pack(colors, fmt, bytes(fmt.size))
    if deep:
        _, pixels = convert(ref, fmt, target, pixels, bytes(target.size), HDR, SRGB)
    return bytes(32) + pixels + bytes(32), target


def render(ref, data, frame, to, initial):
    pixels = data[32:-32]
    if to.name == "P010":
        fmt = Frame(RGB10, to.w, to.h, 0)
        _, pixels = convert(ref, frame, fmt, pixels, bytes(fmt.size), SRGB, HDR)
        _, result = convert(ref, fmt, to, pixels, initial[32:-32], HDR, SPACES[4])
    else:
        _, result = convert(ref, frame, to, pixels, initial[32:-32], SRGB, SPACES[1])
    return initial[:32] + result + initial[-32:]


def run(test):
    ref, port = test.libs
    attach(test)
    test.bind("ConvertPixelsAndColorspace", I, I, U, U, U, P, I, U, U, U, P, I)
    rng = random.Random(0x5c41e)
    full = part = controls = 0
    for name in VIDEO:
        deep = name == "P010"
        for n in range(144):
            sw, sh, w, h = (rng.randint(4, 24) for _ in range(4))
            src = Frame(name, sw, sh, n % 5)
            dst = Frame(name, w, h, (n // 2) % 5)
            before = rng.randbytes(src.size + 64)
            original = rng.randbytes(dst.size + 64)
            mode = n % 3
            crop = Rect(1, 0, sw - 1, sh - 1) if n % 2 else None
            area = None
            if n % 4:
                x, y = rng.randrange(w), rng.randrange(h)
                area = Rect(x, y, rng.randint(1, w-x), rng.randint(1, h-y))
            elif n % 8 == 0 and not deep:
                # Keep the sample values within the scalar reference table.
                before = bytes(96 + (a & 63) for a in before)
            source, first = rgb(ref, before, src)
            target, last = rgb(ref, original, dst)
            ok, msg, frame = copy(ref, source, target, surface(first), surface(last), crop, area, mode)
            assert ok, msg
            rendered = render(ref, frame, last, dst, original)
            args = before, original, surface(src), surface(dst), crop, area, mode
            got = copy(port, *args)
            info = (src, dst, mode, tuple(area) if area else None)
            if area is None:
                if n % 8 == 0 and not deep:
                    equal("full video control", copy(ref, *args), got, info)
                    controls += 1
                equal("full video", (1, b"", rendered), got, info)
                full += 1
            else:
                # Overwrite only sample positions shared by the area.
                want = bytearray(original)
                for row in range(y, y + area[3]):
                    for col in range(x, x + area[2]):
                        for offset in dst.positions(col, row):
                            a = 32 + offset
                            end = a + (2 if deep else 1)
                            want[a:end] = rendered[a:end]
                equal("video crop", (1, b"", bytes(want)), got, info)
                part += 1
    print(f"Verified {full} full and {part} partial frames in {len(VIDEO)} formats, {controls} SDL controls")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("port", type=Path)
    args = parser.parse_args()
    run(Compare(args.reference, args.port))
