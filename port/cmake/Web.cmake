# Build only the drivers whose SDL structures and OS APIs match the
# target. Keep pthread and single-threaded Emscripten configurations apart.
if(NOT rustv_library_target STREQUAL "wasm32-unknown-emscripten")
    return()
endif()
include("${rustv_port}/cmake/Config.cmake")

macro(rustv_web_group name entry)
    include("${rustv_port}/cmake/${name}Sources.cmake")
    rustv_target_object("${entry}" "${entry}" ${ARGN})
    list(APPEND rustv_platform_object "${rustv_${entry}_object}")
endmacro()

rustv_config_matches(rv_browser SDL_THREADS_DISABLED !SDL_THREAD_PTHREAD)
if(rv_browser AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    rustv_web_group(WebThreads web_threads)
    rustv_config_matches(rv_web_services SDL_AUDIO_DRIVER_EMSCRIPTEN SDL_AUDIO_DRIVER_DISK
        SDL_AUDIO_DRIVER_DUMMY SDL_VIDEO_DRIVER_DUMMY SDL_VIDEO_DRIVER_EMSCRIPTEN
        SDL_FILESYSTEM_EMSCRIPTEN SDL_PROCESS_DUMMY !SDL_AUDIO_DISABLED !SDL_VIDEO_DISABLED
        SDL_VIDEO_OPENGL_ES2 !SDL_VIDEO_OPENGL_EGL)
    if(rv_web_services)
        set(rustv_web_services_keepalive Emscripten_force_free)
        # Emscripten would otherwise internalize the shared driver tables.
        rustv_web_group(WebServices web_services -Clink-dead-code=on)
    endif()
endif()
