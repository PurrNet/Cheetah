// The listeners the Inspector wires to simulated scripts' UnityEvents, compiled into the match (compiler/csharp/tests/
// identity-events-inspector, whose expected Purr this game is, with what the bake writes of its scene:
// e2e/identity_events_inspector_baked.purr). Run tick by tick, through a copy and a packed world as a snapshot and a
// rollback have them, and on two machines of a match.
//
// The scene: a Health (slot 1) and a Manager watching it (2) made in code, whose Health has code's listeners alone;
// and the bake's Level (3) with two pairs placed: Left (4) with its Boss (5) and Extra (6), Right (7) with its Boss
// (8). Left's Inspector wires Score(100), Flag(true), Scale(2), Score (the raise's value) and Extra's Note to `onHit`,
// GameOver, Shout("Over") and Watch(Left) to `onDeath`; Right's wires Score(7) and Shout("Right"). Each Manager's
// Start adds Score and Hit to its Health's `onHit` and Done to its `onDeath`. Each tick a Health raises `onHit` with
// its tick; at its second it calls `onHit.RemoveAllListeners()`, at its third it raises `onDeath`, at its fourth it
// sets `onDeath = new UnityEvent()` and raises it. Hit takes code's Score off at the first hit and destroys the Spare
// at the second. Unity calls the Inspector's listeners first, in the Inspector's order, then code's, from the list as
// it was when the raise began; RemoveListener and RemoveAllListeners leave the Inspector's; a new UnityEvent has none.
// Every number below is worked out by hand from the C# so, and the orders are the digits each method adds (1
// GameOver, 2 Score, 3 Watch, 4 Hit, 5 Done).
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity HEALTH, MANAGER, LEFT, LEFT_BOSS, LEFT_EXTRA, RIGHT, RIGHT_BOSS;

static void slots(void)
{
    HEALTH = purr_entity_in_slot(&world.entities, 1);
    MANAGER = purr_entity_in_slot(&world.entities, 2);
    LEFT = purr_entity_in_slot(&world.entities, 4);
    LEFT_BOSS = purr_entity_in_slot(&world.entities, 5);
    LEFT_EXTRA = purr_entity_in_slot(&world.entities, 6);
    RIGHT = purr_entity_in_slot(&world.entities, 7);
    RIGHT_BOSS = purr_entity_in_slot(&world.entities, 8);
}

static void start(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_tick(&world);
    slots();
    // The pairs are where the scene puts them
    PURR_REQUIRE(purr_has_Health(&world, HEALTH) && purr_has_Health(&world, LEFT) && purr_has_Health(&world, RIGHT));
    PURR_REQUIRE(purr_has_Manager(&world, MANAGER) && purr_has_Manager(&world, LEFT_BOSS) && purr_has_Manager(&world, RIGHT_BOSS));
    PURR_REQUIRE(purr_entity_equal(purr_get_Manager(&world, MANAGER).watching, HEALTH));
    PURR_REQUIRE(purr_entity_equal(purr_get_Manager(&world, LEFT_BOSS).watching, LEFT));
    PURR_REQUIRE(purr_entity_equal(purr_get_Manager(&world, LEFT_BOSS).spare, LEFT_EXTRA));
    PURR_REQUIRE(purr_entity_equal(purr_get_Manager(&world, RIGHT_BOSS).watching, RIGHT));
}

static Manager manager(const purr_world *w, const purr_entity e) { return purr_get_Manager(w, e); }

static bool text_is(const purr_world *w, const purr_text t, const char *want)
{
    const purr_str s = purr_text_read(&w->heap, t);
    return (size_t)s.bytes == strlen(want) && memcmp(s.ptr, want, (size_t)s.bytes) == 0;
}

// A Health's `onHit` as which listener each entry is, in order (-1 ends the list)
static bool hit_list(const purr_world *w, const purr_entity health, const int *which)
{
    const purr_list list = purr_get_Health(w, health).onHit;
    int32_t n = 0;
    for (; which[n] >= 0; n++) {
        const PurrHeard_Health_onHit *heard = purr_list_at(list, n, sizeof *heard);
        if (heard == NULL || heard->which != which[n]) return false;
    }
    return purr_list_count(list) == n;
}

static int32_t death_count(const purr_world *w, const purr_entity health) { return purr_list_count(purr_get_Health(w, health).onDeath); }

// What the bake wrote: each entry's object, listener and argument, before code's are added after them
PURR_TEST(identity_events_inspector_the_bake_writes_each_objects_listeners_first)
{
    start();
    const purr_list hit = purr_get_Health(&world, LEFT).onHit;
    const PurrHeard_Health_onHit *score = purr_list_at(hit, 0, sizeof *score);
    const PurrHeard_Health_onHit *flag = purr_list_at(hit, 1, sizeof *flag);
    const PurrHeard_Health_onHit *scale = purr_list_at(hit, 2, sizeof *scale);
    const PurrHeard_Health_onHit *note = purr_list_at(hit, 4, sizeof *note);
    PURR_REQUIRE(score != NULL && flag != NULL && scale != NULL && note != NULL);
    PURR_CHECK(score->which == 6 && score->points6 == 100 && purr_entity_equal(score->who, LEFT_BOSS));
    PURR_CHECK(flag->which == 3 && flag->on3 && scale->which == 4 && scale->by4 == 2.0f);
    PURR_CHECK(note->which == 7 && purr_entity_equal(note->who, LEFT_EXTRA));
    const purr_list death = purr_get_Health(&world, LEFT).onDeath;
    const PurrHeard_Health_onDeath *shout = purr_list_at(death, 1, sizeof *shout);
    const PurrHeard_Health_onDeath *watch = purr_list_at(death, 2, sizeof *watch);
    PURR_REQUIRE(shout != NULL && watch != NULL);
    PURR_CHECK(shout->which == 3 && text_is(&world, shout->word3, "Over") && watch->which == 4 && purr_entity_equal(watch->health4, LEFT));
    // Right's are its own, with its own argument
    const PurrHeard_Health_onHit *right = purr_list_at(purr_get_Health(&world, RIGHT).onHit, 0, sizeof *right);
    PURR_REQUIRE(right != NULL);
    PURR_CHECK(right->which == 6 && right->points6 == 7 && purr_entity_equal(right->who, RIGHT_BOSS));
    purr_world_free(&world);
}

PURR_TEST(identity_events_inspector_a_raise_calls_the_inspectors_listeners_then_codes)
{
    start();
    // The first tick: Left's Boss Score(100), Flag, Scale(2), Score(1), the Extra's Note, code's Score(1), Hit, which
    // takes code's Score off and leaves the Inspector's two
    PURR_CHECK(manager(&world, LEFT_BOSS).score == 102 && manager(&world, LEFT_BOSS).hits == 1 && manager(&world, LEFT_BOSS).order == 2224);
    PURR_CHECK(manager(&world, LEFT_BOSS).scale == 2.0f && manager(&world, LEFT_BOSS).flagged && purr_get_Spare(&world, LEFT_EXTRA).noted == 1);
    PURR_CHECK(hit_list(&world, LEFT, (const int[]){6, 3, 4, 5, 7, 2, -1}) && death_count(&world, LEFT) == 4);
    // Right's Boss: Score(7), code's Score(1), Hit; the Manager made in code: Score(1), Hit
    PURR_CHECK(manager(&world, RIGHT_BOSS).score == 8 && manager(&world, RIGHT_BOSS).order == 224 && hit_list(&world, RIGHT, (const int[]){6, 2, -1}));
    PURR_CHECK(manager(&world, MANAGER).score == 1 && manager(&world, MANAGER).order == 24 && hit_list(&world, HEALTH, (const int[]){2, -1}));
    purr_world_tick(&world);
    // The second: Score(100), Flag, Scale(2), Score(2), Note, Hit, which destroys the Extra; then RemoveAllListeners
    // takes code's Hit off, and the Inspector's stay
    PURR_CHECK(manager(&world, LEFT_BOSS).score == 204 && manager(&world, LEFT_BOSS).hits == 2 && manager(&world, LEFT_BOSS).order == 2224224);
    PURR_CHECK(manager(&world, LEFT_BOSS).scale == 4.0f && !purr_has_Spare(&world, LEFT_EXTRA));
    PURR_CHECK(hit_list(&world, LEFT, (const int[]){6, 3, 4, 5, 7, -1}));
    PURR_CHECK(manager(&world, RIGHT_BOSS).score == 15 && manager(&world, RIGHT_BOSS).order == 22424 && hit_list(&world, RIGHT, (const int[]){6, -1}));
    PURR_CHECK(manager(&world, MANAGER).order == 244 && hit_list(&world, HEALTH, (const int[]){-1}));
    purr_world_tick(&world);
    // The third: Score(100), Flag, Scale(2), Score(3), no Note (the Extra is gone); then `onDeath`: GameOver,
    // Shout("Over"), Watch(Left), code's Done
    const Manager left = manager(&world, LEFT_BOSS);
    PURR_CHECK(left.score == 307 && left.scale == 8.0f && left.overs == 1 && left.order == 222422422135LL);
    PURR_CHECK(text_is(&world, left.said, "Over") && purr_entity_equal(left.seen, LEFT));
    PURR_CHECK(manager(&world, RIGHT_BOSS).score == 22 && manager(&world, RIGHT_BOSS).order == 2242425 && manager(&world, RIGHT_BOSS).overs == 0);
    PURR_CHECK(text_is(&world, manager(&world, RIGHT_BOSS).said, "Right"));
    PURR_CHECK(manager(&world, MANAGER).order == 2445 && manager(&world, MANAGER).overs == 0 && text_is(&world, manager(&world, MANAGER).said, ""));
    purr_world_tick(&world);
    // The fourth: Score(100), Flag, Scale(2), Score(4); `onDeath = new UnityEvent()` has no listener, the
    // Inspector's none either: its raise calls nothing
    PURR_CHECK(manager(&world, LEFT_BOSS).score == 411 && manager(&world, LEFT_BOSS).order == 22242242213522LL && manager(&world, LEFT_BOSS).overs == 1);
    PURR_CHECK(death_count(&world, LEFT) == 0 && death_count(&world, RIGHT) == 0 && death_count(&world, HEALTH) == 0);
    PURR_CHECK(manager(&world, RIGHT_BOSS).score == 29 && manager(&world, RIGHT_BOSS).order == 22424252 && manager(&world, MANAGER).order == 2445);
    purr_world_tick(&world);
    PURR_CHECK(manager(&world, LEFT_BOSS).score == 516 && manager(&world, LEFT_BOSS).order == 2224224221352222LL && manager(&world, LEFT_BOSS).scale == 32.0f);
    PURR_CHECK(manager(&world, RIGHT_BOSS).score == 36 && manager(&world, RIGHT_BOSS).order == 224242522);
    purr_world_free(&world);
}

// The Inspector's entries are the match's: a copy and a packed world taken in, made after the first tick, go on as
// the world does, to the same hash and the same calls; and a rollback to the copy, run again, does the same.
PURR_TEST(identity_events_inspector_the_listeners_are_in_a_snapshot_a_packed_world_and_a_rollback)
{
    static purr_world copy, decoded, saved;
    start();
    const uint64_t hash = purr_world_hash(&world);
    purr_world_copy(&copy, &world);
    purr_world_copy(&saved, &world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    void *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    PURR_REQUIRE(purr_world_pack(&world, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&decoded, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&copy) == hash && purr_world_hash(&decoded) == hash);
    PURR_CHECK(hit_list(&decoded, LEFT, (const int[]){6, 3, 4, 5, 7, 2, -1}) && death_count(&decoded, LEFT) == 4);
    for (int i = 0; i < 2; i++) {
        purr_world_tick(&world);
        purr_world_tick(&copy);
        purr_world_tick(&decoded);
    }
    const uint64_t after = purr_world_hash(&world);
    PURR_CHECK(purr_world_hash(&copy) == after && purr_world_hash(&decoded) == after);
    PURR_CHECK(manager(&decoded, LEFT_BOSS).overs == 1 && text_is(&decoded, manager(&decoded, LEFT_BOSS).said, "Over"));
    PURR_CHECK(manager(&copy, LEFT_BOSS).order == 222422422135LL && manager(&decoded, RIGHT_BOSS).order == 2242425);
    // The rollback: back to the first tick, and the second and third again
    purr_world_copy(&world, &saved);
    PURR_CHECK(purr_world_hash(&world) == hash && manager(&world, LEFT_BOSS).score == 102);
    purr_world_tick(&world);
    purr_world_tick(&world);
    PURR_CHECK(purr_world_hash(&world) == after && manager(&world, LEFT_BOSS).overs == 1);
    purr_world_free(&saved);
    purr_world_free(&decoded);
    purr_world_free(&copy);
    purr_world_free(&world);
}

// ---- Two machines ----
//
// The match on a loopback network with two machines, in made-up time: each predicts the ticks and plays the raise's
// shown line once, and the match calls GameOver, wired in the Inspector, once, where a [Command] wired so would be
// sent by each machine and run twice (shown_command_hazard_test.c).

static purr_loopback *net;
static purr_server *server;
static purr_client *clients[2];
static int who[2] = {0, 1};
static purr_local locals[2];
static purr_event_log logs[2];
static purr_views views[2];
static double now;

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    (void)input;
}

static void join(const int number)
{
    logs[number].taken = true;
    const purr_client_desc desc = {
        .game = &purr_game_api,
        .transport = purr_loopback_endpoint(net, (uint32_t)number + 2u),
        .server = purr_loopback_address(1),
        .sample = sample,
        .user = &who[number],
        .lead = 2,
        .events = &logs[number],
    };
    clients[number] = purr_client_create(&desc, now);
    purr_local_init(&locals[number]);
}

static void run(const double until)
{
    bool odd = false;
    while (now < until) {
        now += (odd = !odd) ? 0.011 : 0.022;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < 2; i++) purr_client_update(clients[i], now);
        purr_server_update(server, now);
        for (int i = 0; i < 2; i++) {
            const purr_client_status status = purr_client_status_of(clients[i]);
            purr_local_set_session(&locals[i], status.state, status.player, 0, false, false, "");
            const purr_view_worlds view = purr_client_view(clients[i]);
            purr_local_events(&locals[i], &logs[i]);
            purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha, &locals[i], &views[i]);
            uint32_t size = 0;
            for (const uint8_t *bytes; (bytes = purr_local_command(&locals[i], 0, &size)) != NULL;) {
                PURR_CHECK(purr_client_send_command(clients[i], bytes, size));
                purr_local_command_sent(&locals[i], 0);
            }
        }
    }
}

PURR_TEST(identity_events_inspector_on_two_machines_a_wired_method_runs_once_in_the_match)
{
    now = 0.0;
    net = purr_loopback_create(2026);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.05});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 30, .transports = {purr_loopback_endpoint(net, 1)}};
    server = purr_server_create(&desc, now);
    join(0);
    join(1);
    run(2.0);
    const purr_world *match = purr_server_world(server);
    PURR_REQUIRE(match->Time.tick > 30);
    const Manager left = purr_get_Manager(match, purr_entity_in_slot(&match->entities, 5));
    PURR_CHECK(left.overs == 1 && text_is(match, left.said, "Over"));
    // ...and each machine's view of the match agrees
    for (int i = 0; i < 2; i++) {
        const purr_world *seen = purr_client_view(clients[i]).verified;
        PURR_REQUIRE(seen != NULL);
        const Manager there = purr_get_Manager(seen, purr_entity_in_slot(&seen->entities, 5));
        PURR_CHECK(there.overs == 1 && text_is(seen, there.said, "Over") && there.order == left.order);
    }
    for (int i = 0; i < 2; i++) {
        purr_client_destroy(clients[i]);
        purr_event_log_free(&logs[i]);
        purr_local_free(&locals[i]);
    }
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}
