// A character moved by code (box3d.purr, CharacterController and Physics.Move; Unity's CharacterController.Move):
// an upright capsule taken along a motion through C's world as it was after the last step, in the three passes
// PhysX's character controller makes, over Box3D's mover (b3World_CollideMover, b3World_CastMover).
// Included by bridge.c with the other questions of the world.
//
// - Up: the motion's rise, and the step offset where it goes sideways (none where it doesn't, as PhysX's: a body that
//   comes at one standing isn't climbed), as one sweep. What stops it is Above.
// - Sideways, at that height: collide, solve and cast, as Box2D's sample mover does, until it's there or stuck. Ground
//   steeper than the slope limit is a wall here: its plane is laid upright, so the capsule isn't pushed up it. What
//   stops it or turns it is Sides. With no sideways motion it's only pushed out of what it's in. What stands still in its
//   skin holds it where it is and never pushes it out, as PhysX's: else it would go back and forth where it's stopped.
// - Down: the motion's fall and the step taken, as one sweep, that slides down nothing. What stops it is Below, where
//   the motion doesn't rise. A step that left it standing on something higher than the step offset above its feet,
//   or on a face too steep, is undone: the move again without it. So is one that lifted its head into something it
//   goes farther under without, as a door. Where that way, with no step, its round bottom slid up an edge higher than the
//   step offset (any, with none), it's made a last time with whatever is under it a wall.
// - With z up, ground too steep isn't stood on, as in Unreal: it slides down that.
// - Where that gets it nowhere, it goes sideways without the skin, as far as leaves it the skin ahead along its way: a
//   corridor or a door it fits in with less than two skins to spare lets it by, and it comes as far into a corner, as PhysX's.
//
// The capsule is the entity's Capsule, upright whatever its rotation, grown by the skin width (and Box3D's slop, which
// its mover keeps out of what it touches: the capsule rests the skin width from what it stands on). Its own body,
// sensors, and what's destroyed and not yet removed are passed by. A dynamic body stops it and never pushes it, as
// PhysX's keeps it out of static and kinematic ones alone: one in its skin (a box resting on its head) holds it from
// going deeper, and its own body is what moves the box. Planes are taken in the order of their shapes'
// handles, whatever order the tree gives them. Held to an upright plane (`across`, its normal), it goes along that plane
// alone, and what it meets is laid into it, as Unreal's Constrain to Plane has a movement: a wall that stands askew stops
// it, and one that faces straight across is passed along. One thread asks it at a time per character, and many at once.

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
    bool still;    // A static body's
    b3Plane plane;
    b3Vec3 point; // Where on the shape it touches, from the mover's place
} mover_plane;

typedef struct mover {
    const world *w;
    asked a; // What's passed by: its own body, sensors, what's gone
    b3QueryFilter filter;
    b3Capsule shape; // Around its place, grown by the skin
    float skin;      // How much of its radius is that
    float step;      // The step offset, no more than it's tall
    b3Vec3 start;    // Where the move began
    bool z_up;       // Up is +z, and +y where not
    b3Vec3 across;   // The normal of the upright plane it's held to, or zero
    float walkable;  // The cosine of the slope limit: ground whose normal is less up than this is too steep
    bool flat;       // On its sides, whatever is under it is a wall
    bool slopes;     // ...and nothing is: it slides along the ground as it lies
    bool bare;       // ...and it's without its skin
    bool pushed;     // What moves and isn't dynamic pushed it on its sides
    bool moving;     // What stopped it on its sides, or turned it, isn't static
    bool under;      // Something over it was in its way on its sides
    bool body;       // What stopped it on its sides, or turned it, is a dynamic body
    mover_plane planes[MOVER_PLANES];
    int32_t count;
    b3CollisionPlane solving[MOVER_PLANES];
    float skins[MOVER_PLANES]; // How much of each one's offset is skin it could do without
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

static bool is_held(const mover *m)
{
    return m->across.x != 0 || m->across.y != 0 || m->across.z != 0;
}

// Each plane a shape gives, kept in the order of (shape, index); where there are more than room, the last in that
// order are the ones left out
static bool mover_gather(const b3ShapeId shape, const b3PlaneResult *planes, const int count, void *context)
{
    mover *m = context;
    if (passed(&m->a, shape)) return true;
    const int64_t named = handle(shape.index1, shape.generation);
    const b3BodyType type = b3Body_GetType(b3Shape_GetBody(shape));
    const bool dynamic = type == b3_dynamicBody;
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
        m->planes[at] = (mover_plane){named, i, dynamic, type == b3_staticBody, plane, planes[i].point};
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
        float bound = (plane.offset - B3_LINEAR_SLOP) / up;
        // What stands still over it in its skin holds it, and doesn't press it down. So does ground too steep, which would lift
        // it up its face
        if (m->planes[i].still && (rise > 0 ? bound < 0 : bound > 0 && up < m->walkable)) {
            const float bare = (plane.offset - m->skin - B3_LINEAR_SLOP) / up;
            bound = rise > 0 ? b3MinFloat(bare, 0) : b3MaxFloat(bare, 0);
        }
        if (rise > 0 ? bound < y : bound > y) {
            y = bound;
            stopped = true;
        }
    }
    if (rise > 0 ? y < 0 : y > 0) {
        // Pushed back out: no farther than what's on that side lets it without its skin
        for (int32_t i = 0; i < m->count; i++) {
            const b3Plane plane = m->planes[i].plane;
            const float up = up_of(m, plane.normal);
            if (y > 0 ? up > -1.0e-3f : up < 1.0e-3f) continue;
            const float room = (plane.offset - m->skin - B3_LINEAR_SLOP) / up;
            if (y > 0 ? room < y : room > y) y = (y > 0 ? room > 0 : room < 0) ? room : 0;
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

// Whether no place keeps its skin from all of what it meets, as between two walls: what `delta`, the planes' own answer,
// leaves it in
static bool mover_wedged(const mover *m, const b3Vec3 delta)
{
    for (int32_t i = 0; i < m->count && m->skin > 0; i++) {
        const b3CollisionPlane *plane = &m->solving[i];
        if (plane->pushLimit > 0 && b3PlaneSeparation(plane->plane, delta) < -3 * B3_LINEAR_SLOP) return true;
    }
    return false;
}

// How much of its skin it has lost to what stands still: beside it and over it, or to the ground, where something over it has it
// in its skin too. 0 for none, and 1 where it's as close as it gets.
static float mover_lost(const mover *m, const bool ground)
{
    float in = 0;
    bool pressed = !ground;
    for (int32_t i = 0; i < m->count && m->skin > 0 && !m->bare; i++) {
        const float up = up_of(m, m->planes[i].plane.normal);
        const float deep = m->planes[i].plane.offset - B3_LINEAR_SLOP;
        if (!m->planes[i].still) continue;
        if (up < -1.0e-3f && deep > 0.5f * B3_LINEAR_SLOP) pressed = true;
        if (up < (m->slopes ? 1.0e-3f : m->walkable) ? !ground : ground) in = b3MaxFloat(in, deep / m->skin);
    }
    return !pressed ? 0 : in < 1 ? in : 1;
}

// How far it gets of `way` past the planes, as b3SolvePlanes. That stops where it's out by no more than the slop, which would take
// it a little deeper each tick into a gap it doesn't fit: where it's in none of them, it's worked out to the end.
static b3Vec3 mover_solve(mover *m, const b3Vec3 way)
{
    bool in = false;
    for (int32_t i = 0; i < m->count; i++) in |= m->solving[i].plane.offset > 1.01f * B3_LINEAR_SLOP;
    b3Vec3 delta = way;
    for (int32_t sweep = 0; sweep < (in ? 20 : 200); sweep++) {
        float most = 0;
        for (int32_t i = 0; i < m->count; i++) {
            b3CollisionPlane *plane = &m->solving[i];
            const float before = plane->push;
            plane->push = b3ClampFloat(before - b3PlaneSeparation(plane->plane, delta) - B3_LINEAR_SLOP, 0, plane->pushLimit);
            delta = b3MulAdd(delta, plane->push - before, plane->plane.normal);
            most = b3MaxFloat(most, b3AbsFloat(plane->push - before));
        }
        if (most < 1.0e-2f * B3_LINEAR_SLOP) break;
    }
    return delta;
}

// Along `motion`, sliding along what it meets, with ground too steep a wall. Whether something stopped it or turned it.
static bool mover_slide(mover *m, b3Vec3 *p, const b3Vec3 motion)
{
    bool met = false;
    const b3Vec3 target = b3Add(*p, motion);
    const float tolerance = B3_LINEAR_SLOP;
    const bool rests = motion.x == 0 && motion.y == 0 && motion.z == 0;
    float lost = 0, sunk = 0;
    for (int32_t iteration = 0; iteration < MOVER_ITERATIONS; iteration++) {
        mover_collide(m, *p);
        if (iteration == 0) lost = mover_lost(m, false), sunk = mover_lost(m, true);
        for (int32_t i = 0; i < m->count; i++) {
            b3Plane plane = m->planes[i].plane;
            const b3Vec3 n = level(m, plane.normal);
            const float up = up_of(m, plane.normal);
            float skin = m->planes[i].dynamic ? 0 : m->skin;
            bool ground = up > 0;
            if (up > 0 && !m->slopes && (m->flat || up < m->walkable)) {
                const float across = sqrtf(n.x * n.x + (m->z_up ? n.y * n.y : n.z * n.z));
                if (across > 1.0e-6f) {
                    plane.normal = m->z_up ? (b3Vec3){n.x / across, n.y / across, 0} : (b3Vec3){n.x / across, 0, n.z / across};
                    plane.offset = (plane.offset - B3_LINEAR_SLOP) / across + B3_LINEAR_SLOP; // The slop is how near it comes
                    skin /= across;
                    ground = false;
                }
            }
            float most = FLT_MAX;
            if (is_held(m)) {
                const b3Vec3 in = b3MulSub(plane.normal, b3Dot(plane.normal, m->across), m->across);
                const float along = b3Length(in);
                if (along > 1.0e-3f) plane = (b3Plane){b3MulSV(1 / along, in), plane.offset / along}, skin /= along;
                else most = 0; // It faces across: nothing it could push the character is in the plane
            }
            // What stands still in its skin holds it where it is and doesn't throw it out, as PhysX's does: a move aside would hop
            // from a corner, and a fall between two moves into a doorway take it back out. What moves pushes it on, a skin ahead.
            if (m->planes[i].still) {
                const float less = rests ? skin : (ground ? sunk : lost) * skin;
                plane.offset -= less;
                skin -= less;
            }
            m->skins[i] = m->bare ? 0 : skin;
            m->solving[i] = (b3CollisionPlane){plane, most, 0, true};
        }
        b3Vec3 slid = mover_solve(m, b3Sub(target, *p));
        if (mover_wedged(m, slid)) {
            for (int32_t i = 0; i < m->count; i++) {
                m->solving[i].plane.offset -= m->skins[i];
                m->solving[i].push = 0;
            }
            slid = mover_solve(m, b3Sub(target, *p));
        }
        for (int32_t i = 0; i < m->count; i++) {
            m->pushed |= m->solving[i].push > 0 && !m->planes[i].still && !m->planes[i].dynamic;
            if (!(m->solving[i].push > 0 && b3Dot(m->solving[i].plane.normal, motion) < 0)) continue;
            met = true;
            m->under |= up_of(m, m->planes[i].plane.normal) < -1.0e-3f;
            m->body |= m->planes[i].dynamic;
            m->moving |= !m->planes[i].still;
        }
        const float fraction = mover_cast(m, *p, slid);
        if (fraction < 1 && b3Dot(slid, motion) > 0) met = true;
        b3Vec3 delta = b3MulSV(fraction, slid);
        if (is_held(m)) delta = b3MulSub(delta, b3Dot(delta, m->across), m->across); // What rounding left of it
        *p = b3Add(*p, delta);
        if (b3LengthSquared(delta) < tolerance * tolerance) break;
    }
    return met;
}

// How high its feet are at `p`: its capsule's, with no skin
static float mover_feet(const mover *m, const b3Vec3 p)
{
    return up_of(m, p) + up_of(m, m->shape.center1) - (m->shape.radius - m->skin - B3_LINEAR_SLOP);
}

// Whether what it touches at `touch`, from `p`, is a face of the touch's own normal, and no edge
static bool mover_face(const mover *m, const b3Vec3 p, const mover_plane *touch)
{
    asked a = m->a;
    a.ray = true;
    a.hit = false;
    const b3Vec3 n = touch->plane.normal;
    const b3Vec3 from = b3Add(p, b3MulAdd(touch->point, m->shape.radius, n));
    b3World_CastRay(m->w->id, b3ToPos(from), b3MulSV(-2 * m->shape.radius, n), m->filter, nearest, &a);
    return a.hit && b3Dot(a.normal, n) > 0.999f;
}

// Whether a hull that is no box has a face it can stand on whose plane passes the touch by a hundredth of the hull's size, or
// 1 cm: what Unreal's sweep says it met there (FConvex::FindMostOpposingFace), so that it steps onto a pipe or a rock by a side
// too steep where the next one isn't
static bool mover_hull_stands(const mover *m, const b3Vec3 p, const mover_plane *touch)
{
    const b3ShapeId shape = shape_of(m->w, touch->shape);
    if (b3Shape_GetType(shape) != b3_hullShape) return false;
    const b3HullData *hull = b3Shape_GetHull(shape);
    if (hull->vertexCount == 8 && hull->faceCount == 6) return false;
    const b3Vec3 size = b3Sub(hull->aabb.upperBound, hull->aabb.lowerBound);
    const float cm = 2 * B3_LINEAR_SLOP;
    const float near = b3MaxFloat(cm, 0.01f * b3MaxFloat(size.x, b3MaxFloat(size.y, size.z)));
    const b3WorldTransform pose = b3Body_GetTransform(b3Shape_GetBody(shape));
    const b3Vec3 at = b3InvTransformWorldPoint(pose, b3ToPos(b3Add(p, touch->point)));
    const b3Vec3 up = b3InvRotateVector(pose.q, upward(m, 1));
    const b3Plane *planes = b3GetHullPlanes(hull);
    for (int32_t i = 0; i < hull->faceCount; i++) {
        if (b3Dot(planes[i].normal, up) >= m->walkable && b3AbsFloat(b3PlaneSeparation(planes[i], at)) < near) return true;
    }
    return false;
}

// Whether what it touches at `touch`, from `p`, is ground it can stand on: at an edge, that's what lies behind it
static bool mover_stands(const mover *m, const b3Vec3 p, const mover_plane *touch)
{
    const b3Vec3 n = touch->plane.normal;
    if (up_of(m, n) >= m->walkable) return true;
    if (mover_hull_stands(m, p, touch)) return true;
    if (mover_face(m, p, touch)) return false;
    const b3Vec3 back = level(m, n);
    const float across = b3Length(back);
    if (across < 1.0e-3f) return true;
    const float aside = 4 * B3_LINEAR_SLOP;
    asked a = m->a;
    a.ray = true;
    a.hit = false;
    const b3Vec3 behind = b3Add(b3MulAdd(b3Add(p, touch->point), -aside / across, back), upward(m, 2 * aside));
    b3World_CastRay(m->w->id, b3ToPos(behind), upward(m, -4 * aside), m->filter, nearest, &a);
    return a.hit && up_of(m, a.normal) >= m->walkable;
}

// Whether what it stands on at `p`, after a step, is no place to stand: something higher than `highest` (the feet it
// started with and the step: its round bottom on the edge of a step too high, which it would climb a little at a
// time), or a face too steep (an edge it rests on isn't one, as PhysX looks at the face it touches)
static bool mover_unfit(mover *m, const b3Vec3 p, const float highest)
{
    mover_collide(m, p);
    for (int32_t i = 0; i < m->count; i++) {
        const mover_plane *touch = &m->planes[i];
        const b3Vec3 n = touch->plane.normal;
        const float up = up_of(m, n);
        if (up <= 1.0e-3f) continue; // Beside it or above it, not under it
        if (up_of(m, p) + up_of(m, touch->point) > highest) return true;
        if (up < m->walkable && (m->z_up ? !mover_stands(m, p, touch) : mover_face(m, p, touch))) return true;
    }
    return false;
}

// The three passes from where it is, with or without the step: where it ends, what it touched, how much of the step it
// took and whether the way down ended on something. `bare`, it goes sideways without its skin.
static int32_t mover_passes(mover *m, b3Vec3 *p, const b3Vec3 motion, const float step, const bool bare, float *stepped, bool *landed)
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
    m->body = m->under = m->moving = false;
    const float skin = bare ? m->skin : 0;
    m->bare = bare;
    m->shape.radius -= skin;
    if (mover_slide(m, p, side) && sideways) flags |= m->body && m->z_up ? MOVER_SIDES | MOVER_BODY : MOVER_SIDES;
    m->shape.radius += skin;
    m->bare = false;
    *landed = down + *stepped > 0 && mover_lift(m, p, -(down + *stepped));
    if (*landed && rise <= 0) flags |= MOVER_BELOW;
    return flags;
}

// Whether what it stands on at `p` is an edge above `highest` (the feet it started with and the step), which its round
// bottom slid up: just before it, on the side it leans to, there's no ground as near below as a step or a slope it walks
// up has it.
static bool mover_edge(mover *m, const b3Vec3 p, const float highest)
{
    const float aside = 4 * B3_LINEAR_SLOP;
    const float steepest = m->walkable > 0.1f ? sqrtf(1 - m->walkable * m->walkable) / m->walkable : 10;
    mover_collide(m, p);
    for (int32_t i = 0; i < m->count; i++) {
        const b3Vec3 n = m->planes[i].plane.normal;
        const b3Vec3 back = level(m, n);
        const float across = b3Length(back);
        if (up_of(m, n) < m->walkable || across < 1.0e-3f) continue;
        const b3Vec3 touch = b3Add(p, m->planes[i].point);
        if (up_of(m, touch) <= highest) continue;
        asked a = m->a;
        a.ray = true;
        a.hit = false;
        const b3Vec3 before = b3Add(b3MulAdd(touch, aside / across, back), upward(m, aside));
        b3World_CastRay(m->w->id, b3ToPos(before), upward(m, -(aside + m->step + aside * steepest + B3_LINEAR_SLOP)), m->filter, nearest, &a);
        if (!a.hit && !mover_face(m, p, &m->planes[i])) return true;
    }
    return false;
}

// The passes without the step, which go up no edge that's higher than it
static int32_t mover_low(mover *m, b3Vec3 *p, const b3Vec3 motion, const bool bare)
{
    const b3Vec3 start = *p;
    float stepped = 0;
    bool landed = false;
    const int32_t flags = mover_passes(m, p, motion, 0, bare, &stepped, &landed);
    if (!landed || up_of(m, *p) < up_of(m, start) + 0.5f * B3_LINEAR_SLOP) return flags;
    if (!mover_edge(m, *p, mover_feet(m, start) + m->step + 1.0e-4f * b3GetLengthUnitsPerMeter())) return flags;
    *p = start;
    if (bare) return flags; // It gets nowhere without its skin
    m->flat = true;
    const int32_t stopped = mover_passes(m, p, motion, 0, bare, &stepped, &landed);
    m->flat = false;
    return stopped;
}

// The passes from `p`, and again without the step where that put it where it can't stand, which it would climb a step at a
// time, or where something met it at the step's height and it gets farther without: the head of a door it fits in as it is
static int32_t mover_steps(mover *m, b3Vec3 *p, const b3Vec3 motion, const float step, const bool bare)
{
    if (step == 0) return mover_low(m, p, motion, bare);
    const b3Vec3 start = *p;
    float stepped = 0;
    bool landed = false;
    int32_t flags = mover_passes(m, p, motion, step, bare, &stepped, &landed);
    if (!(stepped > 0 && landed && mover_unfit(m, *p, mover_feet(m, start) + step + 1.0e-4f * b3GetLengthUnitsPerMeter()))) {
        if (stepped == 0 || !m->under) return flags;
        const b3Vec3 side = level(m, motion);
        const float went = b3Dot(b3Sub(*p, start), side);
        if (went >= b3LengthSquared(side)) return flags;
        b3Vec3 q = start;
        const bool body = m->body;
        const int32_t low = mover_low(m, &q, motion, bare);
        if (b3Dot(b3Sub(q, start), side) > went + B3_LINEAR_SLOP * b3Length(side)) {
            *p = q;
            flags = low;
        } else {
            m->body = body;
        }
        return flags;
    }
    *p = start;
    return mover_low(m, p, motion, bare);
}

// Where the skin alone stopped it: the move without it, sideways, as far as leaves it the skin ahead, along its way. So it comes
// into a door it only just fits, and into a corner or to the foot of a slope too steep as far as PhysX's does, which keeps its skin
// ahead and none aside. There mover_slide holds it. So too where the skin threw it on farther than it was to go, as at the end of
// a corridor it only just fits in.
static void mover_squeeze(mover *m, b3Vec3 *p, const b3Vec3 motion, const float step, int32_t *flags)
{
    const b3Vec3 side = level(m, motion);
    const float length = b3Length(side);
    if (m->skin == 0 || length == 0) return;
    const b3Vec3 ahead = b3MulSV(1 / length, side);
    const float went = b3Dot(b3Sub(*p, m->start), ahead);
    const bool thrown = went > length + B3_LINEAR_SLOP && !m->pushed;
    if (went > 0.1f * length && !thrown) return;
    if (m->moving && !thrown) return; // In the skin of what moves it would be pushed back out
    // Unreal's keeps no skin at all: a little farther would only show as a jerk of what already stands
    const float least = m->z_up ? 0.5f * m->skin : B3_LINEAR_SLOP;
    float room = thrown ? length : went, up = step;
    for (int32_t i = 0; i < 2 && !thrown && room < length; i++) {
        if (i == 1 && step == 0) break;
        b3Vec3 q = m->start;
        mover_steps(m, &q, b3MulAdd(motion, 2.5f * m->skin, ahead), i == 0 ? step : 0, true); // The step may be what lifts its head into a door
        const float reach = b3Dot(b3Sub(q, m->start), ahead) - m->skin;
        if (reach <= room + least) continue;
        room = reach;
        up = i == 0 ? step : 0;
    }
    if (room > length) room = length;
    const b3Vec3 rise = b3Sub(motion, side);
    if (thrown || room > (went > 0 ? went : 0) + least) {
        b3Vec3 q = m->start;
        const int32_t touched = mover_steps(m, &q, b3MulAdd(rise, room, ahead), up, true);
        if (b3Dot(b3Sub(q, m->start), ahead) >= 0.5f * room) {
            *p = q;
            *flags = room < length ? touched | (*flags & (MOVER_SIDES | MOVER_BODY)) : touched;
            return;
        }
    }
}

// Where it ended on ground too steep to stand on, and on nothing else: down that with what's left of its way, or of its
// fall alone where that would take it up. What it touched then: ground it can stand on at the foot, or a ditch between
// two such, which it stands in, as Unreal's does.
static int32_t mover_slip(mover *m, b3Vec3 *p, const b3Vec3 motion, const int32_t flags)
{
    bool steep = false;
    mover_collide(m, *p);
    for (int32_t i = 0; i < m->count; i++) {
        if (up_of(m, m->planes[i].plane.normal) <= 1.0e-3f) continue;
        if (mover_stands(m, *p, &m->planes[i])) return flags;
        steep = true;
    }
    if (!steep) return flags;
    const b3Vec3 stood = *p;
    b3Vec3 q = m->start;
    m->slopes = true;
    if (m->step == 0) mover_slide(m, &q, motion);
    if (m->step != 0 || up_of(m, q) > up_of(m, m->start)) {
        q = stood;
        const float rest = up_of(m, stood) - up_of(m, m->start) - up_of(m, motion);
        if (rest > 0) mover_slide(m, &q, upward(m, -rest));
    }
    m->slopes = false;
    *p = q;
    bool stands = false;
    mover_collide(m, q);
    for (int32_t i = 0; i < m->count && !stands; i++) {
        const b3Vec3 n = m->planes[i].plane.normal;
        if (up_of(m, n) <= 1.0e-3f) continue;
        stands = up_of(m, n) >= m->walkable;
        for (int32_t k = 0; k < i && !stands && up_of(m, stood) - up_of(m, q) < B3_LINEAR_SLOP; k++)
            stands = up_of(m, m->planes[k].plane.normal) > 1.0e-3f && b3Dot(level(m, n), level(m, m->planes[k].plane.normal)) < 0;
    }
    // Off the foot of a pipe onto the floor, no shorter than its way: nothing stopped it
    const b3Vec3 side = level(m, motion);
    if (stands && m->step != 0 && b3Dot(b3Sub(q, m->start), side) >= b3LengthSquared(side)) return flags;
    return stands ? flags | MOVER_SIDES : (flags & ~MOVER_BELOW) | MOVER_SIDES;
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
// nothing has stepped), or with its capsule off, there's nothing to meet. `held` is the normal of the upright plane it
// keeps to, its part up passed by, and none where that's nothing. `walkable` is the cosine of the slope limit, which Purr works out.
moved b3t_move_character(const int64_t stamp, const capsule *s, const purr_float3 from, const purr_float3 motion,
                         const float walkable, const float step_offset, const float skin, const float least, const bool z_up,
                         const purr_float3 held,
                         const int64_t *gone, const int32_t gone_count, const int64_t *gone_shapes,
                         const int32_t gone_shape_count, const int64_t ignore, const int64_t query_category,
                         const int64_t query_mask)
{
    moved out = {from, 0};
    if (!mover_within(from) || !mover_within(motion) || !mover_within(s->offset)) return out;
    b3Vec3 along = vec(motion);
    b3Vec3 across = {0, 0, 0};
    if (mover_within(held)) {
        const b3Vec3 flat = {held.x, z_up ? held.y : 0, z_up ? 0 : held.z};
        const float size = b3Length(flat);
        if (size > 0) {
            across = b3MulSV(1 / size, flat);
            along = b3MulSub(along, b3Dot(along, across), across);
        }
    }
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
               .across = across,
               .skin = mover_size(skin),
               .step = step,
               .start = vec(from),
               .walkable = walkable == walkable ? walkable : 1};
    m.shape = (b3Capsule){b3Sub(vec(s->offset), upward(&m, reach)), b3Add(vec(s->offset), upward(&m, reach)), radius + m.skin + B3_LINEAR_SLOP};
    b3Vec3 p = m.start;
    out.flags = mover_steps(&m, &p, along, step, false);
    mover_squeeze(&m, &p, along, step, &out.flags);
    if (z_up && (out.flags & MOVER_BELOW) != 0) out.flags = mover_slip(&m, &p, along, out.flags);
    out.position = float3(p);
    // Whatever the planes gave, a place that isn't a number never reaches the match: it stays where it was
    if (!finite3(out.position)) out = (moved){from, 0};
    return out;
}
