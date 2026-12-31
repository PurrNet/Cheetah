#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(spawn_sometimes_only_on_the_side_that_runs)
{
    purr_world_init(&world, 1.0f);
    const Told t = world.Told;
    PURR_CHECK(t.sides == 14);
    PURR_CHECK(t.nested == 2);
    PURR_CHECK(t.ands == 15);
    PURR_CHECK(t.ors == 526);
    PURR_CHECK(t.fallbacks == 13);
    PURR_CHECK(t.loops == 321);
    PURR_CHECK(t.steps == 7878);
    PURR_CHECK(t.inFunction == 12);
    // One entity for each digit but the 5s and 6s, which say what a question answered, and the one before them all
    int made = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) made += purr_has_Made(&world, purr_entity_in_slot(&world.entities, i));
    PURR_CHECK(made == 1 + 2 + 1 + 1 + 1 + 2 + 3 + 4 + 2);
}

// What a row's ?: and && make is what its ifs do
PURR_TEST(spawn_sometimes_in_every_row)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    int64_t forks = 0, twins = 0, fork_sum = 0, twin_sum = 0, fork_thirds = 0, twin_thirds = 0;
    int right = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Fork(&world, e)) {
            const Fork f = purr_get_Fork(&world, e);
            forks++, fork_sum += (int64_t)f.of * f.of, fork_thirds += purr_has_Third(&world, e);
            if (f.of < 100000) {
                const Row r = purr_get_Row(&world, f.by);
                right += r.before == r.id && r.after == 2 * r.id + (r.id % 2 == 0) && (f.of == r.id || f.of == -r.id);
            } else {
                const int of = purr_get_Fork(&world, f.by).of;
                right += of == f.of - 100000 || of == 100000 - f.of;
            }
        }
        if (purr_has_Twin(&world, e)) {
            const int of = purr_get_Twin(&world, e).of;
            twins++, twin_sum += (int64_t)of * of, twin_thirds += purr_has_Third(&world, e);
        }
    }
    PURR_CHECK(forks == 4500 && right == 4500);
    PURR_CHECK(forks == twins && fork_sum == twin_sum && fork_thirds == twin_thirds && fork_thirds == 1000);
}
