#!/usr/bin/env python3
"""Run SDL's Win64 DLL automation and static HID reconstruction tests under Wine."""
# SPDX-License-Identifier: Zlib

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory

from cross import TEST, windows_libraries

COMPILER = "x86_64-w64-mingw32-gcc"


def run(runner, binary, *arguments):
    env = dict(os.environ, SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy")
    result = subprocess.run([runner, binary, *arguments], cwd=binary.parent, env=env,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=540,
                            encoding="utf-8", errors="replace")
    log = re.sub(r"\x1b\[[\d;]*m", "", result.stdout)
    if result.returncode:
        for line in log.splitlines():
            if "Failed" in line or "Error" in line:
                print(line)
        print(log[-2500:])
        raise SystemExit(f"{binary.name} exited with status {result.returncode}")
    return log


def check_reports(work, runner, upstream, build, test_build):
    binary = work / "reports.exe"
    subprocess.run([COMPILER, "-std=c11", "-O1", "-DSDL_STATIC_LIB",
                    "-I", upstream / "include", "-I", upstream / "src",
                    "-I", test_build / "include-config-release/build_config",
                    TEST / "windows_hid.c", build / "libSDL3.a", *windows_libraries(),
                    "-o", binary], check=True)
    data = upstream / "src/hidapi/windows/test/data"
    reports = sorted(data.glob("*.pp_data"))
    if len(reports) != 24:
        raise SystemExit(f"Expected 24 Win64 driver records in {data}")
    arguments = []
    for report in reports:
        for source in (report, data / (report.stem + "_expected.rpt_desc")):
            shutil.copy2(source, work)
            arguments.append(source.name)
    log = run(runner, binary, *arguments)
    if log.count("Reconstructed Report Descriptor matches the expected descriptor") != len(reports):
        raise SystemExit("Incomplete Win64 HID reconstruction test\n" + log[-1400:])
    print(f"Matched all {len(reports)} reconstructed HID report descriptors")


def check_dll(work, runner, upstream, build, test_build):
    binary = work / "testautomation.exe"
    shutil.copy2(build / "SDL3.dll", work)
    sources = sorted((upstream / "test").glob("testautomation*.c"))
    subprocess.run([COMPILER, "-O1", "-I", upstream / "include", "-I", upstream / "test",
                    *sources, test_build / "libSDL3_test.a", build / "libSDL3.dll.a", "-lm",
                    "-o", binary], check=True)
    log = run(runner, binary, "--seed", "RVSDL3414")
    totals = re.findall(r"Run Summary:\s*Total=(\d+) Passed=(\d+) Failed=(\d+) Skipped=(\d+)", log)
    if len(totals) != 1 or "Exit code: 0" not in log:
        raise SystemExit("Incomplete Win64 automation run\n" + log[-1400:])
    total, passed, failed, skipped = map(int, totals[0])
    print(f"Win64 automation finished with {passed} passes, {failed} failures and {skipped} skips")
    if total != 376 or passed < 370 or failed or passed + skipped != total:
        raise SystemExit("Unexpected results for the SDL 3.4.14 Win64 suites")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="tools/cross.sh windows BUILD --all-devices")
    parser.add_argument("--runner", default="wine", help="Wine binary or wrapper")
    parser.add_argument("--only", choices=("dll", "reports"), help="Run just one suite")
    parser.add_argument("--test-build", type=Path,
                        help="separate SDL 3.4.14 build providing libSDL3_test.a and test headers")
    args = parser.parse_args()
    runner = shutil.which(args.runner)
    if not runner:
        parser.error("Specify a Wine executable with --runner")
    build = args.build.resolve()
    test_build = args.test_build.resolve() if args.test_build else build
    if not (test_build / "libSDL3_test.a").is_file():
        parser.error("Build with --all-devices first")
    upstream = Path(os.environ.get("SDL3_SOURCE_DIR", TEST.parent / "upstream")).resolve()
    with TemporaryDirectory() as directory:
        work = Path(directory)
        if args.only != "dll":
            check_reports(work, Path(runner).absolute(), upstream, build, test_build)
        if args.only != "reports":
            check_dll(work, Path(runner).absolute(), upstream, build, test_build)


if __name__ == "__main__":
    main()
