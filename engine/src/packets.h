// What a session keeps of packets (purr_session_send_packet), the same with a host and in a Consensus room: the types
// this machine hears, and how many it sent lately. session.c and session_consensus.h put them on the wire.
#ifndef PURR_PACKETS_H
#define PURR_PACKETS_H

#include "purr/session.h"

// A type's own packets, and all of a player's: the machine that sends keeps to these, and says so where it can't. A
// burst is what a frame that took a quarter of a second has to say of a type that goes 60 times a second.
#define PACKETS_PER_SECOND 60.0
#define PACKETS_BURST 15.0
#define PACKETS_ALL_PER_SECOND 240.0
#define PACKETS_ALL_BURST 60.0
// What the server passes on of one player's: more than a machine that keeps to the above sends, as a link that stalled
// brings many at once
#define PACKETS_PASSED_PER_SECOND 300.0
#define PACKETS_PASSED_BURST 120.0
// What waits to go from one of a match's servers to its others (purr_server_carry_packets), between two of its updates:
// what comes while there's this much is lost, as packets may be
#define PACKETS_CARRIED_BYTES (1024u * 1024u)

// How often a machine says again what it hears, as that may be lost too, and how long the server goes by it
#define PACKETS_HEARD_EVERY 0.5
#define PACKETS_HEARD_FOR 1.75

// How many there may be now. A clock that started over (another match) begins a new second.
static inline double packet_credit_now(purr_packet_credit *c, const double now, const double rate, const double burst)
{
    if (!c->begun) *c = (purr_packet_credit){.left = burst, .at = now, .begun = true};
    if (now > c->at) {
        const double left = c->left + (now - c->at) * rate;
        c->left = left < burst ? left : burst;
    }
    c->at = now;
    return c->left;
}

typedef struct packet_port {
    purr_packet_fn receive;
    void *user;
    uint32_t types[PURR_PACKET_TYPES];
    uint32_t type_count;
    uint32_t serial; // Another each time the types are
    purr_packet_counts counts; // What it sent
} packet_port;

static inline bool packet_heard(const uint32_t *types, const uint32_t count, const uint32_t type)
{
    for (uint32_t i = 0; i < count; i++) if (types[i] == type) return true;
    return false;
}

#endif
