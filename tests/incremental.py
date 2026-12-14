"""Exercise the standalone SDL dependency rules on two tiny Linux drivers."""
# SPDX-License-Identifier: Zlib
import os
from pathlib import Path
from shutil import copytree, which
import subprocess
from tempfile import TemporaryDirectory


PROJECT = """\
cmake_minimum_required(VERSION 3.20)
project(Incremental NONE)
find_program(CMAKE_AR NAMES ar REQUIRED)
set(rustv_port "${CMAKE_CURRENT_SOURCE_DIR}")
set(rustv_gen "${CMAKE_CURRENT_BINARY_DIR}/rustv")
set(rustv_direct ON)
add_custom_target(rustv_sdl_kernels ALL)
include(cmake/Native.cmake)
include(cmake/Target.cmake)
rustv_target_object(display display)
rustv_target_object(audio audio)
"""

DRIVER = """\
use rust native;
#![no_std]
#[panic_handler]
fn panic(&core::panic::PanicInfo<'_> _info) -> ! { loop {} }
"""


def export(name):
    return f"""use rust native;
#[unsafe(no_mangle)]
pub extern "C" fn {name}() -> u32 {{ 42 }}
"""


def run(*args):
    subprocess.run(args, check=True)


def main():
    compiler = which(os.environ.get("RUSTV_COMPILER", "rustv1"))
    if not compiler:
        raise SystemExit("Set RUSTV_COMPILER to the development SDK's rustv1")
    with TemporaryDirectory(prefix="rustv sdl ") as folder:
        source = Path(folder) / "port"
        build = Path(folder) / "out"
        copytree(Path(__file__).resolve().parents[1] / "port/cmake", source / "cmake")
        (source / "CMakeLists.txt").write_text(PROJECT)
        modules = source / "adapter"
        modules.mkdir()
        (modules / "abi.rv").write_text(export("abi"))
        (modules / "display.rv").write_text(DRIVER + "mod canvas;\n")
        (modules / "audio.rv").write_text(DRIVER + export("audio").split("\n", 1)[1])
        canvas = modules / "canvas.rv"
        canvas.write_text(export("before"))
        display = build / "rustv/rustv_display.o"
        audio = build / "rustv/rustv_audio.o"

        def compile_drivers():
            run("cmake", "-G", "Ninja", "-S", source, "-B", build, f"-DRUSTV_COMPILER={compiler}")
            run("cmake", "--build", build, "--parallel", "2")
            return subprocess.check_output(["nm", "-g", "--defined-only", display], text=True).split()

        symbols = compile_drivers()
        if "before" not in symbols or "after" in symbols:
            raise SystemExit("Unexpected initial symbols")
        untouched = audio.stat().st_mtime_ns
        # Model an edit after staging but before the original compilation
        # finished. The maintained input predates the object. The new copy
        # consumed by project emit is newer than the obsolete object.
        canvas.write_text(export("after"))
        os.utime(canvas, (1, 1))
        symbols = compile_drivers()
        if "after" not in symbols or "before" in symbols:
            raise SystemExit("The display still links the old canvas source")
        compiled = display.stat().st_mtime_ns
        compile_drivers()
        if audio.stat().st_mtime_ns != untouched or display.stat().st_mtime_ns != compiled:
            raise SystemExit("An unchanged driver was rebuilt")
        print("Updated the edited display module. Audio and the final no-op build stayed unchanged.")


if __name__ == "__main__":
    main()
