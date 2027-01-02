// The state a dev build's inspector shows, asked for by name and said as JSON (purr_inspect_get): what a run's
// `get Player.health` prints (platform/src/script.c). It reads the inspector's packets (purr/inspect.h), whose bytes
// purr/embed_game.h lays out, and the names in the game's layout.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "inspect_value.h"
#include "purr/page.h"

#define NESTED 32u // How deep a value's types go, before the rest is left out

#define put purr_inspect_put

// ---------------------------------------------------------------------------
// What a name means

static char lower(const char c)
{
    return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
}

static bool same_but_case(const char *a, const char *b, const size_t n)
{
    if (strlen(a) != n) return false;
    for (size_t i = 0; i < n; i++) {
        if (lower(a[i]) != lower(b[i])) return false;
    }
    return true;
}

// The last part of a type's name: `Arena.Player`'s `Player`
static const char *short_name(const char *name)
{
    const char *dot = strrchr(name, '.');
    return dot ? dot + 1 : name;
}

static bool world_has(const purr_layout_world *world, const int32_t type)
{
    for (uint32_t i = 0; i < world->singleton_count; i++) {
        if (world->singletons[i].type == type) return true;
    }
    for (uint32_t a = 0; a < world->archetype_count; a++) {
        const purr_layout_archetype *arch = &world->archetypes[a];
        for (uint32_t i = 0; i < arch->component_count; i++) {
            if (arch->components[i].type == type) return true;
        }
    }
    return false;
}

static bool local_part(const char *name)
{
    const size_t n = strlen(name);
    return n > 6u && strcmp(name + n - 6u, " local") == 0;
}

// Whether a type is one to ask for: a component's or a singleton's that has a field to show, or no field at all (a
// tag). The engine's own have only hidden ones, and a class's local fields are shown with the class.
static bool can_ask(const purr_layout *layout, const uint32_t type)
{
    const purr_layout_type *t = &layout->types[type];
    if (local_part(t->name) || !(world_has(&layout->match, (int32_t)type) || world_has(&layout->local, (int32_t)type))) return false;
    for (uint32_t i = 0; i < t->field_count; i++) {
        if (!t->fields[i].hidden) return true;
    }
    return t->field_count == 0;
}

// The type `name` (n bytes) names, whole or by its last part: how many do, the first in `*out`
static uint32_t types_named(const purr_layout *layout, const char *name, const size_t n, uint32_t *out)
{
    uint32_t found = 0;
    for (int whole = 1; whole >= 0 && !found; whole--) {
        for (uint32_t i = 0; i < layout->type_count; i++) {
            const char *type = layout->types[i].name, *part = type + strlen(type);
            if (!can_ask(layout, i)) continue;
            if (strlen(type) > n) part -= n;
            const bool is = whole ? strlen(type) == n && memcmp(type, name, n) == 0
                                  : part != type + strlen(type) && part[-1] == '.' && memcmp(part, name, n) == 0;
            if (is && found && strcmp(type, layout->types[*out].name) == 0) continue;
            if (is && !found++) *out = i;
            else if (is) found++;
        }
    }
    return found;
}

// "<Name> local": the type of this machine's own fields of the class, or -1
static int32_t local_part_of(const purr_layout *layout, const char *name)
{
    const size_t n = strlen(name);
    for (uint32_t i = 0; i < layout->type_count; i++) {
        const char *type = layout->types[i].name;
        if (local_part(type) && strlen(type) == n + 6u && memcmp(type, name, n) == 0) return (int32_t)i;
    }
    return -1;
}

// What the numbers of a value are asked for by, one by one
static const char *const *letters_of(const purr_embed_shape *t)
{
    static const char *const vector[] = {"x", "y", "z", "w"}, *const color[] = {"r", "g", "b", "a"}, *const rect[] = {"x", "y", "width", "height"};
    switch ((purr_shape_kind)t->kind) {
    case PURR_SHAPE_COLOR: return color;
    case PURR_SHAPE_RECT: return rect;
    case PURR_SHAPE_QUATERNION: return vector;
    case PURR_SHAPE_INT:
    case PURR_SHAPE_FLOAT:
    case PURR_SHAPE_DOUBLE: return t->dim > 1u ? vector : NULL;
    default: return NULL;
    }
}

// The field `path` names in a type (`stats.lives`, `facing.x`): its value's shape and where it is
static bool field_at(const purr_layout *layout, const purr_shapes *shapes, int32_t type, const char *path, purr_embed_shape *out, uint32_t *offset)
{
    *offset = 0;
    for (uint32_t depth = 0; type >= 0 && (uint32_t)type < layout->type_count && depth < NESTED; depth++) {
        const purr_layout_type *t = &layout->types[type];
        const size_t n = strcspn(path, ".");
        const uint16_t *of = purr_shapes_of(shapes, layout, type);
        const purr_layout_field *f = NULL;
        const purr_embed_shape *held = NULL;
        for (uint32_t i = 0; of && i < t->field_count && !f; i++) {
            if (t->fields[i].hidden || strlen(t->fields[i].name) != n || memcmp(t->fields[i].name, path, n) != 0) continue;
            f = &t->fields[i];
            held = purr_shape_at(shapes, of[i]);
        }
        if (!f || !held || f->offset + held->size > t->size) return false;
        *out = *held;
        *offset += f->offset;
        if (!path[n]) return true;
        path += n + 1u;
        const char *const *letters = letters_of(out);
        if (letters) { // One number of a vector
            const uint32_t count = out->dim > 1u ? out->dim : 4u;
            uint32_t k = 0;
            while (k < count && strcmp(letters[k], path) != 0) k++;
            if (k == count) return false;
            if (out->kind != PURR_SHAPE_INT && out->kind != PURR_SHAPE_DOUBLE) out->kind = PURR_SHAPE_FLOAT;
            out->size /= count;
            out->dim = 1u;
            *offset += k * out->size;
            return true;
        }
        if (out->kind != PURR_SHAPE_STRUCT) return false;
        type = out->ref;
    }
    return false;
}

static void put_names(purr_writer *w, const purr_layout *layout, const int32_t type, const char **between)
{
    for (uint32_t i = 0; type >= 0 && i < layout->types[type].field_count; i++) {
        if (layout->types[type].fields[i].hidden) continue;
        put(w, "%s%s", *between, layout->types[type].fields[i].name);
        *between = ", ";
    }
}

// Why there's no field `path` in a class: its fields, and the classes that have one of that name. A C# class's
// inherited fields are its base class's, on the same entity.
static void no_field(purr_writer *w, const purr_layout *layout, const uint32_t type, const int32_t part, const char *path)
{
    const char *name = short_name(layout->types[type].name), *between = "";
    purr_writer fields = {.grows = true};
    put_names(&fields, layout, (int32_t)type, &between);
    put_names(&fields, layout, part, &between);
    put(w, "%s has no field '%s'", name, path);
    if (fields.size) put(w, "; its fields are %.*s", (int)fields.size, (const char *)fields.data);
    else put(w, "; it has no fields");
    free(fields.data);
    uint32_t others = 0;
    const size_t n = strcspn(path, ".");
    // `Player.transform.position`, as C# reaches another component of the object
    for (uint32_t i = 0; i < layout->type_count; i++) {
        const char *component = short_name(layout->types[i].name);
        if (i == type || !can_ask(layout, i) || !same_but_case(component, path, n)) continue;
        put(w, ". %s is a component of its own: get %s, and the one of the same \"entity\" is this %s's", component, component, name);
        return;
    }
    for (uint32_t i = 0; i < layout->type_count && others < 4u; i++) {
        if (i == type || !can_ask(layout, i)) continue;
        for (uint32_t k = 0; k < layout->types[i].field_count; k++) {
            const purr_layout_field *f = &layout->types[i].fields[k];
            if (f->hidden || !same_but_case(f->name, path, n)) continue;
            put(w, "%s%s.%s", others++ ? ", " : ". Did you mean ", short_name(layout->types[i].name), f->name);
            break;
        }
    }
    if (others) put(w, "?");
}

// The rows a packet has of a type: a singleton's one, a component's by entity
static uint32_t rows_of(const uint8_t *packet, const uint32_t size, const uint32_t type)
{
    uint32_t at = 0, rows = 0;
    purr_packet_part part;
    while (purr_packet_next(packet, size, &at, &part)) {
        if ((part.kind == PURR_PACKET_COMPONENT || part.kind == PURR_PACKET_SINGLETON) && part.type == type) rows += part.count;
    }
    return rows;
}

// Why no class is named `name`: one that was probably meant, and those that are there now
static void no_type(purr_writer *w, const purr_layout *layout, const purr_packet *match, const purr_packet *local,
                    const char *name)
{
    const size_t n = strcspn(name, ".");
    for (uint32_t i = 0; name[0] && i < layout->type_count; i++) {
        const char *type = layout->types[i].name;
        if (local_part(type) || strncmp(type, "purr_", 5) == 0 || !(strcmp(type, name) == 0 || strncmp(short_name(type), name, n) == 0)
            || (strcmp(type, name) != 0 && strlen(short_name(type)) != n)) continue;
        put(w, "nothing in the simulation can have '%s': no scene, prefab or spawn has that class, or it's a struct, whose values "
               "are shown with the class that holds them", short_name(type));
        return;
    }
    if (name[0]) {
        put(w, "there's no class '%s' in the simulation", name);
        for (uint32_t i = 0; i < layout->type_count; i++) {
            const char *type = short_name(layout->types[i].name);
            if (!can_ask(layout, i) || !(same_but_case(type, name, n) || same_but_case(layout->types[i].name, name, strlen(name)))) continue;
            put(w, "; did you mean '%s'?", type);
            return;
        }
        put(w, ". ");
    } else {
        put(w, "`get` needs a class, or a class and a field, like `get Player` or `get Player.health`. ");
    }
    uint32_t shown = 0, more = 0;
    for (uint32_t i = 0; i < layout->type_count; i++) {
        if (!can_ask(layout, i)) continue;
        const uint32_t rows = rows_of(match->bytes, match->size, i) + rows_of(local->bytes, local->size, i);
        if (!rows) continue;
        if (shown == 40u) {
            more++;
            continue;
        }
        put(w, "%s%s (%u)", shown++ ? ", " : "Here now: ", short_name(layout->types[i].name), rows);
    }
    if (more) put(w, " and %u more", more);
    if (!shown) put(w, "Nothing is here yet: step until the match has started");
}

// ---------------------------------------------------------------------------
// The answer

typedef struct asked {
    const purr_layout *layout;
    const char *head, *path; // `path` NULL: every field
    uint32_t type;
    int32_t part;            // The class's local fields' type, or -1
    purr_embed_shape field;
    uint32_t offset;
    bool in_part;            // The field asked for is one of those
    purr_writer *out;
    uint32_t lines;
} asked;

// A line: whose it is, and the value. `own` and `ours` are its value and its local fields', NULL for none.
static void answer(asked *a, const purr_inspect_source *s, const purr_entity *entity, const bool local, const uint8_t *own,
                   const purr_inspect_source *part_source, const uint8_t *ours)
{
    purr_writer *w = a->out;
    put(w, "purr: get {%s\"type\":\"%s\"", a->head, a->layout->types[a->type].name);
    if (entity) put(w, ",\"entity\":\"%llu/%llu\"", (unsigned long long)entity->birth, (unsigned long long)entity->lineage);
    if (local) put(w, ",\"local\":true");
    put(w, ",\"value\":{");
    if (a->path) {
        const uint8_t *v = a->in_part ? ours : own;
        put(w, "\"%s\":", a->path);
        if (v) purr_inspect_value(w, a->in_part ? part_source : s, &a->field, v + a->offset);
        else put(w, "null");
    } else {
        const char *between = "";
        if (own) purr_inspect_fields(w, s, (int32_t)a->type, own, &between);
        if (ours) purr_inspect_fields(w, part_source, a->part, ours, &between);
    }
    put(w, "}}\n");
    a->lines++;
}

// The first section of `kind` and `type`
static bool section(const purr_inspect_source *s, const uint32_t kind, const int32_t type, purr_packet_part *out)
{
    uint32_t at = 0;
    while (type >= 0 && purr_packet_next(s->packet, s->size, &at, out)) {
        if (out->kind == kind && out->type == (uint32_t)type && out->count) return true;
    }
    return false;
}

static void answer_from(asked *a, const purr_inspect_source *s, const purr_inspect_source *local, const bool is_local)
{
    purr_packet_part own, ours;
    if (section(s, PURR_PACKET_SINGLETON, (int32_t)a->type, &own)) {
        // A singleton's local fields are a singleton of the local world
        const bool has = section(local, PURR_PACKET_SINGLETON, a->part, &ours);
        answer(a, s, NULL, is_local, own.values, local, has ? ours.values : NULL);
    }
    if (!section(s, PURR_PACKET_COMPONENT, (int32_t)a->type, &own)) return;
    // The local fields' rows by their entity's place, as they're in an order of their own
    const uint32_t places = purr_packet_entities(s->packet, s->size);
    uint32_t *row_of = purr_alloc(sizeof(uint32_t) * (places ? places : 1u));
    memset(row_of, 0xFF, sizeof(uint32_t) * (places ? places : 1u));
    const bool has = section(s, PURR_PACKET_COMPONENT_LOCAL, a->part, &ours);
    for (uint32_t i = 0; has && i < ours.count; i++) {
        if (ours.rows[i] < places) row_of[ours.rows[i]] = i;
    }
    for (uint32_t i = 0; i < own.count; i++) {
        if (own.rows[i] >= places) continue;
        const uint32_t row = row_of[own.rows[i]];
        uint32_t flags = 0;
        const purr_entity e = purr_packet_entity(s->packet, s->size, own.rows[i], &flags);
        answer(a, s, &e, is_local || (flags & PURR_PACKET_LOCAL_ENTITY), own.values + (size_t)i * own.stride, s,
               row != UINT32_MAX ? ours.values + (size_t)row * ours.stride : NULL);
    }
    free(row_of);
}

bool purr_inspect_get(const purr_layout *layout, const purr_shapes *shapes, const purr_packet *match, const purr_packet *local,
                      const char *name, const char *head, purr_writer *out)
{
    asked a = {.layout = layout, .head = head ? head : "", .out = out, .part = -1};
    // The class is the longest part of the name that is one: a namespace, a field and a field in it have dots too
    size_t n = strlen(name);
    uint32_t found = 0;
    while (n) {
        found = types_named(layout, name, n, &a.type);
        if (found) break;
        while (n && name[n - 1u] != '.') n--;
        if (n) n--;
    }
    if (!found) {
        no_type(out, layout, match, local, name);
        return false;
    }
    if (found > 1u) {
        put(out, "'%.*s' is more than one class; use its whole name:", (int)n, name);
        for (uint32_t i = 0; i < layout->type_count; i++) {
            if (can_ask(layout, i) && strcmp(short_name(layout->types[i].name), short_name(layout->types[a.type].name)) == 0)
                put(out, " %s", layout->types[i].name);
        }
        return false;
    }
    a.part = local_part_of(layout, layout->types[a.type].name);
    if (name[n]) {
        a.path = name + n + 1;
        if (!field_at(layout, shapes, (int32_t)a.type, a.path, &a.field, &a.offset)) {
            a.in_part = true;
            if (!field_at(layout, shapes, a.part, a.path, &a.field, &a.offset)) {
                no_field(out, layout, a.type, a.part, a.path);
                return false;
            }
        }
    }
    uint32_t in_match = 0;
    if (match->size >= PURR_PACKET_HEADER) memcpy(&in_match, match->bytes + 20, 4);
    if (!(in_match & 1u) && world_has(&layout->match, (int32_t)a.type)) {
        put(out, "%s is the match's, and this machine isn't in a match now; ask again some frames later", short_name(layout->types[a.type].name));
        return false;
    }
    const purr_inspect_source of_match = {layout, shapes, match->bytes, match->size, NULL}, of_local = {layout, shapes, local->bytes, local->size, NULL};
    answer_from(&a, &of_match, &of_local, false);
    answer_from(&a, &of_local, &of_local, true);
    if (!a.lines) put(out, "purr: get {%s\"type\":\"%s\",\"count\":0}\n", a.head, layout->types[a.type].name);
    return true;
}
