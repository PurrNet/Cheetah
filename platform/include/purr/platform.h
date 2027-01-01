#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "purr/devices.h"
#include "purr/io.h"
#include "purr/jobs.h"
#include "purr/net.h"
#include "purr/profile.h"

// The platform layer: the frame loop of a run, its made-up devices, files, the log, threads and the network.
// Hosts use it; the simulation never does. There is no window, renderer or sound device here: what a game shows
// and sounds is the program's it runs inside (purr/embed.h), and a run by itself shows nothing. This header
// includes no system header, and a file that includes a game's generated header shouldn't either: their names
// would clash with the game's components (Transform, Camera, Rectangle...).
//
// Pixels here are logical pixels of the screen the devices' positions are on.

// A run: frames with nothing on screen, for tests, tools and machines nobody watches (automated runs, CI). It's
// what purr/run.h opens. Nothing about it depends on this machine, so a run repeats exactly, on any:
//
// - Time is made up: every frame is a 60th of a second long (or what
//   frame_rate says), however long it took, and frames come as fast as the
//   machine runs them.
// - The devices are made up too, never the system's: purr_platform_poll takes
//   what purr_platform_input said and what the script says, as it would take
//   a player's input. Its cursor is never held.
//
// On the web a run's frames come on the page's timers, in the page's time, and it has no script.
//
// purr_platform_run ends the program with exit code 0 once `frames` frames
// ran or the script's `quit` line says, whichever is first, and as ever with
// what the frame function returns.
typedef struct purr_headless_desc {
    int width, height; // The screen's size, in logical pixels; default 960 x 540
    uint32_t frames;   // The run ends once this many ran; 0 for when its script quits
    bool ends;         // The host ends the run itself (purr_platform_quit): it needs neither
    // How many frames make up a second of its time, from 1 to 1000; 0 for 60. Another rate than the match's ticks
    // has frames with a tick and frames without.
    uint32_t frame_rate;
    // Each frame waits out what's left of its length on the wall clock, as a display holds a window's: for
    // measuring what a player would see (workers have a real frame's time; frames that took longer than one are
    // counted and said as the run ends). The run's own time is made up as ever, so its match is what it is
    // without it; only how long it takes differs.
    bool paced;
    // A file of input by frame and of when the run ends: lines like
    // `120 key d down` and `500 quit` (platform/src/script.c has every kind);
    // NULL for none.
    const char *script;
    // Interactive stdin control, with executed actions saved as this script.
    // Starts with frame 1 run, then waits for step/input/quit lines. NULL for
    // an ordinary run.
    const char *interactive;
    // A run of several players (purr_platform_players, below): how many, each
    // a process of its own that the first starts; 0 for a run that isn't one.
    // The first is given the program's command line, `argc` and `argv`, and
    // starts the others with it and `--player <player> <hub>` after it, which
    // their descs say: which player the process is, from 2, and the port the
    // first listens on for them.
    uint32_t players;
    uint32_t player, hub;
    int argc;
    char **argv;
    // Optional host report finalization, before other players' exit codes are
    // joined. Return the process's final exit code.
    int (*finished)(int code);
} purr_headless_desc;

// Opens a run. Ends the program with exit code 2, having said why, when the
// script can't be read or a line of it is wrong (which it names), or when
// nothing ends the run.
void purr_platform_open_headless(const purr_headless_desc *desc);

// Made-up input for a run, one event as a script's line has it after its
// frame: "key d down", "mouse 640 360", "button left", "text K7QF2M". The next
// purr_platform_poll takes it. False, having said why, for what isn't an
// event, or when no run is open.
bool purr_platform_input(const char *event);

// A script's `checkpoint` line once its frame ran (or an interactive run's, at once), which the host carries out
// (purr/checkpoint.h): what it asks, 0 save, 1 load, 2 load what carries over (`force-load`), and the checkpoint's
// name. The next one asked for, oldest first; false when none is waiting.
bool purr_platform_checkpoint_asked(uint32_t *way, char *name, size_t size);

// A script's or an interactive run's `get` line, once frame `frame` ran, which the host answers (purr/inspect.h's
// purr_inspect_get): `name` ("" for none said) is what it asks for. Whole lines to print into `out`; false with why there.
typedef bool (*purr_get_fn)(uint32_t frame, const char *name, purr_writer *out);
void purr_platform_on_get(purr_get_fn get);

// Returned by a frame function to keep going. Any other value ends the program
// with that exit code.
#define PURR_KEEP_RUNNING (-1)

// Runs once per frame. `seconds` is the time since the previous frame started.
typedef int (*purr_frame_fn)(void *user, float seconds);

// Runs frames until one returns an exit code or the run ends (exit code 0),
// then ends the program. Never returns, because on the web the browser drives
// the frames: main can't wait for the loop.
_Noreturn void purr_platform_run(purr_frame_fn frame, void *user);

// The program ends after this frame: exit code 0 (Application.Quit). A run
// ends at it as at its script's `quit`. On the web, the page stops running the
// program and hears its exit (Purr.onExit(0)).
void purr_platform_quit(void);

// What the host does as the program ends because it quit
// (purr_platform_quit), before the platform closes anything: what it began,
// such as leaving its match, ends cleanly. Not when a frame function returns
// an exit code, or a run ends at its count of frames. NULL for nothing.
void purr_platform_on_close(void (*closing)(void));

// On a page, the next frame comes `seconds` after this one started: when the
// host next has work, such as its match's next tick (purr_session_until_tick).
// Called from the frame function; the soonest of several calls counts, and a
// frame that makes none has the next one in a 60th of a second. Elsewhere a
// run's frames come as fast as they're run.
void purr_platform_next_frame(double seconds);

// Updates the devices with the input since the previous frame. Call once per
// frame, before sampling input. The characters typed are only the ones since
// this call's previous one.
//
// Axes follow Unity: y is positive up for sticks and the mouse, and mouse
// position is in the screen's pixels from the bottom left.
//
// `mouse.locked` is whether the cursor is held: inside another program, what
// that program says of its window (purr_embed_input.mouse_locked); in a run by
// itself, never. While it is, the mouse's position stays where it was, and its
// delta is the mouse's own movement.
void purr_platform_poll(purr_devices *devices);

// Frames per second, averaged over the last frames.
int purr_platform_fps(void);

// Local files. The app ID identifies
// saves across versions. Reinitializing the same ID and directory preserves the provider
// and pending storage operations, including when the game hot reloads.
// Relative paths are under persistent_data_path; native absolute paths use
// the operating system's permissions. Browser paths stay in its app's roots.
// directory overrides the native persistent root (relative to the process's
// working directory); NULL uses the app's normal save folder. Created with its
// parents. A web provider requires NULL. Same-app/root reloads reuse it.
const purr_io *purr_platform_io_init(const char *app_id, const char *directory);
// The game this program runs, by the same app ID, for a game that never uses
// files too: what names the game's temporary cache folder, which is only made
// once something's kept there. purr_platform_io_init names it too.
void purr_platform_name_game(const char *app_id);
// The program's log, and what a crash leaves, for whoever looks into a
// problem: in the game's folder of saved data by its app ID, or in
// `directory` in its place. Everything the program writes to stderr
// (Debug.Log, the engine's messages, a game's C) goes on to where it went and
// to Player.log there too, and the last run's log is kept as Player-prev.log.
// A crash writes a folder, Crashes/Crash_<UTC time>, with a copy of the log,
// the stack and, on Windows, a minidump (crash.dmp); the ten newest are kept.
// Begins once a program, later calls do nothing. Nothing on the web, where the
// browser's console has the output. The standard host begins none: its runs'
// output is the test's or the tool's that started them, and inside another
// program the log is that program's.
void purr_platform_log_begin(const char *app_id, const char *directory);
// Player.log's path once purr_platform_log_begin made it, else NULL.
const char *purr_platform_log_path(void);
// A line in the log alone, not on stderr. Nothing before
// purr_platform_log_begin, or where there's no log.
void purr_platform_log_note(const char *text);

// How much memory the program has, in bytes, as the system counts it: what it
// keeps in RAM or, on the web, its WebAssembly memory, which only grows. 0
// where the system doesn't say.
uint64_t purr_platform_memory(void);

// The game's pack of assets (purr/pack.h), as its build left it with the
// program: beside it as <program>.pack on desktop and in its page on the web.
// malloc'd bytes, the caller's to free, or NULL for none. The standard host
// loads it before the game runs (purr/host.h); inside another program, that
// program hands it over (purr_embed_desc).
uint8_t *purr_platform_pack(size_t *size);
// Starts reading that pack on threads of its own, where it's a file (a desktop's): for a host to call before it
// opens its run, so the two take the time of the longer. purr_platform_pack and purr_platform_pack_counted
// then give what was read. Nothing elsewhere, or for a small pack.
void purr_platform_pack_ahead(void);
// The same, saying as it goes how far it has read: progress[0] the bytes read
// so far, progress[1] the whole pack's, each stored atomically, so another
// thread can show them while this one reads.
uint8_t *purr_platform_pack_counted(size_t *size, uint64_t progress[2]);
// A file read whole the same way, counting as it goes; NULL for one that
// can't be read. Not on the web, which has no files to read this way.
uint8_t *purr_platform_read_counted(const char *path, size_t *size, uint64_t progress[2]);
// The file's first `size` bytes, or all of it where it has fewer, into `bytes`: how many, 0 where it can't be read.
size_t purr_platform_read_start(const char *path, void *bytes, size_t size);
// How many bytes are allocated at `bytes`, where they're what the last purr_platform_read_counted (or a pack read
// through it) returned: more than the file's, so a pack can be loaded where it was read (purr_pack_give). 0 for
// any other bytes.
size_t purr_platform_read_room(const uint8_t *bytes);

// 64 bits from the system's random number generator, which nobody could guess:
// what a session makes the seeds of the matches it starts from
// (purr_session_desc.entropy), so no two go the same. 0 if the system gives
// none. A host whose runs have to repeat gives its session none, as
// purr/run.h's does.
uint64_t purr_platform_entropy(void);

// The size of the screen the devices' positions are on, in pixels: a run's
// (purr_headless_desc), or the other program's as of its frame.
purr_float2 purr_platform_screen_size(void);

// Networking for sessions (purr/session.h): a UDP transport, taking datagrams
// on `port` (0: any free one). False where there's no network, like the web
// for now, or when the port is taken.
//
// Its sends are the calling thread's, each made as `send` is called, except on
// Windows, where one is 25 to 90 microseconds of whoever makes it: there
// `send` copies the datagram and a thread of the transport's own sends it
// (PURR_UDP_SEND=caller in the environment as it opens has the calling thread
// make each instead). What was written goes
// on the wire whole, once, in the order written, a moment after `send`
// returns (the time that thread takes to wake: 10 to 40 microseconds), and
// `close` sends what still waits before it returns. None is dropped for being
// written too fast: a caller that writes faster than the socket sends makes
// the sends that are late itself, when a megabyte waits and when it comes back
// to `receive` with the frame before's not all sent, so it goes at the
// socket's pace as it does without the thread.
bool purr_platform_udp_open(uint16_t port, purr_transport *out);
// The same, reachable from this machine only: for tests, which then open no
// port to the network (and on Windows, ask nothing of the firewall).
bool purr_platform_udp_open_local(uint16_t port, purr_transport *out);

// An address from "192.168.1.5", "localhost:7777" or a name: its IPv4 address,
// with `default_port` if it says none. False if there's none.
bool purr_platform_resolve(const char *text, uint16_t default_port, purr_address *out);

// Rooms: matches players find by a code, like "K7QF2M", through a relay.
// By default PurrLay, PurrNet's relay: its balancer at
// https://purrtransport.purrservers.com finds the room, and every datagram
// goes through its relay over a WebSocket, counted for the project whose key
// the game was given (none: PurrLay's shared test relay). A ws:// or wss://
// address is instead Purr's own relay (relay/), which only introduces
// players: their datagrams go straight between them, on WebRTC, the
// browser's on the web and our own on desktop (platform/src/rtc). Web and
// desktop players meet in the same rooms either way. A program is in one
// room at a time: opening one closes the last. Desktop games reach the relay
// with the system's TLS (on Linux, OpenSSL's libssl), at $PURR_RELAY when
// it's set.
//
// A room this machine hosts: a transport that takes the players who join it.
// Its code is `code` as purr_platform_room_read gives it, or with NULL one picked at random, so it has one at once.
// Another room may have `code` already: this one has none then, and purr_platform_room_why says so.
bool purr_platform_room_host(const char *code, purr_transport *out);
// The room this machine hosts again, with another `code`, where it got none or was lost (purr_platform_room_why) and
// its match goes on. False where it has no such room.
bool purr_platform_room_host_again(const char *code);
// `code` as rooms have it, its case and spaces aside: false where it's no code
bool purr_platform_room_read(const char *code, char out[PURR_ROOM_CODE_LENGTH + 1]);
// The code the rooms opened from here on have, in the place of one picked at random: machines that agree on it meet
// with no code passed between them (a Unity runner's test room). "" or NULL for a random one again; false where it's no
// code. A Player Hosted room of the code that has a host already is waited for a few seconds, as the last
// run's may be closing, and then the opening fails, saying so. A Consensus one that is there is joined; one with another
// build of the game is left to it, and this build's machines meet in a room of their own. Not on the web, whose page opens its rooms.
bool purr_platform_room_want(const char *code);
// ...that code into `out`: false for none
bool purr_platform_room_wanted(char out[PURR_ROOM_CODE_LENGTH + 1]);
// Joins the room with `code`: a transport to its host, at `server`.
bool purr_platform_room_join(const char *code, purr_transport *out, purr_address *server);
// The room's code into `out`, "" while there's none: the room closed or
// failed, or its host can't reach the relay (it opens again once it can).
// It changes only if another room had it first, before anyone could join.
void purr_platform_room_code(char *out, size_t size);
// What others open to join the match at `room` (a room's code, or what a
// game's own network says it's joined by), into `out`: Session.invite. On
// the web, a link: the page's address without its query or fragment, then
// `?join=` and `room`, which the page turns into --join (purr.js), so it works
// wherever the page is served. That's for `room` of letters and digits, the
// only text `?join=` passes on, and a link that fits in `size` and in
// PURR_INVITE_BYTES; anything else, and every other platform, has `room`
// itself. "" for "", and on the web while this host waits for the relay to
// confirm its room.
#define PURR_INVITE_BYTES 256u // Clipboard.Copy's 255 bytes and a NUL (PURR_MESSAGE_BYTES)
void purr_platform_room_invite(const char *room, char *out, size_t size);
// The room joined turned out not to be one, or its host couldn't be reached.
bool purr_platform_room_failed(void);
// A game ends, and maybe no frame comes after it: waits for the relay to hear that this machine left its room, which goes
// on in the frames after otherwise. A few milliseconds where the relay answers, a few seconds at most.
void purr_platform_room_finish(void);
// Why the room this machine hosts or joined last failed, as its line in the log said: "" while it hasn't, where nothing
// is known, and on the web. A match on a port too goes on without it, so this says it while purr_platform_room_failed
// doesn't.
const char *purr_platform_room_why(void);
// Why the room this machine hosts can't be reached now, while it's tried again and so hasn't failed: "" where it can be,
// or nothing is known yet, and on the web.
const char *purr_platform_room_unreached(void);
// The ping the session measures to the room's host, in milliseconds, which a
// host says every frame (purr_client_status.ping_ms: -1 for none, when this
// machine hosts the room or isn't in its match yet), and what an answer takes
// to be read (answer_ms). A page told to play at a slow connection goes by
// them (the page's `Purr.lag`, platform/web/purr.js): its lag is the ping its
// player is to have, so it adds what this one lacks. Nothing on desktop.
void purr_platform_room_ping(int32_t ping_ms, uint32_t answer_ms);
// For tests and measurements of the netcode in a page: whether the page wants
// the session's numbers (its `Purr.netcode`, a function it gives), and the
// numbers, which a host then says every frame: `count` of them, in the order
// purr/host.h has them (purr_run_netcode). Never wanted on desktop.
bool purr_platform_netcode_wanted(void);
void purr_platform_netcode(const double *values, uint32_t count);
// The key of the room this machine hosts into `out`, "" for none: what lets
// the players of its match meet there again when it goes (see
// purr_session_set_room). Up to PURR_ROOM_KEY_LENGTH letters and digits.
void purr_platform_room_key(char *out, size_t size);
// Host migration (see purr_session_migrating): goes to room `code` again,
// with its `key`. If its host is gone, the relay makes this machine the
// room's host; if not, or another machine got there first, it introduces this
// one to the host.
void purr_platform_room_migrate(const char *code, const char *key);
// ...and which it was, once the relay says: 1, this machine hosts the room
// now, and `out` takes the players who join it; 2, it joins the room's host,
// whom `out` reaches at `server`; -2, the match ended there (its host ended
// it, see purr_transport.end); -1, the room can't be reached; 0, not yet.
int purr_platform_room_migrated(purr_transport *out, purr_address *server);

// Consensus rooms, on PurrLay alone: a match with no host among its players, which the
// relay closes every tick of. Opening one or joining one takes a few of the program's frames, then the session joins it
// (purr_session_join_consensus) over `out`, whose relay is `relay`. One at a time, beside the rooms above, and one that
// was begun is this until it's closed. It needs the game's simulation ID, a project (the key the rooms go by) and,
// unless the program can register it, a build the project knows. A program that registers needs no project: its rooms
// are then met by others like it alone.
// A room of another program's network (PurrNet's NetworkManager), which goes by the name its game gives it: the program
// says where it is and whether this machine makes it.
typedef struct purr_consensus_route {
    const char *name; // 1 to 64 letters, digits, - and _: a pass too, for which `create` says nothing
    bool create;
    const char *balancer; // "" for none: the relay on this machine at `port`, which takes whoever comes (for tests)
    const char *project;  // Its public key, "" for none
    const char *regions;  // Where to make it, in the order to ask, a line each. NULL or "" for the one that answers first
    uint16_t port;
} purr_consensus_route;
typedef struct purr_consensus_room {
    // The room to join, NULL to open one of a new code. A pass to a match a studio's server made (purrnet.dev's Consensus
    // API) is one too, which gives the player a seat of their own there: whoever comes with theirs first opens its room
    const char *code;
    const char *opens; // The code of the one opened, as purr_platform_room_read gives it: "" or NULL for a random one
    const purr_consensus_route *route; // In place of `code` and `region`, NULL for a room of this program's own
    uint8_t simulation[32];
    uint32_t players; // How many it holds: 2 to 64
    uint32_t tick_rate; // The game's: how many ticks the relay closes a second
    bool early; // Its players hear each other's inputs before their ticks close (purr_game_hears_early)
    int32_t late_join;  // How this machine joins a match under way (purr_session_late_join), 0 for PURR_LATE_JOIN_DEFAULT
    uint32_t timeout;   // The seconds after which a player the relay hears nothing of leaves the match of a room opened here,
                        // until it hears of them again (purr_client_desc.timeout). 0 for PURR_TIMEOUT_DEFAULT
    const char *region; // Where to open it, as PurrLay names it: "" or NULL for the one that answers first
    bool registers; // The program registers a build the project doesn't know (purr_platform_consensus_registered)
    // What the match of a room opened here opens with, a purr_start's opening (purr_session_join_consensus): sent right
    // behind the hello, so it's in the relay's first tick. Copied; not sent where the room was another's already
    const void *opening;
    uint32_t opening_bytes;
} purr_consensus_room;
typedef enum purr_consensus_state {
    PURR_CONSENSUS_NONE,
    PURR_CONSENSUS_ENTERING,
    PURR_CONSENSUS_UNREGISTERED, // Waiting for the program to register this build
    PURR_CONSENSUS_ADMITTED, // The relay gave this machine its seat: what the session sends goes
    PURR_CONSENSUS_FAILED, // It couldn't be entered, or the link to it is lost: purr_platform_consensus_why
} purr_consensus_state;
// False only out of memory: what's wrong with a room is its state's to say
bool purr_platform_consensus_begin(const purr_consensus_room *want, purr_transport *out, purr_address *relay);
purr_consensus_state purr_platform_consensus_state(void); // Moves it on: call it once a frame
const char *purr_platform_consensus_why(void);
void purr_platform_consensus_code(char *out, size_t size); // "" until it's admitted. Of a pass, the match's part alone:
void purr_platform_consensus_hide(char *room); // ...which this leaves of it, and all of any other room's name
// Where the room is, as PurrLay names it, like "france": "" until it's admitted, and until it's known, which for a player who
// joined can be a moment later. A relay with no balancer has none. PURR_REGION_BYTES (purr/network.h) hold any
void purr_platform_consensus_region(char *out, size_t size);
// The next change of who is in a room of another program's network: a bit each for the players in the match, and for
// those who left and may come back. False for none.
bool purr_platform_consensus_roster(uint64_t *here, uint64_t *returning);
typedef enum purr_consensus_way {
    PURR_CONSENSUS_NO_WAY,
    PURR_CONSENSUS_UDP,
    PURR_CONSENSUS_WEBSOCKET,
    PURR_CONSENSUS_WEBRTC,
} purr_consensus_way;
purr_consensus_way purr_platform_consensus_way(void); // What reaches the relay, once it does
// The match of this room, or of the one just closed, is over: this player has no place in it to come back to
void purr_platform_consensus_ended(void);
bool purr_platform_consensus_pass(const char *code); // It's a pass, whose room this machine opens where no one has
bool purr_platform_consensus_opened(void); // This machine opened the room it's admitted to: no one was there before it
void purr_platform_consensus_registered(const char *why); // The build is registered now, or `why` it couldn't be
void purr_platform_consensus_flush(void); // Sends what the session said this frame, after its update
void purr_platform_consensus_close(void);
void purr_platform_consensus_finish(void); // ...and waits for the relay to hear it, for a program that ends

// Takes the players who join a match this machine hosts: on UDP `port` (0 for
// any), where there's UDP, and in a room, in one transport, its code `code`
// (purr_platform_room_host). False only if there's neither. A hidden run (purr_hidden) takes them from this machine
// alone: UDP on 127.0.0.1, and a room only on a relay it was given ($PURR_RELAY,
// purr_platform_set_relay), never on the public one.
bool purr_platform_host_open(const char *code, uint16_t port, purr_transport *out);
// Whether the last match opened so is on its port: false where another program had it, and on the web.
bool purr_platform_host_on_port(void);
// ...and whether this machine couldn't take that port, so players have the room alone: false on the web, which has none.
bool purr_platform_host_port_taken(void);

// A run of several players (purr_headless_desc.players): how
// many it has, 0 for any other run, and which of them this process is, from 1.
// Each is a process of its own, as on a machine of its own, and they go a
// frame at a time together, on a network that's made up as the run's time and
// devices are: a datagram sent in a frame is read in the next, by whoever it's
// for, in the same order every run. No port opens and no relay is asked, so a
// run of several repeats exactly, as a run of one does. A host goes by what's
// below in such a run, in the place of what's above.
uint32_t purr_platform_players(void);
uint32_t purr_platform_player(void);
// A report's or a recording's filename with this player's suffix in a multi-player run.
// The returned string is owned by the caller (free).
char *purr_platform_players_file(const char *path);
// Takes the players who join a match this process hosts, in
// purr_platform_host_open's place: in its room, and on `port`.
bool purr_platform_players_open(uint16_t port, purr_transport *out);
// Joins the room with `code`, in purr_platform_room_join's place. False for a
// code that's no player's of the run. A room nobody has open fails at once
// (purr_platform_players_failed), as the relay says of a room that isn't one.
bool purr_platform_players_join(const char *code, purr_transport *out, purr_address *server);
// A transport to the match at `address`, in purr_platform_resolve's and
// purr_platform_udp_open's place: the first player's whose match is open on
// its port. Its host says nothing there, and no name is looked up. One
// nobody has open never answers, as an address nobody is at.
bool purr_platform_players_connect(const char *address, uint16_t default_port, purr_transport *out, purr_address *server);
// The code of the room this process's match is in, hosted or joined, in
// purr_platform_room_code's place: "" for none.
void purr_platform_players_code(char *out, size_t size);
// ...and of player `player`'s room, whether its match is open or not: six of
// a character that's the player's own, `AAAAAA` for the first and `BBBBBB`
// for the second. "" for a player the run doesn't have.
void purr_platform_players_room(uint32_t player, char *out, size_t size);
// The room joined has nobody's match open in it, in purr_platform_room_failed's place.
bool purr_platform_players_failed(void);
// What the run's script asks of this player's match at the frame just polled,
// one at a time, in the script's order, for the host to do: PURR_PLAYERS_LEAVE
// leaves it as Session.Leave does, and PURR_PLAYERS_REJOIN joins again what the
// player last joined, as the same player. PURR_PLAYERS_NONE once nothing more
// is asked. A script's `drop` is the platform's own: until a rejoin, nothing
// this player sends goes and nothing comes, as for a phone that went away.
typedef enum purr_players_action {
    PURR_PLAYERS_NONE,
    PURR_PLAYERS_LEAVE,
    PURR_PLAYERS_REJOIN,
} purr_players_action;
purr_players_action purr_platform_players_action(void);

// Whether the machine slept since the last call (a Steam Deck's or a laptop's
// sleep): true once for each sleep, at the first call after it woke. Desktop
// and Android; always false on the web, where the browser freezes a hidden
// page instead. The standard host asks once a frame, and leaves a match other
// machines can be in (purr/host.h, purr_run_slept).
bool purr_platform_slept(void);
// The next purr_platform_slept says the machine slept: a script's `sleep`.
void purr_platform_pretend_sleep(void);

// Threads to run ticks on (purr/jobs.h): a pool with one for each of the
// CPU's cores, the caller's among them, made on first use. NULL with one core.
// On the web, its threads are workers, which only a cross-origin isolated page
// has (NULL elsewhere), started the first time a tick has work for them.
const purr_jobs *purr_platform_jobs(void);
// For what a frame starts and doesn't wait for: a game's workers, and queues
// of their own (purr/embed.h). The same pool, and on a native host with one
// core one background helper, in a pool of one thread that ticks and a frame's
// loops leave alone.
const purr_jobs *purr_platform_worker_jobs(void);
// Where ticks on the pool say how long each system took (purr/profile.h), or
// NULL to stop. Nothing without a pool (one core, or a page without threads):
// a host gives its own purr_jobs of one thread a profile there.
void purr_platform_jobs_profile(purr_profile *profile);
