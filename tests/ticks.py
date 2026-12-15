"""Use a deterministic performance counter and sleeper with both SDL timer implementations."""
from pathlib import Path
import argparse
import os
import tempfile
from software_records import ROOT, run, uses_native


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("reference", type=Path)
    cli.add_argument("port", type=Path)
    cli.add_argument("--sanitize", action="store_true")
    args = cli.parse_args()
    base, port = args.reference.resolve(), args.port.resolve()
    if (base / "libSDL3.a").samefile(port / "libSDL3.a"):
        cli.error("provide separate reference and port builds")
    os.environ.pop("SDL_DYNAMIC_API", None)
    flags = [f"-Wl,--wrap={name}" for name in
             ("SDL_GetPerformanceCounter_REAL", "SDL_GetPerformanceFrequency_REAL", "SDL_SYS_DelayNS")]
    flags += ["-I", ROOT / "upstream/src/timer", "-I", ROOT / "port/adapter", "-D_GNU_SOURCE"]
    sanitize = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                "-fno-omit-frame-pointer"] if args.sanitize else []
    with tempfile.TemporaryDirectory() as d:
        stock, trial = Path(d) / "ref", Path(d) / "rv"
        for fixed in (False, True):
            extra = ["-DUSE_128BIT_MATH"] if fixed else []
            # In the RustV implementation the scale mode is an argument to
            # the rate calculation. Exercise both modes on the linked object.
            original = [ROOT / "upstream/src/timer/SDL_timer.c"] if fixed else []
            if uses_native(port, "streams"):
                modified = ["-DTEST_FIXED_RATE", "-Wl,--wrap=rv_sdl_tick_rate"] if fixed else []
            else:
                modified = [port / "rustv/RustV_timer.c"] if fixed or sanitize else []
            # The stock SDL timer hint callback has unused parameters on Unix.
            if original or modified:
                extra.append("-Wno-unused-parameter")
            run(stock, base, "ticks", [*flags, "-DREFERENCE", *extra, *original])
            run(trial, port, "ticks", [*flags, *extra, *sanitize, *modified], reference=base)
            assert trial.read_bytes() == stock.read_bytes(), (trial.read_text(), stock.read_text())
            print("Fixed-point" if fixed else "Rational", trial.read_text().strip().replace("\n", " / "))
            print("Verified 1024 additional rollover waits")


if __name__ == "__main__":
    main()
