"""Check the static SDL archive and the sdl3-sys copy used by a Cargo build."""
# SPDX-License-Identifier: Zlib
import argparse
from collections import Counter
from hashlib import sha256
from pathlib import Path
import re
import subprocess

PORT = Path(__file__).resolve().parents[1] / "port"
COMMON = ("X11", "Wayland", "Protocols", "Kms", "Video", "Cpu", "Input", "DBus", "Alsa",
          "Pulse", "Sndio", "PipeWire", "Images", "Surface", "Gpu", "Vulkan",
          "Logging", "Io", "Streams", "Dynamic", "Software", "Dialogs", "Joystick", "LinuxJoystick")
DEVICES = ("Boot", "Power", "Cameras", "Webcam", "PipeVideo", "Hid", "Controllers", "Virtual")
DESKTOP = COMMON + DEVICES
MINIMAL = COMMON + ("Minimal",)


def rustv_objects(groups):
    return ("rustv_sdl.o", "rustv_native.o", "rustv_platform.o", "rustv_math.o",
            *(f"rustv_{group.lower()}.o" for group in groups))


RUSTV_OBJECTS = rustv_objects(DESKTOP)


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
    if group == "Protocols":
        return {f"{name}-protocol.c.o" for name in
                re.findall(r"^rustv_wayland_protocol\((\S+) ", manifest, re.M)}
    return {Path(source).name + ".o" for source in
            re.findall(r"^ *rustv_(?:linux|target)_source\((\S+\.c) ", manifest, re.M)}


def members(groups=DESKTOP):
    required = set(rustv_objects(groups))
    required.update(f"{file.name}.o" for file in (PORT / "adapter").glob("*.c"))
    excluded = set(rustv_objects(MINIMAL if groups == DESKTOP else DESKTOP)) - required
    for file in ("Native.cmake", "RustVSDL.cmake"):
        text = (PORT / "cmake" / file).read_text()
        excluded.update(Path(source).name + ".o" for source in
                        re.findall(r'"\$\{SDL3_SOURCE_DIR\}/src/([^"]+\.c)"', text))
    excluded.update(f"{file.stem}.o" for file in (PORT / "adapter").glob("*.c.in"))
    excluded.update(linux_members())
    excluded.update(linux_members("Math"))
    inactive = (PORT / "cmake/Inactive.cmake").read_text()
    if groups == DESKTOP:
        inactive = inactive.split("if(rv_minimal)")[0]
    excluded.update(Path(file).name + ".o" for file in
                    re.findall(r"^ *rustv_(?:linux|target)_source\((\S+\.c) ", inactive, re.M))
    for group in groups:
        required.update(bridge_members(group))
    for group in set(DESKTOP + MINIMAL):
        excluded.update(linux_members(group))
    text = (PORT / "cmake/Overlay.cmake").read_text()
    for name in re.findall(r"^rustv_source_end\((RustV_\w+)\)", text, re.M):
        required.add(f"{name}.c.o")
    for source in re.findall(r'^rustv_source_begin\("?([^\s"]+\.c)', text, re.M):
        excluded.add(Path(source).name + ".o")
    return required, excluded


def check_code(archive):
    """Reject executable code in any SDL C object, including local helpers."""
    functions = []
    result = subprocess.run(["nm", "-A", "--defined-only", archive], check=True,
                            capture_output=True, text=True)
    for line in result.stdout.splitlines():
        fields = line.rsplit(":", 2)
        if len(fields) != 3 or not fields[1].endswith(".c.o"):
            continue
        data = fields[-1].split()
        if len(data) >= 2 and data[-2] in ("T", "t", "W", "w", "I", "i"):
            functions.append((fields[1], data[-1]))
    if functions:
        raise SystemExit(f"{archive} contains C implementations {functions}")


def check_direct(archive, groups):
    expected = Counter(rustv_objects(groups))
    actual = Counter(subprocess.check_output(["ar", "t", archive], text=True).splitlines())
    if archive.suffix == ".rlib":
        # Only sdl3-sys itself and the backend's metadata accompany the archive.
        for name in list(actual):
            if name in ("lib.rmeta", "lib.rmeta-link") or re.fullmatch(
                    r"(?:lib)?sdl3_sys[-.][A-Za-z0-9_.-]+\.rcgu\.o", name):
                del actual[name]
    if actual != expected:
        raise SystemExit(f"{archive} missing {expected - actual}, extra {actual - expected}")
    print(f"Verified exactly {len(expected)} RustV objects in {archive}")
    return object_digests(archive, groups)


def check(archive, require_rustv=False):
    objects = Counter(subprocess.check_output(["ar", "t", archive], text=True).splitlines())
    groups = MINIMAL if objects["rustv_minimal.o"] else DESKTOP
    required, excluded = members(groups)
    missing = {name for name in required if objects[name] != 1}
    # Standalone and sdl3-sys builds should contain no unported C units.
    # The released RustV SDK also embeds a build identifier.
    originals = excluded.intersection(objects)
    originals.update(name for name in objects if name.endswith(".c.o")
                     and name not in required and name != "RustV_stamp.c.o")
    if missing or originals:
        raise SystemExit(f"{archive} has missing or repeated members {sorted(missing)} "
                         f"and unexpected originals {sorted(originals)}")
    if require_rustv:
        if archive.suffix == ".a":
            extra = set(objects) - required - {"RustV_stamp.c.o"}
            if extra:
                raise SystemExit(f"{archive} contains unrecognized objects {sorted(extra)}")
        check_code(archive)
    return object_digests(archive, groups)


def object_digests(archive, groups):
    # Also catch a stale rlib left over from a different revision.
    return tuple(sha256(subprocess.check_output(["ar", "p", archive, member])).digest()
                 for member in rustv_objects(groups))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", type=Path, help="Cargo profile directory, or the selected sdl3-sys rlib with --direct")
    parser.add_argument("--require-rustv", action="store_true",
                        help="fail if a variadic function or other code is still provided by C")
    parser.add_argument("--direct", type=Path, metavar="ARCHIVE",
                        help="compare against a standalone RustV libSDL3.a")
    args = parser.parse_args()
    if args.target.is_file():
        if not args.direct or not (args.target.name == "libsdl3_sys.rlib"
                                   or args.target.match("libsdl3_sys-*.rlib")):
            parser.error("Use --direct with the standalone or Cargo SDL3 binding rlib")
        libraries = [args.target]
    else:
        libraries = list(args.target.rglob("libsdl3_sys-*.rlib"))
    if args.direct:
        if not libraries:
            raise SystemExit(f"No sdl3-sys rlib in {args.target}")
        names = subprocess.check_output(["ar", "t", args.direct], text=True).splitlines()
        groups = MINIMAL if "rustv_minimal.o" in names else DESKTOP
        expected = check_direct(args.direct, groups)
        for library in libraries:
            if check_direct(library, groups) != expected:
                raise SystemExit(f"RustV objects in {library} differ from {args.direct}")
        print(f"Matched all {len(expected)} RustV objects in {len(libraries)} "
              f"{'binding' if len(libraries) == 1 else 'bindings'}")
        return
    archives = [path for path in args.target.rglob("libSDL3.a") if path.parent.name == "lib"]
    if not libraries or not archives:
        raise SystemExit(f"Expected both an sdl3-sys rlib and installed libSDL3.a under {args.target}")
    expected = {check(archive, args.require_rustv) for archive in archives}
    for library in libraries:
        if check(library, args.require_rustv) not in expected:
            raise SystemExit(f"RustV objects in {library} differ from the SDL build")
    counts = ", ".join(str(n) for n in sorted({len(digests) for digests in expected}))
    print(f"Verified all {counts} RustV objects in {len(libraries)} bindings and {len(archives)} SDL archives")


if __name__ == "__main__":
    main()
