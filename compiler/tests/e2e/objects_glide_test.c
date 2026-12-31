#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"

static purr_world was, now;
static purr_local local;
static purr_views views;

// A pool that's one thread saying it has two: the second, which has been handed nothing, takes every task there is
static uint32_t shared;
static void second_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    shared++;
    purr_store *const stores = purr_active_stores;
    const purr_store *const confirmed = purr_confirmed_stores, *const gliding[2] = {purr_gliding_stores[0], purr_gliding_stores[1]};
    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH], *const mine = purr_world_heaps[PURR_IN_LOCAL];
    purr_stores_use(NULL);
    purr_stores_use_confirmed(NULL);
    purr_stores_use_gliding(NULL, NULL);
    purr_text_use(NULL, NULL);
    const purr_jobs *const were = purr_loops_enter(NULL);
    work(context, 1);
    purr_loops_leave(were);
    purr_stores_use(stores);
    purr_stores_use_confirmed(confirmed);
    purr_stores_use_gliding(gliding[0], gliding[1]);
    purr_text_use(match, mine);
    work(context, 0);
}

static const purr_jobs pool = {.threads = 2, .run = second_first};

// A tick, and a frame a quarter of the way to it
static const Seen *next(void)
{
    purr_world_copy(&was, &now);
    purr_world_tick(&now);
    const uint64_t hash = purr_world_hash(&now);
    const purr_jobs *const were = purr_loops_enter(&pool);
    purr_frame(&now, &was, 0.25f, &now, &was, 0.5f, &local, &views);
    purr_loops_leave(were);
    PURR_CHECK(purr_world_hash(&now) == hash);
    return &local.Seen;
}

PURR_TEST(objects_glide_where_a_field_holds_them)
{
    purr_world_init(&now, 1.0f / 30.0f);
    purr_local_init(&local);
    purr_world_tick(&now);

    const Seen *seen = next(); // Tick 2: the first one goes from 4 to 8, and what its core has from 8 to 16
    PURR_CHECK(seen->field == 5.0f && seen->whole == 5.0f && seen->mount == 5.0f && seen->angle == 5.0f && seen->row == 5.0f);
    PURR_CHECK(seen->lead == 5.0f && seen->sure == 6.0f);                         // A singleton's field, and the confirmed world's
    PURR_CHECK(seen->heat == 10.0f && seen->heart == 10.0f && seen->sureHeat == 12.0f);
    PURR_CHECK(seen->fixed == 8.0f && seen->flash == 8.0f && seen->charge == 16.0f && seen->still == 16.0f); // [Snap]
    PURR_CHECK(seen->maybe == 8.0f && seen->steps == 2);                         // A T? and a whole number, as anywhere
    PURR_CHECK(seen->list == 8.0f && seen->pair == 8.0f && seen->map == 8.0f && seen->set == 8.0f && seen->key == 8.0f);
    PURR_CHECK(seen->coreList == 16.0f && seen->partList == 16.0f && seen->spare == 16.0f && seen->sureList == 8.0f);
    PURR_CHECK(seen->got == 8.0f && seen->gotAngle == 8.0f);                      // World.Get gives what the match has
    PURR_CHECK(seen->alike == 11111);
    PURR_CHECK(seen->keptAt == 5.0f);                                             // As the field it was kept from

    PURR_CHECK(shared == 1u && seen->least == 50608.0f && seen->most == 50608.0f); // Every step: 5, the confirmed 6, and 8 in a list

    seen = next(); // Tick 3: the field gets another one, which is on its own way
    PURR_CHECK(seen->field == 1009.0f && seen->heat == 118.0f && seen->mount == 9.0f && seen->list == 12.0f);
    PURR_CHECK(seen->keptAt == 9.0f && seen->alike == 11111);

    seen = next(); // Tick 4: ...and a new one, which is where it is
    PURR_CHECK(seen->field == 5000.0f && seen->whole == 5000.0f && seen->heat == 5.0f && seen->mount == 13.0f);
    seen = next();
    PURR_CHECK(seen->field == 5001.0f && seen->heat == 7.0f && seen->charge == 8.0f && seen->flash == 4.0f);

    seen = next(); // Tick 6: the entity jumps, and what its fields hold with it: nowhere else
    PURR_CHECK(seen->field == 5008.0f && seen->heat == 21.0f && seen->mount == 24.0f && seen->row == 24.0f && seen->sure == 24.0f);
    PURR_CHECK(seen->lead == 21.0f && seen->keptAt == 21.0f);
    seen = next(); // Tick 7: the field alone
    PURR_CHECK(seen->field == 5012.0f && seen->whole == 5012.0f && seen->mount == 25.0f && seen->row == 25.0f && seen->lead == 25.0f);
    seen = next(); // Tick 8: the singleton's
    PURR_CHECK(seen->field == 5013.0f && seen->lead == 32.0f && seen->row == 29.0f);
    seen = next(); // Tick 9: all of the singleton
    PURR_CHECK(seen->lead == 36.0f && seen->row == 33.0f);

    seen = next(); // Tick 10: another one where the last one was in the store
    PURR_CHECK(now.purr_stores[0].count == was.purr_stores[0].count && now.purr_stores[1].count == was.purr_stores[1].count);
    PURR_CHECK(seen->field == 7000.0f && seen->heat == 70.0f && seen->row == 37.0f);

    purr_frame(&now, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views); // Nothing to come from
    PURR_CHECK(seen->field == 7000.0f && seen->row == 40.0f && seen->lead == 40.0f && seen->keptAt == 40.0f && seen->alike == 11111);
    PURR_CHECK(!purr_gliding_stores[0] && !purr_gliding_stores[1]);
    purr_local_free(&local);
    purr_world_free(&was);
    purr_world_free(&now);
}
