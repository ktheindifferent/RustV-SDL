#!/usr/bin/env python3
"""Check the native RustV Android client build without a device or Gradle."""
# SPDX-License-Identifier: Zlib
import argparse
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZIP_STORED, ZipFile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from android_apk import JAVA, activity_sources, find_sdk, validate_id


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="direct Android build with bindings")
    args = parser.parse_args()
    build = args.build.resolve()
    config = dict(re.findall(r"^(\w+):\w+=(.*)$", (build / "CMakeCache.txt").read_text(), re.M))
    abi = {"android": "arm64-v8a", "android-x86_64": "x86_64"}.get(config["RUSTV_SDL_TARGET"])
    if not abi:
        parser.error("Select an Android build")
    _, tools = find_sdk(config["CMAKE_PROJECT_VERSION"])
    try:
        find_sdk("0.0.0")
    except ValueError as error:
        assert "SDLActivity requires" in str(error)
    else:
        raise AssertionError("accepted mismatched Java sources")
    for bad in ("", "simple", "local..rustv", "org.3sample", "org.sdl/app"):
        try:
            validate_id(bad)
        except ValueError:
            continue
        raise AssertionError(f"accepted invalid application ID {bad!r}")

    with TemporaryDirectory(prefix="client with spaces ") as temp:
        folder = Path(temp)
        original = JAVA / "org/libsdl/app/SDLActivity.java"
        before = original.read_bytes()
        activities = [p for p in activity_sources(folder) if p.name == "SDLActivity.java"]
        assert activities == [folder / "SDLActivity.java"]
        staged = activities[0].read_text()
        assert "owner.runOnUiThread(" in staged
        assert "owner == SDLActivity.mSingleton && completed == SDLActivity.mSDLThread" in staged
        assert "owner.main();" in staged and "SDLActivity.mSingleton.main();" not in staged
        assert "!owner.isChangingConfigurations()" in staged and "owner.finish();" in staged
        assert original.read_bytes() == before
        source = folder / "app"
        source.mkdir()
        # Test directory lowering and a fallible RustV main. The example
        # itself builds directly as a one-file application.
        (source / "main.rv").write_text(
            "use rust native;\nmod cards;\n"
            "fn main() -> result<(), text> { cards::run(); ok(()) }\n")
        sample = (ROOT / "bindings/examples/palette.rv").read_text()
        (source / "cards.rv").write_text(sample.replace("fn main()", "pub fn run()"))
        apk = folder / "client.apk"
        app_id = "local.rustv.sdl.test"
        env = dict(os.environ, CARGO_HOME=str(folder / "empty"), CARGO_NET_OFFLINE="true")
        fixture = folder / "fixture"
        fixture.mkdir()
        (fixture / "CMakeCache.txt").write_bytes((build / "CMakeCache.txt").read_bytes())
        for output in (source / "cards.rv", fixture / "libSDL3.so", fixture / ".rustv-android/debug.p12"):
            failed = subprocess.run([sys.executable, ROOT / "tools/client.py", fixture, source,
                                     "-o", output], env=env, stderr=subprocess.PIPE, text=True)
            assert failed.returncode == 2 and "error:" in failed.stderr, failed.stderr
        subprocess.run([sys.executable, ROOT / "tools/client.py", build, source, "-O",
                        "--app-id", app_id, "-o", apk], env=env, check=True)
        manifest = subprocess.check_output([tools / "aapt2", "dump", "badging", apk], text=True)
        assert f"package: name='{app_id}'" in manifest
        assert "launchable-activity: name='org.libsdl.app.SDLActivity'" in manifest
        assert "uses-permission:" not in manifest and "application-debuggable" in manifest
        assert f"native-code: '{abi}'" in manifest
        with ZipFile(apk) as archive, apk.open("rb") as raw:
            assert b"Lorg/libsdl/app/SDLActivity;" in archive.read("classes.dex")
            assert archive.read(f"lib/{abi}/libSDL3.so") == (build / "libSDL3.so").read_bytes()
            assert archive.read("assets/licenses/License.sdl3-sys.md")
            libs = [info for info in archive.infolist() if info.filename.startswith("lib/")]
            assert sorted(info.filename for info in libs) == [
                f"lib/{abi}/libSDL3.so", f"lib/{abi}/libmain.so"]
            for info in libs:
                assert info.compress_type == ZIP_STORED
                raw.seek(info.header_offset + 26)
                name, extra = struct.unpack("<HH", raw.read(4))
                start = info.header_offset + 30 + name + extra
                assert start % 16384 == 0
                raw.seek(start)
                assert raw.read(4) == b"\x7fELF"
        print(f"Verified {abi} entry, activity, native libraries and 16 KiB APK alignment")


if __name__ == "__main__":
    main()
