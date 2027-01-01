#include "game.h"
#include "purr_test.h"

static void written(const purr_world *w)
{
    PURR_CHECK(w->Seen.first == 3 && w->Seen.second == 3 && w->Seen.own == 7 && w->Seen.same == 3);
    PURR_CHECK(w->Seen.tray == 3 && w->Seen.traySize == 3 && w->Seen.band == 3 && w->Seen.bandSize == 3);
    PURR_CHECK(w->Seen.crownMarks == 2 && w->Seen.plainMarks == 2 && w->Seen.orbMarks == 1 && w->Seen.chestMarks == 2);
    PURR_CHECK(w->Seen.crownGem == 3 && w->Seen.spare == 3 && w->Seen.none == -1);
    PURR_CHECK(w->Seen.shown == 3040 && w->Seen.orb == 40 && w->Seen.chest == 3003);
    PURR_CHECK(w->Seen.last == 7 && w->Seen.picked == 3007003 && w->Seen.plain == 7);
}

static void changed(const purr_world *w)
{
    PURR_CHECK(w->Seen.first == 103 && w->Seen.second == 103 && w->Seen.own == 8 && w->Seen.same == 103);
    PURR_CHECK(w->Seen.tray == 103 && w->Seen.traySize == 30 && w->Seen.band == 103 && w->Seen.bandSize == 30);
    PURR_CHECK(w->Seen.crownMarks == 3 && w->Seen.plainMarks == 3 && w->Seen.orbMarks == 1 && w->Seen.chestMarks == 3);
    PURR_CHECK(w->Seen.crownGem == 103 && w->Seen.spare == 103 && w->Seen.none == -1);
    PURR_CHECK(w->Seen.shown == 103041 && w->Seen.orb == 41 && w->Seen.chest == 103030);
    PURR_CHECK(w->Seen.last == 8 && w->Seen.picked == 103008103 && w->Seen.plain == 8);
}

PURR_TEST(objects_constants_inside)
{
    static purr_world world, before, joined;
    purr_world_init(&world, 1.0f);
    purr_world_init(&before, 1.0f);
    purr_world_tick(&world);
    written(&world);
    purr_world_copy(&before, &world);
    const uint64_t hash = purr_world_hash(&world);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    changed(&world);
    const uint64_t after = purr_world_hash(&world);

    // Back, and on again
    purr_world_copy(&world, &before);
    PURR_CHECK(purr_world_hash(&world) == hash);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    changed(&world);
    PURR_CHECK(purr_world_hash(&world) == after);

    // ...and as another machine gets it
    static uint8_t bytes[1 << 16];
    const uint32_t size = purr_world_pack(&before, bytes, sizeof bytes);
    PURR_REQUIRE(size > 0 && size <= sizeof bytes && purr_world_unpack(&joined, bytes, size));
    PURR_CHECK(purr_world_hash(&joined) == hash);
    for (int i = 0; i < 4; i++) purr_world_tick(&joined);
    changed(&joined);
    PURR_CHECK(purr_world_hash(&joined) == after);
    purr_world_free(&joined);
    purr_world_free(&before);
    purr_world_free(&world);
}
