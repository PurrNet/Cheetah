#include <math.h>
#include <stdio.h>
#include <string.h>

#include "between.h"
#include "purr/pack.h"
#include "purr_test.h"

// A frame between two ticks (between.purr): a bone is as far from the earlier tick's pose to the later's as the frame is,
// and nothing is mixed of what was cut.

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

enum { RIGHT, UP, RIGHT_AGAIN, NOTHING, UP_OVER };

static purr_world before, now;
static purr_local local;
static purr_views views;

static void start(void)
{
    static bool loaded;
    if (!loaded) loaded = purr_assets_load(purr_game_pack, purr_game_pack_size);
    purr_world_init(&now, 1.0f / 16.0f);
    purr_local_init(&local);
    purr_world_tick(&now);
    purr_world_copy(&before, &now);
}

static void stop(void)
{
    purr_local_free(&local);
    purr_world_free(&before);
    purr_world_free(&now);
}

static void tick(void)
{
    purr_world_free(&before);
    purr_world_copy(&before, &now);
    purr_world_tick(&now);
}

static void play(const int state, const int layer, const float at)
{
    now.Asked.play = state;
    now.Asked.layer = layer;
    now.Asked.at = at;
}

static bool same(const char *what, const float alpha, const purr_float3 v, const purr_float3 wanted)
{
    if (fabsf(v.x - wanted.x) < 1e-3f && fabsf(v.y - wanted.y) < 1e-3f && fabsf(v.z - wanted.z) < 1e-3f) return true;
    printf("    at %g: %s (%g %g %g), wanted (%g %g %g)\n", (double)alpha, what, (double)v.x, (double)v.y, (double)v.z, (double)wanted.x,
           (double)wanted.y, (double)wanted.z);
    return false;
}

static bool frame(const float alpha, const purr_float3 a, const purr_float3 b)
{
    purr_frame(&now, &before, alpha, NULL, NULL, 1.0f, &local, &views);
    const bool first = same("the first bone", alpha, local.Screen.a, a);
    return same("the second bone", alpha, local.Screen.b, b) && first;
}

#define AT(...) ((purr_float3){__VA_ARGS__})

PURR_TEST(a_frame_is_between_the_last_two_poses)
{
    start();
    for (int i = 1; i < 12; i++) {
        tick();
        for (int k = 0; k <= 4; k++) {
            const float at = (float)i + (float)k / 4.0f;
            PURR_CHECK(frame((float)k / 4.0f, AT(at, 0, 0), AT(at, 0, 0)));
            PURR_CHECK(same("the match's own", at, local.Screen.match, AT((float)i + 1, 0, 0)));
        }
    }
    stop();
}

PURR_TEST(a_cut_isnt_mixed)
{
    start();
    for (int i = 0; i < 4; i++) tick();
    PURR_CHECK(frame(0.5f, AT(4.5f, 0, 0), AT(4.5f, 0, 0)));
    play(UP, 0, 0);
    tick();
    // Its start for that tick, from which it goes on
    PURR_CHECK(frame(0.0f, AT(0, 100, 0), AT(0, 100, 0)));
    PURR_CHECK(frame(0.5f, AT(0, 100, 0), AT(0, 100, 0)));
    tick();
    PURR_CHECK(frame(0.5f, AT(0, 100.5f, 0), AT(0, 100.5f, 0)));
    // The same state from another time
    play(UP, 0, 0.5f);
    tick();
    PURR_CHECK(frame(0.25f, AT(0, 108, 0), AT(0, 108, 0)));
    play(RIGHT, 0, 0);
    tick();
    now.Asked.cut = true; // A transition that takes no time
    tick();
    PURR_CHECK(frame(0.5f, AT(0, 100, 0), AT(0, 100, 0)));
    tick();
    PURR_CHECK(frame(0.5f, AT(0, 100.5f, 0), AT(0, 100.5f, 0)));
    stop();
}

PURR_TEST(a_cut_of_a_layer_is_that_layers_alone)
{
    start();
    for (int i = 0; i < 4; i++) tick();
    play(UP_OVER, 1, 0);
    tick();
    PURR_CHECK(frame(0.5f, AT(5.5f, 0, 0), AT(0, 100, 0)));
    tick();
    PURR_CHECK(frame(0.25f, AT(6.25f, 0, 0), AT(0, 100.25f, 0)));
    stop();
}

PURR_TEST(a_blend_is_as_far_on_as_the_frame)
{
    start();
    for (int i = 0; i < 3; i++) tick();
    now.Asked.fade = true;
    tick();
    purr_float3 poses[3];
    for (int i = 0; i < 6; i++) {
        purr_frame(&now, &before, 0.0f, NULL, NULL, 1.0f, &local, &views);
        poses[0] = local.Screen.a;
        PURR_CHECK(i == 0 || same("where the last tick's frames ended", 0, poses[0], poses[2]));
        purr_frame(&now, &before, 0.5f, NULL, NULL, 1.0f, &local, &views);
        poses[1] = local.Screen.a;
        purr_frame(&now, &before, 1.0f, NULL, NULL, 1.0f, &local, &views);
        poses[2] = local.Screen.a;
        PURR_CHECK(same("half way", 0.5f, poses[1], AT((poses[0].x + poses[2].x) / 2, 0, 0)));
        tick();
    }
    stop();
}

PURR_TEST(one_that_no_camera_sees_is_as_the_tick_has_it)
{
    start();
    for (int i = 0; i < 4; i++) tick();
    local.Screen.unseen = true;
    PURR_CHECK(frame(0.25f, AT(5, 0, 0), AT(5, 0, 0)));
    PURR_CHECK(frame(0.75f, AT(5, 0, 0), AT(5, 0, 0)));
    local.Screen.unseen = false;
    PURR_CHECK(frame(0.75f, AT(4.75f, 0, 0), AT(4.75f, 0, 0)));
    stop();
}

PURR_TEST(a_teleport_is_as_the_tick_has_it)
{
    start();
    for (int i = 0; i < 4; i++) tick();
    now.Asked.snap = true;
    tick();
    PURR_CHECK(frame(0.5f, AT(6, 0, 0), AT(6, 0, 0)));
    tick();
    PURR_CHECK(frame(0.5f, AT(6.5f, 0, 0), AT(6.5f, 0, 0)));
    stop();
}

PURR_TEST(a_bone_code_moved_goes_on_between_ticks)
{
    start();
    now.Asked.sets = true;
    for (int i = 0; i < 4; i++) {
        now.Asked.set = (float)(i * 10);
        tick();
        if (i) PURR_CHECK(frame(0.5f, AT((float)i + 1.5f, 0, 0), AT(0, 0, (float)(i * 10) - (i == 1 ? 0 : 5))));
    }
    stop();
}

// Frames that come slower than ticks: every one is between the last two, whatever of those was shown. Only where a blend
// ended in between, or began while code moves bones too, it's straight from what was shown to what the last tick has
PURR_TEST(frames_slower_than_ticks_move_as_evenly)
{
    for (int run = 0; run < 4; run++) {
        const int skips = 2 + run / 2;
        start();
        now.Asked.sets = run % 2 == 0;
        for (int i = 0; i < 24; i++) {
            now.Asked.set = (float)(i * 10);
            if (i == 7 + run % 2) now.Asked.fade = true; // To the same clip from its start, in four ticks
            tick();
            if (i % skips) continue;
            const float at = (float)(i % 4) / 4.0f;
            purr_frame(&now, &before, at, NULL, NULL, 1.0f, &local, &views);
            const purr_float3 a = local.Screen.a, b = local.Screen.b;
            static purr_local other; // ...as one that has both ticks' frames shows it
            purr_local_init(&other);
            purr_frame(&before, NULL, 1.0f, NULL, NULL, 1.0f, &other, &views);
            purr_frame(&now, &before, at, NULL, NULL, 1.0f, &other, &views);
            const bool turned = i >= 7 && i <= 13 && fabsf(a.x - other.Screen.a.x) < 1.6f;
            PURR_CHECK(i < skips || turned || same("the clips' bone", at, a, other.Screen.a));
            PURR_CHECK(i < skips || !now.Asked.sets || same("the bone code moves", at, b, other.Screen.b));
            purr_local_free(&other);
        }
        stop();
    }
}

// A rollback has both ticks played again: the frame is between those, and nothing of what was shown before is in it
PURR_TEST(a_rollback_shows_what_was_played_again)
{
    start();
    for (int i = 0; i < 3; i++) tick();
    static purr_world was;
    purr_world_copy(&was, &now);
    tick();
    PURR_CHECK(frame(0.5f, AT(4.5f, 0, 0), AT(4.5f, 0, 0)));
    purr_world_free(&now);
    purr_world_copy(&now, &was);
    play(UP, 0, 0.25f);
    tick();
    PURR_CHECK(frame(0.5f, AT(0, 104, 0), AT(0, 104, 0)));
    tick();
    PURR_CHECK(frame(0.5f, AT(0, 104.5f, 0), AT(0, 104.5f, 0)));
    // ...and back
    purr_world_free(&now);
    purr_world_copy(&now, &was);
    tick();
    tick();
    PURR_CHECK(frame(0.25f, AT(5.25f, 0, 0), AT(5.25f, 0, 0)));
    purr_world_free(&was);
    stop();
}

static bool told(const int i, const int hash, const float time, const float weight)
{
    if (i >= purr_list_count(local.Screen.clips)) return false;
    const Animator_ShownClip c = *(const Animator_ShownClip *)purr_list_at(local.Screen.clips, i, sizeof c);
    if (c.hash == hash && fabsf(c.time * 16 - time) < 1e-3f && fabsf(c.weight - weight) < 1e-3f) return true;
    printf("    clip %d at tick %g by %g, wanted %d at %g by %g\n", c.hash, (double)c.time * 16, (double)c.weight, hash, (double)time, (double)weight);
    return false;
}

static bool shares(const int i, const float share)
{
    const float is = ((const Animator_ShownClip *)purr_list_at(local.Screen.clips, i, sizeof(Animator_ShownClip)))->share;
    if (fabsf(is - share) < 1e-3f) return true;
    printf("    clip %d is %g of its layer, not %g\n", i, (double)is, (double)share);
    return false;
}

// A layer that comes in or goes by its weight does so alone: its clips are as much of it as they were
PURR_TEST(a_layers_weight_is_told_beside_its_clips)
{
    start();
    now.Asked.shares = true;
    play(1, 1, 0); // (a state of the other controller's)
    tick();
    tick();
    PURR_CHECK(frame(1, AT(3, 0, 0), AT(3, 0, 0)) && purr_list_count(local.Screen.clips) == 1 && told(0, 1, 3, 1) && shares(0, 1));
    now.Asked.weight = 0.5f;
    tick();
    purr_frame(&now, &before, 0.5f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(purr_list_count(local.Screen.clips) == 3 && told(1, 0, 0, 0.25f) && shares(0, 1) && shares(2, 1));
    now.Asked.weight = 1;
    tick();
    purr_frame(&now, &before, 0.5f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(purr_list_count(local.Screen.clips) == 3 && told(1, 0, 0, 0.75f) && shares(2, 1));
    play(2, 1, 0); // A cut in it, and then out with it
    tick();
    purr_frame(&now, &before, 0.5f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(purr_list_count(local.Screen.clips) == 3 && told(1, 0, 0, 1) && told(2, 1, 0, 1) && shares(2, 1));
    now.Asked.weight = 0;
    tick();
    purr_frame(&now, &before, 0.25f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(purr_list_count(local.Screen.clips) == 3 && told(1, 0, 0, 0.75f) && shares(2, 1));
    tick();
    purr_frame(&now, &before, 0.5f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(purr_list_count(local.Screen.clips) == 1 && shares(0, 1));
    stop();
}

PURR_TEST(the_clips_told_are_between_ticks_too)
{
    start();
    for (int i = 0; i < 4; i++) tick();
    PURR_CHECK(frame(0.5f, AT(4.5f, 0, 0), AT(4.5f, 0, 0)) && purr_list_count(local.Screen.clips) == 1 && told(0, 1, 4.5f, 1));
    play(UP, 0, 0);
    tick();
    PURR_CHECK(frame(0.5f, AT(0, 100, 0), AT(0, 100, 0)) && purr_list_count(local.Screen.clips) == 1 && told(0, 2, 0, 1));
    play(RIGHT, 0, 0);
    tick();
    now.Asked.fade = true; // To the same clip, from its start, in four ticks
    tick();
    tick();
    purr_frame(&now, &before, 0.5f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(purr_list_count(local.Screen.clips) == 2 && told(0, 1, 1.5f, 0.875f) && told(1, 1, 0.5f, 0.125f));
    tick();
    purr_frame(&now, &before, 0.5f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(purr_list_count(local.Screen.clips) == 2 && told(0, 1, 2.5f, 0.625f) && told(1, 1, 1.5f, 0.375f));
    stop();
}
