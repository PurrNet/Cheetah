# The tests that say another CPU or compiler plays the same match: the engine's own, the platform layer's with no
# window (an iOS build's are in platform/tests/ios.cmake), and the compiler's fixtures that pin a simulation's bits or
# run a match. Every release runs them on ARM (release.yml), and an iOS build in the simulator, compiled by Xcode's
# clang as a Unity player's Xcode project compiles them. Not every e2e fixture: Apple's clang takes minutes over some
# games' generated C.
#
#   cmake --build --preset ios-simulator --target purr_cpu_tests
#   ctest --preset ios-simulator -R "$(cat build/ios-simulator/cpu_tests.txt)"
set(PURR_CPU_TESTS
    purr_tests
    purr_platform_migrate purr_platform_jobs purr_platform_embed purr_platform_travel purr_platform_embed_shards
    purr_platform_io purr_platform_rtc purr_platform_rtc_fuzz purr_platform_udp)
foreach(fixture crossplatform crossplatform_text random random_local_order random_net rolls math double float_bits nan_bits
        vector_equality edge_cases transforms net predict delta handover skinned baked_poses retargeting storage
        shards visibility_repairs tasks parallel sort maps)
    list(APPEND PURR_CPU_TESTS purrc_e2e_${fixture})
endforeach()
# The physics packages' C, which a game that lists one compiles with the same compiler: their pinned hashes
list(APPEND PURR_CPU_TESTS purr_box2d_stack purr_box2d_course purr_box2d_complete purr_box2d_rewind purr_box2d_weights
    purr_box3d_stack purr_box3d_course purr_box3d_complete purr_box3d_rewind purr_box3d_joints purr_box3d_mesh)
foreach(test IN LISTS PURR_CPU_TESTS)
    if(NOT TARGET ${test})
        message(FATAL_ERROR "cmake/cpu_tests.cmake lists ${test}, but this build has no such target")
    endif()
endforeach()
add_custom_target(purr_cpu_tests DEPENDS ${PURR_CPU_TESTS})
if(PURR_IOS)
    add_dependencies(purr_cpu_tests purr_ios_run)
endif()
list(JOIN PURR_CPU_TESTS "|" purr_cpu_regex)
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/cpu_tests.txt" CONTENT "^(${purr_cpu_regex})$\n" @ONLY)
