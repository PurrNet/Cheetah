#include <stdlib.h>
#include "game.h"
#include "purr_test.h"

#ifdef PURR_ENTITY_OF_THREADS
#include "purr/platform.h"
#endif

static bool same(const purr_entity a, const purr_entity b) { return purr_entity_equal(a, b); }
static bool none(const purr_entity e) { return purr_entity_equal(e, (purr_entity){0}); }

// One tick with the thing Actions is to do in it. What it records is done as the tick ends.
static void act(purr_world *w, const Act what)
{
    w->Probe.act = what;
    purr_world_tick(w);
}

static int health(const purr_world *w) { return purr_get_Health(w, w->Probe.foe).value; }

// What Count adds up through the Squad's fields when the leader's Health is `value` and its rank `rank`: the
// leader by the field, the list, the array, the map, the T?, the struct's field, and the Post's Health by the
// plain Entity. The Post in the list, said to be an Enemy, and the array's empty slot add nothing.
static int squad_of(const int rank, const int value) { return 6 * (rank * 100 + value) + 7; }

// While the entity has its Enemy, every call through the Entity<Enemy> is the call through an Entity
PURR_TEST(entity_of_reads_and_writes_an_entity_that_has_its_component)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    const purr_entity foe = w.Probe.foe;
    PURR_REQUIRE(purr_entity_alive(&w.entities, foe) && purr_has_Enemy(&w, foe));
    PURR_CHECK(same(w.Probe.marked, foe) && same(w.Probe.slot.who, foe)); // The handle, whatever its type says
    purr_world_tick(&w);
    PURR_CHECK(w.Probe.got == 10 && w.Probe.has && w.Probe.tried && w.Probe.triedValue == 10);
    PURR_CHECK(w.Probe.previous == 10 && w.Probe.hadPrevious && w.Probe.own == 3 && w.Probe.plain == 10 && w.Probe.same);
    PURR_CHECK(none(w.Probe.parent) && none(w.Probe.above) && none(w.Probe.abovePlain));
    PURR_CHECK(w.Probe.viaMarked == 0); // It has no Marked: through an Entity<Marked> it is no entity
    // The Edit's block ran (+1) and the Set after it put the value back with 10 more
    PURR_CHECK(w.Probe.edits == 1 && health(&w) == 21);
    PURR_CHECK(w.Probe.squad == squad_of(3, 21));
    // Known: Rank of `this`, its rank and Health, and the one row's Rank and rank
    PURR_CHECK(w.Probe.known == (321 + 3 + 21) + (321 + 3));
    purr_world_tick(&w);
    PURR_CHECK(w.Probe.got == 21 && w.Probe.previous == 21 && w.Probe.edits == 2 && health(&w) == 32);
    PURR_CHECK(w.Probe.squad == squad_of(3, 32));
    purr_world_free(&w);
}

// The entity loses its Enemy mid-match: from the tick after, it is no entity to anything that reads it through
// the Entity<Enemy>, while the same handle as a plain Entity reads what it still has. With the "has it now" test
// left out of the generated calls (codegen.c, gen_through), this is the test that fails.
PURR_TEST(entity_of_is_no_entity_once_its_component_is_gone)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    const purr_entity foe = w.Probe.foe, child = w.Probe.child, post = w.Probe.post;
    purr_world_tick(&w);
    act(&w, Act_Strip); // Through the reference, while it has one: done
    PURR_CHECK(w.Probe.got == 21 && health(&w) == 32); // The tick it was recorded in still read an Enemy
    PURR_CHECK(purr_entity_alive(&w.entities, foe) && !purr_has_Enemy(&w, foe) && purr_has_Health(&w, foe));
    const int edits = w.Probe.edits, known = w.Probe.known;
    purr_world_tick(&w);
    PURR_CHECK(w.Probe.got == 0 && !w.Probe.has && !w.Probe.tried && w.Probe.triedValue == 0);
    PURR_CHECK(w.Probe.previous == 0 && !w.Probe.hadPrevious && w.Probe.own == 0);
    PURR_CHECK(w.Probe.plain == 32 && w.Probe.same); // A plain Entity's, and handles still compare as handles
    PURR_CHECK(w.Probe.edits == edits && health(&w) == 32); // Neither the Edit's block nor the Set
    PURR_CHECK(w.Probe.squad == squad_of(0, 0) && w.Probe.known == known); // No row has an Enemy either
    // What changes an entity does nothing: Add, Destroy, a SetParent with it as the parent, and as the child
    const int made = w.Probe.made;
    act(&w, Act_Burn);
    PURR_CHECK(!purr_has_Burning(&w, foe));
    PURR_CHECK(w.Probe.made == made + 1); // The component was made, as a call's arguments are, and nothing done with it
    act(&w, Act_Destroy);
    PURR_CHECK(purr_entity_alive(&w.entities, foe));
    act(&w, Act_Adopt);
    act(&w, Act_Follow);
    purr_world_tick(&w);
    PURR_CHECK(none(w.Probe.parent) && none(w.Probe.abovePlain) && none(w.Probe.above));
    PURR_CHECK(health(&w) == 32 && w.Probe.edits == edits);

    // With an Enemy again, the same reference is the entity again: nothing about the handle changed
    act(&w, Act_Restore);
    PURR_CHECK(purr_has_Enemy(&w, foe) && purr_get_Enemy(&w, foe).rank == 4);
    act(&w, Act_Burn);
    PURR_CHECK(w.Probe.got == 32 && w.Probe.has && w.Probe.own == 4 && w.Probe.edits == edits + 1 && health(&w) == 43);
    PURR_CHECK(purr_has_Burning(&w, foe) && purr_get_Burning(&w, foe).ticks == made + 2);
    act(&w, Act_Adopt);
    act(&w, Act_Follow);
    purr_world_tick(&w);
    PURR_CHECK(same(w.Probe.parent, foe) && same(w.Probe.above, post) && same(w.Probe.abovePlain, post));
    PURR_CHECK(w.Probe.squad == squad_of(4, health(&w)));

    // Its parent through the reference is nothing once the Enemy is gone, and the links are as they were
    act(&w, Act_Strip);
    purr_world_tick(&w);
    PURR_CHECK(none(w.Probe.above) && same(w.Probe.abovePlain, post) && same(w.Probe.parent, foe));
    act(&w, Act_Leave); // `default` is no reference: the child leaves its parent as it does a plain Entity's
    purr_world_tick(&w);
    PURR_CHECK(none(w.Probe.parent));

    // Destroyed through the reference while it has its Enemy, and read after: nothing, as a plain Entity's is
    act(&w, Act_Restore);
    act(&w, Act_Destroy);
    PURR_CHECK(!purr_entity_alive(&w.entities, foe));
    act(&w, Act_Burn); // A handle with no place: recorded as a plain Entity's is, and nothing when it's done
    act(&w, Act_Follow);
    purr_world_tick(&w);
    PURR_CHECK(w.Probe.got == 0 && !w.Probe.has && !w.Probe.tried && w.Probe.own == 0 && w.Probe.plain == 0);
    PURR_CHECK(none(w.Probe.above) && w.Probe.squad == squad_of(0, 0));
    PURR_CHECK(purr_entity_alive(&w.entities, child) && purr_entity_alive(&w.entities, post));
    purr_world_free(&w);
}

// A sparse component's presence is a row's, not an archetype's: the test reads the row
PURR_TEST(entity_of_a_sparse_component)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    const purr_entity foe = w.Probe.foe;
    purr_world_tick(&w);
    PURR_CHECK(w.Probe.viaMarked == 0);
    act(&w, Act_Mark);
    PURR_CHECK(purr_has_Marked(&w, foe) && w.Probe.viaMarked == 0);
    const int before = health(&w);
    purr_world_tick(&w);
    PURR_CHECK(w.Probe.viaMarked == before && before > 0);
    act(&w, Act_Unmark); // Through the Entity<Marked>, while it has one
    PURR_CHECK(!purr_has_Marked(&w, foe));
    purr_world_tick(&w);
    PURR_CHECK(w.Probe.viaMarked == 0 && w.Probe.got > 0);
    act(&w, Act_Unmark); // And nothing when it has none
    PURR_CHECK(!purr_has_Marked(&w, foe) && purr_has_Enemy(&w, foe));
    purr_world_free(&w);
}

// An entity made in the tick is in the world when the tick ends. Until then its handle has no place, and what
// is recorded for it through an Entity<T> is done as for a plain Entity.
PURR_TEST(entity_of_an_entity_made_this_tick)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    act(&w, Act_Fresh);
    const purr_entity fresh = w.Probe.fresh;
    PURR_REQUIRE(purr_entity_alive(&w.entities, fresh) && purr_has_Enemy(&w, fresh));
    PURR_CHECK(purr_has_Burning(&w, fresh) && purr_get_Burning(&w, fresh).ticks == 2);
    purr_world_tick(&w);
    PURR_CHECK(same(w.Probe.freshParent, fresh));

    // One made in the tick with no Enemy, said to be one: when the tick's changes are done it is in the world with
    // no Enemy, and nothing recorded for it through the reference is done. A Post can burn (BurnPost's Add, of a
    // plain Entity, makes the storage), so what stops the Add here is the test and nothing else: with the test of
    // purr_command.through left out, this is the check that fails.
    act(&w, Act_BurnPost);
    PURR_CHECK(purr_has_Burning(&w, w.Probe.post) && purr_get_Burning(&w, w.Probe.post).ticks == 7);
    act(&w, Act_Fake);
    const purr_entity fake = w.Probe.fake;
    PURR_REQUIRE(purr_entity_alive(&w.entities, fake)); // Not destroyed
    PURR_CHECK(!purr_has_Enemy(&w, fake) && purr_get_Health(&w, fake).value == 2 && !purr_has_Burning(&w, fake));
    purr_world_tick(&w);
    PURR_CHECK(none(w.Probe.fakeParent) && purr_entity_alive(&w.entities, w.Probe.fakeChild)); // Nor a parent, nor a child
    purr_world_free(&w);
}

// The entity is what it is as the statement runs: a Remove of its Enemy and an Add after it, both through the
// reference in one tick, are both done
PURR_TEST(entity_of_is_asked_as_the_statement_runs)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    const purr_entity foe = w.Probe.foe;
    act(&w, Act_Turn);
    PURR_CHECK(!purr_has_Enemy(&w, foe) && purr_has_Burning(&w, foe) && purr_get_Burning(&w, foe).ticks == 1);
    purr_world_free(&w);
}

// A LocalEntity<T> is the same of the local world, whose components are the ones a local Spawn puts there
PURR_TEST(entity_of_in_the_local_world)
{
    purr_world w = {0};
    purr_local local = {0};
    purr_views views = {0};
    purr_world_init(&w, 0.1f);
    purr_local_init(&local);
    const uint64_t hash = purr_world_hash(&w);
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    const purr_entity lit = local.Lamp.lit, dim = local.Lamp.dim;
    PURR_REQUIRE(purr_entity_alive(&local.entities, lit) && purr_entity_alive(&local.entities, dim) && !same(lit, dim));
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.Lamp.got == 6 && local.Lamp.has);
    PURR_CHECK(local.Lamp.gotDim == 0 && local.Lamp.plain == 7); // No Glow: no entity through the reference
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);      // The third: its Glow goes as the frame ends
    PURR_CHECK(local.Lamp.got == 6);
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.Lamp.got == 0 && !local.Lamp.has && local.Lamp.plain == 7);
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views); // The fifth: Destroy through both, and neither is one
    PURR_CHECK(purr_entity_alive(&local.entities, lit) && purr_entity_alive(&local.entities, dim));
    PURR_CHECK(local.Lamp.frames == 5 && purr_world_hash(&w) == hash);
    purr_local_free(&local);
    purr_world_free(&w);
}

// A prefab's text gives Entity<Wheel> fields its entities: a path, `this`, `this.root`, a list's elements, a T?
PURR_TEST(entity_of_in_a_prefabs_text)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    purr_world_tick(&w);
    // The wagon's Cart: its front wheel (2), itself (1), no root, the list's three (2, 1, the hub's 4) and the hub
    PURR_CHECK(w.Probe.wagon == 2000 + 100 + (2 + 1 + 4) + 4);
    // The front wheel's Cart: the wagon alone, by `this.root`
    PURR_CHECK(w.Probe.wagonFront == 10);
    purr_world_free(&w);
}

// A reference holds whatever handle a game comes to hold: one never made, one with a live entity's key and another
// birth, the local world's, and one whose entity is gone. Each is no entity to every call there is, and no call
// touches the entity that is there (the sanitizers hold the rest: nothing is read or written out of bounds).
PURR_TEST(entity_of_holds_any_handle)
{
    purr_world w = {0};
    purr_local local = {0};
    purr_views views = {0};
    purr_world_init(&w, 0.1f);
    purr_local_init(&local);
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    const purr_entity real = w.Probe.foe, post = w.Probe.post, child = w.Probe.child;
    const purr_entity handles[] = {
        {.birth = UINT64_MAX, .lineage = UINT64_MAX},
        {.birth = 0x0123456789abcdefull, .lineage = 0xfedcba9876543210ull},
        {.birth = real.birth + 1, .lineage = real.lineage},
        {.birth = real.birth, .lineage = real.lineage + 1},
        {.birth = 0, .lineage = real.lineage},
        local.Lamp.lit,
    };
    for (size_t i = 0; i < sizeof handles / sizeof handles[0]; i++) {
        const purr_entity handle = handles[i];
        PURR_REQUIRE(!purr_entity_alive(&w.entities, handle));
        w.Probe.foe = w.Probe.marked = w.Probe.slot.who = handle;
        for (int what = Act_None; what <= Act_Turn; what++) act(&w, (Act)what);
        purr_world_tick(&w);
        PURR_CHECK(w.Probe.got == 0 && !w.Probe.has && !w.Probe.tried && w.Probe.triedValue == 0);
        PURR_CHECK(w.Probe.previous == 0 && !w.Probe.hadPrevious && w.Probe.own == 0 && w.Probe.plain == 0);
        PURR_CHECK(w.Probe.viaMarked == 0 && none(w.Probe.above) && none(w.Probe.abovePlain) && none(w.Probe.parent));
        // The entity that is there is as it was made, and so are the others
        PURR_CHECK(purr_entity_alive(&w.entities, real) && purr_get_Enemy(&w, real).rank == 3);
        PURR_CHECK(purr_get_Health(&w, real).value == 10 && !purr_has_Burning(&w, real) && !purr_has_Marked(&w, real));
        PURR_CHECK(purr_entity_alive(&w.entities, post) && purr_entity_alive(&w.entities, child));
    }
    // And the handle of an entity that was one and is gone
    w.Probe.foe = w.Probe.marked = w.Probe.slot.who = real;
    act(&w, Act_Destroy);
    PURR_REQUIRE(!purr_entity_alive(&w.entities, real));
    for (int what = Act_None; what <= Act_Turn; what++) act(&w, (Act)what);
    purr_world_tick(&w);
    PURR_CHECK(w.Probe.got == 0 && !w.Probe.has && !w.Probe.tried && w.Probe.own == 0 && w.Probe.plain == 0);
    PURR_CHECK(w.Probe.viaMarked == 0 && none(w.Probe.above) && none(w.Probe.parent) && !purr_entity_alive(&w.entities, real));
    purr_local_free(&local);
    purr_world_free(&w);
}

static const Act script[] = {Act_None, Act_Mark,    Act_Strip, Act_Burn,  Act_Adopt, Act_Restore, Act_Burn,  Act_Adopt,
                             Act_Follow, Act_Fresh, Act_Strip, Act_None,  Act_Leave, Act_Unmark,  Act_Restore, Act_Fake,
                             Act_BurnPost, Act_Turn, Act_Restore, Act_Destroy, Act_Burn, Act_Fake, Act_None};
enum { SCRIPT = (int)(sizeof script / sizeof script[0]) };

// The reference is the handle's bytes: a copy and a packed world have it, and a rollback to either goes the same way
PURR_TEST(entity_of_rolls_back_and_packs_as_the_handle)
{
    purr_world w = {0}, kept = {0}, decoded = {0};
    purr_world_init(&w, 0.1f);
    uint64_t hashes[SCRIPT];
    void *packed = NULL;
    for (int i = 0; i < SCRIPT; i++) {
        if (i == 5) { // Mid-match, the entity without its Enemy
            PURR_CHECK(!purr_has_Enemy(&w, w.Probe.foe));
            purr_world_copy(&kept, &w);
            const uint32_t bytes = purr_world_pack(&w, NULL, 0);
            packed = malloc(bytes);
            PURR_REQUIRE(packed != NULL);
            PURR_CHECK(purr_world_pack(&w, packed, bytes) == bytes);
            PURR_REQUIRE(purr_world_unpack(&decoded, packed, bytes));
            PURR_CHECK(purr_world_hash(&kept) == purr_world_hash(&w) && purr_world_hash(&decoded) == purr_world_hash(&w));
        }
        act(&w, script[i]);
        hashes[i] = purr_world_hash(&w);
    }
    for (int i = 5; i < SCRIPT; i++) {
        act(&kept, script[i]);
        act(&decoded, script[i]);
        PURR_REQUIRE(purr_world_hash(&kept) == hashes[i]);
        PURR_REQUIRE(purr_world_hash(&decoded) == hashes[i]);
    }
    free(packed);
    purr_world_free(&decoded);
    purr_world_free(&kept);
    purr_world_free(&w);
}

#ifdef PURR_ENTITY_OF_THREADS
PURR_TEST(entity_of_on_threads_is_one_threads)
{
    const purr_jobs *jobs = purr_platform_jobs();
    purr_world one = {0}, pool = {0};
    purr_world_init(&one, 0.1f);
    purr_world_init(&pool, 0.1f);
    for (int i = 0; i < SCRIPT; i++) {
        one.Probe.act = pool.Probe.act = script[i];
        purr_world_tick(&one);
        purr_world_tick_on(&pool, jobs);
        PURR_REQUIRE(purr_world_hash(&one) == purr_world_hash(&pool));
    }
    purr_world_free(&one);
    purr_world_free(&pool);
}
#endif
