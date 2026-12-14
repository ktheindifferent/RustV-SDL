"""Build the SDK slice version and compare it with the same port's native object."""
import argparse
from pathlib import Path
import subprocess
import tempfile

from slice_probe import build_slice_probe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compiler", type=Path, help="the rustv1 compiler used by CMake")
    parser.add_argument("port", type=Path, help="the directory containing rustv/rustv_sdl.o")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "frames"
        build_slice_probe(args.compiler, "frame", exe, link=args.port.resolve() / "rustv/rustv_sdl.o")
        subprocess.run([exe], check=True, timeout=180)


if __name__ == "__main__":
    main()
