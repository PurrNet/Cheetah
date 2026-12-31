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
