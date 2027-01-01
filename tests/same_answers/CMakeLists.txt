# What simulated code means, held to the language it is written in (run.mjs): the same programs run by .NET, Godot, Node
# and a C++ compiler, and as the match each front end lowers them to. One test a front end, each where its language is
# on this machine, with an installed purr (PURR_TEST_INSTALLATION), whose engine the matches are built of. Labelled
# conformance, as the tests of every front end beside the others are: Validate's machine for those has all of them.
if(NOT PURR_NODE OR PURR_WEB OR PURR_ANDROID OR CMAKE_CROSSCOMPILING)
    return()
endif()
add_test(NAME purr_same_answers_judge COMMAND "${PURR_NODE}" --test "${CMAKE_CURRENT_SOURCE_DIR}/run.test.mjs")
if(NOT PURR_TEST_INSTALLATION)
    return()
endif()

# NAME: the test's, where a host has more than one
function(purr_same_answers host)
    cmake_parse_arguments(PARSE_ARGV 1 same "" "NAME" "")
    if(NOT same_NAME)
        set(same_NAME ${host})
    endif()
    add_test(NAME purr_same_answers_${same_NAME}
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/run.mjs" --host ${host}
            --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            --work "${CMAKE_CURRENT_BINARY_DIR}/${same_NAME}" ${same_UNPARSED_ARGUMENTS})
    set_tests_properties(purr_same_answers_${same_NAME} PROPERTIES TIMEOUT 900 LABELS conformance)
endfunction()

if(PURR_DOTNET)
    purr_same_answers(csharp --dotnet "${PURR_DOTNET}")
    purr_same_answers(godot-csharp --dotnet "${PURR_DOTNET}")
    # The written cases where two names are one object, which is off (compiler/csharp/Lowering/Lowerer.Sharing.cs)
    purr_same_answers(csharp NAME csharp-shared --shared yes --dotnet "${PURR_DOTNET}")
    purr_same_answers(godot-csharp NAME godot-csharp-shared --shared yes --dotnet "${PURR_DOTNET}")
    # Each builds purr-cs, whose intermediate files are beside its source: one at a time
    set_tests_properties(purr_same_answers_csharp purr_same_answers_godot-csharp purr_same_answers_csharp-shared
        purr_same_answers_godot-csharp-shared PROPERTIES RESOURCE_LOCK purr_csharp_build)
endif()
if(PURR_GODOT)
    purr_same_answers(gdscript --godot "${PURR_GODOT}")
endif()
if(PURR_CLANG)
    get_filename_component(clang_folder "${PURR_CLANG}" DIRECTORY)
    find_program(PURR_CLANGXX NAMES clang++ HINTS "${clang_folder}" NO_DEFAULT_PATH)
    if(PURR_CLANGXX)
        purr_same_answers(unreal --clang "${PURR_CLANGXX}")
    endif()
endif()
# Its plugin is built from web/, and it skips until `npm ci` has run there, as web/'s own tests do
purr_same_answers(typescript)
set_tests_properties(purr_same_answers_typescript PROPERTIES SKIP_REGULAR_EXPRESSION "web.node_modules isn.t there")
