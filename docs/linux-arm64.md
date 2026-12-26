# Linux ARM64

Cross-compile SDL 3.4.14 for little-endian Linux on ARM64 with glibc. Use
a Linux x86-64 host, the RustV 0.1.0-dev development SDK, a matching backend
with `aarch64-unknown-linux-gnu` installed, CMake, Ninja and the ARM64 GNU
toolchain with its target libc. No target headers or C sources from SDL are
needed for the library.

```sh
export RUSTV_COMPILER=/absolute/path/to/rustv1
export RUSTV_NATIVE_RUSTC="$(command -v rustc)"
cmake -S port/cmake -B build/arm64 -G Ninja \
  -DRUSTV_SDL_TARGET=linux-arm64 -DRUSTV_SDL_PROFILE=full
cmake --build build/arm64 --parallel 4
cmake --install build/arm64 --prefix "$PWD/build/arm64-install"
```

The full build provides 36 RustV objects, `libSDL3.a` and a versioned
`libSDL3.so.0`. CMake finds `aarch64-linux-gnu-ar` or `llvm-ar` and
`aarch64-linux-gnu-gcc`. To use a different linker driver, set
`-Drv_link=/path/to/driver` to a compiler wrapper with the ARM64 target,
linker and sysroot configured. See [direct builds](direct.md) for profiles,
installation and common options.

## Build a client

A Cargo project with the SDL 3.4.14 bindings can use the [helper](../tools/cargo.sh).
From the client checkout, provide cross compilers for any other dependencies.

```sh
export CARGO_TARGET_AARCH64_UNKNOWN_LINUX_GNU_LINKER=aarch64-linux-gnu-gcc
export CC_aarch64_unknown_linux_gnu=aarch64-linux-gnu-gcc
export CXX_aarch64_unknown_linux_gnu=aarch64-linux-gnu-g++
export RUSTV_SDL_DIRECT=1
/absolute/path/to/RustV-SDL/tools/cargo.sh build --target aarch64-unknown-linux-gnu
```

The helper defaults to the 29-object engine profile. Set
`RUSTV_SDL_PROFILE=full` to enable additional devices. A separate output
directory per target keeps incompatible archives apart.

## Verify the ABI

The [ARM64 probes](../tests/linux_arm64.py) compare to an unmodified
ARM64 build of the SDL sources in `upstream/`. The reference directory
must contain the static and shared libraries and, for `--automation`,
`libSDL3_test.a`. Use a cross CMake configuration with the same toolchain
and target libc as the port. For a headless reference build run

```sh
export PKG_CONFIG_LIBDIR=/usr/aarch64-linux-gnu/lib/pkgconfig
cmake -S upstream -B build/reference-arm64 -G Ninja \
  -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64 \
  -DCMAKE_C_COMPILER=aarch64-linux-gnu-gcc \
  -DCMAKE_CXX_COMPILER=aarch64-linux-gnu-g++ -DCMAKE_BUILD_TYPE=Release \
  -DSDL_SHARED=ON -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=ON -DSDL_TESTS=ON \
  -DSDL_UNIX_CONSOLE_BUILD=ON -DSDL_X11=OFF -DSDL_WAYLAND=OFF \
  -DSDL_KMSDRM=OFF -DSDL_OPENGL=OFF -DSDL_OPENGLES=OFF -DSDL_VULKAN=OFF \
  -DSDL_LIBUDEV=OFF -DSDL_DBUS=OFF
cmake --build build/reference-arm64 --parallel 4 \
  --target SDL3-shared SDL3-static SDL3_test
export QEMU_LD_PREFIX=/usr/aarch64-linux-gnu
python3 tests/linux_arm64.py build/reference-arm64 build/arm64 --automation
```

Set `QEMU_LD_PREFIX` to a complete ARM64 userland with the loader, glibc,
character converters and driver libraries. It must remain available to
the subprocess launched by the process test. Use `--cc` to pass a
different driver, `--runner` to select a QEMU wrapper, or `--runner ''`
for native execution. A wrapper must propagate SDL's CPU masks, expose
the adjacent `libSDL3.so.0` to the automation client, and set
`RUSTV_SDL_TEST_EMULATOR` to a runnable interpreter inside its environment.

The full library loads `libudev.so.1` for haptics, even with dummy
audio and video. Supply its dependencies too, such as `libcap.so.2` on
Debian. The reference build above disables libudev. Both libraries need
glibc's UTF-16 converter for the string tests.

For a minimal cross sysroot, set `USERLAND` to a matching ARM64 root.
The following example uses the Debian directory layout. Set `libraries`
to a directory with the target device libraries and their dependencies.
Keep any other copy of `libSDL3.so.0` out of that directory.

```sh
libraries="$USERLAND/usr/lib/aarch64-linux-gnu"
test -f "$libraries/gconv/UTF-16.so"
test -f "$libraries/libudev.so.1"
export QEMU_SET_ENV="GCONV_PATH=$libraries/gconv,LD_LIBRARY_PATH=$libraries"
python3 tests/linux_arm64.py build/reference-arm64 build/arm64 --runtime-only
```

The [runtime probe](../tests/linux_runtime.c) checks conversion to UTF-16LE
and haptic startup and shutdown using both shared libraries. No physical
device is required. `--automation` also runs this probe first. Set library
paths for the emulated guest only, so the host Python process keeps using
its own modules.

The probes compare the 1,271 versioned functions, CPU masks, PNG output,
variadic calls, floating-point results, hash operations, filesystem,
processes and startup. The full test builds one automation executable
and exercises it against each shared library. With dummy audio and video
under QEMU, both reported 362 passes and the same 14 skips out of 376 tests.

## Reproducible battery input

When the host is discharging, Linux may report the charge and omit an
estimate of remaining time. [SDL_GetPowerInfo](../upstream/include/SDL3/SDL_power.h)
allows −1 for an unknown duration. The upstream automation test expects
a nonnegative duration on battery. If both libraries fail only this
assertion, compare their normal readings first. Run the unchanged suite
again with identical battery input for both libraries.

The following example uses Bubblewrap on a host with user namespaces
and `/sys/class/power_supply`. Keep the checkout and target sysroot outside
`/tmp`, in paths without single quotes. The subprocesses see read-only battery data for 84%
charge and 900 seconds left. Their home and temporary files stay under
`build/`. No host power setting changes.

```sh
(
  set -eu
  work=$(mktemp -d "$PWD/build/battery.XXXXXXXX")
  mkdir -p "$work/class/BAT0" "$work/tmp" "$work/home"
  printf 'Battery\n' >"$work/class/BAT0/type"
  printf 'Discharging\n' >"$work/class/BAT0/status"
  printf '84\n' >"$work/class/BAT0/capacity"
  printf '900\n' >"$work/class/BAT0/time_to_empty_now"
  export TMPDIR="$work/tmp"
  export RUSTV_SDL_TEST_EMULATOR=$(command -v qemu-aarch64)
  python3 tests/linux_arm64.py build/reference-arm64 build/arm64 --automation \
    --runner "bwrap --die-with-parent --ro-bind / / --dev /dev --proc /proc --tmpfs /tmp \
    --bind '$work/tmp' '$work/tmp' --bind '$work/home' '$work/home' \
    --ro-bind '$work/class' /sys/class/power_supply --setenv HOME '$work/home' \
    qemu-aarch64"
)
```

Record when using this fixture. Keep the independent
[Linux power tests](../tests/linux_power.py) for missing and partial readings.

## Audio under QEMU

Use the same compiler and sysroot as the reference build. The audio
probe links to each static archive, so rebuild the static target after a
source change. The runner starts each probe with and without NEON.

```sh
cmake --build build/arm64 --target SDL3-static check-linux-library
CC=aarch64-linux-gnu-gcc python3 tests/audio.py build/reference-arm64 build/arm64 \
  --runner qemu-aarch64 --cases 20000
```

With the Linux GCC 14 release reference, the six groups matched for 20,000
inputs per mode under QEMU. These runs compare every output byte, the
sample counts and the cursor. They do not measure real-device latency.
The stream comparison prearranges input only when an unconverted buffer
can skip a channel map. In a downmix the reference always processes the
input, and changing which buffers alias can change ARM64 rounding.

The fallback math check compares 827,300 results in 33,092 groups. Keep
the reference compiler and optimization flags with the results. Different
contraction choices can change the last bit of a sample or a NaN payload.

## Target details

[AAPCS64](../port/adapter/aapcs64.rv) supplies the variadic register frame
and argument cursor on Linux ARM64 and Android. Linux uses its own glibc
[pthread](../port/adapter/SDL_sysmutex.rv) and [file layouts](../port/adapter/linux_stat.rv), native syscall
numbers, unsigned C `char` and ARM SIMD feature detection. The architecture
also affects floating-point contraction and the choice of NaN payload.
Keep the bitwise math comparison enabled when changing the backend.
