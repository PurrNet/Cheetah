// One process per player. Only the local port and a ticket on stdin are used.
#if !defined(_WIN32) && !defined(__APPLE__)
#define _DEFAULT_SOURCE
#endif

#include "local_peer.h"
#include "transcript.h"
#include "../../src/rtc/rtc.h"

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static void nap(void) { Sleep(2); }
#else
#include <time.h>
static void nap(void) { nanosleep(&(struct timespec){0, 2000000}, NULL); }
#endif

static bool send_binary(void *context, const void *data, size_t size)
{
    rtc_ws *ws = context;
    const size_t queued = ws->out_size;
    rtc_ws_send_binary(ws, data, size);
    return ws->out_size > queued;
}

static cr_state play(peer *p, rtc_ws *ws, const char *url, const char *ticket, double deadline)
{
    if (!rtc_ws_open(ws, url, rtc_now())) return CR_FAILED;
    bool sent = false;
    while (rtc_now() < deadline) {
        rtc_ws_update(ws, rtc_now());
        if (ws->state == RTC_WS_CLOSED) return CR_FAILED;
        if (!sent && ws->state == RTC_WS_OPEN) {
            if (!send_binary(ws, ticket, strlen(ticket))) return CR_FAILED;
            sent = true;
        }
        uint8_t bytes[1 + CR_RECORD_BYTES];
        size_t size;
        while (rtc_ws_next_binary(ws, bytes, sizeof bytes, &size)) {
            if (!sent) return CR_FAILED;
            const cr_state state = cr_peer_receive(p, bytes, (uint32_t)size, rtc_now());
            if (state != CR_PLAYING) return state;
        }
        if (!cr_peer_poll(p, rtc_now())) return CR_FAILED;
        if (ws->out_size) rtc_ws_update(ws, rtc_now());
        nap();
    }
    return CR_FAILED;
}

int cr_local_peer(uint32_t port, uint32_t slot, uint32_t players, uint32_t seed,
                  bool reconnect, bool impair, bool predict, bool adaptive, cr_script script)
{
    if (!port || port > UINT16_MAX) return 2;
    char ticket[2048], url[40];
    if (!fgets(ticket, sizeof ticket, stdin)) return 2;
    const size_t n = strcspn(ticket, "\r\n");
    if (!n || n == sizeof ticket - 1u) return 2;
    ticket[n] = '\0';
#if defined(__ANDROID__)
    // The test supervisor only starts this peer on the Android emulator.
    // Its built-in alias reaches host loopback without an adb reverse rule.
    snprintf(url, sizeof url, "ws://10.0.2.2:%u/", port);
#else
    snprintf(url, sizeof url, "ws://127.0.0.1:%u/", port);
#endif
    rtc_ws ws = {0};
    peer *p = cr_peer_open(slot, players, seed, reconnect, impair, predict, adaptive, script,
                           (uint32_t)n, send_binary, &ws);
    if (!p) return 2;
    const double deadline = rtc_now() + 25;
    cr_state state;
    do {
        state = play(p, &ws, url, ticket, deadline);
        if (state != CR_FAILED) {
            // Flush the last report before releasing the connection.
            rtc_ws_finish(&ws, rtc_now());
            const double until = rtc_now() + 0.25;
            while (ws.state == RTC_WS_CLOSING && rtc_now() < until) {
                rtc_ws_update(&ws, rtc_now());
                if (ws.state == RTC_WS_CLOSING) nap();
            }
            if (ws.out_size) state = CR_FAILED;
        }
        rtc_ws_close(&ws);
        if (state == CR_DEPARTED) {
            const double resume = rtc_now() + 1;
            while (rtc_now() < resume && rtc_now() < deadline) nap();
        }
    } while (state == CR_DEPARTED);
    char result[2048];
    const bool ok = (state == CR_FINISHED && cr_peer_result(p, result, sizeof result) > 0) ||
                    (state == CR_LEFT && cr_peer_departure(p, result, sizeof result) > 0);
    if (ok) puts(result);
    cr_peer_close(p, !ok);
    return ok ? 0 : 1;
}
