// The game's C# for Unity's Purr package (unity_code.h).

#include "unity_code.h"

#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "build_threads.h"
#include "csharp_data.h"
#include "json.h"
#include "unity_assets.h"
#include "unity_names.h"
#include "say.h"
#include "sys.h"
#include "purr/sha256.h"

// Unity's side of the game's types (components, live singletons, events heard as objects, commands sent as objects,
// and the layouts the packet has): PurrNet.Cheetah.Authoring, apart from the data structs game C# and scripts share
// (PurrNet.Cheetah.Game, write_data). Outside PurrNet.Cheetah.Game, so no Purr namespace's data structs (PurrNet.Cheetah.Game.<namespace>) can meet it.
#define AUTHORING "PurrNet.Cheetah.Authoring"

// ---------------------------------------------------------------------------
// Text

typedef struct out {
    char *s;
    size_t n, capacity;
} out;

static void putn(out *o, const char *s, const size_t n)
{
    if (o->n + n + 1 > o->capacity) {
        o->capacity = (o->n + n + 1) * 2;
        o->s = realloc(o->s, o->capacity);
        if (!o->s) abort();
    }
    memcpy(o->s + o->n, s, n);
    o->n += n;
    o->s[o->n] = '\0';
}

static void puts_(out *o, const char *s)
{
    putn(o, s, strlen(s));
}

static void putf(out *o, const char *format, ...) __attribute__((format(printf, 2, 3)));

static void putf(out *o, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    va_list again;
    va_copy(again, args);
    char line[512];
    const int n = vsnprintf(line, sizeof line, format, args);
    va_end(args);
    if (n < 0) {
        va_end(again);
        return;
    }
    if ((size_t)n < sizeof line) {
        putn(o, line, (size_t)n);
    } else {
        char *big = malloc((size_t)n + 1);
        if (!big) abort();
        vsnprintf(big, (size_t)n + 1, format, again);
        putn(o, big, (size_t)n);
        free(big);
    }
    va_end(again);
}

static char *copy(const char *s)
{
    const size_t n = strlen(s) + 1;
    char *c = malloc(n);
    if (!c) abort();
    memcpy(c, s, n);
    return c;
}

// A C# string literal's inside: backslashes and quotes escaped.
static void put_escaped(out *o, const char *s)
{
    for (; s && *s; s++) {
        if (*s == '\\' || *s == '"') putn(o, "\\", 1);
        putn(o, s, 1);
    }
}

// ---------------------------------------------------------------------------
// Names: unity_names.h's

void unity_code_guid(const char *name, char guid[33])
{
    out o = {0};
    puts_(&o, "purr component ");
    puts_(&o, name);
    uint8_t digest[32];
    purr_sha256_of(o.s, o.n, digest);
    free(o.s);
    for (int i = 0; i < 16; i++) snprintf(guid + i * 2, 3, "%02x", (unsigned)digest[i]);
}

// ---------------------------------------------------------------------------
// The schema

typedef struct field {
    const char *name, *type, *kind;
    int ref, shape; // Its shape's place in the schema's
    uint32_t offset, size, element;
} field;

typedef struct type {
    const char *name, *kind;
    uint32_t size;
    bool scene;
    uint8_t *defaults; // Its declared defaults' bytes, `size` of them; NULL without
    field *fields;
    int field_count;
    const char *bare, *ns, *cs; // Its name without " local", its C# namespace (NULL for none) and its C# name
    char *const *ids;           // Its fields' C# names (unity_names.h)
    char *const *local_ids;     // ...and its local part's fields' in its class, or NULL
    int local;            // A match component's or singleton's local fields: their type, or -1
    bool live;            // A struct Unity code has as a C# struct of its own (write_struct), its layout its Value
    // What class of the package it is, its value the class's nested Value: a PurrComponent (an authored match
    // component), a PurrSingleton, a PurrEvent (an event this machine hears) or a PurrCommand; or none, a struct
    const char *base;
    bool component;
    // Declared in the game's C# (its Purr from Library/Purr/csharp/): a C# struct of the project's own already, so no
    // C# is written of it, and a field of another type that holds one is that type's bytes alone
    bool csharp;
    // A simulated class of the game's C# (the schema's "identities" names its component): the class is what Unity's
    // objects hold, so the package has no component script of it, no entry in components.json and no class to
    // register; Unity's side finds the game's class by the name the schema gives
    bool identity;
    bool scripted; // Not a component in this schema, but its component script is kept (unity_code_add)
    // What kind of data struct dev.purrnet.cheetah.generated has of it for game C# and scripts (PurrNet.Cheetah.Game.Ball, write_data): the
    // outline's kind of a type a file of the game's or a package's declares; NULL for none
    const char *data;
    int data_index; // Dense index among types with `data != NULL`, so adding/removing Unity scenes never shifts ReadN/PutN names
    bool builtin; // Purr's own (PurrNet.Cheetah.Api has it: PurrNet.Cheetah.Owner)
    // A component local entities have (a placement, the schema's "placement" of it, names it by "of"): scripts write it
    // whole on a local entity (PurrEntity.Set), so its data struct has a Put
    bool placed;
} type;

typedef struct enumeration {
    const char *name;
    const json *members, *values;
    char *full;           // global::PurrNet.Cheetah.Game...
    const char *ns, *cs;  // Its C# namespace (NULL for none) and name
    char *const *ids;     // Its members' C# names, NULL for one left out
    int names_count;      // ...how many
    uint32_t size;        // Its bytes, as the game's C lays it out: 1 or 2 for `enum Voxel : byte` or `: ushort`, else 4
} enumeration;

struct ctype;
struct shape;

// The outline's declarations by name: a game has hundreds, and each of its fields asks for its own, so that going through
// them all took most of the time its C# did
typedef struct declared_names {
    const json *list;  // The declarations, or NULL
    int *first, *next; // The first a name's hash chooses, of `slots` (a power of two), and after each the next; -1 for none
    uint32_t slots;
} declared_names;

typedef struct game {
    const unity_mappings *mappings; // What the game's packages say of their components in Unity
    unity_cs_names names;           // The C# names of its types, fields and members (unity_names.h)
    type *types;
    int type_count;
    enumeration *enums;
    int enum_count;
    const json *laid;    // The schema's shapes: what its fields are and hold
    const json *outline; // print_outline's declarations, or NULL
    declared_names declared;
    const char *project;  // The Unity project's folder, or NULL
    const unity_package *packages; // The game's packages, whose folders hold their files
    int package_count;
    struct ctype **trees; // Every type tree made, freed with the game
    int tree_count;
    struct shape *shapes; // components.json's
    int shape_count;
} game;

static const char *str(const json *object, const char *key)
{
    const char *s = json_str(json_get(object, key));
    return s ? s : "";
}

static uint32_t number(const json *object, const char *key, const double otherwise)
{
    const json *v = json_get(object, key);
    const double d = v && v->kind == JSON_NUMBER ? v->number : otherwise;
    return d >= 0 && d <= 4294967295.0 ? (uint32_t)d : 0;
}

static bool starts(const char *s, const char *prefix)
{
    return strncmp(s, prefix, strlen(prefix)) == 0;
}

static int hex(const char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

// Whether `path` (as print_outline names a declaration's file) is under `folder`, from the project or wherever
static bool in_folder(const char *path, const char *folder)
{
    const size_t n = strlen(folder);
    for (const char *at = path; *at; at++) {
        if (at != path && at[-1] != '/' && at[-1] != '\\') continue;
        size_t k = 0;
        while (k < n && at[k] && (at[k] == folder[k] || (at[k] == '\\' && folder[k] == '/'))) k++;
        if (k == n) return true;
    }
    return false;
}

static uint32_t declared_slot(const declared_names *n, const char *name)
{
    uint32_t h = 2166136261u;
    for (; *name; name++) h = (h ^ (uint8_t)*name) * 16777619u;
    return h & (n->slots - 1u);
}

static declared_names declared_names_of(const json *outline)
{
    declared_names n = {.list = json_get(outline, "declarations"), .slots = 64};
    if (!n.list || n.list->kind != JSON_ARRAY) return (declared_names){0};
    while (n.slots < (uint32_t)n.list->count) n.slots *= 2;
    n.first = malloc(sizeof *n.first * n.slots);
    n.next = malloc(sizeof *n.next * ((size_t)n.list->count + 1u));
    if (!n.first || !n.next) abort();
    for (uint32_t i = 0; i < n.slots; i++) n.first[i] = -1;
    for (int i = n.list->count - 1; i >= 0; i--) { // From the last, so each slot's are in their order
        const uint32_t slot = declared_slot(&n, str(n.list->items[i], "name"));
        n.next[i] = n.first[slot];
        n.first[slot] = i;
    }
    return n;
}

static void declared_names_free(declared_names *n)
{
    free(n->first);
    free(n->next);
    *n = (declared_names){0};
}

// The next declaration called `name` after `was` (NULL: the first), `at` its place in the list, or NULL
static const json *declared_named(const declared_names *n, const char *name, const json *was, int *at)
{
    if (!n->list) return NULL;
    for (*at = was ? n->next[*at] : n->first[declared_slot(n, name)]; *at >= 0; *at = n->next[*at]) {
        if (strcmp(str(n->list->items[*at], "name"), name) == 0) return n->list->items[*at];
    }
    return NULL;
}

static bool declares_type(const json *d)
{
    static const char *const kinds[] = {"component", "singleton", "struct", "event", "command", "input", "scene"};
    for (size_t i = 0; i < sizeof kinds / sizeof kinds[0]; i++) {
        if (strcmp(str(d, "kind"), kinds[i]) == 0) return true;
    }
    return false;
}

// The outline's declaration of the type `name` (a component, singleton, event, command, input, scene or struct), or
// NULL for one no file declares: Purr's own (built-in) types
static const json *declared_type(const declared_names *declared, const char *name)
{
    int at;
    for (const json *d = declared_named(declared, name, NULL, &at); d; d = declared_named(declared, name, d, &at)) {
        if (declares_type(d)) return d;
    }
    return NULL;
}
static const json *declaration(const game *g, const char *name, const char *kind);

// Enum `i`'s bytes as the game's C lays it out: a field's of it in the schema, else what the outline says of its
// declaration (`enum Voxel : byte`, which a grid alone may hold), else an int's
static uint32_t enum_size(const game *g, const int i)
{
    for (int k = 0; g->laid && g->laid->kind == JSON_ARRAY && k < g->laid->count; k++) {
        const json *shape = g->laid->items[k];
        const char *kind = str(shape, "kind");
        if (json_int(json_get(shape, "ref"), -1) == i && (strcmp(kind, "enum") == 0 || strcmp(kind, "prefab") == 0)) return number(shape, "size", 4);
    }
    const json *declared = g->outline ? declaration(g, g->enums[i].name, "enum") : NULL;
    const int size = declared ? json_int(json_get(declared, "size"), 4) : 4;
    return size == 1 || size == 2 ? (uint32_t)size : 4u;
}

// Whether the game declares the enum `flags enum`, as the outline says: a value is any of its members together, so
// its C# is [Flags] (Unity's Inspector then ticks several) and the bake writes a value that is no one member's
static bool enum_flags(const game *g, const enumeration *e)
{
    const json *declared = g->outline ? declaration(g, e->name, "enum") : NULL;
    const json *flags = declared ? json_get(declared, "flags") : NULL;
    return flags && flags->kind == JSON_TRUE;
}

// Whether the enum's members are what the project holds, and no code's: a Prefab's are its prefabs and scenes, and a
// ScriptableObject class's data type's its assets, each after a first one that is none ("no prefab", whose space no
// declared name has). The C# has the first alone: a scene, a prefab or an asset added would otherwise have Unity
// compile and load every script again for names no script uses. What needs one reads it from the schema.
static bool enum_content(const game *g, const enumeration *e)
{
    const char *none = e->members && e->members->kind == JSON_ARRAY && e->members->count ? json_str(e->members->items[0]) : NULL;
    if (!none || !strchr(none, ' ')) return false;
    const json *declared = declaration(g, e->name, "enum");
    return declared ? in_folder(str(declared, "file"), UNITY_CSHARP_FOLDER) : strcmp(e->name, "Prefab") == 0;
}

static bool read_game(const json *schema, game *g)
{
    const json *types = json_get(schema, "types"), *enums = json_get(schema, "enums");
    if (!types || types->kind != JSON_ARRAY || !unity_cs_read(schema, &g->names)) return false;
    g->laid = json_get(schema, "shapes");
    g->types = calloc((size_t)types->count + 1, sizeof *g->types);
    if (!g->types) abort();
    g->type_count = types->count;
    int next_data = 0;
    for (int i = 0; i < types->count; i++) {
        const json *j = types->items[i];
        type *t = &g->types[i];
        t->name = str(j, "name");
        t->kind = str(j, "kind");
        t->size = number(j, "size", 0);
        const json *scene = json_get(j, "scene");
        t->scene = scene && scene->kind == JSON_TRUE;
        const char *defaults = str(j, "defaults");
        if (t->size && strlen(defaults) == (size_t)t->size * 2) {
            t->defaults = malloc(t->size);
            if (!t->defaults) abort();
            for (uint32_t k = 0; k < t->size; k++) {
                const int hi = hex(defaults[k * 2]), lo = hex(defaults[k * 2 + 1]);
                if (hi < 0 || lo < 0) {
                    free(t->defaults);
                    t->defaults = NULL;
                    break;
                }
                t->defaults[k] = (uint8_t)(hi * 16 + lo);
            }
        }
        const json *fields = json_get(j, "fields");
        const int count = fields && fields->kind == JSON_ARRAY ? fields->count : 0;
        t->fields = calloc((size_t)count + 1, sizeof *t->fields);
        if (!t->fields) abort();
        t->field_count = count;
        for (int k = 0; k < count; k++) {
            const json *f = fields->items[k];
            field *fd = &t->fields[k];
            fd->name = str(f, "name");
            fd->type = str(f, "type");
            fd->kind = str(f, "kind");
            const json *ref = json_get(f, "ref");
            fd->ref = ref && ref->kind == JSON_NUMBER ? (int)ref->number : -1;
            fd->offset = number(f, "offset", 0);
            fd->size = number(f, "size", 0);
            fd->element = number(f, "element", 0);
            fd->shape = json_int(json_get(f, "shape"), -1);
        }
        const json *local_of = json_get(j, "local");
        t->local = local_of && local_of->kind == JSON_NUMBER && local_of->number >= 0 ? (int)local_of->number : -1;
        // Its names, and which class of the package it is
        const unity_cs_type *n = &g->names.types[i];
        t->bare = n->bare;
        t->ns = n->ns;
        t->cs = n->cs;
        t->ids = n->ids;
        t->local_ids = n->local_ids;
        t->component = n->component;
        t->base = n->base;
        t->live = n->live;
        // Declared in the Purr the game's C# was lowered to (UNITY_CSHARP_FOLDER), or in a file of the game's or a package's
        // (a data struct of dev.purrnet.cheetah.generated's), or by Purr itself or purr's own Library/Purr (none)
        // A component's local placement is the component on local entities, which the component's own type stands for
        // everywhere: nothing of the package's is of it
        const bool placement = strcmp(t->kind, "placement") == 0;
        const json *declared = g->outline && strcmp(t->kind, "local") != 0 && !placement ? declared_type(&g->declared, t->bare) : NULL;
        const char *file = declared ? str(declared, "file") : "";
        t->csharp = declared && in_folder(file, UNITY_CSHARP_FOLDER);
        t->data = declared && !t->csharp && !in_folder(file, "Library/Purr/") ? str(declared, "kind") : NULL;
        // ...but a package's event the API has its own struct for (`Touched`) has none here, nor a reader
        if (t->data && csharp_data_stood_for(t->bare)) t->data = NULL;
        t->data_index = t->data ? next_data++ : -1;
        t->builtin = !declared && strcmp(t->kind, "local") != 0 && !placement;
    }
    const json *identities = json_get(schema, "identities");
    for (int k = 0; identities && identities->kind == JSON_ARRAY && k < identities->count; k++) {
        const char *name = json_str(json_get(identities->items[k], "name"));
        for (int i = 0; name && i < g->type_count; i++) {
            if (g->types[i].component && strcmp(g->types[i].bare, name) == 0) g->types[i].identity = true;
        }
    }
    for (int i = 0; i < g->type_count; i++) {
        type *t = &g->types[i];
        if (t->local >= g->type_count || (t->local >= 0 && strcmp(g->types[t->local].kind, "local") != 0)) t->local = -1;
        const int of = strcmp(t->kind, "placement") == 0 ? json_int(json_get(types->items[i], "of"), -1) : -1;
        if (of >= 0 && of < g->type_count && strcmp(g->types[of].kind, "component") == 0) g->types[of].placed = true;
    }
    g->enum_count = enums && enums->kind == JSON_ARRAY ? enums->count : 0;
    g->enums = calloc((size_t)g->enum_count + 1, sizeof *g->enums);
    if (!g->enums) abort();
    for (int i = 0; i < g->enum_count; i++) {
        enumeration *e = &g->enums[i];
        e->name = str(enums->items[i], "name");
        e->members = json_get(enums->items[i], "members");
        e->values = json_get(enums->items[i], "values");
        const unity_cs_enum *n = &g->names.enums[i];
        e->ns = n->ns;
        e->cs = n->cs;
        e->ids = n->ids;
        e->names_count = n->member_count;
        out o = {0};
        putf(&o, "global::PurrNet.Cheetah.Game.%s%s%s", e->ns ? e->ns : "", e->ns ? "." : "", e->cs);
        e->full = o.s;
        e->size = enum_size(g, i);
    }
    return true;
}

static void free_game(game *g)
{
    for (int i = 0; i < g->type_count; i++) {
        free(g->types[i].defaults);
        free(g->types[i].fields);
    }
    free(g->types);
    for (int i = 0; i < g->enum_count; i++) free(g->enums[i].full);
    free(g->enums);
    unity_cs_free(&g->names);
    declared_names_free(&g->declared);
}

// A type's C# name where a field holds it: a class's value is its Value. malloc'd.
static char *full_name(const type *t)
{
    out o = {0};
    putf(&o, "global::" AUTHORING ".%s%s%s%s", t->ns ? t->ns : "", t->ns ? "." : "", t->cs, t->base || t->live ? ".Value" : "");
    return o.s;
}

// ---------------------------------------------------------------------------
// Types, as the schema's shapes say them, as trees

typedef enum ckind {
    CK_UNKNOWN,
    CK_PRIM,
    CK_STRING,
    CK_ENTITY,
    CK_ENUM,
    CK_STRUCT,
    CK_LIST,
    CK_SET,
    CK_MAP,
    CK_GRID,
    CK_ARRAY,
    CK_RESOURCE, // A handle of what this machine has (csharp_data_resource): in data structs alone
    CK_OPTIONAL, // T?: its value, then a byte saying whether it has one (elem the value's), in data structs alone
} ckind;

typedef struct ctype {
    ckind kind;
    int prim;                   // CK_PRIM: its place in prims
    int ref;                    // CK_STRUCT: the type; CK_ENUM: the enum
    struct ctype *elem, *value; // A list's, set's, array's or grid's element, a map's key; a map's value
    int dims;                   // A grid's: 2 or 3
    int length;                 // An array's
    uint32_t size;              // Its bytes, as the game's C lays it out
    char *purr;                 // As the schema writes it, without what's after a '#'
} ctype;

// The scalars and vectors: C#'s type, and how the converter reads Unity's YAML of one ("form"). "literal" is one Unity
// holds as a Purr value in text.
static const struct prim {
    const char *purr, *cs;
    uint32_t size;
    const char *form;
} prims[] = {
    {"bool", "bool", 1, "bool"}, {"byte", "byte", 1, "number"}, {"int", "int", 4, "number"}, {"char", "int", 4, "char"},
    {"long", "long", 8, "number"}, {"float", "float", 4, "number"}, {"double", "double", 8, "number"},
    {"PlayerID", "uint", 4, "number"}, {"float2", "global::UnityEngine.Vector2", 8, "float2"},
    {"float3", "global::UnityEngine.Vector3", 12, "float3"}, {"float4", "global::UnityEngine.Vector4", 16, "float4"},
    {"int2", "global::UnityEngine.Vector2Int", 8, "int2"}, {"int3", "global::UnityEngine.Vector3Int", 12, "int3"},
    {"quaternion", "global::UnityEngine.Quaternion", 16, "quaternion"}, {"Color", "global::UnityEngine.Color", 16, "color"},
    {"Rect", "global::UnityEngine.Rect", 16, "literal"}, {"float4x4", "global::UnityEngine.Matrix4x4", 64, "literal"},
};

// Purr's handles of what this machine has, which a data struct holds (csharp_data_resource): meshes, C's resident
// state and Unity's own objects. A CK_RESOURCE's `purr` names it.

// Whether resource `t` is one of Unity's objects, which a data struct reads back from the runner's table
static bool unity_object(const struct ctype *t)
{
    return strncmp(t->purr, "UnityEngine.", 12) == 0;
}

// Whether entity `t` is the local world's (a LocalEntity), whose handles are a namespace of their own: the runtime's
// PurrLocalEntityId, never taken for a match entity's PurrEntityId
static bool local_entity(const struct ctype *t)
{
    return t->kind == CK_ENTITY && strcmp(t->purr, "LocalEntity") == 0;
}

static ctype *new_ctype(game *g, const char *purr, const size_t n)
{
    ctype *t = calloc(1, sizeof *t);
    if (!t) abort();
    t->prim = t->ref = -1;
    t->purr = malloc(n + 1);
    if (!t->purr) abort();
    memcpy(t->purr, purr, n);
    t->purr[n] = '\0';
    g->trees = realloc(g->trees, sizeof *g->trees * (size_t)(g->tree_count + 1));
    if (!g->trees) abort();
    g->trees[g->tree_count++] = t;
    return t;
}

// The schema's shape `index` as C# is written of it: CK_UNKNOWN for what it has none of, and
// for what holds that
static ctype *shape_ctype(game *g, const int index)
{
    static const struct { const char *word; ckind kind; } words[] = {
        {"enum", CK_ENUM}, {"prefab", CK_ENUM}, {"struct", CK_STRUCT}, {"optional", CK_OPTIONAL}, {"text", CK_STRING}, {"list", CK_LIST}, {"map", CK_MAP},
        {"set", CK_SET}, {"grid", CK_GRID}, {"array", CK_ARRAY}, {"entity", CK_ENTITY}, {"localEntity", CK_ENTITY},
    };
    const json *shape = index >= 0 && g->laid && g->laid->kind == JSON_ARRAY && index < g->laid->count ? g->laid->items[index] : NULL;
    const char *name = shape ? str(shape, "type") : "", *word = shape ? str(shape, "kind") : "";
    ctype *t = new_ctype(g, name, strcspn(name, "#"));
    if (!shape) return t;
    t->size = number(shape, "size", 0);
    t->ref = json_int(json_get(shape, "ref"), -1);
    t->dims = json_int(json_get(shape, "dim"), 0);
    t->length = (int)number(shape, "count", 0);
    // What it holds is before it in the table, so no table goes round
    const int item = json_int(json_get(shape, "item"), -1), value = json_int(json_get(shape, "value"), -1);
    if (item >= 0 && item < index) t->elem = shape_ctype(g, item);
    if (value >= 0 && value < index) t->value = shape_ctype(g, value);
    for (int i = 0; i < (int)(sizeof words / sizeof words[0]); i++) {
        if (strcmp(word, words[i].word) == 0) t->kind = words[i].kind;
    }
    if (t->kind == CK_UNKNOWN) {
        for (int i = 0; i < (int)(sizeof prims / sizeof prims[0]); i++) {
            if (strcmp(prims[i].purr, t->purr) != 0) continue;
            t->kind = CK_PRIM;
            t->prim = i;
        }
        bool generic = false;
        if (t->kind == CK_UNKNOWN && csharp_data_resource(t->purr, strlen(t->purr), &generic) && !generic) t->kind = CK_RESOURCE;
    }
    const bool holds = t->kind == CK_LIST || t->kind == CK_SET || t->kind == CK_MAP || t->kind == CK_GRID || t->kind == CK_ARRAY || t->kind == CK_OPTIONAL;
    if ((holds && (!t->elem || t->elem->kind == CK_UNKNOWN)) || (t->kind == CK_MAP && (!t->value || t->value->kind == CK_UNKNOWN))
        || (t->kind == CK_ARRAY && t->elem->kind == CK_RESOURCE) || (t->kind == CK_ENUM && t->ref >= g->enum_count)
        || (t->kind == CK_STRUCT && t->ref >= g->type_count) || ((t->kind == CK_ENUM || t->kind == CK_STRUCT) && t->ref < 0)) {
        t->kind = CK_UNKNOWN;
    }
    return t;
}

// What a field is and holds
static ctype *field_ctype(game *g, const field *f)
{
    return shape_ctype(g, f->shape);
}

// The C# of a value as the game's C lays it out, in a Value or an element of the packet's STRINGS: NULL for one held
// as its bytes alone (an array). malloc'd.
static char *layout_cs(const game *g, const ctype *t)
{
    switch (t->kind) {
    case CK_PRIM: return copy(prims[t->prim].cs);
    case CK_STRING: return copy("global::PurrNet.Cheetah.Unity.PurrText");
    case CK_ENTITY: return copy(local_entity(t) ? "global::PurrNet.Cheetah.Unity.PurrLocalEntityId" : "global::PurrNet.Cheetah.Unity.PurrEntityId");
    case CK_ENUM: return copy(g->enums[t->ref].full);
    case CK_STRUCT: return full_name(&g->types[t->ref]);
    case CK_LIST: return copy("global::PurrNet.Cheetah.Unity.PurrList");
    case CK_SET:
    case CK_MAP: return copy("global::PurrNet.Cheetah.Unity.PurrMap");
    case CK_GRID: return copy("global::PurrNet.Cheetah.Unity.PurrGrid");
    default: return NULL;
    }
}

static bool is_player(const ctype *t)
{
    return t->kind == CK_PRIM && strcmp(prims[t->prim].purr, "PlayerID") == 0;
}

// The C# of a value as Unity code has it: text as a string, an entity as the GameObject showing it (a key's as its
// handle, as GameObjects come and go), a player as PurrNet has it, a struct as its C# struct, containers as C#'s. NULL
// for none. malloc'd.
static char *live_cs(const game *g, const ctype *t, const bool key)
{
    char *elem = NULL, *value = NULL, *result = NULL;
    out o = {0};
    switch (t->kind) {
    case CK_PRIM: return copy(is_player(t) ? "global::PurrNet.PlayerID" : prims[t->prim].cs);
    case CK_STRING: return copy("string");
    case CK_ENTITY:
        if (!key) return copy("global::UnityEngine.GameObject");
        return copy(local_entity(t) ? "global::PurrNet.Cheetah.Unity.PurrLocalEntityId" : "global::PurrNet.Cheetah.Unity.PurrEntityId");
    case CK_ENUM: return copy(g->enums[t->ref].full);
    case CK_STRUCT: {
        const type *s = &g->types[t->ref];
        if (!s->live) return full_name(s);
        putf(&o, "global::" AUTHORING ".%s%s%s", s->ns ? s->ns : "", s->ns ? "." : "", s->cs);
        return o.s;
    }
    case CK_LIST:
    case CK_SET:
    case CK_GRID:
    case CK_ARRAY:
        elem = live_cs(g, t->elem, t->kind == CK_SET);
        if (!elem || (t->kind == CK_ARRAY && t->elem->kind == CK_ARRAY)) break;
        if (t->kind == CK_LIST) putf(&o, "global::System.Collections.Generic.List<%s>", elem);
        else if (t->kind == CK_SET) putf(&o, "global::PurrNet.Cheetah.Unity.PurrSet<%s>", elem);
        else if (t->kind == CK_GRID) putf(&o, "global::PurrNet.Cheetah.Unity.PurrGrid%d<%s>", t->dims, elem);
        else putf(&o, "%s[]", elem);
        result = o.s;
        break;
    case CK_MAP:
        elem = live_cs(g, t->elem, true);
        value = live_cs(g, t->value, false);
        if (!elem || !value) break;
        putf(&o, "global::System.Collections.Generic.Dictionary<%s, %s>", elem, value);
        result = o.s;
        break;
    default:
        break;
    }
    free(elem);
    free(value);
    if (!result) free(o.s);
    return result;
}

// Converts `expr`, a value of `t` as laid out (`packet` and `runner` the names in scope), to Unity code's (live_cs),
// as a C# expression. Lambdas take nothing from around them, so C# makes each once. `into` is what holds the value
// read the frame before (the field itself), or NULL: a list, map, set, grid or array is filled where it is, and a
// text that hasn't changed stays the string it was, so reading every frame makes nothing new (PurrRead).
static void put_conv(out *o, const game *g, const ctype *t, const char *expr, const char *packet, const char *runner,
                     const bool key, const int depth, const char *into)
{
    char e[16], p[16], r[16];
    snprintf(e, sizeof e, "e%d", depth);
    snprintf(p, sizeof p, "p%d", depth);
    snprintf(r, sizeof r, "r%d", depth);
    switch (t->kind) {
    case CK_PRIM:
        // Its place in the match, as laid out
        if (is_player(t)) putf(o, "global::PurrNet.Cheetah.Unity.PurrConvert.Player(%s, %s)", expr, runner);
        else puts_(o, expr);
        return;
    case CK_STRING:
        if (into) putf(o, "%s.Read(%s, %s)", expr, packet, into);
        else putf(o, "%s.Read(%s)", expr, packet);
        return;
    case CK_ENTITY:
        if (key) puts_(o, expr);
        else putf(o, "%s.GameObjectOf(%s)", runner, expr);
        return;
    case CK_STRUCT: {
        const type *s = &g->types[t->ref];
        if (!s->live) {
            puts_(o, expr);
            return;
        }
        char *live = live_cs(g, t, false);
        if (into) putf(o, "%s.From(%s, %s, %s, %s)", live, expr, packet, runner, into);
        else putf(o, "%s.From(%s, %s, %s)", live, expr, packet, runner);
        free(live);
        return;
    }
    case CK_LIST:
    case CK_SET:
    case CK_GRID:
    case CK_ARRAY: {
        if (t->kind == CK_LIST && t->elem->kind == CK_STRING && into) {
            // Lines of text: each one that's as it was stays its string
            putf(o, "global::PurrNet.Cheetah.Unity.PurrRead.Texts(%s, %s.handle, %s)", packet, expr, into);
            return;
        }
        char *layout = layout_cs(g, t->elem), *live = live_cs(g, t->elem, t->kind == CK_SET);
        static const char *const names[] = {"List", "Set", "Grid", "Array"};
        const char *name = names[t->kind == CK_LIST ? 0 : t->kind == CK_SET ? 1 : t->kind == CK_GRID ? 2 : 3];
        if (t->kind == CK_ARRAY) putf(o, "global::PurrNet.Cheetah.Unity.PurrRead.Array<%s, %s>(%s, %s, %s, %d, (%s, %s, %s) => ", layout, live,
                                     packet, runner, expr, t->length, e, p, r);
        else if (t->kind == CK_GRID) putf(o, "global::PurrNet.Cheetah.Unity.PurrRead.Grid%d<%s, %s>(%s, %s, %s.handle, (%s, %s, %s) => ", t->dims,
                                         layout, live, packet, runner, expr, e, p, r);
        else putf(o, "global::PurrNet.Cheetah.Unity.PurrRead.%s<%s, %s>(%s, %s, %s.handle, (%s, %s, %s) => ", name, layout, live, packet, runner, expr,
                  e, p, r);
        put_conv(o, g, t->elem, e, p, r, t->kind == CK_SET, depth + 1, NULL);
        if (into) putf(o, ", %s", into);
        puts_(o, ")");
        free(layout);
        free(live);
        return;
    }
    case CK_MAP: {
        char *lk = layout_cs(g, t->elem), *lv = layout_cs(g, t->value);
        char *ck = live_cs(g, t->elem, true), *cv = live_cs(g, t->value, false);
        char k[16];
        snprintf(k, sizeof k, "k%d", depth);
        putf(o, "global::PurrNet.Cheetah.Unity.PurrRead.Map<%s, %s, %s, %s>(%s, %s, %s.handle, (%s, %s, %s) => ", lk, lv, ck, cv, packet, runner, expr,
             k, p, r);
        put_conv(o, g, t->elem, k, p, r, true, depth + 1, NULL);
        putf(o, ", (%s, %s, %s) => ", e, p, r);
        put_conv(o, g, t->value, e, p, r, false, depth + 1, NULL);
        if (into) putf(o, ", %s", into);
        puts_(o, ")");
        free(lk);
        free(lv);
        free(ck);
        free(cv);
        return;
    }
    default: puts_(o, expr); return;
    }
}

// Whether Unity code can hold a value of `t` (live_cs).
static bool readable(const game *g, const ctype *t)
{
    char *cs = live_cs(g, t, false);
    const bool held = cs != NULL;
    free(cs);
    return held;
}

// Whether a command's value of `t` can be made of Unity code's (put_pack): what a command can hold.
static bool packs(const game *g, const ctype *t)
{
    switch (t->kind) {
    case CK_PRIM:
    case CK_STRING:
    case CK_ENTITY:
    case CK_ENUM: return true;
    case CK_STRUCT: return true;
    case CK_LIST: return t->elem->kind == CK_PRIM || t->elem->kind == CK_ENUM;
    default: (void)g; return false;
    }
}

// A command's value of `t` (put_conv's other way): `expr` Unity code's, `writer` the PurrCommandWriter.
static void put_pack(out *o, const game *g, const ctype *t, const char *expr)
{
    switch (t->kind) {
    case CK_STRING: putf(o, "writer.Text(%s)", expr); return;
    case CK_ENTITY: putf(o, "writer.%s(%s)", local_entity(t) ? "LocalEntity" : "Entity", expr); return;
    case CK_STRUCT:
        if (g->types[t->ref].live) putf(o, "%s.Pack(writer)", expr);
        else puts_(o, expr);
        return;
    case CK_LIST: putf(o, is_player(t->elem) ? "writer.Players(%s)" : "writer.List(%s)", expr); return;
    default: putf(o, is_player(t) ? "global::PurrNet.Cheetah.Unity.PurrConvert.Place(%s)" : "%s", expr); return;
    }
}

// Whether Unity's serialization keeps a field of `t`, so a component's is authored in the inspector and baked: not a
// map or a grid, which the converter can't write as Purr (a map's literal is [] alone), nor a container of containers. Nor
// a player: none has joined yet.
static bool authorable(const game *g, const ctype *t)
{
    switch (t->kind) {
    case CK_PRIM: return strcmp(prims[t->prim].form, "literal") != 0 && !is_player(t);
    case CK_STRING:
    case CK_ENTITY:
    case CK_ENUM: return true;
    case CK_STRUCT: return g->types[t->ref].live;
    case CK_LIST:
    case CK_ARRAY:
        return t->elem->kind != CK_LIST && t->elem->kind != CK_SET && t->elem->kind != CK_MAP && t->elem->kind != CK_GRID
            && t->elem->kind != CK_ARRAY && authorable(g, t->elem);
    case CK_SET: return (t->elem->kind == CK_PRIM && !is_player(t->elem)) || t->elem->kind == CK_STRING || t->elem->kind == CK_ENUM;
    default: return false;
    }
}

static bool native_field(const game *g, const type *t, const field *f);

// A value of Unity code's `e` (an element's, an authorable value's) as the game's C lays it out, for a local write:
// `w` the PurrLocalWriter its text goes into. False for one this doesn't make.
static bool put_local_elem(out *o, const game *g, const ctype *t, const char *e, const char *w)
{
    switch (t->kind) {
    case CK_PRIM:
    case CK_ENUM: puts_(o, e); return true;
    case CK_STRING: putf(o, "%s.Text(%s)", w, e); return true;
    case CK_ENTITY: putf(o, "%s.%s(%s)", w, local_entity(t) ? "LocalEntity" : "Entity", e); return true;
    case CK_STRUCT:
        if (!g->types[t->ref].live) return false;
        putf(o, "%s.PutLocal(%s)", e, w);
        return true;
    default: return false;
    }
}

// An authorable field of Unity code's `src` into its place `at` (a byte*) of a local value, `writer` the
// PurrLocalWriter: a statement. False for one Unity can't author (left as the value has it).
static bool put_local_field(out *o, const game *g, const ctype *t, const char *src, const char *at, const char *indent)
{
    if (is_player(t)) { // (A script sets one)
        putf(o, "%s*(uint*)%s = global::PurrNet.Cheetah.Unity.PurrConvert.Place(%s);\n", indent, at, src);
        return true;
    }
    if (!authorable(g, t)) return false;
    char *layout = t->kind == CK_ARRAY ? NULL : layout_cs(g, t);
    out value = {0};
    puts_(&value, "");
    bool ok = true;
    switch (t->kind) {
    case CK_LIST:
    case CK_SET: {
        const ckind k = t->elem->kind;
        char *elem = live_cs(g, t->elem, t->kind == CK_SET), *laid = layout_cs(g, t->elem);
        if (t->kind == CK_LIST && k == CK_STRING) {
            putf(&value, "writer.Texts(%s)", src);
        } else if (t->kind == CK_LIST && (k == CK_PRIM || k == CK_ENUM)) {
            putf(&value, "writer.List(%s)", src); // Elements Unity code lays out as the game does
        } else if (elem && laid) {
            putf(&value, "writer.%s<%s, %s>(%s, (e0, w0) => ", t->kind == CK_SET ? "Set" : "List", elem, laid, src);
            ok = put_local_elem(&value, g, t->elem, "e0", "w0");
            puts_(&value, ")");
        } else {
            ok = false;
        }
        free(elem);
        free(laid);
        break;
    }
    case CK_ARRAY: {
        char *elem = live_cs(g, t->elem, false), *laid = layout_cs(g, t->elem);
        ok = elem && laid;
        if (ok) {
            putf(o, "%swriter.Array<%s, %s>(%s, %s, %d, (e0, w0) => ", indent, elem, laid, src, at, t->length);
            ok = put_local_elem(o, g, t->elem, "e0", "w0");
            puts_(o, ");\n");
        }
        free(elem);
        free(laid);
        free(value.s);
        return ok;
    }
    case CK_STRUCT:
        // In place, so what C# has no type for stays as the value has it
        putf(o, "%s%s.PutLocal(%s, writer);\n", indent, src, at);
        free(layout);
        free(value.s);
        return true;
    case CK_ENTITY:
        // A GameObject names the entity it shows: none leaves the field as it is, as a GameObject can't name an entity
        // nothing shows (one the live value read as none)
        ok = put_local_elem(&value, g, t, src, "writer");
        if (ok && layout) putf(o, "%sif (%s != null) *(%s*)%s = %s;\n", indent, src, layout, at, value.s);
        free(layout);
        free(value.s);
        return ok;
    default:
        ok = put_local_elem(&value, g, t, src, "writer");
        break;
    }
    if (ok && layout) putf(o, "%s*(%s*)%s = %s;\n", indent, layout, at, value.s);
    free(layout);
    free(value.s);
    return ok && layout;
}

// Each authorable field of `t` (a struct of Unity code's, or a local singleton's component) into a local value at
// `into`: their statements
static void put_local_fields_of(out *o, game *g, const type *t, const char *indent)
{
    for (int i = 0; i < t->field_count; i++) {
        const field *f = &t->fields[i];
        if (native_field(g, t, f)) continue;
        out at = {0}, self = {0};
        putf(&at, "(into + %u)", f->offset);
        putf(&self, "this.%s", t->ids[i]); // A field named as the parameters (`into`, `writer`) is the field
        put_local_field(o, g, field_ctype(g, f), self.s, at.s, indent);
        free(at.s);
        free(self.s);
    }
}

// ---------------------------------------------------------------------------
// C#

static const char header[] = UNITY_CODE_WORDS "#pragma warning disable\n";

static void open_namespace_in(out *o, const char *base, const char *ns)
{
    if (ns) putf(o, "namespace %s.%s\n{\n", base, ns);
    else putf(o, "namespace %s\n{\n", base);
}

static void open_namespace(out *o, const char *ns)
{
    open_namespace_in(o, AUTHORING, ns);
}

// A struct of the type, laid out as the game's C does: `nested` as a class's or struct's Value.
static void write_value(out *o, game *g, const type *t, const char *indent, const bool nested)
{
    const bool local = strcmp(t->kind, "local") == 0;
    putf(o, "%s// Purr's %s %s%s\n", indent, t->kind, t->bare, local ? "'s local fields" : nested ? ", as the game's C lays it out" : "");
    putf(o, "%s[global::PurrNet.Cheetah.Unity.PurrType(\"", indent);
    put_escaped(o, t->bare);
    putf(o, "\"%s)]\n", local ? ", true" : "");
    putf(o, "%s[global::System.Runtime.InteropServices.StructLayout(global::System.Runtime.InteropServices.LayoutKind.Explicit, Size = %u)]\n",
         indent, t->size ? t->size : 1u);
    putf(o, "%spublic unsafe partial struct %s\n%s{\n", indent, nested ? "Value" : t->cs, indent);
    for (int i = 0; i < t->field_count; i++) {
        const field *f = &t->fields[i];
        char *name = copy(t->ids[i]);
        char *cs = layout_cs(g, field_ctype(g, f));
        if (!cs) {
            if (f->size) {
                putf(o, "%s    [global::System.Runtime.InteropServices.FieldOffset(%u)] public fixed byte %s[%u]; // ", indent, f->offset, name, f->size);
                put_escaped(o, f->type);
                puts_(o, ": its bytes\n");
            }
        } else {
            putf(o, "%s    [global::System.Runtime.InteropServices.FieldOffset(%u)] public %s %s;\n", indent, f->offset, cs, name);
        }
        free(cs);
        free(name);
    }
    putf(o, "%s}\n", indent);
}

static void put_float(out *o, const float v)
{
    char text[40];
    csharp_data_float(text, sizeof text, v);
    puts_(o, text);
}

static float float_at(const uint8_t *bytes, const uint32_t at)
{
    float v;
    memcpy(&v, bytes + at, sizeof v);
    return v;
}

static int32_t int_at(const uint8_t *bytes, const uint32_t at)
{
    int32_t v;
    memcpy(&v, bytes + at, sizeof v);
    return v;
}

// A value of `t`'s declared default as C#, from default bytes `d` at `at`: false where they don't say (text, lists).
static bool put_default(out *o, game *g, const ctype *t, const uint8_t *d, const uint32_t at)
{
    if (t->kind == CK_ENUM) {
        // In its bytes: an int's, or a byte's or a ushort's (`enum Voxel : byte`)
        const uint32_t size = g->enums[t->ref].size;
        const int value = size == 1 ? d[at] : size == 2 ? (int)(d[at] | d[at + 1] << 8) : (int)int_at(d, at);
        putf(o, "(%s)%d", g->enums[t->ref].full, value);
        return true;
    }
    if (t->kind == CK_STRUCT && g->types[t->ref].live) {
        // Its fields that have one, by name
        const type *s = &g->types[t->ref];
        char *live = live_cs(g, t, false);
        out fields = {0};
        puts_(&fields, "");
        for (int i = 0; i < s->field_count; i++) {
            const field *f = &s->fields[i];
            char *id = copy(s->ids[i]);
            out value = {0};
            puts_(&value, "");
            if (put_default(&value, g, field_ctype(g, f), d, at + f->offset)) putf(&fields, "%s%s = %s", fields.n ? ", " : "", id, value.s);
            free(value.s);
            free(id);
        }
        putf(o, "new %s { %s }", live, fields.s);
        free(fields.s);
        free(live);
        return true;
    }
    if (t->kind != CK_PRIM) return false;
    const char *p = prims[t->prim].purr;
    static const char *const vectors[][2] = {
        {"float2", "Vector2"}, {"float3", "Vector3"}, {"float4", "Vector4"}, {"quaternion", "Quaternion"}, {"Color", "Color"},
    };
    for (size_t v = 0; v < sizeof vectors / sizeof vectors[0]; v++) {
        if (strcmp(p, vectors[v][0]) != 0) continue;
        const int count = v == 0 ? 2 : v == 1 ? 3 : 4;
        putf(o, "new global::UnityEngine.%s(", vectors[v][1]);
        for (int i = 0; i < count; i++) {
            if (i) puts_(o, ", ");
            put_float(o, float_at(d, at + (uint32_t)i * 4));
        }
        puts_(o, ")");
        return true;
    }
    if (strcmp(p, "int2") == 0 || strcmp(p, "int3") == 0) {
        const bool three = p[3] == '3';
        putf(o, "new global::UnityEngine.Vector%sInt(%d, %d", three ? "3" : "2", (int)int_at(d, at), (int)int_at(d, at + 4));
        if (three) putf(o, ", %d", (int)int_at(d, at + 8));
        puts_(o, ")");
        return true;
    }
    if (strcmp(p, "bool") == 0) puts_(o, d[at] ? "true" : "false");
    else if (strcmp(p, "float") == 0) put_float(o, float_at(d, at));
    else if (strcmp(p, "int") == 0 || strcmp(p, "char") == 0) putf(o, "%d", (int)int_at(d, at));
    else if (strcmp(p, "byte") == 0) putf(o, "%u", (unsigned)d[at]);
    else if (strcmp(p, "PlayerID") == 0) {
        if (!int_at(d, at)) return false; // Nobody, as C# has one nothing sets
        putf(o, "global::PurrNet.Cheetah.Unity.PurrConvert.Player(%uu, null)", (unsigned)(uint32_t)int_at(d, at));
    }
    else if (strcmp(p, "long") == 0) {
        int64_t v;
        memcpy(&v, d + at, sizeof v);
        putf(o, "%lldL", (long long)v);
    } else if (strcmp(p, "double") == 0) {
        double v;
        memcpy(&v, d + at, sizeof v);
        if (isnan(v)) puts_(o, "double.NaN");
        else if (isinf(v)) puts_(o, v > 0 ? "double.PositiveInfinity" : "double.NegativeInfinity");
        else putf(o, "%.17gd", v);
    } else return false;
    return true;
}

// A field's declaration, as print_outline says it, or NULL.
static const json *declared_field(const game *g, const type *t, const field *f)
{
    int at;
    for (const json *d = declared_named(&g->declared, t->bare, NULL, &at); d; d = declared_named(&g->declared, t->bare, d, &at)) {
        const json *fields = json_get(d, "fields");
        for (int k = 0; fields && fields->kind == JSON_ARRAY && k < fields->count; k++) {
            if (strcmp(str(fields->items[k], "name"), f->name) == 0) return fields->items[k];
        }
    }
    return NULL;
}

// A text field's default, as its declaration writes it between its quotes (print_outline's "text"), or NULL.
static const char *text_default(const game *g, const type *t, const field *f)
{
    return json_str(json_get(declared_field(g, t, f), "text"));
}

// A [Native] field: a C library's state, its package's own, which nothing in Unity shows, authors or reads.
static bool native_field(const game *g, const type *t, const field *f)
{
    const json *native = json_get(declared_field(g, t, f), "native");
    return native && native->kind == JSON_TRUE;
}

// A declaration of the game's, as print_outline says it, by its name and kind ("enum"), or any type's (NULL), or NULL.
static const json *declaration(const game *g, const char *name, const char *kind)
{
    int at;
    for (const json *d = declared_named(&g->declared, name, NULL, &at); d; d = declared_named(&g->declared, name, d, &at)) {
        const char *of = str(d, "kind");
        if (kind ? strcmp(of, kind) == 0 : declares_type(d) && strcmp(of, "scene") != 0) return d;
    }
    return NULL;
}

// The part of `path` under `folder`, from it, or NULL: '/' and '\' alike, letters' case aside (Windows' paths).
static const char *under(const char *path, const char *folder)
{
    size_t n = strlen(folder);
    while (n && (folder[n - 1] == '/' || folder[n - 1] == '\\')) n--;
    if (!n || strlen(path) <= n) return NULL;
    for (size_t i = 0; i < n; i++) {
        const char a = path[i] == '\\' ? '/' : path[i], b = folder[i] == '\\' ? '/' : folder[i];
        const char la = a >= 'A' && a <= 'Z' ? (char)(a - 'A' + 'a') : a, lb = b >= 'A' && b <= 'Z' ? (char)(b - 'A' + 'a') : b;
        if (la != lb) return NULL;
    }
    return path[n] == '/' || path[n] == '\\' ? path + n + 1 : NULL;
}

// Where a file of the game's is, as a user of the project names it: from the project (purr unity names the game's
// files from Assets), or a package's file from its folder ("box3d package: box3d.purr"); NULL for purr's own
// declarations (Library/Purr's), and for nothing. malloc'd.
static char *where_declared(const game *g, const char *file)
{
    if (!file || !*file || *file == '<') return NULL; // <purr>/scenes.purr, purrc's own
    out o = {0};
    const char *in = NULL;
    for (int i = 0; !in && i < g->package_count; i++) {
        in = under(file, g->packages[i].folder);
        if (in) putf(&o, "the %s package's %s", g->packages[i].name, in);
    }
    const bool absolute = file[0] == '/' || file[0] == '\\' || (file[0] && file[1] == ':');
    if (!in && absolute) {
        in = g->project ? under(file, g->project) : NULL;
        if (!in || starts(in, "Library/") || starts(in, "Library\\")) return NULL;
        puts_(&o, in);
    } else if (!in) {
        // From the project (prefabs' and scenes' texts, purr's own Library/Purr's), else from Assets
        if (starts(file, "../") || starts(file, "..\\") || starts(file, "Library/") || starts(file, "Library\\")) return NULL;
        putf(&o, "%s%s", starts(file, "Assets/") || starts(file, "Assets\\") ? "" : "Assets/", file);
    }
    for (char *c = o.s; *c; c++) {
        if (*c == '\\') *c = '/';
    }
    return o.s;
}

// Where csharp_data.h's writers put their C#: an `out`
static void out_put(void *user, const char *s, const size_t n)
{
    putn(user, s, n);
}

// A doc comment for Rider's and Visual Studio's hovers (csharp_data_summary)
static void put_summary(out *o, const char *indent, const char *doc, const char *where)
{
    const csharp_out c = {out_put, o};
    csharp_data_summary(&c, indent, doc, where);
}

// A type's or an enum's doc comment: its doc, and where it's declared (none for purr's own)
static void put_type_summary(out *o, const game *g, const char *indent, const char *kind, const char *name, const char *lookup)
{
    const json *d = declaration(g, name, lookup);
    if (!d) return;
    char *file = where_declared(g, str(d, "file"));
    if (!file) return;
    out where = {0};
    putf(&where, "Purr's %s %s, declared in %s.", kind, name, file);
    put_summary(o, indent, json_str(json_get(d, "doc")), where.s);
    free(where.s);
    free(file);
}

// Whether a declaration is one of the game's or its packages', which have docs, not purr's own (where_declared)
static bool where_ok(const game *g, const json *d)
{
    char *file = where_declared(g, str(d, "file"));
    free(file);
    return file != NULL;
}

// A field's doc comment, where its declaration has a doc and is one of the game's (where_declared)
static void put_field_summary(out *o, const game *g, const type *t, const field *f, const char *indent)
{
    const json *d = declaration(g, t->bare, NULL);
    if (d && where_ok(g, d)) put_summary(o, indent, json_str(json_get(declared_field(g, t, f), "doc")), NULL);
}

// An authorable field's initial value: its declared default, else an empty container where it's one. False for none.
static bool put_initial(out *o, game *g, const type *t, const field *f, const ctype *ct)
{
    if (ct->kind == CK_STRING) {
        const char *text = text_default(g, t, f);
        putf(o, "\"%s\"", text ? text : "");
        return true;
    }
    if (ct->kind == CK_LIST || ct->kind == CK_SET) {
        char *live = live_cs(g, ct, false);
        putf(o, "new %s()", live);
        free(live);
        return true;
    }
    if (ct->kind == CK_ARRAY) {
        char *elem = live_cs(g, ct->elem, false);
        putf(o, "new %s[%d]", elem, ct->length);
        free(elem);
        return true;
    }
    return t->defaults && f->offset + f->size <= t->size && put_default(o, g, ct, t->defaults, f->offset);
}

// ---------------------------------------------------------------------------
// components.json: how Unity serializes each authored field, which the converter reads YAML by. A shape is a field's
// form, its Purr type, and what it's made of (a struct's fields, an element's shape); each is in "shapes" once, by its
// Purr type, and fields name their shape by its place there.

typedef struct shape {
    const char *purr, *form, *enum_name;
    char **names, **keys; // A struct's authored fields: Purr's names, Unity's keys...
    int *fields;          // ...and their shapes
    int field_count;
    int element, length; // A list's, set's or array's element, -1 for none; an array's length
} shape;

static int shape_of(game *g, const ctype *t);

static int find_shape(const game *g, const char *purr)
{
    for (int i = 0; i < g->shape_count; i++) {
        if (strcmp(g->shapes[i].purr, purr) == 0) return i;
    }
    return -1;
}

static int shape_of(game *g, const ctype *t)
{
    const int found = find_shape(g, t->purr);
    if (found >= 0) return found;
    g->shapes = realloc(g->shapes, sizeof *g->shapes * (size_t)(g->shape_count + 1));
    if (!g->shapes) abort();
    const int at = g->shape_count++;
    shape *s = &g->shapes[at];
    memset(s, 0, sizeof *s);
    s->purr = t->purr;
    s->element = -1;
    switch (t->kind) {
    case CK_PRIM: s->form = prims[t->prim].form; break;
    case CK_STRING: s->form = "string"; break;
    case CK_ENTITY: s->form = "entity"; break;
    case CK_ENUM: s->form = "enum"; s->enum_name = g->enums[t->ref].name; break;
    case CK_LIST:
    case CK_SET:
    case CK_ARRAY: {
        s->form = t->kind == CK_LIST ? "list" : t->kind == CK_SET ? "set" : "array";
        const int element = shape_of(g, t->elem);
        s = &g->shapes[at]; // The array may have moved
        s->element = element;
        s->length = t->length;
        break;
    }
    case CK_STRUCT: {
        s->form = "struct";
        const type *st = &g->types[t->ref];
        for (int i = 0; i < st->field_count; i++) {
            const field *f = &st->fields[i];
            char *id = copy(st->ids[i]);
            const ctype *ft = field_ctype(g, f);
            if (authorable(g, ft)) {
                const int fs = shape_of(g, ft);
                s = &g->shapes[at];
                s->names = realloc(s->names, sizeof *s->names * (size_t)(s->field_count + 1));
                s->keys = realloc(s->keys, sizeof *s->keys * (size_t)(s->field_count + 1));
                s->fields = realloc(s->fields, sizeof *s->fields * (size_t)(s->field_count + 1));
                if (!s->names || !s->keys || !s->fields) abort();
                s->names[s->field_count] = copy(f->name);
                s->keys[s->field_count] = copy(id[0] == '@' ? id + 1 : id);
                s->fields[s->field_count++] = fs;
            }
            free(id);
        }
        break;
    }
    default: s->form = "literal"; break;
    }
    return at;
}

static void free_trees(game *g)
{
    for (int i = 0; i < g->tree_count; i++) {
        free(g->trees[i]->purr);
        free(g->trees[i]);
    }
    free(g->trees);
    for (int i = 0; i < g->shape_count; i++) {
        for (int k = 0; k < g->shapes[i].field_count; k++) {
            free(g->shapes[i].names[k]);
            free(g->shapes[i].keys[k]);
        }
        free(g->shapes[i].names);
        free(g->shapes[i].keys);
        free(g->shapes[i].fields);
    }
    free(g->shapes);
}

static void put_json_text(out *o, const char *s)
{
    jbuf j = {0};
    jb_string(&j, s ? s : "");
    putn(o, j.data, j.len);
    jb_free(&j);
}

static void put_shapes(out *map, const game *g)
{
    puts_(map, "\"shapes\": [");
    for (int i = 0; i < g->shape_count; i++) {
        const shape *s = &g->shapes[i];
        puts_(map, i ? ",\n  {\"form\": " : "\n  {\"form\": ");
        put_json_text(map, s->form);
        puts_(map, ", \"type\": ");
        put_json_text(map, s->purr);
        if (s->enum_name) {
            puts_(map, ", \"enum\": ");
            put_json_text(map, s->enum_name);
        }
        if (s->element >= 0) putf(map, ", \"element\": %d", s->element);
        if (s->length) putf(map, ", \"length\": %d", s->length);
        if (strcmp(s->form, "struct") == 0) {
            puts_(map, ", \"fields\": [");
            for (int k = 0; k < s->field_count; k++) {
                puts_(map, k ? ", {\"name\": " : "{\"name\": ");
                put_json_text(map, s->names[k]);
                puts_(map, ", \"key\": ");
                put_json_text(map, s->keys[k]);
                putf(map, ", \"shape\": %d}", s->fields[k]);
            }
            puts_(map, "]");
        }
        puts_(map, "}");
    }
    puts_(map, g->shape_count ? "\n]" : "]");
}

// ---------------------------------------------------------------------------
// The classes and structs

// A field read live (a singleton's, an event's, a component's local or unauthored one): its declaration with
// `attribute`, and its line of ReadLive or From from `from` (`v.x`, `l.x`) into `self`.
static void put_live_field(out *o, out *live, game *g, const type *t, const field *f, const ctype *ct, const char *id,
                           const char *from, const char *self, const char *attribute, const char *indent)
{
    char *cs = live_cs(g, ct, false);
    if (!cs) return;
    put_field_summary(o, g, t, f, indent);
    putf(o, "%s%spublic %s %s;\n", indent, attribute, cs, id);
    out held = {0};
    putf(&held, "%s%s", self, id);
    putf(live, "%s    %s = ", indent, held.s);
    put_conv(live, g, ct, from, "packet", "runner", false, 0, held.s);
    puts_(live, ";\n");
    free(held.s);
    free(cs);
}

// Whether a local field is one of Unity's own objects, which the game's code hands back to Unity's by its number
// (purr_embed_local_object): the C# type the field is, or NULL.
static const char *unity_object_field(const field *f)
{
    if (f->size != 8) return NULL;
    if (strcmp(f->type, "UnityEngine.Mesh") == 0) return "global::UnityEngine.Mesh";
    if (strcmp(f->type, "UnityEngine.Material") == 0) return "global::UnityEngine.Material";
    if (strcmp(f->type, "UnityEngine.AudioClip") == 0) return "global::UnityEngine.AudioClip";
    return NULL;
}

// A field Unity gives a value of its own (unity_object_field) of `t`'s, with a field beside it for what
// Purr was handed last, and its line of WriteAssets into `assets` (by its place in `t`'s value): set in the inspector
// for a component (`tooltip`), or by a script.
static void put_unity_field(out *o, out *assets, game *g, const type *t, const field *f, const char *id, const bool tooltip)
{
    const char *plain = id[0] == '@' ? id + 1 : id;
    put_field_summary(o, g, t, f, "        ");
    if (tooltip) {
        puts_(o, "        [global::UnityEngine.Tooltip(\"One of Unity's own, which the game's code hands back to Unity's: this "
                 "machine's, never the match's\")]\n");
    }
    putf(o, "        public %s %s;\n", unity_object_field(f), id);
    putf(o, "        [global::System.NonSerialized] global::UnityEngine.Object purrGiven_%s;\n", plain);
    putf(assets, "            assets.Object(%uu, %s, ref purrGiven_%s);\n", f->offset, id, plain);
}

// The fields of a type's local part, after its own, and their lines of ReadLive: Unity doesn't keep them (they're
// this machine's, never authored), and the inspector shows them in Play. But one of Unity's own objects: that one is
// Unity's to set, in the inspector for a component (purr_embed_local_object). Its lines of WriteAssets go into
// `assets`, with a field beside it for the object Purr was handed last.
static void put_local_fields(out *o, out *live, out *assets, game *g, const type *t, const bool component)
{
    if (t->local < 0 || !t->local_ids) return;
    const type *part = &g->types[t->local];
    out lines = {0};
    puts_(&lines, "");
    for (int i = 0; i < part->field_count; i++) {
        const field *f = &part->fields[i];
        char *id = copy(t->local_ids[i]);
        char *value = copy(part->ids[i]); // As write_value names its struct's
        if (unity_object_field(f)) {
            put_unity_field(o, assets, g, part, f, id, component);
            free(value);
            free(id);
            continue;
        }
        out from = {0};
        putf(&from, "l.%s", value);
        put_live_field(o, &lines, g, part, f, field_ctype(g, f), id, from.s, "this.", "[global::System.NonSerialized] ", "        ");
        free(from.s);
        free(value);
        free(id);
    }
    if (lines.n) {
        char *name = full_name(part);
        putf(live, "            if (locals != null)\n            {\n                var l = *(%s*)locals;\n", name);
        // Indented once more
        for (const char *line = lines.s; *line;) {
            const char *end = strchr(line, '\n');
            const size_t n = end ? (size_t)(end - line) + 1 : strlen(line);
            puts_(live, "    ");
            putn(live, line, n);
            line += n;
        }
        puts_(live, "            }\n");
        free(name);
    }
    free(lines.s);
}

// A struct's C#: its fields as Unity code has them, Serializable so a component's field of it is authored in Unity,
// with From (its laid-out Value made Unity code's) and Pack (the other way, for a command), and its Value.
static void write_struct(out *o, game *g, const type *t)
{
    putf(o, "    // Purr's struct %s, as Unity code has it\n", t->bare);
    put_type_summary(o, g, "    ", "struct", t->bare, NULL);
    putf(o, "    [global::System.Serializable]\n    public unsafe partial struct %s\n    {\n", t->cs);
    out from = {0}, pack = {0};
    puts_(&from, "");
    puts_(&pack, "");
    for (int i = 0; i < t->field_count; i++) {
        const field *f = &t->fields[i];
        char *id = copy(t->ids[i]);
        const ctype *ct = field_ctype(g, f);
        char *cs = live_cs(g, ct, false);
        if (cs) {
            put_field_summary(o, g, t, f, "        ");
            putf(o, "        %spublic %s %s;\n", authorable(g, ct) ? "" : "[global::System.NonSerialized] ", cs, id);
            putf(&from, "            s.%s = ", id);
            out field_expr = {0}, held = {0};
            putf(&field_expr, "v.%s", id);
            putf(&held, "s.%s", id);
            put_conv(&from, g, ct, field_expr.s, "packet", "runner", false, 0, held.s);
            puts_(&from, ";\n");
            free(held.s);
            if (packs(g, ct)) {
                putf(&pack, "            v.%s = ", id);
                out self = {0};
                putf(&self, "%s", id);
                put_pack(&pack, g, ct, self.s);
                puts_(&pack, ";\n");
                free(self.s);
            }
            free(field_expr.s);
        }
        free(cs);
        free(id);
    }
    // `had` is the value read the frame before, whose lists and text this one keeps where they're still the same
    putf(o, "\n        public static %s From(Value v, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, %s had = default)\n        {\n"
            "            var s = had;\n%s            return s;\n        }\n\n", t->cs, t->cs, from.s);
    putf(o, "        public Value Pack(global::PurrNet.Cheetah.Unity.PurrCommandWriter writer)\n        {\n            var v = new Value();\n%s"
            "            return v;\n        }\n\n", pack.s);
    // ...and into a local value (a local singleton's component, PurrSingletonComponent): its authored fields, what C#
    // has no type for left as `into` has it, or zero in a value made of it alone
    out put = {0};
    puts_(&put, "");
    put_local_fields_of(&put, g, t, "            ");
    putf(o, "        public unsafe void PutLocal(byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)\n        {\n%s        }\n\n"
            "        public unsafe Value PutLocal(global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)\n        {\n            var v = new Value();\n"
            "            PutLocal((byte*)&v, writer);\n            return v;\n        }\n\n",
         put.s);
    free(put.s);
    free(from.s);
    free(pack.s);
    write_value(o, g, t, "        ", true);
    puts_(o, "    }\n");
}

// Whether Unity calls a script's method of the name itself (compiler/csharp/Lowering/Lowerer.Identity.cs has them too)
static bool unity_message(const char *name)
{
    static const char *const messages[] = {
        "Awake", "Start", "Update", "FixedUpdate", "LateUpdate", "Reset", "OnEnable", "OnDisable", "OnDestroy", "OnGUI", "OnValidate",
        "OnCollisionEnter", "OnCollisionStay", "OnCollisionExit", "OnCollisionEnter2D", "OnCollisionStay2D", "OnCollisionExit2D",
        "OnTriggerEnter", "OnTriggerStay", "OnTriggerExit", "OnTriggerEnter2D", "OnTriggerStay2D", "OnTriggerExit2D",
        "OnMouseDown", "OnMouseUp", "OnMouseUpAsButton", "OnMouseEnter", "OnMouseExit", "OnMouseOver", "OnMouseDrag",
        "OnBecameVisible", "OnBecameInvisible", "OnApplicationQuit", "OnApplicationPause", "OnApplicationFocus",
        "OnDrawGizmos", "OnDrawGizmosSelected", "OnAnimatorMove", "OnAnimatorIK", "OnRenderObject", "OnPreRender", "OnPostRender",
        "OnPreCull", "OnWillRenderObject", "OnRenderImage", "OnParticleCollision", "OnParticleTrigger", "OnParticleSystemStopped",
        "OnTransformChildrenChanged", "OnTransformParentChanged", "OnBeforeTransformParentChanged", "OnControllerColliderHit",
        "OnJointBreak", "OnJointBreak2D", "OnAudioFilterRead", "OnCanvasGroupChanged", "OnCanvasHierarchyChanged",
        "OnRectTransformDimensionsChange", "OnDidApplyAnimationProperties", "OnLevelWasLoaded", "Main",
    };
    for (size_t i = 0; i < sizeof messages / sizeof messages[0]; i++) {
        if (strcmp(messages[i], name) == 0) return true;
    }
    return false;
}

// Whether a component's or a namespace's class of `t` has something of the name already, which its commands keep clear of
static bool class_has(const game *g, const type *t, const char *name)
{
    static const char *const own[] = {"Value", "PurrName", "ReadLive", "WriteAssets", "PurrSend", "transform", "gameObject"};
    if (strcmp(t->cs, name) == 0) return true;
    for (size_t i = 0; i < sizeof own / sizeof own[0]; i++) {
        if (strcmp(own[i], name) == 0) return true;
    }
    for (int i = 0; i < t->field_count; i++) {
        if (strcmp(t->ids[i], name) == 0) return true;
    }
    for (int i = 0; t->local_ids && t->local >= 0 && i < g->types[t->local].field_count; i++) {
        if (strcmp(t->local_ids[i], name) == 0) return true;
    }
    return false;
}

// The C# of a command's value: as Unity code has any other (live_cs), and one it may be left out of (int?)
static char *command_cs(const game *g, const ctype *t)
{
    if (t->kind != CK_LIST && t->kind != CK_ARRAY && t->kind != CK_OPTIONAL) return live_cs(g, t, false);
    char *elem = command_cs(g, t->elem);
    if (!elem) return NULL;
    const bool class = t->elem->kind == CK_STRING || t->elem->kind == CK_ENTITY || t->elem->kind == CK_LIST || t->elem->kind == CK_ARRAY;
    out o = {0};
    if (t->kind == CK_LIST) putf(&o, "global::System.Collections.Generic.List<%s>", elem);
    else putf(&o, "%s%s", elem, t->kind == CK_ARRAY ? "[]" : class ? "" : "?");
    free(elem);
    return o.s;
}

static void put_note(out *o, const char *indent, const char *says)
{
    putf(o, "%s// ", indent);
    puts_(o, says);
    puts_(o, "\n");
}

// A command as C# that isn't in the match calls it, `said` what the outline has of it (print_unity_helpers): a method of a
// component whose entity it's sent to (`target.Heal(20)`), or of its namespace's class for one no entity is sent. `on` is
// the class it goes in, NULL for a namespace's of its own
static void put_command_call(out *o, game *g, const type *on, const char *class, const json *said)
{
    const char *name = str(said, "name"), *called = str(said, "called"), *says = json_str(json_get(said, "says"));
    const bool sent = json_get(said, "on") != NULL; // To an entity
    char *id = unity_cs_identifier(called, strlen(called));
    if (says && sent) { // (Another of the component's has the name)
        put_note(o, "        ", says);
        free(id);
        return;
    }
    if (strcmp(class, id) == 0 || (on && class_has(g, on, id))) {
        out why = {0};
        putf(&why, "%s: C# can't have it on '%s', which has a '%s' of its own. Rename one of them.", name, class, called);
        put_note(o, "        ", why.s);
        free(why.s);
        free(id);
        return;
    }
    if (says) {
        puts_(o, "        [global::System.Obsolete(\"");
        put_escaped(o, says);
        putf(o, "\", true)] public static object %s(params object[] given) => default;\n", id);
        free(id);
        return;
    }
    const type *t = NULL;
    for (int i = 0; i < g->type_count && !t; i++) {
        if (strcmp(g->types[i].kind, "command") == 0 && strcmp(g->types[i].bare, name) == 0) t = &g->types[i];
    }
    if (!t) { // (A build that has no commands: the types of a game that doesn't compile)
        free(id);
        return;
    }
    const int needs = json_int(json_get(said, "needs"), t->field_count);
    out takes = {0}, names = {0}, values = {0};
    puts_(&takes, "");
    puts_(&names, "");
    puts_(&values, "");
    for (int i = 0; i < t->field_count; i++) {
        const field *f = &t->fields[i];
        const ctype *ct = field_ctype(g, f);
        char *cs = command_cs(g, ct), *param = unity_cs_identifier(f->name, strlen(f->name));
        if (!cs) cs = copy("object"); // (None a command can hold: PurrRunner.SendCommand says what it takes)
        out initial = {0};
        puts_(&initial, "");
        const bool left_out = i >= needs, has = left_out && ct->kind != CK_LIST && put_initial(&initial, g, t, f, ct);
        // One that C# takes as a parameter's default; any other's is null there, and told from that
        const char *form = ct->kind == CK_PRIM ? prims[ct->prim].form : "";
        const bool constant = ct->kind == CK_STRING || ct->kind == CK_ENUM || (strcmp(form, "number") == 0 && !is_player(ct)) || strcmp(form, "bool") == 0 || strcmp(form, "char") == 0;
        const bool held = ct->kind == CK_ARRAY; // A class, which null is one of already
        putf(&takes, "%s%s%s %s", i ? ", " : "", cs, has && !constant && !held ? "?" : "", param);
        if (left_out) putf(&takes, " = %s", !has ? "default" : constant ? initial.s : "null");
        putf(&names, "%s%s", i ? ", " : "", param);
        putf(&values, "%s%s", i ? ", " : " ", param);
        if (has && !constant) putf(&values, " ?? %s", initial.s);
        free(initial.s);
        free(cs);
        free(param);
    }
    out send = {0};
    putf(&send, sent ? "base.PurrSend(\"%s\", new object[] {" : "global::PurrNet.Cheetah.Commands.Submit(\"%s\", null, new object[] {", name);
    putf(&send, "%s });\n", values.s);
    if (sent && unity_message(id)) {
        // Unity would call a method of the name itself: called the same, it's a property that gives one
        putf(o, "        public delegate void %s_Command(%s);\n", id, takes.s);
        put_type_summary(o, g, "        ", "command", name, "command");
        putf(o, "        public %s_Command %s => (%s) => %s", id, id, names.s, send.s);
    } else {
        put_type_summary(o, g, "        ", "command", name, "command");
        putf(o, "        public %svoid %s(%s) => %s", sent ? "" : "static ", id, takes.s, send.s);
    }
    free(send.s);
    free(values.s);
    free(names.s);
    free(takes.s);
    free(id);
}

// The commands that no entity is sent, as statics of their namespace's class: PurrNet.Cheetah.Authoring.Duel.Duel.Restart()
static void put_space_commands(out *o, game *g)
{
    const json *commands = json_get(g->outline, "csharpCommands");
    for (int i = 0; commands && commands->kind == JSON_ARRAY && i < commands->count; i++) {
        const char *space = json_str(json_get(commands->items[i], "space"));
        bool put = space == NULL;
        for (int k = 0; k < i && !put; k++) {
            const char *had = json_str(json_get(commands->items[k], "space"));
            put = had && strcmp(had, space) == 0;
        }
        if (put) continue;
        char *ns = unity_cs_namespace(space, strlen(space));
        const char *dot = strrchr(space, '.'), *last = !*space ? "Functions" : dot ? dot + 1 : space;
        char *class = unity_cs_identifier(last, strlen(last));
        const type *on = NULL; // One of the namespace that's called as its class, which takes them
        for (int k = 0; k < g->type_count && !on; k++) {
            const type *t = &g->types[k];
            if ((t->base || t->live) && !t->scene && strcmp(t->cs, class) == 0 && strcmp(t->ns ? t->ns : "", ns ? ns : "") == 0) on = t;
        }
        open_namespace(o, ns);
        putf(o, "    public %spartial %s %s\n    {\n", on ? "" : "static ", on && !on->base ? "struct" : "class", class);
        for (int k = i; k < commands->count; k++) {
            const char *its = json_str(json_get(commands->items[k], "space"));
            if (its && strcmp(its, space) == 0) put_command_call(o, g, on, class, commands->items[k]);
        }
        puts_(o, "    }\n}\n");
        free(class);
        free(ns);
    }
}

// A class's C# (a PurrComponent, PurrSingleton, PurrEvent or PurrCommand, with its Value as the game's C lays it out),
// inside its namespace; a component's entry of components.json into `map`.
static void write_class(out *o, game *g, const type *t, out *map)
{
    const bool component = t->component, command = strcmp(t->base, "PurrCommand") == 0;
    const bool event = strcmp(t->base, "PurrEvent") == 0;
    const unity_component_rules *rules = component ? unity_rules_of(g->mappings, t->bare) : NULL;
    if (component) {
        putf(o, "    // Purr's component %s: its fields as authored outside Play, its entity's values in Play (PurrComponent)\n", t->bare);
        put_type_summary(o, g, "    ", "component", t->bare, NULL);
        if (rules && rules->hidden) {
            puts_(o, "    // Its package's own (its unity.json): no GameObject is given it in Unity\n"
                     "    [global::UnityEngine.AddComponentMenu(\"\")]\n");
        } else {
            puts_(o, "    [global::UnityEngine.AddComponentMenu(\"PurrNet Cheetah/");
            for (const char *c = t->bare; *c; c++) {
                if (*c == '.') puts_(o, "/");
                else if (*c == '"' || *c == '\\') {
                    putn(o, "\\", 1);
                    putn(o, c, 1);
                } else putn(o, c, 1);
            }
            puts_(o, "\")]\n");
        }
        puts_(o, "    [global::UnityEngine.DisallowMultipleComponent]\n"
                 "    [global::UnityEngine.Icon(global::PurrNet.Cheetah.Unity.PurrIcon.Component)]\n");
        if (rules && rules->shape) {
            // What the Scene view draws of it, and edits with handles (dev.purrnet.cheetah's PurrShapes)
            putf(o, "    [global::PurrNet.Cheetah.Unity.PurrShape(\"%s\", \"%s\", \"%s\", \"%s\")]\n", rules->shape, rules->size,
                 rules->center ? rules->center : "", rules->height ? rules->height : "");
        }
        if (rules && rules->outline_count) {
            // A shape of points the Scene view draws, and edits with a handle each (dev.purrnet.cheetah's PurrShapes)
            puts_(o, "    [global::PurrNet.Cheetah.Unity.PurrOutline(new[] { ");
            for (int k = 0; k < rules->outline_count; k++) putf(o, "%s\"%s\"", k ? ", " : "", rules->outline[k]);
            putf(o, " }, \"%s\", \"%s\", %s, %s)]\n", rules->outline_radius ? rules->outline_radius : "",
                 rules->outline_closed ? rules->outline_closed : "", rules->outline_loops ? "true" : "false",
                 rules->outline_hull ? "true" : "false");
        }
        if (rules && rules->joint_a) {
            // Its anchors the Scene view draws, and edits with handles (dev.purrnet.cheetah's PurrJoints)
            putf(o, "    [global::PurrNet.Cheetah.Unity.PurrJoint(\"%s\", \"%s\", \"%s\", \"%s\", \"%s\", \"%s\")]\n", rules->joint_a, rules->joint_b,
                 rules->anchor_a, rules->anchor_b, rules->rotation_a ? rules->rotation_a : "",
                 rules->rotation_b ? rules->rotation_b : "");
        }
        if (rules && rules->part_of) {
            // Its entity's shapes are on another's body: where they are is shown from it in Play (PurrParts)
            putf(o, "    [global::PurrNet.Cheetah.Unity.PurrPart(\"%s\")]\n", rules->part_of);
        }
    } else if (command) {
        putf(o, "    // Purr's command %s: PurrRunner.Send sends it, as local code's Send does (PurrCommand)\n", t->bare);
        put_type_summary(o, g, "    ", "command", t->bare, NULL);
    } else if (event) {
        putf(o, "    // Purr's event %s, as this machine's local handlers hear it: PurrEvents.Subscribe, a component's Subscribe (PurrEvent)\n", t->bare);
        put_type_summary(o, g, "    ", "event", t->bare, NULL);
    } else {
        putf(o, "    // Purr's singleton %s, as Purr's views see it this frame: PurrRunner.Get (PurrSingleton)\n", t->bare);
        put_type_summary(o, g, "    ", "singleton", t->bare, NULL);
    }
    // A part's field naming its body's GameObject, which the shapes beside it are placed from each frame: read through
    // the class itself (IPurrPart), where reflection found the field by the attribute's name
    const char *part_id = NULL;
    for (int i = 0; rules && rules->part_of && i < t->field_count; i++) {
        const field *f = &t->fields[i];
        if (strcmp(f->name, rules->part_of) != 0 || native_field(g, t, f) || unity_field_read_back(rules, f->name)) continue;
        const ctype *ct = field_ctype(g, f);
        if (ct->kind == CK_ENTITY && authorable(g, ct)) part_id = t->ids[i];
    }
    putf(o, "    public sealed partial class %s : global::PurrNet.Cheetah.Unity.%s%s\n    {\n", t->cs, t->base,
         part_id ? ", global::PurrNet.Cheetah.Unity.IPurrPart" : event ? ", global::PurrNet.Cheetah.IEvent" : "");
    if (component) {
        char guid[33];
        unity_code_guid(t->bare, guid);
        puts_(map, "{\"name\": ");
        put_json_text(map, t->bare);
        putf(map, ", \"guid\": \"%s\", \"fields\": [", guid);
    }
    out live = {0}, locals = {0}, assets = {0};
    puts_(&live, "");
    puts_(&locals, "");
    puts_(&assets, "");
    int mapped = 0;
    for (int i = 0; i < t->field_count; i++) {
        const field *f = &t->fields[i];
        char *id = copy(t->ids[i]);
        const char *key = id[0] == '@' ? id + 1 : id; // What Unity's YAML calls it
        const ctype *ct = field_ctype(g, f);
        out from = {0};
        putf(&from, "v.%s", id);
        if (!command && !event && native_field(g, t, f)) {
            // A C library's state: nothing of Unity's
        } else if (command) {
            // Its declared default, and its part of Pack
            char *cs = packs(g, ct) ? live_cs(g, ct, false) : NULL;
            if (cs) {
                put_field_summary(o, g, t, f, "        ");
                putf(o, "        public %s %s", cs, id);
                out initial = {0};
                puts_(&initial, "");
                if (put_initial(&initial, g, t, f, ct)) putf(o, " = %s", initial.s);
                free(initial.s);
                puts_(o, ";\n");
                putf(&live, "            v.%s = ", id);
                out self = {0};
                putf(&self, "this.%s", id); // A field named `v` or `writer`, as Pack's local and parameter, is the field
                put_pack(&live, g, ct, self.s);
                free(self.s);
                puts_(&live, ";\n");
            }
            free(cs);
        } else if (!component) {
            put_live_field(o, &live, g, t, f, ct, id, from.s, "this.", "", "        ");
        } else if (component && t->placed && unity_object_field(f)) {
            // A component of local entities: one of Unity's own objects is this machine's on one, which the
            // inspector sets and Purr is handed by the field's place in the component (WriteAssets), as a local part's
            put_unity_field(o, &assets, g, t, f, id, true);
        } else if (unity_field_read_back(rules, f->name)) {
            // The package's answer, as the match has it: written in Play, never authored (no Inspector draws it)
            put_live_field(o, &live, g, t, f, ct, id, from.s, "this.", "[global::System.NonSerialized, global::PurrNet.Cheetah.Unity.PurrReadBack] ", "        ");
        } else if (authorable(g, ct)) {
            char *cs = live_cs(g, ct, false);
            const unity_scale by = unity_field_scale(rules, f->name);
            const bool point = unity_field_point(rules, f->name);
            put_field_summary(o, g, t, f, "        ");
            if (unity_field_hidden(rules, f->name)) puts_(o, "        [global::UnityEngine.HideInInspector] // Its package's own\n");
            if (by != UNITY_SCALE_NONE) puts_(o, "        [global::UnityEngine.Tooltip(\"By the GameObject's scale, as a collider's size is\")]\n");
            if (point) puts_(o, "        [global::UnityEngine.Tooltip(\"In the GameObject's own space, with its scale\")]\n");
            putf(o, "        public %s %s", cs, id);
            out initial = {0};
            puts_(&initial, "");
            if (put_initial(&initial, g, t, f, ct)) putf(o, " = %s", initial.s);
            free(initial.s);
            puts_(o, ";\n");
            // The field by `this.`, so one named as ReadLive's parameters and locals (`values`, `packet`, `v`...) is
            // the field
            out self = {0};
            putf(&self, "this.%s", id);
            putf(&live, "            %s = ", self.s);
            put_conv(&live, g, ct, from.s, "packet", "runner", false, 0, self.s);
            puts_(&live, ";\n");
            // The match has it by the scale: shown as authored, divided by it. Where it places the component on its
            // body, which a part's is another's, it's shown from where that is.
            char by_name[32] = "";
            if (by != UNITY_SCALE_NONE) {
                snprintf(by_name, sizeof by_name, "%s", unity_scale_name(by));
                by_name[0] = (char)(by_name[0] - 'a' + 'A');
            }
            if (point) {
                // The match has its points with the scale, a part's in its body's frame: shown in the GameObject's own
                putf(&live, "            %s = global::PurrNet.Cheetah.Unity.PurrParts.Points(%s, this);\n", self.s, self.s);
            } else if (rules && rules->placed && strcmp(rules->placed, f->name) == 0 && ct->kind == CK_PRIM
                && (strcmp(prims[ct->prim].purr, "float2") == 0 || strcmp(prims[ct->prim].purr, "float3") == 0)) {
                putf(&live, "            %s = global::PurrNet.Cheetah.Unity.PurrParts.Placed(%s, this%s%s);\n", self.s, self.s,
                     by_name[0] ? ", global::PurrNet.Cheetah.Unity.PurrScale.By." : "", by_name);
            } else if (by_name[0]) {
                putf(&live, "            %s = global::PurrNet.Cheetah.Unity.PurrScale.Unscale(%s, transform, global::PurrNet.Cheetah.Unity.PurrScale.By.%s);\n", self.s, self.s, by_name);
            }
            free(self.s);
            free(cs);
            if (mapped++) puts_(map, ", ");
            puts_(map, "{\"name\": ");
            put_json_text(map, f->name);
            puts_(map, ", \"key\": ");
            put_json_text(map, key);
            putf(map, ", \"shape\": %d}", shape_of(g, ct));
        } else if (readable(g, ct)) {
            // Read in Play, never authored: a map, a grid, a container of containers
            put_live_field(o, &live, g, t, f, ct, id, from.s, "this.", "[global::System.NonSerialized] ", "        ");
        } else {
            // A Purr value as text: what Unity can't hold as itself
            put_field_summary(o, g, t, f, "        ");
            puts_(o, "        [global::UnityEngine.Tooltip(\"");
            put_escaped(o, f->type);
            puts_(o, ", as Purr code writes a value of it: empty for its default\")]\n");
            putf(o, "        public string %s = \"\";\n", id);
            if (mapped++) puts_(map, ", ");
            puts_(map, "{\"name\": ");
            put_json_text(map, f->name);
            puts_(map, ", \"key\": ");
            put_json_text(map, key);
            putf(map, ", \"shape\": %d}", shape_of(g, ct));
        }
        free(from.s);
        free(id);
    }
    if (!command && !event) put_local_fields(o, &locals, &assets, g, t, component);
    if (component) puts_(map, "]}");
    const json *commands = component ? json_get(g->outline, "csharpCommands") : NULL;
    for (int i = 0; commands && commands->kind == JSON_ARRAY && i < commands->count; i++) {
        const char *on = json_str(json_get(commands->items[i], "on"));
        if (on && strcmp(on, t->bare) == 0) put_command_call(o, g, t, t->cs, commands->items[i]);
    }
    puts_(o, "\n        public override string PurrName => \"");
    put_escaped(o, t->bare);
    puts_(o, "\";\n\n");
    if (part_id) {
        putf(o, "        // The GameObject of the body its entity is a part of, for the shapes beside it (PurrParts)\n"
                "        global::UnityEngine.GameObject global::PurrNet.Cheetah.Unity.IPurrPart.PurrPartOf => %s;\n\n", part_id);
    }
    if (command) {
        puts_(o, "        protected override void Pack(global::PurrNet.Cheetah.Unity.PurrCommandWriter writer)\n        {\n            var v = new Value();\n");
        puts_(o, live.s);
        puts_(o, "            writer.Value(v);\n        }\n\n");
    } else {
        putf(o, "        protected override unsafe void ReadLive(byte* values, %sglobal::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner)\n        {\n",
             event ? "" : "byte* locals, ");
        if (live.n) {
            puts_(o, "            var v = *(Value*)values;\n");
            puts_(o, live.s);
        }
        puts_(o, locals.s);
        puts_(o, "        }\n\n");
    }
    if (assets.n) {
        puts_(o, "        protected override void WriteAssets(global::PurrNet.Cheetah.Unity.PurrAssets assets)\n        {\n");
        puts_(o, assets.s);
        puts_(o, "        }\n\n");
    }
    free(assets.s);
    free(locals.s);
    free(live.s);
    write_value(o, g, t, "        ", true);
    puts_(o, "    }\n");
}

// A component's file (Components/...): its class, and its entry of components.json into `map`.
static char *write_component(game *g, const type *t, out *map)
{
    out o = {0};
    puts_(&o, header);
    open_namespace(&o, t->ns);
    write_class(&o, g, t, map);
    puts_(&o, "}\n");
    return o.s;
}

// Whether `t` is a local singleton of the game's (`local singleton`, or [Local] on an ISingleton of its C#): a struct
// whose Unity side is a component a scene holds (PurrSingletonComponent, write_singleton_component), not a C# struct
static bool local_singleton(const game *g, const type *t)
{
    if (!t->live || !g->outline) return false;
    const json *declared = declared_type(&g->declared, t->bare);
    const json *local = declared ? json_get(declared, "local") : NULL;
    return local && local->kind == JSON_TRUE && strcmp(str(declared, "kind"), "singleton") == 0;
}

// A local singleton's component's file (Components/...): its fields as authored, written into the game's local
// singleton as the game starts and as its scene loads, the singleton's values in Play, where an edit writes them again
// (PurrSingletonComponent); Unity's own objects handed over by WriteAssets, as a component's local part's.
static char *write_singleton_component(game *g, const type *t)
{
    out o = {0}, live = {0}, put = {0}, assets = {0};
    puts_(&live, "");
    puts_(&put, "");
    puts_(&assets, "");
    puts_(&o, header);
    open_namespace(&o, t->ns);
    putf(&o, "    // Purr's local singleton %s: its fields as authored, which the game's takes as it starts or this one's scene\n"
             "    // loads, and its values in Play, which an edit there writes again (PurrSingletonComponent)\n", t->bare);
    put_type_summary(&o, g, "    ", "singleton", t->bare, NULL);
    puts_(&o, "    [global::UnityEngine.AddComponentMenu(\"PurrNet Cheetah/");
    for (const char *c = t->bare; *c; c++) {
        if (*c == '.') puts_(&o, "/");
        else if (*c == '"' || *c == '\\') {
            putn(&o, "\\", 1);
            putn(&o, c, 1);
        } else putn(&o, c, 1);
    }
    puts_(&o, "\")]\n    [global::UnityEngine.DisallowMultipleComponent]\n"
              "    [global::UnityEngine.Icon(global::PurrNet.Cheetah.Unity.PurrIcon.Component)]\n");
    putf(&o, "    public sealed partial class %s : global::PurrNet.Cheetah.Unity.PurrSingletonComponent\n    {\n", t->cs);
    for (int i = 0; i < t->field_count; i++) {
        const field *f = &t->fields[i];
        if (native_field(g, t, f)) continue;
        const ctype *ct = field_ctype(g, f);
        const char *id = t->ids[i];
        out from = {0};
        putf(&from, "v.%s", id);
        if (unity_object_field(f)) {
            put_unity_field(&o, &assets, g, t, f, id, true);
        } else if (authorable(g, ct)) {
            char *cs = live_cs(g, ct, false);
            put_field_summary(&o, g, t, f, "        ");
            putf(&o, "        public %s %s", cs, id);
            out initial = {0};
            puts_(&initial, "");
            if (put_initial(&initial, g, t, f, ct)) putf(&o, " = %s", initial.s);
            free(initial.s);
            puts_(&o, ";\n");
            // The field by `this.`, as a component's (write_class)
            out self = {0};
            putf(&self, "this.%s", id);
            putf(&live, "            %s = ", self.s);
            put_conv(&live, g, ct, from.s, "packet", "runner", false, 0, self.s);
            puts_(&live, ";\n");
            out at = {0};
            putf(&at, "(into + %u)", f->offset);
            put_local_field(&put, g, ct, self.s, at.s, "            ");
            free(at.s);
            free(self.s);
            free(cs);
        } else if (readable(g, ct)) {
            // Read in Play, never authored: a map, a grid, a container of containers
            put_live_field(&o, &live, g, t, f, ct, id, from.s, "this.", "[global::System.NonSerialized] ", "        ");
        }
        free(from.s);
    }
    puts_(&o, "\n        public override string PurrName => \"");
    put_escaped(&o, t->bare);
    puts_(&o, "\";\n\n");
    putf(&o, "        protected override unsafe void ReadLive(byte* values, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner)\n"
             "        {\n");
    if (live.n) {
        puts_(&o, "            var v = *(Value*)values;\n");
        puts_(&o, live.s);
    }
    puts_(&o, "        }\n\n");
    putf(&o, "        protected override unsafe void WriteValue(byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)\n        {\n%s"
             "        }\n\n", put.s);
    putf(&o, "        protected override uint ValueSize => %uu;\n\n", t->size);
    if (assets.n) {
        puts_(&o, "        protected override void WriteAssets(global::PurrNet.Cheetah.Unity.PurrAssets assets)\n        {\n");
        puts_(&o, assets.s);
        puts_(&o, "        }\n\n");
    }
    write_value(&o, g, t, "        ", true);
    puts_(&o, "    }\n}\n");
    free(live.s);
    free(put.s);
    free(assets.s);
    return o.s;
}

// ---------------------------------------------------------------------------
// The data structs: one C# struct of each type the game's .purr files and packages declare (PurrNet.Cheetah.Game.Ball), its
// fields in the types of Purr's C# API (PurrNet.Cheetah.Api: Unity.Mathematics' vectors, UnityEngine.Color, C#'s collections,
// PurrNet.Cheetah.Entity), implementing Purr's marker interface. Game C# takes them in systems and spawns them (the lowering
// names them without PurrNet.Cheetah.Game.), and scripts read them (PurrEntity.Get<Ball>, PurrRunner.Get<S>, On<E>). A type
// the game's C# declares has its own, and Purr's own are PurrNet.Cheetah.Api's (PurrNet.Cheetah.Owner).

static csharp_data_call outline_call(const game *g, const json *shape);

// The data struct of `t` by its whole C# name, global::PurrNet.Cheetah.Game.Combat.Health. malloc'd.
static char *data_full(const type *t)
{
    return csharp_data_full("global::PurrNet.Cheetah.Game", t->bare);
}

// An enum's C# for the data structs: the game's own (dev.purrnet.cheetah.generated's, PurrNet.Cheetah.Game.Combat.Kind), Purr's own (PurrNet.Cheetah.Api's,
// PurrNet.Cheetah.Anchor), or NULL for one the game's C# declares, which dev.purrnet.cheetah.generated can't name
static char *data_enum(const game *g, const enumeration *e)
{
    const json *d = declaration(g, e->name, "enum");
    if (d) return in_folder(str(d, "file"), UNITY_CSHARP_FOLDER) ? NULL : copy(e->full);
    out o = {0};
    putf(&o, "global::PurrNet.Cheetah.%s", e->name);
    return o.s;
}

// ...and a type's: its data struct, or Purr's own; NULL for one the game's C# declares, and for the player's camera that
// every input carries (add_player_camera): the host writes it over whatever a script set, and PurrNet.Cheetah.Api has none
static char *data_struct(const type *s)
{
    if (s->data) return data_full(s);
    if (!s->builtin || strcmp(s->bare, "PurrCameraSent") == 0) return NULL;
    out o = {0};
    if (strcmp(s->kind, "event") == 0) putf(&o, "global::PurrNet.Cheetah.Events.%s", s->bare);
    else putf(&o, "global::%s.%s", csharp_api_space(s->bare, strlen(s->bare)), s->bare);
    return o.s;
}

// The C# of a value of `t` in a data struct (csharp_data.h), or NULL for one it has none of (a type of the game's
// C#). malloc'd.
static char *data_cs(const game *g, const ctype *t)
{
    static const csharp_data_holder holders[] = {[CK_LIST] = CSHARP_LIST, [CK_SET] = CSHARP_SET, [CK_MAP] = CSHARP_MAP,
                                                 [CK_ARRAY] = CSHARP_ARRAY, [CK_OPTIONAL] = CSHARP_OPTIONAL};
    switch (t->kind) {
    case CK_LIST:
    case CK_SET:
    case CK_MAP:
    case CK_ARRAY:
    case CK_OPTIONAL:
        if ((t->kind == CK_ARRAY || t->kind == CK_OPTIONAL) && t->elem->kind == CK_ARRAY) return NULL;
        return csharp_data_holding(holders[t->kind], data_cs(g, t->elem), t->kind == CK_MAP ? data_cs(g, t->value) : NULL);
    case CK_GRID: return csharp_data_holding(t->dims == 2 ? CSHARP_GRID2 : CSHARP_GRID3, data_cs(g, t->elem), NULL);
    case CK_ENUM: return data_enum(g, &g->enums[t->ref]);
    case CK_STRUCT: return data_struct(&g->types[t->ref]);
    case CK_ENTITY: return copy(csharp_data_prim(local_entity(t) ? "LocalEntity" : "Entity", local_entity(t) ? 11 : 6));
    case CK_STRING: return copy("string");
    case CK_PRIM: return copy(csharp_data_prim(t->purr, strlen(t->purr)));
    case CK_RESOURCE: return copy(csharp_data_resource(t->purr, strlen(t->purr), NULL));
    default: return NULL;
    }
}

// The C# of a type a function takes or gives, as the outline says it (outline.c, put_function), whose shapes hold what
// they hold: NULL for one C# has none of. malloc'd.
static char *outline_cs(const game *g, const json *shape)
{
    static const struct { const char *word; csharp_data_holder holder; } holders[] = {
        {"list", CSHARP_LIST}, {"set", CSHARP_SET}, {"map", CSHARP_MAP}, {"array", CSHARP_ARRAY}, {"optional", CSHARP_OPTIONAL}, {"grid", CSHARP_GRID2},
    };
    const char *word = str(shape, "kind"), *name = str(shape, "name");
    const json *item = json_get(shape, "item"), *value = json_get(shape, "value");
    for (size_t i = 0; item && i < sizeof holders / sizeof holders[0]; i++) {
        if (strcmp(word, holders[i].word) != 0) continue;
        const csharp_data_holder holder = holders[i].holder == CSHARP_GRID2 && json_int(json_get(shape, "dim"), 2) == 3 ? CSHARP_GRID3 : holders[i].holder;
        if ((holder == CSHARP_ARRAY || holder == CSHARP_OPTIONAL) && strcmp(str(item, "kind"), "array") == 0) return NULL;
        return csharp_data_holding(holder, outline_cs(g, item), value ? outline_cs(g, value) : NULL);
    }
    if (strcmp(word, "entity") == 0) name = "Entity"; // An Entity<Enemy>, which its handle is
    if (strcmp(word, "localEntity") == 0) name = "LocalEntity";
    if (strcmp(word, "function") == 0) {
        csharp_data_call call = outline_call(g, shape);
        char *func = csharp_data_func(&call);
        csharp_data_call_free(&call);
        return func;
    }
    for (int i = 0; i < g->enum_count; i++) {
        if (strcmp(g->enums[i].name, name) == 0) return data_enum(g, &g->enums[i]);
    }
    for (int i = 0; i < g->type_count; i++) {
        if (strcmp(g->types[i].name, name) == 0) return data_struct(&g->types[i]);
    }
    const char *prim = csharp_data_prim(name, strlen(name));
    bool generic = false;
    const char *resource = prim ? NULL : csharp_data_resource(name, strlen(name), &generic);
    return prim ? copy(prim) : resource && !generic ? copy(resource) : NULL;
}

static csharp_data_call outline_call(const game *g, const json *shape)
{
    csharp_data_call call = {0};
    const json *takes = json_get(shape, "takes"), *gives = json_get(shape, "gives");
    const unsigned mut = number(shape, "mut", 0);
    for (int i = 0; takes && takes->kind == JSON_ARRAY && i < takes->count; i++) {
        csharp_data_take(&call, outline_cs(g, takes->items[i]), mut >> i & 1u);
    }
    call.nothing = !gives;
    if (gives) call.returns = outline_cs(g, gives);
    return call;
}

// Whether a data struct's value of `t` holds what a read fills where the value read before has it (text, a container,
// a struct of the game's that holds any): a container's elements of it are read with the one read before beside them
// (PurrRead's forms whose conversions take `had`), so reading again makes nothing new where nothing changed
static bool data_holds(const game *g, const ctype *t)
{
    switch (t->kind) {
    case CK_STRING:
    case CK_LIST:
    case CK_SET:
    case CK_MAP:
    case CK_GRID:
    case CK_ARRAY: return true;
    case CK_STRUCT: return g->types[t->ref].data != NULL;
    case CK_OPTIONAL: return t->elem->kind == CK_STRING || t->elem->kind == CK_LIST || t->elem->kind == CK_SET || t->elem->kind == CK_MAP;
    default: return false;
    }
}

// Converts `expr`, a value of `t` as laid out, to the data struct's (data_cs), as a C# expression: false for one
// that isn't read from the match in Unity (a handle of Purr's own). `into` as put_conv's.
static bool put_data_conv(out *o, const game *g, const ctype *t, const char *expr, const char *packet, const char *runner,
                          const int depth, const char *into)
{
    char e[16], p[16], r[16];
    snprintf(e, sizeof e, "e%d", depth);
    snprintf(p, sizeof p, "p%d", depth);
    snprintf(r, sizeof r, "r%d", depth);
    switch (t->kind) {
    case CK_OPTIONAL: {
        // A T? keeps its value and then whether it has one (a byte), which C#'s Nullable lays out otherwise: C#'s T? of
        // its value read where it has one, null where it hasn't. `expr` is its bytes (a fixed buffer). A value that's a
        // reference (text, a container) fills `into`'s as a field's would.
        char *layout = layout_cs(g, t->elem), *cs = data_cs(g, t->elem);
        const bool reference = t->elem->kind == CK_STRING || t->elem->kind == CK_LIST || t->elem->kind == CK_SET
                            || t->elem->kind == CK_MAP;
        bool ok = layout && cs && t->size > t->elem->size;
        if (ok) {
            out inner = {0}, value = {0};
            putf(&inner, "(*(%s*)%s)", layout, expr);
            puts_(&value, "");
            ok = put_data_conv(&value, g, t->elem, inner.s, packet, runner, depth, reference ? into : NULL);
            if (ok) putf(o, "(%s[%u] != 0 ? (%s%s)%s : null)", expr, t->elem->size, cs, reference ? "" : "?", value.s);
            free(inner.s);
            free(value.s);
        }
        free(layout);
        free(cs);
        return ok;
    }
    case CK_PRIM: {
        const char *laid = prims[t->prim].cs, *api = csharp_data_prim(prims[t->prim].purr, strlen(prims[t->prim].purr));
        if (strcmp(laid, api) == 0) puts_(o, expr);
        else if (strcmp(prims[t->prim].purr, "char") == 0) putf(o, "(char)%s", expr);
        // A player is its place in the match there and PurrNet's PlayerID in C#: the player PurrNet has at the place
        else if (strcmp(prims[t->prim].purr, "PlayerID") == 0) putf(o, "global::PurrNet.Cheetah.Unity.PurrConvert.Player(%s, %s)", expr, runner);
        else putf(o, "global::PurrNet.Cheetah.Unity.PurrConvert.Bits<%s, %s>(%s)", laid, api, expr);
        return true;
    }
    case CK_STRING:
        if (into) putf(o, "%s.Read(%s, %s)", expr, packet, into);
        else putf(o, "%s.Read(%s)", expr, packet);
        return true;
    case CK_ENTITY:
        // A LocalEntity is the local world's handle, its own namespace: PurrRunner.GameObjectOf finds what shows it
        putf(o, "new global::PurrNet.Cheetah.%s(%s.birth, %s.lineage)", strcmp(t->purr, "LocalEntity") == 0 ? "LocalEntity" : "Entity", expr, expr);
        return true;
    case CK_ENUM: {
        char *cs = data_cs(g, t);
        if (cs && strcmp(cs, g->enums[t->ref].full) != 0) putf(o, "(%s)%s", cs, expr);
        else puts_(o, expr);
        free(cs);
        return true;
    }
    case CK_STRUCT: {
        const type *s = &g->types[t->ref];
        char *cs = data_cs(g, t);
        if (s->data) putf(o, "global::" AUTHORING ".PurrGameData.Read%d((byte*)&%s, %s, %s, %s)", s->data_index, expr, packet, runner,
                          into ? into : "default");
        else putf(o, "global::PurrNet.Cheetah.Unity.PurrConvert.Value<%s>((byte*)&%s, %uu, %s, %s)", cs, expr, s->size, packet, runner);
        free(cs);
        return true;
    }
    case CK_LIST:
    case CK_SET:
    case CK_ARRAY: {
        if (t->kind == CK_LIST && t->elem->kind == CK_STRING && into) {
            putf(o, "global::PurrNet.Cheetah.Unity.PurrRead.Texts(%s, %s.handle, %s)", packet, expr, into);
            return true;
        }
        char *layout = layout_cs(g, t->elem), *cs = data_cs(g, t->elem);
        if (!layout || !cs) {
            free(layout);
            free(cs);
            return false;
        }
        // Elements that hold text or containers are read into the ones read before (`h`), as a field is
        const bool held = data_holds(g, t->elem);
        char h[16], had[24];
        snprintf(h, sizeof h, "h%d", depth);
        snprintf(had, sizeof had, ", %s", h);
        if (!held) had[0] = '\0';
        if (t->kind == CK_ARRAY) putf(o, "global::PurrNet.Cheetah.Unity.PurrRead.Array<%s, %s>(%s, %s, %s, %d, (%s, %s, %s%s) => ", layout, cs, packet,
                                     runner, expr, t->length, e, p, r, had);
        else putf(o, "global::PurrNet.Cheetah.Unity.PurrRead.%s<%s, %s>(%s, %s, %s.handle, (%s, %s, %s%s) => ", t->kind == CK_LIST ? "List" : "HashSet",
                  layout, cs, packet, runner, expr, e, p, r, had);
        const bool read = put_data_conv(o, g, t->elem, e, p, r, depth + 1, held ? h : NULL);
        if (!read) puts_(o, "default");
        if (into) putf(o, ", %s", into);
        puts_(o, ")");
        free(layout);
        free(cs);
        return true;
    }
    case CK_GRID: {
        // Into PurrNet.Cheetah.Api's grid, whose cells the package's runtime fills (PurrGameRead): of plain values alone, as a
        // grid's cells are
        const ckind kind = t->elem->kind;
        if (kind != CK_PRIM && kind != CK_ENTITY && kind != CK_ENUM && kind != CK_STRUCT) return false;
        char *layout = layout_cs(g, t->elem), *cs = data_cs(g, t->elem);
        const bool ok = layout && cs;
        if (ok) {
            putf(o, "global::PurrNet.Cheetah.Unity.PurrGameRead.Grid%d<%s, %s>(%s, %s, %s.handle, (%s, %s, %s) => ", t->dims, layout, cs, packet, runner,
                 expr, e, p, r);
            if (!put_data_conv(o, g, t->elem, e, p, r, depth + 1, NULL)) puts_(o, "default");
            putf(o, ", %s)", into ? into : "default");
        }
        free(layout);
        free(cs);
        return ok;
    }
    case CK_RESOURCE:
        // Unity's own objects are the runner's to say (the number purr_external_ref holds); Purr's own handles are
        // names inside the game's library, which nothing in C# reads: left as made
        if (!unity_object(t)) return false;
        putf(o, "global::PurrNet.Cheetah.Unity.PurrRunner.UnityObject<%s>(%s, *(ulong*)%s)", csharp_data_resource(t->purr, strlen(t->purr), NULL), runner,
             expr);
        return true;
    case CK_MAP: {
        char *lk = layout_cs(g, t->elem), *lv = layout_cs(g, t->value);
        char *ck = data_cs(g, t->elem), *cv = data_cs(g, t->value);
        const bool ok = lk && lv && ck && cv;
        if (ok) {
            // Keys and values that hold text or containers are read into the ones read before (`hk`, `h`)
            const bool held = data_holds(g, t->elem) || data_holds(g, t->value);
            char k[16], hk[16], h[16], hads[2][24];
            snprintf(k, sizeof k, "k%d", depth);
            snprintf(hk, sizeof hk, "hk%d", depth);
            snprintf(h, sizeof h, "h%d", depth);
            snprintf(hads[0], sizeof hads[0], ", %s", hk);
            snprintf(hads[1], sizeof hads[1], ", %s", h);
            if (!held) hads[0][0] = hads[1][0] = '\0';
            putf(o, "global::PurrNet.Cheetah.Unity.PurrRead.Map<%s, %s, %s, %s>(%s, %s, %s.handle, (%s, %s, %s%s) => ", lk, lv, ck, cv, packet, runner,
                 expr, k, p, r, hads[0]);
            if (!put_data_conv(o, g, t->elem, k, p, r, depth + 1, held && data_holds(g, t->elem) ? hk : NULL)) puts_(o, "default");
            putf(o, ", (%s, %s, %s%s) => ", e, p, r, hads[1]);
            if (!put_data_conv(o, g, t->value, e, p, r, depth + 1, held && data_holds(g, t->value) ? h : NULL)) puts_(o, "default");
            if (into) putf(o, ", %s", into);
            puts_(o, ")");
        }
        free(lk);
        free(lv);
        free(ck);
        free(cv);
        return ok;
    }
    default: return false;
    }
}

// The other way (scripts' Set): `src`, a data struct's value of `t` (a C# expression), written as lines
// at `indent` into the layout at `at` (a byte* expression) for purr_embed_local_value, its text and containers into
// the PurrLocalWriter `w`. False, with nothing written, for what the local state takes no value of from here (Purr's
// own structs and resources, which the game keeps as they are): the bytes there stay what the local
// state has, a container's handle PurrLocalWriter.Keep. `offset` is a local part's own field's place, -1 inside a
// value: Unity's own objects are handed over by it too (purr_embed_local_object).
static bool put_data_write(out *o, const game *g, const ctype *t, const char *src, const char *at, const char *w, const char *indent,
                           const int depth, const int64_t offset);
static bool data_puts(const game *g, const type *t);
static bool data_compares(const type *t);

// A lambda making `t`'s value as the layout has it from a data struct's (a container's element: `L x = ...`), into
// `o`: false where put_data_write writes none
static bool put_data_element(out *o, const game *g, const ctype *t, const int depth)
{
    char *layout = layout_cs(g, t);
    if (!layout && t->kind == CK_RESOURCE && unity_object(t)) layout = copy("ulong");
    if (!layout) return false;
    char e[16], w[16], x[16], at[32];
    snprintf(e, sizeof e, "e%d", depth);
    snprintf(w, sizeof w, "w%d", depth);
    snprintf(x, sizeof x, "x%d", depth);
    snprintf(at, sizeof at, "(byte*)&%s", x);
    out body = {0};
    puts_(&body, "");
    const bool ok = put_data_write(&body, g, t, e, at, w, " ", depth + 1, -1);
    if (ok) putf(o, "(%s, %s) => { var %s = default(%s);%s return %s; }", e, w, x, layout, body.s, x);
    free(body.s);
    free(layout);
    return ok;
}

static bool put_data_write(out *o, const game *g, const ctype *t, const char *src, const char *at, const char *w, const char *indent,
                           const int depth, const int64_t offset)
{
    const bool line = strcmp(indent, " ") != 0;
    const char *end = line ? "\n" : "";
    switch (t->kind) {
    case CK_PRIM: {
        const char *laid = prims[t->prim].cs, *api = csharp_data_prim(prims[t->prim].purr, strlen(prims[t->prim].purr));
        if (strcmp(laid, api) == 0) putf(o, "%s*(%s*)%s = %s;%s", indent, laid, at, src, end);
        else if (strcmp(prims[t->prim].purr, "char") == 0) putf(o, "%s*(int*)%s = %s;%s", indent, at, src, end);
        else if (strcmp(prims[t->prim].purr, "PlayerID") == 0) putf(o, "%s*(uint*)%s = global::PurrNet.Cheetah.Unity.PurrConvert.Place(%s);%s", indent, at, src, end);
        else putf(o, "%s*(%s*)%s = global::PurrNet.Cheetah.Unity.PurrConvert.Bits<%s, %s>(%s);%s", indent, laid, at, api, laid, src, end);
        return true;
    }
    case CK_STRING: putf(o, "%s*(global::PurrNet.Cheetah.Unity.PurrText*)%s = %s.Text(%s);%s", indent, at, w, src, end); return true;
    case CK_ENTITY: {
        const char *id = local_entity(t) ? "global::PurrNet.Cheetah.Unity.PurrLocalEntityId" : "global::PurrNet.Cheetah.Unity.PurrEntityId";
        putf(o, "%s*(%s*)%s = new %s { birth = %s.birth, lineage = %s.lineage };%s", indent, id, at, id, src, src, end);
        return true;
    }
    case CK_ENUM: putf(o, "%s*(%s*)%s = (%s)%s;%s", indent, g->enums[t->ref].full, at, g->enums[t->ref].full, src, end); return true;
    case CK_STRUCT:
        if (!data_puts(g, &g->types[t->ref])) return false; // Purr's own (Random...): the game's to write
        putf(o, "%sglobal::" AUTHORING ".PurrGameData.Put%d(%s, %s, %s);%s", indent, g->types[t->ref].data_index, src, at, w, end);
        return true;
    case CK_LIST:
    case CK_SET:
    case CK_GRID: {
        if (t->kind == CK_LIST && t->elem->kind == CK_STRING) {
            putf(o, "%s*(global::PurrNet.Cheetah.Unity.PurrList*)%s = %s.Texts(%s);%s", indent, at, w, src, end);
            return true;
        }
        if (t->kind == CK_GRID && t->elem->kind != CK_PRIM && t->elem->kind != CK_ENTITY && t->elem->kind != CK_ENUM
            && t->elem->kind != CK_STRUCT) return false;
        char *layout = layout_cs(g, t->elem), *cs = data_cs(g, t->elem);
        if (t->kind == CK_LIST && layout && cs && strcmp(layout, cs) == 0 && (t->elem->kind == CK_PRIM || t->elem->kind == CK_ENUM)) {
            // Elements C# lays out as the game does: copied as they are
            putf(o, "%s*(global::PurrNet.Cheetah.Unity.PurrList*)%s = %s.List<%s>(%s);%s", indent, at, w, cs, src, end);
            free(layout);
            free(cs);
            return true;
        }
        out element = {0};
        puts_(&element, "");
        const bool ok = layout && cs && put_data_element(&element, g, t->elem, depth);
        if (ok && t->kind == CK_LIST) {
            putf(o, "%s*(global::PurrNet.Cheetah.Unity.PurrList*)%s = %s.List<%s, %s>(%s, %s);%s", indent, at, w, cs, layout, src, element.s, end);
        } else if (ok && t->kind == CK_SET) {
            putf(o, "%s*(global::PurrNet.Cheetah.Unity.PurrMap*)%s = %s.Set<%s, %s>(%s, %s);%s", indent, at, w, cs, layout, src, element.s, end);
        } else if (ok) {
            putf(o, "%s*(global::PurrNet.Cheetah.Unity.PurrGrid*)%s = global::PurrNet.Cheetah.Unity.PurrGameWrite.Grid%d<%s, %s>(%s, %s, %s);%s", indent, at, t->dims,
                 cs, layout, w, src, element.s, end);
        }
        free(layout);
        free(cs);
        free(element.s);
        return ok;
    }
    case CK_MAP: {
        char *lk = layout_cs(g, t->elem), *lv = layout_cs(g, t->value), *ck = data_cs(g, t->elem), *cv = data_cs(g, t->value);
        out key = {0}, value = {0};
        puts_(&key, "");
        puts_(&value, "");
        const bool ok = lk && lv && ck && cv && put_data_element(&key, g, t->elem, depth) && put_data_element(&value, g, t->value, depth);
        if (ok) {
            putf(o, "%s*(global::PurrNet.Cheetah.Unity.PurrMap*)%s = %s.Map<%s, %s, %s, %s>(%s, %s, %s);%s", indent, at, w, ck, cv, lk, lv, src, key.s,
                 value.s, end);
        }
        free(lk);
        free(lv);
        free(ck);
        free(cv);
        free(key.s);
        free(value.s);
        return ok;
    }
    case CK_ARRAY: {
        char *layout = layout_cs(g, t->elem), *cs = data_cs(g, t->elem);
        out element = {0};
        puts_(&element, "");
        const bool ok = layout && cs && put_data_element(&element, g, t->elem, depth);
        if (ok) putf(o, "%s%s.Array<%s, %s>(%s, %s, %d, %s);%s", indent, w, cs, layout, src, at, t->length, element.s, end);
        free(layout);
        free(cs);
        free(element.s);
        return ok;
    }
    case CK_RESOURCE:
        if (!unity_object(t)) return false; // Purr's own handles are the game's to make
        if (offset >= 0) putf(o, "%s*(ulong*)%s = %s.Object(%uu, %s);%s", indent, at, w, (unsigned)offset, src, end);
        else putf(o, "%s*(ulong*)%s = %s.Object(%s);%s", indent, at, w, src, end);
        return true;
    case CK_OPTIONAL: {
        // Its value and a 1 where it has one; zeros where it hasn't (no text, empty containers). In braces of its own:
        // what an `if` declares (`is int s0`) is C#'s for the lines after it too, where the next T? field's is
        char *cs = data_cs(g, t->elem);
        char s[16];
        snprintf(s, sizeof s, "s%d", depth);
        out inner = {0};
        puts_(&inner, "");
        const bool ok = cs && t->size > t->elem->size && put_data_write(&inner, g, t->elem, s, at, w, " ", depth + 1, -1);
        if (ok) {
            putf(o, "%s{ if (%s is %s %s) {%s %s[%u] = 1; } else { for (var z%d = 0; z%d < %u; z%d++) %s[z%d] = 0; } }%s", indent, src, cs, s,
                 inner.s, at, t->elem->size, depth, depth, t->size, depth, at, depth, end);
        }
        free(cs);
        free(inner.s);
        return ok;
    }
    default: return false;
    }
}

// Whether a data struct's values `a` and `b` of `t` are the same, as a C# expression into `o`: false for a value no
// script changes (Purr's own structs and resources), which counts as the same.
static bool put_data_same(out *o, const game *g, const ctype *t, const char *a, const char *b, const int depth)
{
    char x[16], y[16];
    snprintf(x, sizeof x, "x%d", depth);
    snprintf(y, sizeof y, "y%d", depth);
    switch (t->kind) {
    case CK_PRIM: putf(o, "%s.Equals(%s)", a, b); return true;
    case CK_STRING: putf(o, "global::PurrNet.Cheetah.Unity.PurrSame.Text(%s, %s)", a, b); return true;
    case CK_ENTITY:
        putf(o, "%s == %s", a, b);
        return true;
    case CK_ENUM: putf(o, "%s == %s", a, b); return true;
    case CK_STRUCT:
        if (!data_compares(&g->types[t->ref])) return false;
        putf(o, "global::" AUTHORING ".PurrGameData.Same%d(%s, %s)", g->types[t->ref].data_index, a, b);
        return true;
    case CK_SET: putf(o, "global::PurrNet.Cheetah.Unity.PurrSame.Set(%s, %s)", a, b); return true;
    case CK_LIST:
    case CK_MAP:
    case CK_GRID:
    case CK_ARRAY:
    case CK_OPTIONAL: {
        const ctype *inner = t->kind == CK_MAP ? t->value : t->elem;
        // A T? of text or a container is C#'s reference, null for none: compared as its value is
        const bool reference = inner->kind == CK_STRING || inner->kind == CK_LIST || inner->kind == CK_SET || inner->kind == CK_MAP;
        if (t->kind == CK_OPTIONAL && reference) return put_data_same(o, g, inner, a, b, depth);
        out same = {0};
        puts_(&same, "");
        if (!put_data_same(&same, g, inner, x, y, depth + 1)) {
            free(same.s);
            same = (out){0};
            puts_(&same, "true");
        }
        if (t->kind == CK_OPTIONAL) putf(o, "global::PurrNet.Cheetah.Unity.PurrSame.Optional(%s, %s, (%s, %s) => %s)", a, b, x, y, same.s);
        else if (t->kind == CK_GRID) putf(o, "global::PurrNet.Cheetah.Unity.PurrGameWrite.SameGrid%d(%s, %s, (%s, %s) => %s)", t->dims, a, b, x, y, same.s);
        else putf(o, "global::PurrNet.Cheetah.Unity.PurrSame.%s(%s, %s, (%s, %s) => %s)", t->kind == CK_LIST ? "List" : t->kind == CK_MAP ? "Map" : "Array",
                  a, b, x, y, same.s);
        free(same.s);
        return true;
    }
    case CK_RESOURCE:
        if (!unity_object(t)) return false;
        putf(o, "global::PurrNet.Cheetah.Unity.PurrSame.Object(%s, %s)", a, b);
        return true;
    default: return false;
    }
}

// What a data struct field's [Default(...)] says, from the type's declared defaults, where the field has one PurrNet.Cheetah.Api's
// DefaultAttribute can say (numbers, bools, vectors and colors) and it isn't zero; NULL for none. malloc'd.
static char *data_default(const type *t, const field *f, const ctype *ct)
{
    if (!t->defaults || ct->kind != CK_PRIM || f->offset + f->size > t->size) return NULL;
    const uint8_t *d = t->defaults + f->offset;
    bool zero = true;
    for (uint32_t i = 0; i < f->size; i++) zero = zero && d[i] == 0;
    if (zero) return NULL;
    const char *p = prims[ct->prim].purr;
    out o = {0};
    if (strcmp(p, "bool") == 0) puts_(&o, "true");
    else if (strcmp(p, "int") == 0) putf(&o, "%d", (int)int_at(d, 0));
    else if (strcmp(p, "byte") == 0) putf(&o, "%d", (int)d[0]);
    else if (strcmp(p, "float") == 0) put_float(&o, float_at(d, 0));
    else if (strcmp(p, "float2") == 0 || strcmp(p, "float3") == 0 || strcmp(p, "float4") == 0 || strcmp(p, "quaternion") == 0
             || strcmp(p, "Color") == 0) {
        for (uint32_t i = 0; i < f->size / 4; i++) {
            if (i) puts_(&o, ", ");
            put_float(&o, float_at(d, i * 4));
        }
    }
    return o.s;
}

// The fields a data struct has of `t` (its local part's with [Local]) as csharp_data.h writes them, after `fields`'
// `*count`, each made with malloc
static void data_fields(game *g, const type *t, const type *part, const bool local, csharp_data_field **fields, int *count,
                        out *nested)
{
    const json *declared = declaration(g, t->bare, NULL);
    const bool documented = declared && where_ok(g, declared);
    for (int i = 0; i < part->field_count; i++) {
        const field *f = &part->fields[i];
        const ctype *ct = field_ctype(g, f);
        char *cs = data_cs(g, ct);
        const json *said = cs ? NULL : json_get(declared_field(g, t, f), "shape");
        // A function (`Func<SurfaceInput, mut Coverage, void>`): C#'s Func, or a delegate of the struct's where it has
        // a `mut` parameter (`CoverageFunction`). Not read from the match: a function is code the game library has.
        if (said && strcmp(str(said, "kind"), "function") == 0) {
            csharp_data_call call = outline_call(g, said);
            cs = csharp_data_func(&call);
            out name = {0};
            putf(&name, "%c%sFunction", f->name[0] >= 'a' && f->name[0] <= 'z' ? f->name[0] - 'a' + 'A' : f->name[0], f->name + 1);
            char *line = cs ? NULL : csharp_data_delegate(&call, name.s, "        ");
            csharp_data_call_free(&call);
            if (line) {
                puts_(nested, line);
                cs = name.s;
            } else {
                free(name.s);
            }
            free(line);
        }
        if (!cs) continue;
        *fields = realloc(*fields, sizeof **fields * (size_t)(*count + 1));
        if (!*fields) abort();
        (*fields)[(*count)++] = (csharp_data_field){
            .name = f->name,
            .cs = cs,
            .length = ct->kind == CK_ARRAY ? ct->length : 0,
            .doc = !local && documented ? json_str(json_get(declared_field(g, t, f), "doc")) : NULL,
            .initial = data_default(part, f, ct),
            .local = local,
        };
    }
}

// What reads each field the data struct of a type has of `part`, its match part or its local part, from that part's
// layout, into `reader`
static void put_data_reads(out *reader, game *g, const type *part)
{
    for (int i = 0; i < part->field_count; i++) {
        const field *f = &part->fields[i];
        const ctype *ct = field_ctype(g, f);
        char *cs = data_cs(g, ct);
        if (!cs) continue;
        out name = {0};
        const csharp_out c = {out_put, &name};
        puts_(&name, "");
        csharp_data_word(&c, f->name, strlen(f->name));
        // The layout's field, by its C# name there
        out expr = {0}, into = {0};
        putf(&expr, "v->%s", part->ids[i]);
        putf(&into, "into.%s", name.s);
        out conv = {0};
        puts_(&conv, "");
        if (put_data_conv(&conv, g, ct, expr.s, "packet", "runner", 0, into.s)) putf(reader, "            into.%s = %s;\n", name.s, conv.s);
        free(conv.s);
        free(expr.s);
        free(into.s);
        free(name.s);
        free(cs);
    }
}

// Whether the outline says type `t` is local as a whole (a local singleton of the game's)
static bool wholly_local(const game *g, const type *t)
{
    const json *declared = declared_type(&g->declared, t->bare);
    const json *local = declared ? json_get(declared, "local") : NULL;
    return local && local->kind == JSON_TRUE;
}

// Whether a data struct's type has what scripts write (Put: a struct's, which values hold, a local singleton's, or the
// input's, which PurrRunner.SetInput sets),
// and what tells its values apart (Same: a struct's)
static bool data_puts(const game *g, const type *t)
{
    return t->data && (strcmp(t->data, "struct") == 0 || strcmp(t->data, "input") == 0 || wholly_local(g, t) || t->placed);
}

static bool data_compares(const type *t)
{
    return t->data && strcmp(t->data, "struct") == 0;
}

// The lines writing each field the data struct of a type has of `part` (its match part or its local part) into that
// part's layout at `into`, into `writer`: a local part's own Unity objects handed over by their places
static void put_data_writes(out *writer, game *g, const type *part, const bool local)
{
    for (int i = 0; i < part->field_count; i++) {
        const field *f = &part->fields[i];
        const ctype *ct = field_ctype(g, f);
        char *cs = data_cs(g, ct);
        if (!cs) continue;
        out name = {0}, src = {0}, at = {0};
        const csharp_out c = {out_put, &name};
        puts_(&name, "");
        csharp_data_word(&c, f->name, strlen(f->name));
        putf(&src, "value.%s", name.s);
        putf(&at, "(into + %u)", f->offset);
        put_data_write(writer, g, ct, src.s, at.s, "writer", "            ", 0, local || wholly_local(g, part) || part->placed ? (int64_t)f->offset : -1);
        free(name.s);
        free(src.s);
        free(at.s);
        free(cs);
    }
}

// ...and the lines telling two values' fields of `part` apart: with `named`, the first that differs by its Purr name
static void put_data_sames(out *o, game *g, const type *part, const bool named)
{
    for (int i = 0; i < part->field_count; i++) {
        const field *f = &part->fields[i];
        const ctype *ct = field_ctype(g, f);
        char *cs = data_cs(g, ct);
        if (!cs) continue;
        out name = {0}, a = {0}, b = {0}, same = {0};
        const csharp_out c = {out_put, &name};
        puts_(&name, "");
        csharp_data_word(&c, f->name, strlen(f->name));
        putf(&a, "%s.%s", named ? "value" : "a", name.s);
        putf(&b, "%s.%s", named ? "now" : "b", name.s);
        puts_(&same, "");
        if (put_data_same(&same, g, ct, a.s, b.s, 0)) {
            if (named) {
                putf(o, "            if (!(%s)) return \"", same.s);
                put_escaped(o, f->name);
                puts_(o, "\";\n");
            } else {
                putf(o, "            if (!(%s)) return false;\n", same.s);
            }
        }
        free(name.s);
        free(a.s);
        free(b.s);
        free(same.s);
        free(cs);
    }
}

static char *write_data(game *g)
{
    out o = {0}, readers = {0};
    const csharp_out c = {out_put, &o};
    puts_(&o, header);
    const char *helpers = json_str(json_get(g->outline, "csharpHelpers"));
    if (helpers) puts_(&o, helpers);
    puts_(&readers, "namespace " AUTHORING "\n{\n    // What reads each data struct from the schema's bytes (PurrTypes.Data)\n"
                    "    static unsafe class PurrGameData\n    {\n");
    for (int i = 0; i < g->type_count; i++) {
        type *t = &g->types[i];
        if (!t->data) continue;
        csharp_data_field *fields = NULL;
        int count = 0;
        out nested = {0};
        data_fields(g, t, t, false, &fields, &count, &nested);
        if (t->local >= 0) data_fields(g, t, &g->types[t->local], true, &fields, &count, &nested);
        const json *summary = declaration(g, t->bare, NULL);
        const json *declared = declared_type(&g->declared, t->bare);
        const json *whole_local = declared ? json_get(declared, "local") : NULL;
        char *file = summary ? where_declared(g, str(summary, "file")) : NULL;
        const csharp_data_struct declared_data = {
            .name = t->bare,
            .kind = t->data,
            .local = whole_local && whole_local->kind == JSON_TRUE,
            .doc = summary ? json_str(json_get(summary, "doc")) : NULL,
            .file = file,
            .fields = fields,
            .field_count = count,
            .nested = nested.s,
        };
        csharp_data_put_struct(&c, &declared_data);
        free(nested.s);
        free(file);
        for (int k = 0; k < count; k++) {
            free((char *)fields[k].cs);
            free((char *)fields[k].initial);
        }
        free(fields);

        char *data = data_full(t), *layout = full_name(t);
        const int di = t->data_index;
        putf(&readers, "        internal static %s Read%d(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, %s had)\n"
                       "        {\n            var v = (%s*)bytes;\n            var into = had;\n", data, di, data, layout);
        put_data_reads(&readers, g, t);
        puts_(&readers, "            return into;\n        }\n\n");
        // ...and its local fields, from the local part's value: this machine's, beside the match's
        if (t->local >= 0) {
            char *local_layout = full_name(&g->types[t->local]);
            putf(&readers, "        internal static %s ReadLocal%d(byte* bytes, global::PurrNet.Cheetah.Unity.PurrPacket packet, global::PurrNet.Cheetah.Unity.PurrRunner runner, %s had)\n"
                           "        {\n            var v = (%s*)bytes;\n            var into = had;\n", data, di, data, local_layout);
            put_data_reads(&readers, g, &g->types[t->local]);
            puts_(&readers, "            return into;\n        }\n\n");
            free(local_layout);
        }
        // What scripts write of it (PurrEntity.Set, PurrRunner.Set): all of it, a struct's or a local singleton's, and a
        // match component's or singleton's local fields, with what tells match fields apart
        if (data_puts(g, t)) {
            putf(&readers, "        internal static void Put%d(in %s value, byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)\n        {\n",
                 di, data);
            put_data_writes(&readers, g, t, false);
            puts_(&readers, "        }\n\n");
        }
        if (data_compares(t)) {
            putf(&readers, "        internal static bool Same%d(in %s a, in %s b)\n        {\n", di, data, data);
            put_data_sames(&readers, g, t, false);
            puts_(&readers, "            return true;\n        }\n\n");
        }
        if (t->local >= 0) {
            putf(&readers, "        internal static void PutLocal%d(in %s value, byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)\n        {\n",
                 di, data);
            put_data_writes(&readers, g, &g->types[t->local], true);
            puts_(&readers, "        }\n\n");
            putf(&readers, "        internal static string Changed%d(in %s value, in %s now)\n        {\n", di, data, data);
            put_data_sames(&readers, g, t, true);
            puts_(&readers, "            return null;\n        }\n\n");
        }
        free(data);
        free(layout);
    }
    puts_(&readers, "    }\n}\n");
    puts_(&o, readers.s);
    free(readers.s);
    return o.s;
}
static char *write_types(game *g, const json *schema)
{
    out o = {0};
    const csharp_out c = {out_put, &o};
    puts_(&o, header);
    // Nothing of a game written as simulated classes names this assembly, and a player's build leaves out an assembly
    // nothing names before it looks for what runs as the player starts: Register below is that
    puts_(&o, "[assembly: global::UnityEngine.Scripting.AlwaysLinkAssembly]\n");
    // (The hash of the game's types, the schema's "typesHash", and not the game's own "hash": that one is another as
    // soon as an object of a scene has another set of components, and this file would be written, and compiled, again
    // for a change no line of it reads)
    puts_(&o, "namespace PurrNet.Cheetah.Game\n{\n    // What this game's C# was made from: a game of other types isn't read by it.\n"
              "    public static class PurrGameSchema\n    {\n");
    // (No const: that is in the assembly's public face, and every script that sees it would compile again for each new
    // field of state)
    puts_(&o, "        public static string Hash => \"");
    put_escaped(&o, str(schema, "typesHash"));
    puts_(&o, "\";\n        public const string Game = \"");
    put_escaped(&o, str(schema, "game"));
    puts_(&o, "\";\n");
    // Baked Unity scenes/prefabs (UnityEngine.Scenes.*, UnityEngine.SceneContents.*, UnityEngine.Prefabs.*) are
    // left out of PurrGame.cs so adding, renaming or editing a Unity scene or prefab never rewrites C# and triggers
    // a Unity domain reload (runtime reads the full list from schema.json via PurrBuilt).
    static const char *const lists[] = {"Scenes", "Prefabs"};
    for (int l = 0; l < 2; l++) {
        putf(&o, "        public static readonly string[] %s = { ", lists[l]);
        const json *items = json_get(schema, l ? "prefabs" : "scenes");
        int emitted = 0;
        for (int i = 0; items && items->kind == JSON_ARRAY && i < items->count; i++) {
            const char *name = json_str(items->items[i]);
            if (name && (strncmp(name, "UnityEngine.Scenes.", 19) == 0
                         || strncmp(name, "UnityEngine.SceneContents.", 26) == 0
                         || strncmp(name, "UnityEngine.Prefabs.", 20) == 0))
                continue;
            putf(&o, "%s\"", emitted++ ? ", " : "");
            put_escaped(&o, name);
            puts_(&o, "\"");
        }
        puts_(&o, " };\n");
    }
    puts_(&o, "    }\n\n    // The game's components, singletons and events as the package's classes, for the runner to read their values into\n"
              "    static unsafe class PurrGameTypes\n    {\n"
              "        [global::UnityEngine.RuntimeInitializeOnLoadMethod(global::UnityEngine.RuntimeInitializeLoadType.SubsystemRegistration)]\n"
              "        static void Register()\n        {\n");
    for (int i = 0; i < g->type_count; i++) {
        const type *t = &g->types[i];
        if (!t->base || strcmp(t->base, "PurrCommand") == 0 || t->identity) continue;
        puts_(&o, "            global::PurrNet.Cheetah.Unity.PurrTypes.Register(PurrGameSchema.Hash, \"");
        put_escaped(&o, t->bare);
        putf(&o, "\", typeof(global::" AUTHORING ".%s%s%s)", t->ns ? t->ns : "", t->ns ? "." : "", t->cs);
        // A singleton or an event is made by the runner, with no reflection; a component is Unity's to make
        if (!t->component) putf(&o, ", () => new global::" AUTHORING ".%s%s%s()", t->ns ? t->ns : "", t->ns ? "." : "", t->cs);
        puts_(&o, ");\n");
    }
    // ...and the data structs, which game C# and scripts share (PurrGameData.cs), with what reads each
    for (int i = 0; i < g->type_count; i++) {
        const type *t = &g->types[i];
        if (!t->data) continue;
        char *data = data_full(t);
        const int di = t->data_index;
        putf(&o, "            global::PurrNet.Cheetah.Unity.PurrTypes.Data<%s>(\"", data);
        put_escaped(&o, t->bare);
        putf(&o, "\", global::" AUTHORING ".PurrGameData.Read%d", di);
        if (t->local >= 0) putf(&o, ", global::" AUTHORING ".PurrGameData.ReadLocal%d", di);
        puts_(&o, ");\n");
        // ...and what writes it, where scripts write any of it: a local singleton whole, a component of local entities
        // whole, a type's local fields
        const bool whole = wholly_local(g, t) || t->placed || strcmp(t->data, "input") == 0;
        if (whole || t->local >= 0) {
            putf(&o, "            global::PurrNet.Cheetah.Unity.PurrTypes.DataWrites<%s>(", data);
            if (whole) putf(&o, "global::" AUTHORING ".PurrGameData.Put%d, ", di);
            else puts_(&o, "null, ");
            if (t->local >= 0) putf(&o, "global::" AUTHORING ".PurrGameData.PutLocal%d, global::" AUTHORING ".PurrGameData.Changed%d);\n", di, di);
            else puts_(&o, "null, null);\n");
        }
        free(data);
    }
    puts_(&o, "        }\n    }\n}\n");
    for (int i = 0; i < g->enum_count; i++) {
        const enumeration *e = &g->enums[i];
        const json *declared = declaration(g, e->name, "enum");
        const json *docs = declared && where_ok(g, declared) ? json_get(declared, "memberDocs") : NULL;
        const int count = enum_content(g, e) ? 1 : e->members && e->members->kind == JSON_ARRAY ? e->members->count : 0;
        const char **ids = calloc((size_t)count + 1, sizeof *ids), **member_docs = calloc((size_t)count + 1, sizeof *member_docs);
        int *values = calloc((size_t)count + 1, sizeof *values);
        if (!ids || !member_docs || !values) abort();
        for (int k = 0; k < count; k++) {
            values[k] = e->values && e->values->kind == JSON_ARRAY && k < e->values->count ? json_int(e->values->items[k], k) : k;
            ids[k] = k < e->names_count ? e->ids[k] : NULL;
            if (docs && docs->kind == JSON_ARRAY && k < docs->count) member_docs[k] = json_str(docs->items[k]);
        }
        char *file = declared ? where_declared(g, str(declared, "file")) : NULL;
        const csharp_data_enum data = {
            .name = e->name,
            .ns = e->ns,
            .cs = e->cs,
            .doc = declared ? json_str(json_get(declared, "doc")) : NULL,
            .file = file,
            .count = count,
            .ids = ids,
            .values = values,
            .docs = member_docs,
            .size = (int)e->size,
            .flags = enum_flags(g, e),
        };
        csharp_data_put_enum(&c, &data);
        free(file);
        free(ids);
        free(member_docs);
        free(values);
    }
    for (int i = 0; i < g->type_count; i++) {
        const type *t = &g->types[i];
        if (t->component || t->scripted || strcmp(t->kind, "placement") == 0) continue; // A placement is its component
        if (local_singleton(g, t)) continue; // A component of its own (Components/)
        if (t->scene && strncmp(t->bare, "UnityEngine.Scenes.", 19) == 0) continue; // Internal Unity scene marker
        // Which entity is whose child, which a game keeps once one of its entities can have a parent: a scene's first
        // child object is enough, and no C# reads it (the runner has each entity's parent from the packet)
        if (strncmp(t->name, "purr_hierarchy", 14) == 0 || strcmp(t->name, "purr_local_hierarchy") == 0) continue;
        open_namespace(&o, t->ns);
        if (t->base) write_class(&o, g, t, NULL);
        else if (t->live) write_struct(&o, g, t);
        else write_value(&o, g, t, "    ", false);
        puts_(&o, "}\n");
    }
    put_space_commands(&o, g);
    return o.s;
}

// ---------------------------------------------------------------------------
// The files

// A file to write, and whether it couldn't be. They're written together (write_files), on threads: a big project's
// first build makes a script and its .meta for each of a hundred components, and Windows takes milliseconds a file.
typedef struct code_file {
    char *path, *text;
    bool failed;
} code_file;

typedef struct code_files {
    code_file *items;
    int count, cap;
} code_files;

// Adds the file `path` with `text` in it, both of which are its own from here
static void put_file(code_files *files, char *path, char *text)
{
    if (files->count == files->cap) {
        files->cap = files->cap * 2 + 64;
        files->items = realloc(files->items, sizeof *files->items * (size_t)files->cap);
        if (!files->items) abort();
    }
    files->items[files->count++] = (code_file){path, text, false};
}

static void write_if_changed(void *context, const uint32_t i)
{
    code_file *file = &((code_files *)context)->items[i];
    const char *path = file->path, *text = file->text;
    const size_t size = strlen(text);
    size_t had = 0;
    char *old = sys_read_file(path, &had);
    const bool same = old && had == size && memcmp(old, text, size) == 0;
    free(old);
    if (same) return;
    char *dir = path_dir(path);
    sys_mkdirs(dir);
    free(dir);
    // Editors can be reading the old declarations while the compiler recovers from a
    // broken caller. Publish whole files and wait for a Windows reader to let go.
    out pending = {0};
    putf(&pending, "%s.%u~", path, (unsigned)sys_pid());
    if (!sys_write_file(pending.s, text, size) || !sys_replace(pending.s, path)) {
        sys_remove(pending.s);
        file->failed = true;
    }
    free(pending.s);
}

// Writes the files put so far that aren't as they are there already, and empties the list
static void write_files(code_files *files, bool *failed)
{
    build_threads_each((uint32_t)files->count, 8u, write_if_changed, files);
    for (int i = 0; i < files->count; i++) {
        code_file *file = &files->items[i];
        if (file->failed) say_cant_write(file->path);
        *failed |= file->failed;
        free(file->path);
        free(file->text);
    }
    free(files->items);
    *files = (code_files){0};
}

typedef struct kept {
    char **paths; // Under Components/, from it, with '/'
    int count;
    const char *dir;
    bool failed;
} kept;

static bool is_kept(const kept *k, const char *relative)
{
    for (int i = 0; i < k->count; i++) {
        if (strcmp(k->paths[i], relative) == 0) return true;
    }
    return false;
}

// Whether `folder` (relative, from Components/) holds a script that's kept: its .meta, which Unity wrote for the folder
// of a namespace's components (Components/Balls.meta), is kept with it
static bool holds_kept(const kept *k, const char *folder)
{
    const size_t n = strlen(folder);
    for (int i = 0; i < k->count; i++) {
        if (strncmp(k->paths[i], folder, n) == 0 && k->paths[i][n] == '/') return true;
    }
    return false;
}

typedef struct sweep {
    kept *k;
    const char *dir;      // The folder listed
    const char *relative; // ...from Components/, "" or ending in '/'
} sweep;

static void sweep_entry(void *user, const char *name, const bool is_dir)
{
    const sweep *s = user;
    if (name[0] == '.') return;
    char *path = path_join(s->dir, name);
    out relative = {0};
    putf(&relative, "%s%s%s", s->relative, name, is_dir ? "/" : "");
    if (is_dir) {
        const sweep inner = {s->k, path, relative.s};
        sys_list(path, sweep_entry, (void *)&inner);
    } else {
        const size_t n = strlen(relative.s);
        char *script = copy(relative.s);
        const bool meta = n > 5 && strcmp(script + n - 5, ".meta") == 0;
        if (meta) script[n - 5] = '\0';
        // A component the game no longer has, or a folder's meta whose folder has none
        if (!is_kept(s->k, script) && !(meta && holds_kept(s->k, script))) sys_remove(path);
        free(script);
    }
    free(relative.s);
    free(path);
}

static const type *component_named(const game *g, const char *name)
{
    for (int i = 0; name && i < g->type_count; i++) {
        if (g->types[i].component && strcmp(g->types[i].bare, name) == 0) return &g->types[i];
    }
    return NULL;
}

// Whether every component and field the packages' rules name is one the game has: a rule that names none, left from
// a package's earlier version, is an error, as it would be nothing silently. False after saying which.
static bool rules_name_the_game(const game *g, const unity_mappings *m)
{
    bool ok = true;
    for (int i = 0; i < m->component_count; i++) {
        const unity_component_rules *r = &m->components[i];
        const type *t = component_named(g, r->name);
        if (!t) {
            say_error_at(r->file, 0, 0,
                         "this has rules for %s, which isn't a component in the game's packages. Remove them or "
                         "fix the name", r->name);
            ok = false;
            continue;
        }
        if (r->part_body && !component_named(g, r->part_body)) {
            say_error_at(r->file, 0, 0,
                         "%s's \"part\" uses the body %s, which isn't a component in the game's packages", r->name,
                         r->part_body);
            ok = false;
        }
        for (int k = 0; k < r->point_count; k++) {
            for (int f = 0; f < t->field_count; f++) {
                const char *type = t->fields[f].type;
                if (strcmp(t->fields[f].name, r->points[k]) != 0 || strcmp(type, "float2") == 0 || strcmp(type, "float3") == 0
                    || strcmp(type, "List<float2>") == 0 || strcmp(type, "List<float3>") == 0) {
                    continue;
                }
                say_error_at(r->file, 0, 0,
                             "%s's \"points\" uses '%s', a %s. Use a float2 or float3, or a list of them", r->name,
                             r->points[k], type);
                ok = false;
            }
        }
        const char *named[256];
        const int count = unity_rules_fields(r, named, (int)(sizeof named / sizeof named[0]));
        for (int k = 0; k < count; k++) {
            bool has = false;
            for (int f = 0; f < t->field_count && !has; f++) has = strcmp(t->fields[f].name, named[k]) == 0;
            if (!has) {
                say_error_at(r->file, 0, 0, "%s's rules use '%s', which isn't one of its fields", r->name, named[k]);
                ok = false;
            }
        }
    }
    return ok;
}

// A component's script, from Components/: its namespaces as folders, then its C# name
static void script_of(out *relative, const type *t)
{
    if (t->ns) {
        const size_t at = relative->n;
        puts_(relative, t->ns);
        for (char *c = relative->s + at; *c; c++) {
            if (*c == '.') *c = '/';
        }
        puts_(relative, "/");
    }
    puts_(relative, t->cs[0] == '@' ? t->cs + 1 : t->cs);
    puts_(relative, ".cs");
}

// Whether purr writes a script of a type: a component or a local singleton, and not a simulated class, which is its own
static bool has_script(const game *g, const type *t) { return (t->component || local_singleton(g, t)) && !t->identity; }

// Whether two paths are one file's: Windows' and macOS' files go by their names whatever their case
static bool one_file(const char *a, const char *b)
{
#if defined(_WIN32) || defined(__APPLE__)
    while (*a && (*a == *b || ((*a ^ *b) == 32 && (*a | 32) >= 'a' && (*a | 32) <= 'z'))) a++, b++;
    return *a == *b;
#else
    return strcmp(a, b) == 0;
#endif
}

// Whether each component's script is a file of its own, and says the two that aren't: the C# names both classes, and
// one file holds one of them. The scripts are written side by side, so which it is would change too.
static bool scripts_apart(const game *g)
{
    char **paths = calloc((size_t)g->type_count + 1u, sizeof *paths);
    if (!paths) abort();
    bool ok = true;
    for (int i = 0; i < g->type_count; i++) {
        if (!has_script(g, &g->types[i])) continue;
        out relative = {0};
        script_of(&relative, &g->types[i]);
        paths[i] = relative.s;
        for (int k = 0; k < i; k++) {
            if (!paths[k] || !one_file(paths[k], paths[i])) continue;
            static const char said[] = "%s and %s differ only in case, so their Unity scripts are one file here. Rename one of them";
            const json *at = declared_type(&g->declared, g->types[i].bare);
            if (at) say_error_at(str(at, "file"), json_int(json_get(at, "line"), 0), json_int(json_get(at, "column"), 0), said, g->types[k].bare, g->types[i].bare);
            else say_error(said, g->types[k].bare, g->types[i].bare);
            ok = false;
        }
    }
    for (int i = 0; i < g->type_count; i++) free(paths[i]);
    free(paths);
    return ok;
}

typedef enum code_wanted { CODE_ALL, CODE_ADDED, CODE_COMPONENTS } code_wanted; // unity_code_write, _add and _components

static bool write_code(const char *dir, const char *schema_text, const char *outline_text, const unity_package *packages,
                       const int package_count, const char *of, const code_wanted wanted)
{
    // What the packages say of their components, read before the schema: JSON's trees go together
    unity_mappings mappings;
    if (!unity_mappings_read(packages, package_count, &mappings)) {
        unity_mappings_free(&mappings);
        return false;
    }
    json *schema = json_parse(schema_text, strlen(schema_text));
    if (!schema) {
        say_error("the game's schema isn't valid JSON; rebuild the game");
        unity_mappings_free(&mappings);
        return false;
    }
    json *outline = outline_text ? json_parse(outline_text, strlen(outline_text)) : NULL;
    game g = {0};
    g.outline = outline;
    g.declared = declared_names_of(outline);
    char *above = path_dir(dir);
    char *project = above ? path_dir(above) : NULL;
    g.project = project;
    g.packages = packages;
    g.package_count = package_count;
    g.mappings = &mappings;
    if (!read_game(schema, &g)) {
        free(above);
        free(project);
        json_release();
        unity_mappings_free(&mappings);
        say_error("the game's schema has no types; rebuild the game");
        return false;
    }
    bool failed = !rules_name_the_game(&g, &mappings);
    code_files files = {0};
    char *components = path_join(dir, "Components");
    kept k = {NULL, 0, components, false};
    if (wanted != CODE_COMPONENTS && !scripts_apart(&g)) {
        failed = true;
        goto done;
    }
    out map = {0};
    puts_(&map, "{\"hash\": ");
    jbuf hash = {0};
    jb_string(&hash, str(schema, "typesHash")); // As PurrGame.cs's: of the types these components are
    putn(&map, hash.data, hash.len);
    jb_free(&hash);
    if (of) putf(&map, ", \"declared\": \"%s\"", of);
    puts_(&map, ", \"components\": [");
    int mapped = 0;
    for (int i = 0; i < g.type_count; i++) {
        const type *t = &g.types[i];
        // A component the game's C# declares is the project's own struct: authored in a PurrEntity's list, read by
        // PurrEntity.Get<T>, with no class of purr's beside it. A local singleton's component is a script of its own,
        // which components.json leaves out: no entity has it
        const bool singleton = local_singleton(&g, t);
        if (!has_script(&g, t)) continue;
        out relative = {0};
        script_of(&relative, t);
        k.paths = realloc(k.paths, sizeof *k.paths * (size_t)(k.count + 1));
        if (!k.paths) abort();
        k.paths[k.count++] = copy(relative.s);
        if (!singleton) puts_(&map, mapped++ ? ",\n  " : "\n  ");
        char *code = singleton ? write_singleton_component(&g, t) : write_component(&g, t, &map);
        if (wanted == CODE_COMPONENTS) {
            free(code);
            free(relative.s);
            continue;
        }
        char *path = path_join(components, relative.s);
        out meta = {0};
        char guid[33];
        unity_code_guid(t->bare, guid);
        putf(&meta, "fileFormatVersion: 2\nguid: %s\n", guid);
        out meta_path = {0};
        putf(&meta_path, "%s.meta", path);
        put_file(&files, path, code);
        put_file(&files, meta_path.s, meta.s);
        free(relative.s);
    }
    if (wanted == CODE_COMPONENTS) {
        puts_(&map, mapped ? "\n], " : "], ");
        put_shapes(&map, &g);
        puts_(&map, ", \"enums\": [");
        for (int i = 0; i < g.enum_count; i++) {
            const enumeration *e = &g.enums[i];
            puts_(&map, i ? ",\n  " : "\n  ");
            jbuf j = {0};
            jb_string(&j, e->name);
            puts_(&map, "{\"name\": ");
            putn(&map, j.data, j.len);
            jb_free(&j);
            jbuf members = {0}, values = {0};
            if (e->members) jb_json(&members, e->members);
            else jb_put(&members, "[]");
            if (e->values) jb_json(&values, e->values);
            else jb_put(&values, "[]");
            // "flags": a `flags enum`, whose value in a file may be several members' together (compiler/cli/unity_assets.c)
            putf(&map, "%s, \"members\": %.*s, \"values\": %.*s}", enum_flags(&g, e) ? ", \"flags\": true" : "", (int)members.len, members.data,
                 (int)values.len, values.data);
            jb_free(&members);
            jb_free(&values);
        }
        puts_(&map, g.enum_count ? "\n]}\n" : "]}\n");
        put_file(&files, path_join(dir, "components.json"), copy(map.s));
    }
    free(map.s);
    write_files(&files, &failed);
    if (wanted == CODE_COMPONENTS) goto done;
    // Adding alone (a build of the declarations, which leaves out what only code gives entities, Owner among them):
    // a type whose component script stays is that class still, so PurrGame.cs writes no struct of its name beside it
    for (int i = 0; wanted == CODE_ADDED && i < g.type_count; i++) {
        type *t = &g.types[i];
        if (t->component || t->base) continue;
        out relative = {0};
        script_of(&relative, t);
        char *path = path_join(components, relative.s);
        t->scripted = sys_exists(path);
        free(path);
        free(relative.s);
    }
    char *types = write_types(&g, schema);
    put_file(&files, path_join(dir, "PurrGame.cs"), types);
    char guid[33];
    unity_code_guid("PurrNet.Cheetah.Game types", guid);
    out meta = {0};
    putf(&meta, "fileFormatVersion: 2\nguid: %s\n", guid);
    put_file(&files, path_join(dir, "PurrGame.cs.meta"), meta.s);
    // The data structs game C# and scripts share, with what reads them
    put_file(&files, path_join(dir, "PurrGameData.cs"), write_data(&g));
    char data_guid[33];
    unity_code_guid("PurrNet.Cheetah.Game data", data_guid);
    out data_meta = {0};
    putf(&data_meta, "fileFormatVersion: 2\nguid: %s\n", data_guid);
    put_file(&files, path_join(dir, "PurrGameData.cs.meta"), data_meta.s);
    write_files(&files, &failed);
    // Scripts of components the game no longer has go, so Unity says Missing where they were
    const sweep s = {&k, components, ""};
    if (wanted == CODE_ALL) sys_list(components, sweep_entry, (void *)&s);
done:
    for (int i = 0; i < k.count; i++) free(k.paths[i]);
    free(k.paths);
    free(components);
    free_trees(&g);
    free_game(&g);
    free(above);
    free(project);
    json_release();
    unity_mappings_free(&mappings);
    return !failed;
}

bool unity_code_write(const char *dir, const char *schema, const char *outline, const unity_package *packages,
                      const int package_count)
{
    return write_code(dir, schema, outline, packages, package_count, NULL, CODE_ALL);
}

bool unity_code_add(const char *dir, const char *schema, const char *outline, const unity_package *packages,
                    const int package_count)
{
    return write_code(dir, schema, outline, packages, package_count, NULL, CODE_ADDED);
}

bool unity_code_components(const char *dir, const char *schema, const char *outline, const unity_package *packages,
                           const int package_count, const char *of)
{
    return write_code(dir, schema, outline, packages, package_count, of, CODE_COMPONENTS);
}

unity_components unity_code_read_components(const char *path)
{
    unity_components c = {0};
    size_t size = 0;
    char *text = sys_read_file(path, &size);
    const json *map = text ? json_parse(text, size) : NULL;
    const json *list = json_get(map, "components");
    snprintf(c.of, sizeof c.of, "%s", str(map, "declared"));
    for (int i = 0; list && list->kind == JSON_ARRAY && i < list->count; i++) {
        const char *guid = str(list->items[i], "guid");
        if (strlen(guid) != 32) continue;
        c.guids = realloc(c.guids, sizeof *c.guids * (size_t)(c.count + 1));
        if (!c.guids) abort();
        memcpy(c.guids[c.count++], guid, 33);
    }
    if (map) json_release();
    free(text);
    return c;
}

// ---------------------------------------------------------------------------
// Whether the C# there has what a build of the declarations declares (unity_code_covers)

// What of a schema's or an outline's object isn't in the C#: places in the schema's own lists, which another schema
// numbers otherwise, places in a file, and what a command's code reads and writes
static bool beside_the_csharp(const char *key)
{
    static const char *const keys[] = {"ref", "local", "of", "line", "column", "access"};
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        if (strcmp(key, keys[i]) == 0) return true;
    }
    return false;
}

// Two values the same, but for those
static bool same_json(const json *a, const json *b)
{
    if (!a || !b) return a == b;
    if (a->kind != b->kind) return false;
    if (a->kind == JSON_STRING) return a->string_len == b->string_len && memcmp(a->string, b->string, a->string_len) == 0;
    if (a->kind == JSON_NUMBER) return a->number == b->number;
    if (a->kind == JSON_OBJECT) {
        int left = 0; // The keys of `b` that count, less those `a` has too
        for (int i = 0; i < b->count; i++) left += !beside_the_csharp(b->keys[i]);
        for (int i = 0; i < a->count; i++) {
            if (beside_the_csharp(a->keys[i])) continue;
            if (!same_json(a->items[i], json_get(b, a->keys[i]))) return false;
            left--;
        }
        return left == 0;
    }
    if (a->count != b->count) return false;
    for (int i = 0; i < a->count; i++) {
        if (!same_json(a->items[i], b->items[i])) return false;
    }
    return true;
}

// The one of `list` called `name`, of the kind `kind` where that's asked (a component's local fields are a type of the
// component's own name)
static const json *named_in(const json *list, const char *name, const char *kind)
{
    for (int i = 0; list && list->kind == JSON_ARRAY && i < list->count; i++) {
        const json *x = list->items[i];
        if (strcmp(str(x, "name"), name) == 0 && (!kind || strcmp(str(x, "kind"), kind) == 0)) return x;
    }
    return NULL;
}

static bool covers(const json *was, const json *outline_was, const json *now, const json *outline,
                   const declared_names *declares, const declared_names *declared_then)
{
    if (!was || !outline_was || !now || !outline || strcmp(str(was, "game"), str(now, "game")) != 0) return false;
    // Functions and commands C# calls
    if (!same_json(json_get(outline, "csharpHelpers"), json_get(outline_was, "csharpHelpers"))) return false;
    if (!same_json(json_get(outline, "csharpCommands"), json_get(outline_was, "csharpCommands"))) return false;
    const json *types = json_get(now, "types"), *types_had = json_get(was, "types");
    const json *classes = json_get(now, "identities"), *classes_had = json_get(was, "identities");
    for (int i = 0; types && types->kind == JSON_ARRAY && i < types->count; i++) {
        const json *t = types->items[i];
        const char *name = str(t, "name"), *kind = str(t, "kind");
        const json *had = named_in(types_had, name, kind);
        if (!had) return false;
        const json *declared = declared_type(declares, name);
        if (!declared) continue; // Purr's own
        const json *class = named_in(classes, name, NULL), *class_had = named_in(classes_had, name, NULL);
        if (!class != !class_had) return false;
        if ((json_int(json_get(t, "local"), -1) >= 0) != (json_int(json_get(had, "local"), -1) >= 0)) return false;
        const bool state = class && strcmp(kind, "component") == 0; // The class finds it by the schema of the game it runs
        if (!state && !(same_json(t, had) && same_json(declared, declared_type(declared_then, name)))) return false;
    }
    const json *enums = json_get(now, "enums"), *enums_had = json_get(was, "enums");
    for (int i = 0; enums && enums->kind == JSON_ARRAY && i < enums->count; i++) {
        if (!same_json(enums->items[i], named_in(enums_had, str(enums->items[i], "name"), NULL))) return false;
    }
    // The names PurrGame.cs lists (all but those of Unity's own scenes and prefabs, which it leaves out)
    static const char *const lists[] = {"scenes", "prefabs"};
    for (int l = 0; l < 2; l++) {
        const json *names = json_get(now, lists[l]), *had = json_get(was, lists[l]);
        for (int i = 0; names && names->kind == JSON_ARRAY && i < names->count; i++) {
            const char *name = json_str(names->items[i]);
            bool found = !name || strncmp(name, "UnityEngine.", 12) == 0;
            for (int k = 0; !found && had && had->kind == JSON_ARRAY && k < had->count; k++) {
                const char *x = json_str(had->items[k]);
                found = x && strcmp(x, name) == 0;
            }
            if (!found) return false;
        }
    }
    return true;
}

bool unity_code_covers(const char *was, const char *outline_was, const char *schema, const char *outline)
{
    const char *const texts[] = {was, outline_was, schema, outline};
    const json *read[4];
    for (int i = 0; i < 4; i++) read[i] = texts[i] ? json_parse(texts[i], strlen(texts[i])) : NULL;
    declared_names was_named = declared_names_of(read[1]), named = declared_names_of(read[3]);
    const bool all = covers(read[0], read[1], read[2], read[3], &named, &was_named);
    declared_names_free(&named);
    declared_names_free(&was_named);
    json_release();
    return all;
}

// ---------------------------------------------------------------------------
// The record of renamed and removed names (unity_code_record)

typedef struct entry {
    char *was, *now, *file; // now NULL: removed; file: where `now` is declared, as the project opens it, or NULL
    int line;
} entry;

typedef struct entries {
    entry *items;
    int count, capacity;
} entries;

static char *copy_or_null(const char *s)
{
    return s ? copy(s) : NULL;
}

static void entry_add(entries *e, const char *was, const char *now, const char *file, const int line)
{
    if (e->count == e->capacity) {
        e->capacity = e->capacity ? e->capacity * 2 : 16;
        e->items = realloc(e->items, sizeof *e->items * (size_t)e->capacity);
        if (!e->items) abort();
    }
    e->items[e->count++] = (entry){copy(was), copy_or_null(now), copy_or_null(file), line};
}

static void entry_free(entry *e)
{
    free(e->was);
    free(e->now);
    free(e->file);
}

// Where a declaration's file is, as the project opens it: from the project's folder, else as purr named it
static char *open_path(const game *g, const char *file)
{
    if (!file || !*file) return NULL;
    out o = {0};
    const bool absolute = file[0] == '/' || file[0] == '\\' || (file[0] && file[1] == ':');
    const char *in = absolute && g->project ? under(file, g->project) : NULL;
    if (in) puts_(&o, in);
    else if (absolute || starts(file, "Assets/") || starts(file, "Library/")) puts_(&o, file);
    else putf(&o, "Assets/%s", file);
    for (char *c = o.s; *c; c++) {
        if (*c == '\\') *c = '/';
    }
    return o.s;
}

// A field of a declaration as print_outline says it, by its Purr name
static const json *outline_field(const json *declared, const char *name)
{
    const json *fields = json_get(declared, "fields");
    for (int k = 0; fields && fields->kind == JSON_ARRAY && k < fields->count; k++) {
        if (strcmp(str(fields->items[k], "name"), name) == 0) return fields->items[k];
    }
    return NULL;
}

// Whether a type's C# name is one of the record's: the game's own types, not purr's
static bool recorded(const unity_cs_type *t)
{
    return !t->scene && strcmp(t->kind, "local") != 0 && strcmp(t->kind, "placement") != 0 && strncmp(t->name, "purr_", 5) != 0
        && strncmp(t->name, "UnityEngine.", 12) != 0;
}

static bool same_fields(const unity_cs_type *a, const unity_cs_type *b)
{
    if (a->field_count != b->field_count) return false;
    for (int k = 0; k < a->field_count; k++) {
        if (strcmp(a->fields[k], b->fields[k]) != 0) return false;
    }
    return true;
}

static const char *field_type(const json *schema, const int type, const int field)
{
    const json *t = json_get(schema, "types");
    const json *fields = t && type < t->count ? json_get(t->items[type], "fields") : NULL;
    return fields && field < fields->count ? str(fields->items[field], "type") : "";
}

static const char *member_name(const char *id)
{
    return id[0] == '@' ? id + 1 : id;
}

typedef struct differ {
    const game *g;
    const json *was_schema, *schema;
    const unity_cs_names *was, *now;
    entries found;
    bool removals;
} differ;

static void found_one(differ *d, const char *was, const char *now, const char *file, const int line)
{
    if (now && strcmp(was, now) == 0) return;
    if (!now && !d->removals) return;
    entry_add(&d->found, was, now, file, line);
}

// What became of a type's fields (`a_ids`, its own or its class's local ones), from the old type `a` (the schema's
// type `fa`) to the new `b` (`fb`): kept by name, renamed in place with its type, or the one left of its type; else
// removed
static void diff_fields(differ *d, const char *was_owner, const char *now_owner, const unity_cs_type *a, char *const *a_ids,
                        const int fa, const unity_cs_type *b, char *const *b_ids, const int fb, const json *declared)
{
    if (!a || !a_ids) return;
    const bool have = b && b_ids;
    bool *taken = calloc((size_t)(have ? b->field_count : 0) + 1, sizeof *taken);
    int *pair = malloc(sizeof *pair * ((size_t)a->field_count + 1));
    if (!taken || !pair) abort();
    for (int k = 0; k < a->field_count; k++) {
        pair[k] = -1;
        for (int m = 0; have && m < b->field_count && pair[k] < 0; m++) {
            if (!taken[m] && strcmp(a->fields[k], b->fields[m]) == 0) pair[k] = m;
        }
        if (pair[k] >= 0) taken[pair[k]] = true;
    }
    for (int k = 0; have && k < a->field_count; k++) {
        if (pair[k] >= 0 || k >= b->field_count || taken[k]) continue;
        if (strcmp(field_type(d->was_schema, fa, k), field_type(d->schema, fb, k)) == 0) {
            pair[k] = k; // In its place, of its type
            taken[k] = true;
        }
    }
    for (int k = 0; have && k < a->field_count; k++) {
        if (pair[k] >= 0) continue;
        const char *of = field_type(d->was_schema, fa, k);
        int alone = -1, gone = 0, come = 0;
        for (int x = 0; x < a->field_count; x++) gone += pair[x] < 0 && strcmp(field_type(d->was_schema, fa, x), of) == 0;
        for (int m = 0; m < b->field_count; m++) {
            if (taken[m] || strcmp(field_type(d->schema, fb, m), of) != 0) continue;
            come++;
            alone = m;
        }
        if (gone == 1 && come == 1) {
            pair[k] = alone;
            taken[alone] = true;
        }
    }
    for (int k = 0; k < a->field_count; k++) {
        out was = {0}, now = {0};
        putf(&was, "%s.%s", was_owner, member_name(a_ids[k]));
        if (pair[k] >= 0) {
            putf(&now, "%s.%s", now_owner, member_name(b_ids[pair[k]]));
            const json *line = json_get(outline_field(declared, b->fields[pair[k]]), "line");
            char *file = open_path(d->g, str(declared, "file"));
            found_one(d, was.s, now.s, file, line && line->kind == JSON_NUMBER ? (int)line->number : json_int(json_get(declared, "line"), 0));
            free(file);
        } else {
            found_one(d, was.s, NULL, NULL, 0);
        }
        free(was.s);
        free(now.s);
    }
    free(taken);
    free(pair);
}

static void diff_types(differ *d)
{
    const unity_cs_names *a = d->was, *b = d->now;
    int *pair = malloc(sizeof *pair * ((size_t)a->type_count + 1));
    bool *taken = calloc((size_t)b->type_count + 1, sizeof *taken);
    if (!pair || !taken) abort();
    for (int i = 0; i < a->type_count; i++) {
        pair[i] = -1;
        for (int j = 0; j < b->type_count && pair[i] < 0; j++) {
            if (strcmp(a->types[i].name, b->types[j].name) == 0) pair[i] = j;
        }
        if (pair[i] >= 0) taken[pair[i]] = true;
    }
    // Renamed: the one gone and the one come of its kind with its fields; else the only ones of their kind
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < a->type_count; i++) {
            if (pair[i] >= 0 || !recorded(&a->types[i])) continue;
            int alone = -1, come = 0, gone = 0;
            for (int j = 0; j < b->type_count; j++) {
                if (taken[j] || !recorded(&b->types[j]) || strcmp(b->types[j].kind, a->types[i].kind) != 0) continue;
                if (pass == 0 && !same_fields(&a->types[i], &b->types[j])) continue;
                come++;
                alone = j;
            }
            for (int x = 0; x < a->type_count; x++) {
                gone += pair[x] < 0 && recorded(&a->types[x]) && strcmp(a->types[x].kind, a->types[i].kind) == 0
                     && (pass == 1 || (alone >= 0 && same_fields(&a->types[x], &b->types[alone])));
            }
            if (come == 1 && gone == 1) {
                pair[i] = alone;
                taken[alone] = true;
            }
        }
    }
    for (int i = 0; i < a->type_count; i++) {
        const unity_cs_type *t = &a->types[i];
        if (!recorded(t)) continue;
        char *was = unity_cs_full(t->ns, t->cs);
        if (pair[i] < 0) {
            found_one(d, was, NULL, NULL, 0);
            free(was);
            continue;
        }
        const unity_cs_type *u = &b->types[pair[i]];
        char *now = unity_cs_full(u->ns, u->cs);
        const json *declared = declaration(d->g, u->bare, NULL);
        char *file = open_path(d->g, str(declared, "file"));
        found_one(d, was, now, file, json_int(json_get(declared, "line"), 0));
        free(file);
        diff_fields(d, was, now, t, t->ids, i, u, u->ids, pair[i], declared);
        // Its class's local fields, its local part's
        if (t->local >= 0 && u->local >= 0) {
            diff_fields(d, was, now, &a->types[t->local], t->local_ids, t->local, &b->types[u->local], u->local_ids, u->local, declared);
        }
        free(was);
        free(now);
    }
    free(pair);
    free(taken);
}

static int enum_named(const unity_cs_names *n, const char *name)
{
    for (int k = 0; k < n->enum_count; k++) {
        if (strcmp(n->enums[k].name, name) == 0) return k;
    }
    return -1;
}

static void diff_enums(differ *d)
{
    const unity_cs_names *a = d->was, *b = d->now;
    for (int i = 0; i < a->enum_count; i++) {
        const unity_cs_enum *e = &a->enums[i];
        int j = enum_named(b, e->name);
        if (j < 0) {
            // Renamed: the one enum gone and the one come
            int gone = 0, come = 0, alone = -1;
            for (int k = 0; k < a->enum_count; k++) gone += enum_named(b, a->enums[k].name) < 0;
            for (int m = 0; m < b->enum_count; m++) {
                if (enum_named(a, b->enums[m].name) >= 0) continue;
                come++;
                alone = m;
            }
            if (gone == 1 && come == 1) j = alone;
        }
        char *was = unity_cs_full(e->ns, e->cs);
        if (j < 0) {
            found_one(d, was, NULL, NULL, 0);
            free(was);
            continue;
        }
        const unity_cs_enum *f = &b->enums[j];
        char *now = unity_cs_full(f->ns, f->cs);
        const json *declared = declaration(d->g, f->name, "enum");
        char *file = open_path(d->g, str(declared, "file"));
        const int line = json_int(json_get(declared, "line"), 0);
        found_one(d, was, now, file, line);
        // Its members: by name, else in their place where the name there is new
        for (int k = 0; k < e->member_count; k++) {
            if (!e->ids[k]) continue;
            int m = -1;
            for (int x = 0; x < f->member_count && m < 0; x++) {
                if (f->ids[x] && e->members[k] && f->members[x] && strcmp(e->members[k], f->members[x]) == 0) m = x;
            }
            if (m < 0 && k < f->member_count && f->ids[k]) {
                bool named = false;
                for (int x = 0; x < e->member_count; x++) named = named || (e->members[x] && f->members[k] && strcmp(e->members[x], f->members[k]) == 0);
                if (!named) m = k;
            }
            out a_name = {0}, b_name = {0};
            putf(&a_name, "%s.%s", was, member_name(e->ids[k]));
            if (m >= 0) {
                putf(&b_name, "%s.%s", now, member_name(f->ids[m]));
                found_one(d, a_name.s, b_name.s, file, line);
            } else {
                found_one(d, a_name.s, NULL, NULL, 0);
            }
            free(a_name.s);
            free(b_name.s);
        }
        free(file);
        free(was);
        free(now);
    }
}

// Whether a C# name (after PurrNet.Cheetah.Game.) is one of the game's types', a field's or a member's
static bool has_name(const unity_cs_names *n, const char *name)
{
    bool found = false;
    for (int i = 0; i < n->type_count && !found; i++) {
        const unity_cs_type *t = &n->types[i];
        char *full = unity_cs_full(t->ns, t->cs);
        const size_t len = strlen(full);
        if (strcmp(full, name) == 0) {
            found = true;
        } else if (strncmp(full, name, len) == 0 && name[len] == '.') {
            const char *member = name + len + 1;
            for (int k = 0; k < t->field_count && !found; k++) found = strcmp(member_name(t->ids[k]), member) == 0;
            const int locals = t->local_ids ? n->types[t->local].field_count : 0;
            for (int k = 0; k < locals && !found; k++) found = strcmp(member_name(t->local_ids[k]), member) == 0;
        }
        free(full);
    }
    for (int i = 0; i < n->enum_count && !found; i++) {
        const unity_cs_enum *e = &n->enums[i];
        char *full = unity_cs_full(e->ns, e->cs);
        const size_t len = strlen(full);
        if (strcmp(full, name) == 0) {
            found = true;
        } else if (strncmp(full, name, len) == 0 && name[len] == '.') {
            for (int k = 0; k < e->member_count && !found; k++) found = e->ids[k] && strcmp(member_name(e->ids[k]), name + len + 1) == 0;
        }
        free(full);
    }
    return found;
}

bool unity_code_record(const char *record, const char *was, const char *schema, const char *outline, const char *dir,
                       const unity_package *packages, const int package_count, const bool removals)
{
    const json *a = was ? json_parse(was, strlen(was)) : NULL;
    const json *b = schema ? json_parse(schema, strlen(schema)) : NULL;
    const json *o = outline ? json_parse(outline, strlen(outline)) : NULL;
    unity_cs_names was_names = {0}, names = {0};
    if (!b || !unity_cs_read(b, &names)) {
        json_release();
        return true; // Nothing to say of
    }
    char *above = path_dir(dir);
    char *project = above ? path_dir(above) : NULL;
    game g = {0};
    g.outline = o;
    g.declared = declared_names_of(o);
    g.project = project;
    g.packages = packages;
    g.package_count = package_count;
    differ d = {&g, a, b, NULL, &names, {0}, removals};
    if (a && unity_cs_read(a, &was_names)) {
        d.was = &was_names;
        diff_types(&d);
        diff_enums(&d);
    }
    // The record so far, then what this build found
    entries all = {0};
    size_t size = 0;
    char *old = sys_read_file(record, &size);
    const json *kept = old ? json_get(json_parse(old, size), "renamed") : NULL;
    for (int i = 0; kept && kept->kind == JSON_ARRAY && i < kept->count; i++) {
        const json *e = kept->items[i];
        if (!json_str(json_get(e, "was"))) continue;
        entry_add(&all, str(e, "was"), json_str(json_get(e, "now")), json_str(json_get(e, "file")), json_int(json_get(e, "line"), 0));
    }
    for (int i = 0; i < d.found.count; i++) {
        const entry *f = &d.found.items[i];
        for (int k = 0; k < all.count; k++) {
            entry *x = &all.items[k];
            if (x->now && strcmp(x->now, f->was) == 0) { // A rename of a renamed name: this one's new name is its
                free(x->now);
                free(x->file);
                x->now = copy_or_null(f->now);
                x->file = copy_or_null(f->file);
                x->line = f->line;
            }
        }
        for (int k = 0; k < all.count; k++) {
            if (strcmp(all.items[k].was, f->was) != 0) continue;
            entry_free(&all.items[k]);
            memmove(&all.items[k], &all.items[k + 1], sizeof *all.items * (size_t)(all.count - k - 1));
            all.count--;
            k--;
        }
        entry_add(&all, f->was, f->now, f->file, f->line);
    }
    // Names the C# has again, and renames back to what they were, are nothing to explain; the newest 100 kept
    int kept_count = 0;
    for (int i = 0; i < all.count; i++) {
        entry *x = &all.items[i];
        const bool drop = has_name(&names, x->was) || (x->now && strcmp(x->was, x->now) == 0) || all.count - i > 100;
        if (drop) entry_free(x);
        else all.items[kept_count++] = *x;
    }
    all.count = kept_count;
    out text = {0};
    puts_(&text, "{\"renamed\": [");
    for (int i = 0; i < all.count; i++) {
        const entry *x = &all.items[i];
        puts_(&text, i ? ",\n  {\"was\": " : "\n  {\"was\": ");
        put_json_text(&text, x->was);
        if (x->now) {
            puts_(&text, ", \"now\": ");
            put_json_text(&text, x->now);
            if (x->file) {
                puts_(&text, ", \"file\": ");
                put_json_text(&text, x->file);
                putf(&text, ", \"line\": %d", x->line);
            }
        } else {
            puts_(&text, ", \"removed\": true");
        }
        puts_(&text, "}");
    }
    puts_(&text, all.count ? "\n]}\n" : "]}\n");
    bool ok = true;
    if (!old || size != text.n || memcmp(old, text.s, size) != 0) {
        ok = sys_write_file(record, text.s, text.n);
        if (!ok) say_cant_write(record);
    }
    for (int i = 0; i < all.count; i++) entry_free(&all.items[i]);
    free(all.items);
    for (int i = 0; i < d.found.count; i++) entry_free(&d.found.items[i]);
    free(d.found.items);
    free(text.s);
    free(old);
    free(above);
    free(project);
    unity_cs_free(&was_names);
    unity_cs_free(&names);
    declared_names_free(&g.declared);
    json_release();
    return ok;
}
