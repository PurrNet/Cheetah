#pragma once

// Why the host didn't do what a game or the program it's inside of asked of the match, in words both show as they
// are (purr/embed.h's purr_embed_refused; a warning for the game's own Session calls). A call is named as the
// game's language writes it: the front end's words are refusal.c's table, as compiler/src/host_words.c has the
// compiler's.

#include <stdint.h>

#include "purr/embed_game.h"
#include "purr/session.h"

typedef enum purr_refusal {
    PURR_REFUSED_NOT,        // It was done, or is on its way: how that goes is Connected's or Disconnected's to say
    PURR_REFUSED_NO_MATCH,   // Only the machine that runs a match can, and this one is in none
    PURR_REFUSED_GUEST,      // ...or in another machine's
    PURR_REFUSED_CONSENSUS,  // ...or in a Consensus room, whose match no machine runs
    PURR_REFUSED_OWN,        // The player is the one who runs the match
    PURR_REFUSED_NOBODY,     // ...or none
    PURR_REFUSED_ABSENT,     // ...or not in the match to be kicked
    PURR_REFUSED_UNKNOWN,    // ...or never played in it, to be banned
    PURR_REFUSED_NOT_BANNED, // ...or isn't banned, to be let back in
    PURR_REFUSED_SHARDS,     // A kick or a ban in a match split into shards, which has no way to
    PURR_REFUSED_IN_MATCH,   // An open while in a match another machine runs
    PURR_REFUSED_ROOMS,      // An open on a network whose rooms open as they're joined
    PURR_REFUSED_PORT,       // No port
    PURR_REFUSED_PORT_TAKEN, // Players can't be taken on that one
    PURR_REFUSED_NETWORK,    // The game's own network couldn't open the match
    PURR_REFUSED_CODE,       // A join with no code, or a connect with no address
    PURR_REFUSED_SCENE,      // A start in a scene the game hasn't
    PURR_REFUSED_KIND,       // A request the host doesn't take from another program
    PURR_REFUSED_SINGLE,     // The game is for one player, by its hosting mode
    PURR_REFUSED_SERVED,     // ...or its matches are a dedicated server's, and this machine opens none
    PURR_REFUSED_ROOM_CODE,  // An open with what is no room's code
    PURR_REFUSED_OTHER_ROOM, // ...or with another code than the room this machine opens or has open
    PURR_REFUSED_NETWORK_ROOMS, // ...or with a code on the game's own network, which names its matches itself
    PURR_REFUSED_NETWORK_CODE, // ...or with one no player could be shown, on a network that takes any other
    PURR_REFUSED_FULL,       // This machine's player joining the match it runs with nobody on it, which has no place left
    PURR_REFUSED_PORT_ONLY,  // An open's port alone, which another program has: the match is open, to whoever has its code
} purr_refusal;

#define PURR_REFUSAL_BYTES 512u

// The sentence: `request` as it was asked, `room` the code of the room this machine is in ("" for none). "" for
// PURR_REFUSED_NOT.
void purr_refusal_text(char out[PURR_REFUSAL_BYTES], purr_front front, purr_refusal why, const purr_session_request *request,
                       const char *room);

// Why a command wasn't sent, after what it was and a colon: "this machine is in no match. ...". `connecting`: it's on
// its way into one. "" for PURR_COMMAND_SENT.
const char *purr_command_refusal(purr_command_result result, bool connecting);

// Why a packet of the type called `name`, of `size` bytes, wasn't sent. `state`: this machine's, and `watches`: it runs the
// match with no player in it. "" for PURR_PACKET_SENT.
void purr_packet_refusal(char out[PURR_REFUSAL_BYTES], purr_front front, purr_packet_result result, const char *name,
                         uint32_t size, purr_session_state state, bool watches);
