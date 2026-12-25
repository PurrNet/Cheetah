#pragma once

// Include after the generated server game.h. One fresh wasm32 instance per
// record. The supervisor authenticates the build (including its pack) and
// the relay receipt before copying either into the instance's own memory.
#if !defined(__wasm32__) || !defined(PURR_SERVER_BUILD) || !defined(PURR_SERVER_HAS_ASSETS)
#error "consensus_replay.h needs the wasm32 server build of the simulation"
#endif

#include "purr/session.h"
#if PURR_SERVER_HAS_ASSETS
#include "purr/pack.h"
#endif
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

static struct {
    uint8_t *allocation;
    purr_consensus_record record;
    uint32_t pack_size;
} purr_replay_input;

// A zero return from any export means no result. Fill the returned
// region with the 32-byte simulation ID, 32-byte SHA-256 of the decisions,
// concatenated v3 (or protocol 4 compact, when bit 31 of players is set)
// decisions and (only for a game with assets) server pack.
#define PURR_REPLAY_COMPACT 0x80000000u

// The ticks a second the room closed, as its recording says: called before purr_replay_begin. A room is opened at any
// rate, whatever the game's own. A build without this export replays rooms of the game's rate alone.
__attribute__((export_name("purr_replay_rate")))
void purr_replay_rate(uint32_t rate)
{
    purr_replay_input.record.rate = rate;
}

__attribute__((export_name("purr_replay_begin")))
uint32_t purr_replay_begin(uint32_t ticks, uint32_t players, uint32_t seed, uint32_t capacity,
                           uint32_t decision_bytes, uint32_t pack_bytes)
{
    static bool begun;
    if (begun) return 0;
    begun = true;
    const bool compact = (players & PURR_REPLAY_COMPACT) != 0;
    players &= ~PURR_REPLAY_COMPACT;
    if (!purr_consensus_record_limit(ticks, players, decision_bytes, false, compact) || !seed || seed > INT32_MAX ||
        players > capacity || capacity > PURR_PLAYERS_MOST || capacity != purr_game_players(&purr_game_api) ||
        (pack_bytes != 0) != PURR_SERVER_HAS_ASSETS) return 0;

    // The last decision can end on any byte. Align the pack's typed entries
    // by moving the start of the input, without a second copy or wire padding.
    const uint32_t pad = pack_bytes ? (0u - decision_bytes) & 15u : 0u;
    const uint64_t size = (uint64_t)pack_bytes + decision_bytes + 64u + pad;
    if (size > SIZE_MAX) return 0;
    uint8_t *allocation = malloc((size_t)size);
    if (!allocation) return 0;
    uint8_t *bytes = allocation + pad;
    purr_replay_input.allocation = allocation;
    purr_replay_input.record = (purr_consensus_record){
        .simulation = bytes, .digest = bytes + 32, .data = bytes + 64, .size = decision_bytes, .players = players,
        .seed = seed, .ticks = ticks, .rate = purr_replay_input.record.rate, .compact = compact
    };
    purr_replay_input.pack_size = pack_bytes;
    return (uint32_t)(uintptr_t)bytes;
}

// WebAssembly stores these in little-endian order. Only the applied ticks
// have hashes, even when the sealed record continues after Match.Finish().
typedef struct purr_replay_output {
    uint32_t applied, finished;
    uint64_t hashes[];
} purr_replay_output;
_Static_assert(offsetof(purr_replay_output, hashes) == 8, "Unexpected replay output layout");

static bool purr_replay_ready(void)
{
    const purr_consensus_record *record = &purr_replay_input.record;
    if (memcmp(purr_game_simulation(&purr_game_api), record->simulation, 32)) return false;
#if PURR_SERVER_HAS_ASSETS
    return purr_assets_load(record->data + record->size, purr_replay_input.pack_size);
#else
    return true;
#endif
}

// The match's result (purr_game.match_result) of the world the record ended in: only of a game that marks one.
// 0 until purr_replay_verify has given its output, or purr_replay_next has ended on 1 or 2 (after 3 another build has the
// rest of the match). Whether the match finished is theirs to say: this is how it stood where the record ended. Players
// write text a result can hold: bound its size.
typedef struct purr_replay_result_text {
    uint32_t size;
    uint8_t json[]; // UTF-8, with no NUL after it
} purr_replay_result_text;
#ifdef PURR_REPLAY_RESULT
static purr_replay_result_text *purr_replay_kept_result;
__attribute__((export_name("purr_replay_result")))
uint32_t purr_replay_result_of_match(void) // purr_replay_result is session.h's type
{
    return (uint32_t)(uintptr_t)purr_replay_kept_result;
}
#endif

static bool purr_replay_keep_result(const void *world)
{
#ifdef PURR_REPLAY_RESULT
    const uint32_t size = purr_game_api.match_result(world, NULL, 0);
    purr_replay_result_text *kept = malloc(sizeof *kept + size);
    if (!kept) return false;
    kept->size = purr_game_api.match_result(world, kept->json, size);
    purr_replay_kept_result = kept;
#else
    (void)world;
#endif
    return true;
}

__attribute__((export_name("purr_replay_verify")))
uint32_t purr_replay_verify(void)
{
    uint8_t *allocation = purr_replay_input.allocation;
    if (!allocation) return 0;
    purr_replay_input.allocation = NULL;
    const purr_consensus_record *record = &purr_replay_input.record;
    const purr_game *game = &purr_game_api;
    const bool ready = purr_replay_ready();
    purr_replay_output *out = NULL;
    if (ready) {
        out = malloc(sizeof *out + record->ticks * sizeof *out->hashes);
        void *world = calloc(1, game->world_size);
        if (out && world && purr_consensus_verify(game, record, world, out->hashes, &out->applied)) {
            out->finished = game->ended && game->ended(world);
            const bool kept = purr_replay_keep_result(world);
            if (game->free_world) game->free_world(world);
            if (!kept) {
                free(out);
                out = NULL;
            }
        } else {
            free(out);
            out = NULL;
        }
        free(world);
    }
#if PURR_SERVER_HAS_ASSETS
    if (ready) purr_pack_unload();
#endif
    free(allocation);
    return (uint32_t)(uintptr_t)out;
}

// Optional pull path for the website's PURRREC writer. Only one endpoint is
// resident, even for a long match. The worker must copy it before the
// next call (which can grow memory). No guest strings, host calls or paths.
typedef struct purr_replay_pose_row {
    purr_entity entity;
    purr_float3 position;
    purr_quaternion rotation;
    purr_float3 scale;
    uint32_t owner, reserved;
} purr_replay_pose_row;

// Version 3: rooms of up to 64 seats (version 2 had 32, its masks 32 bits and its details and input_bytes after them).
typedef struct purr_replay_frame {
    uint64_t hash;
    uint16_t count, version;
    uint16_t details, input_bytes;
    uint64_t active, rejoined; // A bit a seat, the first lowest
    uint8_t input[64 * 256]; // Seats packed at input_bytes + 1, size first.
    purr_replay_pose_row poses[4096];
#ifdef PURR_REPLAY_GEOMETRY
    purr_replay_detail geometry[4096];
#endif
} purr_replay_frame;
_Static_assert(offsetof(purr_replay_frame, active) == 16 && offsetof(purr_replay_frame, input) == 32 &&
               offsetof(purr_replay_frame, poses) == 16416 &&
               sizeof(purr_replay_pose_row) == 64 &&
               offsetof(purr_replay_pose_row, owner) == 56, "Unexpected recording layout");

// Instead of verify, pull until 1 (complete), 2 (finished) or 3 (the room's
// players changed the game's code here: every tick before it is this build's,
// none after it). Only this terminal call permits closing the file.
// The worker discards the whole instance on every terminal or error path.
__attribute__((export_name("purr_replay_next")))
uint32_t purr_replay_next(void)
{
    static purr_consensus_playback play;
    static purr_world *world;
    static purr_replay_frame *frame;
    static void *input;
    const purr_game *game = &purr_game_api;
    const purr_consensus_record *record = &purr_replay_input.record;
    if (!play.client) {
        if (!purr_replay_input.allocation) return 0;
        purr_replay_input.allocation = NULL;
        if (record->players > 64 || game->max_input_bytes > 255 || !purr_replay_ready()) return 0;
        world = calloc(1, sizeof *world);
        frame = calloc(1, sizeof *frame);
        if (game->world_input && !(input = malloc(game->input_size))) return 0;
        if (!world || !frame || !purr_consensus_playback_open(&play, game, record, world)) return 0;
        frame->version = 3;
        frame->input_bytes = (uint16_t)game->max_input_bytes;
    }
    const int step = purr_consensus_playback_next(&play, &frame->hash);
    if (step <= 0) {
        purr_consensus_playback_close(&play);
        if (play.changed) return 3u;
        return step < 0 || !purr_replay_keep_result(world) ? 0u : play.finished ? 2u : 1u;
    }
    frame->active = play.active;
    frame->rejoined = play.rejoined;
    if (input) {
        const uint32_t stride = frame->input_bytes + 1u;
        memset(frame->input, 0, record->players * stride);
        for (uint32_t p = 0; p < record->players; ++p) if (play.active & (UINT64_C(1) << p)) {
            game->world_input(world, p, input);
            uint8_t *row = frame->input + p * stride;
            const uint32_t n = game->write_input(input, row + 1, frame->input_bytes);
            if (!n || n > frame->input_bytes) return 0;
            row[0] = (uint8_t)n;
        }
    }
    frame->count = 0;
    frame->details = 0;
#ifdef PURR_REPLAY_POSES
    uint32_t count;
    const purr_entity *entities = purr_entities_ordered(&world->entities, &count);
    for (uint32_t i = 0; i < count; ++i) {
        purr_replay_pose_row row = {.entity = entities[i]};
        const bool posed = purr_replay_pose(world, entities[i], &row.position, &row.rotation, &row.scale, &row.owner);
#ifdef PURR_REPLAY_GEOMETRY
        const int n = purr_replay_geometry(world, entities[i], posed, frame->geometry + frame->details, 4096 - frame->details);
        if (n < 0) return 0;
        frame->details += (uint16_t)n;
#endif
        if (!posed) continue;
        if (frame->count == sizeof frame->poses / sizeof frame->poses[0]) return 0;
        frame->poses[frame->count++] = row;
    }
#endif
    return (uint32_t)(uintptr_t)frame;
}
