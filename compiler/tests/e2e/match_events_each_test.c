#include "game.h"
#include "purr_test.h"

#include <string.h>

static void begin(purr_world *w)
{
    memset(w, 0, sizeof *w);
    purr_world_init(w, 1.0f / 60.0f);
    purr_world_tick(w);
}

PURR_TEST(match_events_each_runs_for_every_entity_the_handler_takes)
{
    purr_world w;
    begin(&w);
    purr_world_player_joined(&w, purr_player_from_index(2));
    purr_world_tick(&w);
    PURR_CHECK(w.Log.order == 1239); // In the entities' order: not the quiet post, nor the deaf one
    PURR_CHECK(purr_get_Post(&w, w.Log.one).joins == 1 && purr_get_Post(&w, w.Log.ten).joins == 1);
    PURR_CHECK(purr_get_Post(&w, w.Log.four).joins == 0 && purr_get_Post(&w, w.Log.five).joins == 0);
    const purr_str said = purr_text_view(purr_get_Post(&w, w.Log.two).last);
    PURR_CHECK(said.bytes == 23 && memcmp(said.ptr, "player PlayerID(2) at 2", 23) == 0);
    PURR_CHECK(w.Log.guests == 4);
    purr_world_player_left(&w, purr_player_from_index(2));
    purr_world_tick(&w);
    PURR_CHECK(w.Log.total == 1 + 2 + 3 + 5 + 9); // One that only reads, by `this`
    purr_world_free(&w);
}

PURR_TEST(match_events_each_starts_a_task_for_each_and_a_sent_one_is_its_entitys_alone)
{
    purr_world w;
    begin(&w);
    w.Log.step = 1;
    purr_world_tick(&w);
    PURR_CHECK(w.Log.counted == 1);
    PURR_CHECK(purr_get_Post(&w, w.Log.one).rings == 1 && purr_get_Post(&w, w.Log.ten).rings == 1 && purr_get_Post(&w, w.Log.one).waited == 0);
    for (int i = 0; i < 3; i++) purr_world_tick(&w);
    PURR_CHECK(purr_get_Post(&w, w.Log.one).waited == 1 && purr_get_Post(&w, w.Log.five).waited == 1);
    w.Log.step = 2;
    purr_world_tick(&w);
    PURR_CHECK(w.Log.counted == 2);
    PURR_CHECK(purr_get_Post(&w, w.Log.two).rings == 11 && purr_get_Post(&w, w.Log.one).rings == 1);
    purr_world_free(&w);
}

PURR_TEST(match_events_each_hears_a_player_join_its_own_scene_again)
{
    purr_world w;
    begin(&w);
    purr_world_player_joined(&w, purr_player_from_index(0));
    purr_world_tick(&w);
    PURR_CHECK(w.Log.guests == 4 && w.Log.gone == 0);
    const purr_entity old = w.Log.ten;
    w.Log.step = 3;
    purr_world_tick(&w); // Every scene goes, and what its posts made
    PURR_CHECK(w.Log.gone == 4 && !purr_entity_alive(&w.entities, old));
    purr_world_tick(&w);
    PURR_CHECK(purr_get_Post(&w, w.Log.ten).joins == 1 && w.Log.guests == 5);
    purr_world_free(&w);
}
