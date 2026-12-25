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
// with the speeds its component has, which is also what the component always said the next step starts from.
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
    b3Body_Disable(id);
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
    if (off_marked) {
        memset(off_seen, 0, (size_t)off_words * sizeof *off_seen);
        memset(off_kept, 0, (size_t)off_words * sizeof *off_kept);
        off_marked = false;
    }
    return returning_count;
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

// For tests: whether Box3D has a body in its world
bool b3t_body_in(const int64_t on)
{
    if (!active || on == 0) return false;
    const b3BodyId id = body_of(active, on);
    return b3Body_IsValid(id) && b3Body_IsEnabled(id);
}
