"""Exercise the shared GPU renderer with deterministic failures and no window."""
# SPDX-License-Identifier: Zlib
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from slice_probe import ROOT, build_slice_probe


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("compiler", type=Path)
    args.add_argument("--valgrind", action="store_true")
    config = args.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        output = Path(temp) / "gpu_transfer"
        env = dict(os.environ)
        for name in ("api_names", "linux_stat", "video_layout", "SDL_render_gpu"):
            source = ROOT / f"port/adapter/{name}.rv"
            dest = Path(temp) / f"{name}.rs"
            with dest.open("wb") as out:
                subprocess.run([config.compiler, "project", "lower", source], stdout=out, check=True)
            env["RUSTV_" + name.upper()] = str(dest)
        build_slice_probe(config.compiler, "gpu_transfer", output, env=env)
        prefix = []
        if config.valgrind:
            prefix = ["valgrind", "--error-exitcode=1", "--leak-check=full",
                      "--errors-for-leak-kinds=definite,possible"]
        subprocess.run([*prefix, output], check=True, timeout=90)


if __name__ == "__main__":
    main()
