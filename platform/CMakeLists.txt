# The platform layer: what a simulation needs of the machine it runs on, and
# nothing a player sees or hears. The frame loop of a run with no window, the
# standard host (include/purr/host.h), a game inside another program's frame
# (include/purr/embed.h), threads, files, sockets, rooms and WebRTC, the log,
# hot reloading. The window, the renderer, text and sound are the program's
# that the game runs inside. Hosts link it; the simulation never does.
file(GLOB PURR_PLATFORM_SOURCES CONFIGURE_DEPENDS src/*.c)
if(NOT PURR_WEB)
    # WebRTC for rooms on desktop (src/rtc/rtc.h); the web has the browser's.
    file(GLOB PURR_RTC_SOURCES CONFIGURE_DEPENDS src/rtc/*.c)
    list(APPEND PURR_PLATFORM_SOURCES ${PURR_RTC_SOURCES})
else()
    # Of it, the ciphers and keys a joining player's proof goes sealed by (src/gate.c), and the JSON a Consensus room's
    # ticket comes in (src/consensus.c)
    list(APPEND PURR_PLATFORM_SOURCES src/rtc/crypto.c src/rtc/p256.c src/rtc/json.c)
endif()

add_library(purr_platform STATIC ${PURR_PLATFORM_SOURCES})
# The log names the version a crash was in (src/log.c): that file alone, so a new version rebuilds no other
set_source_files_properties(src/log.c PROPERTIES COMPILE_DEFINITIONS "PURR_VERSION=\"${PURR_VERSION}\"")
# The sanitizer builds hold every view packet against one written whole (src/embed.c, check_kept), and what a packet of
# the shown entities keeps of the last one against what copying it gives (src/embed_shown.c)
if(PURR_SANITIZE OR PURR_SANITIZE_THREAD)
    set_source_files_properties(src/embed.c src/embed_shown.c PROPERTIES COMPILE_DEFINITIONS PURR_PACKET_CHECKS=1)
endif()
# Hosts go through include/ only.
target_include_directories(purr_platform PUBLIC include PRIVATE src)
target_link_libraries(purr_platform PUBLIC purr)
if(WIN32)
    target_link_libraries(purr_platform PUBLIC ws2_32 secur32) # UDP, for sessions; TLS, for the relay
elseif(APPLE OR PURR_IOS)
    target_link_libraries(purr_platform PUBLIC "-framework Security" "-framework CoreFoundation") # TLS, for the relay
endif()
if(NOT WIN32 AND NOT PURR_WEB AND NOT PURR_ANDROID) # Android's are in its C library
    # Threads for ticks (src/jobs.c)
    find_package(Threads REQUIRED)
    target_link_libraries(purr_platform PUBLIC Threads::Threads)
endif()
# Hot reloading loads the game's library (src/reload.c).
target_link_libraries(purr_platform PUBLIC ${CMAKE_DL_LIBS})

if(PURR_WEB)
    # The page's JavaScript (web/purr.js) provides frames, files, rooms and
    # threads (web/purr_web.h), each an import of its own.
    target_include_directories(purr_platform PUBLIC web)
    target_link_options(purr_platform INTERFACE -Wl,--allow-undefined)
endif()

# The fetch of an engine's own purr (editor/get_purr.h), for what an engine's editor loads before purr is there: Godot's
# extension and Unreal's native library. No game has it.
if(NOT PURR_WEB AND NOT PURR_ANDROID AND NOT PURR_IOS)
    add_library(purr_get STATIC EXCLUDE_FROM_ALL editor/get_purr.c editor/unpack.c src/http.c src/rtc/json.c src/rtc/net.c
        src/rtc/tls.c "${PROJECT_SOURCE_DIR}/compiler/cli/inflate.c")
    target_include_directories(purr_get PUBLIC editor PRIVATE src "${PROJECT_SOURCE_DIR}/compiler/cli")
    target_link_libraries(purr_get PUBLIC purr_flags purr_pic ${CMAKE_DL_LIBS})
    set_target_properties(purr_get PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)
    if(WIN32)
        target_link_libraries(purr_get PUBLIC ws2_32 secur32)
    elseif(APPLE)
        target_link_libraries(purr_get PUBLIC "-framework Security" "-framework CoreFoundation") # TLS: src/rtc/tls.c
    endif()
    if(NOT WIN32)
        find_package(Threads REQUIRED)
        target_link_libraries(purr_get PUBLIC Threads::Threads)
    endif()
    if(PURR_NODE)
        # Every case of C10_fetch_faults, against tools/fetch_conformance.mjs on this machine
        add_executable(purr_get_tests tests/get_purr.c)
        target_link_libraries(purr_get_tests PRIVATE purr_get)
        add_test(NAME purr_get COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/get_purr.mjs" "$<TARGET_FILE:purr_get_tests>")
        set_tests_properties(purr_get PROPERTIES TIMEOUT 120)
    endif()
endif()

# In the package, the platform layer is prebuilt: purr links games with it,
# native, web or Android.
install(DIRECTORY include/purr DESTINATION include COMPONENT purr)
install(FILES web/shell.html DESTINATION web COMPONENT purr)
if(PURR_NODE)
    add_test(NAME purr_web_runtime COMMAND "${PURR_NODE}" --test "${PROJECT_SOURCE_DIR}/cmake/web_runtime.test.mjs")
    add_test(NAME purr_page_host COMMAND "${PURR_NODE}" --test "${PROJECT_SOURCE_DIR}/cmake/page_host.test.mjs")
    add_test(NAME purr_web_test_shell COMMAND "${PURR_NODE}" --test "${PROJECT_SOURCE_DIR}/cmake/web_test_shell.test.mjs")
endif()
if(PURR_WEB)
    set(PURR_PACKAGE_LIBS lib/web)
    install(FILES web/purr.js web/purr.release.js DESTINATION web COMPONENT purr)
    install(FILES third_party/fflate/LICENSE DESTINATION licenses/fflate COMPONENT purr)
    # The C library purr links web games with, from cmake/wasi-toolchain.cmake:
    # only what its target's C programs use (threads are in libc.a). Games are
    # C, so not the C++ headers.
    install(DIRECTORY "${PURR_WASI_SYSROOT}/include/${PURR_WASI_TARGET}" DESTINATION wasi/sysroot/include COMPONENT purr
        PATTERN c++ EXCLUDE)
    install(FILES "${PURR_WASI_SYSROOT}/lib/${PURR_WASI_TARGET}/crt1-command.o"
        "${PURR_WASI_SYSROOT}/lib/${PURR_WASI_TARGET}/libc.a" "${PURR_WASI_SYSROOT}/lib/${PURR_WASI_TARGET}/libm.a"
        DESTINATION wasi/sysroot/lib/${PURR_WASI_TARGET} COMPONENT purr)
    install(FILES "${PURR_WASI_BUILTINS}" DESTINATION wasi RENAME libclang_rt.builtins.a COMPONENT purr)
    install(DIRECTORY "${PURR_WASI_LICENSES}/" DESTINATION licenses COMPONENT purr)
    # Managed matches are reactors with isolated, non-shared memory, rather
    # than browser programs using wasi-threads.
    install(DIRECTORY "${PURR_WASI_SYSROOT}/include/wasm32-wasip1" DESTINATION wasi/sysroot/include COMPONENT purr
        PATTERN c++ EXCLUDE)
    install(FILES "${PURR_WASI_SYSROOT}/lib/wasm32-wasip1/crt1-reactor.o"
        "${PURR_WASI_SYSROOT}/lib/wasm32-wasip1/libc.a" "${PURR_WASI_SYSROOT}/lib/wasm32-wasip1/libm.a"
        DESTINATION wasi/sysroot/lib/wasm32-wasip1 COMPONENT purr)
elseif(MINGW)
    # purr builds Windows games for MinGW, with this C runtime (see
    # cmake/mingw-toolchain.cmake): every C header, since a game's C can include
    # any of Windows', and only the libraries games link (compiler/cli/build.c).
    # Not the C++ headers (the Windows Runtime's C++ library's too), nor the
    # interface definitions and type libraries, which only MIDL and C++ read.
    set(PURR_PACKAGE_LIBS lib/native)
    set(mingw_target "${PURR_MINGW_SYSROOT}/x86_64-w64-mingw32")
    install(DIRECTORY "${mingw_target}/include" DESTINATION mingw/sysroot/x86_64-w64-mingw32 COMPONENT purr
        PATTERN c++ EXCLUDE PATTERN wrl EXCLUDE PATTERN wrl.h EXCLUDE PATTERN "*.hxx" EXCLUDE PATTERN "*.idl" EXCLUDE
        PATTERN "*.tlb" EXCLUDE)
    set(mingw_libs crt2.o dllcrt2.o crtbegin.o crtend.o)
    foreach(lib IN ITEMS mingw32 mingwex moldname msvcrt kernel32 user32 gdi32 shell32 advapi32 ws2_32 secur32 ole32)
        list(APPEND mingw_libs lib${lib}.a)
    endforeach()
    list(TRANSFORM mingw_libs PREPEND "${mingw_target}/lib/")
    install(FILES ${mingw_libs} DESTINATION mingw/sysroot/x86_64-w64-mingw32/lib COMPONENT purr)
    install(FILES "${PURR_MINGW_BUILTINS}" DESTINATION mingw COMPONENT purr)
    install(DIRECTORY "${PURR_MINGW_LICENSES}/" DESTINATION licenses COMPONENT purr)
elseif(PURR_ANDROID)
    set(PURR_PACKAGE_LIBS lib/android/${PURR_ANDROID_ABI})
elseif(PURR_LINUX_SYSROOT)
    # purr builds Linux games against this C library (see cmake/linux-toolchain.cmake), on every system. A component of
    # its own: what another system's package takes of a Linux build is this, and not its programs.
    install(FILES $<TARGET_FILE:purr_platform> DESTINATION lib/linux COMPONENT purr_linux)
    install(DIRECTORY "${PURR_LINUX_SYSROOT}" DESTINATION linux COMPONENT purr_linux)
    install(FILES "${PURR_LINUX_BUILTINS}" DESTINATION linux COMPONENT purr_linux)
    install(DIRECTORY "${PURR_LINUX_LICENSES}/" DESTINATION licenses COMPONENT purr_linux)
elseif(NOT WIN32 AND NOT PURR_IOS)
    set(PURR_PACKAGE_LIBS lib/native)
endif()
# On Windows, only the MinGW build's platform layer goes in the package.
if(PURR_PACKAGE_LIBS)
    install(FILES $<TARGET_FILE:purr_platform> DESTINATION ${PURR_PACKAGE_LIBS} COMPONENT purr)
endif()
# ...and its sources, for a player that's compiled where purr isn't (another engine's iOS project takes the
# platform layer as files).
if((PURR_PACKAGE_LIBS OR PURR_LINUX_SYSROOT) AND NOT PURR_WEB AND NOT PURR_ANDROID)
    install(DIRECTORY src/ DESTINATION src/platform/src COMPONENT purr
        FILES_MATCHING PATTERN "*.c" PATTERN "*.h" PATTERN "*.inc")
endif()

if(PURR_IOS)
    # The tests the simulator runs, and nothing else of this file: the rest are desktop hosts' or Node's
    include(tests/ios.cmake)
    return()
endif()

# Carrying a world over to a build whose data layout changed, for hot
# reloading: on layouts written by hand, and on a game's, as purrc describes it.
purr_add_game(purr_platform_migrate SOURCES tests/migrate.purr NAME game LAYOUT
    HOST tests/migrate.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_migrate PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_platform_migrate PRIVATE purr_platform)
add_test(NAME purr_platform_migrate COMMAND purr_platform_migrate)

# ...and what a game's lists, maps, sets, arrays and grids hold: one game built twice, its enums and structs changed in
# between. The first keeps its match in a file, and the second goes on with it. And the same of a game whose places share
# objects, some of which only one of the builds shares; and a build after that also hides some of that match from players.
foreach(game held objects)
    set(before before)
    set(after after)
    if(game STREQUAL "objects")
        set(before objects_before)
        set(after objects_after objects_hides)
    endif()
    foreach(build ${before} ${after})
        set(sources tests/held/${build}.purr)
        if(build STREQUAL "objects_hides")
            set(sources tests/held/objects_after.purr tests/held/objects_hides.purr)
        endif()
        purr_add_game(purr_platform_held_${build} SOURCES ${sources} tests/held/${game}.purr NAME game LAYOUT
            HOST tests/held/held.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
        target_include_directories(purr_platform_held_${build} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
        target_link_libraries(purr_platform_held_${build} PRIVATE purr_platform)
        target_compile_definitions(purr_platform_held_${build} PRIVATE "HELD_KEPT=\"${game}.kept\"")
        if(PURR_ANDROID) # Each program runs in a device folder of its own: the match goes through this folder (run_android.mjs)
            add_test(NAME purr_platform_held_${build} COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} --fixture ${game}.kept
                "$<TARGET_FILE:purr_platform_held_${build}>" WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
        else()
            add_test(NAME purr_platform_held_${build} COMMAND purr_platform_held_${build}
                WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
        endif()
        set_tests_properties(purr_platform_held_${build} PROPERTIES TIMEOUT 400) # 25 s with sanitizers on Linux, over 120 on Windows
    endforeach()
    target_compile_definitions(purr_platform_held_${before} PRIVATE HELD_BEFORE)
    set_tests_properties(purr_platform_held_${before} PROPERTIES FIXTURES_SETUP purr_${game}_match)
    foreach(build ${after})
        set_tests_properties(purr_platform_held_${build} PROPERTIES FIXTURES_REQUIRED purr_${game}_match)
    endforeach()
endforeach()
target_compile_definitions(purr_platform_held_objects_hides PRIVATE HELD_HIDES)
# ...and each kind of value from a build that keeps it one way to a build that keeps it another: as it is, or as an object
# that says nothing of itself, when it was made, which one it is, or both. Each goes on with the match of every one
file(READ tests/held/kinds.purr kinds)
string(REGEX REPLACE "// plain values:[^\n]*" "// Every one is a plain value" kinds "${kinds}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/held/kinds.purr")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/kinds_plain/kinds.purr" CONTENT "${kinds}" @ONLY NEWLINE_STYLE LF)
if(NOT PURR_ANDROID) # (A program has a device folder of its own there, and gets one file: see above)
    foreach(build plain stored lent plain_hides hides hides_lent)
        set(sources tests/held/kinds.purr)
        set(stored OBJECTS_STORED)
        if(build MATCHES "plain")
            set(sources "${CMAKE_CURRENT_BINARY_DIR}/kinds_plain/kinds.purr")
            set(stored)
        endif()
        foreach(part lent hides)
            if(build MATCHES "${part}")
                list(APPEND sources tests/held/kinds_${part}.purr)
            endif()
        endforeach()
        purr_add_game(purr_platform_kinds_${build} ${stored} SOURCES ${sources} NAME game LAYOUT
            HOST tests/held/kinds.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
        target_include_directories(purr_platform_kinds_${build} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
        target_link_libraries(purr_platform_kinds_${build} PRIVATE purr_platform)
        target_compile_definitions(purr_platform_kinds_${build} PRIVATE "KINDS_BUILD=\"${build}\"")
        add_test(NAME purr_platform_kinds_${build}_keeps COMMAND purr_platform_kinds_${build} keeps
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
        add_test(NAME purr_platform_kinds_${build} COMMAND purr_platform_kinds_${build} carried
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
        set_tests_properties(purr_platform_kinds_${build}_keeps PROPERTIES FIXTURES_SETUP purr_kinds TIMEOUT 60)
        set_tests_properties(purr_platform_kinds_${build} PROPERTIES FIXTURES_REQUIRED purr_kinds TIMEOUT 60)
    endforeach()
endif()

# ...and the numbers a build gives its assets, what is in them and its scenes, the same way: the second numbers them otherwise
# ...also where they're in an object of the match's: objects_before and objects_after keep every class's value as one,
# objects_from_plain goes on with the match of a build that keeps none so, and plain_from_objects the other way round
file(READ tests/numbered/numbered.purr numbered)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/numbered/numbered.purr")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/numbered_objects/numbered.purr" CONTENT "${numbered}// plain values:\n" @ONLY NEWLINE_STYLE LF)
foreach(build before after objects_before objects_after objects_from_plain plain_from_objects)
    set(game tests/numbered/numbered.purr)
    set(numbers after)
    set(kept numbered.kept)
    set(stored)
    set(defines)
    if(build MATCHES "before")
        set(numbers before)
        set(defines NUMBERED_BEFORE)
    endif()
    if(build MATCHES "^objects")
        set(game "${CMAKE_CURRENT_BINARY_DIR}/numbered_objects/numbered.purr")
        set(stored OBJECTS_STORED)
        list(APPEND defines NUMBERED_OBJECTS)
    endif()
    if(build MATCHES "objects_before|objects_after|from_objects")
        set(kept numbered_objects.kept)
    endif()
    purr_add_game(purr_platform_numbered_${build} ${stored} SOURCES tests/numbered/${numbers}.purr ${game} NAME game LAYOUT
        HOST tests/numbered/numbered.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_compile_definitions(purr_platform_numbered_${build} PRIVATE ${defines} "KEPT=\"${kept}\"")
    target_include_directories(purr_platform_numbered_${build} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_link_libraries(purr_platform_numbered_${build} PRIVATE purr_platform)
    if(PURR_ANDROID)
        add_test(NAME purr_platform_numbered_${build} COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} --fixture ${kept}
            "$<TARGET_FILE:purr_platform_numbered_${build}>" WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    else()
        add_test(NAME purr_platform_numbered_${build} COMMAND purr_platform_numbered_${build}
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    endif()
    if(build MATCHES "before")
        set_tests_properties(purr_platform_numbered_${build} PROPERTIES FIXTURES_SETUP purr_${kept})
    else()
        set_tests_properties(purr_platform_numbered_${build} PROPERTIES FIXTURES_REQUIRED purr_${kept})
    endif()
endforeach()

# The watching page's reloads (web/purr.js), with fetch and instantiation the test's: Node alone
if(PURR_NODE)
    add_test(NAME purr_platform_reload_web
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/reload_web.mjs")
endif()

# Ticks on every core, against ticks on one thread
purr_add_game(purr_platform_jobs SOURCES tests/jobs.purr tests/jobs_tasks.c NAME game
    HOST tests/jobs.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_jobs PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_platform_jobs PRIVATE purr_platform)
add_test(NAME purr_platform_jobs COMMAND purr_platform_jobs)
set_tests_properties(purr_platform_jobs PROPERTIES TIMEOUT 120)
purr_threads_test(purr_platform_jobs)
# A worker's getenv as the program's first, alone (platform/tests/jobs.c)
add_test(NAME purr_platform_jobs_environment COMMAND purr_platform_jobs jobs_a_worker_reads_the_environment_first)
set_tests_properties(purr_platform_jobs_environment PROPERTIES TIMEOUT 30 PASS_REGULAR_EXPRESSION "ok   jobs_a_worker_reads_the_environment_first")
purr_threads_test(purr_platform_jobs_environment purr_platform_jobs)

# Purr inside another program's frame (purr/embed.h)
purr_add_game(purr_platform_embed SOURCES tests/embed.purr tests/embed.tprefab NAME game EMBED
    HOST tests/embed.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
target_link_libraries(purr_platform_embed PRIVATE purr_platform)
# Built on the web too, where it needs a page's imports (purr.js), which Node's WASI runner hasn't
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed COMMAND purr_platform_embed)
    set_tests_properties(purr_platform_embed PROPERTIES TIMEOUT 60)
endif()

# Its frames on a thread beside the program's (purr_embed_frame_begin), which a page has none of
if(NOT PURR_WEB)
    purr_add_game(purr_platform_embed_beside SOURCES tests/embed.purr tests/embed.tprefab NAME game EMBED
        HOST tests/embed_beside.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    # ...and in a game whose ticks run beside its views (ticksAlongsideViews)
    purr_add_game(purr_platform_embed_beside_views SOURCES tests/embed.purr tests/embed.tprefab NAME game EMBED DEFINES ALONGSIDE
        HOST tests/embed_beside.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    foreach(beside purr_platform_embed_beside purr_platform_embed_beside_views)
        target_include_directories(${beside} PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
        target_link_libraries(${beside} PRIVATE purr_platform)
        add_test(NAME ${beside} COMMAND ${beside})
        set_tests_properties(${beside} PROPERTIES TIMEOUT 120)
        purr_threads_test(${beside})
    endforeach()
endif()

# The desync check: a match whose C reads something besides its world, found when its ticks are run again
purr_add_game(purr_platform_embed_desync SOURCES tests/embed_desync.purr NAME game EMBED
    HOST tests/embed_desync.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_desync PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
target_link_libraries(purr_platform_embed_desync PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_desync COMMAND purr_platform_embed_desync)
    set_tests_properties(purr_platform_embed_desync PROPERTIES TIMEOUT 60)
    # ...and one whose objects are in a store, which are shown as another program has them
    purr_add_game(purr_platform_embed_desync_stored SOURCES tests/embed_desync.purr NAME game EMBED OBJECTS_STORED
        HOST tests/embed_desync.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purr_platform_embed_desync_stored PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
    target_link_libraries(purr_platform_embed_desync_stored PRIVATE purr_platform)
    add_test(NAME purr_platform_embed_desync_stored COMMAND purr_platform_embed_desync_stored)
    set_tests_properties(purr_platform_embed_desync_stored PROPERTIES TIMEOUT 60)
endif()

# Shared view-packet reader, schema parser, row diff, and command encoder (purr/embed_view.h)
purr_add_game(purr_platform_embed_view SOURCES tests/embed.purr tests/embed.tprefab NAME game EMBED DEV
    HOST tests/embed_view.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_view PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_platform_embed_view PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_view COMMAND purr_platform_embed_view)
    set_tests_properties(purr_platform_embed_view PROPERTIES TIMEOUT 60)
endif()

# Which entities a program shows and what of them changed (purr/embed_shown.h)
add_executable(purr_platform_embed_shown tests/embed_shown.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_shown PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purr_platform_embed_shown PRIVATE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(purr_platform_embed_shown PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_shown COMMAND purr_platform_embed_shown)
    set_tests_properties(purr_platform_embed_shown PROPERTIES TIMEOUT 300) # 9 to over 60 s seen, alone to a slow machine
endif()
if(NOT PURR_ANDROID AND NOT PURR_IOS)
    add_executable(purr_perf_view_diff EXCLUDE_FROM_ALL tests/view_diff_perf.c)
    target_link_libraries(purr_perf_view_diff PRIVATE purr_platform)
endif()

# A match of more kinds of entity than one function of the view packet's goes through (embed_codegen.inc, EMBED_RUN)
purr_add_game(purr_platform_embed_many SOURCES tests/embed_many.purr NAME game EMBED
    HOST tests/embed_many.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_many PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
target_link_libraries(purr_platform_embed_many PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_many COMMAND purr_platform_embed_many)
    set_tests_properties(purr_platform_embed_many PROPERTIES TIMEOUT 60)
endif()

# Text within containers, structs and arrays, as a native host's differ compares it (embed_view.c, shape_equal)
purr_add_game(purr_platform_embed_held SOURCES tests/embed_held.purr NAME game EMBED
    HOST tests/embed_held.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_held PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_platform_embed_held PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_held COMMAND purr_platform_embed_held)
    set_tests_properties(purr_platform_embed_held PROPERTIES TIMEOUT 60)
endif()
# ...and objects that hold themselves
purr_add_game(purr_platform_embed_rings SOURCES "${PROJECT_SOURCE_DIR}/compiler/tests/e2e/objects_ring_given.purr" NAME game EMBED OBJECTS_STORED
    HOST tests/embed_rings.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_rings PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_platform_embed_rings PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_rings COMMAND purr_platform_embed_rings)
    set_tests_properties(purr_platform_embed_rings PROPERTIES TIMEOUT 60)
endif()
# ...with no list between
purr_add_game(purr_platform_embed_own SOURCES "${PROJECT_SOURCE_DIR}/compiler/tests/e2e/objects_own_given.purr" NAME game EMBED
    HOST tests/embed_rings.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_compile_definitions(purr_platform_embed_own PRIVATE OWN_KIND)
target_include_directories(purr_platform_embed_own PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_platform_embed_own PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_own COMMAND purr_platform_embed_own)
    set_tests_properties(purr_platform_embed_own PROPERTIES TIMEOUT 60)
endif()
# ...in any way they can, tied anew each tick
purr_add_game(purr_platform_embed_knots SOURCES tests/embed_knots.purr NAME game EMBED
    HOST tests/embed_knots.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_knots PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_platform_embed_knots PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_knots COMMAND purr_platform_embed_knots)
    set_tests_properties(purr_platform_embed_knots PROPERTIES TIMEOUT 60)
endif()

# What a client doesn't predict (predictionRange), in its view packet and its compiled views: as confirmed
purr_add_game(purr_platform_embed_far SOURCES tests/embed_far.purr NAME game EMBED
    HOST tests/embed_far.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_far PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_platform_embed_far PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_far COMMAND purr_platform_embed_far)
    set_tests_properties(purr_platform_embed_far PROPERTIES TIMEOUT 60)
    purr_add_game(purr_perf_embed_far SOURCES tests/embed_far_perf.purr NAME game EMBED HOST tests/embed_far_perf.c)
    target_link_libraries(purr_perf_embed_far PRIVATE purr_platform)
    set_target_properties(purr_perf_embed_far PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()

# A debugger's change of a field while the match plays, which the handlers that watch it hear on every machine
purr_add_game(purr_platform_embed_edits SOURCES tests/embed_edits.purr NAME game EMBED
    HOST tests/embed_edits.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_edits PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_platform_embed_edits PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_edits COMMAND purr_platform_embed_edits)
    set_tests_properties(purr_platform_embed_edits PROPERTIES TIMEOUT 60)
endif()

# What a match came to, in the packets of the frames after it
purr_add_game(purr_platform_embed_result SOURCES tests/embed_result.purr NAME game EMBED
    HOST tests/embed_result.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_result PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_platform_embed_result PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_result COMMAND purr_platform_embed_result)
    set_tests_properties(purr_platform_embed_result PROPERTIES TIMEOUT 60)
endif()

# One match right after another: nothing this machine kept of the first one's objects is the next one's
purr_add_game(purr_platform_embed_next SOURCES tests/embed_next.purr NAME game EMBED
    HOST tests/embed_next.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_next PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_platform_embed_next PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_next COMMAND purr_platform_embed_next)
    set_tests_properties(purr_platform_embed_next PROPERTIES TIMEOUT 60)
endif()

# Code of the game's that never comes to an end, in a development build: the match ends and the program goes on (purr/endless.h)
purr_add_game(purr_platform_embed_endless SOURCES tests/embed_endless.purr NAME game EMBED DEV
    HOST tests/embed_endless.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_endless PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_platform_embed_endless PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_endless COMMAND purr_platform_embed_endless)
    set_tests_properties(purr_platform_embed_endless PROPERTIES TIMEOUT 180)
endif()

# Packets between players' machines beside the match (purr_embed_send_packet)
purr_add_game(purr_platform_embed_packets SOURCES tests/embed_packets.purr NAME game EMBED
    HOST tests/embed_packets.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_packets PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_platform_embed_packets PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_packets COMMAND purr_platform_embed_packets)
    set_tests_properties(purr_platform_embed_packets PROPERTIES TIMEOUT 60)
endif()

# Every kind of value there is, read and written by its shape (purr_embed_shape, purr_view_writer)
purr_add_game(purr_platform_embed_shapes SOURCES tests/embed_shapes.purr tests/embed_shapes.tprefab NAME game EMBED DEV
    HOST tests/embed_shapes.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_shapes PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_platform_embed_shapes PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_shapes COMMAND purr_platform_embed_shapes)
    set_tests_properties(purr_platform_embed_shapes PROPERTIES TIMEOUT 60)
endif()

# Long work another program starts on Purr's worker threads (purr_embed_work; embed_work_codegen.inc)
purr_add_game(purr_platform_embed_work SOURCES tests/embed_work.purr NAME game EMBED
    HOST tests/embed_work.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_work PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
target_link_libraries(purr_platform_embed_work PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_work COMMAND purr_platform_embed_work)
    set_tests_properties(purr_platform_embed_work PROPERTIES TIMEOUT 120)
    purr_threads_test(purr_platform_embed_work)
endif()

# What the view packet takes as each value a tick ago: read from the same row of the tick before's table where the
# entity's page of slots is the tick before's, looked for where it isn't (embed_codegen.inc, PURR_EMBED_SAME)
purr_add_game(purr_platform_embed_before SOURCES tests/embed_before.purr NAME game EMBED
    HOST tests/embed_before.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_before PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
target_link_libraries(purr_platform_embed_before PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_before COMMAND purr_platform_embed_before)
    set_tests_properties(purr_platform_embed_before PROPERTIES TIMEOUT 120)
endif()

# What a frame's view packet costs to write with a crowd in it: 12,000 entities, standing and walking. It prints the
# cost ([measured]), which means something in an optimized build run by itself, and checks the packet is the crowd's
purr_add_game(purr_platform_embed_crowd SOURCES tests/embed_crowd.purr NAME game EMBED
    HOST tests/embed_crowd.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_crowd PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
target_link_libraries(purr_platform_embed_crowd PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_crowd COMMAND purr_platform_embed_crowd)
    set_tests_properties(purr_platform_embed_crowd PROPERTIES TIMEOUT 120)

    # Same crowd with many layouts and different component offsets, including an interpolated Transform.
    purr_add_game(purr_platform_embed_layouts SOURCES tests/embed_crowd.purr NAME game EMBED DEFINES MANY_LAYOUTS
        HOST tests/embed_crowd.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purr_platform_embed_layouts PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
    target_link_libraries(purr_platform_embed_layouts PRIVATE purr_platform)
    add_test(NAME purr_platform_embed_layouts COMMAND purr_platform_embed_layouts)
    set_tests_properties(purr_platform_embed_layouts PROPERTIES TIMEOUT 120)
endif()

# The match's network from the other program (purr/embed.h): the embed at one end of a match and the engine's own
# server or client at the other, over a carrier the test makes up, which drops, reorders and delays. Built on the
# web too, and run where the embed's own test is
purr_add_game(purr_platform_embed_network SOURCES tests/embed_network.purr NAME game EMBED
    HOST tests/embed_network.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_network PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
target_link_libraries(purr_platform_embed_network PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_network COMMAND purr_platform_embed_network)
    set_tests_properties(purr_platform_embed_network PROPERTIES TIMEOUT 120)
endif()

# A match on this machine's own port that another program has, as the program that waits for it hears how that went. A page
# has no port
if(NOT PURR_WEB)
    purr_add_game(purr_platform_embed_port SOURCES tests/embed_port.purr NAME game EMBED
        HOST tests/embed_port.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purr_platform_embed_port PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
    target_link_libraries(purr_platform_embed_port PRIVATE purr_platform)
    add_test(NAME purr_platform_embed_port COMMAND purr_platform_embed_port)
    set_tests_properties(purr_platform_embed_port PROPERTIES TIMEOUT 60)
endif()

# A match in a Consensus room of the embed's own (src/consensus.c): several of this program, a process each, through a
# balancer and a relay of PurrLay's protocol on this machine, and on the web a frame of one page each
# (tests/consensus_rooms.mjs)
purr_add_game(purr_platform_consensus_rooms SOURCES tests/consensus_rooms.purr NAME game EMBED HOST tests/consensus_rooms.c)
target_include_directories(purr_platform_consensus_rooms PRIVATE src)
target_link_libraries(purr_platform_consensus_rooms PRIVATE purr_platform)
if(NOT PURR_WEB AND NOT PURR_IOS AND PURR_NODE AND NOT PURR_ANDROID)
    add_test(NAME purr_platform_consensus_rooms COMMAND "${PURR_NODE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/consensus_rooms.mjs" $<TARGET_FILE:purr_platform_consensus_rooms>)
    set_tests_properties(purr_platform_consensus_rooms PROPERTIES TIMEOUT 180)
endif()

# ...and one whose game is changed while a room plays on, as developers with an editor each do: the same players load
# purr's builds from a folder each (tests/consensus_rebuild.mjs), of that game with other symbols
if(NOT PURR_WEB AND NOT PURR_IOS AND PURR_NODE AND NOT PURR_ANDROID)
    add_executable(purr_platform_consensus_rebuild tests/consensus_rooms.c)
    target_compile_definitions(purr_platform_consensus_rebuild PRIVATE CONSENSUS_REBUILD=1)
    target_include_directories(purr_platform_consensus_rebuild PRIVATE src)
    target_link_libraries(purr_platform_consensus_rebuild PRIVATE purr_platform)
    set(rebuilds "")
    foreach(change first BUMPS=10 WIDER SHOWN=70 FEWER)
        string(REGEX REPLACE "=.*" "" build "${change}")
        string(TOLOWER "purr_platform_consensus_rebuild_${build}" build)
        set(defines "")
        if(NOT change STREQUAL "first")
            set(defines DEFINES ${change})
        endif()
        purr_add_game(${build} SOURCES tests/consensus_rooms.purr NAME game EMBED LIBRARY
            HOST tests/consensus_rebuild_library.c ${defines})
        target_link_libraries(${build} PRIVATE purr_platform)
        list(APPEND rebuilds $<TARGET_FILE:${build}>)
    endforeach()
    add_test(NAME purr_platform_consensus_rebuild COMMAND "${PURR_NODE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/consensus_rebuild.mjs" $<TARGET_FILE:purr_platform_consensus_rebuild>
        "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_consensus_rebuild-run" "${CMAKE_CURRENT_BINARY_DIR}/purr" ${rebuilds})
    set_tests_properties(purr_platform_consensus_rebuild PROPERTIES TIMEOUT 180)
endif()

# Workers another program started, whose game is built again while they run: builds of one game from a folder
if(NOT PURR_WEB AND NOT PURR_IOS AND NOT PURR_ANDROID)
    add_executable(purr_platform_embed_work_reload tests/embed_work_reload.c)
    target_link_libraries(purr_platform_embed_work_reload PRIVATE purr_platform)
    set(rebuilds "")
    foreach(build first again next)
        set(defines "")
        if(NOT build STREQUAL "first")
            string(TOUPPER "${build}" change)
            set(defines DEFINES ${change})
        endif()
        purr_add_game(purr_platform_embed_work_${build} SOURCES tests/embed_work_reload.purr NAME game EMBED LIBRARY
            HOST tests/embed_work_library.c ${defines})
        target_link_libraries(purr_platform_embed_work_${build} PRIVATE purr_platform)
        list(APPEND rebuilds $<TARGET_FILE:purr_platform_embed_work_${build}>)
    endforeach()
    add_test(NAME purr_platform_embed_work_reload COMMAND purr_platform_embed_work_reload
        "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_embed_work_reload-run" ${rebuilds})
    set_tests_properties(purr_platform_embed_work_reload PROPERTIES TIMEOUT 120)
    # ...and on a machine with one core, whose pool has no thread but the caller's: the workers never end, so a frame
    # that ran one itself would never either
    add_executable(purr_platform_embed_work_one_core tests/embed_work_reload.c src/jobs.c)
    target_compile_definitions(purr_platform_embed_work_one_core PRIVATE MOST_THREADS=1u)
    target_link_libraries(purr_platform_embed_work_one_core PRIVATE purr_platform)
    add_test(NAME purr_platform_embed_work_one_core COMMAND purr_platform_embed_work_one_core
        "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_embed_work_one_core-run" ${rebuilds})
    set_tests_properties(purr_platform_embed_work_one_core PROPERTIES TIMEOUT 120)
    # Objects two places have, which a new build of the game takes over as its match goes on: one with a field more in
    # them, one with a type less, one where a type is a plain value, and back; and one that can't be
    add_executable(purr_platform_embed_objects_reload tests/embed_objects_reload.c)
    target_link_libraries(purr_platform_embed_objects_reload PRIVATE purr_platform)
    set(rebuilds "")
    foreach(build first more less plain many)
        set(defines "")
        if(NOT build STREQUAL "first")
            string(TOUPPER "${build}" change)
            set(defines DEFINES ${change})
        endif()
        purr_add_game(purr_platform_embed_objects_${build} SOURCES tests/embed_objects_reload.purr NAME game EMBED LIBRARY
            HOST tests/embed_work_library.c ${defines})
        target_link_libraries(purr_platform_embed_objects_${build} PRIVATE purr_platform)
        list(APPEND rebuilds $<TARGET_FILE:purr_platform_embed_objects_${build}>)
    endforeach()
    add_test(NAME purr_platform_embed_objects_reload COMMAND purr_platform_embed_objects_reload
        "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_embed_objects_reload-run" ${rebuilds})
    set_tests_properties(purr_platform_embed_objects_reload PROPERTIES TIMEOUT 120)
endif()

# A game in a library of its own, whose code runs on that library's copy of the engine: what a host sets for it reaches
# it there (purr/engine.h)
if(NOT PURR_WEB AND NOT PURR_IOS AND NOT PURR_ANDROID)
    purr_add_game(purr_platform_embed_library_game SOURCES tests/embed_library.purr NAME game EMBED LIBRARY
        HOST tests/embed_library_game.c)
    target_link_libraries(purr_platform_embed_library_game PRIVATE purr_platform)
    add_executable(purr_platform_embed_library tests/embed_library.c src/embed_load.c)
    target_link_libraries(purr_platform_embed_library PRIVATE purr_platform ${CMAKE_DL_LIBS})
    add_test(NAME purr_platform_embed_library COMMAND purr_platform_embed_library
        "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_embed_library-run" $<TARGET_FILE:purr_platform_embed_library_game>)
    set_tests_properties(purr_platform_embed_library PROPERTIES TIMEOUT 120)
endif()

# A match that changes hands on the supplied network: the embed and three of the engine's own sessions over the
# same made-up carrier, a host that leaves or stops answering, the machine it named taking the match over and the
# others following. Built and run as the one above
purr_add_game(purr_platform_embed_migrate SOURCES tests/embed_migrate.purr NAME game EMBED
    HOST tests/embed_migrate.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_migrate PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
target_link_libraries(purr_platform_embed_migrate PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_migrate COMMAND purr_platform_embed_migrate)
    set_tests_properties(purr_platform_embed_migrate PROPERTIES TIMEOUT 300)
endif()

# A game whose input is longer than the supplied network's datagrams have room for: the embed opens and joins no
# match on that network and says the numbers, and plays on one that has the room. Built and run as the one above
purr_add_game(purr_platform_embed_input SOURCES tests/embed_input.purr NAME game EMBED
    HOST tests/embed_input.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_input PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
target_link_libraries(purr_platform_embed_input PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_input COMMAND purr_platform_embed_input)
    set_tests_properties(purr_platform_embed_input PROPERTIES TIMEOUT 60)
endif()

# The input the other program sets (PurrRunner.SetInput): what Sample starts from, kept between ticks
purr_add_game(purr_platform_embed_set_input SOURCES tests/embed_set_input.purr NAME game EMBED
    HOST tests/embed_set_input.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_set_input PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
target_link_libraries(purr_platform_embed_set_input PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_set_input COMMAND purr_platform_embed_set_input)
    set_tests_properties(purr_platform_embed_set_input PROPERTIES TIMEOUT 60)
endif()

# ...and of a game with several, each set on its own
purr_add_game(purr_platform_embed_set_inputs SOURCES tests/embed_set_inputs.purr NAME game EMBED
    HOST tests/embed_set_inputs.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_set_inputs PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
target_link_libraries(purr_platform_embed_set_inputs PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_set_inputs COMMAND purr_platform_embed_set_inputs)
    set_tests_properties(purr_platform_embed_set_inputs PROPERTIES TIMEOUT 60)
endif()

# A run carries the server's store out as each tick ends, so it repeats. Desktop only: a page's files have no thread
# of their own anyway
if(NOT PURR_WEB AND NOT PURR_ANDROID)
    purr_add_game(purr_platform_store_headless SOURCES tests/store_headless.purr NAME game
        HOST tests/store_headless.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purr_platform_store_headless PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
    target_link_libraries(purr_platform_store_headless PRIVATE purr_platform)
    add_test(NAME purr_platform_store_headless COMMAND purr_platform_store_headless)
    set_tests_properties(purr_platform_store_headless PROPERTIES TIMEOUT 60)
endif()

# Ticks beside the frame (purr_session_desc.alongside) through the standard host, on the pool's own leading
# thread: what frames read against ticks in the update. Desktop: the web's pool has no leading thread yet.
if(NOT PURR_WEB)
    purr_add_game(purr_platform_alongside SOURCES tests/jobs.purr tests/alongside_views.purr tests/jobs_tasks.c
        tests/alongside_shared.c NAME game
        HOST tests/alongside.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purr_platform_alongside PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
    target_link_libraries(purr_platform_alongside PRIVATE purr_platform)
    add_test(NAME purr_platform_alongside COMMAND purr_platform_alongside)
    set_tests_properties(purr_platform_alongside PROPERTIES TIMEOUT 300)
    purr_threads_test(purr_platform_alongside)

    # ...and the ticks a player who comes late to a Consensus room missed, which that thread runs too
    add_executable(purr_platform_consensus_late "${PROJECT_SOURCE_DIR}/tests/test_session_consensus.c"
        "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_compile_definitions(purr_platform_consensus_late PRIVATE PURR_CONSENSUS_REAL_POOL=1)
    target_include_directories(purr_platform_consensus_late PRIVATE "${PROJECT_SOURCE_DIR}/tests"
        "${PROJECT_SOURCE_DIR}/engine/src")
    target_link_libraries(purr_platform_consensus_late PRIVATE purr_platform)
    add_test(NAME purr_platform_consensus_late COMMAND purr_platform_consensus_late
        consensus_session_joins_late_on_the_pools_own_thread)
    set_tests_properties(purr_platform_consensus_late PROPERTIES TIMEOUT 120)
    purr_threads_test(purr_platform_consensus_late)
endif()

# Time travel inside another program (purr/embed.h) and the timeline under it (purr/timeline.h): pausing,
# stepping, showing kept ticks again, recording and replaying bit for bit, and going on from a tick shown
purr_add_game(purr_platform_travel SOURCES tests/travel.purr NAME game EMBED
    HOST tests/travel.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_travel PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
target_link_libraries(purr_platform_travel PRIVATE purr_platform)
# ...and a recording replayed by a build laid out otherwise (tests/travel_layout.purr: the same game, its fields in
# another order with new ones among them): the first test's build leaves its recordings where the second's reads them
purr_add_game(purr_platform_travel_layout SOURCES tests/travel_layout.purr NAME game EMBED
    HOST tests/travel_layout.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_travel_layout PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
target_link_libraries(purr_platform_travel_layout PRIVATE purr_platform)
if(PURR_ANDROID)
    # Each program runs in a device folder of its own: the recordings go through this folder (run_android.mjs)
    foreach(test purr_platform_travel purr_platform_travel_layout)
        add_test(NAME ${test} COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} --fixture travel-layout.purrrec
            --fixture travel-layout.purrrec.txt --fixture travel-layout.purrrec.plain "$<TARGET_FILE:${test}>"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    endforeach()
    set_tests_properties(purr_platform_travel purr_platform_travel_layout PROPERTIES TIMEOUT 120
        ENVIRONMENT "PURR_TRAVEL_RECORDING=travel-layout.purrrec")
elseif(NOT PURR_WEB)
    add_test(NAME purr_platform_travel COMMAND purr_platform_travel)
    add_test(NAME purr_platform_travel_layout COMMAND purr_platform_travel_layout)
    set_tests_properties(purr_platform_travel purr_platform_travel_layout PROPERTIES TIMEOUT 120
        ENVIRONMENT "PURR_TRAVEL_RECORDING=${CMAKE_CURRENT_BINARY_DIR}/travel-layout.purrrec")
endif()
if(NOT PURR_WEB)
    set_tests_properties(purr_platform_travel PROPERTIES FIXTURES_SETUP purr_travel_recording)
    set_tests_properties(purr_platform_travel_layout PROPERTIES FIXTURES_REQUIRED purr_travel_recording)
endif()

purr_add_game(purr_platform_endurance SOURCES tests/endurance.purr NAME game HOST tests/endurance.c)
target_link_libraries(purr_platform_endurance PRIVATE purr_platform)
add_test(NAME purr_platform_endurance COMMAND purr_platform_endurance)
purr_threads_test(purr_platform_endurance)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_stalls COMMAND purr_platform_endurance --stalls)
endif()

# An isolated, game-independent sequencer against a real dedicated server. Force the tiny
# race onto the job pool for parity checks, as in purr_test_parallel_work.
set(consensus_client
    tests/consensus/trace.c tests/consensus/client.c tests/consensus/transcript.c
    tests/consensus/delivery.c tests/consensus/prediction.c tests/consensus/oracle.c
    tests/consensus/presentation.c tests/consensus/lead.c tests/consensus/local_peer.c
    "${PROJECT_SOURCE_DIR}/engine/src/jobs.c")
purr_add_game(purr_platform_consensus SOURCES tests/consensus/race.purr NAME game HOST
    tests/consensus/main.c tests/consensus/reference.c tests/consensus/relay.c
    tests/consensus/relay_cases.c tests/consensus/recovery.c tests/consensus/validation.c ${consensus_client})
if(PURR_WEB)
    # Keep browser-only imports out of the WASI test. This optional page joins
    # native peers supervised by tests/consensus/local.mjs on the same machine.
    purr_add_game(purr_platform_consensus_browser SOURCES tests/consensus/race.purr NAME game HOST
        tests/consensus/local_web.c ${consensus_client})
    set_target_properties(purr_platform_consensus_browser PROPERTIES EXCLUDE_FROM_ALL TRUE)
    target_compile_definitions(purr_platform_consensus_browser PRIVATE PURR_TEST_PARALLEL_WORK=1)
    target_link_libraries(purr_platform_consensus_browser PRIVATE purr_platform)
elseif(NOT PURR_IOS)
    target_sources(purr_platform_consensus PRIVATE tests/consensus/local_native.c)
    target_compile_definitions(purr_platform_consensus PRIVATE PURR_LOCAL_CONSENSUS=1)
endif()
target_compile_definitions(purr_platform_consensus PRIVATE PURR_TEST_PARALLEL_WORK=1)
target_link_libraries(purr_platform_consensus PRIVATE purr_platform)
add_test(NAME purr_platform_consensus COMMAND purr_platform_consensus --frames 600)
purr_threads_test(purr_platform_consensus)

# The same ordered session and generated game as an embedded client. Only
# this private copy can run the alternative input clocks side by side.
purr_add_game(purr_platform_consensus_cadence SOURCES tests/consensus/race.purr
    NAME game HOST tests/consensus/cadence.c)
target_link_libraries(purr_platform_consensus_cadence PRIVATE purr_platform)
add_test(NAME purr_platform_consensus_cadence COMMAND purr_platform_consensus_cadence --frames 1800)

# Keep the race's simulation ID compatible with earlier clients. Exercise
# the C# Space-key example in a separate game with a custom input predictor.
configure_file("${PROJECT_SOURCE_DIR}/compiler/csharp/tests/identity-input-solo/identity-input-solo.purr.expected"
    "${CMAKE_CURRENT_BINARY_DIR}/consensus_input/solo.purr" COPYONLY)
purr_add_game(purr_platform_consensus_input SOURCES "${CMAKE_CURRENT_BINARY_DIR}/consensus_input/solo.purr"
    tests/consensus/input.purr NAME game HOST tests/consensus/input.c)
target_link_libraries(purr_platform_consensus_input PRIVATE purr_platform)
add_test(NAME purr_platform_consensus_input COMMAND purr_platform_consensus_input --frames 600)

# A game-defined final tick can be predicted, corrected or confirmed.
purr_add_game(purr_platform_consensus_finish SOURCES tests/consensus/finish.purr
    NAME game HOST tests/consensus/finish.c)
if(NOT PURR_WEB AND NOT PURR_ANDROID AND NOT PURR_IOS)
    target_sources(purr_platform_consensus_finish PRIVATE
        tests/consensus/finish_local.c tests/consensus/client.c tests/consensus/transcript.c)
    target_compile_definitions(purr_platform_consensus_finish PRIVATE PURR_LOCAL_CONSENSUS=1)
endif()
target_link_libraries(purr_platform_consensus_finish PRIVATE purr_platform)
add_test(NAME purr_platform_consensus_finish COMMAND purr_platform_consensus_finish --frames 600)

if(NOT PURR_ANDROID AND NOT PURR_IOS)
    purr_add_game(purr_perf_rollback SOURCES tests/endurance.purr tests/rollback.purr NAME game HOST tests/rollback.c)
    target_link_libraries(purr_perf_rollback PRIVATE purr_platform)
    set_target_properties(purr_perf_rollback PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()

# A player let in by the game's own check (purr/gate.h): sessions and a host of matches behind one, on a network that
# loses, reorders and repeats
purr_add_game(purr_platform_gate SOURCES "${PROJECT_SOURCE_DIR}/compiler/tests/e2e/hosting.purr" NAME game
    HOST tests/gate.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_gate PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_platform_gate PRIVATE purr_platform)
add_test(NAME purr_platform_gate COMMAND purr_platform_gate)
set_tests_properties(purr_platform_gate PROPERTIES TIMEOUT 60)

# A match kept in a file as it runs and run again from it (purr/recording.h): whole, cut short where its host
# stopped, changed, and begun again in another file. Its files are in the folder it runs in.
purr_add_game(purr_platform_recording SOURCES "${PROJECT_SOURCE_DIR}/compiler/tests/e2e/hosting.purr" NAME game
    HOST tests/recording.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_recording PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_platform_recording PRIVATE purr_platform)
if(NOT PURR_ANDROID)
    add_test(NAME purr_platform_recording COMMAND purr_platform_recording WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(purr_platform_recording PROPERTIES TIMEOUT 60)
endif()

# A sharded game inside another program: its view packet has every shard it watches
purr_add_game(purr_platform_embed_shards SOURCES tests/embed_shards.purr NAME game EMBED
    HOST tests/embed_shards.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_embed_shards PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
target_link_libraries(purr_platform_embed_shards PRIVATE purr_platform)
if(NOT PURR_WEB)
    add_test(NAME purr_platform_embed_shards COMMAND purr_platform_embed_shards)
    set_tests_properties(purr_platform_embed_shards PROPERTIES TIMEOUT 60)
endif()

# The desktop pool's cache groups on Linux and Android, from made-up sysfs trees.
add_executable(purr_platform_cpu_groups tests/cpu_groups.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_cpu_groups PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
target_compile_definitions(purr_platform_cpu_groups PRIVATE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(purr_platform_cpu_groups PRIVATE purr)
add_test(NAME purr_platform_cpu_groups COMMAND purr_platform_cpu_groups)

# The engine's PNG reader (engine/src/png_read.c, grid.Decode) against pictures
# Node's zlib writes: every kind of PNG, and files wrong in each way.
add_executable(purr_platform_png_decode tests/png_decode.c)
target_link_libraries(purr_platform_png_decode PRIVATE purr)
if(PURR_NODE)
    add_test(NAME purr_platform_png_decode
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/png_decode.mjs" ${CMAKE_CROSSCOMPILING_EMULATOR}
            $<TARGET_FILE:purr_platform_png_decode>)
endif()

if(NOT PURR_WEB)
    # Files and directories, including Unicode names
    # and recursive operations that do not enter directory symlinks.
    add_executable(purr_platform_io tests/io.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purr_platform_io PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_link_libraries(purr_platform_io PRIVATE purr_platform)
    add_test(NAME purr_platform_io COMMAND purr_platform_io)

    # The WebRTC stack (src/rtc), piece by piece.
    add_executable(purr_platform_rtc tests/rtc.c tests/websocket.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purr_platform_rtc PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
    target_link_libraries(purr_platform_rtc PRIVATE purr_platform)
    add_test(NAME purr_platform_rtc COMMAND purr_platform_rtc)
    set_tests_properties(purr_platform_rtc PROPERTIES ENVIRONMENT PURR_RTC_LOCAL=1) # Sockets on loopback only

    # Everything in it that reads what other machines send, fed real messages
    # broken at random. With PURR_SANITIZE, AddressSanitizer watches it too.
    add_executable(purr_platform_rtc_fuzz tests/rtc_fuzz.c)
    target_include_directories(purr_platform_rtc_fuzz PRIVATE src)
    target_link_libraries(purr_platform_rtc_fuzz PRIVATE purr_platform)
    add_test(NAME purr_platform_rtc_fuzz COMMAND purr_platform_rtc_fuzz 2000)
    set_tests_properties(purr_platform_rtc_fuzz PROPERTIES ENVIRONMENT PURR_RTC_LOCAL=1)

    # Its crypto against Node's (OpenSSL's), on random inputs every run.
    # Node runs it on this machine, so not on Android.
    if(NOT PURR_ANDROID)
        add_executable(purr_platform_rtc_vectors tests/rtc_vectors.c)
        target_include_directories(purr_platform_rtc_vectors PRIVATE src)
        target_link_libraries(purr_platform_rtc_vectors PRIVATE purr_platform)
        if(PURR_NODE)
            add_test(NAME purr_platform_rtc_vectors
                COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/rtc_vectors.mjs"
                    $<TARGET_FILE:purr_platform_rtc_vectors> "${CMAKE_CURRENT_BINARY_DIR}")
        endif()

        # What the relay costs a match over UDP, on paths that are far and lose
        # some: it prints how long messages take there and back.
        add_executable(purr_platform_relay_link tests/relay_link.c)
        target_include_directories(purr_platform_relay_link PRIVATE src)
        target_link_libraries(purr_platform_relay_link PRIVATE purr_platform)
        if(PURR_NODE)
            add_test(NAME purr_platform_relay_link COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/relay_link.mjs"
                $<TARGET_FILE:purr_platform_relay_link>)
            set_tests_properties(purr_platform_relay_link PROPERTIES TIMEOUT 60 ENVIRONMENT PURR_RTC_LOCAL=1)
        endif()
    endif()

    # Rooms on desktop, through a relay on this machine: two desktop players,
    # and a browser's WebRTC against ours, both ways round (tests/rooms.mjs).
    add_executable(purr_platform_rooms tests/rooms_native.c)
    target_link_libraries(purr_platform_rooms PRIVATE purr_platform)
    target_include_directories(purr_platform_rooms PRIVATE src) # purrlay.h
    # A host whose relay can't be reached keeps its match on its port: nothing answers at port 9
    add_test(NAME purr_platform_rooms_no_relay COMMAND purr_platform_rooms host-no-relay)
    set_tests_properties(purr_platform_rooms_no_relay PROPERTIES TIMEOUT 60 ENVIRONMENT "PURR_RELAY=http://127.0.0.1:9")
    if(PURR_NODE AND NOT PURR_ANDROID)
        add_test(NAME purr_platform_rooms
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/rooms.mjs" "${PURR_BROWSER}"
                $<TARGET_FILE:purr_platform_rooms> "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_rooms-browser"
                "${PURR_FIREFOX}")
        # Alone: its browsers' first start on a fresh CI runner, beside a suite's
        # compiles on every core, stalled Chrome's page
        set_tests_properties(purr_platform_rooms PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
        # The same players through PurrLay, PurrNet's relay: a balancer and relay of
        # its protocol on this machine (tests/purrlay.mjs), its WebRTC gateway
        # on our own (tests/gateway.c).
        add_executable(purr_platform_gateway tests/gateway.c)
        target_include_directories(purr_platform_gateway PRIVATE src)
        target_link_libraries(purr_platform_gateway PRIVATE purr_platform)
        add_test(NAME purr_platform_purrlay
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/purrlay.mjs" $<TARGET_FILE:purr_platform_rooms>
                $<TARGET_FILE:purr_platform_gateway>)
        # (Six cases at once)
        set_tests_properties(purr_platform_purrlay PROPERTIES TIMEOUT 400 PROCESSORS 6)
        purr_threads_test(purr_platform_purrlay purr_platform_rooms purr_platform_gateway) # The way there's own thread
    endif()

    # Sessions over real UDP, on this machine.
    # (udp_sends.c: what its sends are, wherever they are made; src for arrivals.h)
    add_executable(purr_platform_udp tests/udp.c tests/udp_sends.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purr_platform_udp PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
    target_link_libraries(purr_platform_udp PRIVATE purr_platform)
    add_test(NAME purr_platform_udp COMMAND purr_platform_udp)
    # ...and again with each send the caller's own, where on Windows a thread of
    # each socket's own makes them unless the environment says otherwise
    # (arrivals.h): udp.c's sessions over real sockets then play both ways.
    if(WIN32)
        add_test(NAME purr_platform_udp_caller COMMAND purr_platform_udp)
        set_tests_properties(purr_platform_udp_caller PROPERTIES ENVIRONMENT PURR_UDP_SEND=caller)
    endif()

    # What that UDP takes of a frame, which is measured by hand in an optimized
    # build. Here: 8 players, 50 frames with nothing
    # between them, and every datagram arrives.
    add_executable(purr_platform_udp_cost tests/udp_cost.c)
    target_link_libraries(purr_platform_udp_cost PRIVATE purr_platform)
    add_test(NAME purr_platform_udp_cost COMMAND purr_platform_udp_cost 8 30 40 50 0)
    if(WIN32)
        add_test(NAME purr_platform_udp_cost_caller COMMAND purr_platform_udp_cost 8 30 40 50 0)
        set_tests_properties(purr_platform_udp_cost_caller PROPERTIES ENVIRONMENT PURR_UDP_SEND=caller)
    endif()
endif()

if(NOT PURR_WEB AND NOT PURR_ANDROID)
    # The watching host's Ctrl+R: a library is reopened so C statics reset
    # along with its local state and match. A run's script gives it its input.
    add_library(purr_platform_reload_game SHARED tests/reload_game.c)
    target_include_directories(purr_platform_reload_game PRIVATE include "${PROJECT_SOURCE_DIR}/engine/include")
    target_link_libraries(purr_platform_reload_game PRIVATE purr_flags)
    # ...and a build of another layout, which the host swaps in while the game runs
    add_library(purr_platform_reload_game_next SHARED tests/reload_game.c)
    target_compile_definitions(purr_platform_reload_game_next PRIVATE RELOAD_GAME_HASH=4343)
    target_include_directories(purr_platform_reload_game_next PRIVATE include "${PROJECT_SOURCE_DIR}/engine/include")
    target_link_libraries(purr_platform_reload_game_next PRIVATE purr_flags)
    # ...and one that says it was built by another purr (its tables' sizes), which the host doesn't load
    add_library(purr_platform_reload_game_other SHARED tests/reload_game.c)
    target_compile_definitions(purr_platform_reload_game_other PRIVATE RELOAD_GAME_HASH=4343 RELOAD_OTHER_SHAPE)
    target_include_directories(purr_platform_reload_game_other PRIVATE include "${PROJECT_SOURCE_DIR}/engine/include")
    target_link_libraries(purr_platform_reload_game_other PRIVATE purr_flags)
    # ...and one of the same tables that another purr built (its made-by text), which a host that says its own doesn't load
    add_library(purr_platform_reload_game_foreign SHARED tests/reload_game.c)
    target_compile_definitions(purr_platform_reload_game_foreign PRIVATE RELOAD_GAME_HASH=4343
        "RELOAD_MADE_BY=\"9.9.9-test (0000000000000002)\"")
    target_include_directories(purr_platform_reload_game_foreign PRIVATE include "${PROJECT_SOURCE_DIR}/engine/include")
    target_link_libraries(purr_platform_reload_game_foreign PRIVATE purr_flags)
    # ...and one of the same layout whose code is another: each tick adds two
    add_library(purr_platform_reload_game_again SHARED tests/reload_game.c)
    target_compile_definitions(purr_platform_reload_game_again PRIVATE RELOAD_TICK_STEP=2u)
    target_include_directories(purr_platform_reload_game_again PRIVATE include "${PROJECT_SOURCE_DIR}/engine/include")
    target_link_libraries(purr_platform_reload_game_again PRIVATE purr_flags)
    add_executable(purr_platform_reload tests/reload_host.c)
    target_link_libraries(purr_platform_reload PRIVATE purr_platform)
    # A new build taken in by the embed (purr/embed.h's library_dir) while its match is on the network the other
    # program supplies, hosting and joined: the match goes on, on the same network
    add_executable(purr_platform_embed_reload tests/embed_reload.c)
    target_link_libraries(purr_platform_embed_reload PRIVATE purr_platform)
    add_dependencies(purr_platform_embed_reload purr_platform_reload_game purr_platform_reload_game_again purr_platform_reload_game_next)
    add_test(NAME purr_platform_embed_reload
        COMMAND purr_platform_embed_reload "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_embed_reload-run"
            $<TARGET_FILE:purr_platform_reload_game> $<TARGET_FILE:purr_platform_reload_game_again>
            $<TARGET_FILE:purr_platform_reload_game_next>)
    # (Alone: a thread of its own has to see a copy that is there for a millisecond, and a busy machine is too late for it)
    set_tests_properties(purr_platform_embed_reload PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
    # A file open as another program starts, and a library another program has open: neither is in the game's way
    add_executable(purr_platform_own_files tests/own_files.c src/embed_load.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purr_platform_own_files PRIVATE include src "${PROJECT_SOURCE_DIR}/engine/include" "${PROJECT_SOURCE_DIR}/tests")
    target_link_libraries(purr_platform_own_files PRIVATE purr ${CMAKE_DL_LIBS})
    add_test(NAME purr_platform_own_files COMMAND purr_platform_own_files)
    add_executable(purr_platform_reload_plain tests/reload_host.c tests/reload_game.c)
    target_compile_definitions(purr_platform_reload_plain PRIVATE PURR_RELOAD_PLAIN)
    target_link_libraries(purr_platform_reload_plain PRIVATE purr_platform)
    if(PURR_NODE)
        add_test(NAME purr_platform_reload
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/reload.mjs" $<TARGET_FILE:purr_platform_reload>
                $<TARGET_FILE:purr_platform_reload_plain> $<TARGET_FILE:purr_platform_reload_game>
                "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_reload-run" $<TARGET_FILE:purr_platform_reload_game_next>
                $<TARGET_FILE:purr_platform_reload_game_other> $<TARGET_FILE:purr_platform_reload_game_foreign>)
        set_tests_properties(purr_platform_reload PROPERTIES TIMEOUT 120)
    endif()

    # The standard host (purr/run.h) over a game, as a program of its own: a run of a number of frames, of a
    # script's, and of several players, each a process. What the game logs is what a test reads of it.
    # Where a game's saved files go (--data-dir), by a run, a script's run and a run of two players
    purr_add_game(purr_platform_data_directory SOURCES tests/data_directory.purr)
    # A script's keys and mouse reach a menu's views and then the match it starts, whose first tick reads what's
    # held and nothing that was pressed before it
    purr_add_game(purr_platform_first_tick SOURCES tests/first_tick.purr)
    # A game that quits itself (Application.Quit): the run ends at that frame with exit code 0
    purr_add_game(purr_platform_quit SOURCES tests/quit.purr)
    if(PURR_NODE)
        add_test(NAME purr_platform_data_directory
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/data_directory.mjs" $<TARGET_FILE:purr_platform_data_directory>
                "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_data_directory-run")
        add_test(NAME purr_platform_first_tick
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/first_tick.mjs" $<TARGET_FILE:purr_platform_first_tick>
                "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_first_tick-run")
        add_test(NAME purr_platform_quit
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/quit.mjs" $<TARGET_FILE:purr_platform_quit>
                "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_quit-run")
        set_tests_properties(purr_platform_data_directory purr_platform_first_tick purr_platform_quit PROPERTIES TIMEOUT 120)
    endif()

    # A run of several players (--players), each a process on a made-up network: every player's machine writes
    # what it sees into its own data folder, and the test reads each one's. players.purr's Main is the match's,
    # so the first opens it and the others join; players_menu.purr starts in a menu, where the script has its
    # players open, join by a room's code, connect by an address and leave; players_leave.purr is for a script's
    # leave, drop, rejoin and sleep. They start processes and listen on this machine.
    purr_add_game(purr_platform_players DEV SOURCES tests/players.purr) # Dev, for the `get` of interactive.mjs
    purr_add_game(purr_platform_players_menu SOURCES tests/players_menu.purr)
    purr_add_game(purr_platform_players_leave SOURCES tests/players_leave.purr)
    if(PURR_NODE)
        add_test(NAME purr_platform_players
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/players.mjs" $<TARGET_FILE:purr_platform_players>
                $<TARGET_FILE:purr_platform_players_menu> $<TARGET_FILE:purr_platform_players_leave>
                "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_players-run")
        set_tests_properties(purr_platform_players PROPERTIES TIMEOUT 300)
        # A run that waits on stdin between frames (--interactive) and the script it writes, which replays it
        add_test(NAME purr_platform_interactive
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/interactive.mjs" $<TARGET_FILE:purr_platform_players>
                "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_interactive-run")
        set_tests_properties(purr_platform_interactive PROPERTIES TIMEOUT 120)
    endif()

    # A run nobody watches (PURR_HIDDEN, purr/page.h): the standard host refuses a run that nothing ends, with the
    # variable and without, and a bounded run goes the same either way; a dedicated server, which runs until it's
    # stopped, is refused hidden unless --frames bounds it; a program that stops ends at once.
    purr_add_game(purr_platform_hidden_server SERVER SOURCES tests/quit.purr)
    if(PURR_NODE)
        add_test(NAME purr_platform_hidden
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/hidden.mjs" $<TARGET_FILE:purr_platform_players>
                $<TARGET_FILE:purr_platform_hidden_server> "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_hidden-run")
        set_tests_properties(purr_platform_hidden PROPERTIES TIMEOUT 120)
    endif()

    # --profile's report (purr/profile_report.h), from the standard host: what a run of a known game's says of its
    # frames, its warmup, the run and each system and view, each player's own in a run of several, and that a
    # measured run plays as an unmeasured one does. The counts are checked, never how long anything took.
    # A release build's names are stripped: its report says "view 0", which the private map beside the generated C
    # (.names, the test's fourth argument) resolves
    purr_add_game(purr_platform_profile SOURCES tests/profile.purr)
    if(PURR_NODE)
        add_test(NAME purr_platform_profile
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/profile.mjs" $<TARGET_FILE:purr_platform_profile>
                $<TARGET_FILE:purr_platform_players> "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_profile-run"
                "${CMAKE_CURRENT_BINARY_DIR}/purr/purr_platform_profile/purr_platform_profile.names")
        set_tests_properties(purr_platform_profile PROPERTIES TIMEOUT 400) # 3 to 9 s, but nine runs and an interactive one
    endif()

    # A run of several players' network alone (tests/players_net.c): three
    # processes that send text through it and check what arrives, frame by
    # frame, one that ends before the run does, and one that drops and rejoins.
    # It starts processes and listens on this machine.
    add_executable(purr_platform_players_net tests/players_net.c)
    target_include_directories(purr_platform_players_net PRIVATE src)
    target_link_libraries(purr_platform_players_net PRIVATE purr_platform)
    add_test(NAME purr_platform_players_net COMMAND purr_platform_players_net)
    add_test(NAME purr_platform_players_net_ended COMMAND purr_platform_players_net die)
    add_test(NAME purr_platform_players_net_drop COMMAND purr_platform_players_net drop)
    add_test(NAME purr_platform_players_net_control COMMAND purr_platform_players_net control)
    set_tests_properties(purr_platform_players_net_control PROPERTIES TIMEOUT 60)
    set_tests_properties(purr_platform_players_net purr_platform_players_net_ended purr_platform_players_net_drop PROPERTIES TIMEOUT 60)

    # The machine about to sleep, from a logind of the test's own on a D-Bus of its own (tests/sleep_logind.c):
    # Linux desktops, where logind is. Skipped (77) without dbus-daemon or libdbus.
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_executable(purr_platform_sleep_logind tests/sleep_logind.c)
        target_include_directories(purr_platform_sleep_logind PRIVATE src)
        target_link_libraries(purr_platform_sleep_logind PRIVATE purr_platform)
        add_test(NAME purr_platform_sleep_logind COMMAND purr_platform_sleep_logind)
        set_tests_properties(purr_platform_sleep_logind PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)
        # A program that ends while its requests open TLS
        add_executable(purr_platform_tls_ends tests/tls_ends.c)
        target_include_directories(purr_platform_tls_ends PRIVATE src)
        target_link_libraries(purr_platform_tls_ends PRIVATE purr_platform)
        add_test(NAME purr_platform_tls_ends COMMAND purr_platform_tls_ends)
        set_tests_properties(purr_platform_tls_ends PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)
    endif()

    # The program's log and what a crash leaves (src/log.c)
    add_executable(purr_platform_log tests/log.c)
    target_link_libraries(purr_platform_log PRIVATE purr_platform)
    if(PURR_NODE)
        add_test(NAME purr_platform_log
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/log.mjs" $<TARGET_FILE:purr_platform_log>
                "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_log-runs")
    endif()
endif()

if(PURR_WEB)
    # A page's files: the browser's storage, behind the same calls as a desktop's
    add_executable(purr_platform_web_io tests/web_io.c)
    target_link_libraries(purr_platform_web_io PRIVATE purr_platform)
    purr_web_page(purr_platform_web_io SHELL tests/web_io.html)
    add_test(NAME purr_platform_web_io
        COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/cmake/run_web_served_test.mjs" "${PURR_BROWSER}"
            "$<TARGET_FILE_DIR:purr_platform_web_io>/purr_platform_web_io.html"
            "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_web_io-browser")
    # The guard around the runner's own 100 seconds and what it asks the page after them (cmake/WebTest.cmake)
    set_tests_properties(purr_platform_web_io PROPERTIES SKIP_REGULAR_EXPRESSION "SKIPPED:" TIMEOUT 150)

    # A game that quits itself (Application.Quit), under the standard host in a page: the page stops
    # running it and hears it end with exit code 0, which only the quit makes.
    # The standard host's frames are the page's, which run in
    # real time: served, not in the file runner's virtual time.
    purr_add_game(purr_platform_web_quit SOURCES tests/quit.purr)
    purr_web_page(purr_platform_web_quit SHELL web/test_shell.html)
    purr_add_web_test(purr_platform_web_quit TARGET purr_platform_web_quit SECONDS 60)

    # ...and what its devices keep for a tick's sample: nothing while no tick
    # can sample, so a match started from a menu doesn't read what was pressed
    # before it, and everything between two ticks of a match that runs. The
    # test is the page's program: it says what the devices have, and how long
    # each frame is.
    purr_add_game(purr_platform_web_first_tick SOURCES tests/first_tick.purr NAME game HOST tests/web_first_tick.c)
    target_link_libraries(purr_platform_web_first_tick PRIVATE purr_platform)
    purr_web_page(purr_platform_web_first_tick SHELL web/test_shell.html)
    purr_add_web_test(purr_platform_web_first_tick TARGET purr_platform_web_first_tick)

    # Two players in a room: a relay on this machine, and WebRTC between two
    # frames of one page, in real time rather than the other tests' virtual time.
    add_executable(purr_platform_web_rooms tests/web_rooms.c)
    target_link_libraries(purr_platform_web_rooms PRIVATE purr_platform)
    purr_web_page(purr_platform_web_rooms SHELL tests/web_rooms.html)
    add_test(NAME purr_platform_web_rooms
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/web_rooms.mjs" "${PURR_BROWSER}"
            "$<TARGET_FILE_DIR:purr_platform_web_rooms>/purr_platform_web_rooms.html"
            "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_web_rooms-browser")
    set_tests_properties(purr_platform_web_rooms PROPERTIES SKIP_REGULAR_EXPRESSION "SKIPPED:" TIMEOUT 120
        PROCESSORS ${PURR_WEB_TEST_PROCESSORS})
    # Host migration in the browser: the host's frame leaves, and the two
    # others carry on in the room, one of them hosting it.
    add_test(NAME purr_platform_web_rooms_handover
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/web_rooms.mjs" "${PURR_BROWSER}"
            "$<TARGET_FILE_DIR:purr_platform_web_rooms>/purr_platform_web_rooms.html"
            "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_web_rooms_handover-browser" handover)
    set_tests_properties(purr_platform_web_rooms_handover PROPERTIES SKIP_REGULAR_EXPRESSION "SKIPPED:" TIMEOUT 120
        PROCESSORS ${PURR_WEB_TEST_PROCESSORS})
    # ...and a match its host ended stays ended, for a player who missed the goodbye.
    add_test(NAME purr_platform_web_rooms_ended
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/web_rooms.mjs" "${PURR_BROWSER}"
            "$<TARGET_FILE_DIR:purr_platform_web_rooms>/purr_platform_web_rooms.html"
            "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_web_rooms_ended-browser" ended)
    set_tests_properties(purr_platform_web_rooms_ended PROPERTIES SKIP_REGULAR_EXPRESSION "SKIPPED:" TIMEOUT 120
        PROCESSORS ${PURR_WEB_TEST_PROCESSORS})
    # ...and two players meet through PurrLay, PurrNet's relay, a stand-in for it on this machine.
    add_test(NAME purr_platform_web_rooms_purrlay
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/web_rooms.mjs" "${PURR_BROWSER}"
            "$<TARGET_FILE_DIR:purr_platform_web_rooms>/purr_platform_web_rooms.html"
            "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_web_rooms_purrlay-browser" purrlay)
    set_tests_properties(purr_platform_web_rooms_purrlay PROPERTIES SKIP_REGULAR_EXPRESSION "SKIPPED:" TIMEOUT 120
        PROCESSORS ${PURR_WEB_TEST_PROCESSORS})
    # ...and on PurrLay, the match changes hands, its host leaving, its page closing or its machine losing its power, one its
    # host ended stays ended, a host that loses the relay keeps its match and its room, and one alone in it keeps telling the
    # relay it's there. All of it on WebRTC to the relay, and some on WebSockets too, for a relay that has none free.
    foreach(purrlay_mode handover vanish quiet ended reopen closed websocket handover+websocket reopen+websocket)
        add_test(NAME purr_platform_web_rooms_purrlay_${purrlay_mode}
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/web_rooms.mjs" "${PURR_BROWSER}"
                "$<TARGET_FILE_DIR:purr_platform_web_rooms>/purr_platform_web_rooms.html"
                "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_web_rooms_purrlay_${purrlay_mode}-browser" ${purrlay_mode}+purrlay)
        set_tests_properties(purr_platform_web_rooms_purrlay_${purrlay_mode} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIPPED:"
            TIMEOUT 120 PROCESSORS ${PURR_WEB_TEST_PROCESSORS})
    endforeach()

    # Players in Consensus rooms of the embed's own, a frame of one page each (the native test above has the cases)
    purr_web_page(purr_platform_consensus_rooms SHELL tests/consensus_rooms.html)
    add_test(NAME purr_platform_web_consensus_rooms
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/consensus_rooms.mjs" --web "${PURR_BROWSER}"
            "$<TARGET_FILE_DIR:purr_platform_consensus_rooms>/purr_platform_consensus_rooms.html"
            "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_web_consensus_rooms-browser")
    set_tests_properties(purr_platform_web_consensus_rooms PROPERTIES SKIP_REGULAR_EXPRESSION "SKIPPED:" TIMEOUT 180
        PROCESSORS ${PURR_WEB_TEST_PROCESSORS})

    # A page told to play at a slow connection (`Purr.lag`): its lag is the
    # round trip its player gets, what the trip takes already in it. The page
    # stands in for PurrLay, the relay its rooms go through, in real time.
    add_executable(purr_platform_web_lag tests/web_lag.c)
    target_link_libraries(purr_platform_web_lag PRIVATE purr_platform)
    purr_web_page(purr_platform_web_lag SHELL web/test_shell.html)
    purr_add_web_test(purr_platform_web_lag TARGET purr_platform_web_lag)

    # A page that waits and sets the program's arguments, relay and project only before it starts
    # it, as Unity's WebGL player does: the program runs with them, on PurrLay or a relay of Purr's own.
    add_executable(purr_platform_web_late_config tests/web_late_config.c)
    target_link_libraries(purr_platform_web_late_config PRIVATE purr_platform)
    purr_web_page(purr_platform_web_late_config SHELL tests/web_late_config.html)
    purr_add_web_test(purr_platform_web_late_config TARGET purr_platform_web_late_config
        QUERY "join=ADDRESS1&latency=80" SECONDS 60)
    purr_add_web_test(purr_platform_web_late_config_own TARGET purr_platform_web_late_config
        QUERY "join=ADDRESS1&latency=80&own" SECONDS 60)

    # Ticks on threads in a browser: a cross-origin isolated page, whose
    # threads are workers sharing its memory, against ticks on one thread.
    purr_add_game(purr_platform_web_threads SOURCES tests/jobs.purr tests/jobs_tasks.c NAME game HOST tests/web_threads.c)
    target_link_libraries(purr_platform_web_threads PRIVATE purr_platform)
    purr_web_page(purr_platform_web_threads SHELL tests/web_threads.html)
    add_test(NAME purr_platform_web_threads
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/web_threads.mjs" "${PURR_BROWSER}"
            "$<TARGET_FILE_DIR:purr_platform_web_threads>/purr_platform_web_threads.html"
            "${CMAKE_CURRENT_BINARY_DIR}/purr_platform_web_threads-browser")
    set_tests_properties(purr_platform_web_threads PROPERTIES SKIP_REGULAR_EXPRESSION "SKIPPED:" TIMEOUT 120
        PROCESSORS ${PURR_WEB_TEST_PROCESSORS})
endif()
