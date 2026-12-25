#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// Every call read or wrote the list it was handed, as it was then, over three ticks
PURR_TEST(call_caches_all_checks_pass)
{
    purr_world_init(&world, 1.0f);
    for (int t = 0; t < 3; t++) purr_world_tick(&world);
    const Data *d = &world.Data;
    if (d->firstFailure) printf("    check %d failed\n", (int)d->firstFailure);
    PURR_CHECK(d->checks == 12 * 3);
    PURR_CHECK(d->passed == d->checks);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&world);
}

static char *read_all(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *text = malloc((size_t)size + 1u);
    const size_t got = fread(text, 1, (size_t)size, f);
    fclose(f);
    text[got] = 0;
    return text;
}

// The calls in a loop hand their callee caches of the caller's (purr_lc's, or purr_lcn's, which are zeroed where the
// call is first come to), which last while it runs; a function's
// call of itself goes by its wrapper (its own caches being in use). Native only: a web test's program can't open
// the build's files.
PURR_TEST(call_caches_calls_hand_their_caches_on)
{
#if defined(__wasm__)
    return;
#endif
    char *c = read_all(GAME_C);
    PURR_REQUIRE(c != NULL);
    PURR_CHECK(strstr(c, "purr_function_Get_lc(purr_lc + ") != NULL);
    PURR_CHECK(strstr(c, "purr_function_Deep3_lc(purr_lc + ") != NULL); // From Deep2, and so from Deep1's
    PURR_CHECK(strstr(c, "purr_method_Shelf_Twice_lc(purr_lc + ") != NULL);
    PURR_CHECK(strstr(c, "purr_function_SumFrom_lc(purr_lc + ") != NULL); // From Run
    PURR_CHECK(strstr(c, "purr_function_Wide_lc(purr_list_caches(&purr_lc[") != NULL);
    PURR_CHECK(strstr(c, ", purr_function_SumFrom(l, ") != NULL);           // ...and from itself
    free(c);
}
