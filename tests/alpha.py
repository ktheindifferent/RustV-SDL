"""Compare SDL_CalculateBlitA, including two independent edge-case oracles."""
import os
from pathlib import Path
import subprocess
import tempfile

from software_records import ROOT, cc, compare

os.environ.pop("SDL_DYNAMIC_API", None)
os.environ.pop("SDL_CPU_FEATURE_MASK", None)
for policy in ("detected", "scalar"):
    if policy == "scalar":
        os.environ["SDL_CPU_FEATURE_MASK"] = "-all"
    port = compare("alpha", 25 * 26 * (3 * 16 + 6), f"alpha transfers ({policy}, corrected reference)",
                   reference_flags=("-DCORRECT_REFERENCE",), negative="fallback")
    with tempfile.TemporaryDirectory() as folder:
        target = Path(folder) / "alpha_edges"
        subprocess.run([*cc, "-DCHECK_PORT", "-I", ROOT / "upstream/include", ROOT / "tests/alpha_edges.c",
                        port / "libSDL3.a", "-lm", "-ldl", "-pthread", "-o", target], check=True)
        subprocess.run([target], check=True, timeout=30)

with tempfile.TemporaryDirectory() as folder:
    target = Path(folder) / "alpha_bounds"
    kernels = port / "rustv"
    subprocess.run([*cc, "-I", kernels, ROOT / "tests/alpha_bounds.c", kernels / "rustv_sdl.o",
                    "-lm", "-ldl", "-pthread", "-o", target], check=True)
    subprocess.run([target], check=True, timeout=30)
