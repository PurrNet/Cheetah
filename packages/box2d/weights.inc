// Included by bridge.c. A body's own mass and inertia (box2d.purr, Weight and Weigh: Unity's Rigidbody2D.mass and
// .inertia, set and read).
//
// Box2D works a body's mass, center and inertia out of its shapes (b2UpdateBodyMassData) whenever a shape comes, goes
// or changes, or the body's type or locks do, which undoes a mass it was given (b2Body_SetMassData). The match keeps
// what a body is to weigh in its Weight, which only the entities that need one have; once a tick, before the step and
// after everything that has Box2D work a mass out, a system of the game's calls Weigh for each, which works out what
// Box2D should have and gives it that where it has anything else. Nothing is kept in C: what Box2D has is its image's,
// which a snapshot, a rollback and a joining client have with the Weight it was worked out from.
//
// What a body weighs, as Unity's 2D physics has it (measured in 6000.0.85f2):
// - its mass is the Weight's, or with `automatic` (Use Auto Mass) its shapes', as Box2D works it out;
// - its center is its solid shapes', whatever its mass, and its own origin where nothing solid weighs anything: a
//   collider turned off, or made a trigger, leaves the center and the inertia, and comes back to them;
// - its inertia about that center is the Weight's where it's set; else its shapes' made as heavy as the body (a box of
//   1 kg that's set to 4 turns as one of 4); else, where nothing solid weighs anything (a body of triggers, of edges, or
//   of no shape), 1;
// - and none, as Box2D has it, where its turn is locked.

// What a shape is to its body's weight, as Box2D has it here (box2d/src/shape.h, b2ShapeWeighsAs): 0 where it weighs
// nothing, 1 off, 2 a sensor, 3 solid. Only the shapes of the highest a body has weigh
static int weighs_as(const b2ShapeId shape)
{
    if (b2Shape_GetDensity(shape) == 0.0f) return 0;
    const b2Filter filter = b2Shape_GetFilter(shape);
    if (filter.categoryBits == 0 && filter.maskBits == 0 && filter.groupIndex <= 0) return 1;
    return b2Shape_IsSensor(shape) ? 2 : 3;
}

// Box2D's own working out of a body's mass from its shapes, as b2UpdateBodyMassData has it to the bit, without changing
// the body: the shapes' mass, center and inertia about the center, and whether a solid shape (not a sensor) weighs
// anything
static b2MassData shapes_weight(const b2BodyId id, bool *solid)
{
    b2MassData sum = {0};
    *solid = false;
    const int count = b2Body_GetShapeCount(id);
    if (count <= 0) return sum;
    b2ShapeId kept_ids[16];
    b2MassData kept_masses[16];
    b2ShapeId *ids = kept_ids;
    b2MassData *masses = kept_masses;
    if (count > 16) {
        ids = malloc((size_t)count * sizeof *ids);
        masses = malloc((size_t)count * sizeof *masses);
        if (!ids || !masses) purr_out_of_memory();
    }
    const int had = b2Body_GetShapes(id, ids, count);
    b2Vec2 center = b2Vec2_zero;
    int weighs = 0;
    for (int i = 0; i < had; i++) weighs = weighs_as(ids[i]) > weighs ? weighs_as(ids[i]) : weighs;
    for (int i = 0; i < had; i++) {
        masses[i] = (b2MassData){0};
        if (b2Shape_GetDensity(ids[i]) == 0.0f || weighs_as(ids[i]) != weighs) continue;
        masses[i] = b2Shape_ComputeMassData(ids[i]);
        sum.mass += masses[i].mass;
        center = b2MulAdd(center, masses[i].mass, masses[i].center);
    }
    *solid = weighs == 3 && sum.mass > 0.0f;
    if (sum.mass > 0.0f) center = b2MulSV(1.0f / sum.mass, center);
    if ((sum.mass != 0.0f && !(sum.mass >= 1e-30f && sum.mass <= 1e30f)) || !b2IsValidVec2(center)) { // As Box2D has it
        sum.mass = 0.0f;
        center = b2Vec2_zero;
        *solid = false;
        for (int i = 0; i < had; i++) masses[i] = (b2MassData){0};
    }
    for (int i = 0; i < had; i++) {
        if (masses[i].mass == 0.0f) continue;
        const b2Vec2 offset = b2Sub(center, masses[i].center);
        sum.rotationalInertia += masses[i].rotationalInertia + masses[i].mass * b2Dot(offset, offset);
    }
    if (weighs != 3 && sum.mass > 0.0f) {
        center = b2Vec2_zero;
        sum.rotationalInertia = b2GetLengthUnitsPerMeter() * b2GetLengthUnitsPerMeter();
    }
    sum.center = center;
    if (ids != kept_ids) {
        free(ids);
        free(masses);
    }
    return sum;
}

static bool same_weight(const b2MassData a, const b2MassData b)
{
    return memcmp(&a.mass, &b.mass, sizeof a.mass) == 0 && memcmp(&a.rotationalInertia, &b.rotationalInertia, sizeof a.mass) == 0 &&
           memcmp(&a.center.x, &b.center.x, sizeof a.mass) == 0 && memcmp(&a.center.y, &b.center.y, sizeof a.mass) == 0;
}

static int32_t weighed; // How many times a body was given its weight, for tests (b2t_weighed)

// A number a weight can be: above 0 and finite. Anything else is none said
static bool weight_said(const float v)
{
    return v > 0.0f && v <= FLT_MAX;
}

// What a dynamic body of the tick's world weighs, given what its Weight says (above), where Box2D has anything else:
// its mass, its center and its inertia, given at once (b2Body_SetMassData), which the step to come moves it by. A body
// that isn't dynamic is left alone, as Box2D weighs none, and keeps the Weight for when it is. Takes the stamp, as what
// changes C's world does, which keeps the system that calls it on one thread
void b2t_weigh(const int64_t body, const float mass, const float inertia, const bool automatic, int64_t *stamp)
{
    (void)stamp; // What's given is noted
    if (!active || !active->made || body == 0) return;
    const b2BodyId id = body_of(active, body);
    if (!b2Body_IsValid(id) || b2Body_GetType(id) != b2_dynamicBody) return;
    // As it's to be already, which it is in nearly every tick. Box2D's is either what was given here, or what the
    // shapes make, which is what would be given where it's of the same mass (and inertia, where that's said)
    if (automatic) {
        if (inertia == 0.0f && b2Body_HasSolidMass(id)) return;
    } else if (inertia == 0.0f && weight_said(mass) && b2Body_GetMass(id) == mass) {
        return;
    }
    bool solid;
    const b2MassData shapes = shapes_weight(id, &solid);
    b2MassData want = shapes;
    if (!automatic && weight_said(mass)) want.mass = mass;
    else if (want.mass == 0.0f || (automatic && !solid)) want.mass = 1; // Nothing solid weighs anything: Unity's mass of 1
    if (weight_said(inertia)) want.rotationalInertia = inertia;
    else if (!solid) want.rotationalInertia = 1;
    else if (want.mass != shapes.mass) want.rotationalInertia = shapes.rotationalInertia * (want.mass / shapes.mass);
    if (!(want.rotationalInertia <= FLT_MAX)) want.rotationalInertia = FLT_MAX; // A mass past what shapes this light can turn by
    if (b2Body_GetMotionLocks(id).angularZ) want.rotationalInertia = 0; // As b2Body_SetMassData leaves it
    if (same_weight(b2Body_GetMassData(id), want)) return;
    b2Body_SetMassData(id, want);
    note('W', &body, sizeof body);
    note('w', &want, sizeof want);
    weighed++;
}

// For tests: how many times Weigh gave a body its weight, since the program started. Only where what Box2D had was
// otherwise: a tick in which nothing's weight or shapes changed gives none
int32_t b2t_weighed(void)
{
    return weighed;
}

// The mass and the inertia a body has in the world asked (b2t_seek), as the last step left them: Box2D's, which is the
// Weight's where it has one, and its shapes' where not. Nothing for a body Box2D hasn't made yet (its first tick), or
// whose entity was destroyed since the step (b2t_hide)
purr_float2 b2t_body_weight(const int64_t body)
{
    const purr_float2 none = {0, 0};
    if (!asked || body == 0 || hidden(body, 0)) return none;
    const b2BodyId id = body_of(asked, body);
    if (!b2Body_IsValid(id)) return none;
    const b2MassData weight = b2Body_GetMassData(id);
    return (purr_float2){weight.mass, weight.rotationalInertia};
}

// What a body's shapes weigh in the world asked, as Box2D works it out of them whatever the body was given
// (shapes_weight): their mass, their inertia about their center where a solid shape weighs anything (0 where none does),
// and 1. Nothing (0, 0, 0) where b2t_body_weight has nothing
purr_float3 b2t_body_shapes_weight(const int64_t body)
{
    const purr_float3 none = {0, 0, 0};
    if (!asked || body == 0 || hidden(body, 0)) return none;
    const b2BodyId id = body_of(asked, body);
    if (!b2Body_IsValid(id)) return none;
    bool solid;
    const b2MassData shapes = shapes_weight(id, &solid);
    return (purr_float3){shapes.mass, solid ? shapes.rotationalInertia : 0.0f, 1};
}
