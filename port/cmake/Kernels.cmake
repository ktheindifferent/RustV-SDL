# Build the portable RustV kernels once for the requested target.
set(rustv_gen "${CMAKE_CURRENT_BINARY_DIR}/rustv")
set(rustv_header "${rustv_gen}/rustv_sdl.h")
set(rustv_archive "${rustv_gen}/rustv_sdl.a")
set(rustv_object "${rustv_gen}/rustv_sdl.o")
include("${rustv_port}/cmake/Cross.cmake")

file(GLOB rustv_sources CONFIGURE_DEPENDS "${rustv_port}/src/*.rv")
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
