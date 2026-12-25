// What bullets (Continuous Dynamic) cost a step, by how many there are and how they fly: apart, in volleys of 12 from
// one place, and apart with a filter that lets none touch another. `purr_perf_box3d_bullets`, on a release build

#include <stdint.h>
#include <stdio.h>

#include <box3d/box3d.h>
#include "purr/time.h"

enum { FLYING = 20, RUNS = 7 };

typedef enum { APART, VOLLEYS, FILTERED } flight;

static float next(uint64_t *state)
{
    *state = *state * UINT64_C(6364136223846793005) + UINT64_C(1442695040888963407);
    return (float)(*state >> 40) / 8388608.0f - 1.0f;
}

static void measure(const char *name, const flight how, const int count)
{
    double step = 1e30, bullets = 1e30;
    for (int run = 0; run < RUNS; run++) {
        uint64_t state = 42;
        b3WorldDef world_def = b3DefaultWorldDef();
        world_def.gravity = (b3Vec3){0};
        const b3WorldId world = b3CreateWorld(&world_def);
        b3BodyDef def = b3DefaultBodyDef();
        def.type = b3_dynamicBody;
        def.isBullet = true;
        b3ShapeDef shape = b3DefaultShapeDef();
        if (how == FILTERED) {
            shape.filter.categoryBits = 2;
            shape.filter.maskBits = 1;
        }
        const b3Sphere sphere = {{0}, 0.05f};
        for (int i = 0; i < count; i++) {
            const float a = next(&state), b = next(&state), c = next(&state), d = next(&state), e = next(&state), f = next(&state);
            if (how == VOLLEYS) {
                const int from = i / 12;
                def.position = (b3Pos){(float)(from % 10) * 20.0f + a * 0.3f, b * 0.3f, (float)(from / 10) * 20.0f + c * 0.3f};
                def.linearVelocity = (b3Vec3){100.0f, d * 8.0f, e * 8.0f};
            } else {
                def.position = (b3Pos){a * 50.0f, b * 5.0f, c * 50.0f};
                def.linearVelocity = (b3Vec3){d * 100.0f, e * 10.0f, f * 100.0f};
            }
            const b3BodyId body = b3CreateBody(world, &def);
            b3CreateSphereShape(body, &shape, &sphere);
        }
        double all = 0.0, swept = 0.0;
        for (int t = 0; t < FLYING; t++) {
            const uint64_t began = purr_time_now_ns();
            b3World_Step(world, 1.0f / 60.0f, 4);
            all += (double)(purr_time_now_ns() - began) / 1000.0;
            swept += (double)b3World_GetProfile(world).bullets * 1000.0;
        }
        if (all / FLYING < step) step = all / FLYING;
        if (swept / FLYING < bullets) bullets = swept / FLYING;
        b3DestroyWorld(world);
    }
    printf("%-9s %5d bullets: a step %8.1f us, of it their sweeps %8.1f us\n", name, count, step, bullets);
}

int main(void)
{
    static const int counts[] = {1, 12, 100, 1000, 4000};
    for (int i = 0; i < 5; i++) measure("apart", APART, counts[i]);
    for (int i = 0; i < 5; i++) measure("volleys", VOLLEYS, counts[i]);
    for (int i = 0; i < 5; i++) measure("filtered", FILTERED, counts[i]);
    return 0;
}
