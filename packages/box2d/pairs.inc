// What the tick's step says started touching and stopped, and what met fast. Included by bridge.c.
//
// Box2D says each for a pair of its shapes: the contacts between solid shapes that began and ended, and the same of its
// sensors, each with a shape that came into it or left it. They're the step's own, read in the tick that stepped, and a
// world made from its image has the same ones to say after its next step: what each sensor has in it is in the image.
//
// A match hears them for each pair of colliders. A collider that is several shapes, a chain by its segments, one a host
// cut into pieces (PieceOf) or one of many (Pieces), starts touching another as the first pair of their shapes does and stops as the last one
// does: what rolls from one piece onto the next goes on touching it, and one destroyed while two pieces touch says so
// once. With Physics.touchesPerBody it's each pair of bodies, whatever they're made of. Which pairs touch after the step
// is in Box2D's world, so nothing is kept to tell the first and the last by, and a rollback has nothing to put back.
//
// A tick whose events are all of colliders of one shape has each said as Box2D has it. In a world with a chain in it, it
// pays a look at their types for that.

typedef enum side_kind { SIDE_SHAPE, SIDE_CHAIN, SIDE_PIECES, SIDE_BODY } side_kind;

// What a shape is told of as: itself, its chain, the collider it's a piece of, on its body, or its body
typedef struct side {
    int64_t kind;
    int64_t of[3];
} side;

// A piece of a collider that is several, whose shape goes in the running tick: Box2D's events name it, and the match no
// longer has whose it was
typedef struct gone_piece {
    int64_t shape;
    purr_entity collider;
} gone_piece;

static gone_piece *pieces_gone;
static int32_t piece_room;

static int by_first(const void *a, const void *b)
{
    const int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
    return (x > y) - (x < y);
}

void b2t_piece_gone(const int64_t shape, const purr_entity collider)
{
    if (piece_count == piece_room) {
        const int32_t room = piece_room ? piece_room * 2 : 16;
        pieces_gone = purr_realloc(pieces_gone, (size_t)piece_room * sizeof *pieces_gone, (size_t)room * sizeof *pieces_gone);
        piece_room = room;
    }
    pieces_gone[piece_count++] = (gone_piece){shape, collider};
}

int32_t b2t_pieces_gone(void)
{
    return piece_count;
}

// The chain a shape is a segment of, or 0
static int64_t chain_handle(const b2ShapeId shape)
{
    const b2World *in = b2GetWorld(shape.world0);
    const b2Shape *s = &in->shapes.data[shape.index1 - 1];
    if (s->type != b2_chainSegmentShape || s->chainSegment.chainId == B2_NULL_INDEX) return 0;
    return handle(s->chainSegment.chainId + 1, in->chainShapes.data[s->chainSegment.chainId].generation);
}

// The shapes the tick took off their bodies, by their handles, for as many events as name one
static void sheds_order(void)
{
    if (!sheds_sorted && shed_count > 1) qsort(sheds, (size_t)shed_count, sizeof *sheds, by_first);
    if (!sheds_sorted && piece_count > 1) qsort(pieces_gone, (size_t)piece_count, sizeof *pieces_gone, by_first);
    sheds_sorted = true;
}

static const shed_shape *shed_of(const int64_t shape)
{
    return shed_count ? bsearch(&shape, sheds, (size_t)shed_count, sizeof *sheds, by_first) : NULL;
}

// A shape made again this tick: the one made in its place; else itself
static int64_t made_of(const int64_t shape)
{
    for (int32_t i = 0; i < remade_count; i++) {
        if (remades[i].old == shape) return remades[i].made;
    }
    return shape;
}

// The entity a shape is of to whoever asks (box2d.purr, PartOf), or none
static purr_entity entity_of(const physics *p, const int64_t shape, const int64_t body)
{
    int32_t at = purr_map_find(p->parts, &owner_kind, &shape);
    if (at >= 0) return ((const owner_entry *)purr_map_entry(p->parts, at, &owner_kind))->entity;
    at = purr_map_find(p->owners, &owner_kind, &body);
    if (at >= 0) return ((const owner_entry *)purr_map_entry(p->owners, at, &owner_kind))->entity;
    at = purr_map_find(p->copy_of, &owner_kind, &body); // Another shard's, copied here
    if (at >= 0) return ((const owner_entry *)purr_map_entry(p->copy_of, at, &owner_kind))->entity;
    return (purr_entity){0};
}

static side side_pieces(const purr_entity collider, const int64_t body)
{
    return (side){SIDE_PIECES, {(int64_t)collider.birth, (int64_t)collider.lineage, body}};
}

static side side_of(const physics *p, const int64_t shape)
{
    const b2ShapeId id = shape_of(active, shape);
    if (b2Shape_IsValid(id)) {
        const int64_t body = body_handle(b2Shape_GetBody(id));
        if (p->per_body) return (side){SIDE_BODY, {body}};
        if (p->pieces.live) {
            const purr_entity of = entity_of(p, shape, body);
            if (purr_map_find(p->pieces, &fixture_map_kind, &of) >= 0) return side_pieces(of, body);
        }
        const int64_t chain = chain_handle(id);
        return chain ? (side){SIDE_CHAIN, {chain}} : (side){SIDE_SHAPE, {shape}};
    }
    const shed_shape *shed = shed_of(shape);
    if (p->per_body) return shed ? (side){SIDE_BODY, {shed->body}} : (side){SIDE_SHAPE, {shape}};
    const gone_piece *piece = piece_count ? bsearch(&shape, pieces_gone, (size_t)piece_count, sizeof *pieces_gone, by_first) : NULL;
    if (piece) return side_pieces(piece->collider, shed ? shed->body : 0);
    if (shed && shed->chain) return (side){SIDE_CHAIN, {shed->chain}};
    return (side){SIDE_SHAPE, {made_of(shape)}};
}

static bool same_side(const side *a, const side *b)
{
    return memcmp(a, b, sizeof *a) == 0;
}

// The step's touch `index` as Box2D's events name it: its two shapes, gone or not, and whether it began
typedef struct event_ids {
    b2ShapeId a;
    b2ShapeId b;
    bool began;
    bool sensor;
} event_ids;

typedef struct event_pair {
    int64_t a;
    int64_t b;
    bool began;
    bool sensor;
} event_pair;

static event_ids event_at(int32_t at)
{
    const b2ContactEvents contacts = b2World_GetContactEvents(active->id);
    const b2SensorEvents sensors = b2World_GetSensorEvents(active->id);
    if (at < contacts.beginCount) return (event_ids){contacts.beginEvents[at].shapeIdA, contacts.beginEvents[at].shapeIdB, true, false};
    at -= contacts.beginCount;
    if (at < contacts.endCount) return (event_ids){contacts.endEvents[at].shapeIdA, contacts.endEvents[at].shapeIdB, false, false};
    at -= contacts.endCount;
    if (at < sensors.beginCount) return (event_ids){sensors.beginEvents[at].sensorShapeId, sensors.beginEvents[at].visitorShapeId, true, true};
    at -= sensors.beginCount;
    return (event_ids){sensors.endEvents[at].sensorShapeId, sensors.endEvents[at].visitorShapeId, false, true};
}

static event_pair event_shapes(const int32_t at)
{
    const event_ids ids = event_at(at);
    return (event_pair){shape_handle(ids.a), shape_handle(ids.b), ids.began, ids.sensor};
}

// A shape, and whose body it's on. One that's gone is 0, and its body with
// it, when its entity was destroyed: what it touched parts from no entity. A
// part's shape that was taken off its body this tick (b2t_shed) is gone too,
// but its body is the one it was on, which is there to hear of the parting.
static void whose(const b2ShapeId shape, int64_t *body, int64_t *id)
{
    *body = 0;
    *id = 0;
    if (b2Shape_IsValid(shape)) {
        *id = shape_handle(shape);
        *body = body_handle(b2Shape_GetBody(shape));
        return;
    }
    const shed_shape *shed = shed_of(shape_handle(shape));
    if (shed && b2Body_IsValid(body_of(active, shed->body))) *body = shed->body;
}

// The step's touch `index` as Box2D says it
static touch box2d_touch(const int32_t index)
{
    const event_ids pair = event_at(index);
    touch out = {0};
    whose(pair.a, &out.a, &out.shape_a);
    whose(pair.b, &out.b, &out.shape_b);
    out.began = pair.began;
    out.sensor = pair.sensor;
    return out;
}

// One of Box2D's events of two sides that more than one pair of shapes may touch for
typedef struct heard {
    side a, b; // In the order of their bytes, whichever of the two Box2D names first
    int64_t sensor; // Of two bodies, a sensor's touch and a solid one are two. A collider's shapes are all of one kind
    int32_t at;
    bool began;
} heard;

static int by_sides(const void *a, const void *b)
{
    const heard *x = a, *y = b;
    const int sides = memcmp(x, y, offsetof(heard, at));
    return sides ? sides : (x->at > y->at) - (x->at < y->at);
}

static heard heard_of(const physics *p, const int64_t a, const int64_t b)
{
    heard h;
    memset(&h, 0, sizeof h);
    h.a = side_of(p, a);
    h.b = side_of(p, b);
    if (memcmp(&h.a, &h.b, sizeof h.a) <= 0) return h;
    const side first = h.b;
    h.b = h.a;
    h.a = first;
    return h;
}

static bool sides_meet(const physics *p, const heard *h, const int64_t a, const int64_t b)
{
    if (p->per_body) return true; // Of the two bodies, whichever shapes they are
    const heard two = heard_of(p, a, b);
    return same_side(&two.a, &h->a) && same_side(&two.b, &h->b);
}

// Whether more than `most` pairs of the two sides' shapes touch now, after the step: solid ones, by the contacts of the
// body that has fewer, and what each body's sensors have in them of the other's
static bool touch_beyond(const physics *p, const heard *h, const int64_t body_a, const int64_t body_b, const bool solid, const bool sensors,
                         const int32_t most)
{
    const b2BodyId ids[2] = {body_of(active, body_a), body_of(active, body_b)};
    if (!b2Body_IsValid(ids[0]) || !b2Body_IsValid(ids[1])) return false;
    const b2World *in = b2GetWorldFromId(active->id);
    const b2Body *bodies[2] = {&in->bodies.data[ids[0].index1 - 1], &in->bodies.data[ids[1].index1 - 1]};
    int32_t count = 0;
    const int few = bodies[1]->contactCount < bodies[0]->contactCount;
    for (int key = solid ? bodies[few]->headContactKey : B2_NULL_INDEX; key != B2_NULL_INDEX;) {
        const b2Contact *c = &in->contacts.data[key >> 1];
        const int edge = key & 1;
        key = c->edges[edge].nextKey;
        if (!(c->flags & b2_contactTouchingFlag) || c->edges[edge ^ 1].bodyId != ids[!few].index1 - 1) continue;
        const b2ShapeId a = {c->shapeIdA + 1, in->worldId, in->shapes.data[c->shapeIdA].generation};
        const b2ShapeId b = {c->shapeIdB + 1, in->worldId, in->shapes.data[c->shapeIdB].generation};
        if (sides_meet(p, h, shape_handle(a), shape_handle(b)) && ++count > most) return true;
    }
    for (int i = 0; sensors && i < 2; i++) {
        for (int k = bodies[i]->headShapeId; k != B2_NULL_INDEX; k = in->shapes.data[k].nextShapeId) {
            const b2Shape *shape = &in->shapes.data[k];
            if (shape->sensorIndex == B2_NULL_INDEX) continue;
            const b2Sensor *sensor = &in->sensors.data[shape->sensorIndex];
            for (int v = 0; v < sensor->overlaps2.count; v++) {
                const b2Visitor *visitor = &sensor->overlaps2.data[v];
                const b2Shape *other = &in->shapes.data[visitor->shapeId];
                if (other->id != visitor->shapeId || other->generation != visitor->generation || other->bodyId != ids[!i].index1 - 1) continue;
                const b2ShapeId a = {k + 1, in->worldId, shape->generation}, b = {visitor->shapeId + 1, in->worldId, visitor->generation};
                if (sides_meet(p, h, shape_handle(a), shape_handle(b)) && ++count > most) return true;
            }
        }
    }
    return false;
}

// Which of Box2D's events of two sides says it: that a pair of their shapes touched, where none did before the step, or
// parted, where none does after it; -1 where neither is so. The one with the most of its shapes still there, the first of
// those, is told
static int32_t touch_told(const physics *p, const heard *of, const int32_t count, const event_pair *each)
{
    int32_t began = 0, told = -1, best = -1;
    bool solid = remade_count > 0, sensors = remade_count > 0; // One made a sensor this tick may touch as the other kind
    int64_t body_a = 0, body_b = 0;
    for (int32_t i = 0; i < count; i++) began += of[i].began;
    if (began > 0 && began < count) return -1; // One pair came as another went: they touched before, and do after
    for (int32_t i = 0; i < count; i++) {
        const touch t = box2d_touch(of[i].at);
        const side first = side_of(p, each[of[i].at].a);
        const bool turned = !same_side(&first, &of->a);
        const int32_t there = (t.a != 0) + (t.b != 0) + (t.shape_a != 0) + (t.shape_b != 0);
        if (t.a) *(turned ? &body_b : &body_a) = t.a;
        if (t.b) *(turned ? &body_a : &body_b) = t.b;
        if (t.sensor) sensors = true; else solid = true;
        if (there > best) {
            best = there;
            told = of[i].at;
        }
    }
    return touch_beyond(p, of, body_a, body_b, solid, sensors, began) ? -1 : told;
}

static purr_entity side_collider(const side *of)
{
    return of->kind == SIDE_PIECES ? (purr_entity){(uint64_t)of->of[0], (uint64_t)of->of[1]} : (purr_entity){0};
}

// The step's touches as the match hears them. Where a shape was made again this tick, without those that go on through
// it: a parting of the old shape and a coming of the new one with the same other shape (made again or not), the first such
// coming for each parting. And one for all the pairs of two colliders, or two bodies, as above. The rest in Box2D's order
static void touches_said(const physics *p, const int32_t all)
{
    said_count = 0;
    if (all > said_room) {
        said = purr_realloc(said, (size_t)said_room * sizeof *said, (size_t)all * sizeof *said);
        said_room = all;
    }
    bool *gone = purr_alloc((size_t)all * sizeof *gone);
    memset(gone, 0, (size_t)all * sizeof *gone);
    event_pair *each = purr_alloc((size_t)all * sizeof *each);
    for (int32_t i = 0; i < all; i++) each[i] = event_shapes(i);
    for (int32_t i = 0; remade_count > 0 && i < all; i++) {
        if (each[i].began) continue;
        const int64_t a = made_of(each[i].a), b = made_of(each[i].b);
        if (a == each[i].a && b == each[i].b) continue; // Neither was made again
        for (int32_t j = 0; j < all; j++) {
            if (!each[j].began || gone[j]) continue;
            if ((each[j].a == a && each[j].b == b) || (each[j].a == b && each[j].b == a)) {
                gone[i] = gone[j] = true;
                break;
            }
        }
    }
    heard *whole = purr_alloc((size_t)all * sizeof *whole);
    int32_t count = 0;
    for (int32_t i = 0; i < all; i++) {
        if (gone[i]) continue;
        heard h = heard_of(p, each[i].a, each[i].b);
        if (h.a.kind == SIDE_SHAPE && h.b.kind == SIDE_SHAPE) continue;
        h.sensor = p->per_body && each[i].sensor;
        h.at = i;
        h.began = each[i].began;
        whole[count++] = h;
        gone[i] = true;
    }
    if (count > 1) qsort(whole, (size_t)count, sizeof *whole, by_sides);
    for (int32_t i = 0, next; i < count; i = next) {
        for (next = i + 1; next < count && memcmp(&whole[next], &whole[i], offsetof(heard, at)) == 0;) next++;
        const int32_t told = touch_told(p, &whole[i], next - i, each);
        if (told >= 0) gone[told] = false;
    }
    for (int32_t i = 0; i < all; i++) {
        if (gone[i]) continue;
        touch *t = &said[said_count++];
        *t = box2d_touch(i);
        if (count == 0) continue;
        const side a = side_of(p, each[i].a), b = side_of(p, each[i].b);
        t->whole_a = side_collider(&a);
        t->whole_b = side_collider(&b);
    }
    free(whole);
    free(each);
    free(gone);
}

// Whether two shapes an event names may touch as more than the two: a segment of a chain is one. (A piece and a body are
// asked of the match, at once for every event)
static bool of_chain(const b2ShapeId shape)
{
    if (b2Shape_IsValid(shape)) return chain_handle(shape) != 0;
    const shed_shape *shed = shed_of(shape_handle(shape));
    return shed && shed->chain;
}

// Whether there's a chain in the world, or one went from it this tick
static bool any_chain(void)
{
    if (b2GetIdCount(&b2GetWorldFromId(active->id)->chainIdPool) > 0) return true;
    for (int32_t i = 0; i < shed_count; i++)
        if (sheds[i].chain) return true;
    return false;
}

static bool any_whole(const physics *p)
{
    return p->per_body || p->pieces.live > 0 || piece_count > 0;
}

static void tell_touches(const physics *p)
{
    const b2ContactEvents contacts = b2World_GetContactEvents(active->id);
    const b2SensorEvents sensors = b2World_GetSensorEvents(active->id);
    const int32_t all = contacts.beginCount + contacts.endCount + sensors.beginCount + sensors.endCount;
    if (all == 0) return;
    bool whole = remade_count > 0 || any_whole(p);
    if (!whole && !any_chain()) return;
    for (int i = 0; i < contacts.beginCount && !whole; i++)
        whole = of_chain(contacts.beginEvents[i].shapeIdA) || of_chain(contacts.beginEvents[i].shapeIdB);
    for (int i = 0; i < contacts.endCount && !whole; i++)
        whole = of_chain(contacts.endEvents[i].shapeIdA) || of_chain(contacts.endEvents[i].shapeIdB);
    for (int i = 0; i < sensors.beginCount && !whole; i++) whole = of_chain(sensors.beginEvents[i].visitorShapeId);
    for (int i = 0; i < sensors.endCount && !whole; i++) whole = of_chain(sensors.endEvents[i].visitorShapeId);
    if (whole) touches_said(p, all);
}

int32_t b2t_touches(void)
{
    if (step_held) return 0; // None: the step was held (held.inc)
    if (said_count >= 0) return said_count;
    const b2ContactEvents contacts = b2World_GetContactEvents(active->id);
    const b2SensorEvents sensors = b2World_GetSensorEvents(active->id);
    return contacts.beginCount + contacts.endCount + sensors.beginCount + sensors.endCount;
}

touch b2t_touch(const int32_t index)
{
    if (said_count >= 0) return index >= 0 && index < said_count ? said[index] : (touch){0};
    return box2d_touch(index);
}

// The shapes the tick's step says met faster than the world's hit speed, the
// step's own as the touches are: how many, and each. Box2D finds them from
// the contacts of the shapes that ask for it, which every shape does. Of two
// colliders, or two bodies, as the touches are told, the pair that met fastest.
static int32_t *struck;
static int32_t struck_count = -1; // Or -1: each of Box2D's, as it has them
static int32_t struck_room;

static void tell_hits(const physics *p)
{
    const b2ContactEvents contacts = b2World_GetContactEvents(active->id);
    const int32_t all = contacts.hitCount;
    if (all < 2) return;
    bool several = any_whole(p);
    if (!several && !any_chain()) return;
    for (int32_t i = 0; i < all && !several; i++) several = of_chain(contacts.hitEvents[i].shapeIdA) || of_chain(contacts.hitEvents[i].shapeIdB);
    if (!several) return;
    if (all > struck_room) {
        struck = purr_realloc(struck, (size_t)struck_room * sizeof *struck, (size_t)all * sizeof *struck);
        struck_room = all;
    }
    heard *each = purr_alloc((size_t)all * sizeof *each);
    for (int32_t i = 0; i < all; i++) {
        each[i] = heard_of(p, shape_handle(contacts.hitEvents[i].shapeIdA), shape_handle(contacts.hitEvents[i].shapeIdB));
        each[i].at = i;
    }
    qsort(each, (size_t)all, sizeof *each, by_sides);
    memset(struck, 0, (size_t)all * sizeof *struck);
    for (int32_t i = 0, next; i < all; i = next) {
        int32_t fastest = each[i].at;
        for (next = i + 1; next < all && memcmp(&each[next], &each[i], offsetof(heard, at)) == 0; next++) {
            if (contacts.hitEvents[each[next].at].approachSpeed > contacts.hitEvents[fastest].approachSpeed) fastest = each[next].at;
        }
        struck[fastest] = 1;
    }
    free(each);
    struck_count = 0;
    for (int32_t i = 0; i < all; i++) // In Box2D's order
        if (struck[i]) struck[struck_count++] = i;
}

int32_t b2t_hits(void)
{
    if (step_held) return 0;
    return struck_count >= 0 ? struck_count : b2World_GetContactEvents(active->id).hitCount;
}

// Both, for the system that reports them (box2d.purr, Tell)
void b2t_tell(purr_rows *rows, const physics *p)
{
    (void)rows;
    said_count = struck_count = -1;
    if (!p->moved || step_held) return;
    sheds_order();
    tell_touches(p);
    tell_hits(p);
}

blow b2t_hit(int32_t index)
{
    const b2ContactEvents contacts = b2World_GetContactEvents(active->id);
    blow out = {0};
    if (struck_count >= 0) index = index >= 0 && index < struck_count ? struck[index] : -1;
    if (index < 0 || index >= contacts.hitCount) return out;
    const b2ContactHitEvent *event = &contacts.hitEvents[index];
    whose(event->shapeIdA, &out.a, &out.shape_a);
    whose(event->shapeIdB, &out.b, &out.shape_b);
    out.point = (purr_float2){(float)event->point.x, (float)event->point.y};
    out.normal = (purr_float2){event->normal.x, event->normal.y};
    out.speed = event->approachSpeed;
    return out;
}
