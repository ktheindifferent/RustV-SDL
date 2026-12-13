"""Build the SDK slice version and compare it with the same port's native object."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compiler", type=Path, help="the rustv1 compiler used by CMake")
    parser.add_argument("port", type=Path, help="the directory containing rustv/rustv_sdl.o")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as tmp:
        slices = Path(tmp) / "frames.rs"
        exe = Path(tmp) / "frames"
        obj = args.port.resolve() / "rustv/rustv_sdl.o"
        subprocess.run([args.compiler.resolve(), "emit-sync", "--slices",
                        *sorted((root / "port/src").glob("*.rv")), "-o", slices], check=True)
        subprocess.run(["rustc", "--edition=2021", "-C", "opt-level=1", root / "tests/frame.rs",
                        "-C", f"link-arg={obj}", "-o", exe], check=True,
                       env={**os.environ, "RUSTV_SLICES": str(slices)})
        subprocess.run([exe], check=True, timeout=180)


if __name__ == "__main__":
    main()
