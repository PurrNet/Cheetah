#include "game.h"
#include "purr_test.h"
#include "purr/debug.h"

static int said;

static void hear(const int kind, const char *text, const char *file, const int line)
{
    (void)text; (void)file; (void)line;
    said += kind == PURR_DEBUG_ERROR;
}

PURR_TEST(objects_placed)
{
    static purr_world world;
    static purr_local local;
    static purr_views views;
    purr_debug_log_to(hear);
    purr_local_init(&local);
    purr_world_init(&world, 1.0f);
    for (int t = 1; t < 10; t++) {
        purr_world_tick(&world);
        const uint64_t hash = purr_world_hash(&world);
        purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
        PURR_CHECK(purr_world_hash(&world) == hash);
        const Seen *seen = &local.Seen;
        PURR_CHECK(seen->twice == 312); // One list by two names, the second time with what the first one added
        PURR_CHECK(seen->marks == t * 100 + 2 + t - 1); // The match's, which the one placed here changes nothing of
        if (t > 1) PURR_CHECK(seen->own == 900000 + t * 1000 + 2 + (t - 1) * 10); // Its own, from the frame after it's placed
        PURR_CHECK(seen->waited == (t < 3 ? 0 : 1) && seen->later == (t < 3 ? 0 : 3)); // The match's list, as it grew meanwhile
    }
    purr_debug_log_to(NULL);
    PURR_CHECK(said == 0);
    purr_local_free(&local);
    purr_world_free(&world);
}
