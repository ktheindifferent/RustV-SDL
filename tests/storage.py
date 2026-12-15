"""Exercise storage, directory matching and async file queues with RustV clients."""
# SPDX-License-Identifier: Zlib
import argparse
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

from slice_probe import ROOT, build_slice_probe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="direct Linux build with client bindings enabled")
    parser.add_argument("--compiler", type=Path, default=os.getenv("RUSTV_COMPILER"))
    args = parser.parse_args()
    if not args.compiler or not args.compiler.is_file():
        parser.error("set RUSTV_COMPILER or supply --compiler /absolute/path/to/rustv1")
    build = args.build.resolve()
    cache = (build / "CMakeCache.txt").read_text()
    if "RUSTV_SDL_TARGET:STRING=linux" not in cache.splitlines():
        parser.error("use a native Linux build or run tests/storage.rv with your target runner")
    compiler = args.compiler.resolve()
    with TemporaryDirectory(prefix="rustv-storage-") as temporary:
        root = Path(temporary)
        env = dict(os.environ, RUSTV_COMPILER=str(compiler))
        data = root / "data"
        data.mkdir()
        clean = {k: v for k, v in env.items() if not k.startswith("SDL_")}
        clean.update(HOME=str(data), XDG_DATA_HOME=str(data))
        for name in ("storage", "filesystem", "asyncio"):
            plan = root / f"{name}_plan"
            build_slice_probe(compiler, plan.name, plan)
            subprocess.run([plan], check=True, cwd=root)
            app = root / name
            subprocess.run([sys.executable, ROOT / "tools/client.py", build,
                            ROOT / f"tests/{name}.rv", "-o", app], check=True, env=env)
            subprocess.run([app], cwd=data, env=clean, check=True, timeout=60)
            if list(data.iterdir()):
                raise SystemExit(f"{name} left unexpected files in the test directory")


if __name__ == "__main__":
    main()
