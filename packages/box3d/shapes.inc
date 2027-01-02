// Live attachments. Records and their source bytes belong to the match heap;
// no native pointers or process caches are needed to detect a geometry edit.
typedef struct shape_record {
    purr_entity owner;
    int64_t body, shape;
    purr_list source;
    int32_t kind;
    uint8_t padding[4];
} shape_record;
typedef struct shape_slots { int32_t slot[6]; } shape_slots;
typedef struct shape_entry { int64_t order; purr_entity key; shape_slots value; } shape_entry;
typedef struct shape_change {
    purr_entity owner;
    int64_t body, before, after;
    int32_t kind;
    bool sensor;
    uint8_t padding[3];
} shape_change;
_Static_assert(sizeof(shape_record) == 48 && sizeof(shape_entry) == 48 && sizeof(shape_change) == 48,
               "live collider ABI changed");
static physics *shape_physics; // Only between BeginShapes and the end of this tick
static shape_change *shape_changes;
static int32_t shape_change_count, shape_change_room;
static uint32_t shape_key_hash(const void *key) { return purr_map_hash_bytes(key, sizeof(purr_entity)); }
static bool shape_key_equal(const void *a, const void *b) { return memcmp(a, b, sizeof(purr_entity)) == 0; }
static const purr_map_kind shape_kind = {sizeof(shape_entry), offsetof(shape_entry, key), shape_key_hash, shape_key_hash, shape_key_equal};

static void changed_shape(const shape_record *r, int64_t before, bool sensor)
{
    shape_changes = grown(shape_changes, shape_change_count, &shape_change_room, sizeof *shape_changes);
    shape_change c = {0};
    c.owner = r->owner; c.body = r->body; c.before = before; c.after = r->shape; c.kind = r->kind & 7; c.sensor = sensor;
    shape_changes[shape_change_count++] = c;
    // The end of what the shape before it touched names this one's collider (owner_of): it went just now, so it's the last
    for (int32_t i = parted_count - 1; before && r->shape && i >= 0; i--) {
        if (parteds[i].shape != before) continue;
        parteds[i].becomes = r->shape;
        break;
    }
}
void b3t_begin_shapes(purr_rows *rows, physics *p)
{
    tick_entities = rows->entities;
    shape_physics = p;
    shape_change_count = 0;
}
int32_t b3t_shape_changes(void) { return shape_change_count; }
shape_change b3t_shape_change(int32_t i) { return i >= 0 && i < shape_change_count ? shape_changes[i] : (shape_change){0}; }

static void delete_native_shape(int64_t h)
{
    const b3ShapeId id = shape_of(active, h);
    if (!b3Shape_IsValid(id)) return;
    const b3BodyId on = b3Shape_GetBody(id);
    parteds = grown(parteds, parted_count, &parted_room, sizeof *parteds);
    parteds[parted_count++] = (parted){h, handle(on.index1, on.generation), 0};
    b3DestroyShape(id, true);
    note('h', &h, sizeof h);
}

void b3t_drop_collider(int32_t index, purr_resident *state)
{
    (void)state;
    physics *p = shape_physics;
    if (!p || !active) return;
    const shape_record *read = purr_list_at(p->colliders, index, sizeof *read);
    if (!read || !read->body || (read->kind & 7) >= 6) return;
    shape_record r = *read;
    delete_native_shape(r.shape);
    const int64_t before = r.shape;
    r.shape = 0;
    changed_shape(&r, before, false);
    const int32_t entry_index = purr_map_find(p->collider_index, &shape_kind, &r.owner);
    if (entry_index >= 0) {
        shape_entry *entry = purr_list_at_mut(p->collider_index.entries, entry_index, sizeof *entry);
        if (entry) {
            entry->value.slot[r.kind & 7] = 0;
            bool empty = true;
            for (int i = 0; i < 6; i++) empty &= entry->value.slot[i] == 0;
            if (empty) purr_map_erase(&p->collider_index, &shape_kind, entry_index, PURR_IN_MATCH);
        }
    }
    purr_list_release(&r.source, PURR_IN_MATCH);
    memset(purr_list_at_mut(p->colliders, index, sizeof r), 0, sizeof r);
    int32_t *slot = purr_list_add(&p->free_colliders, sizeof *slot, PURR_IN_MATCH);
    if (!slot) purr_out_of_memory();
    *slot = index;
}

// The records PruneShapes found to drop (b3t_prune), dropped by DropPruned once it's done, in the order found.
// Dropping changes Physics's lists and map and the match's heap, which is said by a system written in C that takes
// Physics `mut`: the schedule keeps every other system that changes them away from it, where it knows a system
// written in Purr only by what its calls hand C (Physics.state, here).
// The program's memory, and empty between ticks.
static int32_t *pruned;
static int32_t pruned_count, pruned_room;

void b3t_prune(const int32_t index)
{
    pruned = grown(pruned, pruned_count, &pruned_room, sizeof *pruned);
    pruned[pruned_count++] = index;
}

void b3t_drop_pruned(purr_rows *rows, physics *p)
{
    (void)rows;
    for (int32_t i = 0; i < pruned_count; i++) b3t_drop_collider(pruned[i], &p->state);
    pruned_count = 0;
}

static bool slot_made; // Whether the last collider_slot made a record, where it found none on that body

static int32_t collider_slot(physics *p, purr_entity entity, int kind, int64_t on)
{
    slot_made = false;
    int32_t found = purr_map_find(p->collider_index, &shape_kind, &entity);
    if (found >= 0) {
        const shape_entry *entry = purr_map_entry(p->collider_index, found, &shape_kind);
        if (entry && entry->value.slot[kind] > 0) {
            const int32_t index = entry->value.slot[kind]-1;
            const shape_record *r = purr_list_at(p->colliders,index,sizeof *r);
            if (r && (r->kind & 7) == kind && purr_entity_equal(r->owner,entity)) {
                if (r->body == on) return index;
                b3t_drop_collider(index,&p->state);
            }
        }
    }
    int32_t index;
    const int32_t free_count = purr_list_count(p->free_colliders);
    bool reused = false;
    if (free_count) {
        index = *(const int32_t *)purr_list_at(p->free_colliders, free_count - 1, sizeof index);
        purr_list_remove_at(&p->free_colliders, free_count - 1, sizeof index);
        const shape_record *r = purr_list_at(p->colliders,index,sizeof *r);
        reused = r && !r->body;
    }
    if (!reused) {
        index = purr_list_count(p->colliders);
        if (!purr_list_add(&p->colliders, sizeof(shape_record), PURR_IN_MATCH)) purr_out_of_memory();
    }
    bool added;
    shape_entry *entry = purr_map_insert(&p->collider_index, &shape_kind, &entity, PURR_IN_MATCH, &added);
    if (!entry) purr_out_of_memory();
    if (added) entry->key = entity;
    entry->value.slot[kind] = index + 1;
    shape_record r = {0}; r.owner = entity; r.body = on; r.kind = kind;
    memcpy(purr_list_at_mut(p->colliders, index, sizeof r), &r, sizeof r);
    slot_made = true;
    return index;
}

// What a shape's record keeps of it besides its lists' elements: its fields up to its cache, the bytes after its
// flags cleared, and then its lists' counts and, for a mesh and a height field, its body's type; and for a
// mesh, a hull and a height field, how it keeps its baked bytes: by the asset's content ID, or, a list of its own, by
// the bytes after the header. Its other lists are kept so too: each by its bytes, or, an asset's, by its ID, which
// LIST_ID says of the first and twice that of the second. A hull's is the most.
enum { SHAPE_HEADER = 256, MESH_BAKED_ID = 1, MESH_BAKED_BYTES = 2, LIST_ID = 4 };

typedef struct shape_source {
    const void *header;
    uint32_t header_size;
    purr_list lists[3];
    uint32_t sizes[3];
} shape_source;

// Compare runs, avoiding flattening or allocation on an unchanged mesh. Both
// endpoints can cross different chunk boundaries. Equality is exact bytes.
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
static bool source_equal(purr_list stored, const shape_source *s)
{
    uint64_t total = s->header_size;
    for (int j = 0; j < 3; j++) total += (uint64_t)purr_list_count(s->lists[j]) * s->sizes[j];
    if (total != (uint64_t)purr_list_count(stored)) return false;
    // Every source header fits in the first contiguous byte-list run.
    _Static_assert(PURR_LIST_CHUNK >= SHAPE_HEADER,"source header must fit the first chunk");
    const void *header=purr_list_at(stored,0,1);
    if(!header || memcmp(header,s->header,s->header_size)) return false;
    uint32_t offset = s->header_size;
    for (int j = 0; j < 3; j++) {
        purr_list_cache cache = {0};
        const uint32_t count = (uint32_t)purr_list_count(s->lists[j]);
        for (uint32_t i = 0; i < count;) {
            const void *data = purr_list_cached_at(&cache, s->lists[j], (int32_t)i, s->sizes[j]);
            if (!data) return false;
            uint32_t n = cache.first + cache.count - i;
            if (n > count - i) n = count - i;
            const uint32_t bytes = n * s->sizes[j];
            if (!source_span(stored, offset, data, bytes)) return false;
            i += n; offset += bytes;
        }
    }
    return true;
}
// A source's total byte size.
static uint32_t source_size(const shape_source *s)
{
    uint64_t total = s->header_size;
    for (int j = 0; j < 3; j++) total += (uint64_t)purr_list_count(s->lists[j]) * s->sizes[j];
    if (total > (1u << 26)) purr_out_of_memory();
    return (uint32_t)total;
}

// Writes a source's bytes into `bytes`, which holds at least `source_size(s)` bytes.
static void source_pack(const shape_source *s, uint8_t *bytes)
{
    memcpy(bytes, s->header, s->header_size);
    uint32_t offset = s->header_size;
    for (int j = 0; j < 3; j++) {
        purr_list_cache cache = {0};
        const uint32_t count = (uint32_t)purr_list_count(s->lists[j]);
        for (uint32_t i = 0; i < count;) {
            const void *data = purr_list_cached_at(&cache, s->lists[j], (int32_t)i, s->sizes[j]);
            if (!data) purr_out_of_memory();
            uint32_t n = cache.first + cache.count - i;
            if (n > count - i) n = count - i;
            const uint32_t span = n * s->sizes[j];
            memcpy(bytes + offset, data, span); offset += span; i += n;
        }
    }
}

// A source's bytes in one run of the system's memory, as its record keeps them: `*size` of them
static uint8_t *source_flat(const shape_source *s, uint32_t *size)
{
    const uint32_t total = source_size(s);
    uint8_t *bytes = purr_alloc(total);
    source_pack(s, bytes);
    *size = total;
    return bytes;
}

static uint64_t source_hash(const shape_source *s, const uint32_t total)
{
    uint64_t h = purr_hash_more(total, s->header, s->header_size);
    for (int j = 0; j < 3; j++) {
        purr_list_cache cache = {0};
        const uint32_t count = (uint32_t)purr_list_count(s->lists[j]);
        for (uint32_t i = 0; i < count;) {
            const void *data = purr_list_cached_at(&cache, s->lists[j], (int32_t)i, s->sizes[j]);
            if (!data) break;
            uint32_t n = cache.first + cache.count - i;
            if (n > count - i) n = count - i;
            h = purr_hash_more(h, data, (size_t)n * s->sizes[j]);
            i += n;
        }
    }
    return h;
}

// Whether `bytes` are a source's, as source_flat lays them out: span by span, nothing flattened
static bool source_equal_flat(const uint8_t *bytes, const uint32_t size, const shape_source *s)
{
    const uint32_t total = source_size(s);
    if (total != size || memcmp(bytes, s->header, s->header_size)) return false;
    uint32_t offset = s->header_size;
    for (int j = 0; j < 3; j++) {
        purr_list_cache cache = {0};
        const uint32_t count = (uint32_t)purr_list_count(s->lists[j]);
        for (uint32_t i = 0; i < count;) {
            const void *data = purr_list_cached_at(&cache, s->lists[j], (int32_t)i, s->sizes[j]);
            if (!data) return false;
            uint32_t n = cache.first + cache.count - i;
            if (n > count - i) n = count - i;
            const uint32_t span = n * s->sizes[j];
            if (memcmp(bytes + offset, data, span)) return false;
            offset += span; i += n;
        }
    }
    return true;
}

static void source_save_bytes(shape_record *r, const uint8_t *bytes, const uint32_t total)
{
    if (total > 0 && total <= PURR_LIST_CHUNK && purr_list_count(r->source) == (int32_t)total) {
        purr_list_prepare(&r->source, 1, PURR_IN_MATCH);
        uint8_t *dst = purr_list_at_mut(r->source, 0, 1);
        if (dst) {
            memcpy(dst, bytes, total);
            return;
        }
    }
    const uint64_t mark = purr_scratch_mark();
    const purr_list copy = purr_list_from(bytes, (int32_t)total, 1);
    purr_list_set(&r->source, copy, 1, PURR_IN_MATCH);
    purr_scratch_reset(mark);
}

static bool valid_material(float density, float friction, float bounce)
{
    return finite1(density) && density >= 0 && finite1(friction) && friction >= 0 &&
        finite1(bounce) && bounce >= 0 && bounce <= 1;
}
static bool bounded_point(purr_float3 p)
{
    return finite3(p) && p.x >= -1e6f && p.x <= 1e6f && p.y >= -1e6f && p.y <= 1e6f && p.z >= -1e6f && p.z <= 1e6f;
}
static void live_material(b3ShapeId id, float density, float friction, float bounce)
{
    if (b3Shape_GetDensity(id) != density) { b3Shape_SetDensity(id, density, true); note('d', &density, sizeof density); }
    if (b3Shape_GetFriction(id) != friction) { b3Shape_SetFriction(id, friction); note('f', &friction, sizeof friction); }
    if (b3Shape_GetRestitution(id) != bounce) { b3Shape_SetRestitution(id, bounce); note('r', &bounce, sizeof bounce); }
}

// Whether Box3D can take a box (kind 0), a sphere (1) or a capsule (2)
static bool valid_primitive(const int kind, const void *data)
{
    if (kind == 0) {
        const box *s = data;
        return bounded_point(s->size) && s->size.x > 0 && s->size.y > 0 && s->size.z > 0 && bounded_point(s->offset) &&
            sound(s->rotation) && valid_material(s->density, s->friction, s->bounce);
    }
    if (kind == 1) {
        const sphere *s = data;
        return finite1(s->radius) && s->radius > 0 && s->radius <= 1e6f && bounded_point(s->offset) &&
            valid_material(s->density, s->friction, s->bounce);
    }
    const capsule *s = data;
    return finite1(s->radius) && s->radius > 0 && s->radius <= 1e6f && finite1(s->height) && s->height >= 0 && s->height <= 1e6f &&
        bounded_point(s->offset) && sound(s->rotation) && valid_material(s->density, s->friction, s->bounce);
}

static int64_t live_primitive(int64_t on, int64_t old, int kind, const void *data)
{
    b3ShapeId id = shape_of(active, old);
    bool exists = b3Shape_IsValid(id);
    float density, friction, bounce;
    bool sensor;
    if (!valid_primitive(kind, data)) return 0;
    if (kind == 0) {
        const box *s = data;
        density = s->density; friction = s->friction; bounce = s->bounce; sensor = s->sensor;
    } else if (kind == 1) {
        const sphere *s = data;
        density = s->density; friction = s->friction; bounce = s->bounce; sensor = s->sensor;
    } else {
        const capsule *s = data;
        density = s->density; friction = s->friction; bounce = s->bounce; sensor = s->sensor;
    }
    if (exists && b3Shape_IsSensor(id) != sensor) { delete_native_shape(old); exists = false; }
    if (!exists) return kind == 0 ? b3t_box(on, data) : kind == 1 ? b3t_sphere(on, data) : b3t_capsule(on, data);
    // Called only when the source bytes changed, retaining the shape handle.
    if (kind == 0) {
        const b3BoxHull hull = box_hull(data);
        b3Shape_SetHull(id, &hull.base);
    } else if (kind == 1) {
        const sphere *s = data;
        const b3Sphere shape = {vec(s->offset), s->radius}; b3Shape_SetSphere(id, &shape);
    } else {
        const capsule *s = data;
        const b3Capsule shape = capsule_of(s, s->radius);
        b3Shape_SetCapsule(id, &shape);
    }
    live_material(id, density, friction, bounce);
    const b3BodyId body_id = body_of(active, on);
    b3Body_ApplyMassFromShapes(body_id); wake_moved(body_id);
    note('G', &old, sizeof old);
    return old;
}

typedef struct hull_collider { purr_list vertices, baked; purr_float3 scale, offset; purr_quaternion rotation; purr_float3 move_scale; purr_quaternion move_rotation; purr_float3 move_offset; float density, friction, bounce; bool sensor, off; uint8_t padding[2]; int32_t cache; uint8_t padding_end[4]; } hull_collider;
typedef struct height_collider { purr_list heights, holes, baked; int32_t columns, rows; purr_float3 scale; float minimum, maximum, friction, bounce; bool off; uint8_t cache_padding[3]; int32_t cache; uint8_t padding_end[4]; } height_collider;
_Static_assert(sizeof(hull_collider) == 120 && offsetof(hull_collider, density) == 96 && sizeof(height_collider) == 72,
               "new collider ABI changed");
// A hull's record: its fields from its scale to its sensor flag, its two lists' counts, and how it keeps its baked bytes
_Static_assert(offsetof(hull_collider, padding) - offsetof(hull_collider, scale) + 2 * sizeof(int32_t) + 2 * sizeof(int32_t) + 32
                   <= SHAPE_HEADER, "a hull's record has no room for what it keeps of it");

// Hulls cooked where a moved one rests (HullCollider's moveScale, moveRotation and moveOffset), each kept by the
// bytes it was cooked of: its record's but the move's and the material's (live_shape's `key`). The process's memory,
// outside every match: a hull cooked of the same bytes is the same hull to the bit, so one found here is the one a
// cook would make, in any tick, snapshot or rollback, and one not found is cooked again. A tick that moves a hull
// moves the one cooked at rest into `placed`, which Box3D copies (b3Shape_SetHull), and cooks nothing. The one used
// longest ago goes when there's no room.
enum { RESTS_MOST = 64 };
typedef struct rest_hull { uint8_t *key; uint32_t key_size; uint8_t padding[4]; uint64_t hash; b3HullData *hull; uint64_t used; } rest_hull;
static rest_hull rests[RESTS_MOST];
static uint64_t rests_clock;
static atomic_flag rests_lock = ATOMIC_FLAG_INIT; // Shards' copies may make hulls on threads of their own
// Where this thread writes a moved hull, 64-byte aligned in it as Box3D's own memory is: the most a hull has needed
static PURR_THREAD_LOCAL uint8_t *placed_memory;
static PURR_THREAD_LOCAL size_t placed_room;

static b3HullData *rest_find(const shape_source *key, const uint32_t key_size, const uint64_t hash)
{
    for (int i = 0; i < RESTS_MOST; i++) {
        rest_hull *r = &rests[i];
        if (r->hull && r->key_size == key_size && r->hash == hash && source_equal_flat(r->key, r->key_size, key)) {
            r->used = ++rests_clock;
            return r->hull;
        }
    }
    return NULL;
}

// Keeps `hull`, the system's memory (cooked), as the hull of `key`'s bytes
static void rest_keep(const shape_source *key, const uint64_t hash, b3HullData *hull)
{
    rest_hull *r = &rests[0];
    for (int i = 0; i < RESTS_MOST && r->hull; i++) {
        if (!rests[i].hull || rests[i].used < r->used) r = &rests[i];
    }
    if (r->hull) {
        free(r->key);
        cooking = true;
        b3DestroyHull(r->hull);
        cooking = false;
    }
    r->key = source_flat(key, &r->key_size);
    r->hash = hash;
    r->hull = hull;
    r->used = ++rests_clock;
}

static void rests_forget(void)
{
    while (atomic_flag_test_and_set_explicit(&rests_lock, memory_order_acquire)) {
    }
    for (int i = 0; i < RESTS_MOST; i++) {
        if (!rests[i].hull) continue;
        free(rests[i].key);
        cooking = true;
        b3DestroyHull(rests[i].hull);
        cooking = false;
        rests[i] = (rest_hull){0};
    }
    atomic_flag_clear_explicit(&rests_lock, memory_order_release);
}

static b3HullData *placed_of(const int32_t size)
{
    if ((size_t)size + 64 > placed_room) {
        free(placed_memory);
        placed_room = (size_t)size + 64;
        placed_memory = purr_alloc(placed_room);
    }
    return (b3HullData *)(void *)(placed_memory + ((64 - (uintptr_t)placed_memory % 64) % 64));
}

static bool valid_hull(const hull_collider *s)
{
    const int32_t count = purr_list_count(s->vertices), baked_count = purr_list_count(s->baked);
    return count <= BOX3D_HULL_POINTS && baked_count <= BAKED_HEAD + 24 * BOX3D_MESH_POINTS && !(count && baked_count) && finite3(s->scale) &&
        s->scale.x != 0 && s->scale.y != 0 && s->scale.z != 0 && bounded_point(s->offset) && sound(s->rotation) &&
        finite3(s->move_scale) && s->move_scale.x != 0 && s->move_scale.y != 0 && s->move_scale.z != 0 &&
        bounded_point(s->move_offset) && sound(s->move_rotation) && valid_material(s->density, s->friction, s->bounce);
}

// A valid one cooked where it rests, in the system's memory, for its caller to let go of (b3DestroyHull, `cooking`): NULL
// for points that make none
static b3HullData *cook_hull(const hull_collider *s)
{
    int32_t count = purr_list_count(s->vertices);
    const int32_t baked_count = purr_list_count(s->baked);
    bool copied = false;
    const uint8_t *baked = NULL;
    if (baked_count) {
        baked = purr_list_flatten(s->baked, 1, false, &copied);
        int32_t indices;
        if (!baked_mesh(baked, baked_count, &count, &indices)) count = 0;
    }
    b3Vec3 *points = count >= 4 ? purr_alloc((size_t)count * sizeof *points) : NULL;
    const bool turned = !unturned(s->rotation);
    const b3Quat q = quat(s->rotation);
    for (int32_t i = 0; points && i < count; i++) {
        purr_float3 v;
        if (baked) memcpy(&v, baked + BAKED_HEAD + 12u * (size_t)i, sizeof v);
        else v = *(const purr_float3 *)purr_list_at(s->vertices, i, sizeof v);
        b3Vec3 p = {v.x * s->scale.x, v.y * s->scale.y, v.z * s->scale.z};
        if (turned) p = b3RotateVector(q, p);
        const purr_float3 point = {p.x + s->offset.x, p.y + s->offset.y, p.z + s->offset.z};
        if (!bounded_point(point)) { free(points); points = NULL; break; }
        points[i] = vec(point);
    }
    if (baked) purr_list_unflatten(s->baked, (void *)(uintptr_t)baked, 1, false, copied);
    if (!points) return NULL;
    bool cut = false;
    cooking = true;
    b3HullData *hull = b3CreateHullCut(points, count, B3_MAX_HULL_VERTICES, &cut);
    cooking = false;
    free(points);
    if (hull && cut && !baked_count) {
        // A Convex MeshCollider's is said at its object by the bake, which builds it the same; a list's own, here,
        // once a program, whose matches may come to it at once on threads of their own
        static atomic_flag said = ATOMIC_FLAG_INIT;
        if (!atomic_flag_test_and_set(&said)) {
            char line[400];
            snprintf(line, sizeof line,
                     "purr: Box3D: the hull of a HullCollider of %d points is over the limit of 128 corners, faces or edges, "
                     "so it keeps only %d corners and is a little smaller. Use fewer points (44 always fit).",
                     (int)count, hull->vertexCount);
            purr_debug_log(line);
        }
    }
    return hull;
}

static bool moved_hull(const hull_collider *s)
{
    return s->move_scale.x != 1 || s->move_scale.y != 1 || s->move_scale.z != 1 || !unturned(s->move_rotation) ||
        s->move_offset.x != 0 || s->move_offset.y != 0 || s->move_offset.z != 0;
}

// The cooked hull scaled, turned and moved as a whole by its move (Box3D's b3CloneAndTransformHull), in this thread's
// `placed`: NULL where it can't be
static const b3HullData *move_hull(const hull_collider *s, const b3HullData *hull)
{
    b3HullData *placed = placed_of(hull->byteCount);
    const b3Transform move = {vec(s->move_offset), quat(s->move_rotation)};
    return b3TransformHullInto(hull, move, vec(s->move_scale), placed) ? placed : NULL;
}

// A hull of its points, or of the points of a mesh the editor exported (`baked`, whose triangles aren't read), not
// both: each scaled, then turned, then moved, on the body; and the hull cooked then moved as a whole by its move,
// where it has one. Box3D cooks it in the system's memory, as a mesh is (cook_mesh), and keeps only the hull it made.
// A moved one's cooked hull is kept by `key` (rests), where the caller gives one, so that a move alone cooks nothing.
static int64_t live_hull(int64_t on, int64_t old, const hull_collider *s, const shape_source *key)
{
    if (!valid_hull(s)) return 0;
    const bool moved = moved_hull(s);
    const bool keeping_rest = moved && key;
    const uint32_t key_size = keeping_rest ? source_size(key) : 0u;
    const uint64_t key_hash = keeping_rest ? source_hash(key, key_size) : 0u;
    if (keeping_rest) {
        while (atomic_flag_test_and_set_explicit(&rests_lock, memory_order_acquire)) {
        }
    }
    b3HullData *hull = keeping_rest ? rest_find(key, key_size, key_hash) : NULL;
    bool kept = hull != NULL;
    if (!hull) {
        hull = cook_hull(s);
        if (!hull) {
            if (keeping_rest) atomic_flag_clear_explicit(&rests_lock, memory_order_release);
            return 0;
        }
        if (keeping_rest) {
            rest_keep(key, key_hash, hull);
            kept = true;
        }
    }
    const b3HullData *made = moved ? move_hull(s, hull) : hull;
    if (keeping_rest) atomic_flag_clear_explicit(&rests_lock, memory_order_release);
    b3ShapeId id = {0};
    if (made) {
        id = shape_of(active, old);
        if (b3Shape_IsValid(id) && b3Shape_IsSensor(id) != s->sensor) { delete_native_shape(old); id = (b3ShapeId){0}; }
        if (b3Shape_IsValid(id)) {
            b3Shape_SetHull(id, made); live_material(id, s->density, s->friction, s->bounce);
            b3Body_ApplyMassFromShapes(body_of(active, on)); wake_moved(body_of(active, on));
        } else {
            const b3ShapeDef def = shape_def(s->density, s->friction, s->bounce, s->sensor);
            id = b3CreateHullShape(body_of(active, on), &def, made);
        }
    }
    if (!kept) {
        cooking = true;
        b3DestroyHull(hull);
        cooking = false;
    }
    return made ? handle(id.index1, id.generation) : 0;
}

// A height field of its own lists, or of a terrain the editor exported (`baked`, its grid's spacing times `scale`),
// not both. Box3D cooks it in the system's memory. NULL for one that can't be.
static b3HeightFieldData *cook_height(const height_collider *s, const uint8_t *baked, const int32_t baked_count)
{
    if (baked_count > TERRAIN_HEAD + 5 * BOX3D_HEIGHTS ||
        (baked_count && (purr_list_count(s->heights) || purr_list_count(s->holes))) ||
        !finite3(s->scale) || s->scale.x <= 0 || s->scale.y <= 0 || s->scale.z <= 0 ||
        !finite1(s->minimum) || !finite1(s->maximum) || s->minimum > s->maximum || !finite1(s->maximum-s->minimum)) return NULL;
    int32_t columns = s->columns, rows = s->rows, hole_count = purr_list_count(s->holes);
    purr_float3 scale = s->scale;
    bool unitys = false;
    if (baked_count) {
        purr_float3 grid;
        bool good = baked_terrain(baked, baked_count, &columns, &rows, &hole_count, &grid, &unitys) && finite3(grid);
        scale = (purr_float3){grid.x * s->scale.x, grid.y * s->scale.y, grid.z * s->scale.z};
        good = good && finite3(scale) && scale.x > 0 && scale.y > 0 && scale.z > 0;
        if (!good) return NULL;
    } else if (columns < 2 || rows < 2 || (int64_t)columns * rows > BOX3D_HEIGHTS ||
               purr_list_count(s->heights) != (int64_t)columns * rows) {
        return NULL;
    }
    const int cells = (columns-1)*(rows-1), count = columns*rows;
    bool good = (hole_count == 0 || hole_count == cells) &&
        bounded_point((purr_float3){scale.x*(columns-1), scale.y*s->minimum, scale.z*(rows-1)}) &&
        bounded_point((purr_float3){0, scale.y*s->maximum, 0});
    float *heights = good ? purr_alloc((size_t)count * sizeof *heights) : NULL;
    uint8_t *materials = good ? purr_alloc((size_t)cells) : NULL;
    for (int i = 0; good && i < count; i++) {
        if (baked_count) memcpy(&heights[i], baked + TERRAIN_HEAD + 4u * (size_t)i, sizeof *heights);
        else heights[i] = *(const float *)purr_list_at(s->heights, i, sizeof(float));
        good = finite1(heights[i]);
    }
    for (int i = 0; good && i < cells; i++) {
        const uint8_t *hole = !hole_count ? NULL : baked_count ? baked + TERRAIN_HEAD + 4u * (size_t)count + i : purr_list_at(s->holes, i, 1);
        materials[i] = hole && *hole ? B3_HEIGHT_FIELD_HOLE : 0;
    }
    if (!good) { free(heights); free(materials); return NULL; }
    // Unity's terrain is what Unity's own collider is: its squares are cut the way Unity cuts them, and its heights are
    // Unity's own steps, 1/32766 of its height, each two of Box3D's. Godot's and Unreal's, and heights given as numbers,
    // are cut Box3D's own way, which is theirs.
    const float top = unitys ? s->minimum + (s->maximum - s->minimum) * (65535.0f / 65532.0f) : s->maximum;
    const b3HeightFieldDef def = {.heights=heights, .materialIndices=materials, .scale=vec(scale),
        .countX=columns, .countZ=rows, .globalMinimumHeight=s->minimum, .globalMaximumHeight=top, .otherDiagonal=unitys};
    cooking = true;
    b3HeightFieldData *cooked = b3CreateHeightField(&def);
    cooking = false;
    free(heights); free(materials);
    return cooked;
}

// One of lists alone, as another machine says it was cooked (named.inc)
static b3HeightFieldData *cook_terrain(const cooked_from *from)
{
    const bool exported = from->elements[0] == 1;
    const height_collider s = {.scale = {from->how[0], from->how[1], from->how[2]}, .minimum = from->how[3], .maximum = from->how[4],
                               .heights = exported ? (purr_list){0} : from->lists[0], .holes = from->lists[1],
                               .baked = exported ? from->lists[0] : (purr_list){0}, .columns = from->columns, .rows = from->rows};
    bool copied = false;
    const uint8_t *baked = exported ? purr_list_flatten(s.baked, 1, false, &copied) : NULL;
    b3HeightFieldData *cooked = cook_height(&s, baked, purr_list_count(s.baked));
    if (baked) purr_list_unflatten(s.baked, (void *)(uintptr_t)baked, 1, false, copied);
    return cooked;
}

// ...on a static body, kept in the world's geometry
static int64_t live_height(int64_t on, int64_t old, const height_collider *s)
{
    if (b3Body_GetType(body_of(active, on)) != b3_staticBody || !valid_material(0, s->friction, s->bounce)) return 0;
    const int32_t baked_count = purr_list_count(s->baked);
    bool copied = false;
    const uint8_t *baked = baked_count ? purr_list_flatten(s->baked, 1, false, &copied) : NULL;
    b3HeightFieldData *cooked = cook_height(s, baked, baked_count);
    if (baked) purr_list_unflatten(s->baked, (void *)(uintptr_t)baked, 1, false, copied);
    if (!cooked) return 0;
    cooked_from from = {.lists = {baked_count ? s->baked : s->heights, baked_count ? (purr_list){0} : s->holes},
                        .elements = {baked_count ? 1 : sizeof(float), 1}, .columns = s->columns, .rows = s->rows,
                        .how = {s->scale.x, s->scale.y, s->scale.z, s->minimum, s->maximum}};
    if (baked_count) from.columns = from.rows = 0;
    named_note(&from, GEOMETRY_HEIGHTS, cooked, cooked->byteCount);
    const b3HeightFieldData *kept = b3World_InternHeightField(active->id, cooked, geometry_room());
    if (!kept) geometry_short = cooked->byteCount;
    cooking = true;
    b3DestroyHeightField(cooked);
    cooking = false;
    if (!kept) return 0;
    if (old) delete_native_shape(old);
    const b3ShapeDef material = shape_def(0, s->friction, s->bounce, false);
    const b3ShapeId id = b3CreateHeightFieldShape(body_of(active, on), &material, kept);
    return handle(id.index1, id.generation);
}

// What's wrong with a shape Box3D made nothing of, worked out only once it was refused. These ask what the functions that
// make one ask (live_primitive, live_hull, attach_mesh, cook_mesh, cook_height), in their order.
static bool wrong_places(purr_refused_number *wrong, const purr_float3 v, const char *name)
{
    return !purr_refused_check(wrong, v.x, PURR_NUMBER_PLACE, name) || !purr_refused_check(wrong, v.y, PURR_NUMBER_PLACE, name) ||
        !purr_refused_check(wrong, v.z, PURR_NUMBER_PLACE, name);
}
static bool wrong_scale(purr_refused_number *wrong, const purr_float3 v, const char *name)
{
    return !purr_refused_check(wrong, v.x, PURR_NUMBER_SCALE, name) || !purr_refused_check(wrong, v.y, PURR_NUMBER_SCALE, name) ||
        !purr_refused_check(wrong, v.z, PURR_NUMBER_SCALE, name);
}
static bool wrong_turn(purr_refused_number *wrong, const purr_quaternion q, const char *name)
{
    return !purr_refused_check(wrong, q.value.x, PURR_NUMBER_ANY, name) || !purr_refused_check(wrong, q.value.y, PURR_NUMBER_ANY, name) ||
        !purr_refused_check(wrong, q.value.z, PURR_NUMBER_ANY, name) || !purr_refused_check(wrong, q.value.w, PURR_NUMBER_ANY, name);
}
static bool wrong_material(purr_refused_number *wrong, const float density, const float friction, const float bounce)
{
    return !purr_refused_check(wrong, density, PURR_NUMBER_LEAST, "density") || !purr_refused_check(wrong, friction, PURR_NUMBER_LEAST, "friction") ||
        !purr_refused_check(wrong, bounce, PURR_NUMBER_SHARE, "bounce");
}

// The points of a hull or a mesh: its own list's, or those of its baked bytes
typedef struct shape_points { const uint8_t *baked; purr_list list; int32_t count, indices; } shape_points;
static purr_float3 shape_point(const shape_points *of, const int32_t i)
{
    purr_float3 v;
    if (of->baked) memcpy(&v, of->baked + BAKED_HEAD + 12u * (size_t)i, sizeof v);
    else v = *(const purr_float3 *)purr_list_at(of->list, i, sizeof v);
    return v;
}
// Whether one of them is too far out for Box3D, scaled, turned and moved
static bool shape_points_far(const shape_points *of, const purr_float3 scale, const purr_quaternion rotation, const purr_float3 offset,
                             const purr_float3 move)
{
    const b3Quat q = quat(rotation);
    for (int32_t i = 0; i < of->count; i++) {
        const purr_float3 v = shape_point(of, i);
        const b3Vec3 p = b3RotateVector(q, (b3Vec3){v.x * scale.x, v.y * scale.y, v.z * scale.z});
        const purr_float3 at = {p.x + offset.x, p.y + offset.y, p.z + offset.z};
        if (!bounded_point(at) || !bounded_point((purr_float3){at.x * move.x, at.y * move.y, at.z * move.z})) return true;
    }
    return false;
}

static const char *const shape_words[6] = {"box", "sphere", "capsule", "mesh", "convex hull", "height field"};
static const char *const shape_far = "a point of it is more than 1000000 from its object, or isn't a number. Bring it nearer";

// The reason, a word or two that's the same for every shape refused for it, and into `why` what's said of this one. NULL
// for a shape that's nothing yet: a mesh, a hull or a height field with nothing in its lists, as a procedural world's has
// where there's nothing to stand on.
static const char *points_wrong(const int kind, const void *data, const int64_t on, purr_refused_number *wrong, char *why, const size_t size)
{
    const mesh_collider *m = data;
    const hull_collider *h = data;
    const purr_list vertices = kind == 3 ? m->vertices : h->vertices, bytes = kind == 3 ? m->baked : h->baked;
    shape_points of = {.list = vertices, .count = purr_list_count(vertices), .indices = kind == 3 ? purr_list_count(m->indices) : 0};
    const int32_t baked_count = purr_list_count(bytes), least = kind == 3 ? 3 : 4, most = kind == 3 ? BOX3D_MESH_POINTS : BOX3D_HULL_POINTS;
    if (of.count == 0 && of.indices == 0 && baked_count == 0) return NULL;
    if (kind == 3 && b3Body_GetType(body_of(active, on)) != b3_staticBody) {
        snprintf(why, size, "its body moves, and a mesh only collides on one that doesn't. Make the body static, or give it a convex hull");
        return "moves";
    }
    if (kind == 3 && wrong_material(wrong, 0, m->friction, m->bounce)) return wrong->name;
    if (kind == 4 && wrong_material(wrong, h->density, h->friction, h->bounce)) return wrong->name;
    const purr_float3 scale = kind == 3 ? m->scale : h->scale, offset = kind == 3 ? m->offset : h->offset;
    const purr_quaternion rotation = kind == 3 ? m->rotation : h->rotation;
    if (wrong_scale(wrong, scale, "scale") || wrong_places(wrong, offset, "offset") || wrong_turn(wrong, rotation, "rotation")) return wrong->name;
    if (kind == 4 && (wrong_scale(wrong, h->move_scale, "moveScale") || wrong_places(wrong, h->move_offset, "moveOffset")
                      || wrong_turn(wrong, h->move_rotation, "moveRotation"))) return wrong->name;
    if (kind == 3 && wrong_scale(wrong, m->move_scale, "moveScale")) return wrong->name;
    if (baked_count && (of.count || of.indices)) {
        snprintf(why, size, "it has both points of its own and a baked mesh. Give it one of them");
        return "both";
    }
    bool copied = false;
    const uint8_t *const flat = baked_count ? purr_list_flatten(bytes, 1, false, &copied) : NULL;
    const char *reason = NULL;
    if (baked_count && !baked_mesh(flat, baked_count, &of.count, &of.indices)) {
        snprintf(why, size, "its baked mesh isn't one this build reads. Bake it again");
        reason = "baked";
    } else {
        of.baked = flat;
        if (of.count < least) {
            snprintf(why, size, "it has %d points, and takes %d or more. Add them", of.count, least);
            reason = "few points";
        } else if (of.count > most) {
            snprintf(why, size, "it has %d points, and takes at most %d. Use a simpler one", of.count, most);
            reason = "many points";
        } else if (kind == 3 && (of.indices < 3 || of.indices % 3 != 0 || of.indices > 3 * BOX3D_MESH_POINTS)) {
            snprintf(why, size, "it has %d indices, and takes three a triangle, for 1 to %d triangles", of.indices, BOX3D_MESH_POINTS);
            reason = "indices";
        }
        for (int32_t i = 0; !reason && kind == 3 && i < of.indices; i++) {
            int32_t index;
            if (flat) memcpy(&index, flat + BAKED_HEAD + 12u * (size_t)of.count + 4u * (size_t)i, sizeof index);
            else index = *(const int32_t *)purr_list_at(m->indices, i, sizeof index);
            if (index >= 0 && index < of.count) continue;
            snprintf(why, size, "its index %d is %d, and it has points 0 to %d", i, index, of.count - 1);
            reason = "index";
        }
        if (!reason && shape_points_far(&of, scale, rotation, offset, kind == 3 ? m->move_scale : (purr_float3){1, 1, 1})) {
            snprintf(why, size, "%s", shape_far);
            reason = "far";
        }
    }
    if (flat) purr_list_unflatten(bytes, (void *)(uintptr_t)flat, 1, false, copied);
    if (reason) return reason;
    snprintf(why, size, kind == 3 ? "none of its triangles has an area. Give it ones that do"
                                  : "its points are all on one plane or closer than Box3D tells apart. Add one off that plane, or use a box");
    return "flat";
}

static const char *heights_wrong(const height_collider *s, const int64_t on, purr_refused_number *wrong, char *why, const size_t size)
{
    const int32_t given = purr_list_count(s->heights), holes = purr_list_count(s->holes), baked_count = purr_list_count(s->baked);
    if (given == 0 && holes == 0 && baked_count == 0) return NULL;
    if (b3Body_GetType(body_of(active, on)) != b3_staticBody) {
        snprintf(why, size, "its body moves, and a height field only collides on one that doesn't. Make the body static");
        return "moves";
    }
    const purr_float3 scale = s->scale;
    if (wrong_material(wrong, 0, s->friction, s->bounce) || !purr_refused_check(wrong, scale.x, PURR_NUMBER_OVER, "scale")
        || !purr_refused_check(wrong, scale.y, PURR_NUMBER_OVER, "scale") || !purr_refused_check(wrong, scale.z, PURR_NUMBER_OVER, "scale")
        || !purr_refused_check(wrong, s->minimum, PURR_NUMBER_ANY, "minimumHeight") || !purr_refused_check(wrong, s->maximum, PURR_NUMBER_ANY, "maximumHeight")) {
        return wrong->name;
    }
    if (s->minimum > s->maximum) {
        snprintf(why, size, "its minimumHeight, %g, is over its maximumHeight, %g. Swap them", (double)s->minimum, (double)s->maximum);
        return "range";
    }
    if (baked_count) {
        if (given || holes) {
            snprintf(why, size, "it has both heights of its own and a baked terrain. Give it one of them");
            return "both";
        }
        bool copied = false;
        const uint8_t *const flat = purr_list_flatten(s->baked, 1, false, &copied);
        int32_t columns, rows, count;
        purr_float3 grid;
        bool unitys;
        const bool good = baked_terrain(flat, baked_count, &columns, &rows, &count, &grid, &unitys);
        purr_list_unflatten(s->baked, (void *)(uintptr_t)flat, 1, false, copied);
        if (!good) {
            snprintf(why, size, "its baked terrain isn't one this build reads. Bake it again");
            return "baked";
        }
    } else {
        const int64_t wanted = (int64_t)s->columns * s->rows, cells = ((int64_t)s->columns - 1) * ((int64_t)s->rows - 1);
        if (s->columns < 2 || s->rows < 2 || wanted > BOX3D_HEIGHTS) {
            snprintf(why, size, "it's %d by %d heights, and takes 2 by 2 up to %d in all", s->columns, s->rows, BOX3D_HEIGHTS);
            return "heights";
        }
        if (given != wanted) {
            snprintf(why, size, "it's %d by %d and has %d heights, not %d. Give it one for each", s->columns, s->rows, given, (int)wanted);
            return "heights";
        }
        if (holes && holes != cells) {
            snprintf(why, size, "it has %d holes, and takes none or one for each of its %d squares", holes, (int)cells);
            return "holes";
        }
        for (int32_t i = 0; i < given; i++) {
            if (!purr_refused_check(wrong, *(const float *)purr_list_at(s->heights, i, sizeof(float)), PURR_NUMBER_ANY, "heights")) return wrong->name;
        }
    }
    snprintf(why, size, "%s", shape_far);
    return "far";
}

// A mesh or a height field with no room in what the match's geometry may take
static void shape_crowded(const int kind, const char *words, const int64_t on)
{
    char why[320];
    float at[3];
    const int32_t held = b3World_GetSnapshotGeometry(active->id, NULL, 0);
    snprintf(why, sizeof why, "it takes %.1f MiB, and the match already has %.1f MiB of collision meshes and terrain, of at most %d MiB. Split "
             "it, or use a simpler collision mesh", geometry_short / 1048576.0, held / 1048576.0, geometry_room() >> 20);
    purr_refused_shape("Box3D", shape_words[kind], words, joint_place(on, at), 3, "no room", why);
}

// Meshes of entities with no body, but for one that's off or has nothing in it yet
void b3t_say_mesh_alone(purr_rows *rows)
{
    if (projecting) return;
    const purr_entity *const entities = purr_rows_entities(rows);
    const int32_t *lanes[sizeof(mesh_collider) / 4];
    for (size_t j = 0; j < sizeof(mesh_collider) / 4; j++) lanes[j] = purr_rows_ints(rows, 0, j * 4);
    for (uint32_t i = 0; i < purr_rows_count(rows); i++) {
        mesh_collider s;
        for (size_t j = 0; j < sizeof(mesh_collider) / 4; j++) memcpy((uint8_t *)&s + j * 4, &lanes[j][i], 4);
        if (s.off || (purr_list_count(s.vertices) == 0 && purr_list_count(s.baked) == 0)) continue;
        purr_refused_shape("Box3D", shape_words[3], purr_entity_words(rows->entities, entities[i]), NULL, 3, "no body",
                           "it has no body. Give it a static one");
    }
}

// Says why an entity's shape wasn't made: nothing else of a match does
static void shape_said(const purr_entity entity, const int64_t on, const int kind, const void *data)
{
    const char *const words = purr_entity_words(tick_entities, entity);
    if (geometry_short) {
        shape_crowded(kind, words, on);
        return;
    }
    purr_refused_number wrong = {0};
    char why[400] = "";
    const char *reason = NULL;
    if (kind == 0) {
        const box *s = data;
        if (!purr_refused_check(&wrong, s->size.x, PURR_NUMBER_SIZE, "size") || !purr_refused_check(&wrong, s->size.y, PURR_NUMBER_SIZE, "size")
            || !purr_refused_check(&wrong, s->size.z, PURR_NUMBER_SIZE, "size") || wrong_places(&wrong, s->offset, "offset")
            || wrong_turn(&wrong, s->rotation, "rotation") || wrong_material(&wrong, s->density, s->friction, s->bounce)) reason = wrong.name;
    } else if (kind == 1) {
        const sphere *s = data;
        if (!purr_refused_check(&wrong, s->radius, PURR_NUMBER_SIZE, "radius") || wrong_places(&wrong, s->offset, "offset")
            || wrong_material(&wrong, s->density, s->friction, s->bounce)) reason = wrong.name;
    } else if (kind == 2) {
        const capsule *s = data;
        if (!purr_refused_check(&wrong, s->radius, PURR_NUMBER_SIZE, "radius") || !purr_refused_check(&wrong, s->height, PURR_NUMBER_SPAN, "height")
            || wrong_places(&wrong, s->offset, "offset") || wrong_turn(&wrong, s->rotation, "rotation")
            || wrong_material(&wrong, s->density, s->friction, s->bounce)) reason = wrong.name;
    } else if (kind == 5) reason = heights_wrong(data, on, &wrong, why, sizeof why);
    else reason = points_wrong(kind, data, on, &wrong, why, sizeof why);
    if (!reason) return;
    if (wrong.name) purr_refused_number_words(why, sizeof why, &wrong);
    float at[3];
    purr_refused_shape("Box3D", shape_words[kind], words, joint_place(on, at), 3, reason, why);
}

// What a row's look did beside answering, for the run to say (live_rows): it changed what the match
// records of the shape (the record, its source, C's shape), or it found no body to put a shape on.
// SHAPE_MADE: it made a record, where the entity had none of that shape on that body. The bodies' rows say
// nothing of their entities' records, and what's kept of a run of bodies rests on them (changed.inc), so the
// run's ids are touched: its rows are another version from the tick a record was made for one of them.
//
// SHAPE_OFF is of a record's `kind`, beside its shape's kind (0 to 5) and 64, that a CollisionFilter was applied to it
enum { SHAPE_OFF = 128 };
enum { SHAPE_RECORDED = 1, SHAPE_BODILESS = 2, SHAPE_UNOWNED = 4, SHAPE_MADE = 8 };

// Whose a body is, as the match has it (Physics.owners, a Map<long, Entity> as generated code lays one out):
// whether it's `entity`'s. A body is its entity's from the tick Enter made it for that entity. Another entity
// whose Body names it (code spawned a copy of a Body, or wrote an id) doesn't own it.
typedef struct owner_entry { int64_t order; int64_t body; purr_entity entity; } owner_entry;
_Static_assert(sizeof(owner_entry) == 32, "Physics.owners' entry isn't a Map<long, Entity>'s");
static uint32_t owner_hash(const void *key) { return purr_map_hash_bytes(key, sizeof(int64_t)); }
static bool owner_equal(const void *a, const void *b) { return memcmp(a, b, sizeof(int64_t)) == 0; }
static const purr_map_kind owner_kind = {sizeof(owner_entry), offsetof(owner_entry, body), owner_hash, owner_hash, owner_equal};
static bool owned(const physics *p, const purr_entity entity, const int64_t body)
{
    const int32_t at = purr_map_find(p->owners, &owner_kind, &body);
    const owner_entry *e = at >= 0 ? purr_map_entry(p->owners, at, &owner_kind) : NULL;
    return e && purr_entity_equal(e->entity, entity);
}

// The bodies that went from under an entity that owns them and wasn't destroyed: an entity with a copy of the
// owner's Body was (box3d.purr, Remove). The owner's rows are what they were, and its shapes are gone with the
// body. Which bodies, for as long as the program runs, and not how many: a count says that one went in this
// program and not in which world, and two worlds made from one snapshot have the same rows at the same version,
// one with the orphan and one without. So the tick that comes after an orphan in its own world, which finds the
// body in Physics.gone, is suspect (changed.inc): it asks nothing that was kept of its bodies, and touches the
// ids of every run with a row that isn't its entity's before any shape is looked at. A body's handle is its
// world's, so another match's body with the same one makes a tick suspect too, which costs that tick a look at
// every body, owner and record and nothing else. More of them than this and every tick with a body gone is
// suspect.
enum { ORPHANS_MOST = 4096 };
static int64_t *orphaned;
static int32_t orphaned_count, orphaned_room;
void b3t_orphan(const int64_t body)
{
    for (int32_t i = 0; i < orphaned_count; i++) {
        if (orphaned[i] == body) return;
    }
    if (orphaned_count > ORPHANS_MOST) return;
    orphaned = grown(orphaned, orphaned_count, &orphaned_room, sizeof *orphaned);
    orphaned[orphaned_count++] = body;
}

_Static_assert(offsetof(box, cache) + 2 * sizeof(int32_t) <= SHAPE_HEADER && offsetof(sphere, cache) + 2 * sizeof(int32_t) <= SHAPE_HEADER
                   && offsetof(capsule, cache) + 2 * sizeof(int32_t) <= SHAPE_HEADER,
               "a shape's record has no room for what it keeps of the shape");

static bool shape_off(const int kind, const void *data)
{
    switch (kind) {
    case 0: return ((const box *)data)->off;
    case 1: return ((const sphere *)data)->off;
    case 2: return ((const capsule *)data)->off;
    case 3: return ((const mesh_collider *)data)->off;
    case 4: return ((const hull_collider *)data)->off;
    default: return ((const height_collider *)data)->off;
    }
}

// A shape of C's world given the filter it's to have, where it has another, and whether sensors hear of it
static void shape_filter(const int64_t shape, const b3Filter desired, const bool unheard)
{
    const b3ShapeId id = shape_of(active, shape);
    const b3Filter old = b3Shape_GetFilter(id);
    const bool turned = b3Shape_AreSensorEventsEnabled(id) == unheard;
    if (!turned && old.categoryBits == desired.categoryBits && old.maskBits == desired.maskBits && old.groupIndex == desired.groupIndex) return;
    if (turned) {
        b3Shape_EnableSensorEvents(id, !unheard);
        note('c', &unheard, sizeof unheard);
    }
    b3Shape_SetFilter(id, desired, true);
    // Rebuilding the last step restores its filter, not a change to it.
    if (!projecting) {
        const b3BodyId on = b3Shape_GetBody(id);
        wake_moved(on);
        if (b3Body_GetType(on) != b3_dynamicBody) scenery_moved = 1; // A wheel may stand on it, or can now
    }
    note('c', &shape, sizeof shape);
    note('c', &desired.categoryBits, sizeof desired.categoryBits);
    note('c', &desired.maskBits, sizeof desired.maskBits);
    note('c', &desired.groupIndex, sizeof desired.groupIndex);
}

// The mesh a shape has at another scale: the one it was cooked as, which costs what changing a box's size does. False
// where it can't be that large
static bool mesh_rescaled(const b3ShapeId id, const purr_float3 by)
{
    const b3Mesh was = b3Shape_GetMesh(id);
    if (!mesh_scales(was.data, by)) return false;
    const b3Vec3 now = b3SafeScale(vec(by));
    if (now.x == was.scale.x && now.y == was.scale.y && now.z == was.scale.z) return true;
    b3Shape_SetMesh(id, was.data, now);
    note('m', &by, sizeof by);
    return true;
}

// What a shape on a body is to be recorded as: its source, whose header is `header`'s SHAPE_HEADER bytes. False where
// it has more points than a shape can
static bool shape_source_of(const int64_t on, const int kind, const void *data, uint8_t *header, shape_source *to)
{
    shape_source source = {0};
    bool acceptable = true;
    memset(header, 0, SHAPE_HEADER);
    if (kind < 3) {
        source.header_size = kind == 0 ? offsetof(box,cache) : kind == 1 ? offsetof(sphere,cache) : offsetof(capsule,cache);
        memcpy(header, data, source.header_size);
        // Do not record arbitrary C padding after a bool.
        const size_t flag = kind == 0 ? offsetof(box,off) : kind == 1 ? offsetof(sphere,off) : offsetof(capsule,off);
        memset(header + flag + 1, 0, source.header_size - flag - 1);
    } else if (kind == 3) {
        const mesh_collider *s = data;
        source.lists[0] = s->vertices; source.sizes[0] = sizeof(purr_float3);
        source.lists[1] = s->indices; source.sizes[1] = sizeof(int32_t);
        // What isn't its lists' handles, to the cache
        source.header_size = offsetof(mesh_collider,cache) - offsetof(mesh_collider,scale);
        memcpy(header, &s->scale, source.header_size);
        memset(header + offsetof(mesh_collider,cache_padding) - offsetof(mesh_collider,scale), 0, sizeof s->cache_padding);
        if (purr_list_count(s->vertices) > BOX3D_MESH_POINTS || purr_list_count(s->indices) > 3*BOX3D_MESH_POINTS ||
            purr_list_count(s->baked) > BAKED_HEAD + 24*BOX3D_MESH_POINTS) acceptable = false;
    } else if (kind == 4) {
        const hull_collider *s = data;
        source.lists[0] = s->vertices; source.sizes[0] = sizeof(purr_float3);
        source.header_size = offsetof(hull_collider,padding) - offsetof(hull_collider,scale);
        memcpy(header, &s->scale, source.header_size);
        if (purr_list_count(s->vertices) > BOX3D_HULL_POINTS || purr_list_count(s->baked) > BAKED_HEAD + 24*BOX3D_MESH_POINTS) acceptable = false;
    } else {
        const height_collider *s = data;
        source.lists[0] = s->heights; source.sizes[0] = sizeof(float);
        source.lists[1] = s->holes; source.sizes[1] = 1;
        source.header_size = offsetof(height_collider,cache) - offsetof(height_collider,columns);
        memcpy(header, &s->columns, source.header_size);
        memset(header + offsetof(height_collider,cache_padding) - offsetof(height_collider,columns), 0, sizeof s->cache_padding);
        if (purr_list_count(s->heights) > BOX3D_HEIGHTS || purr_list_count(s->holes) > BOX3D_HEIGHTS ||
            purr_list_count(s->baked) > TERRAIN_HEAD + 5 * BOX3D_HEIGHTS) acceptable = false;
    }
    for (int j = 0; j < 2; j++) {
        const int32_t count = purr_list_count(source.lists[j]);
        memcpy(header + source.header_size, &count, sizeof count); source.header_size += sizeof count;
    }
    if (kind == 3 || kind == 5) {
        const int32_t body_type = (int32_t)b3Body_GetType(body_of(active, on));
        memcpy(header + source.header_size, &body_type, sizeof body_type); source.header_size += sizeof body_type;
    }
    if (kind >= 3) {
        // A baked mesh an asset has, a hull's and a terrain's too, is kept by its content ID, which says its bytes on
        // every machine: a step compares 32 bytes, where a list of its own is compared byte for byte, and its bytes
        // kept in the record
        const purr_list baked = kind == 3 ? ((const mesh_collider *)data)->baked :
            kind == 4 ? ((const hull_collider *)data)->baked : ((const height_collider *)data)->baked;
        int32_t form[2] = {MESH_BAKED_ID, 0};
        uint8_t *id = header + source.header_size + sizeof form;
        memset(id, 0, 32);
        if (!purr_list_asset_id(baked, 1, id)) {
            form[0] = MESH_BAKED_BYTES; form[1] = purr_list_count(baked);
            source.lists[2] = baked; source.sizes[2] = 1;
        }
        uint8_t *const form_at = header + source.header_size;
        source.header_size += sizeof form + 32;
        for (int j = 0; j < 2; j++) {
            if (!source.sizes[j] || !purr_list_asset_id(source.lists[j], source.sizes[j], header + source.header_size)) continue;
            form[0] |= LIST_ID << j;
            source.header_size += 32;
            source.lists[j] = (purr_list){0};
        }
        memcpy(form_at, form, sizeof form);
    }
    if (!acceptable) source.lists[0] = source.lists[1] = source.lists[2] = (purr_list){0};
    source.header = header;
    *to = source;
    return acceptable;
}

// The record a shape's `cache` names, where it's this shape's on this body; else NULL
static const shape_record *cached_record_of(const physics *p, const purr_entity entity, const int64_t on, const int kind, const int32_t cached)
{
    const shape_record *r = cached > 0 ? purr_list_at(p->colliders, cached - 1, sizeof(shape_record)) : NULL;
    return r && r->body == on && (r->kind & 7) == kind && purr_entity_equal(r->owner, entity) ? r : NULL;
}

// Whether live_shape would find nothing to do for a shape, and what it would say it did not find (SHAPE_BODILESS): asked
// of a chunk's rows before any is gone through, and what it goes by is a row's own (its body, its record), which no
// other row's look changes
static bool shape_rests(const physics *p, const purr_entity entity, const int64_t on, const int kind, const void *data, const int32_t cached,
                        int *did)
{
    if (!b3Body_IsValid(body_of(active, on))) {
        *did |= SHAPE_BODILESS;
        return cached == 0;
    }
    const shape_record *r = cached_record_of(p, entity, on, kind, cached);
    if (!r) return false;
    uint8_t header[SHAPE_HEADER];
    shape_source source;
    (void)shape_source_of(on, kind, data, header, &source);
    return source_equal(r->source, &source);
}

static int32_t live_shape(physics *p, purr_entity entity, int64_t on, int kind, const void *data, int32_t cached, int *did)
{
    if (!b3Body_IsValid(body_of(active, on))) { *did |= SHAPE_BODILESS; return 0; }
    uint8_t header[SHAPE_HEADER];
    shape_source source;
    const bool acceptable = shape_source_of(on, kind, data, header, &source);
    const bool cache_valid = cached_record_of(p, entity, on, kind, cached) != NULL;
    if (!cache_valid) *did |= SHAPE_RECORDED; // Its record is looked for, and made or made again where it has to be
    const int32_t slot = cache_valid ? cached-1 : collider_slot(p, entity, kind, on);
    if (!cache_valid && slot_made) *did |= SHAPE_MADE;
    shape_record r = *(const shape_record *)purr_list_at(p->colliders, slot, sizeof r);
    if (source_equal(r.source, &source)) return slot+1;
    *did |= SHAPE_RECORDED;
    const int64_t before = r.shape;
    int64_t made = 0;
    static const uint32_t material_offset[6] = {offsetof(box,density),offsetof(sphere,density),offsetof(capsule,density),
        offsetof(mesh_collider,move_scale)-offsetof(mesh_collider,scale),offsetof(hull_collider,density)-offsetof(hull_collider,scale),
        offsetof(height_collider,friction)-offsetof(height_collider,columns)};
    // Its numbers, and whether it's a sensor and off. A mesh's moveScale too: Box3D has that beside the mesh
    static const uint32_t material_size[6] = {14,14,14,21,14,9};
    uint8_t geometry_header[SHAPE_HEADER];
    memcpy(geometry_header,header,source.header_size);
    bool geometry_same = false;
    if (purr_list_count(r.source) >= (int32_t)source.header_size) {
        const uint8_t *stored_head = purr_list_at(r.source, 0, 1);
        if (stored_head) {
            memcpy(geometry_header + material_offset[kind], stored_head + material_offset[kind], material_size[kind]);
            if (memcmp(stored_head, geometry_header, source.header_size) == 0) {
                shape_source geometry = source; geometry.header = geometry_header;
                geometry_same = source_equal(r.source, &geometry);
            }
        }
    }
    b3ShapeId previous = shape_of(active,before);
    const bool desired_sensor = kind == 0 ? ((const box *)data)->sensor : kind == 1 ? ((const sphere *)data)->sensor :
        kind == 2 ? ((const capsule *)data)->sensor : kind == 4 ? ((const hull_collider *)data)->sensor : false;
    geometry_short = 0;
    if (!acceptable) made = 0;
    else if (geometry_same && b3Shape_IsValid(previous) && b3Shape_IsSensor(previous) == desired_sensor) {
        float density, friction, bounce;
        if (kind == 0) { const box *v=data; density=v->density; friction=v->friction; bounce=v->bounce; }
        else if (kind == 1) { const sphere *v=data; density=v->density; friction=v->friction; bounce=v->bounce; }
        else if (kind == 2) { const capsule *v=data; density=v->density; friction=v->friction; bounce=v->bounce; }
        else if (kind == 3) { const mesh_collider *v=data; density=0; friction=v->friction; bounce=v->bounce; }
        else if (kind == 4) { const hull_collider *v=data; density=v->density; friction=v->friction; bounce=v->bounce; }
        else { const height_collider *v=data; density=0; friction=v->friction; bounce=v->bounce; }
        if (valid_material(density,friction,bounce) && (kind != 3 || mesh_rescaled(previous, ((const mesh_collider *)data)->move_scale))) {
            live_material(previous,density,friction,bounce); wake_moved(body_of(active,on)); made=before;
        }
    } else
    if (kind < 3) made = live_primitive(on, before, kind, data);
    else if (kind == 3) made = attach_mesh_component(on, data);
    else if (kind == 4) {
        // What its hull is cooked of: its record's bytes but its move, its material and its sensor flag (rests)
        uint8_t key_header[SHAPE_HEADER];
        memcpy(key_header, header, source.header_size);
        const size_t from = offsetof(hull_collider, move_scale) - offsetof(hull_collider, scale);
        memset(key_header + from, 0, offsetof(hull_collider, padding) - offsetof(hull_collider, scale) - from);
        shape_source key = source;
        key.header = key_header;
        made = live_hull(on, before, data, &key);
    }
    else made = live_height(on, before, data);
    if (!made && !projecting && !shape_off(kind, data)) shape_said(entity, on, kind, data);
    if (before && before != made) delete_native_shape(before);
    r.shape = made;
    // Off, it stays Box3D's with a filter that meets nothing, whatever its entity's says: a mesh isn't cooked again to
    // be back, and a body with nothing left on weighs what it did (box3d/src/shape.h, b3ShapeWeighsAs). On again, it has
    // the filter a shape is made with, and its entity's from ApplyFilters, which reads what's in the tick's changes
    const bool was_off = r.kind & SHAPE_OFF, off = shape_off(kind, data);
    r.kind = off ? r.kind | SHAPE_OFF : r.kind & ~SHAPE_OFF;
    // Changed as it is, which a wheel may stand on; one made again is in the tick's shape changes
    if (made && made == before && !projecting && b3Body_GetType(body_of(active, on)) != b3_dynamicBody) scenery_moved = 1;
    if (made && off) shape_filter(made, (b3Filter){0, 0, 0}, false);
    else if (made && was_off && made == before) shape_filter(made, shape_def(0, 0, 0, desired_sensor).filter, false);
    const bool back = made && was_off && !off;
    // Rejected geometry remains tracked, so a later edit can make it valid.
    // Pack once into a stack buffer for typical shapes (no malloc/free or second flatten for note()).
    uint8_t stack_source[2048];
    const uint32_t total = source_size(&source);
    uint8_t *flat_source = total <= sizeof stack_source ? stack_source : purr_alloc(total);
    source_pack(&source, flat_source);
    source_save_bytes(&r, flat_source, total);
    memcpy(purr_list_at_mut(p->colliders, slot, sizeof r), &r, sizeof r);
    if (made && made != before) p->shapes = purr_add_i(p->shapes, 1);
    bool sensor = false;
    if (made) sensor = b3Shape_IsSensor(shape_of(active, made));
    if (before != made || back) changed_shape(&r, before, sensor);
    if (made) {
        note('g', &made, sizeof made);
        // Geometry and settings are explicit portable source bytes.
        note('g', header, source.header_size);
        note('g', flat_source, total);
    }
    if (flat_source != stack_source) free(flat_source);
    return slot+1;
}

// The shapes' systems are asked by chunk (purr/rows.h, By chunk) which of its shapes aren't as the match records them
// (shape_rests), and are handed those alone. A chunk whose every row was found as it's recorded is kept (kept.inc), and
// left alone while nothing has written its rows: scenery is looked at once.
//
// What a look finds rests on the rows (whose each shape is, the body it's on, the shape's fields) and on what
// isn't in them: the match's record of the shape (Physics.colliders, with the bytes it was made from) and
// whether C's world has the body. So the chunk is kept by its rows' version, not by what they hold, and only where
// all of this is so:
//
// - The chunk was gone through with its rows as they are now, and no row had anything to do: each has a body, its
//   record is the one its `cache` names, and the record's bytes are the row's. Nothing was written, in the match or
//   in C's world.
// - Nothing wrote the rows since: no entity came to the chunk or left it, no body is another, no field of a shape
//   changed, not even to what it was (a version is of a writing, not of bytes). A mesh's, a hull's and a height
//   field's points are lists, which its row only names, so which writing the lists are is in the number too
//   (purr_rows_lists_same).
// - Then nothing changed the records of those shapes either. A record changes where a look finds its row other
//   than it (which is this chunk having a row that's due: it isn't kept), where its entity no longer has the
//   shape or the body is another (PruneShapes, collider_slot: its row left the chunk, or its body's id was
//   written), or where the other of the two systems of its kind looks at it (its entity got or lost a Part, and
//   left the chunk). And its body is still C's: a body goes when the entity that owns it does (Physics.owners) or
//   has another id, and where an entity that doesn't own it is destroyed with its id in its Body (a copy of
//   the owner's), which is an orphan (b3t_orphan). So a chunk is kept only where every row's body is its own
//   entity's (`owned`); and the tick after an orphan, which is the one that takes the body out of C's world,
//   finds the owner's row no longer its entity's (Remove took the entry) and touches its chunk's ids in Enter,
//   before this is asked: the chunk is gone through in that tick, and is another version from then on
//   (changed.inc, a suspect tick). A part's body isn't its own, and its rows have that body's id written where it's
//   another (PrepareParts): 0 when it's gone. In the tick after an orphan it touches every part's, which goes through
//   their chunks too.
// - A mesh's and a height field's record has its body's type in it, which C's world says and which a copy of its
//   entity's Body can change, or a part's body's entity, without a write of these rows. Enter says when it told Box3D
//   another type for any body (`retyped`): in that tick nothing kept of these is asked, so each one on that body is
//   found other than its record, and its chunk is touched as for any record that changes.
// - Whenever a look does change a record, the run touches its rows (purr_rows_touch of the shape's `cache`), so
//   they're another version from then on. A match set back to a snapshot from before has the rows at the
//   version they had then, which nothing was kept by after: what's kept is true of every world that has the
//   rows at that version, the one it was found in and any made from a snapshot of it.
//
// Not kept: a chunk with a row that has no body (a body that C's world gets later isn't a write of the row), and a
// sharded world, where a body goes when its entity is another shard's without the row changing.
typedef struct shape_layout {
    uint32_t size, cache; // A collider's bytes, and where its `cache` is in them
    uint32_t lists;       // How many lists it starts with, one after another
} shape_layout;
static const shape_layout shape_layouts[6] = {
    {sizeof(box), offsetof(box, cache), 0}, {sizeof(sphere), offsetof(sphere, cache), 0}, {sizeof(capsule), offsetof(capsule, cache), 0},
    {sizeof(mesh_collider), offsetof(mesh_collider, cache), 3}, {sizeof(hull_collider), offsetof(hull_collider, cache), 2},
    {sizeof(height_collider), offsetof(height_collider, cache), 3}};
enum { SHAPE_MOST = 128 }; // The largest of them, in bytes
_Static_assert(sizeof(box) <= SHAPE_MOST && sizeof(sphere) <= SHAPE_MOST && sizeof(capsule) <= SHAPE_MOST && sizeof(mesh_collider) <= SHAPE_MOST
                   && sizeof(hull_collider) <= SHAPE_MOST && sizeof(height_collider) <= SHAPE_MOST, "a collider is larger than live_rows has room for");
_Static_assert(offsetof(mesh_collider, vertices) == 0 && offsetof(mesh_collider, scale) == 3 * sizeof(purr_list) && offsetof(hull_collider, vertices) == 0
                   && offsetof(hull_collider, scale) == 2 * sizeof(purr_list) && offsetof(height_collider, heights) == 0
                   && offsetof(height_collider, columns) == 3 * sizeof(purr_list), "a collider's lists aren't where shape_chunk_key asks of them");

static uint64_t shape_chunk_key(const purr_rows *rows, const int kind, const bool parts)
{
    if (!keeping || !purr_rows_count(rows) || purr_shard_world_now() || (retyped && (kind == 3 || kind == 5))) return 0;
    uint64_t content = PURR_HASH_START;
    uint64_t version = PURR_HASH_START;
    if (!purr_rows_same(rows, PURR_ROWS_ENTITIES, 0, 0, &content, &version)
        || !purr_rows_same(rows, 0, parts ? offsetof(part, body) : offsetof(body, id), sizeof(int64_t), &content, &version)
        || !purr_rows_same(rows, 1, 0, shape_layouts[kind].size, &content, &version)) return 0;
    for (uint32_t j = 0; j < shape_layouts[kind].lists; j++) {
        if (!purr_rows_lists_same(rows, 1, j * sizeof(purr_list), &version)) return 0;
    }
    return run_key(rows, (char)((parts ? 'P' : 'S') + 8 * kind), version);
}

// Each lane is found once, rather than a whole Body and every one of a shape's lanes for each row
static void live_rows(purr_rows *rows, physics *p, const int kind, const bool parts)
{
    const bool asked = purr_rows_asked(rows);
    const uint64_t key = asked ? shape_chunk_key(rows, kind, parts) : 0;
    if (asked && kept_has(key)) return;
    const uint32_t lane_count = shape_layouts[kind].size / 4u, cache_lane = shape_layouts[kind].cache / 4u;
    const size_t body_at = parts ? offsetof(part, body) : offsetof(body, id);
    const purr_entity *entities = purr_rows_entities(rows);
    const int32_t *lo = purr_rows_ints(rows, 0, body_at), *hi = purr_rows_ints(rows, 0, body_at + 4);
    const int32_t *lanes[SHAPE_MOST / 4];
    for (uint32_t j = 0; j < lane_count; j++) lanes[j] = purr_rows_ints(rows, 1, j * 4u);
    int did = 0;
    bool rests = true;
    for (uint32_t i = 0; i < purr_rows_count(rows); i++) {
        if (!purr_rows_has(rows, i)) continue;
        union { int32_t lane[SHAPE_MOST / 4]; purr_list aligned; } s;
        for (uint32_t j = 0; j < lane_count; j++) s.lane[j] = lanes[j][i];
        const int64_t on = (int64_t)((uint64_t)(uint32_t)lo[i] | (uint64_t)(uint32_t)hi[i] << 32);
        const int32_t cached = s.lane[cache_lane];
        if (asked) {
            if (!shape_rests(p, entities[i], on, kind, &s, cached, &did)) {
                purr_rows_due(rows, i);
                rests = false;
            } else if (key && !parts && !(did & SHAPE_UNOWNED) && !owned(p, entities[i], on)) did |= SHAPE_UNOWNED;
            continue;
        }
        s.lane[cache_lane] = live_shape(p, entities[i], on, kind, &s, cached, &did);
        if (s.lane[cache_lane] != cached) purr_rows_set(rows, 1, i, &s);
    }
    if (asked) {
        if (rests && !did) kept_add(key);
        return;
    }
    if ((did & SHAPE_MADE) && !parts) purr_rows_touch(rows, 0, body_at);
    if (did & SHAPE_RECORDED) purr_rows_touch(rows, 1, shape_layouts[kind].cache);
}

#define LIVE_ROWS(name, number) \
void b3t_live_##name(purr_rows *rows, physics *p) { live_rows(rows, p, number, false); } \
void b3t_live_##name##_parts(purr_rows *rows, physics *p) { live_rows(rows, p, number, true); }
LIVE_ROWS(box, 0)
LIVE_ROWS(sphere, 1)
LIVE_ROWS(capsule, 2)
LIVE_ROWS(mesh, 3)
LIVE_ROWS(hull, 4)
LIVE_ROWS(height, 5)
#undef LIVE_ROWS

typedef struct collision_filter { int64_t category, mask; int32_t group; bool unheard; uint8_t padding[3]; } collision_filter;
void b3t_collider_filter(int32_t index, const collision_filter *filter, bool present, purr_resident *state)
{
    (void)state;
    if (!shape_physics || !active) return;
    const shape_record *r = purr_list_at(shape_physics->colliders, index, sizeof *r);
    if (!r || !r->shape) return;
    shape_record changed = *r;
    const int32_t flags = present ? r->kind | 64 : r->kind & ~64;
    if (flags != r->kind) { changed.kind=flags; memcpy(purr_list_at_mut(shape_physics->colliders,index,sizeof changed),&changed,sizeof changed); }
    r=&changed;
    const b3ShapeId id = shape_of(active, r->shape);
    if (!b3Shape_IsValid(id) || (r->kind & SHAPE_OFF)) return; // One that's off meets nothing, whatever this says
    shape_filter(r->shape, (b3Filter){(uint64_t)filter->category, (uint64_t)filter->mask, b3Shape_IsSensor(id) ? -1 : filter->group}, filter->unheard);
}

// The records FilterColliders found whose entity's filter was taken away (b3t_unfilter), each with the filter a
// shape with none has, cleared by ClearFilters once it's done, in the order found: clearing a record's flag writes
// Physics's list, which is said by a system written in C that takes Physics `mut`, as with DropPruned
typedef struct unfiltered { int32_t index; uint8_t padding[4]; collision_filter filter; } unfiltered;
static unfiltered *unfiltereds;
static int32_t unfiltered_count, unfiltered_room;

void b3t_unfilter(const int32_t index, const collision_filter *filter)
{
    unfiltereds = grown(unfiltereds, unfiltered_count, &unfiltered_room, sizeof *unfiltereds);
    unfiltereds[unfiltered_count++] = (unfiltered){index, {0}, *filter};
}

void b3t_clear_filters(purr_rows *rows, physics *p)
{
    (void)rows;
    for (int32_t i = 0; i < unfiltered_count; i++)
        b3t_collider_filter(unfiltereds[i].index, &unfiltereds[i].filter, false, &p->state);
    unfiltered_count = 0;
}

// ApplyFilters, kept as Weigh is (controls.inc, kept.inc): a chunk of CollisionFilter rows whose filters were set on its
// entities' shapes, and that nothing wrote since, has them set still, but on a shape made since, which has Box3D's
// filter until one is set. A shape is made only by the shape systems, earlier in the tick than this, and each one made
// is in the tick's list of changes (changed_shape, from BeginShapes on), so of a kept run only the rows of the
// entities a shape was made for are read, in the order a run's rows are, and the rest is left alone. Where that holds:
//
// - The run's rows are what its shapes' filters were set from: a row written, even to what it was, or an entity come
//   to the run or gone from it, is another version, and the run is gone through.
// - Nothing else sets a shape's filter but FilterColliders, which gives the defaults back to the shapes of an entity
//   whose filter went: its row left the run, which is another version.
// - C's world made, or set back to another state (line.made, bridge.c), has the filters that state had, which are
//   the rows' only where the tick that left it set them after every write: a filter written after the step (a game's
//   system that says nothing of its order) is in the snapshot of that tick and not yet Box3D's, while its rows are at
//   the version the next tick kept. So a run is kept by its version and by which state of C's world it was gone
//   through in: in a state made or set back, every run is gone through once more, and found again, as Weigh's are.
// - Not kept: a sharded world (a body goes when its entity is another shard's, its rows as they were), and with
//   keeping off (b3t_keep).
//
// What's set is what a pass over every row sets, to the bit: that pass sets a shape's filter only where it isn't
// the row's already, so the rows it leaves out leave out no call, and the ones it reads come in the same order.
static const shape_entry *filter_row_shapes(const purr_rows *rows, const physics *p, const uint32_t i, collision_filter *filter)
{
    purr_rows_get(rows, 0, i, filter);
    filter_rows_read++;
    const int32_t at = purr_map_find(p->collider_index, &shape_kind, purr_rows_entities(rows) + i);
    return at >= 0 ? purr_map_entry(p->collider_index, at, &shape_kind) : NULL;
}

// Whether b3t_collider_filter would change nothing, for each of a row's shapes
static bool filter_rests(const purr_rows *rows, const physics *p, const uint32_t i)
{
    collision_filter filter;
    const shape_entry *entry = filter_row_shapes(rows, p, i, &filter);
    if (!entry || !active) return true;
    for (int j = 0; j < 6; j++) {
        const shape_record *r = entry->value.slot[j] > 0 ? purr_list_at(p->colliders, entry->value.slot[j] - 1, sizeof *r) : NULL;
        if (!r || !r->shape) continue;
        if (!(r->kind & 64)) return false;
        const b3ShapeId id = shape_of(active, r->shape);
        if (!b3Shape_IsValid(id) || (r->kind & SHAPE_OFF)) continue;
        const b3Filter has = b3Shape_GetFilter(id);
        if (has.categoryBits != (uint64_t)filter.category || has.maskBits != (uint64_t)filter.mask
            || has.groupIndex != (b3Shape_IsSensor(id) ? -1 : filter.group) || b3Shape_AreSensorEventsEnabled(id) == filter.unheard) return false;
    }
    return true;
}

// The rows of a kept chunk whose entity a shape was made for in this tick: where each such entity is in its archetype's
// table (purr_entity_location) is a row of this chunk where the chunk's entity there is it
static void filter_made(purr_rows *rows)
{
    const uint32_t first = rows->chunk << rows->columns->shift; // The chunk's first row in the table
    const purr_entity *entities = purr_rows_entities(rows);
    for (int32_t k = 0; k < shape_change_count; k++) {
        if (!shape_changes[k].after) continue; // A shape taken off has no filter
        const purr_location at = purr_entity_location(rows->entities, shape_changes[k].owner);
        if (at.archetype == PURR_ARCHETYPE_NONE || at.row < first || at.row - first >= purr_rows_count(rows)) continue;
        if (purr_entity_equal(entities[at.row - first], shape_changes[k].owner)) purr_rows_due(rows, at.row - first);
    }
}

void b3t_apply_filters(purr_rows *rows, physics *p)
{
    const uint32_t count = purr_rows_count(rows);
    if (!purr_rows_asked(rows)) {
        for (uint32_t i = 0; i < count; i++) {
            collision_filter filter;
            const shape_entry *entry = filter_row_shapes(rows, p, i, &filter);
            if (!entry) continue;
            const shape_slots slots = entry->value;
            for (int j = 0; j < 6; j++)
                if (slots.slot[j] > 0) b3t_collider_filter(slots.slot[j] - 1, &filter, true, &p->state);
        }
        return;
    }
    uint64_t content = PURR_HASH_START, version = PURR_HASH_START;
    const bool unwritten = keeping && count && !purr_shard_world_now()
                           && purr_rows_same(rows, PURR_ROWS_ENTITIES, 0, 0, &content, &version)
                           && purr_rows_same(rows, 0, 0, sizeof(collision_filter), &content, &version);
    version = in_line(purr_hash_more(version, &on->made, sizeof on->made)); // ...and which state of C's world
    const uint64_t key = unwritten ? run_key(rows, 'F', version) : 0;
    if (key && kept_has(key)) {
        filter_made(rows);
        return;
    }
    for (uint32_t i = 0; i < count; i++) {
        if (purr_rows_has(rows, i) && !filter_rests(rows, p, i)) purr_rows_due(rows, i);
    }
    kept_add(key);
}

// For tests: the filter of each shape C's world has on a body, as the last tick left it, three numbers a shape (its
// category, its mask and its group) for at most `room` of them; how many shapes it has, or -1 where it has no such body
int32_t b3t_body_filters(const int64_t id, int64_t *out, const int32_t room)
{
    if (!live.made) return -1;
    const b3BodyId at = body_of(&live, id);
    if (!b3Body_IsValid(at)) return -1;
    b3ShapeId shapes[16];
    const int count = b3Body_GetShapes(at, shapes, 16);
    for (int i = 0; i < count && i < room; i++) {
        const b3Filter filter = b3Shape_GetFilter(shapes[i]);
        out[3 * i] = (int64_t)filter.categoryBits;
        out[3 * i + 1] = (int64_t)filter.maskBits;
        out[3 * i + 2] = filter.groupIndex;
    }
    return count;
}
