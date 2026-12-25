#include <stdio.h>
#include <string.h>

#include "level.h"
#include "purr/time.h"
#include "purr_test.h"

// What a level's collision mesh costs once it's there: nothing a tick copies, nothing a joiner is sent, and nothing a
// rewound query lists, whatever moves on it.
void b3t_check(bool enabled, bool whenever);
void b3t_forget(void);
uint64_t b3t_copied(void);
uint64_t b3t_marked(void);
void b3t_images(int32_t *whole, int32_t *in_parts);

enum {
    PAGE = 16 << 10,
    LEVEL_BYTES = 32768 * 32, // The least 32,768 triangles take as Box3D has them: their corners' numbers and a tree over them
};

int64_t level_clock(void) { return (int64_t)purr_time_now_ns(); }

static const Told_local *ask(purr_world *w, purr_local *local)
{
    purr_views views = {0};
    w->Ask.time = (ViewTime){.tick = w->Time.tick - 6, .alpha = 0.5f, .valid = true};
    purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, local, &views);
    return &local->Told_local;
}

PURR_TEST(box3d_a_level_isnt_copied_where_everything_moves)
{
    b3t_check(true, false); // Every page left out is compared with the world's
    b3t_forget();
    static purr_world w, before;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 20; i++) purr_world_tick(&w);
    int32_t whole[2], parts[2];
    b3t_images(&whole[0], &parts[0]);
    const uint64_t copied = b3t_copied(), marked = b3t_marked();
    enum { TICKS = 40 };
    for (int i = 0; i < TICKS; i++) purr_world_tick(&w);
    b3t_images(&whole[1], &parts[1]);
    const double each = (double)(b3t_copied() - copied) / TICKS;
    printf("  48 bodies moving on 32,768 triangles: %.1f pages copied a tick (%.0f KB) in %d ticks written whole and %d in parts\n",
           each, each * PAGE / 1024, (int)(whole[1] - whole[0]), (int)(parts[1] - parts[0]));
    PURR_CHECK(whole[1] - whole[0] == TICKS); // More than half is awake: everything is said to have changed...
    PURR_CHECK(each * PAGE < LEVEL_BYTES);    // ...but the level
    PURR_CHECK((b3t_marked() - marked) * PAGE < (uint64_t)LEVEL_BYTES * TICKS); // ...which isn't compared either

    // Back and on again, with the level left where it was
    purr_world_copy(&before, &w);
    uint64_t went[12];
    for (int i = 0; i < 12; i++) {
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
    }
    for (int i = 0; i < 12; i++) {
        purr_world_tick(&before);
        PURR_CHECK(purr_world_hash(&before) == went[i]);
    }
    // The level goes, and the world before it did comes back
    purr_world_copy(&before, &w);
    w.Ask.drop = true;
    for (int i = 0; i < 6; i++) purr_world_tick(&w);
    for (int i = 0; i < 6; i++) purr_world_tick(&before);
    purr_world_free(&w);
    purr_world_free(&before);
    b3t_check(false, false);
}

PURR_TEST(box3d_a_joiner_isnt_sent_the_level)
{
    purr_loopback *net = purr_loopback_create(7);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.02});
    // As purr builds a game: a match with Box3D in it can be started by whoever joins it (package_modes_test.mjs).
    // Compiled from this checkout Box3D is a package like another's, whose C the compiler can't answer for
    // (keeps_nothing in check.c)
    static purr_game game;
    game = purr_game_api;
    game.pure_start = true;
    const purr_server_desc sd = {.game = &game, .transports = {purr_loopback_endpoint(net, 1)}};
    purr_server *server = purr_server_create(&sd, 0);
    double now = 0;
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
    printf("  in after %.2f s and %llu bytes of the world, whose level has 32,768 triangles\n", now - asked,
           (unsigned long long)status.world_bytes);
    PURR_CHECK(status.world_bytes < LEVEL_BYTES / 4);
    // ...and it goes on as the server does, on the level it made itself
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

PURR_TEST(box3d_a_rewound_query_meets_the_level_as_the_world_does)
{
    static purr_world w;
    purr_local local = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 10; i++) purr_world_tick(&w);
    w.Ask.compare = true;
    const Told_local *t = ask(&w, &local);
    printf("  %d questions, %d of them met something, %d came out otherwise\n", (int)t->asked, (int)t->met, (int)t->differ);
    PURR_CHECK(t->prepared && t->target && t->asked == 2000 && t->met > 400 && t->differ == 0);
    w.Ask.compare = false;
    w.Ask.bench = 1000;
    t = ask(&w, &local);
    printf("  a rewound scene on 32,768 triangles: %.3f ms to prepare, and %.2f us a ray through it\n",
           (double)t->prepareNs / 1e6, (double)t->rayNs / 1e6);
    // One kept past its tick asks the world for the level: it's met while it's there
    PURR_CHECK(t->dropped);
    w.Ask.drop = true;
    purr_world_tick(&w);
    purr_world_tick(&w);
    t = ask(&w, &local);
    PURR_CHECK(!t->dropped);
    purr_world_free(&w);
    purr_local_free(&local);
}
