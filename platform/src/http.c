// HTTP/1.1 of our own (RFC 9112: the status line, headers, a body by its length or in chunks, redirects), over the
// sockets of rtc/net.c and, for https://, the system's TLS that the relay's connection uses (rtc/tls.c: SChannel, Secure
// Transport, OpenSSL, and Java's SSLEngine on Android), so nothing that asks carries anyone else's code for it. The web
// has the page's fetch instead (purr.js).
//
// It runs on the caller's thread and waits there: `stop` is asked wherever it does. Only the system's name lookup can't
// be interrupted, and it ends as that returns.

#include "http.h"

#ifndef __wasm__

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rtc/rtc.h"
#include "purr/page.h"
#include "purr/time.h"

enum {
    BUFFER = 65536, // What comes, before it's given: the head has to fit
    LONGEST_LINE = 1024, // A chunk's size
    WITH_HEAD = 16384,   // How much of a request's body goes in the same send as its head
    PLACES = 8,     // Addresses of one name that are tried
    SLICE = 50,     // Milliseconds waited before `stop` is asked again
};
#define HEAD_START 250000000u // Nanoseconds the first address has for itself before the next is tried beside it

typedef struct request {
    purr_http *of;
    bool secure;
    char host[256];
    uint16_t port;
    char *target; // The path and query, as the request line says it
    rtc_socket socket;
    rtc_tls *tls;
    // What this exchange sends: the caller's own, or after a redirect that turns a request into a GET, that
    const char *method;
    const uint8_t *body;
    size_t body_size;
    bool strange;    // It was sent on to another origin: what proves who asks stays with the first
    uint64_t heard;  // When anything last moved
    purr_http_end why;
    uint8_t *in;     // What came, from `at` to `size` not read yet
    size_t size, at;
} request;

static bool ends(request *q, const purr_http_end why)
{
    q->why = why;
    return false;
}

// Whether it goes on: false, and `why`, once nobody wants it or it has been silent too long.
static bool goes_on(request *q)
{
    const purr_http *h = q->of;
    if (h->stop && h->stop(h->user)) return ends(q, PURR_HTTP_STOPPED);
    if (h->silence && purr_time_now_ns() - q->heard >= h->silence) return ends(q, PURR_HTTP_SILENT);
    return true;
}

static bool linger(request *q, const bool takes, const bool sends)
{
    if (!goes_on(q)) return false;
    rtc_socket_wait(q->socket, takes, sends, SLICE);
    return true;
}

// ---------------------------------------------------------------------------
// Addresses

// A byte the request line can't carry as it is (a space, a control, or one past ASCII), which would end the line or a
// header: a target sends it as %XX, as a browser's fetch does, and a host can't have it.
static bool unsendable(const unsigned char c)
{
    return c <= 0x20 || c >= 0x7F;
}

// host[:port] into `host` and `port`; false for anything else.
static bool parse_host(const char *text, const size_t size, char host[256], uint16_t *port)
{
    if (!size || size >= 256 || text[0] == '[') return false;
    for (size_t i = 0; i < size; i++)
        if (unsendable((unsigned char)text[i]) || text[i] == '@') return false;
    memcpy(host, text, size);
    host[size] = 0;
    char *colon = strchr(host, ':');
    if (colon) {
        char *rest = NULL;
        const unsigned long given = strtoul(colon + 1, &rest, 10);
        if (!isdigit((unsigned char)colon[1]) || *rest || !given || given > 65535) return false;
        *port = (uint16_t)given;
        *colon = 0;
    }
    return host[0] != 0;
}

// http://host[:port][/path[?query]][#fragment]: false for anything else.
static bool parse_url(const char *url, request *q)
{
    free(q->target);
    q->target = NULL;
    q->secure = strncmp(url, "https://", 8) == 0;
    if (!q->secure && strncmp(url, "http://", 7) != 0) return false;
    const char *host = url + (q->secure ? 8 : 7);
    const char *end = host + strcspn(host, "/?#");
    q->port = q->secure ? 443 : 80;
    if (!parse_host(host, (size_t)(end - host), q->host, &q->port)) return false;
    const char *stop = end + strcspn(end, "#"); // The fragment stays here
    const size_t target_size = (size_t)(stop - end);
    q->target = purr_alloc(target_size * 3u + 2u);
    size_t n = 0;
    if (!target_size || end[0] == '?') q->target[n++] = '/';
    for (size_t i = 0; i < target_size; i++) {
        const unsigned char c = (unsigned char)end[i];
        if (unsendable(c)) {
            static const char digits[] = "0123456789ABCDEF";
            q->target[n++] = '%';
            q->target[n++] = digits[c >> 4];
            q->target[n++] = digits[c & 15];
        } else {
            q->target[n++] = (char)c;
        }
    }
    q->target[n] = 0;
    return true;
}

// ":8080", or "" for the scheme's own.
static void say_port(const request *q, char out[8])
{
    out[0] = 0;
    if (q->port != (q->secure ? 443 : 80)) snprintf(out, 8, ":%u", q->port);
}

// Where a redirect goes: `location` as it is when it's a URL, from the host's root when it starts with '/', and else
// beside the current target.
static char *resolve(const request *q, const char *location)
{
    const char *scheme = q->secure ? "https:" : "http:";
    size_t letters = 0; // A scheme's, whichever it is
    while (isalnum((unsigned char)location[letters]) || location[letters] == '+' || location[letters] == '-') letters++;
    const bool whole = letters && strncmp(location + letters, "://", 3) == 0;
    const bool host_too = strncmp(location, "//", 2) == 0;
    char port[8];
    say_port(q, port);
    size_t base = 0; // How much of the current target the location goes after
    if (location[0] != '/') {
        const char *slash = strrchr(q->target, '/');
        const char *query = strchr(q->target, '?');
        if (slash && (!query || slash < query)) base = (size_t)(slash - q->target) + 1;
    }
    const size_t size = strlen(scheme) + 2 + strlen(q->host) + strlen(port) + base + strlen(location) + 1;
    char *out = purr_alloc(size);
    if (whole) snprintf(out, size, "%s", location);
    else if (host_too) snprintf(out, size, "%s%s", scheme, location);
    else snprintf(out, size, "%s//%s%s%.*s%s", scheme, q->host, port, (int)base, q->target, location);
    return out;
}

// ---------------------------------------------------------------------------
// The way there

static const char *environment(const char *name, const char *other)
{
    const char *value = getenv(name);
    if (!value || !*value) value = other ? getenv(other) : NULL;
    return value && *value ? value : NULL;
}

// Whether no_proxy has the host: itself, a domain it's in, or `*`.
static bool goes_direct(const char *host)
{
    const char *list = environment("no_proxy", "NO_PROXY");
    const size_t size = strlen(host);
    for (const char *at = list; at && *at;) {
        at += strspn(at, ", ");
        const size_t n = strcspn(at, ", ");
        if (n == 1 && *at == '*') return true;
        const char *name = *at == '.' ? at + 1 : at;
        const size_t length = n - (size_t)(name - at);
        if (n && length && length <= size) {
            size_t i = 0;
            while (i < length && tolower((unsigned char)host[size - length + i]) == tolower((unsigned char)name[i])) i++;
            if (i == length && (size == length || host[size - length - 1] == '.')) return true;
        }
        at += n;
    }
    return false;
}

typedef struct proxy {
    char host[256];
    uint16_t port;
    char proves[512]; // Its Proxy-Authorization header with its "\r\n", or ""
} proxy;

static void base64(const char *text, char *out)
{
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const size_t size = strlen(text);
    for (size_t i = 0; i < size; i += 3) {
        const uint32_t a = (uint8_t)text[i], b = i + 1 < size ? (uint8_t)text[i + 1] : 0, c = i + 2 < size ? (uint8_t)text[i + 2] : 0;
        const uint32_t bits = a << 16 | b << 8 | c;
        *out++ = digits[bits >> 18];
        *out++ = digits[bits >> 12 & 63];
        *out++ = i + 1 < size ? digits[bits >> 6 & 63] : '=';
        *out++ = i + 2 < size ? digits[bits & 63] : '=';
    }
    *out = 0;
}

static int hex(const char c)
{
    return c >= '0' && c <= '9' ? c - '0' : (c | 0x20) >= 'a' && (c | 0x20) <= 'f' ? (c | 0x20) - 'a' + 10 : -1;
}

// The proxy the environment names for the request, as curl reads it: https_proxy or HTTPS_PROXY, http_proxy (in capitals
// it may be a web server's own header), or all_proxy; [http://][name:password@]host[:1080]. 0 for none, and -1 for one
// this can't go through.
static int find_proxy(const request *q, proxy *p)
{
    const char *value = q->secure ? environment("https_proxy", "HTTPS_PROXY") : environment("http_proxy", NULL);
    if (!value) value = environment("all_proxy", "ALL_PROXY");
    if (!value || goes_direct(q->host)) return 0;
    const char *scheme = strstr(value, "://");
    if (scheme && strncmp(value, "http://", 7) != 0) return -1;
    const char *from = scheme ? scheme + 3 : value;
    const char *end = from + strcspn(from, "/");
    const char *at = NULL;
    for (const char *c = from; c < end; c++)
        if (*c == '@') at = c;
    p->proves[0] = 0;
    if (at) {
        char name[256];
        size_t n = 0;
        for (const char *c = from; c < at; c++) {
            const int high = *c == '%' && at - c > 2 ? hex(c[1]) : -1, low = high >= 0 ? hex(c[2]) : -1;
            if (n + 1 >= sizeof name) return -1;
            name[n++] = low >= 0 ? (char)(high << 4 | low) : *c;
            if (low >= 0) c += 2;
        }
        name[n] = 0;
        char encoded[352];
        base64(name, encoded);
        snprintf(p->proves, sizeof p->proves, "Proxy-Authorization: Basic %s\r\n", encoded);
        from = at + 1;
    }
    p->port = 1080;
    return parse_host(from, (size_t)(end - from), p->host, &p->port) ? 1 : -1;
}

// A connection to one of a name's addresses: the first in the system's order, and each next beside the ones before it
// where they take longer than a moment, or at once where they can't be reached.
static bool connect_to(request *q, const char *host, const uint16_t port)
{
    rtc_place places[PLACES];
    rtc_socket trying[PLACES];
    const uint32_t count = rtc_tcp_places(host, port, places, PLACES);
    if (!count) return ends(q, PURR_HTTP_NO_HOST);
    uint32_t begun = 0;
    uint64_t next = 0;
    q->why = PURR_HTTP_NO_ANSWER;
    for (;;) {
        rtc_socket waits = RTC_NO_SOCKET;
        for (uint32_t i = 0; i < begun && q->socket == RTC_NO_SOCKET; i++) {
            if (trying[i] == RTC_NO_SOCKET) continue;
            const int connected = rtc_tcp_connected(trying[i]);
            if (connected > 0) q->socket = trying[i];
            else if (connected < 0) rtc_socket_close(trying[i]);
            else waits = trying[i];
            if (connected) trying[i] = RTC_NO_SOCKET;
        }
        if (q->socket != RTC_NO_SOCKET) break;
        const uint64_t now = purr_time_now_ns();
        if (begun < count && (waits == RTC_NO_SOCKET || now >= next)) {
            trying[begun] = rtc_tcp_connect_place(&places[begun]);
            begun++;
            next = now + HEAD_START;
            continue;
        }
        if (waits == RTC_NO_SOCKET || !goes_on(q)) break;
        rtc_socket_wait(waits, false, true, begun > 1 || begun < count ? 10 : SLICE);
    }
    for (uint32_t i = 0; i < begun; i++) rtc_socket_close(trying[i]);
    q->heard = purr_time_now_ns();
    return q->socket != RTC_NO_SOCKET;
}

// What has come already is kept, without waiting for more: a server may answer before it has the whole request and
// close, and a connection that's reset takes with it what wasn't read. False once there's nothing more to listen for.
static bool keep_early(request *q)
{
    if (q->size == BUFFER) return false;
    uint8_t *to = q->in + q->size;
    const int got = q->tls ? rtc_tls_receive(q->tls, q->socket, to, BUFFER - q->size)
                           : rtc_tcp_receive(q->socket, to, BUFFER - q->size);
    if (got > 0) q->size += (size_t)got;
    return got >= 0;
}

// An answer's status once its head is whole, whose size with the empty line that ends it is `size`: 0 until then, and -1
// where what came is no answer. `scanned` is where to look on from.
static int whole_head(const request *q, const size_t scanned, size_t *size)
{
    for (size_t i = scanned; i + 4 <= q->size; i++) {
        if (memcmp(q->in + i, "\r\n\r\n", 4) != 0) continue;
        const char *head = (const char *)q->in + q->at;
        *size = i + 4 - q->at;
        const int status = strncmp(head, "HTTP/1.", 7) == 0 && *size >= 15 ? atoi(head + 9) : 0;
        return status < 200 || status > 999 ? -1 : status;
    }
    return 0;
}

static bool send_all(request *q, const void *data, const size_t size)
{
    bool listens = true;
    for (size_t sent = 0; sent < size;) {
        const uint8_t *from = (const uint8_t *)data + sent;
        const int moved = q->tls ? rtc_tls_send(q->tls, q->socket, from, size - sent) : rtc_tcp_send(q->socket, from, size - sent);
        if (moved < 0) return ends(q, PURR_HTTP_CUT);
        if (moved > 0) q->heard = purr_time_now_ns();
        if (moved == 0) {
            listens = listens && keep_early(q);
            size_t head;
            if (whole_head(q, q->at, &head) >= 400) return ends(q, PURR_HTTP_CUT); // It takes no more (RFC 9112, 9.3)
        }
        if (moved == 0 ? !linger(q, listens, true) : !goes_on(q)) return false;
        sent += (size_t)moved;
    }
    return true;
}

// More of what comes, after what isn't read yet: 1 for some, 0 for the connection's end, -1 where this ends, and `why`.
static int more(request *q)
{
    if (q->at) {
        memmove(q->in, q->in + q->at, q->size - q->at);
        q->size -= q->at;
        q->at = 0;
    }
    if (q->size == BUFFER) {
        ends(q, PURR_HTTP_CUT); // A head or a line past what's allowed
        return -1;
    }
    for (;;) {
        uint8_t *to = q->in + q->size;
        const int got = q->tls ? rtc_tls_receive(q->tls, q->socket, to, BUFFER - q->size)
                               : rtc_tcp_receive(q->socket, to, BUFFER - q->size);
        if (got < 0) return 0;
        if (got > 0) {
            q->size += (size_t)got;
            q->heard = purr_time_now_ns();
            return goes_on(q) ? 1 : -1;
        }
        if (!linger(q, true, false)) return -1;
    }
}

// An answer's head, whole and as text from `at` on: its size with the empty line that ends it, its last line's end kept.
// 0 where none came.
static size_t read_head(request *q, int *status)
{
    size_t scanned = q->at;
    for (;;) {
        size_t size;
        *status = whole_head(q, scanned, &size);
        if (*status < 0) return ends(q, PURR_HTTP_CUT);
        if (*status) {
            q->in[q->at + size - 2] = 0;
            return size;
        }
        scanned = q->size - q->at > 3 ? q->size - q->at - 3 : 0; // As `more` moves it to the start
        const int got = more(q);
        if (got == 0) ends(q, PURR_HTTP_CUT);
        if (got <= 0) return 0;
    }
}

// Connects, through a proxy where there's one, with TLS over it for https://. `plain` says that the request itself goes to
// a proxy, by its whole address.
static bool open_request(request *q, proxy *p, bool *plain)
{
    const int by = q->of->proxy ? find_proxy(q, p) : 0;
    *plain = by > 0 && !q->secure;
    if (by < 0) return ends(q, PURR_HTTP_BAD_PROXY);
    if (!connect_to(q, by ? p->host : q->host, by ? p->port : q->port)) return false;
    if (!q->secure) return true;
    if (by) {
        char ask[1200];
        const int n = snprintf(ask, sizeof ask, "CONNECT %s:%u HTTP/1.1\r\nHost: %s:%u\r\n%s\r\n", q->host, q->port, q->host,
                               q->port, p->proves);
        int status = 0;
        if (!send_all(q, ask, (size_t)n)) return false;
        const size_t head = read_head(q, &status);
        if (!head) return false;
        q->at = q->size = 0;
        if (status > 299) return ends(q, PURR_HTTP_BAD_PROXY);
    }
    q->tls = rtc_tls_new(q->host);
    if (!q->tls) return ends(q, rtc_tls_here() ? PURR_HTTP_NO_TLS : PURR_HTTP_NO_OPENSSL);
    for (;;) {
        const int done = rtc_tls_handshake(q->tls, q->socket);
        if (done < 0) return ends(q, PURR_HTTP_NO_TLS);
        if (done > 0) return true;
        if (!linger(q, true, false)) return false;
    }
}

// ---------------------------------------------------------------------------
// The request

// Whether a header's line is of `name`, letters in any case.
static bool names(const char *line, const char *name)
{
    size_t i = 0;
    while (name[i] && line[i] && (line[i] | 0x20) == (name[i] | 0x20)) i++;
    return !name[i] && line[i] == ':';
}

static bool has_header(const char *headers, const char *name)
{
    for (const char *line = headers; line && *line; line = strstr(line, "\r\n"), line = line ? line + 2 : NULL)
        if (names(line, name)) return true;
    return false;
}

// The caller's own headers as they are, less, for another origin than the one they were written for, those that prove who
// asks: a browser's fetch keeps them back too.
static char *own_headers(const request *q)
{
    const char *headers = q->of->headers ? q->of->headers : "";
    char *out = purr_alloc(strlen(headers) + 1), *to = out;
    for (const char *line = headers; *line;) {
        const char *end = strstr(line, "\r\n");
        const size_t size = end ? (size_t)(end - line) + 2 : strlen(line);
        if (!q->strange || !(names(line, "Authorization") || names(line, "Cookie") || names(line, "Proxy-Authorization"))) {
            memcpy(to, line, size);
            to += size;
        }
        line += size;
    }
    *to = 0;
    return out;
}

static bool send_request(request *q, const proxy *p, const bool plain)
{
    char port[8], length[48] = "", whole[300] = "";
    say_port(q, port);
    if (plain) snprintf(whole, sizeof whole, "http://%s%s", q->host, port);
    char *own = own_headers(q);
    const bool sends = q->body_size > 0 || strcmp(q->method, "POST") == 0 || strcmp(q->method, "PUT") == 0
                    || strcmp(q->method, "PATCH") == 0;
    if (sends) snprintf(length, sizeof length, "Content-Length: %zu\r\n", q->body_size);
    // The body goes in the head's own send, as far as it fits: a server can answer by the head alone and close, and a body
    // that comes after that resets the connection
    const size_t with = q->body_size < WITH_HEAD ? q->body_size : WITH_HEAD;
    const size_t room = strlen(q->method) + strlen(q->target) + strlen(own) + sizeof whole + sizeof q->host + sizeof p->proves + 200 + with;
    char *text = purr_alloc(room);
    // What the caller didn't say of the first two is said for it
    const int n = snprintf(text, room, "%s %s%s HTTP/1.1\r\nHost: %s%s\r\n%s%s%s%s%sConnection: close\r\n\r\n", q->method, whole,
                           q->target, q->host, port, has_header(own, "User-Agent") ? "" : "User-Agent: purr\r\n",
                           has_header(own, "Accept") ? "" : "Accept: */*\r\n", own, plain ? p->proves : "", length);
    if (with) memcpy(text + n, q->body, with);
    const bool ok = send_all(q, text, (size_t)n + with) && (q->body_size == with || send_all(q, q->body + with, q->body_size - with));
    free(text);
    free(own);
    return ok || q->why == PURR_HTTP_CUT; // A server that took no more of it may have answered first
}

// ---------------------------------------------------------------------------
// The answer

// A header's value in the answer's head, by name: NULL if it isn't there, and else its first byte, with `size` its length
// to its line's end, spaces around it left out. The head stays as it is, so every header can be found.
static const char *header(const char *head, const char *name, size_t *size)
{
    *size = 0;
    for (const char *line = strstr(head, "\r\n"); line; line = strstr(line, "\r\n")) {
        line += 2;
        if (!*line) break;
        if (!names(line, name)) continue;
        const char *value = line + strlen(name) + 1;
        while (*value == ' ' || *value == '\t') value++;
        const char *end = strstr(value, "\r\n");
        size_t length = end ? (size_t)(end - value) : strlen(value);
        while (length && (value[length - 1] == ' ' || value[length - 1] == '\t')) length--;
        *size = length;
        return value;
    }
    return NULL;
}

static char *copy(const char *text, const size_t size)
{
    char *out = purr_alloc(size + 1);
    memcpy(out, text, size);
    out[size] = 0;
    return out;
}

// `size` bytes of the body given as they come, or as many as come before the connection's end where `ended` isn't NULL.
static bool give(request *q, uint64_t size, bool *ended)
{
    const purr_http *h = q->of;
    while (size) {
        if (q->at == q->size) {
            const int got = more(q);
            if (got < 0) return false;
            if (got == 0) return ended ? *ended = true : ends(q, PURR_HTTP_CUT);
        }
        const size_t have = q->size - q->at, n = have < size ? have : (size_t)size;
        if (h->take && !h->take(h->user, q->in + q->at, n)) return ends(q, PURR_HTTP_LEFT);
        q->at += n;
        size -= n;
    }
    return true;
}

// Each chunk: its size in hex on a line, its bytes, and a line's end; a chunk of 0 ends them.
static bool give_chunks(request *q)
{
    for (;;) {
        uint8_t *line;
        while (!(line = memchr(q->in + q->at, '\n', q->size - q->at))) {
            if (q->size - q->at > LONGEST_LINE) return ends(q, PURR_HTTP_CUT);
            const int got = more(q);
            if (got < 0) return false;
            if (got == 0) return ends(q, PURR_HTTP_CUT);
        }
        *line = 0; // As text, for the number
        if (!isxdigit(q->in[q->at])) return ends(q, PURR_HTTP_CUT);
        const uint64_t size = strtoull((const char *)q->in + q->at, NULL, 16);
        q->at = (size_t)(line - q->in) + 1;
        if (!size) return true;
        if (!give(q, size, NULL)) return false;
        while (q->size - q->at < 2) {
            const int got = more(q);
            if (got < 0) return false;
            if (got == 0) return ends(q, PURR_HTTP_CUT);
        }
        q->at += 2;
    }
}

// The answer to the request, its body given; or where it's sent on to, in `location` (malloc'd).
static bool answer(request *q, int *status, char **location)
{
    purr_http *h = q->of;
    const size_t size = read_head(q, status);
    if (!size) return false;
    const char *head = (const char *)q->in + q->at;
    size_t length_size, encoding_size, location_size, range_size;
    const char *length = header(head, "Content-Length", &length_size);
    const char *encoding = header(head, "Transfer-Encoding", &encoding_size);
    const char *to = header(head, "Location", &location_size);
    const char *range = header(head, "Content-Range", &range_size);
    purr_http_head said = {.status = *status};
    if (encoding) {
        // The one encoding has to be chunked: none packs the body
        static const char chunked[] = "chunked";
        size_t i = 0;
        while (i < encoding_size && chunked[i] && (encoding[i] | 0x20) == chunked[i]) i++;
        if (encoding_size != sizeof chunked - 1 || i != encoding_size) return ends(q, PURR_HTTP_CUT);
    } else if (length) {
        if (!length_size) return ends(q, PURR_HTTP_CUT);
        for (size_t i = 0; i < length_size; i++) {
            if (length[i] < '0' || length[i] > '9') return ends(q, PURR_HTTP_CUT);
            if (said.length <= UINT64_C(1) << 60) said.length = said.length * 10u + (uint64_t)(length[i] - '0');
        }
        said.has_length = true;
    }
    const bool redirect = *status == 301 || *status == 302 || *status == 303 || *status == 307 || *status == 308;
    if (redirect && to && h->redirects) {
        *location = copy(to, location_size);
        return true; // The body, if any, isn't wanted
    }
    // Answers that have no body, whatever their headers say
    const bool bare = strcmp(q->method, "HEAD") == 0 || *status == 204 || *status == 304;
    if (bare) said = (purr_http_head){.status = *status};
    char *ranges = copy(range ? range : "", range_size);
    said.range = ranges;
    const bool wanted = !h->head || h->head(h->user, &said);
    free(ranges);
    if (!wanted) return ends(q, PURR_HTTP_LEFT);
    q->at += size;
    if (bare) return true;
    if (encoding) return give_chunks(q);
    bool ended = false; // With no length, the connection's end is the body's
    return give(q, said.has_length ? said.length : UINT64_MAX, said.has_length ? NULL : &ended);
}

static void close_request(request *q)
{
    if (q->tls) rtc_tls_free(q->tls);
    q->tls = NULL;
    rtc_socket_close(q->socket);
    q->socket = RTC_NO_SOCKET;
    q->at = q->size = 0;
}

purr_http_end purr_http_ask(purr_http *h)
{
    h->told[0] = 0;
    request q = {.of = h, .socket = RTC_NO_SOCKET, .method = h->method ? h->method : "GET", .body = h->body,
                 .body_size = h->body_size, .in = purr_alloc(BUFFER), .heard = purr_time_now_ns()};
    char *url = copy(h->url, strlen(h->url));
    bool done = false;
    for (int followed = 0;; followed++) {
        request before = q;
        snprintf(h->told, sizeof h->told, "%s", url);
        before.target = NULL;
        if (!parse_url(url, &q)) {
            ends(&q, followed && h->secure && before.secure ? PURR_HTTP_INSECURE : PURR_HTTP_BAD_URL);
            break;
        }
        if (followed) {
            if (h->secure && before.secure && !q.secure) {
                ends(&q, PURR_HTTP_INSECURE);
                break;
            }
            q.strange |= before.secure != q.secure || before.port != q.port || strcmp(before.host, q.host) != 0;
        }
        proxy by;
        bool plain = false;
        int status = 0;
        char *location = NULL;
        done = open_request(&q, &by, &plain) && send_request(&q, &by, plain) && answer(&q, &status, &location);
        close_request(&q);
        if (!location) break;
        done = false;
        if (followed == h->redirects) {
            free(location);
            ends(&q, PURR_HTTP_ROUND);
            break;
        }
        // As a browser's fetch goes on: a 303 is a GET of where it says, and so is a POST's 301 or 302; a 307 or 308 is
        // the same request again
        const bool head = strcmp(q.method, "HEAD") == 0;
        if (!head && (status == 303 || ((status == 301 || status == 302) && strcmp(q.method, "POST") == 0))) {
            q.method = "GET";
            q.body = NULL;
            q.body_size = 0;
        }
        char *next = resolve(&q, location);
        free(location);
        free(url);
        url = next;
    }
    free(url);
    free(q.target);
    free(q.in);
    return done ? PURR_HTTP_DONE : q.why;
}

#endif
