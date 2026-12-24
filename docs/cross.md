# Building SDL for Android, the browser and Windows

Build on a Linux x86-64 host with CMake 3.20 or later, Ninja, and the regular
RustV 0.1.0-dev SDK. Keep `rustv1` and `rustv-import` together. A Lantern SDK
built from source works too. The portable SDK manages its own backend and
target packs. The cross-build needs a development driver and a target-enabled
Rust backend instead.

Use the [direct build](direct.md) to compile only the RustV library. The
commands below also configure upstream's headers, test libraries and build
options. Use `--reference` to build the unmodified SDL implementation for
comparison.

## WebAssembly

Activate the Emscripten SDK and install the `wasm32-unknown-emscripten`
Rust standard library for the selected host backend. From this checkout run

```sh
export RUSTV_COMPILER=/absolute/path/to/rustv1
export RUSTV_NATIVE_RUSTC="$(rustup which rustc)"
export CMAKE_BUILD_PARALLEL_LEVEL=4
tools/cross.sh wasm build/web
tools/cross.sh wasm build/web-original --reference
python3 tests/cross.py wasm build/web-original/libSDL3.a build/web/libSDL3.a
```

For a Cargo application using `sdl3-sys` with `build-from-source-static`,
run the [Cargo helper](../tools/cargo.sh) from the application directory.
It extends the active Emscripten toolchain and keeps the custom SDL cache
under `target/rustv-sdl`. Use the helpers with your usual application flags.

```sh
port=/absolute/path/to/RustV-SDL
"$port/tools/cargo.sh" build --locked --release --target wasm32-unknown-emscripten
profile=target/rustv-sdl/wasm32-unknown-emscripten/release
python3 "$port/tests/cross.py" wasm "$port/build/web-original/libSDL3.a" \
  "$profile"/build/sdl3-sys-*/out/lib/libSDL3.a \
  --binding "$profile"/deps/libsdl3_sys-*.rlib
```

Use the archive and binding from the same build. If several profiles or
feature sets share a cache, supply exact paths. The test checks that the binding
contains the eight RustV objects byte for byte, with no residual C objects.
It compares symbols, JavaScript entry points, embedded scripts and library
dependencies before running the ABI, renderer and math probes in Node. A browser
application still needs a real browser test for its canvas, input and audio.

The math probe compares all 728,024 results twice. The first pair runs
with `node --liftoff-only` and the second with `node --no-liftoff`. Each
pair must match bit for bit, including signed zeros and NaN payloads.
When two inputs carry different NaNs, the baseline and optimizing
compilers can propagate different operands. Running each compiler
separately keeps a change of tier during the test from skewing the result.

### Running the SDL browser suites

The [mapping probe](../tests/gamepad_hints.c) runs in the engine and full
profiles. It uses SDL's public gamepad database without an attached device.
The Windows run includes old PIDVID identifiers and the Android run checks
which SDK levels accept a mapping.

The [joystick core](../port/adapter/SDL_joystick.rv) shares device discovery,
instance IDs, polling and event delivery across Linux, Windows, Android
and Emscripten. The driver list keeps HID first on native full builds
and the [virtual driver](../port/adapter/SDL_virtualjoystick.rv) last.
The virtual driver uses [portable layout rules](../port/src/virtual_gamepad.rv)
for the initial axis values and the default controller mapping. The
[cross-build probe](../tests/virtual_gamepad.c) compares public readings
and mappings for 192 devices with the matching SDL build. A build without
the virtual driver must report the same unsupported operation as SDL.

The upstream controller tests need the virtual joystick and haptic devices.
Build a second configuration in its own directory, with Python 3 and Chromium
available on the host.

```sh
tools/cross.sh wasm build/web-devices --all-devices
tools/cross.sh wasm build/web-devices-original --all-devices --reference
python3 tests/cross.py wasm build/web-devices-original/libSDL3.a build/web-devices/libSDL3.a --no-run
python3 tests/browser.py build/web-devices --browser chromium
```

The [browser runner](../tests/browser.py) links SDL 3.4.14's automation
tests with the static library and runs them in a clean headless profile.
It selects dummy video and audio and the fixed seed `RVSDL3414`. It checks
all 376 outcomes, accepts at most 15 skips, and requires a successful exit.
An incomplete run or a browser crash fails the check. `RUSTV_BROWSER` can
select a local browser wrapper. The dummy device exercises the single-threaded
audio path without requesting microphone access. Live audio devices and WebGL
need separate application tests.

## Windows x86-64

Install the `x86_64-pc-windows-gnu` Rust target, the MinGW-w64 C, C++ and
resource compilers, and Wine for local execution. Use the same RustV
compiler and backend settings as above.

```sh
tools/cross.sh windows build/windows
tools/cross.sh windows build/windows-original --reference
python3 tests/cross.py windows build/windows-original/libSDL3.a build/windows/libSDL3.a
```

The build produces a static library, `SDL3.dll` and `libSDL3.dll.a`.
Use the [direct Windows build](direct.md#win64-clients) with LLVM's
`llvm-dlltool` for an MSVC import library as well.
Point a LanternEngine cross-build at this directory with
`LANTERN_SDL3_LIB_DIR`. Place the matching DLL next to the executable.
To check GPU transfers and presentation on a Vulkan-capable Windows system,
build [the GPU probe](../tests/gpu.c) alongside the DLL and run it there.

```sh
x86_64-w64-mingw32-gcc -I upstream/include tests/gpu.c \
  build/windows/libSDL3.dll.a -o build/windows/gpu.exe
```

Use `--runner /absolute/path/to/wine-wrapper` with the Windows checker for
a custom prefix or a virtual display. On all targets, `--no-run` limits the checks to
the archive, any binding and shared-library exports. The execution checks compare
728,024 math results bit for bit, including both signed zeros, infinities,
subnormal values and the selected NaN payload.

### Nested directories on Windows

`SDL_CreateDirectory` accepts both slash styles. A path such as
`\profiles\one` with a single leading separator uses the current drive.
A drive or network share must already exist. The Windows directory walker
skips that prefix when creating missing parents. With `SDL_OpenFileStorage`
supply the root once, then pass relative keys such as `saves/one` to
`SDL_CreateStorageDirectory`.

The [filesystem client](../tests/filesystem.rv) creates nested folders
through both APIs in a writable working directory. Run it on a drive to
exercise both rooted path spellings.

```sh
python3 tools/client.py build/windows tests/filesystem.rv -O -o build/windows/filesystem.exe
```

### Optional Win64 devices and automation

Use the same toolchain and two new build directories for these checks.

```sh
tools/cross.sh windows build/windows-devices --all-devices
tools/cross.sh windows build/windows-devices-original --all-devices --reference
python3 tests/cross.py windows build/windows-devices-original/libSDL3.a build/windows-devices/libSDL3.a
python3 tests/windows.py build/windows-devices
python3 tests/reports.py build/windows-devices-original build/windows-devices --runner wine
```

The [Windows runner](../tests/windows.py) links SDL's automation suites
against the DLL and runs with dummy video and audio. It expects all 376
results with at least 370 passes and no failures. It also checks the static
library against 24 pairs of HID device records and expected descriptors
from SDL. Use `--only dll` or `--only reports` to isolate either check.

The [parser test](../tests/reports.py) links both static libraries. It
compares input fields in the fixture descriptors and 512 generated reports,
then tests packed bit reads and short inputs. Both runners accept
`--runner /path/to/wine-wrapper`. No physical controller is required.

## Android arm64 and x86-64

Use the Linux x86-64 Android NDK and install the matching Rust target.

| Preset | Android ABI | Rust target | Headless runner on Linux x86-64 |
| --- | --- | --- | --- |
| `android` | `arm64-v8a` | `aarch64-linux-android` | `qemu-aarch64` |
| `android-x86_64` | `x86_64` | `x86_64-linux-android` | native static Bionic executable |

Both presets use API 21 with release assertions. Each produces `libSDL3.a` and
`libSDL3.so`. Both presets support flexible memory page sizes with NDK 27
or newer. The ELF checks verify each load segment's alignment and its file
offset relative to the virtual address for 16 KiB pages. Use the same
[Android linker settings](https://developer.android.com/guide/practices/page-sizes)
for the application's own shared libraries. The following example uses NDK
27.3.13750724 and qemu-user.

```sh
export RUSTV_COMPILER=/absolute/path/to/rustv1
export RUSTV_NATIVE_RUSTC="$(rustup which rustc)"
export ANDROID_NDK_HOME="$ANDROID_SDK_ROOT/ndk/27.3.13750724"
export CMAKE_BUILD_PARALLEL_LEVEL=4
tools/cross.sh android build/android
tools/cross.sh android build/android-original --reference
python3 tests/cross.py android build/android-original/libSDL3.a build/android/libSDL3.a
```

The engine configuration includes Android input, audio and video. Add
`--all-devices` in a separate directory for the camera, sensors, haptics,
HID, battery status, file dialogs, virtual joystick and SDL automation tests.

```sh
tools/cross.sh android build/android-devices --all-devices
tools/cross.sh android build/android-devices-original --reference --all-devices
python3 tests/cross.py android build/android-devices-original/libSDL3.a \
  build/android-devices/libSDL3.a
python3 tests/android.py build/android-devices
python3 tests/android.py build/android-devices-original --reference
```

For x86-64, use separate directories for each ABI, profile and provider.
With `ANDROID_NDK_HOME` and the RustV toolchain set as above, run

```sh
tools/cross.sh android-x86_64 build/x64 --all-devices
tools/cross.sh android-x86_64 build/x64-original --all-devices --reference
python3 tests/cross.py android-x86_64 build/x64-original/libSDL3.a build/x64/libSDL3.a
python3 tests/android.py build/x64
python3 tests/android.py build/x64-original --reference
```

The [Android checker](../tests/android.py) compares ELF symbols and versions,
shared dependencies and driver entries. It uses the NDK's static Bionic
runtime. It checks the ELF machine before selecting a compiler or runner.
Use `--runner PATH` for an alternative launcher. The headless activity records all 67 JNI methods and
41 static callback lookups. It supplies an empty assets directory, local app
storage and dummy display and audio drivers. Attempts to use actual hardware
in these tests trap. The [device probe](../tests/android_hid.c) exercises
the registered HID callbacks with synthetic USB and Bluetooth packets,
asynchronous replies, permissions, disconnects and activity restarts.
The [power check](../tests/android_power.c) covers four battery states
including the unknown time remaining on an unplugged device. General
automation simulates USB power. Both libraries ran the same 376 cases
with 362 passes and 14 skips on arm64 under QEMU. On x86-64 both had
370 passes and six skips. The [file probe](../tests/android_files.c)
checks Bionic's architecture-specific `stat` layout, an 8 GiB + 19 byte
sparse file, nanosecond timestamps, directory detection and large seeks.
The [formatting probe](../tests/variadic.c) exhausts register arguments,
forces buffer growth and checks callbacks. The [CPU and PNG probe](../tests/desktop.c)
compares processor features, alignment and twelve encoded images.

The [callback wait test](../tests/android_callbacks.c) runs on each RustV
Android archive. It checks 128 idle polls directly against the lifecycle
semaphore and then queues a batch with one real event between two poll
markers. Only real work should wake a blocked thread. The test runs
`SDL_EnterAppMainCallbacks` without a window and requires resume and
low-memory notifications to reach the next iteration. Termination must
leave the loop even when the immediate callback has drained the quit event.

SDL's Android event pump can deliver lifecycle callbacks without adding
events to the queue. The RustV callback driver remembers those deliveries
across a wait. A public `SDL_WaitEvent` call continues to require an event
in the queue. An internal poll marker never wakes the Android pump by itself.
Before sleeping, the pump checks for work posted with `SDL_RunOnMainThread`.
The test queues two callbacks from workers so the second arrives while
the main thread is running the first.

The [EGL test](../tests/android_egl.c) replaces the EGL binding function
with a recorder. It checks window binding, surface loss, binding without
a surface on a capable driver and unbinding. When an activity is already
losing its surface, the OpenGL ES renderer releases CPU allocations and
destroys its context even if individual GL deletion calls are unavailable.

On an API 35 x86-64 emulator the [palette client](../bindings/examples/palette.rv)
ran as both x86-64 and translated ARM64. The SDL thread accumulated no
measurable CPU time across three idle samples at startup, after resume
and after two density changes. Both packages restored the selected color
without input and accepted another tap. The window receives an expose event
when Android restores focus, so an event-driven renderer can redraw after
its replacement surface becomes visible.

For a Cargo app using `sdl3-sys` with `build-from-source`, point the target
linker at the NDK. Run the wrapper from the application directory.

```sh
port=/absolute/path/to/RustV-SDL
bin="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin"
export CARGO_TARGET_AARCH64_LINUX_ANDROID_LINKER="$bin/aarch64-linux-android21-clang"
export CC_aarch64_linux_android="$CARGO_TARGET_AARCH64_LINUX_ANDROID_LINKER"
export CXX_aarch64_linux_android="${CC_aarch64_linux_android}++"
export AR_aarch64_linux_android="$bin/llvm-ar"
export RANLIB_aarch64_linux_android="$bin/llvm-ranlib"
"$port/tools/cargo.sh" rustc --locked --lib --release \
  --target aarch64-linux-android --crate-type cdylib
```

For x86-64, change the target triple to `x86_64-linux-android`, the Cargo
linker variable to `CARGO_TARGET_X86_64_LINUX_ANDROID_LINKER`, and the C and
archive tool variable suffixes to `x86_64_linux_android`. Use the NDK's
`x86_64-linux-android21-clang` compiler. The companion Android toolchain
under `port/cmake/x86_64` selects the matching ABI for CMake.

Applications using Lantern's Android builder can set `RUSTV_SDL_DIR` to this
checkout. Set `LANTERN_ANDROID_ABI=x86_64` to select x86-64 with a builder
that supports both targets. SDLActivity loads `libSDL3.so` and the application library separately.
Use the `sdl3-sys` output directory from the current Cargo build. Its
`lib/libSDL3.so` must match `build/libSDL3.so`. The archive is available
alongside the shared library for the checks above.

## Checking Vulkan window lifetime

Linux, Windows and Android share the RustV code for
[window ownership](../port/adapter/SDL_gpu_window.rv),
[command buffer acquisition](../port/adapter/SDL_gpu_present.rv),
[submission and fences](../port/adapter/SDL_gpu_submit.rv),
[surface replacement](../port/adapter/SDL_gpu_surface.rv),
[swapchain negotiation](../port/adapter/SDL_gpu_swapchain.rv) and
[image ownership](../port/adapter/SDL_gpu_images.rv).
The driver checks the window's format, color space, present mode, alpha
support and legal image count before creating a swapchain. A surface with
a two-image limit cannot use SDL's three-image mailbox mode. Check
`SDL_WindowSupportsGPUPresentMode` and keep FIFO as a fallback.
When the window loses its surface, the driver waits for pending work,
releases fences, destroys the old swapchain, then retires its surface.
If the window is minimized or Android is between native windows, the app
can receive a successful acquisition with a null texture. Submit the
command buffer, keep pumping events and try the next frame. On a hard
failure, the SDL error describes the operation that failed.

`SDL_AcquireGPUSwapchainTexture` polls for an image. The waiting variant
gives Vulkan up to one second per image request, so the window thread can
pump events even when presentation stalls. Waiting for an earlier GPU
submission is separate. If the surface changes during enumeration or
acquisition, the next call refreshes the swapchain. See the
[Vulkan acquisition rules](https://docs.vulkan.org/refpages/latest/refpages/source/vkAcquireNextImageKHR.html).

### Command buffer completion

A submitted command buffer holds a fence until the GPU finishes. Each
presented window keeps a reference until its frame slot can be reused.
If the app calls `SDL_SubmitGPUCommandBufferAndAcquireFence`, it gets an
independent reference. Release it with `SDL_ReleaseGPUFence` as soon as
the app no longer needs to query or wait on it. A release alone does
not guarantee that a download is ready to read.

A failed submission invalidates the images reserved by that buffer.
A failed presentation can occur after the GPU accepted the submission.
The driver tracks that work to completion and recreates any window whose
image could not be presented. See the Vulkan rules for
[fence reset](https://docs.vulkan.org/refpages/latest/refpages/source/vkResetFences.html)
and [submission](https://docs.vulkan.org/refpages/latest/refpages/source/vkQueueSubmit.html).

### Verification

Run the ordering checks on the host with the RustV 0.1.0-dev compiler. The
optional Linux archive also runs the image tests against the driver
and SDL's real allocation, mutex and hash table functions.

```sh
python3 tests/vulkan_surface.py
python3 tests/vulkan_surface.py --library build/linux/libSDL3.a
```

The host tests simulate surface loss, a failed wait, a failed replacement
and a deferred redraw. The image tests inject errors into every allocation,
image query, view and semaphore creation in two swapchains. They cover
inline and heap storage, changed image counts and repeat cleanup. The
[negotiation tests](../tests/vulkan_swapchain.rv) inject errors and surface
changes at all seven driver calls, check timeouts for polling and waiting,
and verify exactly which swapchains are retired. These tests need no display
or GPU.

The [ownership tests](../tests/vulkan_window.rv) use SDL's dummy video driver
and two real SDL windows. Injected allocation and property failures leave the
first claim usable. The tests check resize callbacks, claims on the wrong
device, repeated claims and final cleanup during device destruction.
The [acquisition tests](../tests/vulkan_present.rv) fail each of the three
command buffer allocations for a second window. The first window stays
queued, so the program can still submit it or retry the second acquisition.
A command buffer accepts at most 16 distinct swapchains and rejects a
second image request for a window it already holds.

The [submission tests](../tests/vulkan_submit.rv) reject any attempt to
reset or destroy a busy fence. They exercise early release, pool allocation
failures, errors during fence creation and reset, failure to finish or
submit a command, and failed presentation on either window. The live
[GPU probe](../tests/gpu.c) and its
[direct RustV version](direct.md#check-the-vulkan-driver-from-rustv)
release their first four fences immediately,
wait for completion and check all 19,573 pixels across 23 submissions.

Use `--multi-window` for a live two-window run. This checks table growth,
window switching, release out of order, several claims on the same window
and reuse after replacing the device. It explicitly shows the next window
because kiosk compositors can withhold presentation callbacks from covered
surfaces.

On a desktop where both windows can present at once, run `--paired`.
Weston's desktop shell meets this requirement. With the kiosk shell,
a covered window can stall both the reference and the RustV build.
Each command buffer acquires two images, clears both and submits one fence.
The test alternates the order of the windows and presents eight pairs for
each frame limit from one to three.

Run the [GPU probe](../tests/gpu.c) with `--recreate` on a window system
that permits a 512 by 288 drawable. It alternates between polling
and waiting, requests a resize mid-frame sequence,
checks the new swapchain extent, releases the window, claims it again and
presents a second set of frames. The ordinary run requires no resize.

## Port coverage

All four presets use the [portable kernels](../port/src), [native ABI](../port/adapter/abi.rv),
[software adapters](../port/adapter/software.rv) and [fallback math](../port/adapter/math.rv).
Their archive members are `rustv_sdl.o`, `rustv_native.o`,
`rustv_software.o` and `rustv_math.o`. The 18 software adapters call the
same typed kernels as the Linux build. [API names](../port/adapter/api_names.rv)
match SDL's direct browser and Android calls and the Windows dynamic dispatch table.
Pointer limits follow the target address space. On Win64 a pointer is 64 bits
and a C `long` is 32 bits.

### Software surfaces

The [software renderer](../port/adapter/SDL_render_sw.rv) and the
[surface](../port/adapter/RustV_surface.rv), [rotation](../port/adapter/RustV_rotate.rv)
and [pixel](../port/adapter/RustV_pixels.rv) modules share one implementation
across targets. Their structure definitions come from each target's ABI.
The [static probe](../tests/smoke.c) checks an asymmetric, scaled panel,
including every pixel outside the destination rectangle. See the
[panel comparisons](direct.md#draw-a-resizable-texture-panel) for more
coverage of clipping, filtering and draw order.

### Windows and fullscreen displays

The [video module](../port/adapter/SDL_video.rv) shares window creation,
display selection, fullscreen changes, focus and graphics contexts. Linux
keeps its Wayland preference and resets progress indicators on creation.
Win32 applies the minimized state during creation. Android consults the
activity before minimizing a fullscreen window on focus loss. Emscripten
defaults to a software window framebuffer and reports that EGL entry
points are unavailable. Android and the browser start with an ES profile.

The [mode test](../tests/display_modes.c) installs 288 modes in a dummy
display. It checks duplicate insertion, list ordering, selection and the
fields returned for 2,048 requests. It includes a 60000/1001 Hz rate,
portrait and square screens and a resolution available only at high
density. Cross-checks compare the resulting transcript with SDL built for
the same target. For desktop graphics, see the
[fullscreen test](direct.md#verify-fullscreen-and-opengl).

### Input and window events

Linux, Windows, Android and Emscripten use the same
[keyboard](../port/adapter/RustV_keyboard.rv), [keymap](../port/adapter/RustV_keymap.rv),
[mouse](../port/adapter/RustV_mouse.rv), [pen](../port/adapter/RustV_pen.rv),
[touch](../port/adapter/RustV_touch.rv) and [window event](../port/adapter/RustV_windowevents.rv)
code. The drivers still receive platform events. Windows reads its system
double-click interval and checks the video thread for mouse capture.
Android keeps the input connection across focus changes and enables
mouse-to-touch synthesis by default. The browser reads contact pressure
on its event thread.

The same [event pump](../port/adapter/RustV_events.rv) handles queue
storage, main-thread callbacks, watchers and logging. Linux pumps Udev
and D-Bus. Windows and Linux wake the selected window through the video
driver. Emscripten starts its single-threaded queue without creating a
mutex. Android sleeps on the lifecycle queue. A poll boundary must not
wake that queue. The main callback loop checks for pending work before
blocking, including notifications that an app callback already consumed.

[Event descriptions](../tests/event_description.c) check the public
text and byte counts against SDL, including a timestamp above 2^53,
signed fields, Unicode, unknown events and short buffers. The script uses
the matching target and C library for each comparison. Run the Linux
[queue probe](../tests/event_queue.py) with `--compiler "$RUSTV_COMPILER"`
to check the portable timeout rules as well.

[Key lookup checks](../tests/key_hints.c) install layouts on the dummy
video driver. They check both event keycodes and raw layout lookups with
and without Num Lock, Shift and the `SDL_KEYCODE_OPTIONS` hint. The
cross-platform runners exercise these checks against both archives.
For longer keyboard, mouse, pen and touch comparisons on Linux, pass
the upstream SDL build and a direct or overlay build.

```sh
for input in keyboard mouse pen touch
do
    python3 "tests/$input.py" "$reference" "$ported"
done
```

The direct build has no SDL configure step. The probes compile against
the matching upstream configuration headers and link each archive in
turn. The mouse probe also uses the generated RustV header to check
fractional movement and click timing at the thresholds.

### Two-dimensional rendering

The [shared renderer](../port/adapter/RustV_render.rv) selects backends
in SDL preference order. The full Windows build lists Direct3D 11, 12
and 9, OpenGL, OpenGL ES 2, Vulkan, GPU and software. Linux starts at
OpenGL, Android at OpenGL ES 2, and the browser uses OpenGL ES 2 and
software. Android keeps its activity lock and window visibility handling.

One [OpenGL ES 2 backend](../port/adapter/SDL_render_gles2.rv) handles
all four platforms. Android binds its 57 functions directly to GLES.
Windows, Linux and the browser look up the same names on the active
context. If an Android surface goes away, cleanup can still free CPU
storage without making GL calls on another context.

The WebGL driver reads optional [window properties](direct.md#configure-webgl-per-window)
when opening each context. An app can request frame retention or a power
preference without replacing any browser method. Existing windows keep
their own settings.

WebGL uploads vertices through a ring of eight buffers. On context loss
[the browser adapter](../port/adapter/web_gles_recovery.rv) releases the
old names while keeping outstanding streaming locks valid. On restore it
uses the same state setup as a new renderer. The browser test interrupts
two frames and forces a framebuffer error during a third recovery.

The [smoke test](../tests/smoke.c) draws a 5 × 5 texture into a 19 × 13
target and checks every pixel twice, with a stretched center and a tiled
center. For the larger comparison against SDL see
[resizable panels](direct.md#draw-a-resizable-texture-panel).

### Audio streams and devices

The same [device implementation](../port/adapter/SDL_audio.rv) manages
stream bindings, playback, capture, hotplug and shutdown on every target.
Each build selects its own drivers. Windows uses WASAPI and DirectSound.
Android uses AAudio and OpenSL ES. The browser uses Web Audio. All three
also support disk and dummy output. Win64 worker threads use the Windows
C runtime's start and end functions.

The [audio check](../tests/audio_device.c) compares channel order, gain
and the lifetime of borrowed buffers. It runs without an audio device
under Node. Native tests also initialize and shut down dummy playback
twice. These checks do not exercise a physical output or microphone.
For stereo rate conversion, see the [RustV client](direct.md#stream-a-second-of-stereo-audio).

### Android library

Use the [standalone RustV APK tests](direct.md#build-a-local-android-app) to
check the shared Vulkan driver and the GPU renderer on a device.

The [runtime](../port/adapter/android_runtime.rv) and [variadic entry points](../port/adapter/android_args.rv)
complete the six-object archive. They replace 213 original members in the
engine build and 246 with all devices. The runtime includes the JNI activity,
OpenGL ES, Vulkan, OpenSL ES and AAudio paths. The Android shared library
exports 1,270 versioned symbols, including `JNI_OnLoad`. It uses the Android
system libraries and the Java activity from SDL 3.4.14.

The [HID driver](../port/adapter/android_devices.rv) owns the JNI manager
reference and tracks the active registration. It keeps the newest sixteen
reports per device, reserves space for a Bluetooth report ID on short reads,
and wakes readers when a device or its activity is removed. The arm64 math
implementation uses fused operations at the same expression boundaries as
NDK Clang. The x86-64 port preserves separate rounding. Both match the NDK
for inputs with two distinct NaN payloads. The static archive keeps the private range-reduction helpers
internal because Bionic uses the same C symbols with a different ABI.

The [Android manifest](../port/cmake/AndroidSources.cmake) checks the
upstream sources. The [CMake selection](../port/cmake/Android.cmake)
requires one of the tested device sets. The native modules were ported from
SDL 3.4.14 with Clang and C2Rust and compile from RustV. JNI table offsets
and the window, audio, event, sensor, camera and synchronization layouts have
compile-time checks. A physical device is still needed to validate the
display, microphone, camera, Bluetooth hardware and vendor graphics drivers.

### Browser library

For either device set above, the single-threaded Emscripten build uses
eight RustV objects for the entire SDL3 static library. Run `emar t libSDL3.a`
in the build directory to see its contents. SDL's tests, application code,
the Emscripten runtime and browser APIs are separate from the library.

The four additional objects are `rustv_web_threads.o`, `rustv_web_services.o`,
`rustv_web_runtime.o` and `rustv_web_args.o`. [Thread storage](../port/adapter/SDL_thread.rv)
owns expandable error buffers and runs registered destructors. The
[shared services](../port/adapter/web_services.rv) include property bags,
hints, storage, audio and the dummy video driver. The browser schedules
dummy playback and recording through Emscripten intervals. It cancels
each interval before releasing the device.

The [runtime](../port/adapter/web_runtime.rv) implements windows, browser
events, audio, gamepads, offscreen rendering, GLES, images, timers and the
remaining SDL interfaces. The `rv_web_devices` configuration adds camera,
sensor, power and virtual input support. [Variadic calls](../port/adapter/web_args.rv)
use the packed argument pointer defined by the wasm32 Emscripten ABI. Their
entry points compile separately so that the caller's backend packs arguments
before resolving the calls.

The [linking helper](../port/cmake/wasm_exports.py) preserves JavaScript
entry points and marks the segments for embedded scripts and library
dependencies. The browser backend still uses these scripts to call web APIs.
The [comparison](../tests/wasm_segments.py) checks every snippet against the
same SDL build. It accounts for three dummy audio timers replaced by typed
Emscripten calls and checks one specific change to the pointer callback.
That callback copies the pressure field before the pen-only axes. The test
also pins two upstream drag handlers, six Web Audio programs and the
full profile's five camera scripts by digest. It compares their replacements with the RustV sources byte for
byte, including whitespace. All other scripts and dependencies must match.

The [Web Audio backend](../port/adapter/web_SDL_emscriptenaudio.rv)
uses a shared audio context and one registration per open direction. SDL
plays interleaved f32 frames and records from the browser's per-channel
buffers. While waiting for permission it records silence. A late stream
is stopped if its registration has already closed, even when another
device opened at the same address. Closing playback leaves a live capture
running and vice versa. Closing the last device releases the context.

The [browser camera](../port/adapter/web_SDL_camera_emscripten.rv) in the
full profile reserves the device while the browser waits for permission.
A second open fails until the first handle closes. Surface allocation
waits for the actual video size, even if the application requests a
particular output format. Missing track dimensions fall back to the video
element and a missing frame rate defaults to 30 Hz. Close cancels the
scheduled animation frame, detaches the video element and stops the
tracks. A delayed permission result can only affect its original open.
The [offline camera check](direct.md#run-the-same-app-in-a-browser)
exercises this with generated video in a browser.

The [RustV browser driver](../port/adapter/web_SDL_emscriptenevents.rv)
passes finger pressure through to SDL. In the 3.4.14 snapshot this field is
fixed at 1. A pressure change at a stationary contact produces a motion
event with zero displacement. When the browser reports a new position
on release, SDL sends that last displacement at the previous pressure,
then an up event at zero pressure. A cancellation ends just that finger.
A later leave or release for that ID cannot create a new press.

The pen driver reads the [DOM button mask](https://www.w3.org/TR/pointerevents3/#the-buttons-property).
A normal tip release produces `SDL_EVENT_PEN_UP`. When the browser
interrupts a held pen, the driver releases the barrel buttons and resets
the axes. It sends `SDL_EVENT_PEN_PROXIMITY_OUT` before releasing the tip.
Use that event to cancel a stroke in progress. The pen can reenter with
the same pressure and tilt and start a fresh stroke.

[Browser timers](../port/adapter/web_RustV_timer.rv) run on the event loop.
Returning zero ends a timer. A new interval includes time spent inside the
callback, as specified by [SDL_AddTimer](https://wiki.libsdl.org/SDL3/SDL_AddTimer)
and [SDL_AddTimerNS](https://wiki.libsdl.org/SDL3/SDL_AddTimerNS). Timer IDs
remain stable while the browser schedules the next wakeup. Long delays
are split to stay within the browser's signed 32-bit millisecond range.
A nanosecond interval is preserved for the callback, but the browser
schedules whole milliseconds and can delay a background tab further.

The [callback loop](../port/adapter/web_SDL_sysmain_callbacks.rv) finishes
SDL cleanup and cancels the main loop before delivering the exit status
on the next turn. The [client helper](../tools/client.py) builds with
`EXIT_RUNTIME=1` so the page can receive the final status.

The [browser example and probes](direct.md#run-the-same-app-in-a-browser)
cover these paths in Chromium and Firefox.

The native source files are maintained in RustV. They were initially
translated from SDL 3.4.14 using Clang and C2Rust, then adapted for this
target. Building them requires no translation from C. [Web.cmake](../port/cmake/Web.cmake)
checks the driver set, pointer size, thread model and assertion level.
Pthreads and other unrecognized configurations retain the matching subset of
the port alongside upstream drivers. Use separate build directories for the
two device sets and run the checks above after changing the toolchain.

### Desktop library

Both Win64 builds have six RustV archive members. The four common
objects above are joined by [the Win64 runtime](../port/adapter/win_runtime.rv)
and [dynamic dispatch](../port/adapter/SDL_dynapi.rv). The DLL uses the same
objects, the upstream version resource and a module definition generated
from the pinned SDL dispatch table. The [cross test](../tests/cross.py)
compares all 1,271 exported names and ordinals to the original DLL. It checks
all 1,270 dispatch slots and each of the 10,161 valid table prefixes, tests
concurrent startup and loads the original DLL as an external SDL provider.

The [Windows configuration](../port/cmake/Windows.cmake) selects Win32,
DirectInput, Raw Input, Windows Gaming Input, XInput, DirectSound and WASAPI.
It includes the software, Direct3D, OpenGL, GLES, Vulkan and GPU renderers.
The default engine configuration disables the optional camera, sensor,
power, HID, haptics, dialog and tray features. The `--all-devices` build
includes Media Foundation cameras, Windows sensors and power reporting,
native Windows HID, virtual joysticks, DirectInput haptics, dialogs and
tray icons. Neither preset needs GameInput or libusb. The [Win64 variadic entries](../port/adapter/win_args.rv) use the
caller's register home slots and pass the resulting argument list to SDL's
V functions. Check these with the included integer, floating point,
wide string, logging and rendered text probes.

These modules started as translations of SDL 3.4.14 with Clang and C2Rust.
They now build directly from RustV. SDL and platform libraries keep their
existing binary interfaces. Compile-time checks cover key Windows, surface,
event, GPU, audio, thread and input layouts. Tests run under Wine can exercise
Vulkan via a software driver. Physical controllers, audio endpoints and
native Direct3D drivers require separate testing on Windows.

The [archive check](../tools/cross.sh) rejects a mixed or stale archive in
any cross preset. In a custom CMake build, unrecognized configurations
retain the matching subset of RustV-SDL and upstream drivers. The
[Linux driver groups](linux.md) have their own ABI checks and selection rules.

The [build helper](../tools/cross.sh) defaults to the engine's joystick-enabled
device set. `SDL3_SOURCE_DIR` can point to another clean SDL 3.4.14 source
tree. A reference and a port each need a separate build directory.
[Cross.cmake](../port/cmake/Cross.cmake) checks the Rust target library
and selects a local backend launcher for `build-lib` in the build directory.
This leaves the installed compiler and the caller's environment unchanged.
