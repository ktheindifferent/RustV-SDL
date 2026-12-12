# RustV-SDL

A private downstream port of SDL3 for RustV and LanternEngine. This is an independent project. It contains a complete, unmodified SDL source snapshot alongside the RustV implementation. Changes here are for this fork only.

## Build RustV-SDL

Use the [RustV development compiler](https://github.com/ktheindifferent/RustV-dev/tree/6701fa8b0d5b80318627e1888d336d86978e0bd7) or a later version with `build-lib`, `emit-header`, native windows, copies, swaps and repeated fills. This build targets Linux x86-64 with CMake 3.20 or newer, Ninja, a C toolchain and SDL3's Linux build dependencies. No Cargo project is required to build RustV-SDL.

```sh
cmake -S . -B build/port -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DRUSTV_COMPILER=/absolute/path/to/rustv1
cmake --build build/port --target SDL3-shared testautomation rustv-sdl-smoke
ctest --test-dir build/port --output-on-failure -R '^static-renderer$'
(cd build/port/upstream && SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy \
  ./test/testautomation --filter Rect --seed RVSDL3414)
(cd build/port/upstream && SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy \
  ./test/testautomation --filter Audio --seed RVSDL3414)
```

Use `build/port/upstream/libSDL3.a` or `libSDL3.so` with the usual SDL3 headers. The [CMake integration](port/cmake/RustVSDL.cmake) builds the RustV functions, extracts their position-independent object, and inserts it into the SDL static and shared libraries. The [C adapters](port/adapter) translate SDL's pointers, report parameter errors and write results. The original implementations of ported files are excluded from the link.

## What runs in RustV

The [integer](port/src/rect.rv) and [floating-point](port/src/frect.rv) modules replace `src/video/SDL_rect.c`. All ten public rectangle functions and the internal display span call RustV. They cover overlap, intersection, union, clipped point bounds and line clipping. Integer extents exclude the far edge. Continuous coordinates include the far edge. Floating-point lines preserve the rounding of the original single-precision differences and double-precision interpolation.

The [audio mixer](port/src/mixer.rv) replaces `src/audio/SDL_mixer.c`. It mixes unsigned and signed 8-bit samples, signed 16-bit and 32-bit samples and single-precision samples. Both byte orders work. The integer paths use SDL's gain steps and saturation limits. The floating-point paths clamp the final sum to the range −1 through 1. Pass a volume between 0 and 1.

[Random streams](port/src/random.rv) implement the state update, bounded integers and 24-bit fractional draws. SDL owns the default stream and seeds it from the performance counter when requested. [Checksums](port/src/checksum.rv) process arbitrary byte slices with CRC-16, CRC-32 and Murmur3. CRC calculations can resume with the previous result. These two modules replace `SDL_random.c`, `SDL_crc16.c`, `SDL_crc32.c` and `SDL_murmur3.c`.

[Pixel formats](port/src/formats.rv) translate SDL format identifiers and masks in both directions. RustV initializes the layout of each channel, selects a default color space and derives the alpha lane for 8888 formats. [Palette routines](port/src/palette.rv) pack and unpack RGB and RGBA, expand low-bit channels, handle 10-bit color, match indexed colors and generate the 3-3-2 palette. [Color conversions](port/src/color.rv) implement the sRGB and PQ transfer functions and the three-channel primary transform. SDL retains the format cache, palette allocation, fixed coefficient tables and surface maps.

[Surface fills](port/src/fill.rv) clip rectangles in RustV and fill 8, 16, 24 and 32-bit rows. An entire four-bit surface can also be cleared. [Pixel moves](port/src/surface.rv) copy overlapping rectangles in the correct direction, mirror rows and flip images vertically. The same module handles premultiplication for 8888 and four-channel float images, including in-place conversions. These changes replace `SDL_fillrect.c`, `SDL_blit_copy.c` and the selected parts of `SDL_surface.c`.

[Scaling](port/src/scale.rv) uses nearest-neighbor or bilinear sampling. [Fixed-point helpers](port/src/sampling.rv) reproduce the full intermediate precision of SDL's SSE2 path and the two rounding steps of the scalar path. Exact 2× and 4× enlargements have specialized loops. Nearest-neighbor skips redundant work only when the source and destination are independent and the step cannot drift across a pixel boundary. `SDL_stretch.c` still converts formats, validates dimensions and locks the surfaces.

[Presentation](port/src/presentation.rv) computes destination bounds, scaling and offsets for disabled, stretch, letterbox, overscan and integer-scale views. It also computes pixel viewports and clip rectangles. RustV maps window coordinates into game space, maps them back and scales relative input for SDL's mouse and finger event paths. The main view remains the source of mouse coordinates when rendering into a texture.

[Blending](port/src/blend.rv) composes custom blend modes and decodes their six properties, including the seven short public identifiers. The renderer still submits the draw commands. The [CMake overlay](port/cmake/Overlay.cmake) checks the SHA-256 of each replaced source file, substitutes the selected functions and compiles the result in the build directory. Editing the pinned input causes a configuration error.

Window systems, device drivers, the event loop and GPU APIs still use the original SDL code. The RustV compiler still uses a Rust backend. This is a partial port.

## Reproduce the baseline

The [upstream tree](upstream) is [SDL 3.4.14](https://github.com/libsdl-org/SDL/tree/147a8ee32dbf9ac02f3794964490687b6bbda1bc), the release in the engine's locked source package. The source license and author credits are in [LICENSE.txt](upstream/LICENSE.txt) and [CREDITS.md](upstream/CREDITS.md). Keep the [upstream contributor policy](upstream/AGENTS.md) with the snapshot. The RustV implementation is maintained separately and stays out of upstream contributions.

```sh
git rev-parse HEAD:upstream
# 727f1804f6c7ca819501f20a402a6e4f821272e9
cmake -S upstream -B build/reference -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DSDL_X11_XTEST=OFF \
  -DSDL_TESTS=ON -DSDL_STATIC=ON -DSDL_SHARED=ON -DSDL_EXAMPLES=OFF
cmake --build build/reference --target testautomation SDL3-static
(cd build/reference && SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy \
  ./test/testautomation --filter Rect --seed RVSDL3414)
```

The SDK uses static SDL3 on Linux. For the reference tests a shared build also provides a way to compare two independent implementations from a single test program. No LanternEngine or application sources are needed to build the reference library.

Compare the [two builds](tests/compare.py) from the root. The test loads each library by absolute path, calls the public SDL entry points with deterministic data and compares return values, output bytes and error messages. The audio tests include in-place mixing, byte order, untouched trailing bytes, an unsupported format and every pair of signed and unsigned 8-bit samples at each gain. Random tests compare both the returned value and updated seed. Checksum tests include unaligned input, empty buffers, known answers and incremental splits. Run with Python 3.10 or newer.

```sh
python3 tests/compare.py build/reference/libSDL3.so build/port/upstream/libSDL3.so --cases 50000
python3 tests/render.py build/reference/libSDL3.so build/port/upstream/libSDL3.so --cases 10000
python3 tests/pixels.py build/reference build/port/upstream --cases 50000
python3 tests/surface.py build/reference/libSDL3.so build/port/upstream/libSDL3.so --cases 50000
python3 tests/scale.py build/reference/libSDL3.so build/port/upstream/libSDL3.so --cases 50000
SDL_CPU_FEATURE_MASK=-all python3 tests/scale.py build/reference/libSDL3.so build/port/upstream/libSDL3.so --cases 50000
```

The [pixel tests](tests/pixels.py) compare every declared format, synthetic identifiers, historical aliases, packed values, indexed colors, missing channels and invalid input. They also link an [internal color test](tests/colors.c) to each static library to compare single-precision bit patterns, color spaces, alpha masks, dithering and palette properties. Use `--filter Pixels` and `--filter Surface` for SDL's own suites.

The [surface tests](tests/surface.py) check row padding and guard bytes after each fill or flip. They also exercise transparent images, negative strides and linear-light conversions. [Scaling tests](tests/scale.py) cover subrectangles, overlapping copies, one-pixel strips and large dimensions. Compare timings for a 320×180 game canvas with `python3 tests/bench_surface.py build/reference/libSDL3.so build/port/upstream/libSDL3.so --scale 4`. The benchmark reports the median of seven runs per operation and library. Run it on a quiet host.

The [software renderer probe](tests/render.c) runs in a separate process for each library. It compares logical dimensions, viewport bounds, mouse positions, motion vectors, normalized touch input and hashes of read-back RGBA pixels. The three output sizes include portrait and landscape layouts. Use `--filter Render` and `--filter Blending` with the testautomation command above to run SDL's own tests as well.

The RustV implementation in [port](port) is an altered downstream version under the [zlib license](port/LICENSE.txt). No private game sources or assets are included.
