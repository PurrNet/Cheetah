// What a system's rows and an event's handlers make is their own until they're done, with its lists and texts in the scratch area, and
// the match's after that where something has it (purr/store.h, PURR_STORE_FRESH): what each says is what every name of an object
// shares, as JavaScript says it of the same code, whatever it's kept in and for how long (objects_rows.purr).

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"

// A pool that's one thread saying it has eight: the second takes every task there is, and then the caller
static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    purr_store *const stores = purr_active_stores;
    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH], *const local = purr_world_heaps[PURR_IN_LOCAL];
    purr_stores_use(NULL); // What another thread has before it's handed anything
    purr_text_use(NULL, NULL);
    const purr_jobs *const were = purr_loops_enter(NULL);
    work(context, 1);
    purr_loops_leave(were);
    purr_stores_use(stores);
    purr_text_use(match, local);
    work(context, 0);
}

// After each tick: what the entities 7 and 110 say, and what was heard (its sum, how often, and how long its lists are)
static const struct { const char *said[2]; int sum, count, last, all; } wants[] = {
    {{"22 0 54 54 1 6 4 543 1 3 n1!4 4 700380 0 4 7 54 0 0 324 8 8 8 -1284757066 40 -940059100 36 13 1 -125333617 2n 6170 ", "22 0 54 54 1 6 4 543 1 3 n1!4 4 700380 0 4 110 54 0 0 144 8 8 8 -1284816112 40 -940059100 36 13 1 -125333617 2n 6170 "}, 8121, 3, 8, 6},
    {{"22 0 6 4 894 2 3 n2!4 4 959539 0 4 1 54 1 1 324 8 8 8 -1284757066 40 -940059100 53 13 1 -125333617 2n 6170 ", "22 0 6 4 894 2 3 n2!4 4 959539 0 4 1 54 1 3 144 8 8 8 -1284816112 40 -940059100 53 13 1 -125333617 2n 6170 "}, 1636, 6, 8, 2},
    {{"22 0 54 54 1 6 4 1245 3 3 n3!4 4 1218698 12 4 2 54 2 1 324 8 8 8 -1284757066 40 -940059100 0 13 1 -125333617 2n 6170 ", "22 0 54 54 1 6 4 1245 3 3 n3!4 4 1218698 12 4 2 54 2 3 144 8 8 8 -1284816112 40 -940059100 0 13 1 -125333617 2n 6170 "}, 4690, 9, 8, 8},
    {{"22 0 6 4 1596 3 3 n4!4 4 1477857 0 4 3 40 3 1 324 8 8 8 -1284757066 40 -940059100 17 13 1 -125333617 2n 6170 ", "22 0 6 4 1596 3 3 n4!4 4 1477857 0 4 3 40 3 3 144 8 8 8 -1284816112 40 -940059100 17 13 1 -125333617 2n 6170 "}, 5831, 12, 8, 4},
    {{"22 0 54 54 1 6 4 1947 3 3 n5!4 4 1737016 0 4 4 54 4 1 324 8 8 8 -1284757066 40 -940059100 34 13 1 -125333617 2n 6170 ", "22 0 54 54 1 6 4 1947 3 3 n5!4 4 1737016 0 4 4 54 4 3 144 8 8 8 -1284816112 40 -940059100 34 13 1 -125333617 2n 6170 "}, 4776, 15, 8, 10},
    {{"22 0 6 4 2298 4 3 n6!4 4 1996175 12 4 5 40 5 1 324 8 8 8 -1284757066 40 -940059100 51 13 1 -125333617 2n 6170 ", "22 0 6 4 2298 4 3 n6!4 4 1996175 12 4 5 40 5 3 144 8 8 8 -1284816112 40 -940059100 51 13 1 -125333617 2n 6170 "}, 133, 18, 8, 6},
    {{"22 0 54 54 1 6 4 2649 4 3 n7!4 4 2255334 0 4 6 54 6 1 324 8 8 8 -1284757066 40 -940059100 68 13 1 -125333617 2n 6170 ", "22 0 54 54 1 6 4 2649 4 3 n7!4 4 2255334 0 4 6 54 6 3 144 8 8 8 -1284816112 40 -940059100 68 13 1 -125333617 2n 6170 "}, 7509, 21, 8, 2},
    {{"22 0 6 4 3000 3 3 n8!4 4 2514493 0 4 7 40 7 1 324 8 8 8 -1284757066 40 -940059100 15 13 1 -125333617 2n 6170 ", "22 0 6 4 3000 3 3 n8!4 4 2514493 0 4 7 40 7 3 144 8 8 8 -1284816112 40 -940059100 15 13 1 -125333617 2n 6170 "}, 8056, 24, 8, 8},
    {{"22 0 54 54 1 6 4 3351 4 3 n9!4 4 2773652 12 4 8 54 8 1 324 8 8 8 -1284757066 40 -940059100 32 13 1 -125333617 2n 6170 ", "22 0 54 54 1 6 4 3351 4 3 n9!4 4 2773652 12 4 8 54 8 3 144 8 8 8 -1284816112 40 -940059100 32 13 1 -125333617 2n 6170 "}, 1109, 27, 8, 4},
    {{"22 0 6 4 3702 4 3 n10!4 4 3032811 0 4 9 40 9 1 324 8 8 8 -1284757066 40 -940059100 49 13 1 -125333617 2n 6170 ", "22 0 6 4 3702 4 3 n10!4 4 3032811 0 4 9 40 9 3 144 8 8 8 -1284816112 40 -940059100 49 13 1 -125333617 2n 6170 "}, 2916, 30, 8, 10},
    {{"22 0 54 54 1 6 4 4053 4 3 n11!4 4 3291970 0 4 10 54 10 1 324 8 8 8 -1284757066 40 -940059100 66 13 1 -125333617 2n 6170 ", "22 0 54 54 1 6 4 4053 4 3 n11!4 4 3291970 0 4 10 54 10 3 144 8 8 8 -1284816112 40 -940059100 66 13 1 -125333617 2n 6170 "}, 5738, 33, 8, 6},
    {{"22 0 6 4 4404 3 3 n12!4 4 3551129 12 4 11 54 11 1 324 8 8 8 -1284757066 40 -940059100 13 13 1 -125333617 2n 6170 ", "22 0 6 4 4404 3 3 n12!4 4 3551129 12 4 11 54 11 3 144 8 8 8 -1284816112 40 -940059100 13 13 1 -125333617 2n 6170 "}, 1141, 36, 8, 2},
    {{"22 0 54 54 1 6 4 4755 3 3 n13!4 4 3810288 0 4 12 54 12 1 324 8 8 8 -1284757066 40 -940059100 30 13 1 -125333617 2n 6170 ", "22 0 54 54 1 6 4 4755 3 3 n13!4 4 3810288 0 4 12 54 12 3 144 8 8 8 -1284816112 40 -940059100 30 13 1 -125333617 2n 6170 "}, 3616, 39, 8, 8},
    {{"22 0 6 4 5106 3 3 n14!4 4 4069447 0 4 13 40 13 1 324 8 8 8 -1284757066 40 -940059100 47 13 1 -125333617 2n 6170 ", "22 0 6 4 5106 3 3 n14!4 4 4069447 0 4 13 40 13 3 144 8 8 8 -1284816112 40 -940059100 47 13 1 -125333617 2n 6170 "}, 530, 42, 8, 4},
    {{"22 0 54 54 1 6 4 5457 4 3 n15!4 4 4328606 12 4 14 54 14 1 324 8 8 8 -1284757066 40 -940059100 64 13 1 -125333617 2n 6170 ", "22 0 54 54 1 6 4 5457 4 3 n15!4 4 4328606 12 4 14 54 14 3 144 8 8 8 -1284816112 40 -940059100 64 13 1 -125333617 2n 6170 "}, 607, 45, 8, 10},
    {{"22 0 6 4 5808 3 3 n16!4 4 4587765 0 4 15 40 15 1 324 8 8 8 -1284757066 40 -940059100 11 13 1 -125333617 2n 6170 ", "22 0 6 4 5808 3 3 n16!4 4 4587765 0 4 15 40 15 3 144 8 8 8 -1284816112 40 -940059100 11 13 1 -125333617 2n 6170 "}, 1532, 48, 8, 6},
    {{"22 0 54 54 1 6 4 6159 3 3 n17!4 4 4846924 0 4 16 54 16 1 324 8 8 8 -1284757066 40 -940059100 28 13 1 -125333617 2n 6170 ", "22 0 54 54 1 6 4 6159 3 3 n17!4 4 4846924 0 4 16 54 16 3 144 8 8 8 -1284816112 40 -940059100 28 13 1 -125333617 2n 6170 "}, 6522, 51, 8, 2},
    {{"22 0 6 4 6510 4 3 n18!4 4 5106083 12 4 17 40 17 1 324 8 8 8 -1284757066 40 -940059100 45 13 1 -125333617 2n 6170 ", "22 0 6 4 6510 4 3 n18!4 4 5106083 12 4 17 40 17 3 144 8 8 8 -1284816112 40 -940059100 45 13 1 -125333617 2n 6170 "}, 2405, 54, 8, 8},
    {{"22 0 54 54 1 6 4 6861 4 3 n19!4 4 5365242 0 4 18 54 18 1 324 8 8 8 -1284757066 40 -940059100 62 13 1 -125333617 2n 6170 ", "22 0 54 54 1 6 4 6861 4 3 n19!4 4 5365242 0 4 18 54 18 3 144 8 8 8 -1284816112 40 -940059100 62 13 1 -125333617 2n 6170 "}, 8125, 57, 8, 4},
    {{"22 0 6 4 7212 3 3 n20!4 4 5624401 0 4 19 40 19 1 324 8 8 8 -1284757066 40 -940059100 9 13 1 -125333617 2n 6170 ", "22 0 6 4 7212 3 3 n20!4 4 5624401 0 4 19 40 19 3 144 8 8 8 -1284816112 40 -940059100 9 13 1 -125333617 2n 6170 "}, 4982, 60, 8, 10},
    {{"22 0 54 54 1 6 4 7563 4 3 n21!4 4 5883560 12 4 20 54 20 1 324 8 8 8 -1284757066 40 -940059100 26 13 1 -125333617 2n 6170 ", "22 0 54 54 1 6 4 7563 4 3 n21!4 4 5883560 12 4 20 54 20 3 144 8 8 8 -1284816112 40 -940059100 26 13 1 -125333617 2n 6170 "}, 8739, 63, 8, 6},
    {{"22 0 6 4 7914 4 3 n22!4 4 6142719 0 4 21 54 21 1 324 8 8 8 -1284757066 40 -940059100 43 13 1 -125333617 2n 6170 ", "22 0 6 4 7914 4 3 n22!4 4 6142719 0 4 21 54 21 3 144 8 8 8 -1284816112 40 -940059100 43 13 1 -125333617 2n 6170 "}, 7857, 66, 8, 2},
    {{"22 0 54 54 1 6 4 8265 4 3 n23!4 4 6401878 0 4 22 54 22 1 324 8 8 8 -1284757066 40 -940059100 60 13 1 -125333617 2n 6170 ", "22 0 54 54 1 6 4 8265 4 3 n23!4 4 6401878 0 4 22 54 22 3 144 8 8 8 -1284816112 40 -940059100 60 13 1 -125333617 2n 6170 "}, 2403, 69, 8, 8},
    {{"22 0 6 4 8616 3 3 n24!4 4 6661037 12 4 23 40 23 1 324 8 8 8 -1284757066 40 -940059100 7 13 1 -125333617 2n 6170 ", "22 0 6 4 8616 3 3 n24!4 4 6661037 12 4 23 40 23 3 144 8 8 8 -1284816112 40 -940059100 7 13 1 -125333617 2n 6170 "}, 9821, 72, 8, 4},
};
enum { TICKS = sizeof wants / sizeof *wants, STORES = sizeof((purr_world *)0)->purr_stores / sizeof *((purr_world *)0)->purr_stores };

static uint32_t live(const purr_world *w)
{
    uint32_t count = 0;
    for (int i = 0; i < STORES; i++) count += w->purr_stores[i].live_count;
    return count;
}

static void check(const purr_world *w, const int t)
{
    int seen = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Hold(w, e)) continue;
        const Hold hold = purr_get_Hold(w, e);
        if (hold.id != 7 && hold.id != 110) continue;
        seen++;
        const purr_str said = purr_text_view(hold.said), want = purr_str_from_cstr(wants[t].said[hold.id == 110]);
        if (!purr_str_eq(said, want)) printf("    tick %d, %d: %.*s, not %.*s\n", t + 1, hold.id, (int)said.bytes, said.ptr, (int)want.bytes, want.ptr);
        PURR_CHECK(purr_str_eq(said, want));
    }
    PURR_CHECK(seen == 2);
    PURR_CHECK(w->Heard.sum == wants[t].sum && w->Heard.count == wants[t].count);
    PURR_CHECK(w->Heard.counts == wants[t].last * 100 + wants[t].all);
}

// The match read from its own bytes, where what has each object is counted afresh
static void read_from(purr_world *to, const purr_world *w)
{
    const uint32_t size = purr_world_pack(w, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_CHECK(purr_world_pack(w, bytes, size) == size);
    PURR_CHECK(purr_world_unpack(to, bytes, size));
    free(bytes);
    for (int i = 0; i < STORES; i++) {
        PURR_CHECK(to->purr_stores[i].live_count == w->purr_stores[i].live_count);
        PURR_CHECK(to->purr_stores[i].twice == w->purr_stores[i].twice);
    }
}

PURR_TEST(objects_of_rows_are_shared_as_any)
{
    static purr_world one, many, was, read;
    const purr_jobs jobs = {.threads = 8u, .run = second_first};
    purr_world_init(&one, 1.0f);
    purr_world_init(&many, 1.0f);
    purr_world_init(&read, 1.0f);
    for (int t = 0; t < TICKS; t++) {
        purr_world_copy(&was, &many); // A tick kept to go back to
        read_from(&read, &one);
        purr_world_tick(&one);
        purr_world_tick_on(&many, &jobs);
        check(&one, t);
        check(&many, t);
        PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many));
        purr_world_tick_on(&was, &jobs); // Played again from there, it's the same
        PURR_CHECK(purr_world_hash(&was) == purr_world_hash(&many));
        purr_world_tick(&read);
        PURR_CHECK(purr_world_hash(&read) == purr_world_hash(&one));
        purr_world_free(&was);
    }
    purr_world_free(&read);
    purr_world_free(&many);
    purr_world_free(&one);
    // 120 rows that made 20 lists of 300 numbers each, and grew them: 5 MB, had any row left what it made to the next
    PURR_CHECK(purr_scratch_mark() == 0);
    const purr_scratch_cache area = purr_scratch_return();
    PURR_CHECK(area.slots <= 1u);
    free(area.memory);
}

// What its systems do comes round every 60 ticks, and so does what the match has: nothing that rows made stays behind
PURR_TEST(objects_of_rows_go_when_nothing_has_them)
{
    static purr_world w;
    purr_world_init(&w, 1.0f);
    uint32_t objects = 0;
    uint64_t bytes = 0;
    for (int t = 1; t <= 132; t++) {
        purr_world_tick(&w);
        if (t == 72) objects = live(&w), bytes = purr_heaps_used(&w.heap);
    }
    PURR_CHECK(live(&w) == objects && objects > 1000u);
    PURR_CHECK(purr_heaps_used(&w.heap) == bytes);
    purr_world_free(&w);
}
