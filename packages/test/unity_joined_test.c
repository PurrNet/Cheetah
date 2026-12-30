// A joint to the world, in a Unity project's game that hides something (box2d/test/unity_joined.purr and box3d's, built
// with the Purr each package's unity.json adds to one). A player's world is the server's projection for it, loaded anew as
// the server's word comes, and Box2D's and Box3D's state isn't in it: every body in it is one the engine hasn't made. The
// hinge's own body stays where it was put as the match began, so the door it holds is against the same limit on every
// machine, whenever the projection was taken.

#include "unity_joined.h"
#include "purr_test.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef UNITY_JOINED_2D
#define ENGINE "2D"
#define BODY Box2D_Body
#define HAS_BODY purr_has_Box2D_Body
#define GET_BODY purr_get_Box2D_Body
static float turned(const Box2D_Body *b) { return b->angle; }
#else
#define ENGINE "3D"
#define BODY Box3D_Body
#define HAS_BODY purr_has_Box3D_Body
#define GET_BODY purr_get_Box3D_Body
static float turned(const Box3D_Body *b) { return 2.0f * atan2f(b->rotation.value.z, b->rotation.value.w); }
#endif

#define LIMIT 0.523598776f // 30 degrees

static bool find(const purr_world *w, const bool hinge, BODY *out)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_entity_alive(&w->entities, e) || !(hinge ? purr_has_Hinge(w, e) : purr_has_Door(w, e)) || !HAS_BODY(w, e)) continue;
        *out = GET_BODY(w, e);
        return true;
    }
    return false;
}

PURR_TEST(in_unity_a_joint_to_the_world_is_where_it_began_in_a_players_world)
{
    static purr_world server;
    purr_world_init(&server, 1.0f / 60.0f);
    BODY began = {0}, door = {0}, hinge = {0};
    for (int i = 0; i < 3; i++) purr_world_tick(&server);
    PURR_REQUIRE(find(&server, true, &began));
    PURR_CHECK(fabsf(began.position.x - 2) < 1e-4f && fabsf(began.position.y - 4) < 1e-4f);
    float worst = 0;
    for (int t = 0; t < 90; t++) {
        // The world as the server has it for a player now, and its next ten ticks as that player's machine has them
        uint32_t size = 0;
        uint8_t *bytes = purr_game_api.client_state(&server, purr_player_from_index(0), &size);
        static purr_world client;
        PURR_REQUIRE(bytes && purr_game_api.load_client_state(&client, bytes, size));
        free(bytes);
        PURR_REQUIRE(find(&client, true, &hinge));
        PURR_CHECK(hinge.id == 0); // One the engine hasn't made
        for (int i = 0; i < 10; i++) purr_world_tick(&client);
        PURR_REQUIRE(find(&client, true, &hinge) && find(&client, false, &door));
        PURR_CHECK(hinge.id != 0);
        const float off = fmaxf(fabsf(turned(&hinge) - turned(&began)),
                                fmaxf(fabsf(hinge.position.x - began.position.x), fabsf(hinge.position.y - began.position.y)));
        if (off > worst) worst = off;
        PURR_CHECK(fabsf(turned(&door)) < LIMIT + 0.02f);
        purr_world_free(&client);
        purr_world_tick(&server);
    }
    PURR_REQUIRE(find(&server, true, &hinge) && find(&server, false, &door));
    printf("    " ENGINE ": the door is %.4f radians from where it began, its hinge's body at most %.6f off in a player's world\n",
           turned(&door), worst);
    PURR_CHECK(fabsf(fabsf(turned(&door)) - LIMIT) < 0.02f); // The motor has it at the limit
    PURR_CHECK(worst == 0);
    purr_world_free(&server);
}
