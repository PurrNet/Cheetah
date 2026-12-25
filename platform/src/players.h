#pragma once

// A run of several players with no window (purr_headless_desc.players, which
// is purr/run.h's --players): each player is a process of its own, as on
// another machine, and the run's network is made up as its time and its
// devices are. Nothing of this machine's is in it: no port, no relay, no clock.
//
// The first player's process starts the others, as copies of itself, and is
// the one they all talk to. They go a frame at a time, together: once a frame
// drew, each says what it sent in it, and has what the others sent, which its
// next frame reads. So a datagram takes a frame each way, the same in every
// run, in the same order (by player, then as it was sent): a run of several
// repeats as a run of one does.
//
// On that network a player's match is in a room, as on the real one, whose
// code is the player's own: six of a letter, `AAAAAA` for the first,
// `BBBBBB` for the second, and on through PURR_ROOM_CODE_LETTERS' letters and
// then its digits. A room nobody opened says so at once, as the relay does.
// An address reaches the first player whose match is open on its port: its
// host says nothing there.
//
// The transports and what a host asks of them are in purr/platform.h
// (purr_platform_players and what follows it).

#include <stdbool.h>
#include <stdint.h>

#include "purr/platform.h"

#define PURR_PLATFORM_PLAYERS_MOST 32u // A room's code has that many characters to say whose it is

// What `desc` says of the run, before its script is read: how many players it
// has, and which this is (purr_platform_players and purr_platform_player from
// then on). Nothing starts yet.
void purr_platform_players_configure(const purr_headless_desc *desc);

// The first player starts the others; another one finds the first. Ends the
// program, having said why, when it can't.
void purr_platform_players_start(void);

// Once frame `frame` drew, unless it was the run's last: what this player sent
// in it goes to the others, and what they sent comes. PURR_KEEP_RUNNING, or
// the run's exit code when it ends here: another player's process ended,
// which the first says.
int purr_platform_players_step(uint32_t frame);

// The run's end, where this player's would end with `code`: the first waits
// for the others, and its exit code is the run's, the first that isn't 0.
int purr_platform_players_finish(int code);

// Interactive runs: broadcast the first player's command, then acknowledge
// its completion on every player before reporting success to the controller.
// Done also carries one player's answer to the first: `reply` is this
// player's (NULL for none), and the first gets player `from`'s in `answer`,
// terminated (empty where there's none, or it doesn't fit `capacity`).
bool purr_platform_players_control(char *line, size_t capacity);
#define PURR_ANSWER_MOST 0x3FFFFFFu // The most bytes an answer has, with its end: a byte under 64 MiB
bool purr_platform_players_control_done(bool *ok, const char *reply, uint32_t from, char *answer, size_t capacity);

// A script's `leave`, `drop` and `rejoin` lines for this player, at the
// frame they're polled in (script.c): leave and rejoin wait for the host
// (purr_platform_players_action); a drop silences this player's ends at once,
// both ways, and a rejoin lets them speak again.
void purr_platform_players_leave(void);
void purr_platform_players_drop(void);
void purr_platform_players_rejoin(void);

// Where a file of this player's goes: `path` with the player's number before
// its extension (fight-2.png) in a run of more than one, and `path` otherwise.
// Memory of the caller's.
char *purr_platform_players_file(const char *path);
