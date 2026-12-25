// A character moved by code (box3d.purr, CharacterController and Physics.Move; Unity's CharacterController.Move):
// an upright capsule taken along a motion through C's world as it was after the last step, in the three passes
// PhysX's character controller makes, over Box3D's mover (b3World_CollideMover, b3SolvePlanes, b3World_CastMover).
// Included by bridge.c with the other questions of the world.
//
// - Up: the motion's rise, and the step offset where it goes sideways (none where it doesn't, as PhysX's: a body that
//   comes at one standing isn't climbed), as one sweep. What stops it is Above.
// - Sideways, at that height: collide, solve and cast, as Box2D's sample mover does, until it's there or stuck. Ground
//   steeper than the slope limit is a wall here: its plane is laid upright, so the capsule isn't pushed up it. What
//   stops it or turns it is Sides. With no sideways motion it's only pushed out of what it's in.
// - Down: the motion's fall and the step taken, as one sweep, that slides down nothing. What stops it is Below, where
//   the motion doesn't rise. A step that left it standing on something higher than the step offset above its feet,
//   or on a face too steep, is undone: the move again without it.
//
// The capsule is the entity's Capsule, upright whatever its rotation, grown by the skin width (and Box3D's slop, which
// its mover keeps out of what it touches: the capsule rests the skin width from what it stands on). Its own body,
// sensors, and what's destroyed and not yet removed are passed by. A dynamic body stops it and never pushes it, as
// PhysX's keeps it out of static and kinematic ones alone: one in its skin (a box resting on its head) holds it from
// going deeper, and its own body is what moves the box. Planes are taken in the order of their shapes'
// handles, whatever order the tree gives them. One thread asks it at a time per character, and many at once.

typedef struct moved {
    purr_float3 position;
    int32_t flags;
} moved;

_Static_assert(sizeof(moved) == 16, "Moved ABI changed");

enum { MOVER_SIDES = 1, MOVER_ABOVE = 2, MOVER_BELOW = 4, MOVER_BODY = 8 }; // The last with up at +z alone

#define MOVER_PLANES 64        // The nearest planes kept of a place: more than a capsule touches
#define MOVER_ITERATIONS 5     // Collide, solve and cast, as Box2D's sample mover
#define MOVER_FAR (1.0e6f * b3GetLengthUnitsPerMeter())     // A place or a motion farther than this from nothing is none
#define MOVER_LARGEST (1.0e4f * b3GetLengthUnitsPerMeter()) // ...and a size larger than this is held to it

typedef struct mover_plane {
    int64_t shape;
    int32_t index; // Its place among its shape's
    bool dynamic;  // A dynamic body's, which doesn't push it
    b3Plane plane;
    b3Vec3 point; // Where on the shape it touches, from the mover's place
} mover_plane;

typedef struct mover {
    const world *w;
    asked a; // What's passed by: its own body, sensors, what's gone
    b3QueryFilter filter;
    b3Capsule shape; // Around its place, grown by the skin
    bool z_up;       // Up is +z, and +y where not
    float walkable;  // The cosine of the slope limit: ground whose normal is less up than this is too steep
    bool body;       // What stopped it on its sides, or turned it, is a dynamic body
    mover_plane planes[MOVER_PLANES];
    int32_t count;
    b3CollisionPlane solving[MOVER_PLANES];
} mover;

// How far up `v` is, and a way that far up
static float up_of(const mover *m, const b3Vec3 v)
{
    return m->z_up ? v.z : v.y;
}

static b3Vec3 upward(const mover *m, const float up)
{
    return m->z_up ? (b3Vec3){0, 0, up} : (b3Vec3){0, up, 0};
}

// `v` with nothing of it up
static b3Vec3 level(const mover *m, const b3Vec3 v)
{
    return m->z_up ? (b3Vec3){v.x, v.y, 0} : (b3Vec3){v.x, 0, v.z};
}

// Each plane a shape gives, kept in the order of (shape, index); where there are more than room, the last in that
// order are the ones left out
static bool mover_gather(const b3ShapeId shape, const b3PlaneResult *planes, const int count, void *context)
{
    mover *m = context;
    if (passed(&m->a, shape)) return true;
    const int64_t named = handle(shape.index1, shape.generation);
    const bool dynamic = b3Body_GetType(b3Shape_GetBody(shape)) == b3_dynamicBody;
    for (int32_t i = 0; i < count; i++) {
        int32_t at = m->count;
        while (at > 0 && (m->planes[at - 1].shape > named || (m->planes[at - 1].shape == named && m->planes[at - 1].index > i))) at--;
        if (at >= MOVER_PLANES) continue;
        const int32_t last = m->count < MOVER_PLANES ? m->count : MOVER_PLANES - 1;
        for (int32_t k = last; k > at; k--) m->planes[k] = m->planes[k - 1];
        b3Plane plane = planes[i].plane;
        // A dynamic body's plane is no deeper in the skin than Box3D's slop: it holds it from going deeper, and doesn't
        // push it out
        if (dynamic && plane.offset > B3_LINEAR_SLOP) plane.offset = B3_LINEAR_SLOP;
        m->planes[at] = (mover_plane){named, i, dynamic, plane, planes[i].point};
        if (m->count < MOVER_PLANES) m->count++;
    }
    return true;
}

static bool mover_meets(const b3ShapeId shape, void *context)
{
    return !passed(context, shape);
}

static void mover_collide(mover *m, const b3Vec3 p)
{
    m->count = 0;
    b3World_CollideMover(m->w->id, b3ToPos(p), &m->shape, m->filter, mover_gather, m);
}

// How far along `delta` from `p` it goes before it meets something: 1 for all the way
static float mover_cast(mover *m, const b3Vec3 p, const b3Vec3 delta)
{
    if (delta.x == 0 && delta.y == 0 && delta.z == 0) return 1;
    return b3World_CastMover(m->w->id, b3ToPos(p), &m->shape, delta, m->filter, mover_meets, &m->a);
}

// Up (`rise` above 0) or down, as one sweep that slides along nothing: what it's in, in that direction, pushes it out
// of it first. Whether something stopped it, or is within Box3D's slop past where it ends: the sweep looks that much
// further, so that ground it ends on is touched whatever the last bits of the sweep say.
static bool mover_lift(mover *m, b3Vec3 *p, const float rise)
{
    mover_collide(m, *p);
    bool stopped = false;
    float y = rise;
    for (int32_t i = 0; i < m->count; i++) {
        const b3Plane plane = m->planes[i].plane;
        const float up = up_of(m, plane.normal);
        if (rise > 0 ? up > -1.0e-3f : up < 1.0e-3f) continue; // Moving this way takes it no deeper
        const float bound = (plane.offset - B3_LINEAR_SLOP) / up;
        if (rise > 0 ? bound < y : bound > y) {
            y = bound;
            stopped = true;
        }
    }
    if (y == 0) return stopped;
    const float further = y > 0 ? y + B3_LINEAR_SLOP : y - B3_LINEAR_SLOP;
    const float fraction = mover_cast(m, *p, upward(m, further));
    const float went = fraction * further;
    stopped = stopped || fraction < 1;
    const float gone = y > 0 ? (went < y ? went : y) : (went > y ? went : y);
    if (m->z_up) p->z += gone;
    else p->y += gone;
    return stopped;
}

// Along `motion`, sliding along what it meets, with ground too steep a wall. Whether something stopped it or turned it.
static bool mover_slide(mover *m, b3Vec3 *p, const b3Vec3 motion)
{
    bool met = false;
    const b3Vec3 target = b3Add(*p, motion);
    const float tolerance = B3_LINEAR_SLOP;
    for (int32_t iteration = 0; iteration < MOVER_ITERATIONS; iteration++) {
        mover_collide(m, *p);
        for (int32_t i = 0; i < m->count; i++) {
            b3Plane plane = m->planes[i].plane;
            const b3Vec3 n = level(m, plane.normal);
            const float up = up_of(m, plane.normal);
            if (up > 0 && up < m->walkable) {
                const float across = sqrtf(n.x * n.x + (m->z_up ? n.y * n.y : n.z * n.z));
                if (across > 1.0e-6f) {
                    plane.normal = m->z_up ? (b3Vec3){n.x / across, n.y / across, 0} : (b3Vec3){n.x / across, 0, n.z / across};
                    plane.offset = plane.offset / across;
                }
            }
            m->solving[i] = (b3CollisionPlane){plane, FLT_MAX, 0, true};
        }
        const b3PlaneSolverResult solved = b3SolvePlanes(b3Sub(target, *p), m->solving, m->count);
        for (int32_t i = 0; i < m->count; i++) {
            if (!(m->solving[i].push > 0 && b3Dot(m->solving[i].plane.normal, motion) < 0)) continue;
            met = true;
            m->body |= m->planes[i].dynamic;
        }
        const float fraction = mover_cast(m, *p, solved.delta);
        if (fraction < 1 && b3Dot(solved.delta, motion) > 0) met = true;
        const b3Vec3 delta = b3MulSV(fraction, solved.delta);
        *p = b3Add(*p, delta);
        if (b3LengthSquared(delta) < tolerance * tolerance) break;
    }
    return met;
}

// Whether what it stands on at `p`, after a step, is no place to stand: something higher than `highest` (the feet it
// started with and the step: its round bottom on the edge of a step too high, which it would climb a little at a
// time), or a face too steep (a ray along the touch meets a face of the touch's own normal: an edge it rests on isn't
// one, as PhysX looks at the face it touches)
static bool mover_unfit(mover *m, const b3Vec3 p, const float highest)
{
    mover_collide(m, p);
    for (int32_t i = 0; i < m->count; i++) {
        const mover_plane *touch = &m->planes[i];
        const b3Vec3 n = touch->plane.normal;
        const float up = up_of(m, n);
        if (up <= 1.0e-3f) continue; // Beside it or above it, not under it
        if (up_of(m, p) + up_of(m, touch->point) > highest) return true;
        if (up >= m->walkable) continue;
        asked a = m->a;
        a.ray = true;
        a.hit = false;
        const b3Vec3 from = b3Add(p, b3MulAdd(touch->point, m->shape.radius, n));
        b3World_CastRay(m->w->id, b3ToPos(from), b3MulSV(-2 * m->shape.radius, n), m->filter, nearest, &a);
        if (a.hit && b3Dot(a.normal, n) > 0.999f) return true;
    }
    return false;
}

// The three passes from where it is, with or without the step: where it ends, what it touched, how much of the step it
// took and whether the way down ended on something
static int32_t mover_passes(mover *m, b3Vec3 *p, const b3Vec3 motion, const float step, float *stepped, bool *landed)
{
    int32_t flags = 0;
    const float rise = up_of(m, motion);
    const float up = rise > 0 ? rise : 0;
    const float down = rise < 0 ? -rise : 0;
    const b3Vec3 side = level(m, motion);
    const float from = up_of(m, *p);
    if (up + step > 0 && mover_lift(m, p, up + step)) flags |= MOVER_ABOVE;
    const float risen = up_of(m, *p) - from;
    *stepped = risen > up ? (risen - up < step ? risen - up : step) : 0; // What of the rise was the step's
    const bool sideways = side.x != 0 || side.y != 0 || side.z != 0;
    m->body = false;
    if (mover_slide(m, p, side) && sideways) flags |= m->body && m->z_up ? MOVER_SIDES | MOVER_BODY : MOVER_SIDES;
    *landed = down + *stepped > 0 && mover_lift(m, p, -(down + *stepped));
    if (*landed && rise <= 0) flags |= MOVER_BELOW;
    return flags;
}

static bool mover_within(const purr_float3 v)
{
    return finite3(v) && b3AbsFloat(v.x) <= MOVER_FAR && b3AbsFloat(v.y) <= MOVER_FAR && b3AbsFloat(v.z) <= MOVER_FAR;
}

static float mover_size(const float x)
{
    return !(x > 0) ? 0 : x < MOVER_LARGEST ? x : MOVER_LARGEST; // NaN and below 0 are none
}

// Physics.Move: where a character whose capsule is `s` gets to from `from` along `motion`, and what it touched
// (MOVER_SIDES, MOVER_ABOVE, MOVER_BELOW and MOVER_BODY). A motion shorter than `least` doesn't move it, and a place or a motion that
// isn't a number, or is beyond MOVER_FAR, leaves it where it is, touching nothing. With no world (`stamp` 0, a match
// nothing has stepped), or with its capsule off, there's nothing to meet. `walkable` is the cosine of the slope limit, which Purr works out.
moved b3t_move_character(const int64_t stamp, const capsule *s, const purr_float3 from, const purr_float3 motion,
                         const float walkable, const float step_offset, const float skin, const float least, const bool z_up,
                         const int64_t *gone, const int32_t gone_count, const int64_t *gone_shapes,
                         const int32_t gone_shape_count, const int64_t ignore, const int64_t query_category,
                         const int64_t query_mask)
{
    moved out = {from, 0};
    if (!mover_within(from) || !mover_within(motion) || !mover_within(s->offset)) return out;
    const b3Vec3 along = vec(motion);
    const float length = b3Length(along);
    if (length < (least > 0 ? least : 0) || length == 0) return out;
    const world *w = stamp != 0 ? at(stamp) : NULL;
    if (!w || s->off) {
        out.position = float3(b3Add(vec(from), along));
        return out;
    }
    const float radius = mover_size(s->radius);
    const float half = 0.5f * mover_size(s->height) - radius;
    const float reach = half > 0 ? half : 0;
    const bool sideways = along.x != 0 || (z_up ? along.y : along.z) != 0;
    const float tallest = 2 * (radius + reach);
    const float step = !sideways ? 0 : mover_size(step_offset) < tallest ? mover_size(step_offset) : tallest;
    mover m = {.w = w,
               .a = {.ignore = ignore, .gone = gone, .gone_count = gone_count, .gone_shapes = gone_shapes,
                     .gone_shape_count = gone_shape_count},
               .filter = {.categoryBits = (uint64_t)query_category, .maskBits = (uint64_t)query_mask},
               .z_up = z_up,
               .walkable = walkable == walkable ? walkable : 1};
    m.shape = (b3Capsule){b3Sub(vec(s->offset), upward(&m, reach)), b3Add(vec(s->offset), upward(&m, reach)), radius + mover_size(skin) + B3_LINEAR_SLOP};
    const b3Vec3 start = vec(from);
    b3Vec3 p = start;
    float stepped = 0;
    bool landed = false;
    out.flags = mover_passes(&m, &p, along, step, &stepped, &landed);
    // A step that put it where it can't stand, which it would climb a step at a time: the move again without it
    const float feet = up_of(&m, start) + up_of(&m, m.shape.center1) - radius;
    if (stepped > 0 && landed && mover_unfit(&m, p, feet + step + 1.0e-4f * b3GetLengthUnitsPerMeter())) {
        p = start;
        out.flags = mover_passes(&m, &p, along, 0, &stepped, &landed);
    }
    out.position = float3(p);
    // Whatever the planes gave, a place that isn't a number never reaches the match: it stays where it was
    if (!finite3(out.position)) out = (moved){from, 0};
    return out;
}
