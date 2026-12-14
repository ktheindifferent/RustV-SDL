# Match the upstream link topology. The static library embeds these
# routines while the shared library pulls them from the fallback archive.
include("${rustv_port}/cmake/MathSources.cmake")
rustv_target_object(math math)
if(TARGET SDL_uclibc)
    set_property(TARGET SDL_uclibc PROPERTY LINKER_LANGUAGE C)
    target_sources(SDL_uclibc PRIVATE "${rustv_math_object}")
    add_dependencies(SDL_uclibc rustv_sdl_math)
endif()
if(TARGET SDL3-static)
    target_sources(SDL3-static PRIVATE "${rustv_math_object}")
endif()
