#include "game.h"
#include "purr_test.h"

#include "purr/debug.h"
#include <string.h>

#define SAME(a, b) purr_entity_equal((a), (b))
#define ALIVE(e) purr_entity_alive(&w.entities, (e))

static int under_said, unloaded_said, errors_said;

static void heard(const int kind, const char *text, const char *file, const int line)
{
    (void)file;
    (void)line;
    if (kind != PURR_DEBUG_ERROR) return;
    errors_said++;
    if (strcmp(text, "Lid (Crate.cs:4) is under Crate") == 0) under_said++;
    if (strcmp(text, "Crate (Crate.cs:9) asked for a scene that isn't loaded") == 0) unloaded_said++;
}

static void act(purr_world *w, const int what)
{
    w->Probe.act = what;
    purr_world_tick(w);
    purr_world_tick(w); // Looks
}

static void begin(purr_world *w)
{
    purr_world_init(w, 1.0f / 60.0f);
    purr_world_tick(w);
    act(w, 1);
    act(w, 2);
    PURR_CHECK(purr_entity_alive(&w->entities, w->Probe.beside) && purr_entity_alive(&w->entities, w->Probe.plain));
    PURR_CHECK(SAME(w->Probe.boxScene, w->Probe.begun) && SAME(w->Probe.underScene, w->Probe.begun));
}

PURR_TEST(scene_move_leaves_the_old_scene_and_goes_with_the_new)
{
    purr_world w = {0};
    begin(&w);
    const purr_float3 at = w.Probe.at, under = w.Probe.underAt;
    PURR_CHECK(at.x == 13.0f && under.y == 1.0f);
    act(&w, 3);
    PURR_CHECK(SAME(w.Probe.boxScene, w.Probe.beside) && SAME(w.Probe.underScene, w.Probe.beside));
    PURR_CHECK(SAME(w.Probe.boxParent, w.Probe.besideContainer));
    PURR_CHECK(SAME(w.Probe.underParent, w.Probe.box));
    // Where it was in the world, though the scene's objects are elsewhere
    PURR_CHECK(w.Probe.at.x == at.x && w.Probe.at.y == at.y && w.Probe.at.z == at.z);
    PURR_CHECK(w.Probe.underAt.x == under.x && w.Probe.underAt.y == under.y && w.Probe.underAt.z == under.z);
    act(&w, 6);
    PURR_CHECK(!ALIVE(w.Probe.begun) && ALIVE(w.Probe.box) && ALIVE(w.Probe.under) && !ALIVE(w.Probe.loose));
    act(&w, 7);
    PURR_CHECK(!ALIVE(w.Probe.beside) && !ALIVE(w.Probe.box) && !ALIVE(w.Probe.under));
    purr_world_free(&w);
}

PURR_TEST(scene_move_to_a_scene_with_no_container_or_with_no_transform)
{
    purr_world w = {0};
    begin(&w);
    act(&w, 4);
    PURR_CHECK(SAME(w.Probe.boxScene, w.Probe.plain) && w.Probe.at.x == 13.0f);
    act(&w, 3); // ...and on to another
    PURR_CHECK(SAME(w.Probe.boxScene, w.Probe.beside) && w.Probe.at.x == 13.0f);
    act(&w, 5);
    PURR_CHECK(SAME(w.Probe.looseScene, w.Probe.beside));
    act(&w, 6);
    PURR_CHECK(ALIVE(w.Probe.box) && ALIVE(w.Probe.loose));
    act(&w, 7);
    PURR_CHECK(!ALIVE(w.Probe.box) && !ALIVE(w.Probe.loose));
    purr_world_free(&w);
}

PURR_TEST(scene_move_leaves_what_it_cannot_move)
{
    purr_world w = {0};
    begin(&w);
    purr_debug_log_to(heard);
    act(&w, 8); // Under another
    PURR_CHECK(SAME(w.Probe.underScene, w.Probe.begun) && SAME(w.Probe.underParent, w.Probe.box));
    act(&w, 9); // Into what isn't a scene
    act(&w, 11); // Into none, in the core's words
    purr_debug_log_to(NULL);
    PURR_CHECK(under_said == 1 && unloaded_said == 1 && errors_said == 3);
    PURR_CHECK(SAME(w.Probe.boxScene, w.Probe.begun));
    act(&w, 10);
    PURR_CHECK(ALIVE(w.Probe.beside) && purr_entity_is_null(w.Probe.besideParent));
    act(&w, 6);
    PURR_CHECK(ALIVE(w.Probe.beside) && !ALIVE(w.Probe.box));
    act(&w, 3); // Gone already
    purr_world_free(&w);
}

PURR_TEST(scene_move_takes_a_kept_entity_back_into_a_scene)
{
    purr_world w = {0};
    begin(&w);
    act(&w, 12);
    PURR_CHECK(purr_entity_is_null(w.Probe.boxScene));
    act(&w, 3);
    PURR_CHECK(SAME(w.Probe.boxScene, w.Probe.beside) && SAME(w.Probe.underScene, w.Probe.beside));
    act(&w, 7);
    PURR_CHECK(!ALIVE(w.Probe.box) && !ALIVE(w.Probe.under) && ALIVE(w.Probe.begun));
    purr_world_free(&w);
}

PURR_TEST(scene_move_of_an_entity_destroyed_first_does_nothing)
{
    purr_world w = {0};
    begin(&w);
    act(&w, 13);
    PURR_CHECK(!ALIVE(w.Probe.box) && !ALIVE(w.Probe.under) && ALIVE(w.Probe.beside));
    purr_world_free(&w);
}

// A machine that goes back to before the move has it in its old scene, and moved again it is the same world
PURR_TEST(scene_move_is_undone_by_a_snapshot)
{
    purr_world w = {0}, before = {0};
    begin(&w);
    purr_world_init(&before, 1.0f / 60.0f);
    purr_world_copy(&before, &w);
    act(&w, 3);
    const uint64_t moved = purr_world_hash(&w);
    purr_world_copy(&w, &before);
    PURR_CHECK(purr_world_hash(&w) == purr_world_hash(&before) && purr_world_hash(&w) != moved);
    act(&w, 3);
    PURR_CHECK(purr_world_hash(&w) == moved && SAME(w.Probe.boxScene, w.Probe.beside));
    purr_world_free(&before);
    purr_world_free(&w);
}
