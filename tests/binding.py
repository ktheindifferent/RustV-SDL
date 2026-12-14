"""Check the static SDL archive and the sdl3-sys copy used by a Cargo build."""
# SPDX-License-Identifier: Zlib
import argparse
from collections import Counter
from hashlib import sha256
from pathlib import Path
import re
import subprocess

PORT = Path(__file__).resolve().parents[1] / "port"
DESKTOP = ("X11", "Wayland", "Kms", "Video", "Cpu", "Input", "DBus", "Alsa",
           "Pulse", "Sndio", "PipeWire", "Images", "Surface", "Gpu", "Vulkan",
           "Logging", "Io", "Streams")
RUSTV_OBJECTS = ("rustv_sdl.o", "rustv_native.o", "rustv_platform.o", "rustv_math.o",
                 *(f"rustv_{group.lower()}.o" for group in DESKTOP))


def overlay_members(group):
    manifest = (PORT / f"cmake/{group}Sources.cmake").read_text()
    return {Path(source).name + ".o": name + ".c.o" for name, source in
            re.findall(r"^rustv_linux_overlay\((RustV_\w+) (\S+\.c)\)", manifest, re.M)}


def bridge_members(group):
    manifest = (PORT / f"cmake/{group}Sources.cmake").read_text()
    return {f"RustV_{name}.c.o" for name in
            re.findall(r"^rustv_linux_bridge\((\w+)\)", manifest, re.M)}


def linux_members(group="Linux"):
    manifest = (PORT / f"cmake/{group}Sources.cmake").read_text()
    return {Path(source).name + ".o" for source in
            re.findall(r"^rustv_linux_source\((\S+\.c) ", manifest, re.M)}


def members():
    required = set(RUSTV_OBJECTS)
    required.update(f"{file.name}.o" for file in (PORT / "adapter").glob("*.c"))
    excluded = set()
    for file in ("Native.cmake", "RustVSDL.cmake"):
        text = (PORT / "cmake" / file).read_text()
        excluded.update(Path(source).name + ".o" for source in
                        re.findall(r'"\$\{SDL3_SOURCE_DIR\}/src/([^"]+\.c)"', text))
    excluded.update(linux_members())
    excluded.update(linux_members("Math"))
    for group in DESKTOP:
        required.update(bridge_members(group))
        excluded.update(linux_members(group))
    text = (PORT / "cmake/Overlay.cmake").read_text()
    for name in re.findall(r"^rustv_source_end\((RustV_\w+)\)", text, re.M):
        required.add(f"{name}.c.o")
    for source in re.findall(r'^rustv_source_begin\("?([^\s"]+\.c)', text, re.M):
        excluded.add(Path(source).name + ".o")
    return required, excluded


def check(archive):
    required, excluded = members()
    objects = Counter(subprocess.check_output(["ar", "t", archive], text=True).splitlines())
    missing = {name for name in required if objects[name] != 1}
    originals = excluded.intersection(objects)
    if missing or originals:
        raise SystemExit(f"{archive} has missing or repeated members {sorted(missing)} "
                         f"and unexpected originals {sorted(originals)}")
    # Also catch a stale rlib left over from a different revision.
    return tuple(sha256(subprocess.check_output(["ar", "p", archive, member])).digest()
                 for member in RUSTV_OBJECTS)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", type=Path, help="Cargo target profile directory, e.g. target/rustv-sdl/debug")
    args = parser.parse_args()
    libraries = list(args.target.rglob("libsdl3_sys-*.rlib"))
    archives = [path for path in args.target.rglob("libSDL3.a") if path.parent.name == "lib"]
    if not libraries or not archives:
        raise SystemExit(f"Expected both an sdl3-sys rlib and installed libSDL3.a under {args.target}")
    expected = {check(archive) for archive in archives}
    for library in libraries:
        if check(library) not in expected:
            raise SystemExit(f"RustV objects in {library} differ from the SDL build")
    print(f"Verified all {len(RUSTV_OBJECTS)} RustV objects in {len(libraries)} bindings and {len(archives)} SDL archives")


if __name__ == "__main__":
    main()
