# Build SDL directly from RustV

- [SDK packaging](#use-the-library-in-a-rustv-sdk), [targets](#select-a-target) and [Win64](#win64-clients)
- [Native clients](#compile-a-native-rustv-client), [assets](#save-files-and-read-game-assets) and [services](#start-and-stop-sdl-services)
- [Streams](#read-and-write-a-stream), [settings](#watch-a-setting) and [text](#search-and-copy-text)
- [Events](#check-the-clipboard-and-drop-events), [controllers](#compare-hid-controller-input) and [audio](#stream-a-second-of-stereo-audio)
- [Rendering](#draw-a-resizable-texture-panel), [OpenGL](#verify-fullscreen-and-opengl) and [Vulkan](#check-the-vulkan-driver-from-rustv)
- [Browser](#run-the-same-app-in-a-browser), [Android](#build-a-local-android-app) and [Cargo](#use-the-library-in-cargo)
- [Comparison with SDL](#check-against-the-original-sdl) and [implementation notes](implementation.md)

Start in the root of RustV-SDL. The standalone [CMake project](../port/cmake/CMakeLists.txt)
uses `port/src/*.rv`, `port/adapter/*.rv`, the CMake support files and the
license notices in `port/`. It works with those files alone. Use a Linux
x86-64, ARM64 or RV64GC host with CMake 3.20 or later, Ninja, the regular RustV 0.1.0-dev SDK
and an edition 2024 Rust backend. Keep `rustv-import` beside `rustv1`.

CMake defaults to the native Linux target, including `linux-arm64` and
`linux-riscv64`. Use the x86-64 host for cross builds. The following
example selects all devices on the current host.

```sh
export RUSTV_COMPILER=/absolute/path/to/rustv1
export RUSTV_NATIVE_RUSTC="$(rustup which rustc)"
cmake -S port/cmake -B build/linux -G Ninja \
  -DRUSTV_SDL_PROFILE=full
cmake --build build/linux --parallel 4
cmake --build build/linux --target check-linux-library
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

From the source tree, `check-linux-library` uses [a RustV program](../tests/linux_library.rv)
to inspect the shared library with `std elf`. It checks for separate executable
and writable load segments, a non-executable stack declaration, a GNU RELRO
segment and read-only optional-driver notes. The same target works on cross
builds without running the target code. If your build compiler only lowers
libraries, configure `-DRUSTV_SDL_TEST_COMPILER=/path/to/host/rustv1` with
a full development SDK. These checks cover the linked file. They cannot
confirm runtime permissions or the behavior of a particular loader.

CMake stages the selected RustV files before lowering them. After a source
change, reconfigure and build in the same directory. Ninja uses the staged
files read by each driver to avoid recompiling unrelated drivers. Run
`python3 tests/incremental.py` on the Linux host to check a backdated edit
to one driver and a second build with no changes. The check needs `nm` and
uses the same `RUSTV_COMPILER` and backend as the build above.

## Use the library in a RustV SDK

Set `RUSTV_SDL_BINDINGS=ON` at CMake configure time to lower the client
declarations. The `SDL3-cargo` target produces `rustv-sdl.toml` with the
target link settings and library digest. Pass it to Cargo together with
`rustv-bindings.toml` to use the matching declarations. For a static
target, `rustv-sdl.objects` lists the expected members of `libSDL3.a`,
one per line in link order. The RustV SDK uses this list to detect
missing, duplicate or stale drivers before packaging a binding.

## Select a target

Choose a separate `-B` directory per target. Install the target's Rust standard
library for the selected backend. For cross builds use a development SDK
whose backend accepts a target triple. The portable RustV distribution
selects its own target packs.

| `RUSTV_SDL_TARGET` | Backend target | Other tools | Output beside `libSDL3.a` |
| --- | --- | --- | --- |
| `linux` | `x86_64-unknown-linux-gnu` | glibc, `ar` and `cc` | `libSDL3.so.0.4.14` and symlinks |
| [`linux-arm64`](linux-arm64.md) | `aarch64-unknown-linux-gnu` | ARM64 glibc, native `ar` and `cc` or cross GCC and binutils | `libSDL3.so.0.4.14` and symlinks |
| [`linux-riscv64`](linux-riscv64.md) | `riscv64gc-unknown-linux-gnu` | LP64D glibc, native `ar` and `cc` or cross GCC and binutils | `libSDL3.so.0.4.14` and symlinks |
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
save area and stack cursor. Linux RV64GC saves unnamed integer registers
immediately below the incoming stack pointer. For custom SDL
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

Omit `--runner` to check the imports and link without execution. With
`RUSTV_SDL_BINDINGS=ON`, add `--bindings` to compile the RustV declarations
for MSVC and use them in the same freestanding client.

## Compile a native RustV client

The client uses the compiler and backend recorded in `CMakeCache.txt`.
To change tools on an existing build, reconfigure it with
`-DRUSTV_COMPILER=/path/to/rustv1` and `-DRUSTV_NATIVE_RUSTC=/path/to/rustc`.
Choose output paths outside the generated `rustv/` and `CMakeFiles/` trees.
A `.js` output also writes a `.wasm` file. An HTML app writes
`.rustv.js` and `.rustv.wasm` next to its page.

With the [bindings](../bindings/native/lib.rv) enabled, the build also
produces `libsdl3_sys.rlib` for the selected backend and target. Rebuild it
if you change compiler versions. The [event and surface example](../bindings/examples/surface.rv)
runs without a graphics session. From the root of this repository on Linux x86-64,
use the same compiler pair for the library and the application.

```sh
export RUSTV_COMPILER=/absolute/path/to/rustv1
export RUSTV_NATIVE_RUSTC="$(rustup which rustc)"
cmake -S port/cmake -B build/client -G Ninja -DRUSTV_SDL_BINDINGS=ON
python3 tools/client.py build/client bindings/examples/surface.rv -o build/client/surface
build/client/surface
python3 tests/client.py build/client
python3 tools/client.py build/client tests/png_stream.rv -O -o build/client/png_stream
build/client/png_stream
```

The [client helper](../tools/client.py) refreshes the `SDL3-rustv` target,
lowers the application in a temporary directory and links the target's
`libsdl3_sys.rlib`. The source may also be a directory containing a native
`main.rv` and sibling modules. Pass `-O` for optimization or `--linker` to
override the platform linker. For Emscripten, use a `.js` output for the loader
and WebAssembly binary or `.html` for a complete browser page.

The surface example prints SDL 3.4.14, event 42 and the RGBA values 31, 159, 220, 255.
The [client test](../tests/client.py) additionally takes the address of
every SDL entry point available to the target. It links the example
for cross builds and runs it on Linux x86-64. For Linux cross builds use
`--runner qemu-aarch64` or `--runner qemu-riscv64` with the matching
`QEMU_LD_PREFIX`. Use `--output PATH` to keep the executable.

The [PNG client](../tests/png_stream.rv) writes into a bounded memory
stream and reads back the dimensions and first and last pixels. It also
checks four short buffers, callback write and close errors, padded rows
and images 65,537 pixels wide or tall. It runs without a display.

Use `SDL_IOFromConstMem(bytes.as_ptr().cast(), bytes.len())` with
`SDL_LoadPNG_IO(stream, true)` for an embedded PNG. Keep the slice alive
until loading finishes. Check the returned surface and release it with
`SDL_DestroySurface`. When saving, check `SDL_SavePNG_IO` even if a stream
accepted some bytes. With `closeio = true` the writer closes the destination
on success and failure. A failed close also makes the save fail.

Linux and Emscripten include the SDL objects in the rlib. For Android and
Win64 GNU, the helper supplies the import directory. Distribute the
matching runtime library with the client. MSVC clients can use the Cargo option below
to compile the declarations for MSVC while consuming the same Windows DLL.

These 116 native modules are a RustV adaptation of
[sdl3-sys 0.6.8](https://crates.io/crates/sdl3-sys/0.6.8+SDL-3.4.14).
Keep its [notice](../bindings/License.sdl3-sys.md) and the [SDL notice](../port/LICENSE.txt)
with the sources. The optional [reproduction check](../tools/bindings.py)
takes a local crate archive, checks its SHA-256 and compares every module
after lowering. It needs no network access. The normal build reads only the
checked-in RustV modules.

```sh
python3 tools/bindings.py /path/to/sdl3-sys-0.6.8+SDL-3.4.14.crate
```

## Save files and read game assets

Open a directory you control with `SDL_OpenFileStorage` for a writable
file tree. To read a packaged asset directory, pass it as the override
to `SDL_OpenTitleStorage`. To use the current player's save directory,
call `SDL_OpenUserStorage` with an organization and an application name.
Keep the same handle until the operation finishes. Some providers need
time to initialize, so check `SDL_StorageReady` during updates. Close each
handle with `SDL_CloseStorage`, including when a later operation fails.

Inside a container, use names such as `slots/first.sav`. Join components
with forward slashes on every platform. Create directories before writing.
`SDL_ReadStorageFile` and `SDL_WriteStorageFile` transfer the requested
number of bytes. Check `SDL_GetStorageFileSize` and apply the application's
size limit before allocating a read buffer. Free the array returned by
`SDL_GlobStorageDirectory` with one call to `SDL_free`.

The [RustV storage client](../tests/storage.rv) writes a binary save,
copies and renames it, enumerates its folder, checks a case-insensitive
glob, then reopens the tree as read-only title storage. It also checks
custom callbacks, including a delayed ready signal. Run the [Linux
check](../tests/storage.py) from the repository root. It creates a fresh
temporary directory and checks that the client removed its test files.
Both profiles support this test.

```sh
cmake -S port/cmake -B build/saves -G Ninja \
  -DRUSTV_SDL_TARGET=linux -DRUSTV_SDL_BINDINGS=ON
python3 tests/storage.py build/saves --compiler "$RUSTV_COMPILER"
```

The [portable module](../port/src/storage.rv) treats a native directory
and a name inside the storage tree differently. A Windows drive prefix
can make the native directory absolute. Android can start at the app's
asset root. Within the tree, a backslash or a complete `.` or `..` component
fails before the provider callback runs. A dot in `.save` is valid.

To select a provider, use `SDL_STORAGE_TITLE_DRIVER` or
`SDL_STORAGE_USER_DRIVER` before opening a handle. The client tries the
comma-separated names in order. The generic driver is available on every
target. Desktop builds can also try Steam user storage if the runtime is
installed. The test uses temporary local files and requires no account.

In a browser this probe uses Emscripten's in-memory filesystem. Closing
and reopening a file tests a read within the same session. For saves that
survive a reload, use a persistent store in your application. With the
[browser build](#run-the-same-app-in-a-browser) and Playwright ready,
run the same RustV client in both browsers.

```sh
python3 tools/client.py build/browser tests/storage.rv -O -o build/browser/storage.html
node tests/web_client.mjs build/browser/storage.html --storage
SDL_BROWSER=firefox node tests/web_client.mjs build/browser/storage.html --storage
```

### Find save files with wildcards

Use `SDL_GlobDirectory` for a native path or `SDL_GlobStorageDirectory`
for an open storage handle. Pass `*.slot` to search a single directory.
Use a pattern such as `Chapter/Maps/*.bin` to include subdirectories.
Each `*` stays within its path component. The names you receive keep
their original spelling and are relative to the search root.

With `SDL_GLOB_CASEINSENSITIVE`, matching can change the number of bytes
in a name. For example, the first letter of `İstanbul` folds to two
characters. The [filesystem adapter](../port/adapter/SDL_filesystem.rv)
finds the relative name before [folding it](../port/src/filesystem.rv).
This fixes missing results in SDL 3.4.14 when a directory's folded
prefix has a different byte length.

The [directory client](../tests/filesystem.rv) tests both APIs with four
root names, trailing separators, nested paths and UTF-8 filenames.
`tests/storage.py` includes both clients on Linux. To run the extra checks
in a browser, use the same build as above.

```sh
python3 tools/client.py build/browser tests/filesystem.rv -O -o build/browser/filesystem.html
node tests/web_client.mjs build/browser/filesystem.html --filesystem
SDL_BROWSER=firefox node tests/web_client.mjs build/browser/filesystem.html --filesystem
```

## Start and stop SDL services

Call `SDL_Init` on the main thread. Android's `SDLActivity` registers
the Java thread during JNI setup. Once the native entry point starts
events, `SDL_IsMainThread` follows its event thread. While video is
active it follows the video thread. Use `SDL_InitSubSystem` to add a
service later. Both calls acquire references. For example, the first
video and audio users each keep events running. Releasing audio leaves
the event queue available to video. A gamepad keeps the joystick layer
active, which in turn uses events. `SDL_WasInit(SDL_InitFlags(0))`
reports all active services.

```rustv
use rust native;
use sdl3_sys::everything::*;

fn main() {
    unsafe {
        assert!(SDL_Init(SDL_INIT_EVENTS));
        assert!(SDL_InitSubSystem(SDL_INIT_EVENTS));
        SDL_QuitSubSystem(SDL_INIT_EVENTS);
        assert_eq!(SDL_WasInit(SDL_INIT_EVENTS).0, SDL_INIT_EVENTS.0);
        SDL_Quit();
    }
}
```

Pair each successful startup with `SDL_QuitSubSystem` for the same
flags, or call `SDL_Quit` to shut everything down. Call `SDL_Quit` at
exit even if an earlier request failed. Read `SDL_GetError` before
another SDL call changes it. The [startup code](../port/adapter/SDL_init.rv)
uses [the same dependency order](../port/src/lifecycle.rv) in every
build. When a driver fails, SDL unwinds just the current request and
keeps its error message. Counts are 32 bits so a long-lived process
can hold more than 255 references.

The [lifecycle client](../tests/lifecycle.rv) exercises bad driver names,
metadata hints, repeated startup, reference counts and restart. Pass
`--engine` on Linux with the engine profile to also check that attempts
to enable cameras, haptics and sensors fail without disturbing events.

```sh
python3 tools/client.py build/client tests/lifecycle.rv -O -o build/client/lifecycle
build/client/lifecycle
python3 tools/client.py build/browser tests/lifecycle.rv -O -o build/browser/lifecycle.html
node tests/web_client.mjs build/browser/lifecycle.html --lifecycle
SDL_BROWSER=firefox node tests/web_client.mjs build/browser/lifecycle.html --lifecycle
```

With a full Linux build and a reference SDL static archive, compare
3,072 startup cases plus forced shutdown. The [test](../tests/subsystems.rv)
substitutes seven driver entry points at link time and records each call
and its active mask. Haptics shares the boot object and runs outside
this comparison. The optional Valgrind pass checks the port.

```sh
python3 tests/subsystems.py build/reference build/client --valgrind
```

## Manage thread-local storage

The [thread sample](../tests/threads.rv) uses one zero-initialized `SDL_TLSID`
on several workers. Each worker gets its own value. Pass the address of a
stable ID to `SDL_SetTLS` and `SDL_GetTLS`. Pass a cleanup function if the
worker owns the value. Replacing a value leaves its previous cleanup to
the caller. A worker started with `SDL_CreateThread` runs cleanup at exit.
Call `SDL_CleanupTLS` before returning from a worker created outside SDL.

A cleanup callback can register another value. RustV-SDL removes the
current callback before invoking it and follows the thread's current
storage if it grows. Recursive cleanup returns to the outer pass. Up to
four passes process newly registered callbacks. Avoid repeatedly
registering the same resource during shutdown.

On native systems, finish a joinable worker with `SDL_WaitThread` or
transfer ownership with `SDL_DetachThread`. Once detached, leave the
thread pointer alone. The worker and caller coordinate the last
reference until the system handle has been released.

```sh
python3 tools/client.py build/saves tests/threads.rv -O -o build/saves/threads
build/saves/threads
python3 tests/threads.py build/saves --valgrind
```

The Linux runner also simulates an unavailable pthread key, a failed
storage update and a failed cleanup. It forces a worker to finish during
detach. The browser runs the callback and storage cases on its single
thread.

```sh
python3 tools/client.py build/browser tests/threads.rv -o build/browser/threads.html
node tests/web_client.mjs build/browser/threads.html --threads
```

## Schedule a callback

Use `SDL_AddTimer` for millisecond intervals or `SDL_AddTimerNS` for
nanoseconds. The callback receives its own ID and current interval.
Return the next interval to reschedule, or zero to stop. A short timer
can already have fired when the registration returns. Take its ID from
the callback arguments. Keep shared state alive until any running
callback has finished, even after `SDL_RemoveTimer` succeeds.

The [native example](../tests/timers.rv) checks self-removal, cancellation
from another thread, interval changes, shutdown and restart. With the
Linux build above, the second command also pauses the registration call
until the first callback and its child have run. A second hook waits for
shutdown to join a running callback, then checks that registering a child
fails without a deadlock.

```sh
python3 tools/client.py build/saves tests/timers.rv -O -o build/saves/timers
python3 tests/timers.py build/saves --valgrind
```

Use `build/saves/timers` on its own to skip the Linux linker hook.
The [browser example](../tests/web_timers.rv) uses the same timer API
from the Emscripten event loop.

## Read and write a stream

A fixed buffer belongs to the caller. Keep it alive while its stream
is open. Use `SDL_IOFromConstMem` for an immutable slice. A read can
return the last few bytes and set `SDL_IO_STATUS_EOF` in the same call.
Check the result even when reading a single value with `SDL_ReadU32BE`.

For variable length data, open a stream with `SDL_IOFromDynamicMem`.
Write with `SDL_WriteIO` or a typed writer such as `SDL_WriteS16LE`.
The backing allocation can move as the stream grows. To keep the bytes
after closing, finish writing first, get the size with `SDL_GetIOSize`
and read `SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER` from the stream's
properties. Clear that property, check that the clear succeeded, then
close the stream and release the bytes with `SDL_free` when done.
Leaving the property alone lets `SDL_CloseIO` free the allocation.

The [RustV client](../tests/stream.rv) exercises all 28 signed and
unsigned read and write functions. It also appends a stream to itself,
installs a release callback and uses a nonblocking stream that transfers
only three or four bytes per call. See the [portable transfer loop](../port/src/io_file.rv)
for cumulative offsets and retries.

```sh
python3 tools/client.py build/saves tests/stream.rv -O -o build/saves/stream
build/saves/stream
python3 tools/client.py build/browser tests/stream.rv -O -o build/browser/stream.html
node tests/web_client.mjs build/browser/stream.html --stream
SDL_BROWSER=firefox node tests/web_client.mjs build/browser/stream.html --stream
```

## Load files asynchronously

Use `SDL_LoadFileAsync` for a whole file. Supply a queue and a tag in
`userdata` to identify each request. Check the return value before
counting a request as pending. During each frame, call
`SDL_GetAsyncIOResult` until it returns false. A worker thread can also
use `SDL_WaitAsyncIOResult` with a timeout. A false result can mean a
timeout or a wakeup, so track unfinished reads separately.

A completed load gives you a buffer and `bytes_transferred`. Read only
those bytes. The extra zero at the end is outside the file. Each
retrieved one-shot buffer belongs to the caller, including a buffer
returned with a failed read. Release it with `SDL_free`. Destroying a
queue releases uncollected one-shot buffers. The worker closes the file before
publishing the read. Polling a batch of ready loads in the browser
no longer stops between files to process a hidden close.

For individual blocks, keep your own buffer alive through the read or
write result and request an explicit close. Check the close result,
especially when flushing a save. The last transfer starts the close
even if you have yet to collect any results. You can collect a separate
close queue before draining the read or write queue. Results on a single
queue arrive in completion order, with the close after its transfers.

The [portable code](../port/src/asyncio.rv)
checks the mode, allocation size and short transfers. The
[provider](../port/adapter/SDL_asyncio_generic.rv) serializes each seek
with its transfer. Native targets run these operations on workers.
Emscripten performs them immediately and queues the results.

The [async client](../tests/asyncio.rv) writes 32 blocks, reads across
the end of the file, drains or destroys a close queue first and loads
empty and nonempty files. It also destroys a queue with pending loads.
The Windows build checks short disk reads through the read-ahead buffer
and directly into the caller's memory. A partial read ending at EOF
succeeds with the actual byte count.
Run it on Linux with `tests/storage.py`, or use the browser build above.

```sh
python3 tools/client.py build/browser tests/asyncio.rv -O -o build/browser/asyncio.html
node tests/web_client.mjs build/browser/asyncio.html --asyncio
SDL_BROWSER=firefox node tests/web_client.mjs build/browser/asyncio.html --asyncio
```

## Copy a set of properties

An SDL property group can carry settings for a window, renderer or
asset. Keep its ID until the operation using it has finished. A call
to `SDL_CopyProperties(from, to)` merges entries into `to`. It replaces
matching names and keeps unrelated settings.

A property with a cleanup callback stays with its original owner. An
ordinary pointer still points at the same data in both groups. Keep
that data alive until both users are done. Strings are copied. Each
group formats and caches its own number and float strings, so replacing
one value or destroying the source leaves the other group usable.

The [shared adapter](../port/adapter/SDL_properties.rv) takes the group
locks in ID order when copying and treats copying a group into itself
as a successful no-op. The [portable module](../port/src/properties.rv)
converts numbers, floats and booleans. For example, asking for the number
stored in a float property rounds `-3.5` to `-4`.

The [client](../tests/properties.rv) checks enumeration, cleanup
callbacks, independent text storage, both destruction orders and
opposite-direction copies on threaded targets. With a direct Linux
build that includes bindings, run it from the repository root.

```sh
python3 tools/client.py build/saves tests/properties.rv -O -o build/saves/properties
build/saves/properties
```

For a single-threaded browser, use the browser build above.

```sh
python3 tools/client.py build/browser tests/properties.rv -O -o build/browser/properties.html
node tests/web_client.mjs build/browser/properties.html --properties
SDL_BROWSER=firefox node tests/web_client.mjs build/browser/properties.html --properties
```

## Watch a setting

SDL calls a newly registered listener immediately. It passes the current
value twice, including two null pointers for an unset key. After that,
each actual change supplies the old and new strings. Copy any bytes you
need to keep before returning. A listener may unregister itself or a
later listener. Registering the same callback and data pointer again
replaces the subscription and sends a fresh initial value.

[Portable RustV](../port/src/hints.rv) checks priority and interprets
values. An environment variable takes precedence over a normal or
default write. Use SDL_HINT_OVERRIDE to temporarily replace it and
SDL_ResetHint to restore it. During the reset callback SDL_GetHint
still reports the previous value. An empty value uses the caller's
boolean fallback, a leading zero or the word false gives false and
any other nonempty value gives true.

The [client](../tests/hints.rv) checks those rules, legacy audio driver
names, a write during reset and removing listeners from inside a callback.
Run it in its own process because it resets the SDL settings.

```sh
python3 tools/client.py build/saves tests/hints.rv -O -o build/saves/hints
build/saves/hints
python3 tools/client.py build/browser tests/hints.rv -O -o build/browser/hints.html
node tests/web_client.mjs build/browser/hints.html --hints
SDL_BROWSER=firefox node tests/web_client.mjs build/browser/hints.html --hints
```

## Use an isolated environment

Create an empty table with SDL_CreateEnvironment(false) or pass true
to copy the process variables. Use SDL_SetEnvironmentVariable with
overwrite set to false to keep an existing value. Names are nonempty
and cannot contain an equals sign. Values may be empty or include
additional equals signs. An isolated table is independent of the
process and the cache returned by SDL_GetEnvironment.

SDL_GetEnvironmentVariables copies the current table to a null-terminated
list of name=value strings. The snapshot remains usable after the table
changes or is destroyed. Release the whole list with one SDL_free.
Use SDL_DestroyEnvironment on tables you created yourself.

The [client](../tests/environment.rv) checks 2,049 entries, names
outside ASCII, the lifetime of the copied list and process updates.
Run it in a separate process. The optional native concurrency check
starts eight threads together on their first lookup and verifies that
all eight share one SDL environment.

```sh
python3 tools/client.py build/saves tests/environment.rv -O -o build/saves/environment
build/saves/environment
build/saves/environment --threads
python3 tools/client.py build/browser tests/environment.rv -O -o build/browser/environment.html
node tests/web_client.mjs build/browser/environment.html --environment
SDL_BROWSER=firefox node tests/web_client.mjs build/browser/environment.html --environment
```

## Read preferred languages

SDL_GetPreferredLocales returns the preferred languages in order.
Check each country pointer before using it. For example, setting
SDL_PREFERRED_LOCALES to `fr_CA,fr,en` requests Canadian French first,
then French and English without a country. Release the list with one
SDL_free. The strings belong to that list.

Explicit lists use the full hint string. The [RustV parser](../port/src/locale.rv)
skips empty items and trims surrounding spaces. The platform fallback
retains its 128-byte buffer. On Linux it reads LANG followed by LANGUAGE,
skips the generic C locale and removes suffixes like .UTF-8 and @latin.
A final entry that does not fit is omitted in full.

The [client](../tests/locale.rv) changes the hint while holding an older
snapshot, checks language-only entries and reads 64 preferences in one
request.

```sh
python3 tools/client.py build/saves tests/locale.rv -O -o build/saves/locale
build/saves/locale
python3 tools/client.py build/browser tests/locale.rv -O -o build/browser/locale.html
node tests/web_client.mjs build/browser/locale.html --locale
SDL_BROWSER=firefox node tests/web_client.mjs build/browser/locale.html --locale
```

### Keep names after a lookup

An environment lookup returns a thread-local string. Treat it as
read-only. The calling thread can keep using it after updating or
destroying the source environment. Copy it before calling `SDL_CleanupTLS`
or leaving the thread if another owner needs it later. This also applies
to names returned from a number of device and renderer queries.

The [name pool](../port/adapter/SDL_utils.rv) keeps the storage independent
of its hash index. A failed insertion leaves a usable copy that will
still be freed on thread cleanup. If the system rejects the initial TLS
registration, the lookup returns null and releases the unregistered
pool immediately. The [Linux test](../tests/names.rv) forces each error.

```sh
python3 tests/names.py build/client --valgrind
```

## Decode a dropped file

The desktop backends handle local file URIs before sending a drop
event. Use the path in `event.drop.data` directly. Decoding it again
can change filenames containing literal percent signs.

The [RustV decoder](../port/src/uri.rv) accepts the single-slash and
triple-slash file forms as well as `file://localhost/`. On Unix it also
recognizes the local machine name. Remote hosts and other schemes
are rejected. The decoder handles UTF-8 byte escapes and leaves a
literal plus sign unchanged. The [Linux static test](../tests/uris.rv)
exercises every pair of escaped bytes in separate and shared buffers.

```sh
python3 tools/client.py build/client tests/uris.rv -O -o build/client/uris
build/client/uris
```

## Search and copy text

`SDL_strnstr` limits the search to a byte count. `SDL_wcsnstr` counts
`wchar_t` units, two bytes on Windows and four on the other supported
targets. Both return a pointer into the original input. An empty needle
matches at the start. Copy the result with `SDL_strdup` or `SDL_wcsdup`
if it has to outlive that buffer and release the copy with `SDL_free`.

For example, look for a label inside the first field of a record.

```rust
use rust native;
use sdl3_sys::everything::*;
use std::ffi::CStr;

fn main() {
    let record = c"shoreline,forest";
    unsafe {
        let hit = SDL_strnstr(record.as_ptr(), c"line".as_ptr(), 9);
        assert!(!hit.is_null());
        // The bound controls the search. The original string still continues.
        assert_eq!(CStr::from_ptr(hit), c"line,forest");
        assert!(SDL_strnstr(record.as_ptr(), c"forest".as_ptr(), 9).is_null());
    }
}
```

To copy a prefix of valid UTF-8, pass the full output capacity, including
the terminator, to `SDL_utf8strlcpy`. The result counts bytes written
before the terminator and the prefix ends on a character boundary.
`SDL_StepUTF8` moves a read cursor forward and decreases the remaining
byte count. Keep the original start pointer for `SDL_StepBackUTF8`.

```sh
python3 tools/client.py build/saves tests/text.rv -O -o build/saves/text
build/saves/text
python3 tools/client.py build/browser tests/text.rv -O -o build/browser/text.html
node tests/web_client.mjs build/browser/text.html --text
SDL_BROWSER=firefox node tests/web_client.mjs build/browser/text.html --text
```

With a Linux reference build available, run
`python3 tests/strings.py build/reference/libSDL3.so build/saves/libSDL3.so --compiler "$RUSTV_COMPILER"`.
This adds [checked-slice tests](../tests/text_search.rv) for narrow and wide
strings with embedded zero units, unaligned input, repeated prefixes and
matches at the last possible position.

## Convert encoded text

Use `SDL_iconv_string` when the whole input is available. Give it the
destination encoding first, then the source encoding, then a pointer and
the number of input **bytes**. Embedded zero bytes count. Empty encoding
names here select UTF-8. Check for a null return, and call `SDL_free` on
the resulting buffer when finished. The result has four zero bytes of
padding. For text containing NUL or a partial final character, use the
streaming API if you need to know how many bytes were converted.

The [streaming example](../tests/encoding.rv) converts a string that
includes a four-byte UTF-8 character. It runs out of room after writing
the first letter. Continue from the updated position.

1. Keep the descriptor from `SDL_iconv_open`. Reject `SDL_ICONV_ERROR`.
2. Supply both byte counts and both cursors to `SDL_iconv`. On
   `SDL_ICONV_E2BIG` keep the bytes already written and make more room.
   On `SDL_ICONV_EINVAL` keep the input tail and append the next chunk.
   Handle malformed input before retrying `SDL_ICONV_EILSEQ`.
3. Use the change in output capacity for the number of bytes written.
   Success counts have different meanings on different platforms.
   Close the descriptor with `SDL_iconv_close`.

Linux and Emscripten delegate to the system iconv. Windows and Android
share the [RustV converter](../port/src/encoding.rv) for ASCII, Latin-1,
UTF-8, UTF-16, UTF-32, UCS-2 and UCS-4. The built-in converter substitutes
a replacement character for malformed UTF-8. For a file format with a
specified byte order, name it explicitly, for example `UTF-16LE`.
The automatic forms preserve the pinned SDL version’s marker handling.

```sh
python3 tools/client.py build/saves tests/encoding.rv -O -o build/saves/encoding
build/saves/encoding
python3 tools/client.py build/browser tests/encoding.rv -O -o build/browser/encoding.html
node tests/web_client.mjs build/browser/encoding.html --encoding
SDL_BROWSER=firefox node tests/web_client.mjs build/browser/encoding.html --encoding
```

On Linux with `RUSTV_COMPILER` set, run `python3 tests/encoding.py build/saves --valgrind`
to force allocation failures. To compare all 169 format pairs, run
`python3 tests/encoding_plan.py` with the pinned upstream checkout present.
Only the comparison executable links the upstream reference.

## Check the clipboard and drop events

On Linux, use the direct client build with bindings from above.
The [probe](../tests/clipboard.rv) selects the dummy video driver before
initializing SDL and checks the selected driver. It creates a temporary
provider for UTF-8 text and a six-byte binary value with embedded zeros.

```sh
python3 tools/client.py build/client tests/clipboard.rv -o build/client/clipboard
build/client/clipboard
```

Use `SDL_GetClipboardData` with its byte count when the data can contain
zeros. Free the returned data with `SDL_free`. A call to
`SDL_GetClipboardMimeTypes` returns a separate list with a final null
pointer. Free the whole list once. The clipboard event owns its snapshot,
so copy any names you want to keep before advancing the event loop.

The test also checks primary selection, replacement and cancellation of
a provider, independent event data and cleanup at shutdown. A drop starts
with one begin event and ends with a complete event. The test checks file
and text payloads at a fractional pointer position, closes the window and
checks the timestamp on its destruction event. The RustV-specific checks
cover 49,152 size calculations on 32-bit and 64-bit layouts, a provider
reporting excessive data, sequence wrap and cleanup that calls back into
the clipboard.

## Test sensor and display events

Build the full Linux profile with bindings. Run these programs in a
headless session. The sensor probe replaces the dummy sensor driver's
callbacks in its own process and restores them before exit. The display
probe forces the dummy video driver. The gamepad probe attaches a
virtual device and does not need a physical controller.

```sh
cmake -S port/cmake -B build/motion -G Ninja \
  -DRUSTV_SDL_PROFILE=full -DRUSTV_SDL_BINDINGS=ON
for probe in sensor gamepad_sensor display_orientation; do
  python3 tools/client.py build/motion "tests/$probe.rv" -o "build/motion/$probe"
  "build/motion/$probe"
done
```

- [Sensor lifetime](../tests/sensor.rv) covers enumeration, an open
  failure, two handles to one sensor, 256 readings, removal from the
  middle of the open list and shutdown under a recursive lock.
- [Gamepad motion](../tests/gamepad_sensor.rv) sends 850 readings from
  a virtual accelerometer and gyroscope. It checks short samples, bursts,
  disabled sensors, hardware timestamps and event order. This probe
  requires the virtual joystick driver in the full profile.
- [Display orientation](../tests/display_orientation.rv) sends 224
  reports. Unknown orientations and repeats produce no events. Changes
  update the display even while the event is disabled.

A partial sample updates only the beginning of the polled state. An
event for that sample fills the unused positions with zeros. The two
timestamps in the event report the SDL clock and the sensor clock.
Two identical readings can represent separate observations.

## Compare HID controller input

The Linux, Windows and Android full profiles share the [device layout](../port/adapter/SDL_hidapi_layout.rv)
and the controller drivers for 8BitDo, combined devices, Flydigi, GameCube,
GIP, Logitech wheels, Luna, PlayStation 3 through 5, Shield, SInput, Stadia,
Steam controllers, Steam Deck, Switch, Wii, Xbox 360, Xbox One and Zuiki.
The Switch 2 driver uses libusb and is included on Linux. The full profiles
share [device selection](../port/adapter/SDL_hidapijoystick.rv) and the
[HID haptic driver](../port/adapter/SDL_hidapihaptic.rv). The selection table
keeps the platform order, including the Switch 2 entry when available.
Device names and serial numbers use the target's native wide character size.

Each target still selects its own HID transport and default hints. Windows
reports a separate device for each PC GameCube adapter slot and handles Xbox
One startup in the system driver. Linux handles MotionPlus activation.
On Android, the Steam driver needs its own hint even when HIDAPI is enabled.
The shared rumble worker uses SDL's Windows runtime callbacks when required.

Use two full Linux static builds to [compare driver behavior](../tests/hid_reports.rv).
The probe checks the hint combinations and device matching of all 28 driver
tables. It replays 16,384 synthetic reports through the Luna and Stadia
update callbacks. Linker hooks supply input bytes and capture each axis,
button, hat and battery event in order. No physical controller is opened.

Use the [discovery test](../tests/hid_discovery.rv) to follow devices through
the public joystick API. A simulated USB and Bluetooth bus reports two
controllers, a keyboard and an unknown device. The test reads Unicode serial
numbers, updates an axis, unplugs a controller while it is open, refuses a
new open and reconnects it. It also disables and enables a driver by hint
without a change to the bus. Valgrind checks cleanup at shutdown.

Both drivers use a [portable report decoder](../port/src/hid_report.rv).
The [bounds test](../tests/hid_input.rv) passes short buffers for the report,
previous state and output events. It also checks every 10-bit Bluetooth trigger
value and all 256 battery levels. On Windows and Android the full-profile
cross tests [read the driver tables through the original C headers](../tests/hid_defaults.c)
and compare default hints, Bluetooth and USB device matching, and path filters.

```sh
python3 tests/hid_reports.py build/reference build/client --valgrind
python3 tests/hid_discovery.py build/reference build/client --valgrind
python3 tests/gamepad.py build/reference build/client --compiler "$RUSTV_COMPILER"
```

## Check haptic effects and gamepad motors

The [shared haptic code](../port/adapter/SDL_haptic.rv) handles device
references, joystick association, effect slots, pause and resume. The
[portable calculations](../port/src/haptic.rv) limit the gain percentage
and convert a floating-point rumble strength to a signed motor level.
Platform backends still own their device handles. The full Windows,
Android and Linux profiles also route supported devices to HIDAPI.

Ordinary gamepads have independent body and trigger motors. Call
`SDL_RumbleGamepad` for the former and `SDL_RumbleGamepadTriggers` for
the latter. A controller can support these calls even when
`SDL_IsJoystickHaptic` returns false. The [RustV client](../tests/feedback.rv)
creates a virtual pad and checks both updates, repeated requests, driver
rejections and shutdown. Run it with a full build that has bindings.

```sh
python3 tools/client.py build/motion tests/feedback.rv -O -o build/feedback
build/feedback
python3 tests/haptic.py build/reference build/motion
```

The [comparison](../tests/haptic.py) uses a Linux SDL 3.4.14 reference
and a full direct build. Both static libraries need virtual joysticks
and HIDAPI. The test redirects the HID calls at link time to a
[recording backend](../tests/haptic.c). It compares 131,080 rumble
levels and 20,806 gain settings, and checks that the first exact
vendor and product hint takes precedence over the default axis count.
All feedback goes to the test process.

## Compare camera frames without a physical camera

The [camera check](../tests/camera.c) installs a generated image source
in the dummy camera driver for one test process. The full Linux build
and the reference build read the same pattern with eight bytes of
padding per row. Compare them with

```sh
python3 tests/camera.py build/reference build/motion
```

Use an SDL 3.4.14 reference build with the dummy camera enabled and a
static library. The test uses its internal headers for both clients.
It checks 24 opens, duplicate open rejection, both RGBA and BGRA output,
upscaling and downscaling, a full queue and shutdown with a frame on
loan. All 156,480 visible pixels, rotations and 624 release callbacks
must match. The RustV run also checks that each reopened camera can set
and retrieve its own properties. It also forces driver failures both
before and after the backend claims a device. Each SDL allocation during
a scaling and conversion setup fails in turn. A retry must still find
the same device with all eight slots free. The final check removes a
camera while four threads are reading its position. They finish before
the last reference removes the device from the lookup table.

The [shared camera implementation](../port/adapter/SDL_camera.rv)
negotiates the device format, tracks the eight frame slots and releases
both queued and borrowed frames on close. The browser defers surface
allocation until the stream has a size. Linux, Windows and Android keep
their native capture backends. The engine profile exposes the camera
API with no capture drivers.

## Stream a second of stereo audio

Build with the native bindings as above. Run the [streaming client](../tests/audio_stream.rv)
to compare five input and output rate pairs, including 44,100 to 48,000 Hz.
No audio device is required.

```sh
python3 tools/client.py build/client tests/audio_stream.rv -O -o build/client/audio_stream
build/client/audio_stream
```

An `SDL_AudioSpec` describes each end of the stream. This example uses two
`SDL_AUDIO_F32` channels and passes **bytes** to `SDL_PutAudioStreamData`.
Each stereo pair occupies eight bytes. At 44,100 Hz and 120 updates per
second the input alternates between 368 and 367 frames. The client reads
up to 137 frames at a time and compares every byte with `SDL_ConvertAudioSamples`.

Read until `SDL_GetAudioStreamData` returns zero. The filter needs some
future samples when the rates differ. Flush once at the end of the recording,
then read the remaining samples. Flushing after each update would insert
artificial boundaries into a continuous recording.

If you use `SDL_PutAudioStreamDataNoCopy`, retain each buffer until its
release callback runs. A queue reporting zero bytes can still hold samples
for the next filter window. The [C test](../tests/audio_device.c) checks
both early clearing and stream destruction.

## Draw a resizable texture panel

Use `SDL_RenderTexture9Grid` to stretch the interior of a panel while
keeping the four corners fixed. Use `SDL_RenderTexture9GridTiled` when
the pattern should repeat. Both accept source and destination rectangles.
A null source selects the whole texture and a null destination selects
the current viewport.

Both calls use the [same RustV function](../port/src/texture_grid.rv) to
split each axis into three ranges. Source coordinates stay fractional.
For a 32 pixel source with borders of 3 and 5, a scale of 1.25 gives
destination borders of 4 and 7 pixels. The center of a 70 pixel panel
is then 59 pixels wide. A nonpositive border scale keeps the original
sizes rounded up. A tiled panel takes a separate positive tile scale.
When the borders overlap, the [renderer](../port/adapter/RustV_render.rv)
preserves SDL's draw order for the center, corners and edges.

For an image in memory, call `SDL_BlitSurface9Grid`. A null destination
selects the entire surface. The [surface path](../port/adapter/RustV_surface.rv)
uses integer coordinates and rounds each scaled border to the nearest
pixel, with ties away from zero. In the example above the destination
borders are 4 and 6, leaving 60 pixels. Use `sdl_surface_grid_axis` for
this calculation in RustV, and `sdl_grid_axis` for a texture. The surface
call draws corners first and the interior last. On SDL 3.4.14 an asymmetric
bottom border reads `top_height` source rows at the bottom offset. Use
equal heights when a design needs identical sampling across both calls.

On Linux, compare a direct build with the original library using the
[reference configuration](linux.md). The optional compiler argument
also checks coordinates through the SDK without loading SDL.

```sh
python3 tests/render.py build/reference/libSDL3.so build/linux/libSDL3.so \
  --grid --cases 10000 --compiler "$RUSTV_COMPILER"
```

The [render test](../tests/grid.c) alternates stretching and tiling.
It varies filtering, blending, cropping, fractional sizes, clip rectangles
and viewports. The [SDK test](../tests/texture_grid.rv) compares each
integer range and each 32-bit float before clipping, including panels
narrower than their borders.

## Plan the storage for a surface

Call [`sdl_rgb_layout`](../port/src/surface.rv) with the SDL format,
width, height, whether the pitch must be minimal, and the target's maximum
`size_t`. For RGB24 at width 5 and height 3, the minimal pitch is 15
bytes and the total is 45. With the default four-byte row alignment,
the pitch is 16 and the total is 48. Sub-byte indexed formats round up
to a whole byte before alignment.

Check `error` before reading `pitch` and `size`. Values 1, 2 and 3 report
overflow in the row width, its alignment and the total size respectively.
Code 4 indicates a FourCC. For YUV planes use
[`sdl_video_layout`](../port/src/video.rv). Compressed MJPEG frames
have no fixed stride.

```sh
python3 tests/surface.py build/reference/libSDL3.so build/linux/libSDL3.so \
  --cases 50000 --compiler "$RUSTV_COMPILER"
```

## Verify fullscreen and OpenGL

The [fullscreen test](../tests/display_window.rv) uses the same native
bindings as an application. Run in a desktop session with a window manager
that accepts fullscreen changes. The test opens a small resizable window,
checks the color channels reported by the current context and reads back
a pixel before, during and after fullscreen. The optional second run needs
an OpenGL ES 2 context.

```sh
python3 tools/client.py build/client tests/display_window.rv -o build/client/window
build/client/window
build/client/window --es
```

Use a normal desktop shell for Wayland. A kiosk shell can force every
window to stay fullscreen. With Xvfb, start a window manager supporting
`_NET_WM_STATE_FULLSCREEN`.

The [portable selector](../port/src/display_modes.rv) also works without
a window. `sdl_compare_modes` orders a list with the widest modes first.
For a zero requested refresh rate, pass the desktop rate to
`sdl_choose_mode`. Walk the sorted list with `found` initially false and
a zeroed best mode. A result of 0 skips the candidate, 1 replaces the best
mode and sets `found`, and 2 ends the search. A height mismatch can skip
a mode without ending the search because a narrower display may be taller.

## Check OpenGL ES 2 color conversion

The [selection test](../tests/gles.rv) runs without opening a window.
It uses the SDL pixel format constants and checks which fragment program
the renderer selects for a window or a texture target. The portable
[selectors](../port/src/gles.rv) accept the numeric SDL values.

- `sdl_gles_source(format, target)` uses target 0 for the window.
  The result identifies a GLES2 image source. Zero means unsupported.
- `sdl_gles_factor(factor)` and `sdl_gles_equation(operation)` translate
  individual fields of an SDL blend mode. Invalid fields return
  `GL_INVALID_ENUM` (0x0500). Zero is a valid factor.

```sh
python3 tools/client.py build/client tests/gles.rv -o build/client/selector
build/client/selector
```

For [readback and cleanup](../tests/gles_renderer.rv), use a desktop
session that supports an OpenGL ES 2 context. A hidden window is enough.

```sh
python3 tools/client.py build/client tests/gles_renderer.rv -o build/client/colors
build/client/colors
```

The test passes a caller-owned cube map where the renderer requires a
2D texture. It checks that creation fails without deleting the caller's
GL name. It then reads three pixels for each of 20 combinations of
RGBA, BGRA, RGBX and BGRX sources and destinations, including the
window. Use `--colors-only` for a comparison that skips the deliberate
attachment error.

## Check GPU texture sizes without a device

Linux, Windows, Android and the web use one [GPU command module](../port/adapter/SDL_gpu_commands.rv).
The [portable RustV code](../port/src/gpu_format.rv) calculates allocation
sizes and filters compute writes before calling a driver. This works even
when a build has no GPU backend, such as the WebAssembly target.

For example, a 5 by 5 ASTC texture with 4 by 4 blocks needs four
16-byte blocks per layer. Three layers take 192 bytes. As in SDL, the
public size function uses 32-bit unsigned arithmetic. Check untrusted
image dimensions separately before allocating a buffer.

With the Linux build above, run the [RustV check](../tests/gpu_formats.rv)
to test all 104 formats, including 38 eligible for compute writes. This
check needs the standalone bindings but does not create a device.

```sh
python3 tools/client.py build/client tests/gpu_formats.rv -O -o build/client/formats
build/client/formats
```

The [ABI test](../tests/gpu_formats.c) also compares pixel-format aliases
and 299,520 combinations of width, height and layer count against fixed
expectations. It checks three invalid formats with a custom assertion
handler that requests a retry. The Linux, Windows, Android and WebAssembly
comparison suites run this client against both libraries.

## Check the Vulkan driver from RustV

Linux, Windows and Android use one [Vulkan driver](../port/adapter/SDL_gpu_backend.rv)
for SDL's GPU API. The [Linux](../port/adapter/SDL_gpu_vulkan.rv),
[Windows](../port/adapter/win_SDL_gpu_vulkan.rv) and
[Android](../port/adapter/android_SDL_gpu_vulkan.rv) modules supply their
own library declarations and data layouts. This keeps command recording,
buffer transfers, fences and presentation in sync across all three builds.

The [GPU test](../tests/gpu.rv) uses the standalone RustV binding.
It needs a Vulkan driver for the target, including when using a CPU
renderer such as Lavapipe. With the Linux build above, run

```sh
python3 tools/client.py build/client tests/gpu.rv -O -o build/client/gpu
SDL_VIDEO_DRIVER=offscreen build/client/gpu --headless
```

It prints SDL's device name and verifies 19,573 RGBA pixels from 23
submissions to a 37 × 23 texture. Each row in the transfer buffer has
space for 48 pixels. Only the 37 written pixels are read. The first four
fences are released immediately. Both the wait-for-any and wait-for-all
paths must work for the remaining submissions. On Linux, the offscreen
video driver can load Vulkan without a display server. The dummy video
driver lacks Vulkan support.

In a desktop session, omit `SDL_VIDEO_DRIVER=offscreen`. The same binary
accepts the window tests from the [C probe](../tests/gpu.c).

| Argument | Extra check |
| --- | --- |
| No arguments | Present eight frames without a resize. |
| `--recreate` | Alternate polling and waiting, resize to 512 × 288, release and reclaim the window. |
| `--multi-window` | Switch between windows, release repeated claims and reuse a window after replacing the device. |
| `--paired` | Submit both windows on one command buffer. Present eight pairs for each limit of one, two and three frames in flight. |

Use a compositor that permits resizing for `--recreate` and
`--multi-window`. Both windows must be visible for `--paired`. In Weston,
use `--shell=desktop-shell.so` for these tests. The kiosk shell can cover
a window and withhold its presentation callback. The same limitation
applies when running the original SDL driver for comparison.

For Win64, pass the Windows build directory and a `.exe` output to
`tools/client.py`. Run beside the matching `SDL3.dll`.

### Check the built-in 2D GPU renderer

The [GPU renderer](../port/adapter/SDL_render_gpu.rv) uses the same
transfer, command and drawing code on Linux, Windows and Android.
Texture updates and readback use [checked RustV sizes](../port/src/gpu_format.rv)
before requesting a 32-bit staging allocation. A failed vertex buffer
resize preserves the existing pair of buffers. The [shader loader](../port/adapter/SDL_shaders_gpu.rv)
shares seven
SPIR-V programs across Linux, Windows and Android. Windows also embeds
their DXIL variants. Each renderer owns its three vertex and four
fragment handles. A fifth fragment slot belongs to the application.
Destroying a renderer or recovering from failed shader creation leaves
that slot alone.

For a live draw in a desktop session, build the
[renderer test](../tests/gpu_renderer.rv) using the same bindings.

```sh
python3 tools/client.py build/client tests/gpu_renderer.rv -O -o build/client/renderer
SDL_GPU_DRIVER=vulkan build/client/renderer
build/client/renderer --vulkan
```

The first command creates the `gpu` renderer with a Vulkan device.
The `--vulkan` run selects SDL's [direct Vulkan renderer](../port/adapter/SDL_render_vk_driver.rv).
This driver uses Vulkan itself to manage the swapchain, pipelines, textures
and readback. Linux, Windows and Android share its implementation. Android
also rebuilds the rendering resources on `SDL_EVENT_WINDOW_RESTORED`.

Each run draws 5,000 points at one location to grow the vertex buffer,
then draws a solid rectangle, two padded static textures, a locked
texture and a two-color indexed image. It checks every channel of the
48 × 32 target, presents it and repeats with a new renderer on the same window. A successful
run checks 3,072 pixels. When comparing builds on headless Weston with
the GL renderer, use a fresh compositor for each executable. In our
Radeon test a second client could lose the display when Weston exited
with status 139, even with two copies of unmodified SDL.

To exercise failure and recovery without a GPU on Linux, run the
[transfer test](../tests/gpu_transfer.rv). It uses the same renderer
module with an in-memory driver. It checks the lifetime of surfaces,
passes, transfer buffers, mappings and fences when an operation fails.
Add `--valgrind` to check the process for invalid accesses and leaks.

```sh
python3 tests/gpu_transfer.py "$RUSTV_COMPILER"
```

The following checks use the original release headers in `upstream/`.
They run without a window, GPU or installed SDL. Use a C compiler in
addition to the normal RustV build tools.

```sh
python3 tools/gpu_shaders.py --check
python3 tests/gpu_shaders.py
python3 tests/gpu_shaders.py --windows --runner wine
```

The [Vulkan renderer](../port/adapter/SDL_shaders_vulkan.rv) shares one
read-only vertex program and five pixel programs across Linux, Windows
and Android. The shader test checks each slot against the corresponding
SDL 3.4.14 header, including byte size, word alignment and reuse of the
same vertex stage. An out-of-range selection in RustV returns a null
pointer and zero bytes.

The [recording device](../tests/gpu_shaders.c) checks the original C and
RustV loaders against the same bytecode, property flags and resource
counts. It forces failure at each of the seven compilation steps and
checks a second teardown. The last command also needs MinGW-w64, Wine
and a Rust backend with the `x86_64-pc-windows-gnu` target. Run
`python3 tools/gpu_shaders.py` without `--check` to refresh the
[aligned byte arrays](../port/adapter/SDL_gpu_programs.rv) and the
[Vulkan words](../port/adapter/SDL_vulkan_programs.rv) from a
reviewed release. Direct builds use these arrays without reading the
C headers.

## Run the same app in a browser

With the Emscripten SDK active and the `wasm32-unknown-emscripten` backend
installed, compile the [palette](../bindings/examples/palette.rv) directly
into a browser page.

```sh
cmake -S port/cmake -B build/browser -G Ninja \
  -DRUSTV_SDL_TARGET=wasm -DRUSTV_SDL_PROFILE=engine -DRUSTV_SDL_BINDINGS=ON
python3 tools/client.py build/browser bindings/examples/palette.rv -O \
  -o build/browser/palette.html
python3 -m http.server 8080 --bind 127.0.0.1 --directory build/browser
```

Visit [the local page](http://127.0.0.1:8080/palette.html). Click, press
Space or tap to advance a color. Escape ends the application. Keep
`palette.html`, `palette.rustv.js` and `palette.rustv.wasm` together. The
[shell](../bindings/web/shell.html) supplies the SDL canvas and a status
message. The page loads its own files over HTTP and needs no CDN. Choose
a `.js` output to use your own shell instead.

A browser must regain control between frames. This example uses
`SDL_EnterAppMainCallbacks` on every target. The start callback creates a
window and draws the first card. Events request a redraw, the next iteration
presents it on the SDL thread and the quit callback releases the resources.
The `waitevent` callback rate avoids a busy loop when the palette is idle.

The optional [browser test](../tests/web_client.mjs) needs Node.js and
Playwright. Use the default Chromium, set `CHROMIUM` to a local
executable or choose Playwright's Firefox with `SDL_BROWSER=firefox`.
Set `SDL_HEADFUL=1` if your WebGL driver requires a display. The test
serves only the three generated files on an intercepted origin, checks
the displayed colors after mouse, keyboard and touch input and verifies
clean shutdown. It does not use the HTTP server above.

The [focus probe](../tests/web_focus.rv) models a cursor leaving the
canvas while the window retains keyboard focus. A keyboard or gamepad
can ask to recapture the mouse in that window. The browser still decides
when it is allowed to grant pointer lock.

The [contact probe](../tests/web_contacts.rv) receives public SDL events
from synthetic pointer events on the canvas. The test checks independent
finger IDs, movement and pressure, a late release after cancellation,
the last position on release, pen pressure and tilt, a held barrel button
and the next stroke after the browser interrupts the tip or eraser. Use
`SDL_EVENT_FINGER_MOTION` to read changes in `tfinger.pressure` even
when `tfinger.dx` and `tfinger.dy` are both zero. A browser or device
without a pressure sensor can still report a constant value.

For resizable windows, the [browser driver](../port/adapter/web_SDL_emscriptenvideo.rv)
checks the current canvas backing size before assigning the new dimensions.
Even a redundant width assignment can erase the last frame of an idle game.
Repeated matching resize notifications now leave those pixels alone.
When the size really changes, handle `SDL_EVENT_WINDOW_RESIZED` or
`SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED` and present again. The recovery
test sends four identical notifications and two explicit window sizes.

When the browser resets an SDL-owned GLES2 renderer, the driver requests
WebGL restoration. Keep polling events. Input can still arrive and draws
are discarded while the device is unavailable. After
`SDL_EVENT_RENDER_DEVICE_RESET`, inspect `event.render.windowID`, upload
your textures again and redraw every render target. The driver restores
empty storage, the active target and the memory of any outstanding
streaming lock. Recreate any external textures from their new GL handles.
If the device cannot be rebuilt, `SDL_EVENT_RENDER_DEVICE_LOST` means the
renderer must be destroyed. A browser can decline to restore WebGL.
Applications that own an `SDL_GLContext` manage their own recovery.

### Check browser gamepads and vibration

The [gamepad driver](../port/adapter/web_SDL_sysjoystick.rv) reads the
current state on every open. A button held during connection is already
down when the first frame starts. Standard controllers present four D-pad
directions as one hat. On a four-axis controller the two analog trigger
buttons become axes 4 and 5. Extra buttons retain their relative order.
Reopening the same device also works when its timestamp has not changed.

Use `SDL_RumbleGamepad` for the low and high frequency motors and
`SDL_RumbleGamepadTriggers` for the left and right trigger motors.
A browser with [trigger-rumble support](https://www.w3.org/TR/gamepad/#dom-gamepadhapticeffecttype-trigger-rumble)
can request all four levels together. Changing one pair preserves the
last accepted levels of the other. A browser with only `dual-rumble` can
still play body effects. The SDL return value reports whether the browser
accepted the request for submission. Permission changes and tab visibility
can interrupt playback later. Keep polling SDL for pulse expiration.

The [RustV probe](../tests/web_gamepad.rv) uses [simulated controllers](../tests/web_gamepad.mjs)
at a sparse browser index. It checks held controls, reconnects, standard
and raw layouts with up to 64 buttons, and rejected vibration requests.
No physical gamepad is needed. Use the browser build above.

```sh
python3 tools/client.py build/browser tests/web_gamepad.rv -O -o build/browser/pad.html
node tests/web_client.mjs build/browser/pad.html --gamepad
SDL_BROWSER=firefox node tests/web_client.mjs build/browser/pad.html --gamepad
```

### Configure WebGL per window

For a raw WebGL context, use `SDL_GetWindowProperties(window)` after
creating the OpenGL window and before `SDL_GL_CreateContext(window)`.
The RustV-SDL driver reads these two optional properties on that window.

| Property | Type | Behavior |
| --- | --- | --- |
| `rustv.webgl.preserve_drawing_buffer` | Boolean | True keeps the color buffer available after compositing. Retention can cost performance. |
| `rustv.webgl.power_preference` | String | `default`, `low-power` or `high-performance`. Unknown values keep the Emscripten default. Browsers can ignore a preference. |

```rust
use rust native;
use sdl3_sys::everything::*;

unsafe fn retained(*mut SDL_Window window) -> bool {
    unsafe {
        let props = SDL_GetWindowProperties(window);
        SDL_SetBooleanProperty(props, c"rustv.webgl.preserve_drawing_buffer".as_ptr(), true)
            && SDL_SetStringProperty(props, c"rustv.webgl.power_preference".as_ptr(),
                                     c"high-performance".as_ptr())
    }
}
```

A window without these properties keeps its original behavior. Changing
properties after the browser has opened the context cannot reconfigure
it. Leave `canvas.getContext` to SDL. The deprecated
`SDL_GL_RETAINED_BACKING` flag does not control the browser buffer.

The [context test](../tests/web_context.rv) creates four windows, checks
the requested options and reads the first window's color after five
callbacks. Use the test harness below so all four canvases exist.

Each canvas has its own drag listeners. A dropped file is copied to a
separate subdirectory of `/tmp/filedrop` in the browser's virtual file
system. Read it before destroying the window. Copy any data the app needs
to keep. Closing a window detaches that canvas's listeners, discards any
late file reads and removes its temporary files. Other windows can still
accept drops, even files of the same name. The context test closes one
window during a read, then sends text and files to two remaining windows.

### Test WebGL context recovery

The [recovery probe](../tests/web_recovery.rv) uses the browser's
`WEBGL_lose_context` extension twice with a streaming texture locked and
a render target bound. It checks the presented colors, keyboard input and
the window ID. A third reset simulates a failed framebuffer allocation to
check the permanent loss event and cleanup.

The [timer probe](../tests/web_timers.rv) runs inside the browser callback
loop. It tests rescheduling, cancellation inside a callback, a timer that
starts a second timer and long delays that must still be pending at shutdown.
The [audio probe](../tests/web_audio.rv) opens SDL playback and recording
streams in a [simulated audio graph](../tests/web_audio.mjs). It checks a
failed open, delayed and denied media requests, stereo samples in both
directions, and callbacks queued before a close. It also checks that the
last close releases the context and that each input track stops once.
The fixture replaces the browser's device API before the test starts.
It never asks for access to a microphone.

Build the probes without `-O` as well to keep Emscripten's runtime assertions.
Use `--failure` with the contact probe to check an intentional application
error. The page should report it and the test should pass.

```sh
node tests/web_client.mjs build/browser/palette.html
python3 tools/client.py build/browser tests/web_focus.rv -O -o build/browser/focus.html
node tests/web_client.mjs build/browser/focus.html --focus
python3 tools/client.py build/browser tests/web_contacts.rv -O -o build/browser/contacts.html
node tests/web_client.mjs build/browser/contacts.html --contacts
node tests/web_client.mjs build/browser/contacts.html --failure
python3 tools/client.py build/browser tests/web_timers.rv -o build/browser/timers.html
node tests/web_client.mjs build/browser/timers.html --timers
python3 tools/client.py build/browser tests/web_recovery.rv -O -o build/browser/recovery.html
node tests/web_client.mjs build/browser/recovery.html --recovery
python3 tools/client.py build/browser tests/web_context.rv -O -o build/browser/context.html
node tests/web_client.mjs build/browser/context.html --context
python3 tools/client.py build/browser tests/web_audio.rv -O -o build/browser/audio.html
node tests/web_client.mjs build/browser/audio.html --audio
```

The [camera test](../tests/web_camera.rv) needs the full device profile.
It installs a [local canvas stream](../tests/web_camera.mjs) before SDL
starts. It refuses to open a device without this fixture. The test closes
a request before permission arrives, denies a second request and reopens
twice. A 64 × 32 red stream exercises the requested 32 × 16 scale. A
96 × 48 blue stream uses the video element's metadata. The checks cover
the RGBA pixels, a fresh property ID and the final state of every track.

```sh
cmake -S port/cmake -B build/camera -G Ninja -DRUSTV_SDL_TARGET=wasm \
    -DRUSTV_SDL_PROFILE=full -DRUSTV_SDL_BINDINGS=ON
python3 tools/client.py build/camera tests/web_camera.rv -O -o build/camera/camera.html
node tests/web_client.mjs build/camera/camera.html --camera
SDL_BROWSER=firefox node tests/web_client.mjs build/camera/camera.html --camera
```

## Build a local Android app

The [palette example](../bindings/examples/palette.rv) runs on desktop, in a
browser and on Android from the same source. A tap, click or key press advances one card.
Escape closes the app. With the Linux build from the previous section,
try it in a graphical session.

```sh
python3 tools/client.py build/client bindings/examples/palette.rv -O -o build/client/palette
build/client/palette
```

For Android, install the target from the [table](#select-a-target), a JDK
with `javac` and `keytool`, GNU `readelf`, Android SDK Platform 35, SDK Build
Tools 35 or newer and NDK r27. Set `ANDROID_SDK_ROOT` or `ANDROID_HOME` to
the SDK and `ANDROID_NDK_HOME` to the NDK directory. Keep the same
`RUSTV_COMPILER` and `RUSTV_NATIVE_RUSTC` as above.

```sh
cmake -S port/cmake -B build/phone-client -G Ninja \
  -DRUSTV_SDL_TARGET=android -DRUSTV_SDL_PROFILE=engine -DRUSTV_SDL_BINDINGS=ON
python3 tools/client.py build/phone-client bindings/examples/palette.rv -O \
  --app-id local.rustv.colors -o build/phone-client/palette.apk
python3 tests/android_client.py build/phone-client
```

This produces a local debug APK for ARM64. For an x86-64 emulator, choose
`android-x86_64` and a separate build directory. With a test device or
emulator connected, replace `SERIAL` with its entry in `adb devices`.

```sh
adb -s SERIAL install -r build/phone-client/palette.apk
adb -s SERIAL shell am start -n local.rustv.colors/org.libsdl.app.SDLActivity
```

To check the [Vulkan driver](#check-the-vulkan-driver-from-rustv) and
[2D renderer](#check-the-built-in-2d-gpu-renderer) on a Vulkan-capable
Android system, build the same two RustV sources as APKs. Start the
second test after the first activity closes.

```sh
python3 tools/client.py build/phone-client tests/gpu.rv -O \
  --app-id local.rustv.driver -o build/phone-client/driver.apk
python3 tools/client.py build/phone-client tests/gpu_renderer.rv -O \
  --app-id local.rustv.render -o build/phone-client/render.apk
adb -s SERIAL install -r build/phone-client/driver.apk
adb -s SERIAL install -r build/phone-client/render.apk
adb -s SERIAL shell am start -W -n local.rustv.driver/org.libsdl.app.SDLActivity
# Wait for the driver test to finish.
adb -s SERIAL shell am start -W -n local.rustv.render/org.libsdl.app.SDLActivity
```

Follow `adb -s SERIAL logcat SDL/APP:I SDL:V '*:S'` in another terminal.
The first test logs the adapter, verifies 19,573 pixels across 23 submissions
and presents eight frames. The second checks the GPU renderer followed
by the direct Vulkan renderer. Look for two lines starting with
`Verified 3072 RGBA pixels`, one for each pair of renderers. Each activity
should finish its main function and close. The launch status alone does
not confirm the readbacks.

An `.apk` output selects packaging. The optional dotted `--app-id` defaults
to `local.rustv.sdl`. Write an ordinary native `fn main()` in a single file or
in a directory with `main.rv`. The helper adds the [SDL_main entry](../bindings/android/entry.rv)
to a temporary copy of the lowered application and links `libmain.so`
against the configured `libSDL3.so`. The [Android activity](../upstream/android-project/app/src/main/java/org/libsdl/app/SDLActivity.java)
and its Java helpers come from the bundled SDL snapshot. Packaging checks
the activity version, ABI, exported entry points, 16 KiB alignment and
signature. It needs no Gradle, Cargo or network access once the tools are
installed.

The palette sets `SDL_HINT_ANDROID_ALLOW_RECREATE_ACTIVITY` before
initializing video. Each new activity starts `SDL_main` again. It rebuilds
the window and renderer and reuses only the selected palette index in
the same process. Persist data separately if it must survive process death.
The packager adds an [activity handoff](../tools/ActivityHandoff.java)
to a temporary copy of the SDL 3.4.14 Java sources. When Android replaces
an activity, the old worker gets a quit request. It can finish a GPU
frame and clean up before the UI thread tears down SDL. A replacement
that arrives early waits for that worker without blocking the UI thread.
Only the most recent replacement can start a new session. A worker that
finishes normally can close only its own activity.

To check the result in an emulator, change the card, press Home and
open the app again. The same color should appear without a tap. Change
the display density and restore it. Check that the card stays selected
and the next tap advances exactly one color.

The [manifest](../bindings/android/AndroidManifest.xml) targets API 35,
supports API 21 and above for the offline sample, and requests no permissions. The debug key
at `BUILD/.rustv-android/debug.p12` is local to the build directory.
Reuse that directory for in-place updates. Keep the key and APK out of
version control. Use a separate application ID when testing independent
builds side by side.

## Run native Android tests

The same build also supports Android shell programs. A native process
started by `adb shell` has no Java environment or Activity. Use absolute
paths for writable files. Activity lookups, packaged assets and content
URIs are unavailable in this mode. The [shell test](../tests/android_shell.rv)
checks these calls on the main thread and a worker. The [file test](../tests/asyncio.rv)
runs asynchronous reads, writes, closes and queue destruction.

```sh
out=build/phone-client
python3 tools/client.py "$out" tests/android_shell.rv -O -o "$out/shell-test"
python3 tools/client.py "$out" tests/asyncio.rv -O -o "$out/async-test"
adb -s SERIAL shell mkdir -p /data/local/tmp/rustv-sdl
adb -s SERIAL push "$out/libSDL3.so" "$out/shell-test" "$out/async-test" /data/local/tmp/rustv-sdl/
adb -s SERIAL shell 'cd /data/local/tmp/rustv-sdl && chmod 700 shell-test async-test && export LD_LIBRARY_PATH=$PWD && ./shell-test && ./async-test'
```

## Package a linked Android game

The [RustV packager](../bindings/android/package.rv) also accepts a
ready-made `libmain.so` exporting `SDL_main`. This lets an engine use
its own entry point and renderer. Supply the same SDL source and
configured build directory that produced the game's shared library.

```sh
"$RUSTV_COMPILER" project lower bindings/android/package.rv > build/package.rs
"$RUSTV_NATIVE_RUSTC" --edition=2024 build/package.rs -o build/package
build/package . build/phone-client path/to/libmain.so build/demo.apk local.rustv.demo \
    'My game' sensorLandscape 1.0 1
```

The trailing arguments are a group. Set the label, orientation, version
name and positive version code together. Choose `portrait`, `landscape`,
`sensorPortrait`, `sensorLandscape` or `unspecified`. Add `--internet`
after the version code for a networked game. Omitting the group uses
the offline sample settings. The packager needs a JDK including `jar`,
the command-line tools listed above, and `libSDL3.so` from the selected
build. It verifies the entry points and 16 KiB load alignment, includes
the license files, checks the signed APK and then replaces the output.
The SDLActivity Java bridge runs the game's RustV native library.

The [minimum SDK](https://developer.android.com/ndk/guides/sdk-versions)
is the higher of the two native libraries' NDK targets. For example, a
game linked for API 22 with an API 21 SDL library requires API 22. Keep
the [Android ABI note](https://android.googlesource.com/platform/ndk.git/+/e1eaa981b5d6561db1d99acba7068a4c5fdacd41/parse_elfnote.py)
in both files. The packager requires one `.note.android.ident` section
per library, accepts 64-bit Android targets from API 21 through the
selected platform (35) and verifies the signed APK's declared minimum.

For an activity test that binds an HTTP fixture to `127.0.0.1`, use a
separate application ID ending in `.test` and the flag `--test-loopback`.
This grants Internet permission and packages a [network policy](https://developer.android.com/privacy-and-security/security-config)
that permits plain HTTP only to `127.0.0.1`. It leaves certificate validation
unchanged. The test APK requires Android 7 (API 24) or newer. Use fake
data and ephemeral ports for local tests. Omit the flag for normal apps.

## Use the library in Cargo

From a client directory, the [Cargo helper](../tools/cargo.sh) can build the
library, generate the configuration and pass it to Cargo in one step.

```sh
export RUSTV_COMPILER=/absolute/path/to/rustv1
export RUSTV_SDL_DIRECT=1
/absolute/path/to/RustV-SDL/tools/cargo.sh test --locked --lib
RUSTV_SDL_BINDINGS=1 /absolute/path/to/RustV-SDL/tools/cargo.sh clippy --locked --lib -- -D warnings
```

Put `clippy` first when linting. The helper passes the link configuration
and selected bindings to Clippy's own Cargo process. This keeps the
direct build active during linting too.

The helper defaults to the Linux x86-64 host and the `engine` profile.
Select a target using Cargo's `--target` or `CARGO_BUILD_TARGET`, one per
invocation. Set `RUSTV_SDL_PROFILE=full` for the full driver set. Select
a cache with `RUSTV_SDL_TARGET_DIR`. Set `RUSTV_SDL_DIRECT_DIR` to reuse an
existing matching direct build directory. With `RUSTV_SDL_DIRECT=0` or
the variable unset, the helper uses the upstream CMake integration.
Use `RUSTV_SDL_VARIADIC=SYSV` if you need to select the stable System V
entry points on Linux x86-64. With `--target aarch64-unknown-linux-gnu` the
helper selects [Linux ARM64](linux-arm64.md) and its AAPCS64 entry points.
Use `--target riscv64gc-unknown-linux-gnu` for [Linux RISC-V](linux-riscv64.md).

On Linux, `tools/cargo.sh` and `tools/client.py` use the same exclusive
lock on the build directory. This keeps two invocations of Ninja from
writing the same intermediate archive. Install `flock` from util-linux for
the direct Cargo path. The Cargo helper unlocks before calling Cargo, so
a running game leaves the build directory available. Keep a separate
directory per target, profile and toolchain. If you invoke CMake directly,
let the helpers finish before changing a shared build. Run
`python3 tests/build_lock.py` to check the lock and failure handling.

For a project locked to `sdl3-sys 0.6.8+SDL-3.4.14`, add
`RUSTV_SDL_BINDINGS=1` to the direct invocation. The helper lowers
`bindings/native` and passes a second configuration, `rustv-bindings.toml`.
This [paths override](https://doc.rust-lang.org/cargo/reference/overriding-dependencies.html#paths-overrides)
selects the generated package for this command. It preserves Cargo's
dependency graph, selected features and lockfile. Cargo still resolves
the original registry dependencies. If your tool reads Cargo package IDs
after the build, use `cargo --config /path/to/rustv-bindings.toml metadata`
to see the same local binding. Omit the option to keep the project's
regular binding declarations.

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
