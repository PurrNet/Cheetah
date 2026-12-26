# Makes the purr package for this machine from the package build trees (on a Mac, once .github/mac-universal.sh gave the
# native one's libraries their Intel half):
#
#   cmake --preset package && cmake --build --preset package
#   cmake --preset web-package && cmake --build --preset web-package
#   cmake --preset mingw-release && cmake --build --preset mingw-release  (Windows)
#   cmake --preset linux-release && cmake --build --preset linux-release --target purr_platform  (not Linux)
#   cmake --preset android-package-arm64 && cmake --build --preset android-package-arm64
#   cmake --preset android-package-x86_64 && cmake --build --preset android-package-x86_64
#   cmake -DNAME=purr-windows-x64 -P cmake/package.cmake
#
# NAME is the archive's name: .zip for Windows, and for every system with
# -DZIP=ON (a release's, which Unity's editor unpacks itself),
# .tar.gz otherwise. It lands in
# build/dist, next to the unpacked package (build/dist/purr) and a SHA256SUMS
# line. NATIVE, WEB, MINGW, LINUX_TREE, ANDROID_ARM64 and ANDROID_X86_64 override the build
# trees (default build/package, build/web-package, build/mingw-release,
# build/linux-release, which is NATIVE for Linux' own package, build/android-package-arm64 and build/android-package-x86_64). Without the web
# tree, the package can't build web games; on Windows, without the MinGW tree,
# native ones; without the Linux tree, Linux ones; without the Android trees, Android ones. purr-cs, the C# lowering
# a Godot .NET project builds with, is built into bin/ with this machine's dotnet, which packaging needs, and with
# NuGet's compiler for code made ahead (Microsoft.NETCore.App.Crossgen2), fetched the first time.

cmake_minimum_required(VERSION 3.25)
get_filename_component(source "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
if(NOT NAME)
    message(FATAL_ERROR "Pass -DNAME=<archive name>, like purr-windows-x64")
endif()
if(NOT NATIVE)
    set(NATIVE "${source}/build/package")
endif()
if(NOT WEB)
    set(WEB "${source}/build/web-package")
endif()
if(NOT MINGW)
    set(MINGW "${source}/build/mingw-release")
endif()
if(NOT LINUX_TREE)
    if(NAME MATCHES "linux")
        set(LINUX_TREE "${NATIVE}")
    else()
        set(LINUX_TREE "${source}/build/linux-release")
    endif()
endif()
if(NOT ANDROID_ARM64)
    set(ANDROID_ARM64 "${source}/build/android-package-arm64")
endif()
if(NOT ANDROID_X86_64)
    set(ANDROID_X86_64 "${source}/build/android-package-x86_64")
endif()
set(dist "${source}/build/dist")
set(stage "${dist}/purr")

# On Windows, games build for MinGW (see cmake/mingw-toolchain.cmake): the
# MinGW tree brings their platform layer and C runtime. It goes first, so the
# native tree's purr and purrls, built for Visual Studio's target, replace its.
# Windows' package is told by its name, as another system builds it too (with
# NATIVE as the tree of the windows-package preset).
set(trees "${NATIVE}" "${WEB}" "${ANDROID_ARM64}" "${ANDROID_X86_64}")
if(NAME MATCHES "windows")
    list(PREPEND trees "${MINGW}")
endif()

file(REMOVE_RECURSE "${stage}")
foreach(tree IN LISTS trees)
    if(NOT EXISTS "${tree}/CMakeCache.txt")
        if(tree STREQUAL NATIVE)
            message(FATAL_ERROR "No native package build in ${tree}. Run `cmake --preset package` and build it")
        elseif(tree STREQUAL MINGW)
            message(FATAL_ERROR "No MinGW build in ${tree}. The Windows package needs one to build native games")
        elseif(tree STREQUAL ANDROID_ARM64 OR tree STREQUAL ANDROID_X86_64)
            message(WARNING "No Android package build in ${tree}, so this package won't build Android games")
        else()
            message(WARNING "No web package build in ${tree}, so this package won't build web games")
        endif()
        continue()
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" --install "${tree}" --prefix "${stage}" --component purr
        RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "Installing ${tree} failed")
    endif()
endforeach()

# What Linux games are built against, for every system's purr (cmake/linux-toolchain.cmake)
if(EXISTS "${LINUX_TREE}/CMakeCache.txt")
    execute_process(COMMAND "${CMAKE_COMMAND}" --install "${LINUX_TREE}" --prefix "${stage}" --component purr_linux
        RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "Installing ${LINUX_TREE} failed")
    endif()
endif()
if(NOT EXISTS "${stage}/lib/linux/libpurr_platform.a")
    if(NAME MATCHES "linux")
        message(FATAL_ERROR "The build in ${LINUX_TREE} isn't cmake/linux-toolchain.cmake's: this package would build games "
                            "for no Linux older than this machine's")
    endif()
    message(WARNING "No Linux build in ${LINUX_TREE}: this package won't build Linux games")
endif()

# purr-cs, which lowers a Godot .NET project's simulated C#, beside purr: the
# addon runs bin/purr-cs.dll with the project's own dotnet. It's compiled ahead for the package's system (ReadyToRun): the
# C# compiler in it comes as IL, which each start compiled again for a second or more, at every edit. Such a file runs
# only on the .NET of that system and CPU, so bin/purr-cs-any has it as IL too, for a .NET of another (an Arm Windows'
# own, beside an x64 purr), which the addon turns to. Every release's package has them (tools/release.mjs refuses an
# archive without the first); -DCSHARP=OFF makes one without, for a machine with no .NET SDK, which can't build Godot C#
# games.
if(NOT DEFINED CSHARP OR CSHARP)
    find_program(dotnet NAMES dotnet)
    if(NOT dotnet)
        message(FATAL_ERROR "The package holds purr-cs, which Godot's C# projects build with, and this machine has no "
                            "dotnet to build it: install the .NET 8 SDK (https://dotnet.microsoft.com/download), or pass "
                            "-DCSHARP=OFF for a package that can't build Godot C# games")
    endif()
    if(NAME MATCHES "windows")
        set(dotnet_system win-x64)
    elseif(NAME MATCHES "macos")
        set(dotnet_system osx-arm64)
    else()
        set(dotnet_system linux-x64)
    endif()
    # The one for any .NET first: a publish leaves what it built in the projects' obj, which the next one's system replaces
    foreach(ahead IN ITEMS "" "-r;${dotnet_system};--self-contained;false;-p:PublishReadyToRun=true")
        set(purr_cs "${stage}/bin")
        if(ahead STREQUAL "")
            string(APPEND purr_cs "/purr-cs-any")
        endif()
        execute_process(COMMAND "${dotnet}" publish "${source}/compiler/csharp/Cli/purr-cs.csproj" -c Release -o "${purr_cs}"
                -p:SatelliteResourceLanguages=en -p:DebugType=none -p:UseAppHost=false --nologo -v q ${ahead}
            RESULT_VARIABLE result OUTPUT_VARIABLE said ERROR_VARIABLE said)
        if(NOT result EQUAL 0 OR NOT EXISTS "${purr_cs}/purr-cs.dll")
            message(FATAL_ERROR "purr-cs didn't build, so the package would build no Godot C# game:\n${said}")
        endif()
    endforeach()
endif()

# Every tree installs a VERSION, and the package's is its purr's, whatever the
# other trees were configured as.
file(COPY_FILE "${NATIVE}/package/VERSION" "${stage}/VERSION")

# Build with the staged compiler and sysroot, not CMake's host compiler.
# A cross-package can't run its own purr. The three release jobs are native.
if((WIN32 AND NAME MATCHES "windows") OR (APPLE AND NAME MATCHES "macos")
        OR (CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND NAME MATCHES "linux"))
    find_program(editor_ar NAMES llvm-ar HINTS "$ENV{LLVM_ROOT}/bin" REQUIRED)
    set(editor_work "${dist}/editor-build")
    file(REMOVE_RECURSE "${editor_work}")
    file(MAKE_DIRECTORY "${editor_work}")
    set(purr "${stage}/bin/purr")
    if(WIN32)
        string(APPEND purr ".exe")
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env --unset=CPATH --unset=C_INCLUDE_PATH
        --unset=CPLUS_INCLUDE_PATH --unset=SDKROOT --unset=MACOSX_DEPLOYMENT_TARGET
        "${purr}" --precompile-editor "${editor_ar}"
        WORKING_DIRECTORY "${editor_work}" RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "Building the editor libraries failed:\n${out}\n${err}")
    endif()
    file(COPY "${editor_work}/editor" DESTINATION "${stage}/lib")
    file(REMOVE_RECURSE "${editor_work}")
endif()

if(NAME MATCHES "windows" OR ZIP)
    set(archive "${dist}/${NAME}.zip")
    set(format --format=zip)
else()
    set(archive "${dist}/${NAME}.tar.gz")
    set(format "")
endif()
file(REMOVE "${archive}")
file(GLOB entries RELATIVE "${stage}" "${stage}/*")
if(format)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E tar cf "${archive}" ${format} ${entries}
        WORKING_DIRECTORY "${stage}" RESULT_VARIABLE result)
else()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E tar czf "${archive}" ${entries}
        WORKING_DIRECTORY "${stage}" RESULT_VARIABLE result)
endif()
if(NOT result EQUAL 0)
    message(FATAL_ERROR "Making ${archive} failed")
endif()

get_filename_component(file "${archive}" NAME)
file(SHA256 "${archive}" hash)
file(WRITE "${dist}/${NAME}.sha256" "${hash}  ${file}\n")
message(STATUS "Packaged ${archive}")
