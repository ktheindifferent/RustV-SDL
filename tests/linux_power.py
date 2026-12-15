#!/usr/bin/env python3
"""Compare Linux SDL power reports using isolated sysfs fixtures (requires bwrap)."""
# SPDX-License-Identifier: Zlib
import argparse
import ctypes as c
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

UNKNOWN, BATTERY, NONE, CHARGING, CHARGED = range(5)


def probe(library):
    query = c.CDLL(str(library)).SDL_GetPowerInfo
    query.argtypes = [c.POINTER(c.c_int), c.POINTER(c.c_int)]
    query.restype = c.c_int
    seconds, percent = c.c_int(-2), c.c_int(-2)
    for mask in range(4):
        seconds.value = percent.value = -2
        state = query(c.byref(seconds) if mask & 1 else None, c.byref(percent) if mask & 2 else None)
        print(state, seconds.value, percent.value)


def battery(status="Discharging", **stats):
    return dict(type="Battery", status=status, **stats)


def cases():
    yield "no battery", [], (NONE, -1, -1)
    yield "peripherals", [dict(type="Mains"), battery(scope="Device", capacity=98)], (NONE, -1, -1)
    yield "absent", [battery(present=0)], (NONE, -1, -1)
    yield "no status", [dict(type="Battery", capacity=10)], (UNKNOWN, -1, 10)
    yield "no readings", [battery()], (BATTERY, -1, -1)
    yield "unknown time", [battery(capacity=84)], (BATTERY, -1, 84)
    yield "known time", [battery(capacity=84, time_to_empty_now=900)], (BATTERY, 900, 84)
    yield "estimate", [battery(energy_now=12_500_000, power_now=5_000_000)], (BATTERY, 9000, -1)
    yield "idle", [battery(energy_now=12_500_000, power_now=0)], (BATTERY, -1, -1)
    yield "zero reported", [battery(time_to_empty_now=0, energy_now=100, power_now=1)], (BATTERY, -1, -1)
    yield "case", [battery("cHaRGinG", capacity=51, energy_now=10, power_now=1)], (CHARGING, -1, 51)
    yield "clamped", [battery("Full", capacity=101)], (CHARGED, -1, 100)
    yield "plugged in", [battery("Not charging", capacity=99)], (CHARGED, -1, 99)
    yield "mixed", [battery(capacity=86), battery(capacity=9, time_to_empty_now=33)], (BATTERY, 33, 9)
    yield "capacity", [battery(capacity=4), battery("Charging", capacity=12)], (CHARGING, -1, 12)
    yield "duration", [battery(time_to_empty_now=90), battery(time_to_empty_now=19)], (BATTERY, 90, -1)
    yield "controller", [battery(scope="device", capacity=90), battery(capacity=16)], (BATTERY, -1, 16)


def compare(directory, library, expected, label):
    command = ["bwrap", "--die-with-parent", "--unshare-all", "--ro-bind", "/", "/",
               "--dev", "/dev", "--proc", "/proc", "--tmpfs", "/run", "--tmpfs", "/sys",
               "--ro-bind", directory, "/sys/class/power_supply", "--clearenv",
               "--setenv", "HOME", "/tmp", sys.executable, "-I", "-B",
               Path(__file__).resolve(), "--probe", library.resolve()]
    output = subprocess.check_output(command, text=True, timeout=15)
    state, seconds, percent = expected
    wanted = [(state, seconds if i & 1 else -2, percent if i & 2 else -2) for i in range(4)]
    got = [tuple(map(int, line.split())) for line in output.splitlines()]
    if got != wanted:
        raise AssertionError(f"{library} {label}: expected {wanted}, got {got}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("ported", type=Path)
    parser.add_argument("--engine", type=Path, help="also check a minimal Linux build with power disabled")
    args = parser.parse_args()
    with TemporaryDirectory() as work:
        total = 0
        for label, devices, expected in cases():
            directory = Path(work) / label
            directory.mkdir()
            for index, device in enumerate(devices):
                node = directory / f"node{index}"
                node.mkdir()
                for field, value in device.items():
                    (node / field).write_text(f"{value}\n")
            for library in (args.reference, args.ported):
                compare(directory, library / "libSDL3.so", expected, label)
            if args.engine:
                compare(directory, args.engine / "libSDL3.so", (UNKNOWN, -1, -1), label)
            total += 1
        print(f"Matched {total} Linux power fixtures with four output pointer combinations")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--probe":
        probe(Path(sys.argv[2]))
    else:
        main()
