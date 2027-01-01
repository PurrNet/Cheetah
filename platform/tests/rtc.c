// The WebRTC stack (platform/src/rtc), piece by piece: crypto against values
// from another implementation (Node's crypto, and RFC 6979's P-256 vectors).

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr_test.h"
#include "arrivals.h"
#include "rtc/rtc.h"

static size_t unhex(const char *text, uint8_t *out)
{
    size_t n = 0;
    for (; text[0] && text[1]; text += 2) {
        unsigned v = 0;
        sscanf(text, "%2x", &v);
        out[n++] = (uint8_t)v;
    }
    return n;
}

static bool same(const uint8_t *got, const char *want)
{
    uint8_t expected[512];
    const size_t n = unhex(want, expected);
    return memcmp(got, expected, n) == 0;
}

// The same bytes Node hashed: i * 7 + 3.
static void pattern(uint8_t *out, const size_t n)
{
    for (size_t i = 0; i < n; i++) out[i] = (uint8_t)(i * 7 + 3);
}

PURR_TEST(rtc_hashes)
{
    static const struct {
        size_t size;
        const char *sha256, *sha1, *md5;
    } cases[] = {
        {0, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "da39a3ee5e6b4b0d3255bfef95601890afd80709",
         "d41d8cd98f00b204e9800998ecf8427e"},
        {3, "6ab0dba1f4f1dfbb37b4f9eeb092c09fca4900ad32bdcd147d8dde35d6c87c35", "4201de9f98cb0a9b8cf52398be7802b55d45266a",
         "c9aee4810523ef8658121b8d492c6b41"},
        {55, "e7313d333c272e639f790978283f9eb392e843d0f29b7016828bb1daa4aac70b", "ddf57317ef34bfee3b6df83d359098930eb278bc",
         "52c0e574e1198de5fe3f8f11440dcb1b"},
        {56, "4324d65f3c103567f5589c710bc08f8523f929a9272e3af36fc968e52abc6c27", "a0d492bb0fc889d0eca3bc137066ab6f4f74f369",
         "46c9907fc908ee68b1e7b8e71286a518"},
        {63, "81c80242132f230c3bd41b3e63bbcff16107339549214a99614ff26664625055", "c55856749bef509bdfe6bfebfc7bf4e793e82132",
         "a62f6d59e837867693f042f5b8f5a236"},
        {64, "39e3d7b6b5d075d37d053ad89b24b41bef4f3c29760c84447cab3f3be1882241", "bede92be29c3874e1b54ddc77988d606fc857a8e",
         "7160b8fb5e9e4023d549c3971fbaeead"},
        {65, "aacca6ff74fdbb296d165a45cecfa04e5127bc008770fbbdd48006f2d2fae95e", "b05a80522b053d6dc7e0a517d0e70212c7dad11f",
         "70bd662e7aefbda85a0f7244167b7897"},
        {1000, "1e9bc38cbf860b9ec31918b065f9b52476c549a782e0e7990bed8ce3868d2371", "4231a8a50a10fa9758db8ec71fdef855b751048a",
         "10046f077f2082ac19676b8079f1cb1a"},
    };
    uint8_t data[1000];
    for (size_t c = 0; c < sizeof cases / sizeof cases[0]; c++) {
        pattern(data, cases[c].size);
        uint8_t out[32];
        rtc_sha256_of(data, cases[c].size, out);
        PURR_CHECK(same(out, cases[c].sha256));
        // In pieces too, split where blocks don't
        rtc_sha256 s;
        rtc_sha256_init(&s);
        const size_t half = cases[c].size / 3;
        rtc_sha256_add(&s, data, half);
        rtc_sha256_add(&s, data + half, cases[c].size - half);
        rtc_sha256_end(&s, out);
        PURR_CHECK(same(out, cases[c].sha256));
        rtc_sha1 s1;
        rtc_sha1_init(&s1);
        rtc_sha1_add(&s1, data, cases[c].size);
        rtc_sha1_end(&s1, out);
        PURR_CHECK(same(out, cases[c].sha1));
        rtc_md5(data, cases[c].size, out);
        PURR_CHECK(same(out, cases[c].md5));
    }
}

PURR_TEST(rtc_hmac_and_prf)
{
    static const struct {
        size_t key;
        const char *sha256, *sha1;
    } cases[] = {
        {20, "ea77c59f75158580c85fbacb06e2880aa53ad73138a0cd11cd4e511608d40366", "50e85c539cb4852acf27a6f399c27f39e40cecbe"},
        {64, "40c50c23a74b01adbf98e9896c9ee0217c4655facc12a6d7ae681a94e7cad088", "d1d6155fd978f9742514461dfe4e29d1e36f63dc"},
        {100, "7c1710ebc8e44e697c29fdc4cc6de3ddb66df5aa94fe2fe0ae330f751bcf2b01", "532fa0b9f45668b4672067384412204fc0c05dfc"},
    };
    uint8_t data[150], key[100];
    pattern(data, sizeof data);
    for (size_t c = 0; c < sizeof cases / sizeof cases[0]; c++) {
        pattern(key, cases[c].key);
        for (size_t i = 0; i < cases[c].key; i++) key[i] ^= 0x55;
        uint8_t out[32];
        rtc_hmac256 h;
        rtc_hmac256_init(&h, key, cases[c].key);
        rtc_hmac256_add(&h, data, sizeof data);
        rtc_hmac256_end(&h, out);
        PURR_CHECK(same(out, cases[c].sha256));
        rtc_hmac1 h1;
        rtc_hmac1_init(&h1, key, cases[c].key);
        rtc_hmac1_add(&h1, data, sizeof data);
        rtc_hmac1_end(&h1, out);
        PURR_CHECK(same(out, cases[c].sha1));
    }

    uint8_t secret[48], seed[64], out[100];
    pattern(secret, sizeof secret);
    pattern(seed, sizeof seed);
    rtc_prf(secret, sizeof secret, "master secret", seed, 20, seed + 20, 44, out, sizeof out);
    PURR_CHECK(same(out, "e310350d417bd405e4e88b7cde891fbb55fdcaa5c1f5884b33f7eaae1970ffa77bd40f2e444bf30e48b120752bf58e04"
                         "1b4e4352c0b9c8dfed9672d9c4d05059963a1a1410cca680c34b6d2769fd8451962116f605f504b69009b3a08f3f2525"
                         "de3aec99"));
}

PURR_TEST(rtc_chacha20_poly1305)
{
    uint8_t key[32], nonce[12], ad[13], text[300], sealed[316], opened[300];
    pattern(key, sizeof key);
    pattern(nonce, sizeof nonce);
    for (size_t i = 0; i < sizeof nonce; i++) nonce[i] ^= 0x33;
    pattern(ad, sizeof ad);
    pattern(text, sizeof text);
    rtc_seal(key, nonce, ad, sizeof ad, text, sizeof text, sealed);
    PURR_CHECK(same(sealed,
                    "f8006bd555535db2a21cad8f2bd4cdbb79710694884f16b1abf21b3b225bfa320605e8fe76457bc31a500c53711d0c85"
                    "8577338c0678f81ca18ab62ca8b2c277c0e0f87a29d6a3f8cae951dae26021be7afeb29cf7f657be4f8feb0b1faa934c"
                    "5048af030bc121c17f1dfc47aa7ed6bc94ed8951740dc8de560ec568ba4dd6f537085eb2e1de4f631318de89d98f0752"
                    "98ed4366f5df60caa5e69c9c12d84daecebd306d75fb52c4a5769525ed5b37e1ac5cab754ff3ae472a353aa8c693be8a"
                    "d6144efa148a57d4ca7a10df4eb83792c72990ca45cf0528f2786b1458f2571d9e7a899209c9aa57d234ae3ae0f97673"
                    "c69c2e4b427f5ef57b9c446884eba1ab6fd603b8fd83040326121b566702cccbf08bd6863f0eccada2d48fca00672baa"
                    "5c9c9e96bb6d8a0a8bc726a3f342e56d3d9a427de48d873cbfc10bd2"));
    PURR_CHECK(rtc_open(key, nonce, ad, sizeof ad, sealed, sizeof sealed, opened));
    PURR_CHECK(memcmp(opened, text, sizeof text) == 0);
    sealed[100] ^= 1; // Tampered: refused
    PURR_CHECK(!rtc_open(key, nonce, ad, sizeof ad, sealed, sizeof sealed, opened));
    sealed[100] ^= 1;
    ad[0] ^= 1;
    PURR_CHECK(!rtc_open(key, nonce, ad, sizeof ad, sealed, sizeof sealed, opened));
}

PURR_TEST(rtc_p256)
{
    uint8_t d[32], e[32], public_key[65], secret[32];
    unhex("0102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f20", d);
    unhex("c9afa9d845ba75166b5c215767b1d6934e50c3db36e89b127b8a622b120f6721", e); // RFC 6979's key

    uint8_t d_public[65], e_public[65];
    unhex("04515c3d6eb9e396b904d3feca7f54fdcd0cc1e997bf375dca515ad0a6c3b4035f4536be3a50f318fbf9a5475902a221502bef0d57e0"
          "8c53b2cc0a56f17d9f9354",
          d_public);
    unhex("0460fed4ba255a9d31c961eb74c6356d68c049b8923b61fa6ce669622e60f29fb67903fe1008b8bc99a41ae9e95628bc64f2f1b20c2d7e"
          "9f5177a3c294d4462299",
          e_public);
    // ECDH both ways, which also proves each public key is right (d times the
    // curve's base point, through e's side)
    PURR_REQUIRE(rtc_p256_ecdh(d, e_public, secret));
    PURR_CHECK(same(secret, "cf551a5f5d50b264e06ee9c4f7f541aa0318be11d12577b3857c8b5c625f935a"));
    PURR_REQUIRE(rtc_p256_ecdh(e, d_public, secret));
    PURR_CHECK(same(secret, "cf551a5f5d50b264e06ee9c4f7f541aa0318be11d12577b3857c8b5c625f935a"));

    // RFC 6979, A.2.5: SHA-256 of "sample", signed deterministically
    uint8_t hash[32], sig[64];
    rtc_sha256_of("sample", 6, hash);
    PURR_REQUIRE(rtc_p256_sign(e, hash, sig));
    PURR_CHECK(same(sig, "efd48b2aacb6a8fd1140dd9cd45e81d69d2c877b56aaf991c34d0ea84eaf3716"
                         "f7cb1c942d657c41d436c7a1b6e29f65f3e900dbb9aff4064dc4ab2f843acda8"));
    PURR_CHECK(rtc_p256_verify(e_public, hash, sig));

    // A signature Node made with d, over SHA-256 of "purr"
    rtc_sha256_of("purr", 4, hash);
    unhex("f67e64f60c66d2ee36b08600e8d1b7e23adf56de817a2661b6d1e4f9d2cddcb845893e72a639e5bc939c197a867fc56ba4215bbd6c5ccc"
          "73d743c31ac5a0a049",
          sig);
    PURR_CHECK(rtc_p256_verify(d_public, hash, sig));
    PURR_CHECK(!rtc_p256_verify(e_public, hash, sig)); // Someone else's key
    sig[5] ^= 1;
    PURR_CHECK(!rtc_p256_verify(d_public, hash, sig));

    // Fresh keys: their own signatures verify, and ECDH agrees
    uint8_t a[32], a_public[65], b[32], b_public[65], s1[32], s2[32];
    PURR_REQUIRE(rtc_p256_keys(a, a_public) && rtc_p256_keys(b, b_public));
    PURR_CHECK(rtc_p256_ecdh(a, b_public, s1) && rtc_p256_ecdh(b, a_public, s2) && memcmp(s1, s2, 32) == 0);
    PURR_CHECK(rtc_p256_sign(a, hash, sig) && rtc_p256_verify(a_public, hash, sig));

    // A point that isn't on the curve is refused
    public_key[0] = 4;
    memcpy(public_key + 1, d_public + 1, 64);
    public_key[64] ^= 1;
    PURR_CHECK(!rtc_p256_ecdh(a, public_key, secret));
}

PURR_TEST(rtc_crcs)
{
    PURR_CHECK(rtc_crc32("123456789", 9) == 0xcbf43926u);
    PURR_CHECK(rtc_crc32c("123456789", 9) == 0xe3069283u);
    uint8_t r[64] = {0};
    PURR_CHECK(rtc_random(r, sizeof r));
    uint8_t any = 0;
    for (size_t i = 0; i < sizeof r; i++) any |= r[i];
    PURR_CHECK(any != 0);
}

PURR_TEST(rtc_certificates)
{
    rtc_identity id;
    PURR_REQUIRE(rtc_identity_new(&id));
    // For a look with other tools: PURR_RTC_CERT=<file> writes it out
    const char *path = getenv("PURR_RTC_CERT");
    FILE *f = path ? fopen(path, "wb") : NULL;
    if (f) {
        fwrite(id.cert, 1, id.cert_size, f);
        fclose(f);
    }
    uint8_t key[65];
    PURR_REQUIRE(rtc_cert_key(id.cert, id.cert_size, key));
    PURR_CHECK(memcmp(key, id.public_key, 65) == 0);
    uint8_t fingerprint[32];
    rtc_sha256_of(id.cert, id.cert_size, fingerprint);
    PURR_CHECK(memcmp(fingerprint, id.fingerprint, 32) == 0);

    // Signatures through DER and back, including ones whose numbers have
    // their top bit set or start with zeros
    uint8_t sig[64], back[64], der[72];
    for (int i = 0; i < 64; i++) sig[i] = (uint8_t)(i * 37);
    sig[0] = 0x80;
    sig[32] = 0;
    sig[33] = 0;
    const size_t n = rtc_sig_to_der(sig, der);
    PURR_REQUIRE(n > 0);
    PURR_CHECK(rtc_sig_from_der(der, n, back) && memcmp(sig, back, 64) == 0);
    PURR_CHECK(!rtc_sig_from_der(der, n - 1, back));

}

// RFC 5769, 2.1: a request with MESSAGE-INTEGRITY and FINGERPRINT
PURR_TEST(rtc_stun_sample_request)
{
    uint8_t message[108];
    const size_t n = unhex("000100582112a442b7e7a701bc34d686fa87dfae802200105354554e207465737420636c69656e74"
                           "002400046e0001ff80290008932ff9b151263b36000600096576746a3a68367659202020"
                           "000800149aeaa70cbfd8cb56781ef2b5b2d3f249c1b571a280280004e57a3bcf",
                           message);
    PURR_REQUIRE(n == sizeof message);
    rtc_stun m;
    PURR_REQUIRE(rtc_stun_parse(message, n, &m));
    PURR_CHECK(m.type == RTC_STUN_BINDING_REQUEST && m.priority == 0x6e0001ffu && m.controlled);
    PURR_CHECK(m.username.size == 9 && memcmp(m.username.data, "evtj:h6vY", 9) == 0);
    PURR_CHECK(rtc_stun_check(&m, "VOkJxbRl1RmTxUk/WvJxBt", 22));
    PURR_CHECK(!rtc_stun_check(&m, "VOkJxbRl1RmTxUk/WvJxBu", 22));

    // Written by us, read back
    uint8_t out[200];
    rtc_stun_writer w;
    rtc_stun_begin(&w, out, sizeof out, RTC_STUN_BINDING_SUCCESS, m.id);
    rtc_stun_attr_addr(&w, RTC_STUN_XOR_MAPPED_ADDRESS, (rtc_addr){0xc0a80105u, 32853});
    rtc_stun_integrity(&w, "secret", 6);
    rtc_stun_fingerprint(&w);
    PURR_REQUIRE(!w.overflow);
    rtc_stun back;
    PURR_REQUIRE(rtc_stun_parse(out, w.size, &back));
    PURR_CHECK(back.has_mapped && back.mapped.ip == 0xc0a80105u && back.mapped.port == 32853);
    PURR_CHECK(rtc_stun_check(&back, "secret", 6));
    out[w.size - 1] ^= 1; // A broken FINGERPRINT fails the check too
    PURR_REQUIRE(rtc_stun_parse(out, w.size, &back));
    PURR_CHECK(!rtc_stun_check(&back, "secret", 6));
}

PURR_TEST(rtc_json)
{
    static const char text[] = " {\"relay\": 1, \"ice\": [{\"urls\": [\"stun:a:3478\", \"turn:b:3478?transport=udp\"]},"
                               " {\"urls\": \"stun:c\", \"username\": \"u\\\"s\\n\\u00e9\"}], \"nested\": {\"x\": [1, {}]},"
                               " \"from\": 3} ";
    const rtc_json m = rtc_json_of(text, sizeof text - 1);
    PURR_REQUIRE(m.text != NULL);
    double n = 0;
    PURR_CHECK(rtc_json_number(rtc_json_get(m, "relay"), &n) && n == 1);
    PURR_CHECK(rtc_json_number(rtc_json_get(m, "from"), &n) && n == 3);
    PURR_CHECK(rtc_json_get(m, "missing").text == NULL);
    const rtc_json ice = rtc_json_get(m, "ice");
    const char *at = NULL;
    rtc_json server;
    int servers = 0;
    char s[64];
    while (rtc_json_next(ice, &at, &server)) {
        servers++;
        const rtc_json urls = rtc_json_get(server, "urls");
        if (servers == 1) {
            const char *u = NULL;
            rtc_json url;
            PURR_CHECK(rtc_json_next(urls, &u, &url) && rtc_json_string(url, s, sizeof s) && strcmp(s, "stun:a:3478") == 0);
            PURR_CHECK(rtc_json_next(urls, &u, &url) && rtc_json_string(url, s, sizeof s)
                       && strcmp(s, "turn:b:3478?transport=udp") == 0);
            PURR_CHECK(!rtc_json_next(urls, &u, &url));
        } else {
            PURR_CHECK(rtc_json_string(urls, s, sizeof s) && strcmp(s, "stun:c") == 0);
            PURR_CHECK(rtc_json_string(rtc_json_get(server, "username"), s, sizeof s)
                       && strcmp(s, "u\"s\n\xc3\xa9") == 0);
        }
    }
    PURR_CHECK(servers == 2);
    PURR_CHECK(rtc_json_of("{\"a\": ", 6).text == NULL); // Cut short

    char buffer[64];
    rtc_text t = {buffer, 0, sizeof buffer, false};
    rtc_text_put(&t, "{\"sdp\":");
    rtc_text_json_string(&t, "v=0\r\n\"quoted\"");
    rtc_text_put(&t, "}");
    PURR_CHECK(!t.overflow && strcmp(buffer, "{\"sdp\":\"v=0\\r\\n\\\"quoted\\\"\"}") == 0);
    const rtc_json back = rtc_json_of(buffer, t.size);
    PURR_CHECK(rtc_json_string(rtc_json_get(back, "sdp"), s, sizeof s) && strcmp(s, "v=0\r\n\"quoted\"") == 0);
}

PURR_TEST(rtc_sdp)
{
    // What Chrome writes for a data channel (its candidate lines shortened)
    static const char chrome[] = "v=0\r\no=- 4611731400430051336 2 IN IP4 127.0.0.1\r\ns=-\r\nt=0 0\r\n"
                                 "a=group:BUNDLE 0\r\na=extmap-allow-mixed\r\na=msid-semantic: WMS\r\n"
                                 "m=application 9 UDP/DTLS/SCTP webrtc-datachannel\r\nc=IN IP4 0.0.0.0\r\n"
                                 "a=candidate:1467250027 1 udp 2122260223 192.168.1.5 46243 typ host generation 0\r\n"
                                 "a=candidate:23456 1 udp 2122194687 7ab3c5e1-2d44.local 51234 typ host generation 0\r\n"
                                 "a=candidate:842163049 1 udp 1686052607 203.0.113.4 46243 typ srflx raddr 192.168.1.5 "
                                 "rport 46243 generation 0\r\n"
                                 "a=ice-ufrag:SZzk\r\na=ice-pwd:CZjoUwvw/U4XnFw95ItXGrfQ\r\na=ice-options:trickle\r\n"
                                 "a=fingerprint:sha-256 7B:8B:F0:65:5F:78:E2:51:3B:AC:6F:F3:3F:46:1B:35:DC:B8:5F:64:1A:"
                                 "24:C2:43:F0:A1:58:D0:A1:2C:19:08\r\n"
                                 "a=setup:actpass\r\na=mid:0\r\na=sctp-port:5000\r\na=max-message-size:262144\r\n";
    rtc_description d;
    PURR_REQUIRE(rtc_sdp_parse(chrome, &d));
    PURR_CHECK(strcmp(d.ufrag, "SZzk") == 0 && strcmp(d.pwd, "CZjoUwvw/U4XnFw95ItXGrfQ") == 0);
    PURR_CHECK(d.fingerprint[0] == 0x7b && d.fingerprint[31] == 0x08);
    PURR_CHECK(d.setup == RTC_SETUP_ACTPASS && strcmp(d.mid, "0") == 0 && d.sctp_port == 5000);
    PURR_REQUIRE(d.candidate_count == 2); // Not the .local one: its checks will show where it is
    PURR_CHECK(d.candidates[0].addr.ip == 0xc0a80105u && d.candidates[0].addr.port == 46243);
    PURR_CHECK(d.candidates[1].type == RTC_SRFLX && d.candidates[1].priority == 1686052607u);

    // Ours, read back
    char buffer[2048];
    rtc_text t = {buffer, 0, sizeof buffer, false};
    d.setup = RTC_SETUP_ACTIVE;
    rtc_sdp_write(&t, &d, 42);
    PURR_REQUIRE(!t.overflow);
    rtc_description back;
    PURR_REQUIRE(rtc_sdp_parse(buffer, &back));
    PURR_CHECK(strcmp(back.ufrag, d.ufrag) == 0 && strcmp(back.pwd, d.pwd) == 0);
    PURR_CHECK(memcmp(back.fingerprint, d.fingerprint, 32) == 0 && back.setup == RTC_SETUP_ACTIVE);
    PURR_CHECK(back.candidate_count == 2 && rtc_addr_equal(back.candidates[1].addr, d.candidates[1].addr));
}

// Two agents on this machine find each other and carry datagrams both ways.
PURR_TEST(rtc_ice_on_this_machine)
{
    const rtc_ice_config none = {0};
    rtc_ice a, b;
    PURR_REQUIRE(rtc_ice_start(&a, true, &none) && rtc_ice_start(&b, false, &none));
    rtc_ice_set_remote(&a, b.ufrag, b.pwd, rtc_now());
    rtc_ice_set_remote(&b, a.ufrag, a.pwd, rtc_now());
    rtc_candidate c;
    while (rtc_ice_next_local(&a, &c)) rtc_ice_add_remote(&b, &c);
    while (rtc_ice_next_local(&b, &c)) rtc_ice_add_remote(&a, &c);
    // And each on loopback, for machines without a network
    rtc_candidate loop = {{0x7f000001u, rtc_socket_port(a.socket)}, 2130706431u, RTC_HOST, "9"};
    rtc_ice_add_remote(&b, &loop);
    loop.addr.port = rtc_socket_port(b.socket);
    rtc_ice_add_remote(&a, &loop);

    uint8_t got[64];
    bool a_got = false, b_got = false;
    const double start = rtc_now();
    while (rtc_now() - start < 5.0 && !(a_got && b_got)) {
        const double now = rtc_now();
        rtc_ice_update(&a, now);
        rtc_ice_update(&b, now);
        size_t n;
        while ((n = rtc_ice_receive(&a, now, got, sizeof got)) != 0) a_got |= n == 4 && memcmp(got, "pong", 4) == 0;
        while ((n = rtc_ice_receive(&b, now, got, sizeof got)) != 0) b_got |= n == 4 && memcmp(got, "ping", 4) == 0;
        rtc_ice_send(&a, "ping", 4);
        rtc_ice_send(&b, "pong", 4);
    }
    PURR_CHECK(a.state == RTC_ICE_CONNECTED && b.state == RTC_ICE_CONNECTED);
    PURR_CHECK(a_got && b_got);
    rtc_ice_close(&a);
    rtc_ice_close(&b);
}

// A UDP socket of the test's own, read as ICE reads its (arrivals.h).
typedef struct plain_socket {
    rtc_socket socket;
    purr_arrivals *arrivals;
} plain_socket;

static bool plain_open(plain_socket *s)
{
    s->socket = rtc_udp_open();
    s->arrivals = s->socket == RTC_NO_SOCKET ? NULL : purr_arrivals_start((uintptr_t)s->socket, 65536u, 0u);
    return s->arrivals != NULL;
}

static void plain_close(plain_socket *s)
{
    purr_arrivals_stop(s->arrivals);
    rtc_socket_close(s->socket);
}

// An answer to a check counts for its pair only from the address the check
// went to (RFC 8445, 7.2.5.2.1). The other side has two sockets here. The
// agent checks the first, and its check is answered, with its transaction and
// the right password, from the second: what's sent to the first arrives, but
// what comes back comes from elsewhere, so that's no pair to use. Answered by
// the first itself, it is.
PURR_TEST(rtc_ice_an_answer_counts_from_where_the_check_went)
{
    const rtc_ice_config none = {0};
    static const char pwd[] = "theirpasswordtheirpasswd";
    rtc_ice agent;
    plain_socket first, second;
    PURR_REQUIRE(rtc_ice_start(&agent, true, &none) && plain_open(&first) && plain_open(&second));
    rtc_ice_set_remote(&agent, "them", pwd, rtc_now());
    const rtc_candidate there = {{0x7f000001u, rtc_socket_port(first.socket)}, 2130706431u, RTC_HOST, "1"};
    rtc_ice_add_remote(&agent, &there);

    // The agent's check, as the first socket gets it
    uint8_t datagram[512], got[64];
    rtc_addr from = {0};
    size_t n = 0;
    double arrived = 0.0;
    double start = rtc_now();
    while (rtc_now() - start < 10.0 && !n) {
        rtc_ice_update(&agent, rtc_now());
        n = purr_arrivals_next(first.arrivals, &from.ip, &from.port, datagram, sizeof datagram, &arrived);
    }
    rtc_stun check;
    PURR_REQUIRE(n && rtc_stun_parse(datagram, n, &check) && check.type == RTC_STUN_BINDING_REQUEST);
    PURR_REQUIRE(agent.pair_count == 1 && agent.pairs[0].state == RTC_PAIR_IN_PROGRESS);

    uint8_t answer[128];
    rtc_stun_writer w;
    rtc_stun_begin(&w, answer, sizeof answer, RTC_STUN_BINDING_SUCCESS, check.id);
    rtc_stun_attr_addr(&w, RTC_STUN_XOR_MAPPED_ADDRESS, from);
    rtc_stun_integrity(&w, pwd, strlen(pwd));
    rtc_stun_fingerprint(&w);
    PURR_REQUIRE(!w.overflow);

    // From the second socket: read, and the pair is no way to them
    rtc_udp_send(second.socket, from, answer, w.size);
    start = rtc_now();
    while (rtc_now() - start < 10.0 && agent.selected < 0 && agent.pairs[0].state == RTC_PAIR_IN_PROGRESS) {
        rtc_ice_receive(&agent, rtc_now(), got, sizeof got);
    }
    PURR_CHECK(agent.selected < 0 && agent.state != RTC_ICE_CONNECTED);
    PURR_CHECK(agent.pairs[0].state == RTC_PAIR_FAILED);

    // From the first: it's the pair in use
    rtc_udp_send(first.socket, from, answer, w.size);
    start = rtc_now();
    while (rtc_now() - start < 10.0 && agent.selected < 0) rtc_ice_receive(&agent, rtc_now(), got, sizeof got);
    PURR_CHECK(agent.selected == 0 && agent.state == RTC_ICE_CONNECTED);
    PURR_CHECK(agent.pairs[0].state == RTC_PAIR_SUCCEEDED);

    rtc_ice_close(&agent);
    plain_close(&first);
    plain_close(&second);
}

// A check of theirs can come before their description does. It's answered,
// which takes our own password, and the check back, which is signed with
// theirs, goes as soon as that's there (RFC 8445, 7.3.1.4): not in its pair's
// turn, behind the addresses their description says they're at. Here the
// check comes from one socket, and their description then names another,
// which ranks higher. Time stands still throughout, so only one check ever
// goes in turn, to the one named: the one their check came from only gets its
// check if it goes out of turn.
PURR_TEST(rtc_ice_checks_back_once_it_has_their_password)
{
    const rtc_ice_config none = {0};
    static const char pwd[] = "theirpasswordtheirpasswd";
    rtc_ice agent;
    plain_socket named, found; // Where their description says they are, and where their check comes from
    PURR_REQUIRE(rtc_ice_start(&agent, true, &none) && plain_open(&named) && plain_open(&found));
    const double now = rtc_now();

    // Their check, signed with the agent's password, before the agent has anything of theirs
    static const uint8_t id[12] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    char username[32];
    snprintf(username, sizeof username, "%s:them", agent.ufrag);
    uint8_t check[256];
    rtc_stun_writer w;
    rtc_stun_begin(&w, check, sizeof check, RTC_STUN_BINDING_REQUEST, id);
    rtc_stun_attr(&w, RTC_STUN_USERNAME, username, strlen(username));
    rtc_stun_attr32(&w, RTC_STUN_PRIORITY, 110u << 24 | 65535u << 8 | 255u); // A peer-reflexive candidate's
    rtc_stun_attr64(&w, RTC_STUN_ICE_CONTROLLED, 1);
    rtc_stun_integrity(&w, agent.pwd, strlen(agent.pwd));
    rtc_stun_fingerprint(&w);
    PURR_REQUIRE(!w.overflow);
    rtc_udp_send(found.socket, (rtc_addr){0x7f000001u, rtc_socket_port(agent.socket)}, check, w.size);

    // Answered: the agent read it, and knows the pair, which it can't check yet
    uint8_t datagram[512], got[64];
    rtc_addr from = {0};
    size_t n = 0;
    double arrived = 0.0;
    double start = rtc_now();
    while (rtc_now() - start < 10.0 && !n) {
        rtc_ice_update(&agent, now);
        rtc_ice_receive(&agent, now, got, sizeof got);
        n = purr_arrivals_next(found.arrivals, &from.ip, &from.port, datagram, sizeof datagram, &arrived);
    }
    rtc_stun m;
    PURR_REQUIRE(n && rtc_stun_parse(datagram, n, &m) && m.type == RTC_STUN_BINDING_SUCCESS);
    PURR_CHECK(memcmp(m.id, id, 12) == 0 && rtc_stun_check(&m, agent.pwd, strlen(agent.pwd)));
    PURR_REQUIRE(agent.pair_count == 1 && agent.pairs[0].state == RTC_PAIR_WAITING);

    // Their description: the check back goes with their password
    rtc_ice_set_remote(&agent, "them", pwd, now);
    const rtc_candidate there = {{0x7f000001u, rtc_socket_port(named.socket)}, 2130706431u, RTC_HOST, "1"};
    rtc_ice_add_remote(&agent, &there);
    PURR_REQUIRE(agent.pair_count == 2 && agent.pairs[1].priority > agent.pairs[0].priority);
    PURR_CHECK(agent.pairs[0].state == RTC_PAIR_IN_PROGRESS);

    // Each socket gets its check: the one named in its turn, and the other out of it
    uint8_t in_turn[512];
    size_t to_named = 0, to_found = 0;
    start = rtc_now();
    while (rtc_now() - start < 10.0 && !(to_named && to_found)) {
        rtc_ice_update(&agent, now);
        rtc_ice_receive(&agent, now, got, sizeof got);
        if (!to_named) to_named = purr_arrivals_next(named.arrivals, &from.ip, &from.port, in_turn, sizeof in_turn, &arrived);
        if (!to_found) to_found = purr_arrivals_next(found.arrivals, &from.ip, &from.port, datagram, sizeof datagram, &arrived);
    }
    PURR_CHECK(to_named != 0);
    PURR_REQUIRE(to_found && rtc_stun_parse(datagram, to_found, &m) && m.type == RTC_STUN_BINDING_REQUEST);
    PURR_CHECK(rtc_stun_check(&m, pwd, strlen(pwd)));
    PURR_CHECK(agent.pairs[0].tries == 1 && agent.pairs[1].tries == 1); // Once each: nothing went again
    PURR_CHECK(agent.selected < 0);

    rtc_ice_close(&agent);
    plain_close(&named);
    plain_close(&found);
}

// DTLS between our client and our server, over a wire that loses datagrams.
typedef struct wire {
    uint8_t datagrams[64][2048];
    size_t sizes[64];
    int count;
    int sent;
    int lose_every; // Every nth datagram is lost; 0 for none
    char got[64];   // Application data received
} wire;

static void wire_send(void *user, const void *data, const size_t size)
{
    wire *w = user;
    w->sent++;
    if (w->lose_every && w->sent % w->lose_every == 0) return;
    if (w->count < 64 && size <= sizeof w->datagrams[0]) {
        memcpy(w->datagrams[w->count], data, size);
        w->sizes[w->count++] = size;
    }
}

static void wire_data(void *user, const void *data, const size_t size)
{
    wire *w = user;
    snprintf(w->got, sizeof w->got, "%.*s", (int)size, (const char *)data);
}

// What `from` sent, into `to`.
static void deliver(wire *from, rtc_dtls *to, const double now)
{
    for (int i = 0; i < from->count; i++) rtc_dtls_receive(to, from->datagrams[i], from->sizes[i], now);
    from->count = 0;
}

static void dtls_pair(const int lose_every)
{
    rtc_identity client_id, server_id;
    PURR_REQUIRE(rtc_identity_new(&client_id) && rtc_identity_new(&server_id));
    wire to_server = {.lose_every = lose_every}, to_client = {.lose_every = lose_every};
    rtc_dtls client, server;
    double now = 0.0;
    // Each sends to the other's wire; each wire records what arrives for its end
    PURR_REQUIRE(rtc_dtls_start(&server, false, &server_id, client_id.fingerprint, wire_send, wire_data, &to_client, now));
    PURR_REQUIRE(rtc_dtls_start(&client, true, &client_id, server_id.fingerprint, wire_send, wire_data, &to_server, now));
    for (int step = 0; step < 400 && !(client.state == RTC_DTLS_OPEN && server.state == RTC_DTLS_OPEN); step++) {
        now += 0.05;
        deliver(&to_server, &server, now);
        deliver(&to_client, &client, now);
        rtc_dtls_update(&client, now);
        rtc_dtls_update(&server, now);
    }
    PURR_REQUIRE(client.state == RTC_DTLS_OPEN && server.state == RTC_DTLS_OPEN);
    PURR_CHECK(memcmp(client.master, server.master, 48) == 0);
    PURR_CHECK(client.srtp && server.srtp); // Without which PurrLay's gateway ends the handshake
    to_server.lose_every = to_client.lose_every = 0;
    rtc_dtls_send(&client, "hello", 5);
    rtc_dtls_send(&server, "world", 5);
    // The wires hold what each end sent; each end's `got` is filled by the other's
    deliver(&to_server, &server, now);
    deliver(&to_client, &client, now);
    PURR_CHECK(strcmp(to_client.got, "hello") == 0); // The server's data callback writes into its user: to_client
    PURR_CHECK(strcmp(to_server.got, "world") == 0);
}

PURR_TEST(rtc_dtls_handshake)
{
    dtls_pair(0);
}

PURR_TEST(rtc_dtls_handshake_losing_datagrams)
{
    dtls_pair(3);
}

// SCTP between two of ours, over a wire that loses packets: the association,
// the channel's open and ack, then messages one way and the other, big ones
// in pieces too.
typedef struct sctp_end {
    rtc_sctp sctp;
    struct sctp_end *other;
    uint8_t packets[256][1500];
    size_t sizes[256];
    int count;
    int sent;
    int lose_every;
    bool (*never)(const uint8_t *packet, size_t size); // Packets of its own that never arrive
    bool as_chrome; // It acknowledges a channel's open in no order
    int messages;
    size_t last_size;
    int came[RTC_SCTP_CHANNELS]; // Messages of each channel...
    uint32_t next[RTC_SCTP_CHANNELS]; // ...and the number the next in order has, by the first four bytes of each
    int out_of_order;
} sctp_end;

static const rtc_channel like_udp[] = {{"purr", false, false}};
static const rtc_channel gateway_channels[] = {{"purr-0", false, true}, {"purr-1", false, false}, {"purr-2", true, true}, {"purr-4", false, false}};

// What an SCTP packet of ours is: each has one chunk, whose type is its 13th
// byte. The channel's own messages (its open, 3, and the acknowledgement, 2)
// are DATA with protocol 50, after the chunk's TSN, stream and sequence number.
static bool sctp_cookie_ack(const uint8_t *packet, const size_t size)
{
    return size >= 16 && packet[12] == 11;
}

static bool sctp_channel_message(const uint8_t *packet, const size_t size, const uint8_t message)
{
    return size >= 29 && packet[12] == 0 && rtc_get32(packet + 24) == 50 && packet[28] == message;
}

static bool sctp_channel_open(const uint8_t *packet, const size_t size)
{
    return sctp_channel_message(packet, size, 3);
}

static bool sctp_channel_ack(const uint8_t *packet, const size_t size)
{
    return sctp_channel_message(packet, size, 2);
}

static void sctp_wire(void *user, const void *data, const size_t size)
{
    sctp_end *e = user;
    e->sent++;
    if (e->lose_every && e->sent % e->lose_every == 0) return;
    if (e->never && e->never(data, size)) return;
    if (e->other->count < 256) {
        uint8_t *packet = e->other->packets[e->other->count];
        memcpy(packet, data, size);
        if (e->as_chrome && sctp_channel_ack(data, size)) {
            packet[13] |= 4;
            memset(packet + 8, 0, 4);
            const uint32_t crc = rtc_crc32c(packet, size);
            for (int k = 0; k < 4; k++) packet[8 + k] = (uint8_t)(crc >> (8 * k));
        }
        e->other->sizes[e->other->count++] = size;
    }
}

static void sctp_message(void *user, const int channel, const void *data, const size_t size)
{
    sctp_end *e = user;
    e->messages++;
    e->last_size = size;
    e->came[channel]++;
    if (size >= 4 && rtc_get32(data) != e->next[channel]) e->out_of_order++;
    if (size >= 4) e->next[channel] = rtc_get32(data) + 1;
}

static void sctp_run(sctp_end *a, sctp_end *b, double *now, const int steps)
{
    for (int i = 0; i < steps; i++) {
        *now += 0.01;
        for (int k = 0; k < a->count; k++) rtc_sctp_receive(&a->sctp, a->packets[k], a->sizes[k], *now);
        a->count = 0;
        for (int k = 0; k < b->count; k++) rtc_sctp_receive(&b->sctp, b->packets[k], b->sizes[k], *now);
        b->count = 0;
        rtc_sctp_update(&a->sctp, *now);
        rtc_sctp_update(&b->sctp, *now);
    }
}

PURR_TEST(rtc_sctp_channel)
{
    static sctp_end a, b;
    memset(&a, 0, sizeof a);
    memset(&b, 0, sizeof b);
    a.other = &b;
    b.other = &a;
    a.lose_every = 5;
    double now = 0.0;
    rtc_sctp_start(&a.sctp, true, 5000, like_udp, 1, sctp_wire, sctp_message, &a, now);
    rtc_sctp_start(&b.sctp, false, 5000, like_udp, 1, sctp_wire, sctp_message, &b, now);
    rtc_sctp_open(&a.sctp, 0, now); // The one who joins opens it
    sctp_run(&a, &b, &now, 300);
    PURR_REQUIRE(a.sctp.state == RTC_SCTP_OPEN && b.sctp.state == RTC_SCTP_OPEN);
    PURR_REQUIRE(a.sctp.channel && b.sctp.channel);

    uint8_t message[1200] = {1, 2, 3};
    for (int i = 0; i < 100; i++) {
        rtc_sctp_send(&a.sctp, 0, message, 1200, now);
        rtc_sctp_send(&b.sctp, 0, message, 20, now);
        sctp_run(&a, &b, &now, 1);
    }
    sctp_run(&a, &b, &now, 100);
    // One in five of a's packets is lost, and never sent again
    PURR_CHECK(b.messages >= 70 && b.messages <= 90);
    PURR_CHECK(a.messages == 100);
    PURR_CHECK(b.last_size == 1200 && a.last_size == 20);
    // Nothing stays waiting: what a gave up on, b stopped waiting for
    PURR_CHECK(b.sctp.cumulative == a.sctp.next_tsn - 1);
    PURR_CHECK(a.sctp.sent_count == 0);
}

// Chrome acknowledges the open of a channel with no order in no order either, before which the channel isn't open here
PURR_TEST(rtc_sctp_channel_acknowledged_as_chrome_does)
{
    static sctp_end a, b;
    memset(&a, 0, sizeof a);
    memset(&b, 0, sizeof b);
    a.other = &b;
    b.other = &a;
    b.as_chrome = true;
    double now = 0.0;
    rtc_sctp_start(&a.sctp, false, 5000, like_udp, 1, sctp_wire, sctp_message, &a, now);
    rtc_sctp_start(&b.sctp, true, 5000, like_udp, 1, sctp_wire, sctp_message, &b, now);
    rtc_sctp_open(&a.sctp, 1, now);
    sctp_run(&a, &b, &now, 100);
    PURR_REQUIRE(a.sctp.channel && b.sctp.channel);
    const uint8_t message[40] = {0};
    rtc_sctp_send(&a.sctp, 0, message, sizeof message, now);
    rtc_sctp_send(&b.sctp, 0, message, sizeof message, now);
    sctp_run(&a, &b, &now, 50);
    PURR_CHECK(a.messages == 1 && b.messages == 1);
    rtc_sctp_free(&a.sctp);
    rtc_sctp_free(&b.sctp);
}

// The four channels of PurrLay's gateway, where one in five packets of each side is lost: every message of the reliable
// ones comes, those of the ordered one in their order, and those of the others that are lost aren't sent again.
PURR_TEST(rtc_sctp_reliable_channels)
{
    static sctp_end a, b;
    memset(&a, 0, sizeof a);
    memset(&b, 0, sizeof b);
    a.other = &b;
    b.other = &a;
    a.lose_every = 5;
    b.lose_every = 5;
    double now = 0.0;
    rtc_sctp_start(&a.sctp, false, 5000, gateway_channels, 4, sctp_wire, sctp_message, &a, now);
    // The side that hears of them only needs their number: how each goes comes with its open
    static const rtc_channel some[4] = {{"", false, false}, {"", false, false}, {"", false, false}, {"", false, false}};
    rtc_sctp_start(&b.sctp, true, 5000, some, 4, sctp_wire, sctp_message, &b, now);
    rtc_sctp_open(&a.sctp, 1, now);
    sctp_run(&a, &b, &now, 300);
    PURR_REQUIRE(a.sctp.channel && b.sctp.channel);
    int at[4] = {-1, -1, -1, -1}; // Of each of a's channels, its place among b's: opens may overtake each other
    for (int i = 0; i < 4; i++) {
        for (int k = 0; k < 4; k++) {
            if (b.sctp.channels[k].stream != a.sctp.channels[i].stream) continue;
            at[i] = k;
            PURR_CHECK(strcmp(b.sctp.channels[k].label, gateway_channels[i].label) == 0);
            PURR_CHECK(b.sctp.channels[k].ordered == gateway_channels[i].ordered);
            PURR_CHECK(b.sctp.channels[k].reliable == gateway_channels[i].reliable);
        }
        PURR_REQUIRE(at[i] >= 0);
        PURR_CHECK(a.sctp.channels[i].stream == 1 + 2 * i);
    }

    uint8_t message[RTC_MESSAGE_MOST] = {0};
    for (uint32_t i = 0; i < 200; i++) {
        rtc_put32(message, i);
        for (int k = 0; k < 4; k++) {
            rtc_sctp_send(&a.sctp, k, message, k == 2 ? sizeof message : 40, now);
            rtc_sctp_send(&b.sctp, at[k], message, 40, now);
        }
        sctp_run(&a, &b, &now, 1);
    }
    sctp_run(&a, &b, &now, 300);
    PURR_CHECK(b.came[at[0]] == 200 && b.came[at[2]] == 200 && a.came[0] == 200 && a.came[2] == 200);
    PURR_CHECK(b.next[at[2]] == 200 && a.next[2] == 200);
    PURR_CHECK(b.came[at[3]] < 200 && b.came[at[3]] > 120 && a.came[3] < 200 && a.came[3] > 120);
    PURR_CHECK(a.sctp.sent_count == 0 && b.sctp.sent_count == 0);
    PURR_CHECK(!a.sctp.held && !b.sctp.held && !a.sctp.held_bytes && !b.sctp.held_bytes);

    // Its last word on the reliable one, then it goes: both come, however much is lost, and both sides know
    a.out_of_order = b.out_of_order = 0;
    for (uint32_t i = 200; i < 210; i++) {
        rtc_put32(message, i);
        rtc_sctp_send(&a.sctp, 2, message, 40, now);
    }
    rtc_sctp_shutdown(&a.sctp, now);
    PURR_CHECK(a.sctp.state == RTC_SCTP_OPEN); // Not before they have it
    sctp_run(&a, &b, &now, 200);
    PURR_CHECK(b.came[at[2]] == 210 && b.out_of_order == 0);
    PURR_CHECK(a.sctp.state == RTC_SCTP_CLOSED && b.sctp.state == RTC_SCTP_CLOSED);
    rtc_sctp_free(&a.sctp);
    rtc_sctp_free(&b.sctp);
}

// Messages of more than a packet, as the gateway sends the longest ones: put together whatever order their pieces come
// in, and passed on in their messages' order
PURR_TEST(rtc_sctp_pieces)
{
    static sctp_end a, b;
    memset(&a, 0, sizeof a);
    memset(&b, 0, sizeof b);
    a.other = &b;
    b.other = &a;
    double now = 0.0;
    rtc_sctp_start(&a.sctp, true, 5000, gateway_channels, 4, sctp_wire, sctp_message, &a, now);
    rtc_sctp_start(&b.sctp, false, 5000, gateway_channels, 4, sctp_wire, sctp_message, &b, now);
    rtc_sctp_open(&a.sctp, 0, now);
    sctp_run(&a, &b, &now, 100);
    PURR_REQUIRE(a.sctp.channel && b.sctp.channel);
    // Three messages of three pieces on purr-2, each piece a packet, the last first
    uint8_t packets[9][12 + 4 + 12 + 40] = {{0}};
    for (uint32_t i = 0; i < 9; i++) {
        uint8_t *p = packets[i];
        rtc_put16(p, 5000);
        rtc_put16(p + 2, 5000);
        rtc_put32(p + 4, b.sctp.my_tag);
        p[13] = (uint8_t)((i % 3 == 0 ? 2 : 0) | (i % 3 == 2 ? 1 : 0)); // Its first piece, its last
        rtc_put16(p + 14, 4 + 12 + 40);
        rtc_put32(p + 16, a.sctp.next_tsn + i);
        rtc_put16(p + 20, a.sctp.channels[2].stream);
        rtc_put16(p + 22, a.sctp.channels[2].ssn_out + i / 3);
        rtc_put32(p + 24, 53);
        if (i % 3 == 0) rtc_put32(p + 28, i / 3);
        const uint32_t crc = rtc_crc32c(p, sizeof packets[i]);
        for (int k = 0; k < 4; k++) p[8 + k] = (uint8_t)(crc >> (8 * k));
    }
    for (int i = 8; i >= 0; i--) {
        rtc_sctp_receive(&b.sctp, packets[i], sizeof packets[i], now);
        PURR_CHECK(b.messages == (i ? 0 : 3));
    }
    PURR_CHECK(b.last_size == 120 && b.next[2] == 3 && b.out_of_order == 0 && !b.sctp.held);
    PURR_CHECK(b.sctp.cumulative == a.sctp.next_tsn + 8);
    rtc_sctp_free(&a.sctp);
    rtc_sctp_free(&b.sctp);
}

// Connecting is the association and then the channel on it, and both have
// the one time to come up in. `opener` opens the channel and `other` waits for
// it; one of them starts the association. With what never arrives of each
// one's packets, the channel can't open: nearly 20 seconds in, each still
// waits, and after them, those of the two that `fails` says have given up.
static void sctp_never_connects(const bool opener_starts, bool (*opener_never)(const uint8_t *, size_t),
                                bool (*other_never)(const uint8_t *, size_t), const bool opener_fails,
                                const bool other_fails)
{
    static sctp_end opener, other;
    memset(&opener, 0, sizeof opener);
    memset(&other, 0, sizeof other);
    opener.other = &other;
    other.other = &opener;
    opener.never = opener_never;
    other.never = other_never;
    double now = 0.0;
    rtc_sctp_start(&opener.sctp, opener_starts, 5000, like_udp, 1, sctp_wire, sctp_message, &opener, now);
    rtc_sctp_start(&other.sctp, !opener_starts, 5000, like_udp, 1, sctp_wire, sctp_message, &other, now);
    rtc_sctp_open(&opener.sctp, 0, now);
    sctp_run(&opener, &other, &now, 1950);
    PURR_CHECK(opener.sctp.state == RTC_SCTP_OPEN && !opener.sctp.channel); // Its association is up: it got that far
    PURR_CHECK(other.sctp.state != RTC_SCTP_FAILED);
    sctp_run(&opener, &other, &now, 100);
    PURR_CHECK((opener.sctp.state == RTC_SCTP_FAILED) == opener_fails);
    PURR_CHECK((other.sctp.state == RTC_SCTP_FAILED) == other_fails);
    PURR_CHECK(!opener.sctp.channel);
}

// The acknowledgement of the channel's open never arrives: whoever opened it
// can't go on waiting for it. The other end has its channel, and hears of it
// from the layers under this one, when the peer that gave up goes.
PURR_TEST(rtc_sctp_gives_up_on_a_channel_never_acknowledged)
{
    sctp_never_connects(true, NULL, sctp_channel_ack, true, false);
    sctp_never_connects(false, NULL, sctp_channel_ack, true, false);
}

// Our COOKIE ACKs never arrive: our association is up from their COOKIE ECHO
// on, and theirs never is, so the open we send says nothing to them. A browser
// goes on echoing its cookie for a long time.
PURR_TEST(rtc_sctp_gives_up_when_the_other_association_never_comes_up)
{
    sctp_never_connects(false, sctp_cookie_ack, NULL, true, true);
}

// The channel's open never arrives: the side waiting for it gives up too.
PURR_TEST(rtc_sctp_gives_up_on_a_channel_never_opened)
{
    sctp_never_connects(true, sctp_channel_open, NULL, true, true);
    sctp_never_connects(false, sctp_channel_open, NULL, true, true);
}

// Signals from one peer to the other, as the relay would carry them.
static void pass_signals(rtc_peer *from, rtc_peer *to)
{
    static char json[8192], type[16], sdp[4096], candidate[256];
    while (rtc_peer_next_signal(from, json, sizeof json)) {
        const rtc_json m = rtc_json_of(json, strlen(json));
        const rtc_json d = rtc_json_get(m, "description");
        const rtc_json c = rtc_json_get(m, "candidate");
        if (d.text && rtc_json_string(rtc_json_get(d, "type"), type, sizeof type)
            && rtc_json_string(rtc_json_get(d, "sdp"), sdp, sizeof sdp)) {
            rtc_peer_description(to, type, sdp);
        }
        if (c.text && rtc_json_string(rtc_json_get(c, "candidate"), candidate, sizeof candidate)) {
            rtc_peer_candidate(to, candidate);
        }
    }
}

// Two peers on this machine: the whole of it, ICE, DTLS, SCTP and the
// channel, over real UDP.
PURR_TEST(rtc_peers_on_this_machine)
{
    const rtc_ice_config none = {0};
    rtc_peer *joiner = rtc_peer_new(true, &none);
    rtc_peer *host = rtc_peer_new(false, &none);
    PURR_REQUIRE(joiner && host);
    int to_host = 0, to_joiner = 0;
    const double start = rtc_now();
    while (rtc_now() - start < 10.0 && (to_host < 10 || to_joiner < 10)) {
        const double now = rtc_now();
        pass_signals(joiner, host);
        pass_signals(host, joiner);
        rtc_peer_update(joiner, now);
        rtc_peer_update(host, now);
        uint8_t got[1200];
        size_t n;
        while ((n = rtc_peer_receive(host, got, sizeof got)) != 0) to_host += n == 1000;
        while ((n = rtc_peer_receive(joiner, got, sizeof got)) != 0) to_joiner += n == 3;
        static const uint8_t big[1000];
        rtc_peer_send(joiner, 0, big, sizeof big);
        rtc_peer_send(host, 0, "hey", 3);
    }
    PURR_CHECK(joiner->state == RTC_PEER_OPEN && host->state == RTC_PEER_OPEN);
    PURR_CHECK(to_host >= 10 && to_joiner >= 10);
    PURR_CHECK(joiner->dtls_client != host->dtls_client);
    // Send and close before the host polls, as a session leaving a room does. A close in the
    // same poll must not make the room free the peer until it has handed on the final datagram.
    rtc_peer_send(joiner, 0, "bye", 3);
    rtc_peer_free(joiner);
    const double closing = rtc_now();
    while (host->state == RTC_PEER_OPEN && rtc_now() - closing < 5.0) rtc_peer_update(host, rtc_now());
    PURR_CHECK(host->state == RTC_PEER_FAILED);
    PURR_CHECK(rtc_peer_keep(host));
    int goodbyes = 0;
    uint8_t last[1200];
    size_t size;
    while ((size = rtc_peer_receive(host, last, sizeof last)) != 0) {
        if (size == 3 && memcmp(last, "bye", 3) == 0) goodbyes++;
    }
    PURR_CHECK(goodbyes == 1);
    PURR_CHECK(!rtc_peer_keep(host));
    rtc_peer_free(host);
}

// The DTLS client says hello in the update that finds ICE's pair. ICE finds
// it in what an update reads (the answer to its check, or their check that
// picks the pair), which is all the client waited for: its ClientHello goes
// then, not in the next update, a frame later. A room's host is the client.
// Here it's never updated again once its ICE has a pair, so the joiner only
// ever reads a ClientHello that update sent.
PURR_TEST(rtc_peer_says_hello_in_the_update_that_finds_its_pair)
{
    const rtc_ice_config none = {0};
    rtc_peer *joiner = rtc_peer_new(true, &none);
    rtc_peer *host = rtc_peer_new(false, &none);
    PURR_REQUIRE(joiner && host);
    double start = rtc_now();
    while (rtc_now() - start < 10.0 && host->ice.state != RTC_ICE_CONNECTED) {
        const double now = rtc_now();
        pass_signals(joiner, host);
        pass_signals(host, joiner);
        rtc_peer_update(joiner, now);
        rtc_peer_update(host, now);
    }
    PURR_REQUIRE(host->ice.state == RTC_ICE_CONNECTED && host->dtls_client);
    PURR_CHECK(host->dtls_started && host->dtls.record_seq[0] == 1); // Its ClientHello went, once

    // The joiner alone from here. The host answered the joiner's check before
    // its own ICE had a pair, so the joiner finds its pair, and answers the
    // ClientHello if there is one to read
    start = rtc_now();
    while (rtc_now() - start < 10.0 && !joiner->dtls.flight_count) rtc_peer_update(joiner, rtc_now());
    PURR_CHECK(joiner->ice.state == RTC_ICE_CONNECTED);
    PURR_CHECK(joiner->dtls_started && !joiner->dtls_client && joiner->dtls.flight_count > 0);
    rtc_peer_free(joiner);
    rtc_peer_free(host);
}

// ---------------------------------------------------------------------------
// A peer against another side made by hand of the same pieces (ICE, DTLS and
// SCTP, over real UDP), so a test says what that side sends and when, and what
// of the peer's it never gets. The peer joins: it offers and opens the
// channel, and the far side answers as the DTLS client, which starts the
// association, as a browser that hosts a room does.

typedef struct far_side {
    rtc_identity identity;
    uint8_t their_fingerprint[32];
    rtc_ice ice;
    rtc_dtls dtls;
    rtc_sctp sctp;
    bool dtls_started;
    bool sctp_started;
    double now;
    // What its DTLS has to send, a datagram each, until far_send lets them go
    uint8_t out[8][1600];
    size_t out_sizes[8];
    int out_count;
    bool (*deaf_to)(const uint8_t *packet, size_t size); // The peer's SCTP packets it never gets
} far_side;

static void far_dtls_out(void *user, const void *data, const size_t size)
{
    far_side *f = user;
    if (f->out_count == 8 || size > sizeof f->out[0]) return;
    memcpy(f->out[f->out_count], data, size);
    f->out_sizes[f->out_count++] = size;
}

static void far_dtls_in(void *user, const void *data, const size_t size)
{
    far_side *f = user;
    if (f->deaf_to && f->deaf_to(data, size)) return;
    if (f->sctp_started) rtc_sctp_receive(&f->sctp, data, size, f->now);
}

static void far_sctp_out(void *user, const void *data, const size_t size)
{
    far_side *f = user;
    rtc_dtls_send(&f->dtls, data, size);
}

static void far_message(void *user, const int channel, const void *data, const size_t size)
{
    (void)user;
    (void)channel;
    (void)data;
    (void)size;
}

// What its DTLS had to send goes: a datagram each, or `together`, as one.
static void far_send(far_side *f, const bool together)
{
    uint8_t all[sizeof f->out];
    size_t size = 0;
    for (int i = 0; i < f->out_count; i++) {
        if (together) {
            memcpy(all + size, f->out[i], f->out_sizes[i]);
            size += f->out_sizes[i];
        } else {
            rtc_ice_send(&f->ice, f->out[i], f->out_sizes[i]);
        }
    }
    if (size) rtc_ice_send(&f->ice, all, size);
    f->out_count = 0;
}

// A peer that joins and its far side, each told of the other as the relay
// would tell them. First the far side, of the peer's offer and where it is:
// from here its ICE can check the peer, which doesn't know it yet.
static rtc_peer *far_offered(far_side *f)
{
    static const rtc_ice_config none = {0};
    memset(f, 0, sizeof *f);
    rtc_peer *p = rtc_peer_new(true, &none);
    if (!p || !rtc_identity_new(&f->identity) || !rtc_ice_start(&f->ice, false, &none)) return NULL;
    rtc_peer_update(p, rtc_now()); // Its candidates follow its offer

    static char json[8192], type[16], sdp[4096], line[256];
    while (rtc_peer_next_signal(p, json, sizeof json)) {
        const rtc_json m = rtc_json_of(json, strlen(json));
        const rtc_json d = rtc_json_get(m, "description");
        const rtc_json c = rtc_json_get(m, "candidate");
        rtc_description offer;
        rtc_candidate candidate;
        if (d.text && rtc_json_string(rtc_json_get(d, "type"), type, sizeof type)
            && rtc_json_string(rtc_json_get(d, "sdp"), sdp, sizeof sdp) && rtc_sdp_parse(sdp, &offer)) {
            rtc_ice_set_remote(&f->ice, offer.ufrag, offer.pwd, rtc_now());
            memcpy(f->their_fingerprint, offer.fingerprint, 32);
        }
        if (c.text && rtc_json_string(rtc_json_get(c, "candidate"), line, sizeof line)
            && rtc_candidate_parse(line, &candidate)) {
            rtc_ice_add_remote(&f->ice, &candidate);
        }
    }
    if (!f->ice.has_remote) return NULL;
    // On loopback too, for machines without a network
    const rtc_candidate loop = {{0x7f000001u, rtc_socket_port(p->ice.socket)}, 2130706431u, RTC_HOST, "9"};
    rtc_ice_add_remote(&f->ice, &loop);
    return p;
}

// Then the peer, of the far side's answer and where it is.
static bool far_answer(far_side *f, rtc_peer *p)
{
    static char sdp[4096], line[256];
    rtc_description answer;
    memset(&answer, 0, sizeof answer);
    snprintf(answer.ufrag, sizeof answer.ufrag, "%s", f->ice.ufrag);
    snprintf(answer.pwd, sizeof answer.pwd, "%s", f->ice.pwd);
    memcpy(answer.fingerprint, f->identity.fingerprint, 32);
    answer.has_fingerprint = true;
    answer.setup = RTC_SETUP_ACTIVE;
    snprintf(answer.mid, sizeof answer.mid, "0");
    answer.sctp_port = 5000;
    rtc_text t = {sdp, 0, sizeof sdp, false};
    rtc_sdp_write(&t, &answer, 7);
    rtc_peer_description(p, "answer", sdp);
    rtc_candidate mine;
    while (rtc_ice_next_local(&f->ice, &mine)) {
        rtc_text l = {line, 0, sizeof line, false};
        rtc_candidate_write(&l, &mine);
        rtc_peer_candidate(p, line);
    }
    // On loopback too
    snprintf(line, sizeof line, "candidate:9 1 udp 2130706431 127.0.0.1 %u typ host", (unsigned)rtc_socket_port(f->ice.socket));
    rtc_peer_candidate(p, line);
    return p->state != RTC_PEER_FAILED;
}

static rtc_peer *far_meet(far_side *f)
{
    rtc_peer *p = far_offered(f);
    return p && far_answer(f, p) ? p : NULL;
}

// The far side's ClientHello, sent by hand from its socket to the peer at
// `to`, as an agent whose ICE has a pair sooner than ours would send it: the
// far side's own ICE has none in use yet. Its DTLS starts here, and what it
// sends from now on waits for far_send.
static bool far_client_hello(far_side *f, const rtc_addr to, const double now)
{
    f->now = now;
    f->dtls_started = rtc_dtls_start(&f->dtls, true, &f->identity, f->their_fingerprint, far_dtls_out, far_dtls_in, f, now);
    if (!f->dtls_started || f->out_count != 1) return false;
    rtc_udp_send(f->ice.socket, to, f->out[0], f->out_sizes[0]);
    f->out_count = 0;
    return true;
}

// One turn of each at `now`: the peer's update, then the far side's ICE and
// DTLS, which read what came. Its DTLS starts once ICE has a pair. What it
// has to send waits for far_send.
static void far_turn(far_side *f, rtc_peer *p, const double now)
{
    f->now = now;
    rtc_peer_update(p, now);
    rtc_ice_update(&f->ice, now);
    if (!f->dtls_started && f->ice.state == RTC_ICE_CONNECTED) {
        f->dtls_started = rtc_dtls_start(&f->dtls, true, &f->identity, f->their_fingerprint, far_dtls_out, far_dtls_in, f, now);
    }
    uint8_t datagram[2048];
    size_t n;
    while ((n = rtc_ice_receive(&f->ice, now, datagram, sizeof datagram)) != 0) {
        if (f->dtls_started && datagram[0] >= 20 && datagram[0] <= 63) rtc_dtls_receive(&f->dtls, datagram, n, now);
    }
    if (f->dtls_started) rtc_dtls_update(&f->dtls, now);
    if (f->sctp_started) rtc_sctp_update(&f->sctp, now);
}

static void far_start_sctp(far_side *f, const double now)
{
    rtc_sctp_start(&f->sctp, true, 5000, like_udp, 1, far_sctp_out, far_message, f, now);
    f->sctp_started = true;
    rtc_sctp_update(&f->sctp, now); // Its INIT
}

static void far_leave(far_side *f, rtc_peer *p)
{
    rtc_peer_free(p);
    rtc_ice_close(&f->ice);
}

// Both at `now`, turn after turn, until DTLS is open on both sides: the far
// side sends what its DTLS has once its ICE has a pair to send it on.
static void far_handshake(far_side *f, rtc_peer *p, const double now)
{
    const double start = rtc_now();
    while (rtc_now() - start < 10.0 && !(p->dtls.state == RTC_DTLS_OPEN && f->dtls.state == RTC_DTLS_OPEN)) {
        far_turn(f, p, now);
        if (f->ice.state == RTC_ICE_CONNECTED) far_send(f, false);
    }
}

// Every pair has a check on its way, and none has its answer.
static bool all_checking(const rtc_ice *ice)
{
    for (int i = 0; i < ice->pair_count; i++) {
        if (ice->pairs[i].state != RTC_PAIR_IN_PROGRESS) return false;
    }
    return ice->pair_count > 0;
}

// The pair whose check was answered, or -1.
static int answered_pair(const rtc_ice *ice)
{
    for (int i = 0; i < ice->pair_count; i++) {
        if (ice->pairs[i].state == RTC_PAIR_SUCCEEDED) return i;
    }
    return -1;
}

// Their ClientHello is answered though it came before ICE had a pair to
// answer on: they send it as soon as their own ICE has one, which can be
// before the answer to our check arrives. Here the far side has answered none
// of the peer's checks when it sends it: it hasn't read them. The peer's DTLS
// answers what it reads at once, on ICE's pair in use or nowhere, so read with
// no pair, the answer is lost. Time stands still from the ClientHello on, so
// neither side sends a flight again: the handshake only finishes if the peer's
// first flight went on the pair it then found.
PURR_TEST(rtc_peer_answers_a_client_hello_that_came_before_its_pair)
{
    static far_side far;
    rtc_peer *peer = far_meet(&far);
    PURR_REQUIRE(peer && peer->dtls_started && !peer->dtls_client);

    // The peer checks where the far side is, which reads nothing yet
    double now = rtc_now();
    const double start = now;
    while (rtc_now() - start < 10.0 && !all_checking(&peer->ice)) {
        now = rtc_now();
        rtc_peer_update(peer, now);
    }
    PURR_REQUIRE(all_checking(&peer->ice));

    PURR_REQUIRE(far_client_hello(&far, (rtc_addr){0x7f000001u, rtc_socket_port(peer->ice.socket)}, now));
    const double sent = rtc_now();
    while (rtc_now() - sent < 10.0 && !peer->held_count && !peer->dtls.flight_count) rtc_peer_update(peer, now);
    PURR_REQUIRE(peer->held_count || peer->dtls.flight_count); // The peer read it...
    PURR_REQUIRE(peer->ice.state == RTC_ICE_CHECKING);          // ...with no pair to answer on
    PURR_CHECK(peer->held_count == 1 && peer->dtls.flight_count == 0);

    // The far side reads: the peer's check is answered, and the rest follows
    far_handshake(&far, peer, now);
    PURR_CHECK(peer->ice.state == RTC_ICE_CONNECTED && far.ice.state == RTC_ICE_CONNECTED);
    PURR_CHECK(peer->dtls.state == RTC_DTLS_OPEN && far.dtls.state == RTC_DTLS_OPEN);
    PURR_CHECK(peer->held_count == 0);
    far_leave(&far, peer);
}

// ...and though it came before their description did, which says whose
// ClientHello it is, and that the peer is the one to answer it. Chrome, when
// it hosts, sends its ClientHello as soon as a check of its own was answered,
// which takes nothing of its description: that can still be on its way through
// the relay. So the far side checks the peer, sends its ClientHello, and only
// then answers the peer's offer. Time stands still from the ClientHello on, so
// it's never sent again: the handshake only finishes if the peer kept it.
PURR_TEST(rtc_peer_keeps_a_client_hello_that_came_before_their_description)
{
    static far_side far;
    rtc_peer *peer = far_offered(&far);
    PURR_REQUIRE(peer);

    // The far side's check, which the peer answers knowing nothing of the far side
    uint8_t datagram[2048];
    double now = rtc_now();
    const double start = now;
    while (rtc_now() - start < 10.0 && answered_pair(&far.ice) < 0) {
        now = rtc_now();
        rtc_ice_update(&far.ice, now);
        while (rtc_ice_receive(&far.ice, now, datagram, sizeof datagram) != 0) {}
        rtc_peer_update(peer, now);
    }
    const int answered = answered_pair(&far.ice);
    PURR_REQUIRE(answered >= 0 && far.ice.state == RTC_ICE_CHECKING); // No pair in use: the peer picks it, and can't yet
    PURR_REQUIRE(!peer->have_remote && !peer->dtls_started);

    PURR_REQUIRE(far_client_hello(&far, far.ice.pairs[answered].remote, now));
    const double sent = rtc_now();
    while (rtc_now() - sent < 10.0 && !peer->held_count) rtc_peer_update(peer, now);
    PURR_REQUIRE(peer->held_count == 1); // The peer read it, and kept it

    // Their answer: the peer is the DTLS server, and checks back where their check came from
    PURR_REQUIRE(far_answer(&far, peer) && peer->dtls_started && !peer->dtls_client);
    PURR_CHECK(peer->held_count == 1 && peer->ice.state == RTC_ICE_CHECKING);
    far_handshake(&far, peer, now);
    PURR_CHECK(peer->ice.state == RTC_ICE_CONNECTED && far.ice.state == RTC_ICE_CONNECTED);
    PURR_CHECK(peer->dtls.state == RTC_DTLS_OPEN && far.dtls.state == RTC_DTLS_OPEN);
    PURR_CHECK(peer->held_count == 0);
    far_leave(&far, peer);
}

// The other side's first SCTP packet is heard however soon it comes after
// DTLS opens. As the DTLS server, a peer's DTLS opens as it reads their last
// flight and answers it, and their INIT can be the next thing it reads: here
// it's in the same datagram, so the two can't be read apart. (A client only
// sends it having read our answer. The far side sends it before, as a client
// quick enough to answer while the peer still reads would have it arrive.)
// Time stands still from there, so nothing is sent again, by either side, and
// the peer starts no association of its own: the channel only opens if that
// one INIT was answered.
PURR_TEST(rtc_peer_hears_sctp_as_soon_as_dtls_opens)
{
    static far_side far;
    rtc_peer *peer = far_meet(&far);
    PURR_REQUIRE(peer);
    // ICE, then DTLS up to the far side's last flight, which waits
    double now = rtc_now();
    const double start = now;
    while (rtc_now() - start < 10.0 && !far.dtls.keys) {
        now = rtc_now();
        far_turn(&far, peer, now);
        if (!far.dtls.keys) far_send(&far, false);
    }
    PURR_REQUIRE(far.dtls.keys && far.out_count >= 1 && far.dtls.state == RTC_DTLS_HANDSHAKE);
    PURR_REQUIRE(peer->dtls_started && !peer->dtls_client && peer->dtls.state == RTC_DTLS_HANDSHAKE && !peer->sctp_started);

    far.dtls.state = RTC_DTLS_OPEN; // As it will be: its keys are the ones it has
    far_start_sctp(&far, now);
    far.dtls.state = RTC_DTLS_HANDSHAKE;
    far_send(&far, true);

    const double sent = rtc_now();
    while (rtc_now() - sent < 10.0 && peer->state == RTC_PEER_CONNECTING) {
        far_turn(&far, peer, now);
        far_send(&far, false);
    }
    PURR_CHECK(peer->state == RTC_PEER_OPEN);
    PURR_CHECK(far.dtls.state == RTC_DTLS_OPEN && far.sctp.state == RTC_SCTP_OPEN && far.sctp.channel);
    PURR_CHECK(far.sctp.init_tries == 1); // Its INIT went once
    far_leave(&far, peer);
}

// A peer whose channel never opens says it failed, as one whose association
// never comes up does: the far side never gets the channel's open, so it never
// acknowledges it, while ICE, DTLS and the association all hold. Once the
// association is up, the test makes the peer's clock up: nearly as long as
// connecting may take, the peer still waits; past it, it has failed, with
// nothing else gone.
PURR_TEST(rtc_peer_fails_when_its_channel_never_opens)
{
    static far_side far;
    rtc_peer *peer = far_meet(&far);
    PURR_REQUIRE(peer);
    far.deaf_to = sctp_channel_open;
    double now = rtc_now();
    const double start = now;
    while (rtc_now() - start < 10.0 && !(peer->sctp_started && peer->sctp.state == RTC_SCTP_OPEN)) {
        now = rtc_now();
        far_turn(&far, peer, now);
        if (far.dtls_started && far.dtls.state == RTC_DTLS_OPEN && !far.sctp_started) far_start_sctp(&far, now);
        far_send(&far, false);
    }
    PURR_REQUIRE(peer->sctp_started && peer->sctp.state == RTC_SCTP_OPEN);

    // Nearly out of time, and its pair answered at that very time, so ICE has no reason to give up
    now = peer->sctp.started + 19.9;
    const double waited = rtc_now();
    while (rtc_now() - waited < 10.0 && peer->ice.last_heard != now) {
        far_turn(&far, peer, now);
        far_send(&far, false);
    }
    PURR_REQUIRE(peer->ice.last_heard == now);
    PURR_CHECK(peer->state == RTC_PEER_CONNECTING);
    PURR_CHECK(peer->sctp.state == RTC_SCTP_OPEN && !peer->sctp.channel);

    rtc_peer_update(peer, peer->sctp.started + 20.1);
    PURR_CHECK(peer->state == RTC_PEER_FAILED);
    PURR_CHECK(peer->sctp.state == RTC_SCTP_FAILED);
    PURR_CHECK(peer->ice.state == RTC_ICE_CONNECTED && peer->dtls.state == RTC_DTLS_OPEN);
    far_leave(&far, peer);
}

PURR_TEST(rtc_dtls_refuses_the_wrong_certificate)
{
    rtc_identity client_id, server_id, someone;
    PURR_REQUIRE(rtc_identity_new(&client_id) && rtc_identity_new(&server_id) && rtc_identity_new(&someone));
    wire to_server = {0}, to_client = {0};
    rtc_dtls client, server;
    double now = 0.0;
    PURR_REQUIRE(rtc_dtls_start(&server, false, &server_id, client_id.fingerprint, wire_send, wire_data, &to_client, now));
    // The client expects someone else's certificate
    PURR_REQUIRE(rtc_dtls_start(&client, true, &client_id, someone.fingerprint, wire_send, wire_data, &to_server, now));
    for (int step = 0; step < 100; step++) {
        now += 0.05;
        deliver(&to_server, &server, now);
        deliver(&to_client, &client, now);
        rtc_dtls_update(&client, now);
        rtc_dtls_update(&server, now);
    }
    PURR_CHECK(client.state == RTC_DTLS_FAILED && server.state != RTC_DTLS_OPEN);
}

// Somebody on the way between the two, who can read and write what passes and has neither one's certificate: what
// they hold of a handshake made up by hand.
typedef struct forger {
    rtc_sha256 transcript;
    uint16_t seq;
    uint8_t client_random[32], server_random[32], point[65];
    uint8_t master[48], client_key[32], server_key[32], client_iv[12], server_iv[12];
} forger;

static void forged_record(rtc_dtls *to, const uint8_t type, const uint8_t *key, const uint8_t *iv, const uint8_t *body,
                          const size_t size)
{
    uint8_t record[512] = {type, 0xfe, 0xfd, 0, key ? 1 : 0};
    const size_t length = key ? size + 16 : size;
    PURR_REQUIRE(13 + length <= sizeof record);
    rtc_put16(record + 11, (uint32_t)length);
    if (key) { // The first of its epoch: number 0
        uint8_t nonce[12], ad[13];
        memcpy(nonce, iv, 12);
        nonce[5] ^= 1;
        memcpy(ad, record + 3, 8);
        memcpy(ad + 8, record, 3);
        rtc_put16(ad + 11, (uint32_t)size);
        rtc_seal(key, nonce, ad, 13, body, size, record + 13);
    } else if (size) {
        memcpy(record + 13, body, size);
    }
    rtc_dtls_receive(to, record, 13 + length, 0.0);
}

static void forged_message(forger *f, rtc_dtls *to, const uint8_t type, const uint8_t *key, const uint8_t *iv,
                           const uint8_t *body, const size_t size)
{
    uint8_t message[300] = {type};
    PURR_REQUIRE(12 + size <= sizeof message);
    rtc_put24(message + 1, (uint32_t)size);
    rtc_put16(message + 4, f->seq++);
    rtc_put24(message + 9, (uint32_t)size);
    if (size) memcpy(message + 12, body, size);
    rtc_sha256_add(&f->transcript, message, 12 + size);
    forged_record(to, 22, key, iv, message, 12 + size);
}

// What the end under attack sent, read as it passes: into the transcript, with what its hellos and its keys say.
static void overheard(forger *f, wire *from)
{
    for (int i = 0; i < from->count; i++) {
        const uint8_t *p = from->datagrams[i];
        for (size_t at = 0; at + 13 <= from->sizes[i]; at += 13u + rtc_get16(p + at + 11)) {
            const uint8_t *record = p + at;
            size_t size = rtc_get16(record + 11);
            if (record[0] != 22) continue;
            uint8_t message[1024];
            if (rtc_get16(record + 3)) { // The client's Finished
                uint8_t nonce[12], ad[13];
                memcpy(nonce, f->client_iv, 12);
                nonce[5] ^= 1;
                size -= 16;
                memcpy(ad, record + 3, 8);
                memcpy(ad + 8, record, 3);
                rtc_put16(ad + 11, (uint32_t)size);
                if (!rtc_open(f->client_key, nonce, ad, 13, record + 13, size + 16, message)) return; // Not the keys it has
            } else {
                PURR_REQUIRE(size <= sizeof message);
                memcpy(message, record + 13, size);
            }
            if (message[0] == 1) memcpy(f->client_random, message + 14, 32);
            if (message[0] == 2) memcpy(f->server_random, message + 14, 32);
            if (message[0] == 12) memcpy(f->point, message + 16, 65);
            rtc_sha256_add(&f->transcript, message, size);
        }
    }
    from->count = 0;
}

static void forged_keys(forger *f, const uint8_t premaster[32])
{
    uint8_t block[88];
    rtc_prf(premaster, 32, "master secret", f->client_random, 32, f->server_random, 32, f->master, 48);
    rtc_prf(f->master, 48, "key expansion", f->server_random, 32, f->client_random, 32, block, sizeof block);
    memcpy(f->client_key, block, 32);
    memcpy(f->server_key, block + 32, 32);
    memcpy(f->client_iv, block + 64, 12);
    memcpy(f->server_iv, block + 76, 12);
}

static void forged_finished(forger *f, rtc_dtls *to, const bool client)
{
    static const uint8_t change = 1;
    forged_record(to, 20, NULL, NULL, &change, 1);
    rtc_sha256 so_far = f->transcript;
    uint8_t hash[32], verify[12];
    rtc_sha256_end(&so_far, hash);
    rtc_prf(f->master, 48, client ? "client finished" : "server finished", hash, 32, NULL, 0, verify, 12);
    forged_message(f, to, 20, client ? f->client_key : f->server_key, client ? f->client_iv : f->server_iv, verify, 12);
}

PURR_TEST(rtc_dtls_server_refuses_a_client_that_shows_no_certificate)
{
    rtc_identity server_id, someone;
    PURR_REQUIRE(rtc_identity_new(&server_id) && rtc_identity_new(&someone));
    // With none at all, and with the right one, which anybody on the way has seen, and no signature of its key's
    for (int shown = 0; shown < 2; shown++) {
        wire to_client = {0};
        rtc_dtls server;
        PURR_REQUIRE(rtc_dtls_start(&server, false, &server_id, someone.fingerprint, wire_send, wire_data, &to_client, 0.0));
        forger f = {0};
        rtc_sha256_init(&f.transcript);
        uint8_t hello[42] = {0xfe, 0xfd};
        rtc_put16(hello + 36, 2);
        rtc_put16(hello + 38, 0xcca9);
        hello[40] = 1; // No compression
        forged_message(&f, &server, 1, NULL, NULL, hello, sizeof hello);
        overheard(&f, &to_client);
        if (shown) {
            uint8_t certificate[288] = {0};
            PURR_REQUIRE(someone.cert_size + 6 <= sizeof certificate);
            rtc_put24(certificate, (uint32_t)someone.cert_size + 3);
            rtc_put24(certificate + 3, (uint32_t)someone.cert_size);
            memcpy(certificate + 6, someone.cert, someone.cert_size);
            forged_message(&f, &server, 11, NULL, NULL, certificate, someone.cert_size + 6);
            PURR_CHECK(server.state == RTC_DTLS_HANDSHAKE && server.have_their_key);
        }
        uint8_t mine[32], exchange[66] = {65}, premaster[32];
        PURR_REQUIRE(rtc_p256_keys(mine, exchange + 1) && rtc_p256_ecdh(mine, f.point, premaster));
        forged_message(&f, &server, 16, NULL, NULL, exchange, sizeof exchange);
        forged_keys(&f, premaster);
        forged_finished(&f, &server, true);
        PURR_CHECK(server.state == RTC_DTLS_FAILED);
    }
}

PURR_TEST(rtc_dtls_client_refuses_a_server_that_shows_no_certificate)
{
    rtc_identity client_id, someone;
    PURR_REQUIRE(rtc_identity_new(&client_id) && rtc_identity_new(&someone));
    wire to_server = {0};
    rtc_dtls client;
    PURR_REQUIRE(rtc_dtls_start(&client, true, &client_id, someone.fingerprint, wire_send, wire_data, &to_server, 0.0));
    forger f = {0};
    rtc_sha256_init(&f.transcript);
    overheard(&f, &to_server);
    uint8_t hello[38] = {0xfe, 0xfd};
    rtc_put16(hello + 35, 0xcca9);
    forged_message(&f, &client, 2, NULL, NULL, hello, sizeof hello);
    forged_message(&f, &client, 14, NULL, NULL, NULL, 0); // Done, with no certificate and no keys of the server's
    const uint8_t none[32] = {0};
    forged_keys(&f, none); // So what both would work the keys out from is zeros
    overheard(&f, &to_server);
    forged_finished(&f, &client, false);
    PURR_CHECK(client.state == RTC_DTLS_FAILED);
}

// ---- LiteNetLib's channel (rtc/lite.c): two clients made each other's server by an answer made up here ----

typedef struct lite_path {
    rtc_lite *to;
    struct {
        double at;
        uint32_t size;
        uint8_t data[1500];
    } on_the_way[256];
    uint64_t sent, lost;
} lite_path;

typedef struct lite_end {
    rtc_lite *l;
    lite_path *path;
    double now, away, loss, limit;
    uint64_t *random;
    uint8_t heard[64]; // The start of a message that isn't whole
    uint32_t heard_size, next, late, count;
    double waited, worst;
    bool wrong;
} lite_end;

static double lite_random(uint64_t *state)
{
    *state = *state * 6364136223846793005ull + 1442695040888963407ull;
    return (double)(*state >> 40) / (double)(1u << 24);
}

static void lite_out(void *user, const void *data, const size_t size)
{
    lite_end *e = user;
    e->path->sent++;
    if (lite_random(e->random) < e->loss) {
        e->path->lost++;
        return;
    }
    for (size_t i = 0; i < 256; i++) {
        if (e->path->on_the_way[i].size) continue;
        e->path->on_the_way[i].size = (uint32_t)size;
        e->path->on_the_way[i].at = e->now + e->away + 0.002 * lite_random(e->random);
        memcpy(e->path->on_the_way[i].data, data, size);
        return;
    }
    e->wrong = true; // Nothing here has that much on the way
}

// Messages of 64 bytes: their number, and when they were sent
static void lite_in(void *user, const void *data, const size_t size)
{
    lite_end *e = user;
    for (size_t i = 0; i < size; i++) {
        e->heard[e->heard_size++] = ((const uint8_t *)data)[i];
        if (e->heard_size < 64u) continue;
        uint32_t number;
        double sent;
        memcpy(&number, e->heard, sizeof number);
        memcpy(&sent, e->heard + 8, sizeof sent);
        if (number != e->next++) e->wrong = true;
        const double waited = e->now - sent - e->away;
        e->waited += waited;
        if (waited > e->worst) e->worst = waited;
        if (waited > e->limit) e->late++;
        e->count++;
        e->heard_size = 0;
    }
}

static void lite_deliver(lite_path *path, const double now)
{
    for (int i = 0; i < 256; i++) {
        if (!path->on_the_way[i].size || path->on_the_way[i].at > now) continue;
        const uint32_t size = path->on_the_way[i].size;
        path->on_the_way[i].size = 0;
        rtc_lite_receive(path->to, path->on_the_way[i].data, size, now);
    }
}

// What a server that lets a client in says, of the connection its request names
static bool lite_accept(rtc_lite *l, lite_end *e, lite_path *path, const uint8_t offers)
{
    e->loss = 0.0;
    rtc_lite_update(l, e->now);
    if (!path->on_the_way[0].size) return false;
    uint8_t m[15] = {7};
    memcpy(m + 1, path->on_the_way[0].data + 5, 8);
    m[10] = offers;
    path->on_the_way[0].size = 0;
    rtc_lite_receive(l, m, sizeof m, e->now);
    return rtc_lite_state(l) == RTC_LITE_OPEN;
}

// Two minutes of a match, 60 messages a second each way over a path of 80 ms there and back, that loses `loss` of its
// datagrams, both ends looking every `step`: how many of a thousand messages came over `limit` later than the path
// takes. Everything comes, in order.
static double lite_match(const double loss, const uint8_t offers, const double step, const double limit)
{
    static lite_path there, back;
    memset(&there, 0, sizeof there);
    memset(&back, 0, sizeof back);
    uint64_t random = 7u;
    lite_end a = {.path = &there, .away = 0.04, .limit = limit, .random = &random}, b = a;
    b.path = &back;
    a.l = back.to = rtc_lite_new((rtc_addr){0}, "PurrNet", lite_out, lite_in, &a);
    b.l = there.to = rtc_lite_new((rtc_addr){0}, "PurrNet", lite_out, lite_in, &b);
    double thousandth = -1.0;
    if (a.l && b.l && lite_accept(a.l, &a, &there, offers) && lite_accept(b.l, &b, &back, offers)) {
        a.loss = b.loss = loss;
        const uint32_t messages = 7200u;
        uint32_t said = 0;
        for (double now = 0.0; now < 122.0 && (a.count < messages || b.count < messages); now += step) {
            a.now = b.now = now;
            lite_deliver(&there, now);
            lite_deliver(&back, now);
            if (said < messages && now * 60.0 >= said) {
                uint8_t m[64] = {0};
                memcpy(m, &said, sizeof said);
                memcpy(m + 8, &now, sizeof now);
                rtc_lite_send(a.l, m, sizeof m);
                rtc_lite_send(b.l, m, sizeof m);
                said++;
            }
            rtc_lite_update(a.l, now);
            rtc_lite_update(b.l, now);
        }
        PURR_CHECK(!a.wrong && !b.wrong && a.count == messages && b.count == messages);
        const uint32_t late = a.late + b.late;
        thousandth = 1000.0 * late / (2.0 * messages);
        printf("  %.0f%% lost, %s: %.1f of 1,000 messages over %.0f ms late, the worst %.0f ms, the mean %.1f ms; %.2f datagrams a message\n",
               loss * 100.0, offers & 2u ? "repairs" : "no repairs", thousandth, 1000.0 * limit,
               1000.0 * (a.worst > b.worst ? a.worst : b.worst), 1000.0 * (a.waited + b.waited) / (2.0 * messages),
               (double)(there.sent + back.sent) / (2.0 * messages));
    }
    rtc_lite_free(a.l);
    rtc_lite_free(b.l);
    return thousandth;
}

PURR_TEST(rtc_lite_brings_everything_in_order_and_repairs_what_is_lost)
{
    const double clean = lite_match(0.0, 6u, 0.005, 0.05);
    PURR_CHECK(clean == 0.0);
    for (int percent = 2; percent <= 10; percent += 4) {
        const double plain = lite_match(percent / 100.0, 4u, 0.005, 0.05), repaired = lite_match(percent / 100.0, 6u, 0.005, 0.05);
        PURR_CHECK(plain > 0.0 && repaired >= 0.0 && repaired < plain / 4.0);
    }
}

// A repair goes a moment after the packet that called for it, so it covers that one: else what is lost waits for the
// next message's, 17 ms on, however often the thread looks (../src/relay_udp.c looks at every arrival)
PURR_TEST(rtc_lite_repairs_the_packet_just_sent)
{
    PURR_CHECK(lite_match(0.05, 6u, 0.001, 0.012) < 15.0);
    PURR_CHECK(lite_match(0.05, 6u, 0.005, 0.012) < 15.0);
}

// Messages beside the stream: which came, and the longest any took over its path
typedef struct lite_loose_end {
    lite_end end; // First: what `out` and `in` are given
    uint8_t came[600];
    uint32_t count;
    double worst;
} lite_loose_end;

static void lite_loose_in(void *user, const void *data, const size_t size)
{
    lite_loose_end *e = user;
    const uint8_t *m = data;
    uint32_t number;
    double sent;
    memcpy(&number, m, sizeof number);
    memcpy(&sent, m + 4, sizeof sent);
    // The first is the longest that goes and the others the length of an input's, and all of it is there
    if (number >= 600u || size != (number ? 40u : RTC_LITE_LOOSE) || m[size - 1u] != (uint8_t)number) {
        e->end.wrong = true;
        return;
    }
    if (e->came[number]++) e->end.wrong = true;
    e->count++;
    if (e->end.now - sent - e->end.away > e->worst) e->worst = e->end.now - sent - e->end.away;
}

// What is lost of them stays lost, and holds up neither those after it nor the stream
PURR_TEST(rtc_lite_sends_beside_its_stream)
{
    static lite_path there, back;
    memset(&there, 0, sizeof there);
    memset(&back, 0, sizeof back);
    uint64_t random = 5u;
    static lite_loose_end a, b;
    a = (lite_loose_end){.end = {.path = &there, .away = 0.04, .limit = 1.0, .random = &random}};
    b = a;
    b.end.path = &back;
    a.end.l = back.to = rtc_lite_new((rtc_addr){0}, "PurrNet", lite_out, lite_in, &a);
    b.end.l = there.to = rtc_lite_new((rtc_addr){0}, "PurrNet", lite_out, lite_in, &b);
    PURR_REQUIRE(a.end.l && b.end.l);
    uint8_t m[RTC_LITE_LOOSE + 1u] = {0};
    PURR_CHECK(!rtc_lite_send_loose(a.end.l, m, 40)); // It isn't open yet
    PURR_REQUIRE(lite_accept(a.end.l, &a.end, &there, 6u) && lite_accept(b.end.l, &b.end, &back, 6u));
    rtc_lite_hear_loose(b.end.l, lite_loose_in);
    PURR_CHECK(!rtc_lite_send_loose(a.end.l, m, 0) && !rtc_lite_send_loose(a.end.l, m, sizeof m));
    a.end.loss = b.end.loss = 0.1;
    uint32_t said = 0;
    for (double now = 0.0; now < 12.0; now += 0.005) {
        a.end.now = b.end.now = now;
        lite_deliver(&there, now);
        lite_deliver(&back, now);
        if (said < 600u && now * 60.0 >= said) {
            const size_t size = said ? 40u : RTC_LITE_LOOSE;
            memset(m, 0, sizeof m);
            memcpy(m, &said, sizeof said);
            memcpy(m + 4, &now, sizeof now);
            m[size - 1u] = (uint8_t)said;
            PURR_CHECK(rtc_lite_send_loose(a.end.l, m, size));
            PURR_CHECK(rtc_lite_send_loose(b.end.l, m, size)); // Nobody listens there: dropped
            memset(m, 0, sizeof m);
            memcpy(m, &said, sizeof said);
            memcpy(m + 8, &now, sizeof now);
            PURR_CHECK(rtc_lite_send(a.end.l, m, 64));
            said++;
        }
        rtc_lite_update(a.end.l, now);
        rtc_lite_update(b.end.l, now);
    }
    PURR_CHECK(!a.end.wrong && !b.end.wrong && b.end.count == 600u && a.count == 0u);
    PURR_CHECK(b.count > 500u && b.count < 580u); // Of 600, one in ten is lost
    PURR_CHECK(b.worst < 0.0125);                 // Two looks and the path's own 2 ms: none waits for another
    PURR_CHECK(rtc_lite_state(a.end.l) == RTC_LITE_OPEN && rtc_lite_waiting(a.end.l) == 0u);
    rtc_lite_leave(a.end.l);
    PURR_CHECK(!rtc_lite_send_loose(a.end.l, m, 40));
    rtc_lite_free(a.end.l);
    rtc_lite_free(b.end.l);
}

// One end hears a message of the stream every 60th of a second and says a loose one 8 ms after it, as a player does
typedef struct lite_acks {
    lite_path there, back;
    lite_end a, b;
    uint64_t random;
} lite_acks;

static bool lite_acks_open(lite_acks *t, const double away)
{
    memset(t, 0, sizeof *t);
    t->random = 3u;
    t->a = (lite_end){.path = &t->there, .away = away, .limit = 1.0, .random = &t->random};
    t->b = (lite_end){.path = &t->back, .away = away, .limit = 1.0, .random = &t->random};
    t->a.l = t->back.to = rtc_lite_new((rtc_addr){0}, "PurrNet", lite_out, lite_in, &t->a);
    t->b.l = t->there.to = rtc_lite_new((rtc_addr){0}, "PurrNet", lite_out, lite_in, &t->b);
    if (!t->a.l || !t->b.l || !lite_accept(t->a.l, &t->a, &t->there, 6u) || !lite_accept(t->b.l, &t->b, &t->back, 6u)) return false;
    t->there.sent = t->back.sent = 0;
    return true;
}

static void lite_acks_free(lite_acks *t)
{
    rtc_lite_free(t->a.l);
    rtc_lite_free(t->b.l);
}

static void lite_acks_say(lite_acks *t, const double now, const uint32_t count)
{
    static uint32_t said;
    if (now == 0.0) said = 0;
    for (uint32_t i = 0; i < count; i++) {
        uint8_t m[64] = {0};
        memcpy(m, &said, sizeof said);
        memcpy(m + 8, &now, sizeof now);
        t->b.now = now;
        (void)rtc_lite_send(t->b.l, m, sizeof m);
        rtc_lite_update(t->b.l, now); // Each in a datagram of its own
        said++;
    }
}

PURR_TEST(rtc_lite_acks_go_with_what_goes_anyway)
{
    static lite_acks t;
    PURR_REQUIRE(lite_acks_open(&t, 0.01));
    const uint8_t input[40] = {1};
    for (int ms = 0; ms < 12100; ms++) {
        const double now = ms / 1000.0;
        t.a.now = t.b.now = now;
        lite_deliver(&t.there, now);
        lite_deliver(&t.back, now);
        if (ms == 2000) t.there.sent = t.back.sent = 0; // It knows how far the other is
        if (ms % 16 == 0 && ms < 12000) lite_acks_say(&t, now, 1u);
        if (ms % 16 == 8 && ms < 12000) PURR_CHECK(rtc_lite_send_loose(t.a.l, input, sizeof input));
        rtc_lite_update(t.a.l, now);
        rtc_lite_update(t.b.l, now);
    }
    PURR_CHECK(!t.a.wrong && !t.b.wrong && t.a.count == 750u);
    PURR_CHECK(t.there.sent >= 625u && t.there.sent < 625u + 40u); // The pings and their answers, and no ack alone
    PURR_CHECK(t.back.sent < 625u + 40u);                          // Nothing was sent twice for the wait
    lite_acks_free(&t);
}

// How long after the `count` messages, of which `lost` isn't there, an end that has nothing to say acks them
static double lite_ack_after(const uint32_t count, const uint32_t lost)
{
    static lite_acks t;
    if (!lite_acks_open(&t, 0.0)) return -1.0;
    lite_acks_say(&t, 0.0, count);
    for (uint32_t i = 0; i < count; i++) {
        if (i == lost) t.back.on_the_way[i].size = 0;
        else t.back.on_the_way[i].at = 0.0;
    }
    lite_deliver(&t.back, 0.0);
    double after = -1.0;
    for (int ms = 0; ms < 200 && after < 0.0; ms++) {
        t.a.now = ms / 1000.0;
        rtc_lite_update(t.a.l, t.a.now);
        if (t.there.sent) after = ms;
    }
    lite_acks_free(&t);
    return after;
}

PURR_TEST(rtc_lite_acks_wait_little_and_never_where_it_matters)
{
    const double alone = lite_ack_after(1u, 99u);
    PURR_CHECK(alone >= 5.0 && alone <= 15.0);  // A path of no time: the other end sends again after 25 ms
    PURR_CHECK(lite_ack_after(3u, 99u) == alone);
    PURR_CHECK(lite_ack_after(8u, 99u) == 0.0); // So many may be all it can have on the way
    PURR_CHECK(lite_ack_after(3u, 1u) == 0.0);  // One is missing
}

PURR_TEST(rtc_lite_gives_up_where_nobody_answers)
{
    static lite_path nowhere;
    memset(&nowhere, 0, sizeof nowhere);
    uint64_t random = 1u;
    lite_end e = {.path = &nowhere, .random = &random};
    rtc_lite *l = rtc_lite_new((rtc_addr){0}, "PurrNet", lite_out, lite_in, &e);
    PURR_REQUIRE(l != NULL);
    for (e.now = 0.0; e.now < 1.0; e.now += 0.01) rtc_lite_update(l, e.now);
    PURR_CHECK(rtc_lite_state(l) == RTC_LITE_CONNECTING && nowhere.sent == 4u);
    for (; e.now < 2.0; e.now += 0.01) rtc_lite_update(l, e.now);
    PURR_CHECK(rtc_lite_state(l) == RTC_LITE_CLOSED);
    PURR_CHECK(!rtc_lite_send(l, "x", 1));
    rtc_lite_free(l);
}
