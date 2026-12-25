// When a UDP socket's datagrams arrived (see arrivals.h).
//
// Linux, macOS and Android stamp each datagram as it comes in, and hand the
// stamp over with it (SO_TIMESTAMP). Windows only does from Windows 11 on, so
// there the system calls us when one arrives, on a thread of its pool, which
/// reads it and notes the time; the frame then takes what was read.
//
// And the socket's sends (purr_arrivals_send). A sendto on Windows is 25 to
// 90 microseconds of whoever makes it, so there a thread of the socket's own
// makes them, from what the callers left it, a caller then making them itself
// only where it writes faster than the socket sends; a datagram is on the wire
// 10 to 40 microseconds later for it, which is the thread's waking.
// PURR_UDP_SEND=caller in the environment has the caller make each, as
// elsewhere every send is the caller's own (it was not measured there).

#if !defined(_WIN32) && !defined(__APPLE__) && !defined(__wasi__)
#define _DEFAULT_SOURCE // SO_TIMESTAMP and the control messages under strict C
#endif

#include "arrivals.h"

#if !defined(__wasi__) // The web has no sockets: its rooms' datagrams arrive in the page (purr.js)

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "purr/time.h"

static double now(void)
{
    return (double)purr_time_now_ns() * 1e-9;
}

#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

// What was read and nobody took yet, one after another: each a `held`, then
// its bytes.
typedef struct held {
    double arrived;
    uint32_t ip;
    uint16_t port;
    uint16_t size;
} held;

// What is to be sent and isn't yet, one after another: each a `leaving`, then
// its bytes.
typedef struct leaving {
    uint32_t ip;
    uint16_t port;
    uint16_t size;
} leaving;

struct purr_arrivals {
    SOCKET socket;
    HANDLE readable; // Set by the system when the socket has something to read
    HANDLE waiting;  // The pool's wait on it
    CRITICAL_SECTION lock;
    uint8_t *bytes;
    uint32_t from; // Where the oldest starts
    uint32_t to;   // ...and the newest ends
    uint32_t capacity;
    uint32_t room;
    // Its sends. Two buffers of `sends` bytes, there from the start: the one
    // purr_arrivals_send writes in, and the one whoever is sending took whole
    // and sends from. 0 where the caller makes every send itself.
    uint32_t sends;
    CRITICAL_SECTION out_lock;
    uint8_t *filling;  // Under out_lock
    uint32_t filled;   // ...and how many bytes of it are written
    uint32_t taken;    // ...and how many were taken to be sent, and may not be sent yet
    CRITICAL_SECTION wire_lock; // Whoever sends has it: the thread, or a caller that sends what waits
    uint8_t *draining;          // Its holder's
    HANDLE sendable;   // Set when `filling` gets its first datagram
    HANDLE sender;     // The thread
    LONG stopping;
    bool reading;      // The caller is in a frame's reads: purr_arrivals_next gave a datagram, and not yet none
};

// Room for `size` more bytes at the end: what's taken makes room first, then
// more memory, up to `room`. Under the lock.
static bool make_room(purr_arrivals *a, const uint32_t size)
{
    if (a->to + size <= a->capacity) return true;
    if (a->from > 0) {
        memmove(a->bytes, a->bytes + a->from, a->to - a->from);
        a->to -= a->from;
        a->from = 0;
        if (a->to + size <= a->capacity) return true;
    }
    uint32_t capacity = a->capacity ? a->capacity : 16384u;
    while (capacity < a->to + size && capacity < a->room) capacity *= 2u;
    if (capacity > a->room) capacity = a->room;
    if (capacity < a->to + size) return false; // Like a socket's own buffer when it's full: lost
    uint8_t *bytes = realloc(a->bytes, capacity);
    if (!bytes) return false;
    a->bytes = bytes;
    a->capacity = capacity;
    return true;
}

// The system's call when the socket has something: everything it has, each
// noted as arriving now. Reading is what makes the system say so again for
// the next one.
static VOID CALLBACK on_readable(const PVOID context, const BOOLEAN timed_out)
{
    (void)timed_out;
    purr_arrivals *a = context;
    for (;;) {
        uint8_t data[2048];
        struct sockaddr_in from;
        int length = sizeof from;
        const int n = recvfrom(a->socket, (char *)data, (int)sizeof data, 0, (struct sockaddr *)&from, &length);
        if (n < 0) {
            // Windows reports a datagram that couldn't be delivered on the
            // next read, and one too long for `data` as an error: skip both.
            const int error = WSAGetLastError();
            if (error == WSAECONNRESET || error == WSAEMSGSIZE) continue;
            return;
        }
        if (n == 0 || from.sin_family != AF_INET) continue;
        const held h = {now(), ntohl(from.sin_addr.s_addr), ntohs(from.sin_port), (uint16_t)n};
        EnterCriticalSection(&a->lock);
        if (make_room(a, (uint32_t)sizeof h + (uint32_t)n)) {
            memcpy(a->bytes + a->to, &h, sizeof h);
            memcpy(a->bytes + a->to + sizeof h, data, (size_t)n);
            a->to += (uint32_t)sizeof h + (uint32_t)n;
        }
        LeaveCriticalSection(&a->lock);
    }
}

static void send_now(const purr_arrivals *a, const uint32_t ip, const uint16_t port, const void *data, const int size)
{
    struct sockaddr_in to;
    memset(&to, 0, sizeof to);
    to.sin_family = AF_INET;
    to.sin_port = htons(port);
    to.sin_addr.s_addr = htonl(ip);
    sendto(a->socket, (const char *)data, size, 0, (const struct sockaddr *)&to, sizeof to);
}

// Sends everything purr_arrivals_send left, in the order it was left, from
// the thread that calls: the socket's own, or a caller's. One at a time (the
// wire's lock), so the order holds whoever sends. What was written is taken
// whole, under the other lock for as long as two pointers take to change
// places, and sent with that one free: the callers go on writing in the other
// buffer meanwhile, and it is taken next. Nothing waits when this returns,
// but what was written while its last check was made.
static void send_waiting(purr_arrivals *a)
{
    EnterCriticalSection(&a->wire_lock);
    for (;;) {
        EnterCriticalSection(&a->out_lock);
        const uint32_t taken = a->filled;
        uint8_t *bytes = a->filling;
        if (taken) {
            a->filling = a->draining;
            a->draining = bytes;
            a->filled = 0;
        }
        a->taken = taken;
        LeaveCriticalSection(&a->out_lock);
        if (!taken) break;
        for (uint32_t at = 0; at < taken;) {
            leaving l;
            memcpy(&l, bytes + at, sizeof l);
            send_now(a, l.ip, l.port, bytes + at + sizeof l, l.size);
            at += (uint32_t)sizeof l + l.size;
        }
    }
    LeaveCriticalSection(&a->wire_lock);
}

// The socket's sending thread: asleep until purr_arrivals_send leaves it
// something. A datagram written while it sends is in the buffer it takes
// next, and one written after it found nothing sets the event again, so none
// waits for the next to be written. Woken with nothing left (a caller sent it
// meanwhile), it goes back to sleep.
static DWORD WINAPI sender(const LPVOID context)
{
    purr_arrivals *a = context;
    for (;;) {
        WaitForSingleObject(a->sendable, INFINITE);
        if (InterlockedCompareExchange(&a->stopping, 1, 1)) return 0; // purr_arrivals_stop sends what's left
        send_waiting(a);
    }
}

// The thread and what it sends from, where sends go through it: a socket that
// has room for them (`sends`), unless it was opened with PURR_UDP_SEND=caller
// in the environment. Without them (said so, or the system has none to give) a
// send is the caller's own. The thread gives its caller's frame the time its
// sends took and puts each datagram on the wire later by its own waking
static void start_sender(purr_arrivals *a, const uint32_t sends)
{
    const char *how = getenv("PURR_UDP_SEND");
    if (!sends || (how && strcmp(how, "caller") == 0)) return;
    a->filling = malloc(sends);
    a->draining = malloc(sends);
    a->sendable = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (a->filling && a->draining && a->sendable) {
        a->sender = CreateThread(NULL, 65536, sender, a, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    }
    if (!a->sender) {
        free(a->filling);
        free(a->draining);
        if (a->sendable) CloseHandle(a->sendable);
        a->filling = a->draining = NULL;
        a->sendable = NULL;
        return;
    }
    // It runs for as long as its sends take and no longer. Above the threads
    // that work, so that a datagram doesn't wait for one of them to be done
    // with its turn: its lateness is a player's.
    SetThreadPriority(a->sender, THREAD_PRIORITY_ABOVE_NORMAL);
    a->sends = sends;
}

purr_arrivals *purr_arrivals_start(const uintptr_t socket, const uint32_t room, const uint32_t sends)
{
    purr_arrivals *a = calloc(1, sizeof *a);
    if (!a) return NULL;
    a->socket = (SOCKET)socket;
    a->room = room;
    InitializeCriticalSection(&a->lock);
    InitializeCriticalSection(&a->out_lock);
    InitializeCriticalSection(&a->wire_lock);
    // An event that resets as the wait on it is satisfied: one call for each
    // time the system says there's something. The call runs on the pool's
    // waiting thread itself, so it's there as soon as the datagram is.
    a->readable = CreateEventW(NULL, FALSE, FALSE, NULL);
    const bool selected = a->readable && WSAEventSelect(a->socket, a->readable, FD_READ) == 0;
    if (!selected || !RegisterWaitForSingleObject(&a->waiting, a->readable, on_readable, a, INFINITE, WT_EXECUTEINWAITTHREAD)) {
        if (selected) WSAEventSelect(a->socket, NULL, 0);
        if (a->readable) CloseHandle(a->readable);
        DeleteCriticalSection(&a->lock);
        DeleteCriticalSection(&a->out_lock);
        DeleteCriticalSection(&a->wire_lock);
        free(a);
        return NULL;
    }
    start_sender(a, sends);
    return a;
}

void purr_arrivals_test_hold_wire(purr_arrivals *a, int hold)
{
    if (hold) EnterCriticalSection(&a->wire_lock);
    else LeaveCriticalSection(&a->wire_lock);
}

size_t purr_arrivals_waiting(purr_arrivals *a)
{
    if (!a->sends) return 0;
    EnterCriticalSection(&a->out_lock);
    const size_t waiting = (size_t)a->filled + a->taken;
    LeaveCriticalSection(&a->out_lock);
    return waiting;
}

size_t purr_arrivals_next(purr_arrivals *a, uint32_t *ip, uint16_t *port, void *out, const size_t capacity, double *arrived)
{
    // A frame reads, then writes. A caller that comes back to read while what
    // it wrote before is not all sent is writing faster than the socket
    // sends: it sends the rest itself first, as it made every send before the
    // thread did. So no more than one frame's datagrams ever wait, and a loop
    // that runs with nothing between its frames goes at the socket's pace, as
    // it always did, where it would otherwise fill the megabyte with
    // datagrams that are old by the time they go.
    if (a->sends && !a->reading) {
        a->reading = true;
        if (purr_arrivals_waiting(a)) send_waiting(a);
    }
    size_t size = 0;
    EnterCriticalSection(&a->lock);
    while (!size && a->from < a->to) {
        held h;
        memcpy(&h, a->bytes + a->from, sizeof h);
        if (h.size <= capacity) {
            memcpy(out, a->bytes + a->from + sizeof h, h.size);
            *ip = h.ip;
            *port = h.port;
            *arrived = h.arrived;
            size = h.size;
        }
        a->from += (uint32_t)sizeof h + h.size;
    }
    if (a->from == a->to) a->from = a->to = 0;
    LeaveCriticalSection(&a->lock);
    if (!size) a->reading = false;
    return size;
}

void purr_arrivals_send(purr_arrivals *a, const uint32_t ip, const uint16_t port, const void *data, const size_t size)
{
    if (size > UINT16_MAX) return; // No datagram is that long
    if (!a->sends) {
        send_now(a, ip, port, data, (int)size);
        return;
    }
    const leaving l = {ip, port, (uint16_t)size};
    const uint32_t needs = (uint32_t)sizeof l + (uint32_t)size;
    if (needs > a->sends) {
        // Longer than all it holds: after what waits, from here
        EnterCriticalSection(&a->wire_lock);
        send_waiting(a);
        send_now(a, ip, port, data, (int)size);
        LeaveCriticalSection(&a->wire_lock);
        return;
    }
    for (;;) {
        EnterCriticalSection(&a->out_lock);
        const uint32_t before = a->filled;
        const bool room = needs <= a->sends - before;
        if (room) {
            memcpy(a->filling + before, &l, sizeof l);
            memcpy(a->filling + before + sizeof l, data, size);
            a->filled = before + needs;
        }
        LeaveCriticalSection(&a->out_lock);
        if (room) {
            // The first of what waits wakes the thread; the rest are taken with it
            if (!before) SetEvent(a->sendable);
            return;
        }
        // Full: written faster than the socket sends, for long enough that
        // all it holds waits. The caller sends what waits itself, in its
        // order, and its datagram has room then. Nothing is dropped.
        send_waiting(a);
    }
}

void purr_arrivals_stop(purr_arrivals *a)
{
    if (!a) return;
    if (a->sender) {
        // The thread ends once whoever is sending has sent what was taken,
        // and what was written since goes from here, after it: the socket
        // closes next
        InterlockedExchange(&a->stopping, 1);
        SetEvent(a->sendable);
        WaitForSingleObject(a->sender, INFINITE);
        CloseHandle(a->sender);
        send_waiting(a);
        CloseHandle(a->sendable);
        free(a->filling);
        free(a->draining);
    }
    WSAEventSelect(a->socket, NULL, 0);
    UnregisterWaitEx(a->waiting, INVALID_HANDLE_VALUE); // Returns once no call is running, or will
    CloseHandle(a->readable);
    DeleteCriticalSection(&a->lock);
    DeleteCriticalSection(&a->out_lock);
    DeleteCriticalSection(&a->wire_lock);
    free(a->bytes);
    free(a);
}

#else

#include <errno.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>

struct purr_arrivals {
    int socket;
    double emptied; // When it last had nothing more: what's read since arrived after
};

purr_arrivals *purr_arrivals_start(const uintptr_t socket, const uint32_t room, const uint32_t sends)
{
    (void)room;  // The system holds what nobody read yet
    (void)sends; // ...and a send is the caller's own
    purr_arrivals *a = calloc(1, sizeof *a);
    if (!a) return NULL;
    a->socket = (int)socket;
    a->emptied = now();
    // Without it, a datagram arrives as it's read: a ping then counts the wait
    const int on = 1;
    setsockopt(a->socket, SOL_SOCKET, SO_TIMESTAMP, &on, sizeof on);
    return a;
}

size_t purr_arrivals_next(purr_arrivals *a, uint32_t *ip, uint16_t *port, void *out, const size_t capacity, double *arrived)
{
    for (;;) {
        struct sockaddr_in from;
        struct iovec bytes = {out, capacity};
        union {
            struct cmsghdr aligned;
            char data[256];
        } control;
        struct msghdr m;
        memset(&m, 0, sizeof m);
        m.msg_name = &from;
        m.msg_namelen = sizeof from;
        m.msg_iov = &bytes;
        m.msg_iovlen = 1;
        m.msg_control = control.data;
        m.msg_controllen = sizeof control.data;
        const ssize_t n = recvmsg(a->socket, &m, 0);
        const double read = now();
        if (n < 0) {
            if (errno == EINTR) continue;
            a->emptied = read;
            return 0;
        }
        if (n == 0 || from.sin_family != AF_INET || (m.msg_flags & MSG_TRUNC)) continue; // Not IPv4, or too long
        // The system's stamp is by the wall's clock: how long ago that is, by
        // the same clock, is how long the datagram waited. Never longer than
        // since the socket last had nothing, whatever that clock did meanwhile.
        double waited = 0.0;
        for (struct cmsghdr *c = CMSG_FIRSTHDR(&m); c; c = CMSG_NXTHDR(&m, c)) {
            if (c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_TIMESTAMP) continue;
            struct timeval stamp, wall;
            memcpy(&stamp, CMSG_DATA(c), sizeof stamp);
            gettimeofday(&wall, NULL);
            waited = (double)(wall.tv_sec - stamp.tv_sec) + (double)(wall.tv_usec - stamp.tv_usec) * 1e-6;
        }
        if (waited > read - a->emptied) waited = read - a->emptied;
        if (waited < 0.0) waited = 0.0;
        *ip = ntohl(from.sin_addr.s_addr);
        *port = ntohs(from.sin_port);
        *arrived = read - waited;
        return (size_t)n;
    }
}

// The caller makes the send, as it always did: what one costs here was not
// measured, and no thread of ours reads the socket.
void purr_arrivals_send(purr_arrivals *a, const uint32_t ip, const uint16_t port, const void *data, const size_t size)
{
    struct sockaddr_in to;
    memset(&to, 0, sizeof to);
    to.sin_family = AF_INET;
    to.sin_port = htons(port);
    to.sin_addr.s_addr = htonl(ip);
    sendto(a->socket, data, size, 0, (const struct sockaddr *)&to, sizeof to);
}

size_t purr_arrivals_waiting(purr_arrivals *a)
{
    (void)a;
    return 0;
}

void purr_arrivals_stop(purr_arrivals *a)
{
    free(a);
}

#endif

#endif
