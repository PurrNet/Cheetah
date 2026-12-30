// A match carried from each of six builds of one game to each (purr/migrate.h), which differ in what they keep of a list, a
// map, a set, an array or a struct: the value itself, or an object of the match's, that says when it was made, which one it
// is, both or neither. `keeps` has a build write its match, and what it comes to in the ticks after; `carried` has a build
// go on with what every one wrote, and come to the same.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/intake.h"
#include "purr/migrate.h"
#include "purr_test.h"

extern const purr_layout purr_game_layout;

enum { KEPT_AT = 5, GOES_ON = 6 }; // Ticks

static const char *const builds[] = {"plain", "stored", "lent", "plain_hides", "hides", "hides_lent"};

static purr_world world;

static void file_of(const char *build, char *name, const size_t size) { snprintf(name, size, "kinds_%s.kept", build); }

// Every block of its heaps and every object is one a value names
static bool nothing_left(void)
{
    purr_intake_counts w;
    return purr_world_intake(&world, &w) && w.out - w.waiting == w.named;
}

PURR_TEST(keeps)
{
    char name[64];
    file_of(KINDS_BUILD, name, sizeof name);
    FILE *f = fopen(name, "wb");
    PURR_REQUIRE(f != NULL);
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < KEPT_AT; i++) purr_world_tick(&world);
    uint32_t sizes[2];
    void *layout = purr_layout_pack(&purr_game_layout, &sizes[0]);
    sizes[1] = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(sizes[1]);
    PURR_REQUIRE(layout != NULL && bytes != NULL && purr_world_pack(&world, bytes, sizes[1]) == sizes[1]);
    fwrite(sizes, sizeof sizes, 1, f);
    fwrite(layout, 1, sizes[0], f);
    fwrite(bytes, 1, sizes[1], f);
    free(layout);
    free(bytes);
    for (int i = 0; i < GOES_ON; i++) {
        purr_world_tick(&world);
        fwrite(&world.Board.sum, sizeof world.Board.sum, 1, f);
    }
    PURR_CHECK(world.Board.sum != 0 && nothing_left() && fclose(f) == 0);
    purr_world_free(&world);
}

static void goes_on_from(const char *build)
{
    char name[64];
    file_of(build, name, sizeof name);
    FILE *f = fopen(name, "rb");
    PURR_REQUIRE(f != NULL);
    uint32_t sizes[2], size = 0;
    PURR_REQUIRE(fread(sizes, sizeof sizes, 1, f) == 1);
    void *layout = malloc(sizes[0]), *bytes = malloc(sizes[1]), *to = NULL;
    int32_t sums[GOES_ON];
    PURR_REQUIRE(layout != NULL && bytes != NULL && fread(layout, 1, sizes[0], f) == sizes[0]);
    PURR_REQUIRE(fread(bytes, 1, sizes[1], f) == sizes[1] && fread(sums, sizeof sums, 1, f) == 1);
    fclose(f);
    const purr_layout *from = purr_layout_unpack(layout, sizes[0]);
    PURR_REQUIRE(from != NULL);
    purr_migration m;
    const bool ok = purr_migrate_world(from, &from->match, bytes, sizes[1], &purr_game_layout, &purr_game_layout.match, &to, &size, &m);
    if (!ok) printf("    from %s: %s\n", build, m.failed);
    PURR_REQUIRE(ok && purr_world_unpack(&world, to, size));
    PURR_CHECK(m.tasks_dropped == 0 && m.entities_dropped == 0 && nothing_left());
    // An object that holds itself (Board.knot) can't be a plain value: that place starts again, and it's said
    const bool plain = strstr(KINDS_BUILD, "plain") != NULL, was_plain = strstr(build, "plain") != NULL;
    PURR_CHECK(m.fields_reset == (plain && !was_plain ? 1u : 0u));
    for (int i = 0; i < GOES_ON; i++) {
        purr_world_tick(&world);
        if (world.Board.sum != sums[i]) printf("    from %s, tick %d: %d, and it came to %d there\n", build, i, world.Board.sum, sums[i]);
        PURR_CHECK(world.Board.sum == sums[i]);
    }
    PURR_CHECK(nothing_left());
    purr_world_free(&world);
    free(to);
    free(layout);
    free(bytes);
}

PURR_TEST(carried)
{
    for (size_t i = 0; i < sizeof builds / sizeof *builds; i++) goes_on_from(builds[i]);
}
