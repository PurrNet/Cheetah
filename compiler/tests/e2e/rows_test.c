// A system's loop over its entities' rows (rows.purr), every way generated code runs it: the world
// must come out bit-identical whether its pages are its own or a snapshot's, whether a chunk goes
// whole or in pieces, and on any thread count. A page no row changed stays the snapshot's, with its hash.

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"

#ifdef PURR_ROWS_THREADS
#include "purr/platform.h"
#endif

#define DT (1.0f / 64.0f)
#define TICKS 24

static purr_world world, kept;

// The world's hash after each tick, with no snapshot and on this thread.
static uint64_t plain[TICKS];
static bool plain_known;

// The two players' input for a tick: their entities are driven by it.
static void drive(purr_world *w, const int tick)
{
    Controls input = {0};
    input.move.x = (float)(tick % 5 - 2) * 0.25f;
    input.jump = tick % 7 == 3;
    purr_world_set_input(w, purr_player_from_index(0), input);
    input.move.x = -input.move.x;
    input.jump = tick % 3 == 1;
    purr_world_set_input(w, purr_player_from_index(1), input);
}

static void tick(const purr_jobs *jobs)
{
    if (jobs) purr_world_tick_on(&world, jobs);
    else purr_world_tick(&world);
}

// The match from its start: each tick's hash. With `keep`, a snapshot of the tick before shares
// the world's pages while each tick runs, as a client's does, and must stay as it was.
static void play(const purr_jobs *jobs, const bool keep, uint64_t *hashes)
{
    purr_world_init(&world, DT);
    for (int t = 0; t < TICKS; t++) {
        drive(&world, t);
        uint64_t before = 0;
        if (keep) {
            purr_world_copy(&kept, &world);
            before = purr_world_hash(&kept);
        }
        tick(jobs);
        hashes[t] = purr_world_hash(&world);
        if (keep) PURR_REQUIRE(purr_world_hash(&kept) == before);
    }
    purr_world_free(&world);
    purr_world_free(&kept);
}

static void know_plain(void)
{
    if (plain_known) return;
    play(NULL, false, plain);
    plain_known = true;
}

static void same_as_plain(const purr_jobs *jobs, const bool keep)
{
    know_plain();
    uint64_t hashes[TICKS];
    play(jobs, keep, hashes);
    for (int t = 0; t < TICKS; t++) {
        if (hashes[t] != plain[t]) printf("    tick %d came out different\n", t);
        PURR_REQUIRE(hashes[t] == plain[t]);
    }
}

// A pool of one thread that says it has eight: the tick takes its threaded path and runs it all
// here. A system's four chunks (three unowned, one the players') are fewer than the threads, so each goes in pieces.
static bool pooled;

static void alone_run(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    pooled = true;
    work(context, 0);
}

static const purr_jobs eight = {.threads = 8, .run = alone_run};

PURR_TEST(rows_are_the_same_on_every_platform)
{
    know_plain();
    // The cases below need entities in three chunks, some of every kind
    purr_world_init(&world, DT);
    for (int t = 0; t < TICKS; t++) {
        drive(&world, t);
        purr_world_tick(&world);
    }
    PURR_CHECK(world.arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull.count == 4990 && world.arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull.chunks ==
        ((4990u + (1u << purr_columns_arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull.shift) - 1u) >>
         purr_columns_arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull.shift));
    PURR_CHECK(world.arch2_Owner_Body_Stats_Label_Cargo_Still_Bulk_Hull.count == 10);
    PURR_CHECK(world.arch1_Spark.count > 100);
    if (purr_world_hash(&world) != UINT64_C(0x73c10f652ab1946d)) printf("    the match ends as 0x%016llx\n", (unsigned long long)purr_world_hash(&world));
    PURR_CHECK(purr_world_hash(&world) == UINT64_C(0x73c10f652ab1946d));
    PURR_CHECK(purr_world_hash(&world) == plain[TICKS - 1]);
    purr_world_free(&world);
}

PURR_TEST(rows_written_apart_come_out_as_in_place)
{
    same_as_plain(NULL, true);
}

PURR_TEST(rows_in_pieces_come_out_as_whole)
{
    pooled = false;
    same_as_plain(&eight, false);
    PURR_CHECK(pooled);
}

PURR_TEST(rows_in_pieces_written_apart_come_out_as_in_place)
{
    same_as_plain(&eight, true);
}

PURR_TEST(rows_on_threads_come_out_as_on_one)
{
#ifdef PURR_ROWS_THREADS
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one thread here: nothing to check\n");
        return;
    }
    same_as_plain(jobs, false);
    same_as_plain(jobs, true);
    printf("    %u threads\n", (unsigned)jobs->threads);
#else
    printf("    built without the platform layer's threads\n");
#endif
}

// Whether the world and its snapshot still share a chunk's column page, with its hash: nothing wrote it or has to rehash it.
static bool shared(const uint32_t chunk, const uint32_t column)
{
    const purr_table *now = &world.arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull, *then = &kept.arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull;
    const uint32_t at = chunk * purr_columns_arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull.count + column;
    return now->pages[at] == then->pages[at] && now->pages[at]->hashed != UINT32_MAX;
}

// Retain the fixture's COW contracts for readonly Stats, apart-written Still,
// sparse-filtered Cargo and Label's observed value/handle lanes. Body's World
// aliases require in-place preparation, so its untouched lanes are not an
// unchanged-page retention promise. Derive chunk membership from actual bytes.
static void minimal_cow(void)
{
    const purr_table *now = &world.arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull;
    const purr_table *then = &kept.arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull;
    const purr_columns *columns = &purr_columns_arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull;
    PURR_REQUIRE(now->count == then->count && now->chunks == then->chunks);
    for (uint32_t chunk = 0; chunk < now->chunks; chunk++) {
        for (uint32_t column = 0; column < columns->count; column++) {
            const uint32_t stats = purr_column_arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull_Stats;
            const uint32_t still = purr_column_arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull_Still;
            const uint32_t cargo = purr_column_arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull_Cargo;
            const uint32_t label = purr_column_arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull_Label;
            const bool observed = (column >= stats && column < stats + sizeof(Stats) / 4u) ||
                (column >= still && column < still + sizeof(Still) / 4u) ||
                (column >= cargo && column < cargo + sizeof(Cargo) / 4u) ||
                column == label || column == label + 2u || column == label + 4u || column == label + 6u;
            if (!observed) continue;
            const uint32_t at = chunk * columns->count + column;
            const size_t bytes = (size_t)purr_table_rows(now, columns->shift, chunk) * columns->sizes[column];
            const bool same = memcmp(purr_page_data(now->pages[at]), purr_page_data(then->pages[at]), bytes) == 0;
            PURR_CHECK((now->pages[at] == then->pages[at]) == same);
            if (same) PURR_CHECK(shared(chunk, column));
        }
    }
}

// A tick with a snapshot sharing every page: which pages are still the snapshot's afterwards.
// Tick 9 is odd, so Rest changes no row.
static void pages_stay(const purr_jobs *jobs)
{
    enum {
        STILL = purr_column_arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull_Still,
        LABEL = purr_column_arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull_Label,
        STATS = purr_column_arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull_Stats,
        BODY = purr_column_arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull_Body,
    };
    purr_world_init(&world, DT);
    for (int t = 0; t < 10; t++) {
        drive(&world, t);
        purr_world_copy(&kept, &world);
        purr_world_hash(&kept); // Every page hashed, as a client's are once it has compared a tick
        tick(jobs);
    }
    // The tick that just ran was tick 9 (Time.tick counts from 0)
    PURR_REQUIRE(world.Time.tick == 10);
    for (uint32_t chunk = 0; chunk < world.arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull.chunks; chunk++) {
        // Stats: only read
        PURR_CHECK(shared(chunk, STATS) && shared(chunk, STATS + 1));
        // Still: taken to change by Rest, which changed no row in an odd tick
        for (uint32_t lane = 0; lane < 7; lane++) PURR_CHECK(shared(chunk, STILL + lane));
        // Body: Move changes every body's position
        PURR_CHECK(!shared(chunk, BODY) && !shared(chunk, BODY + 1));
        // Label: Weigh changes its hits and its weight (lanes 0 and 6: its name and its list are a handle each,
        // two lanes, after 4 bytes of padding)
        PURR_CHECK(!shared(chunk, LABEL) && !shared(chunk, LABEL + 6));
    }
    minimal_cow();
    for (uint32_t row = 0; row < world.arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull.count; row++) {
        const Cargo now = PURR_AT(&world, arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull, Cargo, row);
        const Cargo then = PURR_AT(&kept, arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull, Cargo, row);
        const Body body = PURR_AT(&world, arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull, Body, row);
        const Stats stats = PURR_AT(&world, arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull, Stats, row);
        const bool frozen = purr_has_Frozen(&world, PURR_ENTITY_AT(&world, arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull, row));
        PURR_REQUIRE(frozen == (row < 2048 || (row >= 4096 && row % 3 == 0)));
        if (frozen) PURR_REQUIRE(memcmp(&now, &then, sizeof now) == 0);
        else {
            PURR_REQUIRE(now.moves == then.moves + 1);
            PURR_REQUIRE(now.at.x == then.at.x + body.velocity.x * 0.5f);
            PURR_REQUIRE(now.at.y == then.at.y + body.velocity.y * 0.5f);
            PURR_REQUIRE(now.at.z == then.at.z + body.velocity.z * 0.5f);
            PURR_REQUIRE(now.size.x == then.size.y && now.size.y == then.size.x + stats.mass);
        }
    }
    // An even tick: Rest changes the rows of one kind in nine, so the lanes
    // it changed are the world's own now, and the ones it didn't still aren't
    drive(&world, 10);
    purr_world_copy(&kept, &world);
    purr_world_hash(&kept);
    tick(jobs);
    for (uint32_t chunk = 0; chunk < world.arch0_Body_Stats_Label_Cargo_Still_Bulk_Hull.chunks; chunk++) {
        PURR_CHECK(shared(chunk, STILL) && shared(chunk, STILL + 1) && shared(chunk, STILL + 2)); // Where it's at
        PURR_CHECK(shared(chunk, STILL + 3) && shared(chunk, STILL + 4) && shared(chunk, STILL + 5)); // Where it was: the same since tick 0
        PURR_CHECK(!shared(chunk, STILL + 6)); // Its count
    }
    minimal_cow();
    purr_world_free(&world);
    purr_world_free(&kept);
}

PURR_TEST(rows_leave_the_pages_they_change_nothing_of)
{
    pages_stay(NULL);
}

PURR_TEST(rows_in_pieces_leave_the_pages_they_change_nothing_of)
{
    pages_stay(&eight);
}
