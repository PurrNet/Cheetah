# A game on a network of its own (purr/network.h). Its test is two
# players of it in one program, in a match over udp.c's sockets on this
# machine; for the web, where there's no UDP, that the game builds and
# registers nothing.
purr_add_game(purr_network_udp SOURCES game.purr test/drive.purr udp.c NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/udp_test.c)
target_include_directories(purr_network_udp PRIVATE "${PROJECT_SOURCE_DIR}/tests" "${PROJECT_SOURCE_DIR}/packages/test")
if(WIN32)
    target_link_libraries(purr_network_udp PRIVATE ws2_32)
endif()
add_test(NAME purr_network_udp COMMAND purr_network_udp)
set_tests_properties(purr_network_udp PROPERTIES TIMEOUT 120)

# What the example's network has none of: host migration, `failed` and
# `update`, on a network that is the test's memory (test/migrate_test.c),
# under a game like the example's with host migration on. Three players in
# one program, in made-up time.
purr_add_game(purr_network_migrate SOURCES test/migrate.purr NAME game
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/migrate_test.c)
target_include_directories(purr_network_migrate PRIVATE "${PROJECT_SOURCE_DIR}/tests" "${PROJECT_SOURCE_DIR}/packages/test")
add_test(NAME purr_network_migrate COMMAND purr_network_migrate)
set_tests_properties(purr_network_migrate PROPERTIES TIMEOUT 120)

# The same game under the standard host (purr/run.h): what the host itself
# does with the game's network.
if(TARGET purr_platform AND NOT PURR_WEB AND NOT PURR_ANDROID)
    purr_add_game(purr_network_hosted SOURCES game.purr test/hosted.purr udp.c test/hosted.c)
    add_test(NAME purr_network_hosted COMMAND purr_network_hosted --frames 20)
    set_tests_properties(purr_network_hosted PROPERTIES TIMEOUT 120
        PASS_REGULAR_EXPRESSION "the standard host opened the match on the game's network"
        FAIL_REGULAR_EXPRESSION "didn't open the match")
endif()
