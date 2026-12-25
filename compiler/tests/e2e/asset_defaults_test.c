#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

// A field's default that names an asset: the pack's value, given where the
// default is. The pack is loaded before a world or a local state is made, as
// the standard host loads it.

// The pack, as C (purr_add_game's --pack-c for HOST programs).
extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

#define RULES "R\xc3\xa8gles: be kind.\nLine two."

static purr_world world;
static purr_world twin;
static purr_local local;
static purr_views views;
static purr_entity one, two; // The sign spawned as it is, and the one spawned with its own text and size

static bool text_is(const purr_world *w, const purr_text t, const char *want)
{
    const purr_str s = purr_text_read(&w->heap, t);
    return (size_t)s.bytes == strlen(want) && memcmp(s.ptr, want, (size_t)s.bytes) == 0;
}

static bool local_text_is(const purr_text t, const char *want)
{
    const purr_str s = purr_text_read(&local.heap, t);
    return (size_t)s.bytes == strlen(want) && memcmp(s.ptr, want, (size_t)s.bytes) == 0;
}

static bool color_is(const purr_color c, const float r, const float g, const float b)
{
    return c.r == r && c.g == g && c.b == b && c.a == 1.0f;
}

// What the views read of this machine's fields (asset_defaults.purr's externs): each sign's since the frame
// began, and the local singleton's. A mesh is told by how many vertices it has: the quad's 4, the box's 7 and the
// badge's 6.
typedef struct {
    int32_t size, face, tile, art, badge, kept;
    purr_int2 extent;
    purr_color tint, corner, cell; // `cell` is the grid's cell as the view reads it, which `corner` defaults to
    char caption[64];
} seen_fields;

static seen_fields seen_signs[4], seen_look;
static uint32_t seen_sign_count, seen_look_count;

void SawSign(const int32_t size, const int32_t face, const int32_t tile, const int32_t art, const int32_t badge,
             const purr_color tint, const purr_int2 extent, const purr_color corner, const purr_color cell)
{
    if (seen_sign_count < 4) {
        seen_signs[seen_sign_count] = (seen_fields){.size = size, .face = face, .tile = tile, .art = art, .badge = badge,
                                                    .tint = tint, .extent = extent, .corner = corner, .cell = cell};
    }
    seen_sign_count++;
}

void SawLook(const int32_t icon, const int32_t art, const purr_color tint, const char *caption, const int32_t kept)
{
    seen_look = (seen_fields){.face = icon, .art = art, .kept = kept, .tint = tint};
    strncpy(seen_look.caption, caption, sizeof seen_look.caption - 1);
    seen_look_count++;
}

static void start(void)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world); // Place reads the board and spawns the signs
    purr_world_tick(&world); // Read runs for each
    one = PURR_ENTITY_AT(&world, arch0_Sign, 0);
    two = PURR_ENTITY_AT(&world, arch0_Sign, 1);
    purr_local_init(&local);
}

static void finish(void)
{
    purr_local_free(&local);
    purr_world_free(&world);
    purr_pack_unload();
}

static void frame(void)
{
    seen_sign_count = seen_look_count = 0;
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
}

// Text, bytes, a list and a map: copies of the pack's, in the match's own heap.
PURR_TEST(asset_defaults_are_the_matchs_own_copies)
{
    start();
    const Board *board = &world.Board;
    // A singleton's, given as the match started
    PURR_CHECK(text_is(&world, board->text, RULES));
    PURR_CHECK(purr_list_read_count(&world.heap, board->lines) == 2 && board->lineCount == 2 && board->keys == 2);
    PURR_CHECK(text_is(&world, board->firstLine, "alpha") && text_is(&world, board->noteA, "alpha"));
    // A component's, given as each entity is spawned: what the spawn leaves out
    const Sign first = purr_get_Sign(&world, one);
    const Sign second = purr_get_Sign(&world, two);
    PURR_CHECK(text_is(&world, first.text, RULES) && first.size == 300);
    PURR_CHECK(text_is(&world, second.text, "mine") && second.size == 2);
    PURR_CHECK(purr_list_read_count(&world.heap, first.bytes) == 300 && purr_list_read_count(&world.heap, second.bytes) == 300);
    PURR_CHECK(first.bytes.at != second.bytes.at); // Each its own
    int sum = 0;
    for (int i = 0; i < 300; i++) sum += (i * 7) % 256;
    PURR_CHECK(board->signs == 2 && board->sum == 2 * sum);

    // They're the world's own: it comes back from its bytes, with no pack asked
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    purr_world_pack(&world, bytes, size);
    PURR_REQUIRE(purr_world_unpack(&twin, bytes, size));
    PURR_CHECK(purr_world_hash(&twin) == purr_world_hash(&world));
    PURR_CHECK(text_is(&twin, purr_get_Sign(&twin, one).text, RULES) && text_is(&twin, twin.Board.text, RULES));
    free(bytes);
    purr_world_free(&twin);

    // ...and the same match again is the same world
    purr_world_init(&twin, 1.0f / 60.0f);
    purr_world_tick(&twin);
    purr_world_tick(&twin);
    PURR_CHECK(purr_world_hash(&twin) == purr_world_hash(&world));
    purr_world_free(&twin);
    finish();
}

// Meshes, text, bytes and a grid's size: this machine's fields have the pack's by their declarations.
PURR_TEST(asset_defaults_reach_this_machines_fields)
{
    start();
    // A local singleton's, a struct's own in it, and its text and bytes
    const Look *look = &local.Look;
    const int64_t quad = look->icon.id;
    PURR_REQUIRE(quad > 0); // An asset's, by its name
    PURR_CHECK(look->art.shape.id == quad && color_is(look->art.tint, 1.0f, 1.0f, 1.0f));
    PURR_CHECK(local_text_is(look->caption, RULES) && purr_list_read_count(&local.heap, look->kept) == 300);

    // A sign nothing was written for has no row: what's read of it is the defaults
    PURR_CHECK(!purr_has_Sign_local(&local, one) && !purr_has_Sign_local(&local, two));
    const Sign_local fresh = purr_get_Sign_local(&local, one);
    const int64_t box = fresh.tile.id, badge = fresh.badge.shape.id;
    PURR_CHECK(fresh.face.id == quad && box > 0 && box != quad);
    PURR_CHECK(fresh.art.shape.id == quad && color_is(fresh.art.tint, 1.0f, 1.0f, 1.0f));
    PURR_CHECK(badge > 0 && badge != quad && badge != box && color_is(fresh.badge.tint, 1.0f, 0.0f, 0.0f));
    PURR_CHECK(fresh.extent.x == 8 && fresh.extent.y == 6 && fresh.seen == 0);

    frame();
    frame();
    // The row a view's write made has the defaults too
    PURR_CHECK(!purr_has_Sign_local(&local, one) && purr_has_Sign_local(&local, two));
    const Sign_local kept = purr_get_Sign_local(&local, two);
    PURR_CHECK(kept.seen == 2 && kept.face.id == quad && kept.tile.id == box && kept.art.shape.id == quad);
    PURR_CHECK(kept.badge.shape.id == badge && color_is(kept.badge.tint, 1.0f, 0.0f, 0.0f));
    PURR_CHECK(kept.extent.x == 8 && kept.extent.y == 6);

    // What the views read of them: each sign's, with a row or without, then the singleton's
    PURR_REQUIRE(seen_sign_count == 2 && seen_look_count == 1);
    PURR_CHECK(seen_signs[0].size + seen_signs[1].size == 302 && seen_signs[0].size != seen_signs[1].size);
    for (int sign = 0; sign < 2; sign++) {
        const seen_fields *s = &seen_signs[sign];
        PURR_CHECK(s->face == 4 && s->tile == 7 && s->art == 4 && s->badge == 6);
        PURR_CHECK(color_is(s->tint, 1.0f, 0.0f, 0.0f) && s->extent.x == 8 && s->extent.y == 6);
        PURR_CHECK(memcmp(&s->corner, &s->cell, sizeof s->cell) == 0 && s->cell.a == 1.0f);
        PURR_CHECK(memcmp(&fresh.corner, &s->cell, sizeof s->cell) == 0 && memcmp(&kept.corner, &s->cell, sizeof s->cell) == 0);
    }
    PURR_CHECK(seen_look.face == 4 && seen_look.art == 4 && color_is(seen_look.tint, 1.0f, 1.0f, 1.0f));
    PURR_CHECK(strcmp(seen_look.caption, RULES) == 0 && seen_look.kept == 300);
    finish();
}
