#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"
extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;
_Static_assert(sizeof(((Shapes *)0)->made) == 24, "a Mesh<V> is its id and two lists");
_Static_assert(sizeof(((Shapes *)0)->reference) == 8, "an Asset<Mesh<V>> is its id alone");

static purr_world world;
static purr_local local;
static purr_views views;

static void frame(void)
{
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
}

static void check_values(const Shapes *s)
{
    PURR_CHECK(s->made.id < 0 && s->same.id == s->made.id); // What's in it, the same on every machine
    PURR_CHECK(s->asset.id > 0 && s->reference.id == s->asset.id);
    PURR_CHECK(s->madeCount == 6 && s->sourceCount == 4);   // Its own copy, made before the list grew
    PURR_CHECK(s->mixedCount == 9 + 3 + 3 + 9 && s->referenceCount == 9);
    PURR_CHECK(s->equal && s->differ && !s->emptyIsDefault);
}

PURR_TEST(made_meshes_are_values_in_the_match)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, .1f);
    purr_world_tick(&world);
    check_values(&world.Shapes);

    // Snapshots, hashes and packing carry the made geometry as ordinary lists
    purr_world snapshot = {0}, restored = {0};
    purr_world_copy(&snapshot, &world);
    const uint64_t hash = purr_world_hash(&world);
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
    check_values(&world.Shapes);
    check_values(&restored.Shapes);
    PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&restored));
    purr_world_free(&snapshot);
    purr_world_free(&restored);
}

PURR_TEST(made_meshes_in_views_are_one_mesh_by_what_they_hold)
{
    purr_local_init(&local);
    const int64_t made = world.Shapes.made.id;
    frame();
    // The local copy, the match's list's, and one made in the view: one id. The map's other triangle and the box
    // are others
    PURR_CHECK(local.Seen.kept.id == made && local.Seen.again.id == made);
    PURR_CHECK(local.Seen.same && local.Seen.differ);
    PURR_CHECK(local.Seen.corners == 33 && local.Seen.second == 1.0f && local.Seen.boxFaces == 9);
    // The copy local state keeps has lists of its own, in this machine's heap
    PURR_REQUIRE(purr_list_read_count(&local.heap, local.Seen.kept.vertices) == 3);
    PURR_CHECK(purr_list_read_count(&local.heap, local.Seen.kept.indices) == 3);
    const Vertex3 *second = purr_list_read(&local.heap, local.Seen.kept.vertices, 1, sizeof(Vertex3));
    PURR_CHECK(second && second->position.x == 1.0f);

    // Kept from frame to frame, and made again: the same mesh
    frame();
    PURR_CHECK(local.Seen.frames == 2 && local.Seen.kept.id == made && local.Seen.again.id == made);
    PURR_CHECK(local.Seen.same && local.Seen.differ && local.Seen.corners == 33);
    purr_world_free(&world);
    purr_local_free(&local);
    purr_pack_unload();
}

// A made mesh's key is what its lists hold, with its top bit set: an id below zero, which no asset's is
PURR_TEST(a_key_is_of_its_lists)
{
    const Vertex3 corners[3] = {{.position = {0, 0, 0}}, {.position = {1, 0, 0}}, {.position = {0, 1, 0}}};
    const uint32_t triangle[3] = {0, 1, 2};
    const purr_list v = purr_list_from(corners, 3, sizeof corners[0]);
    const purr_list i = purr_list_from(triangle, 3, sizeof triangle[0]);
    const uint64_t key = purr_mesh_key(v, sizeof corners[0], i);
    PURR_CHECK(key >> 63 == 1);
}
