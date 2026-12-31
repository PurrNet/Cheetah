#pragma once

// A player's place in a Consensus room on PurrLay (consensus.c), for the standard host
// (purr/host.h) of a game whose matches have no host: PurrLay's balancer grants a ticket to one relay, and the relay
// admits this machine and closes every tick for everyone. One room at a time, on desktop, phones and the web alike.
// What the host calls of it is in purr/platform.h (purr_platform_consensus_*); below is the page's or the operating
// system's part: a GET that follows no redirect, and a socket of binary messages.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct lay_socket lay_socket;
uint32_t lay_get(const char *url, const char *headers, float seconds);
// True once it's answered: `status` 0 for no answer, `text` its body, which the caller frees
bool lay_got(uint32_t ticket, int32_t *status, char **text);
double lay_took(uint32_t ticket); // The seconds that took: asked before lay_got
void lay_forget(uint32_t ticket);
enum { LAY_CONNECTING, LAY_OPEN, LAY_CLOSED };
lay_socket *lay_socket_open(const char *url);
// Another way to a relay than its WebSocket, as a ticket says it, on which a lost packet holds up less: its UDP port and
// the SHA-256 of its certificate for a program of the system's (relay_udp.h), and where a page posts its WebRTC offer
typedef struct lay_direct {
    char host[256];
    uint16_t port; // 0 for none
    uint8_t certificate[32];
    char offer[320]; // "" for none
} lay_direct;
lay_socket *lay_socket_direct(const lay_direct *to); // NULL where this program can't use what it says
int lay_socket_state(lay_socket *s); // Moves it on too
void lay_socket_send(lay_socket *s, const void *data, uint32_t size);
// Loose messages, on a direct way alone: beside the others, in no order, each once or never. The relay said it takes them,
// with the key for them where it said one; the ones it sends come from then on. False for a way without them.
bool lay_socket_loose(lay_socket *s, const uint8_t *key);
bool lay_socket_send_loose(lay_socket *s, const void *data, uint32_t size); // False for one that can't go so
uint32_t lay_socket_waiting(lay_socket *s); // How much of what lay_socket_send was given the path hasn't taken yet
// The next message's size, a loose one's too, 0 for none
uint32_t lay_socket_receive(lay_socket *s, void *out, uint32_t capacity);
// Closes it behind what was sent: true once the relay heard all of it, or with `now` whatever it heard, and it's freed
bool lay_socket_finish(lay_socket *s, bool now);
double lay_now(void); // Seconds
extern double lay_leave_seconds; // How long the goodbye of a room left has to reach the relay: longer in tests, whose machine can be busy
// Why this program can make no secure connection at all, whatever it asks, in words, and NULL where it can
const char *lay_insecure(void);
// The balancer's address and the project's public key, "" for none (rooms.c's, or the page's)
void lay_balancer(char *out, size_t size);
void lay_project(char *out, size_t size);
// Whether this program may ask for a room with no project though it registers no builds: a page on purrgames.dev
bool lay_unlinked(void);
// Which those are on desktop (rooms.c)
const char *purr_rooms_relay(void);
const char *purr_rooms_project(void);
