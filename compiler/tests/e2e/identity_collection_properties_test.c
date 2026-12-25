// Properties that hand on a collection of their class, for a game written in C# (compiler/csharp/tests/
// identity-collection-properties, whose lowered Purr this is): the Inventory's `Slots`, `Every`, `Held`, `Raw`,
// `Prices`, `Kinds` and `Hotbar` are its list, dictionary, set and array, read by its own method, read through a
// reference by the Shopper, and changed through one by the Clerk. The model below is what C# does with the fields
// themselves: a property read as anything but its field would leave other numbers.

#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

typedef struct Seen {
    Inventory inventory;
    Shopper shopper;
    Clerk clerk;
    bool all;
} Seen;

static Seen look(void)
{
    Seen s = {0};
    int found = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Inventory(&world, e)) {
            s.inventory = purr_get_Inventory(&world, e);
            found++;
        }
        if (purr_has_Shopper(&world, e)) {
            s.shopper = purr_get_Shopper(&world, e);
            found++;
        }
        if (purr_has_Clerk(&world, e)) {
            s.clerk = purr_get_Clerk(&world, e);
            found++;
        }
    }
    s.all = found == 3;
    return s;
}

// What C# does with the Inventory's fields, one class's method after another as the systems run
typedef struct Model {
    int item[16], count[16], slots;
    bool priced[3];
    int price[3];
    bool kind[4];
    int hotbar[4];
    int counted, first, carried, heavy, valued, sorts, bar;
    int seen, total, prices, kinds, last, shown;
} Model;

static void add(Model *m, int item, int count)
{
    m->item[m->slots] = item;
    m->count[m->slots] = count;
    m->slots++;
}

static void tick(Model *m, int t)
{
    // Clerk.Tidy: `inventory.Raw.Add(...)` every third tick, `inventory.Raw.RemoveAt(0)` every fifth
    if (t % 3 == 0)
        add(m, 100 + t, 1);
    if (t % 5 == 0) {
        for (int i = 1; i < m->slots; i++) {
            m->item[i - 1] = m->item[i];
            m->count[i - 1] = m->count[i];
        }
        m->slots--;
    }
    // Inventory.Stock
    if (m->slots < 5)
        add(m, t, t * 2);
    m->priced[t % 3] = true;
    m->price[t % 3] = t * 10;
    m->kind[t % 4] = true;
    m->hotbar[t % 4] = t;
    m->counted = m->slots;
    m->first = m->count[0];
    m->carried = 0;
    m->heavy = 0;
    for (int i = 0; i < m->slots; i++) {
        m->carried += m->count[i];
        m->heavy += m->count[i] > 4;
    }
    m->carried += m->slots;
    m->valued = m->priced[1] ? m->price[1] : -1;
    if (m->priced[2])
        m->valued += m->price[2];
    int kinds = 0;
    for (int i = 0; i < 4; i++)
        kinds += m->kind[i];
    m->sorts = kinds + (m->kind[3] ? 100 : 0);
    bool two = false;
    for (int i = 0; i < 4; i++)
        two |= m->hotbar[i] == 2;
    m->bar = 4 * 1000 + m->hotbar[t % 4] + (two ? 100 : 0);
    // Shopper.Browse, through its reference
    m->seen = m->slots;
    m->total = 0;
    for (int i = 0; i < m->slots; i++)
        m->total += m->count[i];
    m->prices = 0;
    for (int i = 0; i < 3; i++)
        m->prices += m->priced[i] ? m->price[i] : 0;
    m->kinds = kinds;
    m->last = m->slots > 0 ? m->item[m->slots - 1] : 0;
    m->shown = 4 + (m->kind[0] ? 10 : 0);
}

PURR_TEST(identity_collection_properties_are_their_fields)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Seen s = look();
    // The scene's entities are made in the first tick: the ticks until the Inventory has stocked once count for nothing
    for (int i = 0; i < 4 && !(s.all && s.inventory.ticks == 1); i++) {
        purr_world_tick(&world);
        s = look();
    }
    PURR_REQUIRE(s.all && s.inventory.ticks == 1);
    Model m = {0};
    for (int t = 1; t <= 12; t++) {
        if (t > 1) {
            purr_world_tick(&world);
            s = look();
        }
        tick(&m, t);
        PURR_REQUIRE(s.all && s.inventory.ticks == t && s.clerk.ticks == t);
        printf("    tick %d: %d slots, first %d, carried %d, heavy %d, valued %d, sorts %d, bar %d; seen %d, total %d, priced %d, last %d\n", t,
            s.inventory.count, s.inventory.first, s.inventory.carried, s.inventory.heavy, s.inventory.valued, s.inventory.sorts, s.inventory.bar,
            s.shopper.seen, s.shopper.total, s.shopper.priced, s.shopper.last);
        PURR_CHECK((int)purr_list_count(s.inventory.slots) == m.slots);
        for (int i = 0; i < m.slots && i < (int)purr_list_count(s.inventory.slots); i++) {
            const ItemStack *held = purr_list_at(s.inventory.slots, i, sizeof(ItemStack));
            PURR_CHECK(held->item == m.item[i] && held->count == m.count[i]);
        }
        PURR_CHECK((int)purr_list_count(s.inventory.hotbar) == 4);
        for (int i = 0; i < 4; i++)
            PURR_CHECK(*(const int32_t *)purr_list_at(s.inventory.hotbar, i, sizeof(int32_t)) == m.hotbar[i]);
        PURR_CHECK(s.inventory.count == m.counted);
        PURR_CHECK(s.inventory.first == m.first);
        PURR_CHECK(s.inventory.carried == m.carried);
        PURR_CHECK(s.inventory.heavy == m.heavy);
        PURR_CHECK(s.inventory.valued == m.valued);
        PURR_CHECK(s.inventory.sorts == m.sorts);
        PURR_CHECK(s.inventory.bar == m.bar);
        PURR_CHECK(s.shopper.seen == m.seen);
        PURR_CHECK(s.shopper.total == m.total);
        PURR_CHECK(s.shopper.priced == m.prices);
        PURR_CHECK(s.shopper.kinds == m.kinds);
        PURR_CHECK(s.shopper.last == m.last);
        PURR_CHECK(s.shopper.bar == m.shown);
    }
    purr_world_free(&world);
}
