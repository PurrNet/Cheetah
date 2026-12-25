#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;

PURR_TEST(increments_give_the_value_after_or_before)
{
    purr_world_init(&world, 1.0f);
    const Out *out = &world.Out;
    PURR_CHECK(out->prefix == 6);
    PURR_CHECK(out->prefixLeft == 6);
    PURR_CHECK(out->postfix == 6);
    PURR_CHECK(out->postfixLeft == 7);
    PURR_CHECK(out->down == 6);
    PURR_CHECK(out->downAfter == 6);
    PURR_CHECK(out->downLeft == 5);
}

PURR_TEST(increments_keep_their_turn)
{
    purr_world_init(&world, 1.0f);
    const Out *out = &world.Out;
    PURR_CHECK(out->before == 3);
    PURR_CHECK(out->after == 4);
    PURR_CHECK(out->twice == 3);
    PURR_CHECK(out->packed == 124);
    PURR_CHECK(out->compound == 134);
    PURR_CHECK(out->returned == 89);
}

PURR_TEST(increments_run_only_where_their_part_does)
{
    purr_world_init(&world, 1.0f);
    const Out *out = &world.Out;
    PURR_CHECK(out->chosen == 7);
    PURR_CHECK(out->chosenCount == 2);
    PURR_CHECK(!out->stops);
    PURR_CHECK(out->stopsCount == 0);
    PURR_CHECK(out->runs);
    PURR_CHECK(out->runsCount == 1);
    PURR_CHECK(out->oneSide == 0);
    PURR_CHECK(out->oneSideLeft == 1);
    PURR_CHECK(out->otherSideLeft == 0);
    PURR_CHECK(out->rounds == 5);
    PURR_CHECK(out->roundsLeft == 6);
    PURR_CHECK(out->sum == 10);
}

PURR_TEST(increments_of_fields_and_elements)
{
    purr_world_init(&world, 1.0f);
    const Out *out = &world.Out;
    PURR_CHECK(out->field == 3);
    PURR_CHECK(out->slot.at == 2);
    PURR_CHECK(out->level == 1.0f);
    PURR_CHECK(out->slot.level == 1.0f);
    PURR_CHECK(out->element == 20);
    PURR_CHECK(out->elementIndex == 31);
    PURR_CHECK(out->indexLeft == 2);
    PURR_CHECK(out->score == 5);
    PURR_CHECK(out->cell == 13);
    PURR_CHECK(out->cells.at[2] == 7);
    PURR_CHECK(out->wideWas == 4000000000ll);
    PURR_CHECK(out->wide == 4000000001ll);
    PURR_CHECK(out->smallWas == 255);
    PURR_CHECK(out->small == 0);
    PURR_CHECK(out->real == 2.75f);
}

PURR_TEST(increments_in_systems_and_views)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    purr_world_tick(&world);
    PURR_CHECK(world.Out.ticks == 2);
    PURR_CHECK(world.Out.ticked == 2);
    // A parallel loop's steps, and a foreach's that run at once
    PURR_CHECK(world.Field.localsRight == 64);
    PURR_CHECK(world.Field.afterRight == 64);
    PURR_CHECK(world.Field.beforeRight == 64);
    PURR_CHECK(world.Field.eachRight == 64);
    PURR_CHECK(world.Field.valuesRight == 100);

    purr_local_init(&local);
    for (int frame = 0; frame < 3; frame++) {
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    }
    PURR_CHECK(local.Seen.frames == 3);
    PURR_CHECK(local.Seen.odd == 2);
    PURR_CHECK(local.Seen.even == 1);
}
