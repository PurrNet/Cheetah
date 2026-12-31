#include "game.h"
#include "purr/embed_game.h"
#include "purr/inspect.h"
#include "purr/layout.h"
#include "purr_test.h"

extern const purr_embed_game purr_game_embed;
extern const purr_layout purr_game_layout;
static purr_world p, q, prev;
static purr_local local;
static purr_views views;
static purr_packet packet;

static void start(void)
{
    purr_local_init(&local);
    purr_world_init(&q, 1.0f / 60.0f);
    purr_world_copy(&p, &q);
    purr_game_api.predict_far(&p, purr_player_from_index(0), NULL);
    p.inputs[0].step = 3;
    p.inputs[1].step = 4;
    purr_world_tick(&p);
    q.inputs[0].step = 8;
    q.inputs[1].step = 9;
    q.inputs[1].purrCamera.lens.fieldOfView = 6500;
    purr_world_tick(&q);
    purr_world_copy(&prev, &q);
    q.Score.level = 21;
    q.Score.ticks = 17;
    p.Active.level = 10;
    packet.far_world = &q;
    packet.far_previous = &prev;
    packet.far_alpha = 0.25f;
}

static void finish(void)
{
    purr_packet_free(&packet);
    purr_local_free(&local);
    purr_world_free(&prev);
    purr_world_free(&p);
    purr_world_free(&q);
}

PURR_TEST(draw_reads)
{
    start();
    purr_frame(&p, NULL, 1, &q, &prev, 0.25f, &local, &views);
    PURR_CHECK(local.Drawn.mine == 3);
    PURR_CHECK(local.Drawn.other == 9);
    PURR_CHECK(local.Drawn.asked == 9);
    PURR_CHECK(local.Drawn.linked == 9);
    PURR_CHECK(local.Drawn.lens == 65);
    PURR_CHECK(local.Drawn.active == 10);
#ifdef DRAW_owned
    PURR_CHECK(local.Drawn.level == 6 && local.Drawn.ticks == 17);
#endif
    finish();
}

PURR_TEST(draw_packet)
{
    start();
    purr_game_embed.view(&p, NULL, 1, &local, 0, &packet);
    uint32_t at = 0;
    purr_packet_part part;
    Score score = {0};
    while (purr_packet_next(packet.bytes, packet.size, &at, &part)) {
        if (part.kind == PURR_PACKET_SINGLETON && !strcmp(purr_game_layout.types[part.type].name, "Score"))
            memcpy(&score, part.values, sizeof score);
    }
#ifdef DRAW_owned
    PURR_CHECK(score.level == 6 && score.ticks == 17);
#else
    PURR_CHECK(score.level == 1 && score.ticks == 1);
#endif
    finish();
}

// Only the tag changed in the two predictions. The confirmed picture is
// a quarter of the way from 100 to 140, ten units from the predicted one.
PURR_TEST(draw_crossing)
{
    start();
    purr_world near = {0};
    purr_world_copy(&near, &p);
    purr_game_api.predict_far(&near, purr_player_from_index(1), NULL);
    const purr_entity e = purr_entity_in_slot(&q.entities, 1);
    Body body = purr_get_Body(&q, e);
    PURR_REQUIRE(body.position.x == 100);
    body.position.x = 140;
    purr_set_Body(&q, e, body);
    for (int leaves = 0; leaves < 2; leaves++) {
        purr_local_correct(&local, NULL);
        const purr_view_correction c = {.before = leaves ? &near : &p, .after = leaves ? &p : &near, .alpha = 1,
            .verified = &q, .verified_previous = &prev, .verified_alpha = 0.25f};
        purr_local_correct(&local, &c);
        purr_frame(c.after, NULL, 1, &q, &prev, 0.25f, &local, &views);
        PURR_CHECK(local.Drawn.x == (leaves ? 100 : 110));
        purr_local_age_views(&local, 0.075f, 0.075f);
        purr_frame(c.after, NULL, 1, &q, &prev, 0.25f, &local, &views);
        PURR_CHECK(local.Drawn.x == 105);
        purr_game_embed.view(c.after, NULL, 1, &local, 0, &packet);
        uint32_t at = 0;
        purr_packet_part part;
        float x = 0;
        while (purr_packet_next(packet.bytes, packet.size, &at, &part)) {
            if (part.kind != PURR_PACKET_COMPONENT || strcmp(purr_game_layout.types[part.type].name, "Body")) continue;
            for (uint32_t i = 0; i < part.count; i++) {
                if (!purr_entity_equal(e, purr_packet_entity(packet.bytes, packet.size, part.rows[i], NULL))) continue;
                memcpy(&body, part.values + (size_t)i * part.stride, sizeof body);
                x = body.position.x;
            }
        }
        PURR_CHECK(x == 105);
    }
    purr_world_free(&near);
    finish();
}
