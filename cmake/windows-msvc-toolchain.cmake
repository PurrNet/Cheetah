# Windows' own target (x86_64-pc-windows-msvc) built on another system: the
# purr and purrls of the Windows package, which link LLVM's Windows libraries
# and so Microsoft's C and C++ runtimes, statically. A Windows machine needs
# none of this: clang finds Visual Studio's there.
#
# Microsoft's headers and libraries aren't ours to download with the build:
# xwin (github.com/Jake-Shadle/xwin) fetches them from Microsoft, under the
# Visual Studio license its user accepts, laid out as a Windows machine has
# them (`xwin --accept-license splat --use-winsysroot-style --output <folder>`,
# then each library folder's `x86_64` also under the name clang looks for,
# `x64`: .github/runner/setup-linux.sh does both). PURR_XWIN in the environment
# names that folder (~/xwin without it).
# clang is found like native builds find it (clang-toolchain.cmake), and links
# with lld-link.

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)

include("${CMAKE_CURRENT_LIST_DIR}/clang-toolchain.cmake")
set(CMAKE_C_COMPILER_TARGET x86_64-pc-windows-msvc)
set(CMAKE_CXX_COMPILER_TARGET x86_64-pc-windows-msvc)

# CMake's Windows clang setup wants LLVM's stand-ins for Microsoft's tools.
get_filename_component(_purr_clang_dir "${PURR_CLANG}" DIRECTORY)
foreach(tool IN ITEMS RC:llvm-rc MT:llvm-mt AR:llvm-ar LINKER:lld-link)
    string(REPLACE ":" ";" tool "${tool}")
    list(GET tool 0 variable)
    list(GET tool 1 name)
    find_program(PURR_MSVC_${variable} NAMES ${name} HINTS "${_purr_clang_dir}")
    if(NOT PURR_MSVC_${variable})
        message(FATAL_ERROR "${name} not found next to clang (${_purr_clang_dir}). The Windows target needs LLVM's ${name}")
    endif()
endforeach()
set(CMAKE_RC_COMPILER "${PURR_MSVC_RC}")
set(CMAKE_MT "${PURR_MSVC_MT}")
set(CMAKE_AR "${PURR_MSVC_AR}")
set(CMAKE_LINKER "${PURR_MSVC_LINKER}")

if(DEFINED ENV{PURR_XWIN})
    set(PURR_XWIN "$ENV{PURR_XWIN}")
else()
    set(PURR_XWIN "$ENV{HOME}/xwin")
endif()
file(GLOB _purr_msvc_tools "${PURR_XWIN}/VC/Tools/MSVC/*/include/vcruntime.h")
file(GLOB _purr_msvc_kit "${PURR_XWIN}/Windows Kits/10/Include/*/ucrt/stdio.h")
if(NOT _purr_msvc_tools OR NOT _purr_msvc_kit)
    message(FATAL_ERROR "Microsoft's headers and libraries aren't in ${PURR_XWIN}. Fetch them with xwin "
                        "(.github/runner/setup-linux.sh), or set PURR_XWIN to where they are")
endif()

# clang takes the folder as it takes a Windows machine's Visual Studio and SDK:
# their headers after its own, as system headers, and their libraries.
set(_purr_msvc_root "-Xmicrosoft-windows-sys-root \"${PURR_XWIN}\"")
set(CMAKE_C_FLAGS_INIT "${_purr_msvc_root}")
set(CMAKE_CXX_FLAGS_INIT "${_purr_msvc_root}")
set(CMAKE_TRY_COMPILE_PLATFORM_VARIABLES PURR_XWIN)
# Resources are read by tools of their own, which are told each folder.
get_filename_component(_purr_msvc_tools "${_purr_msvc_tools}" DIRECTORY)
get_filename_component(_purr_msvc_kit "${_purr_msvc_kit}" DIRECTORY)
get_filename_component(_purr_msvc_kit "${_purr_msvc_kit}" DIRECTORY)
set(CMAKE_RC_FLAGS_INIT "-I \"${_purr_msvc_tools}\" -I \"${_purr_msvc_kit}/ucrt\" -I \"${_purr_msvc_kit}/um\" -I \"${_purr_msvc_kit}/shared\"")

# Programs are the build machine's; headers and libraries only the target's.
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
