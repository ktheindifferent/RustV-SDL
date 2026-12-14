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

if(NOT rv_browser OR NOT rv_web_services)
    return()
endif()

# The two supported profiles use the same platform ABI. Device drivers
# affect the implementation even for some otherwise generic entry points.
rustv_config_matches(rv_web_common SDL_HAPTIC_DUMMY SDL_JOYSTICK_EMSCRIPTEN
    SDL_LOADSO_DLOPEN SDL_FSOPS_POSIX SDL_CAMERA_DRIVER_DUMMY SDL_TIME_UNIX
    SDL_TIMER_UNIX SDL_VIDEO_DRIVER_OFFSCREEN SDL_VIDEO_RENDER_OGL_ES2 SDL_TRAY_DUMMY
    !SDL_VIDEO_VULKAN !SDL_VIDEO_OPENGL !SDL_GPU_VULKAN !SDL_RENDER_DISABLED
    !SDL_JOYSTICK_DISABLED !SDL_EVENTS_DISABLED !SDL_FILESYSTEM_DISABLED
    !SDL_LOADSO_DISABLED !SDL_LIBC_DISABLED !SDL_TIMER_DISABLED !SDL_USE_LIBICONV
    !SDL_VIDEO_RENDER_GPU !SDL_VIDEO_RENDER_VULKAN !SDL_VIDEO_RENDER_OGL)
rustv_config_matches(rv_web_minimal SDL_CAMERA_DISABLED SDL_HAPTIC_DISABLED
    SDL_HIDAPI_DISABLED SDL_POWER_DISABLED SDL_SENSOR_DISABLED SDL_DIALOG_DISABLED
    !SDL_JOYSTICK_VIRTUAL SDL_SENSOR_DUMMY SDL_DIALOG_DUMMY !SDL_CAMERA_DRIVER_EMSCRIPTEN
    !SDL_POWER_EMSCRIPTEN !SDL_SENSOR_EMSCRIPTEN)
rustv_config_matches(rv_web_devices !SDL_CAMERA_DISABLED !SDL_HAPTIC_DISABLED
    !SDL_HIDAPI_DISABLED !SDL_POWER_DISABLED !SDL_SENSOR_DISABLED !SDL_DIALOG_DISABLED
    SDL_JOYSTICK_VIRTUAL SDL_CAMERA_DRIVER_EMSCRIPTEN SDL_SENSOR_EMSCRIPTEN
    SDL_POWER_EMSCRIPTEN !SDL_SENSOR_DUMMY !SDL_DIALOG_DUMMY)
rustv_config_matches(rv_web_asserts SDL_DEFAULT_ASSERT_LEVEL:1)
if(CMAKE_BUILD_TYPE MATCHES "^(Release|RelWithDebInfo|MinSizeRel)$")
    rustv_config_matches(rv_web_auto !SDL_DEFAULT_ASSERT_LEVEL_CONFIGURED)
endif()
if(NOT rv_web_common OR NOT (rv_web_minimal OR rv_web_devices)
   OR NOT (rv_web_asserts OR rv_web_auto))
    return()
endif()

# The C overlay and its upstream source were checked together. Drop each
# overlay only after its RustV replacement has been selected.
function(rustv_web_overlay name relative)
    set(output "${rustv_gen}/${name}.c")
    if(NOT output IN_LIST rustv_overlays)
        message(FATAL_ERROR "Missing RustV overlay for ${relative}")
    endif()
    list(REMOVE_ITEM rustv_overlays "${output}")
    set(rustv_overlays ${rustv_overlays} PARENT_SCOPE)
endfunction()

include("${rustv_port}/cmake/WebInactive.cmake")
set(rv_web_flags)
set(rustv_web_runtime_keepalive
    CallSDLEmscriptenMainFunction Emscripten_HandleLockKeysCheck
    Emscripten_HandleMouseButtonUpGlobal Emscripten_HandlePointerEnter
    Emscripten_HandlePointerGeneric Emscripten_HandlePointerLeave
    Emscripten_SendDragCompleteEvent Emscripten_SendDragEvent
    Emscripten_SendDragFileEvent Emscripten_SendDragTextEvent
    Emscripten_SendSystemThemeChangedEvent SDL_calloc SDL_free SDL_malloc
    SDL_realloc requestFullscreenThroughSDL)
if(rv_web_devices)
    list(APPEND rv_web_flags --cfg rv_web_devices)
    list(APPEND rustv_web_runtime_keepalive SDLEmscriptenCameraPermissionOutcome
        SDLEmscriptenThreadIterate)
endif()
list(JOIN rustv_web_runtime_keepalive "," rustv_web_runtime_keepalive)

# Keep the packed-arguments entry points in a separate object. See web_args.rv.
rustv_target_object(web_args web_args)
list(APPEND rustv_platform_object "${rustv_web_args_object}")
rustv_web_group(WebRuntime web_runtime -Clink-dead-code=on ${rv_web_flags})
if(rustv_overlays)
    message(FATAL_ERROR "Unported Emscripten overlays: ${rustv_overlays}")
endif()
list(REMOVE_ITEM rustv_adapters "${rustv_port}/adapter/rv_linux.c")
foreach(library SDL3-static SDL3-shared)
    if(TARGET ${library})
        set_property(TARGET ${library} PROPERTY LINKER_LANGUAGE C)
    endif()
endforeach()
message(STATUS "RustV-SDL: using the complete single-threaded Emscripten runtime")
