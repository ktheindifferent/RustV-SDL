# RustV code is lowered on the host even when the library runs elsewhere.
set(rustv_library_command "${RUSTV_COMPILER}" build-lib)
set(rustv_library_deps "${RUSTV_COMPILER}")
set(rustv_backend_flags)
set(rustv_library_target)
if(rustv_direct_target)
    set(rustv_library_target "${rustv_direct_target}")
elseif(EMSCRIPTEN OR CMAKE_SYSTEM_NAME MATCHES "^[Ee]mscripten$")
    set(rustv_library_target wasm32-unknown-emscripten)
elseif(CMAKE_CROSSCOMPILING AND ANDROID AND CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a")
    set(rustv_library_target aarch64-linux-android)
elseif(CMAKE_CROSSCOMPILING AND ANDROID AND CMAKE_ANDROID_ARCH_ABI STREQUAL "x86_64")
    set(rustv_library_target x86_64-linux-android)
elseif(CMAKE_CROSSCOMPILING AND MINGW AND CMAKE_SIZEOF_VOID_P EQUAL 8
       AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
    set(rustv_library_target x86_64-pc-windows-gnu)
endif()
if(NOT rustv_library_target)
    return()
endif()
if(NOT CMAKE_HOST_UNIX)
    message(FATAL_ERROR "The RustV-SDL cross toolchain needs a Unix build host.")
endif()

find_program(RUSTV_NATIVE_RUSTC NAMES rustc REQUIRED)
list(APPEND rustv_backend_flags "--target=${rustv_library_target}")
execute_process(COMMAND "${RUSTV_NATIVE_RUSTC}" ${rustv_backend_flags} --print target-libdir
    COMMAND_ERROR_IS_FATAL ANY OUTPUT_VARIABLE target_libs OUTPUT_STRIP_TRAILING_WHITESPACE)
file(GLOB core_lib "${target_libs}/libcore-*.rlib")
if(NOT core_lib)
    message(FATAL_ERROR "Install ${rustv_library_target} for ${RUSTV_NATIVE_RUSTC}.")
endif()

# The regular development driver uses a sibling backend if present, or
# rustc on PATH. Give the library step its own directory with the host
# driver and the target-specific rustc launcher. The user's SDK, PATH and
# the compiler used by other CMake targets are unchanged.
set(cross_tools "${rustv_gen}/cross")
file(MAKE_DIRECTORY "${cross_tools}/bin")
execute_process(COMMAND "${RUSTV_COMPILER}" --help
    OUTPUT_VARIABLE rv_help ERROR_VARIABLE rv_help_err COMMAND_ERROR_IS_FATAL ANY)
if("${rv_help}${rv_help_err}" MATCHES "portable SDK")
    message(FATAL_ERROR "For build-lib use the regular RustV 0.1.0-dev core or Lantern SDK. The portable driver selects its own target pack.")
endif()
configure_file("${RUSTV_COMPILER}" "${cross_tools}/rustv1" COPYONLY
    FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
configure_file("${rustv_port}/cmake/CrossRustc.sh.in" "${cross_tools}/bin/rustc" COPYONLY
    FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
list(APPEND rustv_library_deps "${RUSTV_NATIVE_RUSTC}" "${cross_tools}/bin/rustc"
    "${cross_tools}/rustv1" "${CMAKE_CURRENT_LIST_FILE}" ${core_lib})
set(rustv_library_command "${CMAKE_COMMAND}" -E env "PATH=${cross_tools}/bin:$ENV{PATH}"
    "RUSTV_TARGET_RUSTC=${RUSTV_NATIVE_RUSTC}" "RUSTV_LIBRARY_TARGET=${rustv_library_target}"
    "${cross_tools}/rustv1" build-lib)
message(STATUS "RustV-SDL target ${rustv_library_target}")
