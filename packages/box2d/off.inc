// Bodies out of the world while their entity is off, or while they're paused (box2d.purr: Off, TurnOff and TurnOn, and
// Body.paused; Unity's object turned off, `SetActive(false)`, and its Rigidbody2D's `simulated` false). Included by
// bridge.c after changed.inc, ahead of ConfigureBodies, which asks it.
//
// Box2D has a body that isn't enabled (b2Body_Disable) out of its world: its shapes out of the broadphase, so nothing
// meets it and no query finds it, its contacts gone (each touch's end said, and what touched it woken), its joints
// held, and itself in no island, so the step moves it nowhere. Two things put a body of this package's out, an Off on
// its entity and its `paused`, and it's in where neither does. Which do this tick lives between TurnOff and TurnOn,
// systems of one tick, so it's no state of the match's: a bit a body for each entity that's off (TurnOff sees every one,
// every tick), and one for each body that's paused (ConfigureBodies, every tick, kept_out). A body Box2D has out that
// neither kept out this tick is one whose entity is on again, or that's paused no more: TurnOn brings it back.
//
// Box2D keeps no speed for a body that's out, and puts one back still. A body comes back with the speeds its component
// has, which is what the component always said the next step starts from: an entity's that was off says none, as
// Leave writes what Box2D has of a body that's out into its component, no speed, which is what Unity's 2D physics does too
// (6000.0.85f2: a body that's off reads no speed there, a speed set while it's off is lost, and it
// comes back still). One set in the tick that turns it on stays, as a pool fires what it turns on: its Off is there for
// that tick's step still, so Leave keeps a speed written in a tick for the next, and DropPushes takes it there if its
// entity is off yet. A paused body's says what it kept, as Leave keeps its speeds, and a speed written while it's paused
// sets them, which is what Unity's does with `simulated` false. In a world whose bodies keep their speed
// (Physics.keepsSpeed), which is how Godot's 2D physics has it, an entity's that was off keeps it in the same way.
//
// What it costs: an entity that's off, a call a tick (TurnOff's) and a bit; a body that's paused, a bit a tick and its
// run of rows looked at by ConfigureBodies every tick; a body that's out, a bit looked at a tick (TurnOn's, over Box2D's
// set of bodies that are out). A world with no body out reads that set's count once a tick.

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#include "box2d/src/body.h"
#include "box2d/src/physics_world.h"
#pragma clang diagnostic pop

static uint64_t *off_seen, *off_kept; // A bit a body's index: its entity is off this tick; it's paused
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

// For ConfigureBodies: a body kept out this tick for being paused
static void kept_out(const b2BodyId id)
{
    off_set(true, (uint32_t)(id.index1 - 1));
}

// The system TurnOff, for each entity that's off whose body Box2D has: seen this tick, and whether Box2D still has it
// in the world
bool b2t_still_in(const int64_t on)
{
    if (!active || on == 0) return false;
    const b2BodyId id = body_of(active, on);
    if (!b2Body_IsValid(id)) return false;
    off_set(false, (uint32_t)(id.index1 - 1));
    return b2Body_IsEnabled(id);
}

// ...and one it has, taken out
void b2t_take_out(const int64_t on, int64_t *stamp)
{
    (void)stamp; // The step's to say
    if (!active || on == 0) return;
    const b2BodyId id = body_of(active, on);
    if (!b2Body_IsValid(id) || !b2Body_IsEnabled(id)) return;
    note('Q', &on, sizeof on);
    b2Body_Disable(id);
}

// The system TurnOn: the bodies Box2D has out of the world that neither an Off nor their `paused` kept out this tick,
// from the last its set of them has to the first (the match's state, so the same on every machine: the order this
// brought them back in when it did so as it went, each one that left the set leaving the last in its place), with
// nothing kept out from here on. How many
int32_t b2t_returning(void)
{
    returning_count = 0;
    if (active && active->made) {
        const b2World *world = b2GetWorldFromId(active->id);
        const b2SolverSet *out = world->solverSets.data + b2_disabledSet;
        for (int i = out->bodySims.count - 1; i >= 0; i--) {
            const uint32_t index = (uint32_t)out->bodySims.data[i].bodyId;
            if (off_has(off_seen, index) || off_has(off_kept, index)) continue;
            if (returning_count == returning_room) {
                const int32_t room = returning_room ? returning_room * 2 : 64;
                returning = purr_realloc(returning, (size_t)returning_room * sizeof *returning, (size_t)room * sizeof *returning);
                returning_room = room;
            }
            returning[returning_count++] = handle((int32_t)index + 1, world->bodies.data[index].generation);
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
bool b2t_any_out(void)
{
    return active && active->made && b2GetWorldFromId(active->id)->solverSets.data[b2_disabledSet].bodySims.count > 0;
}

void b2t_stay_out(const int64_t on)
{
    if (active && on != 0) off_set(true, (uint32_t)on - 1u);
}

int64_t b2t_returning_body(const int32_t index)
{
    return index >= 0 && index < returning_count ? returning[index] : 0;
}

// ...each brought back, awake, with its component's speeds: where Box2D has it, which is where its component says
// (Enter puts a body that's out where it's put, as any other), noted with them
void b2t_bring_back(const int64_t on, const purr_float2 velocity, const float spin, int64_t *stamp)
{
    (void)stamp; // The step's to say
    if (!active || on == 0) return;
    const b2BodyId id = body_of(active, on);
    if (!b2Body_IsValid(id) || b2Body_IsEnabled(id)) return;
    note('q', &on, sizeof on);
    b2Body_Enable(id);
    // A body of no speed is noted as it was before speeds came back with it, and Box2D told nothing more
    if (!real2(velocity) || !real(spin) || (velocity.x == 0 && velocity.y == 0 && spin == 0)) return;
    note('q', &velocity, sizeof velocity);
    note('q', &spin, sizeof spin);
    b2Body_SetLinearVelocity(id, (b2Vec2){velocity.x, velocity.y});
    b2Body_SetAngularVelocity(id, spin);
}

// The system GivePushes, once every body that's back this tick is in the world: the pushes of the bodies that were out as Enter came to
// them. One that's in has its push at the step, as any other (push_old). One whose entity is off keeps it for the next tick, which it
// may be on again in (DropPushes drops it there if it isn't), and one that's out otherwise has nothing of it. A tick in which no body
// that's out was pushed asks a count.
void b2t_give_pushes(purr_rows *rows, physics *p)
{
    (void)p;
    if (!waiter_count) return;
    const bool asked = purr_rows_asked(rows);
    int32_t at = 0; // They wait in the order the rows are in, so the next one is most often the one looked for
    const uint32_t count = purr_rows_count(rows);
    const float *push_x = purr_rows_floats(rows, 0, offsetof(body, impulse) + 0);
    const float *push_y = purr_rows_floats(rows, 0, offsetof(body, impulse) + 4);
    const float *turn = purr_rows_floats(rows, 0, offsetof(body, turn));
    for (uint32_t i = 0; i < count; i++) {
        if (push_x[i] == 0 && push_y[i] == 0 && turn[i] == 0) continue;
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
        const b2BodyId id = body_of(active, b.id);
        if (b2Body_IsValid(id) && b2Body_IsEnabled(id)) {
            note('g', &b.id, sizeof b.id);
            note('g', &b.impulse, sizeof b.impulse);
            note('g', &b.turn, sizeof b.turn);
            push_later(&b);
        }
        b.impulse = (purr_float2){0, 0};
        b.turn = 0;
        purr_rows_set(rows, 0, i, &b);
        // What's read is what's written from here on
        push_x = purr_rows_floats(rows, 0, offsetof(body, impulse) + 0);
        push_y = purr_rows_floats(rows, 0, offsetof(body, impulse) + 4);
        turn = purr_rows_floats(rows, 0, offsetof(body, turn));
    }
}

// For tests: whether Box2D has a body in its world
bool b2t_body_in(const int64_t on)
{
    if (!active || on == 0) return false;
    const b2BodyId id = body_of(active, on);
    return b2Body_IsValid(id) && b2Body_IsEnabled(id);
}
