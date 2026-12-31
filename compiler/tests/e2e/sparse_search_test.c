// What each tower counts by its search, against all the creeps measured again: compiler/tests/e2e/sparse_search.purr, by
// the world's own loop and by tasks. A task takes the towers that are awake from what's kept while they're few, and looks
// through its whole chunk once they're many
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr_test.h"

enum { TOWERS = 5000, CREEPS = 900, STEPS = 12 };

static purr_world world, kept;
static int pooled;

static void alone(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    pooled++;
    work(context, 0);
}
static const purr_jobs eight = {.threads = 8, .run = alone};

typedef struct seen { int inRange, runs; bool awake; } seen;
static seen model[TOWERS];
static purr_float3 creeps[CREEPS];

static bool is_awake(const int ordinal, const int step)
{
    return ((ordinal + step) % 40 == 0) == (step < 8);
}

static void find_creeps(const purr_world *w)
{
    int n = 0;
    for (uint32_t slot = 0; slot < w->entities.next_unused; slot++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, slot);
        if (!purr_has_Creep(w, e)) continue;
        PURR_REQUIRE(n < CREEPS);
        creeps[n++] = purr_get_Transform(w, e).localPosition;
    }
    PURR_REQUIRE(n == CREEPS);
}

// How many creeps are in a tower's range. Every place is a whole number, so none is just on the edge
static int near(const purr_float3 at, const float range)
{
    int n = 0;
    for (int i = 0; i < CREEPS; i++) {
        const float x = creeps[i].x - at.x, z = creeps[i].z - at.z;
        n += x * x + z * z < range * range;
    }
    return n;
}

static void play(const bool snapshot, const purr_jobs *jobs, uint64_t hashes[STEPS])
{
    purr_world_init(&world, 1.0f / 64.0f);
    purr_world_tick_on(&world, jobs);
    for (int i = 0; i < TOWERS; i++) model[i] = (seen){.awake = is_awake(i, 0)};
    for (int step = 0; step < STEPS; step++) {
        if (snapshot) purr_world_copy(&kept, &world);
        purr_world_tick_on(&world, jobs);
        hashes[step] = purr_world_hash(&world);
        if (jobs || snapshot) continue; // (their worlds are the same as the first one's)
        int towers = 0, counted = 0;
        find_creeps(&world);
        for (uint32_t slot = 0; slot < world.entities.next_unused; slot++) {
            const purr_entity e = purr_entity_in_slot(&world.entities, slot);
            if (!purr_has_Tower(&world, e)) continue;
            const Tower tower = purr_get_Tower(&world, e);
            PURR_REQUIRE(tower.ordinal >= 0 && tower.ordinal < TOWERS);
            seen *its = &model[tower.ordinal];
            if (its->awake) {
                its->runs++;
                its->inRange = near(purr_get_Transform(&world, e).localPosition, tower.range);
            }
            PURR_REQUIRE(tower.runs == its->runs && tower.inRange == its->inRange);
            if (world.Rules.step % 3 == 0) its->awake = is_awake(tower.ordinal, world.Rules.step);
            PURR_REQUIRE(purr_has_Asleep(&world, e) == !its->awake);
            towers++;
            counted += tower.inRange;
        }
        PURR_REQUIRE(towers == TOWERS && counted > 0);
    }
    purr_world_free(&world);
    purr_world_free(&kept);
}

PURR_TEST(a_search_for_each_entity_that_is_awake)
{
    uint64_t loop[STEPS], shared[STEPS], tasks[STEPS], copied[STEPS];
    play(false, NULL, loop);
    play(true, NULL, shared);
    play(false, &eight, tasks);
    play(true, &eight, copied);
    PURR_CHECK(pooled > 0);
    PURR_CHECK(memcmp(shared, loop, sizeof loop) == 0 && memcmp(tasks, loop, sizeof loop) == 0 && memcmp(copied, loop, sizeof loop) == 0);
}
