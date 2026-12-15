#!/usr/bin/env python3
"""Check SDL's 64-bit Android libraries and run headless Bionic automation."""
# SPDX-License-Identifier: Zlib
import argparse
from collections import Counter
import os
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory

TEST = Path(__file__).resolve().parent
SOURCE = Path(os.environ.get("SDL3_SOURCE_DIR", TEST.parent / "upstream")).resolve()


def architecture(library):
    """Check the actual ELF before linking probes, including in --no-run mode."""
    with Path(library).open("rb") as file:
        elf = file.read(20)
    if len(elf) == 20 and elf[:6] == b"\x7fELF\x02\x01":
        machine = int.from_bytes(elf[18:20], "little")
        if machine in (62, 183):
            return {62: "x86_64", 183: "aarch64"}[machine]
    raise SystemExit(f"Expected a 64-bit Android x86_64 or arm64 ELF at {library}")


def ndk_tools():
    root = os.getenv("ANDROID_NDK_HOME") or os.getenv("ANDROID_NDK_ROOT")
    if root:
        binary = Path(root).resolve() / "toolchains/llvm/prebuilt/linux-x86_64/bin"
        if (binary / "llvm-readelf").is_file():
            return binary
    raise SystemExit("Set ANDROID_NDK_HOME to an Android NDK for Linux x86-64")


def compiler(library):
    arch = architecture(library)
    cc = ndk_tools() / f"{arch}-linux-android21-clang"
    if not cc.is_file():
        raise SystemExit(f"Missing NDK API 21 compiler {cc}")
    return cc


def runner_path(library, requested):
    # Static Bionic executables use the host Linux kernel or QEMU user mode.
    default = "env" if architecture(library) == "x86_64" else "qemu-aarch64"
    executable = shutil.which(requested or default)
    if not executable:
        raise SystemExit(f"Supply {requested or default} with --runner or choose --no-run")
    return Path(executable).absolute()


def interface(library):
    tools = ndk_tools()
    headers = subprocess.check_output(
        [tools / "llvm-readelf", "--program-headers", "--wide", library], text=True)
    loads = [line.split() for line in headers.splitlines() if line.lstrip().startswith("LOAD ")]
    if not loads or any(int(row[-1], 0) < 16384 or
                        (int(row[1], 0) - int(row[2], 0)) % 16384 for row in loads):
        raise AssertionError(f"Expected 16 KiB aligned LOAD segments in {library}")
    listing = subprocess.check_output(
        [tools / "llvm-nm", "-D", "--defined-only", library], text=True)
    exports = {(row.split()[-2], row.split()[-1]) for row in listing.splitlines() if row.strip()}
    dynamic = subprocess.check_output([tools / "llvm-readelf", "-d", library], text=True)
    dependencies = set(re.findall(r"\((?:NEEDED|SONAME)\)[^\n]+\[([^\]]+)\]", dynamic))
    return exports, dependencies


def check_android(reference, port, members, before, after, target):
    expected_arch = "x86_64" if target == "android-x86_64" else "aarch64"
    for library in (reference, port):
        if architecture(library.with_name("libSDL3.so")) != expected_arch:
            raise AssertionError(f"Expected {expected_arch} for {target} beside {library}")
    units = ("sdl", "native", "software", "math", "android_args", "android_runtime")
    expected = Counter(f"rustv_{unit}.o" for unit in units)
    if members != expected:
        raise AssertionError(f"Android objects missing {expected - members}, extra {members - expected}")
    # Bionic's private libm helpers have different signatures from SDL's
    # fdlibm routines. A static executable must never bind them to SDL.
    unexpected = {name for name in after["rustv_math.o"] if not name.startswith("SDL_uclibc_")}
    if unexpected:
        raise AssertionError(f"Android math symbols leaked into static link: {unexpected}")
    original, libraries = interface(reference.with_name("libSDL3.so"))
    current, linked = interface(port.with_name("libSDL3.so"))
    if len(original) != 1270 or original != current:
        raise AssertionError(f"Android exports missing {original - current}, extra {current - original}")
    if not any(name.startswith("JNI_OnLoad@@") for kind, name in current if kind == "T"):
        raise AssertionError("Missing versioned JNI loader")
    if not libraries or linked != libraries:
        raise AssertionError(f"Android dependencies missing {libraries - linked}, extra {linked - libraries}")

    def drivers(objects):
        return {name for values in objects.values() for name in values
                if name.startswith(("Java_", "PLATFORM_hid_", "HIDDeviceManager_"))
                or name.endswith(("Driver", "bootstrap"))}

    old, new = drivers(before), drivers(after)
    if not old or old != new:
        raise AssertionError(f"Android drivers missing {old - new}, extra {new - old}")
    print(f"Verified six RustV objects, {len(new)} driver and JNI entries, "
          f"{len(current)} versioned exports and {len(linked) - 1} shared dependencies")


def platform_objects(work, library):
    """Link static Bionic tests without a JVM or an Android window server.

    Android system DSOs in the NDK are link-time imports. Supply only the
    log sink, interface identifiers and an empty APK asset directory.
    Access to real display, sensor and audio services traps in the test executable.
    """
    tools = ndk_tools()
    listing = subprocess.check_output(
        [tools / "llvm-nm", "-D", "--undefined-only", library], text=True)
    imports = {line.split()[-1].split("@")[0] for line in listing.splitlines() if line.strip()}
    source = work / "platform.c"
    with source.open("w") as out:
        print('#include <android/log.h>', file=out)
        print('int __android_log_print(int n, const char *tag, const char *fmt, ...) { return 1; }',
              file=out)
        print('int __android_log_write(int n, const char *tag, const char *msg) { return 1; }',
              file=out)
        for name in sorted(imports):
            if not re.fullmatch(r"[A-Za-z_]\w*", name):
                continue
            if name in ("AAssetManager_fromJava", "AAssetManager_open"):
                continue  # Empty test APK in android_startup.c.
            if name.startswith("SL_IID_"):
                print(f"const void *{name} = &{name};", file=out)
            elif name.startswith(("AAsset", "ALooper_", "ANativeWindow_", "ASensor", "gl", "slCreate")):
                print(f"void {name}(void) {{ __builtin_trap(); }}", file=out)
    # Static arm64 Bionic needs a TLS segment aligned to at least 64 bytes.
    tls = work / "alignment.S"
    tls.write_text('.section .tbss,"awT",@nobits\n.balign 64\n.zero 1\n')
    sources = (tls, source, TEST / "android_startup.c")
    objects = []
    for path in sources:
        target = work / (path.stem + ".o")
        subprocess.run([compiler(library), "-O1", "-DSDL_STATIC_LIB",
                        "-DPRINT_JNI", "-I", SOURCE / "include", "-c", path, "-o", target],
                       check=True)
        objects.append(target)
    return objects


def run(work, runner, executable, *arguments, timeout=150):
    env = dict(os.environ, SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy",
               SDL_RENDER_DRIVER="software", HOME=str(work), TMPDIR=str(work))
    result = subprocess.run([runner, executable, *arguments], cwd=work, env=env, timeout=timeout,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                            errors="replace")
    if result.returncode:
        raise SystemExit(f"{executable.name} failed with {result.returncode}\n{result.stdout[-900:]}")
    return result.stdout


def probes(reference, port, runner, compare_math):
    library = reference.with_name("libSDL3.so")
    runner = runner_path(library, runner)
    cc = compiler(library)
    with TemporaryDirectory() as directory:
        work = Path(directory)
        objects = platform_objects(work, reference.with_name("libSDL3.so"))
        checks = ["native_abi", "smoke", "variadic", "android_files", "desktop",
                  "gpu_formats", "audio_device", "gamepad_hints", "key_hints",
                  "virtual_gamepad", "event_description", "display_modes", "fallback_math"]
        defined = subprocess.check_output(
            [ndk_tools() / "llvm-nm", "-g", "--defined-only", reference], text=True)
        if "SDL_HIDAPI_DriverStadia" in defined:
            checks.append("hid_defaults")
        if "PLATFORM_hid_open_path" in defined:
            checks.extend(("android_hid", "android_power"))
        for name in checks:
            transcript = []
            for archive, label in ((reference, "original"), (port, "ported")):
                binary = work / (label + "-" + name)
                # The reference HID driver uses the NDK C++ runtime.
                extra = ["-lc++_static", "-lc++abi"] if label == "original" else []
                if name == "hid_defaults":
                    extra += ["-I", SOURCE / "src",
                              "-I", reference.parent / "include-config-release/build_config"]
                if name == "android_hid":
                    extra += ["-Wl,--wrap=__system_property_get", "-I", SOURCE / "src/hidapi/hidapi"]
                    if label == "ported":
                        extra += ["-DTEST_RUSTV"]
                subprocess.run([cc, "-O1", "-static", "-DSDL_STATIC_LIB", "-I", SOURCE / "include",
                                TEST / (name + ".c"), *objects, archive, *extra, "-ldl", "-lm",
                                "-o", binary], check=True)
                arguments = [label + ".bin"] if name == "fallback_math" else []
                transcript.append(run(work, runner, binary, *arguments))
            if transcript[0] != transcript[1]:
                raise SystemExit(f"Android registration, callback or output mismatch in {name}")
            if "version 3.4.14 classes 5 registrations 67 callbacks 41" not in transcript[1]:
                raise SystemExit(f"Incomplete JNI registration in {name}")
            if name == "hid_defaults" and "Checked 27 HID driver tables" not in transcript[1]:
                raise SystemExit("Incomplete Android HID driver comparison")
            if name != "fallback_math":
                print(transcript[1].splitlines()[-1])
        print(f"Matched 67 native methods and 41 callback lookups on Android {architecture(library)}")
        compare_math(work / "original.bin", work / "ported.bin")

        # These probes assert intentional fixes to Android's wait loop and
        # EGL handling. Test them only against the RustV library.
        for name in ("android_callbacks", "android_egl"):
            binary = work / name
            subprocess.run([cc, "-O1", "-static", "-DSDL_STATIC_LIB", "-I", SOURCE / "include",
                            "-I", SOURCE / "include/build_config", "-I", SOURCE / "src",
                            TEST / (name + ".c"), *objects, port, "-ldl", "-lm",
                            "-o", binary], check=True)
            print(run(work, runner, binary, timeout=30).splitlines()[-1])


def automation(build, runner, reference, test_build):
    """Exercise the same 376 cases as the desktop builds without an Android display."""
    library = build / "libSDL3.so"
    cc = compiler(library)
    with TemporaryDirectory() as directory:
        work = Path(directory)
        binary = work / "testautomation"
        objects = platform_objects(work, build / "libSDL3.so")
        sources = sorted((SOURCE / "test").glob("testautomation*.c"))
        # Upstream SDL shares private range-reduction names with the NDK's
        # static libm. Give Bionic priority only for the unmodified control.
        # The RustV build must work with the usual SDL-first library order.
        first = ["-lm"] if reference else []
        runtime = ["-lc++_static", "-lc++abi"] if reference else []
        subprocess.run([cc, "-O1", "-static", "-DSDL_STATIC_LIB", "-DSDL_MAIN_HANDLED",
                        "-I", SOURCE / "include", "-I", SOURCE / "test", *sources, *objects,
                        test_build / "libSDL3_test.a", *first, build / "libSDL3.a", *runtime,
                        "-ldl", "-lm", "-o", binary], cwd=work, check=True)
        output = run(work, runner, binary, "--seed", "RVSDL3414", timeout=1800)
        clean = re.sub(r"\x1b\[[\d;]*m", "", output)
        totals = re.findall(r"Run Summary: Total=(\d+) Passed=(\d+) Failed=(\d+) Skipped=(\d+)", clean)
        if len(totals) != 1:
            raise SystemExit("Missing Android automation summary\n" + clean[-1300:])
        total, passed, failed, skipped = map(int, totals[0])
        print(f"Android {architecture(library)} automation finished with {passed} passes, {failed} failures "
              f"and {skipped} skips")
        if total != 376 or passed < 362 or failed or passed + skipped != total:
            raise SystemExit("Unexpected results for the SDL 3.4.14 Android suites")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="tools/cross.sh android BUILD --all-devices")
    parser.add_argument("--runner", help="Defaults to qemu-aarch64 on arm64, env on x86-64")
    parser.add_argument("--reference", action="store_true", help="Test the unmodified SDL build")
    parser.add_argument("--test-build", type=Path,
                        help="separate SDL 3.4.14 build providing libSDL3_test.a and test headers")
    args = parser.parse_args()
    build = args.build.resolve()
    test_build = args.test_build.resolve() if args.test_build else build
    if not (test_build / "libSDL3_test.a").is_file():
        parser.error("Build with --all-devices first")
    members = subprocess.check_output([ndk_tools() / "llvm-ar", "t", build / "libSDL3.a"],
                                      text=True).splitlines()
    if ("rustv_android_runtime.o" in members) == args.reference:
        parser.error("Use --reference only with an unmodified SDL archive")
    runner = runner_path(build / "libSDL3.so", args.runner)
    automation(build, runner, args.reference, test_build)


if __name__ == "__main__":
    main()
