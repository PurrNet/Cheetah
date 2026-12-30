// The WebSocket client (src/rtc/ws.c) against a server in this program, which writes what a test tells it to.

#ifndef _WIN32
#define _DEFAULT_SOURCE // A Mac's INADDR_LOOPBACK under strict C
#include <arpa/inet.h>
#include <netinet/in.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "own_socket.h"
#include "purr_test.h"
#include "rtc/rtc.h"

// A client and a server that shook hands. The server's `end` is closed by whoever asked for it.
static bool meet(rtc_ws *w, rtc_socket *end)
{
    rtc_socket_close(rtc_udp_open()); // Which starts the system's sockets
    const intptr_t listener = purr_own_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
#ifdef _WIN32
    const SOCKET listens = (SOCKET)listener;
#else
    const int listens = (int)listener;
#endif
    if (listener == -1 || bind(listens, (const struct sockaddr *)&a, sizeof a) != 0 || listen(listens, 1) != 0) return false;
    char url[64];
    snprintf(url, sizeof url, "ws://127.0.0.1:%u/", (unsigned)rtc_socket_port(listener));
    if (!rtc_ws_open(w, url, rtc_now())) return false;
    *end = purr_own_accept(listener);
    rtc_socket_close(listener);
    if (*end == RTC_NO_SOCKET) return false;
#ifdef _WIN32
    if (ioctlsocket((SOCKET)*end, (long)FIONBIO, &(u_long){1}) != 0) return false;
#else
    if (fcntl((int)*end, F_SETFL, O_NONBLOCK) != 0) return false;
#endif
    char asked[1024] = "";
    for (size_t n = 0; !strstr(asked, "\r\n\r\n");) {
        rtc_ws_update(w, rtc_now());
        rtc_socket_wait(*end, true, false, 10);
        const int got = rtc_tcp_receive(*end, asked + n, sizeof asked - 1 - n);
        if (got < 0 || w->state != RTC_WS_CONNECTING) return false;
        asked[n += (size_t)got] = 0;
    }
    // The key it says with a fixed one of the protocol's, hashed, in base64
    static const char letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint8_t hash[21] = {0};
    rtc_sha1 s;
    rtc_sha1_init(&s);
    rtc_sha1_add(&s, w->key, strlen(w->key));
    rtc_sha1_add(&s, "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", 36);
    rtc_sha1_end(&s, hash);
    char accept[29] = "";
    for (int i = 0; i < 7; i++) {
        const uint32_t v = (uint32_t)hash[3 * i] << 16 | (uint32_t)hash[3 * i + 1] << 8 | hash[3 * i + 2];
        for (int j = 0; j < 4; j++) accept[4 * i + j] = letters[v >> (18 - 6 * j) & 63];
    }
    accept[27] = '=';
    char answer[256];
    const int size = snprintf(answer, sizeof answer, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n"
                                                     "Connection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n", accept);
    if (rtc_tcp_send(*end, answer, (size_t)size) != size) return false;
    for (const double until = rtc_now() + 10.0; w->state == RTC_WS_CONNECTING && rtc_now() < until;) rtc_ws_update(w, rtc_now());
    return w->state == RTC_WS_OPEN;
}

enum { MESSAGE = 1033, MESSAGES = 2000, FRAME = MESSAGE + 4 };

// A relay sends a page of a world, 265 KB, at once, and a program may stand still while more comes
PURR_TEST(websocket_much_that_nobody_read_yet_waits)
{
    rtc_ws w;
    rtc_socket end = RTC_NO_SOCKET;
    PURR_REQUIRE(meet(&w, &end));
    const size_t size = (size_t)MESSAGES * FRAME;
    uint8_t *all = malloc(size), got[MESSAGE + 1];
    PURR_REQUIRE(all != NULL);
    for (size_t i = 0; i < MESSAGES; i++) {
        uint8_t *m = all + i * FRAME;
        memset(m, (int)(i % 251u), FRAME);
        memcpy(m, (const uint8_t[]){0x82, 126, MESSAGE >> 8, MESSAGE & 255}, 4);
    }
    // The client's updates read what comes, and the program none of it, until no more goes in anywhere
    size_t sent = 0;
    for (int still = 0; still < 20;) {
        const int n = rtc_tcp_send(end, all + sent, size - sent < 65536u ? size - sent : 65536u);
        PURR_REQUIRE(n >= 0);
        sent += (size_t)n;
        still = n ? 0 : still + 1;
        if (!n) rtc_socket_wait(end, false, true, 5);
        rtc_ws_update(&w, rtc_now());
        PURR_REQUIRE(w.state == RTC_WS_OPEN);
        if (sent == size) break;
    }
    uint32_t heard = 0;
    for (const double until = rtc_now() + 20.0; heard < MESSAGES && rtc_now() < until;) {
        if (sent < size) {
            const int n = rtc_tcp_send(end, all + sent, size - sent < 65536u ? size - sent : 65536u);
            PURR_REQUIRE(n >= 0);
            sent += (size_t)n;
        }
        rtc_ws_update(&w, rtc_now());
        PURR_REQUIRE(w.state == RTC_WS_OPEN);
        for (size_t n = 0; rtc_ws_next_binary(&w, got, sizeof got, &n); heard++) {
            PURR_REQUIRE(n == MESSAGE && got[0] == heard % 251u && got[MESSAGE - 1] == heard % 251u);
        }
    }
    PURR_CHECK(heard == MESSAGES);
    free(all);
    rtc_ws_close(&w);
    rtc_socket_close(end);
}

// One that never fits ends the connection, as no other could come after it
PURR_TEST(websocket_a_message_too_big_ends_it)
{
    static const uint8_t heads[][10] = {{0x82, 127, 0, 0, 0, 0, 0, 4, 0, 0}, {0x82, 127, 0, 0, 0, 0, 0, 3, 0xff, 0xfa},
                                        {0x82, 127, 255, 255, 255, 255, 255, 255, 255, 255}};
    for (int i = 0; i < 3; i++) {
        rtc_ws w;
        rtc_socket end = RTC_NO_SOCKET;
        PURR_REQUIRE(meet(&w, &end));
        PURR_REQUIRE(rtc_tcp_send(end, heads[i], sizeof heads[i]) == (int)sizeof heads[i]);
        uint8_t got[16];
        size_t n = 0;
        for (const double until = rtc_now() + 10.0; w.state == RTC_WS_OPEN && rtc_now() < until;) {
            rtc_ws_update(&w, rtc_now());
            PURR_CHECK(!rtc_ws_next_binary(&w, got, sizeof got, &n));
        }
        PURR_CHECK(w.state == RTC_WS_CLOSED);
        rtc_ws_close(&w);
        rtc_socket_close(end);
    }
}
