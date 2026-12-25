// A per-entity system that puts off its writes through its World and reads
// through it too (world_put_off_reads.purr): what it reads of the components
// it writes is read from the log's run, in the statements put off with the
// reads, and the world's hash, its packed bytes and what its rows gathered are
// one thread's, tick by tick, beside a snapshot and after a rollback too, and
// the rows' in order (put_off_test.h).

#include "put_off_test.h"

static bool same_list(const purr_world *a, const purr_list la, const purr_world *b, const purr_list lb, const uint32_t size)
{
    if (purr_list_count(la) != purr_list_count(lb)) return false;
    for (int32_t i = 0; i < purr_list_count(la); i++) {
        const void *x = purr_list_read(&a->heap, la, i, size);
        const void *y = purr_list_read(&b->heap, lb, i, size);
        if (!x || !y || memcmp(x, y, size) != 0) return false;
    }
    return true;
}

// The singleton the rows gather into, with its list
static bool same(const purr_world *a, const purr_world *b)
{
    return memcmp(&a->Tally, &b->Tally, sizeof a->Tally) == 0 && same_list(a, a->Tally.ids, b, b->Tally.ids, sizeof(int32_t));
}

// The targets' Health and Armor, the last gun's power, and the singleton
static uint64_t left(const purr_world *w)
{
    uint64_t h = PUT_OFF_SEED;
    for (int i = 0; i < 48; i++) {
        const purr_entity slot = w->Board.slots.at[i];
        const bool alive = purr_entity_alive(&w->entities, slot);
        const bool has_health = alive && purr_has_Health(w, slot), has_armor = alive && purr_has_Armor(w, slot);
        h = PUT_OFF_MIX(h, has_health);
        h = PUT_OFF_MIX(h, has_armor);
        if (has_health) {
            const Health health = purr_get_Health(w, slot);
            h = PUT_OFF_MIX(h, health.value);
            h = PUT_OFF_MIX(h, health.hits);
        }
        if (has_armor) {
            const Armor armor = purr_get_Armor(w, slot);
            h = PUT_OFF_MIX(h, armor.value);
            h = PUT_OFF_MIX(h, armor.dents);
        }
    }
    const Gun gun = purr_get_Gun(w, w->Board.last);
    h = PUT_OFF_MIX(h, gun.power);
    h = PUT_OFF_MIX(h, w->Tally.heat);
    for (int32_t i = 0; i < purr_list_count(w->Tally.ids); i++) {
        const int32_t *id = purr_list_read(&w->heap, w->Tally.ids, i, sizeof(int32_t));
        if (id) h = PUT_OFF_MIX(h, *id);
    }
    return h;
}

// Targets written by many guns, some gone, some with no Health or no Armor, and a singleton gathered into
static void did(const purr_world *w)
{
    int with_health = 0, with_armor = 0, gone = 0;
    for (int i = 0; i < 48; i++) {
        const purr_entity slot = w->Board.slots.at[i];
        if (!purr_entity_alive(&w->entities, slot)) {
            gone++;
            continue;
        }
        if (purr_has_Health(w, slot)) {
            const Health health = purr_get_Health(w, slot);
            PURR_CHECK(health.hits != 0 && health.value != 1000);
            with_health++;
        }
        if (purr_has_Armor(w, slot)) with_armor++;
    }
    PURR_CHECK(gone == 6 && with_health == 36 && with_armor == 30);
    PURR_CHECK(w->Tally.heat != 0.0f && purr_list_count(w->Tally.ids) != 0);
}

static const put_off_game game = {.word = "putoffreads", .same = same, .left = left, .did = did};

PURR_TEST(world_reads_put_off_on_threads_are_one_threads)
{
    const uint32_t logged = put_off_fakes(&game);
#ifndef PURR_PUT_OFF_IN_ORDER
    // Each of the 3000 guns logs, each tick, at least: Through's Edit, Leech's two statements, Guard's `if`, Pick's
    // `switch`, Drain's run, Twice's, Check's guards, Stop's, Soak's loop, Strike's `if` and Aim's run in Volley,
    // Step's Set twice, Rounds' run twice round its loop and one in its branch, Copies' twice, Sum's sum; and some
    // of them Through's Set, Share's guards, a section of Sections', a list's Add in Sum, and Lender's Edit in Lend.
    // Keep, Bumps and Mixed log nothing: they're in order.
    PURR_CHECK(logged >= (uint32_t)PUT_OFF_TICKS_ON_THREADS * 3000u * 21u);
    PURR_CHECK(logged < (uint32_t)PUT_OFF_TICKS_ON_THREADS * 3000u * 25u);
#else
    (void)logged;
#endif
}

#ifdef PURR_PUT_OFF_THREADS
PURR_TEST(world_reads_put_off_on_the_pool_are_one_threads)
{
    put_off_pool(&game);
}
#endif
