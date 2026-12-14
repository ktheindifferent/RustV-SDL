"""Check the RustV PipeWire format builders and parser against the installed SPA headers."""
# SPDX-License-Identifier: Zlib
import argparse
import os
from pathlib import Path
import shlex
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", type=Path, help="RustV-SDL build directory containing libSDL3.a")
    args = parser.parse_args()
    native = args.port / "rustv/native"
    with TemporaryDirectory() as temp:
        objects = []
        for name in ("pipewire", "pipevideo"):
            # Enable test-only exports for the actual private implementations.
            # The installed SDL archives keep their original public ABI.
            library = Path(temp) / f"{name}.a"
            obj = Path(temp) / f"{name}.o"
            unit = f"rustv_sdl_{name}"
            subprocess.run([os.environ.get("RUSTC", "rustc"), "--edition=2024", "--cfg", "rv_probe",
                            "--crate-type=staticlib", "--crate-name", unit, "-Cpanic=abort",
                            "-Ccodegen-units=1", "-Clto=fat", "-Copt-level=2", "-Crelocation-model=pic",
                            native / f"{name}.rs", "-o", library], check=True)
            subprocess.run(["cmake", f"-DAR={os.environ.get('AR', 'ar')}", f"-DUNIT={unit}",
                            f"-DARCHIVE={library}", f"-DOBJECT={obj}", "-P",
                            ROOT / "port/cmake/Extract.cmake"], check=True)
            objects.append(obj)
        cflags = subprocess.check_output(["pkg-config", "--cflags", "libspa-0.2"], text=True)
        binary = Path(temp) / "pipewire"
        subprocess.run([*shlex.split(os.environ.get("CC", "cc")), "-std=gnu11", "-O2", "-Wall",
                        "-Wextra", "-Werror", *shlex.split(cflags), ROOT / "tests/pipewire.c",
                        *objects, "-Wl,--gc-sections", "-lm", "-o", binary], check=True)
        subprocess.run([binary], check=True, timeout=30)


if __name__ == "__main__":
    main()
