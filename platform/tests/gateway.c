// The WebRTC gateway of PurrLay's relay, for tests on one machine (purrlay_local.mjs): it answers players' offers with
// our own WebRTC (src/rtc), and takes what each says to the relay, on a WebSocket of that player's, and back.
//
//   purr_platform_gateway <ws://127.0.0.1:port>
//
// At `/gateway` the relay sends it {"id", "sdp"}, a player's offer, and hears {"id", "signal"} for the answer and each of
// its candidates, then {"id", "done"}. At `/webrtc` it's a player: each message there and back is a binary one, the kind of
// delivery of the channel it's on (4 for `purr-4`) before it. A channel that closes ends the player's connection, and the
// relay's closing it ends the player's, behind what was said before. With GATEWAY_LOSS=0.05, one in 20 datagrams is lost,
// each way.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rtc/rtc.h"

#define SESSIONS_MOST 64
#define MESSAGE_MOST 65536u

static const rtc_channel channels[] = {{"purr-0", false, true}, {"purr-1", false, false}, {"purr-2", true, true}, {"purr-4", false, false}};

typedef struct session {
    rtc_peer *peer; // NULL for none
    rtc_ws ws;
    bool there; // The WebSocket
    bool leaving;
} session;

static session sessions[SESSIONS_MOST];
static char relay[128];
static double loss;

static bool lost(const char kind)
{
    return (kind == '1' || kind == '4') && (double)rand() / ((double)RAND_MAX + 1.0) < loss;
}

static void hear(void *user, const int channel, const void *data, const size_t size)
{
    session *s = user;
    static uint8_t message[MESSAGE_MOST];
    const char kind = s->peer->sctp.channels[channel].label[5];
    if (size + 1u > sizeof message || lost(kind)) return;
    message[0] = (uint8_t)(kind - '0');
    memcpy(message + 1, data, size);
    if (s->there) rtc_ws_send_binary(&s->ws, message, size + 1u);
}

static void say(session *s, const uint8_t *message, const size_t size)
{
    for (int i = 0; i < 4; i++) {
        const char kind = s->peer->sctp.channels[i].label[5];
        if (kind - '0' == message[0] && !lost(kind)) rtc_peer_send(s->peer, i, message + 1, size - 1u);
    }
}

static void answer(rtc_ws *control, const char *id, const char *sdp)
{
    session *s = NULL;
    for (int i = 0; i < SESSIONS_MOST && !s; i++) {
        if (!sessions[i].peer) s = &sessions[i];
    }
    static char text[16384], signal[8192];
    memset(s ? s : &sessions[0], 0, s ? sizeof *s : 0u);
    if (s) s->peer = rtc_peer_new(false, &(rtc_ice_config){0});
    if (s && s->peer) {
        char url[160];
        snprintf(url, sizeof url, "%s/webrtc", relay);
        s->there = rtc_ws_open(&s->ws, url, rtc_now()); // What the player says waits there until it's open
        s->peer->channels = channels;
        s->peer->channel_count = 4;
        s->peer->message = hear;
        s->peer->user = s;
        rtc_peer_description(s->peer, "offer", sdp);
        rtc_peer_update(s->peer, rtc_now()); // Its candidates
        while (rtc_peer_next_signal(s->peer, signal, sizeof signal)) {
            const int n = snprintf(text, sizeof text, "{\"id\":\"%s\",\"signal\":%s}", id, signal);
            rtc_ws_send(control, text, (size_t)n);
        }
    }
    const int n = snprintf(text, sizeof text, "{\"id\":\"%s\",\"done\":true}", id);
    rtc_ws_send(control, text, (size_t)n);
}

static void step(session *s, const double now)
{
    static uint8_t message[MESSAGE_MOST];
    size_t size = 0;
    rtc_peer_update(s->peer, now);
    if (s->there) {
        rtc_ws_update(&s->ws, now);
        while (rtc_ws_next_binary(&s->ws, message, sizeof message, &size)) {
            if (size > 1u) say(s, message, size);
        }
        if (s->ws.state == RTC_WS_CLOSED && !s->leaving) {
            s->leaving = true;
            if (s->peer->sctp_started) rtc_sctp_shutdown(&s->peer->sctp, now);
        }
    }
    if (s->peer->state != RTC_PEER_FAILED) return;
    if (s->there) rtc_ws_close(&s->ws);
    rtc_peer_free(s->peer);
    memset(s, 0, sizeof *s);
}

int main(const int count, char **arguments)
{
    if (count != 2) return printf("usage: purr_platform_gateway <ws://127.0.0.1:port>\n"), 1;
    snprintf(relay, sizeof relay, "%s", arguments[1]);
    loss = getenv("GATEWAY_LOSS") ? atof(getenv("GATEWAY_LOSS")) : 0.0;
    static rtc_ws control;
    char url[160];
    snprintf(url, sizeof url, "%s/gateway", relay);
    if (!rtc_ws_open(&control, url, rtc_now())) return printf("FAIL: no relay at %s\n", url), 1;
    for (;;) {
        const double now = rtc_now();
        static char asked[32768], sdp[16384];
        char id[16];
        rtc_ws_update(&control, now);
        while (rtc_ws_next(&control, asked, sizeof asked)) {
            const rtc_json m = rtc_json_of(asked, strlen(asked));
            if (rtc_json_string(rtc_json_get(m, "id"), id, sizeof id) && rtc_json_string(rtc_json_get(m, "sdp"), sdp, sizeof sdp))
                answer(&control, id, sdp);
        }
        if (control.state == RTC_WS_CLOSED) return 0; // The test is over
        for (int i = 0; i < SESSIONS_MOST; i++) {
            if (sessions[i].peer) step(&sessions[i], now);
        }
        rtc_nap();
    }
}
