// The sends of sessions' UDP (purr_platform_udp_open; platform/src/arrivals.h). On Windows a thread of the
// socket's own makes them, from what `send` left it, and elsewhere or with PURR_UDP_SEND=caller the caller does.
// What is on the
// wire is the same datagrams in the same order either way, which is what these hold both ways to; and where there
// is a thread, what a caller that writes faster than the socket sends gets: every one of its datagrams sent, the
// late ones by itself.

#if !defined(_WIN32)
#define _DEFAULT_SOURCE // setenv under strict C, with a Mac's INADDR_LOOPBACK
#endif

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <wchar.h>

#include "arrivals.h" // platform/src: a socket's sends with as little room as a test says
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#endif

#include <stdlib.h>
#include <string.h>

#include "purr/platform.h"
#include "purr/time.h"
#include "purr_test.h"
#include "own_socket.h" // platform/src: how each socket is opened
#include "rtc/rtc.h"

// The sockets opened from here on send as `how` says ("caller", or "" for what a socket does unasked: a thread
// of its own on Windows); NULL puts back what the process was started with, which every test does as it ends:
// the suite runs this program a second time with PURR_UDP_SEND=caller, for udp.c's sessions over real sockets.
static void send_on(const char *how)
{
    static char started[16];
    static bool known;
    if (!known) {
        const char *was = getenv("PURR_UDP_SEND");
        const size_t length = was ? strlen(was) : 0;
        if (length < sizeof started) memcpy(started, was ? was : "", length);
        known = true;
    }
    if (!how) how = started;
#ifdef _WIN32
    _putenv_s("PURR_UDP_SEND", how); // "" takes it out of the environment
#else
    if (how[0]) setenv("PURR_UDP_SEND", how, 1);
    else unsetenv("PURR_UDP_SEND");
#endif
}

// How long each datagram is, by its number: `bytes`, and every `nth` one `longer` (0: none is)
typedef struct lengths {
    uint32_t bytes;
    uint32_t longer;
    uint32_t nth;
} lengths;

static uint32_t length_of(const lengths l, const uint32_t number)
{
    return l.nth && number % l.nth == l.nth - 1u ? l.longer : l.bytes;
}

// The datagram that says its number, and that nothing else could be taken for: its length
static uint32_t numbered(uint8_t *out, const uint32_t number, const lengths l)
{
    const uint32_t size = length_of(l, number);
    memcpy(out, &number, 4);
    for (uint32_t i = 4; i < size; i++) out[i] = (uint8_t)(number * 7u + i * 13u + 5u);
    return size;
}

typedef struct numbers {
    uint32_t arrived;
    uint32_t next;    // One more than the highest number that arrived
    uint32_t wrong;   // Not a datagram that was sent: its size or its bytes
    uint32_t earlier; // After one that was written later, or twice
} numbers;

static void read_numbered(const purr_transport *t, numbers *got, const lengths l)
{
    uint8_t data[PURR_NET_MTU], sent[PURR_NET_MTU];
    purr_address from;
    uint32_t n;
    while ((n = t->receive(t->self, &from, data, sizeof data)) != 0) {
        uint32_t number = 0;
        if (n >= 4u) memcpy(&number, data, 4);
        if (n != length_of(l, number) || numbered(sent, number, l) != n || memcmp(data, sent, n) != 0) {
            got->wrong++;
            continue;
        }
        if (number < got->next) got->earlier++;
        else got->next = number + 1u;
        got->arrived++;
    }
}

// Reads until `count` arrived, for five seconds at the most
static void read_all_numbered(const purr_transport *t, numbers *got, const lengths l, const uint32_t count)
{
    const uint64_t began = purr_time_now_ns();
    for (;;) {
        read_numbered(t, got, l);
        if (got->arrived + got->wrong >= count || purr_time_now_ns() - began >= 5000000000ull) return;
        purr_yield();
    }
}

static uint16_t open_from(purr_transport *t, uint16_t port, const uint16_t end)
{
    while (!purr_platform_udp_open_local(port, t) && port < end) port++;
    return port;
}

// A burst written at once: 300 datagrams of 120 bytes, 36 kB, on Windows. Linux counts a datagram waiting to be read
// at what the kernel holds it in, about 1 kB on loopback, against a socket's 208 kB by default, and 300 of them
// overflow it: there the burst is 150, which still fills more than half of it
#ifdef _WIN32
#define BURST 300u
#else
#define BURST 150u
#endif

// `count` datagrams of 120 bytes, written at once: less than a socket holds unread, so that nothing is lost for a
// reader that comes late
static void datagrams_arrive_as_written(const char *how, const uint32_t count, const bool closes_at_once)
{
    const lengths l = {120, 0, 0};
    send_on(how);
    purr_transport to, from;
    const uint16_t port = open_from(&to, 47600, 47700);
    PURR_REQUIRE(port < 47700);
    PURR_REQUIRE(purr_platform_udp_open_local(0, &from));
    send_on(NULL);
    const purr_address address = {PURR_ADDRESS_IPV4, 0x7F000001u, port};
    uint8_t data[120];
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t size = numbered(data, i, l);
        from.send(from.self, address, data, size);
        // What was handed over is the transport's from then on: the caller's bytes are its own again
        memset(data, 0xEE, sizeof data);
    }
    // Closed with some or all of them not sent yet, where a thread sends them: they go first
    if (closes_at_once) from.close(from.self);
    numbers got = {0};
    read_all_numbered(&to, &got, l, count);
    PURR_CHECK(got.arrived == count);
    PURR_CHECK(got.wrong == 0);
    PURR_CHECK(got.earlier == 0);
    PURR_CHECK(got.next == count);
    if (!closes_at_once) {
        // And it goes on sending: one written once the rest had gone arrives too
        const uint32_t size = numbered(data, count, l);
        from.send(from.self, address, data, size);
        read_all_numbered(&to, &got, l, count + 1u);
        PURR_CHECK(got.arrived == count + 1u && got.next == count + 1u && got.wrong == 0 && got.earlier == 0);
        from.close(from.self);
    }
    to.close(to.self);
}

PURR_TEST(udp_datagrams_are_on_the_wire_whole_once_and_in_the_order_written)
{
    datagrams_arrive_as_written("", BURST, false);
    datagrams_arrive_as_written("caller", BURST, false);
}

// With three written, the thread has not woken when the transport closes; with a burst, it is sending
PURR_TEST(udp_what_was_written_and_not_sent_yet_goes_before_the_transport_closes)
{
    for (uint32_t i = 0; i < 20; i++) datagrams_arrive_as_written("", 3, true);
    datagrams_arrive_as_written("", BURST, true);
    datagrams_arrive_as_written("caller", 3, true);
    datagrams_arrive_as_written("caller", BURST, true);
}

static bool handed_on(const rtc_socket s)
{
#ifdef _WIN32
    DWORD flags = 0;
    return !GetHandleInformation((HANDLE)s, &flags) || (flags & HANDLE_FLAG_INHERIT) != 0;
#else
    const int flags = fcntl((int)s, F_GETFD);
    return flags < 0 || !(flags & FD_CLOEXEC);
#endif
}

// A program started while a room is open gets no copy of its connection: the relay hears that a player left when they
// leave, and not once that program ends (own_socket.h). An editor starts `purr edits` just so.
PURR_TEST(udp_a_program_started_beside_a_match_gets_none_of_its_sockets)
{
#ifdef _WIN32
    _putenv_s("PURR_RTC_LOCAL", "1"); // On loopback only
#else
    setenv("PURR_RTC_LOCAL", "1", 1);
#endif
    const rtc_socket udp = rtc_udp_open(); // (It starts the system's sockets, too)
    PURR_REQUIRE(udp != RTC_NO_SOCKET);
    const intptr_t listener = purr_own_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    PURR_REQUIRE(listener != -1);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
#ifdef _WIN32
    const SOCKET listens = (SOCKET)listener;
#else
    const int listens = (int)listener;
#endif
    PURR_REQUIRE(bind(listens, (const struct sockaddr *)&a, sizeof a) == 0 && listen(listens, 1) == 0);
    const rtc_socket tcp = rtc_tcp_connect((rtc_addr){0x7f000001u, rtc_socket_port(listener)});
    PURR_REQUIRE(tcp != RTC_NO_SOCKET);
    const rtc_socket accepted = purr_own_accept(listener);
    PURR_REQUIRE(accepted != RTC_NO_SOCKET);
    const rtc_socket all[] = {udp, listener, tcp, accepted};
    for (int i = 0; i < 4; i++) {
        PURR_CHECK(!handed_on(all[i]));
        rtc_socket_close(all[i]);
    }
}

#ifdef _WIN32

// A host can start another player while its UDP port is bound. The child inherits the event that
// keeps it alive during the rebind, but must not inherit the host's socket.
PURR_TEST(udp_an_inheriting_child_does_not_hold_the_host_port)
{
    const wchar_t *arg = wcsstr(GetCommandLineW(), L" --udp-done=");
    if (arg) {
        HANDLE done = (HANDLE)(uintptr_t)wcstoull(arg + wcslen(L" --udp-done="), NULL, 10);
        PURR_CHECK(WaitForSingleObject(done, 10000) == WAIT_OBJECT_0);
        return;
    }

    wchar_t exe[32768];
    const DWORD length = GetModuleFileNameW(NULL, exe, 32768);
    PURR_REQUIRE(length && length < 32768);
    purr_transport host = {0};
    uint16_t port = (uint16_t)(30000u + GetCurrentProcessId() % 10000u);
    const uint16_t end = (uint16_t)(port + 100u);
    while (port < end && !purr_platform_udp_open(port, &host)) port++;
    PURR_REQUIRE(port < end);

    SECURITY_ATTRIBUTES security = {.nLength = sizeof security, .bInheritHandle = TRUE};
    HANDLE done = CreateEventW(&security, TRUE, FALSE, NULL);
    wchar_t command[160];
    const int written = swprintf(command, 160, L"purr_platform_udp udp_an_inheriting_child_does_not_hold_the_host_port --udp-done=%llu",
                                 (unsigned long long)(uintptr_t)done);
    STARTUPINFOW startup = {.cb = sizeof startup};
    PROCESS_INFORMATION child = {0};
    const bool started = done && written > 0 && written < 160 &&
        CreateProcessW(exe, command, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &startup, &child);
    host.close(host.self);
    PURR_CHECK(started);
    if (started) {
        CloseHandle(child.hThread);
        purr_transport next = {0};
        const bool rebound = purr_platform_udp_open(port, &next);
        PURR_CHECK(rebound);
        PURR_CHECK(WaitForSingleObject(child.hProcess, 0) == WAIT_TIMEOUT);
        if (rebound) next.close(next.self);
        PURR_CHECK(SetEvent(done));
        PURR_CHECK(WaitForSingleObject(child.hProcess, 15000) == WAIT_OBJECT_0);
        DWORD status = 0;
        PURR_CHECK(GetExitCodeProcess(child.hProcess, &status) && status == 0);
        CloseHandle(child.hProcess);
    }
    if (done) CloseHandle(done);
}

// A socket of the test's own on the loopback address, read and sent through arrivals.h with as little room for
// unsent datagrams as the test says: udp.c's has a megabyte
static SOCKET local_socket(void)
{
    const SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return s;
    u_long nonblocking = 1;
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (ioctlsocket(s, FIONBIO, &nonblocking) != 0 || bind(s, (const struct sockaddr *)&a, sizeof a) != 0) {
        closesocket(s);
        return INVALID_SOCKET;
    }
    return s;
}

typedef struct sending {
    purr_transport to; // Where the datagrams go, and are read
    uint16_t port;
    SOCKET socket;
    purr_arrivals *from;
} sending;

static bool sending_open(sending *s, const char *how, const uint32_t room)
{
    s->port = open_from(&s->to, 47700, 47800); // (It starts the system's sockets, too)
    if (s->port >= 47800) return false;
    s->socket = local_socket();
    send_on(how);
    s->from = s->socket == INVALID_SOCKET ? NULL : purr_arrivals_start((uintptr_t)s->socket, 65536u, room);
    send_on(NULL);
    return s->from != NULL;
}

static void sending_close(sending *s)
{
    purr_arrivals_stop(s->from);
    closesocket(s->socket);
    s->to.close(s->to.self);
}

// Written faster than a socket sends, for long enough that the room fills: the caller sends what waits itself and
// its datagram has room then. Nothing is dropped, and every one arrives once, in the order written, whoever sent
// it; and the thread goes on sending afterwards.
PURR_TEST(udp_written_faster_than_the_socket_sends_the_caller_sends_what_waits_and_nothing_is_dropped)
{
    // 100 datagrams of 500 bytes, written at once, with room for eight: 50 kB, which a socket holds unread
    enum { DATAGRAMS = 100, BYTES = 500, ROOM = 8 * (BYTES + 8) };
    const lengths l = {BYTES, 0, 0};
    sending s;
    PURR_REQUIRE(sending_open(&s, "", ROOM));
    uint8_t data[BYTES];
    size_t most = 0;
    purr_arrivals_test_hold_wire(s.from, 1);
    for (uint32_t i = 0; i < DATAGRAMS; i++) {
        purr_arrivals_send(s.from, 0x7F000001u, s.port, data, numbered(data, i, l));
        const size_t waiting = purr_arrivals_waiting(s.from);
        if (i == 0) purr_arrivals_test_hold_wire(s.from, 0);
        if (waiting > most) most = waiting;
    }
    // They waited, for a thread to send them: the caller did not make each send as it wrote. Never more than
    // there is room for, twice: what is being sent, and what was written meanwhile.
    PURR_CHECK(most > 0);
    PURR_CHECK(most <= 2u * ROOM);
    numbers got = {0};
    read_all_numbered(&s.to, &got, l, DATAGRAMS);
    PURR_CHECK(got.arrived == DATAGRAMS);
    PURR_CHECK(got.wrong == 0);
    PURR_CHECK(got.earlier == 0);
    PURR_CHECK(got.next == DATAGRAMS);
    // ...and the next one written goes too
    purr_arrivals_send(s.from, 0x7F000001u, s.port, data, numbered(data, DATAGRAMS, l));
    read_all_numbered(&s.to, &got, l, DATAGRAMS + 1u);
    PURR_CHECK(got.arrived == DATAGRAMS + 1u && got.next == DATAGRAMS + 1u && got.wrong == 0 && got.earlier == 0);
    sending_close(&s);
}

// A datagram longer than all the room there is goes from the caller, after what was written before it and
// before what is written next.
PURR_TEST(udp_a_datagram_longer_than_the_room_goes_in_its_place)
{
    // Room for two of 100 bytes; every third is 500, which there is never room for. 23 kB.
    enum { DATAGRAMS = 99, ROOM = 2 * (100 + 8) };
    const lengths l = {100, 500, 3};
    sending s;
    PURR_REQUIRE(sending_open(&s, "", ROOM));
    uint8_t data[500];
    for (uint32_t i = 0; i < DATAGRAMS; i++) purr_arrivals_send(s.from, 0x7F000001u, s.port, data, numbered(data, i, l));
    numbers got = {0};
    read_all_numbered(&s.to, &got, l, DATAGRAMS);
    PURR_CHECK(got.arrived == DATAGRAMS);
    PURR_CHECK(got.wrong == 0);
    PURR_CHECK(got.earlier == 0);
    PURR_CHECK(got.next == DATAGRAMS);
    sending_close(&s);
}

// A frame reads, then writes. Its reads begin by sending what the frame before wrote and the thread has not sent
// yet, so a caller with nothing between its frames goes at the socket's pace, and no more than a frame's
// datagrams ever wait: sessions' tests run their frames so, and so does a server that is catching up.
PURR_TEST(udp_a_frames_reads_begin_with_the_frame_befores_datagrams_on_the_wire)
{
    // Room for all of a frame's, so that nothing but the next frame's reads makes the caller send. Ten frames of
    // forty datagrams of 100 bytes: 40 kB.
    enum { FRAMES = 10, DATAGRAMS = 40, BYTES = 100, ROOM = 65536 };
    const lengths l = {BYTES, 0, 0};
    sending s;
    PURR_REQUIRE(sending_open(&s, "", ROOM));
    uint8_t data[BYTES], none[64];
    uint32_t ip;
    uint16_t port;
    double arrived;
    size_t most = 0;
    for (uint32_t frame = 0; frame < FRAMES; frame++) {
        // Nothing comes to this socket: the frame's reads are one call
        PURR_CHECK(purr_arrivals_next(s.from, &ip, &port, none, sizeof none, &arrived) == 0);
        PURR_CHECK(purr_arrivals_waiting(s.from) == 0);
        if (frame == 0) purr_arrivals_test_hold_wire(s.from, 1);
        for (uint32_t i = 0; i < DATAGRAMS; i++) {
            purr_arrivals_send(s.from, 0x7F000001u, s.port, data, numbered(data, frame * DATAGRAMS + i, l));
        }
        const size_t waiting = purr_arrivals_waiting(s.from);
        if (frame == 0) purr_arrivals_test_hold_wire(s.from, 0);
        if (waiting > most) most = waiting;
        PURR_CHECK(waiting <= DATAGRAMS * (BYTES + 8u));
    }
    PURR_CHECK(most == DATAGRAMS * (BYTES + 8u)); // The first frame waited in full
    numbers got = {0};
    read_all_numbered(&s.to, &got, l, FRAMES * DATAGRAMS);
    PURR_CHECK(got.arrived == FRAMES * DATAGRAMS);
    PURR_CHECK(got.wrong == 0);
    PURR_CHECK(got.earlier == 0);
    sending_close(&s);
}

// Hands the thread `count` datagrams and returns once it is sending them: the first is at the other socket, and
// each of the rest takes it tens of microseconds. (A test that writes and goes straight on is always ahead of the
// thread, which takes longer to wake than a hundred datagrams take to write.)
static void thread_is_sending(sending *s, numbers *got, const lengths l, uint32_t *written, const uint32_t count)
{
    uint8_t data[PURR_NET_MTU];
    for (uint32_t i = 0; i < count; i++) purr_arrivals_send(s->from, 0x7F000001u, s->port, data, numbered(data, (*written)++, l));
    read_all_numbered(&s->to, got, l, *written - count + 1u);
}

// A frame's reads begin while the thread is still sending what it took of the frame before: they wait for those
// too. Nothing waits when the first read returns, and all of it is on the wire: a datagram the test then sends
// straight from the socket is behind every one of them.
PURR_TEST(udp_a_frames_reads_wait_for_what_the_thread_took_and_has_not_sent)
{
    // Five frames of forty datagrams of 200 bytes, each read at the other end before the next: 8 kB at a time
    enum { FRAMES = 5, DATAGRAMS = 40, BYTES = 200, ROOM = 65536 };
    const lengths l = {BYTES, 0, 0};
    sending s;
    PURR_REQUIRE(sending_open(&s, "", ROOM));
    struct sockaddr_in to;
    memset(&to, 0, sizeof to);
    to.sin_family = AF_INET;
    to.sin_port = htons(s.port);
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    uint8_t none[64], data[BYTES];
    uint32_t ip, written = 0;
    uint16_t port;
    double arrived;
    numbers got = {0};
    for (uint32_t frame = 0; frame < FRAMES; frame++) {
        thread_is_sending(&s, &got, l, &written, DATAGRAMS);
        PURR_CHECK(purr_arrivals_next(s.from, &ip, &port, none, sizeof none, &arrived) == 0);
        PURR_CHECK(purr_arrivals_waiting(s.from) == 0);
        const int size = (int)numbered(data, written++, l);
        PURR_CHECK(sendto(s.socket, (const char *)data, size, 0, (const struct sockaddr *)&to, sizeof to) == size);
        read_all_numbered(&s.to, &got, l, written);
        PURR_CHECK(got.arrived == written);
        PURR_CHECK(got.wrong == 0);
        PURR_CHECK(got.earlier == 0);
    }
    sending_close(&s);
}

// The room fills while the thread is sending what it took: the caller, which sends what waits itself then, waits
// for the thread's to have gone first. Two on the wire at once would put a later datagram before an earlier one,
// and the caller's next would be written over what the thread still reads.
PURR_TEST(udp_a_caller_with_no_room_left_sends_after_what_the_thread_is_sending)
{
    // Five rounds: the thread is given twenty and seen to have begun, then thirty are written at once into room
    // for twenty-four. 10 kB a round, read before the next.
    enum { ROUNDS = 5, FIRST = 20, THEN = 30, BYTES = 200, ROOM = 24 * (BYTES + 8) };
    const lengths l = {BYTES, 0, 0};
    sending s;
    PURR_REQUIRE(sending_open(&s, "", ROOM));
    uint8_t data[BYTES];
    uint32_t written = 0;
    numbers got = {0};
    for (uint32_t round = 0; round < ROUNDS; round++) {
        thread_is_sending(&s, &got, l, &written, FIRST);
        for (uint32_t i = 0; i < THEN; i++) purr_arrivals_send(s.from, 0x7F000001u, s.port, data, numbered(data, written++, l));
        read_all_numbered(&s.to, &got, l, written);
        PURR_CHECK(got.arrived == written);
        PURR_CHECK(got.wrong == 0);
        PURR_CHECK(got.earlier == 0);
    }
    sending_close(&s);
}

// With PURR_UDP_SEND=caller as the socket opens, every send is the caller's own, and nothing ever waits. With
// nothing said, or anything else, a thread sends them: a hundred written at once wait for it.
PURR_TEST(udp_a_callers_own_sends_never_wait_and_a_threads_do)
{
    enum { DATAGRAMS = 100, BYTES = 500 };
    const lengths l = {BYTES, 0, 0};
    static const char *const ways[] = {"caller", "", "callers"};
    for (uint32_t way = 0; way < 3; way++) {
        sending s;
        PURR_REQUIRE(sending_open(&s, ways[way], 65536u));
        uint8_t data[BYTES];
        size_t most = 0;
        purr_arrivals_test_hold_wire(s.from, 1);
        for (uint32_t i = 0; i < DATAGRAMS; i++) {
            purr_arrivals_send(s.from, 0x7F000001u, s.port, data, numbered(data, i, l));
            const size_t waiting = purr_arrivals_waiting(s.from);
            if (waiting > most) most = waiting;
        }
        purr_arrivals_test_hold_wire(s.from, 0);
        PURR_CHECK(most == (way == 0 ? 0u : DATAGRAMS * (BYTES + 8u)));
        numbers got = {0};
        read_all_numbered(&s.to, &got, l, DATAGRAMS);
        PURR_CHECK(got.arrived == DATAGRAMS && got.next == DATAGRAMS && got.wrong == 0 && got.earlier == 0);
        sending_close(&s);
    }
}

#endif
