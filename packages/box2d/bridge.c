// The C side of box2d.purr: Box2D's worlds, and what the package's systems ask
// of them.
//
// A match's Box2D state is in the match, as an image (Physics.image) and a
// stamp that names it. C's worlds here are only where that state is stepped.
// Each is at a stamp, a tick finds the one at its match's stamp or has one
// made from the image, and the step leaves it at the next. So a rollback, a
// join, a reload or another match in the same program each just find no world
// at their stamp, and get one. Two matches at the same stamp are at the same
// state, and either's world serves both.
//
// A stamp is the stamp before it and everything that was done to the world
// since, hashed: Box2D's next state is its last and what's done to it, and
// nothing else. So it costs what was done, and the image is never read to
// name it.
//
// The image goes into the match's list as what changed of the list's last
// one, where Box2D can say (b2t_image): the match's list keeps the rest, and
// what the package adds to a tick goes by what's awake, where an image
// written whole goes by how big the world is.

#include <float.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/jobs.h"
#include "purr/list.h"
#include "purr/map.h"
#include "purr/math.h"
#include "purr/net.h"
#include "purr/page.h"
#include "purr/refused.h"
#include "purr/rows.h"
#include "purr/shard.h"
#include "purr/time.h"

#include "box2d/src/box2d/box2d.h"
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpedantic"
#include "box2d/src/body.h"
#include "box2d/src/physics_world.h"
#pragma clang diagnostic pop

// box2d.purr's types, field for field
typedef struct body {
    int64_t id;
    int32_t type;
    purr_float2 position;
    float angle;
    purr_float2 velocity;
    float spin;
    purr_float2 impulse;
    float turn;
    float gravity_scale;
    float linear_damping;
    float angular_damping;
    float sleep_speed;
    purr_float2 step_position;
    float step_angle;
    purr_float2 step_velocity;
    float step_spin;
    bool fixed_rotation;
    bool bullet;
    bool asleep;
    bool step_asleep; // What the last step left `asleep` as
    bool rewind;
    bool lock_x; // lockPositionX
    bool lock_y;
    bool paused;
    float step_sleep_time;
    purr_float3 early; // Only in a game that asks where a body's weight is (box2d.purr), and nothing here goes by it
} body;

// What every game's Body has, its padding too: notes and keys are of this much
#define BODY_BYTES 104

typedef struct box {
    purr_float2 size;
    purr_float2 offset;
    float density;
    float friction;
    float bounce;
    bool sensor, off;
} box;

typedef struct circle {
    float radius;
    purr_float2 offset;
    float density;
    float friction;
    float bounce;
    bool sensor, off;
} circle;

// Two shapes that started touching or stopped: each one's body, and the shape
// itself. A shape that's gone is 0, and so is its body when that's gone too.
// `sensor`: one of them is a sensor, and the other came into it or left it.
// `whole_a` and `whole_b` are the colliders of several shapes the two are pieces of, or no entity (pairs.inc).
typedef struct touch {
    int64_t a;
    int64_t b;
    int64_t shape_a;
    int64_t shape_b;
    purr_entity whole_a;
    purr_entity whole_b;
    bool began;
    bool sensor;
} touch;

// Two shapes that met faster than the world's hit speed: where, which way
// (from a's towards b's) and how fast.
typedef struct blow {
    int64_t a;
    int64_t b;
    int64_t shape_a;
    int64_t shape_b;
    purr_float2 point;
    purr_float2 normal;
    float speed;
} blow;

// What a ray or a shape that's cast met first, if anything.
typedef struct met {
    int64_t body;
    int64_t shape;
    purr_float2 point;
    purr_float2 normal;
    float fraction;
    bool any;
} met;

// Physics, with the padding it writes out. Its lists and its maps are the
// match's to read and write: C leaves them as they are.
typedef struct physics {
    purr_float2 gravity;
    int32_t substeps;
    float contact_stiffness;
    float contact_damping;
    float contact_speed;
    float bounce_speed;
    float hit_speed;
    bool sleeping;
    bool per_body; // Physics.touchesPerBody
    bool damp_first;
    bool keeps_speed; // Physics.keepsSpeed
    int32_t bodies;
    int32_t shapes;
    uint8_t unused1[4];
    int64_t stamp;
    int32_t size;
    bool moved;
    uint8_t unused2[3];
    int32_t dropped;
    uint8_t unused3[4];
    purr_list image;
    purr_list gone;
    purr_list shed;
    purr_map owners;
    purr_map parts;
    purr_map sensors;
    float history_dt;
    float history_limit;
    int32_t history_tick;
    uint8_t history_padding[4];
    purr_map selected;
    purr_list pending;
    purr_list history;
    purr_map joints;
    purr_map fixtures;
    purr_list topology;
    bool topology_changed;
    bool mixed; // Whether a shape was ever told to mix otherwise than usual (mixing.inc)
    uint8_t topology_padding[6];
    int64_t shard_moves; // Shards.moves as the last tick had it
    purr_map copies;     // Other shards' bodies near this one's border, by entity...
    purr_map copy_of;    // ...and whose each copy is
    purr_map copied_parts; // ...and the parts whose shapes are on one
    purr_map pieces;       // Each collider of several shapes, by its entity
} physics;

_Static_assert(sizeof(body) == 112 && offsetof(body, early) == 100 && offsetof(body, sleep_speed) == 60 && offsetof(body, fixed_rotation) == 88 && offsetof(body, step_sleep_time) == 96 && sizeof(box) == 32
                   && sizeof(circle) == 28 && sizeof(touch) == 72 && sizeof(blow) == 56 && sizeof(met) == 40
                   && sizeof(physics) == 472 && offsetof(physics, moved) == 60 && offsetof(physics, shard_moves) == 336,
               "box2d.purr's types changed: these are theirs");

_Static_assert(offsetof(physics, gravity) == 0 && offsetof(physics, substeps) == 8
                   && offsetof(physics, contact_stiffness) == 12 && offsetof(physics, contact_damping) == 16
                   && offsetof(physics, contact_speed) == 20 && offsetof(physics, bounce_speed) == 24
                   && offsetof(physics, hit_speed) == 28 && offsetof(physics, sleeping) == 32 && offsetof(physics, damp_first) == 34 && offsetof(physics, keeps_speed) == 35
                   && offsetof(physics, bodies) == 36 && offsetof(physics, shapes) == 40
                   && offsetof(physics, stamp) == 48 && offsetof(physics, size) == 56
                   && offsetof(physics, moved) == 60 && offsetof(physics, dropped) == 64
                   && offsetof(physics, image) == 72 && offsetof(physics, gone) == 80 && offsetof(physics, shed) == 88
                   && offsetof(physics, owners) == 96 && offsetof(physics, parts) == 128 && offsetof(physics, sensors) == 160,
               "Physics's fields aren't where box2d.purr lays them out any more");

// A body's four bools are side by side in its component: one field of four
// bytes to the systems written in C (purr/rows.h), which read whether it's
// asleep, and what the last step left that as, out of it.
#define FLAGS offsetof(body, fixed_rotation)

// ...and the four after them, the same: whether it keeps a history, its two locks, and whether it's paused
#define MORE_FLAGS offsetof(body, rewind)

_Static_assert(FLAGS % 4 == 0 && offsetof(body, asleep) == FLAGS + 2 && offsetof(body, step_asleep) == FLAGS + 3
                   && offsetof(body, rewind) == FLAGS + 4 && MORE_FLAGS == FLAGS + 4 && offsetof(body, lock_x) == MORE_FLAGS + 1
                   && offsetof(body, lock_y) == MORE_FLAGS + 2 && offsetof(body, paused) == MORE_FLAGS + 3,
               "a Body's flags aren't where the systems written in C look for them any more");

// Whether a body is asleep, as the four bytes its flags are in read, and what
// the last step left that as. The first byte of the four is the number's low
// one on every platform Purr builds for.
static inline bool flags_asleep(const int32_t flags)
{
    return ((uint32_t)flags >> 16 & 0xffu) != 0;
}

static inline bool flags_step_asleep(const int32_t flags)
{
    return ((uint32_t)flags >> 24 & 0xffu) != 0;
}

// Whether a body is paused, as the four bytes after those read
static inline bool flags_paused(const int32_t more)
{
    return ((uint32_t)more >> 24 & 0xffu) != 0;
}

// The same four bytes with both of those saying `asleep`.
static inline int32_t flags_left(const int32_t flags, const bool asleep)
{
    return (int32_t)(((uint32_t)flags & 0xffffu) | (asleep ? 0x01010000u : 0u));
}

// A step with fewer bodies awake than this runs on its own thread: sharing it
// out would cost more than it saves. The step itself is quicker shared from a
// few hundred bodies, but a tick whose C starts jobs runs its systems on
// threads too (purr/jobs.h), and what that costs the rest of the tick is only
// made up for from about this many. A page's threads cost more to reach, and
// WebAssembly's SIMD leaves less of a step to share out, so there it is higher.
#ifdef __wasm__
#define SHARED_BODIES 4096
#else
#define SHARED_BODIES 2048
#endif

// A server or a client keeps one going. A client that predicts only what's near keeps two, the server's ticks and its
// own. This is enough for a server and three clients in one program: with too few, each takes another's and ticks start
// from an image. A world takes memory, so there are more only once one has held what's far
#define WORLDS 8
#define WORLDS_UNHELD 4
static bool ever_held;

typedef struct body_controls {
    int64_t id;
    float gravity_scale, linear_damping, angular_damping, sleep_speed;
    bool fixed_rotation, bullet, lock_x, lock_y, paused;
    uint8_t padding[3];
} body_controls;

typedef struct shape_source {
    purr_entity entity; // Whose row it's of: a body's own entity, or one whose Body is a copy of its
    int64_t body;
    uint64_t epoch;
    uint32_t words[15]; // Box/Circle, optional filter, and the presence flag
} shape_source;

typedef struct world {
    b2WorldId id;
    bool made;
    int workers;
    int64_t stamp;  // The state it's at: 0 for an empty one nothing stepped
    uint64_t chain; // The stamp, and what the running tick did to the world since
    uint64_t used;  // When a tick last had it
    int bases[B2_SNAPSHOT_SECTIONS]; // Where each section of its image goes: part of its state, as the image says them
    int image_size;                  // Its last image's, which is about the next one's: how much room to ask for
    // Measuring and checking only: a copy of the last image, to count what changed of it and to see that
    // what Box2D said changed is all that did. A match keeps none: its image is in its list.
    uint8_t *before;
    int before_size;
    bool before_good; // It's the world's last image
    uint8_t *whole;   // Checking: the image written whole, to compare
    int whole_size;
    // What each body is, by its index, as Box2D was last asked or told: one more than its b2BodyType, or 0 for
    // one not asked about yet. It's Box2D's own answer remembered, so that looking at every body every tick
    // for a `type` that code wrote is a comparison and not a call (see retyped)
    uint8_t *kinds;
    uint32_t kinds_room;
    body_controls *controls;
    uint32_t controls_room;
    shape_source *shape_sources;
    uint32_t shape_sources_room;
    uint64_t shape_epoch;
    // What the three above are kept by, for the runs that are left alone (kept.inc, and `moment` below): each is
    // another number whenever what it's of could say something else of a row than it said
    uint64_t kinds_at;    // ...a body's kind that was known is another, or none
    uint64_t controls_at; // ...a body's controls were put down
    uint64_t shapes_at;   // ...a shape's bytes were put down or forgotten, or all of them were
    uint64_t shapes_from; // ...or the world was made, or made again from an image
} world;

static world worlds[WORLDS];
static uint64_t uses;
// A number no world had before, in this program: a world that's made, or made again from an image, takes one
// for each of what it remembers of its bodies, and another whenever one of those changes
static uint64_t moments;
static uint64_t moment(void)
{
    return ++moments;
}
static world *active; // The running tick's
static const purr_entities *tick_entities; // ...and its entities', for what's said of one (b2t_own)
// The one the queries that follow are of (b2t_seek, b2t_recall). Systems that ask run on several threads at
// once, each with its own question, so what a question keeps from one call to the next is each thread's own
static PURR_THREAD_LOCAL world *asked;
static bool shared;   // The running step's tasks go to other threads
static int32_t share_from = SHARED_BODIES; // A step with this many bodies awake is shared out

// A list of handles that grows as it needs, and is kept from call to call:
// what a query found, and what it's told to pass over.
typedef struct handles {
    int64_t *items;
    int32_t count;
    int32_t room;
} handles;

static void handles_add(handles *h, const int64_t item)
{
    if (h->count == h->room) {
        const int32_t room = h->room ? h->room * 2 : 64;
        h->items = purr_realloc(h->items, (size_t)h->room * sizeof *h->items, (size_t)room * sizeof *h->items);
        h->room = room;
    }
    h->items[h->count++] = item;
}

static bool handles_have(const handles *h, const int64_t item)
{
    for (int32_t i = 0; i < h->count; i++) {
        if (h->items[i] == item) return true;
    }
    return false;
}

// The parts' shapes the running tick took off their bodies (b2t_shed), each
// with the body it was on: what it was touching parts from it after the step,
// when the shape itself is no more to ask whose it was.
typedef struct shed_shape {
    int64_t shape;
    int64_t body;
    int64_t chain; // The chain it's a segment of, or 0
} shed_shape;

static shed_shape *sheds;
static int32_t shed_count;
static int32_t shed_room;

// The shapes the running tick made again of new fields, each with the one made
// in its place (colliders.inc, remade): a sensor made solid or a solid shape a
// sensor, a friction, a size. A touch the old one had that the new one has
// after the step is the same touch going on, as a Unity collider changed keeps
// its touches, so neither its parting nor its coming is said (b2t_touches); it
// goes on as the new one's, a sensor's or a solid one's, and its parting says
// so.
typedef struct remade_shape {
    int64_t old;
    int64_t made;
} remade_shape;

static remade_shape *remades;
static int32_t remade_count;
static int32_t remade_room;

// The touches of one-way platforms (OneWay) whose shapes the running tick took off their bodies: each goes on between
// those made in their place, if any (through.inc)
static int32_t through_count;

// The shapes of colliders that are several that went in the running tick, each with its collider (pairs.inc), and
// whether these and `sheds` are in the order of their handles
static int32_t piece_count;
static bool sheds_sorted;

// The step's touches as they're said where that isn't each as Box2D has it (pairs.inc): a shape was made again this
// tick, or a collider is several shapes. A count of -1 says they're Box2D's
static touch *said;
static int32_t said_count = -1;
static int32_t said_room;

// The bodies and shapes a query passes over: the ones whose entities were
// destroyed since the last step, which are in C's world until the next one.
static PURR_THREAD_LOCAL handles hidden_bodies;
static PURR_THREAD_LOCAL handles hidden_shapes;
static PURR_THREAD_LOCAL handles found; // What the last query that gives a list found

// Which of C's worlds is at a stamp is looked up, and one is made from an
// image, by one thread at a time: systems that ask on several threads all ask
// of the same match's world, and where there's none, the first makes it for
// all. Asking itself needs no turn: it changes nothing of a world, and the
// tick doesn't change one while a system that asks runs, as that system reads
// the Physics the systems that change the world write.
static atomic_flag finding = ATOMIC_FLAG_INIT;
static atomic_int asking_threads;

// A thread that finds the turn taken waits as the pool's threads wait for work (engine/src/jobs.c, work): a pause
// between looks, and after FIND_LOOKS of them the rest of its time slice given up. The one that has the turn may be
// making a world from an image, which takes a while. Looks with nothing between them kept the thread sanitizer's
// own lock on the flag read-locked by every waiting thread at once, so the release never got its write lock and
// purr_box2d_kit never ended under the tsan preset.
#define FIND_LOOKS 256u

static void find_pause(void)
{
#if defined(__x86_64__) || defined(__i386__)
    __builtin_ia32_pause();
#elif defined(__aarch64__)
    __asm__ __volatile__("yield");
#endif
}

static void find_begin(void)
{
    for (uint32_t looks = 0; atomic_flag_test_and_set_explicit(&finding, memory_order_acquire); looks++) {
        if (looks < FIND_LOOKS) find_pause();
        else purr_yield();
    }
}

static void find_end(void)
{
    atomic_flag_clear_explicit(&finding, memory_order_release);
}

// The bodies the running tick's Enter made, in the order it made them, each
// with its entity, for the system after it to put down (b2t_own): the match
// keeps whose each body is in a map. And each with the
// impulses its component was spawned with, which the step gives it (push_new):
// a body has no weight to push until its shapes are on it, later in the tick.
typedef struct new_body {
    int64_t body;
    purr_entity entity;
    purr_float2 impulse;
    float turn;
} new_body;

// How fast a body spins that was made this tick, and is where its center of mass is no more once its shapes are on it, goes:
// as its component says, which the step gives it again (give_speeds). Box2D would have it go as fast as the point its center
// is at by then, and the code that set the speed meant the body, whose shapes were there for it already.
typedef struct new_speed {
    int64_t body;
    purr_float2 velocity;
} new_speed;

static new_speed *new_speeds;
static int32_t new_speed_count, new_speed_room;

static void keep_new_speed(const int64_t body, const purr_float2 velocity)
{
    if (new_speed_count == new_speed_room) {
        const int32_t room = new_speed_room ? new_speed_room * 2 : 64;
        new_speeds = purr_realloc(new_speeds, (size_t)new_speed_room * sizeof *new_speeds, (size_t)room * sizeof *new_speeds);
        new_speed_room = room;
    }
    new_speeds[new_speed_count++] = (new_speed){body, velocity};
}

static new_body *made;
static int32_t made_count;
static int32_t made_room;
static int32_t made_taken;
static void *grown(void *array, const int32_t count, int32_t *room, const size_t size)
{
    if (count < *room) return array;
    const int32_t more = *room ? *room * 2 : 64;
    array = purr_realloc(array, (size_t)*room * size, (size_t)more * size);
    *room = more;
    return array;
}

// Whether the running tick has a body at all, and the chunks of entities with one that Enter was asked about, for
// whether the first that was made is the first of them all (b2t_own)
static bool entered;
typedef struct entered_chunk {
    const purr_entity *entities;
    uint32_t count;
} entered_chunk;
static entered_chunk *entered_chunks;
static int32_t entered_count, entered_room;
// ...and whether, in this tick, Enter changed what kind a body C's world has is, and ConfigureBodies a body's settings,
// where another entity's Body may name the same body (no_copies)
static bool kinds_moved, controls_moved;
static bool no_copies(void); // changed.inc
static void body_table_seen(const purr_rows *rows); // parts.inc
static void parts_start(void);
static void pieces_start(void); // pieces.inc
static bool owns_body(const physics *p, purr_entity entity, int64_t body);

// The bodies code put to sleep this tick (sync_body), in the order Enter came
// to them. The step puts each to sleep right before it steps (put_to_sleep),
// after everything else the tick wrote has gone to Box2D: a body's own move
// or push, and those of the bodies it touches, would wake it again.
static int64_t *lulls;
static int32_t lull_count;
static int32_t lull_room;
// The impulses code gave bodies Box2D had (sync_body), in the order Enter came to them. The step gives each right
// before it steps (push_old), after everything else the tick does that changes what a body weighs: its type, its
// shapes coming, going or changing, and the Weight a game gives it (weights.inc). Unity's divides a push by the mass
// the body has when it's pushed, which the code's own mass set comes before
typedef struct nudge {
    int64_t body;
    purr_float2 impulse;
    float turn;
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
// The running tick's step put bodies to sleep that way. Box2D takes the bodies
// that touch one with it, and says nothing of which those were: b2t_leave then
// asks, of each body that was awake and that the step says nothing of.
static bool slept;

// Where the running tick's step left a body it moved: what b2t_leave writes
// into the body's component, found by the body's index. The step says which
// bodies those are (its move events), so Leave asks Box2D nothing for them,
// and nothing for the ones it left alone.
typedef struct left {
    int64_t id;    // The body, with its generation
    uint32_t step; // The step that left it there: `stepped`'s, or it's an older one's
    bool awake;    // Still awake after it; one that fell asleep is asked for, the rare time it's wanted
    float x;
    float y;
    float angle;
    float vx;
    float vy;
    float spin;
    float sleep_time;
} left;

static left *lefts;
static uint32_t left_room;
static uint32_t stepped; // Steps taken, by any world: the last one's number
// A bit for each 64 indices: whether the last step left a body of them anywhere (note_left). b2t_leave asks it
// of a run's lowest to its highest before it reads a row of a run at rest (said_between; kept.inc, By span)
static uint64_t *said_bits;
static uint32_t said_words;
static int32_t shared_steps;
static int32_t restores;
static bool measuring; // No clock is read otherwise
static bool checking;  // Every image written in parts is compared with the image written whole
static bool always;    // ...and images are written in parts whatever is awake
static int32_t images_whole;
static int32_t images_in_parts;
static uint64_t step_ns;
static uint64_t image_ns;
static uint64_t blocks_changed; // Of the images taken while measuring: their 16 KiB blocks that weren't as the image before had them
static uint64_t blocks_in_all;
static uint64_t counting_ns; // What that counting took, which no match pays

// ---------------------------------------------------------------------------
// Box2D's tasks are the tick's (purr/jobs.h)

static void *enqueue(b2TaskCallback *task, void *context, void *user)
{
    (void)user;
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

#ifdef __wasm__
// Box2D's workers wait for each stage of a step in a loop, which on the web
// holds a core for as long as it goes on. One that has waited long sleeps
// until the next stage is given (solver.c, where they're called from), on the
// threads that can (purr/jobs.h).
bool b2t_stage_sleep(const uint32_t *bits, const uint32_t seen)
{
    return purr_job_sleep(bits, seen);
}

void b2t_stage_wake(const uint32_t *bits)
{
    purr_job_wake(bits);
}

// On the web, memory another thread grew can't be used until this one hears of
// it, which the engine's allocator sees to (purr/page.h).
static void *allocate(const size_t size, const int alignment)
{
    const size_t align = alignment < 16 ? 16u : (size_t)alignment;
    uint8_t *raw = purr_alloc(size + align + sizeof raw);
    uint8_t *p = (uint8_t *)(((uintptr_t)raw + sizeof raw + align - 1u) & ~(uintptr_t)(align - 1u));
    memcpy(p - sizeof raw, &raw, sizeof raw);
    return p;
}

static void release(void *memory, const size_t size)
{
    (void)size;
    if (!memory) return;
    uint8_t *raw;
    memcpy(&raw, (uint8_t *)memory - sizeof raw, sizeof raw);
    free(raw);
}
#endif

// As many workers as the tick has threads: a world steps the same with any.
static int workers_now(void)
{
    const uint32_t threads = purr_job_threads();
    return threads > B2_MAX_WORKERS ? B2_MAX_WORKERS : (int)threads;
}

// Pairs of shapes that never meet while Box2D steps (ignored.inc)
static uint32_t ignored_count;
static bool ignores(b2ShapeId x, b2ShapeId y);
// ...and the game's own table of which layers meet, while Box2D steps (layers.inc)
static bool layer_rows_on;
static bool layers_meet(b2ShapeId x, b2ShapeId y);

// Sensors never report another sensor, including when custom categories or
// positive collision groups would otherwise admit the pair; two shapes
// code said never meet don't (ignored.inc); and two whose layers the game's
// own matrix says don't meet don't (layers.inc).
static bool sensor_filter(b2ShapeId a, b2ShapeId b, void *context)
{
    (void)context;
    if (b2Shape_IsSensor(a) && b2Shape_IsSensor(b)) return false;
    if (layer_rows_on && !layers_meet(a, b)) return false;
    return ignored_count == 0 || !ignores(a, b);
}

// One-way platforms (OneWay, box2d.purr). Each shape of an entity with a OneWay has Box2D's pre-solve events on, and
// its numbers in its surface material, where b2t_keep_one_way puts them before each step: its user material id is the
// cosine of half its arc (the low 32 bits) and of half its side arc (the high, with its two side flags in that
// float's sign and top exponent bit, which a cosine between 0 and 1 leaves clear), its debug colour its angle's bits.
// Box2D asks the callbacks below of each touch of such a shape, on its solver's threads: they read the manifold or the
// continuous hit's normal, the two shapes' own flag and material, and the platform's body's turn, which nothing writes
// while Box2D asks (the narrow phase, and the continuous stage after the bodies it reads are finalized), so their
// answer is the same on every machine and in any order of threads. A touch they give no points stays so while its
// shapes still touch (Box2D, contact.c: `b2_simHeldOff`, in the world's image), so a body that came in from below and
// stopped inside the platform falls back through it, as Unity's own effector has it.
#define ONE_WAY_SIDE_SLIDES (UINT32_C(1) << 31) // A touch at its side has no friction
#define ONE_WAY_SIDE_DEAD (UINT32_C(1) << 30)   // ...and no bounce
#define ONE_WAY_EDGE 1e-4f // How far past the arc's edge, as a cosine, still meets: its edges are in it

static uint32_t float_bits(const float f)
{
    uint32_t u;
    memcpy(&u, &f, sizeof u);
    return u;
}

static float bits_float(const uint32_t u)
{
    float f;
    memcpy(&f, &u, sizeof f);
    return f;
}

// An angle the game or the bake gives, as Box2D's rotation: by the framework's own sines, not b2MakeRot's, whose
// approximation is a hair off (22.5 degrees made 22.564, the worst near 12 degrees by 0.095), so a body set to an angle
// is turned to it and reads it back. Each use is a body made or moved, a shape's or a joint's frame, or a query's
// shape: none is paid by a body a tick. What Box2D works out in a step is its own arithmetic.
static b2Rot rot_of(const float angle)
{
    return (b2Rot){purr_cos_f(angle), purr_sin_f(angle)};
}

// Whether `platform`, where it's one-way, meets a shape `away` from it (the touch's normal from it to the other), and
// a touch at its side's friction and bounce taken away as it says
static bool one_way_meets(const b2ShapeId platform, const b2Vec2 away, float *friction, float *restitution)
{
    if (!b2Shape_ArePreSolveEventsEnabled(platform)) return true;
    const b2SurfaceMaterial m = b2Shape_GetSurfaceMaterial(platform);
    const b2CosSin turn = b2ComputeCosSin(bits_float(m.customColor));
    const b2Vec2 up = b2RotateVector(b2Body_GetRotation(b2Shape_GetBody(platform)), (b2Vec2){-turn.sine, turn.cosine});
    if (b2Dot(up, away) < bits_float((uint32_t)m.userMaterialId) - ONE_WAY_EDGE) return false;
    const uint32_t side = (uint32_t)(m.userMaterialId >> 32);
    if ((side & (ONE_WAY_SIDE_SLIDES | ONE_WAY_SIDE_DEAD)) == 0) return true;
    // Its left and right are its up turned a quarter: how near the normal is to one of them
    if (b2AbsFloat(b2Cross(away, up)) >= bits_float(side & ~(ONE_WAY_SIDE_SLIDES | ONE_WAY_SIDE_DEAD)) - ONE_WAY_EDGE) {
        if (side & ONE_WAY_SIDE_SLIDES) *friction = 0.0f;
        if (side & ONE_WAY_SIDE_DEAD) *restitution = 0.0f;
    }
    return true;
}

// Before the solver: a touch either shape of which lets the other through has no points (manifold normals go from A
// to B)
static void one_way_touch(b2ShapeId a, b2ShapeId b, b2Manifold *manifold, float *friction, float *restitution, void *context)
{
    (void)context;
    const b2Vec2 normal = manifold->normal;
    if (!one_way_meets(a, normal, friction, restitution) || !one_way_meets(b, b2Neg(normal), friction, restitution))
        manifold->pointCount = 0;
}

// A fast body's sweep: what a platform lets through doesn't stop it there, or it would snag on the platform's
// underside (the hit's normal goes from A, the shape it hit, to B, the fast one's)
static bool one_way_hit(b2ShapeId a, b2ShapeId b, b2Pos point, b2Vec2 normal, void *context)
{
    (void)point;
    (void)context;
    float friction = 0.0f, restitution = 0.0f;
    return one_way_meets(a, normal, &friction, &restitution) && one_way_meets(b, b2Neg(normal), &friction, &restitution);
}

static bool faults_stop; // numbers.inc
static int fault(const char *condition, const char *file, int line);

static void make(world *w, const int workers)
{
#ifdef __wasm__
    static bool set;
    if (!set) b2SetAllocator(allocate, release);
    set = true;
#endif
    b2WorldDef def = b2DefaultWorldDef();
    def.workerCount = workers;
    def.enqueueTask = enqueue;
    def.finishTask = finish;
    if (!faults_stop) b2SetAssertFcn(fault);
    w->id = b2CreateWorld(&def);
    if (always) b2World_SetSnapshotAwakeShare(w->id, 1);
    w->made = true;
    w->workers = workers;
    w->stamp = 0;
    w->chain = 0;
    memset(w->bases, 0, sizeof w->bases);
    w->image_size = 0;
    w->before_good = false;
    b2World_SetCustomFilterCallback(w->id, sensor_filter, NULL);
    ignored_count = 0; // ...which knows of no pairs ignored until IgnorePairs hands them (ignored.inc)
    layer_rows_on = false; // ...nor the game's own layer matrix until UseLayerMatrix hands it (layers.inc)
    b2World_SetPreSolveCallback(w->id, one_way_touch, one_way_hit, NULL); // One-way platforms (above)
    w->shape_epoch += 1;
    if (w->shape_epoch == 0) {
        if (w->shape_sources) memset(w->shape_sources, 0, (size_t)w->shape_sources_room * sizeof *w->shape_sources);
        w->shape_epoch = 1;
    }
    if (w->controls) memset(w->controls, 0, (size_t)w->controls_room * sizeof *w->controls);
    if (w->kinds) memset(w->kinds, 0, w->kinds_room);
    w->kinds_at = w->controls_at = w->shapes_at = w->shapes_from = moment();
}

static void unmake(world *w)
{
    if (w->made) b2DestroyWorld(w->id);
    w->made = false;
}

static b2BodyId body_of(const world *w, const int64_t id)
{
    return (b2BodyId){(int32_t)(uint32_t)id, (uint16_t)(w->id.index1 - 1), (uint16_t)((uint64_t)id >> 32)};
}

static b2ShapeId shape_of(const world *w, const int64_t id)
{
    return (b2ShapeId){(int32_t)(uint32_t)id, (uint16_t)(w->id.index1 - 1), (uint16_t)((uint64_t)id >> 32)};
}

// A body's or a shape's handle without its world, which is whichever of C's
// worlds the match's state is in.
static int64_t handle(const int32_t index1, const uint16_t generation)
{
    return (int64_t)((uint64_t)(uint32_t)index1 | (uint64_t)generation << 32);
}

static int64_t body_handle(const b2BodyId id)
{
    return handle(id.index1, id.generation);
}

static int64_t shape_handle(const b2ShapeId id)
{
    return handle(id.index1, id.generation);
}

// What a body is, remembered (world.kinds): `kind` is one more than its type, or 0 to forget it.
static void know(world *w, const int32_t index, const uint8_t kind)
{
    const uint32_t at = (uint32_t)index;
    if (at >= w->kinds_room) {
        if (kind == 0) return;
        uint32_t room = w->kinds_room ? w->kinds_room : 1024u;
        while (room <= at) room *= 2u;
        w->kinds = purr_realloc(w->kinds, w->kinds_room, room);
        memset(w->kinds + w->kinds_room, 0, room - w->kinds_room);
        w->kinds_room = room;
    }
    // A kind that was known and is another, or none: what Enter left alone by it, it looks at again (b2t_enter).
    // One that becomes known changes nothing of a body that was
    if (w->kinds[at] != 0 && w->kinds[at] != kind) w->kinds_at = moment();
    w->kinds[at] = kind;
}

// For Enter: the runs of bodies that count as written this tick, though nothing wrote them (changed.inc)
static void touch_wrong(purr_rows *rows, const physics *p);

#include "kept.inc"
static b2MassData shapes_weight(b2BodyId id, bool *solid); // weights.inc
static void starts_open(void); // starts.inc
static void start_of(int64_t body);
static void keep_starts(const world *w);

// The number a run is kept by, for a system whose work follows from fields of its rows, whose bytes `content`
// is of (purr_rows_same), and from what C's world remembers outside them, which `at` is a number of
static uint64_t world_run_key(const purr_rows *rows, const char tag, const uint64_t content, const uint64_t at)
{
    const uint64_t of[2] = {content, at};
    return run_key(rows, tag, purr_hash_more(PURR_HASH_START, of, sizeof of));
}

// Something done to the tick's world, into its stamp: what, and with what.
// Everything that changes the world says so here, or two worlds that differ
// would go by one stamp.
static void note(const char what, const void *with, const size_t size)
{
    active->chain = purr_hash_more(purr_hash_more(active->chain, &what, 1), with, size);
}

// ---------------------------------------------------------------------------
// The tick's world

bool b2t_open(const int64_t stamp)
{
    starts_open();
    // A tick starts here. The last one's new bodies each have their entity: Own puts down every one Enter made
    if (made_taken != made_count) {
        fprintf(stderr, "Box2D: %d bodies made last tick have no entity\n", (int)(made_count - made_taken));
        abort();
    }
    made_count = made_taken = 0;
    new_speed_count = 0;
    entered = kinds_moved = controls_moved = false;
    entered_count = 0;
    lull_count = 0;
    nudge_count = 0;
    waiter_count = 0;
    shed_count = 0;
    remade_count = 0;
    through_count = 0;
    said_count = -1;
    piece_count = 0;
    sheds_sorted = false;
    const int workers = workers_now();
    for (int i = 0; i < WORLDS; i++) {
        world *w = &worlds[i];
        if (!w->made || w->stamp != stamp || w->workers != workers) continue;
        w->used = ++uses;
        w->chain = (uint64_t)stamp;
        active = w;
        return true;
    }
    return false;
}

// Whether a body of the tick's world keeps its speed where its center of mass moves and where it's off (Physics.keepsSpeed).
// The world's setting is the program's, and the match says it every tick
static bool speeds_kept;

void b2t_keep_speeds(const bool keep)
{
    speeds_kept = keep;
    b2World_KeepSpeeds(active->id, keep);
}

// One of C's worlds, made from a match's image and at its stamp.
static world *restore(const uint8_t *image, const int32_t size, const int64_t stamp)
{
    const int workers = workers_now();
    world *w = NULL;
    const int most = ever_held ? WORLDS : WORLDS_UNHELD;
    for (int i = 0; i < most && !w; i++) {
        if (!worlds[i].made) w = &worlds[i];
    }
    for (int i = 0; i < most && !w; i++) { // None to spare: the one a tick had longest ago
        bool oldest = true;
        for (int k = 0; k < most; k++) oldest = oldest && worlds[i].used <= worlds[k].used;
        if (oldest) w = &worlds[i];
    }
    // An empty one for a match that starts, and for other workers than it has
    if (w->made && (size == 0 || w->workers != workers)) unmake(w);
    if (!w->made) make(w, workers);
    const uint64_t began = measuring ? purr_time_now_ns() : 0;
    restores += size > 0;
    if (size > 0 && !b2World_Restore(w->id, image, size)) {
        fprintf(stderr, "Box2D can't read the match's physics world (%d bytes), because another build of the game made it\n",
                (int)size);
        abort();
    }
    if (measuring) image_ns += purr_time_now_ns() - began;
    if (size == 0 || !b2GetSnapshotBases(image, size, w->bases)) memset(w->bases, 0, sizeof w->bases);
    w->shape_epoch += 1;
    if (w->shape_epoch == 0) {
        if (w->shape_sources) memset(w->shape_sources, 0, (size_t)w->shape_sources_room * sizeof *w->shape_sources);
        w->shape_epoch = 1;
    }
    if (w->controls) memset(w->controls, 0, (size_t)w->controls_room * sizeof *w->controls);
    if (w->kinds) memset(w->kinds, 0, w->kinds_room); // Its bodies are the image's now: none is known
    w->kinds_at = w->controls_at = w->shapes_at = w->shapes_from = moment(); // ...and no run is left alone by what was
    w->image_size = size;
    w->before_good = false; // Its next image is written whole
    b2World_SetCustomFilterCallback(w->id, sensor_filter, NULL);
    ignored_count = 0; // ...which knows of no pairs ignored until IgnorePairs hands them (ignored.inc)
    layer_rows_on = false; // ...nor the game's own layer matrix until UseLayerMatrix hands it (layers.inc)
    b2World_SetPreSolveCallback(w->id, one_way_touch, one_way_hit, NULL); // A restore clears both
    w->stamp = stamp;
    w->chain = (uint64_t)stamp;
    w->used = ++uses;
    return w;
}

void b2t_restore(const uint8_t *image, const int32_t size, const int64_t stamp)
{
    active = restore(image, size, stamp);
}

static void shed_add(int64_t shape, int64_t body, int64_t chain);
static int64_t chain_handle(b2ShapeId shape);
static void through_keep(b2ShapeId shape);

// The shapes of a body that goes, for what the step says of them (pairs.inc): all where `whole`, or a chain's alone
static void shed_body(const b2BodyId id, const bool whole)
{
    const b2World *in = b2GetWorld(id.world0);
    for (int k = in->bodies.data[id.index1 - 1].headShapeId; k != B2_NULL_INDEX; k = in->shapes.data[k].nextShapeId) {
        const b2ShapeId shape = {k + 1, id.world0, in->shapes.data[k].generation};
        const int64_t chain = chain_handle(shape);
        if (whole || chain) shed_add(shape_handle(shape), body_handle(id), chain);
    }
}

void b2t_gone(const int64_t *bodies, const int32_t count, const bool whole)
{
    for (int32_t i = 0; i < count; i++) {
        const b2BodyId id = body_of(active, bodies[i]);
        if (!b2Body_IsValid(id)) continue;
        shed_body(id, whole);
        b2DestroyBody(id);
        know(active, id.index1, 0);
        note('g', &bodies[i], sizeof bodies[i]);
    }
}

static void shed_add(const int64_t shape, const int64_t body, const int64_t chain)
{
    if (shed_count == shed_room) {
        const int32_t room = shed_room ? shed_room * 2 : 16;
        sheds = purr_realloc(sheds, (size_t)shed_room * sizeof *sheds, (size_t)room * sizeof *sheds);
        shed_room = room;
    }
    sheds[shed_count++] = (shed_shape){shape, body, chain};
}

// The shapes of parts whose entities were destroyed come off their bodies,
// which weigh what's left. One whose body went with it is gone already.
void b2t_shed(const int64_t *shapes, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        const b2ShapeId id = shape_of(active, shapes[i]);
        if (!b2Shape_IsValid(id)) continue;
        shed_add(shapes[i], body_handle(b2Shape_GetBody(id)), chain_handle(id));
        through_keep(id);
        b2DestroyShape(id, true);
        note('h', &shapes[i], sizeof shapes[i]);
    }
}

// For a host, and for tests: C's worlds go, as when a program starts. Matches
// lose nothing, as their state is their own.
void b2t_forget(void)
{
    b2SetLengthUnitsPerMeter(1.0f);
    for (int i = 0; i < WORLDS; i++) {
        unmake(&worlds[i]);
        free(worlds[i].before);
        free(worlds[i].whole);
        free(worlds[i].kinds);
        free(worlds[i].controls);
        free(worlds[i].shape_sources);
        worlds[i] = (world){0};
    }
    ever_held = false;
    active = NULL;
    asked = NULL;
    new_speed_count = 0;
    made_count = made_taken = 0;
    entered = kinds_moved = controls_moved = false;
    entered_count = 0;
    lull_count = 0;
    nudge_count = 0;
    waiter_count = 0;
    slept = false;
    shed_count = 0;
    remade_count = 0;
    through_count = 0;
    said_count = -1;
    piece_count = 0;
    sheds_sorted = false;
    memset(kept_runs, 0, sizeof kept_runs); // And what was kept of runs with nothing to do (kept.inc)
    memset(kept_places, 0, sizeof kept_places);
    memset(kept_spans, 0, sizeof kept_spans);
    places_left = 0;
    spans_left = 0;
    kept_clock = 0;
    kept_left = 0;
    kept_left_alone = 0;
    kept_gone = 0;
    ticks_followed = 0;
    runs_passed = 0;
    owed_looks = 0;
    owed_asked = 0;
    copy_passes = 0;
}

// For tests: how many ticks went through the bodies for the ones other shards own (CopyBodies, which says so
// here) since C's worlds were last forgotten. In a world that isn't sharded that's none: every body is its own.
void b2t_copy_pass(void)
{
    __atomic_fetch_add(&copy_passes, 1, __ATOMIC_RELAXED);
}

int32_t b2t_copy_passes(void)
{
    return __atomic_load_n(&copy_passes, __ATOMIC_RELAXED);
}

// For tests: off, every system goes through every run, as it did before any was kept (kept.inc): a match has to
// come out the same either way. And how many runs were left alone since C's worlds were last forgotten.
void b2t_keep(const bool on)
{
    keeping = on;
}

int32_t b2t_kept(void)
{
    return __atomic_load_n(&kept_left, __ATOMIC_RELAXED) + kept_left_alone;
}

// For tests: how many runs of bodies Leave left alone without reading a row of them (kept.inc, By span), since
// C's worlds were last forgotten.
int32_t b2t_leaves_left(void)
{
    return __atomic_load_n(&spans_left, __ATOMIC_RELAXED);
}

// For tests: how many runs a system that keeps them went through all the same, since then: a run that was
// written, or one it hadn't seen. In a world at rest that's none.
int32_t b2t_looked(void)
{
    return __atomic_load_n(&kept_gone, __ATOMIC_RELAXED);
}

// For tests: a step is shared out over the tick's threads from this many
// bodies awake, where it takes thousands for that to pay. None is the usual.
void b2t_share_from(const int32_t bodies)
{
    share_from = bodies > 0 ? bodies : SHARED_BODIES;
}

// For tests: every image that's written as what changed of the last one is
// also taken whole, and the two compared. One byte apart ends the program,
// saying where: the image is in the match's hash, and a player who joins makes
// their world from it. With `whenever`, the worlds made from here on write
// their images in parts whenever they can, where they'd write them whole
// while most of their bodies are awake: more for the check to see.
void b2t_check(const bool on, const bool whenever)
{
    checking = on;
    always = on && whenever;
}

// How many images were written whole, and how many as what changed of the
// last one, since the program started: tests read it to see they test both.
void b2t_images(int32_t *whole, int32_t *in_parts)
{
    *whole = images_whole;
    *in_parts = images_in_parts;
}

// How many steps were shared out over threads, and how many times a world was
// made from an image: what tests and benchmarks read.
int32_t b2t_shared_steps(void)
{
    return shared_steps;
}

int32_t b2t_restores(void)
{
    return restores;
}

// Where a tick's time goes, for a benchmark that asks: Box2D's own step, and
// its state into an image or back out of one. Nanoseconds since the last call;
// the first starts the measuring.
void b2t_measure(uint64_t *step, uint64_t *image)
{
    measuring = true;
    *step = step_ns;
    *image = image_ns;
    step_ns = 0;
    image_ns = 0;
}

// Of the images since the last call, how many of their 16 KiB blocks changed
// from one image to the next, and how many there were: what a match's
// snapshots can't share, and what's hashed again. Counting keeps a copy of
// each image and compares the next with it, inside the tick, which only a
// measured run does: `took` is the nanoseconds of that, to take off the
// tick's.
void b2t_measure_blocks(uint64_t *changed, uint64_t *in_all, uint64_t *took)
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

// What a body is, as its component says: a number that's none of the three is
// a body that moves, as one that says nothing is.
static b2BodyType type_of(const int32_t type)
{
    return type == b2_staticBody || type == b2_kinematicBody ? (b2BodyType)type : b2_dynamicBody;
}

// Whether Box2D has the body turned otherwise than `angle`. A static body's angle is code's own, kept as code wrote it
// (Leave), and Box2D's angle of the rotation it makes is only near it (b2Atan2 is a polynomial's: a floor turned
// 0.25 in a scene reads 0.250008792), so it's the rotations that are compared, to the bit. A body that moves has the
// angle Box2D's step left it, read back as Box2D's angle of its rotation.
static bool turned_other(const b2BodyId id, const float angle)
{
    const b2Rot q = b2Body_GetRotation(id);
    if (b2Body_GetType(id) != b2_staticBody) return b2Rot_GetAngle(q) != angle;
    const b2Rot wanted = rot_of(angle);
    return q.c != wanted.c || q.s != wanted.s;
}

static void push_later(const body *b)
{
    if (nudge_count == nudge_room) {
        const int32_t room = nudge_room ? nudge_room * 2 : 64;
        nudges = purr_realloc(nudges, (size_t)nudge_room * sizeof *nudges, (size_t)room * sizeof *nudges);
        nudge_room = room;
    }
    nudges[nudge_count++] = (nudge){b->id, b->impulse, b->turn};
}

static float gravity_of(float v); // numbers.inc
static float damping_of(float v);

// A body's component into Box2D: made, if it's new, or else what code wrote
// into it since the last step. Whether it was made.
static bool sync_body(body *b)
{
    world *w = active;
    if (b->step_sleep_time < 0) b->step_sleep_time = 0; // Its first step: it isn't new again where the match is loaded
    const body was = *b;
    uint8_t did = 0; // What was done, a bit each
    b2BodyId id;
    if (b->id == 0) {
        b2BodyDef def = b2DefaultBodyDef();
        def.type = type_of(b->type);
        def.position = b2ToPos((b2Vec2){b->position.x, b->position.y});
        def.rotation = rot_of(b->angle);
        def.linearVelocity = (b2Vec2){b->velocity.x, b->velocity.y};
        def.angularVelocity = b->spin;
        def.linearDamping = damping_of(b->linear_damping);
        def.angularDamping = damping_of(b->angular_damping);
        def.gravityScale = gravity_of(b->gravity_scale);
        def.sleepThreshold = damping_of(b->sleep_speed); // And 0 for what's no number
        def.motionLocks.angularZ = b->fixed_rotation;
        def.motionLocks.linearX = b->lock_x;
        def.motionLocks.linearY = b->lock_y;
        def.isBullet = b->bullet;
        // Paused: made out of the world, and kept out by ConfigureBodies (off.inc) from this tick on. Its speeds stay
        // its component's, which Box2D keeps none of for a body that's out
        def.isEnabled = !b->paused;
        // Spawned asleep: it's made so, by itself, and is there for the others to rest on or run into. A
        // static body is neither asleep nor awake
        if (def.type == b2_staticBody) b->asleep = false;
        def.isAwake = !b->asleep;
        id = b2CreateBody(w->id, &def);
        if (!b->asleep && b->step_sleep_time > 0.0f && def.type != b2_staticBody) {
            b2World *bw = b2GetWorld(id.world0);
            b2Body *bd = b2GetBodyFullId(bw, id);
            bd->sleepTime = b->step_sleep_time;
        }
        b->id = handle(id.index1, id.generation);
        if (b->id != 0) know(w, id.index1, (uint8_t)(def.type + 1));
        if (b->spin != 0 && def.type == b2_dynamicBody && !b->asleep && !b->paused) keep_new_speed(b->id, b->velocity);
        did |= 1u;
    } else {
        // What code wrote since the last step, and only that: a body nothing
        // touched stays as Box2D has it, asleep if it was
        id = body_of(w, b->id);
        if (!b2Body_IsValid(id)) return 0;
        if (b2Body_GetType(id) != type_of(b->type)) {
            // What it is, before where it is and how fast, which are then the new kind's to take. Box2D lets go
            // of everything the body touched and finds it again at the step, and wakes the body with what it's
            // joined to by touching. What rested on a body that's now one that never moves, or leaned on one
            // that's now pushed around, is woken here, while Box2D still knows what that is
            b2Body_WakeTouching(id);
            b2Body_SetType(id, type_of(b->type));
            know(w, id.index1, (uint8_t)(type_of(b->type) + 1));
            did |= 64u;
        }
        const b2Pos at = b2Body_GetPosition(id);
        if ((float)at.x != b->position.x || (float)at.y != b->position.y || turned_other(id, b->angle)) {
            b2Body_SetTransform(id, b2ToPos((b2Vec2){b->position.x, b->position.y}), rot_of(b->angle));
            // Box2D moves a sleeping body and leaves it asleep, hanging where it was put, and leaves asleep
            // what rested on a body that's moved from under it. Code has no other way to say a body should
            // wake than to move it, so a body that's moved is awake, and so is what it touched. It follows
            // from the move, which is what's noted.
            b2Body_SetAwake(id, true);
            b2Body_WakeTouching(id);
            did |= 2u;
        }
        const b2Vec2 velocity = b2Body_GetLinearVelocity(id);
        if (velocity.x != b->velocity.x || velocity.y != b->velocity.y) {
            b2Body_SetLinearVelocity(id, (b2Vec2){b->velocity.x, b->velocity.y});
            did |= 4u;
        }
        if (b2Body_GetAngularVelocity(id) != b->spin) {
            b2Body_SetAngularVelocity(id, b->spin);
            did |= 8u;
        }
        // Asleep or awake, where code wrote another than the last step left. Waking is done here, and
        // Box2D wakes all of what the body fell asleep with. Sleeping waits for the step (put_to_sleep).
        // A static body is neither, and reads so: one that was asleep and was just made static, too
        if (b2Body_GetType(id) == b2_staticBody) {
            b->asleep = false;
        } else if (b->asleep != b->step_asleep) {
            if (!b->asleep) b2Body_SetAwake(id, true);
            did |= 128u;
        }
    }
    const bool is_new = did & 1u;
    // A new sleeping body must go last too: changing the world's sleeping setting or gravity below
    // wakes it after creation, just as those changes wake a body code put to sleep this tick.
    if (b->asleep && (is_new || b->asleep != b->step_asleep)) {
        if (lull_count == lull_room) {
            const int32_t room = lull_room ? lull_room * 2 : 64;
            lulls = purr_realloc(lulls, (size_t)lull_room * sizeof *lulls, (size_t)room * sizeof *lulls);
            lull_room = room;
        }
        lulls[lull_count++] = b->id;
    }
    b->step_asleep = b->asleep; // What Leave makes of both, once the step has had its say
    // A body that was just made has no shape yet, so no weight, and an impulse would do nothing to it: the
    // ones it was spawned with wait for the step, which gives them once its shapes are on it (push_new). Those
    // of one that's there wait for it too, for what the tick does to its weight (push_old). Either way they're
    // given once, and noted here. One that's out of the world keeps its own for now (give_pushes)
    const bool pushed = b->impulse.x != 0 || b->impulse.y != 0 || b->turn != 0;
    const bool out = pushed && !is_new && !b2Body_IsEnabled(id);
    if (out) push_waits(b->id);
    else if (pushed && !is_new) push_later(b);
    if (!out && (b->impulse.x != 0 || b->impulse.y != 0)) {
        b->impulse = (purr_float2){0, 0};
        did |= 16u;
    }
    if (!out && b->turn != 0) {
        b->turn = 0;
        did |= 32u;
    }
    if (did) {
        note('b', &was, BODY_BYTES);
        note('d', &did, sizeof did);
    }
    return did & 1u;
}

// A run of bodies' fields, as the match keeps them: an array a field, a value
// a body (purr/rows.h). Asked for again once a body was written, as what's
// written may be other memory than what was read.
typedef struct body_fields {
    const int32_t *id; // A long is two fields: its low half, then its high
    const int32_t *id_high;
    const int32_t *type;
    const float *x;
    const float *y;
    const float *angle;
    const float *vx;
    const float *vy;
    const float *spin;
    const float *impulse_x;
    const float *impulse_y;
    const float *turn;
    const float *step_x;
    const float *step_y;
    const float *step_angle;
    const float *step_vx;
    const float *step_vy;
    const float *step_spin;
    const int32_t *flags; // Its four bools, of which two say whether it's asleep (flags_asleep)
} body_fields;

static body_fields fields_of(const purr_rows *rows)
{
    return (body_fields){
        .id = purr_rows_ints(rows, 0, offsetof(body, id)),
        .id_high = purr_rows_ints(rows, 0, offsetof(body, id) + 4),
        .type = purr_rows_ints(rows, 0, offsetof(body, type)),
        .x = purr_rows_floats(rows, 0, offsetof(body, position.x)),
        .y = purr_rows_floats(rows, 0, offsetof(body, position.y)),
        .angle = purr_rows_floats(rows, 0, offsetof(body, angle)),
        .vx = purr_rows_floats(rows, 0, offsetof(body, velocity.x)),
        .vy = purr_rows_floats(rows, 0, offsetof(body, velocity.y)),
        .spin = purr_rows_floats(rows, 0, offsetof(body, spin)),
        .impulse_x = purr_rows_floats(rows, 0, offsetof(body, impulse.x)),
        .impulse_y = purr_rows_floats(rows, 0, offsetof(body, impulse.y)),
        .turn = purr_rows_floats(rows, 0, offsetof(body, turn)),
        .step_x = purr_rows_floats(rows, 0, offsetof(body, step_position.x)),
        .step_y = purr_rows_floats(rows, 0, offsetof(body, step_position.y)),
        .step_angle = purr_rows_floats(rows, 0, offsetof(body, step_angle)),
        .step_vx = purr_rows_floats(rows, 0, offsetof(body, step_velocity.x)),
        .step_vy = purr_rows_floats(rows, 0, offsetof(body, step_velocity.y)),
        .step_spin = purr_rows_floats(rows, 0, offsetof(body, step_spin)),
        .flags = purr_rows_ints(rows, 0, FLAGS),
    };
}

#include "numbers.inc"

// Whether a body's component says it's another kind than Box2D has it as:
// code wrote its `type`. There's no field for what it was: Box2D is asked. It's
// asked once for each body, and its answer kept (world.kinds) until the body
// goes or the world is made from an image, as every body is looked at every
// tick and a call into Box2D for each would cost more than all the rest of
// what Enter looks at. What's kept is only ever Box2D's own answer, or what it
// was just told.
static bool retyped(world *w, const int32_t id, const int32_t id_high, const int32_t type)
{
    const uint32_t at = (uint32_t)id;
    uint8_t kind = at < w->kinds_room ? w->kinds[at] : 0;
    if (kind == 0) {
        const b2BodyId asked_of = {id, (uint16_t)(w->id.index1 - 1), (uint16_t)(uint32_t)id_high};
        if (!b2Body_IsValid(asked_of)) return false;
        kind = (uint8_t)(b2Body_GetType(asked_of) + 1);
        know(w, id, kind);
    }
#ifndef NDEBUG
    // A build that checks itself asks every time, and holds what's kept to the answer
    const b2BodyId checked = {id, (uint16_t)(w->id.index1 - 1), (uint16_t)(uint32_t)id_high};
    if (b2Body_IsValid(checked) && kind != (uint8_t)(b2Body_GetType(checked) + 1)) {
        fprintf(stderr, "Box2D: body %d is kept as kind %d, and is %d\n", (int)id, (int)kind - 1, (int)b2Body_GetType(checked));
        abort();
    }
#endif
    return kind != (uint8_t)(type_of(type) + 1);
}

// The system Enter: new bodies are made, and what code wrote into a body since
// the last step goes to Box2D. A body nothing wrote to costs these
// comparisons, and nothing else. It runs on one thread, its rows in order
// (it takes Physics to write), as what's done to the world is noted in order.
//
// It's asked by chunk which bodies have anything written (purr/rows.h, By
// chunk). A chunk with none is kept (kept.inc), and left alone from then on.
// Whether a body has something written is its fields compared with each other
// and, for its `type`, with the kind C's world remembers of it (retyped). So
// the chunk is kept by what its bodies' fields hold and by the number the
// world's kinds are at (world.kinds_at), which is another whenever a kind that
// was known changes, and only when every body of the chunk had a kind that was
// known: then every comparison made here comes out as it did, for the same
// bytes and the same number. A world's scenery, and a world at rest, cost the
// asking.
static bool enter_has(world *w, const body_fields *f, const uint32_t i)
{
    const bool moved = f->x[i] != f->step_x[i] || f->y[i] != f->step_y[i] || f->angle[i] != f->step_angle[i];
    const bool pushed = f->vx[i] != f->step_vx[i] || f->vy[i] != f->step_vy[i] || f->spin[i] != f->step_spin[i];
    const bool nudged = f->impulse_x[i] != 0 || f->impulse_y[i] != 0 || f->turn[i] != 0;
    const bool is_new = f->id[i] == 0 && f->id_high[i] == 0;
    const bool lulled = flags_asleep(f->flags[i]) != flags_step_asleep(f->flags[i]); // Put to sleep, or woken
    return is_new || moved || pushed || nudged || lulled || retyped(w, f->id[i], f->id_high[i], f->type[i]);
}

static void enter_asked(purr_rows *rows, const physics *p)
{
    world *w = active;
    const uint32_t count = purr_rows_count(rows);
    if (!kinds_moved && rows_live(rows)) { // Once, where it's asked again
        entered = true;
        entered_chunks = grown(entered_chunks, entered_count, &entered_room, sizeof *entered_chunks);
        entered_chunks[entered_count++] = (entered_chunk){purr_rows_entities(rows), count};
    }
    uint64_t key = 0;
    uint64_t content = PURR_HASH_START;
    uint64_t version = PURR_HASH_START;
    if (keeping && !kinds_moved && purr_rows_same(rows, 0, 0, BODY_BYTES, &content, &version)) key = world_run_key(rows, 'E', content, w->kinds_at);
    if (kept_has(key)) return;
    bool nothing = true;
    const purr_entity *entities = purr_rows_entities(rows);
    const body_fields f = fields_of(rows);
    for (uint32_t i = 0; i < count; i++) {
        if (!purr_rows_has(rows, i)) continue;
        if (enter_has(w, &f, i) || (kinds_moved && !owns_body(p, entities[i], (int64_t)((uint64_t)(uint32_t)f.id[i] | (uint64_t)(uint32_t)f.id_high[i] << 32)))) {
            purr_rows_due(rows, i);
            nothing = false;
        } else if ((uint32_t)f.id[i] >= w->kinds_room || w->kinds[(uint32_t)f.id[i]] == 0) {
            nothing = false; // One whose body C's world hasn't: nothing here says when it would
        }
    }
    if (nothing) kept_add(key);
}

// An entity that became this player's in a predicted tick (Prediction.Owned) was far in the ones before, so its body is
// held still (HoldFar). It's woken where it is, with its component's speeds: it has none in the set it's held in
static void let_go_near(const purr_rows *rows)
{
    const b2World *c = b2GetWorldFromId(active->id);
    if (!c->holding) return;
    const uint32_t count = purr_rows_count(rows);
    for (uint32_t i = 0; i < count; i++) {
        if (!purr_rows_has(rows, i)) continue;
        body b;
        purr_rows_get(rows, 0, i, &b);
        const b2BodyId id = body_of(active, b.id);
        if (b.id == 0 || !b2Body_IsValid(id)) continue;
        const int set = c->bodies.data[id.index1 - 1].setIndex;
        if (set < b2_firstSleepingSet || !c->solverSets.data[set].held) continue;
        note('y', &b.id, sizeof b.id);
        note('y', &b.velocity, sizeof b.velocity);
        note('y', &b.spin, sizeof b.spin);
        b2Body_SetAwake(id, true);
        if (!numbers_good(&b)) continue; // Enter puts them right
        b2Body_SetLinearVelocity(id, (b2Vec2){b.velocity.x, b.velocity.y});
        b2Body_SetAngularVelocity(id, b.spin);
    }
}

void b2t_enter(purr_rows *rows, physics *p)
{
    if (purr_rows_asked(rows)) {
        let_go_near(rows);
        touch_wrong(rows, p); // What Begin put right without writing a row, of this chunk's (changed.inc)
        enter_asked(rows, p);
        return;
    }
    world *w = active;
    const uint32_t count = purr_rows_count(rows);
    const purr_entity *entities = purr_rows_entities(rows);
    body_fields f = fields_of(rows);
    for (uint32_t i = 0; i < count; i++) {
        if (!enter_has(w, &f, i)) continue;
        body b;
        purr_rows_get(rows, 0, i, &b);
        if (!numbers_good(&b)) {
            tick_entities = rows->entities;
            mend_numbers(&b, &entities[i]);
        }
        const purr_float2 impulse = b.impulse;
        const float turn = b.turn;
        const uint64_t kinds_at = w->kinds_at;
        if (sync_body(&b)) {
            if (made_count == made_room) {
                const int32_t room = made_room ? made_room * 2 : 64;
                made = purr_realloc(made, (size_t)made_room * sizeof *made, (size_t)room * sizeof *made);
                made_room = room;
            }
            // One that's made asleep stays so: the impulses it was spawned with would wake it
            made[made_count++] = b.asleep ? (new_body){b.id, entities[i], {0, 0}, 0} : (new_body){b.id, entities[i], impulse, turn};
        }
        start_of(b.id);
        purr_rows_set(rows, 0, i, &b); // Its id, and the impulses it was given, which are gone
        f = fields_of(rows);
        // A body is another kind, and another entity's Body may name it, which was found as the kind it had: once one
        // is, every body that isn't its entity's own is looked at in its turn, and where one of those changes a kind, the
        // others are asked about again
        if (w->kinds_at != kinds_at && !no_copies() && (!kinds_moved || !owns_body(p, entities[i], b.id))) {
            kinds_moved = true;
            purr_rows_ask_again(rows);
        }
    }
}

// Whose each body Enter made is (Physics.owners, a Map<long, Entity> as generated code lays one out), and how
// many were made (Physics.bodies): what the match keeps of them.
//
// Until 2026-12-05 this was a system written in Purr that ran for every body every tick and asked of each
// whether Enter had made it (b2t_made), 8 to 14 ns a body in a world with nothing new in it. It was one for
// every body on purpose: where a map's blocks lie in the match's heap is in the match's hash, and a loop over
// what was made left them elsewhere. What decides where they lie is when the heap takes back what was let go
// of, which a system that runs for each entity has it do after each one (purr_heap_flush, in generated code).
// So this does what that system did to the match, operation for operation, in its order:
// - After the first body it ran for, whatever the tick's earlier systems had let go of was taken back. That
//   body is the first Enter came to (both go through the bodies in the order of their entities). Where it
//   isn't the first that was made, that comes before any entry; where it is, after its entry.
// - For each body that was made, in the order Enter made them, which is the order that system came to them
//   in: one more body counted, its entry put into the map as generated code puts one (purr_map_insert, the
//   key, the value), and what the map let go of as it grew taken back before the next.
// - The bodies between did nothing, and had nothing to take back.
// A world with no body in it never had the system run, and nothing is done for one.
typedef struct owner_entry { int64_t order; int64_t body; purr_entity entity; } owner_entry;
_Static_assert(sizeof(owner_entry) == 32, "Physics.owners' entry isn't a Map<long, Entity>'s");
static uint32_t owner_hash(const void *key) { return purr_map_hash_bytes(key, sizeof(int64_t)); }
static bool owner_equal(const void *a, const void *b) { return memcmp(a, b, sizeof(int64_t)) == 0; }
static const purr_map_kind owner_kind = {sizeof(owner_entry), offsetof(owner_entry, body), owner_hash, owner_hash, owner_equal};

static bool owns_body(const physics *p, const purr_entity entity, const int64_t body)
{
    const int32_t at = purr_map_find(p->owners, &owner_kind, &body);
    const owner_entry *e = at >= 0 ? purr_map_entry(p->owners, at, &owner_kind) : NULL;
    return e && purr_entity_equal(e->entity, entity);
}

// Whether any entity with a Body comes before `first` in the entities' order
static bool entered_before(const purr_entity first)
{
    for (int32_t k = 0; k < entered_count; k++) {
        const entered_chunk *c = &entered_chunks[k];
        for (uint32_t i = 0; i < c->count; i++) {
            if (!purr_row_gone(&c->entities[i]) && purr_entity_compare(c->entities[i], first) < 0) return true;
        }
    }
    return false;
}

void b2t_own(purr_rows *rows, physics *p)
{
    tick_entities = rows->entities;
    if (!entered) return;
    purr_heap *heap = purr_heap_of(PURR_IN_MATCH);
    if (!made_count || entered_before(made[0].entity)) purr_heap_flush(heap);
    for (; made_taken < made_count; made_taken++) {
        const new_body *n = &made[made_taken];
        p->bodies = purr_add_i(p->bodies, 1);
        bool added;
        owner_entry *e = purr_map_insert(&p->owners, &owner_kind, &n->body, PURR_IN_MATCH, &added);
        if (e) {
            if (added) e->body = n->body;
            e->entity = n->entity;
        }
        purr_heap_flush(heap);
    }
}

static uint64_t shapes_made; // Shapes made, or about to be, which KeepMixing asks of (mixing.inc)

static b2ShapeDef shape_def(const float density, const float friction, const float bounce, const bool sensor)
{
    shapes_made++;
    b2ShapeDef def = b2DefaultShapeDef();
    def.density = density;
    def.material.friction = friction;
    def.material.restitution = bounce;
    def.isSensor = sensor;
    def.enableContactEvents = true; // Touched and Parted
    // ...which a sensor sends too, for the shapes in it. Box2D only reports a shape to a sensor when both
    // say so, and neither does unless it's told to: every shape does, as any may come into a sensor
    def.enableSensorEvents = true;
    // Hit, for two shapes that meet faster than the world's hit speed. Box2D only looks at how fast a contact's
    // points close for the contacts of shapes that ask, and keeps what it found in the contact: one shape of a
    // pair asking is enough, and every shape does
    def.enableHitEvents = true;
    // A sensor doesn't report another: each would report the other, and their entities hear of it twice.
    // Shapes of one group below zero are never set against each other
    if (sensor) def.filter.groupIndex = -1;
    return def;
}

// A box as its component says it, around its body's place.
static b2Polygon box_shape(const box *s)
{
    return b2MakeOffsetBox(0.5f * s->size.x, 0.5f * s->size.y, (b2Vec2){s->offset.x, s->offset.y}, b2Rot_identity);
}

// ---------------------------------------------------------------------------
// The step

// Where the step that just ran left the bodies it moved, each found by its
// index: Box2D says which those are, the ones that were awake for it, with
// where each is now. One that's still awake has its speeds read too. One that
// fell asleep is only marked: b2t_leave asks Box2D about those, if it has to.
// Whether the step that just ran left a body whose index is `low` to `high`, or near them (a bit is 64
// indices): false says it left none of those.
static bool said_between(const uint32_t low, const uint32_t high)
{
    if (low >= left_room || low > high) return false; // No body that far was ever left anywhere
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

// Where the running step left the body at `index`, to write, with room made for it and its run of indices said
static left *left_at(const uint32_t index)
{
    if (index >= left_room) {
        uint32_t room = left_room ? left_room : 1024u;
        while (room <= index) room *= 2u;
        lefts = purr_realloc(lefts, (size_t)left_room * sizeof *lefts, (size_t)room * sizeof *lefts);
        memset(&lefts[left_room], 0, (size_t)(room - left_room) * sizeof *lefts);
        left_room = room;
        const uint32_t words = (room >> 12) + 1u;
        said_bits = purr_realloc(said_bits, (size_t)said_words * sizeof *said_bits, (size_t)words * sizeof *said_bits);
        memset(&said_bits[said_words], 0, (size_t)(words - said_words) * sizeof *said_bits);
        said_words = words;
    }
    said_bits[index >> 12] |= UINT64_C(1) << (index >> 6 & 63u);
    return &lefts[index];
}

static void note_left(const world *w)
{
    if (++stepped == 0) { // Wrapped: no older step's is this one's
        if (lefts) memset(lefts, 0, (size_t)left_room * sizeof *lefts);
        stepped = 1;
    }
    if (said_words) memset(said_bits, 0, (size_t)said_words * sizeof *said_bits);
    const b2BodyEvents events = b2World_GetBodyEvents(w->id);
    b2World *bw = b2GetWorld(w->id.index1 - 1);
    for (int i = 0; i < events.moveCount; i++) {
        const b2BodyMoveEvent *event = &events.moveEvents[i];
        left *l = left_at((uint32_t)event->bodyId.index1);
        l->id = handle(event->bodyId.index1, event->bodyId.generation);
        l->step = stepped;
        l->awake = !event->fellAsleep;
        if (!l->awake) {
            l->sleep_time = 0.0f;
            continue;
        }
        l->sleep_time = b2GetBodyFullId(bw, event->bodyId)->sleepTime;
        const b2Vec2 velocity = b2Body_GetLinearVelocity(event->bodyId);
        l->x = (float)event->transform.p.x;
        l->y = (float)event->transform.p.y;
        l->angle = b2Rot_GetAngle(event->transform.q);
        l->vx = velocity.x;
        l->vy = velocity.y;
        l->spin = b2Body_GetAngularVelocity(event->bodyId);
    }
}

// A body given its impulses. `damps` is the step's length where its bodies are damped before they're pushed
// (Physics.dampFirst), and 0 where the step damps the impulse with the rest of what a body has.
static void push(const world *w, const int64_t on, const purr_float2 impulse, const float turn, const float damps)
{
    const bool pushed = impulse.x != 0 || impulse.y != 0;
    if (!pushed && turn == 0) return;
    const b2BodyId id = body_of(w, on);
    if (!b2Body_IsValid(id)) return;
    if (damps > 0) b2Body_DampFirst(id, damps);
    if (pushed) b2Body_ApplyLinearImpulseToCenter(id, (b2Vec2){impulse.x, impulse.y}, true);
    if (turn != 0) b2Body_ApplyAngularImpulse(id, turn, true);
}

// The impulses code gave the bodies that were there (nudges), given now that
// the tick has done what it does to what they weigh. Noted with them
// (sync_body), so nothing is noted here.
static void push_old(const world *w, const float damps)
{
    for (int32_t i = 0; i < nudge_count; i++) push(w, nudges[i].body, nudges[i].impulse, nudges[i].turn, damps);
    nudge_count = 0;
}

// How fast the bodies made this tick go, once their shapes are on them (new_speed). It follows from what made them, which
// is noted
static void give_speeds(const world *w)
{
    for (int32_t i = 0; i < new_speed_count; i++) {
        const b2BodyId id = body_of(w, new_speeds[i].body);
        if (!b2Body_IsValid(id) || !b2Body_IsEnabled(id) || !b2Body_IsAwake(id)) continue;
        const b2Vec2 now = b2Body_GetLinearVelocity(id);
        const purr_float2 v = new_speeds[i].velocity;
        if (now.x != v.x || now.y != v.y) b2Body_SetLinearVelocity(id, (b2Vec2){v.x, v.y});
    }
    new_speed_count = 0;
}

// The impulses the bodies made this tick were spawned with, given now that
// their shapes are on them and they weigh something, as those of a body that's
// there are (push_old), after them. In the order the bodies were made, and
// noted with them (sync_body), so nothing is noted here.
static void push_new(const world *w, const float damps)
{
    give_speeds(w);
    for (int32_t i = 0; i < made_count; i++) push(w, made[i].body, made[i].impulse, made[i].turn, damps);
}

// The bodies code put to sleep this tick go to sleep, now that everything else
// the tick wrote is Box2D's: last, so that each is asleep as the step starts.
// Box2D puts a body's island to sleep with it, the bodies that touch it and
// the ones those touch, wherever they are and however fast: what they have of
// speed is gone, and each stays where it is until something wakes it. In the
// order Enter came to them, and noted with them (sync_body), so nothing is
// noted here. Whether any was.
static bool put_to_sleep(const world *w)
{
    const bool any = lull_count > 0;
    for (int32_t i = 0; i < lull_count; i++) {
        const b2BodyId id = body_of(w, lulls[i]);
        // One that's asleep already went with a body before it in the list
        if (b2Body_IsValid(id) && b2Body_GetType(id) != b2_staticBody && b2Body_IsAwake(id)) b2Body_SetAwake(id, false);
    }
    lull_count = 0;
    return any;
}

// A number the world is tuned by, as Box2D takes it: none under 0, and none that isn't one.
static float tuned(const float value)
{
    return !(value >= 0) ? 0 : value > 1e9f ? 1e9f : value;
}

// How the world is tuned, as the match says, where that's not how the world is: its own tuning is in its
// image, so it's the last step's wherever the world came from, as its gravity is. Each change is noted, so
// the step that follows isn't one the world can do without, though nothing in it be awake: its image is
// what says how it's tuned.
static void tune(const world *w, const float stiffness, const float damping, const float push_speed, const float bounce_speed,
                 const float hit_speed, const bool sleeping)
{
    const float contacts[3] = {tuned(stiffness), tuned(damping), tuned(push_speed)};
    float has[3];
    b2World_GetContactTuning(w->id, &has[0], &has[1], &has[2]);
    if (has[0] != contacts[0] || has[1] != contacts[1] || has[2] != contacts[2]) {
        b2World_SetContactTuning(w->id, contacts[0], contacts[1], contacts[2]);
        note('k', contacts, sizeof contacts);
    }
    const float bounce = tuned(bounce_speed);
    if (b2World_GetRestitutionThreshold(w->id) != bounce) {
        b2World_SetRestitutionThreshold(w->id, bounce);
        note('r', &bounce, sizeof bounce);
    }
    const float hit = tuned(hit_speed);
    if (b2World_GetHitEventThreshold(w->id) != hit) {
        b2World_SetHitEventThreshold(w->id, hit);
        note('i', &hit, sizeof hit);
    }
    if (b2World_IsSleepingEnabled(w->id) != sleeping) {
        b2World_EnableSleeping(w->id, sleeping); // Off, it wakes every body
        const uint8_t sleeps = sleeping;
        note('z', &sleeps, sizeof sleeps);
    }
}

// The bodies far from this client's player in a predicted tick (`with Far`,
// predictionRange), which HoldFar gives the step to hold where they are
// (b2World_HoldBodies): they don't move, but for the ones a near body moves, and
// a near body meets them as static ones. Only predicted worlds are tagged, so a
// server's tick and a confirmed one give none. Each run of predicted ticks
// starts from a confirmed world, which holds nothing, and holds them once: the
// ticks after it find the world holding, and give none either.
static b2BodyId *far_bodies;
static int32_t far_count, far_room;
static bool far_held; // Whether the world held them already when HoldFar looked
static int32_t holds, held; // For tests: holds made, and awake bodies they put to sleep

int32_t b2t_holds(void) { return holds; }
int32_t b2t_held(void) { return held; }

static void give_far(const int64_t id)
{
    if (far_count == far_room) {
        const int32_t room = far_room ? far_room * 2 : 256;
        far_bodies = purr_realloc(far_bodies, (size_t)far_room * sizeof *far_bodies, (size_t)room * sizeof *far_bodies);
        far_room = room;
    }
    far_bodies[far_count++] = body_of(active, id);
}

void b2t_hold_far(purr_rows *rows, physics *p)
{
    (void)p;
    if (!active || !active->made) return;
    far_held = b2World_IsHolding(active->id);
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
bool b2t_hold_lost(void)
{
    return far_held && active && !b2World_IsHolding(active->id);
}

void b2t_hold_again(const int64_t body, int64_t *stamp)
{
    (void)stamp;
    if (body != 0) give_far(body);
}

// The bodies MoveTargets found sent to a place this tick (targets.inc): how many, with none sent from here on; each
// given the speeds that take it there over the step, and given back what those took of it once the step has
static int32_t aims_taken(void);
static void send_targets(const world *w, int32_t count, float dt, int32_t substeps);
static void land_targets(const world *w, int32_t count);
static int32_t grouped_count;
static void through_again(void); // One-way platforms', of shapes made again (through.inc)
static void let_through_together(void); // One-way platforms' (OneWay.group), below

#include "held.inc"

// UseLengthUnits: a meter in the game's units, for every world of the program. Set only where it differs, so a game
// that says it before each step pays a compare; a value that isn't a finite positive number is left unsaid.
void b2t_length_units(const float units)
{
    if (!(units > 0.0f) || units > 1e30f || units == b2GetLengthUnitsPerMeter()) return;
    b2SetLengthUnitsPerMeter(units);
}

float b2t_length_units_now(void)
{
    return b2GetLengthUnitsPerMeter();
}

// How shapes mix, as Box2D takes it (b2MixingWay): a way there isn't is as usual
static uint32_t ways_good(const uint32_t friction, const uint32_t bounce)
{
    return (friction <= b2_mixTaken ? friction : 0u) | (bounce <= b2_mixTaken ? bounce << 8 : 0u);
}

#include "belts.inc"

static float speed_asked; // The fastest a body goes in the step to come, in meters a second; 0 for Box2D's own

void b2t_limit_speed(const float limit)
{
    speed_asked = isfinite(limit) && limit > 0 ? limit : 0;
}

int64_t b2t_step(const float dt, const int32_t asked_substeps, const purr_float2 asked_gravity, const float stiffness, const float damping,
                 const float push_speed, const float bounce_speed, const float hit_speed, const bool sleeping, const bool damp_first,
                 const float spin_limit, const int32_t friction_mix, const int32_t bounce_mix)
{
    world *w = active;
    lost_count = 0;
    const float fastest = speed_asked;
    speed_asked = 0;
    const int32_t aimed = aims_taken();
    const int32_t laid = belts_taken();
    tune(w, stiffness, damping, push_speed, bounce_speed, hit_speed, sleeping);
    // Gravity that isn't what the world's last step had: the world's own is in its image, so it's the
    // last step's wherever the world came from
    const b2Vec2 pulled = b2World_GetGravity(w->id);
    const purr_float2 gravity = gravity_good(asked_gravity, pulled);
    const int32_t substeps = substeps_good(asked_substeps);
    const bool turned = pulled.x != gravity.x || pulled.y != gravity.y;
    // ...and another way for shapes that don't say how they mix (mixing.inc), which wakes them too
    const uint32_t mixing = ways_good((uint32_t)friction_mix, (uint32_t)bounce_mix);
    const bool remixed = b2World_GetMixing(w->id) != mixing;
    // Nothing awake, nothing done to the world since its last step, and what pulls on it as it was: a
    // step would leave it as it is. The stamp stays, which says so.
    const int32_t far = far_count;
    far_count = 0;
    far_held = false;
    through_again();
    // A tick the match's time scale gives no fixed step: the world isn't stepped (held.inc)
    step_held = hold_asked;
    if (step_held) {
        grouped_count = 0;
        return held_step(w, dt);
    }
    let_through_together();
    if (!turned && !remixed && w->stamp != 0 && w->chain == (uint64_t)w->stamp && b2World_GetAwakeBodyCount(w->id) == 0) return w->stamp;
    note('s', &dt, sizeof dt);
    note('s', &substeps, sizeof substeps);
    note('s', &gravity, sizeof gravity);
    if (damp_first) note('D', &damp_first, sizeof damp_first);
    if (speeds_kept) note('K', &speeds_kept, sizeof speeds_kept);
    if (spin_limit >= 0) note('l', &spin_limit, sizeof spin_limit);
    if (fastest > 0) note('v', &fastest, sizeof fastest);
    if (remixed) note('m', &mixing, sizeof mixing);
    push_old(w, damp_first ? dt : 0);
    push_new(w, damp_first ? dt : 0);
    b2World_SetGravity(w->id, (b2Vec2){gravity.x, gravity.y});
    if (turned) {
        // Everything is awake to feel it: a body at rest would stay where the old gravity left it. Box2D
        // wakes every body when sleeping changes to off, and has no other call for it. Code can put a
        // body to sleep with automatic sleeping off too, so turn it on first in that case, then off again.
        // Either way leave the setting as the match says. It follows from the gravity, which every step
        // notes, and bodies code put to sleep this tick still go last (put_to_sleep).
        b2World_EnableSleeping(w->id, !sleeping);
        b2World_EnableSleeping(w->id, sleeping);
    }
    b2World_SetMixing(w->id, mixing);
    slept = put_to_sleep(w);
    send_targets(w, aimed, dt, substeps);
    // ...and what's far from this client's player is held where it is, in its predicted ticks: a world
    // that holds bodies is another state than the one that doesn't, which the stamp says
    if (far > 0 && !b2World_IsHolding(w->id)) {
        note('f', far_bodies, (size_t)far * sizeof *far_bodies);
        const int awake = b2World_GetAwakeBodyCount(w->id);
        b2World_HoldBodies(w->id, far_bodies, far);
        ever_held = true;
        holds++;
        held += awake - b2World_GetAwakeBodyCount(w->id);
    }
    keep_starts(w);
    shared = w->workers > 1 && b2World_GetAwakeBodyCount(w->id) >= share_from;
    shared_steps += shared;
    const uint64_t began = measuring ? purr_time_now_ns() : 0;
    if (damp_first) b2World_DampFirst(w->id);
    if (spin_limit >= 0) b2World_LimitSpin(w->id, spin_limit);
    if (fastest > 0) b2World_SetMaximumLinearSpeed(w->id, fastest);
    move_belts(w, laid);
    b2World_Step(w->id, dt, substeps);
    ignored_count = 0; // The pairs were this step's (ignored.inc)
    layer_rows_on = false; // ...and so was the layer matrix (layers.inc)
    shared = false;
    if (measuring) step_ns += purr_time_now_ns() - began;
    find_lost(w);
    note_left(w);
    land_targets(w, aimed);

    const uint64_t stamp = purr_hash_end(w->chain);
    w->stamp = stamp ? (int64_t)stamp : 1; // 0 is a match nothing stepped
    w->chain = (uint64_t)w->stamp;
    return w->stamp;
}

// Where each section of the image goes: where it went before, so that what
// didn't change is the same bytes at the same place, while that's past the
// end of the section before it and not by more than a quarter of that one.
// Else it goes an eighth of that one past its end: room for it to grow and to
// shrink without anything moving, and never much of the image spent on room.
// The image's size, and whether any section moved.
static int place(world *w, const int *sizes, bool *moved)
{
    int end = b2GetSnapshotHead();
    *moved = false;
    for (int i = 0; i < B2_SNAPSHOT_SECTIONS; i++) {
        const int before = i ? sizes[i - 1] : 0;
        if (w->bases[i] < end || w->bases[i] > end + before / 4 + 256) {
            w->bases[i] = i ? end + before / 8 + 64 : end;
            *moved = true;
        }
        end = w->bases[i] + sizes[i];
    }
    return end;
}

enum { BLOCK = 16384 }; // What a measured run counts the image's changes by

// Which part of an image a byte is in, for what a failed check says: Box2D's
// sections, in its order (snapshot.c).
static const char *const sections[B2_SNAPSHOT_SECTIONS] = {
    "settings and ids", "static and disabled sets", "awake set", "sleeping sets", "bodies",      "shapes",
    "fat bounds",       "contacts",                 "joints",    "chains",        "sensors",     "islands",
    "static tree",      "kinematic tree",           "dynamic tree", "pairs",      "graph",
};

// A copy of the image a match's list is about to hold, which measuring and
// checking go by.
static void remember(world *w, const uint8_t *image, const int size)
{
    w->before = purr_realloc(w->before, (size_t)w->before_size, (size_t)size);
    memcpy(w->before, image, (size_t)size);
    w->before_size = size;
    w->before_good = true;
}

// The parts Box2D says changed, over the copy of the last image: what the
// match's list becomes. While measuring, the image's blocks that a part made
// otherwise are counted.
static void remember_parts(world *w, const b2SnapshotPart *parts, const int count, const int size)
{
    w->before = purr_realloc(w->before, (size_t)w->before_size, (size_t)size);
    if (size > w->before_size) memset(w->before + w->before_size, 0, (size_t)(size - w->before_size)); // As a list grows
    const int blocks = (size + BLOCK - 1) / BLOCK;
    uint8_t *changed = measuring ? purr_alloc_zeroed((size_t)blocks, 1) : NULL;
    if (changed) {
        for (int at = w->before_size / BLOCK; at < blocks; at++) changed[at] = at * BLOCK + BLOCK > w->before_size;
    }
    for (int i = 0; i < count; i++) {
        const b2SnapshotPart *part = &parts[i];
        if (part->offset < 0 || part->offset + part->size > size) {
            fprintf(stderr, "Box2D gave a part of its image that's outside it: %d bytes at %d of %d\n", part->size, part->offset, size);
            abort();
        }
        for (int at = part->offset; changed && at < part->offset + part->size;) {
            const int end = (at / BLOCK + 1) * BLOCK < part->offset + part->size ? (at / BLOCK + 1) * BLOCK : part->offset + part->size;
            if (memcmp(w->before + at, part->bytes + (at - part->offset), (size_t)(end - at)) != 0) changed[at / BLOCK] = 1;
            at = end;
        }
        memcpy(w->before + part->offset, part->bytes, (size_t)part->size);
    }
    for (int at = 0; changed && at < blocks; at++) blocks_changed += changed[at];
    if (changed) blocks_in_all += (uint64_t)blocks;
    free(changed);
    w->before_size = size;
}

// The image written whole, against the one its parts made: the same bytes, or
// the program ends, saying where the first one that isn't is.
static void check(world *w, const int size)
{
    w->whole = purr_realloc(w->whole, (size_t)w->whole_size, (size_t)size);
    w->whole_size = size;
    int sizes[B2_SNAPSHOT_SECTIONS];
    const int whole = b2World_CheckSnapshotAt(w->id, w->whole, size, w->bases, sizes);
    if (whole == size && memcmp(w->whole, w->before, (size_t)size) == 0) return;
    if (whole != size) {
        fprintf(stderr, "Box2D's image in parts is %d bytes, and its image written whole %d\n", size, whole);
        abort();
    }
    int first = 0;
    int apart = 0;
    for (int at = size - 1; at >= 0; at--) {
        if (w->whole[at] == w->before[at]) continue;
        first = at;
        apart++;
    }
    int section = -1;
    for (int i = 0; i < B2_SNAPSHOT_SECTIONS; i++) {
        if (w->bases[i] <= first) section = i;
    }
    const int in = section < 0 ? first : first - w->bases[section];
    fprintf(stderr, "Box2D's image in parts isn't its image written whole: %d bytes apart, the first at %d, which is byte %d of %s", apart,
            first, in, section < 0 ? "its header" : sections[section]);
    // The sections of things that each take the same room start with how many there are
    int32_t count = 0;
    if (section >= 0) memcpy(&count, w->whole + w->bases[section], sizeof count);
    const int record = section < 0 ? 0 : b2GetSnapshotRecordSize(section);
    if (record && in >= 4 && in < 4 + count * record) fprintf(stderr, ": byte %d of number %d", (in - 4) % record, (in - 4) / record);
    fprintf(stderr, " (%d of them). Written whole it's %02x, and in parts %02x\n", (int)count, w->whole[first], w->before[first]);
    abort();
}

// The world's state into the match's list, and how many bytes that is.
//
// Where Box2D can say what changed of its last image, which the list holds,
// the list keeps the rest: only what changed is written, and nothing is
// compared but that (b2World_GetSnapshotParts, purr_list_out_keep). The image
// is, byte for byte, the one written whole.
//
// Otherwise Box2D writes all of it into room for a little more than the last
// one took, and the list is then exactly it; a second time when it's more
// than that, or when a section has to move.
int32_t b2t_image(purr_list_out *out)
{
    world *w = active;
    int sizes[B2_SNAPSHOT_SECTIONS] = {0};
    const uint64_t began = measuring ? purr_time_now_ns() : 0;
    const bool remembers = measuring || checking;
    // The copy a measured or checked run goes by has to be the last image
    if (w->image_size > 0 && (!remembers || w->before_good)) {
        const b2SnapshotPart *parts;
        int count;
        const int size = b2World_GetSnapshotParts(w->id, w->bases, sizes, &parts, &count);
        bool moved = false;
        if (size != 0) place(w, sizes, &moved); // A section outgrew its place, or left too much of it: all of it again
        if (size > 0 && !moved) {
            purr_list_out_keep(out, (uint32_t)size);
            for (int i = 0; i < count; i++) purr_list_out_part(out, (uint32_t)parts[i].offset, parts[i].bytes, (uint32_t)parts[i].size);
            w->image_size = size;
            images_in_parts++;
            const uint64_t counting = measuring ? purr_time_now_ns() : 0;
            if (measuring) image_ns += counting - began;
            if (remembers) remember_parts(w, parts, count, size);
            if (checking) check(w, size);
            if (measuring) counting_ns += purr_time_now_ns() - counting;
            return size;
        }
    }

    int room = w->image_size ? w->image_size + w->image_size / 16 + 4096 : 0;
    uint8_t *image = room ? purr_list_out_room(out, (uint32_t)room) : NULL;
    int size = b2World_GetSnapshotAt(w->id, image, room, w->bases, sizes);
    bool moved;
    const int after = place(w, sizes, &moved);
    if (moved || size > room) { // A section outgrew its place or left too much of it, or the image its room
        if (moved) size = after;
        if (size > room) {
            room = size;
            image = purr_list_out_room(out, (uint32_t)room);
        }
        size = b2World_GetSnapshotAt(w->id, image, room, w->bases, sizes);
    }
    purr_list_out_count(out, (uint32_t)size);
    w->image_size = size;
    images_whole++;
    if (measuring) {
        const uint64_t counting = purr_time_now_ns();
        image_ns += counting - began;
        for (int at = 0; at < size; at += BLOCK) {
            const int n = size - at < BLOCK ? size - at : BLOCK;
            blocks_changed += at + n > w->before_size || memcmp(w->before + at, image + at, (size_t)n) != 0;
            blocks_in_all++;
        }
        remember(w, image, size);
        counting_ns += purr_time_now_ns() - counting;
    } else if (checking) {
        remember(w, image, size);
    }
    return size;
}

// The fields the step leaves a body's place and speeds in, to write: the ones
// code reads and writes, and the package's own, which say where the last step
// left it.
typedef struct body_places {
    float *x;
    float *y;
    float *angle;
    float *vx;
    float *vy;
    float *spin;
    float *step_x;
    float *step_y;
    float *step_angle;
    float *step_vx;
    float *step_vy;
    float *step_spin;
} body_places;

static body_places places_of(purr_rows *rows)
{
    return (body_places){
        .x = purr_rows_floats_mut(rows, 0, offsetof(body, position.x)),
        .y = purr_rows_floats_mut(rows, 0, offsetof(body, position.y)),
        .angle = purr_rows_floats_mut(rows, 0, offsetof(body, angle)),
        .vx = purr_rows_floats_mut(rows, 0, offsetof(body, velocity.x)),
        .vy = purr_rows_floats_mut(rows, 0, offsetof(body, velocity.y)),
        .spin = purr_rows_floats_mut(rows, 0, offsetof(body, spin)),
        .step_x = purr_rows_floats_mut(rows, 0, offsetof(body, step_position.x)),
        .step_y = purr_rows_floats_mut(rows, 0, offsetof(body, step_position.y)),
        .step_angle = purr_rows_floats_mut(rows, 0, offsetof(body, step_angle)),
        .step_vx = purr_rows_floats_mut(rows, 0, offsetof(body, step_velocity.x)),
        .step_vy = purr_rows_floats_mut(rows, 0, offsetof(body, step_velocity.y)),
        .step_spin = purr_rows_floats_mut(rows, 0, offsetof(body, step_spin)),
    };
}

// The system Leave: where the step left each body, into its component, for the
// bodies whose components don't say so already.
//
// A body the step moved is in what the step left (note_left), and is written
// from there. Any other wasn't awake for it: asleep, static, or just fallen
// asleep. Where its component says it's where the last step left it, and
// still, there's nothing to write, and nothing is asked. Otherwise code moved
// it and the step left it there, or it just came to rest: its component gets
// what Box2D has, so that the next tick's Enter finds nothing written.
//
// Whether it's asleep is written the same way, where its component doesn't say
// so already: awake for a body the step moved, asleep for one that fell asleep
// in it. Any other is as its component says, as nothing else puts a body to
// sleep or wakes one without the step moving it, but in a tick whose step put
// bodies to sleep for code (`slept`): Box2D took the bodies that touched them
// along, so each body that was awake and that the step says nothing of is
// asked whether it still is.
//
// The fields are only asked for to write once a body has something to write,
// so a run of bodies at rest leaves every one of them shared with the match's
// snapshots. Runs go to several threads at once: each reads what the step
// left, and writes its own rows.
void b2t_leave(purr_rows *rows, const physics *p)
{
    if (!p->moved) return; // Nothing stepped: every body is where its component says
    if (lost_count > 0) say_lost(rows);
    const uint32_t count = purr_rows_count(rows);
    // A run whose every body is where its component says it was left, with no speed, is kept by what its bodies'
    // fields hold (kept.inc): a body of such a run that the step says nothing of has nothing to be asked or
    // written, which is all that's looked at of it from then on. Not in a tick whose step put bodies to sleep
    // for code, when any body may be asked whether it's still awake
    const uint64_t key = slept ? 0 : content_key(rows, 'L', 0, 0, BODY_BYTES);
    const bool rest = kept_seen(key);
    // ...and where the step left no body whose index lies between such a run's lowest and its highest, or near,
    // no row of it is read: the span is kept with the same number (kept.inc, By span), which is of the ids too
    uint32_t low = 0;
    uint32_t high = 0;
    const bool spanned = rest && span_of(key, &low, &high);
    if (spanned && !said_between(low, high)) {
        __atomic_add_fetch(&spans_left, 1, __ATOMIC_RELAXED);
        return;
    }
    bool all_rest = true;
    body_fields f = fields_of(rows);
    if (rest && !spanned) { // Once for what the rows hold
        low = UINT32_MAX;
        high = 0;
        for (uint32_t i = 0; i < count; i++) {
            if (!purr_rows_has(rows, i)) continue;
            const uint32_t index = (uint32_t)f.id[i];
            if (index < low) low = index;
            if (index > high) high = index;
        }
        span_put(key, low, high);
    }
    body_places to = {0};
    int32_t *flags_to = NULL;
    const float *sleep_now = NULL;
    float *sleep_to = NULL;
    const int32_t *more = NULL; // Whether each is paused, read once a body that's out is to be written
    bool writing = false;
    for (uint32_t i = 0; i < count; i++) {
        const int64_t id = (int64_t)((uint64_t)(uint32_t)f.id[i] | (uint64_t)(uint32_t)f.id_high[i] << 32);
        if (id == 0 || !purr_rows_has(rows, i)) continue;
        const uint32_t index = (uint32_t)f.id[i];
        const left *l = index < left_room && lefts[index].step == stepped && lefts[index].id == id ? &lefts[index] : NULL;
        if (!l && rest) continue;
        if (l) all_rest = false;
        // Whether it's asleep, where that can be other than its component says: a body the step says
        // something of, and any body in a tick whose step put bodies to sleep for code
        const bool looked = l || slept;
        const int32_t flags = looked ? f.flags[i] : 0;
        bool asleep = l ? !l->awake : flags_step_asleep(flags);
        bool placed = true; // Its place and speeds are to be written
        bool sent = false;  // Its speeds are code's, while its entity is off
        float x = 0;
        float y = 0;
        float angle = 0;
        float vx = 0;
        float vy = 0;
        float spin = 0;
        float want_sleep = 0.0f;
        if (l && l->awake) {
            x = l->x;
            y = l->y;
            angle = l->angle;
            vx = l->vx;
            vy = l->vy;
            spin = l->spin;
            want_sleep = l->sleep_time;
        } else {
            const b2BodyId asked = body_of(active, id);
            // Put to sleep by code this tick, with a body it touched
            if (!l && slept && !asleep && type_of(f.type[i]) != b2_staticBody && b2Body_IsValid(asked)) asleep = !b2Body_IsAwake(asked);
            const bool still = f.vx[i] == 0 && f.vy[i] == 0 && f.spin[i] == 0 && f.step_vx[i] == 0 && f.step_vy[i] == 0
                               && f.step_spin[i] == 0;
            const bool there = f.x[i] == f.step_x[i] && f.y[i] == f.step_y[i] && f.angle[i] == f.step_angle[i];
            // A paused body that's out keeps the speeds its component has, which Box2D has none of (off.inc): it's
            // at rest where it's where it was left at the speeds it was left at. So does one whose entity is off, in a
            // world whose bodies keep theirs (Physics.keepsSpeed); in any other it keeps those written this tick, for
            // the next, which it may be on again in
            bool kept = false;
            if (!(still && there) && b2Body_IsValid(asked) && !b2Body_IsEnabled(asked)) {
                if (!more) more = purr_rows_ints(rows, 0, MORE_FLAGS);
                kept = p->keeps_speed || flags_paused(more[i]);
                sent = !kept && (f.vx[i] != f.step_vx[i] || f.vy[i] != f.step_vy[i] || f.spin[i] != f.step_spin[i]);
            }
            const bool same = kept && there && f.vx[i] == f.step_vx[i] && f.vy[i] == f.step_vy[i] && f.spin[i] == f.step_spin[i];
            placed = !(still && there) && !same && b2Body_IsValid(asked);
            if (!(still && there) && !same) all_rest = false;
            if (placed) {
                kept |= sent;
                const b2Pos at = b2Body_GetPosition(asked);
                const b2Vec2 velocity = b2Body_GetLinearVelocity(asked);
                x = (float)at.x;
                y = (float)at.y;
                // A static body is turned as code turned it, which Box2D never changes: its angle is kept as written,
                // where Box2D's angle of the rotation is only near it (turned_other)
                angle = b2Body_GetType(asked) == b2_staticBody ? f.angle[i] : b2Rot_GetAngle(b2Body_GetRotation(asked));
                vx = kept ? f.vx[i] : velocity.x;
                vy = kept ? f.vy[i] : velocity.y;
                spin = kept ? f.spin[i] : b2Body_GetAngularVelocity(asked);
            }
        }
        const int32_t left_as = flags_left(flags, asleep);
        if (looked && left_as != flags) {
            if (!flags_to) { // What's written is what's read from here on
                flags_to = purr_rows_ints_mut(rows, 0, FLAGS);
                f = fields_of(rows);
                more = NULL;
                sleep_now = sleep_to;
            }
            flags_to[i] = left_as;
        }
        if (looked) {
            if (!sleep_now) sleep_now = purr_rows_floats(rows, 0, offsetof(body, step_sleep_time));
            if (sleep_now[i] != want_sleep) {
                if (!sleep_to) {
                    sleep_to = purr_rows_floats_mut(rows, 0, offsetof(body, step_sleep_time));
                    f = fields_of(rows);
                    more = NULL;
                    sleep_now = sleep_to;
                }
                sleep_to[i] = want_sleep;
            }
        }
        if (!placed) continue;
        if (!writing) {
            to = places_of(rows);
            f = fields_of(rows);
            more = NULL;
            sleep_now = sleep_to;
            writing = true;
        }
        to.x[i] = to.step_x[i] = x;
        to.y[i] = to.step_y[i] = y;
        to.angle[i] = to.step_angle[i] = angle;
        to.vx[i] = vx;
        to.vy[i] = vy;
        to.spin[i] = spin;
        to.step_vx[i] = sent ? 0 : vx; // Not what the step left it at: DropPushes tells it by that
        to.step_vy[i] = sent ? 0 : vy;
        to.step_spin[i] = sent ? 0 : spin;
    }
    if (all_rest && !rest) kept_add(key);
}

// ---------------------------------------------------------------------------
// Queries: what's asked of a match's world, which changes nothing of it
//
// A query is of the world a match's Physics names, by its stamp: C's world at
// that stamp, as the match's last step left it, or one made from the match's
// image, which is the same world. So it's asked from anywhere: a system
// wherever it is in a tick, a handler, a view, with the Physics it was handed,
// and from several threads at once, by a system that runs on them. Nothing
// here is noted, as nothing here changes a world.
//
// An answer is the same on every machine because the world is: every body,
// shape and tree a query reads is in the image, which is the same bytes
// everywhere. It also doesn't rest on the order Box2D's trees are gone
// through: the nearest of what a ray or a shape meets is the one with the
// least fraction, and of two as near, the one that's first among Box2D's
// shapes; and what's found in a shape or a sensor is given in the order of
// Box2D's bodies, each once.

// C's world at a match's stamp, for the queries that follow: whether there is
// one. What the last query was told to pass over is forgotten. A meter is what it was in the match's last step
// (`units`): a program that joined the match has stepped nothing yet, and Box2D's tolerances go by it.
static world *world_at(const int64_t stamp)
{
    for (int i = 0; i < WORLDS; i++) {
        world *w = &worlds[i];
        if (!w->made || w->stamp != stamp) continue;
        w->used = ++uses;
        return w;
    }
    return NULL;
}

void b2t_query_filter(int64_t category, int64_t mask, bool one_way, bool pieces);

bool b2t_seek(const int64_t stamp, const float units)
{
    purr_ticks_settle(); // A view's question, while a tick beside the frame steps a world: once it has
    b2t_query_filter(1, -1, false, false);
    static PURR_THREAD_LOCAL bool counted;
    if (!counted) {
        counted = true;
        atomic_fetch_add(&asking_threads, 1);
    }
    hidden_bodies.count = 0;
    hidden_shapes.count = 0;
    find_begin();
    b2t_length_units(units);
    asked = world_at(stamp);
    find_end();
    return asked != NULL;
}

// For tests: how many threads have asked something, ever.
int32_t b2t_asking_threads(void)
{
    return atomic_load(&asking_threads);
}

// ...and where there's none, one made from the match's image. It's one of
// C's worlds like any other from here on: the tick that comes to this stamp
// next finds it.
void b2t_recall(const uint8_t *image, const int32_t size, const int64_t stamp)
{
    purr_ticks_settle();
    find_begin();
    asked = world_at(stamp); // Another thread may have made it since this one looked
    if (!asked) asked = restore(image, size, stamp);
    find_end();
}

// The bodies and the parts' shapes whose entities were destroyed since the
// match's last step: they're in C's world until its next one, and no query
// meets them.
void b2t_hide(const int64_t *bodies, const int32_t body_count, const int64_t *shapes, const int32_t shape_count)
{
    for (int32_t i = 0; i < body_count; i++) handles_add(&hidden_bodies, bodies[i]);
    for (int32_t i = 0; i < shape_count; i++) handles_add(&hidden_shapes, shapes[i]);
}

// A point where a body's shape touches another body's, as the last step left
// it (b2t_contacts): box2d.purr's Contacted.
typedef struct contacted {
    int64_t other;       // The other body
    int64_t shape;       // The asked body's shape...
    int64_t other_shape; // ...and the other's
    purr_float2 point;   // In the world
    purr_float2 normal;  // From the other towards the asked body: the way the asked one was pushed
    float separation;    // Negative where they overlap
    float impulse;       // How hard the step pushed the two apart there, over all its substeps
} contacted;

static bool hidden(int64_t body, int64_t shape);

static int by_shapes(const void *a, const void *b)
{
    const int64_t *x = a, *y = b; // The other's shape, then the asked one's: no two contacts have both alike
    if (x[0] != y[0]) return x[0] < y[0] ? -1 : 1;
    return x[1] < y[1] ? -1 : x[1] > y[1];
}

// Where Box2D centers a body's weight, in its own frame, in the world asked
// (b2t_seek), as the last step left it (box2d.purr, Physics.LocalCenterOf):
// what its shapes' densities and areas make it, and a kinematic or static
// body's place. `freed`: code has it as one forces move, so its shapes' where
// Box2D doesn't have it so yet. The place where there's no such body, or its
// entity was destroyed since the step (b2t_hide).
purr_float2 b2t_body_center(const int64_t body, const bool freed)
{
    const purr_float2 place = {0, 0};
    if (!asked || body == 0 || hidden(body, 0)) return place;
    const b2BodyId id = body_of(asked, body);
    if (!b2Body_IsValid(id)) return place;
    bool solid;
    const b2Vec2 center = freed && b2Body_GetType(id) != b2_dynamicBody ? shapes_weight(id, &solid).center : b2Body_GetLocalCenter(id);
    return b2IsValidVec2(center) ? (purr_float2){center.x, center.y} : place;
}

// Where a body touches others in the world asked (b2t_seek), as the last step
// left them: each point of each of its contacts that touch, with the other
// body and the two shapes. Box2D keeps its contacts in its image (with what
// the next step warms from), so a world made from it says the same. Contacts
// come in the order of the other's shape's handle, then the body's own, and
// each one's points in Box2D's order. A body whose entity was destroyed since
// the step, or a shape of a part that was (b2t_hide), touches nothing. Asking
// changes nothing of the world, and costs nothing until it's asked.
void b2t_contacts(purr_list_out *out, const int64_t body)
{
    purr_list_out_count(out, 0);
    if (!asked || body == 0 || hidden(body, 0)) return;
    const b2BodyId id = body_of(asked, body);
    if (!b2Body_IsValid(id)) return;
    const int most = b2Body_GetContactCapacity(id);
    if (most == 0) return;
    b2ContactData *data = purr_alloc((size_t)most * sizeof *data);
    const int count = b2Body_GetContactData(id, data, most);
    // Each contact by its shapes, the other's first: [other shape, own shape, index]
    int64_t *order = purr_alloc((size_t)(count > 0 ? count : 1) * 3 * sizeof *order);
    int32_t kept = 0, points = 0;
    for (int i = 0; i < count; i++) {
        const bool mine = B2_ID_EQUALS(b2Shape_GetBody(data[i].shapeIdA), id);
        const b2ShapeId own = mine ? data[i].shapeIdA : data[i].shapeIdB, theirs = mine ? data[i].shapeIdB : data[i].shapeIdA;
        if (hidden(0, shape_handle(own)) || hidden(body_handle(b2Shape_GetBody(theirs)), shape_handle(theirs))) continue;
        order[kept * 3] = shape_handle(theirs);
        order[kept * 3 + 1] = shape_handle(own);
        order[kept * 3 + 2] = i;
        kept++;
        points += data[i].manifold.pointCount;
    }
    if (kept > 1) qsort(order, (size_t)kept, 3 * sizeof *order, by_shapes);
    contacted *room = points > 0 ? purr_list_out_room(out, (uint32_t)points) : NULL;
    if (points > 0 && !room) purr_out_of_memory();
    int32_t n = 0;
    for (int32_t k = 0; k < kept; k++) {
        const b2ContactData *c = &data[order[k * 3 + 2]];
        const bool mine = B2_ID_EQUALS(b2Shape_GetBody(c->shapeIdA), id);
        const b2BodyId other = b2Shape_GetBody(mine ? c->shapeIdB : c->shapeIdA);
        // Box2D's points are where they are on each body's shape, from its center of mass: the point is half way
        // between the two, where the separation is measured (at rest, on the floor's top). Its normal goes from A to B
        const b2Vec2 center_a = b2ToVec2(b2Body_GetWorldCenter(b2Shape_GetBody(c->shapeIdA)));
        const b2Vec2 center_b = b2ToVec2(b2Body_GetWorldCenter(b2Shape_GetBody(c->shapeIdB)));
        const b2Vec2 normal = mine ? b2Neg(c->manifold.normal) : c->manifold.normal;
        for (int p = 0; p < c->manifold.pointCount; p++) {
            const b2ManifoldPoint *point = &c->manifold.points[p];
            contacted *to = &room[n++];
            memset(to, 0, sizeof *to); // Output list padding is match state too
            to->other = body_handle(other);
            to->shape = order[k * 3 + 1];
            to->other_shape = order[k * 3];
            const b2Vec2 at = b2MulSV(0.5f, b2Add(b2Add(center_a, point->anchorA), b2Add(center_b, point->anchorB)));
            to->point = (purr_float2){at.x, at.y};
            to->normal = (purr_float2){normal.x, normal.y};
            to->separation = point->separation;
            to->impulse = point->totalNormalImpulse;
        }
    }
    purr_list_out_count(out, (uint32_t)n);
    free(order);
    free(data);
}

// What touches a collider's shapes or a body's, as C gives it (b2t_touches_of; box2d.purr, Physics.Touches)
typedef struct touched {
    int64_t other;       // The other's body
    int64_t shape;       // Which of the shapes asked about...
    int64_t other_shape; // ...and which of the other's
    int64_t layers;      // The other's category bits
    bool sensor;         // One of the two is a sensor, the other in it
    uint8_t padding[7];
} touched;

static PURR_THREAD_LOCAL struct {
    touched *items;
    int32_t count, room;
} touches;

static void touch_add(const b2ShapeId own, const b2ShapeId other, const bool sensor)
{
    if (!b2Shape_IsValid(other)) return; // It went since
    const int64_t body = body_handle(b2Shape_GetBody(other)), handle = shape_handle(other);
    if (hidden(body, handle)) return;
    if (touches.count == touches.room) {
        const int32_t room = touches.room > 0 ? touches.room * 2 : 16;
        touches.items = purr_realloc(touches.items, (size_t)touches.room * sizeof *touches.items, (size_t)room * sizeof *touches.items);
        touches.room = room;
    }
    touched *to = &touches.items[touches.count++];
    memset(to, 0, sizeof *to); // Output list padding is match state too
    to->other = body;
    to->shape = shape_handle(own);
    to->other_shape = handle;
    to->layers = (int64_t)b2Shape_GetFilter(other).categoryBits;
    to->sensor = sensor;
}

// The sensor a shape near a solid one is: whether the solid one is among what it has in it
static bool touch_sensor_near(const b2ShapeId candidate, void *context)
{
    static PURR_THREAD_LOCAL b2ShapeId *visitors;
    static PURR_THREAD_LOCAL int room;
    const b2ShapeId *own = context;
    if (B2_ID_EQUALS(candidate, *own) || !b2Shape_IsSensor(candidate)) return true;
    const int count = b2Shape_GetSensorCapacity(candidate);
    if (count == 0) return true;
    if (count > room) {
        visitors = purr_realloc(visitors, (size_t)room * sizeof *visitors, (size_t)count * sizeof *visitors);
        room = count;
    }
    const int there = b2Shape_GetSensorData(candidate, visitors, count);
    for (int i = 0; i < there; i++) {
        if (B2_ID_EQUALS(visitors[i], *own)) {
            touch_add(*own, candidate, true);
            break;
        }
    }
    return true;
}

// What touches one shape: a sensor, what it has in it; a solid one, what it has contacts with points with, and the
// sensors it's in, which are near it (Box2D keeps a sensor's visitors, not a visitor's sensors: those whose box meets
// its own are asked)
static void touches_of(const b2ShapeId own)
{
    if (b2Shape_IsSensor(own)) {
        const int count = b2Shape_GetSensorCapacity(own);
        if (count == 0) return;
        b2ShapeId *visitors = purr_alloc((size_t)count * sizeof *visitors);
        const int there = b2Shape_GetSensorData(own, visitors, count);
        for (int i = 0; i < there; i++) touch_add(own, visitors[i], true);
        free(visitors);
        return;
    }
    const int most = b2Shape_GetContactCapacity(own);
    if (most > 0) {
        b2ContactData *data = purr_alloc((size_t)most * sizeof *data);
        const int count = b2Shape_GetContactData(own, data, most);
        for (int i = 0; i < count; i++) {
            if (data[i].manifold.pointCount == 0) continue;
            touch_add(own, B2_ID_EQUALS(data[i].shapeIdA, own) ? data[i].shapeIdB : data[i].shapeIdA, false);
        }
        free(data);
    }
    const b2QueryFilter every = {UINT64_MAX, UINT64_MAX};
    b2ShapeId asking = own;
    b2World_OverlapAABB(asked->id, b2ToPos(b2Vec2_zero), b2Shape_GetAABB(own), every, touch_sensor_near, &asking);
}

static int by_touch(const void *a, const void *b)
{
    const touched *x = a, *y = b; // The other's shape, then the asked one's
    if (x->other_shape != y->other_shape) return x->other_shape < y->other_shape ? -1 : 1;
    return x->shape < y->shape ? -1 : x->shape > y->shape;
}

// What was found, by the other shape's handle: each other shape once, and each chain by the first of its segments
static void touches_give(purr_list_out *out)
{
    if (touches.count == 0) return;
    qsort(touches.items, (size_t)touches.count, sizeof *touches.items, by_touch);
    int32_t kept = 0;
    for (int32_t i = 0; i < touches.count; i++) {
        const touched *one = &touches.items[i];
        const int64_t chain = chain_handle(shape_of(asked, one->other_shape));
        bool told = kept > 0 && touches.items[kept - 1].other_shape == one->other_shape;
        for (int32_t k = 0; chain && k < kept && !told; k++) told = chain_handle(shape_of(asked, touches.items[k].other_shape)) == chain;
        if (!told) touches.items[kept++] = *one;
    }
    touched *room = purr_list_out_room(out, (uint32_t)kept);
    if (!room) purr_out_of_memory();
    memcpy(room, touches.items, (size_t)kept * sizeof *room);
    purr_list_out_count(out, (uint32_t)kept);
}

// What touches the shapes given (a collider's), or a body's every shape where `body` names one, in the world asked
// (b2t_seek), as the last step left it: each other shape one of them has a contact with points with, has in it (a
// sensor), or is in (another's sensor), once, by the other shape's handle (with the first of the asked shapes that
// touches it), and a chain once. Box2D keeps a body's own shapes apart, and the package's sensors never have another sensor in them. A
// body or a shape whose entity was destroyed since the step (b2t_hide) touches nothing and is touched by nothing.
// Asking changes nothing of the world.
void b2t_touches_of(purr_list_out *out, const int64_t body, const int64_t *given, const int32_t count)
{
    purr_list_out_count(out, 0);
    touches.count = 0;
    if (!asked) return;
    if (body != 0) {
        if (hidden(body, 0)) return;
        const b2BodyId id = body_of(asked, body);
        if (!b2Body_IsValid(id)) return;
        const int most = b2Body_GetShapeCount(id);
        if (most == 0) return;
        b2ShapeId *shapes = purr_alloc((size_t)most * sizeof *shapes);
        const int got = b2Body_GetShapes(id, shapes, most);
        for (int i = 0; i < got; i++)
            if (!hidden(0, shape_handle(shapes[i]))) touches_of(shapes[i]);
        free(shapes);
    } else {
        for (int32_t i = 0; i < count; i++) {
            if (given[i] == 0 || hidden(0, given[i])) continue;
            const b2ShapeId shape = shape_of(asked, given[i]);
            if (b2Shape_IsValid(shape)) touches_of(shape);
        }
    }
    touches_give(out);
}

// ---------------------------------------------------------------------------
// A point in a collider or a body, the point of one nearest another, and how
// far two are (box2d.purr: Physics.Contains, ClosestPoint and Distance; Unity's
// 2D OverlapPoint, ClosestPoint and Distance of a Collider2D and a Rigidbody2D),
// of the world asked, as the last step left it. Nothing is kept.

// The shapes asked of: a body's own and its parts', or the ones given (an
// entity's own); those that went this tick (b2t_hide) are left out.
typedef struct shape_set {
    b2ShapeId *items;
    int32_t count, room;
} shape_set;

static PURR_THREAD_LOCAL shape_set first_shapes, second_shapes;

static bool real(float value);
static bool real2(purr_float2 value);

static int by_shape_handle(const void *a, const void *b)
{
    const int64_t x = shape_handle(*(const b2ShapeId *)a), y = shape_handle(*(const b2ShapeId *)b);
    return (x > y) - (x < y);
}

// ...in the order of their handles, the same on every machine and in a world
// made again from the image, whatever order Box2D keeps a body's shapes in
static void shapes_asked(shape_set *set, const int64_t body, const int64_t *given, const int32_t count)
{
    set->count = 0;
    if (!asked) return;
    const b2BodyId id = body_of(asked, body);
    if (body != 0 && (hidden(body, 0) || !b2Body_IsValid(id))) return;
    const int32_t most = body != 0 ? b2Body_GetShapeCount(id) : count;
    if (most > set->room) {
        set->items = purr_realloc(set->items, (size_t)set->room * sizeof *set->items, (size_t)most * sizeof *set->items);
        set->room = most;
    }
    if (body != 0) {
        const int got = b2Body_GetShapes(id, set->items, most);
        for (int i = 0; i < got; i++)
            if (!hidden(0, shape_handle(set->items[i]))) set->items[set->count++] = set->items[i];
    } else {
        for (int32_t i = 0; i < count; i++) {
            if (given[i] == 0 || hidden(0, given[i])) continue;
            const b2ShapeId shape = shape_of(asked, given[i]);
            if (b2Shape_IsValid(shape)) set->items[set->count++] = shape;
        }
    }
    if (set->count > 1) qsort(set->items, (size_t)set->count, sizeof *set->items, by_shape_handle);
}

// The same, without the disabled shapes. A disabled shape (its `off` is true) stays
// on its body, with a filter that meets nothing (fixture_def). Unity skips a
// disabled collider in these questions too.
static void enabled_shapes(shape_set *set, const int64_t body, const int64_t *given, const int32_t count)
{
    shapes_asked(set, body, given, count);
    int32_t kept = 0;
    for (int32_t i = 0; i < set->count; i++) {
        const b2Filter filter = b2Shape_GetFilter(set->items[i]);
        if (filter.categoryBits == 0 && filter.maskBits == 0 && filter.groupIndex <= 0) continue;
        set->items[kept++] = set->items[i];
    }
    set->count = kept;
}

// Whether a point is in any of the shapes, or on an edge: Box2D's own test of
// each, with no skin (as Unity's 2D OverlapPoint has none).
bool b2t_point_in(const int64_t body, const int64_t *given, const int32_t count, const purr_float2 point)
{
    if (!real2(point)) return false;
    enabled_shapes(&first_shapes, body, given, count);
    const b2Pos at = b2ToPos((b2Vec2){point.x, point.y});
    for (int32_t i = 0; i < first_shapes.count; i++)
        if (b2Shape_TestPoint(first_shapes.items[i], at)) return true;
    return false;
}

// A shape as Box2D's distance and its collisions see it, in the world:
// polygons, capsules and circles. A segment is a capsule as thick as the skin;
// a polygon's radius grows by it. Unity's 2D gives its polygons and edges a
// skin of its Default Contact Offset, and its circles and capsules none.
typedef struct worldly {
    int kind; // 0 a circle, 1 a capsule (or a segment), 2 a polygon; -1 none
    b2Circle circle;
    b2Capsule capsule;
    b2Polygon polygon;
    b2Transform pose;
} worldly;

static worldly worldly_of(const b2ShapeId shape, const float skin)
{
    worldly w = {.kind = -1};
    w.pose = b2Body_GetTransform(b2Shape_GetBody(shape));
    switch (b2Shape_GetType(shape)) {
    case b2_circleShape:
        w.kind = 0;
        w.circle = b2Shape_GetCircle(shape);
        break;
    case b2_capsuleShape:
        w.kind = 1;
        w.capsule = b2Shape_GetCapsule(shape);
        break;
    case b2_segmentShape: {
        const b2Segment segment = b2Shape_GetSegment(shape);
        w.kind = 1;
        w.capsule = (b2Capsule){segment.point1, segment.point2, skin};
        break;
    }
    case b2_chainSegmentShape: {
        const b2ChainSegment chain = b2Shape_GetChainSegment(shape);
        w.kind = 1;
        w.capsule = (b2Capsule){chain.segment.point1, chain.segment.point2, skin};
        break;
    }
    case b2_polygonShape:
        w.kind = 2;
        w.polygon = b2Shape_GetPolygon(shape);
        w.polygon.radius += skin;
        break;
    default:
        break;
    }
    return w;
}

// Its points and radius, for Box2D's distance, in the world
static b2ShapeProxy proxy_of(const worldly *w)
{
    b2Vec2 points[B2_MAX_POLYGON_VERTICES];
    switch (w->kind) {
    case 0:
        points[0] = b2TransformPoint(w->pose, w->circle.center);
        return b2MakeProxy(points, 1, w->circle.radius);
    case 1:
        points[0] = b2TransformPoint(w->pose, w->capsule.center1);
        points[1] = b2TransformPoint(w->pose, w->capsule.center2);
        return b2MakeProxy(points, 2, w->capsule.radius);
    case 2:
        for (int i = 0; i < w->polygon.count; i++) points[i] = b2TransformPoint(w->pose, w->polygon.vertices[i]);
        return b2MakeProxy(points, w->polygon.count, w->polygon.radius);
    default:
        return (b2ShapeProxy){0};
    }
}

// How far two shapes in the world are, with their radii: zero where they overlap
static b2DistanceOutput gap(const b2ShapeProxy *a, const b2ShapeProxy *b)
{
    b2DistanceInput input = {0};
    input.proxyA = *a;
    input.proxyB = *b;
    input.transform = b2Transform_identity;
    input.useRadii = true;
    b2SimplexCache cache = {0};
    return b2ShapeDistance(&input, &cache, NULL, 0);
}

// The point of the shapes nearest a point: the point itself where it's in one
// (with the skin), or the nearest on their outlines; of two as near, the one
// first by its shape's handle. The point itself where there's no shape.
purr_float2 b2t_nearest_to(const int64_t body, const int64_t *given, const int32_t count, const purr_float2 point, const float skin)
{
    if (!real2(point)) return point;
    enabled_shapes(&first_shapes, body, given, count);
    const b2Vec2 at = {point.x, point.y};
    const b2ShapeProxy target = b2MakeProxy(&at, 1, 0.0f);
    purr_float2 nearest = point;
    float best = 0.0f;
    bool any = false;
    for (int32_t i = 0; i < first_shapes.count; i++) {
        const worldly w = worldly_of(first_shapes.items[i], skin);
        if (w.kind < 0) continue;
        const b2ShapeProxy shape = proxy_of(&w);
        const b2DistanceOutput found = gap(&shape, &target);
        if (!(found.distance > 0.0f)) return point;
        if (!any || found.distance < best) {
            any = true;
            best = found.distance;
            nearest = (purr_float2){found.pointA.x, found.pointA.y};
        }
    }
    return nearest;
}

// One of the shapes asked of, overlapping others: what it is as distance sees it, with the skin, and the skin
typedef struct overlapping {
    b2ShapeId own;
    b2BodyId body;
    b2ShapeProxy proxy;
    float skin;
} overlapping;

// A shape the asked one's box meets: kept where the two, each with its skin, are no farther apart than Box2D's
// overlaps count (a tenth of its linear slop), and it is no shape of the asked one's body
static bool overlap_add(const b2ShapeId other, void *context)
{
    const overlapping *asking = context;
    if (B2_ID_EQUALS(b2Shape_GetBody(other), asking->body)) return true;
    const worldly w = worldly_of(other, asking->skin);
    if (w.kind < 0) return true;
    const b2ShapeProxy theirs = proxy_of(&w);
    if (gap(&asking->proxy, &theirs).distance > 0.1f * B2_LINEAR_SLOP) return true;
    touch_add(asking->own, other, b2Shape_IsSensor(other));
    return true;
}

// What overlaps the shapes given (a collider's), or a body's every shape where `body` names one, in the world asked
// (b2t_seek), as the last step left it: each other shape one of them is in, has in it or touches, sensors too
// (`sensor` says the other is one), but none of the asked one's own body, once, by the other shape's handle (with the
// first of the asked shapes that meets it). A polygon's and a segment's outline count `skin` out, on both sides,
// a circle's and a capsule's none: Unity's Collider2D.Overlap and Rigidbody2D.Overlap, which give each polygon and
// edge its Default Contact Offset. A shape whose entity was destroyed since the step (b2t_hide) overlaps nothing.
// Asking changes nothing of the world.
void b2t_overlaps_of(purr_list_out *out, const int64_t body, const int64_t *given, const int32_t count, const float skin)
{
    purr_list_out_count(out, 0);
    touches.count = 0;
    if (!real(skin) || skin < 0.0f) return;
    enabled_shapes(&first_shapes, body, given, count);
    const b2QueryFilter every = {UINT64_MAX, UINT64_MAX};
    for (int32_t i = 0; i < first_shapes.count; i++) {
        const worldly w = worldly_of(first_shapes.items[i], skin);
        if (w.kind < 0) continue;
        overlapping asking = {first_shapes.items[i], b2Shape_GetBody(first_shapes.items[i]), proxy_of(&w), skin};
        b2ShapeProxy reach = asking.proxy; // As far as another's skin, too: overlap_add then measures each exactly
        reach.radius += skin;
        b2World_OverlapShape(asked->id, b2ToPos(b2Vec2_zero), &reach, every, overlap_add, &asking);
    }
    touches_give(out);
}

// How far two colliders are, as Unity's ColliderDistance2D has it
// (box2d.purr: Separation): `distance` between their nearest points, less than
// nothing by how deep they overlap; `point_a` on the first and `point_b` on the
// second; `normal` the way from point_b to point_a.
typedef struct separation {
    purr_float2 point_a, point_b, normal;
    float distance;
    bool overlapped, valid;
    uint8_t padding[2];
} separation;
_Static_assert(sizeof(separation) == 32, "Separation, as box2d.purr has it");

static float radius_of(const worldly *w)
{
    return w->kind == 0 ? w->circle.radius : w->kind == 1 ? w->capsule.radius : w->polygon.radius;
}

// How near a circle's center is to the middle of a round shape for the way between the two to be rounding, not a way out
#define MIDDLE_SLOP (0.1f * B2_LINEAR_SLOP)

// The shortest way out of the middle of a round shape: across its length, to the side `near` has. Without a length it's
// `near`, or along x where that's no way
static b2Vec2 way_across(const worldly *w, const b2Vec2 near)
{
    const b2Vec2 length = w->kind == 1 ? b2Sub(w->capsule.center2, w->capsule.center1) : b2Vec2_zero;
    if (length.x == 0.0f && length.y == 0.0f) return near.x == 0.0f && near.y == 0.0f ? (b2Vec2){1.0f, 0.0f} : near;
    const b2Vec2 across = b2RotateVector(w->pose.q, b2Normalize(b2LeftPerp(length)));
    return b2Dot(across, near) < 0.0f ? b2Neg(across) : across;
}

// Two shapes that overlap: how deep, from Box2D's contact of the two (its
// manifold, in the frame of the shape of the higher kind), at its deepest
// point. Each surface is half the depth from the manifold's point, along its
// normal. False where Box2D finds no point.
static bool overlap_of(const worldly *a, const worldly *b, separation *s)
{
    const bool swapped = a->kind < b->kind;
    const worldly *p = swapped ? b : a, *q = swapped ? a : b;
    const b2Transform pose = b2InvMulTransforms(p->pose, q->pose);
    b2LocalManifold m = {0};
    switch (p->kind * 3 + q->kind) {
    case 0: m = b2CollideCircles(&p->circle, &q->circle, pose); break;
    case 3: m = b2CollideCapsuleAndCircle(&p->capsule, &q->circle, pose); break;
    case 4: m = b2CollideCapsules(&p->capsule, &q->capsule, pose); break;
    case 6: m = b2CollidePolygonAndCircle(&p->polygon, &q->circle, pose); break;
    case 7: m = b2CollidePolygonAndCapsule(&p->polygon, &q->capsule, pose); break;
    case 8: m = b2CollidePolygons(&p->polygon, &q->polygon, pose); break;
    default: return false;
    }
    if (m.pointCount == 0) return false;
    // Two faces as deep as each other (within Box2D's slop) meet at the middle of where they're over each other, as
    // Unity's 2D has them; otherwise the deepest point
    b2Vec2 point = m.points[0].point;
    float depth = m.points[0].separation;
    if (m.pointCount > 1) {
        const b2LocalManifoldPoint *other = &m.points[1];
        if (b2AbsFloat(other->separation - depth) <= B2_LINEAR_SLOP) {
            point = b2Lerp(point, other->point, 0.5f);
            depth = b2MinFloat(depth, other->separation);
        } else if (other->separation < depth) {
            point = other->point;
            depth = other->separation;
        }
    }
    b2Vec2 mid = b2TransformPoint(p->pose, point);
    b2Vec2 along = b2RotateVector(p->pose.q, m.normal); // From p's surface towards q's
    if (p->kind <= 1 && q->kind == 0 && depth + radius_of(p) + radius_of(q) <= MIDDLE_SLOP) { // A circle about p's middle
        along = way_across(p, along);
        mid = b2MulAdd(b2TransformPoint(q->pose, q->circle.center), 0.5f * (radius_of(p) - radius_of(q)), along);
    }
    const float half = 0.5f * depth;
    const b2Vec2 on_p = b2MulSub(mid, half, along), on_q = b2MulAdd(mid, half, along);
    const b2Vec2 on_a = swapped ? on_q : on_p, on_b = swapped ? on_p : on_q;
    const b2Vec2 a_to_b = swapped ? b2Neg(along) : along;
    s->point_a = (purr_float2){on_a.x, on_a.y};
    s->point_b = (purr_float2){on_b.x, on_b.y};
    s->distance = depth;
    s->overlapped = depth < 0.0f;
    // Overlapping, the first's surface is past the second's: the way from point_b to point_a is from the first to the second
    const b2Vec2 normal = s->overlapped ? a_to_b : b2Neg(a_to_b);
    s->normal = (purr_float2){normal.x, normal.y};
    return true;
}

// overlap_of, measured from the shape of the higher handle whichever is asked first: of two ways out as short as each
// other the first has one and the second the opposite, asked either way around
static bool overlap_in_order(const b2ShapeId first, const b2ShapeId second, const worldly *a, const worldly *b, separation *s)
{
    if (shape_handle(first) >= shape_handle(second)) return overlap_of(a, b, s);
    if (!overlap_of(b, a, s)) return false;
    const purr_float2 on_b = s->point_a;
    s->point_a = s->point_b;
    s->point_b = on_b;
    s->normal = (purr_float2){-s->normal.x, -s->normal.y};
    return true;
}

// Two shapes apart, by Box2D's distance between them: their points where the
// second moved that far towards the first would touch it (Box2D's contact of
// the two, as overlap_of has it, so two faces apart meet at the middle of
// where they're across from each other, as Unity's 2D has them), the second's
// moved back. Box2D's own points where its contact finds none.
static void apart_of(const worldly *a, const worldly *b, const b2DistanceOutput *found, separation *s)
{
    worldly moved = *b;
    moved.pose.p = b2MulSub(b->pose.p, found->distance, found->normal); // Box2D's normal goes from the first to the second
    if (overlap_of(a, &moved, s)) {
        const b2Vec2 on_b = b2MulAdd((b2Vec2){s->point_b.x, s->point_b.y}, found->distance, found->normal);
        s->point_b = (purr_float2){on_b.x, on_b.y};
    } else {
        s->point_a = (purr_float2){found->pointA.x, found->pointA.y};
        s->point_b = (purr_float2){found->pointB.x, found->pointB.y};
    }
    s->distance = found->distance;
    s->normal = (purr_float2){-found->normal.x, -found->normal.y};
    s->overlapped = false;
}

// How far first_shapes are from second_shapes: the nearest pair's, or the
// deepest where they overlap; of two pairs alike, the first by their handles.
// The first are where their body is, or `placed`. Not valid where either set
// has no shape.
static separation nearest_pair(const b2Transform *placed, const float skin)
{
    separation best = {0};
    for (int32_t i = 0; i < first_shapes.count; i++) {
        worldly a = worldly_of(first_shapes.items[i], skin);
        if (a.kind < 0) continue;
        if (placed) a.pose = *placed;
        const b2ShapeProxy proxy_a = proxy_of(&a);
        for (int32_t j = 0; j < second_shapes.count; j++) {
            const worldly b = worldly_of(second_shapes.items[j], skin);
            if (b.kind < 0) continue;
            const b2ShapeProxy proxy_b = proxy_of(&b);
            const b2DistanceOutput found = gap(&proxy_a, &proxy_b);
            separation s = {0};
            s.valid = true;
            if (found.distance > 0.0f) {
                apart_of(&a, &b, &found, &s);
            } else if (!overlap_in_order(first_shapes.items[i], second_shapes.items[j], &a, &b, &s)) {
                s.point_a = (purr_float2){found.pointA.x, found.pointA.y};
                s.point_b = (purr_float2){found.pointB.x, found.pointB.y};
            }
            // Pairs come in the order of the two sets, and the first of two alike is kept
            if (!best.valid || s.distance < best.distance) best = s;
        }
    }
    return best;
}

// How far two sets of shapes are, a body's or an entity's own each
separation b2t_apart(const int64_t body_a, const int64_t *given_a, const int32_t count_a, const int64_t body_b, const int64_t *given_b,
                     const int32_t count_b, const float skin)
{
    enabled_shapes(&first_shapes, body_a, given_a, count_a);
    enabled_shapes(&second_shapes, body_b, given_b, count_b);
    return nearest_pair(NULL, skin);
}

// ...and a body's from an entity's own, as if the body were at `at`, turned by `angle`
separation b2t_apart_from(const int64_t body, const purr_float2 at, const float angle, const int64_t *given, const int32_t count,
                          const float skin)
{
    if (!real2(at) || !real(angle)) return (separation){0};
    enabled_shapes(&first_shapes, body, NULL, 0);
    enabled_shapes(&second_shapes, 0, given, count);
    const b2Transform placed = {{at.x, at.y}, rot_of(angle)};
    return nearest_pair(&placed, skin);
}

// Query scratch is thread-local, like the selected read-only world.
static PURR_THREAD_LOCAL b2QueryFilter query_filter;
static PURR_THREAD_LOCAL bool query_one_way; // QueryFilter.oneWay
static PURR_THREAD_LOCAL bool query_pieces; // ...and its pieces: each segment of a chain is given

// Whether what's asked goes through a shape it meets with that normal, out of the shape: a one-way one, from where it
// lets bodies through. One it starts in has no normal, and is gone through too.
static bool passes(const b2ShapeId shape, const b2Vec2 normal)
{
    float friction = 0.0f, restitution = 0.0f;
    return query_one_way && !one_way_meets(shape, normal, &friction, &restitution);
}

// Whether a shape that's cast met an edge of a chain end-on where it's the face of the edge beside it that it met: the
// two share the corner, and are as near. It's that edge's hit, which is of the whole of where they touch
static bool beside_met(const b2ShapeId shape, const b2Vec2 normal)
{
    if (b2Shape_GetType(shape) != b2_chainSegmentShape) return false;
    const b2ChainSegment edge = b2Shape_GetChainSegment(shape);
    const b2Vec2 n = b2InvRotateVector(b2Body_GetRotation(b2Shape_GetBody(shape)), normal);
    const b2Vec2 along = b2Normalize(b2Sub(edge.segment.point2, edge.segment.point1));
    const float end = b2Dot(n, along);
    if (b2AbsFloat(end) <= 0.02f) return false;
    const b2Vec2 other = b2Normalize(end < 0.0f ? b2Sub(edge.segment.point1, edge.ghost1) : b2Sub(edge.ghost2, edge.segment.point2));
    if (b2AbsFloat(b2Cross(along, other)) <= 0.02f) return false; // Straight on, or the chain ends there
    return end < 0.0f ? b2Dot(n, other) <= 0.02f : b2Dot(n, other) >= -0.02f;
}

// Where a body is, or the body of the first of the shapes, as the last step left
// it: the place a body's or a collider's cast starts from (Unity's centroid of
// such a cast is it moved along). Nothing where there's no such body.
purr_float2 b2t_place_of(const int64_t body, const int64_t *given, const int32_t count)
{
    if (body != 0) {
        const b2BodyId id = asked ? body_of(asked, body) : b2_nullBodyId;
        if (!asked || hidden(body, 0) || !b2Body_IsValid(id)) return (purr_float2){0};
        const b2Pos at = b2Body_GetPosition(id);
        return (purr_float2){(float)at.x, (float)at.y};
    }
    shapes_asked(&first_shapes, body, given, count);
    if (first_shapes.count == 0) return (purr_float2){0};
    const b2Pos at = b2Body_GetPosition(b2Shape_GetBody(first_shapes.items[0]));
    return (purr_float2){(float)at.x, (float)at.y};
}

// The middle of the shapes' bounds, as the last step left them: where a
// collider's own ray starts (Unity's Collider2D.Raycast). Nothing where there's
// no shape.
purr_float2 b2t_middle_of(const int64_t body, const int64_t *given, const int32_t count)
{
    shapes_asked(&first_shapes, body, given, count);
    b2AABB bounds = {0};
    bool any = false;
    for (int32_t i = 0; i < first_shapes.count; i++) {
        const worldly w = worldly_of(first_shapes.items[i], 0.0f);
        b2AABB each;
        switch (w.kind) {
        case 0: each = b2ComputeCircleAABB(&w.circle, w.pose); break;
        case 1: each = b2ComputeCapsuleAABB(&w.capsule, w.pose); break;
        case 2: each = b2ComputePolygonAABB(&w.polygon, w.pose); break;
        default: continue;
        }
        bounds = any ? b2AABB_Union(bounds, each) : each;
        any = true;
    }
    if (!any) return (purr_float2){0};
    const b2Vec2 middle = b2AABB_Center(bounds);
    return (purr_float2){middle.x, middle.y};
}

// A cast's point: where a shape cast to `moved` meets `other` there, the middle of the two where they're across, by
// Box2D's contact of the two (as b2t_apart has them), so faces that meet flat meet at the middle of where they're
// across, as Unity's 2D has it, where Box2D's own cast puts its point elsewhere on the face. Polygons and segments are
// grown by the caller's skin (Unity's 2D: 0.01, its Default Contact Offset). `point` where the two can't be told.
static purr_float2 meeting_between(const worldly *moved, const worldly *other, const purr_float2 point)
{
    if (moved->kind < 0 || other->kind < 0) return point;
    const b2ShapeProxy a = proxy_of(moved), b = proxy_of(other);
    const b2DistanceOutput found = gap(&a, &b);
    separation s = {0};
    bool told = true;
    if (found.distance > 0.0f) apart_of(moved, other, &found, &s);
    else told = overlap_of(moved, other, &s);
    return told ? (purr_float2){0.5f * (s.point_a.x + s.point_b.x), 0.5f * (s.point_a.y + s.point_b.y)} : point;
}

// ...of a shape of Box2D's world, a polygon or a segment of it grown by `skin`, as `moved` is by its caller
static purr_float2 meeting_of(const worldly *moved, const b2ShapeId shape, const purr_float2 point, const float skin)
{
    const worldly other = worldly_of(shape, skin);
    return meeting_between(moved, &other, point);
}

// A query's cast shape, its points around the place it's cast from as b2World_CastShape takes them, where the cast
// stopped (`at`): one point a circle, two a capsule (a segment's radius is none), more a polygon of their hull; a
// polygon and a segment grown by `skin`, as worldly_of grows them
static worldly worldly_cast(const b2ShapeProxy *shape, const b2Vec2 at, const float skin)
{
    worldly w = {.kind = -1};
    w.pose = (b2Transform){at, b2Rot_identity};
    if (shape->count == 1) {
        w.kind = 0;
        w.circle = (b2Circle){shape->points[0], shape->radius};
    } else if (shape->count == 2 && b2DistanceSquared(shape->points[0], shape->points[1]) <= 0.005f * 0.005f) {
        // One whose ends are in one place is a circle, as such a collider is (b2t_sync_capsule)
        w.kind = 0;
        w.circle = (b2Circle){b2Lerp(shape->points[0], shape->points[1], 0.5f), shape->radius > 0.0f ? shape->radius : skin};
    } else if (shape->count == 2) {
        w.kind = 1;
        w.capsule = (b2Capsule){shape->points[0], shape->points[1], shape->radius > 0.0f ? shape->radius : skin};
    } else if (shape->count > 2) {
        const b2Hull hull = b2ComputeHull(shape->points, shape->count);
        if (hull.count == 0) return w;
        w.kind = 2;
        w.polygon = b2MakePolygon(&hull, shape->radius + skin);
    }
    return w;
}

#include "rests.inc"

// What the shapes of a cast or a collider's ray met, each with which of the
// cast shapes met it, so two alike sort the same on every machine.
typedef struct shape_hit {
    met hit;
    int32_t caster;
    uint8_t padding[4];
} shape_hit;

typedef struct shape_hits {
    const shape_set *own; // Passed over
    int64_t own_body; // ...and every shape of this body, where it isn't 0
    bool include_sensors;
    bool cast; // A shape's cast, not a ray: `shape` moved along `way`
    int32_t caster;
    float skin; // A polygon's and a segment's, where a cast's point is told (meeting_of): `shape` has it
    resting *rests; // A cast that passes by what its shape only rests on; else none
    worldly shape;
    b2Vec2 way;
    shape_hit *items;
    int32_t count, room;
} shape_hits;

static PURR_THREAD_LOCAL shape_hits shape_found;

static uint32_t slot(int64_t id);

static bool owned(const shape_set *set, const int64_t id)
{
    for (int32_t i = 0; i < set->count; i++)
        if (shape_handle(set->items[i]) == id) return true;
    return false;
}

static float collect_shape_hit(const b2ShapeId shape, const b2Pos point, const b2Vec2 normal, const float fraction, void *context)
{
    shape_hits *hits = context;
    if (!hits->include_sensors && b2Shape_IsSensor(shape)) return -1.0f;
    const int64_t id = shape_handle(shape);
    const int64_t body = body_handle(b2Shape_GetBody(shape));
    if ((hits->own_body != 0 && body == hits->own_body) || owned(hits->own, id) || hidden(body, id) || passes(shape, normal) || beside_met(shape, normal)) return -1.0f;
    b2Vec2 out = normal;
    if (hits->rests && rests_on_shape(hits->rests, shape, fraction, &out)) return -1.0f;
    const int32_t most = (int32_t)(UINT32_C(0x40000000) / sizeof *hits->items);
    if (hits->count == most) purr_out_of_memory();
    if (hits->count == hits->room) {
        const int32_t more = hits->room == 0 ? 16 : hits->room > most / 2 ? most : hits->room * 2;
        hits->items = purr_realloc(hits->items, (size_t)hits->room * sizeof *hits->items, (size_t)more * sizeof *hits->items);
        hits->room = more;
    }
    shape_hit *each = &hits->items[hits->count++];
    memset(each, 0, sizeof *each); // Output list padding is match state too.
    each->hit.body = body;
    each->hit.shape = id;
    each->hit.point = (purr_float2){(float)point.x, (float)point.y};
    if (hits->cast) {
        worldly moved = hits->shape;
        moved.pose.p = b2MulAdd(moved.pose.p, fraction, hits->way);
        each->hit.point = meeting_of(&moved, shape, each->hit.point, hits->skin);
    }
    each->hit.normal = (purr_float2){out.x, out.y};
    each->hit.fraction = fraction;
    each->hit.any = true;
    each->caster = hits->caster;
    return 1.0f; // Keep the entire sweep: a nearer hit never clips the rest.
}

// Nearest first; of two as near, by the shape met and then by which of the
// cast shapes met it (the order of their handles)
static int shape_hit_order(const void *a, const void *b)
{
    const shape_hit *x = a, *y = b;
    if (x->hit.fraction != y->hit.fraction) return x->hit.fraction < y->hit.fraction ? -1 : 1;
    if (slot(x->hit.shape) != slot(y->hit.shape)) return slot(x->hit.shape) < slot(y->hit.shape) ? -1 : 1;
    if (x->hit.shape != y->hit.shape) return x->hit.shape < y->hit.shape ? -1 : 1;
    return (x->caster > y->caster) - (x->caster < y->caster);
}

static int64_t chain_handle(b2ShapeId shape); // pairs.inc

// The chain a shape met is a segment of, or 0: a query that gives all it met gives a chain once, at the nearest of its
// segments, as any other collider, unless it asks for its pieces
static int64_t chain_met(const int64_t shape)
{
    if (query_pieces) return 0;
    const b2ShapeId id = shape_of(asked, shape);
    return b2Shape_IsValid(id) ? chain_handle(id) : 0;
}

static bool same_met(const int64_t a, const int64_t b)
{
    const int64_t chain = a == b ? 0 : chain_met(a);
    return a == b || (chain != 0 && chain == chain_met(b));
}

static void give_shape_hits(purr_list_out *out)
{
    shape_hits *hits = &shape_found;
    if (hits->count > 1) qsort(hits->items, (size_t)hits->count, sizeof *hits->items, shape_hit_order);
    int32_t kept = 0;
    for (int32_t i = 0; i < hits->count; i++) {
        const shape_hit each = hits->items[i];
        const int64_t caster = shape_handle(hits->own->items[each.caster]);
        bool again = false;
        if (chain_met(each.hit.shape) != 0 || chain_met(caster) != 0)
            for (int32_t j = 0; j < kept && !again; j++)
                again = same_met(each.hit.shape, hits->items[j].hit.shape) && same_met(caster, shape_handle(hits->own->items[hits->items[j].caster]));
        if (!again) hits->items[kept++] = each;
    }
    hits->count = kept;
    if (hits->count) {
        met *room = purr_list_out_room(out, (uint32_t)hits->count);
        if (!room) purr_out_of_memory();
        for (int32_t i = 0; i < hits->count; i++) room[i] = hits->items[i].hit;
    }
    purr_list_out_count(out, (uint32_t)hits->count);
}

// Every shape the shapes meet moved along `way` from where they are, as the
// last step left them (Unity's Collider2D.Cast and Rigidbody2D.Cast): each
// cast shape's first touch of each, by Box2D's cast, nearest first, the
// fraction of `way`. With a skin, what they only rest on is passed by
// (rests.inc). The cast shapes are passed over, and so is every other
// shape of their bodies unless `siblings`; sensors are met where
// `include_sensors`. Each is cast from its body's place, as the queries are. Each hit's point is where the two meet,
// polygons and segments grown by `skin` there (meeting_of).
void b2t_cast_shapes(purr_list_out *out, const int64_t body, const int64_t *given, const int32_t count, const purr_float2 way,
                     const bool siblings, const bool include_sensors, const float skin)
{
    purr_list_out_count(out, 0);
    shape_hits *hits = &shape_found;
    hits->count = 0;
    if (!asked || !real2(way) || !real(skin)) return;
    enabled_shapes(&second_shapes, body, given, count);
    hits->own = &second_shapes;
    hits->include_sensors = include_sensors;
    hits->skin = skin;
    for (int32_t i = 0; i < second_shapes.count; i++) {
        const b2ShapeId shape = second_shapes.items[i];
        const worldly w = worldly_of(shape, 0.0f);
        if (w.kind < 0) continue;
        const b2BodyId owner = b2Shape_GetBody(shape);
        hits->own_body = siblings ? 0 : body_handle(owner);
        hits->caster = i;
        hits->cast = true;
        hits->shape = skin == 0.0f ? w : worldly_of(shape, skin);
        hits->way = (b2Vec2){way.x, way.y};
        // The shape's points around its body's place, which the cast starts from
        const b2Vec2 from = w.pose.p;
        b2ShapeProxy proxy = proxy_of(&w);
        for (int k = 0; k < proxy.count; k++) proxy.points[k] = b2Sub(proxy.points[k], from);
        resting rests;
        hits->rests = NULL;
        if (skin > 0.0f) {
            rests = (resting){.shape = proxy, .from = from, .way = hits->way, .kind = RESTS_BODY, .body = owner};
            hits->rests = &rests;
        }
        b2World_CastShape(asked->id, b2ToPos(from), &proxy, (b2Vec2){way.x, way.y}, query_filter, collect_shape_hit, hits);
    }
    give_shape_hits(out);
}

// Which of the cast shapes met each of what the last cast on this thread gave (b2t_cast_shapes, b2t_sweep), in its order
void b2t_casters(purr_list_out *out)
{
    const shape_hits *hits = &shape_found;
    int64_t *room = hits->count > 0 ? purr_list_out_room(out, (uint32_t)hits->count) : NULL;
    if (hits->count > 0 && !room) purr_out_of_memory();
    for (int32_t i = 0; i < hits->count; i++) room[i] = shape_handle(hits->own->items[hits->items[i].caster]);
    purr_list_out_count(out, (uint32_t)hits->count);
}

// Every shape a ray from one place to another meets (Unity's
// Collider2D.Raycast, from the collider's middle), passing over the given
// shapes, sensors too where `include_sensors`, nearest first: one that starts
// inside a shape meets it there.
void b2t_ray_past(purr_list_out *out, const int64_t body, const int64_t *given, const int32_t count, const purr_float2 from,
                  const purr_float2 to, const bool include_sensors)
{
    purr_list_out_count(out, 0);
    shape_hits *hits = &shape_found;
    hits->count = 0;
    const b2Vec2 along = {to.x - from.x, to.y - from.y};
    if (!asked || !real2(from) || !real2(to) || !real2((purr_float2){along.x, along.y})) return;
    shapes_asked(&second_shapes, body, given, count);
    hits->own = &second_shapes;
    hits->own_body = 0;
    hits->include_sensors = include_sensors;
    hits->caster = 0;
    hits->cast = false;
    hits->rests = NULL;
    b2World_CastRay(asked->id, b2ToPos((b2Vec2){from.x, from.y}), along, query_filter, collect_shape_hit, hits);
    give_shape_hits(out);
}

void b2t_query_filter(int64_t category, int64_t mask, bool one_way, bool pieces)
{
    query_filter = (b2QueryFilter){(uint64_t)category, (uint64_t)mask};
    query_one_way = one_way;
    query_pieces = pieces;
}

// What a ray or a shape is looking for: the nearest thing in its way.
typedef struct search {
    int64_t ignore; // A body it doesn't meet: its own, usually
    bool include_sensors; // Whether sensors are met too (Unity's 2D queries meet triggers)
    resting *rests; // A cast that passes by what its shape only rests on; else none
    met best;
    b2ShapeId best_shape; // ...the shape it is
} search;

static bool hidden(const int64_t body, const int64_t shape)
{
    return (hidden_bodies.count != 0 && handles_have(&hidden_bodies, body)) || (hidden_shapes.count != 0 && handles_have(&hidden_shapes, shape));
}

// Where a body or a shape is among Box2D's: no two that are there share one.
static uint32_t slot(const int64_t id)
{
    return (uint32_t)id;
}

// The least number over a fraction of the way, and no more than all of it.
static float just_past(const float fraction)
{
    if (fraction >= 1.0f) return 1.0f;
    if (!(fraction > 0.0f)) return 1e-30f;
    uint32_t bits;
    memcpy(&bits, &fraction, sizeof bits);
    bits += 1u;
    float next;
    memcpy(&next, &bits, sizeof next);
    return next;
}

// Box2D found a shape in the way. Sensors stop nothing, so they aren't met
// unless the search says so, and neither is the body to ignore, nor what's on
// its way out of the world.
// The nearest so far is kept, and of two as near, the one that's first among
// Box2D's shapes. The way is then cut to just past the nearest, where Box2D
// would cut it to the nearest: a shape exactly as near is still looked at, so
// which of the two is kept isn't which the tree came to first.
static float nearer(const b2ShapeId shape, const b2Pos point, const b2Vec2 normal, const float fraction, void *context)
{
    search *s = context;
    if (!s->include_sensors && b2Shape_IsSensor(shape)) return -1.0f;
    const int64_t id = shape_handle(shape);
    const int64_t body = body_handle(b2Shape_GetBody(shape));
    if (body == s->ignore || hidden(body, id) || passes(shape, normal) || beside_met(shape, normal)) return -1.0f;
    b2Vec2 out = normal;
    if (s->rests && rests_on_shape(s->rests, shape, fraction, &out)) return -1.0f;
    if (!s->best.any || fraction < s->best.fraction || (fraction == s->best.fraction && slot(id) < slot(s->best.shape))) {
        s->best = (met){body, id, {(float)point.x, (float)point.y}, {out.x, out.y}, fraction, true};
        s->best_shape = shape;
    }
    return just_past(s->best.fraction);
}

static bool real(const float value)
{
    return value - value == 0.0f;
}

static bool real2(const purr_float2 value)
{
    return real(value.x) && real(value.y);
}

// OneWay, as box2d.purr has it
typedef struct one_way {
    float angle, arc, side_arc;
    bool side_friction, side_bounce;
    uint8_t padding[2];
    int32_t group;
} one_way;
_Static_assert(sizeof(one_way) == 20 && offsetof(one_way, side_friction) == 12 && offsetof(one_way, group) == 16, "OneWay is laid out as box2d.purr has it");

// A one-way entity's shape has its OneWay's numbers and its pre-solve events on (the callbacks are by sensor_filter):
// written where they aren't so already, a shape made since or a OneWay changed
static void one_way_shape(const int64_t id, const one_way *o)
{
    const b2ShapeId shape = shape_of(active, id);
    if (!b2Shape_IsValid(shape)) return;
    const float angle = real(o->angle) && o->angle >= -1e6f && o->angle <= 1e6f ? o->angle : 0.0f;
    const float arc = real(o->arc) ? o->arc : B2_PI;
    // Half the arc as a cosine: a whole turn or more meets from everywhere, none from nowhere
    const float surface = arc >= 2.0f * B2_PI ? -2.0f : arc <= 0.0f ? 2.0f : purr_cos_f(0.5f * arc);
    uint32_t side = 0; // No side: its friction and bounce kept, or no arc
    const float side_arc = real(o->side_arc) ? b2ClampFloat(o->side_arc, 0.0f, B2_PI) : 0.0f;
    if (side_arc > 0.0f && !(o->side_friction && o->side_bounce)) {
        const float near = purr_cos_f(0.5f * side_arc);
        side = float_bits(near > 0.0f ? near : 0.0f) | (o->side_friction ? 0u : ONE_WAY_SIDE_SLIDES) |
               (o->side_bounce ? 0u : ONE_WAY_SIDE_DEAD);
    }
    const uint64_t numbers = (uint64_t)float_bits(surface) | (uint64_t)side << 32;
    const uint32_t turn = float_bits(angle);
    b2SurfaceMaterial m = b2Shape_GetSurfaceMaterial(shape);
    const bool was = b2Shape_ArePreSolveEventsEnabled(shape);
    if (was && m.userMaterialId == numbers && m.customColor == turn) return;
    m.userMaterialId = numbers;
    m.customColor = turn;
    b2Shape_SetSurfaceMaterial(shape, &m);
    b2Shape_EnablePreSolveEvents(shape, true);
    // A platform turned (or its arcs changed) under what rests on it: each of its touches asked again at the next step,
    // and what it touches woken, as Unity's does (a crate asleep on it falls through). Box2D would otherwise keep a
    // resting touch's manifold without asking (contact recycling) and step no sleeping body; a game that turns none
    // pays nothing
    if (was) b2Shape_ResetContacts(shape);
    note('W', &id, sizeof id);
    note('W', &numbers, sizeof numbers);
    note('W', &turn, sizeof turn);
}

// The shapes of the tick's platforms that let a body through as one (OneWay.group), as KeepOneWay found them: b2t_step
// has Box2D hold the bodies that are passing through one of a group off all of it (let_through_together), and forgets
// them. None in a game with no such platform, which looks at a count
typedef struct grouped_shape { int64_t body; int32_t group; b2ShapeId shape; } grouped_shape;
static grouped_shape *grouped;
static b2ShapeId *grouped_ids; // One group's at a time, as Box2D takes them
static int32_t grouped_room;

static void group_shape(const int64_t id, const int32_t group)
{
    const b2ShapeId shape = shape_of(active, id);
    if (!b2Shape_IsValid(shape)) return;
    if (grouped_count == grouped_room) {
        const int32_t room = grouped_room ? grouped_room * 2 : 16;
        grouped = purr_realloc(grouped, (size_t)grouped_room * sizeof *grouped, (size_t)room * sizeof *grouped);
        grouped_ids = purr_realloc(grouped_ids, (size_t)grouped_room * sizeof *grouped_ids, (size_t)room * sizeof *grouped_ids);
        grouped_room = room;
    }
    grouped[grouped_count++] = (grouped_shape){body_handle(b2Shape_GetBody(shape)), group, shape};
}

static int group_order(const void *a, const void *b)
{
    const grouped_shape *x = a, *y = b;
    if (x->body != y->body) return x->body < y->body ? -1 : 1;
    if (x->group != y->group) return x->group < y->group ? -1 : 1;
    return (x->shape.index1 > y->shape.index1) - (x->shape.index1 < y->shape.index1);
}

static void let_through_together(void)
{
    if (!grouped_count) return;
    qsort(grouped, (size_t)grouped_count, sizeof *grouped, group_order);
    for (int32_t i = 0; i < grouped_count;) {
        const int32_t first = i;
        int count = 0;
        for (; i < grouped_count && grouped[i].body == grouped[first].body && grouped[i].group == grouped[first].group; i++)
            grouped_ids[count++] = grouped[i].shape;
        const int taken = b2Shapes_LetThroughTogether(grouped_ids, count);
        if (!taken) continue;
        note('T', &grouped[first].body, sizeof grouped[first].body);
        note('T', &taken, sizeof taken);
    }
    grouped_count = 0;
}

// The first thing a ray from one place to another meets, sensors too where
// `include_sensors`. One that starts inside a shape meets it there: at no
// fraction of its way, with no normal.
met b2t_ray(const purr_float2 from, const purr_float2 to, const int64_t ignore, const bool include_sensors)
{
    search s = {.ignore = ignore, .include_sensors = include_sensors};
    if (!asked || !real2(from) || !real2(to)) return s.best;
    const b2Vec2 along = {to.x - from.x, to.y - from.y};
    if (!real2((purr_float2){along.x, along.y})) return s.best;
    b2World_CastRay(asked->id, b2ToPos((b2Vec2){from.x, from.y}), along, query_filter, nearer,
                    &s);
    return s.best;
}

// A shape moved from one place to another: where it first touches something.
// The shape's points are around `from`, as a body's shapes are around its
// place. One that touches something where it starts meets it there, as a ray
// does; with a skin, what it only rests on is passed by (rests.inc).
static met cast(const b2ShapeProxy *shape, const purr_float2 from, const purr_float2 to, const int64_t ignore,
                const bool include_sensors, const float skin)
{
    search s = {.ignore = ignore, .include_sensors = include_sensors};
    const b2Vec2 along = {to.x - from.x, to.y - from.y};
    if (!real2((purr_float2){along.x, along.y}) || !real(skin)) return s.best;
    resting rests;
    if (skin > 0.0f) {
        rests = (resting){.shape = *shape, .from = {from.x, from.y}, .way = along, .kind = RESTS_GIVEN};
        s.rests = &rests;
    }
    b2World_CastShape(asked->id, b2ToPos((b2Vec2){from.x, from.y}), shape, along, query_filter,
                      nearer, &s);
    // Its point the middle of where the two meet, polygons and segments grown by `skin`, as Unity's 2D has it
    if (s.best.any) {
        const worldly moved = worldly_cast(shape, b2MulAdd((b2Vec2){from.x, from.y}, s.best.fraction, along), skin);
        s.best.point = meeting_of(&moved, s.best_shape, s.best.point, skin);
    }
    return s.best;
}

// A box or a circle as it is on a body that's turned by `angle`, around the
// body's place: what's cast, and what's looked into. False for a shape of no
// size, which Box2D makes nothing of.
static bool box_proxy(const box *shape, const float angle, b2ShapeProxy *proxy)
{
    if (!real2(shape->size) || !real2(shape->offset) || !real(angle) || !(shape->size.x > 0) || !(shape->size.y > 0)) return false;
    const b2Polygon polygon = box_shape(shape);
    *proxy = b2MakeOffsetProxy(polygon.vertices, polygon.count, polygon.radius, b2Vec2_zero, rot_of(angle));
    return true;
}

static bool circle_proxy(const circle *shape, const float angle, b2ShapeProxy *proxy)
{
    if (!real(shape->radius) || !real2(shape->offset) || !real(angle) || !(shape->radius > 0)) return false;
    const b2Vec2 center = {shape->offset.x, shape->offset.y};
    *proxy = b2MakeOffsetProxy(&center, 1, shape->radius, b2Vec2_zero, rot_of(angle));
    return true;
}

met b2t_cast_box(const box *shape, const purr_float2 from, const float angle, const purr_float2 to, const int64_t ignore,
                 const bool include_sensors, const float skin)
{
    b2ShapeProxy proxy;
    if (!asked || !real2(from) || !real2(to) || !box_proxy(shape, angle, &proxy)) return (met){0};
    return cast(&proxy, from, to, ignore, include_sensors, skin);
}

met b2t_cast_circle(const circle *shape, const purr_float2 from, const float angle, const purr_float2 to, const int64_t ignore,
                    const bool include_sensors, const float skin)
{
    b2ShapeProxy proxy;
    if (!asked || !real2(from) || !real2(to) || !circle_proxy(shape, angle, &proxy)) return (met){0};
    return cast(&proxy, from, to, ignore, include_sensors, skin);
}

// All-hit queries keep a small result on the stack and grow only for actual
// hits. The native query reports the first hit of each collider, a chain's by
// the nearest of its segments.
typedef struct cast_hits {
    int64_t ignore;
    bool include_sensors;
    const b2ShapeProxy *cast; // The shape cast, around `from`, `way` along; none for a ray
    b2Vec2 from, way;
    float skin; // ...a polygon's and a segment's where its point is told (meeting_of)
    resting *rests; // One that passes by what it only rests on; else none
    met *items;
    int32_t count, room;
    met few[32];
} cast_hits;

static float collect_cast_hit(const b2ShapeId shape, const b2Pos point, const b2Vec2 normal,
                              const float fraction, void *context)
{
    cast_hits *hits = context;
    if (!hits->include_sensors && b2Shape_IsSensor(shape)) return -1.0f;
    const int64_t id = shape_handle(shape);
    const int64_t body = body_handle(b2Shape_GetBody(shape));
    if (body == hits->ignore || hidden(body, id) || passes(shape, normal) || beside_met(shape, normal)) return -1.0f;
    b2Vec2 out = normal;
    if (hits->rests && rests_on_shape(hits->rests, shape, fraction, &out)) return -1.0f;
    const int32_t most = (int32_t)(UINT32_C(0x40000000) / sizeof *hits->items);
    if (hits->count == most) purr_out_of_memory();
    if (hits->count == hits->room) {
        const int32_t more = hits->room > most / 2 ? most : hits->room * 2;
        met *items = purr_alloc((size_t)more * sizeof *items);
        memcpy(items, hits->items, (size_t)hits->count * sizeof *items);
        if (hits->items != hits->few) free(hits->items);
        hits->items = items;
        hits->room = more;
    }
    met *hit = &hits->items[hits->count++];
    memset(hit, 0, sizeof *hit); // Output list padding is match state too.
    hit->body = body;
    hit->shape = id;
    hit->point = (purr_float2){(float)point.x, (float)point.y};
    if (hits->cast) {
        const worldly moved = worldly_cast(hits->cast, b2MulAdd(hits->from, fraction, hits->way), hits->skin);
        hit->point = meeting_of(&moved, shape, hit->point, hits->skin);
    }
    hit->normal = (purr_float2){out.x, out.y};
    hit->fraction = fraction;
    hit->any = true;
    return 1.0f; // Keep the entire sweep: a nearer hit never clips the rest.
}

static int cast_hit_order(const void *a, const void *b)
{
    const met *x = a, *y = b;
    if (x->fraction != y->fraction) return x->fraction < y->fraction ? -1 : 1;
    if (slot(x->shape) != slot(y->shape)) return slot(x->shape) < slot(y->shape) ? -1 : 1;
    return x->shape < y->shape ? -1 : x->shape > y->shape;
}

static void give_cast_hits(cast_hits *hits, purr_list_out *out)
{
    if (hits->count > 1) qsort(hits->items, (size_t)hits->count, sizeof *hits->items, cast_hit_order);
    int32_t kept = 0;
    for (int32_t i = 0; i < hits->count; i++) {
        const met each = hits->items[i];
        const int64_t chain = chain_met(each.shape);
        bool again = false;
        for (int32_t j = 0; chain != 0 && j < kept && !again; j++) again = chain_met(hits->items[j].shape) == chain;
        if (!again) hits->items[kept++] = each;
    }
    hits->count = kept;
    if (hits->count) {
        void *room = purr_list_out_room(out, (uint32_t)hits->count);
        if (!room) purr_out_of_memory();
        memcpy(room, hits->items, (size_t)hits->count * sizeof *hits->items);
    }
    purr_list_out_count(out, (uint32_t)hits->count);
    if (hits->items != hits->few) free(hits->items);
}

void b2t_ray_all(purr_list_out *out, const purr_float2 from, const purr_float2 to, const int64_t ignore, const bool include_sensors)
{
    purr_list_out_count(out, 0);
    const b2Vec2 along = {to.x - from.x, to.y - from.y};
    if (!asked || !real2(from) || !real2(to) || !real2((purr_float2){along.x, along.y})) return;
    cast_hits hits;
    hits.ignore = ignore;
    hits.include_sensors = include_sensors;
    hits.cast = NULL;
    hits.rests = NULL;
    hits.count = 0;
    hits.room = 32;
    hits.items = hits.few;
    b2World_CastRay(asked->id, b2ToPos((b2Vec2){from.x, from.y}), along, query_filter, collect_cast_hit, &hits);
    give_cast_hits(&hits, out);
}

static void cast_all(purr_list_out *out, const b2ShapeProxy *shape, const purr_float2 from, const purr_float2 to,
                     const int64_t ignore, const bool include_sensors, const float skin)
{
    purr_list_out_count(out, 0);
    const b2Vec2 along = {to.x - from.x, to.y - from.y};
    if (!asked || !real2(from) || !real2(to) || !real2((purr_float2){along.x, along.y}) || !real(skin)) return;
    cast_hits hits;
    hits.ignore = ignore;
    hits.include_sensors = include_sensors;
    hits.cast = shape; // Each hit's point the middle of where the two meet, as Unity's 2D has it
    hits.from = (b2Vec2){from.x, from.y};
    hits.way = along;
    hits.skin = skin;
    resting rests;
    hits.rests = NULL;
    if (skin > 0.0f) {
        rests = (resting){.shape = *shape, .from = hits.from, .way = along, .kind = RESTS_GIVEN};
        hits.rests = &rests;
    }
    hits.count = 0;
    hits.room = 32;
    hits.items = hits.few;
    b2World_CastShape(asked->id, b2ToPos((b2Vec2){from.x, from.y}), shape, along, query_filter, collect_cast_hit, &hits);
    give_cast_hits(&hits, out);
}

void b2t_cast_box_all(purr_list_out *out, const box *shape, const purr_float2 from, const float angle,
                         const purr_float2 to, const int64_t ignore, const bool include_sensors, const float skin)
{
    purr_list_out_count(out, 0);
    b2ShapeProxy proxy;
    if (!box_proxy(shape, angle, &proxy)) return;
    cast_all(out, &proxy, from, to, ignore, include_sensors, skin);
}

void b2t_cast_circle_all(purr_list_out *out, const circle *shape, const purr_float2 from, const float angle,
                         const purr_float2 to, const int64_t ignore, const bool include_sensors, const float skin)
{
    purr_list_out_count(out, 0);
    b2ShapeProxy proxy;
    if (!circle_proxy(shape, angle, &proxy)) return;
    cast_all(out, &proxy, from, to, ignore, include_sensors, skin);
}

static int before(const void *a, const void *b)
{
    const int64_t x = *(const int64_t *)a;
    const int64_t y = *(const int64_t *)b;
    if (slot(x) != slot(y)) return slot(x) < slot(y) ? -1 : 1;
    return x < y ? -1 : x > y;
}

// The bodies a query found, each once, in the order they are among Box2D's,
// which is the same on every machine and whichever order they were come to
// in: into the caller's list, and how many.
static int32_t give(purr_list_out *out)
{
    if (found.count == 0) return 0;
    qsort(found.items, (size_t)found.count, sizeof *found.items, before);
    int32_t count = 1;
    for (int32_t i = 1; i < found.count; i++) {
        if (found.items[i] != found.items[count - 1]) found.items[count++] = found.items[i];
    }
    memcpy(purr_list_out_room(out, (uint32_t)count), found.items, (size_t)count * sizeof *found.items);
    purr_list_out_count(out, (uint32_t)count);
    return count;
}

// What an overlap asks for: whether sensors count, and whether it gives the shapes it met (with their bodies) or
// the bodies alone
typedef struct overlap_asked {
    bool include_sensors, parts;
} overlap_asked;

static bool within(const b2ShapeId shape, void *context)
{
    const overlap_asked *asking = context;
    if (!asking->include_sensors && b2Shape_IsSensor(shape)) return true;
    const int64_t body = body_handle(b2Shape_GetBody(shape));
    const int64_t handle = shape_handle(shape);
    if (!hidden(body, handle)) handles_add(&found, asking->parts ? handle : body);
    return true;
}

// The shapes a query found, each once, in the order they are among Box2D's (as give's bodies), each followed by its
// body: into the caller's list two by two, and how many shapes.
static int32_t give_parts(purr_list_out *out)
{
    if (found.count == 0) return 0;
    qsort(found.items, (size_t)found.count, sizeof *found.items, before);
    int32_t count = 1;
    for (int32_t i = 1; i < found.count; i++) {
        if (found.items[i] != found.items[count - 1]) found.items[count++] = found.items[i];
    }
    int64_t *to = purr_list_out_room(out, (uint32_t)count * 2u);
    for (int32_t i = 0; i < count; i++) {
        to[2 * i] = found.items[i];
        to[2 * i + 1] = body_handle(b2Shape_GetBody(shape_of(asked, found.items[i])));
    }
    purr_list_out_count(out, (uint32_t)count * 2u);
    return count;
}

// The bodies with a shape that's in a shape at a place, or touches it, those
// of sensors too where `include_sensors`; or, where `parts`, those shapes, each
// with its body (give_parts).
static int32_t overlap(const b2ShapeProxy *shape, const purr_float2 at, bool include_sensors, bool parts, purr_list_out *out)
{
    found.count = 0;
    overlap_asked asking = {include_sensors, parts};
    b2World_OverlapShape(asked->id, b2ToPos((b2Vec2){at.x, at.y}), shape, query_filter, within, &asking);
    return parts ? give_parts(out) : give(out);
}

int32_t b2t_overlap_box(const box *shape, const purr_float2 at, const float angle, const bool include_sensors, const bool parts,
                        purr_list_out *out)
{
    b2ShapeProxy proxy;
    if (!asked || !real2(at) || !box_proxy(shape, angle, &proxy)) return 0;
    return overlap(&proxy, at, include_sensors, parts, out);
}

int32_t b2t_overlap_circle(const circle *shape, const purr_float2 at, const float angle, const bool include_sensors,
                           const bool parts, purr_list_out *out)
{
    b2ShapeProxy proxy;
    if (!asked || !real2(at) || !circle_proxy(shape, angle, &proxy)) return 0;
    return overlap(&proxy, at, include_sensors, parts, out);
}

// The bodies with a shape a point is in, or on its edge: Box2D's overlap of a
// shape with no size, which counts what is within half a millimeter.
int32_t b2t_overlap_point(const purr_float2 at, const bool include_sensors, const bool parts, purr_list_out *out)
{
    if (!asked || !real2(at)) return 0;
    const b2Vec2 point = b2Vec2_zero;
    const b2ShapeProxy proxy = b2MakeProxy(&point, 1, 0.0f);
    return overlap(&proxy, at, include_sensors, parts, out);
}

// What a sensor has in it, as the last step found: the bodies of its visitors.
// A shape that's no sensor has none.
static void visitors(const b2ShapeId sensor)
{
    static PURR_THREAD_LOCAL b2ShapeId *shapes;
    static PURR_THREAD_LOCAL int room;
    const int count = b2Shape_GetSensorCapacity(sensor);
    if (count == 0) return;
    if (count > room) {
        shapes = purr_realloc(shapes, (size_t)room * sizeof *shapes, (size_t)count * sizeof *shapes);
        room = count;
    }
    const int there = b2Shape_GetSensorData(sensor, shapes, count);
    for (int i = 0; i < there; i++) {
        if (!b2Shape_IsValid(shapes[i])) continue; // It went since
        const int64_t body = body_handle(b2Shape_GetBody(shapes[i]));
        if (!hidden(body, shape_handle(shapes[i]))) handles_add(&found, body);
    }
}

// The bodies in an entity's sensors: in each of the two shapes given that's
// there, its box and its circle.
int32_t b2t_inside(const int64_t *given, const int32_t count, purr_list_out *out)
{
    found.count = 0;
    if (!asked) return 0;
    for (int i = 0; i < count; i++) {
        if (given[i] == 0) continue;
        const b2ShapeId shape = shape_of(asked, given[i]);
        if (b2Shape_IsValid(shape)) visitors(shape);
    }
    return give(out);
}

// Historical scenes contain plain geometry, never native world pointers.
typedef struct collider {
    int64_t body, shape;
    purr_entity entity, part;
    int32_t snaps;
    purr_float2 position;
    float angle;
    purr_float2 points[8];
    int32_t count;
    float radius;
    bool sensor, several;
    uint8_t padding[2];
    int32_t kind;
    int64_t category, mask;
    int32_t group;
    uint8_t filter_padding[4];
} collider;
_Static_assert(sizeof(collider) == 168 && offsetof(physics, pending) == 240, "historical scene ABI changed");

static b2Vec2 scene_vec(const purr_float2 p) { return (b2Vec2){p.x, p.y}; }
static purr_float2 scene_float(const b2Vec2 p) { return (purr_float2){p.x, p.y}; }

static bool scene_real(const collider *c)
{
    if (c->count < 1 || c->count > 8 || !real2(c->position) || !real(c->radius) || c->radius < 0 || !real(c->angle)) return false;
    for (int i = 0; i < c->count; i++) if (!real2(c->points[i])) return false;
    return true;
}

// The caller supplies a validated native body; geometry remains in its local frame.
static int scene_read(const world *w, const int64_t handle, collider **out)
{
    *out = NULL;
    if (!w) return 0;
    const b2BodyId on = body_of(w, handle);
    if (!b2Body_IsValid(on)) return 0;
    const int count = b2Body_GetShapeCount(on);
    if (count <= 0 || (size_t)count > SIZE_MAX / sizeof(b2ShapeId) || (size_t)count > SIZE_MAX / sizeof(collider)) return 0;
    b2ShapeId *shapes = malloc((size_t)count * sizeof *shapes);
    collider *records = calloc((size_t)count, sizeof *records);
    if (!shapes || !records) { free(shapes); free(records); return 0; }
    const int got = b2Body_GetShapes(on, shapes, count);
    const b2WorldTransform pose = b2Body_GetTransform(on);
    int used = 0;
    for (int i = 0; i < got; i++) {
        const b2ShapeId id = shapes[i];
        collider c = {0};
        c.body = handle;
        c.shape = shape_handle(id);
        c.position = (purr_float2){(float)pose.p.x, (float)pose.p.y};
        c.angle = b2Rot_GetAngle(pose.q);
        c.sensor = b2Shape_IsSensor(id);
        c.kind = b2Shape_GetType(id);
        const b2Filter filter = b2Shape_GetFilter(id);
        c.category = (int64_t)filter.categoryBits; c.mask = (int64_t)filter.maskBits;
        c.group = filter.groupIndex;
        switch (b2Shape_GetType(id)) {
        case b2_circleShape: {
            const b2Circle shape = b2Shape_GetCircle(id);
            c.points[0] = scene_float(shape.center); c.count = 1; c.radius = shape.radius;
            break;
        }
        case b2_capsuleShape: {
            const b2Capsule shape = b2Shape_GetCapsule(id);
            c.points[0] = scene_float(shape.center1); c.points[1] = scene_float(shape.center2);
            c.count = 2; c.radius = shape.radius;
            break;
        }
        case b2_segmentShape: {
            const b2Segment shape = b2Shape_GetSegment(id);
            c.points[0] = scene_float(shape.point1); c.points[1] = scene_float(shape.point2); c.count = 2;
            break;
        }
        case b2_chainSegmentShape: {
            const b2ChainSegment shape = b2Shape_GetChainSegment(id);
            c.points[0] = scene_float(shape.segment.point1); c.points[1] = scene_float(shape.segment.point2); c.count = 2;
            break;
        }
        case b2_polygonShape: {
            const b2Polygon shape = b2Shape_GetPolygon(id);
            if (shape.count < 1 || shape.count > 8) continue;
            c.count = shape.count; c.radius = shape.radius;
            for (int k = 0; k < c.count; k++) c.points[k] = scene_float(shape.vertices[k]);
            break;
        }
        default: continue;
        }
        if (scene_real(&c)) records[used++] = c;
    }
    free(shapes);
    *out = records;
    return used;
}

void b2t_read_colliders(const int64_t handle, purr_list_out *out)
{
    collider *records;
    const int count = scene_read(asked, handle, &records);
    if (count) memcpy(purr_list_out_room(out, (uint32_t)count), records, (size_t)count * sizeof *records);
    purr_list_out_count(out, (uint32_t)count);
    free(records);
}

void b2t_capture_history(purr_rows *rows, physics *p)
{
    if (!(p->history_limit > 0)) return;
    // Whether a body keeps its past is its `rewind` alone: a chunk with none that does is kept by what that
    // field's array holds (kept.inc), so the bodies that keep none cost the asking. The ones that do are handed over in
    // their order (purr/rows.h, By chunk), which the records are in
    if (purr_rows_asked(rows)) {
        const uint64_t key = content_key(rows, 'H', 0, offsetof(body, rewind), sizeof(int32_t));
        if (kept_has(key)) return;
        const int32_t *rewinds = purr_rows_ints(rows, 0, offsetof(body, rewind)); // The low byte of each
        bool none_kept = true;
        for (uint32_t i = 0; i < purr_rows_count(rows); i++) {
            if (!(rewinds[i] & 0xff) || !purr_rows_has(rows, i)) continue;
            none_kept = false;
            purr_rows_due(rows, i);
        }
        if (none_kept) kept_add(key);
        return;
    }
    const world *w = world_at(p->stamp);
    const purr_entity *entities = purr_rows_entities(rows);
    for (uint32_t i = 0; i < purr_rows_count(rows); i++) {
        body b;
        purr_rows_get(rows, 0, i, &b);
        collider *records;
        const int count = scene_read(w, b.id, &records);
        for (int k = 0; k < count; k++) {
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
typedef struct history_frame { int32_t tick; uint8_t padding[4]; purr_list colliders; } history_frame;
_Static_assert(sizeof(history_frame) == 16, "history frame ABI changed");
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
void b2t_seal_history(purr_rows *rows, physics *p)
{
    if (p->history_limit > 0) purr_rows_after_tick(rows, seal_history, p);
}

// Match the view layer's short-arc interpolation, including its exact fast path.
static float scene_wrap_angle(const float angle)
{
    if (angle >= -PURR_PI_F && angle <= PURR_PI_F) return angle;
    if (angle > PURR_PI_F && angle <= 3.0f * PURR_PI_F) return angle - 2.0f * PURR_PI_F;
    if (angle < -PURR_PI_F && angle >= -3.0f * PURR_PI_F) return angle + 2.0f * PURR_PI_F;
    return purr_atan2_f(purr_sin_f(angle), purr_cos_f(angle));
}

collider b2t_blend_collider(const collider *before, const collider *current, const float alpha)
{
    collider c = *current;
    if (!scene_real(before) || !scene_real(current) || !(alpha >= 0 && alpha <= 1)) return c;
    c.position.x = before->position.x + (current->position.x - before->position.x) * alpha;
    c.position.y = before->position.y + (current->position.y - before->position.y) * alpha;
    const float delta = scene_wrap_angle(scene_wrap_angle(current->angle) - scene_wrap_angle(before->angle));
    c.angle = scene_wrap_angle(before->angle) + delta * alpha;
    return c;
}

static b2ShapeProxy scene_proxy(const collider *c, b2Vec2 points[8])
{
    for (int i = 0; i < c->count; i++) points[i] = b2RotateVector(rot_of(c->angle), scene_vec(c->points[i]));
    return b2MakeProxy(points, c->count, c->radius);
}

static bool scene_overlap(const collider *c, b2ShapeProxy query, const purr_float2 position)
{
    if (!scene_real(c) || !real2(position)) return false;
    b2Vec2 points[8];
    const b2ShapeProxy target = scene_proxy(c, points);
    const b2Vec2 relative = b2Sub(scene_vec(position), scene_vec(c->position));
    if (!real2(scene_float(relative))) return false;
    const b2DistanceInput input = {.proxyA = target, .proxyB = query, .transform = {relative, b2Rot_identity}, .useRadii = true};
    b2SimplexCache cache = {0};
    return b2ShapeDistance(&input, &cache, NULL, 0).distance <= 0.0f;
}

// A past world's collider as Box2D's distance sees it, where it was, a polygon and a segment grown by `skin`, as
// worldly_of makes a shape of the world
static worldly worldly_scene(const collider *c, const float skin)
{
    worldly w = {.kind = -1};
    w.pose = (b2Transform){scene_vec(c->position), rot_of(c->angle)};
    if (c->kind == b2_circleShape) {
        w.kind = 0;
        w.circle = (b2Circle){scene_vec(c->points[0]), c->radius};
    } else if (c->kind == b2_capsuleShape) {
        w.kind = 1;
        w.capsule = (b2Capsule){scene_vec(c->points[0]), scene_vec(c->points[1]), c->radius};
    } else if (c->kind == b2_segmentShape || c->kind == b2_chainSegmentShape) {
        w.kind = 1;
        w.capsule = (b2Capsule){scene_vec(c->points[0]), scene_vec(c->points[1]), skin};
    } else if (c->count >= 3) {
        b2Hull hull = {0};
        hull.count = c->count;
        for (int i = 0; i < hull.count; i++) hull.points[i] = scene_vec(c->points[i]);
        if (!b2ValidateHull(&hull)) return w;
        w.kind = 2;
        w.polygon = b2MakePolygon(&hull, c->radius + skin);
    }
    return w;
}

// A shape cast past a past world's collider. Its point, where `meeting` (a shape's, not a ray's), is the middle of
// where the two meet, polygons and segments grown by `skin`, as a cast of the world's own (meeting_of), which passes by
// what it only rests on too
static met scene_cast(const collider *c, b2ShapeProxy query, const purr_float2 from, const purr_float2 to, const float skin,
                      const bool meeting)
{
    met result = {0};
    if (!scene_real(c) || !real2(from) || !real2(to) || !real(skin)) return result;
    const b2Vec2 translation = b2Sub(scene_vec(to), scene_vec(from));
    const b2Vec2 relative = b2Sub(scene_vec(from), scene_vec(c->position));
    if (!real2(scene_float(translation)) || !real2(scene_float(relative))) return result;
    if (scene_overlap(c, query, from)) {
        result.body = c->body; result.shape = c->shape; result.point = from; result.any = true;
    } else {
        b2Vec2 points[8];
        const b2ShapeCastPairInput input = {.proxyA = scene_proxy(c, points), .proxyB = query,
            .transform = {relative, b2Rot_identity}, .translationB = translation, .maxFraction = 1.0f};
        const b2CastOutput hit = b2ShapeCast(&input);
        if (!hit.hit) return result;
        result.body = c->body; result.shape = c->shape;
        result.point = scene_float(b2Add(scene_vec(c->position), hit.point));
        result.normal = scene_float(hit.normal); result.fraction = hit.fraction; result.any = true;
    }
    if (meeting && skin > 0.0f) {
        resting rests = {.shape = query, .from = scene_vec(from), .way = translation, .kind = RESTS_PAST, .found = true};
        const worldly other = worldly_scene(c, 0.0f);
        b2Vec2 out = scene_vec(result.normal);
        if (rests_on(&rests, &other, result.fraction, &out)) return (met){0};
        result.normal = scene_float(out);
    }
    if (meeting) {
        const worldly moved = worldly_cast(&query, b2MulAdd(scene_vec(from), result.fraction, translation), skin);
        const worldly other = worldly_scene(c, skin);
        result.point = meeting_between(&moved, &other, result.point);
    }
    return result;
}

// Before a cast with a skin, what its shape rests on where it starts, among the colliders that are near its way: a past
// world keeps no touches, so what it's flush with (rests.inc)
static void scene_rest(const collider *colliders, const int32_t count, const int32_t *near_way, const int32_t near_count,
                       const b2ShapeProxy *query, const purr_float2 from, const int64_t ignore)
{
    offs.count = 0;
    if (!real2(from)) return;
    const worldly mine = worldly_cast(query, scene_vec(from), 0.0f);
    for (int32_t i = 0; i < near_count; i++) {
        if (near_way[i] < 0 || near_way[i] >= count) continue;
        const collider *c = &colliders[near_way[i]];
        if (c->sensor || c->body == ignore || !scene_real(c)) continue;
        const worldly theirs = worldly_scene(c, 0.0f);
        b2Vec2 out;
        float distance;
        if (way_out(&mine, &theirs, &out, &distance) && distance <= B2_LINEAR_SLOP) hold_off(out, distance, RESTS_APART);
    }
}

bool b2t_scene_touch(const collider *a, const collider *b)
{
    if (!scene_real(b)) return false;
    b2Vec2 points[8];
    return scene_overlap(a, scene_proxy(b, points), b->position);
}

met b2t_scene_ray(const collider *c, const purr_float2 from, const purr_float2 to)
{
    met result = {0};
    if (!scene_real(c) || !real2(from) || !real2(to)) return result;
    const b2Vec2 start = b2InvRotateVector(rot_of(c->angle), b2Sub(scene_vec(from), scene_vec(c->position)));
    const b2Vec2 finish = b2InvRotateVector(rot_of(c->angle), b2Sub(scene_vec(to), scene_vec(c->position)));
    const b2Vec2 direction = b2Sub(finish, start);
    if (!real2(scene_float(start)) || !real2(scene_float(direction))) return result;
    const b2RayCastInput input = {.origin = start, .translation = direction, .maxFraction = 1.0f};
    b2CastOutput hit = {0};
    if (c->kind == b2_circleShape) {
        const b2Circle shape = {scene_vec(c->points[0]), c->radius};
        hit = b2RayCastCircle(&shape, &input);
    } else if (c->kind == b2_capsuleShape) {
        const b2Capsule shape = {scene_vec(c->points[0]), scene_vec(c->points[1]), c->radius};
        hit = b2RayCastCapsule(&shape, &input);
    } else if (c->kind == b2_segmentShape || c->kind == b2_chainSegmentShape) {
        const b2Segment shape = {scene_vec(c->points[0]), scene_vec(c->points[1])};
        hit = b2RayCastSegment(&shape, &input, c->kind == b2_chainSegmentShape);
        if (!hit.hit) return result; // One-sided back-face misses remain misses.
    } else {
        b2Hull hull = {0}; hull.count = c->count;
        if (hull.count < 3) return result;
        for (int i = 0; i < hull.count; i++) hull.points[i] = scene_vec(c->points[i]);
        if (!b2ValidateHull(&hull)) return result;
        const b2Polygon shape = b2MakePolygon(&hull, c->radius);
        hit = b2RayCastPolygon(&shape, &input);
    }
    if (!hit.hit) {
        // Box2D's world rays count their starting overlap; low-level rays don't.
        const b2Vec2 point = {0}; const b2ShapeProxy query = b2MakeProxy(&point, 1, 0); return scene_cast(c, query, from, to, 0.0f, false);
    }
    result.body = c->body; result.shape = c->shape;
    result.point = scene_float(b2Add(scene_vec(c->position), b2RotateVector(rot_of(c->angle), hit.point)));
    result.normal = scene_float(b2RotateVector(rot_of(c->angle), hit.normal)); result.fraction = hit.fraction; result.any = true;
    return result;
}
void b2t_scene_rest_box(const collider *colliders, const int32_t count, const int32_t *near_way, const int32_t near_count,
                        const box *shape, const purr_float2 from, const float angle, const int64_t ignore)
{
    b2ShapeProxy proxy;
    if (box_proxy(shape, angle, &proxy)) scene_rest(colliders, count, near_way, near_count, &proxy, from, ignore);
}
met b2t_scene_cast_box(const collider *c, const box *shape, const purr_float2 from, const float angle, const purr_float2 to, const float skin)
{
    b2ShapeProxy query; if (!box_proxy(shape, angle, &query)) return (met){0};
    return scene_cast(c, query, from, to, skin, true);
}
bool b2t_scene_overlap_box(const collider *c, const box *shape, const purr_float2 from, const float angle)
{
    b2ShapeProxy query; if (!box_proxy(shape, angle, &query)) return false;
    return scene_overlap(c, query, from);
}
void b2t_scene_rest_circle(const collider *colliders, const int32_t count, const int32_t *near_way, const int32_t near_count,
                        const circle *shape, const purr_float2 from, const float angle, const int64_t ignore)
{
    b2ShapeProxy proxy;
    if (circle_proxy(shape, angle, &proxy)) scene_rest(colliders, count, near_way, near_count, &proxy, from, ignore);
}
met b2t_scene_cast_circle(const collider *c, const circle *shape, const purr_float2 from, const float angle, const purr_float2 to, const float skin)
{
    b2ShapeProxy query; if (!circle_proxy(shape, angle, &query)) return (met){0};
    return scene_cast(c, query, from, to, skin, true);
}
bool b2t_scene_overlap_circle(const collider *c, const circle *shape, const purr_float2 from, const float angle)
{
    b2ShapeProxy query; if (!circle_proxy(shape, angle, &query)) return false;
    return scene_overlap(c, query, from);
}
bool b2t_scene_overlap_point(const collider *c, const purr_float2 at)
{
    if (!real2(at)) return false;
    const b2Vec2 point = b2Vec2_zero;
    const b2ShapeProxy query = b2MakeProxy(&point, 1, 0.0f);
    return scene_overlap(c, query, at);
}

// Immutable preorder BVH. A missed branch jumps to its end; queries allocate
// only their short candidate list and preserve the original native handle order.
typedef struct scene_bounds { purr_float2 min, max; bool valid; uint8_t padding[3]; } scene_bounds;
typedef struct scene_node { purr_float2 min, max; int32_t collider, next; } scene_node;
_Static_assert(sizeof(scene_bounds) == 20 && sizeof(scene_node) == 24, "scene index ABI changed");
static scene_bounds proxy_bounds(const b2Vec2 *points, const int count, const float radius,
                                 const purr_float2 from, const purr_float2 to)
{
    scene_bounds bounds = {0};
    if (count < 1 || count > 8 || !real2(from) || !real2(to) || !real(radius) || radius < 0) return bounds;
    bounds.min = bounds.max = scene_float(points[0]);
    for (int i = 1; i < count; i++) { if (points[i].x < bounds.min.x) bounds.min.x = points[i].x; if (points[i].x > bounds.max.x) bounds.max.x = points[i].x; }
    bounds.min.x += (from.x < to.x ? from.x : to.x) - radius;
    bounds.max.x += (from.x > to.x ? from.x : to.x) + radius;
    for (int i = 1; i < count; i++) { if (points[i].y < bounds.min.y) bounds.min.y = points[i].y; if (points[i].y > bounds.max.y) bounds.max.y = points[i].y; }
    bounds.min.y += (from.y < to.y ? from.y : to.y) - radius;
    bounds.max.y += (from.y > to.y ? from.y : to.y) + radius;
    bounds.valid = real2(bounds.min) && real2(bounds.max);
    return bounds;
}
scene_bounds b2t_collider_bounds(const collider *c)
{
    if (!scene_real(c)) return (scene_bounds){0};
    b2Vec2 points[8];
    const b2ShapeProxy proxy = scene_proxy(c, points);
    return proxy_bounds(points, proxy.count, proxy.radius, c->position, c->position);
}
scene_bounds b2t_box_bounds(const box *shape, const float rotation, const purr_float2 from, const purr_float2 to)
{
    b2ShapeProxy proxy;
    if (!box_proxy(shape, rotation, &proxy)) return (scene_bounds){0};
    return proxy_bounds(proxy.points, proxy.count, proxy.radius, from, to);
}

scene_bounds b2t_circle_bounds(const circle *shape, const float rotation, const purr_float2 from, const purr_float2 to)
{
    b2ShapeProxy proxy;
    if (!circle_proxy(shape, rotation, &proxy)) return (scene_bounds){0};
    return proxy_bounds(proxy.points, proxy.count, proxy.radius, from, to);
}

#include "joints.inc"

// A copy of a body another shard owns near this one's border (a ghost's, in
// a sharded world): kinematic, or static for a static one, where the body's
// owner last had it and as fast. Made when `id` is 0, and moved when it
// isn't; its id, or 0 when it's gone. A copy at rest is left as it is.
int64_t b2t_copy(const int64_t id, const body *b)
{
    world *w = active;
    body mended;
    if (!numbers_good(b)) { // What its own shard's Enter refuses, and says, in the same tick
        memcpy(&mended, b, BODY_BYTES); // No more: `b` is the game's own Body, which ends there in most
        mend_numbers(&mended, NULL);
        b = &mended;
    }
    const b2BodyType type = type_of(b->type); // A dynamic one as heavy as the body (b3t_copy says why)
    if (id == 0) {
        b2BodyDef def = b2DefaultBodyDef();
        def.type = type;
        def.position = b2ToPos((b2Vec2){b->position.x, b->position.y});
        def.rotation = rot_of(b->angle);
        if (type != b2_staticBody) {
            def.linearVelocity = (b2Vec2){b->velocity.x, b->velocity.y};
            def.angularVelocity = b->spin;
        }
        if (type == b2_dynamicBody) {
            def.gravityScale = gravity_of(b->gravity_scale);
            def.linearDamping = damping_of(b->linear_damping);
            def.angularDamping = damping_of(b->angular_damping);
            def.motionLocks.angularZ = b->fixed_rotation;
            def.motionLocks.linearX = b->lock_x;
            def.motionLocks.linearY = b->lock_y;
        }
        const b2BodyId made = b2CreateBody(w->id, &def);
        const int64_t copy = handle(made.index1, made.generation);
        if (copy != 0) know(w, made.index1, (uint8_t)(type + 1));
        if (b->spin != 0 && type == b2_dynamicBody) keep_new_speed(copy, b->velocity); // Its shapes are given it after this
        note('c', &copy, sizeof copy);
        note('c', b, BODY_BYTES);
        return copy;
    }
    const b2BodyId at = body_of(w, id);
    if (!b2Body_IsValid(at)) return 0;
    const b2Pos was = b2Body_GetPosition(at);
    if ((float)was.x != b->position.x || (float)was.y != b->position.y || b2Rot_GetAngle(b2Body_GetRotation(at)) != b->angle)
        b2Body_SetTransform(at, b2ToPos((b2Vec2){b->position.x, b->position.y}), rot_of(b->angle));
    if (type != b2_staticBody) {
        const b2Vec2 v = b2Body_GetLinearVelocity(at);
        if (v.x != b->velocity.x || v.y != b->velocity.y) b2Body_SetLinearVelocity(at, (b2Vec2){b->velocity.x, b->velocity.y});
        if (b2Body_GetAngularVelocity(at) != b->spin) b2Body_SetAngularVelocity(at, b->spin);
    }
    note('m', &id, sizeof id);
    note('m', b, BODY_BYTES);
    return id;
}

void b2t_copy_box(const int64_t on, const box *s)
{
    const b2BodyId body_id = body_of(active, on);
    if (!b2Body_IsValid(body_id) || !(s->size.x > 0) || !(s->size.y > 0)) return;
    const b2ShapeDef def = shape_def(s->density, s->friction, s->bounce, s->sensor);
    const b2Polygon shape = box_shape(s);
    b2CreatePolygonShape(body_id, &def, &shape);
    note('x', &on, sizeof on);
    note('x', s, sizeof *s);
}

void b2t_copy_circle(const int64_t on, const circle *s)
{
    const b2BodyId body_id = body_of(active, on);
    if (!b2Body_IsValid(body_id) || !(s->radius > 0)) return;
    const b2ShapeDef def = shape_def(s->density, s->friction, s->bounce, s->sensor);
    const b2Circle shape = {{s->offset.x, s->offset.y}, s->radius};
    b2CreateCircleShape(body_id, &def, &shape);
    note('o', &on, sizeof on);
    note('o', s, sizeof *s);
}

// The box a body's shapes cover, in the world (Span): zeros for one that's gone
typedef struct span {
    purr_float2 lo;
    purr_float2 hi;
} span;

span b2t_span(const int64_t id)
{
    span out = {{0}, {0}};
    const b2BodyId at = body_of(active, id);
    if (!b2Body_IsValid(at)) return out;
    const b2AABB box = b2Body_ComputeAABB(at);
    out.lo = (purr_float2){box.lowerBound.x, box.lowerBound.y};
    out.hi = (purr_float2){box.upperBound.x, box.upperBound.y};
    return out;
}

int32_t b2t_copy_shapes(const int64_t id)
{
    const b2BodyId at = body_of(active, id);
    return b2Body_IsValid(at) ? b2Body_GetShapeCount(at) : 0;
}

void b2t_copied(const int64_t id, const int32_t had, purr_list_out *out)
{
    purr_list_out_count(out, 0);
    const int32_t count = b2t_copy_shapes(id), made = count - had;
    if (made <= 0) return;
    b2ShapeId *shapes = purr_alloc((size_t)count * sizeof *shapes);
    b2Body_GetShapes(body_of(active, id), shapes, count); // The newest first
    int64_t *ids = purr_list_out_room(out, (uint32_t)made);
    for (int32_t i = 0; i < made; i++) ids[i] = shape_handle(shapes[made - 1 - i]);
    purr_list_out_count(out, (uint32_t)made);
    free(shapes);
}

void b2t_drop_copy(const int64_t id)
{
    const b2BodyId at = body_of(active, id);
    if (!b2Body_IsValid(at)) return;
    shed_body(at, true);
    b2DestroyBody(at);
    know(active, at.index1, 0);
    note('d', &id, sizeof id);
}

#include "colliders.inc"

// KeepOneWay: each one-way entity's shapes, as Physics.fixtures has them (colliders.inc's mirror of its entries and
// their Fixtures), their OneWay before the step. It reads the match's map and leaves it as it is, and writes only
// Box2D's world, noted in the order of the rows
void b2t_keep_one_way(purr_rows *rows, physics *p)
{
    const purr_entity *entities = purr_rows_entities(rows);
    for (uint32_t i = 0; i < purr_rows_count(rows); i++) {
        const int32_t at = purr_map_find(p->fixtures, &fixture_map_kind, &entities[i]);
        if (at < 0) continue;
        one_way o;
        purr_rows_get(rows, 0, i, &o);
        const purr_list kinds = ((const fixture_entry *)purr_map_entry(p->fixtures, at, &fixture_map_kind))->shapes;
        for (int32_t k = 0; k < purr_list_count(kinds); k++) {
            const purr_list shapes = ((const fixture_record *)purr_list_at(kinds, k, sizeof(fixture_record)))->shapes;
            for (int32_t n = 0; n < purr_list_count(shapes); n++) {
                const int64_t shape = *(const int64_t *)purr_list_at(shapes, n, sizeof(int64_t));
                one_way_shape(shape, &o);
                if (o.group) group_shape(shape, o.group);
            }
        }
    }
}
#include "mixing.inc"
#include "pairs.inc"
#include "through.inc"
#include "changed.inc"
#include "parts.inc"
#include "pieces.inc"
#include "early.inc"
#include "others.inc"
#include "off.inc"
#include "ignored.inc"
#include "layers.inc"
#include "weights.inc"
#include "sweep.inc"
#include "targets.inc"
#include "starts.inc"

// Only cached copies of native settings live here. Every restore invalidates
// them, and the first comparison reads the restored native values.
//
// A paused body is taken out of the world here (b2Body_Disable), and kept out
// every tick it's paused, whatever else of it is as it was (off.inc, kept_out):
// TurnOn brings back what nothing kept out, so a paused body is due every
// tick, and a chunk with one is never kept. A body that's no longer paused
// is brought back by TurnOn, with its speeds, as one whose entity is on again.
//
// A chunk whose every body was found as the world's copy of its settings has it
// is kept (kept.inc), by what the fields read here hold and by the number the
// copies are at (world.controls_at), which is another whenever a body's copy
// is put down again: the same bytes against the same copies pass again, each
// of them.
void b2t_configure_bodies(purr_rows *rows, physics *p)
{
    const uint32_t count = purr_rows_count(rows);
    uint64_t key = 0;
    uint64_t content = PURR_HASH_START;
    uint64_t version = PURR_HASH_START;
    if (keeping && count && purr_rows_same(rows, 0, offsetof(body, id), sizeof(int64_t), &content, &version)
        && purr_rows_same(rows, 0, offsetof(body, gravity_scale), 4 * sizeof(float), &content, &version)
        && purr_rows_same(rows, 0, FLAGS, 2 * sizeof(int32_t), &content, &version)) key = world_run_key(rows, 'U', content, active->controls_at);
    const bool asked = purr_rows_asked(rows);
    if (asked && !controls_moved && kept_has(key)) return;
    const purr_entity *entities = purr_rows_entities(rows);
    bool passed = true;
    const float *gravity = purr_rows_floats(rows, 0, offsetof(body, gravity_scale));
    const float *linear = purr_rows_floats(rows, 0, offsetof(body, linear_damping));
    const float *angular = purr_rows_floats(rows, 0, offsetof(body, angular_damping));
    const float *sleep = purr_rows_floats(rows, 0, offsetof(body, sleep_speed));
    body_fields f = fields_of(rows);
    const int32_t *more = purr_rows_ints(rows, 0, MORE_FLAGS);
    for (uint32_t i = 0; i < count; i++) {
        body_controls desired = {0};
        desired.id = (int64_t)((uint64_t)(uint32_t)f.id[i] | (uint64_t)(uint32_t)f.id_high[i] << 32);
        desired.gravity_scale = gravity_of(gravity[i]);
        desired.linear_damping = damping_of(linear[i]);
        desired.angular_damping = damping_of(angular[i]);
        desired.sleep_speed = damping_of(sleep[i]);
        desired.fixed_rotation = (f.flags[i] & 0xff) != 0;
        desired.bullet = ((uint32_t)f.flags[i] >> 8 & 0xff) != 0;
        desired.lock_x = ((uint32_t)more[i] >> 8 & 0xff) != 0;
        desired.lock_y = ((uint32_t)more[i] >> 16 & 0xff) != 0;
        desired.paused = flags_paused(more[i]);
        const uint32_t at = (uint32_t)desired.id;
        if (asked) {
            if (!purr_rows_has(rows, i)) continue;
            const bool as_set = at < active->controls_room && memcmp(&active->controls[at], &desired, sizeof desired) == 0;
            if (as_set && !desired.paused && !(controls_moved && !owns_body(p, entities[i], desired.id))) continue;
            passed = false;
            if (as_set || b2Body_IsValid(body_of(active, desired.id))) purr_rows_due(rows, i);
            continue;
        }
        if (desired.paused) {
            const b2BodyId out = body_of(active, desired.id);
            if (b2Body_IsValid(out)) kept_out(out);
        }
        if (at < active->controls_room && memcmp(&active->controls[at], &desired, sizeof desired) == 0) continue;
        const b2BodyId id = body_of(active, desired.id);
        if (!b2Body_IsValid(id)) continue;
        if (at >= active->controls_room) {
            uint32_t room = active->controls_room ? active->controls_room : 64;
            while (room <= at) {
                if (room > (1u << 30) / (2 * sizeof(body_controls))) purr_out_of_memory();
                room *= 2;
            }
            active->controls = purr_realloc(active->controls, (size_t)active->controls_room * sizeof *active->controls,
                                           (size_t)room * sizeof *active->controls);
            memset(active->controls + active->controls_room, 0, (size_t)(room - active->controls_room) * sizeof *active->controls);
            active->controls_room = room;
        }
        bool changed = false;
        if (b2Body_GetGravityScale(id) != desired.gravity_scale) { b2Body_SetGravityScale(id, desired.gravity_scale); changed = true; }
        if (b2Body_GetLinearDamping(id) != desired.linear_damping) { b2Body_SetLinearDamping(id, desired.linear_damping); changed = true; }
        if (b2Body_GetAngularDamping(id) != desired.angular_damping) { b2Body_SetAngularDamping(id, desired.angular_damping); changed = true; }
        if (b2Body_GetSleepThreshold(id) != desired.sleep_speed) { b2Body_SetSleepThreshold(id, desired.sleep_speed); changed = true; }
        if (b2Body_IsBullet(id) != desired.bullet) { b2Body_SetBullet(id, desired.bullet); changed = true; }
        const b2MotionLocks locks = b2Body_GetMotionLocks(id);
        const b2MotionLocks wanted = {desired.lock_x, desired.lock_y, desired.fixed_rotation};
        const bool locked = locks.linearX != wanted.linearX || locks.linearY != wanted.linearY;
        if (locked || locks.angularZ != wanted.angularZ) { b2Body_SetMotionLocks(id, wanted); changed = true; }
        if (changed) {
            b2Body_SetAwake(id, true);
            note('U', &desired.id, sizeof desired.id);
            note('U', &desired.gravity_scale, 4 * sizeof(float));
            note('U', &desired.fixed_rotation, sizeof desired.fixed_rotation);
            note('U', &desired.bullet, sizeof desired.bullet);
            if (locked) note('U', &desired.lock_x, 2 * sizeof(bool)); // A body's locks along x and y, where they changed
        }
        // Out of the world for being paused, its speeds kept in its component (Leave); held there by kept_out above
        if (desired.paused && b2Body_IsEnabled(id)) {
            note('P', &desired.id, sizeof desired.id);
            b2Body_Disable(id);
        }
        // The body's own copy put down again is another moment: a run that passed by the copy as it was has a row
        // of this body's (another entity with its Body), and is looked at again. A copy put down where there was
        // none, or another body's (a handle with the index of a body that went), leaves what was kept of the
        // other runs as it was: none of them has a row of this body's, which would not have passed, and a row
        // of the body that went finds no body, here or in a run that's kept, which is nothing to do. So a body
        // that's made doesn't have every run of bodies looked at again in the tick after
        const bool again = active->controls[at].id == desired.id;
        active->controls[at] = desired;
        if (again) active->controls_at = moment();
        // ...in this tick too: once a body's copy is put down again, every body that isn't its entity's own is looked
        // at in its turn, and where one of those puts one down, the others are asked about again
        if (again && !no_copies() && (!controls_moved || !owns_body(p, entities[i], desired.id))) {
            controls_moved = true;
            purr_rows_ask_again(rows);
        }
    }
    if (asked && passed && !controls_moved) kept_add(key);
}

// More shapes on a copy of another shard's body (CopyBodies, CopyParts in a
// sharded world), made as the systems that keep a body's shapes make them
void b2t_copy_capsule(const int64_t on, const capsule *s)
{
    const fixture none = {0};
    (void)b2t_sync_capsule(&none, (purr_entity){0}, on, s, NULL, false);
}

void b2t_copy_polygon(const int64_t on, const polygon_shape *s)
{
    const fixture none = {0};
    (void)b2t_sync_polygon(&none, (purr_entity){0}, on, s, NULL, false);
}

void b2t_copy_segment(const int64_t on, const segment_shape *s)
{
    const fixture none = {0};
    (void)b2t_sync_segment(&none, (purr_entity){0}, on, s, NULL, false);
}

void b2t_copy_chain(const int64_t on, const purr_float2 *points, const int32_t count, const float friction, const float bounce,
                    const bool loop)
{
    const fixture none = {0};
    (void)b2t_sync_chain(&none, (purr_entity){0}, on, points, count, friction, bounce, loop, false, NULL, false);
}
