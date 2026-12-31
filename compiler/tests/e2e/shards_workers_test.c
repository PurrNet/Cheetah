#include "game.h"
#include "purr/shards.h"
#include "purr_test.h"

// A worker starts without the caller's thread-local world. Give it all the work.
static void worker(void *user, void (*work)(void *, uint32_t), void *context)
{
    (*(int *)user)++;
    purr_shard_use(NULL, NULL, NULL);
    work(context, 1);
    work(context, 0);
}

PURR_TEST(workers_see_the_shard_they_tick)
{
    purr_shards *shards = purr_shards_create(&(purr_shards_desc){
        .game = &purr_game_api, .tick_rate = 60, .world = {{-40, -40, 0}, {40, 40, 0}}, .split = {2, 1, 1}}, 0);
    PURR_REQUIRE(shards);
    for (int i = 1; i <= 30; i++) purr_shards_update(shards, (double)i / 60.0);
    int seen = 0;
    for (uint32_t id = 1; id <= 2; id++) {
        const purr_world *source = purr_shards_world(shards, id);
        PURR_REQUIRE(source);
        purr_world a = {0}, b = {0};
        purr_world_copy(&a, source);
        purr_world_copy(&b, source);
        int ran = 0;
        purr_world_tick_on(&a, NULL);
        purr_world_tick_on(&b, &(purr_jobs){.threads = 2, .self = &ran, .run = worker});
        PURR_CHECK(ran > 0);
        for (uint32_t i = 0; i < a.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&a.entities, i);
            if (!purr_has_Marker(&a, e) || purr_has_purr_ghost(&a, e)) continue;
            const Marker m = purr_get_Marker(&a, e);
            PURR_CHECK(m.copies == 1);
            PURR_CHECK(purr_get_Marker(&b, e).copies == m.copies);
            seen++;
        }
        PURR_CHECK(purr_world_hash(&a) == purr_world_hash(&b));
        purr_world_free(&b);
        purr_world_free(&a);
    }
    PURR_CHECK(seen == 2);
    purr_shards_destroy(shards);
}
