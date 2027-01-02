// What a solid shape weighs and where that's centered, before Box2D has it (box2d.purr, WeighEarly): as Box2D works it out of
// the shape once it does (b2ComputeShapeMass), its center times its mass as x and y, and its mass as z. Nothing for one
// it wouldn't take. Included by bridge.c after pieces.inc.

static purr_float3 shape_weighs(const b2MassData its)
{
    const purr_float3 out = {its.mass * its.center.x, its.mass * its.center.y, its.mass};
    return its.mass > 0 && isfinite(its.mass) && isfinite(out.x) && isfinite(out.y) ? out : (purr_float3){0, 0, 0};
}

// ...a capsule whose ends are in one place being a circle, as it's made
static purr_float3 capsule_weighs(const b2Capsule s, const bool apart, const b2Vec2 middle, const float density)
{
    const b2Circle round = {middle, s.radius};
    return shape_weighs(apart ? b2ComputeCapsuleMass(&s, density) : b2ComputeCircleMass(&round, density));
}

purr_float3 b2t_box_weight(const box *s)
{
    if (!box_valid(s)) return (purr_float3){0, 0, 0};
    const b2Polygon shape = box_shape(s);
    return shape_weighs(b2ComputePolygonMass(&shape, s->density));
}

purr_float3 b2t_circle_weight(const circle *s)
{
    if (!circle_valid(s)) return (purr_float3){0, 0, 0};
    const b2Circle shape = {{s->offset.x, s->offset.y}, s->radius};
    return shape_weighs(b2ComputeCircleMass(&shape, s->density));
}

purr_float3 b2t_capsule_weight(const capsule *s)
{
    if (!capsule_valid(s) || !material_valid(s->density, s->friction, s->bounce)) return (purr_float3){0, 0, 0};
    const b2Capsule shape = {scene_vec(s->a), scene_vec(s->b), s->radius};
    return capsule_weighs(shape, b2DistanceSquared(shape.center1, shape.center2) > 0.005f * 0.005f, b2Lerp(shape.center1, shape.center2, 0.5f), s->density);
}

static purr_float3 polygon_weighs(const purr_float2 *points, const int32_t count, const float radius, const float density)
{
    if (count < 3 || count > 8) return (purr_float3){0, 0, 0};
    polygon_shape s = {.count = count, .radius = radius};
    memcpy(s.points, points, (size_t)count * sizeof *points);
    b2Polygon shape;
    return polygon_geometry(&s, &shape) ? shape_weighs(b2ComputePolygonMass(&shape, density)) : (purr_float3){0, 0, 0};
}

purr_float3 b2t_polygon_weight(const purr_float2 *points, const int32_t count, const float radius, const float density)
{
    return isfinite(density) && density >= 0 ? polygon_weighs(points, count, radius, density) : (purr_float3){0, 0, 0};
}

purr_float3 b2t_pieces_weight(const purr_float2 *points, const int32_t count, const piece *all, const int32_t pieces, const pieces_like *like)
{
    purr_float3 out = {0, 0, 0};
    int32_t from = 0;
    for (int32_t i = 0; i < pieces; i++) {
        const int32_t end = all[i].end < from ? from : all[i].end > count ? count : all[i].end;
        const purr_float2 *p = points + from;
        purr_refused_number wrong = {0};
        char why[400];
        if (!piece_wrong(&all[i], p, end - from, like, true, &wrong, why, sizeof why)) {
            purr_float3 its = {0, 0, 0};
            if (all[i].kind == PIECE_POLYGON) {
                its = polygon_weighs(p, end - from, all[i].radius, like->density);
            } else if (all[i].kind == PIECE_CAPSULE) {
                const b2Capsule capsule = {scene_vec(p[0]), scene_vec(p[1]), all[i].radius};
                its = capsule_weighs(capsule, pieces_apart(p[0], p[1]), scene_vec(p[0]), like->density);
            }
            out = (purr_float3){out.x + its.x, out.y + its.y, out.z + its.z};
        }
        from = end;
    }
    return out;
}
