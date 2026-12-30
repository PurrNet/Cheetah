#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/session.h"

// Who a joining player is, found out by the game's own code (a Steam ticket, a login's token, a password): a transport
// around another, on both machines, that carries the player's proof to the host and the host's answer back, sealed.
//
// The session and a host of matches (purr/hosting.h) ask who a peer is as it says hello, once its build is known to be
// theirs: purr_gate_identity. While that isn't known the host's gate asks the joiner's for a proof, the joiner's
// program makes one, the host's program checks it, and the hello that comes after is let in as the account the check
// gave. A joiner's hellos go sealed from then on, so no other machine is let in by the address alone. Every other
// datagram passes as it is, with nothing added.
//
// Sealed by keys the two agree on as they meet (P-256, ChaCha20-Poly1305), whatever the network under them: someone who
// only listens learns nothing. It isn't proof of who the host is: a machine that answers in the host's place is
// handed the proof, so a proof should be good for one game and a short time, as Steam's and a login's are.

#define PURR_PROOF_BYTES 4096u // The longest proof: a Steam web ticket is up to 2,560
#define PURR_GATE_SECONDS 30.0 // How long making a proof may take, and checking one: then the player is denied

typedef struct purr_gate purr_gate;

// Around `inner`, which it closes as its own transport is closed. The host's, with `hosts`; a joiner's reaches
// `server`. NULL, with `inner` as it was, where there's no memory or no randomness. `now` is the program's time.
purr_gate *purr_gate_create(purr_transport inner, bool hosts, purr_address server, double now);
// What to hand the session or the hosting in `inner`'s place. Once they close it, as the match is left, the gate asks
// nothing more, and a proof or an answer that comes later goes nowhere.
purr_transport purr_gate_transport(purr_gate *g);
// Once a frame, before the session's update.
void purr_gate_update(purr_gate *g, double now);
// The program is done with it. Its transport, if the session still has it, works on until it's closed.
void purr_gate_destroy(purr_gate *g);

// --- The joiner's program
// The host asks for a proof: true once for each time it does. Answered with purr_gate_prove, or where none can be
// made with purr_gate_fail and why.
bool purr_gate_asked(purr_gate *g);
bool purr_gate_prove(purr_gate *g, const uint8_t *proof, uint32_t size); // False past PURR_PROOF_BYTES: denied
void purr_gate_fail(purr_gate *g, const char *message);
// The player isn't let in: why, or NULL. The program ends the join with PURR_DISCONNECT_DENIED and this.
const char *purr_gate_denied(const purr_gate *g);

// --- The host's program
typedef struct purr_gate_check {
    uint64_t id;          // Names it to purr_gate_answer
    const uint8_t *proof; // The gate's, until the next update
    uint32_t size;
    purr_address peer;
} purr_gate_check;
// The next proof to check: each once.
bool purr_gate_next(purr_gate *g, purr_gate_check *out);
// What came of one: `account`, any bytes that are always the same for that player and no one else's (a Steam ID), or
// NULL and a message for the player. False for one that's over: it took too long, or the player went.
bool purr_gate_answer(purr_gate *g, uint64_t id, const void *account, uint32_t size, const char *message);
// purr_identity_fn, `user` the host's gate: the account is 32 bytes of its SHA-256.
purr_identity purr_gate_identity(void *user, uint32_t transport, purr_address peer, uint8_t identity[32]);
