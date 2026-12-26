// What a body would meet moved along a way (box3d.purr, Physics's Cast and CastAll of a Body; Unity's
// Rigidbody.SweepTest and SweepTestAll, Unreal's ComponentSweepMulti, Godot's test_move): each of its own shapes cast from where its
// component has it now, passing over the body itself. A sphere, a capsule and a convex hull (a box is one) are cast; a
// mesh, a height field and a compound are met and never cast, as in Unity. Included by bridge.c after bounds.inc.

// Hits in an order that is the same on every machine: as cast_hit_order, and then two of the body's shapes that meet the
// same one as near by where they touch it, whatever order Box3D lists the shapes in
static int sweep_order(const void *a, const void *b)
{
    const int by = cast_hit_order(a, b);
    if (by) return by;
    const found *x = a, *y = b;
    const float p[6] = {x->point.x, x->point.y, x->point.z, x->normal.x, x->normal.y, x->normal.z};
    const float q[6] = {y->point.x, y->point.y, y->point.z, y->normal.x, y->normal.y, y->normal.z};
    for (int i = 0; i < 6; i++) {
        if (p[i] != q[i]) return p[i] < q[i] ? -1 : 1;
    }
    return 0;
}

// `on`'s shapes from `position` turned by `rotation` along `way`: every hit, nearest first, or the nearest alone where
// `first`. Each shape meets what it collides with (its own layers), or what `query_category` and `query_mask` say where
// `filtered`. Sensors of others are met where `include_sensors`, and the body's own cast where `cast_sensors`; what a
// shape is in where it starts is met there, with no way along and no normal, or passed by without `include_start`.
void b3t_sweep(purr_list_out *out, const int64_t stamp, const int64_t on, const purr_float3 position, const purr_quaternion rotation,
               const purr_float3 way, const int64_t *gone, const int32_t gone_count, const int64_t *gone_shapes,
               const int32_t gone_shape_count, const bool first, const bool include_sensors, const bool cast_sensors,
               const bool include_start, const bool filtered, const int64_t query_category, const int64_t query_mask)
{
    purr_list_out_count(out, 0);
    const world *w = at(stamp);
    if (!w || on == 0 || !finite3(position) || !finite3(way) || !sound(rotation)) return;
    const b3BodyId id = body_of(w, on);
    if (!b3Body_IsValid(id) || !b3Body_IsEnabled(id)) return; // One that's out of the world (off.inc) meets nothing
    const int count = b3Body_GetShapeCount(id);
    b3ShapeId few[16];
    b3ShapeId *listed = count <= 16 ? few : purr_alloc((size_t)count * sizeof *listed);
    const int got = b3Body_GetShapes(id, listed, count);
    b3World *in = b3GetWorld(id.world0);
    const b3Quat turn = quat(rotation);
    cast_hits hits;
    hits.filter = (asked){.ignore = on, .include_sensors = include_sensors, .gone = gone, .gone_count = gone_count,
                          .gone_shapes = gone_shapes, .gone_shape_count = gone_shape_count, .ray = !include_start};
    hits.count = 0;
    hits.room = 32;
    hits.items = hits.few;
    found best;
    memset(&best, 0, sizeof best);
    for (int i = 0; i < got; i++) {
        const b3ShapeType kind = b3Shape_GetType(listed[i]);
        if (kind != b3_sphereShape && kind != b3_capsuleShape && kind != b3_hullShape) continue;
        if (!cast_sensors && b3Shape_IsSensor(listed[i])) continue;
        const b3Filter own = b3Shape_GetFilter(listed[i]);
        if (own.categoryBits == 0 && own.maskBits == 0) continue; // Turned off: it's on the body still, and meets nothing
        if (shape_gone(handle(listed[i].index1, listed[i].generation), gone_shapes, gone_shape_count)) continue;
        b3ShapeProxy proxy = b3MakeShapeProxy(b3Array_Get(in->shapes, listed[i].index1 - 1));
        b3Vec3 points[B3_MAX_SHAPE_CAST_POINTS];
        if (proxy.count < 1 || proxy.count > B3_MAX_SHAPE_CAST_POINTS) continue;
        for (int k = 0; k < proxy.count; k++) points[k] = b3RotateVector(turn, proxy.points[k]);
        proxy.points = points;
        const b3QueryFilter filter = filtered ? (b3QueryFilter){.categoryBits = (uint64_t)query_category, .maskBits = (uint64_t)query_mask}
                                              : (b3QueryFilter){.categoryBits = own.categoryBits, .maskBits = own.maskBits};
        if (!first) {
            b3World_CastShape(w->id, b3ToPos(vec(position)), &proxy, vec(way), filter, collect_cast_hit, &hits);
            continue;
        }
        asked a = hits.filter;
        b3World_CastShape(w->id, b3ToPos(vec(position)), &proxy, vec(way), filter, nearest, &a);
        if (!a.hit) continue;
        const found its = answer(w, &a);
        if (best.body == 0 || sweep_order(&its, &best) < 0) best = its;
    }
    if (listed != few) free(listed);
    if (best.body != 0) hits.items[hits.count++] = best;
    if (hits.count > 1) qsort(hits.items, (size_t)hits.count, sizeof *hits.items, sweep_order);
    give_hits(&hits, out);
}
