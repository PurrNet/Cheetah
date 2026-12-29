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
#include <stdio.h>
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

static uint32_t purr_replay_give(uint32_t ticks, uint32_t players, uint32_t seed, uint32_t capacity,
                                 uint32_t decision_bytes, uint32_t pack_bytes, bool compact)
{
    static bool begun;
    if (begun) return 0;
    begun = true;
    if (!seed || seed > INT32_MAX ||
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

__attribute__((export_name("purr_replay_begin")))
uint32_t purr_replay_begin(uint32_t ticks, uint32_t players, uint32_t seed, uint32_t capacity,
                           uint32_t decision_bytes, uint32_t pack_bytes)
{
    const bool compact = (players & PURR_REPLAY_COMPACT) != 0;
    players &= ~PURR_REPLAY_COMPACT;
    if (!purr_consensus_record_limit(ticks, players, decision_bytes, false, compact)) return 0;
    return purr_replay_give(ticks, players, seed, capacity, decision_bytes, pack_bytes, compact);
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
    free(purr_replay_kept_result);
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
// next call (which can grow memory). No host calls or paths, and the game's
// own names and text only in the schema and the state (below). Poses, shapes and
// cameras are in a recording's world, whatever the game's own is (purr/replay_world.h).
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

// What purr_replay_next plays, for the exports beside it
static struct {
    purr_world *world;
    purr_replay_frame *made;
    purr_replay_frame *frame; // `made`, or NULL: no tick to say the state of
    void *input;
} purr_replay_now;

#ifdef PURR_REPLAY_POSES
static void purr_replay_pose_shown(purr_replay_pose_row *row)
{
    row->position = purr_replay_place(PURR_REPLAY_WORLD, row->position);
    row->rotation = purr_replay_turn(PURR_REPLAY_WORLD, row->rotation);
    row->scale = purr_replay_axes(PURR_REPLAY_WORLD, row->scale);
}
#ifdef PURR_REPLAY_GEOMETRY
// A box's size and a bone's scale are along its own axes. A ball has its radius for one, and a capsule its radius and its
// height, along its own y
static void purr_replay_detail_shown(purr_replay_detail *d)
{
    enum { BOX = 1, BALL, CAPSULE, BONE };
    const purr_replay_world world = PURR_REPLAY_WORLD;
    d->position = purr_replay_place(world, d->position);
    d->rotation = d->kind == CAPSULE ? purr_replay_upright(world, d->rotation) : purr_replay_turn(world, d->rotation);
    if (d->kind == BONE) d->scale = purr_replay_axes(world, d->scale);
    else if (d->kind == BOX) d->scale = purr_replay_size(world, d->scale);
    else d->scale = purr_f3(d->scale.x / world.meter, d->scale.y / world.meter, 0);
}
#endif
#endif

static bool purr_replay_opens(void)
{
    const purr_game *game = &purr_game_api;
    const purr_consensus_record *record = &purr_replay_input.record;
    if (!purr_replay_input.allocation) return false;
    purr_replay_input.allocation = NULL;
    if (record->players > 64 || game->max_input_bytes > 255 || !purr_replay_ready()) return false;
    if (game->world_input && !(purr_replay_now.input = malloc(game->input_size))) return false;
    purr_replay_now.world = calloc(1, sizeof *purr_replay_now.world);
    purr_replay_now.made = calloc(1, sizeof *purr_replay_now.made);
    if (!purr_replay_now.world || !purr_replay_now.made) return false;
    purr_replay_now.made->version = 3;
    purr_replay_now.made->input_bytes = (uint16_t)game->max_input_bytes;
    return true;
}

// The tick the world just ran, whose hash is in its frame already: the frame's address, 0 where it doesn't fit one
static uint32_t purr_replay_show(uint64_t active, uint64_t rejoined)
{
    const purr_game *game = &purr_game_api;
    const purr_consensus_record *record = &purr_replay_input.record;
    purr_world *world = purr_replay_now.world;
    purr_replay_frame *frame = purr_replay_now.made;
    void *input = purr_replay_now.input;
    frame->active = active;
    frame->rejoined = rejoined;
    if (input) {
        const uint32_t stride = frame->input_bytes + 1u;
        memset(frame->input, 0, record->players * stride);
        for (uint32_t p = 0; p < record->players; ++p) if (active & (UINT64_C(1) << p)) {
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
        for (int k = 0; k < n; ++k) purr_replay_detail_shown(frame->geometry + frame->details + k);
        frame->details += (uint16_t)n;
#endif
        if (!posed) continue;
        if (frame->count == sizeof frame->poses / sizeof frame->poses[0]) return 0;
        purr_replay_pose_shown(&row);
        frame->poses[frame->count++] = row;
    }
#endif
    purr_replay_now.frame = frame;
    return (uint32_t)(uintptr_t)frame;
}

// Instead of verify, pull until 1 (complete), 2 (finished) or 3 (the room's
// players changed the game's code here: every tick before it is this build's,
// none after it). Only this terminal call permits closing the file.
// The worker discards the whole instance on every terminal or error path.
__attribute__((export_name("purr_replay_next")))
uint32_t purr_replay_next(void)
{
    static purr_consensus_playback play;
    const purr_consensus_record *record = &purr_replay_input.record;
    purr_replay_now.frame = NULL;
    if (!play.client && (!record->ticks || !purr_replay_opens() ||
                         !purr_consensus_playback_open(&play, &purr_game_api, record, purr_replay_now.world))) return 0;
    const int step = purr_consensus_playback_next(&play, &purr_replay_now.made->hash);
    if (step <= 0) {
        purr_consensus_playback_close(&play);
        if (play.changed) return 3u;
        return step < 0 || !purr_replay_keep_result(purr_replay_now.world) ? 0u : play.finished ? 2u : 1u;
    }
    return purr_replay_show(play.active, play.rejoined);
}

// The match's state, for whoever looks into it: what the game's own code has in its singletons, its players' inputs and
// its entities' components, by their names. A replay file alone has it (purr/replay_state.h), and only once asked: checking
// a match, or drawing it, costs nothing for it. Files from before it lack both exports.
#ifdef PURR_REPLAY_STATE
#ifdef PURR_REPLAY_INPUTS
void purr_replay_write_inputs(purr_world *w, purr_replay_writer *o)
{
    if (!purr_replay_now.input) return;
    for (uint32_t p = 0; p < purr_replay_input.record.players; ++p) if (purr_replay_now.frame->active & (UINT64_C(1) << p)) {
        purr_game_api.world_input(w, p, purr_replay_now.input);
        purr_replay_write_input(w, o, p, purr_replay_now.input);
    }
}
#endif

// {u32 size; UTF-8 JSON}: {"version":1,"types":[{"kind":"singleton"|"input"|"component","name","package"?,"camera"?,"rowSize",
// "columns":[{"name","type","offset","values"?}],"managed":[{"name"}]}]}. Columns as a recording's row types have them,
// and "entity" (16 bytes, zeros for none) and "player" (a u32, 0 for none).
// An input with "camera":true is no field of the game's: what the player sees through, which every input carries where
// the game's own program says one (purr_embed_player_camera). A player has none until theirs has said it.
__attribute__((export_name("purr_replay_schema")))
uint32_t purr_replay_schema(void)
{
    return (uint32_t)(uintptr_t)purr_replay_schema_text();
}

// After purr_replay_next gave a tick: {u32 size; u32 0; entries}, what is another value than when this was last asked
// (all of it the first time), until the next call of any export. 0: no tick, or no room for it.
__attribute__((export_name("purr_replay_state")))
uint32_t purr_replay_state(void)
{
    static purr_replay_writer states[2], changes;
    static uint32_t turn;
    if (!purr_replay_now.frame) return 0;
    const purr_replay_writer *before = &states[turn];
    purr_replay_writer *now = &states[turn ^= 1u];
    now->size = changes.size = 0;
    purr_replay_write_state(purr_replay_now.world, now);
    uint32_t head[2] = {0, 0};
    purr_replay_put(&changes, head, sizeof head);
    if (!now->failed) purr_replay_state_changes(before, now, &changes);
    if (now->failed || changes.failed) return 0;
    head[0] = changes.size - (uint32_t)sizeof head;
    memcpy(changes.bytes, head, sizeof head);
    return (uint32_t)(uintptr_t)changes.bytes;
}
#endif

// The match played by hand instead: a new one, or a recording's whose players are taken over. purr_play_begin for a new
// one, or purr_replay_begin for a recording, whose region is filled as it says; then purr_play_open, and a tick at a time.
// Nothing here checks a match, so nothing that checks one calls it. Every call that gives 0 for failure leaves why in
// purr_play_error. All there is of a match is in this instance's memory: a copy of it between two calls, put in a new
// instance of the module grown as large, is the same match again, to go on from there another way.
#ifdef PURR_REPLAY_PLAY
static struct {
    purr_consensus_hand *hand;
    uint8_t *text;
    uint32_t text_size;
    purr_play_reader reader;
    struct { uint32_t size; char text[512]; } error;
    struct { uint32_t size; uint8_t bytes[]; } *row;
    uint32_t row_room;
    struct { uint32_t ticks, finished, over, reserved; uint64_t active, taken; uint8_t digest[32]; } said;
} purr_play;

static uint32_t purr_play_fails(const char *error)
{
    snprintf(purr_play.error.text, sizeof purr_play.error.text, "%s", error);
    purr_play.error.size = (uint32_t)strlen(purr_play.error.text);
    return 0;
}

// {u32 size; UTF-8}: why the last call that failed did
__attribute__((export_name("purr_play_error")))
uint32_t purr_play_error(void)
{
    return (uint32_t)(uintptr_t)&purr_play.error;
}

// As purr_replay_schema: {u32 size; UTF-8 JSON}: {"version":1,"players","tickRate","world","input":[field]|null,"commands":[{"name",
// "fields":[field]}]}, a field {"name","type","values"?,"of"?,"length"?,"fields"?,"optional"?}. Before anything has begun, too.
// What's told is in the game's own world, a camera's place in metres. "world" is which that is, {"meter","zUp","rightHanded",
// "yDown"} as the game's settings, for whoever makes it from what they see in a recording's (purr/replay_world.h).
__attribute__((export_name("purr_play_schema")))
uint32_t purr_play_schema(void)
{
    return (uint32_t)(uintptr_t)purr_play_schema_text();
}

// As purr_replay_begin, of a match that has no decisions yet: its region has the simulation ID in it already, then 32 bytes
// of nothing, and the pack is all there is to fill in
__attribute__((export_name("purr_play_begin")))
uint32_t purr_play_begin(uint32_t seed, uint32_t pack_bytes)
{
    const uint32_t players = purr_game_players(&purr_game_api);
    const uint32_t at = purr_replay_give(0, players, seed, players, 0, pack_bytes, true);
    if (at) memcpy((uint8_t *)(uintptr_t)at, purr_game_simulation(&purr_game_api), 32);
    return at;
}

__attribute__((export_name("purr_play_open")))
uint32_t purr_play_open(void)
{
    if (purr_play.hand) return purr_play_fails("This match is open already.");
    if (!purr_replay_opens()) return purr_play_fails("This isn't a match of this build, or there is no memory for it.");
#ifdef PURR_PLAY_INPUTS
    purr_play.hand = purr_consensus_hand_open(&purr_game_api, &purr_replay_input.record, purr_replay_now.world, purr_play_let_go);
#else
    purr_play.hand = purr_consensus_hand_open(&purr_game_api, &purr_replay_input.record, purr_replay_now.world, NULL);
#endif
    return purr_play.hand ? 1u : purr_play_fails("This isn't a match of this build: its inputs, players or tick rate aren't ones it can have.");
}

// `seat`, from 0: 0 follows the recording, 1 is taken over (and joins, if they aren't there), 2 leaves
__attribute__((export_name("purr_play_seat")))
uint32_t purr_play_seat(uint32_t seat, uint32_t does)
{
    purr_consensus_hand *hand = purr_play.hand;
    if (!hand) return purr_play_fails("No match is open.");
    if (does == 0 ? purr_consensus_hand_give(hand, seat) : does == 1 ? purr_consensus_hand_take(hand, seat) : purr_consensus_hand_leave(hand, seat)) return 1;
    return purr_play_fails(purr_consensus_hand_error(hand));
}

// Where `size` bytes of JSON go, for the next of the two below
__attribute__((export_name("purr_play_text")))
uint32_t purr_play_text_of(uint32_t size)
{
    free(purr_play.text);
    purr_play.text = size < PURR_JSON_LIMIT ? malloc((size_t)size + 1u) : NULL;
    purr_play.text_size = purr_play.text ? size : 0;
    return purr_play.text ? (uint32_t)(uintptr_t)purr_play.text : purr_play_fails("There is no memory for this text.");
}

#if defined(PURR_PLAY_INPUTS) || defined(PURR_PLAY_COMMANDS)
static purr_play_reader *purr_play_reads(void)
{
    purr_play_reader *p = &purr_play.reader;
    memset(p, 0, sizeof *p);
    const char *text = (const char *)purr_play.text;
    const int32_t size = (int32_t)purr_play.text_size;
    purr_json_begin(&p->j, (purr_str){text ? text : "", size, text && purr_utf8_valid(text, size) ? purr_utf8_chars(text, size) : 0});
    return p;
}

static bool purr_play_read_whole(purr_play_reader *p, bool read)
{
    if (read && !purr_json_end(&p->j)) purr_play_wrong(p, "There is more after the end of the JSON.");
    if (read && !p->error[0]) return true;
    purr_play_fails(p->error[0] ? p->error : "This is no JSON of what it's for.");
    return false;
}
#endif

// The fields of the seat's input that the text says, held from the next tick on. The others stay as they are
__attribute__((export_name("purr_play_input")))
uint32_t purr_play_input(uint32_t seat)
{
    if (!purr_play.hand) return purr_play_fails("No match is open.");
    void *input = purr_consensus_hand_input(purr_play.hand, seat);
    if (!input) return purr_play_fails(purr_consensus_hand_error(purr_play.hand));
#ifdef PURR_PLAY_INPUTS
    const uint32_t size = purr_game_api.input_size;
    uint8_t *fresh = malloc(size);
    if (!fresh) return purr_play_fails("There is no memory for this input.");
    memcpy(fresh, input, size); // One that can't be read whole changes nothing
    const uint64_t mark = purr_scratch_mark();
    purr_play_reader *p = purr_play_reads();
    const bool read = purr_play_read_whole(p, purr_play_read_input(p, fresh));
    purr_scratch_reset(mark);
    if (read) memcpy(input, fresh, size);
    free(fresh);
    if (!read) return 0;
    if (purr_consensus_hand_set(purr_play.hand, seat)) return 1;
#endif
    return purr_play_fails(purr_consensus_hand_error(purr_play.hand));
}

// ["Name", the entity it's sent to or null, {its values}], in the next tick
__attribute__((export_name("purr_play_command")))
uint32_t purr_play_command(uint32_t seat)
{
    if (!purr_play.hand) return purr_play_fails("No match is open.");
#ifdef PURR_PLAY_COMMANDS
    static uint8_t bytes[4096];
    const uint64_t mark = purr_scratch_mark();
    purr_play_reader *p = purr_play_reads();
    const uint32_t size = purr_play_read_command(p, bytes, sizeof bytes);
    if (size && purr_json_item(&p->j, 0)) purr_play_wrong(p, "A command is its name, its target and its values.");
    const bool read = purr_play_read_whole(p, size != 0);
    purr_scratch_reset(mark);
    if (!read) return 0;
    if (purr_consensus_hand_command(purr_play.hand, seat, bytes, size)) return 1;
    return purr_play_fails(purr_consensus_hand_error(purr_play.hand));
#else
    (void)seat;
    return purr_play_fails("This game has no commands.");
#endif
}

// Runs a tick: its frame, as purr_replay_next gives one, 2 once the match has finished (no tick ran), 0 on failure
__attribute__((export_name("purr_play_tick")))
uint32_t purr_play_tick(void)
{
    if (!purr_play.hand) return purr_play_fails("No match is open.");
    const int step = purr_consensus_hand_tick(purr_play.hand, &purr_replay_now.made->hash);
    if (!step) return 2; // The last tick is still the one there is to look at
    purr_replay_now.frame = NULL;
    if (step < 0) return purr_play_fails(purr_consensus_hand_error(purr_play.hand));
    const purr_consensus_hand_state now = purr_consensus_hand_said(purr_play.hand);
    const uint32_t frame = purr_replay_show(now.active, now.rejoined);
    return frame ? frame : purr_play_fails("This tick has more in it than a recording can show.");
}

// {u32 size; bytes}: the last tick's decision, protocol 4. All of them, one after another, are the match's inputs
__attribute__((export_name("purr_play_row")))
uint32_t purr_play_row(void)
{
    if (!purr_play.hand) return purr_play_fails("No match is open.");
    const purr_consensus_hand_state now = purr_consensus_hand_said(purr_play.hand);
    if (now.row_size > purr_play.row_room || !purr_play.row) {
        free(purr_play.row);
        purr_play.row_room = now.row_size + 1024u;
        purr_play.row = malloc(sizeof *purr_play.row + purr_play.row_room);
        if (!purr_play.row) return purr_play_fails("There is no memory for this tick.");
    }
    purr_play.row->size = now.row_size;
    if (now.row_size) memcpy(purr_play.row->bytes, now.row, now.row_size);
    return (uint32_t)(uintptr_t)purr_play.row;
}

// {u32 ticks, finished, over, 0; u64 who is in the match, who is taken over; the inputs' SHA-256}: how the match stands.
// `over`: the recording has no more for those who followed it. The result (purr_replay_result) is this moment's, too
__attribute__((export_name("purr_play_state")))
uint32_t purr_play_state(void)
{
    if (!purr_play.hand) return purr_play_fails("No match is open.");
    const purr_consensus_hand_state now = purr_consensus_hand_said(purr_play.hand);
    purr_play.said.ticks = now.ticks;
    purr_play.said.finished = now.finished;
    purr_play.said.over = now.over;
    purr_play.said.active = now.active;
    purr_play.said.taken = now.taken;
    purr_consensus_hand_digest(purr_play.hand, purr_play.said.digest);
    if (now.ticks && !purr_replay_keep_result(purr_replay_now.world)) return purr_play_fails("There is no memory for the match's result.");
    return (uint32_t)(uintptr_t)&purr_play.said;
}
#endif
