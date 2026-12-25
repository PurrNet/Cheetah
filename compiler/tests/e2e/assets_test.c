#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assets_same.h"
#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

// The pack, as C (purr_add_game's --pack-c for HOST programs).
extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static purr_world world;
static purr_world twin;
static purr_local local;
static purr_views views;
static purr_devices devices;

static bool near(const float a, const float b)
{
    return a - b < 1e-6f && b - a < 1e-6f;
}

static bool color_is(const purr_color c, const int r, const int g, const int b, const int a)
{
    return near(c.r, (float)r / 255.0f) && near(c.g, (float)g / 255.0f) && near(c.b, (float)b / 255.0f) && near(c.a, (float)a / 255.0f);
}

static bool text_is(const purr_world *w, const purr_text t, const char *want)
{
    const purr_str s = purr_text_read(&w->heap, t);
    return (size_t)s.bytes == strlen(want) && memcmp(s.ptr, want, (size_t)s.bytes) == 0;
}

// Every kind of asset, read by match code as a value of its type.
PURR_TEST(assets_read_as_values_of_their_types)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    const Probe *p = &world.Probe;
    PURR_CHECK(p->heroWidth == 8 && p->heroHeight == 6);
    PURR_CHECK(color_is(p->corner, 0, 0, 100, 255));
    PURR_CHECK(color_is(p->atOne, 30, 80, 100, 255));
    PURR_CHECK(near(p->alphaLast, 0.0f)); // The last column is clear
    PURR_CHECK(p->heroCells == 48);
    PURR_CHECK(p->sameHero);
    PURR_CHECK(p->rulesLength == 26 && p->rulesStart);
    int sum = 0;
    for (int i = 0; i < 300; i++) sum += (i * 7) % 256;
    PURR_CHECK(p->tableSum == sum && p->tableCount == 300 && p->tableFirst == 0 && p->tableAgainSum == sum);
    PURR_CHECK(p->runCount == 3);
    PURR_CHECK(color_is(p->runTwo, 100, 0, 100, 255));
    PURR_CHECK(p->hasRunOne && !p->hasRunNine);
    PURR_CHECK(color_is(p->byName, 50, 0, 0, 255));
    PURR_CHECK(text_is(&world, p->noteA, "alpha"));
    PURR_CHECK(p->noteCount == 2 && p->noteListCount == 2); // The list's glob has a '*' for the folder, which is one folder deep
    PURR_CHECK(text_is(&world, p->noteFirst, "alpha")); // a.txt before b.txt: by their paths' bytes
    PURR_CHECK(p->pngCount == 8); // Original five plus images/reference.png and two malformed-image fixtures
    PURR_CHECK(p->pngFirstByte == 'o'); // bad.png's second byte
    PURR_CHECK(text_is(&world, p->nested, "alpha"));
    PURR_CHECK(text_is(&world, p->copied, "R\xc3\xa8gles: be kind.\nLine two."));
    PURR_CHECK(purr_list_read_count(&world.heap, p->kept) == 300);
    // One file where the type holds many: a list of that one, and a map of it under its path as written
    PURR_CHECK(p->oneNoteCount == 1 && text_is(&world, p->oneNote, "beta\n"));
    PURR_CHECK(p->oneRunCount == 1 && p->oneRunKeyed && color_is(p->oneRunPixel, 100, 0, 100, 255)); // run[2]'s, by its own name
    PURR_CHECK(p->oneTableCount == 1 && p->oneTableBytes == 300);
    PURR_CHECK(text_is(&world, p->oneRules, "R\xc3\xa8gles: be kind.\nLine two.")); // Keyed by the path a constant says
    PURR_CHECK(p->noteLength == 5);
    // Text of a list and of a map says its characters, as the text alone does: 26, where the file has 27 bytes
    PURR_CHECK(p->textsCount == 1 && p->textsLength == 26 && p->oneRulesLength == 26 && p->sameRules);
    PURR_CHECK(p->rulesBytes == 27);
    const purr_pack_entry *one = purr_pack_find("oneNote", PURR_PACK_LIST);
    PURR_CHECK(one != NULL && one->size == 1 && one->extra == PURR_PACK_TEXT);
    // So such a file is in the pack as its text and as its bytes; one of a byte a character is there once
    const purr_pack_entry *text = purr_pack_find("rules", PURR_PACK_TEXT), *raw = purr_pack_find("rulesBytes", PURR_PACK_BYTES);
    PURR_CHECK(text != NULL && raw != NULL && text->offset != raw->offset && text->extra == 26 && raw->size == 27);
    const purr_text *listed = purr_list_at((purr_list){purr_pack_handle(purr_pack_find("texts", PURR_PACK_LIST))}, 0, sizeof(purr_text));
    PURR_CHECK(listed != NULL && listed->at == purr_pack_handle(text)); // The list's is the text's own block
    const purr_text *noted = purr_list_at((purr_list){purr_pack_handle(one)}, 0, sizeof(purr_text));
    PURR_CHECK(noted != NULL && purr_text_view(*noted).chars == 5 && purr_text_view(*noted).bytes == 5); // "beta\n"
    const purr_list *tabled = purr_list_at((purr_list){purr_pack_handle(purr_pack_find("oneTable", PURR_PACK_LIST))}, 0, sizeof(purr_list));
    PURR_CHECK(tabled != NULL && tabled->at == purr_pack_handle(purr_pack_find("table", PURR_PACK_BYTES))); // Bytes: one block for every name

    // What was copied into the world is the world's own: it comes back from its bytes
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    purr_world_pack(&world, bytes, size);
    PURR_REQUIRE(purr_world_unpack(&twin, bytes, size));
    PURR_CHECK(purr_world_hash(&twin) == purr_world_hash(&world));
    PURR_CHECK(text_is(&twin, twin.Probe.copied, "R\xc3\xa8gles: be kind.\nLine two.") && purr_list_read_count(&twin.heap, twin.Probe.kept) == 300);
    free(bytes);
    purr_world_free(&twin);
    purr_world_free(&world);
}

// Nothing of an asset is in a world: its size and its empty hash are the
// game's without them (assets_plain.purr, assets_same.h).
PURR_TEST(assets_are_in_no_world)
{
    purr_world_init(&world, 1.0f / 60.0f);
    const uint64_t hash = purr_world_hash(&world);
    if (hash != ASSETS_EMPTY_WORLD_HASH) printf("assets_same.h: empty world hash 0x%016llx\n", (unsigned long long)hash);
    PURR_CHECK(hash == ASSETS_EMPTY_WORLD_HASH);
    purr_world_free(&world);
}

// A view reads an asset's grid by name, as match code does: its size and its
// cells, the same every frame.
PURR_TEST(assets_are_read_by_views)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    purr_local_init(&local);
    for (int frame = 0; frame < 2; frame++) {
        purr_views_begin(&views, &devices);
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        const Seen *seen = &local.Seen;
        PURR_CHECK(seen->frames == frame + 1 && seen->width == 8); // What the match read, read from the match
        // hero (8 by 6), and run/1.png (2 by 2) by a name of its own
        PURR_CHECK(seen->heroSize.x == 8 && seen->heroSize.y == 6);
        PURR_CHECK(color_is(seen->heroCell, 30, 80, 100, 255));
        PURR_CHECK(near(seen->heroAlphaLast, 0.0f));
        PURR_CHECK(seen->runOneSize.x == 2 && seen->runOneSize.y == 2);
        PURR_CHECK(color_is(seen->runOneCell, 50, 0, 100, 255));
    }
    purr_local_free(&local);
    purr_world_free(&world);
}

// A pack from another build: what it lacks reads as empty, and the game goes on.
PURR_TEST(assets_missing_from_the_pack_read_as_empty)
{
    purr_pack_builder b = {0};
    size_t size;
    uint8_t *empty = purr_pack_end(&b, &size);
    PURR_REQUIRE(purr_assets_load(empty, size));
    free(empty);
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Probe.heroWidth == 0 && world.Probe.heroCells == 0 && world.Probe.rulesLength == 0 && world.Probe.tableCount == 0);
    PURR_CHECK(world.Probe.runCount == 0 && !world.Probe.hasRunOne && world.Probe.noteCount == 0);
    PURR_CHECK(world.Probe.oneNoteCount == 0 && world.Probe.oneRunCount == 0 && !world.Probe.oneRunKeyed && world.Probe.oneTableCount == 0);
    PURR_CHECK(world.Probe.textsCount == 0 && world.Probe.textsLength == 0 && world.Probe.oneRulesLength == 0 && world.Probe.rulesBytes == 0);
    PURR_CHECK(!purr_assets_load((const uint8_t *)"nonsense", 8));
    purr_world_free(&world);
    purr_pack_unload();
}
