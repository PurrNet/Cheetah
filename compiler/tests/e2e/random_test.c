#include <inttypes.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

// Random numbers whose state is the world's (purr/random.h): what the engine
// seeds and from what, what a game seeds itself, what a snapshot keeps, and
// the bits, which every platform has to agree on.

static purr_world world;
static purr_world other;
static purr_world snapshot;
static purr_local local;
static purr_views views;

#define DT (1.0f / 60.0f)

// The entities with a Roller, in the order they were spawned.
static int rollers(const purr_world *w, purr_entity *out, const int room)
{
    int count = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Roller(w, e) && count < room) out[count++] = e;
    }
    return count;
}

static uint64_t hash_after(purr_world *w, const int ticks)
{
    for (int i = 0; i < ticks; i++) purr_world_tick(w);
    return purr_world_hash(w);
}

// Started plainly, a match's seed is 0: the same match every time.
PURR_TEST(random_a_plain_start_repeats)
{
    purr_world_init(&world, DT);
    PURR_CHECK(world.Time.seed == 0 && world.Deck.seed == 0);
    const uint64_t first = hash_after(&world, 60);
    purr_world_init(&world, DT);
    PURR_CHECK(hash_after(&world, 60) == first);
    purr_world_start(&other, DT, NULL);
    PURR_CHECK(hash_after(&other, 60) == first);
    purr_world_start_seeded(&other, DT, NULL, 0u);
    PURR_CHECK(hash_after(&other, 60) == first);
}

// The seed is the match's: code reads it, and everything the engine seeds
// comes from it, so another seed is another match and the same one the same.
PURR_TEST(random_the_seed_makes_the_match)
{
    purr_world_init(&world, DT);
    const uint64_t plain = hash_after(&world, 60);
    purr_world_start_seeded(&world, DT, NULL, 12345u);
    PURR_CHECK(world.Time.seed == 12345 && world.Deck.seed == 12345);
    const uint64_t seeded = hash_after(&world, 60);
    PURR_CHECK(seeded != plain);
    purr_world_start_seeded(&other, DT, NULL, 12345u);
    PURR_CHECK(hash_after(&other, 60) == seeded);
    purr_world_start_seeded(&other, DT, NULL, 12346u);
    PURR_CHECK(hash_after(&other, 60) != seeded);
    // 31 bits, so % of it never goes negative
    purr_world_start_seeded(&other, DT, NULL, 0x80000001u);
    PURR_CHECK(other.Time.seed == 1);
    purr_world_start_seeded(&other, DT, NULL, 0xFFFFFFFFu);
    PURR_CHECK(other.Time.seed == 2147483647);
    // A seed that's kept: a tick doesn't change it
    PURR_CHECK(world.Time.seed == 12345);
}

// Every generator the game left unseeded has a state of its own from the
// start: each entity's, twins included, each field's, and the singleton's.
// The ones it seeded are as it seeded them.
PURR_TEST(random_the_engine_seeds_what_the_game_did_not)
{
    purr_world_start_seeded(&world, DT, NULL, 777u);
    purr_entity all[16];
    const int count = rollers(&world, all, 16);
    PURR_REQUIRE(count == 10);
    int64_t states[21];
    int n = 0;
    for (int i = 0; i < count; i++) {
        const Roller r = purr_get_Roller(&world, all[i]);
        states[n++] = r.random.state;
        states[n++] = r.loot.dice.state;
    }
    states[n++] = world.Deck.random.state;
    for (int a = 0; a < n; a++) {
        PURR_CHECK(states[a] != 0);
        for (int b = a + 1; b < n; b++) PURR_CHECK(states[a] != states[b]);
    }
    // The twins, alike in every field the game wrote
    const Roller twin = purr_get_Roller(&world, all[8]);
    const Roller sibling = purr_get_Roller(&world, all[9]);
    PURR_CHECK(twin.id == 100 && sibling.id == 100 && twin.random.state != sibling.random.state);
    // What the game seeded
    PURR_CHECK(world.Deck.fixed.state == purr_random_seeded(7).state);
    int fixed = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Fixed(&world, e)) continue;
        PURR_CHECK(purr_get_Fixed(&world, e).random.state == purr_random_seeded(42).state);
        fixed++;
    }
    PURR_CHECK(fixed == 2);
    // The same seed again: the same states. Another: others, but for the game's own
    purr_world_start_seeded(&other, DT, NULL, 777u);
    PURR_CHECK(purr_world_hash(&other) == purr_world_hash(&world));
    purr_world_start_seeded(&other, DT, NULL, 778u);
    purr_entity theirs[16];
    PURR_REQUIRE(rollers(&other, theirs, 16) == 10);
    for (int i = 0; i < count; i++) {
        PURR_CHECK(purr_get_Roller(&other, theirs[i]).random.state != purr_get_Roller(&world, all[i]).random.state);
    }
    PURR_CHECK(other.Deck.random.state != world.Deck.random.state);
    PURR_CHECK(other.Deck.fixed.state == world.Deck.fixed.state);
}

// What a tick rolls is what purr/random.h gives from the state the entity
// had, in the order the code is written: a call's arguments left to right,
// and a function's rolls where it's called.
PURR_TEST(random_rolls_follow_the_code)
{
    purr_world_start_seeded(&world, DT, NULL, 31u);
    purr_entity all[16];
    const int count = rollers(&world, all, 16);
    for (int tick = 0; tick < 5; tick++) {
        Roller before[16];
        for (int i = 0; i < count; i++) before[i] = purr_get_Roller(&world, all[i]);
        purr_random deck = world.Deck.random;
        purr_world_tick(&world);
        for (int i = 0; i < count; i++) {
            const Roller after = purr_get_Roller(&world, all[i]);
            purr_random r = before[i].random;
            purr_random dice = before[i].loot.dice;
            PURR_CHECK(after.last == purr_random_next_int_between(&r, 1, 7));
            const float x = purr_random_next_float(&r);
            const float y = purr_random_next_float(&r);
            PURR_CHECK(after.point.x == x && after.point.y == y);
            int32_t pair = 0;
            for (int digit = 0; digit < 4; digit++) pair = pair * 10 + purr_random_next_int_below(&r, 10);
            PURR_CHECK(after.pair == pair);
            PURR_CHECK(after.loot.tier == purr_random_next_int_below(&dice, 100));
            PURR_CHECK(after.random.state == r.state && after.loot.dice.state == dice.state);
            PURR_CHECK(after.last >= 1 && after.last <= 6 && after.rolls == tick + 1);
        }
        PURR_CHECK(world.Deck.top == purr_random_next_int_below(&deck, 52) && world.Deck.random.state == deck.state);
    }
    // The two the game gave one seed roll alike, as purr_random_seeded(42) does
    purr_random same = purr_random_seeded(42);
    int32_t last = 0;
    for (int tick = 0; tick < 5; tick++) last = purr_random_next_int_below(&same, 1000);
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Fixed(&world, e)) PURR_CHECK(purr_get_Fixed(&world, e).last == last);
    }
}

// Entities spawned as the match goes get generators of their own too, and so
// does a component each time it's added.
PURR_TEST(random_spawns_and_adds_are_seeded_as_they_apply)
{
    purr_world_start_seeded(&world, DT, NULL, 5u);
    for (int i = 0; i < 50; i++) purr_world_tick(&world);
    purr_entity all[16];
    const int count = rollers(&world, all, 16);
    PURR_REQUIRE(count == 13);
    for (int a = 0; a < count; a++) {
        const Roller r = purr_get_Roller(&world, all[a]);
        PURR_CHECK(r.random.state != 0 && r.loot.dice.state != 0);
        for (int b = a + 1; b < count; b++) PURR_CHECK(r.random.state != purr_get_Roller(&world, all[b]).random.state);
    }
    // The buff came twice, at ticks 5 and 15: seeded each time, and not alike
    PURR_CHECK(world.Deck.firstBuff != 0 && world.Deck.secondBuff != 0 && world.Deck.firstBuff != world.Deck.secondBuff);
}

// A snapshot has the generators, so ticks run again from it roll the same:
// what rolling back to it rests on. The spawn at tick 40 is seeded the same
// the second time too.
PURR_TEST(random_a_snapshot_rolls_the_same_again)
{
    purr_world_start_seeded(&world, DT, NULL, 99u);
    for (int i = 0; i < 30; i++) purr_world_tick(&world);
    purr_world_copy(&snapshot, &world);
    const uint64_t at_30 = purr_world_hash(&world);
    const uint64_t at_70 = hash_after(&world, 40);
    PURR_CHECK(at_70 != at_30);
    PURR_CHECK(purr_world_hash(&snapshot) == at_30); // The snapshot stayed where it was
    purr_world_copy(&world, &snapshot);
    PURR_CHECK(hash_after(&world, 40) == at_70);
    // Packed and unpacked, as a world that's sent is: the generators come along
    static uint8_t bytes[1 << 20];
    const uint32_t size = purr_world_pack(&world, bytes, sizeof bytes);
    PURR_REQUIRE(size > 0 && size <= sizeof bytes);
    PURR_REQUIRE(purr_world_unpack(&other, bytes, size));
    PURR_CHECK(other.Time.seed == 99 && purr_world_hash(&other) == at_70);
    PURR_CHECK(hash_after(&other, 10) == hash_after(&world, 10));
}

// The bits, on every platform: native, WebAssembly and Android have to give
// this hash. If the generator or the seeding changes on purpose, update it
// from one platform and check the others agree.
PURR_TEST(random_crossplatform_match)
{
    purr_world_start_seeded(&world, DT, NULL, 20261005u);
    const uint64_t h = hash_after(&world, 200);
    const uint64_t expected = 0x6378EA786DDD9489ull;
    if (h != expected) printf("    random match: hash is 0x%016" PRIX64 ", expected 0x%016" PRIX64 "\n", h, expected);
    PURR_CHECK(h == expected);
}

// Local state: a view's generators, which the match never sees. A local
// singleton's and each local entity's start as their own.
PURR_TEST(random_local_state_rolls_too)
{
    purr_world_init(&world, DT);
    purr_local_init(&local);
    PURR_CHECK(local.Fx.random.state != 0 && local.Fx.fixed.state == purr_random_seeded(5).state);
    purr_random fx = local.Fx.random;
    purr_random fixed = purr_random_seeded(5);
    const uint64_t match = purr_world_hash(&world);
    for (int frame = 0; frame < 10; frame++) {
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        PURR_CHECK(local.Fx.last == purr_random_next_float_between(&fx, -1.0f, 1.0f));
        PURR_CHECK(local.Fx.coin == (purr_random_next_bool(&fixed) ? 1 : 0));
    }
    PURR_CHECK(purr_world_hash(&world) == match); // Rolling in views changes nothing of the match
    int sparks = 0;
    int32_t firsts[8];
    for (uint32_t i = 0; i < local.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&local.entities, i);
        if (!purr_has_purr_local_component_Spark(&local, e)) continue;
        const Spark s = purr_get_purr_local_component_Spark(&local, e);
        PURR_CHECK(s.random.state != 0 && s.first != 0);
        for (int k = 0; k < sparks; k++) PURR_CHECK(firsts[k] != s.first);
        if (sparks < 8) firsts[sparks++] = s.first;
    }
    PURR_CHECK(sparks == 6);
    // The rollers' local fields: each one's generator its own, on this machine alone
    purr_entity all[16];
    const int count = rollers(&world, all, 16);
    PURR_REQUIRE(count == 10);
    for (int a = 0; a < count; a++) {
        PURR_REQUIRE(purr_has_Roller_local(&local, all[a]));
        const Roller_local mine = purr_get_Roller_local(&local, all[a]);
        PURR_CHECK(mine.glint.state != 0 && mine.shine != 0);
        for (int b = a + 1; b < count; b++) PURR_CHECK(mine.shine != purr_get_Roller_local(&local, all[b]).shine);
    }
    purr_local_free(&local);
}

// The game has a seed: what sessions pick one by.
PURR_TEST(random_the_game_says_it_has_a_seed)
{
    PURR_CHECK(purr_game_api.seeded);
    PURR_CHECK(sizeof(Time) == 20 && sizeof(purr_random) == 8 && sizeof(Loot) == 16);
}
