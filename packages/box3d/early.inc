// What a shape weighs and where that's centered, before Box3D has it (box3d.purr, WeighEarly): as Box3D works it out of
// the shape once it does (b3ComputeShapeMass), 0 for one it wouldn't take. Included by bridge.c after shapes.inc.

typedef struct weight {
    float mass;
    purr_float3 center;
} weight;

static weight shape_weighs(const b3MassData its)
{
    const purr_float3 center = float3(its.center);
    return isfinite(its.mass) && its.mass > 0 && finite3(center) ? (weight){its.mass, center} : (weight){0, {0, 0, 0}};
}

weight b3t_box_weight(const box *s)
{
    if (!valid_primitive(0, s)) return (weight){0, {0, 0, 0}};
    const b3BoxHull hull = box_hull(s);
    return shape_weighs(b3ComputeHullMass(&hull.base, s->density));
}

weight b3t_sphere_weight(const sphere *s)
{
    if (!valid_primitive(1, s)) return (weight){0, {0, 0, 0}};
    const b3Sphere round = {vec(s->offset), s->radius};
    return shape_weighs(b3ComputeSphereMass(&round, s->density));
}

weight b3t_capsule_weight(const capsule *s)
{
    if (!valid_primitive(2, s)) return (weight){0, {0, 0, 0}};
    const b3Capsule pill = capsule_of(s, s->radius);
    return shape_weighs(b3ComputeCapsuleMass(&pill, s->density));
}

weight b3t_hull_weight(const purr_float3 *vertices, const int32_t count, const uint8_t *baked, const int32_t baked_count,
                       const purr_float3 scale, const purr_float3 offset, const purr_quaternion rotation, const purr_float3 move_scale,
                       const purr_quaternion move_rotation, const purr_float3 move_offset, const float density)
{
    const uint64_t mark = purr_scratch_mark();
    const hull_collider s = {.vertices = purr_list_from(vertices, count, sizeof *vertices),
                             .baked = purr_list_from(baked, baked_count, 1), .scale = scale, .offset = offset,
                             .rotation = rotation, .move_scale = move_scale, .move_rotation = move_rotation,
                             .move_offset = move_offset, .density = density};
    weight out = {0, {0, 0, 0}};
    b3HullData *hull = valid_hull(&s) ? cook_hull(&s) : NULL;
    if (hull) {
        const b3HullData *made = moved_hull(&s) ? move_hull(&s, hull) : hull;
        if (made) out = shape_weighs(b3ComputeHullMass(made, density));
        cooking = true;
        b3DestroyHull(hull);
        cooking = false;
    }
    purr_scratch_reset(mark);
    return out;
}
