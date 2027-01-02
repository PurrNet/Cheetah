// A spinning body whose weight is off its place (lopsided.purr). A body's velocity is its center of mass's, and Box3D finds
// that center as it's given the shapes, one after another, in the first step. Upstream gives a body that spins another speed
// for each, so that until 2027-01-02 one made with a speed went another way than code said. Nothing changes it here, when a
// body is made or later, as in Unity 6000.0.85f2 (PhysX) and Godot 4.7.2 (Jolt): see box3d/CHANGES.md. And code asks where
// the center is in the tick a body is made in (Rigidbody.centerOfMass in Start), which Box3D doesn't know yet: the package
// does, by the same numbers.

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lopsided.h"
#include "purr_test.h"

// bridge.c
void b3t_check(bool on, bool whenever);
void b3t_forget(void);
void b3t_keep(bool on);

enum { KINDS = 11, MANY = 10, TICKS = 62 };
static const char *const kinds[KINDS] = {"a box", "a sphere", "a capsule", "a hull", "a box and a sphere", "a box and a part's", "a scaled box",
                                         "a box with a mass", "a box with a center", "a box and what weighs nothing", "many"};

static void start(purr_world *w)
{
    b3t_check(true, true);
    b3t_forget();
    b3t_keep(true);
    purr_world_init(w, 1.0f / 60.0f);
}

static purr_entity made(const purr_world *w, const uint32_t i)
{
    return *(const purr_entity *)purr_list_at(w->Lopsided.made, (int32_t)i, sizeof(purr_entity));
}

static bool goes(const char *what, const int tick, const purr_float3 v, const float x, const float y, const float z)
{
    if (v.x == x && v.y == y && v.z == z) return true;
    printf("    %s at tick %d goes (%.7g, %.7g, %.7g), not (%g, %g, %g)\n", what, tick, (double)v.x, (double)v.y, (double)v.z, (double)x, (double)y, (double)z);
    return false;
}

// Each goes as fast as it was told from its first step on, whether its speed came with it or code set it as it was made, and
// whatever becomes of its shapes, and off and on again
PURR_TEST(box3d_a_lopsided_body_goes_as_it_was_told)
{
    purr_world w = {0};
    start(&w);
    for (int tick = 1; tick <= TICKS; tick++) {
        purr_world_tick(&w);
        for (uint32_t i = 0; i < (uint32_t)purr_list_count(w.Lopsided.made); i++) {
            const Box3D_Body b = purr_get_Box3D_Body(&w, made(&w, i));
            if (purr_get_Grows(&w, made(&w, i)).age == 0) continue;
            PURR_CHECK(i < KINDS ? goes(kinds[i], tick, b.velocity, 3, 1, 2) : goes(kinds[i - KINDS], tick, b.velocity, -2, 5, 1));
        }
    }
    PURR_CHECK(purr_list_count(w.Lopsided.made) == 2 * KINDS);
    purr_world_free(&w);
}

// Where its center is as it's made, and what it weighs, is what Box3D has after the step: to the bit, but for the one of many
// shapes, which Box3D sums in another order
PURR_TEST(box3d_a_center_is_known_as_its_body_is_made)
{
    purr_world w = {0};
    start(&w);
    for (int tick = 1; tick <= 33; tick++) purr_world_tick(&w);
    for (uint32_t i = 0; i < 2 * KINDS; i++) {
        const Grows g = purr_get_Grows(&w, made(&w, i));
        const float within = i % KINDS == MANY ? 1e-6f : 0;
        if (i < KINDS) {
            printf("    %s: (%.9g, %.9g, %.9g) of %.9g, then (%.9g, %.9g, %.9g) of %.9g\n", kinds[i], (double)g.first.x, (double)g.first.y,
                   (double)g.first.z, (double)g.firstMass, (double)g.then.x, (double)g.then.y, (double)g.then.z, (double)g.thenMass);
        }
        PURR_CHECK(fabsf(g.first.x - g.then.x) <= within && fabsf(g.first.y - g.then.y) <= within && fabsf(g.first.z - g.then.z) <= within);
        PURR_CHECK(fabsf(g.firstMass - g.thenMass) <= within * g.thenMass);
        PURR_CHECK(g.first.x != 0 || g.first.y != 0);
        const float x = (float)(i % KINDS) * 20 + cosf(0.5f) * g.first.x + sinf(0.5f) * g.first.z;
        const float z = (float)(i / KINDS) * 40 - sinf(0.5f) * g.first.x + cosf(0.5f) * g.first.z;
        PURR_CHECK(fabsf(g.placed.x - x) < 2e-4f && fabsf(g.placed.y - g.first.y) < 2e-4f && fabsf(g.placed.z - z) < 2e-4f);
    }
    purr_world_free(&w);
}

// The same on every machine: one that joins after any tick, with none of C's, one that's rolled back to it, and one that
// loads a save of it, come to the same world tick by tick. Around the tick the bodies are made in above all
PURR_TEST(box3d_lopsided_bodies_join_and_roll_back)
{
    static uint64_t went[TICKS + 1];
    static purr_world saved[TICKS + 1];
    purr_world w = {0};
    start(&w);
    for (int i = 0; i <= TICKS; i++) {
        if (i) purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
        purr_world_copy(&saved[i], &w);
    }
    int different = 0;
    for (int from = 0; from < TICKS; from++) {
        for (int way = 0; way < 3; way++) { // 0: rolled back; 1: joined; 2: joined, with C's world made every tick
            purr_world b = {0};
            if (way == 0) {
                purr_world_copy(&b, &saved[from]);
            } else {
                const uint32_t size = purr_world_pack(&saved[from], NULL, 0);
                uint8_t *bytes = malloc(size);
                PURR_REQUIRE(bytes && purr_world_pack(&saved[from], bytes, size) == size);
                b3t_forget();
                PURR_REQUIRE(purr_world_unpack(&b, bytes, size));
                free(bytes);
            }
            const int until = from + 8 < TICKS ? from + 8 : TICKS;
            for (int i = from + 1; i <= until; i++) {
                if (way == 2) b3t_forget();
                purr_world_tick(&b);
                if (purr_world_hash(&b) == went[i]) continue;
                if (!different++) printf("    from tick %d, way %d: tick %d came out different\n", from, way, i);
                break;
            }
            purr_world_free(&b);
        }
    }
    PURR_CHECK(different == 0);
    for (int i = 0; i <= TICKS; i++) purr_world_free(&saved[i]);
    purr_world_free(&w);
}
