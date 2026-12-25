# Included by packages/CMakeLists.txt. A physics package in a game whose code sets the match's time scale
# (test/time_scale_test.c): built with what purr unity adds to every game, the package's unity.json "source".
foreach(dimension 2 3)
    purr_add_game(purr_box${dimension}d_time_scale
        SOURCES box${dimension}d/bridge.c box${dimension}d/test/time_scale.purr
        NAME time_scale PACKAGES Box${dimension}D box${dimension}d/box${dimension}d.purr "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box${dimension}D.purr"
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/time_scale_test.c)
    target_include_directories(purr_box${dimension}d_time_scale PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purr_box${dimension}d_time_scale PRIVATE TIME_SCALE_${dimension}D=1)
    target_link_libraries(purr_box${dimension}d_time_scale PRIVATE purr_box${dimension}d)
    add_test(NAME purr_box${dimension}d_time_scale COMMAND purr_box${dimension}d_time_scale)
    set_tests_properties(purr_box${dimension}d_time_scale PROPERTIES TIMEOUT 120)
endforeach()
