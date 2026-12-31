#pragma once

// A private copy of the session is the only one that accepts local hash
// reports. The hostless input policy is confined to these test clients.
#define PURR_TEST_CONSENSUS 1
#include "../../../engine/src/session.c"
#include "neutral.h"

// Keep the neutral slot out of the generated guesses, including the
// timeout path. The game looks only at the set's active words. Copy the
// words this game needs, never a set sized for every possible player.
static inline void cr_keep_neutral(purr_player_set *out, const purr_player_set *keep)
{
    const uint32_t words = (PURR_SERVER_INPUT >> 6) + 1u;
    for (uint32_t i = 0; i < words; i++) out->bits[i] = i < keep->words ? keep->bits[i] : 0;
    out->words = words;
    purr_players_add(out, PURR_SERVER_INPUT);
}

static bool cr_guess_players(void *world, const purr_player_set *keep)
{
    purr_player_set kept;
    cr_keep_neutral(&kept, keep);
    return purr_game_api.predict_inputs(world, &kept);
}

static bool cr_release_players(void *world, const purr_player_set *keep)
{
    purr_player_set kept;
    cr_keep_neutral(&kept, keep);
    return purr_game_api.let_go_inputs(world, &kept);
}

static void cr_session_game(purr_game *game)
{
    *game = purr_game_api;
    if (game->predict_inputs) game->predict_inputs = cr_guess_players;
    if (game->let_go_inputs) game->let_go_inputs = cr_release_players;
    // The relay supplies full samples. It has no world for delta encoding.
    game->read_input_delta = NULL;
    game->write_input_delta = NULL;
    game->read_input_delta_bits = NULL;
    game->write_input_delta_bits = NULL;
    // What each player sends is written before the match, late or not. A press made again would be in no other copy of it
    // (test_session_consensus.c plays those)
    game->presses = 0;
}

static bool cr_queue_pending(purr_client *c, uint32_t tick, const purr_writer *w, uint64_t *report)
{
    pending_frame *pending = &c->frames[tick % c->w.history];
    if (pending->data || w->overflow) return false;
    uint8_t *copy = malloc(w->size + 1u);
    if (!copy) return false;
    memcpy(copy, w->data, w->size);
    copy[w->size] = 1;
    *pending = (pending_frame){.tick = tick, .data = copy, .size = w->size, .pieces = 1, .had = 1, .report = report};
    c->heard_tick = tick + 1u;
    return true;
}

// Use the session's window allocation and clock setup for both the seed and a
// locally rebuilt prefix. Neither this control message nor the snapshot goes on the wire.
static bool cr_begin_play(purr_client *c, uint32_t slot, const purr_world *world)
{
    const uint32_t start = (uint32_t)world->Time.tick;
    uint32_t size;
    uint8_t *bytes = c->game->pack_delta(world, NULL, NULL, 0, false, &size);
    if (!bytes) return false;
    uint8_t data[64];
    purr_writer w = {data, sizeof data, 0, false, false};
    purr_write_u32(&w, c->nonce);
    purr_write_varint(&w, slot);
    purr_write_u8(&w, 0);
    purr_write_u32(&w, c->game->tick_rate);
    purr_write_u32(&w, start);
    purr_write_u32(&w, start);
    purr_write_u32(&w, 1);
    purr_write_u8(&w, SEND_WORLD);
    purr_write_u32(&w, size);
    purr_write_u32(&w, chunks_of(size, c->part));
    for (unsigned i = 0; i < 3; i++) purr_write_u16(&w, 0);
    purr_write_u64(&w, 1);
    purr_write_u16(&w, c->limit);
    purr_reader r = {data, w.size, 0, false};
    const bool ready = !w.overflow && on_welcome(c, &r) && c->receiving && c->snapshot_size == size;
    if (ready) memcpy(c->snapshot, bytes, size);
    free(bytes);
    if (!ready) return false;
    load_snapshot(c);
    if (!c->loaded || c->state != PURR_SESSION_CONNECTED || !c->predicts || c->server_input_mine) return false;
    if (purr_world_hash(purr_client_verified_world(c)) != purr_world_hash(world)) return false;
    play(c);
    return c->ahead == start + c->desc.lead && c->verified == start;
}
