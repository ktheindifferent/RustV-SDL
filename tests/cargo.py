"""Verify Cargo sees the selected direct library and the current file digests."""
# SPDX-License-Identifier: Zlib
import argparse
from hashlib import sha256
from pathlib import Path
import os
import subprocess
from tempfile import TemporaryDirectory
import tomllib


def libraries(triple):
    if triple == "x86_64-pc-windows-gnu":
        return "dylib", "SDL3.dll", "libSDL3.dll.a"
    if triple == "x86_64-pc-windows-msvc":
        return "dylib", "SDL3.dll", "SDL3.lib"
    if triple in ("aarch64-linux-android", "x86_64-linux-android"):
        return "dylib", "libSDL3.so", None
    if triple in ("x86_64-unknown-linux-gnu", "aarch64-unknown-linux-gnu",
                  "riscv64gc-unknown-linux-gnu", "wasm32-unknown-emscripten"):
        return "static", "libSDL3.a", None
    raise ValueError(f"Unexpected Cargo target {triple}")


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def probe(config, triple, values):
    # No registry or target linker required. Cargo must bypass the build script
    # and the target compiler must observe the exact digests in the override.
    with TemporaryDirectory(prefix="rustv sdl binding ") as folder:
        source = Path(folder)
        (source / "Cargo.toml").write_text(
            '[package]\nname = "binding"\nversion = "0.0.0"\nedition = "2024"\n'
            'links = "SDL3"\n[lib]\npath = "binding.rs"\n')
        (source / "build.rs").write_text('fn main() { panic!("SDL override was skipped"); }\n')
        checks = []
        for name, value in values.items():
            # A wrong checksum is a compile-time error even without a runner.
            checks.append(
                f'const _: () = {{ let want = b"{value}"; '
                f'let got = env!("{name}").as_bytes(); '
                'assert!(want.len() == got.len()); let mut i = 0; '
                'while i < want.len() { assert!(want[i] == got[i]); i += 1; } };\n')
        (source / "binding.rs").write_text("#![no_std]\n" + "".join(checks))
        subprocess.run(["cargo", "--config", config, "check", "--offline", "--target", triple],
                       cwd=source, env={**os.environ, "CARGO_TARGET_DIR": str(source / "build")},
                       check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("--target", action="append", help="require this target, repeat as needed")
    parser.add_argument("--check-only", action="store_true", help="read the configuration without Cargo")
    args = parser.parse_args()
    directory = args.build.resolve()
    config = directory / "rustv-sdl.toml"
    targets = tomllib.loads(config.read_text())["target"]
    if not targets:
        raise SystemExit("Empty target list")
    for triple in args.target or targets:
        if triple not in targets:
            raise SystemExit(f"Missing {triple} in {config}")
        kind, library, imports = libraries(triple)
        values = {"RUSTV_SDL_LIBRARY_SHA256": digest(directory / library)}
        if imports:
            values["RUSTV_SDL_IMPORT_SHA256"] = digest(directory / imports)
        expected = {"rustc-link-search": [f"native={directory}"],
                    "rustc-link-lib": [f"{kind}=SDL3"], "rustc-env": values}
        if targets[triple]["SDL3"] != expected:
            raise SystemExit(f"Incorrect library path, linkage or fingerprint for {triple}")
        if not args.check_only:
            probe(config, triple, values)
        print("Matched", triple, library, imports or "")


if __name__ == "__main__":
    main()
