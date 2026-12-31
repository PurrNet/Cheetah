#include <string.h>

#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"
#include "shown_test.h"

// The pack, as C (purr_add_game's --pack-c for HOST programs).
extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static purr_world world;

static bool color_is(const purr_color c, const float r, const float g, const float b, const float a)
{
    return c.r == r && c.g == g && c.b == b && c.a == a;
}

static bool text_is(const purr_world *w, const purr_text t, const char *want)
{
    const purr_str s = purr_text_read(&w->heap, t);
    return (size_t)s.bytes == strlen(want) && memcmp(s.ptr, want, (size_t)s.bytes) == 0;
}

// What build code made, as match code reads it: each kind of asset and constant
PURR_TEST(build_code_values_read_as_the_code_left_them)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    const Probe *p = &world.Probe;
    // hero.png's first column, outlined red; the rest as the file is (assets_test.c: (30, 80, 100) at (1, 2))
    PURR_CHECK(color_is(p->heroCorner, 1, 0, 0, 1));
    PURR_CHECK(color_is(p->heroNext, 30.0f / 255.0f, 80.0f / 255.0f, 100.0f / 255.0f, 1));
    PURR_CHECK(p->madeSize.x == 4 && p->madeSize.y == 2);
    PURR_CHECK(color_is(p->madeCell, 0, 1, 0, 1));
    PURR_CHECK(color_is(p->fromMadeCell, 0, 1, 0, 1)); // Code that read what other code made
    PURR_CHECK(p->rulesLength == 27); // The file's 26 characters and a '!'
    PURR_CHECK(text_is(&world, p->greeting, "hello purr"));
    PURR_CHECK(p->tableCount == 5 && p->tableLast == 12);
    PURR_CHECK(p->quadCount == 4);
    PURR_CHECK(p->quadShade == 0.5f);
    PURR_CHECK(p->quadFirst.x == -20.0f && p->quadFirst.y == 40.0f && p->quadFirst.z == 60.0f); // quad.glb's first corner, doubled
    PURR_CHECK(p->curveTwo == 4.0f && p->curveCount == 8);
    PURR_CHECK(p->half == 0.5f);
    PURR_CHECK(p->pair.count == 3 && p->pair.scale == 1.5f);
    PURR_CHECK(p->rulesLengthConstant == 27);
    PURR_CHECK(text_is(&world, p->name, "purr"));
    PURR_CHECK(p->noise == 6.0f); // The game's C, which its build code's program was built without
    PURR_CHECK(p->squares == 5 + 40 + 18000); // SQUARES[2], its count, and 1 + 2 + 5 + 10 for each
    purr_world_free(&world);
}

// The texts in a struct build code made, read one at a time, kept whole, and as what a field starts with
PURR_TEST(build_code_structs_keep_their_texts)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 1.0f / 60.0f);
    const Probe *p = &world.Probe;
    PURR_CHECK(text_is(&world, p->first.name, "north sign!"));
    PURR_CHECK(text_is(&world, p->first.lines.at[0], "to the") && text_is(&world, p->first.lines.at[1], "north"));
    purr_world_tick(&world);
    PURR_CHECK(text_is(&world, p->sign.name, "north sign"));
    PURR_CHECK(p->sign.size == 3 && p->sign.pair.count == 3 && p->sign.pair.scale == 1.5f);
    PURR_CHECK(text_is(&world, p->signs, "to the north, nothing, north sign! \xc3\xa4r \xc3\xb6ppen"));
    PURR_CHECK(p->signNumbers == 3 + 30 + 500);
    PURR_CHECK(text_is(&world, p->signPrices, "gold, silver, tin, half a gold"));
    PURR_CHECK(p->signAmounts == 3 + 20 + 400 + 500);
    purr_world_free(&world);
}

// A file's bytes, a source asset match code reads too, and what build code made of them
PURR_TEST(build_code_bytes_are_the_files_and_the_codes)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    const Probe *p = &world.Probe;
    PURR_CHECK(p->beepBytes == 124 && p->beepLoud > 0); // beep.wav: its header's 44 bytes, then its samples
    // Its code silenced the samples; how many bytes, and its header, are the file's
    PURR_CHECK(p->quietBytes == 124 && p->quietSame == 44 && p->quietLoud == 0);
    purr_world_free(&world);
}

// A view reads a constant build code made, and hands the host its text
PURR_TEST(build_code_constants_read_in_a_view)
{
    static purr_local local;
    static purr_views views;
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    shown_reset();
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_REQUIRE(shown_of(SHOWN_TEXT) == 1 && shown_at(SHOWN_TEXT, 20.0f));
    PURR_CHECK(strcmp(shown_at(SHOWN_TEXT, 20.0f)->text, "6") == 0); // CURVE[3]: Twice(3)
    purr_local_free(&local);
    purr_world_free(&world);
}

// A mesh's own levels of detail, as its code made them
PURR_TEST(build_code_mesh_levels_are_the_codes)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    const purr_pack_entry *e = purr_pack_find("leveled", PURR_PACK_MESH);
    PURR_REQUIRE(e);
    const purr_mesh_lists lists = purr_pack_mesh_of(e, (uint32_t)sizeof(Corner));
    PURR_CHECK(purr_list_count(lists.vertices) == 4);
    purr_mesh_levels levels;
    PURR_REQUIRE(purr_pack_list_levels(lists.indices, &levels));
    PURR_CHECK(levels.count == 2);
    PURR_CHECK(levels.error[0] == 0.5f && levels.error[1] == 2.0f);
    PURR_CHECK(levels.indices[0] == 3 && levels.indices[1] == 3);
    PURR_CHECK(levels.index[levels.first[1]] == 0 && levels.index[levels.first[1] + 1] == 2 && levels.index[levels.first[1] + 2] == 3);
    PURR_CHECK(levels.radius > 0.0f);
}
