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

# SDL's callers use the C ABI for variadic functions. Only compile the
# bridge here. Overlay.cmake has already validated the exact source digest.
function(rustv_linux_overlay name relative)
    set(old "${rustv_gen}/${name}.c")
    if(NOT old IN_LIST rustv_overlays)
        message(FATAL_ERROR "Missing RustV overlay for ${relative}")
    endif()
    list(REMOVE_ITEM rustv_overlays "${old}")
    set(output "${rustv_gen}/abi/${name}.c")
    configure_file("${rustv_port}/adapter/bridge_${name}.h" "${output}" COPYONLY)
    get_source_file_property(includes "${old}" INCLUDE_DIRECTORIES)
    set_source_files_properties("${output}" PROPERTIES INCLUDE_DIRECTORIES "${includes}")
    list(APPEND rustv_overlays "${output}")
    set(rustv_overlays "${rustv_overlays}" PARENT_SCOPE)
endfunction()

macro(rustv_linux_group group)
    string(TOLOWER "${group}" entry)
    include("${rustv_port}/cmake/${group}Sources.cmake")
    rustv_linux_object("${entry}" "${entry}" ${ARGN})
    list(APPEND rustv_platform_object "${rustv_${entry}_object}")
    list(APPEND rv_groups "${group}")
endmacro()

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
    rustv_linux_group(Kms)
    rustv_linux_group(Video)
endif()
message(STATUS "RustV-SDL Linux subsystems ${rv_groups}")
