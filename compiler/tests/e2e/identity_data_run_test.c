// The game's own data classes, for a game written in C# (compiler/csharp/tests/identity-data, whose lowered Purr
// this is). A `[Serializable]` class with fields is a value where the simulation keeps it, and C# has it as an
// object: every number below is worked out by hand from the C#, with an object's meaning. A `Wave` and a `Reward`
// are never changed, so a copy of one is the thing itself. A `Slot` and a `Bag` are changed: through a local that
// names an element, in a `foreach`, by their own methods, by a method handed one, in a list inside a value and a
// list inside an element, and by another entity through a reference.
//
// The scene: a wave spawner with two waves, two steps and a boss; an inventory with three slots (5, 9 named "nine",
// and -1), a bag that holds one slot of 2 and a list of one bag whose one slot has 1; a porter whose target is the
// inventory. In a tick the inventory's `Update` runs before the porter's.

#include <stdint.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// The scene is made in the first tick, and everything in it has run once by the end of it
static void start(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_tick(&world);
}

static void ticks(const int count)
{
    for (int i = 0; i < count; i++) purr_world_tick(&world);
}

#define FIND(type) \
    static purr_entity the_##type(void) \
    { \
        purr_entity found = {0}; \
        uint32_t count = 0; \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) { \
            const purr_entity e = purr_entity_in_slot(&world.entities, i); \
            if (!purr_has_##type(&world, e)) continue; \
            found = e; \
            count++; \
        } \
        PURR_CHECK(count == 1); \
        return found; \
    }

FIND(WaveSpawner)
FIND(Inventory)
FIND(Porter)
FIND(Only)

static bool text_is(const purr_text text, const char *wanted)
{
    return strcmp(purr_str_c(purr_text_read(&world.heap, text)), wanted) == 0;
}

static int32_t number_at(const purr_list list, const int32_t i)
{
    const int32_t *at = purr_list_at(list, i, sizeof *at);
    return at ? *at : INT32_MIN;
}

// A slot: its count, its name and its marks, as `count name m,m,m`
static bool slot_is(const Slot *slot, const int32_t count, const char *name, const int32_t *marks, const int32_t how_many)
{
    if (!slot || slot->count != count || !text_is(slot->name, name) || purr_list_count(slot->marks) != how_many) return false;
    for (int32_t i = 0; i < how_many; i++) {
        if (number_at(slot->marks, i) != marks[i]) return false;
    }
    return true;
}

#define MARKS(...) (const int32_t[]){__VA_ARGS__}, (int32_t)(sizeof((const int32_t[]){__VA_ARGS__}) / sizeof(int32_t))
#define NO_MARKS NULL, 0

static const Slot *slot_at(const purr_list list, const int32_t i)
{
    return purr_list_at(list, i, sizeof(Slot));
}

// A class nothing changes: a local bound to an element, a parameter, a loop's element and a second place that
// holds one all read what C# reads, and its fields' initializers are the value's defaults
PURR_TEST(identity_data_run_a_class_nothing_changes_is_its_value)
{
    start();
    const purr_entity spawner = the_WaveSpawner();
    WaveSpawner s = purr_get_WaveSpawner(&world, spawner);
    // The first wave: 2 sent and 2 + 4 gone through; 10 + (2 * 2 + "first") + the boss's 100, its bonus of 1 and
    // 2, and the step at 0, whose worth is the initializer's 1
    PURR_CHECK(s.index == 1);
    PURR_CHECK(s.sent == 8);
    PURR_CHECK(s.gold == 123);
    PURR_CHECK(s.longest == 4.0f); // 2 at a rate of 0.5, and the private field's initializer is over 0
    PURR_CHECK(s.picked.count == 2 && s.picked.reward.gold == 10 && text_is(s.picked.reward.title, "first"));
    PURR_CHECK(purr_list_count(s.seen) == 1);
    ticks(1);
    s = purr_get_WaveSpawner(&world, spawner);
    // The second: 4 sent and 6 gone through; 20 + (4 * 2 + "none") + 100, and the step at 1, worth 7
    PURR_CHECK(s.index == 2);
    PURR_CHECK(s.sent == 18);
    PURR_CHECK(s.gold == 262);
    PURR_CHECK(s.longest == 4.0f);
    PURR_CHECK(s.picked.count == 4 && s.picked.reward.gold == 20 && text_is(s.picked.reward.title, "none"));
    PURR_CHECK(s.picked.rate == 1.0f); // The initializer of a field the wave was made without
    PURR_CHECK(purr_list_count(s.seen) == 3);
    const Wave *seen = purr_list_at(s.seen, 1, sizeof *seen);
    PURR_CHECK(seen && seen->count == 2 && purr_list_count(seen->bonus) == 2 && number_at(seen->bonus, 1) == 2);
    seen = purr_list_at(s.seen, 2, sizeof *seen);
    PURR_CHECK(seen && seen->count == 3 && seen->rate == 2.0f && seen->reward.gold == 5 && text_is(seen->reward.title, "none"));
    // Nothing is left to send
    ticks(2);
    s = purr_get_WaveSpawner(&world, spawner);
    PURR_CHECK(s.index == 2 && s.sent == 18 && s.gold == 262);
    purr_world_free(&world);
}

// A class code changes: every change reaches the one that is kept, as C#'s object has it
PURR_TEST(identity_data_run_a_change_is_of_the_one_that_is_kept)
{
    start();
    const purr_entity inventory = the_Inventory(), porter = the_Porter();
    Inventory v = purr_get_Inventory(&world, inventory);
    // The inventory's own tick: the first slot goes 5, 4, then through the local that names it 6, 5 (`Take`), 10
    // (`Refill`), 9 (`TryTake`), then 7 and 6 by its number, and 7 in the loop; three takes worked. The total is
    // 6 + (6 * 2 + "full"), then 7 + 10 + 0. The third slot reached 0 and was named "none"; one made in code with
    // 3 is the fourth. Then the porter's: the first slot 8, the last 2, 10 carried, each one more and marked with
    // 10, and 3 and 2 put in the first and the last
    PURR_CHECK(v.index == 1);
    PURR_CHECK(v.total == 39);
    PURR_CHECK(v.taken == 3);
    PURR_CHECK(purr_list_count(v.slots) == 4);
    PURR_CHECK(slot_is(slot_at(v.slots, 0), 12, "full", MARKS(0, 10)));
    PURR_CHECK(slot_is(slot_at(v.slots, 1), 11, "nine", MARKS(10)));
    PURR_CHECK(slot_is(slot_at(v.slots, 2), 1, "none", MARKS(10)));
    PURR_CHECK(slot_is(slot_at(v.slots, 3), 5, "full", MARKS(3, 1, 10)));
    // One that is no element: -1 by `Take`, 1 by `Refill`, and the porter took 1
    PURR_CHECK(slot_is(&v.hand, 0, "full", NO_MARKS));
    PURR_CHECK(purr_get_Porter(&world, porter).carried == 10);
    ticks(1);
    v = purr_get_Inventory(&world, inventory);
    // The second tick names the second slot: 11, 13, 12, 17, 16, and 17 in the loop; the first goes 11, 9, 8, 9.
    // The total gains 8 + (8 * 2 + "full") and 9 + 17 + 2 + 6. Four slots are enough: none is added
    PURR_CHECK(v.index == 2);
    PURR_CHECK(v.total == 101);
    PURR_CHECK(v.taken == 6);
    PURR_CHECK(purr_list_count(v.slots) == 4);
    PURR_CHECK(slot_is(slot_at(v.slots, 0), 14, "full", MARKS(0, 10, 25)));
    PURR_CHECK(slot_is(slot_at(v.slots, 1), 18, "full", MARKS(10, 39, 25)));
    PURR_CHECK(slot_is(slot_at(v.slots, 2), 3, "none", MARKS(10, 25)));
    PURR_CHECK(slot_is(slot_at(v.slots, 3), 8, "full", MARKS(3, 1, 10, 25)));
    PURR_CHECK(slot_is(&v.hand, 0, "full", NO_MARKS));
    PURR_CHECK(purr_get_Porter(&world, porter).carried == 25);
    purr_world_free(&world);
}

// Methods that change their entity's list through a name for an element and in no other way: a loop's element (4
// to 5), a local that names the first with the slot's own method (4), a method handed it (5, named "full"), and a
// method that hands it on to that one (7): 3 more each tick.
// A slot in a struct that a list keeps: the list gives C# a copy of the struct, whose slot is still the one object,
// so 3 more each tick and its name set are the list's own.
// A name for the first of a list that is added to at its end: 1, then 2, a slot of 50 added, and 12; the tick after
// 13, another added, and 23; and with three in the list nothing more
PURR_TEST(identity_data_run_a_change_through_a_name_alone_is_the_entitys)
{
    start();
    const purr_entity only = the_Only();
    Only o = purr_get_Only(&world, only);
    PURR_CHECK(purr_list_count(o.slots) == 1);
    PURR_CHECK(slot_is(slot_at(o.slots, 0), 7, "full", NO_MARKS));
    PURR_CHECK(purr_list_count(o.pockets) == 1);
    const Pocket *pocket = purr_list_at(o.pockets, 0, sizeof *pocket);
    PURR_CHECK(pocket && pocket->n == 2 && slot_is(&pocket->slot, 4, "pocket", NO_MARKS));
    PURR_CHECK(purr_list_count(o.spare) == 2);
    PURR_CHECK(slot_is(slot_at(o.spare, 0), 12, "empty", NO_MARKS));
    PURR_CHECK(slot_is(slot_at(o.spare, 1), 50, "empty", NO_MARKS));
    ticks(2);
    o = purr_get_Only(&world, only);
    PURR_CHECK(slot_is(slot_at(o.slots, 0), 13, "full", NO_MARKS));
    pocket = purr_list_at(o.pockets, 0, sizeof *pocket);
    PURR_CHECK(pocket && pocket->n == 2 && slot_is(&pocket->slot, 10, "pocket", NO_MARKS));
    PURR_CHECK(purr_list_count(o.spare) == 3);
    PURR_CHECK(slot_is(slot_at(o.spare, 0), 23, "empty", NO_MARKS));
    PURR_CHECK(slot_is(slot_at(o.spare, 1), 50, "empty", NO_MARKS));
    PURR_CHECK(slot_is(slot_at(o.spare, 2), 50, "empty", NO_MARKS));
    purr_world_free(&world);
}

// A list inside a value and a list inside an element: the change is of the element where it is, however deep
PURR_TEST(identity_data_run_a_change_reaches_a_list_in_an_element)
{
    start();
    const purr_entity inventory = the_Inventory();
    Inventory v = purr_get_Inventory(&world, inventory);
    PURR_CHECK(v.bag.weight == 1);
    PURR_CHECK(slot_is(&v.bag.hand, 0, "bagged", NO_MARKS));
    PURR_CHECK(purr_list_count(v.bag.slots) == 1);
    PURR_CHECK(slot_is(slot_at(v.bag.slots, 0), 3, "first", NO_MARKS));
    PURR_CHECK(purr_list_count(v.bags) == 1);
    const Bag *bag = purr_list_at(v.bags, 0, sizeof *bag);
    PURR_CHECK(bag && bag->weight == 1);
    PURR_CHECK(slot_is(&bag->hand, 1, "theirs", NO_MARKS));
    // The one it had, and the one added through the local that names the bag; each marked in the loop
    PURR_CHECK(purr_list_count(bag->slots) == 2);
    PURR_CHECK(slot_is(slot_at(bag->slots, 0), 2, "deep", MARKS(2)));
    PURR_CHECK(slot_is(slot_at(bag->slots, 1), 7, "empty", MARKS(2)));
    ticks(1);
    v = purr_get_Inventory(&world, inventory);
    PURR_CHECK(v.bag.weight == 2);
    PURR_CHECK(slot_is(slot_at(v.bag.slots, 0), 4, "first", NO_MARKS));
    bag = purr_list_at(v.bags, 0, sizeof *bag);
    PURR_CHECK(bag && bag->weight == 2);
    PURR_CHECK(slot_is(&bag->hand, 2, "theirs", NO_MARKS));
    PURR_CHECK(purr_list_count(bag->slots) == 3);
    PURR_CHECK(slot_is(slot_at(bag->slots, 0), 3, "deep", MARKS(2, 2)));
    PURR_CHECK(slot_is(slot_at(bag->slots, 1), 7, "empty", MARKS(2, 2)));
    PURR_CHECK(slot_is(slot_at(bag->slots, 2), 7, "empty", MARKS(2)));
    purr_world_free(&world);
}
