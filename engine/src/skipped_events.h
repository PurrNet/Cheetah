#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/events.h"
#include "purr/net.h"
#include "purr/session.h"

// What handlers that wait for confirmation (`Verified`) hear of the ticks a machine never ran. One that falls further
// behind than the server keeps ticks for is sent the world again, and goes on from there: the events of the ticks
// between go with that world, each once, in the order the match had them.
//
// A server keeps them from the first tick that some player it sent a world hasn't confirmed, in a game that has such
// handlers (purr_game.verified_event): a few ticks of them, as long as its players keep up.

// The most of them that go with a world, in bytes as they're packed: the newest, and the world's message says how many
// were left out. Four seconds of a match of 200 movers that sends an event a tick or fewer are 3 to 6 KB, at seven a
// tick 24 to 52 KB, at twenty 59 to 137 KB. This is the datagrams of one update.
#define SKIPPED_MOST (64u * 1024u)
// ...and the most a server keeps of them, as ticks record them: a player who is silent for longer than the ticks are
// kept has them kept meanwhile, which a game can have last an hour (its timeout)
#define SKIPPED_KEPT (8u * SKIPPED_MOST)

// How many of a tick's events weren't kept, or don't go with a world. No more than SKIPPED_TICKS of these, a minute's:
// then every two ticks' are one, the later's, and after another minute every four, so an hour's are of two seconds each.
// A machine that ran the first of them counts those too.
#define SKIPPED_TICKS 4096u
typedef struct skipped_gone { uint32_t tick, count; } skipped_gone;

typedef struct skipped_events {
    purr_event_log log; // Each stamped with its session's tick, and a tick's rows after its events
    uint32_t at;        // Where the first that's still kept is in it
    skipped_gone *gone; // By tick, all older than what's kept: room for SKIPPED_TICKS, or NULL
    uint32_t gone_count;
    uint32_t gone_each; // Each is of so many ticks, by their number
} skipped_events;

// Adds what such handlers take of `log` from `at` on, which `tick` recorded. Past SKIPPED_KEPT the oldest go.
void purr_skipped_keep(skipped_events *k, const purr_game *g, const purr_event_log *log, uint32_t at, uint32_t tick);
// Every player has the ticks before `tick`: their events go.
void purr_skipped_let_go(skipped_events *k, uint32_t tick);
void purr_skipped_free(skipped_events *k);

// Writes what goes in front of the world of `world_tick` for a player who has every tick before `from`: the newest
// events since that fit, and how many of each tick don't. Nothing is written where there's nothing to tell it.
void purr_skipped_pack(const skipped_events *k, const purr_game *g, uint32_t from, uint32_t world_tick, purr_writer *out);

// Reads that off the front of `*data` (`*size` bytes), which are the world's alone after it: false where it isn't one.
// `log`: the events, to free. `left_out`: how many weren't sent, or can't be read, of the ticks from `from` on, the
// first that this machine hasn't run: by now it may have run some the server didn't know of.
bool purr_skipped_read(const purr_game *g, const uint8_t **data, uint32_t *size, uint32_t world_tick, uint32_t from,
                       purr_event_log *log, uint32_t *left_out);
