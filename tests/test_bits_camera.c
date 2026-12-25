#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "purr/math.h"
#include "purr/net.h"
#include "purr_test.h"

// Deterministic synthetic camera traces at 30 and 60 ticks/s measuring wire bits/tick
// (average and worst) across all 12 quantized camera fields:
//   pos_x, pos_y, pos_z          : int tenths of a millimetre
//   pitch, yaw, roll             : int 1/16777216 of a turn (unwrapped; roll usually 0)
//   fov                          : int hundredths of a degree
//   aspect                       : int 1/10000
//   near_clip, far_clip          : int millimetres
//   ortho_size                   : int millimetres
//   orthographic                 : bool (1-bit delta)
// No wall clock; repeats identically on every machine.

enum {
    CAM_POS_X = 0,
    CAM_POS_Y,
    CAM_POS_Z,
    CAM_PITCH,
    CAM_YAW,
    CAM_ROLL,
    CAM_FOV,
    CAM_ASPECT,
    CAM_NEAR,
    CAM_FAR,
    CAM_ORTHO_SIZE,
    CAM_INT_COUNT
};

typedef struct camera_frame {
    int32_t v[CAM_INT_COUNT];
    bool orthographic;
} camera_frame;

static uint64_t lcg_next(uint64_t *state)
{
    *state = *state * 6364136223846793005ull + 1442695040888963407ull;
    return *state;
}

static double rand_unit(uint64_t *state)
{
    const uint64_t r = lcg_next(state) >> 11;
    return (double)r * (2.0 / 9007199254740992.0) - 1.0;
}

static int32_t quant_i32(const double x)
{
    return (int32_t)purr_round_d(x);
}

static camera_frame camera_default(void)
{
    camera_frame f = {{0}, false};
    f.v[CAM_POS_X] = 12345;
    f.v[CAM_POS_Y] = 1700;
    f.v[CAM_POS_Z] = -8910;
    f.v[CAM_PITCH] = 0;
    f.v[CAM_YAW] = 16384;
    f.v[CAM_ROLL] = 0;
    f.v[CAM_FOV] = 6000;      // 60.00 deg
    f.v[CAM_ASPECT] = 17778;  // 16:9
    f.v[CAM_NEAR] = 100;      // 0.1 m
    f.v[CAM_FAR] = 1000000;   // 1000 m
    f.v[CAM_ORTHO_SIZE] = 5000;
    f.orthographic = false;
    return f;
}

typedef enum trace_kind {
    TRACE_STILL = 0,
    TRACE_WALK_5MS,
    TRACE_SPRINT_10MS,
    TRACE_JUMP_FALL,
    TRACE_MOUSE_LOOK,
    TRACE_MOUSE_JITTER,
    TRACE_VEHICLE_40MS,
    TRACE_FPS_COMBAT,
    TRACE_COUNT
} trace_kind;

static const char *trace_name(const trace_kind k)
{
    switch (k) {
    case TRACE_STILL: return "still";
    case TRACE_WALK_5MS: return "walk_5ms";
    case TRACE_SPRINT_10MS: return "sprint_10ms";
    case TRACE_JUMP_FALL: return "jump_fall";
    case TRACE_MOUSE_LOOK: return "mouse_look";
    case TRACE_MOUSE_JITTER: return "mouse_jitter";
    case TRACE_VEHICLE_40MS: return "vehicle_40ms";
    case TRACE_FPS_COMBAT: return "fps_combat";
    default: return "?";
    }
}

static void generate_trace(const trace_kind kind, const uint32_t hz, camera_frame *out, const uint32_t count)
{
    const double dt = 1.0 / (double)hz;
    const double deg_to_unit = 16777216.0 / 360.0;
    const double pi = 3.14159265358979323846;
    uint64_t rng = 0x5EED1234ABCD0001ull + (uint64_t)kind * 0x9E3779B97F4A7C15ull + (uint64_t)hz;

    double px = 12.345, py = 1.700, pz = -8.910;
    double vy = 0.0;
    double yaw_deg = 90.0;
    double pitch_deg = 0.0;
    double heading = 0.0;

    for (uint32_t i = 0; i < count; i++) {
        const double t = (double)i * dt;
        camera_frame f = camera_default();

        if (kind == TRACE_STILL) {
            // All fields constant
        } else if (kind == TRACE_WALK_5MS || kind == TRACE_SPRINT_10MS) {
            const double speed = (kind == TRACE_WALK_5MS) ? 5.0 : 10.0;
            double cur_speed = speed;
            if (t < 1.5) heading = 0.0;
            else if (t < 3.0) heading = pi * 0.25;
            else if (t < 5.0) heading += 1.2 * dt;
            else if (t < 5.4) cur_speed = 0.0;
            else if (t < 7.0) heading = pi * 0.75;
            else if (t < 8.5) heading = -pi * 0.5 + 0.6 * purr_sin_d(3.0 * t);
            else heading = pi * 0.15;
            if (i > 0) {
                px += cur_speed * purr_cos_d(heading) * dt;
                pz += cur_speed * purr_sin_d(heading) * dt;
            }
        } else if (kind == TRACE_JUMP_FALL) {
            // Repeated jumps (v0 = 6.5 m/s, g = 9.81 m/s^2) followed by a 2.5 s fall (~24.5 m/s)
            if (i > 0) {
                if (t < 7.5) {
                    if (py <= 1.700 + 1e-9 && vy <= 0.0) {
                        py = 1.700;
                        vy = 6.5;
                    }
                    vy -= 9.81 * dt;
                    py += vy * dt;
                    if (py < 1.700) {
                        py = 1.700;
                        vy = 0.0;
                    }
                } else {
                    vy -= 9.81 * dt;
                    py += vy * dt;
                }
            }
        } else if (kind == TRACE_MOUSE_LOOK) {
            double yaw_rate = 0.0;
            double pitch_rate = 0.0;
            double jitter_amp = 0.0;
            if (t < 2.0) {
                // Stop/start slow aiming (0-30 deg/s) + micro-jitter
                const double phase = t - (double)(int)(t * 2.0) * 0.5;
                if (phase < 0.3) {
                    yaw_rate = 25.0 * purr_sin_d(t * 7.0);
                    pitch_rate = 10.0 * purr_cos_d(t * 5.0);
                }
                jitter_amp = 0.04;
            } else if (t < 4.0) {
                // Smooth tracking (60-180 deg/s yaw, 20-60 deg/s pitch) + hand jitter
                yaw_rate = 120.0 + 60.0 * purr_sin_d(t * 2.5);
                pitch_rate = 40.0 * purr_cos_d(t * 3.0);
                jitter_amp = 0.08;
            } else if (t < 6.0) {
                // Fast flicks up to 720 deg/s yaw (crosses 360 deg unwrapped) and 200 deg/s pitch, with stops
                const double local = t - 4.0;
                const int slot = (int)(local / 0.4);
                const double in_slot = local - (double)slot * 0.4;
                if (in_slot < 0.15) {
                    const double sign = (slot & 1) ? -1.0 : 1.0;
                    yaw_rate = sign * 720.0 * purr_sin_d(pi * in_slot / 0.15);
                    pitch_rate = sign * 200.0 * purr_sin_d(pi * in_slot / 0.15);
                }
                jitter_amp = 0.03;
            } else if (t < 8.0) {
                // Continuous spin (400-600 deg/s) + sinusoidal pitch
                yaw_rate = 500.0 + 100.0 * purr_sin_d(t * 4.0);
                pitch_rate = 150.0 * purr_cos_d(t * 3.5);
                jitter_amp = 0.05;
            } else {
                // Alternating stillness and quick snaps
                const double local = t - 8.0;
                if (local > 0.3 && local < 0.5) {
                    yaw_rate = 600.0;
                    pitch_rate = -120.0;
                } else if (local > 1.1 && local < 1.35) {
                    yaw_rate = -480.0;
                    pitch_rate = 90.0;
                } else {
                    jitter_amp = (local > 1.5) ? 0.0 : 0.03;
                }
            }
            if (i > 0) {
                yaw_deg += yaw_rate * dt + rand_unit(&rng) * jitter_amp;
                pitch_deg += pitch_rate * dt + rand_unit(&rng) * jitter_amp * 0.5;
                if (pitch_deg > 85.0) pitch_deg = 85.0;
                if (pitch_deg < -85.0) pitch_deg = -85.0;
            }
        } else if (kind == TRACE_MOUSE_JITTER) {
            // Uncorrelated micro-adjustments / noisy mouse sensor + intermittent stops
            if (i > 0 && (i % 7u) != 0u) {
                yaw_deg += rand_unit(&rng) * 0.35;
                pitch_deg += rand_unit(&rng) * 0.18;
            }
        } else if (kind == TRACE_VEHICLE_40MS) {
            // 40 m/s with straightaways, sweeping turns, rolling hills, and camera yaw tracking heading
            double turn_rate = 0.0;
            if (t < 2.0) turn_rate = 0.0;
            else if (t < 5.0) turn_rate = 0.65;
            else if (t < 6.5) turn_rate = -0.45;
            else if (t < 8.5) turn_rate = 0.25 * purr_sin_d(t * 2.0);
            else turn_rate = 0.0;
            if (i > 0) {
                heading += turn_rate * dt;
                px += 40.0 * purr_cos_d(heading) * dt;
                pz += 40.0 * purr_sin_d(heading) * dt;
                py = 1.700 + 3.0 * purr_sin_d(t * 1.4);
                yaw_deg = 90.0 + heading * (180.0 / pi);
                pitch_deg = 5.0 * purr_cos_d(t * 1.4);
            }
        } else if (kind == TRACE_FPS_COMBAT) {
            // Combined walk/sprint + strafing + jumping + mouse look + brief ADS FOV zoom
            const double speed = (t > 3.0 && t < 7.0) ? 10.0 : 5.0;
            heading = 0.7 * purr_sin_d(t * 1.8) + (t > 5.0 ? 1.5 : 0.0);
            if (i > 0) {
                px += speed * purr_cos_d(heading) * dt;
                pz += speed * purr_sin_d(heading) * dt;
                if (py <= 1.700 + 1e-9 && vy <= 0.0 && ((int)(t * 10.0) % 23 == 0)) vy = 6.0;
                if (py > 1.700 || vy > 0.0) {
                    vy -= 9.81 * dt;
                    py += vy * dt;
                    if (py < 1.700) {
                        py = 1.700;
                        vy = 0.0;
                    }
                }
                const double yaw_rate = 140.0 * purr_sin_d(t * 2.9) + (t > 4.0 && t < 4.2 ? 540.0 : 0.0);
                const double pitch_rate = 45.0 * purr_cos_d(t * 3.7);
                yaw_deg += yaw_rate * dt + rand_unit(&rng) * 0.06;
                pitch_deg += pitch_rate * dt + rand_unit(&rng) * 0.03;
                if (pitch_deg > 80.0) pitch_deg = 80.0;
                if (pitch_deg < -80.0) pitch_deg = -80.0;
            }
            if (t >= 6.0 && t < 6.25) {
                const double a = (t - 6.0) / 0.25;
                f.v[CAM_FOV] = quant_i32(6000.0 - 2000.0 * a);
            } else if (t >= 6.25 && t < 7.5) {
                f.v[CAM_FOV] = 4000;
            }
        }

        f.v[CAM_POS_X] = quant_i32(px * 10000.0);
        f.v[CAM_POS_Y] = quant_i32(py * 10000.0);
        f.v[CAM_POS_Z] = quant_i32(pz * 10000.0);
        f.v[CAM_PITCH] = quant_i32(pitch_deg * deg_to_unit);
        f.v[CAM_YAW] = quant_i32(yaw_deg * deg_to_unit);
        f.v[CAM_ROLL] = 0;
        out[i] = f;
    }
}

// Baseline: the previous Protocol 30 varint7 coder (1 changed + 1+2 for -2..2 else 1+varint7).
static uint32_t bits_old_varint(const uint32_t now, const uint32_t was)
{
    uint8_t buf[8] = {0};
    purr_bits b = {buf, sizeof buf, 0, false};
    purr_bits_put_bool(&b, now != was);
    if (now == was) return b.bit;
    const uint32_t z = purr_zigzag((int32_t)(now - was));
    if (z <= 4u) {
        purr_bits_put_bool(&b, true);
        purr_bits_put(&b, z - 1u, 2u);
    } else {
        purr_bits_put_bool(&b, false);
        purr_bits_put_varint(&b, z);
    }
    return b.bit;
}

// Reference comparison: bounded stride-1 Exp-Golomb (escape at m >= 9, max 42 bits).
static uint32_t bits_eg1_k(const uint32_t now, const uint32_t was, const uint32_t k)
{
    if (now == was) return 1u;
    const uint32_t u = purr_zigzag((int32_t)(now - was)) - 1u;
    const uint64_t v = ((uint64_t)u >> k) + 1ull;
    const uint32_t m = (uint32_t)(63 - __builtin_clzll(v));
    if (m >= 9u) return 1u + 9u + 32u;
    return 1u + (m + 1u) + (k + m);
}

// Recommended per-field k for purr_bits_put_changed_difference_k, what codegen.c's gen_bits uses for the camera
// (the sweep below prints the best of each on the moving traces). Roll is 0 in every trace: its k is pitch's,
// as a rolling camera turns about as a pitching one.
enum { CAM_K_PLACE = 11u, CAM_K_PITCH = 14u, CAM_K_YAW = 16u, CAM_K_ROLL = 14u };
static uint32_t camera_field_k(const int field)
{
    if (field >= CAM_POS_X && field <= CAM_POS_Z) return CAM_K_PLACE;
    if (field == CAM_YAW) return CAM_K_YAW;
    if (field == CAM_PITCH) return CAM_K_PITCH;
    if (field == CAM_ROLL) return CAM_K_ROLL;
    return 2u; // fov, aspect, near, far, ortho_size
}

// Encode and round-trip verify a full 12-field camera frame with purr_bits_put_changed_difference_k.
static uint32_t encode_and_verify_camera_s2(const camera_frame *now, const camera_frame *was, const bool tuned)
{
    uint8_t buf[128] = {0};
    purr_bits w = {buf, sizeof buf, 0, false};
    purr_bits_put_bool(&w, now->orthographic != was->orthographic);
    for (int f = 0; f < CAM_INT_COUNT; f++) {
        const uint32_t k = tuned ? camera_field_k(f) : 2u;
        purr_bits_put_changed_difference_k(&w, (uint32_t)now->v[f], (uint32_t)was->v[f], k);
    }
    const uint32_t bits = w.bit;
    const uint32_t bytes = purr_bits_end(&w);
    PURR_CHECK(bytes > 0 && !w.overflow);

    purr_bits r = {buf, bytes, 0, false};
    const bool got_ortho = was->orthographic != purr_bits_get_bool(&r);
    PURR_CHECK(got_ortho == now->orthographic);
    for (int f = 0; f < CAM_INT_COUNT; f++) {
        const uint32_t k = tuned ? camera_field_k(f) : 2u;
        const uint32_t got = purr_bits_get_bool(&r)
                                 ? purr_bits_get_difference_k(&r, (uint32_t)was->v[f], k)
                                 : (uint32_t)was->v[f];
        PURR_CHECK(got == (uint32_t)now->v[f]);
    }
    PURR_CHECK(!r.overflow && r.bit == bits);
    return bits;
}

static uint32_t bits_diff_k(const uint32_t now, const uint32_t was, const uint32_t k)
{
    uint8_t buf[8] = {0};
    purr_bits b = {buf, sizeof buf, 0, false};
    purr_bits_put_changed_difference_k(&b, now, was, k);
    return b.bit;
}

PURR_TEST(bits_camera_delta_measurement)
{
    static const uint32_t rates[] = {30u, 60u};
    camera_frame frames[601];

    printf("\n=== Camera delta wire bits/tick (avg / max across all 12 fields) ===\n");
    for (size_t ri = 0; ri < sizeof rates / sizeof rates[0]; ri++) {
        const uint32_t hz = rates[ri];
        const uint32_t ticks = hz * 10u;
        printf("\n--- %u ticks/s (%u ticks) ---\n", hz, ticks);
        printf("%-13s | %11s | %11s | %11s | %11s | %11s | %11s | %11s\n",
               "trace", "old_varint", "default_k2", "eg1_k", "s2_k", "velPos+s2", "velDamp+s2", "velAll+s2");

        for (int tk = 0; tk < TRACE_COUNT; tk++) {
            generate_trace((trace_kind)tk, hz, frames, ticks + 1u);
            uint64_t sum[7] = {0};
            uint32_t worst[7] = {0};
            for (uint32_t i = 1; i <= ticks; i++) {
                uint32_t tb[7] = {0};
                tb[0] = 1u; // old_varint + ortho bool
                tb[1] = encode_and_verify_camera_s2(&frames[i], &frames[i - 1u], false);
                tb[2] = 1u; // eg1_k
                tb[3] = encode_and_verify_camera_s2(&frames[i], &frames[i - 1u], true);
                tb[4] = 1u; // velPos + 1st-order rot
                tb[5] = 1u; // velPos + half-vel rot
                tb[6] = 1u; // velAll (full vel pos + rot)
                for (int f = 0; f < CAM_INT_COUNT; f++) {
                    const uint32_t now = (uint32_t)frames[i].v[f];
                    const uint32_t was = (uint32_t)frames[i - 1u].v[f];
                    const uint32_t before = (uint32_t)frames[i >= 2u ? i - 2u : 0u].v[f];
                    const uint32_t dv = was - before;
                    const uint32_t pred_full = was + dv;
                    const uint32_t pred_half = was + (uint32_t)((int32_t)dv >> 1);
                    const bool is_pos = f >= CAM_POS_X && f <= CAM_POS_Z;
                    const bool is_rot = f == CAM_YAW || f == CAM_PITCH;
                    const uint32_t k = camera_field_k(f);

                    tb[0] += bits_old_varint(now, was);
                    tb[2] += bits_eg1_k(now, was, is_pos ? 9u : (f == CAM_YAW ? 15u : (f == CAM_PITCH ? 14u : 2u)));
                    tb[4] += is_pos ? bits_diff_k(now, pred_full, 5u) : bits_diff_k(now, was, k);
                    tb[5] += is_pos ? bits_diff_k(now, pred_full, 5u)
                                    : (is_rot ? bits_diff_k(now, pred_half, 13u) : bits_diff_k(now, was, 2u));
                    tb[6] += is_pos ? bits_diff_k(now, pred_full, 5u)
                                    : (is_rot ? bits_diff_k(now, pred_full, 12u) : bits_diff_k(now, was, 2u));
                }
                for (int c = 0; c < 7; c++) {
                    sum[c] += tb[c];
                    if (tb[c] > worst[c]) worst[c] = tb[c];
                }
            }
            printf("%-13s", trace_name((trace_kind)tk));
            for (int c = 0; c < 7; c++) printf(" | %5.1f / %3u", (double)sum[c] / (double)ticks, worst[c]);
            printf("\n");

            if (tk == TRACE_STILL) {
                PURR_CHECK(sum[1] == (uint64_t)ticks * 12u && sum[3] == (uint64_t)ticks * 12u);
            } else {
                // Tuned s2(k) must strictly beat old varint on every moving trace
                PURR_CHECK(sum[3] < sum[0]);
            }
        }
    }

    // Each field's k against every k it could have, summed over the moving traces at 60 ticks/s
    printf("\n=== Best k per field, 60 Hz, moving traces (bits over all ticks) ===\n");
    static const int swept[] = {CAM_POS_X, CAM_PITCH, CAM_YAW};
    static const char *const swept_name[] = {"place", "pitch", "yaw"};
    for (size_t si = 0; si < sizeof swept / sizeof swept[0]; si++) {
        uint64_t best = UINT64_MAX;
        uint32_t best_k = 0;
        for (uint32_t k = 0; k <= 24u; k++) {
            uint64_t total = 0;
            for (int tk = 0; tk < TRACE_COUNT; tk++) {
                if (tk == TRACE_STILL) continue;
                generate_trace((trace_kind)tk, 60u, frames, 601u);
                for (uint32_t i = 1; i <= 600u; i++) {
                    const int last = swept[si] == CAM_POS_X ? CAM_POS_Z : swept[si];
                    for (int f = swept[si]; f <= last; f++) {
                        total += bits_diff_k((uint32_t)frames[i].v[f], (uint32_t)frames[i - 1u].v[f], k);
                    }
                }
            }
            if (total < best) { best = total; best_k = k; }
        }
        printf("%-5s best k=%2u (%llu bits)\n", swept_name[si], best_k, (unsigned long long)best);
    }

    // What each precision costs on fps_combat at 60 Hz: the sent units coarsened from the finest, k moved with them
    printf("\n=== Precision cost on fps_combat (60 Hz, 12 fields) ===\n");
    static const int place_div[] = {10, 1};  // millimetres, tenths of one
    static const int turn_shift[] = {8, 4, 0}; // 1/65536, 1/1048576, 1/16777216 of a turn
    generate_trace(TRACE_FPS_COMBAT, 60u, frames, 601u);
    for (size_t pd = 0; pd < sizeof place_div / sizeof place_div[0]; pd++) {
        for (size_t rd = 0; rd < sizeof turn_shift / sizeof turn_shift[0]; rd++) {
            uint64_t sum = 0;
            const int sh = turn_shift[rd];
            for (uint32_t i = 1; i <= 600u; i++) {
                sum += 1u;
                for (int f = 0; f < CAM_INT_COUNT; f++) {
                    int32_t now = frames[i].v[f], was = frames[i - 1u].v[f];
                    uint32_t k = camera_field_k(f);
                    if (f >= CAM_POS_X && f <= CAM_POS_Z && place_div[pd] > 1) {
                        now = quant_i32((double)now / place_div[pd]);
                        was = quant_i32((double)was / place_div[pd]);
                        k -= 3u;
                    } else if (f == CAM_PITCH || f == CAM_YAW) {
                        now = quant_i32((double)now / (double)(1 << sh));
                        was = quant_i32((double)was / (double)(1 << sh));
                        k -= (uint32_t)sh;
                    }
                    sum += bits_diff_k((uint32_t)now, (uint32_t)was, k);
                }
            }
            printf("place=%s turn=1/%8u : %5.1f bits/tick\n", place_div[pd] > 1 ? "1mm  " : "0.1mm",
                   16777216u >> sh, (double)sum / 600.0);
        }
    }
}
