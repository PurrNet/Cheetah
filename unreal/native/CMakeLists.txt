# Unreal's side of purr/embed.h: purr_unreal, a library in plain C the plugin (unreal/Purr) loads, as MSVC can't read the
# engine's headers as C++. It loads the embed purr builds for each project.
add_library(purr_unreal SHARED
    purr_unreal.c
    "${PROJECT_SOURCE_DIR}/platform/src/embed_index.c"
    "${PROJECT_SOURCE_DIR}/platform/src/embed_load.c"
    "${PROJECT_SOURCE_DIR}/platform/src/embed_shown.c"
    "${PROJECT_SOURCE_DIR}/platform/src/embed_view.c")
target_compile_definitions(purr_unreal PRIVATE PURR_UNREAL_BUILD)
target_include_directories(purr_unreal PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(purr_unreal PRIVATE "${PROJECT_SOURCE_DIR}/platform/include" "${PROJECT_SOURCE_DIR}/engine/include")
target_link_libraries(purr_unreal PRIVATE purr_flags purr_pic purr_get ${CMAKE_DL_LIBS})
# The sanitizer builds hold what a packet of what is shown keeps of the last one against what copying it gives
if(PURR_SANITIZE OR PURR_SANITIZE_THREAD)
    set_source_files_properties("${PROJECT_SOURCE_DIR}/platform/src/embed_shown.c" PROPERTIES COMPILE_DEFINITIONS PURR_PACKET_CHECKS=1)
endif()
if(UNIX AND NOT APPLE)
    target_link_options(purr_unreal PRIVATE "-Wl,--exclude-libs,ALL")
endif()
set_target_properties(purr_unreal PROPERTIES C_VISIBILITY_PRESET hidden)

add_executable(purr_unreal_bridge tests/bridge.c)
target_include_directories(purr_unreal_bridge PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(purr_unreal_bridge PRIVATE purr_flags ${CMAKE_DL_LIBS})
add_executable(purr_unreal_crowd tests/crowd.c) # What a frame of ten thousand Actors costs, less Unreal's own part
target_include_directories(purr_unreal_crowd PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(purr_unreal_crowd PRIVATE purr_flags ${CMAKE_DL_LIBS})
add_executable(purr_unreal_shown tests/shown.c) # What the bridge says changed, against everything read again
target_include_directories(purr_unreal_shown PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(purr_unreal_shown PRIVATE purr_flags ${CMAKE_DL_LIBS})
add_executable(purr_unreal_rules tests/rules.c) # What a tick of lowered C++ costs, beside the same rules in Purr by hand
target_include_directories(purr_unreal_rules PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(purr_unreal_rules PRIVATE purr_flags ${CMAKE_DL_LIBS})
foreach(one bridge crowd shown rules) # Each loads it
    add_dependencies(purr_unreal_${one} purr_unreal)
endforeach()
if(PURR_TEST_INSTALLATION)
    # It and purr_unreal_rooms build in tests/game: one at a time
    add_test(NAME purr_unreal_bridge
        COMMAND "${CMAKE_COMMAND}" "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DBRIDGE=$<TARGET_FILE:purr_unreal_bridge>" "-DLIBRARY=$<TARGET_FILE:purr_unreal>"
            "-DGAME=${CMAKE_CURRENT_SOURCE_DIR}/tests/game" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/bridge"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/bridge.cmake")
    set_tests_properties(purr_unreal_bridge PROPERTIES TIMEOUT 300 LABELS unreal RESOURCE_LOCK purr_unreal_game)
    add_test(NAME purr_unreal_crowd
        COMMAND "${CMAKE_COMMAND}" "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DLOWER=$<TARGET_FILE:purr_cli>" "-DCROWD=$<TARGET_FILE:purr_unreal_crowd>" "-DLIBRARY=$<TARGET_FILE:purr_unreal>"
            "-DGAME=${CMAKE_CURRENT_SOURCE_DIR}/tests/crowd" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/crowd"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/crowd.cmake")
    set_tests_properties(purr_unreal_crowd PROPERTIES TIMEOUT 400 LABELS unreal)
    add_test(NAME purr_unreal_rules
        COMMAND "${CMAKE_COMMAND}" "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DLOWER=$<TARGET_FILE:purr_cli>" "-DRULES=$<TARGET_FILE:purr_unreal_rules>" "-DLIBRARY=$<TARGET_FILE:purr_unreal>"
            "-DGAME=${CMAKE_CURRENT_SOURCE_DIR}/tests/rules" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/rules"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/rules.cmake")
    set_tests_properties(purr_unreal_rules PROPERTIES TIMEOUT 600 LABELS unreal)
    add_test(NAME purr_unreal_shown
        COMMAND "${CMAKE_COMMAND}" "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DSHOWN=$<TARGET_FILE:purr_unreal_shown>" "-DLIBRARY=$<TARGET_FILE:purr_unreal>"
            "-DGAME=${CMAKE_CURRENT_SOURCE_DIR}/tests/shown" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/shown"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/shown.cmake")
    set_tests_properties(purr_unreal_shown PROPERTIES TIMEOUT 500 LABELS unreal)
    if(PURR_NODE)
        add_test(NAME purr_unreal_rooms
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/rooms.mjs" "$<TARGET_FILE:purr_unreal_bridge>"
                "$<TARGET_FILE:purr_unreal>" "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
                "${CMAKE_CURRENT_BINARY_DIR}/rooms")
        set_tests_properties(purr_unreal_rooms PROPERTIES TIMEOUT 300 LABELS unreal RESOURCE_LOCK purr_unreal_game)
    endif()
endif()
# The plugin in a real Unreal, where the configure names one: -DPURR_UNREAL="C:/Program Files/Epic Games/UE_5.8"
set(PURR_UNREAL "" CACHE PATH "An Unreal Engine 5.8 or later, by the folder that has its Engine folder, that the plugin's tests run in")
if(PURR_UNREAL AND PURR_TEST_INSTALLATION AND PURR_NODE)
    if(NOT EXISTS "${PURR_UNREAL}/Engine/Build/BatchFiles")
        message(FATAL_ERROR "PURR_UNREAL names ${PURR_UNREAL}, which has no Engine/Build/BatchFiles: name the folder that has Unreal's Engine folder")
    endif()
    add_test(NAME purr_unreal_editor
        COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/unreal/tests/run.mjs" --unreal "${PURR_UNREAL}"
            --library "$<TARGET_FILE:purr_unreal>" --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            --bridge "$<TARGET_FILE:purr_unreal_bridge>" --work "${CMAKE_BINARY_DIR}/unreal")
    set_tests_properties(purr_unreal_editor PROPERTIES TIMEOUT 4200 LABELS unreal RUN_SERIAL TRUE)
    # The developer pages' examples by what its build left
    add_test(NAME purr_docs_unreal_editor
        COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/unreal/tests/docs.mjs" --unreal "${PURR_UNREAL}" --work "${CMAKE_BINARY_DIR}/unreal")
    set_tests_properties(purr_docs_unreal_editor PROPERTIES TIMEOUT 900 LABELS "docs;unreal" DEPENDS purr_unreal_editor
        SKIP_REGULAR_EXPRESSION "SKIPPED:")
    # Two editors in one match, in copies of the project its build left
    add_test(NAME purr_unreal_shared_play
        COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/unreal/tests/shared_play.mjs" --unreal "${PURR_UNREAL}"
            --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}" --work "${CMAKE_BINARY_DIR}/unreal")
    add_test(NAME purr_unreal_shared_rooms
        COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/unreal/tests/shared_rooms.mjs" --unreal "${PURR_UNREAL}"
            --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}" --work "${CMAKE_BINARY_DIR}/unreal")
    set_tests_properties(purr_unreal_shared_rooms PROPERTIES TIMEOUT 1200 LABELS unreal RUN_SERIAL TRUE DEPENDS purr_unreal_editor
        SKIP_REGULAR_EXPRESSION "SKIPPED:")
    set_tests_properties(purr_unreal_shared_play PROPERTIES TIMEOUT 1200 LABELS unreal RUN_SERIAL TRUE DEPENDS purr_unreal_editor
        SKIP_REGULAR_EXPRESSION "SKIPPED:")
    add_test(NAME purr_unreal_demo
        COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/unreal/tests/demo.mjs" --unreal "${PURR_UNREAL}"
            --library "$<TARGET_FILE:purr_unreal>" --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            --work "${CMAKE_BINARY_DIR}/unreal")
    set_tests_properties(purr_unreal_demo PROPERTIES TIMEOUT 2400 LABELS unreal RUN_SERIAL TRUE)
    add_test(NAME purr_unreal_package
        COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/unreal/tests/package.mjs" --unreal "${PURR_UNREAL}"
            --library "$<TARGET_FILE:purr_unreal>" --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            --work "${CMAKE_BINARY_DIR}/unreal")
    set_tests_properties(purr_unreal_package PROPERTIES TIMEOUT 3600 LABELS unreal RUN_SERIAL TRUE)
endif()
