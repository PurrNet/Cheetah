#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world before, previous, after, after_previous, verified;
static purr_local local, other_local;
static purr_views views;
static purr_entity BODY;
static purr_entity BODY64;

static bool near(float a, float b) { return purr_abs_f(a - b) < 0.00002f; }
static bool same_rotation(purr_quaternion a, purr_quaternion b)
{
    return purr_abs_f(purr_dot_q(purr_normalize_q(a), purr_normalize_q(b))) > 0.99999f;
}

static void start(void)
{
    purr_local_init(&local);
    purr_local_init(&other_local);
    purr_world_init(&before, 1.0f / 60.0f);
    BODY = purr_entity_in_slot(&before.entities, 1);
    BODY64 = purr_entity_in_slot(&before.entities, 2);
    purr_world_copy(&previous, &before);
    purr_world_copy(&after, &before);
    purr_world_copy(&after_previous, &before);
    purr_world_copy(&verified, &before);
    memset(&views, 0, sizeof views);
}

static void scalar(purr_world *w, float value)
{
    Body b = purr_get_Body(w, BODY);
    b.state.pose.scalar = value;
    b.state.pose.planar = purr_f2(value, value + 1);
    b.state.pose.spatial = purr_f3(value, value + 1, value + 2);
    b.state.pose.wide = purr_f4(value, value + 1, value + 2, value + 3);
    b.state.pose.ordinary = value;
    b.state.immediate = b.state.pose;
    purr_set_Body(w, BODY, b);
    w->Camera.center = purr_f3(value, value + 1, value + 2);
}

static void scalar64(purr_world *w, double value)
{
    Body64 b = purr_get_Body64(w, BODY64);
    b.state.pose.scalar = value;
    b.state.pose.planar = purr_d2(value, value + .125);
    b.state.pose.spatial = purr_d3(value, value + .125, value + .25);
    b.state.pose.wide = purr_d4(value, value + .125, value + .25, value + .375);
    b.state.pose.ordinary = value;
    b.state.immediate = b.state.pose;
    purr_set_Body64(w, BODY64, b);
    w->Camera64.center = b.state.pose.spatial;
}

static void correct_on(purr_local *l, float alpha)
{
    const purr_view_correction c = {.before = &before, .before_previous = &previous, .after = &after,
        .after_previous = &after_previous, .alpha = alpha};
    purr_local_correct(l, &c);
}

static void frame_on(purr_local *l, const purr_world *w, const purr_world *prev, const purr_world *v, float alpha)
{
    purr_frame(w, prev, alpha, v, NULL, 1.0f, l, &views);
}

PURR_TEST(corrections_accumulate_without_lagging_normal_motion_or_other_fields)
{
    start();
    scalar(&previous, 10); scalar(&before, 14);
    scalar(&after_previous, 4); scalar(&after, 8);
    const uint64_t hash = purr_world_hash(&after);
    correct_on(&local, 0.5f);
    frame_on(&local, &after, &after_previous, &verified, 0.5f);
    PURR_CHECK(local.Observed.first.pose.scalar == 12);
    PURR_CHECK(local.Observed.first.pose.planar.x == 12 && local.Observed.first.pose.planar.y == 13);
    PURR_CHECK(local.Observed.first.pose.spatial.z == 14 && local.Observed.first.pose.wide.w == 15);
    PURR_CHECK(local.Observed.first.pose.ordinary == 6 && local.Observed.first.immediate.scalar == 8);
    PURR_CHECK(local.Observed.center.x == 12 && local.Observed.center.z == 14);
    PURR_CHECK(local.Observed.second.pose.scalar == local.Observed.first.pose.scalar);
    PURR_CHECK(purr_world_hash(&after) == hash && purr_get_Body(&after, BODY).state.pose.scalar == 8);

    scalar(&after, 10); // Two units of ordinary movement are all presented.
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(local.Observed.first.pose.scalar == 16);
    purr_world_copy(&before, &after);
    scalar(&after, 7); // A second correction adds three to the six still present.
    correct_on(&local, 1);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(local.Observed.first.pose.scalar == 16);
    purr_local_age_views(&local, 0.075f, 0.075f);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(near(local.Observed.first.pose.scalar, 11.5f));
    PURR_CHECK(local.Observed.first.pose.scalar == local.Observed.second.pose.scalar);
}

// A guess that was right is passed over: the error of one that wasn't is still shown, until the object jumps
PURR_TEST(corrections_a_right_guess_keeps_the_error_there_was_and_a_jump_ends_it)
{
    start();
    scalar(&before, 5); scalar(&after, 3);
    correct_on(&local, 1);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(local.Observed.first.pose.scalar == 5);
    scalar(&after, 8); scalar(&after_previous, 6);
    purr_world_copy(&before, &after); purr_world_copy(&previous, &after_previous);
    correct_on(&local, 0.5f);
    frame_on(&local, &after, &after_previous, &after, 0.5f);
    PURR_CHECK(local.Observed.first.pose.scalar == 9);
    purr_entity_snap(&after.entities, BODY);
    purr_world_copy(&before, &after);
    correct_on(&local, 1);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(local.Observed.first.pose.scalar == 8);
    // ...and a wrong guess after the jump starts from nothing
    scalar(&before, 9);
    correct_on(&local, 1);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(local.Observed.first.pose.scalar == 9);
}

// Two worlds with the very same pages (nothing wrote the body since) are guessed right only where the ticks they are
// drawn from are the same too: a body is corrected that stands where it was guessed and came there another way
PURR_TEST(corrections_a_body_nothing_wrote_is_corrected_for_the_tick_it_is_blended_from)
{
    start();
    scalar(&after, 8);
    purr_world_copy(&before, &after);
    purr_world_copy(&previous, &after); purr_world_copy(&after_previous, &after);
    correct_on(&local, 0.5f);
    PURR_CHECK(local.purr_corrections_Body.rows.count == 0);
    scalar(&previous, 6); scalar(&after_previous, 4);
    correct_on(&local, 1); // (Drawn at the tick itself, the one before isn't read)
    PURR_CHECK(local.purr_corrections_Body.rows.count == 0);
    correct_on(&local, 0.5f); // Drawn at 7, and now at 6
    frame_on(&local, &after, &after_previous, &after, 0.5f);
    PURR_CHECK(local.Observed.first.pose.scalar == 7);
    // With one tick before alone, the other is drawn as it is
    start();
    scalar(&after, 8);
    purr_world_copy(&before, &after);
    scalar(&after_previous, 4);
    const purr_view_correction c = {.before = &before, .before_previous = NULL, .after = &after,
        .after_previous = &after_previous, .alpha = 0.5f};
    purr_local_correct(&local, &c);
    frame_on(&local, &after, &after_previous, &after, 0.5f);
    PURR_CHECK(local.Observed.first.pose.scalar == 8);
}

PURR_TEST(corrections_zero_error_preserves_exact_interpolation_and_snap_struct_boundary)
{
    start();
    scalar(&previous, 1); scalar(&before, 3);
    purr_world_copy(&after_previous, &previous); purr_world_copy(&after, &before);
    correct_on(&local, 0.333f);
    frame_on(&local, &after, &after_previous, &after, 0.333f);
    const float expected = purr_lerp_f(1, 3, 0.333f);
    PURR_CHECK(local.Observed.first.pose.scalar == expected);
    PURR_CHECK(local.Observed.first.pose.ordinary == expected);
    PURR_CHECK(local.Observed.first.immediate.scalar == 3);
    PURR_CHECK(local.purr_corrections_Body.rows.count == 0);
    PURR_CHECK(!local.purr_correction_Camera.valid);
}

PURR_TEST(corrections_rotations_wrap_normalize_accumulate_and_decay_independently_of_frames)
{
    start();
    Body b = purr_get_Body(&before, BODY);
    b.state.pose.angle = PURR_PI_F - 0.1f;
    b.state.pose.rotation = purr_axisangle_q(purr_f3(1, 0, 0), 2.8f);
    purr_set_Body(&before, BODY, b);
    purr_world_copy(&previous, &before);
    b.state.pose.angle = -PURR_PI_F + 0.1f;
    b.state.pose.rotation = purr_axisangle_q(purr_f3(0, 1, 0), 0.4f);
    purr_set_Body(&after, BODY, b);
    purr_world_copy(&after_previous, &after);
    before.Camera.angle = PURR_PI_F - 0.1f;
    after.Camera.angle = -PURR_PI_F + 0.1f;
    correct_on(&local, 1); correct_on(&other_local, 1);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(near(purr_sin_f(local.Observed.first.pose.angle), purr_sin_f(before.Camera.angle)));
    PURR_CHECK(same_rotation(local.Observed.first.pose.rotation, purr_get_Body(&before, BODY).state.pose.rotation));
    PURR_CHECK(near(purr_dot_q(local.Observed.first.pose.rotation, local.Observed.first.pose.rotation), 1));
    purr_local_age_views(&local, 0.15f, 0.075f);
    purr_local_age_views(&other_local, 0.075f, 0.075f); purr_local_age_views(&other_local, 0.075f, 0.075f);
    frame_on(&local, &after, NULL, &after, 1);
    frame_on(&other_local, &after, NULL, &after, 1);
    PURR_CHECK(same_rotation(local.Observed.first.pose.rotation, other_local.Observed.first.pose.rotation));
    PURR_CHECK(near(local.Observed.first.pose.angle, other_local.Observed.first.pose.angle));

    // The tagged float's ordinary interpolation crosses pi by the short route.
    const purr_view_correction reset = {.reset = true};
    purr_local_correct(&local, &reset);
    frame_on(&local, &after, &before, &after, 0.5f);
    PURR_CHECK(near(local.Observed.first.pose.angle, PURR_PI_F));
    PURR_CHECK(!near(local.Observed.first.pose.angle, 0));
}

PURR_TEST(corrections_quaternion_sign_and_repeated_noncommuting_corrections)
{
    start();
    Body b = purr_get_Body(&before, BODY);
    const purr_quaternion a = purr_axisangle_q(purr_f3(1, 0, 0), 0.8f);
    b.state.pose.rotation = a; purr_set_Body(&before, BODY, b);
    b.state.pose.rotation = (purr_quaternion){purr_neg_f4(a.value)}; purr_set_Body(&after, BODY, b);
    correct_on(&local, 1);
    PURR_CHECK(local.purr_corrections_Body.rows.count == 0);
    b.state.pose.rotation = purr_axisangle_q(purr_f3(0, 1, 0), 0.7f); purr_set_Body(&after, BODY, b);
    correct_on(&local, 1);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(same_rotation(local.Observed.first.pose.rotation, a));
    purr_world_copy(&before, &after);
    b.state.pose.rotation = purr_axisangle_q(purr_f3(0, 0, 1), -0.6f); purr_set_Body(&after, BODY, b);
    correct_on(&local, 1);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(same_rotation(local.Observed.first.pose.rotation, a));
}

PURR_TEST(corrections_large_finite_radians_reduce_without_precision_loss_or_overflow)
{
    start();
    Body b = purr_get_Body(&before, BODY);
    b.state.pose.angle = 1.0e20f;
    purr_set_Body(&before, BODY, b);
    correct_on(&local, 1);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(near(purr_sin_f(local.Observed.first.pose.angle), purr_sin_f(1.0e20f)));
    PURR_CHECK(near(purr_cos_f(local.Observed.first.pose.angle), purr_cos_f(1.0e20f)));
    const purr_view_correction reset = {.reset = true};
    purr_local_correct(&local, &reset);
    frame_on(&local, &after, &before, &after, 0.5f);
    const float angle = purr_atan2_f(purr_sin_f(1.0e20f), purr_cos_f(1.0e20f));
    PURR_CHECK(near(local.Observed.first.pose.angle, angle * 0.5f));

    b.state.pose.angle = 3.0e38f;
    purr_set_Body(&before, BODY, b);
    b.state.pose.angle = -3.0e38f;
    purr_set_Body(&after, BODY, b);
    correct_on(&local, 1);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(near(purr_sin_f(local.Observed.first.pose.angle), purr_sin_f(3.0e38f)));
    PURR_CHECK(near(purr_cos_f(local.Observed.first.pose.angle), purr_cos_f(3.0e38f)));
    frame_on(&local, &after, &before, &after, 0.5f);
    PURR_CHECK(purr_is_finite_f(local.Observed.first.pose.angle));
}

PURR_TEST(corrections_clear_for_snaps_and_confirmed_removal)
{
    start(); scalar(&before, 20); scalar(&after, 10); correct_on(&local, 1);
    purr_entity_snap(&after.entities, BODY);
    after.Rules.snapCamera = true; purr_world_tick(&after);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(local.Observed.first.pose.scalar == 10 && local.Observed.center.x == 10);
    PURR_CHECK(local.purr_corrections_Body.rows.count == 0 && !local.purr_correction_Camera.valid);

    start(); scalar(&before, 20); scalar(&after, 10); correct_on(&local, 1);
    purr_world_copy(&verified, &after);
    after.Rules.remove = true; purr_world_tick(&after);
    frame_on(&local, &after, NULL, &verified, 1);
    PURR_CHECK(local.purr_corrections_Body.rows.count == 1);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(local.purr_corrections_Body.rows.count == 0);
}

PURR_TEST(corrections_private_cache_never_changes_world_or_local_packed_bytes)
{
    start(); scalar(&before, 20); scalar(&after, 10);
    const uint64_t hash = purr_world_hash(&after);
    const uint32_t size = purr_local_pack(&local, NULL, 0);
    uint8_t *a = malloc(size), *b = malloc(size);
    PURR_REQUIRE(a && b);
    PURR_REQUIRE(purr_local_pack(&local, a, size) == size);
    correct_on(&local, 1);
    PURR_REQUIRE(local.purr_corrections_Body.rows.count == 1 && local.purr_correction_Camera.valid);
    PURR_REQUIRE(purr_local_pack(&local, b, size) == size);
    PURR_CHECK(memcmp(a, b, size) == 0 && purr_world_hash(&after) == hash);
    PURR_REQUIRE(purr_local_unpack(&other_local, b, size));
    PURR_CHECK(other_local.purr_corrections_Body.rows.count == 0 && !other_local.purr_correction_Camera.valid);
    const purr_view_correction reset = {.reset = true};
    purr_local_correct(&local, &reset);
    PURR_CHECK(local.purr_corrections_Body.rows.count == 0 && !local.purr_correction_Camera.valid);
    free(a); free(b);
}

PURR_TEST(corrections_double_positions_preserve_large_world_offsets_and_responsive_motion)
{
    const double origin = 1000000000.0;
    start();
    scalar64(&previous, origin + 1); scalar64(&before, origin + 1.25);
    scalar64(&after_previous, origin + .5); scalar64(&after, origin + .75);
    const uint64_t hash = purr_world_hash(&after);
    correct_on(&local, .5f);
    frame_on(&local, &after, &after_previous, &verified, .5f);
    PURR_CHECK(local.Observed64.first.pose.scalar == origin + 1.125);
    PURR_CHECK(local.Observed64.first.pose.planar.y == origin + 1.25);
    PURR_CHECK(local.Observed64.first.pose.spatial.z == origin + 1.375);
    PURR_CHECK(local.Observed64.first.pose.wide.w == origin + 1.5);
    PURR_CHECK(local.Observed64.center.x == origin + 1.125 && local.Observed64.center.z == origin + 1.375);
    PURR_CHECK(local.Observed64.first.pose.ordinary == origin + .625);
    PURR_CHECK(local.Observed64.first.immediate.scalar == origin + .75);
    PURR_CHECK(local.Observed64.second.pose.scalar == local.Observed64.first.pose.scalar);
    PURR_CHECK(purr_world_hash(&after) == hash && purr_get_Body64(&after, BODY64).state.pose.scalar == origin + .75);

    scalar64(&after, origin + 1);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(local.Observed64.first.pose.scalar == origin + 1.5);
    purr_world_copy(&before, &after);
    scalar64(&after, origin + .875);
    correct_on(&local, 1);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(local.Observed64.first.pose.scalar == origin + 1.5);
    purr_local_age_views(&local, .075f, 0.075f);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(local.Observed64.first.pose.scalar == origin + 1.1875);
    PURR_CHECK(local.Observed64.first.pose.wide.w == origin + 1.5625);
    PURR_CHECK(local.Observed64.center.x == origin + 1.1875);
    PURR_CHECK(local.Observed64.second.pose.scalar == local.Observed64.first.pose.scalar);
}

PURR_TEST(corrections_double_error_and_zero_error_interpolation_keep_binary64_precision)
{
    start(); scalar64(&before, 1); scalar64(&after, .9);
    correct_on(&local, 1);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(local.Observed64.first.pose.scalar == 1 && local.Observed64.center.x == 1);
    // Storing the ~0.1 correction in float would fail the exact checks above.
    purr_local_age_views(&local, .075f, 0.075f);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(purr_abs_d(local.Observed64.first.pose.scalar - .95) < 1e-8);

    start(); scalar64(&previous, 1000000000.25); scalar64(&before, 1000000000.75);
    purr_world_copy(&after_previous, &previous); purr_world_copy(&after, &before);
    correct_on(&local, .333f);
    frame_on(&local, &after, &after_previous, &after, .333f);
    const double expected = 1000000000.25 + (double).333f * .5;
    PURR_CHECK(local.Observed64.first.pose.scalar == expected && local.Observed64.center.x == expected);
    PURR_CHECK(local.Observed64.first.pose.ordinary == expected);
    PURR_CHECK(local.Observed64.first.immediate.scalar == 1000000000.75);
    PURR_CHECK(local.purr_corrections_Body64.rows.count == 0 && !local.purr_correction_Camera64.valid);
}

PURR_TEST(corrections_double_positions_clear_on_snaps_and_confirmed_removal)
{
    start(); scalar64(&before, 1000000000.5); scalar64(&after, 1000000000.25); correct_on(&local, 1);
    purr_entity_snap(&after.entities, BODY64);
    after.Rules.snapCamera = true; purr_world_tick(&after);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(local.Observed64.first.pose.scalar == 1000000000.25 && local.Observed64.center.x == 1000000000.25);
    PURR_CHECK(local.purr_corrections_Body64.rows.count == 0 && !local.purr_correction_Camera64.valid);

    start(); scalar64(&before, 1); scalar64(&after, .9); correct_on(&local, 1);
    purr_world_copy(&verified, &after);
    after.Rules.remove = true; purr_world_tick(&after);
    frame_on(&local, &after, NULL, &verified, 1);
    PURR_CHECK(local.purr_corrections_Body64.rows.count == 1);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(local.purr_corrections_Body64.rows.count == 0);
}

PURR_TEST(corrections_double_errors_remain_private_and_reset_on_replacement)
{
    start(); scalar64(&before, 1000000000.5); scalar64(&after, 1000000000.25);
    const uint64_t hash = purr_world_hash(&after);
    const uint32_t size = purr_local_pack(&local, NULL, 0);
    uint8_t *a = malloc(size), *b = malloc(size);
    PURR_REQUIRE(a && b && purr_local_pack(&local, a, size) == size);
    correct_on(&local, 1);
    PURR_REQUIRE(local.purr_corrections_Body64.rows.count == 1 && local.purr_correction_Camera64.valid);
    PURR_REQUIRE(purr_local_pack(&local, b, size) == size);
    PURR_CHECK(memcmp(a, b, size) == 0 && purr_world_hash(&after) == hash);
    PURR_REQUIRE(purr_local_unpack(&other_local, b, size));
    PURR_CHECK(other_local.purr_corrections_Body64.rows.count == 0 && !other_local.purr_correction_Camera64.valid);
    const purr_view_correction reset = {.reset = true};
    purr_local_correct(&local, &reset);
    PURR_CHECK(local.purr_corrections_Body64.rows.count == 0 && !local.purr_correction_Camera64.valid);
    free(a); free(b);
}

// Half is gone in a half-life, and the rest at the speed it has by then: it ends, in as many frames as it's drawn in
PURR_TEST(corrections_end_at_a_steady_speed_at_any_frame_rate)
{
    static const int rates[] = {30, 60, 144, 1000};
    for (int r = 0; r < 4; r++) {
        start(); scalar(&before, 20); scalar(&after, 10);
        Body turned = purr_get_Body(&before, BODY);
        turned.state.pose.rotation = purr_axisangle_q(purr_f3(0, 1, 0), 0.8f);
        purr_set_Body(&before, BODY, turned);
        turned = purr_get_Body(&after, BODY);
        turned.state.pose.rotation = purr_identity_q();
        purr_set_Body(&after, BODY, turned);
        correct_on(&local, 1);
        const float seconds = 1.0f / (float)rates[r];
        float at = 0, was = 10, fastest = 0;
        while (at < 0.25f) {
            purr_local_age_views(&local, seconds, 0.075f);
            at += seconds;
            frame_on(&local, &after, NULL, &after, 1);
            const float left = local.Observed.first.pose.scalar - 10;
            const float lives = at / 0.075f;
            const float line = 0.5f - 0.34657359f * (lives - 1);
            const float share = lives <= 1 ? purr_exp_f(-0.69314718f * lives) : line > 0 ? line : 0;
            PURR_CHECK(purr_abs_f(left - 10 * share) < 0.002f);
            PURR_CHECK(purr_abs_f(purr_dot_q(local.Observed.first.pose.rotation, purr_axisangle_q(purr_f3(0, 1, 0), 0.8f * share))) > 0.9999f);
            if (was - left > fastest) fastest = was - left;
            was = left;
        }
        PURR_CHECK(fastest <= 10 * 0.69314718f * seconds / 0.075f + 0.001f); // Never faster than it began
        PURR_CHECK(was == 0);
        PURR_CHECK(local.purr_corrections_Body.rows.count == 0 && !local.purr_correction_Camera.valid);
    }
}

// Another wrong guess on the way is added to what's left, which goes on at the speed it went
PURR_TEST(corrections_go_on_at_their_speed_as_more_is_added)
{
    start(); scalar(&before, 18); scalar(&after, 10);
    correct_on(&local, 1);
    purr_local_age_views(&local, 0.1125f, 0.075f); // One and a half half-lives
    const float left = 0.5f - 0.34657359f * 0.5f;
    purr_world_copy(&before, &after);
    Body b = purr_get_Body(&after, BODY);
    b.state.pose.ordinary += 3;
    purr_set_Body(&after, BODY, b);
    correct_on(&local, 1);
    purr_local_age_views(&local, 0.0375f, 0.075f);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(near(local.Observed.first.pose.scalar, 10 + 8 * (left - 0.34657359f * 0.5f)));
    PURR_CHECK(near(local.Observed.center.x, 10 + 8 * (left - 0.34657359f * 0.5f)));
    purr_world_copy(&before, &after);
    scalar(&before, 11);
    correct_on(&local, 1);
    const float now = 8 * (left - 0.34657359f * 0.5f) + 1;
    purr_local_age_views(&local, 0.0375f, 0.075f);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(near(local.Observed.first.pose.scalar, 10 + now - 8 * 0.34657359f * 0.5f));
    // One bigger than the first ever was begins again: half of it is gone in a half-life
    purr_world_copy(&before, &after);
    scalar(&before, 40);
    correct_on(&local, 1);
    const float more = now - 8 * 0.34657359f * 0.5f + 30;
    purr_local_age_views(&local, 0.075f, 0.075f);
    frame_on(&local, &after, NULL, &after, 1);
    PURR_CHECK(purr_abs_f(local.Observed.first.pose.scalar - (10 + more * 0.5f)) < 0.0001f);
}

// A player who strafes with a stick that is never still, looking around all the while: every tick's guess is wrong by a
// little, in place and in turn, and the big wrong guess before them is over as soon as if they had been right
PURR_TEST(corrections_small_ones_every_tick_dont_keep_a_big_one_from_ending)
{
    start();
    Body b = purr_get_Body(&after, BODY);
    b.state.pose.rotation = purr_identity_q();
    purr_set_Body(&after, BODY, b);
    Body guess = b;
    guess.state.pose.spatial = purr_f3(1, 0, 0); // A metre
    purr_set_Body(&before, BODY, guess);
    correct_on(&local, 1);
    int frames = 0;
    for (; frames < 60; frames++) {
        purr_local_age_views(&local, 1.0f / 60.0f, 0.075f);
        guess = b;
        guess.state.pose.spatial.x += frames % 2 ? 0.004f : -0.004f;
        guess.state.pose.spatial.z += frames % 3 ? 0.002f : -0.004f;
        guess.state.pose.rotation = purr_axisangle_q(purr_f3(0, 1, 0), 0.05f);
        purr_set_Body(&before, BODY, guess);
        correct_on(&local, 1);
        frame_on(&local, &after, NULL, &after, 1);
        if (purr_abs_f(local.Observed.first.pose.spatial.x) < 0.02f) break;
    }
    PURR_CHECK(frames >= 9 && frames <= 11); // 180 ms
    PURR_CHECK(purr_abs_f(purr_dot_q(local.Observed.first.pose.rotation, purr_identity_q())) < 0.99999f); // Still turning
}

PURR_TEST(corrections_age_between_frames_without_changing_frame_time_or_randomness)
{
    start(); scalar(&before, 20); scalar(&after, 10);
    purr_local_frame_time(&local, .25f);
    purr_local_frame_time(&other_local, .25f);
    correct_on(&local, 1);
    purr_local_age_views(&local, .075f, 0.075f); // Ten becomes five before a fresh error arrives.
    purr_world_copy(&before, &after);
    scalar(&after, 6);
    correct_on(&local, 1); // Four more: nine, not a correction aged for the earlier interval.
    const uint64_t hash = purr_world_hash(&after);
    purr_local_age_views(&local, .075f, 0.075f); // Nine of ten, a half-life on: it slows no more than to half the speed ten began at.
    PURR_CHECK(local.purr_frame_seconds == .25f);
    PURR_CHECK(local.purr_dice.state == other_local.purr_dice.state);

    purr_local_frame_time(&local, .15f);
    purr_local_frame_time(&other_local, .15f);
    frame_on(&local, &after, NULL, &after, 1);
    frame_on(&other_local, &after, NULL, &after, 1);
    PURR_CHECK(near(local.Observed.first.pose.scalar, 6 + 10 * (0.5f - 0.34657359f * 0.15200309f))); // Frame time does not age it again.
    PURR_CHECK(local.Observed.seconds == .15f && other_local.Observed.seconds == .15f);
    PURR_CHECK(local.Observed.roll == other_local.Observed.roll);
    PURR_CHECK(local.purr_dice.state == other_local.purr_dice.state);
    PURR_CHECK(purr_world_hash(&after) == hash);
}

PURR_TEST(corrections_dirty_slot_page_skips_unchanged_and_catches_prev_and_snaps)
{
    // Unrelated entity churn in slot page 0 breaks whole-page slot sharing while BODY stays in its slot.
    start();
    purr_entity extra = purr_entity_create(&after.entities);
    purr_entity_destroy(&after.entities, extra);
    // Same values, dirty slot page, alpha < 1: no error recorded.
    correct_on(&local, 0.5f);
    PURR_CHECK(local.purr_corrections_Body.rows.count == 0);

    // Component pages rewritten to identical values in both worlds, dirty slot page: still no error.
    scalar(&previous, 5); scalar(&before, 10);
    scalar(&after_previous, 5); scalar(&after, 10);
    extra = purr_entity_create(&after.entities);
    purr_entity_destroy(&after.entities, extra);
    correct_on(&local, 0.5f);
    PURR_CHECK(local.purr_corrections_Body.rows.count == 0);

    // Difference only in after_previous (with alpha < 1) must still be caught on the dirty slot page.
    scalar(&after_previous, 1);
    correct_on(&local, 0.5f);
    PURR_REQUIRE(local.purr_corrections_Body.rows.count == 1);
    frame_on(&local, &after, &after_previous, &verified, 0.5f);
    PURR_CHECK(near(local.Observed.first.pose.scalar, 7.5f));

    // Snap mismatch between before and after clears existing correction even on dirty slot page.
    purr_entity_snap(&after.entities, BODY);
    correct_on(&local, 0.5f);
    PURR_CHECK(local.purr_corrections_Body.rows.count == 0);
}

PURR_TEST(corrections_all_still_archetype_skip_checks_marks_and_prev_snapshots)
{
    // Shared Body archetypes with dirty slot page and zero marks skip cleanly.
    start();
    scalar(&before, 10);
    purr_world_copy(&after, &before);
    scalar(&previous, 6);
    purr_world_copy(&after_previous, &previous);
    purr_entity extra = purr_entity_create(&after.entities);
    purr_entity_destroy(&after.entities, extra);
    PURR_CHECK(before.entities.correction_marks == 0u && after.entities.correction_marks == 0u);
    correct_on(&local, 0.5f);
    PURR_CHECK(local.purr_corrections_Body.rows.count == 0);

    // Snap on previous alone (while Body archetypes remain shared between previous/after_previous and before/after,
    // and rows.count == 0) must NOT be skipped: before won't blend from previous (10), after blends from 6 to 10 (8).
    purr_entity_snap(&previous.entities, BODY);
    PURR_CHECK(previous.entities.correction_marks != 0u);
    correct_on(&local, 0.5f);
    PURR_REQUIRE(local.purr_corrections_Body.rows.count == 1);
    frame_on(&local, &after, &after_previous, &verified, 0.5f);
    PURR_CHECK(near(local.Observed.first.pose.scalar, 10.0f));

    // Same after pack/unpack of the snapped previous world (rebuild_index must restore correction_marks).
    start();
    scalar(&before, 10);
    purr_world_copy(&after, &before);
    scalar(&previous, 6);
    purr_world_copy(&after_previous, &previous);
    purr_entity_snap(&previous.entities, BODY);
    const uint32_t psize = purr_world_pack(&previous, NULL, 0);
    uint8_t *pbytes = malloc(psize);
    PURR_REQUIRE(pbytes && purr_world_pack(&previous, pbytes, psize) == psize);
    purr_world unpacked_prev = {0};
    PURR_REQUIRE(purr_world_unpack(&unpacked_prev, pbytes, psize));
    PURR_CHECK(unpacked_prev.entities.correction_marks != 0u);
    // Keep after_previous sharing unpacked_prev's Body tables by copying unpacked_prev? No: unpacked_prev has its own
    // pages, and even if previous shares pages after copy, correction_marks stays set.
    purr_world_copy(&previous, &unpacked_prev);
    purr_world_copy(&after_previous, &unpacked_prev);
    purr_entity_set_snaps(&after_previous.entities, BODY, 0u);
    correct_on(&local, 0.5f);
    PURR_REQUIRE(local.purr_corrections_Body.rows.count == 1);
    free(pbytes);
    purr_world_free(&unpacked_prev);
}
