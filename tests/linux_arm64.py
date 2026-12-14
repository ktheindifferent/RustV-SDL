"""Compare an ARM64 glibc build to SDL 3.4.14 on Linux or under QEMU."""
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


def compare_probes(reference, port, compiler, run):
    def capture(build, name, work):
        exe = work / name
        subprocess.run([*compiler, "-O2", "-std=c11", "-Wall", "-Wextra", "-Werror",
                        "-I", INCLUDE, TEST / f"{name}.c", build / "libSDL3.a",
                        "-lm", "-ldl", "-pthread", "-o", exe], check=True)
        output = run(exe)
        if name == "desktop":
            for mask in ("-all", "-neon", "-arm-simd", "-all,+neon"):
                output += run(exe, "--cpu", mask=mask)
            if len(set(output.splitlines()[-4:])) < 3:
                raise SystemExit("Runner did not propagate the SDL CPU feature masks")
            if len(output.splitlines()) != 17:
                raise SystemExit("Incomplete desktop CPU and PNG output")
        if name == "fallback_math" and len(output) != 33092 * 25 * 8:
            raise SystemExit("Incomplete math output")
        return output

    with TemporaryDirectory() as tmp:
        work = Path(tmp)
        for name in ("desktop", "variadic", "fallback_math", "hash", "platform", "smoke"):
            original, current = (capture(build, name, work) for build in (reference, port))
            if not current or current != original:
                index = next((i for i, pair in enumerate(zip(current, original))
                              if pair[0] != pair[1]), min(len(current), len(original)))
                raise SystemExit(f"{name} differs at byte {index}")
            print(f"Matched ARM64 {name} ({len(current)} bytes)")
        print(capture(port, "native_abi", work).decode().strip())


def automation(reference, port, compiler, run):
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
                raise SystemExit(f"Incomplete ARM64 run for {build}\n{log[-1600:]}")
            total, passed, failed, skipped = map(int, summary[0])
            print(f"{build.name} ARM64 automation finished with {passed} passes, "
                  f"{failed} failures and {skipped} skips")
            # Nine x86-only intrinsic tests are skipped on ARM64. Disabled
            # cases and dummy video account for the other five skips.
            omitted = set(re.findall(r">>> Test '([^']+)': Skipped", log))
            if (total != 376 or passed < 362 or failed or passed + skipped != total
                    or len(omitted) != skipped):
                raise SystemExit("Unexpected results for the ARM64 Linux suites")
            if baseline is not None and omitted != baseline:
                raise SystemExit(f"Different ARM64 skips: {omitted ^ baseline}")
            baseline = omitted


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path, help="matching original SDL build directory")
    parser.add_argument("port", type=Path, help="full direct build for linux-arm64")
    parser.add_argument("--cc", default="aarch64-linux-gnu-gcc", help="target compiler and flags")
    parser.add_argument("--runner", default="qemu-aarch64",
                        help="target interpreter or wrapper, empty for native execution")
    parser.add_argument("--automation", action="store_true", help="also run all 376 SDL tests")
    args = parser.parse_args()
    port = args.port.resolve()
    reference = args.reference.resolve()
    compiler = shlex.split(args.cc)
    runner = shlex.split(args.runner)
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

    check_direct(port / "libSDL3.a", DESKTOP)
    original = exports(reference / "libSDL3.so")
    current = exports(port / "libSDL3.so")
    if len(original) != 1271 or current != original:
        raise SystemExit(f"Export mismatch, missing {original - current}, added {current - original}")
    print("Matched all 1271 versioned ARM64 ELF functions")
    compare_probes(reference, port, compiler, run)
    if args.automation:
        automation(reference, port, compiler, run)


if __name__ == "__main__":
    main()
