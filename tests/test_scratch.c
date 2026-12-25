#include <string.h>

#include "purr/list.h"
#include "purr/text.h"
#include "purr_test.h"

// The scratch area grows as it needs (see purr/text.h): what code makes along
// the way is whole however big it is, and the same whatever else was made
// before it.

typedef struct scratch_world {
    purr_list numbers;
    purr_heaps heap;
} scratch_world;

static scratch_world world;

#define BIG_COUNT 300000 // Ints: 1.2 MB, more than a slot of the area (PURR_SCRATCH_BYTES)

static uint32_t value_at(const int32_t i)
{
    return (uint32_t)i * 2654435761u; // Every byte of it changes from one element to the next
}

static void start(void)
{
    purr_heaps_free(&world.heap);
    memset(&world, 0, sizeof world);
    purr_text_use(&world.heap, NULL);
    for (int32_t i = 0; i < BIG_COUNT; i++) {
        uint32_t *slot = purr_list_add(&world.numbers, sizeof *slot, PURR_IN_MATCH);
        *slot = value_at(i);
    }
}

static int32_t wrong(const purr_list l, const int32_t count)
{
    int32_t n = 0;
    for (int32_t i = 0; i < count; i++) {
        const uint32_t *p = purr_list_at(l, i, sizeof *p);
        n += !p || *p != value_at(i);
    }
    return n;
}

static bool is(const purr_str s, const char *expected)
{
    return s.bytes == (int32_t)strlen(expected) && memcmp(s.ptr, expected, strlen(expected)) == 0 && s.ptr[s.bytes] == '\0';
}

static bool is_pattern(const purr_str s, const int32_t count, const char *tail)
{
    if (s.bytes != count * 16 + (int32_t)strlen(tail) || s.chars != s.bytes) return false;
    bool same = true;
    for (int32_t i = 0; i < count; i++) same &= memcmp(s.ptr + (size_t)i * 16u, "0123456789abcdef", 16) == 0;
    return same && memcmp(s.ptr + (size_t)count * 16u, tail, strlen(tail)) == 0 && s.ptr[s.bytes] == '\0';
}

PURR_TEST(scratch_big_lists_are_whole)
{
    start();
    const uint64_t mark = purr_scratch_mark();
    purr_list copy = purr_list_copy(world.numbers, sizeof(uint32_t));
    PURR_CHECK(purr_handle_where(copy.at) == PURR_IN_SCRATCH);
    PURR_CHECK(purr_list_count(copy) == BIG_COUNT);
    PURR_CHECK(wrong(copy, BIG_COUNT) == 0);
    PURR_CHECK(purr_scratch_mark() - mark > BIG_COUNT * sizeof(uint32_t));

    *(uint32_t *)purr_list_at_mut(copy, 0, sizeof(uint32_t)) = 7u;
    PURR_CHECK(wrong(world.numbers, BIG_COUNT) == 0);
    PURR_CHECK(wrong(copy, BIG_COUNT) == 1);

    for (int32_t i = BIG_COUNT; i < BIG_COUNT + 100; i++) {
        uint32_t *slot = purr_list_add(&copy, sizeof *slot, PURR_IN_SCRATCH);
        PURR_REQUIRE(slot != NULL);
        *slot = value_at(i);
    }
    *(uint32_t *)purr_list_at_mut(copy, 0, sizeof(uint32_t)) = value_at(0);
    PURR_CHECK(purr_list_count(copy) == BIG_COUNT + 100 && wrong(copy, BIG_COUNT + 100) == 0);

    uint32_t *raw = purr_scratch_memory(BIG_COUNT * sizeof *raw);
    PURR_CHECK(((uintptr_t)raw & 15u) == 0);
    for (int32_t i = 0; i < BIG_COUNT; i++) raw[i] = value_at(i);
    const purr_list made = purr_list_from(raw, BIG_COUNT, sizeof *raw);
    PURR_CHECK(purr_handle_where(made.at) == PURR_IN_SCRATCH && purr_list_count(made) == BIG_COUNT && wrong(made, BIG_COUNT) == 0);
    PURR_CHECK(wrong(copy, BIG_COUNT + 100) == 0);

    purr_scratch_reset(mark);
    PURR_CHECK(purr_scratch_mark() == mark);
    purr_heaps_free(&world.heap);
}

PURR_TEST(scratch_big_text_is_whole)
{
    const uint64_t mark = purr_scratch_mark();
    const int32_t n = 100000;
    purr_str s = PURR_STR_EMPTY;
    for (int32_t i = 0; i < n; i++) s = purr_str_add_cstr(s, "0123456789abcdef");
    PURR_CHECK(is_pattern(s, n, ""));

    const purr_str b = purr_str_add_int(PURR_STR_EMPTY, 12345, 0);
    s = purr_str_add_cstr(s, "end");
    PURR_CHECK(is_pattern(s, n, "end"));
    PURR_CHECK(is(b, "12345"));
    PURR_CHECK(purr_str_ends_with(s, purr_str_from_cstr("fend")));
    const purr_str piece = purr_str_substring(s, (int32_t)PURR_SCRATCH_BYTES - 6, 12);
    PURR_CHECK(piece.ptr == s.ptr + PURR_SCRATCH_BYTES - 6 && piece.bytes == 12 && piece.chars == 12);
    PURR_CHECK(memcmp(piece.ptr, "abcdef012345", 12) == 0 && piece.ptr[12] == '6');
    PURR_CHECK(strcmp(purr_str_c(piece), "abcdef012345") == 0);

    const purr_text temp = purr_text_temp(s);
    const purr_str back = purr_text_view(temp);
    PURR_CHECK(purr_handle_where(temp.at) == PURR_IN_SCRATCH && back.ptr != s.ptr);
    PURR_CHECK(back.bytes == s.bytes && back.chars == s.chars && memcmp(back.ptr, s.ptr, (size_t)s.bytes) == 0);
    const purr_str upper = purr_str_to_upper(back);
    PURR_CHECK(upper.bytes == s.bytes && !purr_str_eq(upper, s) && purr_str_eq(purr_str_to_lower(upper), s));
    purr_scratch_reset(mark);
    PURR_CHECK(purr_scratch_mark() == mark);
}

PURR_TEST(scratch_results_are_the_same_whatever_came_first)
{
    start();
    const uint64_t mark = purr_scratch_mark();
    const uint32_t befores[] = {0u, PURR_SCRATCH_BYTES - 100u, PURR_SCRATCH_BYTES - 17u, PURR_SCRATCH_BYTES + 5u,
                                2u * PURR_SCRATCH_BYTES + PURR_SCRATCH_BYTES / 2u};
    for (size_t k = 0; k < sizeof befores / sizeof befores[0]; k++) {
        char *filler = purr_scratch_memory(befores[k]);
        memset(filler, 'f', befores[k]);
        const purr_list copy = purr_list_copy(world.numbers, sizeof(uint32_t));
        PURR_CHECK(purr_list_count(copy) == BIG_COUNT && wrong(copy, BIG_COUNT) == 0);
        purr_str s = PURR_STR_EMPTY;
        for (int32_t i = 0; i < 70000; i++) s = purr_str_add_cstr(s, "0123456789abcdef");
        PURR_CHECK(is_pattern(s, 70000, ""));
        PURR_CHECK(wrong(copy, BIG_COUNT) == 0);
        bool same = true;
        for (uint32_t i = 0; i < befores[k]; i++) same &= filler[i] == 'f';
        PURR_CHECK(same);
        purr_scratch_reset(mark);
    }
    purr_heaps_free(&world.heap);
}

PURR_TEST(scratch_pieces_go_back_with_the_mark)
{
    start();
    const uint64_t mark = purr_scratch_mark();
    purr_handle first = 0;
    for (int round = 0; round < 50; round++) {
        const purr_list copy = purr_list_copy(world.numbers, sizeof(uint32_t));
        if (round == 0) first = copy.at;
        PURR_CHECK(copy.at == first);
        PURR_CHECK(purr_list_count(copy) == BIG_COUNT && wrong(copy, BIG_COUNT) == 0);
        purr_scratch_reset(mark);
        PURR_CHECK(purr_scratch_mark() == mark);
    }

    const purr_list copy = purr_list_copy(world.numbers, sizeof(uint32_t));
    const uint64_t inner = purr_scratch_mark();
    char *more = purr_scratch_memory(2u * PURR_SCRATCH_BYTES);
    memset(more, 1, 2u * PURR_SCRATCH_BYTES);
    purr_scratch_reset(inner);
    PURR_CHECK(purr_scratch_mark() == inner);
    PURR_CHECK(wrong(copy, BIG_COUNT) == 0);
    const uint32_t most = 3u * PURR_SCRATCH_BYTES - 32u;
    char *again = purr_scratch_memory(most);
    memset(again, 2, most);
    const uint64_t after = purr_scratch_mark();
    PURR_CHECK(((uintptr_t)again & 15u) == 0 && wrong(copy, BIG_COUNT) == 0);
    char *small = purr_scratch_memory(5u);
    PURR_CHECK(small == again + most);
    PURR_CHECK(purr_scratch_mark() == after + 5u);
    purr_scratch_reset(mark);
    PURR_CHECK(purr_scratch_mark() == mark);

    // The same requests land at the same offsets whether or not a bigger piece
    // was let go before them: a spare of three slots that a copy of two uses
    // takes only two, so what comes after it goes where it went the first time
    uint32_t marks[2][2];
    for (int round = 0; round < 2; round++) {
        const purr_list two = purr_list_copy(world.numbers, sizeof(uint32_t));
        marks[round][0] = purr_scratch_mark();
        char *three = purr_scratch_memory(most);
        memset(three, 3, most);
        marks[round][1] = purr_scratch_mark();
        PURR_CHECK(wrong(two, BIG_COUNT) == 0);
        purr_scratch_reset(mark);
    }
    PURR_CHECK(marks[0][0] == marks[1][0] && marks[0][1] == marks[1][1]);
    purr_heaps_free(&world.heap);
}

// A spare goes once nothing takes it (purr_scratch_trim): at once for 0, and
// not before its time otherwise. What comes after is where it would have been.
PURR_TEST(scratch_spare_goes_when_nothing_takes_it)
{
    start();
    const uint64_t mark = purr_scratch_mark();
    char *big = purr_scratch_memory(2u * PURR_SCRATCH_BYTES);
    memset(big, 1, 2u * PURR_SCRATCH_BYTES);
    const uint64_t at = purr_scratch_mark();
    purr_scratch_reset(mark);
    PURR_CHECK(purr_scratch_trim(UINT64_MAX)); // Kept: let go just now
    PURR_CHECK(!purr_scratch_trim(0));         // Gone
    PURR_CHECK(!purr_scratch_trim(0));         // And none to go
    big = purr_scratch_memory(2u * PURR_SCRATCH_BYTES);
    memset(big, 2, 2u * PURR_SCRATCH_BYTES);
    PURR_CHECK(purr_scratch_mark() == at);
    purr_scratch_reset(mark);
    PURR_CHECK(!purr_scratch_trim(0));
    purr_heaps_free(&world.heap);
}
