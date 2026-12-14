# 64-bit Android uses direct API calls and an NDK JNI activity.
if(NOT rustv_library_target MATCHES "^(aarch64|x86_64)-linux-android$")
    return()
endif()
include("${rustv_port}/cmake/Config.cmake")
rustv_config_matches(rv_android
    SDL_DEFAULT_ASSERT_LEVEL:1 HAVE_LIBC HAVE_SIGACTION HAVE_NANOSLEEP HAVE_CLOCK_GETTIME
    HAVE_PTHREAD_SETNAME_NP HAVE_SEM_TIMEDWAIT
    !SDL_AUDIO_DISABLED !SDL_EVENTS_DISABLED !SDL_VIDEO_DISABLED !SDL_JOYSTICK_DISABLED
    !SDL_THREADS_DISABLED !SDL_RENDER_DISABLED !SDL_GPU_DISABLED !SDL_LIBC_DISABLED
    !SDL_TIMER_DISABLED !SDL_LOADSO_DISABLED !SDL_FILESYSTEM_DISABLED
    SDL_AUDIO_DRIVER_OPENSLES SDL_AUDIO_DRIVER_AAUDIO SDL_AUDIO_DRIVER_DISK SDL_AUDIO_DRIVER_DUMMY
    SDL_JOYSTICK_ANDROID SDL_PROCESS_DUMMY SDL_LOADSO_DLOPEN SDL_THREAD_PTHREAD
    SDL_THREAD_PTHREAD_RECURSIVE_MUTEX SDL_TIME_UNIX SDL_TIMER_UNIX SDL_VIDEO_DRIVER_ANDROID
    SDL_VIDEO_DRIVER_DUMMY SDL_VIDEO_DRIVER_OFFSCREEN SDL_VIDEO_RENDER_GPU SDL_VIDEO_RENDER_VULKAN
    SDL_VIDEO_RENDER_OGL_ES2 SDL_VIDEO_OPENGL_ES SDL_VIDEO_OPENGL_ES2 SDL_VIDEO_OPENGL_EGL
    SDL_VIDEO_VULKAN SDL_GPU_VULKAN SDL_FILESYSTEM_ANDROID SDL_FSOPS_POSIX
    SDL_CAMERA_DRIVER_DUMMY SDL_TRAY_DUMMY)
rustv_config_matches(rv_android_minimal
    SDL_CAMERA_DISABLED SDL_HAPTIC_DISABLED SDL_HIDAPI_DISABLED SDL_POWER_DISABLED
    SDL_SENSOR_DISABLED SDL_DIALOG_DISABLED !SDL_JOYSTICK_HIDAPI !SDL_JOYSTICK_VIRTUAL
    SDL_HAPTIC_DUMMY SDL_SENSOR_DUMMY SDL_DIALOG_DUMMY)
rustv_config_matches(rv_android_devices
    !SDL_CAMERA_DISABLED !SDL_HAPTIC_DISABLED !SDL_HIDAPI_DISABLED !SDL_POWER_DISABLED
    !SDL_SENSOR_DISABLED !SDL_DIALOG_DISABLED SDL_JOYSTICK_HIDAPI SDL_JOYSTICK_VIRTUAL
    SDL_HAPTIC_ANDROID SDL_SENSOR_ANDROID SDL_POWER_ANDROID SDL_CAMERA_DRIVER_ANDROID
    !SDL_DIALOG_DUMMY)
if(NOT rv_android OR NOT (rv_android_minimal OR rv_android_devices)
        OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR NOT ANDROID_PLATFORM MATCHES "^(android-)?21$")
    return()
endif()

set(rv_android_flags)
if(rv_android_devices)
    list(APPEND rv_android_flags --cfg rv_android_devices)
endif()
include("${rustv_port}/cmake/AndroidSources.cmake")
rustv_target_object(android_args android_args)
rustv_target_object(android_runtime android_runtime ${rv_android_flags})
list(APPEND rustv_platform_object "${rustv_android_args_object}" "${rustv_android_runtime_object}")
rustv_target_complete()
# Keep SDL's original NDK linker driver. Selecting C on an Android project
# that enables C++ adds an implicit -lc++ even with the static STL selected.
foreach(library SDL3-static SDL3-shared)
    if(TARGET ${library})
        set_property(TARGET ${library} PROPERTY LINKER_LANGUAGE CXX)
    endif()
endforeach()
message(STATUS "RustV-SDL: using the complete Android ${CMAKE_ANDROID_ARCH_ABI} runtime")
