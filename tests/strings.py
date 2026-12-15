"""Differential tests of the exported SDL string ABI, including pointer movement."""
# SPDX-License-Identifier: Zlib
import argparse
import ctypes as c
from pathlib import Path
import random
import subprocess
import sys
from tempfile import TemporaryDirectory

from compare import Compare
from slice_probe import build_slice_probe

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from casefold import mappings  # noqa: E402

ptr, size = c.c_void_p, c.c_size_t


def bind(test):
    for prefix in ("str", "wcs"):
        for name in ("cmp", "casecmp"):
            test.bind(prefix + name, ptr, ptr, result=c.c_int)
            test.bind(prefix + "n" + name, ptr, ptr, size, result=c.c_int)
        test.bind(prefix + "str", ptr, ptr, result=ptr)
        test.bind(prefix + "nstr", ptr, ptr, size, result=ptr)
        for name in ("lcpy", "lcat"):
            test.bind(prefix + name, ptr, ptr, size, result=size)
        test.bind(prefix + "dup", ptr, result=ptr)
    test.bind("strndup", ptr, size, result=ptr)
    test.bind("free", ptr, result=None)
    for name in ("strcasestr", "strpbrk"):
        test.bind(name, ptr, ptr, result=ptr)
    for name in ("strchr", "strrchr"):
        test.bind(name, ptr, c.c_int, result=ptr)
    for name in ("strrev", "strupr", "strlwr"):
        test.bind(name, ptr, result=ptr)
    test.bind("utf8strlcpy", ptr, ptr, size, result=size)
    test.bind("utf8strlen", ptr, result=size)
    test.bind("utf8strnlen", ptr, size, result=size)
    test.bind("StepUTF8", c.POINTER(ptr), c.POINTER(size), result=c.c_uint32)
    test.bind("StepBackUTF8", ptr, c.POINTER(ptr), result=c.c_uint32)
    test.bind("UCS4ToUTF8", c.c_uint32, ptr, result=ptr)


def encode(test, code):
    def call(fn):
        buf = c.create_string_buffer(b"!" * 8)
        return fn(code, buf) - c.addressof(buf), buf.raw

    test.check("UCS4ToUTF8", call, code)


def utf8(test, data, limit):
    # Padded so malformed sequences are safe even in the original decoder.
    buf = c.create_string_buffer(data + bytes(5))
    addr = c.addressof(buf)
    test.check("utf8strlen", lambda fn: fn(buf), data)
    test.check("utf8strnlen", lambda fn: fn(buf, limit), (data, limit))

    def forward(fn, bounded):
        left = size(limit)
        cursor = ptr(addr)
        result = []
        for _ in range(len(data) + 1):
            code = fn(c.byref(cursor), c.byref(left) if bounded else None)
            result.append((code, cursor.value - addr, left.value))
            if not code:
                return result
        raise AssertionError("no terminator reached")

    def backward(fn):
        cursor = ptr(addr + len(data))
        result = []
        for _ in range(len(data) + 1):
            code = fn(buf, c.byref(cursor))
            result.append((code, cursor.value - addr))
            if not code:
                return result
        raise AssertionError("no start reached")

    test.check("StepUTF8", lambda fn: forward(fn, True), (data, limit))
    test.check("StepUTF8", lambda fn: forward(fn, False), data)
    test.check("StepBackUTF8", backward, data)


def strings(test, a, b, limit, wide=False):
    prefix = "wcs" if wide else "str"
    make = c.create_unicode_buffer if wide else c.create_string_buffer
    pad = "\0" * 5 if wide else bytes(5)
    left, right = make(a + pad), make(b + pad)
    addr = c.addressof(left)
    context = a, b, limit

    def locate(fn, *args):
        position = fn(left, *args)
        return position - addr if position else None

    def compare(fn, *args):
        result = fn(left, right, *args)
        return (result > 0) - (result < 0)

    def copy(fn):
        dst = make(("a\0" if wide else b"a\0") + ("!" if wide else b"!") * (limit + 8))
        return fn(dst, left, limit), bytes(dst)

    def duplicate(suffix, *args):
        results = []
        for lib in test.libs:
            duplicate = getattr(lib, "SDL_" + prefix + suffix)(left, *args)
            assert duplicate
            try:
                results.append((c.wstring_at if wide else c.string_at)(duplicate))
            finally:
                lib.SDL_free(duplicate)
        assert results[0] == results[1], (context, results)
        test.count += 1

    duplicate("dup")
    for suffix in ("cmp", "casecmp"):
        test.check(prefix + suffix, compare, context)
        test.check(prefix + "n" + suffix, lambda fn: compare(fn, limit), context)
    test.check(prefix + "str", lambda fn: locate(fn, right), context)
    test.check(prefix + "nstr", lambda fn: locate(fn, right, limit), context)
    for suffix in ("lcpy", "lcat"):
        test.check(prefix + suffix, copy, context)
    if wide:
        return
    duplicate("ndup", limit)
    test.check("utf8strlcpy", copy, context)
    for name in ("strcasestr", "strpbrk"):
        test.check(name, lambda fn: locate(fn, right), context)
    for name in ("strchr", "strrchr"):
        value = b[0] if b else 0
        test.check(name, lambda fn: locate(fn, value), (a, value))

    def edit(fn):
        dst = make(a + pad)
        return fn(dst) - c.addressof(dst), bytes(dst)

    for name in ("strrev", "strlwr", "strupr"):
        test.check(name, edit, a)


def integer(test, rng):
    for name, typ in (("itoa", c.c_int), ("uitoa", c.c_uint), ("ltoa", c.c_long),
                      ("ultoa", c.c_ulong), ("lltoa", c.c_longlong), ("ulltoa", c.c_ulonglong)):
        test.bind(name, typ, ptr, c.c_int, result=ptr)
        bits = 8 * c.sizeof(typ)
        high = 1 << (bits - (typ(-1).value < 0))
        values = [0, 1, high - 1, *[rng.randrange(high) for _ in range(5)]]
        if typ(-1).value < 0:
            values += [-1, 1 - high, -high]
        for radix in range(2, 37):
            for value in values:
                def call(fn):
                    buf = c.create_string_buffer(b"!" * 72)
                    return fn(value, buf, radix) - c.addressof(buf), buf.raw

                test.check(name, call, (value, radix))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("port", type=Path)
    parser.add_argument("--cases", type=int, default=1000)
    parser.add_argument("--compiler", type=Path, help="also verify portable 8-, 16- and 32-bit search")
    args = parser.parse_args()
    if args.compiler:
        with TemporaryDirectory(prefix="rustv-search-") as work:
            executable = Path(work) / "search"
            build_slice_probe(args.compiler, "text_search", executable)
            subprocess.run([executable], check=True)
    test = Compare(args.reference, args.port)
    bind(test)
    rng = random.Random(0x53444C)
    integer(test, rng)
    for code in (0, 1, 127, 128, 2047, 2048, 0xD7FF, 0xD800, 0xDFFF, 0xE000,
                 0xFFFF, 0x10000, 0x10FFFF, 0x110000, 0xFFFFFFFF):
        encode(test, code)
    # Every mapping, including multi-character folds and supplementary planes.
    for source, target in mappings().items():
        a, b = chr(source), "".join(map(chr, target))
        strings(test, a, b, 2, wide=True)
        strings(test, a.encode(), b.encode(), 4)
    corpus = [b"", b"SDL", b"abc", b"ABc", "灯🏮éß".encode(), "ẞstraßeﬃ".encode(),
              b"\xc0\x80", b"\xe0\x80\x80", b"\xed\xa0\x80", b"\x80\x80\x80",
              b"\xf0\x9f", b"\xf0\xa0\x80\x80", b"\xf3\xbf\xbf\xbf", b"\xf4\x90\x80\x80", b"\xf7\xbf\xbf\xbf", b"\xff\x81",
              b"abc\0x", "🏮".encode()]
    for data in corpus:
        for limit in range(len(data) + 3):
            utf8(test, data, limit)
            for needle in corpus:
                strings(test, data, needle, limit)
    for _ in range(args.cases):
        data = rng.randbytes(rng.randrange(64))
        bound = rng.randrange(68)
        needle = data[rng.randrange(len(data) + 1):][:4] if rng.randrange(2) else rng.randbytes(3)
        utf8(test, data, bound)
        strings(test, data, needle, bound)
        strings(test, data.decode("utf-8", "replace"), needle.decode("utf-8", "replace"), bound, wide=True)
        encode(test, rng.randrange(0x120000))
    print(f"{test.count} SDL string comparisons passed")


if __name__ == "__main__":
    main()
