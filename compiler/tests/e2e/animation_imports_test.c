#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/pack.h"
#include "purr/skinned_data.h"
#include "purr_test.h"

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

PURR_TEST(animation_imports_select_clean_names_and_own_combined_catalogs)
{
    purr_world world = {0}, copy = {0};
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 0.25f);
    purr_world_tick(&world);
    PURR_CHECK(world.Probe.checks == 21 && world.Probe.passed == world.Probe.checks);
    purr_world_copy(&copy, &world);
    const uint64_t before = purr_world_hash(&copy);
    purr_pack_unload();
    for (int i = 0; i < 8; i++) purr_world_tick(&world);
    PURR_CHECK(world.Probe.checks == world.Probe.passed && purr_world_hash(&copy) == before);
    for (int i = 0; i < 8; i++) purr_world_tick(&copy);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    purr_world_pack(&world, bytes, size);
    PURR_REQUIRE(purr_world_unpack(&copy, bytes, size));
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
    free(bytes);
    purr_world_free(&copy);
    purr_world_free(&world);
}

PURR_TEST(animation_imports_authenticate_every_source_and_keep_the_old_pack)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    const purr_pack_entry *entry = purr_pack_find("movement", PURR_PACK_LIST);
    PURR_REQUIRE(entry != NULL);
    const purr_list *sources = purr_list_at((purr_list){purr_pack_handle(entry)}, 1, sizeof(purr_list));
    PURR_REQUIRE(sources != NULL);
    const uint8_t *source = purr_list_at(*sources, 0, 1u);
    PURR_REQUIRE(source != NULL);
    purr_skinned_data_view view;
    PURR_REQUIRE(purr_skinned_data_open(source, (size_t)purr_list_count(*sources), &view));
    const purr_pack_header *header = (const purr_pack_header *)(const void *)purr_game_pack;
    const size_t at = header->region_at + purr_handle_offset(sources->at) - PURR_PACK_BASE + sizeof(purr_block);
    uint8_t *changed = malloc(purr_game_pack_size);
    PURR_REQUIRE(changed != NULL);
    memcpy(changed, purr_game_pack, purr_game_pack_size);
    const float duration = 2;
    memcpy(changed + at + view.clip_at + 16u, &duration, sizeof duration);
    PURR_CHECK(!purr_assets_load(changed, purr_game_pack_size));
    PURR_CHECK(purr_pack_find("movement", PURR_PACK_LIST) == entry);
    free(changed);
    purr_pack_unload();
}
