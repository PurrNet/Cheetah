// A run of a game that keeps the server's store, through the real standard host and the platform's
// files (in a folder of the test's): the run has no clock, so it repeats, and its store is carried out as each tick
// ends, its answers reaching the next tick every run. On the provider's own thread they reached whichever tick was
// running as the disk finished.
#include <string.h>

#include "game.h"
#include "purr/run.h"
#include "purr_test.h"
#include "embedded.h"

static void frame(void)
{
    purr_platform_embed_frame(NULL, purr_f2(320, 180));
    PURR_CHECK(purr_run_frame(NULL, 1.0f / 60.0f) == PURR_KEEP_RUNNING);
}

PURR_TEST(store_headless_answers_reach_the_tick_after_they_were_asked)
{
    purr_run_game = &purr_host_game_api;
    purr_run_now = purr_run_frame_now = 0;
    purr_run_embedded = purr_run_starts = true;
    memset(&purr_run_devices, 0, sizeof purr_run_devices);
    purr_platform_embed_frame(NULL, purr_f2(320, 180));
    purr_run_configure(&(purr_run_desc){0});
    purr_run_headless = true; // As a run is
    purr_run_data_directory = "store_headless_files";
    purr_run_begin();
    // The game's files, with no thread of their own
    PURR_REQUIRE(purr_run_store != NULL && purr_run_store->read && purr_run_store->write);
    PURR_CHECK(!purr_run_store->post && !purr_run_store->settle);
    (void)purr_run_store->remove(purr_run_store->user, "Purr", true, true); // What an earlier run left
    for (int i = 0; i < 40; i++) frame();
    const purr_world *w = purr_session_server_world(purr_run_session);
    PURR_REQUIRE(w != NULL && w->Time.tick > 20);
    // Asked in tick 3, carried out as it ended: the first answer in tick 4, 64 a tick after it
    PURR_CHECK(w->Kept.asked == 3);
    PURR_CHECK(w->Kept.answered == 4);
    PURR_CHECK(w->Kept.found == 400);
    const purr_io *files = purr_run_store;
    purr_run_end();
    (void)files->remove(files->user, "Purr", true, true);
}
