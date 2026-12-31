// What a body would meet moved along a way from a place code gives, turned as it says (box2d.purr, Physics's Cast and
// CastAll of a Body from somewhere; Godot's test_move): each of its shapes cast as b2t_cast_shapes casts them from where
// the last step left them, passing over the body itself. The next body of a floor it goes along is no wall (rests.inc).
// Included by bridge.c after weights.inc.

// Each shape meets what it collides with (its own layers), or what the query's filter says where `filtered`. Sensors of
// others are met where `include_sensors`, and the body's own cast where `cast_sensors`; what a shape is in where it
// starts is met there, at no fraction and with no normal, or passed by without `include_start`
void b2t_sweep(purr_list_out *out, const int64_t body, const purr_float2 at, const float angle, const purr_float2 way,
               const bool include_sensors, const bool include_start, const bool cast_sensors, const bool filtered)
{
    purr_list_out_count(out, 0);
    shape_hits *hits = &shape_found;
    hits->count = 0;
    if (!asked || !real2(at) || !real(angle) || !real2(way)) return;
    shapes_asked(&second_shapes, body, NULL, 0);
    hits->own = &second_shapes;
    hits->own_body = body;
    hits->include_sensors = include_sensors;
    hits->skin = 0.0f;
    hits->cast = true;
    hits->way = (b2Vec2){way.x, way.y};
    for (int32_t i = 0; i < second_shapes.count; i++) {
        const b2ShapeId shape = second_shapes.items[i];
        if (!b2Body_IsEnabled(b2Shape_GetBody(shape))) break; // A body that's out of the world (off.inc) meets nothing
        if (!cast_sensors && b2Shape_IsSensor(shape)) continue;
        const b2Filter own = b2Shape_GetFilter(shape);
        if (own.categoryBits == 0 && own.maskBits == 0) continue; // Turned off: it's on the body still, and meets nothing
        worldly w = worldly_of(shape, 0.0f);
        if (w.kind < 0) continue;
        w.pose = (b2Transform){{at.x, at.y}, rot_of(angle)};
        hits->caster = i;
        hits->shape = w;
        b2ShapeProxy proxy = proxy_of(&w);
        for (int k = 0; k < proxy.count; k++) proxy.points[k] = b2Sub(proxy.points[k], w.pose.p);
        const b2QueryFilter filter = filtered ? query_filter : (b2QueryFilter){own.categoryBits, own.maskBits};
        resting rests = {.shape = proxy, .from = w.pose.p, .way = hits->way, .kind = RESTS_SWEPT, .body = b2Shape_GetBody(shape), .filter = filter};
        hits->rests = &rests;
        b2World_CastShape(asked->id, b2ToPos(w.pose.p), &proxy, hits->way, filter, collect_shape_hit, hits);
    }
    if (!include_start) {
        int32_t kept = 0;
        for (int32_t i = 0; i < hits->count; i++) {
            const met *each = &hits->items[i].hit;
            if (each->fraction == 0.0f && each->normal.x == 0.0f && each->normal.y == 0.0f) continue;
            hits->items[kept++] = hits->items[i];
        }
        hits->count = kept;
    }
    give_shape_hits(out);
}
