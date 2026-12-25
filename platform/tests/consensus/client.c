#include "client.h"

#include <string.h>

bool cr_start(purr_world *world, uint32_t seed)
{
    const purr_game *g = &purr_game_api;
    if (!g->pure_start || g->client_state || g->stored || g->shards || g->view_time ||
        g->max_players != CR_PLAYERS || g->tick_rate != CR_RATE || g->max_input_bytes > CR_BYTES ||
        purr_game_command_channels(g) != 1 || seed > INT32_MAX) return false;
    g->start(world, 1.0f / CR_RATE, NULL, seed);
    return true;
}

bool cr_input(const cr_payload *value, purr_input *input)
{
    uint8_t bytes[CR_BYTES];
    return value->size && value->size <= CR_BYTES &&
           purr_game_api.read_input(value->data, value->size, input) &&
           purr_game_api.write_input(input, bytes, sizeof bytes) == value->size &&
           !memcmp(bytes, value->data, value->size);
}

bool cr_command_valid(const cr_command *cmd)
{
    uint32_t channel;
    return purr_game_api.check_command(cr_data(cmd), cr_size(cmd), &channel) && channel == 0;
}

// Settled ticks only. No server world, hash, projected events or predicted state enter this path.
// The relay controls the envelope. Players supply opaque payloads which can still be malformed.
bool cr_apply_events(purr_world *world, const cr_frame *frame, const purr_jobs *jobs, uint64_t *hash,
                     purr_event_log *events)
{
    const purr_game *g = &purr_game_api;
    if ((uint32_t)g->world_tick(world) != frame->tick || frame->event_count > 2 * CR_PLAYERS ||
        frame->command_count > CR_COMMANDS || frame->active >> CR_PLAYERS || (frame->late & ~frame->active))
        return false;
    for (uint32_t i = 0; i < frame->event_count; i++) {
        const cr_event e = frame->events[i];
        if (e.player >= CR_PLAYERS) return false;
        const purr_player_id id = purr_player_from_index((int32_t)e.player);
        if (e.kind == CR_JOIN) g->player_joined(world, id);
        else if (e.kind == CR_LEAVE) g->player_left(world, id);
        else return false;
    }
    for (uint32_t p = 0; p < CR_PLAYERS; p++) {
        const cr_payload *value = &frame->inputs[p];
        const bool present = ((frame->active & ~frame->late) & (1u << p)) != 0;
        if (value->size > CR_BYTES || present != (value->size != 0)) return false;
        if (!present) continue;
        // Hold the last input on malformed data. Require the exact full encoding, including padding.
        purr_input input;
        if (cr_input(value, &input)) {
            g->set_input(world, purr_player_from_index((int32_t)p), &input);
        }
    }
    for (uint32_t i = 0; i < frame->command_count; i++) {
        const cr_command *cmd = &frame->commands[i];
        if (cmd->player >= CR_PLAYERS || !(frame->active & (1u << cmd->player)) ||
            !cmd->sequence || !cr_size(cmd) || cmd->payload.size > CR_BYTES) return false;
        if (cmd->attachment.size && (cmd->payload.size || !cmd->attachment.data ||
            cmd->attachment.size <= CR_INLINE_LIMIT || cmd->attachment.size > CR_LARGE_BYTES)) return false;
        const purr_player_id id = purr_player_from_index((int32_t)cmd->player);
        // A bad payload consumes its transport sequence. Only valid commands advance the game's
        // sequence, so a rejected command cannot block all subsequent commands from this player.
        if (!cr_command_valid(cmd)) continue;
        uint32_t seq = g->command_sequence(world, id, 0);
        if (seq >= cmd->sequence || !g->command(world, id, 0, seq + 1u, cr_data(cmd), cr_size(cmd)))
            return false;
    }
    if (events) g->tick_events(world, jobs, events);
    else g->tick(world, jobs);
    *hash = jobs && g->hash_world_on ? g->hash_world_on(world, jobs) : g->hash_world(world);
    return true;
}

bool cr_apply(purr_world *world, const cr_frame *frame, const purr_jobs *jobs, uint64_t *hash)
{
    return cr_apply_events(world, frame, jobs, hash, NULL);
}
