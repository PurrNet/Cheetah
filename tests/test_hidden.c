#include <stdlib.h>
#include <string.h>

#include "purr/page.h"
#include "purr_test.h"

#ifdef _WIN32
#include <crtdbg.h>

__declspec(dllimport) unsigned int __stdcall GetErrorMode(void); // Windows', without its headers
#endif

// A run nobody watches is one with PURR_HIDDEN set to anything but nothing or
// 0, and on Windows its dialogs are off before main. CTest runs this with the
// variable set and with it empty (tests/CMakeLists.txt), and it holds either
// way for whoever runs purr_tests.
PURR_TEST(hidden_is_what_the_environment_says)
{
    const char *value = getenv("PURR_HIDDEN");
    const bool hidden = value && value[0] && strcmp(value, "0") != 0;
    PURR_CHECK(purr_hidden() == hidden);
#ifdef _WIN32
    // Asked without changing them: no bit in the mask, and the modes' own way of asking
    const unsigned stops = _set_abort_behavior(0, 0);
    const int asserts = _set_error_mode(_REPORT_ERRMODE);
    const unsigned boxes = 0x0001u | 0x0002u | 0x8000u; // As engine/src/page.c sets them
    if (hidden) {
        PURR_CHECK(stops == 0);
        PURR_CHECK(asserts == _OUT_TO_STDERR);
        PURR_CHECK((GetErrorMode() & boxes) == boxes);
    } else { // As the C runtime starts with them. The system's are this program's parent's
        PURR_CHECK(stops != 0);
        PURR_CHECK(asserts == _OUT_TO_DEFAULT);
    }
#ifdef _DEBUG
    for (int kind = _CRT_ERROR; kind <= _CRT_ASSERT; kind++) {
        PURR_CHECK(_CrtSetReportMode(kind, _CRTDBG_REPORT_MODE) == (hidden ? _CRTDBG_MODE_FILE : _CRTDBG_MODE_WNDW));
    }
#endif
#endif
}
