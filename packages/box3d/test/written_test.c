#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/pack.h"
#include "purr/resident.h"
#include "purr_test.h"
#include "written.h"

// A level whose lists are written out as numbers (written.purr): what's in the pack does as the same lists made by code
// do, a player who joins is told which they are, and code that writes to one has its own.
void b3t_forget(void);

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

// The mesh and the terrain made by code, which a joiner is sent: cooked, and the lists the match has of them
enum { MADE = 512 * 32 + 1089 * 2 + 289 * 12 + 1536 * 4 + 1089 * 4 + 1024 };

static Told_local look(purr_world *w)
{
    purr_local local = {0};
    purr_views views = {0};
    purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    const Told_local told = local.Told_local;
    purr_local_free(&local);
    return told;
}

static uint32_t lists_of_the_pack(const purr_world *w, uint32_t *all)
{
    uint32_t held = 0;
    *all = 0;
    for (uint32_t i = 1; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        purr_list_asset asset;
        if (purr_has_Box3D_MeshCollider(w, e)) {
            const Box3D_MeshCollider m = purr_get_Box3D_MeshCollider(w, e);
            held += purr_list_asset_of(m.vertices, sizeof(purr_float3), &asset) + purr_list_asset_of(m.indices, sizeof(int32_t), &asset);
            *all += 2;
        }
        if (purr_has_Box3D_HeightFieldCollider(w, e)) {
            const Box3D_HeightFieldCollider h = purr_get_Box3D_HeightFieldCollider(w, e);
            held += purr_list_asset_of(h.heights, sizeof(float), &asset) + purr_list_asset_of(h.holes, 1, &asset);
            *all += 2;
        }
    }
    return held;
}

PURR_TEST(box3d_written_lists_do_as_made_ones)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    static purr_world w, joined;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 120; i++) {
        purr_world_tick(&w);
        const Told_local told = look(&w);
        PURR_CHECK(told.balls == 45 && told.apart == 0);
    }
    uint32_t all = 0;
    PURR_CHECK(lists_of_the_pack(&w, &all) == 6 && all == 10);
    PURR_CHECK(look(&w).met == 0);

    uint32_t whole = 0, by_name = 0;
    uint8_t *bytes = purr_game_api.pack_delta(&w, NULL, NULL, 0, false, &whole);
    uint8_t *named = purr_game_api.pack_delta(&w, NULL, NULL, 0, true, &by_name);
    PURR_REQUIRE(bytes && named);
    printf("  %u bytes sent whole, and %u with what the pack has said by name (what code made is up to %d)\n", (unsigned)whole,
           (unsigned)by_name, MADE);
    PURR_CHECK(whole - by_name > 512 * 32);
    b3t_forget();
    PURR_REQUIRE(purr_game_api.unpack_delta(&joined, NULL, named, by_name));
    PURR_CHECK(purr_world_hash(&joined) == purr_world_hash(&w));

    // Broken on the way, it's refused, or another world than the hash says, or the same one whole
    for (uint32_t at = 0; at < by_name; at += 1 + by_name / 400) {
        named[at] ^= (uint8_t)(1u << (at % 8u));
        b3t_forget();
        purr_world other = {0};
        if (purr_game_api.unpack_delta(&other, NULL, named, by_name) && purr_world_hash(&other) == purr_world_hash(&w)) {
            uint32_t size = 0;
            uint8_t *same = purr_game_api.pack_delta(&other, NULL, NULL, 0, false, &size);
            PURR_CHECK(same && size == whole && memcmp(same, bytes, size) == 0);
            free(same);
        }
        purr_world_free(&other);
        named[at] ^= (uint8_t)(1u << (at % 8u));
    }
    free(bytes);
    free(named);

    for (int i = 0; i < 60; i++) {
        purr_world_tick(&w);
        purr_world_tick(&joined);
        PURR_CHECK(purr_world_hash(&joined) == purr_world_hash(&w));
    }
    // One raised a meter by code: its points are the match's, and the prefab's, of the same list, are where they were
    w.Ask.raise = joined.Ask.raise = true;
    for (int i = 0; i < 3; i++) {
        purr_world_tick(&w);
        purr_world_tick(&joined);
        PURR_CHECK(purr_world_hash(&joined) == purr_world_hash(&w));
    }
    PURR_CHECK(lists_of_the_pack(&w, &all) == 5);
    PURR_CHECK(look(&w).met == 1);
    printf("  its world's hash: %016llx\n", (unsigned long long)purr_world_hash(&w));
    PURR_CHECK(purr_world_hash(&w) == UINT64_C(0x2791a4906286a1ab)); // On a desktop and in a browser
    purr_world_free(&joined);
    purr_world_free(&w);
}
