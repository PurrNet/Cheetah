#include "purr/player_camera.h"

#include "purr/math.h"

enum { TURN = 16777216, LEVEL = TURN / 360000 }; // A thousandth of a degree

static void whole(int32_t *to, const double value, const double per)
{
    const double n = value * per;
    if (n == n) *to = (int32_t)purr_round_d(n < -2.0e9 ? -2.0e9 : n > 2.0e9 ? 2.0e9 : n);
}

static void between(int32_t *to, const float value, const float most, const double per)
{
    whole(to, value < 0.0f ? 0.0 : value > most ? (double)most : (double)value, per);
}

static void turn(int32_t *angle, const double degrees, const int32_t level)
{
    const double units = degrees * ((double)TURN / 360.0);
    if (!(units > -9.0e18 && units < 9.0e18)) return; // Not a number, or none whose turn can be told
    const uint32_t mask = (uint32_t)TURN - 1u, half = (uint32_t)TURN / 2u;
    uint32_t now = (uint32_t)(uint64_t)(int64_t)purr_round_d(units) & mask;
    const int32_t off = (int32_t)((now + half) & mask) - (int32_t)half;
    if (off <= level && off >= -level) now = 0u;
    const uint32_t change = ((now - (uint32_t)*angle + half) & mask) - half; // The shorter way round
    *angle = (int32_t)((uint32_t)*angle + change);
}

void purr_camera_send(purr_camera_sent *camera, const purr_camera_now *now)
{
    whole(&camera->position[0], now->x, 10000.0);
    whole(&camera->position[1], now->y, 10000.0);
    whole(&camera->position[2], now->z, 10000.0);
    turn(&camera->angles[0], now->pitch, 0);
    turn(&camera->angles[1], now->yaw, 0);
    turn(&camera->angles[2], now->roll, LEVEL);
    between(&camera->field_of_view, now->field_of_view, 180.0f, 100.0);
    between(&camera->aspect, now->aspect, 100000.0f, 10000.0);
    whole(&camera->near_clip, (double)now->near_clip, 1000.0);
    whole(&camera->far_clip, (double)now->far_clip, 1000.0);
    whole(&camera->half_height, (double)now->half_height, 1000.0);
    camera->orthographic = now->orthographic;
}
