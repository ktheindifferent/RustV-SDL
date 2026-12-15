"""Compare Linux HID device selection and simulated input with upstream SDL."""
# SPDX-License-Identifier: Zlib
import argparse
import os
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory


def compare(test, hook_count, rows, summary):
    parser = argparse.ArgumentParser(description=summary)
    parser.add_argument("reference", type=Path, help="upstream Linux build directory")
    parser.add_argument("build", type=Path, help="full Linux RustV build directory")
    parser.add_argument("--compiler", default=os.getenv("RUSTV_COMPILER", "rustv1"))
    parser.add_argument("--backend", default=os.getenv("RUSTV_NATIVE_RUSTC", "rustc"))
    parser.add_argument("--valgrind", action="store_true")
    args = parser.parse_args()
    hooks = sorted(set(re.findall(r"__wrap_(SDL_[A-Za-z_]+)", test.read_text())))
    assert len(hooks) == hook_count, hooks
    with TemporaryDirectory(prefix="rustv-sdl-hid-") as temp:
        folder = Path(temp)
        adapter = test.parents[1] / "port/adapter"
        code = folder / (test.stem + '.rs')
        for source in (test, adapter / "controllers_layout.rv", adapter / "SDL_hidapi_layout.rv"):
            with (folder / (source.stem + ".rs")).open("wb") as output:
                subprocess.run([args.compiler, "project", "lower", source], stdout=output, check=True)
        clean = {"PATH": os.environ["PATH"], "HOME": temp, "LANG": "C"}
        traces = []
        for name, build in [("reference", args.reference), ("port", args.build)]:
            app = folder / name
            subprocess.run([args.backend, "--edition=2024", "-O", "-g", code, "-o", app,
                            *[f"-Clink-arg=-Wl,--wrap={symbol}" for symbol in hooks],
                            f"-Clink-arg={build.resolve() / 'libSDL3.a'}", "-Clink-arg=-lm",
                            "-Clink-arg=-ldl", "-Clink-arg=-pthread"], check=True)
            cmd = [app]
            if args.valgrind and name == "port":
                cmd = ["valgrind", "--leak-check=full", "--error-exitcode=7",
                       "--errors-for-leak-kinds=definite,possible", app]
            trace = subprocess.check_output(cmd, cwd=temp, env=clean, timeout=600).splitlines()
            assert len(trace) == rows, trace[-12:]
            traces.append(trace)
        for index, (expected, actual) in enumerate(zip(*traces)):
            if expected != actual:
                raise AssertionError(f"case {index}: {expected[:200]!r} != {actual[:200]!r}")
    print(summary)


if __name__ == "__main__":
    compare(Path(__file__).with_suffix(".rv"), 6, 28 + 16384,
            "28 driver tables, 87360 device probes and 16384 simulated HID reports matched upstream")
