# purr's built-in clang and lld (compiler/cli/llvm/cc.cpp): purr links LLVM's
# static libraries, so users need no compiler of their own.
#
# The libraries come from LLVM's own release for the system purr is built for
# (this machine's, or Windows' when its package is built elsewhere), downloaded once
# into build/llvm-<version> and pinned; unpacking it needs the zstd program.
# PURR_LLVM_ROOT can name an unpacked LLVM instead. Defines the purr_cc library,
# and installs clang's own headers into the package, where purr's clang looks
# for them (lib/clang/<major>, next to bin/).

set(PURR_LLVM_VERSION 23.1.2)
string(REGEX MATCH "^[0-9]+" _purr_llvm_major "${PURR_LLVM_VERSION}")
set(PURR_LLVM_ROOT "" CACHE PATH "An unpacked LLVM ${PURR_LLVM_VERSION} with its static libraries (default: downloaded)")

if(NOT PURR_LLVM_ROOT)
    if(WIN32)
        set(_purr_llvm_name "clang+llvm-${PURR_LLVM_VERSION}-x86_64-pc-windows-msvc")
        set(_purr_llvm_hash ceaee048142fece144752c6f6431cb0905a7a6160f78ab8cf5cf0b6216f99418)
    elseif(APPLE)
        set(_purr_llvm_name "LLVM-${PURR_LLVM_VERSION}-macOS-ARM64")
        set(_purr_llvm_hash 3da0e91b5dfe3a5ec795ad2be79b3f5e6f28c8b23edcd3847fad7742b25e0507)
    else()
        set(_purr_llvm_name "LLVM-${PURR_LLVM_VERSION}-Linux-X64")
        set(_purr_llvm_hash 6382de1c1a210ce5a5cc49d18bc8444d137742e7cbf9b19f4ae602bb1ab52534)
    endif()
    get_filename_component(_purr_llvm_dir "${PROJECT_SOURCE_DIR}/build/llvm-${PURR_LLVM_VERSION}" ABSOLUTE)
    set(_purr_llvm_root "${_purr_llvm_dir}/${_purr_llvm_name}")
    if(NOT EXISTS "${_purr_llvm_root}/done")
        find_program(PURR_ZSTD NAMES zstd)
        if(NOT PURR_ZSTD)
            message(FATAL_ERROR "Unpacking LLVM needs the zstd program. "
                                "Install zstd, or set PURR_LLVM_ROOT to an unpacked LLVM ${PURR_LLVM_VERSION}")
        endif()
        set(_purr_llvm_file "${_purr_llvm_dir}/${_purr_llvm_name}.tar.zst")
        message(STATUS "Downloading LLVM ${PURR_LLVM_VERSION} (about 1 GB, once)")
        file(DOWNLOAD "https://github.com/llvm/llvm-project/releases/download/llvmorg-${PURR_LLVM_VERSION}/${_purr_llvm_name}.tar.zst"
            "${_purr_llvm_file}" EXPECTED_HASH SHA256=${_purr_llvm_hash} STATUS status)
        list(GET status 0 code)
        if(NOT code EQUAL 0)
            message(FATAL_ERROR "Downloading LLVM failed: ${status}")
        endif()
        # purr needs the headers, the static libraries and clang's own headers:
        # a small part of the archive, which unpacks to several gigabytes.
        file(REMOVE_RECURSE "${_purr_llvm_root}")
        if(CMAKE_HOST_WIN32)
            set(_purr_llvm_tar "${_purr_llvm_dir}/${_purr_llvm_name}.tar")
            execute_process(COMMAND "${PURR_ZSTD}" -d -q -f --long=31 -o "${_purr_llvm_tar}" "${_purr_llvm_file}"
                RESULT_VARIABLE result)
            if(result EQUAL 0)
                file(ARCHIVE_EXTRACT INPUT "${_purr_llvm_tar}" DESTINATION "${_purr_llvm_dir}"
                    PATTERNS "${_purr_llvm_name}/include/*" "${_purr_llvm_name}/lib/*${CMAKE_STATIC_LIBRARY_SUFFIX}"
                             "${_purr_llvm_name}/lib/clang/*/include/*")
            endif()
            file(REMOVE "${_purr_llvm_tar}")
        else()
            # Straight from zstd into tar: the Linux archive unpacks to 12 GB. On
            # macOS, LLVM's lld too, which links purr (see below).
            find_program(PURR_TAR NAMES tar REQUIRED)
            if(APPLE)
                set(_purr_llvm_lld "${_purr_llvm_name}/bin/lld" "${_purr_llvm_name}/bin/ld64.lld")
            endif()
            execute_process(COMMAND "${PURR_ZSTD}" -d -q -c --long=31 "${_purr_llvm_file}"
                COMMAND "${PURR_TAR}" -x -f - -C "${_purr_llvm_dir}" --exclude=*.so* --exclude=*.dylib
                    "${_purr_llvm_name}/include" "${_purr_llvm_name}/lib" ${_purr_llvm_lld}
                RESULT_VARIABLE result)
        endif()
        if(NOT result EQUAL 0)
            message(FATAL_ERROR "Unpacking ${_purr_llvm_file} failed")
        endif()
        file(REMOVE "${_purr_llvm_file}")
        # Only the libraries of LLVM, clang, lld and Polly (which LLVM's Linux
        # release links into clang), and clang's headers.
        file(GLOB _purr_llvm_unneeded LIST_DIRECTORIES true "${_purr_llvm_root}/lib/*" "${_purr_llvm_root}/lib/clang/*/*")
        list(FILTER _purr_llvm_unneeded EXCLUDE REGEX
            "/lib/((lib)?(LLVM|clang|lld|Polly)[^/]*\\${CMAKE_STATIC_LIBRARY_SUFFIX}|clang|clang/[^/]+/include)$")
        file(REMOVE_RECURSE ${_purr_llvm_unneeded})
        file(TOUCH "${_purr_llvm_root}/done")
    endif()
    set(PURR_LLVM_ROOT "${_purr_llvm_root}")
endif()

if(NOT EXISTS "${PURR_LLVM_ROOT}/include/clang/Driver/Driver.h")
    message(FATAL_ERROR "LLVM ${PURR_LLVM_VERSION}'s headers and static libraries aren't in '${PURR_LLVM_ROOT}'. "
                        "Set PURR_LLVM_ROOT to an unpacked LLVM, or turn off PURR_EMBED_LLVM")
endif()

enable_language(CXX)

add_library(purr_cc STATIC "${PROJECT_SOURCE_DIR}/compiler/cli/llvm/cc.cpp")
target_include_directories(purr_cc SYSTEM PRIVATE "${PURR_LLVM_ROOT}/include")
target_include_directories(purr_cc PUBLIC "${PROJECT_SOURCE_DIR}/compiler/cli/llvm")
target_compile_features(purr_cc PRIVATE cxx_std_17)
# As LLVM is built.
target_compile_options(purr_cc PRIVATE -fno-rtti -fno-exceptions)

# Every static library of LLVM, clang, lld and Polly; the linker takes only
# what's used. Not LLVM-C, libclang and the like: those import LLVM's DLLs.
file(GLOB _purr_llvm_libs "${PURR_LLVM_ROOT}/lib/${CMAKE_STATIC_LIBRARY_PREFIX}LLVM*${CMAKE_STATIC_LIBRARY_SUFFIX}"
    "${PURR_LLVM_ROOT}/lib/${CMAKE_STATIC_LIBRARY_PREFIX}clang*${CMAKE_STATIC_LIBRARY_SUFFIX}"
    "${PURR_LLVM_ROOT}/lib/${CMAKE_STATIC_LIBRARY_PREFIX}lld*${CMAKE_STATIC_LIBRARY_SUFFIX}"
    "${PURR_LLVM_ROOT}/lib/${CMAKE_STATIC_LIBRARY_PREFIX}Polly*${CMAKE_STATIC_LIBRARY_SUFFIX}")
list(FILTER _purr_llvm_libs EXCLUDE REGEX "/(lib)?(LLVM-C|LLVM|clang|clang-cpp|LTO|Remarks)\\.[a-z]+$")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # GNU ld reads each library once, and LLVM's depend on each other in circles.
    list(JOIN _purr_llvm_libs "," _purr_llvm_group)
    target_link_libraries(purr_cc PUBLIC "$<LINK_GROUP:RESCAN,${_purr_llvm_group}>")
    # purr runs on systems with an older C++ library than the one it's built with.
    target_link_options(purr_cc INTERFACE -static-libstdc++ -static-libgcc)
    if(PURR_LINUX_SYSROOT)
        target_sources(purr_cc PRIVATE "${PROJECT_SOURCE_DIR}/compiler/cli/llvm/glibc_2_31.c")
    endif()
else()
    target_link_libraries(purr_cc PUBLIC ${_purr_llvm_libs})
endif()
if(NOT WIN32)
    find_package(Threads REQUIRED)
    target_link_libraries(purr_cc PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
endif()
if(APPLE)
    # LLVM's macOS release holds its libraries as LLVM bitcode (it's built with
    # ThinLTO), which Apple's linker can't read. Its own lld can, and caches
    # the code it makes from them.
    if(NOT EXISTS "${PURR_LLVM_ROOT}/bin/ld64.lld")
        message(FATAL_ERROR "LLVM's lld is missing from ${PURR_LLVM_ROOT}/bin, and macOS needs it to link purr")
    endif()
    target_link_options(purr_cc INTERFACE -fuse-ld=lld "--ld-path=${PURR_LLVM_ROOT}/bin/ld64.lld"
        "LINKER:-cache_path_lto,${CMAKE_BINARY_DIR}/lto-cache")
    # They're built for macOS 14, so a purr with them in it is for that one on, unlike the games it builds.
    # The last of two such options counts.
    set(PURR_LLVM_MACOS 14.0)
    target_compile_options(purr_cc PRIVATE -mmacosx-version-min=${PURR_LLVM_MACOS} -Wno-overriding-option)
    target_link_options(purr_cc INTERFACE -mmacosx-version-min=${PURR_LLVM_MACOS} -Wno-overriding-option)
endif()

# purr is nearly all LLVM, so how it's linked decides how big it is. Windows'
# linker (lld-link) leaves out what nothing reaches and keeps one of the
# functions that are the same code by itself, and a program there has no table
# of its functions' names. The others have to be told each. Not in a build to
# debug.
set(_purr_small "$<CONFIG:Release,MinSizeRel>")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_options(purr_cc INTERFACE "$<${_purr_small}:LINKER:--gc-sections,-s>")
    # Folding functions takes lld (GNU ld has none of it), where clang finds one.
    include(CheckLinkerFlag)
    check_linker_flag(CXX -fuse-ld=lld PURR_LLD_LINKS)
    if(PURR_LLD_LINKS)
        target_link_options(purr_cc INTERFACE -fuse-ld=lld "$<${_purr_small}:LINKER:--icf=safe>")
    endif()
elseif(APPLE)
    # Nothing loads into purr, so it exports nothing, which makes every name
    # one the table can leave out.
    target_link_options(purr_cc INTERFACE "$<${_purr_small}:LINKER:-dead_strip,-x,-no_exported_symbols,--icf=safe>")
endif()

# LLVM's releases are built with zlib and zstd, and on Windows with libxml2
# (for lld's manifests), without including them: build them for purr, only as
# the static libraries. A function, so these settings stay local.
include(FetchContent)
FetchContent_Declare(purr_zlib
    URL https://github.com/madler/zlib/releases/download/v1.3.2/zlib-1.3.2.tar.gz
    URL_HASH SHA256=bb329a0a2cd0274d05519d61c667c062e06990d72e125ee2dfa8de64f0119d16
    DOWNLOAD_EXTRACT_TIMESTAMP ON)
FetchContent_Declare(purr_zstd
    URL https://github.com/facebook/zstd/releases/download/v1.5.7/zstd-1.5.7.tar.gz
    URL_HASH SHA256=eb33e51f49a15e023950cd7825ca74a4a2b43db8354825ac24fc1b7ee09e6fa3
    DOWNLOAD_EXTRACT_TIMESTAMP ON
    SOURCE_SUBDIR build/cmake)
FetchContent_Declare(purr_libxml2
    URL https://download.gnome.org/sources/libxml2/2.15/libxml2-2.15.4.tar.xz
    URL_HASH SHA256=98087fd181d9070724f3fbc65c7377db03038eb92bd882374daff44940138821
    DOWNLOAD_EXTRACT_TIMESTAMP ON)
function(purr_add_llvm_dependencies)
    set(BUILD_SHARED_LIBS OFF)
    set(ZLIB_BUILD_SHARED OFF)
    set(ZLIB_BUILD_TESTING OFF)
    set(ZLIB_INSTALL OFF)
    set(ZSTD_BUILD_SHARED OFF)
    set(ZSTD_BUILD_PROGRAMS OFF)
    set(ZSTD_BUILD_TESTS OFF)
    set(ZSTD_LEGACY_SUPPORT OFF)
    set(ZSTD_MULTITHREAD_SUPPORT OFF)
    FetchContent_MakeAvailable(purr_zlib purr_zstd)
    target_compile_options(zlibstatic PRIVATE -w)
    target_compile_options(libzstd_static PRIVATE -w)
    target_link_libraries(purr_cc PUBLIC zlibstatic libzstd_static)
    # They're in purr, so their licenses are in the package (zstd's BSD one,
    # of its BSD-or-GPLv2 choice).
    install(FILES "${purr_zlib_SOURCE_DIR}/LICENSE" DESTINATION licenses/zlib COMPONENT purr)
    install(FILES "${purr_zstd_SOURCE_DIR}/LICENSE" DESTINATION licenses/zstd COMPONENT purr)
    if(WIN32)
        foreach(feature CATALOG DEBUG HTML ICONV MODULES PROGRAMS TESTS)
            set(LIBXML2_WITH_${feature} OFF)
        endforeach()
        FetchContent_MakeAvailable(purr_libxml2)
        target_compile_options(LibXml2 PRIVATE -w)
        target_link_libraries(purr_cc PUBLIC LibXml2 ntdll version)
        install(FILES "${purr_libxml2_SOURCE_DIR}/Copyright" DESTINATION licenses/libxml2 COMPONENT purr)
    endif()
endfunction()
purr_add_llvm_dependencies()

# The licenses of what purr links of LLVM, and of clang's headers below: the
# release's archive has none, so they come from the source it was built from
# (the llvmorg-<version> tag), pinned like the archive. LLVM, clang and lld
# each have one, and LLVM's Support library has two others' code with their
# own (BLAKE3, and the BSD regex). A new version needs new hashes here.
set(_purr_llvm_licenses
    llvm llvm/LICENSE.TXT 8d85c1057d742e597985c7d4e6320b015a9139385cff4cbae06ffc0ebe89afee
    clang clang/LICENSE.TXT ebcd9bbf783a73d05c53ba4d586b8d5813dcdf3bbec50265860ccc885e606f47
    lld lld/LICENSE.TXT f7891568956e34643eb6a0db1462db30820d40d7266e2a78063f2fe233ece5a0
    llvm/BLAKE3 llvm/lib/Support/BLAKE3/LICENSE 6a94bedb8b707ed97f6e310d0d015ab14e0683ffa0a612b02958581b9cc9fc0e
    llvm llvm/lib/Support/COPYRIGHT.regex 0424e57d4303164dc59a8509c20dae0518b853692e5c2b0e98b11816fdbc97c7)
get_filename_component(_purr_llvm_license_dir "${PROJECT_SOURCE_DIR}/build/llvm-${PURR_LLVM_VERSION}/licenses" ABSOLUTE)
while(_purr_llvm_licenses)
    list(POP_FRONT _purr_llvm_licenses _purr_name _purr_path _purr_hash)
    get_filename_component(_purr_file "${_purr_path}" NAME)
    set(_purr_local "${_purr_llvm_license_dir}/${_purr_name}/${_purr_file}")
    # A file that's there with this hash isn't downloaded again.
    file(DOWNLOAD "https://raw.githubusercontent.com/llvm/llvm-project/llvmorg-${PURR_LLVM_VERSION}/${_purr_path}"
        "${_purr_local}" EXPECTED_HASH SHA256=${_purr_hash} STATUS _purr_status)
    list(GET _purr_status 0 _purr_code)
    if(NOT _purr_code EQUAL 0)
        message(FATAL_ERROR "Downloading LLVM's ${_purr_path} failed: ${_purr_status}")
    endif()
    install(FILES "${_purr_local}" DESTINATION "licenses/${_purr_name}" COMPONENT purr)
endwhile()

# clang's own headers, but not those for what purr never builds for: other
# CPUs (it builds for x86-64 and arm64, the machine's and Android's, and the
# web), GPUs, OpenCL and HLSL, MSVC's compatibility outside Windows, and the
# runtimes the package doesn't have (sanitizers, OpenMP, profiling, XRay).
set(_purr_clang_unneeded cuda_wrappers fuzzer llvm_libc_wrappers llvm_offload_wrappers openmp_wrappers ppc_wrappers
    profile sanitizer xray zos_wrappers "__clang_cuda_*" "__clang_gpu_*" "__clang_hip_*" "__clang_spirv_*" altivec.h
    amo.h amdgpuintrin.h amdhsa_abi.h andes_vector.h gpuintrin.h "hexagon_*" hvx_hexagon_protos.h "hlsl*" htmintrin.h
    htmxlintrin.h larchintrin.h lasxintrin.h lsxintrin.h msa.h nvptxintrin.h omp.h ompx.h "opencl-c*" "riscv_*"
    s390intrin.h sifive_vector.h spirvintrin.h vecintrin.h "velintrin*" arm_cde.h arm_cmse.h arm_mve.h)
if(NOT WIN32)
    list(APPEND _purr_clang_unneeded intrin.h intrin0.h vadefs.h yvals_core.h armintr.h arm64intr.h)
endif()
if(NOT APPLE)
    list(APPEND _purr_clang_unneeded ptrauth.h)
endif()
set(_purr_clang_excludes "")
foreach(name IN LISTS _purr_clang_unneeded)
    list(APPEND _purr_clang_excludes PATTERN "${name}" EXCLUDE)
endforeach()
install(DIRECTORY "${PURR_LLVM_ROOT}/lib/clang/${_purr_llvm_major}/include"
    DESTINATION "lib/clang/${_purr_llvm_major}" COMPONENT purr ${_purr_clang_excludes})
