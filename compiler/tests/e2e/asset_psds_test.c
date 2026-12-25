#include <stdlib.h>

#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static purr_world world, twin;
static purr_local local;
static purr_views views;

static bool near(const float a, const float b)
{
    return a - b < 1e-6f && b - a < 1e-6f;
}

static bool color(const purr_color c, const int r, const int g, const int b, const int a, const int max)
{
    return near(c.r, (float)r / (float)max) && near(c.g, (float)g / (float)max)
        && near(c.b, (float)b / (float)max) && near(c.a, (float)a / (float)max);
}

PURR_TEST(psd_assets_are_read_by_the_match_through_grids_lists_and_maps)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    const Probe *p = &world.Probe;
    PURR_CHECK(p->rawSize.x == 2 && p->rawSize.y == 2 && p->rleSize.x == 3 && p->rleSize.y == 2);
    PURR_CHECK(color(p->red, 255, 0, 0, 255, 255));
    PURR_CHECK(color(p->green, 0, 255, 0, 255, 255));
    PURR_CHECK(color(p->blue, 0, 0, 255, 255, 255));
    PURR_CHECK(color(p->mixed, 51, 102, 153, 255, 255));
    PURR_CHECK(color(p->word, 12345, 45678, 20000, 65535, 65535));
    PURR_CHECK(color(p->lowBit, 1, 32768, 65534, 65535, 65535));
    PURR_CHECK(p->lowBit.r == 1.0f / 65535.0f); // Not an 8-bit approximation.
    PURR_CHECK(color(p->partial, 51, 102, 153, 85, 255));
    PURR_CHECK(color(p->transparent, 0, 0, 0, 0, 255));
    PURR_CHECK(color(p->opaqueSpot, 255, 0, 0, 255, 255));
    PURR_CHECK(color(p->layer16, 51, 102, 153, 170, 255));
    PURR_CHECK(color(p->listed, 51, 102, 153, 85, 255));
    PURR_CHECK(color(p->keyed, 12345, 45678, 20000, 65535, 65535));
    PURR_CHECK(color(p->solo, 1, 32768, 65534, 65535, 65535));
    PURR_CHECK(color(p->soloKeyed, 0, 255, 0, 170, 255));
    PURR_CHECK(p->gridCount == 10 && p->mapCount == 10 && p->soloCount == 1 && p->soloMapCount == 1);
    PURR_CHECK(p->hasRaw && !p->hasAbsent && p->sameFile);
    const purr_pack_entry *first = purr_pack_find("raw8", PURR_PACK_GRID), *second = purr_pack_find("raw8Again", PURR_PACK_GRID);
    PURR_CHECK(first && second && first->offset == second->offset); // One file's grid is packed once.
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    purr_world_pack(&world, bytes, size);
    PURR_REQUIRE(purr_world_unpack(&twin, bytes, size));
    PURR_CHECK(purr_world_hash(&twin) == purr_world_hash(&world));
    free(bytes);
    purr_world_free(&twin);
    purr_world_free(&world);
    purr_pack_unload();
}

// Whether the cells a view copied out of a grid, row by row, are these colors, each channel out of `max`.
static bool cells_are(const purr_list cells, const int32_t count, const uint16_t (*want)[4], const int max)
{
    if (purr_list_read_count(&local.heap, cells) != count) return false;
    for (int32_t i = 0; i < count; i++) {
        const purr_color *c = purr_list_read(&local.heap, cells, i, sizeof(purr_color));
        if (!c || !color(*c, want[i][0], want[i][1], want[i][2], want[i][3], max)) return false;
    }
    return true;
}

PURR_TEST(psd_assets_are_read_by_a_view_through_grids_lists_and_maps)
{
    // rle8.psd's image, three by two, with its straight colors under its alpha; and raw16.psd's, two by two
    static const uint16_t rle[6][4] = {{255, 0, 0, 85}, {51, 102, 153, 85}, {0, 0, 0, 0},
                                       {0, 255, 0, 170}, {0, 0, 255, 170}, {51, 102, 153, 170}};
    static const uint16_t words[4][4] = {{0, 65535, 1, 65535}, {1, 32768, 65534, 65535},
                                         {12345, 45678, 20000, 65535}, {65535, 0, 32767, 65535}};
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Art.gridCount == 10 && local.Art.mapCount == 10);
    PURR_CHECK(local.Art.soloCount == 1 && local.Art.soloMapCount == 1);
    PURR_CHECK(local.Art.size.x == 3 && local.Art.size.y == 2);
    PURR_CHECK(cells_are(local.Art.whole, 6, rle, 255));     // By its name
    PURR_CHECK(cells_are(local.Art.kept, 6, rle, 255));      // The glob's list's seventh
    PURR_CHECK(cells_are(local.Art.keyed, 6, rle, 255));     // The glob's map's, by its path
    PURR_CHECK(cells_are(local.Art.soloKeyed, 6, rle, 255)); // One file as a map
    PURR_CHECK(cells_are(local.Art.solo, 4, words, 65535));  // One file as a list: 16 bits a channel, as they are
    purr_local_free(&local);
    purr_world_free(&world);
    purr_pack_unload();
}
