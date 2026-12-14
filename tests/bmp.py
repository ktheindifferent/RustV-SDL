"""Build BMP fixtures from pixel matrices without an image codec."""
import argparse
import os
import random
import struct
import subprocess
import tempfile
from pathlib import Path

from software_records import ROOT, fallback, run


def bitmap(w, h, bits, rows, *, palette=(), masks=(), compression=0, dib=40, gap=0, count=None):
    if dib == 12:
        header = struct.pack("<IHHHH", dib, w, h, 1, bits)
    else:
        used = len(palette) if count is None else count
        header = struct.pack("<IiiHHIIiiII", dib, w, h, 1, bits, compression, len(rows), 0, 0, used, 0)
        header += b"".join(struct.pack("<I", m) for m in masks)
        header = header.ljust(dib, b"\0")
    entries = b"".join(bytes((b, g, r, 99))[:3 if dib == 12 else 4] for r, g, b, _ in palette)
    offset = 14 + len(header) + len(entries) + gap
    return (struct.pack("<2sI4xI", b"BM", offset + len(rows), offset) +
            header + entries + b"z" * gap + rows)


def palette(n):
    return [((11 * i + 59) & 255, (227 - 5 * i) & 255, (i * 53) & 255, 255) for i in range(n)]


def packed(row, bits):
    acc = 0
    for index in row:
        acc = (acc << bits) + index
    tail = -len(row) * bits % 8
    return ((acc << tail) | ((1 << tail) - 1)).to_bytes((len(row) * bits + 7) // 8, "big")


def pixel(word, masks):
    def lane(mask):
        if not mask:
            return 255
        n = mask.bit_count()
        x = (word & mask) >> ((mask & -mask).bit_length() - 1)
        if n > 8:
            return x >> (n - 8)
        return (x * ((1 << (8 * n)) - 1) // ((1 << n) - 1)) >> (8 * n - 8)
    r, g, b, *a = masks
    return (lane(r), lane(g), lane(b), lane(a[0]) if a else 255)


def linear():
    rng = random.Random(3414)
    for bits in (1, 2, 4, 8):
        for w in (1, 2, 3, 5, 7, 8, 9, 15, 17, 31, 32, 67):
            for dib in (12, 40, 64, 108, 124):
                for top in (False, True) if dib != 12 else (False,):
                    for n in (1 << bits, (1 << bits) - 1) if dib != 12 else (1 << bits,):
                        h = rng.randint(1, 7)
                        pal = palette(n)
                        index = [[rng.randrange(n) for _ in range(w)] for _ in range(h)]
                        pixels = bytes(c for row in index for i in row for c in pal[i])
                        pitch = (w * bits + 31) // 32 * 4
                        rows = b"".join(packed(row, bits).ljust(pitch, b"\xc3")
                                        for row in (index if top else reversed(index)))
                        yield w, h, bitmap(w, -h if top else h, bits, rows,
                                           palette=pal, dib=dib, gap=w % 8), pixels, True

    rgb555 = (0x7c00, 0x03e0, 0x001f)
    rgb565 = (0xf800, 0x07e0, 0x001f)
    bgr = (0xff0000, 0xff00, 0xff)
    bgra = bgr + (0xff000000,)
    formats = [(12, (3840, 240, 15), False), (15, rgb555, False), (16, rgb555, False),
               (16, rgb565, True), (16, rgb565[::-1], True), (16, (*rgb555, 32768), True),
               (16, (3840, 240, 15, 61440), True), (24, bgr, False),
               (24, bgr[::-1], True), (32, bgr, True), (32, bgra, True),
               (32, (*bgr[::-1], 0xff000000), True), (32, bgra, False),
               (32, (0xff000000, 0xff0000, 0xff00, 0xff), True),
               (32, (0x3ff00000, 0xffc00, 0x3ff), True),
               (32, (0x3ff00000, 0xffc00, 0x3ff, 0xc0000000), True)]
    for bits, masks, fields in formats:
        for dib in (12, 40, 52, 56, 64, 108, 124):
            if fields and (dib in (12, 64) or len(masks) == 4 and dib < 56):
                continue
            for w in (1, 2, 3, 5, 7, 8, 13, 16, 19):
                for top in (False, True) if dib != 12 else (False,):
                    h = rng.randint(1, 5)
                    group = (bits + 7) // 8
                    pitch = (group * w + 3) // 4 * 4
                    for zero in (False, True) if bits == 32 and len(masks) == 4 else (False,):
                        words = [[rng.getrandbits(bits if not zero else 24) for _ in range(w)] for _ in range(h)]
                        if not zero and bits == 32 and len(masks) == 4:
                            words[0][0] |= 0x80000000
                        active = bgr if zero and not fields else masks
                        pixels = bytes(c for row in words for i in row for c in pixel(i, active))
                        rows = b"".join(b"".join(i.to_bytes(group, "little") for i in row).ljust(pitch, b"\xdb")
                                        for row in (words if top else reversed(words)))
                        yield w, h, bitmap(w, -h if top else h, bits, rows, dib=dib, gap=w % 8,
                                           masks=masks if fields else (), compression=3 if fields else 0), pixels, True


def compressed():
    for bits in (4, 8):
        pal = palette(13)
        for size in range(3, 256):
            for lead in (1, 2):
                repeat = [2 if bits == 8 or i % 2 == 0 else 9 for i in range(lead)]
                absolute = [(i + size) % 13 for i in range(size)]
                w = size + lead + 5
                literal = packed(absolute, bits)
                rows = bytes((lead, 2 if bits == 8 else 0x29, 0, size)) + literal
                rows += b"\x8f" * (len(literal) % 2)
                rows += bytes((0, 2, 1, 0, 4, 3 if bits == 8 else 0x38, 0, 0,
                               0, 2, 2, 1, 3, 4 if bits == 8 else 0x46, 0, 0, 0, 1))
                bottom = repeat + absolute + [0] + ([3] * 4 if bits == 8 else [3, 8] * 2)
                top = [0, 0, 4, 4 if bits == 8 else 6, 4] + [0] * (w - 5)
                pixels = bytes(c for i in top + [0] * w + bottom for c in pal[i])
                yield w, 3, bitmap(w, 3, bits, rows, palette=pal, compression=8 // bits), pixels, False


def invalid():
    # Every strict prefix fails, including a missing final RLE end marker.
    for good in (bitmap(3, 4, 24, bytes(48)), bitmap(3, 4, 8, bytes(16), palette=palette(255)),
                 bitmap(4, 2, 32, bytes(32), compression=3, dib=124, masks=(0xff0000, 0xff00, 255, 0xff000000)),
                 next(compressed())[2]):
        yield from (good[:i] for i in range(len(good)))
    good = bitmap(4, 2, 24, bytes(24))
    for at, word in [(0, 0), (14, 16), (14, 0xffffffff), (10, 30), (10, 0xfffffff0),
                     (18, 0), (22, 0), (22, 0x80000000), (18, 0x7fffffff), (22, 0x40000000),
                     (26, (24 << 16) + 2), (28, 3), (30, 1), (30, 2), (30, 5)]:
        yield good[:at] + struct.pack("<I", word) + good[at + 4:]
    yield bitmap(4, 2, 16, bytes(16), compression=3, masks=(0xff, 0xff, 1))
    yield bitmap(4, 2, 24, bytes(24), compression=3, masks=(0xff0000, 0x70, 0x0f))
    for bits in (1, 2, 4, 8):
        yield bitmap(1, 1, bits, b"\xff" * 4, palette=palette(1))
    for bits in (4, 8):
        pal = palette(4)
        for cmds in [(9, 0), (0, 2, 9, 0), (0, 2, 0, 2), (0, 0, 0, 0, 1, 0), (1, 255),
                     (0, 5, 0xff, 0, 0, 0, 0, 0), (0, 2, 8, 0, 1, 1), (0, 0, 0, 0, 0, 0)]:
            yield bitmap(8, 2, bits, bytes(cmds) + b"\x00\x01", palette=pal, compression=8 // bits)
        yield bitmap(8, -2, bits, b"\x00\x01", palette=pal, compression=8 // bits)
        yield bitmap(0x30000000, 1, bits, b"\x00\x01", palette=pal, compression=8 // bits)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("ported", type=Path)
    parser.add_argument("--sanitize", action="store_true")
    parser.add_argument("--compiler", type=Path, help="also test the SDK slice interface")
    args = parser.parse_args()
    reference, port = args.reference.resolve(), args.ported.resolve()
    if (reference / "libSDL3.a").samefile(port / "libSDL3.a"):
        parser.error("choose separate static builds")
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        fixtures = root / "fixtures"
        normal = runs = malformed = 0
        with fixtures.open("wb") as f:
            for group in (linear(), compressed()):
                for w, h, data, rgba, both in group:
                    assert len(rgba) == w * h * 4
                    f.write(struct.pack("=4I", w, h, len(data), both) + data + rgba)
                    normal += both
                    runs += not both
            for data in invalid():
                f.write(struct.pack("=4I", 0, 0, len(data), 0) + data)
                malformed += 1
        if args.compiler:
            slices = root / "slices.rs"
            exe = root / "slices"
            subprocess.run([args.compiler.resolve(), "emit-sync", "--slices",
                            *sorted((ROOT / "port/src").glob("*.rv")), "-o", slices], check=True)
            subprocess.run(["rustc", "--edition=2021", "-C", "opt-level=1", ROOT / "tests/bmp.rs",
                            "-o", exe], check=True, env={**os.environ, "RUSTV_SLICES": str(slices)})
            subprocess.run([exe, fixtures], check=True, timeout=90)
        original = root / "reference.bin"
        actual = root / "ported.bin"
        flag = f'-DFIXTURES="{fixtures}"'
        run(original, reference, "bmp", [flag, "-DREFERENCE"])
        extra = ["-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-fno-sanitize-recover=all",
                 "-O1", *fallback(port, "software", port / "rustv/fallback/rv_bmp.c")] if args.sanitize else []
        run(actual, port, "bmp", [flag, *extra])
        assert original.stat().st_size and original.read_bytes() == actual.read_bytes()
        print(f"Matched {normal:,} uncompressed BMPs and {original.stat().st_size:,} saved bytes with SDL")
        print(f"Verified {runs:,} RLE images and rejected {malformed:,} malformed images in SDL and the SDK codec")


if __name__ == "__main__":
    main()
