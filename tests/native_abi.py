"""Check SDL's public symbol versions, native archive members and numeric API."""
# SPDX-License-Identifier: Zlib
import argparse
from collections import defaultdict
import ctypes as c
import math
import os
import shlex
from pathlib import Path
import random
import re
import subprocess
from tempfile import TemporaryDirectory

from audio import compile_probe
from binding import (DESKTOP, PORT, RUSTV_OBJECTS, bridge_members, check, check_direct,
                     linux_members, overlay_members)


def symbols(library, *options):
    return subprocess.check_output(["nm", *options, library], text=True).splitlines()


def members(archive):
    result = defaultdict(set)
    for line in symbols(archive, "-A", "-g", "--defined-only"):
        _, member, description = line.rsplit(":", 2)
        result[member].add(description.split()[-1])
    return result


def check_link(reference, port, require_rustv=False, direct=False):
    # Include the ELF symbol version and binding in the comparison.
    def exports(directory):
        return {tuple(line.split()[-2:]) for line in
                symbols(directory / "libSDL3.so", "-D", "--defined-only")}

    want, got = exports(reference), exports(port)
    if want != got:
        raise AssertionError(f"missing {want - got}, added {got - want}")
    if direct:
        check_direct(port / "libSDL3.a", DESKTOP)
    else:
        check(port / "libSDL3.a", require_rustv)
    old, new = members(reference / "libSDL3.a"), members(port / "libSDL3.a")
    required = set()
    for name in ("atomic", "spinlock", "guid", "hashtable", "list", "memcpy", "memmove",
                 "memset", "qsort", "stdlib", "strtokr"):
        member = f"SDL_{name}.c.o"
        if member not in old or member in new:
            raise AssertionError(f"unexpected archive membership for {member}")
        required.update(old[member])
    provided = new["rustv_native.o"]
    if required - provided:
        raise AssertionError(f"missing native symbols {required - provided}")

    def check_group(group, member, extra=()):
        expected = set()
        bridges = overlay_members(group)
        for name in linux_members(group) | bridges.keys():
            if name not in old or name in new:
                raise AssertionError(f"unexpected archive membership for {name}")
            expected.update(old[name])
        supplied = new[member].copy()
        # The portable kernels replace the generated blit table and the
        # format-specific yuv2rgb entry points with shared dispatchers.
        mapper = {"ConvertAudio", "SDL_ChannelMapIsBogus", "SDL_ChannelMapIsDefault"}
        if group == "Streams":
            expected.difference_update(mapper)
        if group == "Software":
            sources = (PORT / "cmake/RustVSDL.cmake").read_text()
            for file in re.findall(r'"\$\{SDL3_SOURCE_DIR\}/src/([^"]+\.c)"', sources):
                if "yuv2rgb/" not in file and not file.endswith("SDL_blit_auto.c"):
                    expected.update(old[Path(file).name + ".o"])
            expected.update(mapper)
        for bridge in set(bridges.values()) | bridge_members(group):
            # Only older backends need executable code in variadic adapters.
            # The other translation units only check ABI contracts.
            if group in ("Streams", "Surface"):
                if new[bridge]:
                    raise AssertionError(f"unexpected C implementation in {bridge}")
                continue
            supplied.update(new[bridge])
        expected.update(extra)
        if expected != supplied:
            raise AssertionError(f"{member} missing {expected - supplied}, added {supplied - expected}")
        return len(expected) - len(extra)

    platform = check_group("Linux", "rustv_platform.o")
    math_count = check_group("Math", "rustv_math.o")
    extra = {
        "Video": ("RustV_RenderDebugTextV", "RustV_NextString"),
        "Dynamic": ("RustV_DynamicFormat",),
        "Hid": ("RustV_register_device_error_format", "RustV_register_global_error_format",
                "RustV_v_register_device_error_format", "RustV_v_register_global_error_format"),
        "Io": tuple("RustV_v_SDL_" + name for name in
                    ("IOprintf", "asprintf", "snprintf", "sscanf", "swprintf")),
        "Logging": ("RustV_v_debug_print", "RustV_debug_print", "RustV_v_SDL_SetError",
                    *("RustV_v_SDL_Log" + suffix for suffix in
                      ("", "Critical", "Debug", "Error", "Info", "Message", "Trace", "Verbose", "Warn"))),
        "DBus": ("RustV_NextInt", "RustV_NextPointer",
                 *("RustV_v_SDL_DBus_Call" + name for name in
                   ("Method", "MethodOnConnection", "VoidMethod", "VoidMethodOnConnection"))),
    }
    desktop = sum(check_group(group, f"rustv_{group.lower()}.o", extra.get(group, ()))
                  for group in DESKTOP)
    for line in symbols(port / "libSDL3.a", "-A", "-u"):
        if (line.rsplit(":", 2)[1] in RUSTV_OBJECTS
                and line.split()[-1].startswith(("_R", "_ZN", "rust_"))):
            raise AssertionError(f"unresolved Rust runtime dependency {line}")
    print(f"Matched {len(want)} shared symbols, {len(required)} native, {platform} Linux, "
          f"{math_count} fallback math and {desktop} desktop replacements")


def compare(libraries):
    rng = random.Random(0x3414)
    count = 0

    def test(name, kind, arguments, cases, fraction=False):
        nonlocal count
        functions = [getattr(lib, "SDL_" + name) for lib in libraries]
        for function in functions:
            function.restype = kind
            function.argtypes = arguments

        def call(function, values):
            if fraction:
                whole = kind()
                part = function(*values, c.byref(whole))
                return bytes(kind(part)), bytes(whole)
            return bytes(kind(function(*values)))

        for values in cases:
            left, right = (call(function, values) for function in functions)
            if left != right:
                raise AssertionError(f"SDL_{name}{values}: {left!r} != {right!r}")
            count += 1

    for name in ("abs isalpha isalnum isdigit isxdigit ispunct isupper islower isgraph "
                 "iscntrl isspace isprint isblank toupper tolower").split():
        test(name, c.c_int, [c.c_int], ((i,) for i in range(-1024, 1025)))

    for kind, suffix in [(c.c_double, ""), (c.c_float, "f")]:
        values = [-0.0, 0.0, 1.0, -1.0, -0.5, 0.5, math.pi, 1e-35, -1e-35,
                  1e30, -1e30, math.inf, -math.inf, math.nan]
        values += [rng.uniform(-16, 16) for _ in range(1024)]
        single = [(x,) for x in values]
        pairs = list(zip(values, reversed(values)))
        pairs += [(x, y) for x in values[:14] for y in values[:14]]
        for name in ("acos asin atan ceil cos exp fabs floor log log10 "
                     "round sin sqrt tan trunc").split():
            test(name + suffix, kind, [kind], single)
        for name in ("atan2", "copysign", "fmod", "pow"):
            test(name + suffix, kind, [kind, kind], pairs)
        for name in ("isinf", "isnan"):
            test(name + suffix, c.c_int, [kind], single)
        test("lround" + suffix, c.c_long, [kind], [(x,) for x in values if abs(x) < 1e12])
        test("scalbn" + suffix, kind, [kind, c.c_int],
             [(x, rng.randrange(-1100, 1101)) for x in values])
        test("modf" + suffix, kind, [kind, c.POINTER(kind)], single, True)
    print(f"Matched {count} math and character classification results")


def compare_hash_tables(reference, port):
    with TemporaryDirectory() as temp:
        executable = Path(temp) / "hash"
        traces = [subprocess.check_output([compile_probe(path, executable, "hash.c")], timeout=60)
                  for path in (reference, port)]
        if traces[0] != traces[1]:
            raise AssertionError(f"hash table transcripts differ {traces!r}")
    print("Matched 160,000 hash table operations and verified four concurrent writers")


def compare_devices(reference, port):
    with TemporaryDirectory() as temp:
        for name in ("gpu_formats", "audio_device", "gamepad_hints"):
            probe = Path(temp) / name
            old, new = (subprocess.check_output([compile_probe(path, probe, name + ".c")], timeout=60)
                        for path in (reference, port))
            if not old or old != new:
                raise AssertionError(f"{name} transcript differs")
            print(new.decode().strip())


def compare_fallback_math(reference, port):
    # Binary records contain two operands, a scale exponent and 22 results.
    # Include NaN payloads, infinities and the sign bit of zero.
    with TemporaryDirectory() as temp:
        probe = Path(temp) / "fallback_math"
        left, right = (subprocess.check_output([compile_probe(path, probe, "fallback_math.c")],
                                               timeout=60) for path in (reference, port))
        if len(left) != 33092 * 25 * 8 or len(right) != len(left):
            raise AssertionError("incomplete math transcript")
        if left != right:
            i = next(i for i, (a, b) in enumerate(zip(left, right)) if a != b)
            row, field = divmod(i // 8, 25)
            raise AssertionError(f"fallback math differs at record {row}, field {field}")
    print("Matched all 728,024 fallback math values bit for bit")


def static_probe(headers, directory, source, binary):
    # Direct builds have no C headers. Use the pinned SDL release headers.
    config, = headers.glob("include-config-*/build_config/SDL_build_config.h")
    test = Path(__file__).with_name(source).resolve()
    src = test.parents[1] / "upstream"
    subprocess.run([*shlex.split(os.environ.get("CC", "cc")), "-std=c11", "-O1",
                    "-Wall", "-Wextra", "-Werror", "-I", config.parent,
                    "-I", src / "include", "-I", src / "src", test,
                    directory / "libSDL3.a", "-lm", "-ldl", "-pthread", "-o", binary],
                   check=True)


def compare_controllers(reference, port):
    with TemporaryDirectory() as temp:
        def capture(directory):
            binary = Path(temp) / "controllers"
            static_probe(reference, directory, "controller_types.c", binary)
            return subprocess.check_output([binary], timeout=30).splitlines()

        old, new = capture(reference), capture(port)
        if len(old) != len(new) or len(old) < 1700:
            raise AssertionError(f"controller probe lengths {len(old)}, {len(new)}")
        for i, (expected, got) in enumerate(zip(old, new)):
            if expected != got:
                raise AssertionError(f"controller row {i}: expected {expected!r}, got {got!r}")
        print(f"{len(old)} controller lookups match SDL including names and overrides")


def compare_dynamic(reference, port, direct=False):
    with TemporaryDirectory() as temp:
        def capture(directory):
            binary = Path(temp) / "dynamic"
            static_probe(reference if direct else directory, directory, "dynamic.c", binary)
            env = os.environ.copy()
            env.pop("SDL3_DYNAMIC_API", None)
            provider = str((reference / "libSDL3.so").resolve())
            missing = str(Path(temp) / "missing.so")
            results = []
            for override in (None, provider, missing, f"{missing},{provider}"):
                if override:
                    env["SDL3_DYNAMIC_API"] = override
                use_provider = override and provider in override
                command = [binary, provider] if use_provider else [binary]
                run = subprocess.run(command, capture_output=True, env=env, timeout=30, check=True)
                results.append((run.stdout, run.stderr))
            return results

        old, new = capture(reference), capture(port)
        if old != new:
            raise AssertionError(f"dispatch behavior differs: {old!r}, {new!r}")
        print("Matched 1,270 dispatch slots and 10,161 prefixes, concurrent startup and provider selection")


def compare_cpu_models(reference, port, runner):
    """Vary the actual CPUID and XCR0 results before applying SDL's hint mask."""
    models = ("qemu64", "Opteron_G1", "Nehalem", "Westmere", "SandyBridge",
              "Haswell", "Haswell,-xsave", "EPYC", "Skylake-Server", "max")
    env = dict(os.environ, SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy")
    for name in ("SDL_DYNAMIC_API", "SDL_CPU_FEATURE_MASK", "QEMU_CPU"):
        env.pop(name, None)
    with TemporaryDirectory() as temp:
        probes = [compile_probe(path, Path(temp) / name, "desktop.c")
                  for name, path in (("original", reference), ("port", port))]
        for model in models:
            rows = []
            for probe in probes:
                result = subprocess.run([runner, "-cpu", model, probe, "--cpu"], env=env,
                                        capture_output=True, timeout=30)
                if result.returncode:
                    raise RuntimeError(f"{model} failed for {probe.name}: "
                                       + result.stderr.decode(errors="replace")[-800:])
                rows.append(result.stdout.split())
            if rows[0] != rows[1] or len(rows[0]) != 7 or rows[0][0] != b"CPU":
                raise AssertionError(f"CPU mismatch for {model}: {rows!r}")
            capabilities = rows[0][-1]
            if len(capabilities) != 14 or set(capabilities) - set(b"01"):
                raise AssertionError(f"Invalid feature bits for {model}: {capabilities!r}")
            if model == "Haswell,-xsave" and capabilities[7:10] != b"000":
                raise AssertionError("AVX-family features reported without OS save support")
    print(f"Matched CPU features and SIMD alignment across {len(models)} emulated x86-64 models")


def compare_desktop(reference, port):
    with TemporaryDirectory() as temp:
        def capture(path):
            binary = compile_probe(path, Path(temp) / "desktop", "desktop.c")
            env = dict(os.environ, SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy")
            env.pop("SDL_DYNAMIC_API", None)
            env.pop("SDL_CPU_FEATURE_MASK", None)
            data = subprocess.check_output([binary], env=env, timeout=30)
            for mask in ("-all", "-avx,-avx2,-avx512f", "-sse,-sse2,-sse3,-sse41,-sse42", "-all,+sse2"):
                env["SDL_CPU_FEATURE_MASK"] = mask
                data += subprocess.check_output([binary, "--cpu"], env=env, timeout=15)
            return data.splitlines()

        old, new = capture(reference), capture(port)
        if len(old) != 17 or len(new) != len(old):
            raise AssertionError("incomplete CPU or PNG transcript")
        for original, current in zip(old, new):
            if original != current:
                raise AssertionError(f"desktop expected {original!r}, got {current!r}")
        print("Matched five CPU masks and 12 PNG streams through both loader APIs")


def compare_variadic(reference, port):
    with TemporaryDirectory() as temp:
        probe = Path(temp) / "variadic"
        env = dict(os.environ, SDL_RENDER_DRIVER="software", SDL_VIDEO_DRIVER="dummy",
                   SDL_AUDIO_DRIVER="dummy")
        env.pop("SDL_DYNAMIC_API", None)
        old, new = (subprocess.check_output([compile_probe(path, probe, "variadic.c")],
                                             env=env, timeout=30) for path in (reference, port))
        if not old.startswith(b"Debug text ") or old != new:
            raise AssertionError(f"mismatched formatting results {old!r}, {new!r}")
        print("Matched formatted I/O, errors, nine log routes and debug text pixels")


def compare_protocols(reference, port):
    # Derive the list from the original scanner objects, independently of
    # the RustV generator. The probe checks identity even for cyclic types.
    archive = members(reference / "libSDL3.a")
    names = sorted(symbol.removesuffix("_interface")
                   for member, symbols in archive.items() if member.endswith("-protocol.c.o")
                   for symbol in symbols if re.fullmatch(r"\w+_interface", symbol))
    if len(names) != 91 or len(set(names)) != 91:
        raise AssertionError(f"unexpected Wayland interface list {names}")
    with TemporaryDirectory() as temp:
        directory = Path(temp)
        (directory / "protocols.inc").write_text("".join(f"INTERFACE({name})\n" for name in names))
        binary = directory / "protocols"
        traces = []
        for build in (reference, port):
            subprocess.run([*shlex.split(os.environ.get("CC", "cc")), "-std=c99", "-O2",
                            "-Wall", "-Wextra", "-Werror", "-I", directory,
                            Path(__file__).with_name("protocols.c"), build / "libSDL3.a",
                            "-o", binary], check=True)
            traces.append(subprocess.check_output([binary], text=True, timeout=10).splitlines())
        old, new = traces
        if len(old) != 91 + 442 or len(new) != len(old):
            raise AssertionError(f"incomplete protocol transcript {len(old)} vs {len(new)}")
        for line, (a, b) in enumerate(zip(old, new), 1):
            if a != b:
                raise AssertionError(f"Wayland protocol line {line} expected {a!r}, got {b!r}")
        print("Matched all 91 Wayland interface descriptors and 442 messages")


def compare_wayland_loader(reference, port):
    # Isolate the driver from SDL's real loader so the test controls every
    # missing symbol. Section collection discards unrelated Wayland calls.
    with TemporaryDirectory() as temp:
        def run(path, member):
            obj, exe = Path(temp) / "driver.o", Path(temp) / "loader"
            obj.write_bytes(subprocess.check_output(["ar", "p", path / "libSDL3.a", member]))
            subprocess.run([*shlex.split(os.environ.get("CC", "cc")), "-std=c99", "-O2",
                            "-Wall", "-Wextra", "-Werror", Path(__file__).with_name("wayland.c"),
                            obj, "-Wl,--gc-sections", "-o", exe], check=True)
            return subprocess.check_output([exe], timeout=15).splitlines()

        old = run(reference, "SDL_waylanddyn.c.o")
        new = run(port, "rustv_wayland.o")
        if len(old) != 260 or len(new) != len(old):
            raise AssertionError("incomplete Wayland symbol transcript")
        for original, current in zip(old, new):
            if original != current:
                raise AssertionError(f"Wayland loader expected {original!r}, got {current!r}")
        print("Matched 260 Wayland loader cases across all 129 symbols")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path, help="original SDL build directory")
    parser.add_argument("port", type=Path, help="RustV-SDL build directory containing libSDL3.so")
    parser.add_argument("--require-rustv", action="store_true",
                        help="require the native variadic implementations")
    parser.add_argument("--direct", action="store_true",
                        help="require exactly the 36 RustV objects and no header probes")
    parser.add_argument("--cpu-runner", metavar="QEMU_X86_64",
                        help="add CPUID and OS register-state comparisons using qemu-x86_64")
    args = parser.parse_args()
    os.environ.pop("SDL3_DYNAMIC_API", None)
    check_link(args.reference, args.port, args.require_rustv, args.direct)
    compare_protocols(args.reference, args.port)
    compare_wayland_loader(args.reference, args.port)
    compare_variadic(args.reference, args.port)
    compare_dynamic(args.reference, args.port, args.direct)
    compare_controllers(args.reference, args.port)
    compare_desktop(args.reference, args.port)
    if args.cpu_runner:
        compare_cpu_models(args.reference, args.port, args.cpu_runner)
    compare_hash_tables(args.reference, args.port)
    compare_devices(args.reference, args.port)
    compare_fallback_math(args.reference, args.port)
    compare([c.CDLL(str((path / "libSDL3.so").resolve())) for path in (args.reference, args.port)])


if __name__ == "__main__":
    main()
