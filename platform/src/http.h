#pragma once

// One HTTP request and its answer, on the thread that asks (http.c): what a game's Web.Fetch and Web.Request run on their
// threads (fetch.c), and what an engine's plugin gets purr with (get_purr.c). It holds none of the body: what comes is
// given as it comes.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PURR_HTTP_TOLD 512u // The longest address purr_http.told has room for

typedef enum purr_http_end {
    PURR_HTTP_DONE,       // The whole answer came
    PURR_HTTP_BAD_URL,    // Not http(s)://host[:port][/path], or a redirect to what isn't; `told` has it
    PURR_HTTP_INSECURE,   // `secure`, and it was sent on from https to http; `told` has where
    PURR_HTTP_ROUND,      // More redirects than `redirects`
    PURR_HTTP_NO_HOST,    // The name isn't known
    PURR_HTTP_NO_ANSWER,  // Nothing takes a connection there
    PURR_HTTP_NO_TLS,     // No secure connection this system trusts
    PURR_HTTP_NO_OPENSSL, // Nothing to make a secure connection with: a Linux without OpenSSL
    PURR_HTTP_BAD_PROXY,  // The proxy the environment names isn't one it can go through, or refuses
    PURR_HTTP_CUT,        // The connection ended before the answer did, or what came isn't an answer
    PURR_HTTP_SILENT,     // `silence` passed with nothing heard
    PURR_HTTP_STOPPED,    // `stop` said so
    PURR_HTTP_LEFT,       // `head` or `take` said so
} purr_http_end;

typedef struct purr_http_head {
    int status;
    bool has_length;
    uint64_t length;    // Content-Length, where it says one; past 2^60 it's only known to be past it
    const char *range;  // Content-Range, "" for none. Borrowed until `head` returns
} purr_http_head;

typedef struct purr_http {
    const char *method;  // NULL is GET
    const char *url;
    const char *headers; // Its own, each with its "\r\n"; NULL for none
    const uint8_t *body;
    size_t body_size;
    int redirects;       // The most it follows. With 0 a redirect is its answer, as one with no address always is
    bool secure;         // Never from https to anything else
    bool proxy;          // Through the proxy that https_proxy or http_proxy names, but for hosts of no_proxy, as curl goes
    uint64_t silence;    // Nanoseconds of nothing that end it; 0 for none
    bool (*stop)(void *user);                                        // Asked often while it waits
    bool (*head)(void *user, const purr_http_head *head);            // Once, before the body; false leaves
    bool (*take)(void *user, const uint8_t *data, size_t size);      // The body as it comes; false leaves
    void *user;
    char told[PURR_HTTP_TOLD]; // Out: the address it was at
} purr_http;

purr_http_end purr_http_ask(purr_http *h);
