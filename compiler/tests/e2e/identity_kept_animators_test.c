// A character whose script is on its root and whose PurrAnimator is on the model under it, in a game written in C#
// (compiler/csharp/tests/identity-kept-animators, whose lowered Purr this is). What the root's script sets, by a field,
// by GetComponentInChildren, through a list, a parameter, a test and `?.`, is in the model's animator that tick; an IK
// goal it gives is reached in the world, through the root's turn and size; what it reads back is what plays. The root
// has no animator, and what is tested for one there does nothing.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static Hero hero(purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Hero(w, e)) return purr_get_Hero(w, e);
    }
    return (Hero){0};
}

static Model model(purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Model(w, e)) return purr_get_Model(w, e);
    }
    return (Model){0};
}

static bool near(const float a, const float b)
{
    return fabsf(a - b) <= 1e-4f;
}

PURR_TEST(identity_kept_animators_the_root_drives_its_model)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    enum { TICKS = 5 };
    for (int i = 0; i < TICKS; i++) purr_world_tick(&w);
    const Hero h = hero(&w);
    const Seen s = w.Seen;
    PURR_REQUIRE(s.parameters == 8);
    const float v[] = {s.first.x, s.first.y, s.first.z, s.first.w, s.last.x, s.last.y, s.last.z, s.last.w};
    static const char *const names[] = {"Speed", "Search", "Block", "Combo", "Chain", "Tried", "Handed", "Back"};
    const float wanted[] = {h.velocity, 5, 1, 2, 3, 2, 4, 3};
    for (int i = 0; i < 8; i++) {
        if (!near(v[i], wanted[i])) printf("    %s is %g, not %g\n", names[i], (double)v[i], (double)wanted[i]);
        PURR_CHECK(near(v[i], wanted[i]));
    }
    PURR_CHECK(s.speed == 1.5f && !s.heroHasOne);
    // What the script reads back: this tick's Speed, the last tick's, the state, how many there are, and the model's own read
    printf("    read back: Speed %g, before %g, of %g; %s, %s, %s on the root\n", (double)h.speed, (double)h.before, (double)h.velocity,
        h.standing ? "standing" : "not standing", h.there ? "the same" : "not the same", h.onRoot ? "one" : "none");
    PURR_CHECK(near(h.speed, h.velocity) && near(h.before, h.velocity - 1) && h.standing && h.there && !h.onRoot);
    PURR_CHECK(h.count == 2 && near(model(&w).seen, h.velocity));
    // The foot at its goal in the world
    if (!near(h.foot.x, 3.6f) || !near(h.foot.y, 0.6f) || !near(h.foot.z, 1.2f))
        printf("    the foot is at (%g, %g, %g)\n", (double)h.foot.x, (double)h.foot.y, (double)h.foot.z);
    PURR_CHECK(near(h.foot.x, 3.6f) && near(h.foot.y, 0.6f) && near(h.foot.z, 1.2f));
    purr_world_free(&w);
}
