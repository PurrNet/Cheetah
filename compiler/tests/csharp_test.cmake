# Builds purr-cs into OUT and runs every test folder of the C# front end with PURRC.
# With STEP=build it only builds (purr_csharp_build, the fixture the parts need); with STEP=tests it only runs the
# tests, and with SHARD=<i>/<n> the i-th of n parts of them (purr_csharp_<i>: Cli/Program.cs, --shard).
if(NOT STEP STREQUAL "tests")
    execute_process(COMMAND "${DOTNET}" build "${SOURCE}/Cli" -c Release -o "${OUT}" --nologo -v q
        RESULT_VARIABLE built OUTPUT_VARIABLE said ERROR_VARIABLE said)
    if(NOT built EQUAL 0)
        message(FATAL_ERROR "purr-cs didn't build:\n${said}")
    endif()
    if(STEP STREQUAL "build")
        return()
    endif()
endif()
# tests/: the spelling's own tests, and each folder of tests/examples/ (the docs' examples written in C#);
# tests/pending/ (examples waiting on a gap) isn't run
# Through dotnet rather than purr-cs's own launcher, which finds no runtime where dotnet isn't installed in its
# default place and DOTNET_ROOT isn't set (GitHub's macOS runners)
# ...and the analyzer dev.purrnet.cheetah ships, run as an IDE runs it with the last build's schedule handed to
# it (`analyzer-hints`, Cli/AnalyzerTest.cs)
set(shard)
if(SHARD)
    set(shard --shard "${SHARD}")
endif()
execute_process(COMMAND "${DOTNET}" "${OUT}/purr-cs.dll" --tests "${SOURCE}/tests" --purrc "${PURRC}"
        --analyzer "${SOURCE}/../../unity/dev.purrnet.cheetah/Runtime/Api/Analyzer/PurrNet.Cheetah.CSharp.Analyzer.dll"
        ${shard}
    RESULT_VARIABLE passed)
if(NOT passed EQUAL 0)
    message(FATAL_ERROR "the C# front end's tests failed")
endif()
