// What a level's scenery costs a tick where its pieces are of different components, as a scene's are
// (box3d/test/walls.purr, box2d/test/walls.purr).

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "walls.h"
#include "purr/jobs.h"
#include "purr/profile.h"
#include "purr/time.h"
#include "purr_test.h"

#if WALLS_3D
void b3t_forget(void);
#define FORGET b3t_forget
#define PACKAGE "Box3D."
#define NAMED(name) box3d_##name
#else
void b2t_forget(void);
#define FORGET b2t_forget
#define PACKAGE "Box2D."
#define NAMED(name) box2d_##name
#endif
#define NAMED_TEST_(name) PURR_TEST(name)
#define NAMED_TEST(name) NAMED_TEST_(NAMED(name))

static purr_world world;
static purr_world last;

NAMED_TEST(walls_costs)
{
    enum { SYSTEMS = 256, TICKS = 300 };
    static const struct { int walls, crates, kind; bool filtered, among; const char *words; } levels[] = {
        {0, 8, 0, false, false, "8 crates alone"},
        {424, 8, 0, false, false, "424 boxes, 8 crates"},
        {2000, 8, 0, false, false, "2000 boxes, 8 crates"},
        {2000, 8, 0, false, true, "2000 boxes, 8 crates of their kind"},
        {2000, 0, 0, false, false, "2000 boxes at rest"},
        {2000, 8, 1, false, false, "2000 of three shapes, 8 crates"},
        {2000, 8, 2, false, false, "2000 of a mesh or a chain, 8 crates"},
        {2000, 8, 3, false, false, "2000 of a hull or a polygon, 8 crates"},
        {2000, 8, 4, false, false, "2000 boxes with a part, 8 crates"},
        {2000, 8, 0, true, false, "2000 boxes with a filter, 8 crates"},
    };
    static double least[SYSTEMS];
    static purr_profile profile;
    for (size_t k = 0; k < sizeof levels / sizeof *levels; k++) {
        FORGET();
        purr_world_init(&world, 1.0f / 60.0f);
        world.Plan.walls = levels[k].walls;
        world.Plan.crates = levels[k].crates;
        world.Plan.kind = levels[k].kind;
        world.Plan.filtered = levels[k].filtered;
        world.Plan.among = levels[k].among;
#ifdef WALLS_UNREAL
        world.Plan.targets = true;
#endif
        double tick = 1e9, package = 1e9;
        for (int i = 0; i < SYSTEMS; i++) least[i] = 1e9;
        for (int i = -10; i < TICKS; i++) {
            purr_jobs jobs = {.threads = 1, .profile = &profile};
            purr_profile_clear(&profile);
            const uint64_t began = purr_time_now_ns();
            purr_world_tick_on(&world, &jobs);
            const double took = (double)(purr_time_now_ns() - began) / 1e6;
            purr_world_copy(&last, &world);
            (void)purr_world_hash(&world);
            if (i < 0) continue;
            double systems = 0;
            for (uint32_t s = 0; s < profile.systems.count; s++) {
                const purr_profile_time *t = &profile.systems.items[s];
                if (s < SYSTEMS && t->total < least[s]) least[s] = t->total;
                if (!strncmp(t->name, PACKAGE, sizeof PACKAGE - 1) && strcmp(t->name, PACKAGE "Simulate") != 0) systems += t->total;
            }
            if (took < tick) tick = took;
            if (systems < package) package = systems;
        }
        printf("    %-40s a tick takes %.4f ms, %.4f of it the package's systems but the step\n", levels[k].words, tick, package);
        if (getenv("WALLS_SYSTEMS")) {
            for (uint32_t s = 0; s < profile.systems.count && s < SYSTEMS; s++) {
                if (least[s] >= 0.0008) printf("        %-28s %.4f ms\n", profile.systems.items[s].name, least[s]);
            }
        }
        purr_world_free(&world);
        purr_world_free(&last);
    }
    FORGET();
}
