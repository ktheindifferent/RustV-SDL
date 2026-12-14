# Emscripten uses direct entry points. Linux and Win64 use SDL's dynapi.
if(NOT rustv_library_target AND (NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_CROSSCOMPILING))
    return()
endif()

find_program(RUSTV_NATIVE_RUSTC NAMES rustc REQUIRED)
get_filename_component(rv_compiler_dir "${RUSTV_COMPILER}" DIRECTORY)
set(native_deps "${RUSTV_COMPILER}" "${RUSTV_NATIVE_RUSTC}")
if(EXISTS "${rv_compiler_dir}/rustv-import")
    list(APPEND native_deps "${rv_compiler_dir}/rustv-import")
endif()
set(native_source "${rustv_port}/adapter")
if(rustv_library_target)
    set(native_source "${rustv_gen}/target-modules")
    set(native_modules)
    set(entries abi api_names atomic hashtable identifiers lists memory sort standard
        math math_layout software software_layout)
    if(rustv_library_target STREQUAL "wasm32-unknown-emscripten")
        list(APPEND entries web_args)
        set(driver_roots web_threads web_services web_runtime)
    elseif(rustv_library_target STREQUAL "x86_64-pc-windows-gnu")
        list(APPEND entries win_args varargs)
        set(driver_roots dynamic win_runtime)
    endif()
    foreach(entry IN LISTS driver_roots)
        list(APPEND entries "${entry}" "${entry}_layout")
        set(manifest "${rustv_port}/adapter/${entry}.rv")
        file(STRINGS "${manifest}" children REGEX "^mod (SDL_|RustV_|web_|win_|controller_type)")
        foreach(line IN LISTS children)
            string(REGEX REPLACE "^mod ([A-Za-z0-9_]+).*" "\\1" child "${line}")
            list(APPEND entries "${child}")
        endforeach()
    endforeach()
    file(STRINGS "${rustv_port}/cmake/SoftwareSources.cmake" adapters REGEX "^rustv_software_adapter")
    foreach(line IN LISTS adapters)
        string(REGEX REPLACE "^rustv_software_adapter\\(([a-z0-9_]+) .*" "\\1" name "${line}")
        list(APPEND entries "${name}")
    endforeach()
    file(STRINGS "${rustv_port}/adapter/math.rv" math_modules REGEX "^mod [eks]_[a-z0-9_]+;")
    foreach(line IN LISTS math_modules)
        string(REGEX REPLACE "^mod ([a-z0-9_]+).*" "\\1" name "${line}")
        list(APPEND entries "${name}")
    endforeach()
    foreach(name IN LISTS entries)
        configure_file("${rustv_port}/adapter/${name}.rv" "${native_source}/${name}.rv" COPYONLY)
        list(APPEND native_modules "${native_source}/${name}.rv")
    endforeach()
else()
    file(GLOB native_modules CONFIGURE_DEPENDS "${native_source}/*.rv")
endif()
set(native_tree "${rustv_gen}/native")
set(rustv_native_object "${rustv_gen}/rustv_native.o")
add_custom_command(OUTPUT "${rustv_native_object}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${rustv_gen}"
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${native_tree}"
    COMMAND "${RUSTV_COMPILER}" project emit "${native_source}"
            -o "${native_tree}" --modules-only
    COMMAND "${RUSTV_NATIVE_RUSTC}" ${rustv_backend_flags} --edition=2024 --crate-name rustv_sdl_native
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
