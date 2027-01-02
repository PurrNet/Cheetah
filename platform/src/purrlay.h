#pragma once

// Rooms on PurrLay, PurrNet's relay (purrlay.c): the
// backend rooms.c uses on desktop when its relay's address is a PurrLay
// balancer's (http:// or https://). The same calls as rooms.c's own backend.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Whether `url` is a PurrLay balancer's address, not a relay of Purr's own (ws://, wss://).
bool purrlay_is_balancer(const char *url);

// Of a room whose code the game chose, which another room has
#define ROOM_TAKEN "Another room already has the code %s. Open with another code, or with none for a random one."

// `code`: the one the game chose, as rooms have it, or NULL for a random one
uint32_t purrlay_host(const char *balancer, const char *project_key, const char *code);
uint32_t purrlay_join(const char *balancer, const char *project_key, const char *code);
// Host migration: room `code` again, with its `key` (purrlay_key, as its host
// said it). purrlay_moved says how it went, as purr_platform_room_migrated.
uint32_t purrlay_migrate(const char *balancer, const char *project_key, const char *code, const char *key);
int purrlay_moved(uint32_t number);
// The key of the room this machine hosts, "" before PurrLay said it: the
// secret it gives the room's players, which lets them claim the room if this
// machine goes.
void purrlay_key(char *out, size_t size);
void purrlay_close(uint32_t number);
// Sends the room's players away, then goes: PurrLay takes away a room whose
// host left with no players, so none can take an ended match over. Returns at
// once: the rest of its goodbye goes on after purrlay_close, a step each
// purrlay_settle, and is finished as the program ends.
void purrlay_end(uint32_t number);
// The goodbye of a room just closed, a step further: once a frame.
void purrlay_settle(void);
// ...and all the rest of it, at once: a game may quit right after, or no frame come for long. 2 s at most, and a few
// milliseconds where the relay answers.
void purrlay_finish(void);
// The room's code while the relay has it, "" before and after.
void purrlay_code(char *out, size_t size);
bool purrlay_failed(void);
const char *purrlay_why(void); // purr_platform_room_why
void purrlay_send(uint32_t number, uint32_t to, const void *data, uint32_t size);
void purrlay_flush(uint32_t number); // What was sent goes out now: on a WebSocket it waits for the room's next step
uint32_t purrlay_receive(uint32_t number, uint32_t *from, void *data, uint32_t capacity);
double purrlay_arrived(void);
// Whether this machine's own way to the relay in room `number` brings everything, in order: it's a WebSocket now, not
// WebRTC (purr_transport.reliable).
bool purrlay_reliable(uint32_t number);
// The room open on PurrLay, 0 for none.
uint32_t purrlay_current(void);
// Whether `number` is a room of PurrLay's (its numbers are apart from rooms.c's own).
bool purrlay_owns(uint32_t number);
