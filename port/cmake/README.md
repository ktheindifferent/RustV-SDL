# Direct SDL build

[CMakeLists.txt](CMakeLists.txt) selects the target, driver set and RustV
sources. Files named `*Sources.cmake` list the inputs for individual
subsystems. Enable `RUSTV_SDL_BINDINGS` to build the client interface too.

Follow [Build SDL directly from RustV](../../docs/direct.md) for environment
variables, installation and a client build. Keep direct builds separate
from the reference SDL build used for comparisons.
