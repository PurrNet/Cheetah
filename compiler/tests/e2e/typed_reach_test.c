// The schedule narrowed by typed references (typed_reach.purr): systems that
// reach other entities' Health through an Entity<Enemy> run beside the systems that write the Health of what is
// no Enemy, and a tower that changes its own Health from its target's has its rows on threads, where one that
// changes it from another tower's keeps them in order (Lean: the platform's pool is one thread's only while it
// does; the pools of one thread here run a system's tasks in their order, and can't tell). The world is one
// thread's, tick by tick, on pools that say two, eight and sixty-four threads, on the platform's, beside a
// snapshot and after a rollback (put_off_test.h), with every system's rows in order too, natively and on the
// web. And its hashes are the ones the compiler gave before the schedule went by the references, when every one
// of these calls was any entity's (typed_reach_pinned): what narrowing lets run at once changes no result.

#include "put_off_test.h"

// Each target: whether it's there, what it is, and its Health
static uint64_t left(const purr_world *w)
{
    uint64_t h = PUT_OFF_SEED;
    for (int i = 0; i < 48; i++) {
        const purr_entity slot = w->Board.slots.at[i];
        const bool alive = purr_entity_alive(&w->entities, slot);
        const bool enemy = alive && purr_has_Enemy(w, slot), has_health = alive && purr_has_Health(w, slot);
        const bool burning = alive && purr_has_Burning(w, slot);
        h = PUT_OFF_MIX(h, alive);
        h = PUT_OFF_MIX(h, enemy);
        h = PUT_OFF_MIX(h, burning);
        h = PUT_OFF_MIX(h, has_health);
        if (has_health) {
            const Health health = purr_get_Health(w, slot);
            h = PUT_OFF_MIX(h, health.value);
            h = PUT_OFF_MIX(h, health.hits);
        }
    }
    h = PUT_OFF_MIX(h, w->Board.armor);
    return h;
}

// Every write through a `target` changes a Health's hits, and nothing else writes a target's: one that was never
// an Enemy while the towers ran keeps its first
static void did(const purr_world *w)
{
    int gone = 0, enemies = 0, lost = 0, turned = 0, burning = 0;
    for (int i = 0; i < 48; i++) {
        const purr_entity slot = w->Board.slots.at[i];
        if (!purr_entity_alive(&w->entities, slot)) {
            PURR_CHECK(i % 8 == 2);
            gone++;
            continue;
        }
        if (purr_has_Enemy(w, slot)) enemies++;
        if (purr_has_Burning(w, slot)) burning++;
        if (!purr_has_Health(w, slot)) continue;
        const Health health = purr_get_Health(w, slot);
        if (i % 3 == 1) { // A Wall, an Enemy since the end of tick 4: written through the references from tick 5 on
            PURR_CHECK(purr_has_Wall(w, slot) && purr_has_Enemy(w, slot) && health.hits != 0);
            turned++;
        } else if (i % 8 == 3) { // Lost its Enemy at the end of tick 2: Regen's from then on
            PURR_CHECK(!purr_has_Enemy(w, slot) && health.hits != 0);
            lost++;
        } else {
            PURR_CHECK(purr_has_Enemy(w, slot) && health.hits != 0);
        }
    }
    PURR_CHECK(gone == 6 && turned == 14 && lost == 2 && enemies == 38 && burning == 9);
    PURR_CHECK(w->Board.armor != 0);
}

static const put_off_game game = {.word = "typedreach", .left = left, .did = did};

PURR_TEST(typed_reach_on_threads_is_one_threads)
{
    const uint32_t logged = put_off_fakes(&game);
#ifndef PURR_PUT_OFF_IN_ORDER
    // Each of the 3000 towers logs, each tick, Mend's write, Leech's and Sap's `if`
    PURR_CHECK(logged >= (uint32_t)PUT_OFF_TICKS_ON_THREADS * 3000u * 3u);
#else
    (void)logged;
#endif
}

// The world's hash after each tick, as the compiler before the schedule went by references gave it (purrc of
// 8ab5af0, this game's text, one thread): on one thread and on a pool of eight
PURR_TEST(typed_reach_pinned)
{
    static const uint64_t pinned[PUT_OFF_TICKS] = {
        0xb4b3094440d73c0eull, 0x901990ba0eac2299ull, 0x95a107c71a6eb503ull, 0xde99d425ba0ce58full,
        0x11c4710f269060a1ull, 0x0e4c60a572a79dbfull, 0x49ef4d5ef37dbf8bull, 0x45b53b1fccecde83ull,
    };
    static purr_world one, many;
    const purr_jobs fake8 = {.threads = 8u, .run = put_off_second_first};
    purr_world_init(&one, 1.0f);
    purr_world_init(&many, 1.0f);
    for (int i = 0; i < PUT_OFF_TICKS; i++) {
        purr_world_tick(&one);
        purr_world_tick_on(&many, &fake8);
        if (purr_world_hash(&one) != pinned[i]) printf("    tick %d: 0x%016llxull\n", i, (unsigned long long)purr_world_hash(&one));
        PURR_CHECK(purr_world_hash(&one) == pinned[i]);
        PURR_CHECK(purr_world_hash(&many) == pinned[i]);
    }
    purr_world_free(&many);
    purr_world_free(&one);
}

// A target that lost its Enemy is no entity through the towers' references from the tick after: its hits, which
// every tick changed until then, stay, where the towers' rows run on threads beside the systems that write it
PURR_TEST(typed_reach_writes_stop_where_the_component_went)
{
    static purr_world w;
    const purr_jobs fake8 = {.threads = 8u, .run = put_off_second_first};
    int32_t hits[PUT_OFF_TICKS] = {0}, value[PUT_OFF_TICKS] = {0};
    purr_world_init(&w, 1.0f);
    for (int i = 0; i < PUT_OFF_TICKS; i++) {
        purr_world_tick_on(&w, &fake8);
        const purr_entity slot = w.Board.slots.at[3];
        PURR_CHECK(purr_entity_alive(&w.entities, slot) && purr_has_Health(&w, slot));
        hits[i] = purr_get_Health(&w, slot).hits;
        value[i] = purr_get_Health(&w, slot).value;
    }
    PURR_CHECK(!purr_has_Enemy(&w, w.Board.slots.at[3]));
    int changes = 0, last = -1;
    for (int i = 1; i < PUT_OFF_TICKS; i++) {
        if (hits[i] != hits[i - 1]) {
            changes++;
            last = i;
        }
        PURR_CHECK(value[i] != value[i - 1]); // Burn's while it was an Enemy, Regen's after
    }
    // Changed while it was an Enemy (the tick that takes that off still runs with it), and by nothing after
    PURR_CHECK(changes >= 1 && last >= 1 && last <= 3);
    PURR_CHECK(hits[PUT_OFF_TICKS - 1] == hits[last] && hits[last] != 0);
    purr_world_free(&w);
}

#ifdef PURR_PUT_OFF_THREADS
PURR_TEST(typed_reach_on_the_pool_is_one_threads)
{
    put_off_pool(&game);
}
#endif
