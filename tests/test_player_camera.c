// A camera as an engine has it, into the numbers every input carries (purr/player_camera.h)

#include <math.h>

#include "purr/player_camera.h"
#include "purr_test.h"

static const purr_camera_now LEVEL = {
    .x = 1.5, .y = -0.25, .z = 0.042, .pitch = 350.0, .yaw = 90.0, .field_of_view = 60.0f, .aspect = 1.7778f,
    .near_clip = 0.3f, .far_clip = 1000.0f, .half_height = 5.0f,
};

PURR_TEST(player_camera_is_sent_in_whole_numbers)
{
    purr_camera_sent sent = {0};
    purr_camera_send(&sent, &LEVEL);
    PURR_CHECK(sent.position[0] == 15000 && sent.position[1] == -2500 && sent.position[2] == 420);
    PURR_CHECK(sent.angles[0] == -466034 && sent.angles[1] == 4194304 && sent.angles[2] == 0); // 10 degrees up, not 350 down
    PURR_CHECK(sent.field_of_view == 6000 && sent.aspect == 17778 && sent.near_clip == 300 && sent.far_clip == 1000000);
    PURR_CHECK(sent.half_height == 5000 && !sent.orthographic); // The size an engine's camera keeps while it has perspective
}

// Turning on and on goes past a turn without a jump, either way
PURR_TEST(player_camera_turns_on_past_a_whole_turn)
{
    purr_camera_sent sent = {0};
    purr_camera_now now = LEVEL;
    int32_t last = 0;
    bool small = true;
    for (int i = 0; i <= 1000; i++) {
        now.yaw = fmod(i * 7.0, 360.0);
        purr_camera_send(&sent, &now);
        small &= i == 0 || (sent.angles[1] - last >= 326223 && sent.angles[1] - last <= 326225); // 7 degrees
        last = sent.angles[1];
    }
    PURR_CHECK(small && sent.angles[1] / 16777216 == 19); // 7,000 degrees
    for (int i = 1000; i >= -1000; i--) {
        now.yaw = i * 7.0; // As an engine that doesn't bring its angles back within a turn has it
        purr_camera_send(&sent, &now);
    }
    PURR_CHECK(sent.angles[1] / 16777216 == -19);
    // ...and past what 32 bits hold, where it wraps
    now.yaw = 0.0;
    for (int i = 0; i < 1000; i++) {
        now.yaw += 170.0;
        purr_camera_send(&sent, &now);
    }
    PURR_CHECK((sent.angles[1] & 16777215) == (int32_t)(int64_t)floor(fmod(now.yaw, 360.0) * (16777216.0 / 360.0) + 0.5));
}

// A roll that is the engine's rounding of none sends none, whichever side of a turn it is on; one that's there is sent
PURR_TEST(player_camera_that_does_not_roll_sends_no_roll)
{
    purr_camera_sent sent = {0};
    purr_camera_now now = LEVEL;
    const double none[] = {0.0009, -0.0009, 359.9992, -360.0, 1e-9};
    for (int i = 0; i < 5; i++) {
        now.roll = none[i];
        purr_camera_send(&sent, &now);
        PURR_CHECK(sent.angles[2] == 0);
    }
    now.roll = 0.002;
    purr_camera_send(&sent, &now);
    PURR_CHECK(sent.angles[2] == 93);
    now.pitch = 0.0009; // The others are as they are
    purr_camera_send(&sent, &now);
    PURR_CHECK(sent.angles[0] == 42);
}

// What is no number leaves what was sent, and what can't be said is as far as can be
PURR_TEST(player_camera_numbers_that_cannot_be_sent)
{
    purr_camera_sent sent = {0};
    purr_camera_send(&sent, &LEVEL);
    const purr_camera_now broken = {
        .x = NAN, .y = INFINITY, .z = -1e30, .pitch = NAN, .yaw = INFINITY, .roll = -INFINITY, .field_of_view = NAN,
        .aspect = INFINITY, .near_clip = -INFINITY, .far_clip = 3.0e7f, .half_height = NAN, .orthographic = true,
    };
    purr_camera_send(&sent, &broken);
    PURR_CHECK(sent.position[0] == 15000 && sent.position[1] == 2000000000 && sent.position[2] == -2000000000);
    PURR_CHECK(sent.angles[0] == -466034 && sent.angles[1] == 4194304 && sent.angles[2] == 0);
    PURR_CHECK(sent.field_of_view == 6000 && sent.aspect == 1000000000 && sent.near_clip == -2000000000);
    PURR_CHECK(sent.far_clip == 2000000000 && sent.half_height == 5000 && sent.orthographic);
    const purr_camera_now wide = {.field_of_view = 200.0f, .aspect = -1.0f};
    purr_camera_send(&sent, &wide);
    PURR_CHECK(sent.field_of_view == 18000 && sent.aspect == 0 && !sent.orthographic);
}
