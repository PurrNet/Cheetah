# Instrument the engine, platform, generated games and build/test tools together.
option(PURR_SANITIZE "Build native tests with ASan (and UBSan on Linux/macOS)" OFF)
option(PURR_SANITIZE_THREAD "Build native tests with TSan (Linux and macOS: the tsan preset)" OFF)
if(PURR_SANITIZE AND PURR_SANITIZE_THREAD)
    message(FATAL_ERROR "PURR_SANITIZE and PURR_SANITIZE_THREAD can't be in one build. Use the sanitize preset for one and "
        "the tsan preset (build/tsan) for the other.")
endif()
# The thread sanitizer (the tsan preset): data races and lock order in the programs that start
# threads, which carry the label `threads` (cmake/ThreadTests.cmake)
if(PURR_SANITIZE_THREAD)
    if(WIN32 OR PURR_WEB OR PURR_ANDROID OR CMAKE_CROSSCOMPILING)
        message(FATAL_ERROR "PURR_SANITIZE_THREAD only works on Linux and macOS. On Windows, configure the tsan preset in WSL, in "
            "its own build folder.")
    endif()
    configure_file("${CMAKE_CURRENT_LIST_DIR}/sanitizer_test_environment.cmake.in"
        "${CMAKE_BINARY_DIR}/sanitizer_test_environment.cmake" @ONLY)
    set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES
        "${CMAKE_BINARY_DIR}/sanitizer_test_environment.cmake")
    add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
    add_link_options(-fsanitize=thread)
    # As the sanitize preset has them: whose heaps a task may change, and the parents purrc reckoned
    add_compile_definitions(PURR_HEAP_CHECKS=1 PURR_PARENT_CHECKS=1)
    return()
endif()
if(NOT PURR_SANITIZE)
    return()
endif()
if(PURR_WEB OR PURR_ANDROID OR CMAKE_CROSSCOMPILING OR MINGW)
    message(FATAL_ERROR "PURR_SANITIZE only works for native desktop tests. Use the sanitize preset with the native clang toolchain.")
endif()

set(purr_sanitizers address,undefined)
if(WIN32)
    set(purr_sanitizers address)
    # /OPT:REF otherwise enables lld-link's identical/tail data folding too.
    # Folding ASan-padded literals can alias different-sized narrow/wide
    # strings or place an empty string in another global's poisoned redzone.
    add_link_options("LINKER:/OPT:NOICF")
    # Instrumented fixture frames can exceed Windows' 1 MiB stack (the rewind
    # fixture alone needs 0x10a5f8 bytes). Reserve room for ASan's stack overhead;
    # ordinary game builds retain their platform's normal stack limit.
    add_link_options("LINKER:/STACK:8388608")

    # Ask the selected compiler, not PATH or a hard-coded LLVM version. Some
    # Windows LLVM distributions return a nonexistent --print-runtime-dir;
    # --print-file-name also finds their legacy lib/windows runtime layout.
    set(purr_sanitizer_target_args)
    if(CMAKE_C_COMPILER_TARGET)
        list(APPEND purr_sanitizer_target_args "--target=${CMAKE_C_COMPILER_TARGET}")
    endif()
    execute_process(COMMAND "${CMAKE_C_COMPILER}" ${purr_sanitizer_target_args} -dumpmachine
        OUTPUT_VARIABLE purr_sanitizer_triple OUTPUT_STRIP_TRAILING_WHITESPACE
        COMMAND_ERROR_IS_FATAL ANY)
    if(purr_sanitizer_triple MATCHES "^(x86_64|amd64)-")
        set(purr_sanitizer_arch x86_64)
    elseif(purr_sanitizer_triple MATCHES "^i[3-6]86-")
        set(purr_sanitizer_arch i386)
    elseif(purr_sanitizer_triple MATCHES "^(aarch64|arm64)-")
        set(purr_sanitizer_arch aarch64)
    else()
        message(FATAL_ERROR "No Windows ASan runtime name is known for ${purr_sanitizer_triple}.")
    endif()
    set(purr_asan_dll)
    foreach(name "clang_rt.asan_dynamic-${purr_sanitizer_arch}.dll" clang_rt.asan_dynamic.dll)
        execute_process(COMMAND "${CMAKE_C_COMPILER}" ${purr_sanitizer_target_args} "--print-file-name=${name}"
            OUTPUT_VARIABLE candidate OUTPUT_STRIP_TRAILING_WHITESPACE
            COMMAND_ERROR_IS_FATAL ANY)
        if(IS_ABSOLUTE "${candidate}" AND EXISTS "${candidate}")
            file(TO_CMAKE_PATH "${candidate}" purr_asan_dll)
            break()
        endif()
    endforeach()
    if(NOT purr_asan_dll)
        message(FATAL_ERROR "The selected clang has no Windows AddressSanitizer runtime. Install LLVM with compiler-rt, or set LLVM_ROOT to one, then configure again.")
    endif()

    # DLL lookup beside the executable also covers purrc/spirv build commands
    # and direct test invocations, without changing the developer's PATH.
    file(COPY "${purr_asan_dll}" DESTINATION "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
    foreach(config IN LISTS CMAKE_CONFIGURATION_TYPES)
        file(COPY "${purr_asan_dll}" DESTINATION "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/${config}")
    endforeach()
    get_filename_component(purr_asan_runtime_dir "${purr_asan_dll}" DIRECTORY)
    get_filename_component(purr_asan_compiler_dir "${CMAKE_C_COMPILER}" DIRECTORY)
    find_program(purr_asan_symbolizer NAMES llvm-symbolizer
        PATHS "${purr_asan_compiler_dir}" NO_DEFAULT_PATH NO_CACHE REQUIRED)

    message(STATUS "Windows AddressSanitizer: ${purr_asan_dll}")
endif()
# CLI integration tests copy executables into scratch installations. CTest's
# environment reaches those children too, including ctest --test-dir runs.
configure_file("${CMAKE_CURRENT_LIST_DIR}/sanitizer_test_environment.cmake.in"
    "${CMAKE_BINARY_DIR}/sanitizer_test_environment.cmake" @ONLY)
set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES
    "${CMAKE_BINARY_DIR}/sanitizer_test_environment.cmake")
add_compile_options("-fsanitize=${purr_sanitizers}" -fno-omit-frame-pointer -fno-sanitize-recover=all)
add_link_options("-fsanitize=${purr_sanitizers}")
# Each system's task says whose heaps it may change, and the runtime ends the
# program when it changes another's (purr/heap.h, purr_heaps_allow): what the
# schedule's waits rest on, checked wherever these tests run a tick.
add_compile_definitions(PURR_HEAP_CHECKS=1)
# A game one of whose systems has Transform.position compiled as localPosition holds each tick's parent links
# against what purrc reckoned no entity of the system's could be under, and ends the program on one that doesn't
# fit (the generated purr_parents_fit): what that compiling rests on, checked wherever these tests run a tick.
add_compile_definitions(PURR_PARENT_CHECKS=1)
# A chunk a [Rests] system would leave alone, as nothing it goes by was written, is run all the same, and one that changes
# ends the program (purr/rest.h). The thread sanitizer's build leaves them alone, as a game does.
add_compile_definitions(PURR_REST_CHECKS=1)
# What a row, a handler or a view left in the scratch area is overwritten as it goes back to a mark, so that something
# that still reads it shows: a list of an object that was its row's own, say (purr/store.h, PURR_STORE_FRESH).
add_compile_definitions(PURR_SCRATCH_CHECKS=1)
