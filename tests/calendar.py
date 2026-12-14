"""Compare both SDL libraries and independently check nanoseconds and time zones on Unix."""
import argparse
from ctypes import CDLL, POINTER, Structure, byref, c_bool, c_int, c_int64
from datetime import datetime, timedelta, timezone
import os
from pathlib import Path
import random
import tempfile
import time
from zoneinfo import ZoneInfo

from software_records import ROOT, fallback, run


class Date(Structure):
    _fields_ = [(key, c_int) for key in
                ("year", "month", "day", "hour", "minute", "second", "nanosecond", "weekday", "offset")]

    def fields(self):
        return tuple(getattr(self, key) for key, _ in self._fields_)


def library(folder):
    lib = CDLL(str(folder / "libSDL3.so"))
    lib.SDL_TimeToDateTime.argtypes = [c_int64, POINTER(Date), c_bool]
    lib.SDL_TimeToDateTime.restype = c_bool
    lib.SDL_DateTimeToTime.argtypes = [POINTER(Date), POINTER(c_int64)]
    lib.SDL_DateTimeToTime.restype = c_bool
    return lib


epoch = datetime(1970, 1, 1, tzinfo=timezone.utc)
first, last = -(1 << 63), (1 << 63) - 1
ns = 10**9


def civil(ticks, zone=timezone.utc):
    seconds, fraction = divmod(ticks, ns)
    dt = (epoch + timedelta(seconds=seconds)).astimezone(zone)
    return Date(dt.year, dt.month, dt.day, dt.hour, dt.minute, dt.second, fraction,
                dt.isoweekday() % 7, int(dt.utcoffset().total_seconds()))


def check(lib, ticks, local, zone):
    result = Date()
    assert lib.SDL_TimeToDateTime(ticks, byref(result), local)
    want = civil(ticks, zone)
    assert result.fields() == want.fields(), (ticks, zone, want.fields(), result.fields())
    again = c_int64()
    assert lib.SDL_DateTimeToTime(byref(result), byref(again))
    assert again.value == ticks, (ticks, again.value, zone)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("reference", type=Path)
    cli.add_argument("port", type=Path)
    cli.add_argument("--sanitize", action="store_true")
    options = cli.parse_args()
    base, port = options.reference.resolve(), options.port.resolve()
    for suffix in ("a", "so"):
        if (base / f"libSDL3.{suffix}").samefile(port / f"libSDL3.{suffix}"):
            cli.error("provide separate stock and ported SDL builds")
    os.environ.pop("SDL_DYNAMIC_API", None)
    flags = []
    if options.sanitize:
        flags = ["-D_GNU_SOURCE", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                 "-fno-omit-frame-pointer", "-I", ROOT / "upstream/src/time/unix",
                 "-I", ROOT / "port/adapter", *fallback(port, "software", port / "rustv/fallback/rv_time.c"),
                 *fallback(port, "streams", port / "rustv/RustV_systime.c")]
    with tempfile.TemporaryDirectory() as d:
        a, b = Path(d) / "ref", Path(d) / "rv"
        run(a, base, "calendar", ["-DREFERENCE"])
        run(b, port, "calendar", flags)
        assert a.read_bytes() == b.read_bytes()
        print(b.read_text(), end="")

    stock, lib = library(base), library(port)
    # SDL 3.4.14 returns a negative nanosecond component at -1. It
    # also clamps whole seconds before checking the actual fraction.
    wrong = Date()
    assert stock.SDL_TimeToDateTime(-1, byref(wrong), False) and wrong.nanosecond == -1
    for ticks in (first, last):
        assert not stock.SDL_DateTimeToTime(byref(civil(ticks)), byref(c_int64()))
    for ticks, clamped in [(first - 1, first), (last + 1, last)]:
        result = c_int64()
        assert not lib.SDL_DateTimeToTime(byref(civil(ticks)), byref(result))
        assert result.value == clamped

    rng = random.Random(3414)
    samples = [first, -ns - 1, -ns, -ns + 1, -1, 0, 1, ns - 1, ns, ns + 1, last]
    for delta in (1, 99, 100, ns - 1, ns, ns + 1, 2 * ns):
        samples.extend([first + delta, last - delta])
    for shift in (1615705200, 1636264800, 1712415600, 1728142200):
        samples.extend([shift * ns - 1, shift * ns, shift * ns + 1])
    samples += [rng.randint(first, last) for _ in range(12000)]
    for ticks in samples:
        check(lib, ticks, False, timezone.utc)
    zones = ["UTC", "America/New_York", "Asia/Kathmandu", "Australia/Lord_Howe"]
    for name in zones:
        os.environ["TZ"] = name
        time.tzset()
        zone = ZoneInfo(name)
        for ticks in samples:
            check(lib, ticks, True, zone)
    print(f"{len(samples)} UTC and {len(samples)*len(zones)} local nanosecond round trips in {len(zones)} zones")
    print("Verified corrected negative fractions, both signed endpoints and one nanosecond beyond each")


if __name__ == "__main__":
    main()
