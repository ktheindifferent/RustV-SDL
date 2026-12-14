# cmake-rs recognizes the NDK by the android.toolchain.cmake filename.
# Retain the NDK's compiler, sysroot and linker selection for sdl3-sys.
set(rv_ndk "$ENV{ANDROID_NDK_HOME}")
if(NOT rv_ndk)
    set(rv_ndk "$ENV{ANDROID_NDK_ROOT}")
endif()
if(NOT EXISTS "${rv_ndk}/build/cmake/android.toolchain.cmake")
    message(FATAL_ERROR "Set ANDROID_NDK_HOME to the Android NDK.")
endif()
if(DEFINED ANDROID_ABI AND NOT ANDROID_ABI STREQUAL "arm64-v8a")
    message(FATAL_ERROR "The RustV-SDL Android binding requires arm64-v8a.")
endif()
set(ANDROID_ABI arm64-v8a)
set(ANDROID_PLATFORM android-21)
set(ANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES ON)
include("${rv_ndk}/build/cmake/android.toolchain.cmake")
# NDK 27 sets max-page-size for flexible builds. Match the common page
# size as well, keeping any application-supplied linker options.
if(NOT CMAKE_SHARED_LINKER_FLAGS MATCHES "common-page-size=16384")
    string(APPEND CMAKE_SHARED_LINKER_FLAGS " -Wl,-z,common-page-size=16384")
endif()
include("${CMAKE_CURRENT_LIST_DIR}/Cargo.cmake")
