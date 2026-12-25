# Builds the post-processor's tests outside Unity (unity/tests/weaver) into OUT, and runs them. Everything the build
# makes is under OUT: the projects' intermediate files too (PurrIntermediate, weaver/Directory.Build.props).
execute_process(COMMAND "${DOTNET}" build "${SOURCE}/Tests" -o "${OUT}/bin" "-p:PurrIntermediate=${OUT}/obj" --nologo -v q
    RESULT_VARIABLE built OUTPUT_VARIABLE said ERROR_VARIABLE said)
if(NOT built EQUAL 0)
    message(FATAL_ERROR "the post-processor's tests didn't build:\n${said}")
endif()
execute_process(COMMAND "${DOTNET}" "${OUT}/bin/PurrNet.Cheetah.Weaver.Tests.dll" RESULT_VARIABLE passed)
if(NOT passed EQUAL 0)
    message(FATAL_ERROR "the post-processor's tests failed")
endif()
