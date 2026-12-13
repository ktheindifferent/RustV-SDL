"""Check public SDL video conversions against independent component addressing."""
import argparse
import ctypes as c
from dataclasses import dataclass
from functools import cached_property
from itertools import product
from pathlib import Path
import random
import sys

from stretch import Compare, I, P, U, equal

RGB = 0x16161804
FORMATS = ("YV12", "IYUV", "YUY2", "UYVY", "YVYU", "NV12", "NV21")
PACKED = ("YUY2", "UYVY", "YVYU")

VIDEO = FORMATS + ("P010",)
SPACES = (0x221018c6, 0x211018c6, 0x22100421, 0x21100421, 0x22102609)
SRGB = 0x120005a0
HDR = 0x12002600
RGB10 = 0x16572004
PAD = 32
ORDER = sys.byteorder


@dataclass(frozen=True)
class Frame:
    name: str | int
    w: int
    h: int
    pad: int

    @cached_property
    def fmt(self):
        return self.name if isinstance(self.name, int) else int.from_bytes(self.name.encode(), "little")

    @cached_property
    def pitch(self):
        if isinstance(self.name, int):
            return self.w * (self.name & 255) + self.pad
        if self.name in PACKED:
            return 4 * ((self.w + 1) // 2) + self.pad
        return (2 if self.name == "P010" else 1) * (self.w + self.pad)

    @cached_property
    def uv(self):
        if self.name == "P010":
            return max(4 * ((self.w + 1) // 2), self.pitch)
        return 2 * ((self.pitch + 1) // 2)

    @cached_property
    def size(self):
        size = self.pitch * self.h
        if self.name in VIDEO and self.name not in PACKED:
            size += self.uv * ((self.h + 1) // 2)
        return size

    def positions(self, x, y):
        """Offsets of the three components belonging to a single pixel."""
        if self.name in PACKED:
            pattern = self.name.replace("2", "V")
            group = y * self.pitch + x // 2 * 4
            return (group + pattern.index("Y") + 2 * (x % 2),
                    group + pattern.index("U"), group + pattern.index("V"))
        uv = self.h * self.pitch + y // 2 * self.uv
        if self.name == "P010":
            return y * self.pitch + 2 * x, uv + 4 * (x // 2), uv + 4 * (x // 2) + 2
        if self.name.startswith("NV"):
            a = uv + 2 * (x // 2)
            b = a + 1
        else:
            a = self.h * self.pitch + y // 2 * (self.uv // 2) + x // 2
            b = a + self.uv // 2 * ((self.h + 1) // 2)
        if self.name in ("YV12", "NV21"):
            a, b = b, a
        return y * self.pitch + x, a, b


def sample(data, index, deep):
    if deep:
        return int.from_bytes(data[index:index + 2], ORDER)
    return data[index] << 8


def put(data, index, word, deep):
    if deep:
        data[index:index + 2] = word.to_bytes(2, ORDER)
    else:
        data[index] = word >> 8


def repack(s, d, data, initial):
    out = bytearray(initial)
    deep, wide = s.name == "P010", d.name == "P010"
    packed = d.name in PACKED
    for y in range(d.h):
        for x in range(d.w + (d.w % 2 if packed else 0)):
            sx = x if s.name in PACKED else min(x, s.w - 1)
            read = s.positions(sx, y)
            write = d.positions(x, y)
            put(out, write[0], sample(data, read[0], deep), wide)
            if x % 2 or (not packed and y % 2):
                continue
            for i in (1, 2):
                word = sample(data, read[i], deep)
                if not packed and s.name in PACKED and y + 1 < d.h:
                    word = ((word >> 8) + data[read[i] + s.pitch]) // 2 << 8
                put(out, write[i], word, wide)
    return bytes(out)


def invoke(lib, src, dst, data, initial, first, last, shift=None):
    assert len(data) == src.size and len(initial) == dst.size
    if shift is None:
        source = c.create_string_buffer(b"S" * PAD + data + b"S" * PAD)
        target = c.create_string_buffer(b"D" * PAD + initial + b"D" * PAD)
        a = b = PAD
    else:
        a = PAD + max(0, -shift)
        b = a + shift
        start = bytearray(b"!" * (max(a + src.size, b + dst.size) + PAD))
        start[b:b + dst.size] = initial
        start[a:a + src.size] = data
        source = target = c.create_string_buffer(bytes(start))
    before = target.raw
    lib.SDL_ClearError()
    ok = lib.SDL_ConvertPixelsAndColorspace(src.w, src.h,
        src.fmt, first, 0, c.byref(source, a), src.pitch,
        dst.fmt, last, 0, c.byref(target, b), dst.pitch)
    after = target.raw
    assert after[:b] == before[:b] and after[b + dst.size:] == before[b + dst.size:], (src, dst)
    if shift is None:
        assert source.raw[:-1] == b"S" * PAD + data + b"S" * PAD
    return ok, lib.SDL_GetError(), before[b:b + dst.size], after[b:b + dst.size]


def convert(*args):
    ok, error, old, new = invoke(*args)
    assert ok, (args[1:3], error)
    return old, new


def check_bytes(label, want, got, info):
    equal(label, (True, want), (True, got), info)


SIZES = [(1, 1), (1, 6), (4, 1), (2, 2), (3, 3), (5, 6), (6, 5), (7, 8), (8, 7),
         (15, 3), (16, 4), (17, 7), (31, 3), (32, 6), (33, 7), (37, 11), (64, 3), (67, 8)]


def layouts(test):
    ref, port = test.libs
    rng = random.Random(28202)
    same = corrections = added = overlaps = rejected = 0
    for left, right, (w, h), (sp, dp) in product(VIDEO, VIDEO, SIZES, [(0, 0), (3, 5), (8, 2)]):
        s, d = Frame(left, w, h, sp), Frame(right, w, h, dp)
        data, initial = rng.randbytes(s.size), rng.randbytes(d.size)
        params = (s, d, data, initial, SPACES[1], SPACES[1])
        want = repack(s, d, data, initial)
        _, actual = convert(port, *params)
        check_bytes("sample positions", want, actual, (s, d))
        if "P010" not in (left, right) or left == right:
            _, baseline = convert(ref, *params)
            if baseline == want:
                same += 1
            else:
                corrections += 1
                assert left == "P010" or (left in PACKED and right not in PACKED and w % 2), (s, d)
        else:
            added += 1
        for shift in [0, -5, 7]:
            if shift == 0 and ((left in PACKED) != (right in PACKED) or (left == "P010") != (right == "P010")):
                ok, error, old, new = invoke(port, *params, shift)
                assert not ok and b"in-place" in error and old == new
                rejected += 1
                continue
            before, actual = convert(port, *params, shift)
            expected = repack(s, d, data, before)
            check_bytes("snapshot", expected, actual, (s, d, shift))
            overlaps += 1
    print(f"{same:,} SDL layout matches, {corrections:,} corrected, {added:,} depth conversions, "
          f"{overlaps:,} overlapping copies and {rejected:,} invalid in-place changes")


# BT.601 and BT.709 at full and limited range, then BT.2020 full.
INVERSE = [
    (0, 1, 1.402, 0.3441, 0.7141, 1.772),
    (16, 1.1644, 1.596, 0.3918, 0.813, 2.0172),
    (0, 1, 1.581, 0.1881, 0.47, 1.8629),
    (16, 1.1644, 1.7927, 0.2132, 0.5329, 2.1124),
    (0, 1, 1.4760, 0.1647, 0.5719, 1.8832),
]
TARGETS = (RGB, 0x16362004, 0x16261804, 0x16462004, 0x16561804, 0x16762004,
           0x16661804, 0x16862004, 0x15151002, 0x17101803)


def decode(s, index, data, wrap=False, sse=False):
    rows = []
    low, *values = INVERSE[index]
    fy, vr, ug, vg, ub = [round(v * 64) for v in values]
    deep = s.name == "P010"
    bias, maximum = (512, 1023) if deep else (128, 255)

    cols = (s.w - int(s.name in ("NV12", "NV21"))) // 32 * 32
    lines = s.h - (1 if s.name in PACKED else s.h % 2)

    def clamp(n, vector):
        if vector:
            # _mm_add_epi16 wraps before the arithmetic shift.
            n = (n + 32768) % 65536 - 32768
        n //= 64
        if wrap and not deep and not vector:
            # Reproduce the finite 512-slot table in yuv_rgb_std.c.
            n = (n + 128) % 512 - 128
        return min(maximum, max(0, n))

    for y in range(s.h):
        row = []
        for x in range(s.w):
            a, b, c = s.positions(x, y)
            if deep:
                luma = (sample(data, a, True) >> 6) - low * 4
                u, v = (sample(data, b, True) >> 6) - bias, (sample(data, c, True) >> 6) - bias
            else:
                luma, u, v = data[a] - low, data[b] - bias, data[c] - bias
            simd = sse and not deep and x < cols and y < lines
            row.append((clamp(luma*fy + vr*v, simd), clamp(luma*fy - ug*u - vg*v, simd),
                        clamp(luma*fy + ub*u, simd)))
        rows.append(row)
    return rows


def pack(image, target, initial):
    out = bytearray(initial)
    n = target.fmt & 255
    order = target.fmt >> 20 & 15
    for y, row in enumerate(image):
        for x, (r, g, b) in enumerate(row):
            at = y * target.pitch + x * n
            if n == 3:
                out[at:at+3] = bytes((r, g, b))
                continue
            if n == 2:
                value = r // 8 * 2048 + g // 4 * 32 + b // 8
            elif target.fmt == RGB10:
                value = 3 * 1024**3 + b * 1024**2 + g * 1024 + r
            else:
                if order >= 5:
                    r, b = b, r
                value = r * 65536 + g * 256 + b
                value = value * 256 + 255 if order % 2 == 0 else 0xff000000 + value
            out[at:at+n] = value.to_bytes(n, ORDER)
    return bytes(out)


def decoding(test):
    ref, port = test.libs
    rng = random.Random(330128)
    exact = clipped = extended = 0
    test.bind("HasSSE2")
    sse = ref.SDL_HasSSE2()
    for name, idx, (w, h), pad in product(VIDEO, range(5), SIZES, [0, 3]):
        deep = name == "P010"
        s = Frame(name, w, h, pad)
        data = rng.randbytes(s.size)
        image = decode(s, idx, data)
        control = decode(s, idx, data, True, sse)
        for fmt in ((RGB10,) if deep else TARGETS):
            d = Frame(fmt, w, h, pad)
            initial = rng.randbytes(d.size)
            params = s, d, data, initial, SPACES[idx], SPACES[idx] if deep else SRGB
            _, actual = convert(port, *params)
            expected = pack(image, d, initial)
            check_bytes("RGB values", expected, actual, (s, idx, d))
            if deep and idx != 4:
                extended += 1
                continue
            _, baseline = convert(ref, *params)
            if baseline == actual:
                exact += 1
            else:
                # Check every differing pixel against the original scalar
                # table or the vector path's signed 16-bit arithmetic.
                wrapped = pack(control, d, initial)
                check_bytes("SDL clipping", wrapped, baseline, (s, idx, d))
                clipped += 1
    print(f"{exact:,} exact decodes, {clipped:,} frames with corrected clipping, "
          f"{extended:,} additional 10-bit decodes")


def encoding(test):
    ref, port = test.libs
    rng = random.Random(1864)
    done = overlap = fallback = 0
    for name, (w, h), padding in product(VIDEO, SIZES, [0, 1, 6]):
        d = Frame(name, w, h, padding)
        initial = rng.randbytes(d.size)
        deep = name == "P010"
        for space in ((SPACES[4],) if deep else SPACES):
            for fmt in ((RGB10, 0x17101803) if deep else (RGB, 0x16362004, 0x17101803, 0x15151002)):
                s = Frame(fmt, w, h, padding)
                src = rng.randbytes(s.size)
                params = s, d, src, initial, space if fmt == RGB10 else SRGB, space
                _, got = convert(port, *params)
                # Avoid attributing the original RGB converter's pitch error
                # to the matrix. Align the RGB data in the control buffer.
                tight = Frame(fmt, w, h, 0)
                data = b"".join(src[y*s.pitch:y*s.pitch + tight.pitch] for y in range(h))
                _, want = convert(ref, tight, d, data, initial, *params[-2:])
                check_bytes("video encoding", want, got, (s, d, space))
                done += 1
                if fmt in (0x15151002, 0x17101803):
                    fallback += 1
                if fmt in (RGB, RGB10):
                    original, alias = convert(port, *params, 2)
                    _, want = convert(ref, tight, d, data, original, *params[-2:])
                    check_bytes("RGB overlap", want, alias, (s, d, space))
                    overlap += 1
    print(f"{done:,} encoded frames including {fallback:,} indirect conversions and {overlap:,} overlap checks")


def clipping_case(test):
    ref, port = test.libs
    s = Frame("YV12", 33, 2, 0)
    d = Frame(RGB, 33, 2, 0)
    data = bytes([255])*66 + bytes([128])*17 + bytes([255])*17
    params = s, d, data, bytes(d.size), SPACES[1], SRGB
    _, baseline = convert(ref, *params)
    _, actual = convert(port, *params)
    assert actual == (0xffffe6ff).to_bytes(4, ORDER) * 66
    left = int.from_bytes(baseline[:4], ORDER) & 255
    right = int.from_bytes(baseline[128:132], ORDER) & 255
    print(f"Uniform YV12 row, first and last blue values. SDL {left} and {right}, RustV 255 and 255")


def run(test):
    test.bind("ConvertPixelsAndColorspace", I, I, U, U, U, P, I, U, U, U, P, I)
    clipping_case(test)
    layouts(test)
    encoding(test)
    decoding(test)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("port", type=Path)
    args = parser.parse_args()
    run(Compare(args.reference, args.port))
