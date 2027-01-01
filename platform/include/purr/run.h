#pragma once

// Runs a Purr game by itself, with no window. Include it after the game's
// generated header, in the file with main:
//
//     #include "game.h"
//     #include "purr/run.h"
//
//     int main(int argc, char **argv)
//     {
//         purr_run(&(purr_run_desc){.title = "Sandbox", .argc = argc, .argv = argv});
//     }
//
// What a game shows and sounds is the program's it runs inside (purr/embed.h).
// A run of this host shows nothing: it's for tests, tools and machines nobody
// watches. Time is made up, a 60th of a second a frame, and so is input, and
// its matches start with seed 0 unless --seed says another, so a run repeats
// exactly on any machine:
//
//     game --frames 300                       300 frames
//     game --script play.txt                  input by frame from a file, which also says
//                                             when to quit (platform/src/script.c)
//     game --script play.txt --seed 7         the same input, in a match that rolls otherwise
//     game --size 1280 720                    the size of the screen its devices' positions are
//                                             on, in logical pixels (960 by 540 without it)
//
// The game runs in a session (purr/session.h). If its Main scene is the
// match's, a match starts right away on this machine, or it joins another's:
//
//     game --host [port]      the match opened, for others to join (port 7777 by default)
//     game --join code        the match in the room with this code, like K7QF2M
//     game --connect address  the match at "192.168.1.5", "localhost:7777" and the like
//
// An open match is in a room, whose code players join it with, and on the
// desktop on a UDP port too. If Main is local, the program starts in it, with
// no match, and local code starts one with Session.Start (and Session.Open),
// Join or Connect (--join and --connect work too). This machine's
// player joins before the match's first tick. If the game has an input, the
// devices are sampled once per tick this machine runs. The views run every
// frame.
//
// A match is kept in a file as it runs, and run again from it, each tick
// checked against the one recorded (purr/recording.h):
//
//     game --record-match match.recording     the match this machine runs, tick by tick
//     game --replay-match match.recording     its ticks again: exit code 0 where every one came
//                                             out as recorded, 1 where one didn't
//
// A run ends with exit code 0 at --frames or the script's `quit`, and with
// 2, having started nothing, when a flag or a line of the script is wrong, or
// nothing would end it.
//
// ...and with several players, each a copy of the program, which the first
// starts (with --player after its own command line). They go a frame at a
// time together, on a network that's made up as time and input are
// (purr_platform_players), so the run repeats exactly as a run of one does. If
// Main is the match's, the first opens it and the others join it; if it's
// local, the game's own code does, at the script's keys and clicks:
//
//     game --players 2 --script play.txt      the script's lines say whose they are
//                                             (`120 player 2 key d down`)
//
// The loop itself is in purr/host.h, which runs the game through
// purr_host_game_api, made here from the game's header.

#include "purr/debug.h"
#include "purr/host.h"
#include "purr/pack.h"

#ifdef PURR_HAS_EMBED // The game was built for another program to run (purrc --embed): what it generated for that, and its layout
#include "purr/embed_game.h"
extern const purr_embed_game purr_game_embed;
extern const purr_layout purr_game_layout;
#endif

static inline void purr_run_local_init(void *local)
{
    purr_local_init(local);
}

static inline void purr_run_set_io(void *local, const purr_io *io)
{
    purr_local_set_io(local, io);
}

#ifdef PURR_HAS_INPUT
static inline void purr_run_sample_input(const purr_devices *devices, const void *local, void *input)
{
    *(purr_input *)input = purr_input_sample(devices, local);
}
#endif

#ifdef PURR_HAS_INPUT_TAKEN
static inline void purr_run_input_taken(void *local)
{
    purr_input_taken(local);
}
#endif

static inline void purr_run_local_frame(const void *world, const void *previous, const float alpha, const void *verified,
                                        const void *verified_previous, const float verified_alpha,
                                        void *local, purr_views *views)
{
    purr_frame(world, previous, alpha, verified, verified_previous, verified_alpha, local, views);
}

static inline void purr_run_events(void *local, purr_event_log *events)
{
    purr_local_events(local, events);
}

static inline void purr_run_frame_time(void *local, const float seconds)
{
    purr_local_frame_time(local, seconds);
}

#ifdef PURR_HAS_VIEW_CORRECTIONS
static inline void purr_run_local_age_views(void *local, const float seconds, const float half_life)
{
    purr_local_age_views(local, seconds, half_life);
}

static inline void purr_run_local_correct(void *local, const purr_view_correction *correction)
{
    purr_local_correct(local, correction);
}
#endif

static inline bool purr_run_take_request(void *local, purr_session_request *request, void *start)
{
    return purr_local_take_request(local, request, start);
}

#ifdef PURR_HAS_COMMANDS
static inline const uint8_t *purr_run_command(const void *local, const uint32_t channel, uint32_t *size)
{
    return purr_local_command(local, channel, size);
}

static inline void purr_run_command_sent(void *local, const uint32_t channel)
{
    purr_local_command_sent(local, channel);
}
#endif

static inline void purr_run_set_session(void *local, const uint32_t state, const purr_player_id player,
                                        const uint32_t ping, const bool server, const bool open, const char *room)
{
    purr_local_set_session(local, state, player, ping, server, open, room);
}

static inline void purr_run_set_invite(void *local, const char *invite)
{
    purr_local_set_invite(local, invite);
}

static inline void purr_run_set_region(void *local, const char *region)
{
    purr_local_set_region(local, region);
}

static inline void purr_run_connected(void *local)
{
    purr_local_connected(local);
}

static inline void purr_run_disconnected(void *local, const uint32_t reason, const char *message)
{
    purr_local_disconnected(local, reason, message);
}

static inline void purr_run_match_over(void *local)
{
    purr_local_match_over(local);
}

static inline int32_t purr_run_tick(const void *world)
{
    return ((const purr_world *)world)->Time.tick;
}

static inline uint32_t purr_run_entity_count(const void *world)
{
    return purr_world_entity_count(world);
}

static inline void purr_run_unload(void)
{
    purr_scratch_free();
#ifdef PURR_HAS_LOOP_INDEXES
    purr_loop_indexes_free(); // The indexes indexed loops keep outside the worlds
#endif
#ifdef PURR_HAS_CACHED
    purr_cached_free(); // What cached functions remember: the next library's code starts with none of it
#endif
#ifdef PURR_HAS_ASSETS
    purr_pack_unload();
#endif
    purr_pages_free();
}

#ifdef PURR_HAS_ASSETS
static inline bool purr_run_assets(const uint8_t *pack, const size_t size)
{
    return purr_assets_load(pack, size);
}
#endif

static inline void purr_run_local_free(void *local)
{
    purr_local_free(local);
}

static inline uint32_t purr_run_local_pack(const void *local, uint8_t *out, const uint32_t capacity)
{
    return purr_local_pack(local, out, capacity);
}

static inline bool purr_run_local_unpack(void *local, const uint8_t *data, const uint32_t size)
{
    return purr_local_unpack(local, data, size);
}

#ifdef PURR_HAS_LOCAL_LENT
static inline void purr_run_local_lent(void *local, const void *world, const void *verified)
{
    purr_local_lent(local, world, verified);
}
#endif

static inline void purr_run_rebind_resources(void *local, const bool same_memory)
{
    purr_local_rebind_resources(local, same_memory);
}

// Optional, supplied by game C: bool purr_replayed(const purr_replayed_tick *tick), which takes every world of a
// recording --replay-match runs again (purr/recording.h). On the desktop, where recordings are files.
#if !defined(__wasm__) && !defined(__ANDROID__)
#define PURR_RUN_REPLAYED
#ifdef __APPLE__
// A replaceable default, as a Mach-O program doesn't link with a weak reference to nothing (purr/server_run.h)
__attribute__((weak)) bool purr_replayed(const purr_replayed_tick *tick)
{
    (void)tick;
    return true;
}
#else
extern bool purr_replayed(const purr_replayed_tick *tick) __attribute__((weak));
#endif
#endif

// The game as hosts run it.
static const purr_host_game purr_host_game_api = {
    .game = &purr_game_api,
    .local_size = sizeof(purr_local),
#ifdef PURR_MAIN_IS_LOCAL
    .main_is_local = true,
#endif
    .local_init = purr_run_local_init,
#ifdef PURR_HAS_IO
    .set_io = purr_run_set_io,
#endif
    .local_free = purr_run_local_free,
    .local_pack = purr_run_local_pack,
    .local_unpack = purr_run_local_unpack,
#ifdef PURR_HAS_INPUT
    .sample_input = purr_run_sample_input,
#endif
#ifdef PURR_HAS_INPUT_TAKEN
    .input_taken = purr_run_input_taken,
#endif
    .frame = purr_run_local_frame,
#ifdef PURR_GAME_SHARDED
    .frame_shards = purr_frame_shards,
#endif
    .events = purr_run_events,
    .frame_time = purr_run_frame_time,
    .take_request = purr_run_take_request,
#ifdef PURR_HAS_COMMANDS
    .command = purr_run_command,
    .command_sent = purr_run_command_sent,
#endif
    .set_session = purr_run_set_session,
    .set_invite = purr_run_set_invite,
    .set_region = purr_run_set_region,
    .connected = purr_run_connected,
    .disconnected = purr_run_disconnected,
    .match_over = purr_run_match_over,
    .tick = purr_run_tick,
    .entity_count = purr_run_entity_count,
    .unload = purr_run_unload,
#ifdef PURR_HAS_ASSETS
    .assets = purr_run_assets,
#endif
    .rebind_resources = purr_run_rebind_resources,
#ifdef PURR_HAS_VIEW_CORRECTIONS
    .correct_views = purr_run_local_correct,
    .age_views = purr_run_local_age_views,
#endif
    .network = purr_network_get,
    .debug_log_to = purr_debug_log_to,
    .dev_views = purr_dev_view_names,
    .show_dev_views = purr_show_dev_views,
    .tweaks = purr_game_tweaks,
    .inspect = purr_game_inspect,
#ifdef PURR_RUN_REPLAYED
    .replayed = purr_replayed,
#endif
#ifdef PURR_HAS_LOCAL_LENT
    .local_lent = purr_run_local_lent,
#endif
#ifdef PURR_HAS_EMBED
    .layout = &purr_game_layout,
    .embed = &purr_game_embed,
#endif
};

_Noreturn static inline void purr_run(const purr_run_desc *desc)
{
    purr_host_run(desc, &purr_host_game_api);
}
