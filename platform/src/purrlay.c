// Rooms on PurrLay (purrlay.h): PurrNet's relay, the one
// Unity's PurrTransport plays through, which carries every datagram of a match
// and counts it for the project the room belongs to.
//
// A room is found through PurrLay's balancer, plain GETs whose parameters are
// headers: the host lists the relays (/servers), takes the region whose relay
// answers first (/ping), checks the code is free (/join) and opens the room
// (/allocate_ws); a player joining asks for it by its code (/join). Both then
// go to the relay the balancer named and say who they are, one binary message
// of JSON: the room's name as the balancer gave it back and the secret it
// handed out, the host's or the players'. The relay takes binary messages
// only. Then it's a star: the host hears players join, leave and send
// ([0][id...], [1][id], [2][id][datagram], each id an int32 little-endian) and
// sends to one ([1][id][datagram]); a player sends and hears bare datagrams,
// all to and from the host.
//
// The way there is WebRTC where the relay has it (relay_rtc.h), and otherwise,
// or where the network lets none through in DIRECT_SECONDS, a WebSocket. Over
// a WebSocket everything is reliable and in order, and one lost packet holds
// up all that's behind it. Over WebRTC what a machine sends says its kind of
// delivery first ([1][id][4][datagram], a player's [4][datagram]): datagrams
// are like UDP's, and the rest is reliable. The two come apart there, so a
// player's datagram can be here before word of the player, or after it left:
// it's dropped, as over a network that lost it. The players of a room can each
// be there either way. A network that let no WebRTC through isn't asked again
// as the room changes hands or opens again.
//
// Host migration: a host that leaves its players behind leaves its room too,
// hostless, and PurrLay sends the players away. The room's key is the secret
// its players sign in with, which the host reads back once it has the room
// (/migration/current) and tells them. A player going to the room again claims
// it with that key (/migration/claim): the first gets the room's new host
// secret and hosts it; one that finds it claimed already (403, 409) reads the
// room's new players' secret (/migration/current) and joins whoever did. A
// room that's gone ended: its host sent its players away before it went.
//
// A host whose connection to the relay closes, as a phone's does going from
// Wi-Fi to mobile data, keeps its match and asks for its room again until it
// has it: a claim too, with the host's own secret. Granted, the players still
// in the room stay in it. A room that's gone, as one is that its host leaves
// alone, is opened again under its code, so an invite goes on working. Refused,
// a player has taken the match over (reopen).

#ifndef _WIN32
#define _DEFAULT_SOURCE // nanosleep under strict C
#endif

#include "purrlay.h"

#include <string.h>

bool purrlay_is_balancer(const char *url)
{
    return url && (strncmp(url, "https://", 8) == 0 || strncmp(url, "http://", 7) == 0);
}

#if !defined(__wasm__)

#include <stdio.h>
#include <stdlib.h>

#include "fetch.h"
#include "purr/platform.h"
#include "relay_rtc.h"
#include "rtc/rtc.h"

#define NUMBERS_FROM 0x40000000u // Its rooms' numbers, apart from rooms.c's own
#define ASK_SECONDS 10.0f        // A balancer's answer
#define PING_SECONDS 2.0         // How long the regions have to answer, before the first listed is taken
#define JOIN_SECONDS 10.0        // A room its host is still opening: asked for again until then
#define KEEP_ALIVE 10.0          // A host quiet this long tells the relay it's there
#define WANTED_SECONDS 8.0       // A room of the code this host wants, which may be its last run's: waited for until then
#define CHOSEN_SECONDS 2.0       // ...and one of a code it chose, which this player may have just closed
#define CODE_TRIES 5             // Codes tried before a host gives up on finding a free one
#define MOVE_SECONDS 20.0        // A match changing hands: the room's new host, to come to the relay
#define REOPEN_SECONDS 3.0       // A host that lost the relay: between one try to have its room again and the next...
#define REOPEN_CONNECT 10.0      // ...and how long the relay has to take it, in one
#define END_SECONDS 2.0          // A host ending its match: its players, to be out of the room, and the relay to answer
#define CLAIM_SECONDS 0.25       // ...and between two times a player asks for that room, refused by the relay in between
#define HELD_SECONDS 2.0         // ...and between two that it left unanswered, as it does those in a room with no host
#define STAY_SECONDS 0.25        // How long a player stays in the room it left, for its match to change hands
#define DIRECT_SECONDS 4.0       // How long WebRTC has to open, before the WebSocket
#define REGIONS_MOST 32
#define MESSAGE_MOST 65535 // The relay's WebSocket messages
#define LIKE_UDP 4         // PurrNet's transport's kind of delivery that is

enum {
    SERVERS,  // Host: listing the relays
    REGIONS,  // Host: which answers first
    PROBE,    // Host: whether the code is taken
    ALLOCATE, // Host: opening the room
    JOIN,     // Player: finding it
    CLAIM,    // Host migration: claiming the room
    CURRENT,  // ...claimed already: where its new host is
    CONNECT,  // Both: on the way to the relay, saying who they are
    LIVE,     // The relay said yes
};

typedef struct region {
    char name[64];
    char host[256];
    uint32_t ping; // The ping's request; 0 once answered or let go
} region;

typedef struct lay_player {
    int32_t id; // The relay's number for them
    uint32_t number;
} lay_player;

typedef struct lay_room {
    uint32_t number;
    bool hosting;
    bool failed;
    char why[400];
    int stage;
    char balancer[256];
    char key[128]; // The project's key, "" for the anonymous development relay
    char code[PURR_ROOM_CODE_LENGTH + 1];
    char name[320];   // The room's name as the balancer gave it back (p:<project>:<code> for a project's)
    char secret[160]; // What the relay knows this machine by
    char host[256];   // The relay's
    uint16_t port;
    bool ssl;
    uint32_t ask; // The balancer request in flight, 0 for none
    double asked;
    double ask_again; // A join whose room isn't there yet: when to ask again
    int tries;
    bool wanted; // The code is the one the game asked for (purr_platform_room_want): no other will do
    bool chosen; // ...or the one it opened this room with (purr_platform_room_host), whose player waits for an answer
    region regions[REGIONS_MOST];
    int region_count;
    int region; // The one picked
    char offer[320];       // Where the relay takes WebRTC offers, "" for nowhere
    purr_relay_rtc *direct; // The way there, NULL for `ws`
    rtc_ws ws;
    bool live; // One of the two is there
    double tried;  // How long WebRTC was given (DIRECT_SECONDS), and when that was last added to
    double looked;
    bool said_hello;
    lay_player players[PURR_PLAYERS_MOST];
    int player_count;
    uint32_t next_number;
    double opened, sent, arrived;
    bool warned_tiny;
    bool moving; // Host migration's
    int moved;   // purrlay_moved's answer, 0 until known
    char claim[160]; // The secret it claims the room with: its key, or a host's own that lost the relay
    bool reopening;  // A host that lost the relay, and is after its room again (reopen)
    double since;    // ...when it last had the room, and when it last went to the relay for it
    double connecting;
    uint32_t key_ask;                     // A host's /migration/current, for the room's key
    char room_key[PURR_ROOM_KEY_LENGTH + 1];
    double ending;  // When its match ended, with players in its room: its goodbye goes on since (purrlay_end)
    double staying; // A player's that closed it: until when it's in the room yet (purrlay_close), 0 for not
    bool finishing; // ...and it closes as RFC 6455 does, the players out
} lay_room;

static lay_room *room;
static lay_room *ended; // A room closed by the game, its goodbye to the relay going on
static uint32_t rooms_opened;
static bool no_direct; // This network lets no WebRTC through: known until the game opens or joins another room

bool purrlay_owns(const uint32_t number)
{
    return number >= NUMBERS_FROM;
}

uint32_t purrlay_current(void)
{
    return room ? room->number : 0;
}

// The way to the relay, whichever it is
static int link_state(lay_room *r) // RTC_WS_CONNECTING, RTC_WS_OPEN, or RTC_WS_CLOSED once it's lost
{
    if (!r->live) return RTC_WS_CLOSED;
    if (!r->direct) return r->ws.state == RTC_WS_OPEN || r->ws.state == RTC_WS_CLOSED ? r->ws.state : RTC_WS_CONNECTING;
    const int state = purr_relay_rtc_state(r->direct);
    return state == PURR_RELAY_RTC_OPEN ? RTC_WS_OPEN : state == PURR_RELAY_RTC_CLOSED ? RTC_WS_CLOSED : RTC_WS_CONNECTING;
}

// What the room says to its relay: reliable
static void link_say(lay_room *r, const void *data, const size_t size)
{
    if (r->direct) purr_relay_rtc_send(r->direct, true, data, (uint32_t)size);
    else rtc_ws_send_binary(&r->ws, data, size);
}

static void link_update(lay_room *r, const double now)
{
    if (r->live && !r->direct) rtc_ws_update(&r->ws, now); // The other has a thread of its own
}

static void link_close(lay_room *r)
{
    if (r->direct) (void)purr_relay_rtc_finish(r->direct, true);
    else if (r->live) rtc_ws_close(&r->ws);
    r->direct = NULL;
    r->live = false;
}

static void fail(lay_room *r, const char *why)
{
    if (r->failed) return;
    r->failed = true;
    if (r->moving && r->moved == 0) r->moved = -1;
    snprintf(r->why, sizeof r->why, "%s", why);
    fprintf(stderr, "purr: %s\n", why);
}

static void taken(lay_room *r)
{
    char why[160];
    snprintf(why, sizeof why, ROOM_TAKEN, r->code);
    fail(r, why);
}

// Header values go into a request as they are: only what a name or key holds.
static bool header_safe(const char *s)
{
    for (; *s; s++) {
        if (*s <= 0x20 || *s >= 0x7f) return false;
    }
    return true;
}

// Whether a refusal stands however often it's asked again: PurrLay said no, rather than that it can't now
static bool for_good(const int32_t status)
{
    return status >= 400 && status < 500 && status != 408 && status != 409 && status != 429;
}

// A host whose connection to the relay closed asks for its room again, from here: at once the first time, then every
// REOPEN_SECONDS. The match goes on meanwhile, with no one hearing it.
static void reopen(lay_room *r)
{
    const double now = rtc_now();
    link_close(r);
    r->said_hello = false;
    if (r->ask) purr_fetch_forget(r->ask);
    if (r->key_ask) purr_fetch_forget(r->key_ask);
    r->ask = r->key_ask = 0;
    r->room_key[0] = '\0'; // Another comes with the room
    if (!r->reopening) fprintf(stderr, "purr: lost the connection to PurrLay's relay; room %s opens again once it's back\n", r->code);
    r->ask_again = !r->reopening && now - r->since > REOPEN_SECONDS ? now : now + REOPEN_SECONDS;
    r->reopening = true;
    snprintf(r->claim, sizeof r->claim, "%s", r->secret);
    r->stage = CLAIM;
}

// A player on its way back to a match, refused by the relay, let go, or left waiting: the host it was to join went, and
// no one hosts the room, or another player took the match over since the room said how to join, and it has other
// secrets now. It asks again, up to MOVE_SECONDS in all.
static void claim_again(lay_room *r)
{
    link_close(r);
    r->said_hello = false;
    r->ask_again = rtc_now() + CLAIM_SECONDS;
    r->stage = CLAIM;
}

// The room `code` that this player closed, and stays in yet, is left now
static void leave_now(const char *code)
{
    if (ended && ended->staying > 0.0 && strcmp(ended->code, code) == 0) ended->staying = ended->ending = rtc_now();
}

static uint32_t ask(lay_room *r, const char *url, const bool with_code, const bool with_region, const bool with_claim)
{
    char headers[896];
    size_t n = (size_t)snprintf(headers, sizeof headers, "Cache-Control: no-cache\r\n");
    if (with_code) n += (size_t)snprintf(headers + n, sizeof headers - n, "name: %s\r\n", r->code);
    if (with_region && n < sizeof headers) {
        n += (size_t)snprintf(headers + n, sizeof headers - n, "region: %s\r\n", r->regions[r->region].name);
    }
    if (with_claim && n < sizeof headers) n += (size_t)snprintf(headers + n, sizeof headers - n, "migration_secret: %s\r\n", r->claim);
    if (r->key[0] && n < sizeof headers) snprintf(headers + n, sizeof headers - n, "project_key: %s\r\n", r->key);
    r->asked = rtc_now();
    return purr_request_begin("GET", url, headers, NULL, 0, ASK_SECONDS);
}

static uint32_t ask_balancer(lay_room *r, const char *path, const bool with_code, const bool with_region)
{
    char url[512];
    snprintf(url, sizeof url, "%s%s", r->balancer, path);
    return ask(r, url, with_code, with_region, strcmp(path, "/migration/claim") == 0);
}

// A finished request's answer: true once it's done, its status (0 if it never
// got one) and its body as text, which the caller frees.
static bool answer(const uint32_t ticket, int32_t *status, char **text)
{
    purr_io_error error = PURR_IO_FAILED;
    uint8_t *data = NULL;
    uint32_t size = 0;
    if (!purr_request_poll(ticket, &error, status, &data, &size)) return false;
    *text = malloc((size_t)size + 1);
    if (*text) {
        if (size) memcpy(*text, data, size);
        (*text)[size] = '\0';
    }
    free(data);
    if (error == PURR_IO_TIMED_OUT || !*text) *status = 0;
    if (!*text) *text = calloc(1, 1); // Out of memory: an empty answer, if even that
    return true;
}

// What a refusal says: the balancer's {error}, or what's known.
static void refused(lay_room *r, const char *doing, const int32_t status, const char *text)
{
    char said[256] = "", why[400];
    if (text) rtc_json_string(rtc_json_get(rtc_json_of(text, strlen(text)), "error"), said, sizeof said);
    const char *insecure = status == 0 && strncmp(r->balancer, "https://", 8) == 0 ? rtc_tls_missing() : NULL;
    if (insecure) {
        snprintf(why, sizeof why, "Online rooms need a secure connection. %s", insecure);
    } else if (status == 0) {
        snprintf(why, sizeof why, "PurrLay's balancer at %s didn't answer while %s. Check the connection and try again",
                 r->balancer, doing);
    } else {
        snprintf(why, sizeof why, "PurrLay refused %s (%d)%s%s", doing, (int)status, said[0] ? ": " : "", said);
    }
    fail(r, why);
}

static void new_code(char code[PURR_ROOM_CODE_LENGTH + 1])
{
    uint8_t random[PURR_ROOM_CODE_LENGTH];
    rtc_random(random, sizeof random);
    for (int i = 0; i < PURR_ROOM_CODE_LENGTH; i++) code[i] = PURR_ROOM_CODE_LETTERS[random[i] & 31];
    code[PURR_ROOM_CODE_LENGTH] = '\0';
}

// Where the relay is and what it knows this machine by, from /allocate_ws or /join.
static bool read_room(lay_room *r, const char *text)
{
    const rtc_json m = rtc_json_of(text, strlen(text));
    double port = 0;
    if (!rtc_json_string(rtc_json_get(m, "secret"), r->secret, sizeof r->secret)
        || !rtc_json_number(rtc_json_get(m, "port"), &port) || port <= 0 || port > 65535) {
        return false;
    }
    r->port = (uint16_t)port;
    const rtc_json ssl = rtc_json_get(m, "ssl");
    r->ssl = ssl.text && ssl.size >= 4 && memcmp(ssl.text, "true", 4) == 0;
    if (!rtc_json_string(rtc_json_get(m, "roomName"), r->name, sizeof r->name)) {
        snprintf(r->name, sizeof r->name, "%s", r->code);
    }
    char host[256];
    if (rtc_json_string(rtc_json_get(m, "host"), host, sizeof host) && host[0]) snprintf(r->host, sizeof r->host, "%s", host);
    char offer[320];
    r->offer[0] = '\0';
    if (rtc_json_string(rtc_json_get(m, "webRtcUrl"), offer, sizeof offer) && purr_relay_rtc_url(r->balancer, offer)) {
        memcpy(r->offer, offer, sizeof offer);
    }
    return r->host[0] != '\0';
}

static void use_websocket(lay_room *r)
{
    char url[320];
    snprintf(url, sizeof url, "%s://%s:%u/", r->ssl ? "wss" : "ws", r->host, (unsigned)r->port);
    link_close(r);
    r->connecting = rtc_now();
    r->live = rtc_ws_open(&r->ws, url, r->connecting);
    if (r->live) return;
    if (r->reopening) {
        reopen(r);
        return;
    }
    char why[400];
    snprintf(why, sizeof why, "can't reach PurrLay's relay at %s", url);
    fail(r, why);
}

static void connect_relay(lay_room *r)
{
    // The room's name and secret are the balancer's, in JSON: neither holds a quote or a backslash it would have to escape
    if (strpbrk(r->name, "\"\\") || strpbrk(r->secret, "\"\\")) {
        fail(r, "PurrLay's balancer sent a room name or secret this program can't use");
        return;
    }
    r->stage = CONNECT;
    link_close(r);
    r->direct = r->offer[0] && !no_direct ? purr_relay_rtc_open(r->offer) : NULL;
    r->live = r->direct != NULL;
    r->connecting = r->looked = rtc_now();
    r->tried = 0.0;
    if (!r->direct) use_websocket(r);
}

// Who this machine is, once the way there is open: not sent with a WebSocket's
// upgrade request, which a server may read up to its headers only.
static void say_hello(lay_room *r)
{
    // A host promises to say something every KEEP_ALIVE seconds: once it says nothing for longer, though its machine still
    // answers, the relay lets a player take the room over
    char hello[768];
    const int n = snprintf(hello, sizeof hello, "{\"roomName\":\"%s\",\"clientSecret\":\"%s\",\"nat\":false,\"webRtcP2P\":false%s}",
                           r->name, r->secret, r->hosting ? ",\"keepAlive\":true" : "");
    link_say(r, hello, (size_t)n);
    r->said_hello = true;
    r->sent = rtc_now();
}

// The balancer's answers, as they come.
static void advance(lay_room *r)
{
    const double now = rtc_now();
    int32_t status = 0;
    char *text = NULL;
    double quickest = 0.0; // The seconds the region picked took to answer
    switch (r->stage) {
    case SERVERS:
        if (!answer(r->ask, &status, &text)) return;
        r->ask = 0;
        if (status != 200 && r->reopening && !for_good(status)) {
            reopen(r);
            break;
        }
        if (status != 200) {
            refused(r, "listing its relays", status, text);
            break;
        }
        r->region_count = 0;
        {
            const rtc_json servers = rtc_json_get(rtc_json_of(text, strlen(text)), "servers");
            const char *at = NULL;
            rtc_json server;
            while (r->region_count < REGIONS_MOST && rtc_json_next(servers, &at, &server)) {
                const rtc_json draining = rtc_json_get(server, "draining");
                if (draining.text && draining.size >= 4 && memcmp(draining.text, "true", 4) == 0) continue;
                region *g = &r->regions[r->region_count];
                char api[256], url[300];
                if (!rtc_json_string(rtc_json_get(server, "region"), g->name, sizeof g->name)
                    || !rtc_json_string(rtc_json_get(server, "host"), g->host, sizeof g->host)
                    || !header_safe(g->name)) {
                    continue;
                }
                g->ping = 0;
                if (rtc_json_string(rtc_json_get(server, "apiEndpoint"), api, sizeof api) && api[0]) {
                    snprintf(url, sizeof url, "%s/ping", api);
                    g->ping = ask(r, url, false, false, false);
                }
                r->region_count++;
            }
        }
        if (!r->region_count && r->reopening) {
            reopen(r);
            break;
        }
        if (!r->region_count) {
            fail(r, "PurrLay has no free relay right now. Try again in a minute");
            break;
        }
        r->region = -1;
        r->asked = now;
        r->stage = REGIONS;
        break;
    case REGIONS:
        for (int i = 0; i < r->region_count; i++) { // The quickest of what a long frame let answer
            region *g = &r->regions[i];
            const double took = g->ping ? purr_request_took(g->ping) : 0.0;
            if (!g->ping || !answer(g->ping, &status, &text)) continue;
            g->ping = 0;
            if (status == 200 && (r->region < 0 || took < quickest)) {
                r->region = i;
                quickest = took;
            }
            free(text);
            text = NULL;
        }
        if (r->region < 0 && now - r->asked < PING_SECONDS) return;
        if (r->region < 0) r->region = 0; // None answered in time: the first listed
        for (int i = 0; i < r->region_count; i++) {
            if (r->regions[i].ping) purr_fetch_forget(r->regions[i].ping);
            r->regions[i].ping = 0;
        }
        snprintf(r->host, sizeof r->host, "%s", r->regions[r->region].host);
        if (r->reopening) { // Its code: what has it, if anything does, is its own room (CLAIM)
            r->ask = ask_balancer(r, "/allocate_ws", true, true);
            r->stage = ALLOCATE;
            break;
        }
        r->ask = ask_balancer(r, "/join", true, false);
        r->stage = PROBE;
        break;
    case PROBE:
        if (r->ask_again > 0.0) {
            if (now < r->ask_again) return;
            r->ask_again = 0.0;
            r->ask = ask_balancer(r, "/join", true, false);
            return;
        }
        if (!answer(r->ask, &status, &text)) return;
        r->ask = 0;
        if (status == 200 && r->wanted) {
            if (now - r->opened < (r->chosen ? CHOSEN_SECONDS : WANTED_SECONDS)) {
                r->ask_again = now + 1.0;
            } else if (r->chosen) {
                taken(r);
            } else {
                char why[256];
                snprintf(why, sizeof why, "another player hosts the room %s. Players on this computer can still join this match. To play over the internet too, join theirs or end it", r->code);
                fail(r, why);
            }
        } else if (status == 200) { // Taken: another code
            if (++r->tries >= CODE_TRIES) {
                fail(r, "PurrLay found no free room code. Try again");
                break;
            }
            new_code(r->code);
            r->ask = ask_balancer(r, "/join", true, false);
        } else if (status == 404) {
            r->ask = ask_balancer(r, "/allocate_ws", true, true);
            r->stage = ALLOCATE;
        } else {
            refused(r, "checking a room code", status, text);
        }
        break;
    case ALLOCATE:
        if (!answer(r->ask, &status, &text)) return;
        r->ask = 0;
        if (status != 200 && r->reopening && !for_good(status)) reopen(r); // (One that's there still is claimed)
        else if (r->chosen && status != 200 && (status == 409 || strstr(text, "lready exists") || strstr(text, "lready registered")))
            taken(r); // Another opened it since /join knew of none
        else if (status != 200) refused(r, "opening a room", status, text);
        else if (!read_room(r, text)) fail(r, "PurrLay's balancer opened a room but didn't say where its relay is");
        else {
            r->player_count = 0; // A new room, with none of the last one's players
            connect_relay(r);
        }
        break;
    case JOIN:
        if (r->ask_again > 0.0) {
            if (now < r->ask_again) return;
            r->ask_again = 0.0;
            r->ask = ask_balancer(r, "/join", true, false);
            return;
        }
        if (!answer(r->ask, &status, &text)) return;
        r->ask = 0;
        if (status == 404 && now - r->opened < JOIN_SECONDS) {
            r->ask_again = now + 0.5; // Its host may still be opening it
        } else if (status == 404) {
            char why[96];
            snprintf(why, sizeof why, "no room has the code %s", r->code);
            fail(r, why);
        } else if (status != 200) {
            refused(r, "joining the room", status, text);
        } else if (!read_room(r, text)) {
            fail(r, "PurrLay's balancer found the room but didn't say where its relay is");
        } else {
            connect_relay(r);
        }
        break;
    case CLAIM:
        if (r->ask_again > 0.0) {
            if (now < r->ask_again) return;
            r->ask_again = 0.0;
            r->ask = ask_balancer(r, "/migration/claim", true, false);
            if (!r->ask && r->reopening) reopen(r);
            else if (!r->ask) fail(r, "couldn't ask PurrLay's balancer for the room");
            return;
        }
        if (!answer(r->ask, &status, &text)) return;
        r->ask = 0;
        leave_now(r->code);
        if (status == 200) { // This machine hosts the room now, with the secret the claim gave
            r->hosting = true;
            if (read_room(r, text)) connect_relay(r);
            else fail(r, "PurrLay's balancer gave this machine the room but didn't say where its relay is");
        } else if (r->reopening && (status == 404 || strstr(text, "Room not found"))) { // PurrLay took it away
            r->ask = ask_balancer(r, "/servers", false, false);
            r->stage = SERVERS;
            if (!r->ask) reopen(r);
        } else if (r->reopening && status == 403 && !r->player_count && !r->wanted) {
            // No one was in it to take it over: it was granted to this machine, and the answer never got here
            fprintf(stderr, "purr: room %s can't be opened again, so the match gets another code\n", r->code);
            new_code(r->code);
            r->ask = ask_balancer(r, "/servers", false, false);
            r->stage = SERVERS;
            if (!r->ask) reopen(r);
        } else if (r->reopening && status == 403) {
            fail(r, "another player took the match over while this machine had lost PurrLay's relay");
        } else if (r->reopening && for_good(status)) {
            refused(r, "opening the room again", status, text);
        } else if (r->reopening) {
            reopen(r);
        } else if (status == 403 || status == 409) { // Another got there first, or its host is still in
            r->ask = ask_balancer(r, "/migration/current", true, false);
            r->stage = CURRENT;
        } else if (status == 404 || strstr(text, "Room not found")) {
            r->moved = -2; // Its host ended the match: it sent its players away, and PurrLay took the room away
            r->failed = true;
        } else {
            refused(r, "taking the match over", status, text);
        }
        break;
    case CURRENT:
        if (!answer(r->ask, &status, &text)) return;
        r->ask = 0;
        if (status == 404 || (status != 200 && strstr(text, "Room not found"))) {
            r->moved = -2;
            r->failed = true;
        } else if (status != 200) {
            refused(r, "finding the match's new host", status, text);
        } else if (!read_room(r, text)) {
            fail(r, "PurrLay's balancer found the room but didn't say where its relay is");
        } else {
            connect_relay(r);
        }
        break;
    default:
        break;
    }
    free(text);
}

// A host's room key, once PurrLay says it: the secret its players sign in with.
static void read_key(lay_room *r)
{
    int32_t status = 0;
    char *text = NULL;
    if (!r->key_ask || !answer(r->key_ask, &status, &text)) return;
    r->key_ask = 0;
    char secret[64] = "";
    if (status == 200 && rtc_json_string(rtc_json_get(rtc_json_of(text, strlen(text)), "secret"), secret, sizeof secret)) {
        // Letters and digits, as a room's key is (purr_session_set_room): PurrLay's are 32 hex digits
        bool fits = secret[0] && strlen(secret) <= PURR_ROOM_KEY_LENGTH;
        for (const char *c = secret; *c && fits; c++) {
            fits = (*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z');
        }
        if (fits) snprintf(r->room_key, sizeof r->room_key, "%s", secret);
    }
    free(text);
}

static lay_player *player_by_id(lay_room *r, const int32_t id)
{
    for (int i = 0; i < r->player_count; i++) {
        if (r->players[i].id == id) return &r->players[i];
    }
    return NULL;
}

static int32_t get_id(const uint8_t *p)
{
    return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24);
}

// The relay's next message, read: a datagram for the game (its size, the
// sender's number in `from`), 0 for one that isn't, -1 for none waiting.
static int64_t read_relay(lay_room *r, uint32_t *from, void *data, const uint32_t capacity)
{
    static uint8_t message[MESSAGE_MOST + 1];
    size_t size = 0;
    bool reliable = true;
    double arrived = 0.0;
    if (r->direct) size = purr_relay_rtc_receive(r->direct, message, sizeof message, &reliable, &arrived);
    else if (!rtc_ws_next_binary(&r->ws, message, sizeof message, &size)) return -1;
    else arrived = rtc_now();
    if (r->direct && !size) return -1;
    if (r->stage == CONNECT && !reliable) return 0; // The host's, ahead of the relay's yes
    if (r->stage == CONNECT) {
        if (size == 1 && message[0] == 3) {
            r->stage = LIVE; // Authenticated
            r->since = rtc_now();
            if (r->reopening) fprintf(stderr, "purr: room %s is open again\n", r->code);
            r->reopening = false;
            if (r->moving) r->moved = r->hosting ? 1 : 2;
            // A host tells its players the room's key: the players' secret, which PurrLay says
            if (r->hosting) r->key_ask = ask_balancer(r, "/migration/current", true, false);
        } else if (size == 1 && message[0] == 4 && r->reopening) {
            reopen(r);
            return -1; // Its connection went with it
        } else if (size == 1 && message[0] == 4 && r->moving && !r->hosting) {
            claim_again(r);
            return -1;
        } else if (size == 1 && message[0] == 4) {
            fail(r, r->hosting ? "PurrLay's relay refused this machine as the room's host"
                               : "PurrLay's relay refused this machine as a player of the room");
        }
        return 0;
    }
    if (!r->hosting) { // Everything a player hears is the host's datagrams
        if (size > capacity) return 0;
        memcpy(data, message, size);
        *from = 0;
        r->arrived = arrived;
        return (int64_t)size;
    }
    if (size < 5) return 0;
    const uint8_t type = message[0];
    if (type == 0) { // Players joined
        for (size_t at = 1; at + 4 <= size; at += 4) {
            const int32_t id = get_id(message + at);
            if (player_by_id(r, id) || r->player_count == PURR_PLAYERS_MOST) continue;
            r->players[r->player_count++] = (lay_player){id, r->next_number++};
        }
    } else if (type == 1) { // One left
        lay_player *p = player_by_id(r, get_id(message + 1));
        if (p) *p = r->players[--r->player_count];
    } else if (type == 2) { // One's datagram
        const lay_player *p = player_by_id(r, get_id(message + 1));
        if (!p || size - 5 > capacity) return 0;
        memcpy(data, message + 5, size - 5);
        *from = p->number;
        r->arrived = arrived;
        return (int64_t)(size - 5);
    }
    return 0;
}

static void pump(lay_room *r)
{
    if (r->failed) return;
    if (r->stage < CONNECT) advance(r);
    read_key(r);
    const double now = rtc_now();
    if (r->moving && r->moved == 0 && now - r->opened > MOVE_SECONDS) {
        fail(r, "the match's new host didn't reach PurrLay's relay in time");
        return;
    }
    if (!r->live) return;
    if (r->hosting && r->stage == LIVE && now - r->sent > KEEP_ALIVE) {
        static const uint8_t keep_alive[] = {0};
        link_say(r, keep_alive, sizeof keep_alive);
        r->sent = now;
    }
    link_update(r, now);
    if (r->stage == CONNECT && r->said_hello && r->moving && !r->hosting
        && (link_state(r) == RTC_WS_CLOSED || now - r->sent > HELD_SECONDS)) {
        claim_again(r);
        return;
    }
    if (r->stage == CONNECT && r->direct) {
        // The gateway has none free, or this network lets no WebRTC through
        const int state = link_state(r);
        // A game that stood still meanwhile, loading, didn't pass its answer on: that doesn't count
        r->tried += now - r->looked < 1.0 ? now - r->looked : 1.0;
        r->looked = now;
        const bool late = state == RTC_WS_CONNECTING && r->tried > DIRECT_SECONDS;
        if (late) no_direct = true;
        if (late || state == RTC_WS_CLOSED) {
            r->said_hello = false;
            use_websocket(r);
            if (!r->live) return;
        }
    }
    if (r->stage == CONNECT && !r->said_hello && link_state(r) == RTC_WS_OPEN) {
        say_hello(r);
        link_update(r, now); // On its way at once
    }
    const bool lost = link_state(r) == RTC_WS_CLOSED && (r->stage == LIVE || r->reopening);
    if (r->ending > 0.0) return; // Its match ended: it goes for good
    if (r->hosting && (lost || (r->reopening && r->stage == CONNECT && now - r->connecting > REOPEN_CONNECT))) reopen(r);
}

static uint32_t open_room(const bool hosting, const char *balancer, const char *project_key, const char *code)
{
    if (room) purrlay_close(room->number);
    room = calloc(1, sizeof *room);
    if (!room) return 0;
    lay_room *r = room;
    r->number = NUMBERS_FROM + ++rooms_opened;
    r->hosting = hosting;
    r->next_number = 1;
    r->opened = rtc_now();
    snprintf(r->balancer, sizeof r->balancer, "%s", balancer);
    const size_t length = strlen(r->balancer);
    if (length && r->balancer[length - 1] == '/') r->balancer[length - 1] = '\0';
    if (project_key && project_key[0]) {
        if (header_safe(project_key) && strlen(project_key) < sizeof r->key) {
            snprintf(r->key, sizeof r->key, "%s", project_key);
        } else {
            fail(r, "the project key is invalid. Link the project again in the PurrNet window");
            return r->number;
        }
    }
    if (hosting) {
        r->chosen = code != NULL;
        r->wanted = r->chosen || purr_platform_room_wanted(r->code);
        if (r->chosen) snprintf(r->code, sizeof r->code, "%s", code);
        else if (!r->wanted) new_code(r->code);
        r->ask = ask_balancer(r, "/servers", false, false);
        r->stage = SERVERS;
    } else {
        // Case and spaces don't matter
        size_t n = 0;
        bool valid = true;
        for (const char *c = code; *c && valid; c++) {
            if (*c == ' ') continue;
            const char upper = *c >= 'a' && *c <= 'z' ? (char)(*c - 'a' + 'A') : *c;
            valid = n < PURR_ROOM_CODE_LENGTH && strchr(PURR_ROOM_CODE_LETTERS, upper) != NULL;
            if (valid) r->code[n++] = upper;
        }
        if (!valid || n != PURR_ROOM_CODE_LENGTH) {
            char why[160];
            snprintf(why, sizeof why, "'%.32s' isn't a room code. A code is 6 letters and digits, like K7QF2M", code);
            fail(r, why);
            return r->number;
        }
        r->ask = ask_balancer(r, "/join", true, false);
        r->stage = JOIN;
    }
    if (!r->ask) fail(r, "couldn't ask PurrLay's balancer for a room");
    return r->number;
}

uint32_t purrlay_host(const char *balancer, const char *project_key, const char *code)
{
    no_direct = false;
    return open_room(true, balancer, project_key, code);
}

uint32_t purrlay_join(const char *balancer, const char *project_key, const char *code)
{
    no_direct = false;
    return open_room(false, balancer, project_key, code);
}

uint32_t purrlay_migrate(const char *balancer, const char *project_key, const char *code, const char *key)
{
    const uint32_t number = open_room(false, balancer, project_key, code);
    lay_room *r = room;
    if (!r || r->number != number) return number;
    r->moving = true;
    if (r->failed) {
        r->moved = -1;
        return number;
    }
    if (r->ask) purr_fetch_forget(r->ask); // The join open_room asked: a claim instead
    r->ask = 0;
    if (!key || !key[0] || strlen(key) > PURR_ROOM_KEY_LENGTH || !header_safe(key)) {
        fail(r, "can't take over this match's room, because its key is invalid");
        return number;
    }
    snprintf(r->claim, sizeof r->claim, "%s", key);
    if (ended && ended->staying > 0.0 && strcmp(ended->code, r->code) == 0) {
        ended->staying = ended->ending = rtc_now() + (double)ASK_SECONDS; // Until it's answered (leave_now)
    }
    r->ask = ask_balancer(r, "/migration/claim", true, false);
    r->stage = CLAIM;
    if (!r->ask) fail(r, "couldn't ask PurrLay's balancer for the room");
    return number;
}

int purrlay_moved(const uint32_t number)
{
    lay_room *r = room;
    if (!r || r->number != number) return -1;
    pump(r);
    // The relay's answer to who this machine is: read here, as nothing receives on the room until it's handed over
    uint32_t from = 0;
    uint8_t none[1];
    while (r->live && r->stage == CONNECT && !r->failed && read_relay(r, &from, none, 0) >= 0) {}
    if (r->live && link_state(r) == RTC_WS_CLOSED && !r->direct && r->moved == 0) {
        fail(r, "PurrLay's relay closed the room while this machine was reconnecting");
    }
    return r->moved;
}

void purrlay_key(char *out, const size_t size)
{
    if (room) pump(room);
    const bool shown = room && !room->failed && room->hosting && room->stage == LIVE;
    if (size) snprintf(out, size, "%s", shown ? room->room_key : "");
}

// A room's goodbye a step further (see purrlay_end and purrlay_close): true
// once it's done, or END_SECONDS passed since it began, and the room's freed.
static bool goodbye_step(lay_room *r)
{
    const double now = rtc_now();
    const bool late = now - r->ending >= END_SECONDS;
    link_update(r, now);
    if (now < r->staying && link_state(r) == RTC_WS_OPEN) {
        uint32_t from = 0;
        uint8_t none[1];
        while (read_relay(r, &from, none, 0) >= 0) {
        }
        return false;
    }
    if (r->staying > 0.0 && !r->direct) { // A player's: the relay sees it closed
        rtc_ws_close(&r->ws);
        free(r);
        return true;
    }
    if (!r->finishing) {
        uint32_t from = 0;
        uint8_t none[1];
        while (r->player_count > 0 && read_relay(r, &from, none, 0) >= 0) {
        }
        if (r->player_count > 0 && link_state(r) == RTC_WS_OPEN && !late) return false;
        if (!r->direct) {
            rtc_ws_finish(&r->ws, now);
            rtc_ws_update(&r->ws, now); // On its way at once
        }
        r->finishing = true;
    }
    if (r->direct && !purr_relay_rtc_finish(r->direct, late)) return false;
    if (!r->direct && r->ws.state != RTC_WS_CLOSED && !late) return false;
    if (r->direct) r->direct = NULL; // Freed with its goodbye
    else rtc_ws_close(&r->ws);
    free(r);
    return true;
}

void purrlay_finish(void)
{
    if (ended) leave_now(ended->code);
    while (ended && !goodbye_step(ended)) rtc_nap();
    ended = NULL;
}

void purrlay_settle(void)
{
    if (ended && goodbye_step(ended)) ended = NULL;
}

void purrlay_close(const uint32_t number)
{
    if (!room || room->number != number) return;
    if (room->ask) purr_fetch_forget(room->ask);
    if (room->key_ask) purr_fetch_forget(room->key_ask);
    for (int i = 0; i < room->region_count; i++) {
        if (room->regions[i].ping) purr_fetch_forget(room->regions[i].ping);
    }
    // Over WebRTC every room says goodbye: nothing else tells the relay for 20 s, where a socket's closing does. A host
    // that hands its match over leaves its players in the room, and PurrLay takes away one it left with none: a player
    // sent on to another host may be out before the relay knows its host is, whose goodbye is on its way yet. So a
    // player stays a moment, and one that goes on (purrlay_migrate) until PurrLay answered what it asked.
    if (room->ending <= 0.0 && link_state(room) == RTC_WS_OPEN && !room->hosting && room->stage == LIVE) {
        room->ending = room->staying = rtc_now() + STAY_SECONDS;
    } else if (room->direct && room->ending <= 0.0 && link_state(room) == RTC_WS_OPEN) {
        room->ending = rtc_now();
        room->player_count = 0;
        (void)purr_relay_rtc_finish(room->direct, false); // Its first goes at once
    }
    if (room->ending > 0.0 && room->live) { // Its goodbye goes on: purrlay_settle, or as the program ends
        static bool registered;
        purrlay_finish(); // A goodbye still going on from before: rare, and over by END_SECONDS
        ended = room;
        room = NULL;
        if (!registered) registered = atexit(purrlay_finish) == 0;
        return;
    }
    link_close(room);
    free(room);
    room = NULL;
}

// The host sends its players away ([2][id] each), then goes: PurrLay keeps a
// room whose host left players behind, for them to take over, and takes away
// one it left with none. A kick only closes the player's connection: the
// player is out of the room once that's done, which the relay tells the host
// ([1][id]), and a host gone before then leaves a room with players in it. So
// the host stays until it heard each one left. A game may quit right after,
// and a socket closed on what it didn't read is reset, which loses what the
// relay hadn't read yet: so it then closes as RFC 6455 does (rtc_ws_finish),
// for the relay's answer, and WebRTC as SCTP does. Neither waits in this frame: the room's goodbye goes
// on after the game closes it, a step each frame (purrlay_settle, which
// rooms.c calls with its own goodbyes), and is finished as the program ends
// (atexit). All of it up to END_SECONDS; only a host with players in its room
// says goodbye so.
void purrlay_end(const uint32_t number)
{
    if (!room || room->number != number || !room->live) return;
    if (room->hosting && room->stage == LIVE && room->player_count > 0) {
        for (int i = 0; i < room->player_count; i++) {
            uint8_t away[5] = {2};
            for (int b = 0; b < 4; b++) away[1 + b] = (uint8_t)((uint32_t)room->players[i].id >> (8 * b));
            link_say(room, away, sizeof away);
        }
        link_update(room, rtc_now()); // On their way at once
        room->ending = rtc_now();
        return;
    }
    if (room->direct && link_state(room) == RTC_WS_OPEN) return; // Closing the room says goodbye
    link_close(room);
}

void purrlay_code(char *out, const size_t size)
{
    if (room) pump(room);
    const bool shown = room && !room->failed && room->stage == LIVE;
    if (size) snprintf(out, size, "%s", shown ? room->code : "");
}

bool purrlay_failed(void)
{
    if (!room) return false;
    pump(room);
    const bool trying = room->direct && room->stage == CONNECT; // It has a WebSocket to go over yet
    if (room->live && !trying && link_state(room) == RTC_WS_CLOSED && !room->failed) {
        // The relay's gone, or sent this machine away: the host left, or the room closed.
        // A live client losing its host may migrate quietly (no info logs on stderr).
        if (!room->hosting && room->stage == LIVE) room->failed = true;
        else fail(room, room->hosting ? "PurrLay's relay closed the connection before the room was open"
                                      : "couldn't reach the room's host through PurrLay");
    }
    return room->failed;
}

const char *purrlay_why(void)
{
    return room && room->failed ? room->why : "";
}

void purrlay_send(const uint32_t number, const uint32_t to, const void *data, const uint32_t size)
{
    lay_room *r = room;
    if (!r || r->number != number || r->stage != LIVE || !r->live || size > MESSAGE_MOST - 6) return;
    static uint8_t message[MESSAGE_MOST];
    uint32_t front = 0; // What the relay reads before the datagram
    if (!r->hosting) {
        if (size <= 1) { // The relay drops a player's message of one byte
            if (!r->warned_tiny) fprintf(stderr, "purr: a datagram of %u byte can't go through PurrLay\n", (unsigned)size);
            r->warned_tiny = true;
            return;
        }
    } else {
        int32_t id = -1;
        for (int i = 0; i < r->player_count; i++) {
            if (r->players[i].number == to) id = r->players[i].id;
        }
        if (id < 0) return;
        message[front++] = 1; // Send to one
        for (int i = 0; i < 4; i++) message[front++] = (uint8_t)((uint32_t)id >> (8 * i));
    }
    if (r->direct) message[front++] = LIKE_UDP;
    memcpy(message + front, data, size);
    if (r->direct) purr_relay_rtc_send(r->direct, false, message, front + size);
    else rtc_ws_send_binary(&r->ws, message, (size_t)front + size);
    r->sent = rtc_now();
}

void purrlay_flush(const uint32_t number)
{
    if (room && room->number == number && room->stage == LIVE) link_update(room, rtc_now());
}

uint32_t purrlay_receive(const uint32_t number, uint32_t *from, void *data, const uint32_t capacity)
{
    if (!room || room->number != number) return 0;
    for (int attempt = 0; attempt < 2; attempt++) {
        if (room->live) {
            int64_t got;
            while ((got = read_relay(room, from, data, capacity)) >= 0) {
                if (got > 0) return (uint32_t)got;
            }
        }
        if (attempt == 0) pump(room); // Nothing waiting: see what's come
        if (!room || room->number != number) return 0;
    }
    return 0;
}

bool purrlay_reliable(const uint32_t number)
{
    return room && room->number == number && room->stage == LIVE && room->live && !room->direct;
}

double purrlay_arrived(void)
{
    return room ? room->arrived : 0.0;
}

#endif
