// Objects of a component as the tick started (objects_previous.purr): what code reads of them is what they had then, on one thread
// and on many, beside a snapshot and not, and what it keeps of them is another object. Nothing of it is in the world, its hash or
// its bytes, and nothing is left of it.
#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"
#ifdef PURR_PREVIOUS_THREADS
#include "purr/platform.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void check_match(const purr_world *w)
{
    PURR_CHECK(w->Match.wrong == 0);  // What was read is what the last tick ended with
    PURR_CHECK(w->Match.shared == 0); // ...and what was kept is no object of the match's
    const purr_table *const units = &w->arch0_Unit_Was_Own_Keeps;
    for (uint32_t i = 0; i < units->count; i++) {
        const Own own = PURR_AT(w, arch0_Unit_Was_Own_Keeps, Own, i);
        PURR_CHECK(own.asked > 0 && own.wrong == 0);
    }
}

static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    work(context, 1);
    work(context, 0);
}

static void compare(const purr_jobs *jobs, const bool beside)
{
    static purr_world one, many, was;
    purr_world_init(&one, 1.0f / 60.0f);
    purr_world_init(&many, 1.0f / 60.0f);
    for (int i = 0; i < 40; i++) {
        const uint64_t before = purr_world_hash(&many);
        if (beside) purr_world_copy(&was, &many);
        purr_world_tick(&one);
        purr_world_tick_on(&many, jobs);
        PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&many));
        check_match(&one);
        check_match(&many);
        if (beside) {
            PURR_CHECK(purr_world_hash(&was) == before);
            purr_world_free(&was);
        }
    }
    PURR_CHECK(one.Match.asked > 10000 && one.Match.late > 3000);
    purr_world_free(&many);
    purr_world_free(&one);
}

PURR_TEST(objects_of_the_ticks_start_are_as_they_were)
{
    const purr_jobs fake = {.threads = 8u, .run = second_first};
    compare(&fake, false);
    compare(&fake, true);
    PURR_CHECK(purr_scratch_mark() == 0);
}

// Every page is the world's alone once its tick has ended
PURR_TEST(what_a_tick_kept_is_let_go_of)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 9; i++) {
        purr_world_tick(&w);
        uint32_t pages = 0;
        for (uint32_t s = 0; s < sizeof w.purr_stores / sizeof *w.purr_stores; s++) {
            const purr_store *const st = &w.purr_stores[s];
            for (uint32_t k = 0; st->chunks && k < 3u; k++, pages++) PURR_CHECK(purr_page_refs(st->pages[k]) == 1u);
        }
        PURR_CHECK(i == 0 || pages > 0);
    }
    purr_world_free(&w);
}

PURR_TEST(what_a_tick_kept_is_no_part_of_the_world)
{
    static purr_world w, copy, back, unpacked;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 9; i++) purr_world_tick(&w);
    purr_world_copy(&copy, &w);
    purr_world_copy(&back, &w);
    const uint32_t size = purr_world_pack(&w, NULL, 0);
    uint8_t *const bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL && purr_world_pack(&w, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&unpacked, bytes, size));
    free(bytes);
    PURR_CHECK(!unpacked.purr_previous);
    uint64_t hashes[12];
    for (int i = 0; i < 12; i++) {
        purr_world_tick(&w);
        hashes[i] = purr_world_hash(&w);
        purr_world_tick(&copy);
        purr_world_tick(&unpacked);
        PURR_CHECK(purr_world_hash(&copy) == hashes[i]);
        PURR_CHECK(purr_world_hash(&unpacked) == hashes[i]);
        check_match(&unpacked);
    }
    purr_world_copy(&w, &back);
    for (int i = 0; i < 12; i++) {
        purr_world_tick(&w);
        PURR_CHECK(purr_world_hash(&w) == hashes[i]);
        check_match(&w);
    }
    purr_world_free(&unpacked);
    purr_world_free(&back);
    purr_world_free(&copy);
    purr_world_free(&w);
}

#ifdef PURR_PREVIOUS_THREADS
PURR_TEST(the_pool_reads_them_as_one_thread)
{
    const purr_jobs *const pool = purr_platform_jobs();
    if (!pool || pool->threads < 2u) {
        printf("    one core: nothing to compare\n");
        return;
    }
    compare(pool, false);
    compare(pool, true);
}
#endif
