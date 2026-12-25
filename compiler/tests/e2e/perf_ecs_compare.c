// Compare entire generated ticks with two handwritten single-thread ticks specialized to perf_ecs.purr.
// Keep the identical page layout, copy-on-write and hash checks in all cases.
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include "game.h"
#include "purr/time.h"

enum { warmup = 32, samples = 300, rounds = 6, total = samples * rounds };
enum { generated, separate, fused, variants };
static const char *const names[] = {"generated", "C-separate", "C-fused"};
static purr_world world, snapshot;

static inline void advance(float *restrict dst, const float *restrict velocity, uint32_t rows)
{
    for (uint32_t i = 0; i < rows; ++i) dst[i] += velocity[i];
}

static inline void advance_apart(float *restrict dst, const float *restrict src,
                                 const float *restrict velocity, uint32_t rows)
{
    for (uint32_t i = 0; i < rows; ++i) dst[i] = src[i] + velocity[i];
}

static inline void advance_three(float *restrict x, float *restrict y, float *restrict z,
                                 const float *restrict vx, const float *restrict vy,
                                 const float *restrict vz, uint32_t rows)
{
    for (uint32_t i = 0; i < rows; ++i) {
        x[i] += vx[i];
        y[i] += vy[i];
        z[i] += vz[i];
    }
}

static inline void advance_three_apart(float *restrict x, float *restrict y, float *restrict z,
                                       const float *restrict sx, const float *restrict sy, const float *restrict sz,
                                       const float *restrict vx, const float *restrict vy, const float *restrict vz,
                                       uint32_t rows)
{
    for (uint32_t i = 0; i < rows; ++i) {
        x[i] = sx[i] + vx[i];
        y[i] = sy[i] + vy[i];
        z[i] = sz[i] + vz[i];
    }
}

// Setup already populated every row. No commands, holes, new identities, or other systems
// are possible here. A retained snapshot shares every position page at the start of the tick.
static inline void handwritten(purr_world *w, bool keep, bool together)
{
    purr_table *t = &w->arch0_Mover;
    const purr_columns *c = &purr_columns_arch0_Mover;
    const uint32_t first = purr_column_arch0_Mover_Mover;
    for (uint32_t chunk = 0; chunk < t->chunks; ++chunk) {
        const uint32_t rows = purr_table_rows(t, c->shift, chunk);
        const uint8_t *in[3];
        uint8_t *out[3];
        purr_table_lanes_begin(t, c, chunk, first, 3, keep, in, out);
        if (together) {
            const float *vx = purr_table_column(t, c, chunk, first + 3);
            const float *vy = purr_table_column(t, c, chunk, first + 4);
            const float *vz = purr_table_column(t, c, chunk, first + 5);
            if (keep)
                advance_three_apart((float *)out[0], (float *)out[1], (float *)out[2],
                                    (const float *)in[0], (const float *)in[1], (const float *)in[2],
                                    vx, vy, vz, rows);
            else
                advance_three((float *)out[0], (float *)out[1], (float *)out[2], vx, vy, vz, rows);
        } else {
            for (uint32_t axis = 0; axis < 3; ++axis) {
                const float *velocity = purr_table_column(t, c, chunk, first + 3 + axis);
                if (keep) advance_apart((float *)out[axis], (const float *)in[axis], velocity, rows);
                else advance((float *)out[axis], velocity, rows);
            }
        }
        purr_table_lanes_end(t, c, chunk, first, 3, out);
    }
    ++w->purr_identity_clock;
    ++w->Time.tick;
    w->Time.t = (float)w->Time.tick * w->Time.dt;
}

static int order_ns(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static int compare(uint32_t count)
{
    uint64_t expected[warmup + samples];
    for (int keep = 0; keep < 2; ++keep) {
        // All six orders, so each variant runs twice in each position.
        static const int order[rounds][variants] = {
            {generated, separate, fused}, {fused, separate, generated},
            {separate, fused, generated}, {generated, fused, separate},
            {fused, generated, separate}, {separate, generated, fused}
        };
        uint64_t ns[variants][total];
        for (int round = 0; round < rounds; ++round) {
            for (int turn = 0; turn < variants; ++turn) {
                const int variant = order[round][turn];
                purr_world_init(&world, 1.0f / 60.0f);
                world.Population.pending = (int32_t)count;
                purr_world_tick(&world);
                if (world.arch0_Mover.count != count || world.arch0_Mover.holes) return 1;
                uint64_t previous = purr_world_hash(&world);
                for (int i = 0; i < warmup + samples; ++i) {
                    if (keep) purr_world_copy(&snapshot, &world);
                    const uint64_t start = purr_time_now_ns();
                    if (variant != generated) handwritten(&world, keep, variant == fused);
                    else purr_world_tick(&world);
                    const uint64_t elapsed = purr_time_now_ns() - start;
                    if (i >= warmup) ns[variant][round * samples + i - warmup] = elapsed;
                    const uint64_t hash = purr_world_hash(&world);
                    if (!keep && !round && !turn) expected[i] = hash;
                    if (hash != expected[i] || (keep && purr_world_hash(&snapshot) != previous)) {
                        fprintf(stderr, "%u movers: mismatch at tick %d, round %d, %s, snapshot=%d\n",
                                count, world.Time.tick, round, names[variant], keep);
                        return 1;
                    }
                    previous = hash;
                }
                purr_world_free(&snapshot);
                purr_world_free(&world);
            }
        }
        printf("%6u movers %-8s", count, keep ? "snapshot" : "in-place");
        for (int variant = 0; variant < variants; ++variant) {
            qsort(ns[variant], total, sizeof(uint64_t), order_ns);
            printf("  %s %" PRIu64 "/%" PRIu64 "/%" PRIu64, names[variant],
                   ns[variant][total / 2 - 1], ns[variant][total * 95 / 100 - 1], ns[variant][total * 99 / 100 - 1]);
        }
        printf("  final %016" PRIx64 "\n", expected[warmup + samples - 1]);
    }
    return 0;
}

int main(void)
{
    printf("Single-thread tick p50/p95/p99 in ns, %d rounds of %d ticks, %d warmup\n",
           rounds, samples, warmup);
    return compare(1000) || compare(10000) || compare(100000);
}
