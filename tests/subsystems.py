"""Compare Linux SDL subsystem transitions with upstream without opening devices."""
# SPDX-License-Identifier: Zlib
import argparse
import os
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory

TEST = Path(__file__).with_suffix(".rv")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path, help="upstream Linux build directory")
    parser.add_argument("build", type=Path, help="full Linux RustV build directory")
    parser.add_argument("--compiler", default=os.getenv("RUSTV_COMPILER", "rustv1"))
    parser.add_argument("--backend", default=os.getenv("RUSTV_NATIVE_RUSTC", "rustc"))
    parser.add_argument("--valgrind", action="store_true")
    args = parser.parse_args()
    hooks = sorted(set(re.findall(r"__wrap_(SDL_[A-Za-z]+)", TEST.read_text())))
    assert len(hooks) == 15
    with TemporaryDirectory(prefix="rustv-sdl-subsystems-") as temp:
        folder = Path(temp)
        code = folder / "subsystems.rs"
        with code.open("wb") as output:
            subprocess.run([args.compiler, "project", "lower", TEST], stdout=output, check=True)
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
            assert len(trace) == 3073, len(trace)
            traces.append(trace)
        for index, (expected, actual) in enumerate(zip(*traces)):
            if expected != actual:
                raise AssertionError(f"case {index}: {expected!r} != {actual!r}")
    print("3072 subsystem transitions and forced shutdown matched upstream")


if __name__ == "__main__":
    main()
