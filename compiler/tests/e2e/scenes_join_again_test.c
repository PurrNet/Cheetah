#include "game.h"
#include "purr/debug.h"
#include "purr_test.h"

#include <string.h>

// The game's errors heard, as Unity's Console hears them (purr_debug_log_to)
static int kept_under;
static int ribbon_under; // ...and in the front end's words Scene.Keep was given

static void heard(const int kind, const char *text, const char *file, const int line)
{
    (void)file;
    (void)line;
    if (kind == PURR_DEBUG_ERROR && strstr(text, "Scene.Keep can't keep an entity that is under another entity")) kept_under++;
    if (kind == PURR_DEBUG_ERROR && strcmp(text, "Ribbon (res://ribbon.gd:4) keeps itself with reparent(get_tree().root), but it is under another node") == 0) ribbon_under++;
}

// Two players in an arena whose spawner makes each a body; the arena loaded again with Scene.JoinAgain: the old bodies
// go with it, each player gets one body in the new arena the tick after, and the handler outside the scene is told
// of each player once. The manager the first arena kept is still there, told of each player once, and the copy the
// new arena made destroyed itself.
static void two_players(purr_world *w)
{
    purr_world_init(w, 1.0f / 60.0f);
    purr_world_player_joined(w, purr_player_from_index(0));
    purr_world_player_joined(w, purr_player_from_index(1));
    purr_world_tick(w);
}

PURR_TEST(scenes_join_again_makes_the_new_scene_hear_each_player)
{
    purr_world w = {0};
    purr_debug_log_to(heard);
    two_players(&w);
    purr_debug_log_to(NULL);
    // The badge under the manager asked to be kept: the game's error, said once while the game is loaded (whichever
    // test runs first says it), and it stays under the manager
    PURR_CHECK(kept_under == 1 && ribbon_under == 1);
    PURR_CHECK(w.Stats.arenas == 1 && w.Stats.spawners == 1);
    PURR_CHECK(w.Stats.counted == 2 && w.Stats.bodies == 2 && w.Stats.heardAgain == 0);
    PURR_CHECK(w.Stats.managers == 1 && !purr_entity_is_null(w.Stats.kept));
    const purr_entity kept = w.Stats.kept;
    // The spawner's two tasks, one a player, each a count a tick
    int ticking = w.Stats.ticking;
    purr_world_tick(&w);
    PURR_CHECK(w.Stats.ticking == ticking + 2);

    w.Stats.step = 1;
    purr_world_tick(&w); // The switch, at the tick's end: the arena and its bodies go, a new one loads
    PURR_CHECK(w.Stats.arenas == 2 && w.Stats.spawners == 2);
    PURR_CHECK(w.Stats.bodiesGone == 2 && w.Stats.bodies == 2);
    purr_world_tick(&w); // Its players join it, before anything this tick sends
    PURR_CHECK(w.Stats.heardAgain == 2 && w.Stats.bodies == 4);
    PURR_CHECK(w.Stats.counted == 2); // Outside the scene: told once a player
    // The arena (the switch took Main too), its spawner, the two bodies, and the manager kept with its badge and ribbon
    PURR_CHECK(purr_world_entity_count(&w) == 7);
    PURR_CHECK(w.Stats.managers == 2 && w.Stats.managersGone == 1); // The new arena's copy went
    PURR_CHECK(purr_entity_alive(&w.entities, kept) && purr_entity_equal(w.Stats.kept, kept));
    // The old spawner's tasks ended with it; the new one's two count
    ticking = w.Stats.ticking;
    purr_world_tick(&w);
    PURR_CHECK(w.Stats.heardAgain == 2 && w.Stats.bodies == 4); // Once
    PURR_CHECK(w.Stats.ticking == ticking + 2);
    PURR_CHECK(purr_get_Manager(&w, kept).joins == 2); // Kept, so told of each player once
    // Out from under the first arena's entity (whose unload takes what is under it), where it was in the world, with
    // what is under it
    PURR_CHECK(purr_get_Transform(&w, kept).localPosition.y == 2.0f);
    PURR_CHECK(purr_entity_alive(&w.entities, w.Stats.badge));

    // A player who left isn't in the match, and doesn't join again
    purr_world_player_left(&w, purr_player_from_index(1));
    purr_world_tick(&w);
    w.Stats.step = 1;
    purr_world_tick(&w);
    purr_world_tick(&w);
    PURR_CHECK(w.Stats.heardAgain == 3 && w.Stats.bodies == 5);
    // Joining a new scene is no return: whoever is told of a player there hasn't heard of them, nor kept anything
    PURR_CHECK(w.Stats.againReturned == 0 && w.Stats.returned == 0);
    purr_world_player_joined(&w, purr_player_from_index(1)); // This is one
    purr_world_tick(&w);
    PURR_CHECK(w.Stats.counted == 3 && w.Stats.returned == 1);
    purr_world_free(&w);
}

// A snapshot taken before the restart, or between the switch and the join (the scene to join waits in it), runs the
// same ticks to the same world: a rollback across a restart is undone by its snapshot
PURR_TEST(scenes_join_again_is_the_same_from_a_snapshot)
{
    purr_world a = {0}, b = {0}, c = {0};
    purr_debug_log_to(heard);
    two_players(&a);
    purr_debug_log_to(NULL);
    PURR_CHECK(kept_under == 1);
    a.Stats.step = 1;
    purr_world_copy(&b, &a); // Before the restart's tick
    purr_world_tick(&a);
    purr_world_copy(&c, &a); // After the switch, before the join
    PURR_CHECK(purr_world_hash(&a) != purr_world_hash(&b));
    for (int i = 0; i < 3; i++) {
        purr_world_tick(&a);
        purr_world_tick(&c);
        PURR_REQUIRE(purr_world_hash(&a) == purr_world_hash(&c));
    }
    for (int i = 0; i < 4; i++) purr_world_tick(&b);
    PURR_CHECK(purr_world_hash(&a) == purr_world_hash(&b));
    PURR_CHECK(b.Stats.bodies == 4 && b.Stats.heardAgain == 2 && c.Stats.bodies == 4);
    purr_world_free(&a);
    purr_world_free(&b);
    purr_world_free(&c);
}
