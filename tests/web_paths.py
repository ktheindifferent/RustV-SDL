#!/usr/bin/env python3
"""Test web output validation without a compiler, browsers or Emscripten."""
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]


def main():
    with TemporaryDirectory(prefix="web client ") as temp:
        root = Path(temp)
        cache = root / "CMakeCache.txt"
        source = root / "app.rv"
        source.write_text("use rust native;\nfn main() {}\n")
        original = source.read_bytes()

        def reject(output, reason):
            result = subprocess.run(
                [sys.executable, "-B", ROOT / "tools/client.py", root, source, "-o", output],
                text=True, capture_output=True,
            )
            assert result.returncode == 2 and reason in result.stderr, result.stderr
            assert source.read_bytes() == original

        cache.write_text("RUSTV_SDL_TARGET:STRING=linux\nRUSTV_SDL_BINDINGS:BOOL=ON\n")
        reject(root / "app.html", "requires a wasm SDL build")
        cache.write_text("RUSTV_SDL_TARGET:STRING=wasm\nRUSTV_SDL_BINDINGS:BOOL=ON\n")
        for mark in "%?#":
            reject(root / ("app" + mark + ".html"), "URL delimiters")
        reject(ROOT / "bindings/web/shell.html", "SDL build inputs")
        (root / "first.rustv.js").symlink_to(source)
        reject(root / "first.html", "RustV source file")
        (root / "second.rustv.wasm").symlink_to(cache)
        reject(root / "second.html", "SDL build inputs")
        (root / "third.rustv.js").symlink_to(root / "third.html")
        reject(root / "third.html", "must be distinct")
        (root / "directory.rustv.wasm").mkdir()
        reject(root / "directory.html", "file path")
        (root / "direct.wasm").symlink_to(source)
        reject(root / "direct.js", "RustV source file")
        (root / "shared.rustv.wasm").hardlink_to(source)
        reject(root / "shared.html", "hard links")
        for path in ("libSDL3.so.0", "rustv-sdl.objects", "rustv-sdl.toml", "rustv-bindings.toml",
                     "rustv/sdl3-sys/Cargo.toml", "rustv/native.rs", ".rustv-android/debug.p12"):
            reject(root / path, "SDL build inputs")
    print("Web client output checks passed")


if __name__ == "__main__":
    main()
