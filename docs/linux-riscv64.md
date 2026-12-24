# RustV-SDL on Linux RISC-V

Use `linux-riscv64` for a little-endian RV64GC machine with glibc and
the LP64D calling convention. The library, SDL bindings and example come
from RustV sources. Build on Linux x86-64 with the RustV 0.1.0-dev development
SDK, an edition 2024 backend with `riscv64gc-unknown-linux-gnu` installed,
CMake 3.20 or newer, Ninja and the RISC-V GNU toolchain. If the cross linker
is a wrapper, put it on `PATH` or set `-Drv_link=/path/to/driver`.

## Build a library and application

```sh
export RUSTV_COMPILER=/absolute/path/to/rustv1
export RUSTV_NATIVE_RUSTC="$(rustup which rustc)"
cmake -S port/cmake -B build/rv64 -G Ninja \
  -DRUSTV_SDL_TARGET=linux-riscv64 -DRUSTV_SDL_BINDINGS=ON
cmake --build build/rv64 --parallel 4
cmake --install build/rv64 --prefix "$PWD/build/rv64-install"
python3 tools/client.py build/rv64 bindings/examples/surface.rv -O -o build/surface-rv64
```

The full profile produces a 36-object archive and the versioned
`libSDL3.so.0.4.14`. The `engine` profile produces 29 objects. Use a
separate build directory for each target. To run without a display,
point QEMU at a target userland with the RISC-V loader and glibc.

```sh
export QEMU_LD_PREFIX=/usr/riscv64-linux-gnu
qemu-riscv64 build/surface-rv64
python3 tests/client.py build/rv64 --runner qemu-riscv64
python3 tests/cargo.py build/rv64 --target riscv64gc-unknown-linux-gnu
```

Expect `SDL 3.4.14 • event 42 • RGBA 31 159 220 255`. The second command
links every public Linux declaration in the RustV bindings before running
the same example. The third checks that Cargo selects the exact archive.

## Use a Cargo client

For a project using `sdl3-sys 0.6.8+SDL-3.4.14`, select the RustV library
and bindings from the client directory. Other dependencies still need
their own target support.

```sh
export CARGO_TARGET_RISCV64GC_UNKNOWN_LINUX_GNU_LINKER=riscv64-linux-gnu-gcc
export CC_riscv64gc_unknown_linux_gnu=riscv64-linux-gnu-gcc
export CXX_riscv64gc_unknown_linux_gnu=riscv64-linux-gnu-g++
export RUSTV_SDL_DIRECT=1 RUSTV_SDL_BINDINGS=1
/absolute/path/to/RustV-SDL/tools/cargo.sh build --target riscv64gc-unknown-linux-gnu
```

See the [direct build guide](direct.md) for profiles and cache selection.

## Compare against SDL 3.4.14

Only the comparison needs the `upstream` checkout and target development
headers. Build the reference with the same libc and target linker. The
math comparison is bit exact. The reference here uses Clang with the
default contraction of products and sums in a single expression. Set
`CC_RV64` and `CXX_RV64` to matching cross drivers for your installation.

```sh
export PKG_CONFIG_LIBDIR=/usr/riscv64-linux-gnu/lib/pkgconfig
cmake -S upstream -B build/reference-rv64 -G Ninja \
  -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=riscv64 \
  -DCMAKE_C_COMPILER="${CC_RV64:-riscv64-linux-gnu-gcc}" \
  -DCMAKE_CXX_COMPILER="${CXX_RV64:-riscv64-linux-gnu-g++}" \
  -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=ON -DSDL_STATIC=ON \
  -DSDL_TEST_LIBRARY=ON -DSDL_TESTS=ON -DSDL_UNIX_CONSOLE_BUILD=ON \
  -DSDL_X11=OFF -DSDL_WAYLAND=OFF -DSDL_KMSDRM=OFF -DSDL_OPENGL=OFF \
  -DSDL_OPENGLES=OFF -DSDL_VULKAN=OFF -DSDL_LIBUDEV=OFF -DSDL_DBUS=OFF
cmake --build build/reference-rv64 --parallel 4 \
  --target SDL3-shared SDL3-static SDL3_test
python3 tests/linux_cross.py build/reference-rv64 build/rv64 \
  --cc "${CC_RV64:-riscv64-linux-gnu-gcc}" --runner qemu-riscv64 --automation
```

The [test](../tests/linux_cross.py) checks the ELF machine and floating-point
ABI of both libraries and compares their exported functions, CPU results,
PNG output, formatted strings, hashing, platform operations and startup.
It compares all 728,024 math results byte for byte. It also checks the names
of skipped SDL tests against the reference. A cross runner needs target
glibc character converters and a working interpreter for subprocesses.
The full library loads `libudev.so.1` for haptics, even with dummy
audio and video. Supply its dependencies too, such as `libcap.so.2` on
Debian. The reference build above disables libudev. Both libraries need
glibc's UTF-16 converter for the string tests.

For a minimal cross sysroot, set `USERLAND` to a matching RV64GC root.
The following example uses the Debian directory layout. Set `libraries`
to a directory with the target device libraries and their dependencies.
Keep any other copy of `libSDL3.so.0` out of that directory.

```sh
libraries="$USERLAND/usr/lib/riscv64-linux-gnu"
test -f "$libraries/gconv/UTF-16.so"
test -f "$libraries/libudev.so.1"
export QEMU_SET_ENV="GCONV_PATH=$libraries/gconv,LD_LIBRARY_PATH=$libraries"
python3 tests/linux_cross.py build/reference-rv64 build/rv64 --runtime-only
```

The [runtime probe](../tests/linux_runtime.c) checks conversion to UTF-16LE
and haptic startup and shutdown using both shared libraries. No physical
device is required. `--automation` also runs this probe first. Set library
paths for the emulated guest only, so the host Python process keeps using
its own modules.

Use `--runner ''` on native hardware.

## Results under emulation

With QEMU user mode and glibc, the full RustV build and the reference
library each passed 362 of the 376 SDL automation cases. Both skipped the
same 14 cases. All 1,271 versioned functions matched. This check uses
the dummy video and audio drivers.

To exercise a real window system, build the display probes against the
static library. Set `SDL_VIDEO_DRIVER` to `x11` or `wayland` in a session
with the corresponding display server. For Vulkan, use an ICD built for
the target CPU.

```sh
for probe in smoke gpu; do
    "${CC_RV64:-riscv64-linux-gnu-gcc}" -O2 -std=c11 -Iupstream/include \
      "tests/$probe.c" build/rv64/libSDL3.a -lm -ldl -pthread -o "build/$probe-rv64"
done
SDL_RENDER_DRIVER=software qemu-riscv64 build/smoke-rv64
SDL_GPU_DRIVER=vulkan qemu-riscv64 build/gpu-rv64
```

The software renderer passed on Xvfb and headless Weston. On each server,
Mesa's software Vulkan driver presented eight frames and the [GPU
probe](../tests/gpu.c) checked 19,573 RGBA pixels over 23 submissions.
The [palette example](../bindings/examples/palette.rv) responded to a
click, Space and Escape on X11. These tests use an emulated CPU and
software rendering. Physical RISC-V boards still need testing.

## Implementation notes

- [RV64 entry points](../port/adapter/rv64_args.rv) follow the
  [RISC-V calling convention](https://riscv-non-isa.github.io/riscv-elf-psabi-doc/).
  Named floats use floating-point registers. Unnamed doubles share the
  integer argument stream. The register spill area ends exactly where
  stack arguments begin. The formatting [probe](../tests/variadic.c)
  includes aligned `long double` pairs and native C `va_list` values.
- A [saved argument list](../port/adapter/linux_va.rv) on RV64 copies the
  cursor without reading the next argument. This matters for a format
  string with no values, repeated formatting and the two D-Bus cursors.
- [File status](../port/adapter/linux_stat.rv) uses the same layout as
  Linux ARM64. The mutex and thread attribute sizes match x86-64.
  [Math](../port/adapter/math_layout.rv) uses the [D extension](https://docs.riscv.org/reference/isa/_attachments/riscv-unprivileged.pdf#page=119)
  instruction `fmadd.d` at the fused steps in the reference implementation.
