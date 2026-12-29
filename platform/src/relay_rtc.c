// PurrLay's relay over WebRTC (relay_rtc.h): our own (rtc/peer.c), on a thread, with the gateway's four channels.

#include "relay_rtc.h"

#include <string.h>

bool purr_relay_rtc_url(const char *balancer, const char *url)
{
    const size_t length = strlen(balancer);
    if (strncmp(url, balancer, length) != 0 || strncmp(url + length, "/relay/", 7) != 0) return false;
    const char *at = url + length + 7;
    size_t n = 0;
    while ((at[n] >= '0' && at[n] <= '9') || (at[n] >= 'a' && at[n] <= 'f')) n++;
    return n == 32 && strcmp(at + n, "/webrtc/offer") == 0;
}

#if !defined(__wasm__)

#include <stdio.h>
#include <stdlib.h>

#include "fetch.h"
#include "rtc/rtc.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 2
#endif
#else
#include <pthread.h>
#endif

#define TICK_MS 5 // Between two looks at what is due
#define ANSWER_SECONDS 10.0f
// The gateway keeps 16 datagrams of a player's for its relay and throws the oldest away for more. A host's frame, one for
// every player, or a world's parts, are often more: so many of them go at once, and the rest so far apart, or a quarter
// of them where that's more, which is how a thread that slept too long keeps up.
#define AT_ONCE 12u
#define APART 0.001
#define OUT_MOST (256u << 10) // Datagrams waiting to go; past that they're lost, as over UDP
#define IN_MOST (8u << 20)    // Messages nobody took: minutes of a match
// The relay answers a check at once, so one that says nothing for QUIET_SECONDS is asked every ASK_EVERY, and is lost
// after LOST_SECONDS: a host whose network changed has its room opened again soon.
#define QUIET_SECONDS 2.5
#define ASK_EVERY 0.5
#define LOST_SECONDS 10.0
// This thread would keep a game that hangs in its room for good, and the relay lets nobody take over a host that's there.
// So it leaves once nobody took what the others send for this long, and the game comes back as after a lost connection.
#define HUNG_SECONDS 20.0

enum { RELIABLE_ANY, SEQUENCED, RELIABLE, DATAGRAMS, CHANNELS };
static const rtc_channel channels[CHANNELS] = {
    [RELIABLE_ANY] = {"purr-0", false, true}, // Not used: a gateway wants all four
    [SEQUENCED] = {"purr-1", false, false},   // Nor this
    [RELIABLE] = {"purr-2", true, true},
    [DATAGRAMS] = {"purr-4", false, false},
};

typedef struct head {
    double arrived;
    uint32_t size;
    bool reliable;
} head;

typedef struct queue { // Messages, each after its head
    uint8_t *bytes;
    uint32_t from, size, room, count;
} queue;

struct purr_relay_rtc {
    char url[320];
    uint32_t asked; // The offer's request, the caller's, 0 once answered
    // Below, under the lock
    rtc_peer *peer;
    char *offer; // To ask with, until it is
    int state;
    bool stop, finishing;
    queue in, out;
    double released; // When datagrams last went
    double looked;   // When the thread last ran, and since when it did without a stop (a system asleep)
    double awake;
    double took; // When the game last asked for messages
#ifdef _WIN32
    HANDLE thread;
    HANDLE timer; // For a wait of a millisecond, where the system's own takes up to 16
    SRWLOCK lock;
#else
    pthread_t thread;
    pthread_mutex_t lock;
#endif
};

static void lock(purr_relay_rtc *u)
{
#ifdef _WIN32
    AcquireSRWLockExclusive(&u->lock);
#else
    pthread_mutex_lock(&u->lock);
#endif
}

static void unlock(purr_relay_rtc *u)
{
#ifdef _WIN32
    ReleaseSRWLockExclusive(&u->lock);
#else
    pthread_mutex_unlock(&u->lock);
#endif
}

// False where that's more than `most` bytes of them, or there's no memory
static bool put(queue *q, const head h, const void *data, const uint32_t most)
{
    const uint32_t needs = (uint32_t)sizeof h + h.size;
    if (needs > most - q->size) return false;
    if (q->from + q->size + needs > q->room) {
        if (q->size) memmove(q->bytes, q->bytes + q->from, q->size);
        q->from = 0;
        uint32_t room = q->room ? q->room : 16384u;
        while (room < q->size + needs) room *= 2u;
        if (room != q->room) {
            uint8_t *grown = realloc(q->bytes, room);
            if (!grown) return false;
            q->bytes = grown;
            q->room = room;
        }
    }
    memcpy(q->bytes + q->from + q->size, &h, sizeof h);
    memcpy(q->bytes + q->from + q->size + sizeof h, data, h.size);
    q->size += needs;
    q->count++;
    return true;
}

// The oldest, until the next call: NULL for none
static const uint8_t *take(queue *q, head *h)
{
    if (!q->count) return NULL;
    memcpy(h, q->bytes + q->from, sizeof *h);
    const uint8_t *data = q->bytes + q->from + sizeof *h;
    q->from += (uint32_t)sizeof *h + h->size;
    q->size -= (uint32_t)sizeof *h + h->size;
    if (!--q->count) q->from = 0;
    return data;
}

static void hear(void *user, const int channel, const void *data, const size_t size)
{
    purr_relay_rtc *u = user;
    if (channel == SEQUENCED || !size || size > 65535) return;
    const head h = {u->peer->reading, (uint32_t)size, channel == RELIABLE};
    if (!put(&u->in, h, data, IN_MOST) && h.reliable) u->state = PURR_RELAY_RTC_CLOSED; // The room can't be known without it
}

static void release(purr_relay_rtc *u, const double now)
{
    if (!u->out.count || now - u->released < APART) return;
    const uint32_t most = u->out.count / 4u > AT_ONCE ? u->out.count / 4u : AT_ONCE;
    head h;
    const uint8_t *data;
    for (uint32_t i = 0; i < most && (data = take(&u->out, &h)) != NULL; i++) rtc_peer_send(u->peer, DATAGRAMS, data, h.size);
    u->released = now;
}

static void update(purr_relay_rtc *u)
{
    if (u->state == PURR_RELAY_RTC_CLOSED) return;
    const double now = rtc_now();
    rtc_peer_update(u->peer, now);
    release(u, now);
    if (now - u->looked > 1.0) u->awake = now;
    u->looked = now;
    if (u->peer->state == RTC_PEER_FAILED) {
        u->state = PURR_RELAY_RTC_CLOSED;
    } else if (u->state == PURR_RELAY_RTC_OPEN) {
        rtc_ice *ice = &u->peer->ice;
        const double quiet = now - (ice->last_heard > u->awake ? ice->last_heard : u->awake);
        if (quiet > QUIET_SECONDS && ice->next_consent > now + ASK_EVERY) ice->next_consent = now + ASK_EVERY;
        if (quiet > LOST_SECONDS) {
            rtc_debug("relay: it said nothing for %.0f s", quiet);
            u->state = PURR_RELAY_RTC_CLOSED;
        }
        if (!u->finishing && u->in.count && now - (u->took > u->awake ? u->took : u->awake) > HUNG_SECONDS) {
            rtc_debug("relay: the game took nothing for %.0f s", HUNG_SECONDS);
            u->finishing = true;
            rtc_sctp_shutdown(&u->peer->sctp, now);
        }
    } else if (u->peer->state == RTC_PEER_OPEN) {
        u->state = PURR_RELAY_RTC_OPEN;
        u->took = now;
    }
}

// Until the socket has something, and no longer than a moment while datagrams wait for their turn
static void rest(const purr_relay_rtc *u, const rtc_socket socket, const bool waiting)
{
#ifdef _WIN32
    const LARGE_INTEGER moment = {.QuadPart = -10000}; // 100 ns each, from now
    if (waiting && u->timer && SetWaitableTimer(u->timer, &moment, 0, NULL, NULL, FALSE)) {
        WaitForSingleObject(u->timer, TICK_MS);
        return;
    }
#else
    (void)u;
#endif
    rtc_udp_wait(socket, waiting ? 1 : TICK_MS);
}

#ifdef _WIN32
static DWORD WINAPI run(LPVOID user)
#else
static void *run(void *user)
#endif
{
    purr_relay_rtc *u = user;
    // Its keys are made here: they take a while
    rtc_peer *peer = rtc_peer_to_server(channels, CHANNELS, hear, u);
    char *offer = peer ? malloc(4096) : NULL;
    const bool ready = offer && rtc_peer_offer(peer, offer, 4096);
    const rtc_socket socket = ready ? peer->ice.socket : RTC_NO_SOCKET;
    lock(u);
    u->peer = peer;
    u->offer = offer;
    if (!ready) u->state = PURR_RELAY_RTC_CLOSED;
    unlock(u);
    for (bool on = ready; on;) {
        lock(u);
        update(u);
        on = !u->stop && u->state != PURR_RELAY_RTC_CLOSED;
        const bool waiting = u->out.count != 0;
        unlock(u);
        if (on) rest(u, socket, waiting);
    }
    return 0;
}

purr_relay_rtc *purr_relay_rtc_open(const char *url)
{
    purr_relay_rtc *u = calloc(1, sizeof *u);
    if (!u) return NULL;
    if ((size_t)snprintf(u->url, sizeof u->url, "%s", url) >= sizeof u->url) {
        free(u);
        return NULL;
    }
    rtc_p256_prepare(); // Which the thread's keys and a match's own (gate.c) both use
#ifdef _WIN32
    InitializeSRWLock(&u->lock);
    u->timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    u->thread = CreateThread(NULL, 512 * 1024, run, u, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (u->thread) return u;
    if (u->timer) CloseHandle(u->timer);
#else
    pthread_mutex_init(&u->lock, NULL);
    if (pthread_create(&u->thread, NULL, run, u) == 0) return u;
    pthread_mutex_destroy(&u->lock);
#endif
    free(u);
    return NULL;
}

// Wakes the thread, with a byte to its own socket, which is no datagram of ours. Under the lock
static void wake(const purr_relay_rtc *u)
{
    static const uint8_t awake = 0xff;
    if (u->peer) rtc_udp_send(u->peer->ice.socket, (rtc_addr){0x7f000001u, rtc_socket_port(u->peer->ice.socket)}, &awake, 1);
}

// The gateway's answer, once it's here
static void read_answer(purr_relay_rtc *u)
{
    purr_io_error error = PURR_IO_FAILED;
    int32_t status = 0;
    uint8_t *data = NULL;
    uint32_t size = 0;
    if (!purr_request_poll(u->asked, &error, &status, &data, &size)) return;
    u->asked = 0;
    char type[16] = "", sdp[4096] = "";
    const rtc_json m = rtc_json_of((const char *)data, data ? size : 0u);
    const bool fine = error == PURR_IO_NONE && status == 200 && rtc_json_string(rtc_json_get(m, "type"), type, sizeof type)
        && rtc_json_string(rtc_json_get(m, "sdp"), sdp, sizeof sdp);
    free(data);
    if (!fine) rtc_debug("relay: the offer was answered %d", (int)status); // 503 where it has none free
    lock(u);
    if (fine) rtc_peer_description(u->peer, type, sdp);
    if (!u->peer->have_remote) u->state = PURR_RELAY_RTC_CLOSED;
    unlock(u);
}

int purr_relay_rtc_state(purr_relay_rtc *u)
{
    lock(u);
    char *offer = u->offer;
    u->offer = NULL;
    unlock(u);
    if (offer) {
        u->asked = purr_request_begin("POST", u->url, "Content-Type: application/json\r\n", (const uint8_t *)offer,
                                      (uint32_t)strlen(offer), ANSWER_SECONDS);
        free(offer);
        if (!u->asked) {
            lock(u);
            u->state = PURR_RELAY_RTC_CLOSED;
            unlock(u);
        }
    }
    if (u->asked) read_answer(u);
    lock(u);
    // Closed once what came before that was received: a goodbye comes right before its connection's end
    const int state = u->state == PURR_RELAY_RTC_CLOSED && u->in.count ? PURR_RELAY_RTC_OPEN : u->state;
    unlock(u);
    return state;
}

void purr_relay_rtc_send(purr_relay_rtc *u, const bool reliable, const void *data, const uint32_t size)
{
    if (!size || size > PURR_RELAY_RTC_MESSAGE_MOST) return;
    lock(u);
    if (u->state == PURR_RELAY_RTC_OPEN && !u->finishing) {
        if (reliable) {
            rtc_peer_send(u->peer, RELIABLE, data, size);
        } else {
            const bool first = !u->out.count;
            if (put(&u->out, (head){.size = size}, data, OUT_MOST) && first) wake(u);
        }
    }
    unlock(u);
}

uint32_t purr_relay_rtc_receive(purr_relay_rtc *u, void *out, const uint32_t capacity, bool *reliable, double *arrived)
{
    head h = {0};
    uint32_t size = 0;
    lock(u);
    u->took = rtc_now();
    const uint8_t *data;
    while (!size && (data = take(&u->in, &h)) != NULL) {
        if (h.size > capacity) continue;
        memcpy(out, data, h.size);
        *reliable = h.reliable;
        *arrived = h.arrived;
        size = h.size;
    }
    unlock(u);
    return size;
}

bool purr_relay_rtc_finish(purr_relay_rtc *u, const bool now)
{
    lock(u);
    if (!u->finishing) {
        u->finishing = true;
        if (u->state == PURR_RELAY_RTC_OPEN) {
            // What was sent last, a player's goodbye, goes before it
            head h;
            for (const uint8_t *data; (data = take(&u->out, &h)) != NULL;) rtc_peer_send(u->peer, DATAGRAMS, data, h.size);
            rtc_sctp_shutdown(&u->peer->sctp, rtc_now());
        }
    }
    const bool over = now || u->state != PURR_RELAY_RTC_OPEN;
    if (over && !u->stop) {
        u->stop = true;
        wake(u);
    }
    unlock(u);
    if (!over) return false;
#ifdef _WIN32
    WaitForSingleObject(u->thread, INFINITE);
    CloseHandle(u->thread);
    if (u->timer) CloseHandle(u->timer);
#else
    pthread_join(u->thread, NULL);
    pthread_mutex_destroy(&u->lock);
#endif
    if (u->asked) purr_fetch_forget(u->asked);
    rtc_peer_free(u->peer);
    free(u->offer);
    free(u->in.bytes);
    free(u->out.bytes);
    free(u);
    return true;
}

#endif
