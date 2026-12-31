// How an entity's shapes make one friction and one bounce with those they touch (Mixing, box2d.purr), on Box2D's own
// (b2Shape_SetMixing). Included by bridge.c, in a game that has none too: nothing calls it there.

typedef struct mixing { int32_t friction, bounce; } mixing;
_Static_assert(sizeof(mixing) == 8, "Mixing is laid out as box2d.purr has it");
enum { MIX_WAYS = b2_mixTaken + 1 };

static uint32_t mixing_of(const mixing m)
{
    return ((uint32_t)m.friction < MIX_WAYS ? (uint32_t)m.friction : 0u) | ((uint32_t)m.bounce < MIX_WAYS ? (uint32_t)m.bounce << 8 : 0u);
}

// Whether the shape has it so already, or there's none to have it
static bool mixes_so(const int64_t shape, const uint32_t by)
{
    const b2ShapeId id = shape_of(active, shape);
    return !b2Shape_IsValid(id) || b2Shape_GetMixing(id) == by;
}

static void mix_shape(const int64_t shape, const uint32_t by)
{
    if (mixes_so(shape, by)) return;
    b2Shape_SetMixing(shape_of(active, shape), by);
    note('M', &shape, sizeof shape);
    note('M', &by, sizeof by);
}

#define MIXED_IN active->shapes_from // Which image C's world was made from, or none (bridge.c)

// The shapes of an entity (Physics.fixtures, colliders.inc) told how they mix, or `asked` whether they do so already
static bool mix_entity(physics *p, const purr_entity *entity, const uint32_t by, const bool asked)
{
    const int32_t at = purr_map_find(p->fixtures, &fixture_map_kind, entity);
    if (at < 0) return true;
    const purr_list kinds = ((const fixture_entry *)purr_map_entry(p->fixtures, at, &fixture_map_kind))->shapes;
    for (int32_t k = 0; k < purr_list_count(kinds); k++) {
        const purr_list shapes = ((const fixture_record *)purr_list_at(kinds, k, sizeof(fixture_record)))->shapes;
        for (int32_t n = 0; n < purr_list_count(shapes); n++) {
            const int64_t shape = *(const int64_t *)purr_list_at(shapes, n, sizeof(int64_t));
            if (!asked) mix_shape(shape, by);
            else if (!mixes_so(shape, by)) return false;
        }
    }
    return true;
}

// KeepMixing: a chunk whose every row's shapes have it is kept (kept.inc) by its rows' version, by which state C's world is
// in, and by how many shapes were made: a new one mixes as usual until it's told otherwise.
void b2t_keep_mixing(purr_rows *rows, physics *p)
{
    const uint32_t count = purr_rows_count(rows);
    const bool asked = purr_rows_asked(rows);
    uint64_t key = 0;
    if (asked) {
        uint64_t content = PURR_HASH_START, version = PURR_HASH_START;
        if (keeping && count && !purr_shard_world_now() && purr_rows_same(rows, PURR_ROWS_ENTITIES, 0, 0, &content, &version)
            && purr_rows_same(rows, 0, 0, sizeof(mixing), &content, &version)) {
            const uint64_t state[3] = {MIXED_IN, shapes_made, p->mixed};
            key = run_key(rows, 'M', purr_hash_more(version, state, sizeof state));
        }
        if (key && kept_has(key)) return;
    }
    const purr_entity *entities = purr_rows_entities(rows);
    for (uint32_t i = 0; i < count; i++) {
        if (!purr_rows_has(rows, i)) continue;
        mixing m;
        purr_rows_get(rows, 0, i, &m);
        const uint32_t by = mixing_of(m);
        if (by && !asked) p->mixed = true;
        if (!mix_entity(p, &entities[i], by, asked) || (by && !p->mixed)) purr_rows_due(rows, i);
    }
    kept_add(key);
}

// Whether a shape mixes otherwise than usual, and one whose entity's Mixing was taken away made to again (ForgetMixing)
bool b2t_mixes(const int64_t shape)
{
    return active && !mixes_so(shape, 0);
}

void b2t_unmix(const int64_t shape, int64_t *stamp)
{
    (void)stamp;
    mix_shape(shape, 0);
}

// The shapes a copy of another shard's body was given past its first `had`: Box2D lists the newest first
void b2t_mix_copied(const int64_t body, const int32_t had, const mixing *m)
{
    const b2BodyId id = body_of(active, body);
    if (!b2Body_IsValid(id)) return;
    const int count = b2Body_GetShapeCount(id);
    if (count <= had) return;
    b2ShapeId *shapes = purr_alloc((size_t)count * sizeof *shapes);
    const int got = b2Body_GetShapes(id, shapes, count);
    for (int i = 0; i < got - had; i++) mix_shape(shape_handle(shapes[i]), mixing_of(*m));
    free(shapes);
}

// For tests: how each shape C's world has on a body mixes, the newest first; how many it has, or -1 where there's no such body
int32_t b2t_body_mixing(const int64_t body, uint32_t *out, const int32_t room)
{
    if (!active) return -1;
    const b2BodyId id = body_of(active, body);
    if (!b2Body_IsValid(id)) return -1;
    b2ShapeId shapes[16];
    const int count = b2Body_GetShapes(id, shapes, 16);
    for (int i = 0; i < count && i < room; i++) out[i] = b2Shape_GetMixing(shapes[i]);
    return count;
}
