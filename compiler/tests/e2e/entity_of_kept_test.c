// entity_of_kept.purr, built as purrc makes it and with every offered Transform kept (PURR_ENTITY_OF_KEPT_ALL,
// purrc --keep-transforms): what the game reads through its Entity<Leader> references is the same in both.

#include "game.h"
#include "purr_test.h"

static bool is(const purr_float3 v, const float x, const float y, const float z) { return v.x == x && v.y == y && v.z == z; }

PURR_TEST(entity_of_reads_the_same_with_every_transform_kept)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    const purr_entity wolf = w.Seen.wolf, sheep = w.Seen.sheep, cub = w.Seen.cub;
    PURR_REQUIRE(purr_entity_alive(&w.entities, wolf) && purr_entity_alive(&w.entities, sheep) && purr_entity_alive(&w.entities, cub));
    // The entities a reference to a Leader can reach are made with the Transform their prefab offers
    PURR_CHECK(purr_has_Transform(&w, wolf) && purr_has_Transform(&w, cub));
#ifdef PURR_ENTITY_OF_KEPT_ALL
    PURR_CHECK(purr_has_Transform(&w, sheep)); // Kept: it is there, and no reference to a Leader may read it
#else
    PURR_CHECK(!purr_has_Transform(&w, sheep)); // Nothing reaches it: made without
#endif
    PURR_REQUIRE(!purr_has_Leader(&w, cub));
    int before = 0, after = 0;
    for (int tick = 0; tick < 8; tick++) {
        const bool leader = purr_has_Leader(&w, cub); // As the tick starts, which is what its calls find
        purr_world_tick(&w);
        PURR_CHECK(is(w.Seen.wolfAt, 1.0f, 2.0f, 3.0f) && w.Seen.wolfHas);
        // The sheep has no Leader: no entity through the reference, whether or not it has a Transform
        PURR_CHECK(is(w.Seen.sheepAt, 0.0f, 0.0f, 0.0f) && !w.Seen.sheepHas);
        PURR_CHECK(!w.Seen.sheepFound && is(w.Seen.sheepTried, 0.0f, 0.0f, 0.0f));
        PURR_CHECK(w.Seen.sheepHp == 7);
        // The cub is no entity through it until it has its Leader, and its own entity after
        if (leader) PURR_CHECK(is(w.Seen.cubAt, 7.0f, 8.0f, 9.0f) && w.Seen.cubHas);
        else PURR_CHECK(is(w.Seen.cubAt, 0.0f, 0.0f, 0.0f) && !w.Seen.cubHas);
        before += !leader;
        after += leader;
    }
    PURR_CHECK(before > 0 && after > 0);
    purr_world_free(&w);
}
