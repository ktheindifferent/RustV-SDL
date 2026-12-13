"""Compare SDL_CalculateBlitN in the original and port under both CPU policies."""
import os
import subprocess
import tempfile
from pathlib import Path

from software_records import ROOT, cc, compare

os.environ.pop("SDL_DYNAMIC_API", None)
os.environ.pop("SDL_CPU_FEATURE_MASK", None)
for policy in ("detected", "scalar"):
    if policy == "scalar":
        os.environ["SDL_CPU_FEATURE_MASK"] = "-all"
    port = compare("packed", 25 * 26 * (2 * 16 + 6), f"packed copies ({policy})", negative="fallback")

with tempfile.TemporaryDirectory() as folder:
    target = Path(folder) / "packed_bounds"
    kernels = port / "rustv"
    subprocess.run([*cc, "-I", kernels, ROOT / "tests/packed_bounds.c", kernels / "rustv_sdl.o",
                    "-lm", "-ldl", "-pthread", "-o", target], check=True)
    subprocess.run([target], check=True, timeout=30)
