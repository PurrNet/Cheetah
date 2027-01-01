#include "game.h"
#include "purr_test.h"

#define THINGS 22

#define TABLES(X) X(arch0_Body_Ran) X(arch2_Ran_Link) X(arch3_Ran_Link_Spot) X(arch4_Ran_Link_Tag) X(arch5_Ran) X(arch6_Ran_Link_Late) \
    X(arch7_Owner_Ran_Link) X(arch8_Owner_Body_Ran) X(arch10_Ran_Tag)

#include "predict_ran_test.h"

#if defined OWNED
enum { PLACELESS = NONE, PLACED = NONE, UNDER = FIRST }; // What names nothing, or has a place of its own, goes by its owner
#elif defined RANGE
enum { PLACELESS = BOTH, PLACED = NONE, UNDER = FIRST };
#else
enum { PLACELESS = BOTH, PLACED = BOTH, UNDER = NONE }; // (What it's under is what the filter says no to)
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
};

PURR_TEST(what_names_others_goes_with_them)
{
    expect_predicted(expected);
}
