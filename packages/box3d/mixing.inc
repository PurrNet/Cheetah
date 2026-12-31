// How an entity's shapes make one friction and one bounce with those they touch (Mixing, box3d.purr), on Box3D's own
// (b3Shape_SetMixing). Included by bridge.c, in a game that has none too: nothing calls it there.

typedef struct mixing { int32_t friction, bounce; } mixing;
_Static_assert(sizeof(mixing) == 8, "Mixing is laid out as box3d.purr has it");
enum { MIX_WAYS = b3_mixTaken + 1 };

static uint32_t mixing_of(const mixing m)
{
    return ((uint32_t)m.friction < MIX_WAYS ? (uint32_t)m.friction : 0u) | ((uint32_t)m.bounce < MIX_WAYS ? (uint32_t)m.bounce << 8 : 0u);
}

// Whether the shape has it so already, or there's none to have it
static bool mixes_so(const int64_t shape, const uint32_t by)
{
    const b3ShapeId id = shape_of(active, shape);
    return !b3Shape_IsValid(id) || b3Shape_GetMixing(id) == by;
}

static void mix_shape(const int64_t shape, const uint32_t by)
{
    if (mixes_so(shape, by)) return;
    b3Shape_SetMixing(shape_of(active, shape), by);
    note('M', &shape, sizeof shape);
    note('M', &by, sizeof by);
}

#define MIXED_IN states_made // Which state of C's world its shapes are in (bridge.c)

// The shapes of an entity (its records, shapes.inc) told how they mix, or `asked` whether they do so already
static bool mix_entity(physics *p, const purr_entity *entity, const uint32_t by, const bool asked)
{
    const int32_t at = purr_map_find(p->collider_index, &shape_kind, entity);
    if (at < 0) return true;
    const shape_slots slots = ((const shape_entry *)purr_map_entry(p->collider_index, at, &shape_kind))->value;
    for (int j = 0; j < 6; j++) {
        const shape_record *r = slots.slot[j] > 0 ? purr_list_at(p->colliders, slots.slot[j] - 1, sizeof *r) : NULL;
        if (!r || !r->shape) continue;
        if (!asked) mix_shape(r->shape, by);
        else if (!mixes_so(r->shape, by)) return false;
    }
    return true;
}

// KeepMixing: a chunk whose every row's shapes have it is kept (kept.inc) by its rows' version, by which state C's world is
// in, and by how many shapes were made: a new one mixes as usual until it's told otherwise.
void b3t_keep_mixing(purr_rows *rows, physics *p)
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
bool b3t_mixes(const int64_t shape)
{
    return active && !mixes_so(shape, 0);
}

void b3t_unmix(const int64_t shape, purr_resident *state)
{
    (void)state;
    mix_shape(shape, 0);
}

// How many shapes a copy of another shard's body has
int32_t b3t_copy_shapes(const int64_t body)
{
    const b3BodyId id = body_of(active, body);
    return b3Body_IsValid(id) ? b3Body_GetShapeCount(id) : 0;
}

// The shapes a copy of another shard's body was given past its first `had`: Box3D lists the newest first
void b3t_mix_copied(const int64_t body, const int32_t had, const mixing *m)
{
    const b3BodyId id = body_of(active, body);
    if (!b3Body_IsValid(id)) return;
    const int count = b3Body_GetShapeCount(id);
    if (count <= had) return;
    b3ShapeId *shapes = purr_alloc((size_t)count * sizeof *shapes);
    const int got = b3Body_GetShapes(id, shapes, count);
    for (int i = 0; i < got - had; i++) mix_shape(handle(shapes[i].index1, shapes[i].generation), mixing_of(*m));
    free(shapes);
}

// For tests: how each shape C's world has on a body mixes, the newest first; how many it has, or -1 where there's no such body
int32_t b3t_body_mixing(const int64_t body, uint32_t *out, const int32_t room)
{
    if (!live.made) return -1;
    const b3BodyId id = body_of(&live, body);
    if (!b3Body_IsValid(id)) return -1;
    b3ShapeId shapes[16];
    const int count = b3Body_GetShapes(id, shapes, 16);
    for (int i = 0; i < count && i < room; i++) out[i] = b3Shape_GetMixing(shapes[i]);
    return count;
}
