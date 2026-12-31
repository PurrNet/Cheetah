// What the tick's step says started touching and stopped, and what met fast. Included by bridge.c.
//
// Box3D says each for a pair of its shapes, and so does the match. With Physics.touchesPerBody it says it for each pair of
// bodies, whatever colliders they have, for a host whose engine does: they start touching as the first pair of their
// shapes does, and stop as the last one does. Their sensors' touches are told apart from the solid ones. Which pairs
// touch after the step is in Box3D's world, so nothing is kept to tell the first and the last by, and a rollback has
// nothing to put back.

static int by_first(const void *a, const void *b)
{
    const int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
    return (x > y) - (x < y);
}

// The shapes the tick took off their bodies, by their handles, for as many events as name one
static void parteds_order(void)
{
    if (!parteds_sorted && parted_count > 1) qsort(parteds, (size_t)parted_count, sizeof *parteds, by_first);
    parteds_sorted = true;
}

static const parted *parted_of(const int64_t shape)
{
    return parted_count ? bsearch(&shape, parteds, (size_t)parted_count, sizeof *parteds, by_first) : NULL;
}

// The bodies that go in this tick, whose shapes the step's events still name: which each was on
static void part_body(const b3BodyId id)
{
    const b3World *in = b3GetWorld(id.world0);
    const int64_t body = handle(id.index1, id.generation);
    for (int k = b3Array_Get(in->bodies, id.index1 - 1)->headShapeId; k != B3_NULL_INDEX; k = b3Array_Get(in->shapes, k)->nextShapeId) {
        parteds = grown(parteds, parted_count, &parted_room, sizeof *parteds);
        parteds[parted_count++] = (parted){handle(k + 1, b3Array_Get(in->shapes, k)->generation), body, 0};
    }
}

// Whose body a shape is on, with the shape itself, or 0 for both when it's
// gone with its body: its entity was destroyed, and what it touched parts from
// no entity. A shape that went by itself this tick, a part's, was on a body
// that's still there: the body is said, and no shape, or the one its collider has now where it was made again.
static void owner_of(const b3ShapeId shape, int64_t *body, int64_t *of_shape)
{
    *body = 0;
    *of_shape = 0;
    const int64_t named = handle(shape.index1, shape.generation);
    if (b3Shape_IsValid(shape)) {
        const b3BodyId id = b3Shape_GetBody(shape);
        *body = handle(id.index1, id.generation);
        *of_shape = named;
        return;
    }
    const parted *was = parted_of(named);
    if (!was || !b3Body_IsValid(body_of(active, was->body))) return;
    *body = was->body;
    if (was->becomes && b3Shape_IsValid(shape_of(active, was->becomes))) *of_shape = was->becomes;
}

static void add_touch(const b3ShapeId a, const b3ShapeId b, const bool began, const bool sensor)
{
    touches = grown(touches, touch_count, &touch_room, sizeof *touches);
    touch *t = &touches[touch_count++];
    memset(t, 0, sizeof *t);
    owner_of(a, &t->a, &t->shape_a);
    owner_of(b, &t->b, &t->shape_b);
    t->began = began;
    t->sensor = sensor;
}

static bool same_shapes(const b3ShapeId a, const b3ShapeId b, const b3ShapeId c, const b3ShapeId d)
{
    return (B3_ID_EQUALS(a, c) && B3_ID_EQUALS(b, d)) || (B3_ID_EQUALS(a, d) && B3_ID_EQUALS(b, c));
}

// The body a shape is on, or was until this tick; the shape itself where nothing says
static int64_t body_told(const b3ShapeId shape)
{
    if (b3Shape_IsValid(shape)) {
        const b3BodyId id = b3Shape_GetBody(shape);
        return handle(id.index1, id.generation);
    }
    const int64_t named = handle(shape.index1, shape.generation);
    const parted *was = parted_of(named);
    return was ? was->body : named;
}

// An event of two bodies, in the order of their handles, whichever of the two Box3D names first
typedef struct heard {
    int64_t a, b;
    int64_t sensor;
    int32_t at; // Its touch's number, or its hit's
    int32_t began;
} heard;

static heard heard_of(const b3ShapeId a, const b3ShapeId b, const bool sensor, const bool began, const int32_t at)
{
    const int64_t x = body_told(a), y = body_told(b);
    return (heard){x < y ? x : y, x < y ? y : x, sensor, at, began};
}

static int by_bodies(const void *a, const void *b)
{
    const heard *x = a, *y = b;
    if (x->a != y->a) return x->a < y->a ? -1 : 1;
    if (x->b != y->b) return x->b < y->b ? -1 : 1;
    if (x->sensor != y->sensor) return x->sensor < y->sensor ? -1 : 1;
    return (x->at > y->at) - (x->at < y->at);
}

static bool same_bodies(const heard *x, const heard *y)
{
    return x->a == y->a && x->b == y->b && x->sensor == y->sensor;
}

// Whether more than `most` pairs of the two bodies' shapes touch now, after the step: solid ones, by the contacts of the
// body that has fewer, or what each one's sensors have in them of the other's
static bool touch_beyond(const heard *h, const int32_t most)
{
    const b3BodyId ids[2] = {body_of(active, h->a), body_of(active, h->b)};
    if (!b3Body_IsValid(ids[0]) || !b3Body_IsValid(ids[1])) return false;
    const b3World *in = b3GetWorldFromId(active->id);
    const b3Body *bodies[2] = {b3Array_Get(in->bodies, ids[0].index1 - 1), b3Array_Get(in->bodies, ids[1].index1 - 1)};
    int32_t count = 0;
    if (!h->sensor) {
        const int few = bodies[1]->contactCount < bodies[0]->contactCount;
        for (int key = bodies[few]->headContactKey; key != B3_NULL_INDEX;) {
            const b3Contact *c = b3Array_Get(in->contacts, key >> 1);
            const int edge = key & 1;
            key = c->edges[edge].nextKey;
            if ((c->flags & b3_contactTouchingFlag) && c->edges[edge ^ 1].bodyId == ids[!few].index1 - 1 && ++count > most) return true;
        }
        return false;
    }
    for (int i = 0; i < 2; i++) {
        for (int k = bodies[i]->headShapeId; k != B3_NULL_INDEX; k = b3Array_Get(in->shapes, k)->nextShapeId) {
            const b3Shape *shape = b3Array_Get(in->shapes, k);
            if (shape->sensorIndex == B3_NULL_INDEX) continue;
            const b3Sensor *sensor = b3Array_Get(in->sensors, shape->sensorIndex);
            for (int v = 0; v < sensor->overlaps2.count; v++) {
                const b3Visitor *visitor = &sensor->overlaps2.data[v];
                const b3Shape *other = b3Array_Get(in->shapes, visitor->shapeId);
                if (other->id == visitor->shapeId && other->generation == visitor->generation && other->bodyId == ids[!i].index1 - 1 && ++count > most)
                    return true;
            }
        }
    }
    return false;
}

// Of the step's touches, which `each` says the bodies of, one for each two bodies: that they touched, where they didn't
// before the step, or parted, where they don't after it. The one with the most of its shapes still there, the first of
// those, is told, and they keep their order
static void touches_of_bodies(heard *each)
{
    if (touch_count > 1) qsort(each, (size_t)touch_count, sizeof *each, by_bodies);
    bool *kept = purr_alloc((size_t)touch_count * sizeof *kept);
    memset(kept, 0, (size_t)touch_count * sizeof *kept);
    for (int32_t i = 0, next; i < touch_count; i = next) {
        int32_t began = 0, told = -1, best = -1;
        for (next = i; next < touch_count && same_bodies(&each[next], &each[i]); next++) {
            const touch *t = &touches[each[next].at];
            const int32_t there = (t->a != 0) + (t->b != 0) + (t->shape_a != 0) + (t->shape_b != 0);
            began += each[next].began;
            if (there <= best) continue;
            best = there;
            told = each[next].at;
        }
        if (began > 0 && began < next - i) continue; // One pair came as another went: they touched before, and do after
        if (!touch_beyond(&each[i], began)) kept[told] = true;
    }
    int32_t count = 0;
    for (int32_t i = 0; i < touch_count; i++)
        if (kept[i]) touches[count++] = touches[i];
    touch_count = count;
    free(kept);
}

// What the tick's step says started touching and stopped, as Box3D has it:
// the contacts between solid shapes that began and ended, and then the same
// of its sensors, each with a shape that came into it or left it. They're the
// step's own, read in the tick that stepped, and a world restored from its
// resident has the same ones to say after its next step: each sensor's state
// is kept with it. Asking changes nothing of the world. How many there
// are, for b3t_touch to give each: of two bodies, one, where `per_body` asks so.
//
// In a tick that changed a body's type, two shapes that parted and met are
// said to have done neither: they touched before it and they touch after, and
// it's Box3D that let go of them between (sync_body).
int32_t b3t_touches(const bool per_body)
{
    touch_count = 0;
    if (step_held) return 0; // None: the step was held (held.inc)
    const b3ContactEvents contacts = b3World_GetContactEvents(active->id);
    const b3SensorEvents sensors = b3World_GetSensorEvents(active->id);
    const int32_t all = contacts.beginCount + contacts.endCount + sensors.beginCount + sensors.endCount;
    if (all == 0) return 0;
    parteds_order();
    heard *each = per_body ? purr_alloc((size_t)all * sizeof *each) : NULL;
    for (int i = 0; i < contacts.beginCount; i++) {
        const b3ContactBeginTouchEvent *event = &contacts.beginEvents[i];
        bool again = false;
        for (int k = 0; retyped && k < contacts.endCount && !again; k++) {
            again = same_shapes(event->shapeIdA, event->shapeIdB, contacts.endEvents[k].shapeIdA, contacts.endEvents[k].shapeIdB);
        }
        if (again) continue;
        if (each) each[touch_count] = heard_of(event->shapeIdA, event->shapeIdB, false, true, touch_count);
        add_touch(event->shapeIdA, event->shapeIdB, true, false);
    }
    for (int i = 0; i < contacts.endCount; i++) {
        const b3ContactEndTouchEvent *event = &contacts.endEvents[i];
        bool again = false;
        for (int k = 0; retyped && k < contacts.beginCount && !again; k++) {
            again = same_shapes(event->shapeIdA, event->shapeIdB, contacts.beginEvents[k].shapeIdA, contacts.beginEvents[k].shapeIdB);
        }
        if (again) continue;
        if (each) each[touch_count] = heard_of(event->shapeIdA, event->shapeIdB, false, false, touch_count);
        add_touch(event->shapeIdA, event->shapeIdB, false, false);
    }
    for (int i = 0; i < sensors.beginCount; i++) {
        const b3SensorBeginTouchEvent *event = &sensors.beginEvents[i];
        if (each) each[touch_count] = heard_of(event->sensorShapeId, event->visitorShapeId, true, true, touch_count);
        add_touch(event->sensorShapeId, event->visitorShapeId, true, true);
    }
    for (int i = 0; i < sensors.endCount; i++) {
        const b3SensorEndTouchEvent *event = &sensors.endEvents[i];
        if (each) each[touch_count] = heard_of(event->sensorShapeId, event->visitorShapeId, true, false, touch_count);
        add_touch(event->sensorShapeId, event->visitorShapeId, false, true);
    }
    if (each) touches_of_bodies(each);
    free(each);
    return touch_count;
}

touch b3t_touch(const int32_t index)
{
    if (index < 0 || index >= touch_count) return (touch){0};
    return touches[index];
}

// The shapes that met in the tick's step faster than the world's threshold,
// each pair once, with where and how fast: Box3D's own, as its touches are,
// and in the order of its contacts. Of two bodies, where `per_body` asks so,
// the pair that met fastest.
static int32_t *struck;
static int32_t struck_count = -1; // Or -1: each of Box3D's, as it has them
static int32_t struck_room;

int32_t b3t_hits(const bool per_body)
{
    struck_count = -1;
    if (step_held) return 0;
    const b3ContactEvents contacts = b3World_GetContactEvents(active->id);
    const int32_t all = contacts.hitCount;
    if (!per_body || all < 2) return all;
    parteds_order();
    heard *each = purr_alloc((size_t)all * sizeof *each);
    for (int32_t i = 0; i < all; i++) each[i] = heard_of(contacts.hitEvents[i].shapeIdA, contacts.hitEvents[i].shapeIdB, false, true, i);
    qsort(each, (size_t)all, sizeof *each, by_bodies);
    while (struck_room < all) struck = grown(struck, struck_room, &struck_room, sizeof *struck);
    memset(struck, 0, (size_t)all * sizeof *struck);
    for (int32_t i = 0, next; i < all; i = next) {
        int32_t fastest = each[i].at;
        for (next = i + 1; next < all && same_bodies(&each[next], &each[i]); next++) {
            if (contacts.hitEvents[each[next].at].approachSpeed > contacts.hitEvents[fastest].approachSpeed) fastest = each[next].at;
        }
        struck[fastest] = 1;
    }
    free(each);
    struck_count = 0;
    for (int32_t i = 0; i < all; i++) // In Box3D's order
        if (struck[i]) struck[struck_count++] = i;
    return struck_count;
}

strike b3t_hit(int32_t index)
{
    const b3ContactEvents contacts = b3World_GetContactEvents(active->id);
    strike out;
    memset(&out, 0, sizeof out);
    if (struck_count >= 0) index = index >= 0 && index < struck_count ? struck[index] : -1;
    if (index < 0 || index >= contacts.hitCount) return out;
    const b3ContactHitEvent *event = &contacts.hitEvents[index];
    int64_t shape;
    owner_of(event->shapeIdA, &out.a, &shape);
    owner_of(event->shapeIdB, &out.b, &shape);
    out.point = float3(b3ToVec3(event->point));
    out.normal = float3(event->normal);
    out.speed = event->approachSpeed;
    return out;
}
