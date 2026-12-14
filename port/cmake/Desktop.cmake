# Drivers share structures whose layout depends on the enabled backends.
# Select matching RustV implementations together. Other SDL configurations
# keep their configure-time choices, including their exact library sonames.
file(STRINGS "${SDL3_BINARY_DIR}/CMakeFiles/SDL_build_config.h.intermediate" rv_config
     REGEX "^#define (SDL_|HAVE_)")
function(rustv_config_matches result)
    foreach(key IN LISTS ARGN)
        if(key MATCHES "^!(.*)")
            set(pattern "^#define ${CMAKE_MATCH_1} ")
            foreach(line IN LISTS rv_config)
                if(line MATCHES "${pattern}")
                    set(${result} FALSE PARENT_SCOPE)
                    return()
                endif()
            endforeach()
        else()
            if(key MATCHES "^([^=]+)=(.*)")
                set(line "#define ${CMAKE_MATCH_1} \"${CMAKE_MATCH_2}\"")
            elseif(key MATCHES "^([^:]+):([0-9]+)$")
                set(line "#define ${CMAKE_MATCH_1} ${CMAKE_MATCH_2}")
            else()
                set(line "#define ${key} 1")
            endif()
            if(NOT line IN_LIST rv_config)
                set(${result} FALSE PARENT_SCOPE)
                return()
            endif()
        endif()
    endforeach()
    set(${result} TRUE PARENT_SCOPE)
endfunction()

include("${rustv_port}/cmake/Variadic.cmake")

# Compile the ABI checks and, when needed, C variadic adapters.
function(rustv_linux_bridge name)
    set(output "${rustv_gen}/abi/RustV_${name}.c")
    configure_file("${rustv_port}/adapter/bridge_${name}.h" "${output}" COPYONLY)
    rustv_variadic_contract("${output}")
    set_source_files_properties("${output}" PROPERTIES INCLUDE_DIRECTORIES "${rustv_port}/adapter")
    list(APPEND rustv_adapters "${output}")
    set(rustv_adapters "${rustv_adapters}" PARENT_SCOPE)
endfunction()

# Overlay.cmake has already validated the source digest. Keep the translation
# unit at the API boundary, using the same private headers as the SDL build.
function(rustv_linux_overlay name relative)
    set(old "${rustv_gen}/${name}.c")
    if(NOT old IN_LIST rustv_overlays)
        message(FATAL_ERROR "Missing RustV overlay for ${relative}")
    endif()
    list(REMOVE_ITEM rustv_overlays "${old}")
    set(output "${rustv_gen}/abi/${name}.c")
    configure_file("${rustv_port}/adapter/bridge_${name}.h" "${output}" COPYONLY)
    rustv_variadic_contract("${output}")
    get_source_file_property(includes "${old}" INCLUDE_DIRECTORIES)
    set_source_files_properties("${output}" PROPERTIES INCLUDE_DIRECTORIES "${includes}")
    list(APPEND rustv_overlays "${output}")
    set(rustv_overlays "${rustv_overlays}" PARENT_SCOPE)
endfunction()

macro(rustv_linux_group group)
    string(TOLOWER "${group}" entry)
    include("${rustv_port}/cmake/${group}Sources.cmake")
    set(va_flags)
    if(rv_variadic AND "${group}" MATCHES "^(Video|DBus|Logging|Io|Dynamic|Hid)$")
        list(APPEND va_flags --cfg rv_variadic)
    endif()
    rustv_linux_object("${entry}" "${entry}" ${va_flags} ${ARGN})
    list(APPEND rustv_platform_object "${rustv_${entry}_object}")
    list(APPEND rv_groups "${group}")
endmacro()

# Wayland headers are still generated for C callers, but the interface
# descriptors themselves come from the RustV tables in protocol_data.rv.
function(rustv_wayland_protocol name sha256)
    set(xml "${SDL3_SOURCE_DIR}/wayland-protocols/${name}.xml")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${xml}")
    file(SHA256 "${xml}" actual)
    if(NOT actual STREQUAL sha256)
        message(FATAL_ERROR "Review ${name}.xml and regenerate the RustV protocol tables.")
    endif()
    set_source_files_properties("${SDL3_BINARY_DIR}/wayland-generated-protocols/${name}-protocol.c"
        PROPERTIES HEADER_FILE_ONLY TRUE)
    list(APPEND rv_protocols "${name}.xml")
    set(rv_protocols "${rv_protocols}" PARENT_SCOPE)
endfunction()

set(rv_groups)
rustv_config_matches(rv_desktop_video
    HAVE_MEMFD_CREATE HAVE_DBUS_DBUS_H HAVE_LIBDECOR_H HAVE_IBUS_IBUS_H HAVE_FCITX
    HAVE_LINUX_INPUT_H SDL_USE_IME SDL_INPUT_LINUXEV SDL_INPUT_LINUXKD
    SDL_VIDEO_DRIVER_DUMMY SDL_VIDEO_DRIVER_OFFSCREEN
    SDL_VIDEO_OPENGL SDL_VIDEO_OPENGL_ES SDL_VIDEO_OPENGL_ES2
    SDL_VIDEO_OPENGL_GLX SDL_VIDEO_OPENGL_EGL SDL_VIDEO_VULKAN SDL_GPU_VULKAN
    SDL_VIDEO_RENDER_GPU SDL_VIDEO_RENDER_VULKAN SDL_VIDEO_RENDER_OGL SDL_VIDEO_RENDER_OGL_ES2
    SDL_VIDEO_DRIVER_KMSDRM SDL_VIDEO_DRIVER_KMSDRM_DYNAMIC=libdrm.so.2
    SDL_VIDEO_DRIVER_KMSDRM_DYNAMIC_GBM=libgbm.so.1
    SDL_VIDEO_DRIVER_WAYLAND SDL_VIDEO_DRIVER_WAYLAND_DYNAMIC=libwayland-client.so.0
    SDL_VIDEO_DRIVER_WAYLAND_DYNAMIC_CURSOR=libwayland-cursor.so.0
    SDL_VIDEO_DRIVER_WAYLAND_DYNAMIC_EGL=libwayland-egl.so.1
    SDL_VIDEO_DRIVER_WAYLAND_DYNAMIC_LIBDECOR=libdecor-0.so.0
    SDL_VIDEO_DRIVER_WAYLAND_DYNAMIC_XKBCOMMON=libxkbcommon.so.0
    SDL_LIBDECOR_VERSION_MAJOR:0 SDL_LIBDECOR_VERSION_MINOR:2
    SDL_VIDEO_DRIVER_X11 SDL_VIDEO_DRIVER_X11_DYNAMIC=libX11.so.6
    SDL_VIDEO_DRIVER_X11_DYNAMIC_XCURSOR=libXcursor.so.1
    SDL_VIDEO_DRIVER_X11_DYNAMIC_XEXT=libXext.so.6
    SDL_VIDEO_DRIVER_X11_DYNAMIC_XFIXES=libXfixes.so.3
    SDL_VIDEO_DRIVER_X11_DYNAMIC_XINPUT2=libXi.so.6
    SDL_VIDEO_DRIVER_X11_DYNAMIC_XRANDR=libXrandr.so.2
    SDL_VIDEO_DRIVER_X11_DYNAMIC_XSS=libXss.so.1
    SDL_VIDEO_DRIVER_X11_HAS_XKBLIB SDL_VIDEO_DRIVER_X11_SUPPORTS_GENERIC_EVENTS
    SDL_VIDEO_DRIVER_X11_XCURSOR SDL_VIDEO_DRIVER_X11_XDBE SDL_VIDEO_DRIVER_X11_XFIXES
    SDL_VIDEO_DRIVER_X11_XINPUT2 SDL_VIDEO_DRIVER_X11_XINPUT2_SUPPORTS_MULTITOUCH
    SDL_VIDEO_DRIVER_X11_XINPUT2_SUPPORTS_SCROLLINFO SDL_VIDEO_DRIVER_X11_XINPUT2_SUPPORTS_GESTURE
    SDL_VIDEO_DRIVER_X11_XRANDR SDL_VIDEO_DRIVER_X11_XSCRNSAVER
    SDL_VIDEO_DRIVER_X11_XSHAPE SDL_VIDEO_DRIVER_X11_XSYNC !SDL_VIDEO_DRIVER_X11_XTEST)
if(rv_desktop_video)
    rustv_linux_group(X11)
    rustv_linux_group(Wayland)
    set(rv_protocols)
    rustv_linux_group(Protocols)
    file(GLOB rv_xml RELATIVE "${SDL3_SOURCE_DIR}/wayland-protocols" CONFIGURE_DEPENDS
         "${SDL3_SOURCE_DIR}/wayland-protocols/*.xml")
    if(NOT rv_protocols STREQUAL rv_xml)
        message(FATAL_ERROR "Review SDL's protocol list and run tools/wayland.py.")
    endif()
    rustv_linux_group(Kms)
    rustv_linux_group(Video)
endif()
rustv_config_matches(rv_linux_input
    HAVE_LINUX_INPUT_H HAVE_INOTIFY HAVE_INOTIFY_INIT1 HAVE_DBUS_DBUS_H
    SDL_INPUT_LINUXEV SDL_INPUT_LINUXKD SDL_UDEV_DYNAMIC=libudev.so.1)
rustv_config_matches(rv_linux_dbus HAVE_DBUS_DBUS_H HAVE_IBUS_IBUS_H HAVE_FCITX SDL_USE_IME)
rustv_config_matches(rv_desktop_sound
    SDL_AUDIO_DRIVER_ALSA SDL_AUDIO_DRIVER_ALSA_DYNAMIC=libasound.so.2
    SDL_AUDIO_DRIVER_PIPEWIRE SDL_AUDIO_DRIVER_PIPEWIRE_DYNAMIC=libpipewire-0.3.so.0
    SDL_AUDIO_DRIVER_PULSEAUDIO SDL_AUDIO_DRIVER_PULSEAUDIO_DYNAMIC=libpulse.so.0
    SDL_AUDIO_DRIVER_SNDIO SDL_AUDIO_DRIVER_SNDIO_DYNAMIC=libsndio.so.7)
rustv_config_matches(rv_linux_cpu
    HAVE_SYSCONF !SDL_DISABLE_CPUINFO !SDL_DISABLE_SSE !SDL_DISABLE_SSE2
    !SDL_DISABLE_SSE3 !SDL_DISABLE_SSE4_1 !SDL_DISABLE_SSE4_2
    !SDL_DISABLE_AVX !SDL_DISABLE_AVX2 !SDL_DISABLE_AVX512F)
rustv_config_matches(rv_desktop_api !SDL_AUDIO_DISABLED !SDL_VIDEO_DISABLED
    !SDL_JOYSTICK_DISABLED SDL_JOYSTICK_LINUX !SDL_DISABLE_STB)

if(rv_linux_cpu)
    rustv_linux_group(Cpu)
endif()
if(rv_linux_input)
    rustv_linux_group(Input)
endif()
if(rv_linux_dbus AND rv_desktop_video)
    rustv_linux_group(DBus)
endif()
if(rv_desktop_sound)
    rustv_linux_group(Alsa)
    rustv_linux_group(Pulse)
    rustv_linux_group(Sndio)
    rustv_linux_group(PipeWire)
endif()
if(rv_desktop_video AND rv_desktop_api)
    rustv_linux_group(Images)
    rustv_linux_group(Surface)
    rustv_linux_group(Gpu)
    rustv_linux_group(Vulkan)
    rustv_linux_group(Logging)
    rustv_linux_group(Io)
    if(rv_desktop_sound AND rv_linux_input AND rv_linux_dbus)
        set(stream_flags)
        rustv_config_matches(rv_no_sensor SDL_SENSOR_DISABLED)
        rustv_config_matches(rv_no_camera SDL_CAMERA_DISABLED)
        if(rv_no_sensor)
            list(APPEND stream_flags --cfg rv_no_sensor)
        endif()
        if(rv_no_camera)
            list(APPEND stream_flags --cfg rv_no_camera)
        endif()
        rustv_linux_group(Streams ${stream_flags})
    endif()
endif()
# These adapters and their portable counterparts share one ABI. Keep the
# C fallbacks for configurations that do not select the native code.
function(rustv_software_adapter name sha256)
    set(file "${rustv_port}/adapter/${name}.c.in")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${file}")
    file(SHA256 "${file}" actual)
    if(NOT actual STREQUAL sha256)
        message(FATAL_ERROR "Check ${name}.rv against the updated ${name}.c.in.")
    endif()
endfunction()

if(TARGET rustv_sdl_streams AND TARGET rustv_sdl_cpu)
    rustv_linux_group(Software)
endif()
if(TARGET rustv_sdl_logging AND TARGET rustv_sdl_io)
    rustv_linux_group(Dynamic)
endif()

# Both HID implementations are included through SDL header shims. Pin the
# included sources as well, without adding them to the target.
function(rustv_linux_include relative sha256)
    set(input "${SDL3_SOURCE_DIR}/src/${relative}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${input}")
    file(SHA256 "${input}" actual)
    if(NOT actual STREQUAL sha256)
        message(FATAL_ERROR "Review the RustV port of ${relative} before updating SDL.")
    endif()
endfunction()

# Standalone SDL and the smaller sdl3-sys build select different device
# tables. Do not probe cameras, controllers or haptics that were disabled.
rustv_config_matches(rv_devices
    SDL_CAMERA_DRIVER_DUMMY SDL_CAMERA_DRIVER_V4L2 SDL_CAMERA_DRIVER_PIPEWIRE
    SDL_CAMERA_DRIVER_PIPEWIRE_DYNAMIC=libpipewire-0.3.so.0
    SDL_HAPTIC_LINUX SDL_JOYSTICK_HIDAPI SDL_JOYSTICK_VIRTUAL SDL_POWER_LINUX
    HAVE_LIBUSB SDL_LIBUSB_DYNAMIC=libusb-1.0.so.0
    !SDL_CAMERA_DISABLED !SDL_HAPTIC_DISABLED !SDL_HIDAPI_DISABLED
    !SDL_SENSOR_DISABLED !SDL_POWER_DISABLED !SDL_DIALOG_DISABLED !SDL_TRAY_DUMMY)
rustv_config_matches(rv_minimal
    SDL_CAMERA_DISABLED SDL_HAPTIC_DISABLED SDL_HIDAPI_DISABLED SDL_SENSOR_DISABLED
    SDL_POWER_DISABLED SDL_DIALOG_DISABLED SDL_TRAY_DUMMY SDL_DIALOG_DUMMY
    SDL_HAPTIC_DUMMY !HAVE_LIBUSB !SDL_JOYSTICK_HIDAPI !SDL_JOYSTICK_VIRTUAL !SDL_POWER_LINUX)
if(TARGET rustv_sdl_streams AND (rv_devices OR rv_minimal))
    include("${rustv_port}/cmake/Inactive.cmake")
    set(device_flags)
    if(rv_minimal)
        list(APPEND device_flags --cfg rv_minimal)
        rustv_linux_group(Minimal)
    else()
        rustv_linux_group(Boot)
        rustv_linux_group(Power)
        rustv_linux_group(Cameras)
        rustv_linux_group(Webcam)
        rustv_linux_group(PipeVideo)
        rustv_linux_group(Hid)
        rustv_linux_group(Controllers)
        rustv_linux_group(Virtual)
    endif()
    rustv_linux_group(Dialogs ${device_flags})
    rustv_linux_group(Joystick ${device_flags})
    rustv_linux_group(LinuxJoystick ${device_flags})
endif()
message(STATUS "RustV-SDL Linux subsystems ${rv_groups}")
