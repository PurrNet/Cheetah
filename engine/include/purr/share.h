// One machine's edits in every development tool of its match, the host's, or in a room with no host any player's: who can
// take one, asking those who weren't asked, and the moment every machine has it, over the match's own connections
// (purr_session_share). In a room with no host the last save counts, and the players agree on the tick it goes in at
// (purr_session_rebuild). A game there that no tool runs holds up no edit. One of these is beside each machine's session, and its tool (an editor, a dev server) only builds, asks its person and puts builds in: what it is
// told comes out of purr_share_next, what it did goes in with purr_share_say. Nothing here runs or reads what is sent.
// purr/embed.h gives it to other programs.

#ifndef PURR_SHARE_H
#define PURR_SHARE_H

#include <stdbool.h>
#include <stdint.h>

#include "purr/session.h"

typedef struct purr_share purr_share;

#define PURR_SHARE_IDENTITY 64u // A build's simulation (purr_game_simulation), as hex
#define PURR_SHARE_ROOM 'r' // Whose edits go into a match, after HOLD's: everyone's, in a room with no host...
#define PURR_SHARE_HOST 'h' // ...this machine's, which hosts it...
#define PURR_SHARE_GUEST 'g' // ...or its host's, and none of this machine's

// Whether this machine runs the host's edits, as its person answered
typedef enum purr_share_answer { PURR_SHARE_UNASKED = 0, PURR_SHARE_YES = 1, PURR_SHARE_NO = 2 } purr_share_answer;

// What the tool is told
typedef enum purr_share_event {
    // Others are in this host's match, or the host of the joined one has a tool: from now on the match runs only builds
    // it is told to put in (SWAP), and not the project's as they come. The text is the simulation that runs, as hex:
    // what edits are changes to, and whose go in: PURR_SHARE_ROOM, PURR_SHARE_HOST or PURR_SHARE_GUEST.
    PURR_SHARE_HOLD = 1,
    // ...and no longer: alone again, or out of the match, which is told with no HOLD before it too. The project's newest
    // build is the match's.
    PURR_SHARE_RELEASE = 2,
    // The host has an edit: ask the person, and say ACCEPT or DECLINE. Once a match at most.
    PURR_SHARE_ASK = 3,
    // An edit to build: the simulation it has to come to, and after it the bytes its tool offered. With none after, it is a
    // build of this machine's own tool (purr_share_create's `machine`), or in a room one it has to get by itself: say
    // READY as soon as it has it. Else READY or FAILED.
    PURR_SHARE_BUILD = 4,
    // Every machine has it: put the build in, then say APPLIED, or FAILED. In a room with no host it goes in at the tick the
    // players agree on, and RUNS says so.
    PURR_SHARE_SWAP = 5,
    // The edit under way isn't taken in, or a newer one comes in its place: what was built for it goes. The text is its
    // simulation as hex, by which a tool knows its own from another's.
    PURR_SHARE_DROP = 6,
    // A line for the person: how it is going, and what went wrong
    PURR_SHARE_NOTE = 7,
    PURR_SHARE_WARN = 8,
    // In a room with no host, while it holds: another build runs, this simulation as hex, whoever's edit it was. An offer
    // not in it has to be made again as a change of this one, and so has one after a DROP.
    PURR_SHARE_RUNS = 9,
    // Of the lines alone (purr_share_take_line): '1' where the offer was taken, '0' where it didn't fit what is going on
    PURR_SHARE_SAID = 10,
} purr_share_event;

// What the tool says
typedef enum purr_share_word {
    PURR_SHARE_ACCEPT = 1,
    PURR_SHARE_DECLINE = 2,
    // The newest edit of this machine, built here: its simulation as hex, the one that runs (HOLD, APPLIED or RUNS), whose
    // change it is, and bytes the others' tools make it from. One offered while another is under way comes after it, and
    // the last alone. In a room with no host there may be no bytes: each machine has to get the change by itself then.
    PURR_SHARE_OFFER = 3,
    PURR_SHARE_READY = 4,  // The edit is built here: its simulation as hex, which has to be the one BUILD said
    PURR_SHARE_FAILED = 5, // With why, for both persons
    PURR_SHARE_APPLIED = 6,
} purr_share_word;

// `machine` names the tool: machines that say the same one take its builds with nobody asked and nothing sent, as two
// games one editor runs do. `answer`: what the person said before, for every match; what they say counts for the
// match they say it in. NULL without memory.
purr_share *purr_share_create(const char *machine, purr_share_answer answer);
void purr_share_free(purr_share *x);
// Each frame, after the session's update, whose purr_session_share this turns on. `now` in seconds, of any clock. What
// is said in between goes to the session given last.
void purr_share_update(purr_share *x, purr_session *s, double now);
// False where the word doesn't fit what is going on, which changes nothing
bool purr_share_say(purr_share *x, purr_share_word word, const uint8_t *bytes, uint32_t size);
// What the tool is told next, its bytes until the next call: 0 for nothing
purr_share_event purr_share_next(purr_share *x, const uint8_t **bytes, uint32_t *size);

// ---- The same as lines of text, between a match and its tool's program, `purr edits` (compiler/cli/edits.c) ----
// Fields with a tab between, the first of them the line's name, UTF-8, with no line break: one inside a text is \v.
// From the match:                                         To the match:
//   hold <runs> <host, guest or room>                       say accept
//   release                                                 say decline
//   ask                                                     say offer <simulation> <runs> <bytes>
//   build <simulation> <bytes>                              say ready <simulation>
//   swap <simulation>                                       say failed <why>
//   drop <simulation>                                       say applied
//   note <text>
//   warn <text>
//   runs <simulation>
//   said <1 where the offer was taken, or 0>
// The bytes are base64, and there are none after a tab with nothing behind it.

// What the tool is told next, until the next call: NULL for nothing
const char *purr_share_next_line(purr_share *x);
// What it says. False for a line that isn't one of these.
bool purr_share_take_line(purr_share *x, const char *line);

// Bytes as base64, and back: both to free(). purr_share_bytes_of is NULL for a text that isn't that.
char *purr_share_text_of(const uint8_t *bytes, uint32_t size);
uint8_t *purr_share_bytes_of(const char *text, uint32_t *size);

#endif
