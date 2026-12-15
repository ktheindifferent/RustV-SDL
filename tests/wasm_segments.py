"""Compare Emscripten's embedded scripts and dependencies before the final link."""
# SPDX-License-Identifier: Zlib
from collections import Counter
from hashlib import sha256
import re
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
    # RustV-SDL also reads PointerEvent.pressure for touch contacts. Match
    # that specific change to the generated callback, byte for byte. Pen
    # axes and every other field must still occupy the same slots.
    samples = [key for key in expected if key[0] == b"em_asm"
               and b"SDL3.makePointerEventCStruct = function(" in key[1]]
    if len(samples) != 1 or expected[samples[0]] != 1:
        raise AssertionError("Check the reference canvas pointer callback")
    segment, source = samples[0]
    guard = b"if (ptrtype == 3) { HEAPF32[idx++] = event.pressure;"
    if source.count(guard) != 1:
        raise AssertionError("Check the reference pen pressure slot")
    del expected[samples[0]]
    expected[segment, source.replace(guard, b"HEAPF32[idx++] = event.pressure; if (ptrtype == 3) {")] += 1
    # Check both known upstream global drag callbacks before substituting
    # the window-scoped scripts, including whitespace, from the RustV source.
    drag = {key: count for key, count in expected.items()
            if key[0] == b"em_asm" and b"SDL3.eventHandlerDrop" in key[1]}
    if sorted(sha256(text).hexdigest() for _, text in drag) != sorted([
        "1716409861ab784776db3f250ac6504ba8adfeb8fed9f90cedf1d23f571b7f2b",
        "471969b9fbcd534387a3aab1ee1bf98c4494f296509054e4c42a7cf0bc8fcf83",
    ]) or sum(drag.values()) != 2:
        raise AssertionError("Check the reference drag listeners")
    expected -= Counter(drag)
    path = Path(__file__).resolve().parents[1] / "port/adapter/web_SDL_emscriptenevents.rv"
    scoped = re.findall(rb'drop_script!\(__rustv_em_asm_1[67], r#"(.*?)"#\)',
                        path.read_text().encode(), re.DOTALL)
    if len(scoped) != 2:
        raise AssertionError("Expected two window-scoped drag scripts")
    expected.update((b"em_asm", script) for script in scoped)
    # Verify the six replaced audio programs against SDL before checking
    # the RustV archive. The availability checks and rate query stay exact.
    audio = {
        "fadcabfa2a384c9dd9ceda9b9de39e18a4d769075817727899e9c5a17288c6b5",
        "651b0f845bf7dd79752ff8b5be2cfa25a0f3865d3a2d7143c33ca99a50612a5d",
        "1d51d796f9edd7c404786f4dc27982eb8147f4af109e605ebef0b649eb6208c2",
        "e33896e647e194c6baa20d58249e79e0c1a3a2e2dfad087fc1ebd67fccd3fb86",
        "20fc3387dbe4a29b121144bfc865f6d26c0b0a303d4fc7147aab7f366a2ce06a",
        "ded9a755191817501430fd26730bbcd08ca70ca7b105b183a97cc39b9dc7287c",
    }
    selected = Counter({key: count for key, count in expected.items()
                        if key[0] == b"em_asm" and sha256(key[1]).hexdigest() in audio})
    if len(selected) != 6 or sum(selected.values()) != 6:
        raise AssertionError("Check the reference Web Audio programs")
    expected -= selected
    programs = re.findall(rb'audio_script!\(__rustv_em_asm_[123467], r#"(.*?)"#\)',
                          path.with_name("web_SDL_emscriptenaudio.rv").read_bytes(), re.DOTALL)
    if len(programs) != 6:
        raise AssertionError("Expected six Web Audio programs")
    expected.update((b"em_asm", program) for program in programs)
    # The browser pad replaces the two capability queries with a single
    # bit mask and submits either a dual or a four-motor effect.
    vibration = {
        "58ec36e4aae8279df928fa354bb08e81102839c045c714b66fa1e6538bef3555",
        "53504cf8e8c1bd1a77c92918c6e0d011e360a642aa2ca987dda05d2c91113174",
        "0299b15b88924a0720b4e013b7cfe0322fd5898d28e6951c9af070d27134c13a",
    }
    selected = Counter({key: count for key, count in expected.items()
                        if key[0] == b"em_asm" and b"vibrationActuator" in key[1]})
    if {sha256(text).hexdigest() for _, text in selected} != vibration or sum(selected.values()) != 3:
        raise AssertionError("Check the reference gamepad vibration programs")
    expected -= selected
    programs = re.findall(rb'controller_script!\(__rustv_em_asm_[68], r#"(.*?)"#\)',
                          path.with_name("web_SDL_sysjoystick.rv").read_bytes(), re.DOTALL)
    if len(programs) != 2:
        raise AssertionError("Expected two gamepad vibration programs")
    expected.update((b"em_asm", program) for program in programs)
    # Device-enabled builds also replace five browser camera programs.
    # Keep initialization identical. Check both the stock input and the
    # bytes emitted for each replacement, including callback registrations.
    if any(b"SDLEmscriptenCameraPermissionOutcome" in code for _, code in original):
        camera = {
            "633a1ab20fd601016fbd6eb9e4485c18a45eae23e9c62ca9ac899db7fb1e106e",
            "4cea9284ccde012a51aa4b67efed4df05c5a4e0683dfb2b8f7d91c4a1b61974f",
            "06a78ea61c3d06b5e3295c3777fbb83688855e223b0755eafed65113aa25a6eb",
            "96a31e351e691eee0097a99a338ff3a59cf3b4e5b9fc4a911d0dd1c3afa47f1d",
            "90e3fed9c17fa725680a410fa8b2645e81d50f7ce97db3caaa9b3f09256fdf7f",
        }
        selected = Counter({key: count for key, count in expected.items()
                            if key[0] == b"em_asm" and sha256(key[1]).hexdigest() in camera})
        if len(selected) != 5 or sum(selected.values()) != 5:
            raise AssertionError("Check the reference camera programs")
        expected -= selected
        programs = re.findall(rb'camera_script!\(__rustv_em_asm_[1-5], r#"(.*?)"#\)',
                              path.with_name("web_SDL_camera_emscripten.rv").read_bytes(), re.DOTALL)
        if len(programs) != 5:
            raise AssertionError("Expected five camera programs")
        expected.update((b"em_asm", program) for program in programs)
    if expected != current:
        for diff, label in ((expected - current, "Missing"), (current - expected, "Extra")):
            for (name, text), count in diff.items():
                print(f"{label} {count} {name!r}: {text[:100]!r}")
        raise AssertionError("Emscripten script or library dependency mismatch")
    print(f"Matched {sum(current.values())} embedded scripts and library dependencies")
