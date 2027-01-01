// Other names of places (`purr_ref`): compiler/tests/e2e/named_places.purr, whose reads are held to what the same code in
// C++ reads by its references.

#include <stdio.h>

#include "game.h"
#include "purr/list.h"
#include "purr_test.h"

PURR_TEST(a_name_of_a_place_reads_what_the_place_has)
{
    static const int32_t cpp[] = {5, 21, 7, 3, 20, 77, 0, 50, 30, 44, 7, 7, 90, 80, 95, 100, 1100, 7, 105, 8, 16, 2, 2, 315, 17, 182,
                                  35, 92, 1, 8, 17, 8, 36, 75, 75, 78};
    static purr_world w;
    purr_world_init(&w, 0.1f);
    for (int i = 0; i < 3; i++) purr_world_tick(&w);
    const int32_t count = purr_list_count(w.Board.said);
    PURR_CHECK(count == (int32_t)(sizeof cpp / sizeof *cpp));
    for (int32_t i = 0; i < count && i < (int32_t)(sizeof cpp / sizeof *cpp); i++) {
        const int32_t *said = purr_list_read(&w.heap, w.Board.said, i, sizeof *said);
        if (!said || *said != cpp[i]) printf("    read %d is %d, and C++'s %d\n", i, said ? *said : 0, cpp[i]);
        PURR_CHECK(said && *said == cpp[i]);
    }
    purr_world_free(&w);
}

PURR_TEST(an_element_is_handed_to_change_in_a_loop)
{
    static const int32_t row[] = {10, 9, 262}, before[] = {5, 7, 257};
    static purr_world w;
    purr_world_init(&w, 0.1f);
    for (int i = 0; i < 2; i++) purr_world_tick(&w);
    PURR_CHECK(w.Rounds.ran && w.Rounds.count == 4);
    for (int32_t i = 0; i < 3; i++) {
        const int32_t *has = purr_list_read(&w.heap, w.Rounds.row, i, sizeof *has);
        PURR_CHECK(has && *has == row[i]);
        const int32_t *was = purr_list_read(&w.heap, w.Rounds.was, i, sizeof *was);
        PURR_CHECK(was && *was == before[i]);
    }
    for (int i = 0; i < 4; i++) PURR_CHECK(w.Rounds.four.at[i] == (i == 2 ? 9 : 1));
    purr_world_free(&w);
}

PURR_TEST(what_is_read_is_as_it_was_handed)
{
    static const int32_t counts[] = {7, 3, 5}, last[] = {5, 1, 3};
    static purr_world w;
    purr_world_init(&w, 0.1f);
    for (int i = 0; i < 2; i++) purr_world_tick(&w);
    for (int32_t i = 0; i < 3; i++) {
        const purr_list *list = i < 2 ? purr_list_read(&w.heap, w.Table.rows, i, sizeof *list) : &w.Table.alone;
        PURR_CHECK(list && purr_list_count(*list) == counts[i]);
        const int32_t *has = purr_list_read(&w.heap, *list, counts[i] - 1, sizeof *has);
        PURR_CHECK(has && *has == last[i]);
    }
    purr_world_free(&w);
}
