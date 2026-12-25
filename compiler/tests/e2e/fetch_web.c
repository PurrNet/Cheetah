// await Web.Fetch(url) in a page: the page's fetch (platform/web/purr.js)
// against the server that serves the page (cmake/run_web_served_test.mjs with
// --routes platform/tests/fetch_routes.mjs), whose port the page's address
// says, and the program gets as --port=<port>.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/platform.h"
#include "fetch_check.h"

static purr_local local;

static int frame(void *user, const float seconds)
{
    (void)user;
    purr_local_frame_time(&local, seconds);
#ifdef PURR_HAS_VIEW_CORRECTIONS
    purr_local_age_views(&local, seconds, 0.075f);
#endif
    purr_views views = {0};
    purr_frame(NULL, NULL, 1, NULL, NULL, 1.0f, &local, &views);
    if (!local.Fetches.done) return PURR_KEEP_RUNNING;
    const int failures = check_fetches(&local);
    printf(failures ? "fetch: %d checks failed\n" : "fetch: every case as expected\n", failures);
    purr_local_free(&local);
    return failures ? 1 : 0;
}

int main(int argc, char **argv)
{
    const char *port = NULL;
    for (int i = 1; i < argc; i++) {
        if (strncmp(argv[i], "--port=", 7) == 0) port = argv[i] + 7;
    }
    if (!port) {
        fprintf(stderr, "fetch: --port=<the server's port> is missing from the page's address\n");
        return 2;
    }
    const purr_io *io = purr_platform_io_init("tests.purr.fetch", NULL);
    purr_local_set_io(&local, io);
    purr_local_init(&local);
    purr_text_use(NULL, &local.heap);
    char origin[64];
    snprintf(origin, sizeof origin, "http://127.0.0.1:%s", port);
    purr_text_set(&local.Fetches.origin, purr_str_from_cstr(origin), PURR_IN_LOCAL);
    purr_platform_open_headless(&(purr_headless_desc){.width = 64, .height = 64});
    purr_platform_run(frame, NULL);
}
