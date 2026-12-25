#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "purr/time.h"

enum { warmup = 32, samples = 300 };
static purr_world world, snapshot;

static int measure(uint32_t count)
{
    uint64_t times[samples][3];
    purr_world_init(&world, 1.0f / 60.0f);
    world.Population.pending = (int32_t)count;
    purr_world_tick(&world);
    if (world.arch0_Mover.count != count) {
        fprintf(stderr, "Expected %u moving entities, got %u\n", count, world.arch0_Mover.count);
        return 1;
    }
    const float start = PURR_AT(&world, arch0_Mover, Mover, 0).position.z;
    uint64_t digest = purr_world_hash(&world);
    purr_world_copy(&snapshot, &world);
    for (int i = -warmup; i < samples; i++) {
        // The previous snapshot remains alive across the tick. Its shared pages
        // are detached by writes, just as when the match keeps rollback history.
        const uint64_t t0 = purr_time_now_ns();
        purr_world_tick(&world);
        const uint64_t t1 = purr_time_now_ns();
        const uint64_t hash = purr_world_hash(&world);
        const uint64_t t2 = purr_time_now_ns();
        purr_world_copy(&snapshot, &world);
        const uint64_t t3 = purr_time_now_ns();
        digest = (digest ^ hash) * UINT64_C(1099511628211);
        if (i >= 0) {
            times[i][0] = t1 - t0;
            times[i][1] = t2 - t1;
            times[i][2] = t3 - t2;
        }
    }
    if (world.arch0_Mover.count != count || purr_world_hash(&snapshot) != purr_world_hash(&world)) {
        fprintf(stderr, "Population or snapshot mismatch at %u entities\n", count);
        return 1;
    }
    for (uint32_t i = 0; i < count; ++i) {
        if (PURR_AT(&world, arch0_Mover, Mover, i).position.z != start + (warmup + samples) * 0.5f) {
            fprintf(stderr, "Mover %u did not advance on every tick\n", i);
            return 1;
        }
    }
    purr_world_free(&snapshot);
    purr_world_free(&world);
    printf("{\"entities\":%u,\"digest\":\"%016" PRIx64 "\",\"times\":[", count, digest);
    for (int i = 0; i < samples; ++i) {
        printf("%s[%" PRIu64 ",%" PRIu64 ",%" PRIu64 "]", i ? "," : "", times[i][0], times[i][1], times[i][2]);
    }
    printf("]}\n");
    return 0;
}

// Independent reference over a dense array of the clock's keys from the wire.
static uint64_t dense_hash(const purr_entities *t, const purr_entity *keys, uint32_t count)
{
    uint64_t born = 0;
    for (uint32_t i = 0; i < count; ++i)
        born += purr_hash_end(purr_entity_hash(PURR_HASH_START, keys[i]));
    uint64_t h = purr_hash_more(PURR_HASH_START, &t->next_unused, sizeof t->next_unused);
    h = purr_hash_more(h, &t->free_head, sizeof t->free_head);
    h = purr_hash_more(h, &t->key_clock, sizeof t->key_clock);
    h = purr_hash_more(h, &t->unkeyed_next, sizeof t->unkeyed_next);
    h = purr_hash_more(h, &count, sizeof count);
    h = purr_hash_more(h, &born, sizeof born);
    for (uint32_t i = 0; i < t->pages; ++i) {
        const uint64_t page = purr_entities_slot_page_hash(t, i);
        h = purr_hash_more(h, &page, sizeof page);
    }
    return h;
}

static int order_ns(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static int churn(void)
{
    enum { batch = 4096 };
    uint64_t times[samples];
    purr_entities t = {0};
    for (uint32_t tick = 1; tick <= warmup + samples; ++tick) {
        const uint64_t start = purr_time_now_ns();
        for (uint32_t i = 0; i < batch; ++i)
            purr_entity_create_key(&t, (purr_entity){tick, i});
        for (uint32_t i = 0; i < batch; ++i)
            if (!purr_entity_destroy(&t, (purr_entity){tick, i})) return 1;
        const uint64_t elapsed = purr_time_now_ns() - start;
        if (tick > warmup) times[tick - warmup - 1] = elapsed;
        purr_entities_settle(&t);
    }
    qsort(times, samples, sizeof *times, order_ns);
    printf("%u creates and destroys per clock, p50 ns per pair: %" PRIu64 "\n", batch, times[samples / 2 - 1] / batch);
    purr_entities_free(&t);
    return 0;
}

static int profile(uint32_t count, bool late_spawn)
{
    purr_world_init(&world, 1.0f / 60.0f);
    world.Population.pending = (int32_t)count - (late_spawn ? 1 : 0);
    purr_world_tick(&world);
    if (late_spawn) {
        world.Population.pending = 1;
        purr_world_tick(&world);
    }
    if (world.arch0_Mover.count != count) return 1;
    purr_writer out = {.grows = true};
    purr_entities_pack(&world.entities, &out);
    purr_reader in = {.data = out.data, .size = out.size, .at = 24};
    const uint32_t n = purr_read_u32(&in);
    purr_entity *keys = malloc(sizeof *keys * n);
    if (!keys || n != (late_spawn ? 1u : count + 1u) || out.overflow) return 1;
    for (uint32_t i = 0; i < n; ++i) {
        keys[i].birth = purr_read_u64(&in);
        keys[i].lineage = purr_read_u64(&in);
    }
    free(out.data);
    if (in.failed) return 1;
    uint64_t ns[3][samples], digest = 0;
    for (int i = -warmup; i < samples; i++) {
        purr_world_copy(&snapshot, &world);
        purr_world_tick(&world);
        const uint64_t a = purr_time_now_ns();
        const uint64_t entities = purr_entities_hash(PURR_HASH_START, &world.entities);
        const uint64_t b = purr_time_now_ns();
        digest += purr_table_hash(entities, &world.arch0_Mover, &purr_columns_arch0_Mover);
        const uint64_t c = purr_time_now_ns();
        if (entities != dense_hash(&world.entities, keys, n)) return 1;
        const uint64_t d = purr_time_now_ns();
        if (i >= 0) {
            ns[0][i] = b - a;
            ns[1][i] = c - b;
            ns[2][i] = d - c;
        }
    }
    for (int j = 0; j < 3; j++) qsort(ns[j], samples, sizeof(uint64_t), order_ns);
    printf("%u movers, %u births, p50 ns: entities=%" PRIu64 " table=%" PRIu64 " dense_entities=%" PRIu64
           " digest=%016" PRIx64 "\n", count, n, ns[0][samples / 2 - 1], ns[1][samples / 2 - 1], ns[2][samples / 2 - 1], digest);
    free(keys);
    purr_world_free(&snapshot);
    purr_world_free(&world);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "--profile"))
        return churn() || profile(1000, false) || profile(10000, false) || profile(100000, false) ||
               profile(100000, true);
    if (argc != 1) return 2;
    printf("{\"compiler\":\"%s\",\"warmup\":%d,\"samples\":%d}\n", __clang_version__, warmup, samples);
    return measure(1000) || measure(10000) || measure(100000);
}
