# Toolchain entry point for a *local* static sdl3-sys build. The RustV
# SDK has a separate loader and embeds a fingerprint in its binding.
get_filename_component(CMAKE_PROJECT_SDL3_INCLUDE
    "${CMAKE_CURRENT_LIST_DIR}/RustVSDL.cmake" ABSOLUTE)
if(NOT "$ENV{RUSTV_COMPILER}" STREQUAL "")
    set(RUSTV_COMPILER "$ENV{RUSTV_COMPILER}")
elseif(NOT "$ENV{RUSTV_SDK}" STREQUAL "")
    set(RUSTV_COMPILER "$ENV{RUSTV_SDK}/rustv1")
endif()
if(NOT "$ENV{RUSTV_NATIVE_RUSTC}" STREQUAL "")
    set(RUSTV_NATIVE_RUSTC "$ENV{RUSTV_NATIVE_RUSTC}")
endif()
set(SDL_X11_XTEST OFF CACHE BOOL "No XTest dependency for the Linux engine" FORCE)
set(SDL_SHARED OFF CACHE BOOL "Link RustV-SDL statically" FORCE)
set(SDL_STATIC ON CACHE BOOL "Build the RustV-SDL archive" FORCE)
set(RUSTV_SDL_CARGO_BUILD ON)
