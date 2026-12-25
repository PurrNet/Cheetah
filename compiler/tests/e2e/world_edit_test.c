#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

#ifdef PURR_EDIT_THREADS
#include "purr/platform.h"
#endif

enum { PARTIES = 3000 };

static purr_world world, shared, kept, replay;

static purr_entity party_at(purr_world *w, const int i)
{
    purr_text_use(&w->heap, NULL);
    return *(const purr_entity *)purr_list_at(w->Roster.parties, i, sizeof(purr_entity));
}

static purr_entity twin_at(purr_world *w, const int i)
{
    purr_text_use(&w->heap, NULL);
    return *(const purr_entity *)purr_list_at(w->Roster.twins, i, sizeof(purr_entity));
}

static int32_t element(purr_world *w, const purr_list list, const int i)
{
    purr_text_use(&w->heap, NULL);
    return *(const int32_t *)purr_list_at(list, i, sizeof(int32_t));
}

static bool skipped(const int i) { return i < 2048 && i % 2 != 0; }

// A world wired into its ring (Wire), in `mode` from then on
static void start(purr_world *w, const Mode mode)
{
    purr_world_init(w, 1.0f);
    w->Settings.mode = Mode_None;
    purr_world_tick(w);
    w->Settings.mode = mode;
}

// Each party is its twin, which the same code changed with Get and Set: Edit is what they did, in place
static void check_ring(purr_world *w, const int ticks)
{
    for (int i = 0; i < PARTIES; i++) {
        const purr_entity e = party_at(w, i);
        const Party party = purr_get_Party(w, e);
        const Twin twin = purr_get_Twin(w, twin_at(w, i));
        PURR_REQUIRE(party.index == i && twin.index == i);
        PURR_REQUIRE(party.gold == twin.gold && party.given == twin.given);
        PURR_REQUIRE(party.given == (skipped(i) ? 0 : ticks));
        PURR_REQUIRE(purr_list_count(party.log) == purr_list_count(twin.log));
        for (int k = 0; k < (int)purr_list_count(party.log); k++) PURR_REQUIRE(element(w, party.log, k) == element(w, twin.log, k));
        PURR_REQUIRE(strcmp(purr_str_c(purr_text_read(&w->heap, party.name)), purr_str_c(purr_text_read(&w->heap, twin.name))) == 0);
        // Self() on the Edit's component is the entity it edits
        if (party.gold > 0) PURR_REQUIRE(purr_entity_equal(party.self, e));
    }
}

PURR_TEST(world_edit_matches_get_and_set_across_rows_snapshots_and_replay)
{
    start(&world, Mode_Ring);
    start(&shared, Mode_Ring);
    PURR_REQUIRE(purr_world_hash(&world) == purr_world_hash(&shared));
    for (int tick = 0; tick < 4; tick++) {
        purr_world_copy(&kept, &shared);
        const uint64_t before = purr_world_hash(&kept);
        purr_world_tick(&world);
        purr_world_tick(&shared);
        check_ring(&world, tick + 1);
        check_ring(&shared, tick + 1);
        PURR_REQUIRE(purr_world_hash(&world) == purr_world_hash(&shared));
        PURR_REQUIRE(purr_world_hash(&kept) == before); // Written apart from the snapshot it shared pages with
        PURR_REQUIRE(purr_scratch_mark() == 0);
    }
    // A rollback: the kept tick run again gives the same world
    purr_world_copy(&replay, &kept);
    purr_world_tick(&replay);
    PURR_REQUIRE(purr_world_hash(&replay) == purr_world_hash(&world));
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    purr_world_pack(&world, bytes, size);
    purr_world_free(&replay);
    PURR_REQUIRE(purr_world_unpack(&replay, bytes, size));
    free(bytes);
    PURR_REQUIRE(purr_world_hash(&replay) == purr_world_hash(&world));
    purr_world_tick(&replay);
    purr_world_tick(&world);
    PURR_REQUIRE(purr_world_hash(&replay) == purr_world_hash(&world));
    check_ring(&replay, 5);
    purr_world_free(&world);
    purr_world_free(&shared);
    purr_world_free(&kept);
    purr_world_free(&replay);
}

PURR_TEST(world_edit_puts_changes_back_on_continue_break_and_return_and_skips_missing_entities)
{
    start(&world, Mode_Exits);
    purr_world_tick(&world);
    for (int i = 0; i < PARTIES; i++) {
        const int32_t gold = purr_get_Party(&world, party_at(&world, i)).gold;
        const int32_t want = i > 7 ? 0 : i % 3 == 0 ? 1 : i == 7 ? 11 : 111;
        PURR_REQUIRE(gold == want + (i == 1 ? 1000 : 0));
    }
    PURR_CHECK(world.Results.bumped == 1111); // The value `return` read, put back before it left
    PURR_CHECK(world.Results.ran == 0 && world.Results.failures == 0);
    PURR_CHECK(!purr_has_Party(&world, world.Roster.gone) && !purr_has_Party(&world, world.Roster.lonely));
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&world);
}

static bool text_is(purr_world *w, const purr_text text, const char *want)
{
    return strcmp(purr_str_c(purr_text_read(&w->heap, text)), want) == 0;
}

static const char *const early_name = "a name long enough that it needs a block of the heap of its own";

// The task's early Edit, as its return out of the block left it
static void check_early(purr_world *w)
{
    const Party early = purr_get_Party(w, party_at(w, 5));
    PURR_REQUIRE(early.gold == 1 && purr_list_count(early.log) == 3000);
    for (int k = 0; k < 3000; k += 499) PURR_REQUIRE(element(w, early.log, k) == k);
    PURR_REQUIRE(text_is(w, early.name, early_name));
}

PURR_TEST(world_edit_puts_changes_back_on_try_fail_and_a_tasks_return)
{
    start(&world, Mode_Leaving);
    purr_world_tick(&world); // Spend and Refuse fail out of their blocks; Leave's tasks start
    world.Settings.mode = Mode_None;
    // A try that passed its error on, and a fail: what the block changed before is on the entity
    const Party spent = purr_get_Party(&world, party_at(&world, 9));
    PURR_CHECK(spent.gold == 2000 && world.Results.spent == -1);
    PURR_CHECK(text_is(&world, spent.name, "spent, and long enough to need a block of the heap of its own"));
    const Party refused = purr_get_Party(&world, party_at(&world, 10));
    PURR_CHECK(refused.gold == 5 && world.Results.refused == -1);
    PURR_CHECK(purr_list_count(refused.log) == 1 && element(&world, refused.log, 0) == 5);
    // A task's return out of the block before its first wait, and one waiting to
    check_early(&world);
    PURR_CHECK(purr_get_Party(&world, party_at(&world, 6)).gold == 0);
    purr_world_copy(&kept, &world);
    purr_world_tick(&world); // LeaveLate goes on, and returns out of its block
    const Party late = purr_get_Party(&world, party_at(&world, 6));
    PURR_CHECK(late.gold == 1 && purr_list_count(late.log) == 1 && element(&world, late.log, 0) == 6);
    PURR_CHECK(text_is(&world, late.name, "late"));
    check_early(&world); // Its blocks are its own still, with others made since
    purr_world_copy(&replay, &kept);
    purr_world_tick(&replay);
    PURR_CHECK(purr_world_hash(&replay) == purr_world_hash(&world));
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&world);
    purr_world_free(&kept);
    purr_world_free(&replay);
}

PURR_TEST(world_edit_listed_with_commas_of_two_entities_and_of_one_twice)
{
    start(&world, Mode_Stacked);
    for (int tick = 1; tick <= 3; tick++) {
        purr_world_copy(&kept, &world);
        const uint64_t before = purr_world_hash(&kept);
        purr_world_tick(&world);
        // Each tick: 100 in; 7 moved across; 5 from it to itself, which is one component, so both changes land;
        // and a move it's too poor for, which returns out of the block with only the counts changed
        const Party from = purr_get_Party(&world, party_at(&world, 11));
        const Party to = purr_get_Party(&world, party_at(&world, 12));
        PURR_REQUIRE(from.gold == 93 * tick && to.gold == 7 * tick);
        PURR_REQUIRE(from.given == 4 * tick && to.given == 2 * tick);
        PURR_REQUIRE((int)purr_list_count(from.log) == 3 * tick && (int)purr_list_count(to.log) == tick);
        for (int k = 0; k < tick; k++) {
            PURR_REQUIRE(element(&world, from.log, 3 * k) == -7);
            PURR_REQUIRE(element(&world, from.log, 3 * k + 1) == -5 && element(&world, from.log, 3 * k + 2) == 5);
            PURR_REQUIRE(element(&world, to.log, k) == 7);
        }
        PURR_REQUIRE(purr_world_hash(&kept) == before && purr_scratch_mark() == 0);
    }
    purr_world_copy(&replay, &kept);
    purr_world_tick(&replay);
    PURR_CHECK(purr_world_hash(&replay) == purr_world_hash(&world));
    purr_world_free(&world);
    purr_world_free(&kept);
    purr_world_free(&replay);
}

PURR_TEST(world_edit_of_its_own_entity_beside_a_read_only_parameter)
{
    start(&world, Mode_Own);
    for (int tick = 1; tick <= 3; tick++) {
        purr_world_copy(&kept, &world);
        const uint64_t before = purr_world_hash(&kept);
        purr_world_tick(&world);
        PURR_REQUIRE(world.Results.failures == 0); // The parameter kept its value; Get read the stored one
        char want[32];
        snprintf(want, sizeof want, "settled at %d", 3 * tick);
        for (int i = 0; i < PARTIES; i++) {
            const Party party = purr_get_Party(&world, party_at(&world, i));
            PURR_REQUIRE(party.gold == 3 * tick && (int)purr_list_count(party.log) == tick);
            for (int k = 0; k < tick; k++) PURR_REQUIRE(element(&world, party.log, k) == 3 * k);
            PURR_REQUIRE(text_is(&world, party.name, want));
        }
        PURR_REQUIRE(purr_world_hash(&kept) == before && purr_scratch_mark() == 0);
    }
    purr_world_copy(&replay, &kept);
    purr_world_tick(&replay);
    PURR_CHECK(purr_world_hash(&replay) == purr_world_hash(&world));
    purr_world_free(&world);
    purr_world_free(&kept);
    purr_world_free(&replay);
}

PURR_TEST(world_edit_of_the_codes_own_binding_and_of_one_entity_twice)
{
    start(&world, Mode_Alias);
    static int32_t gold[PARTIES], logs[PARTIES];
    memset(gold, 0, sizeof gold);
    memset(logs, 0, sizeof logs);
    for (int tick = 1; tick <= 3; tick++) {
        purr_world_copy(&kept, &world);
        const uint64_t before = purr_world_hash(&kept);
        purr_world_tick(&world);
        for (int i = 0; i < PARTIES; i++) {
            if (skipped(i)) continue;
            gold[i] += 111; // Its own: 10, then 1 through Pay's Edit of this entity, then 100
            const int next = (i * 7 + 1) % PARTIES;
            gold[next] += 7; // Its next's, through two Edits of that one entity
            logs[next] += 2;
        }
        for (int i = 0; i < PARTIES; i++) {
            const Party party = purr_get_Party(&world, party_at(&world, i));
            PURR_REQUIRE(party.gold == gold[i]);
            PURR_REQUIRE((int32_t)purr_list_count(party.log) == logs[i]);
            for (int k = 0; k + 1 < logs[i]; k += 2) {
                PURR_REQUIRE(element(&world, party.log, k) == 7 && element(&world, party.log, k + 1) == k + 1);
            }
        }
        PURR_REQUIRE(purr_world_hash(&kept) == before);
        PURR_REQUIRE(purr_scratch_mark() == 0);
    }
    purr_world_copy(&replay, &kept);
    purr_world_tick(&replay);
    PURR_REQUIRE(purr_world_hash(&replay) == purr_world_hash(&world));
    purr_world_free(&world);
    purr_world_free(&kept);
    purr_world_free(&replay);
}

PURR_TEST(world_edit_of_containers_beside_a_set_of_the_same_entity)
{
    start(&world, Mode_Containers);
    for (int tick = 0; tick < 3; tick++) {
        purr_world_copy(&kept, &world);
        const uint64_t before = purr_world_hash(&kept);
        purr_world_tick(&world);
        const Bag bag = purr_get_Bag(&world, world.Roster.bag);
        PURR_CHECK(bag.value == 21 && purr_list_count(bag.data) == 0);
        PURR_CHECK(strcmp(purr_str_c(purr_text_read(&world.heap, bag.label)), "cleared") == 0);
        PURR_CHECK(purr_get_Field(&world, world.Roster.field).marks == tick + 1);
        PURR_CHECK(world.Results.failures == 0);
        PURR_CHECK(purr_world_hash(&kept) == before && purr_scratch_mark() == 0);
    }
    purr_world_copy(&replay, &kept);
    purr_world_tick(&replay);
    PURR_CHECK(purr_world_hash(&replay) == purr_world_hash(&world));
    purr_world_free(&world);
    purr_world_free(&kept);
    purr_world_free(&replay);
}

PURR_TEST(world_edit_in_handlers_tasks_commands_and_views)
{
    static purr_local local;
    static purr_views views;
    start(&world, Mode_Events);
    purr_world_tick(&world); // Poke: 5; Resume: 1, and waits
    PURR_CHECK(purr_get_Party(&world, party_at(&world, 2)).gold == 5);
    PURR_CHECK(purr_get_Party(&world, party_at(&world, 3)).gold == 1);
    PURR_CHECK(world.Results.started == 1 && world.Results.ended == 0);
    world.Settings.mode = Mode_None;
    purr_world_copy(&kept, &world);
    purr_world_tick(&world); // Resume goes on: 2 more
    PURR_CHECK(purr_get_Party(&world, party_at(&world, 3)).gold == 3);
    PURR_CHECK(world.Results.ended == 1);
    purr_world_copy(&replay, &kept);
    purr_world_tick(&replay);
    PURR_CHECK(purr_world_hash(&replay) == purr_world_hash(&world));

    // A command's handler, and a view's Edit of a local component
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(0), 0, false, false, "");
    const uint64_t match = purr_world_hash(&world);
    for (int frame = 0; frame < 4; frame++) {
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    }
    PURR_CHECK(local.Viewer.seen == 12);
    PURR_CHECK(purr_get_purr_local_component_LocalValue(&local, local.Viewer.entity).value == 6);
    PURR_CHECK(purr_world_hash(&world) == match); // A view changes nothing of the match
    local.Viewer.submit = true;
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    uint32_t size = 0;
    const uint8_t *bytes = purr_local_command(&local, 0, &size);
    PURR_REQUIRE(bytes && size);
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, 1, bytes, size));
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Party(&world, party_at(&world, 4)).gold == -3);
    purr_world_free(&world);
    purr_world_free(&kept);
    purr_world_free(&replay);
    purr_local_free(&local);
}

PURR_TEST(world_edit_in_query_foreach_reuses_row_and_keeps_aliasing_and_snapshots)
{
    start(&world, Mode_QueryRow);
    for (int tick = 1; tick <= 3; tick++) {
        purr_world_copy(&kept, &world);
        const uint64_t before = purr_world_hash(&kept);
        purr_world_tick(&world);
        PURR_REQUIRE(world.Results.ran == tick);
        for (int i = 0; i < PARTIES; i++) {
            const Party p = purr_get_Party(&world, party_at(&world, i));
            PURR_REQUIRE(p.index == i);
            PURR_REQUIRE(p.given == tick);
            int32_t want = tick * (i + 1);
            if (i == 1) want += tick * 105; // +5 from index 0's Set(next) + 100 from direct Edit
            if (i == 2) want += tick * 1050; // +1000 outer mut + 50 aliased foreach Edit
            PURR_REQUIRE(p.gold == want);
            if (i == 1) {
                char label[32];
                snprintf(label, sizeof label, "row %d", want);
                PURR_REQUIRE(text_is(&world, p.name, label));
                PURR_REQUIRE((int)purr_list_count(p.log) == tick);
                PURR_REQUIRE(element(&world, p.log, tick - 1) == want);
            } else {
                // Untouched lanes (name, log) must remain intact when Edit overwrites only gold/given
                PURR_REQUIRE(text_is(&world, p.name, "party"));
                PURR_REQUIRE(purr_list_count(p.log) == 0);
            }
        }
        PURR_REQUIRE(purr_world_hash(&kept) == before);
        PURR_REQUIRE(purr_scratch_mark() == 0);
    }
    purr_world_copy(&replay, &kept);
    purr_world_tick(&replay);
    PURR_CHECK(purr_world_hash(&replay) == purr_world_hash(&world));
    purr_world_free(&world);
    purr_world_free(&kept);
    purr_world_free(&replay);
}

#ifdef PURR_EDIT_THREADS
PURR_TEST(world_edit_on_threads_is_one_threads)
{
    const purr_jobs *jobs = purr_platform_jobs();
    start(&world, Mode_Ring);
    start(&shared, Mode_Ring);
    for (int tick = 0; tick < 3; tick++) {
        purr_world_copy(&kept, &shared);
        const uint64_t before = purr_world_hash(&kept);
        purr_world_tick(&world);
        purr_world_tick_on(&shared, jobs);
        PURR_REQUIRE(purr_world_hash(&world) == purr_world_hash(&shared));
        PURR_REQUIRE(purr_world_hash(&kept) == before);
    }
    check_ring(&shared, 3);
    world.Settings.mode = shared.Settings.mode = Mode_Alias;
    for (int tick = 0; tick < 2; tick++) {
        purr_world_tick(&world);
        purr_world_tick_on(&shared, jobs);
        PURR_REQUIRE(purr_world_hash(&world) == purr_world_hash(&shared));
    }
    purr_world_free(&world);
    purr_world_free(&shared);
    purr_world_free(&kept);
}
#endif
