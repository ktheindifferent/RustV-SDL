# Each RustV replacement is tied to an exact file in the SDL source tree.
function(rustv_target_source relative sha256)
    set(input "${SDL3_SOURCE_DIR}/src/${relative}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${input}")
    file(SHA256 "${input}" actual)
    if(NOT actual STREQUAL sha256)
        message(FATAL_ERROR "Review the RustV port of ${relative} before updating SDL.")
    endif()
    set_source_files_properties("${input}" PROPERTIES HEADER_FILE_ONLY TRUE)
endfunction()

# Reuse the same lowering as abi.rv. Extract just the RustV compilation
# unit to avoid shipping a second copy of compiler intrinsics in libSDL3.
# SDL declares its own CMake policy version. Give Ninja consistent absolute
# dependency paths for both standalone builds and CMake subprojects.
if(POLICY CMP0116)
    cmake_policy(SET CMP0116 NEW)
endif()
function(rustv_target_object unit entry)
    set(crate "rustv_sdl_${unit}")
    set(object "${rustv_gen}/rustv_${unit}.o")
    set(archive "${rustv_gen}/${unit}.a")
    set(export_flags)
    if(rustv_${unit}_keepalive)
        find_program(RUSTV_WASM_PYTHON NAMES python3 REQUIRED)
        set(exporter "${rustv_port}/cmake/wasm_exports.py")
        list(APPEND native_deps "${exporter}")
        set(export_flags "-DKEEPALIVE=${rustv_${unit}_keepalive}"
            "-DPYTHON=${RUSTV_WASM_PYTHON}" "-DEXPORTER=${exporter}")
    endif()
    add_custom_command(OUTPUT "${object}"
        BYPRODUCTS "${archive}" "${archive}.inputs"
        DEPFILE "${object}.d"
        COMMAND "${CMAKE_COMMAND}" -E chdir "${native_tree}" "${RUSTV_NATIVE_RUSTC}" ${rustv_backend_flags} --edition=2024 --crate-name "${crate}"
                --crate-type=staticlib -Ccodegen-units=1 -Cpanic=abort -Copt-level=2
                -Clto=fat -Crelocation-model=pic ${ARGN}
                "--emit=link,dep-info=${archive}.inputs" -o "${archive}" "${entry}.rs"
        COMMAND "${CMAKE_COMMAND}" "-DINFO=${archive}.inputs" "-DSOURCE=${rustv_port}/adapter"
                "-DOBJECT=${object}" "-DDEPFILE=${object}.d"
                -P "${rustv_port}/cmake/Inputs.cmake"
        COMMAND "${CMAKE_COMMAND}" "-DAR=${CMAKE_AR}" "-DUNIT=${crate}"
                "-DARCHIVE=${archive}" "-DOBJECT=${object}" ${export_flags}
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

# These adapters and their portable counterparts share one ABI. Keep the
# C fallbacks for configurations that do not select the native code.
function(rustv_software_adapter name sha256)
    set(file "${rustv_port}/adapter/${name}.c.in")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${file}")
    file(SHA256 "${file}" actual)
    if(NOT actual STREQUAL sha256)
        message(FATAL_ERROR "Check ${name}.rv against the updated ${name}.c.in.")
    endif()
endfunction()

# The C overlay and its upstream source were checked together. Drop each
# overlay only after its RustV replacement has been selected.
function(rustv_target_overlay name relative)
    set(output "${rustv_gen}/${name}.c")
    if(NOT output IN_LIST rustv_overlays)
        message(FATAL_ERROR "Missing RustV overlay for ${relative}")
    endif()
    list(REMOVE_ITEM rustv_overlays "${output}")
    set(rustv_overlays ${rustv_overlays} PARENT_SCOPE)
endfunction()

# The complete ports have no C or C++ implementation left to tell CMake
# which linker to use. Only the static RustV objects and platform resources
# remain. Apply this inside rustv_sdl_link after selecting all drivers.
macro(rustv_target_complete)
    if(rustv_overlays)
        message(FATAL_ERROR "Unported cross-target overlays: ${rustv_overlays}")
    endif()
    list(REMOVE_ITEM rustv_adapters "${rustv_port}/adapter/rv_linux.c")
    foreach(library SDL3-static SDL3-shared)
        if(TARGET ${library})
            set_property(TARGET ${library} PROPERTY LINKER_LANGUAGE C)
        endif()
    endforeach()
endmacro()
