# New .c files in this folder are picked up automatically on the next build.
file(GLOB PURR_TEST_SOURCES CONFIGURE_DEPENDS *.c)

# The PNG reader's tests read what the tests' own writer wrote (png_write.c).

add_executable(purr_tests ${PURR_TEST_SOURCES})
target_include_directories(purr_tests PRIVATE "${PROJECT_SOURCE_DIR}/engine/src")
target_link_libraries(purr_tests PRIVATE purr)

add_test(NAME purr_tests COMMAND purr_tests)
purr_threads_test(purr_tests) # The workers' and the jobs' own tests start threads

if(PURR_SANITIZE_THREAD)
    set_tests_properties(purr_tests PROPERTIES TIMEOUT 1800)
endif()

# Prove that this configuration detects a memory error, rather than merely
# compiling a successful test with flags that might no longer instrument it.
if(PURR_SANITIZE)
    add_executable(purr_sanitizer_probe sanitizer/use_after_free.c)
    target_link_libraries(purr_sanitizer_probe PRIVATE purr_flags)
    add_test(NAME purr_sanitizer_detects_use_after_free
        COMMAND "${CMAKE_COMMAND}" "-DPROBE=$<TARGET_FILE:purr_sanitizer_probe>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/sanitizer/check.cmake")
endif()

# A run nobody watches (PURR_HIDDEN, see purr/page.h): what the variable does
# to a program, with it set and with it empty, whichever the
# one who runs the tests has.
if(NOT PURR_WEB AND NOT PURR_ANDROID AND NOT PURR_IOS)
    add_test(NAME purr_tests_hidden COMMAND purr_tests hidden_is_what_the_environment_says)
    set_tests_properties(purr_tests_hidden PROPERTIES ENVIRONMENT PURR_HIDDEN=1)
    add_test(NAME purr_tests_watched COMMAND purr_tests hidden_is_what_the_environment_says)
    set_tests_properties(purr_tests_watched PROPERTIES ENVIRONMENT PURR_HIDDEN=)
endif()

# The calls a system written in C can get wrong (purr/rows.h) stop the program,
# each saying which function it was, in which system, and what to write
# instead: a program that makes one of them, and what it has to say.
add_executable(purr_rows_stops stops/rows_stops.c)
target_link_libraries(purr_rows_stops PRIVATE purr)
function(purr_rows_stop call says)
    add_test(NAME purr_rows_stops_${call} COMMAND purr_rows_stops ${call})
    set_tests_properties(purr_rows_stops_${call} PROPERTIES TIMEOUT 30 PASS_REGULAR_EXPRESSION "${says}")
endfunction()
purr_rows_stop(component "purr_rows_floats, in the system 'Game.Move': it has 3 components, so there's no component 3")
purr_rows_stop(none "purr_rows_ints, in the system 'Game.Step': there's no component 0")
purr_rows_stop(narrow "purr_rows_ints, in the system 'Game.Move': component 2 is 6 bytes, which isn't a multiple of 4.*purr_rows_get and purr_rows_set")
purr_rows_stop(offset "purr_rows_floats, in the system 'Game.Move': no 4-byte field starts at offset 2 of component 0 .8 bytes.*offsetof")
purr_rows_stop(past "purr_rows_floats_mut, in the system 'Game.Move': no 4-byte field starts at offset 8 of component 1")
purr_rows_stop(mut "purr_rows_floats_mut, in the system 'Game.Move': component 0 is read-only.*write 'mut' before it")
purr_rows_stop(set "purr_rows_set, in the system 'Game.Move': component 0 is read-only")
purr_rows_stop(same "purr_rows_same, in the system 'Game.Move': bytes 4 to 12 aren't 4-byte fields of component 0 .8 bytes.*offsetof")
purr_rows_stop(same_entities "purr_rows_same, in the system 'Game.Move': entities have no fields.*PURR_ROWS_ENTITIES")
purr_rows_stop(touch "purr_rows_touch, in the system 'Game.Move': component 0 is read-only")
purr_rows_stop(touch_piece "purr_rows_touch, in the system 'Game.Move': this system runs on several threads, so it can't touch a page.*mut. singleton")
purr_rows_stop(row "purr_rows_get, in the system 'Game.Move': row 4 doesn't exist. the run has 4 rows")
purr_rows_stop(get_fits "purr_rows_get, in the system 'Game.Move': component 0 is 8 bytes, and the struct given for it has 4.*every field")
purr_rows_stop(set_fits "purr_rows_set, in the system 'Game.Move': component 1 is 8 bytes, and the struct given for it has 4.*every field")
