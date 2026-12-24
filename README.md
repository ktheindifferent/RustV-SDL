# RustV-SDL

RustV-SDL is a downstream port of SDL3 for RustV and LanternEngine.
The [RustV standard library](https://github.com/ktheindifferent/RustV/tree/main/stdlib)
pins this repository at `stdlib/rustv-sdl`. Edit the [portable functions](port/src),
[native implementation](port/adapter) and [client declarations](bindings/native)
here. RustV uses the same source revision for the language interfaces and
the native SDL library. The [upstream snapshot](upstream) stays unmodified.

The 0.1.0 development line uses the compiler and importer from the same
RustV checkout. Run `make build/rustv1 build/rustv-import build/sdk.version`
in that checkout and set `RUSTV_COMPILER` to its absolute `build/rustv1`
path. Keep the matching `rustv-import` alongside it.

## Build RustV-SDL

The [direct build](docs/direct.md) creates SDL 3.4.14 from RustV source alone.
It needs no upstream checkout, SDL development headers or Cargo dependencies.
Run these commands on a Linux x86-64 host with the regular RustV 0.1.0-dev SDK,
CMake 3.20 or later, Ninja, an edition 2024 Rust backend and a system linker.

```sh
export RUSTV_COMPILER=/absolute/path/to/rustv1
cmake -S port/cmake -B build/direct -G Ninja -DRUSTV_SDL_TARGET=linux
cmake --build build/direct
cmake --install build/direct --prefix "$PWD/build/local"
```

Add `-DRUSTV_SDL_BINDINGS=ON` for the [native client bindings](docs/direct.md#compile-a-native-rustv-client).
The [client helper](tools/client.py) builds a single `.rv` file or a native module tree.
The [surface example](bindings/examples/surface.rv) sends a user event and
round-trips an RGBA pixel. Both the library and the application can build
offline without Cargo, an SDL checkout or C headers.
The [Vulkan test](docs/direct.md#check-the-vulkan-driver-from-rustv)
uses that same binding for offscreen pixel checks, GPU fences, window
resizes and paired presentation.
The [palette example](bindings/examples/palette.rv) runs on desktop, in a
[browser](docs/direct.md#run-the-same-app-in-a-browser) and on Android.
To [build a local APK](docs/direct.md#build-a-local-android-app), keep the
Java activity sources from the bundled SDL snapshot.

Choose [`linux-arm64`](docs/linux-arm64.md), [`linux-riscv64`](docs/linux-riscv64.md),
`windows`, `android`, `android-x86_64` or `wasm` with a matching cross toolchain.
The [guide](docs/direct.md) also shows how to select the smaller engine
profile and link the static build directly into an existing Cargo application.

## Build with the upstream headers and tests

Use [RustV 0.1.0-dev](https://github.com/ktheindifferent/RustV/tree/main) with `rustv1` and `rustv-import` from the same SDK. This build targets Linux x86-64 with CMake 3.20 or newer, Ninja, a C toolchain, an edition 2024 `rustc` and SDL3's Linux build dependencies. The build uses no Cargo project or external Rust crates.

```sh
cmake -S . -B build/port -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DRUSTV_COMPILER=/absolute/path/to/rustv1
cmake --build build/port --target SDL3-shared testautomation testyuv rustv-sdl-smoke rustv-sdl-native-abi rustv-sdl-platform
ctest --test-dir build/port --output-on-failure -R '^(static-renderer|native-abi|linux-platform)$'
(cd build/port/upstream && SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy \
  ./test/testautomation --filter Rect --seed RVSDL3414)
(cd build/port/upstream && SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy \
  ./test/testautomation --filter Audio --seed RVSDL3414)
```

Use `build/port/upstream/libSDL3.a` or `libSDL3.so` with the usual SDL3 headers. The [CMake integration](port/cmake/RustVSDL.cmake) builds the RustV functions, extracts their position-independent object, and inserts it into the SDL static and shared libraries. The [native adapters](port/adapter) translate SDL's pointers, report parameter errors and write results. With the [matching desktop configuration](docs/linux.md), both libraries use RustV for every SDL subsystem. The full static build contains 36 RustV objects, and the smaller engine build contains 29. The remaining C objects contain only compile-time ABI checks when the backend supports C variadic functions or the x86-64 System V entry points. On other configurations CMake selects the matching set of drivers and fallbacks. Check the configuration log before testing the port.

For a native-only SDL implementation, configure with `-DRUSTV_SDL_VARIADIC=ON` and add `--require-rustv` to the [native ABI test](tests/native_abi.py) or [Cargo binding check](tests/binding.py). By default CMake probes the compiler's variadic support, then the [System V implementation](port/adapter/sysv_args.rv) for stable backends. `SYSV` forces that implementation. `OFF` selects C variadic entry points for compatibility testing. The strict check rejects both leftover SDL implementations and code in the header-check objects. This check covers SDL itself. The application still calls platform libraries such as glibc.

For Android arm64 and x86-64, Emscripten and MinGW-w64, use the [cross-build guide](docs/cross.md).
The Android and Win64 presets use six RustV objects for the entire SDL3
library and the single-threaded browser configurations use eight. Use
`--all-devices` to include the optional SDL device drivers. The build helper
verifies the archive members. The guide covers the Cargo binding, Android
JNI and shared library, Windows DLL and comparisons against upstream SDL.

## Link a local Cargo application

For a Linux x86-64 project that uses `sdl3-sys` with `build-from-source-static` and SDL 3.4.14, run the [local Cargo helper](tools/cargo.sh) from the consuming project. For example, in a LanternEngine checkout run

```sh
export RUSTV_COMPILER=/absolute/path/to/rustv1
port=/absolute/path/to/RustV-SDL
"$port/tools/cargo.sh" test --locked --lib
python3 "$port/tests/binding.py" target/rustv-sdl/debug
```

Set `RUSTV_SDL_DIRECT=1` for the [standalone Cargo build](docs/direct.md#use-the-library-in-cargo).
This uses the smaller engine device set and passes Cargo the exact selected
SDL library. Add `RUSTV_SDL_BINDINGS=1` to build the client declarations
from RustV too. Omit both variables for the workflow above.

By default the helper selects the [CMake toolchain](port/cmake/Cargo.cmake) for this invocation. Cargo keeps the application’s lockfile, features and ordinary source dependencies. The toolchain disables XTest, uses static SDL and registers the port and compilers as build inputs. Set `RUSTV_SDL_TARGET_DIR` to choose another dedicated Cargo cache. The Cargo helper accepts `RUSTV_SDL_VARIADIC=ON` or `OFF` in the environment. The [binding check](tests/binding.py) reads the actual static archives and Rust bindings. It rejects missing or duplicate members, linked originals and mismatched RustV objects.

The [direct Cargo guide](docs/direct.md#use-the-library-in-cargo) also
covers Linux ARM64 and RISC-V, Win64 GNU and MSVC clients, Android ARM64
and x86-64, and Emscripten. Use `RUSTV_SDL_DIRECT=1` for those builds.

## What runs in RustV

The [native modules](port/adapter/abi.rv) implement C ABI entry points in RustV’s native profile. The [native build](port/cmake/Native.cmake) lowers these modules into the build tree with `rustv1 project emit`. The Rust backend compiles position-independent `no_std` objects shared by both libraries. It calls SDL’s allocator and platform math library. [Dynamic dispatch](port/adapter/SDL_dynapi.rv) implements the versioned jump table, concurrent initialization and selection of an external SDL provider. Its [test](tests/dynamic.c) compares every valid byte prefix and 1,270 function slots with the original.

- [Image codecs](port/adapter/SDL_stb.rv) share the PNG reader and writer
  and JPEG pixel conversion on Linux, Windows, Android and Emscripten. The
  driver takes SDL structures from each target and resolves its entry points
  with [the common naming rules](port/adapter/api_names.rv). The PNG writer
  preserves full dimensions, respects row pitch and rejects partial writes.
  Run the [memory stream tests](docs/direct.md#compile-a-native-rustv-client)
  with the native bindings.
- [Atomics](port/adapter/atomic.rv) cover signed, unsigned and pointer operations, memory barriers and spinlocks. The exchange and addition calls return the previous value.
- [Dictionaries](port/adapter/hashtable.rv) use Robin Hood hashing with backward-shift deletion and optional SDL read/write locks. Rehashing preserves caller-owned keys and values. Replacement and removal call the registered destructor.
- [Memory](port/adapter/memory.rv) handles overlapping moves, byte and word fills, aligned allocations, padding and overflow checks.
- [Ordering](port/adapter/sort.rv) handles ordinary and userdata callbacks on arbitrary records. Short arrays use insertion sort and larger arrays use an in-place heap. Search returns a pointer into the caller’s original records.
- [Lists](port/adapter/lists.rv) manage SDL nodes, preserving caller ownership of entries. [Identifiers](port/adapter/identifiers.rv) implement GUID conversion and independent tokenizer cursors. [Standard operations](port/adapter/standard.rv) implement ASCII classification and single and double precision math.

The [Linux platform modules](port/adapter/drivers.rv) handle properties, hints, file paths and storage, asynchronous reads, environment variables, thread startup, recursive mutexes, clocks, shared objects, key translation, event watchers and application startup. The [porting notes](docs/linux.md) cover the ABI, feature selection and verification procedure.

With matching desktop libraries, [video](port/adapter/video.rv), [Wayland](port/adapter/wayland.rv), [X11](port/adapter/x11.rv) and [KMS/DRM](port/adapter/kms.rv) run as RustV modules. This includes window and display management, input delivery and rendering through software, OpenGL ES, OpenGL, Vulkan and SDL's GPU API. See [Linux graphics](docs/linux.md#desktop-graphics) for configuration and display tests.

The Linux desktop build also includes [GPU commands](port/adapter/SDL_gpu_commands.rv), [Vulkan device support](port/adapter/SDL_gpu_backend.rv), Linux device input through evdev, four audio drivers, I/O, log and error handling, image codecs, CPU feature detection and event processing. [Desktop.cmake](port/cmake/Desktop.cmake) selects these modules according to SDL's active features. The [Linux notes](docs/linux.md#gpu-audio-and-io) explain how to test Vulkan readback and presentation.

Run the [native ABI probe](tests/native_abi.c) through CTest. After building the original libraries below, compare exported symbol versions, static archive membership, numeric results and [dictionary behavior](tests/hash.c) and [fallback math](tests/fallback_math.c) with

```sh
python3 tests/native_abi.py build/reference build/port/upstream
python3 tests/pipewire.py build/port/upstream
python3 tests/bus.py build/reference build/port/upstream
python3 tests/reports.py build/reference build/port/upstream
cmake --build build/port --target testatomic
build/port/upstream/test/testatomic
```

[String operations](port/src/string.rv) and [Unicode](port/src/unicode.rv) handle narrow and wide comparisons, searches, bounded copies, UTF-8 stepping, case folding, character conversion, byte transformations and integer formatting. The [native string module](port/adapter/RustV_string.rv) measures NUL-terminated strings, manages SDL allocations, and returns pointers into the original storage. RustV compares streams of folded scalars directly, including expansions of up to three code points. It reproduces SDL 3.4.14’s five-bit second-byte mask for four-byte sequences and its truncation behavior. For strict scalar validation use `native.utf8_codepoint` directly.

[Texture formats](port/src/gpu_format.rv) describe block dimensions, byte
sizes and compute-write eligibility for 104 GPU formats. The
[headless checks](docs/direct.md#check-gpu-texture-sizes-without-a-device)
run on a machine without a Vulkan driver.

The [fold table](port/src/casefold.rv) comes from the pinned `SDL_casefolding.h`. After building the reference library below, run the differential checks with

```sh
python3 tools/casefold.py --check
python3 tests/strings.py build/reference/libSDL3.so build/port/upstream/libSDL3.so --cases 25000
```

The [integer](port/src/rect.rv) and [floating-point](port/src/frect.rv) modules replace `src/video/SDL_rect.c`. All ten public rectangle functions and the internal display span call RustV. They cover overlap, intersection, union, clipped point bounds and line clipping. Integer extents exclude the far edge. Continuous coordinates include the far edge. Floating-point lines preserve the rounding of the original single-precision differences and double-precision interpolation.

Linux, Windows, Android and WebAssembly share the [audio device code](port/adapter/SDL_audio.rv), [stream conversion](port/adapter/RustV_audiocvt.rv) and [queue storage](port/adapter/RustV_audioqueue.rv). The drivers open the platform endpoints. [Stream a second of stereo audio](docs/direct.md#stream-a-second-of-stereo-audio) from a RustV client without opening a device.

The [audio mixer](port/src/mixer.rv) replaces `src/audio/SDL_mixer.c`. It mixes unsigned and signed 8-bit samples, signed 16-bit and 32-bit samples and single-precision samples. Both byte orders work. The integer paths use SDL's gain steps and saturation limits. The floating-point paths clamp the final sum to the range −1 through 1. Pass a volume between 0 and 1.

[Sample conversion](port/src/audio_convert.rv) replaces `SDL_audiotypecvt.c`. The [audio pipeline](port/src/audio.rv) applies channel maps, gain, type conversion and layout changes. Source, work and destination buffers can share a starting address. The [56 channel mixes](port/src/channels.rv) support every conversion between mono, stereo, 2.1, quad, 4.1, 5.1, 6.1 and 7.1. Regenerate the RustV expressions from the pinned table with `python3 tests/channels.py`.

[Resampling](port/src/resample.rv) replaces `SDL_audioresample.c`. It builds the Kaiser-windowed interpolation filter, calculates frame counts and carries the 32.32 cursor across reads. The filter groups additions according to SDL's scalar or SIMD summation order. The adapter retains SDL's one-time initialization and CPU feature checks. Linux x86-64 is the tested platform. NEON rounding on ARM remains unverified. [Device management](port/adapter/SDL_audio.rv) handles lifetime, locks and callbacks.

The [audio queue](port/src/audio_queue.rv) tracks how much can play before a flush, calculates rate changes, fills and reads chunks, and keeps sample history for the next filter window. A read borrows contiguous samples only when their format, layout, channel mapping and gain already match. The [queue adapter](port/adapter/RustV_audioqueue.rv) holds SDL’s linked chunks and invokes their release callbacks. It copies the active channel map before consuming a block that might retire its owner.

When a recording ends, the queue supplies silence for the lookahead. Unflushed input waits for actual samples. A request that would cross a flush boundary returns an error without advancing the cursor. A chunk that cannot hold one frame is rejected before allocating tracks.

The port corrects two SDL 3.4.14 behaviors. Contiguous float input used to bypass the requested channel map during some resampling reads. This could bring back a muted channel or change the stereo image. Both source and destination map allocations now also get released when the stream is destroyed.

[Clip conversion](port/src/clip.rv) exposes the same pipeline to a caller with no SDL library. Ask `sdl_audio_plan` for exact output and work buffer sizes, then call `sdl_convert_clip` with disjoint byte buffers. It accepts 1 to 8 channels, 8,000 to 192,000 Hz and complete interleaved samples. It processes at most 4,096 output frames per block. Padding appears only at the ends of a track. A fresh phase is calculated from the absolute sample index at each internal boundary. The portable API uses the rounding order of the x86-64 build on every target.

[Incremental conversion](port/src/audio_stream.rv) uses the same filter without keeping a full recording. Begin with no saved bytes and a zero cursor. Append a block of whole frames, call `sdl_audio_batch` with the combined byte length, then use its output sizes for `sdl_push_audio`. After a successful push, retain the final `keep` bytes and pass `next` as the next cursor. At most thirteen source frames are retained. A push with `finish` set drains the last samples and resets both values. Equal rates need no history. Use an empty filter view or pass the 1,536-byte table built by `sdl_resample_filter` with wing 6 to reuse it.

[Memory streams](port/src/iostream.rv) implement the byte cursor, seeks, dynamic allocation sizes, overlapping transfers and all signed and unsigned integer reads and writes in `SDL_iostream.c`. Fixed buffers accept the part of a write that fits. A short read delivers the remaining bytes and sets EOF. Seeking clamps to the existing length even for the smallest signed 64-bit offset. Dynamic storage grows in multiples of the requested chunk size. When appending data from the same allocation, the original bytes stay valid through the copy.

The [shared stream implementation](port/adapter/RustV_stream.rv) owns SDL properties, allocator calls and custom callback dispatch. Linux, Windows, Android and the browser also share [typed reads and writes](port/adapter/RustV_io_values.rv). To keep a dynamic buffer after closing the stream, retrieve its pointer, clear `SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER` and close immediately. Free the bytes with `SDL_free`. Platform files use the corresponding descriptor, handle or asset callbacks. See the [stream example](docs/direct.md#read-and-write-a-stream).

[String operations](docs/direct.md#search-and-copy-text) share [one ABI adapter](port/adapter/RustV_text.rv) across all targets. [The search routine](port/src/string.rv) uses the Two-Way algorithm on long needles and works directly in one-, two- and four-byte character units.

[Text conversion](docs/direct.md#convert-encoded-text) uses a shared stream interface. Windows and Android use the [portable RustV converter](port/src/encoding.rv) for UTF, UCS, ASCII and Latin-1. Linux and Emscripten keep their system iconv implementations. The [comparison](tests/encoding_plan.py) checks every pair of built-in formats against SDL 3.4.14.

[Locale preferences](docs/direct.md#read-preferred-languages) keep their input order. The [RustV parser](port/src/locale.rv) handles language and country fields on every target and normalizes POSIX locale names. The [adapter](port/adapter/SDL_locale.rv) accepts explicit lists longer than the platform buffer and skips empty entries.

[Environment variables](docs/direct.md#use-an-isolated-environment) use a [shared table](port/adapter/SDL_getenv.rv) for SDL's global cache and independent environments. [Portable code](port/src/environment.rv) separates names from values and bounds the space for a snapshot on 32-bit and 64-bit targets.

[Settings and callbacks](docs/direct.md#watch-a-setting) share [priority and value rules](port/src/hints.rv) and [one adapter](port/adapter/SDL_hints.rv) across the four targets. A callback can unsubscribe itself or another listener. Android also keeps the activity recreation flag between activities.

[Property groups](docs/direct.md#copy-a-set-of-properties) use the same [native adapter](port/adapter/SDL_properties.rv) and [scalar conversions](port/src/properties.rv) on every target. Each copy owns its formatted text. Groups copied in opposite directions take their locks in the same order.

[File and user storage](docs/direct.md#save-files-and-read-game-assets) use [one interface](port/adapter/SDL_storage.rv) across Linux, Windows, Android and the browser. [Portable RustV](port/src/storage.rv) selects drivers in hint order, checks entry names and computes native root separators. The [filesystem provider](port/adapter/SDL_genericstorage.rv) handles writable saves and read-only game assets. Linux and Windows share the [Steam provider](port/adapter/SDL_steamstorage.rv).

[Directory matching](docs/direct.md#find-save-files-with-wildcards) uses the same [portable wildcard and Unicode routines](port/src/filesystem.rv) for file paths and storage entries. Searching under a root such as `İstanbul` or `Kelvin` returns the original relative names even when case folding changes the root's byte length.

[Asynchronous I/O](docs/direct.md#load-files-asynchronously) uses [one queue implementation](port/adapter/SDL_asyncio.rv) on all four platforms. The [portable routines](port/src/asyncio.rv) check file modes, allocation sizes and partial transfers. File transfers trigger the close when they finish, even if another queue still holds unread results. A whole-file load publishes just one result.

[Whole-file transfers](port/src/io_file.rv) drive `SDL_LoadFile_IO` and `SDL_SaveFile_IO`. RustV tracks the number of bytes already transferred across short callbacks and waits on `SDL_IO_STATUS_NOT_READY`. This corrects a 3.4.14 bug where saving `ABCDEFGH` two bytes at a time produced `ABCDCDCD`. An invalid save or a failed final flush returns `false`. A failed read now discards an incomplete result and reports zero bytes. Success includes a trailing zero outside the reported size.

[WAVE input](port/src/wave_scan.rv) replaces `src/audio/SDL_wave.c`. The same scanner reads a file inside an SDL stream or an immutable byte slice. It asks for up to eight header bytes at a time, skips unknown chunks with RIFF padding, limits the number of chunks and leaves the next record available to the caller. The [stream adapter](port/adapter/rv_wave.rv) handles seeks, partial reads, allocation, SDL hints and stream ownership.

The [format reader](port/src/wave.rv) checks the frame and block sizes before allocating output. The [decoder](port/src/wave_decode.rv) handles unsigned 8-bit PCM, signed 16/24/32-bit PCM, 32-bit IEEE float, G.711 A-law and µ-law, Microsoft ADPCM and IMA ADPCM. A 24-bit sample becomes a signed 32-bit sample with a zero low byte. The four compressed encodings become native signed 16-bit samples. Linear PCM and float stay little-endian. No audio device or runtime codec library is required.

For a slice, pass `file`, policy `0` and chunk limit `10000` to `sdl_wave_inspect`. Check `error`, allocate exactly `size` bytes and pass that output and the same inputs to `sdl_wave_unpack`. A nonzero return code means the output should be discarded. Use `sdl_wave_message` to read it. To change the RIFF, truncation or sample-count rules, call `sdl_wave_hints` with the three SDL hint values. The defaults drop incomplete blocks and use the available sample data. Set the second hint to `dropframe` to recover complete frames in a final partial ADPCM block.

The [WAVE writer](port/src/wave_write.rv) adds an SDK operation for saving an interleaved clip without opening an SDL device. Allocate `sdl_wave_size` bytes and call `sdl_wave_encode`. A size of zero reports a bad spec, an incomplete frame or a file too large for RIFF. It converts signed bytes to unsigned and big-endian words to little-endian, preserving the samples exactly. Float files include a frame count. Files with three to eight channels include the speaker mask for SDL's default layout.

[Game playback](port/src/wave_clip.rv) uses a stricter scan for a single complete RIFF recording with one or two channels at 8,000 through 192,000 Hz. `sdl_wave_clip` reports the source rate and frame count. Allocate eight bytes per frame for `sdl_wave_stereo`. It expands samples backwards into the final buffer, duplicates mono into both channels, limits finite samples to the range from −1 to 1 and rejects non-finite values. It preserves the original sample rate for the game mixer.

[Stylus input](port/src/pen.rv) tracks hover, delayed proximity loss, tip and eraser contact, seven axes and five buttons. It selects which pen can drive the mouse and contact stream. SDL still registers each pen, owns the locks and dispatches events.

[Thread-local storage](docs/direct.md#manage-thread-local-storage) uses the same [thread and slot management](port/adapter/SDL_thread.rv) on all four platforms. Native hosts use a [pthread or Windows key](port/adapter/SDL_systls.rv) and fall back to the generic thread table. The browser uses the generic table directly. A worker can grow its storage during cleanup. Detaching a running worker keeps the system handle alive until the platform has released it.

[Tick conversion](port/src/timer.rv) measures elapsed counter cycles as milliseconds or nanoseconds. It reduces the scale fraction once, then converts whole periods and the remainder separately. The optional `USE_128BIT_MATH` build preserves the 32-bit fractional scale with ordinary 64-bit RustV arithmetic. [Precise delay](port/adapter/rv_ticks.h) asks RustV when to sleep, measures overshoot and spins for the final fraction. Durations are measured from the start even across counter rollover. SDL still owns the platform clock, sleep primitive, timer queue and callbacks.

The [tick clock](port/adapter/RustV_ticks.rv) publishes both conversion rates before the first reader can use them. Linux, Windows and Android share a [timer queue](port/adapter/RustV_timer.rv). A callback can remove itself or another timer, change its next interval or start a child. A pending cancellation releases its allocation immediately. The worker retains a running timer until its callback returns. The web profile uses the same clock with its own [event loop](port/adapter/web_RustV_timer.rv).

[Calendar arithmetic](port/src/calendar.rv) replaces `src/time/SDL_time.c`. It counts Gregorian days, weekdays and zero-based ordinals, checks individual date and clock fields, applies signed offsets in seconds and converts Windows FILETIME values. The [adapter](port/adapter/rv_time.rv) preserves SDL error reporting and asks the platform for preferred date and clock formats. An invalid day now reports the requested day.

On Unix the [time driver](port/adapter/rv_systime.h) reads UTC components from RustV. Local time uses the system’s timezone transitions. One nanosecond before the epoch is 1969-12-31 23:59:59.999999999 UTC. SDL 3.4.14 produces a negative subsecond field there. A valid timestamp survives a round trip even at the signed 64-bit limits. A valid date outside that range sets the nearest limit and reports failure. Malformed fields leave the caller’s output unchanged.

The [sensor subsystem](port/adapter/SDL_sensor.rv) shares discovery, reference counting, updates and shutdown across all four platform families. [Portable RustV](port/src/sensor.rv) bounds each reading for the destination. An SDL sensor can retain 16 floats, a sensor event carries up to six and a gamepad reports three. [Run the probes](docs/direct.md#test-sensor-and-display-events) without connecting a controller.

[Clipboard providers](port/adapter/SDL_clipboard.rv) share one implementation across Linux, Windows, Android and the browser. The MIME list on the device, each clipboard update and the list returned to the caller have independent storage. [Portable RustV](port/src/clipboard.rv) checks the size of the pointer table and names and reserves zero for unconditional cancellation. See [the clipboard and drop test](docs/direct.md#check-the-clipboard-and-drop-events) for a run that leaves the desktop clipboard alone.

[Event routing](port/src/events.rv) maps the SDL event type to its category and the location of its window ID. The [native adapter](port/adapter/rv_categories.rv) checks the union layout at compile time. Finger events and pinch gestures have distinct fields. SDL 3.4.14 sets the window ID for a pinch but its lookup misses that field. This fork returns the window that received the gesture.

The [OpenGL ES 2 renderer](port/adapter/SDL_render_gles2.rv) and its [shader source](port/adapter/SDL_shaders_gles2.rv) are shared by the desktop, Android and browser builds. The [portable selectors](port/src/gles.rv) map pixel formats to fragment programs and SDL blending to GL operations. See [how to check conversion and error handling](docs/direct.md#check-opengl-es-2-color-conversion).

[Fullscreen modes](port/src/display_modes.rv) sort by size, color depth, pixel layout, refresh rate and density. The [shared window code](port/adapter/SDL_video.rv) walks the sorted list and keeps the driver's original mode data. A request can exclude high-density modes. The [desktop test](docs/direct.md#verify-fullscreen-and-opengl) reads pixels on both sides of a fullscreen transition.

[Window events](port/src/window_events.rv) update focus, visibility, occlusion, display and fullscreen state. A duplicate resize can still require a pixel size check. A move or resize updates the saved windowed and floating rectangles when appropriate, including when a duplicate notification is suppressed. SDL runs early and normal watchers and looks up the window again before calling a platform hook, since a watcher can close the window.

[Event queue decisions](port/src/event_queue.rv) separate peeking, counting and removal. A poll stops at the last pending poll boundary. RustV also selects event mask bits, joystick dependencies and the range of custom event IDs. The host still owns the linked entries, lock, atomic counter and event memory. A reservation must fit entirely in the remaining range. An oversized request returns zero without consuming any IDs.

The [shared event pump](port/adapter/RustV_events.rv) keeps a single queue implementation for Linux, Windows, Android and Emscripten. `sdl_event_poll_interval` picks the earliest periodic update for open devices, enumeration, trays and desktop bus messages. `sdl_event_delay` subtracts the time since the original call and caps the wait at that interval. Maintenance wakes cannot extend a finite timeout. [Android](docs/cross.md#input-and-window-events) can sleep until a lifecycle notification without polling the video driver.

[Touch input](port/src/touch.rv) tracks the finger that drives the pointer across devices. It maps normalized positions to window pixels, accounts for the synthetic mouse and pen hints, and handles repeated downs, missing downs, contact cancellation and pressure changes. SDL retains its device list, recursive lock and event queue.

[Mouse input](port/src/mouse.rv) applies pointer gain, accumulates fractional motion, clips against the window or a smaller mouse rectangle, tracks click distance and computes smooth and whole wheel steps. The SDL adapter calls platform transforms and forwards the results through the regular queue.

The [keymap](port/src/keymap.rv) handles default physical keys, Unicode character names, reverse lookups and the order of modifier layers for custom layouts. [Keyboard input](port/src/keyboard.rv) interprets `SDL_KEYCODE_OPTIONS`, inspects the number row and physical A–D positions, and processes repeat and release transitions, modifiers, lock keys and keypad translation. Empty hints restore SDL's defaults. The `none` option takes priority. The [shared input modules](docs/cross.md#input-and-window-events) own platform keymaps, mutable names, text input and event delivery.

[Gamepad input](port/src/gamepad.rv) reads SDL mapping fields, names and face labels. It turns physical axes, buttons and hats into logical controls for both event delivery and polling. Signed half axes, inversion, shared bindings and analog thresholds use the same code. Indexes above the signed 32-bit range are rejected. Exact-size tokens keep an extra byte for a terminator. The [native gamepad module](port/adapter/RustV_gamepad.rv) is shared by the Linux, Windows, Android and browser builds. It keeps the platform mapping tables, checks the Android SDK level, owns the joystick lock and binding array, and delivers events. Portable RustV splits the first `hint:` field into its name, optional negation and default. It also converts the old Windows PIDVID identifiers before the lookup.

[Haptic effects](docs/direct.md#check-haptic-effects-and-gamepad-motors) share one implementation for opening devices, managing effect slots and controlling rumble. The [RustV feedback example](tests/feedback.rv) drives both sets of motors on a virtual gamepad and checks how the driver handles repeated requests.

[Virtual gamepads](port/src/virtual_gamepad.rv) use a 32-bit mask for each group of controls. `sdl_virtual_slot(mask, available, control)` counts the set bits below a control to find its zero-based position. It returns `-1` for a missing control or a position outside the device. For example, the two controls in `0b1010` use slots 0 and 1. `sdl_virtual_layout` supplies default masks and finds both trigger slots. A device can expose only the right trigger and still start at its minimum value.

[Random streams](port/src/random.rv) implement the state update, bounded integers and 24-bit fractional draws. SDL owns the default stream and seeds it from the performance counter when requested. [Checksums](port/src/checksum.rv) process arbitrary byte slices with CRC-16, CRC-32 and Murmur3. CRC calculations can resume with the previous result. These two modules replace `SDL_random.c`, `SDL_crc16.c`, `SDL_crc32.c` and `SDL_murmur3.c`.

[Pixel formats](port/src/formats.rv) translate SDL format identifiers and masks in both directions. RustV initializes the layout of each channel, selects a default color space and derives the alpha lane for 8888 formats. [Palette routines](port/src/palette.rv) pack and unpack RGB and RGBA, expand low-bit channels, handle 10-bit color, match indexed colors and generate the 3-3-2 palette. [Color conversions](port/src/color.rv) implement the sRGB and PQ transfer functions and the three-channel primary transform. The [matrix tables](port/src/matrices.rv) select primaries and YCbCr coefficients, including the 576-line threshold for an unspecified 8-bit source. Each table uses `native.table_f32`. C receives an aligned, read-only pointer that stays valid across calls. SDL retains the format cache, palette allocation and surface maps.

[Surface fills](port/src/fill.rv) clip rectangles in RustV and fill 8, 16, 24 and 32-bit rows. An entire four-bit surface can also be cleared. [Pixel moves](port/src/surface.rv) copy overlapping rectangles in the correct direction, mirror rows and flip images vertically. The same module handles premultiplication for 8888 and four-channel float images, including in-place conversions. These changes replace `SDL_fillrect.c`, `SDL_blit_copy.c` and the selected parts of `SDL_surface.c`.

[Scaling](port/src/scale.rv) uses nearest-neighbor or bilinear sampling. [Fixed-point helpers](port/src/sampling.rv) reproduce the full intermediate precision of SDL's SSE2 path and the two rounding steps of the scalar path. Exact 2× and 4× enlargements have specialized loops. Nearest-neighbor skips redundant work only when the source and destination are independent and the step cannot drift across a pixel boundary. [Stretching](port/src/stretch.rv) replaces `SDL_stretch.c`. RustV validates the crop and chooses a path. Nearest-neighbor and pixel-art copies preserve packed 1, 2 and 4-bit indices, as well as whole pixels up to 16 bytes wide. The [adapter](port/adapter/rv_stretch.rv) locks the surfaces, requests conversions and takes a snapshot when source and destination storage overlap.

[Video planes](port/src/video.rv) track pitch, component order and the extra chroma samples on odd-sized images. Video stretches convert through RGB. For a partial frame the port writes only the requested luma pixels and their shared chroma samples. A change to a shared sample can affect the color of adjacent pixels.

[Video conversion](port/src/video_convert.rv) replaces `SDL_yuv.c` and its three compiled yuv2rgb backends. It copies and repacks YV12, IYUV, NV12, NV21, YUY2, UYVY, YVYU and P010 with independent pitches. The [encoder](port/src/video_encode.rv) averages RGB values before sampling chroma. The [decoder](port/src/video_decode.rv) applies fixed-point BT.601, BT.709 or full-range BT.2020 coefficients and clamps each channel. The [adapter](port/adapter/rv_yuv.rv) checks storage, snapshots overlapping buffers and asks SDL to convert indirect RGB formats. SDL's direct YUV-to-YUV API requires matching color spaces.

[Bitmap files](port/src/bmp.rv) replace `src/video/SDL_bmp.c`. RustV reads CORE, INFO, OS/2 v2, V4 and V5 headers, recognizes bit masks, validates row storage and maps both top-down and bottom-up rows. The [reader](port/src/bmp_read.rv) handles 1, 2, 4 and 8-bit palette indices, 12, 15 and 16-bit words, 24-bit triples and 32-bit colors. The [run decoder](port/src/bmp_runs.rv) keeps RLE4 indices packed, including runs that span two nibbles in the same byte. RLE8 also supports literal, repeat and delta packets. Missing bytes, row overruns and colors outside a shortened palette return errors.

The [writer](port/src/bmp_write.rv) plans the header before writing, so `SDL_SaveBMP_IO` can also write to a non-seekable output. It preserves indexed images down to a single bit per pixel and converts low-bit-first sources to BMP order. Only visible pixels and zero padding go into the file. The image size field measures this storage even when the source uses a longer pitch. An explicit alpha mask preserves a completely transparent image. For older unmasked 32-bit BMPs with all alpha bytes zero, the reader supplies opaque alpha.

The [adapter](port/adapter/rv_bmp.rv) owns SDL streams, surface conversion, locking and palette allocation. It checks available input before allocating the surface. Compressed streams and streams without a known length have a 256 MiB limit on decoded row storage. The standalone SDK can call `rv_sdl_bmp_open`, check `rv_sdl_bmp_required` and provide `rv_sdl_bmp_workspace` bytes plus a tightly packed RGBA destination to `rv_sdl_bmp_decode`. For output, allocate the size returned by `rv_sdl_bmp_save_plan(w, h, 32, 0, false)` and call `rv_sdl_bmp_encode`.

[Software video textures](port/src/texture.rv) replace `src/render/SDL_yuv_sw.c`. The SDL adapter owns aligned allocations, snapshots overlapping inputs and binds each plane to a checked view. RustV validates every plane before writing, copies only the active pixels and decides when a presentation needs a crop or resize. Static and streaming textures support all eight layouts, including P010. Lock the whole texture to get its base address and first pitch.

For `SDL_UpdateTexture`, the input starts at the top left of the **patch**. Pass the distance in bytes between the starts of successive rows. In a contiguous 4:2:0 update the first chroma row follows all the luma rows, including padding. `SDL_UpdateYUVTexture` takes U and V in that order for both IYUV and YV12. `SDL_UpdateNVTexture` accepts an interleaved plane in the texture’s order. Separately supplied planes can have independent negative pitches. A backwards packed row is valid too. Use a positive pitch for a single buffer with multiple planes.

A patch changes the luma samples inside its rectangle and every chroma group they touch. For an even extent starting at an odd coordinate, the last chroma sample also supplies the extra group at the far edge. Use even offsets and extents to keep neighboring colors unchanged. For SDK buffers, `rv_sdl_row_bytes` computes the minimum input pitch and `rv_sdl_frame_update` applies a contiguous RGB or video patch to a tightly packed destination. Pass separate input and output buffers.

The [RustV SDK interface](port/src/frame.rv) can also convert between color spaces. It processes up to 16 rows at a time, including odd final strips. Call `rv_sdl_pixel_bytes` for each tightly packed buffer and `rv_sdl_frame_workspace` for temporary space before calling `rv_sdl_convert_frame`. Input, output and scratch storage must be independent. This path builds with either `build-lib` or `emit-sync --slices` and requires no SDL window.

[Raw pixel conversion](port/src/convert.rv) exposes 47 non-indexed RGB formats, four byte-order aliases and sRGB, linear sRGB and HDR10 buffers without creating an SDL surface. Use one tightly packed row after another. The caller provides disjoint input, output and scratch buffers. Use at least 64 bytes of scratch or 1,088 bytes to enable a cached transfer curve. The [channel permutation](port/src/swizzle.rv) also handles RGB565 expansion and preserves or sets unused bits according to SDL's selected scalar or SIMD path. The RustV SDK chooses the SIMD padding convention on every platform.

[Surface copies](port/src/blit.rv) replace both entry points in `src/video/SDL_blit_slow.c`. RustV handles nearest-neighbor steps, bottom-up rows, color keys, tint, opacity and blending. The [pixel routines](port/src/blit_pixels.rv) cover palettes, packed integers, 16-bit components, binary16 and binary32. The [floating-point path](port/src/blit_float.rv) works in linear light with sRGB and PQ transfers, color primaries and tone mapping. Larger 8-bit sRGB copies reuse a table for the 256 possible channel values. The [adapter](port/adapter/rv_blit.rv) reads surface properties, looks up the required matrices and propagates HDR headroom. RustV selects a copy routine when the source or destination changes.

[Packed color copies](port/src/packed.rv) replace `src/video/SDL_blit_N.c`. The default converter handles the integer RGB formats, preserving unused bits or filling them according to SDL's CPU policy. The [channel converters](port/src/swizzle.rv) use `native.map_words` to exchange channels, drop alpha, or convert between RGB565 and full-size pixels. A color key compares only the bits outside the source alpha mask. When a keyed converter returns `none()`, the destination word keeps its previous color.

[Surface dispatch](port/src/dispatch.rv) selects a copy, indexed, alpha, packed, generated, integer or floating-point path. It computes signed crop offsets and leading sub-byte positions with widened arithmetic. The [surface adapter](port/adapter/rv_blit.rv) holds locks, offers eligible surfaces to the compressed path, and remembers the function in SDL's map. Together they replace `src/video/SDL_blit.c`.

[Scaling, tint and compositing](port/src/generated.rv) replace `src/video/SDL_blit_auto.c`. The 168 generated functions share six source formats, four destinations and seven combinations of nearest sampling, modulation and blending. A single RustV plan aligns the color channels, applies the requested tint and selects the sampling and blend operations. Preserve the order of integer division when porting a mode. In particular, generated multiply divides the two products separately while the integer fallback divides their sum.

[Cached sprites](port/src/rle.rv) replace `src/video/SDL_RLEaccel.c`. Call `SDL_SetSurfaceRLE(surface, true)` for a color-keyed or alpha sprite that you plan to reuse. Transparent runs occupy no space. A row index takes the renderer directly to the requested crop, even near the bottom of a tall sheet. The [adapter](port/adapter/rv_rle.rv) keeps the original pixels for locking and drops the cache when the surface is edited. Self-copies and ten-bit colors use the ordinary copy paths.

For a standalone cache, pass an empty output to `sdl_rle_encode` to measure the allocation. Repeat with the same source and the exact size. A zero result means failure and the caller must discard the scratch space. Give `sdl_rle_draw` separate cache and output storage. It validates every selected row before drawing. The private in-memory layout has one 64-bit offset per row plus an end offset. Each run holds its start and count in a single 64-bit word. The top bit marks a translucent run with four bytes per pixel. Opaque runs store pixels in the destination layout. Rebuild the cache whenever its inputs change.

[Alpha blending](port/src/alpha.rv) replaces `src/video/SDL_blit_A.c`. For each output pixel, `native.combine_words` reads an input and the previous output before committing the new value. Three paths handle alpha in the input, one opacity for the whole surface, and an optional transparent color key. The packed paths preserve SDL’s five-bit blend weights for 555 and 565, half-opacity rounding and palette remapping.

The [seven-pixel test](tests/alpha_edges.c) illustrates two corrections. The SDL 3.4.14 SSE2 surface path sets the high byte even when it contains a color, and updates only the first byte of each trailing pixel. On this Linux x86-64 machine, seven identical XRGB pixels produced four `605840` and three `cc1c40` colors. RustV writes the whole pixel and respects the mask, so all seven are `605840` with or without SSE2. The original RGB24 and BGR24 to INDEX8 color-key path compares the key to zero. RustV compares the complete three-byte word, keeping the background index intact at a transparent pixel.

[Indexed copies](port/src/indexed.rv) replace `src/video/SDL_blit_0.c` and `src/video/SDL_blit_1.c`. RustV reads 1-, 2- and 4-bit pixels in either bit order and 8-bit indices directly. It builds both palette remapping tables in `SDL_pixels.c` and selects the lookup or alpha path. The SDL surface still owns the tables. A color key skips the matching index. Sub-byte blends use surface opacity and 8-bit blends also apply the palette entry’s alpha.

The same reader handles compact sprites in the SDK. `rv_sdl_index_bytes` gives the byte count for a positive width and height with `leading = 0`. `rv_sdl_pack_indices` takes one byte per index and clears unused bits at the end of each row. `rv_sdl_unpack_indices` reverses the operation and ignores padding. `rv_sdl_expand_indices` expands through a caller-supplied RGBA palette. It rejects missing colors before touching the output. `rv_sdl_palette_indices` chooses the closest RGBA entry, retaining the first on ties. A 2048-byte scratch buffer enables a cache that is cleared for each palette. Pass disjoint input, output and scratch spans. [Sprite tests](tests/index_codec.c) check 14,392 layouts against a bit-by-bit reference, including changed palettes, unaligned output, and rows with deliberately dirty padding.

Two packed cases intentionally differ from SDL 3.4.14. The original loops add the leading pixel count to the source stride on each row. A crop starting at pixel one in three identical `INDEX2MSB` rows can therefore produce three different rows. RustV advances by the actual pitch and applies that offset within each row. The original sub-byte alpha loop also takes the number of bytes per pixel as its bit count. RustV uses the declared bit count, preserving the upper indices of 2- and 4-bit images. The [crop check](tests/indexed_crop.c) expands the indices before asking the reference library to draw these cases.

[Software strokes](port/src/draw.rv) replace SDL's point, line, blended point, blended line and blended rectangle files. A [native adapter](port/adapter/rv_draw.rv) passes the destination, format and clip rectangle to RustV. Point lists and strips accept signed positions. Integer lines include clipped ends and avoid blending shared joints twice. For RGBA8 alpha and additive draws, four independent 16-bit lanes handle integer multiplication and saturation. The software build follows SDL's default Bresenham path. The optional `AA_LINES` preprocessor variant is outside this port.

[Software triangles](port/src/triangle.rv) replace `src/render/software/SDL_triangle.c`. Three oriented edge tests produce a horizontal run for each covered row. The top-left rule covers a shared diagonal exactly once. Uniform colors fill whole runs. Colored vertices interpolate on the same integer weights as texture coordinates. The [surface bridge](port/adapter/rv_triangle.rv) holds the SDL locks, handles blend intermediates and preserves SDL's error reporting. Texture sampling, palette lookup, modulation, color keys and blending run in RustV.

[Software rotation](port/src/rotate.rv) maps the four pixel centers around a floating-point pivot. It computes outward-rounded bounds with double-precision trigonometry and handles multiples of 90 degrees by exact pixel moves. For other angles it steps through the input in signed 16.16 coordinates. The 32-bit path supports independent flips and a bilinear filter. Eight-bit indexed surfaces retain their palette and color key. SDL still owns allocation, locking, palettes and blending. These routines are an altered version of Andreas Schiffler’s SDL_gfx rotation code. See [the original notice](port/LICENSE.rotate.txt).

[Presentation](port/src/presentation.rv) computes destination bounds, scaling and offsets for disabled, stretch, letterbox, overscan and integer-scale views. It also computes pixel viewports and clip rectangles. RustV maps window coordinates into game space, maps them back and scales relative input for SDL's mouse and finger event paths. The main view remains the source of mouse coordinates when rendering into a texture.

[Blending](port/src/blend.rv) composes custom blend modes and decodes their six properties, including the seven short public identifiers. The renderer still submits the draw commands. The [CMake overlay](port/cmake/Overlay.cmake) checks the SHA-256 of each replaced source file, substitutes the selected functions and compiles the result in the build directory. Editing the pinned input causes a configuration error.

The [Linux](docs/linux.md) and [cross-build](docs/cross.md) guides list the driver sets implemented in RustV and the checks for each one. These include platform event pumps, device drivers and graphics backends. Builds outside those configurations may still use upstream C or C++ drivers. RustV 0.1.0-dev uses a Rust backend, and SDL calls the host's window, audio and graphics libraries.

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

Native RustV probes exercise the SDK's checked slices for [audio queues](tests/audio_queue.rv),
[streamed clips](tests/clip_stream.rv), [WAVE playback](tests/wave.rv), [stream I/O](tests/io_stream.rv),
[bitmaps](tests/bmp.rv), [video strips](tests/frame.rv), [event deadlines](tests/event_deadline.rv),
[display modes](tests/display_modes.rv), [surface layout](tests/surface_layout.rv),
[texture grids](tests/texture_grid.rv), [virtual gamepads](tests/virtual_gamepad.rv)
and [storage](tests/storage_plan.rv). The [shared test helper](tests/slice_probe.py)
generates the slice API, lowers each probe with the same RustV driver and invokes
the host `rustc` with integer overflow checks enabled. Generated code stays in
a temporary directory. The C programs still test the public SDL ABI separately.

Compare the [two builds](tests/compare.py) from the root. The test loads each library by absolute path, calls the public SDL entry points with deterministic data and compares return values, output bytes and error messages. The audio tests include in-place mixing, byte order, untouched trailing bytes, an unsupported format and every pair of signed and unsigned 8-bit samples at each gain. Random tests compare both the returned value and updated seed. Checksum tests include unaligned input, empty buffers, known answers and incremental splits. Run with Python 3.10 or newer.

```sh
python3 tests/channels.py --check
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

Run `python3 tests/bench_surface.py build/reference/libSDL3.so build/port/upstream/libSDL3.so --triangles` for median CPU time per pair of triangles on a 320 by 180 target. The workload covers solid fills, gradients, direct copies, alpha blending and per-vertex tints. Each pair uses two separate draw calls to keep SDL's rectangle shortcut out of the measurement.

The [raw conversion test](tests/convert.py) links the RustV object and the original SDL library into one program. It compares all 47 × 47 source and target formats in all nine pairs of color spaces, below and at the transfer table threshold. Each pass checks 39,762 conversions and 32,319,315 output bytes, plus guard bytes. The second pass disables SDL CPU features. Invalid dimensions, partial rows and short workspaces must leave the destination untouched.

The same test checks [clipped copies](tests/window.c) against a full draw in the original SDL. `sdl_blit_window` takes the size of the complete destination and the offset of the visible region. It advances the original fixed-point sampler over the invisible rows and columns. The 25,200 comparisons cover all 30 integer formats, seven blend modes and four combinations of row direction. They check guard bytes and rejected windows as well.

The [packed color probe](tests/packed.py) calls `SDL_CalculateBlitN` directly for 25 sources and 26 targets with the CPU features detected and with them disabled. Its 49,400 cases cover the selected converters and the requests they delegate. Inputs include reversed rows and color keys with different alpha values. A separate bounds test shortens each of the two spans one byte at a time. Run `python3 tests/bench_surface.py build/reference/libSDL3.so build/port/upstream/libSDL3.so --packed` to compare six 320×180 conversions on your CPU.

The [dispatch tests](tests/dispatch.py) check all 168 entries of the original generated table and unsupported combinations in 47,108 requests. A further 53,356 surface pairs exercise mapping, two copies with different offsets on each pair and the RLE path. The [bounds test](tests/dispatch_bounds.c) checks negative pitches and offsets beyond 2 GiB without needing a huge allocation. It also tests a simulated lean build, invalid dimensions, unsupported paths and padded rows.

The [sprite cache test](tests/rle.py) compares 10,305 draws with the original library, including cache rebuilds after locking and editing, empty rows and widths up to 65,539 pixels. The [standalone tests](tests/rle_bounds.c) cover truncated buffers, reversed rows and malformed runs. Run `python3 tests/bench_surface.py build/reference/libSDL3.so build/port/upstream/libSDL3.so --rle` to measure repeated draws after encoding. On the development machine, the row index saved time on the last eight rows of a 4,096-row image. The original library drew the first eight rows and full frames faster.

The [alpha comparison](tests/alpha.py) checks 70,200 transfers under detected and scalar CPU policies. The [reference helper](tests/alpha_reference.h) uses SDL's channel macros for the two corrected paths described above. The other cases run the original function directly. The [independent arithmetic check](tests/alpha_bounds.c) covers every combination of 8-bit source, background and opacity. It also checks guard bytes, short spans, unaligned pixels and reversed rows. Run the surface benchmark with `--alpha` for six 320×180 blends.

The [indexed probe](tests/indexed.py) compares 21,840 dispatch decisions against the two original SDL functions, including 12,856 requests they delegate. It checks pixel bytes for supported copies with positive and negative pitches, except for packed 2- and 4-bit alpha. A second pass compares 16,800 public surface crops, including those alpha cases, against expanded `INDEX8` rows. It covers every leading bit offset, 26 target formats, color keys, palette edits and padded rows. The [slice checks](tests/indexed_bounds.c) exercise short input and output buffers, malformed palettes, invalid bit counts and guard bytes.

The [fallback copy probe](tests/blit.py) compares 94,032 operations, including sRGB copies just below and at the table threshold. The [public API probe](tests/blit_public.py) compares 6,817 conversions and clipped or scaled copies through SDL's usual dispatch, including reuse of a surface mapping. Both check destination bytes, padding and guard regions. The [binary16 probe](tests/half.py) exercises all 65,536 encodings and 190,464 values at or beside rounding boundaries. For comparison timings, run `python3 tests/bench_surface.py build/reference/libSDL3.so build/port/upstream/libSDL3.so --blit`.

The [drawing probe](tests/draw.py) calls all ten point, line and blended fill entry points. It checks 111,360 batches across 29 pixel formats and eight blend settings, including errors, clipped and repeated endpoints, shared corners, multiple overlapping fills, row padding and guard bytes. Each renderer also compares the four ordinary and premultiplied alpha and additive modes with scalar arithmetic for every 8-bit source, destination and opacity combination per channel. The [renderer probe](tests/render.c) selects SDL's three line methods on different outputs to check their interaction with logical scaling, viewports and render targets.

Use `python3 tests/bench_surface.py build/reference/libSDL3.so build/port/upstream/libSDL3.so --draw` for median CPU milliseconds on a 320 by 180 canvas. It draws 1,024 points, a strip of 320 vertices or one full surface. Run the comparison several times under similar load before interpreting small differences.

The [triangle probe](tests/triangle.py) compares 49,152 operations across indexed, RGB332, RGB565, BGR565, 16-bit alpha, RGB24, BGR24, 32-bit and ARGB2101010 surfaces. It compares the result, error, guard bytes, padding and every destination pixel. It includes signed texture coordinates, clamp and wrap addressing, color keys, edge clipping, degenerate triangles and overflow. The [public geometry test](tests/geometry.c) checks the shared edge of two translucent triangles, then compares 10,000 complete frame hashes across 40,000 triangles queued with `SDL_RenderGeometry`.

The [rotation probe](tests/rotate.py) runs 32,768 operations against each static build. It checks fractional pivots, negative angles, exact quarter-turns, angles just below and above 90 degrees, both flips, alpha, indexed pixels and non-contiguous source rows. It compares the full output along with its bounds, factors, color key and blend mode. A guard-row regression checks that a fill still reaches the last visible row after rotation. Separate calls check short buffers and invalid geometry.

The [pen probe](tests/pen.py) sends 4,096 two-pen strokes, changes proximity and eraser state mid-stroke, and checks polling and event records under all four combinations of mouse and touch emulation.

The [timer tests](tests/ticks.py) substitute a performance counter and a simulated sleeper with the linker’s `--wrap` option on Linux. Both arithmetic modes run through the SDL entry points. They check over two million conversions with an independent wide-integer calculation and compare 48,000 sleep traces. A further 2,048 waits cross the counter boundary where an absolute deadline could wrap.

The [calendar tests](tests/calendar.py) cover eight complete 400-year cycles including year zero. They check 213,503 noon timestamps, offset arithmetic, leap seconds and 100,000 FILETIME pairs against the two static builds. On a Unix host with timezone data, the shared-library checks compare 12,037 UTC timestamps and 48,148 local conversions with Python’s `datetime` and `zoneinfo`. These include fractional hours, changes of daylight-saving time, the first and last signed nanosecond, and the two neighboring dates that must fail.

The [event tests](tests/events.py) compare 65,539 type values, 307,200 window state transitions, queue ordering and both watcher priorities. They check six pinch lookups against the actual target in two windows. With a window manager, pass `--window` to also exercise focus transfer, maximize, minimize, restore, fullscreen and the exact size after returning to windowed mode. The other cases use dummy drivers.

The [queue tests](tests/event_queue.py) compare [8,463 event descriptions](tests/event_description.c), 3,168 device polling deadlines, every event mask, gamepad dependencies and 30,000 mixed queue operations. They also check that rejecting a 32,769-ID request leaves the pool intact. Eight threads allocate all 32,768 IDs with no overlap in each of sixteen fresh processes. With `--sanitize` both test scripts instrument the probe and any fallback C code. When DBus is part of the SDL build, the queue probe uses `pkg-config` for its include paths.

The [touch probe](tests/touch.py) compares complete contact and synthetic pointer events for eight combinations of the mouse, pen and touch hints. It checks which finger records survive after each step, including contacts with identical low bits on two devices.

The [mouse probe](tests/mouse.py) compares events and polled state under four combinations of motion and wheel quantization. It exercises capture, confinement, focus, touch synthesis, relative input and a custom transform. Separate boundary cases check timeout, radius, click saturation and 4,000 quarter-pixel movements.

The [keyboard probe](tests/keyboard.py) checks all 512 positions against all 65,536 modifier masks. It compares digests by key, custom layout, Unicode block and event stream. Another 168 synthetic maps each run with 14 hint settings. Mixed Thai and Latin keys exercise the order of detection. Each number-row variant changes one shifted or unshifted digit. The event tests include releases, repeats, ignored modifiers and multiple input sources.

The [controller tests](tests/gamepad.py) attach a virtual joystick to both libraries, load six mappings, sweep every signed 16-bit value on each axis, and compare every logical button, axis and queued gamepad event in order. Timestamps and hardware ids are excluded. A separate [bounds probe](tests/gamepad_bounds.c) checks 3,013 pairs of token lengths, short buffers and invalid inputs against the RustV object. It covers 580 combinations of hint syntax and output capacity, plus legacy Windows IDs. The [database probe](tests/gamepad_hints.c) checks defaults, negation, precedence and remapping through the public API. The [virtual controller probe](tests/virtual_gamepad.c) compares 192 layouts, including sparse masks, fewer physical slots than set bits, and devices with a single trigger. The portable test checks 23,680 layouts and their control positions. Add `--no-virtual` to check parsing, mappings and the portable logic on a Linux engine build without the virtual driver.

The [audio tests](tests/audio.py) link a [probe](tests/audio.c) to each static library and compare the exact output, frame counts and cursor offsets. Six groups cover sample formats, maps and gain, fixed-point arithmetic, filter output, one-shot conversion and streamed playback. Tests run first with normal CPU detection and then with `SDL_CPU_FEATURE_MASK=-all`. This exercises both rounding paths on x86-64. For timings, run `python3 tests/bench_audio.py build/reference build/port/upstream` on a quiet system. It reports the median time for 1,024 frames in microseconds. The RustV code has no hand-written assembly.

The [routing probe](tests/audio_route.c) compares mapped audio against copies with the channels arranged by hand before resampling. It checks 2,880 combinations of channel count, map, rate, input block and read size, including borrowed buffers. Stock SDL differs on 1,176 cases on x86-64. The port must match all 2,880 in both scalar and accelerated builds. The randomized stream suite also compares against prearranged native float input and reports how often stock SDL differs.

The [incremental probe](tests/clip_stream.c) tests 50,000 short and 1,000 long recordings by default. It compares the available byte count and each drained block with an independent SDL stream, then compares those same bytes with a whole-file conversion. The slice checks exercise very large input plans without allocating them, invalid cursors, short buffers and rejected writes.

The [device test](tests/audio_device.c) swaps the channels and applies half gain to 4,800 stereo frames. It verifies that reading, clearing and destroying a stream release each borrowed buffer once. The desktop and Android clients also open a paused dummy device, play queued samples, pause again and repeat after shutting down the audio subsystem.

The [queue tests](tests/audio_queue.py) verify 101,760 windows against an uninterrupted recording, cover silent padding and multiple rates, and require all 40 borrowed buffers to be released exactly once. The Rust slice probe checks 38,016 partial reads, overlapping history, invalid requests and byte count limits. Use `--sanitize` for address and undefined behavior checks on the probe and fallback C code.

The [clip comparison](tests/clip.c) links the standalone RustV object to the unmodified reference library. It checks short and multi-block buffers against `SDL_ConvertAudioSamples`, including sizes just below, at and just above the chunk size. It also checks scratch capacity, unaligned IO, buffer guards and invalid layouts.

The [pixel tests](tests/pixels.py) compare every declared format, synthetic identifiers, historical aliases, packed values, indexed colors, missing channels and invalid input. They also link an [internal color test](tests/colors.c) to each static library to compare single-precision bit patterns, color spaces, alpha masks, dithering and palette properties. It checks 22,528 matrix lookups, including absent combinations, signed zeros, alignment and the lifetime of a previously returned table. Use `--filter Pixels` and `--filter Surface` for SDL's own suites.

The [stretch tests](tests/stretch.py) compare each pixel of 5,184 crops in all 54 indexed, packed and array formats. They include 720 controls against SDL. The port corrected 2,447 copies where a byte-based fallback lost part of a pixel or misread a packed index. The tests also check 2,016 tightly packed crops and 952 overlapping draws. Another 2,592 conversions use aligned rows as the reference for images with unusual padding. The [bounds test](tests/stretch_bounds.c) covers truncated buffers, offsets above 2 GiB and odd-width P010 strides. The [video scaling tests](tests/video_scale.py) compare 288 complete and 864 partial frames in eight formats.

The [stream tests](tests/io_stream.py) compare 62,567 operations with stock SDL, including short integer reads, stream properties and ownership transfer. The [callback tests](tests/io_file.c) exercise 240 transfer pairs, interrupted operations, early failures and an append from the buffer being grown. The [slice tests](tests/io_stream.rv) run with overflow checks and cover 8,192 integer conversions, sign extension, chunk growth, signed offset extremes and 100,000 one-byte reads. Add `--sanitize` to instrument the probe and any fallback C adapters.

The [WAVE tests](tests/wave_files.py) generate encoded streams and expected samples separately. They compare 3,452 files against stock SDL and check another 504 cases including partial ADPCM blocks against the independent decoder. They also reject 700 invalid files. The [stream tests](tests/wave.c) vary the read size down to one byte, inject interruptions, load a file at a nonzero offset and check whether SDL closes it. Add `--sanitize` to instrument the probe and any fallback C code. The [slice tests](tests/wave.rv) check all 4,656 files and verify guard bytes and incorrect output lengths. They also compare 1,381 stereo clips against independently computed float samples and check 2,444 rejected game assets.

The [writer test](tests/wave_save.py) assembles 1,152 files independently and checks exact header and sample bytes, including padding. It covers all eight input sample formats, all eight speaker layouts, in-place expansion, empty files and size limits. Stock SDL and the port read every file back.

[Bitmap tests](tests/bmp.py) generate 2,508 linear images, 1,012 RLE images and 1,533 malformed files without an image library. The [stream probe](tests/bmp.c) checks stock SDL on valid linear files, compares 1,015,688 saved bytes, exercises short writes at every offset and guards the input, output and work buffers. It tests HDR10 saves against SDL’s tone-mapped conversion. [SDK tests](tests/bmp.rv) use the same matrices with safe Rust slices. Add `--sanitize` to instrument the probe and any fallback C code with AddressSanitizer and UndefinedBehaviorSanitizer.

[Software texture tests](tests/texture.py) compare 3,850 uploads against the original library byte for byte. The original full-frame copy ignores row padding on IYUV, YV12, NV12 and NV21. All 748 such cases here disagree with a sample-by-sample reconstruction. RustV matches that reconstruction, including 18,139 further cases with odd rectangles, reversed rows and P010. The same oracle checks 12,565 patches through the SDK interface. The tests also exercise 1,496 whole-texture locks, 128 overlapping updates, 160 changing crop destinations and 136 public software renderer presentations. The C harness checks short planes and invalid pitches without a window or physical device.

[Video conversions](tests/video.py) check 3,456 changes of layout and depth, 8,316 overlapping copies, 7,668 encoded frames and 12,780 decodes. The original P010 copy writes only half of each luma row. For odd-width packed input, the original planar conversion can select the unused second luma slot at the right edge. The tests check actual component positions for each case. They also exercise extreme color samples where a lookup table can wrap or a signed 16-bit sum can overflow. For example, the same row of 33 BT.601 limited-range pixels with Y=255, U=255 and V=128 produced blue values of 0 and 24 on an SSE2 machine. RustV clamps blue to 255 across the row.

[Strip tests](tests/frame.rv) compare the checked RustV slices and C interfaces with conversions assembled from complete frames. All 6,776 comparisons include a second pass with short buffers. The test also checks sizes beyond 4 GiB without allocating the frames.

The [surface tests](tests/surface.py) check row padding and guard bytes after each fill or flip. They also exercise transparent images, negative strides and linear-light conversions. [Scaling tests](tests/scale.py) cover subrectangles, overlapping copies, one-pixel strips and large dimensions. Compare timings for a 320×180 game canvas with `python3 tests/bench_surface.py build/reference/libSDL3.so build/port/upstream/libSDL3.so --scale 4`. The benchmark reports the median of seven runs per operation and library. Run it on a quiet host.

[Resizable panels](docs/direct.md#draw-a-resizable-texture-panel) use the same [RustV split](port/src/texture_grid.rv) for stretched and tiled textures. The [panel test](tests/grid.c) compares 10,000 textures and 10,000 surfaces with SDL. The [standalone SDK test](tests/texture_grid.rv) checks 40,960 splits of each kind, including overlapping borders.

Linux, Windows, Android and Emscripten share the [surface](port/adapter/RustV_surface.rv), [pixel](port/adapter/RustV_pixels.rv), [rotation](port/adapter/RustV_rotate.rv) and [software rendering](port/adapter/SDL_render_sw.rv) modules. Use [the layout helper](docs/direct.md#plan-the-storage-for-a-surface) to calculate the pitch and allocation size for a packed or indexed surface. A [standalone test](tests/surface_layout.rv) checks both 32-bit and 64-bit limits without allocating the images.

The [software renderer probe](tests/render.c) runs in a separate process for each library. It compares logical dimensions, viewport bounds, mouse positions, motion vectors, normalized touch input and hashes of read-back RGBA pixels. The three output sizes include portrait and landscape layouts. Use `--filter Render` and `--filter Blending` with the testautomation command above to run SDL's own tests as well.

The RustV implementation in [port](port) is an altered downstream version under the [zlib license](port/LICENSE.txt), with video decoding adapted from Adrien Descamps’s [yuv2rgb](port/LICENSE.yuv2rgb.txt) under the BSD 3-Clause license. No private game sources or assets are included.
