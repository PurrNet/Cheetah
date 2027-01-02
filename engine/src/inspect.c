#include "purr/inspect.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "inspect_value.h"
#include "purr/page.h"

// A field an editor can change: numbers and vectors of them, a Color (four floats), an enum's member, a bool. Never
// what's otherwise (text, lists, maps, entities: handles, which a write could point anywhere).
static bool editable(const purr_embed_shape *t)
{
    switch ((purr_shape_kind)t->kind) {
    case PURR_SHAPE_BOOL:
    case PURR_SHAPE_BYTE:
    case PURR_SHAPE_INT:
    case PURR_SHAPE_LONG:
    case PURR_SHAPE_FLOAT:
    case PURR_SHAPE_DOUBLE:
    case PURR_SHAPE_COLOR:
    case PURR_SHAPE_ENUM:
    case PURR_SHAPE_PREFAB:
        return true;
    default:
        return false;
    }
}

const purr_embed_shape *purr_inspect_field(const purr_layout *layout, const purr_shapes *shapes, int32_t type, uint32_t offset,
                                           const uint32_t size, const purr_layout_field **field)
{
    if (field) *field = NULL;
    if (!layout || size == 0 || size > PURR_INSPECT_BYTES) return NULL;
    // Down through the structs the place is in, as deep as types can go without one holding itself
    for (uint32_t depth = 0; depth < 64; depth++) {
        const uint16_t *of = purr_shapes_of(shapes, layout, type);
        if (!of) return NULL;
        const purr_layout_type *t = &layout->types[type];
        if (offset > t->size || size > t->size - offset) return NULL;
        uint32_t in = 0;
        while (in < t->field_count && !(offset >= t->fields[in].offset && offset - t->fields[in].offset < t->fields[in].size)) in++;
        if (in == t->field_count || t->fields[in].hidden) return NULL; // The engine's own, never a tool's
        const purr_embed_shape *held = purr_shape_at(shapes, of[in]);
        if (!held) return NULL;
        if (held->kind == PURR_SHAPE_STRUCT || held->kind == PURR_SHAPE_OPTIONAL) {
            offset -= t->fields[in].offset;
            type = held->ref;
            continue;
        }
        if (t->fields[in].offset != offset || held->size != size || !editable(held)) return NULL;
        if (field) *field = &t->fields[in];
        return held;
    }
    return NULL;
}

bool purr_inspect_writable(const purr_layout *layout, const purr_shapes *shapes, const int32_t type, const uint32_t offset, const void *bytes,
                           const uint32_t size)
{
    const purr_layout_field *f = NULL;
    const purr_embed_shape *t = purr_inspect_field(layout, shapes, type, offset, size, &f);
    if (!t || !bytes) return false;
    const uint8_t *b = bytes;
    switch ((purr_shape_kind)t->kind) {
    case PURR_SHAPE_BOOL:
        return b[0] <= 1u;
    case PURR_SHAPE_FLOAT:
    case PURR_SHAPE_COLOR:
        for (uint32_t i = 0; i + 4u <= size; i += 4u) {
            float v;
            memcpy(&v, b + i, 4);
            if (!isfinite(v)) return false;
        }
        return true;
    case PURR_SHAPE_DOUBLE:
        for (uint32_t i = 0; i + 8u <= size; i += 8u) {
            double v;
            memcpy(&v, b + i, 8);
            if (!isfinite(v)) return false;
        }
        return true;
    case PURR_SHAPE_ENUM:
    case PURR_SHAPE_PREFAB: {
        if (t->ref < 0 || (uint32_t)t->ref >= layout->enum_count) return false;
        // Stored as a byte or a ushort (unsigned), or an int; little-endian, as every target is
        if (size != 1 && size != 2 && size != 4) return false;
        int32_t v = 0;
        memcpy(&v, b, size);
        const purr_layout_enum *e = &layout->enums[t->ref];
        int32_t every = 0;
        for (uint32_t i = 0; i < e->member_count; i++) {
            if (e->members[i].value == v) return true;
            every |= e->members[i].value;
        }
        // A flags enum's: any of its members together, no bit that none of them has
        return f->kind == PURR_LAYOUT_FLAGS && (v & ~every) == 0;
    }
    default:
        return true;
    }
}

static uint32_t u32_at(const uint8_t *p, const uint32_t at)
{
    uint32_t v;
    memcpy(&v, p + at, sizeof v);
    return v;
}

uint32_t purr_packet_entities(const uint8_t *packet, const uint32_t size)
{
    if (!packet || size < PURR_PACKET_HEADER) return 0;
    const uint32_t n = u32_at(packet, 36);
    return n <= (size - PURR_PACKET_HEADER) / PURR_PACKET_ENTITY ? n : 0;
}

purr_entity purr_packet_entity(const uint8_t *packet, const uint32_t size, const uint32_t i, uint32_t *flags)
{
    if (flags) *flags = 0;
    if (i >= purr_packet_entities(packet, size)) return (purr_entity){0, 0};
    const uint8_t *row = packet + PURR_PACKET_HEADER + (size_t)i * PURR_PACKET_ENTITY;
    if (flags) *flags = u32_at(row, 16);
    return (purr_entity){(uint64_t)u32_at(row, 0) | (uint64_t)u32_at(row, 4) << 32,
                         (uint64_t)u32_at(row, 8) | (uint64_t)u32_at(row, 12) << 32};
}

bool purr_packet_next(const uint8_t *packet, const uint32_t size, uint32_t *at, purr_packet_part *out)
{
    if (!packet || size < PURR_PACKET_HEADER) return false;
    uint64_t place = *at ? *at : PURR_PACKET_HEADER + (uint64_t)purr_packet_entities(packet, size) * PURR_PACKET_ENTITY;
    place = (place + 7u) & ~7ull;
    if (place + PURR_PACKET_SECTION > size) return false;
    const uint32_t kind = u32_at(packet, (uint32_t)place), count = u32_at(packet, (uint32_t)place + 8u);
    const uint32_t stride = u32_at(packet, (uint32_t)place + 12u), bytes = u32_at(packet, (uint32_t)place + 16u);
    const uint64_t data = place + PURR_PACKET_SECTION;
    if (data + bytes > size) return false;
    const bool has_rows = kind == PURR_PACKET_COMPONENT || kind == PURR_PACKET_COMPONENT_LOCAL;
    const uint64_t row_bytes = has_rows ? ((uint64_t)count * 4u + 7u) & ~7ull : 0u;
    if (kind != PURR_PACKET_STRINGS && kind != PURR_PACKET_EVENTS && row_bytes + (uint64_t)count * stride > bytes) return false;
    *out = (purr_packet_part){kind, u32_at(packet, (uint32_t)place + 4u), count, stride,
                              has_rows ? (const uint32_t *)(const void *)(packet + data) : NULL, packet + data + row_bytes};
    *at = (uint32_t)(data + bytes);
    return true;
}

const uint8_t *purr_packet_text_of(const uint8_t *packet, const uint32_t size, const uint64_t handle, uint32_t *length)
{
    *length = 0;
    if (!handle) return NULL;
    uint32_t at = 0;
    purr_packet_part part;
    while (purr_packet_next(packet, size, &at, &part)) {
        if (part.kind != PURR_PACKET_STRINGS) continue;
        const uint8_t *entries = part.values;
        const uint64_t section_end = (uint64_t)at - (uint64_t)(entries - packet);
        if (handle > part.count || (uint64_t)part.count * 8u > section_end) return NULL;
        const uint64_t start = (uint64_t)part.count * 8u + u32_at(entries, (uint32_t)(handle - 1u) * 8u);
        const uint32_t n = u32_at(entries, (uint32_t)(handle - 1u) * 8u + 4u);
        if (start + n > section_end) return NULL;
        *length = n;
        return entries + start;
    }
    return NULL;
}

// ---------------------------------------------------------------------------
// Two packets of the match compared (purr_packet_diff)

typedef struct diff_out {
    char *out;
    size_t capacity, used;
    uint32_t max, count;
    const char *a_name, *b_name;
} diff_out;

static void diff_line(diff_out *d, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void diff_line(diff_out *d, const char *fmt, ...)
{
    if (d->count++ >= d->max || !d->out || d->used + 1u >= d->capacity) return;
    va_list args;
    va_start(args, fmt);
    const int n = vsnprintf(d->out + d->used, d->capacity - d->used, fmt, args);
    va_end(args);
    if (n > 0) d->used = d->used + (size_t)n < d->capacity ? d->used + (size_t)n : d->capacity - 1u;
}

// A value as a line has room for: its JSON, from a little before `differs` where that's further on than shown
#define SHOWN 120u
#define SHOWN_BEFORE 24u

static void show_value(const purr_writer *json, const uint32_t differs, char *s, const size_t n)
{
    uint32_t from = differs > SHOWN - SHOWN_BEFORE ? differs - SHOWN_BEFORE : 0u;
    while (from && from < json->size && (json->data[from] & 0xC0u) == 0x80u) from--; // Never from within a character
    const uint32_t left = json->size > from ? json->size - from : 0u;
    uint32_t shown = left < SHOWN ? left : SHOWN;
    while (shown < left && shown && (json->data[from + shown] & 0xC0u) == 0x80u) shown--;
    snprintf(s, n, "%s%.*s%s", from ? "..." : "", (int)shown, json->data ? (const char *)json->data + from : "", shown < left ? "..." : "");
}

// Each field of layout type `type` in `va` and `vb` that differs, by name below `path` (a struct's, field by field)
static void diff_fields(diff_out *d, const int32_t type, const uint8_t *va, const uint8_t *vb, const purr_inspect_source *a,
                        const purr_inspect_source *b, const char *path, const char *whose)
{
    const uint16_t *shapes = purr_shapes_of(a->shapes, a->layout, type);
    if (!shapes) return;
    const purr_layout_type *t = &a->layout->types[type];
    for (uint32_t i = 0; i < t->field_count; i++) {
        const purr_layout_field *f = &t->fields[i];
        const purr_embed_shape *held = purr_shape_at(a->shapes, shapes[i]);
        if (!held || f->offset + held->size > t->size) continue;
        const uint8_t *fa = va + f->offset, *fb = vb + f->offset;
        if (purr_inspect_same(a, b, held, fa, fb)) continue;
        char name[160];
        snprintf(name, sizeof name, "%s.%s", path, f->name);
        if (held->kind == PURR_SHAPE_STRUCT) {
            diff_fields(d, held->ref, fa, fb, a, b, name, whose);
            continue;
        }
        purr_writer ja = {.grows = true}, jb = {.grows = true};
        purr_inspect_value(&ja, a, held, fa);
        purr_inspect_value(&jb, b, held, fb);
        uint32_t differs = 0;
        while (differs < ja.size && differs < jb.size && ja.data[differs] == jb.data[differs]) differs++;
        char sa[SHOWN + 8u], sb[SHOWN + 8u];
        show_value(&ja, differs, sa, sizeof sa);
        show_value(&jb, differs, sb, sizeof sb);
        diff_line(d, "%s%s: %s (%s) vs %s (%s)\n", name, whose, sa, d->a_name, sb, d->b_name);
        free(ja.data);
        free(jb.data);
    }
}

// The packet's entities by their handle, to find one by it
typedef struct diff_entity {
    purr_entity entity;
    uint32_t place;
} diff_entity;

static int entity_order(const void *x, const void *y)
{
    const purr_entity *a = &((const diff_entity *)x)->entity, *b = &((const diff_entity *)y)->entity;
    if (a->birth != b->birth) return a->birth < b->birth ? -1 : 1;
    if (a->lineage != b->lineage) return a->lineage < b->lineage ? -1 : 1;
    return 0;
}

// The match's entities of a packet (none of the local world's), sorted: how many
static uint32_t entities_of(const uint8_t *packet, const uint32_t size, diff_entity **out)
{
    const uint32_t n = purr_packet_entities(packet, size);
    *out = purr_alloc_zeroed(n ? n : 1u, sizeof **out);
    uint32_t count = 0;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t flags = 0;
        const purr_entity e = purr_packet_entity(packet, size, i, &flags);
        if (!(flags & PURR_PACKET_LOCAL_ENTITY)) (*out)[count++] = (diff_entity){e, i};
    }
    qsort(*out, count, sizeof **out, entity_order);
    return count;
}

static const diff_entity *entity_find(const diff_entity *list, const uint32_t count, const purr_entity e)
{
    const diff_entity key = {e, 0};
    return bsearch(&key, list, count, sizeof key, entity_order);
}

// A section of `kind` and `type` in the packet, or false
static bool section_of(const uint8_t *packet, const uint32_t size, const uint32_t kind, const uint32_t type,
                       purr_packet_part *out)
{
    uint32_t at = 0;
    while (purr_packet_next(packet, size, &at, out)) {
        if (out->kind == kind && out->type == type) return true;
    }
    return false;
}

static const char *type_name(const purr_layout *layout, const uint32_t type)
{
    return type < layout->type_count ? layout->types[type].name : "?";
}

// One component's rows in `pa` that `pb` hasn't, or whose values differ; `flip` names the packets the other way
static void diff_rows(diff_out *d, const purr_packet_part *pa, const purr_packet_part *pb, const purr_inspect_source *a,
                      const purr_inspect_source *b, const diff_entity *in_b, const uint32_t b_count, const bool flip)
{
    // pb's rows by place among b's entities, to find a row by its entity
    const uint32_t b_entities = purr_packet_entities(b->packet, b->size);
    uint32_t *row_of = purr_alloc(sizeof(uint32_t) * (b_entities ? b_entities : 1u));
    memset(row_of, 0xFF, sizeof(uint32_t) * (b_entities ? b_entities : 1u));
    for (uint32_t i = 0; pb && i < pb->count; i++) {
        if (pb->rows[i] < b_entities) row_of[pb->rows[i]] = i;
    }
    const char *type = type_name(a->layout, pa->type);
    for (uint32_t i = 0; i < pa->count; i++) {
        uint32_t flags = 0;
        const purr_entity e = purr_packet_entity(a->packet, a->size, pa->rows[i], &flags);
        if (flags & PURR_PACKET_LOCAL_ENTITY) continue;
        const diff_entity *there = entity_find(in_b, b_count, e);
        const uint32_t row = there ? row_of[there->place] : UINT32_MAX;
        if (row == UINT32_MAX) {
            if (there) // An entity only one has is said once, with the entities
                diff_line(d, "%s of entity %llu/%llu: in %s, not in %s\n", type, (unsigned long long)e.birth,
                          (unsigned long long)e.lineage, flip ? d->b_name : d->a_name, flip ? d->a_name : d->b_name);
            continue;
        }
        if (flip) continue; // Values are compared once, the first way
        const uint8_t *va = pa->values + (size_t)i * pa->stride, *vb = pb->values + (size_t)row * pb->stride;
        if (pa->stride != pb->stride) continue;
        char whose[64];
        snprintf(whose, sizeof whose, " of entity %llu/%llu", (unsigned long long)e.birth, (unsigned long long)e.lineage);
        diff_fields(d, (int32_t)pa->type, va, vb, a, b, type, whose);
    }
    free(row_of);
}

uint32_t purr_packet_diff(const purr_layout *layout, const purr_shapes *shapes, const uint8_t *a, const uint32_t a_size,
                          const char *a_name, const uint8_t *b, const uint32_t b_size, const char *b_name, const uint32_t max, char *out,
                          const size_t capacity)
{
    diff_out d = {out, capacity, 0, max, 0, a_name ? a_name : "a", b_name ? b_name : "b"};
    if (out && capacity) out[0] = '\0';
    if (!layout || !a || !b) return 0;
    const purr_inspect_source of_a = {layout, shapes, a, a_size, NULL}, of_b = {layout, shapes, b, b_size, NULL};
    diff_entity *in_a = NULL, *in_b = NULL;
    const uint32_t a_count = entities_of(a, a_size, &in_a), b_count = entities_of(b, b_size, &in_b);
    for (uint32_t i = 0; i < a_count; i++) {
        if (!entity_find(in_b, b_count, in_a[i].entity))
            diff_line(&d, "entity %llu/%llu: in %s, not in %s\n", (unsigned long long)in_a[i].entity.birth,
                      (unsigned long long)in_a[i].entity.lineage, d.a_name, d.b_name);
    }
    for (uint32_t i = 0; i < b_count; i++) {
        if (!entity_find(in_a, a_count, in_b[i].entity))
            diff_line(&d, "entity %llu/%llu: in %s, not in %s\n", (unsigned long long)in_b[i].entity.birth,
                      (unsigned long long)in_b[i].entity.lineage, d.b_name, d.a_name);
    }
    for (int pass = 0; pass < 2; pass++) { // a's sections against b's, then b's that a hasn't
        const uint8_t *p = pass ? b : a, *q = pass ? a : b;
        const uint32_t p_size = pass ? b_size : a_size, q_size = pass ? a_size : b_size;
        const diff_entity *in_q = pass ? in_a : in_b;
        const uint32_t q_count = pass ? a_count : b_count;
        uint32_t at = 0;
        purr_packet_part part;
        while (purr_packet_next(p, p_size, &at, &part)) {
            if (part.kind != PURR_PACKET_COMPONENT && part.kind != PURR_PACKET_SINGLETON) continue;
            purr_packet_part other;
            const bool found = section_of(q, q_size, part.kind, part.type, &other);
            if (part.kind == PURR_PACKET_SINGLETON) {
                if (!found) diff_line(&d, "%s: in %s, not in %s\n", type_name(layout, part.type),
                                      pass ? d.b_name : d.a_name, pass ? d.a_name : d.b_name);
                else if (!pass && part.count && other.count && part.stride == other.stride)
                    diff_fields(&d, (int32_t)part.type, part.values, other.values, &of_a, &of_b, type_name(layout, part.type), "");
                continue;
            }
            diff_rows(&d, &part, found ? &other : NULL, pass ? &of_b : &of_a, pass ? &of_a : &of_b, in_q, q_count, pass != 0);
        }
    }
    free(in_a);
    free(in_b);
    if (d.count > d.max && out && d.used + 1u < capacity)
        snprintf(out + d.used, capacity - d.used, "...and %u more\n", d.count - d.max);
    return d.count;
}
