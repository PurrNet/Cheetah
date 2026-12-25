// Box3D told how long a meter is in the match's units (units.purr, UseLengthUnits): its greatest speed, its tolerances
// and the speed at which a body is at rest are a meter's, whatever the units are

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "purr/math.h"
#include "purr_test.h"
#include "units.h"

// bridge.c
void b3t_forget(void);
void b3t_check(bool on, bool whenever);
void b3t_length_units(float units);

static purr_world a;

typedef bool has_fn(const purr_world *, purr_entity);

static purr_entity the(has_fn *has)
{
    for (uint32_t i = 0; i < a.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&a.entities, i);
        if (has(&a, e)) return e;
    }
    return (purr_entity){0};
}

PURR_TEST(box3d_is_told_how_long_a_meter_is)
{
    uint64_t hash = 0;
    for (int run = 0; run < 2; run++) {
        b3t_forget();
        b3t_check(true, true);
        purr_world_init(&a, 1.0f / 60.0f);
        float first = 0;
        for (int i = 0; i < 180; i++) {
            if (run) b3t_forget(); // C's world made from the match's image before every tick
            purr_world_tick(&a);
            if (i == 9) first = purr_get_Box3D_Body(&a, the(purr_has_Shell)).position.x;
        }
        const float went = (purr_get_Box3D_Body(&a, the(purr_has_Shell)).position.x - first) / 170.0f * 60.0f;
        const Box3D_Body crate = purr_get_Box3D_Body(&a, the(purr_has_Crate));
        const int asleep = purr_get_Asleep(&a, the(purr_has_Crate)).since;
        printf("    the shell goes %g a second, the crate rests at %g, asleep for %d ticks\n", (double)went, (double)crate.position.z, asleep);
        PURR_CHECK(purr_abs_f(went - 40000.0f) < 400.0f);
        PURR_CHECK(purr_abs_f(crate.position.z - 50.0f) < 1.0f && asleep > 60);
        // Where each walker is after three seconds at 300 a second: its middle stands 90 over what's under its feet
        static const float ends[7][2] = {{900, 90}, {254, 90}, {900, 90}, {164, 90}, {900, 338}, {900, 90}, {214, 90}};
        for (uint32_t i = 0; i < a.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&a.entities, i);
            if (!purr_has_Strider(&a, e)) continue;
            const int lane = purr_get_Strider(&a, e).lane;
            const purr_float3 at = purr_get_Box3D_Body(&a, e).position;
            const int met = purr_get_Strider(&a, e).met;
            printf("    lane %d: %g, %g, having met %d\n", lane, (double)at.x, (double)at.z, met);
            PURR_CHECK(((met & 8) != 0) == (lane == 7)); // Only what stopped it that physics moves
            PURR_CHECK(purr_abs_f(at.x - ends[lane - 1][0]) < 12 && purr_abs_f(at.z - ends[lane - 1][1]) < 2);
        }
        if (run) PURR_CHECK(purr_world_hash(&a) == hash);
        hash = purr_world_hash(&a);
        purr_world_free(&a);
    }
    b3t_length_units(1);
}
