// PurrLay's relay over UDP (relay_udp.h). From the outside in: LiteNetLib's reliable channel (rtc/lite.c), whose first
// two bytes say that a Consensus player is on it (c3 03); TLS 1.3 (rtc/pinned.c); and in that each message after its
// size, two bytes with the least first. A size of 0 says that side is done.
//
// Loose messages go beside all that, each in an unreliable packet of LiteNetLib's: its number (four bytes, from 1 on),
// then the message sealed with ChaCha20-Poly1305 by the key the relay said on the stream. The nonce is which way it goes
// (0 to the relay, 1 from it), seven zeros and the number, so both sides count from 1 with one key.

#include "relay_udp.h"

#if !defined(__wasm__)

#include <stdlib.h>
#include <string.h>

#include "rtc/rtc.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#endif

#define MESSAGE_MOST 6144u
#define WAITING_MOST (32u << 20) // Messages nobody took: minutes of a match
#define TICK_MS 5 // Between two looks at what is due
#define LOOSE_HEAD 4u
#define LOOSE_TAG 16u
#define LOOSE_WAITING (64u * 1024u) // Loose messages nobody took: the oldest go for more

_Static_assert(LOOSE_HEAD + PURR_RELAY_UDP_LOOSE + LOOSE_TAG == RTC_LITE_LOOSE, "a sealed message fits a packet");

struct purr_relay_udp {
    rtc_socket socket;
    rtc_addr to;
    uint8_t certificate[32];
    // Below, under the lock
    rtc_lite *lite;
    rtc_pinned *tls;
    int state;
    bool stop, done, finishing; // `done`: the relay said it's done
    bool unsent;
    uint8_t *inbox; // Messages, each after its size
    uint32_t from, size, room;
    bool loose; // The key is here
    uint8_t loose_key[32];
    uint32_t loose_sent, loose_newest; // The last number each way...
    uint64_t loose_heard;              // ...and which of the 64 up to the newest came
    uint8_t *loose_inbox; // Messages, each after its size, LOOSE_WAITING at the most
    uint32_t loose_from, loose_size;
#ifdef _WIN32
    HANDLE thread;
    SRWLOCK lock;
#else
    pthread_t thread;
    pthread_mutex_t lock;
#endif
};

static void lock(purr_relay_udp *u)
{
#ifdef _WIN32
    AcquireSRWLockExclusive(&u->lock);
#else
    pthread_mutex_lock(&u->lock);
#endif
}

static void unlock(purr_relay_udp *u)
{
#ifdef _WIN32
    ReleaseSRWLockExclusive(&u->lock);
#else
    pthread_mutex_unlock(&u->lock);
#endif
}

static void close_it(purr_relay_udp *u)
{
    if (u->state == PURR_RELAY_UDP_CLOSED) return;
    u->state = PURR_RELAY_UDP_CLOSED;
    if (u->lite) rtc_lite_leave(u->lite);
}

static void send_datagram(void *user, const void *data, const size_t size)
{
    const purr_relay_udp *u = user;
    rtc_udp_send(u->socket, u->to, data, size);
}

static void send_sealed(void *user, const void *data, const size_t size)
{
    purr_relay_udp *u = user;
    if (!rtc_lite_send(u->lite, data, size)) close_it(u); // A megabyte waits: the path is dead
    u->unsent = true;
}

static void hear_sealed(void *user, const void *data, const size_t size)
{
    purr_relay_udp *u = user;
    if (u->tls) rtc_pinned_receive(u->tls, data, size);
}

static void loose_nonce(uint8_t nonce[12], const uint8_t way, const uint32_t number)
{
    memset(nonce, 0, 12);
    nonce[0] = way;
    for (int i = 0; i < 4; i++) nonce[8 + i] = (uint8_t)(number >> 8 * i);
}

static uint32_t loose_first(const purr_relay_udp *u)
{
    return (uint32_t)u->loose_inbox[u->loose_from] | (uint32_t)u->loose_inbox[u->loose_from + 1u] << 8u;
}

static void hear_loose(void *user, const void *data, const size_t size)
{
    purr_relay_udp *u = user;
    const uint8_t *m = data;
    if (!u->loose || u->state != PURR_RELAY_UDP_OPEN || size <= LOOSE_HEAD + LOOSE_TAG || size > RTC_LITE_LOOSE) return;
    const uint32_t number = (uint32_t)m[0] | (uint32_t)m[1] << 8 | (uint32_t)m[2] << 16 | (uint32_t)m[3] << 24;
    const uint32_t behind = u->loose_newest - number;
    // One that came before, or so long ago that nobody can say
    if (!number || (number <= u->loose_newest && (behind >= 64u || u->loose_heard >> behind & 1u))) return;
    uint8_t nonce[12], text[PURR_RELAY_UDP_LOOSE];
    const uint32_t length = (uint32_t)size - LOOSE_HEAD - LOOSE_TAG;
    loose_nonce(nonce, 1, number);
    if (!rtc_open(u->loose_key, nonce, NULL, 0, m + LOOSE_HEAD, size - LOOSE_HEAD, text)) return;
    if (number > u->loose_newest) {
        const uint32_t ahead = number - u->loose_newest;
        u->loose_heard = (ahead < 64u ? u->loose_heard << ahead : 0u) | 1u;
        u->loose_newest = number;
    } else u->loose_heard |= (uint64_t)1 << behind;
    while (u->loose_size + 2u + length > LOOSE_WAITING) {
        const uint32_t oldest = 2u + loose_first(u);
        u->loose_from += oldest;
        u->loose_size -= oldest;
    }
    if (u->loose_from + u->loose_size + 2u + length > LOOSE_WAITING) {
        memmove(u->loose_inbox, u->loose_inbox + u->loose_from, u->loose_size);
        u->loose_from = 0;
    }
    uint8_t *to = u->loose_inbox + u->loose_from + u->loose_size;
    to[0] = (uint8_t)length;
    to[1] = (uint8_t)(length >> 8u);
    memcpy(to + 2, text, length);
    u->loose_size += 2u + length;
}

static void hear_opened(void *user, const void *data, const size_t size)
{
    purr_relay_udp *u = user;
    if (u->state == PURR_RELAY_UDP_CLOSED || u->done) return;
    if (size > WAITING_MOST - u->size) {
        close_it(u);
        return;
    }
    if (u->from + u->size + size > u->room) {
        if (u->size) memmove(u->inbox, u->inbox + u->from, u->size);
        u->from = 0;
        uint32_t room = u->room ? u->room : 16384u;
        while (room < u->size + size) room *= 2u;
        if (room != u->room) {
            uint8_t *grown = realloc(u->inbox, room);
            if (!grown) {
                close_it(u);
                return;
            }
            u->inbox = grown;
            u->room = room;
        }
    }
    memcpy(u->inbox + u->from + u->size, data, size);
    u->size += (uint32_t)size;
}

// The next whole message's size: 0 for none yet
static uint32_t next_message(purr_relay_udp *u)
{
    if (u->done || u->size < 2u) return 0;
    const uint32_t size = (uint32_t)u->inbox[u->from] | (uint32_t)u->inbox[u->from + 1u] << 8u;
    if (!size) u->done = true;
    else if (size > MESSAGE_MOST) {
        u->done = true;
        close_it(u);
    }
    return !u->done && u->size >= 2u + size ? size : 0u;
}

static void update(purr_relay_udp *u)
{
    if (u->state == PURR_RELAY_UDP_CLOSED) return;
    rtc_lite_update(u->lite, rtc_now());
    u->unsent = false;
    const int state = rtc_lite_state(u->lite);
    if (state == RTC_LITE_OPEN && !u->tls) {
        static const uint8_t consensus[2] = {0xc3u, 3u};
        (void)rtc_lite_send(u->lite, consensus, sizeof consensus);
        u->tls = rtc_pinned_new(u->certificate, send_sealed, hear_opened, u);
        rtc_lite_update(u->lite, rtc_now());
    }
    const int secret = u->tls ? rtc_pinned_state(u->tls) : RTC_PINNED_CONNECTING;
    if (state == RTC_LITE_CLOSED || (state == RTC_LITE_OPEN && !u->tls) || secret == RTC_PINNED_CLOSED) close_it(u);
    else if (u->state == PURR_RELAY_UDP_CONNECTING && secret == RTC_PINNED_OPEN) u->state = PURR_RELAY_UDP_OPEN;
}

#ifdef _WIN32
static DWORD WINAPI run(LPVOID user)
#else
static void *run(void *user)
#endif
{
    purr_relay_udp *u = user;
    uint8_t datagram[2048];
    rtc_addr from;
    for (bool on = true; on;) {
        lock(u);
        size_t size;
        // A burst is acked once, behind all of it
        for (int i = 0; i < 256 && (size = rtc_udp_receive(u->socket, &from, datagram, sizeof datagram)) != 0; i++) {
            if (rtc_addr_equal(from, u->to)) rtc_lite_receive(u->lite, datagram, size, rtc_now());
        }
        update(u);
        on = !u->stop && u->state != PURR_RELAY_UDP_CLOSED;
        unlock(u);
        if (on) rtc_udp_wait(u->socket, TICK_MS);
    }
    return 0;
}

purr_relay_udp *purr_relay_udp_open(const char *host, const uint16_t port, const uint8_t certificate[32])
{
    purr_relay_udp *u = calloc(1, sizeof *u);
    if (!u) return NULL;
    rtc_p256_prepare(); // Which the thread's keys and a match's own (gate.c) both use
    memcpy(u->certificate, certificate, 32);
    u->socket = rtc_resolve(host, port, &u->to) ? rtc_udp_open() : RTC_NO_SOCKET;
    u->lite = u->socket == RTC_NO_SOCKET ? NULL : rtc_lite_new(u->to, "PurrNet", send_datagram, hear_sealed, u);
    if (u->lite) {
#ifdef _WIN32
        InitializeSRWLock(&u->lock);
        u->thread = CreateThread(NULL, 256 * 1024, run, u, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
        if (u->thread) return u;
#else
        pthread_mutex_init(&u->lock, NULL);
        if (pthread_create(&u->thread, NULL, run, u) == 0) return u;
        pthread_mutex_destroy(&u->lock);
#endif
    }
    rtc_lite_free(u->lite);
    rtc_socket_close(u->socket);
    free(u);
    return NULL;
}

int purr_relay_udp_state(purr_relay_udp *u)
{
    lock(u);
    if (u->unsent) update(u);
    (void)next_message(u);
    const int state = u->done ? PURR_RELAY_UDP_CLOSED : u->state;
    unlock(u);
    return state;
}

static void put(purr_relay_udp *u, const void *data, const uint32_t size)
{
    uint8_t m[2 + MESSAGE_MOST] = {(uint8_t)size, (uint8_t)(size >> 8u)};
    if (size) memcpy(m + 2, data, size);
    rtc_pinned_send(u->tls, m, 2u + size);
}

void purr_relay_udp_send(purr_relay_udp *u, const void *data, const uint32_t size)
{
    if (!size || size > MESSAGE_MOST) return;
    lock(u);
    if (u->state == PURR_RELAY_UDP_OPEN && !u->finishing) put(u, data, size);
    unlock(u);
}

bool purr_relay_udp_loose(purr_relay_udp *u, const uint8_t key[32])
{
    lock(u);
    if (!u->loose && u->state == PURR_RELAY_UDP_OPEN && (u->loose_inbox = malloc(LOOSE_WAITING)) != NULL) {
        memcpy(u->loose_key, key, 32);
        rtc_lite_hear_loose(u->lite, hear_loose);
        u->loose = true;
    }
    const bool loose = u->loose;
    unlock(u);
    return loose;
}

bool purr_relay_udp_send_loose(purr_relay_udp *u, const void *data, const uint32_t size)
{
    if (!size || size > PURR_RELAY_UDP_LOOSE) return false;
    lock(u);
    const bool open = u->loose && u->state == PURR_RELAY_UDP_OPEN && !u->finishing && u->loose_sent != UINT32_MAX;
    if (open) {
        uint8_t m[RTC_LITE_LOOSE], nonce[12];
        const uint32_t number = ++u->loose_sent;
        for (int i = 0; i < 4; i++) m[i] = (uint8_t)(number >> 8 * i);
        loose_nonce(nonce, 0, number);
        rtc_seal(u->loose_key, nonce, NULL, 0, data, size, m + LOOSE_HEAD);
        (void)rtc_lite_send_loose(u->lite, m, LOOSE_HEAD + size + LOOSE_TAG);
        u->unsent = true;
    }
    unlock(u);
    return open;
}

uint32_t purr_relay_udp_waiting(purr_relay_udp *u)
{
    lock(u);
    const uint32_t waiting = (uint32_t)rtc_lite_waiting(u->lite);
    unlock(u);
    return waiting;
}

uint32_t purr_relay_udp_receive(purr_relay_udp *u, void *out, const uint32_t capacity)
{
    lock(u);
    if (u->loose_size) {
        const uint32_t loose = loose_first(u);
        const bool fits = loose <= capacity;
        if (fits) memcpy(out, u->loose_inbox + u->loose_from + 2u, loose);
        u->loose_from += 2u + loose;
        u->loose_size -= 2u + loose;
        if (!u->loose_size) u->loose_from = 0;
        if (fits) {
            unlock(u);
            return loose;
        }
    }
    uint32_t size = next_message(u);
    if (size > capacity) {
        close_it(u);
        size = 0;
    }
    if (size) {
        memcpy(out, u->inbox + u->from + 2u, size);
        u->from += 2u + size;
        u->size -= 2u + size;
        if (!u->size) u->from = 0;
    }
    unlock(u);
    return size;
}

bool purr_relay_udp_finish(purr_relay_udp *u, const bool now)
{
    lock(u);
    if (!u->finishing) {
        u->finishing = true;
        if (u->state == PURR_RELAY_UDP_OPEN) {
            put(u, NULL, 0);
            update(u);
        }
    }
    const bool unread = next_message(u) != 0;
    const bool over = now || (!unread && (u->done || u->state != PURR_RELAY_UDP_OPEN));
    if (over) {
        close_it(u);
        u->stop = true;
    }
    unlock(u);
    if (!over) return false;
#ifdef _WIN32
    WaitForSingleObject(u->thread, INFINITE);
    CloseHandle(u->thread);
#else
    pthread_join(u->thread, NULL);
    pthread_mutex_destroy(&u->lock);
#endif
    rtc_pinned_free(u->tls);
    rtc_lite_free(u->lite);
    rtc_socket_close(u->socket);
    free(u->inbox);
    free(u->loose_inbox);
    free(u);
    return true;
}

#endif
