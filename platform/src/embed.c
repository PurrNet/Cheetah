// Purr inside another program's frame loop (purr/embed.h): the standard
// host's loop (purr/host.h), called once a frame, with what that program's
// window read standing in for a run's script (embedded.h).

#if !defined(_WIN32) && !defined(__APPLE__) && !defined(__wasm__)
#define _DEFAULT_SOURCE // dlopen and readdir under strict C
#endif

#include "purr/embed.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include "purr/debug.h"
#include "purr/embed_game.h"
#include "purr/engine.h"
#include "purr/host.h"
#include "purr/migrate.h"
#include "purr/player_camera.h"
#include "purr/profile_window.h"
#include "purr/share.h"
#include "purr/timeline.h"
#include "embedded.h"

#if !defined(__wasm__)
// Loading the game's libraries as purr run's host does, on this host's state
#include "reload_library.inc"
#endif

struct purr_embed {
    struct embed_work *works;
    uint32_t work_count, work_room;
    uint64_t work_last;
    bool work_framed;
    purr_packet work_packet;

    // Only independent queues own these. The match follows reloads through purr_run_game.
    const purr_host_game *game;
    void *local;
    char *schema;
    uint32_t schema_size;
};

static purr_embed the_embed;
static bool running;
static bool hold_starts; // purr_embed_desc.start_held: every start of Main this machine makes of its own is held
static bool holds_start(const void *start);
static bool edit_room(void *user, void *world, const uint8_t *data, uint32_t size, purr_event_log *events);
#if !defined(__wasm__)
static bool from_library; // The game is the libraries purr builds in a folder, swapped in as they come
#endif
static purr_packet packet;
static purr_packet local_read;
static void packets_heard(void); // What this machine hears of packets (embed_packets.inc), to the session a frame runs
static void packets_end(void);
#if !defined(__wasm__)
static void packets_begin_beside(void); // Those sent while a frame runs beside the program
#endif
static void packets_kept_send(void);
static void work_frame(purr_embed *e); // Work the other program started (purr_embed_work): what a frame's end does of it
static void work_free(purr_embed *e);
#if !defined(__wasm__)
static void work_reload(purr_embed *e, const purr_host_game *old);
#endif
static purr_packet inspected; // purr_embed_inspect's, a packet of its own
static purr_packet confirmed; // purr_embed_view_verified's: the frame's confirmed world
static purr_packet added; // purr_embed_view_more's: the frame's worlds, of the types it was asked for
// The desync check (purr_embed_desync_check): on, and its two views of a tick that came out otherwise
static bool desync_on;
static uint32_t desync_found; // Ticks found so far: the first few are said in full
static purr_packet desync_replayed, desync_played;
// What the other program reads (purr_embed_view_want), which is all the packet carries: kept here, where a game's
// taps read it between two packets, with the layout of the build its types are numbered by. Types past its room are
// all read.
#define WANTED_WORDS 1024u
static uint64_t wanted_bits[WANTED_WORDS];
static uint32_t wanted_types; // 0: everything
static uint64_t wanted_hash;
// ...and which of this machine's local entities it shows (purr_embed_view_want's `local`), by the same types
static uint64_t shown_local_bits[WANTED_WORDS];
static bool shown_local_said;
// ...and those that are a local prefab's root, by the prefab's number (purr_embed_view_want's `prefabs`)
static uint64_t shown_prefab_bits[WANTED_WORDS];
static uint32_t shown_prefab_count;
// Whether the last packet was written of time travel's local state (travel.local) rather than the game's own: the
// local entities it carries are that state's, whose writes go there alone
static bool packet_of_travel;
// How the last frame's packet was written, for purr_embed_view_again: none once its worlds may have gone
typedef enum view_kind { VIEW_NONE, VIEW_MATCH, VIEW_MATCH_UNBLENDED, VIEW_SHOWN, VIEW_REPLAYED } view_kind;
static view_kind last_view;
static uint32_t last_view_tick;
// The game's schema as JSON (purr_embed_schema), made when it's asked for
static char *schema;
static uint32_t schema_size;
// What the profile measured over the last seconds, as the other program's window shows it (purr_embed_profile_window)
static purr_profile_window profile_window;
// What purr_embed_checkpoint_save_bytes last packed, kept until the next call or the embed's end
static uint8_t *checkpoint_saved;
// ...and purr_embed_carry
static uint8_t *carry_saved;
// Edits shared with everyone in the match (purr_embed_edits_next), from when a tool turned it on: its frame, beside it,
// so a program that never does has none of it
static purr_share *share;
static void (*share_frame)(void);
static bool share_begun; // The tool was told there's a match
static void share_with(const char *machine, purr_share_answer answer);
#if !defined(__wasm__)
static char *share_took; // What came of the last build put in: "" for nothing wrong, NULL once it's told
// The program's library_dir, and the folder it has builds taken from instead (purr_embed_edits_take's `from`), or NULL
static char *library_home, *library_aside;
#endif
void (*purr_console_reset)(bool closing);
static const purr_host_game *schema_of; // The build `schema` describes: none once it goes: another can load there

// A frame on the pool's leading thread (purr_embed_frame_begin). While it goes, everything in this file is that
// thread's: the program's own calls wait for it (`here`), but the few that answer from what's kept in this.
typedef struct beside_command {
    uint32_t type, size;
    uint64_t birth, lineage;
    uint8_t *value;
} beside_command;

static struct {
    bool going;         // Begun, and frame_ready hasn't said it's done. The program's thread alone reads and writes it
    atomic_bool done;   // ...the frame has returned
    const purr_jobs *jobs;
    purr_embed_input input;
    bool has_input;
    float seconds, width, height;
    purr_embed_status status; // As the frame began
    beside_command *commands; // Sent meanwhile, in order
    uint32_t command_count, command_capacity;
    // What the program reads of the packet, `packet` being written over in place: a copy (`at`), and the one the next
    // frame's is copied to, on that frame's thread
    struct { uint8_t *bytes; uint32_t size, capacity; } packets[2];
    uint32_t at;
    bool on;            // The last frame was begun so: the program is given copies
    bool reads_copy;    // ...as what it was last given is, and not `packet`'s own bytes
    bool fresh, copied; // `packet` was written since the one at `at`; and the other is a copy of it already
} beside;
static _Thread_local bool on_beside; // This thread runs the frame
// What purr_embed_frame_first did of the frame that comes: its head, and the match's frame up to its ticks
static struct {
    bool head, match;
} first;

static void beside_land(void);
static void beside_keep(uint32_t type, uint64_t birth, uint64_t lineage, const void *value, uint32_t size);
static void beside_free(void);

// Whether `e` is the running match's, for a call from the program: a frame begun beside it is waited for first
static bool here(const purr_embed *e)
{
    if (e != &the_embed) return false;
    if (!on_beside && beside.going) beside_land();
    return running;
}

// Time travel (purr/embed.h): the match's ticks kept and recorded, and what the frames show of them
static struct {
    float keep_seconds;          // 0: nothing kept
    purr_timeline *live;         // The match's ticks...
    const purr_session *recorded; // ...recorded from this session...
    const purr_game *game;       // ...run by this build
    bool paused;
    bool resuming;               // Hand queued commands to the session before the first live update
    uint32_t shown;              // Paused: the tick shown (UINT32_MAX: the latest, whichever it is)
    bool step;                   // Paused at the latest: the match runs a tick at the next frame
    purr_timeline *replay;       // A recording shown...
    purr_timeline_about about;
    uint32_t replay_shown;       // ...its tick shown
    bool playing;                // ...going on at the tick rate
    double played;               // ...seconds into its next tick
    void *local;                 // The local state of frames that show another tick than the latest
    void *start;                 // ...and of its requests, which go nowhere
    const purr_timeline *heard_of; // ...which heard the ticks of this (the match's, or a recording's)...
    uint32_t heard_tick;         // ...up to this one
    purr_event_log events;       // ...and hears these at its next frame: what the ticks it came past sent
    uint8_t *saved;              // The last recording given out
    char refused[PURR_EMBED_TRAVEL_TEXT];
} travel;

// How fast the session's counts go (purr_embed_status, a second): measure_rates
static struct {
    double since; // Seconds since the last look...
    bool looked;
    uint32_t match, again; // ...at what they were then, in which match
    uint64_t sent, received;
    uint32_t sent_rate, received_rate, again_rate;
} rates;

static void drop_travel_local(void);
static void session_tells_end(void);
static void forget_givens(void);
static void drop_live(void);
static void drop_replay(void);
static void travel_reload(const purr_host_game *old, const purr_host_game *next);
#if !defined(__wasm__)
static void embed_reload(const purr_host_game *old, const purr_host_game *next);
#endif

uint32_t purr_embed_abi(void)
{
    return PURR_EMBED_ABI;
}

// What the game and the host said, for the other program to show (purr_embed_log_next): each thing as it's said, on
// whichever thread says it (a system on a tick thread logs), kept until asked for. The process's, as stderr is:
// what's said while no embed could be made is asked for with none. A web program keeps none: its page's console
// has what it says.
#if !defined(__wasm__)
#define SAID_MOST (256u * 1024u) // More than that between two askings is left out, with a record saying so

// A record: its text and the file it was said in after it, each with a NUL, padded to 4 bytes
typedef struct said_record { uint32_t kind, line, size, file_size; } said_record;

static struct {
    atomic_flag busy;
    uint8_t *records; // Since the last asking
    uint32_t size, capacity;
    bool over;       // Something was left out
    // What the last asking took, kept while the other program goes through it: only the thread that asks touches it
    uint8_t *given;
    uint32_t given_size, given_at;
    char *problems; // What purr_embed_problems last gave
} said = {.busy = ATOMIC_FLAG_INIT};

// Adds a record, with `said` held. False where there's no room for it.
static bool said_add(const uint32_t kind, const char *text, const char *file, const uint32_t line, const uint32_t most)
{
    const said_record head = {kind, line, (uint32_t)strnlen(text, SAID_MOST), (uint32_t)strnlen(file, SAID_MOST)};
    const uint32_t need = (uint32_t)sizeof head + ((head.size + head.file_size + 2u + 3u) & ~3u);
    if (said.size + need > most) return false;
    if (said.size + need > said.capacity) {
        uint32_t capacity = said.capacity ? said.capacity * 2u : 4096u;
        while (capacity < said.size + need) capacity *= 2u;
        uint8_t *grown = realloc(said.records, capacity);
        if (!grown) return false;
        said.records = grown;
        said.capacity = capacity;
    }
    uint8_t *at = said.records + said.size;
    memset(at + need - 4u, 0, 4u); // The last bytes the padding leaves
    memcpy(at, &head, sizeof head);
    memcpy(at + sizeof head, text, head.size);
    at[sizeof head + head.size] = 0;
    memcpy(at + sizeof head + head.size + 1u, file, head.file_size);
    at[sizeof head + head.size + 1u + head.file_size] = 0;
    said.size += need;
    return true;
}

static void said_hold(void)
{
    while (atomic_flag_test_and_set_explicit(&said.busy, memory_order_acquire)) {
    }
}

static void say_at(const uint32_t kind, const char *text, const char *file, const uint32_t line)
{
    said_hold();
    if (!said_add(kind, text, file, line, SAID_MOST)) said.over = true;
    atomic_flag_clear_explicit(&said.busy, memory_order_release);
}

static void say(const uint32_t kind, const char *text)
{
    say_at(kind, text, "", 0u);
}

// The game's Debug.Log and errors (purr_debug_log_to, of the host's engine copy and each library's), with where it
// was said
static void heard_log(const int kind, const char *text, const char *file, const int line)
{
    say_at(kind == PURR_DEBUG_ERROR ? PURR_EMBED_LOG_GAME_ERROR : PURR_EMBED_LOG_GAME, text, file ? file : "",
           file && line > 0 ? (uint32_t)line : 0u);
}

// Something of the host's that went wrong: a library that didn't load, an argument left out
static void heard_problem(const char *text)
{
    say(PURR_EMBED_LOG_PROBLEM, text);
}

// A new build of the game took over (reload_library.inc's reload_say): the match going on, or started over
static void heard_reload(const char *text, const bool over)
{
    say(over ? PURR_EMBED_LOG_STARTED_OVER : PURR_EMBED_LOG_RELOADED, text);
    if (!share || !library_aside) return;
    const char *why = !over ? "" : strncmp(text, "purr: ", 6) == 0 ? text + 6 : text;
    free(share_took);
    share_took = purr_alloc(strlen(why) + 1u);
    memcpy(share_took, why, strlen(why) + 1u);
}

#endif

// What the host says as a warning: another machine's doing, a call of the game's own that did nothing, a machine that
// stood still (PURR_EMBED_LOG_NOTICE)
static void notice(const char *text)
{
    fprintf(stderr, "%s\n", text);
#if !defined(__wasm__)
    say(PURR_EMBED_LOG_NOTICE, text);
#endif
}

static void problem(const char *format, ...) __attribute__((format(printf, 1, 2)));

static void problem(const char *format, ...)
{
    char line[4608];
    va_list values;
    va_start(values, format);
    vsnprintf(line, sizeof line, format, values);
    va_end(values);
    fprintf(stderr, "%s\n", line);
#if !defined(__wasm__)
    heard_problem(line);
#endif
}

bool purr_embed_log_next(purr_embed *e, purr_embed_said *out)
{
    (void)e; // The process's: asked with or without an embed
    *out = (purr_embed_said){.text = "", .file = ""};
#if defined(__wasm__)
    return false;
#else
    if (said.given_at >= said.given_size) { // What was said since: all of it, so a frame's lines are one holding
        free(said.given);
        said.given = NULL;
        said.given_at = said.given_size = 0u;
        said_hold();
        // Room for this one is kept: SAID_MOST is of what's said, and this goes beyond it
        if (said.over) said_add(PURR_EMBED_LOG_PROBLEM, "purr: too many messages in one frame; the rest were dropped", "", 0u, UINT32_MAX);
        said.given = said.records;
        said.given_size = said.size;
        said.records = NULL;
        said.size = said.capacity = 0;
        said.over = false;
        atomic_flag_clear_explicit(&said.busy, memory_order_release);
    }
    if (!said.given_size) return false;
    // How much each weighs, in every program alike
    static const uint8_t weights[] = {
        [PURR_EMBED_LOG_GAME] = PURR_EMBED_LINE,
        [PURR_EMBED_LOG_PROBLEM] = PURR_EMBED_ERROR,
        [PURR_EMBED_LOG_RELOADED] = PURR_EMBED_QUIET,
        [PURR_EMBED_LOG_STARTED_OVER] = PURR_EMBED_WARNING,
        [PURR_EMBED_LOG_NOTICE] = PURR_EMBED_WARNING,
        [PURR_EMBED_LOG_GAME_ERROR] = PURR_EMBED_ERROR,
    };
    said_record head;
    const uint8_t *at = said.given + said.given_at;
    memcpy(&head, at, sizeof head);
    at += sizeof head;
    *out = (purr_embed_said){.weight = weights[head.kind], .kind = head.kind, .size = head.size, .line = head.line,
                             .text = (const char *)at, .file = (const char *)at + head.size + 1u};
    said.given_at += (uint32_t)sizeof head + ((head.size + head.file_size + 2u + 3u) & ~3u);
    return true;
#endif
}

const char *purr_embed_problems(purr_embed *e)
{
#if defined(__wasm__)
    (void)e;
    return "";
#else
    free(said.problems);
    said.problems = NULL;
    size_t length = 0;
    for (purr_embed_said one; purr_embed_log_next(e, &one);) {
        if (one.weight != PURR_EMBED_ERROR) continue;
        char *grown = realloc(said.problems, length + one.size + 2u);
        if (!grown) continue;
        said.problems = grown;
        if (length) said.problems[length++] = '\n';
        memcpy(said.problems + length, one.text, one.size + 1u);
        length += one.size;
    }
    return said.problems ? said.problems : "";
#endif
}

void purr_embed_made_by(const char *made_by)
{
#if !defined(__wasm__)
    library_made_by = made_by;
#else
    (void)made_by; // A page's program is linked with its game: nothing is loaded
#endif
}

const char *purr_embed_built_by(void)
{
#if !defined(__wasm__)
    return library_made_by;
#else
    return NULL; // One build made the page's program and its game
#endif
}

void purr_embed_reload_check(purr_embed *e)
{
#if !defined(__wasm__)
    if (here(e) && from_library) reload.since_check = 0.1f;
#else
    (void)e;
#endif
}

// Why the last call that can be refused did nothing (purr_embed_refused)
static char refused[PURR_REFUSAL_BYTES];

static bool refuse(const char *why)
{
    snprintf(refused, sizeof refused, "%s", why);
    return false;
}

static bool took(void)
{
    refused[0] = '\0';
    return true;
}

static const char not_running[] = "the game isn't running.";

const char *purr_embed_refused(const purr_embed *e)
{
    (void)here(e); // The frame's own calls write it too
    return refused;
}

// A Session call that did nothing, the game's own code's or the program's (purr_run_say_refused)
static void said_refused(const char *why)
{
    char text[PURR_REFUSAL_BYTES + 8u];
    snprintf(text, sizeof text, "purr: %s", why);
    notice(text);
}

// ---------------------------------------------------------------------------
// The match's network from the other program (purr/embed.h): a purr_network of the host's own, which goes before
// the game's (purr/host.h's purr_run_supplied_network). Its transport's datagrams wait here in two batches, one
// each way, which the other program hands in and takes once a frame. Nothing is allocated for a datagram: the
// batches' room grows to the most a frame brought and stays.

// The most a batch holds, in bytes. A session's update sends a joining player 64 parts of its world at the most
// (64 KB), so a frame's batch is far under it; past it a datagram is dropped, as a network drops one: what the
// other program never takes, or never has read, doesn't grow without end.
#define NETWORK_MOST (8u * 1024u * 1024u)
// A host's players are at {PURR_ADDRESS_NETWORK, their peer, NETWORK_PLAYER}; the host a machine joined is at
// {PURR_ADDRESS_NETWORK, a number of the text joined, NETWORK_HOST}: joined by the same text again it's the same
// address, so the session comes back as the same player, and by another it's another host's
#define NETWORK_PLAYER 1u
#define NETWORK_HOST 2u
// A match that changes hands meets again at a place its host hands its players (purr/network.h): on this network
// four hex digits, the index of the player whose machine takes the match over, and then what the other program
// said that machine is found by. Every machine knows its own player, so each knows which of the two it is.
#define NETWORK_WHERE_BYTES (PURR_NETWORK_PLACE_BYTES - 4u)

static struct {
    bool supplied;      // The other program carries the game's matches...
    uint32_t datagram;  // ...datagrams of this many bytes, 0 for PURR_NET_MTU or more
    bool says_lost;     // ...and says itself whose connection it lost (purr_embed_network_says_lost)
    uint32_t ask;       // PURR_EMBED_NETWORK_*
    uint32_t serial;    // Said anew with each `ask`: the transport made for it is its number, never 0
    uint32_t port;
    bool connected;     // Joining: the other program's connection to the host is made
    bool reliable;      // What this machine sends arrives, the other program said (purr_embed_network_reliable)
    purr_address host;  // Joining: where the host's datagrams come from
    bool moved;         // The asking is of a match that changed hands...
    bool moving;        // ...and waits for the other program still: to listen, or to reach the new host
    uint32_t successor; // Hosting: the peer whose player takes the match over...
    char where[NETWORK_WHERE_BYTES]; // ...and what its machine is found by, "" for nobody
    char text[PURR_MESSAGE_BYTES];
    char address[PURR_NETWORK_ADDRESS_BYTES];
    uint8_t *in;        // Records handed in, from `in_read` on not read yet
    uint32_t in_size, in_read, in_capacity;
    uint8_t *out;       // Records the session wrote since the other program last took them
    uint32_t out_size, out_capacity;
    bool out_given;     // ...which it has now: the next one written starts the batch over
    bool carried;       // The match is in a Consensus room of PurrLay's this program reaches itself, by `room`
    purr_transport room;
    purr_address relay;
} network;

// Room for `need` bytes in a batch, or false: past NETWORK_MOST, or no memory.
static bool network_room(uint8_t **records, uint32_t *capacity, const uint32_t need)
{
    if (need <= *capacity) return true;
    if (need > NETWORK_MOST) return false;
    uint32_t room = *capacity ? *capacity : 16384u;
    while (room < need) room *= 2u;
    uint8_t *grown = realloc(*records, room);
    if (!grown) return false;
    *records = grown;
    *capacity = room;
    return true;
}

// `text` into `out`, cut to its `size` with its NUL, the rest zeros
static void network_text(char *out, const size_t size, const char *text)
{
    size_t length = 0;
    while (text && length + 1u < size && text[length]) length++;
    memset(out, 0, size);
    if (length) memcpy(out, text, length);
}

// What's asked of the other program changes: a new number, and nothing of the last one's left to read. What the
// session wrote stays for the other program to take: a match's goodbyes are written just before its transport
// closes.
static void network_ask(const uint32_t ask, const char *text)
{
    if (network.carried) purr_platform_consensus_close();
    network.carried = false;
    network.ask = ask;
    if (!++network.serial) network.serial = 1u;
    network.port = 0u;
    network.connected = network.reliable = false;
    network.host = (purr_address){0};
    network.moved = network.moving = false;
    network.successor = 0u;
    memset(network.where, 0, sizeof network.where);
    network.in_size = network.in_read = 0u;
    network_text(network.text, sizeof network.text, text);
    memset(network.address, 0, sizeof network.address);
}

static bool network_is(const void *self)
{
    return network.ask != PURR_EMBED_NETWORK_IDLE && (uint32_t)(uintptr_t)self == network.serial;
}

static void network_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    // A transport whose match is over already; and, joining, a datagram for a host that can't be reached yet
    if (!network_is(self) || !size || size > PURR_NET_MTU) return;
    const bool joining = network.ask == PURR_EMBED_NETWORK_JOIN;
    if (joining && !network.connected) return;
    if (network.carried) {
        network.room.send(network.room.self, network.relay, data, size);
        return;
    }
    if (network.out_given) {
        network.out_size = 0u;
        network.out_given = false;
    }
    const uint32_t padded = (size + 3u) & ~3u;
    if (!network_room(&network.out, &network.out_capacity, network.out_size + 8u + padded)) return;
    uint8_t *record = network.out + network.out_size;
    const uint32_t head[2] = {joining ? 0u : to.host, size};
    memcpy(record, head, sizeof head);
    memcpy(record + 8u, data, size);
    memset(record + 8u + size, 0, padded - size);
    network.out_size += 8u + padded;
}

static void network_flush(void *self)
{
    if (network_is(self) && network.carried && network.room.flush) network.room.flush(network.room.self);
}

static uint32_t network_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    if (!network_is(self)) return 0u;
    if (network.carried) {
        const uint32_t size = network.room.receive(network.room.self, from, data, capacity);
        *from = network.host;
        return size;
    }
    // Records were checked as they were handed in (purr_embed_network_in): each is whole
    while (network.in_read < network.in_size) {
        uint32_t head[2];
        memcpy(head, network.in + network.in_read, sizeof head);
        const uint8_t *datagram = network.in + network.in_read + 8u;
        network.in_read += 8u + ((head[1] + 3u) & ~3u);
        if (!head[1] || head[1] > capacity) continue; // Longer than a session takes: dropped
        memcpy(data, datagram, head[1]);
        *from = network.ask == PURR_EMBED_NETWORK_JOIN
                    ? network.host
                    : (purr_address){.kind = PURR_ADDRESS_NETWORK, .host = head[0], .port = NETWORK_PLAYER};
        return head[1];
    }
    network.in_size = network.in_read = 0u;
    return 0u;
}

static void network_close(void *self)
{
    if (!network_is(self)) return;
    if (network.carried && purr_run_session) {
        const purr_client_status c = purr_session_status_of(purr_run_session).client;
        if (c.state == PURR_SESSION_OFFLINE && c.reason == PURR_DISCONNECT_ENDED) purr_platform_consensus_ended();
    }
    network_ask(PURR_EMBED_NETWORK_IDLE, NULL);
}

// Whether a match can go on what the other program says it carries. One that can't says what to do where the
// other program shows it: nothing else would.
static bool network_carries(void)
{
    if (network.datagram && network.datagram < PURR_NET_MTU_LEAST) {
        problem("purr: this program's network carries datagrams of at most %u bytes, but a match needs %u. Use a "
                "transport that can send %u bytes in one unreliable message, or split and join datagrams in your "
                "network code",
                (unsigned)network.datagram, (unsigned)PURR_NET_MTU_LEAST, (unsigned)PURR_NET_MTU_LEAST);
        return false;
    }
    // ...and the game's input, which goes whole in one datagram (purr_session_input_fits): a match on a network
    // with no room for it would go on with every player's input doing nothing
    char why[PURR_MESSAGE_BYTES];
    const purr_transport asked = {.datagram = network.datagram};
    if (purr_run_game && !purr_session_input_fits(purr_run_game->game, &asked, why, sizeof why)) {
        problem("purr: %s (this program's transport sets the datagram size)", why);
        return false;
    }
    return true;
}

// What the other program calls this machine's own player (purr_embed_network_self), whatever match it is in
static uint32_t network_self;

// A host's player is known to the other program by the peer its datagrams come from, and that is its number in the
// match (purr_transport.number)
static uint32_t network_number(void *self, const purr_address peer)
{
    (void)self;
    return peer.kind == PURR_ADDRESS_NETWORK && peer.port == NETWORK_PLAYER ? peer.host : 0u;
}

static bool network_reliable(void *self, const purr_address to)
{
    (void)to;
    return network_is(self) && network.reliable;
}

static purr_transport network_transport(void)
{
    return (purr_transport){.self = (void *)(uintptr_t)network.serial, .send = network_send, .receive = network_receive,
                            .close = network_close, .datagram = network.datagram, .number = network_number,
                            // (A Consensus room is on purr's own connection, which nobody else watches)
                            .says_lost = network.says_lost && !purr_run_supplied_consensus,
                            .reliable = network_reliable, .flush = network_flush};
}

static bool network_host(void *self, purr_transport *out)
{
    (void)self;
    if (purr_run_supplied_consensus || !network_carries()) return false;
    network_ask(PURR_EMBED_NETWORK_HOST, purr_run_open_code);
    network.port = purr_run_open_port;
    *out = network_transport();
    return true;
}

// The address the host this machine joins by `network.text` has
static void network_reaches(void)
{
    uint32_t number = 2166136261u; // FNV-1a of the text
    for (const char *c = network.text; *c; c++) number = (number ^ (uint8_t)*c) * 16777619u;
    network.host = (purr_address){.kind = PURR_ADDRESS_NETWORK, .host = number, .port = NETWORK_HOST};
}

static bool network_join(void *self, const char *address, purr_transport *out, purr_address *server)
{
    (void)self;
    if (!network_carries()) return false;
    network_ask(PURR_EMBED_NETWORK_JOIN, address);
    network_reaches();
    // The local adapter needs our simulation identity to open the socket.
    // Only the relay welcome can move the session out of Connecting.
    if (purr_run_supplied_consensus) {
        network.connected = true;
        // A consensus join has no host port. Tell the local adapter how many
        // seats this build can simulate before it reserves one at the relay.
        network.port = purr_game_players(purr_run_game->game);
    }
    // What the match is joined by is what was joined, until the other program says another
    network_text(network.address, sizeof network.address, network.text);
    *out = network_transport();
    *server = network.host;
    return true;
}

static void network_address(void *self, char *out, const size_t size)
{
    (void)self;
    network_text(out, size, network.address);
}

// ---- A match that changes hands (purr/embed.h; purr/network.h's place, migrate and migrated) ----

static bool network_alnum(const char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

// Whether the game's matches change hands at all, as its server decides it (session.c's hands_over)
static bool network_migrates(void)
{
    const purr_game *game = purr_run_game ? purr_run_game->game : NULL;
    return !purr_run_supplied_consensus && game && game->host_migration && !game->client_state && !game->stored;
}

// Where the match this machine hosts is found again when it goes. Asked every frame: "" from the frame the player
// named is out of the match, whatever took it out, with no word from the other program.
static void network_place(void *self, char *out, const size_t size)
{
    (void)self;
    if (size) out[0] = '\0';
    if (size < PURR_NETWORK_PLACE_BYTES || !purr_run_session || network.ask != PURR_EMBED_NETWORK_HOST || network.moving
        || !network.where[0]) return;
    const purr_address at = {.kind = PURR_ADDRESS_NETWORK, .host = network.successor, .port = NETWORK_PLAYER};
    const int32_t player = purr_player_index(purr_session_player_at(purr_run_session, at, NULL));
    if (player < 0) return;
    static const char digits[] = "0123456789abcdef";
    for (uint32_t i = 0; i < 4u; i++) out[i] = digits[((uint32_t)player >> (12u - 4u * i)) & 15u];
    memcpy(out + 4, network.where, sizeof network.where); // With its NUL: network_text left zeros after the text
}

// The match this machine is in lost its host, which had said `place`: this machine takes the match over there, or
// joins the machine that does. The other program is asked, as for any match, and nothing is carried until it has
// answered (network_migrated). A place that isn't this network's asks nothing, and the move is lost.
static void network_migrate(void *self, const char *place)
{
    (void)self;
    uint32_t named = 0u, digits = 0u;
    for (; digits < 4u; digits++) {
        const char c = place[digits];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) break;
        named = (named << 4u) | (c <= '9' ? (uint32_t)(c - '0') : (uint32_t)(c - 'a') + 10u);
    }
    size_t length = 0;
    while (digits == 4u && place[4u + length] && length < NETWORK_WHERE_BYTES && network_alnum(place[4u + length])) length++;
    const int32_t player = purr_player_index(purr_session_status_of(purr_run_session).client.player);
    if (digits < 4u || !length || length >= NETWORK_WHERE_BYTES || place[4u + length] || player < 0) {
        network_ask(PURR_EMBED_NETWORK_IDLE, NULL);
        return;
    }
    const bool hosts = (uint32_t)player == named;
    network_ask(hosts ? PURR_EMBED_NETWORK_HOST : PURR_EMBED_NETWORK_JOIN, place + 4);
    network.moved = network.moving = true;
    if (!hosts) network_reaches(); // (What the match is joined by now is the other program's to say)
}

// What became of the move: nothing yet, until the other program has what it was asked for. A machine that takes
// the match over has said what the match is joined by (purr_embed_network_address), which is its word that it
// listens; one that joins has its connection to the new host (purr_embed_network_peer).
static int network_migrated(void *self, purr_transport *out, purr_address *server)
{
    (void)self;
    if (!network.moving) return PURR_NETWORK_LOST; // The place was none of this network's
    const bool hosts = network.ask == PURR_EMBED_NETWORK_HOST;
    if (hosts ? !network.address[0] : !network.connected) return PURR_NETWORK_MOVING;
    network.moving = false;
    *out = network_transport();
    if (!hosts) *server = network.host;
    return hosts ? PURR_NETWORK_HOSTS : PURR_NETWORK_JOINS;
}

static void network_fail(purr_disconnect_reason reason, const char *message);

// Once a frame: the Consensus room moves on, and one that failed ends its match; and a move that is over without this
// network's doing (the match waited its 30 seconds, or the game left it meanwhile) asks nothing more of the other
// program.
static void network_update(void *self)
{
    (void)self;
    if (network.carried && purr_platform_consensus_state() == PURR_CONSENSUS_FAILED) {
        char why[PURR_MESSAGE_BYTES]; // The room's goes with it
        snprintf(why, sizeof why, "%s", purr_platform_consensus_why());
        network_fail(PURR_DISCONNECT_FAILED, why);
    }
    if (purr_run_session) purr_session_number(purr_run_session, network_self); // A session made since it was said
    char code[PURR_ROOM_CODE_LENGTH + 1], key[PURR_ROOM_KEY_LENGTH + 1];
    if (network.moving && (!purr_run_session || !purr_session_migrating(purr_run_session, code, key))) {
        network_ask(PURR_EMBED_NETWORK_IDLE, NULL);
    }
}

// The other program's connection to the host this machine joined is gone. Where the match changes hands and the
// host had said where, it waits to (purr_session_host_lost, which closes the transport it had): true, and nothing
// ends here.
static bool network_host_lost(void)
{
    return network.ask == PURR_EMBED_NETWORK_JOIN && !network.moving && purr_session_host_lost(purr_run_session);
}

static const purr_network network_supplied = {.host = network_host, .join = network_join, .address = network_address,
                                              .place = network_place, .migrate = network_migrate,
                                              .migrated = network_migrated, .update = network_update};

#if !defined(__wasm__)
// Whether a match is on the supplied network (reload_library.inc's reload_network_stays): this file's code and
// state, which a new build of the game leaves where they are. So such a match goes on across the build: the
// session keeps its transport, whose number is still `network.serial`, the other program is asked nothing new and
// keeps its connections, and the two batches are as they were, a datagram half way through either included.
static bool network_stays(const purr_network *on)
{
    return on->host == network_host && on->join == network_join;
}
#endif

static void network_supply(const bool supplied, const uint32_t datagram)
{
    network.supplied = supplied;
    purr_run_supplied_consensus = purr_run_supplied_opens = purr_run_supplied_codes = false;
    network.datagram = supplied ? datagram : 0u;
    network.says_lost = false;
    purr_run_supplied_network = supplied ? &network_supplied : NULL;
}

// The match on the supplied network ends here, and the game hears why
static void network_fail(const purr_disconnect_reason reason, const char *message)
{
    // A link that went ends nothing of a match this machine has whole. A player who leaves does
    const bool link = reason == PURR_DISCONNECT_TIMED_OUT || reason == PURR_DISCONNECT_SERVER_LEFT || reason == PURR_DISCONNECT_FAILED;
    if (link && purr_session_room_over(purr_run_session)) return;
    last_view = VIEW_NONE; // The match's worlds go with it
    purr_session_fail_message(purr_run_session, reason, message); // Closes its transport: nothing is asked any more
    purr_network_match_leave(&purr_run_network);
    // (A match that waited to change hands held no transport to close)
    if (network.moving) network_ask(PURR_EMBED_NETWORK_IDLE, NULL);
}

void purr_embed_network_supply(purr_embed *e, const bool supplied, const uint32_t datagram)
{
    if (!here(e)) return;
    network_supply(supplied, datagram);
}

void purr_embed_network_says_lost(purr_embed *e, const bool says)
{
    if (here(e)) network.says_lost = says && network.supplied;
}

void purr_embed_network_reliable(purr_embed *e, const uint32_t serial, const bool reliable)
{
    if (here(e) && serial == network.serial) network.reliable = reliable;
}

void purr_embed_network_takes_codes(purr_embed *e, const bool takes)
{
    if (here(e)) purr_run_supplied_codes = takes && network.supplied;
}

void purr_embed_timeout(purr_embed *e, const uint32_t seconds)
{
    if (!here(e)) return;
    purr_run_settings.timeout = !seconds ? 0u : seconds < PURR_TIMEOUT_LEAST ? PURR_TIMEOUT_LEAST
                              : seconds > PURR_TIMEOUT_MOST ? PURR_TIMEOUT_MOST : seconds;
    if (purr_run_session) purr_session_set_timeout(purr_run_session, purr_run_settings.timeout);
}

void purr_embed_late_join(purr_embed *e, const int32_t how)
{
    if (!here(e)) return;
    purr_run_settings.late_join = how < PURR_LATE_JOIN_NEVER ? 0 : how > PURR_LATE_JOIN_MOST ? PURR_LATE_JOIN_MOST : how;
    if (purr_run_session) purr_session_set_late_join(purr_run_session, purr_run_settings.late_join);
}

void purr_embed_tick_rate(purr_embed *e, const uint32_t rate)
{
    if (!here(e)) return;
    purr_run_settings.tick_rate = rate <= PURR_TICK_RATE_MOST ? (int)rate : (int)PURR_TICK_RATE_MOST;
    if (purr_run_session) purr_session_set_tick_rate(purr_run_session, (uint32_t)purr_run_settings.tick_rate);
}

void purr_embed_hears_verified(purr_embed *e, const bool hears)
{
    if (here(e)) purr_run_hears_verified = hears;
}

void purr_embed_consensus_registers(purr_embed *e, const bool registers)
{
    if (here(e)) purr_run_registers = registers;
}

bool purr_embed_consensus_unregistered(purr_embed *e, uint8_t simulation[32], uint32_t *players)
{
    if (!here(e) || !purr_run_game || (purr_run_consensus_room == CONSENSUS_OUT && !network.carried)) return false;
    if (purr_platform_consensus_state() != PURR_CONSENSUS_UNREGISTERED) return false;
    memcpy(simulation, purr_game_simulation(purr_run_game->game), 32);
    if (players) *players = purr_game_players(purr_run_game->game);
    return true;
}

void purr_embed_consensus_registered(purr_embed *e, const char *why)
{
    if (here(e)) purr_platform_consensus_registered(why);
}

const char *purr_embed_consensus_refusal(const purr_embed *e)
{
    return here(e) && purr_run_game ? purr_run_consensus_refusal() : NULL;
}

void purr_embed_network_of(const purr_embed *e, purr_embed_network *out)
{
    *out = (purr_embed_network){0};
    if (!here(e)) return;
    out->ask = network.ask;
    out->serial = network.serial;
    out->port = network.port;
    out->datagram = network.datagram;
    out->supplied = network.supplied;
    out->connected = network.connected;
    out->moved = network.moved;
    out->migrates = network_migrates();
    memcpy(out->text, network.text, sizeof out->text);
}

// The next line of `*text` into `out`, "" past the last: false for one too long for it
static bool next_line(const char **text, char *out, const size_t size)
{
    const size_t length = strcspn(*text, "\n");
    const bool fits = length < size;
    if (fits) memcpy(out, *text, length);
    out[fits ? length : 0u] = '\0';
    *text += length + ((*text)[length] != '\0');
    return fits;
}

bool purr_embed_consensus_room(purr_embed *e, const uint32_t serial, const char *route, const uint32_t port, const bool create)
{
    if (!here(e) || !purr_run_game || !route || serial != network.serial || network.carried
        || network.ask != PURR_EMBED_NETWORK_JOIN || !purr_run_supplied_consensus || port > UINT16_MAX) return false;
    char name[80], balancer[256], project[160];
    if (!next_line(&route, name, sizeof name) || !next_line(&route, balancer, sizeof balancer)
        || !next_line(&route, project, sizeof project)) return false;
    const purr_consensus_route to = {.name = name, .create = create, .balancer = balancer, .project = project,
                                     .regions = route, .port = (uint16_t)port};
    const purr_game *game = purr_run_game->game;
    const char *refusal = purr_run_consensus_refusal();
    if (refusal) {
        network_fail(PURR_DISCONNECT_FAILED, refusal);
        return true;
    }
    purr_consensus_room want = {.route = &to, .players = purr_game_players(game), .tick_rate = purr_run_rate(),
                                .early = purr_game_hears_early(game), .registers = purr_run_registers,
                                .late_join = purr_run_late_join(), .timeout = purr_run_timeout()};
    memcpy(want.simulation, purr_game_simulation(game), 32);
    if (!purr_platform_consensus_begin(&want, &network.room, &network.relay)) return false;
    network.carried = true;
    // What the session said before there was a room: this machine's opening of it, or its claim of a seat it had
    for (uint32_t at = 0; !network.out_given && at + 8u <= network.out_size;) {
        uint32_t size;
        memcpy(&size, network.out + at + 4u, sizeof size);
        network.room.send(network.room.self, network.relay, network.out + at + 8u, size);
        at += 8u + ((size + 3u) & ~3u);
    }
    network.out_size = 0u;
    return true;
}

uint32_t purr_embed_consensus_roster(purr_embed *e, uint64_t players[2])
{
    if (!here(e) || !network.carried || !purr_platform_consensus_roster(&players[0], &players[1])) return 0u;
    return (uint32_t)purr_platform_consensus_way();
}

void purr_embed_network_address(purr_embed *e, const uint32_t serial, const char *text)
{
    if (!here(e) || serial != network.serial || network.ask == PURR_EMBED_NETWORK_IDLE) return;
    network_text(network.address, sizeof network.address, text); // Cut to what an address is where it's read
}

bool purr_embed_network_peer(purr_embed *e, const uint32_t serial, const uint32_t peer, const bool connected)
{
    if (!here(e) || !purr_run_session || serial != network.serial) return false;
    if (network.ask == PURR_EMBED_NETWORK_HOST) {
        if (connected) return true; // Nobody yet: a player is whoever a first datagram comes from
        return purr_session_lost(purr_run_session,
                                 (purr_address){.kind = PURR_ADDRESS_NETWORK, .host = peer, .port = NETWORK_PLAYER});
    }
    if (network.ask != PURR_EMBED_NETWORK_JOIN) return false;
    if (connected) network.connected = true;
    else if (!network_host_lost()) network_fail(PURR_DISCONNECT_TIMED_OUT, "The connection to the match's host was lost.");
    return true;
}

bool purr_embed_network_failed(purr_embed *e, const uint32_t serial, const uint32_t reason, const char *message)
{
    if (!here(e) || !purr_run_session || serial != network.serial
        || network.ask == PURR_EMBED_NETWORK_IDLE) return false;
    const purr_disconnect_reason why = reason <= PURR_DISCONNECT_DENIED ? (purr_disconnect_reason)reason : PURR_DISCONNECT_FAILED;
    // A host that went or stopped answering, in a match that changes hands: it waits to, and nothing ends here
    if ((why == PURR_DISCONNECT_TIMED_OUT || why == PURR_DISCONNECT_SERVER_LEFT) && network_host_lost()) return true;
    if (why == PURR_DISCONNECT_DENIED && network.ask == PURR_EMBED_NETWORK_HOST && !network.moved) {
        last_view = VIEW_NONE;
        purr_run_unopen(message); // Closes its transport: nothing is asked any more
        return true;
    }
    network_fail(why, message);
    return true;
}

bool purr_embed_network_place(purr_embed *e, const uint32_t serial, const uint32_t peer, const char *where)
{
    if (!here(e) || !purr_run_session || serial != network.serial
        || network.ask != PURR_EMBED_NETWORK_HOST || network.moving) return false;
    if (!where || !where[0]) { // Nobody: the match ends with its host
        network.successor = 0u;
        memset(network.where, 0, sizeof network.where);
        return true;
    }
    size_t length = 0;
    while (where[length] && length < NETWORK_WHERE_BYTES && network_alnum(where[length])) length++;
    if (length >= NETWORK_WHERE_BYTES || where[length] || !network_migrates()) return false;
    bool ready = false;
    const purr_address at = {.kind = PURR_ADDRESS_NETWORK, .host = peer, .port = NETWORK_PLAYER};
    if (purr_player_is_null(purr_session_player_at(purr_run_session, at, &ready)) || !ready) return false;
    network.successor = peer;
    network_text(network.where, sizeof network.where, where);
    return true;
}

void purr_embed_network_self(purr_embed *e, const uint32_t number)
{
    if (e != &the_embed) return;
    const bool plays = here(e); // Before a match too: the next one's
    network_self = number;
    if (plays && purr_run_session) purr_session_number(purr_run_session, number);
}

uint32_t purr_embed_network_in(purr_embed *e, const uint32_t serial, const uint8_t *records, const uint32_t size)
{
    if (!here(e) || !records || serial != network.serial || network.ask == PURR_EMBED_NETWORK_IDLE) return 0u;
    if (network.in_read == network.in_size) network.in_size = network.in_read = 0u;
    // The records that are whole: a size that runs past the batch ends it
    uint32_t whole = 0u, count = 0u;
    while (size - whole >= 8u) {
        uint32_t head[2];
        memcpy(head, records + whole, sizeof head);
        const uint32_t left = size - whole - 8u;
        if (head[1] > left || ((head[1] + 3u) & ~3u) > left) break;
        whole += 8u + ((head[1] + 3u) & ~3u);
        count++;
    }
    if (!whole || !network_room(&network.in, &network.in_capacity, network.in_size + whole)) return 0u;
    memcpy(network.in + network.in_size, records, whole);
    network.in_size += whole;
    return count;
}

const uint8_t *purr_embed_network_out(purr_embed *e, uint32_t *size)
{
    if (size) *size = 0u;
    if (!here(e) || network.out_given || !network.out_size) return NULL;
    network.out_given = true;
    if (size) *size = network.out_size;
    return network.out;
}

// --tick-rate <n>, --timeout <n>, --late-joiners <always|never|n>, --seed <n>, --data-dir <folder>, --network <bytes> [--says-lost], --hosting <consensus|player|dedicated|single>, --region <name>, --room <code>, joined network conditions, a sharded game's --shards <n>
// and --shard-width <w> from `desc`'s command line, as purr/run.h and purr run
// read them, but a bad one is left out with a line saying so: the program Purr
// is inside of goes on.
static void embed_options(const purr_embed_desc *desc)
{
    for (int i = 1; i < desc->argc; i++) {
        const char *arg = desc->argv[i];
        // A page is one machine. Use the same units as purr run, without its multi-player selector or exit(2).
        const bool loss = strcmp(arg, "--loss") == 0;
        const bool jitter = strcmp(arg, "--jitter") == 0;
        if (loss || jitter || strcmp(arg, "--latency") == 0) {
            const char *text = i + 1 < desc->argc && strncmp(desc->argv[i + 1], "--", 2) != 0 ? desc->argv[++i] : "";
            char *end = NULL;
            const double n = strtod(text, &end);
            if (end == text || *end || !(n >= 0.0 && n <= (loss ? 100.0 : 10000.0))) {
                problem("purr: %s ignored; it takes %s, not '%s'", arg,
                        loss ? "a percentage from 0 to 100" : "milliseconds from 0 to 10000", text);
            } else if (loss) purr_run_conditions.loss = n / 100.0;
            else if (jitter) purr_run_conditions.jitter = n / 1000.0;
            else purr_run_conditions.latency = n / 1000.0;
            continue;
        }
        if (strcmp(arg, "--says-lost") == 0) { // After --network: that network's
            network.says_lost = network.supplied;
            continue;
        }
        if (strcmp(arg, "--start") == 0) {
            purr_run_starts = true;
            continue;
        }
        if (strcmp(arg, "--no-player") == 0) {
            purr_run_starts_unplayed = true;
            continue;
        }
        if (i + 1 >= desc->argc) continue;
        const char *value = desc->argv[i + 1];
        if (strcmp(arg, "--network") == 0) {
            char *end = NULL;
            const unsigned long bytes = strtoul(value, &end, 10);
            if (end != value && !*end && value[0] >= '0' && value[0] <= '9' && bytes <= 65535ul) {
                network_supply(true, (uint32_t)bytes);
                // Older embeds still see a valid supplied network. They must
                // never send this join to the default hosted room service.
                if (i + 2 < desc->argc && strcmp(desc->argv[i + 2], "--consensus") == 0) {
                    purr_run_supplied_consensus = true;
                    i++;
                    if (i + 2 < desc->argc && strcmp(desc->argv[i + 2], "--opens") == 0) {
                        purr_run_supplied_opens = true;
                        i++;
                    }
                }
            } else {
                problem("purr: --network ignored; it takes the network's largest datagram in bytes, from 0 (for 1200 or "
                        "more) to 65535, not '%s'", value);
            }
            i++;
        } else if (strcmp(arg, "--hosting") == 0) {
            const bool consensus = strcmp(value, "consensus") == 0, single = strcmp(value, "single") == 0,
                       served = strcmp(value, "dedicated") == 0;
            if (consensus || single || served || strcmp(value, "player") == 0) {
                purr_run_consensus = consensus;
                purr_run_mode = single ? PURR_RUN_SINGLE : served ? PURR_RUN_SERVED : PURR_RUN_MEETS;
            } else {
                problem("purr: --hosting ignored; it takes consensus, player, dedicated or single, not '%s'", value);
            }
            i++;
        } else if (strcmp(arg, "--room") == 0) {
            if (!purr_platform_room_want(value)) problem("purr: --room ignored; it takes a room code of 6 letters and digits, not '%s'", value);
            i++;
        } else if (strcmp(arg, "--region") == 0) {
            if (strlen(value) < sizeof purr_run_region) snprintf(purr_run_region, sizeof purr_run_region, "%s", value);
            else problem("purr: --region ignored; it takes a region of PurrLay's, like france, not '%s'", value);
            i++;
        } else if (strcmp(arg, "--timeout") == 0) {
            char *end = NULL;
            const unsigned long seconds = strtoul(value, &end, 10);
            if (end != value && !*end && value[0] >= '0' && value[0] <= '9' && seconds >= PURR_TIMEOUT_LEAST && seconds <= PURR_TIMEOUT_MOST) {
                purr_run_settings.timeout = (uint32_t)seconds;
            } else {
                problem("purr: --timeout ignored; it takes a whole number of seconds from %u to %u, not '%s'",
                        PURR_TIMEOUT_LEAST, PURR_TIMEOUT_MOST, value);
            }
            i++;
        } else if (strcmp(arg, "--late-joiners") == 0) {
            char *end = NULL;
            const unsigned long seconds = strtoul(value, &end, 10);
            if (strcmp(value, "always") == 0) purr_run_settings.late_join = PURR_LATE_JOIN_ALWAYS;
            else if (strcmp(value, "never") == 0) purr_run_settings.late_join = PURR_LATE_JOIN_NEVER;
            else if (end != value && !*end && value[0] >= '0' && value[0] <= '9' && seconds >= 1ul && seconds <= PURR_LATE_JOIN_MOST) {
                purr_run_settings.late_join = (int32_t)seconds;
            } else {
                problem("purr: --late-joiners ignored; it takes always, never, or the whole seconds from 1 to %d a joining player "
                        "may take to check the match, not '%s'", PURR_LATE_JOIN_MOST, value);
            }
            i++;
        } else if (strcmp(arg, "--tick-rate") == 0) {
            char *end = NULL;
            const unsigned long rate = strtoul(value, &end, 10);
            if (end != value && !*end && value[0] >= '0' && value[0] <= '9' && rate >= 1ul && rate <= PURR_TICK_RATE_MOST) {
                purr_run_settings.tick_rate = (int)rate;
            } else {
                problem("purr: --tick-rate ignored; it takes a whole number from 1 to 1000, not '%s'", value);
            }
            i++;
        } else if (strcmp(arg, "--seed") == 0) {
            char *end = NULL;
            const unsigned long seed = strtoul(value, &end, 10);
            if (end != value && !*end && value[0] >= '0' && value[0] <= '9' && seed <= 2147483647ul) {
                purr_run_seed = (uint32_t)seed;
                purr_run_seeded = true;
            } else {
                problem("purr: --seed ignored; it takes a whole number from 0 to 2147483647, not '%s'", value);
            }
            i++;
        } else if (strcmp(arg, "--data-dir") == 0) {
            if (value[0] && value[0] != '-') purr_run_data_directory = value;
            else problem("purr: --data-dir ignored; it takes a folder, not '%s'", value);
            i++;
        } else if (strcmp(arg, "--shards") == 0 || strcmp(arg, "--shard-width") == 0) {
            const bool count = strcmp(arg, "--shards") == 0;
            char *end = NULL;
            const double number = strtod(value, &end);
            if (!purr_run_game->game->shards) {
                problem("purr: %s ignored; it only works in a sharded game, with 'settings { shards = true; }'", arg);
            } else if (end == value || *end || !(count ? number >= 1.0 && number <= 256.0 && number == (double)(uint32_t)number
                                                      : number >= 1e-3 && number <= 1e12)) {
                if (count) problem("purr: --shards ignored; it takes a whole number from 1 to 256, not '%s'", value);
                else problem("purr: --shard-width ignored; it takes a width in world units, not '%s'", value);
            } else if (count) {
                purr_run_shards = (uint32_t)number;
            } else {
                purr_run_shard_width = number;
            }
            i++;
        }
    }
    if (!purr_run_starts_unplayed) return;
    // A match with no player of this machine's is one this machine runs
    purr_session_request asked = {0};
    const char *why = purr_run_arguments(&asked) && asked.kind != PURR_REQUEST_OPEN ? "a machine that joins a match plays in it"
                    : purr_run_opens_room(&asked) ? "no machine runs a Consensus room's match. Add --hosting player for one this machine runs"
                    : asked.kind == PURR_REQUEST_NONE && !purr_run_starts ? "nothing starts. Add --start or --host" : NULL;
    if (!why) return;
    problem("purr: --no-player ignored; %s", why);
    purr_run_starts_unplayed = false;
}

#if !defined(__wasm__)
static bool same_bytes(const char *a, const char *b)
{
    FILE *one = purr_own_file_open(a, "rb"), *two = purr_own_file_open(b, "rb");
    bool same = one && two;
    while (same) {
        uint8_t left[16384], right[16384];
        const size_t n = fread(left, 1, sizeof left, one), m = fread(right, 1, sizeof right, two);
        same = n == m && memcmp(left, right, n) == 0 && !ferror(one) && !ferror(two);
        if (n < sizeof left) break;
    }
    if (one) fclose(one);
    if (two) fclose(two);
    return same;
}

// The newest build purr made in `dir`, as reload.c loads one, with its pack: NULL after saying why, with what the
// other program says makes one (purr_embed_desc.build_hint)
static const purr_host_game *open_library(const char *dir, const char *hint)
{
    const uint32_t build = newest(dir, "game-", LIBRARY_SUFFIX);
    if (!build) {
        problem("purr: there's no build of the game in %s yet; %s", dir,
                hint && hint[0] ? hint : "make one with purr unity <the game's folder> -o <this folder>");
        return NULL;
    }
    const size_t size = strlen(dir) + 1;
    char *kept = purr_alloc(size);
    memcpy(kept, dir, size);
    reload.dir = library_home = kept;
    const purr_host_game *game = load_first(newest_build);
    if (!game) return NULL;
    const uint32_t pack = newest(dir, "pack-", "");
    reload.pack = pack ? pack - 1u : 0u; // check_pack loads the newest from here on
    return game;
}
#endif

#if !defined(__wasm__)
// Newer builds are taken from `dir`, NULL for library_dir again
static void take_from(const char *dir)
{
    if (!from_library || (!dir && !library_aside)) return;
    // Never ran: one of library_dir is found again on the way back
    if (waiting_free()) drop_waiting();
    else reload.waiting_unwanted = true;
    reload.since_check = 0.1f;
    drop_held(); // Another folder's builds count from 1 again
    free(library_aside);
    library_aside = NULL;
    if (dir) {
        const size_t size = strlen(dir) + 1;
        library_aside = purr_alloc(size);
        memcpy(library_aside, dir, size);
        reload.dir = library_aside;
        reload.running = 0u;
        return;
    }
    // Back to what purr builds: the newest, however many came meanwhile, unless it is what runs already
    reload.dir = library_home;
    const uint32_t build = newest(library_home, "game-", LIBRARY_SUFFIX), pack = newest(library_home, "pack-", "");
    if (pack > reload.pack) reload.pack = pack - 1u;
    char published[4096];
    library_path(build, published, sizeof published);
    reload.running = !build || same_bytes(published, reload.loaded_file) ? build : build - 1u;
}
#endif

purr_embed *purr_embed_create(const purr_embed_desc *desc)
{
    if (running) {
        problem("purr: this program already runs a game, and runs one at a time. Stop that one first. If it was stopped "
                "already, an error kept it from ending: restart this program (in an editor, the editor), and look in its log "
                "for the first error after the game was stopped");
        return NULL;
    }
    if (!desc || (!desc->game && !desc->library_dir)) {
        problem("purr: there's no game to start: purr_embed_desc has neither a `game` nor a `library_dir` with a build of one");
        return NULL;
    }
    const purr_host_game *game = desc->game;
#if !defined(__wasm__)
    // What's logged from here on is the other program's to show: the host's engine copy's, and each game's. (A
    // page's console has it already, so a web program keeps none.)
    purr_debug_log_to(heard_log);
    if (game && game->debug_log_to) game->debug_log_to(heard_log);
    library_heard = heard_log;
    library_problem = heard_problem;
    reload_heard = heard_reload;
    reload_notice = notice;
    reload_network_stays = network_stays;
    from_library = false;
    purr_run_embedded = true; // Before loading: a library that won't load leaves the program going
    if (!game) {
        game = open_library(desc->library_dir, desc->build_hint);
        from_library = game != NULL;
    }
#endif
    if (!game) {
        purr_run_embedded = false;
        return NULL;
    }
    running = true;
    purr_run_smoothing = 1.0f;
    purr_run_game = game;
#if !defined(__wasm__)
    reload_before = embed_reload;
#endif
    purr_run_embedded = true;
    purr_platform_set_relay(desc->relay);
    purr_platform_set_project_key(desc->project_key);
    purr_platform_embed_frame(NULL, purr_f2(960.0f, 540.0f)); // A screen until the first frame says one
    // The host's own parsing ends the program at a flag that's wrong: it gets none of them
    purr_run_configure(&(purr_run_desc){.tick_rate = desc->tick_rate, .game_name = desc->game_name});
    // Its frames come in the other program's time, as a page's do, and not in a made-up one that repeats: a session with a
    // clock, so running ticks again keeps to its budget and input is delayed where it can't (purr_prediction), a seed and
    // secrets from the system for each match, and the store's work off the tick's thread.
    purr_run_headless = false;
    purr_run_settings.argc = desc->argc; // What purr_run_arguments reads: --host, --join and --connect
    purr_run_settings.argv = desc->argv;
    purr_run_consensus = true; // As in every engine: a match with no host, unless --hosting says otherwise
    purr_run_mode = PURR_RUN_MEETS;
    purr_run_starts = purr_run_starts_unplayed = purr_run_guest = false;
    purr_run_had = PURR_RUN_HAD_FIRST;
    embed_options(desc);
    if (desc->pack && desc->pack_size) {
        uint8_t *pack = purr_alloc(desc->pack_size);
        memcpy(pack, desc->pack, desc->pack_size);
        purr_run_assets_from(pack, desc->pack_size);
    }
#if !defined(__wasm__)
    if (from_library) check_pack(); // The pack purr wrote with the build, where the game has assets
#endif
    hold_starts = desc->start_held; // Its first, Session.Start()'s, and one after a build that starts over
    purr_run_holds = holds_start;
    purr_run_refuses = said_refused;
    purr_run_room_edits = (purr_room_edits){.apply = edit_room, .as = desc->editor ? PURR_ROOM_EDITS_MADE
        : game->embed && game->embed->development ? PURR_ROOM_EDITS_TAKEN : PURR_ROOM_EDITS_REFUSED};
    memset(&rates, 0, sizeof rates);
    refused[0] = '\0';
    purr_run_initializing = true;
    purr_run_begin();
    purr_run_initializing = false;
    return &the_embed;
}

// This machine's camera (purr_embed_player_camera), as it was last said: written as each frame begins, whichever local
// state the frame has, so one with no camera and one of a build that came in have the last

static purr_camera_sent camera_sent;
static bool camera_said;

void purr_embed_player_camera(purr_embed *e, const double x, const double y, const double z, const double pitch,
                              const double yaw, const double roll, const float field_of_view, const float aspect,
                              const float near_clip, const float far_clip, const float half_height, const bool orthographic)
{
    if (!here(e)) return;
    purr_camera_send(&camera_sent, &(purr_camera_now){.x = x, .y = y, .z = z, .pitch = pitch, .yaw = yaw, .roll = roll,
                                                      .field_of_view = field_of_view, .aspect = aspect, .near_clip = near_clip,
                                                      .far_clip = far_clip, .half_height = half_height,
                                                      .orthographic = orthographic});
    camera_said = true;
}

static void write_camera(void *local)
{
    const purr_embed_game *embed = purr_run_game->embed;
    if (!camera_said || !local || !embed || embed->player_camera < 0) return;
    embed->write_local(local, embed->player_camera, 0, 0, &camera_sent, (uint32_t)sizeof camera_sent);
}

// The inputs the other program last set (purr_embed_local_value by an input's type), which the local state goes with: given
// again to the one made after a checkpoint or a build (input_again). `values` are the running build's, one for each of
// its inputs (purr_embed_game.inputs) and NULL for one not set; `left` are those of another build, waiting for the frame
// that gives them to this one: an input_block's bytes
static struct {
    uint8_t **values, *left;
    uint32_t count, left_size;
    bool again;
} set_input;

// Inputs with the layout that says what their bytes are: this, the layout (purr_layout_pack), then `count` input_values,
// each with where its bytes are from the block's start
typedef struct input_block {
    uint32_t layout, layout_size, values, count;
} input_block;

typedef struct input_value {
    uint32_t type, value, size, none;
} input_value;

static void forget_values(void)
{
    for (uint32_t i = 0; i < set_input.count; i++) free(set_input.values[i]);
    free(set_input.values);
    set_input.values = NULL;
    set_input.count = 0u;
}

static void forget_input(void)
{
    forget_values();
    free(set_input.left);
    memset(&set_input, 0, sizeof set_input);
}

// The place of `type` among the running game's inputs, or -1
static int32_t input_place(const uint32_t type)
{
    const purr_embed_game *embed = purr_run_game ? purr_run_game->embed : NULL;
    for (uint32_t i = 0; embed && i < embed->input_count; i++) {
        if (embed->inputs[i] >= 0 && (uint32_t)embed->inputs[i] == type) return (int32_t)i;
    }
    return -1;
}

static void remember_input(const uint32_t type, const void *value)
{
    const purr_layout *layout = purr_run_layout();
    const int32_t place = layout ? input_place(type) : -1;
    if (place < 0) return;
    if (!set_input.values) {
        set_input.count = purr_run_game->embed->input_count;
        set_input.values = purr_alloc_zeroed(set_input.count, sizeof *set_input.values);
    }
    const uint32_t size = layout->types[type].size; // It holds no text or lists, so nothing of it is after it
    if (!set_input.values[place]) set_input.values[place] = purr_alloc(size);
    if (value != set_input.values[place]) memcpy(set_input.values[place], value, size);
    // What moved is in the next Sample already (write_local), and in none that's given this again
    const purr_embed_game *embed = purr_run_game->embed;
    for (uint32_t i = 0; i < embed->accumulate_count; i++) {
        if ((uint32_t)embed->accumulates[i].type != type) continue;
        const purr_layout_field *f = &layout->types[type].fields[embed->accumulates[i].field];
        memset(set_input.values[place] + f->offset, 0, f->size);
    }
}

// The last inputs set as an input_block's bytes (free() them): NULL for none. Those still waiting for a frame are those
static uint8_t *pack_input(uint32_t *size)
{
    if (set_input.left) {
        uint8_t *bytes = purr_alloc(set_input.left_size);
        memcpy(bytes, set_input.left, set_input.left_size);
        *size = set_input.left_size;
        return bytes;
    }
    const purr_layout *layout = purr_run_game ? purr_run_layout() : NULL;
    if (!layout || !set_input.count) return NULL;
    input_block b = {.layout = (uint32_t)sizeof b};
    void *packed = purr_layout_pack(layout, &b.layout_size);
    if (!packed) return NULL;
    b.values = (b.layout + b.layout_size + 7u) & ~7u;
    const int32_t *const types = purr_run_game->embed->inputs;
    uint32_t end = 0u;
    for (uint32_t i = 0; i < set_input.count; i++) {
        if (!set_input.values[i]) continue;
        b.count++;
        end += (layout->types[types[i]].size + 7u) & ~7u;
    }
    uint32_t at = b.values + b.count * (uint32_t)sizeof(input_value);
    end += at;
    uint8_t *bytes = purr_alloc_zeroed(end, 1);
    memcpy(bytes, &b, sizeof b);
    memcpy(bytes + b.layout, packed, b.layout_size);
    free(packed);
    uint32_t head = b.values;
    for (uint32_t i = 0; i < set_input.count; i++) {
        if (!set_input.values[i]) continue;
        const input_value one = {.type = (uint32_t)types[i], .value = at, .size = layout->types[types[i]].size};
        memcpy(bytes + head, &one, sizeof one);
        memcpy(bytes + at, set_input.values[i], one.size);
        head += (uint32_t)sizeof one;
        at += (one.size + 7u) & ~7u;
    }
    *size = end;
    return bytes;
}

#if !defined(__wasm__)
// The build they were set in goes: they stay as that one had them, till there's a next
static void input_leaves(void)
{
    if (!set_input.left && !(set_input.left = pack_input(&set_input.left_size))) return;
    forget_values();
    set_input.again = true;
}
#endif

static bool give_input(const uint32_t type, const uint8_t *value, const uint32_t size)
{
    const purr_embed_game *embed = purr_run_game->embed;
    if (!embed || !embed->write_local || !embed->write_local(purr_run_local, (int32_t)type, 0, 0, value, size)) return false;
    remember_input(type, value);
    return true;
}

// Before a frame's ticks: the last inputs set, where the local state is one that never had them. `setting` is the type of
// one being set, or -1: the new value is in, so it isn't given its last one, and an input of another build that this
// one hasn't is let go without a word, as the program knows what this one has
static void input_again(const int32_t setting)
{
    if (!set_input.again || !purr_run_local) return;
    set_input.again = false;
    const purr_layout *now = purr_run_layout();
    const purr_embed_game *embed = purr_run_game->embed;
    if (!set_input.left) {
        for (uint32_t i = 0; now && i < set_input.count; i++) {
            const int32_t type = embed->inputs[i];
            if (set_input.values[i] && type != setting) give_input((uint32_t)type, set_input.values[i], now->types[type].size);
        }
        return;
    }
    input_block b;
    memcpy(&b, set_input.left, sizeof b);
    uint8_t *left = set_input.left;
    set_input.left = NULL;
    const purr_layout *was = purr_layout_unpack(left + b.layout, b.layout_size);
    for (uint32_t k = 0; was && now && k < b.count; k++) {
        input_value one;
        memcpy(&one, left + b.values + k * sizeof one, sizeof one);
        if (one.type >= was->type_count || was->types[one.type].size != one.size) continue;
        int32_t type = -1;
        for (uint32_t i = 0; type < 0 && embed && i < embed->input_count; i++) {
            if (strcmp(now->types[embed->inputs[i]].name, was->types[one.type].name) == 0) type = embed->inputs[i];
        }
        if (type >= 0 && type == setting) continue;
        uint8_t *value = type >= 0 ? purr_alloc_zeroed(now->types[type].size, 1) : NULL;
        if (value && purr_migrate_input(was, (int32_t)one.type, left + one.value, now, type, value)) {
            give_input((uint32_t)type, value, now->types[type].size);
        } else if (setting < 0) {
            const bool any = embed && embed->input_count > 0u;
            char text[512];
            snprintf(text, sizeof text, "purr: %s is no longer this game's input, so the one that was set last is gone%s%s",
                     was->types[one.type].name, !any ? "" : embed->input_count > 1u ? ". Set one it has, like " : ". Set the new one: ",
                     any ? now->types[embed->inputs[0]].name : "");
            notice(text);
        }
        free(value);
    }
    free(left);
}

purr_embed *purr_embed_workers_create(const purr_host_game *game, uint64_t shape)
{
    if (shape != PURR_HOST_SHAPE || !game || !game->embed || !game->embed->work_frame || !game->embed->schema) return NULL;
    const purr_jobs *jobs = purr_platform_worker_jobs();
    if (!jobs || !jobs->background) return NULL;
    purr_embed *e = calloc(1, sizeof *e);
    if (!e) return NULL;
    e->game = game;
    e->local = calloc(1, game->local_size);
    if (!e->local) {
        free(e);
        return NULL;
    }
    const uint32_t size = game->embed->schema(NULL, 0);
    e->schema = purr_alloc((size_t)size + 1u);
    e->schema_size = game->embed->schema(e->schema, size + 1u);
    purr_embed_workers_frame(e);
    return e;
}

void purr_embed_workers_frame(purr_embed *e)
{
    if (!e || e == &the_embed) return;
    e->game->embed->work_frame(e->local, purr_platform_worker_jobs());
    work_frame(e);
}

void purr_embed_destroy(purr_embed *e)
{
    if (e && e != &the_embed) {
        e->game->local_free(e->local);
        work_free(e);
        free(e->local);
        free(e->schema);
        free(e);
        return;
    }
    if (!here(e)) return;
    // What time travel kept, with the code of the build that made it
    drop_travel_local();
    session_tells_end();
    packets_end();
    forget_givens();
    forget_input();
    first.head = first.match = false;
    memset(&camera_sent, 0, sizeof camera_sent);
    camera_said = false;
    drop_live();
    drop_replay();
    free(travel.saved);
    memset(&travel, 0, sizeof travel);
    wanted_types = 0u; // The next game's types are its own
    shown_local_said = false;
    shown_prefab_count = 0u;
    last_view = VIEW_NONE;
    packet_of_travel = false;
    if (purr_run_game) {
        purr_run_end();
        if (purr_run_game->unload) purr_run_game->unload();
    }
    hold_starts = false;
    purr_run_holds = NULL;
    purr_run_refuses = NULL;
    purr_run_who = PURR_RUN_ANYONE;
    purr_run_consensus = purr_run_registers = false;
    purr_run_hears_verified = true;
    purr_run_region[0] = '\0';
    // What the window measured: the next game's starts from nothing
    purr_run_profiling = false;
    purr_platform_jobs_profile(NULL);
    purr_profile_free(&purr_run_profile);
    purr_profile_window_free(&profile_window);
    free(checkpoint_saved);
    checkpoint_saved = NULL;
    free(carry_saved);
    carry_saved = NULL;
    free(purr_run_carried);
    purr_run_carried = NULL;
    if (share_frame) share_with(NULL, PURR_SHARE_UNASKED);
    share_begun = false;
    { // The other program's network: the next game's is its own to supply. The number goes on, so none comes twice
        const uint32_t serial = network.serial;
        free(network.in);
        free(network.out);
        memset(&network, 0, sizeof network);
        network.serial = serial;
        network_self = 0u;
        purr_run_supplied_network = NULL;
        purr_run_supplied_consensus = purr_run_supplied_opens = purr_run_supplied_codes = false;
        purr_run_open_port = PURR_PORT_UNSAID;
        purr_run_port_missed = 0u;
        purr_platform_room_want(NULL);
    }
#if !defined(__wasm__)
    if (from_library && reload.library) {
        library_close(reload.library);
        purr_own_file_remove(reload.loaded_file);
    }
    if (from_library) {
        drop_held();
        free(library_home);
        free(library_aside);
        library_home = library_aside = NULL;
        memset(&reload, 0, sizeof reload);
    }
#endif
    free(purr_run_pack);
    purr_run_pack = NULL;
    purr_run_pack_size = 0;
    purr_run_game = NULL;
    purr_packet_free(&packet);
    beside_free();
    purr_packet_free(&local_read);
    work_free(e);
    purr_packet_free(&inspected);
    purr_packet_free(&confirmed);
    purr_packet_free(&added);
    if (purr_console_reset) purr_console_reset(true);
    free(schema);
    schema = NULL;
    schema_of = NULL;
    purr_platform_set_relay(NULL);
    purr_platform_set_project_key(NULL);
    purr_run_embedded = false;
    running = false;
}

// The packet about to be written carries what's read, where that was said of the build running
static void packet_wanted(const bool again)
{
    const bool said = wanted_types && purr_run_game && purr_run_game->game->hash == wanted_hash;
    packet.wanted = said ? wanted_bits : NULL;
    packet.wanted_types = said ? wanted_types : 0u;
    packet.shown_local = said && shown_local_said ? shown_local_bits : NULL;
    packet.shown_local_types = said && shown_local_said ? wanted_types : 0u;
    packet.shown_local_prefabs = said && shown_prefab_count ? shown_prefab_bits : NULL;
    packet.shown_local_prefab_count = said ? shown_prefab_count : 0u;
    packet.again = again;
    beside.fresh = true;
    beside.copied = false;
}

static void beside_copy(void)
{
    const uint32_t to = 1u - beside.at;
    if (beside.packets[to].capacity < packet.size) {
        free(beside.packets[to].bytes);
        beside.packets[to].bytes = purr_alloc(packet.capacity);
        beside.packets[to].capacity = packet.capacity;
    }
    if (packet.size) memcpy(beside.packets[to].bytes, packet.bytes, packet.size);
    beside.packets[to].size = packet.size;
    beside.copied = true;
}

static void beside_free(void)
{
    for (uint32_t i = 0; i < 2u; i++) free(beside.packets[i].bytes);
    free(beside.commands);
    memset(&beside, 0, sizeof beside);
}

// A sharded match's other shards this machine follows, handed to the game as a frame's are: for the packet written
// next, which lets go of them
static void hand_shards(void)
{
    if (!purr_run_game->frame_shards) return;
    purr_view_worlds more[PURR_SESSION_VIEWS];
    uint32_t shards[PURR_SESSION_VIEWS];
    const uint32_t n = purr_session_views(purr_run_session, more, shards, PURR_SESSION_VIEWS);
    purr_run_game->frame_shards(more, n < PURR_SESSION_VIEWS ? n : PURR_SESSION_VIEWS);
}

#ifdef PURR_PACKET_CHECKS
// The section after the one at `at` (the first, with `at` 0), or 0 past the last
static uint32_t section_after(const purr_packet *p, uint32_t at)
{
    uint32_t words[2];
    if (at) {
        memcpy(words, p->bytes + at + 16u, sizeof words[0]);
        at += PURR_PACKET_SECTION + words[0];
    } else {
        memcpy(words, p->bytes + 36u, sizeof words[0]);
        at = PURR_PACKET_HEADER + words[0] * PURR_PACKET_ENTITY;
    }
    at = (at + 7u) & ~7u;
    return at + PURR_PACKET_SECTION <= p->size ? at : 0u;
}

// Whatever a packet kept of the last one (purr/embed_game.h, Kept parts) is what it would have written: held against
// one written into nothing, in the builds that check (PURR_PACKET_CHECKS, the sanitizer builds)
static void check_kept(const purr_embed_game *embed, const void *world, const void *previous, const float alpha,
                       const void *local, const uint32_t verified, const purr_packet *p)
{
    if (!world || purr_run_game->frame_shards) return; // (A sharded game keeps nothing, and its shards are handed over once)
    purr_packet whole = {.wanted = p->wanted, .wanted_types = p->wanted_types, .shown_local = p->shown_local,
                         .shown_local_types = p->shown_local_types, .shown_local_prefabs = p->shown_local_prefabs,
                         .shown_local_prefab_count = p->shown_local_prefab_count, .unheard = true, .verified = p->verified,
                         .far_world = p->far_world, .far_previous = p->far_previous, .far_alpha = p->far_alpha};
    embed->view(world, previous, alpha, local, verified, &whole);
    uint32_t entities;
    memcpy(&entities, p->bytes + 36u, sizeof entities);
    const char *wrong = NULL;
    uint32_t type = UINT32_MAX;
    if (memcmp(p->bytes + 36u, whole.bytes + 36u, 4u) != 0
        || memcmp(p->bytes + PURR_PACKET_HEADER, whole.bytes + PURR_PACKET_HEADER, (size_t)entities * PURR_PACKET_ENTITY) != 0) {
        wrong = "its entities";
    }
    for (uint32_t a = section_after(p, 0), b = section_after(&whole, 0); !wrong && a && b; a = section_after(p, a), b = section_after(&whole, b)) {
        uint32_t head[6], wanted[6];
        memcpy(head, p->bytes + a, sizeof head);
        memcpy(wanted, whole.bytes + b, sizeof wanted);
        if (!head[5]) continue; // No stamp: text and lists have the packet's own handles, and an event is in one alone
        if (a != b || memcmp(head, wanted, sizeof head - sizeof head[5]) != 0
            || memcmp(p->bytes + a + PURR_PACKET_SECTION, whole.bytes + b + PURR_PACKET_SECTION, head[4]) != 0) {
            wrong = "a component's rows";
            type = head[1];
        }
    }
    if (wrong) {
        const purr_layout *const layout = purr_run_layout();
        fprintf(stderr, "embed: the view packet kept %s of the last one where they're others (%s; purr/embed_game.h, Kept parts)\n", wrong,
                type != UINT32_MAX && layout && type < layout->type_count ? layout->types[type].name : "the match");
        abort();
    }
    purr_packet_free(&whole);
}
#endif

// Writes a packet of the game's, of `world` and the tick before it; what this machine doesn't predict from the confirmed
// worlds of `frame`, the frame's own, where it's of a frame (NULL: as `world` has it)
static void view_into(purr_packet *p, const void *world, const void *previous, const float alpha, const void *local,
                      const uint32_t verified, const purr_view_worlds *frame)
{
    p->far_world = frame ? frame->verified : NULL;
    p->far_previous = p->far_world ? frame->verified_previous : NULL;
    p->far_alpha = p->far_world ? frame->verified_alpha : 1.0f;
    const purr_embed_game *embed = purr_run_game->embed;
    // Counted from another number in each packet and each time the program is started or its library loaded again: a host
    // that has a packet of before takes nothing of the first one for the same
    if (!p->stamp) p->stamp = (uint32_t)(((purr_time_now_ns() ^ (uintptr_t)p) * UINT64_C(0x9E3779B97F4A7C15)) >> 32);
    if (!world) previous = purr_session_over(purr_run_session); // What the last match came to outlives it
    embed->view(world, previous, alpha, local, verified, p);
#ifdef PURR_PACKET_CHECKS
    check_kept(embed, world, previous, alpha, local, verified, p);
#endif
}

// The other program has the last packet, and its events. How many of the match's it didn't hear (purr_packet_heard)
static uint32_t view_taken(void)
{
    const purr_embed_game *embed = purr_run_game ? purr_run_game->embed : NULL;
    return embed && embed->taken ? embed->taken() : 0u;
}

// The frame's view packet, from the worlds the frame's views saw; `again` for the last frame's, written again.
static void write_view(const bool unblended, const bool again)
{
    const purr_embed_game *embed = purr_run_game ? purr_run_game->embed : NULL;
    last_view = unblended ? VIEW_MATCH_UNBLENDED : VIEW_MATCH;
    packet_of_travel = false;
    packet_wanted(again);
    if (!embed || !embed->view) {
        purr_packet_begin(&packet);
        purr_packet_end(&packet, purr_run_game ? purr_run_game->game->hash : 0, false, 0, 0, 1.0f, 0);
        return;
    }
    purr_view_worlds view = purr_session_view(purr_run_session);
    if (unblended) {
        view.previous = view.verified_previous = NULL;
        view.alpha = view.verified_alpha = 1.0f;
    }
    const purr_session_status status = purr_session_status_of(purr_run_session);
    hand_shards();
    view_into(&packet, view.current, view.previous, view.alpha, purr_run_local, status.client.verified_tick, &view);
}

// ---------------------------------------------------------------------------
// Time travel

static uint32_t travel_rate(void)
{
    return purr_run_rate();
}

static uint32_t travel_keep_ticks(void)
{
    // The desync check keeps a second of worlds where time travel keeps none: the match's own, to compare with
    const float seconds = travel.keep_seconds > 0.0f ? travel.keep_seconds : desync_on ? 1.0f : 0.0f;
    const double ticks = (double)seconds * (double)travel_rate() + 0.5;
    return ticks < 2.0 ? 2u : ticks > 1e6 ? 1000000u : (uint32_t)ticks;
}

// What the other program gave the game's local fields (purr_embed_local_object), kept while time travel keeps
// anything: frames that show another tick run on a local state of their own (show_frame), which is given the same as
// it's made and as more is given, so a tick shown again has the other program's objects as the match's own frames
// do. By field and entity, the latest of each; of the build that's running (another layout's fields are elsewhere,
// and the other program gives them again).
typedef struct embed_given {
    uint32_t type, offset, size;
    uint64_t birth, lineage;
    uint8_t value[sizeof(uint64_t)]; // An object's number, as its field holds it
} embed_given;
enum { EMBED_GIVEN_MOST = 16384 }; // Past this many the oldest goes: a debugger's memory, not a game's

static embed_given *givens;
static uint32_t given_count, given_capacity, given_next;
static uint64_t givens_of; // The layout's hash they're of

static void forget_givens(void)
{
    free(givens);
    givens = NULL;
    given_count = given_capacity = given_next = 0;
}

static void give_again(void *local)
{
    const purr_embed_game *embed = purr_run_game ? purr_run_game->embed : NULL;
    if (!embed || !embed->set_local || givens_of != purr_run_game->game->hash) return;
    for (uint32_t i = 0; i < given_count; i++) {
        const embed_given *g = &givens[i];
        embed->set_local(local, (int32_t)g->type, g->offset, g->birth, g->lineage, g->value, g->size);
    }
}

// The local state of frames showing another tick, let go with the code of the build that made it
static void drop_travel_local(void)
{
    last_view = VIEW_NONE; // What the last packet was written from may go with it: not written again
    if (travel.local && purr_run_game) purr_run_game->local_free(travel.local);
    free(travel.local);
    free(travel.start);
    travel.local = travel.start = NULL;
    travel.heard_of = NULL;
    purr_event_log_free(&travel.events);
}

static void drop_live(void)
{
    last_view = VIEW_NONE;
    if (travel.live && purr_run_session && travel.recorded == purr_run_session) purr_session_record(purr_run_session, NULL);
    purr_timeline_destroy(travel.live);
    travel.live = NULL;
    travel.recorded = NULL;
    travel.game = NULL;
    travel.paused = travel.step = travel.resuming = false;
}

static void drop_replay(void)
{
    last_view = VIEW_NONE;
    purr_timeline_destroy(travel.replay);
    travel.replay = NULL;
    travel.playing = false;
}

// Why the match can't pause now; "" when it can. `recorded`: and it must have been recorded
static const char *travel_why(const bool recorded)
{
    if (!purr_run_session || !purr_run_game) return "there's no match";
    const purr_session_status status = purr_session_status_of(purr_run_session);
    if (!status.server && status.client.state != PURR_SESSION_CONNECTED) {
        return status.client.state == PURR_SESSION_OFFLINE ? "this machine is in no match" : "this machine isn't in the match yet";
    }
    if (travel.keep_seconds <= 0.0f) return "time travel is off";
    if (recorded && !purr_timeline_started(travel.live)) {
        return status.server && !purr_run_game->game->shards ? "the match hasn't started"
                                                             : "the server hasn't confirmed any ticks yet";
    }
    return "";
}

static bool travel_background(void);

// A match another machine runs, followed (purr_session_recorder.verified): each tick this machine has had confirmed
// is kept, but while the frames hold a tick of it (or show a recording): the ticks they can show stay as they were at
// the pause, and it's followed again, from its latest, as they go on
static void travel_verified(void *user, const uint32_t tick, const void *world, const purr_event_log *heard)
{
    if (!travel.paused || !travel_background()) purr_timeline_follow(user, tick, world, heard);
}

// ...and a sharded match's other worlds beside it (purr_session_recorder.beside), held alike. A sharded match this
// machine runs with nobody else in it really pauses, so it's followed through a pause: its steps are kept as they're
// confirmed
static void travel_beside(void *user, const uint32_t tick, const uint32_t count, const void *const *worlds,
                          const uint32_t *shards)
{
    if (!travel.paused || !travel_background()) purr_timeline_follow_beside(user, tick, count, worlds, shards);
}

// A build of the same layout keeps what was kept, which it shows and frees from now on; another, or a full
// reload, starts it over. When the desync check is on, drop `travel.live` across a reload so ticks played by
// the old build are never re-executed by the new build's code against the old build's recorded hashes.
// Before the old build's code goes (reload_library.inc's reload_before) or a checkpoint replaces the session.
static void travel_reload(const purr_host_game *old, const purr_host_game *next)
{
    drop_travel_local();
    if (!desync_on && next && purr_same_data(old, next)) {
        purr_timeline_set_game(travel.live, next->game);
        purr_timeline_set_game(travel.replay, next->game);
        purr_timeline_set_layout(travel.live, next->layout); // The old build's description goes with its code
        purr_timeline_set_layout(travel.replay, next->layout);
        if (travel.live) travel.game = next->game;
        return;
    }
    const bool paused = travel.paused;
    drop_live();
    drop_replay();
    travel.paused = paused; // ...at the latest tick of the match as it goes on
    travel.shown = UINT32_MAX;
}

#if !defined(__wasm__)
// Before the old build's code goes: what was made of it isn't the next one's. Told apart by where the builds are, a
// build that loads where one before it was would be taken for that one
static void embed_reload(const purr_host_game *old, const purr_host_game *next)
{
    schema_of = NULL;
    work_reload(&the_embed, old);
    input_leaves();
    travel_reload(old, next);
}
#endif

// The match recorded, as time travel is on and there's one this machine runs; and a pause that can't last ends
static void travel_follow(void)
{
    const bool wanted = (travel.keep_seconds > 0.0f || desync_on) && purr_run_session && purr_run_game;
    if (!wanted || (travel.live && (travel.recorded != purr_run_session || travel.game != purr_run_game->game))) {
        const bool paused = travel.paused;
        drop_live();
        travel.paused = paused && wanted;
    }
    if (wanted && !travel.live) {
        travel.live = purr_timeline_create(&(purr_timeline_desc){
            .game = purr_run_game->game, .keep = travel_keep_ticks(), .jobs = purr_run_jobs(),
            .layout = purr_run_game->layout});
        if (!travel.live) return;
        travel.recorded = purr_run_session;
        travel.game = purr_run_game->game;
        purr_session_recorder recorder = purr_timeline_recorder(travel.live);
        recorder.verified = travel_verified;
        recorder.beside = travel_beside;
        purr_session_record(purr_run_session, &recorder);
    }
    // A match kept the other way than it is now (this machine took over one it followed, say): it starts over with
    // what the session says next
    if (travel.live && purr_timeline_started(travel.live)
        && purr_timeline_follows(travel.live) != purr_session_follows(purr_run_session)) {
        const bool paused = travel.paused;
        drop_live();
        travel.paused = paused;
        return;
    }
    if (travel.paused && !travel.replay && travel_why(true)[0]) travel.paused = travel.step = false; // It goes on
}

// Ticks a frame comes past at most with each of them heard: a jump further on, like one back, hears the tick it
// lands on alone
#define TRAVEL_HEARD_MOST 64u

// The most ticks the desync check replays in a frame: it catches up with a match it started late four times as fast as
// the match goes at 60 a second, and costs about a tick's time a tick once it has
#define DESYNC_BUDGET 8u
// The ticks found otherwise that are said; past them, nothing until the check is turned on again
#define DESYNC_SAID 3u

// A tick found otherwise said as a problem: `head`, then the fields where world `a` and `b` of `tick` differ, or why
// that isn't said (`a` or `b` NULL: `gone`)
static void say_desync(const char *head, const uint32_t tick, const void *a, const char *a_name, const void *b,
                       const char *b_name, const char *gone)
{
    char text[4400];
    const char *more = desync_found == DESYNC_SAID ? " (Turn the check off and on to see more ticks.)" : "";
    const purr_embed_game *embed = purr_run_game->embed;
    const purr_layout *layout = embed ? embed->layout : NULL; // What's compared is packets
    if (!a || !b || !layout || !embed || !embed->view) {
        snprintf(text, sizeof text, "%s%s Can't show where the worlds differ: %s.", head, more,
                 !a || !b ? gone : "this build has no description of its data");
        problem("%s", text);
        return;
    }
    purr_packet *views[2] = {&desync_replayed, &desync_played};
    const void *worlds[2] = {a, b};
    for (int i = 0; i < 2; i++) {
        views[i]->wanted = NULL;
        views[i]->wanted_types = 0u;
        views[i]->shown_local = views[i]->shown_local_prefabs = NULL;
        views[i]->again = false;
        views[i]->unheard = true;
        view_into(views[i], worlds[i], NULL, 1.0f, purr_run_local, tick, NULL);
    }
    char diff[3000];
    const uint32_t count = purr_packet_diff(layout, &embed->shapes, desync_replayed.bytes, desync_replayed.size, a_name,
                                            desync_played.bytes, desync_played.size, b_name, 12u, diff, sizeof diff);
    snprintf(text, sizeof text, "%s%s %s\n%s", head, more,
             count ? "Where the two worlds differ:" : "The components are the same; only engine state differs, such as table order or a waiting task.",
             count ? diff : "");
    problem("%s", text);
}

// The desync check (purr_embed_desync_check): the ticks recorded since its last frame made again, and a tick that comes
// out otherwise said, with where the two worlds differ, as a problem
static void desync_frame(void)
{
    if (!desync_on || !travel.live || !purr_run_game) return;
    purr_timeline_mismatch found;
    purr_timeline_verify(travel.live, DESYNC_BUDGET, &found);
    if (!found.tick || desync_found >= DESYNC_SAID) return; // A game that leaks every tick says it three times
    desync_found++;
    char head[400];
    snprintf(head, sizeof head,
             "Tick %u gave a different result when run again (world hash %016llx, the match's %016llx), so this game can "
             "desync. Simulated code must read only the match's world and its inputs, not a static, the clock or "
             "uninitialized memory, and can't depend on thread order.",
             found.tick, (unsigned long long)found.got, (unsigned long long)found.expected);
    say_desync(head, found.tick, found.replayed, "run again", found.played, "played",
               "that tick's world is no longer kept");
}

// What the server's world and this machine's differ in, when a client's tick came out otherwise than the server's and
// the server sent its world again (purr_session_difference_of): both of the tick that world is of
static void difference_frame(void)
{
    if (!purr_run_session) return;
    purr_session_keep_differences(purr_run_session, desync_on); // A match started since is the session's anew
    purr_client_difference found;
    if (!desync_on || !purr_session_difference_of(purr_run_session, &found) || desync_found >= DESYNC_SAID) return;
    desync_found++;
    char head[700];
    snprintf(head, sizeof head,
             "Tick %u gave a different result here than on the server, so the server sent its world again. Simulated code "
             "must read only the match's world and its inputs, not a static, the clock or uninitialized memory, and "
             "can't depend on thread order. The worlds below are from tick %u, so differences from tick %u may have "
             "spread.",
             found.tick, found.compared, found.tick);
    say_desync(head, found.compared, found.mine, "this machine", found.theirs, "the server",
               "some frames needed to reach the server's tick are missing");
}

void purr_embed_desync_check(purr_embed *e, const bool on)
{
    if (!here(e) || on == desync_on) return;
    const bool paused = travel.paused;
    drop_live(); // Made again at the next frame, recorded from there
    travel.paused = paused && travel.keep_seconds > 0.0f;
    desync_on = on;
    desync_found = 0;
}

void purr_embed_correction_smoothing(purr_embed *e, const float scale)
{
    if (!here(e)) return;
    if (!(scale >= 0.0f) || !purr_is_finite_f(scale)) {
        problem("purr: correction smoothing can't be %g, so it stays %g. Set a number from 0: 1 follows the connection, 2 "
                "is twice as soft, and 0 shows corrections at once", (double)scale, (double)purr_run_smoothing);
        return;
    }
    purr_run_smoothing = scale;
}

// What the frames showing `t`'s ticks hear as they come to show `tick`, for show_frame's local handlers (and the
// packet's EVENTS): what each tick sent that they came past since the one they last showed, in order, as the machine
// that ran the match heard it (each run again: purr_timeline_heard); or, at a tick they didn't come to that way (the
// first one shown, one before it, one far after it), what the tick that made its world sent. A tick shown again
// sends nothing again. Before its world is asked for, which this may make another.
static void travel_gather(purr_timeline *t, const uint32_t tick)
{
    const bool following = travel.local && travel.heard_of == t;
    if (following && travel.heard_tick == tick) return;
    uint32_t from = tick;
    if (following && tick > travel.heard_tick && tick - travel.heard_tick <= TRAVEL_HEARD_MOST) from = travel.heard_tick + 1u;
    if (purr_run_game->events) {
        for (uint32_t at = from; at >= from && at <= tick; at++) purr_timeline_heard(t, at, &travel.events);
    }
    travel.heard_of = t;
    travel.heard_tick = tick;
}

// The world after `tick` ticks of `t` for a frame to show, what it hears of it gathered first
static const void *travel_world(purr_timeline *t, const uint32_t tick)
{
    travel_gather(t, tick);
    return purr_timeline_world(t, tick);
}

// A sharded match's other worlds kept beside the tick shown (travel_gather's timeline), handed to the game as a
// frame's are (purr_session_views): for the frame or the packet that comes next, which lets go of them
static void hand_beside(const uint32_t tick)
{
    if (!purr_run_game->frame_shards) return;
    const void *worlds[PURR_SESSION_VIEWS];
    uint32_t shards[PURR_SESSION_VIEWS];
    purr_view_worlds more[PURR_SESSION_VIEWS];
    const uint32_t n = travel.heard_of ? purr_timeline_beside(travel.heard_of, tick, worlds, shards, PURR_SESSION_VIEWS) : 0u;
    for (uint32_t i = 0; i < n; i++) {
        more[i] = (purr_view_worlds){.current = worlds[i], .alpha = 1.0f, .verified = worlds[i], .verified_alpha = 1.0f,
                                     .verified_tick = tick};
    }
    purr_run_game->frame_shards(more, n);
}

// A frame showing `world`, the world after `tick` ticks, with `player` this machine's: the views on a local state
// of their own, with no session, as nothing of it may reach the match. Its local handlers hear what travel_gather
// found.
static void show_frame(const void *world, const uint32_t tick, const uint32_t player, const purr_embed_input *input,
                       const float width, const float height)
{
    const purr_host_game *game = purr_run_game;
    if (!travel.local) {
        travel.local = calloc(1, game->local_size);
        travel.start = calloc(1, game->game->start_size ? game->game->start_size : 1u);
        if (!travel.local || !travel.start) purr_out_of_memory();
        purr_run_bind_io(game, travel.local);
        game->local_init(travel.local);
        give_again(travel.local); // What the other program gave the match's own local fields
    }
    void *local = travel.local;
    write_camera(local);
    purr_platform_embed_frame(input, purr_f2(width, height));
    purr_platform_poll(&purr_run_devices);
    game->frame_time(local, 0.0f);
    const purr_player_id who = player ? purr_player_from_index((int32_t)player - 1) : (purr_player_id){0};
    game->set_session(local, PURR_SESSION_CONNECTED, who, 0, true, false, "");
    purr_views_begin(&purr_run_views, &purr_run_devices);
    purr_run_views.jobs = purr_platform_worker_jobs(); // As a frame's are (purr/host.h)
    // What the ticks it came past sent: its local handlers run first, as a frame's do (purr/host.h)
    if (game->events) game->events(local, &travel.events);
    const purr_engine *const engine = purr_engine_of(game->game);
    const purr_jobs *const loops_before = engine->loops_enter(purr_run_views.jobs); // As a frame's views have it (purr/host.h)
    hand_beside(tick);
    game->frame(world, NULL, 1.0f, world, NULL, 1.0f, local, &purr_run_views);
    engine->loops_leave(loops_before);
    // What's pressed, sent or asked for while another tick shows goes nowhere
    purr_devices_consume(&purr_run_devices);
    if (game->command && game->command_sent) {
        for (uint32_t i = 0; i <= purr_game_command_channels(game->game); i++) {
            const uint32_t channel = purr_run_command_channel(i);
            uint32_t size;
            while (game->command(local, channel, &size)) game->command_sent(local, channel);
        }
    }
    purr_session_request request;
    while (game->take_request(local, &request, travel.start)) {}
    const purr_embed_game *embed = game->embed;
    last_view = travel.replay ? VIEW_REPLAYED : VIEW_SHOWN;
    last_view_tick = tick;
    packet_of_travel = true;
    packet_wanted(false);
    if (embed && embed->view) {
        hand_beside(tick); // In the packet too, as write_view's
        view_into(&packet, world, NULL, 1.0f, local, tick, NULL);
    }
}

// Players of other machines are in the match, or it's another machine's: it never stops for them
static bool travel_background(void)
{
    return purr_run_session
        && (purr_session_remote_players(purr_run_session) > 0u || !purr_session_status_of(purr_run_session).server);
}

// A room that couldn't open, in the other program's log: its developer's to mend, most often, and the match goes on
static void said_consensus(void)
{
    // ...and one whose relay is too far for this player's inputs, once a match: it shows as moving and being put back
    static bool said_late;
    const purr_client_status c = purr_session_status_of(purr_run_session).client;
    if (c.state != PURR_SESSION_CONNECTED) said_late = false;
    else if (c.inputs_late && !said_late) {
        char text[512];
        said_late = true;
        snprintf(text, sizeof text, "purr: most of this player's inputs reach the Consensus room too late to count, so the match goes "
                 "on without them and puts the player back. The round trip to the relay was last measured at %u ms, and inputs "
                 "can be in time over about 400. Set Region to one near all the players on the machine that opens the room, or "
                 "check this machine's connection and VPN.", (unsigned)c.ping_ms);
        notice(text);
    }
    if (!purr_run_consensus_failure[0]) return;
    problem("purr: couldn't open the match to other players. %s", purr_run_consensus_failure);
    purr_run_consensus_failure[0] = '\0';
}

// The match's frame, unseen, while the frames show another tick: as if this machine's player let go of everything
static void background_frame(const float dt, const float width, const float height)
{
    static const purr_embed_input none;
    purr_platform_embed_frame(&none, purr_f2(width, height));
    purr_run_frame(NULL, dt);
    // What the match's own handlers heard of it is in no packet the other program gets: the one the frame shows has the
    // tick shown's
    write_view(false, false);
    view_taken();
}

static uint32_t own_player(void)
{
    return purr_run_session ? purr_session_status_of(purr_run_session).client.player.id : 0u;
}

// A recording's frame: its ticks made as they come at the tick rate while it plays, the one reached shown
static void replay_frame(const float dt, const purr_embed_input *input, const float width, const float height)
{
    purr_timeline *r = travel.replay;
    const uint32_t last = purr_timeline_last(r);
    if (travel.playing) {
        const uint32_t rate = travel.about.tick_rate ? travel.about.tick_rate : travel_rate();
        travel.played += dt;
        if (travel.played > 0.25) travel.played = 0.25; // A frame that took long doesn't race through the ticks after it
        while (travel.played * rate >= 1.0 && travel.replay_shown < last) {
            travel.played -= 1.0 / rate;
            if (!travel_world(r, travel.replay_shown + 1u)) {
                travel.playing = false;
                break;
            }
            travel.replay_shown++;
        }
        if (travel.replay_shown >= last) travel.playing = false;
    }
    const void *world = travel_world(r, travel.replay_shown);
    if (world) show_frame(world, travel.replay_shown, travel.about.player, input, width, height);
}

// What the session counts, a second (purr_embed_status), from one look to the next a little after
static void measure_rates(const float dt)
{
    rates.since += dt;
    if (rates.since < PURR_EMBED_RATE_SECONDS || !purr_run_session) return;
    const purr_session_status s = purr_session_status_of(purr_run_session);
    const uint32_t match = purr_session_generation(purr_run_session);
    const bool same = rates.looked && rates.match == match; // The first look at a match has none before it to compare with
    const double a_second = 1.0 / rates.since;
#define RATE(now, then) ((uint32_t)(same && (now) > (then) ? (double)((now) - (then)) * a_second + 0.5 : 0.0))
    rates.sent_rate = RATE(s.sent_bytes, rates.sent);
    rates.received_rate = RATE(s.received_bytes, rates.received);
    rates.again_rate = RATE(s.client.again_ticks, rates.again);
#undef RATE
    rates.sent = s.sent_bytes;
    rates.received = s.received_bytes;
    rates.again = s.client.again_ticks;
    rates.match = match;
    rates.looked = true;
    rates.since = 0.0;
}

// The session's clock is the frames' sum: a length that's none (NaN too) adds nothing
static float frame_length(const float seconds)
{
    return seconds >= 0.0f && seconds <= 3600.0f ? seconds : 0.0f;
}

// What a frame does before anything of it shows: a new build taken in, what the program said and wants to know
static void frame_head(const float dt)
{
    measure_rates(dt);
    last_view = VIEW_NONE;
    if (purr_run_profiling) purr_profile_window_frame(&profile_window, &purr_run_profile, dt);
    // A start held for an opening (purr_embed_desc.start_held) until now: one held this frame, by a build that
    // starts over, waits for the next, so the other program can give it one
    if (purr_run_game) purr_run_release_start();
#if !defined(__wasm__)
    if (from_library) { // A new build, as purr run's host takes one: between two frames, paused or not
        reload.since_check += dt;
        if (reload.since_check >= 0.1f) {
            reload.since_check = 0.0f;
            check();
        }
        take_waiting(); // Every frame: a sharded match can change build only now and then
        if (reload.restart_requested && purr_run_game) {
            check();
            restart();
            reload.restart_requested = false;
        }
    }
#endif
    if (!purr_run_game) return; // A build that didn't load after a restart: it said why
    packets_heard();
    input_again(-1);
    write_camera(purr_run_local);
    travel_follow();
    desync_frame();
    difference_frame();
}

// The match's frame, or the rest of one that purr_embed_frame_first began
static double match_frame(const float dt)
{
    purr_run_frame(NULL, dt);
    said_consensus();
    // A join this machine's match refused because the joiner's build is another: once a joiner, in the other
    // program's log (its Console), as a notice: the joiner's build is no fault of the host's
    for (uint32_t n = purr_run_refused_builds(); n; n--) notice(PURR_RUN_REFUSED_LINE);
    char stood[PURR_RUN_STOOD_BYTES];
    if (purr_run_stood_still(stood, sizeof stood)) notice(stood);
    char missed[PURR_RUN_MISSED_BYTES];
    if (purr_run_missed_events(missed, sizeof missed)) notice(missed);
#if !defined(__wasm__)
    if (from_library) rejoin(dt);
#endif
    if (share_frame) share_frame();
    write_view(false, false);
    work_frame(&the_embed);
    return purr_session_until_tick(purr_run_session);
}

bool purr_embed_frame_first(purr_embed *e, const float seconds, const purr_embed_input *input, const float width, const float height)
{
    if (e != &the_embed || beside.on || !here(e) || first.head || !purr_run_game || !purr_run_session) return false;
    if (!network.supplied || network.carried || !purr_session_inputs_first(purr_run_session)) return false;
    first.head = true;
    frame_head(frame_length(seconds));
    if (!purr_run_game || !purr_run_session || travel.replay || travel.paused || travel.resuming) return false;
    first.match = true;
    purr_platform_embed_frame(input, purr_f2(width, height));
    purr_run_frame_begin(frame_length(seconds));
    return purr_run_session && purr_session_update_first(purr_run_session, purr_run_now);
}

double purr_embed_frame(purr_embed *e, const float seconds, const purr_embed_input *input, const float width, const float height)
{
    if (!here(e)) return 0.0;
    if (!on_beside) beside.on = purr_run_beside = false;
    const float dt = frame_length(seconds);
    const bool headed = first.head, begun = first.match;
    first.head = first.match = false;
    if (!headed) frame_head(dt);
    if (!purr_run_game) return 0.0;
    if (begun) return match_frame(dt);
    const bool background = (travel.replay || travel.paused) && travel_background();
    if (background) background_frame(dt, width, height);
    if (travel.replay) {
        replay_frame(dt, input, width, height);
        work_frame(&the_embed);
        return 1.0 / travel_rate();
    }
    if (travel.paused) {
        const uint32_t last = purr_timeline_last(travel.live);
        const void *world = travel.shown < last ? travel_world(travel.live, travel.shown) : NULL;
        if (!world && background) world = travel_world(travel.live, travel.shown = last); // Gone: the latest
        if (world) {
            show_frame(world, travel.shown, own_player(), input, width, height);
            work_frame(&the_embed);
            return 1.0 / travel_rate();
        }
        // The latest tick, as it is: no time passes for the match but a step's, to just past its next tick
        purr_platform_embed_frame(input, purr_f2(width, height));
        const float step = travel.step ? (float)(purr_session_until_tick(purr_run_session) + 1e-6) : 0.0f;
        // What local code (or the other program) sent while paused goes into the step's tick, not the one after
        if (travel.step) purr_run_send_commands();
        // A step asked for before the match began (its first frames, while its server waits for this machine's own
        // player: purr_session_waiting) is the match's first tick. No tick can run in a frame that finds it waiting,
        // so the step is kept for the one that doesn't, and the frames until then pass the time the start takes.
        if (!purr_session_waiting(purr_run_session)) travel.step = false;
        purr_run_unblended = true;
        purr_run_frame(NULL, step);
        purr_run_unblended = false;
        travel.shown = purr_timeline_last(travel.live);
        write_view(true, false);
        work_frame(&the_embed);
        return 1.0 / travel_rate();
    }
    purr_platform_embed_frame(input, purr_f2(width, height));
    if (travel.resuming) {
        travel.resuming = false;
        // As for a step, the first update can already run all the ticks due this frame.
        purr_run_send_commands();
    }
    return match_frame(dt);
}

#if !defined(__wasm__)
static void beside_frame(void *unused)
{
    (void)unused;
    on_beside = true;
    purr_embed_frame(&the_embed, beside.seconds, beside.has_input ? &beside.input : NULL, beside.width, beside.height);
    if (beside.fresh && !beside.copied) beside_copy();
    on_beside = false;
    atomic_store_explicit(&beside.done, true, memory_order_release);
}
#endif

bool purr_embed_frame_begin(purr_embed *e, const float seconds, const purr_embed_input *input, const float width, const float height)
{
#if defined(__wasm__)
    (void)e; (void)seconds; (void)input; (void)width; (void)height;
    return false; // A page's thread can't wait for another
#else
    if (!here(e)) return false;
    const purr_jobs *const jobs = purr_platform_jobs();
    if (!jobs || !jobs->lead || !jobs->led) return false;
    // The thread has the ticks this player missed, and there's little else to a frame until they've run
    if (purr_run_session && purr_session_comes_late(purr_run_session)) return false;
    // A tick beside the frame before (ticksAlongsideViews) ends here, on the thread that began it
    if (purr_run_session) purr_session_set_alongside(purr_run_session, false);
    purr_embed_status_of(e, &beside.status);
    if (!beside.reads_copy && packet.size) {
        // What the program was last given is `packet`'s own: it keeps those bytes, and `packet` goes on in others
        free(beside.packets[beside.at].bytes);
        beside.packets[beside.at].bytes = packet.bytes;
        beside.packets[beside.at].size = packet.size;
        beside.packets[beside.at].capacity = packet.capacity;
        packet.bytes = purr_alloc(packet.capacity);
        memcpy(packet.bytes, beside.packets[beside.at].bytes, packet.size);
        beside.reads_copy = true;
        beside.fresh = beside.copied = false;
    }
    beside.seconds = seconds;
    beside.width = width;
    beside.height = height;
    beside.has_input = input != NULL;
    if (input) beside.input = *input;
    packets_begin_beside();
    beside.jobs = jobs;
    atomic_store_explicit(&beside.done, false, memory_order_relaxed);
    beside.on = beside.going = purr_run_beside = true;
    if (jobs->lead(jobs->self, beside_frame, NULL)) return true;
    beside.on = beside.going = purr_run_beside = false; // The system gave the pool no thread for it
    return false;
#endif
}

bool purr_embed_frame_ready(purr_embed *e, const bool wait)
{
    if (e != &the_embed || !beside.going) return true;
    if (!wait && !atomic_load_explicit(&beside.done, memory_order_acquire)) return false;
    beside_land();
    return true;
}

// Waits for the frame begun beside the program, and sends the commands kept since
static void beside_land(void)
{
    beside.jobs->led(beside.jobs->self);
    beside.going = false;
    const uint32_t count = beside.command_count;
    beside.command_count = 0;
    for (uint32_t i = 0; i < count; i++) {
        beside_command *c = &beside.commands[i];
        if (!purr_embed_command(&the_embed, c->type, c->birth, c->lineage, c->value, c->size)) {
            problem("purr: a command sent while the match ran its frame did nothing: %s", refused);
        }
        free(c->value);
    }
    packets_kept_send();
}

static void beside_keep(const uint32_t type, const uint64_t birth, const uint64_t lineage, const void *value, const uint32_t size)
{
    if (beside.command_count == beside.command_capacity) {
        const uint32_t capacity = beside.command_capacity ? beside.command_capacity * 2u : 16u;
        beside.commands = purr_realloc(beside.commands, beside.command_capacity * sizeof *beside.commands,
                                       capacity * sizeof *beside.commands);
        beside.command_capacity = capacity;
    }
    beside_command *c = &beside.commands[beside.command_count++];
    *c = (beside_command){.type = type, .size = size, .birth = birth, .lineage = lineage, .value = purr_alloc(size ? size : 1u)};
    if (size) memcpy(c->value, value, size);
}

void purr_embed_travel_of(const purr_embed *e, purr_embed_travel *out)
{
    *out = (purr_embed_travel){0};
    if (!here(e) || !purr_run_game) return;
    snprintf(out->why, sizeof out->why, "%s", travel_why(true));
    snprintf(out->refused, sizeof out->refused, "%s", travel.refused);
    out->tick_rate = travel_rate();
    const void *shown = NULL;
    if (travel.replay) {
        purr_timeline *r = travel.replay;
        out->state = PURR_TRAVEL_REPLAY;
        out->first = purr_timeline_first(r);
        out->kept = purr_timeline_kept(r);
        out->last = purr_timeline_last(r);
        out->shown = travel.replay_shown;
        out->playing = travel.playing;
        out->other_build = travel.about.other_layout ? 2u : travel.about.other_build ? 1u : 0u;
        out->fields_reset = travel.about.fields_reset;
        out->entities_dropped = travel.about.entities_dropped;
        out->tasks_dropped = travel.about.tasks_dropped;
        if (travel.about.tick_rate) out->tick_rate = travel.about.tick_rate;
        purr_timeline_check check;
        purr_timeline_check_of(r, &check);
        out->checked = check.checked;
        out->differs = check.differs;
        out->unreadable = check.unreadable;
        out->expected = check.expected;
        out->got = check.got;
        shown = purr_timeline_world(r, travel.replay_shown);
    } else if (travel.live && purr_timeline_started(travel.live)) {
        purr_timeline *t = travel.live;
        out->first = purr_timeline_first(t);
        out->kept = purr_timeline_kept(t);
        out->last = purr_timeline_last(t);
        out->state = travel.paused ? PURR_TRAVEL_PAUSED : out->why[0] ? PURR_TRAVEL_NONE : PURR_TRAVEL_LIVE;
        out->background = travel_background();
        out->followed = purr_timeline_follows(t) ? (purr_run_game->game->shards ? 2u : 1u)
                      : purr_session_status_of(purr_run_session).server ? 0u : 3u;
        out->shown = travel.paused && travel.shown < out->last ? travel.shown : out->last;
        if (travel.paused) shown = purr_timeline_world(t, out->shown);
    } else {
        out->state = travel.keep_seconds > 0.0f ? PURR_TRAVEL_NONE : PURR_TRAVEL_OFF;
    }
    if (shown) out->hash = purr_run_game->game->hash_world(shown);
    // What each call below would do something of
    const bool replay = out->state == PURR_TRAVEL_REPLAY, live = out->state == PURR_TRAVEL_LIVE;
    const bool still = replay ? !out->playing : out->state == PURR_TRAVEL_PAUSED;
    const bool at_last = out->shown >= out->last;
    out->can = (replay || live || still ? PURR_TRAVEL_CAN_PAUSE : 0u)
             | (still && out->shown > out->first ? PURR_TRAVEL_CAN_BACK : 0u)
             | (still && !(at_last && (replay || out->background)) ? PURR_TRAVEL_CAN_STEP : 0u)
             | (still && !replay && !out->followed ? PURR_TRAVEL_CAN_CONTINUE : 0u)
             | ((live || still) && !replay && out->followed != 1u && out->followed != 2u ? PURR_TRAVEL_CAN_SAVE : 0u)
             | (out->state != PURR_TRAVEL_OFF ? PURR_TRAVEL_CAN_OPEN : 0u);
}

// The words of purr_embed_words, kept until the next asking
static char words[512];

static void session_words(void)
{
    purr_embed_status s;
    purr_embed_status_of(&the_embed, &s);
    if (s.consensus == 1u) snprintf(words, sizeof words, "Opening a Consensus room...");
    else if (s.state == PURR_SESSION_CONNECTING) snprintf(words, sizeof words, "Connecting...");
    else if (s.state == PURR_SESSION_OFFLINE) snprintf(words, sizeof words, "Not in a match");
    else if (s.consensus == 2u) snprintf(words, sizeof words, "In a Consensus room as player %u, %u ms", (unsigned)s.player, (unsigned)s.ping_ms);
    else if (!s.server) snprintf(words, sizeof words, "Joined as player %u, %u ms", (unsigned)s.player, (unsigned)s.ping_ms);
    else if (!s.player) snprintf(words, sizeof words, "Server running, no player here");
    else snprintf(words, sizeof words, "%s", s.open ? "Hosting" : "Playing alone");
}

static void travel_words(const bool note)
{
    purr_embed_travel t;
    purr_embed_travel_of(&the_embed, &t);
    const unsigned shown = (unsigned)t.shown, last = (unsigned)t.last;
#define WORDS(...) snprintf(words, sizeof words, __VA_ARGS__)
    if (!note) {
        if (t.state == PURR_TRAVEL_LIVE) WORDS("Tick %u, keeping from %u, %u a second", last, (unsigned)t.first, (unsigned)t.tick_rate);
        else if (t.state == PURR_TRAVEL_PAUSED)
            WORDS("Tick %u of %u%s", shown, last, t.background ? ". The match keeps running for the others" : "");
        else if (t.state == PURR_TRAVEL_REPLAY) WORDS("Recording: tick %u of %u%s", shown, last, t.playing ? ", playing" : "");
        return;
    }
    // The last recording given wasn't shown, which is what the developer just asked for
    if (t.refused[0]) WORDS("The recording wasn't shown: %s.", t.refused);
    else if (t.state == PURR_TRAVEL_NONE) WORDS("The match can't be paused: %s.", t.why);
    else if (t.state != PURR_TRAVEL_REPLAY) return;
    else if (t.differs)
        WORDS("Tick %u gives a different result in this build than in the recording (world hash %016llx, recorded %016llx).",
              (unsigned)t.differs, (unsigned long long)t.got, (unsigned long long)t.expected);
    else if (t.unreadable) WORDS("This build can't replay tick %u of the recording.", (unsigned)t.unreadable);
    else if (t.other_build == 2u) {
        purr_checkpoint_loaded lost = {.fields_reset = t.fields_reset,
                                       .carried = {.entities_dropped = t.entities_dropped, .tasks_dropped = t.tasks_dropped}};
        memcpy(lost.carried.gone_named, travel.about.gone_named, sizeof lost.carried.gone_named);
        char what[400];
        purr_checkpoint_lost(&lost, what, sizeof what);
        WORDS("This recording comes from a build with other data, so its ticks aren't checked%s%s.", what[0] ? ": " : "", what);
    }
#undef WORDS
}

const char *purr_embed_words(purr_embed *e, const purr_embed_words_kind kind)
{
    words[0] = '\0';
    if (!here(e) || !purr_run_game) return words;
    if (kind == PURR_WORDS_SESSION) session_words();
    else travel_words(kind == PURR_WORDS_TRAVEL_NOTE);
    return words;
}

void purr_embed_travel_keep(purr_embed *e, const float seconds)
{
    if (!here(e)) return;
    const float keep = seconds > 0.0f && seconds <= 3600.0f ? seconds : 0.0f;
    if (keep == travel.keep_seconds) return;
    const bool paused = travel.paused;
    drop_live(); // Made again at the next frame, keeping as many
    travel.keep_seconds = keep;
    travel.paused = paused && keep > 0.0f;
    travel.shown = UINT32_MAX;
    if (keep <= 0.0f) {
        drop_replay();
        drop_travel_local();
    }
}

bool purr_embed_pause(purr_embed *e, const bool paused)
{
    if (!here(e) || !purr_run_game) return false;
    if (travel.replay) {
        if (!paused && travel.replay_shown >= purr_timeline_last(travel.replay)) {
            travel.replay_shown = purr_timeline_first(travel.replay); // Played to its end: again from its start
        }
        travel.playing = !paused;
        travel.played = 0.0;
        return true;
    }
    travel_follow();
    if (!paused) {
        if (travel.paused) travel.resuming = true;
        travel.paused = travel.step = false;
        return travel.live != NULL;
    }
    if (travel_why(true)[0]) return false;
    if (!travel.paused) {
        travel.resuming = false;
        travel.paused = true;
        travel.step = false;
        travel.shown = purr_timeline_last(travel.live); // Where it stays while the match goes on behind it
    }
    return true;
}

bool purr_embed_step(purr_embed *e)
{
    if (!here(e) || !purr_run_game) return false;
    if (travel.replay) {
        travel.playing = false;
        if (travel.replay_shown >= purr_timeline_last(travel.replay)
            || !purr_timeline_world(travel.replay, travel.replay_shown + 1u)) return false;
        travel.replay_shown++;
        return true;
    }
    if (!travel.paused || !travel.live) return false;
    const uint32_t last = purr_timeline_last(travel.live);
    if (travel.shown < last) {
        travel.shown++;
        return true;
    }
    if (travel_background()) return false; // The match goes on by itself
    travel.step = true;
    return true;
}

bool purr_embed_continue(purr_embed *e)
{
    if (!here(e) || !purr_run_game || travel.replay || !travel.paused || !travel.live) return false;
    last_view = VIEW_NONE; // The match's world is another from here
    const uint32_t last = purr_timeline_last(travel.live);
    const uint32_t tick = travel.shown < last ? travel.shown : last;
    const void *world = purr_timeline_world(travel.live, tick);
    if (!world || !purr_session_rewind(purr_run_session, world)) return false;
    purr_timeline_cut(travel.live, tick, purr_session_server_world(purr_run_session));
    travel.paused = travel.step = false;
    return true;
}

// A debugger's change of a field, for purr_session_edit
typedef struct match_edit {
    uint32_t type, offset, size;
    uint64_t birth, lineage;
    const void *value;
    uint32_t tick; // The tick it's of
    bool apart;    // The frames show that tick while the match goes on behind it: they hear it too (travel.events)
} match_edit;

static void edit_match(void *user, void *world, purr_event_log *events)
{
    const match_edit *edit = user;
    (void)purr_run_game->embed->edit_match_field(world, (int32_t)edit->type, edit->offset, edit->birth, edit->lineage,
                                                 edit->value, edit->size, events);
    if (!edit->apart || !purr_run_game->events) return;
    for (uint32_t at = 0; at < events->size;) {
        purr_heard *heard = (purr_heard *)(events->bytes + at);
        at += heard->size;
        heard->tick = edit->tick;
        purr_event_log_copy(&travel.events, events, heard, 0); // For both kinds of handler, as a tick's shown again
    }
}

static const char not_its[] = "the match has no such field now, or it can't hold that value.";

// The match's own type at `place` of the embed's components and then its singletons: -1 after the last
static int32_t match_type(const purr_embed_game *embed, const uint32_t place)
{
    if (place < embed->component_count) return embed->components[place];
    return place - embed->component_count < embed->singleton_count ? embed->singletons[place - embed->component_count] : -1;
}

// A change of a match in a room, as every machine there reads it: the type and its field by their names, as each may have
// parts of its own that move them (the local ones), and then the entity and the value
static bool write_room_edit(purr_writer *w, const match_edit *edit)
{
    const purr_layout *layout = purr_run_game->layout;
    if (edit->type >= layout->type_count) return false;
    const purr_layout_type *type = &layout->types[edit->type];
    for (uint32_t i = 0; i < type->field_count; i++) {
        if (type->fields[i].hidden || type->fields[i].offset != edit->offset) continue;
        const char *const names[] = {type->name, type->fields[i].name};
        for (uint32_t n = 0; n < 2u; n++) {
            const uint32_t length = (uint32_t)strlen(names[n]);
            purr_write_varint(w, length);
            purr_write_bytes(w, names[n], length);
        }
        purr_write_u64(w, edit->birth);
        purr_write_u64(w, edit->lineage);
        purr_write_bytes(w, edit->value, edit->size);
        return true;
    }
    return false;
}

static bool read_room_name(purr_reader *r, const char *name)
{
    const uint32_t length = purr_read_varint(r);
    const uint8_t *said = purr_read_bytes(r, length);
    return said && strlen(name) == length && !memcmp(name, said, length);
}

static bool read_room_edit(const uint8_t *data, const uint32_t size, match_edit *out)
{
    const purr_embed_game *embed = purr_run_game ? purr_run_game->embed : NULL;
    const purr_layout *layout = embed ? purr_run_game->layout : NULL;
    purr_reader r = {data, size, 0, false};
    int32_t of = -1;
    for (uint32_t i = 0; embed && (of = match_type(embed, i)) >= 0; i++) {
        r = (purr_reader){data, size, 0, false};
        if (read_room_name(&r, layout->types[of].name)) break;
    }
    if (of < 0 || r.failed) return false;
    const uint32_t field_at = r.at;
    const purr_layout_type *type = &layout->types[of];
    uint32_t field = 0;
    for (; field < type->field_count; field++) {
        r.at = field_at;
        if (!type->fields[field].hidden && read_room_name(&r, type->fields[field].name)) break;
    }
    if (field == type->field_count) return false;
    *out = (match_edit){.type = (uint32_t)of, .offset = type->fields[field].offset};
    out->birth = purr_read_u64(&r);
    out->lineage = purr_read_u64(&r);
    out->size = r.failed ? 0u : r.size - r.at;
    out->value = purr_read_bytes(&r, out->size);
    return !r.failed && out->size && out->value;
}

// purr_room_edits.apply: on every machine in the room, after the same tick
static bool edit_room(void *user, void *world, const uint8_t *data, const uint32_t size, purr_event_log *events)
{
    (void)user;
    match_edit edit;
    return read_room_edit(data, size, &edit) &&
           purr_run_game->embed->edit_match_field(world, (int32_t)edit.type, edit.offset, edit.birth, edit.lineage, edit.value,
                                                  edit.size, events);
}

// `world`, with what was changed here of a room's match and isn't in it yet: a copy of its own then, for drop_changed
static const void *room_changed(const void *world)
{
    uint32_t size = 0;
    if (!world || !purr_session_room_edit_waits(purr_run_session, 0, &size)) return world;
    void *changed = calloc(1, purr_run_game->game->world_size);
    if (!changed) purr_out_of_memory();
    purr_run_game->game->copy_world(changed, world);
    const uint8_t *data;
    for (uint32_t i = 0; (data = purr_session_room_edit_waits(purr_run_session, i, &size)) != NULL; i++) {
        match_edit edit;
        if (!read_room_edit(data, size, &edit)) continue;
        (void)purr_run_game->embed->write_match_field(changed, (int32_t)edit.type, edit.offset, edit.birth, edit.lineage,
                                                      edit.value, edit.size);
    }
    return changed;
}

static void drop_changed(const void *changed, const void *world)
{
    if (changed == world) return;
    void *own = (void *)(uintptr_t)changed;
    if (purr_run_game->game->free_world) purr_run_game->game->free_world(own);
    free(own);
}

// Sends a change to everyone in the room, once the match as it is here takes it
static bool change_room(const match_edit *edit)
{
    const void *now = purr_session_view(purr_run_session).current;
    if (!now) return refuse("this machine isn't in the match yet.");
    void *world = calloc(1, purr_run_game->game->world_size);
    if (!world) purr_out_of_memory();
    purr_run_game->game->copy_world(world, now);
    const bool takes = purr_run_game->embed->write_match_field(world, (int32_t)edit->type, edit->offset, edit->birth, edit->lineage,
                                                               edit->value, edit->size);
    drop_changed(world, now);
    purr_writer w = {.grows = true};
    if (!takes || !write_room_edit(&w, edit)) {
        free(w.data);
        return refuse(not_its);
    }
    if (w.overflow) purr_out_of_memory();
    if (w.size > PURR_ROOM_EDIT_BYTES) {
        free(w.data);
        snprintf(refused, sizeof refused, "this value takes %u bytes, and a Consensus room takes %u of one at most.", (unsigned)edit->size,
                 (unsigned)PURR_ROOM_EDIT_BYTES);
        return false;
    }
    const uint64_t of[4] = {edit->type, edit->offset, edit->birth, edit->lineage};
    const bool goes = purr_session_room_edit(purr_run_session, purr_hash(of, sizeof of), w.data, w.size);
    free(w.data);
    return goes ? took() : refuse("too many changes are on their way to the room. Change it again in a moment.");
}

const char *purr_embed_match_fixed(purr_embed *e)
{
    if (!here(e) || !purr_run_game || !purr_run_session) return not_running;
    if (travel.replay) return "a recording is showing, and it can't be changed. Go back to the match first.";
    const purr_session_status in = purr_session_status_of(purr_run_session);
    if (!in.server && in.client.state == PURR_SESSION_OFFLINE) return "this machine is in no match.";
    if (purr_session_hostless(purr_run_session)) {
        uint64_t without = 0;
        const purr_room_edits_state state = purr_session_room_edits(purr_run_session, &without);
        if (state == PURR_ROOM_EDITS_NONE) return "only an editor can change a match in a Consensus room.";
        if (travel.paused) return "the match is paused on this machine alone, and goes on in its Consensus room. Resume it first.";
        if (state == PURR_ROOM_EDITS_WAIT) {
            return in.client.state == PURR_SESSION_CONNECTED ? "the match is over, or the room is taking in a change of the game's code."
                                                             : "this machine isn't in the match yet.";
        }
        if (state == PURR_ROOM_EDITS_OPEN) return "";
        static char fixed[160];
        uint32_t player = 1;
        while (!(without >> (player - 1u) & 1u)) player++;
        snprintf(fixed, sizeof fixed, "player %u isn't in an editor, and a match in a Consensus room can only be changed while everyone "
                 "in it is.", (unsigned)player);
        return fixed;
    }
    if (!in.server) return "another machine runs the match. Change it there.";
    return purr_run_game->game->shards ? "the match is split into shards, which can't be changed from here." : "";
}

bool purr_embed_match_field(purr_embed *e, const uint32_t type, const uint32_t offset, const uint64_t birth,
                            const uint64_t lineage, const void *value, const uint32_t size)
{
    if (!here(e)) return refuse(not_running);
    const char *fixed = purr_embed_match_fixed(e);
    if (fixed[0]) return refuse(fixed);
    const purr_embed_game *embed = purr_run_game->embed;
    const purr_game *game = purr_run_game->game;
    if (!embed || !embed->write_match_field || !value || type > INT32_MAX) return refuse(not_its);
    if (purr_session_hostless(purr_run_session)) {
        return change_room(&(match_edit){.type = type, .offset = offset, .size = size, .birth = birth, .lineage = lineage, .value = value});
    }
    purr_server *server = purr_session_server(purr_run_session); // A tick on its way lands first
    if (!server) return refuse("the match hasn't started.");
    // The tick shown while paused, else the latest
    const bool paused = travel.paused && travel.live && purr_timeline_started(travel.live);
    uint32_t tick = purr_server_tick(server);
    const void *from = purr_session_server_world(purr_run_session);
    if (paused) {
        const uint32_t last = purr_timeline_last(travel.live);
        tick = travel.shown < last ? travel.shown : last;
        from = purr_timeline_world(travel.live, tick);
    }
    if (!from) return refuse("the tick shown isn't kept any more. Show another.");
    void *world = calloc(1, game->world_size);
    if (!world) purr_out_of_memory();
    game->copy_world(world, from);
    // Tried on a copy, which the game's handlers don't run on: what's refused changes nothing. Then on the match's own,
    // where those that watch the field do
    bool written = embed->write_match_field(world, (int32_t)type, offset, birth, lineage, value, size);
    if (written) {
        game->copy_world(world, from);
        match_edit edit = {type, offset, size, birth, lineage, value, tick, paused && travel_background()};
        written = purr_session_edit(purr_run_session, world, edit_match, &edit);
    }
    if (game->free_world) game->free_world(world);
    free(world);
    if (!written) return refuse(not_its);
    last_view = VIEW_NONE; // The match's world is another from here
    // The recording goes on from it, as a jump; a pause stays, showing it
    if (travel.live && purr_timeline_started(travel.live)) {
        purr_timeline_cut(travel.live, tick, purr_session_server_world(purr_run_session));
    }
    if (paused) {
        travel.shown = tick;
        travel.step = false;
    }
    return took();
}

bool purr_embed_show(purr_embed *e, const uint32_t tick)
{
    if (!here(e) || !purr_run_game) return false;
    if (travel.replay) {
        if (!purr_timeline_world(travel.replay, tick)) return false;
        travel.replay_shown = tick;
        travel.played = 0.0;
        return true;
    }
    if (!travel.paused || !travel.live) return false;
    const uint32_t last = purr_timeline_last(travel.live);
    if (tick < purr_timeline_first(travel.live) || tick > last) return false;
    if (tick < last && !purr_timeline_world(travel.live, tick)) return false;
    travel.shown = tick;
    travel.step = false;
    return true;
}

const uint8_t *purr_embed_recording(purr_embed *e, uint32_t *size)
{
    if (size) *size = 0;
    if (!here(e) || !size || !travel.live) return NULL;
    free(travel.saved);
    travel.saved = purr_timeline_save(travel.live, travel_rate(), own_player(), size);
    return travel.saved;
}

bool purr_embed_replay(purr_embed *e, const uint8_t *data, const uint32_t size)
{
    travel.refused[0] = '\0';
    if (!here(e) || !purr_run_game) return false;
    travel_follow();
    // A match this machine is in pauses while the recording shows, which only one it runs, closed, can
    const bool in_match = purr_run_session && purr_session_status_of(purr_run_session).client.state != PURR_SESSION_OFFLINE;
    const char *why = in_match ? travel_why(true) : "";
    if (why[0]) {
        snprintf(travel.refused, sizeof travel.refused, "%s", why);
        return false;
    }
    char said[PURR_EMBED_TRAVEL_TEXT];
    purr_timeline_about about;
    purr_timeline *r = purr_timeline_load(&(purr_timeline_desc){.game = purr_run_game->game,
                                                                .keep = travel.keep_seconds > 0.0f ? travel_keep_ticks() : 0u,
                                                                .jobs = purr_run_jobs(),
                                                                .layout = purr_run_game->layout},
                                          data, size, &about, said, sizeof said);
    if (!r) {
        snprintf(travel.refused, sizeof travel.refused, "%s", said);
        return false;
    }
    drop_replay();
    travel.replay = r;
    travel.about = about;
    travel.replay_shown = purr_timeline_first(r);
    travel.playing = false;
    travel.played = 0.0;
    if (in_match && !travel.paused) {
        travel.paused = true;
        travel.step = false;
        travel.shown = purr_timeline_last(travel.live);
    }
    return true;
}

void purr_embed_replay_end(purr_embed *e)
{
    if (!here(e)) return;
    drop_replay();
}

// ---------------------------------------------------------------------------
// A match saved, and the game started again from it (purr/checkpoint.h)

static bool checkpoint_said(purr_embed_checkpoint *out, const char *format, ...) __attribute__((format(printf, 2, 3)));

// Why nothing was saved or loaded: false
static bool checkpoint_said(purr_embed_checkpoint *out, const char *format, ...)
{
    va_list values;
    va_start(values, format);
    vsnprintf(out->said, sizeof out->said, format, values);
    va_end(values);
    return false;
}

static uint8_t *checkpoint_pack_current(const char *label, uint32_t *size_out, purr_embed_checkpoint *out)
{
    const purr_layout *layout = purr_run_layout();
    // As it is after the tick that's running, if one runs beside the frame
    const purr_server *server = purr_run_session && layout ? purr_session_server(purr_run_session) : NULL;
    const void *world = server ? purr_session_server_world(purr_run_session) : NULL;
    if (!layout) {
        checkpoint_said(out, "%s isn't saved: this build has no data layout", label);
        return NULL;
    }
    if (!world || !purr_run_game->game->pack_world) {
        checkpoint_said(out, "%s isn't saved: only the machine that hosts the match can save it", label);
        return NULL;
    }
    const purr_session_status status = purr_session_status_of(purr_run_session);
    const uint32_t tick = status.client.server_tick;
    uint32_t packed_size = 0;
    uint8_t *bytes = purr_checkpoint_pack(layout, purr_run_game->game, world, purr_player_index(status.client.player), tick,
                                          &packed_size);
    if (!bytes) {
        checkpoint_said(out, "%s isn't saved: there wasn't enough memory", label);
        return NULL;
    }
    *size_out = packed_size;
    out->tick = tick;
    snprintf(out->said, sizeof out->said, "Saved %s, at tick %u", label, (unsigned)tick);
    return bytes;
}

static bool checkpoint_can_load(const char *label, purr_embed_checkpoint *out)
{
    // A program started to join another machine's match has no match of its own to go on with (purr_run_begin
    // would end the program over it)
    purr_session_request request = {0};
    if (purr_run_arguments(&request) && request.kind != PURR_REQUEST_OPEN)
        return checkpoint_said(out, "%s didn't load: this game was started to join another machine's match", label);
    return true;
}

// `gone`, with room for 160 characters: what the loaded world showed that this build hasn't (purr_migration.gone_named)
static bool checkpoint_load_unpacked(void *data, const uint32_t size, const char *what, const char *label, purr_embed_checkpoint *out, char *gone)
{
    if (!checkpoint_can_load(label, out)) return false;
    const purr_layout *layout = purr_run_layout();
    if (!layout) return checkpoint_said(out, "checkpoints need a dev build; use purr run or purr build --dev");
    void *world = NULL;
    int32_t player = -1;
    purr_checkpoint_loaded loaded;
    if (!purr_checkpoint_unpack(data, size, what, layout, purr_run_game->game, false, &world, &player, &loaded))
        return checkpoint_said(out, "%s didn't load: %s", label, loaded.carried.failed);
    *out = (purr_embed_checkpoint){.tick = loaded.tick, .converted = !loaded.same, .fields_reset = loaded.fields_reset,
                                   .entities_dropped = loaded.carried.entities_dropped, .tasks_dropped = loaded.carried.tasks_dropped};
    purr_checkpoint_lost(&loaded, out->lost, sizeof out->lost);
    if (gone) memcpy(gone, loaded.carried.gone_named, sizeof loaded.carried.gone_named);
    char summary[PURR_EMBED_CHECKPOINT_TEXT - 96u]; // With room for what comes after it
    purr_checkpoint_words(&loaded, label, summary, sizeof summary);
    const bool was_open = purr_run_session && purr_session_status_of(purr_run_session).open;
    purr_run_from_world = world; // purr_run_begin starts from it
    purr_run_from_player = player;
    travel_reload(purr_run_game, NULL); // What time travel kept is of the match that ends here
    set_input.again |= set_input.count != 0u;
    purr_run_end();
    purr_devices_consume(&purr_run_devices);
    purr_run_begin();
    out->reopen = was_open && purr_run_session && !purr_session_status_of(purr_run_session).open;
    checkpoint_said(out, "%s. New session ticks start at 0%s", summary, out->reopen ? ". Open the match again so players can rejoin" : "");
    return true;
}

// Where a caller that asks for no words has them written
static purr_embed_checkpoint *checkpoint_out(purr_embed_checkpoint *out)
{
    static purr_embed_checkpoint unread;
    if (!out) out = &unread;
    *out = (purr_embed_checkpoint){0};
    return out;
}

bool purr_embed_checkpoint_save(purr_embed *e, const char *folder, const char *name, purr_embed_checkpoint *out)
{
    out = checkpoint_out(out);
    if (!here(e) || !purr_run_game || !folder || !name) return checkpoint_said(out, "no game is running");
#if defined(__wasm__)
    return checkpoint_said(out, "%s isn't saved: a web page can't write files", name);
#else
    char why[200];
    if (!purr_checkpoint_name_ok(name, why, sizeof why)) return checkpoint_said(out, "%s isn't saved: %s", name, why);
    uint32_t packed_size = 0;
    uint8_t *bytes = checkpoint_pack_current(name, &packed_size, out);
    if (!bytes) return false;
    const bool ok = purr_checkpoint_write(folder, name, ".checkpoint", bytes, packed_size, why, sizeof why);
    free(bytes);
    if (ok) return true;
    out->tick = 0u;
    return checkpoint_said(out, "%s isn't saved: %s", name, why);
#endif
}

bool purr_embed_checkpoint_go(purr_embed *e, const char *folder, const char *name, purr_embed_checkpoint *out)
{
    out = checkpoint_out(out);
    if (!here(e) || !purr_run_game || !folder || !name) return checkpoint_said(out, "no game is running");
#if defined(__wasm__)
    return checkpoint_said(out, "%s didn't load: a web page can't read files", name);
#else
    if (!checkpoint_can_load(name, out)) return false;
    char why[200];
    uint32_t size = 0;
    uint8_t *bytes = purr_checkpoint_read(folder, name, ".checkpoint", &size, why, sizeof why);
    if (!bytes) return checkpoint_said(out, "%s didn't load: %s", name, why);
    char path[4096];
    snprintf(path, sizeof path, "%s/%s.checkpoint", folder[0] ? folder : ".", name);
    const bool ok = checkpoint_load_unpacked(bytes, size, path, name, out, NULL);
    free(bytes);
    return ok;
#endif
}

const uint8_t *purr_embed_checkpoint_save_bytes(purr_embed *e, uint32_t *size, purr_embed_checkpoint *out)
{
    if (size) *size = 0;
    out = checkpoint_out(out);
    if (!here(e) || !purr_run_game) {
        checkpoint_said(out, "no game is running");
        return NULL;
    }
    uint32_t packed_size = 0;
    uint8_t *bytes = checkpoint_pack_current("checkpoint", &packed_size, out);
    if (!bytes) return NULL;
    free(checkpoint_saved);
    checkpoint_saved = bytes;
    if (size) *size = packed_size;
    return checkpoint_saved;
}

bool purr_embed_checkpoint_load_bytes(purr_embed *e, const uint8_t *bytes, const uint32_t size, purr_embed_checkpoint *out)
{
    out = checkpoint_out(out);
    if (!here(e) || !purr_run_game) return checkpoint_said(out, "no game is running");
    if (!bytes || !size) return checkpoint_said(out, "the checkpoint is empty");
    // purr_checkpoint_unpack reads the layout in place and needs 8-byte alignment
    void *copy = malloc(size);
    if (!copy) return checkpoint_said(out, "checkpoint didn't load: there wasn't enough memory");
    memcpy(copy, bytes, size);
    // A game loads its players' own saves with this, and shows none of `out`: what there's nothing to show for is said here
    char gone[sizeof ((purr_migration *)0)->gone_named] = "", text[sizeof gone + 96u];
    const bool ok = checkpoint_load_unpacked(copy, size, "checkpoint", "checkpoint", out, gone);
    if (ok && gone[0]) {
        snprintf(text, sizeof text, "purr: the save has things that are gone from this build, so they aren't shown: %s", gone);
        notice(text);
    }
    free(copy);
    return ok;
}

static void share_update(void)
{
    purr_share_update(share, purr_run_session, (double)purr_time_now_ns() * 1e-9);
}

#if !defined(__wasm__)
static bool refused_in_room(const char *why)
{
    return share && purr_share_say(share, PURR_SHARE_FAILED, (const uint8_t *)why, (uint32_t)strlen(why));
}
#endif

static void share_with(const char *machine, const purr_share_answer answer)
{
    if (share && purr_run_session) purr_session_share(purr_run_session, false);
    purr_share_free(share);
    share = machine ? purr_share_create(machine, answer) : NULL;
    share_frame = share ? share_update : NULL;
#if !defined(__wasm__)
    reload_refused = share ? refused_in_room : NULL;
    free(share_took);
    share_took = NULL;
#endif
}

// Whether others can be in the match
static bool shares(void)
{
    if (!purr_run_session) return false;
    const purr_session_status s = purr_session_status_of(purr_run_session);
    if (s.client.state != PURR_SESSION_CONNECTED) return false;
#if defined(__wasm__)
    // A page's next build is another program, which can't go on in a room its players agree about (purr_session_rebuild)
    if (purr_session_hostless(purr_run_session)) return false;
#endif
    return !s.server || s.open || purr_session_hostless(purr_run_session);
}

const char *purr_embed_edits_next(purr_embed *e)
{
    // Asked between any two frames of an editor: waiting here would hold each of them up for the match's own
    if (e == &the_embed && beside.going && !on_beside && !atomic_load_explicit(&beside.done, memory_order_acquire)) return NULL;
    if (!here(e)) return NULL;
    if (!share_begun) {
        share_begun = shares();
        return share_begun ? "begin" : NULL;
    }
    if (!share) return NULL;
#if !defined(__wasm__)
    if (share_took) {
        static char took[1024];
        snprintf(took, sizeof took, "took\t%s", share_took);
        for (char *at = took + 5; *at; at++) if (*at == '\n' || *at == '\t' || *at == '\r') *at = ' ';
        free(share_took);
        share_took = NULL;
        return took;
    }
#endif
    const char *line = purr_share_next_line(share);
#if !defined(__wasm__)
    // One a room was told of, or that is still a file, doesn't go in: it stays only if the players agree on it first
    if (line && strncmp(line, "drop\t", 5) == 0 && from_library && purr_run_session && purr_session_hostless(purr_run_session)) {
        if (reload.waiting) reload.waiting_unwanted = true;
        reload.running = newest_build();
    }
#endif
    return line;
}

bool purr_embed_edits_take(purr_embed *e, const char *line)
{
    if (!here(e)) return false;
    if (strncmp(line, "share\t", 6) == 0) {
        const char *machine = line + 6, *answer = strchr(machine, '\t');
        if (!answer) return false;
        char name[129];
        snprintf(name, sizeof name, "%.*s", (int)(answer - machine), machine);
        share_with(name, answer[1] == '1' ? PURR_SHARE_YES : answer[1] == '2' ? PURR_SHARE_NO : PURR_SHARE_UNASKED);
        return true;
    }
    if (strncmp(line, "say\t", 4) == 0) {
        if (!share || !purr_run_session) return true; // Its match is over
        share_update(); // Of the session there is now: a request since the last frame can have left its match
        return purr_share_take_line(share, line);
    }
#if !defined(__wasm__)
    if (strncmp(line, "from\t", 5) == 0) {
        take_from(line[5] ? line + 5 : NULL);
        return true;
    }
#endif
    if (strcmp(line, "look") != 0) return false;
    purr_embed_reload_check(e);
    return true;
}

// Whether the match is open, the room's code with its NUL, and the session's own bytes (purr_session_carry)
#define CARRY_HEAD (1u + PURR_ROOM_CODE_LENGTH + 1u)

const uint8_t *purr_embed_carry(purr_embed *e, uint32_t *size)
{
    *size = 0;
    if (!here(e) || !purr_run_session || purr_run_supplied_network) return NULL;
    char code[PURR_ROOM_CODE_LENGTH + 1u] = "";
    purr_platform_room_code(code, sizeof code);
    const uint32_t room = purr_session_carry(purr_run_session, NULL, 0);
    if (!code[0] || !room) return NULL;
    free(carry_saved);
    carry_saved = purr_alloc_zeroed(CARRY_HEAD + room, 1);
    carry_saved[0] = purr_session_status_of(purr_run_session).open;
    memcpy(carry_saved + 1, code, sizeof code);
    *size = CARRY_HEAD + purr_session_carry(purr_run_session, carry_saved + CARRY_HEAD, room);
    return carry_saved;
}

bool purr_embed_carried(purr_embed *e, const uint8_t *bytes, const uint32_t size)
{
    if (!here(e) || !purr_run_game || !bytes || size <= CARRY_HEAD || bytes[CARRY_HEAD - 1u]) return false;
    if (!purr_session_carried(purr_run_session, bytes + CARRY_HEAD, size - CARRY_HEAD)) return false;
    // This program may have stood ready long before the match came to it, while other machines built theirs
    purr_platform_begin_again();
    if (purr_session_carried_joins(purr_run_session)) {
        purr_session_request join = {.kind = PURR_REQUEST_JOIN};
        memcpy(join.text, bytes + 1, PURR_ROOM_CODE_LENGTH);
        purr_run_request(&join, NULL);
        return true;
    }
    free(purr_run_carried);
    purr_run_carried_size = size - CARRY_HEAD;
    purr_run_carried_open = bytes[0] != 0;
    purr_run_carried = purr_alloc(purr_run_carried_size);
    memcpy(purr_run_carried, bytes + CARRY_HEAD, purr_run_carried_size);
    return true;
}

const uint8_t *purr_embed_input_kept(purr_embed *e, uint32_t *size)
{
    static uint8_t *kept;
    free(kept);
    kept = NULL;
    *size = 0u;
    if (!here(e)) return NULL;
    kept = pack_input(size);
    return kept;
}

bool purr_embed_input_again(purr_embed *e, const uint8_t *bytes, const uint32_t size)
{
    input_block b;
    if (!here(e) || !bytes || size < sizeof b) return false;
    memcpy(&b, bytes, sizeof b);
    if (b.layout != sizeof b || b.layout_size > size - b.layout || b.values % 8u || b.values < b.layout + b.layout_size
        || b.values > size || !b.count || b.count > (size - b.values) / sizeof(input_value)) return false;
    for (uint32_t k = 0; k < b.count; k++) {
        input_value one;
        memcpy(&one, bytes + b.values + k * sizeof one, sizeof one);
        if (one.value % 8u || one.value < b.values + b.count * sizeof one || one.value > size || one.size > size - one.value) return false;
    }
    forget_input();
    set_input.left = purr_alloc(size);
    memcpy(set_input.left, bytes, size);
    set_input.left_size = size;
    set_input.again = true;
    return true;
}

const uint8_t *purr_embed_view(const purr_embed *e, uint32_t *size)
{
    if (size) *size = 0;
    if (e == &the_embed && beside.going && !on_beside) { // The one it has, as it is
        if (size) *size = beside.packets[beside.at].size;
        return beside.packets[beside.at].size ? beside.packets[beside.at].bytes : NULL;
    }
    if (!here(e) || !packet.size) return NULL;
    const uint32_t unheard = view_taken();
    if (unheard) {
        char text[512];
        snprintf(text, sizeof text, "purr: %u of the match's events weren't heard here. The match ran on while its frames "
                 "weren't read, as it does in a browser's tab in the background, and the latest %u events or %u MB of them "
                 "are kept until they are. Show what has to be right after that from a component or a singleton, and send "
                 "events for what matters only as it happens.",
                 (unsigned)unheard, PURR_HEARD_KEPT, PURR_HEARD_KEPT_BYTES >> 20);
        notice(text);
    }
    beside.reads_copy = beside.on;
    if (!beside.on) {
        if (size) *size = packet.size;
        return packet.bytes;
    }
    if (beside.fresh) {
        if (!beside.copied) beside_copy(); // Written again since the frame, on this thread
        beside.at = 1u - beside.at;
        beside.fresh = beside.copied = false;
    }
    if (size) *size = beside.packets[beside.at].size;
    return beside.packets[beside.at].bytes;
}

void purr_embed_view_want(purr_embed *e, const uint64_t *bits, uint32_t types, const uint64_t *local, const uint64_t *prefabs,
                          uint32_t prefab_count)
{
    if (!here(e)) return;
    packet.pass_size = 0; // A new selection may change any component section.
    if (!bits || !types || !purr_run_game) {
        wanted_types = 0u;
        shown_local_said = false;
        shown_prefab_count = 0u;
        return;
    }
    if (types > WANTED_WORDS * 64u) types = WANTED_WORDS * 64u; // The rest are read, as any type past them is
    memcpy(wanted_bits, bits, (size_t)((types + 63u) / 64u) * sizeof *bits);
    wanted_types = types;
    wanted_hash = purr_run_game->game->hash;
    // Local entities: none past the types said, as none before the first call
    shown_local_said = local != NULL;
    if (local) memcpy(shown_local_bits, local, (size_t)((types + 63u) / 64u) * sizeof *local);
    // ...and by their prefab: none past the prefabs said
    if (!prefabs) prefab_count = 0u;
    if (prefab_count > WANTED_WORDS * 64u) prefab_count = WANTED_WORDS * 64u;
    shown_prefab_count = prefab_count;
    if (prefab_count) memcpy(shown_prefab_bits, prefabs, (size_t)((prefab_count + 63u) / 64u) * sizeof *prefabs);
}

bool purr_embed_view_again(purr_embed *e)
{
    if (!here(e) || !purr_run_game) return false;
    const purr_embed_game *embed = purr_run_game->embed;
    if (!embed || !embed->view) return false;
    switch (last_view) {
    case VIEW_MATCH:
    case VIEW_MATCH_UNBLENDED:
        write_view(last_view == VIEW_MATCH_UNBLENDED, true);
        return true;
    case VIEW_SHOWN:
    case VIEW_REPLAYED: { // The tick shown, as its frame found it
        purr_timeline *kept = last_view == VIEW_REPLAYED ? travel.replay : travel.live;
        const void *world = kept && travel.local ? purr_timeline_world(kept, last_view_tick) : NULL;
        if (!world) return false;
        packet_of_travel = true;
        packet_wanted(true);
        hand_beside(last_view_tick);
        view_into(&packet, world, NULL, 1.0f, travel.local, last_view_tick, NULL);
        return true;
    }
    default:
        return false;
    }
}

void purr_embed_hear_again(purr_embed *e, const uint32_t *events, const uint32_t count)
{
    const purr_embed_game *embed = here(e) && purr_run_game ? purr_run_game->embed : NULL;
    if (embed && embed->hear_again && events) embed->hear_again(events, count);
}

const uint8_t *purr_embed_inspect(purr_embed *e, uint32_t *size)
{
    if (size) *size = 0;
    if (!here(e) || !purr_run_game) return NULL;
    const purr_embed_game *embed = purr_run_game->embed;
    if (!embed || !embed->view) return NULL;
    // Every type, and every local entity a component or a prefab shows; the frame's packet and its events left alone
    static uint64_t every[WANTED_WORDS];
    if (!every[0]) memset(every, 0xFF, sizeof every);
    inspected.wanted = NULL;
    inspected.wanted_types = 0u;
    inspected.shown_local = inspected.shown_local_prefabs = every;
    inspected.shown_local_types = inspected.shown_local_prefab_count = WANTED_WORDS * 64u;
    inspected.again = false;
    inspected.unheard = true;
    const void *world = NULL;
    void *local = purr_run_local;
    uint32_t verified = 0u;
    switch (last_view) {
    case VIEW_MATCH:
    case VIEW_MATCH_UNBLENDED: // The tick the frame drew, itself
        world = purr_session_view(purr_run_session).current;
        verified = purr_session_status_of(purr_run_session).client.verified_tick;
        if (world) hand_shards();
        break;
    case VIEW_SHOWN:
    case VIEW_REPLAYED: { // The tick shown, with the local state its frames have
        purr_timeline *kept = last_view == VIEW_REPLAYED ? travel.replay : travel.live;
        world = kept && travel.local ? purr_timeline_world(kept, last_view_tick) : NULL;
        if (world) {
            local = travel.local;
            verified = last_view_tick;
            hand_beside(last_view_tick);
        }
        break;
    }
    default:
        break;
    }
    const void *shown = last_view == VIEW_MATCH || last_view == VIEW_MATCH_UNBLENDED ? room_changed(world) : world;
    view_into(&inspected, shown, NULL, 1.0f, local, verified, NULL);
    drop_changed(shown, world);
    if (size) *size = inspected.size;
    return inspected.bytes;
}

// The worlds and local state the last frame's views drew, for what runs after them (late views, native passes): false
// where they're gone (a request or a time travel call since the frame)
static bool last_frame_worlds(purr_view_worlds *view, void **local)
{
    *view = (purr_view_worlds){0};
    *local = NULL;
    switch (last_view) {
    case VIEW_MATCH:
    case VIEW_MATCH_UNBLENDED: // The worlds the frame's views drew (purr/host.h's purr_run_frame), as write_view has them
        *view = purr_session_view(purr_run_session);
        if (last_view == VIEW_MATCH_UNBLENDED) {
            view->previous = view->verified_previous = NULL;
            view->alpha = view->verified_alpha = 1.0f;
        }
        *local = purr_run_local;
        break;
    case VIEW_SHOWN:
    case VIEW_REPLAYED: { // The tick shown, as show_frame drew it
        purr_timeline *kept = last_view == VIEW_REPLAYED ? travel.replay : travel.live;
        const void *world = kept && travel.local ? purr_timeline_world(kept, last_view_tick) : NULL;
        if (!world) return false;
        *view = (purr_view_worlds){.current = world, .alpha = 1.0f, .verified = world, .verified_alpha = 1.0f};
        *local = travel.local;
        break;
    }
    default:
        return false;
    }
    return *local != NULL;
}

// Only the console requests a hash of the exact tick being inspected.
bool purr_console_hash(purr_embed *e, uint64_t *hash)
{
    purr_view_worlds view;
    void *local;
    if (!here(e) || !purr_run_game || !last_frame_worlds(&view, &local) || !view.current) return false;
    *hash = purr_run_game->game->hash_world(view.current);
    return true;
}

bool purr_embed_view_pass(purr_embed *e, const uint32_t pass)
{
    if (!here(e) || !purr_run_game) return false;
    const purr_embed_game *embed = purr_run_game->embed;
    if (!embed || !embed->pass || pass < 1u || pass > embed->pass_count) return false;
    purr_view_worlds view;
    void *local;
    if (!last_frame_worlds(&view, &local)) return false;
    const purr_engine *const engine = purr_engine_of(purr_run_game->game);
    const purr_jobs *const loops_before = engine->loops_enter(purr_run_views.jobs); // As the frame's views had it
    embed->pass(view.current, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha, local,
                &purr_run_views, pass);
    engine->loops_leave(loops_before);
    // Only the ordered callback intervened in this frame. Explicit rewrites and
    // timeline views still use the full writer, including after a selection change.
    packet.pass_resume = last_view == VIEW_MATCH || last_view == VIEW_MATCH_UNBLENDED;
    const bool written = purr_embed_view_again(e);
    packet.pass_resume = false;
    return written;
}

const uint8_t *purr_embed_view_more(purr_embed *e, const uint64_t *bits, const uint32_t types, uint32_t *size)
{
    if (size) *size = 0;
    if (!here(e) || !purr_run_game || !bits || !types) return NULL;
    const purr_embed_game *embed = purr_run_game->embed;
    if (!embed || !embed->view) return NULL;
    purr_view_worlds view;
    void *local;
    if (!last_frame_worlds(&view, &local)) return NULL;
    added.wanted = bits;
    added.wanted_types = types;
    added.shown_local = packet.shown_local; // The entities the frame's packet has
    added.shown_local_types = packet.shown_local_types;
    added.shown_local_prefabs = packet.shown_local_prefabs;
    added.shown_local_prefab_count = packet.shown_local_prefab_count;
    added.again = false;
    added.unheard = true;
    uint32_t tick = last_view_tick;
    if (last_view == VIEW_SHOWN || last_view == VIEW_REPLAYED) hand_beside(tick);
    else {
        tick = purr_session_status_of(purr_run_session).client.verified_tick;
        hand_shards();
    }
    view_into(&added, view.current, view.previous, view.alpha, local, tick, &view);
    added.wanted = NULL; // The caller's
    added.wanted_types = 0u;
    if (size) *size = added.size;
    return added.bytes;
}

const uint8_t *purr_embed_view_verified(purr_embed *e, uint32_t *size)
{
    if (size) *size = 0;
    if (!here(e) || !purr_run_game) return NULL;
    const purr_embed_game *embed = purr_run_game->embed;
    if (!embed || !embed->view) return NULL;
    purr_view_worlds view;
    void *local;
    if (!last_frame_worlds(&view, &local) || !view.verified) return NULL;
    // What the frame's packet carries, of the world the server confirmed: its events are the frame's packet's alone
    const bool said = wanted_types && purr_run_game->game->hash == wanted_hash;
    confirmed.wanted = said ? wanted_bits : NULL;
    confirmed.wanted_types = said ? wanted_types : 0u;
    confirmed.shown_local = said && shown_local_said ? shown_local_bits : NULL;
    confirmed.shown_local_types = said && shown_local_said ? wanted_types : 0u;
    confirmed.shown_local_prefabs = said && shown_prefab_count ? shown_prefab_bits : NULL;
    confirmed.shown_local_prefab_count = said ? shown_prefab_count : 0u;
    confirmed.again = false;
    confirmed.unheard = true;
    confirmed.verified = true;
    const uint32_t tick = last_view == VIEW_SHOWN || last_view == VIEW_REPLAYED
                              ? last_view_tick
                              : purr_session_status_of(purr_run_session).client.verified_tick;
    view_into(&confirmed, view.verified, view.verified_previous, view.verified_alpha, local, tick, NULL);
    if (size) *size = confirmed.size;
    return confirmed.bytes;
}

uint32_t purr_embed_view_passes(const purr_embed *e)
{
    if (!here(e) || !purr_run_game || !purr_run_game->embed) return 0u;
    return purr_run_game->embed->pass_count;
}

bool purr_embed_late_views(purr_embed *e, const purr_entity *entities, const uint32_t entity_count, const bool rebuild)
{
    if (!here(e) || !purr_run_game || (entity_count && !entities)) return false;
    const purr_embed_game *embed = purr_run_game->embed;
    if (!embed || !embed->late) return false;
    purr_view_worlds view;
    void *local;
    if (!last_frame_worlds(&view, &local)) return false;
    const purr_engine *const engine = purr_engine_of(purr_run_game->game);
    const purr_jobs *const loops_before = engine->loops_enter(purr_run_views.jobs); // As the frame's views had it
    embed->late(view.current, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha, local,
                &purr_run_views, entities, entity_count);
    engine->loops_leave(loops_before);
    return rebuild ? purr_embed_view_again(e) : true;
}

// For the player, of a match whose port another program has: with a room, and with none, `none` saying why once it's known
static void port_missed(char out[PURR_MESSAGE_BYTES], const char *room, const char *none)
{
    const int size = snprintf(out, PURR_MESSAGE_BYTES, "Port %u isn't open on this machine (another program may have it)%s",
                              (unsigned)purr_run_port_missed, room[0] ? ". Players can join by the room's code." : ", so nobody can join yet.");
    if (!room[0] && none[0]) snprintf(out + size, PURR_MESSAGE_BYTES - (size_t)size, " %c%s", toupper((unsigned char)none[0]), none + 1);
}

void purr_embed_status_of(const purr_embed *e, purr_embed_status *out)
{
    *out = (purr_embed_status){0};
    if (e == &the_embed && beside.going && !on_beside) {
        *out = beside.status;
        return;
    }
    if (!here(e) || !purr_run_session) return;
    const purr_session_status s = purr_session_status_of(purr_run_session);
    const purr_client_status *c = &s.client;
    const uint32_t match = purr_session_generation(purr_run_session);
    const bool measured = rates.looked && rates.match == match;
    *out = (purr_embed_status){
        .state = (uint32_t)c->state,
        .reason = (uint32_t)c->reason,
        .player = c->player.id,
        .ping_ms = c->ping_ms,
        .verified_tick = c->verified_tick,
        .predicted_tick = c->predicted_tick,
        .delay_ticks = c->delay_ticks,
        .resyncs = c->resyncs,
        .world_resends = c->world_resends,
        .repairs = c->repairs,
        .sent_bytes = s.sent_bytes,
        .received_bytes = s.received_bytes,
        .server = s.server,
        .open = s.open,
        .quit = purr_run_quit,
        .start_held = !purr_run_held ? 0u : purr_run_held_room && s.server ? 2u : 1u,
        .match = (uint16_t)match,
        .disconnects = s.disconnects,
        .again_ticks = c->again_ticks,
        .sent_rate = measured ? rates.sent_rate : 0u,
        .received_rate = measured ? rates.received_rate : 0u,
        .again_rate = measured ? rates.again_rate : 0u,
        .ahead_ticks = c->predicted_tick > c->verified_tick ? c->predicted_tick - c->verified_tick : 0u,
        .join_progress = c->join_progress,
        .consensus = purr_run_consensus_room == CONSENSUS_OPENING || purr_run_room_first ? 1u
                   : purr_run_consensus_room == CONSENSUS_IN || (purr_run_supplied_consensus && purr_run_network.on) ? 2u : 0u,
    };
    memcpy(out->room, purr_run_room, sizeof out->room);
    out->room[sizeof out->room - 1] = '\0';
    memcpy(out->region, purr_run_room_region, sizeof out->region);
    if (purr_run_opening.failure[0] && (purr_run_opening.joins ? purr_session_watches(purr_run_session)
                                                               : !s.open && (s.server || c->state == PURR_SESSION_OFFLINE))) {
        out->reason = purr_run_opening.reason;
        memcpy(out->message, purr_run_opening.failure, sizeof out->message);
    } else if (s.server && s.open && purr_run_port_missed) {
        const char *why = purr_platform_room_why();
        port_missed(out->message, out->room, why[0] ? why : purr_platform_room_unreached());
    } else if (s.server && s.open && purr_platform_room_why()[0]) {
        // It goes on on its port, where nobody has a code to join it by
        snprintf(out->message, sizeof out->message, "This match has no room code%s. %s",
                 purr_run_room_asked[0] ? "" : "; a new match tries again", purr_platform_room_why());
    } else memcpy(out->message, c->message, sizeof out->message);
    out->message[sizeof out->message - 1] = '\0';
}

// What `request` can't be, whatever match this machine is in: PURR_REFUSED_NOT for one to ask
static purr_refusal request_refusal(const purr_session_request *request)
{
    switch (request->kind) {
    case PURR_REQUEST_START: { // Main's match, or a scene by its name
        const purr_embed_game *embed = purr_run_game->embed;
        const bool named = !request->text[0] || (embed && embed->start && embed->start(purr_run_start, request->text));
        return named ? PURR_REFUSED_NOT : PURR_REFUSED_SCENE;
    }
    case PURR_REQUEST_JOIN:
    case PURR_REQUEST_CONNECT:
        if (!request->text[0]) return PURR_REFUSED_CODE;
        return request->kind == PURR_REQUEST_CONNECT && (!request->port || request->port > 65535u) ? PURR_REFUSED_PORT : PURR_REFUSED_NOT;
    case PURR_REQUEST_KICK:
    case PURR_REQUEST_BAN:
    case PURR_REQUEST_UNBAN:
    case PURR_REQUEST_OPEN:
    case PURR_REQUEST_CLOSE:
    case PURR_REQUEST_LEAVE:
    case PURR_REQUEST_END:
    case PURR_REQUEST_KICK_ALL:
        return PURR_REFUSED_NOT;
    default:
        return PURR_REFUSED_KIND;
    }
}

#include "embed_session.inc"
#include "embed_packets.inc"

uint32_t purr_embed_request(purr_embed *e, const purr_session_request_kind kind, const char *text, const uint32_t number)
{
    if (!here(e) || !purr_run_game) return refuse(not_running);
    // A start held back comes first, but for what goes in its place or opens it: no match is started to be left
    if (kind != PURR_REQUEST_OPEN && kind != PURR_REQUEST_JOIN && kind != PURR_REQUEST_CONNECT) purr_run_release_start();
    last_view = VIEW_NONE; // A match may end or start with it
    purr_session_request request = {.kind = kind};
    if (kind == PURR_REQUEST_KICK || kind == PURR_REQUEST_BAN || kind == PURR_REQUEST_UNBAN) {
        request.player = (purr_player_id){number <= PURR_PLAYERS_MOST ? number : 0u};
    } else request.port = number;
    if (text) snprintf(request.text, sizeof request.text, "%s", text);
    if (kind == PURR_REQUEST_JOIN) purr_run_supplied_opens = purr_run_supplied_consensus && number == 1u; // As --opens says it
    purr_refusal why = request_refusal(&request);
    const session_ask ask = ask_begin(&request);
    if (!why) why = purr_run_try_request(&request, kind == PURR_REQUEST_START && request.text[0] ? purr_run_start : NULL);
    if (!why) return took() ? ask_taken(ask) : 0u;
#if defined(__wasm__)
    purr_refusal_text(refused, purr_run_front(), why, &request,
                      why == PURR_REFUSED_OTHER_ROOM ? purr_run_room_kept : purr_run_room); // The page's to say: it has no log to take
#else
    purr_run_say_refused(refused, why, &request);
#endif
    return 0u;
}

bool purr_embed_opening(purr_embed *e, const uint32_t type, const void *value, const uint32_t size)
{
    if (!here(e) || !purr_run_game) return refuse(not_running);
    if (!purr_run_held) return refuse("no start is waiting for what it opens with.");
    static const char not_its[] = "the game running has no such command, its values aren't laid out as it has them, or the start is "
                                  "full. Build the game again, or open the match with less.";
    const purr_embed_game *embed = purr_run_game->embed;
    if (!embed || !embed->opening || !embed->start || !value || type > INT32_MAX) return refuse(not_its);
    if (!purr_run_held_start && !embed->start(purr_run_kept_start, NULL)) return refuse(not_its); // Main's, with nothing in it yet
    purr_run_held_start = true;
    return embed->opening(purr_run_kept_start, (int32_t)type, value, size) ? took() : refuse(not_its);
}

// The wire's bytes of a command that is the host's alone (purr_game.host_command), or NULL for one that isn't. In
// `start`, to free(): packed as a start's opening has it, its size in two bytes and then the bytes
static const uint8_t *host_command(const uint32_t type, const void *value, const uint32_t size, uint8_t **start, uint32_t *packed_size)
{
    const purr_embed_game *embed = purr_run_game->embed;
    const purr_game *game = purr_run_game->game;
    if (!game->host_command || !embed || !embed->opening || !game->start_opening || !value || type > INT32_MAX) return NULL;
    *start = calloc(1, game->start_size);
    if (!*start || !embed->opening(*start, (int32_t)type, value, size)) return NULL;
    const uint8_t *packed = *start + game->start_opening + 2u * sizeof(uint32_t);
    *packed_size = (uint32_t)packed[0] | (uint32_t)packed[1] << 8u;
    return game->host_command(packed + 2, *packed_size) ? packed + 2 : NULL;
}

bool purr_embed_host_command(purr_embed *e, const uint32_t type, const void *value, const uint32_t size)
{
    if (!here(e) || !purr_run_game || !purr_run_session) return refuse(not_running);
    if (!purr_session_status_of(purr_run_session).server) {
        return refuse("another machine runs the match this one is in, or it's in none. Only the machine that runs a match can send it.");
    }
    uint8_t *start = NULL;
    uint32_t packed_size = 0;
    const uint8_t *packed = host_command(type, value, size, &start, &packed_size);
    const bool sent = packed && purr_session_send_host_command(purr_run_session, packed, packed_size);
    free(start);
    return sent ? took() : refuse(packed ? "too many of them wait for the match's next tick already. Send it again once one has run."
                                         : "the game running has no such command of its host's, or its values aren't laid out as it has them. "
                                           "Build the game again.");
}

uint32_t purr_embed_opening_take(purr_embed *e, uint8_t *out, const uint32_t room)
{
    if (!here(e) || !purr_run_game || !purr_run_held) return 0;
    const uint32_t at = purr_run_held_start ? purr_run_game->game->start_opening : 0u;
    uint32_t size = 0;
    if (at) memcpy(&size, (const uint8_t *)purr_run_kept_start + at, sizeof size);
    if (size > room || (size && !out)) return size;
    if (size) memcpy(out, (const uint8_t *)purr_run_kept_start + at + 2u * sizeof size, size);
    purr_run_held = purr_run_held_room = purr_run_held_start = false;
    purr_run_held_open = (purr_session_request){0};
    return size;
}

// Whether this machine's start `start` (purr_run_holds) waits for the other program's opening: Main's, where it
// asked for that, in a game that has one to take (a purr_start's scene is its first field: -1, or Main's place)
static bool holds_start(const void *start)
{
    const purr_embed_game *embed = purr_run_game ? purr_run_game->embed : NULL;
    if (!hold_starts || !embed || !embed->opening || !embed->start || purr_run_game->main_is_local) return false;
    if (!start) return true;
    int32_t scene;
    memcpy(&scene, start, sizeof scene);
    return scene == -1 || (embed->main_scene >= 0 && scene == embed->main_scene);
}

bool purr_embed_command(purr_embed *e, const uint32_t type, const uint64_t target_birth, const uint64_t target_lineage,
                        const void *value, const uint32_t size)
{
    if (e == &the_embed && beside.going && !on_beside && value && beside.status.state == PURR_SESSION_CONNECTED) {
        beside_keep(type, target_birth, target_lineage, value, size);
        return true;
    }
    if (!here(e) || !purr_run_game || !purr_run_session) return refuse(not_running);
    const purr_embed_game *embed = purr_run_game->embed;
    // The session's own word: the local state's is the last frame's, and a request may have left the match since
    const purr_session_status now = purr_session_status_of(purr_run_session);
    const purr_session_state state = now.client.state;
    // The machine that runs the match takes one of its own from nobody else. (No machine runs a Consensus room's)
    if (purr_run_game->game->host_command && !now.server && state == PURR_SESSION_CONNECTED && purr_run_consensus_room != CONSENSUS_IN
        && !purr_run_supplied_consensus) {
        uint8_t *start = NULL;
        uint32_t packed_size = 0;
        const bool hosts = host_command(type, value, size, &start, &packed_size) != NULL;
        free(start);
        if (hosts) return refuse("another machine runs the match, and that machine alone can send it.");
    }
    const purr_command_result sent = !embed || !embed->command || !value || type > INT32_MAX ? PURR_COMMAND_UNKNOWN
        : state != PURR_SESSION_CONNECTED ? PURR_COMMAND_OFFLINE
        : purr_session_watches(purr_run_session) ? PURR_COMMAND_UNPLAYED
        : embed->command(purr_run_local, (int32_t)type, target_birth, target_lineage, value, size);
    return sent == PURR_COMMAND_SENT ? took() : refuse(purr_command_refusal(sent, state == PURR_SESSION_CONNECTING));
}

// Whether `type` is a component of local entities (purr_embed_game.placement_of, by its own type): its writes go to
// the local state whose entities the last packet carried, time travel's while it showed another tick, else the game's
// own, and to that one alone, as each local state's entities are its own (another's of the same handle is another)
static bool local_entity_type(const purr_embed_game *embed, const uint32_t type)
{
    for (uint32_t i = 0; embed->placement_of && i < embed->placement_count; i++) {
        if ((uint32_t)embed->placement_of[i] == type) return true;
    }
    return false;
}

static void *packet_local(void)
{
    return packet_of_travel ? travel.local : purr_run_local;
}

// Why local state took no value: of the entity `birth`, or of none
static bool refuse_local(const uint64_t birth)
{
    return refuse(birth ? "its object isn't in the match any more, a text in it isn't valid UTF-8, or it's from another build of the game. "
                          "Build the game again if the object is there and its texts are right."
                        : "a text in it isn't valid UTF-8, or it's from another build of the game. Build the game again if its texts "
                          "are right.");
}

static void remember_given(const uint32_t type, const uint32_t offset, const uint64_t birth, const uint64_t lineage,
                           const void *value, const uint32_t size)
{
    if (travel.keep_seconds <= 0.0f || size > sizeof givens->value || !purr_run_game) return;
    if (givens_of != purr_run_game->game->hash) {
        given_count = given_next = 0;
        givens_of = purr_run_game->game->hash;
    }
    embed_given *g = NULL;
    for (uint32_t i = 0; i < given_count && !g; i++) {
        if (givens[i].type == type && givens[i].offset == offset && givens[i].birth == birth && givens[i].lineage == lineage) g = &givens[i];
    }
    if (!g && given_count < EMBED_GIVEN_MOST) {
        if (given_count == given_capacity) {
            const uint32_t capacity = given_capacity ? given_capacity * 2u : 64u;
            givens = purr_realloc(givens, given_capacity * sizeof *givens, capacity * sizeof *givens);
            given_capacity = capacity;
        }
        g = &givens[given_count++];
    }
    if (!g) g = &givens[given_next++ % EMBED_GIVEN_MOST];
    *g = (embed_given){.type = type, .offset = offset, .size = size, .birth = birth, .lineage = lineage};
    memcpy(g->value, value, size);
    // ...and to the frames showing another tick now
    if (travel.local) purr_run_game->embed->set_local(travel.local, (int32_t)type, offset, birth, lineage, value, size);
}

bool purr_embed_local_object(purr_embed *e, const uint32_t type, const uint32_t offset, const uint64_t birth,
                             const uint64_t lineage, const uint32_t object)
{
    if (!here(e) || !purr_run_game || !purr_run_local) return refuse(not_running);
    const purr_embed_game *embed = purr_run_game->embed;
    if (!embed || !embed->set_local || type > INT32_MAX) return refuse_local(birth);
    const uint64_t value = object; // As the field holds it: the object's number, and nothing else
    if (local_entity_type(embed, type)) { // Not remembered: another local state's entities are others
        void *local = packet_local();
        return local && embed->set_local(local, (int32_t)type, offset, birth, lineage, &value, (uint32_t)sizeof value) ? took()
                                                                                                                     : refuse_local(birth);
    }
    if (!embed->set_local(purr_run_local, (int32_t)type, offset, birth, lineage, &value, (uint32_t)sizeof value)) return refuse_local(birth);
    remember_given(type, offset, birth, lineage, &value, (uint32_t)sizeof value);
    return took();
}

// Says which match `local`, about to be written or read, is beside: the one the frames that run on it show, whose objects it
// can have (purr_embed_game.beside)
static void beside_match(const purr_embed_game *embed, const void *local)
{
    if (!embed->beside) return;
    if (local != travel.local) {
        const purr_view_worlds view = purr_session_view(purr_run_session);
        embed->beside(view.current, view.verified);
        return;
    }
    purr_timeline *const kept = last_view == VIEW_REPLAYED ? travel.replay : last_view == VIEW_SHOWN ? travel.live : NULL;
    const void *const world = kept ? purr_timeline_world(kept, last_view_tick) : NULL;
    embed->beside(world, world);
}

bool purr_embed_local_value(purr_embed *e, const uint32_t type, const uint64_t birth, const uint64_t lineage, const void *value,
                            const uint32_t size)
{
    if (!here(e) || !purr_run_game || !purr_run_local) return refuse(not_running);
    const purr_embed_game *embed = purr_run_game->embed;
    if (!embed || !embed->write_local || !value || type > INT32_MAX) return refuse_local(birth);
    if (local_entity_type(embed, type)) {
        void *local = packet_local();
        beside_match(embed, local);
        return local && embed->write_local(local, (int32_t)type, birth, lineage, value, size) ? took() : refuse_local(birth);
    }
    beside_match(embed, purr_run_local);
    if (!embed->write_local(purr_run_local, (int32_t)type, birth, lineage, value, size)) return refuse_local(birth);
    if (input_place(type) >= 0) {
        input_again((int32_t)type); // Its others, which a new local state hasn't yet
        remember_input(type, value);
    }
    // ...and to the frames showing another tick now, whose views run on their own local state
    if (travel.local) {
        beside_match(embed, travel.local);
        embed->write_local(travel.local, (int32_t)type, birth, lineage, value, size);
    }
    return took();
}

bool purr_embed_local_field(purr_embed *e, const uint32_t type, const uint32_t offset, const uint64_t birth,
                            const uint64_t lineage, const void *value, const uint32_t size)
{
    if (!here(e) || !purr_run_game || !purr_run_local) return refuse(not_running);
    const purr_embed_game *embed = purr_run_game->embed;
    if (!embed || !embed->write_local_field || !value || type > INT32_MAX) return refuse_local(birth);
    if (local_entity_type(embed, type)) {
        void *local = packet_local();
        beside_match(embed, local);
        return local && embed->write_local_field(local, (int32_t)type, offset, birth, lineage, value, size) ? took() : refuse_local(birth);
    }
    beside_match(embed, purr_run_local);
    if (!embed->write_local_field(purr_run_local, (int32_t)type, offset, birth, lineage, value, size)) return refuse_local(birth);
    if (travel.local) {
        beside_match(embed, travel.local);
        embed->write_local_field(travel.local, (int32_t)type, offset, birth, lineage, value, size);
    }
    return took();
}

const uint8_t *purr_embed_read_local_field(purr_embed *e, const uint32_t type, const uint32_t offset, const uint64_t birth,
                                           const uint64_t lineage, uint32_t *size)
{
    if (size) *size = 0;
    if (!here(e) || !purr_run_game || type > INT32_MAX) return NULL;
    const purr_embed_game *embed = purr_run_game->embed;
    const void *local = packet_local();
    if (!embed || !embed->read_local_field || !local) return NULL;
    beside_match(embed, local);
    if (!embed->read_local_field(local, (int32_t)type, offset, birth, lineage, &local_read)) return NULL;
    if (size) *size = local_read.size;
    static const uint8_t empty = 0;
    return local_read.size ? local_read.bytes : &empty;
}

// Work the other program started (purr_embed_work). Each keeps its inputs until it ends: the game's workers are made
// again by a restore or a new build (purr_embed_game.work_take says gone), and what was pending then starts again
// from them. Another build's worker is found by its name, and given them where it takes and returns the same
// (work_reload); where it doesn't, the work is refused, in words.
enum { WORK_WAITING, WORK_RUNNING, WORK_RESULT, WORK_REFUSED };

typedef struct embed_work {
    uint64_t id, group; // Its number, and the worker group that has it
    uint64_t shape;     // Of a build before this one (`name`): what its worker took and returned there
    uint32_t worker, priority, ticket, size, result_size, result_capacity;
    uint8_t state;
    bool told; // purr_embed_work_next gave it
    uint8_t *value, *result;
    char *name;      // Its worker's, from the build it was started in going until this one's is found by it. Else NULL
    const char *why; // WORK_REFUSED's, as purr_embed_refused gives it
} embed_work;

static const char work_values[] = "its values aren't what the running game's worker takes. The two were built from different code: "
                                  "build the game again.";
static const char work_none[] = "the game was built again while it ran, and the new build has no such worker.";
static const char work_other[] = "the game was built again while it ran, and the new build's worker takes or returns other values. "
                                 "Start it again.";

static bool work_live(const purr_embed *e)
{
    return e == &the_embed ? here(e) : e && e->game;
}

static const purr_host_game *work_game(const purr_embed *e)
{
    return e == &the_embed ? purr_run_game : e->game;
}

static void *work_local(purr_embed *e)
{
    return e == &the_embed ? purr_run_local : e->local;
}

static embed_work *work_find(purr_embed *e, const uint64_t id)
{
    for (uint32_t i = 0; id && i < e->work_count; i++) {
        if (e->works[i].id == id) return &e->works[i];
    }
    return NULL;
}

static void work_stopped(embed_work *w, const uint8_t state, const char *why)
{
    w->state = state;
    w->why = why;
    w->ticket = 0u;
    w->group = 0u;
    free(w->value); // Nothing starts it again
    w->value = NULL;
    w->size = 0u;
    free(w->name);
    w->name = NULL;
}

// The running build's worker of the name one had in a build before it. False, refusing it, where there's none that
// takes and returns the same.
static bool work_found(const purr_host_game *game, embed_work *w)
{
    if (!w->name) return true;
    const purr_embed_game *embed = game->embed;
    for (uint32_t i = 0; i < embed->worker_count; i++) {
        if (strcmp(embed->workers[i].name, w->name) != 0) continue;
        const uint64_t shape = purr_embed_worker_shape(game->layout, embed, i);
        if (!shape || shape != w->shape) {
            work_stopped(w, WORK_REFUSED, work_other);
            return false;
        }
        w->worker = i;
        free(w->name);
        w->name = NULL;
        return true;
    }
    work_stopped(w, WORK_REFUSED, work_none);
    return false;
}

// Starts one that waits, where the game has room for it, using `input` (of `input_size` bytes)
static void work_start_with(purr_embed *e, embed_work *w, const void *input, const uint32_t input_size)
{
    const purr_host_game *game = work_game(e);
    if (!game || !work_local(e) || !e->work_framed) return;
    const purr_embed_game *embed = game->embed;
    if (!embed || !embed->work || !embed->workers) {
        work_stopped(w, WORK_REFUSED, work_none);
        return;
    }
    if (!work_found(game, w)) return;
    bool refused = false;
    w->ticket = embed->work(work_local(e), w->worker, w->priority, input, input_size, &w->group, &refused);
    if (w->ticket) w->state = WORK_RUNNING;
    else if (refused) work_stopped(w, WORK_REFUSED, work_values);
}

static void work_start(purr_embed *e, embed_work *w)
{
    work_start_with(e, w, w->value, w->size);
}

static void work_frame(purr_embed *e)
{
    e->work_framed = work_game(e) && work_local(e);
    const purr_embed_game *embed = work_game(e) ? work_game(e)->embed : NULL;
    for (uint32_t i = 0; i < e->work_count; i++) {
        embed_work *w = &e->works[i];
        if (w->state == WORK_RUNNING) {
            const uint32_t took = embed && embed->work_take && work_local(e)
                                    ? embed->work_take(work_local(e), w->worker, w->ticket, w->group, &e->work_packet)
                                    : (uint32_t)PURR_EMBED_TAKE_GONE;
            if (took == PURR_EMBED_TAKE_DONE) {
                // Transfer packet ownership directly to this completed work item without copying.
                w->result = e->work_packet.bytes;
                w->result_size = e->work_packet.size;
                w->result_capacity = e->work_packet.capacity;
                e->work_packet.bytes = NULL;
                e->work_packet.size = 0u;
                e->work_packet.capacity = 0u;
                if (!w->result) {
                    w->result = purr_realloc(NULL, 0, 1u);
                    w->result_capacity = 1u;
                }
                work_stopped(w, WORK_RESULT, NULL);
            } else if (took == PURR_EMBED_TAKE_GONE) {
                w->state = WORK_WAITING;
                w->ticket = 0u;
                w->group = 0u;
            }
        }
        if (w->state == WORK_WAITING) work_start(e, w);
    }
}

#if !defined(__wasm__)
// Another build takes over, `old`'s code still loaded: what is pending is let go of there, and says what its worker was
// for the next build's to be found by (work_found)
static void work_reload(purr_embed *e, const purr_host_game *old)
{
    const purr_embed_game *embed = old->embed;
    for (uint32_t i = 0; i < e->work_count; i++) {
        embed_work *w = &e->works[i];
        if (w->state != WORK_WAITING && w->state != WORK_RUNNING) continue;
        if (w->state == WORK_RUNNING && embed->work_forget && work_local(e)) embed->work_forget(work_local(e), w->ticket, w->group);
        w->state = WORK_WAITING;
        w->ticket = 0u;
        w->group = 0u;
        if (w->name) continue; // Of a build before `old`, which never came to start it
        const char *name = embed->workers[w->worker].name;
        w->name = purr_realloc(NULL, 0, strlen(name) + 1u);
        memcpy(w->name, name, strlen(name) + 1u);
        w->shape = purr_embed_worker_shape(old->layout, embed, w->worker);
    }
}
#endif

static void work_free(purr_embed *e)
{
    for (uint32_t i = 0; i < e->work_count; i++) {
        free(e->works[i].name);
        free(e->works[i].value);
        free(e->works[i].result);
    }
    free(e->works);
    e->works = NULL;
    e->work_count = e->work_room = 0u;
    e->work_framed = false;
    purr_packet_free(&e->work_packet);
}

// One more, which waits
static embed_work *work_made(purr_embed *e)
{
    if (e->work_count == e->work_room) {
        const uint32_t room = e->work_room ? e->work_room * 2u : 16u;
        e->works = purr_realloc(e->works, e->work_room * sizeof *e->works, room * sizeof *e->works);
        e->work_room = room;
    }
    embed_work *w = &e->works[e->work_count++];
    *w = (embed_work){.id = ++e->work_last, .state = WORK_WAITING};
    return w;
}

static void work_keep(embed_work *w, const void *value, const uint32_t size)
{
    w->size = size;
    if (!size) return;
    w->value = purr_realloc(NULL, 0, size);
    memcpy(w->value, value, size);
}

uint64_t purr_embed_work_again(purr_embed *e, const char *worker, const uint64_t shape, const uint32_t priority, const void *value,
                               const uint32_t size)
{
    if (!work_live(e) || !work_game(e) || !worker || (!value && size)) {
        refuse(not_running);
        return 0u;
    }
    took();
    embed_work *w = work_made(e);
    w->priority = priority;
    w->shape = shape;
    w->name = purr_realloc(NULL, 0, strlen(worker) + 1u);
    memcpy(w->name, worker, strlen(worker) + 1u);
    work_keep(w, value, size);
    work_start(e, w);
    return w->id;
}

uint64_t purr_embed_work(purr_embed *e, const uint32_t worker, const uint32_t priority, const void *value, const uint32_t size)
{
    if (!work_live(e) || !work_game(e)) {
        refuse(not_running);
        return 0u;
    }
    const purr_embed_game *embed = work_game(e)->embed;
    if (!embed || !embed->work || !embed->workers || worker >= embed->worker_count || (!value && size)) {
        refuse("the running game has no such worker. Build the game again.");
        return 0u;
    }
    took();
    embed_work *w = work_made(e);
    w->worker = worker;
    w->priority = priority;
    if (e != &the_embed) {
        // Independent worker queues never restore or hot-reload local state, so inputs only need
        // a retained copy when the work must wait for room before starting.
        work_start_with(e, w, value, size);
        if (w->state == WORK_WAITING) work_keep(w, value, size);
        return w->id;
    }
    work_keep(w, value, size);
    work_start(e, w);
    return w->id;
}

purr_embed_work_state purr_embed_work_result(purr_embed *e, const uint64_t work, const uint8_t **result, uint32_t *size)
{
    if (result) *result = NULL;
    if (size) *size = 0u;
    embed_work *w = work_live(e) ? work_find(e, work) : NULL;
    if (!w) return PURR_EMBED_WORK_UNKNOWN;
    switch (w->state) {
    case WORK_RESULT:
        if (result) *result = w->result;
        if (size) *size = w->result_size;
        return PURR_EMBED_WORK_RESULT;
    case WORK_REFUSED:
        refuse(w->why);
        return PURR_EMBED_WORK_REFUSED;
    default: return PURR_EMBED_WORK_PENDING;
    }
}

uint64_t purr_embed_work_next(purr_embed *e)
{
    if (!work_live(e)) return 0u;
    for (uint32_t i = 0; i < e->work_count; i++) {
        embed_work *w = &e->works[i];
        if (w->told || w->state == WORK_WAITING || w->state == WORK_RUNNING) continue;
        w->told = true;
        return w->id;
    }
    return 0u;
}

void purr_embed_work_end(purr_embed *e, const uint64_t work)
{
    embed_work *w = work_live(e) ? work_find(e, work) : NULL;
    if (!w) return;
    const purr_embed_game *embed = work_game(e) ? work_game(e)->embed : NULL;
    if (w->state == WORK_RUNNING && embed && embed->work_forget && work_local(e)) embed->work_forget(work_local(e), w->ticket, w->group);
    free(w->value);
    free(w->name);
    enum { WORK_PACKET_KEEP = 64u * 1024u * 1024u };
    if (w->result && !e->work_packet.bytes && w->result_capacity <= WORK_PACKET_KEEP) {
        e->work_packet.bytes = w->result;
        e->work_packet.capacity = w->result_capacity;
        e->work_packet.size = 0u;
    } else {
        free(w->result);
    }
    *w = e->works[--e->work_count]; // The numbers say which is which, not the places
}

void purr_embed_work_priority(purr_embed *e, const uint64_t work, const uint32_t priority)
{
    embed_work *w = work_live(e) ? work_find(e, work) : NULL;
    if (!w || (w->state != WORK_WAITING && w->state != WORK_RUNNING)) return;
    w->priority = priority;
    const purr_embed_game *embed = work_game(e) ? work_game(e)->embed : NULL;
    if (w->state == WORK_RUNNING && embed && embed->work_priority && work_local(e)) {
        embed->work_priority(work_local(e), w->ticket, w->group, priority);
    }
}

void purr_embed_background(purr_embed *e, const bool background)
{
    if (!here(e) || !background || !purr_run_game) return;
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
    // The phone did this, not the player, who may be back: a consensus room keeps the seat's two minutes
    if (purr_run_session) purr_session_away(purr_run_session);
    purr_run_request(&(purr_session_request){.kind = PURR_REQUEST_LEAVE}, NULL);
#endif
}

// ---------------------------------------------------------------------------
// Where the match's time goes (purr/embed.h): the host's own profile (purr/host.h, purr_run_profile), filled while
// the other program's window has it on, and read for that window as the frames go by (purr/profile_window.h)

void purr_embed_profile(purr_embed *e, const bool on)
{
    if (!here(e)) return;
    purr_run_profiling = on;
    if (!on) purr_profile_window_hold(&profile_window);
}

const uint8_t *purr_embed_profile_window(purr_embed *e, const float seconds, uint32_t *size)
{
    if (size) *size = 0u;
    if (!here(e)) return NULL;
    return purr_profile_window_of(&profile_window, &purr_run_profile, seconds, size);
}

void purr_embed_profile_clear(purr_embed *e)
{
    if (here(e)) purr_profile_window_clear(&profile_window);
}

void purr_embed_profile_of(const purr_embed *e, purr_embed_profile_totals *out)
{
    *out = (purr_embed_profile_totals){0};
    if (!here(e)) return;
    const purr_profile *p = &purr_run_profile;
    out->ticks = p->ticks;
    out->ticks_again = p->ticks_again;
    out->rollbacks = p->rollbacks;
    out->systems_ms = p->systems_ms;
    out->after_ms = p->changes_ms;
    out->again_ms = p->again_ms;
    out->rollback_ms = p->rollback_ms;
}

static void make_schema(void)
{
    const purr_host_game *game = purr_run_game;
    if (purr_console_reset) purr_console_reset(false);
    free(schema);
    schema = NULL;
    schema_size = 0;
    schema_of = game;
    if (!game || !game->embed || !game->embed->schema) return;
    const uint32_t size = game->embed->schema(NULL, 0);
    if (!size) return;
    schema = purr_alloc((size_t)size + 1u);
    schema_size = game->embed->schema(schema, size + 1u);
}

const char *purr_embed_schema(const purr_embed *e, uint32_t *size)
{
    if (e && e != &the_embed) {
        if (size) *size = e->schema_size;
        return e->schema;
    }
    if (size) *size = 0;
    if (!here(e) || !purr_run_game) return NULL;
    if (schema_of != purr_run_game) make_schema(); // A new build came in
    if (size) *size = schema_size;
    return schema;
}

void purr_embed_authenticates(purr_embed *e, const uint8_t who)
{
    _Static_assert((int)PURR_EMBED_WHO_CHECKED == (int)PURR_RUN_CHECKED && (int)PURR_EMBED_WHO_NETWORK == (int)PURR_RUN_NETWORK,
                  "the embed's and the host's are the same");
    if (here(e) && who <= PURR_EMBED_WHO_NETWORK) purr_run_who = (purr_run_knows)who;
}

bool purr_embed_proof_wanted(purr_embed *e)
{
    const bool wanted = here(e) && purr_run_proof_wanted;
    if (wanted) purr_run_proof_wanted = false;
    return wanted;
}

void purr_embed_prove(purr_embed *e, const uint8_t *proof, const uint32_t size)
{
    if (!here(e)) return;
    if (purr_run_opening.phase == OPEN_PROVE && !purr_run_proof_wanted) {
        if (size > PURR_PROOF_BYTES || (size && !proof)) {
            purr_run_deny_open(purr_run_opening.joins ? "The login data is over 4,096 bytes. Send a shorter token instead."
                                                      : "Invalid host proof. Send at most 4,096 bytes.");
            return;
        }
        if (size) memcpy(purr_run_opening.proof, proof, size);
        purr_run_opening.size = size;
        purr_run_opening.phase = OPEN_CHECK;
        purr_run_opening.deadline = purr_run_heard_now + PURR_GATE_SECONDS;
    } else (void)purr_gate_prove(purr_run_join_gate, proof, size);
}

void purr_embed_prove_failed(purr_embed *e, const char *message)
{
    if (!here(e)) return;
    if (!message) message = "This machine couldn't identify its player. Try again.";
    if (purr_run_opening.phase == OPEN_PROVE && !purr_run_proof_wanted) purr_run_deny_open(message);
    else purr_gate_fail(purr_run_join_gate, message);
}

bool purr_embed_check_next(purr_embed *e, purr_embed_check *out)
{
    *out = (purr_embed_check){0};
    purr_gate_check check;
    if (!here(e)) return false;
    if (purr_run_opening.phase == OPEN_CHECK) {
        // Keep local answers distinct from guest checks, including on 32-bit page bridges.
        static uint32_t purr_run_open_serial;
        purr_run_opening.id = 0x40000000u | (++purr_run_open_serial & 0x3fffffffu);
        purr_run_opening.phase = OPEN_SENT;
        *out = (purr_embed_check){.id = purr_run_opening.id, .proof = purr_run_opening.proof,
                                  .size = purr_run_opening.size};
        return true;
    }
    if (!purr_gate_next(purr_run_host_gate, &check)) return false;
    *out = (purr_embed_check){.id = check.id, .proof = check.proof, .size = check.size,
                              .peer = check.peer.kind == PURR_ADDRESS_NETWORK ? check.peer.host : 0u};
    return true;
}

bool purr_embed_check_answer(purr_embed *e, const uint64_t id, const uint8_t *account, const uint32_t size, const char *message)
{
    if (!here(e)) return false;
    if (!account && !message) message = "The host couldn't check this player. Try again."; // Its check broke
    if (purr_run_opening.phase == OPEN_SENT && id == purr_run_opening.id) {
        if (!account || !size) purr_run_deny_open(message);
        else if (!purr_session_bind_host(purr_run_session, account, size))
            purr_run_deny_open("The host account conflicts with this match. Start a new match and try again.");
        else purr_run_opening.phase = OPEN_ACCEPTED;
        return true;
    }
    return purr_gate_answer(purr_run_host_gate, id, account, size, message);
}
