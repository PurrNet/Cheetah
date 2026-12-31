// The step of a tick the match's time scale gives no fixed step.
// Included by bridge.c ahead of b2t_step, the one that asks it.
//
// At a scale of 0 no tick has the step, and at 0.5 one tick in two has it. The package's first system of the step asks
// for it (Begin, by `Time.stepping`), so in a game that never sets the scale nothing asks, and its step
// is as it was but for the one flag b2t_step looks at.
//
// A held step moves nothing, and nothing in it starts or stops touching: Box2D's world isn't stepped, as Unity's isn't.
// What the tick did to the world is the world's all the same, as a write to a Rigidbody2D is in a paused Unity: a world
// nothing was done to keeps its stamp, so Leave and Report have nothing to do, as with a world at rest; one that code
// changed (a body made, moved, pushed or put to sleep, a shape added) takes that in under a stamp of its own, and
// Simulate writes its image, the impulses code gave pushed (push_old, push_new: a push isn't kept in C for the next
// step, which b2t_open would drop) and the bodies put to sleep asleep. No step left a body
// anywhere, so Leave writes nothing but what went to sleep, and the step's touches and hits are none (b2t_touches and
// b2t_hits ask `step_held`).
//
// What a held step doesn't do: send a kinematic body to the place MoveTargets gave it this tick (aims_taken took it,
// and it's dropped), and change the gravity, which waits for the next step there is.

static bool hold_asked; // b2t_hold asked it of this tick's step
static bool step_held;  // This tick's step was held: it says no touches or hits

void b2t_hold(void)
{
    hold_asked = true;
}

static int64_t held_step(world *w, const float dt)
{
    hold_asked = false;
    if (w->stamp != 0 && w->chain == (uint64_t)w->stamp) return w->stamp; // Nothing done to it: as it was
    note('h', &dt, sizeof dt); // Another state than a step from the same world would have made
    push_old(w, 0); // The next step damps them
    push_new(w, 0);
    slept = put_to_sleep(w);
    // No body is one this step left: Leave finds none said, and asks only what went to sleep
    if (++stepped == 0) {
        if (lefts) memset(lefts, 0, (size_t)left_room * sizeof *lefts);
        stepped = 1;
    }
    if (said_words) memset(said_bits, 0, (size_t)said_words * sizeof *said_bits);
    const uint64_t stamp = purr_hash_end(w->chain);
    w->stamp = stamp ? (int64_t)stamp : 1;
    w->chain = (uint64_t)w->stamp;
    return w->stamp;
}
