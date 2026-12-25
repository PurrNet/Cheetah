// The calls of .NET's own that gameplay code makes (`params`, `char.IsDigit`, `string.Join` and text's other methods,
// `System.Math`) are in the simulation what they are in C# (compiler/csharp/tests/dotnet-calls, whose lowered Purr this
// is). dotnet_calls_csharp.h is the fixture's own dotnet-calls.csharp.expected, which purr-cs writes by running the same
// C# as plain C# (compiler/csharp/Cli/PlainRun.cs); it asks .NET of every character there is.

#include "game.h"
#include "dotnet_calls_csharp.h"
#include "purr_test.h"

static purr_world world;

#define FIND(Type)                                                             \
    static bool find_##Type(Type *out)                                         \
    {                                                                          \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {            \
            const purr_entity e = purr_entity_in_slot(&world.entities, i);     \
            if (!purr_has_##Type(&world, e)) continue;                         \
            *out = purr_get_##Type(&world, e);                                 \
            return true;                                                       \
        }                                                                      \
        return false;                                                          \
    }
FIND(Packs)
FIND(Letters)
FIND(Words)
FIND(Sums)

#define SAME(field) PURR_CHECK((long long)f.field == (long long)c->field)
#define EXACT(field) PURR_CHECK(f.field == c->field)

static void same_packs(const csharp_Packs *c)
{
    Packs f = {0};
    PURR_REQUIRE(find_Packs(&f));
    SAME(ticks); SAME(most); SAME(single); SAME(none); SAME(handed); EXACT(mean); EXACT(whole); SAME(any);
    SAME(anyText); SAME(scaled); SAME(scaledNone); SAME(scaledNamed); SAME(doubled); SAME(kept); SAME(letters);
    SAME(rows); SAME(weigh); SAME(tail); SAME(own); SAME(local); SAME(sum);
}

static void same_letters(const csharp_Letters *c)
{
    Letters f = {0};
    PURR_REQUIRE(find_Letters(&f));
    SAME(ticks); SAME(digits); SAME(letters); SAME(either); SAME(uppers); SAME(lowers); SAME(spaces);
    SAME(digitHash); SAME(letterHash); SAME(eitherHash); SAME(upperHash); SAME(lowerHash); SAME(spaceHash);
    SAME(cased); SAME(score);
}

static void same_words(const csharp_Words *c)
{
    Words f = {0};
    PURR_REQUIRE(find_Words(&f));
    SAME(ticks); SAME(joined); SAME(joinedOf); SAME(joinedMixed); SAME(joinedChain); SAME(joinedKept);
    SAME(joinedNone); SAME(joinedLetters); SAME(concat); SAME(padded); SAME(paddedWide); SAME(inserted);
    SAME(removed); SAME(trimmed); SAME(trimmedOf); SAME(repeated); SAME(made); SAME(characters); SAME(last);
    SAME(lastText); SAME(lastNone); SAME(from); SAME(fromNone); SAME(same); SAME(sameNot); SAME(alike); SAME(has);
    SAME(starts); SAME(ends); SAME(among); SAME(at); SAME(splitFull); SAME(splitAny); SAME(splitSpaces);
    SAME(splitText); SAME(pieces); SAME(middle); SAME(tail); SAME(head); SAME(ends2); SAME(part); SAME(whole);
}

static void same_sums(const csharp_Sums *c)
{
    Sums f = {0};
    PURR_REQUIRE(find_Sums(&f));
    SAME(ticks); EXACT(precise); EXACT(single); EXACT(root); EXACT(rootOfInt); EXACT(floored); EXACT(raised);
    EXACT(cut); EXACT(near); EXACT(far); EXACT(least); EXACT(held); EXACT(most); EXACT(sharp); SAME(whole);
    SAME(sign); SAME(signOf); SAME(clamped); SAME(rounded); SAME(half); SAME(other); SAME(large);
}

PURR_TEST(dotnets_calls_give_what_csharp_gives_tick_by_tick)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Packs f = {0};
    // The scene's entities are made in the first tick: the ticks until each has run once count for nothing
    for (int i = 0; i < 4 && !(find_Packs(&f) && f.ticks == 1); i++) purr_world_tick(&world);
    PURR_CHECK(find_Packs(&f) && f.ticks == 1);
    const int ticks = (int)(sizeof CSHARP_Packs / sizeof CSHARP_Packs[0]);
    PURR_CHECK(ticks == 40 && sizeof CSHARP_Letters / sizeof CSHARP_Letters[0] == 40);
    for (int k = 1; k <= ticks; k++) {
        if (k > 1) purr_world_tick(&world);
        same_packs(&CSHARP_Packs[k - 1]);
        same_letters(&CSHARP_Letters[k - 1]);
        same_words(&CSHARP_Words[k - 1]);
        same_sums(&CSHARP_Sums[k - 1]);
    }
    purr_world_free(&world);
}
