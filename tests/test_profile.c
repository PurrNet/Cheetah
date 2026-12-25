// Profiles (purr/profile.h): what ticks and frames say they spent. Times here
// are made up, never measured: a test can't rest on how fast the machine is.

#include <string.h>

#include "purr/jobs.h"
#include "purr/profile.h"
#include "purr_test.h"

#define MS UINT64_C(1000000)

PURR_TEST(profile_times_add_up_until_cleared)
{
    purr_profile p = {0};
    purr_profile_count(&p.systems, 2);
    PURR_REQUIRE(p.systems.count == 2);
    purr_profile_add(&p.systems, 0, "Move", 10 * MS, 12 * MS);
    purr_profile_add(&p.systems, 1, "Combat.Hit", 12 * MS, 13 * MS);
    purr_profile_add(&p.systems, 0, "Move", 20 * MS, 23 * MS);
    PURR_CHECK(strcmp(p.systems.items[0].name, "Move") == 0 && strcmp(p.systems.items[1].name, "Combat.Hit") == 0);
    PURR_CHECK(p.systems.items[0].ms == 3.0 && p.systems.items[0].total == 5.0);
    PURR_CHECK(p.systems.items[0].measured_ms == 5.0 && p.systems.items[0].measurements == 2);
    PURR_CHECK(p.systems.items[1].ms == 1.0 && p.systems.items[1].total == 1.0);

    purr_profile_add(&p.systems, 1, "Combat.Hit", 5 * MS, 4 * MS); // A clock that went back is no time
    PURR_CHECK(p.systems.items[1].ms == 0.0 && p.systems.items[1].total == 1.0);
    PURR_CHECK(p.systems.items[1].measured_ms == 1.0 && p.systems.items[1].measurements == 2);
    purr_profile_add(&p.systems, 7, "Nowhere", 0, MS);
    PURR_CHECK(p.systems.count == 2);

    purr_profile_clear(&p);
    PURR_CHECK(p.systems.items[0].total == 0.0 && p.systems.items[0].ms == 3.0);
    PURR_CHECK(p.systems.items[0].measured_ms == 5.0 && p.systems.items[0].measurements == 2);
    PURR_CHECK(strcmp(p.systems.items[0].name, "Move") == 0);
    purr_profile_free(&p);
    PURR_CHECK(!p.systems.items && p.systems.count == 0);
}

PURR_TEST(profile_starts_over_for_another_build)
{
    purr_profile p = {0};
    purr_profile_count(&p.systems, 2);
    purr_profile_add(&p.systems, 0, "Move", 0, 2 * MS);
    purr_profile_add(&p.systems, 1, "Hit", 0, 2 * MS);
    purr_profile_add(&p.systems, 0, "Fall", 0, MS);
    PURR_CHECK(strcmp(p.systems.items[0].name, "Fall") == 0 && p.systems.items[0].total == 1.0);
    PURR_CHECK(p.systems.items[0].measured_ms == 1.0 && p.systems.items[0].measurements == 1);
    PURR_CHECK(p.systems.items[1].total == 2.0);
    purr_profile_count(&p.systems, 3);
    PURR_CHECK(p.systems.count == 3 && p.systems.items[1].total == 0.0 && p.systems.items[1].name[0] == '\0');
    PURR_CHECK(p.systems.items[1].measured_ms == 0.0 && p.systems.items[1].measurements == 0);

    const char *name = "A.Name.That.Goes.On.For.Longer.Than.A.Profile.Keeps.Names";
    purr_profile_add(&p.systems, 2, name, 0, MS);
    purr_profile_add(&p.systems, 2, name, 0, MS);
    PURR_CHECK(strlen(p.systems.items[2].name) == PURR_PROFILE_NAME - 1 && p.systems.items[2].total == 2.0);
    purr_profile_free(&p);
}

PURR_TEST(profile_sources_own_full_names_and_locations_across_reload)
{
    purr_profile p = {0};
    char name[] = "A.Name.That.Goes.On.For.Longer.Than.A.Profile.Keeps.Names.First";
    char file[] = "packages/grass/grass.purr";
    purr_profile_source source = {name, file, 120u, 6u};
    purr_profile_sources(&p.views, 1, &source);
    purr_profile_time *time = &p.views.items[0];
    PURR_CHECK(time->source.name != name && time->source.file != file);
    PURR_CHECK(strcmp(time->source.name, name) == 0 && strcmp(time->source.file, file) == 0);
    PURR_CHECK(time->source.line == 120u && time->source.column == 6u && time->measurements == 0);
    purr_profile_add(&p.views, 0, name, 0, MS);
    purr_profile_sources(&p.views, 1, &source);
    PURR_CHECK(time->measurements == 1 && time->total == 1.0);
    name[0] = 'B';
    file[0] = 'P';
    PURR_CHECK(time->source.name[0] == 'A' && time->source.file[0] == 'p');
    purr_profile_clear(&p);
    PURR_CHECK(time->measurements == 1 && time->source.line == 120u);

    // A different full name with the same short name is a different row.
    const char *other = "A.Name.That.Goes.On.For.Longer.Than.A.Profile.Keeps.Names.Second";
    purr_profile_add(&p.views, 0, other, 0, 2 * MS);
    PURR_CHECK(time->measurements == 1 && time->total == 2.0);
    PURR_CHECK(strcmp(time->source.name, other) == 0 && time->source.file == NULL);
    source = (purr_profile_source){other, "grass.purr", 40u, 6u};
    purr_profile_sources(&p.views, 1, &source);
    purr_profile_add(&p.views, 0, other, 0, MS);
    source = time->source; // An unchanged row may be registered from its owned data.
    source.line++;
    purr_profile_sources(&p.views, 1, &source);
    PURR_CHECK(time->measurements == 0 && time->source.line == 41u);
    PURR_CHECK(strcmp(time->source.file, "grass.purr") == 0);
    purr_profile_count(&p.views, 0);
    purr_profile_count(&p.views, 2);
    PURR_CHECK(p.views.items[0].source.name == NULL && p.views.items[1].source.file == NULL);
    purr_profile_free(&p);
}

// ---------------------------------------------------------------------------
// A tick's systems fill the profile its jobs have, on one thread too

static uint32_t ran[3];

static uint32_t one_task(const void *world, uint64_t *work)
{
    (void)world;
    *work = 1;
    return 1;
}

#define RUNS(n)                                                                  \
    static void run_##n(void *world, const uint32_t task, const uint32_t pieces) \
    {                                                                            \
        (void)world;                                                             \
        (void)task;                                                              \
        (void)pieces;                                                            \
        ran[n]++;                                                                \
    }
RUNS(0)
RUNS(1)
RUNS(2)

PURR_TEST(profile_ticks_name_their_systems)
{
    const purr_system_tasks systems[3] = {
        {.count = one_task, .run = run_0, .name = "Fall"},
        {.count = one_task, .run = run_1, .name = "Combat.Hit"},
        {.count = one_task, .run = run_2, .name = "Land"},
    };
    purr_queue queue = {0};
    purr_entities entities = {0};
    const purr_tick_systems tick = {systems, 3, NULL, &queue, &entities};
    purr_profile p = {0};
    const purr_jobs alone = {.threads = 1, .profile = &p};
    memset(ran, 0, sizeof ran);
    purr_run_systems(&queue, &tick, &alone);
    purr_run_systems(&queue, &tick, &alone);
    PURR_CHECK(ran[0] == 2 && ran[1] == 2 && ran[2] == 2);
    PURR_REQUIRE(p.systems.count == 3);
    PURR_CHECK(strcmp(p.systems.items[0].name, "Fall") == 0 && strcmp(p.systems.items[1].name, "Combat.Hit") == 0
               && strcmp(p.systems.items[2].name, "Land") == 0);
    for (int i = 0; i < 3; i++) PURR_CHECK(p.systems.items[i].total >= p.systems.items[i].ms && p.systems.items[i].ms >= 0.0);

    const purr_jobs plain = {.threads = 1};
    purr_profile_clear(&p);
    purr_run_systems(&queue, &tick, &plain);
    purr_run_systems(&queue, &tick, NULL);
    PURR_CHECK(ran[0] == 4 && p.systems.items[0].total == 0.0);
    purr_profile_free(&p);
}
