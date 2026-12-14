# Toolchain entry point for a local sdl3-sys build. The RustV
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
if(ANDROID)
    # Android loads libSDL3.so from the APK. Keep the static archive in
    # the build tree for member and binding verification.
    set(SDL_SHARED ON CACHE BOOL "Build Android's shared SDL library" FORCE)
    set(SDL_ASSERTIONS release CACHE STRING "Use the Android release ABI" FORCE)
else()
    set(SDL_SHARED OFF CACHE BOOL "Link RustV-SDL statically" FORCE)
endif()
set(SDL_STATIC ON CACHE BOOL "Build the RustV-SDL archive" FORCE)
set(RUSTV_SDL_CARGO_BUILD ON)
