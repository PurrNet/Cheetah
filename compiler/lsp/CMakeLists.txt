# purrls: the Purr language server. Editors run it for completion,
# diagnostics, hovers, go to definition and semantic highlighting.
add_library(purrls_core STATIC analysis.c cdefs.c csharp.c json.c packages.c server.c unity_names.c)
target_link_libraries(purrls_core PUBLIC purrc_core)
target_include_directories(purrls_core PUBLIC .)
# "Go to definition" on built-ins opens the engine headers they're defined in.
target_compile_definitions(purrls_core PRIVATE "PURR_ENGINE_INCLUDE_DIR=\"${PROJECT_SOURCE_DIR}/engine/include\"")

add_executable(purrls main.c)
target_link_libraries(purrls PRIVATE purrls_core)
purr_deep_stack(purrls)
install(TARGETS purrls RUNTIME DESTINATION bin COMPONENT purr)
# Which files make up each game, for analysing them together (see cmake/Purr.cmake).
target_compile_definitions(purrls PRIVATE "PURR_GAMES_MANIFEST=\"${PURR_GAMES_MANIFEST}\"")
# The packages that come with purr, for a purrls that isn't installed: the repo's own (packages/).
target_compile_definitions(purrls PRIVATE "PURR_SOURCE_DIR=\"${PROJECT_SOURCE_DIR}\"")

if(WIN32)
    # Editors keep purrls running, and Windows won't overwrite a running
    # program. It does allow renaming one, so move it aside before linking.
    add_custom_command(TARGET purrls PRE_LINK
        COMMAND "${CMAKE_COMMAND}" "-DEXE=$<TARGET_FILE:purrls>" -P "${CMAKE_CURRENT_SOURCE_DIR}/move_aside.cmake"
        VERBATIM)
endif()

# Editors run a copy at a fixed path, build/tools/purrls, so they get the
# latest ordinary build. Sanitizer test builds keep their server in their
# own bin directory, without replacing the editor's server or its runtime.
if(NOT PURR_SANITIZE)
    set(PURRLS_EDITOR_COPY "${PROJECT_SOURCE_DIR}/build/tools/purrls${CMAKE_EXECUTABLE_SUFFIX}")
    add_custom_command(TARGET purrls POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${PROJECT_SOURCE_DIR}/build/tools"
        COMMAND "${CMAKE_COMMAND}" "-DEXE=${PURRLS_EDITOR_COPY}" -P "${CMAKE_CURRENT_SOURCE_DIR}/move_aside.cmake"
        COMMAND "${CMAKE_COMMAND}" -E copy "$<TARGET_FILE:purrls>" "${PURRLS_EDITOR_COPY}"
        VERBATIM)
endif()

add_executable(purrls_tests tests/lsp_test.c tests/json_test.c "${PROJECT_SOURCE_DIR}/tests/test_main.c")
target_include_directories(purrls_tests PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purrls_tests PRIVATE purrls_core purr)
# Where the tests make the games they open: in the build's folder, whatever directory they're run from.
target_compile_definitions(purrls_tests PRIVATE "PURRLS_TESTS_WORK_DIR=\"${CMAKE_CURRENT_BINARY_DIR}/purrls_tests_work\"")
add_test(NAME purrls_tests COMMAND purrls_tests)

# The real program over stdin and stdout, as an editor runs it.
add_test(NAME purrls_stdio
    COMMAND "${CMAKE_COMMAND}" "-DPURRLS=$<TARGET_FILE:purrls>" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/stdio_test.cmake")

# ...and over pipes, a message at a time, where it can tell that nothing more
# has arrived (see main.c).
if(PURR_NODE)
    add_test(NAME purrls_pipe
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/pipe_test.mjs" "$<TARGET_FILE:purrls>")
    set_tests_properties(purrls_pipe PROPERTIES TIMEOUT 120)
endif()
