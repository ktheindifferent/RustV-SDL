# SDL compatibility tests

The [baseline guide](../docs/baseline.md) maps reference comparisons to SDL
subsystems. Run the matching test against separate reference and port
builds. Keep fixtures in the test's temporary output directory.

Use [native_abi.py](native_abi.py) for entry points, [binding.py](binding.py)
for client declarations, [event_queue.py](event_queue.py) for queued input
and [wave_files.py](wave_files.py) for audio containers. The C harnesses
and RustV programs provide independent callers.

Run `rustv run tests/channels.rv` from the checkout root to check all
56 generated audio mixes. The [generator](channels.rv) accepts `--write`
after the CLI separator to refresh the file. The [audio comparison](audio.py)
accepts `--runner qemu-aarch64` for [Linux ARM64](../docs/linux-arm64.md#audio-under-qemu).

Run [android_shell.rv](android_shell.rv) and [asyncio.rv](asyncio.rv) on
an emulator with the [Android client commands](../docs/direct.md#run-native-android-tests).
The shell tests cover native file and thread use before Android creates an Activity.

Use [linux_library.rv](linux_library.rv) to check ELF load segments and
metadata with a RustV host SDK. The [direct build guide](../docs/direct.md)
includes the CMake target for native and cross builds.
