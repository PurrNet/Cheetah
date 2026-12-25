#include "purr/skinned.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdatomic.h>

#include "purr/debug.h"
#include "purr/net.h"
#include "purr/pack.h"
#include "purr/skinned_data.h"
#include "asset_store.h"

_Static_assert(sizeof(purr_bone_transform) == 40u, "bone transforms have ten float words");
_Static_assert(PURR_LIST_CHUNK >= PURR_SKINNED_SHAPED_HEADER_SIZE, "a byte list's first chunk holds the model header");

typedef struct model_seen {
    purr_skinned_data_view view;
    purr_list list;
    void *bytes;
    bool copied;
} model_seen;

static bool open_model(const purr_list data, model_seen *m)
{
    memset(m, 0, sizeof *m);
    int32_t count;
    if (purr_pack_holds(data.at)) {
        const uint64_t offset = purr_handle_offset(data.at);
        const uint8_t *header = purr_pack_span(offset, sizeof(purr_block));
        if (!header) return false;
        purr_block block;
        memcpy(&block, header, sizeof block);
        if (block.a != block.b || block.a > INT32_MAX) return false;
        count = (int32_t)block.a;
        m->bytes = (void *)purr_pack_span(offset + sizeof(purr_block), block.a);
        if (!m->bytes) return false;
    } else {
        count = purr_list_count(data);
        if (count < (int32_t)PURR_SKINNED_HEADER_SIZE) return false;
        m->bytes = purr_list_flatten(data, 1u, false, &m->copied);
    }
    if (count < (int32_t)PURR_SKINNED_HEADER_SIZE) return false;
    m->list = data;
    if (m->bytes && purr_skinned_data_open(m->bytes, (size_t)count, &m->view)) return true;
    purr_list_unflatten(data, m->bytes, 1u, false, m->copied);
    memset(m, 0, sizeof *m);
    return false;
}

static void close_model(model_seen *m)
{
    purr_list_unflatten(m->list, m->bytes, 1u, false, m->copied);
}

void purr_skinned_own(purr_list *data, const uint32_t where)
{
    if (!data) return;
    purr_heap *heap = purr_heap_of(where);
    if (!heap || !data->at) { purr_list_own(data, 1u, where); return; }
    if (purr_pack_holds(data->at)) {
        // Unlike list ownership's trusted pack path, this boundary also sees
        // failed/invalid model values. Check the complete byte-list span first.
        const uint64_t offset = purr_handle_offset(data->at);
        const uint8_t *header = purr_pack_span(offset, sizeof(purr_block));
        purr_block block = {0};
        if (header) memcpy(&block, header, sizeof block);
        if (!header || block.a != block.b || block.a > INT32_MAX
            || !purr_pack_span(offset + sizeof block, block.a)) {
            data->at = 0;
            return;
        }
        purr_list_own(data, 1u, where);
        return;
    }
    if (purr_asset_list(*data)) { purr_list_own(data, 1u, where); return; }
    model_seen model;
    purr_asset_data *asset = NULL;
    if (open_model(*data, &model)) {
        asset = purr_asset_model(model.bytes, (uint32_t)purr_list_count(*data));
        close_model(&model);
    }
    if (!asset) { purr_list_own(data, 1u, where); return; }
    // The payload has been copied before heap allocation can move source pages.
    const uint64_t at = purr_heap_alloc(heap, 32u);
    purr_asset_use(heap, asset, at);
    purr_block *block = purr_heap_write(heap, at);
    block->a = asset->count;
    block->b = PURR_LIST_ASSET;
    memcpy(block + 1, asset->id, sizeof asset->id);
    data->at = purr_handle_of(where, at);
    purr_asset_release(asset);
}

// A model's bytes that can't change while its key stays the same: a block
// within the pack file's bytes (with the pack's generation), or an owned
// asset copy, named by the SHA-256 of what's in it.
typedef struct model_key {
    uint32_t kind;
    purr_handle at;
    uint64_t generation;
    uint8_t id[32];
} model_key;

enum { KEY_NONE, KEY_PACK, KEY_ASSET };

// The key a model's bytes would have, without opening them: a pack block's
// still needs checking to lie within the file's bytes (key_of).
static bool quick_key(const purr_list data, model_key *out)
{
    memset(out, 0, sizeof *out);
    if (purr_pack_holds(data.at)) {
        // Generated code never writes the pack, and the runtime's writes
        // (loads, geometry defaults) change its generation.
        out->kind = KEY_PACK;
        out->at = data.at;
        out->generation = purr_pack_generation();
        return true;
    }
    const purr_asset_data *asset = purr_asset_list(data);
    if (!asset) return false;
    out->kind = KEY_ASSET;
    memcpy(out->id, asset->id, sizeof out->id);
    return true;
}

static bool key_of(const purr_list data, const model_seen *m, model_key *out)
{
    // Blocks laid out past the file's bytes are left out.
    return quick_key(data, out)
        && (out->kind != KEY_PACK || purr_pack_span(purr_handle_offset(data.at), (uint64_t)sizeof(purr_block) + m->view.size));
}

// What a model's header says, kept on each thread for bytes with a key:
// indexing a Pose and its Model check the model on every use.
typedef struct model_facts {
    model_key key;
    uint32_t nodes, size, node_at;
    int32_t valid; // nodes_valid: 0 until asked, then 1 or -1
    uint64_t fingerprint;
    uint8_t skeleton_hash[32];
} model_facts;

enum { MODEL_FACTS = 16 };
static PURR_THREAD_LOCAL model_facts facts_seen[MODEL_FACTS];

static uint64_t fingerprint_of(const purr_skinned_data_view *v)
{
    const uint64_t hash = purr_hash(v->skeleton_hash, sizeof v->skeleton_hash);
    return hash ? hash : 1u;
}

// NULL when the bytes have no key or don't open: callers then look at them
// as they would without this.
static PURR_THREAD_LOCAL model_facts *facts_last; // The last one found, checked first

static model_facts *known_model(const purr_list data)
{
    model_facts *last = facts_last;
    if (last && last->key.kind == KEY_PACK && last->key.at == data.at && purr_pack_holds(data.at)
        && last->key.generation == purr_pack_generation()) return last;
    model_key key;
    if (!quick_key(data, &key)) return NULL;
    uint32_t word;
    memcpy(&word, key.kind == KEY_PACK ? (const void *)&key.at : (const void *)key.id, sizeof word);
    model_facts *f = &facts_seen[(word * 2654435761u) >> 28];
    if (f->key.kind && memcmp(&f->key, &key, sizeof key) == 0) return facts_last = f;
    model_seen m;
    if (!open_model(data, &m)) return NULL;
    const bool kept = key_of(data, &m, &key);
    if (kept) {
        *f = (model_facts){.key = key, .nodes = m.view.nodes, .size = m.view.size, .node_at = m.view.node_at,
                           .fingerprint = fingerprint_of(&m.view)};
        memcpy(f->skeleton_hash, m.view.skeleton_hash, sizeof f->skeleton_hash);
    }
    close_model(&m);
    if (kept) facts_last = f;
    return kept ? f : NULL;
}

typedef struct skeleton_identity {
    uint32_t nodes;
    uint8_t hash[32];
} skeleton_identity;

static bool read_identity(const purr_list data, skeleton_identity *out)
{
    purr_skinned_data_view view;
    if (purr_pack_holds(data.at)) {
        model_seen packed;
        if (!open_model(data, &packed)) return false;
        out->nodes = packed.view.nodes;
        memcpy(out->hash, packed.view.skeleton_hash, sizeof out->hash);
        close_model(&packed);
        return true;
    }
    const int32_t count = purr_list_count(data);
    if (count < (int32_t)PURR_SKINNED_HEADER_SIZE) return false;
    // Byte lists hold their complete header in the first contiguous run,
    // including heap lists whose remaining bytes occupy other chunks.
    // data_open reads only that header, checking table spans against the
    // logical total size. Keep this partial view local: no table getter may
    // use it, and no pointer into the list escapes with the identity.
    const void *header = purr_list_at(data, 0, 1u);
    if (!purr_skinned_data_open(header, (size_t)count, &view)) return false;
    out->nodes = view.nodes;
    memcpy(out->hash, view.skeleton_hash, sizeof out->hash);
    return true;
}

static bool nodes_valid(const purr_skinned_data_view *v)
{
    if (v->nodes == 0u || v->nodes > INT32_MAX) return false;
    for (uint32_t i = 0; i < v->nodes; i++) {
        purr_skinned_node_data n;
        if (!purr_skinned_data_node(v, i, &n) || (i == 0u ? n.parent != -1 : n.parent < 0 || (uint32_t)n.parent >= i)) return false;
    }
    return true;
}

static purr_bone_transform local_of(const purr_skinned_node_data *n)
{
    return (purr_bone_transform){purr_f3(n->position[0], n->position[1], n->position[2]),
                                 {purr_f4(n->rotation[0], n->rotation[1], n->rotation[2], n->rotation[3])},
                                 purr_f3(n->scale[0], n->scale[1], n->scale[2])};
}

static purr_bone_transform *scratch_transforms(const purr_list transforms, const uint32_t count)
{
    // Scratch lists are contiguous. Keep this pointer only across loops that
    // cannot resize the list; existing heap/chunked outputs keep their COW path.
    if (purr_handle_where(transforms.at) != PURR_IN_SCRATCH || purr_list_count(transforms) != (int32_t)count) return NULL;
    return purr_list_at_mut(transforms, 0, sizeof(purr_bone_transform));
}

// Private readers used only after the relevant nodes or channels have been
// checked, or current immutable-pack provenance proves them. The opened model
// remains live through each loop. Explicit LE decoding preserves stored bits.
static uint32_t validated_word(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static float validated_number(const uint8_t *p)
{
    const uint32_t bits = validated_word(p);
    float value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

static void validated_numbers(const uint8_t *p, const uint32_t count, float *out)
{
    for (uint32_t i = 0; i < count; i++) out[i] = validated_number(p + (size_t)i * 4u);
}

// Binding callers validate every node before entering their private readers.
// Keep these decoded pointers inside that unchanged opened model's lifetime.
static void validated_node(const purr_skinned_data_view *v, const uint32_t index, purr_skinned_node_data *out)
{
    const uint8_t *p = v->data + v->node_at + (size_t)index * PURR_SKINNED_NODE_SIZE;
    out->parent = index ? (int32_t)validated_word(p) : -1;
    out->source_node = validated_word(p + 4u);
    out->name = (const char *)v->data + validated_word(p + 8u);
    out->name_length = validated_word(p + 12u);
    validated_numbers(p + 16u, 3u, out->position);
    validated_numbers(p + 28u, 4u, out->rotation);
    validated_numbers(p + 44u, 3u, out->scale);
}

// A validated node's rest: only its ten stored little-endian TRS words.
static purr_bone_transform rest_of(const purr_skinned_data_view *v, const uint32_t index)
{
    float rest[10];
    validated_numbers(v->data + v->node_at + (size_t)index * PURR_SKINNED_NODE_SIZE + 16u, 10u, rest);
    return (purr_bone_transform){purr_f3(rest[0], rest[1], rest[2]), {purr_f4(rest[3], rest[4], rest[5], rest[6])},
                                 purr_f3(rest[7], rest[8], rest[9])};
}

static void fill_rest(const purr_skinned_data_view *v, purr_list *transforms, const uint32_t where)
{
    // All callers establish node validity before resizing/writing the output.
    purr_list_resize(transforms, (int32_t)v->nodes, sizeof(purr_bone_transform), where);
    purr_bone_transform *flat = scratch_transforms(*transforms, v->nodes);
    purr_list_cache cache = {0};
    for (uint32_t i = 0; i < v->nodes; i++) {
        purr_bone_transform *to = flat ? flat + i : purr_list_cached_at_mut(&cache, *transforms, (int32_t)i, sizeof *to);
        if (to) *to = rest_of(v, i);
    }
}

bool purr_skinned_valid(const purr_list data)
{
    model_seen m;
    if (!open_model(data, &m)) return false;
    const bool valid = purr_skinned_data_validate(m.view.data, m.view.size);
    close_model(&m);
    return valid;
}

uint64_t purr_skinned_fingerprint(const purr_list data)
{
    const model_facts *f = known_model(data);
    if (f) return f->fingerprint;
    model_seen m;
    if (!open_model(data, &m)) return 0;
    const uint64_t hash = fingerprint_of(&m.view);
    close_model(&m);
    return hash;
}

bool purr_skinned_compatible(const purr_list a, const purr_list b)
{
    skeleton_identity first, second;
    const model_facts *fa = known_model(a);
    if (fa) {
        // Looking up b can replace the same bounded cache slot. Preserve a's
        // identity before the second lookup, rather than comparing b to itself.
        first.nodes = fa->nodes;
        memcpy(first.hash, fa->skeleton_hash, sizeof first.hash);
        const model_facts *fb = known_model(b);
        if (fb) return first.nodes == fb->nodes && memcmp(first.hash, fb->skeleton_hash, sizeof first.hash) == 0;
    }
    return read_identity(a, &first) && read_identity(b, &second) && first.nodes == second.nodes
        && memcmp(first.hash, second.hash, sizeof first.hash) == 0;
}

int32_t purr_skinned_bone_count(const purr_list data)
{
    const model_facts *f = known_model(data);
    if (f) return (int32_t)f->nodes;
    model_seen m;
    if (!open_model(data, &m)) return 0;
    const int32_t count = (int32_t)m.view.nodes;
    close_model(&m);
    return count;
}

int32_t purr_skinned_animation_count(const purr_list data)
{
    model_seen m;
    if (!open_model(data, &m)) return 0;
    const int32_t count = (int32_t)m.view.clips;
    close_model(&m);
    return count;
}

enum { NAMED_BONE, NAMED_ANIMATION, NAMED_SHAPE };

// Names found, kept on each thread for models with a key: a rig's members
// (`bones.head`) are looked up by name each time they're read. A name is
// matched by its bytes, so a slot another name took only misses.
typedef struct name_seen {
    model_key key;
    int32_t kind, found;
    uint32_t length;
    char name[40];
} name_seen;

enum { NAMES_SEEN = 64 };
static PURR_THREAD_LOCAL name_seen names_seen[NAMES_SEEN];

static int32_t search_name(const purr_list data, const purr_str name, const int kind);

static int32_t find_name(const purr_list data, const purr_str name, const int kind)
{
    if (!name.ptr || name.bytes <= 0) return -1;
    const model_facts *f = (size_t)name.bytes <= sizeof names_seen[0].name ? known_model(data) : NULL;
    if (!f) return search_name(data, name, kind);
    name_seen *seen = &names_seen[(purr_hash(name.ptr, (size_t)name.bytes) ^ (uint64_t)kind) & (NAMES_SEEN - 1u)];
    if (seen->kind == kind && seen->length == (uint32_t)name.bytes && memcmp(&seen->key, &f->key, sizeof f->key) == 0
        && memcmp(seen->name, name.ptr, (size_t)name.bytes) == 0) return seen->found;
    const int32_t found = search_name(data, name, kind);
    *seen = (name_seen){.key = f->key, .kind = kind, .found = found, .length = (uint32_t)name.bytes};
    memcpy(seen->name, name.ptr, (size_t)name.bytes);
    return found;
}

static int32_t search_name(const purr_list data, const purr_str name, const int kind)
{
    model_seen m;
    if (!open_model(data, &m)) return -1;
    int32_t found = -1;
    const uint32_t count = kind == NAMED_ANIMATION ? m.view.clips : kind == NAMED_SHAPE ? m.view.shapes : m.view.nodes;
    for (uint32_t i = 0; i < count; i++) {
        const char *text;
        uint32_t length;
        if (kind == NAMED_ANIMATION) {
            purr_skinned_clip_data c;
            if (!purr_skinned_data_clip(&m.view, i, &c)) continue;
            text = c.name;
            length = c.name_length;
        } else if (kind == NAMED_SHAPE) {
            purr_skinned_shape_data s;
            if (!purr_skinned_data_shape(&m.view, i, &s)) continue;
            text = s.name;
            length = s.name_length;
        } else {
            purr_skinned_node_data n;
            if (!purr_skinned_data_node(&m.view, i, &n)) continue;
            text = n.name;
            length = n.name_length;
        }
        if (length != (uint32_t)name.bytes || memcmp(text, name.ptr, length) != 0) continue;
        if (found >= 0) { found = -1; break; } // Ambiguous names have no typed reference.
        found = (int32_t)i;
    }
    close_model(&m);
    return found;
}

int32_t purr_skinned_find_bone(const purr_list data, const purr_str name) { return find_name(data, name, NAMED_BONE); }
int32_t purr_skinned_find_animation(const purr_list data, const purr_str name) { return find_name(data, name, NAMED_ANIMATION); }
int32_t purr_skinned_find_shape(const purr_list data, const purr_str name) { return find_name(data, name, NAMED_SHAPE); }

static purr_str read_name(const purr_list data, const int32_t index, const int kind)
{
    if (index < 0) return PURR_STR_EMPTY;
    model_seen m;
    if (!open_model(data, &m)) return PURR_STR_EMPTY;
    const char *text = NULL;
    uint32_t length = 0;
    if (kind == NAMED_ANIMATION) {
        purr_skinned_clip_data c;
        if (purr_skinned_data_clip(&m.view, (uint32_t)index, &c)) { text = c.name; length = c.name_length; }
    } else if (kind == NAMED_SHAPE) {
        purr_skinned_shape_data s;
        if (purr_skinned_data_shape(&m.view, (uint32_t)index, &s)) { text = s.name; length = s.name_length; }
    } else {
        purr_skinned_node_data n;
        if (purr_skinned_data_node(&m.view, (uint32_t)index, &n)) { text = n.name; length = n.name_length; }
    }
    purr_str out = PURR_STR_EMPTY;
    if (text && length) {
        char *copy = purr_scratch_memory((size_t)length + 1u);
        memcpy(copy, text, length);
        copy[length] = '\0';
        out = purr_str_from_cstr(copy);
    }
    close_model(&m);
    return out;
}

purr_str purr_skinned_bone_name(const purr_list data, const int32_t bone) { return read_name(data, bone, NAMED_BONE); }
purr_str purr_skinned_animation_name(const purr_list data, const int32_t animation) { return read_name(data, animation, NAMED_ANIMATION); }
purr_str purr_skinned_shape_name(const purr_list data, const int32_t shape) { return read_name(data, shape, NAMED_SHAPE); }

int32_t purr_skinned_shape_count(const purr_list data)
{
    model_seen m;
    if (!open_model(data, &m)) return 0;
    const int32_t count = m.view.shapes > INT32_MAX ? INT32_MAX : (int32_t)m.view.shapes;
    close_model(&m);
    return count;
}

float purr_skinned_shape_weight(const purr_list data, const int32_t shape)
{
    if (shape < 0) return 0.0f;
    model_seen m;
    if (!open_model(data, &m)) return 0.0f;
    purr_skinned_shape_data s;
    const float weight = purr_skinned_data_shape(&m.view, (uint32_t)shape, &s) ? s.weight : 0.0f;
    close_model(&m);
    return weight;
}

purr_list purr_skinned_shaped(const purr_list data, const purr_list weights, const purr_list vertices, const uint32_t vertex_size,
                              const int32_t position_at, const int32_t normal_at, const int32_t tangent_at)
{
    model_seen m;
    if (!open_model(data, &m)) return vertices;
    const int32_t places[3] = {position_at, normal_at, tangent_at};
    bool fits = vertex_size != 0u && purr_list_count(vertices) == (int32_t)m.view.vertices && m.view.vertices <= INT32_MAX;
    for (uint32_t a = 0; a < 3u; a++) fits = fits && (places[a] < 0 || (uint64_t)places[a] + 12u <= vertex_size);
    const int32_t given = purr_list_count(weights);
    purr_list out = vertices;
    bool copied = false;
    for (uint32_t i = 0; fits && i < m.view.shapes; i++) {
        purr_skinned_shape_data shape;
        if (!purr_skinned_data_shape(&m.view, i, &shape)) break;
        const float *weight = (int64_t)i < given ? purr_list_at(weights, (int32_t)i, sizeof(float)) : NULL;
        const float by = weight && purr_is_finite_f(*weight) ? *weight - shape.weight : 0.0f;
        if (by == 0.0f || !purr_is_finite_f(by)) continue;
        for (uint32_t k = 0; k < shape.deltas; k++) {
            purr_skinned_shape_delta_data delta;
            if (!purr_skinned_data_shape_delta(&m.view, shape.first_delta + k, &delta)) continue;
            if (!copied) {
                // A copy of an asset's or the pack's vertices shares them until it's prepared
                out = purr_list_copy(vertices, vertex_size);
                purr_list_prepare(&out, vertex_size, PURR_IN_SCRATCH);
                copied = true;
            }
            uint8_t *vertex = purr_list_at_mut(out, (int32_t)delta.vertex, vertex_size);
            if (!vertex) continue;
            const float *moves[3] = {delta.position, delta.normal, delta.tangent};
            for (uint32_t a = 0; a < 3u; a++) {
                if (places[a] < 0) continue;
                float value[3];
                memcpy(value, vertex + places[a], sizeof value);
                for (uint32_t c = 0; c < 3u; c++) {
                    const float moved = value[c] + by * moves[a][c];
                    if (purr_is_finite_f(moved)) value[c] = moved;
                }
                memcpy(vertex + places[a], value, sizeof value);
            }
        }
    }
    close_model(&m);
    return out;
}

float purr_skinned_animation_duration(const purr_list data, const int32_t animation)
{
    if (animation < 0) return 0.0f;
    model_seen m;
    if (!open_model(data, &m)) return 0.0f;
    purr_skinned_clip_data c;
    const float length = purr_skinned_data_clip(&m.view, (uint32_t)animation, &c) ? c.length : 0.0f;
    close_model(&m);
    return length;
}

bool purr_skinned_rest(const purr_list data, purr_list *transforms, const uint32_t where)
{
    if (!transforms) return false;
    model_seen m;
    if (!open_model(data, &m)) return false;
    uint64_t version;
    const bool valid = purr_pack_skinned_version(data, &version) || nodes_valid(&m.view);
    if (valid) fill_rest(&m.view, transforms, where);
    close_model(&m);
    return valid;
}

static bool channel_valid(const purr_skinned_data_view *v, const purr_skinned_channel_data *c)
{
    // Both callers obtain c through data_channel, which checks the complete
    // descriptor and key spans. Scan their contents once rather than repeating
    // those checks and constructing three temporary vectors for every key.
    if (!c->keys) return false;
    const uint8_t *times = v->data + c->times_at;
    const float first = validated_number(times);
    if (!purr_is_finite_f(first) || !(first >= 0.0f)) return false;
    // Independent adjacent comparisons and a reduction let native/web
    // compilers vectorize the complete scan. Keep float comparisons so -0
    // remains a valid first key, while either ordering of +/-0 is rejected.
    uint32_t invalid = 0u;
    for (uint32_t i = 1u; i < c->keys; i++) {
        const uint32_t bits = validated_word(times + (size_t)i * 4u);
        const float time = validated_number(times + (size_t)i * 4u);
        const float previous = validated_number(times + (size_t)(i - 1u) * 4u);
        invalid |= (uint32_t)((bits & 0x7f800000u) == 0x7f800000u);
        invalid |= (uint32_t)!(time > previous);
    }
    const uint32_t width = c->path == PURR_SKINNED_ROTATION ? 4u : 3u;
    const uint32_t copies = c->interpolation == PURR_SKINNED_CUBICSPLINE ? 3u : 1u;
    const uint64_t words = (uint64_t)c->keys * width * copies;
    const uint8_t *values = v->data + c->values_at;
    for (uint64_t i = 0; i < words; i++) {
        invalid |= (uint32_t)((validated_word(values + (size_t)i * 4u) & 0x7f800000u) == 0x7f800000u);
    }
    return invalid == 0u;
}

// These readers require complete channel/key validation, or current immutable-
// pack provenance. The latter still needs the sampler's first-time >=0 guard.
// The opened model stays live and unchanged through sampling; no pointer escapes.
static void validated_channel(const purr_skinned_data_view *v, const uint32_t index, purr_skinned_channel_data *out)
{
    const uint8_t *p = v->data + v->channel_at + (size_t)index * PURR_SKINNED_CHANNEL_SIZE;
    *out = (purr_skinned_channel_data){validated_word(p), validated_word(p + 4u), validated_word(p + 8u),
                                     validated_word(p + 12u), validated_word(p + 16u), validated_word(p + 20u)};
}

static float validated_time(const purr_skinned_data_view *v, const purr_skinned_channel_data *c, const uint32_t index)
{
    return validated_number(v->data + c->times_at + (size_t)index * 4u);
}

enum { SAMPLE_INTERVAL_SLOTS = 4, SAMPLE_INTERVAL_KEYS = 32 };

typedef struct sample_interval {
    const uint8_t *times;
    uint32_t keys, low;
} sample_interval;

typedef struct sample_intervals {
    sample_interval slots[SAMPLE_INTERVAL_SLOTS];
} sample_intervals;

static uint32_t sampled_interval(const purr_skinned_data_view *v, const purr_skinned_channel_data *c,
                                const float seconds, sample_intervals *intervals)
{
    // One call samples one clock against an unchanged opened model. Short
    // tracks can reuse only the search result after exact time-byte equality;
    // values, paths and interpolation never enter this cache. Bound comparisons
    // to 128 bytes, so long or colliding tracks retain bounded extra work.
    sample_interval *slot = intervals && c->keys <= SAMPLE_INTERVAL_KEYS
        ? &intervals->slots[c->keys % SAMPLE_INTERVAL_SLOTS] : NULL;
    const uint8_t *times = v->data + c->times_at;
    if (slot && slot->keys == c->keys
        && (slot->times == times || purr_same_bytes(slot->times, times, (size_t)c->keys * 4u))) return slot->low;
    uint32_t low = 0, high = c->keys;
    while (low < high) {
        const uint32_t middle = low + (high - low) / 2u;
        const float time = validated_time(v, c, middle);
        if (time <= seconds) low = middle + 1u;
        else high = middle;
    }
    if (slot) *slot = (sample_interval){times, c->keys, low};
    return low;
}

// Where a clock falls among a channel's keys, from sampled_interval's low:
// the same for every channel whose key times are the same bytes.
typedef struct key_clock {
    uint32_t before, low;
    bool held; // Before the first key or past the last: the value of the key before
    float span, t;
} key_clock;

static key_clock clock_of(const purr_skinned_data_view *v, const purr_skinned_channel_data *c, const float seconds,
                          const uint32_t low)
{
    key_clock k = {low ? low - 1u : 0u, low, low == 0u || low == c->keys, 0.0f, 0.0f};
    if (k.held) return k;
    const float first_time = validated_time(v, c, k.before);
    k.span = validated_time(v, c, low) - first_time;
    k.t = purr_saturate_f((seconds - first_time) / k.span);
    return k;
}

// A key's value or tangent: three lanes and a zero, or a rotation's four.
// Fixed widths keep the decoding to loads, without library calls.
static purr_float4 key_value(const uint8_t *p, const bool rotation)
{
    return purr_f4(validated_number(p), validated_number(p + 4u), validated_number(p + 8u),
                   rotation ? validated_number(p + 12u) : 0.0f);
}

// purr_slerp_q, except that its nlerp branch leaves the normalizing to the
// caller (one more, normalize says).
static purr_float4 linear_rotation(const purr_float4 a, const purr_float4 b, const float t, uint32_t *normalize)
{
    float dt = purr_dot_q((purr_quaternion){a}, (purr_quaternion){b});
    purr_float4 bv = b;
    if (dt < 0.0f) {
        dt = -dt;
        bv = purr_neg_f4(bv);
    }
    if (dt < 0.9995f) return purr_slerp_q((purr_quaternion){a}, (purr_quaternion){b}, t).value;
    // purr_nlerp_q(a, bv, t)
    const purr_float4 nv = purr_dot_q((purr_quaternion){a}, (purr_quaternion){bv}) < 0.0f ? purr_neg_f4(bv) : bv;
    ++*normalize;
    return purr_lerp_f4(a, nv, purr_f4_splat(t));
}

// Only the values interpolation reads are decoded. A rotation is normalized
// `normalize` more times (purr_normalize_q) to finish it.
static inline __attribute__((always_inline)) purr_float4 sampled_value(const purr_skinned_data_view *v,
                                 const purr_skinned_channel_data *c, const key_clock *k, uint32_t *normalize)
{
    const bool rotation = c->path == PURR_SKINNED_ROTATION, cubic = c->interpolation == PURR_SKINNED_CUBICSPLINE;
    const uint32_t width = rotation ? 16u : 12u;
    const size_t key = cubic ? width * 3u : width;
    const uint8_t *values = v->data + c->values_at + (cubic ? width : 0u);
    *normalize = 0;
    const purr_float4 a = key_value(values + k->before * key, rotation);
    if (k->held || c->interpolation == PURR_SKINNED_STEP) return a;
    const purr_float4 b = key_value(values + k->low * key, rotation);
    const float span = k->span, t = k->t;
    if (!cubic) return rotation ? linear_rotation(a, b, t, normalize) : purr_lerp_f4(a, b, purr_f4_splat(t));
    const purr_float4 out = key_value(values + k->before * key + width, rotation);
    const purr_float4 in = key_value(values + k->low * key - width, rotation);
    const float first[4] = {a.x, a.y, a.z, a.w}, first_out[4] = {out.x, out.y, out.z, out.w};
    const float value[4] = {b.x, b.y, b.z, b.w}, before[4] = {in.x, in.y, in.z, in.w};
    const float t2 = t * t, t3 = t2 * t;
    const float h0 = (2.0f * t3 - 3.0f * t2) + 1.0f, h1 = (t3 - 2.0f * t2) + t;
    const float h2 = -2.0f * t3 + 3.0f * t2, h3 = t3 - t2;
    float parts[4];
    for (uint32_t i = 0; i < 4u; i++) parts[i] = ((h0 * first[i] + h1 * span * first_out[i]) + h2 * value[i]) + h3 * span * before[i];
    *normalize = rotation;
    return purr_f4(parts[0], parts[1], parts[2], parts[3]);
}

typedef struct named_node {
    uint64_t hash;
    int32_t index;
    bool ambiguous;
} named_node;

typedef struct node_names {
    named_node *slots;
    uint32_t mask;
} node_names;

static bool same_name(const purr_skinned_node_data *a, const purr_skinned_node_data *b)
{
    return a->name_length == b->name_length && memcmp(a->name, b->name, a->name_length) == 0;
}

static node_names index_names(const purr_skinned_data_view *v)
{
    uint32_t room = 1u;
    while ((uint64_t)room < (uint64_t)v->nodes * 2u) room *= 2u;
    node_names names = {purr_scratch_memory((size_t)room * sizeof(named_node)), room - 1u};
    for (uint32_t i = 0; i < room; i++) names.slots[i] = (named_node){.index = -1};
    for (uint32_t i = 1; i < v->nodes; i++) {
        purr_skinned_node_data n;
        validated_node(v, i, &n);
        if (!n.name_length) continue;
        const uint64_t hash = purr_hash(n.name, n.name_length);
        uint32_t at = (uint32_t)hash & names.mask;
        while (names.slots[at].index >= 0) {
            purr_skinned_node_data previous;
            validated_node(v, (uint32_t)names.slots[at].index, &previous);
            if (names.slots[at].hash == hash && same_name(&n, &previous)) break;
            at = (at + 1u) & names.mask;
        }
        if (names.slots[at].index >= 0) names.slots[at].ambiguous = true;
        else names.slots[at] = (named_node){hash, (int32_t)i, false};
    }
    return names;
}

// The node named like n, flagged ambiguous when several are; NULL for none.
static const named_node *named_slot(const purr_skinned_data_view *v, const node_names names, const purr_skinned_node_data *n)
{
    if (!n->name_length) return NULL;
    const uint64_t hash = purr_hash(n->name, n->name_length);
    uint32_t at = (uint32_t)hash & names.mask;
    while (names.slots[at].index >= 0) {
        purr_skinned_node_data found;
        validated_node(v, (uint32_t)names.slots[at].index, &found);
        if (names.slots[at].hash == hash && same_name(n, &found)) return &names.slots[at];
        at = (at + 1u) & names.mask;
    }
    return NULL;
}

static bool same_transform(const purr_bone_transform a, const purr_bone_transform b)
{
    const bool rotation = (a.rotation.value.x == b.rotation.value.x && a.rotation.value.y == b.rotation.value.y
                           && a.rotation.value.z == b.rotation.value.z && a.rotation.value.w == b.rotation.value.w)
        || (a.rotation.value.x == -b.rotation.value.x && a.rotation.value.y == -b.rotation.value.y
            && a.rotation.value.z == -b.rotation.value.z && a.rotation.value.w == -b.rotation.value.w);
    return a.position.x == b.position.x && a.position.y == b.position.y && a.position.z == b.position.z
        && a.scale.x == b.scale.x && a.scale.y == b.scale.y && a.scale.z == b.scale.z && rotation;
}

// FBX conversion retains its scene root under the canonical identity root.
// A static identity wrapper has no effect on named bones' parent-local TRS.
static bool root_wrapper(const purr_skinned_data_view *v, const uint32_t index)
{
    if (index == 0u) return false;
    purr_skinned_node_data n;
    validated_node(v, index, &n);
    const purr_bone_transform identity = {purr_f3(0, 0, 0), {purr_f4(0, 0, 0, 1)}, purr_f3(1, 1, 1)};
    return n.parent == 0 && n.name_length == 0u
        && same_transform(local_of(&n), identity);
}

static bool wrapper_channel_at_rest(const purr_skinned_data_view *v, const purr_skinned_channel_data *channel)
{
    const uint32_t width = channel->path == PURR_SKINNED_ROTATION ? 4u : 3u;
    float rotation_sign = 0.0f;
    for (uint32_t i = 0; i < channel->keys; i++) {
        float time, value[4], in[4], out[4];
        if (!purr_skinned_data_key(v, channel, i, &time, value, in, out)) return false;
        if (channel->path == PURR_SKINNED_ROTATION && channel->interpolation == PURR_SKINNED_CUBICSPLINE) {
            if (i != 0u && value[3] != rotation_sign) return false;
            rotation_sign = value[3];
        }
        for (uint32_t k = 0; k < width; k++) {
            const float rest = channel->path == PURR_SKINNED_SCALE || (channel->path == PURR_SKINNED_ROTATION && k == 3u) ? 1.0f : 0.0f;
            if (value[k] != rest && !(channel->path == PURR_SKINNED_ROTATION && k == 3u && value[k] == -1.0f)) return false;
            if (channel->interpolation == PURR_SKINNED_CUBICSPLINE && (in[k] != 0.0f || out[k] != 0.0f)) return false;
        }
    }
    return true;
}

static bool require_clip(const purr_skinned_data_view *v, const uint32_t index, uint8_t *required, const bool keys)
{
    purr_skinned_clip_data clip;
    if (!purr_skinned_data_clip(v, index, &clip)) return false;
    for (uint32_t i = 0; i < clip.channels; i++) {
        purr_skinned_channel_data channel;
        if (!purr_skinned_data_channel(v, clip.first_channel + i, &channel) || (keys && !channel_valid(v, &channel))) return false;
        if (root_wrapper(v, channel.node) && !wrapper_channel_at_rest(v, &channel)) return false;
        required[channel.node] = 1u;
    }
    return true;
}

// Exporters such as Blender write the armature object as a named node above
// the skeleton's top bone, carrying the object's transform (a centimetre rig's
// 0.01 scale, say). A named top-level node with no node of its name on the
// other side is folded: its transform moves into its bound children's
// parent-local transforms, so their model-space results stay as authored.
// A source node the model has no node of its name for is skipped: a clip may
// animate nodes a model lacks (IK helpers, another part's bones), and their
// channels are left out, as Unity does.
enum { BIND_WRAPPER = -2, BIND_FOLDED = -3, BIND_SKIPPED = -4 };

typedef struct node_binding {
    int32_t *map;   // Source node to target node, BIND_WRAPPER, BIND_FOLDED or BIND_SKIPPED.
    int32_t *outer; // A bound source node's folded source parent, or -1.
    int32_t *inner; // A bound source node's folded target parent, or -1.
    bool folds;
} node_binding;

static bool top_level(const purr_skinned_data_view *v, const purr_skinned_node_data *n)
{
    return n->parent == 0 || (n->parent > 0 && root_wrapper(v, (uint32_t)n->parent));
}

// Folding a uniform scale keeps every composed transform an exact TRS.
static bool uniform_scale(const purr_float3 s)
{
    const float size = s.x < 0.0f ? -s.x : s.x, y = s.y - s.x, z = s.z - s.x;
    const float tolerance = 1e-5f * size;
    return (y < 0.0f ? -y : y) <= tolerance && (z < 0.0f ? -z : z) <= tolerance;
}

static bool target_fold(const purr_skinned_data_view *target, const uint32_t index,
                        const purr_skinned_data_view *source, const node_names source_names)
{
    purr_skinned_node_data n;
    validated_node(target, index, &n);
    return !root_wrapper(target, index) && top_level(target, &n) && n.name_length && !named_slot(source, source_names, &n)
        && n.scale[0] != 0.0f && uniform_scale(local_of(&n).scale);
}

// outer * inner, as one parent-local transform.
static purr_bone_transform fold_into(const purr_bone_transform outer, const purr_bone_transform inner)
{
    return (purr_bone_transform){
        purr_add_f3(outer.position, purr_rotate_q(outer.rotation, purr_mul_f3(outer.scale, inner.position))),
        purr_normalize_q(purr_mul_q(outer.rotation, inner.rotation)),
        purr_mul_f3(outer.scale, inner.scale)};
}

// inverse(outer) * inner, for a target node below a folded target parent.
static purr_bone_transform fold_out(const purr_bone_transform outer, const purr_bone_transform inner)
{
    const purr_quaternion back = purr_conjugate_q(purr_normalize_q(outer.rotation));
    return (purr_bone_transform){
        purr_div_f3(purr_rotate_q(back, purr_sub_f3(inner.position, outer.position)), outer.scale),
        purr_normalize_q(purr_mul_q(back, inner.rotation)),
        purr_div_f3(inner.scale, outer.scale)};
}

static purr_bone_transform bound_local(const node_binding *b, const purr_skinned_data_view *target, const uint32_t node,
                                       const purr_bone_transform *source_locals, purr_bone_transform local)
{
    if (b->outer[node] >= 0) local = fold_into(source_locals[b->outer[node]], local);
    if (b->inner[node] >= 0) {
        purr_skinned_node_data n;
        validated_node(target, (uint32_t)b->inner[node], &n);
        local = fold_out(local_of(&n), local);
    }
    return local;
}

#define NODE_NAME(n) (int)((n).name_length > 80u ? 80u : (n).name_length), (n).name

static void parent_name(const purr_skinned_data_view *v, const int32_t parent, char *out, const size_t size)
{
    purr_skinned_node_data p;
    if (parent > 0) validated_node(v, (uint32_t)parent, &p);
    if (parent > 0 && p.name_length) snprintf(out, size, "\"%.*s\"", NODE_NAME(p));
    else snprintf(out, size, "%s", parent > 0 ? "an unnamed node" : "nothing");
}

// Map required source nodes to target nodes. On failure, why says which
// node differs, unless data was invalid.
static bool bind_nodes(const purr_skinned_data_view *target, const purr_skinned_data_view *source, uint8_t *required,
                       node_binding *out, char *why, const size_t why_size)
{
    const node_names target_names = index_names(target), source_names = index_names(source);
    int32_t *map = purr_scratch_memory((size_t)source->nodes * 3u * sizeof *map);
    for (size_t i = 0; i < (size_t)source->nodes * 3u; i++) map[i] = -1;
    *out = (node_binding){map, map + source->nodes, map + (size_t)source->nodes * 2u, false};
    map[0] = 0;
    for (uint32_t i = source->nodes; i-- > 1u;) {
        if (!required[i]) continue;
        purr_skinned_node_data n;
        validated_node(source, i, &n);
        required[n.parent] = 1u;
    }
    for (uint32_t i = 0; i < source->nodes; i++) {
        if (!required[i]) continue;
        purr_skinned_node_data n, to;
        validated_node(source, i, &n);
        if (root_wrapper(source, i)) {
            map[i] = BIND_WRAPPER; // Transparent, never copied onto the canonical root.
            continue;
        }
        if (i != 0u) {
            const named_node *own = named_slot(source, source_names, &n), *found = named_slot(target, target_names, &n);
            if (!own) {
                snprintf(why, why_size, "it moves an unnamed node, or one below it, which can't be matched by name");
                return false;
            }
            if (own->ambiguous) {
                snprintf(why, why_size, "it has more than one node named \"%.*s\"", NODE_NAME(n));
                return false;
            }
            if (!found && top_level(source, &n)) {
                map[i] = BIND_FOLDED;
                out->folds = true;
                continue;
            }
            if (found && found->ambiguous) {
                snprintf(why, why_size, "the model has more than one node named \"%.*s\"", NODE_NAME(n));
                return false;
            }
            if (!found) {
                map[i] = BIND_SKIPPED;
                continue;
            }
            map[i] = found->index;
        }
        validated_node(target, (uint32_t)map[i], &to);
        int32_t source_parent = n.parent > 0 && root_wrapper(source, (uint32_t)n.parent) ? 0 : n.parent;
        int32_t target_parent = to.parent > 0 && root_wrapper(target, (uint32_t)to.parent) ? 0 : to.parent;
        if (source_parent > 0 && map[source_parent] == BIND_FOLDED) {
            out->outer[i] = source_parent;
            out->folds = true;
            source_parent = 0;
        }
        if (source_parent == 0 && target_parent > 0 && target_fold(target, (uint32_t)target_parent, source, source_names)) {
            out->inner[i] = target_parent;
            out->folds = true;
            target_parent = 0;
        }
        if (source_parent > 0 && map[source_parent] == BIND_SKIPPED) {
            // A node both have keeps its parent chain: one below a node the
            // model lacks would be moved relative to another parent.
            char in_source[100];
            parent_name(source, n.parent, in_source, sizeof in_source);
            snprintf(why, why_size, "\"%.*s\" is below %s in it, which the model doesn't have", NODE_NAME(n), in_source);
            return false;
        }
        if (target_parent != (source_parent < 0 ? -1 : map[source_parent])) {
            char in_source[100], in_target[100];
            parent_name(source, n.parent, in_source, sizeof in_source);
            parent_name(target, to.parent, in_target, sizeof in_target);
            snprintf(why, why_size, "\"%.*s\" is below %s in it but below %s in the model", NODE_NAME(n), in_source, in_target);
            return false;
        }
    }
    // A folded node is above bound bones; one moving nothing bound is a node
    // the model lacks, skipped.
    for (uint32_t i = 0; i < source->nodes; i++) {
        if (out->outer[i] >= 0) required[out->outer[i]] = 2u;
    }
    uint32_t bound = 0, skipped = 0, first_skipped = 0;
    for (uint32_t i = 1; i < source->nodes; i++) {
        if (!required[i]) continue;
        if (map[i] == BIND_FOLDED && required[i] != 2u) map[i] = BIND_SKIPPED;
        if (map[i] == BIND_SKIPPED && !skipped++) first_skipped = i;
        if (map[i] >= 0) bound++;
    }
    // Nothing it moves is in the model: another rig altogether, not a part of one.
    if (skipped && !bound) {
        purr_skinned_node_data n;
        validated_node(source, first_skipped, &n);
        snprintf(why, why_size, "the model has none of the nodes it moves, such as \"%.*s\"", NODE_NAME(n));
        return false;
    }
    return true;
}

// A folded node's default and every key of its scale channels stay uniform.
static bool clip_folds_uniform(const purr_skinned_data_view *v, const uint32_t index, const node_binding *b,
                               const uint8_t *required, char *why, const size_t why_size)
{
    purr_skinned_clip_data clip;
    if (!purr_skinned_data_clip(v, index, &clip)) return false;
    for (uint32_t i = 0; i < v->nodes; i++) {
        purr_skinned_node_data n;
        if (!required[i] || b->map[i] != BIND_FOLDED) continue;
        validated_node(v, i, &n);
        bool uniform = uniform_scale(local_of(&n).scale);
        for (uint32_t c = 0; uniform && c < clip.channels; c++) {
            purr_skinned_channel_data channel;
            if (!purr_skinned_data_channel(v, clip.first_channel + c, &channel)) return false;
            if (channel.node != i || channel.path != PURR_SKINNED_SCALE) continue;
            for (uint32_t k = 0; uniform && k < channel.keys; k++) {
                float time, value[4], in[4], out[4];
                if (!purr_skinned_data_key(v, &channel, k, &time, value, in, out)) return false;
                uniform = uniform_scale(purr_f3(value[0], value[1], value[2]))
                    && (channel.interpolation != PURR_SKINNED_CUBICSPLINE
                        || (in[0] == in[1] && in[0] == in[2] && out[0] == out[1] && out[0] == out[2]));
            }
        }
        if (!uniform) {
            snprintf(why, why_size, "\"%.*s\" above its bones scales unevenly, so it can't be folded into them", NODE_NAME(n));
            return false;
        }
    }
    return true;
}

// Say once, for each pair of models and clip, why a binding failed: the
// result is otherwise a pose left as it was, with nothing to say why.
static void report_binding(const purr_skinned_data_view *target, const purr_skinned_data_view *source,
                           const int32_t clip, const char *why)
{
    static _Atomic uint64_t reported[64];
    if (!why[0]) return;
    uint8_t identity[68];
    memcpy(identity, target->skeleton_hash, 32u);
    memcpy(identity + 32, source->skeleton_hash, 32u);
    memcpy(identity + 64, &clip, 4u);
    const uint64_t key = purr_hash(identity, sizeof identity) | 1u;
    for (uint32_t k = 0;; k++) {
        if (k == 64u) return;
        uint64_t seen = 0u;
        if (atomic_compare_exchange_strong(&reported[(key + k) & 63u], &seen, key)) break;
        if (seen == key) return;
    }
    char text[640];
    purr_skinned_clip_data c;
    if (clip >= 0 && purr_skinned_data_clip(source, (uint32_t)clip, &c)) {
        snprintf(text, sizeof text, "purr: animation \"%.*s\" doesn't fit this SkinnedMesh, so the pose is unchanged: %s."
                 " Export the clip with the model's bone names and hierarchy.",
                 (int)(c.name_length > 80u ? 80u : c.name_length), c.name, why);
    } else {
        snprintf(text, sizeof text, "purr: a pose of another model doesn't fit this SkinnedMesh, so the pose is unchanged: %s."
                 " Export the animation with the model's bone names and hierarchy.", why);
    }
    purr_debug_log(text);
}

// What sampling a clip onto a pose does, decided from the models' bytes
// alone: whether it binds, which output node each channel writes and the
// pose before any channel. Applying one only searches and interpolates, with
// the expressions and channel order of the samplers before plans, so a kept
// plan gives the same bits as one made for a single call.
#define PLAN_SEARCH UINT32_MAX // A channel searching its own key times

typedef struct plan_channel {
    purr_skinned_channel_data channel;
    int32_t to;     // An output node, or -1 - a folded node's slot
    uint32_t group; // Channels whose key times are the same bytes share one search
} plan_channel;

typedef struct plan_fold {
    int32_t to, outer; // The output node; the folded slot composed above it, or -1
    bool inner;        // Divide rest, a folded target parent's, out of it
    purr_bone_transform rest;
} plan_fold;

enum { PLAN_OWN = 1, PLAN_INTO };

typedef struct plan_key {
    model_key target, source;
    int32_t animation;
    uint32_t mode;
} plan_key;

typedef struct sample_plan {
    plan_key key;
    _Atomic uint32_t refs;
    uint64_t used;
    bool valid;
    uint32_t target_size, source_size; // The opened views' sizes, checked again on use
    float length;
    uint32_t nodes, channels, folded, folds, groups;
    purr_bone_transform *initial, *folded_initial;
    plan_channel *channel;
    plan_fold *fold;
} sample_plan;

// purr_skinned_sample's checks, then its channels onto the model's own nodes.
static bool plan_own(const purr_list data, const purr_skinned_data_view *v, const int32_t animation, sample_plan *p)
{
    bool nonnegative = false;
    const bool packed = purr_pack_skinned_sample_proof(data, &nonnegative);
    purr_skinned_clip_data clip;
    bool valid = (packed || nodes_valid(v)) && purr_skinned_data_clip(v, (uint32_t)animation, &clip);
    for (uint32_t i = 0; valid && !(packed && nonnegative) && i < clip.channels; i++) {
        purr_skinned_channel_data channel;
        if (packed) {
            validated_channel(v, clip.first_channel + i, &channel);
            // The ordinary proof permits first times in (-1, 0). Without
            // the stronger load-time fact, check this selected clip only.
            valid = validated_time(v, &channel, 0u) >= 0.0f;
        } else valid = purr_skinned_data_channel(v, clip.first_channel + i, &channel) && channel_valid(v, &channel);
    }
    if (!valid) return false;
    p->nodes = v->nodes;
    p->initial = purr_scratch_memory((size_t)v->nodes * sizeof *p->initial);
    for (uint32_t i = 0; i < v->nodes; i++) p->initial[i] = rest_of(v, i);
    p->length = clip.length;
    p->channel = purr_scratch_memory((size_t)clip.channels * sizeof *p->channel + 1u);
    for (uint32_t i = 0; i < clip.channels; i++) {
        plan_channel *c = &p->channel[p->channels++];
        validated_channel(v, clip.first_channel + i, &c->channel);
        c->to = (int32_t)c->channel.node;
        c->group = PLAN_SEARCH;
    }
    return true;
}

// Separate-file binding (bind_nodes): required source nodes onto the target's.
static bool plan_bound(const purr_skinned_data_view *target, const purr_skinned_data_view *source, const int32_t animation,
                       sample_plan *p)
{
    char why[400] = "";
    uint8_t *required = purr_scratch_memory(source->nodes);
    memset(required, 0, source->nodes);
    node_binding binding = {0};
    const bool valid = require_clip(source, (uint32_t)animation, required, true)
        && bind_nodes(target, source, required, &binding, why, sizeof why)
        && (!binding.folds || clip_folds_uniform(source, (uint32_t)animation, &binding, required, why, sizeof why));
    if (!valid) {
        report_binding(target, source, animation, why);
        return false;
    }
    p->nodes = target->nodes;
    p->initial = purr_scratch_memory((size_t)target->nodes * sizeof *p->initial);
    for (uint32_t i = 0; i < target->nodes; i++) p->initial[i] = rest_of(target, i);
    // Separate exports can store a take's starting pose as their defaults.
    // Required ancestors must follow those source locals too, just as when
    // binding an already sampled pose. Unrelated target nodes stay at rest.
    int32_t *slot = binding.folds ? purr_scratch_memory((size_t)source->nodes * sizeof *slot) : NULL;
    p->folded_initial = binding.folds ? purr_scratch_memory((size_t)source->nodes * sizeof *p->folded_initial) : NULL;
    for (uint32_t i = 0; i < source->nodes; i++) {
        if (!required[i] || (binding.map[i] < 0 && binding.map[i] != BIND_FOLDED)) continue;
        purr_skinned_node_data node;
        validated_node(source, i, &node);
        if (binding.map[i] == BIND_FOLDED) {
            slot[i] = (int32_t)p->folded;
            p->folded_initial[p->folded++] = local_of(&node);
        } else p->initial[binding.map[i]] = local_of(&node);
    }
    purr_skinned_clip_data clip;
    (void)purr_skinned_data_clip(source, (uint32_t)animation, &clip);
    p->length = clip.length;
    p->channel = purr_scratch_memory((size_t)clip.channels * sizeof *p->channel + 1u);
    for (uint32_t i = 0; i < clip.channels; i++) {
        purr_skinned_channel_data channel;
        (void)purr_skinned_data_channel(source, clip.first_channel + i, &channel);
        const int32_t to = binding.map[channel.node];
        if (to < 0 && to != BIND_FOLDED) continue;
        p->channel[p->channels++] = (plan_channel){channel, to == BIND_FOLDED ? -1 - slot[channel.node] : to, PLAN_SEARCH};
    }
    p->fold = binding.folds ? purr_scratch_memory((size_t)source->nodes * sizeof *p->fold) : NULL;
    for (uint32_t i = 0; binding.folds && i < source->nodes; i++) {
        if (!required[i] || binding.map[i] < 0 || (binding.outer[i] < 0 && binding.inner[i] < 0)) continue;
        plan_fold *f = &p->fold[p->folds++];
        memset(f, 0, sizeof *f);
        f->to = binding.map[i];
        f->outer = binding.outer[i] >= 0 ? slot[binding.outer[i]] : -1;
        f->inner = binding.inner[i] >= 0;
        if (f->inner) {
            purr_skinned_node_data n;
            validated_node(target, (uint32_t)binding.inner[i], &n);
            f->rest = local_of(&n);
        }
    }
    return true;
}

// A single-key channel always writes the same value, including its final
// rotation normalization. Bake unique writers into the initial pose once;
// duplicate node/path channels keep their original per-call write order.
static __attribute__((noinline)) void plan_constants(sample_plan *p, const purr_skinned_data_view *source)
{
    bool any = false;
    for (uint32_t i = 0; i < p->channels; i++) any |= p->channel[i].channel.keys == 1u;
    if (!any) return;
    const size_t slots = ((size_t)p->nodes + p->folded) * 3u;
    uint32_t *writers = purr_scratch_memory(slots * sizeof *writers);
    memset(writers, 0, slots * sizeof *writers);
    for (uint32_t i = 0; i < p->channels; i++) {
        const plan_channel *c = &p->channel[i];
        const uint32_t node = c->to < 0 ? p->nodes + (uint32_t)(-1 - c->to) : (uint32_t)c->to;
        writers[(size_t)node * 3u + c->channel.path]++;
    }
    uint32_t count = 0;
    for (uint32_t i = 0; i < p->channels; i++) {
        const plan_channel c = p->channel[i];
        const uint32_t node = c.to < 0 ? p->nodes + (uint32_t)(-1 - c.to) : (uint32_t)c.to;
        if (c.channel.keys != 1u || writers[(size_t)node * 3u + c.channel.path] != 1u) {
            p->channel[count++] = c;
            continue;
        }
        const key_clock k = {.held = true};
        uint32_t more;
        purr_float4 value = sampled_value(source, &c.channel, &k, &more);
        const uint32_t normalize = c.channel.path == PURR_SKINNED_ROTATION ? more + 1u : 0u;
        for (uint32_t n = 0; n < normalize; n++) value = purr_normalize_q((purr_quaternion){value}).value;
        purr_bone_transform *to = c.to < 0 ? &p->folded_initial[-1 - c.to] : &p->initial[c.to];
        if (c.channel.path == PURR_SKINNED_TRANSLATION) to->position = purr_f3(value.x, value.y, value.z);
        else if (c.channel.path == PURR_SKINNED_SCALE) to->scale = purr_f3(value.x, value.y, value.z);
        else to->rotation = (purr_quaternion){value};
    }
    p->channels = count;
}

// A scratch plan in one allocation of its own.
static sample_plan *plan_keep(const sample_plan *p)
{
    const size_t initial = (size_t)p->nodes * sizeof *p->initial, folded = (size_t)p->folded * sizeof *p->folded_initial;
    const size_t channels = (size_t)p->channels * sizeof *p->channel, folds = (size_t)p->folds * sizeof *p->fold;
    _Static_assert(sizeof(sample_plan) % 8u == 0u && _Alignof(purr_bone_transform) <= 8u && sizeof(purr_bone_transform) % 4u == 0u
                   && _Alignof(plan_channel) <= 4u && _Alignof(plan_fold) <= 4u, "a kept plan's tables follow each other");
    uint8_t *at = purr_alloc(sizeof *p + initial + folded + channels + folds);
    sample_plan *kept = (sample_plan *)(void *)at;
    memcpy(kept, p, sizeof *p);
    at += sizeof *p;
    kept->initial = (purr_bone_transform *)(void *)at;
    if (initial) memcpy(kept->initial, p->initial, initial);
    kept->folded_initial = (purr_bone_transform *)(void *)(at += initial);
    if (folded) memcpy(kept->folded_initial, p->folded_initial, folded);
    kept->channel = (plan_channel *)(void *)(at += folded);
    if (channels) memcpy(kept->channel, p->channel, channels);
    kept->fold = (plan_fold *)(void *)(at + channels);
    if (folds) memcpy(kept->fold, p->fold, folds);
    return kept;
}

// Channels of a kept plan whose key times are the same bytes search once:
// a 60 Hz resampled clip's channels mostly share one time track.
static void plan_groups(sample_plan *p, const purr_skinned_data_view *source)
{
    uint32_t *first = purr_scratch_memory((size_t)p->channels * sizeof *first + 4u);
    uint64_t *hashes = purr_scratch_memory((size_t)p->channels * sizeof *hashes + 8u);
    for (uint32_t i = 0; i < p->channels; i++) {
        plan_channel *c = &p->channel[i];
        const uint8_t *times = source->data + c->channel.times_at;
        const size_t bytes = (size_t)c->channel.keys * 4u;
        const uint64_t hash = purr_hash(times, bytes);
        uint32_t g = 0;
        for (; g < p->groups; g++) {
            const purr_skinned_channel_data *other = &p->channel[first[g]].channel;
            if (hashes[g] == hash && other->keys == c->channel.keys && memcmp(source->data + other->times_at, times, bytes) == 0) break;
        }
        if (g == p->groups) {
            first[g] = i;
            hashes[g] = hash;
            p->groups++;
        }
        c->group = g;
    }
}

static void plan_apply(const sample_plan *p, const purr_skinned_data_view *source, const float seconds,
                       purr_list *transforms, const uint32_t where)
{
    purr_list_resize(transforms, (int32_t)p->nodes, sizeof(purr_bone_transform), where);
    const uint64_t mark = purr_scratch_mark();
    purr_bone_transform *flat = scratch_transforms(*transforms, p->nodes);
    purr_list_cache cache = {0};
    if (flat) memcpy(flat, p->initial, (size_t)p->nodes * sizeof *flat);
    for (uint32_t i = 0; !flat && i < p->nodes; i++) {
        purr_bone_transform *to = purr_list_cached_at_mut(&cache, *transforms, (int32_t)i, sizeof *to);
        if (to) *to = p->initial[i];
    }
    purr_bone_transform *folded = p->folded ? purr_scratch_memory((size_t)p->folded * sizeof *folded) : NULL;
    if (folded) memcpy(folded, p->folded_initial, (size_t)p->folded * sizeof *folded);
    key_clock few[32];
    key_clock *clocks = p->groups <= 32u ? few : purr_scratch_memory((size_t)p->groups * sizeof *clocks);
    for (uint32_t g = 0; g < p->groups; g++) clocks[g].low = PLAN_SEARCH;
    const float clock = purr_clamp_f(seconds, 0.0f, p->length);
    sample_intervals intervals = {0};
    // Every channel's value, then the rotations' normalizing in a loop of its
    // own, where different channels' square roots and divisions overlap,
    // then the writes in channel order.
    purr_float4 few_values[192];
    uint8_t few_counts[192];
    purr_float4 *values = p->channels <= 192u ? few_values : purr_scratch_memory((size_t)p->channels * sizeof *values);
    uint8_t *normalize = p->channels <= 192u ? few_counts : purr_scratch_memory(p->channels);
    for (uint32_t i = 0; i < p->channels; i++) {
        const plan_channel *c = &p->channel[i];
        key_clock alone;
        const key_clock *k = &alone;
        if (c->group == PLAN_SEARCH) alone = clock_of(source, &c->channel, clock, sampled_interval(source, &c->channel, clock, &intervals));
        else {
            k = &clocks[c->group];
            if (k->low == PLAN_SEARCH) clocks[c->group] = clock_of(source, &c->channel, clock, sampled_interval(source, &c->channel, clock, NULL));
        }
        uint32_t more;
        values[i] = sampled_value(source, &c->channel, k, &more);
        // A pose's rotation is normalized once more as it's written.
        normalize[i] = (uint8_t)(c->channel.path == PURR_SKINNED_ROTATION ? more + 1u : 0u);
    }
    for (uint32_t i = 0; i < p->channels; i++) {
        for (uint32_t n = 0; n < normalize[i]; n++) values[i] = purr_normalize_q((purr_quaternion){values[i]}).value;
    }
    for (uint32_t i = 0; i < p->channels; i++) {
        const plan_channel *c = &p->channel[i];
        purr_bone_transform *to = c->to < 0 ? &folded[-1 - c->to]
            : flat ? flat + c->to : purr_list_cached_at_mut(&cache, *transforms, c->to, sizeof *to);
        if (!to) continue;
        const purr_float4 value = values[i];
        if (c->channel.path == PURR_SKINNED_TRANSLATION) to->position = purr_f3(value.x, value.y, value.z);
        else if (c->channel.path == PURR_SKINNED_SCALE) to->scale = purr_f3(value.x, value.y, value.z);
        else to->rotation = (purr_quaternion){value};
    }
    for (uint32_t i = 0; i < p->folds; i++) {
        const plan_fold *f = &p->fold[i];
        purr_bone_transform *to = flat ? flat + f->to : purr_list_cached_at_mut(&cache, *transforms, f->to, sizeof *to);
        if (!to) continue;
        purr_bone_transform local = *to;
        if (f->outer >= 0) local = fold_into(folded[f->outer], local);
        if (f->inner) local = fold_out(f->rest, local);
        *to = local;
    }
    // Flat scratch storage was sized before the mark, so only temporary
    // sampling arrays follow it. Other scratch writes may copy shared chunks.
    if (flat || where != PURR_IN_SCRATCH) purr_scratch_reset(mark);
}

// Kept plans, shared by every thread: a few ways for each set, the least
// recently used replaced. A plan stays alive while a caller holds it.
enum { PLAN_SETS = 64, PLAN_WAYS = 4 };
static sample_plan *plans[PLAN_SETS][PLAN_WAYS];
static uint64_t plans_used;
static atomic_flag plans_lock = ATOMIC_FLAG_INIT;

static void plan_release(sample_plan *p)
{
    if (p && atomic_fetch_sub_explicit(&p->refs, 1u, memory_order_acq_rel) == 1u) free(p);
}

static sample_plan **plan_set(const plan_key *key)
{
    return plans[purr_hash(key, sizeof *key) & (PLAN_SETS - 1u)];
}

static sample_plan *plan_find(const plan_key *key)
{
    sample_plan **set = plan_set(key);
    sample_plan *found = NULL;
    while (atomic_flag_test_and_set_explicit(&plans_lock, memory_order_acquire)) {}
    for (uint32_t w = 0; w < PLAN_WAYS && !found; w++) {
        if (!set[w] || memcmp(&set[w]->key, key, sizeof *key) != 0) continue;
        found = set[w];
        found->used = ++plans_used;
        atomic_fetch_add_explicit(&found->refs, 1u, memory_order_relaxed);
    }
    atomic_flag_clear_explicit(&plans_lock, memory_order_release);
    return found;
}

// Keeps made (held once by the caller) unless another thread kept its equal
// first, and returns the one kept, held once more for the caller.
static sample_plan *plan_share(sample_plan *made)
{
    sample_plan **set = plan_set(&made->key);
    sample_plan *evicted = NULL, *found = NULL;
    while (atomic_flag_test_and_set_explicit(&plans_lock, memory_order_acquire)) {}
    uint32_t oldest = 0;
    for (uint32_t w = 0; w < PLAN_WAYS && !found; w++) {
        if (set[w] && memcmp(&set[w]->key, &made->key, sizeof made->key) == 0) found = set[w];
        else if (set[oldest] && (!set[w] || set[w]->used < set[oldest]->used)) oldest = w;
    }
    if (found) {
        found->used = ++plans_used;
        atomic_fetch_add_explicit(&found->refs, 1u, memory_order_relaxed);
    } else {
        evicted = set[oldest];
        made->used = ++plans_used;
        atomic_fetch_add_explicit(&made->refs, 1u, memory_order_relaxed);
        set[oldest] = made;
    }
    atomic_flag_clear_explicit(&plans_lock, memory_order_release);
    plan_release(evicted);
    if (!found) return made;
    plan_release(made);
    return found;
}

// The plan for sampling source's clip onto target's pose (onto source's own
// for PLAN_OWN), held once for the caller. It's kept for later calls when
// both models' bytes have keys, and made for this call alone otherwise.
static sample_plan *plan_for(const uint32_t mode, const purr_list target_data, const model_seen *target,
                             const purr_list source_data, const model_seen *source, const int32_t animation)
{
    plan_key key;
    memset(&key, 0, sizeof key);
    key.animation = animation;
    key.mode = mode;
    const bool keyed = (mode == PLAN_OWN || key_of(target_data, target, &key.target)) && key_of(source_data, source, &key.source);
    sample_plan *p = keyed ? plan_find(&key) : NULL;
    if (p && p->target_size == target->view.size && p->source_size == source->view.size) return p;
    plan_release(p);
    const uint64_t mark = purr_scratch_mark();
    sample_plan made;
    memset(&made, 0, sizeof made);
    made.key = key;
    made.target_size = target->view.size;
    made.source_size = source->view.size;
    if (mode == PLAN_OWN) made.valid = plan_own(source_data, &source->view, animation, &made);
    else if (nodes_valid(&target->view) && nodes_valid(&source->view)) {
        // The same skeleton samples as purr_skinned_sample does, onto the clip's own nodes.
        const bool exact = target->view.nodes == source->view.nodes
            && memcmp(target->view.skeleton_hash, source->view.skeleton_hash, sizeof target->view.skeleton_hash) == 0;
        made.valid = exact ? plan_own(source_data, &source->view, animation, &made)
                           : plan_bound(&target->view, &source->view, animation, &made);
    }
    if (!made.valid) made.nodes = made.channels = made.folded = made.folds = 0;
    if (keyed && made.valid) plan_constants(&made, &source->view);
    p = plan_keep(&made);
    atomic_init(&p->refs, 1u);
    if (keyed && p->valid) plan_groups(p, &source->view);
    purr_scratch_reset(mark);
    return keyed ? plan_share(p) : p;
}

static bool plan_sample(const uint32_t mode, const purr_list target_data, const purr_list source_data, const int32_t animation,
                        const float seconds, purr_list *transforms, const uint32_t where)
{
    if (!transforms || animation < 0) return false;
    const bool own = mode == PLAN_OWN;
    model_seen target, source;
    if (!own && !open_model(target_data, &target)) return false;
    if (!open_model(source_data, &source)) {
        if (!own) close_model(&target);
        return false;
    }
    sample_plan *p = plan_for(mode, target_data, own ? &source : &target, source_data, &source, animation);
    const bool valid = p->valid;
    if (valid) plan_apply(p, &source.view, seconds, transforms, where);
    plan_release(p);
    close_model(&source);
    if (!own) close_model(&target);
    return valid;
}

bool purr_skinned_sample(const purr_list data, const int32_t animation, const float seconds,
                         purr_list *transforms, const uint32_t where)
{
    return plan_sample(PLAN_OWN, data, data, animation, seconds, transforms, where);
}

bool purr_skinned_sample_into(const purr_list target_data, const purr_list animation_data, const int32_t animation,
                              const float seconds, purr_list *transforms, const uint32_t where)
{
    return plan_sample(PLAN_INTO, target_data, animation_data, animation, seconds, transforms, where);
}

bool purr_skinned_pose_into(const purr_list target_data, const purr_list source_data, const purr_list source_transforms,
                            purr_list *transforms, const uint32_t where)
{
    if (!transforms) return false;
    model_seen target, source;
    if (!open_model(target_data, &target)) return false;
    if (!open_model(source_data, &source)) { close_model(&target); return false; }
    const uint64_t mark = purr_scratch_mark();
    char why[400] = "";
    bool valid = nodes_valid(&target.view) && nodes_valid(&source.view) && purr_list_count(source_transforms) == (int32_t)source.view.nodes;
    const bool exact = valid && target.view.nodes == source.view.nodes
        && memcmp(target.view.skeleton_hash, source.view.skeleton_hash, sizeof target.view.skeleton_hash) == 0;
    uint8_t *required = valid && !exact ? purr_scratch_memory(source.view.nodes) : NULL;
    if (required) memset(required, 0, source.view.nodes);
    for (uint32_t i = 0; valid && !exact && i < source.view.clips; i++) valid = require_clip(&source.view, i, required, false);
    purr_list_cache cache = {0};
    for (uint32_t i = 0; valid && i < source.view.nodes; i++) {
        const purr_bone_transform *local = purr_list_cached_at(&cache, source_transforms, (int32_t)i, sizeof *local);
        if (!local) { valid = false; break; }
        if (!exact) {
            purr_skinned_node_data n;
            validated_node(&source.view, i, &n);
            if (!same_transform(*local, local_of(&n))) {
                if (root_wrapper(&source.view, i)) { valid = false; break; }
                required[i] = 1u;
            }
        }
    }
    node_binding binding = {0};
    valid = valid && (exact || bind_nodes(&target.view, &source.view, required, &binding, why, sizeof why));
    purr_bone_transform *locals = valid && binding.folds ? purr_scratch_memory((size_t)source.view.nodes * sizeof *locals) : NULL;
    for (uint32_t i = 0; locals && valid && i < source.view.nodes; i++) {
        locals[i] = *(const purr_bone_transform *)purr_list_cached_at(&cache, source_transforms, (int32_t)i, sizeof *locals);
        if (required[i] && binding.map[i] == BIND_FOLDED && !uniform_scale(locals[i].scale)) {
            purr_skinned_node_data n;
            validated_node(&source.view, i, &n);
            snprintf(why, sizeof why, "\"%.*s\" above its bones scales unevenly, so it can't be folded into them", NODE_NAME(n));
            valid = false;
        }
    }
    if (valid) {
        // Stage the complete target before resizing: the output may alias source.
        purr_bone_transform *made = purr_scratch_memory((size_t)target.view.nodes * sizeof *made);
        for (uint32_t i = 0; i < target.view.nodes; i++) {
            purr_skinned_node_data n;
            validated_node(&target.view, i, &n);
            made[i] = local_of(&n);
        }
        for (uint32_t i = 0; i < source.view.nodes; i++) {
            if (!exact && (!required[i] || binding.map[i] < 0)) continue;
            const purr_bone_transform *local = purr_list_cached_at(&cache, source_transforms, (int32_t)i, sizeof *local);
            made[exact ? i : (uint32_t)binding.map[i]] = binding.folds ? bound_local(&binding, &target.view, i, locals, *local) : *local;
        }
        purr_list_resize(transforms, (int32_t)target.view.nodes, sizeof *made, where);
        purr_list_cache output = {0};
        for (uint32_t i = 0; i < target.view.nodes; i++) {
            purr_bone_transform *to = purr_list_cached_at_mut(&output, *transforms, (int32_t)i, sizeof *to);
            if (to) *to = made[i];
        }
    }
    else report_binding(&target.view, &source.view, -1, why);
    if (!valid || where != PURR_IN_SCRATCH) purr_scratch_reset(mark);
    close_model(&source);
    close_model(&target);
    return valid;
}

bool purr_skinned_blend(const purr_list a, const purr_list b, const float weight, purr_list *out, const uint32_t where)
{
    if (!out) return false;
    const int32_t count = purr_list_count(a);
    if (count < 0 || count != purr_list_count(b)) return false;
    const uint64_t mark = purr_scratch_mark();
    purr_bone_transform *made = purr_scratch_memory((size_t)count * sizeof *made);
    const float t = purr_saturate_f(weight);
    purr_list_cache ac = {0}, bc = {0};
    for (int32_t i = 0; i < count; i++) {
        const purr_bone_transform *left = purr_list_cached_at(&ac, a, i, sizeof *left);
        const purr_bone_transform *right = purr_list_cached_at(&bc, b, i, sizeof *right);
        if (!left || !right) { purr_scratch_reset(mark); return false; }
        made[i] = (purr_bone_transform){purr_lerp_f3(left->position, right->position, purr_f3_splat(t)),
                                       purr_slerp_q(left->rotation, right->rotation, t),
                                       purr_lerp_f3(left->scale, right->scale, purr_f3_splat(t))};
    }
    purr_list_resize(out, count, sizeof *made, where);
    purr_list_cache oc = {0};
    for (int32_t i = 0; i < count; i++) {
        purr_bone_transform *to = purr_list_cached_at_mut(&oc, *out, i, sizeof *to);
        if (to) *to = made[i];
    }
    // A scratch output's storage may have been allocated after mark.
    if (where != PURR_IN_SCRATCH) purr_scratch_reset(mark);
    return true;
}

static purr_float4x4 *global_matrices(const purr_skinned_data_view *v, const purr_list transforms, const bool verified)
{
    if ((!verified && !nodes_valid(v)) || purr_list_count(transforms) != (int32_t)v->nodes) return NULL;
    purr_float4x4 *global = purr_scratch_memory((size_t)v->nodes * sizeof *global);
    purr_list_cache cache = {0};
    for (uint32_t i = 0; i < v->nodes; i++) {
        int32_t parent;
        if (verified) parent = i ? (int32_t)validated_word(v->data + v->node_at + (size_t)i * PURR_SKINNED_NODE_SIZE) : -1;
        else {
            purr_skinned_node_data n;
            (void)purr_skinned_data_node(v, i, &n);
            parent = n.parent;
        }
        const purr_bone_transform *local = purr_list_cached_at(&cache, transforms, (int32_t)i, sizeof *local);
        if (!local) return NULL;
        const purr_float4x4 matrix = purr_trs_f4x4(local->position, local->rotation, local->scale);
        global[i] = parent < 0 ? matrix : purr_mul_f4x4(global[parent], matrix);
    }
    return global;
}

// A bone's model matrix: its ancestors' locals multiplied from the root down,
// as global_matrices does for every node (each depends only on its
// ancestors). The model's nodes are valid; false for a pose of another count.
static bool chain_model(const purr_skinned_data_view *v, const purr_list transforms, const uint32_t bone, purr_float4x4 *out)
{
    if (purr_list_count(transforms) != (int32_t)v->nodes) return false;
    uint32_t few[64], depth = 0;
    uint32_t *chain = few;
    for (uint32_t i = bone;; i = validated_word(v->data + v->node_at + (size_t)i * PURR_SKINNED_NODE_SIZE)) {
        if (depth == 64u && chain == few) {
            chain = purr_scratch_memory((size_t)v->nodes * sizeof *chain);
            memcpy(chain, few, sizeof few);
        }
        chain[depth++] = i;
        if (i == 0u) break;
    }
    purr_list_cache cache = {0};
    purr_float4x4 global = purr_identity_f4x4();
    for (uint32_t k = depth; k-- > 0;) {
        const purr_bone_transform *local = purr_list_cached_at(&cache, transforms, (int32_t)chain[k], sizeof *local);
        if (!local) return false;
        const purr_float4x4 matrix = purr_trs_f4x4(local->position, local->rotation, local->scale);
        global = k == depth - 1u ? matrix : purr_mul_f4x4(global, matrix);
    }
    *out = global;
    return true;
}

purr_float4x4 purr_skinned_model(const purr_list data, const purr_list transforms, const int32_t bone)
{
    purr_float4x4 out = purr_identity_f4x4();
    if (bone < 0) return out;
    model_facts *f = known_model(data);
    const uint64_t mark = purr_scratch_mark();
    if (f && f->key.kind == KEY_PACK) {
        // Known bytes in the pack: no need to open them again.
        if (!f->valid) {
            model_seen m;
            if (!open_model(data, &m)) return out;
            f->valid = nodes_valid(&m.view) ? 1 : -1;
            close_model(&m);
        }
        const purr_skinned_data_view v = {.data = purr_pack_span(purr_handle_offset(data.at) + sizeof(purr_block), f->size),
                                          .size = f->size, .nodes = f->nodes, .node_at = f->node_at};
        purr_float4x4 global;
        if (v.data && (uint32_t)bone < v.nodes && f->valid > 0 && chain_model(&v, transforms, (uint32_t)bone, &global)) out = global;
        purr_scratch_reset(mark);
        return out;
    }
    model_seen m;
    if (!open_model(data, &m)) return out;
    if ((uint32_t)bone < m.view.nodes) {
        if (f && !f->valid) f->valid = nodes_valid(&m.view) ? 1 : -1;
        purr_float4x4 global;
        if ((f ? f->valid > 0 : nodes_valid(&m.view)) && chain_model(&m.view, transforms, (uint32_t)bone, &global)) out = global;
    }
    purr_scratch_reset(mark);
    close_model(&m);
    return out;
}

purr_list purr_skinned_models(const purr_list data, const purr_list transforms, const uint32_t where)
{
    purr_list out = {0};
    model_facts *f = known_model(data);
    const int32_t count = purr_list_count(transforms);
    if (count <= 0) return out;
    // Made before the scratch mark, so a list in the scratch area outlives the reset below
    purr_list_resize(&out, count, sizeof(purr_float4x4), where);
    if (purr_list_count(out) != count) return (purr_list){0};
    const uint64_t mark = purr_scratch_mark();
    const purr_float4x4 *global = NULL;
    model_seen m;
    bool opened = false;
    if (f && f->key.kind == KEY_PACK) {
        // Known bytes in the pack: no need to open them again (as purr_skinned_model).
        if (!f->valid) {
            if (open_model(data, &m)) {
                f->valid = nodes_valid(&m.view) ? 1 : -1;
                close_model(&m);
            }
        }
        const purr_skinned_data_view v = {.data = purr_pack_span(purr_handle_offset(data.at) + sizeof(purr_block), f->size),
                                          .size = f->size, .nodes = f->nodes, .node_at = f->node_at};
        if (v.data && f->valid > 0) global = global_matrices(&v, transforms, true);
    } else if (open_model(data, &m)) {
        opened = true;
        if (f && !f->valid) f->valid = nodes_valid(&m.view) ? 1 : -1;
        global = global_matrices(&m.view, transforms, f ? f->valid > 0 : false);
    }
    const bool made = global != NULL;
    if (made) memcpy(purr_list_at_mut(out, 0, sizeof(purr_float4x4)), global, (size_t)count * sizeof(purr_float4x4));
    purr_scratch_reset(mark);
    if (opened) close_model(&m);
    return made ? out : (purr_list){0};
}

static purr_list palette_of(const purr_skinned_data_view *v, const purr_list transforms)
{
    const purr_float4x4 *global = global_matrices(v, transforms, false);
    if (!global) return (purr_list){0};
    purr_list out = {0};
    purr_list_resize(&out, (int32_t)v->palettes, sizeof(purr_float4x4), PURR_IN_SCRATCH);
    if (purr_list_count(out) != (int32_t)v->palettes) return (purr_list){0};
    purr_float4x4 *matrices = purr_list_at_mut(out, 0, sizeof *matrices);
    for (uint32_t i = 0; i < v->palettes; i++) {
        purr_skinned_palette_data p;
        if (!purr_skinned_data_palette(v, i, &p)) return (purr_list){0};
        purr_float4x4 inverse_bind;
        memcpy(&inverse_bind, p.inverse_bind, sizeof inverse_bind);
        purr_float4x4 *to = matrices ? &matrices[i] : NULL;
        if (to) *to = purr_mul_f4x4(global[p.node], inverse_bind);
    }
    return out;
}

purr_list purr_skinned_palette(const purr_list data, const purr_list transforms)
{
    model_seen m;
    if (!open_model(data, &m)) return (purr_list){0};
    const purr_list out = palette_of(&m.view, transforms);
    close_model(&m);
    return out;
}
