#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/events.h"
#include "purr/net.h"

// A player's journal of a tick, or of the ticks a repair goes over (purr/events.h), as sessions send it: the same
// records byte for byte once unpacked, in a tenth to a quarter of their size.
//
// A record is eight-byte words: its header (purr_heard) and what follows. Each goes as what differs from the last
// record of its event in the log, so what a game's events have in common goes once, and a word the log had lately (an
// entity hit twice, or hit and then destroyed) as where it was: a byte. The hash of its event's fields
// (purr_game.client_event_same) isn't sent.

// A record's `same`, from what follows its header, or NULL: it can't be told. See purr_game.client_event_same.
typedef uint64_t purr_event_same(const purr_heard *heard);

// Adds `log` to `out`. `tick`: the tick its first record is most likely of, which the reader knows too.
void purr_events_pack(purr_writer *out, const purr_event_log *log, uint32_t tick, purr_event_same *same);

// The records of `size` packed bytes (to free(), `*count` bytes of them), or NULL where they aren't any: bytes that
// came over a network are what they are, and purr_game.check_client_events says whether the records are the game's.
// Never more than 32 times what was read.
uint8_t *purr_events_unpack(const uint8_t *data, uint32_t size, uint32_t tick, purr_event_same *same,
                            uint32_t *count);

// What two machines compare in place of a journal: 32 bits of a hash of its records.
uint32_t purr_events_digest(const purr_event_log *log);
