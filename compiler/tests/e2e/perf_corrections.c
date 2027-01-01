#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr/embed_game.h"
#include "purr/time.h"

// What a frame of a predicting client spends on smoothing when every guess was wrong, apart from simulating: taking up
// the corrections (purr_local_correct), easing them (purr_local_age_views) and the packet with them in it. The digest
// is of every packet's bytes: the same before and after a change that only makes this faster.

extern const purr_embed_game purr_game_embed;

enum { warmup = 60, samples = 300 };
static purr_world now, before, before_previous, after, after_previous;
static purr_local local, uncorrected;
static purr_packet packet;

static int compare(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static void tick(purr_world *previous, purr_world *world, const float push)
{
    purr_world_copy(previous, &now);
    purr_world_copy(world, &now);
    world->Steer.push = purr_f3(push, 0, -push * 0.5f);
    purr_world_tick(world);
}

static void measure(const uint32_t count, const int32_t life, const int32_t every, const int32_t still, const bool level)
{
    static uint64_t times[4][samples];
    purr_local_init(&local);
    purr_local_init(&uncorrected);
    purr_world_init(&now, 1.0f / 60.0f);
    now.Population.pending = (int32_t)count;
    now.Population.life = life;
    now.Population.every = every;
    now.Population.still = still;
    now.Population.level = level;
    purr_world_tick(&now);
    uint64_t digest = UINT64_C(14695981039346656037);
    for (int i = -warmup; i < samples; i++) {
        const float push = (float)((i + warmup) % 7 - 3) * 0.01f;
        tick(&before_previous, &before, push + 0.02f); // What was guessed and drawn
        tick(&after_previous, &after, push);           // What it was
        const purr_view_correction c = {.before = &before, .before_previous = &before_previous, .after = &after,
            .after_previous = &after_previous, .alpha = 0.25f};
        const uint64_t t0 = purr_time_now_ns();
        purr_local_correct(&local, &c);
        const uint64_t t1 = purr_time_now_ns();
        purr_local_age_views(&local, 1.0f / 60.0f, 0.075f);
        const uint64_t t2 = purr_time_now_ns();
        purr_game_embed.view(&after, &after_previous, 0.5f, &local, 0, &packet);
        const uint64_t t3 = purr_time_now_ns();
        purr_game_embed.view(&after, &after_previous, 0.5f, &uncorrected, 0, &packet);
        const uint64_t t4 = purr_time_now_ns();
        purr_game_embed.view(&after, &after_previous, 0.5f, &local, 0, &packet);
        digest = purr_hash_more(digest, packet.bytes, packet.size);
        purr_world_copy(&now, &after);
        if (i < 0) continue;
        times[0][i] = t1 - t0;
        times[1][i] = t2 - t1;
        times[2][i] = t3 - t2;
        times[3][i] = t4 - t3;
    }
    for (int k = 0; k < 4; k++) qsort(times[k], samples, sizeof times[k][0], compare);
    if (still) printf("%7d that stand and ", still);
    if (level) printf("never turning, ");
    printf("%7u bodies%s: correct %8.1f us, age %7.1f us, packet %8.1f us (%8.1f with nothing corrected), digest %016" PRIx64 "\n", count,
           life ? ", some replaced each tick" : every ? ", one in 20 wrong" : "", (double)times[0][samples / 2] * 1e-3, (double)times[1][samples / 2] * 1e-3,
           (double)times[2][samples / 2] * 1e-3, (double)times[3][samples / 2] * 1e-3, digest);
    fflush(stdout);
    purr_packet_free(&packet);
    purr_local_free(&local);
    purr_local_free(&uncorrected);
    purr_world_free(&now);
    purr_world_free(&before);
    purr_world_free(&before_previous);
    purr_world_free(&after);
    purr_world_free(&after_previous);
}

// With a number (1000, 10000 or 100000), the cases of so many alone: a second or two, for two builds to take turns
int main(const int count, char **arguments)
{
    static const uint32_t counts[] = {1000, 10000, 100000};
    const uint32_t only = count > 1 ? (uint32_t)strtoul(arguments[1], NULL, 10) : 0u;
    for (int which = 0; which < 5; which++) {
        for (int i = 0; i < 3; i++) {
            if (only && counts[i] != only) continue;
            if (which == 3) measure(100, 0, 0, (int32_t)counts[i], false);
            else measure(counts[i], which == 1 ? 500 : 0, which == 2 ? 20 : 0, 0, which == 4);
        }
    }
    return 0;
}
