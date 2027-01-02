#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_copied)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Saw.assigned == 1 && world.Saw.inner == 1);
    PURR_CHECK(world.Saw.shared == 7 && world.Saw.apart == 7);
    PURR_CHECK(world.Saw.handed == 111 && world.Saw.one == 1 && world.Saw.given == 121);
    PURR_CHECK(world.Saw.read == 1 && world.Saw.back == 1); // From the other language, and back
    PURR_CHECK(world.Saw.whole == 13 && world.Saw.single == 1 && world.Saw.sent == 2); // A component, a singleton, an event
    PURR_CHECK(world.Saw.param == 11 && world.Saw.listed == 11 && world.Saw.rows == 3060);
    PURR_CHECK(world.Saw.out_was == 1 && world.Saw.is_was == 12 && world.Saw.chosen == 13);
    PURR_CHECK(world.Saw.added == 61 && world.Saw.missing == 2 && world.Saw.got == 3 && world.Saw.lines == 221);
    PURR_CHECK(world.Saw.late == 9 && world.Saw.late_list == 93);
    PURR_CHECK(world.Saw.rounds == 2 && world.Saw.spelled == 15);
    PURR_CHECK(world.Saw.typed == 19 && world.Saw.pairs == 31 && world.Saw.spawned == 12 && world.Saw.sorted == 3);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    PURR_CHECK(world.Saw.waited == 8180 && world.Saw.kept == 8280);
    purr_world_free(&world);
}
