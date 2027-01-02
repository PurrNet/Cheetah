#include <math.h>
#include <stdio.h>
#include <string.h>

#include "curve_values.h"
#include "purr_test.h"

// A clip's curves asked for by name, each way Unreal puts layers together, and events that go on: when each begins and ends.

enum { IDLE, JAB, SPIN, ARM_NONE, ARM_SPIN, ARM_JAB, TILT, ARM_EMPTY };
enum { BASE, BLEND, ADDS, OVERRIDE, DO_NOT_OVERRIDE, BY_WEIGHT, NORMALIZED, GREATEST, LEAST, BASE_ALONE, ONLY, UNDER, FADED, ONLY_PART, ONLY_BASE };
enum { HIDES_NOT = 2, HIDES }; // (of its own controller)
enum { NOTHING, BEGIN, END, MOMENT, SHORT_BEGIN, SHORT_END, SEAM_BEGIN, SEAM_END, ROUND_BEGIN, ROUND_END };

static void start(purr_world *w)
{
    purr_world_init(w, 1.0f / 16.0f);
    purr_world_tick(w);
}

static void ticks(purr_world *w, const int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(w);
}

static void go(purr_world *w, const int state, const float fade)
{
    w->Asked.state = state;
    w->Asked.fade = fade;
    purr_world_tick(w);
}

static void arm(purr_world *w, const int state, const float weight)
{
    w->Asked.layer = 1;
    w->Asked.weight = weight;
    go(w, state, 0);
}

static bool is(const purr_list *list, const int node, const float value, const bool there)
{
    const Said s = *(const Said *)purr_list_at(*list, node, sizeof s);
    if (s.there == there && fabsf(s.value - value) < 1e-4f) return true;
    printf("    node %d: %g%s, not %g%s\n", node, (double)s.value, s.there ? "" : " (not there)", (double)value, there ? "" : " (not there)");
    return false;
}

// What was fired in the last tick, in its order, 0 after the last
static bool fired(const purr_world *w, const int *kinds)
{
    const int count = purr_list_count(w->Seen.fired);
    bool same = true;
    int i = 0;
    for (; kinds[i]; i++) same &= i < count && *(const int *)purr_list_at(w->Seen.fired, i, sizeof(int)) == kinds[i];
    if (same && i == count) return true;
    printf("    fired");
    for (int k = 0; k < count; k++) printf(" %d", *(const int *)purr_list_at(w->Seen.fired, k, sizeof(int)));
    printf(", not");
    for (int k = 0; kinds[k]; k++) printf(" %d", kinds[k]);
    printf("\n");
    return false;
}
#define FIRED(...) PURR_CHECK(fired(&w, (const int[]){__VA_ARGS__, 0}))

PURR_TEST(a_curve_is_what_its_keys_say_and_0_where_nothing_has_it)
{
    static purr_world w;
    start(&w);
    PURR_CHECK(is(&w.Seen.one, BASE, 0, false) && w.Seen.asked == 0 && w.Seen.rooted == 0);
    go(&w, JAB, 0);
    for (int i = 1; i <= 20; i++, purr_world_tick(&w)) {
        PURR_CHECK(is(&w.Seen.one, BASE, i < 8 ? 0 : 2, true));
        PURR_CHECK(fabsf(w.Seen.asked - (i < 16 ? (float)i / 2 : 8)) < 1e-4f && w.Seen.none == 0);
    }
    // In a blend of states by what each shows, and 0 for one that hasn't it
    go(&w, IDLE, 0.25f);
    PURR_CHECK(is(&w.Seen.one, BASE, 1.5f, true) && fabsf(w.Seen.asked - 6) < 1e-4f);
    ticks(&w, 1);
    PURR_CHECK(is(&w.Seen.one, BASE, 1, true));
    ticks(&w, 2);
    PURR_CHECK(is(&w.Seen.one, BASE, 0, false));
    purr_world_free(&w);
}

PURR_TEST(layers_go_together_each_way_Unreal_has)
{
    static purr_world w;
    start(&w);
    go(&w, JAB, 0);
    arm(&w, ARM_SPIN, 0.25f);
    ticks(&w, 8); // 1 is 2 and 6, 3 the arm's alone, -1
    const float one[] = {2, 3, 2 + 6 * 0.25f, 6, 2, 3.5f, 3.5f / 1.25f, 6, 2, 2, 6, 0};
    const float three[] = {0, -0.25f, -0.25f, -1, -1, -0.25f, -0.2f, -1, -1, 0, -1, 0};
    for (int i = 0; i < 12; i++) {
        PURR_CHECK(is(&w.Seen.one, i, one[i], i != UNDER));
        PURR_CHECK(is(&w.Seen.three, i, three[i], i != BASE && i != BASE_ALONE && i != UNDER));
    }
    PURR_CHECK(w.Seen.rooted == -1); // By a root of its own
    // One whose bones are the arm's goes by the arm's part all the same, and by the base's alone it's nowhere
    PURR_CHECK(is(&w.Seen.one, ONLY_PART, 6 * 0.25f / 1.25f, true) && is(&w.Seen.three, ONLY_PART, -0.2f, true) && is(&w.Seen.one, ONLY_BASE, 0, false));
    // A layer that doesn't show has no say
    w.Asked.weight = 0;
    ticks(&w, 1);
    for (int i = 0; i <= ONLY_BASE; i++) PURR_CHECK(i == ADDS || i == UNDER || i == FADED || is(&w.Seen.one, i, 2, true));
    // ...and one in a state with nothing in it has what's under it
    arm(&w, ARM_NONE, 1);
    PURR_CHECK(is(&w.Seen.one, OVERRIDE, 2, true) && is(&w.Seen.one, BLEND, 2, true) && is(&w.Seen.one, ONLY, 2, true));
    purr_world_free(&w);
}

// Two layers that a bool fades in go together first, and then over what's under them by how far in they are
PURR_TEST(layers_that_are_faded_in_together_go_over_once)
{
    static purr_world w;
    start(&w);
    go(&w, JAB, 0);
    ticks(&w, 8);
    PURR_CHECK(is(&w.Seen.one, FADED, 2, true));
    go(&w, ARM_SPIN, 0.25f);
    for (int i = 1; i <= 6; i++, purr_world_tick(&w)) {
        const float in = i < 4 ? (float)i / 4 : 1;
        PURR_CHECK(is(&w.Seen.one, FADED, 2 + 4 * in, true) && is(&w.Seen.three, FADED, -in, true));
    }
    go(&w, ARM_NONE, 0.25f);
    PURR_CHECK(is(&w.Seen.one, FADED, 5, true));
    ticks(&w, 4);
    PURR_CHECK(is(&w.Seen.one, FADED, 2, true) && is(&w.Seen.three, FADED, 0, false));
    // ...also in a state with nothing in it, which has what's under both
    go(&w, ARM_EMPTY, 0.25f);
    for (int i = 0; i < 6; i++, purr_world_tick(&w)) PURR_CHECK(is(&w.Seen.one, FADED, 2, true));
    go(&w, ARM_SPIN, 0.25f); // What the second has under it is the first, in the same state
    PURR_CHECK(is(&w.Seen.one, FADED, 2 + 4 * (0.25f + 0.75f * 0.25f), true));
    purr_world_free(&w);
}

// It begins in the step that comes to it, after that step's moments, and ends in the one after the step that came to its
// end, before those that begin in it. So the shortest has both
PURR_TEST(an_event_that_goes_on_begins_and_ends)
{
    static purr_world w;
    start(&w);
    go(&w, JAB, 0);
    for (int i = 1; i <= 20; i++, purr_world_tick(&w)) {
        if (i == 4) FIRED(MOMENT, BEGIN);
        else if (i == 8) FIRED(MOMENT);
        else if (i == 9) FIRED(END);
        else if (i == 12) FIRED(SHORT_BEGIN);
        else if (i == 13) FIRED(SHORT_END);
        else FIRED(NOTHING);
    }
    PURR_CHECK(w.Seen.number == 0.5f && w.Seen.whole == 7);
    purr_world_free(&w);
}

PURR_TEST(one_that_is_left_ends_also_after_a_rollback)
{
    static purr_world w, was;
    start(&w);
    go(&w, JAB, 0);
    ticks(&w, 4);
    purr_world_copy(&was, &w);
    for (int round = 0; round < 3; round++) {
        if (round != 1) { // Left in the middle
            go(&w, IDLE, 0);
            FIRED(END);
            ticks(&w, 6);
        } else { // Not left this time
            for (int i = 6; i < 9; i++) {
                purr_world_tick(&w);
                if (i == 8) FIRED(MOMENT);
                else FIRED(NOTHING);
            }
            purr_world_tick(&w);
            FIRED(END);
        }
        purr_world_free(&w);
        purr_world_copy(&w, &was);
    }
    purr_world_free(&was);
    purr_world_free(&w);
}

// One whose layer waits, as others hide it whole by a part of the bones each, ends too. It begins again as that goes on
PURR_TEST(one_that_waits_ends_and_begins_again)
{
    static purr_world w;
    start(&w);
    w.Asked.hides = true;
    go(&w, JAB, 0);
    ticks(&w, 3);
    FIRED(MOMENT, BEGIN);
    ticks(&w, 1);
    go(&w, HIDES, 0);
    FIRED(END);
    for (int i = 0; i < 8; i++) {
        purr_world_tick(&w);
        FIRED(NOTHING);
    }
    go(&w, HIDES_NOT, 0);
    FIRED(BEGIN);
    ticks(&w, 1);
    FIRED(NOTHING);
    ticks(&w, 1);
    FIRED(MOMENT);
    ticks(&w, 1);
    FIRED(END);
    purr_world_free(&w);
}

PURR_TEST(curve_values_cost)
{
    for (int layers = 1; layers <= 2; layers++) {
        static purr_world w;
        start(&w);
        go(&w, JAB, 0);
        if (layers > 1) arm(&w, ARM_SPIN, 0.5f);
        double best = 1e30;
        for (int i = 0; i < 24; i++) {
            w.Asked.times = i % 2 ? 4096 : 0;
            const double from = (double)purr_time_now_ns();
            purr_world_tick(&w);
            const double ns = ((double)purr_time_now_ns() - from) / 4096;
            if (i % 2 && ns < best) best = ns;
        }
        printf("[measured] CurveValue through %d layer%s: %.0f ns (best of 12 x 4096)\n", layers, layers > 1 ? "s" : "", best);
        purr_world_free(&w);
    }
}

// A loop has it each time around, and goes on with one that is there all the way around
PURR_TEST(a_loop_begins_it_again)
{
    static purr_world w;
    start(&w);
    go(&w, SPIN, 0);
    for (int i = 1; i <= 64; i++, purr_world_tick(&w)) {
        if (i == 1) FIRED(SEAM_BEGIN, ROUND_BEGIN);
        else if (i % 8 == 0) FIRED(SEAM_BEGIN);
        else if (i % 8 == 3) FIRED(SEAM_END);
        else FIRED(NOTHING);
    }
    // The same clip in a second layer goes through the same one
    arm(&w, ARM_SPIN, 1);
    for (int i = 0; i < 16; i++, purr_world_tick(&w)) {
        const int count = purr_list_count(w.Seen.fired);
        PURR_CHECK(count <= 1);
        for (int k = 0; k < count; k++) PURR_CHECK(*(const int *)purr_list_at(w.Seen.fired, k, sizeof(int)) != ROUND_BEGIN);
    }
    purr_world_free(&w);
}
