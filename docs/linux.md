# Linux platform port

The [direct build](direct.md) supports glibc on x86-64, [ARM64](linux-arm64.md) and [RISC-V](linux-riscv64.md) with fixed device profiles. The following upstream integration instructions target x86-64. The [integration build](../README.md#build-with-the-upstream-headers-and-tests) and [Cargo toolchain](../port/cmake/Cargo.cmake) with RustV 0.1.0-dev share the same SDL headers and use the usual C calling convention.

## Following a call

[SDL_dynapi.rv](../port/adapter/SDL_dynapi.rv) declares the 1,270 ordered API slots, initializes the dispatch table once and implements `SDL_DYNAPI_entry` for external providers. The table supports older clients that request only a prefix. The [provider test](../tests/dynamic.c) checks the public entry point, 10,161 prefix sizes, concurrent calls and the behavior of `SDL3_DYNAMIC_API` with a missing or functioning provider.

For `SDL_LoadFileAsync`, SDL's public dynamic API dispatches to `SDL_LoadFileAsync_REAL` in [SDL_asyncio.rv](../port/adapter/SDL_asyncio.rv). The function allocates the result buffer and submits the read to SDL's asynchronous I/O interface. The [generic backend](../port/adapter/SDL_asyncio_generic.rv) manages the work queue and the [mutex implementation](../port/adapter/SDL_sysmutex.rv) uses pthreads. The caller retrieves the outcome from the queue and releases the returned buffer using `SDL_free`.

[SDL_quit.rv](../port/adapter/SDL_quit.rv) installs handlers only where the application has left the default signal disposition. A signal handler records a pending quit in an atomic flag. The event pump consumes the flag before dispatching the event. This keeps allocation and application callbacks out of signal context.

[SDL_posixprocess.rv](../port/adapter/SDL_posixprocess.rv) passes the environment, working directory and pipe actions to `posix_spawn`. [SDL_thread.rv](../port/adapter/SDL_thread.rv) manages thread-local state. [SDL_audio.rv](../port/adapter/SDL_audio.rv) owns device and stream dispatch when the configured desktop audio backends match. SDL's configure-time choices control driver registration.

The [fallback math functions](../port/adapter/math.rv) use the word order of the target ABI. They come from the [bundled math sources](../port/cmake/MathSources.cmake), including their original notices. The static SDL archive embeds `rustv_math.o`. The shared build can select the same object from `SDL_uclibc`. Public math calls still use the platform library when SDL enables it.

## Desktop graphics

A desktop build with the libraries listed in [Desktop.cmake](../port/cmake/Desktop.cmake) selects `X11`, `Wayland`, `Protocols`, `Kms` and `Video` together. Check the `RustV-SDL Linux subsystems` line in CMake's output. For example, disabling X11 keeps SDL's configured video drivers. The combination matters because drivers share records and a registry of the enabled backends. The [video inputs](../port/cmake/VideoSources.cmake) include the shader data compiled into the renderers.

[SDL_video.rv](../port/adapter/SDL_video.rv) selects a display driver. The [Wayland loader](../port/adapter/SDL_waylanddyn.rv) resolves required and optional functions, shares loaded libraries across callers and clears slots on the last unload. [RustV_render.rv](../port/adapter/RustV_render.rv) owns the renderer state and texture commands. The [rendering ABI checks](../port/adapter/bridge_RustV_render.h) verify the debug text formatter's interface and supply a C adapter when explicitly selected or needed.

[Protocols](../port/adapter/protocols.rv) supplies immutable Wayland interface and message tables. Run `python3 tools/wayland.py --check` to compare them with SDL's 24 XML files. After reviewing an XML change, run the command without `--check` to update [the data](../port/adapter/protocol_data.rv) and [digests](../port/cmake/ProtocolsSources.cmake). The [protocol probe](../tests/protocols.c) reads the compiled descriptors using the system Wayland headers. It compares all 91 interfaces and 442 request and event signatures, including object references by identity.

The [2D renderer](../port/adapter/RustV_render.rv) shares texture, geometry, viewport and command queue handling across platforms. A [panel comparison](direct.md#draw-a-resizable-texture-panel) tests clipping and scaling with the software driver. For private structure layouts the [software probes](../tests/software_records.py) use the overlay's own build configuration, or the reference build's header when testing a direct build. The direct library itself needs no headers.

Two rendering details are specific to this port. When nearest sampling at an exact even integer reduction lands on a texel boundary, the renderer selects the higher index consistently. When Vulkan offers an sRGB swapchain for a linear output, [readback](../port/adapter/SDL_render_vk_driver.rv) decodes the packed format and returns a linear floating-point surface.

Run the following in an X11 session. Use `SDL_VIDEO_DRIVER=wayland` for a Wayland session. These tests create windows. The [mock loader](../tests/wayland.c) in `tests/native_abi.py` needs no display. It compares all 129 dynamic slots with the original driver, including missing symbols and repeated load and unload calls.

```sh
SDL_VIDEO_DRIVER=x11 build/port/rustv-sdl-smoke
SDL_VIDEO_DRIVER=x11 SDL_AUDIO_DRIVER=dummy \
  build/port/upstream/test/testautomation --seed RVSDL3414 --filter Render
```

## GPU, audio and I/O

The [GPU commands](../port/adapter/SDL_gpu_commands.rv) provide the public GPU API and [Vulkan](../port/adapter/SDL_gpu_backend.rv) records commands and manages resources. The Vulkan driver keeps small temporary arrays inline and releases larger allocations through SDL's allocator. Run [the GPU probe](../tests/gpu.c) on a Vulkan-capable host to check offscreen readback, padded rows, fence waits and presentation. Use `--headless` to omit the presentation stage when the chosen SDL video driver supports Vulkan without a window.

```sh
cmake --build build/port --target rustv-sdl-gpu
SDL_VIDEO_DRIVER=x11 build/port/rustv-sdl-gpu
```

The [texture size check](direct.md#check-gpu-texture-sizes-without-a-device)
also works on a headless host. The Linux ABI test runs both libraries
through all block sizes, storage layouts and pixel-format aliases without
loading a Vulkan driver.

The [audio device layer](../port/adapter/SDL_audio.rv) shares its stream
and buffer ownership code with Windows, Android and the web. Run the
[headless client](direct.md#stream-a-second-of-stereo-audio) to check the
sample stream directly. To check the queue against the upstream library,
build the matching upstream reference and run

```sh
python3 tests/audio_queue.py build/reference build/linux --sanitize --compiler "$RUSTV_COMPILER"
```

With the direct build, the C probe uses the matching reference build's
private SDL configuration. The overlay build provides its own.

The Linux audio drivers are separate RustV compilation units for [ALSA](../port/adapter/alsa.rv), [PulseAudio](../port/adapter/pulse.rv), [sndio](../port/adapter/sndio.rv) and [PipeWire](../port/adapter/pipewire.rv). The PipeWire driver retains the notices for the inline PipeWire and SPA routines. The [image implementation](../port/adapter/SDL_stb.rv) includes SDL's adaptations of stb_image and miniz. The [CPU probe](../port/adapter/SDL_cpuinfo.rv) uses x86-64 intrinsics and honors `SDL_CPU_FEATURE_MASK`.

[Streams](../port/adapter/streams.rv) and [Surface](../port/adapter/surface.rv) replace all the executable code in their earlier partial overlays. Their C translation units verify function types and record layouts at compile time against the real headers. The [C contracts](../port/adapter/rv_contract.h) pair with RustV size, alignment and offset checks. [I/O](../port/adapter/io.rv), [logging](../port/adapter/logging.rv), [D-Bus](../port/adapter/dbus.rv), HID, rendering and public dispatch share the [RustV variadic definitions](../port/adapter/varargs.rv). The [configure probe](../port/cmake/Variadic.cmake) checks the selected backend for native C variadic syntax, typed access, copying, size and alignment. Public entry points forward to the selected provider. Long formatted messages retry with a fresh list. The tests compare mixed integer and floating-point calls, wide strings, log output and rendered text.

On Linux x86-64 the [System V implementation](../port/adapter/sysv_args.rv)
also works with stable edition 2024 backends. It saves the six integer and
eight floating-point argument registers, accounts for the named parameters
and passes a cursor to the matching V function. The debug text entry takes two
fixed floats. D-Bus calls can exhaust the integer registers before the first
optional argument. The tests cover both cases and arguments on the stack.

| `RUSTV_SDL_VARIADIC` | Selection |
| --- | --- |
| `AUTO` (default) | Try compiler support, then System V, then C compatibility adapters. |
| `ON` | Require either RustV implementation. |
| `SYSV` | Require the System V implementation. |
| `OFF` | Use the seven C adapters for comparison. |

Use `python3 tests/native_abi.py --require-rustv build/reference build/port/upstream`
to reject residual SDL implementation code in either original or generated
C objects. The compile-time header checks should have no executable symbols.

[Software](../port/adapter/software.rv) supplies the native entry points for the portable RustV kernels. Its [source manifest](../port/cmake/SoftwareSources.cmake) includes 18 adapters for audio, bitmap and WAVE files, calendar arithmetic, pixel formats, drawing, blits, scaling, YUV and other software routines. The corresponding `.c.in` files support alternate SDL configurations. Sanitizer probes link the selected native object when it is present. In that case the sanitizers apply to the probe and its C dependencies.

The PipeWire audio and camera modules build their format records directly from typed SPA properties. Run `python3 tests/pipewire.py build/port/upstream` with the SPA development headers and `pkg-config`. This rebuilds the lowered private functions with test-only exports. [The probe](../tests/pipewire.c) compares the buffers, parser outputs and builder state against the installed headers over varying capacities. It needs no physical device or running PipeWire daemon.

The [D-Bus and HID probe](../tests/bus.py) runs each SDL library under `dbus-run-session` with the system bus disconnected. It registers, checks and releases names only on those private buses. The same probe checks global and device-specific HID error paths without opening hardware.

The [report descriptor parser](../port/adapter/SDL_report_descriptor.rv) is
shared by the Linux and Win64 HID drivers. It reads little-endian values at
arbitrary bit offsets and handles repeated usages without expanding an entire
usage range. The [report tests](../tests/reports.py) compare 536 reports
with the original library, then exercise packed values and invalid lengths.
Run `python3 tests/reports.py build/reference build/port/upstream` with the
full static libraries.

## Device selection

A full Linux desktop build selects [controller drivers](../port/adapter/controllers.rv), [Linux joystick discovery](../port/adapter/SDL_sysjoystick.rv), [HID](../port/adapter/hid.rv), [virtual devices](../port/adapter/virtual.rv), [camera support](../port/adapter/cameras.rv), [power reporting](../port/adapter/power.rv), [dialogs and trays](../port/adapter/dialogs.rv). HIDAPI source notices remain in [SDL_hidapi.rv](../port/adapter/SDL_hidapi.rv) with the original distribution under [upstream](../upstream/src/hidapi).

The smaller build used by LanternEngine selects [Minimal](../port/adapter/minimal.rv) for subsystems disabled by `sdl3-sys`. It shares the joystick implementation and event pump with the full build. Device tables, polling and API responses follow the enabled features. The library can still receive events from the Linux joystick backend. Disabled cameras and haptics stay disabled. [Inactive.cmake](../port/cmake/Inactive.cmake) also omits sources that would otherwise produce empty objects on this target.

The [power query](../port/adapter/SDL_power.rv) accepts either output
pointer, both or neither on Linux, Android, Windows and WebAssembly. On
the full Linux build it tries UPower, sysfs, ACPI and APM in that order.
The [sysfs reader](../port/adapter/SDL_syspower.rv) skips peripheral
batteries and prefers the longest reported runtime across system
batteries. If the driver omits the time, a discharging battery with
energy and power readings can supply an estimate. A negative time can
also be a valid result when the duration is unknown. Builds with power
disabled return `SDL_POWERSTATE_UNKNOWN` and -1 for both outputs.

To exercise the libraries against the same simulated batteries, install
Bubblewrap and supply the directories containing `libSDL3.so`. The third
library is optional. The [comparison](../tests/linux_power.py) mounts
a temporary read-only sysfs view for each process. It checks all four
pointer combinations, including when no system battery is present.

```sh
python3 tests/linux_power.py build/reference build/port/upstream --engine build/engine
```

Linux, Android, Windows and WebAssembly share the same [controller
table](../port/adapter/controller_type.rv). It contains the release's 570
entries, including two duplicate IDs. Equal IDs keep their original
order so the first match wins. A `SDL_GAMECONTROLLERTYPE` override
changes the reported type and keeps the device name. For example, set
`SDL_GAMECONTROLLERTYPE=0x0f0d/0x00ed=PS4` before starting the client.

The [native ABI check](../tests/native_abi.py) links a
[probe](../tests/controller_types.c) to each static library. It reads the
device IDs from the reference header, checks neighboring and unknown
IDs and compares the two libraries with mixed case and duplicate hints.
The direct build does not need the reference header.

For a deterministic comparison without a physical controller, run `python3 tests/gamepad.py build/reference build/port/upstream`. This attaches a virtual device, exercises axes, buttons and hats, then disconnects it. The [binding check](../tests/binding.py) distinguishes the full and smaller configurations and verifies that the selected objects in the application match those built by SDL.

The smaller engine build has no virtual joystick. Its public mapping
database still supports conditional mappings. The following command also
checks the RustV parser with truncated and exact-size tokens.

```sh
python3 tests/gamepad.py build/reference build/engine --no-virtual
```

For example, append `hint:USE_CUSTOM_LAYOUT:=1,` to make a layout
available by default. An explicit false hint disables it. A leading `!`
negates the condition. SDL tests the first hint in a mapping.

## Editing the drivers

The files under `port/adapter` are the maintained source. RustV's native profile preserves FFI declarations, representation attributes and unsafe pointer operations. The initial migration used Clang and C2Rust 0.22.1 to translate the selected SDL 3.4.14 Linux code paths, consolidated shared declarations, replaced unsupported stack allocation and signal handling, and converted the result with `rustv1 project translate`. Each module records its upstream source. Original notices, including the XDG and keysym table notices, are preserved. Building this repository requires no C2Rust installation.

The [source list](../port/cmake/LinuxSources.cmake) pins every replaced input by SHA-256. [Linux.cmake](../port/cmake/Linux.cmake) excludes these C files and includes the RustV object in both SDL libraries. It forwards SDL's choices for Wayland, D-Bus, text shaping, system calls and device backends. The RustV module and its original C source change together for each optional group. The released SDK imports the same flat `port/adapter` and `port/cmake` directories. Keep new native modules there and keep `port/src` for portable RustV.

[Inputs.cmake](../port/cmake/Inputs.cmake) translates the backend's dependency list to the RustV sources it used. The next build lowers a changed tree and recompiles the affected subsystems. CMake keeps the other objects when their sources and flags stay the same.

On a different ABI or an unsupported configuration, CMake retains the corresponding upstream drivers. [Overlay.cmake](../port/cmake/Overlay.cmake) provides the fallback implementations. On the matched desktop profile, the [archive check](../tests/binding.py) rejects any original SDL C object, including generated Wayland code. Header checks use SDL's actual configuration. Set `RUSTV_SDL_VARIADIC=ON` in the CMake cache to require native variadic definitions or `OFF` to test the C adapters. System libraries retain their usual ABI. Check the build log for `RustV-SDL Linux drivers enabled` and `RustV-SDL Linux subsystems` to see which targets were selected.

## Verification

The [C layout checks](../port/adapter/rv_linux.c) use the consumer's actual SDL headers. The [native checks](../port/adapter/abi_checks.rv) validate the RustV side. Update both when a shared record changes. Keep handles opaque when only their identities cross the boundary.

```sh
rustv1 project verify port/adapter
python3 tools/wayland.py --check
cmake --build build/port --target rustv-sdl-platform rustv-sdl-smoke testautomation
ctest --test-dir build/port -R 'linux-platform|static-renderer' --output-on-failure
python3 tests/native_abi.py --require-rustv build/reference build/port/upstream
SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy SDL_RENDER_DRIVER=software \
  build/port/upstream/test/testautomation --seed RVSDL3414
```

[platform.c](../tests/platform.c) runs inside its own process, exercises signal delivery from a worker thread, tests application-owned dispositions and checks child-process pipes and an asynchronous file read with embedded zero bytes. [fallback_math.c](../tests/fallback_math.c) exercises the internal numerical routines directly, including subnormals, signed zeros, NaNs and large angles. The ABI test compares the binary transcript with the original library. The [binding check](../tests/binding.py) verifies the actual objects in a consumer's compiled `sdl3-sys` archive. The [renderer test](../tests/smoke.c) can also run on X11 or Wayland by selecting `SDL_VIDEO_DRIVER=x11` or `SDL_VIDEO_DRIVER=wayland` in a graphical session.
