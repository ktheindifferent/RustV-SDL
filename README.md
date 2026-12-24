# RustV-SDL

RustV-SDL is a downstream port of SDL3 for RustV and LanternEngine.
The [RustV standard library](https://github.com/ktheindifferent/RustV/tree/main/stdlib)
pins this repository at `stdlib/rustv-sdl`. Edit the [portable functions](port/src),
[native implementation](port/adapter) and [client declarations](bindings/native)
here. RustV uses the same source revision for the language interfaces and
the native SDL library. The [upstream snapshot](upstream) stays unmodified.

## Use SDL in a RustV game

| Goal | Start here |
| --- | --- |
| Use portable image and audio operations | Import `use std sdl;` in a core SDK. See the [standard library guide](https://github.com/ktheindifferent/RustV/blob/main/docs/sdl.md). |
| Call the native SDL3 API | Use the [Linux Lantern SDK](https://github.com/ktheindifferent/RustV/blob/main/docs/lantern.md) and `build --sdl-host`. |
| Use the engine for scenes and input | Start with [LanternEngine](https://github.com/ktheindifferent/LanternEngine). The SDK links its matching SDL library. |
| Work on the port | Start with the [direct build](docs/direct.md) or [compare against SDL](docs/baseline.md). |

With `RUSTV_SDK` set to a Linux Lantern SDK directory from the 0.1.0
development line, compile the [surface example](bindings/examples/surface.rv)
from the root of this checkout.

```sh
mkdir -p build
"$RUSTV_SDK/rustv1" --sdl
"$RUSTV_SDK/rustv1" build --sdl-host bindings/examples/surface.rv -o build/surface
build/surface
```

The SDK uses its pinned implementation. To edit the implementation and
build a client against those changes, use [the standalone client](docs/direct.md#compile-a-native-rustv-client).

## Build RustV-SDL

The 0.1.0 development line uses the compiler and importer from the same
RustV checkout. Run `make build/rustv1 build/rustv-import build/sdk.version`
in that checkout and set `RUSTV_COMPILER` to its absolute `build/rustv1`
path. Keep the matching `rustv-import` alongside it.

The [direct build](docs/direct.md) creates SDL 3.4.14 from RustV source alone.
It needs no upstream checkout, SDL development headers or Cargo dependencies.
Run these commands on a Linux x86-64, ARM64 or RV64GC host with the regular RustV 0.1.0-dev SDK,
CMake 3.20 or later, Ninja, an edition 2024 Rust backend and a system linker.

```sh
export RUSTV_COMPILER=/absolute/path/to/rustv1
cmake -S port/cmake -B build/direct -G Ninja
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

Use the native target on [ARM64](docs/linux-arm64.md) or [RV64GC](docs/linux-riscv64.md).
On Linux x86-64 you can also select `linux-arm64`, `linux-riscv64`,
`windows`, `android`, `android-x86_64` or `wasm` with a matching cross toolchain.
The [guide](docs/direct.md) also shows how to select the smaller engine
profile and link the static build directly into an existing Cargo application.

## Build with the upstream headers and tests

Use [RustV 0.1.0-dev](https://github.com/ktheindifferent/RustV/tree/main) with `rustv1` and
`rustv-import` from the same SDK. This build targets Linux x86-64 with CMake 3.20 or newer,
Ninja, a C toolchain, an edition 2024 `rustc` and SDL3's Linux build dependencies. The build
uses no Cargo project or external Rust crates.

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

Use `build/port/upstream/libSDL3.a` or `libSDL3.so` with the usual SDL3 headers. The [CMake
integration](port/cmake/RustVSDL.cmake) builds the RustV functions, extracts their
position-independent object, and inserts it into the SDL static and shared libraries. The
[native adapters](port/adapter) translate SDL's pointers, report parameter errors and write
results. With the [matching desktop configuration](docs/linux.md), both libraries use RustV for
every SDL subsystem. The full static build contains 36 RustV objects, and the smaller engine
build contains 29. The remaining C objects contain only compile-time ABI checks when the backend
supports C variadic functions or the x86-64 System V entry points. On other configurations CMake
selects the matching set of drivers and fallbacks. Check the configuration log before testing
the port.

For a native-only SDL implementation, configure with `-DRUSTV_SDL_VARIADIC=ON` and add
`--require-rustv` to the [native ABI test](tests/native_abi.py) or [Cargo binding
check](tests/binding.py). By default CMake probes the compiler's variadic support, then the
[System V implementation](port/adapter/sysv_args.rv) for stable backends. `SYSV` forces that
implementation. `OFF` selects C variadic entry points for compatibility testing. The strict
check rejects both leftover SDL implementations and code in the header-check objects. This check
covers SDL itself. The application still calls platform libraries such as glibc.

For Android arm64 and x86-64, Emscripten and MinGW-w64, use the [cross-build guide](docs/cross.md).
The Android and Win64 presets use six RustV objects for the entire SDL3
library and the single-threaded browser configurations use eight. Use
`--all-devices` to include the optional SDL device drivers. The build helper
verifies the archive members. The guide covers the Cargo binding, Android
JNI and shared library, Windows DLL and comparisons against upstream SDL.

## Link a local Cargo application

For a Linux x86-64 project that uses `sdl3-sys` with `build-from-source-static` and SDL 3.4.14,
run the [local Cargo helper](tools/cargo.sh) from the consuming project. For example, in a
LanternEngine checkout run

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

By default the helper selects the [CMake toolchain](port/cmake/Cargo.cmake) for this invocation.
Cargo keeps the application’s lockfile, features and ordinary source dependencies. The toolchain
disables XTest, uses static SDL and registers the port and compilers as build inputs. Set
`RUSTV_SDL_TARGET_DIR` to choose another dedicated Cargo cache. The Cargo helper accepts
`RUSTV_SDL_VARIADIC=ON` or `OFF` in the environment. The [binding check](tests/binding.py) reads
the actual static archives and Rust bindings. It rejects missing or duplicate members, linked
originals and mismatched RustV objects.

The [direct Cargo guide](docs/direct.md#use-the-library-in-cargo) also
covers Linux ARM64 and RISC-V, Win64 GNU and MSVC clients, Android ARM64
and x86-64, and Emscripten. Use `RUSTV_SDL_DIRECT=1` for those builds.

## What runs in RustV

The [implementation guide](docs/implementation.md) maps SDL operations to
their portable and native modules. It covers platform drivers, input,
storage, audio, rendering and compatibility differences.

- [Portable kernels](port/src) also supply RustV’s offline standard library.
- [Native adapters](port/adapter) implement the SDL3 ABI and device drivers.
- [Client declarations](bindings/native) and [examples](bindings/examples)
  are built independently of the implementation.
- [Build definitions](port/cmake) select the full or engine profile.
  [Tools](tools) integrate with the compiler and Cargo.

## Reproduce the baseline

The [upstream tree](upstream) is [SDL
3.4.14](https://github.com/libsdl-org/SDL/tree/147a8ee32dbf9ac02f3794964490687b6bbda1bc), the
release in the engine's locked source package. The source license and author credits are in
[LICENSE.txt](upstream/LICENSE.txt) and [CREDITS.md](upstream/CREDITS.md). Keep the [upstream
contributor policy](upstream/AGENTS.md) with the snapshot. The RustV implementation is
maintained separately and stays out of upstream contributions.

The expected value of `git rev-parse HEAD:upstream` is
`727f1804f6c7ca819501f20a402a6e4f821272e9`.
The [comparison guide](docs/baseline.md) lists the reference build,
subsystem probes and benchmark commands.

## Licenses

The RustV implementation in [port](port) is an altered downstream version under the [zlib
license](port/LICENSE.txt), with video decoding adapted from Adrien Descamps’s
[yuv2rgb](port/LICENSE.yuv2rgb.txt) under the BSD 3-Clause license. No private game sources or
assets are included.

Keep the [rotation notice](port/LICENSE.rotate.txt) and the
[client binding license](bindings/License.sdl3-sys.md) with their sources.
