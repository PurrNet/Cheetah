// await Web.Fetch(url) natively: the platform's provider (platform/src/fetch.c,
// an HTTP client of our own on a thread of its own) against a server on this
// machine, which fetch.mjs starts and says the port of (PURR_FETCH_PORT).
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/platform.h"
#include "purr/time.h"
#include "purr_test.h"
#include "fetch_check.h"

static void frame(purr_local *local)
{
    purr_local_frame_time(local, 1.0f / 60.0f);
#ifdef PURR_HAS_VIEW_CORRECTIONS
    purr_local_age_views(local, 1.0f / 60.0f, 0.075f);
#endif
    purr_views views = {0};
    purr_frame(NULL, NULL, 1, NULL, NULL, 1.0f, local, &views);
}

PURR_TEST(fetch_each_case_against_a_server_on_this_machine)
{
    const char *port = getenv("PURR_FETCH_PORT");
    PURR_REQUIRE(port && *port);
    const purr_io *io = purr_platform_io_init("tests.purr.fetch", NULL);
    purr_local local = {0};
    purr_local_set_io(&local, io);
    purr_local_init(&local);
    purr_text_use(NULL, &local.heap);
    char origin[64];
    snprintf(origin, sizeof origin, "http://127.0.0.1:%s", port);
    purr_text_set(&local.Fetches.origin, purr_str_from_cstr(origin), PURR_IN_LOCAL);
    // Frames go on while the fetches do: the task polls each one once a frame
    while (!local.Fetches.done) frame(&local);
    PURR_CHECK(check_fetches(&local) == 0);
    purr_local_free(&local);
}

PURR_TEST(fetch_tickets_for_what_isnt_a_url_and_for_one_forgotten_in_flight)
{
    const char *port = getenv("PURR_FETCH_PORT");
    PURR_REQUIRE(port && *port);
    const purr_io *io = purr_platform_io_init("tests.purr.fetch", NULL);
    // Not a URL: refused by the engine, before any provider is asked
    const uint32_t bad = purr_web_fetch_begin(io, purr_str_from_cstr("file:///etc/passwd"));
    PURR_CHECK(bad == PURR_FETCH_INVALID_URL);
    purr_io_list_result result;
    PURR_CHECK(purr_web_fetch_poll(io, bad, &result) && !result.ok && result.error == PURR_IO_INVALID_PATH);
    PURR_CHECK(purr_web_fetch_begin(io, purr_str_from_cstr("")) == PURR_FETCH_INVALID_URL);
    PURR_CHECK(purr_web_fetch_begin(io, purr_str_from_cstr("http://")) == PURR_FETCH_INVALID_URL);
    // One that's going when nobody will poll it again (local state that goes):
    // forgotten, which stops it; nothing waits for that
    char url[64];
    snprintf(url, sizeof url, "http://127.0.0.1:%s/endless", port);
    const uint32_t ticket = purr_web_fetch_begin(io, purr_str_from_cstr(url));
    PURR_REQUIRE(ticket && ticket != PURR_FETCH_INVALID_URL);
    purr_web_fetch_forget(io, ticket);
    // A ticket nobody has is a fetch that failed
    PURR_CHECK(purr_web_fetch_poll(io, ticket + 1000u, &result) && result.error == PURR_IO_FAILED);
}

// A provider that only notes the time limit it's handed
static float limit_given;

static uint32_t note_limit(void *user, const char *method, const char *url, const char *headers, const uint8_t *body,
                           const uint32_t size, const float timeout)
{
    (void)user;
    (void)method;
    (void)url;
    (void)headers;
    (void)body;
    (void)size;
    limit_given = timeout;
    return 7;
}

PURR_TEST(fetch_time_limits_reach_a_provider_as_seconds_or_none)
{
    const purr_io fake = {.request_begin = note_limit};
    const purr_str url = purr_str_from_cstr("http://example.com/");
    const purr_str method = purr_str_from_cstr("GET");
    const purr_str headers = purr_str_from_cstr("");
    const purr_list body = {0};
    // 0, less and no number are no limit, and none is longer than the longest
    static const float given[] = {5.0f, 0.25f, 0.0f, -1.0f, NAN, -INFINITY, INFINITY, 2000000.0f};
    static const float want[] = {5.0f, 0.25f, 0.0f, 0.0f, 0.0f, 0.0f, PURR_REQUEST_TIMEOUT_MOST, PURR_REQUEST_TIMEOUT_MOST};
    for (size_t i = 0; i < sizeof given / sizeof given[0]; i++) {
        limit_given = -2.0f;
        PURR_CHECK(purr_web_request_begin(&fake, url, method, headers, body, given[i]) == 7);
        PURR_CHECK(limit_given == want[i]);
    }
}

PURR_TEST(fetch_a_request_past_its_time_limit_is_timed_out_where_its_polled)
{
    const char *port = getenv("PURR_FETCH_PORT");
    PURR_REQUIRE(port && *port);
    const purr_io *io = purr_platform_io_init("tests.purr.fetch", NULL);
    char url[64];
    snprintf(url, sizeof url, "http://127.0.0.1:%s/silent", port);
    const purr_list body = {0};
    const uint64_t began = purr_time_now_ns();
    const uint32_t ticket = purr_web_request_begin(io, purr_str_from_cstr(url), purr_str_from_cstr("GET"), purr_str_from_cstr(""),
                                                   body, 0.2f);
    PURR_REQUIRE(ticket && ticket != PURR_FETCH_INVALID_URL && ticket != PURR_REQUEST_INVALID);
    purr_web_answer answer;
    PURR_CHECK(!purr_web_request_poll(io, ticket, &answer)); // Not before its limit
    while (!purr_web_request_poll(io, ticket, &answer)) purr_yield();
    PURR_CHECK(!answer.ok && answer.error == PURR_IO_TIMED_OUT && answer.status == 0);
    PURR_CHECK(purr_time_now_ns() - began >= 200000000ull); // The limit itself, and nothing sooner
    purr_web_fetch_forget(io, ticket); // As a task does once it has its answer: the ticket is gone either way
    // The same server with no limit goes on, until it's forgotten
    const uint32_t unlimited = purr_web_request_begin(io, purr_str_from_cstr(url), purr_str_from_cstr("GET"),
                                                      purr_str_from_cstr(""), body, 0.0f);
    PURR_REQUIRE(unlimited);
    for (int i = 0; i < 1000; i++) PURR_CHECK(!purr_web_request_poll(io, unlimited, &answer));
    purr_web_fetch_forget(io, unlimited);
}
