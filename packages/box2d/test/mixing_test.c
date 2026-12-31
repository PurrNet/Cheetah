// The friction and the bounce of two shapes that touch are what their Mixing says (mixing.purr): every way of one against every way
// of the other, on a floor that is a box and on one that is a chain. Told as a match runs, it holds for what rests there asleep.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "mixing.h"
#include "purr_test.h"

// bridge.c
void b2t_forget(void);
void b2t_keep(bool on);
int32_t b2t_body_mixing(int64_t body, uint32_t *out, int32_t room);

enum { RATE = 50 };
enum { USUAL, AVERAGE, MEAN, MULTIPLY, MINIMUM, MAXIMUM, OWN, TAKEN };
static const char *const names[] = {"Usual", "Average", "Mean", "Multiply", "Minimum", "Maximum", "Own", "Taken"};

// What two come to, `a` by `way` and `b` by `other`, whichever of the two is the later
static float come_to(const int way, const int other, const float a, const float b, const bool bounce)
{
    // The usual way ranks as the one it is
    const int of = way == USUAL ? (bounce ? MAXIMUM : MEAN) : way, on = other == USUAL ? (bounce ? MAXIMUM : MEAN) : other;
    if (on > of) return come_to(other, way, b, a, bounce);
    switch (of) {
    case MEAN: return sqrtf(a * b);
    case AVERAGE: return (a + b) / 2;
    case MINIMUM: return fminf(a, b);
    case MULTIPLY: return a * b;
    case MAXIMUM: return fmaxf(a, b);
    case OWN: return other == OWN ? fmaxf(a, b) : a;
    default: return other == TAKEN ? 0 : fmaxf(0, b - a);
    }
}

PURR_TEST(box2d_two_shapes_mix_as_they_say)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / RATE);
    int slabs = 0, balls = 0;
    for (int tick = 0; tick < 2 * RATE; tick++) {
        purr_world_tick(&w);
        if (tick != RATE / 2 - 1) continue;
        for (uint32_t i = 0; i < w.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&w.entities, i);
            if (!purr_has_Slab(&w, e)) continue;
            slabs++;
            const Slab slab = purr_get_Slab(&w, e);
            const float speed = purr_get_Box2D_Body(&w, e).velocity.x, friction = come_to(slab.floor, slab.own, 0.9f, 0.3f, false);
            const float want = fmaxf(0, 8 - friction * 10 * 0.5f);
            if (fabsf(speed - want) < 0.075f) continue; // Half of what's between the closest two
            printf("    a floor of %s and a slab of %s, on a %s: it goes at %g, not %g\n", names[slab.floor], names[slab.own], slab.chain ? "chain" : "box",
                   (double)speed, (double)want);
            PURR_CHECK(false);
        }
    }
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (!purr_has_Ball(&w, e)) continue;
        balls++;
        const Ball ball = purr_get_Ball(&w, e);
        const float want = come_to(ball.floor, ball.own, 0.8f, 0.3f, true), got = ball.rose / ball.fell;
        PURR_CHECK(ball.fell > 5);
        if (fabsf(got - want) < 0.03f) continue;
        printf("    a floor of %s and a ball of %s: it bounces %g, not %g\n", names[ball.floor], names[ball.own], (double)got, (double)want);
        PURR_CHECK(false);
    }
    PURR_CHECK(slabs == 2 * 64 && balls == slabs);
    purr_world_free(&w);
}

static purr_entity resting(const purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Resting(w, e)) return e;
    }
    PURR_CHECK(false);
    return (purr_entity){0};
}

static uint32_t mixes(const purr_world *w)
{
    uint32_t by[4] = {0};
    PURR_CHECK(b2t_body_mixing(purr_get_Box2D_Body(w, resting(w)).id, by, 4) == 1);
    return by[0];
}

PURR_TEST(box2d_how_shapes_mix_changes_as_the_match_runs)
{
    static purr_world w;
    static uint64_t went[560];
    static purr_world kept[2];
    for (int run = 0; run < 3; run++) { // Again with nothing kept between ticks, and with every tick's world made from its image
        b2t_keep(run != 1);
        purr_world_init(&w, 1.0f / RATE);
        float at = 0;
        for (int tick = 0; tick < 560; tick++) {
            if (run == 2) b2t_forget();
            purr_world_tick(&w);
            if (run == 0) went[tick] = purr_world_hash(&w);
            else PURR_CHECK(purr_world_hash(&w) == went[tick]);
            if (run == 0 && (tick == 195 || tick == 255)) purr_world_copy(&kept[tick == 255], &w);
            const Box2D_Body body = purr_get_Box2D_Body(&w, resting(&w));
            const float speed = sqrtf(body.velocity.x * body.velocity.x + body.velocity.y * body.velocity.y);
            if (tick == 198) {
                PURR_CHECK(body.asleep && speed < 0.01f && mixes(&w) == 0);
                at = body.position.x;
            } else if (tick == 250) {
                // Slid from its sleep, at g * sin(20 degrees) for a second
                PURR_CHECK(mixes(&w) == TAKEN && speed > 3 && body.position.x < at - 1.5f);
            } else if (tick == 398) {
                PURR_CHECK(mixes(&w) == 0 && speed < 0.01f); // Held again, as it was
                at = body.position.x;
            } else if (tick == 498) {
                PURR_CHECK(mixes(&w) == AVERAGE && speed < 0.01f && fabsf(body.position.x - at) < 0.01f);
            } else if (tick == 540) {
                PURR_CHECK(mixes(&w) == TAKEN && speed > 2);
            }
        }
        purr_world_free(&w);
    }
    b2t_keep(true);
    // ...and rolled back over a change
    for (int from = 0; from < 2; from++) {
        for (int again = 0; again < 2; again++) {
            purr_world_copy(&w, &kept[from]);
            for (int tick = from ? 256 : 196; tick < (from ? 300 : 230); tick++) {
                purr_world_tick(&w);
                PURR_CHECK(purr_world_hash(&w) == went[tick]);
            }
        }
        purr_world_free(&kept[from]);
    }
    purr_world_free(&w);
}
