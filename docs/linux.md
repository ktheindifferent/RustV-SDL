# Linux platform port

The supported native target is x86-64 Linux with glibc. Use the [standalone build](../README.md#build-rustv-sdl) or [Cargo toolchain](../port/cmake/Cargo.cmake) with RustV 0.0.2. These builds share the same SDL headers and use the usual C calling convention.

## Following a call

For `SDL_LoadFileAsync`, SDL's public dynamic API dispatches to `SDL_LoadFileAsync_REAL` in [SDL_asyncio.rv](../port/adapter/SDL_asyncio.rv). The function allocates the result buffer and submits the read to SDL's asynchronous I/O interface. The [generic backend](../port/adapter/SDL_asyncio_generic.rv) manages the work queue and the [mutex implementation](../port/adapter/SDL_sysmutex.rv) uses pthreads. The caller retrieves the outcome from the queue and releases the returned buffer using `SDL_free`.

[SDL_quit.rv](../port/adapter/SDL_quit.rv) installs handlers only where the application has left the default signal disposition. A signal handler records a pending quit in an atomic flag. The event pump consumes the flag before dispatching the event. This keeps allocation and application callbacks out of signal context.

[SDL_posixprocess.rv](../port/adapter/SDL_posixprocess.rv) passes the environment, working directory and pipe actions to `posix_spawn`. [SDL_thread.rv](../port/adapter/SDL_thread.rv) manages thread-local state. [SDL_audio.rv](../port/adapter/SDL_audio.rv) owns device and stream dispatch when the configured desktop audio backends match. SDL's configure-time choices control driver registration.

The [fallback math functions](../port/adapter/math.rv) use the word order of the target ABI. They come from the [bundled math sources](../port/cmake/MathSources.cmake), including their original notices. The static SDL archive embeds `rustv_math.o`. The shared build can select the same object from `SDL_uclibc`. Public math calls still use the platform library when SDL enables it.

## Desktop graphics

A desktop build with the libraries listed in [Desktop.cmake](../port/cmake/Desktop.cmake) selects `X11`, `Wayland`, `Kms` and `Video` together. Check the `RustV-SDL Linux subsystems` line in CMake's output. For example, disabling X11 keeps SDL's configured video drivers. The combination matters because drivers share records and a registry of the enabled backends. The [video inputs](../port/cmake/VideoSources.cmake) include the shader data compiled into the renderers.

[SDL_video.rv](../port/adapter/SDL_video.rv) selects a display driver. The [Wayland loader](../port/adapter/SDL_waylanddyn.rv) resolves required and optional functions, shares loaded libraries across callers and clears slots on the last unload. [RustV_render.rv](../port/adapter/RustV_render.rv) owns the renderer state and texture commands. The [variadic bridge](../port/adapter/bridge_RustV_render.h) passes a C argument list to the debug text formatter.

Two rendering details are specific to this port. When nearest sampling at an exact even integer reduction lands on a texel boundary, the renderer selects the higher index consistently. When Vulkan offers an sRGB swapchain for a linear output, [readback](../port/adapter/SDL_render_vulkan.rv) decodes the packed format and returns a linear floating-point surface.

Run the following in an X11 session. Use `SDL_VIDEO_DRIVER=wayland` for a Wayland session. These tests create windows. The [mock loader](../tests/wayland.c) in `tests/native_abi.py` needs no display. It compares all 129 dynamic slots with the original driver, including missing symbols and repeated load and unload calls.

```sh
SDL_VIDEO_DRIVER=x11 build/port/rustv-sdl-smoke
SDL_VIDEO_DRIVER=x11 SDL_AUDIO_DRIVER=dummy \
  build/port/upstream/test/testautomation --seed RVSDL3414 --filter Render
```

## Editing the drivers

The files under `port/adapter` are the maintained source. RustV's native profile preserves FFI declarations, representation attributes and unsafe pointer operations. The initial migration used Clang and C2Rust 0.22.1 to translate the selected SDL 3.4.14 Linux code paths, consolidated shared declarations, replaced unsupported stack allocation and signal handling, and converted the result with `rustv1 project translate`. Each module records its upstream source. Original notices, including the XDG and keysym table notices, are preserved. Building this repository requires no C2Rust installation.

The [source list](../port/cmake/LinuxSources.cmake) pins every replaced input by SHA-256. [Linux.cmake](../port/cmake/Linux.cmake) excludes these C files and includes the RustV object in both SDL libraries. It forwards SDL's choices for Wayland, D-Bus, text shaping, system calls and device backends. The RustV module and its original C source change together for each optional group. The released SDK imports the same flat `port/adapter` and `port/cmake` directories. Keep new native modules there and keep `port/src` for portable RustV.

On a different ABI or an unsupported configuration, CMake retains the corresponding upstream drivers. The public dynamic dispatch table, system libraries, platform backends outside the source list and portions of the files listed in [Overlay.cmake](../port/cmake/Overlay.cmake) still use C. Check the build log for `RustV-SDL Linux drivers enabled` to confirm that this target was selected.

## Verification

The [C layout checks](../port/adapter/rv_linux.c) use the consumer's actual SDL headers. The [native checks](../port/adapter/abi_checks.rv) validate the RustV side. Update both when a shared record changes. Keep handles opaque when only their identities cross the boundary.

```sh
rustv1 project verify port/adapter
cmake --build build/port --target rustv-sdl-platform rustv-sdl-smoke testautomation
ctest --test-dir build/port -R 'linux-platform|static-renderer' --output-on-failure
python3 tests/native_abi.py build/reference build/port/upstream
SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy SDL_RENDER_DRIVER=software \
  build/port/upstream/test/testautomation --seed RVSDL3414
```

[platform.c](../tests/platform.c) runs inside its own process, exercises signal delivery from a worker thread, tests application-owned dispositions and checks child-process pipes and an asynchronous file read with embedded zero bytes. [fallback_math.c](../tests/fallback_math.c) exercises the internal numerical routines directly, including subnormals, signed zeros, NaNs and large angles. The ABI test compares the binary transcript with the original library. The [binding check](../tests/binding.py) verifies the actual objects in a consumer's compiled `sdl3-sys` archive. The [renderer test](../tests/smoke.c) can also run on X11 or Wayland by selecting `SDL_VIDEO_DRIVER=x11` or `SDL_VIDEO_DRIVER=wayland` in a graphical session.
