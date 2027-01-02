// Rooms (see purr/platform.h): matches found by a code, through the relay.
// On the web, the page's JavaScript does the work (platform/web/purr.js), on
// the browser's WebRTC. On desktop, this does the same on our own
// (platform/src/rtc). Either way, a room is a transport: players are numbered
// in it, the host 0 to those who join, and they 1 and up to the host.

#if !defined(_WIN32) && !defined(__APPLE__) && !defined(__wasm__)
#define _DEFAULT_SOURCE
#endif

#include "purr/platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/page.h"
#include "purr/time.h"
#include "embedded.h"
#include "purrlay.h"

// The room this program is in, whichever machine does the work: `number`
// tells rooms apart, so a transport left over from the last one does nothing.
static uint32_t backend_host(const char *code); // The room's, NULL for a random one
static uint32_t backend_join(const char *code);
static uint32_t backend_migrate(const char *code, const char *key);
static int backend_moved(uint32_t number); // purr_platform_room_migrated's answer, for room `number`
static void backend_key(char out[PURR_ROOM_KEY_LENGTH + 1]);
static void backend_end(uint32_t number); // The match in room `number`, which this program hosts, ended
static void backend_close(uint32_t number);
static void backend_code(char out[PURR_ROOM_CODE_LENGTH + 1]);
// The link that joins room `room` into `out` (`size` bytes, which hold it with its NUL): false for none
static bool backend_invite(const char *room, char *out, size_t size);
static bool backend_failed(void);
static void backend_send(uint32_t number, uint32_t to, const void *data, uint32_t size);
static void backend_flush(uint32_t number);
static uint32_t backend_receive(uint32_t number, uint32_t *from, void *data, uint32_t capacity);
static double backend_arrived(void); // When the datagram backend_receive last gave arrived: seconds, by purr_time_now_ns
static void backend_ping(int32_t ping_ms, uint32_t answer_ms);
static bool backend_netcode_wanted(void);
static void backend_netcode(const double *values, uint32_t count);

#if defined(__wasm__)

#include "purr_web.h"

// A page that closes says goodbye itself (purr.js's leaveRooms)
void purr_platform_room_finish(void)
{
}

static bool relay_named(void)
{
    return true; // The page says which
}

static char chosen_code[PURR_ROOM_CODE_LENGTH + 1]; // What the game opened the last room it hosts with, "" for none

static uint32_t backend_host(const char *code)
{
    snprintf(chosen_code, sizeof chosen_code, "%s", code ? code : "");
    return purr_web_room_host(chosen_code);
}

static uint32_t backend_join(const char *code)
{
    return purr_web_room_join(code);
}

static uint32_t backend_migrate(const char *code, const char *key)
{
    return purr_web_room_migrate(code, key);
}

static int backend_moved(const uint32_t number)
{
    return purr_web_room_migrated(number);
}

static void backend_key(char out[PURR_ROOM_KEY_LENGTH + 1])
{
    purr_web_room_key(out);
}

static void backend_end(const uint32_t number)
{
    purr_web_room_end(number);
}

static void backend_close(const uint32_t number)
{
    purr_web_room_close(number);
}

static void backend_code(char out[PURR_ROOM_CODE_LENGTH + 1])
{
    purr_web_room_code(out);
}

// The page writes the link, as only it knows its own address.
static bool backend_invite(const char *room, char *out, const size_t size)
{
    return purr_web_room_invite(room, out, (uint32_t)size) > 0; // A page's size_t is 32 bits
}

static bool backend_failed(void)
{
    return purr_web_room_failed();
}

static const char *backend_why(void)
{
    if (!purr_web_room_taken()) return ""; // The page's console has it
    static char why[160];
    snprintf(why, sizeof why, ROOM_TAKEN, chosen_code);
    return why;
}

static const char *backend_unreached(void)
{
    return ""; // The page's console has it
}

static void backend_send(const uint32_t number, const uint32_t to, const void *data, const uint32_t size)
{
    purr_web_room_send(number, to, data, size);
}

// The page sends each at once
static void backend_flush(const uint32_t number)
{
    (void)number;
}

static uint32_t backend_receive(const uint32_t number, uint32_t *from, void *data, const uint32_t capacity)
{
    return purr_web_room_receive(number, from, data, capacity);
}

// The page notes when each datagram came, by the clock the program has too.
static double backend_arrived(void)
{
    return purr_web_room_arrived() * 1e-3;
}

static bool backend_reliable(const uint32_t number)
{
    return purr_web_room_reliable(number);
}

static void backend_ping(const int32_t ping_ms, const uint32_t answer_ms)
{
    purr_web_room_ping(ping_ms, answer_ms);
}

static bool backend_netcode_wanted(void)
{
    return purr_web_netcode_wanted();
}

static void backend_netcode(const double *values, const uint32_t count)
{
    purr_web_netcode(values, count);
}

// A page's relay is its own to say (purr.js: `Purr.relay`).
void purr_platform_set_relay(const char *url)
{
    (void)url;
}

// ...and its project key (purr.js: `Purr.projectKey`).
void purr_platform_set_project_key(const char *key)
{
    (void)key;
}

#else

#include "consensus.h"
#include "rtc/rtc.h"

#define RELAY "https://purrtransport.purrservers.com" // PurrLay's balancer
#define PEERS PURR_PLAYERS_MOST

typedef struct room_peer {
    rtc_peer *peer;
    uint32_t number;
    int relay_id; // The relay's number for them, while they're joining; -1 after
} room_peer;

typedef struct native_room {
    uint32_t number;
    bool hosting;
    bool moving; // Host migration: the relay says whether it hosts the room or joins it (`moved`, see backend_moved)
    int moved;
    bool failed;
    char why[400];
    bool chosen;    // Hosting: with a code of the game's, and no other will do
    bool reachable; // Hosting: the relay knows the room
    bool connected; // Joining: the host is reached
    double opened;
    double join_again; // Joining a room the relay doesn't know yet: when to ask again
    char code[PURR_ROOM_CODE_LENGTH + 1];
    char key[PURR_ROOM_KEY_LENGTH + 1]; // Lets its players meet in it again, with host migration
    rtc_ws ws;
    bool ws_live;
    bool announced; // This connection asked the relay for the room already
    double reconnect_at;
    rtc_ice_config ice;
    room_peer *peers;
    int peer_count, peer_capacity;
    uint32_t next_number;
    int next_read;
    double arrived; // When the datagram backend_receive last gave arrived
} native_room;

static native_room *room;
static uint32_t rooms_opened;

// Another relay, for a program Purr is inside of (purr/embed.h); else
// PURR_RELAY picks one, like one on this machine for tests, which can be plain
// ws://.
static char *relay_asked;

void purr_platform_set_relay(const char *url)
{
    free(relay_asked);
    relay_asked = NULL;
    if (!url || !url[0]) return;
    const size_t size = strlen(url) + 1;
    relay_asked = purr_alloc(size);
    memcpy(relay_asked, url, size);
}

static const char *relay_url(void);
static const char *project_key(void);

const char *purr_rooms_relay(void)
{
    return relay_url();
}

const char *purr_rooms_project(void)
{
    return project_key();
}

static const char *relay_url(void)
{
    if (relay_asked) return relay_asked;
    const char *env = getenv("PURR_RELAY");
    return env && env[0] ? env : RELAY;
}

// Whether someone said which relay, rather than leaving it the public one
static bool relay_named(void)
{
    const char *env = getenv("PURR_RELAY");
    return relay_asked || (env && env[0]);
}

// The project PurrLay charges a room's traffic to (purr/embed.h), or
// $PURR_PROJECT_KEY; none, its anonymous development relay.
static char *project_key_asked;

void purr_platform_set_project_key(const char *key)
{
    free(project_key_asked);
    project_key_asked = NULL;
    if (!key || !key[0]) return;
    const size_t size = strlen(key) + 1;
    project_key_asked = purr_alloc(size);
    memcpy(project_key_asked, key, size);
}

static const char *project_key(void)
{
    if (project_key_asked) return project_key_asked;
    const char *env = getenv("PURR_PROJECT_KEY");
    return env ? env : "";
}

// A relay at an http:// or https:// address is a PurrLay balancer
// (purrlay.c), which this room is on: the calls below go there.
static bool on_purrlay;

static void new_code(char code[PURR_ROOM_CODE_LENGTH + 1])
{
    uint8_t r[PURR_ROOM_CODE_LENGTH];
    rtc_random(r, sizeof r);
    for (int i = 0; i < PURR_ROOM_CODE_LENGTH; i++) code[i] = PURR_ROOM_CODE_LETTERS[r[i] & 31];
    code[PURR_ROOM_CODE_LENGTH] = '\0';
}

// A room's key: 128 random bits, in hex.
static void new_key(char key[PURR_ROOM_KEY_LENGTH + 1])
{
    uint8_t r[PURR_ROOM_KEY_LENGTH / 2];
    rtc_random(r, sizeof r);
    for (int i = 0; i < PURR_ROOM_KEY_LENGTH / 2; i++) snprintf(key + 2 * i, 3, "%02x", r[i]);
}

static void relay_send(native_room *r, const char *json)
{
    if (r->ws_live && r->ws.state == RTC_WS_OPEN) rtc_ws_send(&r->ws, json, strlen(json));
}

static void relay_close(native_room *r)
{
    if (r->ws_live) rtc_ws_close(&r->ws);
    r->ws_live = false;
}

static void remove_peer(native_room *r, const int i)
{
    rtc_peer_free(r->peers[i].peer);
    r->peers[i] = r->peers[--r->peer_count];
}

// What failed, kept for the game to be told (purr_platform_room_why)
static void failed_as(native_room *r, const char *why, const char *what)
{
    r->failed = true;
    snprintf(r->why, sizeof r->why, why, what);
    fprintf(stderr, "purr: %s\n", r->why);
}

// The relay's gone: a host opens its room again once it's back, and players
// already in keep playing; one joining can't go on.
static void relay_lost(native_room *r, const double now)
{
    relay_close(r);
    if (r->hosting) {
        if (r->reachable) fprintf(stderr, "purr: lost the relay; room %s opens again once it's back\n", r->code);
        r->reachable = false;
        r->reconnect_at = now + 3.0;
        for (int i = r->peer_count - 1; i >= 0; i--) {
            if (!rtc_peer_keep(r->peers[i].peer)) remove_peer(r, i);
            else r->peers[i].relay_id = -1;
        }
    } else if (!r->connected && !r->failed && !r->peer_count && now - r->opened < 10.0) {
        // Not introduced yet: the relay may be waking up (it refuses
        // connections for a moment then), so try again
        r->reconnect_at = now + 1.0;
    } else if (!r->connected && !r->failed) {
        if (r->moving) r->moved = -1;
        failed_as(r, "can't reach the relay at %s to join the room. Check the connection and try again", relay_url());
    }
}

static void relay_connect(native_room *r, const double now)
{
    relay_close(r);
    r->ws_live = rtc_ws_open(&r->ws, relay_url(), now);
    r->announced = false;
    if (!r->ws_live) relay_lost(r, now);
}

// "stun:host:port" or "turn:host:port?transport=udp": its address.
static bool server_address(const char *url, rtc_addr *out)
{
    const char *host = strchr(url, ':') + 1;
    char name[256];
    size_t n = 0;
    while (host[n] && host[n] != ':' && host[n] != '?' && n < sizeof name - 1) {
        name[n] = host[n];
        n++;
    }
    name[n] = '\0';
    const uint16_t port = host[n] == ':' ? (uint16_t)strtoul(host + n + 1, NULL, 10) : 3478;
    return n > 0 && rtc_resolve(name, port, out);
}

// The relay's ICE servers: the first STUN one, and the first TURN one on UDP.
static void read_ice(native_room *r, const rtc_json servers)
{
    memset(&r->ice, 0, sizeof r->ice);
    const char *at = NULL;
    rtc_json server;
    while (rtc_json_next(servers, &at, &server)) {
        const rtc_json urls = rtc_json_get(server, "urls");
        char url[256], username[256] = "", credential[256] = "";
        rtc_json_string(rtc_json_get(server, "username"), username, sizeof username);
        rtc_json_string(rtc_json_get(server, "credential"), credential, sizeof credential);
        const char *u = NULL;
        rtc_json item = urls;
        const bool list = urls.text && urls.text[0] == '[';
        while (list ? rtc_json_next(urls, &u, &item) : item.text != NULL) {
            if (rtc_json_string(item, url, sizeof url)) {
                const bool udp = !strstr(url, "transport=") || strstr(url, "transport=udp");
                if (!r->ice.has_stun && strncmp(url, "stun:", 5) == 0) {
                    r->ice.has_stun = server_address(url, &r->ice.stun);
                } else if (!r->ice.has_turn && strncmp(url, "turn:", 5) == 0 && udp && username[0]) {
                    r->ice.has_turn = server_address(url, &r->ice.turn);
                    snprintf(r->ice.username, sizeof r->ice.username, "%s", username);
                    snprintf(r->ice.credential, sizeof r->ice.credential, "%s", credential);
                }
            }
            if (!list) break;
        }
    }
}

static void apply_signal(rtc_peer *p, const rtc_json signal)
{
    static char type[16], sdp[8192], candidate[512];
    const rtc_json description = rtc_json_get(signal, "description");
    const rtc_json c = rtc_json_get(signal, "candidate");
    if (description.text && rtc_json_string(rtc_json_get(description, "type"), type, sizeof type)
        && rtc_json_string(rtc_json_get(description, "sdp"), sdp, sizeof sdp)) {
        rtc_peer_description(p, type, sdp);
    }
    if (c.text && rtc_json_string(rtc_json_get(c, "candidate"), candidate, sizeof candidate)) {
        rtc_peer_candidate(p, candidate);
    }
}

static room_peer *add_peer(native_room *r, const bool offerer, const uint32_t number, const int relay_id)
{
    if ((uint32_t)r->peer_count == PEERS) return NULL;
    if (r->peer_count == r->peer_capacity) {
        const int capacity = r->peer_capacity ? r->peer_capacity * 2 : 8;
        room_peer *peers = realloc(r->peers, (size_t)capacity * sizeof *peers);
        if (!peers) return NULL;
        r->peers = peers;
        r->peer_capacity = capacity;
    }
    rtc_peer *p = rtc_peer_new(offerer, &r->ice);
    if (!p) return NULL;
    r->peers[r->peer_count] = (room_peer){p, number, relay_id};
    return &r->peers[r->peer_count++];
}

static room_peer *peer_by_relay(native_room *r, const double id)
{
    for (int i = 0; i < r->peer_count; i++) {
        if (r->peers[i].relay_id >= 0 && (double)r->peers[i].relay_id == id) return &r->peers[i];
    }
    return NULL;
}

static void on_relay(native_room *r, const char *text)
{
    const rtc_json m = rtc_json_of(text, strlen(text));
    if (!m.text) return;
    // What it says, but for its hello, which has the TURN server's credentials
    rtc_debug("room %s: the relay says %.48s", r->code, rtc_json_get(m, "relay").text ? "hello" : text);
    char code[16], json[128];
    double n = 0;
    if (rtc_json_get(m, "relay").text) {
        read_ice(r, rtc_json_get(m, "ice"));
        if (r->moving) snprintf(json, sizeof json, "{\"migrate\":\"%s\",\"key\":\"%s\"}", r->code, r->key);
        else if (r->hosting) snprintf(json, sizeof json, "{\"host\":\"%s\",\"key\":\"%s\"}", r->code, r->key);
        else snprintf(json, sizeof json, "{\"join\":\"%s\"}", r->code);
        relay_send(r, json);
        r->announced = true;
    } else if (rtc_json_get(m, "hosting").text) {
        rtc_debug("room %s: the relay has it", r->code);
        r->reachable = true;
        if (r->moving) { // The room's host was gone: this machine is now
            r->moving = false;
            r->hosting = true;
            r->moved = 1;
        }
    } else if (rtc_json_get(m, "ended").text && r->moving) { // Its host ended the match there
        r->moving = false;
        r->failed = true;
        r->moved = -2;
    } else if (rtc_json_get(m, "taken").text && r->moving) { // Another key: not the match it was in
        r->moving = false;
        r->moved = -1;
        failed_as(r, "room %s has another match now", r->code);
    } else if (rtc_json_get(m, "taken").text && r->chosen) {
        r->reachable = false;
        failed_as(r, ROOM_TAKEN, r->code);
    } else if (rtc_json_get(m, "taken").text) {
        char wanted[PURR_ROOM_CODE_LENGTH + 1];
        if (purr_platform_room_wanted(wanted) && strcmp(wanted, r->code) == 0) {
            r->reachable = false;
            failed_as(r, "room %s already has a host. Join it, or end the match there", r->code);
            return;
        }
        new_code(r->code);
        snprintf(json, sizeof json, "{\"host\":\"%s\",\"key\":\"%s\"}", r->code, r->key);
        relay_send(r, json);
    } else if (rtc_json_string(rtc_json_get(m, "lost"), code, sizeof code) && r->hosting) {
        // Its players took the room over, thinking it gone: it hosts it no more
        r->reachable = false;
        failed_as(r, "room %s has another host now", code);
    } else if (rtc_json_string(rtc_json_get(m, "missing"), code, sizeof code) && !r->hosting
               && rtc_now() - r->opened < 5.0) {
        // A room its host just opened, which the relay may not know yet
        // (the relay can take a few seconds to wake up): ask again soon
        r->join_again = rtc_now() + 0.5;
    } else if (rtc_json_string(rtc_json_get(m, "missing"), code, sizeof code)
               || rtc_json_string(rtc_json_get(m, "full"), code, sizeof code)
               || rtc_json_string(rtc_json_get(m, "closed"), code, sizeof code)) {
        if (!r->connected && !r->failed) {
            failed_as(r, rtc_json_get(m, "missing").text ? "no room has the code %s"
                       : rtc_json_get(m, "full").text  ? "too many players are joining room %s"
                                                       : "the host closed room %s", code);
        }
    } else if (rtc_json_get(m, "joined").text) {
        if (r->moving) { // The room's host is there: this machine joins it
            r->moving = false;
            r->moved = 2;
        }
        if (!r->hosting && !r->peer_count && !add_peer(r, true, 0, 0)) r->failed = true;
    } else if (rtc_json_number(rtc_json_get(m, "peer"), &n)) {
        if (r->hosting) add_peer(r, false, r->next_number++, (int)n);
    } else if (rtc_json_number(rtc_json_get(m, "from"), &n)) {
        room_peer *p = r->hosting ? peer_by_relay(r, n) : NULL;
        if (p) apply_signal(p->peer, rtc_json_get(m, "signal"));
    } else if (rtc_json_get(m, "signal").text) {
        if (!r->hosting && r->peer_count) apply_signal(r->peers[0].peer, rtc_json_get(m, "signal"));
    } else if (rtc_json_number(rtc_json_get(m, "left"), &n)) {
        room_peer *p = r->hosting ? peer_by_relay(r, n) : NULL;
        if (p && !rtc_peer_keep(p->peer)) remove_peer(r, (int)(p - r->peers));
        else if (p) p->relay_id = -1;
    }
}

// Everything the room has to do: the relay's messages, and each peer's.
static void pump(native_room *r)
{
    const double now = rtc_now();
    const bool joining = !r->hosting && !r->connected && !r->failed && r->reconnect_at > 0.0; // Or migrating
    if (!r->ws_live && (r->hosting || joining) && now >= r->reconnect_at) relay_connect(r, now);
    if (r->join_again > 0.0 && now >= r->join_again) {
        r->join_again = 0.0;
        char json[64];
        snprintf(json, sizeof json, "{\"join\":\"%s\"}", r->code);
        relay_send(r, json);
    }
    if (r->ws_live) {
        rtc_ws_update(&r->ws, now);
        static char message[65536];
        while (r->ws_live && rtc_ws_next(&r->ws, message, sizeof message)) on_relay(r, message);
        if (r->ws_live && r->ws.state == RTC_WS_CLOSED) relay_lost(r, now);
    }
    for (int i = r->peer_count - 1; i >= 0; i--) {
        room_peer *p = &r->peers[i];
        rtc_peer_update(p->peer, now);
        static char signal[8192], wrapped[8400];
        while (rtc_peer_next_signal(p->peer, signal, sizeof signal)) {
            if (r->hosting) snprintf(wrapped, sizeof wrapped, "{\"to\":%d,\"signal\":%s}", p->relay_id, signal);
            else snprintf(wrapped, sizeof wrapped, "{\"signal\":%s}", signal);
            relay_send(r, wrapped);
        }
        if (p->peer->state == RTC_PEER_OPEN && !r->hosting && !r->connected) {
            r->connected = true; // The relay closes once the host sends (backend_receive)
        } else if (p->peer->state == RTC_PEER_FAILED) {
            if (!r->hosting && !r->connected && !r->failed) {
                failed_as(r, "couldn't connect to the host of room %s", r->code);
            }
            // backend_receive drains the inbox before pumping again, even if the peer closed in this update.
            if (!rtc_peer_keep(p->peer)) remove_peer(r, i);
        }
    }
}

// A room whose match ended, telling the relay (see backend_end), on the
// connection it had or a new one, which it keeps until the relay read what it
// said (it answers the close that goes after: rtc_ws_finish), or can't be
// reached. Every call on a room moves them along, and purr/host.h makes one
// each frame (purr_platform_room_failed).
typedef struct goodbye {
    struct goodbye *next;
    rtc_ws ws;
    bool announced; // The connection asked the relay for the room already
    bool said;
    char code[PURR_ROOM_CODE_LENGTH + 1];
    char key[PURR_ROOM_KEY_LENGTH + 1];
} goodbye;

static goodbye *goodbyes;
#define FINISH_SECONDS 2.0 // How long those have, where no frame may come after (purr_platform_room_finish)

static void goodbyes_update(void)
{
    purrlay_settle(); // A room's on PurrLay too
    const double now = rtc_now();
    for (goodbye **at = &goodbyes; *at;) {
        goodbye *g = *at;
        rtc_ws_update(&g->ws, now);
        if (g->ws.state == RTC_WS_OPEN && !g->said) {
            // The relay may not know the room yet: asked for first, as it
            // reads a connection's messages in order
            char json[128];
            if (!g->announced) {
                snprintf(json, sizeof json, "{\"host\":\"%s\",\"key\":\"%s\"}", g->code, g->key);
                rtc_ws_send(&g->ws, json, strlen(json));
            }
            snprintf(json, sizeof json, "{\"end\":\"%s\"}", g->code);
            rtc_ws_send(&g->ws, json, strlen(json));
            g->said = true;
            rtc_ws_finish(&g->ws, now);
            rtc_ws_update(&g->ws, now); // On its way at once
        }
        if (g->ws.state == RTC_WS_CLOSED) {
            const bool told = g->said && g->ws.answered;
            rtc_debug("room %s: %s the relay its match ended", g->code, told ? "told" : "couldn't tell");
            rtc_ws_close(&g->ws);
            *at = g->next;
            free(g);
        } else {
            at = &g->next;
        }
    }
}

void purr_platform_room_finish(void)
{
    purrlay_finish();
    for (const double began = rtc_now(); goodbyes && rtc_now() - began < FINISH_SECONDS; rtc_nap()) goodbyes_update();
}

static void backend_close(const uint32_t number)
{
    if (purrlay_owns(number)) {
        purrlay_close(number);
        return;
    }
    if (!room || room->number != number) return;
    while (room->peer_count) remove_peer(room, room->peer_count - 1);
    relay_close(room);
    free(room->peers);
    free(room);
    room = NULL;
}

static uint32_t open_room(const bool hosting, const char *code, const char *key)
{
    if (room) backend_close(room->number);
    if (purrlay_current()) purrlay_close(purrlay_current());
    on_purrlay = purrlay_is_balancer(relay_url());
    // Before what's left of the room it was in goes, which stays for this
    if (on_purrlay && key) return purrlay_migrate(relay_url(), project_key(), code, key);
    goodbyes_update();
    if (on_purrlay) {
        return hosting ? purrlay_host(relay_url(), project_key(), code) : purrlay_join(relay_url(), project_key(), code);
    }
    room = calloc(1, sizeof *room);
    if (!room) return 0;
    room->number = ++rooms_opened;
    room->hosting = hosting;
    room->moving = key != NULL;
    room->reachable = true;
    room->next_number = 1;
    room->opened = rtc_now();
    if (key) snprintf(room->key, sizeof room->key, "%s", key);
    else if (hosting) new_key(room->key);
    if (hosting) {
        room->chosen = code != NULL;
        if (code) snprintf(room->code, sizeof room->code, "%s", code);
        else if (!purr_platform_room_wanted(room->code)) new_code(room->code);
    } else {
        // Case and spaces don't matter
        size_t n = 0;
        bool valid = true;
        for (const char *c = code; *c && valid; c++) {
            if (*c == ' ') continue;
            const char upper = *c >= 'a' && *c <= 'z' ? (char)(*c - 'a' + 'A') : *c;
            valid = n < PURR_ROOM_CODE_LENGTH && strchr(PURR_ROOM_CODE_LETTERS, upper) != NULL;
            if (valid) room->code[n++] = upper;
        }
        if (!valid || n != PURR_ROOM_CODE_LENGTH) {
            if (room->moving) room->moved = -1;
            failed_as(room, "'%s' isn't a room code. A code is 6 letters and digits, like K7QF2M", code);
            return room->number;
        }
    }
    relay_connect(room, rtc_now());
    return room->number;
}

static uint32_t backend_host(const char *code)
{
    return open_room(true, code, NULL);
}

static uint32_t backend_join(const char *code)
{
    return open_room(false, code, NULL);
}

static uint32_t backend_migrate(const char *code, const char *key)
{
    return open_room(false, code, key);
}

static int backend_moved(const uint32_t number)
{
    goodbyes_update();
    if (purrlay_owns(number)) return purrlay_moved(number);
    if (!room || room->number != number) return -1;
    if (room->moving && !room->failed) pump(room);
    if (!room || room->number != number) return -1;
    return room->failed && room->moved == 0 ? -1 : room->moved;
}

static void backend_key(char out[PURR_ROOM_KEY_LENGTH + 1])
{
    goodbyes_update();
    if (on_purrlay) {
        purrlay_key(out, PURR_ROOM_KEY_LENGTH + 1);
        return;
    }
    snprintf(out, PURR_ROOM_KEY_LENGTH + 1, "%s", room && room->hosting && !room->failed ? room->key : "");
}

// The relay keeps the room as ended a while, so its players don't take it
// over. It hears so on a connection of the room's goodbye (see goodbye): the
// room's own, open or opening, which its closing then leaves be, or a new one.
static void backend_end(const uint32_t number)
{
    if (purrlay_owns(number)) {
        purrlay_end(number);
        return;
    }
    if (!room || room->number != number || !room->hosting || (room->chosen && room->failed)) return; // (Another's room)
    goodbye *g = calloc(1, sizeof *g);
    if (!g) return;
    snprintf(g->code, sizeof g->code, "%s", room->code);
    snprintf(g->key, sizeof g->key, "%s", room->key);
    if (room->ws_live && room->ws.state != RTC_WS_CLOSED) {
        g->ws = room->ws;
        g->announced = room->announced;
        room->ws_live = false;
    } else if (!rtc_ws_open(&g->ws, relay_url(), rtc_now())) {
        free(g);
        return;
    }
    g->next = goodbyes;
    goodbyes = g;
    goodbyes_update();
}

static void backend_code(char out[PURR_ROOM_CODE_LENGTH + 1])
{
    goodbyes_update();
    if (on_purrlay) {
        purrlay_code(out, PURR_ROOM_CODE_LENGTH + 1);
        return;
    }
    const bool shown = room && !room->failed && room->reachable;
    snprintf(out, PURR_ROOM_CODE_LENGTH + 1, "%s", shown ? room->code : "");
}

// A desktop game has no page to link to: the code is the invite.
static bool backend_invite(const char *room, char *out, const size_t size)
{
    (void)room;
    (void)out;
    (void)size;
    return false;
}

static bool backend_failed(void)
{
    goodbyes_update();
    if (on_purrlay) return purrlay_failed();
    return room && room->failed;
}

static const char *backend_why(void)
{
    if (on_purrlay) return purrlay_why();
    return room && room->failed ? room->why : "";
}

static const char *backend_unreached(void)
{
    if (on_purrlay || !room || !room->hosting || room->failed || room->reachable) return "";
    static char why[400];
    snprintf(why, sizeof why, "can't reach the relay at %s. Check the internet connection. The room opens once it's back",
             relay_url());
    return why;
}

static void backend_send(const uint32_t number, const uint32_t to, const void *data, const uint32_t size)
{
    if (purrlay_owns(number)) {
        purrlay_send(number, to, data, size);
        return;
    }
    if (!room || room->number != number) return;
    for (int i = 0; i < room->peer_count; i++) {
        if (room->peers[i].number == to) rtc_peer_send(room->peers[i].peer, 0, data, size);
    }
}

static void backend_flush(const uint32_t number)
{
    if (purrlay_owns(number)) purrlay_flush(number); // Players' own WebRTC sends each at once
}

static uint32_t backend_receive(const uint32_t number, uint32_t *from, void *data, const uint32_t capacity)
{
    goodbyes_update();
    if (purrlay_owns(number)) return purrlay_receive(number, from, data, capacity);
    if (!room || room->number != number) return 0;
    for (int attempt = 0; attempt < 2; attempt++) {
        for (int k = 0; k < room->peer_count; k++) {
            const int i = (room->next_read + k) % room->peer_count;
            const size_t n = rtc_peer_receive(room->peers[i].peer, data, capacity);
            if (n) {
                // Joined: the relay's part is done once the host sends, which
                // it only does with its end open. Not before: the relay tells
                // the host this one left, and a host that hasn't caught up
                // with its own end yet takes it for a player who gave up
                if (!room->hosting && room->ws_live) relay_close(room);
                *from = room->peers[i].number;
                room->arrived = room->peers[i].peer->arrived;
                room->next_read = (i + 1) % room->peer_count;
                return (uint32_t)n;
            }
        }
        if (attempt == 0) pump(room); // Nothing waiting: see what's come
        if (!room || room->number != number) return 0;
    }
    return 0;
}

static double backend_arrived(void)
{
    if (on_purrlay) return purrlay_arrived();
    return room ? room->arrived : 0.0;
}

static bool backend_reliable(const uint32_t number)
{
    return purrlay_owns(number) && purrlay_reliable(number); // Players' own WebRTC, and UDP, lose some
}

// Only a page plays at a slow connection.
static void backend_ping(const int32_t ping_ms, const uint32_t answer_ms)
{
    (void)ping_ms;
    (void)answer_ms;
}

// ...and only a page asks for the session's numbers.
static bool backend_netcode_wanted(void)
{
    return false;
}

static void backend_netcode(const double *values, const uint32_t count)
{
    (void)values;
    (void)count;
}

#endif

// ---------------------------------------------------------------------------
// Rooms as transports

// To those who join, the host's address also holds the room's code, so they
// know it from another room's host (as sessions do when they join again, see
// purr_session_join).
typedef struct room_transport {
    uint32_t number;
    uint32_t code; // Packed, with PURR_ROOM_CODE_BIT; 0 in a room this machine hosts
} room_transport;

static void room_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    const room_transport *r = self;
    if (to.kind == PURR_ADDRESS_ROOM && to.host == r->code) backend_send(r->number, to.port, data, size);
}

static void room_flush(void *self)
{
    backend_flush(((const room_transport *)self)->number);
}

static uint32_t room_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    const room_transport *r = self;
    uint32_t player = 0;
    const uint32_t size = backend_receive(r->number, &player, data, capacity);
    if (size) *from = (purr_address){.kind = PURR_ADDRESS_ROOM, .host = r->code, .port = (uint16_t)player};
    return size;
}

static room_transport *hosts; // The room this machine hosts, NULL for none

static void room_close(void *self)
{
    room_transport *r = self;
    if (hosts == r) hosts = NULL;
    backend_close(r->number);
    free(r);
}

static void room_end(void *self)
{
    const room_transport *r = self;
    backend_end(r->number);
}

// A ping in a room is the network's round trip (purr_transport.clock): each
// datagram is noted as it arrives, by the system or the page, by the one clock
// everything here has.
static double room_clock(void *self)
{
    (void)self;
    return (double)purr_time_now_ns() * 1e-9;
}

static double room_arrived(void *self)
{
    (void)self;
    return backend_arrived();
}

// Whether its connection to a relay is one that brings everything: a WebSocket. It may be another each time the room opens
static bool room_reliable(void *self, const purr_address to)
{
    (void)to; // Everyone in a room is reached the same way
    const room_transport *r = self;
    return backend_reliable(r->number);
}

// A transport for room `number`: false, closing it, without the memory.
static bool transport(const uint32_t number, const uint32_t code, purr_transport *out)
{
    room_transport *r = number ? malloc(sizeof *r) : NULL;
    if (!r) {
        backend_close(number);
        return false;
    }
    *r = (room_transport){number, code};
    *out = (purr_transport){.self = r, .send = room_send, .receive = room_receive, .close = room_close, .end = room_end,
                            .clock = room_clock, .arrived = room_arrived, .reliable = room_reliable, .flush = room_flush};
    return true;
}

// The code, packed: false if it isn't one.
static bool pack(const char *code, uint32_t *out)
{
    uint32_t packed = 0;
    int n = 0;
    for (const char *c = code; *c; c++) {
        if (*c == ' ') continue;
        const char upper = *c >= 'a' && *c <= 'z' ? (char)(*c - 'a' + 'A') : *c;
        const char *at = strchr(PURR_ROOM_CODE_LETTERS, upper);
        if (!at || n == PURR_ROOM_CODE_LENGTH) return false;
        packed = packed << 5 | (uint32_t)(at - PURR_ROOM_CODE_LETTERS);
        n++;
    }
    *out = packed | PURR_ROOM_CODE_BIT;
    return n == PURR_ROOM_CODE_LENGTH;
}

static char wanted_code[PURR_ROOM_CODE_LENGTH + 1];

bool purr_platform_room_want(const char *code)
{
    wanted_code[0] = '\0';
    return !code || !code[0] || purr_platform_room_read(code, wanted_code);
}

bool purr_platform_room_read(const char *code, char out[PURR_ROOM_CODE_LENGTH + 1])
{
    uint32_t packed = 0;
    if (!pack(code, &packed)) return false;
    for (int i = PURR_ROOM_CODE_LENGTH - 1; i >= 0; i--, packed >>= 5) out[i] = PURR_ROOM_CODE_LETTERS[packed & 31u];
    out[PURR_ROOM_CODE_LENGTH] = '\0';
    return true;
}

bool purr_platform_room_wanted(char out[PURR_ROOM_CODE_LENGTH + 1])
{
    memcpy(out, wanted_code, sizeof wanted_code);
    return wanted_code[0] != '\0';
}

bool purr_platform_room_host(const char *code, purr_transport *out)
{
    if (!transport(backend_host(code), 0, out)) return false;
    hosts = out->self;
    return true;
}

bool purr_platform_room_join(const char *code, purr_transport *out, purr_address *server)
{
    // A code that isn't one fails in the backend, which says why
    uint32_t packed = 0;
    if (!pack(code, &packed)) packed = PURR_ROOM_CODE_BIT;
    *server = (purr_address){.kind = PURR_ADDRESS_ROOM, .host = packed, .port = 0};
    return transport(backend_join(code), packed, out);
}

void purr_platform_room_code(char *out, const size_t size)
{
    char code[PURR_ROOM_CODE_LENGTH + 1] = {0};
    backend_code(code);
    if (size) snprintf(out, size, "%s", code);
}

void purr_platform_room_invite(const char *room, char *out, const size_t size)
{
    if (!size) return;
    out[0] = '\0';
    if (!room || !room[0]) return;
    // Only letters, digits and a match's slash reach the program from `?join=` as they are
    bool linkable = true;
    for (const char *c = room; *c; c++) {
        linkable &= (*c >= '0' && *c <= '9') || (*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') || *c == '/';
    }
    const size_t most = size < PURR_INVITE_BYTES ? size : PURR_INVITE_BYTES;
    if (linkable && backend_invite(room, out, most) && memchr(out, '\0', most)) {
        bool printable = true;
        for (const char *c = out; *c; c++) printable &= *c >= 0x20 && *c <= 0x7E;
        if (printable) return;
    }
    snprintf(out, size, "%s", room);
}

// The match this machine hosts on a port and in a room at once (purr_platform_host_open), whose room may fail while
// its port goes on: NULL for none
typedef struct both both;
static both *hosted;
static bool hosted_room_lost(void);
static bool on_port;    // The match purr_platform_host_open last opened is on its port...
static bool port_taken; // ...or couldn't be

bool purr_platform_room_failed(void)
{
    const bool failed = backend_failed();
    // A host's room that failed (a relay that can't be reached, or closed it) is that room's alone where the match is
    // on a port too: players who connect to this machine's address still can, so the match goes on without the room
    if (failed && hosted_room_lost()) return false;
    return failed;
}

const char *purr_platform_room_why(void)
{
    return backend_why();
}

const char *purr_platform_room_unreached(void)
{
    return backend_unreached();
}

void purr_platform_room_ping(const int32_t ping_ms, const uint32_t answer_ms)
{
    backend_ping(ping_ms, answer_ms);
}

bool purr_platform_netcode_wanted(void)
{
    return backend_netcode_wanted();
}

void purr_platform_netcode(const double *values, const uint32_t count)
{
    backend_netcode(values, count);
}

void purr_platform_room_key(char *out, const size_t size)
{
    char key[PURR_ROOM_KEY_LENGTH + 1] = {0};
    backend_key(key);
    if (size) snprintf(out, size, "%s", key);
}

// The room being migrated to (see purr_platform_room_migrate), and its code, packed.
static uint32_t migrating_number;
static uint32_t migrating_code;

void purr_platform_room_migrate(const char *code, const char *key)
{
    if (!pack(code, &migrating_code)) migrating_code = PURR_ROOM_CODE_BIT;
    migrating_number = backend_migrate(code, key);
}

int purr_platform_room_migrated(purr_transport *out, purr_address *server)
{
    if (!migrating_number) return -1;
    const int moved = backend_moved(migrating_number);
    if (moved <= 0) {
        if (moved < 0) migrating_number = 0;
        return moved;
    }
    const uint32_t number = migrating_number;
    migrating_number = 0;
    *server = (purr_address){.kind = PURR_ADDRESS_ROOM, .host = migrating_code, .port = 0};
    // Its host's players see it as 0, as in any room it hosts; to one joining, the host has the room's code
    return transport(number, moved == 1 ? 0u : migrating_code, out) ? moved : -1;
}

// ---------------------------------------------------------------------------
// Hosting: on a UDP port and in a room at once, where there's both

struct both {
    purr_transport udp;
    purr_transport room;
    bool room_first; // Taking turns, so neither waits on the other
    const purr_transport *gave; // Which the last datagram came on
    uint16_t port; // The port asked for: 0 for one the system picked
    bool room_lost; // The room failed, and the match goes on on the port alone (purr_platform_room_failed)
};

// Whether the room that failed is the hosted match's, which goes on on its port: said once, as it fails (the
// relay's own line, said before, says why)
static bool hosted_room_lost(void)
{
    if (!hosted) return false;
    if (!hosted->room_lost) {
        hosted->room_lost = true;
        if (hosted->port) {
            fprintf(stderr, "purr: the match continues without a room. Players can still connect to this machine's address on "
                            "port %u; open a new match to get a room\n", (unsigned)hosted->port);
        } else {
            fprintf(stderr, "purr: the match continues without a room. Players can still connect to this machine's address; "
                            "open a new match to get a room\n");
        }
    }
    return true;
}

bool purr_platform_room_host_again(const char *code)
{
    if (!hosts || !backend_why()[0]) return false;
    const uint32_t number = backend_host(code); // Closes the last
    if (!number) return false;
    hosts->number = number;
    if (hosted) hosted->room_lost = false;
    return true;
}

static void both_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    const both *b = self;
    const purr_transport *t = to.kind == PURR_ADDRESS_ROOM ? &b->room : &b->udp;
    t->send(t->self, to, data, size);
}

static uint32_t both_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    both *b = self;
    b->room_first = !b->room_first && !b->room_lost; // A room that failed has nothing to give
    const purr_transport *first = b->room_first ? &b->room : &b->udp;
    const purr_transport *second = b->room_first ? &b->udp : &b->room;
    uint32_t n = first->receive(first->self, from, data, capacity);
    b->gave = first;
    if (!n) {
        n = second->receive(second->self, from, data, capacity);
        b->gave = second;
    }
    return n;
}

// Both go by the one clock, and each says when its own datagrams arrived.
static double both_clock(void *self)
{
    const both *b = self;
    return b->udp.clock(b->udp.self);
}

static double both_arrived(void *self)
{
    const both *b = self;
    return b->gave ? b->gave->arrived(b->gave->self) : 0.0;
}

static bool both_reliable(void *self, const purr_address to)
{
    const both *b = self;
    return purr_transport_reliable(to.kind == PURR_ADDRESS_ROOM ? &b->room : &b->udp, to);
}

static void both_close(void *self)
{
    both *b = self;
    if (hosted == b) hosted = NULL;
    b->udp.close(b->udp.self);
    b->room.close(b->room.self);
    free(b);
}

static void both_end(void *self)
{
    const both *b = self;
    if (b->room.end) b->room.end(b->room.self);
}

bool purr_platform_host_on_port(void)
{
    return on_port;
}

bool purr_platform_host_port_taken(void)
{
    return port_taken;
}

bool purr_platform_host_open(const char *code, const uint16_t port, purr_transport *out)
{
    purr_transport udp = {0}, in_room = {0};
    // A hidden run (a test nobody watches) is reached from this machine alone, as purr_platform_serve's is: no port
    // opens to the network, which a firewall would ask about, and no room on the public relay, only on one it was given
    const bool hidden = purr_hidden();
    const bool has_udp = hidden ? purr_platform_udp_open_local(port, &udp) : purr_platform_udp_open(port, &udp);
    const bool has_room = (!hidden || relay_named()) && purr_platform_room_host(code, &in_room);
    on_port = has_udp;
#if !defined(__wasm__)
    port_taken = !has_udp;
#endif
    both *b = has_udp && has_room ? malloc(sizeof *b) : NULL;
    if (b) {
        *b = (both){udp, in_room, false, NULL, port, false};
        hosted = b;
        *out = (purr_transport){.self = b, .send = both_send, .receive = both_receive, .close = both_close, .end = both_end,
                                .clock = both_clock, .arrived = both_arrived, .reliable = both_reliable};
        // It carries what both of them do: the lesser of what they say (purr_transport.datagram)
        const uint32_t udp_most = purr_transport_datagram(&udp), room_most = purr_transport_datagram(&in_room);
        out->datagram = udp_most < room_most ? udp_most : room_most;
        return true;
    }
    if (has_udp && has_room) {
        in_room.close(in_room.self);
        *out = udp;
        return true;
    }
    if (has_udp) *out = udp;
    if (has_room) *out = in_room;
    return has_udp || has_room;
}
