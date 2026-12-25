// Two machines whose CPUs make other NaNs (nan_bits.purr): x86's has its sign bit set and ARM's hasn't. Their worlds
// hold other bytes, and are the same world.

#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

enum { TICKS = 60 };

static uint32_t other; // 1 while the machine whose CPU makes the other NaN ticks
static uint32_t turn;  // ...and where it's 2, each NaN is the other than the one before

static uint32_t sign(void)
{
    return other == 2u ? turn++ & 1u : other;
}

float Missing(void)
{
    const uint32_t bits = sign() ? 0x7FC00000u : 0xFFC00000u;
    float x;
    memcpy(&x, &bits, sizeof x);
    return x;
}

double MissingDouble(void)
{
    const uint64_t bits = sign() ? UINT64_C(0x7FF8000000000000) : UINT64_C(0xFFF8000000000000);
    double x;
    memcpy(&x, &bits, sizeof x);
    return x;
}

static void tick_as(purr_world *w, const uint32_t machine)
{
    other = machine;
    purr_world_tick(w);
}

static void check_heard(const purr_world *a, const purr_world *b)
{
    PURR_CHECK(a->Heard.changes == b->Heard.changes && a->Heard.steps == b->Heard.steps);
    PURR_CHECK(a->Heard.bits == b->Heard.bits && a->Heard.hash == b->Heard.hash && a->Heard.doubles == b->Heard.doubles);
}

// `from`'s world as `to`, with the base `had`, reads it
static void check_delta(const purr_world *from, const purr_world *from_base, const purr_world *had)
{
    uint32_t size;
    uint8_t *bytes = purr_game_api.pack_delta(from, from_base, NULL, 0, false, &size);
    purr_world got = {0};
    PURR_CHECK(bytes && purr_game_api.unpack_delta(&got, had, bytes, size));
    PURR_CHECK(purr_world_hash(&got) == purr_world_hash(from));
    purr_world_free(&got);
    free(bytes);
}

PURR_TEST(nan_bits_two_cpus_are_one_match)
{
    static purr_world w[3], before[3];
    for (uint32_t m = 0; m < 3u; m++) {
        other = m;
        purr_world_init(&w[m], 0.1f);
    }
    int apart = 0;
    for (int t = 0; t < TICKS; t++) {
        uint64_t hash[3], seen[3][2];
        uint8_t *sent[3] = {0};
        uint32_t size[3] = {0};
        for (uint32_t m = 0; m < 3u; m++) {
            purr_world_copy(&before[m], &w[m]);
            tick_as(&w[m], m);
            hash[m] = purr_world_hash(&w[m]);
            for (int32_t p = 0; p < 2; p++) seen[m][p] = purr_game_api.client_hash(&w[m], purr_player_from_index(p));
            sent[m] = purr_game_api.client_state(&w[m], purr_player_from_index(0), &size[m]);
        }
        apart += memcmp(&w[0].Station.gone, &w[1].Station.gone, sizeof(float)) != 0;
        for (uint32_t m = 1; m < 3u; m++) {
            PURR_CHECK(hash[m] == hash[0]);
            PURR_CHECK(seen[m][0] == seen[0][0] && seen[m][1] == seen[0][1]);
            PURR_CHECK(size[m] == size[0] && memcmp(sent[m], sent[0], size[0]) == 0);
            check_heard(&w[m], &w[0]);
            if (t) {
                check_delta(&w[0], &before[0], &before[m]);
                check_delta(&w[m], &before[m], &before[0]);
            }
        }
        for (uint32_t m = 0; m < 3u; m++) {
            free(sent[m]);
            purr_world_free(&before[m]);
        }
    }
    PURR_CHECK(apart > TICKS / 2); // Their bytes did differ
    PURR_CHECK(w[0].Heard.changes > 0 && w[0].Heard.steps > 0);
    for (uint32_t m = 0; m < 3u; m++) purr_world_free(&w[m]);
}

// A value that changes only in which NaN it is is heard by nothing
PURR_TEST(nan_bits_another_nan_is_no_change)
{
    static purr_world w;
    other = 0;
    purr_world_init(&w, 0.1f);
    tick_as(&w, 0);
    int changes = 0;
    for (int t = 1; t < TICKS; t++) {
        const int32_t was = w.Heard.changes;
        tick_as(&w, (uint32_t)t & 1u);
        if (t % 5 != 4 && t % 5 != 0) PURR_CHECK(w.Heard.changes - was < 100); // Station.gone stays missing
        changes += w.Heard.changes - was >= 100;
    }
    PURR_CHECK(changes > 0);
    purr_world_free(&w);
}
