// Collision meshes and terrain said by the asset they were cooked from (purr_resident_kind.shorten): a level's are
// megabytes, which every player's build has the makings of, so a player who joins is told which asset, and how it's
// placed, and cooks it.
//
// What was cooked of an asset is noted by its content's hash as it's cooked (named_note), in this program's memory: no
// state of a world's, which only says how its bytes can be written shorter. One that isn't noted goes as its bytes.

typedef struct named {
    uint64_t hash; // The cooked bytes' own (they have it at 8)
    int32_t bytes; // ...how many they are
    uint32_t kind; // GEOMETRY_MESH or GEOMETRY_HEIGHTS
    purr_list_asset assets[2]; // What cooked_from says of its lists; zeros for one that's empty
    int32_t columns, rows;
    float how[10];
} named;
_Static_assert(sizeof(purr_list_asset) == 48 && sizeof(named) == 160 && offsetof(named, how) == 120, "a named geometry goes to other machines as it's laid out");

enum {
    NAMED = 1 << 30,        // In a record's kind: a `named` follows, not the bytes
    NAMED_MOST = 1 << 16,   // More of them than this aren't noted: each is one more asset or placing of one
};

static named *noted; // An open table by hash, `noted_room` slots: `bytes` 0 for an empty one
static int32_t noted_count, noted_room;
static atomic_flag noted_lock = ATOMIC_FLAG_INIT;

static void noted_take(void)
{
    while (atomic_flag_test_and_set_explicit(&noted_lock, memory_order_acquire)) {}
}

static void noted_leave(void)
{
    atomic_flag_clear_explicit(&noted_lock, memory_order_release);
}

// The slot of that geometry, or the empty one it would have
static named *noted_at(named *table, const int32_t slots, const uint64_t hash, const int32_t bytes, const uint32_t what)
{
    uint32_t i = (uint32_t)(hash ^ hash >> 32) & (uint32_t)(slots - 1);
    while (table[i].bytes && (table[i].hash != hash || table[i].bytes != bytes || table[i].kind != what))
        i = (i + 1u) & (uint32_t)(slots - 1);
    return &table[i];
}

static uint64_t cooked_hash(const void *cooked)
{
    uint64_t hash;
    memcpy(&hash, (const uint8_t *)cooked + 8, sizeof hash);
    return hash;
}

// Geometry was cooked from those lists: nothing, where they aren't assets of the pack's
static void named_note(const cooked_from *from, const uint32_t what, const void *cooked, const int32_t bytes)
{
    named n = {.hash = cooked_hash(cooked), .bytes = bytes, .kind = what, .columns = from->columns, .rows = from->rows};
    for (int i = 0; i < 2; i++) {
        if ((i == 0 || purr_list_count(from->lists[i])) && !purr_list_asset_of(from->lists[i], from->elements[i], &n.assets[i])) return;
    }
    memcpy(n.how, from->how, sizeof n.how);
    noted_take();
    if (2 * (noted_count + 1) > noted_room && noted_count < NAMED_MOST) {
        const int32_t slots = noted_room ? 2 * noted_room : 64;
        named *table = purr_alloc_zeroed((size_t)slots, sizeof *table);
        for (int32_t i = 0; i < noted_room; i++)
            if (noted[i].bytes) *noted_at(table, slots, noted[i].hash, noted[i].bytes, noted[i].kind) = noted[i];
        free(noted);
        noted = table;
        noted_room = slots;
    }
    named *at = noted_at(noted, noted_room, n.hash, bytes, what);
    if (at->bytes || noted_count < NAMED_MOST) {
        noted_count += at->bytes == 0;
        *at = n;
    }
    noted_leave();
}

static bool named_find(const void *cooked, const uint32_t what, const int32_t bytes, named *out)
{
    noted_take();
    const named *at = noted_room ? noted_at(noted, noted_room, cooked_hash(cooked), bytes, what) : NULL;
    const bool found = at && at->bytes;
    if (found) *out = *at;
    noted_leave();
    return found;
}

// Bytes a geometry record's take, as Box3D writes them: zeros to the next multiple of 8 (b3SnapGeometryRecordSize)
static uint32_t record_bytes(const uint32_t bytes)
{
    return (bytes + 7u) & ~7u;
}

// The state's canonical bytes (pack_state) with each mesh and terrain that came from an asset as its `named`
static bool shorten_state(void *context, const uint8_t *bytes, const uint32_t size, purr_writer *w)
{
    (void)context;
    purr_reader rd = {bytes, size, 0, false};
    (void)purr_read_u64(&rd); // The stamp
    const uint32_t image = purr_read_u32(&rd);
    (void)purr_read_bytes(&rd, image);
    const uint32_t before = rd.at;
    const uint32_t geometry = purr_read_u32(&rd);
    if (rd.failed || geometry != rd.size - rd.at) return false;
    purr_write_bytes(w, bytes, before);
    purr_write_u32(w, geometry);
    bool any = false;
    while (rd.at < rd.size) {
        const uint32_t what = purr_read_u32(&rd);
        const uint32_t n = purr_read_u32(&rd);
        const uint8_t *cooked = n <= INT32_MAX - 8 ? purr_read_bytes(&rd, record_bytes(n)) : NULL;
        if (!cooked || n < 16) return false;
        named from;
        const bool said = what != GEOMETRY_HULL && named_find(cooked, what, (int32_t)n, &from);
        purr_write_u32(w, said ? what | NAMED : what);
        purr_write_u32(w, n);
        if (said) purr_write_bytes(w, (const uint8_t *)&from, sizeof from);
        else purr_write_bytes(w, cooked, n);
        any |= said;
    }
    return any;
}

// Cooks what `n` says of this machine's own asset: false where it has no such asset, or it comes to other bytes
static bool named_cook(const named *n, uint8_t *to)
{
    cooked_from from = {.columns = n->columns, .rows = n->rows};
    memcpy(from.how, n->how, sizeof from.how);
    for (int i = 0; i < 2; i++) {
        from.elements[i] = n->assets[i].element;
        if (i == 1 && !n->assets[i].count) continue;
        from.lists[i] = purr_list_of_asset(&n->assets[i]);
        if (!purr_list_count(from.lists[i])) return false;
    }
    // Lists of what each is made of, as this machine reads them: another's word is only which
    const bool exported = from.elements[0] == 1;
    const uint32_t of = n->kind == GEOMETRY_MESH ? sizeof(purr_float3) : sizeof(float), and = n->kind == GEOMETRY_MESH ? sizeof(int32_t) : 1;
    if (!exported && from.elements[0] != of) return false;
    if (from.lists[1].at && (exported || from.elements[1] != and)) return false;
    b3MeshData *mesh = NULL;
    b3HeightFieldData *field = NULL;
    if (n->kind == GEOMETRY_MESH) {
        const float *f = n->how;
        bool copied[2] = {false, false};
        const void *flat[2];
        for (int i = 0; i < 2; i++) flat[i] = from.lists[i].at ? purr_list_flatten(from.lists[i], from.elements[i], false, &copied[i]) : NULL;
        const int32_t counts[2] = {purr_list_count(from.lists[0]), purr_list_count(from.lists[1])};
        const mesh_in in = exported ? (mesh_in){.baked = flat[0], .baked_count = counts[0]}
                                    : (mesh_in){.vertices = flat[0], .indices = flat[1], .vertex_count = counts[0], .index_count = counts[1]};
        mesh = cook_mesh(&in, (purr_float3){f[0], f[1], f[2]}, (purr_float3){f[3], f[4], f[5]}, (purr_quaternion){{f[6], f[7], f[8], f[9]}});
        for (int i = 0; i < 2; i++) {
            if (flat[i]) purr_list_unflatten(from.lists[i], (void *)(uintptr_t)flat[i], from.elements[i], false, copied[i]);
        }
    } else if (n->kind == GEOMETRY_HEIGHTS) {
        field = cook_terrain(&from);
    }
    const void *cooked = mesh ? (const void *)mesh : field;
    const int32_t bytes = mesh ? mesh->byteCount : field ? field->byteCount : 0;
    const bool good = cooked && bytes == n->bytes && cooked_hash(cooked) == n->hash;
    if (good) {
        memcpy(to, cooked, (size_t)bytes);
        named_note(&from, n->kind, cooked, bytes);
    }
    cooking = true;
    if (mesh) b3DestroyMesh(mesh);
    if (field) b3DestroyHeightField(field);
    cooking = false;
    return good;
}

// The world C holds may have it already: a player's own, that the match went on from
static bool named_held(const named *n, uint8_t *to)
{
    const void *bytes;
    for (int i = 0, size; live.made && (size = b3World_GeometryAt(live.id, i, &bytes)) > 0; i++) {
        // A mesh and a terrain both start with a version of their own kind, which their hash is of
        if (size != n->bytes || cooked_hash(bytes) != n->hash) continue;
        memcpy(to, bytes, (size_t)size);
        return true;
    }
    return false;
}

static bool lengthen_state(void *context, purr_reader *rd, purr_writer *w)
{
    (void)context;
    ready();
    const uint32_t from = rd->at;
    (void)purr_read_u64(rd);
    const uint32_t image = purr_read_u32(rd);
    (void)purr_read_bytes(rd, image);
    const uint32_t before = rd->at;
    const uint32_t geometry = purr_read_u32(rd);
    if (rd->failed || geometry > (uint32_t)INT32_MAX) return false;
    purr_write_bytes(w, rd->data + from, before - from);
    purr_write_u32(w, geometry);
    uint32_t left = geometry; // What's made is held to what the match can hold of it, whoever says there's more
    while (rd->at < rd->size) {
        const uint32_t what = purr_read_u32(rd);
        const uint32_t n = purr_read_u32(rd);
        if (rd->failed || n < 16 || left < 8 || n > left - 8 || record_bytes(n) > left - 8) return false;
        left -= 8 + record_bytes(n);
        if ((what & NAMED) && (int64_t)geometry > geometry_room()) return false;
        purr_write_u32(w, what & ~(uint32_t)NAMED);
        purr_write_u32(w, n);
        uint8_t *to = purr_write_space(w, record_bytes(n));
        if (!to) return false;
        memset(to + n, 0, record_bytes(n) - n);
        if (what & NAMED) {
            named said;
            const uint8_t *bytes = purr_read_bytes(rd, sizeof said);
            if (!bytes) return false;
            memcpy(&said, bytes, sizeof said);
            if (said.bytes != (int32_t)n || said.kind != (what & ~(uint32_t)NAMED)) return false;
            if (!named_held(&said, to) && !named_cook(&said, to)) return false;
        } else {
            const uint8_t *bytes = purr_read_bytes(rd, n);
            if (!bytes) return false;
            memcpy(to, bytes, n);
        }
    }
    return left == 0;
}
