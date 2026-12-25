# Linux builds (x86_64-unknown-linux-gnu) that run on every glibc from 2.31 on (Ubuntu 20.04, Debian 11), made on any
# system: what purr builds Linux games for, as cmake/mingw-toolchain.cmake's target is what it builds Windows' for.
# Linked against the C library of the machine that builds, a program asks for that
# machine's version or a newer one, and doesn't start on an older system.
#
# glibc's headers, startup objects and shared libraries, and Linux's own headers, are Debian 11's packages; the
# compiler runtime is Debian's build of LLVM's. They're downloaded once from Debian's archive of every package it
# published (snapshot.debian.org, where each file is named by its SHA-1) into build/linux-sysroot-<version>, and
# pinned. clang is found like native builds find it (clang-toolchain.cmake), and links with lld.

# Bumped whenever what's below takes other files, or leaves them otherwise
set(PURR_LINUX_VERSION 2.31-1)
set(PURR_LINUX_TARGET x86_64-unknown-linux-gnu)

# On another system than Linux it's a cross build, whose programs don't run here
if(NOT CMAKE_HOST_LINUX)
    set(CMAKE_SYSTEM_NAME Linux)
    set(CMAKE_SYSTEM_PROCESSOR x86_64)
endif()

include("${CMAKE_CURRENT_LIST_DIR}/clang-toolchain.cmake")
set(CMAKE_C_COMPILER_TARGET ${PURR_LINUX_TARGET})
set(CMAKE_CXX_COMPILER_TARGET ${PURR_LINUX_TARGET})
# The machine's ar may know nothing of ELF (or be missing): LLVM's is beside clang
get_filename_component(_purr_clang_dir "${PURR_CLANG}" DIRECTORY)
find_program(PURR_LLVM_AR NAMES llvm-ar HINTS "${_purr_clang_dir}")
find_program(PURR_LLVM_RANLIB NAMES llvm-ranlib HINTS "${_purr_clang_dir}")
if(PURR_LLVM_AR AND PURR_LLVM_RANLIB)
    set(CMAKE_AR "${PURR_LLVM_AR}" CACHE FILEPATH "")
    set(CMAKE_RANLIB "${PURR_LLVM_RANLIB}" CACHE FILEPATH "")
endif()

get_filename_component(_purr_linux_dir "${CMAKE_CURRENT_LIST_DIR}/../build/linux-sysroot-${PURR_LINUX_VERSION}" ABSOLUTE)
if(NOT EXISTS "${_purr_linux_dir}/done")
    set(_purr_linux_lib lib/x86_64-linux-gnu)
    # Each: its folder here, Debian's name for it, the file's SHA-1 (its address), its SHA-256, and what's taken of it
    function(_purr_linux_take folder name sha1 sha256)
        set(file "${_purr_linux_dir}/${name}")
        message(STATUS "Downloading ${name}")
        file(DOWNLOAD "https://snapshot.debian.org/file/${sha1}" "${file}" EXPECTED_HASH SHA256=${sha256} STATUS status)
        list(GET status 0 code)
        if(NOT code EQUAL 0)
            message(FATAL_ERROR "Downloading ${name} from snapshot.debian.org failed: ${status}")
        endif()
        # A .deb is an archive of two others
        file(ARCHIVE_EXTRACT INPUT "${file}" DESTINATION "${_purr_linux_dir}/deb")
        file(GLOB data "${_purr_linux_dir}/deb/data.tar.*")
        file(ARCHIVE_EXTRACT INPUT "${data}" DESTINATION "${_purr_linux_dir}/${folder}" PATTERNS ${ARGN})
        file(REMOVE_RECURSE "${_purr_linux_dir}/deb")
        file(REMOVE "${file}")
    endfunction()
    file(REMOVE_RECURSE "${_purr_linux_dir}")
    set(_purr_glibc_shared "")
    foreach(_purr_name ld c m dl pthread rt)
        if(NOT _purr_name STREQUAL "ld")
            set(_purr_name "lib${_purr_name}")
        endif()
        list(APPEND _purr_glibc_shared "./${_purr_linux_lib}/${_purr_name}-2.31.so")
    endforeach()
    _purr_linux_take(libc "libc6_2.31-13+deb11u14_amd64.deb" 6cd17d5baf9b64c8b9585e183bf4776a1208ca2b
        718e3ed8c92207caf5b541e7332affad4f62501cbab3f0cffbe9e6db0b89eae9 ${_purr_glibc_shared} "./usr/share/doc/libc6/copyright")
    _purr_linux_take(dev "libc6-dev_2.31-13+deb11u14_amd64.deb" 52942951a09015477235fc1b82c78a3d20421b58
        7d4002192e09c3cc97f31dcc85ecd7741adbec9011abbdd14fb1790cab20bffa "./usr/include/*" "./usr/${_purr_linux_lib}/crt1.o"
        "./usr/${_purr_linux_lib}/Scrt1.o" "./usr/${_purr_linux_lib}/crti.o" "./usr/${_purr_linux_lib}/crtn.o"
        "./usr/${_purr_linux_lib}/libc_nonshared.a")
    _purr_linux_take(kernel "linux-libc-dev_5.10.262-1_amd64.deb" 29f8c7db53a219a4ad1a6c64f8f4833006f53172
        77e61a88d14b5dabfea170587fc2cb1020b950c6326d54915f54c4f16fb819e8 "./usr/include/*" "./usr/share/doc/linux-libc-dev/copyright")
    _purr_linux_take(rt "libclang-rt-21-dev_21.1.8-16_amd64.deb" 060054b8c6af6a89329da2c143ee13935bbc87e3
        bfff891cbf7f893515ec428be11352425c405b5fc986c4286be0ec312492b3d8 "./usr/lib/llvm-21/lib/clang/21/lib/linux/*-x86_64.o"
        "./usr/lib/llvm-21/lib/clang/21/lib/linux/libclang_rt.builtins-x86_64.a" "./usr/share/doc/libclang-rt-21-dev/copyright")

    # The sysroot as Debian lays it out, but with no symbolic link in it: Windows has none, and the archive purr's
    # package is may hold none
    set(_purr_root "${_purr_linux_dir}/sysroot")
    file(MAKE_DIRECTORY "${_purr_root}/${_purr_linux_lib}" "${_purr_root}/lib64" "${_purr_root}/usr/lib")
    file(RENAME "${_purr_linux_dir}/dev/usr/include" "${_purr_root}/usr/include")
    file(RENAME "${_purr_linux_dir}/dev/usr/${_purr_linux_lib}" "${_purr_root}/usr/${_purr_linux_lib}")
    # Firewall modules' headers, whose names differ only in case, so Windows and macOS can't hold them all
    file(GLOB _purr_netfilter LIST_DIRECTORIES true "${_purr_linux_dir}/kernel/usr/include/linux/netfilter*")
    file(REMOVE_RECURSE ${_purr_netfilter})
    file(COPY "${_purr_linux_dir}/kernel/usr/include" DESTINATION "${_purr_root}/usr")
    file(RENAME "${_purr_linux_dir}/libc/${_purr_linux_lib}/ld-2.31.so" "${_purr_root}/lib64/ld-linux-x86-64.so.2")
    set(_purr_linux_usr "${_purr_root}/usr/${_purr_linux_lib}")
    foreach(_purr_name c:6 m:6 dl:2 pthread:0 rt:1)
        string(REPLACE ":" ";" _purr_name "${_purr_name}")
        list(POP_FRONT _purr_name _purr_base _purr_number)
        file(RENAME "${_purr_linux_dir}/libc/${_purr_linux_lib}/lib${_purr_base}-2.31.so"
            "${_purr_root}/${_purr_linux_lib}/lib${_purr_base}.so.${_purr_number}")
        if(_purr_base STREQUAL "c") # Some of C's functions are only in a static library, and one in the loader
            file(WRITE "${_purr_linux_usr}/libc.so"
                "GROUP ( /${_purr_linux_lib}/libc.so.6 /usr/${_purr_linux_lib}/libc_nonshared.a AS_NEEDED ( /lib64/ld-linux-x86-64.so.2 ) )\n")
        else()
            file(WRITE "${_purr_linux_usr}/lib${_purr_base}.so" "INPUT ( /${_purr_linux_lib}/lib${_purr_base}.so.${_purr_number} )\n")
        endif()
    endforeach()
    # clang asks for these two by GCC's names, a pair for programs and one for libraries: LLVM's is one for both
    foreach(_purr_name begin end)
        foreach(_purr_number "" S)
            file(COPY_FILE "${_purr_linux_dir}/rt/usr/lib/llvm-21/lib/clang/21/lib/linux/clang_rt.crt${_purr_name}-x86_64.o"
                "${_purr_linux_usr}/crt${_purr_name}${_purr_number}.o")
        endforeach()
    endforeach()
    file(RENAME "${_purr_linux_dir}/rt/usr/lib/llvm-21/lib/clang/21/lib/linux/libclang_rt.builtins-x86_64.a"
        "${_purr_linux_dir}/libclang_rt.builtins-x86_64.a")
    # The licenses of what the package hands on, and where the sources are, which glibc's license asks to be said
    file(MAKE_DIRECTORY "${_purr_linux_dir}/licenses/glibc" "${_purr_linux_dir}/licenses/linux-headers" "${_purr_linux_dir}/licenses/compiler-rt-linux")
    file(RENAME "${_purr_linux_dir}/libc/usr/share/doc/libc6/copyright" "${_purr_linux_dir}/licenses/glibc/copyright")
    file(RENAME "${_purr_linux_dir}/kernel/usr/share/doc/linux-libc-dev/copyright" "${_purr_linux_dir}/licenses/linux-headers/copyright")
    file(RENAME "${_purr_linux_dir}/rt/usr/share/doc/libclang-rt-21-dev/copyright" "${_purr_linux_dir}/licenses/compiler-rt-linux/copyright")
    file(WRITE "${_purr_linux_dir}/licenses/glibc/SOURCE.txt"
        "linux/sysroot holds the GNU C Library, unchanged, as Debian built it (packages libc6 and libc6-dev,\n"
        "2.31-13+deb11u14). purr links Linux games with it; a game has none of it inside, and runs on its player's own.\n"
        "It is under the GNU Lesser General Public License, version 2.1 or later. Its complete source:\n"
        "https://snapshot.debian.org/package/glibc/2.31-13%2Bdeb11u14/\n")
    file(WRITE "${_purr_linux_dir}/licenses/linux-headers/SOURCE.txt"
        "linux/sysroot/usr/include holds the Linux kernel's headers for programs (Debian's linux-libc-dev 5.10.262-1,\n"
        "without netfilter's), under the GPL version 2 with its syscall note: a program that uses them isn't covered.\n"
        "https://snapshot.debian.org/package/linux/5.10.262-1/\n")
    file(REMOVE_RECURSE "${_purr_linux_dir}/libc" "${_purr_linux_dir}/dev" "${_purr_linux_dir}/kernel" "${_purr_linux_dir}/rt")
    file(TOUCH "${_purr_linux_dir}/done")
endif()

set(PURR_LINUX_SYSROOT "${_purr_linux_dir}/sysroot")
set(PURR_LINUX_BUILTINS "${_purr_linux_dir}/libclang_rt.builtins-x86_64.a")
set(PURR_LINUX_LICENSES "${_purr_linux_dir}/licenses")
set(CMAKE_SYSROOT "${PURR_LINUX_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)

# The compiler runtime is passed by path, and the C library's libraries by name, as purr links games
foreach(_purr_name EXE SHARED MODULE)
    set(CMAKE_${_purr_name}_LINKER_FLAGS_INIT "-fuse-ld=lld")
endforeach()
if(CMAKE_HOST_LINUX AND PURR_EMBED_LLVM)
    # purr itself, whose clang is C++: the machine's libstdc++ goes inside it (cmake/LLVM.cmake), from its GCC
    execute_process(COMMAND gcc -print-libgcc-file-name OUTPUT_VARIABLE _purr_libgcc OUTPUT_STRIP_TRAILING_WHITESPACE)
    get_filename_component(_purr_gcc_dir "${_purr_libgcc}" DIRECTORY)
    if(NOT EXISTS "${_purr_gcc_dir}/libstdc++.a")
        message(FATAL_ERROR "purr's built-in clang links GCC's static C++ library, which isn't in '${_purr_gcc_dir}': install g++")
    endif()
    set(CMAKE_C_FLAGS_INIT "--gcc-install-dir=${_purr_gcc_dir}")
    set(CMAKE_CXX_FLAGS_INIT "--gcc-install-dir=${_purr_gcc_dir}")
    foreach(_purr_name EXE SHARED MODULE)
        string(APPEND CMAKE_${_purr_name}_LINKER_FLAGS_INIT " -static-libgcc")
    endforeach()
else()
    foreach(_purr_name EXE SHARED MODULE)
        string(APPEND CMAKE_${_purr_name}_LINKER_FLAGS_INIT " -nodefaultlibs")
    endforeach()
    set(CMAKE_C_STANDARD_LIBRARIES "-lc -lm -lpthread -ldl -lrt \"${PURR_LINUX_BUILTINS}\"")
endif()
set(CMAKE_TRY_COMPILE_PLATFORM_VARIABLES PURR_EMBED_LLVM)
