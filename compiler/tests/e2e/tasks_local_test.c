#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;

static void frames(const purr_world *w, const int n, const float seconds)
{
    for (int i = 0; i < n; i++) {
        purr_local_frame_time(&local, seconds);
#ifdef PURR_HAS_VIEW_CORRECTIONS
        purr_local_age_views(&local, seconds, 0.075f);
#endif
        purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    }
}

static bool text_is(const purr_text t, const char *want)
{
    const purr_str s = purr_text_read(&local.heap, t);
    return (size_t)s.bytes == strlen(want) && memcmp(s.ptr, want, (size_t)s.bytes) == 0;
}

static void name(const char *text)
{
    purr_text_use(NULL, &local.heap);
    purr_text_set(&local.Account.name, purr_str_from_cstr(text), PURR_IN_LOCAL);
}

PURR_TEST(tasks_local_wait_for_seconds_frame_by_frame)
{
    purr_local_init(&local);
    frames(NULL, 1, 0.1f);
    PURR_CHECK(local.Account.state == 0);
    name("ana");
    local.Account.go = true;
    frames(NULL, 1, 0.1f); // Login starts SignIn, which waits half a second
    PURR_CHECK(local.Account.state == 1);
    PURR_CHECK(local.purr_tasks_function_SignIn.count == 1);
    frames(NULL, 4, 0.1f);
    PURR_CHECK(local.Account.state == 1);
    frames(NULL, 1, 0.1f);
    PURR_CHECK(local.Account.state == 2);
    PURR_CHECK(text_is(local.Account.token, "token-ana"));
    PURR_CHECK(local.Account.tries == 1);
    PURR_CHECK(local.purr_tasks_function_SignIn.count == 0);
    // Its toast showed for a frame, then a handler's task took it away
    PURR_CHECK(purr_local_entity_count(&local) == 1);
    frames(NULL, 3, 0.1f);
    PURR_CHECK(purr_local_entity_count(&local) == 0);
    PURR_CHECK(local.purr_tasks_handler_Fade.count == 0);
    purr_local_free(&local);
}

PURR_TEST(tasks_local_fail_with_what_awaits_them)
{
    purr_local_init(&local);
    local.Account.go = true; // With no name
    frames(NULL, 1, 0.1f);
    PURR_CHECK(local.Account.state == 3); // Fetch failed at once, so SignIn never waited
    PURR_CHECK(local.purr_tasks_function_SignIn.count == 0);
    PURR_CHECK(purr_local_entity_count(&local) == 0);
    purr_local_free(&local);
}

PURR_TEST(tasks_local_read_the_match_and_end_with_its_entities)
{
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
    frames(&world, 1, 0.1f); // Balls starts Watch for the ball
    PURR_CHECK(local.Account.frames == -1);
    PURR_CHECK(local.purr_tasks_function_Watch.count == 1);
    frames(&world, 2, 0.1f);
    PURR_CHECK(local.Account.frames == 11);
    PURR_CHECK(local.purr_tasks_function_Watch.count == 0);

    // Without the match, a task that reads it ends
    local.Account.frames = 0;
    frames(&world, 1, 0.1f);
    PURR_CHECK(local.purr_tasks_function_Watch.count == 1);
    frames(NULL, 3, 0.1f);
    PURR_CHECK(local.purr_tasks_function_Watch.count == 0);
    PURR_CHECK(local.Account.frames == -1);
    purr_local_free(&local);
    purr_world_free(&world);
}
