// The C side of box3d.purr: Box3D's worlds, and what the package's systems ask
// of them.
//
// A match keeps Box3D's state as resident pages (Physics.state). C steps it
// in a fixed-address arena, commits touched pages after each step, and brings
// another world's pages back by identity before stepping or querying it.
// Network joins and layout migrations use a canonical image and geometry;
// ordinary ticks and rollbacks copy pages without serializing the world.
//
// A stamp is the stamp before it and everything that was done to the world
// since, hashed: Box3D's next state is its last and what's done to it, and
// nothing else. So it costs what was done, and the arena pages are never read
// to name it.
//
// The operation stamp and the library's deterministic digest are hashed.
// Arena bytes contain pointers and allocator order and are never hashed or
// sent.

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "box3d_limits.h"
#include "purr/debug.h"
#include "purr/jobs.h"
#include "purr/list.h"
#include "purr/map.h"
#include "purr/math.h"
#include "purr/net.h"
#include "purr/page.h"
#include "purr/refused.h"
#include "purr/resident.h"
#include "purr/rows.h"
#include "purr/shard.h"
#include "purr/time.h"

// Box3D's headers are its own, as its sources are: what they'd be warned for
// (a compiler's own spelling of "inline this") isn't this file's to fix.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#include "box3d/src/box3d/box3d.h"
#include "box3d/src/sensor.h"
#include "box3d/src/shape.h"
#include "box3d/src/body.h"
#include "box3d/src/physics_world.h"
#include "box3d/src/core.h"
#pragma clang diagnostic pop

// box3d.purr's types, field for field
typedef struct body {
    int64_t id;
    int32_t type;
    purr_float3 position;
    purr_quaternion rotation;
    purr_float3 velocity;
    purr_float3 angular_velocity;
    purr_float3 impulse;
    purr_float3 angular_impulse;
    float gravity_scale;
    float linear_damping;
    float angular_damping;
    purr_float3 step_position;
    purr_quaternion step_rotation;
    purr_float3 step_velocity;
    purr_float3 step_angular_velocity;
    bool bullet;
    bool step_bullet; // What Box3D has of the settings above, from here on, but for the two bytes after it
    bool asleep;
    bool step_asleep; // What the last step left `asleep` as
    int32_t step_type;
    float step_gravity_scale;
    float step_linear_damping;
    float step_angular_damping;
    bool rewind;
    bool settings_applied;
    bool automatic_center_of_mass;
    uint8_t weighed; // What Box3D has of the two below, from Weigh (WEIGHED_MASS, WEIGHED_CENTER), and SENT
    float mass;
    purr_float3 center_of_mass;
    float step_sleep_time;
    float spin_limit; // Only in a game that has one (box3d.purr), for b3t_limit_spins: nothing's there in any other
    float rest[4]; // Room for what else only some games' has after that (earlyCenter), as purr_rows_get copies a whole row
} body;

// What every game's Body has: notes and keys are of this much, as `rest` holds nothing in most
#define BODY_BYTES offsetof(body, rest)

typedef struct box {
    purr_float3 size;
    purr_float3 offset;
    purr_quaternion rotation;
    float density;
    float friction;
    float bounce;
    bool sensor;
    bool off;
    uint8_t cache_padding[2];
    int32_t cache;
} box;

typedef struct sphere {
    float radius;
    purr_float3 offset;
    float density;
    float friction;
    float bounce;
    bool sensor;
    bool off;
    uint8_t cache_padding[2];
    int32_t cache;
} sphere;

typedef struct capsule {
    float radius;
    float height;
    purr_float3 offset;
    purr_quaternion rotation;
    float density;
    float friction;
    float bounce;
    bool sensor;
    bool off;
    uint8_t cache_padding[2];
    int32_t cache;
} capsule;

typedef struct touch {
    int64_t a; // The two bodies, or 0 for one that's gone
    int64_t b;
    int64_t shape_a; // ...and the shape of each that met, or 0 for one that's gone
    int64_t shape_b;
    bool began;
    bool sensor; // A sensor's: one of the two shapes is a sensor, and what came into it or left it the other
} touch;

typedef struct strike {
    int64_t a;
    int64_t b;
    purr_float3 point;
    purr_float3 normal; // From a's body towards b's
    float speed;
} strike;

// What a query found: a body and its shape, or 0 for nothing
typedef struct found {
    int64_t body;
    int64_t shape;
    purr_float3 point;
    purr_float3 normal;
    float fraction;
} found;

// Physics, with the padding it writes out. Its lists and its map are the
// match's to read and write: C leaves them as they are.
typedef struct physics {
    purr_float3 gravity;
    int32_t substeps;
    float contact_stiffness;
    float contact_damping;
    float contact_speed;
    float bounce_speed;
    float hit_speed;
    bool sleeping;
    bool damp_once;
    bool damp_first;
    bool touches_per_body; // Read by box3d.purr alone, which says it to b3t_touches
    int32_t bodies;
    int32_t shapes;
    int64_t stamp;
    purr_resident state; // Box3D's state, as pages of the world's (purr/resident.h)
    bool moved;
    uint8_t unused_too[3];
    float units; // How many of the game's units a meter was in the last step
    purr_list gone;
    purr_map owners;
    purr_list gone_shapes;
    purr_map parts;
    purr_map sensors;
    purr_map joints;
    float history_dt;
    float history_limit;
    int32_t history_tick;
    uint8_t history_padding[4];
    purr_map selected;
    purr_list pending;
    purr_list history;
    purr_list colliders;
    purr_map collider_index;
    purr_list free_colliders;
    purr_list pending_hulls;
    purr_list topology;
    bool topology_changed;
    bool mixed; // Whether a shape was ever told to mix otherwise than usual (mixing.inc)
    uint8_t topology_padding[6];
    int64_t shard_moves; // Shards.moves as the last tick had it
    purr_map copies;     // Other shards' bodies near this one's border, by entity...
    purr_map copy_of;    // ...and whose each copy is
    purr_map copied_parts; // ...and the parts whose shapes are on one
} physics;

_Static_assert(BODY_BYTES == 200 && sizeof(body) == 216 && sizeof(box) == 60 && sizeof(sphere) == 36 && sizeof(capsule) == 56 && sizeof(touch) == 40
                   && sizeof(strike) == 48 && sizeof(found) == 48 && sizeof(physics) == 480 && offsetof(physics, moved) == 88
                   && offsetof(physics, shard_moves) == 376 && offsetof(physics, copies) == 384,
               "box3d.purr's types changed: these are theirs");

_Static_assert(offsetof(physics, gravity) == 0 && offsetof(physics, substeps) == 12
                   && offsetof(physics, contact_stiffness) == 16 && offsetof(physics, contact_damping) == 20
                   && offsetof(physics, contact_speed) == 24 && offsetof(physics, bounce_speed) == 28
                   && offsetof(physics, hit_speed) == 32 && offsetof(physics, sleeping) == 36 && offsetof(physics, damp_once) == 37 && offsetof(physics, damp_first) == 38
                   && offsetof(physics, bodies) == 40 && offsetof(physics, shapes) == 44 && offsetof(physics, stamp) == 48
                   && offsetof(physics, state) == 56 && offsetof(physics, moved) == 88 && offsetof(physics, gone) == 96
                   && offsetof(physics, owners) == 104 && offsetof(physics, gone_shapes) == 136
                   && offsetof(physics, parts) == 144 && offsetof(physics, sensors) == 176,
               "Physics's fields aren't where box3d.purr lays them out any more");

// A body's place and speeds are 13 floats side by side in its component: its
// position, its rotation, its velocity and its angular velocity. Where the
// last step left it is the same 13 again, in the same order, and the impulses
// it's to be given are 6 between them. The systems written in C go through
// them as that many arrays (purr/rows.h), each named by where it starts.
enum { PLACE = 13, STILL = 7, PUSH = 6 }; // ...of which the 6 from STILL on are the speeds
#define NOW offsetof(body, position)
#define STEP offsetof(body, step_position)
#define PUSHES offsetof(body, impulse)

_Static_assert(offsetof(body, impulse) - NOW == PLACE * sizeof(float) && offsetof(body, bullet) - STEP == PLACE * sizeof(float)
                   && offsetof(body, gravity_scale) - PUSHES == PUSH * sizeof(float)
                   && offsetof(body, velocity) - NOW == STILL * sizeof(float),
               "a Body's place and speeds, and where the last step left them, aren't the same floats in the same order any more");

// A body's settings are what code wrote of how it's to be, and what Box3D has
// of each: its type, three floats side by side, and whether it's a bullet,
// which is a byte beside the byte that says what Box3D has. Whether it's
// asleep, and what the last step left that as, are the two bytes after those:
// the four are one field of four bytes to the systems written in C.
enum { SETTINGS = 3 };
#define SET offsetof(body, gravity_scale)
#define SET_STEP offsetof(body, step_gravity_scale)
#define FLAGS offsetof(body, bullet)

_Static_assert(offsetof(body, step_position) - SET == SETTINGS * sizeof(float) && offsetof(body, rewind) - SET_STEP == SETTINGS * sizeof(float)
                   && offsetof(body, step_bullet) == FLAGS + 1 && offsetof(body, asleep) == FLAGS + 2
                   && offsetof(body, step_asleep) == FLAGS + 3 && FLAGS % 4 == 0 && offsetof(body, step_type) == FLAGS + 4,
               "a Body's settings, and what Box3D has of them, aren't where the systems written in C look for them any more");

// How heavy a body is to be, where code says so, is the last of it: the four bytes from `rewind` on, which
// says whether its weight is centered where its shapes put it (the third) and what Box3D has of it (the
// fourth), and then its mass and its center of mass, one float and three. Weigh goes down them as arrays.
#define WEIGHT offsetof(body, rewind)
#define WEIGHT_BYTES 20
enum { WEIGHED_MASS = 1, WEIGHED_CENTER = 2 };

// ...and in the same byte, of a kinematic body, that the last step took it to a place it was sent to (targets.inc):
// its speeds say how fast it went there, as every engine's do, and Box3D's own body is still, so that it goes nowhere
// by itself in the next step. They're Box3D's only once the body is let go, which it then goes on at.
enum { SENT = 4 };
// ...and that what its shapes weigh is in it before its first step, for the code that asks then (box3d.purr, WeighEarly):
// in its step spin, which is nothing until a step was taken
enum { WEIGHED_EARLY = 8 };

_Static_assert(offsetof(body, settings_applied) == WEIGHT + 1 && offsetof(body, automatic_center_of_mass) == WEIGHT + 2
                   && offsetof(body, weighed) == WEIGHT + 3 && offsetof(body, mass) == WEIGHT + 4
                   && offsetof(body, center_of_mass) == WEIGHT + 8 && offsetof(body, step_sleep_time) == WEIGHT + WEIGHT_BYTES
                   && offsetof(body, spin_limit) == WEIGHT + 24 && BODY_BYTES == WEIGHT + 28 && WEIGHT % 4 == 0,
               "a Body's mass, and what Box3D has of it, aren't where Weigh looks for them any more");

// A step with fewer bodies awake than this runs on its own thread: sharing it
// out would cost more than it saves. The step itself is quicker shared from a
// couple of hundred bodies on, but a tick whose C starts jobs runs its systems
// on threads too (purr/jobs.h), and that's only made up for from about here.
#define SHARED_BODIES 512

// C's world: one, whose state lives in one of the engine's arenas for this
// kind of resident state (purr/resident.h). A tick's world is the state the
// match's Physics.state names, in the arena that holds it, or restored into
// one when none does (b3t_open); after the step, the pages the step touched
// are committed into it (b3t_step). A question of another state goes to that
// state the same way (b3t_rebuild), and the next tick to its own. An arena
// outlives a build of the game's library: a build that takes it over finds the
// world's struct in it (user bytes) and links it to its own scratch and
// callbacks (relink).
//
// The world's struct and its scratch are one for all the arenas: turning to
// another puts back the struct it was left with, and copies nothing else.
typedef struct world {
    b3WorldId id;
    bool made;
    int workers;
    int64_t stamp;  // The state it's at: 0 for an empty one nothing stepped
    uint64_t chain; // The stamp, and what the running tick did to the world since
} world;

// What the arena's user bytes keep for a build that takes it over
typedef struct arena_user {
    uint32_t magic;
    int32_t world_id;      // Which slot of Box3D's the world's struct is in
    int32_t workers;
    uint32_t struct_offset; // The struct's copy, from the user bytes
} arena_user;

#define ARENA_MAGIC 0x33444242u // "BB3D" hmm: BOX3D's own
#define RESIDENT_KIND "Box3D"

static world live;
static world *active; // The running tick's: &live, or NULL before anything opened it
static const purr_entities *tick_entities; // ...and its entities', for what's said of one (b3t_begin_shapes)
static purr_arena *arena; // The one C's world is in

// Which state is in each arena, as far as what's remembered of a tick goes by it, by the arena's number
typedef struct line {
    uint64_t made;    // States made in it or restored into it, other than the one its last step left
    uint64_t masses;  // Masses Box3D worked out again while C's world was in it (b3GetMassUpdates), until it last left
    uint64_t weighed_at;    // What masses_moved was at its last step
    uint64_t configured_at; // ...and what `made` was, which ConfigureBodies asks of the bodies' settings
} line;

static line lines[PURR_ARENAS_MOST + 1];
static line *on = lines;     // `arena`'s
static uint64_t masses_from; // b3GetMassUpdates as C's world came to it
static uint64_t kind;
static bool shared;   // The running step's tasks go to other threads

// The bodies the running tick's Enter made, in the order it made them, each
// with its entity, for the system after it to take (b3t_made_count): the match
// keeps whose each body is in a map, which is Purr's to write. And each with
// the impulses its component was spawned with, which the step gives it
// (push_new): a body has no weight to push until its shapes are on it, later
// in the tick.
typedef struct new_body {
    int64_t body;
    purr_entity entity;
    purr_float3 impulse;
    purr_float3 angular_impulse;
} new_body;

static new_body *made;
static int32_t made_count;
static int32_t made_room;
static int32_t made_taken;

// The impulses code gave bodies Box3D had (sync_body), in the order Enter came to them. PushBodies gives each right
// before its wheels are looked at, after everything the tick does that changes what a body weighs: its type,
// its shapes coming, going or changing, and its own mass (Weigh). Unity's divides a push by the mass the body has when
// it's pushed, which the code's own mass set comes before
typedef struct nudge {
    int64_t body;
    purr_float3 impulse;
    purr_float3 angular_impulse;
} nudge;
static nudge *nudges;
static int32_t nudge_count;
static int32_t nudge_room;

// The bodies Enter found pushed while they're out of the world (off.inc). Each keeps its push until it's known whether it's back in
// this tick's step (give_pushes): one is back a tick after its entity's Off was taken away, which is often the tick it's
// pushed in too, as a pool turns a bullet on and fires it
typedef struct waiter {
    int64_t body;
    bool off; // Its entity is off this tick
} waiter;
static waiter *waiters;
static int32_t waiter_count;
static int32_t waiter_room;

static void push_waits(const int64_t on)
{
    if (waiter_count == waiter_room) {
        const int32_t room = waiter_room ? waiter_room * 2 : 64;
        waiters = purr_realloc(waiters, (size_t)waiter_room * sizeof *waiters, (size_t)room * sizeof *waiters);
        waiter_room = room;
    }
    waiters[waiter_count++] = (waiter){on, false};
}

// The bodies code put to sleep this tick (sync_body), in the order Enter came
// to them. The step puts each to sleep right before it steps (put_to_sleep),
// after everything else the tick wrote has gone to Box3D: a body's own move
// or push, and those of the bodies it touches, would wake it again.
static int64_t *sleeps;
static int32_t sleep_count;
static int32_t sleep_room;
// The running tick's step put bodies to sleep that way. Box3D takes the bodies
// that touch one with it, and says nothing of which those were: b3t_leave then
// asks, of each body that was awake and that the step says nothing of.
static bool slept;

// The bodies the running tick's Enter told Box3D something of: the step notes
// the ones it then left alone (note_left).
static int64_t *synced;
static int32_t synced_count;
static int32_t synced_room;

// The shapes the running tick destroyed by themselves, a part's (b3t_gone_shapes),
// each with the body it was on: the step's events still name such a shape, for
// what it was touching, and Box3D no longer knows whose it was. `becomes` is the shape made in its place, where the
// collider is still there and only made again (its trigger turned on or off, its size changed), or 0.
typedef struct parted {
    int64_t shape;
    int64_t body;
    int64_t becomes;
} parted;

static parted *parteds;
static int32_t parted_count;
static int32_t parted_room;
static bool parteds_sorted; // By their shapes (pairs.inc)

// The running tick changed a body's type. Box3D lets go of everything such a
// body touches and finds it again in the step, so what still touches is said
// to have parted and to have met: b3t_touches says neither.
static bool retyped;
// ...and whether ConfigureBodies and Weigh had anything to tell Box3D in this tick (controls.inc)
static bool settings_moved, weights_moved;
static bool no_copies(void); // changed.inc
static uint8_t wanted(const body *b, b3BodyType type); // controls.inc
static void body_table_seen(const purr_rows *rows); // parts.inc
static void parts_start(void);

// Whether what doesn't move by itself was changed in the running tick, for the wheels standing on it whose bodies are
// asleep (wheels.inc): 1 once a static body was moved, retyped or brought back, 0 where nothing was, and -1 until
// they ask, as the tick's shapes say the rest
static int scenery_moved = -1;
static void clear_wheels(void);

// What the tick's step says started touching and stopped, for the system that
// reports it (b3t_touches, b3t_touch).
static touch *touches;
static int32_t touch_count;
static int32_t touch_room;

// What the running tick's step says of a body, found by the body's index: the
// bodies b3t_leave has something to write for, and no others.
//
// A body the step moved, and left awake, has where it left it: Leave writes
// that into the body's component and asks Box3D nothing. One that fell asleep
// in the step, or that Enter told Box3D something of and the step then left
// alone (a static body that code moved), is only marked: Leave asks Box3D
// where it is, if its component doesn't say so already.
//
// Any other body wasn't awake for the step, and nothing was done to it this
// tick: it's as the last step that noted it left it, which its component says
// since that tick's Leave. Every body that's awake for a step is in the step's
// move events, the ones that fall asleep in it too, and nothing code writes
// reaches Box3D but through Enter.
typedef struct left {
    int64_t id;         // The body, with its generation
    float place[PLACE]; // Its place and speeds, as its component keeps them, if it's awake
    float sleep_time;   // How long Box3D has seen it still, if it's awake
    bool awake;         // Still awake after the step
    bool sent;          // Its speeds are the ones it was sent at (SENT)
} left;

static left *lefts;
// Which step noted each body in `lefts`: `stepped`'s, or it's an older one's
// and the last step says nothing of the body. Apart from `lefts`, as it's all
// Leave reads of such a body, which is most of them.
static uint32_t *left_steps;
static uint32_t left_room;
static uint32_t stepped; // Steps taken, by any world: the last one's number
// ...and where the last step noted any, a bit for every 64 indices: Leave asks it of the span of a run's bodies
// before it reads a row of the run (said_between; kept.inc, By span)
static uint64_t *said_bits;
static uint32_t said_words;
static int share_from = SHARED_BODIES; // A step with this many bodies awake is shared out
static bool narrow;   // Worlds solve 4 contacts at a time, though the CPU can 8
static int32_t shared_steps;
static int32_t restores;
static int32_t turns;         // ...and the states that were still in an arena, with nothing to copy (b3t_turns)
static int32_t rebuilds;      // ...of both, the ones a question asked for (b3t_rebuild)
// Whether a body's mass may be other than Weigh left it (controls.inc): Box3D worked one out again from its
// shapes (b3GetMassUpdates, box3d/CHANGES.md), or C's world is another state than the one the last step in this arena
// left, made or restored, which is a state some other tick left. Each counts here; Weigh looks again at every body
// whose mass is set where the count isn't what it was at the last step.
static uint64_t masses_moved(void)
{
    return on->masses + b3GetMassUpdates() - masses_from + on->made;
}

// What was found of the state in one arena says nothing of another's: `version` with which one it is
static uint64_t in_line(const uint64_t version)
{
    const uint64_t number = (uint64_t)(on - lines);
    return purr_hash_more(version, &number, sizeof number);
}
static bool measuring; // No clock is read otherwise
static bool checking;  // Every committed resident page is compared with the live arena
static bool always;    // ...and sparse commits are tried whatever is awake
static bool wholly;    // Every arena page is marked, though the commit could be sparse
static bool comparing = true; // A commit keeps the marked pages that didn't change (b3t_compare)
static uint64_t blocks_copied; // Arena pages the commits copied (b3t_copied)
static uint64_t blocks_marked; // ...and the ones Box3D marked for them, which a commit compares (b3t_marked)
static int32_t images_whole;
static uint64_t digests; // A running hash of every digest committed (b3t_image_hash)
static int32_t images_in_parts;
static uint64_t step_ns;
static uint64_t image_ns; // Resident restore and commit time; the measurement API keeps its old name
static uint64_t blocks_changed; // Arena pages marked as touched in measured commits, even if their bytes stayed the same
static uint64_t blocks_in_all; // Arena pages in use at those commits
static uint64_t counting_ns; // What the optional full-arena check took, which no match pays

// ---------------------------------------------------------------------------
// Box3D's tasks are the tick's (purr/jobs.h)

static void *enqueue(b3TaskCallback *task, void *context, void *user, const char *name)
{
    (void)user;
    (void)name;
    if (shared) {
        const purr_job job = purr_job_start(task, context);
        return job ? (void *)(uintptr_t)job : NULL; // NULL: it ran already
    }
    task(context);
    return NULL;
}

static void finish(void *task, void *user)
{
    (void)user;
    purr_job_wait((purr_job)(uintptr_t)task);
}

// Box3D's workers wait for each stage of a step in a loop, which on the web
// holds a core for as long as it goes on. One that has waited long sleeps
// until the next stage is given (solver.c, where they're called from), on the
// threads that can (purr/jobs.h).
bool b3t_stage_sleep(const uint32_t *bits, const uint32_t seen)
{
    return purr_job_sleep(bits, seen);
}

void b3t_stage_wake(const uint32_t *bits)
{
    purr_job_wake(bits);
}

// Whether this thread is cooking a mesh (cook_mesh): what Box3D allocates is the system's then, as its scratch is.
// Cooking a mesh takes several times what it makes, which can be more than the arena has, and only what it made is
// kept, copied into the arena.
static PURR_THREAD_LOCAL bool cooking;

// Everything Box3D keeps between steps comes from the arena (purr/resident.h);
// its scratch is the system's (b3AllocScratch). The alignment Box3D asks for
// is 32, which the arena's least, 64, has.
static void *allocate(const size_t size, const int32_t alignment)
{
    (void)alignment;
    if (cooking) return b3AllocScratch(size);
    return purr_arena_alloc(arena, size);
}

static void release(void *memory, const size_t size)
{
    if (cooking) {
        b3FreeScratch(memory, size);
        return;
    }
    // The array may have been changed before it grew or was destroyed. The
    // touch pass only sees its replacement; snapshots still need these bytes
    // restored when their pages are brought back.
    purr_arena_touch(arena, memory, size);
    purr_arena_free(arena, memory, size);
}

static void touched(void *context, const void *memory, const size_t size)
{
    (void)context;
    purr_arena_touch(arena, memory, size);
}

static void touched_all(void *context)
{
    (void)context;
    // But the meshes and terrains: megabytes nothing writes once they're there, which a world with most of its
    // bodies awake would otherwise compare with the match's every tick
    const void *bytes;
    for (int i = 0, size; (size = b3World_GeometryAt(live.id, i, &bytes)) > 0; i++) purr_arena_keep(arena, bytes, (size_t)size);
    // ...and room nothing was ever written in, which a peak of contacts leaves megabytes of: the array doubled
    int64_t room;
    for (int i = 0; (room = b3World_RoomAt(live.id, i, &bytes)) >= 0; i++) {
        const size_t part = (size_t)(-(intptr_t)bytes & (PURR_ARENA_PAGE - 1)); // Its first page holds what's in use too
        if (room > (int64_t)part) purr_arena_keep(arena, (const uint8_t *)bytes + part, (size_t)room - part);
    }
    purr_arena_touch_all(arena);
}

static void pack_state(void *context, const purr_resident *r, purr_writer *w);
static bool unpack_state(void *context, purr_resident *r, purr_reader *rd, uint32_t size);
static void relink_arena(void *context, purr_arena *a);
static uint32_t state_cuts(void *context, const uint8_t *bytes, uint32_t size, uint32_t *cuts, uint32_t most);
static bool shorten_state(void *context, const uint8_t *bytes, uint32_t size, purr_writer *w);
static bool lengthen_state(void *context, purr_reader *rd, purr_writer *w);
static void commit(purr_resident *state);

// What Box3D's world may take: its collision geometry (geometry_room), and 32 MiB for the bodies, their contacts and
// the broad phase. It's reserved, and costs the memory a match uses of it. On a desktop it's the most any
// game's can be, so a build that needs more takes over the arena of the one before it (a hot reload). On a phone, whose
// system may give a program few addresses, and on the web, whose memory grows by this much once and is backed as it's
// written, it's what this game's needs: neither takes a build over at its address.
enum { ARENA_REST = 32 << 20, GEOMETRY_LEAST = BOX3D_GEOMETRY_LEAST << 20, GEOMETRY_CAP = BOX3D_GEOMETRY_MOST << 20 };
static int32_t geometry_built(void)
{
    // What the build counted in the game's own colliders, the same on every machine that plays it (codegen.c,
    // gen_collision_room), and never less than a match of any game has
    const uint32_t built = purr_collision_room();
    return built > (uint32_t)GEOMETRY_CAP ? GEOMETRY_CAP : built < (uint32_t)GEOMETRY_LEAST ? GEOMETRY_LEAST : (int32_t)built;
}
static uint32_t arena_bytes(void)
{
#if defined(__wasm__) || defined(__ANDROID__) || defined(__ENVIRONMENT_IPHONE_OS_VERSION_MIN_REQUIRED__)
    return (uint32_t)geometry_built() + ARENA_REST;
#else
    return (uint32_t)GEOMETRY_CAP + ARENA_REST;
#endif
}

// A fresh joining process unpacks a world before it runs any tick. Its
// reader must know the kind then, as must a newly loaded game's library.
__attribute__((constructor)) static void register_state(void)
{
    const purr_resident_kind k = {.name = RESIDENT_KIND, .arena_bytes = arena_bytes(), .pack = pack_state, .unpack = unpack_state, .relink = relink_arena,
                                  .cuts = state_cuts, .shorten = shorten_state, .lengthen = lengthen_state};
    kind = purr_resident_register(&k);
}

static void turn_to(purr_arena *a)
{
    if (a == arena) return;
    const uint64_t masses = b3GetMassUpdates();
    on->masses += masses - masses_from;
    masses_from = masses;
    arena = a;
    on = &lines[purr_arena_number(a)];
}

// The arena is taken the first time anything needs it.
static void ready(void)
{
    if (arena) return;
    register_state(); // Again, as the build's count may have been said after this file's constructor ran
    b3SetAllocator(allocate, release);
    b3SetTouchHooks(touched, touched_all, NULL);
    turn_to(purr_resident_arena(kind)); // Which relinks a world another build left in it
}

// As many workers as the tick has threads: a world steps the same with any.
static int workers_now(void)
{
    const uint32_t threads = purr_job_threads();
    return threads > B3_MAX_WORKERS ? B3_MAX_WORKERS : (int)threads;
}

// The world's struct is Box3D's, outside the arena: a commit copies it into
// the arena's block for it, and a restore copies it back (b3World_StructSave,
// b3World_StructLoad) and links it to this build's scratch and callbacks.
static void save_struct(void)
{
    arena_user *u = purr_arena_user(arena);
    if (!u->struct_offset) {
        void *block = purr_arena_alloc(arena, (size_t)b3World_StructSize());
        u->struct_offset = (uint32_t)((uint8_t *)block - (uint8_t *)u);
    }
    u->magic = ARENA_MAGIC;
    u->world_id = live.id.index1 - 1;
    u->workers = live.workers;
    void *block = (uint8_t *)u + u->struct_offset;
    b3World_StructSave(live.id, block);
    purr_arena_touch(arena, block, (size_t)b3World_StructSize());
}

// `others`: some of its pages came from ones another arena made, and what points there points here from now on. The struct
// goes back into the arena's block with that, as it's read again each time C's world returns here.
static void load_struct(const bool others)
{
    const arena_user *u = purr_arena_user_read(arena);
    if (u->magic != ARENA_MAGIC || !u->struct_offset) {
        fprintf(stderr, "Box3D: the arena has no world to take over\n");
        abort();
    }
    live.id = b3World_StructLoad(u->world_id, (const uint8_t *)u + u->struct_offset);
    if (others) {
        purr_arena_range from[PURR_ARENAS_MOST];
        b3MovedRange moved[PURR_ARENAS_MOST];
        const uint32_t count = purr_arena_others(arena, from);
        for (uint32_t i = 0; i < count; i++) moved[i] = (b3MovedRange){from[i].base, purr_arena_page_at(arena, 0), from[i].bytes};
        b3World_Rebase(live.id, moved, (int)count);
        b3World_StructSave(live.id, (uint8_t *)(uintptr_t)u + u->struct_offset);
    }
    live.made = true;
    live.workers = u->workers;
    b3World_Relink(live.id, enqueue, finish, NULL);
    if (narrow) b3World_EnableSSE2Fallback(live.id, true);
    if (always) b3World_SetSnapshotAwakeShare(live.id, 1);
}

static bool faults_stop; // numbers.inc
static int fault(const char *condition, const char *file, int line);

// A fresh world in an empty arena
static void make(const int workers)
{
    ready();
    b3WorldDef def = b3DefaultWorldDef();
    def.workerCount = (uint32_t)workers;
    def.enqueueTask = enqueue;
    def.finishTask = finish;
    if (!faults_stop) b3SetAssertFcn(fault);
    live.id = b3CreateWorld(&def);
    if (narrow) b3World_EnableSSE2Fallback(live.id, true);
    if (always) b3World_SetSnapshotAwakeShare(live.id, 1);
    live.made = true;
    live.workers = workers;
    live.stamp = 0;
    live.chain = 0;
}

// C has no world: whatever arena the last one was in keeps its state, or is emptied by who calls this
static void unmake(void)
{
    if (live.made) b3World_Abandon(live.id);
    live.made = false;
    live.stamp = 0;
    live.chain = 0;
}

// C's world is the state `r` names, with the struct and scratch to go with it, in the arena that has it or else restored
// into one. An `r` with no pages is a match that starts: an empty world.
static void restore_state(const purr_resident *r)
{
    ready();
    if (live.made && !r->pages && r->stamp == 0 && live.stamp == 0 && purr_arena_pages(arena) > 1) {
        // An empty match's world with nothing committed yet is the one there is: a match's first tick
        return;
    }
    // By the pages' identity too: two runs of one state have other bytes in the arena. And by the stamp, which isn't
    // in them: two states of the same pages can have other stamps
    purr_arena *const to = purr_resident_arena_for(kind, r);
    const bool there = r->pages && purr_arena_stamp(to) == r->stamp && purr_arena_is(to, r);
    if (there && to == arena && live.made && live.stamp == (int64_t)r->stamp) return;
    const uint64_t began = measuring ? purr_time_now_ns() : 0;
    turn_to(to);
    if (!r->pages) {
        on->made++;
        unmake();
        purr_resident none = {0};
        purr_arena_restore(arena, &none); // Empty: nothing the world handed out is anyone's
        make(workers_now());
    } else {
        bool others = false;
        if (there) {
            turns++;
        } else {
            on->made++;
            others = purr_arena_restore(arena, r);
            restores++;
        }
        load_struct(others);
        live.stamp = (int64_t)purr_arena_stamp(arena);
        live.chain = (uint64_t)live.stamp;
        if (live.workers != workers_now()) { // Another count of threads than the state was stepped with: it steps the same
            b3World_SetWorkerCount(live.id, workers_now());
            live.workers = workers_now();
        }
    }
    if (measuring) image_ns += purr_time_now_ns() - began;
}

static b3BodyId body_of(const world *w, const int64_t id)
{
    return (b3BodyId){(int32_t)(uint32_t)id, (uint16_t)(w->id.index1 - 1), (uint16_t)((uint64_t)id >> 32)};
}

static b3ShapeId shape_of(const world *w, const int64_t id)
{
    return (b3ShapeId){(int32_t)(uint32_t)id, (uint16_t)(w->id.index1 - 1), (uint16_t)((uint64_t)id >> 32)};
}

// A body's or a shape's handle without its world, which is C's live world
// after the match's resident state has been restored into it.
static int64_t handle(const int32_t index1, const uint16_t generation)
{
    return (int64_t)((uint64_t)(uint32_t)index1 | (uint64_t)generation << 32);
}

// More room in an array that doubles, for one more element.
static void *grown(void *array, const int32_t count, int32_t *room, const size_t size)
{
    if (count < *room) return array;
    const int32_t more = *room ? *room * 2 : 64;
    array = purr_realloc(array, (size_t)*room * size, (size_t)more * size);
    *room = more;
    return array;
}

// For Enter: the runs of bodies that count as written this tick, though nothing wrote them (changed.inc)
static void touch_wrong(purr_rows *rows, const physics *p);

#include "kept.inc"
static void starts_open(void); // starts.inc
static void start_ahead(int64_t on, b3BodyId id);
static void keep_starts(const world *w);

// Something done to the tick's world, into its stamp: what, and with what.
// Everything that changes the world says so here, or two worlds that differ
// would go by one stamp.
static void note(const char what, const void *with, const size_t size)
{
    active->chain = purr_hash_more(purr_hash_more(active->chain, &what, 1), with, size);
}

static b3Vec3 vec(const purr_float3 v)
{
    return (b3Vec3){v.x, v.y, v.z};
}

static purr_float3 float3(const b3Vec3 v)
{
    return (purr_float3){v.x, v.y, v.z};
}

static bool same(const purr_float3 a, const purr_float3 b)
{
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

static bool none(const purr_float3 v)
{
    return v.x == 0 && v.y == 0 && v.z == 0;
}

static bool same_turn(const purr_quaternion a, const purr_quaternion b)
{
    return a.value.x == b.value.x && a.value.y == b.value.y && a.value.z == b.value.z && a.value.w == b.value.w;
}

static purr_quaternion turn(const b3Quat q)
{
    return (purr_quaternion){{q.v.x, q.v.y, q.v.z, q.s}};
}

// A rotation Box3D takes: what code wrote, of length 1. One that's that
// already goes as it is, so a body's rotation reads back as it was written.
static b3Quat quat(const purr_quaternion q)
{
    const b3Quat as_written = {{q.value.x, q.value.y, q.value.z}, q.value.w};
    if (b3IsValidQuat(as_written)) return as_written;
    const float size = b3DotQuat(as_written, as_written);
    if (size - size == 0) return b3NormalizeQuat(as_written);
    // Its size is past a float's: a turn even so, unless a number in it isn't one
    const b3Quat less = {{q.value.x * 1e-20f, q.value.y * 1e-20f, q.value.z * 1e-20f}, q.value.w * 1e-20f};
    const float lesser = b3DotQuat(less, less);
    return lesser - lesser == 0 ? b3NormalizeQuat(less) : b3Quat_identity;
}

#include "numbers.inc"

// A shape that isn't turned, as a box and a capsule are by default: made as it
// was before a shape could be turned, to the bit. A rotation of nothing adds
// +0 where an offset has -0, which a capsule's centers would show.
static bool unturned(const purr_quaternion q)
{
    return q.value.x == 0 && q.value.y == 0 && q.value.z == 0 && q.value.w == 1;
}

// A box as Box3D has one: its hull, `size` across around `offset`, turned by
// its rotation around that.
static b3BoxHull box_hull(const box *s)
{
    const float x = 0.5f * s->size.x, y = 0.5f * s->size.y, z = 0.5f * s->size.z;
    if (unturned(s->rotation)) return b3MakeOffsetBoxHull(x, y, z, vec(s->offset));
    return b3MakeTransformedBoxHull(x, y, z, (b3Transform){vec(s->offset), quat(s->rotation)});
}

// A capsule stands along its body's y, `height` from end to end, as Unity's
// does: its two centers are a radius in from each, either side of `offset`,
// along its y turned by its rotation. One no higher than it's wide is a
// sphere.
static b3Capsule capsule_of(const capsule *s, const float radius)
{
    const float half = 0.5f * s->height - radius;
    const float reach = half > 0 ? half : 0;
    if (unturned(s->rotation)) {
        return (b3Capsule){{s->offset.x, s->offset.y - reach, s->offset.z}, {s->offset.x, s->offset.y + reach, s->offset.z}, radius};
    }
    const b3Vec3 along = b3RotateVector(quat(s->rotation), (b3Vec3){0, reach, 0});
    return (b3Capsule){b3Sub(vec(s->offset), along), b3Add(vec(s->offset), along), radius};
}

// ---------------------------------------------------------------------------
// The tick's world

bool b3t_open(purr_resident *state)
{
    // A tick starts here. The last one's new bodies each have their entity: Own takes all that Enter made
    if (made_taken != made_count) {
        fprintf(stderr, "Box3D: %d bodies made last tick have no entity\n", (int)(made_count - made_taken));
        abort();
    }
    made_count = made_taken = 0;
    sleep_count = 0;
    nudge_count = 0;
    waiter_count = 0;
    synced_count = 0;
    parted_count = 0;
    parteds_sorted = false;
    touch_count = 0;
    retyped = settings_moved = weights_moved = false;
    clear_wheels();
    starts_open();
    restore_state(state);
    live.chain = (uint64_t)live.stamp;
    active = &live;
    return true;
}

static void part_body(b3BodyId id); // pairs.inc

// A part's shapes go, each by itself: its entity was destroyed, and its body's
// wasn't. What rested on one wakes, as Box3D does for a shape that goes.
void b3t_gone_shapes(const int64_t *shapes, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        const b3ShapeId id = shape_of(active, shapes[i]);
        if (!b3Shape_IsValid(id)) continue; // Gone already, with its body
        const b3BodyId on = b3Shape_GetBody(id);
        parteds = grown(parteds, parted_count, &parted_room, sizeof *parteds);
        parteds[parted_count++] = (parted){shapes[i], handle(on.index1, on.generation), 0};
        b3DestroyShape(id, true);
        note('h', &shapes[i], sizeof shapes[i]);
    }
}

// The shapes on a body, for the system that's about to remove it to ask of
// each whether it's a part's: how many, and then each (b3t_body_shape).
static b3ShapeId *listed;
static int32_t listed_count;
static int32_t listed_room;

int32_t b3t_body_shapes(const int64_t body)
{
    listed_count = 0;
    const b3BodyId id = body_of(active, body);
    if (!b3Body_IsValid(id)) return 0;
    const int count = b3Body_GetShapeCount(id);
    while (listed_room < count) listed = grown(listed, listed_room, &listed_room, sizeof *listed);
    listed_count = b3Body_GetShapes(id, listed, count);
    return listed_count;
}

int64_t b3t_body_shape(const int32_t index)
{
    if (index < 0 || index >= listed_count) return 0;
    return handle(listed[index].index1, listed[index].generation);
}

void b3t_gone(const int64_t *bodies, const int32_t count, const bool per_body)
{
    for (int32_t i = 0; i < count; i++) {
        const b3BodyId id = body_of(active, bodies[i]);
        if (!b3Body_IsValid(id)) continue;
        if (per_body) part_body(id); // Whose each of its shapes was is asked after the step (pairs.inc)
        b3DestroyBody(id);
        note('g', &bodies[i], sizeof bodies[i]);
    }
}

// A copy of a body another shard owns near this one's border (a ghost's, in
// a sharded world), of the body's type, where the body's owner last had it and
// as fast: a dynamic one as heavy as the body, so what runs into it here moves
// as it would into the body. What it does in a step is no one's: it's put
// back each tick, and the body's own shard works out what's done to it, with
// a copy of what did it. Made when `id` is 0, and moved when it isn't; its
// id, or 0 when it's gone. A copy at rest is left as it is, so what rests
// against it can sleep.
int64_t b3t_copy(const int64_t id, const body *b)
{
    world *w = active;
    body mended = {0};
    if (!numbers_good(b)) { // What its own shard's Enter refuses, and says, in the same tick
        memcpy(&mended, b, BODY_BYTES); // No more: `b` is the game's own Body, which ends there in most
        mend_numbers(&mended, NULL);
        b = &mended;
    }
    const b3BodyType type = b->type == b3_staticBody ? b3_staticBody : b->type == b3_kinematicBody ? b3_kinematicBody : b3_dynamicBody;
    if (id == 0) {
        b3BodyDef def = b3DefaultBodyDef();
        def.type = type;
        def.position = b3ToPos(vec(b->position));
        def.rotation = quat(b->rotation);
        if (type != b3_staticBody) {
            def.linearVelocity = vec(b->velocity);
            def.angularVelocity = vec(b->angular_velocity);
        }
        if (type == b3_dynamicBody) {
            def.gravityScale = b->gravity_scale;
            def.linearDamping = b->linear_damping;
            def.angularDamping = b->angular_damping;
        }
        const b3BodyId made = b3CreateBody(w->id, &def);
        const int64_t copy = handle(made.index1, made.generation);
        note('c', &copy, sizeof copy);
        note('c', b, BODY_BYTES);
        return copy;
    }
    const b3BodyId at = body_of(w, id);
    if (!b3Body_IsValid(at)) return 0;
    const b3Pos was = b3Body_GetPosition(at);
    const b3Pos now = b3ToPos(vec(b->position));
    const b3Quat turned = b3Body_GetRotation(at), turn = quat(b->rotation);
    if (memcmp(&was, &now, sizeof now) != 0 || memcmp(&turned, &turn, sizeof turn) != 0) b3Body_SetTransform(at, now, turn);
    if (type != b3_staticBody) {
        const b3Vec3 v = b3Body_GetLinearVelocity(at), want = vec(b->velocity);
        if (memcmp(&v, &want, sizeof v) != 0) b3Body_SetLinearVelocity(at, want);
        const b3Vec3 spin = b3Body_GetAngularVelocity(at), spun = vec(b->angular_velocity);
        if (memcmp(&spin, &spun, sizeof spin) != 0) b3Body_SetAngularVelocity(at, spun);
    }
    note('m', &id, sizeof id);
    note('m', b, BODY_BYTES);
    return id;
}

// The box a body's shapes cover, in the world (Span): zeros for one that's gone
typedef struct span {
    purr_float3 lo;
    purr_float3 hi;
} span;

span b3t_span(const int64_t id)
{
    span out = {{0}, {0}};
    const b3BodyId at = body_of(active, id);
    if (!b3Body_IsValid(at)) return out;
    const b3AABB box = b3Body_ComputeAABB(at);
    out.lo = (purr_float3){box.lowerBound.x, box.lowerBound.y, box.lowerBound.z};
    out.hi = (purr_float3){box.upperBound.x, box.upperBound.y, box.upperBound.z};
    return out;
}

void b3t_drop_copy(const int64_t id)
{
    const b3BodyId at = body_of(active, id);
    if (!b3Body_IsValid(at)) return;
    part_body(at);
    b3DestroyBody(at);
    note('d', &id, sizeof id);
}

static void rests_forget(void); // shapes.inc

// For a host, and for tests: C's worlds go, as when a program starts, and the
// hulls kept at rest (shapes.inc, rests). Matches lose nothing, as their state
// is their own.
void b3t_forget(void)
{
    b3SetLengthUnitsPerMeter(1.0f);
    rests_forget();
    if (arena) {
        unmake();
        purr_resident_arenas_drop(kind);
        turn_to(purr_resident_arena(kind));
    }
    active = NULL;
    made_count = made_taken = 0;
    sleep_count = 0;
    nudge_count = 0;
    waiter_count = 0;
    slept = false;
    synced_count = 0;
    parted_count = 0;
    parteds_sorted = false;
    touch_count = 0;
    retyped = false;
    digests = 0;
    memset(kept_runs, 0, sizeof kept_runs); // And what was kept of runs with nothing to do (kept.inc)
    memset(kept_places, 0, sizeof kept_places);
    memset(kept_spans, 0, sizeof kept_spans);
    memset(places_left, 0, sizeof places_left);
    spans_left = 0;
    blocks_marked = 0;
    kept_clock = 0;
    kept_left = 0;
    kept_left_alone = 0;
    kept_gone = 0;
    filter_rows_read = 0;
    ticks_followed = 0;
    runs_passed = 0;
    copy_passes = 0;
}

// For tests: how many ticks went through the bodies for the ones other shards own (CopyBodies, which says so
// here) since C's worlds were last forgotten. In a world that isn't sharded that's none: every body is its own.
void b3t_copy_pass(void)
{
    __atomic_fetch_add(&copy_passes, 1, __ATOMIC_RELAXED);
}

int32_t b3t_copy_passes(void)
{
    return __atomic_load_n(&copy_passes, __ATOMIC_RELAXED);
}

// For tests: off, every system goes through every run, as it did before any was kept (kept.inc): a match has to
// come out the same either way. And how many runs were left alone since C's worlds were last forgotten.
void b3t_keep(const bool on)
{
    keeping = on;
}

int32_t b3t_kept(void)
{
    return __atomic_load_n(&kept_left, __ATOMIC_RELAXED) + kept_left_alone;
}

// For tests: how many runs a system that keeps them went through all the same, since then: a run that was
// written, or one it hadn't seen. In a world at rest that's none.
int32_t b3t_looked(void)
{
    return __atomic_load_n(&kept_gone, __ATOMIC_RELAXED);
}

// For tests: how many rows of CollisionFilter ApplyFilters read since then (shapes.inc). In a tick in which no
// filter was written and no shape made, none.
int64_t b3t_filter_rows(void)
{
    return filter_rows_read;
}

// For tests: how many runs of bodies Leave left unread since then, the step having said nothing of a body
// between the run's lowest and its highest (kept.inc, By span).
int32_t b3t_leaves_left(void)
{
    return __atomic_load_n(&spans_left, __ATOMIC_RELAXED);
}

// For tests: how many pages of the physics world Box3D marked for the commits since then, which is what a commit
// compares with the match's (the ones that differ are copied: b3t_copied).
uint64_t b3t_marked(void)
{
    return blocks_marked;
}

// For tests: the worlds made from here on solve 4 contacts at a time, as a CPU
// without AVX2 does, where this one would solve 8. They step the same world.
void b3t_narrow(const bool on)
{
    narrow = on;
}

// For tests: every committed resident page is compared with the live arena.
// One byte apart ends the program, saying where Box3D wrote without a mark.
// With `whenever`, worlds made from here on try sparse marks even when most
// bodies are awake, where they'd normally mark the whole arena: more for the
// check to see.
void b3t_check(const bool on, const bool whenever)
{
    checking = on;
    always = on && whenever;
}

// For tests: the arena is marked whole where its commits could be sparse.
// The match's resident state has to be the same either way, which a match
// played both ways says.
void b3t_whole(const bool on)
{
    wholly = on;
}

// For tests: a commit copies every page Box3D marked, as every commit
// did, where it keeps the ones that didn't change. The match's state has to be
// the same either way.
void b3t_compare(const bool on)
{
    comparing = on;
}

// For tests: how many arena pages the commits copied into a match since the
// program started. What a commit copies, every snapshot of that tick keeps and
// a rollback across it copies back.
uint64_t b3t_copied(void)
{
    return blocks_copied;
}

// For tests: a step is shared out over the tick's threads from this many
// bodies awake, where it takes hundreds for that to pay. None is the usual.
void b3t_share_from(const int32_t bodies)
{
    share_from = bodies > 0 ? bodies : SHARED_BODIES;
}

// How many resident commits marked the whole arena, and how many used sparse
// marks, since the program started: tests read it to see they test both.
void b3t_images(int32_t *whole, int32_t *in_parts)
{
    *whole = images_whole;
    *in_parts = images_in_parts;
}

// For tests: a hash of every digest the ticks' worlds committed, in order,
// since the program started or b3t_forget: what Box3D's state was at each
// tick, apart from everything else a match holds. 0 before any.
uint64_t b3t_image_hash(void)
{
    return digests ? purr_hash_end(digests) : 0;
}

// How many steps were shared out over threads, and how many times another
// resident state was restored or received: what tests and benchmarks read.
int32_t b3t_shared_steps(void)
{
    return shared_steps;
}

int32_t b3t_restores(void)
{
    return restores;
}

// ...and how many were still in an arena, which is to go there and copy nothing
int32_t b3t_turns(void)
{
    return turns;
}

// ...and of those, how many were for a question asked of a state C had no
// world at (b3t_rebuild).
int32_t b3t_rebuilds(void)
{
    return rebuilds;
}

// Where a tick's time goes, for a benchmark that asks: Box3D's own step, and
// resident restores and commits (including marks and digest). Nanoseconds
// since the last call; the first starts measuring. The second output keeps
// its old image name.
void b3t_measure(uint64_t *step, uint64_t *image)
{
    measuring = true;
    *step = step_ns;
    *image = image_ns;
    step_ns = 0;
    image_ns = 0;
}

// Arena pages touched by commits since the last call, and the pages in use
// at those commits. A touched page is copied even if its bytes stayed the
// same. `took` is the optional full-arena check's nanoseconds, to take off a
// measured tick; no match pays it.
void b3t_measure_blocks(uint64_t *changed, uint64_t *in_all, uint64_t *took)
{
    *took = counting_ns;
    counting_ns = 0;
    *changed = blocks_changed;
    *in_all = blocks_in_all;
    blocks_changed = 0;
    blocks_in_all = 0;
}

// ---------------------------------------------------------------------------
// Bodies and shapes

// A body that's asleep is awake from here on, with all of what it fell asleep
// with. The snapshot tracking follows it (box3d/CHANGES.md): what wakes is
// marked, and untouched resident pages stay shared.
static void wake(const b3BodyId id)
{
    if (b3Body_GetType(id) != b3_staticBody && !b3Body_IsAwake(id)) b3Body_SetAwake(id, true);
}

// Box3D moves a sleeping body and leaves it asleep, hanging where it was put,
// and leaves asleep what rested on a body that's moved from under it. Code has
// no other way to say a body should wake than to move it, so a body that's
// moved is awake, and so is what it touched. It follows from the move, which
// is what's noted. A step doesn't see whether a static body has come to touch
// one that's asleep, so what's near it wakes too, as in Box2D: a wall that's
// moved on, tick after tick, pushes what lies in its way.
static void wake_moved(const b3BodyId id)
{
    static b3ContactData *touching;
    static int room;
    wake(id);
    if (b3Body_GetType(id) == b3_staticBody) {
        b3World *in = b3GetWorld(id.world0);
        for (int key = b3GetBodyFullId(in, id)->headContactKey; key != B3_NULL_INDEX;) {
            const b3Contact *near = b3Array_Get(in->contacts, key >> 1);
            const int other = near->edges[(key & 1) ^ 1].bodyId;
            key = near->edges[key & 1].nextKey;
            wake(b3MakeBodyId(in, other));
        }
        return;
    }
    const int most = b3Body_GetContactCapacity(id);
    if (most == 0) return;
    if (most > room) {
        touching = purr_realloc(touching, (size_t)room * sizeof *touching, (size_t)most * sizeof *touching);
        room = most;
    }
    const int count = b3Body_GetContactData(id, touching, most);
    for (int i = 0; i < count; i++) {
        const b3BodyId one = b3Shape_GetBody(touching[i].shapeIdA);
        const bool own = one.index1 == id.index1 && one.generation == id.generation;
        wake(own ? b3Shape_GetBody(touching[i].shapeIdB) : one);
    }
}

static void push_later(const body *b)
{
    if (nudge_count == nudge_room) {
        const int32_t room = nudge_room ? nudge_room * 2 : 64;
        nudges = purr_realloc(nudges, (size_t)nudge_room * sizeof *nudges, (size_t)room * sizeof *nudges);
        nudge_room = room;
    }
    nudges[nudge_count++] = (nudge){b->id, b->impulse, b->angular_impulse};
}

// A body's component into Box3D: made, if it's new, or else what code wrote
// into it since the last step. Whether it was made.
static bool sync_body(body *b)
{
    const world *w = active;
    if (b->step_sleep_time < 0) b->step_sleep_time = 0; // First attachment starts its sleep clock
    if (b->weighed & WEIGHED_EARLY) {
        b->weighed &= (uint8_t)~WEIGHED_EARLY;
        b->step_angular_velocity = (purr_float3){0, 0, 0};
    }
    const body was = *b;
    uint16_t did = 0; // What was done, a bit each
    b3BodyId id;
    // The speeds that are only how fast it was sent (SENT), and that code didn't write another over since
    const bool sent = (b->weighed & SENT) != 0;
    const bool goes_as_sent = sent && same(b->velocity, b->step_velocity);
    const bool turns_as_sent = sent && same(b->angular_velocity, b->step_angular_velocity);
    if (b->id == 0) {
        b3BodyDef def = b3DefaultBodyDef();
        def.type = (b3BodyType)b->type;
        def.position = b3ToPos(vec(b->position));
        def.rotation = quat(b->rotation);
        if (!goes_as_sent || b->type != b3_kinematicBody) def.linearVelocity = vec(b->velocity);
        if (!turns_as_sent || b->type != b3_kinematicBody) def.angularVelocity = vec(b->angular_velocity);
        def.linearDamping = b->linear_damping;
        def.angularDamping = b->angular_damping;
        def.gravityScale = b->gravity_scale;
        def.isBullet = b->bullet;
        // Spawned asleep: it's made so, by itself, and is there for the others to rest on or run into. A
        // static body is neither asleep nor awake
        if (b->type == b3_staticBody) b->asleep = false;
        def.isAwake = !b->asleep;
        id = b3CreateBody(w->id, &def);
        if (!b->asleep && b->step_sleep_time > 0.0f && b->type != b3_staticBody) {
            b3World *bw = b3GetWorld(id.world0);
            b3Body *bd = b3GetBodyFullId(bw, id);
            bd->sleepTime = b->step_sleep_time;
        }
        b->id = handle(id.index1, id.generation);
        did |= 1u;
    } else {
        // What code wrote since the last step, and only that: a body nothing
        // touched stays as Box3D has it, asleep if it was
        id = body_of(w, b->id);
        if (!b3Body_IsValid(id)) return 0;
        // Another type first, so that a speed written with it is the new type's to have: a body that never
        // moved takes none. It's the one call here the sparse tracking doesn't follow (box3d/CHANGES.md), so the
        // next resident commit marks the whole arena. Box3D wakes the body, lets go of everything it touches, and finds
        // what still does in the step
        if (b->type != b->step_type) {
            // Mesh contacts require a static body. Keep the component and native
            // body in agreement if game code tries to make one move by type.
            if (b->type != b3_staticBody && b->step_type == b3_staticBody) {
                const int count = b3t_body_shapes(b->id);
                for (int i = 0; i < count; i++) {
                    if ((b3Shape_GetType(listed[i]) == b3_meshShape || b3Shape_GetType(listed[i]) == b3_heightShape)) { b->type = b3_staticBody; break; }
                }
            }
        }
        if (b->type != b->step_type) {
            // One let go of goes on as fast as it was sent, which Box3D has of it now, and turns from then on about
            // where its weight is: as fast as that went, as it was its place's speed while it was kinematic
            if (goes_as_sent) b3Body_SetLinearVelocity(id, vec(b->velocity));
            if (turns_as_sent) b3Body_SetAngularVelocity(id, vec(b->angular_velocity));
            // Box3D centers one that's kinematic on where it is. It says where its weight was (LocalCenterOf), as Unity's
            // keeps it, whose own is worked out again once it's let go
            if (b->step_type == b3_dynamicBody && b->type == b3_kinematicBody && b->automatic_center_of_mass) {
                const b3Vec3 center = b3Body_GetLocalCenter(id);
                b->center_of_mass = b3IsValidVec3(center) ? float3(center) : (purr_float3){0, 0, 0};
            }
            b3Body_SetType(id, (b3BodyType)b->type);
            if (goes_as_sent) {
                b3Vec3 goes = b3Body_GetLinearVelocity(id);
                if (b->step_type == b3_kinematicBody && b->type == b3_dynamicBody) {
                    const b3Vec3 center = wanted(b, b3_dynamicBody) & WEIGHED_CENTER ? vec(b->center_of_mass) : b3Body_GetLocalCenter(id);
                    goes = b3Add(goes, b3Cross(b3Body_GetAngularVelocity(id), b3RotateVector(b3Body_GetRotation(id), center)));
                    b3Body_SetLinearVelocity(id, goes);
                }
                b->velocity = float3(goes);
            }
            if (turns_as_sent) b->angular_velocity = float3(b3Body_GetAngularVelocity(id));
            b->weighed &= (uint8_t)~SENT;
            retyped = true;
            did |= 64u;
        }
        const bool own_speed = !goes_as_sent || !(b->weighed & SENT);
        const bool own_turn = !turns_as_sent || !(b->weighed & SENT);
        if (!same(float3(b3ToVec3(b3Body_GetPosition(id))), b->position) || !same_turn(turn(b3Body_GetRotation(id)), b->rotation)) {
            b3Body_SetTransform(id, b3ToPos(vec(b->position)), quat(b->rotation));
            wake_moved(id);
            did |= 2u;
        }
        if (own_speed && !same(float3(b3Body_GetLinearVelocity(id)), b->velocity)) {
            b3Body_SetLinearVelocity(id, vec(b->velocity));
            did |= 4u;
        }
        if (own_turn && !same(float3(b3Body_GetAngularVelocity(id)), b->angular_velocity)) {
            b3Body_SetAngularVelocity(id, vec(b->angular_velocity));
            did |= 8u;
        }
        // One that's out of the world (off.inc) is where it was put, and Box3D keeps no speed of it: what its
        // component says is what it comes back with, and so what the last step left
        if (!b3Body_IsEnabled(id)) {
            b->step_position = b->position;
            b->step_rotation = b->rotation;
            b->step_velocity = b->velocity;
            b->step_angular_velocity = b->angular_velocity;
        }
        // How it's to be, where that isn't what Box3D has: the same fields a body is made from
        if (b->gravity_scale != b->step_gravity_scale) {
            b3Body_SetGravityScale(id, b->gravity_scale);
            did |= 128u;
        }
        if (b->linear_damping != b->step_linear_damping) {
            b3Body_SetLinearDamping(id, b->linear_damping);
            did |= 256u;
        }
        if (b->angular_damping != b->step_angular_damping) {
            b3Body_SetAngularDamping(id, b->angular_damping);
            did |= 512u;
        }
        if (b->bullet != b->step_bullet) {
            b3Body_SetBullet(id, b->bullet);
            did |= 1024u;
        }
        // A body at rest that's to be another way is awake to be it: one that weighs on things again falls
        if (did & (128u | 256u | 512u | 1024u)) wake(id);
        // Asleep or awake, where code wrote another than the last step left. Waking is done here, and
        // Box3D wakes all of what the body fell asleep with. Sleeping waits for the step (put_to_sleep).
        // A body that's static, which it may just have been made, is neither, and reads so again
        if (b->asleep != b->step_asleep) {
            if (b3Body_GetType(id) == b3_staticBody) {
                b->asleep = false;
            } else {
                if (b->asleep) {
                    sleeps = grown(sleeps, sleep_count, &sleep_room, sizeof *sleeps);
                    sleeps[sleep_count++] = b->id;
                } else {
                    wake(id);
                }
                did |= 2048u;
            }
        }
    }
    if ((did & (2u | 64u)) && (b->type == b3_staticBody || b->step_type == b3_staticBody)) scenery_moved = 1;
    b->step_asleep = b->asleep; // What Leave makes of both, once the step has had its say
    b->step_type = b->type;
    b->step_gravity_scale = b->gravity_scale;
    b->step_linear_damping = b->linear_damping;
    b->step_angular_damping = b->angular_damping;
    b->step_bullet = b->bullet;
    // A body that was just made has no shape yet, so no weight, and an impulse would do nothing to it: the
    // ones it was spawned with wait for the step, which gives them once its shapes are on it (push_new). Those
    // of one that's there wait for what the tick does to its weight (PushBodies). Either way they're
    // given once, and noted here. One that's out of the world keeps its own for now (give_pushes)
    const bool is_new = did & 1u;
    const bool pushed = !(none(b->impulse) && none(b->angular_impulse));
    const bool out = pushed && !is_new && !b3Body_IsEnabled(id);
    if (out) push_waits(b->id);
    else if (pushed && !is_new) push_later(b);
    if (!out && !none(b->impulse)) {
        b->impulse = (purr_float3){0, 0, 0};
        did |= 16u;
    }
    if (!out && !none(b->angular_impulse)) {
        b->angular_impulse = (purr_float3){0, 0, 0};
        did |= 32u;
    }
    if (did) {
        note('b', &was, BODY_BYTES);
        note('d', &did, sizeof did);
    }
    return did & 1u;
}

// A run of bodies' fields, as the match keeps them: an array a field, a value
// a body (purr/rows.h).
typedef struct body_fields {
    const int32_t *id; // The low half of it, which a long is as two fields: the body's index, from 1
    const float *now[PLACE];  // Where its component says it is, and how fast
    const float *step[PLACE]; // ...and where the last step left it
    const float *push[PUSH];  // The impulses it's to be given
    const int32_t *type;      // How it's to be: its type,
    const int32_t *step_type; // ...which Box3D has as this,
    const float *set[SETTINGS];      // the three floats of its settings,
    const float *set_step[SETTINGS]; // ...which Box3D has as these,
    const int32_t *flags; // and whether it's a bullet, in the byte beside what Box3D has
} body_fields;

static body_fields fields_of(const purr_rows *rows)
{
    body_fields f;
    f.id = purr_rows_ints(rows, 0, offsetof(body, id));
    for (size_t k = 0; k < PLACE; k++) {
        f.now[k] = purr_rows_floats(rows, 0, NOW + k * sizeof(float));
        f.step[k] = purr_rows_floats(rows, 0, STEP + k * sizeof(float));
    }
    for (size_t k = 0; k < PUSH; k++) f.push[k] = purr_rows_floats(rows, 0, PUSHES + k * sizeof(float));
    f.type = purr_rows_ints(rows, 0, offsetof(body, type));
    f.step_type = purr_rows_ints(rows, 0, offsetof(body, step_type));
    for (size_t k = 0; k < SETTINGS; k++) {
        f.set[k] = purr_rows_floats(rows, 0, SET + k * sizeof(float));
        f.set_step[k] = purr_rows_floats(rows, 0, SET_STEP + k * sizeof(float));
    }
    f.flags = purr_rows_ints(rows, 0, FLAGS);
    return f;
}

// The byte that says whether a body is a bullet, and the one beside it that
// says what Box3D has, as the four bytes they're in read: apart, when the two
// aren't the same. And the same of the two bytes after them, which say whether
// it's asleep and what the last step left that as. The first byte of the four
// is the number's low one on every platform Purr builds for.
static inline uint32_t flags_apart(const int32_t flags)
{
    const uint32_t bits = (uint32_t)flags;
    return (bits ^ bits >> 8) & 0x00ff00ffu;
}

// What the last step left a body as, asleep or not, out of the same four
// bytes, and the four with both of the two that say so saying `asleep`.
static inline bool flags_step_asleep(const int32_t flags)
{
    return ((uint32_t)flags >> 24 & 0xffu) != 0;
}

static inline int32_t flags_left(const int32_t flags, const bool asleep)
{
    return (int32_t)(((uint32_t)flags & 0xffffu) | (asleep ? 0x01010000u : 0u));
}

// The bodies of a run are looked at this many at a time, a field after
// another, so that each comparison runs down one array and the C compiler does
// it for several bodies at once: a chunk's worth, which is what a run has.
enum { AT_ONCE = 2048 };

// Whether each of `count` bodies from `first` on is one code wrote to since
// the last step, or a new one: what Enter has something to do for.
static void written(const body_fields *f, const uint32_t first, const uint32_t count, uint8_t *restrict wrote)
{
    const int32_t *restrict id = f->id + first;
    for (uint32_t i = 0; i < count; i++) wrote[i] = id[i] == 0; // New: a body that was made has an index, from 1
    for (int k = 0; k < PLACE; k++) { // Moved, turned, pushed or spun
        const float *restrict now = f->now[k] + first;
        const float *restrict step = f->step[k] + first;
        for (uint32_t i = 0; i < count; i++) wrote[i] |= now[i] != step[i];
    }
    for (int k = 0; k < PUSH; k++) { // Nudged
        const float *restrict push = f->push[k] + first;
        for (uint32_t i = 0; i < count; i++) wrote[i] |= push[i] != 0;
    }
    // To be another way than Box3D has it
    const int32_t *restrict type = f->type + first;
    const int32_t *restrict step_type = f->step_type + first;
    for (uint32_t i = 0; i < count; i++) wrote[i] |= type[i] != step_type[i];
    for (int k = 0; k < SETTINGS; k++) {
        const float *restrict set = f->set[k] + first;
        const float *restrict set_step = f->set_step[k] + first;
        for (uint32_t i = 0; i < count; i++) wrote[i] |= set[i] != set_step[i];
    }
    const int32_t *restrict flags = f->flags + first;
    for (uint32_t i = 0; i < count; i++) wrote[i] |= flags_apart(flags[i]) != 0;
}

static void reserve_made(void)
{
    if (made_count == made_room) {
        const int32_t room = made_room ? made_room * 2 : 64;
        made = purr_realloc(made, (size_t)made_room * sizeof *made, (size_t)room * sizeof *made);
        made_room = room;
    }
}

static bool projecting;
void b3t_project_begin(void) { projecting = true; }

// Only the previous step belongs in the query world. Leave pending edits
// (including impulses) in the row for the regular Enter. New bodies will
// first participate then, so entering a sensor still raises Touched.
static void project_bodies(purr_rows *rows)
{
    const purr_entity *entities = purr_rows_entities(rows);
    for (uint32_t i = 0; i < purr_rows_count(rows); i++) {
        body pending;
        purr_rows_get(rows, 0, i, &pending);
        if (pending.step_sleep_time < 0) continue;
        body b = pending;
        b.position = b.step_position;
        b.rotation = b.step_rotation;
        b.velocity = b.step_velocity;
        b.angular_velocity = b.step_angular_velocity;
        b.asleep = b.step_asleep;
        b.type = b.step_type;
        b.bullet = b.step_bullet;
        b.gravity_scale = b.step_gravity_scale;
        b.linear_damping = b.step_linear_damping;
        b.angular_damping = b.step_angular_damping;
        b.impulse = b.angular_impulse = (purr_float3){0};
        if (!sync_body(&b)) continue;
        reserve_made();
        made[made_count++] = (new_body){.body = b.id, .entity = entities[i]};
        pending.id = b.id;
        purr_rows_set(rows, 0, i, &pending);
    }
}

// The system Enter: new bodies are made, and what code wrote into a body since
// the last step goes to Box3D. A body nothing wrote to costs these
// comparisons, and nothing else. It runs on one thread, its rows in order
// (it takes Physics to write), as what's done to the world is noted in order.
//
// The arrays are asked for once, before any body is written, though writing
// one may give the match other memory for a field than what was read: a body
// is looked at before it's written and never after, and the ones not yet
// written are the same in both.
//
// It's asked by chunk (purr/rows.h, By chunk) which bodies have anything
// written, and a chunk with none is kept (kept.inc), by what its bodies'
// fields hold: whether a body has something written is those fields compared
// with each other (`written`), and nothing else is done for a body that has
// nothing. So a world's scenery, and a world at rest, cost the asking and not
// the comparisons.
// An entity that became this player's in a predicted tick (Prediction.Owned) was far in the ones before, so its body is
// held still (HoldFar). It's woken where it is, with its component's speeds: it has none in the set it's held in. Those
// a target sent it there with are spent, and aren't its own (targets.inc)
static void let_go_near(const purr_rows *rows)
{
    const b3World *c = b3GetWorldFromId(active->id);
    if (!c->holding) return;
    const uint32_t count = purr_rows_count(rows);
    for (uint32_t i = 0; i < count; i++) {
        if (!purr_rows_has(rows, i)) continue;
        body b;
        purr_rows_get(rows, 0, i, &b);
        const b3BodyId id = body_of(active, b.id);
        if (b.id == 0 || !b3Body_IsValid(id)) continue;
        const int set = c->bodies.data[id.index1 - 1].setIndex;
        if (set < b3_firstSleepingSet || !c->solverSets.data[set].held) continue;
        const bool sent = (b.weighed & SENT) != 0;
        if (sent && same(b.velocity, b.step_velocity)) b.velocity = (purr_float3){0, 0, 0};
        if (sent && same(b.angular_velocity, b.step_angular_velocity)) b.angular_velocity = (purr_float3){0, 0, 0};
        note('y', &b.id, sizeof b.id);
        note('y', &b.velocity, sizeof b.velocity);
        note('y', &b.angular_velocity, sizeof b.angular_velocity);
        b3Body_SetAwake(id, true);
        if (!numbers_good(&b)) continue; // Enter puts them right
        b3Body_SetLinearVelocity(id, vec(b.velocity));
        b3Body_SetAngularVelocity(id, vec(b.angular_velocity));
    }
}

void b3t_enter(purr_rows *rows, physics *p)
{
    if (projecting) {
        if (purr_rows_asked(rows)) purr_rows_all_due(rows);
        else project_bodies(rows);
        return;
    }
    const uint32_t count = purr_rows_count(rows);
    if (purr_rows_asked(rows)) {
        let_go_near(rows);
        touch_wrong(rows, p); // What PruneShapes put right without writing a row, of this chunk's (changed.inc)
        const uint64_t key = content_key(rows, 'E', 0, 0, BODY_BYTES);
        if (kept_has(key)) return;
        const body_fields f = fields_of(rows);
        uint8_t wrote[AT_ONCE];
        bool nothing = true;
        for (uint32_t i = 0; i < count; i++) {
            if (i % AT_ONCE == 0) written(&f, i, count - i < AT_ONCE ? count - i : AT_ONCE, wrote);
            if (!wrote[i % AT_ONCE] || !purr_rows_has(rows, i)) continue;
            nothing = false;
            purr_rows_due(rows, i);
        }
        if (nothing) kept_add(key);
        return;
    }
    const purr_entity *entities = purr_rows_entities(rows);
    for (uint32_t i = 0; i < count; i++) {
        body b;
        purr_rows_get(rows, 0, i, &b);
        if (!numbers_good(&b)) {
            tick_entities = rows->entities;
            mend_numbers(&b, &entities[i]);
        }
        const purr_float3 impulse = b.impulse;
        const purr_float3 angular_impulse = b.angular_impulse;
        if (sync_body(&b)) {
            reserve_made();
            // One that's made asleep stays so: the impulses it was spawned with would wake it
            const purr_float3 no_push = {0, 0, 0};
            made[made_count++] = b.asleep ? (new_body){b.id, entities[i], no_push, no_push}
                                          : (new_body){b.id, entities[i], impulse, angular_impulse};
        }
        if (synced_count == synced_room) {
            const int32_t room = synced_room ? synced_room * 2 : 64;
            synced = purr_realloc(synced, (size_t)synced_room * sizeof *synced, (size_t)room * sizeof *synced);
            synced_room = room;
        }
        synced[synced_count++] = b.id; // For the step to note, if it leaves the body alone
        purr_rows_set(rows, 0, i, &b); // Its id, and the impulses it was given, which are gone
    }
}

// The bodies the tick's Enter made, for the system that gives each its entity:
// how many, and then each with whose it is, in the order Enter made them. A
// tick that makes none costs the one call.
int32_t b3t_made_count(void)
{
    made_taken = made_count;
    return made_count;
}

int64_t b3t_made_body(const int32_t index)
{
    return index >= 0 && index < made_count ? made[index].body : 0;
}

purr_entity b3t_made_entity(const int32_t index)
{
    return index >= 0 && index < made_count ? made[index].entity : (purr_entity){0};
}

static uint64_t shapes_made; // Shapes made, or about to be, which KeepMixing asks of (mixing.inc)

static b3ShapeDef shape_def(const float density, const float friction, const float bounce, const bool sensor)
{
    shapes_made++;
    b3ShapeDef def = b3DefaultShapeDef();
    def.density = density;
    def.baseMaterial.friction = friction;
    def.baseMaterial.restitution = bounce;
    def.isSensor = sensor;
    def.enableContactEvents = true; // Touched and Parted
    // ...and Hit, for what meets it faster than the world's threshold: Box3D only keeps how fast two
    // shapes close on each other where one of them asks. It's a bit of each shape's flags in the image, a
    // bit of each contact's, and that speed in each point of a contact that touches (box3d/CHANGES.md)
    def.enableHitEvents = true;
    // ...which a sensor sends too, for the shapes in it. Box3D only reports a shape to a sensor when both
    // say so, and neither does unless it's told to: every shape does, as any may come into a sensor
    def.enableSensorEvents = true;
    // A sensor doesn't report another: each would report the other, and their entities hear of it twice.
    // Shapes of one group below zero are never set against each other
    if (sensor) def.filter.groupIndex = -1;
    return def;
}

int64_t b3t_box(const int64_t on, const box *s)
{
    if (on == 0) return 0;
    const b3BodyId owner = body_of(active, on);
    if (!b3Body_IsValid(owner)) return 0;
    note('x', &on, sizeof on);
    note('x', s, sizeof *s);
    const b3ShapeDef def = shape_def(s->density, s->friction, s->bounce, s->sensor);
    const b3BoxHull hull = box_hull(s);
    const b3ShapeId made = b3CreateHullShape(owner, &def, &hull.base);
    return handle(made.index1, made.generation);
}

int64_t b3t_sphere(const int64_t on, const sphere *s)
{
    if (on == 0) return 0;
    const b3BodyId owner = body_of(active, on);
    if (!b3Body_IsValid(owner)) return 0;
    note('o', &on, sizeof on);
    note('o', s, sizeof *s);
    const b3ShapeDef def = shape_def(s->density, s->friction, s->bounce, s->sensor);
    const b3Sphere round = {vec(s->offset), s->radius};
    const b3ShapeId made = b3CreateSphereShape(owner, &def, &round);
    return handle(made.index1, made.generation);
}

int64_t b3t_capsule(const int64_t on, const capsule *s)
{
    if (on == 0) return 0;
    const b3BodyId owner = body_of(active, on);
    if (!b3Body_IsValid(owner)) return 0;
    note('p', &on, sizeof on);
    note('p', s, sizeof *s);
    const b3ShapeDef def = shape_def(s->density, s->friction, s->bounce, s->sensor);
    const b3Capsule pill = capsule_of(s, s->radius);
    const b3ShapeId made = b3CreateCapsuleShape(owner, &def, &pill);
    return handle(made.index1, made.generation);
}

// ---------------------------------------------------------------------------
// The step

static bool finite3(purr_float3 v);
static bool finite1(float x);
static bool sound(purr_quaternion q);

// What collision meshes and height fields may take of the arena, together: 160 MiB is about 4 million triangles, and a
// game whose own come to more has more (geometry_built). It's measured by what the world's geometry holds, which every
// machine has the same of (b3World_GetSnapshotGeometry), so a mesh that doesn't fit has no shape on every machine alike, where the arena
// running out would end the program. The editor's bake says so first, at the object.
// Box3D's numbers of what an image's geometry is (b3GeometryKind, which world_snapshot.c holds to these)
enum { GEOMETRY_HULL, GEOMETRY_MESH, GEOMETRY_HEIGHTS };
static int32_t geometry_most;
static int32_t geometry_room(void)
{
    return geometry_most ? geometry_most : geometry_built();
}

// For tests: what collision meshes and height fields may take, in place of the build's, or 0 for that.
void b3t_geometry_most(const int32_t bytes)
{
    geometry_most = bytes;
}

// The bytes of the last mesh or height field this thread cooked that had no room there, for what's said of it (shape_said)
static PURR_THREAD_LOCAL int32_t geometry_short;

// Cooks a mesh's points and triangles, already where they are on the body, in the system's memory (cooking).
static b3MeshData *cook_points(const b3Vec3 *points, const int32_t point_count, const int32_t *indices,
                               const int32_t index_count, const bool clockwise)
{
    const b3MeshDef mesh_def = {.vertices = (b3Vec3 *)(uintptr_t)points, .indices = (int32_t *)(uintptr_t)indices, .vertexCount = point_count,
        .triangleCount = index_count / 3, .identifyEdges = true, .clockWiseWinding = clockwise};
    cooking = true;
    b3MeshData *cooked = b3CreateMesh(&mesh_def, NULL, 0);
    cooking = false;
    return cooked;
}

// Keeps a cooked mesh in the world's geometry, where it fits, and lets go of it
static const b3MeshData *keep_mesh(b3MeshData *cooked)
{
    const b3MeshData *kept = b3World_InternMesh(active->id, cooked, geometry_room());
    if (!kept) geometry_short = cooked->byteCount;
    cooking = true;
    b3DestroyMesh(cooked);
    cooking = false;
    return kept;
}

// A mesh as its collider names it: its points and triangles as lists, flattened, or what the editor exported of
// a mesh (`baked`): "PURRMESH", a version (1), the counts of points and of indices, a word kept 0, the points
// (float3) and the indices (int), little-endian, all of it and nothing after.
typedef struct mesh_in {
    const purr_float3 *vertices;
    const int32_t *indices;
    const uint8_t *baked;
    int32_t vertex_count, index_count, baked_count;
} mesh_in;
enum { BAKED_HEAD = 24 };

// Where a baked mesh's points and indices are, and how many: false for bytes that aren't one, whole.
static bool baked_mesh(const uint8_t *bytes, const int32_t count, int32_t *vertex_count, int32_t *index_count)
{
    if (!bytes || count < BAKED_HEAD || memcmp(bytes, "PURRMESH", 8) != 0) return false;
    uint32_t head[4];
    memcpy(head, bytes + 8, sizeof head);
    if (head[0] != 1 || head[1] > (uint32_t)BOX3D_MESH_POINTS || head[2] > 3u * BOX3D_MESH_POINTS || head[3] != 0) return false;
    if ((uint64_t)BAKED_HEAD + 12u * (uint64_t)head[1] + 4u * (uint64_t)head[2] != (uint64_t)count) return false;
    *vertex_count = (int32_t)head[1];
    *index_count = (int32_t)head[2];
    return true;
}

// A terrain as the editor exported it (`baked`): "PURRTERR", whose it is (1: Unity's; 2:
// one whose squares are cut Box3D's own way and whose heights are any, as Godot's and Unreal's are), its columns,
// its rows, its holes' count (none, or one a cell), its grid's spacing along x, its height of 1 and its spacing along z
// (Unity's TerrainData.heightmapScale), then its heights (float, x + z * columns, as Unity has them: 0 to 1) and its
// holes (a byte a cell, x + z * (columns - 1), 1 a hole), little-endian, all of it and nothing after. The most heights
// are a terrain of 2049 by 2049, about 21 MiB cooked.
enum { TERRAIN_HEAD = 36 };
static bool baked_terrain(const uint8_t *bytes, const int32_t count, int32_t *columns, int32_t *rows, int32_t *holes,
                          purr_float3 *grid, bool *unitys)
{
    if (!bytes || count < TERRAIN_HEAD || memcmp(bytes, "PURRTERR", 8) != 0) return false;
    uint32_t head[4];
    memcpy(head, bytes + 8, sizeof head);
    if (head[0] < 1 || head[0] > 2 || head[1] < 2 || head[2] < 2 || (uint64_t)head[1] * head[2] > (uint64_t)BOX3D_HEIGHTS) return false;
    const uint64_t cells = (uint64_t)(head[1] - 1) * (head[2] - 1);
    if (head[3] != 0 && head[3] != cells) return false;
    if ((uint64_t)TERRAIN_HEAD + 4u * (uint64_t)head[1] * head[2] + head[3] != (uint64_t)count) return false;
    memcpy(grid, bytes + 24, sizeof *grid);
    *columns = (int32_t)head[1];
    *rows = (int32_t)head[2];
    *holes = (int32_t)head[3];
    *unitys = head[0] == 1;
    return true;
}

// Points at one place made one, the first of them, and `now[i]` which of those kept the i-th is: Box3D takes an edge
// between two triangles for an inner one, which nothing catches on, by the points they share, and many meshes have a
// point a triangle or a side of a seam. How many are kept, or 0 where there's no memory.
static int32_t weld_points(b3Vec3 *points, const int32_t count, int32_t *now)
{
    uint32_t slots = 16;
    while (slots < 2u * (uint32_t)count) slots *= 2;
    int32_t *held = calloc(slots, sizeof *held); // One more than the point there
    if (!held) return 0;
    int32_t kept = 0;
    for (int32_t i = 0; i < count; i++) {
        const b3Vec3 p = {points[i].x + 0.0f, points[i].y + 0.0f, points[i].z + 0.0f}; // -0 is 0's place
        uint32_t bits[3];
        memcpy(bits, &p, sizeof bits);
        uint64_t h = (bits[0] | (uint64_t)bits[1] << 32) * UINT64_C(0x9e3779b97f4a7c15);
        h = (h ^ h >> 32 ^ bits[2]) * UINT64_C(0xd6e8feb86659fd93);
        uint32_t at = (uint32_t)(h >> 32) & (slots - 1);
        while (held[at] && memcmp(&points[held[at] - 1], &p, sizeof p) != 0) at = (at + 1) & (slots - 1);
        if (!held[at]) {
            points[kept] = p;
            held[at] = ++kept;
        }
        now[i] = held[at] - 1;
    }
    free(held);
    return kept;
}

// Bounds and arithmetic are checked before Box3D sees arbitrary game data. Scale, then rotation, then offset put
// the points on the body. Of no world: NULL for one that can't be.
static b3MeshData *cook_mesh(const mesh_in *in, const purr_float3 scale, const purr_float3 offset, const purr_quaternion rotation)
{
    int32_t vertex_count = in->vertex_count, index_count = in->index_count;
    const uint8_t *baked_points = NULL;
    if (in->baked_count) {
        // One or the other: a collider with both would say two meshes
        if (vertex_count || index_count || !baked_mesh(in->baked, in->baked_count, &vertex_count, &index_count)) return NULL;
        baked_points = in->baked + BAKED_HEAD;
    } else if (!in->vertices || !in->indices) return NULL;
    // Bounds keep the cooker's signed counts/byte offsets and temporary arrays
    // comfortably within range, including on wasm32.
    if (vertex_count < 3 || vertex_count > BOX3D_MESH_POINTS || index_count < 3 || index_count > 3 * BOX3D_MESH_POINTS ||
        index_count % 3 != 0 || !finite3(scale) || !finite3(offset) || scale.x == 0 || scale.y == 0 || scale.z == 0 ||
        !sound(rotation)) return NULL;
    // The mesh's own while it's cooked: its indices, then which point each point is once welded. (An export's bytes
    // needn't be aligned for an int)
    int32_t *indices = malloc(((size_t)index_count + (size_t)vertex_count) * sizeof *indices);
    if (!indices) return NULL;
    memcpy(indices, baked_points ? (const void *)(baked_points + 12u * (size_t)vertex_count) : in->indices, (size_t)index_count * sizeof *indices);
    for (int i = 0; i < index_count; i++) {
        if (indices[i] < 0 || indices[i] >= vertex_count) { free(indices); return NULL; }
    }
    b3Vec3 *points = malloc((size_t)vertex_count * sizeof *points);
    if (!points) { free(indices); return NULL; }
    const bool turned = !unturned(rotation);
    const b3Quat q = quat(rotation);
    for (int i = 0; i < vertex_count; i++) {
        purr_float3 v;
        if (baked_points) memcpy(&v, baked_points + 12u * (size_t)i, sizeof v);
        else v = in->vertices[i];
        b3Vec3 p = {v.x * scale.x, v.y * scale.y, v.z * scale.z};
        if (turned) p = b3RotateVector(q, p);
        p = (b3Vec3){p.x + offset.x, p.y + offset.y, p.z + offset.z};
        points[i] = p;
        // Finite bounded coordinates also prevent overflowing the cooker's
        // cross products, squared areas and BVH cost calculations.
        if (!finite3(float3(p)) || p.x < -1e6f || p.x > 1e6f || p.y < -1e6f || p.y > 1e6f || p.z < -1e6f || p.z > 1e6f) {
            free(points); free(indices); return NULL;
        }
    }
    int32_t *const now = indices + index_count;
    const int32_t kept = weld_points(points, vertex_count, now);
    for (int i = 0; i < index_count; i++) indices[i] = now[indices[i]];
    b3MeshData *cooked = cook_points(points, kept, indices, index_count, (scale.x < 0) ^ (scale.y < 0) ^ (scale.z < 0));
    free(points);
    free(indices);
    return cooked;
}

// Which lists a mesh or a height field was cooked from and how, for named.inc: `baked` alone, or a mesh's points and
// triangles, or a height field's heights and holes
typedef struct cooked_from {
    purr_list lists[2];
    uint32_t elements[2];
    int32_t columns, rows; // A height field's, of heights that aren't baked
    float how[10];         // A mesh's scale, offset and rotation; a height field's scale and its least and greatest height
} cooked_from;
static void named_note(const cooked_from *from, uint32_t what, const void *cooked, int32_t bytes); // named.inc

static bool bounded_point(purr_float3 p); // shapes.inc

// Whether a cooked mesh may have that scale on its body (MeshCollider's moveScale): its box stays where a point may be
static bool mesh_scales(const b3MeshData *mesh, const purr_float3 by)
{
    if (!finite3(by) || by.x == 0 || by.y == 0 || by.z == 0) return false;
    const b3AABB box = b3ComputeMeshAABB(mesh, b3Transform_identity, vec(by));
    return bounded_point(float3(box.lowerBound)) && bounded_point(float3(box.upperBound));
}

// A mesh on a static body, cooked once: the world owns the result. `lists`: those it's of, its baked one or its points and triangles,
// or NULL where they aren't known.
static int64_t attach_mesh(const int64_t on, const mesh_in *in, const purr_list *lists, const purr_float3 scale, const purr_float3 offset,
                           const purr_quaternion rotation, const purr_float3 move_scale, const float friction, const float bounce)
{
    if (!active || on == 0) return 0;
    const b3BodyId owner = body_of(active, on);
    if (!b3Body_IsValid(owner) || b3Body_GetType(owner) != b3_staticBody) return 0;
    if (!finite1(friction) || friction < 0 || !finite1(bounce) || bounce < 0 || bounce > 1) return 0;
    b3MeshData *cooked = cook_mesh(in, scale, offset, rotation);
    if (!cooked) return 0;
    if (!mesh_scales(cooked, move_scale)) {
        cooking = true;
        b3DestroyMesh(cooked);
        cooking = false;
        return 0;
    }
    if (lists) {
        const purr_float4 q = rotation.value;
        cooked_from from = {.lists = {lists[0], lists[1]}, .elements = {in->baked_count ? 1 : sizeof(purr_float3), sizeof(int32_t)},
                            .how = {scale.x, scale.y, scale.z, offset.x, offset.y, offset.z, q.x, q.y, q.z, q.w}};
        named_note(&from, GEOMETRY_MESH, cooked, cooked->byteCount);
    }
    const b3MeshData *kept = keep_mesh(cooked);
    if (!kept) return 0;
    const b3ShapeDef def = shape_def(0, friction, bounce, false);
    const b3ShapeId made = b3CreateMeshShape(owner, &def, kept, vec(move_scale));
    if (made.index1 == 0) return 0;
    note('m', &on, sizeof on);
    note('m', &kept->byteCount, sizeof kept->byteCount);
    note('m', kept, (size_t)kept->byteCount);
    note('m', &move_scale, sizeof move_scale);
    note('m', &friction, sizeof friction);
    note('m', &bounce, sizeof bounce);
    return handle(made.index1, made.generation);
}

// These C systems read real list handles and derive their lengths here, so
// Purr code never supplies a raw buffer length to the trusted mesh cooker.
typedef struct mesh_collider {
    purr_list vertices, indices, baked;
    purr_float3 scale, offset;
    purr_quaternion rotation;
    purr_float3 move_scale;
    float friction, bounce;
    bool off;
    uint8_t cache_padding[3];
    int32_t cache;
    uint8_t padding_end[4];
} mesh_collider;
typedef struct part { purr_entity of; int64_t box, sphere, capsule, mesh, hull, height_field, body; } part;
_Static_assert(sizeof(mesh_collider) == 96 && sizeof(part) == 72, "mesh component ABI changed");

static int64_t attach_mesh_component(const int64_t on, const mesh_collider *m)
{
    mesh_in in = {.vertex_count = purr_list_count(m->vertices), .index_count = purr_list_count(m->indices),
                  .baked_count = purr_list_count(m->baked)};
    if (in.vertex_count > BOX3D_MESH_POINTS || in.index_count > 3 * BOX3D_MESH_POINTS ||
        in.baked_count > BAKED_HEAD + 12 * BOX3D_MESH_POINTS + 12 * BOX3D_MESH_POINTS) return 0;
    bool copied_vertices = false, copied_indices = false, copied_baked = false;
    in.vertices = purr_list_flatten(m->vertices, sizeof(purr_float3), false, &copied_vertices);
    in.indices = purr_list_flatten(m->indices, sizeof(int32_t), false, &copied_indices);
    in.baked = purr_list_flatten(m->baked, 1, false, &copied_baked);
    const purr_list lists[2] = {in.baked_count ? m->baked : m->vertices, in.baked_count ? (purr_list){0} : m->indices};
    const int64_t shape = attach_mesh(on, &in, lists, m->scale, m->offset, m->rotation, m->move_scale, m->friction, m->bounce);
    purr_list_unflatten(m->vertices, (void *)(uintptr_t)in.vertices, sizeof(purr_float3), false, copied_vertices);
    purr_list_unflatten(m->indices, (void *)(uintptr_t)in.indices, sizeof(int32_t), false, copied_indices);
    purr_list_unflatten(m->baked, (void *)(uintptr_t)in.baked, 1, false, copied_baked);
    return shape;
}


// A body's place and speeds as its component keeps them, from Box3D's own.
static void place_of(float *place, const b3Pos at, const b3Quat rotation, const b3Vec3 velocity, const b3Vec3 angular)
{
    const purr_float3 position = float3(b3ToVec3(at));
    const purr_quaternion turned = turn(rotation);
    const float as_kept[PLACE] = {position.x,       position.y, position.z, turned.value.x, turned.value.y, turned.value.z, turned.value.w,
                                  velocity.x,       velocity.y, velocity.z, angular.x,      angular.y,      angular.z};
    memcpy(place, as_kept, sizeof as_kept);
}

// The body of this index, noted by the step that just ran.
static left *left_at(const uint32_t index)
{
    if (index >= left_room) {
        uint32_t room = left_room ? left_room : 1024u;
        while (room <= index) room *= 2u;
        lefts = purr_realloc(lefts, (size_t)left_room * sizeof *lefts, (size_t)room * sizeof *lefts);
        left_steps = purr_realloc(left_steps, (size_t)left_room * sizeof *left_steps, (size_t)room * sizeof *left_steps);
        memset(&left_steps[left_room], 0, (size_t)(room - left_room) * sizeof *left_steps);
        left_room = room;
        const uint32_t words = (room >> 12) + 1u;
        said_bits = purr_realloc(said_bits, (size_t)said_words * sizeof *said_bits, (size_t)words * sizeof *said_bits);
        memset(&said_bits[said_words], 0, (size_t)(words - said_words) * sizeof *said_bits);
        said_words = words;
    }
    left_steps[index] = stepped;
    said_bits[index >> 12] |= UINT64_C(1) << (index >> 6 & 63u);
    return &lefts[index];
}

// Whether the step that just ran noted a body whose index is `low` to `high`, or near them (a bit is 64
// indices): false says it noted none of those.
static bool said_between(const uint32_t low, const uint32_t high)
{
    if (low >= left_room || low > high) return false; // No body that far was ever noted
    const uint32_t from = low >> 6;
    const uint32_t to = (high < left_room ? high : left_room - 1u) >> 6;
    for (uint32_t word = from >> 6; word <= to >> 6; word++) {
        uint64_t mask = UINT64_MAX;
        if (word == from >> 6) mask &= UINT64_MAX << (from & 63u);
        if (word == to >> 6) mask &= UINT64_MAX >> (63u - (to & 63u));
        if (said_bits[word] & mask) return true;
    }
    return false;
}

// What the step that just ran says of the bodies b3t_leave has something to
// write for, each found by its index. Box3D says which were awake for it (its
// move events), with where each is now and, here, how fast, and which of them
// fell asleep in it. And Enter says which it told Box3D something of: the ones
// of those the step left alone are noted as the ones that fell asleep are, for
// Leave to ask about. Nothing here changes the world: these are all Box3D's
// own answers.
static void note_left(const world *w, const b3BodyEvents events)
{
    if (++stepped == 0) { // Wrapped: no older step's is this one's
        if (left_steps) memset(left_steps, 0, (size_t)left_room * sizeof *left_steps);
        stepped = 1;
    }
    if (said_words) memset(said_bits, 0, (size_t)said_words * sizeof *said_bits);
    b3World *bw = b3GetWorld(w->id.index1 - 1);
    for (int i = 0; i < events.moveCount; i++) {
        const b3BodyMoveEvent *event = &events.moveEvents[i];
        left *l = left_at((uint32_t)event->bodyId.index1);
        l->id = handle(event->bodyId.index1, event->bodyId.generation);
        l->sent = false;
        l->awake = !event->fellAsleep;
        if (!l->awake) {
            l->sleep_time = 0.0f;
            continue;
        }
        l->sleep_time = b3GetBodyFullId(bw, event->bodyId)->sleepTime;
        place_of(l->place, event->transform.p, event->transform.q, b3Body_GetLinearVelocity(event->bodyId),
                 b3Body_GetAngularVelocity(event->bodyId));
    }
    for (int32_t i = 0; i < synced_count; i++) {
        const int64_t id = synced[i];
        const uint32_t index = (uint32_t)id;
        if (index < left_room && left_steps[index] == stepped && lefts[index].id == id) continue; // The step moved it
        if (!b3Body_IsValid(body_of(w, id))) continue;
        left *l = left_at(index);
        l->id = id;
        l->sleep_time = 0.0f;
        l->awake = false;
        l->sent = false;
    }
    synced_count = 0;
}

// A body given its impulses. `damps` is the step's length where its bodies are damped before they're pushed
// (Physics.dampFirst), and 0 where the step damps the impulse with the rest of what a body has.
static void push(const world *w, const int64_t on, const purr_float3 impulse, const purr_float3 angular, const float damps)
{
    const b3BodyId id = body_of(w, on);
    if (!b3Body_IsValid(id)) return;
    start_ahead(on, id);
    if (damps > 0) b3Body_DampFirst(id, damps);
    if (!none(impulse)) b3Body_ApplyLinearImpulseToCenter(id, vec(impulse), true);
    if (!none(angular)) b3Body_ApplyAngularImpulse(id, vec(angular), true);
}

// The impulses code gave the bodies that were there (nudges), given now that
// the tick has done what it does to what they weigh. Noted with them
// (sync_body, give_pushes), so nothing is noted here. They're calls the
// snapshot tracking follows, as the ones Enter makes are.
void b3t_push_bodies(purr_resident *state, const float damps)
{
    (void)state;
    const world *w = active;
    for (int32_t i = 0; i < nudge_count; i++) {
        const nudge *n = &nudges[i];
        push(w, n->body, n->impulse, n->angular_impulse, damps);
    }
    nudge_count = 0;
}

// The impulses the bodies made this tick were spawned with, given now that
// their shapes are on them and they weigh something, as those of a body that's
// there are (PushBodies), after them. In the order the bodies were made, and
// noted with them (sync_body), so nothing is noted here.
static void push_new(const world *w, const float damps)
{
    for (int32_t i = 0; i < made_count; i++) {
        const new_body *n = &made[i];
        if (!none(n->impulse) || !none(n->angular_impulse)) push(w, n->body, n->impulse, n->angular_impulse, damps);
    }
}

// The bodies code put to sleep this tick go to sleep, now that everything else
// the tick wrote is Box3D's: last, so that each is asleep as the step starts.
// Box3D puts a body's island to sleep with it, the bodies that touch it and
// the ones those touch, wherever they are and however fast: what they have of
// speed is gone, and each stays where it is until something wakes it. In the
// order Enter came to them, and noted with them (sync_body), so nothing is
// noted here. It's a call the snapshot tracking follows. Whether any was.
static bool put_to_sleep(const world *w)
{
    const bool any = sleep_count > 0;
    for (int32_t i = 0; i < sleep_count; i++) {
        const b3BodyId id = body_of(w, sleeps[i]);
        // One that's asleep already went with a body before it in the list
        if (b3Body_IsValid(id) && b3Body_GetType(id) != b3_staticBody && b3Body_IsAwake(id)) b3Body_SetAwake(id, false);
    }
    sleep_count = 0;
    return any;
}

// How the world is to step: Physics' fields that say so, in their order.
typedef struct tuning {
    float contact_stiffness;
    float contact_damping;
    float contact_speed;
    float bounce_speed;
    float hit_speed;
    bool sleeping;
    bool damp_once;
    bool damp_first;
} tuning;

// The bodies far from this client's player in a predicted tick (`with Far`,
// predictionRange), which HoldFar gives the step to hold where they are
// (b3World_HoldBodies): they don't move, but for the ones a near body moves, and
// a near body meets them as static ones. Only predicted worlds are tagged, so a
// server's tick and a confirmed one give none. Each run of predicted ticks
// starts from a confirmed world, whose restore lets them go, and holds them
// once: the ticks after it find the world holding, and give none either.
static b3BodyId *far_bodies;
static int32_t far_count, far_room;
static bool far_held; // Whether the world held them already when HoldFar looked
static int32_t holds, held; // For tests: holds made, and awake bodies they put to sleep

int32_t b3t_holds(void) { return holds; }
int32_t b3t_held(void) { return held; }

static void give_far(const int64_t id)
{
    if (far_count == far_room) {
        const int32_t room = far_room ? far_room * 2 : 256;
        far_bodies = purr_realloc(far_bodies, (size_t)far_room * sizeof *far_bodies, (size_t)room * sizeof *far_bodies);
        far_room = room;
    }
    far_bodies[far_count++] = body_of(active, id);
}

void b3t_hold_far(purr_rows *rows, physics *p)
{
    (void)p;
    if (!active || !active->made) return;
    far_held = b3World_IsHolding(active->id);
    if (far_held) return;
    const uint32_t count = purr_rows_count(rows);
    const int32_t *ids = purr_rows_ints(rows, 0, offsetof(body, id));
    const int32_t *ids_high = purr_rows_ints(rows, 0, offsetof(body, id) + 4);
    for (uint32_t i = 0; i < count; i++) {
        if (ids[i] != 0) give_far((int64_t)((uint64_t)(uint32_t)ids[i] | (uint64_t)(uint32_t)ids_high[i] << 32)); // Else not made yet
    }
}

// Whether the world held them when HoldFar looked, and something since woke one: a near body it lies on was turned off, or is
// a belt that goes another way or mixes otherwise now. Simulate then gives them again
bool b3t_hold_lost(void)
{
    return far_held && active && !b3World_IsHolding(active->id);
}

void b3t_hold_again(const int64_t body, purr_resident *state)
{
    (void)state;
    if (body != 0) give_far(body);
}

// The kinematic bodies MoveTargets sent to a place this tick (targets.inc): how many, with none sent from here on,
// and each put at its place and stilled once the step has taken it there
static int32_t aims_taken(void);
static void land_targets(const world *w, int32_t count);

// The joints the tick measures, handed to its step, or dropped where it doesn't step (joints.inc)
static void measure_ask(world *w, int32_t substeps);
static void measure_drop(void);

#include "held.inc"

// UseLengthUnits: a meter in the game's units, for every world of the program, said before one is made. Set only where
// it differs, so a game that says it before each step pays a compare; a value that isn't a finite positive number is
// left unsaid.
void b3t_length_units(const float units)
{
    if (!(units > 0.0f) || units > 1e30f || units == b3GetLengthUnitsPerMeter()) return;
    b3SetLengthUnitsPerMeter(units);
}

float b3t_length_units_now(void)
{
    return b3GetLengthUnitsPerMeter();
}

// A projected world starts between steps. Find the visitors already inside
// without advancing time or forwarding their synthetic begin events.
void b3t_project(physics *p)
{
    world *w = active;
    b3World *bw = b3GetWorld(w->id.index1 - 1);
    projecting = false;
    b3OverlapSensors(bw);
    b3Array_Clear(bw->sensorBeginEvents);
    note('P', &p->gravity, sizeof p->gravity);
    b3World_SetGravity(w->id, vec(p->gravity));
    const uint64_t stamp = purr_hash_end(w->chain);
    w->stamp = stamp ? (int64_t)stamp : 1;
    w->chain = (uint64_t)w->stamp;
    p->stamp = w->stamp;
    commit(&p->state);
}

// How fast the bodies with a limit of their own may spin, for the step after (LimitSpins): each with its handle, in the rows'
// order, as it's noted, and by its place among Box3D's bodies, as Box3D reads it, where the rest have -1
typedef struct own_spin {
    int64_t body;
    float limit;
    uint8_t padding[4];
} own_spin;
static own_spin *own_spins;
static int32_t own_spin_count, own_spin_room;
static float *spin_limits;
static int32_t spin_limit_room;

void b3t_limit_spins(purr_rows *rows, physics *p)
{
    (void)p;
    if (!active || !active->made) return;
    const uint32_t count = purr_rows_count(rows);
    const float *limits = purr_rows_floats(rows, 0, offsetof(body, spin_limit));
    const int32_t *ids = purr_rows_ints(rows, 0, offsetof(body, id));
    const int32_t *ids_high = purr_rows_ints(rows, 0, offsetof(body, id) + 4);
    for (uint32_t i = 0; i < count; i++) {
        if (!(limits[i] >= 0) || ids[i] == 0) continue;
        own_spins = grown(own_spins, own_spin_count, &own_spin_room, sizeof *own_spins);
        own_spin *s = &own_spins[own_spin_count++];
        memset(s, 0, sizeof *s); // Noted whole
        s->body = (int64_t)((uint64_t)(uint32_t)ids[i] | (uint64_t)(uint32_t)ids_high[i] << 32);
        s->limit = limits[i];
    }
}

// For the step: the world's limit and its bodies' own, noted where there are any
static void limit_spins(const world *w, const float asked, const int32_t owned)
{
    const float limit = asked >= 0 ? asked : -1; // Any speed, also where it's not a number
    if (limit < 0 && owned == 0) return;
    note('l', &limit, sizeof limit);
    if (owned > 0) {
        note('L', own_spins, (size_t)owned * sizeof *own_spins);
        const int32_t bodies = b3GetWorldFromId(w->id)->bodies.count;
        if (bodies > spin_limit_room) {
            const int32_t room = bodies + bodies / 2;
            spin_limits = purr_realloc(spin_limits, (size_t)spin_limit_room * sizeof *spin_limits, (size_t)room * sizeof *spin_limits);
            for (int32_t i = spin_limit_room; i < room; i++) spin_limits[i] = -1;
            spin_limit_room = room;
        }
        for (int32_t i = 0; i < owned; i++) {
            const uint32_t at = (uint32_t)own_spins[i].body - 1u;
            if (at < (uint32_t)bodies) spin_limits[at] = own_spins[i].limit;
        }
    }
    b3World_LimitSpin(w->id, limit, owned > 0 ? spin_limits : NULL, owned > 0 ? spin_limit_room : 0);
}

// ...and once it's done: none has its own till the next tick's are gathered
static void spins_limited(const int32_t owned)
{
    for (int32_t i = 0; i < owned; i++) {
        const uint32_t at = (uint32_t)own_spins[i].body - 1u;
        if (at < (uint32_t)spin_limit_room) spin_limits[at] = -1;
    }
}

// How shapes mix, as Box3D takes it (b3MixingWay): a way there isn't is as usual
static uint32_t ways_good(const uint32_t friction, const uint32_t bounce)
{
    return (friction <= b3_mixTaken ? friction : 0u) | (bounce <= b3_mixTaken ? bounce << 8 : 0u);
}

#include "belts.inc"

int64_t b3t_step(purr_resident *state, const float dt, const int32_t asked_substeps, const purr_float3 asked_gravity, const float contact_stiffness,
                 const float contact_damping, const float contact_speed, const float bounce_speed, const float hit_speed,
                 const bool sleeping, const bool damp_once, const bool damp_first, const float spin_limit, const int32_t friction_mix, const int32_t bounce_mix)
{
    world *w = active;
    lost_count = 0;
    const purr_float3 gravity = gravity_good(asked_gravity, float3(b3World_GetGravity(w->id)));
    const int32_t substeps = substeps_good(asked_substeps);
    // Gravity that isn't what the world's last step had: the world's own is in its resident state, so it's the
    // last step's wherever the world came from
    const bool turned = !same(float3(b3World_GetGravity(w->id)), gravity);
    // ...and bodies that may sleep no more, where they might: the world's own says, the same way
    const bool roused = !sleeping && b3World_IsSleepingEnabled(w->id);
    // ...and another way for shapes that don't say how they mix (mixing.inc), which wakes them too
    const uint32_t mixing = ways_good((uint32_t)friction_mix, (uint32_t)bounce_mix);
    const bool remixed = b3World_GetMixing(w->id) != mixing;
    // Nothing awake, nothing done to the world since its last step, and what pulls on it as it was: a
    // step would leave it as it is. The stamp stays, which says so. The rest of how it's to step waits
    // for a step there's something to step in.
    const int32_t far = far_count;
    far_count = 0;
    far_held = false;
    const int32_t aimed = aims_taken();
    const int32_t laid = belts_taken();
    const int32_t owned_limits = own_spin_count;
    own_spin_count = 0;
    // Weigh has been through this tick's bodies: what moves a mass from here on, it looks for in the next
    on->weighed_at = masses_moved();
    on->configured_at = on->made;
    // A tick the match's time scale gives no fixed step: the world isn't stepped (held.inc)
    step_held = hold_asked;
    if (step_held) return held_step(state, w, dt);
    if (!turned && !roused && !remixed && w->stamp != 0 && w->chain == (uint64_t)w->stamp && b3World_GetAwakeBodyCount(w->id) == 0) {
        measure_drop();
        return w->stamp;
    }
    tuning how;
    memset(&how, 0, sizeof how); // With the bytes between its fields, as it's noted whole
    how.contact_stiffness = tuned(contact_stiffness);
    how.contact_damping = tuned(contact_damping);
    how.contact_speed = tuned(contact_speed);
    how.bounce_speed = tuned(bounce_speed);
    how.hit_speed = tuned(hit_speed);
    how.sleeping = sleeping;
    how.damp_once = damp_once;
    how.damp_first = damp_first;
    note('s', &dt, sizeof dt);
    note('s', &substeps, sizeof substeps);
    note('s', &gravity, sizeof gravity);
    note('s', &how, sizeof how);
    if (remixed) note('m', &mixing, sizeof mixing);
    push_new(w, damp_first ? dt : 0);
    // The world's settings are the match's, every step: each is saved with the world's struct,
    // and the snapshot tracking follows these calls (box3d/CHANGES.md)
    b3World_SetGravity(w->id, vec(gravity));
    b3World_SetContactTuning(w->id, how.contact_stiffness, how.contact_damping, how.contact_speed);
    b3World_SetRestitutionThreshold(w->id, how.bounce_speed);
    b3World_SetHitEventThreshold(w->id, how.hit_speed);
    // Everything is awake to feel a gravity that changed: a body at rest would stay where the old one
    // left it. Box3D wakes every body when sleeping is turned off, and has no other call for it. It
    // follows from the gravity, which every step notes. The sparse tracking doesn't follow turning sleeping
    // off or on, so the next resident commit marks the whole arena, as with everything awake; one
    // that leaves it as it is does nothing.
    if (turned || roused) b3World_EnableSleeping(w->id, false);
    b3World_EnableSleeping(w->id, sleeping);
    b3World_SetMixing(w->id, mixing);
    // ...and then what code put to sleep this tick is: in a world whose bodies don't fall asleep by
    // themselves too, as that only says what the step does
    slept = put_to_sleep(w);
    // ...and what's far from this client's player is held where it is, in its predicted ticks: a world
    // that holds bodies is another state than the one that doesn't, which the stamp says
    if (far > 0 && !b3World_IsHolding(w->id)) {
        note('f', far_bodies, (size_t)far * sizeof *far_bodies);
        const int awake = b3World_GetAwakeBodyCount(w->id);
        b3World_HoldBodies(w->id, far_bodies, far);
        holds++;
        held += awake - b3World_GetAwakeBodyCount(w->id);
    }
    keep_starts(w);
    shared = w->workers > 1 && b3World_GetAwakeBodyCount(w->id) >= share_from;
    shared_steps += shared;
    const uint64_t began = measuring ? purr_time_now_ns() : 0;
    measure_ask(w, substeps);
    if (damp_once || damp_first) b3World_DampOnce(w->id, damp_first);
    limit_spins(w, spin_limit, owned_limits);
    move_belts(w, laid);
    b3World_Step(w->id, dt, substeps);
    spins_limited(owned_limits);
    if (measuring) step_ns += purr_time_now_ns() - began;
    find_lost(w);
    note_left(w, b3World_GetBodyEvents(w->id));
    land_targets(w, aimed);

    const uint64_t stamp = purr_hash_end(w->chain);
    w->stamp = stamp ? (int64_t)stamp : 1; // 0 is a match nothing stepped
    w->chain = (uint64_t)w->stamp;
    commit(state); // Its digest is shared out as the step was
    shared = false;
    return w->stamp;
}

// The state after the step into the match: every page the step touched, by
// Box3D's marks (b3World_TouchChanged) and the world's struct, copied into the
// match's resident, with the stamp and a digest of what the match agrees on.
//
// Of the pages Box3D marked, one a snapshot has is copied only where it changed
// (purr_arena_commit_changed): Box3D marks some arrays whole whatever the step did
// to them, the bodies that never move, the trees and every shape's bounds among
// them, and everything where most bodies are awake or something was done that
// isn't followed. A page copied is kept once more by every snapshot, and copied
// back by every rollback. Even with 2,000 bodies moving, a third of the pages
// don't change.
static void commit(purr_resident *state)
{
    world *w = active;
    const uint64_t began = measuring ? purr_time_now_ns() : 0;
    if (wholly) purr_arena_touch_all(arena);
    const bool everything = b3World_TouchChanged(w->id) || wholly;
    save_struct();
    const uint64_t digest = b3World_Digest(w->id);
    const uint32_t before = purr_arena_pages(arena);
    const uint32_t changed = purr_arena_touched(arena);
    blocks_marked += changed;
    if (comparing) {
        blocks_copied += purr_arena_commit_changed(arena, state, (uint64_t)w->stamp, digest);
    } else {
        purr_arena_commit(arena, state, (uint64_t)w->stamp, digest);
        blocks_copied += changed;
    }
    digests = purr_hash_more(digests ? digests : PURR_HASH_START, &digest, sizeof digest);
    if (everything) images_whole++; // The arena was marked whole; the counters keep their old image names
    else images_in_parts++;
    if (measuring) {
        blocks_changed += changed;
        blocks_in_all += before;
        image_ns += purr_time_now_ns() - began;
    }
    if (checking) {
        const uint64_t counting = measuring ? purr_time_now_ns() : 0;
        const int64_t page = purr_arena_differs(arena, state);
        if (page >= 0) {
            char what[128];
            const uint8_t *now = purr_arena_page_at(arena, (uint32_t)page);
            const uint8_t *was = purr_page_data(state->pages->page[page]);
            uint32_t offset = 0;
            while (offset < PURR_ARENA_PAGE && now[offset] == was[offset]) offset++;
            b3World_Describe(w->id, now + offset, what, sizeof what);
            fprintf(stderr, "Box3D wrote page %lld of its arena without saying so: byte %u is in %s\n", (long long)page, offset, what);
            abort();
        }
        if (measuring) counting_ns += purr_time_now_ns() - counting;
    }
}

// The fields the step leaves a body's place and speeds in, to write: the ones
// code reads and writes, and the package's own, which say where the last step
// left it.
typedef struct body_places {
    float *now[PLACE];
    float *step[PLACE];
} body_places;

static body_places places_of(purr_rows *rows)
{
    body_places to;
    for (size_t k = 0; k < PLACE; k++) {
        to.now[k] = purr_rows_floats_mut(rows, 0, NOW + k * sizeof(float));
        to.step[k] = purr_rows_floats_mut(rows, 0, STEP + k * sizeof(float));
    }
    return to;
}

// For Leave: whether a kinematic body's speeds are the ones it was sent at (SENT), from here on, written where its
// component doesn't say so. Whether it did say another
static bool sent_as(purr_rows *rows, const uint32_t row, const bool sent)
{
    const uint32_t flags = (uint32_t)purr_rows_ints(rows, 0, WEIGHT)[row];
    const uint32_t bit = (uint32_t)SENT << 24; // `weighed` is the last of the four bytes
    if (((flags & bit) != 0) == sent) return false;
    purr_rows_ints_mut(rows, 0, WEIGHT)[row] = (int32_t)(flags ^ bit);
    return true;
}

// The system Leave: where the step left each body, into its component, for the
// bodies the step says something of (note_left). Of any other, a field is read
// to find that out, and nothing else: a world with little moving costs it
// little.
//
// A body the step moved, and left awake, is written from where the step left
// it. One that fell asleep in it, or that code wrote to and the step then left
// alone, is asked for, unless its component says it's where the last step left
// it, and still: its component gets what Box3D has, so that the next tick's
// Enter finds nothing written.
//
// Whether it's asleep is written the same way, where its component doesn't say
// so already: awake for a body the step moved, and what Box3D says for one
// it's asked about. Any other is as its component says, as nothing else puts
// a body to sleep or wakes one without the step moving it, but in a tick whose
// step put bodies to sleep for code (`slept`): Box3D took the bodies that
// touched them along, so each body that was awake and that the step says
// nothing of is asked whether it still is. Only such a tick reads more of
// those bodies than which they are.
//
// The fields are only asked for to write once a body has something to write,
// so a run of bodies at rest leaves every one of them shared with the match's
// snapshots. Runs go to several threads at once: each reads what the step
// says, and writes its own rows.
void b3t_leave(purr_rows *rows, const physics *p)
{
    if (!p->moved) return; // Nothing stepped: every body is where its component says
    if (lost_count > 0) say_lost(rows);
    const uint32_t count = purr_rows_count(rows);
    // Which body each is: all that's read of most. Nothing here writes these, so they stay where they are
    const int32_t *ids = purr_rows_ints(rows, 0, offsetof(body, id));
    const int32_t *ids_high = purr_rows_ints(rows, 0, offsetof(body, id) + 4);
    // Whether each is asleep, by its component, and what Box3D has it as: read of the bodies below
    const int32_t *flags = purr_rows_ints(rows, 0, FLAGS);
    const int32_t *types = purr_rows_ints(rows, 0, offsetof(body, step_type));
    const uint32_t *steps = left_steps;
    const uint32_t room = left_room;
    const uint32_t step = stepped;
    const bool lulled = slept;
    // A run whose bodies' indices lie between two the step said nothing of, or near, has no body it said anything
    // of: no row has anything to write or to be asked, and none is read. The span is kept with what the rows' ids
    // hold (kept.inc, By span), so it's found without reading them. Not in a tick whose step put bodies to sleep
    // for code, when a body the step says nothing of may be asked whether it's still awake
    const uint64_t key = lulled ? 0 : content_key(rows, 'L', 0, offsetof(body, id), 4);
    uint32_t low = 0;
    uint32_t high = 0;
    const bool spanned = span_of(key, &low, &high);
    if (spanned && !said_between(low, high)) {
        __atomic_add_fetch(&spans_left, 1, __ATOMIC_RELAXED);
        return;
    }
    if (key && !spanned) { // Once for what the ids hold: a run of crates that move is asked every tick, and found
        low = UINT32_MAX;
        high = 0;
        for (uint32_t i = 0; i < count; i++) {
            if (!purr_rows_has(rows, i)) continue;
            const uint32_t index = (uint32_t)ids[i];
            if (index < low) low = index;
            if (index > high) high = index;
        }
        span_put(key, low, high);
    }
    body_places to = {0};
    int32_t *flags_to = NULL;
    const float *sleep_now = NULL;
    float *sleep_to = NULL;
    bool writing = false;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t index = (uint32_t)ids[i];
        const bool said = index < room && steps[index] == step;
        // The step says nothing of it: it's as its component says, but where bodies were put to sleep for
        // code, and this one was awake, and isn't one that never moves
        if (!said && (!lulled || index == 0 || flags_step_asleep(flags[i]) || types[i] == b3_staticBody)) continue;
        if (!purr_rows_has(rows, i)) continue; // An entity that left the chunk, maybe with its body
        const left *l = said ? &lefts[index] : NULL;
        const int64_t id = (int64_t)((uint64_t)index | (uint64_t)(uint32_t)ids_high[i] << 32);
        if (l && l->id != id) continue; // Another body's, which has the index now: this one is gone
        float asked[PLACE];
        const float *where = NULL;
        bool asleep = false;
        float want_sleep = 0.0f;
        if (l && l->awake) {
            where = l->place;
            want_sleep = l->sleep_time;
        } else {
            const b3BodyId body_id = body_of(active, id);
            if (!b3Body_IsValid(body_id)) continue;
            // One that's out of the world is as its component says (sync_body), but one that was sent somewhere as it
            // went out, which is still now
            if (!b3Body_IsEnabled(body_id)) {
                if (types[i] != b3_kinematicBody || !sent_as(rows, i, false)) continue;
                if (!writing) {
                    to = places_of(rows);
                    writing = true;
                }
                for (int k = STILL; k < PLACE; k++) to.now[k][i] = to.step[k][i] = 0;
                continue;
            }
            asleep = b3Body_GetType(body_id) != b3_staticBody && !b3Body_IsAwake(body_id);
            if (!l && !asleep) continue; // Awake, and the step would have said so
            // Its fields as they are now, the ones this run wrote to among them: asked for here, as it's rare
            const body_fields f = fields_of(rows);
            bool rests = true; // Where the last step left it, and still, by what its component says
            for (int k = 0; k < PLACE; k++) rests &= f.now[k][i] == f.step[k][i];
            for (int k = STILL; k < PLACE; k++) rests &= f.now[k][i] == 0;
            if (!rests) {
                place_of(asked, b3Body_GetPosition(body_id), b3Body_GetRotation(body_id), b3Body_GetLinearVelocity(body_id),
                         b3Body_GetAngularVelocity(body_id));
                where = asked;
            }
        }
        const int32_t left_as = flags_left(flags[i], asleep);
        if (left_as != flags[i]) {
            if (!flags_to) { // What's written is what's read from here on
                flags_to = purr_rows_ints_mut(rows, 0, FLAGS);
                flags = flags_to;
            }
            flags_to[i] = left_as;
        }
        if (!sleep_now) sleep_now = purr_rows_floats(rows, 0, offsetof(body, step_sleep_time));
        if (sleep_now[i] != want_sleep) {
            if (!sleep_to) {
                sleep_to = purr_rows_floats_mut(rows, 0, offsetof(body, step_sleep_time));
                sleep_now = sleep_to;
            }
            sleep_to[i] = want_sleep;
        }
        if (!where) continue;
        if (!writing) {
            to = places_of(rows);
            writing = true;
        }
        for (int k = 0; k < PLACE; k++) to.now[k][i] = to.step[k][i] = where[k];
        if (types[i] == b3_kinematicBody) (void)sent_as(rows, i, l && l->awake && l->sent);
    }
}

// ---------------------------------------------------------------------------
// Questions
//
// What code asks of the world without changing it: what a ray, or a shape
// that's moved, meets first; what a shape overlaps; and what's in a sensor.
// Each is asked of the state a stamp names, when C's live world is at it
// (at), and none of them does anything to that world: Box3D's own queries
// write nothing, so its resident state stays as it was.
//
// An answer is the same on every machine for the same state, and doesn't go
// by how Box3D happens to have its shapes in its trees:
// - What each shape says of a ray or a shape that's cast at it is worked out
//   from the shape, where its body is and the cast alone, in plain floats.
// - The nearest of them is the one with the least fraction, and of several
//   at the same fraction the one whose shape was made first (its handle).
//   Box3D's trees are only asked for the shapes that could be it: the search
//   is cut short a little past the nearest so far, never at it, so a shape
//   as near is looked at whichever comes first (clip).
// - What a shape overlaps, and what's in a sensor, come back in the order of
//   their bodies' ids, each body once.
//
// A sensor is in no one's way, so none of these finds one: what's in it is
// what to ask of it (b3t_inside). And a body whose entity was destroyed is
// still in the world until the next step, as is a part's shape: the match
// lists both (Physics.gone, Physics.goneShapes), and they're passed by.
//
// Systems that ask run on the tick's threads, several at once, so nothing
// here keeps anything between calls but the live world, and another resident
// state is restored (b3t_rebuild) one thread at a time.

static uint32_t rebuilding; // A lock: 1 while a thread restores a world for a question

// A thread that finds it taken waits as the pool's threads wait for work (engine/src/jobs.c, work): a pause between
// looks, and after REBUILD_LOOKS of them the rest of its time slice given up, while the one that has it restores a
// world. Looks with nothing between them never let the thread sanitizer's own lock on the flag go to the release
// (Box2D's find_begin hung so).
#define REBUILD_LOOKS 256u

static void rebuild_pause(void)
{
#if defined(__x86_64__) || defined(__i386__)
    __builtin_ia32_pause();
#elif defined(__aarch64__)
    __asm__ __volatile__("yield");
#endif
}

static void rebuild_begin(void)
{
    for (uint32_t looks = 0; __atomic_exchange_n(&rebuilding, 1u, __ATOMIC_ACQUIRE); looks++) {
        if (looks < REBUILD_LOOKS) rebuild_pause();
        else purr_yield();
    }
}

static void rebuild_end(void)
{
    __atomic_store_n(&rebuilding, 0u, __ATOMIC_RELEASE);
}

// C's world at this state, or NULL.
static world *at(const int64_t stamp)
{
    return live.made && live.stamp == stamp ? &live : NULL;
}

// Whether C has a world at this state to ask. A match nothing stepped has no
// state yet, and nothing to find in it. A meter is what it was in the match's last step (`units`): a program that
// joined the match has stepped nothing yet, and Box3D's tolerances go by it.
bool b3t_find(const int64_t stamp, const float units)
{
    purr_ticks_settle(); // A view's question, while a tick beside the frame steps this world: once it has
    if (stamp == 0) return false;
    // Another of the tick's threads may be restoring it (b3t_rebuild): the look waits for that one, never reads a
    // world half restored
    rebuild_begin();
    b3t_length_units(units);
    const bool there = at(stamp) != NULL;
    rebuild_end();
    return there;
}

// The world at this state, restored from the match's pages of it, for a
// question asked where C's world is at another: a view of a tick this machine
// ran a while ago, or a system that runs ahead of the step in a tick that goes
// back to an older state. The next tick restores its own. One thread at a
// time; a question that finds the world there asks it as it is.
void b3t_rebuild(const purr_resident *state)
{
    if (state->stamp == 0 || !state->pages) return;
    purr_ticks_settle();
    rebuild_begin();
    if (!at(state->stamp)) { // No other thread restored it meanwhile
        restore_state(state);
        rebuilds++;
    }
    rebuild_end();
}

// A question, and its answer so far.
typedef struct asked {
    int64_t ignore;
    bool include_sensors;
    const int64_t *gone; // The bodies whose entities are destroyed, which the next step removes
    int32_t gone_count;
    const int64_t *gone_shapes; // ...and the parts' shapes
    int32_t gone_shape_count;
    bool ray; // A ray says nothing of what it starts inside
    bool hit;
    int64_t shape; // The nearest so far
    b3Vec3 point;
    b3Vec3 normal;
    float fraction;
} asked;

static bool finite3(const purr_float3 v)
{
    return v.x - v.x == 0 && v.y - v.y == 0 && v.z - v.z == 0; // Neither NaN nor infinite
}

// Whether a question passes a shape by: a sensor, or one whose entity is no
// more.
static bool passed(const asked *a, const b3ShapeId shape)
{
    if (!a->include_sensors && b3Shape_IsSensor(shape)) return true;
    if (a->gone_shape_count > 0) {
        const int64_t named = handle(shape.index1, shape.generation);
        for (int32_t i = 0; i < a->gone_shape_count; i++) {
            if (a->gone_shapes[i] == named) return true;
        }
    }
    if (a->ignore || a->gone_count > 0) {
        const b3BodyId on = b3Shape_GetBody(shape);
        const int64_t named = handle(on.index1, on.generation);
        if (named == a->ignore) return true;
        for (int32_t i = 0; i < a->gone_count; i++) {
            if (a->gone[i] == named) return true;
        }
    }
    return false;
}

// How far Box3D goes on looking, once something was found at `fraction`: a
// little past it. What a shape says of a cast doesn't go by this (it's worked
// out before it's compared), but a shape exactly as near as the nearest has
// to be looked at whichever of the two Box3D comes to first, and one that's
// cut off right at the nearest might not be.
static float clip(const float fraction)
{
    const float past = fraction * 1.0001f + 0.000001f;
    return past < 1.0f ? past : 1.0f;
}

static float nearest(const b3ShapeId shape, const b3Pos point, const b3Vec3 normal, const float fraction, const uint64_t material,
                     const int triangle, const int child, void *context)
{
    (void)material;
    (void)triangle;
    (void)child;
    asked *a = context;
    if ((a->ray && fraction == 0.0f) || passed(a, shape)) return -1.0f; // Not this one: go on as before
    const int64_t named = handle(shape.index1, shape.generation);
    if (!a->hit || fraction < a->fraction || (fraction == a->fraction && named < a->shape)) {
        a->hit = true;
        a->shape = named;
        a->point = b3ToVec3(point);
        a->normal = normal;
        a->fraction = fraction;
    }
    return clip(a->fraction);
}

static found answer(const world *w, const asked *a)
{
    found out;
    memset(&out, 0, sizeof out);
    if (!a->hit) return out;
    const b3BodyId on = b3Shape_GetBody(shape_of(w, a->shape));
    out.body = handle(on.index1, on.generation);
    out.shape = a->shape;
    out.point = float3(a->point);
    out.normal = float3(a->normal);
    out.fraction = a->fraction;
    return out;
}

// The first thing a ray from one point to another meets: the body and its
// shape, where, the shape's surface there, and how far along. Nothing, for a
// ray that meets nothing, and of what it starts inside. Sensors are passed by
// unless `include_sensors`.
found b3t_ray(const int64_t stamp, const purr_float3 from, const purr_float3 to, const int64_t *gone, const int32_t gone_count,
              const int64_t *gone_shapes, const int32_t gone_shape_count, const int64_t ignore, const bool include_sensors,
              const int64_t query_category, const int64_t query_mask)
{
    asked a = {.ignore = ignore, .include_sensors = include_sensors, .gone = gone, .gone_count = gone_count, .gone_shapes = gone_shapes,
               .gone_shape_count = gone_shape_count, .ray = true};
    const world *w = at(stamp);
    if (!w || !finite3(from) || !finite3(to)) return answer(w, &a);
    const b3Vec3 along = b3Sub(vec(to), vec(from));
    if (!finite3(float3(along))) return answer(w, &a);
    b3World_CastRay(w->id, b3ToPos(vec(from)), along, (b3QueryFilter){.categoryBits=(uint64_t)query_category, .maskBits=(uint64_t)query_mask}, nearest, &a);
    return answer(w, &a);
}

// A shape as Box3D's queries take one: its corners, or the middle of its
// round parts, around where it's asked about, and how far it reaches past
// them.
typedef struct probe {
    b3Vec3 points[8];
    b3ShapeProxy proxy;
    bool good; // Its sizes are numbers
} probe;

static bool finite1(const float x)
{
    return x - x == 0;
}

static bool sound(purr_quaternion q);

static probe box_probe(const box *s, const purr_quaternion rotation)
{
    probe p;
    p.good = finite3(s->size) && finite3(s->offset) && sound(s->rotation);
    const b3Quat q = quat(rotation);
    const b3Vec3 half = {0.5f * b3AbsFloat(s->size.x), 0.5f * b3AbsFloat(s->size.y), 0.5f * b3AbsFloat(s->size.z)};
    const bool turned = !unturned(s->rotation);
    const b3Quat own = quat(s->rotation);
    for (int i = 0; i < 8; i++) {
        const b3Vec3 out = {i & 1 ? half.x : -half.x, i & 2 ? half.y : -half.y, i & 4 ? half.z : -half.z};
        // Turned by its own rotation around its offset, and then the whole of it by the one it's asked about with
        const b3Vec3 corner = turned ? b3Add(vec(s->offset), b3RotateVector(own, out))
                                     : (b3Vec3){s->offset.x + out.x, s->offset.y + out.y, s->offset.z + out.z};
        p.points[i] = b3RotateVector(q, corner);
    }
    p.proxy = (b3ShapeProxy){p.points, 8, 0.0f};
    return p;
}

static probe sphere_probe(const sphere *s, const purr_quaternion rotation)
{
    probe p;
    p.good = finite1(s->radius) && finite3(s->offset);
    p.points[0] = b3RotateVector(quat(rotation), vec(s->offset));
    p.proxy = (b3ShapeProxy){p.points, 1, b3AbsFloat(s->radius)};
    return p;
}

// As a capsule on a body is: along its y turned by its rotation, `height` from
// end to end.
static probe capsule_probe(const capsule *s, const purr_quaternion rotation)
{
    probe p;
    p.good = finite1(s->radius) && finite1(s->height) && finite3(s->offset) && sound(s->rotation);
    const b3Quat q = quat(rotation);
    const float radius = b3AbsFloat(s->radius);
    const b3Capsule pill = capsule_of(s, radius);
    p.points[0] = b3RotateVector(q, pill.center1);
    p.points[1] = b3RotateVector(q, pill.center2);
    p.proxy = (b3ShapeProxy){p.points, 2, radius};
    return p;
}

static bool sound(const purr_quaternion q)
{
    return finite1(q.value.x) && finite1(q.value.y) && finite1(q.value.z) && finite1(q.value.w);
}

// The first thing a shape meets that's moved from one place to another,
// turned as it's said and without turning on the way: as a ray's answer, with
// the point where the two touch. What the shape is in where it starts is met
// there, at no way along, and that has no surface to say; or, without
// `include_start`, passed by as a ray passes what it starts inside. Sensors
// are passed by unless `include_sensors`.
static found cast(const int64_t stamp, probe p, const purr_float3 from, const purr_float3 to, const int64_t *gone,
                  const int32_t gone_count, const int64_t *gone_shapes, const int32_t gone_shape_count, const int64_t ignore,
                  const bool include_sensors, const bool include_start, const int64_t query_category, const int64_t query_mask)
{
    asked a = {.ignore = ignore, .include_sensors = include_sensors, .gone = gone, .gone_count = gone_count, .gone_shapes = gone_shapes,
               .gone_shape_count = gone_shape_count, .ray = !include_start};
    const world *w = at(stamp);
    if (!w || !p.good || !finite3(from) || !finite3(to)) return answer(w, &a);
    const b3Vec3 along = b3Sub(vec(to), vec(from));
    if (!finite3(float3(along))) return answer(w, &a);
    p.proxy.points = p.points; // Where they are now: the probe came by value
    b3World_CastShape(w->id, b3ToPos(vec(from)), &p.proxy, along, (b3QueryFilter){.categoryBits=(uint64_t)query_category, .maskBits=(uint64_t)query_mask}, nearest, &a);
    return answer(w, &a);
}

found b3t_cast_box(const int64_t stamp, const box *s, const purr_float3 from, const purr_quaternion rotation, const purr_float3 to,
                   const int64_t *gone, const int32_t gone_count, const int64_t *gone_shapes, const int32_t gone_shape_count,
                   const int64_t ignore, const bool include_sensors, const bool include_start, const int64_t query_category,
                   const int64_t query_mask)
{
    probe p = box_probe(s, rotation);
    p.good = p.good && sound(rotation);
    return cast(stamp, p, from, to, gone, gone_count, gone_shapes, gone_shape_count, ignore, include_sensors, include_start,
                query_category, query_mask);
}

found b3t_cast_sphere(const int64_t stamp, const sphere *s, const purr_float3 from, const purr_quaternion rotation,
                      const purr_float3 to, const int64_t *gone, const int32_t gone_count, const int64_t *gone_shapes,
                      const int32_t gone_shape_count, const int64_t ignore, const bool include_sensors, const bool include_start,
                      const int64_t query_category, const int64_t query_mask)
{
    probe p = sphere_probe(s, rotation);
    p.good = p.good && sound(rotation);
    return cast(stamp, p, from, to, gone, gone_count, gone_shapes, gone_shape_count, ignore, include_sensors, include_start,
                query_category, query_mask);
}

found b3t_cast_capsule(const int64_t stamp, const capsule *s, const purr_float3 from, const purr_quaternion rotation,
                       const purr_float3 to, const int64_t *gone, const int32_t gone_count, const int64_t *gone_shapes,
                       const int32_t gone_shape_count, const int64_t ignore, const bool include_sensors, const bool include_start,
                       const int64_t query_category, const int64_t query_mask)
{
    probe p = capsule_probe(s, rotation);
    p.good = p.good && sound(rotation);
    return cast(stamp, p, from, to, gone, gone_count, gone_shapes, gone_shape_count, ignore, include_sensors, include_start,
                query_category, query_mask);
}

// All-hit queries keep a small result on the stack and grow only for actual
// hits. The native query reports the first hit of each collider (a mesh too).
typedef struct cast_hits {
    asked filter;
    found *items;
    int32_t count, room;
    found few[32];
} cast_hits;

static float collect_cast_hit(const b3ShapeId shape, const b3Pos point, const b3Vec3 normal,
                              const float fraction, const uint64_t material, const int triangle, const int child, void *context)
{
    (void)material;
    (void)triangle;
    (void)child;
    cast_hits *hits = context;
    if ((hits->filter.ray && fraction == 0.0f) || passed(&hits->filter, shape)) return -1.0f;
    const b3BodyId on = b3Shape_GetBody(shape);
    const int64_t body = handle(on.index1, on.generation);
    const int64_t id = handle(shape.index1, shape.generation);
    const int32_t most = (int32_t)(UINT32_C(0x40000000) / sizeof *hits->items);
    if (hits->count == most) purr_out_of_memory();
    if (hits->count == hits->room) {
        const int32_t more = hits->room > most / 2 ? most : hits->room * 2;
        found *items = purr_alloc((size_t)more * sizeof *items);
        memcpy(items, hits->items, (size_t)hits->count * sizeof *items);
        if (hits->items != hits->few) free(hits->items);
        hits->items = items;
        hits->room = more;
    }
    found *hit = &hits->items[hits->count++];
    memset(hit, 0, sizeof *hit); // Output list padding is match state too.
    hit->body = body;
    hit->shape = id;
    hit->point = float3(b3ToVec3(point));
    hit->normal = float3(normal);
    hit->fraction = fraction;
    return 1.0f; // Keep the entire sweep: a nearer hit never clips the rest.
}

static int cast_hit_order(const void *a, const void *b)
{
    const found *x = a, *y = b;
    if (x->fraction != y->fraction) return x->fraction < y->fraction ? -1 : 1;
    return x->shape < y->shape ? -1 : x->shape > y->shape;
}

static void give_hits(cast_hits *hits, purr_list_out *out)
{
    if (hits->count) {
        void *room = purr_list_out_room(out, (uint32_t)hits->count);
        if (!room) purr_out_of_memory();
        memcpy(room, hits->items, (size_t)hits->count * sizeof *hits->items);
    }
    purr_list_out_count(out, (uint32_t)hits->count);
    if (hits->items != hits->few) free(hits->items);
}

static void give_cast_hits(cast_hits *hits, purr_list_out *out)
{
    if (hits->count > 1) qsort(hits->items, (size_t)hits->count, sizeof *hits->items, cast_hit_order);
    give_hits(hits, out);
}

void b3t_ray_all(purr_list_out *out, const int64_t stamp, const purr_float3 from, const purr_float3 to,
                  const int64_t *gone, const int32_t gone_count, const int64_t *gone_shapes, const int32_t gone_shape_count,
                  const int64_t ignore, const bool include_sensors, const int64_t query_category, const int64_t query_mask)
{
    purr_list_out_count(out, 0);
    const world *w = at(stamp);
    if (!w || !finite3(from) || !finite3(to)) return;
    const b3Vec3 along = b3Sub(vec(to), vec(from));
    if (!finite3(float3(along))) return;
    cast_hits hits;
    hits.filter = (asked){.ignore = ignore, .include_sensors = include_sensors, .gone = gone, .gone_count = gone_count,
                          .gone_shapes = gone_shapes, .gone_shape_count = gone_shape_count, .ray = true};
    hits.count = 0;
    hits.room = 32;
    hits.items = hits.few;
    b3World_CastRay(w->id, b3ToPos(vec(from)), along, (b3QueryFilter){.categoryBits=(uint64_t)query_category, .maskBits=(uint64_t)query_mask}, collect_cast_hit, &hits);
    give_cast_hits(&hits, out);
}

static void cast_all(purr_list_out *out, const int64_t stamp, probe p, const purr_float3 from, const purr_float3 to,
                     const int64_t *gone, const int32_t gone_count, const int64_t *gone_shapes, const int32_t gone_shape_count,
                     const int64_t ignore, const bool include_sensors, const int64_t query_category, const int64_t query_mask)
{
    purr_list_out_count(out, 0);
    const world *w = at(stamp);
    if (!w || !p.good || !finite3(from) || !finite3(to)) return;
    const b3Vec3 along = b3Sub(vec(to), vec(from));
    if (!finite3(float3(along))) return;
    cast_hits hits;
    hits.filter = (asked){.ignore = ignore, .include_sensors = include_sensors, .gone = gone, .gone_count = gone_count,
                          .gone_shapes = gone_shapes, .gone_shape_count = gone_shape_count};
    hits.count = 0;
    hits.room = 32;
    hits.items = hits.few;
    p.proxy.points = p.points;
    b3World_CastShape(w->id, b3ToPos(vec(from)), &p.proxy, along, (b3QueryFilter){.categoryBits=(uint64_t)query_category, .maskBits=(uint64_t)query_mask}, collect_cast_hit, &hits);
    give_cast_hits(&hits, out);
}

void b3t_cast_box_all(purr_list_out *out, const int64_t stamp, const box *shape, const purr_float3 from,
                         const purr_quaternion rotation, const purr_float3 to, const int64_t *gone, const int32_t gone_count,
                         const int64_t *gone_shapes, const int32_t gone_shape_count, const int64_t ignore, const bool include_sensors, const int64_t query_category, const int64_t query_mask)
{
    probe p = box_probe(shape, rotation);
    p.good = p.good && sound(rotation);
    cast_all(out, stamp, p, from, to, gone, gone_count, gone_shapes, gone_shape_count, ignore, include_sensors, query_category, query_mask);
}

void b3t_cast_sphere_all(purr_list_out *out, const int64_t stamp, const sphere *shape, const purr_float3 from,
                         const purr_quaternion rotation, const purr_float3 to, const int64_t *gone, const int32_t gone_count,
                         const int64_t *gone_shapes, const int32_t gone_shape_count, const int64_t ignore, const bool include_sensors, const int64_t query_category, const int64_t query_mask)
{
    probe p = sphere_probe(shape, rotation);
    p.good = p.good && sound(rotation);
    cast_all(out, stamp, p, from, to, gone, gone_count, gone_shapes, gone_shape_count, ignore, include_sensors, query_category, query_mask);
}

void b3t_cast_capsule_all(purr_list_out *out, const int64_t stamp, const capsule *shape, const purr_float3 from,
                         const purr_quaternion rotation, const purr_float3 to, const int64_t *gone, const int32_t gone_count,
                         const int64_t *gone_shapes, const int32_t gone_shape_count, const int64_t ignore, const bool include_sensors, const int64_t query_category, const int64_t query_mask)
{
    probe p = capsule_probe(shape, rotation);
    p.good = p.good && sound(rotation);
    cast_all(out, stamp, p, from, to, gone, gone_count, gone_shapes, gone_shape_count, ignore, include_sensors, query_category, query_mask);
}

// The bodies a question found, to give back each once, in the order of their
// ids.
typedef struct gathered {
    asked a;
    bool parts; // The shapes instead, each given with its body (give_parts)
    int64_t *bodies;
    int32_t count;
    int32_t room;
    int64_t few[64]; // Where they are until there are more
} gathered;

static void gather(gathered *g, const b3ShapeId shape)
{
    const b3BodyId on = b3Shape_GetBody(shape);
    if (g->count == g->room) {
        const int32_t more = g->room * 2;
        int64_t *bodies = purr_alloc((size_t)more * sizeof *bodies);
        memcpy(bodies, g->bodies, (size_t)g->count * sizeof *bodies);
        if (g->bodies != g->few) free(g->bodies);
        g->bodies = bodies;
        g->room = more;
    }
    g->bodies[g->count++] = g->parts ? handle(shape.index1, shape.generation) : handle(on.index1, on.generation);
}

static bool overlapped(const b3ShapeId shape, void *context)
{
    gathered *g = context;
    if (!passed(&g->a, shape)) gather(g, shape);
    return true; // And the rest
}

static int by_id(const void *a, const void *b)
{
    const int64_t x = *(const int64_t *)a;
    const int64_t y = *(const int64_t *)b;
    return x < y ? -1 : x > y;
}

// The bodies gathered into the match's list: each once, by its id.
static void give(gathered *g, purr_list_out *out)
{
    qsort(g->bodies, (size_t)g->count, sizeof *g->bodies, by_id);
    int32_t count = 0;
    for (int32_t i = 0; i < g->count; i++) {
        if (count == 0 || g->bodies[count - 1] != g->bodies[i]) g->bodies[count++] = g->bodies[i];
    }
    if (count > 0) memcpy(purr_list_out_room(out, (uint32_t)count), g->bodies, (size_t)count * sizeof *g->bodies);
    purr_list_out_count(out, (uint32_t)count);
    if (g->bodies != g->few) free(g->bodies);
}

// The shapes gathered into the match's list, each once, by its id, each
// followed by its body's id: two by two.
static void give_parts(const world *w, gathered *g, purr_list_out *out)
{
    qsort(g->bodies, (size_t)g->count, sizeof *g->bodies, by_id);
    int32_t count = 0;
    for (int32_t i = 0; i < g->count; i++) {
        if (count == 0 || g->bodies[count - 1] != g->bodies[i]) g->bodies[count++] = g->bodies[i];
    }
    if (count > 0) {
        int64_t *to = purr_list_out_room(out, (uint32_t)count * 2u);
        for (int32_t i = 0; i < count; i++) {
            const b3BodyId on = b3Shape_GetBody(shape_of(w, g->bodies[i]));
            to[2 * i] = g->bodies[i];
            to[2 * i + 1] = handle(on.index1, on.generation);
        }
    }
    purr_list_out_count(out, (uint32_t)count * 2u);
    if (g->bodies != g->few) free(g->bodies);
}

// The bodies with a shape that a shape at a place overlaps, or touches: a
// sensor's only with `include_sensors`; or, where `parts`, those shapes, each
// with its body (give_parts).
static void overlap(purr_list_out *out, const int64_t stamp, probe p, const purr_float3 at_place, const int64_t *gone,
                    const int32_t gone_count, const int64_t *gone_shapes, const int32_t gone_shape_count, const bool include_sensors,
                    const bool parts, const int64_t query_category, const int64_t query_mask)
{
    gathered g;
    g.a = (asked){.include_sensors = include_sensors, .gone = gone, .gone_count = gone_count, .gone_shapes = gone_shapes,
                  .gone_shape_count = gone_shape_count};
    g.parts = parts;
    g.bodies = g.few;
    g.count = 0;
    g.room = (int32_t)(sizeof g.few / sizeof g.few[0]);
    const world *w = at(stamp);
    if (w && p.good && finite3(at_place)) {
        p.proxy.points = p.points;
        b3World_OverlapShape(w->id, b3ToPos(vec(at_place)), &p.proxy, (b3QueryFilter){.categoryBits=(uint64_t)query_category, .maskBits=(uint64_t)query_mask}, overlapped, &g);
    }
    if (parts && w)
        give_parts(w, &g, out);
    else
        give(&g, out); // (with no world, none were gathered)
}

void b3t_overlap_box(purr_list_out *out, const int64_t stamp, const box *s, const purr_float3 at_place, const purr_quaternion rotation,
                     const int64_t *gone, const int32_t gone_count, const int64_t *gone_shapes, const int32_t gone_shape_count,
                     const bool include_sensors, const bool parts, const int64_t query_category, const int64_t query_mask)
{
    probe p = box_probe(s, rotation);
    p.good = p.good && sound(rotation);
    overlap(out, stamp, p, at_place, gone, gone_count, gone_shapes, gone_shape_count, include_sensors, parts, query_category, query_mask);
}

void b3t_overlap_sphere(purr_list_out *out, const int64_t stamp, const sphere *s, const purr_float3 at_place,
                        const purr_quaternion rotation, const int64_t *gone, const int32_t gone_count, const int64_t *gone_shapes,
                        const int32_t gone_shape_count, const bool include_sensors, const bool parts, const int64_t query_category, const int64_t query_mask)
{
    probe p = sphere_probe(s, rotation);
    p.good = p.good && sound(rotation);
    overlap(out, stamp, p, at_place, gone, gone_count, gone_shapes, gone_shape_count, include_sensors, parts, query_category, query_mask);
}

void b3t_overlap_capsule(purr_list_out *out, const int64_t stamp, const capsule *s, const purr_float3 at_place,
                         const purr_quaternion rotation, const int64_t *gone, const int32_t gone_count, const int64_t *gone_shapes,
                         const int32_t gone_shape_count, const bool include_sensors, const bool parts, const int64_t query_category, const int64_t query_mask)
{
    probe p = capsule_probe(s, rotation);
    p.good = p.good && sound(rotation);
    overlap(out, stamp, p, at_place, gone, gone_count, gone_shapes, gone_shape_count, include_sensors, parts, query_category, query_mask);
}

// The bodies with a shape in a sensor, as the last step found them: Box3D
// keeps each sensor's, and they're in the world's resident state, so a world
// restored from it says the same. Of up to three sensors, an entity's.
void b3t_inside(purr_list_out *out, const int64_t stamp, const int64_t first, const int64_t second, const int64_t third, const int64_t fourth,
                const int64_t *gone, const int32_t gone_count, const int64_t *gone_shapes, const int32_t gone_shape_count)
{
    gathered g;
    g.a = (asked){.gone = gone, .gone_count = gone_count, .gone_shapes = gone_shapes, .gone_shape_count = gone_shape_count};
    g.parts = false;
    g.bodies = g.few;
    g.count = 0;
    g.room = (int32_t)(sizeof g.few / sizeof g.few[0]);
    const world *w = at(stamp);
    const int64_t sensors[4] = {first, second, third, fourth};
    for (int k = 0; w && k < 4; k++) {
        const b3ShapeId sensor = shape_of(w, sensors[k]);
        if (sensors[k] == 0 || !b3Shape_IsValid(sensor)) continue;
        const int most = b3Shape_GetSensorCapacity(sensor);
        if (most == 0) continue;
        b3ShapeId *visitors = purr_alloc((size_t)most * sizeof *visitors);
        const int count = b3Shape_GetSensorData(sensor, visitors, most);
        for (int i = 0; i < count; i++) {
            // One that went since the step is in the sensor no more
            if (b3Shape_IsValid(visitors[i]) && !passed(&g.a, visitors[i])) gather(&g, visitors[i]);
        }
        free(visitors);
    }
    give(&g, out);
}

// A point where a body's shape touches another body's, as the last step left
// it (b3t_contacts): box3d.purr's Contacted.
typedef struct contacted {
    int64_t other;       // The other body
    int64_t shape;       // The asked body's shape...
    int64_t other_shape; // ...and the other's
    purr_float3 point;   // In the world
    purr_float3 normal;  // From the other towards the asked body: the way the asked one was pushed
    float separation;    // Negative where they overlap
    float impulse;       // How hard the step pushed the two apart there, over all its substeps
} contacted;

static int by_shapes(const void *a, const void *b)
{
    const int64_t *x = a, *y = b; // The other's shape, then the asked one's: no two contacts have both alike
    if (x[0] != y[0]) return x[0] < y[0] ? -1 : 1;
    return x[1] < y[1] ? -1 : x[1] > y[1];
}

// Where a body touches others, as the last step left them: each point of each
// of its contacts that touch, with the other body and the two shapes. Box3D
// keeps its contacts in the world's resident state (with what the next step
// warms from), so a world restored from it says the same. Contacts come in the
// order of the other's shape's handle, then the body's own, and each one's
// points in Box3D's order. A body whose entity was destroyed since the step,
// or a shape of a part that was, touches nothing. Asking changes nothing of
// the world, and costs nothing until it's asked.
void b3t_contacts(purr_list_out *out, const int64_t stamp, const int64_t body, const int64_t *gone, const int32_t gone_count,
                  const int64_t *gone_shapes, const int32_t gone_shape_count)
{
    purr_list_out_count(out, 0);
    const world *w = at(stamp);
    if (!w || body == 0) return;
    const b3BodyId id = body_of(w, body);
    if (!b3Body_IsValid(id)) return;
    const asked a = {.include_sensors = true, .gone = gone, .gone_count = gone_count, .gone_shapes = gone_shapes,
                     .gone_shape_count = gone_shape_count};
    for (int32_t i = 0; i < gone_count; i++) {
        if (gone[i] == body) return;
    }
    const int most = b3Body_GetContactCapacity(id);
    if (most == 0) return;
    b3ContactData *data = purr_alloc((size_t)most * sizeof *data);
    const int count = b3Body_GetContactData(id, data, most);
    // Each contact by its shapes, the other's first: [other shape, own shape, index]
    int64_t *order = purr_alloc((size_t)(count > 0 ? count : 1) * 3 * sizeof *order);
    int32_t kept = 0, points = 0;
    for (int i = 0; i < count; i++) {
        const bool mine = B3_ID_EQUALS(b3Shape_GetBody(data[i].shapeIdA), id);
        const b3ShapeId own = mine ? data[i].shapeIdA : data[i].shapeIdB, theirs = mine ? data[i].shapeIdB : data[i].shapeIdA;
        if (passed(&a, own) || passed(&a, theirs)) continue;
        order[kept * 3] = handle(theirs.index1, theirs.generation);
        order[kept * 3 + 1] = handle(own.index1, own.generation);
        order[kept * 3 + 2] = i;
        kept++;
        for (int m = 0; m < data[i].manifoldCount; m++) points += data[i].manifolds[m].pointCount;
    }
    if (kept > 1) qsort(order, (size_t)kept, 3 * sizeof *order, by_shapes);
    contacted *room = points > 0 ? purr_list_out_room(out, (uint32_t)points) : NULL;
    if (points > 0 && !room) purr_out_of_memory();
    int32_t n = 0;
    for (int32_t k = 0; k < kept; k++) {
        const b3ContactData *c = &data[order[k * 3 + 2]];
        const bool mine = B3_ID_EQUALS(b3Shape_GetBody(c->shapeIdA), id);
        const b3BodyId other = b3Shape_GetBody(mine ? c->shapeIdB : c->shapeIdA);
        // Box3D's points are where they are on each body's shape, from its center of mass: the point is half way
        // between the two, where the separation is measured (at rest, on the floor's top). Its normal goes from A to B
        const b3Vec3 center_a = b3ToVec3(b3Body_GetWorldCenter(b3Shape_GetBody(c->shapeIdA)));
        const b3Vec3 center_b = b3ToVec3(b3Body_GetWorldCenter(b3Shape_GetBody(c->shapeIdB)));
        for (int m = 0; m < c->manifoldCount; m++) {
            const b3Manifold *manifold = &c->manifolds[m];
            const b3Vec3 normal = mine ? b3Neg(manifold->normal) : manifold->normal;
            for (int p = 0; p < manifold->pointCount; p++) {
                const b3ManifoldPoint *point = &manifold->points[p];
                contacted *to = &room[n++];
                memset(to, 0, sizeof *to); // Output list padding is match state too
                to->other = handle(other.index1, other.generation);
                to->shape = order[k * 3 + 1];
                to->other_shape = order[k * 3];
                to->point = float3(b3MulSV(0.5f, b3Add(b3Add(center_a, point->anchorA), b3Add(center_b, point->anchorB))));
                to->normal = float3(normal);
                to->separation = point->separation;
                to->impulse = point->totalNormalImpulse;
            }
        }
    }
    purr_list_out_count(out, (uint32_t)n);
    free(order);
    free(data);
}

// ---------------------------------------------------------------------------
// The resident's own functions (purr/resident.h)

// The canonical bytes of the state `r` names, for a machine that has none of
// it: the stamp, then Box3D's image of the world and the geometry it names, as
// a world was written into the match before its state was resident.
static void pack_state(void *context, const purr_resident *r, purr_writer *w)
{
    (void)context;
    restore_state(r);
    // Canonical interning also mutates existing geometry directories. All
    // temporary writes must be discarded when packing restores this resident.
    purr_arena_touch_all(arena);
    int sizes[B3_SNAPSHOT_SECTIONS] = {0};
    int bases[B3_SNAPSHOT_SECTIONS] = {0};
    int size = b3World_GetSnapshotAt(live.id, NULL, 0, bases, sizes);
    int at = b3GetSnapshotHead();
    for (int i = 0; i < B3_SNAPSHOT_SECTIONS; i++) { // Each section right after the one before: nothing to keep in place
        bases[i] = at;
        at += sizes[i];
    }
    size = at;
    purr_write_u64(w, (uint64_t)r->stamp);
    purr_write_u32(w, (uint32_t)size);
    uint8_t *image = purr_write_space(w, (uint32_t)size);
    if (image) {
        const int written = b3World_GetSnapshotAt(live.id, image, size, bases, sizes);
        if (written != size) {
            fprintf(stderr, "Box3D's image of its world came out %d bytes where %d were counted\n", written, size);
            abort();
        }
    }
    const int geometry = b3World_GetSnapshotGeometry(live.id, NULL, 0);
    purr_write_u32(w, (uint32_t)geometry);
    uint8_t *bytes = purr_write_space(w, (uint32_t)geometry);
    if (bytes && geometry > 0) b3World_GetSnapshotGeometry(live.id, bytes, geometry);
    // Serialization interns geometry and changes the snapshot tracking in
    // the native world. Packing is a read of r: discard that temporary work,
    // including dirty pages whose last committed identity did not change.
    const bool others = purr_arena_restore(arena, r);
    load_struct(others);
    live.stamp = (int64_t)r->stamp;
    live.chain = r->stamp;
}

// Where those bytes are cut for a delta (purr_resident_kind.cuts): where each
// of the image's sections starts, which pack_state writes one right after
// another, and where the geometry does. Before the first are the stamp, the
// image's size, its header and its table of where the sections start, which
// are another every step; a section that grows moves the ones after it and
// leaves their bytes what they were, which is what a delta compares them by.
// From the bytes alone, whatever they are: the engine takes no place that is
// out of order or past their end.
static uint32_t state_cuts(void *context, const uint8_t *bytes, const uint32_t size, uint32_t *cuts, const uint32_t most)
{
    (void)context;
    enum { BEFORE = 12 }; // The stamp and the image's size
    const uint32_t head = (uint32_t)b3GetSnapshotHead();
    uint32_t image;
    if (size < BEFORE || most < B3_SNAPSHOT_SECTIONS + 1u) return 0;
    memcpy(&image, bytes + 8, sizeof image);
    if (image < head || image > size - BEFORE) return 0;
    uint32_t n = 0;
    for (uint32_t i = 0; i < B3_SNAPSHOT_SECTIONS; i++) {
        int32_t at;
        memcpy(&at, bytes + BEFORE + head - (B3_SNAPSHOT_SECTIONS - i) * sizeof at, sizeof at);
        if (at < 0 || (uint32_t)at > image) return 0;
        cuts[n++] = BEFORE + (uint32_t)at;
    }
    cuts[n++] = BEFORE + image;
    return n;
}

// The arena's state from canonical bytes, committed into `r`: a world made
// again, as a joining player's or a build that carries the match over makes it.
static bool unpack_state(void *context, purr_resident *r, purr_reader *rd, const uint32_t size)
{
    (void)context;
    (void)size;
    ready();
    const int64_t stamp = (int64_t)purr_read_u64(rd);
    const uint32_t image_size = purr_read_u32(rd);
    const uint8_t *image = purr_read_bytes(rd, image_size);
    const uint32_t geometry_size = purr_read_u32(rd);
    const uint8_t *geometry = purr_read_bytes(rd, geometry_size);
    if (rd->failed || !image || (geometry_size && !geometry)) return false;
    const purr_resident none = {0};
    turn_to(purr_resident_arena_for(kind, &none));
    on->made++;
    unmake();
    purr_arena_restore(arena, &none);
    make(workers_now());
    if (image_size > 0 && !b3World_Restore(live.id, image, (int)image_size, geometry, (int)geometry_size)) {
        fprintf(stderr, "Box3D can't read the match's physics world (%d bytes, and %d of geometry), because another build of the game made it\n",
                (int)image_size, (int)geometry_size);
        unmake(); // What was read by then is no one's: a match that starts would have it for its empty world
        purr_arena_restore(arena, &none);
        return false;
    }
    restores++;
    live.stamp = stamp;
    live.chain = (uint64_t)stamp;
    purr_arena_touch_all(arena);
    save_struct();
    purr_arena_commit(arena, r, (uint64_t)stamp, b3World_Digest(live.id));
    return true;
}

// Another build of the game's library left the world in the arena: it's this
// build's now, with its scratch and its callbacks.
static void relink_arena(void *context, purr_arena *a)
{
    (void)context;
    turn_to(a);
    const arena_user *u = purr_arena_user_read(a);
    if (u->magic != ARENA_MAGIC || purr_arena_stamp(a) == 0) return; // Nothing in it yet
    load_struct(false);
    live.stamp = (int64_t)purr_arena_stamp(a);
    live.chain = (uint64_t)live.stamp;
}

// Historical scenes contain plain geometry, never native world pointers.
typedef struct collider {
    int64_t body, shape;
    purr_entity entity, part;
    int32_t snaps;
    purr_float3 position;
    purr_quaternion rotation;
    purr_float3 points[8];
    int32_t count;
    float radius;
    bool sensor;
    uint8_t padding[3];
    int32_t geometry;
    int64_t category, mask;
} collider;
typedef struct hull_geometry { purr_float3 points[128]; purr_float4 planes[128]; int32_t count, faces; } hull_geometry;
_Static_assert(sizeof(collider) == 208 && offsetof(physics, pending) == 288, "historical scene ABI changed");

static b3Vec3 scene_vec(const purr_float3 p) { return vec(p); }
static purr_float3 scene_float(const b3Vec3 p) { return float3(p); }

static bool scene_real(const collider *c)
{
    if (c->count < 1 || c->count > 8 || !finite3(c->position) || !finite1(c->radius) || c->radius < 0 || !sound(c->rotation)) return false;
    for (int i = 0; i < c->count; i++) if (!finite3(c->points[i])) return false;
    return true;
}

// A mesh's or a terrain's record, by the box around it: its triangles stay in Box3D's world, which answers for them
// by the shape's handle (scene_surface). A map's triangles, listed, would be hundreds of megabytes a call.
enum { SCENE_SURFACE = -1 };

// The caller supplies a validated native body; geometry remains in its local frame. A mesh and a terrain are one
// record each (SCENE_SURFACE), or, `kept` past the shape's own life in a body's history, one a triangle.
static int scene_read(const world *w, const int64_t native_id, const bool kept, collider **out, hull_geometry **hulls, int *hull_count)
{
    *out = NULL; *hulls = NULL; *hull_count = 0;
    if (!w) return 0;
    const b3BodyId on = body_of(w, native_id);
    if (!b3Body_IsValid(on) || !b3Body_IsEnabled(on)) return 0;
    const int count = b3Body_GetShapeCount(on);
    if (count <= 0 || (size_t)count > SIZE_MAX / sizeof(b3ShapeId) || (size_t)count > SIZE_MAX / sizeof(collider)) return 0;
    b3ShapeId *shapes = malloc((size_t)count * sizeof *shapes);
    if (!shapes) return 0;
    const int got = b3Body_GetShapes(on, shapes, count);
    size_t room = (size_t)got;
    for (int i = 0; i < got && kept; i++) {
        if (b3Shape_GetType(shapes[i]) == b3_heightShape) {
            const b3HeightFieldData *height = b3Shape_GetHeightField(shapes[i]);
            const size_t extra = (size_t)2 * (size_t)(height->columnCount-1) * (size_t)(height->rowCount-1) - 1;
            if (extra > SIZE_MAX - room) { free(shapes); return 0; }
            room += extra;
            continue;
        }
        if (b3Shape_GetType(shapes[i]) != b3_meshShape) continue;
        const b3Mesh mesh = b3Shape_GetMesh(shapes[i]);
        if (!mesh.data || mesh.data->triangleCount < 1) { free(shapes); return 0; }
        const size_t extra = (size_t)mesh.data->triangleCount - 1;
        if (extra > SIZE_MAX - room) { free(shapes); return 0; }
        room += extra;
    }
    if (room > (1u << 30) / sizeof(collider) || room > SIZE_MAX / sizeof(collider)) { free(shapes); return 0; }
    collider *records = calloc(room, sizeof *records);
    if (!records) { free(shapes); return 0; }
    const b3WorldTransform pose = b3Body_GetTransform(on);
    int used = 0;
    for (int i = 0; i < got; i++) {
        const b3ShapeId id = shapes[i];
        collider c = {0};
        c.body = native_id;
        c.shape = handle(id.index1, id.generation);
        c.position = (purr_float3){(float)pose.p.x, (float)pose.p.y, (float)pose.p.z};
        c.rotation = turn(pose.q);
        c.sensor = b3Shape_IsSensor(id);
        const b3Filter filter = b3Shape_GetFilter(id);
        c.category = (int64_t)filter.categoryBits; c.mask = (int64_t)filter.maskBits;
        const b3ShapeType type = b3Shape_GetType(id);
        if (!kept && (type == b3_heightShape || type == b3_meshShape)) {
            b3AABB box;
            if (type == b3_heightShape) box = b3ComputeHeightFieldAABB(b3Shape_GetHeightField(id), b3Transform_identity);
            else {
                const b3Mesh mesh = b3Shape_GetMesh(id);
                if (!mesh.data) continue;
                box = b3ComputeMeshAABB(mesh.data, b3Transform_identity, mesh.scale);
            }
            c.geometry = SCENE_SURFACE;
            c.count = 8;
            for (int k = 0; k < 8; k++) c.points[k] = scene_float((b3Vec3){
                k & 1 ? box.upperBound.x : box.lowerBound.x,
                k & 2 ? box.upperBound.y : box.lowerBound.y,
                k & 4 ? box.upperBound.z : box.lowerBound.z});
            if (scene_real(&c)) records[used++] = c;
            continue;
        }
        switch (type) {
        case b3_sphereShape: {
            const b3Sphere shape = b3Shape_GetSphere(id);
            c.points[0] = scene_float(shape.center); c.count = 1; c.radius = shape.radius;
            break;
        }
        case b3_capsuleShape: {
            const b3Capsule shape = b3Shape_GetCapsule(id);
            c.points[0] = scene_float(shape.center1); c.points[1] = scene_float(shape.center2);
            c.count = 2; c.radius = shape.radius;
            break;
        }
        case b3_hullShape: {
            const b3HullData *shape = b3Shape_GetHull(id);
            if (!shape || shape->vertexCount < 1 || shape->vertexCount > 128 || shape->faceCount > 128) continue;
            const b3Plane *planes = b3GetHullPlanes(shape);
            bool is_box = shape->vertexCount == 8 && shape->faceCount == 6;
            for (int k = 0; is_box && k < 6; k++) {
                const b3Vec3 n = planes[k].normal;
                is_box = ((n.x == 1 || n.x == -1) && n.y == 0 && n.z == 0) ||
                    ((n.y == 1 || n.y == -1) && n.x == 0 && n.z == 0) ||
                    ((n.z == 1 || n.z == -1) && n.x == 0 && n.y == 0);
            }
            if (!is_box) {
                const size_t size = (size_t)(*hull_count + 1) * sizeof(hull_geometry);
                *hulls = purr_realloc(*hulls, (size_t)*hull_count * sizeof(hull_geometry), size);
                hull_geometry *g = *hulls + *hull_count;
                memset(g, 0, sizeof *g);
                g->count = shape->vertexCount; g->faces = shape->faceCount;
                const b3Vec3 *points = b3GetHullPoints(shape);
                for (int k=0;k<g->count;k++) g->points[k] = scene_float(points[k]);
                for (int k=0;k<g->faces;k++) g->planes[k] = (purr_float4){planes[k].normal.x,planes[k].normal.y,planes[k].normal.z,planes[k].offset};
                c.geometry = ++*hull_count;
                c.count = 8;
                for (int k=0;k<8;k++) c.points[k] = scene_float((b3Vec3){
                    k&1 ? shape->aabb.upperBound.x : shape->aabb.lowerBound.x,
                    k&2 ? shape->aabb.upperBound.y : shape->aabb.lowerBound.y,
                    k&4 ? shape->aabb.upperBound.z : shape->aabb.lowerBound.z});
                break;
            }
            c.count = shape->vertexCount; c.radius = 0;
            const b3Vec3 *points = b3GetHullPoints(shape);
            if (!points) continue;
            for (int k = 0; k < c.count; k++) c.points[k] = scene_float(points[k]);
            break;
        }
        case b3_heightShape: {
            const b3HeightFieldData *height = b3Shape_GetHeightField(id);
            const uint8_t *materials = b3GetHeightFieldMaterialIndices(height);
            const int cells = (height->columnCount-1)*(height->rowCount-1);
            c.count = 3;
            for (int k=0;k<2*cells;k++) {
                if (materials[k/2] == B3_HEIGHT_FIELD_HOLE) continue;
                const b3Triangle triangle = b3GetHeightFieldTriangle(height,k);
                for (int j=0;j<3;j++) c.points[j] = scene_float(triangle.vertices[j]);
                if (scene_real(&c)) records[used++] = c;
            }
            continue;
        }
        case b3_meshShape: {
            // A history retains triangle values, never arena pointers.
            const b3Mesh mesh = b3Shape_GetMesh(id);
            const b3Vec3 *vertices = b3GetMeshVertices(mesh.data);
            const b3MeshTriangle *triangles = b3GetMeshTriangles(mesh.data);
            if (!vertices || !triangles) continue;
            c.count = 3;
            const bool mirrored = (mesh.scale.x < 0) ^ (mesh.scale.y < 0) ^ (mesh.scale.z < 0);
            for (int k = 0; k < mesh.data->triangleCount; k++) {
                const b3MeshTriangle t = triangles[k];
                c.points[0] = scene_float(b3Mul(mesh.scale, vertices[t.index1]));
                c.points[1] = scene_float(b3Mul(mesh.scale, vertices[mirrored ? t.index3 : t.index2]));
                c.points[2] = scene_float(b3Mul(mesh.scale, vertices[mirrored ? t.index2 : t.index3]));
                if (scene_real(&c)) records[used++] = c;
            }
            continue;
        }
        default: continue;
        }
        if (scene_real(&c)) records[used++] = c;
    }
    free(shapes);
    *out = records;
    return used;
}

// Of the world that was asked for (b3t_find): a view asks before any tick has opened one here
void b3t_read_colliders(const int64_t handle, purr_list_out *out, purr_list_out *hull_out)
{
    collider *records; hull_geometry *hulls; int hull_count;
    const int count = scene_read(live.made ? &live : NULL, handle, false, &records, &hulls, &hull_count);
    void *hull_room = hull_count ? purr_list_out_room(hull_out, (uint32_t)hull_count) : NULL;
    if (hull_room) memcpy(hull_room,hulls,(size_t)hull_count*sizeof *hulls);
    purr_list_out_count(hull_out,hull_room ? (uint32_t)hull_count : 0);
    free(hulls);
    void *room = count ? purr_list_out_room(out, (uint32_t)count) : NULL;
    if (room) memcpy(room, records, (size_t)count * sizeof *records);
    purr_list_out_count(out, room ? (uint32_t)count : 0);
    free(records);
}

// Opt-in belongs to the body, even when it is disabled or has no shapes.
// Otherwise removing its final collider would also hide its older history.
typedef struct selected_entry { int64_t order, key; bool value; uint8_t padding[7]; } selected_entry;
_Static_assert(sizeof(selected_entry)==24,"history selection map ABI changed");
static uint32_t selected_hash(const void *key) { return purr_map_hash_bytes(key,sizeof(int64_t)); }
static bool selected_equal(const void *a,const void *b) { return memcmp(a,b,sizeof(int64_t))==0; }
static const purr_map_kind selected_kind={sizeof(selected_entry),offsetof(selected_entry,key),selected_hash,selected_hash,selected_equal};

void b3t_capture_history(purr_rows *rows, physics *p)
{
    if (!(p->history_limit > 0)) return;
    // Which bodies keep a history is a byte of each (`rewind`, the low one of the four it's in, as flags_apart
    // reads the bytes of its own four): read down its array, and a chunk with none is kept by what that array holds
    // (kept.inc), so the bodies that keep none cost the asking. The ones that do are handed over in their order
    // (purr/rows.h, By chunk), which the records are in
    if (purr_rows_asked(rows)) {
        const uint64_t key = content_key(rows, 'H', 0, offsetof(body, rewind), 4);
        if (kept_has(key)) return;
        const uint32_t *rewinds = (const uint32_t *)purr_rows_ints(rows, 0, offsetof(body, rewind));
        bool none_kept = true;
        for (uint32_t i = 0; i < purr_rows_count(rows); i++) {
            if (!(rewinds[i] & 0xffu) || !purr_rows_has(rows, i)) continue;
            none_kept = false;
            purr_rows_due(rows, i);
        }
        if (none_kept) kept_add(key);
        return;
    }
    const world *w = at(p->stamp);
    const purr_entity *entities = purr_rows_entities(rows);
    for (uint32_t i = 0; i < purr_rows_count(rows); i++) {
        body b;
        purr_rows_get(rows, 0, i, &b);
        bool added;
        selected_entry *selection=purr_map_insert(&p->selected,&selected_kind,&b.id,PURR_IN_MATCH,&added);
        if (!selection) purr_out_of_memory();
        if (added) selection->key=b.id;
        selection->value=true;
        collider *records; hull_geometry *hulls; int hull_count;
        const int count = scene_read(w, b.id, true, &records, &hulls, &hull_count);
        const int32_t hull_base = purr_list_count(p->pending_hulls);
        for (int k=0;k<hull_count;k++) {
            void *to = purr_list_add(&p->pending_hulls,sizeof(hull_geometry),PURR_IN_MATCH);
            if (!to) purr_out_of_memory();
            memcpy(to,hulls+k,sizeof(hull_geometry));
        }
        free(hulls);
        for (int k = 0; k < count; k++) {
            if (records[k].geometry > 0) records[k].geometry += hull_base;
            records[k].entity = entities[i];
            records[k].snaps = rows->entities ? (int32_t)purr_entity_snaps(rows->entities, entities[i]) : 0;
            void *record = purr_list_add(&p->pending, sizeof(collider), PURR_IN_MATCH);
            if (!record) { p->history_limit = 0; free(records); return; }
            memcpy(record, &records[k], sizeof(collider));
        }
        free(records);
    }
}

// Geometry was captured by the physics step; identity/Snap metadata is final
// only after the tick's queued changes have applied.
typedef struct history_frame { int32_t tick; uint8_t padding[4]; purr_list colliders, hulls; } history_frame;
_Static_assert(sizeof(history_frame) == 24, "history frame ABI changed");
static void seal_history(void *context, const purr_entities *entities)
{
    physics *p = context;
    const int32_t last = purr_list_count(p->history) - 1;
    const history_frame *stored = purr_list_at(p->history, last, sizeof(history_frame));
    if (!stored) return;
    history_frame frame = *stored;
    for (int32_t i = purr_list_count(frame.colliders); i-- > 0;) {
        const collider *stored_c = purr_list_at(frame.colliders, i, sizeof(collider));
        if (!stored_c) continue;
        collider c = *stored_c;
        if (!purr_entity_alive(entities, c.entity) || !purr_entity_alive(entities, c.part)) {
            purr_list_remove_at(&frame.colliders, i, sizeof(collider));
            continue;
        }
        const int32_t snaps = (int32_t)purr_entity_snaps(entities, c.entity);
        if (c.snaps != snaps) {
            c.snaps = snaps;
            memcpy(purr_list_at_mut(frame.colliders, i, sizeof(collider)), &c, sizeof(collider));
        }
    }
    memcpy(purr_list_at_mut(p->history, last, sizeof(history_frame)), &frame, sizeof(frame));
}
void b3t_seal_history(purr_rows *rows, physics *p)
{
    if (p->history_limit > 0) purr_rows_after_tick(rows, seal_history, p);
}

collider b3t_blend_collider(const collider *before, const collider *current, const float alpha)
{
    collider c = *current;
    if (!scene_real(before) || !scene_real(current) || !(alpha >= 0 && alpha <= 1)) return c;
    c.position.x = before->position.x + (current->position.x - before->position.x) * alpha;
    c.position.y = before->position.y + (current->position.y - before->position.y) * alpha;
    c.position.z = before->position.z + (current->position.z - before->position.z) * alpha;
    c.rotation = purr_slerp_q(before->rotation, current->rotation, alpha);
    return c;
}

static b3ShapeProxy scene_proxy(const collider *c, b3Vec3 points[8])
{
    for (int i = 0; i < c->count; i++) points[i] = b3RotateVector(quat(c->rotation), scene_vec(c->points[i]));
    return (b3ShapeProxy){points, c->count, c->radius};
}

// A one-leaf mesh over a detached triangle lets historical queries use the
// same front-face tests and narrow phase as native mesh queries, with no cook.
typedef struct scene_triangle {
    b3MeshData data;
    b3MeshNode node;
    b3Vec3 vertices[3];
    b3MeshTriangle triangle;
    uint8_t material;
} scene_triangle;

static b3Mesh scene_triangle_mesh(scene_triangle *t, const b3Vec3 *points)
{
    memset(t, 0, sizeof *t);
    t->data.nodeOffset = offsetof(scene_triangle, node);
    t->data.vertexOffset = offsetof(scene_triangle, vertices);
    t->data.triangleOffset = offsetof(scene_triangle, triangle);
    t->data.materialOffset = offsetof(scene_triangle, material);
    t->data.nodeCount = 1;
    t->data.vertexCount = 3;
    t->data.triangleCount = 1;
    t->data.materialCount = 1;
    memcpy(t->vertices, points, sizeof t->vertices);
    t->triangle = (b3MeshTriangle){0, 1, 2};
    t->node.data.asLeaf.type = 3;
    t->node.data.asLeaf.triangleCount = 1;
    t->node.lowerBound = b3Min(points[0], b3Min(points[1], points[2]));
    t->node.upperBound = b3Max(points[0], b3Max(points[1], points[2]));
    return (b3Mesh){&t->data, b3Vec3_one};
}

// A surface as Box3D's world has it. False once its shape is gone, which a query scene kept past its tick can ask of.
typedef struct scene_surface { b3Mesh mesh; const b3HeightFieldData *height; } scene_surface;
static bool surface_of(const collider *c, scene_surface *out)
{
    *out = (scene_surface){0};
    if (!live.made) return false;
    const b3ShapeId id = shape_of(&live, c->shape);
    if (!b3Shape_IsValid(id)) return false;
    const b3ShapeType type = b3Shape_GetType(id);
    if (type == b3_heightShape) out->height = b3Shape_GetHeightField(id);
    else if (type == b3_meshShape) out->mesh = b3Shape_GetMesh(id);
    return out->height || out->mesh.data;
}

static bool surface_overlap(const collider *c, const b3ShapeProxy query, const b3Vec3 relative)
{
    scene_surface s;
    if (query.count < 1 || query.count > B3_MAX_SHAPE_CAST_POINTS || !surface_of(c, &s)) return false;
    b3Vec3 points[B3_MAX_SHAPE_CAST_POINTS];
    for (int i = 0; i < query.count; i++) points[i] = b3Add(relative, query.points[i]);
    const b3ShapeProxy proxy = {points, query.count, query.radius};
    const b3Transform turned = {{0, 0, 0}, quat(c->rotation)};
    return s.height ? b3OverlapHeightField(s.height, turned, &proxy) : b3OverlapMesh(&s.mesh, turned, &proxy);
}

// What a shape moved by `translation` first meets, from the body's place and turned as the world is
static b3CastOutput surface_cast(const collider *c, const b3ShapeProxy query, const b3Vec3 relative, const b3Vec3 translation)
{
    b3CastOutput hit = {0};
    scene_surface s;
    if (query.count < 1 || query.count > B3_MAX_SHAPE_CAST_POINTS || !surface_of(c, &s)) return hit;
    const b3Quat rotation = quat(c->rotation);
    b3Vec3 points[B3_MAX_SHAPE_CAST_POINTS];
    for (int i = 0; i < query.count; i++) points[i] = b3InvRotateVector(rotation, b3Add(relative, query.points[i]));
    const b3ShapeCastInput input = {.proxy = {points, query.count, query.radius},
                                    .translation = b3InvRotateVector(rotation, translation), .maxFraction = 1.0f};
    hit = s.height ? b3ShapeCastHeightField(s.height, &input) : b3ShapeCastMesh(&s.mesh, &input);
    hit.point = b3RotateVector(rotation, hit.point);
    hit.normal = b3RotateVector(rotation, hit.normal);
    return hit;
}

static bool scene_overlap(const collider *c, b3ShapeProxy query, const purr_float3 position)
{
    if (!scene_real(c) || !finite3(position)) return false;
    if (c->geometry == SCENE_SURFACE) {
        const b3Vec3 from = b3Sub(scene_vec(position), scene_vec(c->position));
        return finite3(scene_float(from)) && surface_overlap(c, query, from);
    }
    b3Vec3 points[8];
    const b3ShapeProxy target = scene_proxy(c, points);
    const b3Vec3 relative = b3Sub(scene_vec(position), scene_vec(c->position));
    if (!finite3(scene_float(relative))) return false;
    const b3DistanceInput input = {.proxyA = target, .proxyB = query, .transform = {relative, b3Quat_identity}, .useRadii = true};
    b3SimplexCache cache = {0};
    return b3ShapeDistance(&input, &cache, NULL, 0).distance <= 0.0f;
}

static found scene_cast(const collider *c, b3ShapeProxy query, const purr_float3 from, const purr_float3 to, const bool ray)
{
    found result = {0};
    if (!scene_real(c) || !finite3(from) || !finite3(to)) return result;
    const b3Vec3 translation = b3Sub(scene_vec(to), scene_vec(from));
    const b3Vec3 relative = b3Sub(scene_vec(from), scene_vec(c->position));
    if (!finite3(scene_float(translation)) || !finite3(scene_float(relative))) return result;
    if (scene_overlap(c, query, from)) {
        if (ray) return result;
        result.body = c->body; result.shape = c->shape; result.point = from;
        return result;
    }
    b3Vec3 points[8];
    const b3ShapeCastPairInput input = {.proxyA = scene_proxy(c, points), .proxyB = query,
        .transform = {relative, b3Quat_identity}, .translationB = translation, .maxFraction = 1.0f};
    b3CastOutput hit;
    if (c->geometry == SCENE_SURFACE) hit = surface_cast(c, query, relative, translation);
    else if (c->count == 3) {
        scene_triangle triangle;
        const b3Mesh mesh = scene_triangle_mesh(&triangle, points);
        b3Vec3 shifted[8];
        if (query.count < 1 || query.count > 8) return result;
        for (int i = 0; i < query.count; i++) shifted[i] = b3Add(relative, query.points[i]);
        const b3ShapeCastInput cast = {.proxy = {shifted, query.count, query.radius}, .translation = translation, .maxFraction = 1};
        hit = b3ShapeCastMesh(&mesh, &cast);
    } else hit = b3ShapeCast(&input);
    if (!hit.hit) return result;
    result.body = c->body; result.shape = c->shape;
    result.point = scene_float(b3Add(scene_vec(c->position), hit.point));
    result.normal = scene_float(hit.normal); result.fraction = hit.fraction;
    return result;
}

bool b3t_scene_touch(const collider *a, const collider *b)
{
    if (!scene_real(a) || !scene_real(b)) return false;
    if (b->geometry == SCENE_SURFACE) { // Asked of the surface, with the other as the query
        if (a->geometry == SCENE_SURFACE) return false;
        const collider *surface = b;
        b = a;
        a = surface;
    }
    b3Vec3 points[8];
    return scene_overlap(a, scene_proxy(b, points), b->position);
}

found b3t_scene_ray(const collider *c, const purr_float3 from, const purr_float3 to)
{
    found result = {0};
    if (!scene_real(c) || !finite3(from) || !finite3(to)) return result;
    const b3Vec3 start = b3InvRotateVector(quat(c->rotation), b3Sub(scene_vec(from), scene_vec(c->position)));
    const b3Vec3 finish = b3InvRotateVector(quat(c->rotation), b3Sub(scene_vec(to), scene_vec(c->position)));
    const b3Vec3 direction = b3Sub(finish, start);
    if (!finite3(scene_float(start)) || !finite3(scene_float(direction))) return result;
    const b3Vec3 point = {0};
    if (c->geometry != SCENE_SURFACE && scene_overlap(c, (b3ShapeProxy){&point, 1, 0}, from)) return result;
    const b3RayCastInput input = {.origin = start, .translation = direction, .maxFraction = 1.0f};
    b3CastOutput hit = {0};
    if (c->geometry == SCENE_SURFACE) { // As a ray in the world meets it: a surface has no inside to start in
        scene_surface s;
        if (!surface_of(c, &s)) return result;
        hit = s.height ? b3RayCastHeightField(s.height, &input) : b3RayCastMesh(&s.mesh, &input);
    }
    else if (c->count == 1) {
        const b3Sphere shape = {scene_vec(c->points[0]), c->radius};
        hit = b3RayCastSphere(&shape, &input);
    }
    else if (c->count == 2) {
        const b3Capsule shape = {scene_vec(c->points[0]), scene_vec(c->points[1]), c->radius};
        hit = b3RayCastCapsule(&shape, &input);
    }
    else if (c->count == 3) {
        scene_triangle triangle;
        b3Vec3 points[3];
        for (int i = 0; i < 3; i++) points[i] = scene_vec(c->points[i]);
        const b3Mesh mesh = scene_triangle_mesh(&triangle, points);
        hit = b3RayCastMesh(&mesh, &input);
    }
    else {
        purr_float3 lo = c->points[0], hi = lo;
        for (int i = 1; i < c->count; i++) { if (c->points[i].x < lo.x) lo.x = c->points[i].x; if (c->points[i].x > hi.x) hi.x = c->points[i].x; }
        for (int i = 1; i < c->count; i++) { if (c->points[i].y < lo.y) lo.y = c->points[i].y; if (c->points[i].y > hi.y) hi.y = c->points[i].y; }
        for (int i = 1; i < c->count; i++) { if (c->points[i].z < lo.z) lo.z = c->points[i].z; if (c->points[i].z > hi.z) hi.z = c->points[i].z; }
        float enter = 0.0f, leave = 1.0f;
        bool inside = true;
        if (start.x < lo.x || start.x > hi.x) inside = false;
        if (direction.x == 0) { if (start.x < lo.x || start.x > hi.x) return result; }
        else {
            float near = (lo.x - start.x) / direction.x, far = (hi.x - start.x) / direction.x;
            float sign = -1.0f;
            if (near > far) { const float temp = near; near = far; far = temp; sign = 1.0f; }
            if (near > enter) { enter = near; hit.normal = (b3Vec3){0}; hit.normal.x = sign; }
            if (far < leave) leave = far;
            if (enter > leave) return result;
        }
        if (start.y < lo.y || start.y > hi.y) inside = false;
        if (direction.y == 0) { if (start.y < lo.y || start.y > hi.y) return result; }
        else {
            float near = (lo.y - start.y) / direction.y, far = (hi.y - start.y) / direction.y;
            float sign = -1.0f;
            if (near > far) { const float temp = near; near = far; far = temp; sign = 1.0f; }
            if (near > enter) { enter = near; hit.normal = (b3Vec3){0}; hit.normal.y = sign; }
            if (far < leave) leave = far;
            if (enter > leave) return result;
        }
        if (start.z < lo.z || start.z > hi.z) inside = false;
        if (direction.z == 0) { if (start.z < lo.z || start.z > hi.z) return result; }
        else {
            float near = (lo.z - start.z) / direction.z, far = (hi.z - start.z) / direction.z;
            float sign = -1.0f;
            if (near > far) { const float temp = near; near = far; far = temp; sign = 1.0f; }
            if (near > enter) { enter = near; hit.normal = (b3Vec3){0}; hit.normal.z = sign; }
            if (far < leave) leave = far;
            if (enter > leave) return result;
        }
        if (inside) return result;
        hit.hit = true; hit.fraction = enter; hit.point = b3Add(start, b3MulSV(enter, direction));
    }
    if (!hit.hit) {
        return result;
    }
    result.body = c->body; result.shape = c->shape;
    result.point = scene_float(b3Add(scene_vec(c->position), b3RotateVector(quat(c->rotation), hit.point)));
    result.normal = scene_float(b3RotateVector(quat(c->rotation), hit.normal)); result.fraction = hit.fraction;
    return result;
}
found b3t_scene_cast_box(const collider *c, const box *shape, const purr_float3 from, const purr_quaternion rotation, const purr_float3 to)
{
    probe p = box_probe(shape, rotation); if (!sound(rotation) || !p.good) return (found){0};
    p.proxy.points = p.points;
    return scene_cast(c, p.proxy, from, to, false);
}
bool b3t_scene_overlap_box(const collider *c, const box *shape, const purr_float3 from, const purr_quaternion rotation)
{
    probe p = box_probe(shape, rotation); if (!sound(rotation) || !p.good) return false;
    p.proxy.points = p.points;
    return scene_overlap(c, p.proxy, from);
}
found b3t_scene_cast_sphere(const collider *c, const sphere *shape, const purr_float3 from, const purr_quaternion rotation, const purr_float3 to)
{
    probe p = sphere_probe(shape, rotation); if (!sound(rotation) || !p.good) return (found){0};
    p.proxy.points = p.points;
    return scene_cast(c, p.proxy, from, to, false);
}
bool b3t_scene_overlap_sphere(const collider *c, const sphere *shape, const purr_float3 from, const purr_quaternion rotation)
{
    probe p = sphere_probe(shape, rotation); if (!sound(rotation) || !p.good) return false;
    p.proxy.points = p.points;
    return scene_overlap(c, p.proxy, from);
}
found b3t_scene_cast_capsule(const collider *c, const capsule *shape, const purr_float3 from, const purr_quaternion rotation, const purr_float3 to)
{
    probe p = capsule_probe(shape, rotation); if (!sound(rotation) || !p.good) return (found){0};
    p.proxy.points = p.points;
    return scene_cast(c, p.proxy, from, to, false);
}
bool b3t_scene_overlap_capsule(const collider *c, const capsule *shape, const purr_float3 from, const purr_quaternion rotation)
{
    probe p = capsule_probe(shape, rotation); if (!sound(rotation) || !p.good) return false;
    p.proxy.points = p.points;
    return scene_overlap(c, p.proxy, from);
}

// Immutable preorder BVH. A missed branch jumps to its end; queries allocate
// only their short candidate list and preserve the original native handle order.
typedef struct scene_bounds { purr_float3 min, max; bool valid; uint8_t padding[3]; } scene_bounds;
typedef struct scene_node { purr_float3 min, max; int32_t collider, next; } scene_node;
_Static_assert(sizeof(scene_bounds) == 28 && sizeof(scene_node) == 32, "scene index ABI changed");
static scene_bounds proxy_bounds(const b3Vec3 *points, const int count, const float radius,
                                 const purr_float3 from, const purr_float3 to)
{
    scene_bounds bounds = {0};
    if (count < 1 || count > 8 || !finite3(from) || !finite3(to) || !finite1(radius) || radius < 0) return bounds;
    bounds.min = bounds.max = scene_float(points[0]);
    for (int i = 1; i < count; i++) { if (points[i].x < bounds.min.x) bounds.min.x = points[i].x; if (points[i].x > bounds.max.x) bounds.max.x = points[i].x; }
    bounds.min.x += (from.x < to.x ? from.x : to.x) - radius;
    bounds.max.x += (from.x > to.x ? from.x : to.x) + radius;
    for (int i = 1; i < count; i++) { if (points[i].y < bounds.min.y) bounds.min.y = points[i].y; if (points[i].y > bounds.max.y) bounds.max.y = points[i].y; }
    bounds.min.y += (from.y < to.y ? from.y : to.y) - radius;
    bounds.max.y += (from.y > to.y ? from.y : to.y) + radius;
    for (int i = 1; i < count; i++) { if (points[i].z < bounds.min.z) bounds.min.z = points[i].z; if (points[i].z > bounds.max.z) bounds.max.z = points[i].z; }
    bounds.min.z += (from.z < to.z ? from.z : to.z) - radius;
    bounds.max.z += (from.z > to.z ? from.z : to.z) + radius;
    bounds.valid = finite3(bounds.min) && finite3(bounds.max);
    return bounds;
}
scene_bounds b3t_collider_bounds(const collider *c)
{
    if (!scene_real(c)) return (scene_bounds){0};
    b3Vec3 points[8];
    const b3ShapeProxy proxy = scene_proxy(c, points);
    return proxy_bounds(points, proxy.count, proxy.radius, c->position, c->position);
}
scene_bounds b3t_box_bounds(const box *shape, const purr_quaternion rotation, const purr_float3 from, const purr_float3 to)
{
    const probe p = box_probe(shape, rotation);
    if (!p.good || !sound(rotation)) return (scene_bounds){0};
    return proxy_bounds(p.points, p.proxy.count, p.proxy.radius, from, to);
}

scene_bounds b3t_sphere_bounds(const sphere *shape, const purr_quaternion rotation, const purr_float3 from, const purr_float3 to)
{
    const probe p = sphere_probe(shape, rotation);
    if (!p.good || !sound(rotation)) return (scene_bounds){0};
    return proxy_bounds(p.points, p.proxy.count, p.proxy.radius, from, to);
}

scene_bounds b3t_capsule_bounds(const capsule *shape, const purr_quaternion rotation, const purr_float3 from, const purr_float3 to)
{
    const probe p = capsule_probe(shape, rotation);
    if (!p.good || !sound(rotation)) return (scene_bounds){0};
    return proxy_bounds(p.points, p.proxy.count, p.proxy.radius, from, to);
}

#include "joints.inc"

#include "off.inc"

#include "controls.inc"

#include "targets.inc"
#include "starts.inc"

#include "mover.inc"

#include "bounds.inc"

#include "sweep.inc"

#include "shapes.inc"
#include "early.inc"
#include "mixing.inc"
#include "pairs.inc"

#include "named.inc"

#include "wheels.inc"

#include "changed.inc"

#include "parts.inc"

#include "hull_queries.inc"

// Shapes on a copy of another shard's body (CopyBodies, CopyParts in a
// sharded world): what the entity it copies has, made as the systems that
// keep a body's shapes make them
int64_t b3t_copy_mesh(const int64_t on, const purr_float3 *vertices, const int32_t vertex_count, const int32_t *indices,
                      const int32_t index_count, const uint8_t *baked, const int32_t baked_count, const purr_float3 scale,
                      const purr_float3 offset, const purr_quaternion rotation, const purr_float3 move_scale, const float friction,
                      const float bounce)
{
    note('M', &on, sizeof on);
    const mesh_in in = {.vertices = vertices, .indices = indices, .baked = baked, .vertex_count = vertex_count,
                        .index_count = index_count, .baked_count = baked_count};
    // Its asset isn't known here, so a player who joins is sent this one as it's cooked (named.inc)
    geometry_short = 0;
    const int64_t made = attach_mesh(on, &in, NULL, scale, offset, rotation, move_scale, friction, bounce);
    if (geometry_short) shape_crowded(3, "a copy of another shard's object", on);
    return made;
}

int64_t b3t_copy_hull(const int64_t on, const purr_float3 *vertices, const int32_t count, const uint8_t *baked,
                      const int32_t baked_count, const purr_float3 scale, const purr_float3 offset,
                      const purr_quaternion rotation, const purr_float3 move_scale, const purr_quaternion move_rotation,
                      const purr_float3 move_offset, const float density, const float friction, const float bounce,
                      const bool sensor)
{
    note('U', &on, sizeof on);
    const uint64_t mark = purr_scratch_mark();
    const hull_collider s = {.vertices = purr_list_from(vertices, count, sizeof *vertices),
                             .baked = purr_list_from(baked, baked_count, 1), .scale = scale, .offset = offset,
                             .rotation = rotation, .move_scale = move_scale, .move_rotation = move_rotation,
                             .move_offset = move_offset, .density = density, .friction = friction, .bounce = bounce,
                             .sensor = sensor};
    const int64_t made = live_hull(on, 0, &s, NULL);
    purr_scratch_reset(mark);
    return made;
}

int64_t b3t_copy_height(const int64_t on, const float *heights, const int32_t height_count, const uint8_t *holes,
                        const int32_t hole_count, const uint8_t *baked, const int32_t baked_count, const int32_t columns,
                        const int32_t rows, const purr_float3 scale, const float minimum, const float maximum,
                        const float friction, const float bounce)
{
    note('E', &on, sizeof on);
    const uint64_t mark = purr_scratch_mark();
    const height_collider s = {.heights = purr_list_from(heights, height_count, sizeof *heights),
                               .holes = purr_list_from(holes, hole_count, sizeof *holes),
                               .baked = purr_list_from(baked, baked_count, 1), .columns = columns, .rows = rows,
                               .scale = scale, .minimum = minimum, .maximum = maximum, .friction = friction, .bounce = bounce};
    geometry_short = 0;
    const int64_t made = live_height(on, 0, &s);
    if (geometry_short) shape_crowded(5, "a copy of another shard's object", on);
    purr_scratch_reset(mark);
    return made;
}
