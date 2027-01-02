#include "game.h"
#include "purr_test.h"

#define THINGS 25

#define TABLES(X) X(arch0_Body_Ran) X(arch2_Ran_Link) X(arch3_Ran_Link_Spot) X(arch4_Ran_Link_Tag) X(arch5_Ran) X(arch6_Ran_Link_Late) \
    X(arch7_Ran_Piece) X(arch8_Ran_Link_Piece) X(arch9_Owner_Ran_Link) X(arch10_Owner_Body_Ran) X(arch12_Ran_Tag)

#include "predict_ran_test.h"

#if defined OWNED
enum { PLACELESS = NONE, PLACED = NONE, UNDER = FIRST, PART = FIRST, PART_TOO = FIRST }; // What names nothing, or has a place of its own, goes by its owner
#elif defined RANGE
enum { PLACELESS = BOTH, PLACED = NONE, UNDER = FIRST, PART = BOTH, PART_TOO = NONE };
#else
enum { PLACELESS = BOTH, PLACED = BOTH, UNDER = NONE, PART = BOTH, PART_TOO = NONE }; // (What it's under is what the filter says no to)
#endif

static const int expected[THINGS] = {
    [1] = FIRST, [2] = SECOND, [3] = NONE, [4] = NONE,                     // The bodies
    [5] = FIRST, [6] = SECOND, [7] = BOTH, [8] = NONE,                     // Links between two of them
    [9] = PLACELESS, [10] = PLACELESS, [11] = NONE,                        // What they name isn't there, or one of them isn't
    [12] = PLACED, [13] = UNDER,                                           // Has a place, and is under something
    [14] = SECOND, [15] = FIRST,                                           // Names others in two components, and in one it got later
    [16] = FIRST, [17] = NONE,                                             // Named others until a while ago
    [18] = NONE, [19] = PLACELESS,                                         // Names a link, which isn't followed on
    [20] = FIRST, [21] = SECOND,                                           // The players' own, which name what's far
    [22] = PART, [23] = PART, [24] = PART_TOO,                             // Part of the first's, what names that, and both at once
};

PURR_TEST(what_names_others_goes_with_them)
{
    expect_predicted(expected);
}
