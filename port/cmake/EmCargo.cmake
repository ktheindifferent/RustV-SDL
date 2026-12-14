# Extend the active Emscripten SDK toolchain for an sdl3-sys build. Keep
# its platform flags, sysroot and linker, and apply the same SDL overlay.
if(DEFINED ENV{EMSDK})
    set(rv_emscripten "$ENV{EMSDK}/upstream/emscripten")
else()
    find_program(rv_emcc NAMES emcc REQUIRED)
    get_filename_component(rv_emscripten "${rv_emcc}" DIRECTORY)
endif()
include("${rv_emscripten}/cmake/Modules/Platform/Emscripten.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/Cargo.cmake")
