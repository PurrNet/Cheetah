#include <inttypes.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"
#include "entity_order_test.h"

#ifdef PURR_QUERY_THREADS
#include "purr/platform.h"
#endif

static purr_world world;
static purr_world snapshot;

// Main occupies slot 0; these are Setup's spawn handles, not query ordering.
static purr_entity FAR;
static purr_entity NEAR;
static purr_entity SHIELDED;
static purr_entity SHOT;
static purr_entity MISS;
static purr_entity COUNT_A;
static purr_entity COUNT_B;
static purr_entity COUNT_C;
static purr_entity SAMPLE_B;
static purr_entity PROBE;

PURR_TEST(queries_select_a_second_set_and_defer_events)
{
    purr_world_init(&world, 1.0f / 60.0f);
    FAR = purr_entity_in_slot(&world.entities, 1);
    NEAR = purr_entity_in_slot(&world.entities, 2);
    SHIELDED = purr_entity_in_slot(&world.entities, 3);
    SHOT = purr_entity_in_slot(&world.entities, 8);
    MISS = purr_entity_in_slot(&world.entities, 9);
    COUNT_A = purr_entity_in_slot(&world.entities, 10);
    COUNT_B = purr_entity_in_slot(&world.entities, 11);
    COUNT_C = purr_entity_in_slot(&world.entities, 12);
    SAMPLE_B = purr_entity_in_slot(&world.entities, 14);
    PROBE = purr_entity_in_slot(&world.entities, 16);
    purr_world_tick(&world);
    const Bullet shot = purr_get_Bullet(&world, SHOT);
    const Bullet miss = purr_get_Bullet(&world, MISS);
    PURR_CHECK(purr_entity_equal(shot.hit, NEAR));
    PURR_CHECK(shot.fraction == 0.375f); // MoveFighters ran before the query.
    PURR_CHECK(purr_entity_is_null(miss.hit) && miss.fraction == 1.0f);
    PURR_CHECK(shot.candidates == 2 && miss.candidates == 2);
    PURR_CHECK(shot.emptyVisits == 0 && miss.emptyVisits == 0);
    PURR_CHECK(shot.pairs == 2 && miss.pairs == 2);
    PURR_CHECK(shot.continued == 1 && miss.continued == 1);
    PURR_CHECK(shot.stopped == 1 && miss.stopped == 1);
    PURR_CHECK(shot.markedVisits == 0 && miss.markedVisits == 0);
    PURR_CHECK(purr_has_Seen(&world, FAR) && purr_has_Seen(&world, NEAR) && !purr_has_Seen(&world, SHIELDED));
    PURR_CHECK(world.Stats.healthBeforeEvents == 150 && world.Stats.handles == 5);
    PURR_CHECK(world.Stats.workVisits == 8192 && world.Stats.workPrefix == 4096 && world.Stats.impossibleVisits == 0);
    PURR_CHECK(purr_get_Health(&world, NEAR).value == 33);
    PURR_CHECK(purr_get_Health(&world, FAR).value == 50 && purr_get_Health(&world, SHIELDED).value == 30);
    // The query's with Fighter did not filter the outer bullets away.
    PURR_CHECK(!purr_has_Fighter(&world, SHOT) && !purr_has_Fighter(&world, MISS));
    purr_world_tick(&world);
    PURR_CHECK(world.Stats.healthBeforeEvents == 143 && purr_get_Health(&world, NEAR).value == 26);
    PURR_CHECK(purr_get_Bullet(&world, SHOT).markedVisits == 4 && purr_get_Bullet(&world, MISS).markedVisits == 4);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&world);
}

static void model_samples(const entity_order_value order[3], int values[3], int *before, int *after)
{
    *before = *after = 0;
    for (int row = 0; row < 3; row++) {
        const int i = order[row].value;
        const int previous = values[i];
        *before += previous;
        if (i == 0) values[1] = 20;
        values[i] = previous + 1;
        *after += values[i];
    }
}

PURR_TEST(queries_read_previous_writes_and_replaced_pages)
{
    purr_world_init(&world, 1.0f / 60.0f);
    FAR = purr_entity_in_slot(&world.entities, 1);
    NEAR = purr_entity_in_slot(&world.entities, 2);
    SHIELDED = purr_entity_in_slot(&world.entities, 3);
    SHOT = purr_entity_in_slot(&world.entities, 8);
    MISS = purr_entity_in_slot(&world.entities, 9);
    COUNT_A = purr_entity_in_slot(&world.entities, 10);
    COUNT_B = purr_entity_in_slot(&world.entities, 11);
    COUNT_C = purr_entity_in_slot(&world.entities, 12);
    SAMPLE_B = purr_entity_in_slot(&world.entities, 14);
    PROBE = purr_entity_in_slot(&world.entities, 16);
    const purr_entity counters[3] = { COUNT_A, COUNT_B, COUNT_C };
    entity_order_value counter_order[3];
    entity_order_value sample_order[3];
    int values[3] = { 1, 2, 3 };
    for (int i = 0; i < 3; i++) {
        counter_order[i] = (entity_order_value){ counters[i], i };
        sample_order[i] = (entity_order_value){ purr_entity_in_slot(&world.entities, 13u + (uint32_t)i), i };
    }
    qsort(counter_order, 3, sizeof *counter_order, entity_order_compare);
    qsort(sample_order, 3, sizeof *sample_order, entity_order_compare);
    purr_world_copy(&snapshot, &world);
    const uint64_t before = purr_world_hash(&snapshot);
    for (int tick = 0; tick < 2; tick++) {
        int expected_before, expected_after;
        model_samples(sample_order, values, &expected_before, &expected_after);
        purr_world_tick(&world);
        for (int rank = 0; rank < 3; rank++) {
            const int i = counter_order[rank].value;
            const Counter counter = purr_get_Counter(&world, counters[i]);
            PURR_CHECK(counter.value == 10 * (i + 1) + tick + 1);
            PURR_CHECK(counter.seen == 60 + 3 * tick + rank);
        }
        const Probe probe = purr_get_Probe(&world, PROBE);
        PURR_CHECK(probe.before == expected_before && probe.after == expected_after);
        PURR_CHECK(purr_get_Sample(&world, SAMPLE_B).value == values[1]);
    }
    PURR_CHECK(purr_world_hash(&snapshot) == before && purr_get_Sample(&snapshot, SAMPLE_B).value == 2);
    purr_world_free(&snapshot);
    purr_world_free(&world);
}

// Hash the simulation's semantic values and handles, independently of page
// sizes and capacity, and pin the exact native/WebAssembly result.
static uint64_t hash_word(uint64_t hash, const uint32_t value)
{
    for (int i = 0; i < 4; i++) {
        hash ^= value >> (8 * i) & 255u;
        hash *= UINT64_C(0x100000001B3);
    }
    return hash;
}

static uint64_t semantic_hash(const purr_world *w)
{
    uint64_t hash = UINT64_C(0xCBF29CE484222325);
    hash = hash_word(hash, (uint32_t)w->Stats.healthBeforeEvents);
    hash = hash_word(hash, (uint32_t)w->Stats.handles);
    hash = hash_word(hash, (uint32_t)w->Stats.workVisits);
    hash = hash_word(hash, (uint32_t)w->Stats.workPrefix);
    hash = hash_word(hash, (uint32_t)w->Stats.impossibleVisits);
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        hash = hash_word(hash_word(hash_word(hash_word(hash, (uint32_t)e.birth), (uint32_t)(e.birth >> 32)),
                                   (uint32_t)e.lineage), (uint32_t)(e.lineage >> 32));
        if (purr_has_Body(w, e)) {
            const Body body = purr_get_Body(w, e);
            hash = hash_word(hash_word(hash, purr_f_bits(body.position.x)), purr_f_bits(body.position.y));
        }
        if (purr_has_Health(w, e)) hash = hash_word(hash, (uint32_t)purr_get_Health(w, e).value);
        if (purr_has_Bullet(w, e)) {
            const Bullet b = purr_get_Bullet(w, e);
            hash = hash_word(hash_word(hash_word(hash_word(hash, (uint32_t)b.hit.birth), (uint32_t)(b.hit.birth >> 32)),
                                       (uint32_t)b.hit.lineage), (uint32_t)(b.hit.lineage >> 32));
            hash = hash_word(hash, purr_f_bits(b.fraction));
            hash = hash_word(hash_word(hash, (uint32_t)b.candidates), (uint32_t)b.pairs);
            hash = hash_word(hash_word(hash, (uint32_t)b.continued), (uint32_t)b.stopped);
            hash = hash_word(hash, (uint32_t)b.markedVisits);
        }
        if (purr_has_Counter(w, e)) {
            const Counter c = purr_get_Counter(w, e);
            hash = hash_word(hash_word(hash, (uint32_t)c.value), (uint32_t)c.seen);
        }
        if (purr_has_Sample(w, e)) hash = hash_word(hash, (uint32_t)purr_get_Sample(w, e).value);
        if (purr_has_Probe(w, e)) {
            const Probe p = purr_get_Probe(w, e);
            hash = hash_word(hash_word(hash, (uint32_t)p.before), (uint32_t)p.after);
        }
        if (purr_has_Work(w, e)) {
            const Work work = purr_get_Work(w, e);
            hash = hash_word(hash_word(hash_word(hash, (uint32_t)work.value), (uint32_t)work.total), (uint32_t)work.visits);
        }
    }
    return hash;
}

PURR_TEST(queries_match_across_platforms)
{
    purr_world_init(&world, 1.0f / 60.0f);
    FAR = purr_entity_in_slot(&world.entities, 1);
    NEAR = purr_entity_in_slot(&world.entities, 2);
    SHIELDED = purr_entity_in_slot(&world.entities, 3);
    SHOT = purr_entity_in_slot(&world.entities, 8);
    MISS = purr_entity_in_slot(&world.entities, 9);
    COUNT_A = purr_entity_in_slot(&world.entities, 10);
    COUNT_B = purr_entity_in_slot(&world.entities, 11);
    COUNT_C = purr_entity_in_slot(&world.entities, 12);
    SAMPLE_B = purr_entity_in_slot(&world.entities, 14);
    PROBE = purr_entity_in_slot(&world.entities, 16);
    for (int i = 0; i < 16; i++) purr_world_tick(&world);
    const uint64_t hash = semantic_hash(&world);
    const uint64_t expected = UINT64_C(0xA2ED4881C51D1FF5);
    if (hash != expected) printf("    queries: hash is 0x%016" PRIX64 ", expected 0x%016" PRIX64 "\n", hash, expected);
    PURR_CHECK(hash == expected);
    purr_world_free(&world);
}

#ifdef PURR_QUERY_THREADS
typedef struct limited_jobs {
    const purr_jobs *pool;
    uint32_t threads;
    uint32_t runs;
    void (*work)(void *context, uint32_t thread);
    void *context;
} limited_jobs;

static void limited_work(void *context, const uint32_t thread)
{
    limited_jobs *limited = context;
    if (thread < limited->threads) limited->work(limited->context, thread);
}

static void limited_run(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    limited_jobs *limited = self;
    limited->runs++;
    limited->work = work;
    limited->context = context;
    limited->pool->run(limited->pool->self, limited_work, limited);
}

PURR_TEST(queries_threads_and_snapshots_change_nothing)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool) {
        printf("    one core: query thread comparison needs a pool\n");
        return;
    }
    for (uint32_t threads = 2; threads <= 4 && threads <= pool->threads; threads += 2) {
        purr_world many = {0};
        limited_jobs limited = {.pool = pool, .threads = threads};
        const purr_jobs jobs = {.self = &limited, .threads = threads, .run = limited_run};
        purr_world_init(&world, 1.0f / 60.0f);
    FAR = purr_entity_in_slot(&world.entities, 1);
    NEAR = purr_entity_in_slot(&world.entities, 2);
    SHIELDED = purr_entity_in_slot(&world.entities, 3);
    SHOT = purr_entity_in_slot(&world.entities, 8);
    MISS = purr_entity_in_slot(&world.entities, 9);
    COUNT_A = purr_entity_in_slot(&world.entities, 10);
    COUNT_B = purr_entity_in_slot(&world.entities, 11);
    COUNT_C = purr_entity_in_slot(&world.entities, 12);
    SAMPLE_B = purr_entity_in_slot(&world.entities, 14);
    PROBE = purr_entity_in_slot(&world.entities, 16);
        purr_world_init(&many, 1.0f / 60.0f);
        for (int t = 0; t < 16; t++) {
            purr_world_copy(&snapshot, &many);
            const uint64_t before = purr_world_hash(&snapshot);
            purr_world_tick(&world);
            purr_world_tick_on(&many, &jobs);
            if (purr_world_hash(&world) != purr_world_hash(&many)) printf("    %u threads differ at tick %d\n", threads, t);
            PURR_REQUIRE(purr_world_hash(&world) == purr_world_hash(&many));
            PURR_REQUIRE(purr_world_hash(&snapshot) == before);
            PURR_REQUIRE(many.Stats.workVisits == 8192 && many.Stats.workPrefix == 4096 && many.Stats.impossibleVisits == 0);
        }
        PURR_CHECK(limited.runs > 0); // Actually entered the threaded schedule.
        PURR_CHECK(semantic_hash(&world) == semantic_hash(&many));
        purr_world_free(&snapshot);
        purr_world_free(&many);
        purr_world_free(&world);
    }
}
#endif
