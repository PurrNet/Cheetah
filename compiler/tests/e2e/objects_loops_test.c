#include "game.h"
#include "purr_test.h"

// A foreach over an array goes over the array, as one over a list does: C#'s, TypeScript's and GDScript's, whose code this is
PURR_TEST(a_loop_reads_an_array_as_it_is_each_round)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 6; i++) purr_world_tick(&w);
    const Board *const b = &w.Board;
    PURR_CHECK(b->other == 53);
    PURR_CHECK(b->itself == 53);
    PURR_CHECK(b->called == 53);
    PURR_CHECK(b->gone == 6);
    PURR_CHECK(b->numbers == 53);
    PURR_CHECK(b->byCall == 53);
    PURR_CHECK(purr_str_eq(purr_text_view(b->texts), purr_str_from_cstr("abz")));
    PURR_CHECK(purr_str_eq(purr_text_view(b->early1), purr_str_from_cstr("some text that is long enough to need a place of its ownqc")));
    PURR_CHECK(purr_str_eq(purr_text_view(b->early2), purr_str_from_cstr("some text that is long enough to need a place of its ownqc")));
    PURR_CHECK(b->marks == 4);
    PURR_CHECK(b->nested == 53);
    PURR_CHECK(b->inner == 8);
    PURR_CHECK(b->inList == 53);
    PURR_CHECK(b->given == 53);
    PURR_CHECK(b->givenList == 21);
    PURR_CHECK(b->chosen == 53);
    PURR_CHECK(b->chosenList == 221);
    PURR_CHECK(b->local == 53);
    PURR_CHECK(b->alone == 53);
    PURR_CHECK(b->method == 53);
    PURR_CHECK(b->copied == 6);
    PURR_CHECK(b->copiedList == 221);
    PURR_CHECK(b->early == 6);
    PURR_CHECK(b->waited == 63); // 1 + 2 + 60, which the next tick puts there
    PURR_CHECK(PURR_AT(&w, arch0_Pack, Pack, 0).sum == 53);
    PURR_CHECK(PURR_AT(&w, arch0_Pack, Pack, 0).total == 53);
    purr_world_free(&w);
}
