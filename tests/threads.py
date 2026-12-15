"""Test native TLS failure recovery and force the worker to exit during detach."""
# SPDX-License-Identifier: Zlib
import argparse
import os
from pathlib import Path
import subprocess
import sys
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
        parser.error("use a Linux build for the linker hook or run tests/threads.rv directly")
    backend = os.getenv("RUSTV_NATIVE_RUSTC") or next(
        (entry.split("=", 1)[1] for entry in cache if entry.startswith("RUSTV_NATIVE_RUSTC:")),
        "rustc",
    )
    env = dict(os.environ, RUSTV_COMPILER=str(compiler))
    test = ROOT / "tests/threads.rv"
    with TemporaryDirectory(prefix="rustv-threads-") as work:
        folder_out = Path(work)
        app = folder_out / "threads"
        subprocess.run([sys.executable, ROOT / "tools/client.py", folder, test, "-o", app],
                       check=True, env=env)
        clean = {k: v for k, v in env.items() if not k.startswith("SDL_")}
        clean.update(HOME=work, SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy")
        subprocess.run([app], cwd=work, env=clean, check=True, timeout=120)

        code = folder_out / "threads.rs"
        with code.open("wb") as output:
            subprocess.run([compiler, "project", "lower", test], stdout=output, check=True)
        # Compile the same program with simulated TLS failures and a detach barrier.
        subprocess.run([backend, "--edition=2024", "-O", "-g", "--cfg", "thread_test_wrap",
                        "--extern", f"sdl3_sys={folder}/libsdl3_sys.rlib",
                        "-Clink-arg=-Wl,--wrap=pthread_key_create",
                        "-Clink-arg=-Wl,--wrap=pthread_setspecific",
                        "-Clink-arg=-Wl,--wrap=SDL_CompareAndSwapAtomicInt_REAL",
                        code, "-o", app], check=True)
        subprocess.run([app], cwd=work, env=clean, check=True, timeout=120)
        print("Generic TLS, publication failure, cleanup retry and 32 detach barriers passed")
        if args.valgrind:
            subprocess.run(["valgrind", "--leak-check=full", "--errors-for-leak-kinds=definite,possible",
                            "--error-exitcode=7", app], cwd=work, env=clean, check=True, timeout=600)


if __name__ == "__main__":
    main()
