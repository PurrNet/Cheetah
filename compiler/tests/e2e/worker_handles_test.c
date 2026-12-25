#include <stdlib.h>

#include "game.h"
#include "purr/worker.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;
static purr_background *pending;
static int entered;

void EnteredWorker(void) { entered++; }

static void defer(void *self, purr_background *job)
{
    (void)self;
    job->next = pending;
    pending = job;
}

static bool help(void *self, const bool helpers_only)
{
    (void)self;
    if (!pending || helpers_only) return false;
    purr_background *job = pending;
    pending = job->next;
    job->work(job->context);
    __atomic_store_n(&job->done, 1u, __ATOMIC_RELEASE);
    return true;
}

static const purr_jobs deferred = {.threads = 1, .background = defer, .help = help};

static void frame(void) { purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views); }

static void init(void)
{
    entered = 0;
    views.jobs = &deferred;
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
    frame();
}

static void finish(void)
{
    purr_local_free(&local);
    purr_world_free(&world);
    PURR_CHECK(!pending);
}

PURR_TEST(worker_handle_captures_a_grid_before_a_later_argument_changes_it)
{
    init();
    PURR_REQUIRE(pending);
    while (help(NULL, false)) { }
    for (int i = 0; i < 4; i++) frame();
    PURR_CHECK(entered == 1);
    PURR_CHECK(local.State.one == 5 && local.State.two == 5);
    finish();
}

PURR_TEST(worker_cancelling_one_waiter_preserves_the_other_consumer)
{
    init();
    local.State.cancelFirst = true;
    local.State.dropBuild = true;
    frame();
    while (help(NULL, false)) { }
    for (int i = 0; i < 4; i++) frame();
    PURR_CHECK(entered == 1);
    PURR_CHECK(local.State.one == 0 && local.State.two == 5);
    finish();
}

PURR_TEST(worker_cancelling_its_handle_ends_both_waiters_and_skips_queued_work)
{
    init();
    local.State.cancelBuild = true;
    frame();
    while (help(NULL, false)) { }
    for (int i = 0; i < 4; i++) frame();
    PURR_CHECK(entered == 0);
    PURR_CHECK(local.State.one == 0 && local.State.two == 0);
    finish();
}

PURR_TEST(worker_abandons_queued_work_after_its_last_consumer_disappears)
{
    init();
    local.State.cancelFirst = true;
    local.State.cancelSecond = true;
    local.State.dropBuild = true;
    frame();
    while (help(NULL, false)) { }
    for (int i = 0; i < 4; i++) frame();
    PURR_CHECK(entered == 0);
    PURR_CHECK(local.State.one == 0 && local.State.two == 0);
    finish();
}

PURR_TEST(worker_handle_restarts_from_its_owned_grid_after_restore)
{
    init();
    const uint32_t size = purr_local_pack(&local, NULL, 0);
    void *bytes = malloc(size);
    PURR_REQUIRE(bytes);
    PURR_REQUIRE(purr_local_pack(&local, bytes, size) == size);
    PURR_REQUIRE(purr_local_unpack(&local, bytes, size));
    free(bytes);
    for (int i = 0; i < 6; i++) {
        frame();
        while (help(NULL, false)) { }
    }
    PURR_CHECK(entered == 1);
    PURR_CHECK(local.State.one == 5 && local.State.two == 5);
    finish();
}

PURR_TEST(worker_handle_reload_keeps_consumers_and_restarts_owned_input)
{
    init();
    const purr_task_handle_value handle = local.State.build;
    PURR_REQUIRE(pending);
    purr_local_rebind_resources(&local, true);
    PURR_CHECK(!pending && entered == 0);
    PURR_CHECK(purr_task_handle_equal(handle, local.State.build));
    for (int i = 0; i < 6; i++) {
        frame();
        while (help(NULL, false)) { }
    }
    PURR_CHECK(entered == 1);
    PURR_CHECK(local.State.one == 5 && local.State.two == 5);
    finish();
}
