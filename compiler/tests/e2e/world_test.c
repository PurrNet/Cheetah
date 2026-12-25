#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool reads(const purr_text t, const char *expected)
{
    const purr_str s = purr_text_read(&world.heap, t);
    return s.bytes == (int32_t)strlen(expected) && memcmp(s.ptr, expected, strlen(expected)) == 0;
}

// Main is slot 0; Setup spawns a, b, three attackers, the healer and two watchers.
static purr_entity A;
static purr_entity B;
static purr_entity ATTACKER_A;
static purr_entity ATTACKER_B;
static purr_entity IDLE;
static purr_entity WATCHES_A;
static purr_entity WATCHES_B;

// Each tick: Attack sends hits (applied at the end), Heal gives b 2 at once,
// then Spread runs for a then b, each reading the other's Health as it is
// right then and adding 1 to its own; the hits land last.
PURR_TEST(world_reads_and_changes_other_entities)
{
    purr_world_init(&world, 1.0f);
    A = purr_entity_in_slot(&world.entities, 1);
    B = purr_entity_in_slot(&world.entities, 2);
    ATTACKER_A = purr_entity_in_slot(&world.entities, 3);
    ATTACKER_B = purr_entity_in_slot(&world.entities, 4);
    IDLE = purr_entity_in_slot(&world.entities, 5);
    WATCHES_A = purr_entity_in_slot(&world.entities, 7);
    WATCHES_B = purr_entity_in_slot(&world.entities, 8);
    purr_world_tick(&world);
    // a: 7, +1, -3 = 5. b: 20, +2 (healed), +1, -1 = 22.
    PURR_CHECK(purr_get_Health(&world, A).value == 5);
    PURR_CHECK(purr_get_Health(&world, B).value == 22);
    // Heal's Set put its text in the world, b's own; a's is as it was spawned
    PURR_CHECK(reads(purr_get_Health(&world, B).name, "healed to 22") && reads(purr_get_Health(&world, A).name, "a"));
    // Spread saw b at 22 from a, then a at 8 from b: the row a changed in this run, in place
    PURR_CHECK(world.Stats.seen == 30);
    PURR_CHECK(purr_get_Attacker(&world, ATTACKER_A).hits == 1 && purr_get_Attacker(&world, IDLE).misses == 1);
    PURR_CHECK(world.Stats.kills == 0);
    // Watch saw a at 8 and b at 23, before the hits: '<' and '>' around a type in <> still compare
    PURR_CHECK(!purr_get_Watcher(&world, WATCHES_A).ahead && purr_get_Watcher(&world, WATCHES_A).behind);
    PURR_CHECK(purr_get_Watcher(&world, WATCHES_B).ahead && !purr_get_Watcher(&world, WATCHES_B).behind);

    purr_world_tick(&world); // a 3, b 24, seen 60
    // Count's task, started by a's first hit with a at 5, went on a tick later and found it lower
    PURR_CHECK(world.Stats.slow == 1);
    purr_world_tick(&world); // a at 3 counts as a kill before the hit; it ends at 1
    PURR_CHECK(world.Stats.kills == 1);
    PURR_CHECK(purr_get_Health(&world, A).value == 1 && purr_get_Health(&world, B).value == 26);
    PURR_CHECK(world.Stats.seen == 90);
    PURR_CHECK(world.Stats.slow == 2);

    purr_world_tick(&world); // Another kill, and a is gone
    PURR_CHECK(world.Stats.kills == 2);
    PURR_CHECK(!purr_has_Health(&world, A) && !purr_has_Rival(&world, A));
    PURR_CHECK(purr_get_Attacker(&world, ATTACKER_A).hits == 4);

    purr_world_tick(&world); // a's attacker misses; the gone a's Health reads as zeros
    PURR_CHECK(purr_get_Attacker(&world, ATTACKER_A).misses == 1 && purr_get_Attacker(&world, ATTACKER_B).hits == 5);
    PURR_CHECK(purr_get_Health(&world, B).value == 30);
    PURR_CHECK(reads(purr_get_Health(&world, B).name, "healed to 30"));
    PURR_CHECK(world.Stats.seen == 120);
    PURR_CHECK(purr_get_Watcher(&world, WATCHES_B).ahead && !purr_get_Watcher(&world, WATCHES_A).ahead);
    // The tasks a's last hits started ended with it: a task goes when its entity does
    PURR_CHECK(world.Stats.slow == 2);
    purr_world_free(&world);
}
