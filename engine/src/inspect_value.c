// A value in one of an inspector's packets (purr/inspect.h), whatever it is and holds: as JSON, and whether it's the same as
// another's. What it is, its shape says (purr/embed_game.h).

#include "inspect_value.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/packet_pairs.h"
#include "purr/page.h"
#include "purr/player.h"

// The most cells of a grid that are listed: a voxel world's are millions
#define GRID_CELLS 4096u
#define NESTED 32u // How deep a value's types go, before the rest is left out

void purr_inspect_put(purr_writer *w, const char *format, ...)
{
    char some[256];
    va_list args, again;
    va_start(args, format);
    va_copy(again, args);
    const int n = vsnprintf(some, sizeof some, format, args);
    if (n > 0 && (size_t)n < sizeof some) {
        purr_write_bytes(w, some, (uint32_t)n);
    } else if (n > 0) {
        char *all = purr_alloc((size_t)n + 1u);
        vsnprintf(all, (size_t)n + 1u, format, again);
        purr_write_bytes(w, all, (uint32_t)n);
        free(all);
    }
    va_end(again);
    va_end(args);
}

// Text in JSON's quotes. Its bytes are UTF-8, which JSON takes as they are.
static void put_text(purr_writer *w, const uint8_t *s, const uint32_t n)
{
    purr_inspect_put(w, "\"");
    for (uint32_t i = 0; i < n; i++) {
        if (s[i] == '"' || s[i] == '\\') purr_inspect_put(w, "\\%c", s[i]);
        else if (s[i] == '\n') purr_inspect_put(w, "\\n");
        else if (s[i] < 0x20u) purr_inspect_put(w, "\\u%04x", s[i]);
        else purr_write_bytes(w, &s[i], 1);
    }
    purr_inspect_put(w, "\"");
}

// The shortest digits that read back as the same number. JSON has no NaN or infinity: those are text.
static void put_double(purr_writer *w, const double v, const bool single)
{
    if (!isfinite(v)) {
        purr_inspect_put(w, isnan(v) ? "\"NaN\"" : v > 0 ? "\"Infinity\"" : "\"-Infinity\"");
        return;
    }
    char s[40];
    for (int digits = single ? 6 : 15; digits <= 17; digits++) {
        snprintf(s, sizeof s, "%.*g", digits, v);
        if (single ? strtof(s, NULL) == (float)v : strtod(s, NULL) == v) break;
    }
    purr_inspect_put(w, "%s", s);
}

// ---------------------------------------------------------------------------
// What a value holds

// The place among the packet's entries that the handle at `v` says, of one that's in its value again too (purr_packet_hold)
static uint32_t place_of(const uint8_t *v)
{
    uint32_t place;
    memcpy(&place, v, sizeof place);
    return place;
}

// The text, or the bytes of the list, map, set or grid, that the handle at `v` is of
static const uint8_t *entry_of(const purr_inspect_source *s, const uint8_t *v, uint32_t *length)
{
    *length = 0;
    const uint8_t *bytes = purr_packet_text_of(s->packet, s->size, place_of(v) & ~PURR_PACKET_AGAIN, length);
    if (!bytes) *length = 0;
    return bytes;
}

// A list's entry: how many of `item` it has. False for one that isn't whole.
static bool list_of(const purr_embed_shape *item, const uint32_t length, uint32_t *count)
{
    if (!item || !item->size || length % item->size) return false;
    *count = length / item->size;
    return true;
}

// A map's or a set's entry (`value` NULL): how many keys, and where they and their values are
typedef struct map_entry {
    uint32_t count;
    const uint8_t *keys, *values;
} map_entry;

static bool map_of(const purr_embed_shape *key, const purr_embed_shape *value, const uint8_t *bytes, const uint32_t length, map_entry *out)
{
    *out = (map_entry){0};
    if (length < 8u) return true;
    memcpy(&out->count, bytes, 4);
    if (!key || !key->size) return false;
    const uint64_t keys = (uint64_t)out->count * key->size, padded = (keys + 7u) & ~7ull; // The values start on 8 bytes
    if (8u + (value ? padded + (uint64_t)out->count * value->size : keys) > length) return false;
    out->keys = bytes + 8;
    out->values = bytes + 8 + padded;
    return true;
}

static const purr_embed_shape *shape_at(const purr_inspect_source *s, const int32_t i)
{
    return purr_shape_at(s->shapes, i);
}

// ---------------------------------------------------------------------------
// A value as JSON

static void put_value(purr_writer *w, const purr_inspect_source *s, const purr_embed_shape *t, const uint8_t *v, uint32_t depth);

// An enum's member, a flags enum's members ("Seen|Lost"), or its number where no member has it
static void put_enum(purr_writer *w, const purr_layout *layout, const purr_embed_shape *t, const bool flags, const uint8_t *v)
{
    int32_t x = 0;
    memcpy(&x, v, t->size == 1u || t->size == 2u ? t->size : 4u); // Little-endian, as every target is
    if (t->kind == PURR_SHAPE_PREFAB && !x) {
        purr_inspect_put(w, "null");
        return;
    }
    const purr_layout_enum *e = t->ref >= 0 && (uint32_t)t->ref < layout->enum_count ? &layout->enums[t->ref] : NULL;
    int32_t every = 0;
    for (uint32_t i = 0; e && i < e->member_count; i++) {
        if (e->members[i].value == x) {
            put_text(w, (const uint8_t *)e->members[i].name, (uint32_t)strlen(e->members[i].name));
            return;
        }
        every |= e->members[i].value;
    }
    if (!e || !flags || !x || (x & ~every)) {
        purr_inspect_put(w, "%d", x);
        return;
    }
    const char *between = "\"";
    for (uint32_t i = 0; i < e->member_count; i++) {
        const int32_t m = e->members[i].value;
        if (!m || (x & m) != m) continue;
        purr_inspect_put(w, "%s%s", between, e->members[i].name);
        between = "|";
    }
    purr_inspect_put(w, "\"");
}

// `count` numbers of `kind`
static void put_numbers(purr_writer *w, const purr_shape_kind kind, const uint32_t count, const uint8_t *v)
{
    if (count > 1u) purr_inspect_put(w, "[");
    for (uint32_t i = 0; i < count; i++) {
        if (i) purr_inspect_put(w, ",");
        switch (kind) {
        case PURR_SHAPE_INT: { int32_t x; memcpy(&x, v + i * 4u, 4); purr_inspect_put(w, "%d", x); break; }
        case PURR_SHAPE_LONG: { int64_t x; memcpy(&x, v + i * 8u, 8); purr_inspect_put(w, "%lld", (long long)x); break; }
        case PURR_SHAPE_FLOAT: { float x; memcpy(&x, v + i * 4u, 4); put_double(w, (double)x, true); break; }
        case PURR_SHAPE_DOUBLE: { double x; memcpy(&x, v + i * 8u, 8); put_double(w, x, false); break; }
        default: purr_inspect_put(w, "%u", v[i]); break;
        }
    }
    if (count > 1u) purr_inspect_put(w, "]");
}

// A `char`, as text of that one character
static void put_char(purr_writer *w, const uint8_t *v)
{
    uint32_t c;
    memcpy(&c, v, 4);
    uint8_t s[4];
    uint32_t n = 0;
    if (c > 0x10FFFFu || (c >= 0xD800u && c < 0xE000u)) {
        purr_inspect_put(w, "%d", (int32_t)c); // No character
        return;
    }
    if (c < 0x80u) {
        s[n++] = (uint8_t)c;
    } else {
        if (c >= 0x10000u) s[n++] = (uint8_t)(0xF0u | c >> 18);
        if (c >= 0x800u) s[n++] = (uint8_t)(c >= 0x10000u ? 0x80u | (c >> 12 & 0x3Fu) : 0xE0u | c >> 12);
        s[n++] = (uint8_t)(c >= 0x800u ? 0x80u | (c >> 6 & 0x3Fu) : 0xC0u | c >> 6);
        s[n++] = (uint8_t)(0x80u | (c & 0x3Fu));
    }
    put_text(w, s, n);
}

static void put_unread(purr_writer *w, const purr_embed_shape *t, const uint32_t bytes)
{
    const char *type = t && t->type ? t->type : "";
    purr_inspect_put(w, "{\"unread\":");
    put_text(w, (const uint8_t *)type, (uint32_t)strcspn(type, "#")); // A mark of the layout's follows (`Map<string, int>#map-order-2`)
    purr_inspect_put(w, ",\"bytes\":%u}", bytes);
}

// `count` values side by side
static void put_items(purr_writer *w, const purr_inspect_source *s, const purr_embed_shape *held, const uint8_t *v, const uint32_t count,
                      const uint32_t depth)
{
    purr_inspect_put(w, "[");
    for (uint32_t i = 0; i < count; i++) {
        if (i) purr_inspect_put(w, ",");
        put_value(w, s, held, v + (size_t)i * held->size, depth + 1u);
    }
    purr_inspect_put(w, "]");
}

// A map: an object by its keys, each key that isn't text as the text of its JSON. A set: its values.
static void put_map(purr_writer *w, const purr_inspect_source *s, const purr_embed_shape *t, const uint8_t *bytes, const uint32_t length,
                    const uint32_t depth)
{
    const bool set = t->kind == PURR_SHAPE_SET;
    const purr_embed_shape *key = shape_at(s, t->item), *value = set ? NULL : shape_at(s, t->value);
    map_entry of;
    if ((!set && !value) || !map_of(key, value, bytes, length, &of)) {
        put_unread(w, t, length);
        return;
    }
    if (set) {
        put_items(w, s, key, of.keys, of.count, depth);
        return;
    }
    purr_writer name = {.grows = true};
    purr_inspect_put(w, "{");
    for (uint32_t i = 0; i < of.count; i++) {
        if (i) purr_inspect_put(w, ",");
        name.size = 0;
        put_value(&name, s, key, of.keys + (size_t)i * key->size, depth + 1u);
        if (name.size && name.data[0] == '"') purr_write_bytes(w, name.data, name.size);
        else put_text(w, name.data, name.size);
        purr_inspect_put(w, ":");
        put_value(w, s, value, of.values + (size_t)i * value->size, depth + 1u);
    }
    purr_inspect_put(w, "}");
    free(name.data);
}

// A grid: its size (0 where it's open), and each cell that isn't zero with its place
static void put_grid(purr_writer *w, const purr_inspect_source *s, const purr_embed_shape *t, const uint8_t *bytes, const uint32_t length,
                     const uint32_t depth)
{
    int32_t head[12] = {0};
    if (length < sizeof head) {
        purr_inspect_put(w, "{\"size\":[],\"cells\":[]}");
        return;
    }
    memcpy(head, bytes, sizeof head);
    const uint32_t dims = t->dim, cell = (uint32_t)head[1], chunks = (uint32_t)head[8];
    const uint32_t sx = (uint32_t)head[2] & 31u, sy = (uint32_t)head[3] & 31u, sz = (uint32_t)head[4] & 31u;
    const uint64_t cells = 1ull << (sx + sy + sz);
    const uint64_t each = 16u + ((cells * cell + 7u) & ~7ull);
    const purr_embed_shape *held = shape_at(s, t->item);
    if (!held || held->size != cell || !cell || sizeof head + each * chunks > length) {
        put_unread(w, t, length);
        return;
    }
    purr_inspect_put(w, "{\"size\":[%d,%d", head[5], head[6]);
    if (dims == 3u) purr_inspect_put(w, ",%d", head[7]);
    purr_inspect_put(w, "],\"cells\":[");
    uint64_t filled = 0;
    for (uint32_t c = 0; c < chunks; c++) {
        const uint8_t *chunk = bytes + sizeof head + each * c;
        int32_t at[3];
        memcpy(at, chunk, sizeof at);
        for (uint64_t i = 0; i < cells; i++) {
            const uint8_t *v = chunk + 16 + i * cell;
            bool zero = true;
            for (uint32_t k = 0; k < cell && zero; k++) zero = v[k] == 0;
            if (zero || filled++ >= GRID_CELLS) continue;
            const int64_t x = ((int64_t)at[0] * (1ll << sx)) + (int64_t)(i & ((1u << sx) - 1u));
            const int64_t y = ((int64_t)at[1] * (1ll << sy)) + (int64_t)(i >> sx & ((1u << sy) - 1u));
            purr_inspect_put(w, "%s{\"at\":[%lld,%lld", filled > 1u ? "," : "", (long long)x, (long long)y);
            if (dims == 3u) purr_inspect_put(w, ",%lld", (long long)((int64_t)at[2] * (1ll << sz) + (int64_t)(i >> (sx + sy))));
            purr_inspect_put(w, "],\"value\":");
            put_value(w, s, held, v, depth + 1u);
            purr_inspect_put(w, "}");
        }
    }
    purr_inspect_put(w, "]");
    if (filled > GRID_CELLS) purr_inspect_put(w, ",\"more\":%llu", (unsigned long long)(filled - GRID_CELLS));
    purr_inspect_put(w, "}");
}

static void put_fields(purr_writer *w, const purr_inspect_source *s, const int32_t type, const uint8_t *v, const char **between,
                       const uint32_t depth)
{
    const uint16_t *shapes = purr_shapes_of(s->shapes, s->layout, type);
    if (!shapes) return;
    const purr_layout_type *t = &s->layout->types[type];
    for (uint32_t i = 0; i < t->field_count; i++) {
        const purr_layout_field *f = &t->fields[i];
        const purr_embed_shape *held = shape_at(s, shapes[i]);
        if (f->hidden || !held || f->offset + held->size > t->size) continue;
        purr_inspect_put(w, "%s\"%s\":", *between, f->name);
        *between = ",";
        // Whether an enum's members go together is the field's to say
        if (held->kind == PURR_SHAPE_ENUM) put_enum(w, s->layout, held, f->kind == PURR_LAYOUT_FLAGS, v + f->offset);
        else put_value(w, s, held, v + f->offset, depth + 1u);
    }
}

static void put_value(purr_writer *w, const purr_inspect_source *s, const purr_embed_shape *t, const uint8_t *v, const uint32_t depth)
{
    if (!t || depth > NESTED) {
        purr_inspect_put(w, "null");
        return;
    }
    switch ((purr_shape_kind)t->kind) {
    case PURR_SHAPE_BOOL: purr_inspect_put(w, "%s", v[0] ? "true" : "false"); return;
    case PURR_SHAPE_CHAR: put_char(w, v); return;
    case PURR_SHAPE_BYTE:
    case PURR_SHAPE_INT:
    case PURR_SHAPE_LONG:
    case PURR_SHAPE_FLOAT:
    case PURR_SHAPE_DOUBLE: put_numbers(w, (purr_shape_kind)t->kind, t->dim, v); return;
    case PURR_SHAPE_QUATERNION:
    case PURR_SHAPE_COLOR:
    case PURR_SHAPE_RECT: put_numbers(w, PURR_SHAPE_FLOAT, 4u, v); return;
    case PURR_SHAPE_MATRIX: put_numbers(w, PURR_SHAPE_FLOAT, (uint32_t)t->dim * t->dim, v); return;
    case PURR_SHAPE_DOUBLE_MATRIX: put_numbers(w, PURR_SHAPE_DOUBLE, (uint32_t)t->dim * t->dim, v); return;
    case PURR_SHAPE_ENUM: // In a list or a map, which don't say whether its members go together: where they make it, they do
    case PURR_SHAPE_PREFAB: put_enum(w, s->layout, t, t->kind == PURR_SHAPE_ENUM, v); return;
    case PURR_SHAPE_PLAYER: { // Its number, as PlayerID(0) says it
        purr_player_id id;
        memcpy(&id, v, sizeof id);
        if (purr_player_is_null(id)) purr_inspect_put(w, "null");
        else purr_inspect_put(w, "%u", id.id - 1u);
        return;
    }
    case PURR_SHAPE_ENTITY:
    case PURR_SHAPE_LOCAL_ENTITY: {
        purr_entity e;
        memcpy(&e, v, sizeof e);
        if (purr_entity_is_null(e)) purr_inspect_put(w, "null");
        else purr_inspect_put(w, "\"%llu/%llu\"", (unsigned long long)e.birth, (unsigned long long)e.lineage);
        return;
    }
    case PURR_SHAPE_OPTIONAL: { // Its value, and whether it has one
        const purr_layout_type *type = t->ref >= 0 && (uint32_t)t->ref < s->layout->type_count ? &s->layout->types[t->ref] : NULL;
        if (!type || type->field_count != 2u) break;
        if (v[type->fields[1].offset]) put_value(w, s, shape_at(s, t->item), v + type->fields[0].offset, depth + 1u);
        else purr_inspect_put(w, "null");
        return;
    }
    case PURR_SHAPE_STRUCT: {
        const char *between = "";
        purr_inspect_put(w, "{");
        put_fields(w, s, t->ref, v, &between, depth);
        purr_inspect_put(w, "}");
        return;
    }
    case PURR_SHAPE_ARRAY: {
        const purr_embed_shape *held = shape_at(s, t->item);
        if (!held) break;
        put_items(w, s, held, v, t->count, depth);
        return;
    }
    case PURR_SHAPE_TEXT:
    case PURR_SHAPE_LIST:
    case PURR_SHAPE_MAP:
    case PURR_SHAPE_SET:
    case PURR_SHAPE_GRID: {
        uint32_t length = 0, count = 0;
        const uint8_t *bytes = entry_of(s, v, &length);
        const purr_embed_shape *held = shape_at(s, t->item);
        bool first = true;
        if (length && t->kind != PURR_SHAPE_TEXT) (void)purr_packet_pair(s->met, place_of(v), place_of(v), &first);
        if (!first) put_unread(w, t, length); // Written already
        else if (t->kind == PURR_SHAPE_TEXT) put_text(w, bytes, length);
        else if (t->kind == PURR_SHAPE_GRID) put_grid(w, s, t, bytes, length, depth);
        else if (t->kind != PURR_SHAPE_LIST) put_map(w, s, t, bytes, length, depth);
        else if (!length) purr_inspect_put(w, t->count ? "null" : "[]");
        else if (!list_of(held, length, &count)) put_unread(w, t, length);
        else if (t->count) put_value(w, s, held, bytes, depth + 1u); // An object, which is a list of one
        else put_items(w, s, held, bytes, count, depth);
        return;
    }
    case PURR_SHAPE_OBJECT:
    case PURR_SHAPE_OTHER: break; // Nothing a person reads: a mesh, an engine's handle
    }
    put_unread(w, t, t->size);
}

void purr_inspect_value(purr_writer *w, const purr_inspect_source *s, const purr_embed_shape *t, const uint8_t *v)
{
    purr_packet_pairs met = {0};
    purr_inspect_source own = *s;
    own.met = &met;
    put_value(w, &own, t, v, 0u);
    purr_packet_pairs_free(&met);
}

void purr_inspect_fields(purr_writer *w, const purr_inspect_source *s, const int32_t type, const uint8_t *v, const char **between)
{
    purr_packet_pairs met = {0};
    purr_inspect_source own = *s;
    own.met = &met;
    put_fields(w, &own, type, v, between, 0u);
    purr_packet_pairs_free(&met);
}

// ---------------------------------------------------------------------------
// Two values compared

// Whether a value's bytes are what it says: none of them a packet's handle of something held elsewhere in it
static bool bytes_say_it(const purr_inspect_source *s, const purr_embed_shape *t, const uint32_t depth)
{
    if (!t || depth > NESTED) return true;
    if (t->kind >= PURR_SHAPE_TEXT && t->kind <= PURR_SHAPE_GRID) return false;
    if (t->kind == PURR_SHAPE_ARRAY) return bytes_say_it(s, shape_at(s, t->item), depth + 1u);
    if (t->kind != PURR_SHAPE_STRUCT && t->kind != PURR_SHAPE_OPTIONAL) return true;
    const uint16_t *shapes = purr_shapes_of(s->shapes, s->layout, t->ref);
    for (uint32_t i = 0; shapes && i < s->layout->types[t->ref].field_count; i++) {
        if (!bytes_say_it(s, shape_at(s, shapes[i]), depth + 1u)) return false;
    }
    return true;
}

static bool same_value(const purr_inspect_source *a, const purr_inspect_source *b, const purr_embed_shape *t, const uint8_t *va,
                       const uint8_t *vb, const uint32_t depth);

// `count` values side by side in each
static bool same_items(const purr_inspect_source *a, const purr_inspect_source *b, const purr_embed_shape *held, const uint8_t *va,
                       const uint8_t *vb, const uint32_t count, const uint32_t depth)
{
    if (!held || !count) return true;
    if (bytes_say_it(a, held, depth)) return memcmp(va, vb, (size_t)count * held->size) == 0;
    for (uint32_t i = 0; i < count; i++) {
        if (!same_value(a, b, held, va + (size_t)i * held->size, vb + (size_t)i * held->size, depth)) return false;
    }
    return true;
}

static bool same_value(const purr_inspect_source *a, const purr_inspect_source *b, const purr_embed_shape *t, const uint8_t *va,
                       const uint8_t *vb, const uint32_t depth)
{
    if (!t || depth > NESTED) return true;
    switch ((purr_shape_kind)t->kind) {
    case PURR_SHAPE_TEXT:
    case PURR_SHAPE_LIST:
    case PURR_SHAPE_MAP:
    case PURR_SHAPE_SET:
    case PURR_SHAPE_GRID: { // By what they hold: the handles are each packet's own
        uint32_t la = 0, lb = 0, na = 0, nb = 0;
        const uint8_t *ea = entry_of(a, va, &la), *eb = entry_of(b, vb, &lb);
        const purr_embed_shape *item = shape_at(a, t->item), *value = t->kind == PURR_SHAPE_MAP ? shape_at(a, t->value) : NULL;
        bool first = true;
        if (la != lb || (la && t->kind != PURR_SHAPE_TEXT && !purr_packet_pair(a->met, place_of(va), place_of(vb), &first))) return false;
        if (!la || !first) return true;
        if (t->kind == PURR_SHAPE_LIST && list_of(item, la, &na)) return same_items(a, b, item, ea, eb, na, depth + 1u);
        map_entry ma, mb;
        if ((t->kind == PURR_SHAPE_MAP || t->kind == PURR_SHAPE_SET) && map_of(item, value, ea, la, &ma) && map_of(item, value, eb, lb, &mb)) {
            na = ma.count;
            nb = mb.count;
            return na == nb && same_items(a, b, item, ma.keys, mb.keys, na, depth + 1u)
                && (!value || same_items(a, b, value, ma.values, mb.values, na, depth + 1u));
        }
        return memcmp(ea, eb, la) == 0; // Text, and a grid, whose cells hold none
    }
    case PURR_SHAPE_ARRAY: return same_items(a, b, shape_at(a, t->item), va, vb, t->count, depth + 1u);
    case PURR_SHAPE_STRUCT:
    case PURR_SHAPE_OPTIONAL: {
        const uint16_t *shapes = purr_shapes_of(a->shapes, a->layout, t->ref);
        if (!shapes) return memcmp(va, vb, t->size) == 0;
        const purr_layout_type *type = &a->layout->types[t->ref];
        for (uint32_t i = 0; i < type->field_count; i++) {
            const uint32_t at = type->fields[i].offset;
            if (!same_value(a, b, shape_at(a, shapes[i]), va + at, vb + at, depth + 1u)) return false;
        }
        return true;
    }
    default: return memcmp(va, vb, t->size) == 0;
    }
}

bool purr_inspect_same(const purr_inspect_source *a, const purr_inspect_source *b, const purr_embed_shape *t, const uint8_t *va,
                       const uint8_t *vb)
{
    purr_packet_pairs met = {0};
    purr_inspect_source own = *a;
    own.met = &met;
    const bool same = same_value(&own, b, t, va, vb, 0u);
    purr_packet_pairs_free(&met);
    return same;
}
