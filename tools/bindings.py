"""Check or reproduce the RustV bindings from the pinned sdl3-sys crate."""
# SPDX-License-Identifier: Zlib
import argparse
import hashlib
import io
import os
from pathlib import Path
import subprocess
import tarfile
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1] / "bindings"
VERSION = "0.6.8+SDL-3.4.14"
DIGEST = "b97e3d18c4994224aec3fb2d3d189f5fc88af0958fb8ed7b569272fde558f033"
NOTICE = ("// RustV adaptation of sdl3-sys 0.6.8 (SDL 3.4.14). "
          "See bindings/License.sdl3-sys.md and port/LICENSE.txt.\n")


def source(archive):
    data = archive.read_bytes()
    if hashlib.sha256(data).hexdigest() != DIGEST:
        raise SystemExit(f"Expected the crates.io sdl3-sys-{VERSION}.crate archive")
    with tarfile.open(fileobj=io.BytesIO(data), mode="r:gz") as package:
        return {Path(item.name).relative_to(f"sdl3-sys-{VERSION}"): package.extractfile(item).read()
                for item in package if item.isfile()}


def manifest(original):
    # Keep the exact feature and dependency graph. A Cargo paths override
    # may not add, remove, or change optional dependencies.
    features = original[original.index("[features]"):original.index("[[example]]")]
    dependencies = original[original.index("[dependencies.ash-v0-38]"):]
    return f'''# RustV adaptation of sdl3-sys. See License.sdl3-sys.md.
[package]
name = "sdl3-sys"
version = "{VERSION}"
edition = "2024"
rust-version = "1.85"
license = "Zlib"
description = "RustV bindings for the direct RustV-SDL build"
publish = false
links = "SDL3"
build = "build.rs"

{features}{dependencies}'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("--write", action="store_true", help="regenerate the maintained sources")
    args = parser.parse_args()
    compiler = os.getenv("RUSTV_COMPILER", "rustv1")
    files = source(args.archive)
    sources = {path.relative_to("src"): data.decode() for path, data in files.items()
               if path.is_relative_to("src") and path.suffix == ".rs"}
    sources[Path("lib.rs")] = sources[Path("lib.rs")].replace(
        '#![doc = include_str!("../README.md")]', '//! RustV-SDL bindings for SDL 3.4.14.')

    def sync(path, data):
        if args.write:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        elif not path.is_file() or path.read_bytes() != data:
            raise SystemExit(f"Unexpected binding contents in {path}")

    sync(ROOT / "License.sdl3-sys.md", files[Path("LICENSE.md")])
    sync(ROOT / "Cargo.toml.in", manifest(files[Path("Cargo.toml")].decode()).encode())
    with TemporaryDirectory(prefix="rustv-sdl-bindings-") as temporary:
        temp = Path(temporary)
        for name, code in sorted(sources.items()):
            source_file = temp / name
            source_file.parent.mkdir(parents=True, exist_ok=True)
            source_file.write_text(code)
            translated = subprocess.check_output(
                [compiler, "project", "translate", source_file], text=True)
            if not translated.startswith("use rust native;\n"):
                raise SystemExit(f"Unexpected translation for {name}")
            translated = translated.replace("use rust native;\n", "use rust native;\n" + NOTICE, 1)
            sync(ROOT / "native" / name.with_suffix(".rv"), translated.encode())

        output = temp / "emitted"
        subprocess.run([compiler, "project", "emit", ROOT / "native", "-o", output,
                        "--modules-only"], check=True)
        if {p.relative_to(output) for p in output.rglob("*.rs")} != set(sources):
            raise SystemExit("The binding module list differs from the pinned archive")
        for name, code in sources.items():
            emitted = (output / name).read_text()
            if emitted != NOTICE + code:
                raise SystemExit(f"Bindings differ after lowering {name}")
    print(f"Verified {len(sources)} RustV modules against sdl3-sys {VERSION}")


if __name__ == "__main__":
    main()
