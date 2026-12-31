#include "game.h"
#include "purr_test.h"
#include "shown_test.h"

static purr_world world;
static purr_local local;
static purr_views views;

// The Main scene is slot 0, and its Setup spawns these in order.
static purr_entity FIRST;  // A body owned by player 0, at x = 1
static purr_entity SECOND; // A body owned by player 1, at x = 2
// x = 3: a body with no Owner. x = 4: one whose Owner is no player. Then player 0's flag.

static void start(void)
{
    purr_world_init(&world, 1.0f);
    FIRST = purr_entity_in_slot(&world.entities, 1);
    SECOND = purr_entity_in_slot(&world.entities, 2);
    purr_world_tick(&world);
    purr_local_init(&local);
}

// A frame on the machine of player `index`.
static void frame_between(const purr_world *previous, const float alpha, const int32_t index)
{
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(index), 0, false, false, "");
    local.Tally.mine = 0;
    local.Tally.rest = 0;
    shown_reset();
    purr_frame(&world, previous, alpha, NULL, NULL, 1.0f, &local, &views);
}

static void frame_as(const int32_t index)
{
    frame_between(NULL, 1.0f, index);
}

PURR_TEST(ownership_with_runs_for_this_players_entities)
{
    start();
    frame_as(0);
    PURR_CHECK(shown_of(SHOWN_CIRCLE) == 1 && shown_at(SHOWN_CIRCLE, 1.0f));
    frame_as(1);
    PURR_CHECK(shown_of(SHOWN_CIRCLE) == 1 && shown_at(SHOWN_CIRCLE, 2.0f));
    frame_as(2); // A player who owns nothing
    PURR_CHECK(shown_of(SHOWN_CIRCLE) == 0);
}

PURR_TEST(ownership_without_runs_for_every_other_entity)
{
    start();
    // Another player's, nobody's, and the one with no Owner
    frame_as(0);
    PURR_CHECK(shown_of(SHOWN_RECT) == 3);
    PURR_CHECK(shown_at(SHOWN_RECT, 2.0f) && shown_at(SHOWN_RECT, 3.0f) && shown_at(SHOWN_RECT, 4.0f));
    frame_as(1);
    PURR_CHECK(shown_of(SHOWN_RECT) == 3);
    PURR_CHECK(shown_at(SHOWN_RECT, 1.0f) && shown_at(SHOWN_RECT, 3.0f) && shown_at(SHOWN_RECT, 4.0f));
    frame_as(2);
    PURR_CHECK(shown_of(SHOWN_RECT) == 4);
}

PURR_TEST(ownership_beside_other_filters)
{
    start();
    // `with Owner, without ownership`: an Owner, and not this player
    frame_as(0);
    PURR_CHECK(shown_of(SHOWN_WIRE_CIRCLE) == 2);
    PURR_CHECK(shown_at(SHOWN_WIRE_CIRCLE, 2.0f) && shown_at(SHOWN_WIRE_CIRCLE, 4.0f));
    frame_as(2);
    PURR_CHECK(shown_of(SHOWN_WIRE_CIRCLE) == 3 && !shown_at(SHOWN_WIRE_CIRCLE, 3.0f));

    // `with ownership, without Concealed`: a sparse component's rows too
    frame_as(1);
    PURR_CHECK(shown_of(SHOWN_LINE) == 1 && shown_at(SHOWN_LINE, 2.0f));
    world.Trick.hide = true;
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Concealed(&world, SECOND));
    frame_as(1);
    PURR_CHECK(shown_of(SHOWN_LINE) == 0);
    PURR_CHECK(shown_of(SHOWN_CIRCLE) == 1); // Still its own
    frame_as(0);
    PURR_CHECK(shown_of(SHOWN_LINE) == 1 && shown_at(SHOWN_LINE, 1.0f));
}

PURR_TEST(ownership_beside_the_owner_as_a_parameter)
{
    start();
    frame_as(0);
    PURR_REQUIRE(shown_of(SHOWN_WIRE_RECT) == 1 && shown_at(SHOWN_WIRE_RECT, 1.0f));
    PURR_CHECK(shown_at(SHOWN_WIRE_RECT, 1.0f)->b.x == 10.0f);
    frame_as(1);
    PURR_REQUIRE(shown_of(SHOWN_WIRE_RECT) == 1 && shown_at(SHOWN_WIRE_RECT, 2.0f));
    PURR_CHECK(shown_at(SHOWN_WIRE_RECT, 2.0f)->b.x == 20.0f);
}

PURR_TEST(ownership_alone_runs_once_for_each_entity)
{
    start();
    // Six entities: four bodies, player 0's flag, and the scene
    frame_as(0);
    PURR_CHECK(local.Tally.mine == 2 && local.Tally.rest == 4);
    frame_as(1);
    PURR_CHECK(local.Tally.mine == 1 && local.Tally.rest == 5);
    frame_as(2);
    PURR_CHECK(local.Tally.mine == 0 && local.Tally.rest == 6);
}

PURR_TEST(ownership_follows_the_owner)
{
    start();
    frame_as(1);
    PURR_CHECK(shown_of(SHOWN_CIRCLE) == 1);
    // The first body changes hands
    PURR_REQUIRE(purr_set_Owner(&world, FIRST, (Owner){.player = purr_player_from_index(1)}));
    frame_as(1);
    PURR_CHECK(shown_of(SHOWN_CIRCLE) == 2 && shown_at(SHOWN_CIRCLE, 1.0f) && shown_at(SHOWN_CIRCLE, 2.0f));
    PURR_CHECK(shown_of(SHOWN_RECT) == 2);
    frame_as(0);
    PURR_CHECK(shown_of(SHOWN_CIRCLE) == 0 && shown_of(SHOWN_RECT) == 4);
    PURR_CHECK(local.Tally.mine == 1); // Its flag
}

PURR_TEST(ownership_views_blend_like_any_other)
{
    start();
    static purr_world before;
    purr_world_copy(&before, &world);
    purr_world_tick(&world);
    frame_between(&before, 0.5f, 0);
    PURR_REQUIRE(shown_of(SHOWN_CIRCLE) == 1 && shown_at(SHOWN_CIRCLE, 1.0f));
    PURR_CHECK(shown_at(SHOWN_CIRCLE, 1.0f)->a.y == 1.5f);
    PURR_CHECK(shown_of(SHOWN_RECT) == 3);
    purr_world_free(&before);
}

PURR_TEST(ownership_views_wait_for_a_match)
{
    start();
    purr_local_set_session(&local, PURR_SESSION_OFFLINE, (purr_player_id){0}, 0, false, false, "");
    shown_reset();
    purr_frame(NULL, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(shown_count == 0);
    PURR_CHECK(local.Tally.mine == 0 && local.Tally.rest == 0);
}

// `ownership` as a singleton's name, a field's, a parameter's and a local's.
PURR_TEST(ownership_is_a_name_everywhere_else)
{
    start();
    PURR_CHECK(local.ownership_.ownership == 3);
    frame_as(0);
    PURR_CHECK(local.Tally.share == 15);
}
