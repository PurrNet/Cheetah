// What a cast passes by, as its shape only rests on it. Included by bridge.c.
//
// Box2D's bodies rest with nothing between them, and its casts meet what's nearer than a slop. One that goes along a
// floor would meet the floor where it starts, and then, as a wall, each box that the floor goes on with. Unity's 2D
// bodies rest 0.015 apart, so its casts go over all of that, and meet a floor they go down to. So a cast with a skin
// goes as if it were held that far off each thing its shape rests on, and passes by what one held there wouldn't come to.
// How far it went is the whole shape's all the same.
//
// What it rests on is what the world's last step has it touching: its own body, or for a shape that code gives, one that
// it stands in and reaches as far down as. A shape that code put down flush on a floor, with no such body there, rests on
// nothing, and meets the floor as in Unity. A body's own sweep (sweep.inc) is from where code says, and a past world
// keeps no touches: there it's what the shape is flush with where it starts.

#define RESTS_APART (3.0f * B2_LINEAR_SLOP) // As far as Unity's bodies rest from each other
#define RESTS_IN (2.0f * B2_LINEAR_SLOP) // As deep as one rests in another here, under others on it

typedef struct held_off {
    b2Vec2 out; // The way out of what it rests on
    float by;
} held_off;

typedef struct held_offs {
    held_off *items;
    int32_t count, room;
} held_offs;

static PURR_THREAD_LOCAL held_offs offs; // Of this thread's last cast that met anything

typedef enum resting_kind {
    RESTS_BODY, // A body's own shape
    RESTS_GIVEN, // One that code gives
    RESTS_SWEPT, // A body's from where code says: what it starts in is the sweep's to say
    RESTS_PAST, // One in a past world, whose `offs` are found before the cast (rests_past)
} resting_kind;

typedef struct resting {
    b2ShapeProxy shape; // Around where the cast starts
    b2Vec2 from, way;
    resting_kind kind;
    b2BodyId body; // The shape's own, of a RESTS_BODY and a RESTS_SWEPT
    b2QueryFilter filter; // What a RESTS_SWEPT meets
    bool found; // Whether `offs` is this cast's: only one that meets something asks
    bool placed; // ...and `start`, the shape where the cast starts
    worldly start;
} resting;

static const worldly *cast_start(resting *r)
{
    if (!r->placed) r->start = worldly_cast(&r->shape, r->from, 0.0f);
    r->placed = true;
    return &r->start;
}

static bool hidden_shape(const b2ShapeId shape)
{
    return hidden(body_handle(b2Shape_GetBody(shape)), shape_handle(shape));
}

// The way out of `b` for `a`, and how far apart they are: less than nothing for as deep as one is in the other
static bool way_out(const worldly *a, const worldly *b, b2Vec2 *out, float *distance)
{
    if (a->kind < 0 || b->kind < 0) return false;
    separation s = {0};
    if (!overlap_of(a, b, &s)) { // Which says of two that are near each other too
        const b2ShapeProxy ours = proxy_of(a), theirs = proxy_of(b);
        const b2DistanceOutput found = gap(&ours, &theirs);
        if (!(found.distance > 0.0f)) return false;
        apart_of(a, b, &found, &s);
    }
    *out = s.overlapped ? (b2Vec2){-s.normal.x, -s.normal.y} : (b2Vec2){s.normal.x, s.normal.y};
    *distance = s.distance;
    return true;
}

// `a` rests on `b` where they're about flush: held off it until they're `apart`
static void hold_off(const b2Vec2 out, const float distance, const float apart)
{
    if (distance < -RESTS_IN || distance >= apart) return;
    const float by = apart - distance;
    for (int32_t i = 0; i < offs.count; i++) {
        if (offs.items[i].out.x != out.x || offs.items[i].out.y != out.y) continue;
        offs.items[i].by = b2MaxFloat(offs.items[i].by, by);
        return;
    }
    if (offs.count == offs.room) {
        const int32_t more = offs.room == 0 ? 16 : offs.room * 2;
        offs.items = purr_realloc(offs.items, (size_t)offs.room * sizeof *offs.items, (size_t)more * sizeof *offs.items);
        offs.room = more;
    }
    offs.items[offs.count++] = (held_off){out, by};
}

// How far a shape reaches along a way
static float reach_along(const b2ShapeProxy *shape, const b2Vec2 way)
{
    float most = b2Dot(shape->points[0], way);
    for (int i = 1; i < shape->count; i++) most = b2MaxFloat(most, b2Dot(shape->points[i], way));
    return most + shape->radius;
}

// What the last step has a body touching; for a `given` shape, only where that reaches as far as the body's own shape does
static void hold_off_touched(const b2BodyId body, const b2ShapeProxy *given)
{
    const int most = b2Body_GetContactCapacity(body);
    if (most == 0) return;
    b2ContactData few[8];
    b2ContactData *touches = most <= 8 ? few : purr_alloc((size_t)most * sizeof *touches);
    const int count = b2Body_GetContactData(body, touches, most);
    for (int i = 0; i < count; i++) {
        if (touches[i].manifold.pointCount == 0) continue;
        const bool first = B2_ID_EQUALS(b2Shape_GetBody(touches[i].shapeIdA), body);
        const b2ShapeId own = first ? touches[i].shapeIdA : touches[i].shapeIdB, other = first ? touches[i].shapeIdB : touches[i].shapeIdA;
        if (hidden_shape(own) || hidden_shape(other)) continue;
        const worldly mine = worldly_of(own, 0.0f), theirs = worldly_of(other, 0.0f);
        b2Vec2 out;
        float distance;
        if (!way_out(&mine, &theirs, &out, &distance)) continue;
        if (given) {
            const b2ShapeProxy shape = proxy_of(&mine);
            if (b2AbsFloat(reach_along(&shape, b2Neg(out)) - reach_along(given, b2Neg(out))) > B2_LINEAR_SLOP) continue;
        }
        hold_off(out, distance, RESTS_APART);
    }
    if (touches != few) free(touches);
}

typedef struct standing {
    const worldly *shape;
    b2ShapeProxy around; // ...as Box2D's distance sees it
    const resting *of;
} standing;

// A shape where the cast starts: one of a body that the given shape stands in
static bool standing_in(const b2ShapeId shape, void *context)
{
    const standing *s = context;
    const b2BodyId body = b2Shape_GetBody(shape);
    if (b2Body_GetType(body) == b2_staticBody || b2Shape_IsSensor(shape) || hidden_shape(shape)) return true;
    const worldly theirs = worldly_of(shape, 0.0f);
    b2Vec2 out;
    float distance;
    if (way_out(s->shape, &theirs, &out, &distance) && distance < -RESTS_IN) hold_off_touched(body, &s->around);
    return true;
}

// ...one that a swept shape is flush with, which needs to be held off no further than a cast meets at
static bool standing_on(const b2ShapeId shape, void *context)
{
    const standing *s = context;
    if (B2_ID_EQUALS(b2Shape_GetBody(shape), s->of->body) || b2Shape_IsSensor(shape) || hidden_shape(shape)) return true;
    const worldly theirs = worldly_of(shape, 0.0f);
    b2Vec2 out;
    float distance;
    if (way_out(s->shape, &theirs, &out, &distance) && distance <= B2_LINEAR_SLOP) hold_off(out, distance, 2.0f * B2_LINEAR_SLOP);
    return true;
}

static void find_offs(resting *r)
{
    r->found = true;
    offs.count = 0;
    if (r->kind == RESTS_BODY) {
        hold_off_touched(r->body, NULL);
        return;
    }
    standing s = {.shape = cast_start(r), .of = r};
    if (s.shape->kind < 0) return;
    s.around = proxy_of(s.shape);
    const b2QueryFilter every = {UINT64_MAX, UINT64_MAX};
    const b2Vec2 right = {1.0f, 0.0f}, up = {0.0f, 1.0f}, slop = {B2_LINEAR_SLOP, B2_LINEAR_SLOP};
    const b2AABB box = {b2Sub((b2Vec2){-reach_along(&s.around, b2Neg(right)), -reach_along(&s.around, b2Neg(up))}, slop),
                        b2Add((b2Vec2){reach_along(&s.around, right), reach_along(&s.around, up)}, slop)};
    if (r->kind == RESTS_GIVEN) b2World_OverlapAABB(asked->id, b2ToPos(b2Vec2_zero), box, every, standing_in, &s);
    else b2World_OverlapAABB(asked->id, b2ToPos(b2Vec2_zero), box, r->filter, standing_on, &s);
}

// Whether the cast goes past `other`, which its shape comes to `fraction` of the way on, for only resting on something.
// Where it starts in it and doesn't, `normal` is the way out of it, as Unity's is
static bool rests_on(resting *r, const worldly *other, const float fraction, b2Vec2 *normal)
{
    if (other->kind < 0 || (r->kind == RESTS_SWEPT && fraction == 0.0f)) return false;
    const float length = b2Length(r->way);
    const b2Vec2 along = length > 0.0f ? b2MulSV(1.0f / length, r->way) : b2Vec2_zero;
    if (fraction == 0.0f) {
        float distance;
        if (!way_out(cast_start(r), other, normal, &distance) && length > 0.0f) *normal = b2Neg(along); // The two say no way out
    }
    if (!r->found) find_offs(r);
    const b2ShapeProxy theirs = proxy_of(other);
    for (int32_t i = 0; i < offs.count; i++) {
        // As far as the whole shape goes, for one that's held back from it too
        const float back = b2MaxFloat(-b2Dot(offs.items[i].out, along), 0.0f) * offs.items[i].by;
        const b2ShapeCastPairInput input = {.proxyA = theirs, .proxyB = r->shape,
            .transform = {b2MulAdd(r->from, offs.items[i].by, offs.items[i].out), b2Rot_identity},
            .translationB = b2MulSV(length + back + B2_LINEAR_SLOP, along), .maxFraction = 1.0f};
        if (!b2ShapeCast(&input).hit) return true;
    }
    return false;
}

static bool rests_on_shape(resting *r, const b2ShapeId shape, const float fraction, b2Vec2 *normal)
{
    const worldly other = worldly_of(shape, 0.0f);
    return rests_on(r, &other, fraction, normal);
}
