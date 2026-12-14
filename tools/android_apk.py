"""Build a local SDLActivity package with the Android SDK command-line tools."""
# SPDX-License-Identifier: Zlib
import os
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZIP_STORED, ZipFile

ROOT = Path(__file__).resolve().parents[1]
ANDROID = ROOT / "bindings/android"
JAVA = ROOT / "upstream/android-project/app/src/main/java"
ABIS = {"android": ("arm64-v8a", 183), "android-x86_64": ("x86_64", 62)}


def validate_id(package):
    if not re.fullmatch(r"[A-Za-z][A-Za-z0-9_]*(?:\.[A-Za-z][A-Za-z0-9_]*)+", package):
        raise ValueError("Choose a dotted Android application ID, e.g. local.rustv.sdl")


def find_sdk(sdl_version):
    path = os.getenv("ANDROID_SDK_ROOT") or os.getenv("ANDROID_HOME")
    if not path:
        raise ValueError("Set ANDROID_SDK_ROOT or ANDROID_HOME to the Android SDK")
    root = Path(path).resolve()
    platform = root / "platforms/android-35/android.jar"
    if not platform.is_file():
        raise ValueError(f"Missing Android SDK 35 platform at {platform}")
    versions = []
    for candidate in (root / "build-tools").glob("*"):
        if re.fullmatch(r"\d+\.\d+\.\d+", candidate.name):
            version = tuple(map(int, candidate.name.split(".")))
            if version >= (35, 0, 0) and all((candidate / tool).is_file()
                                            for tool in ("aapt2", "d8", "apksigner", "zipalign")):
                versions.append((version, candidate))
    if not versions:
        raise ValueError("Install Android SDK Build Tools 35 or later")
    activity = JAVA / "org/libsdl/app/SDLActivity.java"
    if not activity.is_file():
        raise ValueError(f"Restore SDL's Android activity sources at {JAVA}")
    numbers = dict(re.findall(r"SDL_(MAJOR|MINOR|MICRO)_VERSION\s*=\s*([0-9]+);",
                              activity.read_text()))
    expected = ".".join(numbers.get(key, "") for key in ("MAJOR", "MINOR", "MICRO"))
    if expected != sdl_version:
        raise ValueError(f"SDLActivity requires SDL {expected}, configured library is {sdl_version}")
    return platform, max(versions)[1]


def guard_activity_exit(code):
    """Connect the SDL 3.4.14 template to the Android activity handoff."""
    def once(source, old, new):
        if source.count(old) != 1:
            raise ValueError("Check SDLActivity's lifecycle against SDL 3.4.14")
        return source.replace(old, new)

    code = once(code, "super.onCreate(savedInstanceState);", """super.onCreate(savedInstanceState);
        if (ActivityHandoff.defer(this)) {
            waitingForWorker = true;
            return;
        }""")
    code = once(code, "super.onWindowFocusChanged(hasFocus);",
                "super.onWindowFocusChanged(hasFocus);\n        if (waitingForWorker) return;")
    code = once(code, "protected void onDestroy() {", """protected void onDestroy() {
        if (waitingForWorker) {
            ActivityHandoff.discard(this);
            super.onDestroy();
            return;
        }""")
    code = once(code, "protected static Thread mSDLThread;",
                "private boolean waitingForWorker;\n    protected static Thread mSDLThread;")
    start = code.index("        if (SDLActivity.mSDLThread != null) {", code.index("protected void onDestroy()"))
    end = code.index("        SDLActivity.nativeQuit();", start) + len("        SDLActivity.nativeQuit();")
    if "SDLActivity.mSDLThread.join(1000);" not in code[start:end]:
        raise ValueError("Check the SDLActivity shutdown timeout against SDL 3.4.14")
    code = code[:start] + "        ActivityHandoff.shutdown();" + code[end:]
    code = once(code, "class SDLMain implements Runnable {", """class SDLMain implements Runnable {
    private final SDLActivity owner = SDLActivity.mSingleton;""")
    start = code.index("        SDLActivity.nativeInitMainThread();", code.index("class SDLMain implements"))
    marker = "}  // else: Activity is already being destroyed"
    end = code.index(marker, start) + len(marker)
    if "SDLActivity.mSingleton.finish();" not in code[start:end]:
        raise ValueError("Unexpected SDLActivity completion handler")
    return code[:start] + """        SDLActivity.nativeInitMainThread();
        try {
            if (ActivityHandoff.shouldRun()) owner.main();
        } finally {
            SDLActivity.nativeCleanupMainThread();
            ActivityHandoff.completed(owner);
        }""" + code[end:]


def activity_sources(work):
    """Keep SDL 3.4.14's Java bridge intact in the source snapshot."""
    source = JAVA / "org/libsdl/app/SDLActivity.java"
    code = source.read_text(encoding="utf-8")
    staged = work / source.name
    staged.write_text(guard_activity_exit(code), encoding="utf-8")
    sources = [staged if item == source else item for item in sorted(JAVA.rglob("*.java"))]
    sources.append(Path(__file__).resolve().with_name("ActivityHandoff.java"))
    return sources


def run(*args):
    subprocess.run(args, check=True)


def debug_key(folder):
    # Keep local reinstalls compatible, without touching the user's SDK
    # keystore. These standard debug credentials are only for local builds.
    keys = folder / ".rustv-android"
    keys.mkdir(mode=0o700, exist_ok=True)
    key = keys / "debug.p12"
    if not key.exists():
        with TemporaryDirectory(dir=keys) as temp:
            new = Path(temp) / key.name
            run("keytool", "-genkeypair", "-storetype", "PKCS12", "-keystore", new,
                "-alias", "androiddebugkey", "-dname", "CN=Android Debug,O=Android,C=US",
                "-keyalg", "RSA", "-keysize", "2048", "-validity", "10000",
                "-storepass", "android", "-keypass", "android")
            new.chmod(0o600)
            try:
                os.link(new, key)
            except FileExistsError:
                pass  # A concurrent build created the key.
    return key


def check_library(path, machine, entry):
    with path.open("rb") as stream:
        header = stream.read(20)
    if (header[:6] != b"\x7fELF\x02\x01" or int.from_bytes(header[18:20], "little") != machine
            or int.from_bytes(header[16:18], "little") != 3):
        raise ValueError(f"Unexpected Android ABI in {path}")
    info = subprocess.check_output(["readelf", "-W", "-l", "-d", "--dyn-syms", path],
                                   env=dict(os.environ, LC_ALL="C"), text=True)
    loads = [line.split() for line in info.splitlines() if line.strip().startswith("LOAD ")]
    if not loads or any(int(row[-1], 0) < 16384 or
                        (int(row[1], 0) - int(row[2], 0)) % 16384 for row in loads):
        raise ValueError(f"Expected 16 KiB aligned segments in {path}")
    if not re.search(rf"\bGLOBAL\s+DEFAULT\s+\d+\s+{entry}(?:@.*)?$", info, re.M):
        raise ValueError(f"{path.name} does not export {entry}")
    if entry == "SDL_main" and "Shared library: [libSDL3.so]" not in info:
        raise ValueError("The application must link to SDL3")


def build_apk(compiler, command, code, folder, target, sdk, package, output):
    platform, tools = sdk
    abi, machine = ABIS[target]
    work = code.parent
    main = work / "libmain.so"
    sdl = folder / "libSDL3.so"
    # Append the native entry to the temporary lowered crate, including
    # when main.rv has sibling modules or crate-level attributes.
    with code.open("ab") as stream:
        stream.write(b"\n")
        subprocess.run([compiler, "project", "lower", ANDROID / "entry.rv"],
                       stdout=stream, check=True)
    run(*command, "--crate-type=cdylib", "-Cpanic=abort", "-Cstrip=debuginfo",
        "-Clink-arg=-Wl,-z,max-page-size=16384", "-Clink-arg=-Wl,-soname,libmain.so",
        code, "-o", main)
    check_library(main, machine, "SDL_main")
    check_library(sdl, machine, "JNI_OnLoad")

    classes = work / "classes"
    classes.mkdir()
    run("javac", "-source", "8", "-target", "8", "-Xlint:-options", "-bootclasspath", platform,
        "-encoding", "UTF-8", "-proc:none", "-d", classes, *activity_sources(work))
    run(tools / "d8", "--min-api", "21", "--lib", platform, "--output", work,
        *sorted(classes.rglob("*.class")))
    unsigned, aligned, signed = (work / f"{stage}.apk" for stage in ("base", "aligned", "signed"))
    run(tools / "aapt2", "link", "--manifest", ANDROID / "AndroidManifest.xml",
        "-I", platform, "--min-sdk-version", "21", "--target-sdk-version", "35",
        "--rename-manifest-package", package, "-o", unsigned)
    with ZipFile(unsigned, "a") as apk:
        apk.write(work / "classes.dex", "classes.dex", ZIP_DEFLATED)
        for lib in (sdl, main):
            apk.write(lib, f"lib/{abi}/{lib.name}", ZIP_STORED)
        for notice in [*sorted((ROOT / "port").glob("LICENSE*.txt")),
                       ROOT / "bindings/License.sdl3-sys.md"]:
            apk.write(notice, f"assets/licenses/{notice.name}", ZIP_DEFLATED)
    run(tools / "zipalign", "-P", "16", "4", unsigned, aligned)
    run(tools / "apksigner", "sign", "--ks", debug_key(folder), "--ks-pass", "pass:android",
        "--out", signed, aligned)
    run(tools / "apksigner", "verify", signed)
    run(tools / "zipalign", "-c", "-P", "16", "4", signed)
    shutil.copyfile(signed, output)
    print(f"Verified local {abi} APK for {package} at {output}")
