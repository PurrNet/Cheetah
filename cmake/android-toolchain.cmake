# Android builds: the engine, its tests and games for Android, on arm64
# (phones and tablets) or x86_64 (the emulator, and some Chromebooks).
#
# clang is found like native builds find it (clang-toolchain.cmake), and links
# with lld. Android's C library (bionic), its headers and the compiler runtime
# come from Android's NDK, which Google's license keeps out of this repo and
# the package: the build finds the one installed, from ANDROID_NDK_HOME or
# ANDROID_NDK_ROOT, else the newest in the SDK (ANDROID_HOME, ANDROID_SDK_ROOT,
# or where Android Studio puts it).
#
# Tests run on a device or emulator through adb (cmake/run_android.mjs).

# Android 10 (API 29) and up: the first with thread-locals of its own, which
# the engine uses on its hot paths; older ones need clang to emulate them, a
# call each time.
set(PURR_ANDROID_API 29 CACHE STRING "The oldest Android version builds run on, as an API level (29: Android 10)")
set(PURR_ANDROID_ABI x86_64 CACHE STRING "arm64-v8a (devices) or x86_64 (the emulator)")
if(PURR_ANDROID_ABI STREQUAL "arm64-v8a")
    set(_purr_android_arch aarch64)
elseif(PURR_ANDROID_ABI STREQUAL "x86_64")
    set(_purr_android_arch x86_64)
else()
    message(FATAL_ERROR "PURR_ANDROID_ABI must be arm64-v8a or x86_64, not ${PURR_ANDROID_ABI}")
endif()

set(CMAKE_SYSTEM_NAME Linux) # CMake's own Android support would take the NDK's clang
set(CMAKE_SYSTEM_PROCESSOR ${_purr_android_arch})
# Apple's clang and its ar make archives of ELF objects whose index ld.lld
# can't read; Homebrew's LLVM, as web builds use (wasi-toolchain.cmake), can.
if(CMAKE_HOST_APPLE AND NOT DEFINED ENV{LLVM_ROOT})
    find_program(PURR_CLANG NAMES clang PATHS /opt/homebrew/opt/llvm/bin /usr/local/opt/llvm/bin NO_DEFAULT_PATH)
endif()
include("${CMAKE_CURRENT_LIST_DIR}/clang-toolchain.cmake")
set(CMAKE_C_COMPILER_TARGET ${_purr_android_arch}-linux-android${PURR_ANDROID_API})
# The archiver for ELF: LLVM's, next to clang
get_filename_component(_purr_android_bin "${PURR_CLANG}" DIRECTORY)
find_program(PURR_LLVM_AR NAMES llvm-ar HINTS "${_purr_android_bin}" NO_DEFAULT_PATH)
find_program(PURR_LLVM_RANLIB NAMES llvm-ranlib HINTS "${_purr_android_bin}" NO_DEFAULT_PATH)
if(PURR_LLVM_AR AND PURR_LLVM_RANLIB)
    set(CMAKE_AR "${PURR_LLVM_AR}" CACHE FILEPATH "" FORCE)
    set(CMAKE_RANLIB "${PURR_LLVM_RANLIB}" CACHE FILEPATH "" FORCE)
endif()

# The NDK: the newest under a folder of them, by version.
function(_purr_newest_ndk folder out)
    file(GLOB found LIST_DIRECTORIES true "${folder}/*")
    set(best "")
    set(best_version "0")
    foreach(dir IN LISTS found)
        get_filename_component(version "${dir}" NAME)
        if(EXISTS "${dir}/toolchains/llvm/prebuilt" AND version VERSION_GREATER best_version)
            set(best "${dir}")
            set(best_version "${version}")
        endif()
    endforeach()
    set(${out} "${best}" PARENT_SCOPE)
endfunction()

if(NOT PURR_ANDROID_NDK)
    foreach(var ANDROID_NDK_HOME ANDROID_NDK_ROOT)
        if(NOT PURR_ANDROID_NDK AND DEFINED ENV{${var}} AND EXISTS "$ENV{${var}}/toolchains/llvm/prebuilt")
            set(PURR_ANDROID_NDK "$ENV{${var}}")
        endif()
    endforeach()
    set(_purr_sdks "$ENV{ANDROID_HOME}" "$ENV{ANDROID_SDK_ROOT}")
    if(CMAKE_HOST_WIN32)
        list(APPEND _purr_sdks "$ENV{LOCALAPPDATA}/Android/Sdk")
    elseif(CMAKE_HOST_APPLE)
        list(APPEND _purr_sdks "$ENV{HOME}/Library/Android/sdk")
    else()
        list(APPEND _purr_sdks "$ENV{HOME}/Android/Sdk")
    endif()
    foreach(sdk IN LISTS _purr_sdks)
        if(NOT PURR_ANDROID_NDK AND sdk AND EXISTS "${sdk}/ndk")
            _purr_newest_ndk("${sdk}/ndk" PURR_ANDROID_NDK)
        endif()
    endforeach()
    if(NOT PURR_ANDROID_NDK)
        message(FATAL_ERROR "Android's NDK not found. Install it (Android Studio's SDK Manager, or "
                            "https://developer.android.com/ndk/downloads), or set ANDROID_NDK_HOME.")
    endif()
    file(TO_CMAKE_PATH "${PURR_ANDROID_NDK}" PURR_ANDROID_NDK)
    set(PURR_ANDROID_NDK "${PURR_ANDROID_NDK}" CACHE PATH "Android's NDK, which Android builds take bionic from")
endif()

file(GLOB _purr_ndk_host LIST_DIRECTORIES true "${PURR_ANDROID_NDK}/toolchains/llvm/prebuilt/*")
list(GET _purr_ndk_host 0 _purr_ndk_host)
set(CMAKE_SYSROOT "${_purr_ndk_host}/sysroot")
file(GLOB PURR_ANDROID_BUILTINS "${_purr_ndk_host}/lib/clang/*/lib/linux/libclang_rt.builtins-${_purr_android_arch}-android.a")
list(GET PURR_ANDROID_BUILTINS 0 PURR_ANDROID_BUILTINS)

# The compiler runtime is passed by path, and the C library's libraries by
# name: clang looks for the runtime in its own install, which LLVM's releases
# don't fill for Android. Pages of 16 KiB, which Android 15's devices can have.
set(_purr_android_link "-fuse-ld=lld -nodefaultlibs -Wl,-z,max-page-size=16384")
set(CMAKE_EXE_LINKER_FLAGS_INIT "${_purr_android_link}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${_purr_android_link}")
set(CMAKE_C_STANDARD_LIBRARIES "-lc -lm -ldl \"${PURR_ANDROID_BUILTINS}\"")

find_program(PURR_NODE NAMES node)
if(NOT PURR_NODE)
    message(FATAL_ERROR "Node not found. Android tests need it: install Node (https://nodejs.org).")
endif()
set(CMAKE_CROSSCOMPILING_EMULATOR "${PURR_NODE};--no-warnings;${CMAKE_CURRENT_LIST_DIR}/run_android.mjs")
