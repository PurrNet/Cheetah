#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

// The pack, as C (purr_add_game's --pack-c for HOST programs).
extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

PURR_TEST(objects_assets)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    const Saw *const s = &world.Saw;
    PURR_CHECK(s->size > 0 && s->sum > 0 && s->all > 0);
    PURR_CHECK(s->first == s->size + 1 && s->alias == 5); // Two names of the component's list
    PURR_CHECK(s->second == s->size && s->here == s->sum);
    PURR_CHECK(s->local == s->size + 2 && s->given == s->size + 1);
    PURR_CHECK(s->notes == s->all + 1);
    purr_world_free(&world);
}
