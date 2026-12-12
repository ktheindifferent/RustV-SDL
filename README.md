# RustV-SDL

A private downstream port of SDL3 for RustV and LanternEngine. This is an independent project. It contains a complete, unmodified SDL source snapshot alongside the RustV implementation. Changes here are for this fork only.

## Build RustV-SDL

Use the [RustV development compiler](https://github.com/ktheindifferent/RustV-dev/tree/16ebdd6b02aa9f798744a8606140d4e4c3f3f56b) or a later version with `build-lib`, `emit-header`, native views and canonical byte returns. This build targets Linux x86-64 with CMake 3.20 or newer, Ninja, a C toolchain and SDL3's Linux build dependencies. No Cargo project is required to build RustV-SDL.

```sh
cmake -S . -B build/port -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DRUSTV_COMPILER=/absolute/path/to/rustv1
cmake --build build/port --target SDL3-shared testautomation rustv-sdl-smoke
ctest --test-dir build/port --output-on-failure -R '^static-renderer$'
(cd build/port/upstream && SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy \
  ./test/testautomation --filter Rect --seed RVSDL3414)
```

Use `build/port/upstream/libSDL3.a` or `libSDL3.so` with the usual SDL3 headers. The [CMake integration](port/cmake/RustVSDL.cmake) builds the RustV functions, extracts their position-independent object, and inserts it into the SDL static and shared libraries. The [C adapters](port/adapter) translate SDL's pointers, report parameter errors and write results. The original implementations of ported files are excluded from the link.

## What runs in RustV

The [integer](port/src/rect.rv) and [floating-point](port/src/frect.rv) modules replace `src/video/SDL_rect.c`. All ten public rectangle functions and the internal display span call RustV. They cover overlap, intersection, union, clipped point bounds and line clipping. Integer extents exclude the far edge. Continuous coordinates include the far edge. Floating-point lines preserve the rounding of the original single-precision differences and double-precision interpolation.

Window systems, device drivers, the event loop and GPU APIs still use the original SDL code. The RustV compiler still uses a Rust backend. This is a partial port.

## Reproduce the baseline

The [upstream tree](upstream) is [SDL 3.4.14](https://github.com/libsdl-org/SDL/tree/147a8ee32dbf9ac02f3794964490687b6bbda1bc), the release in the engine's locked source package. The source license and author credits are in [LICENSE.txt](upstream/LICENSE.txt) and [CREDITS.md](upstream/CREDITS.md). Keep the [upstream contributor policy](upstream/AGENTS.md) with the snapshot. The RustV implementation is maintained separately and stays out of upstream contributions.

```sh
git rev-parse HEAD:upstream
# 727f1804f6c7ca819501f20a402a6e4f821272e9
cmake -S upstream -B build/reference -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DSDL_X11_XTEST=OFF \
  -DSDL_TESTS=ON -DSDL_SHARED=ON -DSDL_EXAMPLES=OFF
cmake --build build/reference --target testautomation
(cd build/reference && SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy \
  ./test/testautomation --filter Rect --seed RVSDL3414)
```

The SDK uses static SDL3 on Linux. For the reference tests a shared build also provides a way to compare two independent implementations from a single test program. No LanternEngine or application sources are needed to build the reference library.

Compare the [two builds](tests/compare.py) from the root. The test loads each library by absolute path, calls the public SDL entry points with deterministic data and compares return values, output bytes and error messages. Run it with Python 3.

```sh
python3 tests/compare.py build/reference/libSDL3.so build/port/upstream/libSDL3.so --cases 50000
```

The RustV implementation in [port](port) is an altered downstream version under the [zlib license](port/LICENSE.txt). No private game sources or assets are included.
