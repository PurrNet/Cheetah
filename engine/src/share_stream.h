// One end of the messages a program's development tools send over a match's own connection (purr_session_share in
// purr/session.h): whole, once and in order, on datagrams that are none of that. Each way goes a message at a time, in
// chunks, and the other end says which it has: the first it lacks and the 64 after it, as a big command's
// (send_downloads). session.c alone includes it.

#ifndef PURR_SHARE_STREAM_H
#define PURR_SHARE_STREAM_H

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SHARE_WINDOW 64u     // Chunks on their way at once
#define SHARE_PER_UPDATE 16u // Datagrams a connection is sent in an update: room is left for the match's own
#define SHARE_HEADER 30u     // What it has (16 bytes), and where this chunk goes (14)

typedef struct share_chunk {
    uint32_t number; // The message's, from 1: 0 for none, where the datagram says only what has come
    uint32_t size, index;
    uint16_t part;   // The bytes of a chunk, but the last
    const uint8_t *data;
    uint32_t bytes;
} share_chunk;

typedef struct share_stream {
    uint32_t nonce; // The connection's it is of: another's starts it over
    bool on;
    // Out: each message's size in 4 bytes and itself, the first being sent
    uint8_t *out;
    uint32_t out_size, out_room;
    uint32_t number;    // The first one's, 0 for none
    uint32_t part;
    uint32_t chunk_ack; // It has every chunk before this one
    uint64_t chunk_mask; // ...and these after it
    double *chunk_sent;
    // In: the message coming, after `had` whole ones, and those not taken yet, kept as `out` is
    uint32_t had;
    uint8_t *coming, *chunk_have;
    uint32_t coming_size, coming_part, chunks_had, chunk_first;
    uint8_t *in;
    uint32_t in_size, in_room;
    bool owes; // Something came since the last datagram that said what it has
} share_stream;

static void share_free(share_stream *s)
{
    free(s->out);
    free(s->chunk_sent);
    free(s->coming);
    free(s->chunk_have);
    free(s->in);
    *s = (share_stream){0};
}

// The stream of the connection with `nonce`: a new one where it was another's
static share_stream *share_of(share_stream *s, const uint32_t nonce)
{
    if (s->on && s->nonce == nonce) return s;
    share_free(s);
    s->on = true;
    s->nonce = nonce;
    return s;
}

static uint32_t share_size(const uint8_t *at)
{
    return (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 | (uint32_t)at[3] << 24;
}

// Adds a message to a run of them
static bool share_put(uint8_t **to, uint32_t *size, uint32_t *room, const uint8_t *data, const uint32_t count)
{
    if (count > UINT32_MAX / 2u - 4u - *size) return false;
    const uint32_t needs = *size + 4u + count;
    if (needs > *room) {
        uint32_t more = *room ? *room : 256u;
        while (more < needs) more *= 2u;
        uint8_t *grown = realloc(*to, more);
        if (!grown) return false;
        *to = grown;
        *room = more;
    }
    uint8_t *at = *to + *size;
    for (uint32_t i = 0; i < 4u; i++) at[i] = (uint8_t)(count >> (i * 8u));
    memcpy(at + 4, data, count);
    *size = needs;
    return true;
}

// Lets the first message of a run go
static void share_drop(uint8_t *run, uint32_t *size)
{
    const uint32_t count = 4u + share_size(run);
    memmove(run, run + count, *size - count);
    *size -= count;
}

static uint32_t share_chunks(const uint32_t size, const uint32_t part)
{
    return (size - 1u) / part + 1u;
}

// What the other end says it has: `had` whole messages, and of the next the chunks before `first` and `mask` after it
static void share_acked(share_stream *s, const uint32_t had, const uint32_t first, const uint64_t mask)
{
    if (!s->chunk_sent) return;
    if (had == s->number) {
        share_drop(s->out, &s->out_size);
        free(s->chunk_sent);
        s->chunk_sent = NULL;
        s->chunk_ack = 0;
        s->chunk_mask = 0;
    } else if (had + 1u == s->number && first >= s->chunk_ack) {
        // Datagrams come out of order: an older word of the same chunks takes nothing back
        s->chunk_mask = first == s->chunk_ack ? s->chunk_mask | mask : mask;
        s->chunk_ack = first;
    }
}

// A chunk of the other end's, whose messages are of `most` bytes at most
static void share_came(share_stream *s, const share_chunk *c, const uint32_t most)
{
    if (!c->number) return;
    s->owes = true;
    if (c->number != s->had + 1u) return; // Of one that's whole: it hasn't heard so yet
    if (!c->size || c->size > most || !c->part) return;
    if (!s->coming) {
        s->coming = malloc(c->size);
        s->chunk_have = calloc(share_chunks(c->size, c->part), 1);
        if (!s->coming || !s->chunk_have) {
            free(s->coming);
            free(s->chunk_have);
            s->coming = s->chunk_have = NULL;
            return;
        }
        s->coming_size = c->size;
        s->coming_part = c->part;
        s->chunks_had = s->chunk_first = 0;
    }
    const uint32_t chunks = share_chunks(s->coming_size, s->coming_part);
    if (c->size != s->coming_size || c->part != s->coming_part || c->index >= chunks || s->chunk_have[c->index]) return;
    const uint32_t from = c->index * s->coming_part;
    const uint32_t bytes = s->coming_size - from < s->coming_part ? s->coming_size - from : s->coming_part;
    if (c->bytes != bytes) return;
    if (s->chunks_had + 1u == chunks) { // Whole with this one: kept, or nothing of this chunk is, so it comes again
        memcpy(s->coming + from, c->data, bytes);
        if (!share_put(&s->in, &s->in_size, &s->in_room, s->coming, s->coming_size)) return;
        free(s->coming);
        free(s->chunk_have);
        s->coming = s->chunk_have = NULL;
        s->chunk_first = 0;
        s->had++;
        return;
    }
    memcpy(s->coming + from, c->data, bytes);
    s->chunk_have[c->index] = 1;
    s->chunks_had++;
    while (s->chunk_have[s->chunk_first]) s->chunk_first++;
}

// The chunks after the first it lacks that it has, of the message coming
static uint64_t share_mask(const share_stream *s)
{
    uint64_t mask = 0;
    const uint32_t chunks = s->coming ? share_chunks(s->coming_size, s->coming_part) : 0u;
    for (uint32_t i = 0; i < 64u && s->chunk_first + 1u + i < chunks; i++) {
        if (s->chunk_have[s->chunk_first + 1u + i]) mask |= (uint64_t)1 << i;
    }
    return mask;
}

// What a datagram with room for `part` bytes of a chunk says now, sent again after `again` seconds: false for nothing
static bool share_next(share_stream *s, const uint32_t part, const double now, const double again, share_chunk *out)
{
    *out = (share_chunk){0};
    if (s->out_size && !s->chunk_sent) {
        s->part = part < UINT16_MAX ? part : UINT16_MAX;
        s->chunk_sent = calloc(share_chunks(share_size(s->out), s->part), sizeof *s->chunk_sent);
        if (s->chunk_sent) s->number++;
    }
    const uint32_t size = s->chunk_sent ? share_size(s->out) : 0u;
    const uint32_t chunks = size ? share_chunks(size, s->part) : 0u;
    for (uint32_t i = s->chunk_ack; i < chunks && i - s->chunk_ack <= SHARE_WINDOW; i++) {
        if (i > s->chunk_ack && (s->chunk_mask >> (i - s->chunk_ack - 1u) & 1u)) continue;
        if (s->chunk_sent[i] > 0.0 && now - s->chunk_sent[i] < again) continue;
        s->chunk_sent[i] = now > 0.0 ? now : 1e-9;
        const uint32_t from = i * s->part;
        *out = (share_chunk){.number = s->number, .size = size, .index = i, .part = (uint16_t)s->part,
                             .data = s->out + 4u + from, .bytes = size - from < s->part ? size - from : s->part};
        break;
    }
    if (!out->number && !s->owes) return false;
    s->owes = false;
    return true;
}

// The next message that came, into `out` (free it): false with none
static bool share_take(share_stream *s, uint8_t **out, uint32_t *size)
{
    if (!s->in_size) return false;
    const uint32_t length = share_size(s->in);
    uint8_t *message = malloc(length);
    if (!message) return false;
    memcpy(message, s->in + 4, length);
    share_drop(s->in, &s->in_size);
    *out = message;
    *size = length;
    return true;
}

#endif
