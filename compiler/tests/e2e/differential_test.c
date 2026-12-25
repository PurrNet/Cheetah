#include <stdio.h>
#include <string.h>
#include "game.h"
#include "purr_test.h"
#include "oracle.inc"

static purr_world world;

static uint32_t word(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int32_t signed_word(const uint8_t *p)
{
    uint32_t bits = word(p);
    int32_t value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

static bool check_cases(FILE *oracle)
{
    enum { expressions = sizeof world.Probe.results.at / sizeof world.Probe.results.at[0] };
    uint8_t header[12], row[(expressions + 2) * 4];
    if (fread(header, 1, sizeof header, oracle) != sizeof header || word(header) != PROBE_SEED ||
        word(header + 4) != expressions || word(header + 8) != PROBE_SAMPLES) {
        printf("Invalid differential oracle header. Rebuild purrc_e2e_differential.\n");
        return false;
    }
    for (unsigned sample = 0; sample < PROBE_SAMPLES; ++sample) {
        if (fread(row, 1, sizeof row, oracle) != sizeof row) {
            printf("Differential oracle ended before sample %u\n", sample);
            return false;
        }
        world.Probe.a = signed_word(row);
        world.Probe.b = signed_word(row + 4);
        for (int i = 0; i < expressions; ++i) world.Probe.results.at[i] = ~signed_word(row + 8 + 4 * i);
        purr_world_tick(&world);
        // Smaller subexpressions are tested first, so a failed subtree takes precedence over its parents.
        for (int i = 0; i < expressions; ++i) {
            const int32_t expected = signed_word(row + 8 + 4 * i);
            const int32_t actual = world.Probe.results.at[i];
            if (actual != expected) {
                printf("seed %u expression %d sample %u (%d, %d) expected %d, got %d\n"
                       "node compiler/tests/differential.mjs build/repro %u " PROBE_HOST " --repro %d %u\n",
                       PROBE_SEED, i, sample, (int)world.Probe.a, (int)world.Probe.b, (int)expected, (int)actual,
                       PROBE_SEED, i, sample);
                return false;
            }
        }
    }
    printf("differential " PROBE_HOST " seed %u: %d expressions x %u inputs = %u exact comparisons\n",
           PROBE_SEED, expressions, PROBE_SAMPLES, expressions * PROBE_SAMPLES);
    return fgetc(oracle) == EOF && !ferror(oracle);
}

PURR_TEST(generated_expressions)
{
    FILE *oracle = fopen("oracle.bin", "rb");
    if (!oracle) printf("Run through CTest from the generated differential fixture directory.\n");
    PURR_REQUIRE(oracle != NULL);
    purr_world_init(&world, 1.0f / 60.0f);
    PURR_CHECK(check_cases(oracle));
    purr_world_free(&world);
    fclose(oracle);
}
