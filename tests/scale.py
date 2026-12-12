"""Compare SDL resizing, rectangle copies and overlapping sprite moves."""
import argparse
import ctypes as c
from pathlib import Path
import random

from compare import Compare
from surface import Rect, P, I, U, equal


def check(test, cases):
    test.bind("CreateSurfaceFrom", I, I, U, P, I, result=P)
    test.bind("DestroySurface", P, result=None)
    test.bind("SetSurfaceBlendMode", P, U)
    test.bind("StretchSurface", P, P, P, P, I)
    test.bind("BlitSurface", P, P, P, P)
    test.bind("HasSSE2")
    test.bind("HasNEON")
    features = [(lib.SDL_HasSSE2(), lib.SDL_HasNEON()) for lib in test.libs]
    assert features[0] == features[1]
    rng = random.Random(0x341403)
    formats = [0x14110801, 0x15151002, 0x17101803, 0x17401803, 0x16161804,
               0x16362004, 0x16462004, 0x16862004, 0x16762004]
    results = [0, 0, 0, 0, 0]

    def run(lib):
        source = c.create_string_buffer(sdata)
        target = source if shared else c.create_string_buffer(ddata)
        src = lib.SDL_CreateSurfaceFrom(sw, sh, fmt, c.byref(source, 32), sp)
        dst = src if shared else lib.SDL_CreateSurfaceFrom(dw, dh, fmt, c.byref(target, 32), dp)
        assert src and dst and lib.SDL_SetSurfaceBlendMode(src, 0), lib.SDL_GetError()
        try:
            lib.SDL_ClearError()
            if mode < 3:
                ok = lib.SDL_StretchSurface(src, s, dst, d, mode)
            else:
                ok = lib.SDL_BlitSurface(src, s, dst, d)
            if not ok:
                raise AssertionError((context, lib.SDL_GetError()))
            if not shared:
                assert source.raw[:-1] == sdata
            return ok, lib.SDL_GetError(), target.raw
        finally:
            if not shared:
                lib.SDL_DestroySurface(dst)
            lib.SDL_DestroySurface(src)

    def rect(w, h):
        x = rng.randrange(w)
        y = rng.randrange(h)
        return Rect(x, y, rng.randint(1, w - x), rng.randint(1, h - y))

    for index in range(cases):
        mode = index % 5
        shared = mode == 4
        fmt = rng.choice(formats[4:] if mode == 1 else formats)
        bpp = fmt & 255
        sw, sh = rng.randint(1, 88), rng.randint(1, 52)
        dw, dh = (sw, sh) if shared else (rng.randint(1, 88), rng.randint(1, 52))
        if index < 20 and mode < 3:
            sw, sh, dw, dh = [(1, 1, 33, 17), (73, 1, 1, 54),
                              (65535, 1, 1, 1), (1, 19, 37, 1)][index // 5]
        zoom = index >= 20 and mode in (0, 1, 2) and index % 3 == 0
        if zoom:
            factor = rng.choice([1, 2, 3, 4, 5, 6, 7])
            sw, sh = rng.randrange(1, 33), rng.randrange(1, 13)
            dw, dh = sw * factor, sh * factor
            if index % 31 == 0:
                # Fixed point drift changes a repetition boundary.
                sw, sh, dw, dh = 18000, 1, 54000, 1
        sp = bpp * sw + rng.randrange(6) * bpp
        dp = sp if shared else bpp * dw + rng.randrange(6) * bpp
        sdata, ddata = rng.randbytes(64 + sp * sh), rng.randbytes(64 + dp * dh)
        s = rect(sw, sh) if index > 20 and not zoom and rng.randrange(2) else None
        d = rect(dw, dh) if index > 20 and not zoom and rng.randrange(2) else None
        if shared:
            dx, dy = rng.randrange(1 + sw // 3), rng.randrange(1 + sh // 3)
            s = Rect(0, 0, sw - dx, sh - dy)
            d = Rect(dx, dy, sw - dx, sh - dy)
            if rng.randrange(2):
                s, d = d, s
        context = (index, mode, hex(fmt), sw, sh, sp, dw, dh, dp,
                   tuple(s) if s else None, tuple(d) if d else None)
        equal("resize or copy", *map(run, test.libs), context)
        results[mode] += 1
    print(f"{sum(results):,} operations matched (SSE2 {features[0][0]}, NEON {features[0][1]})")
    print(dict(zip(("nearest", "linear", "pixel art", "copy", "overlap"), results)))


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("reference", type=Path)
    cli.add_argument("port", type=Path)
    cli.add_argument("--cases", type=int, default=5000)
    args = cli.parse_args()
    if args.cases < 1:
        cli.error("choose a positive case count")
    check(Compare(args.reference, args.port), args.cases)


if __name__ == "__main__":
    main()
