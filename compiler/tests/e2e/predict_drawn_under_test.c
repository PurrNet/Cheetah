#include <string.h>

#include "game.h"
#include "purr_test.h"
#include "purr/embed_game.h"
#include "purr/inspect.h"

extern const purr_embed_game purr_game_embed;
extern const purr_layout purr_game_layout;

static purr_world p, was, q;
static purr_local local;
static purr_packet packet;

static float place(const purr_entity e) // In the packet, by what it's under there
{
    int type = -1;
    for (uint32_t t = 0; t < purr_game_layout.type_count; t++) if (!strcmp(purr_game_layout.types[t].name, "Transform")) type = (int)t;
    uint32_t at = purr_packet_find_entity(&packet, e);
    PURR_CHECK(at != PURR_PACKET_NONE);
    float x = 0.0f;
    for (int depth = 0; at != PURR_PACKET_NONE && depth < 4; depth++) {
        uint32_t offset = 0;
        purr_packet_part part;
        while (purr_packet_next(packet.bytes, packet.size, &offset, &part)) {
            if (part.kind != PURR_PACKET_COMPONENT || (int)part.type != type) continue;
            for (uint32_t i = 0; i < part.count; i++) {
                Transform t;
                if (part.rows[i] != at) continue;
                memcpy(&t, part.values + (size_t)i * part.stride, sizeof t);
                x += t.localPosition.x;
            }
        }
        memcpy(&at, packet.bytes + PURR_PACKET_HEADER + (size_t)at * PURR_PACKET_ENTITY + 24u, sizeof at);
    }
    return x;
}

PURR_TEST(predict_drawn_under)
{
    static purr_views views;
    const purr_game *const g = &purr_game_api;
    const purr_player_id me = purr_player_from_index(0);
    purr_local_init(&local);
    local.Session.player = me;
    purr_world_init(&q, 1.0f / 60.0f);
    g->player_joined(&q, me);
    purr_world_tick(&q);
    int early = 0;
    for (int tick = 0; tick < 16; tick++) {
        purr_world_tick(&q);
        purr_world_copy(&p, &q);
        purr_player_set near = {0};
        bool tagged = false;
        for (int i = 0; i < 3; i++) {
            if (!tagged) (void)(i && g->predict_ahead ? g->predict_ahead(&p, &q, me, &near) : g->predict_far(&p, me, &near));
            purr_world_copy(&was, &p);
            purr_world_tick(&p);
            tagged = g->predict_born(&p, &was, me, &near);
        }
        // Nothing here ever moves in the world, whatever it's under
        purr_frame(&p, NULL, 1.0f, &q, NULL, 1.0f, &local, &views);
        PURR_CHECK(local.Seen.hero == 1.0f);
        PURR_CHECK(local.Seen.box == 7.0f);
        PURR_CHECK(local.Seen.lid == 7.5f);

        packet.unheard = true;
        packet.far_world = &q;
        packet.far_alpha = 1.0f;
        purr_game_embed.view(&p, NULL, 1.0f, &local, 0, &packet);
        PURR_CHECK(place(q.Things.hero) == 1.0f);
        PURR_CHECK(place(q.Things.box) == 7.0f);
        PURR_CHECK(place(q.Things.lid) == 7.5f);
        early += purr_get_Hero(&p, p.Things.hero).age >= 5 && purr_get_Hero(&q, q.Things.hero).age < 5 && local.Seen.boards == 1;
    }
    PURR_CHECK(early == 3); // The board is drawn before it's confirmed, with who's on it
    purr_local_free(&local);
    purr_world_free(&p);
    purr_world_free(&was);
    purr_world_free(&q);
}
