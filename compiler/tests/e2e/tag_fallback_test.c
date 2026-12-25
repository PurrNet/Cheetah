#include "game.h"
#include "purr_test.h"

static purr_world world;

// Main is slot 0; Setup spawns the picked marker, then the other.
static purr_entity PICKED;
static purr_entity OTHER;

static uint32_t archetype_of(const purr_entity e)
{
    return purr_entity_location(&world.entities, e).archetype;
}

static void begin(void)
{
    purr_world_init(&world, 1.0f);
    PICKED = purr_entity_in_slot(&world.entities, 1);
    OTHER = purr_entity_in_slot(&world.entities, 2);
}

PURR_TEST(tag_fallback_keeps_every_tag_within_the_limit)
{
    begin();
    purr_world_tick(&world); // Tick 0
    PURR_CHECK(purr_get_Marker(&world, PICKED).id == 1 && purr_get_Marker(&world, OTHER).id == 2);
    PURR_CHECK(purr_get_Prefix(&world, OTHER).value == 77);
    purr_world_tick(&world); // Tick 1: every tag
    PURR_CHECK(purr_has_T0(&world, PICKED) && purr_has_T5(&world, PICKED) && purr_has_T11(&world, PICKED));
    PURR_CHECK(!purr_has_T0(&world, OTHER) && !purr_has_T11(&world, OTHER));
    const uint32_t before = archetype_of(OTHER);
    purr_world_tick(&world); // Tick 2: the other marker is near, which moves it
    PURR_CHECK(purr_has_Near(&world, OTHER) && archetype_of(OTHER) != before);
    purr_world_tick(&world); // Tick 3: the even tags go
    PURR_CHECK(!purr_has_T0(&world, PICKED) && purr_has_T1(&world, PICKED) && !purr_has_T10(&world, PICKED));
    PURR_CHECK(purr_has_T11(&world, PICKED) && purr_get_Marker(&world, PICKED).id == 1);
    PURR_CHECK(purr_world_entity_count(&world) == 3);
    purr_world_free(&world);
}

// What takes only some rows, by a bit in them, finds the bit and the columns of each layout
PURR_TEST(tag_fallback_asks_each_layout_for_its_own_bits)
{
    begin();
    for (int i = 0; i < 5; i++) purr_world_tick(&world); // To tick 4, which mutes the other
    PURR_CHECK(purr_has_Muted(&world, OTHER) && !purr_has_Muted(&world, PICKED));
    PURR_CHECK(purr_get_Marker(&world, PICKED).id == 1 && purr_get_Marker(&world, OTHER).id == 2);
    purr_world_tick(&world); // Tick 5: the picked one's pulse and poke, and the poke of what has T1
    PURR_CHECK(purr_get_Marker(&world, PICKED).id == 1 + 100 + 10 + 1000);
    PURR_CHECK(purr_get_Marker(&world, OTHER).id == 2 && purr_get_Prefix(&world, OTHER).value == 77);
    purr_world_tick(&world); // Tick 6, whose end unmutes the other, after its poke or before
    PURR_CHECK(!purr_has_Muted(&world, OTHER));
    const int had = purr_get_Marker(&world, OTHER).id;
    PURR_CHECK(had == 2 || had == 12);
    purr_world_tick(&world); // Tick 7
    PURR_CHECK(purr_get_Marker(&world, PICKED).id == 1 + 3 * (100 + 10 + 1000));
    PURR_CHECK(purr_get_Marker(&world, OTHER).id == had + 10 && purr_get_Prefix(&world, OTHER).value == 77);
    purr_world_free(&world);
}
