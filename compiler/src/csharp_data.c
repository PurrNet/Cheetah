// The C# of a game's Purr types for game C# and scripts (csharp_data.h).

#include "csharp_data.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void csharp_put(const csharp_out *o, const char *s)
{
    o->put(o->user, s, strlen(s));
}

static void putf(const csharp_out *o, const char *format, ...) __attribute__((format(printf, 2, 3)));

static void putf(const csharp_out *o, const char *format, ...)
{
    char line[512];
    va_list args;
    va_start(args, format);
    const int n = vsnprintf(line, sizeof line, format, args);
    va_end(args);
    if (n < 0) return;
    if ((size_t)n < sizeof line) {
        o->put(o->user, line, (size_t)n);
        return;
    }
    char *long_line = malloc((size_t)n + 1);
    if (!long_line) abort();
    va_start(args, format);
    vsnprintf(long_line, (size_t)n + 1, format, args);
    va_end(args);
    o->put(o->user, long_line, (size_t)n);
    free(long_line);
}

// Text into a malloc'd string, for the type's C#
typedef struct text {
    char *s;
    size_t n, capacity;
} text;

static void text_put(void *user, const char *s, const size_t n)
{
    text *t = user;
    if (t->n + n + 1 > t->capacity) {
        t->capacity = (t->n + n + 1) * 2;
        t->s = realloc(t->s, t->capacity);
        if (!t->s) abort();
    }
    memcpy(t->s + t->n, s, n);
    t->n += n;
    t->s[t->n] = '\0';
}

// ---------------------------------------------------------------------------
// Types

static const struct {
    const char *purr, *api;
} prims[] = {
    {"bool", "bool"}, {"byte", "byte"}, {"int", "int"}, {"char", "char"}, {"long", "long"}, {"float", "float"},
    {"double", "double"}, {"PlayerID", "global::PurrNet.PlayerID"}, {"float2", "global::Unity.Mathematics.float2"},
    {"float3", "global::Unity.Mathematics.float3"}, {"float4", "global::Unity.Mathematics.float4"},
    {"int2", "global::Unity.Mathematics.int2"}, {"int3", "global::Unity.Mathematics.int3"},
    {"quaternion", "global::Unity.Mathematics.quaternion"}, {"Color", "global::UnityEngine.Color"},
    {"Rect", "global::UnityEngine.Rect"}, {"float4x4", "global::Unity.Mathematics.float4x4"}, {"string", "string"},
    // An Entity<Enemy> is the handle an Entity is, and C#'s data struct says the handle: what its entity is expected
    // to have is Purr's to know where the reference is read
    {"Entity", "global::PurrNet.Cheetah.Entity"}, {"LocalEntity", "global::PurrNet.Cheetah.LocalEntity"},
};

const char *csharp_data_prim(const char *purr, const size_t n)
{
    for (size_t i = 0; i < sizeof prims / sizeof prims[0]; i++) {
        if (strlen(prims[i].purr) == n && strncmp(prims[i].purr, purr, n) == 0) return prims[i].api;
    }
    return NULL;
}

static const struct {
    const char *purr, *cs;
    bool generic;
} resources[] = {
    {"Resident", "global::PurrNet.Cheetah.Resident", false},
    {"UnityEngine.Mesh", "global::UnityEngine.Mesh", false}, {"UnityEngine.Material", "global::UnityEngine.Material", false},
    {"UnityEngine.AudioClip", "global::UnityEngine.AudioClip", false}, {"Mesh", "global::PurrNet.Cheetah.Mesh", true},
    {"SkinnedMesh", "global::PurrNet.Cheetah.SkinnedMesh", true},
};

const char *csharp_data_resource(const char *purr, const size_t n, bool *generic)
{
    for (size_t i = 0; i < sizeof resources / sizeof resources[0]; i++) {
        if (strlen(resources[i].purr) != n || strncmp(resources[i].purr, purr, n) != 0) continue;
        if (generic) *generic = resources[i].generic;
        return resources[i].cs;
    }
    return NULL;
}

// The names of PurrNet.Cheetah.Api that UnityEngine has too: purr-cs's `unity-names` test holds the API to
// a list of every public type UnityEngine has, so a name added there that Unity has fails until it is added here. And
// those Unity's Input System has in UnityEngine.InputSystem, which a script with `using UnityEngine.InputSystem;` means
// by `Keyboard`, and UnityEngine.SceneManagement's `Scene`, which simulated code names beside `SceneManager`
// (the test reads both from the stubs purr-cs compiles against, compiler/csharp/UnityStubs).
static const char *const shared_with_unity[] = {"Animation", "Application", "Debug", "Gamepad", "Keyboard",    "MinAttribute", "Mouse",    "Pointer",
                                                "Pose",      "Random",      "Scene", "Time",    "Touch",       "Touchscreen",  "Transform"};

const char *csharp_api_space(const char *name, const size_t n)
{
    for (size_t i = 0; i < sizeof shared_with_unity / sizeof shared_with_unity[0]; i++) {
        if (strlen(shared_with_unity[i]) == n && strncmp(shared_with_unity[i], name, n) == 0) return "PurrNet.Cheetah.Builtins";
    }
    return "PurrNet.Cheetah";
}

char *csharp_data_generic(const char *name, char *first, char *second)
{
    text t = {0};
    const csharp_out o = {text_put, &t};
    csharp_put(&o, name);
    csharp_put(&o, "<");
    csharp_put(&o, first);
    if (second) csharp_put(&o, ", ");
    if (second) csharp_put(&o, second);
    csharp_put(&o, ">");
    free(first);
    free(second);
    return t.s;
}

char *csharp_data_holding(const csharp_data_holder holder, char *item, char *value)
{
    static const char *const names[] = {
        [CSHARP_LIST] = "global::System.Collections.Generic.List", [CSHARP_SET] = "global::System.Collections.Generic.HashSet",
        [CSHARP_MAP] = "global::System.Collections.Generic.Dictionary", [CSHARP_GRID2] = "global::PurrNet.Cheetah.Grid2",
        [CSHARP_GRID3] = "global::PurrNet.Cheetah.Grid3",
    };
    if (!item || (holder == CSHARP_MAP && !value)) {
        free(item);
        free(value);
        return NULL;
    }
    if (holder != CSHARP_ARRAY && holder != CSHARP_OPTIONAL) return csharp_data_generic(names[holder], item, value);
    text t = {0};
    text_put(&t, item, strlen(item));
    text_put(&t, holder == CSHARP_ARRAY ? "[]" : "?", holder == CSHARP_ARRAY ? 2 : 1);
    free(item);
    return t.s;
}

void csharp_data_take(csharp_data_call *call, char *cs, const bool mut)
{
    call->params = realloc(call->params, sizeof *call->params * (size_t)(call->count + 1));
    if (!call->params) abort();
    call->params[call->count].cs = cs;
    call->params[call->count++].mut = mut;
}

void csharp_data_call_free(csharp_data_call *call)
{
    for (int i = 0; i < call->count; i++) free(call->params[i].cs);
    free(call->params);
    free(call->returns);
    *call = (csharp_data_call){0};
}

// Whether C# has every type of a function's
static bool call_known(const csharp_data_call *call)
{
    bool known = call->returns || call->nothing;
    for (int i = 0; i < call->count; i++) known = known && call->params[i].cs;
    return known;
}

char *csharp_data_func(const csharp_data_call *call)
{
    if (!call_known(call)) return NULL;
    for (int i = 0; i < call->count; i++) {
        if (call->params[i].mut) return NULL;
    }
    text t = {0};
    const csharp_out o = {text_put, &t};
    csharp_put(&o, call->nothing ? "global::System.Action" : "global::System.Func");
    const int written = call->count + (call->nothing ? 0 : 1);
    for (int i = 0; i < written; i++) {
        csharp_put(&o, i ? ", " : "<");
        csharp_put(&o, i < call->count ? call->params[i].cs : call->returns);
    }
    if (written) csharp_put(&o, ">");
    return t.s;
}

char *csharp_data_delegate(const csharp_data_call *call, const char *name, const char *indent)
{
    if (!call_known(call)) return NULL;
    text t = {0};
    const csharp_out o = {text_put, &t};
    putf(&o, "%spublic delegate %s %s(", indent, call->nothing ? "void" : call->returns, name);
    for (int i = 0; i < call->count; i++) {
        putf(&o, "%s%s%s p%d", i ? ", " : "", call->params[i].mut ? "ref " : "", call->params[i].cs, i);
    }
    csharp_put(&o, ");\n");
    return t.s;
}

// ---------------------------------------------------------------------------
// Names and values

static const char *const keywords[] = {
    "abstract", "as", "base", "bool", "break", "byte", "case", "catch", "char", "checked", "class", "const", "continue",
    "decimal", "default", "delegate", "do", "double", "else", "enum", "event", "explicit", "extern", "false", "finally",
    "fixed", "float", "for", "foreach", "goto", "if", "implicit", "in", "int", "interface", "internal", "is", "lock",
    "long", "namespace", "new", "null", "object", "operator", "out", "override", "params", "private", "protected",
    "public", "readonly", "ref", "return", "sbyte", "sealed", "short", "sizeof", "stackalloc", "static", "string",
    "struct", "switch", "this", "throw", "true", "try", "typeof", "uint", "ulong", "unchecked", "unsafe", "ushort",
    "using", "virtual", "void", "volatile", "while",
};

void csharp_data_word(const csharp_out *o, const char *s, const size_t n)
{
    for (size_t i = 0; i < sizeof keywords / sizeof keywords[0]; i++) {
        if (strlen(keywords[i]) == n && strncmp(keywords[i], s, n) == 0) {
            o->put(o->user, "@", 1);
            break;
        }
    }
    o->put(o->user, s, n);
}

char *csharp_data_full(const char *base, const char *purr)
{
    text t = {0};
    const csharp_out o = {text_put, &t};
    csharp_put(&o, base);
    for (const char *part = purr; *part;) {
        const char *dot = strchr(part, '.');
        const size_t n = dot ? (size_t)(dot - part) : strlen(part);
        csharp_put(&o, ".");
        csharp_data_word(&o, part, n);
        part += n + (dot ? 1 : 0);
    }
    return t.s;
}

void csharp_data_float(char *buf, const size_t size, const float v)
{
    if (isnan(v)) snprintf(buf, size, "float.NaN");
    else if (isinf(v)) snprintf(buf, size, v > 0 ? "float.PositiveInfinity" : "float.NegativeInfinity");
    else snprintf(buf, size, "%.9gf", (double)v);
}

// ---------------------------------------------------------------------------
// Declarations

// Text in XML: &, < and > as entities
static void put_xml(const csharp_out *o, const char *s, const size_t n)
{
    size_t start = 0;
    for (size_t i = 0; i < n; i++) {
        const char *entity = s[i] == '&' ? "&amp;" : s[i] == '<' ? "&lt;" : s[i] == '>' ? "&gt;" : NULL;
        if (!entity) continue;
        o->put(o->user, s + start, i - start);
        csharp_put(o, entity);
        start = i + 1;
    }
    o->put(o->user, s + start, n - start);
}

void csharp_data_summary(const csharp_out *o, const char *indent, const char *doc, const char *where)
{
    if ((!doc || !*doc) && !where) return;
    if (!where && !strchr(doc, '\n')) {
        putf(o, "%s/// <summary>", indent);
        put_xml(o, doc, strlen(doc));
        csharp_put(o, "</summary>\n");
        return;
    }
    putf(o, "%s/// <summary>\n", indent);
    for (const char *line = doc; line && *line;) {
        const char *end = strchr(line, '\n');
        const size_t n = end ? (size_t)(end - line) : strlen(line);
        putf(o, "%s///%s", indent, n ? " " : "");
        put_xml(o, line, n);
        csharp_put(o, "\n");
        line = end ? end + 1 : NULL;
    }
    if (where) {
        putf(o, "%s/// <para>", indent);
        put_xml(o, where, strlen(where));
        csharp_put(o, "</para>\n");
    }
    putf(o, "%s/// </summary>\n", indent);
}

// A declaration's summary: its doc, and where it's declared ("Purr's component Box3D.Body, declared in ...")
static void put_declared(const csharp_out *o, const char *kind, const char *name, const char *doc, const char *file)
{
    if (!file) return;
    text where = {0};
    const csharp_out w = {text_put, &where};
    putf(&w, "Purr's %s %s, declared in %s.", kind, name, file);
    csharp_data_summary(o, "    ", doc, where.s);
    free(where.s);
}

// What a data struct implements, by Purr's kind of it
static const char *marker_of(const char *kind)
{
    if (strcmp(kind, "component") == 0) return "global::PurrNet.Cheetah.IComponent";
    if (strcmp(kind, "singleton") == 0) return "global::PurrNet.Cheetah.ISingleton";
    if (strcmp(kind, "event") == 0) return "global::PurrNet.Cheetah.IEvent";
    if (strcmp(kind, "input") == 0) return "global::PurrNet.Cheetah.IInput";
    if (strcmp(kind, "scene") == 0) return "global::PurrNet.Cheetah.IScene";
    return NULL;
}

// The physics packages' events a simulated class hears as Unity's words have them: `Touched`, `Touched2D` and the
// rest of PurrNet.Cheetah.Touches.cs, which the C# front end lowers to these (Lowerer.Touches.cs)
static const char *const stood_for[] = {"Box3D.Touched", "Box3D.Parted", "Box3D.Hit", "Box3D.JointBroke",
                                        "Box2D.Touched", "Box2D.Parted", "Box2D.Hit"};

bool csharp_data_stood_for(const char *name)
{
    for (size_t i = 0; name && i < sizeof stood_for / sizeof stood_for[0]; i++) {
        if (strcmp(stood_for[i], name) == 0) return true;
    }
    return false;
}

void csharp_data_put_struct(const csharp_out *o, const csharp_data_struct *s)
{
    if (csharp_data_stood_for(s->name)) return;
    // In its Purr namespace, under PurrNet.Cheetah.Game
    const char *dot = strrchr(s->name, '.');
    const char *name = dot ? dot + 1 : s->name;
    csharp_put(o, "namespace PurrNet.Cheetah.Game");
    for (const char *part = s->name; part < name;) {
        const char *next = strchr(part, '.');
        csharp_put(o, ".");
        csharp_data_word(o, part, (size_t)(next - part));
        part = next + 1;
    }
    csharp_put(o, "\n{\n");
    put_declared(o, s->kind, s->name, s->doc, s->file);
    if (s->local) csharp_put(o, "    [global::PurrNet.Cheetah.Local]\n");
    const char *marker = marker_of(s->kind);
    csharp_put(o, "    public partial struct ");
    csharp_data_word(o, name, strlen(name));
    if (marker) putf(o, " : %s", marker);
    csharp_put(o, "\n    {\n");
    if (s->nested) csharp_put(o, s->nested);
    for (int i = 0; i < s->field_count; i++) {
        const csharp_data_field *f = &s->fields[i];
        if (!f->cs) continue;
        csharp_data_summary(o, "        ", f->doc, NULL);
        csharp_put(o, "        ");
        if (f->local) csharp_put(o, "[global::PurrNet.Cheetah.Local] ");
        if (f->length) putf(o, "[global::PurrNet.Cheetah.Length(%d)] ", f->length);
        if (f->initial) putf(o, "[global::PurrNet.Cheetah.Default(%s)] ", f->initial);
        putf(o, "public %s ", f->cs);
        csharp_data_word(o, f->name, strlen(f->name));
        csharp_put(o, ";\n");
    }
    csharp_put(o, "    }\n");
    csharp_put(o, "}\n");
}

void csharp_data_put_enum(const csharp_out *o, const csharp_data_enum *e)
{
    if (e->ns) putf(o, "namespace PurrNet.Cheetah.Game.%s\n{\n", e->ns);
    else csharp_put(o, "namespace PurrNet.Cheetah.Game\n{\n");
    put_declared(o, "enum", e->name, e->doc, e->file);
    // Stored as the game's C stores it: a byte or a ushort where Purr's says so (`enum Voxel : byte`), so a grid's or a
    // value's cells are the size C# reads and writes
    if (e->flags) csharp_put(o, "    [global::System.Flags]\n"); // Any of its members together, as Purr's `flags enum` is
    putf(o, "    public enum %s : %s\n    {\n", e->cs, e->size == 1 ? "byte" : e->size == 2 ? "ushort" : "int");
    for (int k = 0; k < e->count; k++) {
        if (!e->ids[k]) continue;
        if (strcmp(e->ids[k], "value__") == 0) { // What C# calls an enum's own value
            putf(o, "        // No value__. %s: C# has 'value__' for itself. Rename it.\n", e->name);
            continue;
        }
        if (e->docs) csharp_data_summary(o, "        ", e->docs[k], NULL);
        putf(o, "        %s = %d,\n", e->ids[k], e->values[k]);
    }
    csharp_put(o, "    }\n}\n");
}
