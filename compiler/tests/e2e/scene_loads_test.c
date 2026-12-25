#include "game.h"
#include "purr_test.h"

#include <string.h>

static void begin(purr_world *w)
{
    memset(w, 0, sizeof *w);
    purr_world_init(w, 1.0f / 60.0f);
    purr_world_player_joined(w, purr_player_from_index(1));
    purr_world_player_joined(w, purr_player_from_index(2));
    purr_world_tick(w);
}

static void step(purr_world *w, const int which)
{
    w->Log.step = which;
    purr_world_tick(w); // Asked for, and done at its end
    purr_world_tick(w); // The players join it
}

PURR_TEST(scene_loads_opens_a_scene_in_place_of_every_other_and_each_player_joins_it)
{
    purr_world w;
    begin(&w);
    PURR_CHECK(w.Log.bodies == 2 && w.Log.last == 0 && w.SceneLoads_Scenes.current == 0 && w.SceneLoads_Scenes.loadedAt == 0.0f);
    step(&w, 1);
    PURR_CHECK(w.SceneLoads_Scenes.current == 1 && w.SceneLoads_Scenes.loadedAt > 0.0f);
    PURR_CHECK(w.Log.gone == 2 && w.Log.bodies == 4 && w.Log.last == 1);
    const float at = w.SceneLoads_Scenes.loadedAt;
    step(&w, 2); // The same again: a fresh one
    PURR_CHECK(w.SceneLoads_Scenes.current == 1 && w.SceneLoads_Scenes.loadedAt > at);
    PURR_CHECK(w.Log.gone == 4 && w.Log.bodies == 6 && w.Log.last == 1);
    step(&w, 6); // And back to where it began
    PURR_CHECK(w.SceneLoads_Scenes.current == 0 && w.Log.gone == 6 && w.Log.last == 0);
    const int bodies = w.Log.bodies;
    step(&w, 7); // A number no scene has opens nothing
    PURR_CHECK(w.SceneLoads_Scenes.current == 0 && w.Log.gone == 6 && w.Log.bodies == bodies);
    purr_world_free(&w);
}

PURR_TEST(scene_loads_loads_one_beside_the_others_once)
{
    purr_world w;
    begin(&w);
    step(&w, 3); // Two asked for in a tick: each in its turn, and the last stays
    PURR_CHECK(w.SceneLoads_Scenes.current == 4 && w.Log.last == 4 && purr_world_entity_count(&w) == 4);
    const int bodies = w.Log.bodies;
    step(&w, 4);
    PURR_CHECK(w.Log.shops == 1 && w.SceneLoads_Scenes.current == 4 && w.Log.bodies == bodies);
    step(&w, 5);
    PURR_CHECK(w.SceneLoads_Scenes.current == 4 && purr_world_entity_count(&w) == 4);
    step(&w, 1);
    step(&w, 8);
    PURR_CHECK(w.SceneLoads_Scenes.current == 4);
    purr_world_free(&w);
}

PURR_TEST(scene_loads_knows_who_started_the_match)
{
    purr_world w;
    begin(&w);
    step(&w, 9);
    PURR_CHECK(w.Log.first && !w.Log.second);
    purr_world_free(&w);
}
