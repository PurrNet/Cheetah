#include "game.h"
#include "purr_test.h"
#include "purr/preparation.h"
#include "purr/worker.h"
#include <stdio.h>
#include <stdlib.h>
#ifdef PURR_WORKER_THREADS
#include "purr/platform.h"
#include "purr/time.h"
#endif

typedef struct deferred_queue { purr_background *head; } deferred_queue;

static void defer(void *self, purr_background *job)
{
    deferred_queue *queue = self;
    job->next = queue->head;
    queue->head = job;
}

static bool complete_one(void *self, bool helpers_only)
{
    deferred_queue *queue = self;
    if (helpers_only || !queue->head) return false;
    purr_background *job = queue->head;
    queue->head = job->next;
    job->work(job->context);
    __atomic_store_n(&job->done, 1u, __ATOMIC_RELEASE);
    return true;
}

PURR_TEST(scene_preparation_runs_before_spawned)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    PURR_CHECK(world.Generation.value == 42);
    PURR_CHECK(world.Generation.started == 1);
    PURR_CHECK(purr_world_entity_count(&world) == 2);
    purr_world_tick(&world);
    PURR_CHECK(world.Generation.started == 1);
    purr_world_free(&world);
}

PURR_TEST(scene_preparation_loads_run_in_recorded_order)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    world.Generation.travel = world.Generation.multi = true;
    for (int tick = 0; tick < 12; tick++) purr_world_tick(&world);
    PURR_CHECK(world.Generation.started == 4 && world.Generation.order == 571329);
    PURR_CHECK(!purr_world_prepare_pending(&world));
    purr_world_free(&world);
}

PURR_TEST(scene_preparation_background_work_owns_its_world)
{
    purr_world world = {0};
    purr_game_api.start(&world, 1.0f / 60.0f, NULL, 0);
    PURR_REQUIRE(purr_world_prepare_pending(&world));
    PURR_CHECK(world.Generation.started == 0);
    deferred_queue queue = {0};
    const purr_jobs jobs = {.self = &queue, .threads = 1, .background = defer, .help = complete_one};
    purr_preparation *state = NULL;
    purr_event_log events = {0};
    PURR_CHECK(!purr_preparation_update(&state, &purr_game_api, &world, &jobs, &events));
    PURR_REQUIRE(queue.head != NULL);
    PURR_CHECK(world.Generation.started == 0 && world.Time.tick == 0);
    PURR_REQUIRE(complete_one(&queue, false));
    PURR_CHECK(world.Generation.started == 0);
    PURR_REQUIRE(purr_preparation_update(&state, &purr_game_api, &world, &jobs, &events));
    PURR_CHECK(state == NULL && world.Generation.started == 1 && world.Time.tick == 0);
    PURR_CHECK(purr_world_scene_prepared(&world, purr_entity_in_slot(&world.entities, 0), (purr_player_id){0}));
    PURR_CHECK(events.count == 2);
    purr_local local = {0};
    purr_local_init(&local);
    purr_local_events(&local, &events);
    purr_frame(&world, NULL, 1.0f, &world, NULL, 1.0f, &local, NULL);
    PURR_CHECK(local.Heard.roots == 1 && local.Heard.sites == 1 && local.Heard.verifiedRoots == 1);
    purr_local_free(&local);
    purr_event_log_free(&events);
    purr_world_free(&world);
}

PURR_TEST(scene_preparation_readiness_survives_values_snapshots_and_packing)
{
    purr_world world = {0}, restored = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    const purr_entity scene = purr_entity_in_slot(&world.entities, 0);
    const purr_player_id player = purr_player_from_index(64);
    uint8_t bytes[PURR_COMMAND_BYTES];
    const uint32_t size = purr_game_api.prepared_command(scene, bytes, sizeof bytes);
    PURR_REQUIRE(size && purr_game_api.command(&world, player, 0, 1, bytes, size));
    PURR_CHECK(purr_world_player_scene_prepared(&world, scene, player));
    PURR_CHECK(!purr_world_player_scene_prepared(&world, scene, purr_player_from_index(0)));
    PURR_CHECK(!purr_world_player_scene_prepared(&world, scene, (purr_player_id){0}));
    PURR_REQUIRE(purr_set_Main(&world, scene, (Main){.seed = 99}));
    PURR_CHECK(!purr_world_prepare_pending(&world));
    PURR_CHECK(purr_world_player_scene_prepared(&world, scene, player));
    const uint32_t packed_size = purr_world_pack(&world, NULL, 0);
    uint8_t *packed = malloc(packed_size);
    PURR_REQUIRE(packed != NULL);
    PURR_REQUIRE(purr_world_pack(&world, packed, packed_size) == packed_size);
    PURR_REQUIRE(purr_world_unpack(&restored, packed, packed_size));
    free(packed);
    PURR_CHECK(purr_world_hash(&restored) == purr_world_hash(&world));
    PURR_CHECK(purr_world_player_scene_prepared(&restored, scene, player));
    purr_world_player_left(&restored, player);
    PURR_CHECK(!purr_world_player_scene_prepared(&restored, scene, player));
    purr_world_free(&restored);
    purr_world_free(&world);
}

PURR_TEST(scene_preparation_abandons_queued_work_on_leave)
{
    purr_world world = {0};
    purr_game_api.start(&world, 1.0f / 60.0f, NULL, 0);
    deferred_queue queue = {0};
    const purr_jobs jobs = {.self = &queue, .threads = 1, .background = defer, .help = complete_one};
    purr_preparation *state = NULL;
    PURR_CHECK(!purr_preparation_update(&state, &purr_game_api, &world, &jobs, NULL));
    purr_preparation_free(state);
    PURR_CHECK(queue.head == NULL && world.Generation.started == 0);
    purr_world_free(&world);
}

static void transition_start(void *world, float dt, const void *start, uint32_t seed)
{
    purr_game_api.start(world, dt, start, seed);
    ((purr_world *)world)->Generation.travel = true;
}

#ifdef PURR_WORKER_THREADS
static void cancellable_start(void *world, float dt, const void *start, uint32_t seed)
{
    purr_game_api.start(world, dt, start, seed);
    ((purr_world *)world)->Generation.cancelTest = true;
}

PURR_TEST(scene_preparation_loading_views_can_read_progress)
{
    // Its preparation runs until it's cancelled, which needs it on a thread of its own
    if (!purr_platform_jobs()) {
        printf("    one core: nothing to check\n");
        return;
    }
    purr_game game = purr_game_api;
    game.start = cancellable_start;
    deferred_queue queue = {0};
    const purr_jobs server_jobs = {.self = &queue, .threads = 1, .background = defer, .help = complete_one};
    purr_loopback *net = purr_loopback_create(8431);
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &game, .tick_rate = 60,
        .transports = {purr_loopback_endpoint(net, 1)}, .jobs = &server_jobs}, 0);
    purr_session *session = purr_session_create(&(purr_session_desc){.game = &game,
        .tick_rate = 60, .jobs = purr_platform_jobs()});
    PURR_REQUIRE(server && session);
    purr_session_join(session, purr_loopback_endpoint(net, 2), purr_loopback_address(1), 0);
    const uint64_t began = purr_time_now_ns();
    bool observed = false;
    do {
        const double now = (double)(purr_time_now_ns() - began) / 1e9;
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
        purr_session_update(session, now);
        const purr_view_worlds view = purr_session_view(session);
        if (view.current && ((const purr_world *)view.current)->Generation.started == 1) {
            observed = true;
            PURR_CHECK(!view.verified || ((const purr_world *)view.verified)->Generation.started == 0);
            const purr_world *committed = purr_session_world(session);
            PURR_CHECK(!committed || committed->Generation.started == 0);
            break;
        }
        purr_yield();
    } while (purr_time_now_ns() - began < UINT64_C(3000000000));
    PURR_CHECK(observed && purr_server_tick(server) == 0);
    purr_session_destroy(session);
    purr_server_destroy(server);
    PURR_CHECK(queue.head == NULL);
    purr_loopback_destroy(net);
}

PURR_TEST(scene_preparation_publishes_progress_and_cancels_running_helpers)
{
    purr_world world = {0};
    purr_game_api.start(&world, 1.0f / 60.0f, NULL, 0);
    world.Generation.cancelTest = true;
    purr_preparation *state = NULL;
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one core: nothing to check\n");
        purr_world_free(&world);
        return;
    }
    PURR_REQUIRE(jobs->background);
    bool observed = false;
    const uint64_t until = purr_time_now_ns() + UINT64_C(3000000000);
    do {
        PURR_CHECK(!purr_preparation_update(&state, &purr_game_api, &world, jobs, NULL));
        const purr_world *view = purr_preparation_view(state);
        if (view && view->Generation.started == 1) {
            PURR_CHECK(view->entities.page[0] != world.entities.page[0]);
            observed = true;
            break;
        }
        purr_yield();
    } while (purr_time_now_ns() < until);
    PURR_CHECK(observed);
    PURR_CHECK(world.Generation.started == 0 && world.Time.tick == 0);
    purr_preparation_free(state);
    PURR_CHECK(world.Generation.started == 0);
    purr_world_free(&world);
}
#endif

static void network_preparation(bool transition)
{
    purr_game game = purr_game_api;
    if (transition) game.start = transition_start;
    deferred_queue server_queue = {0}, client_queue = {0};
    const purr_jobs server_jobs = {.self = &server_queue, .threads = 1, .background = defer, .help = complete_one};
    const purr_jobs client_jobs = {.self = &client_queue, .threads = 1, .background = defer, .help = complete_one};
    purr_loopback *net = purr_loopback_create(7331);
    PURR_REQUIRE(net != NULL);
    purr_transport host = purr_loopback_endpoint(net, 1), peer = purr_loopback_endpoint(net, 2);
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &game, .tick_rate = 60,
        .transports = {host}, .jobs = &server_jobs}, 0);
    PURR_REQUIRE(server != NULL);
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &game, .transport = peer,
        .server = purr_loopback_address(1), .jobs = &client_jobs}, 0);
    PURR_REQUIRE(client != NULL);
    bool server_ran_while_client_prepared = false;
    for (int frame = 0; frame < 600; frame++) {
        const double now = (double)frame / 120.0;
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
        purr_client_update(client, now);
        while (complete_one(&server_queue, false)) {}
        if (frame > 100) while (complete_one(&client_queue, false)) {}
        if (client_queue.head && purr_server_tick(server) > 10) server_ran_while_client_prepared = true;
    }
    const purr_client_status status = purr_client_status_of(client);
    const purr_world *authoritative = purr_server_world(server);
    const purr_world *verified = purr_client_verified_world(client);
    PURR_REQUIRE(verified != NULL);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.resyncs == 0 && status.world_resends == 0);
    PURR_CHECK(server_ran_while_client_prepared);
    PURR_CHECK(authoritative->Generation.started == (transition ? 2 : 1));
    PURR_CHECK(verified->Generation.started == authoritative->Generation.started);
    PURR_CHECK(verified->Generation.value == (transition ? 57 : 42));
    const purr_entity scene = transition ? authoritative->Generation.destination : purr_entity_in_slot(&authoritative->entities, 0);
    PURR_CHECK(purr_world_scene_prepared(authoritative, scene, status.player));
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

PURR_TEST(scene_preparation_peers_generate_and_report_readiness) { network_preparation(false); }
PURR_TEST(scene_preparation_later_transition_is_generated_once) { network_preparation(true); }
