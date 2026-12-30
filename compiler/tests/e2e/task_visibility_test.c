#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "purr_test.h"

static bool contains(const uint8_t *bytes, const uint32_t size, const char *text)
{
    const size_t count = strlen(text);
    for (uint32_t i = 0; (uint64_t)i + count <= size; i++)
        if (!memcmp(bytes + i, text, count)) return true;
    return false;
}

static Observed observe(const purr_world *world)
{
    purr_local local = {0};
    purr_views views = {0};
    purr_local_init(&local);
    purr_frame(world, NULL, 1, NULL, NULL, 1, &local, &views);
    const Observed value = local.Observed;
    purr_local_free(&local);
    return value;
}

static uint64_t live_bytes(const purr_world *world)
{
    uint64_t bytes = 0;
    if (world->heap.all)
        for (uint32_t slot = 0; slot < purr_heap_count; slot++) bytes += world->heap.all[slot].taken;
    return bytes;
}

PURR_TEST(task_visibility_repair_across_a_wait_applies_the_effect_once)
{
    purr_world server = {0}, client = {0}, base = {0}, repaired = {0};
    const purr_player_id player = purr_player_from_index(0);
    purr_world_init(&server, 0.1f);
    purr_world_tick(&server);
    server.State.stitch = true;
    uint32_t size;
    uint8_t *bytes = purr_game_api.client_state(&server, player, &size);
    PURR_REQUIRE(bytes && purr_game_api.load_client_state(&client, bytes, size));
    free(bytes);

    const uint64_t initial_heap = live_bytes(&client);
    // Both machines reach the wait. The projected hash confirms the visible effect before it.
    purr_world_tick(&server);
    purr_world_tick(&client);
    PURR_CHECK(live_bytes(&client) > initial_heap);
    PURR_CHECK(client.State.pinned == 1 && client.State.sewn == 0);
    PURR_CHECK(purr_game_api.client_hash(&server, player) == purr_game_api.client_hash(&client, player));
    purr_world_copy(&base, &server);
    purr_world_tick(&server);
    purr_world_tick(&server);
    PURR_REQUIRE(server.State.sewn == 1);

    // Uninterrupted prediction still runs the continuation.
    purr_world_copy(&repaired, &client);
    purr_world_tick(&repaired);
    purr_world_tick(&repaired);
    PURR_CHECK(repaired.State.pinned == 1 && repaired.State.sewn == 1);
    purr_world_free(&repaired);

    // As in the session, apply the server's changes to a copy of the last verified client world.
    purr_writer plan = {0}, now = {0}, was = {0};
    uint32_t changed = 0;
    PURR_REQUIRE(purr_game_api.client_changes(&server, &base, &server, player, purr_game_api.client_rows(&base), NULL, NULL, &plan, &now, &was, &changed, NULL));
    purr_world_copy(&repaired, &client);
    PURR_REQUIRE(purr_game_api.apply_client_changes(&repaired, plan.data, plan.size, now.data, now.size, was.data, was.size));
    PURR_CHECK(live_bytes(&repaired) == initial_heap);
    free(plan.data);
    free(now.data);
    free(was.data);
    PURR_CHECK(repaired.State.sewn == 1);
    PURR_CHECK(purr_game_api.client_hash(&server, player) == purr_game_api.client_hash(&repaired, player));
    purr_world_tick(&server);
    purr_world_tick(&repaired);
    PURR_CHECK(repaired.State.sewn == 1);
    PURR_CHECK(purr_game_api.client_hash(&server, player) == purr_game_api.client_hash(&repaired, player));
    purr_world_free(&repaired);
    purr_world_free(&base);
    purr_world_free(&client);
    purr_world_free(&server);
}

// Nothing of State is hidden, so neither is what its tasks wait with or gave: a player's machine has both handles as the
// server does, and one it starts itself is the server's too
PURR_TEST(task_visibility_a_player_has_the_tasks_of_what_they_see)
{
    const purr_player_id player = purr_player_from_index(0);
    purr_world server = {0}, client = {0};
    purr_world_init(&server, 0.1f);
    purr_world_tick(&server);
    const Observed original = observe(&server);
    PURR_CHECK(original.cached && original.pending && !original.absent);
    uint32_t size;
    uint8_t *bytes = purr_game_api.client_state(&server, player, &size);
    PURR_REQUIRE(bytes);
    PURR_CHECK(contains(bytes, size, "CACHED-TASK-RESULT") && contains(bytes, size, "WAITING-TASK-INPUT"));
    for (int again = 0; again < 2; again++) { // (Over what a machine has already as well)
        PURR_REQUIRE(purr_game_api.load_client_state(&client, bytes, size));
        PURR_CHECK(purr_game_api.client_hash(&server, player) == purr_game_api.client_hash(&client, player));
        PURR_CHECK(purr_task_handle_equal(server.State.cached, client.State.cached));
        const Observed projected = observe(&client);
        PURR_CHECK(projected.cached && projected.pending && !projected.absent);
        client.State.startLater = true;
        purr_world_tick(&client);
        PURR_CHECK(observe(&client).later);
    }
    free(bytes);
    server.State.startLater = true;
    purr_world_tick(&server);
    PURR_CHECK(purr_task_handle_equal(server.State.later, client.State.later) && observe(&server).later);
    PURR_CHECK(purr_game_api.client_hash(&server, player) == purr_game_api.client_hash(&client, player));
    for (int i = 0; i < 8; i++) {
        purr_world_tick(&server);
        purr_world_tick(&client);
    }
    PURR_CHECK(!observe(&server).pending && !observe(&client).pending && !observe(&client).absent);
    PURR_CHECK(live_bytes(&client) <= live_bytes(&server));
    purr_world_free(&client);
    purr_world_free(&server);
}

// A server and a player's machine, each a tick at a time. Where the machine's own run of the tick comes out otherwise
// it takes the server's changes, over its own run of it or (`whole`) over the world it confirmed before, as a session has it
typedef struct pair {
    purr_world server, before, client, own;
    uint32_t repairs;
} pair;

static bool pair_begin(pair *p)
{
    *p = (pair){0};
    purr_world_init(&p->server, 0.1f);
    purr_world_tick(&p->server);
    uint32_t size;
    uint8_t *bytes = purr_game_api.client_state(&p->server, purr_player_from_index(0), &size);
    const bool ok = bytes && purr_game_api.load_client_state(&p->client, bytes, size);
    free(bytes);
    return ok;
}

static void pair_end(pair *p)
{
    purr_world_free(&p->server);
    purr_world_free(&p->before);
    purr_world_free(&p->client);
    purr_world_free(&p->own);
}

// One tick of both. `unseen`: the server did something in it that a player's machine doesn't, as a command does
static bool pair_tick(pair *p, const bool unseen, const bool whole)
{
    const purr_player_id player = purr_player_from_index(0);
    purr_world_copy(&p->before, &p->server);
    purr_world_copy(&p->own, &p->client);
    p->server.State.pinned += unseen ? 100 : 0;
    purr_world_tick(&p->server);
    purr_world_tick(&p->own);
    const uint64_t hash = purr_game_api.client_hash(&p->server, player);
    if (purr_game_api.client_hash(&p->own, player) == hash) {
        purr_world_copy(&p->client, &p->own);
        return true;
    }
    p->repairs++;
    purr_client_sums sums = {.count = PURR_CLIENT_GROUPS_MOST};
    uint8_t apart[PURR_CLIENT_GROUPS_MOST / 8u] = {0};
    if (!purr_game_api.client_changes_sums(&p->own, &p->client, player, &sums)) return false;
    purr_writer plan = {.grows = true}, now = {.grows = true}, was = {.grows = true};
    uint32_t changed = 0;
    bool ok = purr_game_api.client_changes(&p->server, &p->before, &p->server, player, purr_game_api.client_rows(&p->before), whole ? NULL : &sums, whole ? NULL : apart,
                                           &plan, &now, &was, &changed, NULL);
    if (!whole) {
        ok = ok && purr_game_api.client_changes_back(&p->own, &p->client, player, apart, sums.count);
        purr_world_copy(&p->client, &p->own);
    }
    ok = ok && purr_game_api.apply_client_changes(&p->client, plan.data, plan.size, now.data, now.size, was.data, was.size)
        && purr_game_api.client_hash(&p->client, player) == hash;
    free(plan.data);
    free(now.data);
    free(was.data);
    return ok;
}

// A repair takes no wait with it that the player's machine has as the server does: nothing is sent of it, and it goes on
PURR_TEST(task_visibility_a_wait_goes_on_after_a_repair_it_was_not_due_in)
{
    for (int whole = 0; whole < 2; whole++) {
        pair p;
        PURR_REQUIRE(pair_begin(&p));
        p.server.State.stitch = p.client.State.stitch = true;
        PURR_CHECK(pair_tick(&p, false, whole != 0) && p.repairs == 0u);
        PURR_CHECK(pair_tick(&p, true, whole != 0) && p.repairs == 1u);
        PURR_CHECK(p.client.State.pinned == 101 && p.client.State.sewn == 0);
        PURR_CHECK(pair_tick(&p, false, whole != 0) && p.repairs == 1u);
        PURR_CHECK(p.server.State.sewn == 1 && p.client.State.sewn == 1);
        pair_end(&p);
    }
}

// A wait that goes on every tick, right all along, whatever else comes out otherwise in every other tick
PURR_TEST(task_visibility_a_wait_the_server_has_stays_through_many_repairs)
{
    pair p;
    PURR_REQUIRE(pair_begin(&p));
    p.server.State.spin = p.client.State.spin = true;
    for (int i = 0; i < 40; i++) PURR_CHECK(pair_tick(&p, i % 2 == 1, false));
    PURR_CHECK(p.repairs == 20u);
    PURR_CHECK(p.server.State.turns >= 38 && p.client.State.turns == p.server.State.turns);
    pair_end(&p);
}

// ...and one the server never had, started by what came out otherwise: it's over where the first tick it did something in
// is put right
PURR_TEST(task_visibility_a_wait_the_server_does_not_have_ends)
{
    pair p;
    PURR_REQUIRE(pair_begin(&p));
    const uint64_t heap = live_bytes(&p.client);
    p.client.State.spin = true;
    for (int i = 0; i < 12; i++) PURR_CHECK(pair_tick(&p, false, false));
    PURR_CHECK(p.repairs == 1u);
    PURR_CHECK(p.server.State.turns == 0 && p.client.State.turns == 0);
    PURR_CHECK(live_bytes(&p.client) <= heap);
    pair_end(&p);
}
