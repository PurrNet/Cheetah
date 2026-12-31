// The step of a tick the match's time scale gives no fixed step.
// Included by bridge.c ahead of b3t_step, the one that asks it.
//
// At a scale of 0 no tick has the step, and at 0.5 one tick in two has it. The package's first system of the step asks
// for it (Begin, by `Time.stepping`), so in a game that never sets the scale nothing asks, and its step
// is as it was but for the one flag b3t_step looks at.
//
// A held step moves nothing, and nothing in it starts or stops touching: Box3D's world isn't stepped, as Unity's isn't.
// What the tick did to the world is the world's all the same, as a write to a Rigidbody is in a paused Unity: a world
// nothing was done to keeps its stamp, so Leave and Report have nothing to do, as with a world at rest; one that code
// changed (a body made, moved or put to sleep, a shape added) takes that in under a stamp of its own, the bodies made
// with impulses pushed and the ones put to sleep asleep. No step left a body anywhere, so Leave checks only bodies Enter synced or
// the tick put to sleep, and the step's touches and hits are none (b3t_touches and b3t_hits ask `step_held`). The joints the
// tick asked to measure are dropped as in a step a world at rest skips, so no joint breaks while the match is paused.
//
// What a held step doesn't do: send a kinematic body to the place MoveTargets gave it this tick (aims_taken took it,
// and it's dropped), and change the gravity or how bodies sleep, which wait for the next step there is.

static bool hold_asked; // b3t_hold asked it of this tick's step
static bool step_held;  // This tick's step was held: it says no touches or hits

void b3t_hold(void)
{
    hold_asked = true;
}

static int64_t held_step(purr_resident *state, world *w, const float dt)
{
    hold_asked = false;
    measure_drop(); // No joint is solved: BreakJoints finds no reading, and a joint keeps what it had (joints.inc)
    if (w->stamp != 0 && w->chain == (uint64_t)w->stamp) return w->stamp; // Nothing done to it: as it was
    note('h', &dt, sizeof dt); // Another state than a step from the same world would have made
    push_new(w, 0); // The next step damps them
    slept = put_to_sleep(w);
    // No move events. Enter still changed bodies, so Leave must refresh their step fields.
    // Otherwise restoring a rider's pre-pause speed looks like no write on the first step back.
    note_left(w, (b3BodyEvents){0});
    const uint64_t stamp = purr_hash_end(w->chain);
    w->stamp = stamp ? (int64_t)stamp : 1;
    w->chain = (uint64_t)w->stamp;
    commit(state);
    return w->stamp;
}
