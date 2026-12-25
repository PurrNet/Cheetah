// Arrays, for a game written in C# (compiler/csharp/tests/identity-arrays, whose lowered Purr this is). An array
// with no length said is a list where the simulation keeps it, and C# has it as an array: every number below is
// worked out by hand from the C#, with an array's meaning. An element is the element itself (a struct's own method
// and its text change the array's), `new T[n]` is n zeros, `ref` is the caller's own array, `Clone()` is a copy of
// its own, and an array of references reaches the other objects.
//
// The scene: two posts, at (1, 0, 0) and (0, 2, 0); lanes with two waves (2 with a bonus of 1 and 2; 4 at a rate
// of 2) and the two posts as waypoints; a far depot with a total of 10 and no bins, which does nothing itself; a
// depot with two bins (1; 5 named "last"), the far one as its neighbour and its next, the far one and a post as
// crates, rows of 1, 2, 3 and of 4, and a list of 7 and 8; and a yard.

#include <stdint.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// The scene is made in the first tick, and everything in it has run once by the end of it
static void start(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_tick(&world);
}

static void ticks(const int count)
{
    for (int i = 0; i < count; i++) purr_world_tick(&world);
}

#define FIND(type) \
    static purr_entity the_##type(void) \
    { \
        purr_entity found = {0}; \
        uint32_t count = 0; \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) { \
            const purr_entity e = purr_entity_in_slot(&world.entities, i); \
            if (!purr_has_##type(&world, e)) continue; \
            found = e; \
            count++; \
        } \
        PURR_CHECK(count == 1); \
        return found; \
    }

FIND(Lanes)
FIND(Yard)

// The two depots: the one with bins, and the far one
static purr_entity the_depot(const bool with_bins)
{
    purr_entity found = {0};
    uint32_t count = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Depot(&world, e)) continue;
        if ((purr_list_count(purr_get_Depot(&world, e).bins) > 0) != with_bins) continue;
        found = e;
        count++;
    }
    PURR_CHECK(count == 1);
    return found;
}

static bool text_is(const purr_text text, const char *wanted)
{
    return strcmp(purr_str_c(purr_text_read(&world.heap, text)), wanted) == 0;
}

static int32_t number_at(const purr_list list, const int32_t i)
{
    const int32_t *at = purr_list_at(list, i, sizeof *at);
    return at ? *at : INT32_MIN;
}

// A list of whole numbers: exactly these
static bool numbers_are(const purr_list list, const int32_t *wanted, const int32_t how_many)
{
    if (purr_list_count(list) != how_many) return false;
    for (int32_t i = 0; i < how_many; i++) {
        if (number_at(list, i) != wanted[i]) return false;
    }
    return true;
}

#define NUMBERS(...) (const int32_t[]){__VA_ARGS__}, (int32_t)(sizeof((const int32_t[]){__VA_ARGS__}) / sizeof(int32_t))

static bool mark_is(const purr_list marks, const int32_t i, const int32_t n, const char *label)
{
    const Mark *mark = purr_list_at(marks, i, sizeof *mark);
    return mark && mark->n == n && text_is(mark->label, label);
}

static bool bin_is(const purr_list bins, const int32_t i, const int32_t count, const char *label, const int32_t *sizes, const int32_t how_many)
{
    const Bin *bin = purr_list_at(bins, i, sizeof *bin);
    return bin && bin->count == count && text_is(bin->label, label) && numbers_are(bin->sizes, sizes, how_many);
}

static float weight_at(const purr_list weights, const int32_t i)
{
    const float *at = purr_list_at(weights, i, sizeof *at);
    return at ? *at : -1.0f;
}

// An array set where the object is made, read by its length, an index and a loop; one made with its length in
// `Awake`; a struct's own method and its text, which change the array's own element; a fixed array beside them
PURR_TEST(identity_arrays_run_an_array_is_read_and_changed_as_one)
{
    start();
    const purr_entity lanes = the_Lanes();
    Lanes l = purr_get_Lanes(&world, lanes);
    // The first wave: 2 and the cost at 0 (10), the three costs (60), its bonus (1 and 2), the step at 0 (1), the
    // three steps (7), and from the fixed local of two marks the first's 5 bumped to 6 and the length of the
    // second's name (1)
    PURR_CHECK(l.index == 1);
    PURR_CHECK(l.total == 90);
    // A fixed field of two marks: the first bumped where it is, the second named
    PURR_CHECK(l.pair.at[0].n == 1 && text_is(l.pair.at[0].label, ""));
    PURR_CHECK(l.pair.at[1].n == 0 && text_is(l.pair.at[1].label, "p"));
    // `new int[costs.Length]` is three zeros, and each gained its number and one
    PURR_CHECK(numbers_are(l.counts, NUMBERS(1, 2, 3)));
    PURR_CHECK(l.at.x == 1.0f && l.at.y == 0.0f && l.at.z == 0.0f);
    // `new Mark[2]` is two marks of zeros: the first bumped, the second named by the array of names and given 2
    PURR_CHECK(purr_list_count(l.marks) == 2);
    PURR_CHECK(mark_is(l.marks, 0, 1, ""));
    PURR_CHECK(mark_is(l.marks, 1, 2, "a"));
    PURR_CHECK(l.fixedLanes.at[0] == 1 && l.fixedLanes.at[1] == 0 && l.fixedLanes.at[2] == 0);
    // `new float[4]` is four zeros, and the first gained the wave's rate, which is its initializer's 1
    PURR_CHECK(purr_list_count(l.weights) == 4);
    PURR_CHECK(weight_at(l.weights, 0) == 1.0f && weight_at(l.weights, 1) == 0.0f && weight_at(l.weights, 3) == 0.0f);
    PURR_CHECK(numbers_are(l.costs, NUMBERS(10, 20, 30)));
    ticks(1);
    l = purr_get_Lanes(&world, lanes);
    // The second: 4 and the cost at 1 (20), the costs (60), no bonus (`new int[0]`), the step at 1 (2), the steps'
    // 7 and the local's 7 again
    PURR_CHECK(l.index == 2);
    PURR_CHECK(l.total == 190);
    PURR_CHECK(l.pair.at[0].n == 2 && text_is(l.pair.at[1].label, "p"));
    PURR_CHECK(numbers_are(l.counts, NUMBERS(2, 4, 6)));
    PURR_CHECK(l.at.x == 0.0f && l.at.y == 2.0f && l.at.z == 0.0f);
    PURR_CHECK(mark_is(l.marks, 0, 2, ""));
    PURR_CHECK(mark_is(l.marks, 1, 4, "b"));
    PURR_CHECK(l.fixedLanes.at[0] == 1 && l.fixedLanes.at[1] == 1 && l.fixedLanes.at[2] == 0);
    PURR_CHECK(weight_at(l.weights, 0) == 1.0f && weight_at(l.weights, 1) == 2.0f);
    // No wave is left
    ticks(2);
    l = purr_get_Lanes(&world, lanes);
    PURR_CHECK(l.index == 2 && l.total == 190);
    PURR_CHECK(numbers_are(l.counts, NUMBERS(2, 4, 6)));
    PURR_CHECK(l.pair.at[0].n == 2);
    purr_world_free(&world);
}

// A class in an array is the object itself, changed where the array keeps it; references in an array are read and
// changed through; a row of rows; a list as an array is a copy and a local given a kept array is a name for it
PURR_TEST(identity_arrays_run_an_element_is_the_arrays_own)
{
    start();
    const purr_entity depot = the_depot(true), far = the_depot(false);
    Depot d = purr_get_Depot(&world, depot);
    // The first bin: 1, 2 by its index, 3 in the loop, and named. The last: 5, 7 through the local that names it,
    // 8 in the loop, and its first size 1 + 5
    PURR_CHECK(purr_list_count(d.bins) == 2);
    PURR_CHECK(bin_is(d.bins, 0, 3, "first", NUMBERS(1, 2)));
    PURR_CHECK(bin_is(d.bins, 1, 8, "last", NUMBERS(6, 2)));
    // The far depot's 10; one crate of two has a Depot (11); the table at 11 % 3 is 8 (19); the first row is 3
    // long (22); the list as an array is 2 long (24); the array `Pick` returns is 3 long
    PURR_CHECK(d.total == 27);
    PURR_CHECK(numbers_are(d.costs, NUMBERS(5, 2, 3)));
    PURR_CHECK(purr_list_count(d.rows) == 2);
    const purr_list *row = purr_list_at(d.rows, 1, sizeof *row);
    PURR_CHECK(row && numbers_are(*row, NUMBERS(5)));
    row = purr_list_at(d.rows, 0, sizeof *row);
    PURR_CHECK(row && numbers_are(*row, NUMBERS(1, 2, 3)));
    PURR_CHECK(numbers_are(d.list, NUMBERS(7, 8)));
    // The far one: 3 more through the array of references, and its three costs made two zeros
    Depot f = purr_get_Depot(&world, far);
    PURR_CHECK(f.total == 13);
    PURR_CHECK(numbers_are(f.costs, NUMBERS(0, 0)));
    // ...and its spare 7 made as many zeros as the other's costs are long, in a statement of its own; the other's
    // spare is as it was
    PURR_CHECK(numbers_are(f.spare, NUMBERS(0, 0, 0)));
    PURR_CHECK(numbers_are(d.spare, NUMBERS(7)));
    ticks(1);
    d = purr_get_Depot(&world, depot);
    // 4 and 5; 10 and 11, its size 6 + 5. The total gains the far one's 13 (40), a crate (41), the table at 2
    // (49), 3 (52), 2 (54) and 3
    PURR_CHECK(bin_is(d.bins, 0, 5, "first", NUMBERS(1, 2)));
    PURR_CHECK(bin_is(d.bins, 1, 11, "last", NUMBERS(11, 2)));
    PURR_CHECK(d.total == 57);
    PURR_CHECK(numbers_are(d.costs, NUMBERS(9, 2, 3)));
    row = purr_list_at(d.rows, 1, sizeof *row);
    PURR_CHECK(row && numbers_are(*row, NUMBERS(6)));
    f = purr_get_Depot(&world, far);
    PURR_CHECK(f.total == 16);
    // Two long already: not made again
    PURR_CHECK(numbers_are(f.costs, NUMBERS(0, 0)));
    purr_world_free(&world);
}

// Arrays handed as `ref`, made in a method and returned, copied, made anew where the old one was, and .NET's own
// for one
PURR_TEST(identity_arrays_run_an_array_is_handed_made_and_copied)
{
    start();
    const purr_entity yard = the_Yard();
    Yard y = purr_get_Yard(&world, yard);
    // `Fill` makes the costs 1, 20, 30 and `Bump` the spare three 2s; the total is their 51, 1 for where 20 is,
    // and the copy's 99, which leaves the costs as they were (151). Three long, they are made two zeros, and each
    // gains its number: 0 and 1. `new int[151 % 5]` is one long (152), and an array of 3 and 4 written out and
    // handed whole adds 7
    PURR_CHECK(y.total == 159);
    PURR_CHECK(numbers_are(y.costs, NUMBERS(0, 1)));
    // `Array.Resize` keeps what the array held, with a zero more
    PURR_CHECK(numbers_are(y.spare, NUMBERS(2, 2, 2, 0)));
    PURR_CHECK(numbers_are(y.kept, NUMBERS(0, 2)));
    // What a method made with a length and returned: `new int[159 % 4]` is three zeros, where the field had a 7
    PURR_CHECK(numbers_are(y.blank, NUMBERS(0, 0, 0)));
    // ...and what a method made anew of the caller's through `ref`: 159 % 7 zeros, where it held 5 and 6
    PURR_CHECK(numbers_are(y.fresh, NUMBERS(0, 0, 0, 0, 0)));
    PURR_CHECK(purr_list_count(y.names) == 2);
    const purr_text *name = purr_list_at(y.names, 0, sizeof *name);
    PURR_CHECK(name && text_is(*name, "bc"));
    name = purr_list_at(y.names, 1, sizeof *name);
    PURR_CHECK(name && text_is(*name, "b"));
    ticks(1);
    y = purr_get_Yard(&world, yard);
    // The costs 1 and 1 (161), no 20 among them (160), the copy's 99 (259), then 1 and 2; `new int[259 % 5]` is
    // four long (263), and the 7
    PURR_CHECK(y.total == 270);
    PURR_CHECK(numbers_are(y.costs, NUMBERS(1, 2)));
    PURR_CHECK(numbers_are(y.spare, NUMBERS(4, 4, 4, 2, 0)));
    PURR_CHECK(numbers_are(y.kept, NUMBERS(2, 4)));
    // `new int[270 % 4]` is two zeros
    PURR_CHECK(numbers_are(y.blank, NUMBERS(0, 0)));
    // 270 % 7
    PURR_CHECK(numbers_are(y.fresh, NUMBERS(0, 0, 0, 0)));
    name = purr_list_at(y.names, 0, sizeof *name);
    PURR_CHECK(name && text_is(*name, "bc"));
    purr_world_free(&world);
}
