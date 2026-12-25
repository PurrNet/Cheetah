// Unity's Physics2D.IgnoreLayerCollision, SetLayerCollisionMask, GetIgnoreLayerCollision and GetLayerCollisionMask in
// simulated code that changes Physics 2D's Layer Collision Matrix, in a game written in C#
// (compiler/csharp/tests/identity-layers-live2d, whose lowered Purr this is), run with the Box2D package: the Phaser2D,
// on layer 8 at rest on the floor (Default), sets layers 8 and Default apart on its tenth tick and falls through the
// floor from that tick's step, and what it reads of the two layers is true from then on, either way round; the Masker2D,
// on layer 9, sets its row to meet all but Default on its tenth tick and every layer on its thirteenth, so it sinks for
// three ticks and is pushed back out, and Default's row loses and gets back layer 9's bit with it; a box on layer 10,
// whose pair with Default nothing changes, stays at rest. A layer out of 0 to 31 changes nothing. 50 ticks a second,
// gravity 10 meters a second each second down (the package's), so a body falling as through nothing gains 0.2 m/s a
// step; Box2D's four substeps a step move it 0.02 v - 0.0025 meters in a step that begins at velocity v.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

#define FIND(type)                                                                     \
    static purr_entity find_##type(void)                                               \
    {                                                                                  \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {                    \
            const purr_entity e = purr_entity_in_slot(&world.entities, i);             \
            if (purr_has_##type(&world, e)) return e;                                  \
        }                                                                              \
        return (purr_entity){0};                                                       \
    }
FIND(Phaser2D)
FIND(Masker2D)

// The box with no class: the dynamic body at x 0
static purr_entity find_bystander(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Box2D_Body(&world, e)) continue;
        const Box2D_Body b = purr_get_Box2D_Body(&world, e);
        if (b.type == Box2D_BodyType_Dynamic && fabsf(b.position.x) < 0.5f) return e;
    }
    return (purr_entity){0};
}

static void tick_to(int *tick, const int to)
{
    while (*tick < to) {
        purr_world_tick(&world);
        (*tick)++;
    }
}

static bool near1(const char *what, const int tick, const float v, const float want, const float within)
{
    if (fabsf(v - want) <= within) return true;
    printf("    %s at tick %d is %.7g, not %g\n", what, tick, (double)v, (double)want);
    return false;
}

static void say(const char *what, const int tick, const Box2D_Body b)
{
    printf("    %s at tick %d: at (%.5f, %.5f), going (%g, %g)\n", what, tick, (double)b.position.x, (double)b.position.y,
           (double)b.velocity.x, (double)b.velocity.y);
}

static int32_t row(const int layer)
{
    return *(const int32_t *)purr_list_at(world.UnityEngine_Physics2DStatics.layerRows, layer, sizeof(int32_t));
}

// At rest to the ninth tick (at 0.49988, within Box2D's slop of the floor), reading false of the two layers; on the
// tenth it reads true and parts from the floor in that tick's step; by the thirtieth, 21 steps on, it is going 4.2 m/s
// down and has fallen 0.02 * -0.2 * (0 + 1 + ... + 20) - 21 * 0.0025 = -0.8925 meters, to -0.3926, as through nothing,
// and still reads true. Parted a step later, it would go 4 m/s. Its call of a layer out of 0 to 31 on its twentieth
// changed no row
PURR_TEST(identity_layers_live2d_run_layers_apart_fall_through)
{
    purr_world_init(&world, 1.0f / 50.0f);
    int tick = 0;
    tick_to(&tick, 9);
    const purr_entity phaser = find_Phaser2D();
    PURR_REQUIRE(purr_has_Phaser2D(&world, phaser));
    Phaser2D f = purr_get_Phaser2D(&world, phaser);
    Box2D_Body b = purr_get_Box2D_Body(&world, phaser);
    say("the phaser", tick, b);
    PURR_CHECK(f.ticks == 9 && !f.apart && !f.apartBack);
    PURR_CHECK(b.position.y > 0.49f && b.position.y < 0.51f);
    tick_to(&tick, 10);
    f = purr_get_Phaser2D(&world, phaser);
    PURR_CHECK(f.ticks == 10 && f.apart && f.apartBack);
    tick_to(&tick, 19);
    int32_t before[32];
    for (int i = 0; i < 32; i++) before[i] = row(i);
    tick_to(&tick, 30);
    for (int i = 0; i < 32; i++) PURR_CHECK(row(i) == before[i]);
    f = purr_get_Phaser2D(&world, phaser);
    b = purr_get_Box2D_Body(&world, phaser);
    say("the phaser", tick, b);
    PURR_CHECK(f.apart && f.apartBack);
    PURR_CHECK(near1("the phaser's velocity", tick, b.velocity.y, -4.2f, 1e-3f));
    PURR_CHECK(near1("the phaser's height", tick, b.position.y, -0.3926f, 1e-3f));
    purr_world_free(&world);
}

// Its row set to all but Default on its tenth tick, it sinks from that tick's step: 0.6 m/s down by the twelfth, three
// steps on, and 0.0195 meters lower, at 0.4804; its row set to every layer on its thirteenth, while it is in the floor,
// it is pushed back out and rests on the floor again by the sixtieth. What it reads of the rows: every layer to the
// ninth; its own without Default's bit and Default's without its bit (and without layer 8's, which the Phaser2D set
// apart) from the eleventh to the twelfth; its own every layer again from the thirteenth, and Default's with its bit
PURR_TEST(identity_layers_live2d_run_a_row_set_and_back)
{
    purr_world_init(&world, 1.0f / 50.0f);
    int tick = 0;
    tick_to(&tick, 9);
    const purr_entity masker = find_Masker2D();
    PURR_REQUIRE(purr_has_Masker2D(&world, masker));
    Masker2D m = purr_get_Masker2D(&world, masker);
    PURR_CHECK(m.defaultRow == -1 && m.row == -1);
    tick_to(&tick, 12);
    m = purr_get_Masker2D(&world, masker);
    printf("    the rows at tick %d: Default's %08X, layer 9's %08X\n", tick, (unsigned)m.defaultRow, (unsigned)m.row);
    PURR_CHECK(m.defaultRow == (int32_t)0xFFFFFCFF && m.row == (int32_t)0xFFFFFFFE);
    Box2D_Body b = purr_get_Box2D_Body(&world, masker);
    say("the masker", tick, b);
    PURR_CHECK(near1("the masker's velocity", tick, b.velocity.y, -0.6f, 1e-3f));
    PURR_CHECK(near1("the masker's height", tick, b.position.y, 0.4804f, 1e-3f));
    tick_to(&tick, 13);
    m = purr_get_Masker2D(&world, masker);
    PURR_CHECK(m.defaultRow == (int32_t)0xFFFFFEFF && m.row == -1);
    tick_to(&tick, 60);
    b = purr_get_Box2D_Body(&world, masker);
    say("the masker", tick, b);
    PURR_CHECK(b.position.y > 0.48f && b.position.y < 0.52f && fabsf(b.velocity.y) < 0.05f);
    purr_world_free(&world);
}

// Moved to layer 11 on its fortieth tick (`gameObject.layer`): its filter's category is that layer's bit, and it meets
// every layer and is `layered`, so the match's rows say what it meets, as before
PURR_TEST(identity_layers_live2d_run_a_layer_set_stays_layered)
{
    purr_world_init(&world, 1.0f / 50.0f);
    int tick = 0;
    tick_to(&tick, 39);
    const purr_entity phaser = find_Phaser2D();
    PURR_REQUIRE(purr_has_Phaser2D(&world, phaser));
    Box2D_CollisionFilter f = purr_get_Box2D_CollisionFilter(&world, phaser);
    PURR_CHECK(f.category == INT64_C(1) << 8 && f.mask == INT64_C(0x1FFFFFFFF) && f.layered);
    tick_to(&tick, 41);
    f = purr_get_Box2D_CollisionFilter(&world, phaser);
    printf("    the phaser's filter at tick %d: category %llx, mask %llx, %s\n", tick, (unsigned long long)f.category,
           (unsigned long long)f.mask, f.layered ? "layered" : "not layered");
    PURR_CHECK(f.category == INT64_C(1) << 11 && f.mask == INT64_C(0x1FFFFFFFF) && f.layered);
    purr_world_free(&world);
}

// On layer 10, whose pair with Default nothing changes while Default's row does (ticks 10 and 13): at rest on the floor
// to the sixtieth tick
PURR_TEST(identity_layers_live2d_run_a_bystander_stays)
{
    purr_world_init(&world, 1.0f / 50.0f);
    int tick = 0;
    tick_to(&tick, 1);
    const purr_entity bystander = find_bystander();
    PURR_REQUIRE(purr_has_Box2D_Body(&world, bystander));
    tick_to(&tick, 60);
    const Box2D_Body b = purr_get_Box2D_Body(&world, bystander);
    say("the bystander", tick, b);
    PURR_CHECK(b.position.y > 0.49f && b.position.y < 0.51f && fabsf(b.velocity.y) < 0.01f);
    purr_world_free(&world);
}

FIND(Vaulter2D)

// A speed set by a method of the game's ordered after another alone (Vaulter2D's Jump, after its Look), which asks the
// physics, is in its own tick's step in a game that changes the matrix: thrown up at 2 m/s on its fifth tick, the step
// of that tick takes it up 0.02 * 2 - 0.0025 = 0.0375 meters, and it leaves the tick going 1.8 m/s. Until 2026-12-18
// the lowering dropped the method's place before the step for its [After], and wrote the glue's LayerRows2D (inside the
// stage, writing Physics) below the game's systems, which ordered Jump before it, after Box2D's Enter: Leave wrote over
// the speed, and the box never rose. With the glue above alone, Jump ran after the step and the box rose a tick late
PURR_TEST(identity_layers_live2d_run_an_ordered_push_is_in_its_ticks_step)
{
    purr_world_init(&world, 1.0f / 50.0f);
    int tick = 0;
    tick_to(&tick, 4);
    const purr_entity vaulter = find_Vaulter2D();
    PURR_REQUIRE(purr_has_Vaulter2D(&world, vaulter));
    Box2D_Body b = purr_get_Box2D_Body(&world, vaulter);
    const float before = b.position.y;
    tick_to(&tick, 5);
    const Vaulter2D v = purr_get_Vaulter2D(&world, vaulter);
    PURR_CHECK(v.ticks == 5 && v.grounded);
    b = purr_get_Box2D_Body(&world, vaulter);
    say("the vaulter", tick, b);
    PURR_CHECK(near1("the vaulter's velocity", tick, b.velocity.y, 1.8f, 1e-3f));
    PURR_CHECK(near1("the vaulter's rise", tick, b.position.y - before, 0.0375f, 1e-3f));
    purr_world_free(&world);
}
