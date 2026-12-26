# SDL compatibility tests

The [baseline guide](../docs/baseline.md) maps reference comparisons to SDL
subsystems. Run the matching test against separate reference and port
builds. Keep fixtures in the test's temporary output directory.

Use [native_abi.py](native_abi.py) for entry points, [binding.py](binding.py)
for client declarations, [event_queue.py](event_queue.py) for queued input
and [wave_files.py](wave_files.py) for audio containers. The C harnesses
and RustV programs provide independent callers.

Use [linux_library.rv](linux_library.rv) to check ELF load segments and
metadata with a RustV host SDK. The [direct build guide](../docs/direct.md)
includes the CMake target for native and cross builds.
