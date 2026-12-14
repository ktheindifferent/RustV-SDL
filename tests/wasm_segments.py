"""Compare Emscripten's embedded scripts and dependencies before the final link."""
# SPDX-License-Identifier: Zlib
from collections import Counter
from io import BytesIO
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "port/cmake"))
from wasm_exports import read, string, uint


def objects(archive):
    # emar writes a regular ar archive. Ignore its symbol and filename tables.
    with archive.open("rb") as stream:
        if read(stream, 8) != b"!<arch>\n":
            raise ValueError("Expected an emar archive")
        while header := stream.read(60):
            if header[58:] != b"\x60\n":
                raise ValueError("Invalid archive member")
            size = int(header[48:58])
            body = read(stream, size)
            if size % 2:
                read(stream, 1)
            if body.startswith(b"\0asm\1\0\0\0"):
                yield BytesIO(body[8:])


def segment_names(section):
    if uint(section) != 2:
        raise ValueError("Expected version 2 of the Wasm linking section")
    while kind := section.read(1):
        payload = BytesIO(string(section))
        if kind == b"\x05":
            for _ in range(uint(payload)):
                yield string(payload)
                uint(payload)  # alignment
                uint(payload)  # flags


def segment_data(section):
    for _ in range(uint(section)):
        flags = uint(section)
        if flags == 2:
            uint(section)  # memory index
        if flags in (0, 2):
            if read(section, 1) != b"\x41":
                raise ValueError("Expected a constant segment offset")
            uint(section)
            if read(section, 1) != b"\x0b":
                raise ValueError("Unterminated segment offset")
        elif flags != 1:
            raise ValueError(f"Unknown segment flags {flags}")
        yield string(section)


def scripts(archive):
    # A single C segment can contain many strings, whereas the Rust backend
    # typically emits a separate segment for each static. Order is irrelevant.
    for obj in objects(archive):
        names, values = [], []
        while tag := obj.read(1):
            section = BytesIO(string(obj))
            if tag == b"\0" and string(section) == b"linking":
                names = list(segment_names(section))
            elif tag == b"\x0b":
                values = list(segment_data(section))
        if len(names) != len(values):
            raise ValueError("Mismatch between linking metadata and Wasm data")
        for name, value in zip(names, values):
            if name in (b"em_asm", b"em_lib_deps"):
                for text in value.split(b"\0"):
                    if text:
                        yield name, text


def check_scripts(reference, port):
    original, current = Counter(scripts(reference)), Counter(scripts(port))
    # SDL_dummyaudio.rv uses emscripten_set_interval and clear_interval
    # directly, replacing the original three snippets of JavaScript.
    timers = Counter({key: count for key, count in original.items()
                      if key[0] == b"em_asm" and b"Module['SDL3'].dummy_audio" in key[1]})
    if sum(timers.values()) != 3:
        raise AssertionError("Check the reference dummy audio driver")
    expected = original - timers
    if expected != current:
        for diff, label in ((expected - current, "Missing"), (current - expected, "Extra")):
            for (name, text), count in diff.items():
                print(f"{label} {count} {name!r}: {text[:100]!r}")
        raise AssertionError("Emscripten script or library dependency mismatch")
    print(f"Matched {sum(current.values())} embedded scripts and library dependencies")
