# MinGW-w64 desktop profile. Keep upstream drivers when the target uses
# different calling conventions, renderers or controller interfaces.
if(NOT rustv_library_target STREQUAL "x86_64-pc-windows-gnu")
    return()
endif()
include("${rustv_port}/cmake/Config.cmake")
rustv_config_matches(rv_win64
    SDL_DEFAULT_ASSERT_LEVEL:1 !HAVE_LIBUSB !SDL_LIBUSB_DYNAMIC
    !SDL_AUDIO_DISABLED !SDL_EVENTS_DISABLED !SDL_VIDEO_DISABLED !SDL_JOYSTICK_DISABLED
    !SDL_THREADS_DISABLED !SDL_RENDER_DISABLED !SDL_GPU_DISABLED !SDL_LIBC_DISABLED
    !SDL_TIMER_DISABLED !SDL_LOADSO_DISABLED !SDL_FILESYSTEM_DISABLED
    SDL_AUDIO_DRIVER_DISK SDL_AUDIO_DRIVER_DSOUND SDL_AUDIO_DRIVER_DUMMY
    SDL_AUDIO_DRIVER_WASAPI SDL_JOYSTICK_DINPUT SDL_JOYSTICK_RAWINPUT
    SDL_JOYSTICK_WGI SDL_JOYSTICK_XINPUT !SDL_JOYSTICK_GAMEINPUT !HAVE_GAMEINPUT_H
    SDL_PROCESS_WINDOWS SDL_LOADSO_WINDOWS SDL_THREAD_WINDOWS
    SDL_THREAD_GENERIC_COND_SUFFIX SDL_THREAD_GENERIC_RWLOCK_SUFFIX
    SDL_TIME_WINDOWS SDL_TIMER_WINDOWS SDL_VIDEO_DRIVER_DUMMY
    SDL_VIDEO_DRIVER_OFFSCREEN SDL_VIDEO_DRIVER_WINDOWS SDL_VIDEO_RENDER_D3D
    SDL_VIDEO_RENDER_D3D11 SDL_VIDEO_RENDER_D3D12 SDL_VIDEO_RENDER_GPU
    SDL_VIDEO_RENDER_VULKAN SDL_VIDEO_RENDER_OGL SDL_VIDEO_RENDER_OGL_ES2
    SDL_VIDEO_OPENGL SDL_VIDEO_OPENGL_ES2 SDL_VIDEO_OPENGL_WGL SDL_VIDEO_OPENGL_EGL
    SDL_VIDEO_VULKAN SDL_GPU_D3D12 SDL_GPU_VULKAN SDL_FILESYSTEM_WINDOWS
    SDL_STORAGE_STEAM SDL_FSOPS_WINDOWS SDL_CAMERA_DRIVER_DUMMY
    HAVE_DDRAW_H HAVE_DSOUND_H HAVE_DINPUT_H HAVE_XINPUT_H
    HAVE_WINDOWS_GAMING_INPUT_H HAVE_DXGI_H HAVE_DXGI1_5_H HAVE_DXGI1_6_H
    HAVE_MMDEVICEAPI_H HAVE_TPCSHRD_H HAVE_ROAPI_H HAVE_SHELLSCALINGAPI_H)
rustv_config_matches(rv_win_minimal
    SDL_CAMERA_DISABLED SDL_HAPTIC_DISABLED SDL_HIDAPI_DISABLED SDL_POWER_DISABLED
    SDL_SENSOR_DISABLED SDL_DIALOG_DISABLED !SDL_JOYSTICK_VIRTUAL !SDL_JOYSTICK_HIDAPI
    SDL_HAPTIC_DUMMY SDL_SENSOR_DUMMY SDL_DIALOG_DUMMY SDL_TRAY_DUMMY)
rustv_config_matches(rv_win_devices
    !SDL_CAMERA_DISABLED !SDL_HAPTIC_DISABLED !SDL_HIDAPI_DISABLED !SDL_POWER_DISABLED
    !SDL_SENSOR_DISABLED !SDL_DIALOG_DISABLED SDL_JOYSTICK_VIRTUAL SDL_JOYSTICK_HIDAPI
    SDL_HAPTIC_DINPUT SDL_SENSOR_WINDOWS SDL_POWER_WINDOWS SDL_CAMERA_DRIVER_MEDIAFOUNDATION
    !SDL_HAPTIC_DUMMY !SDL_SENSOR_DUMMY !SDL_DIALOG_DUMMY !SDL_TRAY_DUMMY)
if(NOT rv_win64 OR NOT (rv_win_minimal OR rv_win_devices)
        OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR NOT MINGW)
    return()
endif()
set(rv_win_flags)
if(rv_win_devices)
    list(APPEND rv_win_flags --cfg rv_win_devices)
endif()

include("${rustv_port}/cmake/WindowsSources.cmake")
rustv_target_object(dynamic dynamic)
rustv_target_object(win_runtime win_runtime ${rv_win_flags})
list(APPEND rustv_platform_object "${rustv_dynamic_object}" "${rustv_win_runtime_object}")
rustv_target_complete()

# The SDL C declarations normally attach dllexport to the public functions.
# Rebuild the same export list from the pinned dispatch table. Do not expose
# the implementation slots, ABI adapters or backend intrinsics in the DLL.
if(TARGET SDL3-shared)
    file(STRINGS "${SDL3_SOURCE_DIR}/src/dynapi/SDL_dynapi_procs.h"
        procedures REGEX "^SDL_DYNAPI_PROC\\(")
    set(exports SDL_DYNAPI_entry)
    foreach(procedure IN LISTS procedures)
        if(NOT procedure MATCHES "^SDL_DYNAPI_PROC\\([^,]+, *([a-zA-Z_0-9]+),")
            message(FATAL_ERROR "Unrecognized SDL dispatch entry: ${procedure}")
        endif()
        list(APPEND exports "${CMAKE_MATCH_1}")
    endforeach()
    list(REMOVE_DUPLICATES exports)
    list(LENGTH exports count)
    if(NOT count EQUAL 1271)
        message(FATAL_ERROR "Expected 1271 Win64 SDL exports, found ${count}")
    endif()
    list(SORT exports)
    list(JOIN exports "\n  " names)
    set(definition "${rustv_gen}/SDL3.def")
    file(GENERATE OUTPUT "${definition}" CONTENT "EXPORTS\n  ${names}\n")
    target_sources(SDL3-shared PRIVATE "${definition}")
endif()
message(STATUS "RustV-SDL: using the complete Win64 desktop runtime")
