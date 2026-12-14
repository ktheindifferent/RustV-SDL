"""Compile a native RustV probe against the SDK's checked-slice interface."""
# SPDX-License-Identifier: Zlib
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]


def build_slice_probe(compiler, name, output, *, link=None, env=None):
    """Keep generated backend code in a private directory for one invocation."""
    driver = compiler.resolve()
    with TemporaryDirectory(dir=output.parent) as directory:
        slices = Path(directory) / "slices.rs"
        source = Path(directory) / f"{name}.rs"
        subprocess.run([driver, "emit-sync", "--slices",
                        *sorted((ROOT / "port/src").glob("*.rv")), "-o", slices], check=True)
        with source.open("wb") as lowered:
            subprocess.run([driver, "project", "lower", ROOT / f"tests/{name}.rv"],
                           stdout=lowered, check=True)
        args = ["rustc", "--edition=2021", "-C", "opt-level=1", "-C", "overflow-checks=on"]
        if link:
            args.extend(["-C", f"link-arg={link}"])
        settings = dict(os.environ if env is None else env, RUSTV_SLICES=str(slices))
        subprocess.run([*args, source, "-o", output], check=True, env=settings)
