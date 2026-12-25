#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/text.h"
#include "purr/worker.h"
#include "purr_test.h"

// Local tasks that use local fields (tasks_local_fields.purr): what a task
// writes is its entity's, read where the local world keeps it each time the
// task goes on; the task ends with its entity, with its component, and with
// its match, and the match is the same as without it.

static purr_world world;
static purr_world verified;
static purr_local local;
static purr_views views;

// Workers whose work runs when the test says (complete), as local_workers_test.c's
static purr_background *pending;
static void defer(void *self, purr_background *job)
{
    (void)self;
    job->next = pending;
    pending = job;
}

static void complete(void)
{
    while (pending) {
        purr_background *job = pending;
        pending = job->next;
        job->work(job->context);
        __atomic_store_n(&job->done, 1u, __ATOMIC_RELEASE);
    }
}

static bool help(void *self, const bool helpers_only)
{
    (void)self;
    if (helpers_only || !pending) return false;
    purr_background *job = pending;
    pending = job->next;
    job->work(job->context);
    __atomic_store_n(&job->done, 1u, __ATOMIC_RELEASE);
    return true;
}

static const purr_jobs deferred = {.threads = 1, .background = defer, .help = help};

static void start(void)
{
    pending = NULL;
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    views.jobs = &deferred;
}

static void finish(void)
{
    complete();
    purr_local_free(&local);
    purr_world_free(&world);
}

static void frame_on(const purr_world *w, const purr_world *confirmed)
{
    purr_local_frame_time(&local, 1.0f / 60.0f);
    purr_frame(w, NULL, 1.0f, confirmed, NULL, 1.0f, &local, &views);
    purr_text_use(NULL, &local.heap);
}

static void frame(void)
{
    frame_on(&world, NULL);
}

static purr_entity chunk_of(const purr_world *w, const int32_t number)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Chunk(w, e) && purr_get_Chunk(w, e).number == number) return e;
    }
    return (purr_entity){0};
}

static bool text_is(const purr_text text, const char *want)
{
    const purr_str s = purr_text_read(&local.heap, text);
    return s.bytes == (int32_t)strlen(want) && memcmp(s.ptr, want, strlen(want)) == 0;
}

static int32_t face(const Chunk_local *fields, const int32_t i)
{
    return *(const int32_t *)purr_list_at(fields->faces, i, sizeof(int32_t));
}

static uint32_t remeshing(void)
{
    return local.purr_tasks_function_Remesh.count;
}

// Each chunk's task writes its own chunk's local fields, before its wait (in
// the view's run, which shares the row) and after it, through a function too
PURR_TEST(tasks_local_fields_write_the_entitys_own)
{
    start();
    const purr_entity one = chunk_of(&world, 1), two = chunk_of(&world, 2);
    PURR_REQUIRE(!purr_entity_is_null(one) && !purr_entity_is_null(two));
    const uint64_t hash = purr_world_hash(&world);
    frame();
    PURR_CHECK(remeshing() == 2 && pending != NULL);
    Chunk_local a = purr_get_Chunk_local(&local, one), b = purr_get_Chunk_local(&local, two);
    PURR_CHECK(a.steps == 1 && a.meshing && a.drawn == 0 && purr_list_count(a.faces) == 0 && text_is(a.label, "new"));
    PURR_CHECK(b.steps == 1 && b.meshing && b.drawn == 0);
    frame(); // The workers haven't run: the tasks wait
    PURR_CHECK(remeshing() == 2 && purr_get_Chunk_local(&local, one).steps == 1);

    complete();
    frame();
    PURR_CHECK(remeshing() == 0);
    a = purr_get_Chunk_local(&local, one);
    b = purr_get_Chunk_local(&local, two);
    PURR_CHECK(a.steps == 11 && !a.meshing && a.drawn == 1);
    PURR_REQUIRE(purr_list_count(a.faces) == 3 && purr_list_count(b.faces) == 6);
    PURR_CHECK(face(&a, 0) == 100 && face(&a, 2) == 102 && face(&b, 5) == 205);
    PURR_CHECK(text_is(a.label, "chunk 1 at 1, 3 faces") && text_is(b.label, "chunk 2 at 1, 6 faces"));
    PURR_CHECK(b.steps == 11 && b.drawn == 1);
    PURR_CHECK(local.purr_fields_Chunk.rows.count == 2);
    PURR_CHECK(purr_world_hash(&world) == hash); // Nothing of it is the match's

    // The match changes one chunk: its view starts another task for it alone
    world.Rules.edit = 2;
    purr_world_tick(&world);
    world.Rules.edit = 0;
    frame();
    PURR_CHECK(remeshing() == 1 && purr_get_Chunk_local(&local, two).steps == 12);
    complete();
    frame();
    a = purr_get_Chunk_local(&local, one);
    b = purr_get_Chunk_local(&local, two);
    PURR_CHECK(a.steps == 11 && a.drawn == 1);
    PURR_CHECK(b.steps == 22 && b.drawn == 2 && !b.meshing && text_is(b.label, "chunk 2 at 2, 6 faces"));
    finish();
}

// A task whose entity is destroyed while it waits ends, and nothing it would
// have written is kept for an entity that's gone; the other chunk's goes on
PURR_TEST(tasks_local_fields_end_with_their_entity)
{
    start();
    const purr_entity one = chunk_of(&world, 1), two = chunk_of(&world, 2);
    frame();
    PURR_CHECK(remeshing() == 2);
    world.Rules.drop = 1;
    purr_world_tick(&world);
    world.Rules.drop = 0;
    PURR_REQUIRE(!purr_has_Chunk(&world, one));
    frame(); // Its local fields go (Forgotten), then its task
    PURR_CHECK(local.Stats.forgotten == 1 && local.Stats.lastSteps == 1);
    PURR_CHECK(remeshing() == 1 && !purr_has_Chunk_local(&local, one));
    complete();
    frame();
    PURR_CHECK(remeshing() == 0 && !purr_has_Chunk_local(&local, one));
    PURR_CHECK(local.purr_fields_Chunk.rows.count == 1);
    PURR_CHECK(purr_get_Chunk_local(&local, two).steps == 11 && purr_get_Chunk_local(&local, two).drawn == 1);
    finish();
}

// A task that reads a component's local fields ends when its entity loses
// the component, which takes its local fields with it
PURR_TEST(tasks_local_fields_end_with_their_component)
{
    start();
    const purr_entity one = chunk_of(&world, 1), two = chunk_of(&world, 2);
    frame(); // Glows writes each glow's lit and starts Light, which waits a frame
    PURR_CHECK(local.Stats.glows == 2 && local.purr_tasks_function_Light.count == 2);
    PURR_CHECK(purr_get_Glow_local(&local, one).lit == 5);
    world.Rules.shed = 1;
    purr_world_tick(&world);
    world.Rules.shed = 0;
    PURR_REQUIRE(!purr_has_Glow(&world, one) && purr_has_Glow(&world, two));
    frame();
    PURR_CHECK(local.purr_tasks_function_Light.count == 0);
    PURR_CHECK(local.Stats.lit == 6); // Two's alone: what its view wrote, read a frame later
    PURR_CHECK(!purr_has_Glow_local(&local, one) && purr_get_Glow_local(&local, two).lit == 5);
    finish();
}

// ...whether it was waiting or due: a task that waits 20 frames ends at the
// first frame after its Ember is gone, and the Ember the entity gets back has
// new local fields and a task of its own, which no task of the old one writes
PURR_TEST(tasks_local_fields_end_with_their_component_while_they_wait)
{
    start();
    const purr_entity one = chunk_of(&world, 1);
    frame(); // Embers writes lit and starts Fade, which waits 20 frames
    PURR_CHECK(local.purr_tasks_function_Fade.count == 1 && purr_get_Ember_local(&local, one).lit == 1);
    world.Rules.quench = 1;
    purr_world_tick(&world);
    world.Rules.quench = 0;
    PURR_REQUIRE(!purr_has_Ember(&world, one));
    frame();
    PURR_CHECK(local.purr_tasks_function_Fade.count == 0); // Not waiting on for frames it can't go on in
    world.Rules.kindle = 1;
    purr_world_tick(&world);
    world.Rules.kindle = 0;
    PURR_REQUIRE(purr_has_Ember(&world, one));
    frame(); // The new Ember's view starts a task of its own
    PURR_CHECK(local.purr_tasks_function_Fade.count == 1 && purr_get_Ember_local(&local, one).lit == 1);
    for (int i = 0; i < 25; i++) frame();
    PURR_CHECK(local.purr_tasks_function_Fade.count == 0 && purr_get_Ember_local(&local, one).lit == 99);
    finish();
}

// A singleton's local fields, written by a task beside its match fields' values
PURR_TEST(tasks_local_fields_of_a_singleton)
{
    start();
    frame();
    PURR_CHECK(local.Arena_local.painting && local.Arena_local.painted == 0);
    frame();
    frame();
    PURR_CHECK(!local.Arena_local.painting && local.Arena_local.painted == 4);
    PURR_CHECK(local.purr_tasks_function_Paint.count == 0);
    frame();
    PURR_CHECK(local.Arena_local.painted == 4 && local.purr_tasks_function_Paint.count == 0);
    finish();
}

// A destroy the client predicted ends the task, as it ends the entity's
// views; its local fields stay while the confirmed world has the entity, so a
// destroy the server undoes finds them as the task left them, and the view,
// whose handle of it says it ended, starts another
PURR_TEST(tasks_local_fields_after_a_wrong_prediction)
{
    start();
    const purr_entity one = chunk_of(&world, 1);
    purr_world_copy(&verified, &world);
    frame_on(&world, &verified);
    PURR_CHECK(remeshing() == 2);
    world.Rules.drop = 1;
    purr_world_tick(&world);
    world.Rules.drop = 0;
    PURR_REQUIRE(!purr_has_Chunk(&world, one) && purr_has_Chunk(&verified, one));
    frame_on(&world, &verified);
    PURR_CHECK(remeshing() == 1 && purr_has_Chunk_local(&local, one) && local.Stats.forgotten == 0);
    complete();
    frame_on(&world, &verified);
    PURR_CHECK(remeshing() == 0);
    Chunk_local a = purr_get_Chunk_local(&local, one);
    PURR_CHECK(a.steps == 1 && a.meshing && a.drawn == 0);

    // The server says it wasn't destroyed: what was kept for it is back, and a new task makes its faces
    purr_world_tick(&verified);
    purr_world_copy(&world, &verified);
    frame_on(&world, &verified);
    PURR_CHECK(remeshing() == 1 && purr_get_Chunk_local(&local, one).steps == 2);
    complete();
    frame_on(&world, &verified);
    a = purr_get_Chunk_local(&local, one);
    PURR_CHECK(remeshing() == 0 && a.steps == 12 && !a.meshing && a.drawn == 1 && local.Stats.forgotten == 0);
    purr_world_free(&verified);
    finish();
}

// The match is over: its entities' tasks end with it, even when the next
// match has entities with the same handles, whose views start their own
PURR_TEST(tasks_local_fields_end_with_their_match)
{
    start();
    const purr_entity one = chunk_of(&world, 1);
    frame();
    PURR_CHECK(remeshing() == 2);
    purr_local_disconnected(&local, PURR_DISCONNECT_LEFT, NULL);
    purr_world_free(&world);
    purr_world_init(&world, 1.0f / 60.0f); // The next match, by the next frame
    PURR_REQUIRE(purr_entity_equal(chunk_of(&world, 1), one));
    frame();
    PURR_CHECK(local.Stats.forgotten == 2);
    PURR_CHECK(remeshing() == 2); // The new match's, which its views started
    PURR_CHECK(purr_get_Chunk_local(&local, one).steps == 1);
    // ...and a task of the local world's that takes the match's singleton: the old one ended, the new one waits
    PURR_CHECK(local.purr_tasks_function_Paint.count == 1 && local.Arena_local.painting && local.Arena_local.painted == 0);
    complete();
    frame();
    PURR_CHECK(remeshing() == 0);
    PURR_CHECK(purr_get_Chunk_local(&local, one).steps == 11 && purr_get_Chunk_local(&local, one).drawn == 1);
    frame();
    PURR_CHECK(local.purr_tasks_function_Paint.count == 0 && local.Arena_local.painted == 4);
    finish();
}

// The local state as bytes, as hot reloading carries it: the waiting tasks go
// on with their entities' local fields, which went too, after their workers
// start again
PURR_TEST(tasks_local_fields_in_the_local_states_bytes)
{
    start();
    const purr_entity one = chunk_of(&world, 1), two = chunk_of(&world, 2);
    frame();
    PURR_CHECK(remeshing() == 2 && pending != NULL);
    const uint32_t size = purr_local_pack(&local, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    PURR_CHECK(purr_local_pack(&local, bytes, size) == size);
    PURR_CHECK(purr_local_unpack(&local, bytes, size));
    free(bytes);
    PURR_CHECK(pending == NULL); // The old workers were drained
    purr_text_use(NULL, &local.heap);
    PURR_CHECK(purr_get_Chunk_local(&local, one).steps == 1 && purr_get_Chunk_local(&local, one).meshing);
    frame();
    PURR_CHECK(pending != NULL && remeshing() == 2);
    complete();
    frame();
    PURR_CHECK(remeshing() == 0);
    PURR_CHECK(purr_get_Chunk_local(&local, one).steps == 11 && purr_get_Chunk_local(&local, two).drawn == 1);
    PURR_CHECK(text_is(purr_get_Chunk_local(&local, two).label, "chunk 2 at 1, 6 faces"));
    finish();
}
