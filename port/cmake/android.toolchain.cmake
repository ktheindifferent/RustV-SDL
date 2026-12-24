# cmake-rs recognizes the NDK by the android.toolchain.cmake filename.
# Retain the NDK's compiler, sysroot and linker selection for sdl3-sys.
set(rv_ndk "$ENV{ANDROID_NDK_HOME}")
if(NOT rv_ndk)
    set(rv_ndk "$ENV{ANDROID_NDK_ROOT}")
endif()
if(NOT EXISTS "${rv_ndk}/build/cmake/android.toolchain.cmake")
    message(FATAL_ERROR "Set ANDROID_NDK_HOME to the Android NDK.")
endif()
# sdl3-sys selects ANDROID_ABI from Cargo's target architecture. Use a
# single toolchain so the whole port fits the RustV 0.1.0-dev SDK file layout.
# Nested NDK compiler checks may only have the build script environment.
if("$ENV{CARGO_CFG_TARGET_ARCH}" STREQUAL "x86_64")
    set(rv_android_abi x86_64)
elseif("$ENV{CARGO_CFG_TARGET_ARCH}" STREQUAL "aarch64" OR NOT DEFINED ANDROID_ABI)
    set(rv_android_abi arm64-v8a)
elseif(ANDROID_ABI MATCHES "^(arm64-v8a|x86_64)$")
    set(rv_android_abi "${ANDROID_ABI}")
else()
    message(FATAL_ERROR "Only arm64-v8a and x86_64 Android bindings are supported.")
endif()
if(DEFINED ANDROID_ABI AND NOT ANDROID_ABI STREQUAL rv_android_abi)
    message(FATAL_ERROR "The RustV-SDL Android binding requires ${rv_android_abi}.")
endif()
set(ANDROID_ABI "${rv_android_abi}")
set(ANDROID_PLATFORM android-21)
set(ANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES ON)
include("${rv_ndk}/build/cmake/android.toolchain.cmake")
# NDK 27 sets max-page-size for flexible builds. Match the common page
# size as well, keeping any application-supplied linker options.
if(NOT CMAKE_SHARED_LINKER_FLAGS MATCHES "common-page-size=16384")
    string(APPEND CMAKE_SHARED_LINKER_FLAGS " -Wl,-z,common-page-size=16384")
endif()
include("${CMAKE_CURRENT_LIST_DIR}/Cargo.cmake")
