"""Check nearest scaling of whole pixels, including sub-byte crops and float data."""
import argparse
import ctypes as c
from pathlib import Path
import random
import re
import subprocess
import tempfile

from compare import Compare
from surface import Rect, P, I, U, equal
from software_records import cc

ROOT = Path(__file__).resolve().parents[1]
header = (ROOT / "upstream/include/SDL3/SDL_pixels.h").read_text()
formats = {int(value, 16): name for name, value in
           re.findall(r"SDL_PIXELFORMAT_(\w+) = (0x1[0-9a-fA-F]{7})u,", header)}
assert len(formats) == 54, len(formats)


def attach(test):
    test.bind("CreateSurfaceFrom", I, I, U, P, I, result=P)
    test.bind("DestroySurface", P, result=None)
    test.bind("StretchSurface", P, P, P, P, I)


def copy(lib, source, target, small, large, crop, area, mode):
    src = c.create_string_buffer(source)
    dst = c.create_string_buffer(target)
    w, h, fmt, pitch = small
    s = lib.SDL_CreateSurfaceFrom(w, h, fmt, c.byref(src, 32), pitch)
    w, h, fmt, pitch = large
    d = lib.SDL_CreateSurfaceFrom(w, h, fmt, c.byref(dst, 32), pitch)
    try:
        assert s and d, (small, large, lib.SDL_GetError())
        lib.SDL_ClearError()
        ok = lib.SDL_StretchSurface(s, crop, d, area, mode)
        assert src.raw[:-1] == source
        return ok, lib.SDL_GetError(), dst.raw[:-1]
    finally:
        lib.SDL_DestroySurface(s)
        lib.SDL_DestroySurface(d)


def pixel(fmt, x):
    bits = (fmt >> 8) & 255
    start = x * bits
    shift = start % 8 if ((fmt >> 20) & 15) == 1 else 8 - bits - start % 8
    return start // 8, shift


def expected(source, target, small, large, crop, area):
    # Each output pixel uses the center of its 16.16 sampling interval.
    _, _, fmt, sp = small
    dp = large[-1]
    size = fmt & 255
    out = bytearray(target)
    sx, sy, sw, sh = crop
    tx, ty, tw, th = area
    dx, dy = 65536 * sw // tw, 65536 * sh // th
    for y in range(th):
        src = 32 + (sy + ((2*y + 1) * dy // 131072)) * sp
        dst = 32 + (ty + y) * dp
        for x in range(tw):
            col = sx + (2*x + 1) * dx // 131072
            if size:
                a, b = src + col * size, dst + (tx + x) * size
                out[b:b + size] = source[a:a + size]
            else:
                a, read = pixel(fmt, col)
                b, write = pixel(fmt, tx + x)
                mask = (1 << ((fmt >> 8) & 255)) - 1
                value = (source[src + a] >> read) & mask
                out[dst + b] = (out[dst + b] & ~(mask << write)) | (value << write)
    return bytes(out)


def nearest(test):
    rng = random.Random(341426)
    reference, port = test.libs
    controls = corrected = tight = total = 0
    for fmt, name in formats.items():
        size = fmt & 255
        group = 1 if size else 8 // ((fmt >> 8) & 255)
        for a in range(group):
            for b in range(group):
                for n in range(24):
                    sw, sh = rng.randint(1, 21), rng.randint(1, 16)
                    dw, dh = rng.randint(1, 26), rng.randint(1, 16)
                    if n % 4 == 0:
                        dw, dh = sw * 2, sh * 2
                    if n % 4 == 1:
                        dw = sw
                    crop = Rect(a, 1, sw, sh)
                    area = Rect(b, 1, dw, dh)
                    w, h, u, v = sw + a + 1, sh + 2, dw + b + 1, dh + 2
                    # Keep at least a byte per pixel on the SDL reference.
                    # Its generic fallback treats a packed row as byte indices.
                    compact = not size and n >= 12
                    sp = (w + group - 1) // group if compact else w * (size or 1) + 7
                    dp = (u + group - 1) // group if compact else u * (size or 1) + 5
                    small, large = (w, h, fmt, sp), (u, v, fmt, dp)
                    src, dst = rng.randbytes(sp*h + 64), rng.randbytes(dp*v + 64)
                    params = (src, dst, small, large, crop, area)
                    want = (1, b"", expected(*params))
                    mode = 2 * (n % 2)
                    context = (name, list(crop), list(area), sp, dp, mode)
                    if not compact:
                        original = copy(reference, *params, mode)
                        if 1 <= size <= 4:
                            equal("control", want, original, context)
                            controls += 1
                        elif original != want:
                            corrected += 1
                    else:
                        tight += 1
                    result = copy(port, *params, mode)
                    equal("scale", want, result, context)
                    total += 1
    assert corrected and tight and controls
    print(f"{total:,} nearest and pixel-art crops in {len(formats)} formats, {controls:,} SDL controls, "
          f"{corrected:,} corrected copies and {tight:,} compact crops")


def overlapping(test):
    rng = random.Random(341412)
    lib = test.libs[1]
    count = 0
    for fmt, name in formats.items():
        size = fmt & 255
        row = 27 * size if size else (27 * ((fmt >> 8) & 255) + 7) // 8
        pitch = row + 5
        surface = 27, 16, fmt, pitch
        modes = [0, 2]
        if size == 4 and fmt != 0x16372004:
            modes.append(1)
        for mode in modes:
            for offset in (0, 2):
                for crop, area in [(Rect(0, 0, 17, 9), Rect(1, 2, 25, 14)),
                                   (Rect(1, 2, 25, 14), Rect(0, 0, 17, 9)),
                                   (Rect(0, 0, 25, 16), Rect(2, 0, 25, 16)),
                                   (Rect(3, 1, 24, 15), Rect(3, 1, 24, 15))]:
                    data = rng.randbytes(pitch * 16 + 64 + offset)
                    shifted = data[offset:]
                    # Two independent surfaces form the expected snapshot.
                    want = copy(lib, data, shifted, surface, surface, crop, area, mode)
                    assert want[0], want[1]
                    buffer = c.create_string_buffer(data)
                    s = lib.SDL_CreateSurfaceFrom(27, 16, fmt, c.byref(buffer, 32), pitch)
                    d = s if not offset else lib.SDL_CreateSurfaceFrom(27, 16, fmt, c.byref(buffer, 32 + offset), pitch)
                    try:
                        assert s and d, lib.SDL_GetError()
                        lib.SDL_ClearError()
                        ok = lib.SDL_StretchSurface(s, crop, d, area, mode)
                        got = ok, lib.SDL_GetError(), buffer.raw[offset:-1]
                        equal("overlap", want, got, (name, mode, offset, tuple(crop), tuple(area)))
                        assert buffer.raw[:offset] == data[:offset]
                    finally:
                        lib.SDL_DestroySurface(s)
                        if offset:
                            lib.SDL_DestroySurface(d)
                    count += 1
    print(f"{count:,} overlapping crops matched independent buffers")


def invalid(test):
    data = bytes(range(256)) * 3
    fmt = 0x16362004
    unit = 8, 8, fmt, 32
    checks = [
        (None, None, -1), (None, None, 33),
        (Rect(-1, 0, 2, 2), None, 0), (None, Rect(5, 6, 3, 3), 1),
        (Rect(6, 0, 3, 4), None, 0), (None, Rect(0, -3, 1, 3), 2),
        (None, Rect(3, 2, 0, 2), 1),
    ]
    for src, dst, mode in checks:
        left, right = (copy(lib, data, data, unit, unit, src, dst, mode) for lib in test.libs)
        equal("invalid input", left, right, (src, dst, mode))
        assert right[-1] == data
    # Check the additions at signed limits only on the widened port.
    for large in (Rect(1, 0, 2147483647, 1), Rect(0, 2147483647, 2, 7)):
        for place in ((large, None), (None, large)):
            ok, error, output = copy(test.libs[1], data, data, unit, unit, *place, 0)
            assert not ok and b"rectangle" in error and output == data
    for fmt in (0x16372004, 0x15151002):
        place = 8, 8, fmt, 32
        left, right = (copy(lib, data, data, place, place, None, None, 1) for lib in test.libs)
        equal("unsupported filter", left, right, fmt)
        assert right == (0, b"Wrong format", data)
    print("Verified empty areas, unsupported filters, invalid coordinates and signed limits")


def mixed(test):
    rng = random.Random(341427)
    chosen = (0x14110801, 0x15151002, 0x17101803, 0x17401803, 0x16161804,
              0x16362004, 0x16462004, 0x16862004, 0x16762004)
    count = fixed = 0
    for sf in chosen:
        for df in chosen:
            if sf == df:
                continue
            for mode in (0, 1, 2):
                for step in range(12):
                    sp = 17 * (sf & 255) + 5
                    dp = 29 * (df & 255) + 7
                    small = (17, 13, sf, sp)
                    large = (29, 21, df, dp)
                    src, dst = rng.randbytes(sp*13 + 64), rng.randbytes(dp*21 + 64)
                    crop = Rect(step, 1, 17 - step, 11) if step & 1 else None
                    area = Rect(3, step, 26, 18 - step) if step & 2 else None
                    args = (src, dst, small, large, crop, area, mode)
                    before, after = (copy(lib, *args) for lib in test.libs)
                    # Some optimized SDL converters divide the row skip by
                    # the pixel size. An odd skip loses bytes. Compare every
                    # draw with stock SDL given the same pixels on 4-byte
                    # boundaries as well as directly on the padded surface.
                    row = 17 * (sf & 255)
                    stride = (row + 3) & ~3
                    aligned = src[:32] + b"".join(
                        src[32 + y * sp:32 + y * sp + row].ljust(stride, b"\0") for y in range(13)
                    ) + src[-32:]
                    control = copy(test.libs[0], aligned, dst, (17, 13, sf, stride), large, crop, area, mode)
                    equal("mixed formats", control, after, (formats[sf], formats[df], mode, step))
                    if before != control:
                        assert sp % (sf & 255), (sf, df, mode)
                        fixed += 1
                    count += 1
    print(f"{count:,} mixed-format stretches matched aligned SDL rows, {fixed:,} odd-pitch corrections")


def bounds(port):
    kernels = port.resolve().parent / "rustv"
    with tempfile.TemporaryDirectory() as tmp:
        probe = Path(tmp) / "bounds"
        subprocess.run([*cc, "-I", kernels, ROOT / "tests/stretch_bounds.c",
                        kernels / "rustv_sdl.o", "-lm", "-ldl", "-pthread", "-o", probe], check=True)
        subprocess.run([probe], check=True, timeout=30)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("reference", type=Path)
    cli.add_argument("port", type=Path)
    args = cli.parse_args()
    test = Compare(args.reference, args.port)
    attach(test)
    nearest(test)
    overlapping(test)
    invalid(test)
    mixed(test)
    bounds(args.port)


if __name__ == "__main__":
    main()
