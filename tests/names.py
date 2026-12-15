"""Check SDL name lifetimes with failed TLS publication and failed hash insertion."""
# SPDX-License-Identifier: Zlib
import argparse
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="Linux SDL build with bindings enabled")
    parser.add_argument("--compiler", type=Path, default=os.getenv("RUSTV_COMPILER"))
    parser.add_argument("--valgrind", action="store_true")
    args = parser.parse_args()
    if not args.compiler or not args.compiler.is_file():
        parser.error("set RUSTV_COMPILER or supply --compiler /path/to/rustv1")
    compiler = args.compiler.resolve()
    folder = args.build.resolve()
    cache = (folder / "CMakeCache.txt").read_text().splitlines()
    if "RUSTV_SDL_TARGET:STRING=linux" not in cache:
        parser.error("use a Linux build for the linker hook or run tests/environment.rv separately")
    backend = os.getenv("RUSTV_NATIVE_RUSTC") or next(
        (entry.split("=", 1)[1] for entry in cache if entry.startswith("RUSTV_NATIVE_RUSTC:")),
        "rustc",
    )
    env = dict(os.environ, RUSTV_COMPILER=str(compiler))
    test = ROOT / "tests/names.rv"
    with TemporaryDirectory(prefix="rustv-names-") as work:
        folder_out = Path(work)
        app = folder_out / "names"
        clean = {k: v for k, v in env.items() if not k.startswith("SDL_")}
        clean.update(HOME=work, SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy")

        code = folder_out / "names.rs"
        with code.open("wb") as output:
            subprocess.run([compiler, "project", "lower", test], stdout=output, check=True)
        subprocess.run([backend, "--edition=2024", "-O", "-g",
                        "--extern", f"sdl3_sys={folder}/libsdl3_sys.rlib",
                        "-Clink-arg=-Wl,--wrap=pthread_setspecific",
                        "-Clink-arg=-Wl,--wrap=SDL_InsertIntoHashTable",
                        code, "-o", app], check=True)
        subprocess.run([app], cwd=work, env=clean, check=True, timeout=120)
        if args.valgrind:
            subprocess.run(["valgrind", "--leak-check=full", "--errors-for-leak-kinds=definite,possible",
                            "--error-exitcode=7", app], cwd=work, env=clean, check=True, timeout=600)


if __name__ == "__main__":
    main()
