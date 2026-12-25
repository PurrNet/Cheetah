#include "game.h"
#include "purr/hosting.h"
#include "purr/platform.h"
#include "purr/time.h"

#include <stdio.h>
#include <string.h>

// A player of a sharded world on a dedicated server (purr_serve --shards 2,
// platform/tests/server_pack.mjs): let in at its front, match 0, by UDP or
// through the server's room, it follows its avatar into the left region's
// match, then walks it right across the border into the right region's, each
// a match it's let into over the one connection it joined by.

// Walking right, from when it plays where its avatar is, in the left region, until the avatar is at x = 12: by where
// it is, not for so long, since on a loaded machine ticks and their inputs come late and a walk of three seconds
// fell short of the border (x = 9.73) or never began (x = -12)
static bool walking;

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    *(Controls *)input = (Controls){.move = {walking ? 1.0f : 0.0f, 0.0f}};
}

// The avatar in the world this machine plays in, if that world owns it
static bool avatar(const purr_session *s, Avatar *found)
{
    const purr_world *w = purr_session_world(s);
    int owned = 0;
    for (uint32_t index = 0; w && index < w->entities.next_unused; index++) {
        if (!w->entities.page[index >> PURR_ENTITY_PAGE_SHIFT]) {
            index |= (1u << PURR_ENTITY_PAGE_SHIFT) - 1u;
            continue;
        }
        const purr_entity e = purr_entity_in_slot(&w->entities, index);
        if (purr_entity_is_null(e) || !purr_has_Avatar(w, e) || purr_has_purr_ghost(w, e)) continue;
        *found = purr_get_Avatar(w, e);
        owned++;
    }
    return owned == 1;
}

int main(const int argc, char **argv)
{
    if (argc != 2) return 2;
    const char *address = argv[1];
    const bool room = strlen(address) == PURR_ROOM_CODE_LENGTH;
    purr_transport transport;
    purr_address server;
    if (!(room ? purr_platform_room_join(address, &transport, &server)
               : purr_platform_resolve(address, 7777, &server) && purr_platform_udp_open(0, &transport))) return 2;
    double now = (double)purr_time_now_ns() * 1e-9;
    purr_hosting_client_desc d = {.transport = transport, .server = server, .nonce = purr_platform_entropy(), .secure = room};
    memcpy(d.simulation, purr_game_api.simulation, 32);
    purr_hosting_client *admission = purr_hosting_client_create(&d, now);
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .sample = sample,
                                                               .entropy = purr_platform_entropy});
    if (!admission || !s) return 2;
    // A limit, not a wait: it ends as soon as the avatar is where it should be. Through a room on a loaded machine the
    // connection alone has taken ten seconds (1 to 2 s between its steps), where it takes one alone
    const double deadline = now + 45.0;
    bool joined = false, ok = false;
    Avatar a = {0};
    double frame = 0.0, stopped = 0.0;
    float stood = 0.0f;
    while (now < deadline) {
        now = (double)purr_time_now_ns() * 1e-9;
        // A frame at a time, as a host updates: every update sends, and a
        // hosted world's router allows each admission so many a second
        if (now - frame < 1.0 / 60.0) {
            purr_yield();
            continue;
        }
        frame = now;
        purr_hosting_client_update(admission, now);
        if (purr_hosting_client_result(admission) > PURR_HOSTING_ACCEPTED) {
            fprintf(stderr, "sharded server client: not let in (%d)\n", (int)purr_hosting_client_result(admission));
            break;
        }
        if (!joined && purr_hosting_client_result(admission) == PURR_HOSTING_ACCEPTED) {
            purr_session_join(s, purr_hosting_client_transport(admission), purr_hosting_client_address(admission), now);
            joined = true;
        }
        purr_session_update(s, now);
        // Once it plays where its avatar is, in the left region, it walks
        // right 24 units, from x = -12 to 12, across the border at x = 0
        if (stopped == 0.0 && !walking && avatar(s, &a) && a.position.x < 0.0f) walking = true;
        if (walking && avatar(s, &a) && a.position.x >= 12.0f) {
            walking = false;
            stopped = now;
        }
        // Once the avatar has stood still for a second, however far a stop that came late let it walk on: it plays in the right region's match, where its avatar
        // is, connected, never having been sent the world whole again
        if (stopped != 0.0 && avatar(s, &a) && a.position.x != stood) {
            stood = a.position.x;
            stopped = now;
        }
        if (stopped != 0.0 && now > stopped + 1.0) {
            const purr_session_status status = purr_session_status_of(s);
            ok = avatar(s, &a) && a.position.x > 10.0f
              && status.client.state == PURR_SESSION_CONNECTED && status.client.resyncs == 0 && status.client.world_resends == 0;
            if (ok || status.client.resyncs != 0 || status.client.world_resends != 0) break;
        }
        purr_yield();
    }
    fprintf(stderr, "sharded server client%s: %s (avatar at x = %.2f)\n", room ? " by room" : "", ok ? "ok" : "FAILED",
            (double)a.position.x);
    purr_session_destroy(s);
    purr_hosting_client_destroy(admission);
    return ok ? 0 : 1;
}
