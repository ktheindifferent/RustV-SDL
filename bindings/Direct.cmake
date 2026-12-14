# Lower the public SDL 3.4.14 declarations separately from the implementation.
# Both Cargo and the standalone native client use these sources.
set(package_dir "${rustv_gen}/sdl3-sys")
set(library_dir "${CMAKE_CURRENT_BINARY_DIR}")
file(GLOB_RECURSE bindings CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/native/*.rv")
set(emitted)
foreach(input IN LISTS bindings)
    file(RELATIVE_PATH module "${CMAKE_CURRENT_LIST_DIR}/native" "${input}")
    string(REGEX REPLACE "[.]rv$" ".rs" module "${module}")
    list(APPEND emitted "${package_dir}/src/${module}")
endforeach()
configure_file("${CMAKE_CURRENT_LIST_DIR}/Cargo.toml.in" "${package_dir}/Cargo.toml" COPYONLY)
configure_file("${CMAKE_CURRENT_LIST_DIR}/License.sdl3-sys.md"
               "${package_dir}/License.sdl3-sys.md" COPYONLY)
# Cargo requires a build script for 'links'. The direct build supplies the
# target-specific link information, so no script should ever be compiled.
file(GENERATE OUTPUT "${package_dir}/build.rs"
     CONTENT "compile_error!(\"Use the matching RustV-SDL links configuration.\");\n")
string(REPLACE "\\" "\\\\" path "${package_dir}")
string(REPLACE "\"" "\\\"" path "${path}")
file(GENERATE OUTPUT "${library_dir}/rustv-bindings.toml" CONTENT "paths = [\"${path}\"]\n")
add_custom_command(OUTPUT ${emitted}
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${package_dir}/src"
    COMMAND "${RUSTV_COMPILER}" project emit "${CMAKE_CURRENT_LIST_DIR}/native"
            -o "${package_dir}/src" --modules-only
    DEPENDS ${bindings} "${RUSTV_COMPILER}" "${rv_driver_dir}/rustv-import"
            "${CMAKE_CURRENT_LIST_FILE}"
    COMMENT "Lowering the RustV SDL3 bindings" VERBATIM)
add_custom_target(SDL3-bindings DEPENDS ${emitted})
add_dependencies(SDL3-cargo SDL3-bindings)

# Match Cargo's linkage. Static clients can move just the rlib. Dynamic
# clients also need the import library or shared object when linking.
set(rlib "${library_dir}/libsdl3_sys.rlib")
if(RUSTV_SDL_TARGET MATCHES "^(windows|android|android-x86_64)$")
    set(client_link dylib=SDL3)
    set(client_library ${outputs})
else()
    set(client_link static=SDL3)
    set(client_library "${archive}")
endif()
add_custom_command(OUTPUT "${rlib}"
    COMMAND "${RUSTV_NATIVE_RUSTC}" ${rustv_backend_flags} --edition=2024
            --crate-name sdl3_sys --crate-type=rlib --cfg "feature=\"assert-level-release\""
            -Copt-level=2 -L "native=${library_dir}" -l "${client_link}"
            "${package_dir}/src/lib.rs" -o "${rlib}"
    DEPENDS SDL3-bindings ${emitted} ${client_library} "${RUSTV_NATIVE_RUSTC}"
            "${CMAKE_CURRENT_LIST_FILE}"
    COMMENT "Compiling the standalone RustV SDL3 bindings" VERBATIM)
add_custom_target(SDL3-rustv ALL DEPENDS "${rlib}")
install(FILES "${rlib}" DESTINATION lib)
install(FILES "${package_dir}/License.sdl3-sys.md" DESTINATION share/licenses/RustV-SDL)
