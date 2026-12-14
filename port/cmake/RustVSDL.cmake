# Load from CMAKE_PROJECT_SDL3_INCLUDE to support both a standalone build
# and the SDK's pinned sdl3-src package without editing the original sources.
if(NOT PROJECT_NAME STREQUAL "SDL3")
    message(FATAL_ERROR "RustV-SDL must be included by project(SDL3)")
endif()
if(NOT PROJECT_VERSION STREQUAL "3.4.14")
    message(FATAL_ERROR "This RustV port expects SDL 3.4.14")
endif()
if(NOT RUSTV_COMPILER)
    find_program(RUSTV_COMPILER NAMES rustv1 REQUIRED)
endif()
get_filename_component(RUSTV_COMPILER "${RUSTV_COMPILER}" ABSOLUTE)
if(NOT EXISTS "${RUSTV_COMPILER}")
    message(FATAL_ERROR "Set RUSTV_COMPILER to the RustV development compiler")
endif()
get_filename_component(rustv_port "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
if(RUSTV_SDL_CARGO_BUILD)
    # The port lives outside the package Cargo tracks. Register the source
    # directories as well as the tools so edits and added modules rebuild.
    get_filename_component(rv_bin "${RUSTV_COMPILER}" DIRECTORY)
    foreach(rv_input IN ITEMS "${rustv_port}" "${RUSTV_COMPILER}" "${rv_bin}/rustv-import")
        execute_process(COMMAND "${CMAKE_COMMAND}" -E echo "cargo:rerun-if-changed=${rv_input}"
                        COMMAND_ERROR_IS_FATAL ANY)
    endforeach()
    foreach(rv_key IN ITEMS RUSTV_COMPILER RUSTV_SDK RUSTC RUSTV_NATIVE_RUSTC RUSTV_SDL_VARIADIC)
        execute_process(COMMAND "${CMAKE_COMMAND}" -E echo "cargo:rerun-if-env-changed=${rv_key}"
                        COMMAND_ERROR_IS_FATAL ANY)
    endforeach()
endif()

set(rustv_gen "${CMAKE_CURRENT_BINARY_DIR}/rustv")
set(rustv_header "${rustv_gen}/rustv_sdl.h")
set(rustv_archive "${rustv_gen}/rustv_sdl.a")
set(rustv_object "${rustv_gen}/rustv_sdl.o")
include("${rustv_port}/cmake/Cross.cmake")

# The adapter imports SDL's internal headers and the compiler's typed C header.
file(GLOB rustv_sources CONFIGURE_DEPENDS "${rustv_port}/src/*.rv")
file(GLOB rustv_adapters CONFIGURE_DEPENDS "${rustv_port}/adapter/*.c")
add_custom_command(OUTPUT "${rustv_header}" "${rustv_object}"
    BYPRODUCTS "${rustv_archive}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${rustv_gen}"
    COMMAND "${RUSTV_COMPILER}" emit-header ${rustv_sources} -o "${rustv_header}"
    COMMAND ${rustv_library_command} ${rustv_sources} -o "${rustv_archive}"
    COMMAND "${CMAKE_COMMAND}" "-DAR=${CMAKE_AR}" "-DARCHIVE=${rustv_archive}"
            "-DOBJECT=${rustv_object}" -P "${rustv_port}/cmake/Extract.cmake"
    DEPENDS ${rustv_library_deps} ${rustv_sources} "${rustv_port}/cmake/Extract.cmake"
    COMMENT "Compiling RustV-SDL" VERBATIM)
add_custom_target(rustv_sdl_kernels DEPENDS "${rustv_object}" "${rustv_header}")
set_source_files_properties("${rustv_object}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)

include("${rustv_port}/cmake/Overlay.cmake")
include("${rustv_port}/cmake/Native.cmake")

function(rustv_sdl_link)
    include("${rustv_port}/cmake/Target.cmake")
    include("${rustv_port}/cmake/Linux.cmake")
    include("${rustv_port}/cmake/Web.cmake")
    include("${rustv_port}/cmake/Windows.cmake")
    include("${rustv_port}/cmake/Android.cmake")
    if(ANDROID AND RUSTV_SDL_CARGO_BUILD AND NOT TARGET rustv_sdl_android_runtime)
        message(FATAL_ERROR "Unsupported Android configuration. Use arm64-v8a and the engine or full device set.")
    endif()
    if(TARGET rustv_sdl_platform OR rustv_library_target)
        include("${rustv_port}/cmake/Math.cmake")
    endif()
    if(rustv_library_target)
        include("${rustv_port}/cmake/SoftwareSources.cmake")
        rustv_target_object(software software)
        list(APPEND rustv_platform_object "${rustv_software_object}")
    endif()
    if(NOT TARGET rustv_sdl_software)
        file(GLOB fallback_sources CONFIGURE_DEPENDS "${rustv_port}/adapter/*.c.in")
        foreach(file IN LISTS fallback_sources)
            get_filename_component(name "${file}" NAME)
            string(REGEX REPLACE "\\.in$" "" name "${name}")
            set(output "${rustv_gen}/fallback/${name}")
            configure_file("${file}" "${output}" COPYONLY)
            set_source_files_properties("${output}" PROPERTIES INCLUDE_DIRECTORIES "${rustv_port}/adapter")
            list(APPEND rustv_adapters "${output}")
        endforeach()
    endif()
    set_source_files_properties("${SDL3_SOURCE_DIR}/src/video/SDL_rect.c"
        "${SDL3_SOURCE_DIR}/src/video/SDL_bmp.c"
        "${SDL3_SOURCE_DIR}/src/video/SDL_fillrect.c"
        "${SDL3_SOURCE_DIR}/src/video/SDL_blit.c"
        "${SDL3_SOURCE_DIR}/src/video/SDL_blit_auto.c"
        "${SDL3_SOURCE_DIR}/src/video/SDL_RLEaccel.c"
        "${SDL3_SOURCE_DIR}/src/video/SDL_stretch.c"
        "${SDL3_SOURCE_DIR}/src/video/SDL_yuv.c"
        "${SDL3_SOURCE_DIR}/src/render/SDL_yuv_sw.c"
        "${SDL3_SOURCE_DIR}/src/video/yuv2rgb/yuv_rgb_lsx.c"
        "${SDL3_SOURCE_DIR}/src/video/yuv2rgb/yuv_rgb_sse.c"
        "${SDL3_SOURCE_DIR}/src/video/yuv2rgb/yuv_rgb_std.c"
        "${SDL3_SOURCE_DIR}/src/video/SDL_blit_copy.c"
        "${SDL3_SOURCE_DIR}/src/video/SDL_blit_slow.c"
        "${SDL3_SOURCE_DIR}/src/video/SDL_blit_0.c"
        "${SDL3_SOURCE_DIR}/src/video/SDL_blit_1.c"
        "${SDL3_SOURCE_DIR}/src/video/SDL_blit_N.c"
        "${SDL3_SOURCE_DIR}/src/video/SDL_blit_A.c"
        "${SDL3_SOURCE_DIR}/src/render/software/SDL_triangle.c"
        "${SDL3_SOURCE_DIR}/src/render/software/SDL_drawpoint.c"
        "${SDL3_SOURCE_DIR}/src/render/software/SDL_drawline.c"
        "${SDL3_SOURCE_DIR}/src/render/software/SDL_blendpoint.c"
        "${SDL3_SOURCE_DIR}/src/render/software/SDL_blendline.c"
        "${SDL3_SOURCE_DIR}/src/render/software/SDL_blendfillrect.c"
        "${SDL3_SOURCE_DIR}/src/audio/SDL_mixer.c"
        "${SDL3_SOURCE_DIR}/src/audio/SDL_wave.c"
        "${SDL3_SOURCE_DIR}/src/audio/SDL_audiotypecvt.c"
        "${SDL3_SOURCE_DIR}/src/audio/SDL_audioresample.c"
        "${SDL3_SOURCE_DIR}/src/events/SDL_categories.c"
        "${SDL3_SOURCE_DIR}/src/time/SDL_time.c"
        "${SDL3_SOURCE_DIR}/src/stdlib/SDL_crc16.c"
        "${SDL3_SOURCE_DIR}/src/stdlib/SDL_crc32.c"
        "${SDL3_SOURCE_DIR}/src/stdlib/SDL_murmur3.c"
        "${SDL3_SOURCE_DIR}/src/stdlib/SDL_random.c"
        PROPERTIES HEADER_FILE_ONLY TRUE)
    foreach(library SDL3-static SDL3-shared)
        if(TARGET ${library})
            add_dependencies(${library} rustv_sdl_kernels)
            target_sources(${library} PRIVATE ${rustv_adapters} ${rustv_overlays} "${rustv_object}"
                           ${rustv_native_object} ${rustv_platform_object})
            target_include_directories(${library} PRIVATE "${rustv_gen}")
        endif()
    endforeach()
endfunction()
cmake_language(DEFER CALL rustv_sdl_link)
