// Shared zero-copy view-packet reader, schema parser, frame row-diff iterator,
// and command payload encoder (purr/embed_view.h).

#include "purr/embed_view.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/json.h"
#include "purr/packet_pairs.h"
#include "purr/text.h"

// ---------------------------------------------------------------------------
// Small utilities

static void set_error(char *buf, const size_t cap, const char *fmt, ...) __attribute__((format(printf, 3, 4)));

static void set_error(char *buf, const size_t cap, const char *fmt, ...)
{
    if (!buf || cap == 0) return;
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, cap, fmt, args);
    va_end(args);
}

static inline uint32_t load_u32(const uint8_t *p)
{
    uint32_t v;
    memcpy(&v, p, sizeof v);
    return v;
}

static inline uint64_t load_u64(const uint8_t *p)
{
    uint64_t v;
    memcpy(&v, p, sizeof v);
    return v;
}

static inline float load_f32(const uint8_t *p)
{
    float v;
    memcpy(&v, p, sizeof v);
    return v;
}

static inline void store_u32(uint8_t *p, const uint32_t v)
{
    memcpy(p, &v, sizeof v);
}

static inline uint64_t align8_u64(const uint64_t n)
{
    return (n + 7ull) & ~7ull;
}

static inline uint32_t align8_u32(const uint32_t n)
{
    return (n + 7u) & ~7u;
}

static uint64_t fnv1a_str(const char *s)
{
    uint64_t h = UINT64_C(14695981039346656037);
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        h ^= (uint64_t)*p;
        h *= UINT64_C(1099511628211);
    }
    return h ? h : 1u;
}

static uint64_t hash_entity_key(const uint64_t birth, const uint64_t lineage, const bool is_local)
{
    uint64_t h = birth * UINT64_C(0x9E3779B97F4A7C15) ^ lineage * UINT64_C(0xBF58476D1CE4E5B9);
    if (is_local) h ^= UINT64_C(0x94D049BB133111EB);
    h ^= h >> 30;
    h *= UINT64_C(0xBF58476D1CE4E5B9);
    h ^= h >> 27;
    h *= UINT64_C(0x94D049BB133111EB);
    h ^= h >> 31;
    return h;
}

static uint32_t next_pow2_u32(uint32_t n)
{
    if (n < 16u) return 16u;
    n--;
    n |= n >> 1;
    n |= n >> 2;
    n |= n >> 4;
    n |= n >> 8;
    n |= n >> 16;
    return n + 1u;
}

static int hex_nibble(const char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool parse_hex_u64(const char *s, const size_t len, uint64_t *out)
{
    if (len == 0 || len > 16) return false;
    uint64_t v = 0;
    for (size_t i = 0; i < len; i++) {
        const int d = hex_nibble(s[i]);
        if (d < 0) return false;
        v = (v << 4) | (uint64_t)d;
    }
    *out = v;
    return true;
}

// ---------------------------------------------------------------------------
// Chunked arena for schema strings, descriptors, and default bytes

typedef struct arena_slab {
    struct arena_slab *next;
    size_t used;
    size_t cap;
    uint8_t data[];
} arena_slab;

typedef struct arena {
    arena_slab *head;
} arena;

static void arena_free(arena *a)
{
    arena_slab *s = a->head;
    while (s) {
        arena_slab *next = s->next;
        free(s);
        s = next;
    }
    a->head = NULL;
}

static void *arena_alloc(arena *a, const size_t size, const size_t align)
{
    const size_t mask = align > 1u ? align - 1u : 0u;
    const size_t need = size ? size : 1u;
    if (a->head) {
        const size_t aligned = (a->head->used + mask) & ~mask;
        if (aligned <= a->head->cap && need <= a->head->cap - aligned) {
            void *p = a->head->data + aligned;
            a->head->used = aligned + need;
            memset(p, 0, need);
            return p;
        }
    }
    size_t cap = 8192u;
    if (need + align > cap) cap = need + align;
    arena_slab *slab = (arena_slab *)malloc(sizeof(arena_slab) + cap);
    if (!slab) return NULL;
    slab->next = a->head;
    slab->used = 0;
    slab->cap = cap;
    a->head = slab;
    const size_t aligned = (slab->used + mask) & ~mask;
    void *p = slab->data + aligned;
    slab->used = aligned + need;
    memset(p, 0, need);
    return p;
}

static char *arena_strdup_n(arena *a, const char *s, const size_t len)
{
    char *copy = (char *)arena_alloc(a, len + 1u, 1u);
    if (!copy) return NULL;
    if (len > 0 && s) memcpy(copy, s, len);
    copy[len] = '\0';
    return copy;
}

// ---------------------------------------------------------------------------
// Schema string -> uint32 hash table (open addressing, power-of-two size)

typedef struct str_slot {
    const char *key;
    uint32_t value;
} str_slot;

typedef struct str_map {
    str_slot *slots;
    uint32_t mask; // 0 if empty (slots == NULL)
} str_map;

static bool str_map_init(str_map *m, arena *a, const uint32_t expected)
{
    m->slots = NULL;
    m->mask = 0;
    if (expected == 0) return true;
    const uint64_t want = (uint64_t)expected * 2u + 1u;
    if (want > (1ull << 30)) return false;
    const uint32_t cap = next_pow2_u32((uint32_t)want);
    m->slots = (str_slot *)arena_alloc(a, (size_t)cap * sizeof(str_slot), _Alignof(str_slot));
    if (!m->slots) return false;
    m->mask = cap - 1u;
    return true;
}

static void str_map_put(str_map *m, const char *key, const uint32_t value, const bool overwrite)
{
    if (!m->slots || !key) return;
    uint32_t at = (uint32_t)fnv1a_str(key) & m->mask;
    for (;;) {
        if (!m->slots[at].key) {
            m->slots[at].key = key;
            m->slots[at].value = value;
            return;
        }
        if (strcmp(m->slots[at].key, key) == 0) {
            if (overwrite) m->slots[at].value = value;
            return;
        }
        at = (at + 1u) & m->mask;
    }
}

static bool str_map_find(const str_map *m, const char *key, uint32_t *out)
{
    if (!m->slots || !key) return false;
    uint32_t at = (uint32_t)fnv1a_str(key) & m->mask;
    for (;;) {
        if (!m->slots[at].key) return false;
        if (strcmp(m->slots[at].key, key) == 0) {
            *out = m->slots[at].value;
            return true;
        }
        at = (at + 1u) & m->mask;
    }
}

// ---------------------------------------------------------------------------
// Schema parsing (reusing purr_json from engine/include/purr/json.h)

typedef struct schema_internal {
    arena mem;
    str_map types_by_name;
    str_map commands_by_name;
    str_map events_by_name;
    str_map workers_by_name;
    str_map enums_by_name;
    str_map prefabs_by_name;
    str_map scenes_by_name;
} schema_internal;

// Dynamic temporary vector used only during schema parsing (freed on return).
typedef struct tmp_vec {
    uint8_t *data;
    uint32_t count;
    uint32_t cap;
} tmp_vec;

static bool tmp_vec_push(tmp_vec *v, const void *elem, const size_t elem_size)
{
    if (v->count == v->cap) {
        const uint32_t next = v->cap ? v->cap * 2u : 16u;
        if (next < v->cap || (uint64_t)next * elem_size > (size_t)SIZE_MAX / 2u) return false;
        uint8_t *grown = (uint8_t *)realloc(v->data, (size_t)next * elem_size);
        if (!grown) return false;
        v->data = grown;
        v->cap = next;
    }
    memcpy(v->data + (size_t)v->count * elem_size, elem, elem_size);
    v->count++;
    return true;
}

static void tmp_vec_free(tmp_vec *v)
{
    free(v->data);
    v->data = NULL;
    v->count = v->cap = 0;
}

static bool json_read_arena_str(purr_json *j, arena *a, const char **out)
{
    purr_text t = {0};
    if (!purr_json_text(j, &t)) return false;
    const purr_str s = purr_text_view(t);
    char *copy = arena_strdup_n(a, s.ptr, (size_t)s.bytes);
    if (!copy) return false;
    *out = copy;
    return true;
}

static bool parse_type_kind(const char *s, purr_view_type_kind *out)
{
    if (strcmp(s, "struct") == 0) *out = PURR_VIEW_TYPE_STRUCT;
    else if (strcmp(s, "component") == 0) *out = PURR_VIEW_TYPE_COMPONENT;
    else if (strcmp(s, "singleton") == 0) *out = PURR_VIEW_TYPE_SINGLETON;
    else if (strcmp(s, "local") == 0) *out = PURR_VIEW_TYPE_LOCAL;
    else if (strcmp(s, "placement") == 0) *out = PURR_VIEW_TYPE_PLACEMENT;
    else if (strcmp(s, "command") == 0) *out = PURR_VIEW_TYPE_COMMAND;
    else if (strcmp(s, "event") == 0) *out = PURR_VIEW_TYPE_EVENT;
    else if (strcmp(s, "work") == 0) *out = PURR_VIEW_TYPE_WORK;
    else return false;
    return true;
}

static bool parse_field_kind(const char *s, purr_view_field_kind *out)
{
    if (strcmp(s, "plain") == 0) *out = PURR_VIEW_FIELD_PLAIN;
    else if (strcmp(s, "int") == 0) *out = PURR_VIEW_FIELD_INT;
    else if (strcmp(s, "float") == 0) *out = PURR_VIEW_FIELD_FLOAT;
    else if (strcmp(s, "long") == 0) *out = PURR_VIEW_FIELD_LONG;
    else if (strcmp(s, "double") == 0) *out = PURR_VIEW_FIELD_DOUBLE;
    else if (strcmp(s, "byte") == 0) *out = PURR_VIEW_FIELD_BYTE;
    else if (strcmp(s, "bool") == 0) *out = PURR_VIEW_FIELD_BOOL;
    else if (strcmp(s, "enum") == 0) *out = PURR_VIEW_FIELD_ENUM;
    else if (strcmp(s, "struct") == 0) *out = PURR_VIEW_FIELD_STRUCT;
    else if (strcmp(s, "text") == 0) *out = PURR_VIEW_FIELD_TEXT;
    else if (strcmp(s, "list") == 0) *out = PURR_VIEW_FIELD_LIST;
    else if (strcmp(s, "map") == 0) *out = PURR_VIEW_FIELD_MAP;
    else if (strcmp(s, "grid") == 0) *out = PURR_VIEW_FIELD_GRID;
    else if (strcmp(s, "entity") == 0) *out = PURR_VIEW_FIELD_ENTITY;
    else return false;
    return true;
}

static bool parse_field_obj(purr_json *j, arena *a, purr_view_field *out, char *err, const size_t err_cap)
{
    static const char *const keys[] = {"name", "type", "kind", "dim", "ref", "offset", "size", "element", "shape", "accumulate"};
    if (!purr_json_object(j)) {
        set_error(err, err_cap, "schema field is not an object");
        return false;
    }
    *out = (purr_view_field){.name = "", .type_name = "", .kind = PURR_VIEW_FIELD_PLAIN, .dim = 1u, .ref = -1};
    int32_t k;
    while ((k = purr_json_field(j, keys, (int32_t)(sizeof keys / sizeof keys[0]))) != PURR_JSON_DONE) {
        int64_t iv = 0;
        switch (k) {
        case 0:
            if (!json_read_arena_str(j, a, &out->name)) return false;
            break;
        case 1:
            if (!json_read_arena_str(j, a, &out->type_name)) return false;
            break;
        case 2: {
            purr_text t = {0};
            if (!purr_json_text(j, &t)) return false;
            const purr_str s = purr_text_view(t);
            if (!parse_field_kind(s.ptr, &out->kind)) {
                set_error(err, err_cap, "unknown schema field kind \"%.*s\"", (int)s.bytes, s.ptr);
                return false;
            }
            break;
        }
        case 3:
            if (!purr_json_int(j, 0, UINT32_MAX, &iv)) return false;
            out->dim = (uint32_t)iv;
            break;
        case 4:
            if (!purr_json_int(j, INT32_MIN, INT32_MAX, &iv)) return false;
            out->ref = (int32_t)iv;
            break;
        case 5:
            if (!purr_json_int(j, 0, UINT32_MAX, &iv)) return false;
            out->offset = (uint32_t)iv;
            break;
        case 6:
            if (!purr_json_int(j, 0, UINT32_MAX, &iv)) return false;
            out->size = (uint32_t)iv;
            break;
        case 7:
            if (!purr_json_int(j, 0, UINT32_MAX, &iv)) return false;
            out->element_size = (uint32_t)iv;
            break;
        case 8: // Its place and one, until link_shapes has them all
            if (!purr_json_int(j, -1, INT32_MAX - 1, &iv)) return false;
            out->shape = (const purr_view_shape *)(uintptr_t)(iv + 1);
            break;
        case 9:
            if (!purr_json_bool(j, &out->accumulate)) return false;
            break;
        default:
            if (!purr_json_skip(j)) return false;
            break;
        }
    }
    return !j->failed;
}

typedef struct parsed_type_meta {
    bool has_per_entity;
    bool per_entity;
} parsed_type_meta;

static bool parse_type_obj(purr_json *j, arena *a, const uint32_t id, purr_view_type *out, parsed_type_meta *meta,
                           char *err, const size_t err_cap)
{
    static const char *const keys[] = {"name", "kind", "size", "local", "of", "scene", "perEntity", "defaults", "fields"};
    if (!purr_json_object(j)) {
        set_error(err, err_cap, "schema type %u is not an object", (unsigned)id);
        return false;
    }
    *out = (purr_view_type){
        .id = id,
        .name = "",
        .kind = PURR_VIEW_TYPE_STRUCT,
        .local_type = -1,
        .of_type = -1,
        .owner_type = -1,
    };
    *meta = (parsed_type_meta){0};
    purr_text defaults_hex = {0};
    bool has_defaults = false;
    tmp_vec fields = {0};

    int32_t k;
    while ((k = purr_json_field(j, keys, (int32_t)(sizeof keys / sizeof keys[0]))) != PURR_JSON_DONE) {
        int64_t iv = 0;
        bool bv = false;
        switch (k) {
        case 0:
            if (!json_read_arena_str(j, a, &out->name)) goto fail;
            break;
        case 1: {
            purr_text t = {0};
            if (!purr_json_text(j, &t)) goto fail;
            const purr_str s = purr_text_view(t);
            if (!parse_type_kind(s.ptr, &out->kind)) {
                set_error(err, err_cap, "unknown schema type kind \"%.*s\"", (int)s.bytes, s.ptr);
                goto fail;
            }
            break;
        }
        case 2:
            if (!purr_json_int(j, 0, UINT32_MAX, &iv)) goto fail;
            out->size = (uint32_t)iv;
            break;
        case 3:
            if (!purr_json_int(j, -1, INT32_MAX, &iv)) goto fail;
            out->local_type = (int32_t)iv;
            break;
        case 4:
            if (!purr_json_int(j, -1, INT32_MAX, &iv)) goto fail;
            out->of_type = (int32_t)iv;
            break;
        case 5:
            if (!purr_json_bool(j, &bv)) goto fail;
            out->is_scene = bv;
            break;
        case 6:
            if (!purr_json_bool(j, &bv)) goto fail;
            meta->has_per_entity = true;
            meta->per_entity = bv;
            break;
        case 7:
            if (!purr_json_text(j, &defaults_hex)) goto fail;
            has_defaults = true;
            break;
        case 8:
            if (!purr_json_array(j)) goto fail;
            while (purr_json_item(j, (uint32_t)sizeof(purr_view_field))) {
                purr_view_field f;
                if (!parse_field_obj(j, a, &f, err, err_cap)) goto fail;
                if (!tmp_vec_push(&fields, &f, sizeof f)) goto fail;
            }
            if (j->failed) goto fail;
            break;
        default:
            if (!purr_json_skip(j)) goto fail;
            break;
        }
    }
    if (j->failed) goto fail;

    if (has_defaults) {
        const purr_str hex = purr_text_view(defaults_hex);
        if ((hex.bytes & 1) != 0 || (uint32_t)(hex.bytes / 2) != out->size) {
            set_error(err, err_cap, "type \"%s\" defaults hex length %d does not match size %u", out->name, (int)hex.bytes,
                      (unsigned)out->size);
            goto fail;
        }
        if (out->size > 0) {
            uint8_t *buf = (uint8_t *)arena_alloc(a, out->size, 8u);
            if (!buf) goto fail;
            for (uint32_t i = 0; i < out->size; i++) {
                const int hi = hex_nibble(hex.ptr[i * 2u]);
                const int lo = hex_nibble(hex.ptr[i * 2u + 1u]);
                if (hi < 0 || lo < 0) {
                    set_error(err, err_cap, "type \"%s\" defaults contains non-hex characters", out->name);
                    goto fail;
                }
                buf[i] = (uint8_t)((hi << 4) | lo);
            }
            out->defaults = buf;
            out->defaults_size = out->size;
        }
    }

    if (fields.count > 0) {
        purr_view_field *arr = (purr_view_field *)arena_alloc(a, (size_t)fields.count * sizeof *arr, _Alignof(purr_view_field));
        if (!arr) goto fail;
        memcpy(arr, fields.data, (size_t)fields.count * sizeof *arr);
        for (uint32_t i = 0; i < fields.count; i++) {
            if ((uint64_t)arr[i].offset + (uint64_t)arr[i].size > (uint64_t)out->size) {
                set_error(err, err_cap, "field \"%s.%s\" (%u+%u) exceeds type size %u", out->name, arr[i].name,
                          (unsigned)arr[i].offset, (unsigned)arr[i].size, (unsigned)out->size);
                goto fail;
            }
        }
        out->fields = arr;
        out->field_count = fields.count;
    }

    tmp_vec_free(&fields);
    return true;

fail:
    tmp_vec_free(&fields);
    return false;
}

static bool parse_enum_obj(purr_json *j, arena *a, const uint32_t id, purr_view_enum *out, char *err, const size_t err_cap)
{
    static const char *const keys[] = {"name", "members", "values", "size"};
    if (!purr_json_object(j)) {
        set_error(err, err_cap, "schema enum %u is not an object", (unsigned)id);
        return false;
    }
    *out = (purr_view_enum){.id = id, .name = "", .size = 4u};
    tmp_vec names = {0};
    tmp_vec values = {0};

    int32_t k;
    while ((k = purr_json_field(j, keys, (int32_t)(sizeof keys / sizeof keys[0]))) != PURR_JSON_DONE) {
        switch (k) {
        case 0:
            if (!json_read_arena_str(j, a, &out->name)) goto fail;
            break;
        case 1:
            if (!purr_json_array(j)) goto fail;
            while (purr_json_item(j, (uint32_t)sizeof(const char *))) {
                const char *name = NULL;
                if (!json_read_arena_str(j, a, &name)) goto fail;
                if (!tmp_vec_push(&names, &name, sizeof name)) goto fail;
            }
            if (j->failed) goto fail;
            break;
        case 2:
            if (!purr_json_array(j)) goto fail;
            while (purr_json_item(j, (uint32_t)sizeof(int32_t))) {
                int64_t iv = 0;
                if (!purr_json_int(j, INT32_MIN, INT32_MAX, &iv)) goto fail;
                const int32_t v = (int32_t)iv;
                if (!tmp_vec_push(&values, &v, sizeof v)) goto fail;
            }
            if (j->failed) goto fail;
            break;
        case 3: {
            int64_t iv = 0;
            if (!purr_json_int(j, 1, 4, &iv)) goto fail;
            out->size = (uint32_t)iv;
            break;
        }
        default:
            if (!purr_json_skip(j)) goto fail;
            break;
        }
    }
    if (j->failed) goto fail;
    if (names.count != values.count) {
        set_error(err, err_cap, "enum \"%s\" members (%u) and values (%u) count mismatch", out->name, (unsigned)names.count,
                  (unsigned)values.count);
        goto fail;
    }
    if (names.count > 0) {
        purr_view_enum_member *members =
            (purr_view_enum_member *)arena_alloc(a, (size_t)names.count * sizeof *members, _Alignof(purr_view_enum_member));
        if (!members) goto fail;
        const char *const *n_arr = (const char *const *)(const void *)names.data;
        const int32_t *v_arr = (const int32_t *)(const void *)values.data;
        for (uint32_t i = 0; i < names.count; i++) {
            members[i].name = n_arr[i];
            members[i].value = v_arr[i];
        }
        out->members = members;
        out->member_count = names.count;
    }
    tmp_vec_free(&names);
    tmp_vec_free(&values);
    return true;

fail:
    tmp_vec_free(&names);
    tmp_vec_free(&values);
    return false;
}

static bool parse_named_array(purr_json *j, arena *a, tmp_vec *out)
{
    static const char *const keys[] = {"name", "type", "devTarget", "owned"};
    if (!purr_json_array(j)) return false;
    while (purr_json_item(j, (uint32_t)sizeof(purr_view_named))) {
        if (!purr_json_object(j)) return false;
        purr_view_named entry = {.name = "", .type_id = UINT32_MAX};
        int32_t k;
        while ((k = purr_json_field(j, keys, 4)) != PURR_JSON_DONE) {
            if (k == 0) {
                if (!json_read_arena_str(j, a, &entry.name)) return false;
            } else if (k == 1) {
                int64_t iv = 0;
                if (!purr_json_int(j, 0, UINT32_MAX, &iv)) return false;
                entry.type_id = (uint32_t)iv;
            } else if (k == 2) {
                int64_t iv;
                if (!purr_json_int(j, -2, INT32_MAX, &iv)) return false;
                entry.dev = true;
                entry.target = (int32_t)iv;
            } else if (k == 3) {
                if (!purr_json_bool(j, &entry.owned)) return false;
            } else {
                if (!purr_json_skip(j)) return false;
            }
        }
        if (j->failed || entry.type_id == UINT32_MAX) return false;
        if (!tmp_vec_push(out, &entry, sizeof entry)) return false;
    }
    return !j->failed;
}

// The schema's "workers": each its name and the types of its inputs and its result, -1 for none
static bool parse_worker_array(purr_json *j, arena *a, tmp_vec *out)
{
    static const char *const keys[] = {"name", "inputs", "result"};
    if (!purr_json_array(j)) return false;
    while (purr_json_item(j, (uint32_t)sizeof(purr_view_worker))) {
        if (!purr_json_object(j)) return false;
        purr_view_worker entry = {.name = "", .inputs = -1, .result = -1};
        int32_t k;
        while ((k = purr_json_field(j, keys, 3)) != PURR_JSON_DONE) {
            if (k == 0) {
                if (!json_read_arena_str(j, a, &entry.name)) return false;
            } else if (k == 1 || k == 2) {
                int64_t iv = 0;
                if (!purr_json_int(j, -1, INT32_MAX, &iv)) return false;
                if (k == 1) entry.inputs = (int32_t)iv;
                else entry.result = (int32_t)iv;
            } else {
                if (!purr_json_skip(j)) return false;
            }
        }
        if (j->failed) return false;
        if (!tmp_vec_push(out, &entry, sizeof entry)) return false;
    }
    return !j->failed;
}

static bool parse_u32_array(purr_json *j, tmp_vec *out)
{
    if (!purr_json_array(j)) return false;
    while (purr_json_item(j, (uint32_t)sizeof(uint32_t))) {
        int64_t iv = 0;
        if (!purr_json_int(j, 0, UINT32_MAX, &iv)) return false;
        const uint32_t v = (uint32_t)iv;
        if (!tmp_vec_push(out, &v, sizeof v)) return false;
    }
    return !j->failed;
}

static bool parse_str_array(purr_json *j, arena *a, tmp_vec *out)
{
    if (!purr_json_array(j)) return false;
    while (purr_json_item(j, (uint32_t)sizeof(const char *))) {
        const char *s = NULL;
        if (!json_read_arena_str(j, a, &s)) return false;
        if (!tmp_vec_push(out, &s, sizeof s)) return false;
    }
    return !j->failed;
}

typedef struct shape_word {
    const char *word;
    purr_shape_kind kind;
} shape_word;

static bool parse_shape_kind(const char *s, purr_shape_kind *out)
{
    static const shape_word words[] = {
        {"other", PURR_SHAPE_OTHER}, {"bool", PURR_SHAPE_BOOL}, {"byte", PURR_SHAPE_BYTE}, {"char", PURR_SHAPE_CHAR},
        {"int", PURR_SHAPE_INT}, {"long", PURR_SHAPE_LONG}, {"float", PURR_SHAPE_FLOAT}, {"double", PURR_SHAPE_DOUBLE},
        {"quaternion", PURR_SHAPE_QUATERNION}, {"color", PURR_SHAPE_COLOR}, {"rect", PURR_SHAPE_RECT}, {"matrix", PURR_SHAPE_MATRIX},
        {"doubleMatrix", PURR_SHAPE_DOUBLE_MATRIX}, {"enum", PURR_SHAPE_ENUM}, {"prefab", PURR_SHAPE_PREFAB},
        {"struct", PURR_SHAPE_STRUCT}, {"optional", PURR_SHAPE_OPTIONAL}, {"text", PURR_SHAPE_TEXT}, {"list", PURR_SHAPE_LIST},
        {"map", PURR_SHAPE_MAP}, {"set", PURR_SHAPE_SET}, {"grid", PURR_SHAPE_GRID}, {"array", PURR_SHAPE_ARRAY},
        {"entity", PURR_SHAPE_ENTITY}, {"localEntity", PURR_SHAPE_LOCAL_ENTITY}, {"player", PURR_SHAPE_PLAYER}, {"object", PURR_SHAPE_OBJECT},
    };
    for (size_t i = 0; i < sizeof words / sizeof *words; i++) {
        if (strcmp(s, words[i].word) != 0) continue;
        *out = words[i].kind;
        return true;
    }
    return false;
}

typedef struct parsed_shape {
    purr_view_shape shape;
    int32_t item, value; // Places among the shapes, -1 for none
} parsed_shape;

static bool parse_shape_obj(purr_json *j, arena *a, parsed_shape *out, char *err, const size_t err_cap)
{
    static const char *const keys[] = {"type", "kind", "dim", "size", "count", "ref", "item", "value"};
    if (!purr_json_object(j)) {
        set_error(err, err_cap, "schema shape is not an object");
        return false;
    }
    *out = (parsed_shape){.shape = {.type_name = "", .ref = -1}, .item = -1, .value = -1};
    int32_t k;
    while ((k = purr_json_field(j, keys, (int32_t)(sizeof keys / sizeof keys[0]))) != PURR_JSON_DONE) {
        int64_t iv = 0;
        if (k == 0) {
            if (!json_read_arena_str(j, a, &out->shape.type_name)) return false;
        } else if (k == 1) {
            purr_text t = {0};
            if (!purr_json_text(j, &t)) return false;
            const purr_str s = purr_text_view(t);
            if (!parse_shape_kind(s.ptr, &out->shape.kind)) {
                set_error(err, err_cap, "unknown schema shape kind \"%.*s\"", (int)s.bytes, s.ptr);
                return false;
            }
        } else if (k >= 2 && k <= 7) {
            if (!purr_json_int(j, k < 5 ? 0 : -1, k < 5 ? UINT32_MAX : INT32_MAX, &iv)) return false;
            if (k == 2) out->shape.dim = (uint32_t)iv;
            else if (k == 3) out->shape.size = (uint32_t)iv;
            else if (k == 4) out->shape.count = (uint32_t)iv;
            else if (k == 5) out->shape.ref = (int32_t)iv;
            else if (k == 6) out->item = (int32_t)iv;
            else out->value = (int32_t)iv;
        } else if (!purr_json_skip(j)) {
            return false;
        }
    }
    return !j->failed;
}

// The bytes one value of a kind takes, where the kind says: 0 for one that doesn't
static uint32_t shape_size(const purr_view_shape *s)
{
    switch (s->kind) {
    case PURR_SHAPE_BOOL: case PURR_SHAPE_BYTE: return 1u;
    case PURR_SHAPE_CHAR: case PURR_SHAPE_PLAYER: return 4u;
    case PURR_SHAPE_LONG: case PURR_SHAPE_OBJECT: return 8u;
    case PURR_SHAPE_INT: case PURR_SHAPE_FLOAT: return 4u * s->dim;
    case PURR_SHAPE_DOUBLE: return 8u * s->dim;
    case PURR_SHAPE_MATRIX: return 4u * s->dim * s->dim;
    case PURR_SHAPE_DOUBLE_MATRIX: return 8u * s->dim * s->dim;
    case PURR_SHAPE_QUATERNION: case PURR_SHAPE_COLOR: case PURR_SHAPE_RECT: case PURR_SHAPE_ENTITY: case PURR_SHAPE_LOCAL_ENTITY: return 16u;
    case PURR_SHAPE_TEXT: case PURR_SHAPE_LIST: case PURR_SHAPE_GRID: return 8u;
    case PURR_SHAPE_MAP: case PURR_SHAPE_SET: return 32u;
    default: return 0u;
    }
}

// What a shape names is there, before it, and as big as it says: what reads a value by its shape checks none of it again
static bool link_shape(const purr_view_schema *s, purr_view_shape *all, const uint32_t at, const parsed_shape *from)
{
    purr_view_shape *shape = &all[at];
    *shape = from->shape;
    if ((from->item >= 0 && (uint32_t)from->item >= at) || (from->value >= 0 && (uint32_t)from->value >= at)) return false;
    shape->item = from->item >= 0 ? &all[from->item] : NULL;
    shape->value = from->value >= 0 ? &all[from->value] : NULL;
    if (shape->dim > 4u || shape->size == 0u) return false;
    const uint32_t takes = shape_size(shape);
    const bool numbers = shape->kind == PURR_SHAPE_INT || shape->kind == PURR_SHAPE_FLOAT || shape->kind == PURR_SHAPE_DOUBLE
                         || shape->kind == PURR_SHAPE_MATRIX || shape->kind == PURR_SHAPE_DOUBLE_MATRIX;
    if ((numbers && !shape->dim) || (takes && takes != shape->size)) return false;
    switch (shape->kind) {
    case PURR_SHAPE_ENUM:
    case PURR_SHAPE_PREFAB:
        return (shape->size == 1u || shape->size == 2u || shape->size == 4u) && (shape->ref < 0 || (uint32_t)shape->ref < s->enum_count);
    case PURR_SHAPE_OPTIONAL:
        if (!shape->item) return false;
        // Fall through
    case PURR_SHAPE_STRUCT: return shape->ref >= 0 && (uint32_t)shape->ref < s->type_count && s->types[shape->ref].size == shape->size;
    case PURR_SHAPE_LIST:
    case PURR_SHAPE_SET:
    case PURR_SHAPE_GRID: return shape->item != NULL;
    case PURR_SHAPE_MAP: return shape->item && shape->value;
    case PURR_SHAPE_ARRAY: return shape->item && (uint64_t)shape->item->size * shape->count == shape->size;
    default: return true;
    }
}

static bool shape_handles(const purr_view_schema *s, const purr_view_shape *shape, const uint32_t depth)
{
    switch (shape->kind) {
    case PURR_SHAPE_TEXT:
    case PURR_SHAPE_LIST:
    case PURR_SHAPE_MAP:
    case PURR_SHAPE_SET:
    case PURR_SHAPE_GRID: return true;
    case PURR_SHAPE_ARRAY: return depth < 32u && shape_handles(s, shape->item, depth + 1u);
    case PURR_SHAPE_STRUCT:
    case PURR_SHAPE_OPTIONAL: break;
    default: return false;
    }
    const purr_view_type *t = &s->types[shape->ref];
    for (uint32_t i = 0; depth < 32u && i < t->field_count; i++) {
        if (shape_handles(s, t->fields[i].shape, depth + 1u)) return true;
    }
    return false;
}

// The shapes, each field's, and which of them have handles. `fields` has every type's, whose shapes are places yet
static bool link_shapes(purr_view_schema *s, arena *a, const tmp_vec *parsed, char *error, const size_t error_size)
{
    purr_view_shape *all = parsed->count ? (purr_view_shape *)arena_alloc(a, (size_t)parsed->count * sizeof *all, _Alignof(purr_view_shape)) : NULL;
    if (parsed->count && !all) {
        set_error(error, error_size, "out of memory reading the schema's types");
        return false;
    }
    for (uint32_t i = 0; i < parsed->count; i++) {
        const parsed_shape *from = (const parsed_shape *)(const void *)parsed->data + i;
        if (link_shape(s, all, i, from)) continue;
        set_error(error, error_size, "shape %u (\"%s\") isn't one a value can have", (unsigned)i, from->shape.type_name);
        return false;
    }
    s->shapes = all;
    s->shape_count = parsed->count;
    purr_view_type *types = (purr_view_type *)(uintptr_t)s->types; // The arena's, made just now
    for (uint32_t i = 0; i < s->type_count; i++) {
        purr_view_field *fields = (purr_view_field *)(uintptr_t)types[i].fields;
        for (uint32_t k = 0; k < types[i].field_count; k++) {
            const uint32_t place = (uint32_t)(uintptr_t)fields[k].shape;
            fields[k].shape = place && place <= parsed->count ? &all[place - 1u] : NULL;
            if (fields[k].shape && fields[k].shape->size == fields[k].size) continue;
            set_error(error, error_size, "field \"%s\" of \"%s\" has no shape of its size", fields[k].name, types[i].name);
            return false;
        }
    }
    for (uint32_t i = 0; i < parsed->count; i++) {
        all[i].handles = shape_handles(s, &all[i], 0u);
        const bool entry = all[i].kind == PURR_SHAPE_TEXT || all[i].kind == PURR_SHAPE_LIST || all[i].kind == PURR_SHAPE_MAP
                           || all[i].kind == PURR_SHAPE_SET || all[i].kind == PURR_SHAPE_GRID;
        all[i].nests = entry && ((all[i].item && all[i].item->handles) || (all[i].value && all[i].value->handles));
        if (all[i].kind != PURR_SHAPE_OPTIONAL) continue;
        const purr_view_type *t = &s->types[all[i].ref]; // Its value, and whether there is one
        if (t->field_count == 2u && t->fields[0].shape == all[i].item && t->fields[1].shape->kind == PURR_SHAPE_BOOL) continue;
        set_error(error, error_size, "shape %u (\"%s\") isn't of a value and whether there is one", (unsigned)i, all[i].type_name);
        return false;
    }
    for (uint32_t i = 0; i < s->type_count; i++) {
        types[i].has_strings = false;
        for (uint32_t k = 0; k < types[i].field_count; k++) types[i].has_strings |= types[i].fields[k].shape->handles;
    }
    return true;
}

purr_view_schema *purr_view_schema_parse(const char *json, const size_t size, char *error, const size_t error_size)
{
    if (error && error_size > 0) error[0] = '\0';
    if (!json || size == 0) {
        set_error(error, error_size, "empty schema JSON");
        return NULL;
    }
    if (size >= PURR_JSON_LIMIT) {
        set_error(error, error_size, "schema JSON exceeds maximum size");
        return NULL;
    }

    purr_view_schema *s = (purr_view_schema *)calloc(1, sizeof *s);
    schema_internal *in = (schema_internal *)calloc(1, sizeof *in);
    if (!s || !in) {
        free(s);
        free(in);
        set_error(error, error_size, "out of memory");
        return NULL;
    }
    s->internal_ = in;
    s->abi = PURR_SCHEMA_ABI;
    s->game = "";
    s->input = -1;

    const uint64_t mark = purr_scratch_mark();
    purr_json j = {0};
    purr_json_begin(&j, (purr_str){json, (int32_t)size, 0});

    tmp_vec types = {0}, metas = {0}, enums = {0}, components = {0}, singletons = {0};
    tmp_vec commands = {0}, events = {0}, prefabs = {0}, scenes = {0}, workers = {0}, shapes = {0}, inputs = {0};

    static const char *const root_keys[] = {"abi",        "hash",       "typesHash", "game",   "tickRate",
                                            "types",      "enums",      "components", "singletons",
                                            "commands",   "events",     "prefabs",   "scenes",
                                            "workers",    "input",      "shapes",     "inputs"};

    if (!purr_json_object(&j)) {
        set_error(error, error_size, "schema root is not a JSON object");
        goto fail;
    }

    int32_t k;
    while ((k = purr_json_field(&j, root_keys, (int32_t)(sizeof root_keys / sizeof root_keys[0]))) != PURR_JSON_DONE) {
        int64_t iv = 0;
        switch (k) {
        case 0:
            if (!purr_json_int(&j, 0, UINT32_MAX, &iv)) {
                set_error(error, error_size, "invalid schema abi");
                goto fail;
            }
            s->abi = (uint32_t)iv;
            if (s->abi != PURR_SCHEMA_ABI) {
                set_error(error, error_size, "unsupported schema abi %u (expected %u)", (unsigned)s->abi,
                          (unsigned)PURR_SCHEMA_ABI);
                goto fail;
            }
            break;
        case 1: {
            purr_text t = {0};
            if (!purr_json_text(&j, &t)) goto fail;
            const purr_str hs = purr_text_view(t);
            if (!parse_hex_u64(hs.ptr, (size_t)hs.bytes, &s->hash)) {
                set_error(error, error_size, "invalid schema hash hex");
                goto fail;
            }
            break;
        }
        case 2: {
            purr_text t = {0};
            if (!purr_json_text(&j, &t)) goto fail;
            const purr_str hs = purr_text_view(t);
            if (!parse_hex_u64(hs.ptr, (size_t)hs.bytes, &s->types_hash)) {
                set_error(error, error_size, "invalid schema typesHash hex");
                goto fail;
            }
            break;
        }
        case 3:
            if (!json_read_arena_str(&j, &in->mem, &s->game)) goto fail;
            break;
        case 4:
            if (!purr_json_int(&j, 0, UINT32_MAX, &iv)) goto fail;
            s->tick_rate = (uint32_t)iv;
            break;
        case 5:
            if (!purr_json_array(&j)) goto fail;
            while (purr_json_item(&j, (uint32_t)sizeof(purr_view_type))) {
                purr_view_type t;
                parsed_type_meta meta;
                if (!parse_type_obj(&j, &in->mem, types.count, &t, &meta, error, error_size)) goto fail;
                if (!tmp_vec_push(&types, &t, sizeof t) || !tmp_vec_push(&metas, &meta, sizeof meta)) goto fail;
            }
            if (j.failed) goto fail;
            break;
        case 6:
            if (!purr_json_array(&j)) goto fail;
            while (purr_json_item(&j, (uint32_t)sizeof(purr_view_enum))) {
                purr_view_enum en;
                if (!parse_enum_obj(&j, &in->mem, enums.count, &en, error, error_size)) goto fail;
                if (!tmp_vec_push(&enums, &en, sizeof en)) goto fail;
            }
            if (j.failed) goto fail;
            break;
        case 7:
            if (!parse_u32_array(&j, &components)) goto fail;
            break;
        case 8:
            if (!parse_u32_array(&j, &singletons)) goto fail;
            break;
        case 9:
            if (!parse_named_array(&j, &in->mem, &commands)) goto fail;
            break;
        case 10:
            if (!parse_named_array(&j, &in->mem, &events)) goto fail;
            break;
        case 11:
            if (!parse_str_array(&j, &in->mem, &prefabs)) goto fail;
            break;
        case 12:
            if (!parse_str_array(&j, &in->mem, &scenes)) goto fail;
            break;
        case 13:
            if (!parse_worker_array(&j, &in->mem, &workers)) goto fail;
            break;
        case 14:
            if (!purr_json_int(&j, -1, INT32_MAX, &iv)) goto fail;
            s->input = (int32_t)iv;
            break;
        case 15:
            if (!purr_json_array(&j)) goto fail;
            while (purr_json_item(&j, (uint32_t)sizeof(parsed_shape))) {
                parsed_shape one;
                if (!parse_shape_obj(&j, &in->mem, &one, error, error_size)) goto fail;
                if (!tmp_vec_push(&shapes, &one, sizeof one)) goto fail;
            }
            if (j.failed) goto fail;
            break;
        case 16:
            if (!parse_u32_array(&j, &inputs)) goto fail;
            break;
        default:
            if (!purr_json_skip(&j)) goto fail;
            break;
        }
    }

    if (!purr_json_end(&j)) {
        if (!error || error[0] == '\0') set_error(error, error_size, "malformed schema JSON");
        goto fail;
    }

    // Move temporary arrays into the schema arena.
    purr_view_type *type_arr = NULL;
    if (types.count > 0) {
        type_arr = (purr_view_type *)arena_alloc(&in->mem, (size_t)types.count * sizeof *type_arr, _Alignof(purr_view_type));
        if (!type_arr) goto fail;
        memcpy(type_arr, types.data, (size_t)types.count * sizeof *type_arr);
    }
    s->types = type_arr;
    s->type_count = types.count;

    if (enums.count > 0) {
        purr_view_enum *arr =
            (purr_view_enum *)arena_alloc(&in->mem, (size_t)enums.count * sizeof *arr, _Alignof(purr_view_enum));
        if (!arr) goto fail;
        memcpy(arr, enums.data, (size_t)enums.count * sizeof *arr);
        s->enums = arr;
        s->enum_count = enums.count;
    }
    if (components.count > 0) {
        uint32_t *arr = (uint32_t *)arena_alloc(&in->mem, (size_t)components.count * sizeof *arr, _Alignof(uint32_t));
        if (!arr) goto fail;
        memcpy(arr, components.data, (size_t)components.count * sizeof *arr);
        s->components = arr;
        s->component_count = components.count;
    }
    if (inputs.count == 0 && s->input >= 0) { // A schema that says one alone
        const uint32_t one = (uint32_t)s->input;
        if (!tmp_vec_push(&inputs, &one, sizeof one)) goto fail;
    }
    if (inputs.count > 0) {
        uint32_t *arr = (uint32_t *)arena_alloc(&in->mem, (size_t)inputs.count * sizeof *arr, _Alignof(uint32_t));
        if (!arr) goto fail;
        memcpy(arr, inputs.data, (size_t)inputs.count * sizeof *arr);
        s->inputs = arr;
        s->input_count = inputs.count;
    }
    if (singletons.count > 0) {
        uint32_t *arr = (uint32_t *)arena_alloc(&in->mem, (size_t)singletons.count * sizeof *arr, _Alignof(uint32_t));
        if (!arr) goto fail;
        memcpy(arr, singletons.data, (size_t)singletons.count * sizeof *arr);
        s->singletons = arr;
        s->singleton_count = singletons.count;
    }
    if (commands.count > 0) {
        purr_view_named *arr =
            (purr_view_named *)arena_alloc(&in->mem, (size_t)commands.count * sizeof *arr, _Alignof(purr_view_named));
        if (!arr) goto fail;
        memcpy(arr, commands.data, (size_t)commands.count * sizeof *arr);
        s->commands = arr;
        s->command_count = commands.count;
    }
    if (events.count > 0) {
        purr_view_named *arr =
            (purr_view_named *)arena_alloc(&in->mem, (size_t)events.count * sizeof *arr, _Alignof(purr_view_named));
        if (!arr) goto fail;
        memcpy(arr, events.data, (size_t)events.count * sizeof *arr);
        s->events = arr;
        s->event_count = events.count;
    }
    if (workers.count > 0) {
        purr_view_worker *arr =
            (purr_view_worker *)arena_alloc(&in->mem, (size_t)workers.count * sizeof *arr, _Alignof(purr_view_worker));
        if (!arr) goto fail;
        memcpy(arr, workers.data, (size_t)workers.count * sizeof *arr);
        s->workers = arr;
        s->worker_count = workers.count;
    }
    if (prefabs.count > 0) {
        const char **arr =
            (const char **)arena_alloc(&in->mem, (size_t)prefabs.count * sizeof *arr, _Alignof(const char *));
        if (!arr) goto fail;
        memcpy(arr, prefabs.data, (size_t)prefabs.count * sizeof *arr);
        s->prefabs = arr;
        s->prefab_count = prefabs.count;
    }
    if (scenes.count > 0) {
        const char **arr =
            (const char **)arena_alloc(&in->mem, (size_t)scenes.count * sizeof *arr, _Alignof(const char *));
        if (!arr) goto fail;
        memcpy(arr, scenes.data, (size_t)scenes.count * sizeof *arr);
        s->scenes = arr;
        s->scene_count = scenes.count;
    }

    // Cross-link local owners, validate type references, and derive per_entity.
    for (uint32_t i = 0; i < s->type_count; i++) {
        if (type_arr[i].local_type >= 0) {
            if ((uint32_t)type_arr[i].local_type >= s->type_count) {
                set_error(error, error_size, "type \"%s\" local index %d out of range", type_arr[i].name,
                          (int)type_arr[i].local_type);
                goto fail;
            }
            type_arr[type_arr[i].local_type].owner_type = (int32_t)i;
        }
        if (type_arr[i].of_type >= 0 && (uint32_t)type_arr[i].of_type >= s->type_count) {
            set_error(error, error_size, "type \"%s\" of index %d out of range", type_arr[i].name, (int)type_arr[i].of_type);
            goto fail;
        }
    }
    const parsed_type_meta *meta_arr = (const parsed_type_meta *)(const void *)metas.data;
    for (uint32_t i = 0; i < s->type_count; i++) {
        if (meta_arr[i].has_per_entity) {
            type_arr[i].per_entity = meta_arr[i].per_entity;
        } else {
            const purr_view_type_kind kind = type_arr[i].kind;
            type_arr[i].per_entity = kind == PURR_VIEW_TYPE_COMPONENT || kind == PURR_VIEW_TYPE_PLACEMENT
                                     || (kind == PURR_VIEW_TYPE_LOCAL && type_arr[i].owner_type >= 0
                                         && type_arr[type_arr[i].owner_type].kind == PURR_VIEW_TYPE_COMPONENT);
        }
    }
    if (!link_shapes(s, &in->mem, &shapes, error, error_size)) goto fail;

    if (s->input >= 0 && (uint32_t)s->input >= s->type_count) {
        set_error(error, error_size, "input type %d out of range", (int)s->input);
        goto fail;
    }
    for (uint32_t i = 0; i < s->input_count; i++) {
        if (s->inputs[i] >= s->type_count) {
            set_error(error, error_size, "inputs[%u] type %u out of range", (unsigned)i, (unsigned)s->inputs[i]);
            goto fail;
        }
    }
    for (uint32_t i = 0; i < s->component_count; i++) {
        if (s->components[i] >= s->type_count) {
            set_error(error, error_size, "components[%u] type %u out of range", (unsigned)i, (unsigned)s->components[i]);
            goto fail;
        }
    }
    for (uint32_t i = 0; i < s->singleton_count; i++) {
        if (s->singletons[i] >= s->type_count) {
            set_error(error, error_size, "singletons[%u] type %u out of range", (unsigned)i, (unsigned)s->singletons[i]);
            goto fail;
        }
    }
    for (uint32_t i = 0; i < s->command_count; i++) {
        if (s->commands[i].type_id >= s->type_count) {
            set_error(error, error_size, "command \"%s\" type %u out of range", s->commands[i].name,
                      (unsigned)s->commands[i].type_id);
            goto fail;
        }
    }
    for (uint32_t i = 0; i < s->worker_count; i++) {
        const purr_view_worker *w = &s->workers[i];
        if ((w->inputs >= 0 && ((uint32_t)w->inputs >= s->type_count || s->types[w->inputs].kind != PURR_VIEW_TYPE_WORK))
            || (w->result >= 0 && ((uint32_t)w->result >= s->type_count || s->types[w->result].kind != PURR_VIEW_TYPE_WORK))) {
            set_error(error, error_size, "worker \"%s\" names a type that isn't a worker's", w->name);
            goto fail;
        }
    }
    for (uint32_t i = 0; i < s->event_count; i++) {
        if (s->events[i].type_id >= s->type_count) {
            set_error(error, error_size, "event \"%s\" type %u out of range", s->events[i].name,
                      (unsigned)s->events[i].type_id);
            goto fail;
        }
    }

    // Build O(1) lookup tables.
    if (!str_map_init(&in->types_by_name, &in->mem, s->type_count)
        || !str_map_init(&in->commands_by_name, &in->mem, s->command_count)
        || !str_map_init(&in->events_by_name, &in->mem, s->event_count)
        || !str_map_init(&in->workers_by_name, &in->mem, s->worker_count)
        || !str_map_init(&in->enums_by_name, &in->mem, s->enum_count)
        || !str_map_init(&in->prefabs_by_name, &in->mem, s->prefab_count)
        || !str_map_init(&in->scenes_by_name, &in->mem, s->scene_count)) {
        set_error(error, error_size, "out of memory building schema indices");
        goto fail;
    }

    // Insert non-placement types first, then placements without overwriting, so
    // a component's local placement never shadows the component itself.
    for (uint32_t i = 0; i < s->type_count; i++) {
        if (s->types[i].kind != PURR_VIEW_TYPE_PLACEMENT) str_map_put(&in->types_by_name, s->types[i].name, i, false);
    }
    for (uint32_t i = 0; i < s->type_count; i++) {
        if (s->types[i].kind == PURR_VIEW_TYPE_PLACEMENT) str_map_put(&in->types_by_name, s->types[i].name, i, false);
    }
    for (uint32_t i = 0; i < s->command_count; i++) {
        str_map_put(&in->commands_by_name, s->commands[i].name, s->commands[i].type_id, false);
    }
    for (uint32_t i = 0; i < s->event_count; i++) {
        str_map_put(&in->events_by_name, s->events[i].name, s->events[i].type_id, false);
    }
    for (uint32_t i = 0; i < s->worker_count; i++) {
        str_map_put(&in->workers_by_name, s->workers[i].name, i, false);
    }
    for (uint32_t i = 0; i < s->enum_count; i++) {
        str_map_put(&in->enums_by_name, s->enums[i].name, i, false);
    }
    for (uint32_t i = 0; i < s->prefab_count; i++) {
        str_map_put(&in->prefabs_by_name, s->prefabs[i], i, false);
    }
    for (uint32_t i = 0; i < s->scene_count; i++) {
        str_map_put(&in->scenes_by_name, s->scenes[i], i, false);
    }

    tmp_vec_free(&types);
    tmp_vec_free(&metas);
    tmp_vec_free(&enums);
    tmp_vec_free(&components);
    tmp_vec_free(&singletons);
    tmp_vec_free(&commands);
    tmp_vec_free(&events);
    tmp_vec_free(&prefabs);
    tmp_vec_free(&scenes);
    tmp_vec_free(&workers);
    tmp_vec_free(&shapes);
    tmp_vec_free(&inputs);
    purr_scratch_reset(mark);
    return s;

fail:
    if (error && error_size > 0 && error[0] == '\0') set_error(error, error_size, "failed to parse schema JSON");
    tmp_vec_free(&types);
    tmp_vec_free(&metas);
    tmp_vec_free(&enums);
    tmp_vec_free(&components);
    tmp_vec_free(&singletons);
    tmp_vec_free(&commands);
    tmp_vec_free(&events);
    tmp_vec_free(&prefabs);
    tmp_vec_free(&scenes);
    tmp_vec_free(&workers);
    tmp_vec_free(&shapes);
    tmp_vec_free(&inputs);
    purr_scratch_reset(mark);
    purr_view_schema_free(s);
    return NULL;
}

void purr_view_schema_free(purr_view_schema *schema)
{
    if (!schema) return;
    schema_internal *in = (schema_internal *)schema->internal_;
    if (in) {
        arena_free(&in->mem);
        free(in);
    }
    free(schema);
}

const purr_view_type *purr_view_schema_type(const purr_view_schema *schema, const uint32_t type_id)
{
    if (!schema || type_id >= schema->type_count) return NULL;
    return &schema->types[type_id];
}

const purr_view_type *purr_view_schema_find_type(const purr_view_schema *schema, const char *name)
{
    if (!schema || !name) return NULL;
    const schema_internal *in = (const schema_internal *)schema->internal_;
    uint32_t id = 0;
    return str_map_find(&in->types_by_name, name, &id) ? &schema->types[id] : NULL;
}

const purr_view_type *purr_view_schema_find_type_kind(const purr_view_schema *schema, const char *name,
                                                      const purr_view_type_kind kind)
{
    if (!schema || !name) return NULL;
    const purr_view_type *fast = purr_view_schema_find_type(schema, name);
    if (fast && fast->kind == kind) return fast;
    for (uint32_t i = 0; i < schema->type_count; i++) {
        if (schema->types[i].kind == kind && strcmp(schema->types[i].name, name) == 0) return &schema->types[i];
    }
    return NULL;
}

const purr_view_type *purr_view_schema_find_command(const purr_view_schema *schema, const char *name)
{
    if (!schema || !name) return NULL;
    const schema_internal *in = (const schema_internal *)schema->internal_;
    uint32_t id = 0;
    return str_map_find(&in->commands_by_name, name, &id) ? purr_view_schema_type(schema, id) : NULL;
}

int32_t purr_view_schema_find_worker(const purr_view_schema *schema, const char *name)
{
    if (!schema || !name) return -1;
    const schema_internal *in = (const schema_internal *)schema->internal_;
    uint32_t place = 0;
    return str_map_find(&in->workers_by_name, name, &place) ? (int32_t)place : -1;
}

const purr_view_type *purr_view_schema_find_event(const purr_view_schema *schema, const char *name)
{
    if (!schema || !name) return NULL;
    const schema_internal *in = (const schema_internal *)schema->internal_;
    uint32_t id = 0;
    return str_map_find(&in->events_by_name, name, &id) ? purr_view_schema_type(schema, id) : NULL;
}

const purr_view_type *purr_view_schema_find_input(const purr_view_schema *schema, const char *name)
{
    for (uint32_t i = 0; schema && name && i < schema->input_count; i++) {
        const purr_view_type *t = purr_view_schema_type(schema, schema->inputs[i]);
        if (t && strcmp(t->name, name) == 0) return t;
    }
    return NULL;
}

uint32_t purr_view_schema_input_names(const purr_view_schema *schema, const char *made, char *out, const size_t size)
{
    uint32_t count = 0;
    size_t len = 0;
    if (size) out[0] = 0;
    for (uint32_t i = 0; schema && i < schema->input_count; i++) {
        const purr_view_type *t = purr_view_schema_type(schema, schema->inputs[i]);
        if (!t || strcmp(t->name, made) == 0) continue;
        const int wrote = len < size ? snprintf(out + len, size - len, "%s%s", count ? ", " : "", t->name) : 0;
        len += wrote > 0 ? (size_t)wrote : 0;
        count++;
    }
    return count;
}

// Whether a program sets the input `type_id` is
static bool input_type(const purr_view_schema *schema, const uint32_t type_id)
{
    for (uint32_t i = 0; i < schema->input_count; i++) {
        if (schema->inputs[i] == type_id) return true;
    }
    return false;
}

const purr_view_enum *purr_view_schema_enum(const purr_view_schema *schema, const uint32_t enum_id)
{
    if (!schema || enum_id >= schema->enum_count) return NULL;
    return &schema->enums[enum_id];
}

const purr_view_enum *purr_view_schema_find_enum(const purr_view_schema *schema, const char *name)
{
    if (!schema || !name) return NULL;
    const schema_internal *in = (const schema_internal *)schema->internal_;
    uint32_t id = 0;
    return str_map_find(&in->enums_by_name, name, &id) ? &schema->enums[id] : NULL;
}

int32_t purr_view_schema_find_prefab(const purr_view_schema *schema, const char *name)
{
    if (!schema || !name) return -1;
    const schema_internal *in = (const schema_internal *)schema->internal_;
    uint32_t id = 0;
    return str_map_find(&in->prefabs_by_name, name, &id) ? (int32_t)id : -1;
}

int32_t purr_view_schema_find_scene(const purr_view_schema *schema, const char *name)
{
    if (!schema || !name) return -1;
    const schema_internal *in = (const schema_internal *)schema->internal_;
    uint32_t id = 0;
    return str_map_find(&in->scenes_by_name, name, &id) ? (int32_t)id : -1;
}

const purr_view_field *purr_view_type_find_field(const purr_view_type *type, const char *name, uint32_t *out_index)
{
    if (!type || !name) return NULL;
    for (uint32_t i = 0; i < type->field_count; i++) {
        if (strcmp(type->fields[i].name, name) == 0) {
            if (out_index) *out_index = i;
            return &type->fields[i];
        }
    }
    return NULL;
}

bool purr_view_enum_value(const purr_view_enum *en, const char *member_name, int32_t *out_value)
{
    if (!en || !member_name || !out_value) return false;
    for (uint32_t i = 0; i < en->member_count; i++) {
        if (strcmp(en->members[i].name, member_name) == 0) {
            *out_value = en->members[i].value;
            return true;
        }
    }
    return false;
}

const char *purr_view_enum_name(const purr_view_enum *en, const int32_t value)
{
    if (!en) return NULL;
    for (uint32_t i = 0; i < en->member_count; i++) {
        if (en->members[i].value == value) return en->members[i].name;
    }
    return NULL;
}

// ---------------------------------------------------------------------------
// Zero-copy view packet reader

static void read_entity_unchecked(const purr_view_packet *pkt, const uint32_t row, purr_view_entity *out)
{
    const uint8_t *p = pkt->bytes + PURR_PACKET_HEADER + (size_t)row * PURR_PACKET_ENTITY;
    out->birth = load_u64(p);
    out->lineage = load_u64(p + 8u);
    out->flags = load_u32(p + 16u);
    out->prefab = load_u32(p + 20u);
    out->parent = load_u32(p + 24u);
    out->row = row;
}

static void decode_section_unchecked(const purr_view_packet *pkt, const uint32_t at, purr_view_section *out)
{
    const uint8_t *h = pkt->bytes + at;
    const purr_packet_kind kind = (purr_packet_kind)load_u32(h);
    const uint32_t type_id = load_u32(h + 4u);
    const uint32_t count = load_u32(h + 8u);
    const uint32_t stride = load_u32(h + 12u);
    const uint32_t sec_bytes = load_u32(h + 16u);
    const uint8_t *body = h + PURR_PACKET_SECTION;

    out->kind = kind;
    out->type_id = type_id;
    out->count = count;
    out->stride = stride;
    out->bytes = sec_bytes;
    out->entity_count = pkt->entity_count;
    out->stamp = load_u32(h + 20u);
    if (kind == PURR_PACKET_COMPONENT || kind == PURR_PACKET_COMPONENT_LOCAL) {
        const uint64_t row_bytes = align8_u64((uint64_t)count * 4u);
        out->rows = body;
        out->values = body + row_bytes;
    } else {
        out->rows = NULL;
        out->values = body;
    }
}

// Accumulate out-of-range references so the compiler can check several at a time.
// Only a malformed packet needs the index of the first failure for its diagnostic.
static inline bool invalid_references(const uint8_t *rows, uint32_t count, uint32_t entities, bool parents)
{
    const size_t stride = parents ? PURR_PACKET_ENTITY : 4u;
    const size_t offset = parents ? 24u : 0u;
    uint32_t invalid = 0;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t row = load_u32(rows + i * stride + offset);
        invalid |= row >= entities && !(parents && row == PURR_PACKET_NONE);
    }
    return invalid != 0;
}

// A packet of the same writer kept from before, gone through beside another: what's at the same place with the same stamp
// is the same bytes (purr/embed_game.h, Kept parts)
typedef struct stamped {
    const uint8_t *bytes; // NULL where there's none
    uint32_t size;
    uint32_t at; // Its section that is at the other's or after it
} stamped;

static stamped stamped_of(const uint8_t *bytes, const uint32_t size)
{
    if (!bytes || size < PURR_PACKET_HEADER) return (stamped){0};
    return (stamped){bytes, size, align8_u32(PURR_PACKET_HEADER + load_u32(bytes + 36u) * PURR_PACKET_ENTITY)};
}

// Whether it has the packet's entities, by the packet's header
static bool stamped_entities(const stamped *had, const uint8_t *header)
{
    return had->bytes && load_u32(header + 44u) != 0u && memcmp(had->bytes + 36u, header + 36u, 4u) == 0
           && memcmp(had->bytes + 44u, header + 44u, 4u) == 0 && memcmp(had->bytes + 8u, header + 8u, 8u) == 0;
}

// ...and the section whose header is at `at` of the packet
static bool stamped_section(stamped *had, const uint8_t *bytes, const uint32_t at)
{
    while (had->bytes && had->at < at && had->size - had->at >= PURR_PACKET_SECTION) {
        const uint64_t next = align8_u64((uint64_t)had->at + PURR_PACKET_SECTION + load_u32(had->bytes + had->at + 16u));
        if (next >= had->size) had->bytes = NULL;
        else had->at = (uint32_t)next;
    }
    return had->bytes && had->at == at && load_u32(bytes + at + 20u) != 0u && had->size - at >= PURR_PACKET_SECTION
           && memcmp(had->bytes + at, bytes + at, PURR_PACKET_SECTION) == 0
           && had->size - at - PURR_PACKET_SECTION >= load_u32(bytes + at + 16u);
}

static bool open_packet(purr_view_packet *pkt, stamped had, const uint8_t *bytes, const uint32_t size, char *error,
                        const size_t error_size)
{
    if (error && error_size > 0) error[0] = '\0';
    if (!pkt) {
        set_error(error, error_size, "null packet pointer");
        return false;
    }
    *pkt = (purr_view_packet){0};
    if (!bytes || size < PURR_PACKET_HEADER) {
        set_error(error, error_size, "view packet shorter than %u-byte header (%u bytes)", (unsigned)PURR_PACKET_HEADER,
                  (unsigned)size);
        return false;
    }

    const uint32_t magic = load_u32(bytes);
    if (magic != PURR_PACKET_MAGIC) {
        set_error(error, error_size, "invalid view packet magic 0x%08x (expected TIDV)", (unsigned)magic);
        return false;
    }
    const uint32_t version = load_u32(bytes + 4u);
    if (version != PURR_PACKET_VERSION) {
        set_error(error, error_size, "unsupported view packet version %u (expected %u)", (unsigned)version,
                  (unsigned)PURR_PACKET_VERSION);
        return false;
    }
    const uint32_t declared_size = load_u32(bytes + 16u);
    if (declared_size < PURR_PACKET_HEADER || declared_size > size) {
        set_error(error, error_size, "view packet size %u out of bounds (buffer %u bytes)", (unsigned)declared_size,
                  (unsigned)size);
        return false;
    }

    const uint32_t entity_count = load_u32(bytes + 36u);
    const uint32_t section_count = load_u32(bytes + 40u);
    const uint64_t entities_bytes = (uint64_t)entity_count * PURR_PACKET_ENTITY;
    if (entities_bytes > (uint64_t)(declared_size - PURR_PACKET_HEADER)) {
        set_error(error, error_size, "view packet entity table (%u rows) exceeds packet size %u", (unsigned)entity_count,
                  (unsigned)declared_size);
        return false;
    }

    // (The rows a section says are places among the entities, so they're as good as they were where there are as many)
    const bool as_many = had.bytes && load_u32(had.bytes + 36u) == entity_count;
    if (!stamped_entities(&had, bytes) && invalid_references(bytes + PURR_PACKET_HEADER, entity_count, entity_count, true)) {
        for (uint32_t i = 0; i < entity_count; i++) {
            const uint32_t parent = load_u32(bytes + PURR_PACKET_HEADER + (size_t)i * PURR_PACKET_ENTITY + 24u);
            if (parent != PURR_PACKET_NONE && parent >= entity_count) {
                set_error(error, error_size, "entity %u has out-of-bounds parent %u (entity count %u)", (unsigned)i,
                          (unsigned)parent, (unsigned)entity_count);
                return false;
            }
        }
    }

    const uint64_t sections_start = (uint64_t)PURR_PACKET_HEADER + entities_bytes;
    uint64_t at = sections_start;

    bool has_strings = false;
    uint32_t strings_body = 0, strings_count = 0, strings_bytes = 0;
    bool has_events = false;
    uint32_t events_body = 0, events_count = 0, events_bytes = 0;

    for (uint32_t s = 0; s < section_count; s++) {
        at = align8_u64(at);
        if (at > declared_size || (uint64_t)declared_size - at < PURR_PACKET_SECTION) {
            set_error(error, error_size, "truncated header for section %u", (unsigned)s);
            return false;
        }
        const uint8_t *h = bytes + at;
        const uint32_t kind = load_u32(h);
        const uint32_t count = load_u32(h + 8u);
        const uint32_t stride = load_u32(h + 12u);
        const uint32_t sec_bytes = load_u32(h + 16u);
        const uint64_t body = at + PURR_PACKET_SECTION;
        if (sec_bytes > (uint64_t)declared_size - body) {
            set_error(error, error_size, "truncated body for section %u (%u bytes)", (unsigned)s, (unsigned)sec_bytes);
            return false;
        }

        if (kind == PURR_PACKET_COMPONENT || kind == PURR_PACKET_COMPONENT_LOCAL) {
            const uint64_t row_bytes = align8_u64((uint64_t)count * 4u);
            const uint64_t val_bytes = (uint64_t)count * (uint64_t)stride;
            if (row_bytes > sec_bytes || val_bytes > sec_bytes - row_bytes) {
                set_error(error, error_size, "component section %u rows/values exceed section size", (unsigned)s);
                return false;
            }
            const uint8_t *rows_p = bytes + body;
            if (!(as_many && stamped_section(&had, bytes, (uint32_t)at)) && invalid_references(rows_p, count, entity_count, false)) {
                for (uint32_t r = 0; r < count; r++) {
                    const uint32_t erow = load_u32(rows_p + (size_t)r * 4u);
                    if (erow >= entity_count) {
                        set_error(error, error_size, "component section %u row %u references entity %u >= %u", (unsigned)s,
                                  (unsigned)r, (unsigned)erow, (unsigned)entity_count);
                        return false;
                    }
                }
            }
        } else if (kind == PURR_PACKET_SINGLETON || kind == PURR_PACKET_SINGLETON_LOCAL) {
            if (count > 1u || (uint64_t)count * (uint64_t)stride > sec_bytes) {
                set_error(error, error_size, "singleton section %u invalid count %u or stride %u", (unsigned)s,
                          (unsigned)count, (unsigned)stride);
                return false;
            }
        } else if (kind == PURR_PACKET_STRINGS) {
            const uint64_t table_bytes = (uint64_t)count * 8u;
            if (table_bytes > sec_bytes) {
                set_error(error, error_size, "STRINGS section %u entry table exceeds section size", (unsigned)s);
                return false;
            }
            const uint64_t data_bytes = sec_bytes - table_bytes;
            const uint8_t *entries = bytes + body;
            for (uint32_t i = 0; i < count; i++) {
                const uint32_t off = load_u32(entries + (size_t)i * 8u);
                const uint32_t len = load_u32(entries + (size_t)i * 8u + 4u);
                if ((uint64_t)off + (uint64_t)len > data_bytes) {
                    set_error(error, error_size, "STRINGS entry %u (%u+%u) exceeds data size %llu", (unsigned)(i + 1u),
                              (unsigned)off, (unsigned)len, (unsigned long long)data_bytes);
                    return false;
                }
            }
            has_strings = true;
            strings_body = (uint32_t)body;
            strings_count = count;
            strings_bytes = sec_bytes;
        } else if (kind == PURR_PACKET_EVENTS) {
            uint64_t ev_at = 0;
            for (uint32_t i = 0; i < count; i++) {
                if ((uint64_t)sec_bytes - ev_at < PURR_PACKET_EVENT) {
                    set_error(error, error_size, "EVENTS record %u truncated", (unsigned)i);
                    return false;
                }
                const uint32_t rec_size = load_u32(bytes + body + ev_at);
                if (rec_size < PURR_PACKET_EVENT || (rec_size & 7u) != 0u || rec_size > (uint64_t)sec_bytes - ev_at) {
                    set_error(error, error_size, "EVENTS record %u has invalid size %u", (unsigned)i, (unsigned)rec_size);
                    return false;
                }
                const uint32_t target_row = load_u32(bytes + body + ev_at + 32u);
                if (target_row != PURR_PACKET_NONE && target_row >= entity_count) {
                    set_error(error, error_size, "EVENTS record %u has out-of-bounds target row %u", (unsigned)i,
                              (unsigned)target_row);
                    return false;
                }
                ev_at += rec_size;
            }
            has_events = true;
            events_body = (uint32_t)body;
            events_count = count;
            events_bytes = sec_bytes;
        }

        at = body + sec_bytes;
    }

    pkt->bytes = bytes;
    pkt->size = declared_size;
    pkt->game_hash = load_u64(bytes + 8u);
    pkt->flags = load_u32(bytes + 20u);
    pkt->in_match = (pkt->flags & PURR_VIEW_PACKET_IN_MATCH) != 0u;
    pkt->tick = load_u32(bytes + 24u);
    pkt->verified_tick = load_u32(bytes + 28u);
    pkt->alpha = load_f32(bytes + 32u);
    pkt->entity_count = entity_count;
    pkt->section_count = section_count;
    pkt->sections_offset = (uint32_t)sections_start;
    pkt->has_strings = has_strings;
    pkt->strings_body = strings_body;
    pkt->strings_count = strings_count;
    pkt->strings_bytes = strings_bytes;
    pkt->has_events = has_events;
    pkt->events_body = events_body;
    pkt->events_count = events_count;
    pkt->events_bytes = events_bytes;
    return true;
}

bool purr_view_packet_open(purr_view_packet *pkt, const uint8_t *bytes, const uint32_t size, char *error,
                           const size_t error_size)
{
    return open_packet(pkt, (stamped){0}, bytes, size, error, error_size);
}

bool purr_view_packet_entity(const purr_view_packet *pkt, const uint32_t row, purr_view_entity *out)
{
    if (!pkt || !pkt->bytes || !out || row >= pkt->entity_count) return false;
    read_entity_unchecked(pkt, row, out);
    return true;
}

void purr_view_packet_entity_component_mask(const purr_view_packet *pkt, const uint32_t row, uint64_t *bits,
                                            const uint32_t word_count)
{
    if (!bits || word_count == 0) return;
    memset(bits, 0, (size_t)word_count * sizeof *bits);
    if (!pkt || !pkt->bytes || row >= pkt->entity_count) return;
    purr_view_section_iter it;
    purr_view_section_iter_begin(&it, pkt);
    purr_view_section sec;
    while (purr_view_section_iter_next(&it, &sec)) {
        if (sec.kind != PURR_PACKET_COMPONENT) continue;
        if (sec.type_id >= word_count * 64u) continue;
        if (purr_view_section_value_for_entity(&sec, row) != NULL) {
            bits[sec.type_id >> 6] |= UINT64_C(1) << (sec.type_id & 63u);
        }
    }
}

void purr_view_section_iter_begin(purr_view_section_iter *it, const purr_view_packet *pkt)
{
    if (!it) return;
    it->pkt = pkt;
    it->index = 0;
    it->offset = pkt ? pkt->sections_offset : 0;
}

bool purr_view_section_iter_next(purr_view_section_iter *it, purr_view_section *out)
{
    if (!it || !it->pkt || !it->pkt->bytes || !out || it->index >= it->pkt->section_count) return false;
    const uint32_t at = align8_u32(it->offset);
    decode_section_unchecked(it->pkt, at, out);
    it->offset = at + PURR_PACKET_SECTION + out->bytes;
    it->index++;
    return true;
}

bool purr_view_packet_find_section(const purr_view_packet *pkt, const purr_packet_kind kind, const uint32_t type_id,
                                   purr_view_section *out)
{
    if (!pkt || !pkt->bytes || !out) return false;
    if (kind == PURR_PACKET_STRINGS) return purr_view_packet_strings(pkt, out);
    if (kind == PURR_PACKET_EVENTS) return purr_view_packet_events(pkt, out);
    purr_view_section_iter it;
    purr_view_section_iter_begin(&it, pkt);
    purr_view_section sec;
    while (purr_view_section_iter_next(&it, &sec)) {
        if (sec.kind == kind && sec.type_id == type_id) {
            *out = sec;
            return true;
        }
    }
    return false;
}

bool purr_view_packet_component(const purr_view_packet *pkt, const uint32_t type_id, purr_view_section *out)
{
    return purr_view_packet_find_section(pkt, PURR_PACKET_COMPONENT, type_id, out);
}

bool purr_view_packet_component_local(const purr_view_packet *pkt, const uint32_t type_id, purr_view_section *out)
{
    return purr_view_packet_find_section(pkt, PURR_PACKET_COMPONENT_LOCAL, type_id, out);
}

bool purr_view_packet_singleton(const purr_view_packet *pkt, const uint32_t type_id, purr_view_section *out)
{
    return purr_view_packet_find_section(pkt, PURR_PACKET_SINGLETON, type_id, out);
}

bool purr_view_packet_singleton_local(const purr_view_packet *pkt, const uint32_t type_id, purr_view_section *out)
{
    return purr_view_packet_find_section(pkt, PURR_PACKET_SINGLETON_LOCAL, type_id, out);
}

bool purr_view_packet_strings(const purr_view_packet *pkt, purr_view_section *out)
{
    if (!pkt || !pkt->bytes || !pkt->has_strings || !out) return false;
    out->kind = PURR_PACKET_STRINGS;
    out->type_id = 0;
    out->count = pkt->strings_count;
    out->stride = 8u;
    out->bytes = pkt->strings_bytes;
    out->entity_count = pkt->entity_count;
    out->rows = NULL;
    out->values = pkt->bytes + pkt->strings_body;
    return true;
}

bool purr_view_packet_events(const purr_view_packet *pkt, purr_view_section *out)
{
    if (!pkt || !pkt->bytes || !pkt->has_events || !out) return false;
    out->kind = PURR_PACKET_EVENTS;
    out->type_id = 0;
    out->count = pkt->events_count;
    out->stride = 0;
    out->bytes = pkt->events_bytes;
    out->entity_count = pkt->entity_count;
    out->rows = NULL;
    out->values = pkt->bytes + pkt->events_body;
    return true;
}

bool purr_view_section_row(const purr_view_section *sec, const uint32_t row_index, uint32_t *out_entity_row,
                           const uint8_t **out_value)
{
    if (!sec || !sec->rows || row_index >= sec->count) return false;
    const uint32_t erow = load_u32(sec->rows + (size_t)row_index * 4u);
    if (erow >= sec->entity_count) return false;
    if (out_entity_row) *out_entity_row = erow;
    if (out_value) *out_value = sec->values + (size_t)row_index * sec->stride;
    return true;
}

const uint8_t *purr_view_section_value_for_entity(const purr_view_section *sec, const uint32_t entity_row)
{
    if (!sec || !sec->rows || entity_row >= sec->entity_count) return NULL;
    for (uint32_t i = 0; i < sec->count; i++) {
        if (load_u32(sec->rows + (size_t)i * 4u) == entity_row) return sec->values + (size_t)i * sec->stride;
    }
    return NULL;
}

const uint8_t *purr_view_section_singleton_value(const purr_view_section *sec, uint32_t *out_size)
{
    if (!sec || (sec->kind != PURR_PACKET_SINGLETON && sec->kind != PURR_PACKET_SINGLETON_LOCAL) || sec->count != 1u) {
        if (out_size) *out_size = 0;
        return NULL;
    }
    if (out_size) *out_size = sec->stride;
    return sec->values;
}

void purr_view_event_iter_begin(purr_view_event_iter *it, const purr_view_packet *pkt)
{
    if (!it) return;
    it->pkt = pkt;
    it->index = 0;
    it->offset = 0;
}

bool purr_view_event_iter_next(purr_view_event_iter *it, purr_view_event *out)
{
    if (!it || !it->pkt || !it->pkt->bytes || !it->pkt->has_events || !out || it->index >= it->pkt->events_count) {
        return false;
    }
    const uint8_t *p = it->pkt->bytes + it->pkt->events_body + it->offset;
    const uint32_t rec_size = load_u32(p);
    out->type_id = load_u32(p + 4u);
    out->flags = load_u32(p + 8u);
    out->tick = load_u32(p + 12u);
    out->target_birth = load_u64(p + 16u);
    out->target_lineage = load_u64(p + 24u);
    out->target_row = load_u32(p + 32u);
    out->value = p + PURR_PACKET_EVENT;
    out->value_size = rec_size - PURR_PACKET_EVENT;
    it->offset += rec_size;
    it->index++;
    return true;
}

static inline bool string_entry(const purr_view_packet *pkt, const uint32_t handle, purr_view_bytes *out)
{
    *out = (purr_view_bytes){NULL, 0};
    if (handle == 0u) return true;
    if (!pkt->bytes || !pkt->has_strings || handle > pkt->strings_count) return false;
    const uint8_t *entries = pkt->bytes + pkt->strings_body;
    const uint32_t off = load_u32(entries + (size_t)(handle - 1u) * 8u);
    const uint32_t len = load_u32(entries + (size_t)(handle - 1u) * 8u + 4u);
    const uint64_t table_bytes = (uint64_t)pkt->strings_count * 8u;
    if ((uint64_t)off + (uint64_t)len > (uint64_t)pkt->strings_bytes - table_bytes) return false;
    out->data = entries + table_bytes + off;
    out->size = len;
    return true;
}

bool purr_view_packet_string_entry(const purr_view_packet *pkt, const uint32_t handle, purr_view_bytes *out)
{
    static const purr_view_packet none;
    return out && string_entry(pkt ? pkt : &none, handle, out);
}

bool purr_view_read_string(const purr_view_packet *pkt, const uint8_t *value, const uint32_t value_size,
                           const uint32_t offset, purr_view_str *out)
{
    if (!out) return false;
    *out = (purr_view_str){NULL, 0};
    uint32_t handle = 0;
    if (!purr_view_read_u32(value, value_size, offset, &handle)) return false;
    purr_view_bytes entry;
    if (!purr_view_packet_string_entry(pkt, handle, &entry)) return false;
    out->data = (const char *)entry.data;
    out->size = entry.size;
    return true;
}

bool purr_view_read_list(const purr_view_packet *pkt, const uint8_t *value, const uint32_t value_size,
                         const uint32_t offset, const uint32_t element_size, purr_view_list *out)
{
    if (!out) return false;
    *out = (purr_view_list){NULL, 0, element_size};
    if (element_size == 0u) return false;
    uint32_t handle = 0;
    if (!purr_view_read_u32(value, value_size, offset, &handle)) return false;
    purr_view_bytes entry;
    if (!purr_view_packet_string_entry(pkt, handle, &entry)) return false;
    if (entry.size % element_size != 0u) return false;
    out->data = entry.data;
    out->count = entry.size / element_size;
    out->element_size = element_size;
    return true;
}

bool purr_view_read_field_string(const purr_view_packet *pkt, const uint8_t *value, const uint32_t value_size,
                                 const purr_view_field *field, purr_view_str *out)
{
    if (!field || field->kind != PURR_VIEW_FIELD_TEXT) return false;
    return purr_view_read_string(pkt, value, value_size, field->offset, out);
}

bool purr_view_read_field_list(const purr_view_packet *pkt, const uint8_t *value, const uint32_t value_size,
                               const purr_view_field *field, purr_view_list *out)
{
    if (!field || field->kind != PURR_VIEW_FIELD_LIST) return false;
    return purr_view_read_list(pkt, value, value_size, field->offset, field->element_size, out);
}

// ---------------------------------------------------------------------------
// Reusable frame-to-frame entity & changed-row diff (zero alloc per frame)

typedef struct sec_slot {
    uint64_t key; // ((uint64_t)kind << 32) | type_id
    uint32_t gen;
    purr_view_section sec;
} sec_slot;

typedef struct sec_map {
    sec_slot *slots;
    uint32_t cap;
    uint32_t gen;
} sec_map;

typedef struct ent_slot {
    uint64_t birth;
    uint64_t lineage;
    uint8_t is_local;
    uint32_t gen;
    uint32_t row;
} ent_slot;

typedef struct ent_map {
    ent_slot *slots;
    uint32_t cap;
    uint32_t gen;
} ent_map;

struct purr_view_diff {
    const purr_view_schema *schema;

    // Double-buffered copies of current and previous packet bytes.
    uint8_t *buf[2];
    uint32_t buf_cap[2];
    uint32_t buf_size[2]; // ...the size of the packet each has, 0 for none
    uint32_t curr_slot;

    purr_view_packet curr_pkt;
    purr_view_packet prev_pkt;
    bool has_curr;
    bool has_prev;
    bool hash_changed;
    bool identity_rows;      // True when prev_row_of_curr[r] == r and curr_row_of_prev[r] == r for all rows
    bool entities_identical; // True when identity_rows and entity table bytes match previous frame exactly

    // Indexed sections for current and previous packets (O(1) lookup).
    sec_map curr_secs;
    sec_map prev_secs;

    // Entity row mapping and lifecycle deltas.
    uint32_t *prev_row_of_curr;
    uint32_t prev_row_cap;
    uint32_t *curr_row_of_prev;
    uint32_t curr_row_cap;

    uint32_t *spawned;
    uint32_t spawned_count;
    uint32_t spawned_cap;

    purr_view_entity *gone;
    uint32_t gone_count;
    uint32_t gone_cap;

    ent_map prev_ent_map;
    ent_map curr_ent_map;
    bool curr_ent_map_built;

    // Of the current packet: the last birth of its entities, UINT64_MAX where that isn't known. One with a later birth
    // wasn't in it.
    uint64_t newest_birth;

    // Reusable scratch for changed-row iteration (generation-stamped -> O(1) reset).
    uint32_t *prev_sec_row_idx;
    uint32_t *prev_sec_row_gen;
    uint32_t prev_sec_cap;
    uint32_t prev_sec_gen;

    uint32_t *curr_seen_gen;
    uint32_t curr_seen_cap;
    uint32_t curr_seen_cur;
};

static bool sec_map_reset(sec_map *m, const uint32_t count)
{
    const uint32_t need = count > 0 ? next_pow2_u32(count * 2u + 1u) : 16u;
    if (need > m->cap) {
        sec_slot *grown = (sec_slot *)calloc(need, sizeof *grown);
        if (!grown) return false;
        free(m->slots);
        m->slots = grown;
        m->cap = need;
        m->gen = 1u;
        return true;
    }
    m->gen++;
    if (m->gen == 0u) {
        memset(m->slots, 0, (size_t)m->cap * sizeof *m->slots);
        m->gen = 1u;
    }
    return true;
}

static uint32_t sec_map_hash(const uint64_t key, const uint32_t mask)
{
    uint64_t h = key * UINT64_C(0x9E3779B97F4A7C15);
    h ^= h >> 32;
    return (uint32_t)h & mask;
}

static void sec_map_put(sec_map *m, const purr_view_section *sec)
{
    if (!m->slots || m->cap == 0) return;
    const uint64_t key = ((uint64_t)sec->kind << 32) | (uint64_t)sec->type_id;
    const uint32_t mask = m->cap - 1u;
    uint32_t at = sec_map_hash(key, mask);
    while (m->slots[at].gen == m->gen && m->slots[at].key != key) at = (at + 1u) & mask;
    m->slots[at].key = key;
    m->slots[at].gen = m->gen;
    m->slots[at].sec = *sec;
}

static bool sec_map_find(const sec_map *m, const purr_packet_kind kind, const uint32_t type_id, purr_view_section *out)
{
    if (!m->slots || m->cap == 0 || m->gen == 0) return false;
    const uint64_t key = ((uint64_t)kind << 32) | (uint64_t)type_id;
    const uint32_t mask = m->cap - 1u;
    uint32_t at = sec_map_hash(key, mask);
    while (m->slots[at].gen == m->gen) {
        if (m->slots[at].key == key) {
            if (out) *out = m->slots[at].sec;
            return true;
        }
        at = (at + 1u) & mask;
    }
    return false;
}

static bool ent_map_reset(ent_map *m, const uint32_t count)
{
    const uint32_t need = count > 0 ? next_pow2_u32(count * 2u + 1u) : 16u;
    if (need > m->cap) {
        ent_slot *grown = (ent_slot *)calloc(need, sizeof *grown);
        if (!grown) return false;
        free(m->slots);
        m->slots = grown;
        m->cap = need;
        m->gen = 1u;
        return true;
    }
    m->gen++;
    if (m->gen == 0u) {
        memset(m->slots, 0, (size_t)m->cap * sizeof *m->slots);
        m->gen = 1u;
    }
    return true;
}

static void ent_map_put(ent_map *m, const uint64_t birth, const uint64_t lineage, const bool is_local, const uint32_t row)
{
    if (!m->slots || m->cap == 0) return;
    const uint32_t mask = m->cap - 1u;
    const uint8_t loc = is_local ? 1u : 0u;
    uint32_t at = (uint32_t)hash_entity_key(birth, lineage, is_local) & mask;
    while (m->slots[at].gen == m->gen) {
        if (m->slots[at].birth == birth && m->slots[at].lineage == lineage && m->slots[at].is_local == loc) {
            m->slots[at].row = row;
            return;
        }
        at = (at + 1u) & mask;
    }
    m->slots[at].birth = birth;
    m->slots[at].lineage = lineage;
    m->slots[at].is_local = loc;
    m->slots[at].gen = m->gen;
    m->slots[at].row = row;
}

static uint32_t ent_map_find(const ent_map *m, const uint64_t birth, const uint64_t lineage, const bool is_local)
{
    if (!m->slots || m->cap == 0 || m->gen == 0) return PURR_PACKET_NONE;
    const uint32_t mask = m->cap - 1u;
    const uint8_t loc = is_local ? 1u : 0u;
    uint32_t at = (uint32_t)hash_entity_key(birth, lineage, is_local) & mask;
    while (m->slots[at].gen == m->gen) {
        if (m->slots[at].birth == birth && m->slots[at].lineage == lineage && m->slots[at].is_local == loc) {
            return m->slots[at].row;
        }
        at = (at + 1u) & mask;
    }
    return PURR_PACKET_NONE;
}

static bool ensure_u32_buf(uint32_t **ptr, uint32_t *cap, const uint32_t need)
{
    if (need <= *cap) return true;
    uint32_t grown = *cap ? *cap : 64u;
    while (grown < need) {
        if (grown > UINT32_MAX / 2u) {
            grown = need;
            break;
        }
        grown *= 2u;
    }
    uint32_t *p = (uint32_t *)realloc(*ptr, (size_t)grown * sizeof *p);
    if (!p) return false;
    *ptr = p;
    *cap = grown;
    return true;
}

static bool ensure_entity_buf(purr_view_entity **ptr, uint32_t *cap, const uint32_t need)
{
    if (need <= *cap) return true;
    uint32_t grown = *cap ? *cap : 64u;
    while (grown < need) {
        if (grown > UINT32_MAX / 2u) {
            grown = need;
            break;
        }
        grown *= 2u;
    }
    purr_view_entity *p = (purr_view_entity *)realloc(*ptr, (size_t)grown * sizeof *p);
    if (!p) return false;
    *ptr = p;
    *cap = grown;
    return true;
}

static bool build_entity_map(ent_map *m, const purr_view_packet *pkt)
{
    if (!ent_map_reset(m, pkt->entity_count)) return false;
    for (uint32_t row = 0; row < pkt->entity_count; row++) {
        purr_view_entity e;
        read_entity_unchecked(pkt, row, &e);
        ent_map_put(m, e.birth, e.lineage, (e.flags & PURR_VIEW_ENTITY_LOCAL) != 0u, row);
    }
    return true;
}

// How many rows past the last one found a row is looked for at before a table of them all is made.
#define ROWS_AHEAD 8u
// How many rows in the order they were in, and with the bytes they had, are gone past at once. After a block that isn't
// so, twice as many each time are looked at one by one, up to the most, so a section whose every row changed pays little.
#define ROWS_BLOCK 32u
#define ROWS_ONE_BY_ONE_MOST 1024u

static bool same_entity_key(const uint8_t *a, const uint8_t *b)
{
    return load_u64(a) == load_u64(b) && load_u64(a + 8u) == load_u64(b + 8u)
           && ((load_u32(a + 16u) ^ load_u32(b + 16u)) & PURR_VIEW_ENTITY_LOCAL) == 0u;
}

purr_view_diff *purr_view_diff_create(const purr_view_schema *schema)
{
    purr_view_diff *d = (purr_view_diff *)calloc(1, sizeof *d);
    if (!d) return NULL;
    d->schema = schema;
    return d;
}

void purr_view_diff_set_schema(purr_view_diff *diff, const purr_view_schema *schema)
{
    if (diff) diff->schema = schema;
}

void purr_view_diff_reset(purr_view_diff *diff)
{
    if (!diff) return;
    diff->has_curr = false;
    diff->has_prev = false;
    diff->hash_changed = false;
    diff->identity_rows = false;
    diff->entities_identical = false;
    diff->curr_pkt = (purr_view_packet){0};
    diff->prev_pkt = (purr_view_packet){0};
    diff->spawned_count = 0;
    diff->gone_count = 0;
    diff->curr_ent_map_built = false;
    diff->buf_size[0] = diff->buf_size[1] = 0;
    // Retain the section generations. Restarting at one would revive stale slots on the next update.
}

void purr_view_diff_free(purr_view_diff *diff)
{
    if (!diff) return;
    free(diff->buf[0]);
    free(diff->buf[1]);
    free(diff->curr_secs.slots);
    free(diff->prev_secs.slots);
    free(diff->prev_row_of_curr);
    free(diff->curr_row_of_prev);
    free(diff->spawned);
    free(diff->gone);
    free(diff->prev_ent_map.slots);
    free(diff->curr_ent_map.slots);
    free(diff->prev_sec_row_idx);
    free(diff->prev_sec_row_gen);
    free(diff->curr_seen_gen);
    free(diff);
}

bool purr_view_diff_open(const purr_view_diff *diff, purr_view_packet *pkt, const uint8_t *bytes, const uint32_t size,
                         char *error, const size_t error_size)
{
    return open_packet(pkt, diff && diff->has_curr ? stamped_of(diff->curr_pkt.bytes, diff->curr_pkt.size) : (stamped){0}, bytes,
                       size, error, error_size);
}

// The packet's bytes into a buffer that has an older one's, but for what that has already
static void copy_packet(uint8_t *to, stamped had, const purr_view_packet *pkt)
{
    const uint8_t *bytes = pkt->bytes;
    const bool entities = stamped_entities(&had, bytes);
    uint32_t from = entities ? pkt->sections_offset : 0u; // From where on nothing is in the buffer yet
    uint32_t at = pkt->sections_offset;
    for (uint32_t s = 0; s < pkt->section_count; s++) {
        at = align8_u32(at);
        const uint32_t end = at + PURR_PACKET_SECTION + load_u32(bytes + at + 16u);
        if (stamped_section(&had, bytes, at)) {
            memcpy(to + from, bytes + from, at - from);
            from = end;
        }
        at = end;
    }
    memcpy(to + from, bytes + from, pkt->size - from);
    if (entities) memcpy(to, bytes, PURR_PACKET_HEADER); // (Last: what the buffer had is read by its own header)
}

bool purr_view_diff_update(purr_view_diff *diff, const purr_view_packet *pkt)
{
    if (!diff) return false;
    const bool prev_had_ent_map = diff->curr_ent_map_built;
    diff->spawned_count = 0;
    diff->gone_count = 0;
    diff->curr_ent_map_built = false;
    diff->identity_rows = false;
    diff->entities_identical = false;

    // The previous packet's. Unknown until this one's are read, so a way out before that leaves nothing untrue.
    const uint64_t before = diff->newest_birth;
    diff->newest_birth = UINT64_MAX;

    // Shift previous <- current.
    diff->prev_pkt = diff->curr_pkt;
    diff->has_prev = diff->has_curr;
    const sec_map tmp_secs = diff->prev_secs;
    diff->prev_secs = diff->curr_secs;
    diff->curr_secs = tmp_secs;

    if (!pkt || !pkt->bytes) {
        diff->has_curr = false;
        diff->curr_pkt = (purr_view_packet){0};
        diff->hash_changed = false;
        if (diff->has_prev && diff->prev_pkt.entity_count > 0) {
            if (!ensure_entity_buf(&diff->gone, &diff->gone_cap, diff->prev_pkt.entity_count)) return false;
            for (uint32_t prow = 0; prow < diff->prev_pkt.entity_count; prow++) {
                read_entity_unchecked(&diff->prev_pkt, prow, &diff->gone[diff->gone_count++]);
            }
        }
        return true;
    }

    // Copy current packet into the inactive buffer slot (no malloc once warmed up).
    const uint32_t next_slot = diff->curr_slot ^ 1u;
    if (pkt->size > diff->buf_cap[next_slot]) {
        uint32_t grown = diff->buf_cap[next_slot] ? diff->buf_cap[next_slot] : 4096u;
        while (grown < pkt->size) {
            if (grown > UINT32_MAX / 2u) {
                grown = pkt->size;
                break;
            }
            grown *= 2u;
        }
        uint8_t *p = (uint8_t *)realloc(diff->buf[next_slot], grown);
        if (!p) return false;
        diff->buf[next_slot] = p;
        diff->buf_cap[next_slot] = grown;
    }
    copy_packet(diff->buf[next_slot], stamped_of(diff->buf[next_slot], diff->buf_size[next_slot]), pkt);
    diff->buf_size[next_slot] = pkt->size;
    diff->curr_slot = next_slot;
    diff->curr_pkt = *pkt;
    diff->curr_pkt.bytes = diff->buf[next_slot];
    diff->has_curr = true;
    diff->hash_changed = diff->has_prev && (diff->curr_pkt.game_hash != diff->prev_pkt.game_hash);

    // Index current sections in O(section_count).
    if (!sec_map_reset(&diff->curr_secs, diff->curr_pkt.section_count)) return false;
    purr_view_section_iter sit;
    purr_view_section_iter_begin(&sit, &diff->curr_pkt);
    purr_view_section sec;
    while (purr_view_section_iter_next(&sit, &sec)) {
        sec_map_put(&diff->curr_secs, &sec);
    }

    const uint32_t curr_count = diff->curr_pkt.entity_count;
    const uint32_t prev_count = diff->has_prev ? diff->prev_pkt.entity_count : 0u;
    if (diff->has_prev && !diff->hash_changed && curr_count == prev_count) {
        const size_t ent_bytes = (size_t)curr_count * PURR_PACKET_ENTITY;
        const stamped had = stamped_of(diff->prev_pkt.bytes, diff->prev_pkt.size);
        if (ent_bytes == 0u || stamped_entities(&had, diff->curr_pkt.bytes)
            || memcmp(diff->curr_pkt.bytes + PURR_PACKET_HEADER, diff->prev_pkt.bytes + PURR_PACKET_HEADER, ent_bytes)
                   == 0) {
            diff->identity_rows = true;
            diff->entities_identical = true;
            diff->curr_ent_map_built = prev_had_ent_map;
            diff->newest_birth = before;
            return true;
        }
    }

    if (!ensure_u32_buf(&diff->prev_row_of_curr, &diff->prev_row_cap, curr_count)
        || !ensure_u32_buf(&diff->spawned, &diff->spawned_cap, curr_count)
        || !ensure_u32_buf(&diff->curr_row_of_prev, &diff->curr_row_cap, prev_count)
        || !ensure_entity_buf(&diff->gone, &diff->gone_cap, prev_count)) {
        return false;
    }

    if (prev_count > 0) {
        memset(diff->curr_row_of_prev, 0xFF, (size_t)prev_count * sizeof(uint32_t)); // PURR_PACKET_NONE
    }

    // Rows keep their order from a packet to the next, but for the few that came, left or changed archetype. So each is
    // looked for from just after the last one found, and the table of all the previous rows is made only for one that
    // isn't there and may have been elsewhere.
    const bool known = diff->has_prev && !diff->hash_changed;
    const uint8_t *curr_rows = diff->curr_pkt.bytes + PURR_PACKET_HEADER;
    const uint8_t *prev_rows = known ? diff->prev_pkt.bytes + PURR_PACKET_HEADER : NULL;
    uint64_t newest_birth = 0u;
    uint32_t next = 0u;
    uint32_t one_by_one = 0u; // The rows before it are looked at each by itself
    bool prev_map_built = false;
    bool all_identity = known && curr_count == prev_count;
    for (uint32_t row = 0; row < curr_count; row++) {
        const uint8_t *ce = curr_rows + (size_t)row * PURR_PACKET_ENTITY;
        while (known && row >= one_by_one) {
            if (curr_count - row < ROWS_BLOCK || prev_count - next < ROWS_BLOCK
                || memcmp(ce, prev_rows + (size_t)next * PURR_PACKET_ENTITY, (size_t)ROWS_BLOCK * PURR_PACKET_ENTITY) != 0) {
                one_by_one = row + ROWS_BLOCK;
                break;
            }
            for (uint32_t i = 0; i < ROWS_BLOCK; i++) diff->prev_row_of_curr[row + i] = next + i;
            for (uint32_t i = 0; i < ROWS_BLOCK; i++) diff->curr_row_of_prev[next + i] = row + i;
            for (uint32_t i = 0; i < ROWS_BLOCK; i++) {
                const uint64_t birth = load_u64(ce + (size_t)i * PURR_PACKET_ENTITY);
                newest_birth = birth > newest_birth ? birth : newest_birth;
            }
            if (next != row) all_identity = false;
            row += ROWS_BLOCK;
            next += ROWS_BLOCK;
            ce += (size_t)ROWS_BLOCK * PURR_PACKET_ENTITY;
        }
        if (row == curr_count) break;
        const uint64_t birth = load_u64(ce);
        if (birth > newest_birth) newest_birth = birth;
        uint32_t prow = PURR_PACKET_NONE;
        if (known && birth <= before) {
            const uint32_t end = prev_count - next > ROWS_AHEAD ? next + ROWS_AHEAD : prev_count;
            for (uint32_t at = next; at < end; at++) {
                if (same_entity_key(ce, prev_rows + (size_t)at * PURR_PACKET_ENTITY)) {
                    prow = at;
                    break;
                }
            }
            if (prow == PURR_PACKET_NONE) {
                if (!prev_map_built) {
                    if (!build_entity_map(&diff->prev_ent_map, &diff->prev_pkt)) return false;
                    prev_map_built = true;
                }
                prow = ent_map_find(&diff->prev_ent_map, load_u64(ce), load_u64(ce + 8u),
                                    (load_u32(ce + 16u) & PURR_VIEW_ENTITY_LOCAL) != 0u);
            }
            if (prow != PURR_PACKET_NONE) next = prow + 1u;
        }
        diff->prev_row_of_curr[row] = prow;
        if (prow == PURR_PACKET_NONE) {
            diff->spawned[diff->spawned_count++] = row;
            all_identity = false;
        } else {
            diff->curr_row_of_prev[prow] = row;
            if (prow != row) all_identity = false;
        }
    }
    diff->newest_birth = newest_birth;

    if (all_identity) {
        diff->identity_rows = true;
        diff->curr_ent_map_built = prev_had_ent_map;
    } else if (diff->has_prev) {
        for (uint32_t prow = 0; prow < prev_count; prow++) {
            if (diff->hash_changed || diff->curr_row_of_prev[prow] == PURR_PACKET_NONE) {
                read_entity_unchecked(&diff->prev_pkt, prow, &diff->gone[diff->gone_count++]);
            }
        }
    }

    return true;
}

const purr_view_packet *purr_view_diff_packet(const purr_view_diff *diff)
{
    return diff && diff->has_curr ? &diff->curr_pkt : NULL;
}

bool purr_view_diff_same_entities(const purr_view_diff *diff)
{
    return diff && diff->entities_identical;
}

const uint32_t *purr_view_diff_spawned(const purr_view_diff *diff, uint32_t *out_count)
{
    if (out_count) *out_count = diff ? diff->spawned_count : 0u;
    return diff ? diff->spawned : NULL;
}

const purr_view_entity *purr_view_diff_gone(const purr_view_diff *diff, uint32_t *out_count)
{
    if (out_count) *out_count = diff ? diff->gone_count : 0u;
    return diff ? diff->gone : NULL;
}

uint32_t purr_view_diff_prev_row(const purr_view_diff *diff, const uint32_t curr_row)
{
    if (!diff || !diff->has_curr || curr_row >= diff->curr_pkt.entity_count) return PURR_PACKET_NONE;
    return diff->identity_rows ? curr_row : diff->prev_row_of_curr[curr_row];
}

uint32_t purr_view_diff_find_entity(purr_view_diff *diff, const uint64_t birth, const uint64_t lineage, const bool is_local)
{
    if (!diff || !diff->has_curr || diff->curr_pkt.entity_count == 0) return PURR_PACKET_NONE;
    if (!diff->curr_ent_map_built) {
        if (!build_entity_map(&diff->curr_ent_map, &diff->curr_pkt)) return PURR_PACKET_NONE;
        diff->curr_ent_map_built = true;
    }
    return ent_map_find(&diff->curr_ent_map, birth, lineage, is_local);
}

bool purr_view_diff_entity_changed(const purr_view_diff *diff, const uint32_t curr_row, bool *out_parent_changed,
                                   bool *out_flags_changed)
{
    if (out_parent_changed) *out_parent_changed = false;
    if (out_flags_changed) *out_flags_changed = false;
    if (!diff || !diff->has_curr || curr_row >= diff->curr_pkt.entity_count) return false;
    if (diff->entities_identical) return false;
    const uint32_t prow = diff->identity_rows ? curr_row : diff->prev_row_of_curr[curr_row];
    if (prow == PURR_PACKET_NONE) {
        if (out_parent_changed) *out_parent_changed = true;
        if (out_flags_changed) *out_flags_changed = true;
        return true;
    }
    purr_view_entity ce, pe;
    read_entity_unchecked(&diff->curr_pkt, curr_row, &ce);
    read_entity_unchecked(&diff->prev_pkt, prow, &pe);

    bool parent_same = false;
    if (ce.parent == PURR_PACKET_NONE && pe.parent == PURR_PACKET_NONE) {
        parent_same = true;
    } else if (ce.parent != PURR_PACKET_NONE && pe.parent != PURR_PACKET_NONE) {
        const uint32_t prev_parent = diff->identity_rows ? ce.parent : diff->prev_row_of_curr[ce.parent];
        parent_same = prev_parent == pe.parent;
    }
    const bool parent_changed = !parent_same;
    const bool flags_changed = ce.flags != pe.flags;
    if (out_parent_changed) *out_parent_changed = parent_changed;
    if (out_flags_changed) *out_flags_changed = flags_changed;
    return parent_changed || flags_changed;
}

bool purr_view_diff_section(const purr_view_diff *diff, const purr_packet_kind kind, const uint32_t type_id,
                            purr_view_section *out)
{
    if (!diff || !diff->has_curr) return false;
    return sec_map_find(&diff->curr_secs, kind, type_id, out);
}

// Two values being compared, and what's left to compare of what's in them: objects each in the one before go as deep as there
// are of them, and a call in a call doesn't
typedef struct compared_entry {
    const purr_view_shape *shape;
    purr_view_bytes curr, prev;
} compared_entry;

typedef struct compared {
    const purr_view_diff *diff;
    compared_entry *left;
    uint32_t count, cap;
    bool alone; // One field of its component, which may have what another has first (purr_packet_hold)...
    purr_packet_pairs pairs; // ...so which of them it is, by what it was compared with
} compared;

#define COMPARED_DEEP 64u

static bool type_equal(compared *c, uint32_t type, const uint8_t *curr_val, const uint8_t *prev_val, uint32_t size, uint32_t depth);
static bool shape_equal(compared *c, const purr_view_shape *s, const uint8_t *curr_val, const uint8_t *prev_val, uint32_t depth);

// The entries two handles name, where they're of one size. None, where each is of what its value has in it already, and both
// are the same of those (purr_packet_hold)
static inline bool entries_alike(const purr_view_diff *diff, const uint8_t *curr_val, const uint8_t *prev_val, purr_view_bytes *curr,
                                 purr_view_bytes *prev)
{
    if ((load_u32(curr_val) | load_u32(prev_val)) & PURR_PACKET_AGAIN) {
        *curr = *prev = (purr_view_bytes){NULL, 0};
        return load_u32(curr_val) & load_u32(prev_val) & PURR_PACKET_AGAIN && load_u32(curr_val + 4) == load_u32(prev_val + 4);
    }
    return string_entry(&diff->curr_pkt, load_u32(curr_val), curr) && string_entry(&diff->prev_pkt, load_u32(prev_val), prev)
        && curr->size == prev->size;
}

// ...by what each is in this field alone
static bool entries_paired(compared *c, const uint8_t *curr_val, const uint8_t *prev_val, purr_view_bytes *curr, purr_view_bytes *prev)
{
    bool first;
    const uint32_t now = load_u32(curr_val), before = load_u32(prev_val);
    *curr = *prev = (purr_view_bytes){NULL, 0};
    if (!purr_packet_pair(&c->pairs, now, before, &first)) return false;
    return !first || (string_entry(&c->diff->curr_pkt, now & ~PURR_PACKET_AGAIN, curr) && string_entry(&c->diff->prev_pkt, before & ~PURR_PACKET_AGAIN, prev)
                      && curr->size == prev->size);
}

static bool each_equal(compared *c, const purr_view_shape *s, const uint8_t *curr_val, const uint8_t *prev_val,
                       const uint32_t count, const uint32_t depth)
{
    if (!s->handles) return memcmp(curr_val, prev_val, (size_t)count * s->size) == 0;
    const uint32_t stride = s->size;
    if (s->kind == PURR_SHAPE_TEXT) { // The most there are of: each looked up and compared here
        for (uint32_t i = 0; i < count; i++, curr_val += stride, prev_val += stride) {
            purr_view_bytes curr, prev;
            if (!entries_alike(c->diff, curr_val, prev_val, &curr, &prev)) return false;
            if (curr.size != 0u && memcmp(curr.data, prev.data, curr.size) != 0) return false;
        }
        return true;
    }
    for (uint32_t i = 0; i < count; i++, curr_val += stride, prev_val += stride) {
        if (!shape_equal(c, s, curr_val, prev_val, depth)) return false;
    }
    return true;
}

// Whether two entries of a map's layout (PURR_SHAPE_MAP) say the same
static bool map_equal(compared *c, const purr_view_shape *s, const purr_view_bytes *curr, const purr_view_bytes *prev,
                      const uint32_t depth)
{
    if (curr->size < 8u || load_u32(curr->data) != load_u32(prev->data)) return false;
    const uint32_t count = load_u32(curr->data);
    const uint64_t values = 8u + (((uint64_t)count * s->item->size + 7u) & ~7ull);
    if (values > curr->size || (s->value && (uint64_t)count * s->value->size > curr->size - values)) return false;
    return each_equal(c, s->item, curr->data + 8, prev->data + 8, count, depth)
        && (!s->value || each_equal(c, s->value, curr->data + values, prev->data + values, count, depth));
}

static bool entry_equal(compared *c, const purr_view_shape *s, const purr_view_bytes *curr, const purr_view_bytes *prev, const uint32_t depth)
{
    if (s->kind == PURR_SHAPE_MAP || s->kind == PURR_SHAPE_SET) return map_equal(c, s, curr, prev, depth);
    return s->kind == PURR_SHAPE_LIST && curr->size % s->item->size == 0u
        && each_equal(c, s->item, curr->data, prev->data, curr->size / s->item->size, depth);
}

static bool entry_left(compared *c, const purr_view_shape *s, const purr_view_bytes *curr, const purr_view_bytes *prev)
{
    if (c->count == c->cap) {
        const uint32_t grown = c->cap ? c->cap * 2u : 16u;
        compared_entry *const more = realloc(c->left, (size_t)grown * sizeof *more);
        if (!more) return false;
        c->left = more;
        c->cap = grown;
    }
    c->left[c->count++] = (compared_entry){s, *curr, *prev};
    return true;
}

// Whether two values say the same, whatever the handles in them are, as far as they're compared yet (compared_ended)
static bool shape_equal(compared *c, const purr_view_shape *s, const uint8_t *curr_val, const uint8_t *prev_val, const uint32_t depth)
{
    if (!s->handles) return memcmp(curr_val, prev_val, s->size) == 0;
    if (s->kind == PURR_SHAPE_STRUCT || s->kind == PURR_SHAPE_OPTIONAL) return type_equal(c, (uint32_t)s->ref, curr_val, prev_val, s->size, depth + 1u);
    if (s->kind == PURR_SHAPE_ARRAY) return each_equal(c, s->item, curr_val, prev_val, s->count, depth + 1u);
    purr_view_bytes curr, prev;
    if (!(c->alone && s->nests ? entries_paired(c, curr_val, prev_val, &curr, &prev) : entries_alike(c->diff, curr_val, prev_val, &curr, &prev))) return false;
    if (curr.size == 0u) return true;
    if (!s->nests) return memcmp(curr.data, prev.data, curr.size) == 0;
    return depth > COMPARED_DEEP ? entry_left(c, s, &curr, &prev) : entry_equal(c, s, &curr, &prev, depth + 1u);
}

static bool field_equal(compared *c, const purr_view_field *f, const uint8_t *curr_val, const uint8_t *prev_val, const uint32_t size,
                        const uint32_t depth)
{
    return f->offset <= size && f->size <= size - f->offset
        && shape_equal(c, f->shape, curr_val + f->offset, prev_val + f->offset, depth);
}

static bool type_equal(compared *c, const uint32_t type, const uint8_t *curr_val, const uint8_t *prev_val, const uint32_t size,
                       const uint32_t depth)
{
    const purr_view_type *t = &c->diff->schema->types[type];
    if (!t->has_strings) return size == 0u || memcmp(curr_val, prev_val, size) == 0;
    for (uint32_t i = 0; i < t->field_count; i++)
        if (!field_equal(c, &t->fields[i], curr_val, prev_val, size, depth)) return false;
    return true;
}

// ...and whether they do in the end, `equal` what was found
static bool compared_ended(compared *c, bool equal)
{
    while (equal && c->count) {
        const compared_entry one = c->left[--c->count];
        equal = entry_equal(c, one.shape, &one.curr, &one.prev, 0u);
    }
    free(c->left);
    purr_packet_pairs_free(&c->pairs);
    return equal;
}

static bool row_values_equal(const purr_view_diff *diff, const uint32_t type_id, const uint8_t *curr_val,
                             const uint32_t curr_stride, const uint8_t *prev_val, const uint32_t prev_stride)
{
    if (curr_stride != prev_stride) return false;
    const purr_view_type *t = diff->schema ? purr_view_schema_type(diff->schema, type_id) : NULL;
    if (!t || !t->has_strings) return curr_stride == 0u || memcmp(curr_val, prev_val, curr_stride) == 0;
    compared c = {.diff = diff};
    return compared_ended(&c, type_equal(&c, type_id, curr_val, prev_val, curr_stride, 0u));
}

static bool ensure_row_diff_scratch(purr_view_diff *diff)
{
    const uint32_t curr_n = diff->has_curr ? diff->curr_pkt.entity_count : 0u;
    const uint32_t prev_n = diff->has_prev ? diff->prev_pkt.entity_count : 0u;
    if (curr_n > diff->curr_seen_cap) {
        const uint32_t grown = next_pow2_u32(curr_n);
        uint32_t *p = (uint32_t *)calloc(grown, sizeof *p);
        if (!p) return false;
        free(diff->curr_seen_gen);
        diff->curr_seen_gen = p;
        diff->curr_seen_cap = grown;
        diff->curr_seen_cur = 0u;
    }
    if (prev_n > diff->prev_sec_cap) {
        const uint32_t grown = next_pow2_u32(prev_n);
        uint32_t *idx = (uint32_t *)calloc(grown, sizeof *idx);
        uint32_t *gen = (uint32_t *)calloc(grown, sizeof *gen);
        if (!idx || !gen) {
            free(idx);
            free(gen);
            return false;
        }
        free(diff->prev_sec_row_idx);
        free(diff->prev_sec_row_gen);
        diff->prev_sec_row_idx = idx;
        diff->prev_sec_row_gen = gen;
        diff->prev_sec_cap = grown;
        diff->prev_sec_gen = 0u;
    }
    return true;
}

void purr_view_diff_rows_begin(purr_view_row_iter *it, purr_view_diff *diff, const purr_packet_kind kind,
                               const uint32_t type_id)
{
    if (!it) return;
    *it = (purr_view_row_iter){0};
    if (!diff || (kind != PURR_PACKET_COMPONENT && kind != PURR_PACKET_COMPONENT_LOCAL)) return;
    if (!ensure_row_diff_scratch(diff)) return;

    it->diff = diff;
    it->type_id = type_id;
    it->has_curr = diff->has_curr && sec_map_find(&diff->curr_secs, kind, type_id, &it->curr_sec);
    it->has_prev = diff->has_prev && !diff->hash_changed && sec_map_find(&diff->prev_secs, kind, type_id, &it->prev_sec);

    if (diff->identity_rows && it->has_curr && it->has_prev && it->curr_sec.count == it->prev_sec.count
        && it->curr_sec.stride == it->prev_sec.stride && it->curr_sec.bytes == it->prev_sec.bytes) {
        const purr_view_type *t = diff->schema ? purr_view_schema_type(diff->schema, type_id) : NULL;
        const bool stamped = it->curr_sec.stamp != 0u && it->curr_sec.stamp == it->prev_sec.stamp;
        if ((!t || !t->has_strings)
            && (it->curr_sec.bytes == 0u || stamped || memcmp(it->curr_sec.rows, it->prev_sec.rows, it->curr_sec.bytes) == 0)) {
            it->scanning_removed = true;
            it->cursor = it->prev_sec.count;
            return;
        }
    }

    diff->curr_seen_cur++;
    if (diff->curr_seen_cur == 0u) {
        if (diff->curr_seen_gen) memset(diff->curr_seen_gen, 0, (size_t)diff->curr_seen_cap * sizeof(uint32_t));
        diff->curr_seen_cur = 1u;
    }
    it->mark_gen = diff->curr_seen_cur;
    const purr_view_type *type = diff->schema ? purr_view_schema_type(diff->schema, type_id) : NULL;
    it->by_bytes = it->has_curr && it->has_prev && it->curr_sec.stride == it->prev_sec.stride && !(type && type->has_strings);
    if (!it->by_bytes) it->one_by_one = UINT32_MAX;
    if (!it->has_curr && it->has_prev) it->scanning_removed = true;
}

static void build_prev_sec_index(purr_view_row_iter *it)
{
    purr_view_diff *diff = it->diff;
    diff->prev_sec_gen++;
    if (diff->prev_sec_gen == 0u) {
        if (diff->prev_sec_row_gen) memset(diff->prev_sec_row_gen, 0, (size_t)diff->prev_sec_cap * sizeof(uint32_t));
        diff->prev_sec_gen = 1u;
    }
    const uint32_t gen = diff->prev_sec_gen;
    for (uint32_t i = 0; i < it->prev_sec.count; i++) {
        const uint32_t prow = load_u32(it->prev_sec.rows + (size_t)i * 4u);
        if (prow < diff->prev_sec_cap) {
            diff->prev_sec_row_idx[prow] = i;
            diff->prev_sec_row_gen[prow] = gen;
        }
    }
    it->prev_index_built = true;
}

// Goes past the rows from here on that are in the order they were in and have the bytes they had.
static void pass_unchanged(purr_view_row_iter *it)
{
    const purr_view_diff *diff = it->diff;
    const uint32_t *map = diff->identity_rows ? NULL : diff->prev_row_of_curr;
    uint32_t *seen = diff->curr_seen_gen;
    const uint32_t mark = it->mark_gen, stride = it->curr_sec.stride;
    uint32_t at = it->cursor, was = at + it->prev_ahead;
    while (it->curr_sec.count - at >= ROWS_BLOCK && was <= it->prev_sec.count && it->prev_sec.count - was >= ROWS_BLOCK) {
        const uint8_t *rows = it->curr_sec.rows + (size_t)at * 4u, *prev_rows = it->prev_sec.rows + (size_t)was * 4u;
        uint32_t other = 0u;
        for (uint32_t i = 0; i < ROWS_BLOCK; i++) {
            const uint32_t erow = load_u32(rows + (size_t)i * 4u);
            seen[erow] = mark;
            other |= (map ? map[erow] : erow) ^ load_u32(prev_rows + (size_t)i * 4u);
        }
        if (other != 0u
            || memcmp(it->curr_sec.values + (size_t)at * stride, it->prev_sec.values + (size_t)was * stride,
                      (size_t)ROWS_BLOCK * stride)
                   != 0) {
            break;
        }
        at += ROWS_BLOCK;
        was += ROWS_BLOCK;
    }
    if (at != it->cursor || it->apart == 0u) it->apart = ROWS_BLOCK;
    else if (it->apart < ROWS_ONE_BY_ONE_MOST) it->apart *= 2u;
    it->cursor = at;
    it->one_by_one = at + it->apart;
}

// Where the previous section has the previous packet's row `prow`: from `at` a few places on, or anywhere. UINT32_MAX for
// nowhere.
static uint32_t find_prev_index(purr_view_row_iter *it, const uint32_t prow, uint32_t at)
{
    const uint32_t count = it->prev_sec.count;
    for (uint32_t looked = 0; looked < ROWS_AHEAD && at < count; looked++, at++) {
        if (load_u32(it->prev_sec.rows + (size_t)at * 4u) == prow) return at;
    }
    if (!it->prev_index_built) build_prev_sec_index(it);
    const purr_view_diff *diff = it->diff;
    if (prow < diff->prev_sec_cap && diff->prev_sec_row_gen[prow] == diff->prev_sec_gen) return diff->prev_sec_row_idx[prow];
    return UINT32_MAX;
}

bool purr_view_diff_rows_next(purr_view_row_iter *it, purr_view_row_delta *out)
{
    if (!it || !it->diff || !out) return false;
    purr_view_diff *diff = it->diff;

    if (!it->scanning_removed && it->has_curr) {
        while (it->cursor < it->curr_sec.count) {
            if (it->cursor >= it->one_by_one) {
                pass_unchanged(it);
                if (it->cursor == it->curr_sec.count) break;
            }
            const uint32_t i = it->cursor++;
            const uint32_t erow = load_u32(it->curr_sec.rows + (size_t)i * 4u);
            diff->curr_seen_gen[erow] = it->mark_gen;

            const uint8_t *curr_val = it->curr_sec.values + (size_t)i * it->curr_sec.stride;
            const uint32_t prow = diff->identity_rows ? erow : diff->prev_row_of_curr[erow];

            if (prow == PURR_PACKET_NONE || !it->has_prev) {
                it->prev_ahead--;
                purr_view_entity ce;
                read_entity_unchecked(&diff->curr_pkt, erow, &ce);
                *out = (purr_view_row_delta){
                    .change = PURR_VIEW_ROW_ADDED,
                    .entity_row = erow,
                    .prev_entity_row = prow,
                    .entity = {ce.birth, ce.lineage},
                    .is_local = (ce.flags & PURR_VIEW_ENTITY_LOCAL) != 0u,
                    .value = curr_val,
                    .prev_value = NULL,
                    .stride = it->curr_sec.stride,
                };
                return true;
            }

            // As the entities' rows are: in the order they were in, so just after the last one found.
            uint32_t prev_i = i + it->prev_ahead;
            if (prev_i >= it->prev_sec.count || load_u32(it->prev_sec.rows + (size_t)prev_i * 4u) != prow) {
                prev_i = find_prev_index(it, prow, prev_i);
                it->prev_ahead = prev_i != UINT32_MAX ? prev_i - i : it->prev_ahead - 1u;
            }

            if (prev_i == UINT32_MAX) {
                purr_view_entity ce;
                read_entity_unchecked(&diff->curr_pkt, erow, &ce);
                *out = (purr_view_row_delta){
                    .change = PURR_VIEW_ROW_ADDED,
                    .entity_row = erow,
                    .prev_entity_row = prow,
                    .entity = {ce.birth, ce.lineage},
                    .is_local = (ce.flags & PURR_VIEW_ENTITY_LOCAL) != 0u,
                    .value = curr_val,
                    .prev_value = NULL,
                    .stride = it->curr_sec.stride,
                };
                return true;
            }

            const uint8_t *prev_val = it->prev_sec.values + (size_t)prev_i * it->prev_sec.stride;
            if (it->by_bytes ? memcmp(curr_val, prev_val, it->curr_sec.stride) != 0
                             : !row_values_equal(diff, it->type_id, curr_val, it->curr_sec.stride, prev_val, it->prev_sec.stride)) {
                purr_view_entity ce;
                read_entity_unchecked(&diff->curr_pkt, erow, &ce);
                *out = (purr_view_row_delta){
                    .change = PURR_VIEW_ROW_MODIFIED,
                    .entity_row = erow,
                    .prev_entity_row = prow,
                    .entity = {ce.birth, ce.lineage},
                    .is_local = (ce.flags & PURR_VIEW_ENTITY_LOCAL) != 0u,
                    .value = curr_val,
                    .prev_value = prev_val,
                    .stride = it->curr_sec.stride,
                };
                return true;
            }
        }
        if (!it->has_prev) return false;
        it->scanning_removed = true;
        it->cursor = 0;
    }

    if (it->scanning_removed && it->has_prev) {
        while (it->cursor < it->prev_sec.count) {
            const uint32_t i = it->cursor++;
            const uint32_t prow = load_u32(it->prev_sec.rows + (size_t)i * 4u);
            const uint32_t crow = diff->has_curr ? (diff->identity_rows ? prow : diff->curr_row_of_prev[prow]) : PURR_PACKET_NONE;
            if (crow == PURR_PACKET_NONE || diff->curr_seen_gen[crow] != it->mark_gen) {
                purr_view_entity pe;
                read_entity_unchecked(&diff->prev_pkt, prow, &pe);
                *out = (purr_view_row_delta){
                    .change = PURR_VIEW_ROW_REMOVED,
                    .entity_row = crow,
                    .prev_entity_row = prow,
                    .entity = {pe.birth, pe.lineage},
                    .is_local = (pe.flags & PURR_VIEW_ENTITY_LOCAL) != 0u,
                    .value = NULL,
                    .prev_value = it->prev_sec.values + (size_t)i * it->prev_sec.stride,
                    .stride = it->prev_sec.stride,
                };
                return true;
            }
        }
    }

    return false;
}

bool purr_view_diff_singleton_changed(const purr_view_diff *diff, const purr_packet_kind kind, const uint32_t type_id,
                                      const uint8_t **out_value, uint32_t *out_size)
{
    if (out_value) *out_value = NULL;
    if (out_size) *out_size = 0;
    if (!diff || !diff->has_curr || (kind != PURR_PACKET_SINGLETON && kind != PURR_PACKET_SINGLETON_LOCAL)) return false;

    purr_view_section curr_sec;
    if (!sec_map_find(&diff->curr_secs, kind, type_id, &curr_sec) || curr_sec.count != 1u) return false;
    if (out_value) *out_value = curr_sec.values;
    if (out_size) *out_size = curr_sec.stride;

    if (!diff->has_prev || diff->hash_changed) return true;
    purr_view_section prev_sec;
    if (!sec_map_find(&diff->prev_secs, kind, type_id, &prev_sec) || prev_sec.count != 1u) return true;
    return !row_values_equal(diff, type_id, curr_sec.values, curr_sec.stride, prev_sec.values, prev_sec.stride);
}

const uint8_t *purr_view_diff_singleton_before(const purr_view_diff *diff, const purr_packet_kind kind, const uint32_t type_id,
                                               const uint32_t stride)
{
    purr_view_section prev;
    if (!diff || !diff->has_prev || diff->hash_changed || (kind != PURR_PACKET_SINGLETON && kind != PURR_PACKET_SINGLETON_LOCAL)) return NULL;
    return sec_map_find(&diff->prev_secs, kind, type_id, &prev) && prev.count == 1u && prev.stride == stride ? prev.values : NULL;
}

bool purr_view_diff_field_changed(const purr_view_diff *diff, const uint32_t type_id, const uint32_t field, const uint8_t *value,
                                  const uint8_t *prev_value, const uint32_t stride)
{
    const purr_view_type *t = diff && diff->schema ? purr_view_schema_type(diff->schema, type_id) : NULL;
    if (!t || field >= t->field_count || !value || !prev_value) return true;
    compared c = {.diff = diff, .alone = true};
    return !compared_ended(&c, field_equal(&c, &t->fields[field], value, prev_value, stride, 0u));
}

// ---------------------------------------------------------------------------
// Command payload encoder

static bool grow_bytes(uint8_t **buf, uint32_t *cap, const uint32_t need)
{
    if (need <= *cap) return true;
    uint32_t grown = *cap ? *cap : 256u;
    while (grown < need) {
        if (grown > UINT32_MAX / 2u) {
            grown = need;
            break;
        }
        grown *= 2u;
    }
    uint8_t *p = (uint8_t *)realloc(*buf, grown);
    if (!p) return false;
    *buf = p;
    *cap = grown;
    return true;
}

static bool begin_value(purr_view_command_builder *b, const purr_view_schema *schema, const uint32_t type_id, const bool change)
{
    if (!b) return false;
    b->schema = schema;
    b->type = NULL;
    b->entry_count = 0;
    b->tail_size = 0;
    b->out_size = 0;
    b->open_size = 0;
    b->partial = false;
    b->failed = true;

    const purr_view_type *t = purr_view_schema_type(schema, type_id);
    if (!t) return false;
    if (change ? t->kind != PURR_VIEW_TYPE_COMPONENT && t->kind != PURR_VIEW_TYPE_SINGLETON && t->kind != PURR_VIEW_TYPE_LOCAL
               : t->kind != PURR_VIEW_TYPE_COMMAND && t->kind != PURR_VIEW_TYPE_WORK && !input_type(schema, type_id)) {
        return false;
    }

    if (t->size > 0 && !grow_bytes(&b->value, &b->value_cap, t->size)) return false;
    if (t->size > 0) {
        if (t->defaults && t->defaults_size == t->size) memcpy(b->value, t->defaults, t->size);
        else memset(b->value, 0, t->size);
    }
    b->type = t;
    b->failed = false;
    return true;
}

bool purr_view_cmd_begin(purr_view_command_builder *b, const purr_view_schema *schema, const uint32_t type_id)
{
    return begin_value(b, schema, type_id, false);
}

bool purr_view_cmd_begin_change(purr_view_command_builder *b, const purr_view_schema *schema, const uint32_t type_id)
{
    return begin_value(b, schema, type_id, true);
}

bool purr_view_cmd_begin_named(purr_view_command_builder *b, const purr_view_schema *schema, const char *command_name)
{
    if (!b) return false;
    const purr_view_type *t = purr_view_schema_find_command(schema, command_name);
    if (!t) {
        b->schema = schema;
        b->type = NULL;
        b->failed = true;
        return false;
    }
    return purr_view_cmd_begin(b, schema, t->id);
}

void purr_view_cmd_free(purr_view_command_builder *b)
{
    if (!b) return;
    free(b->value);
    free(b->entries);
    free(b->tail);
    free(b->out);
    free(b->open);
    *b = (purr_view_command_builder){0};
}

static const purr_view_field *cmd_field(purr_view_command_builder *b, const uint32_t field_index)
{
    if (!b || b->failed || !b->type || field_index >= b->type->field_count) {
        if (b) b->failed = true;
        return NULL;
    }
    const purr_view_field *f = &b->type->fields[field_index];
    if ((uint64_t)f->offset + (uint64_t)f->size > (uint64_t)b->type->size) {
        b->failed = true;
        return NULL;
    }
    return f;
}

static bool cmd_find_index(purr_view_command_builder *b, const char *name, uint32_t *out_index)
{
    if (!b || b->failed || !b->type || !name) {
        if (b) b->failed = true;
        return false;
    }
    if (!purr_view_type_find_field(b->type, name, out_index)) {
        b->failed = true;
        return false;
    }
    return true;
}

static uint32_t cmd_append_tail(purr_view_command_builder *b, const void *bytes, const uint32_t len)
{
    if (len == 0u) return 0u;
    if (!bytes) {
        b->failed = true;
        return 0u;
    }
    const uint32_t aligned = align8_u32(b->tail_size);
    if ((uint64_t)aligned + (uint64_t)len > UINT32_MAX / 2u) {
        b->failed = true;
        return 0u;
    }
    const uint32_t next_size = aligned + len;
    if (!grow_bytes(&b->tail, &b->tail_cap, next_size)) {
        b->failed = true;
        return 0u;
    }
    if (aligned > b->tail_size) memset(b->tail + b->tail_size, 0, aligned - b->tail_size);
    memcpy(b->tail + aligned, bytes, len);
    b->tail_size = next_size;

    if (b->entry_count == b->entry_cap) {
        const uint32_t grown = b->entry_cap ? b->entry_cap * 2u : 16u;
        if (grown < b->entry_cap || grown > UINT32_MAX / 8u) {
            b->failed = true;
            return 0u;
        }
        uint32_t *p = (uint32_t *)realloc(b->entries, (size_t)grown * 2u * sizeof *p);
        if (!p) {
            b->failed = true;
            return 0u;
        }
        b->entries = p;
        b->entry_cap = grown;
    }
    b->entries[b->entry_count * 2u] = aligned;
    b->entries[b->entry_count * 2u + 1u] = len;
    return ++b->entry_count;
}

uint8_t *purr_view_cmd_value(purr_view_command_builder *b, uint32_t *out_size)
{
    if (out_size) *out_size = 0;
    if (!b || b->failed || !b->type) return NULL;
    if (out_size) *out_size = b->type->size;
    return b->value;
}

uint32_t purr_view_cmd_add_entry(purr_view_command_builder *b, const void *bytes, const uint32_t size)
{
    if (!b || b->failed || !b->type) return 0u;
    return cmd_append_tail(b, bytes, size);
}

static void cmd_write_handle(purr_view_command_builder *b, const purr_view_field *f, const uint32_t handle)
{
    memset(b->value + f->offset, 0, f->size);
    store_u32(b->value + f->offset, handle);
}

bool purr_view_cmd_set_bool_at(purr_view_command_builder *b, const uint32_t field_index, const bool v)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->kind != PURR_VIEW_FIELD_BOOL || f->size != 1u) {
        if (b) b->failed = true;
        return false;
    }
    b->value[f->offset] = v ? 1u : 0u;
    return true;
}

bool purr_view_cmd_set_u8_at(purr_view_command_builder *b, const uint32_t field_index, const uint8_t v)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->size != 1u || (f->kind != PURR_VIEW_FIELD_BYTE && f->kind != PURR_VIEW_FIELD_PLAIN)) {
        if (b) b->failed = true;
        return false;
    }
    b->value[f->offset] = v;
    return true;
}

bool purr_view_cmd_set_i32_at(purr_view_command_builder *b, const uint32_t field_index, const int32_t v)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->size != 4u
        || (f->kind != PURR_VIEW_FIELD_INT && f->kind != PURR_VIEW_FIELD_ENUM && f->kind != PURR_VIEW_FIELD_PLAIN)) {
        if (b) b->failed = true;
        return false;
    }
    memcpy(b->value + f->offset, &v, sizeof v);
    return true;
}

bool purr_view_cmd_set_u32_at(purr_view_command_builder *b, const uint32_t field_index, const uint32_t v)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->size != 4u
        || (f->kind != PURR_VIEW_FIELD_INT && f->kind != PURR_VIEW_FIELD_ENUM && f->kind != PURR_VIEW_FIELD_PLAIN)) {
        if (b) b->failed = true;
        return false;
    }
    memcpy(b->value + f->offset, &v, sizeof v);
    return true;
}

bool purr_view_cmd_set_i64_at(purr_view_command_builder *b, const uint32_t field_index, const int64_t v)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->size != 8u || (f->kind != PURR_VIEW_FIELD_LONG && f->kind != PURR_VIEW_FIELD_PLAIN)) {
        if (b) b->failed = true;
        return false;
    }
    memcpy(b->value + f->offset, &v, sizeof v);
    return true;
}

bool purr_view_cmd_set_u64_at(purr_view_command_builder *b, const uint32_t field_index, const uint64_t v)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->size != 8u || (f->kind != PURR_VIEW_FIELD_LONG && f->kind != PURR_VIEW_FIELD_PLAIN)) {
        if (b) b->failed = true;
        return false;
    }
    memcpy(b->value + f->offset, &v, sizeof v);
    return true;
}

bool purr_view_cmd_set_f32_at(purr_view_command_builder *b, const uint32_t field_index, const float v)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->size != 4u || f->kind != PURR_VIEW_FIELD_FLOAT || f->dim > 1u) {
        if (b) b->failed = true;
        return false;
    }
    memcpy(b->value + f->offset, &v, sizeof v);
    return true;
}

bool purr_view_cmd_set_f64_at(purr_view_command_builder *b, const uint32_t field_index, const double v)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->size != 8u || f->kind != PURR_VIEW_FIELD_DOUBLE || f->dim > 1u) {
        if (b) b->failed = true;
        return false;
    }
    memcpy(b->value + f->offset, &v, sizeof v);
    return true;
}

bool purr_view_cmd_set_float2_at(purr_view_command_builder *b, const uint32_t field_index, const purr_float2 v)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->size != 8u || f->kind != PURR_VIEW_FIELD_FLOAT || f->dim != 2u) {
        if (b) b->failed = true;
        return false;
    }
    const float raw[2] = {v.x, v.y};
    memcpy(b->value + f->offset, raw, sizeof raw);
    return true;
}

bool purr_view_cmd_set_float3_at(purr_view_command_builder *b, const uint32_t field_index, const purr_float3 v)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->size != 12u || f->kind != PURR_VIEW_FIELD_FLOAT || f->dim != 3u) {
        if (b) b->failed = true;
        return false;
    }
    const float raw[3] = {v.x, v.y, v.z};
    memcpy(b->value + f->offset, raw, sizeof raw);
    return true;
}

bool purr_view_cmd_set_float4_at(purr_view_command_builder *b, const uint32_t field_index, const purr_float4 v)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->size != 16u || (f->kind != PURR_VIEW_FIELD_FLOAT && f->kind != PURR_VIEW_FIELD_PLAIN)) {
        if (b) b->failed = true;
        return false;
    }
    const float raw[4] = {v.x, v.y, v.z, v.w};
    memcpy(b->value + f->offset, raw, sizeof raw);
    return true;
}

bool purr_view_cmd_set_quaternion_at(purr_view_command_builder *b, const uint32_t field_index, const purr_quaternion v)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->size != 16u || (f->kind != PURR_VIEW_FIELD_FLOAT && f->kind != PURR_VIEW_FIELD_PLAIN)) {
        if (b) b->failed = true;
        return false;
    }
    const float raw[4] = {v.value.x, v.value.y, v.value.z, v.value.w};
    memcpy(b->value + f->offset, raw, sizeof raw);
    return true;
}

bool purr_view_cmd_set_int2_at(purr_view_command_builder *b, const uint32_t field_index, const purr_int2 v)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->size != 8u || f->kind != PURR_VIEW_FIELD_INT || f->dim != 2u) {
        if (b) b->failed = true;
        return false;
    }
    const int32_t raw[2] = {v.x, v.y};
    memcpy(b->value + f->offset, raw, sizeof raw);
    return true;
}

bool purr_view_cmd_set_int3_at(purr_view_command_builder *b, const uint32_t field_index, const purr_int3 v)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->size != 12u || f->kind != PURR_VIEW_FIELD_INT || f->dim != 3u) {
        if (b) b->failed = true;
        return false;
    }
    const int32_t raw[3] = {v.x, v.y, v.z};
    memcpy(b->value + f->offset, raw, sizeof raw);
    return true;
}

bool purr_view_cmd_set_int4_at(purr_view_command_builder *b, const uint32_t field_index, const purr_int4 v)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->size != 16u || f->kind != PURR_VIEW_FIELD_INT || f->dim != 4u) {
        if (b) b->failed = true;
        return false;
    }
    const int32_t raw[4] = {v.x, v.y, v.z, v.w};
    memcpy(b->value + f->offset, raw, sizeof raw);
    return true;
}

bool purr_view_cmd_set_color_at(purr_view_command_builder *b, const uint32_t field_index, const purr_color v)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->size != 16u || (f->kind != PURR_VIEW_FIELD_FLOAT && f->kind != PURR_VIEW_FIELD_PLAIN)) {
        if (b) b->failed = true;
        return false;
    }
    const float raw[4] = {v.r, v.g, v.b, v.a};
    memcpy(b->value + f->offset, raw, sizeof raw);
    return true;
}

bool purr_view_cmd_set_entity_at(purr_view_command_builder *b, const uint32_t field_index, const purr_entity v)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->size != 16u || f->kind != PURR_VIEW_FIELD_ENTITY) {
        if (b) b->failed = true;
        return false;
    }
    const uint64_t raw[2] = {v.birth, v.lineage};
    memcpy(b->value + f->offset, raw, sizeof raw);
    return true;
}

bool purr_view_cmd_set_enum_at(purr_view_command_builder *b, const uint32_t field_index, const int32_t v)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->kind != PURR_VIEW_FIELD_ENUM) {
        if (b) b->failed = true;
        return false;
    }
    if (f->size == 4u) {
        memcpy(b->value + f->offset, &v, 4u);
    } else if (f->size == 2u) {
        const int16_t s = (int16_t)v;
        memcpy(b->value + f->offset, &s, 2u);
    } else if (f->size == 1u) {
        const uint8_t u = (uint8_t)v;
        b->value[f->offset] = u;
    } else {
        b->failed = true;
        return false;
    }
    return true;
}

bool purr_view_cmd_set_enum_name_at(purr_view_command_builder *b, const uint32_t field_index, const char *member_name)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->kind != PURR_VIEW_FIELD_ENUM || !member_name) {
        if (b) b->failed = true;
        return false;
    }
    const purr_view_enum *en = purr_view_schema_enum(b->schema, (uint32_t)f->ref);
    int32_t v = 0;
    if (!en || !purr_view_enum_value(en, member_name, &v)) {
        b->failed = true;
        return false;
    }
    return purr_view_cmd_set_enum_at(b, field_index, v);
}

bool purr_view_cmd_set_string_at(purr_view_command_builder *b, const uint32_t field_index, const char *utf8,
                                 const uint32_t byte_len)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->kind != PURR_VIEW_FIELD_TEXT || f->size < 4u) {
        if (b) b->failed = true;
        return false;
    }
    if (byte_len == 0u) {
        cmd_write_handle(b, f, 0u);
        return true;
    }
    if (!utf8 || byte_len > (uint32_t)INT32_MAX || !purr_utf8_valid(utf8, (int32_t)byte_len)) {
        b->failed = true;
        return false;
    }
    const uint32_t handle = cmd_append_tail(b, utf8, byte_len);
    if (b->failed) return false;
    cmd_write_handle(b, f, handle);
    return true;
}

bool purr_view_cmd_set_cstr_at(purr_view_command_builder *b, const uint32_t field_index, const char *cstr)
{
    if (!cstr) return purr_view_cmd_set_string_at(b, field_index, "", 0u);
    const size_t len = strlen(cstr);
    if (len > (size_t)INT32_MAX) {
        if (b) b->failed = true;
        return false;
    }
    return purr_view_cmd_set_string_at(b, field_index, cstr, (uint32_t)len);
}

bool purr_view_cmd_set_list_at(purr_view_command_builder *b, const uint32_t field_index, const void *elements,
                               const uint32_t count, const uint32_t element_size)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->kind != PURR_VIEW_FIELD_LIST || f->size < 4u || element_size == 0u
        || (f->element_size != 0u && f->element_size != element_size)) {
        if (b) b->failed = true;
        return false;
    }
    if (count == 0u) {
        cmd_write_handle(b, f, 0u);
        return true;
    }
    if (!elements || (uint64_t)count * (uint64_t)element_size > (uint64_t)INT32_MAX) {
        b->failed = true;
        return false;
    }
    const uint32_t byte_len = count * element_size;
    const uint32_t handle = cmd_append_tail(b, elements, byte_len);
    if (b->failed) return false;
    cmd_write_handle(b, f, handle);
    return true;
}

bool purr_view_cmd_set_bytes_at(purr_view_command_builder *b, const uint32_t field_index, const void *data,
                                const uint32_t size)
{
    const purr_view_field *f = cmd_field(b, field_index);
    if (!f || f->size != size || (size > 0u && !data)) {
        if (b) b->failed = true;
        return false;
    }
    if (size > 0u) memcpy(b->value + f->offset, data, size);
    return true;
}

bool purr_view_cmd_set_bool(purr_view_command_builder *b, const char *field_name, const bool v)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_bool_at(b, idx, v);
}

bool purr_view_cmd_set_u8(purr_view_command_builder *b, const char *field_name, const uint8_t v)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_u8_at(b, idx, v);
}

bool purr_view_cmd_set_i32(purr_view_command_builder *b, const char *field_name, const int32_t v)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_i32_at(b, idx, v);
}

bool purr_view_cmd_set_u32(purr_view_command_builder *b, const char *field_name, const uint32_t v)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_u32_at(b, idx, v);
}

bool purr_view_cmd_set_i64(purr_view_command_builder *b, const char *field_name, const int64_t v)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_i64_at(b, idx, v);
}

bool purr_view_cmd_set_u64(purr_view_command_builder *b, const char *field_name, const uint64_t v)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_u64_at(b, idx, v);
}

bool purr_view_cmd_set_f32(purr_view_command_builder *b, const char *field_name, const float v)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_f32_at(b, idx, v);
}

bool purr_view_cmd_set_f64(purr_view_command_builder *b, const char *field_name, const double v)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_f64_at(b, idx, v);
}

bool purr_view_cmd_set_float2(purr_view_command_builder *b, const char *field_name, const purr_float2 v)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_float2_at(b, idx, v);
}

bool purr_view_cmd_set_float3(purr_view_command_builder *b, const char *field_name, const purr_float3 v)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_float3_at(b, idx, v);
}

bool purr_view_cmd_set_float4(purr_view_command_builder *b, const char *field_name, const purr_float4 v)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_float4_at(b, idx, v);
}

bool purr_view_cmd_set_quaternion(purr_view_command_builder *b, const char *field_name, const purr_quaternion v)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_quaternion_at(b, idx, v);
}

bool purr_view_cmd_set_int2(purr_view_command_builder *b, const char *field_name, const purr_int2 v)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_int2_at(b, idx, v);
}

bool purr_view_cmd_set_int3(purr_view_command_builder *b, const char *field_name, const purr_int3 v)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_int3_at(b, idx, v);
}

bool purr_view_cmd_set_int4(purr_view_command_builder *b, const char *field_name, const purr_int4 v)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_int4_at(b, idx, v);
}

bool purr_view_cmd_set_color(purr_view_command_builder *b, const char *field_name, const purr_color v)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_color_at(b, idx, v);
}

bool purr_view_cmd_set_entity(purr_view_command_builder *b, const char *field_name, const purr_entity v)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_entity_at(b, idx, v);
}

bool purr_view_cmd_set_enum(purr_view_command_builder *b, const char *field_name, const int32_t v)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_enum_at(b, idx, v);
}

bool purr_view_cmd_set_enum_name(purr_view_command_builder *b, const char *field_name, const char *member_name)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_enum_name_at(b, idx, member_name);
}

bool purr_view_cmd_set_string(purr_view_command_builder *b, const char *field_name, const char *utf8,
                              const uint32_t byte_len)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_string_at(b, idx, utf8, byte_len);
}

bool purr_view_cmd_set_cstr(purr_view_command_builder *b, const char *field_name, const char *cstr)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_cstr_at(b, idx, cstr);
}

bool purr_view_cmd_set_list(purr_view_command_builder *b, const char *field_name, const void *elements,
                            const uint32_t count, const uint32_t element_size)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_list_at(b, idx, elements, count, element_size);
}

bool purr_view_cmd_set_bytes(purr_view_command_builder *b, const char *field_name, const void *data, const uint32_t size)
{
    uint32_t idx = 0;
    return cmd_find_index(b, field_name, &idx) && purr_view_cmd_set_bytes_at(b, idx, data, size);
}

bool purr_view_cmd_finish(purr_view_command_builder *b, const uint8_t **out_bytes, uint32_t *out_size)
{
    if (out_bytes) *out_bytes = NULL;
    if (out_size) *out_size = 0;
    if (!b || b->failed || b->partial || !b->type) return false;

    if (b->entry_count == 0u) {
        if (out_bytes) *out_bytes = b->value;
        if (out_size) *out_size = b->type->size;
        return true;
    }

    const uint64_t entry_bytes = (uint64_t)b->entry_count * 8u;
    const uint64_t total = (uint64_t)b->type->size + 4u + entry_bytes + (uint64_t)b->tail_size;
    if (total > UINT32_MAX / 2u || !grow_bytes(&b->out, &b->out_cap, (uint32_t)total)) {
        b->failed = true;
        return false;
    }
    uint8_t *p = b->out;
    if (b->type->size > 0u) memcpy(p, b->value, b->type->size);
    p += b->type->size;
    store_u32(p, b->entry_count);
    p += 4u;
    memcpy(p, b->entries, (size_t)entry_bytes);
    p += entry_bytes;
    if (b->tail_size > 0u) memcpy(p, b->tail, b->tail_size);
    b->out_size = (uint32_t)total;

    if (out_bytes) *out_bytes = b->out;
    if (out_size) *out_size = b->out_size;
    return true;
}

bool purr_view_cmd_finish_field(purr_view_command_builder *b, const uint32_t field_index, const uint8_t **out_bytes, uint32_t *out_size)
{
    const uint8_t *all = NULL;
    uint32_t size = 0;
    if (out_bytes) *out_bytes = NULL;
    if (out_size) *out_size = 0;
    if (!purr_view_cmd_finish(b, &all, &size) || field_index >= b->type->field_count) return false;
    const purr_view_field *f = &b->type->fields[field_index];
    const uint32_t after = size - b->type->size;
    const uint8_t *value = all + f->offset;
    if (after > 0u) { // Up against what follows the value, in the builder's own buffer
        uint8_t *at = b->out + b->type->size - f->size;
        memmove(at, value, f->size);
        value = at;
    }
    if (out_bytes) *out_bytes = value;
    if (out_size) *out_size = f->size + after;
    return true;
}

// ---------------------------------------------------------------------------
// A value written by its shape (purr_view_writer)

static bool write_failed(purr_view_writer *w, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

static bool write_failed(purr_view_writer *w, const char *fmt, ...)
{
    if (!w->why[0]) {
        va_list args;
        va_start(args, fmt);
        vsnprintf(w->why, sizeof w->why, fmt, args);
        va_end(args);
    }
    w->b->failed = true;
    w->shape = NULL;
    return false;
}

static void put_words(char *out, const size_t size, const char *fmt, ...) __attribute__((format(printf, 3, 4)));

// Onto the end of `out`, as much as there is room for
static void put_words(char *out, const size_t size, const char *fmt, ...)
{
    const size_t was = strlen(out);
    va_list args;
    va_start(args, fmt);
    vsnprintf(out + was, size - was, fmt, args);
    va_end(args);
}

// The value wanted next, from the field on: `load.crates[2].at`
static void write_path(const purr_view_writer *w, char *out, const size_t size)
{
    out[0] = '\0';
    put_words(out, size, "%s", w->field ? w->field->name : "");
    for (uint32_t i = 0; i < w->depth; i++) {
        const purr_view_write_frame *f = &w->frames[i];
        if (f->shape->kind == PURR_SHAPE_STRUCT) put_words(out, size, ".%s", w->b->schema->types[f->shape->ref].fields[f->next].name);
        else if (f->shape->kind == PURR_SHAPE_MAP) put_words(out, size, "[%u]'s %s", f->next / 2u, f->next % 2u ? "value" : "key");
        else put_words(out, size, "[%u]", f->next);
    }
}

static void write_label(const purr_view_writer *w, const purr_view_shape *shape, char *out, const size_t size)
{
    out[0] = '\0';
    if (w->label) w->label(w->user, shape, out, size);
    if (out[0]) return;
    const char *name = shape->type_name;
    snprintf(out, size, "%s %s", name[0] && strchr("aeioAEIO", name[0]) ? "an" : "a", name);
}

static bool write_unlike(purr_view_writer *w, const char *given)
{
    if (!w->shape) return w->why[0] ? false : write_failed(w, "%s was given more than it takes", w->subject);
    const purr_view_shape *shape = purr_view_write_next(w);
    char path[200], takes[160];
    write_path(w, path, sizeof path);
    write_label(w, shape, takes, sizeof takes);
    w->unlike = true;
    if (shape->kind == PURR_SHAPE_OTHER || shape->kind == PURR_SHAPE_GRID) {
        return write_failed(w, "%s takes %s for `%s`, which can't be given from here. Take %s in its place", w->subject, takes, path,
                            shape->kind == PURR_SHAPE_GRID ? "a list, and fill the grid from it," : "numbers, vectors, text, entities, or structs and lists of those");
    }
    return write_failed(w, "%s takes %s for `%s`, not %s", w->subject, takes, path, given);
}

static bool write_outside(purr_view_writer *w, const int64_t given, const int64_t least, const int64_t most)
{
    char path[200], takes[160];
    write_path(w, path, sizeof path);
    write_label(w, purr_view_write_next(w), takes, sizeof takes);
    return write_failed(w, "%s takes %s from %lld to %lld for `%s`, not %lld", w->subject, takes, (long long)least, (long long)most, path,
                        (long long)given);
}

static bool write_too_long(purr_view_writer *w)
{
    char path[200];
    write_path(w, path, sizeof path);
    return write_failed(w, "%s was given more for `%s` than one call can carry. Give it less", w->subject, path);
}

static uint8_t *write_place(const purr_view_writer *w, const bool open, const uint32_t at)
{
    return (open ? w->b->open : w->b->value) + at;
}

// The innermost struct's or container's next value is wanted
static void write_aim(purr_view_writer *w)
{
    const purr_view_write_frame *f = &w->frames[w->depth - 1u];
    const purr_view_shape *of = f->shape, *item = of->item;
    w->open = true;
    switch (of->kind) {
    case PURR_SHAPE_STRUCT: {
        const purr_view_field *field = &w->b->schema->types[of->ref].fields[f->next];
        w->shape = field->shape;
        w->at = f->at + field->offset;
        w->open = f->open;
        return;
    }
    case PURR_SHAPE_ARRAY:
        w->at = f->at + f->next * item->size;
        w->open = f->open;
        break;
    case PURR_SHAPE_LIST: w->at = f->block + f->next * item->size; break;
    case PURR_SHAPE_SET: w->at = f->block + 8u + f->next * item->size; break;
    default:
        w->at = f->block + 8u + f->next / 2u * item->size;
        if (f->next % 2u) {
            w->at = f->block + 8u + align8_u32(f->count / 2u * item->size) + f->next / 2u * of->value->size;
            item = of->value;
        }
        break;
    }
    w->shape = item;
}

static bool write_handle(purr_view_writer *w, const purr_view_shape *shape, const bool open, const uint32_t at, const void *bytes,
                         const uint32_t size)
{
    const uint32_t handle = cmd_append_tail(w->b, bytes, size);
    if (w->b->failed) return write_too_long(w);
    uint8_t *place = write_place(w, open, at);
    memset(place, 0, shape->size);
    store_u32(place, handle);
    return true;
}

// The value wanted is written: the next one is, after each of what it was the last of has ended
static bool write_done(purr_view_writer *w)
{
    while (w->depth) {
        purr_view_write_frame *f = &w->frames[w->depth - 1u];
        if (f->next + 1u < f->count) {
            f->next++;
            write_aim(w);
            return true;
        }
        if (f->shape->kind != PURR_SHAPE_STRUCT && f->shape->kind != PURR_SHAPE_ARRAY) {
            if (!write_handle(w, f->shape, f->open, f->at, w->b->open + f->block, w->b->open_size - f->block)) return false;
            w->b->open_size = f->block;
        }
        w->depth--;
    }
    w->shape = NULL;
    w->b->partial = false;
    return true;
}

// What is wanted, there being a value for it: a `T?`'s own, which has one from here on. NULL for nothing
static const purr_view_shape *write_into(purr_view_writer *w)
{
    while (w->shape && w->shape->kind == PURR_SHAPE_OPTIONAL) {
        const purr_view_type *t = &w->b->schema->types[w->shape->ref];
        uint8_t *place = write_place(w, w->open, w->at);
        memset(place, 0, w->shape->size);
        place[t->fields[1].offset] = 1u;
        w->at += t->fields[0].offset;
        w->shape = t->fields[0].shape;
    }
    return w->shape;
}

static bool write_whole(purr_view_writer *w, const void *bytes)
{
    const purr_view_shape *shape = write_into(w);
    memcpy(write_place(w, w->open, w->at), bytes, shape->size);
    return write_done(w);
}

void purr_view_write_begin(purr_view_writer *w, purr_view_command_builder *b, const char *subject, const purr_view_label label,
                           void *user)
{
    // Its frames are written as they're used
    w->b = b;
    w->subject = subject;
    w->label = label;
    w->user = user;
    w->field = NULL;
    w->shape = NULL;
    w->at = 0u;
    w->open = false;
    w->depth = 0u;
    w->unlike = false;
    w->why[0] = '\0';
    if (!b->type) write_failed(w, "%s isn't in the match", subject);
}

bool purr_view_write_field(purr_view_writer *w, const uint32_t field_index)
{
    if (w->why[0]) return false;
    if (w->shape) {
        char path[200];
        write_path(w, path, sizeof path);
        return write_failed(w, "%s was given nothing for `%s`", w->subject, path);
    }
    const purr_view_field *f = cmd_field(w->b, field_index);
    if (!f) return write_failed(w, "%s has no value %u", w->subject, (unsigned)field_index + 1u);
    w->field = f;
    w->shape = f->shape;
    w->at = f->offset;
    w->open = false;
    w->b->partial = true;
    return true;
}

const purr_view_shape *purr_view_write_next(const purr_view_writer *w)
{
    const purr_view_shape *shape = w->shape;
    while (shape && shape->kind == PURR_SHAPE_OPTIONAL) shape = shape->item;
    return shape;
}

const purr_view_field *purr_view_write_next_field(const purr_view_writer *w)
{
    if (!w->shape || !w->depth) return NULL;
    const purr_view_write_frame *f = &w->frames[w->depth - 1u];
    return f->shape->kind == PURR_SHAPE_STRUCT ? &w->b->schema->types[f->shape->ref].fields[f->next] : NULL;
}

bool purr_view_write_nothing(purr_view_writer *w)
{
    if (!w->shape) return write_unlike(w, "nothing");
    switch (w->shape->kind) {
    case PURR_SHAPE_OPTIONAL:
    case PURR_SHAPE_TEXT:
    case PURR_SHAPE_LIST:
    case PURR_SHAPE_MAP:
    case PURR_SHAPE_SET:
    case PURR_SHAPE_GRID:
    case PURR_SHAPE_ENTITY:
    case PURR_SHAPE_LOCAL_ENTITY:
    case PURR_SHAPE_PREFAB:
    case PURR_SHAPE_OBJECT: break;
    default: return write_unlike(w, "nothing");
    }
    memset(write_place(w, w->open, w->at), 0, w->shape->size);
    return write_done(w);
}

bool purr_view_write_bool(purr_view_writer *w, const bool v)
{
    const purr_view_shape *shape = purr_view_write_next(w);
    if (!shape || shape->kind != PURR_SHAPE_BOOL) return write_unlike(w, v ? "true" : "false");
    const uint8_t byte = v ? 1u : 0u;
    return write_whole(w, &byte);
}

bool purr_view_write_int(purr_view_writer *w, const int64_t v)
{
    const purr_view_shape *shape = purr_view_write_next(w);
    int64_t least = 0, most = -1;
    switch (shape ? shape->kind : PURR_SHAPE_OTHER) {
    case PURR_SHAPE_BYTE: most = UINT8_MAX; break;
    case PURR_SHAPE_CHAR: most = 0x10FFFF; break;
    case PURR_SHAPE_PLAYER: most = UINT32_MAX; break;
    case PURR_SHAPE_PREFAB: most = w->b->schema->prefab_count; break;
    case PURR_SHAPE_LONG:
    case PURR_SHAPE_OBJECT:
        least = INT64_MIN;
        most = INT64_MAX;
        break;
    case PURR_SHAPE_ENUM: // One kept in a byte or two (`enum Grip : byte`) has no negative numbers
        least = shape->size == 4u ? INT32_MIN : 0;
        most = shape->size == 4u ? INT32_MAX : shape->size == 2u ? UINT16_MAX : UINT8_MAX;
        break;
    case PURR_SHAPE_INT:
        if (shape->dim != 1u) break;
        least = INT32_MIN;
        most = INT32_MAX;
        break;
    case PURR_SHAPE_FLOAT:
    case PURR_SHAPE_DOUBLE:
        if (shape->dim == 1u) return purr_view_write_float(w, (double)v);
        break;
    default: break;
    }
    if (most < 0) {
        char given[32];
        snprintf(given, sizeof given, "%lld", (long long)v);
        return write_unlike(w, given);
    }
    if (v < least || v > most) return write_outside(w, v, least, most);
    const uint8_t v8 = (uint8_t)v;
    const uint16_t v16 = (uint16_t)v;
    const uint32_t v32 = (uint32_t)v;
    return write_whole(w, shape->size == 1u ? (const void *)&v8 : shape->size == 2u ? (const void *)&v16 : shape->size == 4u ? (const void *)&v32 : &v);
}

bool purr_view_write_float(purr_view_writer *w, const double v)
{
    const purr_view_shape *shape = purr_view_write_next(w);
    if (!shape || (shape->kind != PURR_SHAPE_FLOAT && shape->kind != PURR_SHAPE_DOUBLE) || shape->dim != 1u) {
        char given[48];
        snprintf(given, sizeof given, "the float %g", v);
        return write_unlike(w, given);
    }
    const float narrow = (float)v;
    return write_whole(w, shape->kind == PURR_SHAPE_FLOAT ? (const void *)&narrow : &v);
}

bool purr_view_write_text(purr_view_writer *w, const char *utf8, const uint64_t size)
{
    const purr_view_shape *shape = purr_view_write_next(w);
    if (!shape || shape->kind != PURR_SHAPE_TEXT) {
        char given[64];
        int32_t shown = size > 40u ? 40 : (int32_t)size;
        while (shown > 0 && !purr_utf8_valid(utf8, shown)) shown--; // Not half a letter
        snprintf(given, sizeof given, "the text \"%.*s%s\"", (int)shown, shown ? utf8 : "", (uint64_t)shown < size ? "..." : "");
        return write_unlike(w, given);
    }
    if (size > INT32_MAX) return write_too_long(w);
    if (size && !purr_utf8_valid(utf8, (int32_t)size)) {
        char path[200];
        write_path(w, path, sizeof path);
        return write_failed(w, "%s was given text for `%s` that isn't UTF-8", w->subject, path);
    }
    write_into(w);
    return write_handle(w, w->shape, w->open, w->at, utf8, (uint32_t)size) && write_done(w);
}

bool purr_view_write_entity(purr_view_writer *w, const purr_entity v)
{
    const purr_view_shape *shape = purr_view_write_next(w);
    if (!shape || (shape->kind != PURR_SHAPE_ENTITY && shape->kind != PURR_SHAPE_LOCAL_ENTITY)) return write_unlike(w, "an entity");
    const uint64_t raw[2] = {v.birth, v.lineage};
    return write_whole(w, raw);
}

// What a value of numbers is made of: ints, floats or doubles, and how many. 0 for one of nothing else
static uint32_t lanes_of(const purr_shape_kind kind, const uint32_t dim, purr_shape_kind *lane)
{
    *lane = PURR_SHAPE_FLOAT;
    switch (kind) {
    case PURR_SHAPE_INT:
    case PURR_SHAPE_DOUBLE: *lane = kind; return dim;
    case PURR_SHAPE_FLOAT: return dim;
    case PURR_SHAPE_QUATERNION:
    case PURR_SHAPE_COLOR:
    case PURR_SHAPE_RECT: return 4u;
    case PURR_SHAPE_DOUBLE_MATRIX: *lane = PURR_SHAPE_DOUBLE; return dim * dim;
    case PURR_SHAPE_MATRIX: return dim * dim;
    default: return 0u;
    }
}

static bool is_vector(const purr_shape_kind kind)
{
    return kind == PURR_SHAPE_INT || kind == PURR_SHAPE_FLOAT || kind == PURR_SHAPE_DOUBLE;
}

static bool is_matrix(const purr_shape_kind kind)
{
    return kind == PURR_SHAPE_MATRIX || kind == PURR_SHAPE_DOUBLE_MATRIX;
}

bool purr_view_write_lanes(purr_view_writer *w, const purr_shape_kind kind, const uint32_t dim, const void *lanes)
{
    const purr_view_shape *shape = purr_view_write_next(w);
    purr_shape_kind given, wanted;
    const uint32_t count = lanes_of(kind, dim, &given);
    if (shape && count && count <= 16u && shape->kind == kind && lanes_of(kind, shape->dim, &wanted) == count) return write_whole(w, lanes);
    const bool alike = shape && ((is_vector(kind) && is_vector(shape->kind) && shape->kind != PURR_SHAPE_INT)
                                 || (is_matrix(kind) && is_matrix(shape->kind)));
    if (!alike || shape->dim != dim) {
        static const char *const names[] = {[PURR_SHAPE_INT] = "int", [PURR_SHAPE_FLOAT] = "float", [PURR_SHAPE_DOUBLE] = "double",
                                            [PURR_SHAPE_QUATERNION] = "quaternion", [PURR_SHAPE_COLOR] = "Color",
                                            [PURR_SHAPE_RECT] = "Rect", [PURR_SHAPE_MATRIX] = "float",
                                            [PURR_SHAPE_DOUBLE_MATRIX] = "double"};
        char name[32], label[160];
        if (is_matrix(kind)) snprintf(name, sizeof name, "%s%ux%u", names[kind], (unsigned)dim, (unsigned)dim);
        else if (is_vector(kind) && dim > 1u) snprintf(name, sizeof name, "%s%u", names[kind], (unsigned)dim);
        else snprintf(name, sizeof name, "%s", count ? names[kind] : "value of another kind");
        const purr_view_shape what = {.kind = kind, .dim = dim, .ref = -1, .type_name = name};
        write_label(w, &what, label, sizeof label);
        return write_unlike(w, label);
    }
    lanes_of(shape->kind, shape->dim, &wanted);
    double wide[16];
    float narrow[16];
    for (uint32_t i = 0; i < count; i++) {
        int32_t whole = 0;
        float half = 0.0f;
        if (given == PURR_SHAPE_DOUBLE) memcpy(&wide[i], (const uint8_t *)lanes + (size_t)i * 8u, 8u);
        else if (given == PURR_SHAPE_FLOAT) memcpy(&half, (const uint8_t *)lanes + (size_t)i * 4u, 4u);
        else memcpy(&whole, (const uint8_t *)lanes + (size_t)i * 4u, 4u);
        if (given != PURR_SHAPE_DOUBLE) wide[i] = given == PURR_SHAPE_FLOAT ? (double)half : (double)whole;
        narrow[i] = (float)wide[i];
    }
    return write_whole(w, wanted == PURR_SHAPE_DOUBLE ? (const void *)wide : narrow);
}

// Whether any bytes of its size are a value of `shape`: not a bool's or a prefab's, nor what has bytes between its values
static bool is_plain(const purr_view_shape *shape)
{
    while (shape->kind == PURR_SHAPE_ARRAY) shape = shape->item;
    switch (shape->kind) {
    case PURR_SHAPE_OTHER:
    case PURR_SHAPE_BOOL:
    case PURR_SHAPE_PREFAB:
    case PURR_SHAPE_STRUCT:
    case PURR_SHAPE_OPTIONAL: return false;
    default: return !shape->handles;
    }
}

static bool write_unlike_bytes(purr_view_writer *w, const uint32_t size)
{
    char given[48];
    snprintf(given, sizeof given, "a value of %u byte%s", (unsigned)size, size == 1u ? "" : "s");
    return write_unlike(w, given);
}

bool purr_view_write_bytes(purr_view_writer *w, const void *bytes, const uint32_t size)
{
    const purr_view_shape *shape = purr_view_write_next(w);
    if (!shape || size != shape->size) return write_unlike_bytes(w, size);
    if (shape->kind == PURR_SHAPE_BOOL) return purr_view_write_bool(w, *(const uint8_t *)bytes != 0u);
    if (shape->kind == PURR_SHAPE_PREFAB) {
        uint32_t number = 0;
        memcpy(&number, bytes, size); // Little-endian, as every machine a game runs on is
        return purr_view_write_int(w, number);
    }
    return is_plain(shape) ? write_whole(w, bytes) : write_unlike_bytes(w, size);
}

static bool write_push(purr_view_writer *w, const uint32_t block, const uint32_t count)
{
    if (w->depth == PURR_VIEW_WRITE_DEPTH) {
        return write_failed(w, "%s takes values more than %d deep in one another in `%s`, which can't be given", w->subject,
                            PURR_VIEW_WRITE_DEPTH, w->field->name);
    }
    w->frames[w->depth++] = (purr_view_write_frame){.shape = w->shape, .at = w->at, .open = w->open, .block = block, .count = count};
    write_aim(w);
    return true;
}

// A container of `count` items, and as many values for a map
static bool write_container(purr_view_writer *w, const uint64_t count)
{
    const purr_view_shape *shape = write_into(w);
    if (!count) return purr_view_write_nothing(w);
    const bool list = shape->kind == PURR_SHAPE_LIST;
    if (count > INT32_MAX) return write_too_long(w);
    const uint64_t items = count * shape->item->size;
    const uint64_t total = list ? items : 8u + align8_u64(items) + (shape->value ? count * shape->value->size : 0u);
    const uint32_t block = align8_u32(w->b->open_size);
    if (total > INT32_MAX || total + block > INT32_MAX || !grow_bytes(&w->b->open, &w->b->open_cap, block + (uint32_t)total)) {
        return write_too_long(w);
    }
    memset(w->b->open + block, 0, (size_t)total);
    if (!list) store_u32(w->b->open + block, (uint32_t)count);
    w->b->open_size = block + (uint32_t)total;
    return write_push(w, block, (uint32_t)count * (shape->value ? 2u : 1u));
}

bool purr_view_write_items(purr_view_writer *w, const uint64_t count)
{
    const purr_view_shape *shape = purr_view_write_next(w);
    if (shape && (shape->kind == PURR_SHAPE_LIST || shape->kind == PURR_SHAPE_SET)) return write_container(w, count);
    if (shape && shape->kind == PURR_SHAPE_ARRAY && shape->count == count) {
        write_into(w);
        return write_push(w, 0u, shape->count);
    }
    char given[48];
    snprintf(given, sizeof given, "%llu value%s", (unsigned long long)count, count == 1u ? "" : "s");
    return write_unlike(w, given);
}

bool purr_view_write_pairs(purr_view_writer *w, const uint64_t count)
{
    const purr_view_shape *shape = purr_view_write_next(w);
    return shape && shape->kind == PURR_SHAPE_MAP ? write_container(w, count) : write_unlike(w, "keys and their values");
}

bool purr_view_write_struct(purr_view_writer *w)
{
    const purr_view_shape *shape = purr_view_write_next(w);
    if (!shape || shape->kind != PURR_SHAPE_STRUCT) return write_unlike(w, "a struct");
    write_into(w);
    const uint32_t fields = w->b->schema->types[shape->ref].field_count;
    return fields ? write_push(w, 0u, fields) : write_done(w);
}

bool purr_view_write_packed_bytes(purr_view_writer *w, const void *items, const uint32_t item_size, const uint64_t count)
{
    const purr_view_shape *shape = purr_view_write_next(w);
    if (count && shape && shape->kind == PURR_SHAPE_LIST && shape->item->size == item_size && is_plain(shape->item)) {
        if (count > INT32_MAX || count * item_size > INT32_MAX) return write_too_long(w);
        write_into(w);
        return write_handle(w, w->shape, w->open, w->at, items, (uint32_t)count * item_size) && write_done(w); // Copied once, to where it stays
    }
    if (!purr_view_write_items(w, count) || !count) return !w->why[0];
    if (w->shape->size == item_size && is_plain(w->shape)) { // Each at once, the last of them ending what holds them
        purr_view_write_frame *f = &w->frames[w->depth - 1u];
        memcpy(write_place(w, w->open, w->at), items, (size_t)count * item_size);
        f->next = f->count - 1u;
        return write_done(w);
    }
    for (uint64_t i = 0; i < count; i++)
        if (!purr_view_write_bytes(w, (const uint8_t *)items + (size_t)i * item_size, item_size)) return false;
    return true;
}

bool purr_view_write_packed(purr_view_writer *w, const purr_shape_kind kind, const uint32_t dim, const void *values, const uint64_t count)
{
    const purr_view_shape *shape = purr_view_write_next(w);
    const purr_view_shape *item = shape && (shape->kind == PURR_SHAPE_LIST || shape->kind == PURR_SHAPE_SET || shape->kind == PURR_SHAPE_ARRAY)
                                      ? shape->item : NULL;
    purr_shape_kind lane;
    const uint32_t lanes = lanes_of(kind, dim, &lane);
    const uint32_t size = lanes ? lanes * (lane == PURR_SHAPE_DOUBLE ? 8u : 4u) : kind == PURR_SHAPE_LONG ? 8u : 1u;
    const bool same = item && ((item->kind == kind && item->size == size)
                               || (item->kind == PURR_SHAPE_ENUM && item->size == size && dim <= 1u && (kind == PURR_SHAPE_INT || kind == PURR_SHAPE_BYTE)));
    if (same && kind != PURR_SHAPE_BOOL) return purr_view_write_packed_bytes(w, values, size, count);
    if (!purr_view_write_items(w, count)) return false;
    for (uint64_t i = 0; i < count; i++) {
        const uint8_t *at = (const uint8_t *)values + (size_t)i * size;
        bool ok;
        if (lanes == 1u && lane != PURR_SHAPE_INT) {
            double wide = 0.0;
            if (lane == PURR_SHAPE_DOUBLE) memcpy(&wide, at, 8u);
            else wide = (double)load_f32(at);
            ok = purr_view_write_float(w, wide);
        } else if (lanes > 1u) {
            ok = purr_view_write_lanes(w, kind, dim, at);
        } else if (kind == PURR_SHAPE_BOOL) {
            ok = purr_view_write_bool(w, *at != 0u);
        } else {
            ok = purr_view_write_int(w, kind == PURR_SHAPE_LONG ? (int64_t)load_u64(at) : lanes ? (int64_t)(int32_t)load_u32(at) : (int64_t)*at);
        }
        if (!ok) return false;
    }
    return true;
}

bool purr_view_write_refuse(purr_view_writer *w, const char *given)
{
    return write_unlike(w, given);
}

bool purr_view_write_missing(purr_view_writer *w)
{
    const purr_view_field *field = purr_view_write_next_field(w);
    if (!field) return write_unlike(w, "nothing");
    char path[200];
    write_path(w, path, sizeof path);
    return write_failed(w, "%s was given no `%s`: a `%s` needs each of its fields", w->subject, path,
                        w->frames[w->depth - 1u].shape->type_name);
}
