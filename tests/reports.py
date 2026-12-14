"""Compare SDL's HID descriptor parser against the original on Linux or Win64."""
# SPDX-License-Identifier: Zlib
import argparse
import os
from pathlib import Path
import shlex
import shutil
import subprocess
from tempfile import TemporaryDirectory

from cross import TEST, windows_libraries

UPSTREAM = TEST.parent / "upstream"


def samples(work):
    files = sorted((UPSTREAM / "src/hidapi/windows/test/data").glob("*_expected.rpt_desc"))
    if len(files) != 24:
        raise SystemExit("Missing SDL 3.4.14 HID report fixtures")
    with (work / "report_samples.h").open("w") as header:
        for index, file in enumerate(files):
            source = file.relative_to(UPSTREAM / "src")
            print(f'static const Uint8 record{index}[] = {{\n#include "{source}"\n}};', file=header)
        print("static const struct { const Uint8 *data; int count; } samples[] = {", file=header)
        for index in range(len(files)):
            print(f"    {{record{index}, sizeof(record{index})}},", file=header)
        print("};", file=header)


def transcript(work, build, runner, port):
    (config,) = build.glob("include-config-*/build_config")
    if runner:
        command = ["x86_64-w64-mingw32-gcc", "-DSDL_STATIC_LIB"]
        libraries = windows_libraries()
    else:
        command = [*shlex.split(os.environ.get("CC", "cc")), "-D_GNU_SOURCE"]
        libraries = ["-lm", "-ldl", "-pthread"]
    if port:
        command.append("-DPROBE_RUSTV")
    binary = work / ("reports.exe" if runner else "reports")
    subprocess.run([*command, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                    "-I", config, "-I", UPSTREAM / "include", "-I", UPSTREAM / "src",
                    "-I", work, TEST / "reports.c", build / "libSDL3.a", *libraries,
                    "-o", binary], check=True)
    result = subprocess.check_output([*runner, binary], text=True, cwd=work, timeout=150)
    if result.count("fields ") != 536:
        raise SystemExit("Incomplete report transcript")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("port", type=Path)
    parser.add_argument("--runner", help="Use MinGW-w64 and the specified Wine executable")
    args = parser.parse_args()
    runner = []
    if args.runner:
        tool = shutil.which(args.runner)
        if not tool:
            parser.error("Cannot find the Win64 runner")
        runner.append(Path(tool).absolute())
    with TemporaryDirectory() as directory:
        work = Path(directory)
        samples(work)
        left = transcript(work, args.reference, runner, False)
        right = transcript(work, args.port, runner, True)
    if left != right:
        raise SystemExit("Changed report IDs, input usages or bit ranges")
    fields = sum(not line.startswith("fields ") for line in left.splitlines())
    print(f"Matched {fields} fields from 536 reports and checked 198,656 packed values")


if __name__ == "__main__":
    main()
