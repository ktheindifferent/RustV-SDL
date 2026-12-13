"""Compare requested run-length acceleration, full draws, crops and cache rebuilds."""
from pathlib import Path
import os
import subprocess
import tempfile

from software_records import ROOT, cc, compare

os.environ.pop("SDL_DYNAMIC_API", None)
os.environ.pop("SDL_CPU_FEATURE_MASK", None)
port = compare("rle", (26 * 7 * 12 + 4 * 26 * 12 + 3) * 3, "RLE draws", expect_errors=False)
with tempfile.TemporaryDirectory() as folder:
    target = Path(folder) / "rle_bounds"
    kernels = port / "rustv"
    subprocess.run([*cc, "-I", kernels, ROOT / "tests/rle_bounds.c", kernels / "rustv_sdl.o",
                    "-lm", "-ldl", "-pthread", "-o", target], check=True)
    subprocess.run([target], check=True, timeout=30)
