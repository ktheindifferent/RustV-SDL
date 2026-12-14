"""Exercise SDL's D-Bus calling conventions in private sessions and HID formatters offline."""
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
    parser.add_argument("reference", type=Path, help="original SDL build directory")
    parser.add_argument("port", type=Path, help="RustV-SDL build directory")
    args = parser.parse_args()
    flags = subprocess.check_output(["pkg-config", "--cflags", "dbus-1"], text=True)
    with TemporaryDirectory() as temp:
        directory = Path(temp)
        env = dict(PATH=os.environ["PATH"], HOME=temp, XDG_RUNTIME_DIR=temp, LC_ALL="C",
                   DBUS_SYSTEM_BUS_ADDRESS=f"unix:path={directory / 'missing'}")
        binary = directory / "bus"
        for build, options in ((args.reference, []), (args.port, ["-DPROBE_RUSTV"])):
            (config,) = build.glob("include-config-*/build_config")
            subprocess.run([*shlex.split(os.environ.get("CC", "cc")), "-std=c11", "-O2",
                            "-Wall", "-Wextra", "-Werror", *options, *shlex.split(flags),
                            "-D_GNU_SOURCE", "-I", config, "-I", ROOT / "upstream/src",
                            "-I", ROOT / "upstream/include", ROOT / "tests/bus.c",
                            build / "libSDL3.a", "-lm", "-ldl", "-pthread", "-o", binary], check=True)
            subprocess.run(["dbus-run-session", "--", binary], cwd=directory,
                           env=env, check=True, timeout=30)
    print("Verified 128 private D-Bus name cycles in each library and 512 HID error messages")


if __name__ == "__main__":
    main()
