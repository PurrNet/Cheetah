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

// Where one that the language can't have would be, a line for whoever looks for it
static void put_without(sb *out, const writer *w, const int depth, const char *called, const shared_no *no)
{
    indent(out, w, depth);
    sb_printf(out, "%s No %s: %s (%s)\n", w->gd ? "#" : "//", called, no->why, no->fix);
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
    case TY_STRUCT: sb_printf(out, "%s.new()", name); return; // A variable of a class is null in GDScript, and a struct's never is
    case TY_QUATERNION: case TY_COLOR: put_parts(out, t.kind, name, none); return;
    default: break;
    }
    if (!always) return;
    switch (t.kind) {
    case TY_BOOL: sb_put(out, "false"); return;
    case TY_FLOAT: sb_put(out, "0.0"); return;
    case TY_STRING: sb_put(out, "\"\""); return;
    case TY_ENTITY: case TY_COMPONENT: sb_put(out, "null"); return;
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
// What each is, without what the language can't have of it. False for one it can't have at all, once `s` says why

static bool put_enum(sb *out, writer *w, shared *s, const int depth)
{
    const decl *d = s->d;
    put_doc(out, w, depth, outline_doc(d->unit->src, d->at, false), NULL);
    indent(out, w, depth);
    sb_printf(out, "%senum %s {\n", w->gd ? "" : "export ", s->called);
    for (int i = 0; i < d->members.count; i++) {
        const enum_member *m = &d->members.items[i];
        if (memchr(m->name.ptr, ' ', (size_t)m->name.len))
            return shared_refuse(s, d->at, shared_format("%s can't have an enum of kinds of data", shared_language_name(w->api->to)), "share an enum of names alone, and a struct beside it");
        if (!shared_name_fits(w->api, s, m->at, m->name)) return false;
        put_doc(out, w, depth + 1, outline_member_doc(d, m->at), NULL);
        indent(out, w, depth + 1);
        sb_printf(out, STR_FMT " = %lld,\n", STR_ARG(m->name), (long long)m->number);
    }
    indent(out, w, depth);
    sb_put(out, "}\n");
    return true;
}

// The Inspector's fields of a struct that a component's node holds, which GDScript has no `@export` for: each a property that is
// the struct's own field, in a group named for it, and what's in a struct inside it in one under that
static void put_inspected(sb *out, writer *w, const shared *s, const decl *d, const char *path, const char *name, const bool inside)
{
    const shared *of = shared_of(w->api, d);
    for (int i = 0; of && !of->no.why && i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        const char *type = f->hidden || f->is_local ? NULL : shared_type(w->api, s->space, f->type);
        const shared_value value = shared_value_of(f->default_value, f->type);
        if (!type || value.kind == SHARED_UNSAID || !shared_name_free(w->api, of, f->name)) continue; // The struct is without it
        const char *at = shared_format("%s." STR_FMT, path, STR_ARG(f->name)), *called = shared_format("%s__" STR_FMT, name, STR_ARG(f->name));
        if (f->type.kind == TY_STRUCT) {
            sb parts = {0};
            put_inspected(&parts, w, s, f->type.decl, at, called, true);
            if (parts.len) sb_printf(out, "%s%s", inside ? "" : shared_format("@export_subgroup(\"%s\", \"%s__\")\n", shared_title(f->name), called), parts.data);
        } else if (shared_can_export(f->type, false) && shared_inspected(s->d, called)) {
            sb start = {0};
            put_value(&start, w, f->type, &value, false);
            sb_printf(out, "@export var %s: %s%s%s:\n\tget:\n\t\treturn %s\n\tset(value):\n\t\t%s = value\n", called, type, start.len ? " = " : "", start.len ? start.data : "", at, at);
        }
    }
}

// The fields of `of`, a struct or a component or (`local`) what of it is this machine's alone. How many there are
static int put_fields(sb *out, writer *w, shared *s, const decl *of, const int depth, const bool local)
{
    const decl *d = s->d;
    int count = 0;
    for (int i = 0; of && i < of->fields.count; i++) {
        const field *f = &of->fields.items[i];
        if (f->hidden || (f->is_local && !local)) continue;
        const char *type = shared_type(w->api, s->space, f->type);
        if (!type) {
            shared_leave_type(w->api, s, f);
            continue;
        }
        if (!shared_field_fits(w->api, s, f)) continue;
        const shared_value value = shared_value_of(f->default_value, f->type);
        if (w->gd && value.kind == SHARED_UNSAID) {
            shared_leave_out(s, str_to_cstr(f->name), (shared_no){shared_format("%s can't have the default of '" STR_FMT "'", shared_language_name(w->api->to), STR_ARG(f->name)),
                SHARED_DEFAULT_FIX, f->at, false});
            continue;
        }
        const bool set = !local && shared_can_export(f->type, s->node);
        const char *more = local ? "This machine's alone: the match and the other players don't have it."
            : s->node && !set && f->type.kind != TY_STRUCT ? "The Inspector has none of it: simulated code sets it." : NULL;
        put_doc(out, w, depth, outline_member_doc(d, f->at), more);
        indent(out, w, depth);
        if (w->gd && s->node && set) sb_put(out, "@export ");
        sb_printf(out, w->gd ? "var " STR_FMT ": %s" : STR_FMT ": %s;", STR_ARG(f->name), type);
        sb start = {0};
        if (w->gd) put_value(&start, w, f->type, &value, false);
        if (start.len) sb_printf(out, " = %s", start.data);
        sb_put(out, "\n");
        count++;
        if (!w->gd || !s->node || local || f->type.kind != TY_STRUCT) continue;
        sb parts = {0};
        const char *name = str_to_cstr(f->name);
        put_inspected(&parts, w, s, f->type.decl, name, name, false);
        if (parts.len) sb_printf(out, "@export_group(\"%s\", \"%s__\")\n%s", shared_title(f->name), name, parts.data);
    }
    return count;
}

// ...and each that the language can't have, with its methods
static void put_lacking(sb *out, writer *w, shared *s, const int depth)
{
    shared_leave_methods(w->api, s);
    for (int i = 0; i < s->without.count; i++) put_without(out, w, depth, s->without.items[i].called, &s->without.items[i].no);
}

// What a command is called with: `_amount: int, _of: int = 1` in GDScript, and `amount: i32, of?: i32`
static const char *values_of(writer *w, const decl *command, const int space)
{
    sb takes = {0};
    const int needed = shared_values_needed(w->api, command);
    for (int i = 0; i < command->fields.count; i++) {
        const field *f = &command->fields.items[i];
        if (f->hidden) continue;
        sb_printf(&takes, "%s%s" STR_FMT "%s: %s", takes.len ? ", " : "", w->gd ? "_" : "", STR_ARG(f->name), !w->gd && i >= needed ? "?" : "", shared_type(w->api, space, f->type));
        if (!w->gd || i < needed) continue;
        const shared_value value = shared_value_of(f->default_value, f->type);
        sb_put(&takes, " = ");
        put_value(&takes, w, f->type, &value, true);
    }
    return takes.data ? takes.data : "";
}

#define PLUGIN "res://addons/purr/"

// A command, as a method of the component it's sent to (`of` as code writes one) or, `alone`, a function of its namespace. In
// GDScript it's what Simulated.send_command is given, and says so where it's called
static void put_command(sb *out, writer *w, const shared *s, const int space, const int depth, const char *of, const bool alone)
{
    const decl *d = s->d;
    put_doc(out, w, depth, outline_doc(d->unit->src, d->at, false), NULL);
    indent(out, w, depth);
    if (!w->gd) {
        sb_printf(out, "%s%s(%s): void;\n", alone ? "export function " : "", s->called, values_of(w, d, space));
        return;
    }
    sb_printf(out, "%sfunc %s(%s) -> void:\n", alone ? "static " : "", s->called, values_of(w, d, space));
    indent(out, w, depth + 1);
    sb_printf(out, "preload(\"" PLUGIN "runtime/simulated_only.gd\").say_command(\"%s.%s\", %d)\n", of, s->called, d->fields.count);
}

// An event as a signal, with its values in their order
static void put_signal(sb *out, writer *w, const shared *s, const int space, const int depth)
{
    const decl *d = s->d;
    put_doc(out, w, depth, outline_doc(d->unit->src, d->at, false), NULL);
    indent(out, w, depth);
    sb_printf(out, "signal %s", s->called);
    bool any = false;
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (f->hidden) continue;
        sb_printf(out, "%s%s" STR_FMT ": %s", any ? ", " : "(", shared_name_free(w->api, s, f->name) ? "" : "_", STR_ARG(f->name), shared_type(w->api, space, f->type));
        any = true;
    }
    sb_put(out, any ? ")\n" : "\n");
}

// The commands a component's node is sent and, in GDScript, a signal for each event it hears. Which of the match's each is, by
// its name there, is what the runner sends a command by, and emits a signal by
static void put_members(sb *out, writer *w, shared *s, const int depth, const bool signals)
{
    const int left = s->without.count;
    shared_find_members(w->api, s);
    if (signals) s->without.count = left; // Said once, with the commands
    sb names = {0};
    for (int i = 0; i < s->members.count; i++) {
        const shared_member *m = &s->members.items[i];
        if (shared_is_event(m->of->d) != signals) continue;
        if (w->gd) sb_put(out, "\n");
        if (signals) put_signal(out, w, m->of, s->space, depth);
        else put_command(out, w, m->of, s->space, depth, shared_whole_name(s->d), false);
        const char *whole = shared_whole_name(m->of->d);
        sb_printf(&names, "%s\"%s\": \"%s\"", names.len ? ", " : "", signals ? whole : m->called, signals ? m->called : whole);
    }
    if (w->gd && names.len) sb_printf(out, "\nconst %s := {%s}\n", signals ? "_PURR_EVENTS" : "_PURR_COMMANDS", names.data);
}

// What a class of TypeScript's extends, which takes a name and no import("..."): one the namespace has for itself alone
#define TS_EVENT "$MatchEvent"
#define TS_COMPONENT "$SharedComponent"

static void put_extended(sb *out, const char *inside, const char *name)
{
    if (strstr(inside, shared_format(" extends %s {", name))) sb_printf(out, "    const %s: typeof import(\"@purrnet/cheetah\").%s;\n", name, name + 1);
}

static bool put_struct(sb *out, writer *w, shared *s, const int depth)
{
    const bool event = shared_is_event(s->d), component = s->d->kind == DECL_COMPONENT;
    put_doc(out, w, depth, outline_doc(s->d->unit->src, s->d->at, false), NULL);
    indent(out, w, depth);
    if (w->gd) sb_printf(out, "class %s:\n", s->called);
    else sb_printf(out, "export %sclass %s%s {\n", event || component ? "abstract " : "", s->called, event ? " extends " TS_EVENT : component ? " extends " TS_COMPONENT : "");
    s->without.count = 0; // Said of it the time before
    const int count = put_fields(out, w, s, s->d, depth + 1, false);
    if (component) put_members(out, w, s, depth + 1, false);
    put_lacking(out, w, s, depth + 1);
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

// A component in GDScript: a node's script, which the entity's own node has a child with, and its fields in the Inspector
static void put_node(sb *out, writer *w, shared *s)
{
    sb_put(out, "#" SCRIPT_API_MARK "\n");
    sb_put(out, "@icon(\"" PLUGIN "icons/SimulatedComponent.svg\")\n");
    put_doc(out, w, 0, outline_doc(s->d->unit->src, s->d->at, false), NULL);
    sb_printf(out, "class_name %s\nextends SimulatedComponent\n\n", s->node);
    s->without.count = 0;
    sb signals = {0};
    put_members(&signals, w, s, 0, true);
    if (signals.len) sb_printf(out, "%s\n", signals.data + 1);
    put_fields(out, w, s, s->d, 0, false);
    put_fields(out, w, s, s->d->local_part, 0, true);
    put_members(out, w, s, 0, false);
    put_lacking(out, w, s, 0);
}

static bool put_function(sb *out, writer *w, shared *s, const int depth)
{
    const decl *d = s->d;
    const bool gives = d->return_type.kind != TY_VOID;
    const char *result = gives ? shared_type(w->api, s->space, d->return_type) : "void";
    if (!result) return shared_refuse_type(w->api, s, d->at, "what it gives", d->return_type);
    if (w->gd && d->return_type.kind == TY_COMPONENT)
        return shared_refuse(s, d->at, shared_format("GDScript can't have what it gives, a component by itself, which is a node's (%s)", result),
            "give a struct with the values, or the Entity that has it");
    sb params = {0}, unsaid = {0};
    for (int i = 0; i < d->params.count; i++) {
        const param *p = &d->params.items[i];
        // A component is its node there, which every variable of it is the same one of: a change is seen as in Purr
        const bool of_node = w->gd && p->type.kind == TY_COMPONENT && !p->is_out;
        if ((p->mode == PARAM_MUT && !of_node) || p->is_out)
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
        sb_printf(out, "export function %s(%s): %s;\n", s->called, takes, result);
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
    if (shared_is_command(s->d)) return put_command(out, w, s, s->space, depth, w->api->spaces.items[s->space].name, true), true;
    if (w->gd && shared_is_event(s->d)) { // Its signal is of the namespace's own object, as a class has none
        put_doc(out, w, depth, outline_doc(s->d->unit->src, s->d->at, false), NULL);
        indent(out, w, depth);
        sb_printf(out, "static var %s: Signal:\n", s->called);
        indent(out, w, depth + 1);
        sb_printf(out, "get: return preload(\"" PLUGIN "runtime/shared_events.gd\").of(\"%s\", _PurrEvents).%s\n", w->api->spaces.items[s->space].name, s->called);
        return true;
    }
    if (s->node) {
        put_doc(out, w, depth, outline_doc(s->d->unit->src, s->d->at, false), NULL);
        indent(out, w, depth);
        sb_printf(out, "const %s = preload(\"res://%s\")\n", s->called, shared_node_file(s->d, w->api->csharp_nodes));
        return true;
    }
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
    sb signals = {0}, events = {0}, commands = {0};
    for (int i = 0; i < w->api->all.count && w->gd; i++) {
        const shared *s = &w->api->all.items[i];
        if (s->space < 0 || s->no.why || strcmp(w->api->spaces.items[s->space].name, name) != 0) continue;
        if (shared_is_event(s->d)) {
            put_signal(&signals, w, s, s->space, depth + 1);
            sb_printf(&events, "%s\"%s\": \"%s\"", events.len ? ", " : "", shared_whole_name(s->d), s->called);
        }
        if (shared_is_command(s->d)) sb_printf(&commands, "%s\"%s\": \"%s\"", commands.len ? ", " : "", s->called, shared_whole_name(s->d));
    }
    if (signals.len) {
        indent(out, w, depth);
        sb_printf(out, "class _PurrEvents:\n%s", signals.data);
        indent(out, w, depth + 1);
        sb_printf(out, "const _PURR_EVENTS := {%s}\n\n", events.data);
    }
    if (commands.len) {
        indent(out, w, depth);
        sb_printf(out, "const _PURR_COMMANDS := {%s}\n", commands.data);
    }
    for (int i = 0; i < w->api->all.count; i++) {
        shared *s = &w->api->all.items[i];
        if (s->space < 0 || strcmp(w->api->spaces.items[s->space].name, name) != 0) continue;
        sb text = {0};
        ok &= put_shared(&text, w, s, depth);
        if (s->no.why) {
            text.len = 0;
            put_without(&text, w, depth, s->called, &s->no);
        }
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
        if (!shared_has_space(w->api, i)) continue; // One this can't have the name of, whose file may be another's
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
    for (int i = 0; i < w->api->all.count && !w->api->csharp_nodes; i++) {
        shared *s = &w->api->all.items[i];
        if (!s->node || s->no.why) continue;
        sb text = {0};
        put_node(&text, w, s);
        vec_push(*out, ((shared_text){shared_node_file(s->d, false), text.data}));
    }
}

static void typescript_file(writer *w, shared_texts *out, bool *ok)
{
    sb text = {0};
    sb_put(&text, "//" SCRIPT_API_MARK "\n");
    for (int i = 0; i < w->api->spaces.count; i++) {
        sb inside = {0};
        *ok &= put_space(&inside, w, w->api->spaces.items[i].name, 1);
        if (!inside.len) continue;
        sb extended = {0};
        put_extended(&extended, inside.data, TS_EVENT);
        put_extended(&extended, inside.data, TS_COMPONENT);
        sb_printf(&text, "\ndeclare namespace %s {\n", w->api->spaces.items[i].name);
        if (extended.len) sb_printf(&text, "%s    export {}; // Only what says export is seen outside\n\n", extended.data);
        sb_printf(&text, "%s}\n", inside.data);
    }
    vec_push(*out, ((shared_text){"purr.generated.d.ts", text.data}));
}

void script_api_texts(shared_api *api, shared_texts *out)
{
    writer w = {.api = api, .gd = api->to == SHARED_GDSCRIPT};
    for (bool ok = false; !ok;) { // What holds one that is refused is too, wherever each is declared
        ok = shared_values_fit(api);
        out->count = 0;
        if (w.gd) gdshared_texts(&w, out, &ok);
        else typescript_file(&w, out, &ok);
    }
}
