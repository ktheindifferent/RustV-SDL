"""Exercise all generated blitters, then the outer dispatcher through cached maps."""
import os
from pathlib import Path
import subprocess
import tempfile

from software_records import ROOT, cc, compare

os.environ.pop("SDL_DYNAMIC_API", None)
os.environ.pop("SDL_CPU_FEATURE_MASK", None)
port = compare("generated", 25 * 26 * 58 + 24 * 56 * 7, "generated format and flag requests",
               reference_flags=("-DSTOCK_AUTO",), negative="unsupported")
# Use SDL's scalar surface path for the oracle. The SSE2 tail and RGBX
# differences are covered separately by alpha.py under both policies.
os.environ["SDL_CPU_FEATURE_MASK"] = "-all"
compare("dispatch", 30 * 30 * 59 + 8 * 8 * 4, "cached surface transfers", expect_errors=False)
with tempfile.TemporaryDirectory() as folder:
    probe = Path(folder) / "dispatch_bounds"
    kernels = port / "rustv"
    subprocess.run([*cc, "-I", kernels, ROOT / "tests/dispatch_bounds.c", kernels / "rustv_sdl.o",
                    "-lm", "-ldl", "-pthread", "-o", probe], check=True)
    subprocess.run([probe], check=True, timeout=30)
