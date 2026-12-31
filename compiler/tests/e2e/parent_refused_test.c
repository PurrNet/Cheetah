// What parent_refused.purr's refused SetParents say, and that they change nothing.

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/debug.h"
#include "purr_test.h"

static int said_count, said_kind;
static char said_text[512];

static void hear(const int kind, const char *text, const char *file, const int line)
{
    (void)file;
    (void)line;
    said_kind = kind;
    said_count++;
    snprintf(said_text, sizeof said_text, "%s", text);
}

// One action, twice: said the first time as `text`, and not again. NULL for one that says nothing
static void says(purr_world *w, const int action, const char *text)
{
    said_count = 0;
    for (int i = 0; i < 2; i++) {
        w->Yard.action = action;
        purr_world_tick(w);
        PURR_CHECK(said_count == (text ? 1 : 0));
    }
    if (!text || !said_count) return;
    PURR_CHECK(said_kind == PURR_DEBUG_ERROR);
    if (strcmp(said_text, text) != 0) printf("said: %s\n", said_text);
    PURR_CHECK(strcmp(said_text, text) == 0);
}

PURR_TEST(a_refused_parent_is_said_once_and_changes_nothing)
{
    purr_debug_log_to(hear);
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    purr_world_tick(&w);
    purr_world_tick(&w);
    PURR_CHECK(said_count == 0);
    says(&w, 1, "purr: Shelf keeps the parent it had: an object can't be its own parent");
    says(&w, 2, "purr: Shelf keeps the parent it had: Crate is under it. Move Crate out first");
    says(&w, 3, "purr: Crate keeps the parent it had: Flat, or something above it, has a scale of 0 or a place too large, so the object "
                "can't keep its place in the world under it. Give it a scale other than 0, or keep the local place instead");
    says(&w, 4, NULL);
    // One of the two is gone. Code that's right comes here too (getting on a car in the tick it's destroyed): no error
    says(&w, 5, NULL);
    says(&w, 6, NULL);
    PURR_CHECK(purr_entity_equal(w.Yard.crateUnder, w.Yard.shelf));
    PURR_CHECK(purr_entity_is_null(w.Yard.shelfUnder));
    says(&w, 7, NULL);
    PURR_CHECK(purr_entity_equal(w.Yard.crateUnder, w.Yard.flat));
    purr_world_free(&w);
    purr_debug_log_to(NULL);
}
