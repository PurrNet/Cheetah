# The tests whose programs start real threads carry the label `threads`, which the tsan preset runs:
# `ctest -L threads` lists them in any build. Their programs are gathered in the global
# PURR_THREADS_PROGRAMS, and the target purr_threads_programs builds them and nothing else.

# purr_threads_test(<test> [<program>...]): <test> starts threads, in its <program>s (by default the target of its
# own name, as `add_test(NAME x COMMAND x)` has it)
function(purr_threads_test test)
    get_property(labels TEST ${test} PROPERTY LABELS)
    if(NOT "threads" IN_LIST labels)
        set_property(TEST ${test} APPEND PROPERTY LABELS threads)
    endif()
    set(programs ${ARGN})
    if(NOT programs AND TARGET ${test})
        set(programs ${test})
    endif()
    set_property(GLOBAL APPEND PROPERTY PURR_THREADS_PROGRAMS ${programs})
endfunction()

# purr_threads_tests_linking_platform([EXCEPT <test>...]): every test of the calling folder whose program, the target of its name,
# links the platform layer, whose pool runs a game's ticks on real threads (a game's test asks for it so, with a
# define of its own: PURR_GATHER_THREADS and the like). Called at the folder's end, after its links. A test added
# there later is labelled with nothing to edit. EXCEPT: long ones, whose cases that start threads are tests of their own.
function(purr_threads_tests_linking_platform)
    cmake_parse_arguments(PARSE_ARGV 0 arg "" "" "EXCEPT")
    get_property(tests DIRECTORY PROPERTY TESTS)
    if(arg_EXCEPT)
        list(REMOVE_ITEM tests ${arg_EXCEPT})
    endif()
    foreach(test IN LISTS tests)
        if(TARGET ${test})
            get_target_property(libraries ${test} LINK_LIBRARIES)
            if("purr_platform" IN_LIST libraries)
                purr_threads_test(${test})
            endif()
        endif()
    endforeach()
endfunction()

# The target, made once every folder has said its tests (the end of the top folder)
function(_purr_threads_programs_target)
    get_property(programs GLOBAL PROPERTY PURR_THREADS_PROGRAMS)
    add_custom_target(purr_threads_programs)
    if(programs)
        list(REMOVE_DUPLICATES programs)
        add_dependencies(purr_threads_programs ${programs})
    endif()
endfunction()
cmake_language(DEFER CALL _purr_threads_programs_target)
