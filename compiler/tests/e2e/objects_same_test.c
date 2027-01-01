#include <string.h>

#include "game.h"
#include "purr_test.h"
#include "purr/debug.h"

static int said;

static void hear(const int kind, const char *text, const char *file, const int line)
{
    (void)text; (void)file; (void)line;
    said += kind == PURR_DEBUG_ERROR;
}

// Selected at tick 3: the second row, which goes at tick 8, where another has its slot at 9. `apart`: the frames of ticks 8
// and 9 are skipped, so its end is heard of once the other is there
static void play(const bool apart)
{
    static purr_world world, old[3];
    static purr_local local;
    static purr_views views;
    purr_local_init(&local);
    purr_world_init(&world, 1.0f);
    int first = 0, second = 0, fresh = 0; // How often each was hit, as this machine has heard
    for (int t = 1; t < 16; t++) {
        purr_event_log events = {0};
        purr_world_tick_events(&world, NULL, &events);
        purr_world_copy(&old[t % 3], &world);
        purr_local_events(&local, &events);
        purr_event_log_free(&events);
        first++;
        if (t <= 8) second++;
        else if (t > 9) fresh++; // (At tick 9 the second one is still the third row)
        if (apart && (t == 8 || t == 9)) continue;
        const purr_world *verified = t > 2 ? &old[(t + 1) % 3] : &world; // Two ticks ago
        purr_frame(&world, NULL, 1, verified, NULL, 1, &local, &views);
        const Fx *fx = &local.Fx;
        const int sure = t > 2 ? t - 2 : t;
        const bool selected = t >= 3 && t < 8;
        PURR_CHECK(fx->wrong == 0 && fx->twice);
        PURR_CHECK(fx->viewSame == selected);
        PURR_CHECK(fx->sureSame == (selected && sure < 8)); // (Nothing's selected once it went)
        if (t > 3 && t < 8) PURR_CHECK(!fx->hitSame && fx->hitOther);
        if (t > 9) PURR_CHECK(!fx->hitSame && !fx->hitOther);
        PURR_CHECK(fx->hitAt == (t > 3 && t < 10 ? 1 : -1));
        PURR_CHECK(fx->hitTotal == (t <= 8 ? second : t == 9 ? 1 : fresh));
        PURR_CHECK(fx->viewTotal == first);
        PURR_CHECK(fx->sureTotal == first);
        PURR_CHECK(fx->freshHits == (t < 8 ? second : fresh)); // At tick 8 what's second is the third row, not hit yet
        PURR_CHECK(fx->metCount == (t < 9 ? 2 : t == 9 ? 3 : 4) && fx->hitCount == fx->metCount);
        PURR_CHECK(fx->deaths == (t >= 8) && fx->seenDeaths == (t >= 8) && fx->clears == (t >= 8));
    }
    purr_local_free(&local);
    purr_world_free(&world);
    for (int i = 0; i < 3; i++) purr_world_free(&old[i]);
}

PURR_TEST(objects_same)
{
    purr_debug_log_to(hear);
    play(false);
    play(true);
    purr_debug_log_to(NULL);
    PURR_CHECK(said == 0); // Asking which one it is reads nothing of it
}
