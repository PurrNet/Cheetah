#include <string.h>

#include "game.h"
#include "purr_test.h"
#include "purr/embed_game.h"

extern const purr_embed_game purr_game_embed;

static purr_world p, was, q;
static purr_local local;
static purr_packet packet;

static bool up(const purr_world *w) // Whether the player has it in hand
{
    const int age = purr_get_Hero(w, w->Things.hero).age;
    return age >= 4 && age < 10;
}

static bool under_any(const purr_entity e) // In the packet
{
    const uint32_t at = purr_packet_find_entity(&packet, e);
    PURR_CHECK(at != PURR_PACKET_NONE);
    uint32_t parent = PURR_PACKET_NONE;
    if (at != PURR_PACKET_NONE) memcpy(&parent, packet.bytes + PURR_PACKET_HEADER + (size_t)at * PURR_PACKET_ENTITY + 24u, sizeof parent);
    return parent != PURR_PACKET_NONE;
}

PURR_TEST(predict_drawn_parents)
{
    static purr_views views;
    const purr_game *const g = &purr_game_api;
    const purr_player_id me = purr_player_from_index(0);
    purr_local_init(&local);
    local.Session.player = me;
    purr_world_init(&q, 1.0f / 60.0f);
    g->player_joined(&q, me);
    purr_world_tick(&q);
    const purr_entity held = q.Things.held, lying = q.Things.lying;
    int apart = 0;
    for (int tick = 0; tick < 14; tick++) {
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
        local.Seen.held = local.Seen.lying = 0.0f;
        purr_frame(&p, NULL, 1.0f, &q, NULL, 1.0f, &local, &views);
        PURR_CHECK(local.Seen.held == 500.0f);
        PURR_CHECK(local.Seen.lying == (purr_entity_alive(&q.entities, lying) ? 607.0f : 0.0f));

        packet.unheard = true;
        packet.far_world = &q;
        packet.far_alpha = 1.0f;
        purr_game_embed.view(&p, NULL, 1.0f, &local, 0, &packet);
        PURR_CHECK(under_any(held) == up(purr_has_purr_far(&p, held) ? &q : &p));
        if (purr_entity_alive(&q.entities, lying)) PURR_CHECK(under_any(lying));
        apart += up(&p) != up(&q);
    }
    PURR_CHECK(apart == 6); // Three ticks each time
    purr_local_free(&local);
    purr_world_free(&p);
    purr_world_free(&was);
    purr_world_free(&q);
}
