#include "game.h"
#include "purr_test.h"

// Every length here is a sum of powers of two, so what the views add up is exact.

static purr_world world;
static purr_local local;
static purr_views views;

static const purr_start arena = {.scene = 0};

static void draw_frame(const purr_world *w)
{
    purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
}

// A frame as a host runs one: its length first, then the views.
static void frame(const purr_world *w, const float seconds)
{
    purr_local_frame_time(&local, seconds);
#ifdef PURR_HAS_VIEW_CORRECTIONS
    purr_local_age_views(&local, seconds, 0.075f);
#endif
    draw_frame(w);
}

static Spark spark(const int32_t i)
{
    return *(const Spark *)purr_list_read(&local.heap, local.Clock.sparks, i, sizeof(Spark));
}

PURR_TEST(frame_time_is_zero_until_a_host_gives_one)
{
    purr_local_init(&local);
    PURR_CHECK(local.Clock.before == 1.0f); // Main's handler ran before any frame, and read 0
    draw_frame(NULL);
    PURR_CHECK(local.Clock.frames == 1);
    PURR_CHECK(local.Clock.seen == 0.0f);
    PURR_CHECK(local.Clock.total == 0.0f);
    purr_local_free(&local);
}

PURR_TEST(frame_time_is_the_hosts_with_no_match)
{
    purr_local_init(&local);
    frame(NULL, 0.25f);
    PURR_CHECK(local.Clock.seen == 0.25f);
    PURR_CHECK(local.Clock.helper == 0.5f); // A function, through another
    PURR_CHECK(local.Clock.nearest == 2);   // A comparison: 8 a second gets 2 far in a quarter of one
    PURR_CHECK(local.Field.corner == 0.25f); // A parallel loop's steps
    frame(NULL, 0.125f);
    PURR_CHECK(local.Clock.seen == 0.125f);
    PURR_CHECK(local.Clock.helper == 0.25f);
    PURR_CHECK(local.Clock.nearest == 1);
    PURR_CHECK(local.Clock.total == 0.375f);
    PURR_CHECK(local.Field.corner == 0.375f);
    PURR_CHECK(local.Clock.inMatch == 0.0f); // No match: the view of its balls never ran
    purr_local_free(&local);
}

PURR_TEST(frame_time_is_the_same_in_a_match)
{
    purr_local_init(&local);
    frame(NULL, 0.5f); // The menu, before the match
    local.Clock.play = true;
    frame(NULL, 0.5f);
    purr_session_request request;
    purr_start start;
    PURR_REQUIRE(purr_local_take_request(&local, &request, &start));
    PURR_CHECK(request.kind == PURR_REQUEST_START && start.scene == arena.scene);

    purr_world_start(&world, 1.0f / 60.0f, &start);
    for (int tick = 0; tick < 3; tick++) purr_world_tick(&world);
    frame(&world, 0.25f);
    PURR_CHECK(local.Clock.seen == 0.25f);
    PURR_CHECK(local.Clock.inMatch == 0.25f); // The ball's view, once
    PURR_CHECK(world.Time.dt == 1.0f / 60.0f); // A tick's length is the match's own
    for (int tick = 0; tick < 40; tick++) purr_world_tick(&world);
    frame(&world, 0.0625f); // However many ticks went by
    PURR_CHECK(local.Clock.seen == 0.0625f);
    PURR_CHECK(local.Clock.inMatch == 0.3125f);
    PURR_CHECK(local.Clock.total == 1.3125f);

    // The match is gone: the frames go on
    frame(NULL, 0.5f);
    PURR_CHECK(local.Clock.seen == 0.5f);
    PURR_CHECK(local.Clock.inMatch == 0.3125f);
    purr_local_free(&local);
    purr_world_free(&world);
}

PURR_TEST(frame_time_moves_sparks_by_time_not_frames)
{
    // The same three quarters of a second, in 3 frames and in 12
    for (int run = 0; run < 2; run++) {
        const int count = run == 0 ? 3 : 12;
        const float seconds = 0.75f / (float)count;
        purr_local_init(&local);
        local.Clock.burst = true;
        for (int i = 0; i < count; i++) frame(NULL, seconds);
        // The one that lasts half a second is gone, and the other is where 8 across and 4 down a second get it
        PURR_REQUIRE(purr_list_read_count(&local.heap, local.Clock.sparks) == 1);
        const Spark left = spark(0);
        PURR_CHECK(left.age == 0.75f);
        PURR_CHECK(left.position.x == 6.0f && left.position.y == -3.0f);
        for (int i = 0; i < count / 3; i++) frame(NULL, seconds);
        PURR_CHECK(purr_list_read_count(&local.heap, local.Clock.sparks) == 0); // A second old
        purr_local_free(&local);
    }
}

PURR_TEST(frame_time_is_read_by_handlers_and_tasks)
{
    purr_local_init(&local);
    local.Clock.tween = true;
    frame(NULL, 0.25f); // The view starts the task, which reads the frame until it first waits
    PURR_CHECK(local.Clock.tweened == 0.25f);
    PURR_CHECK(local.Clock.handled == 0.25f); // The handler ran at the frame's end
    frame(NULL, 0.5f);
    PURR_CHECK(local.Clock.tweened == 0.75f);
    PURR_CHECK(local.Clock.handled == 0.25f);
    frame(NULL, 0.125f);
    PURR_CHECK(local.Clock.tweened == 0.875f);
    frame(NULL, 1.0f); // The task is done
    PURR_CHECK(local.Clock.tweened == 0.875f);
    PURR_CHECK(local.purr_tasks_function_Tween.count == 0);
    purr_local_free(&local);
}

PURR_TEST(frame_time_is_never_a_length_that_isnt_one)
{
    purr_local_init(&local);
    frame(NULL, 0.25f);
    frame(NULL, -1.0f);
    PURR_CHECK(local.Clock.seen == 0.0f);
    volatile float zero = 0.0f;
    frame(NULL, zero / zero); // NaN
    PURR_CHECK(local.Clock.seen == 0.0f);
    PURR_CHECK(local.Clock.total == 0.25f);
    purr_local_free(&local);
}
