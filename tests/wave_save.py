"""Serialize PCM in every SDL clip layout and read it back with stock SDL."""
import argparse
import itertools
from pathlib import Path
import random
import struct
import tempfile

from software_records import run
from wave_files import chunk, riff, u32

# Standard speaker positions in WAVE_FORMAT_EXTENSIBLE bit order.
speakers = ["FL", "FR", "FC", "LFE", "BL", "BR", "FLC", "FRC", "BC", "SL", "SR"]
layouts = ["FC", "FL FR", "FL FR LFE", "FL FR BL BR", "FL FR LFE BL BR",
           "FL FR FC LFE BL BR", "FL FR FC LFE BC SL SR", "FL FR FC LFE BL BR SL SR"]


def reference_file(lanes, rate, code, data):
    bits = code & 0xff
    width = bits // 8
    stride = lanes * width
    floating = bool(code & 0x100)
    tag = 3 if floating else 1
    if code == 0x8008:
        pcm = bytes(b + 128 if b < 128 else b - 128 for b in data)
    elif code & 0x1000:
        pcm = b"".join(data[p:p + width][::-1] for p in range(0, len(data), width))
    else:
        pcm = data
    fmt = struct.pack("<HHIIHH", tag if lanes < 3 else 65534, lanes, rate, rate * stride, stride, bits)
    if lanes >= 3:
        mask = sum(1 << speakers.index(name) for name in layouts[lanes - 1].split())
        fmt += struct.pack("<HHIIHH8B", 22, bits, mask, tag, 0, 0x10,
                           0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71)
    elif floating:
        fmt += struct.pack("<H", 0)
    parts = [chunk(b"fmt ", fmt)]
    if floating:
        parts.append(chunk(b"fact", u32(len(data) // stride)))
    file = riff([*parts, chunk(b"data", pcm)])
    # The encoder canonicalizes RIFF alignment padding to zero.
    if len(data) & 1:
        file = file[:-1] + bytes(1)
    return file, pcm


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("ported", type=Path)
    args = parser.parse_args()
    ref, port = args.reference.resolve(), args.ported.resolve()
    if (ref / "libSDL3.a").samefile(port / "libSDL3.a"):
        parser.error("choose separate SDL builds")
    formats = (8, 0x8008, 0x8010, 0x9010, 0x8020, 0x9020, 0x8120, 0x9120)
    rnd = random.Random(0x52494646)
    with tempfile.TemporaryDirectory() as tmp:
        records = Path(tmp) / "streams"
        cases = 0
        with records.open("wb") as out:
            for layout in itertools.product(range(1, 9), (8000, 44100, 192000), formats,
                                            (0, 1, 2, 7, 65, 1025)):
                lanes, rate, code, frames = layout
                raw = rnd.randbytes(lanes * frames * ((code & 255) // 8))
                file, pcm = reference_file(lanes, rate, code, raw)
                canonical = 8 if (code & 255) == 8 else code & ~0x1000
                out.write(struct.pack("=6I", lanes, rate, code, canonical, len(raw), len(file)))
                out.write(raw + file + pcm)
                cases += 1
        flag = f'-DFIXTURES="{records}"'
        run(Path(tmp) / "upstream", ref, "wave_save", [flag, "-DREFERENCE"])
        run(Path(tmp) / "downstream", port, "wave_save", [flag])
        print(f"Verified {cases:,} WAVE headers and PCM payloads with SDL, RustV and in-place output")


if __name__ == "__main__":
    main()
