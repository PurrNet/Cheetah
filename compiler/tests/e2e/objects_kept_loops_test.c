#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"
#include "purr/debug.h"

// Each view of the game, and what it adds up where its loop reads the object of `x` 3
static const struct { const char *view; int sum; } views_of[] = {
    {"Asks", 6}, {"Rounds", 6}, {"While", 6}, {"Bound", 6}, {"Leaves", 6}, {"Inside", 6}, {"Around", 6}, {"Listed", 9}, {"Mapped", 9}, {"Fixed", 6},
    {"Lids", 8}, {"Elements", 3}, {"Counts", 4}, {"Asked", 6}, {"Methods", 6}, {"Wholes", 6}, {"Either", 0}, {"Picks", 6}, {"Kinds", 6}, {"Asking", 6},
    {"Fields", 10}, {"Returns", 6}, {"Both", 6}, {"Rows", 9}, {"Finds", 6}, {"Parts", 5}, {"Goes", 6}, {"Any", 6},
    {"Dots", 6}, {"Own", 6}, {"Near", 6}, {"Many", 6},
    {"TryIn", 6}, {"TryArgument", 6}, {"TryIndex", 6}, {"TryTest", 6}, {"TryBound", 6},
    {"Writes", 0}, {"CountsIn", 4},
};
enum { VIEWS = sizeof views_of / sizeof *views_of };

static int said[VIEWS], others;

static void hear(const int kind, const char *text, const char *file, const int line)
{
    (void)file, (void)line;
    if (kind != PURR_DEBUG_ERROR) return;
    for (int i = 0; i < VIEWS; i++) {
        char want[96];
        snprintf(want, sizeof want, "view '%s' kept a Box that the match no longer has. Keep a copy instead.", views_of[i].view);
        if (!strstr(text, want)) continue;
        said[i]++;
        return;
    }
    others++;
}

static purr_world w;
static purr_local local;
static purr_views views;

static void frame(const bool go)
{
    local.Ui.go = go;
    purr_world_tick(&w);
    purr_frame(&w, NULL, 1, &w, NULL, 1, &local, &views);
}

// What all of them add up, `x` being as the object has it, or 0 where it's gone
static void check_sums(const bool go, const bool there)
{
    for (int i = 0; i < VIEWS; i++) {
        const char *const view = views_of[i].view;
        int want = go && there ? views_of[i].sum : 0;
        if (!strcmp(view, "Either")) want = go && there ? 0 : 2;
        if (!go && (!strcmp(view, "Picks") || !strcmp(view, "Kinds"))) want = 2;
        if (local.Ui.sums.at[i] != want) printf("%s: %d, not %d\n", view, local.Ui.sums.at[i], want);
        PURR_CHECK(local.Ui.sums.at[i] == want);
    }
}

static void check_said(const int each)
{
    for (int i = 0; i < VIEWS; i++) {
        if (said[i] != each) printf("%s: said %d times, not %d\n", views_of[i].view, said[i], each);
        PURR_CHECK(said[i] == each);
    }
    PURR_CHECK(others == 0);
}

PURR_TEST(objects_kept_loops)
{
    purr_debug_log_to(hear);
    purr_local_init(&local);
    purr_world_init(&w, 1.0f);
    w.State.last = 5;
    // One of this machine's own, then the match's
    for (int own = 1; own >= 0; own--) {
        local.Ui.own = own;
        for (int go = 0; go < 2; go++) {
            frame(go);
            check_sums(go, true);
            check_said(0);
        }
    }
    // The match has it no more: nothing is said of that until a loop reads it
    for (int go = 0; go < 2; go++) {
        frame(go);
        check_sums(go, false);
        check_said(go);
    }
    // ...once for each
    frame(true);
    check_said(1);
    purr_local_free(&local);
    purr_world_free(&w);
    purr_debug_log_to(NULL);
}
