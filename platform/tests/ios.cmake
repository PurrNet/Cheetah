# The platform layer's tests in an iOS build (PURR_IOS), which the simulator runs, included by
# platform/CMakeLists.txt in place of the rest of it. Each is the test of the same name there, which says what it
# checks: keep the two alike.

purr_add_game(purr_platform_migrate SOURCES tests/migrate.purr NAME game LAYOUT
    HOST tests/migrate.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_migrate PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_platform_migrate PRIVATE purr_platform)
add_test(NAME purr_platform_migrate COMMAND purr_platform_migrate)

purr_add_game(purr_platform_jobs SOURCES tests/jobs.purr tests/jobs_tasks.c NAME game
    HOST tests/jobs.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_jobs PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_platform_jobs PRIVATE purr_platform)
add_test(NAME purr_platform_jobs COMMAND purr_platform_jobs)
set_tests_properties(purr_platform_jobs PROPERTIES TIMEOUT 120)

# Purr inside another program's frame: what an iOS game under Unity is
foreach(embedded embed travel embed_shards)
    # embed.purr's prefab file beside it, as platform/CMakeLists.txt lists it
    set(prefabs "")
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/${embedded}.tprefab")
        set(prefabs "tests/${embedded}.tprefab")
    endif()
    purr_add_game(purr_platform_${embedded} SOURCES tests/${embedded}.purr ${prefabs} NAME game EMBED
        HOST tests/${embedded}.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
    target_include_directories(purr_platform_${embedded} PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
    target_link_libraries(purr_platform_${embedded} PRIVATE purr_platform)
    add_test(NAME purr_platform_${embedded} COMMAND purr_platform_${embedded})
    set_tests_properties(purr_platform_${embedded} PROPERTIES TIMEOUT 120)
endforeach()

add_executable(purr_platform_io tests/io.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_io PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_platform_io PRIVATE purr_platform)
add_test(NAME purr_platform_io COMMAND purr_platform_io)

add_executable(purr_platform_rtc tests/rtc.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_rtc PRIVATE "${PROJECT_SOURCE_DIR}/tests" src)
target_link_libraries(purr_platform_rtc PRIVATE purr_platform)
add_test(NAME purr_platform_rtc COMMAND purr_platform_rtc)
set_tests_properties(purr_platform_rtc PROPERTIES ENVIRONMENT PURR_RTC_LOCAL=1)

add_executable(purr_platform_rtc_fuzz tests/rtc_fuzz.c)
target_include_directories(purr_platform_rtc_fuzz PRIVATE src)
target_link_libraries(purr_platform_rtc_fuzz PRIVATE purr_platform)
add_test(NAME purr_platform_rtc_fuzz COMMAND purr_platform_rtc_fuzz 2000)
set_tests_properties(purr_platform_rtc_fuzz PROPERTIES ENVIRONMENT PURR_RTC_LOCAL=1)

add_executable(purr_platform_udp tests/udp.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purr_platform_udp PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_platform_udp PRIVATE purr_platform)
add_test(NAME purr_platform_udp COMMAND purr_platform_udp)
