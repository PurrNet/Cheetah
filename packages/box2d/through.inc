// What a one-way platform (OneWay) lets through goes on through it as either's shapes are made again. Included by bridge.c
// after pairs.inc.
//
// That a platform let a body through is a mark of their contact's (b2_simHeldOff), which goes with either shape. A shape
// whose fields change (a size, a friction, a layer) is another shape of Box2D's from that step on, whose contact would be
// asked of anew: a body that crouches inside a platform, its middle over the platform's, would be put on top of it. So what
// each contact of a shape that goes was is kept, and before the step those of the shapes in their place are made with it.
// Contacts that weren't let through are made too, for the platforms that let a body through as one (OneWay.group), which
// look at the contacts there are.

typedef struct through {
    int64_t shapes[2];
    uint64_t as[2]; // What each was as a platform (one_way_numbers)
    bool held; // Let through
} through;

static through *throughs;
static int32_t through_room;

// A platform's numbers, by which it says what it lets through; 0 for a shape that isn't one
static uint64_t one_way_numbers(const b2ShapeId shape)
{
    if (!b2Shape_ArePreSolveEventsEnabled(shape)) return 0;
    const b2SurfaceMaterial m = b2Shape_GetSurfaceMaterial(shape);
    return purr_hash_more(purr_hash_more(PURR_HASH_START, &m.userMaterialId, sizeof m.userMaterialId), &m.customColor, sizeof m.customColor);
}

static void through_add(const through t)
{
    if (through_count == through_room) {
        const int32_t room = through_room ? through_room * 2 : 16;
        throughs = purr_realloc(throughs, (size_t)through_room * sizeof *throughs, (size_t)room * sizeof *throughs);
        through_room = room;
    }
    throughs[through_count++] = t;
}

// The platforms' contacts of a shape that's about to go
static void through_keep(const b2ShapeId shape)
{
    b2World *in = b2GetWorld(shape.world0);
    const int index = shape.index1 - 1;
    for (int key = in->bodies.data[in->shapes.data[index].bodyId].headContactKey; key != B2_NULL_INDEX;) {
        b2Contact *c = &in->contacts.data[key >> 1];
        key = c->edges[key & 1].nextKey;
        if (c->shapeIdA != index && c->shapeIdB != index) continue;
        const uint32_t flags = b2GetContactSim(in, c)->simFlags;
        if (!(flags & b2_simEnablePreSolveEvents)) continue;
        const int at = c->shapeIdA == index ? c->shapeIdB : c->shapeIdA;
        const b2ShapeId other = {at + 1, shape.world0, in->shapes.data[at].generation};
        through_add((through){{shape_handle(shape), shape_handle(other)}, {one_way_numbers(shape), one_way_numbers(other)}, (flags & b2_simHeldOff) != 0});
    }
}

// The pieces of a collider of many that went, and those made in their place (box2d.purr, AttachPieces): whatever went through
// one of the first goes on through any of the second it's near
void b2t_pieces_remade(const int64_t *gone, const int32_t count, const int64_t *made, const int32_t made_count)
{
    const b2World *in = b2GetWorldFromId(active->id);
    for (int32_t i = 0, had = through_count; i < had; i++) {
        for (int32_t k = 0; k < 2 * count; k++) {
            const int side = k & 1;
            if (throughs[i].shapes[side] != gone[k >> 1]) continue;
            const b2ShapeId other = shape_of(active, made_of(throughs[i].shapes[!side]));
            for (int32_t m = 0; m < made_count && b2Shape_IsValid(other); m++) {
                const b2AABB at = in->fatAABBs.data[shape_of(active, made[m]).index1 - 1];
                if (!b2AABB_Overlaps(at, in->fatAABBs.data[other.index1 - 1])) continue;
                through t = throughs[i];
                t.shapes[side] = made[m];
                through_add(t);
            }
        }
    }
}

// Before the step, when every shape is on its body and has its platform's numbers. A platform that was turned in this tick
// is asked of again, as one is that's turned alone (one_way_shape)
static void through_again(void)
{
    int32_t made = 0;
    for (int32_t i = 0; i < 2 * through_count; i++) {
        const through *t = &throughs[i % through_count];
        if (t->held != (i < through_count)) continue; // Those let through first: a piece may be in the place of both kinds
        const b2ShapeId a = shape_of(active, made_of(t->shapes[0])), b = shape_of(active, made_of(t->shapes[1]));
        if (!b2Shape_IsValid(a) || !b2Shape_IsValid(b)) continue;
        made += b2Shapes_MakeContact(a, b, t->held && one_way_numbers(a) == t->as[0] && one_way_numbers(b) == t->as[1]);
    }
    if (made) note('t', &made, sizeof made);
    through_count = 0;
}
