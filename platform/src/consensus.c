// Consensus rooms, for every engine's program on desktop, phones and the web (consensus.h):
// a game's own, by a code, and those of another program's network, by the name it has there (purr_consensus_route), as
// Unity's NetworkManager has them.
//
// The balancer is asked for a ticket (GET /consensus/allocate to open a room, /consensus/join to enter one, every
// parameter a header), which names a relay and works once. The relay hears who this is, one message of JSON, and answers
// with this player's private seat token (0x84), then the match (0x80 on). From there every message is the session's
// (engine/src/session_consensus.h): this file only groups the ones of a frame, says some of them the loose way, and says
// when the link is lost.
//
// The relay is spoken to over UDP (relay_udp.h), a page over WebRTC (purr.js), where the ticket says how: what a lost
// packet held can come before the next round trip there. Where neither opens in time it's the relay's WebSocket, with the
// same ticket, which is said on one of them only.
//
// Over UDP and WebRTC the relay has a loose way too, whose messages come once or never and wait for none that was lost
// (0x95). This player's inputs go that way, each again with the next few while it can still be in time, and so do the
// players' packets, both ways: neither is worth anything late. All the rest, which everyone needs, stays in order.
//
// A room opened has a code this machine makes up, as a room of Player Hosted's has, and another where it's taken. The
// seat's token stays in this program's memory, and joining the room again gives it back, so a player keeps their number.
//
// With no project linked, only a program that registers builds (an engine's editor, a page's dev server) or a temporary
// game's page on purrgames.dev gets a room: it says its game's players in the key's place (`unlinked_players`), and its
// rooms are apart from every project's.

#ifndef _WIN32
#define _DEFAULT_SOURCE // nanosleep under strict C
#endif

#include "consensus.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/network.h"
#include "purr/platform.h"
#include "purr/session.h"
#include "purr/time.h"
#include "purrlay.h"
#include "relay_rtc.h"
#include "rtc/rtc.h" // Its JSON

#define ASK_SECONDS 10.0f  // A balancer's answer
#define PING_SECONDS 5.0   // How long the regions have to answer, before the first listed is taken
#define STOOD_SECONDS 1.0  // ...of which a frame counts for this much at the most
#define EARLY_SECONDS 3.0  // How old a connection opened before its ticket may be: the relay hangs up on a silent one at 5
#define KNOWN_SECONDS 600.0 // How long the order the regions answered in is kept for the next room
#define ENTER_SECONDS 30.0 // From asking until the relay's welcome
#define REGISTER_SECONDS 30.0 // How long the program has to register the build
#define CODE_TRIES 5
#define MEET_SECONDS 0.5 // Between two tries at a room the game asked for by its code (`meets`)
#define CHANGE_SECONDS 1.0 // ...and at one whose players just changed the game's code
#define REGIONS_MOST 32u
#define LISTS_MOST 3u    // How often a player who joined asks where the relays are...
#define LIST_SECONDS 5.0 // ...and how long after a list without theirs
#define SEATS_MOST 8u
#define PLAYERS_MOST 64u
#define PACKET_MOST 1200u
#define INPUT_MOST 255u // The longest input a relay takes, its size being a byte
#define BATCH_MOST 8u
#define BATCH_HEAD 3u // 0x1e, how many, and which the others guess right: without the last where they guess none (0x17)
#define LOOSE_MOST 980u // The longest message that goes the loose way
#define LOOSE_TAKEN 0x95u // The relay's word that it takes them, with a key for them over UDP
#define AGAIN_MOST 4u // How often an input is said again, at the most
#define MARGIN_MOST 254u // Of the sixteenths of a tick an input came before its tick closed: 255 for one that didn't
#define REPORT_SECONDS 0.1 // How long hash reports wait for more, where they have a message of their own...
#define REPORT_CHECKPOINT 300u // ...but for these ticks', where who joins waits for the world they're of
#define OPENING_MOST 512u // PURR_START_OPENING
#define CLAIM_BYTES 45u // 0x1a, the tick, the hash and the chain of a world a player had before a lost connection
#if defined(__wasm__)
#define DIRECT_SECONDS 4.0 // How long UDP or WebRTC has to open, before the WebSocket
#else
#define DIRECT_SECONDS 3.0
#endif
#define LOCAL_SECONDS 5.0  // ENTER_SECONDS of a relay on this machine that's reached with no ticket
#define FREED_SECONDS 5.0  // A room this player just left has its name a moment longer: how long it's asked for again...
#define FREED_AGAIN 0.25   // ...and how often
#define NAME_MOST 64u      // A code, another network's name of a room, or a pass
#define MATCH_LENGTH 34u   // A pass begins with its match, m_ and 32 hex digits, whose room everyone knows by that
#define ROSTERS_MOST 64u
#define SEAT_SECONDS 3720.0 // How long a seat is kept, until the room's welcome says how long this one lasts

enum {
    WAIT,         // The room left before this one is still saying goodbye
    SERVERS,      // Listing the relays, for the region that answers first
    REGIONS,      // ...and pinging them
    GRANT,        // Asking for a ticket
    AGAIN,        // About to ask again, for a room the game asked for by its code
    UNREGISTERED, // The project doesn't know this build: the program registers it (purr_platform_consensus_registered)
    CONNECT,      // On the relay's WebSocket
    ADMIT,        // Waiting for the seat's token
    WELCOME,      // Admitted: the session's, whose first message says the match
    LIVE,
};

typedef struct lay_region {
    char name[64], host[256]; // `host` and `port`: its relay's WebSocket, "" for unsaid
    double port;
    uint32_t ping;     // 0 once answered or let go
    bool answered;     // Its ping was
    double took;       // ...in so many seconds, however late this program read it
    bool asked;        // It was asked for this room
} lay_region;

// An input as the session said it
typedef struct lay_input {
    uint32_t tick, size;
    uint8_t message[5u + INPUT_MOST];
} lay_input;

// A seat this program has had, to claim again: kept across matches, never written anywhere
typedef struct lay_seat {
    char code[NAME_MOST + 1u];
    char balancer[256], project[128], relay[320];
    uint8_t build[32], token[32];
    uint8_t runs[32]; // The simulation its match runs: another than the room's `build` once its players changed the code
    double until; // 0 for none
} lay_seat;

typedef struct lay_room {
    uint32_t number;
    bool create, failed, registers, registered, claims, batches;
    // Opened with the code the game asked for (purr_platform_room_want): whoever comes first makes the room, and the
    // others join it. `apart`: that room has another build of the game, and this one is in a room of its build's
    bool meets, apart;
    bool chosen; // Opened with a code of the game's (purr_consensus_room.opens), which another room may have already
    // `code` is a pass: the player's own way into a match a studio's server made, with their seat and its proof. It's
    // told to nobody but the balancer and the relay. `entered`: the session knows whether another opened the room
    bool pass, entered;
    bool named; // Another program's network has it, by a name its game gave it (purr_consensus_route)
    bool changing; // Its players just changed the game's code: they take nobody in until there's a world of the new one
    int stage, tries;
    char code[NAME_MOST + 1u];
    char balancer[256], project[128], relay[320], build[65], ticket[65];
    uint8_t simulation[32];
    uint32_t players, tick_rate;
    int32_t late; // How it joins a match under way, as the relay takes it (say_hello)
    uint32_t timeout; // Seconds of a player's silence the match of a room it opens waits for
    lay_region regions[REGIONS_MOST];
    uint32_t region_count, region; // `region`: the one asked for the room
    char host[256], place[PURR_REGION_BYTES]; // Its relay's, as the ticket names it, and the region that is in: "" for unknown
    uint32_t listing, lists; // Where the relays are, asked beside everything else (find_place), and how often so far
    double list_again;
    uint32_t answers;              // How many of them have answered
    bool pinging, known;           // `known`: their order is from an earlier room
    double pinged, waited; // When they were last looked at, and how long they were waited for
    lay_socket *early; // To the relay of the region asked, opened while its ticket is on the way
    char early_url[320];
    double early_at;
    uint32_t ask;
    double began, stage_began, again;
    lay_socket *socket;
    lay_direct direct; // The way to the relay besides its WebSocket: a port of 0 and no offer for none
    bool over_direct;  // `socket` is that way's
    bool left;         // Its player said goodbye
    uint64_t rosters[ROSTERS_MOST][2]; // The session's notes of who is in the match and who may come back, for `named`
    uint32_t roster_count, roster_read;
    uint8_t token[32];         // The seat claimed, with `claims`
    uint8_t next[PACKET_MOST]; // A message read ahead of the session
    uint32_t next_size;
    bool hears; // Its players hear each other's inputs before their ticks close (purr_consensus_room.early)
    uint8_t batch[PACKET_MOST]; // Inputs and hash reports of this frame, not sent yet, from BATCH_HEAD on
    uint32_t batch_size, batch_count;
    uint8_t batch_guessed; // Which of them are inputs the others guess right (0x1d)
    uint8_t alone[5u + INPUT_MOST]; // The first of them as it was, for a batch of one
    uint32_t alone_size;
    double batched;     // When the first of them came
    bool report_due;    // One of them is waited for
    bool loose;         // Inputs and packets go the loose way
    lay_input inputs[BATCH_MOST]; // The last ones, those of this frame not said yet
    uint32_t input_count, input_new, input_bytes; // All of them so far, the ones not said yet, and what those take
    float spare;        // Sixteenths of a tick the quickest of the last inputs had to spare at the relay
    bool in_pieces;     // The relay is in the middle of a long message
    bool looks;         // A frame went: the session hears next what waits of all it sent...
    uint32_t waiting;   // ...where that's another number than the last it heard
    uint8_t claim[CLAIM_BYTES]; // The world the session came back with (0x1a), said after each hello
    bool claimed;
    uint8_t opening[OPENING_MOST]; // What a room opened here opens with: commands, each after its size (2 bytes)
    uint32_t opening_size;
    double helloed; // When the relay was said hello...
    uint32_t trip;  // ...and the milliseconds until it answered
    bool trip_said; // The session was told
    char why[PURR_MESSAGE_BYTES];
} lay_room;

static lay_room *room;
static uint32_t rooms_opened;
static lay_seat seats[SEATS_MOST];
static lay_seat *last_seat; // Of the room this program was in last, or NULL
// Which region each relay is in, as a balancer last listed them, for a ticket that names the host alone
static struct {
    char balancer[256];
    struct { char host[256], region[PURR_REGION_BYTES]; } relays[REGIONS_MOST];
    uint32_t count;
} places;
// The regions as they answered, for the next room of this program: asking them is a third of the wait
static struct {
    lay_region regions[REGIONS_MOST];
    uint32_t count;
    char balancer[256];
    double until;
} known;
// The last room its player left on purpose, whose name the relay gives back a moment after
static struct {
    char name[NAME_MOST + 1u], balancer[256], project[128];
    double until;
} departed;
double lay_leave_seconds = 2.0;
static lay_socket *leaving; // The last room's, until its goodbye is out
static double leaving_since;
static lay_room *unseated; // ...whose player left before the relay said which seat they have (hear_late), or NULL

static const purr_address relay_address = {.kind = PURR_ADDRESS_NETWORK, .host = 0x434f4e53u, .port = 3u};

static void fail(lay_room *r, const char *why)
{
    if (r->failed) return;
    r->failed = true;
    snprintf(r->why, sizeof r->why, "%s", why);
}

static void go(lay_room *r, const int stage)
{
    r->stage = stage;
    r->stage_began = lay_now();
}

// Only what a header's value holds: a name, a region
static bool header_safe(const char *s)
{
    for (; *s; s++) {
        if (*s <= 0x20 || *s >= 0x7f) return false;
    }
    return true;
}

static bool hex(const char *s)
{
    size_t n = 0;
    for (; s[n]; n++) {
        if (!((s[n] >= '0' && s[n] <= '9') || (s[n] >= 'a' && s[n] <= 'f'))) return false;
    }
    return n == 64;
}

static void to_hex(char out[65], const uint8_t *bytes)
{
    for (int i = 0; i < 32; i++) snprintf(out + 2 * i, 3, "%02x", bytes[i]);
}

// Whether `name` is of a match a studio's server made, a pass to it or the match's part alone
static bool match_name(const char *name)
{
    if (name[0] != 'm' || name[1] != '_') return false;
    for (uint32_t i = 2; i < MATCH_LENGTH; i++) {
        if (!((name[i] >= '0' && name[i] <= '9') || (name[i] >= 'a' && name[i] <= 'f'))) return false;
    }
    return true;
}

static void new_code(char code[PURR_ROOM_CODE_LENGTH + 1])
{
    uint64_t random = purr_platform_entropy();
    for (int i = 0; i < PURR_ROOM_CODE_LENGTH; i++, random >>= 5) code[i] = PURR_ROOM_CODE_LETTERS[random & 31u];
    code[PURR_ROOM_CODE_LENGTH] = '\0';
}

static bool loopback(const char *balancer)
{
    return strncmp(balancer, "http://127.0.0.1:", 17) == 0;
}

static lay_seat *seat_of(const lay_room *r)
{
    const double now = lay_now();
    for (uint32_t i = 0; i < SEATS_MOST; i++) {
        lay_seat *s = &seats[i];
        if (s->until > now && strcmp(s->code, r->code) == 0 && strcmp(s->balancer, r->balancer) == 0
            && strcmp(s->project, r->project) == 0
            && (memcmp(s->build, r->simulation, 32) == 0 || memcmp(s->runs, r->simulation, 32) == 0)) return s;
    }
    return NULL;
}

static void keep_seat(const lay_room *r, const uint8_t *token)
{
    lay_seat *to = seat_of(r);
    if (!to) { // The one nearest its end, which is one that's free where there is one
        to = &seats[0];
        for (uint32_t i = 1; i < SEATS_MOST; i++) {
            if (seats[i].until < to->until) to = &seats[i];
        }
    }
    if (to == last_seat) last_seat = NULL;
    memset(to, 0, sizeof *to);
    memcpy(to->code, r->code, sizeof to->code);
    memcpy(to->balancer, r->balancer, sizeof to->balancer);
    memcpy(to->project, r->project, sizeof to->project);
    memcpy(to->relay, r->relay, sizeof to->relay);
    memcpy(to->build, r->simulation, 32);
    memcpy(to->runs, r->simulation, 32);
    memcpy(to->token, token, 32);
    to->until = lay_now() + SEAT_SECONDS;
}

// Coming back to a room whose match took another build in: a relay from before 2026-12-24 knows it by the one it was
// opened with. False where that is what it was asked with.
static bool ask_as_opened(lay_room *r)
{
    const lay_seat *s = r->create ? NULL : seat_of(r);
    if (!s || memcmp(s->build, r->simulation, 32) == 0) return false;
    memcpy(r->simulation, s->build, 32);
    to_hex(r->build, r->simulation);
    return true;
}

static void drop_seat(const lay_room *r)
{
    lay_seat *s = seat_of(r);
    if (s) memset(s, 0, sizeof *s);
}

// The room of a match a studio's server made: whoever comes first opens it, with a pass of their own
static void take_pass(lay_room *r)
{
    r->pass = r->meets = true;
    r->create = false;
    // The game may have the match's part alone, which its Session.room says: to come back with the pass it had
    const double now = lay_now();
    for (uint32_t i = 0; i < SEATS_MOST && !r->code[MATCH_LENGTH]; i++) {
        if (seats[i].until > now && strncmp(seats[i].code, r->code, MATCH_LENGTH) == 0) memcpy(r->code, seats[i].code, sizeof r->code);
    }
}

// ---- The balancer ----

static void ask(lay_room *r)
{
    char url[512], headers[768];
    snprintf(url, sizeof url, "%s/consensus/%s", r->balancer, r->create ? "allocate" : "join");
    char whose[160];
    if (r->project[0]) snprintf(whose, sizeof whose, "project_key: %s", r->project);
    else snprintf(whose, sizeof whose, "unlinked_players: %u", (unsigned)r->players);
    const int n = snprintf(headers, sizeof headers, "%s\r\nprotocol: 3\r\nbuild: %s\r\nname: %s\r\n", whose, r->build, r->code);
    if (r->create) snprintf(headers + n, sizeof headers - (size_t)n, "region: %s\r\n", r->regions[r->region].name);
    r->ask = lay_get(url, headers, ASK_SECONDS);
    go(r, GRANT);
    if (!r->ask) fail(r, "Couldn't ask PurrLay for a room. Check the network connection and try again.");
}

static void ask_again(lay_room *r, const bool create, const double seconds)
{
    r->create = create;
    r->again = lay_now() + seconds;
    go(r, AGAIN);
}

// The room of this build, where the one asked for has another build's: the same on every machine that runs it
static void build_code(lay_room *r)
{
    uint64_t h = 14695981039346656037ull;
    for (const char *c = r->code; *c; c++) h = (h ^ (uint8_t)*c) * 1099511628211ull;
    for (int i = 0; i < 32; i++) h = (h ^ r->simulation[i]) * 1099511628211ull;
    h = (h ^ (h >> 33)) * 0xff51afd7ed558ccdull;
    h ^= h >> 33;
    for (int i = 0; i < PURR_ROOM_CODE_LENGTH; i++, h >>= 5) r->code[i] = PURR_ROOM_CODE_LETTERS[h & 31u];
}

static bool ask_region(lay_room *r);
static void refused(lay_room *r, int32_t status);

static void list_regions(lay_room *r)
{
    r->known = false;
    r->region_count = r->answers = 0;
    char url[300];
    snprintf(url, sizeof url, "%s/servers", r->balancer);
    r->ask = lay_get(url, "", ASK_SECONDS);
    go(r, SERVERS);
    if (!r->ask) fail(r, "Couldn't ask PurrLay for its regions. Check the network connection and try again.");
}

static void connect_relay(lay_room *r);

static void keep_places(const lay_room *r, const char *text)
{
    const rtc_json servers = rtc_json_get(rtc_json_of(text, strlen(text)), "servers");
    const char *at = NULL;
    rtc_json server;
    snprintf(places.balancer, sizeof places.balancer, "%s", r->balancer);
    places.count = 0;
    while (places.count < REGIONS_MOST && rtc_json_next(servers, &at, &server)) {
        if (rtc_json_string(rtc_json_get(server, "region"), places.relays[places.count].region, PURR_REGION_BYTES)
            && header_safe(places.relays[places.count].region)
            && rtc_json_string(rtc_json_get(server, "host"), places.relays[places.count].host, sizeof places.relays[0].host)) places.count++;
    }
}

// The region of the relay this room is on, for the game to show. Nothing waits for it, and a balancer that doesn't say
// leaves it unknown
static void find_place(lay_room *r)
{
    int32_t status = 0;
    char *text = NULL;
    if (r->listing && lay_got(r->listing, &status, &text)) {
        r->listing = 0;
        r->list_again = lay_now() + LIST_SECONDS;
        if (status == 200) keep_places(r, text);
        free(text);
    }
    if (r->place[0] || !r->host[0]) return;
    for (uint32_t i = 0; i < places.count && !r->place[0] && strcmp(places.balancer, r->balancer) == 0; i++) {
        if (strcmp(places.relays[i].host, r->host) == 0) snprintf(r->place, sizeof r->place, "%s", places.relays[i].region);
    }
    if (r->place[0] || r->listing || r->lists == LISTS_MOST || lay_now() < r->list_again) return;
    char url[300];
    snprintf(url, sizeof url, "%s/servers", r->balancer);
    r->listing = lay_get(url, "", ASK_SECONDS);
    r->lists++;
}

static void begin(lay_room *r)
{
    if (!r->balancer[0]) { // The relay on this machine, which wants no ticket
        connect_relay(r);
        return;
    }
    if (!r->create) {
        ask(r);
        return;
    }
    if (!r->region_count && known.count && lay_now() < known.until && strcmp(known.balancer, r->balancer) == 0) {
        memcpy(r->regions, known.regions, sizeof r->regions);
        for (uint32_t i = 0; i < known.count; i++) {
            r->regions[i].asked = false;
            r->regions[i].ping = 0;
        }
        r->region_count = known.count;
        r->known = true;
    }
    if (!r->region_count || !ask_region(r)) list_regions(r);
}

static void unreachable(lay_room *r, const char *doing)
{
    char why[PURR_MESSAGE_BYTES];
    const char *insecure = loopback(r->balancer) ? NULL : lay_insecure();
    if (insecure) snprintf(why, sizeof why, "Online rooms need a secure connection. %s.", insecure);
    else snprintf(why, sizeof why, "PurrLay at %.100s didn't answer while %s. Check the network connection and try again.",
                  r->balancer, doing);
    fail(r, why);
}

static void forget_pings(lay_room *r)
{
    for (uint32_t i = 0; i < r->region_count; i++) {
        if (r->regions[i].ping) lay_forget(r->regions[i].ping);
        r->regions[i].ping = 0;
    }
    r->pinging = false;
}

// The ways to the relay a ticket names besides its WebSocket, where this program has one of them
static void read_direct(lay_room *r, const rtc_json m, const char *host)
{
    lay_direct *d = &r->direct;
    memset(d, 0, sizeof *d);
    double port = 0;
    char digest[80];
    if (rtc_json_number(rtc_json_get(m, "udpPortV2"), &port) && port >= 1.0 && port <= 65535.0
        && rtc_json_string(rtc_json_get(m, "udpTlsSha256"), digest, sizeof digest) && hex(digest)) {
        snprintf(d->host, sizeof d->host, "%s", host);
        d->port = (uint16_t)port;
        for (int i = 0; i < 64; i++) {
            const uint8_t digit = (uint8_t)(digest[i] <= '9' ? digest[i] - '0' : digest[i] - 'a' + 10);
            d->certificate[i / 2] = (uint8_t)(d->certificate[i / 2] << 4 | digit);
        }
    }
    // The balancer passes a page's offer on to its relay
    char offer[320];
    if (rtc_json_string(rtc_json_get(m, "webRtcUrl"), offer, sizeof offer) && purr_relay_rtc_url(r->balancer, offer)) {
        memcpy(d->offer, offer, sizeof d->offer);
    }
}

// A relay a ticket may go to: over TLS from a balancer over TLS, and on this machine from one on this machine
static bool destination(const lay_room *r, const char *host, const double port, char *out, const size_t size)
{
    if (!(port >= 1.0 && port <= 65535.0) || !host[0]) return false;
    if (loopback(r->balancer)) {
        if (strcmp(host, "127.0.0.1") != 0) return false;
    } else {
        for (const char *c = host; *c; c++) {
            if (!((*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || *c == '.'
                  || *c == '-')) return false;
        }
        if (strcmp(host, "localhost") == 0 || strncmp(host, "127.", 4) == 0) return false;
    }
    snprintf(out, size, "%s://%s:%u/", loopback(r->balancer) ? "ws" : "wss", host, (unsigned)port);
    return true;
}

static void drop_early(lay_room *r)
{
    if (r->early) (void)lay_socket_finish(r->early, true);
    r->early = NULL;
}

static void read_servers(lay_room *r, const char *text)
{
    keep_places(r, text);
    const rtc_json servers = rtc_json_get(rtc_json_of(text, strlen(text)), "servers");
    const char *at = NULL;
    rtc_json server;
    bool any = false;
    while (r->region_count < REGIONS_MOST && rtc_json_next(servers, &at, &server)) {
        lay_region *g = &r->regions[r->region_count];
        char api[256], url[300];
        memset(g, 0, sizeof *g);
        if (!rtc_json_string(rtc_json_get(server, "region"), g->name, sizeof g->name) || !g->name[0]
            || !header_safe(g->name)) continue;
        any = true;
        const rtc_json has = rtc_json_get(server, "consensus"); // Unsaid by an older balancer, whose answer is a 503
        if (has.text && has.size == 5 && memcmp(has.text, "false", 5) == 0) continue;
        if (!rtc_json_string(rtc_json_get(server, "host"), g->host, sizeof g->host)
            || !rtc_json_number(rtc_json_get(server, "webSocketsPort"), &g->port)) g->host[0] = '\0';
        // The relay itself, from here: through the balancer, the region nearest the balancer would always be first
        if (rtc_json_string(rtc_json_get(server, "apiEndpoint"), api, sizeof api) && header_safe(api)
            && (loopback(r->balancer) ? loopback(api) : strncmp(api, "https://", 8) == 0)) {
            size_t length = strlen(api);
            while (length && api[length - 1u] == '/') api[--length] = '\0';
            snprintf(url, sizeof url, "%s/ping", api);
            g->ping = lay_get(url, "", 0.0f); // hear_pings has its limit
            if (g->ping) r->pinging = true;
        }
        r->region_count++;
    }
    r->pinged = lay_now();
    r->waited = 0.0;
    if (r->region_count) go(r, REGIONS);
    else if (any) refused(r, 503);
    else fail(r, "PurrLay has no free relay right now. Try again in a minute.");
}

// Pings go on while the first to answer is asked for the room, for the order of the others: one with no room to give
// sends it to the next nearest, never to one on the other side of the world
static void hear_pings(lay_room *r)
{
    if (!r->pinging) return;
    r->pinging = false;
    // A game that stands still, loading its level, doesn't look: that is no time the regions had
    const double now = lay_now(), since = now - r->pinged;
    r->waited += since < STOOD_SECONDS ? since : STOOD_SECONDS;
    r->pinged = now;
    const uint32_t before = r->answers;
    for (uint32_t i = 0; i < r->region_count; i++) {
        lay_region *g = &r->regions[i];
        int32_t status = 0;
        char *text = NULL;
        if (!g->ping) continue;
        const double took = lay_took(g->ping);
        if (!lay_got(g->ping, &status, &text)) {
            r->pinging = true;
            continue;
        }
        free(text);
        g->ping = 0;
        if (status != 200) continue;
        g->answered = true;
        g->took = took;
        r->answers++;
    }
    if (r->pinging && r->waited > PING_SECONDS) forget_pings(r);
    if (r->answers == before) return;
    known.count = r->region_count;
    memcpy(known.regions, r->regions, sizeof known.regions);
    snprintf(known.balancer, sizeof known.balancer, "%s", r->balancer);
    known.until = lay_now() + KNOWN_SECONDS;
}

// Asks the next region for the room: the quickest of those that answered, and those that never did as listed, once no other may
// still. False when every one was asked.
static bool ask_region(lay_room *r)
{
    const lay_region *next = NULL;
    for (uint32_t i = 0; i < r->region_count; i++) {
        const lay_region *g = &r->regions[i];
        if (g->asked || !g->answered) continue;
        if (!next || g->took < next->took) next = g;
    }
    if (!next && r->pinging) {
        if (r->stage != REGIONS) go(r, REGIONS);
        return true;
    }
    if (!next && r->known) return false; // The others hadn't answered yet as the last room was opened: asked anew
    for (uint32_t i = 0; i < r->region_count && !next; i++) {
        if (!r->regions[i].asked) next = &r->regions[i];
    }
    if (!next) return false;
    r->region = (uint32_t)(next - r->regions);
    r->regions[r->region].asked = true;
    drop_early(r);
    if (next->host[0] && destination(r, next->host, next->port, r->early_url, sizeof r->early_url)) {
        r->early = lay_socket_open(r->early_url);
        r->early_at = lay_now();
    }
    ask(r);
    return true;
}

static void use_websocket(lay_room *r);

static void connect_relay(lay_room *r)
{
    // Joining a room this player was in gives its seat back. One sent to another relay is another room of this code,
    // where that seat is nobody's
    const lay_seat *had = r->create ? NULL : seat_of(r);
    r->claims = had && strcmp(had->relay, r->relay) == 0;
    if (r->claims) memcpy(r->token, had->token, sizeof r->token);
    else drop_seat(r);
    r->socket = r->direct.port || r->direct.offer[0] ? lay_socket_direct(&r->direct) : NULL;
    r->over_direct = r->socket != NULL;
    if (!r->socket) use_websocket(r);
    go(r, CONNECT);
}

static void use_websocket(lay_room *r)
{
    if (r->over_direct) (void)lay_socket_finish(r->socket, true);
    r->over_direct = false;
    // Already on its way, unless the ticket is for another relay or took so long that the relay hung up
    if (r->early && strcmp(r->early_url, r->relay) == 0 && lay_now() - r->early_at < EARLY_SECONDS
        && lay_socket_state(r->early) != LAY_CLOSED) {
        r->socket = r->early;
        r->early = NULL;
    } else {
        drop_early(r);
        r->socket = lay_socket_open(r->relay);
    }
    if (!r->socket) fail(r, "Couldn't reach PurrLay's relay. Check the network connection and try again.");
}

// Every answer of the balancer that is no ticket, in words that say what to change where it's changed: a runner's or a
// page's settings and Session's calls, or for a room of Unity's NetworkManager (`named`) PurrTransport's and its own
static void refused(lay_room *r, const int32_t status)
{
    char why[PURR_MESSAGE_BYTES];
    const bool unlinked = !r->project[0];
    switch (status) {
    case 401:
        if (r->named) {
            fail(r, unlinked ? "This Master Server takes Consensus rooms of a linked project only. Link a free one in "
                               "Tools/PurrNet/PurrServices."
                             : "PurrLay doesn't know this game's project key. Check the linked project in Tools/PurrNet/PurrServices, "
                               "or set PurrTransport.projectKey to its public key.");
            return;
        }
        if (unlinked) {
            fail(r, "This relay takes Consensus rooms of a linked PurrNet project only. Link one in the editor and build the game "
                    "again, or choose Player Hosted.");
            return;
        }
        fail(r, "PurrLay doesn't know this game's project key. Link the project again, or correct its public key.");
        return;
    case 403:
        fail(r, "This project can't use the relay. Check its access and usage limits on purrnet.dev.");
        return;
    case 404:
        if (r->named && r->create) {
            snprintf(why, sizeof why, "The Master Server %.60s has no Consensus. Set Master Server under Advanced back to "
                                      "https://purrtransport.purrservers.com/.", r->balancer);
        } else if (r->named) {
            snprintf(why, sizeof why, "No room named '%s' is running %s. Check Room Name%s, and create the room first with "
                                      "StartHost(). A room closes when its last player leaves.",
                     r->code, unlinked ? "with no project linked" : "in this project",
                     unlinked && lay_unlinked() ? "" : " and the linked project on both machines");
        } else if (r->create) {
            snprintf(why, sizeof why, "The relay service at %.60s has no Consensus. Clear the relay's address to use "
                                      "PurrLay's, or set Hosting Mode to Player Hosted.", r->balancer);
        } else if (unlinked && lay_unlinked()) { // Heard by whoever opened an old invite, not by the game's developer
            snprintf(why, sizeof why, "No room with the code %s is running. It may have ended: ask for a new invite.", r->code);
        } else if (unlinked) {
            snprintf(why, sizeof why, "No room with the code %s is running among games with no PurrNet project linked. Check the "
                                      "code, and that the machine that opened it has no project linked either.", r->code);
        } else {
            snprintf(why, sizeof why, "No room with the code %s is running in this project. Check the code, and that both "
                                      "machines use the same project. A room closes when its last player leaves.", r->code);
        }
        break;
    case 409:
        if (r->named && r->create) {
            snprintf(why, sizeof why, "A room named '%s' is already running. Join it with StartClient() or set another Room Name. "
                                      "A room closes when its last player leaves, or two minutes after the last lost connection.",
                     r->code);
        } else if (r->chosen) {
            snprintf(why, sizeof why, ROOM_TAKEN, r->code);
        } else if (r->create) snprintf(why, sizeof why, "PurrLay found no free room code. Try again.");
        else if (unlinked && lay_unlinked()) {
            snprintf(why, sizeof why, "The room %s runs another version of the game. Everyone reloads the page, then opens or "
                                      "joins a new room.", r->code);
        }
        else {
            snprintf(why, sizeof why, "The room %s runs another build of the game. Rebuild both machines' games after a "
                                      "change to the simulation or its scenes.", r->code);
        }
        break;
    case 410:
        snprintf(why, sizeof why, "The room %s has closed: its match ended or everyone left. %s", r->code,
                 r->named ? "Create a new one with StartHost()." : "Open a new one.");
        break;
    case 428:
        fail(r, r->named ? "This build isn't registered for Consensus. Play it once in a Unity Editor signed in as a member of the "
                           "project, or build the game there again. Either registers it."
              : "This build isn't registered for Consensus. As a member of the project, open a room once from the editor or the dev "
                "server, or build the game there again. In an engine of your own, build it with purr's --release --project <public key>.");
        return;
    case 429:
        if (unlinked) {
            fail(r, r->named ? "The relay is full, or this network has too many rooms open with no project linked. Close one, or link "
                               "a free project in Tools/PurrNet/PurrServices."
                  : "The relay is full, or this network has too many rooms open with no PurrNet project linked. Close one, or link "
                    "a free project in the editor.");
            return;
        }
        fail(r, "The relay is full or this project asked too often. Wait a moment and try again.");
        return;
    case 503:
        fail(r, r->create ? r->named ? "No region asked for has Consensus right now. Set another Region on PurrTransport, or Auto, or "
                                       "try again later."
                                     : "No region this project can use has Consensus right now. Try again later, set another region, or "
                                       "choose Player Hosted."
                          : "The room's relay is unavailable right now. Try again in a moment.");
        return;
    default:
        snprintf(why, sizeof why, "PurrLay at %.100s answered HTTP %d. Try again in a moment.", r->balancer, (int)status);
        break;
    }
    fail(r, why);
}

// Whether a refusal is of this version of the game: its owner blocked it, being out of date
static bool blocked_build(const char *text)
{
    char code[32];
    return rtc_json_string(rtc_json_get(rtc_json_of(text, strlen(text)), "code"), code, sizeof code) && !strcmp(code, "build_blocked");
}

// A pass that opens nothing, or a build that is out of date, in the balancer's own words, which are for the player:
// the match is over, say
static void turn_away(lay_room *r, const int32_t status, const char *text)
{
    char said[PURR_MESSAGE_BYTES];
    bool plain = status != 409 && rtc_json_string(rtc_json_get(rtc_json_of(text, strlen(text)), "error"), said, sizeof said) && said[0];
    for (const char *c = said; plain && *c; c++) plain = *c >= 0x20 && *c < 0x7f;
    fail(r, plain ? said
          : status == 403 ? "This pass isn't for a match of this game. Ask for a new one."
          : status == 410 ? "This match is over."
                          : "This match is played with another version of the game. Update the game, then join it again.");
}

static void read_grant(lay_room *r, const int32_t status, const char *text)
{
    if (status == 0) {
        unreachable(r, r->create ? "opening a room" : "joining the room");
        return;
    }
    if (status == 428 && (r->create || r->meets) && r->registers && !r->registered) {
        r->began = lay_now();
        go(r, UNREGISTERED);
        return;
    }
    if (r->meets && r->create && status == 409) { // Another made it first
        ask_again(r, false, 0.0);
        return;
    }
    if (r->meets && !r->create && (status == 404 || status == 410)) { // It isn't quite there yet, or has just closed
        ask_again(r, true, r->region_count ? MEET_SECONDS : 0.0);
        return;
    }
    if ((r->pass && (status == 403 || status == 409 || status == 410)) || (status == 403 && blocked_build(text))) {
        turn_away(r, status, text);
        return;
    }
    if (status == 409 && ask_as_opened(r)) {
        ask(r);
        return;
    }
    if (status == 425 && !r->create) {
        r->changing = true;
        ask_again(r, false, CHANGE_SECONDS);
        return;
    }
    if (r->meets && !r->create && status == 409 && !r->apart) {
        char asked[PURR_ROOM_CODE_LENGTH + 1];
        memcpy(asked, r->code, sizeof asked);
        build_code(r);
        r->apart = true;
        fprintf(stderr, "purr: the room %s is running another build of this game, so this one plays in a room of its own, %s. "
                        "To meet in one room, run the same build on both\n", asked, r->code);
        ask_again(r, true, 0.0);
        return;
    }
    if (status == 409 && r->create && (r->named || r->chosen) && lay_now() < departed.until && strcmp(departed.name, r->code) == 0
        && strcmp(departed.balancer, r->balancer) == 0 && strcmp(departed.project, r->project) == 0) {
        ask_again(r, true, FREED_AGAIN); // The room this player just left is still closing
        return;
    }
    if (status == 409 && r->create && !r->named && !r->chosen && ++r->tries < CODE_TRIES) { // Another room has the code
        new_code(r->code);
        ask(r);
        return;
    }
    if (status == 503 && r->create) { // No Consensus there, or it's full: the next nearest
        if (ask_region(r)) return;
        if (r->known) { // Things may have changed since they were listed
            known.until = 0.0;
            list_regions(r);
            return;
        }
    }
    if (status != 200) {
        refused(r, status);
        return;
    }
    const rtc_json m = rtc_json_of(text, strlen(text));
    double protocol = 0, port = 0;
    char build[80], name[80], host[256], ticket[80];
    // The name comes back as it was asked for: which project's it is, the balancer knows
    if (!rtc_json_number(rtc_json_get(m, "protocol"), &protocol) || protocol != 3.0
        || !rtc_json_string(rtc_json_get(m, "build"), build, sizeof build) || strcmp(build, r->build) != 0
        || !rtc_json_string(rtc_json_get(m, "roomName"), name, sizeof name) || strcmp(name, r->code) != 0
        || !rtc_json_string(rtc_json_get(m, "ticket"), ticket, sizeof ticket) || !hex(ticket)
        || !rtc_json_string(rtc_json_get(m, "host"), host, sizeof host)
        || !rtc_json_number(rtc_json_get(m, "webSocketsPort"), &port)
        || !destination(r, host, port, r->relay, sizeof r->relay)) {
        fail(r, "PurrLay's answer doesn't fit this build of the game. Update PurrNet Cheetah and rebuild it.");
        return;
    }
    memcpy(r->ticket, ticket, sizeof r->ticket);
    snprintf(r->host, sizeof r->host, "%s", host);
    // A busy region has relays that no list names, so the ticket says where its relay is. An older balancer's doesn't: a
    // room is where it was asked for, but a match a studio's server made has a region of its own
    if (!rtc_json_string(rtc_json_get(m, "region"), r->place, sizeof r->place) || !header_safe(r->place))
        snprintf(r->place, sizeof r->place, "%s", r->create && !r->pass && r->region_count ? r->regions[r->region].name : "");
    read_direct(r, m, host);
    connect_relay(r);
}

// ---- The relay ----

#if defined(PURR_CONSENSUS_FIXED_TEST) || defined(PURR_CONSENSUS_PLAIN_TEST)
// unity/tests/consensus/lead-build.mjs's players to compare with, who aren't told how early inputs came, nor the others'
#define MARGIN(hears) ""
#else
#define MARGIN(hears) ((hears) ? ",\"margin\":1,\"early\":1" : ",\"margin\":1,\"early\":0")
#endif

static void say_hello(lay_room *r)
{
    r->helloed = lay_now();
    drop_early(r);
    char hello[768], token[65];
    int n = snprintf(hello, sizeof hello,
                     "{\"protocol\":2,\"room\":\"%s\",\"build\":\"%s\",\"create\":%s,\"recovery\":3,\"capacity\":%u,"
                     "\"inline\":%u,\"rate\":%u,\"snapshotBytes\":%u,\"worlds\":1,\"ready\":1,\"omit\":1,\"packets\":1,"
                     "\"seats\":1," // A seat its player left can be somebody else's: the closed ticks say so
                     "\"late\":%d,\"timeout\":%u%s",
                     r->code, r->build, r->create ? "true" : "false", (unsigned)r->players,
                     (unsigned)INPUT_MOST, (unsigned)r->tick_rate, (unsigned)PURR_CONSENSUS_SNAPSHOT_BYTES,
                     (int)r->late, (unsigned)r->timeout, MARGIN(r->hears));
    if (r->ticket[0]) n += snprintf(hello + n, sizeof hello - (size_t)n, ",\"batch\":1,\"ticket\":\"%s\"", r->ticket);
    if (r->over_direct) n += snprintf(hello + n, sizeof hello - (size_t)n, ",\"loose\":1");
    if (r->claims) {
        to_hex(token, r->token);
        n += snprintf(hello + n, sizeof hello - (size_t)n, ",\"resume\":\"%s\"", token);
    }
    // An editor's: its tool speaks with the others' in the room (purr_session_share). A page can't take another build in
    // while it's in a room, so its dev server counts as none.
#if defined(__wasm__)
    const bool tools = false;
#else
    const bool tools = r->registers;
#endif
    n += snprintf(hello + n, sizeof hello - (size_t)n, "%s}", tools ? ",\"tools\":1" : "");
    lay_socket_send(r->socket, hello, (uint32_t)n);
    // The room's opening, its creator's first commands (engine/src/session_consensus.h): behind the hello rather than
    // after the relay's answer, whose first tick is 150 ms on
    uint32_t sequence = 0;
    for (uint32_t at = 0; r->create && at + 2u <= r->opening_size;) {
        const uint32_t size = (uint32_t)r->opening[at] | (uint32_t)r->opening[at + 1u] << 8u;
        uint8_t m[5u + INPUT_MOST] = {0x11u, (uint8_t)++sequence, 0, 0, 0, 0xffu, 0xffu};
        memcpy(m + 7, r->opening + at + 2u, size);
        lay_socket_send(r->socket, m, 7u + size);
        at += 2u + size;
    }
    if (r->claimed) lay_socket_send(r->socket, r->claim, CLAIM_BYTES);
    memset(r->ticket, 0, sizeof r->ticket); // It worked once
    go(r, ADMIT);
}

static void admit(lay_room *r, const uint8_t *m, const uint32_t size)
{
    r->batches = size == 34u && m[33] == 1u; // A relay that takes a frame's messages as one says so
    if ((size != 33u && !r->batches) || m[0] != 0x84u) {
        fail(r, "The relay didn't give this player a seat. Update PurrNet Cheetah and try again.");
        return;
    }
    // Somebody else may have the seat they had by now, and they are somebody new
    if (r->claims && memcmp(m + 1, r->token, sizeof r->token) != 0) r->claims = false;
    if (!r->claims) keep_seat(r, m + 1);
    // It answers at once, whatever the player waits for after it: the link's round trip
    r->trip = (uint32_t)((lay_now() - r->helloed) * 1000.0 + 0.5);
    go(r, WELCOME);
}

// The relay's next message into `next`: false for none waiting
static bool read_ahead(lay_room *r)
{
    if (r->next_size) return true;
    if (!r->socket || r->failed) return false;
    while ((r->next_size = lay_socket_receive(r->socket, r->next, sizeof r->next)) != 0) {
        const uint8_t *m = r->next;
        if (m[0] != LOOSE_TAKEN || r->stage < WELCOME) break;
        if (r->next_size == 1u || r->next_size == 33u) r->loose = lay_socket_loose(r->socket, r->next_size == 33u ? m + 1 : NULL);
        r->spare = 48.0f; // Until the relay says
        r->next_size = 0; // This file's, not the session's
    }
    return r->next_size != 0;
}

// What a closed tick says of this player's input for it: how long before it closed the first of it came
static void hear_margin(lay_room *r, const uint8_t *m, const uint32_t size)
{
    if (m[0] == 0x8cu || m[0] == 0x8du) { // The first part of a long message has its kind
        const bool first = !r->in_pieces;
        r->in_pieces = m[0] == 0x8cu;
        if (first && size > 3u) hear_margin(r, m + 1, 2u);
        return;
    }
    if (size < 2u || (m[0] != 0x8au && m[0] != 0x92u) || m[1] > MARGIN_MOST) return;
    const float margin = (float)m[1];
    r->spare = margin > r->spare ? margin : r->spare + (margin - r->spare) / 32.0f;
}

static void step_leaving(const bool now)
{
    if (!leaving || !lay_socket_finish(leaving, now || lay_now() - leaving_since > lay_leave_seconds)) return;
    leaving = NULL;
    free(unseated);
    unseated = NULL;
}

static void lost(lay_room *r)
{
    if (r->stage == ADMIT && r->meets && !r->create) { // Its first player may still be on the way in
        if (r->claims) drop_seat(r);
        step_leaving(true);
        leaving = r->socket;
        leaving_since = lay_now();
        r->socket = NULL;
        r->next_size = 0;
        ask_again(r, true, MEET_SECONDS);
    } else if (r->stage == ADMIT && r->claims) {
        drop_seat(r);
        fail(r, "The seat this player had is gone: the room closed and another has its place now, or another player has the "
                "seat. Join again to take a new one.");
    } else if (r->stage == CONNECT) {
        fail(r, "Couldn't reach PurrLay's relay. Check the network connection and try again.");
    } else if (r->stage == ADMIT && r->create) {
        fail(r, "The relay couldn't open the room. Try again, or use Player Hosted.");
    } else if (r->stage == ADMIT) {
        fail(r, "The relay turned this player away. The room may be full or its match over.");
    } else {
        fail(r, "Lost the connection to the relay. Join the same room to take your place in it again.");
    }
}

// Moves the room on, a frame's worth
static void step(lay_room *r)
{
    int32_t status = 0;
    char *text = NULL;
    if (r->failed) return;
    if (r->stage < LIVE && r->stage != UNREGISTERED && lay_now() - r->began > (r->balancer[0] ? ENTER_SECONDS : LOCAL_SECONDS)) {
        fail(r, r->changing ? "The players in this room just changed the game's code, and couldn't take this player in yet. Join "
                              "again in a few seconds."
              : r->pass ? "The match couldn't take this player in yet. Join it again in a few seconds."
              : r->meets && !r->create ? "The room couldn't take this player in. It may be full."
                                       : "PurrLay took too long to let this player in. Check the network connection and try again.");
        return;
    }
    if (r->stage == UNREGISTERED && lay_now() - r->began > REGISTER_SECONDS) {
        fail(r, "The build wasn't registered with the project in 30 seconds. Check the network connection and try again.");
        return;
    }
    hear_pings(r);
    find_place(r);
    switch (r->stage) {
    case WAIT: // The relay has to hear this player left before their seat is free
        if (!leaving) begin(r);
        break;
    case SERVERS:
        if (!lay_got(r->ask, &status, &text)) break;
        r->ask = 0;
        if (status == 200) read_servers(r, text);
        else if (status == 0) unreachable(r, "listing its regions");
        else refused(r, status);
        break;
    case REGIONS:
        (void)ask_region(r); // There is one: read_servers leaves an empty list no room
        break;
    case GRANT:
        if (r->early) (void)lay_socket_state(r->early); // Which moves its handshake on
        if (!lay_got(r->ask, &status, &text)) break;
        r->ask = 0;
        read_grant(r, status, text);
        break;
    case AGAIN:
        if (lay_now() < r->again) break;
        if (r->create && !r->region_count) begin(r); // It was only joined until now
        else ask(r);
        break;
    case CONNECT: {
        const int state = lay_socket_state(r->socket);
        if (r->early) (void)lay_socket_state(r->early);
        if (state == LAY_OPEN) say_hello(r);
        else if (r->over_direct && (state == LAY_CLOSED || lay_now() - r->stage_began > DIRECT_SECONDS)) use_websocket(r);
        else if (state == LAY_CLOSED) lost(r);
        break;
    }
    case ADMIT: {
        const int state = lay_socket_state(r->socket);
        if (read_ahead(r)) {
            admit(r, r->next, r->next_size);
            r->next_size = 0;
        } else if (state == LAY_CLOSED) lost(r);
        break;
    }
    default:
        break;
    }
    free(text);
}

static void flush_batch(lay_room *r)
{
    if (r->batch_count == 1u) lay_socket_send(r->socket, r->alone, r->alone_size);
    else if (r->batch_count) {
        uint8_t *from = r->batch_guessed ? r->batch : r->batch + 1u;
        from[0] = r->batch_guessed ? 0x1eu : 0x17u;
        from[1] = (uint8_t)r->batch_count;
        if (r->batch_guessed) from[2] = r->batch_guessed;
        lay_socket_send(r->socket, from, r->batch_size - (uint32_t)(from - r->batch));
    }
    r->batch_count = r->batch_size = 0u;
    r->batch_guessed = 0u;
    r->report_due = false;
}

// An input (0x10, 0x1d) or a hash report (0x13) of this frame joins the ones before it: a tag (the input's size, 0 for a
// report), 24 bits of tick, and what it carries. False for one that can't, which goes by itself.
static bool batched(lay_room *r, const uint8_t *m, const uint32_t size)
{
    if (!r->batches || size < 6u || size > sizeof r->alone || m[4]
        || (m[0] != 0x10u && m[0] != 0x1du && !(m[0] == 0x13u && size == 13u)))
        return false;
    if (r->batch_count == BATCH_MOST || r->batch_size + size - 1u > PACKET_MOST) flush_batch(r);
    if (!r->batch_count) {
        r->batched = lay_now();
        memcpy(r->alone, m, size);
        r->alone_size = size;
        r->batch_size = BATCH_HEAD;
    }
    uint8_t *to = r->batch + r->batch_size;
    to[0] = m[0] == 0x13u ? 0u : (uint8_t)(size - 5u);
    memcpy(to + 1, m + 1, 3);
    memcpy(to + 4, m + 5, size - 5u);
    r->batch_size += size - 1u;
    if (m[0] == 0x1du) r->batch_guessed |= (uint8_t)(1u << r->batch_count);
    r->batch_count++;
    const uint32_t tick = (uint32_t)m[1] | (uint32_t)m[2] << 8 | (uint32_t)m[3] << 16;
    if (m[0] == 0x13u && (tick % REPORT_CHECKPOINT == 0u || (tick + 1u) % REPORT_CHECKPOINT == 0u)) r->report_due = true;
    return true;
}

// The inputs that weren't said yet go the loose way, in one message with the ones before them that would still be in time:
// one said again with an input that has two ticks to spare gets there in time from two ticks back
static void say_inputs(lay_room *r)
{
    uint32_t count = r->input_new, size = r->input_bytes;
    if (!count) return;
    const uint32_t newest = r->inputs[(r->input_count - 1u) % BATCH_MOST].tick;
    uint32_t again = (uint32_t)(r->spare / 16.0f) + 1u;
    if (again > AGAIN_MOST) again = AGAIN_MOST;
    for (; count < BATCH_MOST && count < r->input_count; count++) {
        const lay_input *in = &r->inputs[(r->input_count - 1u - count) % BATCH_MOST];
        if (newest - in->tick > again || size + in->size - 1u > LOOSE_MOST) break;
        size += in->size - 1u;
    }
    uint8_t m[LOOSE_MOST], guessed = 0u;
    const lay_input *only = &r->inputs[(r->input_count - 1u) % BATCH_MOST];
    uint32_t at = BATCH_HEAD;
    for (uint32_t i = 0; count > 1u && i < count; i++) {
        const lay_input *in = &r->inputs[(r->input_count - count + i) % BATCH_MOST];
        m[at] = (uint8_t)(in->size - 5u);
        memcpy(m + at + 1u, in->message + 1, 3);
        memcpy(m + at + 4u, in->message + 5, in->size - 5u);
        at += in->size - 1u;
        if (in->message[0] == 0x1du) guessed |= (uint8_t)(1u << i);
    }
    uint8_t *from = guessed ? m : m + 1;
    from[0] = guessed ? 0x1eu : 0x17u;
    from[1] = (uint8_t)count;
    if (guessed) from[2] = guessed;
    if (count > 1u ? !lay_socket_send_loose(r->socket, from, at - (uint32_t)(from - m))
                   : !lay_socket_send_loose(r->socket, only->message, only->size)) {
        r->loose = false; // The way is gone: in order again, like the rest
        for (uint32_t i = r->input_new; i > 0; i--) {
            const lay_input *in = &r->inputs[(r->input_count - i) % BATCH_MOST];
            (void)batched(r, in->message, in->size);
        }
    }
    r->input_new = r->input_bytes = 0u;
}

// Keeps an input for say_inputs. False for one that can't go that way.
static bool take_input(lay_room *r, const uint8_t *m, const uint32_t size)
{
    if (!r->loose || !r->batches || size < 6u || size > sizeof r->inputs[0].message || m[4] || (m[0] != 0x10u && m[0] != 0x1du))
        return false;
    if (r->input_new == BATCH_MOST || r->input_bytes + size - 1u > LOOSE_MOST) say_inputs(r);
    if (!r->loose) return false;
    lay_input *in = &r->inputs[r->input_count++ % BATCH_MOST];
    in->tick = (uint32_t)m[1] | (uint32_t)m[2] << 8 | (uint32_t)m[3] << 16;
    in->size = size;
    memcpy(in->message, m, size);
    if (!r->input_new++) r->input_bytes = BATCH_HEAD;
    r->input_bytes += size - 1u;
    return true;
}

static void flush(lay_room *r)
{
    say_inputs(r);
    flush_batch(r);
}

// The end of a frame. Hash reports are for nobody's screen, so on their own they wait for a few more.
static void flush_frame(lay_room *r)
{
    say_inputs(r);
    r->looks = r->loose;
    if (!r->loose || r->report_due || lay_now() - r->batched >= REPORT_SECONDS) flush_batch(r);
}

#define OPENING_TOO_BIG \
    "The match's opening has a command that's too big for a Consensus room (252 bytes at most). Send it once the match " \
    "runs, or set Hosting Mode to Player Hosted."

static lay_room *of(const void *self)
{
    return room && room->number == (uint32_t)(uintptr_t)self ? room : NULL;
}

static void room_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    (void)to;
    lay_room *r = of(self);
    const uint8_t *m = data;
    if (r && !r->failed && size == CLAIM_BYTES && m[0] == 0x1au) {
        // Its first message, before there may be a relay: it follows the hello, and goes again with another relay's
        memcpy(r->claim, m, size);
        r->claimed = true;
        if (r->stage >= ADMIT) {
            flush(r);
            lay_socket_send(r->socket, m, size);
        }
        return;
    }
    if (r && r->named && size == 17u && m[0] == 0x02u) { // Who is in the match and who may come back, a bit each
        if (r->roster_count - r->roster_read == ROSTERS_MOST) r->roster_count--; // Nobody asks: the last says who is there
        for (int k = 0; k < 2; k++) {
            uint64_t *bits = &r->rosters[r->roster_count % ROSTERS_MOST][k];
            *bits = 0;
            for (int i = 8; i-- > 0;) *bits = *bits << 8 | m[1 + 8 * k + i];
        }
        r->roster_count++;
        return;
    }
    if (r && !r->failed && size > 7u && m[0] == 0x11u && m[5] == 0xffu && m[6] == 0xffu && r->stage < ADMIT) {
        // The room's opening, said by a session that joined before there was a relay: it goes behind the hello (say_hello)
        if (r->opening_size + size - 5u > sizeof r->opening) {
            fail(r, OPENING_TOO_BIG);
            return;
        }
        r->opening[r->opening_size] = (uint8_t)(size - 7u);
        r->opening[r->opening_size + 1u] = (uint8_t)((size - 7u) >> 8u);
        memcpy(r->opening + r->opening_size + 2u, m + 7, size - 7u);
        r->opening_size += size - 5u;
        return;
    }
    if (r && !r->failed && size == 33u && m[0] == 0x03u) { // Another build went in: this one is asked with next time
        lay_seat *s = seat_of(r);
        if (s) memcpy(s->runs, m + 1, 32);
        memcpy(r->simulation, m + 1, 32);
        // ...and whoever joins the room needs it, as soon as most in it run it
        uint8_t runs[33] = {0x1cu};
        memcpy(runs + 1, m + 1, 32);
        if (r->stage >= WELCOME) lay_socket_send(r->socket, runs, sizeof runs);
        return;
    }
    if (r && !r->failed && r->stage >= WELCOME && size <= PACKET_MOST
        && ((size > 2u && m[0] == 0x1bu) || (size && (m[0] == 0x1fu || m[0] == 0x20u)) || (size == 1u && m[0] == 0x21u))) {
        // One tool to another, the players' packets, and that this machine is here with nothing else to say: apart from the
        // match's own, which wait for the frame
        if (m[0] == 0x20u && r->loose && size <= LOOSE_MOST && lay_socket_send_loose(r->socket, m, size)) return;
        lay_socket_send(r->socket, m, size);
        return;
    }
    // The session's first (0x01, its build) was said to the balancer: only the match's own go to the relay
    if (!r || r->failed || r->stage < WELCOME || !size || size > PACKET_MOST
        || ((m[0] < 0x10u || m[0] > 0x19u) && m[0] != 0x1du)) return;
    if (take_input(r, m, size) || batched(r, m, size)) return;
    flush(r);
    lay_socket_send(r->socket, m, size);
    if (m[0] == 0x19u) r->left = true;
}

// The inputs go out now, not at the frame's end. Where everything goes in order, what was sent before them goes too.
static void room_flush(void *self)
{
    lay_room *r = of(self);
    if (!r || r->failed || r->stage < WELCOME) return;
    say_inputs(r);
    if (!r->loose) flush_batch(r);
    (void)lay_socket_state(r->socket); // On its way at once
}

static uint32_t room_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    lay_room *r = of(self);
    if (!r || r->stage < WELCOME) return 0;
    if (!r->trip_said && capacity >= 5u) {
        const uint8_t trip[5] = {PURR_CONSENSUS_TRIP, (uint8_t)r->trip, (uint8_t)(r->trip >> 8u), (uint8_t)(r->trip >> 16u),
                                 (uint8_t)(r->trip >> 24u)};
        r->trip_said = true;
        memcpy(data, trip, sizeof trip);
        *from = relay_address;
        return sizeof trip;
    }
    if (r->pass && !r->entered && capacity) {
        r->entered = true;
        if (!r->create) {
            *(uint8_t *)data = PURR_CONSENSUS_ENTERED;
            *from = relay_address;
            return 1u;
        }
    }
    if (r->looks && capacity >= 5u) {
        // Inputs don't wait behind the rest there, so nothing else says how much of it does
        const uint32_t waiting = lay_socket_waiting(r->socket);
        r->looks = false;
        if (waiting != r->waiting) {
            r->waiting = waiting;
            const uint8_t said[5] = {PURR_CONSENSUS_WAITING, (uint8_t)waiting, (uint8_t)(waiting >> 8u), (uint8_t)(waiting >> 16u),
                                     (uint8_t)(waiting >> 24u)};
            memcpy(data, said, sizeof said);
            *from = relay_address;
            return sizeof said;
        }
    }
    if (!read_ahead(r) || r->next_size > capacity) return 0;
    const uint32_t size = r->next_size;
    const uint8_t *m = r->next;
    if (r->stage == WELCOME && m[0] != 0x90u && m[0] != 0x91u && m[0] != 0x94u) { // Tools and packets may come before it's in
        // One that keeps no worlds has an older welcome, shorter: a relay on this machine, reached with no ticket
        const bool older = !r->balancer[0] && size >= 20u && (m[1] == 1u || m[1] == 2u);
        if (m[0] != 0x80u || (!older && (size < 56u || m[1] != 3u))) {
            fail(r, "The relay speaks another version of Consensus. Update PurrNet Cheetah and rebuild the game.");
            return 0;
        }
        const uint32_t ticks = (uint32_t)m[8] | (uint32_t)m[9] << 8 | (uint32_t)m[10] << 16 | (uint32_t)m[11] << 24;
        const uint32_t rate = (uint32_t)m[12] | (uint32_t)m[13] << 8 | (uint32_t)m[14] << 16 | (uint32_t)m[15] << 24;
        lay_seat *s = seat_of(r); // The seat lasts as long as the match, and two minutes more
        if (s && !r->claims && ticks && rate) s->until = lay_now() + 120.0 + (double)ticks / rate;
        go(r, LIVE);
    }
    r->next_size = 0;
    hear_margin(r, m, size);
    memcpy(data, m, size);
    *from = relay_address;
    return size;
}

static void close_room(void)
{
    lay_room *r = room;
    if (!r) return;
    room = NULL;
    last_seat = seat_of(r);
    if (r->left) {
        memcpy(departed.name, r->code, sizeof departed.name);
        memcpy(departed.balancer, r->balancer, sizeof departed.balancer);
        memcpy(departed.project, r->project, sizeof departed.project);
        departed.until = lay_now() + FREED_SECONDS;
    }
    if (r->ask) lay_forget(r->ask);
    if (r->listing) lay_forget(r->listing);
    r->listing = 0;
    forget_pings(r);
    drop_early(r);
    const bool awaits = r->socket && r->stage == ADMIT && !r->claims;
    if (r->socket) {
        if (!r->failed && r->stage >= WELCOME) flush(r);
        step_leaving(true);
        leaving = r->socket;
        leaving_since = lay_now();
        if (awaits) unseated = r; // Freed with the socket, or as the seat comes
        step_leaving(false); // On its way at once
    }
    if (!awaits) free(r);
}

static void room_close(void *self)
{
    if (of(self)) close_room();
}

// ---- What the standard host calls (purr/platform.h) ----

static bool room_name(const char *name)
{
    size_t n = 0;
    for (; name[n]; n++) {
        const char c = name[n];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_')) return false;
    }
    return n && n <= NAME_MOST;
}

bool purr_platform_consensus_pass(const char *code)
{
    return match_name(code + strspn(code, " \t\r\n"));
}

bool purr_platform_consensus_begin(const purr_consensus_room *want, purr_transport *out, purr_address *relay)
{
    close_room();
    room = calloc(1, sizeof *room);
    if (!room) return false;
    lay_room *r = room;
    if (!++rooms_opened) rooms_opened = 1u;
    r->number = rooms_opened;
    r->create = !want->code;
    r->registers = want->registers;
    r->hears = want->early;
    r->players = want->players < PLAYERS_MOST ? want->players : PLAYERS_MOST;
    r->tick_rate = want->tick_rate;
    // The relay's: the seconds it may take to run every tick since the start, 0 for no such time, -1 for as long as it takes
    r->late = want->late_join == PURR_LATE_JOIN_NEVER ? 0 : want->late_join ? want->late_join : PURR_LATE_JOIN_DEFAULT;
    r->timeout = want->timeout ? want->timeout : PURR_TIMEOUT_DEFAULT;
    r->began = lay_now();
    memcpy(r->simulation, want->simulation, 32);
    to_hex(r->build, want->simulation);
    *out = (purr_transport){.self = (void *)(uintptr_t)r->number, .send = room_send, .receive = room_receive,
                            .close = room_close, .flush = room_flush};
    *relay = relay_address;
    // (Unity's scenes are some 20 bytes each)
    bool fits = want->opening_bytes <= sizeof r->opening;
    if (fits && want->opening_bytes) memcpy(r->opening, want->opening, want->opening_bytes);
    r->opening_size = fits ? want->opening_bytes : 0;
    for (uint32_t at = 0; fits && at < r->opening_size;) {
        const uint32_t size = at + 2u <= r->opening_size ? (uint32_t)r->opening[at] | (uint32_t)r->opening[at + 1u] << 8u : 0;
        fits = size && size <= INPUT_MOST - 3u && size <= r->opening_size - at - 2u;
        at += 2u + size;
    }
    if (!fits) {
        fail(r, OPENING_TOO_BIG);
        return true;
    }
    const purr_consensus_route *route = want->route;
    char project[160];
    if (route) {
        r->named = true;
        r->create = route->create;
        if (!room_name(route->name)) {
            fail(r, "Room Name has 1 to 64 letters, digits, '-' or '_'. Change it on PurrTransport.");
            return true;
        }
        snprintf(r->code, sizeof r->code, "%s", route->name);
        if (!route->balancer[0]) {
            snprintf(r->relay, sizeof r->relay, "ws://127.0.0.1:%u/", (unsigned)route->port);
            go(r, WAIT);
            step(r);
            return true;
        }
        snprintf(r->balancer, sizeof r->balancer, "%s", route->balancer);
        snprintf(project, sizeof project, "%s", route->project);
        if (match_name(r->code)) take_pass(r);
    } else {
        lay_balancer(r->balancer, sizeof r->balancer);
        lay_project(project, sizeof project);
    }
    size_t length = strlen(r->balancer);
    while (length && r->balancer[length - 1u] == '/') r->balancer[--length] = '\0';
    if ((strncmp(r->balancer, "https://", 8) != 0 && !loopback(r->balancer)) || !header_safe(r->balancer)) {
        char why[PURR_MESSAGE_BYTES];
        snprintf(why, sizeof why, r->named ? "The Master Server %.60s has no Consensus, which needs one at an https:// address. Set "
                                             "Master Server under Advanced back to https://purrtransport.purrservers.com/."
                                           : "The relay at %.60s has no Consensus, which needs PurrLay at an https:// address. Clear "
                                             "the relay's address, or set Hosting Mode to Player Hosted.", r->balancer);
        fail(r, why);
        return true;
    }
    if (!project[0] && !r->registers && !lay_unlinked()) {
#if defined(__wasm__)
        fail(r, "To play with others, publish this page to a temporary link (purrnet.dev/publish-game.mjs). For any other site, "
                "link a free PurrNet project and build the game again.");
#else
        if (r->named) fail(r, "Consensus needs a project outside the editor. Link a free one in Tools/PurrNet/PurrServices and build "
                              "the game again, or set PurrTransport.projectKey to its public key (pk_pub_).");
        else fail(r, "Consensus needs a PurrNet project outside the editor. Link a free one in the editor and build the game again, or "
                "set Hosting Mode to Player Hosted. In an engine of your own, set project_key, or --hosting player.");
#endif
        return true;
    }
    if (project[0] && (strncmp(project, "pk_pub_", 7) != 0 || !hex(project + 7))) {
        fail(r, "The project's key isn't a public one (pk_pub_ and 64 letters and digits). Copy the public key from "
                "purrnet.dev, and keep the secret one out of the game.");
        return true;
    }
    snprintf(r->project, sizeof r->project, "%.120s", project);
    if (r->named) {
        for (const char *at = route->regions; (r->create || r->pass) && at && *at && r->region_count < REGIONS_MOST;) {
            const size_t n = strcspn(at, "\n");
            lay_region *g = &r->regions[r->region_count];
            if (n && n < sizeof g->name) {
                memcpy(g->name, at, n);
                g->name[n] = '\0';
                if (header_safe(g->name)) g->answered = ++r->region_count; // Asked in the order they're given
                else memset(g, 0, sizeof *g);
            }
            at += n + (at[n] != '\0');
        }
    } else if (r->create) {
        r->chosen = want->opens && want->opens[0];
        r->meets = !r->chosen && purr_platform_room_wanted(r->code);
        if (r->chosen) snprintf(r->code, sizeof r->code, "%s", want->opens);
        else if (!r->meets) new_code(r->code);
        if (want->region && want->region[0]) {
            if (!header_safe(want->region) || strlen(want->region) >= sizeof r->regions[0].name) {
                fail(r, "The region isn't one of PurrLay's. Use a name like france, or leave it empty for the nearest.");
                return true;
            }
            snprintf(r->regions[0].name, sizeof r->regions[0].name, "%s", want->region);
            r->region_count = 1u;
        }
    } else {
        size_t n = 0;
        bool valid = true;
        const char *given = want->code + strspn(want->code, " \t\r\n");
        if (match_name(given)) { // Whose case does
            n = strcspn(given, " \t\r\n");
            snprintf(r->code, sizeof r->code, "%.*s", (int)(n < sizeof r->code ? n : 0u), given);
            if (!room_name(r->code)) {
                fail(r, "This isn't a whole pass to a match. Ask for it again.");
                return true;
            }
            take_pass(r);
            go(r, WAIT);
            step(r);
            return true;
        }
        for (const char *c = want->code; *c && valid; c++) { // Case and spaces don't matter
            if (*c == ' ') continue;
            const char upper = *c >= 'a' && *c <= 'z' ? (char)(*c - 'a' + 'A') : *c;
            valid = n < PURR_ROOM_CODE_LENGTH && strchr(PURR_ROOM_CODE_LETTERS, upper) != NULL;
            if (valid) r->code[n++] = upper;
        }
        if (!valid || n != PURR_ROOM_CODE_LENGTH) {
            char why[PURR_MESSAGE_BYTES];
            snprintf(why, sizeof why, "'%.32s' isn't a room code. A code is 6 letters and digits, like K7QF2M.", want->code);
            fail(r, why);
            return true;
        }
    }
    go(r, WAIT);
    step(r);
    return true;
}

purr_consensus_state purr_platform_consensus_state(void)
{
    step_leaving(false);
    lay_room *r = room;
    if (!r) return PURR_CONSENSUS_NONE;
    step(r);
    // What came before the link went is played first
    if (!r->failed && r->stage >= WELCOME && lay_socket_state(r->socket) == LAY_CLOSED && !read_ahead(r)) lost(r);
    if (r->failed) return PURR_CONSENSUS_FAILED;
    if (r->stage == UNREGISTERED) return PURR_CONSENSUS_UNREGISTERED;
    return r->stage >= WELCOME ? PURR_CONSENSUS_ADMITTED : PURR_CONSENSUS_ENTERING;
}

const char *purr_platform_consensus_why(void)
{
    return room ? room->why : "";
}

void purr_platform_consensus_code(char *out, const size_t size)
{
    if (!size) return;
    snprintf(out, size, "%s", room && !room->failed && room->stage >= WELCOME ? room->code : "");
    purr_platform_consensus_hide(out);
}

void purr_platform_consensus_region(char *out, const size_t size)
{
    if (size) snprintf(out, size, "%s", room && !room->failed && room->stage >= WELCOME ? room->place : "");
}

void purr_platform_consensus_hide(char *name)
{
    if (match_name(name)) name[MATCH_LENGTH] = '\0';
}

bool purr_platform_consensus_roster(uint64_t *here, uint64_t *returning)
{
    lay_room *r = room;
    if (!r || r->roster_read == r->roster_count) return false;
    const uint64_t *next = r->rosters[r->roster_read++ % ROSTERS_MOST];
    *here = next[0];
    *returning = next[1];
    return true;
}

purr_consensus_way purr_platform_consensus_way(void)
{
    if (!room || room->stage < ADMIT || !room->socket) return PURR_CONSENSUS_NO_WAY;
#if defined(__wasm__)
    return room->over_direct ? PURR_CONSENSUS_WEBRTC : PURR_CONSENSUS_WEBSOCKET;
#else
    return room->over_direct ? PURR_CONSENSUS_UDP : PURR_CONSENSUS_WEBSOCKET;
#endif
}

void purr_platform_consensus_ended(void)
{
    lay_seat *s = room ? seat_of(room) : last_seat;
    if (s) memset(s, 0, sizeof *s);
    last_seat = NULL;
}

bool purr_platform_consensus_opened(void)
{
    return room && room->create;
}

void purr_platform_consensus_registered(const char *why)
{
    lay_room *r = room;
    if (!r || r->failed || r->stage != UNREGISTERED) return;
    if (why && why[0]) {
        fail(r, why);
        return;
    }
    r->registered = true;
    r->began = lay_now();
    ask(r);
}

void purr_platform_consensus_flush(void)
{
    step_leaving(false);
    if (!room || room->failed || room->stage < WELCOME) return;
    flush_frame(room);
    (void)lay_socket_state(room->socket); // On its way at once
}

void purr_platform_consensus_close(void)
{
    close_room();
}

// ---- The system's part ----

double lay_now(void)
{
    return (double)purr_time_now_ns() * 1e-9;
}

#if defined(__wasm__)

#include "purr_web.h"

// A page that closes says goodbye itself (purr.js's leaveRooms)
void purr_platform_consensus_finish(void)
{
}

struct lay_socket {
    uint32_t number;
};

uint32_t lay_get(const char *url, const char *headers, const float seconds)
{
    return purr_web_socket_get(url, headers, seconds);
}

double lay_took(const uint32_t ticket)
{
    return purr_web_io_request_took(ticket);
}

bool lay_got(const uint32_t ticket, int32_t *status, char **text)
{
    uint32_t size = 0;
    const int32_t error = purr_web_io_fetch_poll(ticket, &size);
    if (error < 0) return false;
    *status = error == 0 ? purr_web_io_request_status(ticket) : 0;
    *text = calloc((size_t)size + 1u, 1);
    if (*text && size && purr_web_io_fetch_read(ticket, *text, size) != 0) *status = 0;
    if (!*text) {
        *status = 0;
        *text = calloc(1, 1);
    }
    purr_web_io_fetch_forget(ticket);
    return true;
}

void lay_forget(const uint32_t ticket)
{
    purr_web_io_fetch_forget(ticket);
}

lay_socket *lay_socket_open(const char *url)
{
    const uint32_t number = purr_web_socket_open(url);
    lay_socket *s = number ? calloc(1, sizeof *s) : NULL;
    if (s) s->number = number;
    return s;
}

// The relay's data channels: a socket to the page's code in all but how it opens
lay_socket *lay_socket_direct(const lay_direct *to)
{
    const uint32_t number = to->offer[0] ? purr_web_socket_direct(to->offer) : 0u;
    lay_socket *s = number ? calloc(1, sizeof *s) : NULL;
    if (s) s->number = number;
    return s;
}

int lay_socket_state(lay_socket *s)
{
    return purr_web_socket_state(s->number);
}

void lay_socket_send(lay_socket *s, const void *data, const uint32_t size)
{
    purr_web_socket_send(s->number, data, size);
}

// Its channels are sealed as they are
bool lay_socket_loose(lay_socket *s, const uint8_t *key)
{
    (void)key;
    return purr_web_socket_loose(s->number);
}

bool lay_socket_send_loose(lay_socket *s, const void *data, const uint32_t size)
{
    return purr_web_socket_send_loose(s->number, data, size);
}

uint32_t lay_socket_waiting(lay_socket *s)
{
    return purr_web_socket_waiting(s->number);
}

uint32_t lay_socket_receive(lay_socket *s, void *out, const uint32_t capacity)
{
    return purr_web_socket_receive(s->number, out, capacity);
}

bool lay_socket_finish(lay_socket *s, const bool now)
{
    if (!purr_web_socket_finish(s->number, now)) return false;
    free(s);
    return true;
}

void lay_balancer(char *out, const size_t size)
{
    purr_web_socket_relay(out, (uint32_t)size);
}

void lay_project(char *out, const size_t size)
{
    purr_web_socket_project(out, (uint32_t)size);
}

bool lay_unlinked(void)
{
    return purr_web_socket_unlinked();
}

const char *lay_insecure(void)
{
    return NULL; // The browser's
}

#else

#include "fetch.h"
#include "relay_udp.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

// The program or its game ends: a room left just before is told so, or it would wait two minutes for a player who left
// on purpose. lay_leave_seconds at most, and a few milliseconds where the relay answers.
void purr_platform_consensus_finish(void)
{
    close_room();
    while (leaving) {
        step_leaving(false);
        if (!leaving) break;
        rtc_nap();
    }
}

struct lay_socket {
    rtc_ws ws;
    purr_relay_udp *udp; // ...in place of the WebSocket
    bool finishing;
};

uint32_t lay_get(const char *url, const char *headers, const float seconds)
{
    return purr_request_direct_begin(url, headers, seconds);
}

double lay_took(const uint32_t ticket)
{
    return purr_request_took(ticket);
}

bool lay_got(const uint32_t ticket, int32_t *status, char **text)
{
    purr_io_error error = PURR_IO_FAILED;
    uint8_t *data = NULL;
    uint32_t size = 0;
    if (!purr_request_poll(ticket, &error, status, &data, &size)) return false;
    if (error != PURR_IO_NONE) *status = 0;
    *text = calloc((size_t)size + 1u, 1);
    if (*text && size) memcpy(*text, data, size);
    if (!*text) {
        *status = 0;
        *text = calloc(1, 1);
    }
    free(data);
    return true;
}

void lay_forget(const uint32_t ticket)
{
    purr_fetch_forget(ticket);
}

lay_socket *lay_socket_open(const char *url)
{
    lay_socket *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    if (rtc_ws_open(&s->ws, url, rtc_now())) return s;
    free(s);
    return NULL;
}

lay_socket *lay_socket_direct(const lay_direct *to)
{
    lay_socket *s = to->port ? calloc(1, sizeof *s) : NULL;
    if (s) s->udp = purr_relay_udp_open(to->host, to->port, to->certificate);
    if (s && s->udp) return s;
    free(s);
    return NULL;
}

int lay_socket_state(lay_socket *s)
{
    if (s->udp) {
        const int state = purr_relay_udp_state(s->udp);
        return state == PURR_RELAY_UDP_OPEN ? LAY_OPEN : state == PURR_RELAY_UDP_CONNECTING ? LAY_CONNECTING : LAY_CLOSED;
    }
    rtc_ws_update(&s->ws, rtc_now());
    return s->ws.state == RTC_WS_OPEN ? LAY_OPEN : s->ws.state == RTC_WS_CONNECTING ? LAY_CONNECTING : LAY_CLOSED;
}

void lay_socket_send(lay_socket *s, const void *data, const uint32_t size)
{
    if (s->udp) purr_relay_udp_send(s->udp, data, size);
    else rtc_ws_send_binary(&s->ws, data, size);
}

bool lay_socket_loose(lay_socket *s, const uint8_t *key)
{
    return s->udp && key && purr_relay_udp_loose(s->udp, key);
}

bool lay_socket_send_loose(lay_socket *s, const void *data, const uint32_t size)
{
    return s->udp && purr_relay_udp_send_loose(s->udp, data, size);
}

uint32_t lay_socket_waiting(lay_socket *s)
{
    return s->udp ? purr_relay_udp_waiting(s->udp) : 0u;
}

uint32_t lay_socket_receive(lay_socket *s, void *out, const uint32_t capacity)
{
    if (s->udp) return purr_relay_udp_receive(s->udp, out, capacity);
    size_t size = 0;
    return rtc_ws_next_binary(&s->ws, out, capacity, &size) ? (uint32_t)size : 0u;
}

void lay_balancer(char *out, const size_t size)
{
    snprintf(out, size, "%s", purr_rooms_relay());
}

void lay_project(char *out, const size_t size)
{
    snprintf(out, size, "%s", purr_rooms_project());
}

bool lay_unlinked(void)
{
    return false;
}

const char *lay_insecure(void)
{
    return rtc_tls_missing();
}

// What the relay still says to a player who left: its last ticks, which nobody plays, and before them the seat of one who
// left while it was on its way. It's theirs for as long as any, and joining the room again gives it back.
static void hear_late(lay_socket *s)
{
    uint8_t m[PACKET_MOST];
    for (uint32_t size; (size = lay_socket_receive(s, m, sizeof m)) != 0;) {
        if (s != leaving || !unseated || (size != 33u && size != 34u) || m[0] != 0x84u) continue;
        keep_seat(unseated, m + 1);
        free(unseated);
        unseated = NULL;
    }
}

bool lay_socket_finish(lay_socket *s, const bool now)
{
    if (s->udp) {
        hear_late(s);
        if (!purr_relay_udp_finish(s->udp, now)) return false;
        free(s);
        return true;
    }
    if (!s->finishing) {
        s->ws.keeps = true;
        rtc_ws_finish(&s->ws, rtc_now());
        s->finishing = true;
    }
    rtc_ws_update(&s->ws, rtc_now());
    hear_late(s);
    if (s->ws.state != RTC_WS_CLOSED && !now) return false;
    rtc_ws_close(&s->ws);
    free(s);
    return true;
}

#endif
