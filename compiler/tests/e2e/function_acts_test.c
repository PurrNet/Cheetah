#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#include "entity_order_test.h"

static purr_local local;
static purr_views views;
static purr_devices devices;

// A pool of one thread that says it has four: a system that splits its
// entities runs them in pieces, each recording into a queue of its own.
static void work(void *self, void (*run)(void *, uint32_t), void *context)
{
    (void)self;
    run(context, 0u);
}

static int32_t heard(const purr_world *w, const int32_t at)
{
    return *(const int32_t *)purr_list_read(&w->heap, w->Tally.order, (uint32_t)at, sizeof(int32_t));
}

static void check_heard(const purr_world *w, const int32_t *want, const int32_t count)
{
    PURR_REQUIRE((int32_t)purr_list_count(w->Tally.order) == count);
    for (int32_t i = 0; i < count; i++) PURR_CHECK(heard(w, i) == want[i]);
}

static void frame(const purr_world *w)
{
    purr_views_begin(&views, &devices);
    purr_frame(w, NULL, 1, w, NULL, 1.0f, &local, &views);
}

PURR_TEST(function_acts_record_in_the_order_written)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f);
    purr_world_tick(&w);
    // Order's own sends and its functions', a sum's calls left to right, and a block's between its function's
    static const int32_t first[] = {10, 11, 12, 1, 2, 3, 7, 20, 30, 21, 30};
    check_heard(&w, first, 11);
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&w.heap, w.Tally.last)), "said") == 0);
    purr_world_free(&w);
}

PURR_TEST(function_acts_from_methods_tasks_and_handlers)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f);
    purr_world_tick(&w);
    PURR_CHECK(purr_world_entity_count(&w) == 305); // Main, the arena and its two crates, the enemy, 300 scouts
    purr_world_tick(&w);
    PURR_CHECK(w.Tally.hits == 2);                  // The enemy's own method sent it a Hit, through `this`
    PURR_CHECK(heard(&w, 11) == 7);                 // ...and its bell's method rang
    purr_world_tick(&w);
    PURR_CHECK(w.Tally.hits == 5);                  // Volley's two, through Poke
    entity_order_value scouts[6];
    int count = 0;
    for (uint32_t slot = 0; slot < w.entities.next_unused; slot++) {
        const purr_entity entity = purr_entity_in_slot(&w.entities, slot);
        if (!purr_has_Scout(&w, entity)) continue;
        const Scout scout = purr_get_Scout(&w, entity);
        if (scout.id % 50 == 0) scouts[count++] = (entity_order_value){entity, 1000 + scout.id};
    }
    PURR_REQUIRE(count == 6);
    qsort(scouts, (size_t)count, sizeof *scouts, entity_order_compare);
    PURR_REQUIRE(purr_list_count(w.Tally.order) == 20);
    PURR_CHECK(heard(&w, 12) == 102); // Volley precedes Patrol.
    for (int32_t i = 0; i < count; i++) PURR_CHECK(heard(&w, 13 + i) == scouts[i].value);
    PURR_CHECK(heard(&w, 19) == 900); // The task follows Patrol.
    const uint32_t slot = purr_entity_slot_index(&w.entities, w.Tally.first);
    PURR_CHECK(purr_entity_slot_of(&w.entities, slot)->snaps == 0 && w.Tally.purr_snaps == 0);
    purr_world_tick(&w);
    PURR_CHECK(w.Tally.marked == 4);                // Tag's Add, there for one tick
    PURR_CHECK(purr_entity_slot_of(&w.entities, slot)->snaps == 1 && w.Tally.purr_snaps == 1); // Back's
    purr_world_tick(&w);
    PURR_CHECK(w.Tally.marked == 4);                // ...until Untag's Remove
    PURR_CHECK(purr_world_entity_count(&w) == 404); // End's Destroy
    PURR_CHECK(!purr_entity_alive(&w.entities, w.Tally.first));
    purr_world_free(&w);
}

PURR_TEST(function_acts_spawn_into_their_callers_scene)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f);
    for (int tick = 0; tick < 6; tick++) purr_world_tick(&w);
    PURR_CHECK(purr_world_entity_count(&w) == 404);
    purr_world_tick(&w); // The arena unloads, and the two crates its handler's function spawned go with it
    PURR_CHECK(purr_world_entity_count(&w) == 401);
    PURR_CHECK(w.Tally.dents == 100); // The scouts' crates, in no scene, stay
    purr_world_free(&w);
}

PURR_TEST(function_acts_are_the_same_on_threads)
{
    purr_world one = {0}, many = {0}, again = {0};
    purr_world_init(&one, 1.0f);
    purr_world_copy(&many, &one);
    const purr_jobs jobs = {NULL, 4u, work, NULL, NULL, NULL, NULL, NULL, false, NULL, NULL, NULL};
    for (int tick = 1; tick <= 8; tick++) {
        purr_world_copy(&again, &one);
        purr_world_tick(&one);
        purr_world_tick_on(&many, &jobs);
        purr_world_tick(&again); // A tick run again records the same
        PURR_CHECK(purr_world_hash(&many) == purr_world_hash(&one));
        PURR_CHECK(purr_world_hash(&again) == purr_world_hash(&one));
        if (tick == 2) PURR_CHECK(many.Tally.dents == 100); // A Hit sent to a crate spawned on a thread reached it
        if (tick == 3) PURR_CHECK(many.Tally.matched == 100); // ...and each scout kept its crate's real handle
    }
    PURR_CHECK(purr_list_count(many.Tally.order) == 20);
    purr_world_free(&again);
    purr_world_free(&many);
    purr_world_free(&one);
}

PURR_TEST(function_acts_on_this_machine_from_a_view)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f);
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(0), 0, false, false, "");
    purr_world_tick(&w);
    frame(&w);
    PURR_CHECK(local.Seen.blinks == 4);                 // Flash's local event, handled at the frame's end
    PURR_CHECK(purr_local_entity_count(&local) == 1);   // Two puffs spawned, one destroyed
    uint32_t size = 0;
    const uint8_t *command = purr_local_command(&local, 0, &size); // Ask's command, waiting to go to the match
    PURR_REQUIRE(command && size > 0 && size <= PURR_COMMAND_BYTES);
    uint8_t bytes[PURR_COMMAND_BYTES];
    memcpy(bytes, command, size);
    PURR_REQUIRE(purr_game_api.command(&w, purr_player_from_index(0), 0, 1, bytes, size));
    purr_world_tick(&w);
    PURR_CHECK(w.Tally.cheers == 9);
    PURR_CHECK(heard(&w, (int32_t)purr_list_count(w.Tally.order) - 1) == -9); // Its handler's function sent, last in the tick
    purr_local_free(&local);
    purr_world_free(&w);
}
