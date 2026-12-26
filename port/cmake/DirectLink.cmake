# Always create a new archive. Reusing it after a device-profile change
# would leave disabled bindings and drivers in the output.
set(archive "${CMAKE_CURRENT_BINARY_DIR}/libSDL3.a")
list(LENGTH objects count)
# Expose the selected profile's exact archive members to SDK packagers.
# Derive this from the link inputs so a missing driver cannot silently pass
# by disappearing from both the static library and its Cargo binding.
set(members "")
foreach(object IN LISTS objects)
    get_filename_component(member "${object}" NAME)
    string(APPEND members "${member}\n")
endforeach()
set(member_list "${CMAKE_CURRENT_BINARY_DIR}/rustv-sdl.objects")
file(GENERATE OUTPUT "${member_list}" CONTENT "${members}")
add_custom_command(OUTPUT "${archive}"
    COMMAND "${CMAKE_COMMAND}" -E rm -f "${archive}.tmp"
    COMMAND "${CMAKE_AR}" rcs "${archive}.tmp" ${objects}
    COMMAND "${CMAKE_COMMAND}" -E rename "${archive}.tmp" "${archive}"
    DEPENDS ${objects} "${member_list}" "${CMAKE_CURRENT_LIST_FILE}"
    COMMENT "Archiving ${count} RustV objects" VERBATIM)
add_custom_target(SDL3-static ALL DEPENDS "${archive}")
install(FILES "${archive}" DESTINATION lib)
install(FILES "${member_list}" DESTINATION share/RustV-SDL)
install(FILES "${rustv_port}/LICENSE.txt" "${rustv_port}/LICENSE.rotate.txt"
              "${rustv_port}/LICENSE.yuv2rgb.txt" DESTINATION share/licenses/RustV-SDL)

# The application keeps its SDL bindings. Its Cargo invocation may opt
# into this exact library without building the upstream implementation.
function(rv_cargo_config library kind)
    if(rustv_direct_target)
        set(triple "${rustv_direct_target}")
    else()
        set(triple "${host_triple}")
    endif()
    set(imports)
    set(arguments)
    if(RUSTV_SDL_TARGET STREQUAL "windows")
        list(APPEND imports "${folder}/libSDL3.dll.a")
        list(APPEND arguments "-DIMPORT_GNU=${folder}/libSDL3.dll.a")
        if(rv_msvc_import)
            list(APPEND imports "${msvc}")
            list(APPEND arguments "-DIMPORT_MSVC=${msvc}")
        endif()
    endif()
    set(config "${CMAKE_CURRENT_BINARY_DIR}/rustv-sdl.toml")
    set(generator "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/DirectCargo.cmake")
    add_custom_command(OUTPUT "${config}"
        COMMAND "${CMAKE_COMMAND}" "-DLIBRARY=${library}" "-DKIND=${kind}"
                "-DCONFIG=${config}" "-DTRIPLE=${triple}" ${arguments} -P "${generator}"
        DEPENDS "${library}" ${imports} "${generator}" VERBATIM)
    add_custom_target(SDL3-cargo ALL DEPENDS "${config}")
endfunction()
if(RUSTV_SDL_TARGET MATCHES "^linux(-arm64|-riscv64)?$" OR RUSTV_SDL_TARGET STREQUAL "wasm")
    rv_cargo_config("${archive}" static)
endif()
if(RUSTV_SDL_TARGET STREQUAL "wasm")
    return()
endif()

# The maintained dispatch table names every public function. Include
# only its public names in the DLL definition and ELF version script.
set(dispatch "${rustv_port}/adapter/SDL_dynapi.rv")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${dispatch}")
file(STRINGS "${dispatch}" rows REGEX "^    (direct|variadic) [A-Za-z0-9_]+ =>")
set(exports SDL_DYNAPI_entry)
foreach(row IN LISTS rows)
    string(REGEX MATCH "^    (direct|variadic) ([A-Za-z0-9_]+) =>" entry "${row}")
    list(APPEND exports "${CMAKE_MATCH_2}")
endforeach()
list(REMOVE_DUPLICATES exports)
list(LENGTH exports export_count)
if(NOT export_count EQUAL 1271)
    message(FATAL_ERROR "Expected 1,271 SDL 3.4.14 public names, found ${export_count}")
endif()
list(SORT exports)

set(folder "${CMAKE_CURRENT_BINARY_DIR}")
if(RUSTV_SDL_TARGET STREQUAL "windows")
    list(JOIN exports "\n  " names)
    set(def "${rustv_gen}/SDL3.def")
    file(GENERATE OUTPUT "${def}" CONTENT "EXPORTS\n  ${names}\n")
    # RustV-SDL adaptation of SDL 3.4.14 src/core/windows/version.rc (Zlib).
    # Version.rc.in contains only resource data. No preprocessor or Windows
    # headers are needed. The static archive remains the six RustV objects.
    find_program(rv_windres NAMES x86_64-w64-mingw32-windres REQUIRED)
    configure_file(Version.rc.in "${rustv_gen}/version.rc" @ONLY)
    set(resource "${rustv_gen}/version.res")
    add_custom_command(OUTPUT "${resource}"
        COMMAND "${rv_windres}" --preprocessor=cat -J rc -O coff
            -i version.rc -o version.res
        WORKING_DIRECTORY "${rustv_gen}"
        DEPENDS "${rustv_gen}/version.rc" VERBATIM)
    set(outputs "${folder}/SDL3.dll" "${folder}/libSDL3.dll.a")
    add_custom_command(OUTPUT ${outputs}
        COMMAND "${rv_link}" -shared -static-libgcc -Wl,--no-undefined
            -o SDL3.dll -Wl,--out-implib,libSDL3.dll.a "${def}" ${objects} "${resource}"
            -lm -lkernel32 -luser32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32
            -lversion -luuid -ladvapi32 -lsetupapi -lshell32 -ldinput8
        DEPENDS ${objects} "${resource}" "${def}" "${CMAKE_CURRENT_LIST_FILE}" VERBATIM)
    install(FILES "${folder}/SDL3.dll" DESTINATION bin)
    install(FILES "${folder}/libSDL3.dll.a" DESTINATION lib)

    # MSVC clients share the DLL. Produce a native COFF import library from
    # the same export list instead of renaming a GNU archive.
    find_program(rv_msvc_import NAMES llvm-dlltool)
    if(rv_msvc_import)
        set(msvc "${folder}/SDL3.lib")
        add_custom_command(OUTPUT "${msvc}"
            COMMAND "${rv_msvc_import}" -m i386:x86-64 -D SDL3.dll -d "${def}" -l "${msvc}"
            DEPENDS "${def}" "${CMAKE_CURRENT_LIST_FILE}" VERBATIM)
        list(APPEND outputs "${msvc}")
        install(FILES "${msvc}" DESTINATION lib)
    else()
        message(STATUS "Install llvm-dlltool for the optional x64 MSVC import library.")
    endif()
    rv_cargo_config("${folder}/SDL3.dll" dylib)
else()
    list(JOIN exports ";\n    " names)
    set(map "${rustv_gen}/SDL3.sym")
    file(GENERATE OUTPUT "${map}" CONTENT
        "SDL3_0.0.0 {\n  global:\n    ${names};\n  local: *;\n};\n")
    set(link -shared -Wl,--no-undefined "-Wl,--version-script=${map}")
    if(RUSTV_SDL_TARGET MATCHES "^linux(-arm64|-riscv64)?$")
        # Protect relocation data after startup even on toolchains without
        # a distribution-wide RELRO default. Keep the stack non-executable.
        list(APPEND link -Wl,-z,relro,-z,now,-z,noexecstack)
        set(soname libSDL3.so.0)
        set(version "${soname}.${PROJECT_VERSION_MINOR}.${PROJECT_VERSION_PATCH}")
        set(outputs "${folder}/${version}" "${folder}/${soname}" "${folder}/libSDL3.so")
        add_custom_command(OUTPUT ${outputs}
            COMMAND "${rv_link}" ${link} "-Wl,-soname,${soname}" -o "${version}"
                ${objects} -pthread -ldl -lm
            COMMAND "${CMAKE_COMMAND}" -E create_symlink "${version}" "${soname}"
            COMMAND "${CMAKE_COMMAND}" -E create_symlink "${soname}" libSDL3.so
            DEPENDS ${objects} "${map}" "${CMAKE_CURRENT_LIST_FILE}" VERBATIM)
    else()
        set(outputs "${folder}/libSDL3.so")
        add_custom_command(OUTPUT ${outputs}
            COMMAND "${rv_link}" ${link} -Wl,-soname,libSDL3.so -Wl,--gc-sections
                -Wl,-z,max-page-size=16384,-z,common-page-size=16384 -o libSDL3.so
                ${objects} -lOpenSLES -ldl -llog -landroid -lGLESv1_CM -lGLESv2 -latomic -lm
            DEPENDS ${objects} "${map}" "${CMAKE_CURRENT_LIST_FILE}" VERBATIM)
        rv_cargo_config("${folder}/libSDL3.so" dylib)
    endif()
    install(FILES ${outputs} DESTINATION lib)
endif()
add_custom_target(SDL3-shared ALL DEPENDS ${outputs})

# A complete host SDK can inspect all three Linux outputs without executing
# target code. Source-only SDK bundles may leave out the project tests.
set(linux_check "${rustv_port}/../tests/linux_library.rv")
if(RUSTV_SDL_TARGET MATCHES "^linux(-arm64|-riscv64)?$" AND EXISTS "${linux_check}")
    if(NOT RUSTV_SDL_TEST_COMPILER)
        set(RUSTV_SDL_TEST_COMPILER "${RUSTV_COMPILER}")
    endif()
    add_custom_target(check-linux-library
        COMMAND "${RUSTV_SDL_TEST_COMPILER}" run "${linux_check}" -- "${folder}/${version}"
        DEPENDS SDL3-shared "${linux_check}" VERBATIM)
endif()
