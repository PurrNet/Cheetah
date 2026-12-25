// What the framework's own UDP takes of a frame, to set beside what a PurrNet transport takes of one in Unity:
// a host's socket and its players', all on the loopback address.
// Each frame the host reads what arrived (purr_transport.receive until it has none) and sends every player one
// datagram (purr_transport.send for each), as a match's server does, and the two are timed apart. The players then
// read theirs and send the host one each, untimed: that is other machines' work. Frames come `ms` milliseconds
// apart, as a game's do, so nothing is measured warm that a game would find cold.
//
// And when what a frame sent was at the other end: every datagram says the frame it is of, and the socket that
// takes it says when it arrived (purr_transport.arrived, by the clock the frame is timed by), so each datagram's
// time from the frame's first send beginning, and from its last send returning, is known. A send that returns
// sooner because another thread does the sending puts the datagram on the wire later by that thread's waking:
// this is where that shows.
//
//     purr_platform_udp_cost [players] [bytes to the host] [bytes from it] [frames] [ms between frames]
//
// Run by hand in an optimized build for the numbers. The suite runs a few frames of it with nothing between them,
// for what it checks: every datagram sent arrives, as it was sent. On Windows a thread of the transport's own
// makes its sends (platform/src/arrivals.h); PURR_UDP_SEND=caller in the environment has the caller make each,
// which is what there is to compare with.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/platform.h"
#include "purr/time.h"

enum { MOST_PLAYERS = 64, LONGEST = PURR_NET_MTU };

static int by_time(const void *a, const void *b)
{
    const int64_t x = *(const int64_t *)a;
    const int64_t y = *(const int64_t *)b;
    return x < y ? -1 : x > y;
}

// The time `share` of the `count` were done in, in microseconds: sorts `times`
static double within(int64_t *times, const uint32_t count, const double share)
{
    if (!count) return 0.0;
    qsort(times, count, sizeof *times, by_time);
    uint32_t at = (uint32_t)((double)count * share);
    if (at >= count) at = count - 1;
    return (double)times[at] * 1e-3;
}

static double average(const int64_t *times, const uint32_t count)
{
    int64_t sum = 0;
    for (uint32_t i = 0; i < count; i++) sum += times[i];
    return count ? (double)sum * 1e-3 / (double)count : 0.0;
}

static uint32_t number(const int argc, char **argv, const int at, const uint32_t otherwise, const uint32_t least,
                       const uint32_t most)
{
    if (argc <= at) return otherwise;
    const unsigned long value = strtoul(argv[at], NULL, 10);
    if (value < least || value > most) {
        fprintf(stderr, "purr_platform_udp_cost: argument %d is %s, which isn't from %u to %u\n", at, argv[at], least, most);
        exit(2);
    }
    return (uint32_t)value;
}

static void wait_ns(const uint64_t since, const uint64_t ns)
{
    while (purr_time_now_ns() - since < ns) purr_yield();
}

// What the players read of the host's frames: when each datagram was at its socket, by the frame it says it is of
typedef struct taken {
    uint32_t frames, bytes;
    const uint8_t *sent;      // What every datagram holds after its frame's number
    const uint64_t *began_ns; // When each frame's first send began
    const uint64_t *ended_ns; // ...and its last returned
    int64_t *from_begin;      // For every datagram read: how long after its frame's sends began it arrived
    int64_t *from_end;        // ...and after they ended (under 0: before the frame's last send returned)
    uint64_t due;             // How many datagrams there are to read, and room for in the two above
    uint64_t read, timed, wrong;
} taken;

static void take(taken *t, const purr_transport *player, const uint8_t *data, const uint32_t size)
{
    uint32_t frame = UINT32_MAX;
    if (size >= 4u) memcpy(&frame, data, 4u);
    t->read++;
    if (size != t->bytes || frame >= t->frames || memcmp(data + 4u, t->sent + 4u, size - 4u) != 0) {
        t->wrong++;
        return;
    }
    if (t->timed == t->due) return; // One more than was sent: counted, and said at the end
    const int64_t arrived = (int64_t)(player->arrived(player->self) * 1e9);
    t->from_begin[t->timed] = arrived - (int64_t)t->began_ns[frame];
    t->from_end[t->timed] = arrived - (int64_t)t->ended_ns[frame];
    t->timed++;
}

int main(const int argc, char **argv)
{
    const uint32_t players = number(argc, argv, 1, 1, 1, MOST_PLAYERS);
    const uint32_t bytes_in = number(argc, argv, 2, 30, 1, LONGEST);
    const uint32_t bytes_out = number(argc, argv, 3, 40, 4, LONGEST); // (4: the frame's number goes first)
    const uint32_t frames = number(argc, argv, 4, 600, 1, 1000000);
    const uint32_t apart_ms = number(argc, argv, 5, 16, 0, 1000);

    purr_transport host;
    uint16_t port = 47400;
    while (!purr_platform_udp_open_local(port, &host) && port < 47500) port++;
    if (port == 47500) {
        fprintf(stderr, "purr_platform_udp_cost: no port from 47400 to 47499 is free on 127.0.0.1\n");
        return 1;
    }
    const purr_address to_host = {PURR_ADDRESS_IPV4, 0x7F000001u, port};
    purr_transport player[MOST_PLAYERS];
    for (uint32_t i = 0; i < players; i++) {
        if (!purr_platform_udp_open_local(0, &player[i])) {
            fprintf(stderr, "purr_platform_udp_cost: can't open a socket on 127.0.0.1 for player %u\n", i);
            return 1;
        }
    }

    uint8_t out[LONGEST], in[LONGEST], scratch[LONGEST];
    for (uint32_t i = 0; i < LONGEST; i++) out[i] = in[i] = (uint8_t)(i * 31u + 7u);

    // The host learns its players' addresses as a server does: from what they send first
    purr_address address[MOST_PLAYERS];
    uint32_t known = 0;
    for (uint32_t i = 0; i < players; i++) player[i].send(player[i].self, to_host, in, bytes_in);
    const uint64_t began = purr_time_now_ns();
    while (known < players && purr_time_now_ns() - began < 5000000000ull) {
        purr_address from;
        if (host.receive(host.self, &from, scratch, sizeof scratch)) address[known++] = from;
        else purr_yield();
    }
    if (known < players) {
        fprintf(stderr, "purr_platform_udp_cost: %u of %u players' first datagrams reached the host in 5 seconds\n", known, players);
        return 1;
    }
    // What the first timed frame reads
    for (uint32_t i = 0; i < players; i++) player[i].send(player[i].self, to_host, in, bytes_in);

    const uint64_t due = (uint64_t)frames * players;
    int64_t *receive_ns = calloc(frames, sizeof *receive_ns);
    int64_t *send_ns = calloc(frames, sizeof *send_ns);
    uint64_t *began_ns = calloc(frames, sizeof *began_ns);
    uint64_t *ended_ns = calloc(frames, sizeof *ended_ns);
    int64_t *from_begin = calloc((size_t)due, sizeof *from_begin);
    int64_t *from_end = calloc((size_t)due, sizeof *from_end);
    if (!receive_ns || !send_ns || !began_ns || !ended_ns || !from_begin || !from_end) return 1;
    taken got = {.frames = frames, .bytes = bytes_out, .sent = out, .began_ns = began_ns, .ended_ns = ended_ns,
                 .from_begin = from_begin, .from_end = from_end, .due = due};
    uint64_t host_read = 0, wrong = 0;
    uint64_t last = purr_time_now_ns();
    for (uint32_t f = 0; f < frames; f++) {
        wait_ns(last, (uint64_t)apart_ms * 1000000ull);
        last = purr_time_now_ns();

        const uint64_t a = purr_time_now_ns();
        purr_address from;
        uint32_t n;
        while ((n = host.receive(host.self, &from, scratch, sizeof scratch)) != 0) {
            host_read++;
            wrong += n != bytes_in || memcmp(scratch, in, n) != 0;
        }
        memcpy(out, &f, 4u);
        const uint64_t b = purr_time_now_ns();
        began_ns[f] = b;
        for (uint32_t i = 0; i < players; i++) host.send(host.self, address[i], out, bytes_out);
        const uint64_t c = purr_time_now_ns();
        ended_ns[f] = c;
        receive_ns[f] = (int64_t)(b - a);
        send_ns[f] = (int64_t)(c - b);

        // The other machines: each reads what it has and sends the host its next. A datagram that is not there
        // yet is read in a later frame, and says which frame it was of
        for (uint32_t i = 0; i < players; i++) {
            while ((n = player[i].receive(player[i].self, &from, scratch, sizeof scratch)) != 0) take(&got, &player[i], scratch, n);
            if (f + 1 < frames) player[i].send(player[i].self, to_host, in, bytes_in);
        }
    }

    // What was still on its way when the last frame read: nothing is lost on the loopback address
    const uint64_t ending = purr_time_now_ns();
    while ((host_read < due || got.read < due) && purr_time_now_ns() - ending < 5000000000ull) {
        purr_address from;
        uint32_t n;
        bool any = false;
        while ((n = host.receive(host.self, &from, scratch, sizeof scratch)) != 0) {
            host_read++;
            wrong += n != bytes_in || memcmp(scratch, in, n) != 0;
            any = true;
        }
        for (uint32_t i = 0; i < players; i++) {
            while ((n = player[i].receive(player[i].self, &from, scratch, sizeof scratch)) != 0) {
                take(&got, &player[i], scratch, n);
                any = true;
            }
        }
        if (!any) purr_yield();
    }

    const char *how = getenv("PURR_UDP_SEND");
#ifdef _WIN32
    const char *sender = how && strcmp(how, "caller") == 0 ? ", sends made by the caller (PURR_UDP_SEND=caller)"
                                                           : ", sends made by a thread of the socket's own";
#else
    const char *sender = ((void)how, "");
#endif
    const double receive_average = average(receive_ns, frames);
    const double send_average = average(send_ns, frames);
    printf("[measured] the framework's own UDP on 127.0.0.1, a host with %u player%s, %u frames %u ms apart%s: reading a "
           "frame's %u datagram%s of %u bytes takes %.1f microseconds on average, %.1f in the middle, %.1f for 99 "
           "frames in 100 and %.1f at worst; sending %u of %u bytes takes %.1f on average, %.1f in the middle, %.1f "
           "for 99 frames in 100 and %.1f at worst\n",
           players, players == 1 ? "" : "s", frames, apart_ms, sender, players, players == 1 ? "" : "s", bytes_in,
           receive_average, within(receive_ns, frames, 0.5), within(receive_ns, frames, 0.99),
           within(receive_ns, frames, 1.0), players, bytes_out, send_average, within(send_ns, frames, 0.5),
           within(send_ns, frames, 0.99), within(send_ns, frames, 1.0));
    const uint32_t timed = (uint32_t)got.timed;
    const double begin_average = average(from_begin, timed), end_average = average(from_end, timed);
    printf("[measured] ...and a datagram is at its player's socket %.1f microseconds after its frame's sends began on "
           "average, %.1f in the middle, %.1f for 99 in 100 and %.1f at worst; which is %.1f after the frame's last "
           "send returned on average, %.1f in the middle, %.1f for 99 in 100 and %.1f at worst (under 0: before it "
           "returned)\n",
           begin_average, within(from_begin, timed, 0.5), within(from_begin, timed, 0.99), within(from_begin, timed, 1.0),
           end_average, within(from_end, timed, 0.5), within(from_end, timed, 0.99), within(from_end, timed, 1.0));
    // What a busy machine does to a frame, which the worst alone says little of: how many were held up
    uint32_t slow_reads = 0, slow_sends = 0, slow_arrivals = 0;
    for (uint32_t f = 0; f < frames; f++) {
        slow_reads += receive_ns[f] > 1000000;
        slow_sends += send_ns[f] > 1000000;
    }
    for (uint32_t i = 0; i < timed; i++) slow_arrivals += from_begin[i] > 1000000;
    printf("[measured] ...of the %u frames, %u read and %u sent in over a millisecond, and %u of the %u datagrams "
           "arrived over a millisecond after their frame's sends began\n",
           frames, slow_reads, slow_sends, slow_arrivals, timed);
    free(receive_ns);
    free(send_ns);
    free(began_ns);
    free(ended_ns);
    free(from_begin);
    free(from_end);
    for (uint32_t i = 0; i < players; i++) player[i].close(player[i].self);
    host.close(host.self);

    if (host_read != due || got.read != due || wrong || got.wrong) {
        fprintf(stderr,
                "purr_platform_udp_cost: of %llu datagrams each way the host read %llu and the players %llu, %llu of "
                "them not as they were sent\n",
                (unsigned long long)due, (unsigned long long)host_read, (unsigned long long)got.read,
                (unsigned long long)(wrong + got.wrong));
        return 1;
    }
    return 0;
}
