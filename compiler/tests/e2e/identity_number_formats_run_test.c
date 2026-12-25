// A number's format in the simulation's text, for a game written in C# (compiler/csharp/tests/identity-number-formats,
// whose lowered Purr this is): `F`, `N`, `P`, `D` and `X` with a precision and a pattern of `0`, `#`, `.` and `,`,
// written as Unity writes them with the invariant culture. Every string below is what Unity 6000.0.85f2's class
// library wrote for the same C# (the class's Update run in Unity's batch mode, and on .NET 8.0.34
// beside it, whose text is in a comment where it differs). Unity takes a number's first 15 significant digits (7 of a
// float), a half up, and rounds those a half away from zero to the format's places: 0.125 is "0.13" by `F2` and by
// `0.00`, 1e15 + 0.5 is "1,000,000,000,000,000.00", and what rounds to 0 has no '-' (-0.000125 by `F2` is "0.00").
// .NET 8 rounds `F`, `N` and `P` from the exact value with a tie to the even digit, and keeps the '-'.
//
// The scene: one Clock. Each tick its Update counts the tick and sets the clock 0.125 s further on.

#include <stdint.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static purr_entity the_clock(void)
{
    purr_entity found = {0};
    uint32_t count = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Clock(&world, e)) continue;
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

// What Unity wrote at the end of a tick: the lap's time ("mm:ss.fff"), the score (`N0`), the share (`P1`), the
// seconds by `F2` and by `0.00`, and the rest in one interpolation
static const struct {
    int32_t ticks;
    const char *lap, *score, *share, *standard, *pattern, *mixed;
} unity[] = {
    // .NET 8: standard "0.12", mixed "001|0001|-1,000|-0.00|0.1|1,000,000,000,000,000.00|01|0.12|01|1,500|.13"
    {1, "00:07.688", "1,234,567", "1.6 %", "0.13", "0.13",
     "001|0001|-1,000|0.00|0.1|1,000,000,000,000,000.00|01|0.13|01|1,500|.13"},
    // .NET 8: mixed "002|0002|-2,000|-0.00|0.3|2,000,000,000,000,000.00|02|0.25|02|3,000|.25"
    {2, "00:15.375", "2,469,134", "3.1 %", "0.25", "0.25",
     "002|0002|-2,000|0.00|0.3|2,000,000,000,000,000.00|02|0.25|02|3,000|.25"},
    // .NET 8: mixed "003|0003|-3,000|-0.00|0.4|3,000,000,000,000,000.00|03|0.38|03|4,500|.38"
    {3, "00:23.063", "3,703,701", "4.7 %", "0.38", "0.38",
     "003|0003|-3,000|0.00|0.4|3,000,000,000,000,000.00|03|0.38|03|4,500|.38"},
    // .NET 8: share "6.2 %", mixed "004|0004|-4,000|-0.00|0.5|4,000,000,000,000,000.00|04|0.50|04|6,000|.5"
    {4, "00:30.750", "4,938,268", "6.3 %", "0.50", "0.50",
     "004|0004|-4,000|0.00|0.5|4,000,000,000,000,000.00|04|0.50|04|6,000|.5"},
    // .NET 8: standard "0.62", mixed "005|0005|-5,000|-0.00|0.6|5,000,000,000,000,000.00|05|0.62|05|7,500|.63"
    {5, "00:38.438", "6,172,835", "7.8 %", "0.63", "0.63",
     "005|0005|-5,000|0.00|0.6|5,000,000,000,000,000.00|05|0.63|05|7,500|.63"},
    // .NET 8: mixed "008|0008|-8,000|-0.00|1|8,000,000,000,000,000.00|08|1.00|08|12,000|1"
    {8, "01:01.500", "9,876,536", "12.5 %", "1.00", "1.00",
     "008|0008|-8,000|0.00|1|8,000,000,000,000,000.00|08|1.00|08|12,000|1"},
    // .NET 8: mixed "010|000A|-10,000|-0.00|1.3|10,000,000,000,000,000.00|10|1.25|0a|15,000|1.25"
    {10, "01:16.875", "12,345,670", "15.6 %", "1.25", "1.25",
     "010|000A|-10,000|0.00|1.3|10,000,000,000,000,000.00|10|1.25|0a|15,000|1.25"},
    // .NET 8: mixed "012|000C|-12,000|-0.00|1.5|12,000,000,000,000,000.00|12|1.50|0c|18,000|1.5"
    {12, "01:32.250", "14,814,804", "18.8 %", "1.50", "1.50",
     "012|000C|-12,000|0.00|1.5|12,000,000,000,000,000.00|12|1.50|0c|18,000|1.5"},
    // .NET 8: standard "1.62", mixed "013|000D|-13,000|-0.00|1.6|13,000,000,000,000,000.00|13|1.62|0d|19,500|1.63"
    {13, "01:39.938", "16,049,371", "20.3 %", "1.63", "1.63",
     "013|000D|-13,000|0.00|1.6|13,000,000,000,000,000.00|13|1.63|0d|19,500|1.63"},
    // .NET 8: mixed "016|0010|-16,000|-0.00|2|16,000,000,000,000,000.00|16|2.00|10|24,000|2"
    {16, "02:03.000", "19,753,072", "25.0 %", "2.00", "2.00",
     "016|0010|-16,000|0.00|2|16,000,000,000,000,000.00|16|2.00|10|24,000|2"},
    // .NET 8: share "31.2 %", mixed "020|0014|-20,000|-0.00|2.5|20,000,000,000,000,000.00|20|2.50|14|30,000|2.5"
    {20, "02:33.750", "24,691,340", "31.3 %", "2.50", "2.50",
     "020|0014|-20,000|0.00|2.5|20,000,000,000,000,000.00|20|2.50|14|30,000|2.5"},
};

PURR_TEST(identity_number_formats_run_each_tick_is_what_unity_writes)
{
    purr_world_init(&world, 1.0f / 30.0f);
    int32_t at = 0;
    for (int32_t tick = 1; tick <= 20; tick++) {
        purr_world_tick(&world);
        const Clock clock = purr_get_Clock(&world, the_clock());
        PURR_CHECK(clock.ticks == tick);
        if (at >= (int32_t)(sizeof unity / sizeof unity[0]) || unity[at].ticks != tick) continue;
        PURR_CHECK(text_is(clock.lap, unity[at].lap));
        PURR_CHECK(text_is(clock.score, unity[at].score));
        PURR_CHECK(text_is(clock.share, unity[at].share));
        PURR_CHECK(text_is(clock.standard, unity[at].standard));
        PURR_CHECK(text_is(clock.pattern, unity[at].pattern));
        PURR_CHECK(text_is(clock.mixed, unity[at].mixed));
        at++;
    }
    PURR_CHECK(at == (int32_t)(sizeof unity / sizeof unity[0]));
    purr_world_free(&world);
}
