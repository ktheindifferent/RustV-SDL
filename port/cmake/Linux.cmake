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
if(NOT SDL_VIDEO_DRIVER_X11)
    list(APPEND platform_flags --cfg rv_no_x11)
endif()
if(SDL_VIDEO_DRIVER_WAYLAND)
    list(APPEND platform_flags --cfg rv_wayland)
endif()
if(HAVE_DBUS_DBUS_H)
    list(APPEND platform_flags --cfg rv_dbus)
endif()

# Keep the backend table in step with SDL's configure-time choices.
if(SDL_FSOPS_POSIX)
    list(APPEND platform_flags --cfg rv_fsops)
endif()
if(HAVE_PPOLL)
    list(APPEND platform_flags --cfg rv_ppoll)
endif()
if(SDL_INPUT_LINUXEV)
    list(APPEND platform_flags --cfg rv_linuxinput)
    if(SDL_VIDEO_DRIVER_DUMMY)
        list(APPEND platform_flags --cfg rv_dummy_video)
    endif()
endif()
if(SDL_AUDIO_DRIVER_DUMMY)
    list(APPEND platform_flags --cfg rv_dummy_audio)
endif()
if(SDL_AUDIO_DRIVER_DISK)
    list(APPEND platform_flags --cfg rv_disk_audio)
endif()
if(SDL_AUDIO_DRIVER_ALSA AND SDL_AUDIO_DRIVER_PIPEWIRE AND SDL_AUDIO_DRIVER_PULSEAUDIO
   AND SDL_AUDIO_DRIVER_SNDIO AND SDL_AUDIO_DRIVER_DISK AND SDL_AUDIO_DRIVER_DUMMY
   AND NOT SDL_AUDIO_DRIVER_JACK AND NOT SDL_AUDIO_DRIVER_OSS)
    list(APPEND platform_flags --cfg rv_desktop_audio)
endif()
if(SDL_SENSOR_DUMMY)
    list(APPEND platform_flags --cfg rv_dummy_sensor)
endif()
if(HAVE_FRIBIDI_H AND SDL_FRIBIDI_DYNAMIC)
    list(APPEND platform_flags --cfg rv_fribidi)
endif()
if(HAVE_LIBTHAI_H AND SDL_LIBTHAI_DYNAMIC)
    list(APPEND platform_flags --cfg rv_libthai)
endif()
if(HAVE_POSIX_SPAWN_FILE_ACTIONS_ADDCHDIR_NP)
    list(APPEND platform_flags --cfg rv_process)
endif()
if(HAVE_SEM_TIMEDWAIT)
    list(APPEND platform_flags --cfg rv_timed_sem)
endif()

function(rustv_linux_source relative sha256)
    if(ARGC GREATER 2 AND NOT ARGV2 IN_LIST platform_flags)
        return()
    endif()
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
# SDL declares its own CMake policy version. Give Ninja consistent absolute
# dependency paths for both standalone builds and CMake subprojects.
if(POLICY CMP0116)
    cmake_policy(SET CMP0116 NEW)
endif()
function(rustv_linux_object unit entry)
    set(crate "rustv_sdl_${unit}")
    set(object "${rustv_gen}/rustv_${unit}.o")
    set(archive "${rustv_gen}/${unit}.a")
    add_custom_command(OUTPUT "${object}"
        BYPRODUCTS "${archive}" "${archive}.inputs"
        DEPFILE "${object}.d"
        COMMAND "${CMAKE_COMMAND}" -E chdir "${native_tree}" "${RUSTV_NATIVE_RUSTC}" --edition=2024 --crate-name "${crate}"
                --crate-type=staticlib -Ccodegen-units=1 -Cpanic=abort -Copt-level=2
                -Clto=fat -Crelocation-model=pic ${ARGN}
                "--emit=link,dep-info=${archive}.inputs" -o "${archive}" "${entry}.rs"
        COMMAND "${CMAKE_COMMAND}" "-DINFO=${archive}.inputs" "-DSOURCE=${rustv_port}/adapter"
                "-DOBJECT=${object}" "-DDEPFILE=${object}.d"
                -P "${rustv_port}/cmake/Inputs.cmake"
        COMMAND "${CMAKE_COMMAND}" "-DAR=${CMAKE_AR}" "-DUNIT=${crate}"
                "-DARCHIVE=${archive}" "-DOBJECT=${object}"
                -P "${rustv_port}/cmake/Extract.cmake"
        DEPENDS rustv_sdl_native ${native_deps} "${rustv_port}/adapter/${entry}.rv"
                "${CMAKE_CURRENT_FUNCTION_LIST_FILE}" "${rustv_port}/cmake/Inputs.cmake"
                "${rustv_port}/cmake/Extract.cmake"
        COMMENT "Compiling RustV-SDL ${unit}" VERBATIM)
    set_source_files_properties("${object}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
    add_custom_target("${crate}" DEPENDS "${object}")
    add_dependencies("${crate}" rustv_sdl_native)
    add_dependencies(rustv_sdl_kernels "${crate}")
    set("rustv_${unit}_object" "${object}" PARENT_SCOPE)
endfunction()

rustv_linux_object(platform drivers ${platform_flags})
message(STATUS "RustV-SDL Linux drivers enabled ${platform_flags}")

# Match the upstream link topology. The static library embeds these
# routines while the shared library pulls them from the fallback archive.
include("${rustv_port}/cmake/MathSources.cmake")
rustv_linux_object(math math)
if(TARGET SDL_uclibc)
    set_property(TARGET SDL_uclibc PROPERTY LINKER_LANGUAGE C)
    target_sources(SDL_uclibc PRIVATE "${rustv_math_object}")
    add_dependencies(SDL_uclibc rustv_sdl_math)
endif()
if(TARGET SDL3-static)
    target_sources(SDL3-static PRIVATE "${rustv_math_object}")
endif()

include("${rustv_port}/cmake/Desktop.cmake")
