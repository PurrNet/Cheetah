#include "game.h"
#include "purr_test.h"

static purr_world p, q;
static purr_entity mine, other;

static void start(void)
{
    purr_world_init(&q, 1.0f / 60.0f);
    mine = purr_entity_in_slot(&q.entities, 1);
    other = purr_entity_in_slot(&q.entities, 2);
    purr_world_copy(&p, &q);
}

static bool same(void)
{
    const purr_player_id me = purr_player_from_index(0);
    purr_player_set near = {0};
    purr_game_api.predict_far(&p, me, &near);
    return purr_game_api.near_same(&p, &q, &near, me);
}

static void finish(void)
{
    purr_world_free(&p);
    purr_world_free(&q);
}

static void replace(purr_entity e)
{
    purr_text_use(&q.heap, NULL);
    const Bag bag = purr_get_Bag(&q, e);
    int32_t *value = purr_list_at_mut(bag.values, 0, sizeof *value);
    PURR_REQUIRE(value);
    *value += 1;
    purr_text_use(NULL, NULL);
}

PURR_TEST(predict_lists)
{
    start();
    replace(other);
    PURR_CHECK(same());
    replace(mine); // The handle and the component page are still shared.
    PURR_CHECK(!same());
    finish();
}

PURR_TEST(predict_tasks)
{
    for (int i = 0; i < 2; i++) {
        start();
        const purr_entity e = i ? mine : other;
        Body body = purr_get_Body(&q, e);
        body.delay++;
        purr_set_Body(&q, e, body);
        purr_world_tick(&p);
        purr_world_tick(&q);
        PURR_CHECK(purr_get_Body(&q, e).delay == 0 && purr_get_Body(&p, e).delay == 0);
        PURR_CHECK(same() == !i);
        finish();
    }
}

PURR_TEST(predict_native)
{
    start();
    Body body = purr_get_Body(&q, mine);
    body.handle = 42;
    purr_set_Body(&q, mine, body);
    purr_entity_snap(&q.entities, other); // Compare live rows by key.
    PURR_CHECK(same());
    body.delay++;
    purr_set_Body(&q, mine, body);
    PURR_CHECK(!same());
    finish();
}

PURR_TEST(predict_visibility)
{
    start();
    purr_set_Visibility(&q, other, (Visibility){.group = {.id = -1}});
    PURR_CHECK(same());
    purr_set_Visibility(&q, mine, (Visibility){.group = {.id = -1}});
    PURR_CHECK(!same());
    finish();
}
