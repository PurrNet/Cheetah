// A match opened on a port another program has (Session.Open(7777)), as a menu that waits for it hears how that went, and as
// the game's developer is told. Run hidden, so the port is this machine's alone. The frames are in made-up time.

#if !defined(_WIN32)
#define _DEFAULT_SOURCE // setenv under strict C, with a Mac's INADDR_LOOPBACK
#endif

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/embed.h"
#include "purr/platform.h"
#include "purr/run.h"
#include "purr/session.h"
#include "purr/time.h"

#include "embed_told.h"
#include "own_socket.h" // platform/src
#include "rtc/rtc.h"
#include "purr_test.h"

static char program[] = "embed";
static purr_embed *embed;
static const char *const nowhere = "ws:///"; // An address with no machine in it, as every one is to a PC with no network

static void set_variable(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

// A match nobody else is in yet, whose rooms are on `relay`
static bool begin(const char *relay)
{
    set_variable("PURR_HIDDEN", "1");
    set_variable("PURR_RELAY", relay);
    char *argv[] = {program, (char *)"--hosting", (char *)"player", (char *)"--start"};
    embed = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 4, .argv = argv});
    if (!embed) return false;
    for (int i = 0; i < 6; i++) purr_embed_frame(embed, 1.0f / 60.0f, &(purr_embed_input){0}, 800.0f, 600.0f);
    return strcmp(told(embed), "connected 1\n") == 0 && strcmp(told_players(embed), "1") == 0;
}

static void run(const double seconds)
{
    for (int i = 0; i < (int)(seconds * 60.0 + 0.5); i++) purr_embed_frame(embed, 1.0f / 60.0f, &(purr_embed_input){0}, 800.0f, 600.0f);
}

static purr_embed_status status(void)
{
    purr_embed_status s;
    purr_embed_status_of(embed, &s);
    return s;
}

// A UDP port nobody has: one this machine takes, and lets go of
static uint16_t free_port(void)
{
    const uint32_t from = (uint32_t)(purr_time_now_ns() / 1000u);
    for (uint32_t i = 0; i < 64u; i++) {
        const uint16_t port = (uint16_t)(41000u + (from + i * 97u) % 20000u);
        purr_transport probe;
        if (!purr_platform_udp_open_local(port, &probe)) continue;
        probe.close(probe.self);
        return port;
    }
    return 0;
}

// What the game's developer is told since the last asking, a line each
static const char *said(void)
{
    static char all[4096];
    size_t size = 0;
    all[0] = '\0';
    for (purr_embed_said line; size < sizeof all && purr_embed_log_next(embed, &line);)
        if (line.kind == PURR_EMBED_LOG_NOTICE) size += (size_t)snprintf(all + size, sizeof all - size, "%s\n", line.text);
    return all;
}

// A server that takes connections and never says a word: its port
static intptr_t listen_silently(uint16_t *port)
{
    rtc_socket_close(rtc_udp_open()); // (It starts the system's sockets)
    const intptr_t listener = purr_own_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
#ifdef _WIN32
    const SOCKET s = (SOCKET)listener;
#else
    const int s = (int)listener;
#endif
    if (listener == -1 || bind(s, (const struct sockaddr *)&a, sizeof a) != 0 || listen(s, 8) != 0) return -1;
    *port = rtc_socket_port(listener);
    return listener;
}

// Another program has the port: the match opens in its room alone, and both the player and the developer hear so at once
PURR_TEST(embed_port_that_another_program_has_leaves_the_room)
{
    char want[300], relay[64];
    uint16_t silent = 0;
    const uint16_t port = free_port();
    const intptr_t listener = listen_silently(&silent);
    purr_transport other;
    PURR_REQUIRE(port && listener != -1 && purr_platform_udp_open_local(port, &other));
    snprintf(relay, sizeof relay, "ws://127.0.0.1:%u", (unsigned)silent);
    PURR_REQUIRE(begin(relay));
    (void)said();
    const uint32_t asked = purr_embed_request(embed, PURR_REQUEST_OPEN, NULL, port);
    PURR_REQUIRE(asked != 0u);
    run(0.1);
    const purr_embed_status s = status();
    PURR_CHECK(s.open && s.room[0]);
    snprintf(want, sizeof want, "room %s\nasked %u: ok %s: Port %u isn't open on this machine (another program may have it). Players can "
             "join by the room's code.\n", s.room, (unsigned)asked, s.room, (unsigned)port);
    PURR_CHECK(strcmp(told(embed), want) == 0);
    snprintf(want, sizeof want, "Port %u isn't open on this machine", (unsigned)port);
    PURR_CHECK(strncmp(s.message, want, strlen(want)) == 0);
    snprintf(want, sizeof want, "this machine can't take players on port %u, so they can only join by the room's code. Another program "
             "may have the port", (unsigned)port);
    PURR_CHECK(strstr(said(), want) != NULL);
    purr_embed_destroy(embed);
    other.close(other.self);
    rtc_socket_close(listener);
}

// ...and with no relay either nobody can join, which isn't the internet's fault alone
PURR_TEST(embed_port_that_another_program_has_is_told_with_no_room_too)
{
    char want[300];
    const uint16_t port = free_port();
    purr_transport other;
    PURR_REQUIRE(port && purr_platform_udp_open_local(port, &other));
    PURR_REQUIRE(begin(nowhere));
    const uint32_t asked = purr_embed_request(embed, PURR_REQUEST_OPEN, NULL, port);
    run(1.0);
    snprintf(want, sizeof want, "Port %u isn't open on this machine (another program may have it), so nobody can join yet. ", (unsigned)port);
    PURR_CHECK(told(embed)[0] == '\0' && status().open && strncmp(status().message, want, strlen(want)) == 0);
    PURR_CHECK(strstr(status().message, "yet. Can't reach the relay at ws:///") != NULL);
    run(20.0);
    snprintf(want, sizeof want, "asked %u: Failed: Port %u isn't open on this machine (another program may have it), so nobody can join "
             "yet. No room code came in 20 seconds.", (unsigned)asked, (unsigned)port);
    PURR_CHECK(strncmp(told(embed), want, strlen(want)) == 0);
    purr_embed_destroy(embed);
    other.close(other.self);
}

// An open that says no port is for the room, and says nothing of one
PURR_TEST(embed_port_unsaid_says_nothing_of_a_port_another_program_has)
{
    char relay[64];
    uint16_t silent = 0;
    const intptr_t listener = listen_silently(&silent);
    PURR_REQUIRE(listener != -1);
    snprintf(relay, sizeof relay, "ws://127.0.0.1:%u", (unsigned)silent);
    purr_transport other = {0};
    const bool mine = purr_platform_udp_open_local(PURR_DEFAULT_PORT, &other); // Or another program really has it
    PURR_REQUIRE(begin(relay));
    (void)said();
    PURR_CHECK(purr_embed_request(embed, PURR_REQUEST_OPEN, NULL, PURR_PORT_UNSAID) != 0u);
    run(0.1);
    PURR_CHECK(status().open && status().room[0] && !strstr(status().message, "Port") && !said()[0]);
    PURR_CHECK(strstr(told(embed), "ok ") != NULL);
    purr_embed_destroy(embed);
    if (mine) other.close(other.self);
    rtc_socket_close(listener);
}
