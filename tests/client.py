"""Link every public binding for the selected target and run the surface example."""
# SPDX-License-Identifier: Zlib
import argparse
import sys
from pathlib import Path
import re
import shlex
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]


def symbols(platform):
    dispatch = (ROOT / "port/adapter/SDL_dynapi.rv").read_text()
    # JNI_OnLoad is a JVM entry point. The other dispatch entries are SDL APIs.
    public = set(re.findall(r"^    (?:direct|variadic) (SDL_\w+) =>", dispatch, re.M))
    declarations = set()
    for path in (ROOT / "bindings/native/generated").glob("*.rv"):
        declarations.update(re.findall(r"\bfn (SDL_\w+)\s*\(", path.read_text()))
    if len(public) != 1269 or public - declarations:
        raise SystemExit(f"Missing SDL declarations: {sorted(public - declarations)}")

    # Mirror the platform guards of the public header, including the GDK
    # extensions which are separate from a MinGW Win32 client.
    linux = {"SDL_SetLinuxThreadPriority", "SDL_SetLinuxThreadPriorityAndPolicy"}
    windows = {"SDL_RegisterApp", "SDL_UnregisterApp", "SDL_SetWindowsMessageHook",
               "SDL_GetDirect3D9AdapterIndex", "SDL_GetDXGIOutputInfo"}
    android = {name for name in public if "Android" in name} | {"SDL_IsDeXMode", "SDL_IsChromebook"}
    others = {name for name in public if "GDK" in name or "iOS" in name}
    others.remove("SDL_GDKSuspendComplete")  # Callable on all targets.
    others.add("SDL_OnApplicationDidChangeStatusBarOrientation")
    shared = public - linux - windows - android - others
    if len(shared) != 1242:
        raise SystemExit("Review the target guards for this version of SDL")
    if platform.startswith("linux"):
        shared.update(linux)
    if platform == "windows":
        shared.update(windows)
    if platform.startswith("android"):
        shared.update(android)
    return sorted(shared)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="direct build with RUSTV_SDL_BINDINGS=ON")
    parser.add_argument("--output", type=Path, help="keep the executable for a target runner")
    parser.add_argument("--linker", help="override the target linker")
    parser.add_argument("--runner", help="execute a Linux cross build with a target interpreter")
    args = parser.parse_args()
    folder = args.build.resolve()
    cache = (folder / "CMakeCache.txt").read_text()
    platform = re.search(r"^RUSTV_SDL_TARGET:\w+=(\S+)$", cache, re.M)[1]
    if args.runner is not None and not platform.startswith("linux"):
        parser.error("--runner requires a Linux target")
    with TemporaryDirectory(prefix="rustv-sdl-client-") as directory:
        work = Path(directory)
        source = work / "client.rv"
        example = (ROOT / "bindings/examples/surface.rv").read_text()
        names = symbols(platform)
        symbols_test = "\n".join(f"        {name} as *const ()," for name in names)
        probe = ("    let symbols = [\n" + symbols_test + "\n    ];\n"
                 "    assert!(std::hint::black_box(symbols).iter().all(|p| !p.is_null()));")
        source.write_text(example.replace("fn main() {", "fn main() {\n" + probe))
        output = args.output or work / ("client.js" if platform == "wasm" else "client")
        command = [sys.executable, ROOT / "tools/client.py", folder, source, "-o", output]
        if args.linker:
            command += ["--linker", args.linker]
        subprocess.run(command, check=True)
        print(f"Linked {len(names)} SDL entry points for {platform}")
        if platform == "linux" or args.runner is not None:
            subprocess.run([*shlex.split(args.runner or ""), output.resolve()],
                           check=True, timeout=90)


if __name__ == "__main__":
    main()
