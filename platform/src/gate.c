#include "purr/gate.h"

#include <stdlib.h>
#include <string.h>

#include "rtc/rtc.h"

// A gate's own datagrams: a magic no session's and no hosting's starts with, its version and what it is.
//
//   ASK      host: a token for this address, and whether a sealed hello came that it has no keys for
//   KEY      joiner: the token, its public key. The host has kept nothing of it until now
//   OFFER    host: its public key
//   PROOF    joiner: a part of the proof, sealed, by its index
//   GOT      host: the proof is whole, and being checked
//   RESULT   host: let in or not and the message, sealed
//   SEALED   joiner: a number, always larger, and a hello sealed by it
//
// The joiner says what it's waiting on again until it's answered; the host only ever answers.
#define GATE_MAGIC 0x41475550u // "PUGA"
#define GATE_VERSION 1u
enum { GATE_ASK = 1, GATE_KEY, GATE_OFFER, GATE_PROOF, GATE_GOT, GATE_RESULT, GATE_SEALED };

#define TOKEN_BYTES 16u
#define TOKEN_SECONDS 60.0
#define PART 600u // Of a proof: a datagram under PURR_NET_MTU_LEAST
#define PARTS ((PURR_PROOF_BYTES + PART - 1u) / PART)
#define TAG 16u
#define AGAIN 0.25       // Seconds until what's waited on is said again
#define AGAIN_CHECKED 1.0 // ...while the proof is being checked
#define KEPT 60.0        // Seconds the host keeps a peer nothing came from
#define PEERS 65536u     // Peers a host keeps at most
#define CHECKING 1024u   // ...and proofs it waits for or has being checked
#define KEYS_AN_UPDATE 16u // Keys it agrees on in an update: each costs some of a millisecond
#define SEALED_MORE 30u // What sealing adds to a hello
#define HELLO_MOST (PURR_NET_MTU - SEALED_MORE)

_Static_assert(PART + TAG + 16u <= PURR_NET_MTU_LEAST, "a part fits every network a match does");
_Static_assert(SEALED_MORE == 6u + 8u + TAG, "a gate's header, the number and the tag");

typedef enum peer_state { PEER_PROVING, PEER_READY, PEER_CHECKING, PEER_IN, PEER_OUT } peer_state;

typedef struct gate_peer {
    uint64_t id; // 0: no one
    purr_address address;
    peer_state state;
    uint8_t public_key[65];
    uint8_t theirs[32], ours[32]; // Keys: what it seals, what the host seals to it
    uint64_t sealed;              // The last sealed hello's number
    double began, heard;
    uint32_t parts, size; // Which came, of how many bytes
    uint8_t *proof;
    uint8_t identity[32];
    char message[PURR_MESSAGE_BYTES];
} gate_peer;

typedef enum join_state {
    JOIN_OPEN,    // Nobody asked: datagrams pass
    JOIN_MAKING,  // The program makes the proof
    JOIN_MADE,    // It's made: waiting for a token to start with
    JOIN_KEY,     // ...for the host's key
    JOIN_PROVING, // ...for the host to have the proof
    JOIN_CHECKED, // ...for what came of it
    JOIN_IN,
    JOIN_OUT,
} join_state;

struct purr_gate {
    purr_transport inner;
    bool hosts, owned, carried; // The program's still, the session's still
    double now;
    uint8_t private_key[32], public_key[65];
    // The host's
    uint8_t secret[32]; // Tokens'
    gate_peer *peers;
    uint32_t count, room, keys;
    purr_address sealed_from; // Whose sealed hello the session is reading now
    bool sealed_now;
    // The joiner's
    purr_address server;
    join_state state;
    bool asked; // ...and the program hasn't heard yet
    double since, said, token_at;
    uint8_t token[TOKEN_BYTES], to_host[32], from_host[32];
    uint64_t number;
    uint8_t hello[HELLO_MOST]; // The last that went out, which is said again sealed the moment the player is in
    uint32_t hello_size;
    uint8_t *proof;
    uint32_t proof_size;
    char message[PURR_MESSAGE_BYTES];
};

static void words(char out[PURR_MESSAGE_BYTES], const char *message, const size_t most)
{
    size_t n = 0;
    while (message && n < most && n < PURR_MESSAGE_BYTES - 1u && message[n]) n++;
    if (message && n == PURR_MESSAGE_BYTES - 1u && message[n]) // Cut, between two characters
        while (n && ((uint8_t)message[n] & 0xC0u) == 0x80u) n--;
    memset(out, 0, PURR_MESSAGE_BYTES);
    if (n) memcpy(out, message, n);
}

static purr_writer begin(uint8_t *data, const uint32_t room, const uint8_t kind)
{
    purr_writer w = {.data = data, .capacity = room};
    purr_write_u32(&w, GATE_MAGIC);
    purr_write_u8(&w, GATE_VERSION);
    purr_write_u8(&w, kind);
    return w;
}

static void put(purr_gate *g, const purr_address to, const purr_writer *w)
{
    if (!w->overflow) g->inner.send(g->inner.self, to, w->data, w->size);
}

// A key is for one direction of one meeting, and a number is for one text of its kind
static void nonce_of(uint8_t nonce[12], const uint8_t kind, const uint64_t number)
{
    memset(nonce, 0, 12);
    nonce[0] = kind;
    for (int i = 0; i < 8; i++) nonce[4 + i] = (uint8_t)(number >> (8 * i));
}

static bool keys(const uint8_t mine[32], const uint8_t their_public[65], const uint8_t joiner[65], const uint8_t host[65],
                 uint8_t to_host[32], uint8_t to_joiner[32])
{
    uint8_t secret[32], out[64];
    if (!rtc_p256_ecdh(mine, their_public, secret)) return false;
    rtc_prf(secret, sizeof secret, "purr gate", joiner, 65, host, 65, out, sizeof out);
    memcpy(to_host, out, 32);
    memcpy(to_joiner, out + 32, 32);
    memset(secret, 0, sizeof secret);
    memset(out, 0, sizeof out);
    return true;
}

// Its transport was closed, as the match was left: it asks nothing more, and an answer that comes now is too late
static bool over(const purr_gate *g) { return !g || !g->carried; }

// --- The host's side

static void token_of(const purr_gate *g, const purr_address a, const uint64_t epoch, uint8_t token[TOKEN_BYTES])
{
    uint8_t text[18], all[32];
    purr_writer w = {.data = text, .capacity = sizeof text};
    purr_write_u32(&w, a.kind);
    purr_write_u32(&w, a.host);
    purr_write_u16(&w, a.port);
    purr_write_u64(&w, epoch);
    rtc_hmac256 h;
    rtc_hmac256_init(&h, g->secret, sizeof g->secret);
    rtc_hmac256_add(&h, text, w.size);
    rtc_hmac256_end(&h, all);
    memcpy(token, all, TOKEN_BYTES);
}

static uint64_t checks; // Those of every gate, so an answer that comes after its match was left names none of the next one's

static uint64_t epoch(const purr_gate *g) { return (uint64_t)(g->now / TOKEN_SECONDS) + 1u; }

static void ask(purr_gate *g, const purr_address to, const bool lost)
{
    uint8_t data[32], token[TOKEN_BYTES];
    token_of(g, to, epoch(g), token);
    purr_writer w = begin(data, sizeof data, GATE_ASK);
    purr_write_bytes(&w, token, sizeof token);
    purr_write_u8(&w, lost ? 1u : 0u);
    put(g, to, &w);
}

static gate_peer *peer_at(purr_gate *g, const purr_address a)
{
    for (uint32_t i = 0; i < g->count; i++) {
        if (purr_address_equal(g->peers[i].address, a)) return &g->peers[i];
    }
    return NULL;
}

static void forget_proof(gate_peer *p)
{
    if (p->proof) memset(p->proof, 0, PURR_PROOF_BYTES);
    free(p->proof);
    p->proof = NULL;
}

static void decide(gate_peer *p, const bool in, const char *message)
{
    forget_proof(p);
    p->state = in ? PEER_IN : PEER_OUT;
    words(p->message, message, PURR_MESSAGE_BYTES);
    if (!in && !p->message[0]) words(p->message, purr_disconnect_sentence(PURR_DISCONNECT_DENIED), PURR_MESSAGE_BYTES);
}

static void say_result(purr_gate *g, const gate_peer *p)
{
    uint8_t text[1u + PURR_MESSAGE_BYTES], data[16u + sizeof text + TAG], nonce[12];
    const uint32_t n = (uint32_t)strlen(p->message);
    text[0] = p->state == PEER_IN ? 1u : 0u;
    memcpy(text + 1, p->message, n);
    purr_writer w = begin(data, sizeof data, GATE_RESULT);
    nonce_of(nonce, GATE_RESULT, 0);
    uint8_t *out = purr_write_space(&w, 1u + n + TAG);
    if (!out) return;
    rtc_seal(p->ours, nonce, data, 6, text, 1u + n, out);
    put(g, p->address, &w);
}

static void say(purr_gate *g, const gate_peer *p)
{
    uint8_t data[80];
    if (p->state == PEER_IN || p->state == PEER_OUT) {
        say_result(g, p);
        return;
    }
    purr_writer w = begin(data, sizeof data, p->state == PEER_PROVING ? GATE_OFFER : GATE_GOT);
    if (p->state == PEER_PROVING) purr_write_bytes(&w, g->public_key, sizeof g->public_key);
    put(g, p->address, &w);
}

static void on_key(purr_gate *g, const purr_address from, purr_reader *r)
{
    const uint8_t *token = purr_read_bytes(r, TOKEN_BYTES), *key = purr_read_bytes(r, 65);
    if (r->failed || r->at != r->size) return;
    gate_peer *p = peer_at(g, from);
    if (p && memcmp(p->public_key, key, 65) == 0) { // The offer, or what came of it, was lost
        say(g, p);
        return;
    }
    uint8_t now[TOKEN_BYTES], before[TOKEN_BYTES];
    token_of(g, from, epoch(g), now);
    token_of(g, from, epoch(g) - 1u, before);
    if ((memcmp(token, now, TOKEN_BYTES) != 0 && memcmp(token, before, TOKEN_BYTES) != 0) || g->keys >= KEYS_AN_UPDATE) return;
    g->keys++;
    uint32_t waiting = 0;
    for (uint32_t i = 0; i < g->count; i++) waiting += g->peers[i].proof != NULL;
    if (waiting >= CHECKING && !(p && p->proof)) return; // It says it again
    gate_peer made = {.address = from, .began = g->now, .heard = g->now};
    memcpy(made.public_key, key, 65);
    if (!keys(g->private_key, key, key, g->public_key, made.theirs, made.ours)) return;
    if (!p) {
        if (g->count == g->room) {
            const uint32_t room = g->room ? g->room * 2u : 16u;
            gate_peer *grown = room <= PEERS ? realloc(g->peers, room * sizeof *grown) : NULL;
            if (!grown) return;
            g->peers = grown;
            g->room = room;
        }
        p = &g->peers[g->count];
        *p = (gate_peer){0};
        g->count++;
    }
    forget_proof(p); // The machine starts again: whoever it was before is asked anew
    made.proof = calloc(1, PURR_PROOF_BYTES);
    made.id = ++checks;
    *p = made;
    if (!p->proof) decide(p, false, "The server is too busy to check this player. Try again.");
    say(g, p);
}

static void on_proof(purr_gate *g, gate_peer *p, const uint8_t *data, purr_reader *r)
{
    const uint8_t index = purr_read_u8(r);
    const uint16_t total = purr_read_u16(r);
    const uint32_t ad = r->at, sealed = r->size - r->at;
    if (r->failed || total > PURR_PROOF_BYTES || index >= PARTS || (index && (uint32_t)index * PART >= total)) return;
    p->heard = g->now;
    if (p->state != PEER_PROVING) {
        say(g, p);
        return;
    }
    const uint32_t at = (uint32_t)index * PART, n = total - at < PART ? total - at : PART;
    if (sealed != n + TAG || (p->parts && p->size != total)) return;
    uint8_t nonce[12];
    nonce_of(nonce, GATE_PROOF, index);
    if (!rtc_open(p->theirs, nonce, data, ad, data + ad, sealed, p->proof + at)) return;
    p->size = total;
    p->parts |= 1u << index;
    const uint32_t count = total ? (total + PART - 1u) / PART : 1u;
    if (p->parts != (1u << count) - 1u) return;
    p->state = PEER_READY;
    say(g, p);
}

static uint32_t on_sealed(purr_gate *g, gate_peer *p, const uint8_t *data, purr_reader *r, void *out, const uint32_t room)
{
    const uint64_t number = purr_read_u64(r);
    const uint32_t ad = r->at, sealed = r->size - r->at;
    if (r->failed || sealed <= TAG || sealed - TAG > room || number <= p->sealed) return 0;
    uint8_t nonce[12];
    nonce_of(nonce, GATE_SEALED, number);
    if (!rtc_open(p->theirs, nonce, data, ad, data + ad, sealed, out)) return 0;
    p->sealed = number;
    p->heard = g->now;
    return sealed - TAG;
}

// A datagram of the gate's that a joiner sent: 0, or the size of the hello it held, in `out`
static uint32_t host_takes(purr_gate *g, const purr_address from, const uint8_t *data, const uint32_t size, void *out,
                           const uint32_t room)
{
    purr_reader r = {.data = data, .size = size, .at = 4};
    const uint8_t version = purr_read_u8(&r), kind = purr_read_u8(&r);
    if (r.failed || version != GATE_VERSION) return 0;
    if (kind == GATE_KEY) {
        on_key(g, from, &r);
        return 0;
    }
    if (kind != GATE_PROOF && kind != GATE_SEALED) return 0;
    gate_peer *p = peer_at(g, from);
    if (!p) { // Forgotten, or another host's of this address: it starts again
        ask(g, from, true);
        return 0;
    }
    if (kind == GATE_PROOF) {
        on_proof(g, p, data, &r);
        return 0;
    }
    return on_sealed(g, p, data, &r, out, room);
}

bool purr_gate_next(purr_gate *g, purr_gate_check *out)
{
    for (uint32_t i = 0; !over(g) && i < g->count; i++) {
        gate_peer *p = &g->peers[i];
        if (p->state != PEER_READY) continue;
        p->state = PEER_CHECKING;
        *out = (purr_gate_check){.id = p->id, .proof = p->proof, .size = p->size, .peer = p->address};
        return true;
    }
    return false;
}

bool purr_gate_answer(purr_gate *g, const uint64_t id, const void *account, const uint32_t size, const char *message)
{
    for (uint32_t i = 0; !over(g) && id && i < g->count; i++) {
        gate_peer *p = &g->peers[i];
        if (p->id != id) continue;
        if (p->state != PEER_CHECKING) return false;
        const bool in = account && size;
        if (in) purr_sha256_of(account, size, p->identity);
        decide(p, in, in ? "" : message);
        say(g, p);
        return true;
    }
    return false;
}

purr_identity purr_gate_identity(void *user, const uint32_t transport, const purr_address peer, uint8_t identity[32])
{
    (void)transport;
    purr_gate *g = user;
    const gate_peer *p = g->sealed_now && purr_address_equal(g->sealed_from, peer) ? peer_at(g, peer) : NULL;
    if (p && p->state == PEER_IN) {
        memcpy(identity, p->identity, 32);
        return PURR_IDENTITY_KNOWN;
    }
    ask(g, peer, false);
    return PURR_IDENTITY_WAITING;
}

// --- The joiner's side

static void join_out(purr_gate *g, const char *message)
{
    g->state = JOIN_OUT;
    g->asked = false;
    words(g->message, message, PURR_MESSAGE_BYTES);
    if (!g->message[0]) words(g->message, purr_disconnect_sentence(PURR_DISCONNECT_DENIED), PURR_MESSAGE_BYTES);
}

static void drop_join_proof(purr_gate *g)
{
    if (g->proof) memset(g->proof, 0, g->proof_size);
    free(g->proof);
    g->proof = NULL;
    g->proof_size = 0;
}

static void send_key(purr_gate *g)
{
    uint8_t data[96];
    purr_writer w = begin(data, sizeof data, GATE_KEY);
    purr_write_bytes(&w, g->token, sizeof g->token);
    purr_write_bytes(&w, g->public_key, sizeof g->public_key);
    put(g, g->server, &w);
    g->said = g->now;
}

static void start_proving(purr_gate *g)
{
    if (!rtc_p256_keys(g->private_key, g->public_key)) {
        join_out(g, "This machine can't create secure random numbers, so it can't join.");
        return;
    }
    g->number = 0;
    g->state = JOIN_KEY;
    send_key(g);
}

// A hello, sealed
static void send_hello(purr_gate *g, const void *data, const uint32_t size)
{
    uint8_t out[PURR_NET_MTU], nonce[12];
    purr_writer w = begin(out, sizeof out, GATE_SEALED);
    purr_write_u64(&w, ++g->number);
    const uint32_t ad = w.size;
    uint8_t *sealed = purr_write_space(&w, size + TAG);
    if (!sealed) return;
    nonce_of(nonce, GATE_SEALED, g->number);
    rtc_seal(g->to_host, nonce, out, ad, data, size, sealed);
    put(g, g->server, &w);
}

static void send_part(purr_gate *g, const uint32_t index)
{
    uint8_t data[PURR_NET_MTU], nonce[12];
    purr_writer w = begin(data, sizeof data, GATE_PROOF);
    purr_write_u8(&w, (uint8_t)index);
    purr_write_u16(&w, (uint16_t)g->proof_size);
    const uint32_t ad = w.size, at = index * PART, n = g->proof_size - at < PART ? g->proof_size - at : PART;
    uint8_t *out = purr_write_space(&w, n + TAG);
    if (!out) return;
    nonce_of(nonce, GATE_PROOF, index);
    rtc_seal(g->to_host, nonce, data, ad, g->proof + at, n, out);
    put(g, g->server, &w);
}

static void send_proof(purr_gate *g)
{
    const uint32_t count = g->proof_size ? (g->proof_size + PART - 1u) / PART : 1u;
    for (uint32_t i = 0; i < count; i++) send_part(g, i);
    g->said = g->now;
}

static void joiner_takes(purr_gate *g, const uint8_t *data, const uint32_t size)
{
    purr_reader r = {.data = data, .size = size, .at = 4};
    const uint8_t version = purr_read_u8(&r), kind = purr_read_u8(&r);
    if (r.failed || version != GATE_VERSION) return;
    if (kind == GATE_ASK) {
        const uint8_t *token = purr_read_bytes(&r, TOKEN_BYTES);
        const uint8_t lost = purr_read_u8(&r);
        if (r.failed || r.at != r.size) return;
        // The host has no keys of this machine's any more (it started again): once more, from the proof
        const bool again = lost && g->state >= JOIN_PROVING && g->state <= JOIN_IN && g->now - g->since > 2.0;
        memcpy(g->token, token, TOKEN_BYTES); // The last one may be too old by now
        g->token_at = g->now;
        if (g->state == JOIN_OPEN || again) {
            drop_join_proof(g);
            g->state = JOIN_MAKING;
            g->asked = true;
            g->since = g->now;
        } else if (g->state == JOIN_MADE) {
            start_proving(g);
        }
    } else if (kind == GATE_OFFER && g->state == JOIN_KEY) {
        const uint8_t *key = purr_read_bytes(&r, 65);
        if (r.failed || r.at != r.size || !keys(g->private_key, key, g->public_key, key, g->to_host, g->from_host)) return;
        g->state = JOIN_PROVING;
        send_proof(g);
    } else if (kind == GATE_GOT && g->state == JOIN_PROVING && r.at == r.size) {
        g->state = JOIN_CHECKED;
        g->said = g->now;
    } else if (kind == GATE_RESULT && (g->state == JOIN_PROVING || g->state == JOIN_CHECKED)) {
        uint8_t text[1u + PURR_MESSAGE_BYTES], nonce[12];
        const uint32_t sealed = r.size - r.at;
        nonce_of(nonce, GATE_RESULT, 0);
        if (sealed <= TAG || sealed - TAG > sizeof text
            || !rtc_open(g->from_host, nonce, data, r.at, data + r.at, sealed, text)) return;
        drop_join_proof(g);
        g->since = g->now;
        if (text[0] == 1u) {
            g->state = JOIN_IN;
            if (g->hello_size) send_hello(g, g->hello, g->hello_size);
        } else {
            char message[PURR_MESSAGE_BYTES] = "";
            memcpy(message, text + 1, sealed - TAG - 1u < sizeof message ? sealed - TAG - 1u : sizeof message - 1u);
            join_out(g, message);
        }
    }
}

bool purr_gate_asked(purr_gate *g)
{
    const bool asked = !over(g) && g->asked;
    if (asked) g->asked = false;
    return asked;
}

bool purr_gate_prove(purr_gate *g, const uint8_t *proof, const uint32_t size)
{
    if (over(g) || g->state != JOIN_MAKING) return false;
    if (size > PURR_PROOF_BYTES || (size && !proof)) {
        join_out(g, "The login data is over 4,096 bytes. Send a shorter token instead.");
        return false;
    }
    g->proof = malloc(size ? size : 1u);
    if (!g->proof) {
        join_out(g, "This machine doesn't have enough memory to join.");
        return false;
    }
    if (size) memcpy(g->proof, proof, size);
    g->proof_size = size;
    g->state = JOIN_MADE;
    g->asked = false;
    g->since = g->now;
    if (g->now - g->token_at < TOKEN_SECONDS / 2.0) start_proving(g);
    return g->state != JOIN_OUT;
}

void purr_gate_fail(purr_gate *g, const char *message)
{
    if (!over(g) && g->state == JOIN_MAKING) join_out(g, message);
}

const char *purr_gate_denied(const purr_gate *g) { return !over(g) && g->state == JOIN_OUT ? g->message : NULL; }

// --- The transport

// Whether a datagram is a session's hello or a request to a host of matches: what stays where it is in every protocol
// (FIXED_* in engine/src/session.c), and the hosting's magic and kind
static bool is_hello(const uint8_t *d, const uint32_t size)
{
    if (size < 8u || size > HELLO_MOST) return false;
    if (d[0] == 0x49u && d[1] == 0x54u) return d[3] == 1u;
    return d[0] == 0x54u && d[1] == 0x44u && d[2] == 0x53u && d[3] == 0x48u && d[5] == 1u;
}

static bool is_gate(const uint8_t *d, const uint32_t size)
{
    return size >= 6u && d[0] == 0x50u && d[1] == 0x55u && d[2] == 0x47u && d[3] == 0x41u;
}

static void gate_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    purr_gate *g = self;
    const bool hello = !g->hosts && is_hello(data, size) && purr_address_equal(to, g->server);
    if (hello) {
        memcpy(g->hello, data, size);
        g->hello_size = size;
    }
    if (hello && g->state == JOIN_IN) send_hello(g, data, size);
    else g->inner.send(g->inner.self, to, data, size);
}

static uint32_t gate_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    purr_gate *g = self;
    g->sealed_now = false;
    for (;;) {
        const uint32_t size = g->inner.receive(g->inner.self, from, data, capacity);
        if (!size || !is_gate(data, size)) return size;
        uint8_t copy[PURR_NET_MTU];
        if (size > sizeof copy) continue;
        memcpy(copy, data, size);
        if (g->hosts) {
            const uint32_t hello = host_takes(g, *from, copy, size, data, capacity);
            if (!hello) continue;
            g->sealed_now = true;
            g->sealed_from = *from;
            return hello;
        }
        if (purr_address_equal(*from, g->server)) joiner_takes(g, copy, size);
    }
}

static void release(purr_gate *g)
{
    if (g->owned || g->carried) return;
    for (uint32_t i = 0; i < g->count; i++) forget_proof(&g->peers[i]);
    free(g->peers);
    drop_join_proof(g);
    memset(g, 0, sizeof *g);
    free(g);
}

static void gate_close(void *self)
{
    purr_gate *g = self;
    if (!g->carried) return;
    if (g->inner.close) g->inner.close(g->inner.self);
    g->inner = (purr_transport){0};
    g->carried = false;
    release(g);
}

static void gate_end(void *self)
{
    purr_gate *g = self;
    g->inner.end(g->inner.self);
}

static double gate_clock(void *self)
{
    const purr_gate *g = self;
    return g->inner.clock(g->inner.self);
}

static double gate_arrived(void *self)
{
    const purr_gate *g = self;
    return g->inner.arrived(g->inner.self);
}

static uint32_t gate_number(void *self, const purr_address peer)
{
    const purr_gate *g = self;
    return g->inner.number(g->inner.self, peer);
}

static bool gate_reliable(void *self, const purr_address to)
{
    const purr_gate *g = self;
    return g->inner.reliable(g->inner.self, to);
}

static void gate_flush(void *self)
{
    const purr_gate *g = self;
    g->inner.flush(g->inner.self);
}

purr_gate *purr_gate_create(const purr_transport inner, const bool hosts, const purr_address server, const double now)
{
    purr_gate *g = calloc(1, sizeof *g);
    const bool ready = g && (!hosts || (rtc_random(g->secret, sizeof g->secret) && rtc_p256_keys(g->private_key, g->public_key)));
    if (!ready) {
        free(g);
        return NULL;
    }
    g->inner = inner;
    g->hosts = hosts;
    g->server = server;
    g->now = now;
    g->owned = g->carried = true;
    return g;
}

purr_transport purr_gate_transport(purr_gate *g)
{
    return (purr_transport){.self = g, .send = gate_send, .receive = gate_receive, .close = gate_close,
        .end = g->inner.end ? gate_end : NULL, .clock = g->inner.clock ? gate_clock : NULL,
        .arrived = g->inner.arrived ? gate_arrived : NULL, .datagram = g->inner.datagram, .says_lost = g->inner.says_lost,
        .number = g->inner.number ? gate_number : NULL, .reliable = g->inner.reliable ? gate_reliable : NULL,
        .flush = g->inner.flush ? gate_flush : NULL};
}

void purr_gate_update(purr_gate *g, const double now)
{
    if (!g) return;
    const double still = purr_stood_still(g->now, now);
    if (still > 0.0) {
        g->since += still;
        for (uint32_t i = 0; i < g->count; i++) g->peers[i].began += still, g->peers[i].heard += still;
    }
    g->now = now;
    g->keys = 0;
    if (!g->carried) return;
    for (uint32_t i = 0; i < g->count;) {
        gate_peer *p = &g->peers[i];
        if (p->proof && now - p->began > PURR_GATE_SECONDS) {
            decide(p, false, "The server took too long to check this player. Try again.");
            say(g, p);
        }
        if (!p->proof && now - p->heard > KEPT) *p = g->peers[--g->count];
        else i++;
    }
    if (g->hosts) return;
    if (g->state == JOIN_MAKING && now - g->since > PURR_GATE_SECONDS) {
        join_out(g, "Identifying this player took too long. Try again.");
    } else if (g->state >= JOIN_MADE && g->state <= JOIN_CHECKED && now - g->since > PURR_GATE_SECONDS + 5.0) {
        join_out(g, "The server didn't answer whether this player can join. Try again.");
    } else if (g->state == JOIN_KEY && now - g->said >= AGAIN) {
        send_key(g);
    } else if (g->state == JOIN_PROVING && now - g->said >= AGAIN) {
        send_proof(g);
    } else if (g->state == JOIN_CHECKED && now - g->said >= AGAIN_CHECKED) {
        send_part(g, 0);
        g->said = now;
    }
}

void purr_gate_destroy(purr_gate *g)
{
    if (!g) return;
    g->owned = false;
    release(g);
}
