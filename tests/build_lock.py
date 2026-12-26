"""Check Linux build-directory locking without starting an SDL compilation."""
# SPDX-License-Identifier: Zlib
import fcntl
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


ROOT = Path(__file__).resolve().parents[1]


def check(path, held):
    # Use a separate open file description, even when this process inherited
    # the builder's descriptor. The kernel must reject a second writer.
    fd = os.open(path, os.O_RDONLY | os.O_DIRECTORY)
    try:
        try:
            fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            if not held:
                raise AssertionError("the build lock escaped into Cargo")
        else:
            if held:
                raise AssertionError("the build directory is unlocked")
    finally:
        os.close(fd)


def probe(tool):
    if tool == "rustc" and sys.argv[2:] == ["-vV"]:
        print("host: x86_64-unknown-linux-gnu")
        return
    check(os.environ["RUSTV_SDL_DIRECT_DIR"], tool != "cargo")
    if tool == "cargo" and "clippy" in sys.argv:
        directory = Path(os.environ["RUSTV_SDL_DIRECT_DIR"])
        assert sys.argv[2:] == ["clippy", "--config", str(directory / "rustv-sdl.toml"),
                               "--config", str(directory / "rustv-bindings.toml"),
                               "--locked", "--", "-D", "warnings"], sys.argv
    step = sys.argv[2] if tool == "cmake" else tool
    with Path("trace").open("a") as trace:
        print(step, file=trace)
    if step == os.getenv("FAIL_AT"):
        sys.exit(41)


def main(folder):
    build = folder / "shared output"
    build.mkdir()
    alias = folder / "alias"
    alias.symlink_to(build, target_is_directory=True)
    (build / "CMakeCache.txt").write_text(
        "RUSTV_SDL_TARGET:STRING=linux\nRUSTV_SDL_BINDINGS:BOOL=ON\n"
        f"RUSTV_COMPILER:FILEPATH={folder / 'rustv1'}\n"
        f"RUSTV_NATIVE_RUSTC:FILEPATH={folder / 'rustc'}\n")
    (folder / "player.rv").write_text("use rust native;\nfn main() {}\n")
    for name in ("rustc", "rustv1", "rustv-import", "cmake", "cargo"):
        tool = folder / name
        tool.write_text('#!/bin/sh\nexec "$PYTHON" "$TEST" ' + name + ' "$@"\n')
        tool.chmod(0o700)
    env = dict(PATH=f"{folder}:{os.environ['PATH']}", TEST=str(Path(__file__).resolve()),
               PYTHON=sys.executable, RUSTV_COMPILER=str(folder / "rustv1"),
               RUSTV_SDL_DIRECT_DIR=str(alias), RUSTV_SDL_DIRECT="1", RUSTV_SDL_BINDINGS="1")
    cargo = [ROOT / "tools/cargo.sh", "test", "--offline"]
    clippy = [ROOT / "tools/cargo.sh", "clippy", "--locked", "--", "-D", "warnings"]
    client = [sys.executable, "-B", ROOT / "tools/client.py", build, "player.rv", "-o", "player"]
    for command, steps in ((cargo, ["-S", "--build", "cargo"]),
                           (clippy, ["-S", "--build", "cargo"]),
                           (client, ["--build", "rustv1", "rustc"])):
        for stop in steps[:-1] + [""]:
            trace = folder / "trace"
            trace.write_text("")
            environment = {**env, "FAIL_AT": stop}
            if command == client:
                # A new shell must keep using the binding's configured tools.
                environment.update(RUSTV_COMPILER="missing-driver", RUSTV_NATIVE_RUSTC="missing-backend")
            result = subprocess.run(command, cwd=folder, env=environment, timeout=30)
            assert result.returncode == (41 if stop else 0), result
            expected = steps[:steps.index(stop) + 1] if stop else steps
            assert trace.read_text().splitlines() == expected, trace.read_text()
            check(build, False)
    print("Configure, build, client link, failed child cleanup and Cargo handoff passed")


if __name__ == "__main__":
    if len(sys.argv) > 1:
        probe(sys.argv[1])
    else:
        with TemporaryDirectory(prefix="rustv sdl locks ") as tmp:
            main(Path(tmp))
