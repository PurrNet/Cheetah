# purr_add_web_test(<name> TARGET <target> [QUERY <query>] [EXPECT <text>] [SECONDS <n>])
#
# Web builds: adds a test that serves <target>'s page to headless Chrome or
# Edge in real time (cmake/run_web_served_test.mjs) and passes if the page
# exits with 0. The page draws nothing, so the browser needs no GPU. The page's
# shell must send its output and exit code back, as
# platform/web/test_shell.html does. The page is cross-origin isolated, so the
# program runs on threads. The test is skipped if no browser is found.
#
# QUERY is the program's own words, before anything else in the page's
# address. EXPECT is a line the program has to print. SECONDS is how long the
# page has to give its result, 120 unless a test's work needs more; the runner
# then asks the page where it stands, which can take 50 more: CTest's guard is
# SECONDS + 50.

# For web builds' tests, and desktop rooms against a browser (platform/tests/rooms.mjs).
find_program(PURR_BROWSER
    NAMES chrome google-chrome chromium chromium-browser msedge "Google Chrome"
    PATHS
        "C:/Program Files/Google/Chrome/Application"
        "C:/Program Files (x86)/Microsoft/Edge/Application"
        "/Applications/Google Chrome.app/Contents/MacOS"
    DOC "Chrome or Edge, for web tests")
find_program(PURR_FIREFOX
    NAMES firefox
    PATHS "C:/Program Files/Mozilla Firefox" "/Applications/Firefox.app/Contents/MacOS"
    DOC "Firefox, for desktop rooms against a second browser")

# A page's program runs its ticks on workers across the host's CPUs. Account
# for them in CTest's budget, so concurrent browsers and WASI tests don't starve
# a page while its real-time guard is running. This is the build host even
# when the tests themselves are compiled for WebAssembly.
include(ProcessorCount)
ProcessorCount(PURR_WEB_TEST_PROCESSORS)
if(NOT PURR_WEB_TEST_PROCESSORS GREATER 0)
    set(PURR_WEB_TEST_PROCESSORS 1)
endif()

function(purr_add_web_test name)
    cmake_parse_arguments(ARG "" "TARGET;QUERY;EXPECT;SECONDS" "" ${ARGN})
    if(ARG_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "purr_add_web_test(${name}): unknown arguments ${ARG_UNPARSED_ARGUMENTS}")
    endif()
    set(page "$<TARGET_FILE_DIR:${ARG_TARGET}>/${ARG_TARGET}.html")
    set(expect "")
    if(ARG_EXPECT)
        set(expect --expect "${ARG_EXPECT}")
    endif()
    if(NOT ARG_SECONDS)
        set(ARG_SECONDS 120)
    endif()
    math(EXPR guard "${ARG_SECONDS} + 50")
    add_test(NAME ${name}
        COMMAND "${PURR_NODE}" "${PROJECT_SOURCE_DIR}/cmake/run_web_served_test.mjs" "${PURR_BROWSER}" "${page}"
            "${CMAKE_CURRENT_BINARY_DIR}/${name}-browser" "${ARG_QUERY}" ${expect} --seconds ${ARG_SECONDS})
    set_tests_properties(${name} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIPPED:" TIMEOUT ${guard}
        PROCESSORS ${PURR_WEB_TEST_PROCESSORS})
endfunction()
