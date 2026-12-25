// A function handed another object's component is handed that component's entity too (compiler/csharp/tests/
// identity-handed-entity, whose lowered Purr this is, with identity_handed_entity_baked.purr for what Unity's bake would
// add: a Recipe asset and a second Station that has it, and identity_handed_entity_heard.purr, which keeps the object
// each View names). Every number below is worked out by hand from the C#.
//
// Station A holds a sack of 5, a crate of 9 and a junk Bag. Each tick it hands the sack to `Helper.Through`, which
// hands it on to `Helper.Consume`, which takes 1; it hands the crate to the Ledger's `Charge` (3), to its own `Take`
// (2) and to `Helper.Fill` (adds 1); and at its tick 3 it hands the junk to `Helper.Discard`, which destroys it.
// Station B holds a pouch of 7 and the Basic recipe, and hands the pouch to `Helper.Through` (1) and to the Recipe's
// `Consume` (its cost, 2). The Pack hands its own Bag, of 50, to `Helper.Consume` (10). Each take plays the Bag's
// View and, once the Bag is at 0 or below, sends its own entity an Emptied of what was taken, which its Bag
// counts. All of it is the Bag's object: a line played, an event heard, an object destroyed on a Station's would be
// what a function handed its caller's entity did.

#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;

typedef struct Seen {
    purr_entity a, b, pack;     // The Stations (A has the store) and the Pack
    Station stationA, stationB;
    int stations, bags;
} Seen;

static Seen look(void)
{
    Seen s = {0};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e)) continue;
        if (purr_has_Station(&world, e)) {
            const Station station = purr_get_Station(&world, e);
            s.stations++;
            if (!purr_entity_is_null(station.store)) {
                s.a = e;
                s.stationA = station;
            } else {
                s.b = e;
                s.stationB = station;
            }
        }
        if (purr_has_Pack(&world, e)) s.pack = e;
        if (purr_has_Bag(&world, e)) s.bags++;
    }
    return s;
}

// A Bag's model: what it holds, what was taken, and the Emptied its entity was sent and has heard
typedef struct Model {
    int count, taken, heard;
} Model;

static void take(Model *m, int n)
{
    m->count -= n;
    m->taken += n;
    if (m->count <= 0) m->heard += n;
}

static void check(const purr_entity e, const Model *m, const char *name)
{
    PURR_REQUIRE(purr_has_Bag(&world, e));
    const Bag bag = purr_get_Bag(&world, e);
    printf("    %s: count %d, taken %d, heard %d\n", name, bag.count, bag.taken, bag.heard);
    PURR_CHECK(bag.count == m->count && bag.taken == m->taken && bag.heard == m->heard);
}

static void tick(void)
{
    purr_event_log events = {0};
    purr_world_tick_events(&world, NULL, &events);
    purr_local_events(&local, &events);
    purr_event_log_free(&events);
    // The frame runs the local handlers, which keep the object each View names
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
}

PURR_TEST(identity_handed_entity_each_bag_method_runs_for_the_bag)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_local_init(&local);
    Seen s = look();
    // The scene's objects are made in the first tick: the ticks until the Stations have worked once count for nothing
    for (int i = 0; i < 4 && !(s.stations == 2 && s.stationA.ticks == 1); i++) {
        tick();
        s = look();
    }
    PURR_REQUIRE(s.stations == 2 && s.stationA.ticks == 1 && s.stationB.ticks == 1);
    const purr_entity sack = s.stationA.bag, crate = s.stationA.store, junk = s.stationA.trash, pouch = s.stationB.bag;
    Model mSack = {.count = 5}, mCrate = {.count = 9}, mPouch = {.count = 7}, mPack = {.count = 50};
    uint32_t heard = 0;
    for (int t = 1; t <= 6; t++) {
        if (t > 1) {
            tick();
            s = look();
        }
        PURR_REQUIRE(s.stations == 2 && s.stationA.ticks == t && s.stationB.ticks == t);
        take(&mSack, 1);
        take(&mCrate, 3);
        take(&mCrate, 2);
        mCrate.count += 1;
        take(&mPouch, 1);
        take(&mPouch, 2);
        take(&mPack, 10);
        check(sack, &mSack, "sack");
        check(crate, &mCrate, "crate");
        check(pouch, &mPouch, "pouch");
        check(s.pack, &mPack, "pack");
        // The Ledger's own field, changed by its method beside the Bag
        PURR_CHECK(s.stationA.ledger.charged == 3 * t);
        // No Emptied reached a Station
        PURR_CHECK(s.stationA.heard == 0 && s.stationB.heard == 0);
        // The junk Bag, destroyed at tick 3: its object, not the Station's that handed it
        PURR_CHECK(purr_entity_alive(&world.entities, junk) == (t < 3));
        PURR_CHECK(s.bags == (t < 3 ? 5 : 4));
        // Six lines a tick, each on a Bag's object: A's three, B's two and the Pack's
        const uint32_t on = (uint32_t)purr_list_count(local.ShownHeard.on);
        printf("    lines heard %u\n", on);
        PURR_CHECK(on == heard + 6);
        for (; heard < on; heard++) {
            const purr_entity *named = purr_list_at(local.ShownHeard.on, (int32_t)heard, sizeof(purr_entity));
            PURR_REQUIRE(named != NULL);
            PURR_CHECK(purr_has_Bag(&world, *named) && !purr_has_Station(&world, *named));
        }
    }
    purr_local_free(&local);
    purr_world_free(&world);
}
