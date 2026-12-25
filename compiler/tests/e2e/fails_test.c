#include <string.h>

#include "game.h"
#include "purr_test.h"

int32_t TickCount(void); // fails_c.c

static purr_world world;

static bool text_is(const purr_text t, const char *expected)
{
    const purr_str s = purr_text_read(&world.heap, t);
    return s.bytes == (int32_t)strlen(expected) && memcmp(s.ptr, expected, (size_t)s.bytes) == 0;
}

// The results after one tick. C keeps its counter between ticks, so the world
// ticks once, whichever test runs first.
static const Results *results(void)
{
    static bool ticked;
    if (!ticked) {
        purr_world_init(&world, 1.0f);
        purr_world_tick(&world);
        ticked = true;
    }
    return &world.Results;
}

PURR_TEST(fails_falls_back)
{
    const Results *r = results();
    PURR_CHECK(r->fallback == 7);
    PURR_CHECK(r->parsed == 42);
    PURR_CHECK(r->doubled == 42);
    PURR_CHECK(r->doubledBad == -1);
    PURR_CHECK(r->chained == 9);
    PURR_CHECK(r->widened == 0.5f);
}

PURR_TEST(fails_carries_on_with_the_default)
{
    const Results *r = results();
    PURR_CHECK(r->sum == 3);
    PURR_CHECK(r->sumBad == 0);
    PURR_CHECK(r->statsHp == 5);
    PURR_CHECK(r->defaultHp == 10); // Stats' own default, not zero
}

PURR_TEST(fails_is)
{
    const Results *r = results();
    PURR_CHECK(r->emptyError);
    PURR_CHECK(r->why == ParseError_NotANumber);
    PURR_CHECK(r->fromIs == 5);
    PURR_CHECK(r->noValue);
    PURR_CHECK(r->refusedCode == 3);
    PURR_CHECK(text_is(r->refusedMessage, "busy"));
    PURR_CHECK(r->validated == 11); // Validate(-1) and Checked(-2) fail, Checked(2) doesn't
    PURR_CHECK(r->both == 7);
}

PURR_TEST(fails_optional)
{
    const Results *r = results();
    PURR_CHECK(r->found == 1);
    PURR_CHECK(r->notFound == -1);
    PURR_CHECK(r->missing);
    PURR_CHECK(r->present);
    PURR_CHECK(text_is(r->name, "zero"));
    PURR_CHECK(text_is(r->noName, "none"));
    PURR_CHECK(r->optionalLocal == 4);
    PURR_CHECK(r->orZero == 8); // 6 + 0 + 2
}

PURR_TEST(fails_loops_and_locals)
{
    const Results *r = results();
    PURR_CHECK(r->loopSum == 10); // 4 + 3 + 2 + 1 + 0
    PURR_CHECK(r->forFound == 5); // 3 is at 1, 8 at 2
    PURR_CHECK(r->held == 9);
    PURR_CHECK(r->digits == 3);
    PURR_CHECK(r->noDigits == 0);
    PURR_CHECK(r->isList == 6); // 1 + 2 + 3, and the failing one names nothing
    PURR_CHECK(r->spent == 15);
    PURR_CHECK(r->overspent == -1);
}

PURR_TEST(fails_where_only_some_code_runs)
{
    const Results *r = results();
    PURR_CHECK(r->firstA == 12);
    PURR_CHECK(r->firstB == -1);
    PURR_CHECK(r->firstC == 0);
    PURR_CHECK(r->firstD == 1);
    PURR_CHECK(r->countTo == 5);
    PURR_CHECK(r->countFail == -1);
}

PURR_TEST(fails_in_a_function_a_view_calls)
{
    static purr_local local;
    static purr_views views;
    static purr_devices devices;
    purr_local_init(&local);
    purr_views_begin(&views, &devices);
    purr_frame(NULL, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Picked.good == 1);
    PURR_CHECK(local.Picked.bad == -1); // try passed ParseScore's error on
    PURR_CHECK(local.Picked.big == -1); // Its own fail
}

PURR_TEST(fails_c_calls_in_order)
{
    const Results *r = results();
    // Tick() gave 1, which fails, so ?? ran Tick() again; Counted(0) didn't fail.
    PURR_CHECK(r->ticks == 2);
    PURR_CHECK(r->lazy == 0);
    PURR_CHECK(TickCount() == 2);
}
