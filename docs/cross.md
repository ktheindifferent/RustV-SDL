# Building SDL for the browser and Windows

Build on a Linux x86-64 host with CMake 3.20 or later, Ninja, and the regular
RustV 0.0.2 SDK. Keep `rustv1` and `rustv-import` together. A Lantern SDK
built from source works too. The portable SDK manages its own backend and
target packs. The cross-build needs a development driver and a target-enabled
Rust backend instead.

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
feature sets share a cache, supply exact paths. The test checks the binding
member bytes and runs the C ABI and renderer probes in Node. A browser
application still needs a real browser test for its canvas, input and audio.

### Running the SDL browser suites

The upstream controller tests need the virtual joystick and haptic devices.
Build a second configuration in its own directory, with Python 3 and Chromium
available on the host.

```sh
tools/cross.sh wasm build/web-devices --all-devices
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
Point a LanternEngine cross-build at this directory with
`LANTERN_SDL3_LIB_DIR`. Place the matching DLL next to the executable.
To check GPU transfers and presentation on a Vulkan-capable Windows system,
build [the GPU probe](../tests/gpu.c) alongside the DLL and run it there.

```sh
x86_64-w64-mingw32-gcc -I upstream/include tests/gpu.c \
  build/windows/libSDL3.dll.a -o build/windows/gpu.exe
```

Use `--runner /absolute/path/to/wine-wrapper` with the Windows checker for
a custom prefix or a virtual display. On either target, `--no-run` limits
the checks to the archive and any binding. The execution checks compare
728,024 math results bit for bit, including both signed zeros, infinities,
subnormal values and the selected NaN payload.

## Port coverage

Both builds use the [portable kernels](../port/src), [native ABI](../port/adapter/abi.rv),
[software adapters](../port/adapter/software.rv) and [fallback math](../port/adapter/math.rv).
Their archive members are `rustv_sdl.o`, `rustv_native.o`,
`rustv_software.o` and `rustv_math.o`. The 18 software adapters call the
same typed kernels as the Linux build. [API names](../port/adapter/api_names.rv)
match SDL's direct browser calls and the Windows dynamic dispatch table.
Pointer limits follow the target address space. On Win64 a pointer is 64 bits
and a C `long` is 32 bits.

In the single-threaded Emscripten build, [thread storage](../port/adapter/SDL_thread.rv)
owns expandable error buffers and runs registered destructors. The
[shared services](../port/adapter/web_services.rv) include property bags,
hints, storage, audio and the dummy video driver. The browser schedules
dummy playback and recording through Emscripten intervals. It cancels
each interval before releasing the device. The
[linking helper](../port/cmake/wasm_exports.py) preserves JavaScript entry
points when wasm-ld discards unused native functions.

These ports still use C and platform sources for the remaining SDL code,
including windowing, events, audio backends, GPU drivers and the browser
JavaScript interface. The [Linux driver groups](linux.md) have their own
ABI checks and selection rules. The tests compare against SDL 3.4.14 built
with the same configuration for the same target.

The [build helper](../tools/cross.sh) selects the engine's joystick-enabled
device set. `SDL3_SOURCE_DIR` can point to another clean SDL 3.4.14 source
tree. A reference and a port each need a separate build directory.
[Cross.cmake](../port/cmake/Cross.cmake) checks the Rust target library
and selects a local backend launcher for `build-lib` in the build directory.
This leaves the installed compiler and the caller's environment unchanged.
