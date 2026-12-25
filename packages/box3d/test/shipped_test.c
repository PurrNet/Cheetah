#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/pack.h"
#include "purr/resident.h"
#include "purr_test.h"
#include "shipped.h"

// A level's collision meshes and terrain, which every player's build has, said by their assets to one who joins
// (named.inc): a few hundred bytes for each, whatever its triangles, and the same world made of them.
void b3t_forget(void);
void b3t_geometry_most(int32_t bytes);

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

enum { COOKED_LEAST = 2 * 4608 * 32 + 65 * 65 * 2 }; // What the start's two meshes and its terrain take, at the least

static void on_the_level(purr_world *w)
{
    purr_local local = {0};
    purr_views views = {0};
    purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Told_local.met == 15);
    purr_local_free(&local);
}

static uint8_t *sent(const purr_world *w, const bool assets, uint32_t *size)
{
    uint8_t *bytes = purr_game_api.pack_delta(w, NULL, NULL, 0, assets, size);
    PURR_CHECK(bytes && *size);
    return bytes;
}

PURR_TEST(box3d_a_level_is_said_by_its_assets)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    static purr_world w, joined;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 30; i++) purr_world_tick(&w);
    uint32_t whole = 0, by_name = 0;
    uint8_t *all = sent(&w, false, &whole), *named = sent(&w, true, &by_name);
    printf("  a world whose level takes %d bytes or more: %u bytes, and %u by its assets\n", COOKED_LEAST, (unsigned)whole, (unsigned)by_name);
    PURR_CHECK(whole > COOKED_LEAST && by_name < 64u << 10);
    free(all);

    // A machine that never saw it makes the same world, and goes on as the first
    b3t_forget();
    PURR_REQUIRE(purr_game_api.unpack_delta(&joined, NULL, named, by_name));
    PURR_CHECK(purr_world_hash(&joined) == purr_world_hash(&w));
    on_the_level(&joined);
    for (int i = 0; i < 90; i++) {
        purr_world_tick(&w);
        purr_world_tick(&joined);
        PURR_CHECK(purr_world_hash(&joined) == purr_world_hash(&w));
    }
    // ...the same on a desktop and in a browser, either of which may name the level for the other
    printf("  its world's hash: %016llx\n", (unsigned long long)purr_world_hash(&w));
    PURR_CHECK(purr_world_hash(&w) == UINT64_C(0xa7a0afe61557364d));
    // It can say so in its turn, to whoever joins next
    uint32_t again = 0;
    uint8_t *theirs = sent(&joined, true, &again);
    PURR_CHECK(again < 64u << 10);
    free(theirs);

    // Broken on the way, it's refused, or it's another world than the hash says: never read past, nor a crash
    int refused = 0, tried = 0;
    for (uint32_t at = 0; at < by_name; at += 1 + by_name / 400) {
        uint8_t *bad = malloc(by_name);
        PURR_REQUIRE(bad != NULL);
        memcpy(bad, named, by_name);
        bad[at] ^= (uint8_t)(1u << (at % 8u));
        purr_world other = {0};
        tried++;
        const bool taken = purr_game_api.unpack_delta(&other, NULL, bad, by_name);
        if (!taken) refused++;
        else if (purr_world_hash(&other) != purr_world_hash(&w)) refused++;
        purr_world_free(&other);
        purr_world cut = {0};
        PURR_CHECK(!purr_game_api.unpack_delta(&cut, NULL, named, at));
        purr_world_free(&cut);
        free(bad);
    }
    printf("  %d of %d broken ones were refused or came out another world\n", refused, tried);
    PURR_CHECK(refused == tried);
    // Nor does one make more than a match may hold, whatever it asks for
    b3t_geometry_most(1 << 10);
    purr_world full = {0};
    PURR_CHECK(!purr_game_api.unpack_delta(&full, NULL, named, by_name));
    purr_world_free(&full);
    b3t_geometry_most(0);
    free(named);
    purr_world_free(&joined);
    purr_world_free(&w);
}

PURR_TEST(box3d_a_joiner_isnt_sent_a_level_loaded_since)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_loopback *net = purr_loopback_create(7);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.02});
    static purr_game game;
    game = purr_game_api;
    game.pure_start = true;
    const purr_server_desc sd = {.game = &game, .transports = {purr_loopback_endpoint(net, 1)}};
    purr_server *server = purr_server_create(&sd, 0);
    double now = 0;
    for (; now < 1; now += 1.0 / 60) {
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
    }
    ((purr_world *)(uintptr_t)purr_server_world(server))->Ask.more = true;
    for (; now < 3; now += 1.0 / 60) {
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
    }
    purr_local local = {0};
    purr_local_init(&local);
    const purr_client_desc cd = {.game = &game, .transport = purr_loopback_endpoint(net, 2),
                                 .server = purr_loopback_address(1), .lead = 2, .lead_frame = true};
    purr_client *client = purr_client_create(&cd, now);
    const double asked = now;
    for (; now < asked + 10 && purr_client_status_of(client).state != PURR_SESSION_CONNECTED; now += 1.0 / 60) {
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
        purr_client_update(client, now);
    }
    const purr_client_status status = purr_client_status_of(client);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
    printf("  in after %.2f s and %llu bytes, of a match that loaded %d triangles since it began\n", now - asked,
           (unsigned long long)status.world_bytes, 4608);
    PURR_CHECK(status.world_bytes < 4608 * 32 / 2);
    for (const double until = now + 2; now < until; now += 1.0 / 60) {
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
        purr_client_update(client, now);
    }
    const purr_client_status then = purr_client_status_of(client);
    PURR_CHECK(then.state == PURR_SESSION_CONNECTED && then.resyncs == 0 && then.world_resends == 0);
    purr_client_destroy(client);
    purr_local_free(&local);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}
