#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool is(const purr_str s, const char *expected)
{
    return s.bytes == (int32_t)strlen(expected) && memcmp(s.ptr, expected, strlen(expected)) == 0;
}

PURR_TEST(defines_are_the_files_the_builds_and_the_packages)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Picked.own == 1);
    PURR_CHECK(world.Picked.fastHere == 0); // #undef, in that file alone
    PURR_CHECK(world.Picked.fastThere == 1);
    PURR_CHECK(world.Picked.localThere == 0); // A file's #define is its own
    PURR_CHECK(world.Picked.fromBuild == 1);
    PURR_CHECK(world.Picked.unknown == 0);
    PURR_CHECK(world.Picked.debugging == DEFINES_DEBUG);
    PURR_CHECK(world.Picked.withExtra == 7);
    PURR_CHECK(world.Picked.withBox2D == 0);
    PURR_CHECK(world.Picked.askedFor == 9 && world.Picked.parts == 0); // PACKAGE_NAMED_<word>: the game's own files have it
    purr_world_free(&world);
}

// defined(NAME) and define(NAME, default): constants of what the build's
// --define NAME=value, its --define NAME, or the file's #define says.
PURR_TEST(defines_are_read_by_code_with_their_values)
{
    purr_world_init(&world, 1.0f);
    const Picked *p = &world.Picked;
    PURR_CHECK(p->prepass && !p->saysFast && p->saysLocal && p->saysWide && p->saysSide && p->saysNew);
    PURR_CHECK(p->sideCount == 50 && p->unset == -12 && p->big == INT64_MIN && p->tiny == 255);
    PURR_CHECK(p->scale == -2.5f && p->distance == 0.1);
    PURR_CHECK(is(purr_text_read(&world.heap, p->title), "Two \"words\", a \\ and a tab:\t.") && is(purr_text_read(&world.heap, p->empty), ""));
    PURR_CHECK(p->quick && !p->slow && p->army == Army_Huge);
    PURR_CHECK(p->many == 5000000000LL); // An int default where a long goes reads a long
    PURR_CHECK(p->spot.x == 0.5f && p->spot.y == 1.0f && p->tint.r == 0.25f && p->tint.a == 1.0f); // A vector's part, a float
    PURR_CHECK(p->sideHere == 1); // #if SIDE, which the build gave a value
    PURR_CHECK(p->sizes.at[0] == 50 && p->sizes.at[1] == 2);
    PURR_CHECK(!p->localInExtra && p->sideInExtra == 50);
    purr_world_tick(&world);
    PURR_CHECK(world.Picked.inCode == 100);
    PURR_CHECK(world.Picked.shadowed == 12); // The struct's own define(x, 3), not the build's
    purr_world_free(&world);
}
