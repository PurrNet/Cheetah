// Each kind of smith has what it makes, the same whatever its rows ran on: one thread, or pools of two, three and eight
// (objects_made_by_kind.purr).
#include "game.h"
#include "jobs_in_turn.h"
#include "purr_test.h"

enum { TICKS = 24, SMITHS = 60 };

// What Count says after tick `t`: a coin lies there for the three ticks after its own, a purse has the last three, and a badge
// is polished each tick
static void model(const int t, int *loose, int *purses, int *badges)
{
    *loose = *purses = *badges = 0;
    for (int id = 0; id < SMITHS; id++) {
        for (int s = t > 3 ? t - 3 : 1; s < t; s++) if ((s + id) % 4 == 0) *loose += id + s;
        const int kind = id % 6;
        if (kind == 1 || kind > 3) for (int s = t > 3 ? t - 2 : 1; s <= t; s++) *purses += id * 2 + s;
        if (kind == 2 || kind == 4) *badges += id + t;
    }
}

PURR_TEST(each_kind_of_entity_has_what_it_makes)
{
    static purr_world one, many;
    for (uint32_t turn = 1; turn <= 3; turn++) {
        purr_world_init(&one, 1.0f);
        purr_world_init(&many, 1.0f);
        uint32_t in_runs = 0;
        for (int t = 1; t <= TICKS; t++) {
            purr_world_tick(&one);
            purr_world_tick_on(&many, purr_jobs_by_turns(turn, NULL));
            PURR_REQUIRE(purr_world_hash(&one) == purr_world_hash(&many));
            int loose, purses, badges;
            model(t, &loose, &purses, &badges);
            PURR_CHECK(many.Till.loose == loose);
            PURR_CHECK(many.Till.purses == purses);
            PURR_CHECK(many.Till.badges == badges);
        }
        for (size_t i = 0; i < sizeof many.purr_stores / sizeof *many.purr_stores; i++) in_runs += many.purr_stores[i].runs_kept != NULL;
        PURR_CHECK(in_runs > 0); // They were made in runs
        purr_world_free(&many);
        purr_world_free(&one);
    }
}
