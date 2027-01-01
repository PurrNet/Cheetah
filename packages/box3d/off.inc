// Bodies out of the world while their entity is off (box3d.purr: Off, TurnOff and TurnOn; Unity's object turned off,
// `SetActive(false)`). Included by bridge.c ahead of controls.inc, whose ConfigureBodies and DefaultBodySettings ask it.
//
// Box3D has a body that isn't enabled (b3Body_Disable) out of its world: its shapes out of the broadphase, so nothing
// meets it and no query finds it, its contacts gone (each touch's end said, and what touched it woken), its joints
// held, and itself in no island, so the step moves it nowhere. Two things put a body out, an Off on its entity and its
// BodySettings.enabled false, and it's in where neither does. Which do this tick lives between TurnOff and TurnOn,
// systems of one tick, so it's no state of the match's: a bit a body for each entity that's off (TurnOff sees every
// one, every tick, before ConfigureBodies), and one for each body whose BodySettings keep it out (configure_body). A
// body Box3D has out that neither kept out this tick is one whose entity is on again: TurnOn brings it back, after
// ConfigureBodies and DefaultBodySettings, which bring back their own the same way (bring_in).
//
// Box3D keeps no speed for a body that's out, and puts one back still. Unity's 3D physics keeps a body's speeds through
// its object being off (6000.0.85f2), and a body's component says them all along: a body comes back
// with the speeds its component has, which is also what the component always said the next step starts from. A
// kinematic one that was on its way to a place is still, as Unity's is (put_out).
//
// What it costs: an entity that's off, a call a tick (TurnOff's) and a bit; a body that's out, a bit looked at a tick
// (TurnOn's, over Box3D's set of bodies that are out). A world with no body out reads that set's count once a tick.

#include "box3d/src/solver_set.h"

static uint64_t *off_seen, *off_kept; // A bit a body's index: its entity is off this tick; its BodySettings keep it out
static uint32_t off_words;             // The words each has room for
static bool off_marked;                // A bit of either is set
static int64_t *returning;             // The bodies TurnOn brings back this tick
static int32_t returning_count, returning_room;

static void off_set(const bool kept, const uint32_t index)
{
    const uint32_t word = index >> 6;
    if (word >= off_words) {
        uint32_t words = off_words ? off_words : 64u;
        while (words <= word) words *= 2u;
        off_seen = purr_realloc(off_seen, (size_t)off_words * sizeof *off_seen, (size_t)words * sizeof *off_seen);
        off_kept = purr_realloc(off_kept, (size_t)off_words * sizeof *off_kept, (size_t)words * sizeof *off_kept);
        memset(&off_seen[off_words], 0, (size_t)(words - off_words) * sizeof *off_seen);
        memset(&off_kept[off_words], 0, (size_t)(words - off_words) * sizeof *off_kept);
        off_words = words;
    }
    (kept ? off_kept : off_seen)[word] |= UINT64_C(1) << (index & 63u);
    off_marked = true;
}

static bool off_has(const uint64_t *bits, const uint32_t index)
{
    const uint32_t word = index >> 6;
    return off_marked && word < off_words && (bits[word] >> (index & 63u) & 1u) != 0;
}

// For configure_body: whether a body's entity is off this tick (TurnOff, before it, saw it)...
static bool held_off(const b3BodyId id)
{
    return off_has(off_seen, (uint32_t)(id.index1 - 1));
}

// ...and its BodySettings keeping it out
static void kept_out(const b3BodyId id)
{
    off_set(true, (uint32_t)(id.index1 - 1));
}

// A body back in the world: where Box3D has it, which is where its component says (Enter puts a body that's out where
// it's put, as any other), awake, and with the speeds `velocity` and `angular`, its component's. Noted with them
static void bring_in(const b3BodyId id, const int64_t on, const purr_float3 velocity, const purr_float3 angular)
{
    note('q', &on, sizeof on);
    note('q', &velocity, sizeof velocity);
    note('q', &angular, sizeof angular);
    b3Body_Enable(id);
    if (b3Body_GetType(id) == b3_staticBody) scenery_moved = 1;
    if (finite3(velocity) && !none(velocity)) b3Body_SetLinearVelocity(id, vec(velocity));
    if (finite3(angular) && !none(angular)) b3Body_SetAngularVelocity(id, vec(angular));
}

// ...and out of it. Its component keeps the speeds it has, but for the ones a kinematic body was sent at, which Leave
// takes from it: it's told of the body as of one Enter wrote to
static void put_out(const b3BodyId id, const int64_t on)
{
    b3Body_Disable(id);
    synced = grown(synced, synced_count, &synced_room, sizeof *synced);
    synced[synced_count++] = on;
}

// The system TurnOff, for each entity that's off whose body Box3D has: seen this tick, and whether Box3D still has it
// in the world
bool b3t_still_in(const int64_t on)
{
    if (!active || on == 0) return false;
    const b3BodyId id = body_of(active, on);
    if (!b3Body_IsValid(id)) return false;
    off_set(false, (uint32_t)(id.index1 - 1));
    return b3Body_IsEnabled(id);
}

// ...and one it has, taken out
void b3t_take_out(const int64_t on, purr_resident *state)
{
    (void)state;
    if (!active || on == 0) return;
    const b3BodyId id = body_of(active, on);
    if (!b3Body_IsValid(id) || !b3Body_IsEnabled(id)) return;
    note('Q', &on, sizeof on);
    put_out(id, on);
}

// The system TurnOn: the bodies Box3D has out of the world that neither an Off nor their BodySettings kept out this
// tick, in the order its set of them has them (the match's state, so the same on every machine), with nothing kept
// out from here on. How many
int32_t b3t_returning(void)
{
    returning_count = 0;
    if (active && active->made) {
        const b3World *world = b3GetWorldFromId(active->id);
        const b3SolverSet *out = world->solverSets.data + b3_disabledSet;
        for (int i = 0; i < out->bodySims.count; i++) {
            const int index = out->bodySims.data[i].bodyId;
            if (off_has(off_seen, (uint32_t)index) || off_has(off_kept, (uint32_t)index)) continue;
            returning = grown(returning, returning_count, &returning_room, sizeof *returning);
            returning[returning_count++] = handle(index + 1, world->bodies.data[index].generation);
        }
    }
    for (int32_t i = 0; i < waiter_count; i++) waiters[i].off = off_has(off_seen, (uint32_t)waiters[i].body - 1u);
    if (off_marked) {
        memset(off_seen, 0, (size_t)off_words * sizeof *off_seen);
        memset(off_kept, 0, (size_t)off_words * sizeof *off_kept);
        off_marked = false;
    }
    return returning_count;
}

// ...but for the ones TurnOn says are far in a predicted tick, which stay out: whether it has any to say that of, and each
bool b3t_any_out(void)
{
    return active && active->made && b3GetWorldFromId(active->id)->solverSets.data[b3_disabledSet].bodySims.count > 0;
}

void b3t_stay_out(const int64_t on)
{
    if (active && on != 0) off_set(true, (uint32_t)on - 1u);
}

int64_t b3t_returning_body(const int32_t index)
{
    return index >= 0 && index < returning_count ? returning[index] : 0;
}

// ...each brought back, with its component's speeds
void b3t_bring_back(const int64_t on, const purr_float3 velocity, const purr_float3 angular, purr_resident *state)
{
    (void)state;
    if (!active || on == 0) return;
    const b3BodyId id = body_of(active, on);
    if (!b3Body_IsValid(id) || b3Body_IsEnabled(id)) return;
    bring_in(id, on, velocity, angular);
}

// The system GivePushes, once every body that's back this tick is in the world: the pushes of the bodies that were out as Enter came to
// them. One that's in has its push with the others (PushBodies). One whose entity is off keeps it for the next tick, which it
// may be on again in (DropPushes drops it there if it isn't), and one that's out otherwise has nothing of it. A tick in which no body
// that's out was pushed asks a count.
void b3t_give_pushes(purr_rows *rows, physics *p)
{
    (void)p;
    if (!waiter_count) return;
    const bool asked = purr_rows_asked(rows);
    int32_t at = 0; // They wait in the order the rows are in, so the next one is most often the one looked for
    const uint32_t count = purr_rows_count(rows);
    const float *push_x = purr_rows_floats(rows, 0, offsetof(body, impulse) + 0);
    const float *push_y = purr_rows_floats(rows, 0, offsetof(body, impulse) + 4);
    const float *push_z = purr_rows_floats(rows, 0, offsetof(body, impulse) + 8);
    const float *turn_x = purr_rows_floats(rows, 0, offsetof(body, angular_impulse) + 0);
    const float *turn_y = purr_rows_floats(rows, 0, offsetof(body, angular_impulse) + 4);
    const float *turn_z = purr_rows_floats(rows, 0, offsetof(body, angular_impulse) + 8);
    for (uint32_t i = 0; i < count; i++) {
        if (push_x[i] == 0 && push_y[i] == 0 && push_z[i] == 0 && turn_x[i] == 0 && turn_y[i] == 0 && turn_z[i] == 0) continue;
        if (asked) {
            if (purr_rows_has(rows, i)) purr_rows_due(rows, i);
            continue;
        }
        body b;
        purr_rows_get(rows, 0, i, &b);
        int32_t looked = 0;
        while (looked < waiter_count && waiters[at].body != b.id) {
            at = at + 1 < waiter_count ? at + 1 : 0;
            looked++;
        }
        if (looked == waiter_count || waiters[at].off) continue;
        const b3BodyId id = body_of(active, b.id);
        if (b3Body_IsValid(id) && b3Body_IsEnabled(id)) {
            note('g', &b.id, sizeof b.id);
            note('g', &b.impulse, sizeof b.impulse);
            note('g', &b.angular_impulse, sizeof b.angular_impulse);
            push_later(&b);
        }
        b.impulse = (purr_float3){0, 0, 0};
        b.angular_impulse = (purr_float3){0, 0, 0};
        purr_rows_set(rows, 0, i, &b);
        // What's read is what's written from here on
        push_x = purr_rows_floats(rows, 0, offsetof(body, impulse) + 0);
        push_y = purr_rows_floats(rows, 0, offsetof(body, impulse) + 4);
        push_z = purr_rows_floats(rows, 0, offsetof(body, impulse) + 8);
        turn_x = purr_rows_floats(rows, 0, offsetof(body, angular_impulse) + 0);
        turn_y = purr_rows_floats(rows, 0, offsetof(body, angular_impulse) + 4);
        turn_z = purr_rows_floats(rows, 0, offsetof(body, angular_impulse) + 8);
    }
}

// For tests: whether Box3D has a body in its world
bool b3t_body_in(const int64_t on)
{
    if (!active || on == 0) return false;
    const b3BodyId id = body_of(active, on);
    return b3Body_IsValid(id) && b3Body_IsEnabled(id);
}
