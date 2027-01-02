#include "game.h"
#include "purr_test.h"

#define THINGS 24

#define TABLES(X) X(arch0_Body_Ran_Enemy) X(arch1_Ran_Enemy_Marked) X(arch2_Ran) X(arch3_Ran_Turret) X(arch4_Ran_Enemy) \
    X(arch5_Ran_Rocket) X(arch6_Ran_Dead_Rocket) X(arch7_Ran_Banner) X(arch8_Ran_Enemy_Dead) X(arch9_Body_Ran) \
    X(arch10_Owner_Body_Ran) X(arch11_Owner_Body_Ran_Turret)

#include "predict_ran_test.h"

#if defined OWNED
enum { PLACELESS = NONE, NEAR = NONE, FAR = NONE, FIRSTS = FIRST, SECONDS = SECOND };
#elif defined RANGE
enum { PLACELESS = BOTH, NEAR = BOTH, FAR = NONE, FIRSTS = BOTH, SECONDS = BOTH };
#else
enum { PLACELESS = BOTH, NEAR = BOTH, FAR = BOTH, FIRSTS = BOTH, SECONDS = BOTH };
#endif

static const int expected[THINGS] = {
    [1] = FIRST, [2] = SECOND, [3] = BOTH, [4] = BOTH, [5] = SECOND,
    [6] = FIRST, [7] = FIRST, [8] = SECOND, [9] = NONE, [10] = FIRST, // What's under another thing
    [11] = FIRST, [12] = SECOND, [13] = PLACELESS, [14] = BOTH, [15] = SECOND, [16] = SECOND,
    [17] = PLACELESS, [18] = NEAR, [19] = FAR,
    [20] = FIRSTS, [21] = NONE, [22] = SECONDS, [23] = NONE, // The players' own
};

PURR_TEST(a_filter_says_what_a_client_predicts)
{
    expect_predicted(expected);
}
