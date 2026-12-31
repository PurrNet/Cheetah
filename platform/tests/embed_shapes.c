// What a value is, by its shape (purr/embed_game.h, purr_embed_shape), for each kind there is: the shapes are the types
// purrc gave the C compiler, what purr_view_writer writes of each is what the match's own code reads, and what it can't
// take is refused in words. platform/tests/embed_shapes.purr has the types.
//
// Values are written here as text, `<1, "a", [2, 3], {"key": 4}, (1 2 3), null>`: a struct, its fields in order; a list, a
// set or an array; a map; a vector, quaternion, color, rect or matrix; a `T?` or an entity that isn't there. What a packet
// has of one is said the same way (said_of), so a value that comes back whole comes back as the same text.

#ifndef _WIN32
#define _DEFAULT_SOURCE // nanosleep under strict C
#endif

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
__declspec(dllimport) void __stdcall Sleep(unsigned long ms);
#endif

#include "game.h"
#include "purr/embed.h"
#include "purr/embed_game.h"
#include "purr/embed_view.h"
#include "purr/host.h"
#include "purr/run.h"
#include "purr_test.h"

static char program[] = "embed";

typedef struct match {
    purr_embed *e;
    purr_view_schema *schema;
} match;

static match start(void)
{
    char *argv[] = {program, (char *)"--start"};
    match m = {.e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 2, .argv = argv})};
    uint32_t size = 0;
    char error[200] = "";
    const char *json = m.e ? purr_embed_schema(m.e, &size) : NULL;
    m.schema = json ? purr_view_schema_parse(json, size, error, sizeof error) : NULL;
    if (error[0]) printf("%s\n", error);
    return m;
}

static void end(match *m)
{
    purr_view_schema_free(m->schema);
    purr_embed_destroy(m->e);
}

// ---------------------------------------------------------------------------
// A value of a packet, as text

typedef struct words {
    char at[8192];
    size_t size;
} words;

static void put(words *w, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

static void put(words *w, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    const int n = vsnprintf(w->at + w->size, sizeof w->at - w->size, fmt, args);
    va_end(args);
    w->size += n > 0 && (size_t)n < sizeof w->at - w->size ? (size_t)n : 0u;
}

static void said_of(words *w, const match *m, const purr_view_packet *pkt, const purr_view_shape *s, const uint8_t *at);

static void items_of(words *w, const match *m, const purr_view_packet *pkt, const purr_view_shape *s, const uint8_t *at,
                     const uint32_t count)
{
    put(w, "[");
    for (uint32_t i = 0; i < count; i++) {
        if (i) put(w, ", ");
        said_of(w, m, pkt, s, at + (size_t)i * s->size);
    }
    put(w, "]");
}

static void lanes_of(words *w, const uint8_t *at, const uint32_t count, const char kind)
{
    if (count > 1u) put(w, "(");
    for (uint32_t i = 0; i < count; i++) {
        int32_t whole;
        float half;
        double wide;
        if (i) put(w, " ");
        if (kind == 'i') memcpy(&whole, at + i * 4u, 4u), put(w, "%d", whole);
        else if (kind == 'f') memcpy(&half, at + i * 4u, 4u), put(w, "%g", (double)half);
        else memcpy(&wide, at + i * 8u, 8u), put(w, "%.12g", wide);
    }
    if (count > 1u) put(w, ")");
}

static void said_of(words *w, const match *m, const purr_view_packet *pkt, const purr_view_shape *s, const uint8_t *at)
{
    uint64_t raw[2] = {0};
    uint32_t handle = 0;
    purr_view_bytes held = {0};
    memcpy(raw, at, s->size < 16u ? s->size : 16u);
    memcpy(&handle, at, s->size < 4u ? s->size : 4u);
    if (s->kind == PURR_SHAPE_TEXT || s->kind == PURR_SHAPE_LIST || s->kind == PURR_SHAPE_MAP || s->kind == PURR_SHAPE_SET) {
        PURR_CHECK(purr_view_packet_string_entry(pkt, handle, &held));
    }
    switch (s->kind) {
    case PURR_SHAPE_BOOL: put(w, raw[0] ? "true" : "false"); break;
    case PURR_SHAPE_BYTE:
    case PURR_SHAPE_CHAR:
    case PURR_SHAPE_PLAYER:
    case PURR_SHAPE_PREFAB: put(w, "%u", handle); break;
    case PURR_SHAPE_ENUM: put(w, "%d", (int32_t)handle); break;
    case PURR_SHAPE_LONG: put(w, "%lld", (long long)raw[0]); break;
    case PURR_SHAPE_INT: lanes_of(w, at, s->dim, 'i'); break;
    case PURR_SHAPE_FLOAT: lanes_of(w, at, s->dim, 'f'); break;
    case PURR_SHAPE_DOUBLE: lanes_of(w, at, s->dim, 'd'); break;
    case PURR_SHAPE_QUATERNION:
    case PURR_SHAPE_COLOR:
    case PURR_SHAPE_RECT: lanes_of(w, at, 4u, 'f'); break;
    case PURR_SHAPE_MATRIX: lanes_of(w, at, s->dim * s->dim, 'f'); break;
    case PURR_SHAPE_DOUBLE_MATRIX: lanes_of(w, at, s->dim * s->dim, 'd'); break;
    case PURR_SHAPE_ENTITY:
        if (raw[0] || raw[1]) put(w, "#%llu.%llu", (unsigned long long)raw[0], (unsigned long long)raw[1]);
        else put(w, "null");
        break;
    case PURR_SHAPE_TEXT: put(w, "\"%.*s\"", (int)held.size, held.size ? (const char *)held.data : ""); break;
    case PURR_SHAPE_LIST: items_of(w, m, pkt, s->item, held.data, held.size / s->item->size); break;
    case PURR_SHAPE_ARRAY: items_of(w, m, pkt, s->item, at, s->count); break;
    case PURR_SHAPE_SET:
    case PURR_SHAPE_MAP: {
        uint32_t count = 0;
        if (held.size) memcpy(&count, held.data, 4u);
        if (s->kind == PURR_SHAPE_SET) {
            items_of(w, m, pkt, s->item, held.data ? held.data + 8u : NULL, count);
            break;
        }
        const size_t values = 8u + (((size_t)count * s->item->size + 7u) & ~(size_t)7u);
        put(w, "{");
        for (uint32_t i = 0; i < count; i++) {
            if (i) put(w, ", ");
            said_of(w, m, pkt, s->item, held.data + 8u + (size_t)i * s->item->size);
            put(w, ": ");
            said_of(w, m, pkt, s->value, held.data + values + (size_t)i * s->value->size);
        }
        put(w, "}");
        break;
    }
    case PURR_SHAPE_OPTIONAL: {
        const purr_view_type *t = &m->schema->types[s->ref];
        if (at[t->fields[1].offset]) said_of(w, m, pkt, s->item, at + t->fields[0].offset);
        else put(w, "null");
        break;
    }
    case PURR_SHAPE_STRUCT: {
        const purr_view_type *t = &m->schema->types[s->ref];
        put(w, "<");
        for (uint32_t i = 0; i < t->field_count; i++) {
            if (i) put(w, ", ");
            said_of(w, m, pkt, t->fields[i].shape, at + t->fields[i].offset);
        }
        put(w, ">");
        break;
    }
    default: put(w, "?"); break;
    }
}

// ---------------------------------------------------------------------------
// Text, as a value given to the writer

static void skip(const char **p)
{
    while (**p == ' ' || **p == ',' || **p == ':' || **p == '\n') ++*p;
}

// How many values there are before the one bracket that ends them, `**p` the first
static uint32_t values_in(const char *p)
{
    uint32_t count = 0;
    int deep = 0;
    bool text = false, in = false;
    for (; *p && (text || deep || !strchr("]}>", *p)); p++) {
        if (*p == '"') text = !text;
        else if (!text && strchr("[{<(", *p)) deep++;
        else if (!text && strchr("]}>)", *p)) deep--;
        const bool between = !text && !deep && strchr(",: ", *p) != NULL;
        count += !in && !between;
        in = !between;
    }
    return count;
}

static bool give(purr_view_writer *w, const char **p)
{
    skip(p);
    const purr_view_shape *s = purr_view_write_next(w);
    const char first = **p;
    if (strncmp(*p, "null", 4u) == 0) return *p += 4, purr_view_write_nothing(w);
    if (strncmp(*p, "true", 4u) == 0) return *p += 4, purr_view_write_bool(w, true);
    if (strncmp(*p, "false", 5u) == 0) return *p += 5, purr_view_write_bool(w, false);
    if (first == '"') {
        const char *from = ++*p;
        while (**p != '"') ++*p;
        return purr_view_write_text(w, from, (uint64_t)((*p)++ - from));
    }
    if (first == '#') {
        char *next = NULL;
        const uint64_t birth = strtoull(*p + 1, &next, 10), lineage = strtoull(next + 1, &next, 10);
        *p = next;
        return purr_view_write_entity(w, (purr_entity){birth, lineage});
    }
    if (first == '(') {
        double wide[16];
        float half[16];
        int32_t whole[16];
        uint32_t count = 0;
        for (++*p, skip(p); **p != ')' && count < 16u; skip(p), count++) {
            char *next = NULL;
            wide[count] = strtod(*p, &next);
            half[count] = (float)wide[count];
            whole[count] = (int32_t)wide[count];
            *p = next;
        }
        ++*p;
        if (!s) return purr_view_write_lanes(w, PURR_SHAPE_FLOAT, count, half);
        const bool doubles = s->kind == PURR_SHAPE_DOUBLE || s->kind == PURR_SHAPE_DOUBLE_MATRIX;
        const uint32_t dim = s->kind == PURR_SHAPE_MATRIX || s->kind == PURR_SHAPE_DOUBLE_MATRIX ? (count == 16u ? 4u : count == 9u ? 3u : 2u) : s->dim ? count : 0u;
        return purr_view_write_lanes(w, s->kind, dim, doubles ? (const void *)wide : s->kind == PURR_SHAPE_INT ? (const void *)whole : half);
    }
    if (first == '[' || first == '{' || first == '<') {
        const uint32_t count = values_in(++*p);
        const bool begun = first == '[' ? purr_view_write_items(w, count) : first == '{' ? purr_view_write_pairs(w, count / 2u) : purr_view_write_struct(w);
        for (uint32_t i = 0; begun && i < count; i++)
            if (!give(w, p)) return false;
        skip(p);
        ++*p;
        return begun;
    }
    char *next = NULL;
    const long long whole = strtoll(*p, &next, 10);
    if (*next == '.' || *next == 'e') {
        const double wide = strtod(*p, &next);
        *p = next;
        return purr_view_write_float(w, wide);
    }
    *p = next;
    return purr_view_write_int(w, whole);
}

// ---------------------------------------------------------------------------

static const char plain[] =
    "<true, 200, 960, -5, -1234567890123, 0.5, 0.1, (1 -2), (1 2 3), (1 2 3 4), (0.5 1.5), (1 2 3.5), (1 2 3 4), "
    "(0.1 0.2), (0.1 0.2 0.3), (0.1 0.2 0.3 0.4), (0 0 0 1), (0.25 0.5 0.75 1), (1 2 30 40), (1 2 3 4), "
    "(1 2 3 4 5 6 7 8 9), (1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16), (0.1 2 3 4), (0.1 2 3 4 5 6 7 8 9), "
    "(0.1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16), 5, 1, 60000, null, null, 7, 1, [1, 2, 3], [<1, 2>, <3, 4>], 9, null>";

static const char held[] =
    "<\"caf\xC3\xA9\", [1, 2, 3], [<1, 2>, <3, 4.5>], [\"a\", \"\", \"ccc\"], "
    "[<1, (0.1 0.2 0.3), \"one\", [1, 2, 3]>, <2, (4 5 6), \"\", [4, 5, 6]>], [[\"a\", \"b\"], [], [\"c\"]], "
    "{\"one\": 1, \"two\": 2, \"three\": 3}, {5: (1 0 0 1)}, {\"none\": [], \"some\": [4, 5]}, "
    "{7: <9, (1 2 3), \"in a map\", [7, 8, 9]>}, [{\"up\": (0 1 0)}, {}], [3, 4], [\"red\"], [\"x\", \"y\"], [8], \"word\", "
    "[(1 0 0 1), (0 1 0 1)]>";

static const char nothing[] = "<\"\", [], [], [], [], [], {}, {}, {}, {}, [], [], [], [\"\", \"\"], null, null, [(0 0 0 0), (0 0 0 0)]>";

// The worker `name`'s own answer to `value`: what it was given
static void comes_back(match *m, const char *name, const char *value)
{
    static words back;
    const int32_t which = purr_view_schema_find_worker(m->schema, name);
    PURR_REQUIRE(which >= 0);
    const purr_view_worker *worker = &m->schema->workers[which];
    purr_view_command_builder b = {0};
    purr_view_writer w;
    PURR_REQUIRE(purr_view_cmd_begin(&b, m->schema, (uint32_t)worker->inputs));
    purr_view_write_begin(&w, &b, "worker", NULL, NULL);
    const char *p = value;
    const bool gave = purr_view_write_field(&w, 0u) && give(&w, &p);
    if (!gave) printf("%s\n", w.why);
    const uint8_t *bytes = NULL, *result = NULL;
    uint32_t size = 0, stride = 0;
    PURR_REQUIRE(gave && !*p && purr_view_cmd_finish(&b, &bytes, &size));
    const uint64_t id = purr_embed_work(m->e, (uint32_t)which, 0u, bytes, size);
    PURR_REQUIRE(id != 0u);
    purr_embed_work_state state = PURR_EMBED_WORK_PENDING;
    for (int i = 0; i < 600 && state == PURR_EMBED_WORK_PENDING; i++) {
        purr_embed_frame(m->e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
        // A moment for the workers' threads, which hundreds of frames with no pause are over before on a busy machine
#ifdef _WIN32
        Sleep(1);
#else
        nanosleep(&(struct timespec){0, 1000000}, NULL);
#endif
        state = purr_embed_work_result(m->e, id, &result, &size);
    }
    PURR_REQUIRE(state == PURR_EMBED_WORK_RESULT);
    purr_view_packet pkt;
    purr_view_section sec;
    char error[200] = "";
    PURR_REQUIRE(purr_view_packet_open(&pkt, result, size, error, sizeof error));
    PURR_REQUIRE(purr_view_packet_singleton(&pkt, (uint32_t)worker->result, &sec));
    const uint8_t *at = purr_view_section_singleton_value(&sec, &stride);
    const purr_view_field *f = &m->schema->types[worker->result].fields[0];
    PURR_REQUIRE(at != NULL && f->offset + f->size <= stride);
    back.size = 0;
    said_of(&back, m, &pkt, f->shape, at + f->offset);
    if (strcmp(back.at, value) != 0) printf("gave %s\ngot  %s\n", value, back.at);
    PURR_CHECK(strcmp(back.at, value) == 0);
    purr_embed_work_end(m->e, id);
    purr_view_cmd_free(&b);
}

static const purr_view_shape *shape_of(const match *m, const char *type, const char *field)
{
    const purr_view_type *t = purr_view_schema_find_type(m->schema, type);
    const purr_view_field *f = t ? purr_view_type_find_field(t, field, NULL) : NULL;
    return f ? f->shape : NULL;
}

PURR_TEST(embed_shapes_are_the_types_purrc_gave_c)
{
    match m = start();
    PURR_REQUIRE(m.schema != NULL);
#define SHAPED(type_, field_, kind_, dim_)                                                                                                     \
    do {                                                                                                                                       \
        const purr_view_shape *s = shape_of(&m, #type_, #field_);                                                                              \
        const purr_view_field *f = s ? purr_view_type_find_field(purr_view_schema_find_type(m.schema, #type_), #field_, NULL) : NULL;            \
        PURR_REQUIRE(f != NULL);                                                                                                               \
        if (s->kind != PURR_SHAPE_##kind_ || s->dim != (dim_)) printf("%s.%s: %d of %u\n", #type_, #field_, (int)s->kind, (unsigned)s->dim);     \
        PURR_CHECK(s->kind == PURR_SHAPE_##kind_ && s->dim == (dim_));                                                                          \
        PURR_CHECK(s->size == sizeof((type_ *)0)->field_ && f->size == s->size && f->offset == offsetof(type_, field_));                        \
    } while (0)
    SHAPED(Plain, flag, BOOL, 0u);
    SHAPED(Plain, small, BYTE, 1u);
    SHAPED(Plain, letter, CHAR, 0u);
    SHAPED(Plain, whole, INT, 1u);
    SHAPED(Plain, large, LONG, 1u);
    SHAPED(Plain, half, FLOAT, 1u);
    SHAPED(Plain, wide, DOUBLE, 1u);
    SHAPED(Plain, cell, INT, 2u);
    SHAPED(Plain, cell3, INT, 3u);
    SHAPED(Plain, cell4, INT, 4u);
    SHAPED(Plain, at2, FLOAT, 2u);
    SHAPED(Plain, at3, FLOAT, 3u);
    SHAPED(Plain, at4, FLOAT, 4u);
    SHAPED(Plain, far2, DOUBLE, 2u);
    SHAPED(Plain, far3, DOUBLE, 3u);
    SHAPED(Plain, far4, DOUBLE, 4u);
    SHAPED(Plain, turn, QUATERNION, 0u);
    SHAPED(Plain, tint, COLOR, 0u);
    SHAPED(Plain, area, RECT, 0u);
    SHAPED(Plain, m2, MATRIX, 2u);
    SHAPED(Plain, m3, MATRIX, 3u);
    SHAPED(Plain, m4, MATRIX, 4u);
    SHAPED(Plain, d2, DOUBLE_MATRIX, 2u);
    SHAPED(Plain, d3, DOUBLE_MATRIX, 3u);
    SHAPED(Plain, d4, DOUBLE_MATRIX, 4u);
    SHAPED(Plain, team, ENUM, 0u);
    SHAPED(Plain, grip, ENUM, 0u);
    SHAPED(Plain, lane, ENUM, 0u);
    SHAPED(Plain, who, ENTITY, 0u);
    SHAPED(Plain, which, ENTITY, 0u);
    SHAPED(Plain, player, PLAYER, 0u);
    SHAPED(Plain, made, PREFAB, 0u);
    SHAPED(Plain, three, ARRAY, 0u);
    SHAPED(Plain, pair, ARRAY, 0u);
    SHAPED(Plain, some, OPTIONAL, 0u);
    SHAPED(Plain, place, OPTIONAL, 0u);
    SHAPED(Held, text, TEXT, 0u);
    SHAPED(Held, ints, LIST, 0u);
    SHAPED(Held, counts, MAP, 0u);
    SHAPED(Held, skip, SET, 0u);
    SHAPED(Held, two, ARRAY, 0u);
#undef SHAPED

    // What they hold, to the bottom, with the bytes C gives each
    const purr_view_shape *s = shape_of(&m, "Held", "named");
    PURR_REQUIRE(s && s->item && s->value);
    PURR_CHECK(s->item->kind == PURR_SHAPE_INT && s->value->kind == PURR_SHAPE_STRUCT && s->value->size == sizeof(Crate) && s->value->handles);
    s = shape_of(&m, "Held", "rows");
    PURR_CHECK(s && s->item->kind == PURR_SHAPE_LIST && s->item->item->kind == PURR_SHAPE_TEXT && s->item->size == sizeof(purr_list));
    s = shape_of(&m, "Held", "maps");
    PURR_CHECK(s && s->item->kind == PURR_SHAPE_MAP && s->item->value->kind == PURR_SHAPE_FLOAT && s->item->value->dim == 3u);
    s = shape_of(&m, "Held", "tints");
    PURR_CHECK(s && s->item->kind == PURR_SHAPE_ENUM && s->value->kind == PURR_SHAPE_COLOR && s->value->size == 16u);
    PURR_CHECK(s && s->item->ref >= 0 && strcmp(m.schema->enums[s->item->ref].name, "Team") == 0);
    s = shape_of(&m, "Plain", "pair");
    PURR_CHECK(s && s->count == 2u && s->item->size == sizeof(Point) && !s->handles);
    s = shape_of(&m, "Plain", "some");
    PURR_CHECK(s && s->item->kind == PURR_SHAPE_INT && s->size > s->item->size);

    // A command's fields and a worker's are of the same shapes
    const purr_view_type *command = purr_view_schema_find_command(m.schema, "Give");
    PURR_REQUIRE(command && command->field_count == 6u);
    PURR_CHECK(command->fields[2].shape->item->kind == PURR_SHAPE_COLOR && command->fields[3].shape->ref == shape_of(&m, "Plain", "team")->ref);
    PURR_CHECK(command->fields[4].shape->item->size == 1u && command->fields[4].shape->item->kind == PURR_SHAPE_ENUM);
    end(&m);
}

// An int that says what its struct is one of names its numbers, for a program that makes a class of its own of each
PURR_TEST(embed_shapes_a_struct_of_several_kinds_names_them)
{
    match m = start();
    PURR_REQUIRE(m.schema != NULL);
    const char *json = purr_embed_schema(m.e, NULL), *mood = strstr(json, "{\"name\":\"Mood\"");
    PURR_REQUIRE(mood != NULL);
    const char *kinds = strstr(mood, ",\"kinds\":"), *of = strstr(mood, "{\"name\":\"kind\"");
    PURR_REQUIRE(kinds != NULL && of != NULL && of < kinds && kinds < strstr(of, "}")); // Of `kind`, and of no field before it
    const long named = strtol(kinds + strlen(",\"kinds\":"), NULL, 10);
    const char *at = strstr(json, "\"enums\":[");
    for (long i = 0; at && i <= named; i++) at = strstr(at + 1, "{\"name\":");
    PURR_REQUIRE(at != NULL);
    PURR_CHECK(strncmp(at, "{\"name\":\"Mood kinds\",\"size\":4,\"members\":[\"\",\"Calm\",\"Game.Angry\"],\"values\":[0,1,2]}", 82) == 0);
    PURR_CHECK(strstr(kinds + 1, ",\"kinds\":") == NULL); // Only a [Kind] has them
    end(&m);
}

PURR_TEST(embed_shapes_every_value_comes_back_from_the_match)
{
    match m = start();
    PURR_REQUIRE(m.schema != NULL);
    comes_back(&m, "PlainBack", plain);
    comes_back(&m, "HeldBack", held);
    comes_back(&m, "HeldBack", nothing);
    end(&m);
}

PURR_TEST(embed_shapes_a_command_is_read_as_it_was_written)
{
    match m = start();
    PURR_REQUIRE(m.schema != NULL);
    for (int i = 0; i < 4; i++) purr_embed_frame(m.e, 1.0f / 30.0f, NULL, 800.0f, 600.0f);
    const purr_view_type *type = purr_view_schema_find_command(m.schema, "Give"), *everything = purr_view_schema_find_type(m.schema, "Everything");
    PURR_REQUIRE(type && everything);
    char error[200] = "";
    uint32_t size = 0, row = 0, stride = 0;
    const uint8_t *packet = purr_embed_view(m.e, &size), *bytes = NULL, *at = NULL;
    purr_view_packet pkt;
    purr_view_section sec;
    purr_view_entity who;
    PURR_REQUIRE(purr_view_packet_open(&pkt, packet, size, error, sizeof error) && purr_view_packet_component(&pkt, everything->id, &sec));
    PURR_REQUIRE(purr_view_section_row(&sec, 0u, &row, &at) && purr_view_packet_entity(&pkt, row, &who));

    purr_view_command_builder b = {0};
    purr_view_writer w;
    PURR_REQUIRE(purr_view_cmd_begin(&b, m.schema, type->id));
    purr_view_write_begin(&w, &b, "command `Give`", NULL, NULL);
    const char *p = plain;
    PURR_REQUIRE(purr_view_write_field(&w, 0u) && give(&w, &p));
    p = "<1, \"load\", [<1, 2>, <3, 4>, <5, 6>], (1 0.5 0 1)>";
    PURR_REQUIRE(purr_view_write_field(&w, 1u) && give(&w, &p));
    const float tints[] = {1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f};
    PURR_REQUIRE(purr_view_write_field(&w, 2u) && purr_view_write_packed(&w, PURR_SHAPE_COLOR, 0u, tints, 2u));
    PURR_REQUIRE(purr_view_write_field(&w, 3u) && purr_view_write_int(&w, 5));
    const int32_t grips[] = {1, 0, 1};
    PURR_REQUIRE(purr_view_write_field(&w, 4u) && purr_view_write_packed(&w, PURR_SHAPE_INT, 1u, grips, 3u)); // Each made a byte
    PURR_REQUIRE(purr_view_write_field(&w, 5u) && purr_view_write_nothing(&w));
    PURR_REQUIRE(purr_view_cmd_finish(&b, &bytes, &size));
    PURR_REQUIRE(purr_embed_command(m.e, type->id, who.birth, who.lineage, bytes, size));
    purr_view_cmd_free(&b);

    for (int i = 0; i < 6; i++) purr_embed_frame(m.e, 1.0f / 30.0f, NULL, 800.0f, 600.0f);
    packet = purr_embed_view(m.e, &size);
    PURR_REQUIRE(purr_view_packet_open(&pkt, packet, size, error, sizeof error) && purr_view_packet_component(&pkt, everything->id, &sec));
    PURR_REQUIRE(purr_view_section_row(&sec, 0u, &row, &at));
    stride = sec.stride;
    PURR_REQUIRE(at && stride == everything->size);
    static words got;
    got.size = 0;
    said_of(&got, &m, &pkt, everything->fields[0].shape, at + everything->fields[0].offset);
    if (strcmp(got.at, plain) != 0) printf("gave %s\ngot  %s\n", plain, got.at);
    PURR_CHECK(strcmp(got.at, plain) == 0);
    got.size = 0;
    said_of(&got, &m, &pkt, everything->fields[1].shape, at + everything->fields[1].offset);
    static const char kept[] = "<\"load\", [1, 3, 0], [<1, 2>, <3, 4>, <5, 6>], [], [], [], {}, {5: (0 0 1 1)}, {}, {}, [], [], [], [\"\", \"\"], "
                               "null, null, [(1 0.5 0 1), (0 0 0 0)]>";
    if (strcmp(got.at, kept) != 0) printf("got  %s\n", got.at);
    PURR_CHECK(strcmp(got.at, kept) == 0);
    end(&m);
}

PURR_TEST(embed_shapes_a_command_keeps_what_its_arrays_hold)
{
    match m = start();
    PURR_REQUIRE(m.schema != NULL);
    for (int i = 0; i < 4; i++) purr_embed_frame(m.e, 1.0f / 30.0f, NULL, 800.0f, 600.0f);
    const purr_view_type *type = purr_view_schema_find_command(m.schema, "Carry"), *carried = purr_view_schema_find_type(m.schema, "Carried");
    PURR_REQUIRE(type && carried);
    char error[200] = "";
    uint32_t size = 0, row = 0;
    const uint8_t *packet = purr_embed_view(m.e, &size), *bytes = NULL, *at = NULL;
    purr_view_packet pkt;
    purr_view_section sec;
    purr_view_entity who;
    PURR_REQUIRE(purr_view_packet_open(&pkt, packet, size, error, sizeof error) && purr_view_packet_component(&pkt, carried->id, &sec));
    PURR_REQUIRE(purr_view_section_row(&sec, 0u, &row, &at) && purr_view_packet_entity(&pkt, row, &who));

    static const char bag[] = "<[[\"a\", \"\"], [\"c\", \"hello\"]], [[], [<1, 2>, <3, 4>]], [<\"left\", [1, 2, 3], null>, <\"right\", [], \"torn\">], "
                              "[[<\"\", [], null>, <\"last\", [7], \"\">]]>";
    purr_view_command_builder b = {0};
    purr_view_writer w;
    PURR_REQUIRE(purr_view_cmd_begin(&b, m.schema, type->id));
    purr_view_write_begin(&w, &b, "command `Carry`", NULL, NULL);
    const char *p = bag;
    PURR_REQUIRE(purr_view_write_field(&w, 0u) && give(&w, &p) && !*p);
    p = "[[[1, 2], [3, 4, 5]]]";
    PURR_REQUIRE(purr_view_write_field(&w, 1u) && give(&w, &p) && !*p);
    PURR_REQUIRE(purr_view_cmd_finish(&b, &bytes, &size));

    // One that names an entry its tail hasn't isn't sent, however deep it is
    const uint32_t deepest = type->fields[0].offset + (uint32_t)(offsetof(Bag, deep) + sizeof(Pocket) + offsetof(Pocket, label));
    const uint32_t none = 1000u;
    uint8_t *wrong = malloc(size);
    PURR_REQUIRE(wrong != NULL);
    memcpy(wrong, bytes, size);
    memcpy(wrong + deepest, &none, sizeof none);
    PURR_CHECK(!purr_embed_command(m.e, type->id, who.birth, who.lineage, wrong, size));
    PURR_CHECK(purr_embed_refused(m.e)[0] != 0);
    free(wrong);

    PURR_REQUIRE(purr_embed_command(m.e, type->id, who.birth, who.lineage, bytes, size));
    purr_view_cmd_free(&b);
    for (int i = 0; i < 6; i++) purr_embed_frame(m.e, 1.0f / 30.0f, NULL, 800.0f, 600.0f);
    packet = purr_embed_view(m.e, &size);
    PURR_REQUIRE(purr_view_packet_open(&pkt, packet, size, error, sizeof error) && purr_view_packet_component(&pkt, carried->id, &sec));
    PURR_REQUIRE(purr_view_section_row(&sec, 0u, &row, &at));
    static words got;
    got.size = 0;
    said_of(&got, &m, &pkt, carried->fields[0].shape, at + carried->fields[0].offset);
    if (strcmp(got.at, bag) != 0) printf("gave %s\ngot  %s\n", bag, got.at);
    PURR_CHECK(strcmp(got.at, bag) == 0);
    got.size = 0;
    said_of(&got, &m, &pkt, carried->fields[1].shape, at + carried->fields[1].offset);
    if (strcmp(got.at, "[3, 4, 5]") != 0) printf("got  %s\n", got.at);
    PURR_CHECK(strcmp(got.at, "[3, 4, 5]") == 0);
    end(&m);
}

PURR_TEST(embed_shapes_the_console_reads_and_sends_each_number_of_a_vector)
{
    match m = start();
    PURR_REQUIRE(m.schema != NULL);
    for (int i = 0; i < 4; i++) purr_embed_frame(m.e, 1.0f / 30.0f, NULL, 800.0f, 600.0f);
    const char *said = purr_embed_console(m.e, "Aim 1.5,-2,1e300 Tight Far", 0);
    if (!strstr(said, "Sent")) printf("said %s\n", said);
    PURR_CHECK(strstr(said, "Sent") != NULL);
    for (int i = 0; i < 6; i++) purr_embed_frame(m.e, 1.0f / 30.0f, NULL, 800.0f, 600.0f);
    said = purr_embed_console(m.e, "inspect 0", 0);
    if (!strstr(said, "grip=1 lane=60000 at=1.5,-2,1e+300")) printf("said %s\n", said);
    PURR_CHECK(strstr(said, "grip=1 lane=60000 at=1.5,-2,1e+300") != NULL);
    end(&m);
}

// What an engine calls these: its own names
static void named(void *user, const purr_view_shape *s, char *out, const size_t size)
{
    (void)user;
    if (s->kind == PURR_SHAPE_FLOAT && s->dim == 3u) snprintf(out, size, "a Vector3");
    if (s->kind == PURR_SHAPE_LIST) snprintf(out, size, "an Array (`%s`)", s->type_name);
}

PURR_TEST(embed_shapes_say_what_a_value_should_have_been)
{
    static const struct { const char *worker, *value, *why; } wrong[] = {
        {"PlainBack", "<1>", "worker `W` takes a bool for `given.flag`, not 1"},
        {"PlainBack", "<true, 256>", "worker `W` takes a byte from 0 to 255 for `given.small`, not 256"},
        {"PlainBack", "<true, 1, 1, 3000000000>", "worker `W` takes an int from -2147483648 to 2147483647 for `given.whole`, not 3000000000"},
        {"PlainBack", "<true, 1, 1, 2.5>", "worker `W` takes an int for `given.whole`, not the float 2.5"},
        {"PlainBack", "<true, 1, 1, \"four\">", "worker `W` takes an int for `given.whole`, not the text \"four\""},
        {"PlainBack", "<true, 1, 1, 1, 1, 1, 1, 7>", "worker `W` takes an int2 for `given.cell`, not 7"},
        {"PlainBack", "<true, 1, 1, 1, 1, 1, 1, (1 2), (1 2 3), (1 2 3 4), (1 2), (1 2)>", "worker `W` takes a Vector3 for `given.at3`, not a float2"},
        {"HeldBack", "<4>", "worker `W` takes a string for `given.text`, not 4"},
        {"HeldBack", "<\"\", 4>", "worker `W` takes an Array (`List<int>`) for `given.ints`, not 4"},
        {"HeldBack", "<\"\", [1, 2, true]>", "worker `W` takes an int for `given.ints[2]`, not true"},
        {"HeldBack", "<\"\", [], [<1, 2>, <3, null>]>", "worker `W` takes a float for `given.points[1].y`, not nothing"},
        {"HeldBack", "<\"\", [], [], [], [<1, (1 2 3), \"\", [1, 2]>]>", "worker `W` takes an int[3] for `given.crates[0].marks`, not 2 values"},
        {"HeldBack", "<\"\", [], [], [], [], [], {\"a\": 1, \"b\": \"c\"}>", "worker `W` takes an int for `given.counts[1]'s value`, not the text \"c\""},
        {"HeldBack", "<\"\", [], [], [], [], [], {1: 1}>", "worker `W` takes a string for `given.counts[0]'s key`, not 1"},
        {"HeldBack", "<\"\", [], [], [], [], [], [1]>", "worker `W` takes a Map<string, int> for `given.counts`, not 1 value"},
        {"HeldBack", "<\"\xC3\">", "worker `W` was given text for `given.text` that isn't UTF-8"},
        {"Lit", "[1]", "worker `W` takes a Grid2<byte> for `cells`, which can't be given from here. Take a list, and fill the grid from it, in its place"},
    };
    match m = start();
    PURR_REQUIRE(m.schema != NULL);
    purr_view_command_builder b = {0};
    purr_view_writer w;
    const uint8_t *bytes = NULL;
    uint32_t size = 0;
    for (size_t i = 0; i < sizeof wrong / sizeof *wrong; i++) {
        const int32_t which = purr_view_schema_find_worker(m.schema, wrong[i].worker);
        PURR_REQUIRE(which >= 0 && purr_view_cmd_begin(&b, m.schema, (uint32_t)m.schema->workers[which].inputs));
        purr_view_write_begin(&w, &b, "worker `W`", named, NULL);
        const char *p = wrong[i].value;
        PURR_CHECK(!(purr_view_write_field(&w, 0u) && give(&w, &p)));
        if (strcmp(w.why, wrong[i].why) != 0) printf("wanted %s\ngot    %s\n", wrong[i].why, w.why);
        PURR_CHECK(strcmp(w.why, wrong[i].why) == 0);
        PURR_CHECK(!purr_view_write_int(&w, 1) && !purr_view_write_field(&w, 0u) && !purr_view_cmd_finish(&b, &bytes, &size));
        PURR_CHECK(strcmp(w.why, wrong[i].why) == 0); // The first thing wrong is the one said
    }

    // A struct without one of its fields, a value said in part, one too many, and a prefab the game hasn't
    const int32_t back = purr_view_schema_find_worker(m.schema, "PlainBack");
    PURR_REQUIRE(back >= 0);
    const uint32_t inputs = (uint32_t)m.schema->workers[back].inputs;
    PURR_REQUIRE(purr_view_cmd_begin(&b, m.schema, inputs));
    purr_view_write_begin(&w, &b, "worker `W`", NULL, NULL);
    PURR_CHECK(purr_view_write_field(&w, 0u) && !purr_view_write_next_field(&w) && purr_view_write_struct(&w) && purr_view_write_bool(&w, true));
    PURR_CHECK(purr_view_write_next_field(&w) && strcmp(purr_view_write_next_field(&w)->name, "small") == 0);
    PURR_CHECK(!purr_view_write_missing(&w) && strcmp(w.why, "worker `W` was given no `given.small`: a `Plain` needs each of its fields") == 0);
    PURR_REQUIRE(purr_view_cmd_begin(&b, m.schema, inputs));
    purr_view_write_begin(&w, &b, "worker `W`", NULL, NULL);
    PURR_CHECK(purr_view_write_field(&w, 0u) && purr_view_write_struct(&w) && !purr_view_cmd_finish(&b, &bytes, &size));
    PURR_CHECK(!purr_view_write_field(&w, 0u) && strcmp(w.why, "worker `W` was given nothing for `given.flag`") == 0);
    PURR_REQUIRE(purr_view_cmd_begin(&b, m.schema, inputs));
    purr_view_write_begin(&w, &b, "worker `W`", NULL, NULL);
    PURR_CHECK(!purr_view_write_int(&w, 1) && strcmp(w.why, "worker `W` was given more than it takes") == 0);
    PURR_CHECK(m.schema->prefab_count == 1u);
    purr_view_cmd_free(&b);
    end(&m);
}

// Numbers side by side already: copied whole where they're the game's, made its own where they aren't
PURR_TEST(embed_shapes_packed_values)
{
    match m = start();
    PURR_REQUIRE(m.schema != NULL);
    const int32_t which = purr_view_schema_find_worker(m.schema, "HeldBack");
    PURR_REQUIRE(which >= 0);
    const purr_view_type *inputs = &m.schema->types[m.schema->workers[which].inputs], *type = purr_view_schema_find_type(m.schema, "Held");
    PURR_REQUIRE(type != NULL);
    purr_view_command_builder b = {0};
    purr_view_writer w;
    PURR_REQUIRE(purr_view_cmd_begin(&b, m.schema, inputs->id));
    purr_view_write_begin(&w, &b, "worker", NULL, NULL);
    PURR_REQUIRE(purr_view_write_field(&w, 0u) && purr_view_write_struct(&w));
    const int64_t longs[] = {1, 2, 3}, far[] = {1, INT64_C(5000000000)};
    const int32_t ints[] = {7, 8};
    const float reds[] = {1.0f, 0.0f, 0.0f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f};
    while (purr_view_write_next(&w)) {
        const purr_view_field *f = purr_view_write_next_field(&w);
        PURR_REQUIRE(f != NULL);
        const bool is_ints = strcmp(f->name, "ints") == 0, skip_ = strcmp(f->name, "skip") == 0;
        const bool ok = is_ints                            ? purr_view_write_packed(&w, PURR_SHAPE_LONG, 1u, longs, 3u)
                        : skip_                            ? purr_view_write_packed(&w, PURR_SHAPE_INT, 1u, ints, 2u)
                        : strcmp(f->name, "colors") == 0   ? purr_view_write_packed_bytes(&w, reds, 16u, 2u)
                        : f->shape->kind == PURR_SHAPE_ARRAY ? purr_view_write_items(&w, 2u) && purr_view_write_nothing(&w) && purr_view_write_nothing(&w)
                                                           : purr_view_write_nothing(&w);
        PURR_REQUIRE(ok);
    }
    const uint8_t *bytes = NULL;
    uint32_t size = 0;
    PURR_REQUIRE(purr_view_cmd_finish(&b, &bytes, &size) && size > inputs->size);
    uint32_t count = 0;
    memcpy(&count, bytes + inputs->size, 4u);
    PURR_CHECK(count == 2u); // The ints and the set: an empty one has no bytes of its own
    float red[8];
    const purr_view_field *colors = purr_view_type_find_field(type, "colors", NULL);
    PURR_REQUIRE(colors != NULL);
    memcpy(red, bytes + inputs->fields[0].offset + colors->offset, sizeof red);
    PURR_CHECK(red[0] == 1.0f && red[4] == 0.5f && red[7] == 1.0f);

    PURR_REQUIRE(purr_view_cmd_begin(&b, m.schema, inputs->id));
    purr_view_write_begin(&w, &b, "worker", NULL, NULL);
    PURR_REQUIRE(purr_view_write_field(&w, 0u) && purr_view_write_struct(&w) && purr_view_write_nothing(&w));
    PURR_CHECK(!purr_view_write_packed(&w, PURR_SHAPE_LONG, 1u, far, 2u));
    PURR_CHECK(strcmp(w.why, "worker takes an int from -2147483648 to 2147483647 for `given.ints[1]`, not 5000000000") == 0);
    purr_view_cmd_free(&b);
    end(&m);
}
