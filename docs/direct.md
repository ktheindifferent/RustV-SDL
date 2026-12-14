# Build SDL directly from RustV

Start in the root of RustV-SDL. The standalone [CMake project](../port/cmake/CMakeLists.txt)
uses `port/src/*.rv`, `port/adapter/*.rv`, the CMake support files and the
license notices in `port/`. It works with those files alone. Use a Linux
x86-64 host with CMake 3.20 or later, Ninja, the regular RustV 0.0.2 SDK
and an edition 2024 Rust backend. Keep `rustv-import` beside `rustv1`.

```sh
export RUSTV_COMPILER=/absolute/path/to/rustv1
export RUSTV_NATIVE_RUSTC="$(rustup which rustc)"
cmake -S port/cmake -B build/linux -G Ninja \
  -DRUSTV_SDL_TARGET=linux -DRUSTV_SDL_PROFILE=full
cmake --build build/linux --parallel 4
cmake --install build/linux --prefix "$PWD/build/local"
ar t build/linux/libSDL3.a
```

RustV compiles the portable kernels with `build-lib` and lowers the native
modules with `project emit`. The selected Rust backend generates the machine
code. The build invokes a target archiver and, for shared libraries, a system
linker driver. No upstream SDL implementation, C translation unit, SDL header
or package registry is an input. Applications still use the target's OS,
graphics and audio libraries. Use matching SDL 3.4.14 bindings or headers
when building an application.

## Select a target

Choose a separate `-B` directory per target. Install the target's Rust standard
library for the selected backend. For cross builds use a development SDK
whose backend accepts a target triple. The portable RustV distribution
selects its own target packs.

| `RUSTV_SDL_TARGET` | Backend target | Other tools | Output beside `libSDL3.a` |
| --- | --- | --- | --- |
| `linux` | `x86_64-unknown-linux-gnu` | glibc, `ar` and `cc` | `libSDL3.so.0.4.14` and symlinks |
| [`linux-arm64`](linux-arm64.md) | `aarch64-unknown-linux-gnu` | ARM64 glibc, cross GCC and binutils | `libSDL3.so.0.4.14` and symlinks |
| `windows` | `x86_64-pc-windows-gnu` | MinGW-w64 GCC and binutils | `SDL3.dll`, `libSDL3.dll.a` and optional `SDL3.lib` |
| `android` | `aarch64-linux-android` | NDK r27, `ANDROID_NDK_HOME` | `libSDL3.so` for arm64-v8a, API 21 |
| `android-x86_64` | `x86_64-linux-android` | NDK r27, `ANDROID_NDK_HOME` | `libSDL3.so` for x86_64, API 21 |
| `wasm` | `wasm32-unknown-emscripten` | active Emscripten SDK and Python 3 | static library only |

For example, after setting `ANDROID_NDK_HOME`, build the smaller Android
library with

```sh
cmake -S port/cmake -B build/phone -G Ninja \
  -DRUSTV_SDL_TARGET=android -DRUSTV_SDL_PROFILE=engine
cmake --build build/phone --parallel 4
```

The `full` profile includes the target's optional devices. The `engine`
profile uses the smaller driver set used by the Lantern build. On Linux
the archives contain 36 and 29 objects respectively. Both profiles use
six objects on Windows and Android and eight for the single-threaded
Emscripten build. Reconfigure and rebuild to switch profiles. CMake
recreates the archive to prevent disabled devices from surviving the switch.

The direct profiles fix the SDL version, driver configuration and platform
ABI. Linux x86-64 can use the stable System V entry points or native
variadic functions. Linux ARM64 shares its AAPCS64 variadic entry points
with Android arm64. Linux and Android x86-64 share the System V register
save area and stack cursor. Both architectures build the full API in RustV. For custom SDL
options and compile-time header comparisons see the [Linux](linux.md)
and [cross-build](cross.md) guides.

## Win64 clients

Install MinGW-w64 with `x86_64-w64-mingw32-windres`. The DLL includes
the SDL version and a RustV-SDL description from the [version resource](../port/cmake/Version.rc.in).
Install `llvm-dlltool` before configuring to also build `SDL3.lib` for
64-bit MSVC clients. Both import libraries describe the same API in
`SDL3.dll`. The DLL itself uses the GNU Windows target.

```sh
cmake -S port/cmake -B build/win64 -G Ninja \
  -DRUSTV_SDL_TARGET=windows -DRUSTV_SDL_PROFILE=engine
cmake --build build/win64 --parallel 4
cmake --install build/win64 --prefix "$PWD/build/win64-prefix"
```

Give the application linker the installed `lib` directory. Ship the DLL
from `bin` beside the executable. Use `libSDL3.dll.a` for MinGW and
`SDL3.lib` for MSVC. LanternEngine accepts the build directory through
`LANTERN_SDL3_LIB_DIR`.

The [MSVC test](../tests/msvc.py) checks the DLL version resource and
all 1,271 import names, then links a [RustV client](../tests/msvc.rv)
against `SDL3.lib` using `lld-link`. It uses the backend's additional
`x86_64-pc-windows-msvc` target, `llvm-nm`, `llvm-readobj` and MinGW
`objdump`. The client has no CRT dependency. To exercise startup and a
variadic call with mixed argument types, pass a Wine runner that accepts
the executable path as its first argument.

```sh
python3 tests/msvc.py build/win64 --runner /absolute/path/to/wine-wrapper
```

Omit `--runner` to check the imports and link without execution.

## Use the library in Cargo

From a client directory, the [Cargo helper](../tools/cargo.sh) can build the
library, generate the configuration and pass it to Cargo in one step.

```sh
export RUSTV_COMPILER=/absolute/path/to/rustv1
export RUSTV_SDL_DIRECT=1
/absolute/path/to/RustV-SDL/tools/cargo.sh test --locked --lib
```

The helper defaults to the Linux x86-64 host and the `engine` profile.
Select a target using Cargo's `--target` or `CARGO_BUILD_TARGET`, one per
invocation. Set `RUSTV_SDL_PROFILE=full` for the full driver set. Select
a cache with `RUSTV_SDL_TARGET_DIR`. Set `RUSTV_SDL_DIRECT_DIR` to reuse an
existing matching direct build directory. With `RUSTV_SDL_DIRECT=0` or
the variable unset, the helper uses the upstream CMake integration.
Use `RUSTV_SDL_VARIADIC=SYSV` if you need to select the stable System V
entry points on Linux x86-64. With `--target aarch64-unknown-linux-gnu` the
helper selects [Linux ARM64](linux-arm64.md) and its AAPCS64 entry points.

Select exactly one assertion level in the binding's Cargo features, such
as `assert-level-release`. A direct Cargo override skips the binding's build
script, which otherwise chooses an assertion level automatically.

For Win64, use the GNU or MSVC Rust target for the application. The DLL
uses MinGW-w64 in both cases. Install `llvm-dlltool` for MSVC and provide
the matching application linker and SDK. The helper sets
`LANTERN_SDL3_LIB_DIR` for engines that link the library themselves. It
prints the runtime DLL path on standard error. Keep that DLL beside
your executable when running it.

```sh
export RUSTV_SDL_DIRECT=1
export CARGO_TARGET_X86_64_PC_WINDOWS_GNU_LINKER=x86_64-w64-mingw32-gcc
export RUSTV_SDL_DIRECT_DIR="$PWD/target/sdl-win64"
/absolute/path/to/RustV-SDL/tools/cargo.sh build --release --target x86_64-pc-windows-gnu
cp "$RUSTV_SDL_DIRECT_DIR/SDL3.dll" target/rustv-sdl/x86_64-pc-windows-gnu/release/
```

On Android, choose `--target aarch64-linux-android` or
`--target x86_64-linux-android` with `tools/cargo.sh rustc --lib --crate-type
cdylib`. Each target links a dynamic SDL. Package the build directory's
`libSDL3.so` and the binding's matching Java template with the application.
Use the [Android instructions](cross.md) for the NDK and Cargo environment.

All direct builds generate `rustv-sdl.toml` beside the
library. Use it with the SDL 3.4.14 `sdl3-sys` binding. Linux and Emscripten
link `libSDL3.a`. Android links `libSDL3.so`. Windows links `SDL3.dll`
through a target-specific import library. Cargo's
[links override](https://doc.rust-lang.org/cargo/reference/build-scripts.html#overriding-build-scripts)
selects the library for the given target. The file contains its absolute
directory and content digest. Rebuild after moving the library or changing
the RustV source. The digest updates Cargo's fingerprint even if the path
stays the same. Win64 includes separate digests for the DLL and each
selected import library. From the RustV-SDL checkout, verify the binding
with Python 3.11 or later and a backend with the selected Rust target.

```sh
python3 tests/cargo.py build/win64 --target x86_64-pc-windows-gnu
python3 tests/cargo.py build/win64 --target x86_64-pc-windows-msvc
```

Omit `--target` to test every binding in a build directory. The probe
builds an offline Cargo package whose build script would fail if invoked.
The compiler checks that each fingerprint is available. With `--check-only`
the probe verifies the paths, linkage and digests without invoking Cargo.

From the RustV-SDL root, run the following with a local LanternEngine checkout.

```sh
port=$PWD
cd /absolute/path/to/LanternEngine
export CARGO_TARGET_DIR="$PWD/target/direct-linux"
cargo --config "$port/build/linux/rustv-sdl.toml" test --locked --lib
python3 "$port/tests/binding.py" --direct "$port/build/linux/libSDL3.a" \
    "$CARGO_TARGET_DIR/debug"
```

Use a separate Cargo target directory for each profile. The check compares
the exact archive members and their SHA-256 digests against every matching
binding. In a shared cache, pass the individual `libsdl3_sys-*.rlib` selected
by Cargo's `compiler-artifact` message in place of the directory.

## Check against the original SDL

The comparison tools use the source snapshot, SDL test harness and a C
compiler to build clients. Keep these test inputs separate from the RustV
library. Use the full profile and follow the [reference configuration](linux.md).
For Linux, pass the original build directory and the direct build directory
to `python3 tests/native_abi.py --direct`.

To check the x86-64 CPU detection code under different virtual CPUs, use
QEMU user mode. This optional comparison was tested with QEMU 10. It
runs the same static SDL client against both libraries for ten CPU
configurations, including a Haswell guest with XSAVE disabled. The latter
must report no AVX, AVX2 or AVX-512F support.

```sh
python3 tests/native_abi.py --direct build/reference build/direct \
  --cpu-runner qemu-x86_64
```

For a cross target, use `tools/cross.sh` to build the unmodified library
and its test support. For example, for Android with `qemu-aarch64` on PATH

```sh
tools/cross.sh android build/reference-phone --reference --all-devices
cmake -S port/cmake -B build/phone -DRUSTV_SDL_PROFILE=full
cmake --build build/phone --parallel 4
python3 tests/cross.py android build/reference-phone/libSDL3.a \
    build/phone/libSDL3.a --runner qemu-aarch64
python3 tests/android.py build/phone --test-build build/reference-phone
```

The same `--test-build` option works with `tests/windows.py` and
`tests/browser.py`. It supplies `libSDL3_test.a` and any generated headers.
The tests link the RustV SDL library from their first argument. See the
[cross-build guide](cross.md) for runner setup and device limitations.
