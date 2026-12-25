#include "script_api.h"

#include <stdio.h>
#include <string.h>

typedef struct writer {
    shared_api *api;
    bool gd; // GDScript, else TypeScript
} writer;

static void indent(sb *out, const writer *w, const int depth)
{
    for (int i = 0; i < depth; i++) sb_put(out, w->gd ? "\t" : "    ");
}

// `doc`, and after it `more`, as a comment above what comes next: each NULL for none
static void put_doc(sb *out, const writer *w, const int depth, const char *doc, const char *more)
{
    sb text = {0};
    if (doc && *doc) sb_put(&text, doc);
    if (more && *more) sb_printf(&text, "%s%s", text.len ? "\n" : "", more);
    if (!text.len) return;
    indent(out, w, depth);
    sb_put(out, w->gd ? "## " : "/** ");
    for (const char *p = text.data; *p; p++) {
        if (*p == '\n') {
            sb_put(out, "\n");
            indent(out, w, depth);
            sb_put(out, w->gd ? "## " : " * ");
        } else if (w->gd || *p != '*' || p[1] != '/') sb_putn(out, p, 1);
    }
    sb_put(out, w->gd ? "\n" : " */\n");
}

// ---------------------------------------------------------------------------
// GDScript's values

static void put_real(sb *out, const double v)
{
    char number[40];
    snprintf(number, sizeof number, "%.9g", v);
    sb_printf(out, "%s%s", number, strpbrk(number, ".e") ? "" : ".0");
}

static void put_parts(sb *out, const type_kind kind, const char *name, const double parts[4])
{
    sb_printf(out, "%s(", name);
    for (int i = 0; i < shared_parts(kind); i++) {
        sb_put(out, i ? ", " : "");
        if (shared_whole_parts(kind)) sb_printf(out, "%d", (int)parts[i]);
        else put_real(out, parts[i]);
    }
    sb_put(out, ")");
}

// `v`, a value of `t`, as GDScript. A type's own start is written where GDScript's is another, or `always`
static void put_value(sb *out, writer *w, const type t, const shared_value *v, const bool always)
{
    const char *name = shared_type(w->api, -1, t);
    switch (v->kind) {
    case SHARED_BOOL: sb_put(out, v->truth ? "true" : "false"); return;
    case SHARED_WHOLE: sb_printf(out, "%lld", (long long)v->whole); return;
    case SHARED_REAL: put_real(out, v->real); return;
    case SHARED_TEXT: sb_printf(out, "\"" STR_FMT "\"", STR_ARG(v->text)); return;
    case SHARED_MEMBER: sb_printf(out, "%s." STR_FMT, name, STR_ARG(v->member->name)); return;
    case SHARED_PARTS: put_parts(out, t.kind, name, v->parts); return;
    default: break;
    }
    static const double none[4] = {0};
    switch (t.kind) {
    case TY_STRUCT: case TY_COMPONENT: sb_printf(out, "%s.new()", name); return; // A variable of a class is null in GDScript, and a struct's never is
    case TY_QUATERNION: case TY_COLOR: put_parts(out, t.kind, name, none); return;
    default: break;
    }
    if (!always) return;
    switch (t.kind) {
    case TY_BOOL: sb_put(out, "false"); return;
    case TY_FLOAT: sb_put(out, "0.0"); return;
    case TY_STRING: sb_put(out, "\"\""); return;
    case TY_ENTITY: sb_put(out, "null"); return;
    case TY_LIST: sb_put(out, "[]"); return;
    case TY_MAP: sb_put(out, "{}"); return;
    case TY_ENUM:
        for (int i = 0; i < t.decl->members.count; i++) {
            if (t.decl->members.items[i].number) continue;
            sb_printf(out, "%s." STR_FMT, name, STR_ARG(t.decl->members.items[i].name));
            return;
        }
        sb_printf(out, "0 as %s", name);
        return;
    default: break;
    }
    if (shared_parts(t.kind) > 1) put_parts(out, t.kind, name, none);
    else sb_put(out, "0");
}

// ---------------------------------------------------------------------------
// What each is. False for one the language can't have, once `s` says why

static bool put_enum(sb *out, writer *w, shared *s, const int depth)
{
    const decl *d = s->d;
    const char *whole = outline_doc(d->unit->src, d->at, false);
    put_doc(out, w, depth, whole, NULL);
    indent(out, w, depth);
    sb_printf(out, "enum %s {\n", s->called);
    for (int i = 0; i < d->members.count; i++) {
        const enum_member *m = &d->members.items[i];
        if (memchr(m->name.ptr, ' ', (size_t)m->name.len))
            return shared_refuse(s, d->at, shared_format("%s can't have an enum of kinds of data", shared_language_name(w->api->to)), "share an enum of names alone, and a struct beside it");
        if (!shared_name_fits(w->api, s, m->at, m->name)) return false;
        const char *doc = outline_doc(d->unit->src, m->at, true); // One line's is the enum's own
        if (doc && (!whole || strcmp(doc, whole) != 0)) put_doc(out, w, depth + 1, doc, NULL);
        indent(out, w, depth + 1);
        sb_printf(out, STR_FMT " = %lld,\n", STR_ARG(m->name), (long long)m->number);
    }
    indent(out, w, depth);
    sb_put(out, "}\n");
    return true;
}

static bool put_struct(sb *out, writer *w, shared *s, const int depth)
{
    const decl *d = s->d;
    const char *whole = outline_doc(d->unit->src, d->at, false);
    put_doc(out, w, depth, whole, NULL);
    indent(out, w, depth);
    sb_printf(out, w->gd ? "class %s:\n" : "class %s {\n", s->called);
    int count = 0;
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (f->hidden || f->is_local) continue;
        const char *type = shared_type(w->api, s->space, f->type);
        if (!type) return shared_refuse_type(w->api, s, f->at, shared_format("the field '" STR_FMT "'", STR_ARG(f->name)), f->type);
        if (!shared_name_fits(w->api, s, f->at, f->name)) return false;
        const shared_value value = shared_value_of(f->default_value, f->type);
        if (w->gd && value.kind == SHARED_UNSAID)
            return shared_refuse(s, f->at, shared_format("%s can't have the default of '" STR_FMT "'", shared_language_name(w->api->to), STR_ARG(f->name)), SHARED_DEFAULT_FIX);
        const char *doc = outline_doc(d->unit->src, f->at, true);
        put_doc(out, w, depth + 1, doc && (!whole || strcmp(doc, whole) != 0) ? doc : NULL, NULL);
        indent(out, w, depth + 1);
        sb_printf(out, w->gd ? "var " STR_FMT ": %s" : STR_FMT ": %s;", STR_ARG(f->name), type);
        sb start = {0};
        if (w->gd) put_value(&start, w, f->type, &value, false);
        if (start.len) sb_printf(out, " = %s", start.data);
        sb_put(out, "\n");
        count++;
    }
    if (!count && w->gd) {
        indent(out, w, depth + 1);
        sb_put(out, "pass\n");
    }
    if (!w->gd) {
        indent(out, w, depth);
        sb_put(out, "}\n");
    }
    return true;
}

static bool put_function(sb *out, writer *w, shared *s, const int depth)
{
    const decl *d = s->d;
    const bool gives = d->return_type.kind != TY_VOID;
    const char *result = gives ? shared_type(w->api, s->space, d->return_type) : "void";
    if (!result) return shared_refuse_type(w->api, s, d->at, "what it gives", d->return_type);
    sb params = {0}, unsaid = {0};
    for (int i = 0; i < d->params.count; i++) {
        const param *p = &d->params.items[i];
        if (p->mode == PARAM_MUT || p->is_out)
            return shared_refuse(s, p->at, shared_format("%s can't have a function that changes what it's given, as '" STR_FMT "'", shared_language_name(w->api->to), STR_ARG(p->name)),
                "take it by value, and give back the changed one");
        const char *type = shared_type(w->api, s->space, p->type);
        if (!type) return shared_refuse_type(w->api, s, p->at, shared_format("the parameter '" STR_FMT "'", STR_ARG(p->name)), p->type);
        // With an underscore: GDScript warns of a parameter that nothing reads, and a word of either's can't be one
        sb_printf(&params, "%s_" STR_FMT "%s: %s", i ? ", " : "", STR_ARG(p->name), !w->gd && p->default_value ? "?" : "", type);
        if (!p->default_value) continue;
        const shared_value value = shared_value_of(p->default_value, p->type);
        // The library's own is what a call that leaves it out gets: here it's said for whoever reads the call
        if (w->gd) {
            sb_put(&params, " = ");
            put_value(&params, w, p->type, &value, true);
        }
        if (!w->gd || value.kind == SHARED_UNSAID) sb_printf(&unsaid, "%s`" STR_FMT "`: " STR_FMT, unsaid.len ? ", " : "Left out, ", STR_ARG(p->name), STR_ARG(p->default_text));
    }
    if (unsaid.len) sb_put(&unsaid, ".");
    put_doc(out, w, depth, outline_doc(d->unit->src, d->at, false), unsaid.data);
    indent(out, w, depth);
    const char *takes = params.data ? params.data : "";
    if (!w->gd) {
        sb_printf(out, "function %s(%s): %s;\n", s->called, takes, result);
        return true;
    }
    sb_printf(out, "static func %s(%s) -> %s:\n", s->called, takes, result);
    indent(out, w, depth + 1);
    // The sentence of every member that only simulated code has
    sb_printf(out, "preload(\"res://addons/purr/runtime/simulated_only.gd\").say(\"%s.%s\")\n", w->api->spaces.items[s->space].name, s->called);
    if (gives) {
        indent(out, w, depth + 1);
        sb_printf(out, "var purr_result: %s\n", result);
        indent(out, w, depth + 1);
        sb_put(out, "return purr_result\n");
    }
    return true;
}

static bool put_shared(sb *out, writer *w, shared *s, const int depth)
{
    if (s->no.why) return true; // Said, or to be
    if (s->d->kind == DECL_ENUM) return put_enum(out, w, s, depth);
    if (s->d->kind == DECL_FUNCTION) return put_function(out, w, s, depth);
    return put_struct(out, w, s, depth);
}

// What the namespace `name` has, or with `within` one inside it: Combat.Rules of Combat. NULL past the last
static const char *next_inside(const shared_api *api, const char *name, const char *after)
{
    const size_t n = strlen(name);
    bool past = !after;
    for (int i = 0; i < api->spaces.count; i++) {
        const char *whole = api->spaces.items[i].name;
        if (strncmp(whole, name, n) != 0 || whole[n] != '.') continue;
        const char *one = str_to_cstr((str){whole, (int)(n + 1 + strcspn(whole + n + 1, "."))});
        bool had = false; // Combat.Rules and Combat.Rules.Hard are both in Combat.Rules
        for (int k = 0; k < i; k++) {
            const char *other = api->spaces.items[k].name;
            had |= strncmp(other, one, strlen(one)) == 0 && (!other[strlen(one)] || other[strlen(one)] == '.');
        }
        if (had) continue;
        if (past) return one;
        past = strcmp(one, after) == 0;
    }
    return NULL;
}

// A blank line between two declarations, and none at the start
static void apart(sb *out, const size_t from)
{
    if (out->len > from) sb_put(out, "\n");
}

// The declarations of the namespace `name`, at `depth`; false where one of them turned out to be refused
static bool put_space(sb *out, writer *w, const char *name, const int depth)
{
    bool ok = true;
    const size_t from = out->len;
    for (int i = 0; i < w->api->all.count; i++) {
        shared *s = &w->api->all.items[i];
        if (s->space < 0 || strcmp(w->api->spaces.items[s->space].name, name) != 0) continue;
        sb text = {0};
        ok &= put_shared(&text, w, s, depth);
        if (s->no.why || !text.len) continue;
        apart(out, from);
        sb_putn(out, text.data, text.len);
    }
    for (const char *one = next_inside(w->api, name, NULL); one && w->gd; one = next_inside(w->api, name, one)) { // A class in the class
        sb inside = {0};
        ok &= put_space(&inside, w, one, depth + 1);
        apart(out, from);
        indent(out, w, depth);
        sb_printf(out, "class %s:\n", one + strlen(name) + 1);
        if (inside.len) sb_putn(out, inside.data, inside.len);
        else {
            indent(out, w, depth + 1);
            sb_put(out, "pass\n");
        }
    }
    return ok;
}

static void gdshared_texts(writer *w, shared_texts *out, bool *ok)
{
    for (int i = 0; i < w->api->spaces.count; i++) {
        const char *whole = w->api->spaces.items[i].name;
        const char *top = str_to_cstr((str){whole, (int)strcspn(whole, ".")});
        const char *path = shared_format("%s.purr.gd", top);
        bool had = false;
        for (int k = 0; k < out->count; k++) had |= strcmp(out->items[k].path, path) == 0;
        if (had) continue;
        sb text = {0};
        sb_printf(&text, "#" SCRIPT_API_MARK "\nclass_name %s\nextends RefCounted\n\n", top);
        *ok &= put_space(&text, w, top, 0);
        vec_push(*out, ((shared_text){path, text.data}));
    }
}

static void typescript_file(writer *w, shared_texts *out, bool *ok)
{
    sb text = {0};
    sb_put(&text, "//" SCRIPT_API_MARK "\n");
    for (int i = 0; i < w->api->spaces.count; i++) {
        sb inside = {0};
        *ok &= put_space(&inside, w, w->api->spaces.items[i].name, 1);
        if (inside.len) sb_printf(&text, "\ndeclare namespace %s {\n%s}\n", w->api->spaces.items[i].name, inside.data);
    }
    vec_push(*out, ((shared_text){"purr.generated.d.ts", text.data}));
}

bool script_api_texts(shared_api *api, shared_texts *out)
{
    writer w = {.api = api, .gd = api->to == SHARED_GDSCRIPT};
    for (bool ok = false; !ok;) { // What holds one that is refused is too, wherever each is declared
        ok = true;
        out->count = 0;
        if (w.gd) gdshared_texts(&w, out, &ok);
        else typescript_file(&w, out, &ok);
    }
    return !shared_say(api);
}
