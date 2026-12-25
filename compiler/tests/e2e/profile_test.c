#include <string.h>

#include "game.h"
#include "purr/profile.h"
#include "purr_test.h"
#include "shown_test.h"

static purr_world world;
static purr_world plain;
static purr_local local;
static purr_views views;
static uint32_t observed_views;

void CheckProfileView(const int32_t index)
{
    PURR_CHECK(index == 0 || index == 1);
    observed_views++;
}

static bool named(const purr_profile_times *times, const uint32_t i, const char *name)
{
    return i < times->count && strcmp(times->items[i].name, name) == 0;
}

// A tick whose jobs have a profile says what its systems took, each by its
// name in Purr, and what followed them.
PURR_TEST(profile_ticks_say_their_systems)
{
    purr_profile profile = {0};
    const purr_jobs jobs = {.threads = 1, .profile = &profile}; // This thread, as a host without a pool has it
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 3; i++) purr_world_tick_on(&world, &jobs);
    PURR_CHECK(profile.ticks == 3 && world.Combat_Tally.hits == 3);
    PURR_REQUIRE(profile.systems.count == 2);
    PURR_CHECK(named(&profile.systems, 0, "Move") && named(&profile.systems, 1, "Combat.Hit"));
    PURR_CHECK(strcmp(profile.systems.items[0].source.name, "Move") == 0);
    PURR_CHECK(strstr(profile.systems.items[0].source.file, "profile.purr") != NULL);
    PURR_CHECK(profile.systems.items[0].source.line == 18u && profile.systems.items[0].source.column == 8u);
    PURR_CHECK(strstr(profile.systems.items[1].source.file, "profile_combat.purr") != NULL);
    PURR_CHECK(profile.systems.items[1].source.line == 9u && profile.systems.items[1].source.column == 8u);
    for (uint32_t i = 0; i < 2; i++) {
        const purr_profile_time *t = &profile.systems.items[i];
        PURR_CHECK(t->ms >= 0.0 && t->total >= t->ms);
    }
    PURR_CHECK(profile.systems_ms >= 0.0 && profile.changes_ms >= 0.0);

    // Measuring changes nothing: the same world as ticks nobody measured
    purr_world_init(&plain, 1.0f / 60.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&plain);
    PURR_CHECK(purr_world_hash(&plain) == purr_world_hash(&world));
    const purr_jobs unmeasured = {.threads = 1};
    purr_world_tick_on(&world, &unmeasured);
    purr_world_tick(&world);
    PURR_CHECK(profile.ticks == 3 && world.Combat_Tally.hits == 5);
    purr_profile_free(&profile);
    purr_world_free(&plain);
    purr_world_free(&world);
}

// A frame whose views have a profile says what they took, in their order.
PURR_TEST(profile_frames_say_their_views)
{
    purr_profile profile = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    purr_local_init(&local);
    views.profile = &profile;
    observed_views = 0;
    for (int i = 0; i < 2; i++) {
        shown_reset();
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    }
    PURR_CHECK(observed_views == 6);
    PURR_REQUIRE(profile.views.count == 3);
    PURR_CHECK(named(&profile.views, 0, "Backdrop") && named(&profile.views, 1, "Bodies"));
    PURR_CHECK(profile.views.items[0].source.line == 24u && profile.views.items[0].source.column == 6u);
    PURR_CHECK(strcmp(profile.views.items[2].source.name, "Combat.PresentationWithANameLongerThanTheProfilerPanelCanDisplay") == 0);
    PURR_CHECK(strlen(profile.views.items[2].name) == PURR_PROFILE_NAME - 1u);
    PURR_CHECK(strstr(profile.views.items[2].source.file, "profile_combat.purr") != NULL);
    for (uint32_t i = 0; i < 3; i++) {
        const purr_profile_time *t = &profile.views.items[i];
        PURR_CHECK(t->ms >= 0.0 && t->total >= t->ms);
    }
    PURR_CHECK(profile.ticks == 0); // Views are no tick
    PURR_CHECK(shown_count == 3); // The camera, and a circle for each body
    PURR_CHECK(shown_of(SHOWN_CAMERA) == 1 && shown_of(SHOWN_CIRCLE) == 2);

    // Without one, the same frame, and nothing measured
    purr_profile_clear(&profile);
    views.profile = NULL;
    shown_reset();
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(shown_count == 3 && profile.views.items[1].total == 0.0);
    purr_profile_free(&profile);
    purr_local_free(&local);
    purr_world_free(&world);
}
