// Included by bridge.c. Fixture records are match values; no native pointers
// or heap addresses participate in configuration keys or world stamps.
typedef struct fixture {
    int64_t id, body, signature;
    int32_t kind;
    uint8_t padding[4];
} fixture;
typedef struct collision_filter { int64_t category, mask; int32_t group; bool off, layered; uint8_t padding[2]; } collision_filter;
typedef struct capsule { purr_float2 a, b; float radius, density, friction, bounce; bool sensor, off; uint8_t padding[2]; } capsule;
typedef struct polygon_shape { purr_float2 points[8]; int32_t count; float radius, density, friction, bounce; bool sensor, off; uint8_t padding[2]; } polygon_shape;
typedef struct segment_shape { purr_float2 a, b; float friction, bounce; bool sensor, off; uint8_t padding[2]; } segment_shape;
typedef struct chain_shape { purr_list points; float friction, bounce; bool loop, off; uint8_t padding[6]; } chain_shape;
_Static_assert(sizeof(fixture) == 32 && sizeof(collision_filter) == 24 && sizeof(capsule) == 36 &&
    sizeof(polygon_shape) == 88 && sizeof(segment_shape) == 28 && sizeof(chain_shape) == 24, "fixture ABI changed");

static b2ChainId chain_of(int64_t id)
{
    return (b2ChainId){(int32_t)(uint32_t)id, (uint16_t)(active->id.index1 - 1), (uint16_t)((uint64_t)id >> 32)};
}

void b2t_fixture_shapes(const fixture *f, purr_list_out *out)
{
    purr_list_out_count(out, 0);
    if (!active || !f->id) return;
    if (f->kind != 5) {
        if (!b2Shape_IsValid(shape_of(active, f->id))) return;
        *(int64_t *)purr_list_out_room(out, 1) = f->id;
        purr_list_out_count(out, 1);
        return;
    }
    const b2ChainId id = chain_of(f->id);
    if (!b2Chain_IsValid(id)) return;
    const int count = b2Chain_GetSegmentCount(id);
    if (count <= 0 || (size_t)count > SIZE_MAX / sizeof(b2ShapeId)) return;
    b2ShapeId *segments = purr_alloc((size_t)count * sizeof *segments);
    const int got = b2Chain_GetSegments(id, segments, count);
    int64_t *dest = purr_list_out_room(out, (uint32_t)got);
    for (int i = 0; i < got; i++) dest[i] = shape_handle(segments[i]);
    purr_list_out_count(out, (uint32_t)got);
    free(segments);
}

// The copy of a box's or a circle's bytes that its body's row was last found to have (bridge.c, shape_sources)
// is of the shape the match records for that row: where the record goes, or is made again, the copy goes, and
// no run is left alone by it. It's forgotten whether or not C's world still has the shape.
static void source_forget(const fixture *f)
{
    if (f->kind > 1) return;
    const uint32_t at = (uint32_t)f->body * 2u + (uint32_t)f->kind;
    if (at >= active->shape_sources_room || active->shape_sources[at].epoch != active->shape_epoch) return;
    active->shape_sources[at].epoch = 0;
    active->shapes_at = moment();
}

void b2t_drop_fixture(const fixture *f)
{
    if (!active || !f->id) return;
    source_forget(f);
    if (f->kind != 5) { b2t_shed(&f->id, 1); return; }
    const b2ChainId id = chain_of(f->id);
    if (!b2Chain_IsValid(id)) return;
    // Remember segment ownership for the end-contact events of this step.
    const int count = b2Chain_GetSegmentCount(id);
    b2ShapeId *segments = purr_alloc((size_t)count * sizeof *segments);
    const int got = b2Chain_GetSegments(id, segments, count);
    for (int i = 0; i < got; i++) shed_add(shape_handle(segments[i]), f->body, f->id);
    free(segments);
    b2DestroyChain(id);
    note('H', &f->id, sizeof f->id);
}

static bool geometry_float(float x) { return real(x) && x >= -1e6f && x <= 1e6f; }
static bool geometry_point(purr_float2 p) { return geometry_float(p.x) && geometry_float(p.y); }
static bool material_valid(float density, float friction, float bounce)
{
    return geometry_float(density) && density >= 0 && geometry_float(friction) && friction >= 0 &&
        geometry_float(bounce) && bounce >= 0;
}
static b2ShapeDef fixture_def(float density, float friction, float bounce, bool sensor, bool off,
                             const collision_filter *filter, bool filtered)
{
    b2ShapeDef def = shape_def(density, friction, bounce, sensor);
    if (sensor && filtered) def.enableCustomFiltering = true;
    // A layered filter's pairs are asked of the game's own layer matrix (layers.inc)
    if (filtered && filter->layered) def.enableCustomFiltering = true;
    // A shape that's off, or whose filter is, meets nothing, its group too (an equal positive group would meet whatever
    // the masks say)
    if (off || (filtered && filter->off)) def.filter = (b2Filter){0, 0, 0};
    else if (filtered) def.filter = (b2Filter){(uint64_t)filter->category, (uint64_t)filter->mask, filter->group};
    return def;
}

static uint64_t fixture_key(int kind, int64_t body_id, const b2ShapeDef *def, const void *geometry, size_t size)
{
    uint64_t h = purr_hash_more(UINT64_C(14695981039346656037), &kind, sizeof kind);
    h = purr_hash_more(h, &body_id, sizeof body_id);
    const float material[] = {def->density, def->material.friction, def->material.restitution};
    h = purr_hash_more(h, material, sizeof material);
    h = purr_hash_more(h, &def->isSensor, sizeof def->isSensor);
    h = purr_hash_more(h, &def->filter.categoryBits, sizeof def->filter.categoryBits);
    h = purr_hash_more(h, &def->filter.maskBits, sizeof def->filter.maskBits);
    h = purr_hash_more(h, &def->filter.groupIndex, sizeof def->filter.groupIndex);
    // A solid shape asks the custom filter only where its filter is layered: one made otherwise is made again. (A
    // filtered sensor asks it whatever, so its key is as it was)
    if (def->enableCustomFiltering && !def->isSensor) h = purr_hash_more(h, &def->enableCustomFiltering, sizeof def->enableCustomFiltering);
    return purr_hash_more(h, geometry, size);
}

static bool fixture_kept(const fixture *old, int64_t body_id, uint64_t key, int kind)
{
    return old->body == body_id && old->signature == (int64_t)key && old->kind == kind && old->id &&
        (kind == 5 ? b2Chain_IsValid(chain_of(old->id)) : b2Shape_IsValid(shape_of(active, old->id)));
}
static fixture fixture_made(int64_t id, int64_t body_id, uint64_t key, int kind)
{
    if (!id) return (fixture){0};
    fixture f = {.id = id, .body = body_id, .signature = (int64_t)key, .kind = kind};
    note('F', &id, sizeof id); note('F', &body_id, sizeof body_id); note('F', &key, sizeof key);
    return f;
}
// A shape made in the place of the one this tick took off the same body for it (b2t_drop_fixture, which sheds it):
// made again, so its touches go on through it (bridge.c, remades). A chain's segments are made anew
static fixture remade(const fixture *old, const fixture made)
{
    if (!made.id || !old->id || old->kind == 5 || old->body != made.body) return made;
    for (int32_t i = shed_count - 1; i >= 0; i--) {
        if (sheds[i].shape != old->id) continue;
        if (remade_count == remade_room) {
            const int32_t room = remade_room ? remade_room * 2 : 16;
            remades = purr_realloc(remades, (size_t)remade_room * sizeof *remades, (size_t)room * sizeof *remades);
            remade_room = room;
        }
        remades[remade_count++] = (remade_shape){old->id, made.id};
        break;
    }
    return made;
}
// What's wrong with a shape Box2D made nothing of, worked out only once it was refused. These ask what the functions that
// make one ask (b2t_sync_box to chain_plan), in their order.
static bool wrong_places(purr_refused_number *wrong, const purr_float2 v, const char *name)
{
    return !purr_refused_check(wrong, v.x, PURR_NUMBER_PLACE, name) || !purr_refused_check(wrong, v.y, PURR_NUMBER_PLACE, name);
}
static bool wrong_material(purr_refused_number *wrong, const float density, const float friction, const float bounce)
{
    return !purr_refused_check(wrong, density, PURR_NUMBER_SPAN, "density") || !purr_refused_check(wrong, friction, PURR_NUMBER_SPAN, "friction") ||
        !purr_refused_check(wrong, bounce, PURR_NUMBER_SPAN, "bounce");
}
// A chain, as the function that makes one takes it
typedef struct chain_asked { const purr_float2 *points; int32_t count; float friction, bounce; bool loop, off; } chain_asked;

// The reason, a word or two that's the same for every chain refused for it, and into `why` what's said of this one
static const char *chain_wrong(const chain_asked *s, const int64_t on, purr_refused_number *wrong, char *why, const size_t size)
{
    if (b2Body_GetType(body_of(active, on)) == b2_dynamicBody) {
        snprintf(why, size, "its body is Dynamic, and a chain's has no inside to weigh. Make the body Static or Kinematic, or use polygons");
        return "dynamic";
    }
    const int least = s->loop ? 3 : 2;
    if (s->count < least) {
        snprintf(why, size, "it has %d points, and takes %d or more%s. Add them", s->count, least, s->loop ? ", as a loop" : "");
        return "few points";
    }
    if (wrong_material(wrong, 0, s->friction, s->bounce)) return wrong->name;
    for (int32_t i = 0; s->points && i < s->count; i++) {
        if (wrong_places(wrong, s->points[i], "points")) return wrong->name;
        const int32_t next = i + 1 < s->count ? i + 1 : 0;
        if (next == 0 && !s->loop) break;
        if (!geometry_point(s->points[next])
            || b2DistanceSquared(scene_vec(s->points[i]), scene_vec(s->points[next])) > 0.005f * 0.005f) continue;
        snprintf(why, size, "its points %d and %d, at (%g, %g), are less than 0.005 apart. Leave one out", i, next, (double)s->points[i].x,
                 (double)s->points[i].y);
        return "near points";
    }
    return NULL;
}

// Says why an entity's shape wasn't made: nothing else of a match does. Nothing of one that's off, of a polygon or a chain
// that has no points yet, or of a copy of another shard's body, which that shard says (no entity).
static void shape_said(const purr_entity entity, const int64_t on, const int kind, const void *data)
{
    static const char *const shapes[6] = {"box", "circle", "capsule", "polygon", "segment", "chain"};
    if (purr_entity_is_null(entity) || !b2Body_IsValid(body_of(active, on))) return;
    purr_refused_number wrong = {0};
    char why[400] = "";
    const char *reason = NULL;
    bool off = false;
    if (kind == 0) {
        const box *s = data;
        off = s->off;
        if (!purr_refused_check(&wrong, s->size.x, PURR_NUMBER_SIZE, "size") || !purr_refused_check(&wrong, s->size.y, PURR_NUMBER_SIZE, "size")
            || wrong_places(&wrong, s->offset, "offset") || wrong_material(&wrong, s->density, s->friction, s->bounce)) reason = wrong.name;
    } else if (kind == 1) {
        const circle *s = data;
        off = s->off;
        if (!purr_refused_check(&wrong, s->radius, PURR_NUMBER_SIZE, "radius") || wrong_places(&wrong, s->offset, "offset")
            || wrong_material(&wrong, s->density, s->friction, s->bounce)) reason = wrong.name;
    } else if (kind == 2) {
        const capsule *s = data;
        off = s->off;
        if (wrong_places(&wrong, s->a, "a") || wrong_places(&wrong, s->b, "b") || !purr_refused_check(&wrong, s->radius, PURR_NUMBER_SIZE, "radius")
            || wrong_material(&wrong, s->density, s->friction, s->bounce)) reason = wrong.name;
    } else if (kind == 3) {
        const polygon_shape *s = data;
        off = s->off || s->count == 0;
        if (s->count < 3 || s->count > 8) {
            snprintf(why, sizeof why, "it has %d points, and takes 3 to 8. %s", s->count, s->count < 3 ? "Add them" : "Split it into several");
            reason = "points";
        } else if (!purr_refused_check(&wrong, s->radius, PURR_NUMBER_SPAN, "radius")) reason = wrong.name;
        for (int i = 0; !reason && i < s->count; i++) {
            if (wrong_places(&wrong, s->points[i], "points")) reason = wrong.name;
        }
        if (!reason && wrong_material(&wrong, s->density, s->friction, s->bounce)) reason = wrong.name;
        if (!reason) {
            snprintf(why, sizeof why, "its points are all on one line, or closer than Box2D tells apart. Add one off that line, or use a segment");
            reason = "flat";
        }
    } else if (kind == 4) {
        const segment_shape *s = data;
        off = s->off;
        if (wrong_places(&wrong, s->a, "a") || wrong_places(&wrong, s->b, "b") || wrong_material(&wrong, 0, s->friction, s->bounce)) reason = wrong.name;
        else {
            snprintf(why, sizeof why, "its ends, a and b, are less than 0.005 apart. Move one away");
            reason = "short";
        }
    } else {
        const chain_asked *s = data;
        off = s->off || s->count == 0;
        reason = chain_wrong(s, on, &wrong, why, sizeof why);
    }
    if (off || !reason) return;
    if (wrong.name) purr_refused_number_words(why, sizeof why, &wrong);
    float at[2];
    purr_refused_shape("Box2D", shapes[kind], purr_entity_words(tick_entities, entity), joint_place(on, at), 2, reason, why);
}

static fixture fixture_invalid(const fixture *old, const purr_entity owner, const int64_t on, const int kind, const void *data)
{
    shape_said(owner, on, kind, data);
    b2t_drop_fixture(old);
    return (fixture){0};
}

static bool box_valid(const box *s)
{
    return geometry_point(s->size) && geometry_point(s->offset) && s->size.x > 0 && s->size.y > 0 && material_valid(s->density, s->friction, s->bounce);
}
static bool circle_valid(const circle *s)
{
    return geometry_point(s->offset) && geometry_float(s->radius) && s->radius > 0 && material_valid(s->density, s->friction, s->bounce);
}

// What a shape's fields come to on a body, for the function that makes the shape and for the look that asks whether one
// would be made (others.inc, note_shape_rows), which must say what the first would do: no shape for what C's world has
// now (the body isn't its, or a chain's is dynamic), no shape whatever C's world has (nothing can be made of the
// fields), or a shape, with the number it's kept by. The body is asked first, as it was when these were one function
// each. With no `key` asked for, the look that asks wants only which of the three it is (a row with no shape recorded is
// kept by no number): nothing is written, and nothing is made of the filter.
enum { SHAPE_NOT_NOW, SHAPE_NEVER, SHAPE_MADE };

static int box_plan(int64_t on, const box *s, const collision_filter *filter, bool filtered, b2ShapeDef *def, uint64_t *key)
{
    if (!b2Body_IsValid(body_of(active, on))) return SHAPE_NOT_NOW;
    if (!box_valid(s)) return SHAPE_NEVER;
    if (!key) return SHAPE_MADE;
    *def = fixture_def(s->density, s->friction, s->bounce, s->sensor, s->off, filter, filtered);
    const float geometry[] = {s->size.x, s->size.y, s->offset.x, s->offset.y};
    *key = fixture_key(0, on, def, geometry, sizeof geometry);
    return SHAPE_MADE;
}
fixture b2t_sync_box(const fixture *old, purr_entity owner, int64_t on, const box *s, const collision_filter *filter, bool filtered)
{
    b2ShapeDef def;
    uint64_t key;
    if (box_plan(on, s, filter, filtered, &def, &key) != SHAPE_MADE) return fixture_invalid(old, owner, on, 0, s);
    if (fixture_kept(old, on, key, 0)) return *old;
    b2t_drop_fixture(old);
    const b2Polygon shape = box_shape(s);
    return remade(old, fixture_made(shape_handle(b2CreatePolygonShape(body_of(active, on), &def, &shape)), on, key, 0));
}

static int circle_plan(int64_t on, const circle *s, const collision_filter *filter, bool filtered, b2ShapeDef *def, uint64_t *key)
{
    if (!b2Body_IsValid(body_of(active, on))) return SHAPE_NOT_NOW;
    if (!circle_valid(s)) return SHAPE_NEVER;
    if (!key) return SHAPE_MADE;
    *def = fixture_def(s->density, s->friction, s->bounce, s->sensor, s->off, filter, filtered);
    const float geometry[] = {s->radius, s->offset.x, s->offset.y};
    *key = fixture_key(1, on, def, geometry, sizeof geometry);
    return SHAPE_MADE;
}
fixture b2t_sync_circle(const fixture *old, purr_entity owner, int64_t on, const circle *s, const collision_filter *filter, bool filtered)
{
    b2ShapeDef def;
    uint64_t key;
    if (circle_plan(on, s, filter, filtered, &def, &key) != SHAPE_MADE) return fixture_invalid(old, owner, on, 1, s);
    if (fixture_kept(old, on, key, 1)) return *old;
    b2t_drop_fixture(old);
    const b2Circle shape = {{s->offset.x, s->offset.y}, s->radius};
    return remade(old, fixture_made(shape_handle(b2CreateCircleShape(body_of(active, on), &def, &shape)), on, key, 1));
}

// Whether a capsule can be made of the fields: what its proxy asks before it's made, for the plan, which makes
// none
static bool capsule_valid(const capsule *s)
{
    return !(!geometry_point(s->a) || !geometry_point(s->b) || !geometry_float(s->radius) || s->radius <= 0);
}
static bool capsule_proxy(const capsule *s, float angle, b2ShapeProxy *proxy)
{
    if (!capsule_valid(s) || !real(angle)) return false;
    const b2Vec2 points[] = {scene_vec(s->a), scene_vec(s->b)};
    *proxy = b2MakeOffsetProxy(points, 2, s->radius, b2Vec2_zero, rot_of(angle));
    return true;
}
static int capsule_plan(int64_t on, const capsule *s, const collision_filter *filter, bool filtered, b2ShapeDef *def, uint64_t *key)
{
    if (!b2Body_IsValid(body_of(active, on))) return SHAPE_NOT_NOW;
    if (!capsule_valid(s) || !material_valid(s->density, s->friction, s->bounce)) return SHAPE_NEVER;
    if (!key) return SHAPE_MADE;
    *def = fixture_def(s->density, s->friction, s->bounce, s->sensor, s->off, filter, filtered);
    const float geometry[] = {s->a.x, s->a.y, s->b.x, s->b.y, s->radius};
    *key = fixture_key(2, on, def, geometry, sizeof geometry);
    return SHAPE_MADE;
}
fixture b2t_sync_capsule(const fixture *old, purr_entity owner, int64_t on, const capsule *s, const collision_filter *filter, bool filtered)
{
    b2ShapeDef def;
    uint64_t key;
    if (capsule_plan(on, s, filter, filtered, &def, &key) != SHAPE_MADE) return fixture_invalid(old, owner, on, 2, s);
    if (fixture_kept(old, on, key, 2)) return *old;
    b2t_drop_fixture(old);
    const b2Capsule shape = {scene_vec(s->a), scene_vec(s->b), s->radius};
    // Box2D makes nothing of one whose ends are in one place: it's a circle
    if (b2DistanceSquared(shape.center1, shape.center2) <= 0.005f * 0.005f) {
        const b2Circle round = {b2Lerp(shape.center1, shape.center2, 0.5f), shape.radius};
        return remade(old, fixture_made(shape_handle(b2CreateCircleShape(body_of(active, on), &def, &round)), on, key, 2));
    }
    return remade(old, fixture_made(shape_handle(b2CreateCapsuleShape(body_of(active, on), &def, &shape)), on, key, 2));
}

static bool polygon_geometry(const polygon_shape *s, b2Polygon *shape)
{
    const int count = s->count;
    if (count < 3 || count > 8 || !geometry_float(s->radius) || s->radius < 0) return false;
    b2Vec2 points[8];
    for (int i = 0; i < count; i++) {
        const purr_float2 *p = &s->points[i];
        if (!p || !geometry_point(*p)) return false;
        points[i] = scene_vec(*p);
    }
    const b2Hull hull = b2ComputeHull(points, count);
    if (hull.count < 3 || !b2ValidateHull(&hull)) return false;
    *shape = b2MakePolygon(&hull, s->radius);
    return true;
}
static bool polygon_proxy(const polygon_shape *s, float angle, b2ShapeProxy *proxy)
{
    b2Polygon shape;
    if (!real(angle) || !polygon_geometry(s, &shape)) return false;
    *proxy = b2MakeOffsetProxy(shape.vertices, shape.count, shape.radius, b2Vec2_zero, rot_of(angle));
    return true;
}
// The hull of a polygon's points costs more than everything else asked of one, and the same points are asked
// about again: by the look that's owed right after the one that asked (others.inc), and by each asking after
// their run was written. What points came to is kept under the points themselves, compared whole, so a hull given
// back is the one they'd come to again, and nothing of it is the match's. For the package's own systems, which
// run one at a time (a query, which a game's system may make beside others, makes its hull itself).
enum { HULLS = 4096 };
typedef struct hull_kept {
    purr_float2 points[8];
    int32_t count; // 0 where nothing is kept
    float radius;
    bool made;
    b2Polygon shape;
} hull_kept;
static hull_kept *hulls;
static bool polygon_geometry_kept(const polygon_shape *s, b2Polygon *shape)
{
    const int count = s->count;
    if (count < 3 || count > 8) return false; // As polygon_geometry says of it, before any point is read
    const size_t size = (size_t)count * sizeof *s->points;
    const uint64_t of = purr_hash_end(purr_hash_more(purr_hash_more(PURR_HASH_START, &s->radius, sizeof s->radius), s->points, size));
    if (!hulls) hulls = purr_alloc_zeroed(HULLS, sizeof *hulls);
    hull_kept *k = &hulls[of & (HULLS - 1u)];
    if (k->count != count || memcmp(&k->radius, &s->radius, sizeof s->radius) || memcmp(k->points, s->points, size)) {
        k->made = polygon_geometry(s, &k->shape);
        memcpy(k->points, s->points, size);
        k->radius = s->radius;
        k->count = count;
    }
    if (k->made) *shape = k->shape;
    return k->made;
}
// For tests: the polygon `count` points and a radius come to, through what's kept of hulls (`kept`) or made of
// the points as it was before any was (shapes_test.c holds the one to the other): how many vertices, 0 for
// points that make none, and into `out` the 8 vertices and normals there's room for, the radius and the centroid.
int32_t b2t_hull(const purr_float2 *points, const int32_t count, const float radius, const bool kept, float *out)
{
    polygon_shape s = {.count = count, .radius = radius};
    if (count > 0 && count <= 8) memcpy(s.points, points, (size_t)count * sizeof *points);
    b2Polygon shape = {0};
    if (!(kept ? polygon_geometry_kept(&s, &shape) : polygon_geometry(&s, &shape))) return 0;
    memcpy(out, shape.vertices, sizeof shape.vertices);
    memcpy(out + 16, shape.normals, sizeof shape.normals);
    out[32] = shape.radius;
    out[33] = shape.centroid.x;
    out[34] = shape.centroid.y;
    return shape.count;
}
static int polygon_plan(int64_t on, const polygon_shape *s, const collision_filter *filter, bool filtered, b2ShapeDef *def,
                        b2Polygon *shape, uint64_t *key)
{
    if (!b2Body_IsValid(body_of(active, on))) return SHAPE_NOT_NOW;
    if (!polygon_geometry_kept(s, shape) || !material_valid(s->density, s->friction, s->bounce)) return SHAPE_NEVER;
    if (!key) return SHAPE_MADE;
    *def = fixture_def(s->density, s->friction, s->bounce, s->sensor, s->off, filter, filtered);
    const uint64_t of = fixture_key(3, on, def, shape->vertices, (size_t)shape->count * sizeof *shape->vertices);
    *key = purr_hash_more(of, &shape->radius, sizeof shape->radius);
    return SHAPE_MADE;
}
// Box2D's polygons are convex: one that turns inward is made as the convex shape around it, larger than it was given, which
// nothing else says. Looked at as the shape is made, and only where the hull left a point out: one further inside it than
// what Box2D takes for a straight side
static void polygon_filled_said(const purr_entity entity, const int64_t on, const polygon_shape *s, const b2Polygon *made)
{
    if (made->count >= s->count || s->off || purr_entity_is_null(entity)) return;
    int inward = -1;
    float by = 4 * 0.005f;
    for (int i = 0; i < s->count; i++) {
        float within = FLT_MAX;
        for (int k = 0; k < made->count; k++) {
            const float d = b2Dot(b2Sub(made->vertices[k], scene_vec(s->points[i])), made->normals[k]);
            if (d < within) within = d;
        }
        if (within > by) by = within, inward = i;
    }
    if (inward < 0) return;
    float at[2];
    char who[256], key[320], text[800];
    const char *words = purr_entity_words(tick_entities, entity);
    purr_refused_who(who, sizeof who, words, joint_place(on, at), 2);
    snprintf(key, sizeof key, "Box2D polygon of %s: inward", words ? words : "");
    snprintf(text, sizeof text, "purr: Box2D: the polygon of %s is larger than its points: it turns inward at point %d, (%g, %g), and Box2D's are "
             "convex, so that's filled. Split it into convex ones", who, inward, (double)s->points[inward].x, (double)s->points[inward].y);
    purr_debug_error_once(key, text);
}

fixture b2t_sync_polygon(const fixture *old, purr_entity owner, int64_t on, const polygon_shape *s, const collision_filter *filter, bool filtered)
{
    b2ShapeDef def;
    b2Polygon shape;
    uint64_t key;
    if (polygon_plan(on, s, filter, filtered, &def, &shape, &key) != SHAPE_MADE) return fixture_invalid(old, owner, on, 3, s);
    if (fixture_kept(old, on, key, 3)) return *old;
    polygon_filled_said(owner, on, s, &shape);
    b2t_drop_fixture(old);
    return remade(old, fixture_made(shape_handle(b2CreatePolygonShape(body_of(active, on), &def, &shape)), on, key, 3));
}

// ...and a segment
static bool segment_valid(const segment_shape *s)
{
    if (!geometry_point(s->a) || !geometry_point(s->b)) return false;
    return !(b2DistanceSquared(scene_vec(s->a), scene_vec(s->b)) <= 0.005f * 0.005f);
}
static bool segment_proxy(const segment_shape *s, float angle, b2ShapeProxy *proxy)
{
    if (!segment_valid(s) || !real(angle)) return false;
    const b2Vec2 points[] = {scene_vec(s->a), scene_vec(s->b)};
    *proxy = b2MakeOffsetProxy(points, 2, 0, b2Vec2_zero, rot_of(angle));
    return true;
}
static int segment_plan(int64_t on, const segment_shape *s, const collision_filter *filter, bool filtered, b2ShapeDef *def, uint64_t *key)
{
    if (!b2Body_IsValid(body_of(active, on))) return SHAPE_NOT_NOW;
    if (!segment_valid(s) || !material_valid(0, s->friction, s->bounce)) return SHAPE_NEVER;
    if (!key) return SHAPE_MADE;
    *def = fixture_def(0, s->friction, s->bounce, s->sensor, s->off, filter, filtered);
    const float geometry[] = {s->a.x, s->a.y, s->b.x, s->b.y};
    *key = fixture_key(4, on, def, geometry, sizeof geometry);
    return SHAPE_MADE;
}
fixture b2t_sync_segment(const fixture *old, purr_entity owner, int64_t on, const segment_shape *s, const collision_filter *filter, bool filtered)
{
    b2ShapeDef def;
    uint64_t key;
    if (segment_plan(on, s, filter, filtered, &def, &key) != SHAPE_MADE) return fixture_invalid(old, owner, on, 4, s);
    if (fixture_kept(old, on, key, 4)) return *old;
    b2t_drop_fixture(old);
    const b2Segment shape = {scene_vec(s->a), scene_vec(s->b)};
    return remade(old, fixture_made(shape_handle(b2CreateSegmentShape(body_of(active, on), &def, &shape)), on, key, 4));
}

static int chain_plan(int64_t on, const purr_float2 *source, int32_t count, float friction, float bounce, bool loop, bool off,
                      const collision_filter *filter, bool filtered, b2ShapeDef *material_def, uint64_t *key)
{
    const b2BodyId body_id = body_of(active, on);
    if (!b2Body_IsValid(body_id) || b2Body_GetType(body_id) == b2_dynamicBody) return SHAPE_NOT_NOW;
    if (count < (loop ? 3 : 2) || count > INT32_MAX / (int)sizeof(b2ChainSegment) || !material_valid(0, friction, bounce)) return SHAPE_NEVER;
    uint64_t of = 0;
    if (key) {
        *material_def = fixture_def(0, friction, bounce, false, off, filter, filtered);
        of = fixture_key(5, on, material_def, &loop, sizeof loop);
    }
    b2Vec2 previous = {0}, first = {0};
    for (int i = 0; i < count; i++) {
        const purr_float2 *p = &source[i];
        if (!p || !geometry_point(*p)) return SHAPE_NEVER;
        const b2Vec2 point = scene_vec(*p);
        if (i && b2DistanceSquared(previous, point) <= 0.005f * 0.005f) return SHAPE_NEVER;
        if (!i) first = point;
        previous = point;
        if (key) of = purr_hash_more(of, &point, sizeof point);
    }
    if (loop && b2DistanceSquared(previous, first) <= 0.005f * 0.005f) return SHAPE_NEVER;
    if (key) *key = of;
    return SHAPE_MADE;
}
fixture b2t_sync_chain(const fixture *old, purr_entity owner, int64_t on, const purr_float2 *source, int32_t count, float friction, float bounce, bool loop, bool off, const collision_filter *filter, bool filtered)
{
    const b2BodyId body_id = body_of(active, on);
    b2ShapeDef material_def;
    uint64_t key;
    if (chain_plan(on, source, count, friction, bounce, loop, off, filter, filtered, &material_def, &key) != SHAPE_MADE) {
        const chain_asked asked_for = {.points = source, .count = count, .friction = friction, .bounce = bounce, .loop = loop, .off = off};
        return fixture_invalid(old, owner, on, 5, &asked_for);
    }
    if (fixture_kept(old, on, key, 5)) return *old;
    b2t_drop_fixture(old);
    b2Vec2 *points = purr_alloc((size_t)count * sizeof *points);
    for (int i = 0; i < count; i++) points[i] = scene_vec(source[i]);
    b2ChainDef def = b2DefaultChainDef();
    def.points = points; def.pointCount = count; def.isLoop = loop;
    if (!loop) {
        def.ghost1 = b2Sub(b2MulSV(2, points[0]), points[1]);
        def.ghost2 = b2Sub(b2MulSV(2, points[count - 1]), points[count - 2]);
    }
    def.materials = &material_def.material; def.materialCount = 1;
    def.filter = material_def.filter; def.enableSensorEvents = true;
    const b2ChainId id = b2CreateChain(body_id, &def);
    free(points);
    if (id.index1) {
        const int segments_count = b2Chain_GetSegmentCount(id);
        b2ShapeId *segments = purr_alloc((size_t)segments_count * sizeof *segments);
        const int got = b2Chain_GetSegments(id, segments, segments_count);
        for (int i = 0; i < got; i++) {
            b2Shape_EnableContactEvents(segments[i], true);
            b2Shape_EnableHitEvents(segments[i], true);
        }
        free(segments);
    }
    return fixture_made(handle(id.index1, id.generation), on, key, 5);
}

met b2t_cast_capsule(const capsule *shape, purr_float2 from, float angle, purr_float2 to, int64_t ignore, bool include_sensors, float skin)
{
    b2ShapeProxy proxy;
    if (!asked || !real2(from) || !real2(to) || !capsule_proxy(shape, angle, &proxy)) return (met){0};
    return cast(&proxy, from, to, ignore, include_sensors, skin);
}
void b2t_cast_capsule_all(purr_list_out *out, const capsule *shape, purr_float2 from, float angle, purr_float2 to, int64_t ignore, bool sensors, float skin)
{
    purr_list_out_count(out, 0);
    b2ShapeProxy proxy;
    if (!capsule_proxy(shape, angle, &proxy)) return;
    cast_all(out, &proxy, from, to, ignore, sensors, skin);
}
int32_t b2t_overlap_capsule(const capsule *shape, purr_float2 at, float angle, bool include_sensors, bool parts, purr_list_out *out)
{
    b2ShapeProxy proxy;
    if (!asked || !real2(at) || !capsule_proxy(shape, angle, &proxy)) return 0;
    return overlap(&proxy, at, include_sensors, parts, out);
}
void b2t_scene_rest_capsule(const collider *colliders, const int32_t count, const int32_t *near_way, const int32_t near_count,
                        const capsule *shape, const purr_float2 from, const float angle, const int64_t ignore)
{
    b2ShapeProxy proxy;
    if (capsule_proxy(shape, angle, &proxy)) scene_rest(colliders, count, near_way, near_count, &proxy, from, ignore);
}

met b2t_scene_cast_capsule(const collider *c, const capsule *shape, purr_float2 from, float angle, purr_float2 to, float skin)
{
    b2ShapeProxy proxy;
    if (!capsule_proxy(shape, angle, &proxy)) return (met){0};
    return scene_cast(c, proxy, from, to, skin, true);
}
bool b2t_scene_overlap_capsule(const collider *c, const capsule *shape, purr_float2 at, float angle)
{
    b2ShapeProxy proxy;
    if (!capsule_proxy(shape, angle, &proxy)) return false;
    return scene_overlap(c, proxy, at);
}
scene_bounds b2t_capsule_bounds(const capsule *shape, float rotation, purr_float2 from, purr_float2 to)
{
    b2ShapeProxy proxy;
    if (!capsule_proxy(shape, rotation, &proxy)) return (scene_bounds){0};
    return proxy_bounds(proxy.points, proxy.count, proxy.radius, from, to);
}

met b2t_cast_polygon(const polygon_shape *shape, purr_float2 from, float angle, purr_float2 to, int64_t ignore, bool include_sensors, float skin)
{
    b2ShapeProxy proxy;
    if (!asked || !real2(from) || !real2(to) || !polygon_proxy(shape, angle, &proxy)) return (met){0};
    return cast(&proxy, from, to, ignore, include_sensors, skin);
}
void b2t_cast_polygon_all(purr_list_out *out, const polygon_shape *shape, purr_float2 from, float angle, purr_float2 to, int64_t ignore, bool sensors, float skin)
{
    purr_list_out_count(out, 0);
    b2ShapeProxy proxy;
    if (!polygon_proxy(shape, angle, &proxy)) return;
    cast_all(out, &proxy, from, to, ignore, sensors, skin);
}
int32_t b2t_overlap_polygon(const polygon_shape *shape, purr_float2 at, float angle, bool include_sensors, bool parts, purr_list_out *out)
{
    b2ShapeProxy proxy;
    if (!asked || !real2(at) || !polygon_proxy(shape, angle, &proxy)) return 0;
    return overlap(&proxy, at, include_sensors, parts, out);
}
void b2t_scene_rest_polygon(const collider *colliders, const int32_t count, const int32_t *near_way, const int32_t near_count,
                        const polygon_shape *shape, const purr_float2 from, const float angle, const int64_t ignore)
{
    b2ShapeProxy proxy;
    if (polygon_proxy(shape, angle, &proxy)) scene_rest(colliders, count, near_way, near_count, &proxy, from, ignore);
}

met b2t_scene_cast_polygon(const collider *c, const polygon_shape *shape, purr_float2 from, float angle, purr_float2 to, float skin)
{
    b2ShapeProxy proxy;
    if (!polygon_proxy(shape, angle, &proxy)) return (met){0};
    return scene_cast(c, proxy, from, to, skin, true);
}
bool b2t_scene_overlap_polygon(const collider *c, const polygon_shape *shape, purr_float2 at, float angle)
{
    b2ShapeProxy proxy;
    if (!polygon_proxy(shape, angle, &proxy)) return false;
    return scene_overlap(c, proxy, at);
}
scene_bounds b2t_polygon_bounds(const polygon_shape *shape, float rotation, purr_float2 from, purr_float2 to)
{
    b2ShapeProxy proxy;
    if (!polygon_proxy(shape, rotation, &proxy)) return (scene_bounds){0};
    return proxy_bounds(proxy.points, proxy.count, proxy.radius, from, to);
}

met b2t_cast_segment(const segment_shape *shape, purr_float2 from, float angle, purr_float2 to, int64_t ignore, bool include_sensors, float skin)
{
    b2ShapeProxy proxy;
    if (!asked || !real2(from) || !real2(to) || !segment_proxy(shape, angle, &proxy)) return (met){0};
    return cast(&proxy, from, to, ignore, include_sensors, skin);
}
void b2t_cast_segment_all(purr_list_out *out, const segment_shape *shape, purr_float2 from, float angle, purr_float2 to, int64_t ignore, bool sensors, float skin)
{
    purr_list_out_count(out, 0);
    b2ShapeProxy proxy;
    if (!segment_proxy(shape, angle, &proxy)) return;
    cast_all(out, &proxy, from, to, ignore, sensors, skin);
}
int32_t b2t_overlap_segment(const segment_shape *shape, purr_float2 at, float angle, bool include_sensors, bool parts, purr_list_out *out)
{
    b2ShapeProxy proxy;
    if (!asked || !real2(at) || !segment_proxy(shape, angle, &proxy)) return 0;
    return overlap(&proxy, at, include_sensors, parts, out);
}
void b2t_scene_rest_segment(const collider *colliders, const int32_t count, const int32_t *near_way, const int32_t near_count,
                        const segment_shape *shape, const purr_float2 from, const float angle, const int64_t ignore)
{
    b2ShapeProxy proxy;
    if (segment_proxy(shape, angle, &proxy)) scene_rest(colliders, count, near_way, near_count, &proxy, from, ignore);
}

met b2t_scene_cast_segment(const collider *c, const segment_shape *shape, purr_float2 from, float angle, purr_float2 to, float skin)
{
    b2ShapeProxy proxy;
    if (!segment_proxy(shape, angle, &proxy)) return (met){0};
    return scene_cast(c, proxy, from, to, skin, true);
}
bool b2t_scene_overlap_segment(const collider *c, const segment_shape *shape, purr_float2 at, float angle)
{
    b2ShapeProxy proxy;
    if (!segment_proxy(shape, angle, &proxy)) return false;
    return scene_overlap(c, proxy, at);
}
scene_bounds b2t_segment_bounds(const segment_shape *shape, float rotation, purr_float2 from, purr_float2 to)
{
    b2ShapeProxy proxy;
    if (!segment_proxy(shape, rotation, &proxy)) return (scene_bounds){0};
    return proxy_bounds(proxy.points, proxy.count, proxy.radius, from, to);
}

static bool source_span(purr_list stored, uint32_t offset, const void *bytes, uint32_t count)
{
    purr_list_cache cache = {0};
    const uint8_t *p = bytes;
    for (uint32_t done = 0; done < count;) {
        const uint32_t at = offset + done;
        const void *to = purr_list_cached_at(&cache, stored, (int32_t)at, 1);
        if (!to) return false;
        uint32_t n = cache.first + cache.count - at;
        if (n > count - done) n = count - done;
        if (memcmp(to, p + done, n)) return false;
        done += n;
    }
    return true;
}
typedef struct fixture_record { fixture state; purr_list shapes, source; } fixture_record;
typedef struct fixture_entry { int64_t order; purr_entity key; purr_list shapes; } fixture_entry;
typedef struct fixture_change { purr_entity entity; fixture state; int32_t kind; bool sensor; uint8_t padding[3]; } fixture_change;
typedef struct pending_fixture { fixture_change change; uint8_t source[64]; uint32_t size; } pending_fixture;
_Static_assert(sizeof(fixture_record) == 48 && sizeof(fixture_entry) == 32 && sizeof(fixture_change) == 56, "fixture record ABI changed");
static uint32_t fixture_entity_hash(const void *key) { return purr_map_hash_bytes(key, sizeof(purr_entity)); }
static bool fixture_entity_equal(const void *a, const void *b) { return memcmp(a, b, sizeof(purr_entity)) == 0; }
static const purr_map_kind fixture_map_kind = {sizeof(fixture_entry), offsetof(fixture_entry, key), fixture_entity_hash, fixture_entity_hash, fixture_entity_equal};
static pending_fixture *fixture_changes;
static uint32_t fixture_changes_count, fixture_changes_room;

// Begin, before the tick's shapes are looked at. `forget`: it went through every entity's shapes (a tick in
// which an entity came, went or changed what it has, taken the long way), and every copy of a shape's bytes is
// forgotten as it was before any tick was taken the short way. One that looked at the changed entities' shapes
// alone forgot the copies of the ones it dropped (source_forget).
static void owed_none(void); // others.inc
void b2t_begin_fixture_changes(bool forget)
{
    fixture_changes_count = 0;
    owed_none();
    if (forget) {
        active->shape_epoch += 1;
        if (!active->shape_epoch) {
            if (active->shape_sources) memset(active->shape_sources, 0, (size_t)active->shape_sources_room * sizeof *active->shape_sources);
            active->shape_epoch = 1;
        }
        active->shapes_at = moment(); // No shape's bytes are the world's from here: no run is left alone by them
    }
}
int32_t b2t_count_fixture_changes(void) { return (int32_t)fixture_changes_count; }
fixture_change b2t_read_fixture_change(int32_t i)
{
    return i >= 0 && (uint32_t)i < fixture_changes_count ? fixture_changes[i].change : (fixture_change){0};
}
void b2t_read_fixture_source(int32_t i, purr_list_out *out)
{
    purr_list_out_count(out, 0);
    if (i < 0 || (uint32_t)i >= fixture_changes_count) return;
    const pending_fixture *p = &fixture_changes[i];
    memcpy(purr_list_out_room(out, p->size), p->source, p->size);
    purr_list_out_count(out, p->size);
}

// Common boxes and circles compare their source bytes in place. Only edits
// cross back through Purr's ownership-aware list/map writers.
//
// What a look does for a row rests on the row (whose it is, the body it's on, the shape's fields) and on the
// match's record of the shape (Physics.fixtures, with the bytes it was made from): nothing, where the record is
// on the row's body and of the row's bytes, and where there's no record and no shape can be made of the bytes.
//
// **The copies.** C's world keeps, for a body's box and for its circle, the row that was last found to be as its
// record is (shape_sources: the entity, the body, the bytes), so that most rows are found so by comparing them
// with that and the record isn't looked up. A copy is put down where the record was found of those bytes, or is
// made of them this tick (RecordFixtures), and it's forgotten wherever a record goes or is made again
// (source_forget, in b2t_drop_fixture, which everything that drops a shape goes through), in a world made from
// an image, and all of them in a tick that went through every entity's shapes (b2t_begin_fixture_changes). It
// names the entity: two entities whose Bodies name one body (a copy of a Body) each have their own record, and
// the copy is of one of them. So a row that passes against the copy is a row whose record is as it says.
// With nothing kept (b2t_keep) no copy is asked, and every record is looked up.
//
// **The chunks.** A chunk whose every row was found with nothing to do is kept (kept.inc), and left alone while
// nothing has written its rows:
// - By its rows' version, in a world that isn't sharded. Nothing changes a box's or a circle's record but a
//   look that finds the row other than it (this run going through its rows: a run that records a change
//   touches its bodies' ids, so it's another version from then on, and a match set back to before has the rows
//   at a version nothing was kept by after), and Begin, which drops the record of an entity that no longer has
//   the shape or the Body (its row left the run: another version) or whose Body names another body than the
//   record (never a row found as its record is). So what was found of the rows at a version is so in every
//   world that has them at it. A row whose body C's world hasn't, and one whose shape is as its bytes make it
//   though they aren't the bytes it was made from, rest on C's world: their run isn't kept.
// - In a sharded world, where a shape goes with its entity to another shard without a row of this one saying
//   so, by what the rows hold and by the number the copies are at (world.shapes_at), as before: a run every row
//   of which passed against its copy, which the same bytes against the same copies do again. The number is
//   another whenever a copy is put down or forgotten.
static uint64_t shape_run_key(const purr_rows *rows, const int kind, const bool filtered, bool *versioned)
{
    *versioned = !purr_shard_world_now();
    if (!keeping || !purr_rows_count(rows)) return 0;
    uint64_t content = PURR_HASH_START;
    uint64_t version = PURR_HASH_START;
    if (!purr_rows_same(rows, PURR_ROWS_ENTITIES, 0, 0, &content, &version)
        || !purr_rows_same(rows, 0, offsetof(body, id), sizeof(int64_t), &content, &version)
        || !purr_rows_same(rows, 1, 0, kind == 0 ? sizeof(box) : sizeof(circle), &content, &version)
        || (filtered && !purr_rows_same(rows, 2, 0, sizeof(collision_filter), &content, &version))) return 0;
    const char tag = (char)((filtered ? 'f' : 'F') + kind);
    return *versioned ? run_key(rows, tag, version) : world_run_key(rows, tag, content, active->shapes_at);
}

// The world's copy of a body's box or circle, with room made for it
static shape_source *shape_copy(const uint32_t at)
{
    if (at >= active->shape_sources_room) {
        uint32_t room = active->shape_sources_room ? active->shape_sources_room : 128;
        while (room <= at) {
            if (room > (1u << 30) / (2 * sizeof(shape_source))) purr_out_of_memory();
            room *= 2;
        }
        active->shape_sources = purr_realloc(active->shape_sources, (size_t)active->shape_sources_room * sizeof *active->shape_sources,
                                            (size_t)room * sizeof *active->shape_sources);
        memset(active->shape_sources + active->shape_sources_room, 0, (size_t)(room - active->shape_sources_room) * sizeof *active->shape_sources);
        active->shape_sources_room = room;
    }
    return &active->shape_sources[at];
}

// Asked by chunk (purr/rows.h, By chunk), a row whose record is as it says is left, its copy put down where it had none;
// any other is due, and its shape is made, made again or dropped as it's handed over. What a row is asked by is its own
// (its record, its body), which no other row's look changes: a copy another entity's row put over it only has its record
// looked up.
static void attach_shape_rows(purr_rows *rows, physics *p, int kind, bool filtered)
{
    const uint32_t count = purr_rows_count(rows);
    const bool asked = purr_rows_asked(rows);
    bool versioned = false;
    const uint64_t key = asked ? shape_run_key(rows, kind, filtered, &versioned) : 0;
    if (asked && kept_has(key)) return;
    bool passed = true;    // Every row is as the world's copy of it
    bool nothing = true;   // ...or as its record, or has none and no shape to make: nothing to do while it's as it is
    bool recorded = false; // A row's shape was made, made again or dropped
    const purr_entity *entities = purr_rows_entities(rows);
    const int32_t *lo = purr_rows_ints(rows, 0, offsetof(body, id));
    const int32_t *hi = purr_rows_ints(rows, 0, offsetof(body, id) + 4);
    const uint32_t shape_size = kind == 0 ? sizeof(box) : sizeof(circle);
    const uint32_t lanes_count = shape_size / 4;
    const int32_t *lanes[8];
    const int32_t *filter_lanes[6] = {0};
    for (uint32_t j = 0; j < lanes_count; j++) lanes[j] = purr_rows_ints(rows, 1, j * 4);
    if (filtered) for (uint32_t j = 0; j < 6; j++) filter_lanes[j] = purr_rows_ints(rows, 2, j * 4);
    for (uint32_t i = 0; i < count; i++) {
        if (!purr_rows_has(rows, i)) continue;
        const int64_t on = (int64_t)((uint64_t)(uint32_t)lo[i] | (uint64_t)(uint32_t)hi[i] << 32);
        const uint32_t at = (uint32_t)lo[i] * 2u + (uint32_t)kind;
        const shape_source *copy = at < active->shape_sources_room ? &active->shape_sources[at] : NULL;
        if (asked && keeping && copy && copy->body == on && copy->epoch == active->shape_epoch && copy->words[14] == (uint32_t)filtered
            && purr_entity_equal(copy->entity, entities[i])) {
            bool same = true;
            for (uint32_t j = 0; same && j < lanes_count; j++) same = copy->words[j] == (uint32_t)lanes[j][i];
            if (filtered) for (uint32_t j = 0; same && j < 6; j++) same = copy->words[8 + j] == (uint32_t)filter_lanes[j][i];
            if (same) continue;
        }
        passed = false;
        if (!b2Body_IsValid(body_of(active, on))) {
            nothing = false; // Nothing here says when C's world would have it
            continue;
        }
        box shape = {0};
        circle round = {0};
        collision_filter filter = {0};
        if (kind == 0) purr_rows_get(rows, 1, i, &shape);
        else purr_rows_get(rows, 1, i, &round);
        if (filtered) purr_rows_get(rows, 2, i, &filter);
        const void *const fields = kind == 0 ? (const void *)&shape : (const void *)&round;
        uint8_t source[64] = {0};
        memcpy(source, fields, shape_size);
        memcpy(source + shape_size, &filter, sizeof filter);
        source[shape_size + sizeof filter] = filtered;
        const uint32_t size = shape_size + sizeof filter + 1;
        const int32_t entry_index = purr_map_find(p->fixtures, &fixture_map_kind, &entities[i]);
        const fixture_entry *entry = entry_index >= 0 ? purr_map_entry(p->fixtures, entry_index, &fixture_map_kind) : NULL;
        const fixture_record *record = entry ? purr_list_at(entry->shapes, kind, sizeof(fixture_record)) : NULL;
        const fixture old = record ? record->state : (fixture){0};
        if (!(record && old.body == on && old.id && purr_list_count(record->source) == (int32_t)size && source_span(record->source, 0, source, size))) {
            if (asked) {
                // No shape, and none can be made of these fields: nothing to do while the row is as it is
                if (!old.id && !old.signature && !(kind == 0 ? box_valid(&shape) : circle_valid(&round))) {
                    shape_said(entities[i], on, kind, fields);
                    continue;
                }
                purr_rows_due(rows, i);
                nothing = false;
                continue;
            }
            const fixture current = kind == 0 ? b2t_sync_box(&old, entities[i], on, &shape, &filter, filtered)
                                              : b2t_sync_circle(&old, entities[i], on, &round, &filter, filtered);
            // Nothing to record: a shape that C's world still has as these fields make it
            if (current.id == old.id && current.signature == old.signature) continue;
            if (fixture_changes_count == fixture_changes_room) {
                uint32_t room = fixture_changes_room ? fixture_changes_room * 2 : 64;
                if (room > (1u << 30) / sizeof(pending_fixture)) purr_out_of_memory();
                fixture_changes = purr_realloc(fixture_changes, (size_t)fixture_changes_room * sizeof *fixture_changes,
                                              (size_t)room * sizeof *fixture_changes);
                fixture_changes_room = room;
            }
            pending_fixture *change = &fixture_changes[fixture_changes_count++];
            memset(change, 0, sizeof *change);
            change->change.entity = entities[i]; change->change.state = current; change->change.kind = kind;
            change->change.sensor = kind == 0 ? shape.sensor : round.sensor;
            memcpy(change->source, source, size); change->size = size;
            recorded = true;
            if (!current.id) continue; // Dropped, and nothing made: no copy (source_forget)
        }
        // The row's record is of these bytes, or is from RecordFixtures on: the world's copy of them
        shape_source *const cached = shape_copy(at);
        active->shapes_at = moment();
        cached->entity = entities[i]; cached->body = on; cached->epoch = active->shape_epoch; cached->words[14] = filtered;
        for (uint32_t j = 0; j < lanes_count; j++) cached->words[j] = (uint32_t)lanes[j][i];
        if (filtered) for (uint32_t j = 0; j < 6; j++) cached->words[8 + j] = (uint32_t)filter_lanes[j][i];
    }
    // A change that's recorded is another record for a row that's as it was (above, and changed.inc)
    if (recorded) purr_rows_touch(rows, 0, offsetof(body, id));
    else if (asked && (versioned ? nothing : passed)) kept_add(key);
}
void b2t_attach_box_rows(purr_rows *rows, physics *p) { attach_shape_rows(rows, p, 0, false); }
void b2t_attach_filtered_box_rows(purr_rows *rows, physics *p) { attach_shape_rows(rows, p, 0, true); }
void b2t_attach_circle_rows(purr_rows *rows, physics *p) { attach_shape_rows(rows, p, 1, false); }
void b2t_attach_filtered_circle_rows(purr_rows *rows, physics *p) { attach_shape_rows(rows, p, 1, true); }
