"""Compare the software video texture ABI and public renderer output."""
import argparse
import tempfile
from pathlib import Path
from software_records import run

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("reference", type=Path)
parser.add_argument("ported", type=Path)
args = parser.parse_args()
reference, port = args.reference.resolve(), args.ported.resolve()
if (reference / "libSDL3.a").samefile(port / "libSDL3.a"):
    parser.error("choose separate static builds")
with tempfile.TemporaryDirectory() as folder:
    base = Path(folder) / "reference.bin"
    downstream = Path(folder) / "port.bin"
    run(base, reference, "texture", ["-DREFERENCE"])
    run(downstream, port, "texture", reference=reference)
    assert base.stat().st_size and base.read_bytes() == downstream.read_bytes()
    print(f"Matched {base.stat().st_size:,} bytes of software video texture uploads")
