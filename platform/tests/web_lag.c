// Web only: a ping in a room, and a page told to play at a slow connection
// (`Purr.lag`, platform/web/purr.js).
//
// A ping is the network's round trip: the page notes when each datagram
// arrived, so the wait for the frame that reads it is no part of it. A lag is
// the ping the page's player is to have, there and back, and what the network
// takes already is part of it: on one that takes 30 ms, a lag of 200 is a ping
// of 200, not of 230.
//
// The page stands in for PurrLay, its rooms' relay, here: a room whose other end
// sends back what it's sent, the network's time later. The program measures as
// a session does: its ping from when it sent to when the answer arrived, by
// the room's clock, and what the answer took to be read, by its frames. It
// says both, as purr/host.h does (purr_platform_room_ping). The page says the
// least a lag can be (`Purr.minLag`): the ping while it added nothing.
//
// Each step sets what it's about, lets the pings settle, then checks what they
// are on the whole over the second after. A step's starts at its first answer.
// The page runs in real time, as every web test does, so the page's timers
// fire when its thread is free: a step that holds packets back through two or
// three of them measures up to 20 ms over its arithmetic. The steps are 20 ms
// or more apart, so the checks still tell each from the others.

#include <stdio.h>

#include "purr/platform.h"
#include "purr_web.h"

#define NETWORK 30 // Milliseconds the other end takes to send back
#define SLOWER 80  // ...once the network got slower
// What pings may be off by on the whole, in real time: the page's timers and
// frames only ever fire late, by up to tens of ms on a busy CI runner; a ping
// can come out early where the page takes off a network time it measured long
// (40 for 30 on a macOS runner: a lag of 100 told came out 87)
#define LATE 48.0
#define EARLY 20.0
#define WINDOW 1.0 // Seconds of pings a step checks

static int failures;

static void check(const bool ok, const char *what)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) failures++;
}

// The browser's side: PurrLay, the relay a page's rooms go through (purr.js).
// Its balancer gives the page a room to join, or a relay to
// host one on and a code no room has; its relay's WebSocket says the page is
// in (a byte, 3), and to a host who joined (0, then each player's id), and
// sends back what it's sent after `net.real` milliseconds: a player's bytes as
// they are, a host's as the relay frames them (1 or 2, the player's id, then
// the bytes). Anything else the page fetches goes to the browser. `net.sent`
// is when the program sent each packet, by its number, and `net.held` how long
// the page held the last one back before the relay had it.
static void stand_in_for_the_browser(void)
{
    purr_web_eval(
        "{ window.net = { real: 0, sent: [], held: 0, helds: [], joins: 0 };"
        "  const fetched = window.fetch.bind(window);"
        "  const reply = (status, body) => ({ status, ok: status === 200, text: async () => JSON.stringify(body),"
        "    json: async () => body });"
        "  window.fetch = async (url, options) => {"
        "    const at = /^https:\\/\\/purrtransport\\.purrservers\\.com(\\/.*)$/.exec(String(url));"
        "    if (String(url) === 'https://api.test/ping') return reply(200, {});"
        "    if (!at) return fetched(url, options);"
        "    const path = at[1];"
        "    if (path === '/servers') return reply(200, { servers: [{ instanceId: 'one', region: 'here', host: 'host.test',"
        "        apiEndpoint: 'https://api.test' }] });"
        "    if (path === '/join') return net.joins++ === 0 ? reply(200, { host: 'join.test', secret: 's', port: 1 })"
        "                                                : reply(404, { error: 'Room not found' });"
        "    if (path === '/allocate_ws') return reply(200, { secret: 's', port: 1 });"
        "    return reply(404, { error: 'Room not found' });"
        "  };"
        "  window.WebSocket = class {"
        "    static CONNECTING = 0; static OPEN = 1; static CLOSING = 2; static CLOSED = 3;"
        "    constructor(url) { this.readyState = 0; this.bufferedAmount = 0; this.hosting = String(url).includes('host.test');"
        "      setTimeout(() => { this.readyState = 1; if (this.onopen) this.onopen(); }, 0); }"
        "    hear(bytes) { if (this.readyState === 1 && this.onmessage) this.onmessage({ data: bytes.buffer }); }"
        "    send(data) { const bytes = new Uint8Array(data);"
        "      if (!this.in) { this.in = true; setTimeout(() => { this.hear(new Uint8Array([3]));"
        "        if (this.hosting) { const joined = new Uint8Array(5); new DataView(joined.buffer).setInt32(1, 7, true); this.hear(joined); }"
        "      }, 0); return; }"
        "      const first = this.hosting ? 5 : 0;"
        "      if (bytes.length < first + 4 || (this.hosting && bytes[0] !== 1)) return;"
        "      net.held = performance.now() - net.sent[new DataView(bytes.buffer).getUint32(first, true)];"
        "      net.helds.push(net.held); if (net.helds.length > 32) net.helds.shift();"
        "      if (this.hosting) bytes[0] = 2;"
        "      setTimeout(() => this.hear(bytes), net.real); }"
        "    close() { this.readyState = 3; setTimeout(() => this.onclose && this.onclose(), 0); }"
        "  }; }");
}

static void page_set(const char *what, const int value)
{
    char script[64];
    snprintf(script, sizeof script, "%s = %d", what, value);
    purr_web_eval(script);
}

// Whether the page held its last packets back about `ms` before they went:
// the median of the last 32, as one real-time timer can fire tens of ms late.
// Real time only ever delivers late, so the bound is one-sided.
static bool held(const double ms)
{
    static const char median[] = "(() => { const h = [...net.helds].sort((a, b) => a - b);"
                                 " return h.length ? h[h.length >> 1] : net.held; })()";
    char script[256];
    snprintf(script, sizeof script, "%s - %.1f <= 36 && %.1f - %s <= 12", median, ms, ms, median);
    const bool ok = purr_web_eval(script);
    if (!ok) {
        snprintf(script, sizeof script, "console.log('held: a median of ' + %s.toFixed(1) + ' ms')", median);
        purr_web_eval(script);
    }
    return ok;
}

// Whether the page says the least a lag can be is about `ms` (`Purr.minLag`).
static bool least(const double ms)
{
    char script[64];
    snprintf(script, sizeof script, "Math.abs(Purr.minLag - %.1f) <= 24", ms);
    return purr_web_eval(script);
}

static bool near(const double a, const double b)
{
    return a - b < LATE && b - a < EARLY;
}

#define REMEMBERED 4096u // Packets it remembers sending: far more than are ever on their way

typedef struct packet {
    uint32_t number;
    uint32_t sent_ms; // The program's time, by its frames, as it went
} packet;

static purr_transport network;
static purr_address other; // Whom it sends to: the room's host, or the player who joined its room
static bool hosting;
static double now;
static uint32_t sent;
static double sent_at[REMEMBERED]; // When each went, by the room's clock
static double ping_ms;             // The network's round trip of the newest answer, as a session measures it
static uint32_t answer_ms;         // ...and what it took to be read, the frames' waits in it
static bool told;                  // Whether it says what it measures, as purr/host.h does

// A session's frame: what came back, what goes out, and what it measured.
// Whether anything came back.
static bool exchange(void)
{
    const uint32_t ms = (uint32_t)(now * 1000.0);
    bool heard = false;
    packet p;
    purr_address from;
    while (network.receive(network.self, &from, &p, sizeof p) == sizeof p) {
        ping_ms = (network.arrived(network.self) - sent_at[p.number % REMEMBERED]) * 1000.0; // The other end holds nothing
        answer_ms = ms - p.sent_ms;
        heard = true;
    }
    p = (packet){.number = sent++, .sent_ms = ms};
    sent_at[p.number % REMEMBERED] = network.clock(network.self);
    char script[64];
    snprintf(script, sizeof script, "net.sent[%u] = performance.now()", (unsigned)p.number);
    purr_web_eval(script);
    network.send(network.self, other, &p, sizeof p);
    if (told) purr_platform_room_ping(hosting ? -1 : (int32_t)(ping_ms + 0.5), answer_ms);
    return heard;
}

enum { REST, UNTOLD, TOLD, CHANGED, SLOWED, SHORT, HOSTING, DONE };

// Seconds each step's pings are left to settle. A network that changed takes
// the longest: the page goes by what pings are on the whole. So does the first
// ping it's told, which it takes whole for what the network takes: one a timer
// delivered 40 ms late leaves the pings as much short, and wears off an eighth
// a ping, of the few a second that count while what the page adds changes (a
// macOS runner, 2026-11-11: 158 for 200 after 2 seconds).
static const double settle[DONE] = {1.0, 1.0, 5.0, 1.0, 5.0, 2.0, 2.0};
static const char *const names[DONE] = {"no lag", "a lag of 200, untold", "told", "a lag of 100", "a slower network",
                                        "a lag of 50", "hosting"};

static int step;
static bool live;      // The step heard an answer: its time counts from then
static double began;
static double pings;   // Its pings, added up
static double answers; // ...and what its answers took
static int count;

static int frame(void *user, const float seconds)
{
    (void)user;
    now += seconds;
    const bool heard = exchange();
    // A step's time starts at its first answer, and it checks 20 pings at
    // least: the page's made-up time can leap while the browser is busy (as
    // it starts, on a slow machine), and a step timed from before that would
    // be over with nothing measured.
    if (!live) {
        if (!heard) return PURR_KEEP_RUNNING;
        live = true;
        began = now;
    }
    if (now - began < settle[step]) return PURR_KEEP_RUNNING;
    if (heard) {
        pings += ping_ms;
        answers += (double)answer_ms;
        count++;
    }
    if (now - began < settle[step] + WINDOW || count < 20) return PURR_KEEP_RUNNING;
    const double ping = pings / count;
    printf("%s: a ping of %.1f ms, answers read after %.1f\n", names[step], ping, answers / count);

    switch (step) {
    case REST:
        check(near(ping, NETWORK), "a ping is the network's round trip");
        check(answers / count > ping, "which an answer takes longer than: it waits for a frame to read it");
        check(held(0), "with no lag, nothing's held back");
        page_set("Purr.lag", 200);
        break;
    case UNTOLD:
        check(near(ping, NETWORK + 200), "a host that doesn't say its ping gets the lag on top of it");
        check(purr_web_eval("Purr.minLag === undefined"), "and its page knows no least lag");
        told = true;
        break;
    case TOLD:
        check(near(ping, 200), "told the ping, the page makes it the lag: there and back, the network's time in it");
        check(held((200 - NETWORK) / 2), "half of what it adds is on the way there");
        check(purr_web_eval("Purr.minLag === undefined"), "pings with something added don't say the least a lag can be");
        page_set("Purr.lag", 100);
        break;
    case CHANGED:
        check(near(ping, 100), "the page can change it as the game runs");
        page_set("net.real", SLOWER);
        break;
    case SLOWED:
        check(near(ping, 100), "a network that got slower leaves less to add");
        page_set("Purr.lag", 50);
        break;
    case SHORT:
        check(near(ping, SLOWER), "a lag shorter than the ping adds nothing");
        check(held(0), "and holds nothing back");
        check(least(SLOWER), "with nothing added, the page says the least a lag can be: the ping");
        // The same page hosts a room, still told to lag: the other end is the player who joined
        network.close(network.self);
        page_set("net.real", NETWORK);
        page_set("Purr.lag", 200);
        if (!purr_platform_room_host(NULL, &network)) {
            printf("FAIL: no room to host\n");
            return 1;
        }
        other = (purr_address){.kind = PURR_ADDRESS_ROOM, .host = 0, .port = 1};
        hosting = true;
        break;
    default:
        check(near(ping, NETWORK), "a page that hosts adds nothing: its machine runs the server");
        check(held(0), "and holds nothing back");
        check(purr_web_eval("Purr.minLag === undefined"), "nor has a least lag");
        break;
    }
    step++;
    live = false;
    pings = answers = 0.0;
    count = 0;
    if (step == DONE) return failures == 0 ? 0 : 1;
    return PURR_KEEP_RUNNING;
}

int main(void)
{
    purr_platform_open_headless(&(purr_headless_desc){.width = 64, .height = 64});
    stand_in_for_the_browser();
    page_set("net.real", NETWORK);
    if (!purr_platform_room_join("K7QF2M", &network, &other)) {
        printf("FAIL: no room to join\n");
        return 1;
    }
    purr_platform_run(frame, NULL);
}
