#include "game.h"
#include "purr/native.h"
#include "purr_test.h"
#include <math.h>
#include <string.h>

int32_t purr_native_call(uint32_t id, const purr_native_arg *args, uint32_t count);

static uint32_t method(const char *s)
{
    uint32_t h = 2166136261u;
    while (*s) h = (h ^ (uint8_t)*s++) * 16777619u;
    return h;
}

static uint32_t fbits(const float f)
{
    uint32_t u = 0;
    memcpy(&u, &f, sizeof u);
    return u;
}

static float from_bits(const uint32_t u)
{
    float f = 0;
    memcpy(&f, &u, sizeof f);
    return f;
}

static float strict_step(const float x, const float s, const float dt)
{
    volatile float prod = s * dt;
    volatile float sum = x + prod;
    return sum;
}

#define SLOT(p, n, t) ((purr_native_arg){(uintptr_t)(p), (n), sizeof(*(p)), (t), 0})

PURR_TEST(native_values_without_world)
{
    int32_t answer = 0;
    purr_native_arg result = SLOT(&answer, -1, 3);
    PURR_CHECK(purr_native_call(method("Answer"), &result, 1) == 1 && answer == 42);
    Point from = {2, 4}, to = {0};
    float by = 7;
    purr_native_arg a[] = {SLOT(&to, -1, 1980401217u), SLOT(&from, -1, 1980401217u), SLOT(&by, -1, 5)};
    PURR_CHECK(purr_native_call(method("Move"), a, 3) == 1 && to.x == 9 && to.y == 4);
    PURR_CHECK(purr_native_call(method("Missing"), a, 3) == 0);
    PURR_CHECK(purr_native_call(method("Move"), a, 2) == -1);
    a[1].shape++;
    PURR_CHECK(purr_native_call(method("Move"), a, 3) == -1);
}

PURR_TEST(native_borrowed_buffers)
{
    float data[1031], scale = 3;
    for (int i = 0; i < 1031; i++) data[i] = (float)i;
    purr_native_arg a[] = {{0}, SLOT(data, 1031, 5), SLOT(&scale, -1, 5)};
    const uint32_t id = method("Scale");
    PURR_CHECK(purr_native_call(id, a, 3) == 1);
    for (int i = 0; i < 1031; i++) PURR_CHECK(data[i] == 3 * i + 1);
    a[2] = a[1]; // An alias stays an alias.
    PURR_CHECK(purr_native_call(method("Mix"), a, 3) == 1 && data[1030] == 6182);
    a[2] = SLOT(&scale, -1, 5);
    a[1].address++;
    PURR_CHECK(purr_native_call(id, a, 3) == -1);
    a[1].address = 0;
    PURR_CHECK(purr_native_call(id, a, 3) == -1);
    a[1].count = 0;
    PURR_CHECK(purr_native_call(id, a, 3) == 1);
    a[1].count = -1;
    PURR_CHECK(purr_native_call(id, a, 3) == -1);
    a[1] = SLOT(data, 1031, 5);
    a[1].stride++;
    PURR_CHECK(purr_native_call(id, a, 3) == -1 && data[0] == 2);
}

PURR_TEST(native_checked_access)
{
    int32_t data[] = {1, 2, 3}, index = -1, result = 5;
    purr_native_arg a[] = {SLOT(&result, -1, 3), SLOT(data + 1, 1, 3), SLOT(&index, -1, 3)};
    for (; index <= 1; index++) {
        PURR_CHECK(purr_native_call(method("Probe"), a, 3) == 1);
        PURR_CHECK(result == (index == 0 ? 7 : 0));
    }
    PURR_CHECK(data[0] == 1 && data[1] == 7 && data[2] == 3);
}

PURR_TEST(native_two_buffer_loops)
{
    const uint32_t integrate = method("Integrate");
    const uint32_t by_speed = method("IntegrateBySpeed");
    float dt = 0.015625f;

    // Equal lengths from 0 through vector + scalar tail sizes, bit-exact strict math.
    const int lengths[] = {0, 1, 2, 3, 4, 5, 7, 15, 16, 17, 19, 65};
    for (size_t k = 0; k < sizeof lengths / sizeof lengths[0]; k++) {
        const int n = lengths[k];
        float xs[65] = {0}, speed[65] = {0}, ref[65] = {0};
        for (int i = 0; i < n; i++) {
            xs[i] = ref[i] = (float)(1 + ((i * 73) & 1023)) / 2048.0f;
            speed[i] = (float)(1 + (((n - i) * 41) & 1023)) / 512.0f;
            ref[i] = strict_step(ref[i], speed[i], dt);
        }
        purr_native_arg a[] = {{0}, SLOT(xs, n, 5), SLOT(speed, n, 5), SLOT(&dt, -1, 5)};
        PURR_CHECK(purr_native_call(integrate, a, 4) == 1);
        for (int i = 0; i < n; i++) PURR_CHECK(fbits(xs[i]) == fbits(ref[i]));
    }

    // Strict math (non-FMA) and special IEEE-754 bits: -0.0f, subnormal, NaN, Inf.
    {
        // (1 - 2^-23) * (1 + 2^-23) rounds to 1 before subtracting 1. Fusing gives -2^-46.
        float fma_dt = from_bits(0x3f800001u);
        float xs[8] = {
            -1.0f, from_bits(0x80000000u), from_bits(0x00000001u), from_bits(0x7fc01234u),
            1.0f, -0.0f, 3.5f, 1e38f,
        };
        float speed[8] = {
            from_bits(0x3f7ffffeu), 0.0f, 1.0f, 2.0f,
            -1.0000001f, -0.0f, 0.0f, 1e38f,
        };
        float ref[8];
        for (int i = 0; i < 8; i++) ref[i] = strict_step(xs[i], speed[i], fma_dt);
        PURR_CHECK(fbits(ref[0]) == 0u);
        purr_native_arg a[] = {{0}, SLOT(xs, 8, 5), SLOT(speed, 8, 5), SLOT(&fma_dt, -1, 5)};
        PURR_CHECK(purr_native_call(integrate, a, 4) == 1);
        for (int i = 0; i < 8; i++) {
            if (isnan(ref[i])) PURR_CHECK(isnan(xs[i]));
            else PURR_CHECK(fbits(xs[i]) == fbits(ref[i]));
        }
    }

    // Zero-length inputs in either position.
    {
        float xs[19], speed[19], ref_xs[19];
        for (int i = 0; i < 19; i++) {
            xs[i] = ref_xs[i] = (i == 0) ? from_bits(0x80000000u) : (float)(i + 1) * 0.25f;
            speed[i] = (float)(i + 2);
        }
        purr_native_arg a[] = {{0}, SLOT(xs, 0, 5), SLOT(speed, 19, 5), SLOT(&dt, -1, 5)};
        PURR_CHECK(purr_native_call(integrate, a, 4) == 1);
        for (int i = 0; i < 19; i++) PURR_CHECK(fbits(xs[i]) == fbits(ref_xs[i]) && speed[i] == (float)(i + 2));

        purr_native_arg b[] = {{0}, SLOT(xs, 19, 5), SLOT(speed, 0, 5), SLOT(&dt, -1, 5)};
        PURR_CHECK(purr_native_call(integrate, b, 4) == 1);
        for (int i = 0; i < 19; i++) PURR_CHECK(fbits(xs[i]) == fbits(strict_step(ref_xs[i], 0.0f, dt)));
    }

    // Unequal lengths: shorter speed reads zero; shorter xs ignores out-of-range writes.
    {
        float xs[19], speed[13], ref[19];
        for (int i = 0; i < 19; i++) xs[i] = ref[i] = (float)(i + 1) * 0.5f;
        for (int i = 0; i < 13; i++) speed[i] = (float)(20 - i);
        for (int i = 0; i < 19; i++) ref[i] = strict_step(ref[i], i < 13 ? speed[i] : 0.0f, dt);
        purr_native_arg a[] = {{0}, SLOT(xs, 19, 5), SLOT(speed, 13, 5), SLOT(&dt, -1, 5)};
        PURR_CHECK(purr_native_call(integrate, a, 4) == 1);
        for (int i = 0; i < 19; i++) PURR_CHECK(fbits(xs[i]) == fbits(ref[i]));

        float dst[19], vel[19], expected[19];
        for (int i = 0; i < 19; i++) {
            dst[i] = expected[i] = (float)(i + 1) * 0.5f;
            vel[i] = (float)(i + 3);
            if (i < 13) expected[i] = strict_step(expected[i], vel[i], dt);
        }
        purr_native_arg b[] = {{0}, SLOT(dst, 13, 5), SLOT(vel, 19, 5), SLOT(&dt, -1, 5)};
        PURR_CHECK(purr_native_call(by_speed, b, 4) == 1);
        for (int i = 0; i < 19; i++) PURR_CHECK(fbits(dst[i]) == fbits(expected[i]));
    }

    // Exact alias (xs == speed) and overlapping slices in both directions.
    {
        float buf[66], ref[66];
        for (int i = 0; i < 66; i++) buf[i] = ref[i] = (float)(i + 1) * 0.125f;
        for (int i = 0; i < 65; i++) ref[i] = strict_step(ref[i], ref[i], dt);
        purr_native_arg alias[] = {{0}, SLOT(buf, 65, 5), SLOT(buf, 65, 5), SLOT(&dt, -1, 5)};
        PURR_CHECK(purr_native_call(integrate, alias, 4) == 1);
        for (int i = 0; i < 65; i++) PURR_CHECK(fbits(buf[i]) == fbits(ref[i]));

        // Forward loop-carried true dependence: xs = buf + 1, speed = buf + 0 (len 64).
        for (int i = 0; i < 66; i++) buf[i] = ref[i] = (float)(i + 1) * 0.25f;
        for (int i = 0; i < 64; i++) ref[i + 1] = strict_step(ref[i + 1], ref[i], dt);
        purr_native_arg fwd[] = {{0}, SLOT(buf + 1, 64, 5), SLOT(buf, 64, 5), SLOT(&dt, -1, 5)};
        PURR_CHECK(purr_native_call(integrate, fwd, 4) == 1);
        for (int i = 0; i < 66; i++) PURR_CHECK(fbits(buf[i]) == fbits(ref[i]));

        // Backward anti-dependence: xs = buf + 0, speed = buf + 1 (len 64).
        for (int i = 0; i < 66; i++) buf[i] = ref[i] = (float)(i + 1) * 0.25f;
        for (int i = 0; i < 64; i++) ref[i] = strict_step(ref[i], ref[i + 1], dt);
        purr_native_arg bwd[] = {{0}, SLOT(buf, 64, 5), SLOT(buf + 1, 64, 5), SLOT(&dt, -1, 5)};
        PURR_CHECK(purr_native_call(integrate, bwd, 4) == 1);
        for (int i = 0; i < 66; i++) PURR_CHECK(fbits(buf[i]) == fbits(ref[i]));

        // Unequal-length overlapping slice: xs = buf + 1 (len 25), speed = buf (len 17).
        for (int i = 0; i < 30; i++) buf[i] = ref[i] = (float)(i + 1) * 0.25f;
        for (int i = 0; i < 25; i++) ref[i + 1] = strict_step(ref[i + 1], i < 17 ? ref[i] : 0.0f, dt);
        purr_native_arg uneven[] = {{0}, SLOT(buf + 1, 25, 5), SLOT(buf, 17, 5), SLOT(&dt, -1, 5)};
        PURR_CHECK(purr_native_call(integrate, uneven, 4) == 1);
        for (int i = 0; i < 30; i++) PURR_CHECK(fbits(buf[i]) == fbits(ref[i]));
    }
}
