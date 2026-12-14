#!/usr/bin/env python3
"""Link SDL's own automation runner to a WebAssembly build and run it in Chromium."""

import argparse
import html
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PAGE = r"""<!DOCTYPE html><meta charset="utf-8">
<canvas id="canvas"></canvas><pre id="log"></pre>
<script>
function write(text) {
    const line = String(text).replace(/\x1b\[[0-9;]*m/g,'');
    if (/Run Summary:|>>> (?:Suite|Run)|: Failed|Failed=[1-9]|Exit code:|Error -|Couldn't |failed to /i.test(line))
        document.getElementById('log').append(line + '\n');
}
var Module = {
    canvas: document.querySelector('canvas'), arguments: ['--seed', 'RVSDL3414'],
    print: write, printErr: write, onExit: code => write('Exit code: ' + code),
    onAbort: reason => write('Error - ' + reason)
};
window.onerror = message => write('Error - ' + message);
</script><script src="web.js"></script>
"""
DRIVERS = """Module.preRun = [() => {
    ENV.SDL_VIDEO_DRIVER = 'dummy';
    ENV.SDL_AUDIO_DRIVER = 'dummy';
}];
"""


def check_result(dom):
    element = re.search(r'<pre id="log">(.*?)</pre>', dom, re.S)
    if not element:
        raise SystemExit("The browser did not load the test page")
    log = html.unescape(element[1])
    print(log.rstrip())
    totals = re.findall(r"Run Summary:\s*Total=(\d+) Passed=(\d+) Failed=(\d+) Skipped=(\d+)", log)
    if len(totals) != 1 or "Error - " in log or not log.rstrip().endswith("Exit code: 0"):
        raise SystemExit("SDL automation aborted, failed or did not finish")
    total, passed, failed, skipped = map(int, totals[0])
    if failed or total != 376 or passed < 361 or passed + skipped != total:
        raise SystemExit("Unexpected results for the SDL 3.4.14 browser suites")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="tools/cross.sh wasm BUILD --all-devices")
    parser.add_argument("--browser", default=os.environ.get("RUSTV_BROWSER", "chromium"),
                        help="Chromium executable or wrapper")
    parser.add_argument("--test-build", type=Path,
                        help="separate SDL 3.4.14 build providing libSDL3_test.a and test headers")
    args = parser.parse_args()
    browser = shutil.which(args.browser)
    if not browser:
        parser.error("Specify a Chromium executable with --browser")
    build = args.build.resolve()
    test_build = args.test_build.resolve() if args.test_build else build
    libs = [test_build / "libSDL3_test.a", build / "libSDL3.a"]
    if not all(lib.is_file() for lib in libs):
        parser.error("Build the static and test libraries with --all-devices first")
    upstream = Path(os.environ.get("SDL3_SOURCE_DIR", ROOT / "upstream")).resolve()
    sources = sorted((upstream / "test").glob("testautomation*.c"))
    if not sources:
        parser.error("SDL 3.4.14's test sources are required")
    with tempfile.TemporaryDirectory(prefix="rustv-sdl-check-") as tmp:
        work = Path(tmp)
        page = work / "auto.html"
        page.write_text(PAGE, encoding="utf-8")
        (work / "drivers.js").write_text(DRIVERS, encoding="utf-8")
        # Synchronous startup keeps --dump-dom waiting until main() returns.
        subprocess.run([
            "emcc", "-O1", "-I", upstream / "include", *sources, *libs,
            "-sSINGLE_FILE=1", "-sWASM_ASYNC_COMPILATION=0", "-sENVIRONMENT=web",
            "-sASSERTIONS=1", "-sALLOW_MEMORY_GROWTH=1", "-sMAXIMUM_MEMORY=1gb",
            "-sEXIT_RUNTIME=1", "--pre-js", "drivers.js", "-o", "web.js",
        ], cwd=work, check=True)
        run = subprocess.run([
            Path(browser).resolve(), "--headless", "--disable-extensions",
            "--disable-background-networking", "--no-first-run", "--user-data-dir=" + tmp + "/profile",
            "--disable-dev-shm-usage", "--disable-gpu", "--dump-dom", page.as_uri(),
        ], cwd=work, check=True, timeout=360, stdout=subprocess.PIPE, encoding="utf-8")
        check_result(run.stdout)


if __name__ == "__main__":
    main()
