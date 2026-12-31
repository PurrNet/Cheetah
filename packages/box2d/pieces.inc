// Included by bridge.c after parts.inc. The shapes of an entity's Pieces (box2d.purr): each piece is one shape of
// Box2D's, made and dropped by itself, so that of many only the ones that differ are touched. An Edge is one of a chain's
// segments with no chain: it knows the point before it and the one after it, and what slides over a row of them catches
// on none.

typedef struct piece { int32_t kind, end; float radius; } piece;
typedef struct pieces_like { float density, friction, bounce; bool sensor, off; uint8_t padding[2]; } pieces_like;
_Static_assert(sizeof(piece) == 12 && sizeof(pieces_like) == 16, "box2d.purr's types changed: these are theirs");

enum { PIECE_POLYGON, PIECE_EDGE, PIECE_SEGMENT, PIECE_CAPSULE };

// Box2D takes two points this near for one
static bool pieces_apart(const purr_float2 a, const purr_float2 b)
{
    return b2DistanceSquared(scene_vec(a), scene_vec(b)) > 0.005f * 0.005f;
}

// The entities whose Pieces' shapes were recorded in this tick (AttachPieces), whose rows are touched after
static purr_entity *recorded_pieces;
static int32_t recorded_pieces_count, recorded_pieces_room;

// Before a tick's first system
static void pieces_start(void)
{
    recorded_pieces_count = 0;
}

void b2t_pieces_recorded(const purr_entity entity)
{
    recorded_pieces = grown(recorded_pieces, recorded_pieces_count, &recorded_pieces_room, sizeof *recorded_pieces);
    recorded_pieces[recorded_pieces_count++] = entity;
}

static void touch_pieces(purr_rows *rows, const size_t field)
{
    if (!purr_rows_asked(rows)) return; // None is ever due: it's done as each chunk is asked about
    for (int32_t k = 0; k < recorded_pieces_count; k++) {
        const purr_location at = purr_entity_location(rows->entities, recorded_pieces[k]);
        if (at.archetype != rows->archetype || at.row >> rows->columns->shift != rows->chunk) continue;
        purr_rows_touch(rows, 0, field);
        return;
    }
}

void b2t_touch_pieces(purr_rows *rows, physics *p)
{
    (void)p;
    touch_pieces(rows, offsetof(body, id));
}

void b2t_touch_part_pieces(purr_rows *rows, physics *p)
{
    (void)p;
    touch_pieces(rows, offsetof(part, of));
}

// What tells each piece from another: its kind, its radius and its points
void b2t_hash_pieces(const purr_float2 *points, const int32_t count, const piece *all, const int32_t pieces, purr_list_out *out)
{
    int64_t *to = purr_list_out_room(out, (uint32_t)pieces);
    int32_t from = 0;
    for (int32_t i = 0; i < pieces; i++) {
        const int32_t end = all[i].end < from ? from : all[i].end > count ? count : all[i].end;
        uint64_t h = purr_hash_more(PURR_HASH_START, &all[i].kind, sizeof all[i].kind);
        h = purr_hash_more(h, &all[i].radius, sizeof all[i].radius);
        to[i] = (int64_t)purr_hash_end(purr_hash_more(h, points + from, (size_t)(end - from) * sizeof *points));
        from = end;
    }
    purr_list_out_count(out, (uint32_t)pieces);
}

// ...and the settings all of an entity's have, on their body
int64_t b2t_hash_pieces_like(const int64_t on, const pieces_like *like, const collision_filter *filter, const bool filtered, const bool dynamic)
{
    uint64_t h = purr_hash_more(PURR_HASH_START, &on, sizeof on);
    h = purr_hash_more(h, &like->density, 3 * sizeof(float));
    h = purr_hash_more(h, &like->sensor, 2 * sizeof(bool));
    h = purr_hash_more(h, &dynamic, sizeof dynamic);
    if (filtered) {
        h = purr_hash_more(h, &filter->category, 2 * sizeof(int64_t));
        h = purr_hash_more(h, &filter->group, sizeof filter->group);
        h = purr_hash_more(h, &filter->off, 2 * sizeof(bool));
    }
    return (int64_t)purr_hash_end(h);
}

// Why Box2D would make nothing of a piece, or NULL
static const char *piece_wrong(const piece *of, const purr_float2 *p, const int32_t count, const pieces_like *like, const bool dynamic,
                               purr_refused_number *wrong, char *why, const size_t size)
{
    static const int least[] = {3, 4, 2, 2}, most[] = {8, 4, 2, 2};
    static const char *const names[] = {"Polygon", "Edge", "Segment", "Capsule"};
    if (of->kind < PIECE_POLYGON || of->kind > PIECE_CAPSULE) {
        snprintf(why, size, "a piece's kind is %d, which is none of PieceKind's", of->kind);
        return "kind";
    }
    if (count < least[of->kind] || count > most[of->kind]) {
        if (least[of->kind] == most[of->kind]) snprintf(why, size, "a piece that's a %s has %d points, and takes %d. Give it those", names[of->kind], count, least[of->kind]);
        else snprintf(why, size, "a piece that's a %s has %d points, and takes %d to %d. %s", names[of->kind], count, least[of->kind], most[of->kind],
                      count < least[of->kind] ? "Add them" : "Split it into several");
        return "points";
    }
    if (of->kind == PIECE_EDGE && dynamic) {
        snprintf(why, size, "its body is Dynamic, and an Edge has no inside to weigh. Make the body Static or Kinematic, or use polygons");
        return "dynamic";
    }
    if (of->kind == PIECE_EDGE && like->sensor) {
        snprintf(why, size, "it's a sensor, and nothing can be in an Edge. Use polygons");
        return "sensor";
    }
    for (int32_t i = 0; i < count; i++) {
        if (wrong_places(wrong, p[i], "points")) return wrong->name;
        if (i && of->kind != PIECE_POLYGON && of->kind != PIECE_CAPSULE && !pieces_apart(p[i - 1], p[i])) {
            snprintf(why, size, "two points of a piece that's a %s, at (%g, %g), are less than 0.005 apart. Leave the piece out", names[of->kind],
                     (double)p[i].x, (double)p[i].y);
            return "near points";
        }
    }
    if (of->kind == PIECE_CAPSULE && !purr_refused_check(wrong, of->radius, PURR_NUMBER_SIZE, "radius")) return wrong->name;
    if (of->kind == PIECE_POLYGON && !purr_refused_check(wrong, of->radius, PURR_NUMBER_SPAN, "radius")) return wrong->name;
    if (wrong_material(wrong, like->density, like->friction, like->bounce)) return wrong->name;
    return NULL;
}

static int64_t piece_made(const purr_entity owner, const int64_t on, const b2BodyId body, const piece *of, const purr_float2 *p, const int32_t count,
                          const pieces_like *like, const b2ShapeDef *def)
{
    purr_refused_number wrong = {0};
    char why[400] = "";
    const char *reason = piece_wrong(of, p, count, like, b2Body_GetType(body) == b2_dynamicBody, &wrong, why, sizeof why);
    b2Polygon hull;
    if (!reason && of->kind == PIECE_POLYGON) {
        polygon_shape s = {.count = count, .radius = of->radius};
        memcpy(s.points, p, (size_t)count * sizeof *p);
        if (!polygon_geometry_kept(&s, &hull)) {
            snprintf(why, sizeof why, "a piece's points are all on one line, or closer than Box2D tells apart. Leave the piece out");
            reason = "flat";
        }
    }
    if (reason) {
        if (wrong.name) purr_refused_number_words(why, sizeof why, &wrong);
        float at[2];
        if (!like->off && !purr_entity_is_null(owner))
            purr_refused_shape("Box2D", "Pieces", purr_entity_words(tick_entities, owner), joint_place(on, at), 2, reason, why);
        return 0;
    }
    if (of->kind == PIECE_POLYGON) return shape_handle(b2CreatePolygonShape(body, def, &hull));
    if (of->kind == PIECE_EDGE) {
        const b2ChainSegment edge = {.ghost1 = scene_vec(p[0]), .segment = {scene_vec(p[1]), scene_vec(p[2])}, .ghost2 = scene_vec(p[3])};
        return shape_handle(b2CreateChainSegmentShape(body, def, &edge));
    }
    if (of->kind == PIECE_CAPSULE && pieces_apart(p[0], p[1])) {
        const b2Capsule capsule = {scene_vec(p[0]), scene_vec(p[1]), of->radius};
        return shape_handle(b2CreateCapsuleShape(body, def, &capsule));
    }
    if (of->kind == PIECE_CAPSULE) { // Its ends in one place: a circle
        const b2Circle round = {scene_vec(p[0]), of->radius};
        return shape_handle(b2CreateCircleShape(body, def, &round));
    }
    const b2Segment segment = {scene_vec(p[0]), scene_vec(p[1])};
    return shape_handle(b2CreateSegmentShape(body, def, &segment));
}

// The shape of each piece on a body, into `out`: the one it has (`had`), or one that's made for a piece that has none.
// 0 for one that Box2D makes nothing of, which is said, once
void b2t_make_pieces(const purr_entity owner, const int64_t on, const purr_float2 *points, const int32_t count, const piece *all, const int32_t pieces,
                     const int64_t *had, const pieces_like *like, const collision_filter *filter, const bool filtered, purr_list_out *out)
{
    int64_t *to = purr_list_out_room(out, (uint32_t)pieces);
    const b2BodyId body = body_of(active, on);
    const bool there = b2Body_IsValid(body);
    const b2ShapeDef def = fixture_def(like->density, like->friction, like->bounce, like->sensor, like->off, filter, filtered);
    int32_t from = 0;
    for (int32_t i = 0; i < pieces; i++) {
        const int32_t end = all[i].end < from ? from : all[i].end > count ? count : all[i].end;
        to[i] = had[i];
        if (!had[i] && there) {
            to[i] = piece_made(owner, on, body, &all[i], points + from, end - from, like, &def);
            if (to[i]) note('e', &to[i], sizeof to[i]);
        }
        from = end;
    }
    purr_list_out_count(out, (uint32_t)pieces);
}

// Every shape a body has, for a copy of another shard's whose shapes go (box2d.purr, DropCopyOf and LayCopied)
void b2t_body_shapes(const int64_t on, purr_list_out *out)
{
    purr_list_out_count(out, 0);
    const b2BodyId body = body_of(active, on);
    if (!b2Body_IsValid(body)) return;
    const int count = b2Body_GetShapeCount(body);
    if (count <= 0) return;
    b2ShapeId *shapes = purr_alloc((size_t)count * sizeof *shapes);
    const int got = b2Body_GetShapes(body, shapes, count);
    int64_t *to = purr_list_out_room(out, (uint32_t)got);
    for (int i = 0; i < got; i++) to[i] = shape_handle(shapes[i]);
    purr_list_out_count(out, (uint32_t)got);
    free(shapes);
}
