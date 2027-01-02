#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/entity.h"

// What happened in a match, for this machine's local handlers to hear
// (`local event(Hit hit) ShowHit(...)`): the events a
// tick sent, recorded beside the world and never hashed or packed with it.
// Visibility sessions can send validated, recipient-filtered genuine
// lifecycle records separately. Ordinary custom-event logs stay local.
//
// A tick records what local handlers take into a log (purr_event_log), when
// it's given one: each event as its turn left it, with what its handlers read
// of the entity it was sent to and of the match's singletons, so a handler
// still has them once the entity is gone. A frame's local state takes the log
// and runs the handlers, before its views.
//
// A client runs ticks again when a prediction went wrong, and hears each event
// once all the same: it remembers what each tick it hasn't had confirmed
// delivered (purr_hearing). An event a tick sends again stays silent; one only
// the corrected tick has is heard then, late; one the correction took away
// isn't taken back. Handlers of `verified` events hear a tick's once, when the
// server confirmed it.

// Which handlers an event is for.
#define PURR_HEARD_PREDICTED 1u // Those that hear a tick as this machine ran it
#define PURR_HEARD_VERIFIED 2u  // Those that hear it once the server confirmed it
// In `wants`, beside those: some handler of the event reads rows its tick
// recorded (PURR_HEARD_ROWS)
#define PURR_HEARD_READS_ROWS 4u
// Availability has no game-authored payload. Replay may discover additional
// listeners for the same entity, which must be delivered individually.
#define PURR_HEARD_AVAILABILITY 8u
// Genuine match EarlySpawned/Destroyed, whose authoritative state can be journaled
// separately from the client's guessed tick.
#define PURR_HEARD_LIFECYCLE 16u
// Custom or [Shown] match event journaled per permitted recipient by a
// state-hiding server so verified/local handlers never drop across multi-tick repairs.
#define PURR_HEARD_JOURNALED 32u
// In a sharded game, sent to the match for every machine to hear: on another
// shard, which told this one, `same` being which of those that one told it is
// (purr_shard_told_id) and `purr_pad` a hash of its fields, or on this one,
// which tells the others, `purr_pad` being which of those it tells it is.
// So a machine that follows several shards hears it once (purr/shard_client.h).
#define PURR_HEARD_TOLD 64u
#define PURR_HEARD_TELLS 128u
// In those records' purr_pad: a region's code sent it, not the root's
#define PURR_HEARD_NEAR 0x80000000u
#define PURR_HEARD_NUMBER 0xFFFFFFFu // The number's bits

// Not an event, in `event`: rows a tick recorded for its events' handlers,
// like the entities a handler's query goes through (`query (Body body, with
// Fighter) fighters`), as the tick left them. Once for the tick, however many
// of its events read them: after the tick's events in a log, and wherever one
// that reads rows goes, they go too. `handlers` says which rows, by the
// game's numbering, `same` how many, and they follow the purr_heard.
#define PURR_HEARD_ROWS 0xFFFFu
// Private authoritative visibility metadata: an entity was permitted at its
// genuine destruction. No payload or listener bits. A local delivery log may
// carry it for generated frame-availability reconciliation, never game handlers.
#define PURR_HEARD_DESTROYED_CAUSE 0xFFFEu

// An event in a log. After it come the event's own value and what its handlers
// read, as the game's generated code lays them out.
typedef struct purr_heard {
    uint32_t size;      // Its bytes in the log, what follows it included: a multiple of 8
    uint32_t tick;      // The tick that sent it
    uint16_t event;     // Which event, by the game's numbering
    uint8_t wants;      // The handlers the game has for it: PURR_HEARD_PREDICTED, PURR_HEARD_VERIFIED, and the marks above
    uint8_t as;         // In what a frame takes: which of them it's for. 0, straight from a tick, is both
    uint32_t purr_pad;  // 0, but as PURR_HEARD_TOLD and PURR_HEARD_TELLS say: a log's bytes are compared
    purr_entity target; // The entity it was sent to, or null: the world
    uint64_t handlers;  // A bit for each local handler of the event that runs for that entity
    uint64_t same;      // A hash of its fields: with its tick, its event and its entity, what makes it the same event (but PURR_HEARD_TOLD)
} purr_heard;

// What a TOLD record keeps of the hash of its event's fields
static inline uint32_t purr_heard_fold(const uint64_t same)
{
    return (uint32_t)(same ^ (same >> 32)) & ~PURR_HEARD_NEAR;
}

typedef struct purr_event_log {
    uint8_t *bytes;
    uint32_t size;       // Bytes of events in it
    uint32_t capacity;
    uint32_t count;      // Events in it
    uint32_t waited;     // Updates begun since its host last took what's in it (purr_event_log_waits)
    // Whose events they are: a build of a game lays out what follows a
    // purr_heard its own way, so another build's are of no use to it.
    uint32_t build;
    // A session's: its host takes what's in it (purr_session_events). Nothing
    // is recorded for a host that doesn't.
    bool taken;
    // A player's journal of a tick (purr_game.tick_client_events): it has what no player's machine sends itself (a
    // scene's preparation), as the session says of it. The tick of a game's own never does
    bool apart;
    // ...and it has something a player's command led to, which the machine of a player who isn't told of that command
    // doesn't send itself
    bool commanded;
    // ...where none of its host's handlers waits for confirmation now (purr_session_hears_verified)
    bool unconfirmed;
    // It's for handlers that wait for confirmation alone: a tick records nothing into it that none of those takes
    // (a server's, for players who are sent the world again: purr_game.verified_event)
    bool verified;
} purr_event_log;

// A new event at the end, zeroed but for its size, with room for `size` bytes
// in all. `build` says whose it is: a log with another build's is emptied
// first.
purr_heard *purr_event_log_push(purr_event_log *log, uint32_t size, uint32_t build);

// The event at `*at`, which moves on to the one after it, or NULL at the end.
// Start from 0.
static inline const purr_heard *purr_event_log_next(const purr_event_log *log, uint32_t *at)
{
    if (*at >= log->size) return NULL;
    const purr_heard *heard = (const purr_heard *)(log->bytes + *at);
    *at += heard->size;
    return heard;
}

// The event just pushed takes `size` bytes in all, no more than it was pushed
// with: what's past them is the log's again.
void purr_event_log_trim(purr_event_log *log, purr_heard *heard, uint32_t size);

// The rows numbered `rows` that the tick of `heard` recorded for its handlers,
// or NULL: the first after it in the log for the same handlers, which are its
// run's, as a tick's rows come after its events. Those heard as predicted and
// those heard as confirmed may take turns (a server's journal). `at` is where
// `heard` ends.
static inline const purr_heard *purr_event_log_rows(const purr_event_log *log, uint32_t at, const purr_heard *heard,
                                                    const uint64_t rows)
{
    for (const purr_heard *next; (next = purr_event_log_next(log, &at));) {
        if (next->tick != heard->tick) return NULL; // Another run's from here on
        if (next->event == PURR_HEARD_ROWS && next->handlers == rows && next->as == heard->as) return next;
    }
    return NULL;
}

// How many rows of `size` bytes each `rows` holds, a PURR_HEARD_ROWS record or
// NULL: none when it's not as big as it says.
static inline uint32_t purr_heard_row_count(const purr_heard *rows, const uint32_t size)
{
    if (!rows || rows->same > (rows->size - sizeof *rows) / (size ? size : 1u)) return 0u;
    return (uint32_t)rows->same;
}

// A copy of `heard`, one of `from`'s, at the end of `to`, for the handlers
// `as` says.
void purr_event_log_copy(purr_event_log *to, const purr_event_log *from, const purr_heard *heard, uint8_t as);

// Everything in `from` goes to the end of `to`, in order, and `from` is left
// empty (take) or as it is (add).
void purr_event_log_take(purr_event_log *to, purr_event_log *from);
void purr_event_log_add(purr_event_log *to, const purr_event_log *from);

// Empties it, keeping its memory.
void purr_event_log_clear(purr_event_log *log);

// Updates whose events a log keeps for a host that stopped taking them (a
// session's): past that, it's emptied and nothing more is recorded until the
// host asks again. However many ticks one update catches up on, a host that
// takes what each brings hears them all.
#define PURR_HEARD_UPDATES 1024u

// An update begins whose events go in `log`.
void purr_event_log_waits(purr_event_log *log);
void purr_event_log_free(purr_event_log *log);

// ---------------------------------------------------------------------------
// What a client remembers of the ticks it ran and hasn't had confirmed.

// An event a tick delivered to the handlers that hear it as predicted.
typedef struct purr_heard_mark {
    uint64_t same;
    purr_entity target;
    uint16_t event;
    bool met; // The tick's run so far sent it again
    uint64_t handlers; // Availability listeners already delivered for this identity
} purr_heard_mark;

typedef struct purr_heard_tick {
    uint32_t tick;
    bool used;
    purr_event_log run; // What its last run sent, for the handlers that hear it once it's confirmed
    // Where the match hides state: what its last run recorded for this machine's player as the server journals a
    // tick for each (purr_game.tick_own_events), and whether that run was recorded at all
    purr_event_log own;
    bool owned;
    purr_heard_mark *marks;
    uint32_t count;
    uint32_t room;
} purr_heard_tick;

typedef struct purr_hearing {
    purr_heard_tick *ticks; // By tick % ring
    uint32_t ring;
    purr_event_log fresh;   // The run being recorded
    purr_event_log *out;    // What its host takes, or NULL: nobody listens
} purr_hearing;

// `ring`: at least the ticks it can be ahead of the last confirmed one, plus one.
void purr_hearing_init(purr_hearing *h, uint32_t ring, purr_event_log *out);
void purr_hearing_free(purr_hearing *h);
// Before a run of `tick`: the log to record it into, or NULL when nobody
// listens (the tick then runs as any other).
purr_event_log *purr_hearing_begin(purr_hearing *h, uint32_t tick);
// Where the run about to begin records what the server would journal of
// `tick` for this machine's player (purr_game.tick_own_events), after
// purr_hearing_begin gave a log.
purr_event_log *purr_hearing_own(purr_hearing *h, uint32_t tick);
// ...and what the tick's last run recorded there, or NULL where it recorded
// nothing, as nobody listened.
purr_event_log *purr_hearing_owned(const purr_hearing *h, uint32_t tick);
// After it: what it sent that the tick hadn't delivered yet goes out, as
// predicted.
void purr_hearing_end(purr_hearing *h, uint32_t tick);
// The server confirmed `tick` as it last ran: what that run sent goes out, as
// verified, and the tick is forgotten.
void purr_hearing_confirm(purr_hearing *h, uint32_t tick);
// A world came for `tick`: the ticks before it never were confirmed one by
// one, and are forgotten. Those from it on run again, and stay.
void purr_hearing_skip_to(purr_hearing *h, uint32_t tick);
// Another build of the game runs the ticks from now on: what the last one
// recorded is of no use to it. What each tick delivered stays, so the ticks
// it runs again still stay silent.
void purr_hearing_rebuilt(purr_hearing *h);
