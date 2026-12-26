# Compare RustV-SDL with SDL 3.4.14

Start at the [repository root](../README.md). Prepare the
[port with upstream headers](../README.md#build-with-the-upstream-headers-and-tests)
in `build/port`. The commands below use a separate `build/reference` tree for
the original implementation. The [implementation guide](implementation.md)
describes the matching RustV source and intentional behavior differences.

- [Reference sources and comparison commands](#reference-sources-and-comparison-commands)
- [Surface copies and drawing](#surface-copies-and-drawing)
- [Events, time and controllers](#events-time-and-controllers)
- [Audio mixing and routing](#audio-mixing-and-routing)
- [Pixels and scaling](#pixels-and-scaling)
- [Streams and WAVE files](#streams-and-wave-files)
- [Bitmaps, video and rendering](#bitmaps-video-and-rendering)

## Reference sources and comparison commands

The [upstream tree](../upstream) is [SDL
3.4.14](https://github.com/libsdl-org/SDL/tree/147a8ee32dbf9ac02f3794964490687b6bbda1bc), the
release in the engine's locked source package. The source license and author credits are in
[LICENSE.txt](../upstream/LICENSE.txt) and [CREDITS.md](../upstream/CREDITS.md). Keep the
[upstream contributor policy](../upstream/AGENTS.md) with the snapshot. The RustV implementation
is maintained separately and stays out of upstream contributions.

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

The SDK uses static SDL3 on Linux. For the reference tests a shared build also provides a way to
compare two independent implementations from a single test program. No LanternEngine or
application sources are needed to build the reference library.

Native RustV probes exercise the SDK's checked slices for [audio queues](../tests/audio_queue.rv),
[streamed clips](../tests/clip_stream.rv), [WAVE playback](../tests/wave.rv), [stream I/O](../tests/io_stream.rv),
[bitmaps](../tests/bmp.rv), [video strips](../tests/frame.rv), [event deadlines](../tests/event_deadline.rv),
[display modes](../tests/display_modes.rv), [surface layout](../tests/surface_layout.rv),
[texture grids](../tests/texture_grid.rv), [virtual gamepads](../tests/virtual_gamepad.rv)
and [storage](../tests/storage_plan.rv). The [shared test helper](../tests/slice_probe.py)
generates the slice API, lowers each probe with the same RustV driver and invokes
the host `rustc` with integer overflow checks enabled. Generated code stays in
a temporary directory. The C programs still test the public SDL ABI separately.

Compare the [two builds](../tests/compare.py) from the root. The test loads each library by
absolute path, calls the public SDL entry points with deterministic data and compares return
values, output bytes and error messages. The audio tests include in-place mixing, byte order,
untouched trailing bytes, an unsupported format and every pair of signed and unsigned 8-bit
samples at each gain. Random tests compare both the returned value and updated seed. Checksum
tests include unaligned input, empty buffers, known answers and incremental splits. Run with
Python 3.10 or newer.

```sh
rustv run tests/channels.rv -- --check
python3 tests/audio.py build/reference build/port/upstream --cases 50000
python3 tests/audio_queue.py build/reference build/port/upstream --sanitize --compiler /absolute/path/to/rustv1
python3 tests/clip.py build/reference build/port/upstream/rustv
python3 tests/clip.py build/reference build/port/upstream/rustv --stream --compiler /absolute/path/to/rustv1
python3 tests/rotate.py build/reference build/port/upstream
python3 tests/convert.py build/reference build/port/upstream
python3 tests/blit.py build/reference build/port/upstream
python3 tests/blit_public.py build/reference build/port/upstream
python3 tests/indexed.py build/reference build/port/upstream
python3 tests/packed.py build/reference build/port/upstream
python3 tests/alpha.py build/reference build/port/upstream
python3 tests/dispatch.py build/reference build/port/upstream
python3 tests/rle.py build/reference build/port/upstream
python3 tests/half.py build/port/upstream
python3 tests/draw.py build/reference build/port/upstream
python3 tests/triangle.py build/reference build/port/upstream
python3 tests/render.py build/reference/libSDL3.so build/port/upstream/libSDL3.so --geometry --cases 10000
python3 tests/render.py build/reference/libSDL3.so build/port/upstream/libSDL3.so --grid --cases 10000 --compiler "$RUSTV_COMPILER"
python3 tests/pen.py build/reference build/port/upstream
python3 tests/ticks.py build/reference build/port/upstream --sanitize
python3 tests/calendar.py build/reference build/port/upstream --sanitize
python3 tests/events.py build/reference build/port/upstream --sanitize --compiler "$RUSTV_COMPILER"
python3 tests/event_queue.py build/reference build/port/upstream --sanitize --compiler "$RUSTV_COMPILER"
python3 tests/touch.py build/reference build/port/upstream
python3 tests/mouse.py build/reference build/port/upstream
python3 tests/keyboard.py build/reference build/port/upstream
python3 tests/gamepad.py build/reference build/port/upstream --compiler "$RUSTV_COMPILER"
python3 tests/compare.py build/reference/libSDL3.so build/port/upstream/libSDL3.so --cases 50000
python3 tests/render.py build/reference/libSDL3.so build/port/upstream/libSDL3.so --cases 10000
python3 tests/pixels.py build/reference build/port/upstream --cases 50000
python3 tests/surface.py build/reference/libSDL3.so build/port/upstream/libSDL3.so --cases 50000 --compiler "$RUSTV_COMPILER"
python3 tests/scale.py build/reference/libSDL3.so build/port/upstream/libSDL3.so --cases 50000
python3 tests/stretch.py build/reference/libSDL3.so build/port/upstream/libSDL3.so
python3 tests/video_scale.py build/reference/libSDL3.so build/port/upstream/libSDL3.so
SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy SDL_RENDER_DRIVER=software build/port/upstream/test/testyuv --automated
python3 tests/video.py build/reference/libSDL3.so build/port/upstream/libSDL3.so
SDL_CPU_FEATURE_MASK=-all python3 tests/video.py build/reference/libSDL3.so build/port/upstream/libSDL3.so
python3 tests/frame.py /absolute/path/to/rustv1 build/port/upstream
python3 tests/texture.py build/reference build/port/upstream
python3 tests/io_stream.py build/reference build/port/upstream --sanitize --compiler /absolute/path/to/rustv1
python3 tests/wave_save.py build/reference build/port/upstream
python3 tests/wave_files.py build/reference build/port/upstream --compiler /absolute/path/to/rustv1
python3 tests/bmp.py build/reference build/port/upstream --compiler /absolute/path/to/rustv1
SDL_CPU_FEATURE_MASK=-all python3 tests/scale.py build/reference/libSDL3.so build/port/upstream/libSDL3.so --cases 50000
```

## Surface copies and drawing

Run `python3 tests/bench_surface.py build/reference/libSDL3.so build/port/upstream/libSDL3.so
--triangles` for median CPU time per pair of triangles on a 320 by 180 target. The workload
covers solid fills, gradients, direct copies, alpha blending and per-vertex tints. Each pair
uses two separate draw calls to keep SDL's rectangle shortcut out of the measurement.

The [raw conversion test](../tests/convert.py) links the RustV object and the original SDL
library into one program. It compares all 47 × 47 source and target formats in all nine pairs of
color spaces, below and at the transfer table threshold. Each pass checks 39,762 conversions and
32,319,315 output bytes, plus guard bytes. The second pass disables SDL CPU features. Invalid
dimensions, partial rows and short workspaces must leave the destination untouched.

The same test checks [clipped copies](../tests/window.c) against a full draw in the original
SDL. `sdl_blit_window` takes the size of the complete destination and the offset of the visible
region. It advances the original fixed-point sampler over the invisible rows and columns. The
25,200 comparisons cover all 30 integer formats, seven blend modes and four combinations of row
direction. They check guard bytes and rejected windows as well.

The [packed color probe](../tests/packed.py) calls `SDL_CalculateBlitN` directly for 25 sources
and 26 targets with the CPU features detected and with them disabled. Its 49,400 cases cover the
selected converters and the requests they delegate. Inputs include reversed rows and color keys
with different alpha values. A separate bounds test shortens each of the two spans one byte at a
time. Run `python3 tests/bench_surface.py build/reference/libSDL3.so
build/port/upstream/libSDL3.so --packed` to compare six 320×180 conversions on your CPU.

The [dispatch tests](../tests/dispatch.py) check all 168 entries of the original generated table
and unsupported combinations in 47,108 requests. A further 53,356 surface pairs exercise
mapping, two copies with different offsets on each pair and the RLE path. The [bounds
test](../tests/dispatch_bounds.c) checks negative pitches and offsets beyond 2 GiB without
needing a huge allocation. It also tests a simulated lean build, invalid dimensions, unsupported
paths and padded rows.

The [sprite cache test](../tests/rle.py) compares 10,305 draws with the original library,
including cache rebuilds after locking and editing, empty rows and widths up to 65,539 pixels.
The [standalone tests](../tests/rle_bounds.c) cover truncated buffers, reversed rows and
malformed runs. Run `python3 tests/bench_surface.py build/reference/libSDL3.so
build/port/upstream/libSDL3.so --rle` to measure repeated draws after encoding. On the
development machine, the row index saved time on the last eight rows of a 4,096-row image. The
original library drew the first eight rows and full frames faster.

The [alpha comparison](../tests/alpha.py) checks 70,200 transfers under detected and scalar CPU
policies. The [reference helper](../tests/alpha_reference.h) uses SDL's channel macros for the
two corrected paths described above. The other cases run the original function directly. The
[independent arithmetic check](../tests/alpha_bounds.c) covers every combination of 8-bit
source, background and opacity. It also checks guard bytes, short spans, unaligned pixels and
reversed rows. Run the surface benchmark with `--alpha` for six 320×180 blends.

The [indexed probe](../tests/indexed.py) compares 21,840 dispatch decisions against the two
original SDL functions, including 12,856 requests they delegate. It checks pixel bytes for
supported copies with positive and negative pitches, except for packed 2- and 4-bit alpha. A
second pass compares 16,800 public surface crops, including those alpha cases, against expanded
`INDEX8` rows. It covers every leading bit offset, 26 target formats, color keys, palette edits
and padded rows. The [slice checks](../tests/indexed_bounds.c) exercise short input and output
buffers, malformed palettes, invalid bit counts and guard bytes.

The [fallback copy probe](../tests/blit.py) compares 94,032 operations, including sRGB copies
just below and at the table threshold. The [public API probe](../tests/blit_public.py) compares
6,817 conversions and clipped or scaled copies through SDL's usual dispatch, including reuse of
a surface mapping. Both check destination bytes, padding and guard regions. The [binary16
probe](../tests/half.py) exercises all 65,536 encodings and 190,464 values at or beside rounding
boundaries. For comparison timings, run `python3 tests/bench_surface.py
build/reference/libSDL3.so build/port/upstream/libSDL3.so --blit`.

The [drawing probe](../tests/draw.py) calls all ten point, line and blended fill entry points.
It checks 111,360 batches across 29 pixel formats and eight blend settings, including errors,
clipped and repeated endpoints, shared corners, multiple overlapping fills, row padding and
guard bytes. Each renderer also compares the four ordinary and premultiplied alpha and additive
modes with scalar arithmetic for every 8-bit source, destination and opacity combination per
channel. The [renderer probe](../tests/render.c) selects SDL's three line methods on different
outputs to check their interaction with logical scaling, viewports and render targets.

Use `python3 tests/bench_surface.py build/reference/libSDL3.so build/port/upstream/libSDL3.so
--draw` for median CPU milliseconds on a 320 by 180 canvas. It draws 1,024 points, a strip of
320 vertices or one full surface. Run the comparison several times under similar load before
interpreting small differences.

The [triangle probe](../tests/triangle.py) compares 49,152 operations across indexed, RGB332,
RGB565, BGR565, 16-bit alpha, RGB24, BGR24, 32-bit and ARGB2101010 surfaces. It compares the
result, error, guard bytes, padding and every destination pixel. It includes signed texture
coordinates, clamp and wrap addressing, color keys, edge clipping, degenerate triangles and
overflow. The [public geometry test](../tests/geometry.c) checks the shared edge of two
translucent triangles, then compares 10,000 complete frame hashes across 40,000 triangles queued
with `SDL_RenderGeometry`.

The [rotation probe](../tests/rotate.py) runs 32,768 operations against each static build. It
checks fractional pivots, negative angles, exact quarter-turns, angles just below and above 90
degrees, both flips, alpha, indexed pixels and non-contiguous source rows. It compares the full
output along with its bounds, factors, color key and blend mode. A guard-row regression checks
that a fill still reaches the last visible row after rotation. Separate calls check short
buffers and invalid geometry.

## Events, time and controllers

The [pen probe](../tests/pen.py) sends 4,096 two-pen strokes, changes proximity and eraser state
mid-stroke, and checks polling and event records under all four combinations of mouse and touch
emulation.

The [timer tests](../tests/ticks.py) substitute a performance counter and a simulated sleeper
with the linker’s `--wrap` option on Linux. Both arithmetic modes run through the SDL entry
points. They check over two million conversions with an independent wide-integer calculation and
compare 48,000 sleep traces. A further 2,048 waits cross the counter boundary where an absolute
deadline could wrap.

The [calendar tests](../tests/calendar.py) cover eight complete 400-year cycles including year
zero. They check 213,503 noon timestamps, offset arithmetic, leap seconds and 100,000 FILETIME
pairs against the two static builds. On a Unix host with timezone data, the shared-library
checks compare 12,037 UTC timestamps and 48,148 local conversions with Python’s `datetime` and
`zoneinfo`. These include fractional hours, changes of daylight-saving time, the first and last
signed nanosecond, and the two neighboring dates that must fail.

The [event tests](../tests/events.py) compare 65,539 type values, 307,200 window state
transitions, queue ordering and both watcher priorities. They check six pinch lookups against
the actual target in two windows. With a window manager, pass `--window` to also exercise focus
transfer, maximize, minimize, restore, fullscreen and the exact size after returning to windowed
mode. The other cases use dummy drivers.

The [queue tests](../tests/event_queue.py) compare [8,463 event
descriptions](../tests/event_description.c), 3,168 device polling deadlines, every event mask,
gamepad dependencies and 30,000 mixed queue operations. They also check that rejecting a
32,769-ID request leaves the pool intact. Eight threads allocate all 32,768 IDs with no overlap
in each of sixteen fresh processes. With `--sanitize` both test scripts instrument the probe and
any fallback C code. When DBus is part of the SDL build, the queue probe uses `pkg-config` for
its include paths.

The [touch probe](../tests/touch.py) compares complete contact and synthetic pointer events for
eight combinations of the mouse, pen and touch hints. It checks which finger records survive
after each step, including contacts with identical low bits on two devices.

The [mouse probe](../tests/mouse.py) compares events and polled state under four combinations of
motion and wheel quantization. It exercises capture, confinement, focus, touch synthesis,
relative input and a custom transform. Separate boundary cases check timeout, radius, click
saturation and 4,000 quarter-pixel movements.

The [keyboard probe](../tests/keyboard.py) checks all 512 positions against all 65,536 modifier
masks. It compares digests by key, custom layout, Unicode block and event stream. Another 168
synthetic maps each run with 14 hint settings. Mixed Thai and Latin keys exercise the order of
detection. Each number-row variant changes one shifted or unshifted digit. The event tests
include releases, repeats, ignored modifiers and multiple input sources.

The [controller tests](../tests/gamepad.py) attach a virtual joystick to both libraries, load
six mappings, sweep every signed 16-bit value on each axis, and compare every logical button,
axis and queued gamepad event in order. Timestamps and hardware ids are excluded. A separate
[bounds probe](../tests/gamepad_bounds.c) checks 3,013 pairs of token lengths, short buffers and
invalid inputs against the RustV object. It covers 580 combinations of hint syntax and output
capacity, plus legacy Windows IDs. The [database probe](../tests/gamepad_hints.c) checks
defaults, negation, precedence and remapping through the public API. The [virtual controller
probe](../tests/virtual_gamepad.c) compares 192 layouts, including sparse masks, fewer physical
slots than set bits, and devices with a single trigger. The portable test checks 23,680 layouts
and their control positions. Add `--no-virtual` to check parsing, mappings and the portable
logic on a Linux engine build without the virtual driver.

## Audio mixing and routing

The [audio tests](../tests/audio.py) link a [probe](../tests/audio.c) to each static library and
compare the exact output, frame counts and cursor offsets. Six groups cover sample formats, maps
and gain, fixed-point arithmetic, filter output, one-shot conversion and streamed playback.
Tests run first with normal CPU detection and then with `SDL_CPU_FEATURE_MASK=-all`. This
exercises both rounding paths on x86-64. Use the [ARM64 instructions](linux-arm64.md#audio-under-qemu)
to exercise NEON and scalar rounding in a cross build. For timings, run `python3 tests/bench_audio.py
build/reference build/port/upstream` on a quiet system. It reports the median time for 1,024
frames in microseconds. The RustV code has no hand-written assembly.

The [routing probe](../tests/audio_route.c) compares mapped audio against copies with the
channels arranged by hand before resampling. It checks 2,880 combinations of channel count, map,
rate, input block and read size, including borrowed buffers. Stock SDL differs on 1,176 cases on
x86-64. The port must match all 2,880 in both scalar and accelerated builds. The randomized
stream suite also compares against prearranged native float input where SDL can bypass
the channel map. Downmixing already applies the map, so those cases preserve SDL's original
buffer layout and rounding order.

The [incremental probe](../tests/clip_stream.c) tests 50,000 short and 1,000 long recordings by
default. It compares the available byte count and each drained block with an independent SDL
stream, then compares those same bytes with a whole-file conversion. The slice checks exercise
very large input plans without allocating them, invalid cursors, short buffers and rejected
writes.

The [device test](../tests/audio_device.c) swaps the channels and applies half gain to 4,800
stereo frames. It verifies that reading, clearing and destroying a stream release each borrowed
buffer once. The desktop and Android clients also open a paused dummy device, play queued
samples, pause again and repeat after shutting down the audio subsystem.

The [queue tests](../tests/audio_queue.py) verify 101,760 windows against an uninterrupted
recording, cover silent padding and multiple rates, and require all 40 borrowed buffers to be
released exactly once. The Rust slice probe checks 38,016 partial reads, overlapping history,
invalid requests and byte count limits. Use `--sanitize` for address and undefined behavior
checks on the probe and fallback C code.

The [clip comparison](../tests/clip.c) links the standalone RustV object to the unmodified
reference library. It checks short and multi-block buffers against `SDL_ConvertAudioSamples`,
including sizes just below, at and just above the chunk size. It also checks scratch capacity,
unaligned IO, buffer guards and invalid layouts.

## Pixels and scaling

The [pixel tests](../tests/pixels.py) compare every declared format, synthetic identifiers,
historical aliases, packed values, indexed colors, missing channels and invalid input. They also
link an [internal color test](../tests/colors.c) to each static library to compare
single-precision bit patterns, color spaces, alpha masks, dithering and palette properties. It
checks 22,528 matrix lookups, including absent combinations, signed zeros, alignment and the
lifetime of a previously returned table. Use `--filter Pixels` and `--filter Surface` for SDL's
own suites.

The [stretch tests](../tests/stretch.py) compare each pixel of 5,184 crops in all 54 indexed,
packed and array formats. They include 720 controls against SDL. The port corrected 2,447 copies
where a byte-based fallback lost part of a pixel or misread a packed index. The tests also check
2,016 tightly packed crops and 952 overlapping draws. Another 2,592 conversions use aligned rows
as the reference for images with unusual padding. The [bounds test](../tests/stretch_bounds.c)
covers truncated buffers, offsets above 2 GiB and odd-width P010 strides. The [video scaling
tests](../tests/video_scale.py) compare 288 complete and 864 partial frames in eight formats.

## Streams and WAVE files

The [stream tests](../tests/io_stream.py) compare 62,567 operations with stock SDL, including
short integer reads, stream properties and ownership transfer. The [callback
tests](../tests/io_file.c) exercise 240 transfer pairs, interrupted operations, early failures
and an append from the buffer being grown. The [slice tests](../tests/io_stream.rv) run with
overflow checks and cover 8,192 integer conversions, sign extension, chunk growth, signed offset
extremes and 100,000 one-byte reads. Add `--sanitize` to instrument the probe and any fallback C
adapters.

The [WAVE tests](../tests/wave_files.py) generate encoded streams and expected samples
separately. They compare 3,452 files against stock SDL and check another 504 cases including
partial ADPCM blocks against the independent decoder. They also reject 700 invalid files. The
[stream tests](../tests/wave.c) vary the read size down to one byte, inject interruptions, load
a file at a nonzero offset and check whether SDL closes it. Add `--sanitize` to instrument the
probe and any fallback C code. The [slice tests](../tests/wave.rv) check all 4,656 files and
verify guard bytes and incorrect output lengths. They also compare 1,381 stereo clips against
independently computed float samples and check 2,444 rejected game assets.

The [writer test](../tests/wave_save.py) assembles 1,152 files independently and checks exact
header and sample bytes, including padding. It covers all eight input sample formats, all eight
speaker layouts, in-place expansion, empty files and size limits. Stock SDL and the port read
every file back.

## Bitmaps, video and rendering

[Bitmap tests](../tests/bmp.py) generate 2,508 linear images, 1,012 RLE images and 1,533
malformed files without an image library. The [stream probe](../tests/bmp.c) checks stock SDL on
valid linear files, compares 1,015,688 saved bytes, exercises short writes at every offset and
guards the input, output and work buffers. It tests HDR10 saves against SDL’s tone-mapped
conversion. [SDK tests](../tests/bmp.rv) use the same matrices with safe Rust slices. Add
`--sanitize` to instrument the probe and any fallback C code with AddressSanitizer and
UndefinedBehaviorSanitizer.

[Software texture tests](../tests/texture.py) compare 3,850 uploads against the original library
byte for byte. The original full-frame copy ignores row padding on IYUV, YV12, NV12 and NV21.
All 748 such cases here disagree with a sample-by-sample reconstruction. RustV matches that
reconstruction, including 18,139 further cases with odd rectangles, reversed rows and P010. The
same oracle checks 12,565 patches through the SDK interface. The tests also exercise 1,496
whole-texture locks, 128 overlapping updates, 160 changing crop destinations and 136 public
software renderer presentations. The C harness checks short planes and invalid pitches without a
window or physical device.

[Video conversions](../tests/video.py) check 3,456 changes of layout and depth, 8,316
overlapping copies, 7,668 encoded frames and 12,780 decodes. The original P010 copy writes only
half of each luma row. For odd-width packed input, the original planar conversion can select the
unused second luma slot at the right edge. The tests check actual component positions for each
case. They also exercise extreme color samples where a lookup table can wrap or a signed 16-bit
sum can overflow. For example, the same row of 33 BT.601 limited-range pixels with Y=255, U=255
and V=128 produced blue values of 0 and 24 on an SSE2 machine. RustV clamps blue to 255 across
the row.

[Strip tests](../tests/frame.rv) compare the checked RustV slices and C interfaces with
conversions assembled from complete frames. All 6,776 comparisons include a second pass with
short buffers. The test also checks sizes beyond 4 GiB without allocating the frames.

The [surface tests](../tests/surface.py) check row padding and guard bytes after each fill or
flip. They also exercise transparent images, negative strides and linear-light conversions.
[Scaling tests](../tests/scale.py) cover subrectangles, overlapping copies, one-pixel strips and
large dimensions. Compare timings for a 320×180 game canvas with `python3 tests/bench_surface.py
build/reference/libSDL3.so build/port/upstream/libSDL3.so --scale 4`. The benchmark reports the
median of seven runs per operation and library. Run it on a quiet host.

[Resizable panels](direct.md#draw-a-resizable-texture-panel) use the same [RustV
split](../port/src/texture_grid.rv) for stretched and tiled textures. The [panel
test](../tests/grid.c) compares 10,000 textures and 10,000 surfaces with SDL. The [standalone
SDK test](../tests/texture_grid.rv) checks 40,960 splits of each kind, including overlapping
borders.

Linux, Windows, Android and Emscripten share the [surface](../port/adapter/RustV_surface.rv),
[pixel](../port/adapter/RustV_pixels.rv), [rotation](../port/adapter/RustV_rotate.rv) and
[software rendering](../port/adapter/SDL_render_sw.rv) modules. Use [the layout
helper](direct.md#plan-the-storage-for-a-surface) to calculate the pitch and allocation size for
a packed or indexed surface. A [standalone test](../tests/surface_layout.rv) checks both 32-bit
and 64-bit limits without allocating the images.

The [software renderer probe](../tests/render.c) runs in a separate process for each library. It
compares logical dimensions, viewport bounds, mouse positions, motion vectors, normalized touch
input and hashes of read-back RGBA pixels. The three output sizes include portrait and landscape
layouts. Use `--filter Render` and `--filter Blending` with the testautomation command above to
run SDL's own tests as well.
