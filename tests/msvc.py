"""Build a freestanding Win64 RustV client using the MSVC import library."""
# SPDX-License-Identifier: Zlib
import argparse
from collections import Counter
import os
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory

from cross import dll_exports


def check(build):
    library = build / "SDL3.lib"
    dll = build / "SDL3.dll"
    exports = dll_exports(library)
    output = subprocess.check_output(["llvm-nm", "--defined-only", library], text=True)
    imports = Counter(re.findall(r"^\S+\s+\w\s+__imp_(\w+)$", output, re.M))
    if len(exports) != 1271 or imports != Counter(exports.keys()):
        raise SystemExit("MSVC import library does not match the Win64 exports")
    version = subprocess.check_output(["llvm-readobj", "--coff-resources", dll], text=True)
    if ("VERSIONINFO" not in version or
            any((name + "\0").encode("utf-16le") not in dll.read_bytes()
                for name in ("RustV-SDL", "3.4.14.0", "SDL3.dll"))):
        raise SystemExit("Missing Win64 DLL version resource")
    print("Verified version resource and 1,271 MSVC imports")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="direct Windows build with SDL3.lib")
    parser.add_argument("--runner", type=Path, help="also execute the client with this Wine wrapper")
    parser.add_argument("--bindings", action="store_true",
                        help="compile the direct RustV binding declarations for the MSVC ABI")
    args = parser.parse_args()
    directory = args.build.resolve()
    check(directory)
    compiler = os.getenv("RUSTV_COMPILER", "rustv1")
    rustc = os.getenv("RUSTV_NATIVE_RUSTC", "rustc")
    with TemporaryDirectory() as temporary:
        root = Path(temporary)
        client = root / "client.exe"
        obj = root / "client.obj"
        code = root / "client.rs"
        source = Path(__file__).with_name("msvc.rv")
        with code.open("wb") as out:
            subprocess.run([compiler, "project", "lower", source], stdout=out, check=True)
        backend = [rustc, "--target", "x86_64-pc-windows-msvc", "--edition=2024",
                   "-C", "panic=abort", "-C", "opt-level=2"]
        if args.bindings:
            api = directory / "rustv/sdl3-sys/src/lib.rs"
            if not api.is_file():
                raise SystemExit("Build with RUSTV_SDL_BINDINGS=ON before using --bindings")
            rlib = root / "libsdl3_sys.rlib"
            subprocess.run([*backend, "--crate-type=rlib", "--crate-name", "sdl3_sys",
                            "--cfg", 'feature="assert-level-release"', api, "-o", rlib], check=True)
            backend += ["--extern", f"sdl3_sys={rlib}", "--cfg", "rustv_bindings"]
        subprocess.run([*backend, "--emit=obj",
                        code, "-o", obj], check=True)
        subprocess.run(["lld-link", "/machine:x64", "/subsystem:console", "/nodefaultlib",
                        "/entry:mainCRTStartup", f"/out:{client}", obj, directory / "SDL3.lib"],
                       check=True)
        output = subprocess.check_output(["llvm-readobj", "--coff-imports", client], text=True)
        names = re.findall(r"^\s*Name: (.+)$", output, re.M)
        if names != ["SDL3.dll"] or "Symbol: SDL_snprintf " not in output:
            raise SystemExit("The client must use SDL3.dll as its only import")
        print("Linked the x86_64-pc-windows-msvc RustV client")
        if args.runner:
            shutil.copy2(directory / "SDL3.dll", root)
            subprocess.run([args.runner, client], check=True, timeout=120)
            print("MSVC startup, version, platform and mixed variadic formatting passed")


if __name__ == "__main__":
    main()
