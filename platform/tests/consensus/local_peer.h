#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Host glue owns the socket. Complete binary records go through this same
// bounded client on desktop and in the browser. Times are monotonic seconds.
typedef struct peer peer;
typedef bool cr_send(void *context, const void *bytes, size_t size);
typedef enum cr_state { CR_FAILED, CR_PLAYING, CR_FINISHED, CR_DEPARTED, CR_LEFT } cr_state;
typedef enum cr_script { CR_NORMAL, CR_LIFECYCLE, CR_FALSE_REPORTS } cr_script;
peer *cr_peer_open(uint32_t slot, uint32_t players, uint32_t seed, bool reconnect, bool impair,
                   bool predict, bool adaptive, cr_script script, uint32_t hello_size, cr_send *send, void *context);
cr_state cr_peer_receive(peer *p, const uint8_t *bytes, uint32_t size, double now);
bool cr_peer_poll(peer *p, double now);
uint32_t cr_peer_applied(const peer *p);
int cr_peer_result(peer *p, char *out, size_t capacity);
int cr_peer_departure(peer *p, char *out, size_t capacity);
void cr_peer_close(peer *p, bool failed);
bool cr_peer_cases(void);

// Native only. A single binary authentication message comes from one line on stdin.
int cr_local_peer(uint32_t port, uint32_t slot, uint32_t players, uint32_t seed,
                  bool reconnect, bool impair, bool predict, bool adaptive, cr_script script);
