// Web only: a page that waits (`Purr.wait`) and sets the program's arguments, its relay and its
// project only then, before `Purr.start()`, as Unity's WebGL player does from its runner
// (Purr.jslib): the program runs with what the page set, not with what was there as purr.js
// loaded (platform/web/purr.js). The page (web_late_config.html) has `join=ADDRESS1` and
// `latency=80` in its address and sets `--join LATE01`: its own arguments go first and win.
// It stands in for the network, and says which relay the room the program hosts went to.

#include <stdio.h>
#include <string.h>

#include "purr/platform.h"
#include "purr_web.h"

static int failures;
static int frames;

static void check(const bool ok, const char *what)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) failures++;
}

static int frame(void *user, const float seconds)
{
    (void)user;
    (void)seconds;
    if (purr_web_eval("window.reached !== undefined")) {
        purr_web_eval("Purr.print('the room went to ' + reached + (key ? ', for project ' + key : '')), true");
        check(purr_web_eval("reached === expected.relay"), "the room goes through the relay the page named before it started the program");
        check(purr_web_eval("key === expected.key"), "for the project the page named then");
        return failures == 0 ? 0 : 1;
    }
    if (++frames > 600) {
        printf("FAIL: the program's room reached no relay in 600 frames\n");
        return 1;
    }
    return PURR_KEEP_RUNNING;
}

int main(const int argc, char **argv)
{
    printf("arguments:");
    for (int i = 1; i < argc; i++) printf(" %s", argv[i]);
    printf("\n");
    check(argc == 5 && !strcmp(argv[1], "--join") && !strcmp(argv[2], "LATE01") && !strcmp(argv[3], "--latency")
              && !strcmp(argv[4], "80"),
          "the program's arguments are the ones the page set before it started it, then its address's");
    purr_platform_open_headless(&(purr_headless_desc){.width = 64, .height = 64});
    purr_web_room_host("");
    purr_platform_run(frame, NULL);
}
