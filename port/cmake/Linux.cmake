# These drivers use the Linux x86-64 glibc ABI. Other ABIs keep the
# portable RustV implementations and their original OS drivers.
if(NOT TARGET rustv_sdl_native OR NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$"
   OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR NOT SDL_LIBC OR NOT SDL_THREAD_PTHREAD
   OR NOT SDL_THREAD_PTHREAD_RECURSIVE_MUTEX OR NOT HAVE_SIGACTION OR NOT HAVE_ICONV
   OR NOT SDL_LOADSO_DLOPEN OR NOT SDL_PROCESS_POSIX OR NOT SDL_FILESYSTEM_UNIX
   OR NOT SDL_TIMER_UNIX)
    return()
endif()
include(CheckCSourceCompiles)
check_c_source_compiles("
    #include <features.h>
    #ifndef __GLIBC__
    #error Unsupported libc
    #endif
    int main(void) { return 0; }
" RUSTV_GLIBC)
if(NOT RUSTV_GLIBC)
    return()
endif()

# Only make calls to optional backends that the enclosing SDL build has enabled.
set(platform_flags)
if(SDL_VIDEO_DRIVER_WAYLAND)
    list(APPEND platform_flags --cfg rv_wayland)
endif()
if(HAVE_DBUS_DBUS_H)
    list(APPEND platform_flags --cfg rv_dbus)
endif()

function(rustv_linux_source relative sha256)
    set(input "${SDL3_SOURCE_DIR}/src/${relative}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${input}")
    file(SHA256 "${input}" actual)
    if(NOT actual STREQUAL sha256)
        message(FATAL_ERROR "Review the RustV port of ${relative} before updating SDL.")
    endif()
    set_source_files_properties("${input}" PROPERTIES HEADER_FILE_ONLY TRUE)
endfunction()
include("${rustv_port}/cmake/LinuxSources.cmake")

set_source_files_properties("${rustv_port}/adapter/rv_linux.c" PROPERTIES
    COMPILE_DEFINITIONS RUSTV_SDL_LINUX=1)

# Reuse the same lowering as abi.rv. Extract just the RustV compilation
# unit to avoid shipping a second copy of compiler intrinsics in libSDL3.
set(rustv_platform_object "${rustv_gen}/rustv_platform.o")
set(platform_archive "${rustv_gen}/platform.a")
add_custom_command(OUTPUT "${rustv_platform_object}"
    BYPRODUCTS "${platform_archive}"
    COMMAND "${RUSTV_NATIVE_RUSTC}" --edition=2024 --crate-name rustv_sdl_platform
            --crate-type=staticlib -Ccodegen-units=1 -Cpanic=abort -Copt-level=2
            -Clto=fat -Crelocation-model=pic ${platform_flags}
            -o "${platform_archive}" "${native_tree}/drivers.rs"
    COMMAND "${CMAKE_COMMAND}" "-DAR=${CMAKE_AR}" -DUNIT=rustv_sdl_platform
            "-DARCHIVE=${platform_archive}" "-DOBJECT=${rustv_platform_object}"
            -P "${rustv_port}/cmake/Extract.cmake"
    DEPENDS "${rustv_native_object}" "${CMAKE_CURRENT_LIST_FILE}"
            "${rustv_port}/cmake/LinuxSources.cmake" "${rustv_port}/cmake/Extract.cmake"
    COMMENT "Compiling RustV-SDL Linux drivers" VERBATIM)
set_source_files_properties("${rustv_platform_object}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
add_custom_target(rustv_sdl_platform DEPENDS "${rustv_platform_object}")
add_dependencies(rustv_sdl_platform rustv_sdl_native)
add_dependencies(rustv_sdl_kernels rustv_sdl_platform)
message(STATUS "RustV-SDL Linux drivers enabled ${platform_flags}")
