#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static purr_world world, twin;
static purr_local local;
static purr_views views;

static bool same_color(const purr_color a, const purr_color b) { return !memcmp(&a, &b, sizeof a); }

PURR_TEST(image_assets_pack_new_formats_as_ordinary_pixels_and_keep_runtime_png_only)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    const Probe *p = &world.Probe;
    PURR_CHECK(p->jpegSize.x == 8 && p->jpegSize.y == 6);
    PURR_CHECK(p->tgaSize.x == 3 && p->tgaSize.y == 2 && p->bmpSize.x == 3 && p->bmpSize.y == 2);
    PURR_CHECK(same_color(p->jpegPixel, p->progressivePixel) && same_color(p->jpegPixel, p->listed));
    PURR_CHECK(p->tgaPixel.g == 1.0f && p->tgaPixel.a == 128.0f / 255.0f);
    PURR_CHECK(p->bmpPixel.g == 1.0f && p->bmpPixel.a == 1.0f && same_color(p->bmpPixel, p->keyed));
    PURR_CHECK(p->listCount == 1 && p->mapCount == 1 && p->sourceSize == 666 && p->sourceFirst == 0xff);
    PURR_CHECK(p->runtimeRefusedJpeg);
    const purr_color *retained = purr_grid_read(&world.heap, p->runtime, 0, 0, 0, &purr_shape_Grid2_Color);
    PURR_REQUIRE(retained != NULL);
    PURR_CHECK(retained->r == 1.0f && retained->g == 0.0f && retained->a == 1.0f);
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

// Whether the cells a view copied out of a grid, row by row, are these colors of a byte a channel.
static bool cells_are(const purr_list cells, const int32_t count, const uint8_t (*want)[4])
{
    if (purr_list_read_count(&local.heap, cells) != count) return false;
    for (int32_t i = 0; i < count; i++) {
        const purr_color *c = purr_list_read(&local.heap, cells, i, sizeof(purr_color));
        if (!c || c->r != (float)want[i][0] / 255.0f || c->g != (float)want[i][1] / 255.0f
            || c->b != (float)want[i][2] / 255.0f || c->a != (float)want[i][3] / 255.0f) return false;
    }
    return true;
}

PURR_TEST(image_assets_are_read_whole_by_a_view_with_their_straight_colors)
{
    // The TGA's six pixels as the file has them, alpha and all; the BMP's, which has no alpha
    static const uint8_t tga[6][4] = {{255, 0, 0, 255}, {0, 255, 0, 128}, {51, 102, 153, 0},
                                      {0, 0, 255, 255}, {0, 0, 255, 255}, {51, 102, 153, 64}};
    static const uint8_t bmp[6][4] = {{255, 0, 0, 255}, {0, 255, 0, 255}, {51, 102, 153, 255},
                                      {0, 0, 255, 255}, {0, 0, 255, 255}, {51, 102, 153, 255}};
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    purr_local_init(&local);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(cells_are(local.Art.tga, 6, tga));
    PURR_CHECK(cells_are(local.Art.keyed, 6, bmp)); // A map of one file, by its path
    // A list of one file: the JPEG, the cell the match read of it
    PURR_CHECK(local.Art.listedSize.x == 8 && local.Art.listedSize.y == 6);
    PURR_CHECK(same_color(local.Art.listed, world.Probe.jpegPixel));
    purr_local_free(&local);
    purr_world_free(&world);
    purr_pack_unload();
}
