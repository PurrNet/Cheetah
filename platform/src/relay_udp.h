#pragma once

// A Consensus room's messages to and from PurrLay's relay over UDP (relay_udp.c), for consensus.c on every system but
// the web, whose pages have WebRTC (purr.js). Over a WebSocket one lost packet holds up everything behind it for a
// round trip or more; here a path known to lose some gets repairs beside its packets (rtc/lite.c).
//
// The relay's certificate is known by the digest that came with the ticket: nothing of the player's goes to a machine
// that doesn't prove it's the one.
//
// Beside those messages, each of which comes once and in order, go loose ones, once the relay said it takes them: each
// comes once or never, in no order, and waits for nothing that was lost.

#include <stdbool.h>
#include <stdint.h>

typedef struct purr_relay_udp purr_relay_udp;
enum { PURR_RELAY_UDP_CONNECTING, PURR_RELAY_UDP_OPEN, PURR_RELAY_UDP_CLOSED };

// Looks the name up at once, then connects on a thread of its own, which also acks and sends again what was lost
// however long a frame takes. NULL where that can't start.
purr_relay_udp *purr_relay_udp_open(const char *host, uint16_t port, const uint8_t certificate[32]);
// What was sent goes on its way at once
int purr_relay_udp_state(purr_relay_udp *u);
void purr_relay_udp_send(purr_relay_udp *u, const void *data, uint32_t size);
// The next message's size, a loose one's too, 0 for none. One longer than `capacity` closes it, a loose one is dropped
uint32_t purr_relay_udp_receive(purr_relay_udp *u, void *out, uint32_t capacity);
#define PURR_RELAY_UDP_LOOSE 980u // The longest loose message
// Loose ones go and come from now on, by the key the relay said. False where they can't
bool purr_relay_udp_loose(purr_relay_udp *u, const uint8_t key[32]);
// False for one that can't go that way
bool purr_relay_udp_send_loose(purr_relay_udp *u, const void *data, uint32_t size);
// How much of what purr_relay_udp_send was given hasn't left yet, for the path takes no more
uint32_t purr_relay_udp_waiting(purr_relay_udp *u);
// Closes it behind what was sent: true once the relay has closed its side and everything it said before was received, or
// with `now` at once, and it's freed
bool purr_relay_udp_finish(purr_relay_udp *u, bool now);
