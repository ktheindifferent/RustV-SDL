"""Sample-level WAVE comparisons against independent samples, SDL and RustV."""
import argparse
import itertools
import math
import os
from pathlib import Path
import random
import struct
import subprocess
import sys
import tempfile

from software_records import ROOT, fallback, run

S16 = 0x8010 if sys.byteorder == "little" else 0x9010
ADAPT = (230, 230, 230, 230, 307, 409, 512, 614, 768, 614, 512, 409, 307, 230, 230, 230)
PRESETS = ((256, 0), (512, -256), (0, 0), (192, 64), (240, 0), (460, -208), (392, -232))
STEPS = (
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31,
    34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130,
    143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408,
    449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282,
    1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,
    3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630,
    9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
    22385, 24623, 27086, 29794, 32767,
)


def u32(n):
    return struct.pack("<I", n)


def signed(samples):
    return struct.pack(f"={len(samples)}h", *samples)


def chunk(tag, payload):
    return tag + u32(len(payload)) + payload + (b"\xa5" if len(payload) & 1 else b"")


def riff(parts):
    return chunk(b"RIFF", b"WAVE" + b"".join(parts))


def fmt(code, lanes, rate, bits, align=None, extra=b"", extended=False, valid=None):
    if align is None:
        align = lanes * bits // 8
    if extended:
        extra = struct.pack("<HHII", 22, bits if valid is None else valid, 0, code)
        extra += bytes.fromhex("00001000800000aa00389b71")
        code = 0xfffe
    return chunk(b"fmt ", struct.pack("<HHIIHH", code, lanes, rate, (rate * align) & 0xffffffff,
                                      align, bits) + extra)


def fixture(file, spec, expected=b"", *, policy=0, limit=10000, end=None, both=True):
    code, lanes, rate = spec
    assert not code or len(expected) % (lanes * ((code & 255) // 8)) == 0
    if end is None:
        end = len(file)
    return (len(file), len(expected), code, lanes, rate, policy, limit, end, int(both)), file, expected


def reject(file, **options):
    return fixture(file, (0, 0, 0), both=False, **options)


def linear():
    rnd = random.Random(711)
    for (codec, bits), channels, frames, extended, rate in itertools.product(
        [(1, 8), (1, 16), (1, 24), (1, 32), (3, 32), (6, 8), (7, 8)],
        (1, 2, 3, 4, 6, 8), (0, 1, 2, 15, 32, 97, 256), (False, True), (8000, 44100, 192000)
    ):
        header = fmt(codec, channels, rate, bits, extended=extended)
        n = frames * channels * (bits // 8)
        data = bytes(range(256)) if n == 256 else rnd.randbytes(n)
        if codec == 1:
            spec = {8: 8, 16: 0x8010, 24: 0x8020, 32: 0x8020}[bits]
            expected = b"".join(b"\0" + data[i:i + 3] for i in range(0, n, 3)) if bits == 24 else data
        elif codec == 3:
            spec, expected = 0x8120, data
        else:
            spec = S16
            decoded = []
            for v in data:
                if codec == 6:
                    x = v ^ 0x55
                    exponent = (x & 127) >> 4
                    value = (x & 15) * 16 + 8
                    if exponent:
                        value = (value + 256) * (2 ** (exponent - 1))
                else:
                    x = 255 - v
                    value = (33 + 2 * (x & 15)) * (4 << ((x & 127) >> 4)) - 132
                decoded.append(value if v >= 128 else -value)
            expected = signed(decoded)
        # Preserve odd padding and an extra non-audio tail after the chunks.
        file = riff([chunk(b"JUNK", rnd.randbytes(3)), header, chunk(b"fact", u32(frames)),
                     chunk(b"data", data), chunk(b"LIST", b"notes")])
        yield fixture(file, (spec, channels, rate), expected)


def clamp(sample):
    return min(32767, max(-32768, sample))


def ms_block(rnd, channels, size, table):
    models = [rnd.randrange(len(table)) for _ in range(channels)]
    deltas = [rnd.choice((0, 16, 260, 2005, 65535)) for _ in models]
    pcm = [rnd.randint(-32768, 32767) for _ in range(channels * 2)]
    header = bytes(models) + struct.pack(f"<{channels}H", *deltas)
    header += struct.pack(f"<{channels * 2}h", *(pcm[channels:] + pcm[:channels]))
    packed = rnd.randbytes(size - len(header))
    for byte in packed:
        for code in (byte // 16, byte % 16):
            lane = len(pcm) % channels
            a, b = table[models[lane]]
            guess = int((pcm[-channels] * a + pcm[-channels * 2] * b) / 256)
            pcm.append(clamp(guess + deltas[lane] * (code if code < 8 else code - 16)))
            deltas[lane] = min(65535, max(16, deltas[lane] * ADAPT[code] // 256))
    return header + packed, signed(pcm)


def ima_block(rnd, channels, groups):
    data = bytearray()
    streams = []
    for _ in range(channels):
        sample = rnd.randint(-32768, 32767)
        index = rnd.choice((0, 15, 50, 88, 120, -4))
        data += struct.pack("<hbB", sample, index, 0)
        streams.append([index, [sample]])
    for _ in range(groups):
        for stream in streams:
            pos, samples = stream
            for _ in range(4):
                v = rnd.getrandbits(8)
                data.append(v)
                for n in (v & 15, v >> 4):
                    pos = min(88, max(0, pos))
                    step = STEPS[pos]
                    pos += (-1, -1, -1, -1, 2, 4, 6, 8)[n % 8]
                    delta = step // 8 + sum(step // (4 >> bit) for bit in range(3) if n & (1 << bit))
                    samples.append(clamp(samples[-1] + (delta if n < 8 else -delta)))
            stream[0] = pos
    return bytes(data), signed([v for row in zip(*(s[1] for s in streams), strict=True) for v in row])


def compressed():
    rnd = random.Random(2391)
    for channels, groups, blocks, extended in itertools.product((1, 2, 3, 4, 6, 8), range(1, 7), (1, 2, 5), (False, True)):
        width = channels * 4
        align = width * (1 + groups)
        frames = 1 + groups * 8
        chunks, samples = zip(*(ima_block(rnd, channels, groups) for _ in range(blocks)), strict=True)
        data, expected = b"".join(chunks), b"".join(samples)
        spec = S16, channels, 22050
        for count in [0, frames]:
            header = fmt(17, channels, 22050, 4, align, struct.pack("<HH", 2, count), extended, count)
            yield fixture(riff([header, chunk(b"data", data)]), spec, expected)
        # The physical lane stride stays at four bytes at the end of
        # a partial group. Check these against the planar sample oracle.
        for final in (1, 4, frames):
            keep = (blocks - 1) * frames + final
            wave = riff([header, chunk(b"fact", u32(keep)), chunk(b"data", data)])
            yield fixture(wave, spec, expected[:keep * channels * 2], policy=48,
                          both=channels == 1 or final in (1, frames))
        cut = data[:-1]
        packet = riff([header, chunk(b"data", cut)])
        yield fixture(packet, spec, b"".join(samples[:-1]))
        yield fixture(packet, spec, expected[:-4 * channels], policy=4, both=False)
        yield reject(packet, policy=8)
    for channels, size, blocks, custom in itertools.product((1, 2), range(9), (1, 3, 6), (False, True)):
        table = PRESETS + (((307, -51), (0, 256)) if custom else ())
        align = channels * 7 + size * 3
        frames = 2 + size * 6 // channels
        chunks, samples = zip(*(ms_block(rnd, channels, align, table) for _ in range(blocks)), strict=True)
        data, expected = b"".join(chunks), b"".join(samples)
        spec = S16, channels, 44100
        for count in (0, frames):
            extra = struct.pack("<HHH", 4 + len(table) * 4, count, len(table))
            extra += b"".join(struct.pack("<hh", *entry) for entry in table)
            header = fmt(2, channels, 44100, 4, align, extra)
            yield fixture(riff([header, chunk(b"data", data)]), spec, expected)
        # A fact count can legitimately end after just one sample of
        # the final predictor pair. Never write the unwanted second frame.
        for n in (1, 2, frames):
            keep = (blocks - 1) * frames + n
            wave = riff([header, chunk(b"fact", u32(keep)), chunk(b"data", data)])
            yield fixture(wave, spec, expected[:keep * channels * 2], policy=16, both=n > 1)
        if size:
            packet = riff([header, chunk(b"data", data[:-1])])
            yield fixture(packet, spec, expected[:-4], policy=4)
            yield reject(packet, policy=12)
        yield reject(riff([header, chunk(b"data", bytes([len(table)]) + data[1:])]))
        yield reject(riff([header[:30] + bytes([header[30] ^ 1]) + header[31:], chunk(b"data", data)]))


def policies():
    header = fmt(1, 2, 48000, 16)
    audio = bytes(range(36))
    samples = chunk(b"data", audio)
    spec = 0x8010, 2, 48000
    regular = riff([header, samples])
    for fact, mode, tail in itertools.product((0, 3, 9, 10), (0, 16, 32, 48), (False, True)):
        count = chunk(b"fact", u32(fact))
        stream = riff([header, samples, count] if tail else [count, header, samples])
        if mode == 48 and fact > 9:
            yield reject(stream, policy=mode)
        else:
            used = fact if mode in (16, 48) or (mode == 32 and fact) else 9
            yield fixture(stream, spec, audio[:used * 4], policy=mode)
    yield fixture(regular, spec, audio, limit=2)
    yield fixture(regular, spec, audio, policy=48)
    yield fixture(regular[8:], spec, audio)
    yield fixture(regular[:4] + u32(0) + regular[8:], spec, audio)
    yield reject(regular[:4] + u32(0) + regular[8:], policy=1)
    yield reject(regular, limit=0)
    yield reject(regular, limit=1)
    for mode in (0, 1, 2, 3):
        with_tail = riff([header, samples, chunk(b"LIST", b"untouched")])
        yield fixture(with_tail, spec, audio, policy=mode, end=len(regular) if mode >= 2 else len(with_tail))
    yield fixture(riff([header, header, samples, chunk(b"data", b"bad")]), spec, audio)
    yield fixture(riff([header, samples, chunk(b"JUNK", b"odd")]), spec, audio, policy=12)
    yield reject(riff([header, samples, chunk(b"JUNK", b"odd")])[:-2], policy=12)
    yield reject(riff([samples, header]))
    yield reject(riff([header, chunk(b"fact", b"x"), samples]), policy=48)
    yield reject(riff([fmt(3, 1, 44100, 32), samples]), policy=48)
    for rem in (1, 2, 3):
        partial = riff([header, chunk(b"data", audio + b"abc"[:rem])])
        yield fixture(partial, spec, audio)
        yield reject(partial, policy=8)
        yield reject(partial, policy=12)
    # Gaps before known chunks exercise the header-count limit.
    yield fixture(riff([chunk(b"JUNK", b"odd")] * 1024 + [header, samples]), spec, audio, limit=1026)


def malformed():
    for code, bits in [(1, 4), (1, 12), (1, 48), (3, 16), (3, 64), (6, 16), (7, 32),
                       (17, 3), (2, 2), (0x55, 16), (0x50, 16), (0xfabe, 24)]:
        yield reject(riff([fmt(code, 1, 44100, bits, 16), chunk(b"data", bytes(32))]))
    for h in [fmt(1, 0, 8000, 16), fmt(1, 256, 8000, 8), fmt(1, 1, 0, 8),
              fmt(1, 1, 0x80000000, 16), fmt(1, 2, 8000, 24, 3),
              fmt(1, 2, 8000, 16, 12), fmt(17, 2, 8000, 4, 4),
              fmt(17, 1, 8000, 4, 8, b"\x02\0\x0a\0"), fmt(2, 2, 8000, 4, 16),
              fmt(2, 2, 8000, 4, 16, extended=True), fmt(0xfffe, 2, 44100, 16),
              fmt(0xffff, 1, 8000, 8, extended=True),
              fmt(1, 2, 44100, 16, extended=True)[:-1] + b"\0"]:
        yield reject(riff([h, chunk(b"data", bytes(32))]))
    complete = riff([fmt(1, 2, 16000, 16), chunk(b"data", b"abcd")])
    for i in range(len(complete) - 4):
        yield reject(complete[:i])
    for i in range(16):
        yield reject(riff([chunk(b"fmt ", complete[20:20 + i]), chunk(b"data", b"abcd")]))
    for i in range(0, 40):
        junk = b"RIFF" + u32(0xffffffff) + b"WAVE" + b"JUNK" + u32(0xffffffff - i)
        yield reject(junk)
    for n in (1, 3, 4, 5, 9, 17, 31, 127):
        # Truncate inside different channel headers and group layouts.
        for lanes in (1, 2, 4, 8):
            align = lanes * 4 * 5
            header = fmt(17, lanes, 22050, 4, align)
            if n % align:
                yield reject(riff([header, chunk(b"data", bytes(n))]), policy=8)


def playback():
    """Interleave exact stereo f32 output from independently decoded PCM."""
    for fields, file, pcm in itertools.chain(linear(), compressed()):
        _, _, code, lanes, rate, policy, *_ = fields
        # For compressed samples the first two fixtures specify the full
        # block length. Game playback always rejects partial blocks.
        if policy & 12:
            continue
        offset = file.index(b"fmt ") + 8
        align = struct.unpack_from("<H", file, offset + 12)[0]
        size = struct.unpack_from("<I", file, file.index(b"data") + 4)[0]
        if not code or lanes > 2 or not pcm or size % align != 0:
            yield file, 0, b""
            continue
        frame = []
        kind = {0x0008: "B", 0x8010: "h", 0x9010: "h", 0x8020: "i", 0x8120: "f"}[code]
        order = ">" if code == 0x9010 else "<"
        for (value,) in struct.iter_unpack(order + kind, pcm):
            if kind != "f":
                if kind == "B":
                    value -= 128
                value /= 2 ** ((code & 255) - 1)
            if not math.isfinite(value):
                frame = []
                break
            frame.extend([min(1.0, max(-1.0, value))] * (2 if lanes == 1 else 1))
        yield file, rate if frame else 0, struct.pack(f"={len(frame)}f", *frame)

    header = fmt(1, 2, 44100, 16)
    audio = chunk(b"data", bytes(16))
    valid = riff([header, audio])
    for clip in [valid[8:], valid[:-1], valid[:4] + u32(0) + valid[8:],
                 riff([header, header, audio]), riff([header, audio, audio]),
                 riff([header, b"data" + u32(28) + bytes(16)]),
                 riff([fmt(1, 1, 7999, 8), audio]), riff([fmt(1, 1, 192001, 8), audio]),
                 riff([fmt(3, 1, 16000, 32), chunk(b"data", bytes.fromhex("0000807f"))])]:
        yield clip, 0, b""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("ported", type=Path)
    parser.add_argument("--compiler", type=Path, help="also test safe Rust slices")
    parser.add_argument("--sanitize", action="store_true")
    args = parser.parse_args()
    reference, port = args.reference.resolve(), args.ported.resolve()
    if (reference / "libSDL3.a").samefile(port / "libSDL3.a"):
        parser.error("choose separate SDL builds")
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        records = folder / "cases"
        matched = independent = bad = 0
        with records.open("wb") as output:
            for group in [linear(), compressed(), policies(), malformed()]:
                for fields, file, wanted in group:
                    output.write(struct.pack("=9I", *fields) + file + wanted)
                    if fields[8]:
                        matched += 1
                    elif fields[2]:
                        independent += 1
                    else:
                        bad += 1
        baseline = folder / "baseline"
        adapted = folder / "adapted"
        sample = folder / "mono.wav"
        samples = random.Random(711).randbytes(196616)
        sample.write_bytes(riff([fmt(1, 1, 48000, 16), chunk(b"data", samples)]))
        inputs = [f'-DFIXTURES="{records}"', f'-DSAMPLE="{sample}"']
        run(baseline, reference, "wave", [*inputs, "-DREFERENCE"])
        flags = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                 "-fno-omit-frame-pointer", *fallback(port, "software", port / "rustv/fallback/rv_wave.c")] if args.sanitize else []
        run(adapted, port, "wave", [*inputs, *flags])
        assert baseline.read_bytes() == adapted.read_bytes()
        print(f"Matched {matched:,} WAVE streams and {baseline.stat().st_size:,} sample bytes against upstream SDL")
        print(f"Checked {independent:,} additional partial blocks and rejected {bad:,} malformed files")
        if args.compiler:
            slices = folder / "slices.rs"
            exe = folder / "slices"
            subprocess.run([args.compiler.resolve(), "emit-sync", "--slices",
                            *sorted((ROOT / "port/src").glob("*.rv")), "-o", slices], check=True)
            subprocess.run(["rustc", "--edition=2021", "-C", "opt-level=1", ROOT / "tests/wave.rs",
                            "-o", exe], check=True, env={**os.environ, "RUSTV_SLICES": str(slices)})
            clips = folder / "clips"
            with clips.open("wb") as out:
                for file, rate, stereo in playback():
                    out.write(struct.pack("=3I", len(file), rate, len(stereo)) + file + stereo)
            subprocess.run([exe, records, clips], check=True, timeout=90)


if __name__ == "__main__":
    main()
