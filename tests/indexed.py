"""Compare SDL indexed dispatch, guarded writes and sub-byte row starts."""
from pathlib import Path
import subprocess
import tempfile

from software_records import ROOT, cc, compare

port = compare("indexed", 7 * 26 * 10 * 12, "indexed dispatch cases", negative="fallback")
compare("indexed_crop", 2 * (8 + 4 + 2) * (2 * 2 + 24 * 4) * 6, "packed crops against expanded rows",
        expect_errors=False, reference_flags=("-DEXPAND_INDICES",))
with tempfile.TemporaryDirectory() as work:
    exe = Path(work) / "bounds"
    kernels = port / "rustv"
    for name in ("indexed_bounds", "index_codec"):
        subprocess.run([*cc, "-I", kernels, ROOT / f"tests/{name}.c", kernels / "rustv_sdl.o",
                        "-ldl", "-lm", "-pthread", "-o", exe], check=True)
        subprocess.run([exe], check=True, timeout=30)
