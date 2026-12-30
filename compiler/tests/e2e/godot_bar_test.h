#include "purr/time.h"

// Run identical geometry through the two Godot lowerings.
PURR_TEST(godot_character_lift_meets_bar)
{
    for (int fixed = 0; fixed <= 1; ++fixed) {
        purr_world_init(&w, 1.0f / 60.0f);
        w.BarProbe.enabled = true;
        w.BarProbe.fixedBar = fixed != 0;
        w.BarProbe.angle = fixed ? 0.0f : 5.4f;
        static purr_world replay;
        uint64_t hashes[66];
        float peak = 0;
        const uint64_t start = purr_time_now_ns();
        for (int tick = 1; tick <= 65; ++tick) {
            const BarProbe prior = w.BarProbe;
            purr_world_tick(&w);
            if (!fixed && tick == 20) purr_world_copy(&replay, &w);
            if (!fixed && tick > 20) hashes[tick] = purr_world_hash(&w);
            if (tick <= 2) continue; // Spawn and register the bodies.
            const BarProbe p = w.BarProbe;
            // Both trials begin with an unobstructed ride.
            if (tick == 20) PURR_CHECK(p.rider.y > 2.19f && p.rider.y < 2.22f);
            if (fixed) {
                // Underside at 3.25 m, capsule half height 0.9 m. Allow the rounded cast tolerance.
                PURR_CHECK(p.rider.y <= 2.35625f);
                if (tick >= 30) PURR_CHECK(p.rider.y > 2.34f);
                continue;
            }
            // Distance from the upright capsule's axis segment to the finite, turned box.
            const float dx = p.rider.x - 3.2f, dz = p.rider.z + 20.0f;
            const float sn = -p.barAxis.z, cs = p.barAxis.x;
            const float angle = 5.4f + (tick - 2) * 0.02f;
            PURR_CHECK(purr_abs_f(sn - purr_sin_f(angle)) < 0.0001f);
            PURR_CHECK(purr_abs_f(cs - purr_cos_f(angle)) < 0.0001f);
            // Even the bar tip travels less than 4.5 cm per tick. The lift adds 1.67 cm.
            const float mx = p.rider.x - prior.rider.x, mz = p.rider.z - prior.rider.z;
            if (tick > 3) PURR_CHECK(mx * mx + mz * mz < 0.045f * 0.045f);
            if (tick > 3) PURR_CHECK(purr_abs_f(p.rider.y - prior.rider.y) < 0.045f + 1.0f / 60.0f);
            if (tick == 65) PURR_CHECK(p.rider.y > 2.98f && p.rider.y < 3.02f && p.rider.z > -18.8f);
            const float x = purr_max_f(0, purr_abs_f(dx * cs - dz * sn) - 2.2f);
            const float z = purr_max_f(0, purr_abs_f(dx * sn + dz * cs) - 0.25f);
            const float y = purr_max_f(0, purr_abs_f(p.rider.y - 2.0f) - 0.75f);
            const float depth = 0.4f - purr_sqrt_f(x*x + y*y + z*z);
            if (depth > peak) peak = depth;
        }
        if (!fixed) {
            printf("    turning bar us/tick %g\n", (double)(purr_time_now_ns() - start) / 65000.0);
            printf("    turning bar peak penetration %g m\n", (double)peak);
            PURR_CHECK(peak <= 0.0001f);
            for (int tick = 21; tick <= 65; ++tick) {
                purr_world_tick(&replay);
                PURR_CHECK(purr_world_hash(&replay) == hashes[tick]);
            }
            purr_world_free(&replay);
        }
        purr_world_free(&w);
    }
}

PURR_TEST(godot_bar_crossing)
{
    for (int trial = 0; trial < 5; ++trial) {
        purr_world_init(&w, 1.0f / 60.0f);
        w.BarProbe.enabled = true;
        w.BarProbe.wall = trial >= 2;
        w.BarProbe.angle = -0.4f;
        w.BarProbe.turn = trial == 4 ? 0 : trial % 2 ? 0.5f : 0.95f;
        static purr_world replay;
        uint64_t hashes[66];
        const float turn = w.BarProbe.turn;
        for (int tick = 1; tick <= 65; ++tick) {
            const BarProbe prior = w.BarProbe;
            purr_world_tick(&w);
            if (tick == 9) purr_world_copy(&replay, &w);
            if (tick < 10) continue;
            hashes[tick] = purr_world_hash(&w);
            const BarProbe p = w.BarProbe;
            const float side = (3.2f - p.rider.x) * p.barAxis.z + (p.rider.z + 20) * p.barAxis.x;
            const float angle = -0.4f + (turn ? (tick >= 11 ? turn : 0) : (tick - 2) * 0.02f);
            PURR_CHECK(purr_abs_f(p.barAxis.z + purr_sin_f(angle)) < 0.0001f);
            PURR_CHECK(purr_abs_f(p.barAxis.x - purr_cos_f(angle)) < 0.0001f);
            if (tick == 11) printf("    turn %g wall %d side %g z %g\n",
                (double)turn, (int)p.wall, (double)side, (double)p.rider.z);
            if (!p.wall) {
                // Both an embedded endpoint and a complete crossing stay on the entry face.
                if (tick >= 11) PURR_CHECK(purr_abs_f(side - 0.65f) < 0.0001f);
                continue;
            }
            // Wall face at -19.3. Never exceed the free gap or launch out of the squeeze.
            PURR_CHECK(p.rider.z <= -19.7f && p.rider.z >= -19.834f);
            // Held at the wall while the bar is in the way, and out of the bar where there is room beside it
            if (tick >= 15) PURR_CHECK(p.rider.z > -19.71f || purr_abs_f(side) > 0.645f);
            // Out of it, it rides the lift again (its top is 0.9 m under the rider, and it rises 1 m/s)
            if (tick == 65 && turn == 0.95f) PURR_CHECK(purr_abs_f(side) > 0.65f && purr_abs_f(p.rider.y - 2.95f) < 0.01f);
            const float dx = p.rider.x - prior.rider.x, dz = p.rider.z - prior.rider.z;
            const float limit = turn && tick == 11 ? 0.16f : 0.045f;
            PURR_CHECK(dx*dx + dz*dz <= limit*limit);
            // A floor that came up into it lifts it by 5 cm at most, and by the gap it keeps
            PURR_CHECK(purr_abs_f(p.rider.y - prior.rider.y) < 0.06f);
        }
        for (int tick = 10; tick <= 65; ++tick) {
            purr_world_tick(&replay);
            PURR_CHECK(purr_world_hash(&replay) == hashes[tick]);
        }
        purr_world_free(&replay);
        purr_world_free(&w);
    }
}
