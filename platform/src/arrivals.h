#pragma once

// When a UDP socket's datagrams arrived: some time before the frame that reads
// them, which is what a session's ping leaves out (purr_transport.arrived).
// The system knows, each its own way (arrivals.c). Sessions' UDP (udp.c) and
// WebRTC's (rtc/ice.c) both read their sockets through this.
//
// And, for sessions' UDP, the socket's sends (purr_arrivals_send), where the
// system makes a send dear enough to take off the thread that writes it.

#include <stddef.h>
#include <stdint.h>

typedef struct purr_arrivals purr_arrivals;

// Reads `socket` from here on: the system's handle of an IPv4 UDP socket,
// bound and not blocking. `room` is how many bytes of datagrams it may hold
// that nobody read yet, where it holds them itself; `sends` how many bytes of
// datagrams it may hold that are not sent yet, where a thread of its own
// sends them (purr_arrivals_send), and 0 where every send is the caller's.
// NULL if it can't start.
//
// One thread at a time reads and sends on what this returns, as a transport's
// caller does (purr_transport).
purr_arrivals *purr_arrivals_start(uintptr_t socket, uint32_t room, uint32_t sends);
// The next datagram: its size, or 0 when there's none. Where it's from, in the
// host's byte order, and when it arrived: seconds by purr_time_now_ns. Longer
// ones than `capacity` are dropped.
//
// A frame's reads begin with the first call after one that returned 0. What
// purr_arrivals_send was handed before and is not on the wire by then, that
// call sends itself before it reads (see there).
size_t purr_arrivals_next(purr_arrivals *a, uint32_t *ip, uint16_t *port, void *out, size_t capacity, double *arrived);
// Sends `size` bytes to `ip`:`port` (the host's byte order) from the socket.
//
// On Windows a sendto is 25 to 90 microseconds of the calling thread (200 for
// a host's eight, each frame), so there the datagram is copied into memory
// held since purr_arrivals_start and a thread of the socket's own sends it:
// the call is a copy under a lock, and wakes that thread where it had nothing
// to send. What is written goes on the wire whole, once, in the order written,
// a moment after this returns: the time it takes the thread to wake, 10 to 40
// microseconds as purr_platform_udp_cost measures it. Nothing is allocated for
// a datagram, and none is ever dropped here. A socket opened with
// PURR_UDP_SEND=caller in the environment has the calling thread make each
// send itself, as it does everywhere else.
//
// With the thread, a caller that writes faster than the socket sends is the
// one that pays, as it does where every send is its own, in two places. Where `sends` bytes
// already wait, this call sends what waits itself, in its order, and then has
// room. And a frame's reads (purr_arrivals_next) begin by sending what the
// frame before wrote and the thread has not sent yet: so no more than a
// frame's datagrams ever wait, and a loop with nothing between its frames goes
// at the socket's pace instead of filling the memory with datagrams that are
// old by the time they go. A frame that takes longer than its sends do, which
// is every game's, pays neither. purr_arrivals_stop sends what still waits
// before it returns.
void purr_arrivals_send(purr_arrivals *a, uint32_t ip, uint16_t port, const void *data, size_t size);
// How many bytes purr_arrivals_send was handed that are not all on the wire
// yet (each datagram's own and eight more): 0 where the caller sends.
size_t purr_arrivals_waiting(purr_arrivals *a);
#ifdef _WIN32
// Loopback tests hold the wire while inspecting a queued send. Release before receiving.
void purr_arrivals_test_hold_wire(purr_arrivals *a, int hold);
#endif
// Before the socket closes. What purr_arrivals_send was handed and is not sent
// yet goes first, in its order.
void purr_arrivals_stop(purr_arrivals *a);
