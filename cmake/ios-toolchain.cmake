# iOS builds: the engine, the platform layer (it has no window: on iOS Purr runs inside
# another program's window, Unity's, through purr/embed.h) and their tests, for the iOS simulator on a Mac's own
# processor, or for devices (PURR_IOS_SDK=iphoneos, which builds and can't run here).
#
# The compiler is Xcode's clang, which is what compiles the same sources in an Xcode project (a Unity player's):
# another clang has no iOS runtime to link programs with. Apple's SDK is Xcode's too, found by its name.
#
# Tests run in a booted simulator (cmake/run_ios.sh, which CMakeLists.txt names as the emulator).
set(CMAKE_SYSTEM_NAME iOS)
set(PURR_IOS_SDK iphonesimulator CACHE STRING "iphonesimulator (tests run in it) or iphoneos (devices)")
set(CMAKE_OSX_SYSROOT "${PURR_IOS_SDK}")
set(CMAKE_OSX_ARCHITECTURES arm64)
# The oldest iOS that Unity 6000.6's players run on
set(CMAKE_OSX_DEPLOYMENT_TARGET 15.0 CACHE STRING "The oldest iOS builds run on")
# Plain programs, which the simulator starts by their path: not app bundles, CMake's default for iOS
set(CMAKE_MACOSX_BUNDLE OFF)
if(PURR_IOS_SDK STREQUAL "iphoneos")
    # A device's program is signed before it links as one: CMake's checks compile a library instead
    set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
endif()
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES PURR_IOS_SDK)

execute_process(COMMAND xcrun --sdk "${PURR_IOS_SDK}" --find clang OUTPUT_VARIABLE PURR_CLANG
    OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE _purr_xcrun)
if(NOT _purr_xcrun EQUAL 0 OR NOT EXISTS "${PURR_CLANG}")
    message(FATAL_ERROR "Xcode's clang for ${PURR_IOS_SDK} not found (xcrun --sdk ${PURR_IOS_SDK} --find clang). "
                        "Install Xcode and its iOS platform, on a Mac.")
endif()
set(CMAKE_C_COMPILER "${PURR_CLANG}")
