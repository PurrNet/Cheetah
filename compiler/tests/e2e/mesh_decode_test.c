#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"
extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static purr_world world;
static purr_local local;
static purr_views views;

static void check_values(const Decoded *d)
{
    PURR_CHECK(d->quadSame && d->stripSame && d->boxSame && d->legsSame);
    PURR_CHECK(d->extraKept && d->aliasSame && d->sameKey);
    PURR_CHECK(d->refused && d->emptyRefused && d->unwrapped);
    PURR_CHECK(d->quad.id < 0 && d->box.id < 0 && d->legs.id < 0); // Made by the game: what's in it
    PURR_CHECK(d->listCorners > 0);
}

PURR_TEST(decoded_meshes_are_their_assets_vertices_in_the_match)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, .1f);
    purr_world_tick(&world);
    check_values(&world.Decoded);

    purr_world snapshot = {0}, restored = {0};
    purr_world_copy(&snapshot, &world);
    const uint64_t hash = purr_world_hash(&world);
    // The decoded vertices are match state: the same bits natively and on the web
    if (hash != UINT64_C(0x0778e9f6d97a8d9f)) printf("mesh_decode world hash %016llx\n", (unsigned long long)hash);
    PURR_CHECK(hash == UINT64_C(0x0778e9f6d97a8d9f));
    PURR_CHECK(purr_world_hash(&snapshot) == hash);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    PURR_REQUIRE(purr_world_pack(&world, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&restored, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&restored) == hash);
    purr_world_tick(&world);
    purr_world_tick(&restored);
    check_values(&world.Decoded);
    check_values(&restored.Decoded);
    PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&restored));
    purr_world_free(&snapshot);
    purr_world_free(&restored);
}

PURR_TEST(decoded_meshes_in_views_are_one_mesh_by_what_they_hold)
{
    purr_local_init(&local);
    for (int frame = 1; frame <= 2; frame++) {
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        // The local decode and the match's are one mesh, with the vertices the file's asset has
        PURR_CHECK(local.Seen.frames == frame && local.Seen.kept.id == world.Decoded.quad.id && local.Seen.kept.id < 0);
        PURR_CHECK(local.Seen.same && local.Seen.corners == 46);
    }
    purr_world_free(&world);
    purr_local_free(&local);
    purr_pack_unload();
}
