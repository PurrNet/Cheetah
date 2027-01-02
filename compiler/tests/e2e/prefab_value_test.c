// A prefab as a value (prefab_value.purr): a command chooses a Prefab<Enemy> and a Prefab, and the Spawns through
// them make that prefab's entities with the components the Spawn gives, as a Spawn of the prefab's name does. A
// value that names none of the prefabs it can name, in a command's bytes or set in the world's, makes nothing.

#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;
static purr_devices devices;
static uint32_t sequence;

static void start(void)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(0), 0, false, false, "");
    sequence = 0;
}

static void finish(void)
{
    purr_local_free(&local);
    purr_world_free(&world);
}

// A Choose with these numbers as its two values, as the bytes a client sends: the command's number, then each
// value as an enum goes
static uint32_t choose_bytes(uint8_t bytes[PURR_COMMAND_BYTES], const int32_t what, const int32_t any)
{
    // The bytes the game's own code makes for it, for the number they start with
    local.UI.send = true;
    purr_views_begin(&views, &devices);
    purr_frame(&world, NULL, 1, &world, NULL, 1.0f, &local, &views);
    uint32_t made = 0;
    const uint8_t *data = purr_local_command(&local, 0, &made);
    PURR_CHECK(data && made >= 2 && made <= PURR_COMMAND_BYTES);
    if (!data || made < 2 || made > PURR_COMMAND_BYTES) return 0;
    memset(bytes, 0, PURR_COMMAND_BYTES);
    memcpy(bytes, data, made);
    uint8_t own[PURR_COMMAND_BYTES];
    memcpy(own, data, made);
    purr_local_command_sent(&local, 0);
    const uint32_t head = 2u + (uint32_t)sizeof(purr_entity); // The command's number and the entity it's for, which is none
    memset(bytes + head, 0, PURR_COMMAND_BYTES - head);
    purr_bits b = {bytes, PURR_COMMAND_BYTES, head * 8u, false};
    purr_bits_put_varint(&b, purr_zigzag(what));
    purr_bits_put_varint(&b, purr_zigzag(any));
    const uint32_t size = purr_bits_end(&b);
    // (Written with the game's own values, they are the game's own bytes: Wolf and Chest)
    if (what == purr_prefab_value_1_Wolf && any == purr_prefab_value_3_Chest) PURR_CHECK(size == made && memcmp(bytes, own, made) == 0);
    return size;
}

static void choose(const int32_t what, const int32_t any)
{
    uint8_t bytes[PURR_COMMAND_BYTES];
    const uint32_t size = choose_bytes(bytes, what, any);
    PURR_REQUIRE(purr_game_api.check_command(bytes, size, NULL));
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, ++sequence, bytes, size));
    purr_world_tick(&world); // The command runs, and Make after it: its Spawns are the tick's end's
    purr_world_tick(&world);
    purr_world_tick(&world); // ...and Make reads what was made
}

static int count_enemies(const int rank)
{
    int n = 0;
    for (uint32_t slot = 0; slot < 64; slot++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, slot);
        if (purr_entity_alive(&world.entities, e) && purr_has_Enemy(&world, e) && purr_get_Enemy(&world, e).rank == rank) n++;
    }
    return n;
}

PURR_TEST(prefab_value_in_prefab_text_and_a_fields_default)
{
    start();
    purr_world_tick(&world);
    int lairs = 0, burrows = 0, plain = 0;
    for (uint32_t slot = 0; slot < 64; slot++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, slot);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_Den(&world, e)) continue;
        const Den den = purr_get_Den(&world, e);
        lairs += den.what == purr_prefab_value_2_Bear && den.any == purr_prefab_value_3_Chest;
        burrows += den.what == purr_prefab_value_0_no_prefab && den.any == purr_prefab_value_0_no_prefab;
        plain += den.what == purr_prefab_value_1_Wolf && den.any == purr_prefab_value_0_no_prefab;
    }
    PURR_CHECK(lairs == 1 && burrows == 1 && plain == 1);
    // No prefab is a value's zero
    PURR_CHECK(purr_prefab_value_0_no_prefab == 0 && world.Order.what == 0 && world.Order.any == 0);
    finish();
}

PURR_TEST(prefab_value_a_command_chose_is_what_spawn_makes)
{
    start();
    purr_world_tick(&world);
    choose(purr_prefab_value_2_Bear, purr_prefab_value_3_Chest);
    PURR_CHECK(world.Order.orders == 1 && world.Order.what == purr_prefab_value_2_Bear && world.Order.any == purr_prefab_value_3_Chest);
    // The Bear, with the Health the Spawn gave in place of its own and the Made it gave besides, and its Cub
    const purr_entity bear = world.Order.last;
    PURR_REQUIRE(purr_entity_alive(&world.entities, bear));
    PURR_CHECK(purr_get_Enemy(&world, bear).rank == 5 && purr_get_Health(&world, bear).value == 5 && purr_get_Made(&world, bear).by == 2);
    PURR_CHECK(count_enemies(5) == 1 && count_enemies(0) == 1 && count_enemies(1) == 0);
    PURR_CHECK(world.Order.lastHealth == 5);
    // The Chest, as it's written
    PURR_REQUIRE(purr_entity_alive(&world.entities, world.Order.lastAny));
    PURR_CHECK(purr_get_Loot(&world, world.Order.lastAny).coins == 7 && !purr_has_Enemy(&world, world.Order.lastAny));
    PURR_CHECK(world.Order.bears == 1 && world.Order.wolves == 0 && world.Order.others == 0);
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&world.heap, world.Order.said)), "Bear and Chest") == 0);
    PURR_CHECK(world.Order.other == purr_prefab_value_1_Wolf && world.Order.number == 1); // cond ? Bear : cond ? Wolf : default
    PURR_CHECK(world.Order.picked == 227);
    // Another choice, and none
    choose(purr_prefab_value_1_Wolf, purr_prefab_value_0_no_prefab);
    PURR_CHECK(purr_get_Enemy(&world, world.Order.last).rank == 1 && purr_get_Health(&world, world.Order.last).value == 5);
    PURR_CHECK(!purr_entity_alive(&world.entities, world.Order.lastAny) && world.Order.lastAny.birth == 0 && world.Order.lastAny.lineage == 0);
    PURR_CHECK(world.Order.wolves == 1 && count_enemies(1) == 1);
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&world.heap, world.Order.said)), "Wolf and no prefab") == 0);
    PURR_CHECK(world.Order.other == purr_prefab_value_2_Bear && world.Order.number == 2);
    PURR_REQUIRE(purr_list_count(world.Order.history) == 2);
    const int32_t *first = purr_list_read(&world.heap, world.Order.history, 0, sizeof(int32_t));
    const int32_t *second = purr_list_read(&world.heap, world.Order.history, 1, sizeof(int32_t));
    PURR_CHECK(first && second && *first == purr_prefab_value_2_Bear && *second == purr_prefab_value_1_Wolf);
    finish();
}

// A Spawn through a value makes what the Spawn of that prefab's name makes: the same archetype, the same values
PURR_TEST(prefab_value_spawn_is_the_spawn_of_its_name)
{
    start();
    purr_world_tick(&world);
    world.Order.named = true;
    choose(purr_prefab_value_1_Wolf, purr_prefab_value_0_no_prefab);
    const purr_entity through = world.Order.last, named = world.Order.byName;
    PURR_REQUIRE(purr_entity_alive(&world.entities, through) && purr_entity_alive(&world.entities, named));
    PURR_CHECK(purr_entity_location(&world.entities, through).archetype == purr_entity_location(&world.entities, named).archetype);
    PURR_CHECK(purr_get_Enemy(&world, through).rank == purr_get_Enemy(&world, named).rank);
    PURR_CHECK(purr_get_Health(&world, through).value == 5 && purr_get_Health(&world, named).value == 5);
    PURR_CHECK(purr_get_Made(&world, through).by == 2 && purr_get_Made(&world, named).by == 1);
    finish();
}

// A command's value past its set is no prefab before the command's code has it: a prefab whose root has no Enemy
// where a Prefab<Enemy> is asked, and a number no prefab has
PURR_TEST(prefab_value_past_its_set_in_a_command_is_none)
{
    start();
    purr_world_tick(&world);
    static const int32_t wrong[] = {purr_prefab_value_3_Chest, purr_prefab_value_4_Lair, 6, 99, -1, INT32_MAX, INT32_MIN};
    for (size_t i = 0; i < sizeof wrong / sizeof wrong[0]; i++) {
        choose(wrong[i], wrong[i] == purr_prefab_value_3_Chest || wrong[i] == purr_prefab_value_4_Lair ? 0 : wrong[i]);
        PURR_CHECK(world.Order.orders == (int32_t)i + 1);
        PURR_CHECK(world.Order.what == purr_prefab_value_0_no_prefab && world.Order.any == purr_prefab_value_0_no_prefab);
        PURR_CHECK(world.Order.last.birth == 0 && world.Order.last.lineage == 0 && world.Order.lastHealth == 0);
        PURR_CHECK(count_enemies(1) == 0 && count_enemies(5) == 0 && count_enemies(0) == 0);
        PURR_CHECK(world.Order.others == (int32_t)i + 1);
    }
    finish();
}

// ...and so is one in the world's own bytes, which no code of the game's wrote: Spawn makes nothing of it
PURR_TEST(prefab_value_past_its_set_in_the_world_spawns_nothing)
{
    start();
    purr_world_tick(&world);
    static const int32_t wrong[] = {purr_prefab_value_3_Chest, 6, 99, -1, INT32_MAX, INT32_MIN};
    for (size_t i = 0; i < sizeof wrong / sizeof wrong[0]; i++) {
        world.Order.what = wrong[i];
        world.Order.any = wrong[i] == purr_prefab_value_3_Chest ? 99 : wrong[i];
        world.Order.orders++;
        purr_world_tick(&world);
        purr_world_tick(&world);
        PURR_CHECK(world.Order.done == world.Order.orders);
        PURR_CHECK(world.Order.last.birth == 0 && world.Order.last.lineage == 0 && world.Order.lastHealth == 0);
        PURR_CHECK(world.Order.lastAny.birth == 0 && world.Order.lastAny.lineage == 0);
        PURR_CHECK(count_enemies(1) == 0 && count_enemies(5) == 0 && count_enemies(0) == 0);
    }
    // A prefab it can name still spawns after them
    world.Order.what = purr_prefab_value_2_Bear;
    world.Order.any = purr_prefab_value_3_Chest;
    world.Order.orders++;
    purr_world_tick(&world);
    purr_world_tick(&world);
    PURR_CHECK(count_enemies(5) == 1 && count_enemies(0) == 1 && purr_get_Loot(&world, world.Order.lastAny).coins == 7);
    finish();
}

// The value is the match's state: two worlds that differ by it alone have different hashes and packed bytes, and a
// world copied before the Spawn makes the same entities, by the same handles
PURR_TEST(prefab_value_is_hashed_packed_and_rolled_back)
{
    start();
    purr_world_tick(&world);
    static purr_world other, kept;
    purr_world_copy(&other, &world);
    PURR_CHECK(purr_world_hash(&other) == purr_world_hash(&world));
    world.Order.what = purr_prefab_value_1_Wolf;
    other.Order.what = purr_prefab_value_2_Bear;
    PURR_CHECK(purr_world_hash(&other) != purr_world_hash(&world));
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    PURR_REQUIRE(size != 0 && size == purr_world_pack(&other, NULL, 0));
    uint8_t *a = malloc(size), *b = malloc(size);
    PURR_REQUIRE(a && b);
    purr_world_pack(&world, a, size);
    purr_world_pack(&other, b, size);
    PURR_CHECK(memcmp(a, b, size) != 0);
    free(a);
    free(b);
    world.Order.orders++;
    purr_world_copy(&kept, &world);
    purr_world_tick(&world);
    purr_world_tick(&world);
    purr_world_tick(&kept);
    purr_world_tick(&kept);
    PURR_CHECK(purr_world_hash(&kept) == purr_world_hash(&world));
    PURR_CHECK(purr_entity_equal(kept.Order.last, world.Order.last) && purr_entity_alive(&kept.entities, kept.Order.last));
    purr_world_free(&kept);
    purr_world_free(&other);
    finish();
}
