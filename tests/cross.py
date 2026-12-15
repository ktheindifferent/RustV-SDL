"""Compare a cross-compiled static SDL with an unchanged build for the same target."""
# SPDX-License-Identifier: Zlib
import argparse
from collections import Counter, defaultdict
from hashlib import sha256
import os
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory

from binding import PORT, linux_members

TEST = Path(__file__).resolve().parent
INCLUDE = PORT.parent / "upstream/include"


def tools(target):
    if target in ("android", "android-x86_64"):
        from android import ndk_tools
        binary = ndk_tools()
        return binary / "llvm-ar", binary / "llvm-nm"
    if target == "wasm":
        # Use the SDK's own LLVM. A host nm may silently skip the wasm members.
        emcc = shutil.which("emcc")
        if not emcc:
            raise SystemExit("Activate the Emscripten SDK first")
        binary = Path(emcc).resolve().parents[1] / "bin"
        return str(binary / "llvm-ar"), str(binary / "llvm-nm")
    return "x86_64-w64-mingw32-ar", "x86_64-w64-mingw32-nm"


def read(archive, ar, nm):
    objects = Counter(subprocess.check_output([ar, "t", archive], text=True).splitlines())
    symbols = defaultdict(set)
    result = subprocess.run([nm, "-A", "-g", "--defined-only", archive], text=True,
                            check=True, capture_output=True)
    for line in result.stdout.splitlines():
        _, member, definition = line.rsplit(":", 2)
        fields = definition.split()
        if len(fields) >= 2 and fields[-2] in {"T", "D", "R", "B"}:
            symbols[member].add(fields[-1])
    return objects, symbols


def wasm_exports(archive, ar):
    tool = Path(ar).with_name("llvm-readobj")
    symbols = subprocess.check_output([tool, "--symbols", archive], text=True)
    return {match[1] for match in re.finditer(
        r"Name: (\w+)\s+Type: FUNCTION \(0x0\)\s+Flags \[ \(\w+\)\s+EXPORTED ", symbols)}


def check_wasm(reference, port, ar, members, before, after):
    expected = Counter("rustv_" + name + ".o" for name in (
        "sdl", "native", "math", "software", "web_threads", "web_services",
        "web_args", "web_runtime",
    ))
    if members != expected:
        raise AssertionError(f"Unexpected Wasm archive. Missing {expected - members}, "
                             f"extra {members - expected}")

    # Include driver tables and internal symbols, even those without an SDL_
    # prefix. The dispatchers replace the generated blit table and YUV routines.
    # The math library uses an infinity constant in place of a global union.
    replaced = {"SDL_GeneratedBlitFuncTable", "inf_union"} | before["yuv_rgb_std.c.o"]
    original = set().union(*before.values())
    current = set().union(*after.values())
    missing = original - current - replaced
    if missing:
        raise AssertionError(f"Missing platform symbols {sorted(missing)}")
    from wasm_segments import check_scripts
    check_scripts(reference, port)
    keep = wasm_exports(reference, ar)
    exported = wasm_exports(port, ar)
    if len(keep) < 17 or exported != keep:
        raise AssertionError(f"Check JavaScript entry points. Missing {keep - exported}, "
                             f"extra {exported - keep}")
    print(f"Verified {len(expected)} RustV objects, {len(original & current)} matching "
          f"global symbols and {len(keep)} JavaScript entry points")


def dll_exports(archive):
    dll = archive.with_name("SDL3.dll")
    table = subprocess.check_output(["x86_64-w64-mingw32-objdump", "-p", dll], text=True)
    # Newer binutils also prints the ordinal base and a hexadecimal hint.
    _, marker, rows = table.partition("[Ordinal/Name Pointer] Table")
    if not marker:
        raise AssertionError(f"Missing DLL export table in {dll}")
    names = re.findall(r"^\s*\[\s*(\d+)\]\s+(?:\+base\[\s*\d+\]\s+[0-9A-Fa-f]+\s+)?"
                       r"([a-zA-Z_]\w*)\s*$", rows, re.M)
    base = re.search(r"^Ordinal Base\s+(\d+)\s*$", table, re.M)
    if not base or not names:
        raise AssertionError(f"Cannot read DLL ordinals in {dll}")
    exports = {name: int(base[1]) + int(offset) for offset, name in names}
    if len(names) != len(exports) or len(set(exports.values())) != len(exports):
        raise AssertionError(f"Duplicate name or ordinal in {dll}")
    return exports


def check_windows(reference, port, members, before, after):
    expected = Counter("rustv_" + name + ".o" for name in (
        "sdl", "native", "math", "software", "dynamic", "win_runtime",
    ))
    if members != expected:
        raise AssertionError(f"Unexpected Win64 archive. Missing {expected - members}, "
                             f"extra {members - expected}")
    original = dll_exports(reference)
    current = dll_exports(port)
    if len(original) != 1271 or current != original:
        missing = original.keys() - current.keys()
        added = current.keys() - original.keys()
        moved = {name for name in original.keys() & current.keys() if original[name] != current[name]}
        raise AssertionError(f"Check Win64 exports. Missing {missing}, extra {added}, "
                             f"changed ordinal {moved}")
    for exported, table in ((original, before["SDL_dynapi.c.obj"]),
                            (current, after["rustv_dynamic.o"])):
        if exported.keys() - table:
            raise AssertionError(f"Missing static entry points {exported.keys() - table}")
    def drivers(symbols):
        return {name for names in symbols.values() for name in names
                if not name.startswith(".") and name.endswith(("Driver", "bootstrap"))}

    previous, active = drivers(before), drivers(after)
    if not previous or active != previous:
        raise AssertionError(f"Check Win64 drivers. Missing {previous - active}, "
                             f"extra {active - previous}")
    print(f"Verified {len(expected)} RustV objects, {len(active)} driver entries "
          f"and {len(current)} DLL exports and ordinals")


def cross_check(target, reference, port, bindings):
    ar, nm = tools(target)
    old, before = read(reference, ar, nm)
    new, after = read(port, ar, nm)
    suffix = ".obj" if target == "windows" else ".o"
    portable = {"rv_" + export for source in (PORT / "src").glob("*.rv")
                for export in re.findall(r"^export fn (\w+)\(", source.read_text(), re.M)}
    if not portable or portable != {name for name in after["rustv_sdl.o"] if name.startswith("rv_")}:
        raise AssertionError("The portable RustV API differs from the source exports")
    excluded = set()
    for module in ("Native", "RustVSDL"):
        manifest = (PORT / f"cmake/{module}.cmake").read_text()
        names = re.findall(r'"\$\{SDL3_SOURCE_DIR\}/src/([^"]+\.c)"', manifest)
        units = {Path(name).name + suffix for name in names}
        if module == "Native":
            native = units
        else:
            software = {Path(name).name + suffix for name in names
                        if "yuv2rgb/" not in name and not name.endswith("SDL_blit_auto.c")}
        excluded.update(units)
    math = {Path(name).stem + suffix for name in linux_members("Math")}
    excluded.update(math)
    overlay = (PORT / "cmake/Overlay.cmake").read_text()
    excluded.update(Path(source).name + suffix for source in
                    re.findall(r'^rustv_source_begin\("?([^\s"]+\.c)', overlay, re.M))
    # The Unix time overlay shares a basename with the Windows driver.
    if target == "windows":
        excluded.discard("SDL_systime.c.obj")
    elif target == "wasm":
        excluded.update(linux_members("WebThreads"))
        excluded.update(linux_members("WebServices"))
    fallbacks = {file.stem + suffix for file in (PORT / "adapter").glob("*.c.in")}
    if fallbacks.intersection(new):
        raise AssertionError(f"Software fallbacks still linked {fallbacks.intersection(new)}")
    if excluded.intersection(new):
        raise AssertionError(f"Replaced C members still present {excluded.intersection(new)}")
    objects = [member for member in new if member.startswith("rustv_") and member.endswith(".o")]
    for member in ("rustv_sdl.o", "rustv_native.o", "rustv_math.o", "rustv_software.o", *objects):
        if new[member] != 1:
            raise AssertionError(f"Expected one {member}, found {new[member]}")

    def check_group(members, expected):
        if members - old.keys():
            raise AssertionError(f"Missing reference members {members - old.keys()}")
        names = {name for unit in members for name in before[unit] if name.startswith("SDL_")}
        missing = names - after[expected]
        if not names or missing:
            raise AssertionError(f"Check {expected}, missing {missing}")
        return len(names)

    if target == "wasm":
        check_wasm(reference, port, ar, new, before, after)
        excluded.update(old)
        check_group(linux_members("WebThreads"), "rustv_web_threads.o")
        check_group(linux_members("WebServices"), "rustv_web_services.o")
    elif target in ("android", "android-x86_64"):
        from android import check_android
        check_android(reference, port, new, before, after, target)
        excluded.update(old)
    else:
        check_windows(reference, port, new, before, after)
        excluded.update(old)
    native_count = check_group(native, "rustv_native.o")
    math_count = check_group(math, "rustv_math.o")
    software_count = check_group(software, "rustv_software.o")
    # The software renderer replaces the generated lookup table and
    # format-specific YUV internals with shared dispatchers.
    def sdl_api(symbols):
        return {name for names in symbols.values() for name in names if name.startswith("SDL_")}

    missing = sdl_api(before) - sdl_api(after) - {"SDL_GeneratedBlitFuncTable"}
    if missing:
        raise AssertionError(f"Missing SDL symbols {missing}")
    print(f"Replaced {len(excluded.intersection(old))} original members, checked "
          f"{len(portable)} portable exports, {native_count} native, {software_count} software "
          f"and {math_count} SDL math entries")

    def digest(path, member):
        return sha256(subprocess.check_output([ar, "p", path, member])).digest()

    for binding in bindings:
        members = Counter(subprocess.check_output([ar, "t", binding], text=True).splitlines())
        for member in objects:
            if members[member] != 1 or digest(port, member) != digest(binding, member):
                raise AssertionError(f"Missing or stale {member} in {binding}")
        if target == "wasm" and any(name.endswith((".c.o", ".cpp.o")) for name in members):
            raise AssertionError(f"Unexpected C or C++ member in {binding}")
        if excluded.intersection(members):
            raise AssertionError(f"Unexpected original C members in {binding}")
        print(f"Matched {len(objects)} RustV objects in {binding.name}")


def compare_descriptions(old, new):
    if not old or old != new or not old.splitlines()[-1].startswith(b"Read 8463 event descriptions"):
        raise AssertionError("Missing or different SDL event descriptions")
    print(new.splitlines()[-1].decode())


def compare_modes(old, new):
    if old != new or b"of 2048 fullscreen requests from 288 modes (" not in new:
        raise AssertionError(f"Display mode selection differs: {old!r} {new!r}")
    print(new.decode().strip())


def compare_virtual(old, new):
    left = old.splitlines()
    right = new.splitlines()
    if not left or left != right:
        raise AssertionError("Virtual gamepad slots, readings or mappings differ")
    count = sum(line.startswith(b"controls ") for line in right)
    if count == 0 and right == [b"No virtual joystick support in this profile"]:
        print(right[0].decode())
    elif count == 192 and right[-1] == b"Read 192 virtual controller layouts":
        print("Matched 192 sparse virtual layouts and their initial and updated readings")
    else:
        raise AssertionError("Incomplete virtual gamepad transcript")


def wasm_probes(reference, port):
    with TemporaryDirectory() as tmp:
        work = Path(tmp)
        dummy = work / "dummy.js"
        dummy.write_text("Module.preRun = [() => { ENV.SDL_VIDEO_DRIVER='dummy'; "
                         "ENV.SDL_AUDIO_DRIVER='dummy'; }];\n")

        # The browser driver checks the Gamepad API when SDL initializes.
        # Node has no window or physical pads. Keep its virtual driver live.
        pads = work / "pads.js"
        pads.write_text(dummy.read_text() +
                        'Object.defineProperty(globalThis, "navigator", { value: { getGamepads: () => [] } });\n'
                        'globalThis.window = { addEventListener() {}, removeEventListener() {} };\n')

        def link(archive, source, name, *, files=False):
            script = work / (name + ".cjs")
            init = pads if source == "virtual_gamepad" else dummy
            flags = ["-sNODERAWFS=1"] if files else ["--pre-js", init]
            subprocess.run(["emcc", "-O1", "-I", INCLUDE, TEST / (source + ".c"), archive,
                            "-sENVIRONMENT=node", "-sASSERTIONS=1", "-sALLOW_MEMORY_GROWTH=1",
                            "-sEXIT_RUNTIME=1", *flags, "-o", script], check=True)
            return script

        for source in ("native_abi", "smoke", "variadic"):
            subprocess.run(["node", link(port, source, source)], check=True, timeout=60)
        for source in ("gpu_formats", "audio_device", "gamepad_hints", "key_hints"):
            for archive, name in ((reference, "stock_" + source), (port, source)):
                subprocess.run(["node", link(archive, source, name)], check=True, timeout=60)
        compare_modes(*(subprocess.check_output(
            ["node", link(archive, "display_modes", name)], timeout=60)
            for archive, name in ((reference, "stock_modes"), (port, "modes"))))
        compare_descriptions(*(subprocess.check_output(
            ["node", link(archive, "event_description", name)], timeout=60)
            for archive, name in ((reference, "stock_events"), (port, "events"))))
        compare_virtual(*(subprocess.check_output(
            ["node", link(archive, "virtual_gamepad", name)], timeout=60)
            for archive, name in ((reference, "stock_virtual"), (port, "virtual"))))
        probes = [(link(archive, "fallback_math", name, files=True), work / name)
                  for name, archive in (("old", reference), ("new", port))]
        # When two different NaNs meet, V8 can propagate a different payload
        # after tier-up. Changing tiers mid-run makes even two runs of SDL
        # itself disagree. Check every bit in each tier independently.
        for mode in ("--liftoff-only", "--no-liftoff"):
            print(f"Comparing Wasm math with node {mode}", flush=True)
            for script, transcript in probes:
                subprocess.run(["node", mode, script, transcript], check=True, timeout=60)
            compare_math(work / "old", work / "new")


def windows_libraries():
    return ["-l" + name for name in (
        "kernel32", "user32", "gdi32", "winmm", "imm32", "ole32", "oleaut32", "version",
        "uuid", "advapi32", "setupapi", "shell32", "dinput8", "stdc++",
    )]


def windows_probes(reference, port, runner):
    # A private working directory holds the program and its binary transcript.
    # The runner may also be a wrapper for a dedicated Wine prefix.
    libraries = windows_libraries()
    with TemporaryDirectory() as tmp:
        work = Path(tmp)

        def run(archive, source, name, *args):
            binary = work / (name + ".exe")
            subprocess.run(["x86_64-w64-mingw32-gcc", "-O1", "-I", INCLUDE, "-DSDL_STATIC_LIB",
                            "-I", INCLUDE.parent / "src",
                            # The probe is a client built against the reference ABI.
                            "-I", reference.parent / "include-config-release/build_config",
                            TEST / (source + ".c"), archive, *libraries, "-o", binary],
                           check=True)
            env = dict(os.environ, SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy")
            if source in ("virtual_gamepad", "event_description", "display_modes", "hid_defaults"):
                return subprocess.check_output([runner, binary], cwd=work, env=env, timeout=180)
            subprocess.run([runner, binary, *args], cwd=work, env=env, check=True, timeout=180)
            if source == "dynamic":
                shutil.copy2(reference.with_name("SDL3.dll"), work / "provider.dll")
                subprocess.run([runner, binary, "provider.dll"], cwd=work, env=env,
                               check=True, timeout=180)

        run(port, "dynamic", "dispatch")
        defined = subprocess.check_output(
            [tools("windows")[1], "-g", "--defined-only", reference], text=True)
        if "SDL_HIDAPI_DriverStadia" in defined:
            expected = run(reference, "hid_defaults", "stock_hid")
            actual = run(port, "hid_defaults", "ported_hid")
            if expected != actual or b"Checked 27 HID driver tables" not in actual:
                raise AssertionError("Windows HID driver defaults or device matches differ")
            print(actual.splitlines()[-1].decode())

        run(port, "native_abi", "abi")
        run(port, "smoke", "renderer")
        run(port, "variadic", "variadic")
        compare_modes(run(reference, "display_modes", "stock_modes"),
                      run(port, "display_modes", "modes"))
        compare_descriptions(run(reference, "event_description", "stock_events"),
                             run(port, "event_description", "events"))
        compare_virtual(run(reference, "virtual_gamepad", "stock_virtual"),
                        run(port, "virtual_gamepad", "virtual"))
        for source in ("gpu_formats", "audio_device", "gamepad_hints", "key_hints"):
            run(reference, source, "stock_" + source)
            run(port, source, source)
        for name, archive in (("old", reference), ("new", port)):
            run(archive, "fallback_math", name, name + ".bin")
        compare_math(work / "old.bin", work / "new.bin")


def compare_math(old, new):
    left, right = old.read_bytes(), new.read_bytes()
    if len(left) != 33092 * 25 * 8 or len(right) != len(left):
        raise AssertionError("Incomplete math transcript")
    if left != right:
        index = next(n for n, (a, b) in enumerate(zip(left, right)) if a != b)
        row, field = divmod(index // 8, 25)
        start = index // 8 * 8
        expected = int.from_bytes(left[start:start + 8], "little")
        actual = int.from_bytes(right[start:start + 8], "little")
        raise AssertionError(f"Fallback math differs at record {row}, field {field}: "
                             f"expected 0x{expected:016x}, got 0x{actual:016x}")
    print("Matched all 728,024 fallback math values bit for bit")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", choices=("wasm", "windows", "android", "android-x86_64"))
    parser.add_argument("reference", type=Path, help="Unmodified static SDL archive")
    parser.add_argument("port", type=Path, help="Ported static SDL archive")
    parser.add_argument("--binding", type=Path, action="append", default=[],
                        help="Also check the copy of SDL linked by sdl3-sys")
    parser.add_argument("--no-run", action="store_true", help="Inspect libraries without executing the probes")
    parser.add_argument("--runner", help="Wine on Windows, qemu-aarch64 on Android arm64, env on Android x86-64")
    args = parser.parse_args()
    if args.target in ("android", "android-x86_64") and args.binding:
        parser.error("The Android Cargo binding loads the shared library. Supply the static archives for comparison.")
    cross_check(args.target, args.reference, args.port, args.binding)
    if not args.no_run and args.target == "wasm":
        wasm_probes(args.reference, args.port)
    elif not args.no_run and args.target in ("android", "android-x86_64"):
        from android import probes
        probes(args.reference, args.port, args.runner, compare_math)
    elif not args.no_run:
        windows_probes(args.reference, args.port, args.runner or "wine")


if __name__ == "__main__":
    main()
