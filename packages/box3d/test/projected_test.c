// A client ticks its projection as the server ticks the match (projected.purr).
// The projection leaves Box3D's state out: its Resident, and the [Native]
// handles and bookkeeping in Physics and the bodies. The client's tick makes
// Box3D's world again from the Bodies, so its probes find what the server's
// find, and its projection after the tick is the server's.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "projected.h"
#include "purr_test.h"

// bridge.c
void b3t_forget(void);

#define DT (1.0f / 60.0f)

static purr_player_id player(void) { return purr_player_from_index(0); }

static int hits(const purr_world *w)
{
    int n = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_entity_alive(&w->entities, e) || !purr_has_Probe(w, e)) continue;
        n += purr_get_Probe(w, e).distance >= 0;
    }
    return n;
}

PURR_TEST(box3d_a_client_ticks_its_projection_as_the_server_ticks_the_match)
{
    b3t_forget();
    purr_world server = {0};
    purr_world_init(&server, DT);
    for (int i = 0; i < 3; i++) purr_world_tick(&server);
    PURR_CHECK(server.Box3D_Physics.bodies >= 3 && server.Box3D_Physics.stamp != 0);

    int found = 0, made = 0;
    for (int t = 0; t < 60; t++) {
        uint32_t size = 0;
        uint8_t *bytes = purr_game_api.client_state(&server, player(), &size);
        purr_world client = {0};
        PURR_CHECK(bytes && purr_game_api.load_client_state(&client, bytes, size));
        // Box3D's own state stays on the server
        PURR_CHECK(client.Box3D_Physics.bodies == 0 && client.Box3D_Physics.stamp == 0);
        PURR_CHECK(purr_map_count(client.Box3D_Physics.owners) == 0);
        const int32_t before = server.Box3D_Physics.bodies;
        purr_world_tick(&client);
        purr_world_tick(&server);
        made += server.Box3D_Physics.bodies > before;
        PURR_CHECK(client.Box3D_Physics.bodies > 0); // Made again, on the client
        found += hits(&server) == 2;
        const uint64_t want = purr_game_api.client_hash(&server, player());
        const uint64_t got = purr_game_api.client_hash(&client, player());
        if (want != got) printf("tick %d: client 0x%016llx, server 0x%016llx (hits %d and %d)\n", t,
                                (unsigned long long)got, (unsigned long long)want, hits(&client), hits(&server));
        PURR_CHECK(want == got);
        uint32_t a = 0, b = 0;
        uint8_t *mine = purr_game_api.client_state(&client, player(), &a);
        uint8_t *theirs = purr_game_api.client_state(&server, player(), &b);
        PURR_CHECK(a == b && memcmp(mine, theirs, a) == 0);
        free(mine);
        free(theirs);
        free(bytes);
        purr_world_free(&client);
    }
    PURR_CHECK(found > 40); // The probes hit something on most ticks
    PURR_CHECK(made >= 5);  // ...and bodies came on the way
    int asleep = 0, sensors = 0;
    purr_entity kinematic = {0};
    for (uint32_t i = 0; i < server.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&server.entities, i);
        if (!purr_entity_alive(&server.entities, e) || !purr_has_Box3D_Body(&server, e)) continue;
        if (purr_has_Sensor(&server, e)) {
            const Sensor s = purr_get_Sensor(&server, e);
            PURR_CHECK(s.entries == 2 && s.exits == 1);
            sensors++;
        }
        const Box3D_Body b = purr_get_Box3D_Body(&server, e);
        if (b.type == Box3D_BodyType_Kinematic) kinematic = e;
        if (b.type != Box3D_BodyType_Static && b.asleep) asleep++;
    }
    PURR_CHECK(sensors == 2);
    PURR_CHECK(asleep == 2); // Both Kinematic and Dynamic bodies slept while projections stayed bit-identical
    // A real category change on the same sleeping body must still wake it.
    PURR_CHECK(purr_has_Box3D_CollisionFilter(&server, kinematic));
    Box3D_CollisionFilter filter = purr_get_Box3D_CollisionFilter(&server, kinematic);
    PURR_CHECK(filter.category == 2 && purr_get_Box3D_Body(&server, kinematic).asleep);
    filter.category = 4;
    purr_set_Box3D_CollisionFilter(&server, kinematic, filter);
    purr_world_tick(&server);
    PURR_CHECK(!purr_get_Box3D_Body(&server, kinematic).asleep);
    purr_world_free(&server);
    b3t_forget();
}

static void repair_projection(int start, int endpoint)
{
    b3t_forget();
    purr_world server = {0}, client = {0}, base = {0};
    purr_world_init(&server, DT);
    for (int i = 0; i < start; ++i) purr_world_tick(&server);
    uint32_t size = 0;
    uint8_t *bytes = purr_game_api.client_state(&server, player(), &size);
    PURR_CHECK(bytes && purr_game_api.load_client_state(&client, bytes, size));
    free(bytes);
    purr_world_tick(&client);
    purr_world_tick(&server);
    PURR_CHECK(purr_game_api.client_hash(&client, player()) == purr_game_api.client_hash(&server, player()));
    purr_world_copy(&base, &server);
    PURR_CHECK(client.Box3D_Physics.stamp != 0 && client.Box3D_Physics.bodies > 0);
    purr_world confirmed = {0};
    purr_world_copy(&confirmed, &client);
    for (int tick = start + 1; tick < endpoint; tick++) purr_world_tick(&server);
    uint32_t changed = 0;
    purr_writer plan = {0}, now = {0}, was = {0};
    PURR_CHECK(purr_game_api.client_changes(&server, &base, &server, player(), purr_game_api.client_rows(&base), NULL, NULL, &plan, &now, &was, &changed, NULL));
    PURR_CHECK(purr_game_api.apply_client_changes(&client, plan.data, plan.size, now.data, now.size, was.data, was.size));
    PURR_CHECK(purr_game_api.client_hash(&client, player()) == purr_game_api.client_hash(&server, player()));
    PURR_CHECK(client.Box3D_Physics.stamp == 0 && client.Box3D_Physics.bodies == 0);
    PURR_CHECK(purr_map_count(client.Box3D_Physics.owners) == 0);
    for (uint32_t i = 0; i < client.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&client.entities, i);
        if (!purr_entity_alive(&client.entities, e) || !purr_has_Box3D_Body(&client, e)) continue;
        PURR_CHECK(purr_get_Box3D_Body(&client, e).id == 0);
        if (purr_has_Box3D_Box(&client, e)) PURR_CHECK(purr_get_Box3D_Box(&client, e).cache == 0);
        if (purr_has_Box3D_Sphere(&client, e)) PURR_CHECK(purr_get_Box3D_Sphere(&client, e).cache == 0);
        if (purr_has_Floor(&client, e) && purr_get_Floor(&client, e).kind == 1)
            PURR_CHECK(purr_get_Box3D_Body(&confirmed, e).id != 0);
    }
    for (int tick = endpoint; tick <= 17; tick++) {
        purr_world_tick(&client);
        purr_world_tick(&server);
        PURR_CHECK(purr_game_api.client_hash(&client, player()) == purr_game_api.client_hash(&server, player()));
        int sensors = 0;
        for (uint32_t i = 0; i < client.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&client.entities, i);
            if (!purr_entity_alive(&client.entities, e) || !purr_has_Sensor(&client, e)) continue;
            const Sensor s = purr_get_Sensor(&client, e);
            PURR_CHECK(s.entries == (tick < 15 ? 1 : 2) && s.exits == 1);
            sensors++;
        }
        PURR_CHECK(sensors == 2);
    }
    purr_world_free(&confirmed);
    free(plan.data);
    free(now.data);
    free(was.data);
    purr_world_free(&base);
    purr_world_free(&client);
    purr_world_free(&server);
    b3t_forget();
}

PURR_TEST(box3d_changes_over_a_ticked_projection)
{
    repair_projection(13, 17); // The repair includes re-entry. No duplicate Touched.
    repair_projection(10, 12); // The next step exits, then both sensors enter again.
}

// A repair against the player's own run of the ticks since (client_changes_back, then the server's plan over it): the run
// has a Box3D world and handles to its bodies, and what the repair leaves alone keeps none of them. A handle left in a
// row was taken for the body that had its number in the world the next tick made, and the row got that body's place.
PURR_TEST(box3d_changes_over_its_own_run)
{
    b3t_forget();
    purr_world server = {0}, before = {0}, confirmed = {0}, own = {0}, client = {0};
    purr_world_init(&server, DT);
    for (int i = 0; i < 5; i++) purr_world_tick(&server);
    uint32_t size = 0;
    uint8_t *bytes = purr_game_api.client_state(&server, player(), &size);
    PURR_REQUIRE(bytes && purr_game_api.load_client_state(&confirmed, bytes, size));
    free(bytes);
    for (int round = 0; round < 12; round++) {
        purr_world_copy(&before, &server);
        purr_world_copy(&own, &confirmed);
        // Something its own run doesn't foresee: one of the floors goes elsewhere, another each round
        int which = 0;
        for (uint32_t i = 0; i < server.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&server.entities, i);
            if (!purr_entity_alive(&server.entities, e) || !purr_has_Floor(&server, e) || which++ != round % 3) continue;
            Box3D_Body b = purr_get_Box3D_Body(&server, e);
            b.position.z += 0.25f;
            purr_set_Box3D_Body(&server, e, b);
        }
        for (int i = 0; i < 3; i++) {
            purr_world_tick(&server);
            purr_world_tick(&own);
        }
        PURR_CHECK(own.Box3D_Physics.stamp != 0 && own.Box3D_Physics.bodies > 0);
        purr_client_sums sums = {.count = PURR_CLIENT_GROUPS_MOST};
        PURR_REQUIRE(purr_game_api.client_changes_sums(&own, &confirmed, player(), &sums));
        uint8_t apart[PURR_CLIENT_GROUPS_MOST / 8u] = {0};
        uint32_t changed = 0, was_size = 0;
        purr_writer plan = {.grows = true}, now = {.grows = true}, was = {.grows = true};
        PURR_REQUIRE(purr_game_api.client_changes(&server, &before, &server, player(), purr_game_api.client_rows(&before), &sums, apart, &plan, &now, &was, &changed, NULL));
        uint8_t *mine = purr_game_api.client_changes_base(&confirmed, player(), plan.data, plan.size, &was_size, NULL);
        purr_world_copy(&client, &own);
        PURR_REQUIRE(mine && purr_game_api.client_changes_back(&client, &confirmed, player(), apart, sums.count));
        PURR_REQUIRE(purr_game_api.apply_client_changes(&client, plan.data, plan.size, now.data, now.size, mine, was_size));
        free(mine);
        free(plan.data);
        free(now.data);
        free(was.data);
        PURR_CHECK(purr_game_api.client_hash(&client, player()) == purr_game_api.client_hash(&server, player()));
        PURR_CHECK(client.Box3D_Physics.stamp == 0 && purr_map_count(client.Box3D_Physics.owners) == 0);
        int kept = 0;
        for (uint32_t i = 0; i < client.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&client.entities, i);
            if (!purr_entity_alive(&client.entities, e) || !purr_has_Box3D_Body(&client, e)) continue;
            kept += purr_get_Box3D_Body(&client, e).id != 0;
            if (purr_has_Box3D_Box(&client, e)) kept += purr_get_Box3D_Box(&client, e).cache != 0;
            if (purr_has_Box3D_Sphere(&client, e)) kept += purr_get_Box3D_Sphere(&client, e).cache != 0;
        }
        if (kept) printf("    round %d: %d handles to a world that's gone\n", round, kept);
        PURR_CHECK(kept == 0);
        // It goes on from there as the server does
        purr_world_copy(&confirmed, &client);
        purr_world_tick(&client);
        purr_world_copy(&before, &server);
        purr_world_tick(&before);
        const bool same = purr_game_api.client_hash(&client, player()) == purr_game_api.client_hash(&before, player());
        if (!same) printf("    round %d: the tick after it isn't the server's\n", round);
        PURR_CHECK(same);
    }
    purr_world_free(&server);
    purr_world_free(&before);
    purr_world_free(&confirmed);
    purr_world_free(&own);
    purr_world_free(&client);
    b3t_forget();
}
