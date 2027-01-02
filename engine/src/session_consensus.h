// Private to session.c. The ordered local PurrLay transport identifies
// this connection before it receives anything. A server datagram cannot
// switch a client into consensus or supply an unchecked match frame.
#pragma once

enum {
    CONSENSUS_MOST_RATE = 120, CONSENSUS_MOST_TICKS = 24 * 60 * 60 * CONSENSUS_MOST_RATE,
    // The relay's Sequencer.PacketLimit for a full room: a live or historical row, its type byte included.
    CONSENSUS_PLAIN_PACKET = 1199, CONSENSUS_PLAIN_INPUTS = 8 * (1 + CONSENSUS_PLAIN_INLINE),
    CONSENSUS_PACKET = CONSENSUS_PLAIN_PACKET + CONSENSUS_PLAYERS * (1 + CONSENSUS_INLINE) - CONSENSUS_PLAIN_INPUTS,
    // A decoded row: the hash, its parts, three bytes more an event than the relay's, two masks and longer varints.
    CONSENSUS_FRAME = CONSENSUS_PACKET + 1024,
    CONSENSUS_LEAD = 3, CONSENSUS_REPLAY_BATCH = 128,
    CONSENSUS_TRIP = PURR_CONSENSUS_TRIP, CONSENSUS_ENTERED = PURR_CONSENSUS_ENTERED,
    CONSENSUS_WAITING = PURR_CONSENSUS_WAITING,
    CONSENSUS_WAITING_MOST = 16 * 1024, // Of what the adapter hasn't sent yet, for more of the world's copy to follow it
    CONSENSUS_OPENING_HEAD = 8, // Before an opening's commands in a purr_start: its size and whose it is
    CONSENSUS_MORE = 0, CONSENSUS_LIVE = 1, CONSENSUS_READY = 2,
    CONSENSUS_CHECKPOINT_INTERVAL = 300,
    CONSENSUS_PAST = 64, // How many ticks back an input's difference can be from
    CONSENSUS_AHEAD = 68, // How many ticks past the last closed one the relay takes inputs for
    // Pages of CONSENSUS_REPLAY_BATCH ticks a joining player asks for before it has run the ones it asked for: to begin
    // with, and at the most. The relay drops who has 2048 messages of its waiting, or more than a few megabytes.
    CONSENSUS_ASK_FIRST = 2, CONSENSUS_ASK_MOST = 8, CONSENSUS_ASK_BYTES = 256 * 1024,
    CONSENSUS_SNAPSHOT_PAGE = 256 * 1024,
    CONSENSUS_CHUNK = 1024, CONSENSUS_CHUNKS_PER_UPDATE = 4,
    // At the most, and as the first copy a room asks for begins (consensus_ease)
    CONSENSUS_CHUNKS_PER_SECOND = 1024, CONSENSUS_CHUNKS_AT_FIRST = 128, CONSENSUS_CHUNK_BURST = 32,
    // Another build goes in this far into a checkpoint's interval at the latest: what the old one sent is closed by the
    // next checkpoint, where a player who joins there begins, knowing nothing of it.
    CONSENSUS_REBUILD_UNTIL = CONSENSUS_CHECKPOINT_INTERVAL - 60,
    // Who comes and goes in a closed tick, by the relay's byte before their seat. The last is a join by somebody else than
    // whoever had the seat before
    CONSENSUS_JOINS = 0, CONSENSUS_LEAVES = 1, CONSENSUS_JOINS_ANEW = 2,
};
#define CONSENSUS_REBUILD_SECONDS 10.0 // How long a host has to put in the build everyone agreed on
#define CONSENSUS_HERE_SECONDS 1.0 // How often it says that it's here meanwhile: the least timeout is two
// Seconds an update spends, at the least, on the ticks a match had before this player came, where no other thread runs
// them (consensus_missed). More than running predicted ticks again may take: nobody plays yet, so a late frame costs
// less than a longer wait. The relay gives whoever would need too long the world of a player who's alone in the room,
// though that one could have changed it.
#define CONSENSUS_REPLAY_SECONDS 0.012
// ...and where one does, on reading what comes for it
#define CONSENSUS_READ_SECONDS 0.004
// How long past the link's round trip a player who is back with a world of their own waits to be let in with it, before
// they play the match from its first tick
#define CONSENSUS_CLAIM_SECONDS 1.0

// A client can receive a checkpoint only before joining, and can supply one
// only afterwards. The two directions never need storage at the same time.
// One that passes through the relay has no digest, and goes no further than
// the relay's credit: what its readers have taken, and a little more.
typedef struct consensus_snapshot {
    uint8_t *bytes;
    uint32_t boundary, size, offset, credit;
    double sent_at;
    uint64_t hash;
    uint8_t digest[32];
    bool passing;
    // Its way out, beside this player's inputs (consensus_ease)
    double least;      // What the inputs heard of in this look took over the usual, by the quickest
    double heard_at;   // When one last was, 0 for none yet
    double most;       // The chunks a second that were too many, 0 for none yet
    uint32_t heard, waits; // How many in this look; and the looks it has waited for the line to empty, 0 for not waiting
} consensus_snapshot;

// The verified world of a 300th tick, the hash it had and the decision chain then: what a player who lost the
// connection comes back to the same room with, if it's still where the room's ticks begin (Claim, 0x1a).
typedef struct consensus_world {
    void *world;
    uint32_t tick;
    uint64_t hash;
    uint8_t chain[32];
} consensus_world;

// What consensus_decode found in the last row, for whoever writes it again (purr_consensus_hand)
typedef struct consensus_row {
    uint32_t events_at, events; // In the row's reader, two bytes each: which (CONSENSUS_JOINS), and the seat
    uint64_t late;              // Whose input came too late, or was no input of this game
    uint32_t commands_at;       // In the frame, from their count on: 0 for none that count
    bool early;                 // The others' inputs of later ticks follow it
} consensus_row;

// Pacing belongs to one connection. It is never part of the world or its record.
#define CONSENSUS_REACH 0.4      // Seconds of round trip a player's inputs can still be in time over
#define CONSENSUS_RISE 10u       // Half ticks its lead goes past the round trip's for late inputs now and then
#define CONSENSUS_LATEST_FADES 0.02 // Seconds a second that the best of its inputs' time to spare counts for less
#define CONSENSUS_LOOK 2.0       // Seconds of inputs that say whether a player's reach the relay in time

typedef struct consensus_lead {
    uint32_t previous, clean, extra, retry, lost, cooldown, probe;
    uint32_t most;  // Half ticks past CONSENSUS_LEAD it may go (consensus_most_extra)...
    uint32_t start; // ...where this link's round trip starts it, which it backs off to
    uint32_t climb; // Jumps past the ordinary rises in a row, with no input in time between them
    uint8_t live, margin, ample, minimum, tight;
    uint16_t spare;
    uint8_t held; // How often the last half ticks given back were needed again: each doubles the wait to try once more
    bool gave;    // Some were given back since the last rise
    uint8_t trimmed, trim_least; // Inputs in time since a jump, and the least any had to spare
    bool missing, probing;
    bool trim; // It jumped, perhaps too far: the next inputs in time say by how much
#if defined(PURR_CONSENSUS_CADENCE_TEST)
    bool fixed;
#endif
} consensus_lead;

// A closed tick from before this player came, decoded and not run yet
typedef struct consensus_waiting {
    uint8_t *data; // As a pending_frame's, and its edits after them, in room for `room` bytes that's used again
    uint32_t size, edits_size, room;
    bool has_report;
} consensus_waiting;

// The ticks a match had before this player came, on their way into a world nobody else has. The thread that updates the
// session reads and decodes them, and `by` runs them: a client of its own, as a recording's reader is, so the two share
// nothing but the ring. The pool's leading thread has it for as long as there are ticks (purr_jobs.lead), and frames go
// on beside it. Where there's no such thread, or no clock and so the same updates every time, the updates run them.
typedef struct consensus_missed {
    purr_client *by;
    const purr_jobs *pool; // The match's
    purr_jobs jobs;        // ...as `by` has it: timed apart while another thread runs the ticks
    purr_profile profile;
    consensus_waiting ring[CONSENSUS_ASK_MOST * CONSENSUS_REPLAY_BATCH]; // By tick
    uint32_t added, ran;   // The first tick that isn't in it, and the first that hasn't run (atomic)
    uint32_t done, stop;   // The leading thread has returned; and it's to return after the tick it's in (atomic)
    bool led;              // It was handed them, and they weren't taken back
    bool failed;           // One couldn't be run, or came to another world than the room's: whoever has `by` says so
    bool differs;          // ...the latter
    bool rested;           // As of this update: every tick that's here has run, and what they left to prepare is prepared
    bool preparing;        // It isn't, as of this update: a part of it is made an update
    uint64_t until;        // When an update that runs them itself is to go on, by the program's clock. 0: once none is left
    uint32_t before;       // The first that hadn't run as this update began
    // How far ahead it asks: further each time it had run all it had while more was on its way. A game whose ticks take
    // long stays close, so the relay sees soon that it won't be in for a while (CONSENSUS_REPLAY_SECONDS).
    uint32_t pages, grown;
    bool drained;          // The last update left nothing to read
    uint64_t rows, bytes;  // What came so far, for how much a page is
} consensus_missed;

typedef struct consensus_client {
    purr_game full; // A closed tick supplies whole inputs, never server deltas.
    purr_sha256 record;
    uint32_t players, limit, seed;
    uint32_t inline_size; // The longest input or command this room takes
    uint8_t *pieces;      // A long message as it comes, CONSENSUS_PACKET bytes once there is one
    uint32_t piece_bytes;
    uint32_t waiting; // What the adapter has left to send, where inputs don't wait for it (CONSENSUS_WAITING)
    uint64_t active, seen; // A bit a seat
    uint32_t sent, uploaded;
    bool changes_only, checkpoint_input; // Send the current input with this checkpoint's hash
    input_changes changes;
    // A tick ahead that we sampled but didn't send, plus one. At most a second ahead (windows_for).
    uint32_t omitted[CONSENSUS_MOST_RATE];
    uint32_t received[CONSENSUS_PLAYERS], applied[CONSENSUS_PLAYERS];
    // Each player's last input as it was sent, never as the world has it: the game's Sanitize may have made another of it.
    // 0 bytes for one this machine never had, as after a checkpoint's world.
    uint8_t held[CONSENSUS_PLAYERS][CONSENSUS_INLINE];
    uint8_t sizes[CONSENSUS_PLAYERS];
    uint64_t stands;  // Whose held input, given again, would leave the world as it is: the same one needn't be
    uint64_t settled; // Whose held input came since the last checkpoint: everyone has it, who joined from there too
    // Raw wire bytes of each slot's last accepted input, for compact decisions (same_mask).
    uint8_t prev_wire[CONSENSUS_PLAYERS][CONSENSUS_INLINE];
    uint8_t prev_len[CONSENSUS_PLAYERS];
    uint8_t last_delta_offset;
    // Everyone's held inputs as the last CONSENSUS_PAST ticks closed, for a game that packs an input as what differs
    // from another (consensus_input_of), a row of `seats` a tick. NULL for one that can't: its inputs go whole, with
    // nothing before them.
    uint8_t *past;
    uint32_t seats;
    uint8_t past_sizes[CONSENSUS_PAST][CONSENSUS_PLAYERS];
    // Nothing of a late join is public until the entire prefix checks out.
    // Its scene preparation may also take several frames and stays private.
    uint8_t prefix[32], chain[32];
    uint32_t history, replayed; // Its ticks when it was last told, and the first that didn't come yet
    double told_at;             // When that was
    double behind;              // How many ticks it had to run as it began to, for how far it is (consensus_joined_part)...
    float join_from;            // ...past what it had done before: a world that came, or a start that was given up
    uint32_t asked;             // The first tick it didn't ask for
    // Length-prefixed samples have no assigned tick until the relay replies.
    uint8_t opening[5 + (CONSENSUS_LEAD + 1) * (1 + CONSENSUS_INLINE)];
    uint16_t opening_size;
    double opening_sent_at; // The ready packet can supply several ticks before any ordinary input goes
    uint8_t handoff;
    consensus_snapshot snapshot;
    uint32_t retained_tick;
    uint64_t retained_hash;
    void *retained;
    // The chain at the last two 300th ticks heard, the retained world's among them, and a world of its own to
    // come back with
    uint32_t mark_ticks[2];
    uint8_t marks[2][32];
    consensus_world claim;
    double claim_until; // Until when the relay may still let it in with that one: 0 before the first welcome
    // A world that passed through, all of it sent: a word for more that crossed the last of it isn't a new ask.
    // The relay's end to it lets the same be asked again.
    uint32_t given;
    void *replay;
    consensus_missed *missed; // Where there's a `replay` of this client's own
    // The match's opening (a purr_start's: the scenes a Unity machine opened the room from), which its creator sends as
    // its first commands and the first tick has for everyone: what this machine opened the room with, NULL for one it
    // joined, and what that tick says, NULL for nothing. The start is run once it's heard: `replay` is `seeded` then,
    // and a player let in before it `waits` for it. A recording's reader keeps the first tick till it's prepared.
    uint8_t *said, *heard;
    pending_frame first;
    bool seeded, waits;
    bool says; // This session sends `said` itself (purr_session_send_opening)
    bool entered; // Another player opened the room, whatever seat this one has (CONSENSUS_ENTERED)
    purr_preparation *preparation;
    bool paged, compact;
    bool pulling; // It asked what closed since `history`, and the next message is the answer
    bool ended;
    bool hello, sealed, finished;
    bool away; // The system took this player away (purr_session_away): no farewell.
    double here_at; // When it last said that it's here, with nothing else to say
    bool left; // Its player went on purpose: the world it had isn't kept to come back with.
    consensus_lead lead;
    double trip; // The link's round trip in seconds as it was joined, by the adapter's hello and its answer: 0 for unsaid
    double sent_at[CONSENSUS_PAST]; // When each of the last inputs was sent, by tick
    uint32_t left_out[CONSENSUS_PAST]; // The ticks past those it sampled none for, as it'd have come too late (consensus_leave_out)
    double latest, latest_at; // When an input for tick 0 could have gone at the latest, and when that was heard: 0 for unknown
    double usual;     // The round trip an input usually takes, 0 for unknown
    double per_second; // The chunks of its world's copy this player's line takes beside its inputs, 0 for unknown
    uint32_t judged, too_late;      // Of the inputs sent in this look (consensus_judge): all, and those too late
    bool most_late;                 // Most of the last look's were...
    bool out_of_reach;              // ...and of the one before: they won't come in time by going further ahead
    // Another build in a room that plays on (consensus_hear_build). All but `offer` comes from the closed ticks since
    // the last checkpoint, so every machine has the same, one that joined there too.
    uint64_t ready;                        // Who said they have a build ready...
    uint8_t readied[CONSENSUS_PLAYERS][32]; // ...and which
    uint64_t rebuilt;                      // Whose inputs and commands are the running build's: all, but right after a change
    uint32_t rebuilt_from[CONSENSUS_PLAYERS]; // ...from which tick on
    uint64_t told;         // As `ready`, but kept across checkpoints: what a developer is told of (purr_session_rebuild_wait_of)
    bool agreed;           // Everyone has the same one: it goes in before tick `agreed_tick`, and no tick is heard till then
    uint32_t agreed_tick;
    double agreed_at;
    bool changed;          // The room runs another build than it was opened with: its hashes say so (consensus_hash)
    bool offers, takes_back; // This machine's own: said again after each checkpoint, or on its way back
    uint8_t offer[32];
    uint32_t offered, offered_as; // In which interval it was last said, from 1, and its number among the commands
    consensus_row row;
    struct consensus_early *early; // The others' inputs before their ticks close: NULL in a room without them
    struct consensus_edits *edits; // What developers change in an editor
} consensus_client;

static void consensus_early_run(purr_client *c);
static void consensus_early_start(purr_client *c);
static void consensus_early_free(consensus_client *room);
static void consensus_take_told(purr_client *c);

static uint32_t consensus_limit(const purr_client *c)
{
    return c->consensus->limit;
}

static uint32_t consensus_inline(const purr_client *c)
{
    return c->consensus->inline_size;
}

// The ticks a second of a room asked for at `asked`: 0 for the game's
static uint32_t consensus_rate(const purr_game *g, const uint32_t asked)
{
    return asked ? asked : g->tick_rate ? g->tick_rate : 60u;
}

// One seat's bit in a set of players
static uint64_t consensus_bit(uint32_t seat)
{
    return UINT64_C(1) << seat;
}

// Every seat of the room, a bit each
static uint64_t consensus_seats(const consensus_client *room)
{
    return room->players < 64u ? consensus_bit(room->players) - 1u : UINT64_MAX;
}

// A set of players as the relay writes it: a bit each, in as many bytes as the room's seats take
static uint64_t consensus_mask(const consensus_client *room, purr_reader *r)
{
    uint64_t set = 0;
    for (uint32_t at = 0; at < room->players; at += 8u) set |= (uint64_t)purr_read_u8(r) << at;
    return set;
}

static void consensus_send(purr_client *c, uint8_t kind, uint32_t number, const uint8_t *data, uint32_t n);

// A command of the room's opening comes as the game's do, after two bytes no command of a game starts with
#define CONSENSUS_OPENING 0xffu

#include "consensus_edits.h"

static const char *consensus_game_refusal(const purr_game *g, const uint32_t rate)
{
    if (!g->pure_start || g->client_state || g->client_hash || g->stored || g->shards || g->view_time)
        return "Consensus needs the same complete starting world on every client. Use a game server for private "
               "state, storage, shards, rewind or C of the game's own that an event handler calls.";
    if (consensus_rate(g, rate) > CONSENSUS_MOST_RATE)
        return "Consensus takes up to 120 ticks a second. Lower the tick rate, or use Player Hosted.";
    if (purr_game_players(g) < 2)
        return "Consensus requires at least two player slots. Increase the player limit and rebuild the game.";
    if (purr_game_players(g) > CONSENSUS_PLAYERS)
        return "Consensus takes up to 64 players. Set the player limit to 64 or fewer and rebuild the game, or use a "
               "game server.";
    if (g->max_input_bytes >= CONSENSUS_INLINE)
        return "Consensus takes up to 254 bytes of input per player. Make the input smaller, or use Player Hosted.";
    if (purr_game_command_channels(g) != 1 || g->command_applied)
        return "Consensus takes ordered commands on the default channel. Use a game server for other channels.";
    if (!g->simulation || !memcmp(g->simulation, (uint8_t[32]){0}, 32))
        return "Consensus needs a simulation ID. Build the game before connecting.";
    if (!g->start || !g->tick || !g->copy_world || !g->hash_world || !g->player_joined || !g->player_left ||
        (g->set_input && (!g->write_input || !g->read_input || !g->max_input_bytes)))
        return "This game is missing simulation callbacks needed by consensus. Rebuild the game.";
    return NULL;
}

static const char *consensus_refusal(const purr_game *g, const uint32_t rate, const purr_transport *t)
{
    if (!t->send || !t->receive || purr_transport_datagram(t) < PURR_NET_MTU_LEAST)
        return "Use an ordered, reliable PurrTransport connection for consensus.";
    return consensus_game_refusal(g, rate);
}

// How far past CONSENSUS_LEAD inputs may go ahead, in half ticks. The lead has to cover the round trip to the relay, or
// every input of a player is late: CONSENSUS_REACH of it and two ticks for frames, at whatever rate. Never under eight
// ticks, and well inside the relay's window of 68.
static uint32_t consensus_most_extra(const uint32_t rate)
{
    const uint32_t reach = (uint32_t)(CONSENSUS_REACH * rate + 0.999) + 2u;
    return 2u * ((reach > 8u ? reach : 8u) - CONSENSUS_LEAD);
}

// Starts the lead at what the measured round trip takes, rather than finding it by one late input after another. A trip
// that fits CONSENSUS_LEAD changes nothing.
static void consensus_first_lead(purr_client *c)
{
    consensus_lead *lead = &c->consensus->lead;
    lead->most = consensus_most_extra(c->tick_rate);
    const double halves = 2.0 * (c->consensus->trip * c->tick_rate + 0.5 - CONSENSUS_LEAD);
    lead->start = halves <= 0.0 ? 0u : halves >= lead->most ? lead->most : (uint32_t)(halves + 0.999);
#if defined(PURR_CONSENSUS_CADENCE_TEST)
    if (lead->fixed) lead->start = 0;
#endif
    lead->extra = lead->start;
    lead->trim = lead->start != 0; // A slow frame while joining reads as a longer trip
}

// The game as this room runs it, and room for its inputs
static void consensus_run(purr_client *c, const purr_game *g)
{
    consensus_client *room = c->consensus;
    room->full = *g;
    room->full.read_input_delta = NULL;
    room->full.write_input_delta = NULL;
    room->full.read_input_delta_bits = NULL;
    room->full.write_input_delta_bits = NULL;
    c->desc.game = g;
    c->game = &room->full;
    // As many seats as the game takes: no room of it has more (a game for more than Consensus takes is refused)
    const uint32_t players = purr_game_players(g);
    room->seats = players < CONSENSUS_PLAYERS ? players : CONSENSUS_PLAYERS;
    free(room->past);
    room->past = g->write_input_delta && g->read_input_delta && g->max_input_bytes
        ? purr_alloc_zeroed((size_t)CONSENSUS_PAST * room->seats, g->max_input_bytes) : NULL;
    memset(room->past_sizes, 0, sizeof room->past_sizes);
    room->last_delta_offset = 0;
    consensus_early_run(c);
}

// What the closed ticks said of builds and of editors goes: at a checkpoint, and as a joining player starts over
static void consensus_forget_said(consensus_client *room)
{
    consensus_forget_edits(room);
    room->ready = 0;
    room->rebuilt = UINT64_MAX;
    memset(room->rebuilt_from, 0, sizeof room->rebuilt_from);
}

// No player's last input is known
static void consensus_forget_inputs(consensus_client *room)
{
    memset(room->sizes, 0, sizeof room->sizes);
    room->stands = room->settled = 0;
    room->changes = (input_changes){0};
}

// The hash of a world as the room compares it. After a change of build the running one is part of it: a machine with
// other code for the same data would agree on the world and part from it a tick later, and a player who joins would.
static uint64_t consensus_salt(const purr_client *c)
{
    purr_reader r = {purr_game_simulation(c->game), 8, 0, false};
    return purr_read_u64(&r);
}

static uint64_t consensus_hash(const purr_client *c, uint64_t actual)
{
    return c->consensus->changed ? actual ^ consensus_salt(c) : actual;
}

static void consensus_init(purr_client *c)
{
    consensus_client *room = purr_alloc_zeroed(1, sizeof *room);
    c->consensus = room;
    room->limit = CONSENSUS_TICKS;
    room->inline_size = CONSENSUS_PLAIN_INLINE;
    room->edits = purr_alloc_zeroed(1, sizeof *room->edits);
    room->edits->counted.grows = true;
    consensus_forget_said(room);
    consensus_run(c, c->desc.game);
    c->desc.lead = CONSENSUS_LEAD;
    purr_sha256_init(&room->record);
}

static void consensus_already_ended(purr_client *c)
{
    copy_message(c->message, "This consensus match has already ended. Join a new room.", PURR_MESSAGE_BYTES - 1u);
    go_offline(c, PURR_DISCONNECT_ENDED);
}

// Why a player can't be in a match that's under way: the relay's reason, 0 for one from before it gave any
enum {CONSENSUS_REFUSED_DISAGREE, CONSENSUS_REFUSED_GONE, CONSENSUS_REFUSED_SLOW, CONSENSUS_REFUSED_CHANGED,
      CONSENSUS_REFUSED_SPLIT, CONSENSUS_REFUSED_RESTARTS, CONSENSUS_REFUSED_OLD, CONSENSUS_REFUSED_DIFFERS,
      CONSENSUS_REFUSALS};

static bool consensus_refused(purr_client *c, const uint32_t why)
{
    static const char *const words[CONSENSUS_REFUSALS] = {
        "Players disagree on this match's history. Join a new room.",
        "This match has gone on too long to check from its start (Late Joiners is Always Checked). Join a newer match.",
        "This machine is too slow to join this match: it ran the ticks it missed for 30 seconds and came no closer. Join a "
        "newer match.",
        "The game's code was changed while this match was played, so it can't be checked from its start (Late Joiners is "
        "Always Checked). Open a new room.",
        "The players in this match disagree on its world, and it has gone on too long to work out whose is right. Join a new "
        "room.",
        "The other players couldn't give this machine the match's world. Join again, or join another room.",
        "This relay is older than the game and gave it another player's world, which it doesn't take (Late Joiners is "
        "Always Checked). Update the relay, or join a match that has just started.",
        "The players in this match have another world than its inputs lead to on this machine. They changed theirs, or the "
        "game's code isn't deterministic. Join another room.",
    };
    copy_message(c->message, words[why < CONSENSUS_REFUSALS ? why : 0u], PURR_MESSAGE_BYTES - 1u);
    go_offline(c, PURR_DISCONNECT_FAILED);
    return true;
}

// Sample once, after the private prefix checks out. Keep the same button
// edges even if another whole page closes in transit and we must try again.
static bool consensus_ready(purr_client *c)
{
    consensus_client *room = c->consensus;
    purr_writer w = {room->opening, sizeof room->opening, 0, false, false};
    purr_write_u8(&w, 0x18);
    purr_write_u32(&w, room->replayed);
    if (!room->opening_size) {
        if (!c->game->set_input || !c->desc.sample) {
            purr_write_u8(&w, 0); // Explicit readiness for an inputless player.
        } else {
            const uint32_t before = room->past ? 1u : 0u; // Said to be whole
            for (uint32_t i = 0; i <= CONSENSUS_LEAD && room->replayed + i < room->limit; i++) {
                const uint32_t n = pack_sample(c, room->replayed + i, w.data + w.size + 1u + before);
                if (!n || n > c->game->max_input_bytes) return false;
                w.data[w.size] = (uint8_t)(n + before);
                if (before) w.data[w.size + 1u] = 0;
                w.size += 1u + before + n;
            }
        }
        room->opening_size = (uint16_t)w.size;
    }
    w.size = room->opening_size;
    room->opening_sent_at = c->now;
    room->pulling = true;
    send_packet(&c->desc.transport, c->desc.server, &w, &c->traffic);
    return true;
}

// Only the checked final cursor fixes the join tick. Install the already
// submitted inputs for prediction without sampling or transmitting them again.
static void consensus_adopt_opening(purr_client *c)
{
    consensus_client *room = c->consensus;
    // adopt_world skips ticks already heard. The relay took these samples
    // earlier, starting at history even if several live decisions arrived.
    uint32_t tick = room->history;
    const uint32_t before = room->past ? 1u : 0u;
    for (uint32_t at = 5; at < room->opening_size && tick < room->limit;) {
        uint8_t n = room->opening[at++];
        if (!n) break;
        at += before;
        n = (uint8_t)(n - before);
        const uint32_t slot = tick % c->w.inputs;
        memcpy(c->inputs + (size_t)slot * c->game->max_input_bytes, room->opening + at, n);
        if (room->changes_only) room->sent_at[tick % CONSENSUS_PAST] = room->opening_sent_at;
        c->input_tick[slot] = tick++;
        c->input_size[slot] = n;
        at += n;
    }
    if (tick >= c->sampled) {
        c->sampled_from = room->history;
        c->sampled = tick;
    }
    room->sent = c->sampled;
    if (tick > room->history) {
        room->changes.since = tick - 1u; // The opening may itself have changed inputs
        room->changes.last_send = tick;
    }
}

// Whether the decisions read so far are the ones the relay closed, once all it said there are came. The digest covers
// decisions only, never the reports beside them.
static bool consensus_prefix_holds(const consensus_client *room)
{
    if (room->replayed < room->history) return true;
    if (room->paged) return !memcmp(room->chain, room->prefix, sizeof room->chain);
    // Keep the running hash intact for the relay's final seal.
    purr_sha256 prefix = room->record;
    uint8_t digest[32];
    purr_sha256_end(&prefix, digest);
    return !memcmp(room->prefix, digest, sizeof digest);
}

// How many ticks past the ones that ran it asks for, in whole pages
static uint32_t consensus_window(const consensus_missed *m)
{
    const uint64_t fit = CONSENSUS_ASK_BYTES * m->rows / (m->bytes * CONSENSUS_REPLAY_BATCH);
    const uint32_t pages = fit < m->pages ? (uint32_t)fit : m->pages;
    return (pages ? pages : 1u) * CONSENSUS_REPLAY_BATCH;
}

// Protocol 3 supplies a page for each time it's asked, in order, until the relay can put us on its live clock. The
// pages up to `history` are asked for ahead of the ticks that run, so a page isn't waited for while the link brings it.
// What closed since is asked for once all of those ran and checked out.
static bool consensus_ask(purr_client *c)
{
    consensus_client *room = c->consensus;
    const consensus_missed *m = room->missed;
    if (!room->paged || room->snapshot.bytes) return true;
    // The relay may begin a player at the first tick before it read which world they came back with, and welcome them again
    // from that one right after. To a relay that did, asking for the first tick says that world was wrong
    if (!room->asked && room->claim.world && c->now < room->claim_until) return true;
    const uint32_t ran = __atomic_load_n(&m->ran, __ATOMIC_ACQUIRE), window = consensus_window(m);
    while (room->asked < room->history) {
        const uint32_t left = room->history - room->asked;
        const uint32_t page = left < CONSENSUS_REPLAY_BATCH ? left : CONSENSUS_REPLAY_BATCH;
        if (room->asked + page - ran > window) break;
        consensus_send(c, 0x15, room->asked, NULL, 0);
        room->asked += page;
    }
    if (!m->rested || room->replayed < room->history || room->pulling || room->handoff == CONSENSUS_LIVE) return true;
    if (room->handoff == CONSENSUS_READY) return consensus_ready(c);
    room->pulling = true;
    consensus_send(c, 0x15, room->history, NULL, 0);
    return true;
}

// A response to a pull at the previous end, whose page comes unasked. The final page arrives directly
// before the first live tick, even when there were no more decisions to catch up.
static bool consensus_extend(purr_client *c, purr_reader *r)
{
    consensus_client *room = c->consensus;
    const uint32_t history = purr_read_u32(r);
    const uint8_t *digest = purr_read_bytes(r, 32);
    const uint8_t handoff = purr_read_u8(r);
    if (r->failed || r->at != r->size || history < room->replayed || history >= room->limit ||
        handoff > CONSENSUS_READY ||
        (handoff != CONSENSUS_MORE) != (history - room->replayed <= CONSENSUS_REPLAY_BATCH) ||
        (handoff == CONSENSUS_READY && room->handoff == CONSENSUS_READY) ||
        (handoff == CONSENSUS_LIVE && room->opening_size && room->handoff != CONSENSUS_READY)) return false;
    room->history = history;
    room->told_at = c->now;
    memcpy(room->prefix, digest, sizeof room->prefix);
    room->handoff = handoff;
    room->asked = handoff == CONSENSUS_MORE ? room->replayed + CONSENSUS_REPLAY_BATCH : history;
    return consensus_prefix_holds(room);
}

// Two of the session's own commands come after CONSENSUS_OPENING too, with these for the second byte: the build its player
// has ready, or zeros for none, and the first tick whose input is of the build that went in
#define CONSENSUS_READIED 0xfeu
#define CONSENSUS_REBUILT 0xfdu

// Another build in a room that plays on. Every player whose machine has one ready says which, as a command. After the
// first closed tick by which everyone in the room said the same, each machine puts it in, at that tick's world: the order
// of the closed ticks decides, so all of them change at one tick. Inputs and commands the old build sent are on their way
// then. A player's count again from what they say after it, and until then their last input is held.
static void consensus_hear_build(consensus_client *room, uint32_t p, const uint8_t *data, uint32_t n)
{
    const uint64_t bit = consensus_bit(p);
    if (data[1] == CONSENSUS_READIED && n == 34u) {
        memcpy(room->readied[p], data + 2, 32);
        if (memcmp(data + 2, (const uint8_t[32]){0}, 32)) room->ready |= bit;
        else room->ready &= ~bit;
        room->told = (room->told & ~bit) | (room->ready & bit);
    } else if (data[1] == CONSENSUS_REBUILT && n == 6u) {
        purr_reader r = {data, n, 2, false};
        room->rebuilt_from[p] = purr_read_u32(&r);
        room->rebuilt |= bit;
    }
}

static void consensus_agree(purr_client *c, uint32_t tick, bool historical)
{
    consensus_client *room = c->consensus;
    if (!room->active || (room->active & ~room->ready) || tick % CONSENSUS_CHECKPOINT_INTERVAL >= CONSENSUS_REBUILD_UNTIL) return;
    const uint8_t *first = NULL;
    for (uint32_t p = 0; p < room->players; p++) {
        if (!(room->active & consensus_bit(p))) continue;
        if (first && memcmp(first, room->readied[p], 32)) return;
        first = room->readied[p];
    }
    // Read back from before it went in, the ticks up to here are another build's, with this very one too
    if (!historical && !memcmp(first, purr_game_simulation(c->game), 32)) return;
    room->agreed = true;
    room->agreed_tick = tick + 1u;
    room->agreed_at = c->now;
}

// The next tick is another build's, which isn't in yet
static bool consensus_changes(const purr_client *c)
{
    return c->consensus->agreed && c->verified == c->consensus->agreed_tick;
}

// Whether the match can go on with `g` where it is: the build everyone agreed on, once the last tick of the old one ran,
// or one that differs in nothing the room runs
static bool consensus_takes(const purr_client *c, const purr_game *g)
{
    const consensus_client *room = c->consensus;
    if (c->state != PURR_SESSION_CONNECTED || !c->loaded || room->finished) return false;
    if (room->agreed) return consensus_changes(c) && !memcmp(room->readied[c->player], purr_game_simulation(g), 32);
    return !memcmp(purr_game_simulation(c->game), purr_game_simulation(g), 32);
}

static void consensus_say_build(purr_client *c)
{
    consensus_client *room = c->consensus;
    const uint32_t now = c->heard_tick / CONSENSUS_CHECKPOINT_INTERVAL + 1u;
    if (!room->offers || room->agreed || room->offered == now || (room->takes_back && room->offered)) return;
    uint8_t said[34] = {CONSENSUS_OPENING, CONSENSUS_READIED};
    memcpy(said + 2, room->offer, 32);
    room->offered_as = ++room->uploaded;
    room->offered = now;
    consensus_send(c, 0x11, room->offered_as, said, sizeof said);
}

// A player who reads the room's ticks up to now came to one after which it changed build, and has one of the two
static void consensus_missed_build(purr_client *c)
{
    const consensus_client *room = c->consensus;
    const uint8_t *now = room->readied[0];
    for (uint32_t p = 0; p < room->players; p++) if (room->active & consensus_bit(p)) now = room->readied[p];
    copy_message(c->message, !memcmp(now, purr_game_simulation(c->game), 32)
        ? "The players in this room changed the game's code a moment ago. Join again in a few seconds."
        : "The players in this room changed the game's code after they opened it, and this machine doesn't have the change. "
          "Get the change, then open a new room to play together.", PURR_MESSAGE_BYTES - 1u);
    go_offline(c, PURR_DISCONNECT_FAILED);
}

static uint32_t consensus_opening_size(const purr_game *g, const uint8_t *start)
{
    uint32_t size = 0;
    if (start && g->start_opening) memcpy(&size, start + g->start_opening, sizeof size);
    return size <= g->opening_bytes ? size : 0;
}

// The next command of a start's opening, from `*at` on: NULL after the last
static const uint8_t *consensus_opening_next(const purr_game *g, const uint8_t *start, uint32_t *at, uint32_t *n)
{
    const uint32_t size = consensus_opening_size(g, start);
    if (*at + 2u > size) return NULL;
    const uint8_t *bytes = start + g->start_opening + CONSENSUS_OPENING_HEAD + *at;
    *n = (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8u;
    if (!*n || *n > size - *at - 2u) return NULL;
    *at += 2u + *n;
    return bytes + 2;
}

// Whose the opening of `start` is, a purr_start: its commands are theirs
static void consensus_opening_of(const purr_game *g, uint8_t *start, uint32_t player)
{
    if (g->start_opening) memcpy(start + g->start_opening + sizeof(uint32_t), &player, sizeof player);
}

// A command of the opening in the first tick, onto the start every machine makes of them. One there's no room for is
// left out by all of them alike.
static void consensus_hear_opening(purr_client *c, uint32_t player, const uint8_t *data, uint32_t n)
{
    const purr_game *g = c->desc.game;
    consensus_client *room = c->consensus;
    if (!g->start_opening || !n) return;
    if (!room->heard) {
        room->heard = purr_alloc_zeroed(1, g->start_size);
        memcpy(room->heard, &(int32_t){-1}, sizeof(int32_t)); // Main's
        consensus_opening_of(g, room->heard, player);
    }
    uint32_t size = consensus_opening_size(g, room->heard);
    if (g->opening_bytes - size < 2u + n) return;
    uint8_t *to = room->heard + g->start_opening + CONSENSUS_OPENING_HEAD + size;
    to[0] = (uint8_t)n;
    to[1] = (uint8_t)(n >> 8u);
    memcpy(to + 2, data, n);
    size += 2u + n;
    memcpy(room->heard + g->start_opening, &size, sizeof size);
}

// The world played from is none's yet: what the next first tick says starts it
static void consensus_unseed(consensus_client *room)
{
    free(room->heard);
    room->heard = NULL;
    free(room->first.data);
    room->first = (pending_frame){0};
    room->seeded = false;
}

static void consensus_seed(purr_client *c)
{
    consensus_client *room = c->consensus;
    c->game->start(room->replay, 1.0f / c->tick_rate, room->heard, room->seed);
    room->seeded = true;
    room->ended = c->game->uses_finish && c->game->ended(room->replay);
}

// Whether the world has something to prepare before its next tick
static bool consensus_prepares(const purr_client *c)
{
    const consensus_client *room = c->consensus;
    const purr_game *g = c->game;
    return room->seeded && !room->ended && (room->preparation || (g->prepare_pending && g->prepare_pending(room->replay)));
}

static bool consensus_prepare(purr_client *c)
{
    consensus_client *room = c->consensus;
    const purr_game *g = c->game;
    if (consensus_prepares(c)) {
        if (!purr_preparation_update(&room->preparation, g, room->replay, c->desc.jobs, NULL)) return false;
        room->ended = (room->replayed || g->uses_finish) && g->ended && g->ended(room->replay);
    }
    return true;
}

// ---- The ticks a joining player missed ----

static purr_client *consensus_runner(const purr_game *game, uint32_t rate, void *world);
static int consensus_step(purr_client *c, const pending_frame *f, uint64_t *computed);

// Runs the ticks that wait, on whichever thread has them
static void consensus_missed_run(void *context)
{
    consensus_missed *m = context;
    const consensus_client *room = m->by->consensus;
    const uint32_t first = room->replayed;
    while (!m->failed && !__atomic_load_n(&m->stop, __ATOMIC_ACQUIRE)) {
        const uint32_t tick = room->replayed;
        if (tick == __atomic_load_n(&m->added, __ATOMIC_ACQUIRE)) break;
        if (m->until && tick != first && m->by->desc.now_ns() >= m->until) break;
        if (consensus_prepares(m->by)) break; // The updates have that made
        const consensus_waiting *w = &m->ring[tick % (sizeof m->ring / sizeof *m->ring)];
        const pending_frame frame = {.tick = tick, .size = w->size, .data = w->data, .has_report = w->has_report,
                                     .edits = w->data + w->size, .edits_size = w->edits_size};
        const int stepped = consensus_step(m->by, &frame, NULL);
        m->differs = !stepped;
        m->failed = stepped != 1;
        __atomic_store_n(&m->ran, tick + 1u, __ATOMIC_RELEASE);
    }
    __atomic_store_n(&m->done, 1u, __ATOMIC_RELEASE);
}

// Takes the ticks back from the leading thread, waiting for it where that's asked. False while it still has them.
static bool consensus_missed_back(consensus_missed *m, const bool wait)
{
    if (!m->led) return true;
    if (!wait && !__atomic_load_n(&m->done, __ATOMIC_ACQUIRE)) return false;
    purr_engine_of(m->by->game)->tick_ended(m->pool, &m->done);
    m->led = false;
    if (m->pool->profile) purr_profile_take_ticks(m->pool->profile, &m->profile);
    else purr_profile_free(&m->profile);
    return true;
}

// Whether the pool's leading thread is to run them. Without a clock the updates do: the same ones every time.
static bool consensus_missed_leads(const consensus_missed *m)
{
    return m->pool && m->pool->lead && m->pool->led && m->by->desc.now_ns;
}

static bool consensus_missed_lead(consensus_missed *m)
{
    m->jobs.profile = m->pool->profile ? &m->profile : NULL;
    m->until = 0;
    m->stop = 0;
    __atomic_store_n(&m->done, 0u, __ATOMIC_RELEASE);
    m->led = m->pool->lead(m->pool->self, consensus_missed_run, m);
    if (m->led) purr_engine_of(m->by->game)->tick_beside(m->pool, &m->done, &m->stop);
    return m->led; // Not while it leads something else
}

// No other thread is on this client's ticks from here on. A tick is waited for at the most.
static void consensus_rest(purr_client *c)
{
    consensus_missed *m = c->consensus ? c->consensus->missed : NULL;
    if (!m || !m->led) return;
    __atomic_store_n(&m->stop, 1u, __ATOMIC_RELEASE);
    consensus_missed_back(m, true);
}

// How many ticks the match is past the ones that ran here
static double consensus_behind(const purr_client *c)
{
    const consensus_client *room = c->consensus;
    const uint32_t ran = __atomic_load_n(&room->missed->ran, __ATOMIC_ACQUIRE);
    return (double)room->history - ran + (c->now - room->told_at) * c->tick_rate;
}

// How far a join is, 0 to 1: by how much of what it was behind is made up, which goes evenly though the match goes on
static float consensus_joined_part(const purr_client *c)
{
    const consensus_client *room = c->consensus;
    if (!room->replay || !room->missed) return 0.0f;
    double part = 0.0;
    if (room->snapshot.bytes) part = 0.5 * room->snapshot.offset / room->snapshot.size;
    else if (room->behind > 0.0) part = 1.0 - consensus_behind(c) / room->behind;
    return room->join_from + (1.0f - room->join_from) * (part > 0.0 ? (float)part : 0.0f);
}

// The ticks from `replay` on, as it is now, are the ones to run
static void consensus_missed_from(purr_client *c)
{
    consensus_client *room = c->consensus;
    consensus_missed *m = room->missed;
    consensus_client *by = m->by->consensus;
    by->seeded = room->seeded;
    by->ended = room->ended;
    by->changed = room->changed;
    by->replayed = m->added = m->ran = m->grown = m->before = room->replayed;
    room->behind = consensus_behind(c);
}

// Before the first message of them, with `replay` there
static void consensus_miss(purr_client *c)
{
    consensus_client *room = c->consensus;
    consensus_missed *m = purr_alloc_zeroed(1, sizeof *m);
    room->missed = m;
    m->by = consensus_runner(c->desc.game, c->tick_rate, room->replay);
    if (!m->by) purr_out_of_memory();
    m->by->player = c->player;
    m->by->desc.now_ns = c->desc.now_ns;
    m->by->desc.edits = c->desc.edits;
    m->pool = c->desc.jobs;
    if (m->pool) {
        m->jobs = *m->pool;
        m->by->desc.jobs = &m->jobs;
    }
    m->pages = CONSENSUS_ASK_FIRST;
    // Until some came, as if every player had another input each tick
    m->rows = 1u;
    m->bytes = 32u + (uint64_t)room->players * (1u + c->game->max_input_bytes);
    consensus_missed_from(c);
}

// `replay` stays its client's
static void consensus_missed_free(purr_client *c)
{
    consensus_missed *m = c->consensus->missed;
    if (!m) return;
    consensus_rest(c);
    m->by->consensus->replay = NULL;
    purr_client_destroy(m->by);
    for (size_t i = 0; i < sizeof m->ring / sizeof *m->ring; i++) free(m->ring[i].data);
    purr_profile_free(&m->profile);
    free(m);
    c->consensus->missed = NULL;
}

// How long an update may take that runs them itself
static uint64_t consensus_replay_ns(const purr_client *c)
{
    return (uint64_t)((c->desc.resim_budget > CONSENSUS_REPLAY_SECONDS ? c->desc.resim_budget : CONSENSUS_REPLAY_SECONDS) * 1e9);
}

// The next of them, whose bytes are the packet buffer's: `bytes` on the wire
static void consensus_missed_add(consensus_missed *m, const pending_frame *f, const uint32_t bytes)
{
    consensus_waiting *w = &m->ring[f->tick % (sizeof m->ring / sizeof *m->ring)];
    const uint32_t size = f->size + f->edits_size;
    if (w->room < size) {
        free(w->data);
        w->room = size + size / 2u;
        w->data = purr_alloc(w->room);
    }
    memcpy(w->data, f->data, f->size);
    if (f->edits_size) memcpy(w->data + f->size, f->edits, f->edits_size);
    w->size = f->size;
    w->edits_size = f->edits_size;
    w->has_report = f->has_report;
    m->rows++;
    m->bytes += bytes;
    __atomic_store_n(&m->added, f->tick + 1u, __ATOMIC_RELEASE);
}

static void consensus_invalid(purr_client *c);

// As an update begins
static void consensus_missed_begin(const consensus_client *room)
{
    consensus_missed *m = room->missed;
    const uint32_t ran = m->before = __atomic_load_n(&m->ran, __ATOMIC_ACQUIRE);
    m->preparing = false;
    // Whether it had run all there was while more was on its way: once for each time it asked for more
    if (!m->drained || ran != m->added || room->asked <= room->replayed || ran == m->grown || m->pages >= CONSENSUS_ASK_MOST) return;
    m->grown = ran;
    m->pages *= 2u;
}

// Whether an update that has read `heard` messages since `began` reads another
static bool consensus_reads_on(const purr_client *c, const uint64_t began, const uint32_t heard)
{
    const consensus_missed *m = c->consensus->missed;
    if (m->added - __atomic_load_n(&m->ran, __ATOMIC_ACQUIRE) >= sizeof m->ring / sizeof *m->ring) return false;
    if (!c->desc.now_ns) return heard < CONSENSUS_REPLAY_BATCH;
    const uint64_t time = consensus_missed_leads(m) ? (uint64_t)(CONSENSUS_READ_SECONDS * 1e9) : consensus_replay_ns(c);
    return !heard || c->desc.now_ns() - began < time;
}

// Has the ticks that are here run, and asks for more. `last` says this update reads nothing after it: the leading
// thread gets them then. `began` is when the update did, by the program's clock. False once the player is out.
static bool consensus_catch_up(purr_client *c, const uint64_t began, const bool last)
{
    consensus_client *room = c->consensus;
    consensus_missed *m = room->missed;
    if (room->snapshot.bytes) return true; // The world they go on from is on its way
    const bool leads = consensus_missed_leads(m);
    m->rested = false;
    if (last || !leads) {
        const uint64_t until = c->desc.now_ns ? began + consensus_replay_ns(c) : 0u;
        const bool here = consensus_missed_back(m, false);
        while (here && !m->failed && !m->preparing) {
            m->preparing = !consensus_prepare(m->by);
            if (m->preparing) break;
            const uint32_t ran = m->by->consensus->replayed;
            m->rested = ran == m->added;
            if (m->rested || (leads && consensus_missed_lead(m))) break;
            if (until && ran != m->before && c->desc.now_ns() >= until) break;
            if (m->pool) m->jobs.profile = m->pool->profile;
            m->until = until;
            m->stop = 0;
            purr_engine_of(c->game)->ticks_settle(); // As in server_tick
            consensus_missed_run(m);
        }
        if (!m->led && m->failed) {
            if (m->differs) consensus_refused(c, CONSENSUS_REFUSED_DIFFERS);
            else consensus_invalid(c);
            return false;
        }
        if (!m->rested) c->last_heard = c->now; // The room waits for this machine
        else if (m->by->consensus->ended && room->replayed == room->history) {
            consensus_already_ended(c);
            return false;
        }
    }
    if (consensus_ask(c)) return true;
    consensus_invalid(c);
    return false;
}

// The decision chain as `tick` begins, kept at a 300th: the relay's marks are of the same, and a world of that
// tick is this room's if its chain is.
static void consensus_mark(consensus_client *room, uint32_t tick)
{
    if (tick % CONSENSUS_CHECKPOINT_INTERVAL) return;
    const uint32_t at = (tick / CONSENSUS_CHECKPOINT_INTERVAL) & 1u;
    room->mark_ticks[at] = tick;
    memcpy(room->marks[at], room->chain, sizeof room->chain);
}

// The relay owns membership, upload counters and the chain at the boundary.
// The donor supplies only the packed world, and another player must agree on
// its hash. Never accept a donor's own counters or a partially checked world.
static bool consensus_checkpoint(consensus_client *room, purr_reader *r, uint32_t boundary)
{
    consensus_snapshot *s = &room->snapshot;
    const uint8_t *chain = purr_read_bytes(r, 32);
    s->hash = purr_read_u64(r);
    room->active = consensus_mask(room, r);
    room->seen = consensus_mask(room, r);
    const uint64_t reporters = consensus_mask(room, r);
    const uint32_t donor = purr_read_u8(r);
    if (r->failed || boundary > room->history || ((room->past || room->compact) && boundary % CONSENSUS_CHECKPOINT_INTERVAL) ||
        (room->seen & ~consensus_seats(room)) ||
        (room->active & ~room->seen) || (reporters & ~room->active) || donor >= room->players) return false;
    uint32_t remaining = boundary * PURR_COMMANDS_PER_TICK;
    for (uint32_t p = 0; p < room->players; ++p) {
        const uint32_t n = purr_read_u32(r);
        if (n > remaining || (n && !(room->seen & consensus_bit(p)))) return false;
        room->received[p] = n;
        remaining -= n;
    }
    s->size = purr_read_u32(r);
    const uint8_t *digest = purr_read_bytes(r, 32);
    if (r->failed) return false;
    // A size of nothing: the world this player had before it lost the connection, of this room's chain. A digest
    // of zeros: one passing through the relay as its donor gives it, which only its hash can say is right.
    // Otherwise two players agree on the world, or the room's only one says it: nobody else had it.
    const bool own = !s->size;
    s->passing = !own && !memcmp(digest, (const uint8_t[32]){0}, 32);
    if (own ? !room->claim.world || room->claim.tick != boundary || room->claim.hash != s->hash ||
                  memcmp(room->claim.chain, chain, 32)
            : !(reporters & consensus_bit(donor)) || (!(reporters & (reporters - 1u)) && reporters != room->active) ||
                  s->size > (s->passing ? PURR_CONSENSUS_WORLD_BYTES : PURR_CONSENSUS_SNAPSHOT_BYTES)) return false;
    memcpy(s->digest, digest, sizeof s->digest);
    memcpy(room->chain, chain, sizeof room->chain);
    consensus_mark(room, boundary);
    // The per-decision hash context is idle until the first history row.
    // Hash each chunk as it arrives, inside the normal receive budget.
    purr_sha256_init(&room->record);
    s->boundary = boundary;
    if (own) return true;
    s->bytes = malloc(s->size);
    return s->bytes != NULL;
}

// What a world says of the room's players: the commands of theirs it applied. Applied sequences can lag wire sequences
// after rejected commands. Of their inputs it has only what Sanitize made, not what they sent, so none is held: the next
// of each goes to the world, whatever it is.
static bool consensus_players_of(purr_client *c, const void *world)
{
    const purr_game *g = c->game;
    consensus_client *room = c->consensus;
    for (uint32_t p = 0; p < room->players; ++p) {
        if (g->command_sequence) {
            room->applied[p] = g->command_sequence(world, purr_player_from_index((int32_t)p), 0);
            if (room->applied[p] > room->received[p]) return false;
        }
    }
    consensus_forget_inputs(room);
    return true;
}

// A world in `room->replay` to start from: the one agreed on, at its tick
static bool consensus_settle(purr_client *c)
{
    const purr_game *g = c->game;
    consensus_client *room = c->consensus;
    const consensus_snapshot *s = &room->snapshot;
    void *world = room->replay;
    if (g->world_tick && g->world_tick(world) != (int32_t)s->boundary) return false;
    // A room that changed build since it was opened has that in its hashes, and the relay doesn't say whether it did
    const uint64_t actual = hash_of(g, world, c->desc.jobs);
    room->changed = actual != s->hash;
    if (consensus_hash(c, actual) != s->hash || !consensus_players_of(c, world)) return false;
    room->replayed = room->asked = s->boundary;
    room->seeded = true;
    room->ended = g->ended && g->ended(world);
    consensus_missed_from(c);
    return true;
}

static bool consensus_restore(purr_client *c)
{
    const purr_game *g = c->game;
    consensus_client *room = c->consensus;
    const consensus_snapshot *s = &room->snapshot;
    uint8_t digest[32];
    purr_sha256_end(&room->record, digest);
    return (s->passing || !memcmp(s->digest, digest, sizeof digest)) && g->unpack_delta &&
           g->unpack_delta(room->replay, NULL, s->bytes, s->size) && consensus_settle(c);
}

// A world that wasn't the one agreed on. The relay still has the original record: asking for the first page at zero
// discards every bit of state that came from it, and the relay asks another player for theirs, or plays the seed.
static bool consensus_reseed(purr_client *c)
{
    consensus_client *room = c->consensus;
    free_world(c->game, room->replay);
    memset(room->replay, 0, c->game->world_size);
    memset(room->chain, 0, sizeof room->chain);
    memset(room->received, 0, sizeof room->received);
    memset(room->applied, 0, sizeof room->applied);
    consensus_forget_inputs(room);
    memset(room->prev_len, 0, sizeof room->prev_len);
    room->active = room->seen = 0;
    room->ended = room->changed = false;
    consensus_forget_said(room);
    consensus_unseed(room);
    free(room->snapshot.bytes);
    room->snapshot = (consensus_snapshot){0};
    room->replayed = room->asked = 0;
    consensus_missed_from(c);
    return true;
}

static void consensus_let_claim_go(purr_client *c)
{
    consensus_client *room = c->consensus;
    free_world(c->game, room->claim.world);
    free(room->claim.world);
    room->claim = (consensus_world){0};
}

// Its own world, from before it lost the connection, which the relay found to be this room's: nothing came.
static bool consensus_own(purr_client *c)
{
    consensus_client *room = c->consensus;
    c->game->copy_world(room->replay, room->claim.world);
    consensus_let_claim_go(c);
    if (!consensus_settle(c)) return consensus_reseed(c);
    room->snapshot = (consensus_snapshot){0};
    return consensus_prefix_holds(room);
}

static bool consensus_chunk(purr_client *c, purr_reader *r)
{
    consensus_client *room = c->consensus;
    consensus_snapshot *s = &room->snapshot;
    const uint32_t boundary = purr_read_u32(r), offset = purr_read_u32(r);
    const uint32_t left = s->size - s->offset;
    const uint32_t n = left < CONSENSUS_CHUNK ? left : CONSENSUS_CHUNK;
    const uint8_t *data = purr_read_bytes(r, n);
    if (r->failed || r->at != r->size || boundary != s->boundary || offset != s->offset) return false;
    if (!s->passing) purr_sha256_add(&room->record, data, n);
    memcpy(s->bytes + offset, data, n);
    s->offset += n;
    if (s->offset < s->size) {
        if (s->offset % CONSENSUS_SNAPSHOT_PAGE == 0) {
            uint8_t next[4];
            purr_writer w = {next, sizeof next, 0, false, false};
            purr_write_u32(&w, s->offset);
            consensus_send(c, 0x16, boundary, next, sizeof next); // One that passes through comes on: this says how far it got
        }
        return true;
    }
    if (!consensus_restore(c)) return consensus_reseed(c);
    room->join_from = c->join_progress;
    free(s->bytes);
    *s = (consensus_snapshot){0};
    return consensus_prefix_holds(room);
}

static bool consensus_welcome(purr_client *c, purr_reader *r);

// The relay starts a joining player over: the giver of its world went, it wasn't the one agreed on, or the ticks
// after it are gone. Everything of the last start goes, and the welcome says where this one is from.
static bool consensus_again(purr_client *c, purr_reader *r)
{
    consensus_client *room = c->consensus;
    consensus_missed_free(c);
    free_world(c->game, room->replay);
    free(room->replay);
    room->replay = NULL;
    free(room->snapshot.bytes);
    room->snapshot = (consensus_snapshot){0};
    memset(room->chain, 0, sizeof room->chain);
    memset(room->prefix, 0, sizeof room->prefix);
    memset(room->received, 0, sizeof room->received);
    memset(room->applied, 0, sizeof room->applied);
    consensus_forget_inputs(room);
    memset(room->prev_len, 0, sizeof room->prev_len);
    memset(room->past_sizes, 0, sizeof room->past_sizes);
    room->last_delta_offset = 0;
    consensus_unseed(room);
    room->active = room->seen = 0;
    room->history = room->replayed = room->asked = 0;
    room->join_from = c->join_progress;
    room->handoff = CONSENSUS_MORE;
    room->opening_size = 0;
    room->pulling = room->ended = room->compact = room->changed = false;
    consensus_forget_said(room);
    room->edits->told = 0;
    purr_sha256_init(&room->record);
    return consensus_welcome(c, r);
}

// The room can't play this game, for a reason the player can be told. True, as for a message that was understood.
static bool consensus_unfit(purr_client *c)
{
    go_offline(c, PURR_DISCONNECT_FAILED);
    return true;
}

// The match from its first tick on, with the opening `start`: at the welcome, or as that tick says it was another
static void consensus_enter(purr_client *c, const void *start)
{
    const purr_game *g = c->game;
    const uint32_t seed = c->consensus->seed;
    const bool again = c->loaded;
    void *world = purr_alloc_zeroed(1, g->world_size);
    c->welcomed = true;
    if (!again && g->start_events && c->desc.events) g->start_events(world, 1.0f / c->tick_rate, start, seed, &c->start_heard);
    else g->start(world, 1.0f / c->tick_rate, start, seed);
    drop_base(c);
    reset_view_correction(c);
    if (!again) {
        hear_arrived(c, world, 0);
        hear_start(c, world, 0);
        drop_had(c);
    }
    adopt_world(c, world, 0);
}

// The first tick came, which has the opening everyone starts with
static void consensus_opened(purr_client *c)
{
    const purr_game *g = c->desc.game;
    consensus_client *room = c->consensus;
    const uint32_t said = consensus_opening_size(g, room->said), heard = consensus_opening_size(g, room->heard);
    const bool same = said == heard && (!said || !memcmp(room->said + g->start_opening, room->heard + g->start_opening,
                                                         CONSENSUS_OPENING_HEAD + said));
    if (c->welcomed && same) return;
    room->waits = false;
    consensus_enter(c, room->heard);
    // What of this machine's came too late for the first tick isn't the opening any more: the match hears it as any
    // command of its player
    uint32_t at = 0, n = 0;
    for (const uint8_t *data; (data = consensus_opening_next(g, room->said, &at, &n)) != NULL;) {
        if (at > heard) purr_client_send_command(c, data, n);
    }
}

static bool consensus_welcome(purr_client *c, purr_reader *r)
{
    const uint8_t protocol = purr_read_u8(r);
    const uint8_t players = purr_read_u8(r);
    const uint8_t player = purr_read_u8(r);
    const uint32_t seed = purr_read_u32(r);
    const uint32_t ticks = purr_read_u32(r);
    const uint32_t rate = purr_read_u32(r);
    const uint32_t history = purr_read_u32(r);
    if (r->failed || protocol < 1 || protocol > 3 || players < 2 || players > CONSENSUS_PLAYERS ||
        players > c->players || player >= players || !seed || seed > INT32_MAX || !rate || rate > CONSENSUS_MOST_RATE ||
        !ticks || ticks > CONSENSUS_MOST_TICKS || history >= ticks ||
        (protocol < 3 && (players != 2 || ticks != CONSENSUS_TICKS)) ||
        (protocol == 3 && c->limit < PURR_NET_MTU) ||
        (history && protocol == 1)) return false;
    consensus_client *room = c->consensus;
    // The room's rate is the one it was opened with, and whoever joins it runs at that. The first seat of a room nothing
    // closed in yet is the one that opened it: a relay from before rooms had a rate gives it another than it asked for.
    const uint32_t asked = consensus_rate(c->game, c->desc.tick_rate);
    if (rate != asked && !player && !history && !room->entered) {
        snprintf(c->message, sizeof c->message, "This relay runs the room at %u ticks a second and the game runs at %u. "
                 "Use Player Hosted, or a tick rate of %u.", (unsigned)rate, (unsigned)asked, (unsigned)rate);
        return consensus_unfit(c);
    }
    if (!client_windows(c, rate)) return false;
    room->paged = protocol == 3;
    room->players = players;
    room->limit = ticks;
    room->history = history;
    room->told_at = c->now;
    room->seed = seed;
    if (history || room->paged) {
        const uint8_t *prefix = purr_read_bytes(r, 32);
        if (!prefix) return false;
        memcpy(room->prefix, prefix, sizeof room->prefix);
        if (!history && memcmp(prefix, room->chain, sizeof room->chain)) return false;
    }
    const uint32_t boundary = room->paged ? purr_read_u32(r) : 0;
    if (r->failed || (boundary && !consensus_checkpoint(room, r, boundary))) return false;
    // This machine's own to say, whatever the relay and whoever opened the room do
    if (room->snapshot.bytes && late_join_of(c->desc.game, c->desc.late_join) == PURR_LATE_JOIN_ALWAYS)
        return consensus_refused(c, CONSENSUS_REFUSED_OLD);
    // A relay of longer inputs says how long, last; one that omits unchanged inputs says 1 after it, and 3 in a room
    // whose players hear each other's inputs early. An older one says nothing and takes CONSENSUS_PLAIN_INLINE.
    if (r->at < r->size) room->inline_size = purr_read_u8(r);
    bool early = false;
    if (r->at < r->size) {
        const uint8_t forms = purr_read_u8(r);
        if (!room->paged || (forms != 1u && forms != 3u)) return false;
        room->compact = true;
        early = forms == 3u;
    }
    if (r->at != r->size || room->inline_size < CONSENSUS_PLAIN_INLINE) return false;
    if (c->game->max_input_bytes + (room->past ? 1u : 0u) > room->inline_size) {
        snprintf(c->message, sizeof c->message, "This relay takes inputs of up to %u bytes and this game's can take %u. "
                 "Make the input smaller, or use Player Hosted.", (unsigned)room->inline_size - (room->past ? 1u : 0u),
                 (unsigned)c->game->max_input_bytes);
        return consensus_unfit(c);
    }
    if (early && !purr_game_hears_early(c->game)) {
        copy_message(c->message, "This room shows players' inputs before their tick closes, and this build of the game has "
                     "earlyInputs off. Play the same build as whoever opened the room.", PURR_MESSAGE_BYTES - 1u);
        return consensus_unfit(c);
    }
    c->player = player;
    c->tick_rate = rate;
    c->guess = guess_ticks(c->desc.guess_seconds, rate);
    consensus_early_free(room);
    early_free(c);
    if (early) consensus_early_start(c);
    consensus_first_lead(c);
    if (history) {
        if (room->claim_until == 0.0) room->claim_until = c->now + CONSENSUS_CLAIM_SECONDS + room->trip;
        room->replay = purr_alloc_zeroed(1, c->game->world_size);
        consensus_miss(c);
        return !boundary || room->snapshot.size || consensus_own(c);
    }
    // The first tick is on its way and has the opening. The one who opened the room knows it and starts at once, as the
    // relay's first seat does; another would show a match that may be in another scene
    room->waits = room->paged && (player || room->entered) && !room->said && c->game->start_opening;
    if (room->said) consensus_opening_of(c->game, room->said, player);
    if (!room->waits) consensus_enter(c, consensus_opening_size(c->game, room->said) ? room->said : NULL);
    return true;
}

// Use the same decoder, simulation and hashes as live verification, without
// the prediction ring, event log or a frame allocation for each old tick.
// 1, 0 where it came to another world than the room's, and -1 for one that can't be run.
static int consensus_step(purr_client *c, const pending_frame *f, uint64_t *computed)
{
    consensus_client *room = c->consensus;
    if (!room->ended) {
        const int applied = apply_frame_to(c, room->replay, f, false, computed);
        if (applied != 1) return applied;
        room->ended = c->game->ended && c->game->ended(room->replay);
    }
    ++room->replayed;
    return 1;
}

static bool consensus_input(purr_client *c, const uint8_t *bytes, uint32_t n)
{
    const purr_game *g = c->game;
    uint8_t canonical[CONSENSUS_INLINE];
    return g->set_input && n <= g->max_input_bytes && g->read_input(bytes, n, c->input)
        && g->write_input(c->input, canonical, sizeof canonical) == n && !memcmp(canonical, bytes, n);
}

// Where a tick's held input of a player is kept, for the differences from it
static uint8_t *consensus_past(const purr_client *c, uint32_t tick, uint32_t player)
{
    const size_t at = (size_t)(tick % CONSENSUS_PAST) * c->consensus->seats + player;
    return c->consensus->past + at * c->game->max_input_bytes;
}

// Whether `tick`'s input can be what differs from the one held as `base` closed. Never from before the last
// checkpoint's boundary, nor from one held since before it: a player who starts there has none of those.
static bool consensus_reaches(const consensus_client *room, uint32_t tick, uint32_t base, uint32_t player)
{
    return base < tick && tick - base < CONSENSUS_PAST &&
           base / CONSENSUS_CHECKPOINT_INTERVAL == tick / CONSENSUS_CHECKPOINT_INTERVAL &&
           room->past_sizes[base % CONSENSUS_PAST][player];
}

// An input as the relay carries it, whole in `out`: its size there, 0 for one that can't be read. A game that packs
// differences puts a byte before it: 0 for a whole one, else how many ticks before this one its base closed. The relay
// reads none of it.
static uint32_t consensus_input_of(purr_client *c, uint32_t tick, uint32_t player, const uint8_t *bytes, uint32_t n,
                                   uint8_t out[CONSENSUS_INLINE])
{
    const purr_game *g = c->game, *own = c->desc.game;
    consensus_client *room = c->consensus;
    if (!room->past || !bytes[0]) {
        const uint32_t before = room->past ? 1u : 0u, size = n - before;
        const bool held = size == room->sizes[player] && !memcmp(room->held[player], bytes + before, size);
        if (!size || (!held && !consensus_input(c, bytes + before, size))) return 0;
        memcpy(out, bytes + before, size);
        return size;
    }
    const uint32_t base = tick - bytes[0];
    if (bytes[0] > tick || !consensus_reaches(room, tick, base, player) || !g->set_input ||
        !g->read_input(consensus_past(c, base, player), room->past_sizes[base % CONSENSUS_PAST][player], c->scratch) ||
        !own->read_input_delta(bytes + 1, n - 1u, c->scratch, c->input)) return 0;
    const uint32_t whole = g->write_input(c->input, out, g->max_input_bytes);
    return whole && consensus_input(c, out, whole) ? whole : 0;
}

// Send the current input with the checkpoint hash. The transport batches messages of the same update.
static bool consensus_reports(consensus_client *room, uint32_t tick)
{
    if (!room->changes_only) return true;
    if ((tick + 1u) % CONSENSUS_CHECKPOINT_INTERVAL) return false;
    room->checkpoint_input = true;
    return true;
}

static bool consensus_omitted(const consensus_client *room, uint32_t tick)
{
    return room->omitted[tick % CONSENSUS_MOST_RATE] == tick + 1u;
}

// In Consensus the closed tick also gives us the exact sample the room is holding.
static bool consensus_can_hold(purr_client *c, uint32_t tick, const uint8_t *input, uint32_t n)
{
    consensus_client *room = c->consensus;
    const uint32_t player = (uint32_t)c->player;
    // While giving a copy, consensus_ease needs each input's timing to pace the upload.
    const bool uploading = room->snapshot.size && room->snapshot.offset < room->snapshot.credit;
    return input_can_hold(c, &room->changes, tick, input, n) && !room->checkpoint_input && !uploading &&
           c->game->world_input && (room->stands & consensus_bit(player)) && room->sizes[player] == n &&
           !memcmp(room->held[player], input, n);
}

#include "session_early_room.h"

// This machine's input of a tick, as short as it can be said: what differs from its last one everybody has, or whole
static void consensus_send_input(purr_client *c, uint32_t tick, const uint8_t *input, uint32_t n)
{
    consensus_client *room = c->consensus;
    if (room->changes_only) room->changes.last_send = tick + 1u;
    room->checkpoint_input = false;
    room->sent_at[tick % CONSENSUS_PAST] = c->now;
    const uint8_t kind = consensus_others_guess(c, tick, input, n) ? 0x1d : 0x10;
    if (!room->past) {
        consensus_send(c, kind, tick, input, n);
        return;
    }
    uint8_t said[CONSENSUS_INLINE] = {0};
    uint32_t base = c->heard_tick - 1u;
    const uint32_t player = (uint32_t)c->player;
    if (c->heard_tick && room->last_delta_offset && tick >= room->last_delta_offset) {
        const uint32_t sticky = tick - room->last_delta_offset;
        if (sticky < c->heard_tick && c->heard_tick - sticky <= CONSENSUS_PAST &&
            consensus_reaches(room, tick, sticky, player) &&
            room->past_sizes[sticky % CONSENSUS_PAST][player] == n &&
            !memcmp(consensus_past(c, sticky, player), input, n))
            base = sticky;
    }
    if (c->heard_tick && consensus_reaches(room, tick, base, player) &&
        c->game->read_input(consensus_past(c, base, player), room->past_sizes[base % CONSENSUS_PAST][player], c->scratch) &&
        c->game->read_input(input, n, c->input)) {
        const uint32_t size = c->desc.game->write_input_delta(c->input, c->scratch, said + 1, c->game->max_input_bytes);
        if (size && size < n) {
            said[0] = (uint8_t)(tick - base);
            room->last_delta_offset = said[0];
            consensus_send(c, kind, tick, said, size + 1u);
            return;
        }
    }
    room->last_delta_offset = 0;
    said[0] = 0;
    memcpy(said + 1, input, n);
    consensus_send(c, kind, tick, said, n + 1u);
}

// Every input it sampled and hasn't sent
static void consensus_send_inputs(purr_client *c)
{
    consensus_client *room = c->consensus;
    if (room->sent < c->heard_tick) room->sent = c->heard_tick;
    while (room->sent < c->sampled && room->sent < room->limit) {
        uint32_t n = 0;
        const uint8_t *input = own_input(c, room->sent, &n);
        if (input) {
            if (room->changes_only && consensus_can_hold(c, room->sent, input, n))
                room->omitted[room->sent % CONSENSUS_MOST_RATE] = room->sent + 1u;
            else consensus_send_input(c, room->sent, input, n);
        }
        room->sent++;
    }
    // A report may fall between samples. Its latest unsent sample can still go with it.
    if (room->checkpoint_input && room->sent > c->heard_tick && consensus_omitted(room, room->sent - 1u)) {
        const uint32_t tick = room->sent - 1u;
        uint32_t n;
        const uint8_t *input = own_input(c, tick, &n);
        if (input) {
            room->omitted[tick % CONSENSUS_MOST_RATE] = 0;
            consensus_send_input(c, tick, input, n);
        }
    }
}

// The latest an input could have gone and still been in time, by one that was. The best of the last ones counts, for a
// little less each second, as the link can get longer.
static void consensus_note_latest(purr_client *c, const uint32_t tick)
{
    consensus_client *room = c->consensus;
    const uint8_t margin = room->lead.margin;
    const double spare = margin / (16.0 * c->tick_rate);
    const double at = room->sent_at[tick % CONSENSUS_PAST] + spare - (double)tick / c->tick_rate;
    const double was = room->latest - (c->now - room->latest_at) * CONSENSUS_LATEST_FADES;
    room->latest = room->latest_at > 0.0 && was > at ? was : at;
    room->latest_at = margin < 254 ? c->now : 0.0; // The most a margin says: there may be more
}

// Where its frames take several ticks' time, the relay has closed the first ticks it owes an input for by the time it would
// sample them. So those have none, and what's pressed goes into the first that can still be in time: in them it'd be too late
// in every frame. The last one due is always sampled: how it comes says when more would be in time.
static void consensus_leave_out(purr_client *c)
{
    consensus_client *room = c->consensus;
    if (room->latest_at <= 0.0) return;
    skip_inputs(c, c->heard_tick);
    const int64_t due = due_input(c);
    const double latest = room->latest + 1.0 / (16.0 * c->tick_rate); // Margins are said in whole parts, down
    while ((int64_t)c->sampled + 1 < due && c->now > latest + (double)c->sampled / c->tick_rate) {
        room->left_out[c->sampled % CONSENSUS_PAST] = c->sampled + 1u;
        skip_inputs(c, c->sampled + 1u);
    }
}

// Whether this machine sent an input for `tick`, or would have, had it not been too late for one
static bool consensus_had_input(const purr_client *c, const uint32_t tick)
{
    const consensus_client *room = c->consensus;
    uint32_t size;
    if (tick >= room->sent) return false;
    return room->left_out[tick % CONSENSUS_PAST] == tick + 1u || (own_input(c, tick, &size) && size);
}

// The relay always uses the shortest encoding. An unnecessary last group
// would give the same decision two different archive digests.
static uint32_t consensus_varint(purr_reader *r)
{
    const uint32_t start = r->at;
    const uint32_t value = purr_read_varint(r);
    if (r->at - start > 1u && !r->data[r->at - 1u]) r->failed = true;
    return value;
}

// A player's held input as a tick that has none of theirs leaves it: with the movement in it gone, which the tick it came
// for had (purr_game.spend_input). Every machine does it to each one it holds. Where what's left isn't what the world has,
// the next one goes to the world though it's equal to it, however many ticks have none before it comes.
static void consensus_spend(purr_client *c, uint32_t player)
{
    const purr_game *g = c->game;
    consensus_client *room = c->consensus;
    if (!g->spend_input || !room->sizes[player] || !g->read_input(room->held[player], room->sizes[player], c->input)) return;
    const uint64_t bit = consensus_bit(player);
    if (!(room->stands & bit) && g->clear_movement) g->clear_movement(c->input);
    else if (!g->spend_input(c->input)) room->stands &= ~bit;
    room->sizes[player] = (uint8_t)g->write_input(c->input, room->held[player], CONSENSUS_INLINE);
}

// Validate the ordered envelope once. A malformed player payload consumes
// its relay position but cannot poison other players' inputs or sequences.
// One self-delimiting row, without a network header, reports or history digest.
// `closed`: NULL for one as it closed. Otherwise it's without the inputs this machine was told before, which a mask after
// the others says, and it's written there as everyone else has it. The inputs of later ticks can follow it (`early`).
static bool consensus_decode(purr_client *c, purr_reader *r, bool historical, uint64_t hash, purr_writer *closed, pending_frame *out)
{
    consensus_client *room = c->consensus;
    const uint32_t start = r->at;
    const uint32_t tick = consensus_varint(r);
    const uint32_t flags_at = r->at;
    if (r->failed || tick != (c->heard_tick ? c->heard_tick : room->replayed) || tick >= room->limit)
        return false;
    purr_writer w = {c->packet, CONSENSUS_FRAME, 0, false, false};
    purr_write_u64(&w, hash);
    purr_write_u8(&w, 0);  // Parts, filled below.
    const uint8_t flags = room->compact ? purr_read_u8(r) : 0u;
    if (room->compact && (r->failed || (flags & (closed ? 0xc0u : 0xf0u)))) return false;
    uint32_t events = 0;
    if (!room->compact) {
        events = purr_read_u8(r);
    } else if (flags & 1u) {
        events = consensus_varint(r);
        if (!events) return false;
    }
    if (r->failed || events > 2u * room->players || r->size - r->at < 2u * events) return false;
    room->row = (consensus_row){.events_at = r->at, .events = events};
    // How many the frame says, a varint before them: a join is two for a game that keeps players' numbers. A room
    // of 64 has 128 when everyone joins, past what a byte says as a varint.
    uint32_t written = 0;
    for (uint32_t i = 0; i < events; i++)
        written += r->data[r->at + 2u * i] != CONSENSUS_LEAVES && c->game->player_numbered ? 2u : 1u;
    room->edits->counted.size = 0;
    if (tick % CONSENSUS_CHECKPOINT_INTERVAL == 0) {
        consensus_forget_said(room);
        room->settled = 0;
    }
    uint64_t joined = 0, left = 0, anew = 0;
    uint32_t first = CONSENSUS_PLAYERS; // Who came first of those who join: the relay says them in that order
    if (events) purr_write_varint(&w, written);
    for (uint32_t i = 0; i < events; i++) {
        const uint32_t kind = purr_read_u8(r), slot = purr_read_u8(r);
        if (kind > CONSENSUS_JOINS_ANEW || slot >= room->players) return false;
        const bool joins = kind != CONSENSUS_LEAVES;
        const uint64_t bit = consensus_bit(slot);
        // The relay cancels a join immediately followed by a leave in
        // the same interval. A leave followed by a rejoin survives.
        if ((joined & bit) || ((room->active & bit) != 0) == joins) return false;
        if (joins && !joined) first = slot;
        if (kind == CONSENSUS_JOINS_ANEW) anew |= bit;
        *(joins ? &joined : &left) |= bit;
        room->active ^= bit;
        room->sizes[slot] = 0;
        room->stands &= ~bit;
        room->settled &= ~bit;
        room->prev_len[slot] = 0;
        room->ready &= ~bit;
        room->told &= ~bit;
        room->rebuilt |= bit;
        room->rebuilt_from[slot] = 0;
        consensus_edits_seat(c, slot);
        early_drop(c, slot, tick);
        if (joins && c->game->player_numbered) {
            purr_write_u8(&w, EVENT_NUMBER);
            purr_write_varint(&w, slot);
            purr_write_varint(&w, slot + 1u);
        }
        purr_write_u8(&w, !joins ? EVENT_LEAVE : kind == CONSENSUS_JOINS_ANEW ? EVENT_JOIN_REPLACING : EVENT_JOIN);
        purr_write_varint(&w, slot);
    }
    if (room->compact && tick % CONSENSUS_CHECKPOINT_INTERVAL == 0)
        memset(room->prev_len, 0, sizeof room->prev_len);
    uint64_t late = 0, same = 0, told = 0, changed = 0;
    if (!room->compact) {
        late = consensus_mask(room, r);
    } else {
        if (flags & 2u) {
            late = consensus_mask(room, r);
            if (!late) return false;
        }
        if (flags & 4u) {
            same = consensus_mask(room, r);
            if (!same) return false;
        }
        if (closed) {
            purr_write_bytes(closed, r->data + start, r->at - start);
            if (closed->size > flags_at - start) closed->data[flags_at - start] = flags & 0x0fu;
        }
        if (flags & 16u) {
            told = consensus_mask(room, r);
            if (!told) return false;
        }
    }
    if (r->failed) return false;
    const uint64_t mine = consensus_bit(c->player);
    if (((late | same | told) & ~room->active) || (late & same) || (told & (late | same))) return false;
    // Decode can also substitute a malformed sample below. That says
    // nothing about its arrival time. Only the relay's bit is feedback.
    if (!historical) room->lead.missing = (late & mine) != 0;
    if (!historical && tick == room->history && !(joined & mine)) return false;
    const uint64_t rejoined = room->seen & joined & ~anew;
    room->seen |= joined;
    for (uint32_t p = 0; p < room->players; p++) {
        const uint64_t bit = consensus_bit(p);
        if (!(room->active & bit)) continue;
        if (late & bit) {
            room->prev_len[p] = 0;
            consensus_spend(c, p);
            continue;
        }
        const uint8_t *bytes;
        uint32_t n;
        if (same & bit) {
            n = room->prev_len[p];
            if (!n) return false;
            bytes = room->prev_wire[p];
        } else {
            n = told & bit ? room->early->sizes[tick % CONSENSUS_AHEAD][p] : purr_read_u8(r);
            bytes = told & bit ? consensus_told(room, tick, p) : purr_read_bytes(r, n);
            if (!n || !bytes || n > room->inline_size) return false;
            if (closed) {
                purr_write_u8(closed, (uint8_t)n);
                purr_write_bytes(closed, bytes, n);
            }
            if (room->compact) {
                room->prev_len[p] = (uint8_t)n;
                memcpy(room->prev_wire[p], bytes, n);
            }
        }
        uint8_t whole[CONSENSUS_INLINE];
        // One the build before this wrote isn't read as this one's
        const bool own = (room->rebuilt & bit) && tick >= room->rebuilt_from[p];
        const uint32_t size = own ? consensus_input_of(c, tick, p, bytes, n, whole) : 0;
        if (!size) {
            late |= bit;
            consensus_spend(c, p);
            continue;
        }
        consensus_spend(c, p);
        room->settled |= bit;
        if ((room->stands & bit) && room->sizes[p] == size && !memcmp(room->held[p], whole, size)) continue;
        room->sizes[p] = (uint8_t)size;
        memcpy(room->held[p], whole, size);
        room->stands |= bit;
        changed |= bit;
    }
    for (uint32_t p = 0; room->past && p < room->players; p++) {
        const uint8_t size = room->settled & consensus_bit(p) ? room->sizes[p] : 0;
        room->past_sizes[tick % CONSENSUS_PAST][p] = size;
        memcpy(consensus_past(c, tick, p), room->held[p], size);
    }
    if (!historical && room->changes_only && (room->active & mine)) {
        if (!(late & mine)) room->changes.taken = tick + 1u;
        // Leave the relay's decision intact for the digest. Only the local frame uses this mask for
        // late counts, owed movement and deciding whether the prediction was right.
        else if (consensus_omitted(room, tick)) late &= ~mine;
    }
    if (room->early) memset(room->early->sizes[tick % CONSENSUS_AHEAD], 0, sizeof room->early->sizes[0]);
    // A bit a seat, seven to a byte, as read_players reads them
    if (changed) purr_write_varint64(&w, changed);
    if (late) purr_write_varint64(&w, late);
    for (uint32_t p = 0; p < room->players; p++) {
        if (!(changed & consensus_bit(p))) continue;
        purr_write_varint(&w, room->sizes[p]);
        purr_write_bytes(&w, room->held[p], room->sizes[p]);
    }
    uint32_t commands = 0;
    const uint32_t rest = r->at;
    if (!room->compact) {
        commands = purr_read_u8(r);
    } else if (flags & 8u) {
        commands = purr_read_u8(r);
        if (!commands) return false;
    }
    const uint32_t at = w.size;
    if (r->failed || commands > PURR_COMMANDS_PER_TICK) return false;
    uint32_t accepted = 0;
    if (commands) purr_write_u8(&w, 0);
    for (uint32_t i = 0; i < commands; i++) {
        const uint32_t p = purr_read_u8(r), sequence = consensus_varint(r), n = purr_read_u8(r);
        const uint8_t *data = purr_read_bytes(r, n);
        if (!data || !n || n > room->inline_size || p >= room->players ||
            !(room->active & consensus_bit(p)) || sequence != ++room->received[p]) return false;
        if (n > 2u && data[0] == CONSENSUS_OPENING && data[1] == CONSENSUS_OPENING) {
            // Who opened the room was there first. Later, its player says it again (consensus_opened)
            if (!tick && p == first) consensus_hear_opening(c, p, data + 2, n - 2u);
            continue;
        }
        if (n > 2u && data[0] == CONSENSUS_OPENING && (data[1] == CONSENSUS_READIED || data[1] == CONSENSUS_REBUILT)) {
            consensus_hear_build(room, p, data, n);
            continue;
        }
        if (n > 2u && data[0] == CONSENSUS_OPENING && (data[1] == CONSENSUS_EDITOR || data[1] == CONSENSUS_EDIT)) {
            consensus_hear_edit(c, tick, p, sequence, data, n);
            continue;
        }
        if (!(room->rebuilt & consensus_bit(p))) continue; // Its player sends it again
        uint32_t channel = 0;
        if (!c->game->command || !c->game->command_sequence || !c->game->check_command ||
            !c->game->check_command(data, n, &channel) || channel) continue;
        purr_write_varint(&w, p);
        purr_write_varint(&w, ++room->applied[p]);
        purr_write_varint(&w, n);
        purr_write_bytes(&w, data, n);
        accepted++;
    }
    if (closed) purr_write_bytes(closed, r->data + rest, r->at - rest);
    if (r->failed || w.overflow || (closed && closed->overflow)) return false;
    if (accepted) w.data[at] = (uint8_t)accepted;
    else w.size = at;
    w.data[8] = (events ? FRAME_EVENTS : 0) | (changed ? FRAME_INPUTS : 0) |
                (late ? FRAME_LATE : 0) | (accepted ? FRAME_COMMANDS : 0);
    room->row.late = late;
    room->row.early = (flags & 32u) != 0;
    room->row.commands_at = accepted ? at : 0;
    c->out_ahead = !historical && !(room->active & mine);
    *out = (pending_frame){.tick = tick, .size = w.size, .data = w.data,
                           .roster = events ? room->active : 0, .rejoined = rejoined,
                           .stayed = left & anew ? room->active & ~joined : 0,
                           .out = c->out_ahead,
                           .edits = room->edits->counted.data, .edits_size = room->edits->counted.size};
    consensus_agree(c, tick, historical);
    return true;
}

#if !defined(PURR_CONSENSUS_FIXED_TEST)
// Return a change in half ticks. A pair spread over 0.8 s suggests
// occasional jitter. Consecutive misses need a faster rise.
static int consensus_adjust(consensus_lead *lead, uint32_t tick)
{
    enum { FIRST_PROBE = 90, NEXT_PROBE = 12, MAX_RETRY = 360 };
    if (lead->missing) {
        lead->tight = lead->spare = lead->ample = 0;
        lead->clean = lead->trimmed = 0;
        if (lead->cooldown) {
            --lead->cooldown;
            return 0;
        }
        // Ordinary rises answer jitter: up to CONSENSUS_RISE past what the link's round trip takes. Past that only a
        // run with nothing in time moves it, a quarter second of ticks at 60 a second: a burst, as a lost packet
        // makes, is over by then. The link got longer, and each jump takes a round trip to show, so they double.
        if (lead->gave && lead->held < 5) ++lead->held;
        lead->gave = false;
        const uint32_t rise = lead->start + CONSENSUS_RISE < lead->most ? lead->start + CONSENSUS_RISE : lead->most;
        if (lead->extra >= rise) {
            if (++lead->lost < (lead->climb ? 3u : 15u)) return 0;
            if (lead->extra < lead->most) {
                const uint32_t room = lead->most - lead->extra, step = 4u << (lead->climb < 2u ? lead->climb : 2u);
                lead->climb++;
                lead->trim = true;
                return (int)(step < room ? step : room);
            }
            if (lead->lost < 15) return 0;
            // Stop spending extra prediction work on unusable inputs.
            lead->cooldown = 120;
            lead->probing = false;
            lead->retry = FIRST_PROBE;
            lead->climb = 0;
            return -(int)(lead->extra - lead->start);
        }
        uint32_t gap = tick + 1u - lead->previous;
        bool pair = lead->previous && gap <= 48u;
        lead->previous = tick + 1u;
        if (!pair) return 0;
        // A downshift needs to survive two more occurrences of the
        // observed jitter before another downshift can tell us anything.
        lead->probe = gap * 2u > NEXT_PROBE ? gap * 2u : NEXT_PROBE;
        if (lead->probing) {
            // Restore only the half tick just removed. If that still
            // misses, the path changed and its old retry interval expires.
            if (lead->retry < MAX_RETRY) lead->retry *= 2u;
            lead->probing = false;
            return 1;
        }
        lead->retry = FIRST_PROBE;
        return gap == 1u && lead->extra + 2u <= rise ? 2 : 1;
    }

    // One delivery ends overload backoff. Forget previous probes after
    // a full clean interval at the floor.
    lead->cooldown = lead->lost = lead->climb = 0;
    // On a link that got shorter the ordinary rises start from there
    if (lead->extra < lead->start) lead->start = lead->extra;
    if (lead->trim && lead->extra && lead->live == 0x8a && lead->margin != UINT8_MAX) {
        if (!lead->trimmed || lead->margin < lead->trim_least) lead->trim_least = lead->margin;
        if (++lead->trimmed < 12) return 0;
        lead->trimmed = 0;
        lead->trim = lead->trim_least == 254; // The most a margin says: there may be more
        // Two and a half ticks to spare or more, by all of them: keep one and a half
        uint32_t back = lead->trim_least >= 40 ? (lead->trim_least - 24u) / 8u : 0u;
        if (back > lead->extra) back = lead->extra;
        // As long as the link is now, which is what ordinary rises start from
        if (!lead->trim && lead->start < lead->extra - back) lead->start = lead->extra - back;
        if (back) return -(int)back;
    }
    if (!lead->extra) {
        if (lead->probing && ++lead->clean >= FIRST_PROBE) {
            lead->probing = false;
            lead->retry = FIRST_PROBE;
        }
        return 0;
    }
    if (lead->live == 0x8a) {
        // Fast recovery requires a step from sustained pressure to
        // sustained spare time at the SAME lead. A run of ample margins
        // by itself also occurs between the spikes on a jittery link.
        if (lead->margin < 40) {
            if (lead->tight < 8) ++lead->tight;
            lead->ample = 0;
        } else if (lead->margin == UINT8_MAX || lead->tight < 8) {
            lead->tight = lead->ample = 0;
        } else if (lead->extra > 2 && ++lead->ample >= 12) {
            return -(int)(lead->extra < 6 ? lead->extra - 2 : 4);
        }
        // Keep a longer window for smaller reductions.
        if (lead->margin == UINT8_MAX || lead->margin < 16) {
            lead->spare = lead->ample = 0;
            return 0;
        }
        if (!lead->spare || lead->minimum > lead->margin) lead->minimum = lead->margin;
        // With this much to spare the link did get shorter, and what was needed before isn't now. Less can be a frame
        // that falls a hair before the next tick: half a tick less is then a whole frame, needed again each time.
        if (++lead->spare >= 48 && lead->minimum >= 40) {
            const uint32_t back = (lead->minimum - 24u) / 8u; // All but one and a half ticks of it
            lead->held = 0;
            return -(int)(back < lead->extra ? back : lead->extra);
        }
        if (lead->spare < 48u << lead->held) return 0;
        lead->gave = true;
        return lead->minimum >= 20 && lead->extra >= 2 ? -2 : -1;
    }
    if (++lead->clean < (lead->probing ? lead->probe : lead->retry)) return 0;
    lead->probing = true;
    return -1;
}

// A copy of the world leaves on the same ordered line as this player's inputs, which then wait behind it wherever the line
// is slower than the copy. The line's own queue can't be seen, but an input that takes longer than usual waited in it. So
// the copy speeds up while they don't, stops where all of a few in a row do, and goes on slower once they're quick again:
// one alone that's late is Wi-Fi's. The relay gives up on a copy it hears nothing of for two seconds, so a little always goes.
#define CONSENSUS_EASE_LOOK 4u       // Inputs
#define CONSENSUS_EASE_OVER 0.02     // Seconds: about what an ordinary input has to spare
#define CONSENSUS_EASE_WAITS 40u     // Looks: a line that's slow for so long without the copy is as it is now
#define CONSENSUS_EASE_TRICKLE 2.0   // Chunks a second meanwhile...
#define CONSENSUS_EASE_LEAST 16.0    // ...and at the least otherwise

static void consensus_ease(purr_client *c, const double trip, const bool in_time, const bool known)
{
    consensus_client *room = c->consensus;
    consensus_snapshot *s = &room->snapshot;
    if (known && in_time && (room->usual <= 0.0 || trip < room->usual)) room->usual = trip;
    else if (known && in_time && !s->boundary) room->usual += (trip - room->usual) * 0.01;
    if (!s->boundary) return;
    // One that came too late took this long at the least; where none was ever in time, it isn't for the copy
    double over = known && room->usual > 0.0 ? trip - room->usual : 0.0;
    if (!in_time && room->usual > 0.0 && over < CONSENSUS_EASE_OVER * 2.0) over = CONSENSUS_EASE_OVER * 2.0;
    if (!s->heard || over < s->least) s->least = over;
    s->heard_at = c->now;
    if (++s->heard < CONSENSUS_EASE_LOOK) return;
    s->heard = 0;
    if (s->least > CONSENSUS_EASE_OVER) {
        if (!s->waits) {
            s->most = room->per_second;
            room->per_second *= 0.6;
            if (room->per_second < CONSENSUS_EASE_LEAST) room->per_second = CONSENSUS_EASE_LEAST;
        }
        if (++s->waits < CONSENSUS_EASE_WAITS) return;
        room->usual += s->least;
    }
    if (s->waits) {
        s->waits = 0;
        return;
    }
    // Quickly up to near what was too much, and slowly from there
    room->per_second *= s->most <= 0.0 || room->per_second < s->most * 0.8 ? 1.2 : 1.01;
    if (room->per_second > CONSENSUS_CHUNKS_PER_SECOND) room->per_second = CONSENSUS_CHUNKS_PER_SECOND;
}

// Whether this player's inputs reach the relay in time at all, and the round trip as one of them says it: from when it
// was sent to when its tick was heard, less what it waited for its tick at the relay.
static void consensus_judge(purr_client *c, const uint32_t tick)
{
    consensus_client *room = c->consensus;
    if (!consensus_had_input(c, tick)) return;
    const consensus_lead *lead = &room->lead;
    room->judged++;
    const bool margined = lead->live == 0x8a;
    const double since = c->now - room->sent_at[tick % CONSENSUS_PAST];
    if (margined && !lead->missing) consensus_note_latest(c, tick);
    if (room->left_out[tick % CONSENSUS_PAST] != tick + 1u) {
        consensus_ease(c, lead->missing || !margined ? since : since - lead->margin / (16.0 * c->tick_rate),
                       !lead->missing, margined && lead->margin != 254);
    }
    if (lead->missing) room->too_late++;
    else if (lead->live == 0x8a && lead->margin < 254) {
        const double trip = c->now - room->sent_at[tick % CONSENSUS_PAST] - lead->margin / (16.0 * c->tick_rate);
        c->ping_ms = trip > 0.0 ? (uint32_t)(trip * 1000.0 + 0.5) : 0u;
    }
    if (room->judged < (uint32_t)(CONSENSUS_LOOK * c->tick_rate)) return;
    const bool late = room->too_late * 2u > room->judged;
    room->out_of_reach = late && room->most_late;
    room->most_late = late;
    room->judged = room->too_late = 0;
}

// One ordered stream means the existing first fully paced tick is a
// generation boundary. No timestamps or per-packet lead tags are needed.
static void consensus_pace(purr_client *c, uint32_t tick)
{
    consensus_lead *lead = &c->consensus->lead;
#if defined(PURR_CONSENSUS_CADENCE_TEST)
    if (lead->fixed) return;
#endif
    if (!c->predicts || c->early_settling || tick < c->early_tick || !consensus_had_input(c, tick)) return;

    const int step = consensus_adjust(lead, tick);
    if (!step) return;
    const double half = 0.5 / c->tick_rate;
    if (step > 0) {
        lead->extra += (uint32_t)step;
        c->clock_start -= step * half;
    } else {
        // Keep already sampled inputs and predictions. The normal clock
        // advances at 90% while giving back the extra lead.
        lead->extra -= (uint32_t)-step;
        c->clock_slow = -step * half;
        c->clock_recover = false;
        c->hold_until = c->now + c->clock_slow / CLOCK_SLOW;
    }
    lead->tight = lead->spare = lead->ample = lead->trimmed = 0;
    lead->previous = lead->clean = lead->lost = 0;
    c->early_settling = true;
}
#endif

// A decoded tick to keep, whose bytes are the packet buffer's: a byte for its one piece comes after them, then its edits
static void consensus_keep(pending_frame *to, const pending_frame *f)
{
    *to = *f;
    to->data = purr_alloc_zeroed(f->size + 1u + f->edits_size, 1);
    memcpy(to->data, f->data, f->size);
    if (f->edits_size) memcpy(to->data + f->size + 1u, f->edits, f->edits_size);
    to->edits = to->data + f->size + 1u;
}

// `told`: it's without the inputs this machine was told of before
static bool consensus_frame(purr_client *c, purr_reader *r, const bool historical, const bool told)
{
    consensus_client *room = c->consensus;
    const uint8_t report = historical && room->paged ? purr_read_u8(r) : 0;
    const uint64_t hash = historical && room->paged ? purr_read_u64(r) : 0;
    if (!r->failed && report == 2) return consensus_refused(c, CONSENSUS_REFUSED_DISAGREE);
    if (report > 1 || (!report && hash)) return false;
    const uint32_t start = r->at;
    pending_frame frame;
    purr_writer closed = {told ? room->early->row : NULL, sizeof room->early->row, 0, false, false};
    if (!consensus_decode(c, r, historical, hash, told ? &closed : NULL, &frame) || (r->at != r->size) != room->row.early) return false;
    if (historical && room->agreed) {
        consensus_missed_build(c);
        return true;
    }
    if (historical && frame.edits_size && !consensus_takes_edits(c)) return consensus_edited(c);
    if (!historical && room->replay && !c->heard_tick && room->opening_size) {
        const uint32_t before = room->past ? 1u : 0u, n = room->opening[5] ? room->opening[5] - before : 0u;
        if (room->handoff != CONSENSUS_LIVE || room->sizes[c->player] != n ||
            memcmp(room->held[c->player], room->opening + 6 + before, n)) return false;
    }
    if (room->paged) {
        purr_sha256_init(&room->record);
        purr_sha256_add(&room->record, room->chain, sizeof room->chain);
    }
    purr_sha256_add(&room->record, told ? closed.data : r->data + start, told ? closed.size : r->size - start);
    if (room->paged) {
        purr_sha256_end(&room->record, room->chain);
        consensus_mark(room, frame.tick + 1u);
    }
    if (historical) {
        frame.has_report = report != 0;
        if (!room->seeded) { // The first: what it opens with starts the world
            consensus_seed(c);
            consensus_missed_from(c);
        }
        consensus_missed_add(room->missed, &frame, r->size);
        room->replayed++;
        return consensus_prefix_holds(room);
    }
    const uint32_t tick = frame.tick;
    pending_frame *f = &c->frames[tick % c->w.history];
    if (f->data || tick - (room->replay ? room->history : c->verified) >= c->w.history) return false;
    consensus_keep(f, &frame);
    f->data[frame.size] = 1;
    f->pieces = f->had = 1;
    f->read = true;
    c->heard_tick = c->server_tick = tick + 1u;
    if (!room->replay && (!tick || due_input(c) < (int64_t)c->heard_tick)) {
        set_clock(c, c->heard_tick, 0);
        c->clock_start -= room->lead.extra * (0.5 / c->tick_rate);
        room->lead.tight = room->lead.spare = room->lead.ample = 0;
        room->lead.previous = room->lead.clean = room->lead.lost = 0;
    }
#if !defined(PURR_CONSENSUS_FIXED_TEST)
    // Only protocol 3 has the recovery and live-input contract we measured.
    else if (room->paged && !room->replay && !frame.out && !consensus_omitted(room, tick)) {
        consensus_judge(c, tick);
        consensus_pace(c, tick);
    }
#endif
    if (!tick) consensus_opened(c);
    if (frame.roster) consensus_take_told(c); // Of whoever has a seat now
    return !room->row.early || consensus_hear_early(c, r);
}

uint32_t purr_consensus_record_limit(uint32_t ticks, uint32_t players, uint32_t bytes, bool legacy, bool compact)
{
    if (!ticks || ticks > CONSENSUS_MOST_TICKS || players < 2 || players > CONSENSUS_PLAYERS ||
        (legacy && (compact || players != 2 || ticks != CONSENSUS_TICKS))) return 0;
    // PurrLay's inline packet includes the history type and, for v3, a one-byte report flag and an eight-byte hash.
    const uint32_t inputs = players * (1u + CONSENSUS_INLINE);
    const uint32_t extra = inputs > CONSENSUS_PLAIN_INPUTS ? inputs - CONSENSUS_PLAIN_INPUTS : 0u;
    const uint32_t limit = CONSENSUS_PLAIN_PACKET + extra - 1u - (legacy ? 0u : 9u);
    const uint32_t least = compact ? 2u : 4u;
    return bytes >= least * ticks && bytes <= (uint64_t)limit * ticks ? limit : 0;
}

// Whether `game` can run a room of `record`'s seed, seats and rate, whatever its ticks
static bool consensus_plays(const purr_game *game, const purr_consensus_record *record)
{
    return game && record && record->simulation && game->world_size && game->input_size != UINT32_MAX &&
           purr_game_players(game) <= PURR_PLAYERS_MOST && !(game->uses_finish && !game->ended) &&
           !(game->prepare_pending && game->prepare && (!game->pack_world || !game->unpack_world)) &&
           !consensus_game_refusal(game, record->rate) && !memcmp(game->simulation, record->simulation, 32) &&
           record->seed && record->seed <= INT32_MAX && record->players >= 2 && record->players <= purr_game_players(game);
}

// Borrow just the decoder and simulation state. There is no transport,
// prediction ring, player, peer report, checkpoint or presentation log.
static purr_client *consensus_runner(const purr_game *game, const uint32_t rate, void *world)
{
    purr_client *c = calloc(1, sizeof *c);
    if (!c) return NULL;
    c->game = c->desc.game = game;
    c->players = purr_game_players(game);
    c->tick_rate = rate;
    c->input = calloc(1, (size_t)game->input_size + 1u);
    c->packet = malloc(CONSENSUS_FRAME);
    c->scratch = calloc(1, scratch_size(game));
    if (!c->input || !c->packet || !c->scratch) {
        purr_client_destroy(c);
        return NULL;
    }
    consensus_init(c);
    c->consensus->replay = world;
    return c;
}

// ...of a room's record
static purr_client *consensus_reader(const purr_game *game, const purr_consensus_record *record, void *world)
{
    purr_client *c = consensus_runner(game, consensus_rate(game, record->rate), world);
    if (!c) return NULL;
    consensus_client *room = c->consensus;
    room->players = record->players;
    room->limit = record->ticks;
    room->seed = record->seed;
    room->inline_size = CONSENSUS_INLINE;
    room->compact = record->compact;
    return c;
}

// The most bytes a tick of `record` has: 0 for a record that is none, or whose decisions aren't those its digest says
static uint32_t consensus_record_checked(const purr_consensus_record *record)
{
    if (!record->digest || !record->data) return 0;
    uint8_t digest[32];
    purr_sha256_of(record->data, record->size, digest);
    if (memcmp(record->digest, digest, sizeof digest)) return 0;
    return purr_consensus_record_limit(record->ticks, record->players, record->size, record->legacy, record->compact);
}

bool purr_consensus_playback_open(purr_consensus_playback *play, const purr_game *game,
                                  const purr_consensus_record *record, void *world)
{
    if (!play || !world || !consensus_plays(game, record)) return false;
    const uint32_t limit = consensus_record_checked(record);
    purr_client *c = limit ? consensus_reader(game, record, world) : NULL;
    if (!c) return false;
    *play = (purr_consensus_playback){.client = c, .rows = {record->data, record->size, 0, false}, .limit = limit};
    // The first tick has what the match opened with
    pending_frame first;
    if (consensus_decode(c, &play->rows, true, 0, NULL, &first) && play->rows.at <= limit) consensus_keep(&c->consensus->first, &first);
    else play->rows.failed = true;
    consensus_seed(c);
    return true;
}

int purr_consensus_playback_next(purr_consensus_playback *play, uint64_t *hash)
{
    purr_client *c = play->client;
    consensus_client *room = c->consensus;
    purr_reader *r = &play->rows;
    if (r->failed) return -1;
    while (room->replayed < room->limit) {
        if (room->agreed && room->replayed == room->agreed_tick) { // The rest is another build's, which nobody has here
            play->changed = true;
            break;
        }
        pending_frame frame;
        const uint32_t start = r->at;
        uint8_t *kept = room->first.data;
        if (kept) {
            frame = room->first;
            room->first = (pending_frame){0};
        } else if (!consensus_decode(c, r, true, 0, NULL, &frame) || r->at - start > play->limit) break;
        if (frame.edits_size) { // What follows comes of an edit, which nothing here can put in
            free(kept);
            play->changed = true;
            break;
        }
        // No worker pool here. Each preparation pass runs synchronously.
        while (!consensus_prepare(c)) {}
        const bool ran = !room->ended;
        purr_engine_of(c->game)->ticks_settle(); // As in server_tick
        const bool stepped = consensus_step(c, &frame, hash) == 1;
        free(kept);
        if (!stepped) break;
        if (ran) {
            play->active = room->active;
            play->rejoined = frame.rejoined;
            return 1;
        }
    }
    play->finished = room->ended;
    r->failed = room->replayed != room->limit || r->at != r->size;
    return r->failed ? -1 : 0;
}

void purr_consensus_playback_close(purr_consensus_playback *play)
{
    play->client->consensus->replay = NULL; // The caller owns the allocation.
    purr_client_destroy(play->client);
    play->client = NULL;
}

bool purr_consensus_verify(const purr_game *game, const purr_consensus_record *record,
                           void *world, uint64_t *hashes, uint32_t *applied)
{
    if (!applied) return false;
    *applied = 0;
    purr_consensus_playback play;
    if (!hashes || !purr_consensus_playback_open(&play, game, record, world)) return false;
    uint32_t count = 0;
    int step;
    while ((step = purr_consensus_playback_next(&play, hashes + count)) > 0) count++;
    purr_consensus_playback_close(&play);
    if (step < 0) {
        free_world(game, world);
        memset(world, 0, game->world_size);
        memset(hashes, 0, count * sizeof *hashes);
        return false;
    }
    *applied = count;
    return true;
}

#include "consensus_hand.h"

// The relay needs two reports before it can request a world. Even an ordinary
// round trip can exceed the rollback ring. Retain one eligible verified world
// with the game's usual copy-on-write pages. Only the chosen donor packs it.
static void consensus_retain(purr_client *c, uint32_t boundary, uint64_t hash)
{
    consensus_client *room = c->consensus;
    if (!room->paged || boundary % CONSENSUS_CHECKPOINT_INTERVAL ||
        boundary == room->limit || !c->game->pack_delta) return;
    if (!room->retained) room->retained = calloc(1, c->game->world_size);
    if (!room->retained) return; // Can still donate a world in the ring.
    c->game->copy_world(room->retained, world_at(c, boundary));
    room->retained_tick = boundary;
    room->retained_hash = hash;
}

// A request names the number of already applied decisions. A zero-sized
// reply lets the relay ask another player without delaying play.
static bool consensus_offer(purr_client *c, purr_reader *r)
{
    const uint32_t boundary = purr_read_u32(r);
    const uint64_t expected = purr_read_u64(r);
    // The original protocol 3 request has no size field and permits a
    // single page only. The extended request opts into the larger bound,
    // and one for a world that passes through says how far to go: more of
    // it later, and nothing to stop.
    const uint32_t extra = r->size - r->at;
    const uint32_t limit = extra >= 4 ? purr_read_u32(r) : CONSENSUS_SNAPSHOT_PAGE;
    const uint32_t credit = extra == 8 ? purr_read_u32(r) : UINT32_MAX;
    if (extra == 4 ? limit != PURR_CONSENSUS_SNAPSHOT_BYTES : extra == 8 && limit != PURR_CONSENSUS_WORLD_BYTES)
        return false;
    if (r->failed || r->at != r->size || !boundary || boundary >= c->consensus->limit) return false;
    consensus_snapshot *s = &c->consensus->snapshot;
    if (extra == 8 && s->passing && s->boundary == boundary) {
        if (!credit) {
            free(s->bytes);
            *s = (consensus_snapshot){0};
        } else if (credit > s->credit) {
            s->credit = credit;
        }
        return true;
    }
    if (!credit) {
        c->consensus->given = 0; // An end to one already given, or never begun
        return true;
    }
    if (extra == 8 && boundary == c->consensus->given) return true;
    c->consensus->given = 0;
    if (!c->welcomed) {
        consensus_send(c, 0x14, boundary, (const uint8_t[8]){0}, 8);
        return true;
    }
    free(s->bytes);
    *s = (consensus_snapshot){.boundary = boundary, .sent_at = c->now, .credit = credit, .passing = extra == 8};
    if (c->consensus->per_second <= 0.0) c->consensus->per_second = CONSENSUS_CHUNKS_AT_FIRST;
    const purr_game *g = c->game;
    if (!g->pack_delta || !c->loaded || boundary > c->verified) return true;
    const void *world;
    if (boundary == c->consensus->retained_tick) {
        if (expected != c->consensus->retained_hash) return true;
        world = c->consensus->retained;
    } else {
        if (boundary < c->first_tick || c->ahead - boundary >= c->ring || !world_kept(c, boundary)) return true;
        world = world_at(c, boundary);
        if (consensus_hash(c, hash_of(g, world, c->desc.jobs)) != expected) return true;
    }
    if (g->world_tick && g->world_tick(world) != (int32_t)boundary) return true;
    // Everyone in the room runs the same simulation, whose identity has its assets in it: what the world has of them
    // goes by name, a level's collision meshes with it, and is made there of the player's own (purr_resident_kind.shorten)
    uint8_t assets[32];
    assets_of(g, assets);
    s->bytes = g->pack_delta(world, NULL, NULL, 0, memcmp(assets, (uint8_t[32]){0}, 32) != 0, &s->size);
    if (!s->bytes || s->size > limit) s->size = 0;
    return true;
}

static void consensus_upload(purr_client *c)
{
    consensus_snapshot *s = &c->consensus->snapshot;
    // It waits for the relay's word, or for the line to take what went before, earning no burst meanwhile
    if ((s->size && s->offset >= s->credit) || c->consensus->waiting > CONSENSUS_WAITING_MOST) {
        s->sent_at = c->now - 1.0 / CONSENSUS_CHUNKS_AT_FIRST;
        return;
    }
    uint32_t count = CONSENSUS_CHUNKS_PER_UPDATE;
    if (s->offset) {
        // Keep fractional credit, but discard excess after a slow frame so
        // a stall cannot fill the ordered send queue with snapshot traffic.
        // A room that's gone quiet hears none of it; in one that never said how this player's inputs come, none waits.
        const consensus_client *room = c->consensus;
        const bool quiet = s->heard_at > 0.0 && c->now - s->heard_at > 0.5;
        const double rate = s->waits || quiet ? CONSENSUS_EASE_TRICKLE
                          : s->heard_at <= 0.0 && room->usual <= 0.0 ? CONSENSUS_CHUNKS_PER_SECOND : room->per_second;
        const double credit = (c->now - s->sent_at) * rate;
        if (!(credit >= 1.0)) return;
        double burst = 1.0 + (double)(uint32_t)(rate * 0.05);
        if (burst > CONSENSUS_CHUNK_BURST) burst = CONSENSUS_CHUNK_BURST;
        if (credit >= burst) {
            count = (uint32_t)burst;
            s->sent_at = c->now;
        } else {
            count = (uint32_t)credit;
            s->sent_at += (double)count / rate;
        }
    }
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t left = s->size - s->offset;
        const uint32_t n = left < CONSENSUS_CHUNK ? left : CONSENSUS_CHUNK;
        purr_writer w = {c->packet, PURR_NET_MTU, 0, false, false};
        purr_write_u8(&w, 0x14);
        purr_write_u32(&w, s->boundary);
        purr_write_u32(&w, s->size);
        purr_write_u32(&w, s->offset);
        if (n) purr_write_bytes(&w, s->bytes + s->offset, n);
        send_packet(&c->desc.transport, c->desc.server, &w, &c->traffic);
        s->offset += n;
        if (s->offset == s->size) {
            if (s->passing && s->size) c->consensus->given = s->boundary;
            free(s->bytes);
            *s = (consensus_snapshot){0};
            break;
        }
        if (s->offset >= s->credit) break;
    }
}

// A message longer than a datagram comes in parts of its own bytes, each after a type: 0x8c when more follow and
// 0x8d for the last. False for a part that can't be; `*whole` once the message is there, in room->pieces.
static bool consensus_piece(purr_client *c, const uint8_t *data, uint32_t size, bool *whole)
{
    consensus_client *room = c->consensus;
    const uint32_t n = size - 1u;
    if (!n || n > CONSENSUS_PACKET - room->piece_bytes || (data[0] == 0x8d && !room->piece_bytes)) return false;
    if (!room->pieces) room->pieces = malloc(CONSENSUS_PACKET);
    if (!room->pieces) return false;
    memcpy(room->pieces + room->piece_bytes, data + 1, n);
    room->piece_bytes += n;
    *whole = data[0] == 0x8d;
    return true;
}

// ---- The tools' messages ----

// What one player's development tool says to another's (purr_session_share). The room passes each on to its player alone
// and keeps none, so no closed tick has it: 0x1b, the seat and a datagram of share_stream.h's, which comes as 0x90 with
// the sender's seat. 0x91 says whose machine has a tool. A relay from before says none has.
#define CONSENSUS_TOOLS_PER_SECOND 220.0 // Datagrams, some 256 KB: the room passes on twice that, and inputs share the link
#define CONSENSUS_TOOLS_BURST 8.0
#define CONSENSUS_TOOLS_AGAIN 0.25 // Seconds until one is sent again, past the link's round trip and the other's

static bool consensus_is_tools(const uint8_t *data, const uint32_t size)
{
    return size >= 2u && (data[0] == 0x90 || data[0] == 0x91);
}

static bool consensus_hear_tools(purr_client *c, const uint8_t *data, const uint32_t size)
{
    if (data[0] == 0x91) {
        uint64_t tools = 0;
        if (size > 1u + CONSENSUS_PLAYERS / 8u) return false;
        for (uint32_t i = 1; i < size; i++) tools |= (uint64_t)data[i] << (8u * (i - 1u));
        if (!c->seats) c->seats = calloc(CONSENSUS_PLAYERS, sizeof *c->seats);
        if (!c->seats) return true; // As with no tool of anyone's
        // Who left and came again starts anew, and so does what was on its way to them
        for (uint32_t p = 0; p < CONSENSUS_PLAYERS; p++) if (!(tools & consensus_bit(p))) share_free(&c->seats[p]);
        c->tools = tools;
        return true;
    }
    const uint32_t from = data[1];
    if (from >= CONSENSUS_PLAYERS) return false;
    if (!c->sharing || !c->seats || !(c->tools & consensus_bit(from))) return true;
    purr_reader r = {data, size, 2, false};
    on_share(&c->seats[from], &r, PURR_SHARE_BYTES);
    return true;
}

// The others in the match, whether they have a tool or not. Nobody in a room whose relay doesn't say who has.
static uint64_t consensus_others(const purr_client *c)
{
    if (!c->seats || !c->welcomed || c->state != PURR_SESSION_CONNECTED || c->player < 0) return 0;
    return c->consensus->active & ~consensus_bit((uint32_t)c->player);
}

// The stream with player `player`'s tool, from 1: NULL without one
static share_stream *consensus_tool(const purr_client *c, const uint32_t player)
{
    if (!player || player > CONSENSUS_PLAYERS || !c->seats || !c->welcomed || c->state != PURR_SESSION_CONNECTED
        || (int32_t)player - 1 == c->player || !(c->tools & consensus_bit(player - 1u))) return NULL;
    return &c->seats[player - 1u];
}

static void consensus_send_tools(purr_client *c)
{
    if (!c->seats || !c->tools) return;
    const double may = c->seats_may + (c->now - c->seats_at) * CONSENSUS_TOOLS_PER_SECOND;
    c->seats_may = may < CONSENSUS_TOOLS_BURST ? may : CONSENSUS_TOOLS_BURST;
    c->seats_at = c->now;
    const double again = CONSENSUS_TOOLS_AGAIN + 2.0 * c->consensus->trip;
    // One each in turn, so a long message to one holds nobody else's up
    for (uint32_t quiet = 0; quiet < CONSENSUS_PLAYERS && c->seats_may >= 1.0;) {
        const uint32_t p = c->seats_next++ % CONSENSUS_PLAYERS;
        share_stream *share = consensus_tool(c, p + 1u);
        uint8_t data[PURR_NET_MTU];
        purr_writer w = {data, CONSENSUS_PLAIN_PACKET, 0, false, false};
        purr_write_u8(&w, 0x1b);
        purr_write_u8(&w, (uint8_t)p);
        if (!share || !write_share(share, &w, CONSENSUS_PLAIN_PACKET, c->now, again)) {
            quiet++;
            continue;
        }
        quiet = 0;
        c->seats_may -= 1.0;
        send_packet(&c->desc.transport, c->desc.server, &w, &c->traffic);
    }
}

// ---- Packets ----

// What a player's machine tells others' outside the match (purr_session_send_packet), which the room keeps none of
// either. 0x1f: the types this machine hears. 0x20: the seats it's for, a bit each, its type and what it says, which comes
// to those of them who hear the type as 0x94 with the sender's seat. A relay that passes them on says 0x94 alone first.
static bool consensus_is_packet(const uint8_t *data, const uint32_t size)
{
    return size && data[0] == 0x94;
}

static bool consensus_hear_packet(purr_client *c, const uint8_t *data, const uint32_t size)
{
    if (size == 1u) { // The relay's own word, of each connection to it: it knows nothing yet of what this machine hears
        c->relay_packets = true;
        c->packets_said = 0;
        return true;
    }
    purr_reader r = {data, size, 1, false};
    const uint32_t from = purr_read_u8(&r), type = purr_read_u32(&r);
    if (r.failed || from >= CONSENSUS_PLAYERS || size - r.at > PURR_PACKET_BYTES) return false;
    if (c->welcomed && c->state == PURR_SESSION_CONNECTED) take_packet(c, (purr_player_id){from + 1u}, type, data + r.at, size - r.at);
    return true;
}

static void consensus_say_packet_types(purr_client *c)
{
    const packet_port *port = c->packets;
    if (!port || !c->relay_packets || !c->welcomed || c->state != PURR_SESSION_CONNECTED || c->packets_said == port->serial) return;
    uint8_t data[1u + 4u * PURR_PACKET_TYPES];
    purr_writer w = {data, sizeof data, 0, false, false};
    purr_write_u8(&w, 0x1f);
    for (uint32_t i = 0; i < port->type_count; i++) purr_write_u32(&w, port->types[i]);
    send_packet(&c->desc.transport, c->desc.server, &w, &c->traffic);
    c->packets_said = port->serial;
}

static void consensus_send_packet(purr_client *c, const uint32_t type, const purr_player_id *to, const uint32_t count,
                                  const uint8_t *bytes, const uint32_t size)
{
    uint64_t seats = to ? 0u : c->consensus->active;
    for (uint32_t i = 0; to && i < count; i++) {
        if (to[i].id && to[i].id <= CONSENSUS_PLAYERS) seats |= consensus_bit(to[i].id - 1u);
    }
    seats &= c->consensus->active & ~consensus_bit((uint32_t)c->player);
    if (!seats) return;
    uint8_t data[1u + 8u + 4u + PURR_PACKET_BYTES];
    purr_writer w = {data, sizeof data, 0, false, false};
    purr_write_u8(&w, 0x20);
    purr_write_u64(&w, seats);
    purr_write_u32(&w, type);
    purr_write_bytes(&w, bytes, size);
    send_packet(&c->desc.transport, c->desc.server, &w, &c->traffic);
}

static bool consensus_receive(purr_client *c, const uint8_t *data, uint32_t size)
{
    purr_reader r = {data, size, 0, false};
    const uint8_t type = purr_read_u8(&r);
    consensus_client *room = c->consensus;
    if (!c->welcomed && !room->replay && !room->waits && type == CONSENSUS_TRIP) {
        // The adapter's own word, before the welcome: how many milliseconds the relay took to answer its hello
        const uint32_t ms = purr_read_u32(&r);
        if (r.failed || r.at != r.size) return false;
        room->trip = (ms < 10000u ? ms : 10000u) / 1000.0;
        c->ping_ms = ms < 10000u ? ms : 10000u;
        return true;
    }
    if (!c->welcomed && !room->replay && !room->waits && type == CONSENSUS_ENTERED) {
        // Its word too: the opening this machine has is nobody's, and none of it went
        if (r.at != r.size) return false;
        free(room->said);
        room->said = NULL;
        room->uploaded = 0;
        room->entered = true;
        return true;
    }
    if (!c->welcomed && !room->replay && !room->waits) return type == 0x80 && consensus_welcome(c, &r);
    if (type == 0x85 && room->paged && !room->sealed) return consensus_offer(c, &r);
    if (room->paged && room->replay && !c->heard_tick) {
        // The relay starts this player over from another world, or tells them why it can't. Either comes
        // whenever it does: a world that passes through has readers saying how far they got, not asking.
        if (type == 0x80) return consensus_again(c, &r);
        if (type == 0x89 && size <= 2) return consensus_refused(c, size == 2 ? data[1] : CONSENSUS_REFUSED_DISAGREE);
        if (type == 0x88 && size == 1) {
            consensus_already_ended(c);
            return true;
        }
        if (room->snapshot.bytes) return type == 0x86 && consensus_chunk(c, &r);
        if (room->replayed == room->history && room->handoff != CONSENSUS_LIVE) {
            if (!room->pulling || type != 0x87) return false;
            room->pulling = false;
            return consensus_extend(c, &r);
        }
        if (room->replayed == room->asked && room->replayed < room->history) return false;
    }
    if (room->replayed < room->history) return type == 0x81 && consensus_frame(c, &r, true, false);
#if !defined(PURR_CONSENSUS_FIXED_TEST) && !defined(PURR_CONSENSUS_PLAIN_TEST)
    // The first live packet selects the envelope for this connection.
    // Strip the private hint before hashing, even on a ready handoff.
    const bool told = type == 0x92 && room->early;
    if (type == 0x82 || (type == 0x8a && room->paged) || told) {
        const uint8_t live = told ? 0x8a : type;
        if (room->sealed || (room->lead.live && room->lead.live != live)) return false;
        room->lead.live = live;
        if (live == 0x8a) room->lead.margin = purr_read_u8(&r);
        return !r.failed && consensus_frame(c, &r, false, told);
    }
#else
    if (type == 0x82) return consensus_frame(c, &r, false, false);
#endif
    if (type == 0x93 && room->early && c->heard_tick) return consensus_hear_early(c, &r);
    if (type != 0x83 || room->sealed || c->heard_tick != room->limit || size != 33u) return false;
    if (!room->paged) purr_sha256_end(&room->record, room->chain);
    room->sealed = !memcmp(data + 1, room->chain, sizeof room->chain);
    return room->sealed;
}

static void consensus_send(purr_client *c, uint8_t kind, uint32_t number, const uint8_t *data, uint32_t n)
{
    uint8_t packet[5 + CONSENSUS_INLINE];
    purr_writer w = {packet, sizeof packet, 0, false, false};
    purr_write_u8(&w, kind);
    if (kind != 0x01) purr_write_u32(&w, number);
    if (n) purr_write_bytes(&w, data, n);
    send_packet(&c->desc.transport, c->desc.server, &w, &c->traffic);
}

// Say goodbye once before closing an open room's transport. If nobody's
// connection was lost, the empty room can close and keep its inputs.
// An older relay ignores the byte.
static void consensus_farewell(purr_client *c)
{
    consensus_client *room = c ? c->consensus : NULL;
    if (room && !room->away && c->state != PURR_SESSION_OFFLINE) room->left = true;
    if (!room || !room->hello || room->away || room->finished || c->state == PURR_SESSION_OFFLINE) return;
    uint8_t packet[1];
    purr_writer w = {packet, sizeof packet, 0, false, false};
    purr_write_u8(&w, 0x19);
    send_packet(&c->desc.transport, c->desc.server, &w, &c->traffic);
}

// What a client that lost its room keeps to come back with: the world it hadn't used to come back yet, or its
// verified world of the last 300th tick whose chain it heard. Nothing once its player went on purpose or the
// match ended.
static consensus_world consensus_take(purr_client *c)
{
    consensus_client *room = c ? c->consensus : NULL;
    consensus_world kept = {0};
    if (!room || room->left || room->finished) return kept;
    if (room->claim.world) {
        kept = room->claim;
        room->claim = (consensus_world){0};
        return kept;
    }
    const uint32_t at = (room->retained_tick / CONSENSUS_CHECKPOINT_INTERVAL) & 1u;
    if (!room->retained || !room->retained_tick || room->mark_ticks[at] != room->retained_tick) return kept;
    kept = (consensus_world){.world = room->retained, .tick = room->retained_tick, .hash = room->retained_hash};
    memcpy(kept.chain, room->marks[at], sizeof kept.chain);
    room->retained = NULL;
    return kept;
}

static void consensus_world_free(const purr_game *g, consensus_world *w)
{
    free_world(g, w->world);
    free(w->world);
    *w = (consensus_world){0};
}

static void consensus_invalid(purr_client *c)
{
    copy_message(c->message, "Invalid consensus welcome, checkpoint, tick or digest. Check the room protocol and build.",
                 PURR_MESSAGE_BYTES - 1u);
    go_offline(c, PURR_DISCONNECT_FAILED);
}

// The opening's commands, the first of this player's
static bool consensus_say_opening(purr_client *c)
{
    const consensus_client *room = c->consensus;
    uint32_t at = 0, n = 0, number = 0;
    for (const uint8_t *data; (data = consensus_opening_next(c->desc.game, room->said, &at, &n)) != NULL;) {
        uint8_t tagged[CONSENSUS_INLINE] = {CONSENSUS_OPENING, CONSENSUS_OPENING};
        if (n > sizeof tagged - 3u) {
            copy_message(c->message, "The match's opening has a command that's too big for a Consensus room (252 bytes at most). "
                         "Send it once the match has started.", PURR_MESSAGE_BYTES - 1u);
            go_offline(c, PURR_DISCONNECT_FAILED);
            return false;
        }
        memcpy(tagged + 2, data, n);
        consensus_send(c, 0x11, ++number, tagged, n + 2u);
    }
    return true;
}

static void consensus_update(purr_client *c)
{
    consensus_client *room = c->consensus;
    if (room->finished) {
        go_offline(c, PURR_DISCONNECT_ENDED);
        return;
    }
    if (!room->hello) {
        consensus_send(c, 0x01, 0, purr_game_simulation(c->game), 32);
        room->hello = true;
        // Back from a lost connection with the world it had: the relay starts it there if that's this room's.
        // A relay from before says nothing of it.
        if (room->claim.world) {
            uint8_t said[8 + 32];
            purr_writer w = {said, sizeof said, 0, false, false};
            purr_write_u64(&w, room->claim.hash);
            purr_write_bytes(&w, room->claim.chain, sizeof room->claim.chain);
            consensus_send(c, 0x1a, room->claim.tick, said, w.size);
        }
        if (room->says && !consensus_say_opening(c)) return;
    }
    const purr_transport *t = &c->desc.transport;
    uint8_t data[PURR_NET_MTU];
    purr_address from;
    uint32_t size = 1;
    uint32_t heard = 0;
    const uint64_t began = c->desc.now_ns && !c->welcomed ? c->desc.now_ns() : 0u;
    if (room->missed) consensus_missed_begin(room);
    while (!room->agreed && (!c->heard_tick || c->heard_tick - (room->replay ? room->history : c->verified) < c->w.history)) {
        if (room->replay && !c->heard_tick) {
            if (!consensus_catch_up(c, began, false)) return;
            if (!consensus_reads_on(c, began, heard)) break;
        }
        size = t->receive(t->self, &from, data, sizeof data);
        if (!size) break;
        if (!purr_address_equal(from, c->desc.server)) continue;
        if (size == 5u && data[0] == CONSENSUS_WAITING) { // The adapter's own word
            purr_reader word = {data, size, 1, false};
            room->waiting = purr_read_u32(&word);
            continue;
        }
        if (from.kind != PURR_ADDRESS_LOOPBACK) c->traffic.received += size;
        if (size <= sizeof data && (consensus_is_packet(data, size) || (consensus_is_tools(data, size) && !room->piece_bytes))) {
            // Between any two messages of the match, whatever it waits for. Packets may go beside them all, on a way of
            // their own, and so come between the parts of one too.
            if (!(data[0] == 0x94 ? consensus_hear_packet(c, data, size) : consensus_hear_tools(c, data, size))) {
                consensus_invalid(c);
                return;
            }
            c->last_heard = c->now;
            continue;
        }
        bool valid = size <= sizeof data;
        const uint8_t *message = data;
        if (valid && (data[0] == 0x8c || data[0] == 0x8d || room->piece_bytes)) {
            // Nothing comes between the parts of one message.
            bool whole = false;
            valid = (data[0] == 0x8c || data[0] == 0x8d) && consensus_piece(c, data, size, &whole);
            if (valid && !whole) {
                c->last_heard = c->now;
                continue;
            }
            message = room->pieces;
            size = room->piece_bytes;
            room->piece_bytes = 0;
        }
        if (room->replay && !c->heard_tick) heard++;
        if (!valid || !consensus_receive(c, message, size)) {
            consensus_invalid(c);
            return;
        }
        if (c->state == PURR_SESSION_OFFLINE) return;
        c->last_heard = c->now;
    }
    if (room->replay) {
        room->missed->drained = !size;
        if (!consensus_catch_up(c, began, true)) return;
    }
    if (room->agreed) {
        c->last_heard = c->now; // It listens to nobody till the build is in
        if (consensus_changes(c) && c->now - room->agreed_at > CONSENSUS_REBUILD_SECONDS) {
            copy_message(c->message, "The room changed the game's code and this machine couldn't take the change in. Start the "
                         "game again, then open a new room.", PURR_MESSAGE_BYTES - 1u);
            go_offline(c, PURR_DISCONNECT_FAILED);
            return;
        }
    }
    if (!room->sealed && c->now - c->last_heard > (c->welcomed || room->replay ? timeout_of(c->desc.game, c->desc.timeout) : 180.0)) {
        copy_message(c->message, "Lost the connection to the room. Join the same room to take your place in it again.",
                     PURR_MESSAGE_BYTES - 1u);
        go_offline(c, PURR_DISCONNECT_TIMED_OUT);
        return;
    }
    const bool arriving = room->replay && c->heard_tick && room->missed->rested;
    if (arriving) {
        // The complete prefix, preparation and first live join checked out.
        // Reconcile availability just as on arrival at a world snapshot.
        c->welcomed = true;
        drop_base(c);
        reset_view_correction(c);
        hear_arrived(c, room->replay, room->history);
        drop_had(c);
        adopt_world(c, room->replay, room->history);
        c->clock_start -= room->lead.extra * (0.5 / c->tick_rate);
        if (room->opening_size) consensus_adopt_opening(c);
        // A malformed game command still consumed its relay sequence. Gameplay
        // sequences come from the restored world, upload sequences from the wire.
        room->uploaded = room->received[c->player];
        consensus_missed_free(c);
        room->replay = NULL;
        consensus_let_claim_go(c); // A world from elsewhere, or one it was given instead
        consensus_take_told(c);
    }
    if (!c->welcomed) return;
    // The relay warms up before its first tick, even with just the creator.
    // Supply the initial lead without timing the warmup from our own clock.
    if (!c->heard_tick) c->clock_start = c->now - room->lead.extra * (0.5 / c->tick_rate);
    if (!arriving) inputs_first(c);
    play_timed(c, arriving ? room->history + 1u : 0u);
    if (c->need_snapshot || (arriving && c->verified <= room->history)) {
        if (arriving && c->desc.events) purr_event_log_clear(c->desc.events);
        copy_message(c->message, "Unable to apply a closed consensus tick. Rejoin with a matching build.", PURR_MESSAGE_BYTES - 1u);
        go_offline(c, PURR_DISCONNECT_FAILED);
        return;
    }
    // Neither presentation timeline can interpolate from the old roster.
    if (arriving && c->first_tick <= room->history) c->first_tick = room->history + 1u;
    if (((c->verified || c->game->uses_finish) && c->game->ended && c->game->ended(world_at(c, c->verified))) ||
        (room->sealed && c->verified == room->limit)) {
        // The relay runs no game code. Without a farewell a verified early
        // finish looks like a lost connection and the relay drops the recording.
        if (!room->sealed && c->verified < room->limit) consensus_farewell(c);
        // Keep the final world and its verified handlers for this frame.
        c->verified_view = (double)c->verified;
        c->ahead = c->verified;
        room->finished = true;
        return;
    }
    consensus_send_inputs(c);
    consensus_say_build(c);
    consensus_say_edits(c);
    confirm_commands(c);
    for (uint32_t i = 0; i < c->commands.count; i++) {
        pending_command *cmd = &c->commands.items[i];
        if (cmd->uploaded) continue;
        if (consensus_on_way(c) >= PURR_COMMAND_PENDING) break; // The room takes no more of one player's at once
        consensus_send(c, 0x11, ++room->uploaded, cmd->data, cmd->size);
        cmd->uploaded = true;
    }
    if (room->snapshot.boundary) consensus_upload(c);
    // Every tick run is said something of. One that waits for its new code runs none.
    if (room->agreed && c->now - room->here_at >= CONSENSUS_HERE_SECONDS) {
        purr_writer w = {c->packet, PURR_NET_MTU, 0, false, false};
        purr_write_u8(&w, 0x21);
        send_packet(&c->desc.transport, c->desc.server, &w, &c->traffic);
        room->here_at = c->now;
    }
    adjust_delay(c);
}

// Before the old build's worlds go: the one kept for a player who joins is among them
static void consensus_drop_retained(purr_client *c)
{
    consensus_client *room = c->consensus;
    free_world(c->game, room->retained);
    free(room->retained);
    room->retained = NULL;
    room->retained_tick = 0;
}

// `g` took over, with the client's worlds and buffers its own by now: from the verified world on every tick is its. With
// `another` simulation than ran, which is at the tick everyone agreed on, what follows depends on the closed ticks and
// the world alone. Whether the data layout changed isn't asked: that may differ from machine to machine, by the parts of
// a game no other sees.
static void consensus_rebuilt(purr_client *c, const purr_game *g, const bool another)
{
    consensus_client *room = c->consensus;
    if (another) {
        consensus_run(c, g);
    } else {
        // The same inputs in the same layout, so the ones heard stay
        uint8_t *past = room->past;
        uint8_t sizes[CONSENSUS_PAST][CONSENSUS_PLAYERS];
        memcpy(sizes, room->past_sizes, sizeof sizes);
        room->past = NULL;
        consensus_run(c, g);
        free(room->past);
        room->past = past;
        memcpy(room->past_sizes, sizes, sizeof sizes);
    }
    // The old build's predictions aren't what this one would do: no tick of them stands
    reset_view_correction(c);
    c->ahead = c->verified;
    c->let_go = c->input_guessed = c->far_from = UINT32_MAX;
    c->skipped_from = c->skipped_to = 0u;
    c->miss_streak = 0u;
    c->stale_pending = false;
    c->stale_ticks = 0u;
    if (!another) {
        consensus_take_told(c); // The others play the same
        return;
    }

    room->agreed = room->offers = room->takes_back = false;
    room->changed = true;
    room->ready = room->told = room->rebuilt = 0;
    consensus_edits_rebuilt(room);
    if (!consensus_players_of(c, world_at(c, c->verified))) {
        copy_message(c->message, "The game's new code can't read the players of this room. Open a new room.", PURR_MESSAGE_BYTES - 1u);
        go_offline(c, PURR_DISCONNECT_FAILED);
        return;
    }
    // Nobody takes this machine's inputs already sent, itself included, nor its commands on the way, which go again
    for (uint32_t i = 0; i < c->w.inputs; i++) c->input_tick[i] = UINT32_MAX;
    c->sampled_from = c->sampled;
    for (uint32_t i = 0; i < c->commands.count; i++) c->commands.items[i].uploaded = false;
    uint8_t said[6] = {CONSENSUS_OPENING, CONSENSUS_REBUILT};
    purr_writer w = {said, sizeof said, 2, false, false};
    purr_write_u32(&w, c->sampled);
    consensus_send(c, 0x11, ++room->uploaded, said, sizeof said);
    // The adapter's own: coming back to this room, this build is the one to say it was opened with (consensus.c)
    uint8_t note[33] = {0x03};
    memcpy(note + 1, purr_game_simulation(g), 32);
    purr_writer to = {note, sizeof note, sizeof note, false, false};
    send_packet(&c->desc.transport, c->desc.server, &to, &c->traffic);
}
