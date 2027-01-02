#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/time.h"
#include "purr_test.h"

// A provider that answers "hello" two frames after it's asked, and that some addresses aren't there
static struct { int polls; bool missing, open; } fetches[8];
static uint32_t begun, open_now;

static uint32_t fetch_begin(void *user, const char *url)
{
    (void)user;
    if (begun == 8) return 0;
    fetches[begun].polls = 0;
    fetches[begun].missing = strstr(url, "missing") != NULL;
    fetches[begun].open = true;
    open_now++;
    return ++begun;
}

static bool fetch_poll(void *user, const uint32_t ticket, purr_io_error *error, uint8_t **data, uint32_t *size)
{
    (void)user;
    if (fetches[ticket - 1].polls++ < 2) return false;
    fetches[ticket - 1].open = false;
    open_now--;
    if (fetches[ticket - 1].missing) { *error = PURR_IO_NOT_FOUND; return true; }
    *size = 5;
    *data = malloc(5);
    if (*data) memcpy(*data, "hello", 5);
    return true;
}

static void fetch_forget(void *user, const uint32_t ticket)
{
    (void)user;
    if (fetches[ticket - 1].open) open_now--;
    fetches[ticket - 1].open = false;
}

PURR_TEST(objects_fetch)
{
    static purr_world world;
    static purr_local local;
    static purr_views views;
    const purr_io io = {.fetch_begin = fetch_begin, .fetch_poll = fetch_poll, .fetch_forget = fetch_forget};
    purr_local_set_io(&local, &io);
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
    for (int i = 0; i < 60 && local.F.step < 4; i++) {
        purr_world_tick(&world);
        purr_local_frame_time(&local, 1.0f / 60.0f);
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f / 60.0f, &local, &views);
    }
    PURR_CHECK(local.F.step == 4 && begun == 4 && open_now == 0);
    PURR_CHECK(local.F.first == 5);
    PURR_CHECK(local.F.grown == 93); // 6 bytes, the last of them 33: the task's one list, by either name
    PURR_CHECK(local.F.direct == 500 + 'h');
    PURR_CHECK(local.F.missing == 11);
    PURR_CHECK(local.F.late == 5);
    PURR_CHECK(local.F.made == 3);
    PURR_CHECK(world.W.n > 3);
    purr_local_free(&local);
    purr_world_free(&world);
}
