// The client's side of LiteNetLib's protocol, as PurrNet's fork of it speaks (PurrLay's UDP V2): a connection over
// UDP with one reliable, ordered channel, whose bytes are a stream here, and messages beside it that may be lost. Written
// after LiteNetLib's LiteNetPeer.cs and ReliableChannel.cs and PurrNet's repairs in them, so both ends decide alike:
//
//   MIT License. Copyright (c) 2025 Ruslan Pyrch
//
//   Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
//   documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
//   rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to
//   permit persons to whom the Software is furnished to do so, subject to the following conditions: The above copyright
//   notice and this permission notice shall be included in all copies or substantial portions of the Software.
//
//   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
//   WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS
//   OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
//   OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
//
// A packet lost on the way costs no round trip where the path is known to lose some: beside the packets go repairs,
// each a sum of the last ones in GF(256), and a side missing k packets makes them from any k repairs. How many go
// depends on the loss the other side counts (the last byte of its acks); a path that loses nothing gets none.
//
// What is sent goes in packets of at most a thousand bytes, which every path takes, so this side looks for no longer
// ones; the server does, and is answered. Numbers on the wire are little-endian.

#include "rtc.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SEQUENCES 32768
#define RESENT 0x8000u // Of a data packet's number: it isn't the first time it goes
#define WINDOW_MOST 256
#define CHUNK 1000 // The most a message of the stream holds: PurrLay takes no longer one
#define HEADER 4
#define SENT_MOST (HEADER + CHUNK)
#define DATAGRAM_MOST 1432 // The longest its path discovery tries
#define MTU 1024
#define CONNECT_EVERY 300.0 // Everything here is in milliseconds
#define CONNECT_TRIES 4
#define SILENCE 10000.0
#define PING_EVERY 1000.0
#define PINGS 4
#define ACK_WAIT 15.0 // The longest an ack waits for something to go with
#define ACK_MANY 8 // As many packets to ack don't wait: the other side may have no room to send more
#define RELIABLE_ORDERED 2 // The channel: delivery's kind, of channel 0

#define REPAIR_HEADER (HEADER + 8 + 2 + 2)
#define REPAIR_COVERS 32
#define REPAIR_ROWS 32
#define SIZE_CLASSES 2
#define REPAIR_AFTER 5.0 // How old a packet is before a repair covers it: one sent with it would be lost with it

enum {
    UNRELIABLE = 0,
    CHANNELED = 1,
    RELIABLE_MERGED = 2,
    ACK = 3,
    PING = 4,
    PONG = 5,
    CONNECT_REQUEST = 6,
    CONNECT_ACCEPT = 7,
    DISCONNECT = 8,
    MTU_CHECK = 10,
    MTU_OK = 11,
    MERGED = 13,
    SHUTDOWN_OK = 14,
    PEER_NOT_FOUND = 15,
    INVALID_PROTOCOL = 16,
    REPAIR = 19,
};

typedef struct sent_packet {
    bool used, sent, lost;
    uint16_t size;
    double at;
    uint8_t data[SENT_MOST];
} sent_packet;

// A packet as a repair counts it: its size, then its bytes with no connection's number and no RESENT
typedef struct got_packet {
    int sequence; // -1 for none
    bool held;    // It came before one that's still missing
    uint8_t entry[2 + DATAGRAM_MOST];
} got_packet;

typedef struct repair_row {
    int pivot, length;
    uint8_t factors[WINDOW_MOST];
    uint8_t sum[2 + DATAGRAM_MOST];
} repair_row;

typedef struct repair_stream {
    double interval, last, credit;
    double ready; // When there was enough credit for a repair
} repair_stream;

struct rtc_lite {
    rtc_lite_bytes send, hear, loose;
    void *user;
    int state;
    double heard;
    uint64_t connection; // The time it began, with what it offers in its top bits
    uint8_t number;      // Which of the connections from this address it is, as the server counts
    int32_t peer;
    uint8_t request[HEADER + 48];
    size_t request_size;
    int tries;
    double tried;
    bool repairs;
    int window;

    // Round trips
    double rtt_sum, rtt, resend, rtt_reset, pinged;
    int rtt_count;
    uint16_t ping, heard_ping;
    uint16_t ping_numbers[PINGS];
    double ping_times[PINGS];

    // What goes out: the stream's bytes not in a packet yet, then packets until they're acked
    uint8_t *queue;
    size_t queue_from, queue_size, queue_room;
    sent_packet pending[WINDOW_MOST];
    int next, first; // The next number to send and the oldest not acked
    double probed;
    uint8_t merged[MTU + 64];
    size_t merged_size;
    int merged_count;

    // What comes in
    got_packet got[WINDOW_MOST];
    int expects, acks_from; // The next to be heard, and where the acks' window begins
    bool must_ack, ack_now;
    int to_ack; // Packets since the last ack
    double ack_due;
    uint8_t acks[HEADER + (WINDOW_MOST - 1) / 8 + 2];
    size_t acks_size;

    // Loss, as the other side counts it, and the repairs for it
    double fast_loss, slow_loss, typical_size, last_original, pass_interval;
    int loss_samples, originals[SIZE_CLASSES], repairs_this_pass;
    uint8_t loss_heard;
    uint16_t repair_seed;
    repair_stream streams[SIZE_CLASSES];
    repair_row rows[REPAIR_ROWS + 1]; // One more, for the one being worked out
    repair_row *order[REPAIR_ROWS + 1];
    int row_count;
    bool recovering;
};

static void write16(uint8_t *p, const uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static uint32_t read16(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8;
}

static void write32(uint8_t *p, const uint32_t v)
{
    write16(p, v);
    write16(p + 2, v >> 16);
}

static uint32_t read32(const uint8_t *p)
{
    return read16(p) | read16(p + 2) << 16;
}

static void write64(uint8_t *p, const uint64_t v)
{
    write32(p, (uint32_t)v);
    write32(p + 4, (uint32_t)(v >> 32));
}

static uint64_t read64(const uint8_t *p)
{
    return read32(p) | (uint64_t)read32(p + 4) << 32;
}

// How far number `a` is after `b`: numbers go round
static int after(const int a, const int b)
{
    return (a - b + SEQUENCES + SEQUENCES / 2) % SEQUENCES - SEQUENCES / 2;
}

static int plus(const int a, const int n)
{
    return (a + n) % SEQUENCES;
}

// ---------------------------------------------------------------------------
// GF(256), of polynomial 0x11d

static uint8_t multiply(const uint8_t a, uint8_t b)
{
    uint32_t x = a, product = 0;
    for (; b; b >>= 1, x = x << 1 ^ (x & 0x80u ? 0x11du : 0u)) {
        if (b & 1u) product ^= x;
    }
    return (uint8_t)product;
}

static uint8_t inverse(const uint8_t a)
{
    uint8_t power = a, result = 1; // a^254
    for (int i = 0; i < 7; i++) {
        power = multiply(power, power);
        result = multiply(result, power);
    }
    return result;
}

// to += factor * from
static void add_scaled(uint8_t *to, const uint8_t *from, const size_t size, const uint8_t factor)
{
    if (!factor) return;
    uint8_t products[2][16]; // Of each half of a byte
    for (int i = 0; i < 16; i++) {
        products[0][i] = multiply((uint8_t)i, factor);
        products[1][i] = multiply((uint8_t)(i << 4), factor);
    }
    for (size_t i = 0; i < size; i++) to[i] ^= products[0][from[i] & 15u] ^ products[1][from[i] >> 4];
}

static void scale(uint8_t *data, const size_t size, const uint8_t factor)
{
    for (size_t i = 0; i < size; i++) data[i] = multiply(data[i], factor);
}

// What a packet is multiplied by in a repair, which both ends work out from the repair's seed
static uint8_t factor_of(const uint16_t seed, const int sequence)
{
    uint32_t x = seed * 0x9e3779b1u ^ (uint32_t)sequence * 0x85ebca77u;
    x ^= x >> 15;
    x *= 0x2c1b3c6du;
    x ^= x >> 12;
    return (uint8_t)(1u + x % 255u);
}

// ---------------------------------------------------------------------------
// Datagrams

static void send_raw(rtc_lite *l, uint8_t *data, const size_t size)
{
    data[0] = (uint8_t)((data[0] & 0x9fu) | l->number << 5);
    l->send(l->user, data, size);
}

static void flush_merged(rtc_lite *l)
{
    if (l->merged_count == 1) l->send(l->user, l->merged + 3, l->merged_size - 3u);
    else if (l->merged_count) send_raw(l, l->merged, l->merged_size);
    l->merged_count = 0;
    l->merged_size = 1;
}

// A packet joins the others of this update in a datagram, each after its size
static void send_packet(rtc_lite *l, uint8_t *data, const size_t size)
{
    data[0] = (uint8_t)((data[0] & 0x9fu) | l->number << 5);
    if (1 + size + 2 + 20 >= MTU) {
        l->send(l->user, data, size);
        return;
    }
    if (l->merged_size + size + 2 > MTU) flush_merged(l);
    l->merged[0] = MERGED;
    write16(l->merged + l->merged_size, (uint32_t)size);
    memcpy(l->merged + l->merged_size + 2, data, size);
    l->merged_size += size + 2;
    l->merged_count++;
}

// ---------------------------------------------------------------------------
// Repairs, going out

static double loss_of(const rtc_lite *l)
{
    return l->slow_loss > l->fast_loss / 2 ? l->slow_loss : l->fast_loss / 2;
}

// Packets over twice the usual size have repairs of their own: a repair is as long as the longest it covers
static int size_class(const rtc_lite *l, const int size)
{
    if (l->typical_size < 0) return 0;
    const double twice = 2 * exp(l->typical_size);
    return size <= (twice > 256 ? twice : 256) ? 0 : 1;
}

static void sent_original(rtc_lite *l, const int size)
{
    l->originals[size_class(l, size)]++;
    const double about = log(size > 1 ? size : 1);
    l->typical_size = l->typical_size < 0 ? about : l->typical_size + (about - l->typical_size) / 32;
}

static void give_credit(repair_stream *s, const double credit, const double now)
{
    const bool had = s->credit >= 1;
    s->credit = fmin(REPAIR_COVERS / 2, s->credit + credit);
    if (!had) s->ready = now;
}

// One resent proves the path loses some, whatever the count says yet: at least one repair goes with it
static void sent_again(rtc_lite *l, const int size, const double now)
{
    give_credit(&l->streams[size_class(l, size)], 1, now);
}

static double repairs_per_packet(const rtc_lite *l, const double interval)
{
    const double loss = fmin(0.9, loss_of(l));
    if (loss < 0.005) return 0;
    // More lost in a row than the repairs make up for has to be rarer than one stall in five minutes, and what repairs
    // it has to come within 33 ms of good packets
    const double burst = ceil(log(0.003 * interval / 1000) / log(loss)) - 1;
    return fmin(4, fmax(1, burst) / fmax(1, 33 / interval));
}

static void follow_interval(double *interval, double *last, const double now)
{
    if (*last > 0) *interval += (fmin(1000, fmax(1, now - *last)) - *interval) / 8;
    *last = now;
}

static void add_credit(rtc_lite *l, const double now)
{
    bool any = false;
    for (int i = 0; i < SIZE_CLASSES; i++) {
        if (!l->originals[i]) continue;
        repair_stream *s = &l->streams[i];
        follow_interval(&s->interval, &s->last, now);
        give_credit(s, l->originals[i] * repairs_per_packet(l, s->interval), now);
        any = true;
    }
    if (any) follow_interval(&l->pass_interval, &l->last_original, now);
}

static size_t entry_of(uint8_t *entry, const uint8_t *data, const size_t size, const int sequence)
{
    write16(entry, (uint32_t)size);
    memcpy(entry + 2, data, size);
    entry[2] &= 0x9fu;
    write16(entry + 3, (uint32_t)sequence);
    return 2 + size;
}

// The packets of one size class sent within the last round trip, the latest first. False for none to cover.
static bool send_repair(rtc_lite *l, const int class, const double now)
{
    const double horizon = fmax(l->rtt, 100) + 50;
    int covered[WINDOW_MOST], count = 0;
    for (int s = l->first; s != l->next; s = plus(s, 1)) {
        const sent_packet *p = &l->pending[s % l->window];
        if (!p->used || !p->sent || after(l->next, s) > 64 || size_class(l, p->size) != class || now - p->at > horizon
            || now - p->at < REPAIR_AFTER) continue;
        int at = count++;
        for (; at > 0 && l->pending[covered[at - 1] % l->window].at < p->at; at--) covered[at] = covered[at - 1];
        covered[at] = s;
    }
    if (!count) return false;
    if (count > REPAIR_COVERS) count = REPAIR_COVERS;
    int base = covered[0];
    size_t length = 0;
    for (int i = 0; i < count; i++) {
        const size_t size = 2u + l->pending[covered[i] % l->window].size;
        if (after(covered[i], base) < 0) base = covered[i];
        if (size > length) length = size;
    }
    uint64_t mask = 0;
    uint8_t packet[REPAIR_HEADER + 2 + SENT_MOST] = {REPAIR}, entry[2 + SENT_MOST];
    const uint16_t seed = l->repair_seed++;
    for (int i = 0; i < count; i++) {
        const sent_packet *p = &l->pending[covered[i] % l->window];
        mask |= (uint64_t)1 << after(covered[i], base);
        add_scaled(packet + REPAIR_HEADER, entry, entry_of(entry, p->data, p->size, covered[i]), factor_of(seed, covered[i]));
    }
    write16(packet + 1, (uint32_t)base);
    packet[3] = RELIABLE_ORDERED;
    write64(packet + HEADER, mask);
    write16(packet + HEADER + 8, seed);
    write16(packet + HEADER + 10, (uint32_t)length);
    if (l->repairs_this_pass++) flush_merged(l); // Two that share a datagram are lost together
    send_packet(l, packet, REPAIR_HEADER + length);
    return true;
}

static void send_repairs(rtc_lite *l, const double now)
{
    l->repairs_this_pass = 0;
    for (int i = 0; i < SIZE_CLASSES; i++) {
        repair_stream *s = &l->streams[i];
        // The packets that brought the credit are covered too: this looks more often than that, at every arrival
        if (s->credit < 1 || now - s->ready < REPAIR_AFTER) continue;
        s->ready = now;
        for (int most = s->interval > 1.5 * l->pass_interval ? 1 : 4; s->credit >= 1 && most > 0; most--) {
            s->credit -= 1;
            if (!send_repair(l, i, now)) {
                s->credit = 0;
                break;
            }
        }
    }
}

// ---------------------------------------------------------------------------
// The channel, going out

static bool in_flight(const sent_packet *p)
{
    return p->used && p->sent && !p->lost;
}

static void send_pending(rtc_lite *l, sent_packet *p, const double now, const bool probe)
{
    const bool again = p->sent;
    if (!again) sent_original(l, p->size);
    else if (!probe) sent_again(l, p->size, now);
    p->at = now;
    p->sent = true;
    p->lost = false;
    if (again && l->repairs) p->data[2] |= RESENT >> 8;
    send_packet(l, p->data, p->size);
    p->data[2] &= 0x7fu;
}

// A game hears a tick and says an input as often, so an ack goes with the next packet: one of its own for every tick would
// double what a relay has to hear. It goes at once if a packet is missing or came twice, and always long before the other
// side would send the packet again, 25 ms and twice the round trip after it did.
static bool ack_goes(rtc_lite *l, const double now)
{
    if (!l->must_ack) return false;
    if (!l->ack_due) l->ack_due = now + (5 + l->rtt < ACK_WAIT ? 5 + l->rtt : ACK_WAIT);
    return l->ack_now || l->merged_count || l->queue_size || l->to_ack >= ACK_MANY || now >= l->ack_due;
}

static void send_channel(rtc_lite *l, const double now)
{
    if (ack_goes(l, now)) {
        l->must_ack = l->ack_now = false;
        l->to_ack = 0;
        l->ack_due = 0;
        send_packet(l, l->acks, l->acks_size);
    }
    while (l->queue_size && after(l->next, l->first) < l->window) {
        sent_packet *p = &l->pending[l->next % l->window];
        const size_t size = l->queue_size < CHUNK ? l->queue_size : CHUNK;
        *p = (sent_packet){.used = true, .size = (uint16_t)(HEADER + size)};
        p->data[0] = CHANNELED;
        write16(p->data + 1, (uint32_t)l->next);
        p->data[3] = RELIABLE_ORDERED;
        memcpy(p->data + HEADER, l->queue + l->queue_from, size);
        l->queue_from += size;
        l->queue_size -= size;
        l->next = plus(l->next, 1);
    }
    if (!l->queue_size) l->queue_from = 0;
    if (l->repairs) send_repairs(l, now);
    memset(l->originals, 0, sizeof l->originals);

    // Many overdue at once is a slow reader or a dead path more often than all of them lost: the oldest, which holds
    // the others up, and the newest, whose ack says which are missing, ask first
    enum { BURST = 8 };
    int expired[BURST], count = 0, last = -1;
    const bool probing = l->probed > 0, unanswered = probing && now - l->probed >= l->resend;
    for (int s = l->first; s != l->next; s = plus(s, 1)) {
        sent_packet *p = &l->pending[s % l->window];
        if (!p->used) continue;
        if (!in_flight(p) || (unanswered && now - p->at >= l->resend)) send_pending(l, p, now, false);
        else if (!probing && now - p->at >= l->resend) {
            if (count < BURST) expired[count++] = s % l->window;
            last = s % l->window;
        }
    }
    if (unanswered) l->probed = 0;
    else if (count < BURST) {
        for (int i = 0; i < count; i++) send_pending(l, &l->pending[expired[i]], now, false);
    } else {
        l->probed = now;
        send_pending(l, &l->pending[expired[0]], now, true);
        send_pending(l, &l->pending[last], now, true);
    }
    add_credit(l, now);
}

static void sample_loss(rtc_lite *l, const int delivered, const int lost)
{
    const int samples = delivered > lost ? delivered : lost;
    if (!samples) return;
    const double fraction = (double)lost / samples;
    l->fast_loss += (1 - pow(1 - 1.0 / 16, samples)) * (fraction - l->fast_loss);
    // A plain mean until there are enough of them, so the first losses count whole
    l->loss_samples = l->loss_samples + samples < 1 << 20 ? l->loss_samples + samples : 1 << 20;
    l->slow_loss += fmax(1 - pow(1 - 1.0 / 512, samples), (double)samples / l->loss_samples) * (fraction - l->slow_loss);
}

static bool acked(const uint8_t *acks, const int slot)
{
    return acks[HEADER + slot / 8] & 1u << slot % 8;
}

static void hear_acks(rtc_lite *l, const uint8_t *m, const size_t size)
{
    if (size != l->acks_size) return;
    const int from = (int)read16(m + 1), relative = after(l->first, from);
    if (from >= SEQUENCES || relative < 0 || relative >= l->window) return;
    // A packet still missing though a later one, sent after it, is here: lost, and waiting for its timer would hold up
    // all that follow. A little out of order isn't.
    int latest = -1, news = 0;
    double latest_at = 0;
    for (int offset = after(l->next, l->first) - 1; offset >= 0; offset--) {
        const int s = plus(l->first, offset);
        sent_packet *p = &l->pending[s % l->window];
        if (after(s, from) >= l->window || !in_flight(p)) continue;
        if (acked(m, s % l->window)) {
            if (latest < 0) {
                latest = s;
                latest_at = p->at;
            } else if (p->at > latest_at) latest_at = p->at;
        } else if (latest >= 0 && latest_at >= p->at
                   && (after(latest, s) >= 3 || latest_at - p->at >= fmax(1, l->rtt / 8))) p->lost = true;
    }
    for (int s = l->first; s != l->next && after(s, from) < l->window; s = plus(s, 1)) {
        sent_packet *p = &l->pending[s % l->window];
        if (!acked(m, s % l->window)) continue;
        if (s == l->first) l->first = plus(l->first, 1);
        if (p->used) news++;
        p->used = false;
    }
    if (news) l->probed = 0;
    // The count only goes up: a smaller one is of an ack that came late
    const uint8_t lost = (uint8_t)(m[size - 1] - l->loss_heard);
    if (lost < 128) l->loss_heard = m[size - 1];
    sample_loss(l, news, lost < 128 ? lost : 0);
}

// ---------------------------------------------------------------------------
// The channel, coming in

static bool received(const rtc_lite *l, const int s)
{
    const int relative = after(s, l->acks_from);
    return relative < 0 || (relative < l->window && acked(l->acks, s % l->window));
}

static void hear_stream(rtc_lite *l, const uint8_t *m, const size_t size)
{
    if ((m[0] & 0x1fu) != RELIABLE_MERGED) {
        l->hear(l->user, m + HEADER, size - HEADER);
        return;
    }
    for (size_t at = HEADER; at + 2 <= size;) {
        const size_t part = read16(m + at);
        at += 2;
        if (!part || part > size - at) return;
        l->hear(l->user, m + at, part);
        at += part;
    }
}

static repair_row *take_row(rtc_lite *l, const int at)
{
    repair_row *row = l->order[at];
    l->row_count--;
    memmove(l->order + at, l->order + at + 1, sizeof l->order[0] * (size_t)(l->row_count - at));
    l->order[l->row_count] = row; // Free ones follow the ones in use
    return row;
}

static void subtract(repair_row *to, const repair_row *from, const uint8_t factor)
{
    add_scaled(to->factors, from->factors, sizeof to->factors, factor);
    add_scaled(to->sum, from->sum, (size_t)from->length, factor);
    if (from->length > to->length) to->length = from->length;
}

// Whether the free row after the others, which has none of their pivots, says anything new: it then joins them, on the
// oldest packet it's about
static void insert_row(rtc_lite *l, repair_row *row)
{
    row->pivot = -1;
    for (int i = 0; i < l->window && row->pivot < 0; i++) {
        const int s = plus(l->expects, i);
        if (row->factors[s % l->window]) row->pivot = s;
    }
    if (row->pivot < 0) return;
    const uint8_t whole = inverse(row->factors[row->pivot % l->window]);
    scale(row->factors, sizeof row->factors, whole);
    scale(row->sum, (size_t)row->length, whole);
    if (l->row_count == REPAIR_ROWS) { // Full: the one about the newest packet goes, which is needed last
        int newest = 0;
        for (int i = 1; i < l->row_count; i++) {
            if (after(l->order[i]->pivot, l->order[newest]->pivot) > 0) newest = i;
        }
        if (after(row->pivot, l->order[newest]->pivot) > 0) return;
        repair_row *dropped = take_row(l, newest);
        l->order[l->row_count] = row;
        l->order[l->row_count + 1] = dropped;
    }
    for (int i = 0; i < l->row_count; i++) {
        const uint8_t factor = l->order[i]->factors[row->pivot % l->window];
        if (factor) subtract(l->order[i], row, factor);
    }
    l->row_count++;
}

// A packet is here: out of every sum, and the one that was to give it is about another now
static void cancel(rtc_lite *l, const int s, const uint8_t *entry, const int length)
{
    repair_row *orphan = NULL;
    for (int i = l->row_count - 1; i >= 0; i--) {
        repair_row *row = l->order[i];
        const uint8_t factor = row->factors[s % l->window];
        if (!factor) continue;
        if (length > row->length) {
            take_row(l, i);
            continue;
        }
        add_scaled(row->sum, entry, (size_t)length, factor);
        row->factors[s % l->window] = 0;
        if (row->pivot == s) orphan = take_row(l, i);
    }
    if (!orphan) return;
    for (int i = l->row_count; i <= REPAIR_ROWS; i++) { // Next in line, wherever others left while it was out
        if (l->order[i] != orphan) continue;
        l->order[i] = l->order[l->row_count];
        l->order[l->row_count] = orphan;
        break;
    }
    insert_row(l, orphan);
}

static bool hear_data(rtc_lite *l, const uint8_t *m, const size_t size)
{
    const uint32_t numbered = read16(m + 1);
    const int s = (int)(numbered & 0x7fffu), relative = after(s, l->acks_from), slot = s % l->window;
    if (after(s, l->expects) > l->window || relative < 0 || relative >= 2 * l->window) return false;
    if (relative >= l->window) { // The acks' window moves up to it
        const int from = plus(l->acks_from, relative - l->window + 1);
        write16(l->acks + 1, (uint32_t)from);
        for (; l->acks_from != from; l->acks_from = plus(l->acks_from, 1)) {
            const int old = l->acks_from % l->window;
            l->acks[HEADER + old / 8] &= (uint8_t)~(1u << old % 8);
        }
    }
    l->must_ack = true;
    l->to_ack++;
    l->ack_now |= s != l->expects || numbered & RESENT;
    if (acked(l->acks, slot)) return false;
    l->acks[HEADER + slot / 8] |= (uint8_t)(1u << slot % 8);
    if (numbered & RESENT) l->acks[l->acks_size - 1]++;
    got_packet *g = &l->got[slot];
    const int length = (int)entry_of(g->entry, m, size, s);
    g->sequence = s;
    g->held = true;
    if (l->row_count) cancel(l, s, g->entry, length);
    while (l->state == RTC_LITE_OPEN) {
        got_packet *due = &l->got[l->expects % l->window];
        if (!due->held || due->sequence != l->expects) break;
        due->held = false;
        l->expects = plus(l->expects, 1);
        hear_stream(l, due->entry + 2, read16(due->entry));
    }
    return true;
}

static void hear_repair(rtc_lite *l, const uint8_t *m, const size_t size)
{
    if (!l->repairs || size < REPAIR_HEADER) return;
    const int base = (int)(read16(m + 1) & 0x7fffu), length = (int)read16(m + HEADER + 10);
    const uint64_t mask = read64(m + HEADER);
    const uint16_t seed = (uint16_t)read16(m + HEADER + 8);
    if (!mask || length <= 2 + HEADER || length > 2 + DATAGRAM_MOST || REPAIR_HEADER + (size_t)length > size) return;
    bool missing = false;
    for (int i = 0; i < 64 && !missing; i++) missing = mask >> i & 1u && !received(l, plus(base, i));
    if (!missing) return;
    repair_row *row = l->order[l->row_count];
    memset(row, 0, sizeof *row);
    row->length = length;
    memcpy(row->sum, m + REPAIR_HEADER, (size_t)length);
    for (int i = 0; i < 64; i++) {
        if (!(mask >> i & 1u)) continue;
        const int s = plus(base, i), slot = s % l->window;
        const uint8_t factor = factor_of(seed, s);
        const got_packet *g = &l->got[slot];
        if (!received(l, s)) {
            const int relative = after(s, l->expects);
            if (relative < 0 || relative >= l->window) return;
            row->factors[slot] = factor;
        } else {
            const int had = 2 + (int)read16(g->entry);
            if (g->sequence != s || had > length) return; // Gone from here since: it can't be taken out
            add_scaled(row->sum, g->entry, (size_t)had, factor);
        }
    }
    for (int i = 0; i < l->row_count; i++) {
        const uint8_t factor = row->factors[l->order[i]->pivot % l->window];
        if (factor) subtract(row, l->order[i], factor);
    }
    insert_row(l, row);
}

// What the repairs have made whole is heard as if it had come
static void recover(rtc_lite *l)
{
    if (l->recovering) return;
    l->recovering = true;
    for (int i = 0; i < l->row_count;) {
        const repair_row *row = l->order[i];
        int about = 0;
        for (int k = 0; k < WINDOW_MOST; k++) about += row->factors[k] != 0;
        if (about != 1) {
            i++;
            continue;
        }
        row = take_row(l, i);
        i = 0; // It may make others whole
        uint8_t m[DATAGRAM_MOST];
        const size_t size = read16(row->sum);
        if (size < HEADER || size > sizeof m || 2 + size > (size_t)row->length || received(l, row->pivot)) continue;
        memcpy(m, row->sum + 2, size);
        const int kind = m[0] & 0x1f;
        if ((int)read16(m + 1) != row->pivot || (kind != CHANNELED && kind != RELIABLE_MERGED) || m[0] & 0x80u
            || m[3] != RELIABLE_ORDERED) continue;
        m[2] |= RESENT >> 8; // Counted as lost, which it was
        (void)hear_data(l, m, size);
    }
    l->recovering = false;
}

// ---------------------------------------------------------------------------
// The connection

static void accepted(rtc_lite *l, const uint8_t *m, const size_t size, const double now)
{
    if (l->state != RTC_LITE_CONNECTING || size != 15 || read64(m + 1) != l->connection || m[9] >= 4 || m[10] > 7) return;
    l->number = m[9];
    l->repairs = m[10] & 2u;
    l->window = m[10] & 4u ? WINDOW_MOST : 64;
    l->peer = (int32_t)read32(m + 11);
    l->acks_size = HEADER + (size_t)(l->window - 1) / 8 + 2;
    l->acks[0] = ACK;
    l->acks[3] = RELIABLE_ORDERED;
    l->state = RTC_LITE_OPEN;
    l->heard = l->pinged = l->rtt_reset = now;
    if (l->tries == 1) { // Said once and answered: that's a round trip
        l->rtt_sum = l->rtt = now - l->tried;
        l->rtt_count = 1;
        l->resend = 25 + 2.1 * l->rtt;
    }
}

static void hear_pong(rtc_lite *l, const uint16_t number, const double now)
{
    const int slot = number % PINGS;
    if (l->ping_numbers[slot] != number || l->ping_times[slot] <= 0) return;
    l->rtt_sum += now - l->ping_times[slot];
    l->ping_times[slot] = 0;
    l->rtt = l->rtt_sum / ++l->rtt_count;
    l->resend = 25 + 2.1 * l->rtt;
}

static void close_it(rtc_lite *l, const char *why)
{
    rtc_debug("udp: %s", why);
    l->state = RTC_LITE_CLOSED;
}

static void hear_packet(rtc_lite *l, const uint8_t *m, const size_t size, const double now, const bool inside)
{
    const int kind = m[0] & 0x1f;
    if (kind == CONNECT_ACCEPT) {
        accepted(l, m, size, now);
        return;
    }
    if (kind == DISCONNECT) {
        if (size < 9 || read64(m + 1) != l->connection) return;
        uint8_t answer[1] = {SHUTDOWN_OK};
        send_raw(l, answer, sizeof answer);
        close_it(l, "the server closed the connection");
        return;
    }
    if (kind == INVALID_PROTOCOL) {
        close_it(l, "the server speaks another protocol");
        return;
    }
    if (l->state != RTC_LITE_OPEN) return;
    if (kind == PEER_NOT_FOUND) {
        if (size == 1) { // This machine has another address than it had: the server hears which connection it is
            uint8_t who[15] = {PEER_NOT_FOUND};
            write64(who + 1, l->connection);
            who[9] = l->number;
            who[10] = 1;
            write32(who + 11, (uint32_t)l->peer);
            send_raw(l, who, sizeof who);
        } else if (size == 2 && m[1] == 1) close_it(l, "the server doesn't know the connection");
        return;
    }
    if ((m[0] & 0x60u) >> 5 != l->number) return; // Another connection's
    l->heard = now;
    switch (kind) {
    case MERGED:
        for (size_t at = 1; !inside && at + 2 <= size && l->state == RTC_LITE_OPEN;) {
            const size_t part = read16(m + at);
            at += 2;
            if (!part || part > size - at) break;
            hear_packet(l, m + at, part, now, true);
            at += part;
        }
        break;
    case UNRELIABLE:
        if (l->loose && size > 1) l->loose(l->user, m + 1, size - 1);
        break;
    case PING:
        if (size == 3 && after((int)(read16(m + 1) & 0x7fffu), l->heard_ping) > 0) {
            uint8_t pong[11] = {PONG};
            l->heard_ping = (uint16_t)(read16(m + 1) & 0x7fffu);
            memcpy(pong + 1, m + 1, 2);
            send_raw(l, pong, sizeof pong); // The time that may follow is for clocks in step, which nobody here asks
        }
        break;
    case PONG:
        if (size == 11) hear_pong(l, (uint16_t)read16(m + 1), now);
        break;
    case MTU_CHECK:
        if (size >= MTU && size <= DATAGRAM_MOST && read32(m + 1) == size && read32(m + size - 4) == size) {
            uint8_t answer[DATAGRAM_MOST];
            memcpy(answer, m, size);
            answer[0] = MTU_OK;
            send_raw(l, answer, size);
        }
        break;
    case ACK:
    case CHANNELED:
    case RELIABLE_MERGED:
    case REPAIR:
        if (size < HEADER || m[3] != RELIABLE_ORDERED || m[0] & 0x80u) break;
        if (kind == ACK) hear_acks(l, m, size);
        else if (kind == REPAIR) hear_repair(l, m, size);
        else (void)hear_data(l, m, size);
        if (l->row_count) recover(l);
        break;
    default:
        break;
    }
}

void rtc_lite_receive(rtc_lite *l, const void *datagram, const size_t size, const double seconds)
{
    if (l->state == RTC_LITE_CLOSED || !size || size > DATAGRAM_MOST) return;
    hear_packet(l, datagram, size, seconds * 1000, false);
}

void rtc_lite_update(rtc_lite *l, const double seconds)
{
    const double now = seconds * 1000;
    if (l->state == RTC_LITE_CONNECTING) {
        if (l->tries && now - l->tried < CONNECT_EVERY) return;
        if (l->tries > CONNECT_TRIES) {
            close_it(l, "nothing answered");
            return;
        }
        l->tries++;
        l->tried = now;
        l->heard = now;
        send_raw(l, l->request, l->request_size);
        return;
    }
    if (l->state != RTC_LITE_OPEN) return;
    if (now - l->heard > SILENCE) {
        close_it(l, "the server fell silent");
        return;
    }
    if (now - l->pinged >= PING_EVERY) {
        uint8_t ping[3] = {PING};
        l->pinged = now;
        l->ping = (uint16_t)plus(l->ping, 1);
        l->ping_numbers[l->ping % PINGS] = l->ping;
        l->ping_times[l->ping % PINGS] = now;
        write16(ping + 1, l->ping);
        send_raw(l, ping, sizeof ping);
    }
    if (now - l->rtt_reset >= 3 * PING_EVERY) { // The mean is of the last few
        l->rtt_reset = now;
        l->rtt_sum = l->rtt;
        l->rtt_count = 1;
    }
    send_channel(l, now);
    flush_merged(l);
}

rtc_lite *rtc_lite_new(const rtc_addr to, const char *key, const rtc_lite_bytes send, const rtc_lite_bytes hear, void *user)
{
    const size_t length = strlen(key);
    rtc_lite *l = calloc(1, sizeof *l);
    if (!l || length > 16) {
        free(l);
        return NULL;
    }
    l->send = send;
    l->hear = hear;
    l->user = user;
    // .NET's count of 100 nanoseconds, and this side's offers in bits it never reaches: repairs, and 256 packets on the
    // way. A later connection from the same address has to have a greater one.
    const uint64_t part = (uint64_t)(fmod(rtc_now(), 1) * 1e7);
    l->connection = (621355968000000000ull + (uint64_t)time(NULL) * 10000000u + part) | (uint64_t)1 << 62 | (uint64_t)1 << 61;
    l->window = 64;
    l->resend = 27;
    l->typical_size = -1;
    l->pass_interval = 33;
    for (int i = 0; i < SIZE_CLASSES; i++) l->streams[i].interval = 33;
    for (int i = 0; i < WINDOW_MOST; i++) l->got[i].sequence = -1;
    for (int i = 0; i <= REPAIR_ROWS; i++) l->order[i] = &l->rows[i];
    l->merged_size = 1;
    uint8_t *r = l->request;
    r[0] = CONNECT_REQUEST;
    write32(r + 1, 13); // The protocol's number
    write64(r + 5, l->connection);
    r[17] = 16; // The server's address, as Windows lays one out: only a server that connects back compares it
    write16(r + 18, 2);
    rtc_put16(r + 20, to.port);
    rtc_put32(r + 22, to.ip);
    write16(r + 34, (uint32_t)length + 1);
    memcpy(r + 36, key, length);
    l->request_size = 36 + length;
    return l;
}

int rtc_lite_state(const rtc_lite *l)
{
    return l->state;
}

bool rtc_lite_send(rtc_lite *l, const void *data, const size_t size)
{
    if (l->state != RTC_LITE_OPEN || l->queue_size + size > RTC_LITE_WAITING) return false;
    if (l->queue_from + l->queue_size + size > l->queue_room) {
        if (l->queue_size) memmove(l->queue, l->queue + l->queue_from, l->queue_size);
        l->queue_from = 0;
        size_t room = l->queue_room ? l->queue_room : 4096;
        while (room < l->queue_size + size) room *= 2;
        if (room != l->queue_room) {
            uint8_t *grown = realloc(l->queue, room);
            if (!grown) return false;
            l->queue = grown;
            l->queue_room = room;
        }
    }
    memcpy(l->queue + l->queue_from + l->queue_size, data, size);
    l->queue_size += size;
    return true;
}

void rtc_lite_hear_loose(rtc_lite *l, const rtc_lite_bytes loose)
{
    l->loose = loose;
}

bool rtc_lite_send_loose(rtc_lite *l, const void *data, const size_t size)
{
    uint8_t packet[1 + RTC_LITE_LOOSE] = {UNRELIABLE};
    if (l->state != RTC_LITE_OPEN || !size || size > RTC_LITE_LOOSE) return false;
    memcpy(packet + 1, data, size);
    send_packet(l, packet, 1 + size);
    return true;
}

size_t rtc_lite_waiting(const rtc_lite *l)
{
    return l->queue_size;
}

bool rtc_lite_busy(const rtc_lite *l)
{
    return l->must_ack || l->queue_size || l->first != l->next;
}

void rtc_lite_leave(rtc_lite *l)
{
    if (l->state == RTC_LITE_CLOSED) return;
    uint8_t bye[9] = {DISCONNECT};
    write64(bye + 1, l->connection);
    send_raw(l, bye, sizeof bye);
    l->state = RTC_LITE_CLOSED;
}

void rtc_lite_free(rtc_lite *l)
{
    if (!l) return;
    free(l->queue);
    free(l);
}
