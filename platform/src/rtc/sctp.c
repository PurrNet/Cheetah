// SCTP for a few WebRTC data channels, over DTLS (see rtc.h).
//
// The messages of a channel like UDP go unordered and are never sent again:
// once one is missing for a while, FORWARD-TSN tells the other side to stop
// waiting for it (RFC 3758). A reliable channel's, and every channel's open
// and ack (RFC 8832), are sent until they're acknowledged. Coming in, a DATA
// is passed on as soon as it's whole, messages that came in pieces put back
// together first, and one with a place in an order once those before it were.
//
// What can't be kept is not marked as received, so the other side sends it
// again, or gives up on it, as its channel has it.

#include "rtc.h"

#include <stdlib.h>
#include <string.h>

enum {
    DATA = 0,
    INIT = 1,
    INIT_ACK = 2,
    SACK = 3,
    HEARTBEAT = 4,
    HEARTBEAT_ACK = 5,
    ABORT = 6,
    SHUTDOWN = 7,
    SHUTDOWN_ACK = 8,
    COOKIE_ECHO = 10,
    COOKIE_ACK = 11,
    SHUTDOWN_COMPLETE = 14,
    RECONFIG = 130,
    FORWARD_TSN = 192,
};
enum { PPID_DCEP = 50, PPID_STRING = 51, PPID_BINARY = 53, PPID_STRING_EMPTY = 56, PPID_BINARY_EMPTY = 57 };
enum { DCEP_ACK = 2, DCEP_OPEN = 3 };
enum { CHANNEL_REXMIT = 1, CHANNEL_UNORDERED = 0x80 }; // A channel's type, in its open: resent so many times at most, 0 here
enum { FLAG_END = 1, FLAG_BEGIN = 2, FLAG_UNORDERED = 4 };

#define A_RWND (1u << 20)
#define STREAMS 1024u
#define CONNECT_TIMEOUT 20.0 // Seconds the association and the channel on it have to come up
#define GIVE_UP_AFTER 0.2 // Seconds before a message not acknowledged is given up on
#define RESEND_AFTER 0.25 // What's sent until it's acknowledged...
#define MISSED_MOST 3     // ...or once so many of their acknowledgements passed it by
#define HELD_MOST (1u << 20) // Bytes of messages held for one before them
#define SHUTDOWN_EVERY 0.1

// a comes after b, in 32-bit serial arithmetic
static bool after(const uint32_t a, const uint32_t b)
{
    return (int32_t)(a - b) > 0;
}

// ---------------------------------------------------------------------------
// Packets

typedef struct packet {
    uint8_t data[1400];
    size_t size;
    bool overflow;
} packet;

static void begin(const rtc_sctp *s, packet *p, const uint32_t tag)
{
    rtc_put16(p->data, s->port);
    rtc_put16(p->data + 2, s->their_port);
    rtc_put32(p->data + 4, tag);
    rtc_put32(p->data + 8, 0);
    p->size = 12;
    p->overflow = false;
}

static void chunk(packet *p, const uint8_t type, const uint8_t flags, const void *value, const size_t size)
{
    const size_t padded = (4 + size + 3) & ~(size_t)3;
    if (p->overflow || p->size + padded > sizeof p->data) {
        p->overflow = true;
        return;
    }
    uint8_t *c = p->data + p->size;
    c[0] = type;
    c[1] = flags;
    rtc_put16(c + 2, (uint32_t)(4 + size));
    if (size) memcpy(c + 4, value, size);
    memset(c + 4 + size, 0, padded - 4 - size);
    p->size += padded;
}

// The checksum is CRC32c, stored least significant byte first.
static void finish(rtc_sctp *s, packet *p)
{
    if (p->overflow) return;
    const uint32_t crc = rtc_crc32c(p->data, p->size);
    p->data[8] = (uint8_t)crc;
    p->data[9] = (uint8_t)(crc >> 8);
    p->data[10] = (uint8_t)(crc >> 16);
    p->data[11] = (uint8_t)(crc >> 24);
    s->send(s->user, p->data, p->size);
}

static void send_chunk(rtc_sctp *s, const uint8_t type, const uint8_t flags, const void *value, const size_t size)
{
    packet p;
    begin(s, &p, type == INIT ? 0 : s->their_tag);
    chunk(&p, type, flags, value, size);
    finish(s, &p);
}

// INIT and INIT ACK: our tag, window, streams and first TSN, then what we
// support: FORWARD-TSN and stream resets. INIT ACK adds the cookie.
static void send_init(rtc_sctp *s, const uint8_t type, const uint8_t *cookie, const size_t cookie_size)
{
    uint8_t v[128];
    rtc_put32(v, s->my_tag);
    rtc_put32(v + 4, A_RWND);
    rtc_put16(v + 8, STREAMS);
    rtc_put16(v + 10, STREAMS);
    rtc_put32(v + 12, s->my_initial_tsn);
    size_t n = 16;
    static const uint8_t extensions[] = {0x80, 0x08, 0x00, 0x06, FORWARD_TSN, RECONFIG, 0, 0};
    memcpy(v + n, extensions, sizeof extensions);
    n += sizeof extensions;
    static const uint8_t forward_tsn[] = {0xc0, 0x00, 0x00, 0x04};
    memcpy(v + n, forward_tsn, sizeof forward_tsn);
    n += sizeof forward_tsn;
    if (cookie) {
        rtc_put16(v + n, 7); // State Cookie
        rtc_put16(v + n + 2, (uint32_t)(4 + cookie_size));
        memcpy(v + n + 4, cookie, cookie_size);
        n += (4 + cookie_size + 3) & ~(size_t)3;
    }
    send_chunk(s, type, 0, v, n);
}

// ---------------------------------------------------------------------------
// Receiving

static bool has(const rtc_sctp *s, const uint32_t tsn)
{
    return s->received[(tsn % RTC_SCTP_WINDOW) / 8] >> (tsn % 8) & 1u;
}

static void mark(rtc_sctp *s, const uint32_t tsn, const bool on)
{
    uint8_t *byte = &s->received[(tsn % RTC_SCTP_WINDOW) / 8];
    const uint8_t bit = (uint8_t)(1u << (tsn % 8));
    *byte = on ? (uint8_t)(*byte | bit) : (uint8_t)(*byte & ~bit);
}

// Past every TSN that has come, clearing their bits for the ones after.
static void advance(rtc_sctp *s)
{
    while (has(s, s->cumulative + 1)) {
        mark(s, s->cumulative + 1, false);
        s->cumulative++;
    }
    for (int i = 0; i < RTC_SCTP_FRAGMENTS; i++) {
        if (s->fragments[i].used && !after(s->fragments[i].tsn, s->cumulative) && has(s, s->fragments[i].tsn)) {
            s->fragments[i].used = false;
        }
    }
}

static void send_dcep(rtc_sctp *s, int channel, const uint8_t *message, size_t size, double now);

static int channel_of(const rtc_sctp *s, const uint16_t stream)
{
    for (int i = 0; i < s->channel_count; i++) {
        if (s->channels[i].stream == stream) return i;
    }
    return -1;
}

static void look_at_channels(rtc_sctp *s)
{
    bool all = s->channel_count > 0 && s->channel_count == s->channels_wanted;
    for (int i = 0; i < s->channel_count; i++) all = all && s->channels[i].open;
    s->channel = all;
    s->connected = s->connected || all;
}

// Their channel: ours too now, acknowledged on its stream. One more than fit is left unanswered.
static void accept_channel(rtc_sctp *s, const uint16_t stream, const uint8_t *open, const size_t size, const double now)
{
    if (size < 12 || channel_of(s, stream) >= 0 || s->channel_count == s->channels_wanted) return;
    rtc_sctp_channel *c = &s->channels[s->channel_count];
    memset(c, 0, sizeof *c);
    c->stream = stream;
    c->ordered = !(open[1] & CHANNEL_UNORDERED);
    c->reliable = !(open[1] & ~(uint32_t)CHANNEL_UNORDERED);
    const size_t label = rtc_get16(open + 8);
    if (label < sizeof c->label && 12 + label <= size) memcpy(c->label, open + 12, label);
    c->open = true;
    s->channel_count++;
    look_at_channels(s);
    static const uint8_t ack = DCEP_ACK;
    send_dcep(s, s->channel_count - 1, &ack, 1, now);
}

static void deliver(rtc_sctp *s, const uint16_t stream, const uint32_t ppid, const uint8_t *data, const size_t size,
                    const double now)
{
    const int channel = channel_of(s, stream);
    if (ppid == PPID_DCEP && size >= 1) {
        rtc_debug("sctp: their channel message %u on stream %u", (unsigned)data[0], (unsigned)stream);
        if (data[0] == DCEP_OPEN) {
            accept_channel(s, stream, data, size, now);
        } else if (data[0] == DCEP_ACK && s->opening && channel >= 0) {
            s->channels[channel].open = true;
            look_at_channels(s);
        }
        return;
    }
    if (channel < 0 || !s->channels[channel].open) return;
    if (ppid == PPID_BINARY || ppid == PPID_STRING) {
        if (!s->messages_in++) rtc_debug("sctp: their first message (%u bytes)", (unsigned)size);
        s->message(s->user, channel, data, size);
    }
}

// The number the next message with a place in stream `stream`'s order has
static uint16_t *next_ssn(rtc_sctp *s, const uint16_t stream)
{
    const int channel = channel_of(s, stream);
    return channel < 0 ? NULL : &s->channels[channel].ssn_in;
}

// A whole message, in its turn: at once where its channel has no order (or it's the stream's next), and otherwise once
// those before it came. Those of a stream whose open hasn't come wait for that, which is its first.
static void in_turn(rtc_sctp *s, const uint8_t flags, const uint16_t stream, const uint16_t ssn, const uint32_t ppid,
                    const uint8_t *data, const size_t size, const double now)
{
    if (flags & FLAG_UNORDERED) {
        deliver(s, stream, ppid, data, size, now);
        return;
    }
    const uint16_t *next = next_ssn(s, stream);
    if (ssn != (next ? *next : 0)) {
        rtc_sctp_held *h = malloc(sizeof *h + size);
        if (!h) { // Theirs to us is gone, and they think we have it
            s->state = RTC_SCTP_FAILED;
            return;
        }
        *h = (rtc_sctp_held){.next = s->held, .stream = stream, .ssn = ssn, .ppid = ppid, .size = size};
        if (size) memcpy(h->data, data, size);
        s->held = h;
        s->held_bytes += size;
        return;
    }
    deliver(s, stream, ppid, data, size, now);
    for (uint16_t *turn = next_ssn(s, stream); turn;) {
        ++*turn;
        rtc_sctp_held **at = &s->held;
        while (*at && ((*at)->stream != stream || (*at)->ssn != *turn)) at = &(*at)->next;
        rtc_sctp_held *h = *at;
        if (!h) return;
        *at = h->next;
        s->held_bytes -= h->size;
        deliver(s, stream, h->ppid, h->data, h->size, now);
        free(h);
    }
}

static void let_go_of_held(rtc_sctp *s)
{
    while (s->held) {
        rtc_sctp_held *h = s->held;
        s->held = h->next;
        free(h);
    }
    s->held_bytes = 0;
}


static int fragment_at(const rtc_sctp *s, const uint32_t tsn)
{
    for (int i = 0; i < RTC_SCTP_FRAGMENTS; i++) {
        if (s->fragments[i].used && s->fragments[i].tsn == tsn) return i;
    }
    return -1;
}

// A piece of a message: kept until the pieces from BEGIN to END, TSN by TSN, are all here. False where there's no room
// to keep it.
static bool fragment(rtc_sctp *s, const uint32_t tsn, const uint8_t flags, const uint16_t stream, const uint16_t ssn,
                     const uint32_t ppid, const uint8_t *data, const size_t size, const double now)
{
    if (size > sizeof s->fragments[0].data) return false;
    int before[RTC_SCTP_FRAGMENTS], behind[RTC_SCTP_FRAGMENTS]; // The pieces next to this one, from it outwards
    int before_count = 0, behind_count = 0;
    bool whole = true;
    for (uint8_t at = flags; !(at & FLAG_BEGIN) && whole;) {
        const int i = before_count < RTC_SCTP_FRAGMENTS ? fragment_at(s, tsn - 1u - (uint32_t)before_count) : -1;
        whole = i >= 0;
        if (!whole) break;
        before[before_count++] = i;
        at = s->fragments[i].flags;
    }
    for (uint8_t at = flags; !(at & FLAG_END) && whole;) {
        const int i = behind_count < RTC_SCTP_FRAGMENTS ? fragment_at(s, tsn + 1u + (uint32_t)behind_count) : -1;
        whole = i >= 0;
        if (!whole) break;
        behind[behind_count++] = i;
        at = s->fragments[i].flags;
    }
    if (!whole) {
        for (int i = 0; i < RTC_SCTP_FRAGMENTS; i++) {
            if (s->fragments[i].used) continue;
            s->fragments[i].used = true;
            s->fragments[i].tsn = tsn;
            s->fragments[i].flags = flags;
            s->fragments[i].size = size;
            memcpy(s->fragments[i].data, data, size);
            return true;
        }
        return false;
    }
    uint8_t message[(RTC_SCTP_FRAGMENTS + 1) * sizeof s->fragments[0].data];
    size_t at = 0;
    for (int i = before_count - 1; i >= 0; i--) {
        memcpy(message + at, s->fragments[before[i]].data, s->fragments[before[i]].size);
        at += s->fragments[before[i]].size;
        s->fragments[before[i]].used = false;
    }
    memcpy(message + at, data, size);
    at += size;
    for (int i = 0; i < behind_count; i++) {
        memcpy(message + at, s->fragments[behind[i]].data, s->fragments[behind[i]].size);
        at += s->fragments[behind[i]].size;
        s->fragments[behind[i]].used = false;
    }
    in_turn(s, flags, stream, ssn, ppid, message, at, now);
    return true;
}

static void on_data(rtc_sctp *s, const uint8_t flags, const uint8_t *v, const size_t size, const double now)
{
    if (size < 12) return;
    const uint32_t tsn = rtc_get32(v);
    const uint16_t stream = rtc_get16(v + 4);
    const uint16_t ssn = rtc_get16(v + 6);
    const uint32_t ppid = rtc_get32(v + 8);
    if (!s->unacknowledged) s->first_unacknowledged = now;
    s->unacknowledged++;
    if (!after(tsn, s->cumulative) || tsn - s->cumulative > RTC_SCTP_WINDOW || has(s, tsn)) { // Seen, or too far
        if (ppid == PPID_DCEP) {
            rtc_debug("sctp: a channel message of theirs passed by, as %u: we're at %u", (unsigned)tsn,
                      (unsigned)s->cumulative);
        }
        return;
    }
    // Not kept, and so not said to have come: a message of a channel that isn't open yet here, and one with no room to
    // wait for its turn in. (Chrome acknowledges the open of a channel with no order in no order, RFC 8832 or not.)
    const int channel = channel_of(s, stream);
    const bool open = ppid == PPID_DCEP || (channel >= 0 && s->channels[channel].open);
    if (flags & FLAG_UNORDERED ? !open : s->held_bytes + size > HELD_MOST && tsn != s->cumulative + 1) return;
    if ((flags & (FLAG_BEGIN | FLAG_END)) == (FLAG_BEGIN | FLAG_END)) {
        mark(s, tsn, true);
        in_turn(s, flags, stream, ssn, ppid, v + 12, size - 12, now);
    } else if (fragment(s, tsn, flags, stream, ssn, ppid, v + 12, size - 12, now)) {
        mark(s, tsn, true);
    }
    advance(s);
}

static void send_sack(rtc_sctp *s)
{
    uint8_t v[12 + 4 * 32];
    rtc_put32(v, s->cumulative);
    rtc_put32(v + 4, A_RWND);
    int blocks = 0;
    uint32_t offset = 2;
    while (offset <= RTC_SCTP_WINDOW && blocks < 32) {
        if (!has(s, s->cumulative + offset)) {
            offset++;
            continue;
        }
        const uint32_t start = offset;
        while (offset <= RTC_SCTP_WINDOW && has(s, s->cumulative + offset)) offset++;
        rtc_put16(v + 12 + 4 * blocks, start);
        rtc_put16(v + 14 + 4 * blocks, offset - 1);
        blocks++;
    }
    rtc_put16(v + 8, (uint32_t)blocks);
    rtc_put16(v + 10, 0);
    send_chunk(s, SACK, 0, v, 12 + 4 * (size_t)blocks);
    s->unacknowledged = 0;
}

static void on_sack(rtc_sctp *s, const uint8_t *v, const size_t size)
{
    if (size < 12) return;
    const uint32_t cumulative = rtc_get32(v);
    const uint32_t blocks = rtc_get16(v + 8);
    if (after(cumulative, s->their_cumulative)) s->their_cumulative = cumulative;
    int newest = 0;
    for (int i = 0; i < s->sent_count; i++) {
        const uint32_t tsn = s->sent[i].tsn;
        bool acked = !after(tsn, cumulative);
        for (uint32_t b = 0; b < blocks && 16 + 4 * b <= size && !acked; b++) {
            const uint32_t start = cumulative + rtc_get16(v + 12 + 4 * b);
            const uint32_t end = cumulative + rtc_get16(v + 14 + 4 * b);
            acked = !after(start, tsn) && !after(tsn, end);
        }
        if (acked) {
            s->sent[i].acked = true;
            newest = i;
        }
    }
    for (int i = 0; i < newest; i++) { // Passed by: later ones came
        if (!s->sent[i].acked && s->sent[i].missed < UINT8_MAX) s->sent[i].missed++;
    }
}

static void on_forward_tsn(rtc_sctp *s, const uint8_t *v, const size_t size)
{
    if (size < 4) return;
    const uint32_t to = rtc_get32(v);
    while (after(to, s->cumulative)) {
        mark(s, s->cumulative + 1, false);
        s->cumulative++;
    }
    for (int i = 0; i < RTC_SCTP_FRAGMENTS; i++) {
        if (s->fragments[i].used && !after(s->fragments[i].tsn, s->cumulative)) s->fragments[i].used = false;
    }
    advance(s);
    s->unacknowledged++;
}

// Stream resets (RFC 6525): each outgoing reset they ask for is done. A reset
// of a channel's stream closes it, and with it the whole: neither side has a use for some of them.
static void on_reconfig(rtc_sctp *s, const uint8_t *v, const size_t size)
{
    size_t at = 0;
    while (at + 4 <= size) {
        const uint16_t type = rtc_get16(v + at);
        const size_t length = rtc_get16(v + at + 2);
        if (length < 4 || at + length > size) return;
        if (type == 13 && length >= 16) { // Outgoing SSN Reset Request
            for (size_t i = 16; i + 2 <= length; i += 2) {
                if (channel_of(s, rtc_get16(v + at + i)) >= 0) s->channel = false;
            }
            if (length == 16) s->channel = false; // Every stream
            uint8_t response[12];
            rtc_put16(response, 16); // Re-configuration Response
            rtc_put16(response + 2, 12);
            memcpy(response + 4, v + at + 4, 4); // Its request's number
            rtc_put32(response + 8, 1);          // Done
            send_chunk(s, RECONFIG, 0, response, sizeof response);
        }
        at += (length + 3) & ~(size_t)3;
    }
}

static void opened(rtc_sctp *s, const double now)
{
    if (s->state == RTC_SCTP_OPEN) return;
    s->state = RTC_SCTP_OPEN;
    for (int i = 0; s->opening && i < s->channel_count; i++) {
        // DATA_CHANNEL_OPEN: its type, a priority of 0, how often it's sent again (0), and its label's size, no
        // protocol's, and the label
        const rtc_sctp_channel *c = &s->channels[i];
        const size_t label = strlen(c->label);
        uint8_t open[12 + sizeof c->label] = {DCEP_OPEN, (uint8_t)((c->ordered ? 0 : CHANNEL_UNORDERED) | (c->reliable ? 0 : CHANNEL_REXMIT))};
        rtc_put16(open + 8, (uint32_t)label);
        memcpy(open + 12, c->label, label);
        send_dcep(s, i, open, 12 + label, now);
    }
}

void rtc_sctp_receive(rtc_sctp *s, const uint8_t *packet_data, const size_t size, const double now)
{
    if (size < 16 || s->state == RTC_SCTP_FAILED) return;
    uint8_t p[1500];
    if (size > sizeof p) return;
    memcpy(p, packet_data, size);
    const uint32_t checksum = (uint32_t)p[8] | (uint32_t)p[9] << 8 | (uint32_t)p[10] << 16 | (uint32_t)p[11] << 24;
    memset(p + 8, 0, 4);
    if (rtc_crc32c(p, size) != checksum) return;
    const uint32_t tag = rtc_get32(p + 4);

    size_t at = 12;
    while (at + 4 <= size) {
        const uint8_t type = p[at];
        const uint8_t flags = p[at + 1];
        const size_t length = rtc_get16(p + at + 2);
        if (length < 4 || at + length > size) return;
        const uint8_t *v = p + at + 4;
        const size_t n = length - 4;
        at += (length + 3) & ~(size_t)3;

        if (type != DATA && type != SACK) rtc_debug("sctp: their chunk %u (%u bytes)", (unsigned)type, (unsigned)length);
        if (type == INIT) {
            if (tag != 0 || n < 16) return;
            s->their_tag = rtc_get32(v);
            s->cumulative = rtc_get32(v + 12) - 1;
            memset(s->received, 0, sizeof s->received);
            uint8_t cookie[16];
            rtc_put32(cookie, s->my_tag);
            rtc_put32(cookie + 4, s->their_tag);
            memset(cookie + 8, 0x70, 8);
            send_init(s, INIT_ACK, cookie, sizeof cookie);
            if (s->state == RTC_SCTP_CLOSED) s->state = RTC_SCTP_CONNECTING;
            return; // INIT is alone in its packet
        }
        if (tag != s->my_tag) {
            rtc_debug("sctp: a packet for tag %08x, not ours (%08x)", (unsigned)tag, (unsigned)s->my_tag);
            return;
        }
        switch (type) {
        case INIT_ACK:
            if (s->state == RTC_SCTP_CONNECTING && n >= 16) {
                s->their_tag = rtc_get32(v);
                s->cumulative = rtc_get32(v + 12) - 1;
                memset(s->received, 0, sizeof s->received);
                for (size_t q = 16; q + 4 <= n;) {
                    const uint16_t param = rtc_get16(v + q);
                    const size_t param_size = rtc_get16(v + q + 2);
                    if (param_size < 4 || q + param_size > n) break;
                    if (param == 7 && param_size - 4 <= sizeof s->cookie) {
                        s->cookie_size = param_size - 4;
                        memcpy(s->cookie, v + q + 4, s->cookie_size);
                    }
                    q += (param_size + 3) & ~(size_t)3;
                }
                if (s->cookie_size) {
                    send_chunk(s, COOKIE_ECHO, 0, s->cookie, s->cookie_size);
                    s->init_sent = now;
                }
            }
            break;
        case COOKIE_ECHO:
            send_chunk(s, COOKIE_ACK, 0, NULL, 0);
            opened(s, now);
            break;
        case COOKIE_ACK: opened(s, now); break;
        case DATA:
            if (s->state == RTC_SCTP_OPEN) on_data(s, flags, v, n, now);
            break;
        case SACK: on_sack(s, v, n); break;
        case HEARTBEAT: send_chunk(s, HEARTBEAT_ACK, 0, v, n); break;
        case ABORT: s->state = RTC_SCTP_FAILED; return;
        case SHUTDOWN:
            send_chunk(s, SHUTDOWN_ACK, 0, NULL, 0);
            s->state = RTC_SCTP_CLOSED;
            s->channel = false;
            return;
        case SHUTDOWN_ACK: // Theirs to our own
            send_chunk(s, SHUTDOWN_COMPLETE, 0, NULL, 0);
            s->state = RTC_SCTP_CLOSED;
            s->channel = false;
            return;
        case FORWARD_TSN: on_forward_tsn(s, v, n); break;
        case RECONFIG: on_reconfig(s, v, n); break;
        default: break; // Unknown chunks are skipped
        }
    }
}

// ---------------------------------------------------------------------------
// Sending

static void forget(rtc_sctp *s, const int at)
{
    free(s->sent[at].chunk);
    memmove(&s->sent[at], &s->sent[at + 1], sizeof s->sent[0] * (size_t)(s->sent_count - at - 1));
    s->sent_count--;
}

// `value`: the DATA's, to send again until it's acknowledged; NULL for one that isn't
static void remember(rtc_sctp *s, const uint32_t tsn, const uint8_t flags, const uint8_t *value, const size_t size,
                     const double now)
{
    if (s->sent_count == RTC_SCTP_SENT) {
        // Full: forget the oldest one that isn't sent until acknowledged
        int oldest = 0;
        while (oldest < s->sent_count && s->sent[oldest].chunk && !s->sent[oldest].acked) oldest++;
        if (oldest == s->sent_count) {
            rtc_debug("sctp: nothing of ours is acknowledged");
            s->state = RTC_SCTP_FAILED;
            return;
        }
        forget(s, oldest);
    }
    uint8_t *kept = value ? malloc(size) : NULL;
    if (value && !kept) { // It would never be sent again
        s->state = RTC_SCTP_FAILED;
        return;
    }
    if (kept) memcpy(kept, value, size);
    memset(&s->sent[s->sent_count], 0, sizeof s->sent[0]);
    s->sent[s->sent_count].tsn = tsn;
    s->sent[s->sent_count].sent = now;
    s->sent[s->sent_count].flags = flags;
    s->sent[s->sent_count].chunk = kept;
    s->sent[s->sent_count].size = size;
    s->sent_count++;
}

// A message, on its way: DATA of its TSN, stream, place in the stream's order, protocol and what it says
static void send_data(rtc_sctp *s, const int channel, const uint32_t ppid, const bool ordered, const bool reliable,
                      const void *message, const size_t size, const double now)
{
    uint8_t v[12 + RTC_MESSAGE_MOST];
    rtc_sctp_channel *c = &s->channels[channel];
    const uint32_t tsn = s->next_tsn++;
    rtc_put32(v, tsn);
    rtc_put16(v + 4, c->stream);
    rtc_put16(v + 6, ordered ? c->ssn_out++ : 0u);
    rtc_put32(v + 8, ppid);
    memcpy(v + 12, message, size);
    const uint8_t flags = FLAG_BEGIN | FLAG_END | (ordered ? 0 : FLAG_UNORDERED);
    send_chunk(s, DATA, flags, v, 12 + size);
    remember(s, tsn, flags, reliable ? v : NULL, 12 + size, now);
}

// A channel's open and ack: ordered, and sent until acknowledged, whatever its own messages are.
static void send_dcep(rtc_sctp *s, const int channel, const uint8_t *message, const size_t size, const double now)
{
    send_data(s, channel, PPID_DCEP, true, true, message, size, now);
}

void rtc_sctp_send(rtc_sctp *s, const int channel, const void *data, const size_t size, const double now)
{
    if (s->state != RTC_SCTP_OPEN || !s->channel || channel >= s->channel_count || size == 0 || size > RTC_MESSAGE_MOST) return;
    if (!s->messages_out++) rtc_debug("sctp: our first message (%u bytes)", (unsigned)size);
    const rtc_sctp_channel *c = &s->channels[channel];
    send_data(s, channel, PPID_BINARY, c->ordered, c->reliable, data, size, now);
}

void rtc_sctp_open(rtc_sctp *s, const uint16_t stream, const double now)
{
    s->opening = true;
    s->channel_count = s->channels_wanted;
    for (int i = 0; i < s->channel_count; i++) s->channels[i].stream = (uint16_t)(stream + 2 * i);
    if (s->state == RTC_SCTP_OPEN) {
        s->state = RTC_SCTP_CONNECTING; // So opened() sends the opens
        opened(s, now);
    }
}

void rtc_sctp_shutdown(rtc_sctp *s, const double now)
{
    if (s->leaving) return;
    s->leaving = true;
    s->shutdown_sent = now - SHUTDOWN_EVERY; // Due at once
    rtc_sctp_update(s, now);
}

void rtc_sctp_free(rtc_sctp *s)
{
    while (s->sent_count) forget(s, s->sent_count - 1);
    let_go_of_held(s);
    s->state = RTC_SCTP_CLOSED;
}

void rtc_sctp_start(rtc_sctp *s, const bool initiator, const uint16_t their_port, const rtc_channel *channels,
                    const int count, const rtc_send_fn send, const rtc_message_fn message, void *user, const double now)
{
    memset(s, 0, sizeof *s);
    s->channels_wanted = count;
    for (int i = 0; i < count; i++) {
        memcpy(s->channels[i].label, channels[i].label, strlen(channels[i].label) + 1);
        s->channels[i].ordered = channels[i].ordered;
        s->channels[i].reliable = channels[i].reliable;
    }
    s->initiator = initiator;
    s->send = send;
    s->message = message;
    s->user = user;
    s->port = 5000;
    s->their_port = their_port ? their_port : 5000;
    s->started = now;
    s->state = RTC_SCTP_CONNECTING;
    rtc_random(&s->my_tag, sizeof s->my_tag);
    if (!s->my_tag) s->my_tag = 1;
    rtc_random(&s->my_initial_tsn, sizeof s->my_initial_tsn);
    s->next_tsn = s->my_initial_tsn;
    s->their_cumulative = s->my_initial_tsn - 1;
    s->forward = s->their_cumulative;
    s->init_sent = now - 10.0; // Due at once, for an initiator
}

void rtc_sctp_update(rtc_sctp *s, const double now)
{
    if (s->state == RTC_SCTP_FAILED || s->state == RTC_SCTP_CLOSED) return;
    // Connecting covers the association and the channel on it. An association
    // that's up (ours is, from their COOKIE ECHO on) can leave one side waiting
    // for the open and the other for its acknowledgement with no end, so the
    // whole is timed.
    if (!s->connected && now - s->started > CONNECT_TIMEOUT) {
        rtc_debug("sctp: gave up connecting: %s",
                  s->state == RTC_SCTP_CONNECTING ? "no association"
                  : s->opening                    ? "a channel's open was never acknowledged"
                                                  : "they never opened every channel");
        s->state = RTC_SCTP_FAILED;
        return;
    }
    if (s->state == RTC_SCTP_CONNECTING) {
        // INIT (or our COOKIE ECHO) again. A side that waits for the other's
        // INIT sends its own after a second without one.
        const bool due = s->initiator || now - s->started > 1.0;
        if (due && now - s->init_sent >= 0.5 * (1 << (s->init_tries < 4 ? s->init_tries : 4))) {
            if (s->cookie_size) send_chunk(s, COOKIE_ECHO, 0, s->cookie, s->cookie_size);
            else send_init(s, INIT, NULL, 0);
            s->init_sent = now;
            s->init_tries++;
        }
        return;
    }

    if (s->unacknowledged && (s->unacknowledged >= 2 || now - s->first_unacknowledged >= 0.02)) send_sack(s);

    // What's sent until it's acknowledged, again
    bool owed = false;
    for (int i = 0; i < s->sent_count; i++) {
        if (!s->sent[i].chunk || s->sent[i].acked) continue;
        owed = true;
        const double since = now - s->sent[i].sent;
        if (since < RESEND_AFTER && (s->sent[i].missed < MISSED_MOST || s->sent[i].hurried)) continue;
        s->sent[i].hurried = since < RESEND_AFTER; // Once: those on their way pass it by too
        send_chunk(s, DATA, s->sent[i].flags, s->sent[i].chunk, s->sent[i].size);
        s->sent[i].sent = now;
        s->sent[i].missed = 0;
    }

    // Given up on: every TSN past theirs that was acknowledged, is old, or
    // was forgotten, up to the first that's still worth waiting for. What's
    // at or before that is forgotten (`sent` is in their order).
    uint32_t point = after(s->forward, s->their_cumulative) ? s->forward : s->their_cumulative;
    int past = 0;
    while (after(s->next_tsn, point + 1)) {
        while (past < s->sent_count && !after(s->sent[past].tsn, point)) past++;
        if (past < s->sent_count && s->sent[past].tsn == point + 1 && !s->sent[past].acked
            && (s->sent[past].chunk || now - s->sent[past].sent < GIVE_UP_AFTER)) {
            break;
        }
        point++;
    }
    int kept = 0;
    for (int i = 0; i < s->sent_count; i++) {
        if (after(s->sent[i].tsn, point)) s->sent[kept++] = s->sent[i];
        else free(s->sent[i].chunk);
    }
    s->sent_count = kept;

    // Leaving, behind what they have to have
    if (s->leaving && !owed && now - s->shutdown_sent >= SHUTDOWN_EVERY) {
        uint8_t v[4];
        rtc_put32(v, s->cumulative);
        send_chunk(s, SHUTDOWN, 0, v, sizeof v);
        s->shutdown_sent = now;
    }
    if (after(point, s->their_cumulative) && (after(point, s->forward) || now - s->forward_sent >= 0.2)) {
        uint8_t v[4];
        rtc_put32(v, point);
        send_chunk(s, FORWARD_TSN, 0, v, 4);
        s->forward = point;
        s->forward_sent = now;
    }
}
