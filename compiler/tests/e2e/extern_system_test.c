// Systems written in C (extern_system.purr, extern_system_c.c): what they
// read and write of the match, what they leave shared with its snapshots, and
// that a tick on threads, with chunks in pieces, comes out as on one.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#include "entity_order_test.h"

#ifdef PURR_EXTERN_SYSTEM_THREADS
#include "purr/platform.h"
#endif

#define DT (1.0f / 60.0f)

// Main is in slot 0, then what its Setup spawns, in order
enum { PLAIN = 1, HEAVY = 5001, FROZEN = 5301, BADGED = 5341, DOTTED = 5441, WHEELS = 5451 };

// extern_system_c.c
extern int xs_spin_least;
extern int xs_spin_most;
extern int xs_spin_calls;

static purr_world world;
static purr_world many;
static purr_world kept;

static purr_entity in_slot(const purr_world *w, const uint32_t slot)
{
    return purr_entity_in_slot(&w->entities, slot);
}

typedef struct canonical_runs { int calls, least, most; } canonical_runs;

static canonical_runs expected_runs(const purr_world *w, const bool wheels)
{
    const purr_columns *columns[] = {&purr_columns_arch0_Place_Speed, &purr_columns_arch1_Place_Speed_Heavy,
        &purr_columns_arch2_Place_Speed_Frozen, &purr_columns_arch3_Place_Speed_Badge,
        &purr_columns_arch4_Place_Dots, &purr_columns_arch5_Wheel};
    entity_order_value *keys = malloc((size_t)w->entities.next_unused * sizeof *keys);
    PURR_CHECK(keys != NULL);
    if (!keys) return (canonical_runs){0};
    uint32_t count = 0;
    for (uint32_t slot = 0; slot < w->entities.next_unused; slot++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, slot);
        if (wheels ? purr_has_Wheel(w, e) : purr_has_Place(w, e)) keys[count++] = (entity_order_value){e, 0};
    }
    qsort(keys, count, sizeof *keys, entity_order_compare);
    canonical_runs result = {0};
    for (uint32_t at = 0; at < count;) {
        const purr_location first = purr_entity_location(&w->entities, keys[at].key);
        const uint32_t shift = columns[first.archetype]->shift;
        uint32_t end = at + 1;
        while (end < count) {
            const purr_location next = purr_entity_location(&w->entities, keys[end].key);
            if (next.archetype != first.archetype || next.row != first.row + end - at ||
                (next.row >> shift) != (first.row >> shift)) break;
            end++;
        }
        const int n = (int)(end - at);
        result.calls++;
        if (!result.least || n < result.least) result.least = n;
        if (n > result.most) result.most = n;
        at = end;
    }
    free(keys);
    return result;
}

PURR_TEST(extern_systems_read_and_write_their_rows)
{
    enum { TICKS = 10 };
    purr_world_init(&world, DT);
    for (int t = 0; t < TICKS; t++) purr_world_tick(&world);

    // Arrays: each place moved by its speed, in the second chunk as in the first
    for (int i = 0; i < 5000; i += 617) {
        float x = (float)i;
        float y = (float)(2 * i);
        for (int t = 0; t < TICKS; t++) {
            x += 1.0f * DT;
            y += 0.5f * DT;
        }
        const Place place = purr_get_Place(&world, in_slot(&world, (uint32_t)(PLAIN + i)));
        PURR_CHECK(place.at.x == x && place.at.y == y && place.id == i);
    }
    // A filter by a tag, and a singleton to read: the heavy ones' speeds fell, after they moved
    for (int i = 0; i < 300; i += 37) {
        float y = (float)-i;
        float fall = 1.0f;
        for (int t = 0; t < TICKS; t++) {
            y += fall * DT;
            fall += -2.0f;
        }
        const purr_entity e = in_slot(&world, (uint32_t)(HEAVY + i));
        PURR_CHECK(purr_get_Place(&world, e).at.y == y && purr_get_Place(&world, e).at.x == (float)i);
        PURR_CHECK(purr_get_Speed(&world, e).by.y == fall && purr_get_Speed(&world, e).by.x == 0.0f);
    }
    // `without Frozen`: left where they were
    for (int i = 0; i < 40; i++) {
        const Place place = purr_get_Place(&world, in_slot(&world, (uint32_t)(FROZEN + i)));
        PURR_CHECK(place.at.x == (float)-i && place.at.y == (float)i && place.id == 20000 + i);
    }
    // A row at a time: a long, the row's entity and a bool
    for (int i = 0; i < 100; i++) {
        const purr_entity e = in_slot(&world, (uint32_t)(BADGED + i));
        const Badge badge = purr_get_Badge(&world, e);
        PURR_CHECK(badge.serial == INT64_C(1000000000000) + i + (int64_t)TICKS * (30000 + i));
        PURR_CHECK(purr_entity_equal(badge.me, e) && badge.lit == (TICKS % 2 == 1));
    }
    // ...and a component of three bytes
    for (int i = 0; i < 10; i++) {
        const Dots dots = purr_get_Dots(&world, in_slot(&world, (uint32_t)(DOTTED + i)));
        PURR_CHECK(dots.a == i + TICKS && dots.b == 2 && dots.c == i + TICKS + 2);
    }
    // Rows it only reads, in the order a system written in Purr goes through
    // them: a call for each contiguous physical run in canonical full-key order.
    const canonical_runs counted = expected_runs(&world, false);
    PURR_CHECK(world.Tally.runs == counted.calls * TICKS && world.Tally.rows == 5450 * TICKS);
    PURR_CHECK(world.Tally.order == world.Tally.orderInPurr && world.Tally.order != 0);
    PURR_CHECK(world.Tally.bonus == 5);
    // Once a tick, with no rows
    PURR_CHECK(world.Tally.once == TICKS && world.Tally.onceRows == 0 && world.Tally.tick == TICKS - 1);
    // Filters alone: entities, and no components
    PURR_CHECK(world.Tally.wheels == 4096 * TICKS);
    // [Before] and [After] against systems written in Purr
    PURR_CHECK(world.Order.seen == 4 * TICKS);
    PURR_CHECK(world.Order.zero == 4 * TICKS - 3 && world.Order.first == 4 * TICKS - 2);
    PURR_CHECK(world.Order.inC == 4 * TICKS - 1 && world.Order.last == 4 * TICKS);
    purr_world_free(&world);
}

// Whether the world and a snapshot still share the page of a chunk's column.
static bool shares(const purr_table *now, const purr_table *then, const purr_columns *c, const uint32_t chunk, const uint32_t column)
{
    return now->pages[chunk * c->count + column] == then->pages[chunk * c->count + column];
}

// ...and its hash is the one it had: nothing asked to write it.
static bool hashed(const purr_table *t, const purr_columns *c, const uint32_t chunk, const uint32_t column)
{
    return t->pages[chunk * c->count + column]->hashed != UINT32_MAX;
}

// A client keeps a snapshot of every tick, which shares the world's pages:
// what C doesn't write stays shared, lane by lane.
PURR_TEST(extern_systems_leave_what_they_dont_write_shared)
{
    purr_world_init(&world, DT);
    for (int t = 0; t < 3; t++) purr_world_tick(&world);
    purr_world_copy(&kept, &world);
    const uint64_t before = purr_world_hash(&kept); // Every page is hashed now
    purr_world_tick(&world);

    // Idle asked for arrays to write and wrote what was there: every lane is the snapshot's again, its hash good
    const purr_columns *frozen = &purr_columns_arch2_Place_Speed_Frozen;
    for (uint32_t k = 0; k < frozen->count; k++) {
        PURR_CHECK(shares(&world.arch2_Place_Speed_Frozen, &kept.arch2_Place_Speed_Frozen, frozen, 0, k));
        PURR_CHECK(hashed(&world.arch2_Place_Speed_Frozen, frozen, 0, k));
    }
    // Move wrote x and y: those lanes are the world's own in every chunk, and
    // the id beside them, in the same component, is still shared, as the speeds are
    const purr_columns *plain = &purr_columns_arch0_Place_Speed;
    const uint32_t place = purr_column_arch0_Place_Speed_Place;
    const uint32_t speed = purr_column_arch0_Place_Speed_Speed;
    const uint32_t capacity = 1u << plain->shift;
    PURR_CHECK(world.arch0_Place_Speed.chunks == (5000u + capacity - 1u) / capacity);
    for (uint32_t chunk = 0; chunk < world.arch0_Place_Speed.chunks; chunk++) {
        PURR_CHECK(!shares(&world.arch0_Place_Speed, &kept.arch0_Place_Speed, plain, chunk, place));
        PURR_CHECK(!shares(&world.arch0_Place_Speed, &kept.arch0_Place_Speed, plain, chunk, place + 1));
        PURR_CHECK(shares(&world.arch0_Place_Speed, &kept.arch0_Place_Speed, plain, chunk, place + 2));
        PURR_CHECK(hashed(&world.arch0_Place_Speed, plain, chunk, place + 2));
        PURR_CHECK(shares(&world.arch0_Place_Speed, &kept.arch0_Place_Speed, plain, chunk, speed));
        PURR_CHECK(shares(&world.arch0_Place_Speed, &kept.arch0_Place_Speed, plain, chunk, speed + 1));
        PURR_CHECK(shares(&world.arch0_Place_Speed, &kept.arch0_Place_Speed, plain, chunk, 0)); // Its entities
    }
    // Weigh wrote one field of the heavy ones' speeds
    const purr_columns *heavy = &purr_columns_arch1_Place_Speed_Heavy;
    PURR_CHECK(shares(&world.arch1_Place_Speed_Heavy, &kept.arch1_Place_Speed_Heavy, heavy, 0, purr_column_arch1_Place_Speed_Heavy_Speed));
    PURR_CHECK(!shares(&world.arch1_Place_Speed_Heavy, &kept.arch1_Place_Speed_Heavy, heavy, 0, purr_column_arch1_Place_Speed_Heavy_Speed + 1));
    // Stamp put each row back whole: the lanes that came out the same are
    // shared (the serial's high half, the entity it set three ticks ago), and
    // the ones that changed aren't (the serial's low half, the bool's)
    const purr_columns *badged = &purr_columns_arch3_Place_Speed_Badge;
    const uint32_t badge = purr_column_arch3_Place_Speed_Badge_Badge;
    const uint32_t serial = (uint32_t)offsetof(Badge, serial) / 4u;
    const uint32_t lit = (uint32_t)offsetof(Badge, lit) / 4u;
    for (uint32_t lane = 0; lane < sizeof(Badge) / 4u; lane++) {
        const bool changed = lane == serial || lane == lit;
        PURR_CHECK(shares(&world.arch3_Place_Speed_Badge, &kept.arch3_Place_Speed_Badge,
                          badged, 0, badge + lane) == !changed);
    }
    PURR_CHECK(purr_world_hash(&kept) == before && purr_world_hash(&world) != before);
    float x = 0.0f;
    for (int t = 0; t < 3; t++) x += 1.0f * DT;
    PURR_CHECK(purr_get_Place(&kept, in_slot(&kept, PLAIN)).at.x == x);
    PURR_CHECK(purr_get_Place(&world, in_slot(&world, PLAIN)).at.x == x + 1.0f * DT);
    purr_world_free(&world);
    purr_world_free(&kept);
}

// A pool of one thread that says it has four: the tick takes the path it
// takes on threads, with its chunks in pieces, and runs it all here, in order.
static void alone_run(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    work(context, 0);
}

// A tick on `jobs` against one on this thread, tick by tick, each with a
// snapshot of the tick before sharing its pages, as a client's does.
static void compare(const purr_jobs *jobs, const int ticks)
{
    purr_world_init(&world, DT);
    purr_world_init(&many, DT);
    for (int t = 0; t < ticks; t++) {
        purr_world_copy(&kept, &many);
        const uint64_t before = purr_world_hash(&kept);
        purr_world_tick(&world);
        xs_spin_least = xs_spin_most = xs_spin_calls = 0;
        purr_world_tick_on(&many, jobs);
        if (purr_world_hash(&world) != purr_world_hash(&many)) printf("    tick %d came out different\n", t);
        PURR_REQUIRE(purr_world_hash(&world) == purr_world_hash(&many));
        PURR_REQUIRE(purr_world_hash(&kept) == before); // Its pages stayed as they were
        // Trusted C observes canonical runs even on a pool. Every run is
        // contiguous within its actual chunk, and every Wheel is visited once.
        const canonical_runs spun = expected_runs(&many, true);
        PURR_REQUIRE(xs_spin_calls == spun.calls && xs_spin_least == spun.least && xs_spin_most == spun.most);
    }
    const Wheel wheel = purr_get_Wheel(&many, in_slot(&many, WHEELS + 3000));
    float angle = 3000.0f * 0.25f;
    float turns = 0.0f;
    for (int t = 0; t < ticks; t++) {
        angle += 0.125f * (float)(3000 % 7);
        if (angle >= 16.0f) {
            angle -= 16.0f;
            turns += 1.0f;
        }
    }
    PURR_CHECK(wheel.angle == angle && wheel.turns == turns && wheel.id == 3000);
    PURR_CHECK(many.Tally.order == many.Tally.orderInPurr && many.Tally.rows == 5450 * ticks);
    PURR_CHECK(many.Load.spun == 0); // What made the tick worth threads never ran
    purr_world_free(&world);
    purr_world_free(&many);
    purr_world_free(&kept);
}

PURR_TEST(extern_systems_in_pieces_come_out_as_whole)
{
    const purr_jobs four = {.threads = 4, .run = alone_run};
    compare(&four, 12);
}

#ifdef PURR_EXTERN_SYSTEM_THREADS
PURR_TEST(extern_systems_on_threads_come_out_as_on_one)
{
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one core: nothing to compare\n");
        return;
    }
    compare(jobs, 60);
    printf("    %u threads\n", (unsigned)jobs->threads);
}
#endif

// A world that went as bytes goes on as the one it was: C keeps nothing of
// its own between ticks.
PURR_TEST(extern_systems_go_on_from_a_packed_world)
{
    purr_world_init(&world, DT);
    for (int t = 0; t < 5; t++) purr_world_tick(&world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(purr_world_pack(&world, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&many, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&many) == purr_world_hash(&world));
    for (int t = 0; t < 5; t++) {
        purr_world_tick(&world);
        purr_world_tick(&many);
        PURR_REQUIRE(purr_world_hash(&many) == purr_world_hash(&world));
    }
    PURR_CHECK(many.Tally.once == 10 && purr_get_Badge(&many, in_slot(&many, BADGED)).serial == INT64_C(1000000300000));
    purr_world_free(&world);
    purr_world_free(&many);
}
