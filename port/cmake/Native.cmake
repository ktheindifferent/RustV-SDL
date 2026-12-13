# The desktop Linux build exposes SDL_*_REAL symbols to SDL's dynamic API.
# Android, WebAssembly and other targets have different platform ABIs.
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_CROSSCOMPILING)
    return()
endif()

find_program(RUSTV_NATIVE_RUSTC NAMES rustc REQUIRED)
get_filename_component(rv_compiler_dir "${RUSTV_COMPILER}" DIRECTORY)
set(native_deps "${RUSTV_COMPILER}" "${RUSTV_NATIVE_RUSTC}")
if(EXISTS "${rv_compiler_dir}/rustv-import")
    list(APPEND native_deps "${rv_compiler_dir}/rustv-import")
endif()
file(GLOB native_modules CONFIGURE_DEPENDS "${rustv_port}/adapter/*.rv")
set(native_tree "${rustv_gen}/native")
set(rustv_native_object "${rustv_gen}/rustv_native.o")
add_custom_command(OUTPUT "${rustv_native_object}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${rustv_gen}"
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${native_tree}"
    COMMAND "${RUSTV_COMPILER}" project emit "${rustv_port}/adapter"
            -o "${native_tree}" --modules-only
    COMMAND "${RUSTV_NATIVE_RUSTC}" --edition=2024 --crate-name rustv_sdl_native
            --crate-type=lib -Ccodegen-units=1 -Cpanic=abort -Copt-level=3
            -Crelocation-model=pic "--emit=obj=${rustv_native_object}" "${native_tree}/abi.rs"
    DEPENDS ${native_modules} ${native_deps} "${CMAKE_CURRENT_LIST_FILE}"
    COMMENT "Compiling RustV-SDL native ABI modules" VERBATIM)
set_source_files_properties("${rustv_native_object}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
add_custom_target(rustv_sdl_native DEPENDS "${rustv_native_object}")
add_dependencies(rustv_sdl_kernels rustv_sdl_native)

# Exclude the entire original translation units. Their symbols come from
# the native RustV object in both the static and shared builds.
set_source_files_properties(
    "${SDL3_SOURCE_DIR}/src/atomic/SDL_atomic.c"
    "${SDL3_SOURCE_DIR}/src/atomic/SDL_spinlock.c"
    "${SDL3_SOURCE_DIR}/src/SDL_guid.c"
    "${SDL3_SOURCE_DIR}/src/SDL_hashtable.c"
    "${SDL3_SOURCE_DIR}/src/SDL_list.c"
    "${SDL3_SOURCE_DIR}/src/stdlib/SDL_memcpy.c"
    "${SDL3_SOURCE_DIR}/src/stdlib/SDL_memmove.c"
    "${SDL3_SOURCE_DIR}/src/stdlib/SDL_memset.c"
    "${SDL3_SOURCE_DIR}/src/stdlib/SDL_qsort.c"
    "${SDL3_SOURCE_DIR}/src/stdlib/SDL_stdlib.c"
    "${SDL3_SOURCE_DIR}/src/stdlib/SDL_strtokr.c"
    PROPERTIES HEADER_FILE_ONLY TRUE)
