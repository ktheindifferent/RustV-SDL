"""Connect the native client linker to the RustV Android package builder."""
# SPDX-License-Identifier: Zlib
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
ANDROID = ROOT / "bindings/android"


def package_tool(compiler, backend, work, *, tests=False):
    """Build the host command with the same frontend as the client."""
    source = work / "package.rs"
    tool = work / ("test-package" if tests else "package")
    with source.open("wb") as stream:
        subprocess.run([compiler, "project", "lower", ANDROID / "package.rv"], stdout=stream, check=True)
    flags = ["--test"] if tests else []
    subprocess.run([backend, "--edition=2024", *flags, source, "-o", tool], check=True)
    return tool


def build_apk(compiler, command, code, folder, package, output):
    """Append SDL_main only to the temporary projection of a standalone main."""
    tool = package_tool(compiler, command[0], code.parent)
    main = code.parent / "libmain.so"
    with code.open("ab") as stream:
        stream.write(b"\n")
        subprocess.run([compiler, "project", "lower", ANDROID / "entry.rv"], stdout=stream, check=True)
    subprocess.run([*command, "--crate-type=cdylib", "-Cpanic=abort", "-Cstrip=debuginfo",
                    "-Clink-arg=-Wl,-z,max-page-size=16384", "-Clink-arg=-Wl,-soname,libmain.so",
                    code, "-o", main], check=True)
    subprocess.run([tool, ROOT, folder, main, output, package], check=True)
