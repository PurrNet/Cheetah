#pragma once

// What the page's JavaScript (platform/web/purr.js) gives WebAssembly in web
// builds: the frame loop, files, fetches, rooms and threads. A page has no
// canvas, input or sound of the program's: those are the program's it runs inside (purr/embed.h).

#include <stdbool.h>
#include <stdint.h>

#include "purr/io.h"

#define PURR_WEB_IMPORT(name) __attribute__((import_module("purr"), import_name(#name)))

// The page's local virtual files. Reads and lists first report their size;
// lists are full paths packed as consecutive UTF-8 NUL-terminated strings.
PURR_WEB_IMPORT(io_init) void purr_web_io_init(const char *app_id);
PURR_WEB_IMPORT(io_path) int32_t purr_web_io_path(int kind, char *out, uint32_t capacity);
PURR_WEB_IMPORT(io_exists) bool purr_web_io_exists(const char *path, bool directory);
PURR_WEB_IMPORT(io_create) int32_t purr_web_io_create(const char *path, bool directory);
PURR_WEB_IMPORT(io_read_size) int32_t purr_web_io_read_size(const char *path, uint32_t *size);
PURR_WEB_IMPORT(io_read) int32_t purr_web_io_read(const char *path, void *out, uint32_t capacity);
PURR_WEB_IMPORT(io_write) int32_t purr_web_io_write(const char *path, const void *data, uint32_t size, bool append);
PURR_WEB_IMPORT(io_copy) int32_t purr_web_io_copy(const char *source, const char *destination, bool overwrite);
PURR_WEB_IMPORT(io_move) int32_t purr_web_io_move(const char *source, const char *destination, bool overwrite, bool directory);
PURR_WEB_IMPORT(io_delete) int32_t purr_web_io_delete(const char *path, bool directory, bool recursive);
PURR_WEB_IMPORT(io_list_size) int32_t purr_web_io_list_size(const char *path, bool directories, bool recursive, uint32_t *size);
PURR_WEB_IMPORT(io_list) int32_t purr_web_io_list(const char *path, bool directories, bool recursive, void *out, uint32_t capacity);
PURR_WEB_IMPORT(io_flush_begin) uint32_t purr_web_io_flush_begin(void);
PURR_WEB_IMPORT(io_flush_poll) bool purr_web_io_flush_poll(uint32_t ticket, purr_io_error *error);
PURR_WEB_IMPORT(io_flush_forget) void purr_web_io_flush_forget(uint32_t ticket);
// Web.Fetch, as the page's fetch: begin starts a GET of `url` and gives a
// ticket; poll is -1 while it's going, and else the purr_io_error it ended
// with (0 for none), with the body's size; read copies the body out, and
// forget drops the ticket, stopping a fetch still going.
PURR_WEB_IMPORT(io_fetch_begin) uint32_t purr_web_io_fetch_begin(const char *url);
PURR_WEB_IMPORT(io_fetch_poll) int32_t purr_web_io_fetch_poll(uint32_t ticket, uint32_t *size);
PURR_WEB_IMPORT(io_fetch_read) int32_t purr_web_io_fetch_read(uint32_t ticket, void *out, uint32_t capacity);
PURR_WEB_IMPORT(io_fetch_forget) void purr_web_io_fetch_forget(uint32_t ticket);
// Web.Request's Send, as the same fetch: a method, headers (a line each,
// "Name: value\r\n") and a body with it. Its ticket is polled, read and
// forgotten as a fetch's, but an answer of any status is no error: status
// gives it once the poll says it's done (0 with no answer). `timeout` is the
// seconds it may take, 0 for no limit: past them the page aborts it, and its
// poll is PURR_IO_TIMED_OUT.
PURR_WEB_IMPORT(io_request_begin)
uint32_t purr_web_io_request_begin(const char *method, const char *url, const char *headers, const void *body, uint32_t size,
                                   float timeout);
PURR_WEB_IMPORT(io_request_status) int32_t purr_web_io_request_status(uint32_t ticket);
// How many seconds one that's done took, however busy the page was as its answer came
PURR_WEB_IMPORT(io_request_took) double purr_web_io_request_took(uint32_t ticket);

// Starts calling the exported purr_web_frame, on animation frames or, with
// `timer_frames`, as fast as timers allow (headless pages have no animation
// frames). While the page is hidden, frames come from a worker's timers, since
// browsers slow the page's own, each when purr_web_frame said the next is
// needed (purr_platform_next_frame). Doesn't return: it unwinds main's stack
// back to the browser.
PURR_WEB_IMPORT(run) __attribute__((noreturn)) void purr_web_run(bool timer_frames);
PURR_WEB_IMPORT(stop) void purr_web_stop(void);

// Threads the program can run on: the processors the browser says the machine
// has when the page can share the program's memory with workers (it's
// cross-origin isolated), or else 1. A browser counts both threads of a core
// that runs two, and says nothing else, so a pool of this many has no core to
// spare: its threads sleep when they have nothing to do (platform/src/jobs.c).
// Each thread pthread_create makes is a worker (wasi-threads' thread-spawn).
PURR_WEB_IMPORT(threads) uint32_t purr_web_threads(void);

// Whether the page is hidden: another tab in front, or the window minimized. Frames go on.
PURR_WEB_IMPORT(hidden) bool purr_web_hidden(void);

// Runs JavaScript, for tests that need to fake browser events or ask the page
// something: whether its value is truthy.
PURR_WEB_IMPORT(eval) bool purr_web_eval(const char *script);

// Rooms (platform/src/rooms.c): matches players find by a code, through the
// relay, with WebRTC data channels between them. One at a time: opening one
// closes the last. Each has a number, which the calls about it take; the host
// is player 0 to those who join, and they're 1 and up to it.
PURR_WEB_IMPORT(room_host) uint32_t purr_web_room_host(const char *code); // Of a code the game chose, "" for a random one
PURR_WEB_IMPORT(room_taken) bool purr_web_room_taken(void); // ...which another room has: this one has no code
PURR_WEB_IMPORT(room_join) uint32_t purr_web_room_join(const char *code);
// Host migration: room `code` again, with its `key` (see purr_platform_room_migrate)
PURR_WEB_IMPORT(room_migrate) uint32_t purr_web_room_migrate(const char *code, const char *key);
// 1 hosting it, 2 joining its host, -1 failed, 0 not known yet
PURR_WEB_IMPORT(room_migrated) int32_t purr_web_room_migrated(uint32_t number);
// The key of the room this program hosts, into `out` (PURR_ROOM_KEY_LENGTH + 1 bytes)
PURR_WEB_IMPORT(room_key) void purr_web_room_key(char *out);
// The match in room `number`, which this program hosts, ended: the relay keeps it as ended a while
PURR_WEB_IMPORT(room_end) void purr_web_room_end(uint32_t number);
PURR_WEB_IMPORT(room_close) void purr_web_room_close(uint32_t room);
// The room's code into `out` (7 bytes), "" while it has none.
PURR_WEB_IMPORT(room_code) void purr_web_room_code(char *out);
// The link that joins room `room` into `out`, with its NUL: the page's address
// without its query or fragment, then `?join=` and the room. A hosted room's
// invite is empty until the relay confirms it. Bytes written including the
// NUL, or 0 and nothing written when it needs more than `size` bytes, or the
// page's address is no place to link to (not http, https or file).
PURR_WEB_IMPORT(room_invite) uint32_t purr_web_room_invite(const char *room, char *out, uint32_t size);
// The room joined isn't one, or it couldn't be reached.
PURR_WEB_IMPORT(room_failed) bool purr_web_room_failed(void);
PURR_WEB_IMPORT(room_send) void purr_web_room_send(uint32_t room, uint32_t to, const void *data, uint32_t size);
// The next datagram that arrived: its size, or 0 when there's none.
PURR_WEB_IMPORT(room_receive) uint32_t purr_web_room_receive(uint32_t room, uint32_t *from, void *data,
                                                             uint32_t capacity);
// When the datagram room_receive last gave arrived in the page: milliseconds,
// by the clock the program's own goes by (performance.now).
PURR_WEB_IMPORT(room_arrived) double purr_web_room_arrived(void);
// Whether what's sent to that room arrives, once and in order: through a relay's WebSocket (purr_transport.reliable)
PURR_WEB_IMPORT(room_reliable) bool purr_web_room_reliable(uint32_t room);
// What the session measures to the room's host (see purr_platform_room_ping).
PURR_WEB_IMPORT(room_ping) void purr_web_room_ping(int32_t ping_ms, uint32_t answer_ms);
// Consensus rooms (platform/src/consensus.c), whose steps are the program's: a GET with headers that follows no redirect
// and carries nothing of the page's, polled, read and forgotten as a request is; and WebSockets of binary messages.
PURR_WEB_IMPORT(socket_get) uint32_t purr_web_socket_get(const char *url, const char *headers, float timeout);
PURR_WEB_IMPORT(socket_open) uint32_t purr_web_socket_open(const char *url); // 0 for one that can't be
// The same over WebRTC, whose offer goes to the URL `offer`: closed where the browser has none or it can't be reached
PURR_WEB_IMPORT(socket_direct) uint32_t purr_web_socket_direct(const char *offer);
PURR_WEB_IMPORT(socket_state) int32_t purr_web_socket_state(uint32_t number); // 0 connecting, 1 open, 2 closed
PURR_WEB_IMPORT(socket_send) void purr_web_socket_send(uint32_t number, const void *data, uint32_t size);
// Over WebRTC, messages beside those, in no order, each once or never: false for a socket without that way
PURR_WEB_IMPORT(socket_loose) bool purr_web_socket_loose(uint32_t number);
PURR_WEB_IMPORT(socket_send_loose) bool purr_web_socket_send_loose(uint32_t number, const void *data, uint32_t size);
PURR_WEB_IMPORT(socket_waiting) uint32_t purr_web_socket_waiting(uint32_t number); // Bytes sent that haven't left yet
PURR_WEB_IMPORT(socket_receive) uint32_t purr_web_socket_receive(uint32_t number, void *out, uint32_t capacity);
// Closes it behind what was sent: true once it's closed, or at once with `now`, and the number is no socket's
PURR_WEB_IMPORT(socket_finish) bool purr_web_socket_finish(uint32_t number, bool now);
// The page's relay and its project's key into `out`, "" for none or one that doesn't fit
PURR_WEB_IMPORT(socket_relay) void purr_web_socket_relay(char *out, uint32_t size);
PURR_WEB_IMPORT(socket_project) void purr_web_socket_project(char *out, uint32_t size);
// Whether the page may ask for rooms with no project: a hosted game's (purrgames.dev), which the balancer then decides by
PURR_WEB_IMPORT(socket_unlinked) bool purr_web_socket_unlinked(void);
// The page's `Purr.netcode`: whether it gave one, and the session's numbers for it (see purr_platform_netcode).
PURR_WEB_IMPORT(netcode_wanted) bool purr_web_netcode_wanted(void);
PURR_WEB_IMPORT(netcode) void purr_web_netcode(const double *values, uint32_t count);

// Hot reloading, under purr run --web: what the page's last program left this
// one (purr_reload_save in platform/src/reload.c), 0 bytes if nothing, and a
// copy of it.
PURR_WEB_IMPORT(resume_size) uint32_t purr_web_resume_size(void);
PURR_WEB_IMPORT(resume_copy) void purr_web_resume_copy(void *to);

// The game's pack of assets (purr/pack.h): the page's own (PURR_PACK, which a
// page that ships holds), or under purr run the one purr serves (pack-<n>),
// which the page swaps as purr writes another. 0 bytes for none.
PURR_WEB_IMPORT(pack_size) uint32_t purr_web_pack_size(void);
PURR_WEB_IMPORT(pack_copy) void purr_web_pack_copy(void *to);
