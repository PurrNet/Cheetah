#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(entity_order_is_by_tick_then_by_what_made_them)
{
    purr_world_init(&world, 1.0f / 30.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    purr_entity made[7] = {0};
    int answers[7] = {0}, seen = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Made(&world, e)) continue;
        const Made m = purr_get_Made(&world, e);
        PURR_REQUIRE(m.number >= 0 && m.number < 7 && purr_entity_is_null(made[m.number]));
        made[m.number] = e;
        answers[m.number] = m.answers;
        seen++;
    }
    PURR_REQUIRE(seen == 7);
    // Two lines made 0 to 5 in turns, in one tick: 0, 2 and 4, and 1, 3 and 5. A later tick made 6
    for (int i = 0; i < 4; i++) PURR_CHECK(purr_entity_compare(made[i], made[i + 2]) < 0);
    for (int i = 0; i < 6; i++) PURR_CHECK(purr_entity_compare(made[i], made[6]) < 0);
    // What the game's own code answered, against 2
    for (int i = 0; i < 7; i++) {
        const int order = purr_entity_compare(made[i], made[2]);
        PURR_CHECK(answers[i] == (order < 0 ? 11 : order == 0 ? 1010 : 1100) && (order == 0) == (i == 2));
        PURR_CHECK(purr_entity_compare(made[2], made[i]) == -order);
    }
    purr_world_free(&world);
}
