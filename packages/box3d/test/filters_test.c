// Filters as ApplyFilters keeps them (filters.purr): a tick in which no filter changed and no shape was made reads
// no filter's row; a filter the game writes before the step is Box3D's in the same tick, and the filter of a shape
// made again is its entity's in the tick it's made, reading that entity's row alone; and a match set back to a
// snapshot, of a tick that wrote a filter after the step among them, has the filters its components say from its
// first tick, the same hashes tick by tick as the match it was taken from, with what ApplyFilters kept or without.
// Native and web pin the same hashes.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "filters.h"
#include "purr_test.h"

// bridge.c
void b3t_check(bool on, bool whenever);
void b3t_forget(void);
void b3t_keep(bool on);
int64_t b3t_filter_rows(void);
int32_t b3t_body_filters(int64_t id, int64_t *out, int32_t room);

// The ticks filters_snapshot_replay hashes, from the 4th
#define FILTERS_HASH UINT64_C(0xa46f32595897a04c)

static void start(purr_world *w)
{
    b3t_check(true, true);
    b3t_forget();
    b3t_keep(true);
    purr_world_init(w, 1.0f / 60.0f);
}

// Each tick hashed, as a match's is: rows nothing wrote since are said to be so (purr_rows_same), which is what
// ApplyFilters keeps a run by
static void ticks(purr_world *w, const int count)
{
    for (int i = 0; i < count; i++) {
        purr_world_tick(w);
        (void)purr_world_hash(w);
    }
}

static void tick_to(purr_world *w, const int tick)
{
    while (w->Filters.tick < tick) ticks(w, 1);
}

// The filter of the shape of `e`'s body whose category is `category`, as C's world has it after the last tick:
// its mask and its group, false where the body has no such shape
static bool filter_of(purr_world *w, const purr_entity e, const int64_t category, int64_t *mask, int64_t *group)
{
    int64_t got[3 * 8];
    const int32_t count = b3t_body_filters(purr_get_Box3D_Body(w, e).id, got, 8);
    for (int32_t i = 0; i < count && i < 8; i++) {
        if (got[3 * i] != category) continue;
        *mask = got[3 * i + 1];
        *group = got[3 * i + 2];
        return true;
    }
    return false;
}

static bool filtered(purr_world *w, const purr_entity e, const int64_t category, const int64_t mask, const int64_t group)
{
    int64_t m = 0, g = 0;
    const bool found = filter_of(w, e, category, &m, &g);
    if (!found || m != mask || g != group)
        printf("    entity %llu: category %lld has mask %lld and group %lld (%s), not %lld and %lld\n",
               (unsigned long long)e.lineage, (long long)category, (long long)m, (long long)g, found ? "found" : "no such shape",
               (long long)mask, (long long)group);
    return found && m == mask && g == group;
}

// The scenery and the bodies read once, as their shapes are made; then, while the bodies fall and land, no row
PURR_TEST(box3d_filters_at_rest_read_no_row)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 5);
    const int64_t first = b3t_filter_rows();
    PURR_CHECK(filtered(&w, w.Filters.floor, 2, -1, 0) && filtered(&w, w.Filters.resting, 4, 2, 0));
    PURR_CHECK(filtered(&w, w.Filters.parted, 16, 2, 0) && filtered(&w, w.Filters.parted, -1, -1, 0));
    tick_to(&w, 35);
    printf("    %lld rows read by tick 5, %lld more in the 30 ticks after\n", (long long)first, (long long)(b3t_filter_rows() - first));
    PURR_CHECK(first >= 111); // Every filter, once: 111 entities have one
    PURR_CHECK(b3t_filter_rows() == first);
    PURR_CHECK(purr_get_Box3D_Body(&w, w.Filters.resting).position.y < 0.3f); // Landed on the floor meanwhile
    // ...and with nothing kept, every row every tick, as before
    b3t_keep(false);
    const int64_t kept = b3t_filter_rows();
    ticks(&w, 1);
    PURR_CHECK(b3t_filter_rows() - kept >= 111);
    b3t_keep(true);
    purr_world_free(&w);
}

// A mask written before the step, a shape made a sensor and back, and a part's shape made again: each the filter
// its entity's component says in the tick it happens, the last three reading their own entity's row and no other
PURR_TEST(box3d_filters_changed_in_a_tick)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 39);
    int64_t read = b3t_filter_rows();
    tick_to(&w, 40);
    printf("    the tick that wrote a mask read %lld rows\n", (long long)(b3t_filter_rows() - read));
    PURR_CHECK(filtered(&w, w.Filters.dropped, 4, 1, 0) && filtered(&w, w.Filters.resting, 4, 2, 0));
    PURR_CHECK(b3t_filter_rows() - read >= 1 && b3t_filter_rows() - read <= 4); // Its run: the balls with nothing else on them

    tick_to(&w, 49);
    read = b3t_filter_rows();
    tick_to(&w, 50);
    PURR_CHECK(filtered(&w, w.Filters.flipped, 8, 2, -1)); // A sensor's group is -1: sensors never meet
    PURR_CHECK(b3t_filter_rows() - read == 1);
    tick_to(&w, 59);
    read = b3t_filter_rows();
    tick_to(&w, 60);
    PURR_CHECK(filtered(&w, w.Filters.flipped, 8, 2, 3));
    PURR_CHECK(b3t_filter_rows() - read == 1);

    // A part's box grown is the same shape, with its filter: no row; made a sensor, another, with the part's
    tick_to(&w, 69);
    read = b3t_filter_rows();
    tick_to(&w, 70);
    PURR_CHECK(filtered(&w, w.Filters.parted, 16, 2, 0) && filtered(&w, w.Filters.parted, -1, -1, 0));
    PURR_CHECK(b3t_filter_rows() == read);
    tick_to(&w, 74);
    read = b3t_filter_rows();
    tick_to(&w, 75);
    PURR_CHECK(filtered(&w, w.Filters.parted, 16, 2, -1) && filtered(&w, w.Filters.parted, -1, -1, 0));
    PURR_CHECK(b3t_filter_rows() - read == 1);

    // A filter taken away is no longer its shape's (FilterColliders); one given is
    tick_to(&w, 81); // Taken away at the end of tick 80, as every change of an entity's components is
    int64_t mask = 0, group = 0;
    PURR_CHECK(!filter_of(&w, w.Filters.unfiltered, 64, &mask, &group));
    tick_to(&w, 91);
    PURR_CHECK(filtered(&w, w.Filters.unfiltered, 128, 2, 0));

    // The ball whose mask no longer has the floor's category went through it; the one beside it rests
    tick_to(&w, 100);
    printf("    at tick 100 the dropped ball is at %.3f, the resting one at %.3f\n",
           (double)purr_get_Box3D_Body(&w, w.Filters.dropped).position.y, (double)purr_get_Box3D_Body(&w, w.Filters.resting).position.y);
    PURR_CHECK(purr_get_Box3D_Body(&w, w.Filters.dropped).position.y < -2.0f);
    PURR_CHECK(purr_get_Box3D_Body(&w, w.Filters.resting).position.y > 0.2f);
    purr_world_free(&w);
}

// A sensor hears of the ball in it, not of an unheard one, nor does an unheard sensor hear of either. An unheard ball
// still lies on the floor. Heard from a tick on, it enters the sensor it lies in, and unheard again it leaves it
PURR_TEST(box3d_filters_unheard)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 94);
    PURR_CHECK(w.Filters.entered.x == 1 && w.Filters.left.x == 0 && w.Filters.entered.y == 0 && w.Filters.left.y == 0);
    PURR_CHECK(purr_get_Box3D_Body(&w, w.Filters.unheard).position.y > 0.2f);
    tick_to(&w, 104);
    PURR_CHECK(w.Filters.entered.x == 1 && w.Filters.entered.y == 1 && w.Filters.left.y == 0);
    tick_to(&w, 114);
    PURR_CHECK(w.Filters.entered.x == 1 && w.Filters.entered.y == 1 && w.Filters.left.x == 0 && w.Filters.left.y == 1);
    PURR_CHECK(w.Filters.others == 0);
    PURR_CHECK(purr_get_Box3D_Body(&w, w.Filters.unheard).position.y > 0.2f);
    purr_world_free(&w);
}

// The same ticks from a snapshot: the same hashes, with what ApplyFilters kept and without. The snapshot of tick
// 45 has the late ball's mask written after the step, which Box3D doesn't have yet, and its rows at the version
// the match went on to keep: played from it, the next tick has that mask, as the first time.
PURR_TEST(box3d_filters_snapshot_replay)
{
    enum { TICKS = 120, LATE = 45 - 4 }; // From the 4th tick
    static uint64_t went[TICKS];
    purr_world w = {0}, saved = {0}, late = {0};
    start(&w);
    ticks(&w, 3);
    purr_world_copy(&saved, &w);
    uint64_t sequence = 0;
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
        sequence = purr_hash_more(sequence, &went[i], sizeof went[i]);
        if (i == LATE) purr_world_copy(&late, &w);
    }
    printf("    the filters' %d ticks hash to %016llx\n", TICKS, (unsigned long long)sequence);
    PURR_CHECK(sequence == FILTERS_HASH);
    PURR_CHECK(purr_get_Box3D_Body(&w, w.Filters.late).position.y < -2.0f);
    for (int round = 0; round < 3; round++) {
        b3t_keep(round != 1);
        purr_world b = {0};
        purr_world_copy(&b, round == 0 ? &late : &saved);
        for (int i = round == 0 ? LATE + 1 : 0; i < TICKS; i++) {
            purr_world_tick(&b);
            if (i == LATE + 1) PURR_CHECK(filtered(&b, b.Filters.late, 4, 1, 0));
            if (purr_world_hash(&b) != went[i]) printf("    round %d: tick %d came out different\n", round, i);
            PURR_REQUIRE(purr_world_hash(&b) == went[i]);
        }
        purr_world_free(&b);
    }
    b3t_keep(true);
    purr_world_free(&late);
    purr_world_free(&saved);
    purr_world_free(&w);
}
