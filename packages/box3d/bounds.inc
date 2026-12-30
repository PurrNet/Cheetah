// Where a body's weight is centered and the box around its shapes, as Box3D has them at a state (box3d.purr, Physics's
// LocalCenterOf and ExtentOf; Unity's Rigidbody.centerOfMass and worldCenterOfMass read, ClosestPointOnBounds,
// AddForceAtPosition, GetPointVelocity and AddExplosionForce). Included by bridge.c after the queries' helpers: each is a
// question of the world at a state, asked as a query is, from any thread, of a world nothing steps meanwhile.

// What a body's shapes weigh and where that's centered, whatever Box3D has the body as: it gives no mass, and its origin
// as its center, to one that isn't dynamic, which code may have let go since. As b3UpdateBodyMassData works both out of
// them, to the bit, without the inertia; nothing of the body is changed
static b3MassData shapes_mass(const b3BodyId id)
{
    b3MassData sum = {0};
    b3World *in = b3GetWorld(id.world0);
    const int first = b3GetBodyFullId(in, id)->headShapeId;
    b3WeighsAs weighs = b3_weighsNothing;
    for (int at = first; at != B3_NULL_INDEX; at = b3Array_Get(in->shapes, at)->nextShapeId) {
        const b3WeighsAs as = b3ShapeWeighsAs(b3Array_Get(in->shapes, at));
        weighs = as > weighs ? as : weighs;
    }
    for (int at = first; at != B3_NULL_INDEX; at = b3Array_Get(in->shapes, at)->nextShapeId) {
        const b3Shape *shape = b3Array_Get(in->shapes, at);
        if (shape->density == 0.0f || b3ShapeWeighsAs(shape) != weighs) continue;
        const b3MassData its = b3ComputeShapeMass(shape);
        sum.mass += its.mass;
        sum.center = b3MulAdd(sum.center, its.mass, its.center);
    }
    if (sum.mass > 0.0f) sum.center = b3MulSV(1.0f / sum.mass, sum.center);
    if (weighs != b3_weighsSolid) sum.center = (b3Vec3){0, 0, 0}; // Nothing solid: about its own origin
    return sum;
}

// Box3D's center of mass of a body, in its own frame, at this state: what its shapes' densities and volumes make it, or
// where the package put it (Body.centerOfMass, Weigh). `shapes`: what its shapes make it, whatever Box3D has (let go
// since the state, or its center its shapes' again). The body's origin where there's no such body
purr_float3 b3t_body_center(const int64_t stamp, const int64_t on, const bool shapes)
{
    const purr_float3 origin = {0, 0, 0};
    const world *w = at(stamp);
    if (!w || on == 0) return origin;
    const b3BodyId id = body_of(w, on);
    if (!b3Body_IsValid(id)) return origin;
    const purr_float3 center = float3(shapes ? shapes_mass(id).center : b3Body_GetLocalCenter(id));
    return finite3(center) ? center : origin;
}

// Box3D's mass of a body at this state, what its shapes' densities and volumes make it or the package put (Body.mass,
// Weigh): 0 where there's no such body, and for one no force moves (kinematic, static), whose mass Box3D keeps as none
// (box3d.purr, Physics's MassOf). `shapes`: what its shapes make it, as for its center
float b3t_body_mass(const int64_t stamp, const int64_t on, const bool shapes)
{
    const world *w = at(stamp);
    if (!w || on == 0) return 0;
    const b3BodyId id = body_of(w, on);
    if (!b3Body_IsValid(id) || (!shapes && b3Body_GetType(id) != b3_dynamicBody)) return 0;
    const float mass = shapes ? shapes_mass(id).mass : b3Body_GetMass(id);
    return isfinite(mass) && mass > 0 ? mass : 0;
}

// A box along the world's axes, from its lowest corner to its highest (box3d.purr, Extent)
typedef struct extent {
    purr_float3 low;
    purr_float3 high;
} extent;

static bool shape_gone(const int64_t shape, const int64_t *gone_shapes, const int32_t gone_shape_count)
{
    for (int32_t i = 0; i < gone_shape_count; i++) {
        if (gone_shapes[i] == shape) return true;
    }
    return false;
}

// The box around a body's shapes, at `position` turned by `rotation`, which is where its component has it now: each
// shape's own tight box there (Box3D's b3ComputeShapeAABB, which its broadphase pads), joined, as a Unity Rigidbody's
// colliders' bounds are. A shape whose part was destroyed this tick (`gone_shapes`, which the next step removes) isn't
// in it. A point at `position` where there's no such body, or no shape on it, or the place isn't a number
extent b3t_body_extent(const int64_t stamp, const int64_t on, const purr_float3 position, const purr_quaternion rotation,
                       const int64_t *gone_shapes, const int32_t gone_shape_count)
{
    extent out = {position, position};
    const world *w = at(stamp);
    if (!w || on == 0 || !finite3(position) || !sound(rotation)) return out;
    const b3BodyId id = body_of(w, on);
    if (!b3Body_IsValid(id)) return out;
    b3ShapeId shapes[16];
    const int count = b3Body_GetShapeCount(id);
    b3ShapeId *listed = count <= 16 ? shapes : malloc((size_t)count * sizeof *listed);
    if (!listed) return out;
    const int got = b3Body_GetShapes(id, listed, count);
    const b3Transform pose = {vec(position), quat(rotation)};
    b3World *in = b3GetWorld(id.world0);
    bool any = false;
    b3AABB box = {{0, 0, 0}, {0, 0, 0}};
    for (int i = 0; i < got; i++) {
        if (shape_gone(handle(listed[i].index1, listed[i].generation), gone_shapes, gone_shape_count)) continue;
        const b3Shape *shape = b3Array_Get(in->shapes, listed[i].index1 - 1);
        const b3AABB its = b3ComputeShapeAABB(shape, pose);
        box = any ? b3AABB_Union(box, its) : its;
        any = true;
    }
    if (listed != shapes) free(listed);
    if (!any || !finite3(float3(box.lowerBound)) || !finite3(float3(box.upperBound))) return out;
    out.low = float3(box.lowerBound);
    out.high = float3(box.upperBound);
    return out;
}
