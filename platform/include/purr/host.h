#pragma once

// The standard host's loop: a game in a session, with no window, driven
// through a table of the game's functions (purr_host_game). What a game shows
// and sounds is the program's it runs inside (purr/embed.h); a run of this
// host is for tests, tools and machines nobody watches.
//
// purr/run.h makes the table for a game compiled into the program, which is
// how games run. Under `purr run` the game is a library instead, and
// purr_host_run_library swaps in each new build of it that purr makes: hot
// reloading. The table is what lets one loop do both.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/checkpoint.h"
#include "purr/embed_game.h"
#include "purr/engine.h"
#include "purr/gate.h"
#include "purr/recording.h"
#include "purr/refusal.h"
#include "purr/timeline.h"
#include "purr/layout.h"
#include "purr/hosting.h"
#include "purr/network.h"
#include "purr/pack.h"
#include "purr/page.h"
#include "purr/platform.h"
#include "purr/profile.h"
#include "purr/profile_report.h"
#include "purr/session.h"
#include "purr/sha256.h"
#include "purr/time.h"
#include "purr/tweaks.h"
#include "purr/inspect.h"
#include "purr/views.h"
#include "purr/worker.h"

typedef struct purr_run_desc {
    const char *title;      // The game's title, over its title setting; NULL for that
    const char *game_name;  // The title when neither says: the game's folder or target; default "Purr"
    int width;              // The size of the screen its devices' positions are on, in pixels; default 960 x 540
    int height;
    int tick_rate;          // Ticks per second, over the game's tickRate setting; 0 for that, or else 60
    uint32_t timeout;       // Seconds it waits for a silent machine, over the game's timeout setting; 0 for that, or else 5
    int32_t late_join;      // How it joins a Consensus match under way, over the game's lateJoiners; 0 for that
    // The command line: --host, --join and --connect, --size, --frames, --script and --players (see purr/run.h)
    int argc;
    char **argv;
    // purr_host_run_library: which purr built this host, as a game's library says it (PURR_HOST_LIBRARY_MADE_BY).
    // A library that says another isn't loaded. NULL to take any
    const char *made_by;
} purr_run_desc;

// A game as a host runs it: what sessions run (purr_game), and this machine's
// side of it: its local state, its views and its input. `local`, `world` and
// `start` are the game's purr_local, purr_world and purr_start.
typedef struct purr_host_game {
    const purr_game *game;
    uint32_t local_size; // sizeof(purr_local): local state starts as that many zeros
    bool main_is_local;  // PURR_MAIN_IS_LOCAL: the program starts outside any match
    void (*local_init)(void *local);
    // The host owns the filesystem provider across game library reloads.
    void (*set_io)(void *local, const purr_io *io);
    // Lets go of what local state has, before its memory goes, and the local
    // state as bytes and back, as purr_game's worlds (purr_local_pack).
    void (*local_free)(void *local);
    uint32_t (*local_pack)(const void *local, uint8_t *out, uint32_t capacity);
    bool (*local_unpack)(void *local, const uint8_t *data, uint32_t size);
    // purr_input_sample, into `input`; NULL for a game without an input
    void (*sample_input)(const purr_devices *devices, const void *local, void *input);
    // purr_input_taken, after each sample and where no tick can sample: the input another program set starts the next
    // sample as it last was. NULL for a game no other program runs.
    void (*input_taken)(void *local);
    // purr_frame: `verified` is the last world the server confirmed, which the
    // local fields of the match's entities are kept by, with `world`. `views` has
    // the frame's devices and what the host lends the frame (purr/views.h)
    void (*frame)(const void *world, const void *previous, float alpha, const void *verified, const void *verified_previous, float verified_alpha, void *local,
                  purr_views *views);
    // purr_frame_shards, before `frame`: in a sharded match, the other shards'
    // worlds this machine follows, which the frame's views read beside its own
    // (purr_session_views). NULL for a game that isn't sharded.
    void (*frame_shards)(const purr_view_worlds *more, uint32_t count);
    // purr_local_events, before `frame`: what the match sent since the last one
    // (purr_session_events), which the game's local handlers hear as the frame
    // starts. It leaves `events` empty. Optional for C hosts.
    void (*events)(void *local, purr_event_log *events);
    // How long this frame is, before `frame`: local tasks' Wait.Seconds counts it down
    void (*frame_time)(void *local, float seconds);
    bool (*take_request)(void *local, purr_session_request *request, void *start);
    // The oldest packed command waiting in `channel` (0, the default, up to
    // the game's purr_game.command_channels, and PURR_COMMAND_UNORDERED),
    // with its size, without removing it; NULL when none. Remove it only
    // once the session has copied it into its pending queue.
    const uint8_t *(*command)(const void *local, uint32_t channel, uint32_t *size);
    void (*command_sent)(void *local, uint32_t channel);
    // `room`: the code of the room the match is in, or what the game's own
    // network says it's joined by (up to PURR_NETWORK_ADDRESS_BYTES with its NUL), "" if none
    void (*set_session)(void *local, uint32_t state, purr_player_id player, uint32_t ping, bool server, bool open,
                        const char *room);
    // purr_local_set_invite, after set_session: Session.invite, what others
    // open to join the match (purr_platform_room_invite). Optional for C hosts:
    // without it, set_session's room is the invite.
    void (*set_invite)(void *local, const char *invite);
    // purr_local_set_region: Session.region, where the match's Consensus room is (purr_platform_consensus_region), ""
    // for any other match. Optional for C hosts
    void (*set_region)(void *local, const char *region);
    void (*connected)(void *local);
    void (*disconnected)(void *local, uint32_t reason, const char *message); // `message`: a kick's, or ""
    // purr_local_match_over: the match was left for another this machine starts or joins (PURR_SESSION_REPLACED_EVENT),
    // so what local code kept for it goes, with no Disconnected. Optional: without it, nothing is forgotten.
    void (*match_over)(void *local);
    int32_t (*tick)(const void *world); // Time.tick
    uint32_t (*entity_count)(const void *world);
    // Frees what the game's code keeps for itself (scratch, pages, what its cached functions
    // remember), before its library is unloaded.
    void (*unload)(void);
    // Loads the game's assets from its pack (purr_assets_load, purr/pack.h): before the first
    // frame, and again with the pack purr writes under purr run as a named file changes. NULL
    // for a game with no assets.
    bool (*assets)(const uint8_t *pack, size_t size);
    // Its data layout, when purrc described it (purr run's builds), to carry
    // the game over to a build whose layout changed; NULL otherwise.
    const purr_layout *layout;
    // purr_local_rebind_resources, for local state a new build takes over: what it
    // held of the last build's (the heap its text is in, its files' and workers'
    // tables) becomes the new build's. `same_memory`: the state is where it was,
    // against carried over into a new address space. Optional for C hosts.
    void (*rebind_resources)(void *local, bool same_memory);
    // Optional: accumulated visual errors for tagged match fields. The context
    // belongs to this synchronous call; it never changes simulation state.
    void (*correct_views)(void *local, const purr_view_correction *correction);
    // purr_network_get: the network the game's C registered for its matches
    // (purr/network.h), which a library keeps in its own copy of the engine.
    // NULL for a table that never has one: its matches are in Purr's rooms.
    const purr_network *(*network)(void);
    // What another program needs to run the game (purr/embed.h): its view
    // packet, commands and scenes by name; NULL for a game built without it.
    const struct purr_embed_game *embed;
    // Optional: age existing view corrections before a session update.
    // Separate from frame_time so updates between frames neither change Frame.dt
    // nor reseed local randomness. Seconds cover only time since the last update.
    void (*age_views)(void *local, float seconds, float half_life);
    // Optional: purr_debug_log_to, which a host that shows the game's Debug.Log lines and errors itself (purr/embed.h,
    // for the program it's inside of) calls as it loads the library, whose engine copy is the one that logs.
    void (*debug_log_to)(void (*heard)(int kind, const char *text, const char *file, int line));
    // Optional: purr_replayed, where the game's C defines it (purr/recording.h): every world of a recording that
    // --replay-match runs again goes to it.
    bool (*replayed)(const purr_replayed_tick *tick);
    // Optional: the game's `dev` views by name, NULL after them (purrc's purr_dev_view_names), and
    // purr_show_dev_views, which says which of them run, a byte for each: nonzero, it runs. This host calls neither
    const char *const *dev_views;
    void (*show_dev_views)(const uint8_t *shown);
    // Optional: a dev build's tweaks (purr/tweaks.h, purrc's purr_game_tweaks), which the host takes the values purr run
    // works out for again as it changes; NULL for none
    const struct purr_tweaks_api *(*tweaks)(void);
    // Optional: a dev build's inspector (purr/inspect.h, purrc's purr_game_inspect), which reads the match's and this
    // machine's state and changes them, and has the layout checkpoints are saved with; NULL for none
    const struct purr_inspect_api *(*inspect)(void);
    // Optional: purr_local_lent, for a game whose local state keeps objects of the match's: around local_pack and local_unpack
    void (*local_lent)(void *local, const void *world, const void *verified);
} purr_host_game;

// A game's library exports this function, which returns its table.
#define PURR_HOST_LIBRARY "purr_host_library"
// ...and this one, which returns PURR_HOST_SHAPE as the library was built: how big the tables the host reads the
// game through are. A library another purr built, whose tables are laid out otherwise, says another number (or has
// no such function), and the host says so rather than load it and call through members that aren't where it looks.
#define PURR_HOST_LIBRARY_SHAPE "purr_host_library_shape"
// ...and this one, which returns which purr built the library, as text: its version and a number of what it built
// with (itself, the installation's headers, engine and platform layer), which purr writes. A host that says which
// purr built it (purr_run_desc.made_by, purr_embed_made_by) loads only libraries that say the same text: tables of
// one size can still mean other things between two purrs, and each library has an engine copy of its own, which the
// host's has to agree with. A host that doesn't say takes any library of its shape.
#define PURR_HOST_LIBRARY_MADE_BY "purr_host_library_made_by"
#define PURR_HOST_SHAPE                                                                                               \
    ((uint64_t)((sizeof(purr_host_game) + sizeof(struct purr_embed_game) + sizeof(purr_packet)) & 0xFFFF)            \
     | (uint64_t)(sizeof(purr_game) & 0xFFFF) << 16                                                                   \
     | (uint64_t)(sizeof(purr_io) & 0xFFFF) << 32 /* The files' provider the host hands it */                         \
     | (uint64_t)((sizeof(purr_layout) + 3u * sizeof(purr_layout_type) + 7u * sizeof(purr_layout_field)                \
                   + 11u * sizeof(purr_layout_binding)) & 0xFFFF) << 48)
#ifdef _WIN32
#define PURR_HOST_EXPORT __declspec(dllexport)
#else
#define PURR_HOST_EXPORT __attribute__((visibility("default")))
#endif

// Runs the game from the libraries purr builds in `dir`: game-1 first (a .dll,
// .so or .dylib), then each newer one that appears there, swapped in between
// two frames. A build with the same data layout as the one running (the same
// purr_game hash) takes over the match and the local state where they are;
// with another, they're carried over to it by name (purr/migrate.h), or when
// that can't be done, the game starts over. A file named `restart` in `dir`
// fully reloads it too: the match, local state
// and the library's globals start fresh. Native builds only (platform/src/reload.c).
_Noreturn void purr_host_run_library(const purr_run_desc *desc, const char *dir);

// The same on the web (purr run --web), where each new build is a program of
// its own, which the page starts in the running one's place: `game` goes on
// from what the last one left it, carried over by name, or starts as
// purr_host_run would. Web builds only (platform/src/reload.c).
_Noreturn void purr_host_run_web(const purr_run_desc *desc, const purr_host_game *game);

// ---------------------------------------------------------------------------
// The loop, for purr/run.h and platform/src/reload.c

static const purr_host_game *purr_run_game;
// The game's pack of assets as the host read it (purr_platform_pack, or under
// purr run the newest pack-<n>): kept, so a reloaded library gets it too.
static uint8_t *purr_run_pack;
static size_t purr_run_pack_size;

// The pack from `bytes` (malloc'd, the host's from here on), which the game
// has loaded (`loaded`) or found isn't one.
static inline void purr_run_assets_kept(uint8_t *bytes, const size_t size, const bool loaded)
{
    if (purr_run_pack != bytes) free(purr_run_pack);
    purr_run_pack = bytes;
    purr_run_pack_size = size;
    if (!loaded) fprintf(stderr, "purr: the game's pack is damaged, so its assets are empty; build the game again\n");
}

// Has the game load the pack in `bytes`, where they were read: offered to the loader (purr_pack_give), which takes
// them as the pack's memory where it can. A gigabyte isn't then copied, and kept twice.
static inline bool purr_run_load_given(uint8_t *bytes, const size_t size)
{
#ifndef __wasm__ // A page's pack is fetched, with no room past its bytes
    const size_t room = purr_platform_read_room(bytes);
    if (room) purr_pack_give(bytes, size, room);
#endif
    return purr_run_game->assets(bytes, size);
}

// The pack from `bytes` (malloc'd, the host's from here on): the game loads it.
static inline void purr_run_assets_from(uint8_t *bytes, const size_t size)
{
    free(purr_run_pack); // The last one's bytes first: a pack can be gigabytes
    purr_run_pack = NULL;
    const bool loaded = !purr_run_game->assets || !bytes || purr_run_load_given(bytes, size);
    if (purr_pack_given(bytes)) bytes = NULL; // The loaded pack's own memory now
    purr_run_assets_kept(bytes, size, loaded);
}

// The pack the build left with the program, for a game that has assets.
static inline void purr_run_load_assets(void)
{
    if (!purr_run_game->assets) return;
    size_t size = 0;
    uint8_t *bytes = purr_platform_pack(&size);
    if (!bytes) {
        fprintf(stderr, "purr: the game's assets are missing; put <program>.pack beside the program\n");
        return;
    }
    purr_run_assets_from(bytes, size);
}
static void *purr_run_local;  // The game's purr_local
static void *purr_run_start;  // A purr_start, for what local code asks
static void *purr_run_kept_start; // ...and the one a start held, or a room that opens, has (purr_run_hold)
static const char *purr_run_data_directory;
static purr_devices purr_run_devices;
// The watching host's shortcuts, immediately after polling and before the
// game reads its devices. Plain hosts leave this unset.
static void (*purr_run_input)(purr_devices *devices);
// What the frame's views run with: the devices as a frame has them, and what the host lends it (purr/views.h)
static purr_views purr_run_views;
// How long each system and view took, measured while a report takes it (--profile) or the embed's window shows it
// (purr_embed_profile)
static purr_profile purr_run_profile;
static bool purr_run_profiling;
static purr_profile_report purr_run_report;
static const char *purr_run_report_path;
static uint32_t purr_run_report_warmup, purr_run_report_frames;
static bool purr_run_reporting, purr_run_report_started;
static char purr_run_report_executable[65];
// What ticks run on where the platform has no pool: this thread, which still
// has a profile to fill
static purr_jobs purr_run_alone = {.threads = 1};
static purr_run_desc purr_run_settings;
// A run in made-up time, the same on every machine, which every run is but a page's (its frames are its timers'):
// what it asked (purr_platform_open_headless)
static bool purr_run_headless;
static purr_headless_desc purr_run_headless_desc;
// --seed <n> on the command line: the seed of every match this machine starts
// (Time.seed), in place of one from the system
static bool purr_run_seeded;
static uint32_t purr_run_seed;
// --shards <n> and --shard-width <units>: a sharded game's matches on this
// machine split into n regions along x from the start, each that wide (0: 16
// times the game's reach), for trying borders out (purr/shards.h)
static uint32_t purr_run_shards;
static double purr_run_shard_width;
static purr_session *purr_run_session;
static double purr_run_now; // Seconds since the program started
// ...without what this machine stood still for (purr_stood_still): what it waits to hear, from another machine or from
// whoever checks its player, is counted in these
static double purr_run_heard_now;
// The frames' summed seconds
static double purr_run_frame_now;
// What a frame has from its first half (purr_run_frame_begin) for the rest of it
static struct {
    bool on;
    bool measured_netcode; // For a page that measures the netcode, with its session's update apart
    float seconds;
    uint64_t began;
} purr_run_begun;
// --latency, --jitter and --loss: this machine's way to a match it joins, as
// the command line says for everyone or for this player of several
static purr_net_conditions purr_run_conditions;
// The server went away or turned this machine away: not because it left,
// couldn't start, was denied, kicked or banned, or the match ran out of scenes
static bool purr_run_dropped;
// The game asked to quit (Application.Quit): the program ends after the
// frame, or inside another program, that program hears it (purr_embed_status)
static bool purr_run_quit;
// Host migration: when this machine went to its match's room again, or 0
static double purr_run_migrating_since;
// The last Join or Connect asked for, which a script's `rejoin` asks for again
// (purr_platform_players_action): no kind before one
static purr_session_request purr_run_joined;
// The game's own network, while the session's match is on one (purr/network.h)
static purr_network_match purr_run_network;

// Inside another program's frame (purr/embed.h), which reads the devices
// itself: the platform takes the devices from that program
static bool purr_run_embedded;
// Joins the match's server refused because the joiner's build of the game is another, said so far, and of which server
// (purr_run_refused_builds)
static const purr_server *purr_run_refused_server;
static uint32_t purr_run_refused_said;
#define PURR_RUN_REFUSED_LINE "purr: a join was refused: the joiner's build of the game is not this one"

// How many joins the match's server refused since this was last asked, because the joiner's build of the game is
// another (purr_server_refused_builds): each is said once. The server knows nothing of the joiner's build but that it
// isn't its own; the joiner is told which part differs.
static inline uint32_t purr_run_refused_builds(void)
{
    const purr_server *server = purr_run_session ? purr_session_server(purr_run_session) : NULL;
    const uint32_t refused = server ? purr_server_refused_builds(server) : 0u;
    if (server != purr_run_refused_server || refused < purr_run_refused_said) {
        purr_run_refused_server = server; // Another match's server: its own count
        purr_run_refused_said = 0;
    }
    const uint32_t fresh = refused - purr_run_refused_said;
    purr_run_refused_said = refused;
    return fresh;
}

// A frame that took longer than a session waits for a silent machine (purr_session_timeout), in a match with
// others: this machine stood still, and what it hears next (a timeout, a match gone on without it) would otherwise
// blame the network or the other side. purr_run_stood_still writes what to say of the last frame, once.
#define PURR_RUN_STOOD_BYTES 400
static float purr_run_stood; // Seconds, 0 for nothing to say
static uint32_t purr_run_stood_most; // ...and those the others wait for it: 0 in a Consensus room and on a network that says who it lost
static bool purr_run_stood_room; // ...in a Consensus room, which goes by the timeout of whoever opened it
static inline bool purr_run_stood_still(char *said, const size_t size)
{
    if (purr_run_stood == 0.0f) return false;
    char dropped[128] = "";
    if (purr_run_stood_most) snprintf(dropped, sizeof dropped, "In a match one of them hosts, a machine silent for %u seconds is dropped. ", (unsigned)purr_run_stood_most);
    if (purr_run_stood_room) snprintf(dropped, sizeof dropped, "An online room can take a machine this silent out of the match until it hears from it again. ");
    snprintf(said, size, "purr: this machine stood still for %.1f seconds during the match, and heard nothing from the "
             "other players. %sLoad levels, models and shaders before opening or joining a match. A paused debugger or "
             "editor does this too.", (double)purr_run_stood,
             dropped);
    purr_run_stood = 0.0f;
    return true;
}
// Whether handlers on this machine wait for confirmation (purr_session_hears_verified), as the other program says of
// its own (purr_embed_hears_verified)
static bool purr_run_hears_verified = true;
// Writes what to say where such handlers missed events, once: they come with the match again after this machine fell so
// far behind that it went on from there, and no more than so many (purr_session_missed_events).
#define PURR_RUN_MISSED_BYTES 256
static inline bool purr_run_missed_events(char *said, const size_t size)
{
    const uint32_t missed = purr_session_missed_events(purr_run_session);
    if (!missed) return false;
    snprintf(said, size, "purr: this machine fell so far behind the match that its verified handlers missed %u event%s. "
             "Show what lasts from the match's state, not from an event.", (unsigned)missed, missed == 1u ? "" : "s");
    return true;
}
// The frame's views see the match's latest tick as it is, not blended into
// the one before: a debugger's paused match (purr/embed.h's time travel)
static bool purr_run_unblended;
// How soft a correction is drawn, times what the connection asks for (purr_embed_correction_smoothing): 0, at once
static float purr_run_smoothing = 1.0f;
// --ticks-alongside: the match this machine runs has its ticks beside the frame (purr_session_desc.alongside),
// whatever the game's ticksAlongsideViews setting says; and how many of them the profile report has heard of
static bool purr_run_alongside;
// The whole frame runs beside the other program's (purr_embed_frame_begin): no tick of it goes beside that
static bool purr_run_beside;
static uint32_t purr_run_alongside_ended;
// The room the last frame told local code the match is in (Session.room)
static char purr_run_room[PURR_NETWORK_ADDRESS_BYTES];
// ...and where that is (Session.region): "" for anything but a Consensus room
static char purr_run_room_region[PURR_REGION_BYTES];
// The code the room this machine opened last was asked for with (Session.Open's), "" for a random one
static char purr_run_room_asked[PURR_ROOM_CODE_LENGTH + 1];
static char purr_run_room_kept[PURR_NETWORK_ADDRESS_BYTES]; // ...and the one it kept as PURR_REFUSED_OTHER_ROOM refused another

// Checkpoints (purr/checkpoint.h), a dev build's: their folder (--checkpoints; purr run gives the project's
// `checkpoints`), the one the run starts from, and starts over from (--from, then the last loaded). What a script
// asks of them is carried out as the next frame begins (purr_run_checkpoints_poll)
static const char *purr_run_checkpoints = "checkpoints";
static char purr_run_from[PURR_CHECKPOINT_NAME];
static bool purr_run_from_force; // ...loaded with what carries over (--force)
static void *purr_run_from_world; // ...loaded already, for purr_run_begin to start from, and the player who saved it
static int32_t purr_run_from_player;
// ...and what it needs beside that of a match another program had, open in a room or closed (purr_embed_carried)
static uint8_t *purr_run_carried;
static uint32_t purr_run_carried_size;
static bool purr_run_carried_open;
// Main's match held back as it would start (another program's: purr_embed_desc.start_held), for that program to give
// its start an opening first: purr_run_holds says which starts are (`start` a purr_start, NULL for Main's with its
// defaults), asked of each this machine makes of its own (its first, Session.Start(), a build's that starts over);
// NULL holds none. While one is held, purr_run_kept_start has its start where purr_run_held_start (else it's Main's with
// nothing, till an opening fills it), and an open asked for waits for it (--host's, Session.Open()).
static bool (*purr_run_holds)(const void *start);
static bool purr_run_held;
static bool purr_run_held_start;
static uint32_t purr_run_held_port; // ...and whether this machine plays in it (PURR_START_UNPLAYED)
static bool purr_run_releasing; // ...as it's started, which no hold stops
static bool purr_run_held_room; // ...where what's held is a room's match, asked for with no start (or left for with a pass)
// While a frame's requests are read: a start waits for the ones after it, so Session.Start(); Session.Open(); of a
// Consensus game is one match, its room's
static bool purr_run_gathering;
static purr_session_request purr_run_held_open;
// On a page, one on its way from purr (1 to load, 2 to load what carries over), and one saved, until purr says it's kept
static int purr_run_checkpoint_coming;
static char purr_run_checkpoint_coming_name[PURR_CHECKPOINT_NAME];
static char purr_run_checkpoint_saving[PURR_CHECKPOINT_NAME];
static int purr_run_checkpoint_saving_kind; // ...a checkpoint (0), or a recording (1)
static char purr_run_checkpoint_said[240]; // What the last save or load did, as the run says it
#define PURR_RUN_CHECKPOINTS_LISTED 64u

// How many of the session's Disconnecteds the program this runs inside has heard (purr_embed_session_next)
static uint32_t purr_run_gone_heard;
// How many Connecteds it said, and how many starts, joins, connects, leaves and ends were asked of it by whoever asks:
// one on its way is over once another comes (embed_session.inc)
static uint32_t purr_run_connects, purr_run_moves;

// Which match the program begins with, where the game runs inside another program (purr/embed.h): none, unless its
// command line asks for one (--start, --host, --join, --connect). A run by itself begins with Main's. `unplayed`: the
// one it starts has no player of this machine's (--no-player)
static bool purr_run_starts, purr_run_starts_unplayed;
// What such a program had going as its run ended, for the one that begins in its place (a build that starts over): what
// was on is on again, and a machine that was in no match stays in none. FIRST: nothing ran before
static enum { PURR_RUN_HAD_FIRST, PURR_RUN_HAD_NONE, PURR_RUN_HAD_OWN, PURR_RUN_HAD_ANOTHERS } purr_run_had;
static bool purr_run_had_unplayed;
static bool purr_run_guest; // The match it's in, or on its way to, is one it joined

// Where the program this runs inside shows that a Session call did nothing (purr_run_say_refused); NULL for stderr
static void (*purr_run_refuses)(const char *why);

// Pausing a dev build's match, stepping it, and going back (purr/timeline.h): the match this machine
// runs is recorded as it runs, the worlds of its last ticks kept (any since it began made again by replaying). Paused,
// the match gets no time but a step's, or with other machines' players in it, goes on for them while the frames hold
// the tick shown; an earlier tick shows through this machine's views as they are, with nothing they send or ask for,
// nor its devices, reaching the match; and the match can go on from the tick shown. A recording (its ticks saved as a
// file beside the checkpoints) replays in the match's place. The embedded host has its own (embed.c).
static struct {
    purr_timeline *live;          // The match's ticks...
    const purr_session *recorded; // ...of this session's match, by this build
    const purr_game *game;
    bool paused, step;
    uint32_t shown; // The tick shown while paused
    // A recording replayed in the match's place: its ticks from its first, played at its rate or stepped through
    purr_timeline *replay;
    purr_timeline_about about;
    char replay_name[PURR_CHECKPOINT_NAME];
    uint32_t replay_shown;
    bool playing;
    double played;
    char coming[PURR_CHECKPOINT_NAME]; // On a page, a recording on its way from purr to be replayed
    char said[240];                    // What the last save or replay did, as the run says it
} purr_run_travel;
// --record-match <file>: the match kept in a file as it runs (purr/recording.h), in any build: the one this machine
// runs, and in a game that hides nothing from its players, the one it plays in on another machine. It records beside
// the timeline of pausing and going back, through one recorder of the session's (purr_run_record). Off without the flag.
static const char *purr_run_match_record_path;
static purr_recording_file *purr_run_match_recording;
static bool purr_run_match_reloaded; // Another build took over: its ticks go to another file, begun with its next frame
// --replay-match <file>: no window and no match: the recording's ticks run again with this build, each world checked
// against the hash the recording has of it, and the program ends saying what it found (purr_run_replay_match)
static const char *purr_run_match_replay_path;
// ...and shown, with --replay-player <n>, --replay-side <file> or a run's --frames or --script: still no window and no
// match, but the recording's ticks play through the game's views, a tick a frame at the match's rate, from that
// player's side (the recording's own without the flag), and what each tick sent goes to the game's local handlers as
// that player's machine would hear it. This machine's local state is its own, begun fresh: what the player's machine
// had that the match doesn't say (a camera the mouse turned, a menu left open) isn't in a recording
// (purr_run_replay_show).
static uint32_t purr_run_match_replay_player;
static bool purr_run_match_replay_shown;
// What the ticks a replay's frames came past sent, for the frame's local handlers (purr_run_travel_gather)
static purr_event_log purr_run_travel_events;
// This machine's player's side of the match --record-match keeps (purr/recording.h): what its local code read each
// frame, in a file of its own beside the recording's, `match.side` for `match.recording`. Written by every machine
// in a match, whether or not it can record the match itself (a client of a game that hides state can't).
static purr_side_file *purr_run_side_recording;
static purr_devices purr_run_side_devices; // What this frame's poll read, before the frame's code changed any of it
// --replay-side <file>: with a recording shown, the side of the player it's shown from: each of its frames is a frame
// of the run, as long as it was, showing the tick it showed, its devices the ones the game's local code reads. Without
// the flag, the file beside the recording is read where there is one.
static const char *purr_run_replay_side_path;
static purr_side *purr_run_replay_side;
static purr_side_frame purr_run_replay_side_frame, purr_run_replay_side_ahead; // This frame's, and the next
static bool purr_run_replay_side_more; // There is a next
static bool purr_run_replay_side_on;   // This frame is one of the side's
static const purr_timeline *purr_run_travel_heard_of;
static uint32_t purr_run_travel_heard_tick;
// The recordings in the checkpoints' folder, newest first, as last listed
static char purr_run_recording_names[PURR_RUN_CHECKPOINTS_LISTED][PURR_CHECKPOINT_NAME];
static uint32_t purr_run_recording_count;
static double purr_run_recordings_listed_at = -1.0;

// Pausing, stepping and going back (with the frame, below)
static inline const char *purr_run_travel_why(void);
static inline uint32_t purr_run_travel_first(void);
static inline uint32_t purr_run_travel_last(void);
static inline uint32_t purr_run_travel_shown(void);
static inline bool purr_run_travel_background(void);
static inline void purr_run_travel_pause(bool paused);
static inline void purr_run_travel_forward(void);
static inline void purr_run_travel_back(void);
static inline void purr_run_travel_show(uint32_t tick);
static inline void purr_run_travel_go_on(void);
static inline const void *purr_run_travel_world(void);
static inline void purr_run_travel_save(void);
static inline void purr_run_travel_replay(const char *name);
static inline void purr_run_travel_stop_replay(void);


// The network the program this runs inside supplies (purr/embed.h's purr_embed_network_supply), or NULL: it goes
// before one the game registered, as that program's is where its players are
static const purr_network *purr_run_supplied_network;
// Set only by the embedding program. A room name or packet cannot opt in.
static bool purr_run_supplied_consensus;
// ...and the room it joins next is one that program opens: its match has this machine's opening
static bool purr_run_supplied_opens;
// The port the Session.Open being served said, for a network that has ports (the supplied one)
static uint32_t purr_run_open_port = PURR_PORT_UNSAID;
// The port the last Open said and this machine couldn't take, so its match is in its room alone: 0 for none
static uint32_t purr_run_port_missed;
// ...and the code, for one whose matches are joined by a name the game can choose, which that program says of it. "" for none
static char purr_run_open_code[PURR_NETWORK_ADDRESS_BYTES];
static bool purr_run_supplied_codes;

// The network the match is opened and joined on, or NULL: its matches are in Purr's rooms.
static inline const purr_network *purr_run_registered(void)
{
    if (purr_run_supplied_network) return purr_run_supplied_network;
    return purr_run_game->network ? purr_run_game->network() : NULL;
}
static int purr_run_report_finish(const int code)
{
    const purr_jobs *jobs = purr_platform_jobs();
    const purr_float2 size = purr_platform_screen_size();
    const purr_profile_report_info info = {
        .title = purr_run_settings.title, .compiler = __clang_version__,
        .executable_sha256 = purr_run_report_executable[0] ? purr_run_report_executable : NULL,
        .layout_hash = purr_run_game->game->hash, .simulation = purr_game_simulation(purr_run_game->game),
        .total_frames = purr_run_report_frames, .warmup = purr_run_report_warmup,
        .player = purr_platform_player(), .players = purr_platform_players(), .threads = jobs ? jobs->threads : 1u,
        .width = (uint32_t)size.x, .height = (uint32_t)size.y, .scale_x = 1.0f, .scale_y = 1.0f,
#ifdef __OPTIMIZE__
        .optimized = true,
#endif
#if __has_feature(address_sanitizer) || __has_feature(undefined_behavior_sanitizer)
        .sanitized = true,
#endif
        .exit_code = code,
    };
    char *path = purr_platform_players_file(purr_run_report_path);
    FILE *file = fopen(path, "wb");
    bool ok = file && purr_profile_report_write(&purr_run_report, file, &info);
    if (file && fclose(file) != 0) ok = false;
    if (!ok) fprintf(stderr, "purr: couldn't write profile '%s'; choose a writable JSON path\n", path);
    else fprintf(stderr, "purr: profile written to %s\n", path);
    free(path);
    purr_profile_report_free(&purr_run_report);
    return !ok && code == 0 ? 1 : code;
}

static inline void purr_run_report_identity(void)
{
    purr_run_report_executable[0] = '\0';
    if (!purr_run_settings.argc || !purr_run_settings.argv[0]) return;
    FILE *file = fopen(purr_run_settings.argv[0], "rb");
    if (!file) return;
    purr_sha256 sha;
    purr_sha256_init(&sha);
    uint8_t bytes[16384];
    size_t n;
    while ((n = fread(bytes, 1, sizeof bytes, file)) != 0) purr_sha256_add(&sha, bytes, n);
    const bool ok = !ferror(file);
    fclose(file);
    if (!ok) return;
    uint8_t digest[32];
    purr_sha256_end(&sha, digest);
    for (uint32_t i = 0; i < 32u; i++) snprintf(purr_run_report_executable + 2u * i, 3, "%02x", (unsigned)digest[i]);
}

// This machine's input for one tick.
static inline void purr_run_sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    if (!purr_run_game->sample_input) return;
    purr_devices sampled = purr_run_devices;
    // While the frames show another tick and the match goes on (for other machines' players), this machine's player
    // lets go of everything, as nothing seen is the match as it is
    if (purr_run_travel_world()) memset(&sampled, 0, sizeof sampled);
    purr_run_game->sample_input(&sampled, purr_run_local, input);
    purr_devices_consume(&purr_run_devices);
    if (purr_run_game->input_taken) purr_run_game->input_taken(purr_run_local);
}

// What views were corrected by so far, for a page that measures the netcode
// (purr_run_netcode): the times a wrong guess was put right, and the times
// what they showed was replaced outright
static uint32_t purr_run_corrections;
static uint32_t purr_run_view_resets;

static inline void purr_run_correct_views(void *user, const purr_view_correction *correction)
{
    (void)user;
    if (correction->reset) purr_run_view_resets++;
    else purr_run_corrections++;
    if (purr_run_smoothing <= 0.0f && !correction->reset) return; // Aged only at the next frame, it would be drawn late by one
    if (purr_run_game->correct_views) purr_run_game->correct_views(purr_run_local, correction);
}

// The session's numbers for a page that asked for them (its `Purr.netcode`,
// purr_platform_netcode_wanted), once a frame, in this order: its state, whether
// this machine runs the server, the ping and what an answer takes in
// milliseconds, the ticks confirmed, run and the server's as it last said, the
// input delay in ticks, how long its inputs wait at the server in milliseconds,
// the ticks counted as late, run again, run at all and run ahead so far, the
// times the world was sent again, the times views were corrected and replaced,
// what the session's update and the whole frame's work took, in
// milliseconds, what the input delay goes by: what a rollback would cost
// now, the most one may take, and what rollbacks have cost an update of late,
// in milliseconds, and of the times the world was sent again, those that
// followed a confirmed tick coming out otherwise on this machine, where it
// has the whole world (purr_client_status.resyncs; the rest are its
// world_resends), and how many confirmed ticks go to a rollback. A value joins
// at the end, so a page that reads the first ones by their place keeps
// reading them.
static inline void purr_run_netcode(const purr_session_status *status, const uint64_t update_ns, const uint64_t work_ns)
{
    const purr_client_status *c = &status->client;
    const double values[] = {
        (double)c->state, status->server ? 1.0 : 0.0, (double)c->ping_ms, (double)c->answer_ms, (double)c->verified_tick,
        (double)c->predicted_tick, (double)c->server_tick, (double)c->delay_ticks, (double)c->early_ms, (double)c->late_ticks,
        (double)c->again_ticks, (double)c->run_ticks, (double)c->ahead_ticks, (double)c->resyncs + (double)c->world_resends,
        (double)purr_run_corrections, (double)purr_run_view_resets, (double)update_ns * 1e-6, (double)work_ns * 1e-6,
        (double)c->rollback_ms, (double)c->rollback_most_ms, (double)c->resim_ms, (double)c->resyncs,
        (double)c->rollback_pace,
    };
    purr_platform_netcode(values, (uint32_t)(sizeof values / sizeof values[0]));
}

static inline void purr_run_refresh_view_corrector(void)
{
    purr_session_set_view_corrector(purr_run_session,
                                   purr_run_game->correct_views ? purr_run_correct_views : NULL);
}

// Local commands waiting for transport capacity belong to the match whose
// views sent them. Explicit match changes discard them; migration keeps them.
// The channels a game's commands are in, to go through them: the default and
// the game's own, then the unordered ones as a channel of their own
static inline uint32_t purr_run_command_channel(const uint32_t index)
{
    return index < purr_game_command_channels(purr_run_game->game) ? index : PURR_COMMAND_UNORDERED;
}

static inline void purr_run_discard_commands(void)
{
    const purr_host_game *game = purr_run_game;
    if (!game->command || !game->command_sent) return;
    uint32_t size;
    for (uint32_t i = 0; i <= purr_game_command_channels(game->game); i++) {
        const uint32_t channel = purr_run_command_channel(i);
        while (game->command(purr_run_local, channel, &size)) game->command_sent(purr_run_local, channel);
    }
}

static inline double purr_run_clock(void *context)
{
    (void)context;
    return purr_run_now;
}

// `network`, to a match this machine joins, as far away as --latency, --jitter
// and --loss make it. A machine that runs the match's server adds nothing: the
// way to it is each player's who joined.
static inline purr_transport purr_run_conditioned(const purr_transport network)
{
    const purr_net_conditions c = purr_run_conditions;
    purr_transport out;
    if (!network.send || (c.latency <= 0.0 && c.jitter <= 0.0 && c.loss <= 0.0)) return network;
    // The same lost and late datagrams every run, and another player's others
    const uint64_t seed = 0x6E6574636F6E6400ull ^ purr_platform_player();
    return purr_net_conditioned(network, c, seed, purr_run_clock, NULL, &out) ? out : network;
}

// Starts, joins or leaves a match, as local code or the command line asked,
// and copies what it asked to.
// `start` is a purr_start, or NULL for Main.
static purr_hosting_client *purr_run_hosting;
static bool purr_run_hosting_joined;
static char purr_run_hosting_endpoint[PURR_NETWORK_ADDRESS_BYTES];

// Who the players are, where the program this runs inside finds out (purr/embed.h): by its authenticator (purr/gate.h),
// with the host's gate and a joiner's around the network of the match they're on, or by its network, whose peer's
// number is one account
typedef enum purr_run_knows { PURR_RUN_ANYONE, PURR_RUN_CHECKED, PURR_RUN_NETWORK } purr_run_knows;
static purr_run_knows purr_run_who;
static bool purr_run_proof_wanted; // The joiner's gate asked for a proof, and the program hasn't made one
static purr_gate *purr_run_host_gate, *purr_run_join_gate;

// A local proof uses the same program callbacks as a guest: of who opens a match, with no listener or room until it passes,
// and of who joins the one this machine runs with nobody on it (`joins`), which goes on meanwhile
static bool purr_run_initializing;
static struct {
    enum { OPEN_IDLE, OPEN_INITIAL, OPEN_READY, OPEN_PROVE, OPEN_CHECK, OPEN_SENT, OPEN_ACCEPTED } phase;
    purr_session_request request;
    double deadline;
    uint32_t id, size;
    uint8_t proof[PURR_PROOF_BYTES];
    bool joins;
    purr_disconnect_reason reason; // Of the `failure`
    char failure[PURR_MESSAGE_BYTES];
} purr_run_opening;

// A match with no host, in a Consensus room of PurrLay: the program's choice of how
// Session.Open() with no port, and Session.Join of a code, meet others. While a room opens, the match goes on as it was
static bool purr_run_consensus; // Consensus, not Player Hosted
// ...or meets nobody: a game for one player, and one whose matches are all a dedicated server's, which this machine joins
// and never opens
static enum { PURR_RUN_MEETS, PURR_RUN_SINGLE, PURR_RUN_SERVED } purr_run_mode;
static uint32_t purr_run_listens; // The UDP port this machine's match was last opened on: 0 where another program has it
static char purr_run_region[64]; // Where a room opens: "" for the region that answers first
static bool purr_run_registers; // The program registers a build the project doesn't know (purr/embed.h)
static enum { CONSENSUS_OUT, CONSENSUS_OPENING, CONSENSUS_IN } purr_run_consensus_room;
static bool purr_run_consensus_from_match; // Opened from a match of this machine, which goes on until the room has it
static purr_transport purr_run_consensus_network;
static purr_address purr_run_consensus_relay;
static char purr_run_consensus_failure[PURR_MESSAGE_BYTES]; // Said by the program once, where its developer reads

// A game started with --host opens its room before any match: Main's waits, and starts alone (purr_run_start_alone) only
// where the room didn't open. Played meanwhile, it would be gone as the room's own match began
static bool purr_run_room_first;
static double purr_run_room_waited, purr_run_room_seen; // How long, and purr_run_now as it was last added to
#define PURR_ROOM_FIRST_SECONDS 10.0 // The most it waits, besides for its build to be registered
static inline void purr_run_start_alone(void);

// Whether what Session asks next goes to a Consensus room: never on the game's own network or another program's
static inline bool purr_run_in_consensus(void)
{
    return purr_run_consensus && !purr_run_registered() && !purr_platform_players();
}

// Ticks a second of the matches this machine starts and of the rooms it opens: the program's, or else the game's
static inline uint32_t purr_run_rate(void)
{
    if (purr_run_settings.tick_rate > 0) return (uint32_t)purr_run_settings.tick_rate;
    return purr_run_game && purr_run_game->game->tick_rate ? purr_run_game->game->tick_rate : 60u;
}

// Why this game's matches can't be Consensus ones, or NULL
static inline const char *purr_run_consensus_refusal(void)
{
    if (purr_run_who == PURR_RUN_CHECKED)
        return "This game checks its players with an authenticator, and a Consensus match has no host to run it. Use Player "
               "Hosted, or a game server.";
    return purr_session_consensus_refusal(purr_run_game->game, purr_run_rate());
}

// Main's start, with nothing in it
static inline void purr_run_main_start(void *start)
{
    memset(start, 0, purr_run_game->game->start_size);
    memcpy(start, &(int32_t){-1}, sizeof(int32_t)); // A purr_start's scene is its first field
}

// How this machine joins a Consensus match under way: what its host said, or its game
static inline int32_t purr_run_late_join(void)
{
    return purr_run_settings.late_join ? purr_run_settings.late_join : purr_run_game->game->late_join;
}

// ...and how long it waits for one it hears nothing of
static inline uint32_t purr_run_timeout(void)
{
    return purr_run_settings.timeout ? purr_run_settings.timeout : purr_run_game->game->timeout;
}

// Asks for a room: `code`, or one of its own with NULL. Where `opens`, its match opens with what was held for it
static inline bool purr_run_consensus_begin(const char *code, const bool opens)
{
    const purr_game *game = purr_run_game->game;
    const uint8_t *opening = opens && purr_run_held_start && game->start_opening
                           ? (const uint8_t *)purr_run_kept_start + game->start_opening : NULL;
    uint32_t opening_bytes = 0;
    if (opening) memcpy(&opening_bytes, opening, sizeof opening_bytes);
    purr_consensus_room want = {.code = code, .opens = purr_run_room_asked, .players = purr_game_players(game),
                                .region = purr_run_region, .tick_rate = purr_run_rate(), .early = purr_game_hears_early(game),
                                .registers = purr_run_registers, .late_join = purr_run_late_join(), .timeout = purr_run_timeout(),
                                .opening = opening ? opening + 2u * sizeof opening_bytes : NULL, .opening_bytes = opening_bytes};
    memcpy(want.simulation, purr_game_simulation(game), 32);
    return purr_platform_consensus_begin(&want, &purr_run_consensus_network, &purr_run_consensus_relay);
}

static inline void purr_run_consensus_leave(void)
{
    if (purr_run_consensus_room == CONSENSUS_OUT) return;
    purr_run_consensus_room = CONSENSUS_OUT;
    purr_platform_consensus_close();
}

static inline void purr_run_cancel_open(void)
{
    if (purr_run_consensus_room == CONSENSUS_OPENING) purr_run_consensus_leave();
    if (purr_run_opening.phase == OPEN_PROVE) purr_run_proof_wanted = false;
    if (purr_run_opening.phase || purr_run_opening.failure[0]) memset(&purr_run_opening, 0, sizeof purr_run_opening);
}

static inline void purr_run_deny_as(const purr_disconnect_reason reason, const char *why)
{
    const bool joins = purr_run_opening.joins;
    purr_run_start_alone(); // First, as a start forgets what was denied before it
    purr_run_cancel_open();
    purr_run_opening.joins = joins;
    purr_run_opening.reason = reason;
    snprintf(purr_run_opening.failure, sizeof purr_run_opening.failure, "%s", why && *why ? why : purr_disconnect_sentence(reason));
    purr_session_open_denied(purr_run_session, reason, purr_run_opening.failure);
}

static inline void purr_run_deny_open(const char *why)
{
    purr_run_deny_as(PURR_DISCONNECT_DENIED, why);
}

// The network of the match this machine runs can't open it as it was asked to, as where another match has its code: the
// match goes on closed to others, and the open failed
static inline void purr_run_unopen(const char *why)
{
    char message[PURR_MESSAGE_BYTES]; // `why` may be the network's, which goes
    snprintf(message, sizeof message, "%s", why && *why ? why : purr_disconnect_sentence(PURR_DISCONNECT_DENIED));
    purr_session_unopen(purr_run_session, message);
    purr_network_match_leave(&purr_run_network);
    purr_run_deny_open(message);
}

static inline void purr_run_consensus_deny(const char *why)
{
    snprintf(purr_run_consensus_failure, sizeof purr_run_consensus_failure, "%s", why);
    char message[PURR_MESSAGE_BYTES]; // `why` may be the room's, which goes
    snprintf(message, sizeof message, "%s", why);
    purr_run_deny_open(message);
}

// The room this machine opens, joins or is in, once a frame before the session's update
static inline void purr_run_consensus_update(void)
{
    // Nothing opens any more, as where a network was supplied meanwhile
    if (purr_run_consensus_room == CONSENSUS_OUT && purr_run_opening.phase == OPEN_IDLE) purr_run_start_alone();
    if (purr_run_consensus_room == CONSENSUS_OUT) return;
    purr_session *s = purr_run_session;
    const purr_consensus_state state = purr_platform_consensus_state();
    if (purr_run_consensus_room == CONSENSUS_OPENING) {
        const purr_session_status status = purr_session_status_of(s);
        if (purr_run_consensus_from_match ? !status.server : status.client.state != PURR_SESSION_OFFLINE)
            purr_run_consensus_leave(); // The match it was opened from ended, or another began
        else if (state == PURR_CONSENSUS_FAILED) purr_run_consensus_deny(purr_platform_consensus_why());
        else if (state == PURR_CONSENSUS_ADMITTED) { // A match of the room's own, from its first tick
            purr_run_room_first = false;
            purr_run_consensus_room = CONSENSUS_IN;
            purr_run_discard_commands();
            // Whoever opened it says what its match opens with; where another had (--room), that one did
            if (!purr_run_held_start) purr_run_main_start(purr_run_kept_start);
            purr_session_join_consensus(s, purr_run_consensus_network, purr_run_consensus_relay,
                                        purr_platform_consensus_opened() ? purr_run_kept_start : NULL, purr_run_now);
        } else if (purr_run_room_first) {
            // A frame that took long (a scene loading) counts little: the room had no turn in it
            const double passed = purr_run_now - purr_run_room_seen;
            purr_run_room_seen = purr_run_now;
            if (state != PURR_CONSENSUS_UNREGISTERED) purr_run_room_waited += passed < 0.25 ? passed : 0.25;
            if (purr_run_room_waited > PURR_ROOM_FIRST_SECONDS)
                purr_run_consensus_deny("The room took too long to open, so this match is played alone. Check the internet "
                                        "connection, then call Session.Open() or start the game again.");
        }
    } else if (state == PURR_CONSENSUS_FAILED && !purr_session_room_over(s)) {
        char why[PURR_MESSAGE_BYTES];
        snprintf(why, sizeof why, "%s", purr_platform_consensus_why());
        purr_run_consensus_leave();
        purr_session_fail_message(s, PURR_DISCONNECT_FAILED, why);
    }
}

// ...and after it: what the match said this frame goes, or the room does with a match that ended. A room of another
// program's network (purr/embed.h) and the goodbye of one just left go on here too.
static inline void purr_run_consensus_sent(void)
{
    if (purr_run_consensus_room == CONSENSUS_IN) {
        const purr_session_status status = purr_session_status_of(purr_run_session);
        const bool offline = status.client.state == PURR_SESSION_OFFLINE;
        if (offline && !status.server && status.client.reason == PURR_DISCONNECT_ENDED) purr_platform_consensus_ended();
        if (status.server || offline) purr_run_consensus_leave();
    }
    purr_platform_consensus_flush();
}

static inline purr_transport purr_run_around(void *user, const purr_transport network, const bool hosts, const purr_address server)
{
    (void)user;
    if (purr_hosting_client_of(network)) return network; // A dedicated server's match: its admission went through one
    purr_gate **gate = hosts ? &purr_run_host_gate : &purr_run_join_gate;
    purr_gate_destroy(*gate);
    *gate = purr_gate_create(network, hosts, server, purr_run_now);
    if (!hosts) purr_run_proof_wanted = false;
    return *gate ? purr_gate_transport(*gate) : network;
}

static inline purr_identity purr_run_identity(void *user, const uint32_t transport, const purr_address peer, uint8_t identity[32])
{
    (void)user;
    if (purr_run_who == PURR_RUN_NETWORK && peer.kind == PURR_ADDRESS_NETWORK) {
        static const char of[] = "network peer"; // No account's: those are digests
        memcpy(identity, of, sizeof of);
        for (uint32_t i = 0; i < 4; i++) identity[28 + i] = (uint8_t)(peer.host >> (8u * i));
        return PURR_IDENTITY_KNOWN;
    }
    if (purr_run_who != PURR_RUN_CHECKED) return PURR_IDENTITY_KNOWN;
    return purr_run_host_gate ? purr_gate_identity(purr_run_host_gate, transport, peer, identity) : PURR_IDENTITY_DENIED;
}

// The dedicated server's match goes, for another, a failure that says its own Disconnected, or a leave said before
static inline void purr_run_hosting_leave(void)
{
    if (!purr_run_hosting) return;
    purr_session_leave_for_another(purr_run_session);
    purr_hosting_client_destroy(purr_run_hosting);
    purr_run_hosting = NULL;
    purr_run_hosting_joined = false;
}

// UDP to reach `server` by. A server on this machine (127.x.x.x) is reached from this machine alone: no port opens
// to the network
static inline bool purr_run_udp_to(const purr_address server, purr_transport *out)
{
    return server.host >> 24 == 127u ? purr_platform_udp_open_local(0, out) : purr_platform_udp_open(0, out);
}

// How many bytes of what the player typed a message shows: all of it, or up to `most`, between two letters
static inline int purr_run_shown(const char *typed, const int most)
{
    int n = 0;
    while (n < most && typed[n]) n++;
    while (n && ((unsigned char)typed[n] & 0xC0u) == 0x80u) n--;
    return n;
}

// The server at `address`, on `port` where that says none, and a network to reach it by. Where there's none, false and `why`,
// in words to show the player
static inline bool purr_run_reach(const char *address, const uint32_t port, purr_transport *network, purr_address *server,
                                  char why[PURR_MESSAGE_BYTES])
{
    const uint16_t said = port <= 65535u ? (uint16_t)port : 0u;
    const bool players = purr_platform_players() != 0u;
    const int shown = purr_run_shown(address, 180);
#if defined(__wasi__)
    if (!players) { // The web has no UDP, whatever the address
        snprintf(why, PURR_MESSAGE_BYTES, "A game in a browser can't join by address. Join with a room's code.");
        return false;
    }
#endif
    if (!said && !strchr(address, ':')) {
        snprintf(why, PURR_MESSAGE_BYTES, "%u is no port. Give one from 1 to 65535.", (unsigned)port);
    } else if (!(players ? purr_platform_players_connect(address, said, network, server)
                         : purr_platform_resolve(address, said, server) && server->port)) {
        snprintf(why, PURR_MESSAGE_BYTES, "Can't find %.*s. Check the address.", shown, address);
    } else if (players || purr_run_udp_to(*server, network)) {
        return true;
    } else {
        snprintf(why, PURR_MESSAGE_BYTES, "This machine couldn't open a connection to %.*s. Try again.", shown, address);
    }
    return false;
}

// A join that failed before anything was sent, and why. The match it was asked in goes with no Left: this says Disconnected
static inline void purr_run_join_failed(const char why[PURR_MESSAGE_BYTES])
{
    fprintf(stderr, "purr: %s\n", why);
    purr_session_fail_message(purr_run_session, PURR_DISCONNECT_FAILED, why);
}

static inline bool purr_run_hosted_request(const purr_session_request *request)
{
    const char *slash = strrchr(request->text, '/');
    // A game whose matches are a dedicated server's asks it for one (as /0 does) with its address alone
    const bool any = !slash && purr_run_mode == PURR_RUN_SERVED;
    if (!any && (!slash || slash == request->text || !slash[1])) return false;
    uint64_t match = 0;
    for (const char *p = any ? "" : slash + 1; *p; p++) {
        if (*p < '0' || *p > '9' || match > UINT64_C(0x0000ffffffffffff) / 10u) return false;
        match = match * 10u + (unsigned)(*p - '0');
        if (match > UINT64_C(0x0000ffffffffffff)) return false;
    }
    const size_t n = any ? strlen(request->text) : (size_t)(slash - request->text);
    if (!n || n >= sizeof purr_run_hosting_endpoint) return false;
    memcpy(purr_run_hosting_endpoint, request->text, n);
    purr_run_hosting_endpoint[n] = 0;
    purr_transport transport = {0};
    purr_address server;
    const bool room = request->kind == PURR_REQUEST_JOIN;
    char why[PURR_MESSAGE_BYTES];
    snprintf(why, sizeof why, "Couldn't join %.*s. Try again.", purr_run_shown(purr_run_hosting_endpoint, 180), purr_run_hosting_endpoint);
    const bool opened = room ? purr_platform_room_join(purr_run_hosting_endpoint, &transport, &server)
                            : purr_run_reach(purr_run_hosting_endpoint, request->port, &transport, &server, why);
    if (opened) transport = purr_run_around(NULL, purr_run_conditioned(transport), false, server);
    purr_session_leave_for_another(purr_run_session);
    const uint64_t nonce = purr_platform_entropy();
    purr_hosting_client_desc d = {.transport = transport, .server = opened ? server : (purr_address){0},
        .match = match, .nonce = nonce, .secure = room};
    memcpy(d.simulation, purr_game_simulation(purr_run_game->game), 32);
    purr_run_hosting = opened ? purr_hosting_client_create(&d, purr_run_now) : NULL;
    if (!purr_run_hosting) {
        if (opened) transport.close(transport.self);
        purr_run_join_failed(why);
    }
    return true;
}

// Holds the start `start` (purr_run_holds): purr_run_release_start starts it
static inline void purr_run_hold(const void *start)
{
    purr_run_held = true;
    purr_run_held_port = 0u;
    purr_run_held_room = false;
    purr_run_held_open = (purr_session_request){0};
    purr_run_held_start = start != NULL;
    if (start) memcpy(purr_run_kept_start, start, purr_run_game->game->start_size);
}

// Whether `request` is a start that waits for what's asked with it, as one the other program gives an opening does
static inline bool purr_run_holds_start(const void *start)
{
    return purr_run_gathering || (purr_run_holds && purr_run_holds(start));
}

static inline bool purr_run_opens_room(const purr_session_request *open);
static inline void purr_run_open_first(const purr_session_request *open);

// Whose words the host says things in (purr/refusal.h)
static inline purr_front purr_run_front(void)
{
    return purr_run_game && purr_run_game->embed ? (purr_front)purr_run_game->embed->front : PURR_FRONT_PURR;
}

// Why this machine can't do what only the machine that runs a match can: PURR_REFUSED_NOT where it runs one
static inline purr_refusal purr_run_not_host(void)
{
    const purr_session_status status = purr_session_status_of(purr_run_session);
    if (status.server) return PURR_REFUSED_NOT;
    if (status.client.state == PURR_SESSION_OFFLINE) return PURR_REFUSED_NO_MATCH;
    return purr_run_consensus_room == CONSENSUS_IN || (purr_run_supplied_consensus && purr_run_network.on) ? PURR_REFUSED_CONSENSUS
                                                                                                          : PURR_REFUSED_GUEST;
}

// Why the player `request` names can't be kicked or banned here: PURR_REFUSED_NOT where only the match can say
static inline purr_refusal purr_run_not_theirs(const purr_session_request *request)
{
    const purr_refusal why = purr_run_not_host();
    if (why) return why;
    if (!purr_session_server(purr_run_session)) return PURR_REFUSED_SHARDS;
    if (request->player.id == 0u) return PURR_REFUSED_NOBODY;
    return request->kind != PURR_REQUEST_UNBAN && request->player.id == purr_session_status_of(purr_run_session).client.player.id
               ? PURR_REFUSED_OWN : PURR_REFUSED_NOT;
}

// Why the program's hosting mode has no `request`: PURR_REFUSED_NOT where it has. A network of the game's or the program's
// says itself who hosts its matches
static inline purr_refusal purr_run_mode_refuses(const uint32_t request)
{
    if (purr_run_mode == PURR_RUN_MEETS || purr_run_registered()) return PURR_REFUSED_NOT;
    if (request == PURR_REQUEST_OPEN) return purr_run_mode == PURR_RUN_SINGLE ? PURR_REFUSED_SINGLE : PURR_REFUSED_SERVED;
    const bool joins = request == PURR_REQUEST_JOIN || request == PURR_REQUEST_CONNECT;
    return joins && purr_run_mode == PURR_RUN_SINGLE ? PURR_REFUSED_SINGLE : PURR_REFUSED_NOT;
}

// Whether `request` joins the match this machine runs with nobody playing on it: by its room's code, or by this machine's
// own address and the port it's open on
static inline bool purr_run_joins_own(const purr_session_request *request)
{
    if (!purr_session_watches(purr_run_session) || !purr_session_status_of(purr_run_session).open) return false;
    if (request->kind == PURR_REQUEST_JOIN) {
        const char *a = request->text, *b = purr_run_room;
        while (*a && (*a >= 'a' && *a <= 'z' ? *a - 'a' + 'A' : *a) == (*b >= 'a' && *b <= 'z' ? *b - 'a' + 'A' : *b)) a++, b++;
        return a != request->text && !*a && !*b;
    }
    purr_address server;
    return request->kind == PURR_REQUEST_CONNECT && !purr_run_registered() && request->port && request->port <= 65535u
        && purr_platform_resolve(request->text, (uint16_t)request->port, &server) && server.host >> 24 == 127u
        && server.port == purr_run_listens;
}

static inline bool purr_run_opens_room(const purr_session_request *open);

static inline void purr_run_say_refused(char text[PURR_REFUSAL_BYTES], purr_refusal why, const purr_session_request *request);

// Whether `code` can be what a match on the program's network is joined by, as Session.room says that: any text up to
// that long, as it's written. What makes a name is that network's to know
static inline bool purr_run_network_code(const char *code)
{
    size_t length = 0;
    while (code[length] >= 0x20 && code[length] <= 0x7E) length++;
    return !code[length] && length < PURR_NETWORK_ADDRESS_BYTES;
}

// The code `open` is of a room with, as rooms have it, into its text. A room this machine opens or has opened already
// keeps the code it has; one with none (another room had it, or the relay was lost) is asked for again.
static inline purr_refusal purr_run_open_asks(purr_session_request *open)
{
    if (!open->text[0]) return PURR_REFUSED_NOT;
    const bool own = purr_run_registered() != NULL;
    if (own && !(purr_run_supplied_network && purr_run_supplied_codes)) return PURR_REFUSED_NETWORK_ROOMS;
    char code[PURR_NETWORK_ADDRESS_BYTES], room[PURR_NETWORK_ADDRESS_BYTES] = "";
    if (own) {
        if (!purr_run_network_code(open->text)) return PURR_REFUSED_NETWORK_CODE;
        snprintf(code, sizeof code, "%s", open->text);
    } else if (!purr_platform_room_read(open->text, code)) return PURR_REFUSED_ROOM_CODE;
    snprintf(open->text, sizeof open->text, "%s", code);
    const purr_session_status s = purr_session_status_of(purr_run_session);
    const char *has = NULL;
    if (purr_platform_players()) return PURR_REFUSED_NOT; // Its rooms are made up, and so are their codes
    if (purr_run_held) has = purr_run_held_open.kind == PURR_REQUEST_OPEN && purr_run_held_open.text[0] ? purr_run_held_open.text : NULL;
    else if (purr_run_opening.phase != OPEN_IDLE && !purr_run_opening.joins) has = purr_run_opening.request.text;
    else if (own) {
        if (s.server && purr_run_network.on) { // (What the network says it's joined by, once it's there)
            purr_network_match_address(&purr_run_network, room);
            has = room[0] ? room : purr_run_open_code;
        }
    } else if (purr_run_consensus_room == CONSENSUS_OPENING || purr_run_room_first) has = purr_run_room_asked;
    else if (s.server && !purr_platform_room_why()[0]) {
        purr_platform_room_code(room, sizeof room); // (Of a closed match too: it opens again where it was)
        has = room[0] ? room : s.open ? purr_run_room_asked : NULL;
    }
    if (!has || strcmp(has, code) == 0) return PURR_REFUSED_NOT;
    snprintf(purr_run_room_kept, sizeof purr_run_room_kept, "%s", has);
    return PURR_REFUSED_OTHER_ROOM;
}

// Does `request`, or says why it does nothing. What comes of a join, a connect, a start or an open on its way is the
// session's Connected and Disconnected to say, and no refusal.
static inline purr_refusal purr_run_try_request(const purr_session_request *request, const void *start)
{
    if (request->kind == PURR_REQUEST_OPEN && request->port > 65535u) return PURR_REFUSED_PORT;
    const purr_refusal mode = purr_run_mode_refuses(request->kind);
    if (mode) return mode;
    purr_session_request opens;
    if (request->kind == PURR_REQUEST_OPEN) {
        opens = *request;
        const purr_refusal code = purr_run_open_asks(&opens);
        if (code) return code;
        request = &opens;
    }
    if (!purr_run_releasing && (request->kind == PURR_REQUEST_START || request->kind == PURR_REQUEST_JOIN
                                || request->kind == PURR_REQUEST_CONNECT || request->kind == PURR_REQUEST_LEAVE)) purr_run_moves++;
    if (purr_run_joins_own(request)) { // The match goes on, with its player in it
        const char *message;
        if (purr_run_who != PURR_RUN_CHECKED)
            return purr_session_play_here(purr_run_session, &message) ? PURR_REFUSED_FULL : PURR_REFUSED_NOT;
        if (purr_run_opening.phase == OPEN_IDLE) { // Once it's known who they are (purr_run_gates)
            purr_run_cancel_open();
            purr_run_opening.joins = purr_run_proof_wanted = true;
            purr_run_opening.phase = OPEN_PROVE;
            purr_run_opening.deadline = purr_run_heard_now + PURR_GATE_SECONDS;
        }
        return PURR_REFUSED_NOT;
    }
    // A room on its way, or a start that waits: a close or an end calls it off, with no match to be the host of
    const bool on_its_way = purr_run_room_first || purr_run_held || purr_run_opening.phase != OPEN_IDLE
                         || purr_run_consensus_room == CONSENSUS_OPENING;
    if (purr_run_room_first && !purr_run_releasing) {
        // A start that waits for its room: what starts, joins or leaves a match goes in its place, and what needs the
        // match has it
        switch (request->kind) {
        case PURR_REQUEST_START:
        case PURR_REQUEST_JOIN:
        case PURR_REQUEST_CONNECT:
        case PURR_REQUEST_LEAVE:
        case PURR_REQUEST_END:
            purr_run_room_first = false;
            break;
        case PURR_REQUEST_CLOSE:
            purr_run_start_alone();
            break;
        case PURR_REQUEST_OPEN:
            if (request->port != PURR_PORT_UNSAID) purr_run_start_alone();
            break;
        default:
            break;
        }
    }
    // (A match closed to others still takes this machine's own player)
    if (request->kind == PURR_REQUEST_START || (request->kind == PURR_REQUEST_CLOSE && !purr_run_opening.joins) ||
        request->kind == PURR_REQUEST_JOIN || request->kind == PURR_REQUEST_CONNECT ||
        request->kind == PURR_REQUEST_LEAVE || request->kind == PURR_REQUEST_END) purr_run_cancel_open();
    if (purr_run_held && !purr_run_releasing) {
        // A start held: an open waits for it, and what starts, joins or leaves a match goes in its place
        switch (request->kind) {
        case PURR_REQUEST_OPEN:
            if (purr_run_held_open.kind == PURR_REQUEST_JOIN)
                return purr_run_supplied_consensus ? PURR_REFUSED_ROOMS : PURR_REFUSED_IN_MATCH;
            if (!opens.text[0]) memcpy(opens.text, purr_run_held_open.text, sizeof opens.text); // It has its code
            purr_run_held_open = opens;
            return PURR_REFUSED_NOT;
        case PURR_REQUEST_CLOSE:
            if (purr_run_held_open.kind == PURR_REQUEST_JOIN) break; // Of the match it leaves
            purr_run_held_open = (purr_session_request){0};
            if (purr_run_held_room) purr_run_held = false; // Nothing is left of it
            return PURR_REFUSED_NOT;
        case PURR_REQUEST_START:
        case PURR_REQUEST_JOIN:
        case PURR_REQUEST_CONNECT:
        case PURR_REQUEST_LEAVE:
        case PURR_REQUEST_END:
            purr_run_held = false;
            purr_run_held_open = (purr_session_request){0};
            break;
        default:
            break;
        }
    }
    if (request->kind == PURR_REQUEST_START && !purr_run_releasing && purr_run_holds_start(start)) {
        purr_run_hold(start); // Started as the program that holds it lets it (purr_run_release_start)
        purr_run_held_port = request->port;
        purr_run_guest = false;
        return PURR_REFUSED_NOT;
    }
    if (request->kind == PURR_REQUEST_JOIN && !purr_run_releasing && purr_run_supplied_consensus && purr_run_supplied_opens
        && purr_run_holds && purr_run_holds(NULL)) {
        purr_run_hold(NULL); // The room that program opens has a match with the opening a start of its own would
        purr_run_held_open = *request;
        return PURR_REFUSED_NOT;
    }
    if (request->kind == PURR_REQUEST_JOIN && !purr_run_releasing && purr_run_in_consensus() && purr_run_holds && purr_run_holds(NULL)
        && purr_platform_consensus_pass(request->text)) {
        // Whoever comes first with a pass opens its match: from where this machine is, as Session.Open would
        purr_run_hold(NULL);
        purr_run_held_room = true;
        purr_run_held_open = *request;
        return PURR_REFUSED_NOT;
    }
    if (!purr_run_releasing && !purr_run_room_first && purr_run_consensus_room != CONSENSUS_OPENING && purr_run_opens_room(request)
        && !purr_session_status_of(purr_run_session).open && purr_run_holds && purr_run_holds(NULL)
        && (purr_session_status_of(purr_run_session).server || purr_session_status_of(purr_run_session).client.state == PURR_SESSION_OFFLINE)) {
        // A room's match is a new one, which the other program gives its opening as it does a start's
        purr_run_hold(NULL);
        purr_run_held_room = true;
        purr_run_held_open = *request;
        return PURR_REFUSED_NOT;
    }
    purr_session *s = purr_run_session;
    purr_transport network;
    purr_address server;
    // Open with no port said: Purr's own UDP is on PURR_DEFAULT_PORT (a supplied network is told none, below)
    const uint32_t said = request->kind == PURR_REQUEST_OPEN && request->port == PURR_PORT_UNSAID ? PURR_DEFAULT_PORT
                                                                                                  : request->port;
    const uint16_t port = said <= 65535u ? (uint16_t)said : 0u;
    const purr_network *own = purr_run_registered();
    if (request->kind == PURR_REQUEST_LEAVE) purr_session_leave(s); // Said: it left, where a dedicated server's match goes next
    if (request->kind == PURR_REQUEST_START || request->kind == PURR_REQUEST_JOIN
        || request->kind == PURR_REQUEST_CONNECT || request->kind == PURR_REQUEST_LEAVE) {
        purr_run_room[0] = purr_run_room_region[0] = '\0'; // The embed can ask before the next frame publishes the new match's address.
        purr_run_hosting_leave();
    }
    if (request->kind == PURR_REQUEST_JOIN || request->kind == PURR_REQUEST_CONNECT) purr_run_joined = *request;
    if (request->kind == PURR_REQUEST_START || request->kind == PURR_REQUEST_JOIN || request->kind == PURR_REQUEST_CONNECT)
        purr_run_guest = request->kind != PURR_REQUEST_START;
    if ((!own || request->kind == PURR_REQUEST_CONNECT) && !purr_platform_players()
        && (request->kind == PURR_REQUEST_JOIN || request->kind == PURR_REQUEST_CONNECT)
        && purr_run_hosted_request(request)) {
        purr_run_discard_commands();
        purr_network_match_leave(&purr_run_network);
        return PURR_REFUSED_NOT;
    }
    switch (request->kind) {
    case PURR_REQUEST_START:
        purr_run_discard_commands();
        purr_network_match_leave(&purr_run_network);
        purr_session_play(s, request->port != PURR_START_UNPLAYED);
        purr_session_start(s, start, purr_run_now);
        break;
    case PURR_REQUEST_OPEN:
        // Players join on a UDP port (not on the web), and in a room. A match
        // opened before opens again where it was.
        if (!purr_session_status_of(s).server) {
            // A room's match is a new one: it takes none to open it from
            if (purr_session_status_of(s).client.state != PURR_SESSION_OFFLINE) return PURR_REFUSED_IN_MATCH;
            if (own && purr_run_supplied_consensus) return PURR_REFUSED_ROOMS;
            if (purr_run_game->main_is_local) {
                if (!purr_run_opens_room(request)) {
                    purr_run_deny_open("This machine is in no match others could join. Call Session.Start() first.");
                    break;
                }
            } else if (purr_run_opens_room(request)) {
                if (!purr_run_room_first) {
                    purr_run_guest = false;
                    purr_run_held_start = false; // Main's
                    purr_run_open_first(request);
                    break;
                }
            } else { // One it starts, open as it is
                (void)purr_run_try_request(&(purr_session_request){.kind = PURR_REQUEST_START}, NULL); // The next line has what came of it
                if (purr_run_held || purr_session_status_of(s).server) return purr_run_try_request(request, NULL);
                break;
            }
        }
        // (A machine nobody plays on has no player to check)
        if (purr_run_initializing || (purr_run_who == PURR_RUN_CHECKED && !purr_session_watches(s)
                                      && !(request->port == PURR_PORT_UNSAID && purr_run_in_consensus()) && !purr_session_status_of(s).open &&
                                      purr_run_opening.phase != OPEN_ACCEPTED)) {
            if (purr_run_opening.phase == OPEN_IDLE) {
                purr_run_cancel_open();
                purr_run_opening.request = *request;
                purr_run_opening.phase = purr_run_initializing ? OPEN_INITIAL : OPEN_READY;
                purr_run_opening.deadline = purr_run_heard_now + PURR_GATE_SECONDS;
            }
            break;
        }
        // Without a port, a match with no host: a port said is this machine's, whose match others join as it is
        if (request->port == PURR_PORT_UNSAID && !purr_session_status_of(s).open && purr_run_in_consensus()) {
            if (purr_run_consensus_room == CONSENSUS_OPENING) break;
            purr_run_consensus_leave(); // One left for the match this machine runs now
            const char *refusal = purr_run_consensus_refusal();
            snprintf(purr_run_room_asked, sizeof purr_run_room_asked, "%s", request->text);
            if (!refusal && !purr_run_consensus_begin(NULL, true)) refusal = "Not enough memory to open a room.";
            if (refusal) purr_run_consensus_deny(refusal);
            else {
                purr_run_opening.failure[0] = '\0';
                purr_run_consensus_room = CONSENSUS_OPENING;
                purr_run_consensus_from_match = purr_session_status_of(s).server;
            }
            break;
        }
        // Another code for a match whose room has none
        if (request->text[0] && !own && purr_platform_room_host_again(request->text))
            snprintf(purr_run_room_asked, sizeof purr_run_room_asked, "%s", request->text);
        if (purr_session_open(s, (purr_transport){0})) break;
        // On the game's own network, where it registered one, and on nothing else: no port, and no room
        if (own) {
            purr_run_open_port = request->port;
            purr_run_port_missed = 0u;
            snprintf(purr_run_open_code, sizeof purr_run_open_code, "%s", request->text);
            if (!purr_network_match_host(&purr_run_network, own, &network)) return PURR_REFUSED_NETWORK;
            purr_run_opening.failure[0] = '\0'; // What was denied before it
            purr_session_open(s, network);
            break;
        }
        // In a run of several players, the network is made up (purr_platform_players)
        if (!(purr_platform_players() ? purr_platform_players_open(port, &network)
                                      : purr_platform_host_open(request->text[0] ? request->text : NULL, port, &network)))
            return PURR_REFUSED_PORT_TAKEN;
        purr_run_port_missed = 0u;
        if (request->port != PURR_PORT_UNSAID && !purr_platform_players() && purr_platform_host_port_taken()) {
            purr_run_port_missed = port;
            char text[PURR_REFUSAL_BYTES]; // It's open all the same: whoever joins by its code never needs the port
            purr_run_say_refused(text, PURR_REFUSED_PORT_ONLY, request);
        }
        snprintf(purr_run_room_asked, sizeof purr_run_room_asked, "%s", request->text);
        purr_run_listens = purr_platform_players() || !purr_platform_host_port_taken() ? port : 0u;
        purr_session_open(s, network);
        break;
    case PURR_REQUEST_CLOSE: {
        const purr_refusal why = purr_run_not_host();
        if (why) return on_its_way ? PURR_REFUSED_NOT : why;
        purr_session_close(s);
        break;
    }
    case PURR_REQUEST_KICK:
    case PURR_REQUEST_KICK_ALL:
    case PURR_REQUEST_BAN:
    case PURR_REQUEST_UNBAN: {
        const bool all = request->kind == PURR_REQUEST_KICK_ALL;
        const purr_refusal why = all ? purr_run_not_host() : purr_run_not_theirs(request);
        if (why) return why;
        if (all) purr_session_kick_all(s, request->text);
        else if (request->kind == PURR_REQUEST_KICK && !purr_session_kick(s, request->player, request->text)) return PURR_REFUSED_ABSENT;
        else if (request->kind == PURR_REQUEST_BAN && !purr_session_ban(s, request->player, request->text)) return PURR_REFUSED_UNKNOWN;
        else if (request->kind == PURR_REQUEST_UNBAN && !purr_session_unban(s, request->player)) return PURR_REFUSED_NOT_BANNED;
        break;
    }
    case PURR_REQUEST_QUIT:
        // After this frame (purr_run_close). Another program's frame: that program decides
        purr_run_quit = true;
        if (!purr_run_embedded) purr_platform_quit();
        break;
    case PURR_REQUEST_JOIN:
        purr_run_discard_commands();
        purr_network_match_leave(&purr_run_network);
        if (purr_run_in_consensus()) {
            const char *refusal = purr_run_consensus_refusal();
            const bool opens = purr_run_releasing && purr_run_held_start; // With a pass, where it's the first there
            // The relay hears this machine left the room it's in before it's asked for the next
            if (!refusal) purr_session_leave_for_another(s);
            if (!refusal && !purr_run_consensus_begin(request->text, opens)) refusal = "Not enough memory to join a room.";
            if (refusal) {
                purr_session_fail_message(s, PURR_DISCONNECT_FAILED, refusal);
                break;
            }
            purr_run_consensus_room = CONSENSUS_IN;
            purr_session_name_server(s, request->text);
            purr_session_join_consensus(s, purr_run_consensus_network, purr_run_consensus_relay, opens ? purr_run_kept_start : NULL,
                                        purr_run_now);
            break;
        }
        if (!(own ? purr_network_match_join(&purr_run_network, own, request->text, &network, &server)
              : purr_platform_players() ? purr_platform_players_join(request->text, &network, &server)
                                        : purr_platform_room_join(request->text, &network, &server))) {
            char why[PURR_MESSAGE_BYTES];
            if (own) snprintf(why, sizeof why, "The game's network couldn't join %.*s.", purr_run_shown(request->text, 180), request->text);
            else snprintf(why, sizeof why, "Couldn't join the room %.*s. Check the code and try again.", purr_run_shown(request->text, 32), request->text);
            purr_run_join_failed(why);
            break;
        }
        if (own) purr_session_name_server(s, request->text); // The other program's address, as the player gave it
        if (own && purr_run_supplied_consensus) {
            const bool opens = purr_run_supplied_opens && purr_run_releasing && purr_run_held_start;
            purr_run_supplied_opens = false;
            purr_session_join_consensus(s, network, server, opens ? purr_run_kept_start : NULL, purr_run_now);
            if (opens) purr_session_send_opening(s);
        } else purr_session_join(s, purr_run_conditioned(network), server, purr_run_now);
        break;
    case PURR_REQUEST_CONNECT:
        purr_run_discard_commands();
        purr_network_match_leave(&purr_run_network);
        {
            char why[PURR_MESSAGE_BYTES];
            if (!purr_run_reach(request->text, request->port, &network, &server, why)) {
                purr_run_join_failed(why);
                break;
            }
            char named[PURR_SERVER_NAME_BYTES]; // The name the player gave, where it was one ("localhost:7777")
            if (strchr(request->text, ':')) snprintf(named, sizeof named, "%s", request->text);
            else snprintf(named, sizeof named, "%s:%u", request->text, (unsigned)port);
            purr_session_name_server(s, named);
        }
        purr_session_join(s, purr_run_conditioned(network), server, purr_run_now);
        break;
    case PURR_REQUEST_LEAVE:
        purr_run_discard_commands();
        purr_session_leave(s);
        purr_network_match_leave(&purr_run_network);
        break;
    case PURR_REQUEST_END: {
        const purr_refusal why = purr_run_not_host();
        if (why && !on_its_way) return why;
        purr_run_moves++;
        if (why) return PURR_REFUSED_NOT;
        purr_run_discard_commands();
        purr_session_end(s);
        purr_network_match_leave(&purr_run_network);
        break;
    }
    case PURR_REQUEST_COPY: // The clipboard is the program's this runs inside: a run by itself has none
        break;
    case PURR_REQUEST_WATCH:
        purr_session_watch(s, &request->area);
        break;
    case PURR_REQUEST_UNWATCH:
        purr_session_watch(s, NULL);
        break;
    default:
        break;
    }
    return PURR_REFUSED_NOT;
}

// Says why something the game asked for did nothing. What asks every frame is said once in a while
static inline void purr_run_say(const char text[PURR_REFUSAL_BYTES])
{
    static char last[PURR_REFUSAL_BYTES];
    static double last_at;
    if (strcmp(text, last) == 0 && purr_run_now >= last_at && purr_run_now - last_at < 5.0) return;
    memcpy(last, text, sizeof last);
    last_at = purr_run_now;
    if (purr_run_refuses) purr_run_refuses(text);
    else fprintf(stderr, "purr: %s\n", text);
}

// Says that `request` did nothing, and `why`, which it leaves in `text`
static inline void purr_run_say_refused(char text[PURR_REFUSAL_BYTES], const purr_refusal why, const purr_session_request *request)
{
    purr_refusal_text(text, purr_run_front(), why, request, why == PURR_REFUSED_OTHER_ROOM ? purr_run_room_kept : purr_run_room);
    purr_run_say(text);
}

// Does `request` for the game's own code, the command line and what waited, which have no answer to read
static inline void purr_run_request(const purr_session_request *request, const void *start)
{
    const purr_refusal why = purr_run_try_request(request, start);
    char text[PURR_REFUSAL_BYTES];
    if (why) purr_run_say_refused(text, why, request);
}

// Starts Main's match alone, where it waited for a room (purr_run_room_first): with what an opening filled, as
// purr_run_release_start would have
static inline void purr_run_start_alone(void)
{
    if (!purr_run_room_first) return;
    purr_run_room_first = false;
    purr_run_releasing = true;
    purr_run_request(&(purr_session_request){.kind = PURR_REQUEST_START}, purr_run_held_start ? purr_run_kept_start : NULL);
    purr_run_releasing = false;
}

// Whether `open` is of a room with a match of its own
static inline bool purr_run_opens_room(const purr_session_request *open)
{
    return open->kind == PURR_REQUEST_OPEN && open->port == PURR_PORT_UNSAID && purr_run_in_consensus();
}

// Opens it with no match started: purr_run_room_first
static inline void purr_run_open_first(const purr_session_request *open)
{
    purr_run_room_first = true;
    purr_run_room_waited = 0.0;
    purr_run_room_seen = purr_run_now;
    snprintf(purr_run_room_asked, sizeof purr_run_room_asked, "%s", open->text);
    purr_run_request(open, NULL);
}

// Whether players can connect to a port of this machine for the match it has open: its own, or the game's network's. A run
// of several players has none
static inline bool purr_run_on_port(void)
{
    return purr_run_registered() || (!purr_platform_players() && purr_platform_host_on_port());
}

// --host [port], --join code or --connect address, from the command line.
// --host is an Open, for Main's match.
static inline bool purr_run_arguments(purr_session_request *request)
{
    for (int i = 1; i < purr_run_settings.argc; i++) {
        const char *arg = purr_run_settings.argv[i];
        const char *next = i + 1 < purr_run_settings.argc ? purr_run_settings.argv[i + 1] : NULL;
        if (strcmp(arg, "--host") == 0) {
            *request = (purr_session_request){.kind = PURR_REQUEST_OPEN,
                                              .port = purr_run_in_consensus() ? PURR_PORT_UNSAID : PURR_DEFAULT_PORT};
            if (next && next[0] >= '0' && next[0] <= '9') request->port = (uint32_t)strtoul(next, NULL, 10);
            return true;
        }
        const bool join = strcmp(arg, "--join") == 0;
        if ((join || strcmp(arg, "--connect") == 0) && next) {
            *request = (purr_session_request){.kind = join ? PURR_REQUEST_JOIN : PURR_REQUEST_CONNECT,
                                              .port = PURR_DEFAULT_PORT};
            snprintf(request->text, sizeof request->text, "%s", next);
            return true;
        }
    }
    return false;
}

// The command line's argument after `*i`, which `flag` takes, moving `*i` to
// it. Without one, the program ends, saying what the flag takes.
static inline const char *purr_run_value(int *i, const char *flag, const char *takes)
{
    if (*i + 1 < purr_run_settings.argc) return purr_run_settings.argv[++*i];
    fprintf(stderr, "purr: %s takes %s\n", flag, takes);
    exit(2);
}

// ...as a number from `least` to `most`, or the program ends the same way.
static inline double purr_run_number(int *i, const char *flag, const double least, const double most, const char *takes)
{
    const char *text = purr_run_value(i, flag, takes);
    char *end = NULL;
    const double value = strtod(text, &end);
    if (end != text && !*end && value >= least && value <= most) return value;
    fprintf(stderr, "purr: %s takes %s, not '%s'\n", flag, takes, text);
    exit(2);
}

// ...as a whole number from 0 to `most`, or the program ends the same way.
static inline uint32_t purr_run_whole(int *i, const char *flag, const uint32_t most, const char *takes)
{
    const char *text = purr_run_value(i, flag, takes);
    const char *c = text;
    uint64_t value = 0;
    for (; *c >= '0' && *c <= '9' && value <= most; c++) value = value * 10u + (uint64_t)(*c - '0');
    if (c != text && !*c && value <= most) return (uint32_t)value;
    fprintf(stderr, "purr: %s takes %s, not '%s'\n", flag, takes, text);
    exit(2);
}

// --latency <ms>, --jitter <ms> or --loss <percent>, at `*i`: for everyone,
// or with a player's number and a colon (2:120) for that player of a run of
// several, into `said`, by kind and then player (0 for everyone), in seconds
// and shares. Anything else ends the program, saying what the flag takes.
static inline void purr_run_condition(int *i, const char *flag, double said[3][33])
{
    const uint32_t kind = strcmp(flag, "--latency") == 0 ? 0u : strcmp(flag, "--jitter") == 0 ? 1u : 2u;
    const char *takes = kind == 0u ? "the delay in milliseconds each way, from 0 to 10000, like --latency 80, "
                                     "or one player's, like --latency 2:120"
                      : kind == 1u ? "the most extra delay in milliseconds, from 0 to 10000, like "
                                     "--jitter 20, or one player's, like --jitter 2:20"
                                   : "the percentage of packets to drop, from 0 to 100, like --loss 5, or one player's, "
                                     "like --loss 2:5";
    const char *text = purr_run_value(i, flag, takes);
    const char *number = text;
    uint32_t player = 0;
    const char *colon = strchr(text, ':');
    if (colon) {
        for (const char *c = text; c < colon && player <= 32u; c++) {
            player = *c >= '0' && *c <= '9' ? player * 10u + (uint32_t)(*c - '0') : 33u;
        }
        number = colon + 1;
    }
    char *end = NULL;
    const double value = strtod(number, &end);
    const double most = kind == 2u ? 100.0 : 10000.0;
    if ((colon && (colon == text || player < 1u || player > 32u)) || end == number || *end || !(value >= 0.0 && value <= most)) {
        fprintf(stderr, "purr: %s takes %s, not '%s'\n", flag, takes, text);
        exit(2);
    }
    said[kind][player] = value / (kind == 2u ? 100.0 : 1000.0);
}

static inline bool purr_run_record_said(void);
static inline bool purr_run_replay_said(void);
// What either said as the host closed, before the run's end asks: a file that couldn't be written, a tick that differed
static bool purr_run_said_failed;

// A run ends: the file --record-match kept is ended whole and said, what a recording shown came to is said, and the
// profile written
static int purr_run_headless_finish(int code)
{
    if (!purr_run_record_said() || !purr_run_replay_said()) purr_run_said_failed = true;
    if (purr_run_said_failed && code == 0) code = 1;
    return purr_run_report_path ? purr_run_report_finish(code) : code;
}

// How purr_run_game runs: what `desc` says, with the defaults for what it and
// the game's settings leave out, and what its command line says: its screen's
// size, its matches' seed, and how long it lasts.
static inline void purr_run_configure(const purr_run_desc *desc)
{
    purr_run_settings = *desc;
    if (!purr_run_settings.title) purr_run_settings.title = purr_run_game->game->title;
    if (!purr_run_settings.title) purr_run_settings.title = purr_run_settings.game_name;
    if (!purr_run_settings.title) purr_run_settings.title = "Purr";
    if (purr_run_settings.width <= 0) purr_run_settings.width = 960;
    if (purr_run_settings.height <= 0) purr_run_settings.height = 540;
    if (purr_run_settings.tick_rate < 0) purr_run_settings.tick_rate = 0; // The game's
#ifdef __wasm__
    purr_run_headless = false; // A page's frames come on its timers, in its time
#else
    purr_run_headless = true;
#endif
    purr_run_headless_desc = (purr_headless_desc){0};
    purr_run_seeded = false;
    purr_run_seed = 0;
    purr_run_shards = 0;
    purr_run_shard_width = 0.0;
    purr_run_data_directory = NULL;
    purr_run_report_path = NULL;
    purr_run_report_warmup = purr_run_report_frames = 0;
    purr_run_reporting = purr_run_report_started = false;
    purr_run_alongside = false;
    purr_run_conditions = (purr_net_conditions){0};
    double conditions[3][33]; // --latency, --jitter and --loss, as purr_run_condition has them: -1 unsaid
    for (uint32_t kind = 0; kind < 3u; kind++) {
        for (uint32_t player = 0; player <= 32u; player++) conditions[kind][player] = -1.0;
    }
    bool profile_warmup = false;
    for (int i = 1; i < purr_run_settings.argc; i++) {
        const char *arg = purr_run_settings.argv[i];
        if (strcmp(arg, "--ticks-alongside") == 0) {
            purr_run_alongside = true;
        } else if (strcmp(arg, "--paced") == 0) {
            purr_run_headless_desc.paced = true;
        } else if (strcmp(arg, "--frame-rate") == 0) {
            const char *takes = "the run's frames per second, from 1 to 1000, like --frame-rate 144";
            purr_run_headless_desc.frame_rate = (uint32_t)purr_run_number(&i, arg, 1.0, 1000.0, takes);
        } else if (strcmp(arg, "--profile") == 0) {
            if (purr_run_report_path) {
                fprintf(stderr, "purr: --profile takes one report path\n");
                exit(2);
            }
            purr_run_report_path = purr_run_value(&i, arg, "a report path, like --profile profile.json");
            if (!*purr_run_report_path || *purr_run_report_path == '-') {
                fprintf(stderr, "purr: --profile takes a report path, like --profile profile.json\n");
                exit(2);
            }
        } else if (strcmp(arg, "--profile-warmup") == 0) {
            if (profile_warmup) {
                fprintf(stderr, "purr: --profile-warmup takes one frame count\n");
                exit(2);
            }
            purr_run_report_warmup = purr_run_whole(&i, arg, 1000000000u, "a frame count from 0 to 1000000000");
            profile_warmup = true;
        } else if (strcmp(arg, "--data-dir") == 0) {
            purr_run_data_directory = purr_run_value(&i, arg, "a folder for saves, like --data-dir test-saves");
            if (!*purr_run_data_directory || *purr_run_data_directory == '-') {
                fprintf(stderr, "purr: --data-dir takes a folder, like --data-dir test-saves\n");
                exit(2);
            }
        } else if (strcmp(arg, "--size") == 0) {
            const char *takes = "the screen's width and height in pixels, like --size 1280 720";
            purr_run_settings.width = (int)purr_run_number(&i, arg, 1.0, 16384.0, takes);
            purr_run_settings.height = (int)purr_run_number(&i, arg, 1.0, 16384.0, takes);
        } else if (strcmp(arg, "--seed") == 0) {
            const char *takes = "a whole number from 0 to 2147483647, like --seed 7";
            purr_run_seed = purr_run_whole(&i, arg, 2147483647u, takes);
            purr_run_seeded = true;
        } else if (strcmp(arg, "--shards") == 0) {
            const char *takes = "how many regions the match starts with, from 1 to 256, like --shards 2";
            purr_run_shards = purr_run_whole(&i, arg, 256u, takes);
            if (!purr_run_game->game->shards) {
                fprintf(stderr, "purr: --shards only works in a sharded game; add 'settings { shards = true; }'\n");
                exit(2);
            }
        } else if (strcmp(arg, "--shard-width") == 0) {
            const char *takes = "the width of each region in world units, like --shard-width 100";
            purr_run_shard_width = purr_run_number(&i, arg, 1e-3, 1e12, takes);
        } else if (strcmp(arg, "--checkpoints") == 0) {
            purr_run_checkpoints = purr_run_value(&i, arg, "the folder with the dev build's checkpoints, like --checkpoints checkpoints");
        } else if (strcmp(arg, "--from") == 0) {
            const char *name = purr_run_value(&i, arg, "the name of a checkpoint to start from, like --from boss-fight");
            char why[200];
            if (!purr_checkpoint_name_ok(name, why, sizeof why)) {
                fprintf(stderr, "purr: --from: %s\n", why);
                exit(2);
            }
            snprintf(purr_run_from, sizeof purr_run_from, "%s", name);
        } else if (strcmp(arg, "--force") == 0) {
            purr_run_from_force = true;
        } else if (strcmp(arg, "--frames") == 0) {
            const char *takes = "how many frames the run lasts, like --frames 300";
            purr_run_headless_desc.frames = (uint32_t)purr_run_number(&i, arg, 1.0, 1e9, takes);
        } else if (strcmp(arg, "--record-match") == 0) {
            purr_run_match_record_path =
                purr_run_value(&i, arg, "a file to save the match to, like --record-match match.recording");
            if (!*purr_run_match_record_path || *purr_run_match_record_path == '-') {
                fprintf(stderr, "purr: --record-match takes a file to save the match to, like --record-match match.recording\n");
                exit(2);
            }
        } else if (strcmp(arg, "--replay-match") == 0) {
            purr_run_match_replay_path =
                purr_run_value(&i, arg, "a recorded match, like --replay-match match.recording");
        } else if (strcmp(arg, "--replay-side") == 0) {
            purr_run_replay_side_path =
                purr_run_value(&i, arg, "the .side file saved beside a recording, like --replay-side match-2.side");
        } else if (strcmp(arg, "--replay-player") == 0) {
            const char *takes = "the number of the player to watch, like --replay-player 2";
            purr_run_match_replay_player = purr_run_whole(&i, arg, 65536u, takes);
            if (!purr_run_match_replay_player) {
                fprintf(stderr, "purr: --replay-player takes %s, not '0'\n", takes);
                exit(2);
            }
        } else if (strcmp(arg, "--interactive") == 0) {
            purr_run_headless_desc.interactive = purr_run_value(&i, arg, "a replay file, like --interactive play.txt");
        } else if (strcmp(arg, "--script") == 0) {
            purr_run_headless_desc.script = purr_run_value(&i, arg, "a file of input by frame, like --script play.txt");
        } else if (strcmp(arg, "--players") == 0) {
            const char *takes = "how many players the run has, from 1 to 32, like --players 2";
            purr_run_headless_desc.players = purr_run_whole(&i, arg, 32u, takes);
            if (!purr_run_headless_desc.players) {
                fprintf(stderr, "purr: --players takes %s, not '0'\n", takes);
                exit(2);
            }
        } else if (strcmp(arg, "--latency") == 0 || strcmp(arg, "--jitter") == 0 || strcmp(arg, "--loss") == 0) {
            purr_run_condition(&i, arg, conditions);
        } else if (strcmp(arg, "--player") == 0) {
            // What the first player of such a run starts the others with, after its own command line
            const char *takes = "a player number and a port; don't pass it yourself, --players does";
            purr_run_headless_desc.player = purr_run_whole(&i, arg, 32u, takes);
            purr_run_headless_desc.hub = purr_run_whole(&i, arg, 65535u, takes);
        }
    }
    if (profile_warmup && !purr_run_report_path) {
        fprintf(stderr, "purr: --profile-warmup needs --profile <file.json>\n");
        exit(2);
    }
    if (purr_run_report_path && !purr_run_headless_desc.frames && !purr_run_headless_desc.script && !purr_run_headless_desc.interactive) {
        fprintf(stderr, "purr: --profile needs --frames, --script or --interactive to end the run\n");
        exit(2);
    }
    // This machine's: a player's own where the command line says one, and everyone's otherwise
    const uint32_t players = purr_run_headless_desc.players;
    const uint32_t own = !players ? 0u : purr_run_headless_desc.player >= 2u && purr_run_headless_desc.player <= players
                                           ? purr_run_headless_desc.player : 1u;
    double *const kinds[3] = {&purr_run_conditions.latency, &purr_run_conditions.jitter, &purr_run_conditions.loss};
    for (uint32_t kind = 0; kind < 3u; kind++) {
        const char *flag = kind == 0u ? "--latency" : kind == 1u ? "--jitter" : "--loss";
        for (uint32_t player = 1; player <= 32u; player++) {
            if (conditions[kind][player] < 0.0 || player <= players) continue;
            if (players) {
                fprintf(stderr, "purr: %s %u:... is for player %u, but this run has only %u players\n", flag, (unsigned)player,
                        (unsigned)player, (unsigned)players);
            } else {
                fprintf(stderr, "purr: %s %u:... sets one player's value, so it needs --players 2 or more; without "
                                "--players, leave the player out, like %s 80\n", flag, (unsigned)player, flag);
            }
            exit(2);
        }
        const double said = conditions[kind][own] >= 0.0 ? conditions[kind][own] : conditions[kind][0];
        *kinds[kind] = said > 0.0 ? said : 0.0;
    }
    if (purr_run_headless_desc.players) {
        const uint32_t players = purr_run_headless_desc.players;
        purr_session_request asked;
        if (players > purr_game_players(purr_run_game->game)) {
            fprintf(stderr, "purr: --players %u is more than the game's maxPlayers, %u\n", (unsigned)players,
                    (unsigned)purr_game_players(purr_run_game->game));
            exit(2);
        }
        if (purr_run_arguments(&asked)) {
            fprintf(stderr, "purr: --players doesn't work with --host, --join or --connect; remove them, since the other "
                            "players join the first one's match\n");
            exit(2);
        }
    }
    purr_run_headless_desc.width = purr_run_settings.width;
    purr_run_headless_desc.height = purr_run_settings.height;
    purr_run_headless_desc.argc = purr_run_settings.argc;
    purr_run_headless_desc.argv = purr_run_settings.argv;
#if defined(__wasm__) || defined(__ANDROID__)
    if (purr_run_report_path) {
        fprintf(stderr, "purr: --profile only works on desktop\n");
        exit(2);
    }
    if (purr_run_data_directory) {
        fprintf(stderr, "purr: --data-dir only works on desktop\n");
        exit(2);
    }
    if (purr_run_match_record_path || purr_run_match_replay_path) {
        fprintf(stderr, "purr: --record-match and --replay-match only work on desktop\n");
        purr_run_match_record_path = purr_run_match_replay_path = NULL;
    }
#endif
    if ((purr_run_match_replay_player || purr_run_replay_side_path) && !purr_run_match_replay_path) {
        fprintf(stderr, "purr: --replay-player and --replay-side need --replay-match <file>\n");
        exit(2);
    }
    if (purr_run_match_replay_path && (purr_run_match_record_path || purr_run_headless_desc.players
                                       || purr_run_headless_desc.interactive)) {
        fprintf(stderr, "purr: --replay-match doesn't work with --record-match, --players or --interactive\n");
        exit(2);
    }
    purr_run_match_replay_shown = purr_run_match_replay_path
                               && (purr_run_match_replay_player || purr_run_replay_side_path
                                   || purr_run_headless_desc.frames || purr_run_headless_desc.script);
    purr_run_headless_desc.ends = purr_run_match_replay_shown; // At the recording's last tick
    if (purr_run_report_path) purr_run_report_identity();
    if (purr_run_report_path || purr_run_match_record_path || purr_run_match_replay_shown) {
        purr_run_headless_desc.finished = purr_run_headless_finish;
    }
}

static inline void purr_run_end(void);

// The game quit: the match is left (its server's players told, or with host
// migration handed over) and the local state let go before the program ends
// (purr_platform_on_close).
static inline void purr_run_close(void)
{
    if (!purr_run_replay_said()) purr_run_said_failed = true; // Before its recording goes with the session
    if (purr_run_session) purr_run_end();
    if (!purr_run_record_said()) purr_run_said_failed = true;
}

static inline const char *purr_run_name_game(const purr_host_game *game, char *fallback, size_t size);

// Answers a run's `get <name>` (purr_platform_on_get): the match as this machine has it, exact, with no blend between
// ticks and no correction being eased, and this machine's local state.
static inline bool purr_run_get(const uint32_t frame, const char *name, purr_writer *out)
{
    static purr_packet match = {.verified = true, .unheard = true}, local;
    const purr_inspect_api *inspect = purr_run_game->inspect ? purr_run_game->inspect() : NULL;
    if (!inspect || !purr_run_local) {
        const char *why = inspect ? "the game isn't running now" : "`get` needs a dev build; use purr run without --no-dev or --distribution";
        purr_write_bytes(out, why, (uint32_t)strlen(why));
        return false;
    }
    const purr_view_worlds view = purr_run_session ? purr_session_view(purr_run_session) : (purr_view_worlds){0};
    inspect->view(view.current, purr_run_local, &match, &local);
    uint32_t tick = 0;
    if (match.size >= PURR_PACKET_HEADER) memcpy(&tick, match.bytes + 24, sizeof tick);
    char head[96], player[32] = "";
    if (purr_platform_players() > 1u) snprintf(player, sizeof player, "\"player\":%u,", (unsigned)purr_platform_player());
    snprintf(head, sizeof head, "\"frame\":%u,\"tick\":%u,%s", (unsigned)frame, (unsigned)tick, player);
    return purr_inspect_get(inspect->layout, inspect->shapes, &match, &local, name, head, out);
}

// Opens purr_run_game's run, as `desc`, the game's settings and the command line say. There is no window: what a
// game shows is the program's it runs inside (purr/embed.h), and a run by itself shows nothing.
static inline void purr_run_open(const purr_run_desc *desc)
{
    purr_platform_on_close(purr_run_close);
    purr_run_configure(desc);
    char fallback[512];
    (void)purr_run_name_game(purr_run_game, fallback, sizeof fallback);
    // Nothing opens for a recording only checked: purr_run_begin replays it once the game's assets are in
    if (purr_run_match_replay_path && !purr_run_match_replay_shown) return;
    purr_platform_on_get(purr_run_get);
    purr_platform_open_headless(&purr_run_headless_desc);
}

// What the session ticks on: the platform's pool, a thread for each core, or
// this thread alone where there's none.
static inline const purr_jobs *purr_run_jobs(void)
{
    const purr_jobs *pool = purr_platform_jobs();
    return pool ? pool : &purr_run_alone;
}

// A dev build's tweaks (purr/tweaks.h): the values purr run works out again as a .tweaks file changes, with no C
// built (purr_tweaks_api.values), taken half a second at the most after they're written, go to this machine's copy
// and to the match (purr_tweaks_api.send). What the file last held, so the same values aren't taken twice.
static uint64_t purr_run_tweaks_seen;
static double purr_run_tweaks_at = -1.0;

static inline uint64_t purr_run_bytes_hash(const uint8_t *bytes, const size_t length)
{
    uint64_t h = 0xCBF29CE484222325ull;
    for (size_t i = 0; i < length; i++) h = (h ^ bytes[i]) * 0x100000001B3ull;
    return h | 1u; // Never 0, which is nothing taken yet
}

#ifdef __wasm__
// On a page, under purr run --web, which has the values from purr's server (purr.js): copies them if they fit in
// `capacity` bytes, returning their size, 0 for none.
__attribute__((import_module("purr"), import_name("tweaks_copy"))) uint32_t purr_web_tweaks_copy(void *to, uint32_t capacity);
// A dev build's checkpoints (`kind` 0) and recordings (1) on a page, which purr run --web keeps in the game's folder
// (purr.js): one saved, and whether it was kept (0 not yet, 1 kept, 2 not); one asked for, and copied once it's come
// (its size, 0 while it hasn't, UINT32_MAX for one that isn't there); a kind's names, newest first, a line each, as
// last listed
__attribute__((import_module("purr"), import_name("checkpoint_save"))) void purr_web_checkpoint_save(uint32_t kind,
                                                                                                    const char *name,
                                                                                                    const void *bytes,
                                                                                                    uint32_t size);
__attribute__((import_module("purr"), import_name("checkpoint_saved"))) uint32_t purr_web_checkpoint_saved(void);
__attribute__((import_module("purr"), import_name("checkpoint_fetch"))) void purr_web_checkpoint_fetch(uint32_t kind,
                                                                                                      const char *name);
__attribute__((import_module("purr"), import_name("checkpoint_copy"))) uint32_t purr_web_checkpoint_copy(uint32_t kind,
                                                                                                        const char *name,
                                                                                                        void *to,
                                                                                                        uint32_t capacity);
__attribute__((import_module("purr"), import_name("checkpoint_list"))) uint32_t purr_web_checkpoint_list(uint32_t kind,
                                                                                                        char *to,
                                                                                                        uint32_t capacity);
#endif

static inline void purr_run_tweaks_poll(const purr_host_game *game)
{
    const purr_tweaks_api *api = game->tweaks ? game->tweaks() : NULL;
    if (!api || !api->values[0] || (purr_run_tweaks_at >= 0.0 && purr_run_now - purr_run_tweaks_at < 0.5)) return;
    purr_run_tweaks_at = purr_run_now;
    static uint8_t bytes[8192];
#ifdef __wasm__
    const size_t length = purr_web_tweaks_copy(bytes, sizeof bytes);
    if (!length || length > sizeof bytes) return;
#else
    const size_t length = purr_platform_read_start(api->values, bytes, sizeof bytes);
    if (!length) return;
#endif
    const uint64_t h = purr_run_bytes_hash(bytes, length);
    if (h == purr_run_tweaks_seen) return;
    const bool first = !purr_run_tweaks_seen;
    uint8_t values[4096];
    if (api->size > sizeof values || !purr_tweaks_load(api, values, bytes, length)) return; // Another build's, or half written
    purr_run_tweaks_seen = h;
    void *here = api->here(purr_run_local);
    if (memcmp(here, values, api->size) == 0) return; // As this machine has them
    memcpy(here, values, api->size);
    api->send(purr_run_local);
    if (!first) fprintf(stderr, "purr: applied the new tweak values\n");
}

// The next free name of `prefix`-<n>, past every one listed
static inline void purr_run_next_name(const char *prefix, char (*listed)[PURR_CHECKPOINT_NAME], const uint32_t count, char *out)
{
    uint32_t next = 1;
    const size_t n = strlen(prefix);
    for (uint32_t i = 0; i < count; i++) {
        unsigned number = 0;
        char tail;
        if (strncmp(listed[i], prefix, n) == 0 && sscanf(listed[i] + n, "-%u%c", &number, &tail) == 1 && number >= next) next = number + 1u;
    }
    snprintf(out, PURR_CHECKPOINT_NAME, "%s-%u", prefix, (unsigned)next);
}

// Where the matches this machine hosts keep their store (Storage.Save and Load in match code): the game's own
// files, once they're named (purr_run_bind_io), for a game whose match code uses it
static const purr_io *purr_run_store;
// ...in a run with no window, those files with no thread of their own: its sessions have no clock, so a run repeats,
// and an answer read on the provider's thread would reach whichever tick was running as the disk finished. Carried
// out as each tick ends instead, its answers go to the next tick, every run
static purr_io purr_run_store_here;

// How its sessions take what developers change of a match in a Consensus room: the program the game is in says
// (purr/embed.h). A window of Purr's own takes none
static purr_room_edits purr_run_room_edits;

// A session for purr_run_game, in no match yet. Its matches tick at the game's
// rate unless the host said otherwise.
static inline purr_session *purr_run_new_session(void)
{
    // A sharded game's regions, as --shards and --shard-width say: centered on 0 along x
    const purr_shard_game *sharded = purr_run_game->game->shards;
    const uint32_t regions = purr_run_shards ? purr_run_shards : 1u;
    const double width = purr_run_shard_width > 0.0 ? purr_run_shard_width : sharded ? 16.0 * sharded->range : 1.0;
    const double half = 0.5 * width * (double)regions;
    return purr_session_create(&(purr_session_desc){
        .shard_world = {{-half, -half, -half}, {half, half, half}},
        .shard_split = {regions, 1u, 1u},
        .game = purr_run_game->game,
        .tick_rate = (uint32_t)purr_run_settings.tick_rate,
        .timeout = purr_run_settings.timeout,
        .late_join = purr_run_settings.late_join,
        .sample = purr_run_sample,
        .jobs = purr_run_jobs(),      // Ticks on every core
        .io = purr_run_store,
        // To keep running predicted ticks again within a frame's budget. A run
        // with no window has no clock, so it goes the same on every machine.
        .now_ns = purr_run_headless ? NULL : purr_time_now_ns,
        .correct_views = purr_run_game->correct_views ? purr_run_correct_views : NULL,
        // A seed for each match it starts, so no two go the same: but the one
        // --seed says, and in a run with no window, whose matches start with
        // seed 0 without one, so it repeats.
        .entropy = purr_run_headless || purr_run_seeded ? NULL : purr_platform_entropy,
        .seed = purr_run_seed,
        .edits = purr_run_room_edits,
        .identity = purr_run_identity,
        .around = purr_run_around,
    });
}

// Names the game to the platform: its folders. Again for the same game, nothing changes. Its ID, written in `fallback` where the game has none of its own.
static inline const char *purr_run_name_game(const purr_host_game *game, char *fallback, const size_t size)
{
    const char *id = game->game->app_id;
    if (!id) {
        const char *name = purr_run_settings.game_name ? purr_run_settings.game_name : "game";
        snprintf(fallback, size, "dev.purrnet.%s", name);
        for (char *p = fallback; *p; ++p)
            if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '.'))
                *p = '_';
        id = fallback;
    }
    purr_platform_name_game(id);
    return id;
}

// Bind local files before startup handlers or restored tasks can use them.
static inline void purr_run_bind_io(const purr_host_game *game, void *local)
{
    char fallback[512];
    const char *id = purr_run_name_game(game, fallback, sizeof fallback);
    // The provider makes the game's folders at once: a run in made-up time (a test's) of a game that uses neither
    // files nor the store leaves none behind. A page's run makes the store for whichever build first uses it, so a
    // reload that adds Storage keeps what it saves.
    if (purr_run_headless && !game->set_io && !game->game->stored) return;
    const char *directory = purr_run_data_directory;
    char *player_directory = NULL;
    if (directory && purr_platform_players() > 1u) {
        const size_t size = strlen(directory) + 32u;
        player_directory = purr_alloc(size);
        snprintf(player_directory, size, "%s/player-%u", directory, (unsigned)purr_platform_player());
        directory = player_directory;
    }
    const purr_io *io = purr_platform_io_init(id, directory);
    if (game->set_io) game->set_io(local, io);
    // ...and the matches this machine runs keep their store there (Storage.Save in match code), whichever build first
    // uses it: a session made now hands its servers this provider, which stays the same across reloads
    purr_run_store = io;
    if (io && purr_run_headless) {
        purr_io here = *io;
        here.post = NULL;
        here.settle = NULL;
        // Written only where it changed: a reload binds again while the server may read it
        if (memcmp(&here, &purr_run_store_here, sizeof here) != 0) purr_run_store_here = here;
        purr_run_store = &purr_run_store_here;
    }
    free(player_directory);
}

static inline bool purr_run_checkpoint_world(const char *name, bool force, void **world, int32_t *player);
static inline const purr_layout *purr_run_layout(void);
static inline void purr_run_record(void);

static inline bool purr_run_replayed(void *user, const purr_replayed_tick *tick)
{
    return ((const purr_host_game *)user)->replayed(tick);
}

// --replay-match: the recording's ticks run again with this build, on the pool's threads, each world checked against
// the hash the recording has of it and given to the game's C where it asks (purr_replayed). Says what it found and
// how fast it went, and ends the program: 0 where every tick came out as recorded, 1 where one didn't or couldn't be
// run, 2 where the file isn't a recording this build replays.
_Noreturn static inline void purr_run_replay_match(void)
{
    const purr_host_game *game = purr_run_game;
    const char *path = purr_run_match_replay_path;
    purr_recording_replayed found;
    const uint64_t began = purr_time_now_ns();
    purr_recording_replay_file(&(purr_recording_replay_desc){.game = game->game, .layout = purr_run_layout(),
                                                             .jobs = purr_run_jobs(), .user = (void *)(uintptr_t)game,
                                                             .world = game->replayed ? purr_run_replayed : NULL},
                               path, &found);
    const double seconds = (double)(purr_time_now_ns() - began) * 1e-9;
    char text[512];
    purr_recording_replayed_text(&found, text, sizeof text);
    printf("purr: %s: %s\n", path, text);
    if (found.loaded && found.replayed) {
        printf("purr: %u ticks in %.3f seconds, %.0f a second (%.1f times the match's %u)\n", (unsigned)found.replayed, seconds,
               seconds > 0.0 ? found.replayed / seconds : 0.0,
               seconds > 0.0 && found.about.tick_rate ? found.replayed / seconds / found.about.tick_rate : 0.0,
               (unsigned)found.about.tick_rate);
    }
    fflush(stdout);
    exit(!found.loaded ? 2 : found.same ? 0 : 1);
}

static inline void purr_run_travel_stop_replay(void);

// The file a player's side goes in beside the recording at `path`: `match.side` for `match.recording`. To free().
static inline char *purr_run_side_path(const char *path)
{
    const size_t n = strlen(path);
    const char *from = ".recording";
    const size_t cut = n > strlen(from) && strcmp(path + n - strlen(from), from) == 0 ? n - strlen(from) : n;
    char *out = malloc(cut + sizeof ".side");
    if (!out) return NULL;
    memcpy(out, path, cut);
    memcpy(out + cut, ".side", sizeof ".side");
    return out;
}

// --replay-match shown (purr_run_match_replay_shown): the recording loaded to play through the frames from its first
// tick, its views' player the one --replay-player says. One that can't be replayed ends the program, as one only
// checked does.
static inline void purr_run_replay_show(void)
{
    const char *path = purr_run_match_replay_path;
    char why[200] = "";
    size_t size = 0;
    uint8_t *bytes = purr_recording_read(path, &size, why, sizeof why);
    purr_timeline_about about = {0};
    purr_timeline *r = bytes ? purr_timeline_load(&(purr_timeline_desc){.game = purr_run_game->game, .jobs = purr_run_jobs(),
                                                                        .layout = purr_run_layout()},
                                                  bytes, size, &about, why, sizeof why)
                             : NULL;
    free(bytes);
    if (!r) {
        printf("purr: %s: NOT REPLAYED: %s\n", path, why[0] ? why : "it couldn't be read");
        fflush(stdout);
        exit(2);
    }
    // The side of the player it's shown from: the one named, or the file beside the recording
    char *beside = purr_run_replay_side_path ? NULL : purr_run_side_path(path);
    const char *side_path = purr_run_replay_side_path ? purr_run_replay_side_path : beside;
    size_t side_size = 0;
    char side_why[200] = "";
    uint8_t *side_bytes = side_path ? purr_recording_read(side_path, &side_size, side_why, sizeof side_why) : NULL;
    purr_side_about side = {0};
    purr_side_free(purr_run_replay_side);
    purr_run_replay_side = side_bytes ? purr_side_load(purr_run_game->game, side_bytes, side_size, &side, side_why, sizeof side_why)
                                      : NULL;
    free(side_bytes);
    if (purr_run_replay_side && purr_run_match_replay_player && side.player != purr_run_match_replay_player) {
        if (purr_run_replay_side_path) {
            printf("purr: %s: NOT REPLAYED: the side file is player %u's, but --replay-player is %u\n", side_path,
                   (unsigned)side.player, (unsigned)purr_run_match_replay_player);
            fflush(stdout);
            exit(2);
        }
        purr_side_free(purr_run_replay_side); // The file beside it is another player's: shown without it
        purr_run_replay_side = NULL;
    }
    if (!purr_run_replay_side && purr_run_replay_side_path) {
        printf("purr: %s: NOT REPLAYED: %s\n", side_path, side_why[0] ? side_why : "it couldn't be read");
        fflush(stdout);
        exit(2);
    }
    if (purr_run_replay_side) {
        about.player = side.player;
        purr_run_replay_side_more = purr_side_next(purr_run_replay_side, &purr_run_replay_side_ahead);
        printf("purr: with player %u's side, %s: %u frames, showing ticks %u to %u%s\n", (unsigned)side.player, side_path,
               (unsigned)side.frames, (unsigned)side.first, (unsigned)side.last,
               side.unfinished ? ", never closed" : "");
        fflush(stdout);
    }
    free(beside);
    if (purr_run_match_replay_player) about.player = purr_run_match_replay_player;
    purr_run_travel_stop_replay();
    purr_run_travel.replay = r;
    purr_run_travel.about = about;
    snprintf(purr_run_travel.replay_name, sizeof purr_run_travel.replay_name, "the recording");
    purr_run_travel.replay_shown = purr_timeline_first(r);
    purr_run_travel.playing = true;
    purr_run_travel.played = 0.0;
}

// The run is over: what the recording it showed came to is said, as --replay-match alone says it, for the ticks its
// frames came to. False where one of them wasn't the recording's.
static inline bool purr_run_replay_said(void)
{
    static bool said;
    purr_timeline *r = purr_run_match_replay_shown && !said ? purr_run_travel.replay : NULL;
    if (!r) return true;
    said = true;
    purr_recording_replayed found = {.loaded = true, .about = purr_run_travel.about, .unfinished = purr_run_travel.about.unfinished,
                                     .first = purr_timeline_first(r), .last = purr_timeline_last(r)};
    purr_timeline_check_of(r, &found.check);
    found.replayed = purr_run_travel.replay_shown - found.first;
    found.stopped = purr_run_travel.replay_shown < found.last; // The run ended before the recording did
    found.same = !found.check.differs && !found.check.unreadable && !found.about.other_layout;
    char text[512];
    purr_recording_replayed_text(&found, text, sizeof text);
    const uint32_t player = purr_run_travel.about.player;
    if (player) printf("purr: %s: shown from player %u's side: %s\n", purr_run_match_replay_path, (unsigned)player, text);
    else printf("purr: %s: recorded by a server, so it's shown from no player's side (pick one with --replay-player <n>): %s\n",
                purr_run_match_replay_path, text);
    fflush(stdout);
    return found.same;
}

// Starts purr_run_game: its local state and a session, then the match the
// command line asks for, or Main's if it's the match's. Inside another program
// Main's is one that program asks for too (purr_run_starts), and a run that
// begins in another's place has what that one had (purr_run_had).
static inline void purr_run_begin(void)
{
    const purr_host_game *game = purr_run_game;
    if (purr_run_match_replay_path && !purr_run_match_replay_shown) purr_run_replay_match();
    purr_run_local = calloc(1, game->local_size);
    purr_run_start = calloc(1, game->game->start_size);
    purr_run_kept_start = calloc(1, game->game->start_size);
    if (!purr_run_local || !purr_run_start || !purr_run_kept_start) abort();
    purr_run_bind_io(game, purr_run_local);
    game->local_init(purr_run_local);
    purr_run_session = purr_run_new_session();
    purr_run_gone_heard = 0u;
    purr_run_record(); // --record-match: from the match's first world
    if (purr_run_match_replay_shown) { // The recording is all this run shows: no match of its own starts
        purr_run_replay_show();
        return;
    }
    // From a checkpoint: --from, or the one loaded last. The first time, one that can't be loaded ends the run, so a
    // script or an agent that asked for it hears why; after, the game starts fresh, saying why
    static bool begun;
    void *from = purr_run_from_world; // Loaded already, by a script
    int32_t from_player = purr_run_from_player;
    purr_run_from_world = NULL;
    const bool again = purr_run_embedded && purr_run_had != PURR_RUN_HAD_FIRST;
    const bool goes_on = !again || purr_run_had == PURR_RUN_HAD_OWN; // With a match of its own, where it had one
    if (!from && goes_on && purr_run_from[0] && !purr_run_checkpoint_world(purr_run_from, purr_run_from_force, &from, &from_player)) {
#ifdef __wasm__
        if (purr_run_checkpoint_coming) purr_run_from[0] = '\0'; // On its way: it's gone on from as it comes
        else
#endif
        if (!begun) exit(2);
        purr_run_from[0] = '\0';
    }
    begun = true;
    purr_session_request request = {0};
    bool asked = purr_run_arguments(&request);
    bool starts = !purr_run_embedded || purr_run_starts || (asked && request.kind == PURR_REQUEST_OPEN);
    uint32_t unplayed = purr_run_starts_unplayed ? PURR_START_UNPLAYED : 0u;
    if (again) {
        starts = purr_run_had == PURR_RUN_HAD_OWN;
        unplayed = starts && purr_run_had_unplayed ? PURR_START_UNPLAYED : 0u;
        asked = starts ? request.kind == PURR_REQUEST_OPEN : purr_run_had == PURR_RUN_HAD_ANOTHERS && !from;
        if (!asked) request = (purr_session_request){0};
        else if (!starts) request = purr_run_joined;
    }
    if (from && asked && request.kind != PURR_REQUEST_OPEN) {
        fprintf(stderr, "purr: --from doesn't work with --join or --connect\n");
        exit(2);
    }
    if (purr_platform_players() && !game->main_is_local) {
        // A run of several players: the first opens Main's match, as --host would, and the others join its room
        asked = true;
        request = (purr_session_request){.kind = PURR_REQUEST_OPEN, .port = PURR_DEFAULT_PORT};
        if (purr_platform_player() != 1u) {
            request.kind = PURR_REQUEST_JOIN;
            purr_platform_players_room(1u, request.text, sizeof request.text);
        }
    }
    const bool open = asked && request.kind == PURR_REQUEST_OPEN;
    if (from) {
        // The match goes on from it, this machine's player the one who saved it
        purr_player_set players = {0};
        if (!unplayed) purr_players_add(&players, from_player >= 0 ? (uint32_t)from_player : 0u);
        purr_session_play(purr_run_session, !unplayed);
        // ...or with every player it had, in the room it was in, where another program had it (purr_embed_carried)
        const bool carried = purr_run_carried && purr_session_carried(purr_run_session, purr_run_carried, purr_run_carried_size);
        free(purr_run_carried);
        purr_run_carried = NULL;
        purr_session_start_from(purr_run_session, from, players, purr_run_now);
        game->game->free_world(from);
        free(from);
        if (carried && !open) {
            purr_run_request(&(purr_session_request){.kind = PURR_REQUEST_OPEN, .port = PURR_PORT_UNSAID}, NULL);
            if (!purr_run_carried_open) purr_session_close(purr_run_session);
        }
        if (open) purr_run_request(&request, NULL);
    } else if (asked && !open) {
        purr_run_request(&request, NULL); // --join or --connect
    } else if (!starts) { // In no match until the game or its program starts one or joins one
    } else if (!game->main_is_local && purr_run_opens_room(&request)) {
        // The room's match is a new one: none is started to be replaced by it
        if (purr_run_holds && purr_run_holds(NULL)) {
            purr_run_hold(NULL); // Its opening is what it starts alone with
            purr_run_held_open = request;
        } else {
            purr_run_held_start = false;
            purr_run_open_first(&request);
        }
    } else if (!game->main_is_local) {
        // Main is the match's: it starts right away, opened with --host (or as another program lets it, and then
        // opened: purr_run_holds)
        purr_run_request(&(purr_session_request){.kind = PURR_REQUEST_START, .port = unplayed}, NULL);
        if (open) purr_run_request(&request, NULL);
    } else if (open || purr_run_starts) {
        fprintf(stderr, "purr: %s doesn't work because Main is local; %s a match from the game's code\n",
                open ? "--host" : "--start", open ? "open" : "start");
    }
}

static inline void purr_run_travel_drop(void);
static inline void purr_run_record_end(void);

// Starts the match held back (purr_run_holds), with purr_run_kept_start where purr_run_held_start (what an opening
// filled), and opens it where an open was asked for meanwhile: with its room first, where that has a match of its own.
static inline void purr_run_release_start(void)
{
    if (!purr_run_held) return;
    purr_run_held = false;
    const purr_session_request open = purr_run_held_open;
    purr_run_held_open = (purr_session_request){0};
    const bool only = purr_run_held_room; // Of the match this machine is in, which goes on until the room is open
    purr_run_held_room = false;
    if (open.kind == PURR_REQUEST_JOIN) { // Into the room a supplied network opens, or a pass's
        purr_run_releasing = true;
        purr_run_request(&open, NULL);
        purr_run_releasing = false;
        return;
    }
    if (purr_run_opens_room(&open)) {
        purr_run_releasing = true;
        if (only && purr_session_status_of(purr_run_session).server) purr_run_request(&open, NULL);
        else {
            purr_session_leave_for_another(purr_run_session); // One it was to start over
            purr_run_open_first(&open);
        }
        purr_run_releasing = false;
        return;
    }
    purr_run_releasing = true;
    purr_run_request(&(purr_session_request){.kind = PURR_REQUEST_START, .port = purr_run_held_port},
                     purr_run_held_start ? purr_run_kept_start : NULL);
    purr_run_releasing = false;
    if (open.kind) purr_run_request(&open, NULL);
}

// Ends what purr_run_begin started: the match, if any, and the local state.
static inline void purr_run_end(void)
{
    const purr_session_status had = purr_run_session ? purr_session_status_of(purr_run_session) : (purr_session_status){0};
    const bool on = had.client.state != PURR_SESSION_OFFLINE || purr_run_held || purr_run_room_first || purr_run_hosting
                 || purr_run_consensus_room == CONSENSUS_OPENING;
    purr_run_had = !on ? PURR_RUN_HAD_NONE : purr_run_guest && !had.server ? PURR_RUN_HAD_ANOTHERS : PURR_RUN_HAD_OWN;
    purr_run_had_unplayed = purr_run_held ? purr_run_held_port == PURR_START_UNPLAYED
                                          : purr_run_session && purr_session_watches(purr_run_session);
    purr_run_cancel_open();
    purr_run_held = purr_run_held_room = purr_run_room_first = false; // A start held back goes with the game it was of
    purr_run_begun.on = false;
    purr_run_hosting_leave();
    purr_run_travel_drop();
    purr_run_record_end();
    purr_session_destroy(purr_run_session);
    purr_run_consensus_room = CONSENSUS_OUT;
    purr_run_consensus_failure[0] = '\0';
    purr_platform_consensus_finish(); // Its goodbye reaches the relay, or its seat waits for a player who left
    purr_platform_room_finish();
    purr_run_session = NULL;
    purr_run_room[0] = purr_run_room_region[0] = '\0'; // The next match's isn't known before its first frame
    purr_gate_destroy(purr_run_host_gate);
    purr_gate_destroy(purr_run_join_gate);
    purr_run_host_gate = purr_run_join_gate = NULL;
    purr_run_proof_wanted = false;
    purr_network_match_leave(&purr_run_network);
    if (purr_run_local) purr_run_game->local_free(purr_run_local);
    free(purr_run_local);
    free(purr_run_start);
    free(purr_run_kept_start);
    purr_run_local = NULL;
    purr_run_start = purr_run_kept_start = NULL;
    purr_run_dropped = false;
    purr_run_quit = false;
    purr_run_migrating_since = 0.0;
    memset(&purr_run_views, 0, sizeof purr_run_views); // What starts next has a first frame: no button was held before it
}

// The game's layout, which checkpoints are saved with and carried over by: a dev build's (its inspector's), or one
// purr run's library has; NULL for neither
static inline const purr_layout *purr_run_layout(void)
{
    const purr_host_game *game = purr_run_game;
    const purr_inspect_api *inspect = game->inspect ? game->inspect() : NULL;
    return inspect && inspect->layout ? inspect->layout : game->layout;
}

// The world of checkpoint `name`, carried over to this build, into `*world` (free it with free_world, then free()),
// and the player who saved it: false, having said why
static inline bool purr_run_checkpoint_world(const char *name, const bool force, void **world, int32_t *player)
{
    const purr_host_game *game = purr_run_game;
    const purr_layout *layout = purr_run_layout();
    if (!layout) {
        snprintf(purr_run_checkpoint_said, sizeof purr_run_checkpoint_said,
                 "checkpoints need a dev build; use purr run or purr build --dev");
        fprintf(stderr, "purr: %s\n", purr_run_checkpoint_said);
        return false;
    }
    purr_checkpoint_loaded loaded;
#ifdef __wasm__
    const uint32_t size = purr_web_checkpoint_copy(0u, name, NULL, 0);
    if (!size) { // Not here yet: asked for, and loaded as it comes (purr_run_checkpoints_poll)
        purr_web_checkpoint_fetch(0u, name);
        purr_run_checkpoint_coming = force ? 2 : 1;
        snprintf(purr_run_checkpoint_coming_name, sizeof purr_run_checkpoint_coming_name, "%s", name);
        snprintf(purr_run_checkpoint_said, sizeof purr_run_checkpoint_said, "Loading %s", name);
        return false;
    }
    void *bytes = size != UINT32_MAX ? malloc(size) : NULL;
    if (bytes) purr_web_checkpoint_copy(0u, name, bytes, size);
    else if (size == UINT32_MAX) { // Forgotten, so a later ask fetches it again
        char none;
        purr_web_checkpoint_copy(0u, name, &none, 0);
    }
    const bool ok = bytes && purr_checkpoint_unpack(bytes, size, name, layout, game->game, force, world, player, &loaded);
    if (!bytes) {
        loaded = (purr_checkpoint_loaded){0};
        snprintf(loaded.carried.failed, sizeof loaded.carried.failed,
                 size == UINT32_MAX ? "there's no checkpoint %s in the game's checkpoints folder; run the game with purr run --web"
                                    : "there wasn't enough memory for %s",
                 name);
    }
    free(bytes);
    if (!ok) {
#else
    if (!purr_checkpoint_load(purr_run_checkpoints, name, layout, game->game, force, world, player, &loaded)) {
#endif
        const bool scene = strncmp(loaded.carried.failed, "the scene ", 10) == 0;
        snprintf(purr_run_checkpoint_said, sizeof purr_run_checkpoint_said, "%s didn't load: %s", name, loaded.carried.failed);
        fprintf(stderr, "purr: checkpoint %s%s\n", purr_run_checkpoint_said,
                scene && !force ? "; use --force or `checkpoint force-load` to load the rest" : "");
        return false;
    }
    purr_checkpoint_words(&loaded, name, purr_run_checkpoint_said, sizeof purr_run_checkpoint_said);
    printf("purr: %s\n", purr_run_checkpoint_said);
    fflush(stdout);
    return true;
}

// Saves the match this machine's server runs as checkpoint `name`
static inline void purr_run_checkpoint_save(const char *name)
{
    const purr_host_game *game = purr_run_game;
    const purr_layout *layout = purr_run_layout();
    // As it is after the tick that's running, if one runs beside the frame
    const purr_server *server = purr_run_session && layout ? purr_session_server(purr_run_session) : NULL;
    const void *world = server ? purr_session_server_world(purr_run_session) : NULL;
    char why[200];
    if (!layout) {
        snprintf(purr_run_checkpoint_said, sizeof purr_run_checkpoint_said, "checkpoints need a dev build; use purr run or purr build --dev");
    } else if (!world) {
        snprintf(purr_run_checkpoint_said, sizeof purr_run_checkpoint_said,
                 "%s isn't saved: only the machine that hosts the match can save it", name);
    } else {
        const purr_session_status status = purr_session_status_of(purr_run_session);
        const uint32_t tick = status.client.server_tick;
        const int32_t player = purr_player_index(status.client.player);
#ifdef __wasm__
        // A page's go to purr, which keeps them in the game's folder: kept once it says so (purr_run_checkpoints_poll)
        uint32_t size = 0;
        uint8_t *bytes = NULL;
        if (purr_checkpoint_name_ok(name, why, sizeof why)) {
            bytes = purr_checkpoint_pack(layout, game->game, world, player, tick, &size);
            if (!bytes) snprintf(why, sizeof why, "there wasn't enough memory");
        }
        if (bytes) {
            purr_web_checkpoint_save(0u, name, bytes, size);
            free(bytes);
            snprintf(purr_run_checkpoint_saving, sizeof purr_run_checkpoint_saving, "%s", name);
            purr_run_checkpoint_saving_kind = 0;
            snprintf(purr_run_checkpoint_said, sizeof purr_run_checkpoint_said, "Saving %s, at tick %u", name, (unsigned)tick);
            return;
        }
#else
        if (purr_checkpoint_save(purr_run_checkpoints, name, layout, game->game, world, player, tick, why, sizeof why)) {
            snprintf(purr_run_checkpoint_said, sizeof purr_run_checkpoint_said, "Saved %s, at tick %u", name, (unsigned)tick);
            printf("purr: %s (%s/%s.checkpoint)\n", purr_run_checkpoint_said, purr_run_checkpoints, name);
            fflush(stdout);
            return;
        }
#endif
        snprintf(purr_run_checkpoint_said, sizeof purr_run_checkpoint_said, "%s isn't saved: %s", name, why);
    }
    fprintf(stderr, "purr: checkpoint %s\n", purr_run_checkpoint_said);
}

// Starts the game again from checkpoint `name` (`force`: what of it carries over), which it starts over from from now
// on; one that won't load leaves the match as it is. A checkpoint is the match's: the local state starts over, as at a
// full reload, and the game's local code makes it again from the match. "" starts fresh.
static inline void purr_run_checkpoint_go(const char *name, const bool force)
{
    if (name[0]) {
        void *world = NULL;
        int32_t player = -1;
        if (!purr_run_checkpoint_world(name, force, &world, &player)) return;
        purr_run_from_world = world; // purr_run_begin starts from it
        purr_run_from_player = player;
    }
    snprintf(purr_run_from, sizeof purr_run_from, "%s", name);
    purr_run_from_force = force;
    purr_run_end();
    purr_devices_consume(&purr_run_devices);
    purr_run_begin();
    if (!name[0]) {
        snprintf(purr_run_checkpoint_said, sizeof purr_run_checkpoint_said, "Started fresh");
        printf("purr: started fresh\n");
        fflush(stdout);
    }
}

// What a script asked of checkpoints, as a frame begins
static inline void purr_run_checkpoints_poll(void)
{
    uint32_t way = 0;
    char name[PURR_CHECKPOINT_NAME];
#ifdef __wasm__
    if (purr_run_checkpoint_saving[0]) {
        const uint32_t saved = purr_web_checkpoint_saved();
        if (saved) {
            char *said = purr_run_checkpoint_saving_kind ? purr_run_travel.said : purr_run_checkpoint_said;
            snprintf(said, sizeof purr_run_checkpoint_said, saved == 1u ? "Saved %s" : "%s isn't saved: "
                     "a web page can save only under purr run --web", purr_run_checkpoint_saving);
            printf("purr: %s\n", said);
            purr_run_recordings_listed_at = -1.0;
            purr_run_checkpoint_saving[0] = '\0';
        }
    }
    if (purr_run_travel.coming[0] && purr_web_checkpoint_copy(1u, purr_run_travel.coming, NULL, 0)) {
        snprintf(name, sizeof name, "%s", purr_run_travel.coming);
        purr_run_travel.coming[0] = '\0';
        purr_run_travel_replay(name);
    }
    if (purr_run_checkpoint_coming && purr_web_checkpoint_copy(0u, purr_run_checkpoint_coming_name, NULL, 0)) {
        const bool force = purr_run_checkpoint_coming == 2;
        purr_run_checkpoint_coming = 0;
        snprintf(name, sizeof name, "%s", purr_run_checkpoint_coming_name);
        purr_run_checkpoint_go(name, force);
    }
#endif
    while (purr_platform_checkpoint_asked(&way, name, sizeof name)) {
        if (way == 0u) purr_run_checkpoint_save(name);
        else purr_run_checkpoint_go(name, way == 2u);
    }
}

// Host migration (see purr_session_take_over). The machine that runs a match
// tells the server the room its players can meet in again; one whose match
// lost its server goes there, to take the match over or to join whoever did.
static inline void purr_run_migrate(void)
{
    purr_session *s = purr_run_session;
    char code[PURR_ROOM_CODE_LENGTH + 1] = "";
    char key[PURR_ROOM_KEY_LENGTH + 1] = "";
    // A match on the game's own network meets again where that network says
    if (purr_run_network.on) {
        purr_run_migrating_since = 0.0;
        purr_network_match_after(&purr_run_network, s, purr_run_now);
        return;
    }
    if (purr_session_status_of(s).server) {
        purr_platform_room_code(code, sizeof code);
        purr_platform_room_key(key, sizeof key);
        purr_session_set_room(s, code, key);
    }
    if (!purr_session_migrating(s, code, key)) {
        purr_run_migrating_since = 0.0;
        return;
    }
    if (purr_run_migrating_since == 0.0) {
        purr_run_migrating_since = purr_run_heard_now > 0.0 ? purr_run_heard_now : 1e-9;
        purr_platform_room_migrate(code, key);
        return;
    }
    purr_transport network;
    purr_address server;
    const int moved = purr_platform_room_migrated(&network, &server);
    if (moved == 1) {
        purr_session_take_over(s, network, purr_run_now);
    } else if (moved == 2) {
        purr_session_join(s, purr_run_conditioned(network), server, purr_run_now);
    } else if (moved == -2) {
        purr_session_fail(s, PURR_DISCONNECT_ENDED); // Its host ended it: the goodbye was lost
    } else if (moved < 0 || purr_run_heard_now - purr_run_migrating_since > 30.0) {
        purr_session_fail(s, PURR_DISCONNECT_TIMED_OUT);
    }
}

// Each channel's commands local code sent into the session, in order, until a
// channel is full there: the others go on, as a channel waits for nothing else
static inline void purr_run_send_commands(void)
{
    const purr_host_game *game = purr_run_game;
    if (!game->command || !game->command_sent) return;
    const bool watches = purr_session_watches(purr_run_session);
    for (uint32_t i = 0; i <= purr_game_command_channels(game->game); i++) {
        const uint32_t channel = purr_run_command_channel(i);
        const uint8_t *bytes;
        uint32_t size;
        while ((bytes = game->command(purr_run_local, channel, &size)) != NULL) {
            if (watches) { // Nobody here to send it
                char text[PURR_REFUSAL_BYTES];
                snprintf(text, sizeof text, "A command wasn't sent: %s", purr_command_refusal(PURR_COMMAND_UNPLAYED, false));
                purr_run_say(text);
                purr_run_discard_commands();
                return;
            }
            if (!purr_session_send_command(purr_run_session, bytes, size)) break;
            game->command_sent(purr_run_local, channel);
        }
    }
}

// The session's one recorder (purr_session_record), for both that record here: the file --record-match keeps, and
// the timeline of pausing and going back
static inline void purr_run_recorder_begin(void *user, const void *world, const uint32_t tick)
{
    (void)user;
    // This machine's player, where it has one yet, whose side a replay of the file shows
    if (purr_run_session) {
        purr_recording_set_player(purr_run_match_recording, purr_session_status_of(purr_run_session).client.player.id);
    }
    purr_recording_begin(purr_run_match_recording, world, tick);
    if (purr_run_travel.live) purr_timeline_begin(purr_run_travel.live, world, tick);
}

static inline void purr_run_recorder_tick(void *user, const uint32_t tick, const uint8_t *record, const uint32_t size,
                                          const void *world)
{
    (void)user;
    purr_recording_tick(purr_run_match_recording, tick, record, size);
    if (purr_run_travel.live) purr_timeline_tick(purr_run_travel.live, tick, record, size, world);
}

static inline void purr_run_recorder_verified(void *user, const uint32_t tick, const void *world, const purr_event_log *heard)
{
    (void)user;
    purr_timeline_follow(purr_run_travel.live, tick, world, heard);
}

static inline void purr_run_recorder_beside(void *user, const uint32_t tick, const uint32_t count, const void *const *worlds,
                                            const uint32_t *shards)
{
    (void)user;
    purr_timeline_follow_beside(purr_run_travel.live, tick, count, worlds, shards);
}

// The match's ticks a second, which a recording says it was made at
static inline uint32_t purr_run_travel_rate(void);

// Tells the session what records its match now: called as either starts or stops. Told again while a match runs, the
// timeline begins from its world as it is, and the file, which is at that world already, goes on.
static inline void purr_run_record(void)
{
    if (!purr_run_session) return;
    if (purr_run_match_record_path && !purr_run_match_recording) {
        char *path = purr_platform_players_file(purr_run_match_record_path); // Each player's own, in a run of several
        const uint32_t player = purr_session_status_of(purr_run_session).client.player.id;
        purr_run_match_recording = purr_recording_create(&(purr_recording_desc){.game = purr_run_game->game,
            .layout = purr_run_layout(), .tick_rate = purr_run_travel_rate(), .player = player, .path = path});
        free(path);
    }
    const bool file = purr_run_match_recording != NULL, live = purr_run_travel.live != NULL;
    const purr_session_recorder recorder = {.begin = purr_run_recorder_begin, .tick = purr_run_recorder_tick,
                                            .verified = live ? purr_run_recorder_verified : NULL,
                                            .beside = live ? purr_run_recorder_beside : NULL};
    purr_session_record(purr_run_session, file || live ? &recorder : NULL);
}

// The match is over (purr_run_end): the file --record-match was writing is ended whole. A match started after it
// in the same run goes to the next file.
static inline void purr_run_record_end(void)
{
    purr_recording_end(purr_run_match_recording);
    purr_side_end(purr_run_side_recording);
    purr_run_match_reloaded = false;
}

// The run is over: this player's side of what --record-match kept is said, once. False where it couldn't be written.
static inline bool purr_run_side_said(void)
{
    if (!purr_run_side_recording) return true;
    purr_side_end(purr_run_side_recording);
    purr_recording_status was;
    purr_side_status_of(purr_run_side_recording, &was);
    purr_side_destroy(purr_run_side_recording);
    purr_run_side_recording = NULL;
    if (was.failed) {
        fprintf(stderr, "purr: --record-match: %s: %s\n", was.path, was.why);
    } else if (was.files) {
        printf("purr: this player's side is saved in %s%s: %u frames, %llu bytes\n", was.path,
               was.files > 1u ? " and the files numbered before it" : "", (unsigned)was.ticks, (unsigned long long)was.bytes);
        fflush(stdout);
    }
    return !was.failed;
}

// The run is over: what --record-match kept is said, once. False where a file of it couldn't be written.
static inline bool purr_run_record_said(void)
{
    if (!purr_run_match_recording) return purr_run_side_said();
    purr_recording_end(purr_run_match_recording);
    purr_recording_status was;
    purr_recording_status_of(purr_run_match_recording, &was);
    purr_recording_destroy(purr_run_match_recording);
    purr_run_match_recording = NULL;
    purr_run_match_record_path = NULL; // Nothing after this is the run's
    if (was.failed) {
        fprintf(stderr, "purr: --record-match: %s: %s\n", was.path, was.why);
    } else if (!was.files) {
        fprintf(stderr, "purr: --record-match saved nothing, because this machine hosted no match; run it on the machine "
                        "that hosts\n");
    } else {
        printf("purr: the match is recorded in %s%s: %u ticks, %llu bytes, %llu of them for the starting world%s\n", was.path,
               was.files > 1u ? " and the files numbered before it" : "", (unsigned)was.ticks, (unsigned long long)was.bytes,
               (unsigned long long)was.start_bytes, was.files > 1u ? "s" : "");
        fflush(stdout);
    }
    const bool side = purr_run_side_said();
    return !was.failed && side;
}

// A frame of a match this machine's player is in, for its side of what --record-match keeps: what the frame's local
// code reads (purr_run_side_devices, as polled), how long it is and which tick it shows. A frame outside a match ends
// the file: the next match's is the next.
static inline void purr_run_side_frame(const purr_session_status *status, const purr_view_worlds *view, const float seconds,
                                       const char *room)
{
    if (!purr_run_match_record_path || purr_run_travel.replay) return;
    const uint32_t player = status->client.player.id;
    if (!view->current || !player) {
        purr_side_end(purr_run_side_recording);
        return;
    }
    if (!purr_run_side_recording) {
        char *path = purr_run_side_path(purr_run_match_record_path);
        char *own = path ? purr_platform_players_file(path) : NULL; // Each player's own, in a run of several
        purr_run_side_recording = purr_side_create(purr_run_game->game, purr_run_travel_rate(), own);
        free(own);
        free(path);
        if (!purr_run_side_recording) return;
    }
    // Static: a frame's devices are a few kilobytes, and nothing here runs twice at once
    static purr_side_frame frame;
    frame = (purr_side_frame){.tick = status->client.predicted_tick, .verified_tick = view->verified_tick,
                              .seconds = seconds, .alpha = view->alpha, .ping_ms = status->client.ping_ms,
                              .screen = purr_platform_screen_size(), .scale = 1.0f,
                              .server = status->server, .open = status->open, .devices = purr_run_side_devices};
    snprintf(frame.room, sizeof frame.room, "%s", room);
    purr_side_write(purr_run_side_recording, player, &frame);
}

// A frame of a recording shown with its player's side (--replay-side): the side's next frame says how long this one
// is and which tick it shows, and its devices are the ones this frame's code reads (purr_run_frame). The side's last
// frame is the run's last.
static inline bool purr_run_replay_side_step(float *seconds)
{
    purr_timeline *r = purr_run_travel.replay;
    if (!purr_run_replay_side || !r || !purr_run_travel.playing) return false;
    if (!purr_run_replay_side_more) {
        purr_run_travel.playing = false;
        return false;
    }
    purr_run_replay_side_frame = purr_run_replay_side_ahead;
    purr_run_replay_side_more = purr_side_next(purr_run_replay_side, &purr_run_replay_side_ahead);
    if (!purr_run_replay_side_more) purr_run_travel.playing = false; // After this frame
    const purr_side_frame *f = &purr_run_replay_side_frame;
    *seconds = f->seconds;
    // A player's machine runs ahead of its server: the last ticks it showed may be past the recording's last
    const uint32_t first = purr_timeline_first(r), last = purr_timeline_last(r);
    const uint32_t tick = f->tick < first ? first : f->tick > last ? last : f->tick;
    if (purr_timeline_world(r, tick)) purr_run_travel.replay_shown = tick;
    else purr_run_travel.playing = false; // A tick this build can't make
    static bool told;
    const purr_float2 screen = purr_platform_screen_size();
    if (!told && (f->screen.x != screen.x || f->screen.y != screen.y)) {
        told = true;
        fprintf(stderr, "purr: the side was recorded at %.0f by %.0f, but this run is %.0f by %.0f, so mouse and touch "
                        "positions may be off; use --size %.0f %.0f\n",
                (double)f->screen.x, (double)f->screen.y, (double)screen.x, (double)screen.y, (double)f->screen.x,
                (double)f->screen.y);
    }
    return true;
}

// The match's ticks a second, which a recording says it was made at
static inline uint32_t purr_run_travel_rate(void)
{
    return purr_run_rate();
}

// Players of other machines are in the match: it never stops for them
static inline bool purr_run_travel_background(void)
{
    return purr_run_session && purr_session_remote_players(purr_run_session) > 0u;
}

static inline void purr_run_travel_stop_replay(void)
{
    purr_timeline_destroy(purr_run_travel.replay);
    purr_run_travel.replay = NULL;
    purr_run_travel.playing = false;
    purr_run_travel.replay_name[0] = '\0';
    purr_event_log_clear(&purr_run_travel_events);
    purr_run_travel_heard_of = NULL;
}

// Ticks a replay's frame comes past at most with each of them heard: a jump further on, like one back, hears the tick
// it lands on alone (as inside another program: platform/src/embed.c)
#define PURR_RUN_TRAVEL_HEARD_MOST 64u

// What the frame showing a recording replayed hears: what each tick sent that the frames came past since the one they
// last showed, in order, as the machine that ran the match heard it (each run again: purr_timeline_heard). A tick
// shown again sends nothing again. Before the tick's world is asked for, which this may make another.
static inline void purr_run_travel_gather(void)
{
    purr_timeline *r = purr_run_travel.replay;
    if (!r || !purr_run_game->events) return;
    const uint32_t tick = purr_run_travel.replay_shown;
    const bool following = purr_run_travel_heard_of == r;
    if (following && purr_run_travel_heard_tick == tick) return;
    uint32_t from = tick;
    if (following && tick > purr_run_travel_heard_tick && tick - purr_run_travel_heard_tick <= PURR_RUN_TRAVEL_HEARD_MOST) {
        from = purr_run_travel_heard_tick + 1u;
    }
    for (uint32_t at = from; at >= from && at <= tick; at++) purr_timeline_heard(r, at, &purr_run_travel_events);
    purr_run_travel_heard_of = r;
    purr_run_travel_heard_tick = tick;
}

// Lets go of the recording (and of a pause, and a replay): before the code of the build that made its worlds goes
static inline void purr_run_travel_drop(void)
{
    const bool recorded = purr_run_travel.live && purr_run_session && purr_run_travel.recorded == purr_run_session;
    purr_timeline_destroy(purr_run_travel.live);
    purr_run_travel.live = NULL;
    if (recorded) purr_run_record(); // Without it from here: a file's recording goes on (--record-match)
    purr_run_travel.recorded = NULL;
    purr_run_travel.game = NULL;
    purr_run_travel.paused = purr_run_travel.step = false;
    purr_run_travel_stop_replay();
}

// Why the match can't pause now, "" when it can: a dev build's match that this machine runs
static inline const char *purr_run_travel_why(void)
{
    const purr_host_game *game = purr_run_game;
    if (purr_run_embedded || !game || !game->inspect) return "pausing needs a dev build";
    if (!purr_run_session) return "there's no match";
    if (game->game->shards) return "a sharded match can't pause";
    const purr_session_status status = purr_session_status_of(purr_run_session);
    if (!status.server) return status.client.state == PURR_SESSION_OFFLINE ? "there's no match" : "another machine hosts the match";
    if (!purr_run_travel.live || !purr_timeline_started(purr_run_travel.live)) return "the match hasn't started";
    return "";
}

// The match recorded while it's one this machine runs in a dev build, and a pause that can't last ended
static inline void purr_run_travel_follow(void)
{
    const purr_host_game *game = purr_run_game;
    const bool wanted = !purr_run_embedded && game && game->inspect && purr_run_session && !game->game->shards
                     && purr_session_status_of(purr_run_session).server;
    if (!wanted || (purr_run_travel.live && (purr_run_travel.recorded != purr_run_session || purr_run_travel.game != game->game))) {
        if (purr_run_travel.live || purr_run_travel.paused) {
            purr_timeline *replay = purr_run_travel.replay; // A recording replayed isn't the match's: it stays
            purr_run_travel.replay = NULL;
            purr_run_travel_drop();
            purr_run_travel.replay = replay;
        }
    }
    if (wanted && !purr_run_travel.live) {
        purr_run_travel.live = purr_timeline_create(&(purr_timeline_desc){.game = game->game, .jobs = purr_run_jobs(),
                                                                          .layout = game->layout});
        if (!purr_run_travel.live) return;
        purr_run_travel.recorded = purr_run_session;
        purr_run_travel.game = game->game;
        purr_run_record();
    }
    if (purr_run_travel.paused && purr_run_travel_why()[0]) purr_run_travel.paused = purr_run_travel.step = false; // It goes on
}

static inline uint32_t purr_run_travel_first(void)
{
    return purr_run_travel.live ? purr_timeline_first(purr_run_travel.live) : 0u;
}

static inline uint32_t purr_run_travel_last(void)
{
    return purr_run_travel.live ? purr_timeline_last(purr_run_travel.live) : 0u;
}

// The tick the frames show: the latest, but for an earlier one shown while paused
static inline uint32_t purr_run_travel_shown(void)
{
    const uint32_t last = purr_run_travel_last();
    return purr_run_travel.paused && purr_run_travel.shown < last ? purr_run_travel.shown : last;
}

// Pauses, or goes on: a recording replayed plays or stops
static inline void purr_run_travel_pause(const bool paused)
{
    if (purr_run_travel.replay) {
        const bool ended = purr_run_travel.replay_shown >= purr_timeline_last(purr_run_travel.replay);
        if (!paused && ended) purr_run_travel.replay_shown = purr_timeline_first(purr_run_travel.replay); // Again from its start
        purr_run_travel.playing = !paused;
        purr_run_travel.played = 0.0;
        return;
    }
    if (!paused) { // Going on from the latest
        purr_run_travel.paused = purr_run_travel.step = false;
        return;
    }
    if (purr_run_travel_why()[0] || purr_run_travel.paused) return;
    purr_run_travel.paused = true;
    purr_run_travel.step = false;
    purr_run_travel.shown = purr_run_travel_last();
}

// A tick on: the next one kept, or from the latest, the match's next tick (which goes by itself for other players)
static inline void purr_run_travel_forward(void)
{
    if (purr_run_travel.replay) {
        purr_run_travel.playing = false;
        if (purr_run_travel.replay_shown < purr_timeline_last(purr_run_travel.replay)
            && purr_timeline_world(purr_run_travel.replay, purr_run_travel.replay_shown + 1u)) purr_run_travel.replay_shown++;
        return;
    }
    if (!purr_run_travel.paused) return;
    if (purr_run_travel.shown < purr_run_travel_last()) purr_run_travel.shown++;
    else if (!purr_run_travel_background()) purr_run_travel.step = true;
}

// A tick back, if there's one before it
static inline void purr_run_travel_back(void)
{
    if (purr_run_travel.replay) {
        purr_run_travel.playing = false;
        if (purr_run_travel.replay_shown > purr_timeline_first(purr_run_travel.replay)
            && purr_timeline_world(purr_run_travel.replay, purr_run_travel.replay_shown - 1u)) purr_run_travel.replay_shown--;
        return;
    }
    if (!purr_run_travel.paused || !purr_run_travel.live) return;
    const uint32_t shown = purr_run_travel_shown();
    if (shown > purr_timeline_first(purr_run_travel.live) && purr_timeline_world(purr_run_travel.live, shown - 1u)) {
        purr_run_travel.shown = shown - 1u;
    }
}

// Tick `tick` shown, from the first to the last: made again by replaying where it isn't kept
static inline void purr_run_travel_show(const uint32_t tick)
{
    if (purr_run_travel.replay) {
        if (purr_timeline_world(purr_run_travel.replay, tick)) purr_run_travel.replay_shown = tick;
        purr_run_travel.playing = false;
        return;
    }
    if (!purr_run_travel.paused || !purr_run_travel.live) return;
    const uint32_t last = purr_run_travel_last();
    if (tick < purr_timeline_first(purr_run_travel.live) || tick > last) return;
    if (tick < last && !purr_timeline_world(purr_run_travel.live, tick)) return;
    purr_run_travel.shown = tick;
    purr_run_travel.step = false;
}

// The match goes on from the tick shown, for every machine in it: the ticks after it are let go
static inline void purr_run_travel_go_on(void)
{
    if (purr_run_travel.replay || !purr_run_travel.paused || !purr_run_travel.live) return;
    const uint32_t tick = purr_run_travel_shown();
    const void *world = purr_timeline_world(purr_run_travel.live, tick);
    if (!world || !purr_session_rewind(purr_run_session, world)) return;
    purr_timeline_cut(purr_run_travel.live, tick, purr_session_server_world(purr_run_session));
    purr_run_travel.paused = purr_run_travel.step = false;
    // A file's recording (--record-match) starts another file there: the ticks it has are of the match that was
    if (purr_run_match_recording) {
        purr_recording_end(purr_run_match_recording);
        purr_recording_begin(purr_run_match_recording, purr_session_server_world(purr_run_session),
                             purr_server_tick(purr_session_server(purr_run_session)));
    }
}

// The match's ticks so far, as a recording beside the checkpoints, named recording-<n>
static inline void purr_run_travel_save(void)
{
    purr_run_travel_follow();
    if (!purr_run_travel.live || !purr_timeline_started(purr_run_travel.live)) {
        snprintf(purr_run_travel.said, sizeof purr_run_travel.said, "Nothing's recorded: %s",
                 purr_run_travel_why()[0] ? purr_run_travel_why() : "the match hasn't started");
        return;
    }
    char name[PURR_CHECKPOINT_NAME];
    purr_run_next_name("recording", purr_run_recording_names, purr_run_recording_count, name);
    const uint32_t player = purr_run_session ? purr_session_status_of(purr_run_session).client.player.id : 0u;
    uint32_t size = 0;
    uint8_t *bytes = purr_timeline_save(purr_run_travel.live, purr_run_travel_rate(), player, &size);
    if (!bytes) {
        snprintf(purr_run_travel.said, sizeof purr_run_travel.said, "%s isn't saved: there wasn't enough memory", name);
        return;
    }
    const uint32_t ticks = purr_timeline_last(purr_run_travel.live) - purr_timeline_first(purr_run_travel.live);
#ifdef __wasm__
    purr_web_checkpoint_save(1u, name, bytes, size); // Kept once purr says so (purr_run_checkpoints_poll)
    snprintf(purr_run_checkpoint_saving, sizeof purr_run_checkpoint_saving, "%s", name);
    purr_run_checkpoint_saving_kind = 1;
    snprintf(purr_run_travel.said, sizeof purr_run_travel.said, "Saving %s, %u ticks", name, (unsigned)ticks);
#else
    char why[200];
    if (purr_checkpoint_write(purr_run_checkpoints, name, ".recording", bytes, size, why, sizeof why)) {
        snprintf(purr_run_travel.said, sizeof purr_run_travel.said, "Saved %s, %u ticks", name, (unsigned)ticks);
        printf("purr: %s (%s/%s.recording)\n", purr_run_travel.said, purr_run_checkpoints, name);
        fflush(stdout);
        purr_run_recordings_listed_at = -1.0;
    } else {
        snprintf(purr_run_travel.said, sizeof purr_run_travel.said, "%s isn't saved: %s", name, why);
        fprintf(stderr, "purr: recording %s\n", purr_run_travel.said);
    }
#endif
    free(bytes);
}

// Recording `name` replayed in the match's place, from its first tick, playing: the match this machine runs pauses
// meanwhile, but for other machines' players, for whom it goes on. A recording of another layout isn't replayed.
static inline void purr_run_travel_replay(const char *name)
{
    char why[200] = "";
    uint32_t size = 0;
    uint8_t *bytes = NULL;
#ifdef __wasm__
    const uint32_t coming = purr_web_checkpoint_copy(1u, name, NULL, 0);
    if (!coming) { // Not here yet: asked for, and replayed as it comes (purr_run_checkpoints_poll)
        purr_web_checkpoint_fetch(1u, name);
        snprintf(purr_run_travel.coming, sizeof purr_run_travel.coming, "%s", name);
        snprintf(purr_run_travel.said, sizeof purr_run_travel.said, "Loading %s", name);
        return;
    }
    if (coming == UINT32_MAX) {
        char none;
        purr_web_checkpoint_copy(1u, name, &none, 0);
        snprintf(why, sizeof why, "there's no recording %s in the game's checkpoints folder", name);
    } else if ((bytes = malloc(coming)) != NULL) {
        purr_web_checkpoint_copy(1u, name, bytes, coming);
        size = coming;
    } else {
        snprintf(why, sizeof why, "there wasn't enough memory");
    }
#else
    bytes = purr_checkpoint_read(purr_run_checkpoints, name, ".recording", &size, why, sizeof why);
#endif
    purr_timeline_about about = {0};
    purr_timeline *r = bytes ? purr_timeline_load(&(purr_timeline_desc){.game = purr_run_game->game, .jobs = purr_run_jobs(),
                                                                        .layout = purr_run_game->layout},
                                                  bytes, size, &about, why, sizeof why)
                             : NULL;
    free(bytes);
    if (!r) {
        snprintf(purr_run_travel.said, sizeof purr_run_travel.said, "%s isn't replayed: %s", name, why);
        fprintf(stderr, "purr: recording %s\n", purr_run_travel.said);
        return;
    }
    purr_run_travel_stop_replay();
    if (!purr_run_travel_background() && !purr_run_travel.paused && !purr_run_travel_why()[0]) { // At the latest
        purr_run_travel.paused = true;
        purr_run_travel.step = false;
        purr_run_travel.shown = purr_run_travel_last();
    }
    purr_run_travel.replay = r;
    purr_run_travel.about = about;
    snprintf(purr_run_travel.replay_name, sizeof purr_run_travel.replay_name, "%s", name);
    purr_run_travel.replay_shown = purr_timeline_first(r);
    purr_run_travel.playing = true;
    purr_run_travel.played = 0.0;
    snprintf(purr_run_travel.said, sizeof purr_run_travel.said, "Replaying %s%s", name,
             about.other_layout ? ", recorded by a build with a different layout, so its ticks aren't checked"
             : about.other_build ? ", recorded by another build, so its ticks may differ" : "");
}

// A new build takes over (reload_library.inc's reload_before, while the old one's code is still loaded): one of the
// same layout keeps the recording and a replay, their worlds its to show and free from now on, and the pause;
// another, or a full reload, lets go of them, and the match goes on
static inline void purr_run_travel_reload(const purr_host_game *old, const purr_host_game *next)
{
    // A file's recording (--record-match) ends with the build that made its ticks: the next build's go to another
    // file, begun with its next frame (purr_run_travel_seconds)
    if (purr_run_match_recording && next) {
        const purr_inspect_api *inspect = next->inspect ? next->inspect() : NULL;
        purr_recording_set_game(purr_run_match_recording, next->game, inspect && inspect->layout ? inspect->layout : next->layout);
        purr_run_match_reloaded = true;
    }
    if (next && next->game->hash == old->game->hash) {
        purr_timeline_set_game(purr_run_travel.live, next->game);
        purr_timeline_set_game(purr_run_travel.replay, next->game);
        purr_timeline_set_layout(purr_run_travel.live, next->layout); // The old build's description goes with its code
        purr_timeline_set_layout(purr_run_travel.replay, next->layout);
        if (purr_run_travel.live) purr_run_travel.game = next->game;
        return;
    }
    purr_run_travel_drop();
}

// What the frame gives the match: its own length, or paused, none but a step's, to just past the next tick; with
// other machines' players, its own length all the same. A recording replayed plays on by the frame's.
static inline float purr_run_travel_seconds(const float seconds)
{
    if (purr_run_match_reloaded) { // --record-match: the build that took over, from the world it took
        purr_run_match_reloaded = false;
        purr_run_record();
    }
    purr_run_travel_follow();
    purr_timeline *r = purr_run_travel.replay;
    if (r && purr_run_travel.playing && !purr_run_replay_side) { // With a player's side, its frames say the tick
        const uint32_t rate = purr_run_travel.about.tick_rate ? purr_run_travel.about.tick_rate : purr_run_travel_rate();
        purr_run_travel.played += purr_is_finite_d((double)seconds) && seconds > 0.0f ? (double)seconds : 0.0;
        if (purr_run_travel.played > 0.25) purr_run_travel.played = 0.25; // A frame that took long doesn't race on
        while (purr_run_travel.played * rate >= 1.0 && purr_run_travel.replay_shown < purr_timeline_last(r)) {
            purr_run_travel.played -= 1.0 / rate;
            if (!purr_timeline_world(r, purr_run_travel.replay_shown + 1u)) {
                purr_run_travel.playing = false;
                break;
            }
            purr_run_travel.replay_shown++;
        }
        if (purr_run_travel.replay_shown >= purr_timeline_last(r)) purr_run_travel.playing = false;
    }
    if (!purr_run_travel.paused || purr_run_travel_background()) return seconds;
    const bool step = purr_run_travel.step && purr_run_travel_shown() == purr_run_travel_last();
    purr_run_travel.step = false;
    if (!step) return 0.0f;
    purr_run_travel.shown = purr_run_travel_last() + 1u; // ...where the frames go, as the step is the latest
    return (float)(purr_session_until_tick(purr_run_session) + 1e-6);
}

// The world the frame's views see in the match's place: a recording's tick replayed, or one of the match's earlier
// ticks while paused there. NULL for the match as it is.
static inline const void *purr_run_travel_world(void)
{
    if (purr_run_travel.replay) return purr_timeline_world(purr_run_travel.replay, purr_run_travel.replay_shown);
    if (!purr_run_travel.paused || !purr_run_travel.live || purr_run_travel.shown >= purr_run_travel_last()) return NULL;
    return purr_timeline_world(purr_run_travel.live, purr_run_travel.shown);
}

// After a frame of an earlier tick: what its views sent or asked for goes nowhere
static inline void purr_run_travel_discard(void)
{
    const purr_host_game *game = purr_run_game;
    void *local = purr_run_local;
    if (game->command && game->command_sent) {
        uint32_t size;
        for (uint32_t i = 0; i <= purr_game_command_channels(game->game); i++) {
            const uint32_t channel = purr_run_command_channel(i);
            while (game->command(local, channel, &size)) game->command_sent(local, channel);
        }
    }
    purr_session_request request;
    void *start = calloc(1, game->game->start_size ? game->game->start_size : 1u);
    while (start && game->take_request(local, &request, start)) {}
    free(start);
}

// The machine slept (purr_platform_slept): it was gone from its match all the
// while, as a phone that went to the background is, so it leaves a match
// other machines can be in, as Session.Leave does: one it joined, one it was
// moving to, or one it runs that's open or has others in it. Their match goes
// on without it, through host migration where the game has it. A match it
// runs alone and closed (single-player) goes on where it stopped, as nobody
// waited for it.
static inline void purr_run_slept(void)
{
    const purr_session *s = purr_run_session;
    const purr_session_status status = purr_session_status_of(s);
    char code[PURR_ROOM_CODE_LENGTH + 1], key[PURR_ROOM_KEY_LENGTH + 1];
    const bool others = status.server ? status.open || purr_session_remote_players(s) > 0
                                      : status.client.state != PURR_SESSION_OFFLINE || purr_session_migrating(s, code, key);
    if (others || purr_run_hosting) purr_run_request(&(purr_session_request){.kind = PURR_REQUEST_LEAVE}, NULL);
}

// The gates' turn in a frame, before what reads through them: a player who isn't let in leaves the match, with why
static inline void purr_run_gates(void)
{
    if (purr_run_opening.phase == OPEN_INITIAL) {
        const purr_session_request request = purr_run_opening.request;
        purr_run_cancel_open();
        purr_run_request(&request, NULL); // The embed has now supplied its authentication mode.
    }
    if (purr_run_opening.joins && !purr_session_watches(purr_run_session)) purr_run_cancel_open(); // The match it was to join is over
    if (purr_run_opening.phase != OPEN_IDLE) {
        if (purr_run_opening.phase != OPEN_ACCEPTED && purr_run_heard_now >= purr_run_opening.deadline) {
            purr_run_deny_open(purr_run_opening.joins ? "Identifying this player took too long. Try again."
                                                      : "Host authentication timed out. Try opening the room again.");
        } else if (purr_run_opening.phase == OPEN_READY &&
                   purr_session_status_of(purr_run_session).client.state == PURR_SESSION_CONNECTED) {
            purr_run_opening.phase = OPEN_PROVE;
            purr_run_opening.deadline = purr_run_heard_now + PURR_GATE_SECONDS;
            purr_run_proof_wanted = true;
        } else if (purr_run_opening.phase == OPEN_ACCEPTED && purr_run_opening.joins) {
            const char *message;
            const purr_disconnect_reason why = purr_session_play_here(purr_run_session, &message);
            if (why) purr_run_deny_as(why, message);
            else purr_run_cancel_open();
        } else if (purr_run_opening.phase == OPEN_ACCEPTED) {
            purr_run_request(&purr_run_opening.request, NULL);
            purr_run_cancel_open();
        }
    }
    purr_gate_update(purr_run_host_gate, purr_run_now);
    purr_gate_update(purr_run_join_gate, purr_run_now);
    if (purr_gate_asked(purr_run_join_gate)) {
        purr_run_proof_wanted = purr_run_who == PURR_RUN_CHECKED;
        if (!purr_run_proof_wanted)
            purr_gate_fail(purr_run_join_gate, "The server checks its players, but this build of the game has no "
                                               "authenticator. Build the game with the same settings as the server.");
    }
    const char *why = purr_gate_denied(purr_run_join_gate);
    if (!why) return;
    char message[PURR_MESSAGE_BYTES];
    snprintf(message, sizeof message, "%s", why);
    purr_run_proof_wanted = false;
    purr_run_hosting_leave();
    purr_session_fail_message(purr_run_session, PURR_DISCONNECT_DENIED, message);
    purr_gate_destroy(purr_run_join_gate);
    purr_run_join_gate = NULL;
}

// A frame up to its session's update
static inline void purr_run_frame_begin(const float frame_seconds)
{
    // A recording shown with its player's side: the frame is as long as the player's was
    float seconds = frame_seconds;
    purr_run_replay_side_on = purr_run_replay_side_step(&seconds);
    if (purr_run_session) purr_run_checkpoints_poll(); // Before anything of the frame reads the match
    const purr_host_game *game = purr_run_game;
    purr_run_begun.on = true;
    purr_run_begun.seconds = seconds;
    purr_run_begun.measured_netcode = purr_platform_netcode_wanted();
    purr_run_begun.began = purr_run_begun.measured_netcode ? purr_time_now_ns() : 0;
    purr_run_reporting = purr_run_report_path && ++purr_run_report_frames > purr_run_report_warmup;
    // Ticks and views say how long their systems and views took only while a report or the embed's window takes it
    purr_profile *measured = purr_run_reporting || purr_run_profiling ? &purr_run_profile : NULL;
    purr_platform_jobs_profile(measured);
    purr_run_alone.profile = measured;
    purr_run_views.profile = measured;
    if (purr_run_reporting) purr_profile_report_begin(&purr_run_report, &purr_run_profile, purr_run_report_frames);
    purr_platform_poll(&purr_run_devices);
    if (purr_run_input) purr_run_input(&purr_run_devices);
    if (purr_run_replay_side_on) purr_run_devices = purr_run_replay_side_frame.devices; // ...and reads what theirs read
    if (purr_run_match_record_path) purr_run_side_devices = purr_run_devices;
    // Paused, the match gets no time but a step's (purr_run_travel)
    const float match_seconds = purr_run_travel_seconds(seconds);
    purr_run_frame_now += match_seconds;
    const float update_seconds = purr_run_frame_now > purr_run_now ? (float)(purr_run_frame_now - purr_run_now) : 0.0f;
    if (purr_run_frame_now > purr_run_now) {
        purr_run_heard_now += purr_run_frame_now - purr_run_now - purr_stood_still(purr_run_now, purr_run_frame_now);
        purr_run_now = purr_run_frame_now;
    }
    if (purr_run_reporting) purr_profile_report_mark(&purr_run_report, PURR_FRAME_INPUT);
    // A script's leave and rejoin, in a run of several players, as the frame's poll had them
    for (purr_players_action action; (action = purr_platform_players_action()) != PURR_PLAYERS_NONE;) {
        const purr_session_request again = purr_run_joined;
        if (action == PURR_PLAYERS_LEAVE) purr_run_request(&(purr_session_request){.kind = PURR_REQUEST_LEAVE}, NULL);
        else if (again.kind) purr_run_request(&again, NULL);
        else fprintf(stderr, "purr: player %u can't rejoin, because it never joined a match\n", (unsigned)purr_platform_player());
    }
    // Before the session's update, which would otherwise go on as if no time had passed
    if (!purr_run_embedded && purr_platform_slept()) purr_run_slept();

    purr_session *s = purr_run_session;
    const uint32_t timeout = purr_session_timeout(s); // 0 where the network says who it lost: a stop is worth a word still
    if (update_seconds > (float)(timeout ? timeout : PURR_TIMEOUT_DEFAULT)) {
        const purr_session_status was = purr_session_status_of(s);
        if (was.server ? purr_session_remote_players(s) > 0 : was.client.state == PURR_SESSION_CONNECTED) {
            purr_run_stood = update_seconds;
            purr_run_stood_room = purr_session_hostless(s);
            purr_run_stood_most = purr_run_stood_room ? 0u : timeout;
        }
    }
    // Existing visual errors age before this update adds fresh corrections.
    if (game->age_views) game->age_views(purr_run_local, update_seconds, purr_session_ease_seconds(s) * purr_run_smoothing);
    game->frame_time(purr_run_local, match_seconds);
    // A room joined that isn't one, or whose host can't be reached, fails now
    // rather than timing out. One whose host left (PurrLay sends the players
    // away), where the match can change hands, waits to now instead.
    if (purr_platform_players_failed()) {
        purr_session_fail(s, PURR_DISCONNECT_FAILED);
    } else if (purr_platform_room_failed()) {
        char why[PURR_MESSAGE_BYTES]; // The room it's from goes with the match
        snprintf(why, sizeof why, "%s", purr_platform_room_why());
        if (!purr_run_hosting_joined) purr_run_hosting_leave(); // A dedicated server's room, not the session's yet: closed, so it's said once
        purr_session_room_lost(s, why); // A player in the match hears its host left; a host, or one joining, why it failed
    }
    // What the match's ticks send, for the game's local handlers: asked for
    // before the update, so the session records from its first tick
    if (game->events) {
        purr_session_events(s);
        purr_session_hears_verified(s, purr_run_hears_verified || game->game->waits_for_verified);
    }
    purr_run_consensus_update();
    purr_network_match_update(&purr_run_network, purr_run_registered());
    purr_run_gates();
    if (purr_run_hosting) {
        purr_hosting_client_update(purr_run_hosting, purr_run_now);
        const purr_hosting_result result = purr_hosting_client_result(purr_run_hosting);
        if (result == PURR_HOSTING_ACCEPTED && !purr_run_hosting_joined) {
            purr_session_join(s, purr_hosting_client_transport(purr_run_hosting),
                              purr_hosting_client_address(purr_run_hosting), purr_run_now);
            purr_run_hosting_joined = true;
        } else if (result != PURR_HOSTING_PENDING && result != PURR_HOSTING_ACCEPTED) {
            const purr_disconnect_reason disconnected = purr_run_hosting_joined && result == PURR_HOSTING_NOT_FOUND
                ? PURR_DISCONNECT_ENDED : result == PURR_HOSTING_TIMED_OUT ? PURR_DISCONNECT_TIMED_OUT
                : result == PURR_HOSTING_DENIED ? PURR_DISCONNECT_DENIED : result == PURR_HOSTING_FULL ? PURR_DISCONNECT_FULL
                : result == PURR_HOSTING_WRONG_VERSION ? PURR_DISCONNECT_WRONG_BUILD
                : PURR_DISCONNECT_FAILED;
            const char *reason = disconnected == PURR_DISCONNECT_ENDED ? "The match ended."
                               // Its envelope carries no parts: the plain sentence
                               : result == PURR_HOSTING_WRONG_VERSION ? "Different simulation: the server's build of the game is not this machine's. "
                                                                        "Build both from the same sources with the same purr."
                               : result == PURR_HOSTING_DENIED ? purr_disconnect_sentence(PURR_DISCONNECT_DENIED)
                               : result == PURR_HOSTING_FULL ? "The server is full. Try again later."
                               : result == PURR_HOSTING_NOT_FOUND ? "No match has that ID. Check the address."
                               : result == PURR_HOSTING_TIMED_OUT ? "The server didn't answer. Check its address."
                               : "The server couldn't read the request to join.";
            fprintf(stderr, "purr: dedicated server: %s\n", reason);
            purr_run_hosting_leave();
            purr_session_fail_message(s, disconnected, reason);
        }
    }
}

static inline int purr_run_frame(void *user, const float frame_seconds)
{
    (void)user;
    if (!purr_run_begun.on) purr_run_frame_begin(frame_seconds);
    purr_run_begun.on = false;
    const float seconds = purr_run_begun.seconds;
    const bool measured_netcode = purr_run_begun.measured_netcode;
    const purr_host_game *game = purr_run_game;
    purr_session *s = purr_run_session;
    purr_event_log *heard = game->events ? purr_session_events(s) : NULL;
    const uint64_t update_began = measured_netcode ? purr_time_now_ns() : 0;
    // Asked every frame, as a reload can bring the setting or take it away
    purr_session_set_alongside(s, !purr_run_beside && (purr_run_alongside || game->game->ticks_alongside));
    purr_session_update(s, purr_run_now);
    purr_run_consensus_sent();
    // A join refused because the joiner's build is another, said once a joiner where a host's messages go: here,
    // and the embed's log for the other program's (purr/embed.h), which says them itself
    for (uint32_t n = purr_run_embedded ? 0u : purr_run_refused_builds(); n; n--) fprintf(stderr, PURR_RUN_REFUSED_LINE "\n");
    char stood[PURR_RUN_STOOD_BYTES];
    if (!purr_run_embedded && purr_run_stood_still(stood, sizeof stood)) fprintf(stderr, "%s\n", stood);
    char missed[PURR_RUN_MISSED_BYTES];
    if (!purr_run_embedded && purr_run_missed_events(missed, sizeof missed)) fprintf(stderr, "%s\n", missed);
    { // The ticks that ran beside frames and ended since the last one: the last of them, for the report
        uint32_t ended;
        const uint64_t ns = purr_session_alongside_ns(s, &ended);
        if (purr_run_reporting && ended != purr_run_alongside_ended) purr_profile_report_alongside(&purr_run_report, (double)ns * 1e-6);
        purr_run_alongside_ended = ended;
    }
    const uint64_t update_ns = measured_netcode ? purr_time_now_ns() - update_began : 0;
    purr_run_migrate();
    purr_session_event event;
    while (purr_session_next_event(s, &event)) {
        if (event.kind == PURR_SESSION_REPLACED_EVENT) { // Left for another: forgotten, with no Disconnected
            if (game->match_over) game->match_over(purr_run_local);
            continue;
        }
        const bool connected = event.kind == PURR_SESSION_CONNECTED_EVENT;
        purr_run_dropped = !connected && event.reason != PURR_DISCONNECT_LEFT && event.reason != PURR_DISCONNECT_FAILED &&
                           event.reason != PURR_DISCONNECT_ENDED && event.reason != PURR_DISCONNECT_KICKED &&
                           event.reason != PURR_DISCONNECT_BANNED && event.reason != PURR_DISCONNECT_DENIED;
        // A Consensus room is joined again by the player's choice, whose seat it keeps two minutes
        if (purr_run_in_consensus() && purr_run_joined.kind != PURR_REQUEST_CONNECT) purr_run_dropped = false;
        purr_run_connects += connected;
        if (connected) game->connected(purr_run_local);
        else game->disconnected(purr_run_local, event.reason, event.message);
    }
    const purr_session_status status = purr_session_status_of(s);
    // A dedicated server can admit a player the match then refuses. Once the session detaches
    // its endpoint, release the admission and its room before publishing this frame's status.
    if (purr_run_hosting_joined && status.client.state == PURR_SESSION_OFFLINE) purr_run_hosting_leave();
    // What a page that plays at a slow connection makes up the rest of (purr.js: `Purr.lag`), once
    // this machine is in the match: the round trips of joining one aren't like a match's
    const bool in_match = !status.server && status.client.state == PURR_SESSION_CONNECTED;
    purr_platform_room_ping(in_match ? (int32_t)status.client.ping_ms : -1, status.client.answer_ms);
    char room[PURR_NETWORK_ADDRESS_BYTES] = "";
    if (status.open || !status.server) { // A closed room isn't one to join
        if (purr_run_hosting && purr_run_hosting_joined)
            snprintf(room, sizeof room, "%s/%llu", purr_run_hosting_endpoint,
                     (unsigned long long)purr_hosting_client_match(purr_run_hosting));
        else if (purr_run_network.on) {
            purr_network_match_address(&purr_run_network, room);
            if (purr_run_supplied_consensus) purr_platform_consensus_hide(room);
        } else if (purr_run_consensus_room == CONSENSUS_IN) purr_platform_consensus_code(room, sizeof room);
        else if (purr_platform_players()) purr_platform_players_code(room, sizeof room);
        else purr_platform_room_code(room, sizeof room);
    }
    const uint32_t session_state = purr_run_hosting && !purr_run_hosting_joined ? PURR_SESSION_CONNECTING : status.client.state;
    game->set_session(purr_run_local, session_state, status.client.player, status.client.ping_ms, status.server,
                      status.open, room);
    if (game->set_invite) { // A link to this page on the web, the room's code elsewhere
        char invite[PURR_INVITE_BYTES];
        purr_platform_room_invite(room, invite, sizeof invite);
        game->set_invite(purr_run_local, invite);
    }
    memcpy(purr_run_room, room, sizeof purr_run_room);
    purr_run_room_region[0] = '\0';
    if (room[0] && (purr_run_consensus_room == CONSENSUS_IN || (purr_run_supplied_consensus && purr_run_network.on)))
        purr_platform_consensus_region(purr_run_room_region, sizeof purr_run_room_region);
    if (game->set_region) game->set_region(purr_run_local, purr_run_room_region);
    if (purr_run_reporting) purr_profile_report_mark(&purr_run_report, PURR_FRAME_MATCH);

    // Views run at the frame rate, the match blended between its last two ticks
    purr_view_worlds view = purr_session_view(s);
    purr_run_side_frame(&status, &view, seconds, room);
    if (purr_run_unblended || purr_run_travel.paused) {
        view.previous = view.verified_previous = NULL;
        view.alpha = view.verified_alpha = 1.0f;
    }
    // Paused at an earlier tick: its world. A recording's: what its ticks sent first
    purr_run_travel_gather();
    const void *earlier = purr_run_travel_world();
    if (earlier) view.current = view.verified = earlier;
    if (earlier && purr_run_travel.replay && purr_run_replay_side_on) {
        // With the player's side: blended between its two ticks as their machine blended them, and the confirmed
        // world the one their machine had by then. Worlds the recording keeps, so each stays as the next is asked for.
        purr_timeline *r = purr_run_travel.replay;
        const purr_side_frame *side = &purr_run_replay_side_frame;
        const uint32_t shown = purr_run_travel.replay_shown, first = purr_timeline_first(r);
        if (shown > first && side->tick == shown && !purr_run_unblended) {
            view.previous = purr_timeline_world(r, shown - 1u);
            view.alpha = view.previous ? side->alpha : 1.0f;
        }
        const uint32_t confirmed = side->verified_tick < first ? first : side->verified_tick > shown ? shown : side->verified_tick;
        const void *verified = purr_timeline_world(r, confirmed);
        if (verified) view.verified = verified;
    }
    if (earlier && purr_run_travel.replay) { // Its views see the recording's player as this machine's
        const uint32_t player = purr_run_travel.about.player;
        // ...and with that player's side, the session as their machine had it
        const purr_side_frame *side = purr_run_replay_side_on ? &purr_run_replay_side_frame : NULL;
        game->set_session(purr_run_local, PURR_SESSION_CONNECTED, player ? purr_player_from_index((int32_t)player - 1) : (purr_player_id){0},
                          side ? side->ping_ms : 0, side ? side->server : true, side && side->open, side ? side->room : "");
        if (game->set_region) game->set_region(purr_run_local, ""); // Which a recording doesn't keep
    }
    const void *match = view.current;
    // The devices as the frame's views read them: what went down and up since the last frame
    purr_views_begin(&purr_run_views, &purr_run_devices);
    purr_run_views.jobs = purr_platform_worker_jobs(); // One core's too: a worker's work never holds a frame
    // What the match sent since the last frame: its local handlers run first
    if (heard) game->events(purr_run_local, heard);
    if (purr_run_travel.replay && purr_run_travel_events.count) { // ...and a recording's, as its player's machine would
        game->events(purr_run_local, &purr_run_travel_events);
        purr_event_log_clear(&purr_run_travel_events);
    }
    // The views' parallel loops take the pool's threads, as a tick's do (purr/jobs.h)
    const purr_engine *const engine = purr_engine_of(game->game);
    const purr_jobs *const loops_before = engine->loops_enter(purr_run_views.jobs);
    if (game->frame_shards) { // A sharded match's other shards this machine follows, beside its home's
        purr_view_worlds more[PURR_SESSION_VIEWS];
        uint32_t shards[PURR_SESSION_VIEWS];
        const uint32_t n = purr_session_views(s, more, shards, PURR_SESSION_VIEWS);
        game->frame_shards(more, n < PURR_SESSION_VIEWS ? n : PURR_SESSION_VIEWS);
    }
    purr_run_tweaks_poll(game); // The tweaks' values purr run worked out since: this machine's copy and the match's
    game->frame(match, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha, purr_run_local, &purr_run_views);
    engine->loops_leave(loops_before);
    purr_session_mark_presented(s);
    if (earlier) purr_run_travel_discard(); // What its views sent or asked for goes nowhere
    // A recording shown to its end, or to a tick this build can't make: this was the run's last frame
    if (purr_run_match_replay_shown && purr_run_travel.replay && !purr_run_travel.playing && !purr_run_quit) {
        purr_run_quit = true;
        purr_platform_quit();
    }
    if (purr_run_reporting) purr_profile_report_mark(&purr_run_report, PURR_FRAME_VIEWS);
    if (measured_netcode) purr_run_netcode(&status, update_ns, purr_time_now_ns() - purr_run_begun.began);

    // The devices keep what happened for the next tick's sample: a key that
    // went down and up between two ticks, how far the mouse moved. Where no
    // tick can sample, that's this frame's alone: in a game with no input, and
    // while this machine is in no match, or isn't in it yet (connecting, or
    // finding one that changed hands). A match that starts later reads what's
    // held as it starts, never what was pressed before it.
    if (!game->sample_input || status.client.state != PURR_SESSION_CONNECTED) {
        purr_devices_consume(&purr_run_devices);
        if (game->input_taken) game->input_taken(purr_run_local);
    }

    purr_run_send_commands();
    purr_session_request request;
    purr_run_gathering = purr_run_in_consensus() && !game->main_is_local;
    while (game->take_request(purr_run_local, &request, purr_run_start)) purr_run_request(&request, purr_run_start);
    if (purr_run_gathering) {
        purr_run_gathering = false;
        if (purr_run_held && !(purr_run_holds && purr_run_holds(purr_run_held_start ? purr_run_kept_start : NULL)))
            purr_run_release_start(); // Nothing else holds it
    }
    // On a page, the next frame is the match's next tick
    purr_platform_next_frame(purr_session_until_tick(s));
    if (purr_run_reporting) purr_profile_report_end(&purr_run_report, &purr_run_profile);
    return PURR_KEEP_RUNNING;
}

// Runs `game` until its run ends (see purr/run.h).
_Noreturn static inline void purr_host_run(const purr_run_desc *desc, const purr_host_game *game)
{
    purr_run_game = game;
    if (game->assets) purr_platform_pack_ahead(); // Read while the run opens
    purr_run_open(desc);
    purr_run_load_assets();
    purr_run_begin();
    purr_platform_run(purr_run_frame, NULL);
}
