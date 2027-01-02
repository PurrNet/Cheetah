// A spinning body whose weight is off its place (lopsided.purr). A body's velocity is its center of mass's, and Box2D finds
// that center as it's given the shapes, one after another, in the first step, and gives a body that spins another speed for
// each: until 2027-01-02 one made with a speed went another way than code said. Unity's bodies have their colliders
// before code sets their speed, and so they're here: as fast as code said, in the tick it's made in. And code asks where the
// center is in that tick (Rigidbody2D.centerOfMass in Start), which Box2D doesn't know yet: the package does, by the same
// numbers.
//
// What happens to a body later changes its speed as in Unity 6000.0.85f2, or never, as in Godot 4.7.2 (Physics.keepsSpeed).

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lopsided.h"
#include "purr_test.h"

// bridge.c
void b2t_check(bool on, bool whenever);
void b2t_forget(void);
void b2t_keep(bool on);

enum { KINDS = 11, PIECES = 9, MANY = 10, TICKS = 62 };
static const char *const kinds[KINDS] = {"a box", "a circle", "a capsule", "a polygon", "a box and a circle", "a box and a part's", "a scaled circle",
                                         "a box with a Weight", "a box and what weighs nothing", "pieces", "many"};

static void start(purr_world *w, const bool keeps)
{
    b2t_check(true, true);
    b2t_forget();
    b2t_keep(true);
    purr_world_init(w, 1.0f / 60.0f);
    w->Box2D_Physics.keepsSpeed = keeps;
}

static purr_entity made(const purr_world *w, const uint32_t i)
{
    return *(const purr_entity *)purr_list_at(w->Lopsided.made, (int32_t)i, sizeof(purr_entity));
}

static Box2D_Body body(const purr_world *w, const uint32_t i)
{
    return purr_get_Box2D_Body(w, made(w, i));
}

static Grows grows(const purr_world *w, const uint32_t i)
{
    return purr_get_Grows(w, made(w, i));
}

static bool goes(const char *what, const int tick, const Box2D_Body b, const float x, const float y, const float within)
{
    if (fabsf(b.velocity.x - x) <= within && fabsf(b.velocity.y - y) <= within) return true;
    printf("    %s at tick %d goes (%.7g, %.7g), not (%.7g, %.7g)\n", what, tick, (double)b.velocity.x, (double)b.velocity.y, (double)x, (double)y);
    return false;
}

// Each goes as fast as it was told from its first step on, whether its speed came with it or code set it as it was made
PURR_TEST(box2d_a_lopsided_body_goes_as_it_was_told)
{
    for (int keeps = 0; keeps < 2; keeps++) {
        purr_world w = {0};
        start(&w, keeps);
        for (int tick = 1; tick <= 38; tick++) {
            purr_world_tick(&w);
            for (uint32_t i = 0; i < (uint32_t)purr_list_count(w.Lopsided.made); i++) {
                const int age = grows(&w, i).age;
                if (age < 1 || age > 9) continue;
                PURR_CHECK(goes(kinds[i % KINDS], tick, body(&w, i), i < KINDS ? 3.0f : -2.0f, i < KINDS ? 1.0f : 5.0f, 0));
                PURR_CHECK(body(&w, i).spin == (i < KINDS ? 4.0f : -3.0f));
            }
        }
        PURR_CHECK((uint32_t)purr_list_count(w.Lopsided.made) == 2 * KINDS);
        purr_world_free(&w);
    }
}

// Where its center is as it's made is where Box2D has it after the step: to the bit, but for those of more than two shapes,
// which Box2D sums in another order
PURR_TEST(box2d_a_center_is_known_as_its_body_is_made)
{
    purr_world w = {0};
    start(&w, false);
    for (int tick = 1; tick <= 33; tick++) purr_world_tick(&w);
    for (uint32_t i = 0; i < 2 * KINDS; i++) {
        const Grows g = grows(&w, i);
        const float within = i % KINDS >= PIECES ? 1e-6f : 0;
        if (i < KINDS) printf("    %s: (%.9g, %.9g), then (%.9g, %.9g)\n", kinds[i], (double)g.first.x, (double)g.first.y, (double)g.then.x, (double)g.then.y);
        PURR_CHECK(fabsf(g.first.x - g.then.x) <= within && fabsf(g.first.y - g.then.y) <= within);
        PURR_CHECK(g.first.x != 0 || g.first.y != 0);
        const float x = (float)(i % KINDS) * 20 + cosf(0.5f) * g.first.x - sinf(0.5f) * g.first.y;
        const float y = (float)(i / KINDS) * 40 + sinf(0.5f) * g.first.x + cosf(0.5f) * g.first.y;
        PURR_CHECK(fabsf(g.placed.x - x) < 2e-4f && fabsf(g.placed.y - y) < 2e-4f);
    }
    PURR_CHECK(w.Lopsided.stillCenter.x == 0 && w.Lopsided.stillCenter.y == 0);
    purr_world_free(&w);
}

// A box that's wider moves the center: as in Unity the body then goes as fast as the point its center is at now did, and back
// as it's the size it was. One that's off comes back still. Where bodies keep their speed (Godot's) nothing of it changes it
PURR_TEST(box2d_a_speed_as_shapes_change_and_as_its_body_is_off)
{
    for (int keeps = 0; keeps < 2; keeps++) {
        purr_world w = {0};
        start(&w, keeps);
        int moved = 0;
        for (int tick = 1; tick <= 30; tick++) {
            Box2D_Body before[KINDS];
            for (uint32_t i = 0; i < KINDS; i++) before[i] = body(&w, i);
            purr_world_tick(&w);
            for (uint32_t i = 0; i < KINDS; i++) {
                const Box2D_Body b = body(&w, i);
                if (keeps) {
                    PURR_CHECK(goes(kinds[i], tick, b, 3, 1, 0) && b.spin == 4);
                    continue;
                }
                if (tick == 10 || tick == 15) {
                    const bool same = fabsf(b.velocity.x - before[i].velocity.x) < 1e-5f && fabsf(b.velocity.y - before[i].velocity.y) < 1e-5f;
                    if (!same) moved++;
                    // Alone, a box that's wider about the same middle has its center where it was
                    PURR_CHECK(same == (i != 4 && i != 5 && i != MANY));
                } else if (tick < 10) {
                    PURR_CHECK(goes(kinds[i], tick, b, 3, 1, 0));
                }
                if (tick > 15 && tick < 20) PURR_CHECK(goes(kinds[i], tick, b, 3, 1, 0.5f));
                if (tick >= 21) PURR_CHECK(b.velocity.x == 0 && b.velocity.y == 0 && b.spin == 0);
            }
        }
        printf("    %s: %d speeds changed as a box grew and shrank\n", keeps ? "kept" : "as Unity's", moved);
        PURR_CHECK(moved == (keeps ? 0 : 6));
        purr_world_free(&w);
    }
}

// The same on every machine: one that joins after any tick, with none of C's, one that's rolled back to it, and one that
// loads a save of it, come to the same world tick by tick. Around the tick the bodies are made in above all
PURR_TEST(box2d_lopsided_bodies_join_and_roll_back)
{
    for (int keeps = 0; keeps < 2; keeps++) {
        static uint64_t went[TICKS + 1];
        static purr_world saved[TICKS + 1];
        purr_world w = {0};
        start(&w, keeps);
        for (int i = 0; i <= TICKS; i++) {
            if (i) purr_world_tick(&w);
            went[i] = purr_world_hash(&w);
            saved[i] = (purr_world){0};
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
                    b2t_forget();
                    PURR_REQUIRE(purr_world_unpack(&b, bytes, size));
                    free(bytes);
                }
                const int until = from + 8 < TICKS ? from + 8 : TICKS;
                for (int i = from + 1; i <= until; i++) {
                    if (way == 2) b2t_forget();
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
}
