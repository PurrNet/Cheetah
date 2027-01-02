#pragma once

// Purr inside another program's frame loop (a game engine's), which has the
// window, draws and plays sound: the standard host's loop (purr/host.h), which
// the other program calls once a frame, handing it what its own window read.
// Everything else is the standard host's: the session, rooms, dedicated
// servers, host migration, local requests, commands and local handlers.
//
// One at a time: the host's state is the process's.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "purr/devices.h"
#include "purr/entity.h"
#include "purr/math.h"
#include "purr/network.h"
#include "purr/session.h"

typedef struct purr_host_game purr_host_game;
typedef struct purr_embed purr_embed;

// What another language binds against: a change to anything here that it lays
// out or calls changes the number, and purr_embed_abi says it.
#define PURR_EMBED_ABI 75u
uint32_t purr_embed_abi(void);

typedef struct purr_embed_desc {
    const purr_host_game *game; // A game linked in: purr/run.h's purr_host_game_api, or NULL with library_dir
    const uint8_t *pack;        // ...its pack of assets (purr_game_pack), copied, or NULL for a game with none
    size_t pack_size;
    int tick_rate;              // Ticks per second, over the game's tickRate setting; 0 for that
    int argc;                   // As main's (argv[0] the program). The match it begins with: --start for Main's on this
                                // machine, --host [port] for one others can join, --join <code> or --connect
                                // <address>; with none of them it's in no match until purr_embed_request or the game's
                                // own code starts or joins one. --no-player after --start or --host: this machine runs
                                // the match with no player of its own in it (purr_session_play), and shows it. Then
                                // --seed and --data-dir, --latency and --jitter (ms), --loss (percent) on a join,
                                // a sharded game's --shards and --shard-width, and --network
                                // (purr_embed_network_supply). With --network 1200 --consensus and --join the match is in a
                                // room the other program names (purr_embed_consensus_room), and --opens after it has
                                // this machine open that room: the join is held as a start is (start_held), and its
                                // match starts with this machine's opening. The matches it opens with no port and
                                // joins by a code are in PurrLay's Consensus rooms, opened in --region <name> or the
                                // nearest, or with --hosting player on the machine of the player who opens them. With
                                // --hosting dedicated they're a dedicated server's: this machine opens none, and a join or a
                                // connect with no match in its address asks the server for one. --hosting single is a game
                                // for one player: it opens, joins and connects to none.
                                // Invalid options are reported and skipped.
    char **argv;                // Read until purr_embed_destroy: a joiner whose host is gone looks there for --connect
    const char *game_name;      // Its folders' name when the game sets no appId; NULL for "game"
    const char *relay;          // Another relay's address; NULL for PURR_RELAY or the default
    // ...or the folder purr writes the game's libraries to (game-<n>, pack-<n>: purr unity), desktop only: the newest
    // is the game, and each newer one is swapped into the running match, as purr run's host does. A match on the
    // network the other program supplies (purr_embed_network_supply) goes on across it too, its `serial` and its
    // batches as they were; one on a network the game's own C registered starts over, that code being the build's.
    // A build that has to start the game over leaves this machine in what it was in: in no match where it was in none, in
    // a new match of its own where it ran one, and asking again for the one it had joined.
    const char *library_dir;
    // The PurrNet project a room on PurrLay belongs to, which its traffic is charged to: the
    // project's public key, as PurrNet's project link holds it; NULL for $PURR_PROJECT_KEY, or none: PurrLay's
    // anonymous development relay
    const char *project_key;
    // Every match of Main this machine starts of its own waits for the next purr_embed_frame or purr_embed_request, so
    // the other program can give its start an opening first (purr_embed_opening): the one the embed starts as it's
    // made (--start, or opened with --host), the game's Session.Start() and purr_embed_request's start of Main, and one
    // after a build that starts over; purr_embed_status.start_held says one waits. So does a join with a pass (a match a
    // studio's server made): whoever comes first opens that one's room, with the opening given. Another match joined, one
    // from a checkpoint and one started in another scene don't wait, nor does any in a game with no command or whose Main
    // is local.
    bool start_held;
    // What a developer does to make a build where library_dir has none, in the other program's words ("press Play or
    // use Project > Tools > Cheetah: Build"), said after "there's no build of the game in <library_dir> yet; "; NULL
    // for purr's own command (purr unity)
    const char *build_hint;
    // The other program is the editor its game is made in, and this is its Play mode: the match in a Consensus room is
    // changed from here too (purr_embed_match_field). Never for a build of the game
    bool editor;
} purr_embed_desc;

// One finger's event this frame, as purr/devices.h's purr_touch_event takes it.
typedef struct purr_embed_touch {
    uint32_t phase;  // purr_touch_phase
    uint32_t source; // The system's number for the finger while it touches
    float x, y;      // Logical pixels from the top left, y down
} purr_embed_touch;

#define PURR_EMBED_TOUCHES 32u

// What the other program's window read this frame, as a window of Purr's own
// would say it: the platform turns it into Devices, latching presses and
// adding up movement until a tick samples them, as for any window.
//
// A button is said twice: held as the frame reads it, and `pressed` where it
// went down since the last frame, let go again or not. One pressed and let go
// between two frames reads as held for this one, and one let go and pressed
// again as both (its `up` and its `down`), so neither is lost.
typedef struct purr_embed_input {
    uint8_t keys[16];       // Held keys, a bit each (1 << i % 8 in keys[i / 8]), in purr_keyboard's order
    float mouse_x, mouse_y; // Where the cursor is: logical pixels from the top left, y down
    float wheel_x, wheel_y; // This frame's scroll, y positive away from the user
    float moved_x, moved_y; // This frame's movement while the cursor is locked, y down
    uint32_t mouse_buttons; // A bit each, in purr_mouse's order: left, right, middle, back, forward
    bool mouse_locked;      // The window holds the cursor (the mouse's `locked` in Devices)
    bool gamepad;           // A gamepad is connected
    bool touchscreen;       // This machine has a touchscreen
    uint8_t pad_;
    float left_x, left_y, right_x, right_y; // Its sticks, -1 to 1, y down as gamepads report it
    float left_trigger, right_trigger;      // 0 to 1
    uint32_t gamepad_buttons; // A bit each, in purr_gamepad's order, the d-pad's after
    uint32_t text_count;      // Characters typed this frame, as Unicode code points
    uint32_t text[PURR_TEXT_MAX];
    uint32_t touch_count;     // This frame's touch events, in order
    purr_embed_touch touches[PURR_EMBED_TOUCHES];
    uint8_t keys_pressed[16]; // Went down since the last frame: as `keys`, `mouse_buttons` and `gamepad_buttons` are laid out
    uint32_t mouse_pressed;
    uint32_t gamepad_pressed;
} purr_embed_input;

_Static_assert(sizeof(purr_embed_input) == 236 + 16 * PURR_EMBED_TOUCHES && PURR_TEXT_MAX == 32u,
               "purr_embed_input has no padding the compiler adds, and the size other languages lay out");

// The session as purr_session_status says it, flat, with no padding the
// compiler adds, so another language lays it out the same on every platform.
typedef struct purr_embed_status {
    uint32_t state;          // purr_session_state
    uint32_t reason;         // purr_disconnect_reason: why its last match ended, while it is in none (and `message`)
    uint32_t player;         // This machine's player (purr_player_id.id: index + 1), 0 for none
    uint32_t ping_ms;        // The network's round trip to the server
    uint32_t verified_tick;  // Ticks the server has confirmed
    uint32_t predicted_tick; // Ticks run, predicted ones included
    uint32_t delay_ticks;    // Ticks this machine's input is delayed by
    // The times the server sent it the world again, by why, and the repairs it took in a world's place, each as
    // purr_client_status says it: `resyncs` after a confirmed tick came out otherwise on this machine, which has
    // the whole world (a fault: code that isn't deterministic, a world written from outside the simulation),
    // `world_resends` with nothing found wrong with its world (it fell more than four seconds behind, or the build
    // changed under the match; and every world sent again in a game whose players each see part of the world)
    uint32_t resyncs;
    uint32_t world_resends;
    uint32_t repairs;
    uint64_t sent_bytes;     // Bytes sent and received over networks so far
    uint64_t received_bytes;
    uint8_t server;          // This machine runs the server
    uint8_t open;            // ...and other machines can join it
    // 1 while a Consensus room opens, the match going on meanwhile; 2 in one, whose match has no host among its players
    uint8_t consensus;
    uint8_t purr_pad[1];
    char room[PURR_NETWORK_ADDRESS_BYTES]; // The code others join the match by, as Session.room says; "" for none
    char region[PURR_REGION_BYTES]; // Where the Consensus room it's in is, like "france", as Session.region says; "" for none
    // What was said with `reason`: a kick's or a ban's message, the words of a network that failed
    // (purr_embed_network_failed), "" for none. Both are the game's Disconnected's, for code no handler of the
    // game's reaches, from that event until this machine is in a match again. In a match, why it couldn't be opened to
    // others, or why one open on this machine's port has no room (purr_platform_room_why).
    char message[PURR_MESSAGE_BYTES];
    // The game asked to quit (Application.Quit): this program decides what that
    // is, such as ending itself, and the game goes on until it's destroyed
    uint8_t quit;
    // A start waits for its opening (purr_embed_desc.start_held): give it with purr_embed_opening before the next
    // purr_embed_frame or purr_embed_request, which start it. 1 for a match's start, and 2 for that of the Consensus
    // room the match this machine runs is being opened in, or left for with a pass: a new match in the scenes this one
    // has now
    uint8_t start_held;
    // The match the session is in or last was, counted (purr_session_generation, wrapping): it changes as
    // another is started, joined, or taken over, so the other program tells a match that ended and another began
    // from one that went on, even across a frame where it was in both
    uint16_t match;
    // Matches this machine has left, been sent out of or failed to join, counted (purr_session_status.disconnects,
    // wrapping): it goes up as the game's Disconnected is said, with `reason` and `message` beside it
    // (purr_embed_session_next has each one's own). A match left for another this machine starts or joins isn't counted
    uint32_t disconnects;
    // Predicted ticks it ran again in this match, after one went otherwise than it guessed (purr_client_status): what
    // predicting costs this machine beyond running each tick once
    uint32_t again_ticks;
    // The counts above as they go, a second: measured over the frames' last PURR_EMBED_RATE_SECONDS and more, and 0
    // until this match has had that long
    uint32_t sent_rate;      // Bytes a second
    uint32_t received_rate;
    uint32_t again_rate;     // Ticks a second
    uint32_t ahead_ticks;    // Ticks this machine has run past the last confirmed one
    // How far this machine is on its way into the match, 0 to 1, for a loading bar (purr_client_status): it never goes
    // back while one join lasts, and is 1 in the match
    float join_progress;
    uint8_t purr_pad_end[4];
} purr_embed_status;

#define PURR_EMBED_RATE_SECONDS 0.25

_Static_assert(sizeof(purr_embed_status) == 60 + PURR_NETWORK_ADDRESS_BYTES + PURR_REGION_BYTES + PURR_MESSAGE_BYTES + 36,
               "purr_embed_status has no padding the compiler adds");

// Starts the game, and the match its command line asks for or Main's, as
// purr/run.h does. NULL when one runs already, `desc` names no game, or its
// library_dir has no build of one that loads: each says why
// (purr_embed_problems).
purr_embed *purr_embed_create(const purr_embed_desc *desc);
void purr_embed_destroy(purr_embed *e);

// One frame: the devices from `input`, the session's update, connection
// events, local handlers, local requests and commands, then the views, for a
// screen of `width` by `height` logical pixels.
// `seconds` is the frame's length: the session's clock is their sum. Returns
// the seconds until the match next needs a frame.
double purr_embed_frame(purr_embed *e, float seconds, const purr_embed_input *input, float width, float height);

// For a program that carries the match's network itself (purr_embed_network_supply), before each purr_embed_frame, with what
// that frame is given. True where a player's inputs have to go out now, as the frame's ticks take so long that they'd reach
// the server too late after them: send what purr_embed_network_out gives. The frame then goes on from here, and takes no
// other time or input. False in every other frame, where nothing is done yet. Never for frames that run beside the program.
bool purr_embed_frame_first(purr_embed *e, float seconds, const purr_embed_input *input, float width, float height);

// The same frame on a thread of its own, so a slow one (ticks run again) doesn't hold up the program's: begin one,
// go on, and show it once purr_embed_frame_ready says it's done. `input` is copied. False where it isn't begun, and
// purr_embed_frame is to be called instead: on the web, on a machine of one core, and while the ticks a Consensus room
// had before this player came are run, which that thread is for then. No tick runs beside the views of a frame begun so
// (ticksAlongsideViews): the whole of it is beside the program's already.
// Until frame_ready has said so, every call here is safe from the program's own thread, and is of the frame before:
//   - purr_embed_view gives the packet it gave last, whose bytes stay as they are until the next one is taken;
//   - purr_embed_status_of says what it said as the frame began;
//   - purr_embed_command keeps the command, sent once the frame is done;
//   - purr_embed_edits_next has nothing to say until it is;
//   - any other waits for the frame first. That's correct, but the program's frame is held up: call it before begin.
// The game's own C (extern) and its views run on that thread.
bool purr_embed_frame_begin(purr_embed *e, float seconds, const purr_embed_input *input, float width, float height);
// Whether the frame begun is done: what's called from here on is of that frame. `wait`: waits until it is. True with none
// begun
bool purr_embed_frame_ready(purr_embed *e, bool wait);

// This machine's camera, which every input of the game carries, whatever its code reads: said
// before each frame that has one, and kept for the frames that have none and by a build that comes in. By one convention
// for every engine, which purr/player_camera.h says whole, with what is done with a number that can't be sent: where it
// is in the engine's own world, in metres; the degrees its turn has in YXZ order as one that looks along its +z, up its
// +y; the field of view up and down, in degrees; its width over its height; its planes, and half the height an
// orthographic one sees, in metres. A game whose input carries none takes none.
void purr_embed_player_camera(purr_embed *e, double x, double y, double z, double pitch, double yaw, double roll,
                              float field_of_view, float aspect, float near_clip, float far_clip, float half_height,
                              bool orthographic);

void purr_embed_status_of(const purr_embed *e, purr_embed_status *out);

// The frame's view packet (purr/embed_game.h says its bytes): what the game's
// views saw, blended between ticks. Valid until the next frame; NULL for a game
// built without it (purrc --embed). The events it carries are those heard since
// the last frame this was called for: the frames of a program that reads none
// for a while (a browser's tab in the background) keep theirs for the next one
// it reads, the latest PURR_HEARD_KEPT of them, and a line of the log says how
// many it didn't get.
const uint8_t *purr_embed_view(const purr_embed *e, uint32_t *size);

// What of the match the other program reads, which is all the view packet carries from the next frame on: `bits`
// has a bit for each of the schema's first `types` types (bit i of the 64-bit word i / 64), set for a component, a
// singleton or an event that's read. A component's local fields and a singleton's come with it; an event that isn't
// read isn't kept. The entities are always there, and so is any type past `types`. NULL or 0 types: everything,
// as before the first call. It's of the build running: a build laid out otherwise coming in (its types are numbered
// anew) brings everything back until this is called for it.
// `local`, as many bits, says which of this machine's local entities the packet carries, after the match's: those
// that have a component whose bit is set (the other program shows them, as a Unity view rule naming the component
// does), each with the components `bits` says, in, and outside, a match. NULL: none, as before the first call.
// `prefabs` has a bit for each of the game's first `prefab_count` prefabs (the schema's "prefabs", in its order): the
// packet carries the local entities that are the root of one whose bit is set, too (local code's Spawn or Scene.Load of
// it, as a Unity view rule naming the prefab shows). NULL or 0: none.
void purr_embed_view_want(purr_embed *e, const uint64_t *bits, uint32_t types, const uint64_t *local, const uint64_t *prefabs,
                          uint32_t prefab_count);

// Writes the last frame's view packet again, with what's read now: the same worlds, entities in the same places and
// events, so the other program can ask for a type the moment something of its reads it for the first time, without
// waiting a frame. purr_embed_view gives it. False where that frame's worlds aren't there to write from any more (a
// request or a time travel call since): the packet stays as it was, and the next frame's has what's read.
bool purr_embed_view_again(purr_embed *e);

// Of the last frame's view packet's events, those the other program can't show yet, as what shows the entity isn't there
// (its level is loading): by their places in EVENTS, rising. The next frame's packet has them again, first, as they were
// (flags 4: heard again), their entity's place in it theirs then, and so on until they aren't said here. Called for each
// frame of theirs, and before the next one. All are let go with the match.
void purr_embed_hear_again(purr_embed *e, const uint32_t *events, uint32_t count);

// Whether anything of the other program's hears events once the server confirmed them (PURR_HEARD_VERIFIED) now. A server
// keeps those this machine has yet to hear, so that one that fell far behind the match hears them too, and keeps none for
// a machine that says nobody does. Until this is called, somebody may.
void purr_embed_hears_verified(purr_embed *e, bool hears);

// The last frame's view packet of `bits`' types alone (as purr_embed_view_want's), in a packet of its own: for a program
// that hands out where purr_embed_view's bytes are, which purr_embed_view_again moves, and first reads a type in the
// middle of a frame. The same worlds, with the entities at the rows they have there, and no events. What's read of the
// frames after it is purr_embed_view_want's to say, as it was. Valid until the next call. NULL where
// purr_embed_view_again would be false.
const uint8_t *purr_embed_view_more(purr_embed *e, const uint64_t *bits, uint32_t types, uint32_t *size);

// The state the last frame showed, whole, for a debugger (Unity's inspector): a packet as purr_embed_view's, of every
// type the schema has (as a NULL purr_embed_view_want says), every local entity that has any component or is a local
// prefab's root, and the match's world unblended (the tick itself, alpha 1, no previous): the latest tick's, or the
// tick time travel shows. It's a packet of its own: purr_embed_view's packet, what's read and the events it carries are
// as they were (no EVENTS section here, and no heard event is used up by it). Outside a match, or once that frame's
// worlds are gone (a request or a time travel call since), the local state alone, as a packet outside a match. What
// purr_embed_match_field changed of a match in a Consensus room is in it at once, before the room has it. Valid
// until the next call; NULL outside a running game or for a game built without purrc's --embed.
const uint8_t *purr_embed_inspect(purr_embed *e, uint32_t *size);

// Runs the game's [Embed] views, which its frames don't, on the last frame's worlds, local state and devices: for the
// other program to call after its own views of the frame, once they've written local state for them
// (purr_embed_local_value or purr_embed_local_field), and to show what they made that same frame. When `entities` is
// non-NULL, per-entity [Embed] views run only on those `entity_count` entities; when NULL, on every matching entity.
// When `rebuild` is true, writes that frame's view packet again (as purr_embed_view_again); when false, leaves the
// packet untouched so the caller can read back only changed fields via purr_embed_read_local_field. A package's: the
// Animator's solves the goals a Unity [View] sets this way. False, with nothing run, for a game with none, or where
// purr_embed_view_again would be (a request or a time travel call since the frame).
bool purr_embed_late_views(purr_embed *e, const purr_entity *entities, uint32_t entity_count, bool rebuild);

// Runs the game's native pass `pass` (its [Embed(n)] views, 1 to purr_embed_view_passes), which its frames don't, on the
// last frame's worlds, local state and devices, and writes that frame's view packet again (as purr_embed_view_again),
// so what the pass wrote of local fields is in it: for the other program to call between passes of its own views, once
// they've written what they wrote of local state (purr_embed_local_value or purr_embed_local_field). The C# lowering's
// [View, Native] that comes after a plain [View]. False, with nothing run, for a pass the game hasn't, or where
// purr_embed_view_again would be (a request or a time travel call since the frame).
bool purr_embed_view_pass(purr_embed *e, uint32_t pass);

// How many native passes the running game has (its highest [Embed(n)]): 0 for none, or with no game running.
uint32_t purr_embed_view_passes(const purr_embed *e);

// The last frame's view packet of the world the server has confirmed (blended between its confirmed ticks as the
// frame's verified views see it), laid out as purr_embed_view's and carrying what it carries, without events: for a
// [Verified] value of the other program's own views. Written each time it's asked, into a buffer of its own, which the
// next call or purr_embed_destroy takes back. NULL where purr_embed_view_again would be false, or outside a match.
const uint8_t *purr_embed_view_verified(purr_embed *e, uint32_t *size);

// The game's schema, as JSON: its types as its C lays them out (purr/layout.h),
// which are the packet's and the commands', with what they are, its enums,
// commands, prefabs and scenes. Valid until a new build comes in; NULL for a game
// built without purrc's --embed.
const char *purr_embed_schema(const purr_embed *e, uint32_t *size);

// What the game and the host said, for the other program to show where its own messages go (Unity's Console): the
// game's Debug.Log, from whichever thread said it, and what went wrong on the host's side (a build that didn't load,
// an argument left out). One line a call, in the order said, until false: ask once a frame until then. What it points
// at is valid until the next call. It's the process's, as stderr is, where all of it still goes: `e` may be NULL.
// More than 256 KiB between two frames' askings is left out, a last line saying so. A web program keeps none: its
// page's console has it. A program shows a line by its `weight`; `kind` is for one that counts builds.
typedef enum purr_embed_weight {
    PURR_EMBED_LINE,    // As the game's own Debug.Log lines are
    PURR_EMBED_WARNING, // Something to know of or mend, which stops nothing (in Unity an error can pause the editor)
    PURR_EMBED_ERROR,   // Something to mend
    PURR_EMBED_QUIET,   // Nothing to mend: said where the program shows progress, and not among its messages
} purr_embed_weight;

typedef enum purr_embed_log_kind {
    PURR_EMBED_LOG_GAME = 1,    // Debug.Log
    PURR_EMBED_LOG_PROBLEM = 2, // The host's: something went wrong
    // A new build of the game took over (purr_embed_desc.library_dir) and the match went on with it: the line
    // says what was carried over where the build lays its data out otherwise...
    PURR_EMBED_LOG_RELOADED = 3,
    // ...or the game started over with it, and the line says why
    PURR_EMBED_LOG_STARTED_OVER = 4,
    // The host's word about what went past with nothing broken: a join of another build turned away, a frame of over 5
    // seconds in a match with others. A warning's weight, not an error's (in Unity an error can pause the editor, and a
    // stranger's Join would)
    PURR_EMBED_LOG_NOTICE = 5,
    // An error of the game's code that it ran past, said once where it is (purr/debug.h's purr_debug_missed): a
    // use of a reference the code didn't test, which named nothing. An error's weight, as Unity's own exception
    PURR_EMBED_LOG_GAME_ERROR = 6,
} purr_embed_log_kind;

typedef struct purr_embed_said {
    uint32_t weight;  // purr_embed_weight
    uint32_t kind;    // purr_embed_log_kind
    uint32_t size;    // The text's length in bytes
    // Where a line of the game's or an error of its code was said: the Purr file as the game was compiled (`#line`'s;
    // for a game of C#, the lowered Purr, whose map says which C# line wrote it) and its line. "" and 0 for a line of
    // the engine's own or of a game compiled with its names stripped
    uint32_t line;
    const char *text; // UTF-8 and a NUL
    const char *file;
} purr_embed_said;
bool purr_embed_log_next(purr_embed *e, purr_embed_said *out);
// Everything said so far that is an error, a line each, taken as purr_embed_log_next takes it (what is none is let
// go of): why purr_embed_create gave NULL. "" for nothing. Valid until the next call of either.
const char *purr_embed_problems(purr_embed *e);

// Which purr built this host, as text that stays where it is (a literal): the games' libraries it loads from
// purr_embed_desc.library_dir have to say the same (purr/host.h's PURR_HOST_LIBRARY_MADE_BY), and one that says
// another isn't loaded, with a problem in purr_embed_log_next saying what to do. The process's, said before
// purr_embed_create: the host purr builds for Unity says it as it's loaded, so the other program never calls this.
// NULL, or never said, takes any library. A game linked in (purr_embed_desc.game) isn't checked: one build made both.
void purr_embed_made_by(const char *made_by);

// Which purr built this host, as the host said itself (purr_embed_made_by): the text every game's library it loads
// says too. For a program that loads a game's library itself and hands the embed its table
// (purr_embed_desc.game, which the embed takes as its own build's and doesn't check): that program asks the
// library's PURR_HOST_LIBRARY_MADE_BY and this, and starts no game where they differ, as the two were laid out by
// two purrs. NULL where the host never said: one that was linked with its game, a page's program.
const char *purr_embed_built_by(void);

// Asks the host to look for a newer build in library_dir on its next frame instead of waiting for its tenth-of-a-second
// poll: an editor that just finished building the game calls this so the match takes it in on the very next frame. No-op
// where the game is linked in.
void purr_embed_reload_check(purr_embed *e);

// Edits shared with everyone in the match, for a program an editor or a dev server runs beside `purr edits`, their one
// tool (compiler/cli/edits.c): lines go from here to it and back, whose words are purr/share.h's.
// A program shipped to players never calls these, and has none of it.
//
// What the match has to say to the tool, a line at a time until the next call: NULL for nothing more, this frame, and
// while one runs beside the program (purr_embed_frame_begin), so ask between two of those too. The
// first is `begin`, once others can be in the match: until then there's no need of a tool. Beside purr/share.h's,
// `took <why>`: the build put where `from` said went in, or didn't, with why.
const char *purr_embed_edits_next(purr_embed *e);
// ...and a line the tool answered, for this match:
//   share <machine> <answer>  Edits are shared from now on and across matches (purr_share_create)
//   say <word> ...            purr_share_take_line's
//   from <folder>             Newer builds are taken from there, as game-1, game-2 and on, and no longer from library_dir:
//                             what purr makes there is held back until every machine has the same. The build that runs
//                             goes on. With no folder, from library_dir again, whose newest is taken on the next frame
//                             unless it is, byte for byte, the one that runs. The folder outlives the frame after that,
//                             as the build that ran from it may be open until then.
//   look                      A new one is there (purr_embed_reload_check)
// False for any other, which is the program's own to do: what its person is asked and told, and a page's builds.
bool purr_embed_edits_take(purr_embed *e, const char *line);

// A match that goes on in another program, as a page's new build is one, in the room it is in: what the next needs
// beside the checkpoint (purr_embed_checkpoint_save_bytes) for the others to find it there as they left it. Until the
// next call; NULL outside a room.
const uint8_t *purr_embed_carry(purr_embed *e, uint32_t *size);
// ...and in the next program, whose page kept the room: a match the last one had joined is joined again, as the same
// player, and one it hosted goes on from the checkpoint loaded next, open in the same room, whose players come back to
// it. False where the bytes aren't that, for this game.
bool purr_embed_carried(purr_embed *e, const uint8_t *bytes, uint32_t size);
// The inputs last set (purr_embed_local_value by an input's type) for the next program, which a build that comes in there
// has by itself: until the next call; NULL where none was set
const uint8_t *purr_embed_input_kept(purr_embed *e, uint32_t *size);
// ...and in the next program, before its first frame. False for bytes that aren't such inputs'
bool purr_embed_input_again(purr_embed *e, const uint8_t *bytes, uint32_t size);

// Only development hosts export this. The UTF-8 reply lasts until the next call.
// Modes 1-3 take the text up to the caret. Only run, submit and shortcut may send a command.
// Submit prefixes the reply with '+' (success), '!' (keep input for correction) or '=' (save bindings).
// Dump/restore use one F-key and command per line. Restoring never evaluates a line.
enum purr_console_mode {
    PURR_CONSOLE_RUN, PURR_CONSOLE_HINT, PURR_CONSOLE_NEXT, PURR_CONSOLE_PREVIOUS,
    PURR_CONSOLE_UP, PURR_CONSOLE_DOWN, PURR_CONSOLE_SUBMIT, PURR_CONSOLE_OPEN,
    PURR_CONSOLE_SHORTCUT, PURR_CONSOLE_DUMP, PURR_CONSOLE_RESTORE,
    // Register "Type.Method float value", clear the host table, or remember a successful local submission.
    // RUN/SUBMIT/SHORTCUT can return ~Type.Method followed by one newline per canonical argument.
    PURR_CONSOLE_LOCAL, PURR_CONSOLE_CLEAR_LOCALS, PURR_CONSOLE_LOCAL_OK,
    // The keys that open the host's console, by name with a space between: a shortcut can't be on one, as it would
    // never run. Names that aren't F1 to F12 change nothing, and "" is none. The host says it again of each program
    PURR_CONSOLE_KEYS
};
const char *purr_embed_console(purr_embed *e, const char *line, uint32_t mode);

// A command from the other program, as local code's Send: `type` its type's
// place in the schema, sent to the entity `target_birth`/`target_lineage`
// (zeros for none: entity.Send against Send), `value` its bytes as the schema
// lays them out; a command's text and lists follow its value, as the view
// packet's STRINGS lays them out (purr/embed_game.h), each field holding its
// entry's place + 1. False, saying why in purr_embed_refused, where it isn't
// sent: this machine is in no match or not in it yet, a type that's no
// command, bytes that aren't its, text that isn't UTF-8, a command too big to
// send, or a channel already holding PURR_COMMAND_QUEUED unsent commands.
// Earlier commands stay queued.
bool purr_embed_command(purr_embed *e, uint32_t type, uint64_t target_birth, uint64_t target_lineage, const void *value,
                        uint32_t size);

// A command for the match this machine runs, said by the machine and not by a player: its handlers hear it with no
// player for its sender, and it's sent whether or not anyone plays here (--no-player). For a command the game marks
// [HostOnly] alone, which no other machine can send: what the program around the match does to it, as Unity's
// NetworkManager loads a scene. `type` and `value` as purr_embed_opening takes them. False where another machine runs
// the match, for a type that's no such command, or bytes that aren't its.
bool purr_embed_host_command(purr_embed *e, uint32_t type, const void *value, uint32_t size);

// Why the last purr_embed_command, _host_command, _opening, _request, _local_value, _local_field, _local_object, _match_field or _work
// did nothing, or the last purr_embed_work_result was REFUSED: "" where a call was taken. Of a request, the whole sentence, the call named as the game's own language writes it
// ("Session.Kick: another machine runs this match, so this does nothing. ..."). Of the others, what comes after the
// program's own name of the thing and a colon ("Fire wasn't sent: this machine is in no match. ..."). Valid until the
// next of those calls.
const char *purr_embed_refused(const purr_embed *e);

// A command the match's start opens with, while one is held (purr_embed_desc.start_held): its handlers run as the match
// starts, before anything of the start's, as the match's first player sent it, so a handler that loads scenes has
// them loaded before Main's EarlySpawned handlers run. `type` and `value` as purr_embed_command takes them, of a
// command with no text or lists, each after the last. Every machine starts the match so, as a player who joins it
// gets its world or its start. False where no start is held, for a type that's no such command, bytes that aren't its,
// or an opening that's full (PURR_START_OPENING bytes: a few dozen small commands).
bool purr_embed_opening(purr_embed *e, uint32_t type, const void *value, uint32_t size);

// Takes what the start held has been given to open with, for a dedicated server whose matches start with the same (its
// --opening <file>, whose bytes are these), into `out`, and lets the start go: nothing starts here. How many bytes there
// are, 0 for none and where no start is held. Where `room` is less, none is taken and the start is still held.
uint32_t purr_embed_opening_take(purr_embed *e, uint8_t *out, uint32_t room);

// An object of the other program's own into a field of the game's local state that's a UnityEngine.Mesh, a
// UnityEngine.Material or a UnityEngine.AudioClip: local fields alone, as the match holds none of them. `type` is the
// schema's type of the local fields (a component's, with the entity `birth`/`lineage` whose they are, or a
// singleton's, with zeros; or a component of the local entity `birth`/`lineage`, by its own type) and `offset` the
// field's place in it. `object` is the number the other program knows the object by, from 1, or 0 for none. The game
// reads nothing of it: its code hands the number back through the `extern` functions it calls, so which kind of
// object a number is, is the other program's to keep. The field keeps what it's given until the game or another call
// writes it, through hot reloads too, so the number stays that object's while the embed lives. False for a type or an
// offset that's no such field of the game's local state, or a game built without purrc's --embed.
bool purr_embed_local_object(purr_embed *e, uint32_t type, uint32_t offset, uint64_t birth, uint64_t lineage, uint32_t object);

// A value of the other program's into the game's local state, as its local code would write it: the whole of the
// local fields `type` (the schema's: a match component's, of the entity `birth`/`lineage`, or a match singleton's,
// with zeros), of one of the game's local singletons (its own type, zeros), or of a component of the local entity
// `birth`/`lineage` (the component's own type: all of a local entity's fields are local). `value` is laid out as the
// view packet lays that type out, `size` bytes with its text and containers after it as a command's are, each field
// holding its entry's place + 1, 0 for empty, or 0xFFFFFFFF to leave the field as it is (purr/embed_game.h,
// write_local, says the rest). The views of the next frame see it; a tick shown again by time travel has the local
// state its own views made, so it's written there too while one is shown, and not kept for later ones. A local
// entity is the one the last view packet carried: of the local state the frame showed (time travel's own, while it
// shows another tick), and of that one alone, as each local state's entities are its own. The fields
// purr/embed_game.h's write_local leaves alone keep what they have. By the input's type (the schema's "input", with
// zeros), it's the input this machine sends from the next tick on, in a match or before one, until it's set again: the
// game's Sample starts from it, and a bool set true since the last tick is true in the next. It's kept over a checkpoint
// and a build that comes in, by its fields' names as the match's state is; where that build's input is another, by the
// input's own name, it's let go, said once, and the other program sets the new one. False, with nothing
// written, for what isn't such local state or isn't laid out as it says, outside a running game, or for a game
// built without purrc's --embed.
bool purr_embed_local_value(purr_embed *e, uint32_t type, uint64_t birth, uint64_t lineage, const void *value, uint32_t size);

// Writes a single field at `offset` of the local state `type` (same types and tail layout as purr_embed_local_value),
// leaving all sibling fields untouched.
bool purr_embed_local_field(purr_embed *e, uint32_t type, uint32_t offset, uint64_t birth, uint64_t lineage, const void *value,
                            uint32_t size);

// Reads a single field at `offset` of the local state `type` of the last frame's local state (plain value bytes, UTF-8
// of a string, or elements side by side of a plain List<T>). Valid until the next call or purr_embed_destroy. Returns
// non-NULL with `*size == 0` for an empty list/string, and NULL on error or when the entity has no local state attached.
const uint8_t *purr_embed_read_local_field(purr_embed *e, uint32_t type, uint32_t offset, uint64_t birth, uint64_t lineage,
                                           uint32_t *size);

// Long work on the frame's worker threads, started by the other program (ABI 57): the game's `[Embed] local worker`s,
// the schema's "workers". A worker has copies of what it's given and nothing else, and what it returns is this
// machine's: nothing of it is the match's, and no tick waits for it. On a host with no threads it runs in the frame
// that would take its result.
typedef enum purr_embed_work_state {
    PURR_EMBED_WORK_UNKNOWN = 0, // No such work: never started, or ended
    PURR_EMBED_WORK_PENDING = 1, // Waiting for room or for a thread, or running
    PURR_EMBED_WORK_RESULT = 2,  // Done: its result is there to read
    PURR_EMBED_WORK_REFUSED = 3, // It never ran, or was stopped, and purr_embed_refused says why: bytes that aren't its
                                 // inputs' type's, or a game built again meanwhile whose worker takes or returns others
} purr_embed_work_state;

// Independent worker queue. Keep the game library loaded until purr_embed_destroy. Give its
// purr_host_library_shape() to reject an incompatible build. Returns NULL without a background
// pool or compiled workers. Pump from the host thread before reading completions.
purr_embed *purr_embed_workers_create(const purr_host_game *game, uint64_t shape);
void purr_embed_workers_frame(purr_embed *e);

// Starts the worker `worker` (its place in the schema's "workers") at `priority` (0 normal, 1 urgent, 2 background:
// Purr's WorkerPriority) with `value`, its inputs: the `size` bytes of its inputs' type as the schema lays them out,
// their text and containers after them as purr_embed_local_value takes them (NULL and 0 for a worker that takes
// nothing). The bytes are copied. A number unique within this queue, or 0 for an inactive handle, for
// a game built without purrc's --embed and for a worker the game hasn't, purr_embed_refused saying why. A game restored
// from a checkpoint starts what was pending again from the same inputs, and so does one that is built again and takes
// over, in its worker of the same name, where that takes and returns the same.
uint64_t purr_embed_work(purr_embed *e, uint32_t worker, uint32_t priority, const void *value, uint32_t size);
// The same of the worker named `worker` as a build before this one had it, `shape` the schema's of it there: for a page,
// whose next build is another program, to start in it what was pending in the one it replaces. Never 0 while the game
// runs: where this build has no such worker, or one that takes or returns others, purr_embed_work_result says so.
uint64_t purr_embed_work_again(purr_embed *e, const char *worker, uint64_t shape, uint32_t priority, const void *value,
                               uint32_t size);
// What became of it. With a result, `result` and `size` are a view packet of one SINGLETON section, the worker's
// result type's (its field `value` what the worker returned; no section for a worker that returns nothing), valid
// until purr_embed_work_end of this work or purr_embed_destroy. Results are taken at the end of purr_embed_frame.
purr_embed_work_state purr_embed_work_result(purr_embed *e, uint64_t work, const uint8_t **result, uint32_t *size);
// The next work that stopped being pending since this was last asked, each given once: 0 for none.
uint64_t purr_embed_work_next(purr_embed *e);
// Done with it: its result is freed and its number says nothing more. One still pending is abandoned: where it waits
// it never starts, and where it runs it stops at its next safe point.
void purr_embed_work_end(purr_embed *e, uint64_t work);
// Gives pending work another priority: one that waits for a thread joins the end of that priority's queue.
void purr_embed_work_priority(purr_embed *e, uint64_t work, uint32_t priority);

// What local code's Session calls do: PURR_REQUEST_START (`text` a scene's
// name in the schema, or NULL for Main's; `number` PURR_START_UNPLAYED for a match with no player of this machine's, which
// it runs and shows), _JOIN (`text` a room's code), _CONNECT (`text` an address, with
// `number` its port), _OPEN (on the port `number`, PURR_PORT_UNSAID for none said, and in a room), _CLOSE, _LEAVE, _END,
// _KICK_ALL (`text` its message), and _KICK, _BAN (`number` the player, as a purr_player_id's id, and `text`
// the message) and _UNBAN (`number` the player). Done at once, as purr_run_request does it, but for an
// open that waits for a start held. The request's number, never 0, which purr_embed_session_next says a _JOIN's, a
// _CONNECT's or an _OPEN's end by. 0 where it does nothing, purr_embed_refused saying why: what only the machine
// that runs the match can do (_CLOSE, _END, _KICK, _KICK_ALL, _BAN, _UNBAN) on another or in no match, a player who
// isn't there to be kicked, banned or let back in, an open while in another machine's match, a port that's none, a
// join with no text, a scene the game hasn't, or a kind it doesn't take. A join on a supplied consensus network with
// `number` 1 is of a room this machine opens, as --opens says it. One that did nothing is said as a warning where the
// game's messages go (purr_embed_log_next), as the same call in the game's own code is: the program says it nowhere else.
// But on a page, which takes no log: there the program says it, from purr_embed_refused.
uint32_t purr_embed_request(purr_embed *e, purr_session_request_kind kind, const char *text, uint32_t number);

// What became of this machine's session, for code of the other program's that no match reaches: a menu that waits for a
// join, a lobby that lists who is there. The game's own handlers hear their events of it; this is what that program tells
// its own code.
typedef enum purr_embed_session_kind {
    // This machine is in a match, its own or another's, and who is in it can be read (purr_embed_player_at). `number`:
    // its own player, 0 for a machine with none. Not again as the match changes hands
    PURR_EMBED_SESSION_CONNECTED = 1,
    // It left a match, was sent out of it or couldn't join one: `number` its purr_disconnect_reason and `text` the words
    // said with it (a kick's message, "" for none). A match left for another this machine starts or joins isn't one. Of an
    // open that was refused, why, and `ok`: this machine is in its match still, with who was in it
    PURR_EMBED_SESSION_DISCONNECTED = 2,
    PURR_EMBED_SESSION_ROOM = 3, // What others join the match by is `text` now: "" once it's closed, or this machine out of it
    // A player is in the match since, or no longer, on whichever machine: `number`, a purr_player_id's id. Confirmed: one
    // that is told of isn't taken back. Not those there as this machine came, and none as it goes
    PURR_EMBED_SESSION_JOINED = 4,
    PURR_EMBED_SESSION_LEFT = 5,
    PURR_EMBED_SESSION_HOST = 6, // The match changed hands: `number` is 1 on the machine that runs it now, and 0 on the others
    // A _JOIN, a _CONNECT or an _OPEN is over, that of purr_embed_request's number `request`. `ok`: this machine is in the
    // match, or others can join it, by `room` ("" for one open on a port alone, with why there's no room in `text`). Else
    // `number` is a purr_disconnect_reason (_LEFT where another call of Session's went in its place) and `text` why
    PURR_EMBED_SESSION_ASKED = 7,
} purr_embed_session_kind;

typedef struct purr_embed_session_event {
    uint32_t kind; // purr_embed_session_kind
    uint32_t number;
    uint32_t request;
    uint8_t ok;
    uint8_t purr_pad[3];
    char room[PURR_NETWORK_ADDRESS_BYTES];
    char text[PURR_MESSAGE_BYTES];
} purr_embed_session_event;

// The next of them, in the order they are to be told in: false for no more. Ask after each frame until then: what is
// told is how the session stands as it's asked, by what was told before.
bool purr_embed_session_next(purr_embed *e, purr_embed_session_event *out);
// Who is in the match, as purr_embed_session_next last told it: the number of the player at `place` from 0 on, the lowest
// first, and 0 past the last. None in no match.
uint32_t purr_embed_player_at(const purr_embed *e, uint32_t place);

// Packets: what the other program's own code on one player's machine tells that on others', outside the match (a voice
// chat's sound, a cursor). They may be lost, come twice or in another order, and no world or recording has them
// (purr_session_send_packet). Each is of a type, which a developer writes as a struct of their language's.
// The number of the type called `name` in full, whose fields `shape` names in their order with what each is: the same on
// every machine, and another as either changes. 0 for one whose number another type of the game has by chance, or past
// 256 of them, purr_embed_refused saying why. Asked once for each type the program sends or hears.
uint32_t purr_embed_packet_type(purr_embed *e, const char *name, const char *shape);
// The types this machine hears from now on, across matches, at most PURR_PACKET_TYPES: it's sent no others.
bool purr_embed_hear_packets(purr_embed *e, const uint32_t *types, uint32_t count);
// To the `count` players of `players`, each a purr_player_id's id, or to every other player with NULL: no players is
// nobody. False where it wasn't sent, purr_embed_refused saying why, which is a warning where the game's messages go too,
// once in a while.
bool purr_embed_send_packet(purr_embed *e, uint32_t type, const uint32_t *players, uint32_t count, const void *data, uint32_t size);
// The next that came, who sent it, its type and its size: NULL for no more. Its bytes last until the next call. Ask
// after each frame until then: one that waited two seconds, as while a page was hidden, is dropped.
const uint8_t *purr_embed_packet_next(purr_embed *e, uint32_t *sender, uint32_t *type, uint32_t *size);

// A few words for the other program's own windows, the same in each: "" where there's nothing to say, valid until the
// next call.
typedef enum purr_embed_words_kind {
    PURR_WORDS_SESSION,     // What this machine does in the match: "Hosting", "Joined as player 2, 40 ms", "Not in a match"
    PURR_WORDS_TRAVEL,      // Where time travel is: "Tick 41 of 60"
    // ...and what to know of it: why it can't pause the match, why the last recording wasn't shown, or what this build
    // makes otherwise than the recording shown
    PURR_WORDS_TRAVEL_NOTE,
} purr_embed_words_kind;
const char *purr_embed_words(purr_embed *e, purr_embed_words_kind kind);

// ---------------------------------------------------------------------------
// Time travel: a debugger's, for a match this machine runs (an editor's Play).
// A match is deterministic and its worlds are cheap to keep, so the embed
// keeps the worlds of its latest ticks and what went into every tick since the
// match started (its server's journal: inputs, joins and leaves, commands).
// Paused, the match runs no ticks and its local code waits, while the frames
// show a tick of it: the latest, or any kept one, through the views and the
// view packet as the other program reads them. A recording is
// those ticks as bytes, which replay on any machine with a build of the same
// data layout, each tick's world checked against the hash the server's had.
//
// With players of other machines in it, pausing never stops it for them: the
// match goes on behind what's shown (`background`), this machine's player as
// if it let go of everything, and going on shows its latest tick again.
//
// A match another machine runs is recorded here too where the game hides
// nothing from its players: this machine is sent all that goes into a tick,
// so its ticks since it joined are kept, made again, heard and saved as its
// own match's are (`followed` 3); it never stops for this machine, and isn't
// this machine's to take back. Where the game hides state, and in a Consensus
// room, which no machine runs, it has no journal here, so it's followed
// (`followed` 1) rather than recorded: the worlds of the latest ticks this
// machine had confirmed are kept, as it may have them (what its player may
// see, in a game that hides state), with what each tick sent. Pausing holds
// those ticks to show (the match going on behind, as above, and none of the
// ticks it runs meanwhile kept) and going on follows it again from its
// latest. It can't be stepped past what's kept, taken back or recorded from
// here: the machine that runs it does those. A sharded match is followed the
// same way wherever it runs, as its player has it: each tick the home
// shard's world with the worlds of the other shards it follows beside it,
// named by the home's tick (shards count alike). One this machine runs with
// nobody else in it really pauses and steps, every shard at once. A
// frame that shows another tick than the latest runs the views on a local
// state of their own, so the match's is as it was when it goes on, and what's
// pressed or sent there never reaches the match.

typedef enum purr_embed_travel_state {
    PURR_TRAVEL_OFF,    // Nothing kept: purr_embed_travel_keep wasn't given a time
    PURR_TRAVEL_NONE,   // No match it can pause (`why` says why), and no recording shown
    PURR_TRAVEL_LIVE,   // The match runs, recorded
    PURR_TRAVEL_PAUSED, // The match is paused, showing `shown`: or goes on behind it, with `background`
    PURR_TRAVEL_REPLAY, // Showing a recording (purr_embed_replay); the match, if any, is paused
} purr_embed_travel_state;

#define PURR_EMBED_TRAVEL_TEXT 128u

typedef struct purr_embed_travel {
    uint32_t state;      // purr_embed_travel_state
    uint32_t first;      // The first tick shown (the recording's start; tick n is the world after n ticks)...
    uint32_t kept;       // ...the first shown at once, the ones before made again from the start...
    uint32_t last;       // ...and the last: the match's latest, or the recording's last
    uint32_t shown;      // The tick the frames show
    uint32_t tick_rate;  // Ticks a second
    // Replaying: ticks replayed and checked so far; the first whose world wasn't the recording's, and its hashes
    // (the recording's `expected`, this build's `got`); the first this build couldn't replay at all; 0 for none
    uint32_t checked;
    uint32_t differs;
    uint32_t unreadable;
    uint8_t playing;     // Replaying: it goes on at the tick rate (purr_embed_pause false)
    // 0 for the same simulation, 1 for another simulation with the same layout. Both check tick hashes.
    // 2 for another layout: worlds carry over by name and their old hashes no longer apply
    // (`checked` stays at `first`, `differs` 0).
    uint8_t other_build;
    uint8_t background;  // Players of other machines are in the match: it goes on behind what's shown
    // Not a match this machine runs alone to record, 0. 1, 2: followed rather than recorded: the ticks this machine
    // had confirmed are kept and shown (`first` the first of them), and it can't be taken back or recorded from here.
    // 1: another machine's, in a game that hides state from its players, or a Consensus room's. 2: a sharded match,
    // here or elsewhere: each tick is its player's home shard's world with the other shards it followed beside it, and one this machine runs
    // alone really pauses and steps. 3: another machine's in a game that hides nothing, recorded here from what this
    // machine is sent, as its own would be (every tick since it joined, a recording to save), but not taken back
    uint8_t followed;
    uint64_t hash;       // The shown world's
    uint64_t expected, got;
    char why[PURR_EMBED_TRAVEL_TEXT];     // Why it can't pause the match now, "" when it can
    char refused[PURR_EMBED_TRAVEL_TEXT]; // Why the last recording given to replay wasn't, "" when it was
    // A recording of another layout shown (`other_build` 2): what didn't carry over by name. Fields both layouts
    // have whose type changed to one they don't convert to (they start at their defaults), entities no storage of
    // this build takes, and waiting tasks whose code changed
    uint32_t fields_reset;
    uint32_t entities_dropped;
    uint32_t tasks_dropped;
    uint32_t can; // What would do something now, for the buttons of a program's own window: PURR_TRAVEL_CAN_*, or-ed
} purr_embed_travel;

enum {
    PURR_TRAVEL_CAN_PAUSE = 1,     // purr_embed_pause, either way
    PURR_TRAVEL_CAN_BACK = 2,      // purr_embed_show of the tick before the one shown
    PURR_TRAVEL_CAN_STEP = 4,      // purr_embed_step
    PURR_TRAVEL_CAN_CONTINUE = 8,  // purr_embed_continue
    PURR_TRAVEL_CAN_SAVE = 16,     // purr_embed_recording
    PURR_TRAVEL_CAN_OPEN = 32,     // purr_embed_replay
};

_Static_assert(sizeof(purr_embed_travel) == 80 + 2 * PURR_EMBED_TRAVEL_TEXT,
               "purr_embed_travel has no padding the compiler adds");

void purr_embed_travel_of(const purr_embed *e, purr_embed_travel *out);

// Keeps the worlds of the last `seconds` of ticks, and records the match from
// its start, or from now for one that runs; 0 (the default) keeps nothing,
// letting go of what it kept and of a recording shown.
void purr_embed_travel_keep(purr_embed *e, float seconds);

// Pauses the match (true) where it can, or goes on (false) from its latest
// tick, whatever was shown. Showing a recording, it stops or plays that.
// False when there's nothing to pause or play.
bool purr_embed_pause(purr_embed *e, bool paused);

// Paused: one tick on. At the latest, the match runs its next tick at the
// next frame, with this machine's input then; before it (or with the match
// going on behind), the next tick is shown. A recording shows its next tick.
// Asked for in a match's first frames, before its first tick can run (the
// match starts with this machine's own player, a frame or two after it was
// made), the step is that first tick, in the frame it can run in; asked for
// again meanwhile, it's still one tick. False when it can't.
bool purr_embed_step(purr_embed *e);

// Paused or replaying: shows the world after `tick` ticks, from first to last.
// False outside them, or for a tick this build can't replay.
bool purr_embed_show(purr_embed *e, uint32_t tick);

// Paused: the match goes back to the tick shown and on from there, the ticks
// after it let go, for players of other machines too, whose worlds are sent
// again (purr_session_rewind). Which commands are in it stays as it was, so
// none comes twice. The recording goes on from there too. False when it's
// not paused, or showing a recording.
bool purr_embed_continue(purr_embed *e);

// Changes a field of the match for a debugger (Unity's inspector), on the machine that runs its server, or in a Consensus
// room on any whose player is in an editor (purr_embed_desc.editor) while all the others are too: the field at
// `offset` of `type` (the schema's: a match component's own type, of the entity `birth`/`lineage`, or a match
// singleton's, zeros), laid out as purr_embed_local_field's value is (its text and containers after it; a field of
// plain bytes is exactly its size). The world written is the tick shown while paused, else the latest; the match goes
// on from it as purr_embed_continue goes on (purr_session_rewind: players of other machines are sent the world again,
// and the recording keeps it as a jump), and a paused match stays paused, showing the changed tick, the ticks after it
// let go. The handlers that watch the field (Changed<...>, C#'s [OnChanged]) run as if a tick had changed it: the
// match's at once, on what's written, and each machine's local ones with its next frame. The game's components and
// singletons of the match and Transform are written so (purr/embed_game.h, edit_match_field); a local part's fields are
// purr_embed_local_field's. False, changing nothing and saying why in purr_embed_refused, while purr_embed_match_fixed has
// a reason, for what isn't such a field, or for bytes that aren't its.
// In a room the change goes to everyone, and is in each machine's match after the same tick, a moment from now: until then
// purr_embed_inspect has it already, on this machine. One given again before it's out replaces the last, so dragging a
// value sends as many as the room takes. It's lost, changing nothing anywhere, where somebody in no editor joins first.
bool purr_embed_match_field(purr_embed *e, uint32_t type, uint32_t offset, uint64_t birth, uint64_t lineage,
                            const void *value, uint32_t size);
// Why purr_embed_match_field can change nothing of the match now, for a debugger to show its fields as fixed with it: "the
// match has ended." and the like, "" where it can. Valid until the next call.
const char *purr_embed_match_fixed(purr_embed *e);

// The match's recording, from its start: bytes for purr_embed_replay, on this
// machine or another. Valid until the next call; NULL with nothing recorded.
const uint8_t *purr_embed_recording(purr_embed *e, uint32_t *size);

// Shows a recording (copied), from its first tick, paused: the match, if any,
// pauses until purr_embed_replay_end. Its ticks are made again with this
// build as they're shown, each world checked against the recording's. One a
// build of another data layout saved replays too where it says that layout
// (recordings do since version 2): its worlds carried over by name, its
// ticks unchecked (`other_build` 2). False, saying why in purr_embed_travel's
// `refused`, for bytes that aren't a recording, one of another data layout
// that can't be carried over, or a match that can't pause.
bool purr_embed_replay(purr_embed *e, const uint8_t *data, uint32_t size);

// Back to the match from a recording, paused where it was.
void purr_embed_replay_end(purr_embed *e);

// A match stopped and gone on with later, in this run of the program or another (Unity's Play ended and entered
// again). The file is a checkpoint (purr/checkpoint.h), as purr run's --from takes one.

#define PURR_EMBED_CHECKPOINT_TEXT 512u
#define PURR_EMBED_CHECKPOINT_LOST 256u

// What came of saving or loading one, for a program that says it in its own words, with the words of purr's for one
// that doesn't.
typedef struct purr_embed_checkpoint {
    uint32_t tick;             // The match's as it was saved, 0 where nothing was
    // Loaded in a build that lays its data out otherwise (`converted`): what didn't carry over by name. Fields both
    // have whose type changed to one they don't convert to (they start at their defaults), entities no storage of this
    // build takes, and waiting tasks whose code changed
    uint32_t fields_reset;
    uint32_t entities_dropped;
    uint32_t tasks_dropped;
    uint8_t converted;
    uint8_t reopen;            // Loaded, and the match was open to others: it's closed until it's opened again
    uint8_t purr_pad[2];
    char lost[PURR_EMBED_CHECKPOINT_LOST]; // "2 fields reset; 1 entity dropped with the scene Arena", "" for nothing
    char said[PURR_EMBED_CHECKPOINT_TEXT]; // "Saved <name>, at tick 41", "Loaded <name>, from tick 41, ...", or why not
} purr_embed_checkpoint;

_Static_assert(sizeof(purr_embed_checkpoint) == 20 + PURR_EMBED_CHECKPOINT_LOST + PURR_EMBED_CHECKPOINT_TEXT,
               "purr_embed_checkpoint has no padding the compiler adds");

// Saves the world of the match this machine's server runs, with its game's layout, its tick and this machine's
// player, as `folder`/`name`.checkpoint, the folder made. False where there's none to save (a match another machine
// runs, a build that describes no layout) or the file can't be written. `out` (NULL for a caller that doesn't ask) has
// what happened. A native program's.
bool purr_embed_checkpoint_save(purr_embed *e, const char *folder, const char *name, purr_embed_checkpoint *out);

// Starts the saved world in a new session at tick zero, closed unless launched to host, with this machine's player the one
// who saved it, carried over by names where this build lays its data out otherwise, as a hot reload carries one
// (purr/migrate.h). The local state starts over, as at a full reload, and what time travel kept goes. False, with the
// match left as it is, where the file isn't there or isn't a checkpoint, its world can't be carried over to this
// build, or the program was started to join another machine's match (--join, --connect). `out` has what was loaded
// and what carrying it over dropped, or why not.
bool purr_embed_checkpoint_go(purr_embed *e, const char *folder, const char *name, purr_embed_checkpoint *out);

// The same in memory (no filesystem, for a web page's hot reload): packs the match's world and layout into an owned
// buffer (valid until the next call or purr_embed_destroy; NULL where there's none to save) and loads/migrates a
// packed checkpoint from bytes (carried over by name via purr_migrate where this build lays its data out otherwise).
const uint8_t *purr_embed_checkpoint_save_bytes(purr_embed *e, uint32_t *size, purr_embed_checkpoint *out);
bool purr_embed_checkpoint_load_bytes(purr_embed *e, const uint8_t *bytes, uint32_t size, purr_embed_checkpoint *out);

// The app went to the background (true) or came back. A phone leaves its match
// there, which hands a match it hosted over where host migration is on, rather
// than going on unseen; desktop changes nothing.
void purr_embed_background(purr_embed *e, bool background);

// Where the match's time goes, for a window of the other program's that shows it (Unity's Profiler window): how long
// each system of a tick and each view of a frame took (purr/profile.h). Off until it's turned on, and nothing reads
// the clock while it's off. Turned off, what was measured is kept, and turned on again it goes on adding up.
void purr_embed_profile(purr_embed *e, bool on);

// What that window shows, worked out for it (purr/profile_window.h): the last `seconds` measured, or all since
// purr_embed_profile_clear (or the start) for 0, `size` bytes that stay until the next call or the embed's end; NULL
// before half a second of it. It is made again four times a second, and only while the profile is on, from the last 16
// seconds measured. Little-endian, packed; a text is u16 its bytes, then them:
//   u32 version (1), u32 a number that is another whenever what this gives is, u32 1 while no tick runs (a pause), 2
//   while the profile is off and 0 as the match goes on,
//   then of the span: u32 ticks, u32 the ones among them this machine ran again after a correction (a client's
//   rollback), u32 the rollbacks (moments it ran ticks again at), u32 frames, f64 seconds, f64 the systems'
//   milliseconds, f64 those of what follows them in a tick (structural changes, handlers, tasks), f64 those the ticks
//   run again took, systems and what follows together, f64 those the rollbacks took whole (the ticks run again, and
//   finding, copying and checking the worlds they run on),
//   then the window's sentences, texts: what a tick took, what rollbacks cost (empty where no tick ran), and the
//   highest of the bars,
//   then the bars: u32 how many, and each quarter second's milliseconds a tick, f64, the newest last,
//   then the systems and then the views, each u32 how many rows and the rows, slowest first, one that didn't run
//   too: f64 milliseconds a tick (a view's: a frame), f64 its share of the table's time (0 to 1), u32 line, u32
//   column, the texts of its name and its file as the host's code has them (no file in a build without names), and
//   the texts of its columns: milliseconds a tick (or a frame), percent, milliseconds a run, the last run's, runs a
//   tick (or a frame).
// A system's time is from its first task's start to its last task's end: systems that ran at once add up to more
// than the tick took.
const uint8_t *purr_embed_profile_window(purr_embed *e, float seconds, uint32_t *size);

// "Since cleared" starts here.
void purr_embed_profile_clear(purr_embed *e);

// Every tick measured since the program started, all together, for a counter read each frame: take two and subtract.
typedef struct purr_embed_profile_totals {
    uint32_t ticks;       // Ticks measured
    uint32_t ticks_again; // Among them, the ones this machine ran again after a correction (a client's rollback)
    uint32_t rollbacks;   // The moments it ran ticks again at
    uint32_t pad_;
    double systems_ms;    // Those ticks' systems
    double after_ms;      // ...what follows them in a tick
    double again_ms;      // ...and both, of the ones run again
    double rollback_ms;   // What the rollbacks took whole: those, and finding, copying and checking the worlds they run on
} purr_embed_profile_totals;
void purr_embed_profile_of(const purr_embed *e, purr_embed_profile_totals *out);

// The desync check, for testing alone: each tick of a match this machine runs is made again, a few
// frames behind, from the same world and inputs, and checked against the world's hash. A tick that comes out otherwise
// is said as a problem (purr_embed_log_next), with the fields of the components and singletons where the two worlds differ
// (a dev build's). Such a tick would desync a machine that ran it, as nothing else shows without a second one. On a
// machine that joined a match, a tick whose world came out otherwise than the server's is said the same way when the
// server sends its world again: this machine's world against the server's (purr_session_difference_of). Off by
// default: on, the match's ticks cost about twice their time, and it keeps a second of worlds and every tick's record.
void purr_embed_desync_check(purr_embed *e, bool on);

// How softly a wrong guess is eased out of what this machine draws, times what its
// connection asks for: 1, the default, is that, 2 takes twice as long, 0 draws each correction at once. The match is
// the same whatever this is. Less than 0, or no number, is said as a problem (purr_embed_log_next) and changes nothing.
void purr_embed_correction_smoothing(purr_embed *e, float scale);

// ---------------------------------------------------------------------------
// The match's network from the other program. Where that program has one of
// its own (an engine's transport: its socket library, a relay, a store's
// network), the game's matches go on it: `Session.Open()` opens one there and
// `Session.Join(text)` joins one through it, as on a game's own network
// (purr/network.h), which this is, supplied from outside. Purr then opens no
// port and no room of its own, and `Session.Connect` is as it was.
//
// Nothing here calls into the other program, and nothing is allocated for a
// datagram: the session's datagrams cross in batches, a frame's at a time,
// and what the match needs of the network is a state that program reads.
// Each frame, the other program:
//   - before purr_embed_frame: hands what its network received since the
//     last frame to purr_embed_network_in (and a connection that was made to
//     purr_embed_network_peer, at any time), and then calls
//     purr_embed_frame_first;
//   - after it: says which connections ended since the last frame
//     (purr_embed_network_peer, purr_embed_network_failed); sends what
//     purr_embed_network_out gives, on its network as it is; then reads
//     purr_embed_network_of, and where `serial` is another than it last acted
//     on, stops what it had and starts what `ask` says.
// In that order a frame's datagrams wait for no other frame; a goodbye that
// arrived just before its connection closed is read first, so the game hears
// the reason the other machine gave (a kick's message, a match that ended)
// and the connection's end, said for a `serial` that's over by then, is
// nothing; and a match's own last datagrams go out on the network they were
// written for.
//
// A batch is records one after another, each two uint32_t, a peer and a
// datagram's size in bytes, then the datagram, padded to 4 bytes. A peer is a
// number the other program gives a machine that joined the match it hosts
// (any, for as long as that machine's connection lives, and no other
// machine's meanwhile); joining, there is one, the host, and the number isn't
// read.
//
// A datagram is as long as the supplied network says it carries at the most;
// the other program sends each as one unreliable message, and resends,
// orders and splits nothing: sessions make up for loss, duplicates and
// reordering, and take every datagram as hostile whatever carried it.
//
// A match that changes hands (the game's `settings { hostMigration = true; }`,
// which the state's `migrates` says). While it hosts, the other program names
// one of the match's players and where that player's machine would take the
// match over (purr_embed_network_place); every player is told. When the host
// leaves, or a player's connection to it is said gone (purr_embed_network_peer
// with false, purr_embed_network_failed with _TIMED_OUT or _SERVER_LEFT), the
// match doesn't end on that machine: the state asks anew, with `moved` set
// and what the host had said as `text`:
//   - _HOST, on the machine whose player was named: listen where `text`
//     says, then give what the match is joined by now
//     (purr_embed_network_address), which is also this program's word that
//     it listens: the match is taken over then, from the last tick this
//     machine verified, and its other players come back as who they were;
//   - _JOIN, on the others: reach the machine `text` says, and say the
//     connection is made (purr_embed_network_peer with true).
// The game sees no Disconnected and no Connected, and its local code sees the
// session connecting meanwhile. A machine that can't do what is asked says so
// (purr_embed_network_failed), which ends the match there with its words; one
// that says nothing for 30 seconds is out of the match with _TIMED_OUT. Where
// nobody was named a host's going ends the match for everyone, as it does
// where matches don't change hands.
//
// Nothing arbitrates: two machines that each lose the host's connection and
// not each other's agree, because they were told the same place, and a
// machine cut off from everyone ends up alone, hosting where it was the one
// named and out of the match where it wasn't. A host that ended its match
// (`Session.End()`) says so in its goodbye, which is all that tells its
// players: where that is lost and the connection's end is not, they go to
// the place as for a host that went.

enum {
    PURR_EMBED_NETWORK_IDLE = 0, // No match is on the supplied network: nothing to listen for or reach
    PURR_EMBED_NETWORK_HOST = 1, // The match this machine runs takes players (`Session.Open()`): listen for them
    PURR_EMBED_NETWORK_JOIN = 2, // This machine joins the match at `text` (`Session.Join(text)`): reach its host
};

// What the match needs of the supplied network now, flat, with no padding
// the compiler adds.
typedef struct purr_embed_network {
    uint32_t ask;      // PURR_EMBED_NETWORK_*
    // Another number each time `ask`, `port` or `text` is said anew: every Open, Join, and every end of one (a
    // leave, a match that ended or failed). What the other program hands in names it, so that news of a network it
    // stopped never reaches the match that came after.
    uint32_t serial;
    uint32_t port;     // _HOST: the port `Session.Open` said, 0 if unsaid. Consensus _JOIN: this build's player capacity.
    uint32_t datagram; // What purr_embed_network_supply said it carries
    uint8_t supplied;  // The other program supplies the network (purr_embed_network_supply, or --network)
    uint8_t connected; // _JOIN: the connection to the host is made (purr_embed_network_peer): datagrams go out
    uint8_t moved;     // The asking is of a match that changed hands: `text` is where it goes on, as its host said
    uint8_t migrates;  // The game's matches change hands when their host goes: a host names who takes one over
    // _JOIN: what the game passed `Session.Join`, as it said it. _HOST: the code `Session.Open` gave the match, "" for
    // none (purr_embed_network_takes_codes). With `moved`, _HOST and _JOIN: what the host that went had passed
    // purr_embed_network_place as `where`
    char text[PURR_MESSAGE_BYTES];
} purr_embed_network;

_Static_assert(sizeof(purr_embed_network) == 20 + PURR_MESSAGE_BYTES, "purr_embed_network has no padding the compiler adds");

// The other program carries the game's matches from now on (true), datagrams
// of up to `datagram` bytes each (0 for PURR_NET_MTU, 1,200, or more), or no
// longer does (false: Purr's rooms and ports again). A match that's on a
// network stays on it; the next one opened or joined is on what's said now.
// Under PURR_NET_MTU_LEAST (800) no match opens or joins, and a problem in
// purr_embed_log_next says so. The command line's `--network <bytes>`
// (purr_embed_desc.argv) says the same from the start, which is how the match
// `--host` and `--join` ask for is on it.
void purr_embed_network_supply(purr_embed *e, bool supplied, uint32_t datagram);

// The ticks a second (1 to 1000, 0 for the game's) of the matches this machine starts and the rooms it opens, from
// the next one on. The command line's `--tick-rate <n>` (purr_embed_desc.argv) says the same from the start, over
// purr_embed_desc.tick_rate. A match that runs keeps its own, and one joined runs at its host's or its room's.
void purr_embed_tick_rate(purr_embed *e, uint32_t rate);

// The seconds this machine waits for a silent one before it's out of the match (2 to 3600, 0 for the game's timeout
// setting), at once, in a match that runs too. The command line's `--timeout <n>` (purr_embed_desc.argv) says the same
// from the start.
void purr_embed_timeout(purr_embed *e, uint32_t seconds);

// How this machine joins a Consensus match under way, from its next join on: the seconds (1 to 3600) it may take to run
// every tick since the start itself before one player's copy of the world will do, -1 to run them all however long that
// takes, -2 for a copy right away, 0 for the game's lateJoiners and lateJoinLimit. The command line's
// `--late-joiners <always|never|seconds>` (purr_embed_desc.argv) says the same from the start.
void purr_embed_late_join(purr_embed *e, int32_t how);

// Whether the supplied network watches its connections and says each one it loses (purr_embed_network_peer with false,
// purr_embed_network_failed): then nobody in a match on it is dropped for silence, however long, and its own timeout
// decides. For the matches opened or joined after this; purr_embed_network_supply takes it back. The command line's
// `--network <bytes> --says-lost` says so from the start. Say it of no network that can lose a machine without knowing
// (bare UDP): that machine's player would stay in the match for good. Such a network also sends the last batch of a
// match (what purr_embed_network_out gives as purr_embed_network_of's `serial` changes) so that it arrives, where its
// connection goes on after the match: a goodbye lost there is a player who never leaves.
void purr_embed_network_says_lost(purr_embed *e, bool says);

// Whether what this machine sends in the match `serial` asked for arrives, once and in order, while its connections
// live: the supplied network has no unreliable way to send, as a WebSocket hasn't. Its datagrams then go once each,
// where copies of them would only wait in line before what's new. For a network with several kinds of connection it's
// so only where all of them are. Said as the match's network is up, and again where that changes; each match starts
// with false, which is right for any network and only sends more than one like this needs. Both ends have to say it.
void purr_embed_network_reliable(purr_embed *e, uint32_t serial, bool reliable);

// Whether the supplied network's matches are joined by a name the game can choose, as a relay's rooms are: then the code
// of `Session.Open("Friday")` is the state's `text`, as the game wrote it, 1 to 63 printable ASCII characters. Without,
// an open with a code does nothing and says so. purr_embed_network_supply takes it back.
void purr_embed_network_takes_codes(purr_embed *e, bool takes);

// A match on the supplied network with --consensus is in a room of PurrLay's with no host, which this program reaches
// itself (platform/src/consensus.c). Once the state asks to join (_JOIN), the other program says which room: `route` is
// lines of text, the room's name (1 to 64 letters, digits, - and _), the balancer's address, the project's public key,
// "" for none, and then where a new one may open, the first to be asked first, no line for the region that answers
// first. `create`: this machine makes the room, or else joins the one of that name. With no balancer ("") it's the
// relay on this machine at `port`. From then on nothing goes through purr_embed_network_in and _out; a room that can't
// be entered, or whose link is lost, ends the match with why. False where this isn't what the match asks for.
bool purr_embed_consensus_room(purr_embed *e, uint32_t serial, const char *route, uint32_t port, bool create);
// The next change of who is in that room: a bit each for the players in the match, and for those who left and may come
// back. 0 for none, or else what reaches the relay: 1 for UDP, 2 for its WebSocket, 3 for WebRTC.
uint32_t purr_embed_consensus_roster(purr_embed *e, uint64_t players[2]);

// Consensus rooms of the embed's own (unless --hosting says otherwise), and those above. A project takes the builds registered
// with it (purr unity --release --project): this program says it can register one, as an editor signed in to the project
// can. With no project_key there is nothing to register, and a program that says so has rooms for testing: say it in the
// builds you develop with, and never in what you release.
void purr_embed_consensus_registers(purr_embed *e, bool registers);
// The room this machine opens waits for this build, by its simulation ID and its most players, to be registered:
// true every frame until it's said how that went, NULL or "" for done, or why it couldn't be, which the game hears.
bool purr_embed_consensus_unregistered(purr_embed *e, uint8_t simulation[32], uint32_t *players);
void purr_embed_consensus_registered(purr_embed *e, const char *why);
// Why this build's matches can't be Consensus ones, in a sentence that says what to change; NULL for one whose can.
const char *purr_embed_consensus_refusal(const purr_embed *e);

void purr_embed_network_of(const purr_embed *e, purr_embed_network *out);

// The text others join this machine's match by, which `Session.room` says:
// up to 63 printable ASCII characters, cut at the first that isn't. "" until
// it's known. Joining, it's `text` until this says another.
void purr_embed_network_address(purr_embed *e, uint32_t serial, const char *text);

// What became of a connection. Hosting: the connection to `peer` is made
// (which changes nothing: a player is whoever a first datagram comes from),
// or gone (false): its player leaves the match now, as one that fell silent
// would seconds later, and can come back. Joining: the connection to the
// host is made, and datagrams go to it from now on (until then the session's
// are dropped, and it says hello again five times a second); or gone, which
// ends the match here with PURR_DISCONNECT_TIMED_OUT where
// purr_embed_network_failed doesn't say better first. False for a `serial`
// that isn't the state's, and for a peer nobody plays from.
bool purr_embed_network_peer(purr_embed *e, uint32_t serial, uint32_t peer, bool connected);

// The network can't carry the match `serial` asked for: it ends on this
// machine, and the game hears Disconnected with `reason` (a
// purr_disconnect_reason: _FAILED for a port that's taken or an address that
// is none, _DENIED for a host that turned it away, _TIMED_OUT for one that
// stopped answering, _SERVER_LEFT for one that went) and `message`, up to 255
// bytes of UTF-8 that say what to do, or NULL. Hosting too: a match that
// can't take players where it said it would ends, rather than go on unseen.
// But _DENIED turns only the opening down, as where another match has its
// code: the match goes on closed to others, the open fails with `message`,
// and the next one asks anew. False for a `serial` that isn't the state's.
bool purr_embed_network_failed(purr_embed *e, uint32_t serial, uint32_t reason, const char *message);

// Hosting a game whose matches change hands: the player at `peer` takes the
// match over when this machine goes, and `where` is what its machine is found
// by, 1 to 28 letters and digits that mean something to the other program
// alone (an address and a port, a lobby member): it is handed back as `text`
// on every player's machine, with `moved`. Said again whenever it changes;
// NULL or "" names nobody. The one named stays named until its player is out
// of the match (it left, was kicked, or its connection ended), and nobody is
// from then until this says another. False, and nothing changed, for a
// `serial` that isn't the state's, a match this machine doesn't host, a game
// whose matches don't change hands, a `where` that isn't such text, and a
// peer whose player isn't in the match with its world yet: ask again.
bool purr_embed_network_place(purr_embed *e, uint32_t serial, uint32_t peer, const char *where);

// What the other program's network calls each player, for a program whose
// network has names of its own for its players (a connection's number, a
// lobby member's) and matches a PlayerID with one. A player on another
// machine is called by its `peer`, the number its datagrams are handed in
// under on the host; this machine's own player, in a match it hosts, by
// `number` here (0, as the game starts: nothing), said whenever it changes,
// in a match or not. The match keeps them in its world: the singleton
// PurrEmbedPlayers every game built for another program has, whose
// `numbers` (a map of PlayerID to int, the number's bits) is in every
// machine's view packet with the world it shows. A player's number is there
// from the tick its PlayerJoined is heard, and stays after it left until
// the next player of its place joins, so who left is still known. Its
// `present` (a set of PlayerID) is who is in the match now.
void purr_embed_network_self(purr_embed *e, uint32_t number);

// A batch of datagrams that arrived on the network `serial` asked for,
// copied: the match reads them at its next frame. Returns how many it took:
// none for another `serial`, and the records before the first that isn't one.
uint32_t purr_embed_network_in(purr_embed *e, uint32_t serial, const uint8_t *records, uint32_t size);

// The batch of datagrams the match wrote since the last call, to send. Valid
// until the next call of anything here that takes `e`; NULL with none.
const uint8_t *purr_embed_network_out(purr_embed *e, uint32_t *size);

// --- Who the players are (purr/gate.h)
//
// A program with a check of its own for who joins (a Steam ticket, a login's token) says so, on every machine, and
// is asked for both halves of it once a frame: on the machine that joins, what proves who its player is; on the one
// that hosts, whether a proof is good and whose it is. No player joins before its proof is checked, and one whose
// proof isn't good hears Disconnected with PURR_DISCONNECT_DENIED and the check's words. Both may take as long as
// they need, up to PURR_GATE_SECONDS. Opening a checked match asks the host first, and one with no player in the match
// (--no-player) is asked as its own joins it. An initial --host waits for the first frame so the program can set its
// mode. A dedicated server asks the program beside it (purr/serve.h).

// Who finds out who the players are: no one until the program says so. A match open already asks those who join from
// now on. Where the program's network did before it named a peer (purr_embed_network_peer), the match asks nobody
// again: a peer's number is one account, whose player has its place in the match back as the number joins again.
typedef enum purr_embed_who {
    PURR_EMBED_WHO_ANYONE,  // No one: anyone joins
    PURR_EMBED_WHO_CHECKED, // This program's check, below
    PURR_EMBED_WHO_NETWORK, // This program's network
} purr_embed_who;
void purr_embed_authenticates(purr_embed *e, uint8_t who);

// Whether a proof is wanted, for the match being joined or opened: true once for each time it is. The answer is
// purr_embed_prove, of up to PURR_PROOF_BYTES (a longer one ends the join, saying so), or purr_embed_prove_failed,
// which ends it with `message`: NULL where the program couldn't make one, for the words every engine says of that.
bool purr_embed_proof_wanted(purr_embed *e);
void purr_embed_prove(purr_embed *e, const uint8_t *proof, uint32_t size);
void purr_embed_prove_failed(purr_embed *e, const char *message);

typedef struct purr_embed_check {
    uint64_t id;          // Names it to purr_embed_check_answer
    const uint8_t *proof; // As the player's program gave it; until the next call of anything here that takes `e`
    uint32_t size;
    uint32_t peer;        // The player's number on the network this program supplies; 0 on Purr's own
} purr_embed_check;
// The next proof to check, each once: false with none.
bool purr_embed_check_next(purr_embed *e, purr_embed_check *out);
// The player is who `account` says, bytes that are always the same for one player and never another's (a Steam ID as
// text): one account is one player of the match, who is the same player when it comes back. Or, with no account, it
// isn't let in, and reads `message`, up to 255 bytes of UTF-8: "" for a refusal the check gave no words for, and NULL
// for a check that broke, each with words of purr's. False for a check that's over.
bool purr_embed_check_answer(purr_embed *e, uint64_t id, const uint8_t *account, uint32_t size, const char *message);
