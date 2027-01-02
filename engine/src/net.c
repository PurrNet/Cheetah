#include "purr/net.h"

#include <float.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/nan.h"
#include "purr/sha256.h"

#ifdef __wasm_simd128__
#include <wasm_simd128.h>
#endif

// ---------------------------------------------------------------------------
// Addresses

bool purr_address_equal(const purr_address a, const purr_address b)
{
    return a.kind == b.kind && a.host == b.host && a.port == b.port;
}

static bool parse_number(const char **p, const uint32_t max, uint32_t *out)
{
    uint32_t v = 0;
    const char *s = *p;
    if (*s < '0' || *s > '9') return false;
    while (*s >= '0' && *s <= '9') {
        v = v * 10u + (uint32_t)(*s - '0');
        if (v > max) return false;
        s++;
    }
    *p = s;
    *out = v;
    return true;
}

bool purr_address_parse(const char *text, const uint16_t default_port, purr_address *out)
{
    const char *p = text;
    uint32_t host = 0;
    for (int i = 0; i < 4; i++) {
        uint32_t part;
        if (!parse_number(&p, 255, &part)) return false;
        host = host << 8 | part;
        if (i < 3 && *p++ != '.') return false;
    }
    uint32_t port = default_port;
    if (*p == ':') {
        p++;
        if (!parse_number(&p, 65535, &port)) return false;
    }
    if (*p != '\0') return false;
    *out = (purr_address){PURR_ADDRESS_IPV4, host, (uint16_t)port};
    return true;
}

void purr_address_format(const purr_address a, char *out, const size_t size)
{
    if (a.kind == PURR_ADDRESS_IPV4) {
        snprintf(out, size, "%u.%u.%u.%u:%u", (unsigned)(a.host >> 24), (unsigned)(a.host >> 16 & 255u),
                 (unsigned)(a.host >> 8 & 255u), (unsigned)(a.host & 255u), (unsigned)a.port);
    } else if (a.kind == PURR_ADDRESS_LOOPBACK) {
        snprintf(out, size, "loopback %u", (unsigned)a.host);
    } else if (a.kind == PURR_ADDRESS_ROOM && a.host & PURR_ROOM_CODE_BIT) {
        char code[PURR_ROOM_CODE_LENGTH + 1];
        for (int i = 0; i < PURR_ROOM_CODE_LENGTH; i++) {
            code[i] = PURR_ROOM_CODE_LETTERS[a.host >> (5 * (PURR_ROOM_CODE_LENGTH - 1 - i)) & 31u];
        }
        code[PURR_ROOM_CODE_LENGTH] = '\0';
        snprintf(out, size, "room %s, player %u", code, (unsigned)a.port);
    } else if (a.kind == PURR_ADDRESS_ROOM) {
        snprintf(out, size, "room player %u", (unsigned)a.port);
    } else if (a.kind == PURR_ADDRESS_NETWORK) {
        snprintf(out, size, "network %u:%u", (unsigned)a.host, (unsigned)a.port);
    } else {
        snprintf(out, size, "nowhere");
    }
}

// ---------------------------------------------------------------------------
// Loopback

#define LOOPBACK_ENDPOINTS 1024u // Enough for a match of the most players a game takes, and the one that takes it over

typedef struct datagram {
    uint32_t to;
    purr_address from;
    double at;
    uint64_t order;
    uint32_t size;
    uint8_t *data;
} datagram;

typedef struct endpoint {
    purr_loopback *net;
    uint32_t number;
    bool open;
    double arrived;
} endpoint;

struct purr_loopback {
    double now;
    purr_net_conditions conditions;
    uint64_t random;
    datagram *queue;
    uint32_t count;
    uint32_t capacity;
    uint64_t sent;
    endpoint endpoints[LOOPBACK_ENDPOINTS];
};

static double chance(purr_loopback *net)
{
    uint64_t z = (net->random += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    z ^= z >> 31;
    return (double)(z >> 11) * (1.0 / 9007199254740992.0);
}

purr_loopback *purr_loopback_create(const uint64_t seed)
{
    purr_loopback *net = calloc(1, sizeof *net);
    if (!net) return NULL;
    net->random = seed;
    for (uint32_t i = 0; i < LOOPBACK_ENDPOINTS; i++) net->endpoints[i] = (endpoint){net, i + 1u, false, 0.0};
    return net;
}

void purr_loopback_destroy(purr_loopback *net)
{
    if (!net) return;
    for (uint32_t i = 0; i < net->count; i++) free(net->queue[i].data);
    free(net->queue);
    free(net);
}

void purr_loopback_set_time(purr_loopback *net, const double now)
{
    net->now = now;
}

void purr_loopback_set_conditions(purr_loopback *net, const purr_net_conditions conditions)
{
    net->conditions = conditions;
}

purr_address purr_loopback_address(const uint32_t number)
{
    return (purr_address){PURR_ADDRESS_LOOPBACK, number, 0};
}

static void remove_at(purr_loopback *net, const uint32_t i)
{
    free(net->queue[i].data);
    net->queue[i] = net->queue[--net->count];
}

// Puts a datagram on its way to endpoint `to`, as the network's conditions
// say, from when it was `sent`: lost, or due once its delay passed.
static void queue_put(purr_loopback *net, const uint32_t to, const purr_address from, const void *data, const uint32_t size,
                      const double sent)
{
    if (chance(net) < net->conditions.loss) return;
    if (net->count == net->capacity) {
        const uint32_t capacity = net->capacity ? net->capacity * 2u : 64u;
        datagram *queue = realloc(net->queue, capacity * sizeof *queue);
        if (!queue) return;
        net->queue = queue;
        net->capacity = capacity;
    }
    uint8_t *copy = malloc(size ? size : 1u);
    if (!copy) return;
    memcpy(copy, data, size);
    const double delay = net->conditions.latency + net->conditions.jitter * chance(net);
    net->queue[net->count++] = (datagram){to, from, sent + delay, net->sent++, size, copy};
}

// The next datagram for endpoint `to` whose time came by the network's,
// copied into `data`: its size, or 0 when there's none, with whom it's from
// and when it arrived. Longer ones are dropped.
static uint32_t queue_take(purr_loopback *net, const uint32_t to, purr_address *from, double *arrived, void *data,
                           const uint32_t capacity)
{
    for (;;) {
        int32_t next = -1;
        for (uint32_t i = 0; i < net->count; i++) {
            const datagram *d = &net->queue[i];
            if (d->to != to || d->at > net->now) continue;
            const datagram *best = next >= 0 ? &net->queue[next] : NULL;
            if (!best || d->at < best->at || (d->at == best->at && d->order < best->order)) next = (int32_t)i;
        }
        if (next < 0) return 0;
        const datagram d = net->queue[next];
        if (d.size > capacity || d.size == 0) {
            remove_at(net, (uint32_t)next);
            continue;
        }
        memcpy(data, d.data, d.size);
        *from = d.from;
        *arrived = d.at;
        remove_at(net, (uint32_t)next);
        return d.size;
    }
}

static void loopback_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    const endpoint *from = self;
    purr_loopback *net = from->net;
    if (to.kind != PURR_ADDRESS_LOOPBACK || to.host < 1 || to.host > LOOPBACK_ENDPOINTS) return;
    if (!net->endpoints[to.host - 1u].open) return; // Nobody there
    queue_put(net, to.host, purr_loopback_address(from->number), data, size, net->now);
}

static uint32_t loopback_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    endpoint *e = self;
    return queue_take(e->net, e->number, from, &e->arrived, data, capacity);
}

// The network's time is its clock, and a datagram arrived when its time came,
// however long after that its endpoint was read.
static double loopback_clock(void *self)
{
    const endpoint *e = self;
    return e->net->now;
}

static double loopback_arrived(void *self)
{
    const endpoint *e = self;
    return e->arrived;
}

static void loopback_close(void *self)
{
    endpoint *e = self;
    purr_loopback *net = e->net;
    e->open = false;
    for (uint32_t i = 0; i < net->count;) {
        if (net->queue[i].to == e->number) remove_at(net, i);
        else i++;
    }
}

purr_transport purr_loopback_endpoint(purr_loopback *net, const uint32_t number)
{
    if (number < 1 || number > LOOPBACK_ENDPOINTS) return (purr_transport){0};
    endpoint *e = &net->endpoints[number - 1u];
    e->open = true;
    return (purr_transport){.self = e, .send = loopback_send, .receive = loopback_receive, .close = loopback_close,
                            .clock = loopback_clock, .arrived = loopback_arrived};
}

// ---------------------------------------------------------------------------
// A transport made worse: a loopback network's queue holds what's on its way,
// out to the inner transport (its endpoint 1, `from` saying whom to) and in
// from it (its endpoint 2), and its conditions say how late each is.

enum { OUTGOING = 1, INCOMING = 2 };

typedef struct conditioned {
    purr_transport inner;
    purr_loopback *net;
    double (*clock)(void *context);
    void *context;
    double arrived;
    uint8_t buffer[UINT16_MAX + 1u]; // What the inner transport gave, or what goes to it
} conditioned;

// The time now: the inner transport's, or the clock's where it has none.
static void conditioned_time(conditioned *c)
{
    c->net->now = c->inner.clock ? c->inner.clock(c->inner.self) : c->clock(c->context);
}

static void conditioned_pass(conditioned *c)
{
    purr_address to;
    double at;
    uint32_t size;
    while ((size = queue_take(c->net, OUTGOING, &to, &at, c->buffer, sizeof c->buffer)) != 0) {
        c->inner.send(c->inner.self, to, c->buffer, size);
    }
}

static void conditioned_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    conditioned *c = self;
    conditioned_time(c);
    queue_put(c->net, OUTGOING, to, data, size, c->net->now);
    conditioned_pass(c);
}

static uint32_t conditioned_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    conditioned *c = self;
    conditioned_time(c);
    conditioned_pass(c);
    purr_address sender;
    uint32_t size;
    while ((size = c->inner.receive(c->inner.self, &sender, c->buffer, sizeof c->buffer)) != 0) {
        const double arrived = c->inner.arrived ? c->inner.arrived(c->inner.self) : c->net->now;
        queue_put(c->net, INCOMING, sender, c->buffer, size, arrived);
    }
    return queue_take(c->net, INCOMING, from, &c->arrived, data, capacity);
}

static void conditioned_close(void *self)
{
    conditioned *c = self;
    c->net->now = DBL_MAX; // What was on its way out goes now, rather than never
    conditioned_pass(c);
    c->inner.close(c->inner.self);
    purr_loopback_destroy(c->net);
    free(c);
}

static void conditioned_end(void *self)
{
    const conditioned *c = self;
    c->inner.end(c->inner.self);
}

static double conditioned_clock(void *self)
{
    conditioned *c = self;
    conditioned_time(c);
    return c->net->now;
}

static bool conditioned_reliable(void *self, const purr_address to)
{
    const conditioned *c = self;
    return purr_transport_reliable(&c->inner, to);
}

static void conditioned_flush(void *self)
{
    const conditioned *c = self;
    c->inner.flush(c->inner.self);
}

static double conditioned_arrived(void *self)
{
    const conditioned *c = self;
    return c->arrived;
}

bool purr_net_conditioned(const purr_transport inner, const purr_net_conditions conditions, const uint64_t seed,
                          double (*clock)(void *context), void *context, purr_transport *out)
{
    conditioned *c = malloc(sizeof *c);
    purr_loopback *net = c ? purr_loopback_create(seed) : NULL;
    if (!net) {
        free(c);
        return false;
    }
    purr_loopback_set_conditions(net, conditions);
    *c = (conditioned){.inner = inner, .net = net, .clock = clock, .context = context};
    *out = (purr_transport){.self = c, .send = conditioned_send, .receive = conditioned_receive, .close = conditioned_close,
                            .end = inner.end ? conditioned_end : NULL, .clock = conditioned_clock,
                            .arrived = conditioned_arrived, .flush = inner.flush ? conditioned_flush : NULL,
                            .datagram = inner.datagram, // What it carries is what the transport under it does
                            .says_lost = inner.says_lost,
                            // One that loses some isn't, whatever is under it, nor one that has some overtake others
                            .reliable = conditions.loss > 0.0 || conditions.jitter > 0.0
                                ? NULL : conditioned_reliable};
    return true;
}

// ---------------------------------------------------------------------------
// Bytes

// A writer that grows: room for `size` more bytes, doubling what it has.
static void grow(purr_writer *w, const uint32_t size)
{
    const uint64_t needed = (uint64_t)w->size + size;
    if (needed > UINT32_MAX) return;
    uint64_t capacity = w->capacity ? w->capacity : 256u;
    while (capacity < needed) capacity *= 2u;
    if (capacity > UINT32_MAX) capacity = UINT32_MAX;
    uint8_t *data = realloc(w->data, (size_t)capacity);
    if (!data) return;
    w->data = data;
    w->capacity = (uint32_t)capacity;
}

static uint8_t *room(purr_writer *w, const uint32_t size)
{
    if (w->grows && !w->overflow && w->capacity - w->size < size) grow(w, size);
    if (w->overflow || w->capacity - w->size < size) {
        w->overflow = true;
        return NULL;
    }
    uint8_t *at = w->data + w->size;
    w->size += size;
    return at;
}

void purr_write_u8(purr_writer *w, const uint8_t v)
{
    uint8_t *at = room(w, 1);
    if (at) at[0] = v;
}

void purr_write_u16(purr_writer *w, const uint16_t v)
{
    uint8_t *at = room(w, 2);
    if (!at) return;
    at[0] = (uint8_t)v;
    at[1] = (uint8_t)(v >> 8);
}

void purr_write_u32(purr_writer *w, const uint32_t v)
{
    uint8_t *at = room(w, 4);
    if (!at) return;
    for (int i = 0; i < 4; i++) at[i] = (uint8_t)(v >> (8 * i));
}

void purr_write_u64(purr_writer *w, const uint64_t v)
{
    uint8_t *at = room(w, 8);
    if (!at) return;
    for (int i = 0; i < 8; i++) at[i] = (uint8_t)(v >> (8 * i));
}

void purr_write_bytes(purr_writer *w, const void *data, const uint32_t size)
{
    uint8_t *at = room(w, size);
    if (at && size) memcpy(at, data, size);
}

void purr_write_varint(purr_writer *w, uint32_t v)
{
    uint8_t bytes[5];
    uint32_t n = 0;
    while (v >= 0x80u) {
        bytes[n++] = (uint8_t)(v | 0x80u);
        v >>= 7;
    }
    bytes[n++] = (uint8_t)v;
    purr_write_bytes(w, bytes, n);
}

uint8_t *purr_write_space(purr_writer *w, const uint32_t size)
{
    return room(w, size);
}

static const uint8_t *take(purr_reader *r, const uint32_t size)
{
    if (r->failed || r->size - r->at < size) {
        r->failed = true;
        return NULL;
    }
    const uint8_t *at = r->data + r->at;
    r->at += size;
    return at;
}

uint8_t purr_read_u8(purr_reader *r)
{
    const uint8_t *at = take(r, 1);
    return at ? at[0] : 0;
}

uint16_t purr_read_u16(purr_reader *r)
{
    const uint8_t *at = take(r, 2);
    return at ? (uint16_t)(at[0] | at[1] << 8) : 0;
}

uint32_t purr_read_u32(purr_reader *r)
{
    const uint8_t *at = take(r, 4);
    if (!at) return 0;
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) v |= (uint32_t)at[i] << (8 * i);
    return v;
}

uint64_t purr_read_u64(purr_reader *r)
{
    const uint8_t *at = take(r, 8);
    if (!at) return 0;
    uint64_t v = 0;
    for (int i = 0; i < 8; i++) v |= (uint64_t)at[i] << (8 * i);
    return v;
}

void purr_write_varint64(purr_writer *w, uint64_t v)
{
    uint8_t bytes[10];
    uint32_t n = 0;
    while (v >= 0x80u) {
        bytes[n++] = (uint8_t)(v | 0x80u);
        v >>= 7;
    }
    bytes[n++] = (uint8_t)v;
    purr_write_bytes(w, bytes, n);
}

uint64_t purr_read_varint64(purr_reader *r)
{
    uint64_t v = 0;
    for (uint32_t shift = 0; shift < 70; shift += 7) {
        const uint8_t byte = purr_read_u8(r);
        if (shift == 63 && byte > 0x01u) break; // More than 64 bits
        v |= (uint64_t)(byte & 0x7Fu) << shift;
        if (!(byte & 0x80u)) return v;
    }
    r->failed = true;
    return 0;
}

uint32_t purr_read_varint(purr_reader *r)
{
    uint32_t v = 0;
    for (uint32_t shift = 0; shift < 35; shift += 7) {
        const uint8_t byte = purr_read_u8(r);
        if (shift == 28 && byte > 0x0Fu) break; // More than 32 bits
        v |= (uint32_t)(byte & 0x7Fu) << shift;
        if (!(byte & 0x80u)) return v;
    }
    r->failed = true;
    return 0;
}

const uint8_t *purr_read_bytes(purr_reader *r, const uint32_t size)
{
    return take(r, size);
}

// ---------------------------------------------------------------------------
// Bits: the first bit is the lowest of the first byte.

void purr_bits_put(purr_bits *b, const uint32_t value, const uint32_t count)
{
    if (b->overflow) return;
    if (b->bit + count > b->capacity * 8u) {
        b->overflow = true;
        return;
    }
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t at = b->bit + i;
        const uint8_t mask = (uint8_t)(1u << (at % 8u));
        if (value >> i & 1u) b->data[at / 8u] |= mask;
        else b->data[at / 8u] &= (uint8_t)~mask;
    }
    b->bit += count;
}

uint32_t purr_bits_get(purr_bits *b, const uint32_t count)
{
    if (b->overflow || b->bit + count > b->capacity * 8u) {
        b->overflow = true;
        return 0;
    }
    uint32_t v = 0;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t at = b->bit + i;
        v |= (uint32_t)(b->data[at / 8u] >> (at % 8u) & 1u) << i;
    }
    b->bit += count;
    return v;
}

uint32_t purr_bits_end(purr_bits *b)
{
    if (b->overflow) return 0;
    if (b->bit % 8u) b->data[b->bit / 8u] &= (uint8_t)((1u << (b->bit % 8u)) - 1u);
    return (b->bit + 7u) / 8u;
}

void purr_bits_put_f32(purr_bits *b, const float v)
{
    uint32_t bits;
    memcpy(&bits, &v, 4);
    purr_bits_put(b, bits, 32);
}

float purr_bits_get_f32(purr_bits *b)
{
    const uint32_t bits = purr_bits_get(b, 32);
    float v;
    memcpy(&v, &bits, 4);
    return v;
}

uint32_t purr_f32_bits(const float v)
{
    uint32_t bits;
    memcpy(&bits, &v, 4);
    return bits;
}

void purr_bits_put_changed(purr_bits *b, const uint32_t now, const uint32_t was)
{
    purr_bits_put_bool(b, now != was);
    if (now != was) purr_bits_put(b, now, 32);
}

void purr_bits_put_varint(purr_bits *b, uint32_t v)
{
    while (v >= 0x80u) {
        purr_bits_put(b, v & 0x7Fu, 7);
        purr_bits_put_bool(b, true);
        v >>= 7;
    }
    purr_bits_put(b, v, 7);
    purr_bits_put_bool(b, false);
}

uint32_t purr_bits_get_varint(purr_bits *b)
{
    uint32_t v = 0;
    for (uint32_t shift = 0; shift < 35; shift += 7) {
        v |= purr_bits_get(b, 7) << shift; // Past 32 bits, the rest falls off
        if (!purr_bits_get_bool(b)) break;
    }
    return v;
}

void purr_bits_put_changed_varint(purr_bits *b, const uint32_t now, const uint32_t was)
{
    purr_bits_put_bool(b, now != was);
    if (now != was) purr_bits_put_varint(b, now);
}

// Number of stride-2 Exp-Golomb buckets before escaping to raw 32 bits.
// Keeps every non-escape bucket width k + 2*m <= 28 (so bucket offsets never
// overflow uint32_t) and caps worst-case bits at 1 + 9 + 32 = 42 for every k.
static inline uint32_t difference_max_m(const uint32_t k)
{
    if (k > 28u) return 0u;
    const uint32_t fit = ((28u - k) >> 1) + 1u;
    return fit < 9u ? fit : 9u;
}

void purr_bits_put_changed_difference_k(purr_bits *b, const uint32_t now, const uint32_t was, const uint32_t k)
{
    purr_bits_put_bool(b, now != was);
    if (now == was) return;
    const uint32_t d = now - was;
    const uint32_t max_m = difference_max_m(k);
    if (max_m) {
        const uint32_t u = purr_zigzag((int32_t)d) - 1u;
        const uint32_t q = u >> k;
        if (q < 87381u) { // (4^9 - 1) / 3: fits in m <= 8, and 3*q + 1 < 2^18
            const uint32_t m = (uint32_t)(31 - __builtin_clz(3u * q + 1u)) >> 1;
            if (m < max_m) {
                const uint32_t base = (0x55555555u & ((1u << (2u * m)) - 1u)) << k;
                const uint32_t width = k + 2u * m;
                purr_bits_put(b, 1u << m, m + 1u);
                if (width) purr_bits_put(b, u - base, width);
                return;
            }
        }
        purr_bits_put(b, 0u, max_m);
    }
    purr_bits_put(b, d, 32u);
}

uint32_t purr_bits_get_difference_k(purr_bits *b, const uint32_t was, const uint32_t k)
{
    const uint32_t max_m = difference_max_m(k);
    uint32_t m = 0;
    while (m < max_m) {
        const bool stop = purr_bits_get_bool(b);
        if (b->overflow) return was;
        if (stop) {
            const uint32_t base = (0x55555555u & ((1u << (2u * m)) - 1u)) << k;
            const uint32_t width = k + 2u * m;
            const uint32_t rem = width ? purr_bits_get(b, width) : 0u;
            if (b->overflow) return was;
            return was + (uint32_t)purr_unzigzag(base + rem + 1u);
        }
        m++;
    }
    const uint32_t d = purr_bits_get(b, 32u);
    return b->overflow ? was : was + d;
}

void purr_bits_put_changed_difference(purr_bits *b, const uint32_t now, const uint32_t was)
{
    purr_bits_put_changed_difference_k(b, now, was, 2u);
}

uint32_t purr_bits_get_difference(purr_bits *b, const uint32_t was)
{
    return purr_bits_get_difference_k(b, was, 2u);
}

void purr_bits_put_varint64(purr_bits *b, uint64_t v)
{
    while (v >= 0x80u) {
        purr_bits_put(b, (uint32_t)(v & 0x7Fu), 7);
        purr_bits_put_bool(b, true);
        v >>= 7;
    }
    purr_bits_put(b, (uint32_t)v, 7);
    purr_bits_put_bool(b, false);
}

uint64_t purr_bits_get_varint64(purr_bits *b)
{
    uint64_t v = 0;
    for (uint32_t shift = 0; shift < 70; shift += 7) {
        v |= (uint64_t)purr_bits_get(b, 7) << shift; // Past 64 bits, the rest falls off
        if (!purr_bits_get_bool(b)) break;
    }
    return v;
}

void purr_bits_put_changed_difference64(purr_bits *b, const uint64_t now, const uint64_t was)
{
    purr_bits_put_bool(b, now != was);
    if (now == was) return;
    const uint64_t z = purr_zigzag64((int64_t)(now - was));
    if (z <= 4u) {
        purr_bits_put_bool(b, true);
        purr_bits_put(b, (uint32_t)(z - 1u), 2);
    } else {
        purr_bits_put_bool(b, false);
        purr_bits_put_varint64(b, z);
    }
}

uint64_t purr_bits_get_difference64(purr_bits *b, const uint64_t was)
{
    const uint64_t z = purr_bits_get_bool(b) ? (uint64_t)purr_bits_get(b, 2) + 1u : purr_bits_get_varint64(b);
    return was + (uint64_t)purr_unzigzag64(z);
}

void purr_bits_put_changed_xor(purr_bits *b, const uint32_t now, const uint32_t was)
{
    const uint32_t x = now ^ was;
    purr_bits_put_bool(b, x != 0);
    if (!x) return;
    const uint32_t lead = (uint32_t)__builtin_clz(x);
    const uint32_t trail = (uint32_t)__builtin_ctz(x);
    const uint32_t len = 32u - lead - trail;
    const bool window = 10u + len < 32u;
    purr_bits_put_bool(b, window);
    if (!window) {
        purr_bits_put(b, now, 32);
        return;
    }
    purr_bits_put(b, lead, 5);
    purr_bits_put(b, len - 1u, 5);
    purr_bits_put(b, x >> trail, len);
}

uint32_t purr_bits_get_xor(purr_bits *b, const uint32_t was)
{
    if (!purr_bits_get_bool(b)) return purr_bits_get(b, 32);
    const uint32_t lead = purr_bits_get(b, 5);
    const uint32_t len = purr_bits_get(b, 5) + 1u;
    if (lead + len > 32u) { // Bits past either end: not what any input packs to
        b->overflow = true;
        return was;
    }
    return was ^ (purr_bits_get(b, len) << (32u - lead - len));
}

float purr_f32_from_bits(const uint32_t bits)
{
    float v;
    memcpy(&v, &bits, sizeof v);
    return v;
}

// ---------------------------------------------------------------------------
// NaNs (purr/nan.h)

bool purr_nan_any(const void *data, const size_t size)
{
    const uint8_t *p = data;
    const size_t words = size / 4u;
    size_t i = 0;
    // 64 words at a time, in a loop clang makes vectors of
    for (; i + 64u <= words; i += 64u) {
        uint32_t any = 0;
        for (size_t k = 0; k < 64u; k++) {
            int32_t word;
            memcpy(&word, p + (i + k) * 4u, 4);
            any |= word >= (int32_t)PURR_NAN_OTHER;
        }
        if (any) return true;
    }
    for (; i < words; i++) {
        int32_t word;
        memcpy(&word, p + i * 4u, 4);
        if (word >= (int32_t)PURR_NAN_OTHER) return true;
    }
    return false;
}

void purr_nan_words(void *to, const void *from, const size_t size)
{
    if (to != from && size) memcpy(to, from, size);
    uint8_t *p = to;
    for (size_t i = 0; i + 4u <= size; i += 4u) {
        uint32_t word;
        memcpy(&word, p + i, 4);
        if (word == PURR_NAN_OTHER || word == PURR_NAN_OTHER_HIGH) word |= PURR_NAN_SIGN;
        memcpy(p + i, &word, 4);
    }
}

void purr_nan_each(void *values, const size_t bytes, const uint32_t stride, const purr_floats *floats, const uint32_t runs)
{
    if (!purr_nan_any(values, bytes)) return;
    for (size_t at = 0; at + stride <= bytes; at += stride) purr_nan_one((uint8_t *)values + at, floats, runs);
}

bool purr_nan_same(const void *a, const void *b, const uint32_t size, const purr_floats *floats, const uint32_t runs)
{
    const uint8_t *x = a, *y = b;
    uint32_t at = 0;
    for (uint32_t r = 0; r < runs; r++) {
        if (memcmp(x + at, y + at, floats[r].at - at) != 0) return false;
        const uint32_t width = floats[r].wide ? 8u : 4u;
        for (uint32_t i = 0; i < floats[r].count; i++) {
            const uint32_t k = floats[r].at + i * width;
            const purr_floats one = {0, 1u, floats[r].wide};
            uint64_t p = 0, q = 0;
            memcpy(&p, x + k, width);
            memcpy(&q, y + k, width);
            purr_nan_one(&p, &one, 1u);
            purr_nan_one(&q, &one, 1u);
            if (p != q) return false;
        }
        at = floats[r].at + floats[r].count * width;
    }
    return memcmp(x + at, y + at, size - at) == 0;
}

void purr_nan_sha256(purr_sha256 *s, const void *data, const size_t size)
{
    if (!purr_nan_any(data, size)) {
        purr_sha256_add(s, data, size);
        return;
    }
    const uint8_t *p = data;
    uint8_t words[1024];
    for (size_t at = 0; at < size; at += sizeof words) {
        const size_t n = size - at < sizeof words ? size - at : sizeof words;
        purr_nan_words(words, p + at, n);
        purr_sha256_add(s, words, n);
    }
}

// ---------------------------------------------------------------------------
// Hash: 8 bytes at a time, read little-endian, as every platform Purr
// supports stores them, with every NaN the one (purr/nan.h).

static uint64_t mix(uint64_t h) { return purr_hash_finish(h); }

static uint64_t add_word(uint64_t h, const uint64_t word) { return purr_hash_add_word(h, word); }

// A word with each half that is the other NaN's bits made the one's. Halves
// at or above those bits, as an int, are found in both at once, and are rare.
static inline uint64_t one_nan(uint64_t word) { return purr_hash_one_nan(word); }

uint64_t purr_hash_more(uint64_t h, const void *data, const size_t size)
{
    const uint8_t *p = data;
    h = add_word(h, (uint64_t)size);
    size_t i = 0;
    for (; i + 8u <= size; i += 8u) {
        uint64_t word;
        memcpy(&word, p + i, 8);
        h = add_word(h, one_nan(word));
    }
    if (i < size) {
        uint64_t tail = 0;
        for (size_t k = 0; i + k < size; k++) tail |= (uint64_t)p[i + k] << (8u * k);
        h = add_word(h, one_nan(tail));
    }
    return h;
}

uint64_t purr_hash_end(const uint64_t h)
{
    return mix(h);
}

uint64_t purr_hash(const void *data, const size_t size)
{
    return purr_hash_end(purr_hash_more(PURR_HASH_START, data, size));
}

// ---------------------------------------------------------------------------
// A page's hash: XXH3's accumulation, with keys and an end of our own. The run,
// with zeros after it to a whole number of stripes of 64 bytes, goes a stripe
// at a time into eight accumulators of 64 bits, one a word: for word j of a
// stripe, d, and its key word k, accumulator j adds the product of the low
// and high 32 bits of d ^ k, and accumulator j ^ 1 adds d itself (a product of
// zero would lose the word otherwise, and a word's sum is never where its
// product is). Stripe n of each block of 16 takes key words n to n + 7, and
// after a block each accumulator a becomes ((a ^ a >> 47) ^ key[16 + j]) times
// WIDE_SCRAMBLE. Then the size and the eight accumulators are purr_hash's
// chain's words, and its end is purr_hash's. All of it is integer arithmetic,
// so a way that takes vectors gives the bits the plain words give, everywhere;
// 32 by 32 to 64-bit multiplies are what SSE2, NEON and WebAssembly's SIMD all
// have, where a 64 by 64 to 128-bit one is several multiplies on wasm32.
//
// Every NaN goes in as the one (purr/nan.h). Looking for the others' bits and
// changing them costs four operations a vector, so a run is first hashed as it
// is, with the greatest of its words, as ints, kept beside: one operation a
// vector (two on SSE2). Where a block of 16 stripes or the end shows a word
// that could be such a NaN, the run is hashed again with them changed. An int
// at or above 2143289344, as int.MaxValue is, sends a run there for nothing
// but the time.
//
// The keys and the accumulators' starting values are splitmix64's numbers
// from 0x7469646568617368, the first 24 and the next 8.

static const uint64_t wide_key[24] = {
    0xF1D471BF300D2ACAull, 0xB98D6EEDD4DBCB43ull, 0xE41EE98106E4C3FCull, 0x9C8A5940DDCAF100ull,
    0x11B96D3559621C0Full, 0x2F6492F64C4825C7ull, 0x4F68DFF234BD3F70ull, 0x5117AE9AB1A42248ull,
    0xAD0C1209D1D3DB34ull, 0xAC457600ABAB1F16ull, 0x4B606D258A0FA763ull, 0x043784BAA9E95F59ull,
    0x0AE390D1EF5642B1ull, 0x9D695D2FAB53C13Bull, 0x532E68DCA3E90347ull, 0xF8E6E506A1500E40ull,
    0x47CDFC62D58F7BF2ull, 0x296BDD3EE2449306ull, 0x1F8513F3B10D4892ull, 0xDB64DF13CE0E619Full,
    0xABEF04B0B493CF32ull, 0x5ECC859D5BDACECEull, 0x8D192B91AAD61BCDull, 0xC15E687D2404F4AAull,
};

static const uint64_t wide_start[8] = {
    0xAD7D5C3025A25336ull, 0x2F00DA7797F2515Aull, 0x1934E91F08D7208Cull, 0xF312F6ED745EF31Aull,
    0x0662C9D801DEFBCEull, 0xA776B25C6399975Aull, 0x7821036870D8D6C0ull, 0x0373291AABC48B14ull,
};

#define WIDE_STRIPE 64u
#define WIDE_BLOCK 16u // Stripes a block
#define WIDE_SCRAMBLE 0x9E3779B1u

static uint64_t wide_end(const uint64_t acc[8], const size_t size)
{
    uint64_t h = add_word(PURR_HASH_START, (uint64_t)size);
    for (uint32_t j = 0; j < 8u; j++) h = add_word(h, acc[j]);
    return mix(h);
}

// Each way goes through whole blocks with the next block asked for meanwhile
// (a hint, which changes no bits: hardware prefetchers stop at each 4 KiB of
// memory, and a page is more), then the stripes left, then the last one short,
// copied into zeros.
// `stripe` keeps in `seen` whether a word was one to look at (above), which
// `saw` says: then, where `again` gives the hash the careful way, that's it.
#define WIDE_RUN(acc, seen, stripe, scramble, prefetch, saw, again)                                 \
    do {                                                                                            \
        const uint8_t *p = data;                                                                    \
        const size_t whole = size / WIDE_STRIPE;                                                    \
        size_t n = 0;                                                                               \
        for (; n + WIDE_BLOCK <= whole; n += WIDE_BLOCK) {                                          \
            const bool more = n + 2u * WIDE_BLOCK <= whole;                                         \
            for (uint32_t s = 0; s < WIDE_BLOCK; s += 2u) {                                         \
                if (prefetch && more) __builtin_prefetch(p + (n + WIDE_BLOCK + s) * WIDE_STRIPE);   \
                stripe(acc, &seen, p + (n + s) * WIDE_STRIPE, wide_key + s);                        \
                if (prefetch && more) __builtin_prefetch(p + (n + WIDE_BLOCK + s + 1u) * WIDE_STRIPE); \
                stripe(acc, &seen, p + (n + s + 1u) * WIDE_STRIPE, wide_key + s + 1u);              \
            }                                                                                       \
            if (__builtin_expect(saw(seen), 0)) return again(data, size);                           \
            scramble(acc);                                                                          \
        }                                                                                           \
        for (; n < whole; n++) stripe(acc, &seen, p + n * WIDE_STRIPE, wide_key + n % WIDE_BLOCK);   \
        if (size % WIDE_STRIPE) {                                                                   \
            uint8_t last[WIDE_STRIPE] = {0};                                                        \
            memcpy(last, p + n * WIDE_STRIPE, size % WIDE_STRIPE);                                  \
            stripe(acc, &seen, last, wide_key + n % WIDE_BLOCK);                                    \
            if (n % WIDE_BLOCK == WIDE_BLOCK - 1u) scramble(acc);                                   \
        }                                                                                           \
        if (__builtin_expect(saw(seen), 0)) return again(data, size);                               \
    } while (0)

#define WIDE_SAW_NONE(seen) ((void)(seen), false) // The careful way's: nothing is looked for
#define WIDE_AGAIN_NONE(data, size) 0u

#ifdef __wasm_simd128__
// WebAssembly's own: two vectors' low halves gathered into one vector and
// their high halves into another, then extmul_low and extmul_high multiply
// them, four products for two shuffles, where i64x2.mul is three multiplies a
// vector under V8.
static inline v128_t wide_one_nan_wasm(const v128_t d)
{
    const v128_t is = wasm_v128_or(wasm_i32x4_eq(d, wasm_i32x4_splat((int32_t)PURR_NAN_OTHER)),
                                   wasm_i32x4_eq(d, wasm_i32x4_splat((int32_t)PURR_NAN_OTHER_HIGH)));
    return wasm_v128_or(d, wasm_v128_and(is, wasm_i32x4_splat((int32_t)PURR_NAN_SIGN)));
}

static inline bool wide_saw_wasm(const v128_t seen)
{
    return wasm_v128_any_true(wasm_i32x4_ge(seen, wasm_i32x4_splat((int32_t)PURR_NAN_OTHER)));
}

static inline __attribute__((always_inline)) void wide_stripe_wasm_(v128_t acc[4], v128_t *seen, const uint8_t *p,
                                                                    const uint64_t *key, const bool careful)
{
    for (uint32_t v = 0; v < 4u; v += 2u) {
        v128_t x = wasm_v128_load(p + 16u * v), y = wasm_v128_load(p + 16u * v + 16u);
        if (careful) {
            x = wide_one_nan_wasm(x);
            y = wide_one_nan_wasm(y);
        } else *seen = wasm_i32x4_max(*seen, wasm_i32x4_max(x, y));
        const v128_t dx = wasm_v128_xor(x, wasm_v128_load(key + 2u * v));
        const v128_t dy = wasm_v128_xor(y, wasm_v128_load(key + 2u * v + 2u));
        const v128_t lo = wasm_i32x4_shuffle(dx, dy, 0, 2, 4, 6), hi = wasm_i32x4_shuffle(dx, dy, 1, 3, 5, 7);
        acc[v] = wasm_i64x2_add(acc[v], wasm_i64x2_add(wasm_i64x2_shuffle(x, x, 1, 0), wasm_u64x2_extmul_low_u32x4(lo, hi)));
        acc[v + 1u] =
            wasm_i64x2_add(acc[v + 1u], wasm_i64x2_add(wasm_i64x2_shuffle(y, y, 1, 0), wasm_u64x2_extmul_high_u32x4(lo, hi)));
    }
}

static inline void wide_stripe_wasm(v128_t acc[4], v128_t *seen, const uint8_t *p, const uint64_t *key)
{
    wide_stripe_wasm_(acc, seen, p, key, false);
}

static inline void wide_stripe_wasm_careful(v128_t acc[4], v128_t *seen, const uint8_t *p, const uint64_t *key)
{
    wide_stripe_wasm_(acc, seen, p, key, true);
}

static inline void wide_scramble_wasm(v128_t acc[4])
{
    const v128_t by = wasm_i32x4_splat((int32_t)WIDE_SCRAMBLE);
    for (uint32_t v = 0; v < 4u; v++) {
        v128_t a = acc[v];
        a = wasm_v128_xor(a, wasm_u64x2_shr(a, 47));
        a = wasm_v128_xor(a, wasm_v128_load(wide_key + 16u + 2u * v));
        // a * WIDE_SCRAMBLE as the products of its low and its high halves, the high one moved up
        const v128_t halves = wasm_i32x4_shuffle(a, a, 0, 2, 1, 3);
        acc[v] = wasm_i64x2_add(wasm_u64x2_extmul_low_u32x4(halves, by), wasm_i64x2_shl(wasm_u64x2_extmul_high_u32x4(halves, by), 32));
    }
}

static __attribute__((noinline)) uint64_t wide_careful_wasm(const void *data, const size_t size)
{
    v128_t acc[4], seen = wasm_i32x4_splat(0);
    memcpy(acc, wide_start, sizeof acc);
    WIDE_RUN(acc, seen, wide_stripe_wasm_careful, wide_scramble_wasm, false, WIDE_SAW_NONE, WIDE_AGAIN_NONE);
    uint64_t out[8];
    memcpy(out, acc, sizeof out);
    return wide_end(out, size);
}

uint64_t purr_hash_wide_baseline(const void *data, const size_t size)
{
    v128_t acc[4], seen = wasm_i32x4_splat(0);
    memcpy(acc, wide_start, sizeof acc);
    WIDE_RUN(acc, seen, wide_stripe_wasm, wide_scramble_wasm, false, wide_saw_wasm, wide_careful_wasm);
    uint64_t out[8];
    memcpy(out, acc, sizeof out);
    return wide_end(out, size);
}
#else
// In clang's vectors of two words, which are SSE2's, NEON's and (where the
// build has no SIMD) plain words: the product of a word's halves is pmuludq
// on x86 and umlal on ARM.
typedef uint64_t wide_v2 __attribute__((vector_size(16)));

static inline wide_v2 wide_load2(const void *p)
{
    wide_v2 v;
    memcpy(&v, p, 16);
    return v;
}

typedef int32_t wide_i4 __attribute__((vector_size(16)));

static inline bool wide_saw2(const wide_v2 seen)
{
    return (seen[0] | seen[1]) != 0;
}

static inline __attribute__((always_inline)) void wide_stripe2_(wide_v2 acc[4], wide_v2 *seen, const uint8_t *p,
                                                                const uint64_t *key, const bool careful)
{
    for (uint32_t v = 0; v < 4u; v++) {
        wide_v2 d = wide_load2(p + 16u * v);
        const wide_i4 words = (wide_i4)d;
        if (careful) {
            const wide_i4 is = (words == (int32_t)PURR_NAN_OTHER) | (words == (int32_t)PURR_NAN_OTHER_HIGH);
            d |= (wide_v2)is & 0x8000000080000000ull;
        } else *seen |= (wide_v2)(words >= (int32_t)PURR_NAN_OTHER);
        const wide_v2 dk = d ^ wide_load2(key + 2u * v);
        acc[v] += __builtin_shufflevector(d, d, 1, 0) + (dk & 0xFFFFFFFFu) * (dk >> 32);
    }
}

static inline void wide_stripe2(wide_v2 acc[4], wide_v2 *seen, const uint8_t *p, const uint64_t *key)
{
    wide_stripe2_(acc, seen, p, key, false);
}

static inline void wide_stripe2_careful(wide_v2 acc[4], wide_v2 *seen, const uint8_t *p, const uint64_t *key)
{
    wide_stripe2_(acc, seen, p, key, true);
}

static inline void wide_scramble2(wide_v2 acc[4])
{
    for (uint32_t v = 0; v < 4u; v++) {
        wide_v2 a = acc[v];
        a ^= a >> 47;
        a ^= wide_load2(wide_key + 16u + 2u * v);
        acc[v] = (a & 0xFFFFFFFFu) * WIDE_SCRAMBLE + (((a >> 32) * WIDE_SCRAMBLE) << 32);
    }
}

static __attribute__((noinline)) uint64_t wide_careful2(const void *data, const size_t size)
{
    wide_v2 acc[4], seen = {0};
    memcpy(acc, wide_start, sizeof acc);
    WIDE_RUN(acc, seen, wide_stripe2_careful, wide_scramble2, true, WIDE_SAW_NONE, WIDE_AGAIN_NONE);
    uint64_t out[8];
    memcpy(out, acc, sizeof out);
    return wide_end(out, size);
}

uint64_t purr_hash_wide_baseline(const void *data, const size_t size)
{
    wide_v2 acc[4], seen = {0};
    memcpy(acc, wide_start, sizeof acc);
    WIDE_RUN(acc, seen, wide_stripe2, wide_scramble2, true, wide_saw2, wide_careful2);
    uint64_t out[8];
    memcpy(out, acc, sizeof out);
    return wide_end(out, size);
}
#endif

#if defined(__x86_64__) || defined(_M_X64)
// AVX2's vectors of four words, a stripe in two, where the CPU has them:
// twice SSE2's speed on a page in cache.
typedef uint64_t wide_v4 __attribute__((vector_size(32)));

typedef int32_t wide_i8 __attribute__((vector_size(32)));

__attribute__((target("avx2"))) static inline bool wide_saw4(const wide_v4 seen)
{
    const wide_v4 is = (wide_v4)((wide_i8)seen >= (int32_t)PURR_NAN_OTHER);
    return (is[0] | is[1] | is[2] | is[3]) != 0;
}

__attribute__((target("avx2"), always_inline)) static inline void wide_stripe4_(wide_v4 acc[2], wide_v4 *seen,
    const uint8_t *p, const uint64_t *key, const bool careful)
{
    for (uint32_t v = 0; v < 2u; v++) {
        wide_v4 d, k;
        memcpy(&d, p + 32u * v, 32);
        const wide_i8 words = (wide_i8)d;
        if (careful) {
            const wide_i8 is = (words == (int32_t)PURR_NAN_OTHER) | (words == (int32_t)PURR_NAN_OTHER_HIGH);
            d |= (wide_v4)is & 0x8000000080000000ull;
        } else *seen = (wide_v4)__builtin_elementwise_max((wide_i8)*seen, words);
        memcpy(&k, key + 4u * v, 32);
        const wide_v4 dk = d ^ k;
        acc[v] += __builtin_shufflevector(d, d, 1, 0, 3, 2) + (dk & 0xFFFFFFFFu) * (dk >> 32);
    }
}

__attribute__((target("avx2"))) static inline void wide_stripe4(wide_v4 acc[2], wide_v4 *seen, const uint8_t *p, const uint64_t *key)
{
    wide_stripe4_(acc, seen, p, key, false);
}

__attribute__((target("avx2"))) static inline void wide_stripe4_careful(wide_v4 acc[2], wide_v4 *seen, const uint8_t *p,
                                                                        const uint64_t *key)
{
    wide_stripe4_(acc, seen, p, key, true);
}

__attribute__((target("avx2"))) static inline void wide_scramble4(wide_v4 acc[2])
{
    for (uint32_t v = 0; v < 2u; v++) {
        wide_v4 a = acc[v], k;
        memcpy(&k, wide_key + 16u + 4u * v, 32);
        a ^= a >> 47;
        a ^= k;
        acc[v] = (a & 0xFFFFFFFFu) * WIDE_SCRAMBLE + (((a >> 32) * WIDE_SCRAMBLE) << 32);
    }
}

__attribute__((target("avx2"), noinline)) static uint64_t wide_careful4(const void *data, const size_t size)
{
    wide_v4 acc[2], seen = {0};
    memcpy(acc, wide_start, sizeof acc);
    WIDE_RUN(acc, seen, wide_stripe4_careful, wide_scramble4, true, WIDE_SAW_NONE, WIDE_AGAIN_NONE);
    uint64_t out[8];
    memcpy(out, acc, sizeof out);
    return wide_end(out, size);
}

__attribute__((target("avx2"))) static uint64_t wide_avx2(const void *data, const size_t size)
{
    wide_v4 acc[2], seen = {0};
    memcpy(acc, wide_start, sizeof acc);
    WIDE_RUN(acc, seen, wide_stripe4, wide_scramble4, true, wide_saw4, wide_careful4);
    uint64_t out[8];
    memcpy(out, acc, sizeof out);
    return wide_end(out, size);
}

static void wide_cpuid(const uint32_t leaf, uint32_t r[4])
{
    __asm__ volatile("cpuid" : "=a"(r[0]), "=b"(r[1]), "=c"(r[2]), "=d"(r[3]) : "a"(leaf), "c"(0u));
}

// AVX2, and the system saving AVX's registers (OSXSAVE, then XCR0's SSE and
// AVX bits). Looked at once; threads that look at the same time find the same.
static bool wide_has_avx2(void)
{
    static int known; // 0 until looked at, then 1 without AVX2 and 2 with it
    int got = __atomic_load_n(&known, __ATOMIC_RELAXED);
    if (!got) {
        uint32_t r[4];
        wide_cpuid(0, r);
        bool avx2 = r[0] >= 7u;
        if (avx2) {
            wide_cpuid(1, r);
            avx2 = (r[2] & (1u << 27 | 1u << 28)) == (1u << 27 | 1u << 28);
        }
        if (avx2) {
            uint32_t low, high;
            __asm__ volatile("xgetbv" : "=a"(low), "=d"(high) : "c"(0u));
            (void)high;
            avx2 = (low & 6u) == 6u;
        }
        if (avx2) {
            wide_cpuid(7, r);
            avx2 = (r[1] & 1u << 5) != 0;
        }
        got = avx2 ? 2 : 1;
        __atomic_store_n(&known, got, __ATOMIC_RELAXED);
    }
    return got == 2;
}

uint64_t purr_hash_wide(const void *data, const size_t size)
{
    return wide_has_avx2() ? wide_avx2(data, size) : purr_hash_wide_baseline(data, size);
}

typedef float diff_f8 __attribute__((vector_size(32)));

__attribute__((target("avx2"))) static uint64_t diff_copy_u32_avx2(const uint8_t *now, uint8_t *was,
                                                                   const uint32_t had, const uint32_t rows)
{
    uint64_t differ = 0;
    uint32_t i = 0;
    for (; i + 8u <= had; i += 8u) {
        wide_i8 a, b;
        memcpy(&a, now + (size_t)i * 4u, 32u);
        memcpy(&b, was + (size_t)i * 4u, 32u);
        const wide_i8 eq = (a == b);
        const uint32_t mask = (uint32_t)__builtin_ia32_movmskps256((diff_f8)eq);
        differ |= (uint64_t)(~mask & 0xFFu) << i;
    }
    for (; i < had; i++) {
        uint32_t a, b;
        memcpy(&a, now + (size_t)i * 4u, 4u);
        memcpy(&b, was + (size_t)i * 4u, 4u);
        differ |= (uint64_t)(a != b) << i;
    }
    if (differ) memcpy(was, now, (size_t)rows * 4u);
    else if (rows > had) memcpy(was + (size_t)had * 4u, now + (size_t)had * 4u, (size_t)(rows - had) * 4u);
    return differ;
}

uint64_t purr_diff_copy_u32(const uint8_t *now, uint8_t *was, const uint32_t had, const uint32_t rows)
{
    return wide_has_avx2() ? diff_copy_u32_avx2(now, was, had, rows) : purr_diff_copy_u32_baseline(now, was, had, rows);
}
#else
uint64_t purr_hash_wide(const void *data, const size_t size)
{
    return purr_hash_wide_baseline(data, size);
}

uint64_t purr_diff_copy_u32(const uint8_t *now, uint8_t *was, const uint32_t had, const uint32_t rows)
{
    return purr_diff_copy_u32_baseline(now, was, had, rows);
}
#endif

uint64_t purr_diff_copy_u32_baseline(const uint8_t *now, uint8_t *was, const uint32_t had, const uint32_t rows)
{
    if (!had || memcmp(now, was, (size_t)had * 4u) == 0) {
        if (rows > had) memcpy(was + (size_t)had * 4u, now + (size_t)had * 4u, (size_t)(rows - had) * 4u);
        return 0;
    }
    uint64_t differ = 0;
    uint32_t i = 0;
    for (; i + 2u <= had; i += 2u) {
        uint64_t a, b;
        memcpy(&a, now + (size_t)i * 4u, 8u);
        memcpy(&b, was + (size_t)i * 4u, 8u);
        const uint64_t d = a ^ b;
        differ |= (uint64_t)((uint32_t)d != 0u) << i;
        differ |= (uint64_t)((d >> 32) != 0u) << (i + 1u);
    }
    if (i < had) {
        uint32_t a, b;
        memcpy(&a, now + (size_t)i * 4u, 4u);
        memcpy(&b, was + (size_t)i * 4u, 4u);
        differ |= (uint64_t)(a != b) << i;
    }
    memcpy(was, now, (size_t)rows * 4u);
    return differ;
}
