"""Compare an ARM64 or RV64GC glibc build to SDL 3.4.14 on Linux or under QEMU."""
# SPDX-License-Identifier: Zlib
import argparse
from pathlib import Path
import os
import re
import shlex
import shutil
import subprocess
from tempfile import TemporaryDirectory

from binding import DESKTOP, check_direct

TEST = Path(__file__).resolve().parent
INCLUDE = TEST.parent / "upstream/include"


def exports(library):
    output = subprocess.check_output(["nm", "-D", "--defined-only", library], text=True)
    return {name for kind, name in (line.split()[-2:] for line in output.splitlines())
            if kind in ("T", "W")}


def machine(library):
    with library.open("rb") as stream:
        header = stream.read(64)
    if len(header) != 64 or header[:6] != b"\x7fELF\x02\x01":
        raise SystemExit(f"Expected a little-endian ELF64 library at {library}")
    arch = int.from_bytes(header[18:20], "little")
    if arch == 183:
        return "ARM64"
    if arch == 243 and (int.from_bytes(header[48:52], "little") & 6) == 4:
        return "RV64GC"
    raise SystemExit(f"Expected AArch64 or RISC-V LP64D at {library}")


def compare_probes(reference, port, compiler, run, arch):
    def capture(build, name, work):
        exe = work / name
        subprocess.run([*compiler, "-O2", "-std=c11", "-Wall", "-Wextra", "-Werror",
                        "-I", INCLUDE, TEST / f"{name}.c", build / "libSDL3.a",
                        "-lm", "-ldl", "-pthread", "-o", exe], check=True)
        output = run(exe)
        if name == "desktop":
            for mask in ("-all", "-neon", "-arm-simd", "-all,+neon"):
                output += run(exe, "--cpu", mask=mask)
            if arch == "ARM64" and len(set(output.splitlines()[-4:])) < 3:
                raise SystemExit("Runner did not propagate the SDL CPU feature masks")
            if arch == "RV64GC" and len(set(output.splitlines()[-4:])) != 1:
                raise SystemExit("An ARM feature mask changed RISC-V capabilities")
            if len(output.splitlines()) != 17:
                raise SystemExit("Incomplete desktop CPU and PNG output")
        if name == "fallback_math" and len(output) != 33092 * 25 * 8:
            raise SystemExit("Incomplete math output")
        return output

    with TemporaryDirectory() as tmp:
        work = Path(tmp)
        for name in ("desktop", "variadic", "fallback_math", "hash", "platform", "smoke",
                     "gpu_formats", "audio_device", "gamepad_hints", "key_hints", "virtual_gamepad",
                     "event_description", "display_modes"):
            original, current = (capture(build, name, work) for build in (reference, port))
            if not current or current != original:
                index = next((i for i, pair in enumerate(zip(current, original))
                              if pair[0] != pair[1]), min(len(current), len(original)))
                raise SystemExit(f"{name} differs at byte {index}")
            print(f"Matched {arch} {name} ({len(current)} bytes)")
        print(capture(port, "native_abi", work).decode().strip())


def check_runtime(reference, port, compiler, run, arch):
    # Test the dynamic loaders first. In particular, an absent UTF-16
    # converter can cause a null dereference inside the upstream suite.
    with TemporaryDirectory() as tmp:
        work = Path(tmp)
        binary = work / "linux_runtime"
        subprocess.run([*compiler, "-O2", "-std=c11", "-Wall", "-Wextra", "-Werror",
                        "-I", INCLUDE, TEST / "linux_runtime.c", "-L", port, "-lSDL3",
                        "-Wl,-rpath,$ORIGIN", "-o", binary], check=True)
        for build in (reference, port):
            shutil.copyfile(build / "libSDL3.so.0", work / "libSDL3.so.0")
            print(f"Checking {arch} UTF-16 conversion and haptic startup with {build}")
            run(binary, stderr=subprocess.STDOUT)


def automation(reference, port, compiler, run, arch):
    # Build a single client with an adjacent shared library. In particular
    # this executable cannot inherit an absolute RPATH from a stock build.
    with TemporaryDirectory() as tmp:
        work = Path(tmp)
        binary = work / "testautomation"
        sources = sorted((TEST.parent / "upstream/test").glob("testautomation*.c"))
        subprocess.run([*compiler, "-O2", "-I", INCLUDE, *sources,
                        reference / "libSDL3_test.a", "-L", port, "-lSDL3", "-lm",
                        "-Wl,-rpath,$ORIGIN", "-o", binary], check=True)
        baseline = None
        for build in (reference, port):
            shutil.copyfile(build / "libSDL3.so.0", work / "libSDL3.so.0")
            output = run(binary, "--seed", "RVSDL3414", timeout=1800, stderr=subprocess.STDOUT)
            log = re.sub(rb"\x1b\[[\d;]*m", b"", output).decode(errors="replace")
            summary = re.findall(r"Run Summary:\s*Total=(\d+) Passed=(\d+) Failed=(\d+) Skipped=(\d+)", log)
            if len(summary) != 1 or "Exit code: 0" not in log:
                raise SystemExit(f"Incomplete {arch} run for {build}\n{log[-1600:]}")
            total, passed, failed, skipped = map(int, summary[0])
            print(f"{build.name} {arch} automation finished with {passed} passes, "
                  f"{failed} failures and {skipped} skips")
            # Disabled cases, dummy video and unavailable CPU intrinsics
            # account for the baseline skips. Verify each test name too.
            omitted = set(re.findall(r">>> Test '([^']+)': Skipped", log))
            if (total != 376 or passed < 362 or failed
                    or passed + skipped != total
                    or len(omitted) != skipped):
                raise SystemExit(f"Unexpected results for the {arch} Linux suites")
            if baseline is not None and omitted != baseline:
                raise SystemExit(f"Different {arch} skips: {omitted ^ baseline}")
            baseline = omitted


def main(expected_arch=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path, help="matching original SDL build directory")
    parser.add_argument("port", type=Path, help="full direct build for linux-arm64 or linux-riscv64")
    parser.add_argument("--cc", help="target compiler and flags")
    parser.add_argument("--runner", help="target interpreter or wrapper, empty for native execution")
    checks = parser.add_mutually_exclusive_group()
    checks.add_argument("--runtime-only", action="store_true",
                        help="only check UTF-16 conversion and haptic startup with both shared libraries")
    checks.add_argument("--automation", action="store_true", help="also run all 376 SDL tests")
    args = parser.parse_args()
    port = args.port.resolve()
    reference = args.reference.resolve()
    arch = machine(port / "libSDL3.so")
    if expected_arch and arch != expected_arch:
        parser.error(f"Expected {expected_arch} library")
    if machine(reference / "libSDL3.so") != arch:
        parser.error("The SDL builds use different architectures")
    prefix = "aarch64" if arch == "ARM64" else "riscv64"
    compiler = shlex.split(args.cc or f"{prefix}-linux-gnu-gcc")
    runner = shlex.split(args.runner if args.runner is not None else f"qemu-{prefix}")
    env = dict(os.environ, SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy",
               SDL_RENDER_DRIVER="software")
    for key in ("SDL_DYNAMIC_API", "SDL_CPU_FEATURE_MASK", "LD_PRELOAD", "LD_LIBRARY_PATH"):
        env.pop(key, None)
    if runner:
        env.setdefault("RUSTV_SDL_TEST_EMULATOR", shutil.which(runner[0]) or runner[0])
    else:
        env.pop("RUSTV_SDL_TEST_EMULATOR", None)

    def run(exe, *argv, timeout=240, mask=None, stderr=None):
        local = env if mask is None else dict(env, SDL_CPU_FEATURE_MASK=mask)
        result = subprocess.run([*runner, exe, *argv], env=local, cwd=exe.parent, timeout=timeout,
                                stdout=subprocess.PIPE, stderr=stderr)
        if result.returncode:
            raise SystemExit(f"{exe.name} exited with {result.returncode}\n"
                             + result.stdout[-1800:].decode(errors="replace"))
        return result.stdout

    if args.automation or args.runtime_only:
        check_runtime(reference, port, compiler, run, arch)
        if args.runtime_only:
            return
    check_direct(port / "libSDL3.a", DESKTOP)
    original = exports(reference / "libSDL3.so")
    current = exports(port / "libSDL3.so")
    if len(original) != 1271 or current != original:
        raise SystemExit(f"Export mismatch, missing {original - current}, added {current - original}")
    print(f"Matched all 1271 versioned {arch} ELF functions")
    compare_probes(reference, port, compiler, run, arch)
    if args.automation:
        automation(reference, port, compiler, run, arch)


if __name__ == "__main__":
    main()
