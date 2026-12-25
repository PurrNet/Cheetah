// TLS 1.3 (RFC 8446) to one server, known by its certificate's SHA-256 and nothing else: PurrLay's relay over UDP
// (../relay_udp.c), whose certificate it makes itself and whose digest comes over HTTPS with the ticket. No name, date
// or issuer is looked at, since the digest says which certificate it is. The system's TLS (tls.c) can't be asked for
// that on every system: Android's takes its own check from Java alone, and Linux may have none installed.
//
// One way of doing everything, as DTLS here has (dtls.c): X25519 isn't offered, P-256 is; the server's RSA key signs
// with PSS. Of the ciphers two, with SHA-256 both: ChaCha20-Poly1305, which OpenSSL has, that .NET on Linux uses, and
// AES-128-GCM for a relay run on Windows, whose TLS leaves the first out. No session is taken up again, no early data,
// no client's certificate.

#include "rtc.h"

#include <stdlib.h>
#include <string.h>

#define AES_128_GCM_SHA256 0x1301u
#define CHACHA20_POLY1305_SHA256 0x1303u
#define SECP256R1 23u
#define RSA_PSS_SHA256 0x0804u
#define RSA_PKCS1_SHA256 0x0401u // What the certificate signed itself with: some servers look for it among ours
#define RECORD_MOST 16384u
#define MESSAGE_MOST 8192u // A handshake message: the longest is the certificate's, about 800 bytes

enum { CHANGE_CIPHER_SPEC = 20, ALERT = 21, HANDSHAKE = 22, APPLICATION_DATA = 23 };
enum {
    CLIENT_HELLO = 1,
    SERVER_HELLO = 2,
    NEW_SESSION_TICKET = 4,
    ENCRYPTED_EXTENSIONS = 8,
    CERTIFICATE = 11,
    CERTIFICATE_VERIFY = 15,
    FINISHED = 20,
    KEY_UPDATE = 24,
};

typedef struct direction {
    uint8_t secret[32], key[32], iv[12];
    uint64_t sequence;
    bool on, aes; // And whether the key is AES's, of 16 bytes
} direction;

struct rtc_pinned {
    rtc_pinned_bytes send, hear;
    void *user;
    int state;
    int expects; // The handshake's next message
    uint8_t pin[32], private_key[32];
    rtc_rsa_key server;
    rtc_sha256 transcript;
    uint8_t master[32];
    direction reads, writes;
    uint8_t message[MESSAGE_MOST];
    size_t message_size;
    uint8_t record[5u + RECORD_MOST + 256u];
    size_t record_size;
};

static void wipe(void *data, const size_t size)
{
    volatile uint8_t *p = data;
    for (size_t i = 0; i < size; i++) p[i] = 0;
}

static bool same(const uint8_t *a, const uint8_t *b, const size_t size)
{
    uint8_t other = 0;
    for (size_t i = 0; i < size; i++) other |= (uint8_t)(a[i] ^ b[i]);
    return other == 0;
}

static void fail(rtc_pinned *t, const char *why)
{
    if (t->state == RTC_PINNED_CLOSED) return;
    rtc_debug("tls 1.3: %s", why);
    t->state = RTC_PINNED_CLOSED;
}

// ---------------------------------------------------------------------------
// Keys (RFC 8446, 7.1)

static void hmac(const uint8_t key[32], const void *data, const size_t size, uint8_t out[32])
{
    rtc_hmac256 h;
    rtc_hmac256_init(&h, key, 32);
    rtc_hmac256_add(&h, data, size);
    rtc_hmac256_end(&h, out);
}

// HKDF-Expand-Label, for at most a hash's worth
static void expand(const uint8_t secret[32], const char *label, const uint8_t *context, const size_t context_size,
                   uint8_t *out, const size_t size)
{
    uint8_t info[2 + 1 + 6 + 16 + 1 + 32 + 1], block[32];
    const size_t length = strlen(label);
    size_t n = 0;
    rtc_put16(info, (uint32_t)size);
    n = 2;
    info[n++] = (uint8_t)(6 + length);
    memcpy(info + n, "tls13 ", 6);
    memcpy(info + n + 6, label, length);
    n += 6 + length;
    info[n++] = (uint8_t)context_size;
    if (context_size) memcpy(info + n, context, context_size);
    n += context_size;
    info[n++] = 1;
    hmac(secret, info, n, block);
    memcpy(out, block, size);
    wipe(block, sizeof block);
}

static void transcript_hash(const rtc_pinned *t, uint8_t out[32])
{
    rtc_sha256 so_far = t->transcript;
    rtc_sha256_end(&so_far, out);
}

static void use(direction *d, const uint8_t secret[32])
{
    if (d->secret != secret) memcpy(d->secret, secret, 32);
    expand(d->secret, "key", NULL, 0, d->key, d->aes ? 16 : 32);
    expand(d->secret, "iv", NULL, 0, d->iv, 12);
    d->sequence = 0;
    d->on = true;
}

static void next_keys(direction *d)
{
    uint8_t next[32];
    expand(d->secret, "traffic upd", NULL, 0, next, 32);
    use(d, next);
    wipe(next, sizeof next);
}

// ---------------------------------------------------------------------------
// Records

static void nonce_of(const direction *d, uint8_t nonce[12])
{
    memcpy(nonce, d->iv, 12);
    for (int i = 0; i < 8; i++) nonce[4 + i] ^= (uint8_t)(d->sequence >> (56 - 8 * i));
}

static void put_record(rtc_pinned *t, const uint8_t type, const uint8_t *data, const size_t size)
{
    uint8_t out[5 + RTC_PINNED_WRITE + 1 + 16];
    if (size > RTC_PINNED_WRITE) return;
    if (!t->writes.on) {
        out[0] = type;
        rtc_put16(out + 1, 0x0301); // As every client's first record says
        rtc_put16(out + 3, (uint32_t)size);
        memcpy(out + 5, data, size);
        t->send(t->user, out, 5 + size);
        return;
    }
    uint8_t nonce[12];
    out[0] = APPLICATION_DATA;
    rtc_put16(out + 1, 0x0303);
    rtc_put16(out + 3, (uint32_t)(size + 1 + 16));
    memcpy(out + 5, data, size);
    out[5 + size] = type;
    nonce_of(&t->writes, nonce);
    (t->writes.aes ? rtc_aes_seal : rtc_seal)(t->writes.key, nonce, out, 5, out + 5, size + 1, out + 5);
    t->writes.sequence++;
    t->send(t->user, out, 5 + size + 1 + 16);
}

static void put_handshake(rtc_pinned *t, uint8_t *message, const size_t size)
{
    rtc_put24(message + 1, (uint32_t)(size - 4));
    rtc_sha256_add(&t->transcript, message, size);
    put_record(t, HANDSHAKE, message, size);
}

// ---------------------------------------------------------------------------
// The handshake

static bool say_hello(rtc_pinned *t)
{
    static const char name[] = "purrlay-udp"; // The relay reads none: its certificate is known by its digest
    uint8_t m[256] = {CLIENT_HELLO}, public_key[65];
    size_t n = 4;
    if (!rtc_p256_keys(t->private_key, public_key)) return false;
    rtc_put16(m + n, 0x0303);
    if (!rtc_random(m + n + 2, 32)) return false;
    n += 34;
    m[n++] = 0; // No session
    rtc_put16(m + n, 4);
    rtc_put16(m + n + 2, CHACHA20_POLY1305_SHA256);
    rtc_put16(m + n + 4, AES_128_GCM_SHA256);
    n += 6;
    m[n++] = 1; // Compression: none
    m[n++] = 0;
    const size_t extensions = n;
    n += 2;
    // server_name
    const size_t length = sizeof name - 1;
    rtc_put16(m + n, 0);
    rtc_put16(m + n + 2, (uint32_t)length + 5);
    rtc_put16(m + n + 4, (uint32_t)length + 3);
    m[n + 6] = 0;
    rtc_put16(m + n + 7, (uint32_t)length);
    memcpy(m + n + 9, name, length);
    n += 9 + length;
    // supported_groups, signature_algorithms, supported_versions
    static const uint8_t fixed[] = {0, 10, 0, 4, 0, 2, 0, SECP256R1,
                                    0, 13, 0, 6, 0, 4, RSA_PSS_SHA256 >> 8, RSA_PSS_SHA256 & 0xff,
                                    RSA_PKCS1_SHA256 >> 8, RSA_PKCS1_SHA256 & 0xff,
                                    0, 43, 0, 3, 2, 0x03, 0x04};
    memcpy(m + n, fixed, sizeof fixed);
    n += sizeof fixed;
    // key_share
    rtc_put16(m + n, 51);
    rtc_put16(m + n + 2, 2 + 4 + 65);
    rtc_put16(m + n + 4, 4 + 65);
    rtc_put16(m + n + 6, SECP256R1);
    rtc_put16(m + n + 8, 65);
    memcpy(m + n + 10, public_key, 65);
    n += 10 + 65;
    rtc_put16(m + extensions, (uint32_t)(n - extensions - 2));
    put_handshake(t, m, n);
    t->expects = SERVER_HELLO;
    return true;
}

// Both sides' keys for the rest of the handshake, and what the match's own come from
static bool hear_hello(rtc_pinned *t, const uint8_t *m, const size_t size)
{
    // A server that wants another key share says so with this instead of its random number (4.1.3)
    static const uint8_t retry[8] = {0xcf, 0x21, 0xad, 0x74, 0xe5, 0x9a, 0x61, 0x11};
    if (size < 4 + 2 + 32 + 1 || memcmp(m + 6, retry, sizeof retry) == 0) return false;
    size_t at = 4 + 34;
    at += 1u + m[at]; // The session it says back
    if (size < at + 5 || m[at + 2] != 0) return false;
    const uint32_t cipher = rtc_get16(m + at);
    if (cipher != CHACHA20_POLY1305_SHA256 && cipher != AES_128_GCM_SHA256) return false;
    t->reads.aes = t->writes.aes = cipher == AES_128_GCM_SHA256;
    const size_t end = at + 5 + rtc_get16(m + at + 3);
    at += 5;
    if (end != size) return false;
    const uint8_t *share = NULL;
    bool version = false;
    while (at + 4 <= end) {
        const uint32_t kind = rtc_get16(m + at), length = rtc_get16(m + at + 2);
        at += 4;
        if (length > end - at) return false;
        if (kind == 43) version = length == 2 && rtc_get16(m + at) == 0x0304;
        if (kind == 51 && length == 4 + 65 && rtc_get16(m + at) == SECP256R1 && rtc_get16(m + at + 2) == 65) share = m + at + 4;
        at += length;
    }
    if (at != end || !version || !share) return false;
    uint8_t shared[32], hash[32], empty[32], secret[32], derived[32];
    static const uint8_t zeros[32];
    if (!rtc_p256_ecdh(t->private_key, share, shared)) return false;
    wipe(t->private_key, sizeof t->private_key);
    transcript_hash(t, hash);
    rtc_sha256_of("", 0, empty);
    hmac(zeros, zeros, 32, secret); // The early secret, of no key shared before
    expand(secret, "derived", empty, 32, derived, 32);
    hmac(derived, shared, 32, secret); // The handshake's
    uint8_t ours[32], theirs[32];
    expand(secret, "c hs traffic", hash, 32, ours, 32);
    expand(secret, "s hs traffic", hash, 32, theirs, 32);
    use(&t->writes, ours);
    use(&t->reads, theirs);
    expand(secret, "derived", empty, 32, derived, 32);
    hmac(derived, zeros, 32, t->master);
    wipe(shared, sizeof shared);
    wipe(secret, sizeof secret);
    wipe(derived, sizeof derived);
    wipe(ours, sizeof ours);
    wipe(theirs, sizeof theirs);
    return true;
}

static bool hear_certificate(rtc_pinned *t, const uint8_t *m, const size_t size)
{
    if (size < 4 + 1 + 3 + 3 || m[4] != 0) return false;
    const size_t list = rtc_get24(m + 5), length = rtc_get24(m + 8);
    if (list != size - 8 || length + 5 > list) return false;
    uint8_t digest[32];
    rtc_sha256_of(m + 11, length, digest);
    if (!same(digest, t->pin, 32)) {
        rtc_debug("tls 1.3: the certificate isn't the one the ticket names");
        return false;
    }
    return rtc_cert_rsa(m + 11, length, &t->server);
}

static bool hear_verify(rtc_pinned *t, const uint8_t *m, const size_t size)
{
    static const char what[] = "TLS 1.3, server CertificateVerify";
    uint8_t signed_text[64 + sizeof what + 32], hash[32];
    if (size < 8 || rtc_get16(m + 4) != RSA_PSS_SHA256 || rtc_get16(m + 6) != size - 8) return false;
    memset(signed_text, 0x20, 64);
    memcpy(signed_text + 64, what, sizeof what); // With the zero after it
    transcript_hash(t, signed_text + 64 + sizeof what);
    rtc_sha256_of(signed_text, sizeof signed_text, hash);
    return rtc_rsa_pss_verify(&t->server, hash, m + 8, size - 8);
}

static void finished_of(const rtc_pinned *t, const direction *d, uint8_t out[32])
{
    uint8_t key[32], hash[32];
    expand(d->secret, "finished", NULL, 0, key, 32);
    transcript_hash(t, hash);
    hmac(key, hash, 32, out);
    wipe(key, sizeof key);
}

static bool hear_finished(rtc_pinned *t, const uint8_t *m, const size_t size)
{
    uint8_t expected[32], hash[32], ours[32], theirs[32], answer[36] = {FINISHED};
    finished_of(t, &t->reads, expected);
    if (size != 36 || !same(m + 4, expected, 32)) return false;
    rtc_sha256_add(&t->transcript, m, size);
    transcript_hash(t, hash);
    expand(t->master, "c ap traffic", hash, 32, ours, 32);
    expand(t->master, "s ap traffic", hash, 32, theirs, 32);
    finished_of(t, &t->writes, answer + 4);
    put_handshake(t, answer, sizeof answer);
    use(&t->writes, ours);
    use(&t->reads, theirs);
    wipe(t->master, sizeof t->master);
    wipe(ours, sizeof ours);
    wipe(theirs, sizeof theirs);
    t->state = RTC_PINNED_OPEN;
    return true;
}

static bool hear_message(rtc_pinned *t, const uint8_t *m, const size_t size)
{
    if (t->state == RTC_PINNED_OPEN) {
        if (m[0] == NEW_SESSION_TICKET) return true; // Of no use: every connection has a certificate of its own to check
        if (m[0] != KEY_UPDATE || size != 5 || m[4] > 1 || t->message_size != size) return false;
        next_keys(&t->reads);
        if (m[4] == 1) {
            uint8_t answer[5] = {KEY_UPDATE, 0, 0, 1, 0};
            put_record(t, HANDSHAKE, answer, sizeof answer);
            next_keys(&t->writes);
        }
        return true;
    }
    if (m[0] != t->expects) return false;
    bool right = false;
    switch (m[0]) {
    case SERVER_HELLO: // The keys after it change, so it's the last of its record
        rtc_sha256_add(&t->transcript, m, size);
        t->expects = ENCRYPTED_EXTENSIONS;
        return t->message_size == size && hear_hello(t, m, size);
    case ENCRYPTED_EXTENSIONS:
        t->expects = CERTIFICATE;
        right = true;
        break;
    case CERTIFICATE:
        t->expects = CERTIFICATE_VERIFY;
        right = hear_certificate(t, m, size);
        break;
    case CERTIFICATE_VERIFY:
        t->expects = FINISHED;
        right = hear_verify(t, m, size);
        break;
    case FINISHED:
        return t->message_size == size && hear_finished(t, m, size);
    default:
        break;
    }
    rtc_sha256_add(&t->transcript, m, size);
    return right;
}

static bool hear_handshake(rtc_pinned *t, const uint8_t *data, const size_t size)
{
    if (!size || size > sizeof t->message - t->message_size) return false;
    memcpy(t->message + t->message_size, data, size);
    t->message_size += size;
    while (t->message_size >= 4) {
        const size_t whole = 4 + (size_t)rtc_get24(t->message + 1);
        if (whole > sizeof t->message) return false;
        if (t->message_size < whole) break;
        if (!hear_message(t, t->message, whole)) return false;
        t->message_size -= whole;
        memmove(t->message, t->message + whole, t->message_size);
    }
    return true;
}

static bool hear_record(rtc_pinned *t, uint8_t *r, const size_t size)
{
    uint8_t type = r[0];
    uint8_t *data = r + 5;
    size_t length = size - 5;
    // For routers that want to see one, and of no meaning (5)
    if (type == CHANGE_CIPHER_SPEC) return t->state == RTC_PINNED_CONNECTING && length == 1 && data[0] == 1;
    if (t->reads.on) {
        uint8_t nonce[12];
        if (type != APPLICATION_DATA || length < 17) return false;
        nonce_of(&t->reads, nonce);
        if (!(t->reads.aes ? rtc_aes_open : rtc_open)(t->reads.key, nonce, r, 5, data, length, data)) return false;
        t->reads.sequence++;
        length -= 16;
        while (length && data[length - 1] == 0) length--; // Padding
        if (!length) return false;
        type = data[--length];
    }
    if (type == HANDSHAKE) return hear_handshake(t, data, length);
    if (type == ALERT) return false; // A goodbye or a complaint: over either way
    if (type != APPLICATION_DATA || t->state != RTC_PINNED_OPEN || t->message_size) return false;
    if (length) t->hear(t->user, data, length);
    return true;
}

rtc_pinned *rtc_pinned_new(const uint8_t pin[32], const rtc_pinned_bytes send, const rtc_pinned_bytes hear, void *user)
{
    rtc_pinned *t = calloc(1, sizeof *t);
    if (!t) return NULL;
    t->send = send;
    t->hear = hear;
    t->user = user;
    memcpy(t->pin, pin, 32);
    rtc_sha256_init(&t->transcript);
    if (say_hello(t)) return t;
    rtc_pinned_free(t);
    return NULL;
}

int rtc_pinned_state(const rtc_pinned *t)
{
    return t->state;
}

void rtc_pinned_receive(rtc_pinned *t, const void *data, size_t size)
{
    const uint8_t *from = data;
    while (size && t->state != RTC_PINNED_CLOSED) {
        size_t want = t->record_size < 5 ? 5 : 5u + rtc_get16(t->record + 3);
        if (want > sizeof t->record) {
            fail(t, "a record too long");
            return;
        }
        const size_t take = want - t->record_size < size ? want - t->record_size : size;
        memcpy(t->record + t->record_size, from, take);
        t->record_size += take;
        from += take;
        size -= take;
        if (t->record_size < 5 || t->record_size < 5u + rtc_get16(t->record + 3)) continue;
        want = t->record_size;
        t->record_size = 0;
        if (want == 5 || !hear_record(t, t->record, want)) fail(t, "the server closed it, or isn't the one expected");
    }
}

void rtc_pinned_send(rtc_pinned *t, const void *data, const size_t size)
{
    if (t->state == RTC_PINNED_OPEN) put_record(t, APPLICATION_DATA, data, size);
}

void rtc_pinned_free(rtc_pinned *t)
{
    if (!t) return;
    wipe(t, sizeof *t);
    free(t);
}
