// What a game declares, file by file, as JSON for tools that show it (`purrc --outline`, and purr unity's
// outline.json, which the Unity package's inspectors read): each declaration's kind, name and place, a type's
// fields, and for the systems, views and handlers what they read and write, and in the tick what they wait for and
// why, as the schedule says it.

#include <stdlib.h>
#include <string.h>

#include "ast.h"
#include "csharp_api.h"
#include "purr/embed_game.h"
#include "say.h"
#include "shared_api.h"
#include "types.h"

static void put_json_text(sb *out, const char *s, size_t n)
{
    sb_put(out, "\"");
    for (size_t i = 0; i < n; i++) {
        const unsigned char c = (unsigned char)s[i];
        if (c == '"' || c == '\\') {
            const char escaped[3] = {'\\', (char)c, '\0'};
            sb_put(out, escaped);
        } else if (c < 0x20) {
            sb_printf(out, "\\u%04x", c);
        } else {
            sb_putn(out, (const char *)&s[i], 1);
        }
    }
    sb_put(out, "\"");
}

static void put_json_c(sb *out, const char *s)
{
    put_json_text(out, s, strlen(s));
}

static void put_json_str(sb *out, const str s)
{
    put_json_text(out, s.ptr, (size_t)s.len);
}

// The text a string literal is, from what's written between its quotes: JSON has each of a literal's escapes
static void put_json_literal(sb *out, const str s)
{
    sb_put(out, "\"");
    for (int i = 0; i < s.len; i++) {
        if ((unsigned char)s.ptr[i] < 0x20) sb_printf(out, "\\u%04x", s.ptr[i]);
        else sb_putn(out, &s.ptr[i], 1);
    }
    sb_put(out, "\"");
}

// A declaration's or a field's doc: the `//` lines just above it (attributes may come between, a blank line or code
// ends them), each without its slashes and the space after them; else, for a field or an enum's member (`trailing`),
// a `//` comment after it on its own line. Lines of a source, found once each time the outline moves to another file.
typedef struct lines_of {
    const source *src;
    int *starts; // Where each line starts, from line 1
    int count;
} lines_of;

static void find_lines(lines_of *l, const source *src)
{
    if (l->src == src) return;
    free(l->starts);
    l->src = src;
    l->count = 0;
    int capacity = 64;
    l->starts = malloc(sizeof *l->starts * (size_t)capacity);
    if (!l->starts) abort();
    l->starts[l->count++] = 0;
    for (size_t i = 0; i < src->len; i++) {
        if (src->text[i] != '\n') continue;
        if (l->count == capacity) {
            capacity *= 2;
            l->starts = realloc(l->starts, sizeof *l->starts * (size_t)capacity);
            if (!l->starts) abort();
        }
        l->starts[l->count++] = (int)i + 1;
    }
}

// Line `n`'s text (1-based) without its indentation or line ending; empty past the end
static str line_text(const lines_of *l, const int n)
{
    if (n < 1 || n > l->count) return (str){"", 0};
    int at = l->starts[n - 1];
    int end = n < l->count ? l->starts[n] : (int)l->src->len;
    while (at < end && (l->src->text[at] == ' ' || l->src->text[at] == '\t')) at++;
    while (end > at && (l->src->text[end - 1] == '\n' || l->src->text[end - 1] == '\r' || l->src->text[end - 1] == ' '
                        || l->src->text[end - 1] == '\t')) {
        end--;
    }
    return (str){l->src->text + at, end - at};
}

static bool is_comment(const str s)
{
    return s.len >= 2 && s.ptr[0] == '/' && s.ptr[1] == '/';
}

// A comment's text: after its slashes, and a space after them
static void put_comment(sb *doc, const char *text, int n)
{
    while (n > 0 && *text == '/') text++, n--;
    if (n > 0 && *text == ' ') text++, n--;
    if (doc->len) sb_put(doc, "\n");
    sb_putn(doc, text, (size_t)n);
}

static void doc_of(sb *doc, lines_of *l, const source *src, const loc at, const bool trailing)
{
    if (!src || !src->text || at.line < 1) return;
    find_lines(l, src);
    if (at.line > l->count) return;
    int first = at.line;
    bool attributes = true; // Attributes may come between it and its doc
    for (int n = at.line - 1; n >= 1; n--) {
        const str s = line_text(l, n);
        if (is_comment(s)) {
            first = n;
            attributes = false;
        } else if (attributes && s.len && s.ptr[0] == '[') {
            continue;
        } else {
            break;
        }
    }
    for (int n = first; n < at.line; n++) {
        const str s = line_text(l, n);
        if (is_comment(s)) put_comment(doc, s.ptr, s.len);
    }
    if (!doc->len && trailing) {
        // After it on its line, outside text: `float speed; // m/s`
        const char *line = src->text + l->starts[at.line - 1];
        const str s = line_text(l, at.line);
        int i = (int)(line + (at.col > 0 ? at.col - 1 : 0) - s.ptr);
        bool quoted = false;
        for (i = i > 0 ? i : 0; i + 1 < s.len; i++) {
            if (s.ptr[i] == '"' && (i == 0 || s.ptr[i - 1] != '\\')) quoted = !quoted;
            if (!quoted && s.ptr[i] == '/' && s.ptr[i + 1] == '/') {
                put_comment(doc, s.ptr + i, s.len - i);
                break;
            }
        }
    }
}

static void put_doc(sb *out, lines_of *l, const source *src, const loc at, const bool trailing)
{
    sb doc = {0};
    doc_of(&doc, l, src, at, trailing);
    if (doc.len) {
        sb_put(out, ", \"doc\": ");
        put_json_text(out, doc.data, doc.len);
    }
}

const char *outline_doc(const source *src, const loc at, const bool trailing)
{
    static lines_of lines;
    sb doc = {0};
    doc_of(&doc, &lines, src, at, trailing);
    return doc.len ? doc.data : NULL;
}

const char *outline_member_doc(const decl *d, const loc at)
{
    const char *whole = outline_doc(d->unit->src, d->at, false), *doc = outline_doc(d->unit->src, at, true);
    return doc && whole && strcmp(doc, whole) == 0 ? NULL : doc;
}

// A declaration's name as code outside its namespace writes it, with an overload's parameters
static void put_name(sb *out, const decl *d)
{
    sb name = {0};
    put_decl_name(&name, d, "", NULL);
    put_json_text(out, name.data, name.len);
}

static const char *kind_of(const decl *d)
{
    switch (d->kind) {
    case DECL_PREFAB: return "prefab";
    case DECL_COMPONENT: return d->is_scene ? "scene" : "component";
    case DECL_SINGLETON: return "singleton";
    case DECL_SYSTEM:
        if (d->is_view) return "view";
        if (d->is_filter) return "filter";
        if (d->is_handler) return d->listens ? "localHandler" : "handler";
        return "system";
    case DECL_INPUT: return "input";
    case DECL_STRUCT: return "struct";
    case DECL_FUNCTION: return "function";
    case DECL_EVENT: return d->is_command ? "command" : "event";
    case DECL_ENUM: return "enum";
    case DECL_CONST: return "const";
    case DECL_SETTINGS: return "settings";
    case DECL_ASSET: return "asset";
    case DECL_ALIAS: return "alias";
    default: return NULL;
    }
}

// purrc --embed's taps, which nobody wrote, are left out
static void put_names(sb *out, const char *key, const decl *const *items, const int count)
{
    int written = 0;
    for (int i = 0; i < count; i++) {
        if (items[i]->embed_tap || items[i]->embed_own) continue;
        if (written++) sb_put(out, ", ");
        else sb_printf(out, ", \"%s\": [", key);
        put_name(out, items[i]);
    }
    if (written) sb_put(out, "]");
}

static void put_shape(sb *out, type t, bool named);

// A function's type: what each argument is, those it changes `mut`, and what it gives (nothing for `void`), each with its
// name, as what isn't a function's isn't in the schema's shapes to be found by its index
static void put_function(sb *out, const decl *f)
{
    sb_put(out, "{\"kind\": \"function\", \"takes\": [");
    const int count = f->call_types.count - 1; // Then its result
    for (int i = 0; i < count; i++) {
        if (i) sb_put(out, ", ");
        put_shape(out, f->call_types.items[i], true);
    }
    sb_put(out, "]");
    if (f->call_mut) sb_printf(out, ", \"mut\": %u", f->call_mut); // A bit an argument
    if (f->call_types.items[count].kind != TY_VOID) {
        sb_put(out, ", \"gives\": ");
        put_shape(out, f->call_types.items[count], true);
    }
    sb_put(out, "}");
}

// What a value is to another language (purr_embed_shape), whole: what it holds in it, and a struct's or an enum's name
// (with `named`, any type's that holds no other)
static void put_shape(sb *out, const type t, const bool named)
{
    if (t.kind == TY_STRUCT && t.decl->callable) {
        put_function(out, t.decl);
        return;
    }
    const purr_shape_kind kind = (purr_shape_kind)type_shape(t);
    sb_printf(out, "{\"kind\": \"%s\"", purr_shape_word(kind));
    if (type_shape_dim(t) > 1) sb_printf(out, ", \"dim\": %d", type_shape_dim(t));
    if (kind == PURR_SHAPE_ARRAY) sb_printf(out, ", \"count\": %d", t.decl->array_length);
    const type *held[2];
    const int count = type_shape_holds(t, held);
    if (kind == PURR_SHAPE_STRUCT || kind == PURR_SHAPE_ENUM || (named && !count)) {
        sb_put(out, ", \"name\": ");
        put_json_c(out, type_name(t));
    }
    for (int i = 0; i < count; i++) {
        sb_put(out, i ? ", \"value\": " : ", \"item\": ");
        put_shape(out, *held[i], named);
    }
    sb_put(out, "}");
}

// What the host's language calls a type of a shared declaration, under `key`; nothing without `api`
static void put_as(sb *out, shared_api *api, const char *key, const type t)
{
    const char *as = api ? shared_type_lowered(api, -1, t) : NULL;
    if (!as) return;
    sb_printf(out, ", \"%s\": ", key);
    put_json_c(out, as);
}

// What a struct's field starts as, for the page's class of it: a vector's an array of its parts, an enum's its number.
// null for one that only the match works out, and nothing for what the type starts as
static void put_start(sb *out, const field *f)
{
    const shared_value v = shared_value_of(f->default_value, f->type);
    if (v.kind == SHARED_ZERO) return;
    sb_put(out, ", \"start\": ");
    switch (v.kind) {
    case SHARED_BOOL: sb_put(out, v.truth ? "true" : "false"); return;
    case SHARED_WHOLE: sb_printf(out, "%lld", (long long)v.whole); return;
    case SHARED_REAL: sb_printf(out, "%.17g", v.real); return;
    case SHARED_TEXT: put_json_literal(out, v.text); return;
    case SHARED_MEMBER: sb_printf(out, "%lld", (long long)v.member->number); return;
    case SHARED_PARTS:
        for (int i = 0; i < shared_parts(f->type.kind); i++) sb_printf(out, "%s%.17g", i ? ", " : "[", v.parts[i]);
        sb_put(out, "]");
        return;
    default: sb_put(out, "null"); return;
    }
}

// Its fields, then a match component's or singleton's local ones, which are its local part's
static void put_fields(sb *out, lines_of *l, const decl *d, const bool bindings, shared_api *api)
{
    int count = 0;
    const shared *s = api ? shared_of(api, d) : NULL;
    for (int part = 0; part < 2; part++) {
        const decl *of = part ? d->local_part : d;
        for (int i = 0; of && i < of->fields.count; i++) {
            const field *f = &of->fields.items[i];
            if (f->hidden) continue;
            sb_put(out, count++ ? ", " : ", \"fields\": [");
            sb_put(out, "{\"name\": ");
            put_json_str(out, f->name);
            sb_put(out, ", \"type\": ");
            put_json_c(out, type_name(f->type));
            if (!bindings) {
                sb_put(out, ", \"shape\": ");
                put_shape(out, f->type, false);
            }
            sb_printf(out, ", \"line\": %d", diag_file_loc(f->at).line);
            if (bindings) sb_printf(out, ", \"column\": %d", diag_file_loc(f->at).col);
            if (s && !s->no.why && shared_has_field(s, f->name)) put_as(out, api, "as", f->type);
            if (part || f->is_local) sb_put(out, ", \"local\": true");
            if (f->native) sb_put(out, ", \"native\": true"); // A C library's state: nothing a game writes
            // It has a default of its own: a command's call may leave it out (the page's types say so)
            if (f->default_value) sb_put(out, ", \"default\": true");
            // A text field's default, as written between its quotes, which the schema's default bytes don't hold
            if (f->default_value && f->default_value->kind == E_STRING) {
                sb_put(out, ", \"text\": ");
                put_json_literal(out, f->default_value->text);
            }
            if (api && api->to == SHARED_TYPESCRIPT && d->kind == DECL_STRUCT) put_start(out, f);
            if (of->unit) put_doc(out, l, of->unit->src, f->at, true);
            sb_put(out, "}");
        }
    }
    if (count) sb_put(out, "]");
}

// What a system, view or handler reads and writes: its parameters' components and singletons, then what it reaches
// through World or queries, which is any entity's (`every`)
static void put_access(sb *out, const decl *sys)
{
    int count = 0;
    for (int i = 0; i < sys->params.count; i++) {
        const param *p = &sys->params.items[i];
        if (sys->preparation_owner && i < 2) continue;
        if (p->mode != PARAM_READ && p->mode != PARAM_MUT) continue;
        if (p->type.kind != TY_COMPONENT && p->type.kind != TY_SINGLETON) continue;
        sb_put(out, count++ ? ", " : ", \"access\": [");
        sb_put(out, "{\"name\": ");
        put_name(out, p->type.decl);
        if (p->mode == PARAM_MUT) sb_put(out, ", \"writes\": true");
        sb_put(out, "}");
    }
    for (int i = 0; i < sys->world_uses.count; i++) {
        const world_use *u = &sys->world_uses.items[i];
        sb_put(out, count++ ? ", " : ", \"access\": [");
        sb_put(out, "{\"name\": ");
        put_name(out, u->component);
        if (u->writes) sb_put(out, ", \"writes\": true");
        sb_put(out, ", \"every\": true}");
    }
    // What its queries read as the tick started (`previous`): every entity's, and no wait of the schedule's
    for (int i = 0; i < sys->previous_reads.count; i++) {
        sb_put(out, count++ ? ", " : ", \"access\": [");
        sb_put(out, "{\"name\": ");
        put_name(out, sys->previous_reads.items[i]);
        sb_put(out, ", \"every\": true, \"previous\": true}");
    }
    if (count) sb_put(out, "]");
    // Its filters: `with` and `without` a component, a scene, or ownership
    for (int pass = 0; pass < 2; pass++) {
        const param_mode mode = pass ? PARAM_WITHOUT : PARAM_WITH;
        int filters = 0;
        for (int i = 0; i < sys->params.count; i++) {
            const param *p = &sys->params.items[i];
            if (p->mode != mode) continue;
            sb_printf(out, filters++ ? ", " : ", \"%s\": [", pass ? "without" : "with");
            if (p->ownership) put_json_c(out, "ownership");
            else if (p->scene && p->scene_of) {
                sb scene = {0};
                sb_put(&scene, "scene ");
                put_decl_name(&scene, p->scene_of, "", NULL);
                put_json_text(out, scene.data, scene.len);
            } else if (p->type.decl) put_name(out, p->type.decl);
            else put_json_str(out, p->type_name);
        }
        if (filters) sb_put(out, "]");
    }
}

// Where it is in the tick: its stage, what it waits for and why, and what can run alongside it
static void put_schedule(sb *out, const decl *sys)
{
    sb_printf(out, ", \"stage\": %d", sys->stage);
    if (sys->waits.count) {
        sb_put(out, ", \"after\": [");
        for (int i = 0; i < sys->waits.count; i++) {
            const system_wait *w = &sys->waits.items[i];
            sb why = {0};
            describe_wait(sys, w, "", &why);
            if (w->through) {
                sb_put(&why, " (and through ");
                put_decl_name(&why, w->through, "", NULL);
                sb_put(&why, ")");
            }
            sb_put(out, i ? ", {\"name\": " : "{\"name\": ");
            put_name(out, w->on);
            sb_put(out, ", \"why\": ");
            put_json_text(out, why.data ? why.data : "", why.len);
            sb_put(out, "}");
        }
        sb_put(out, "]");
    }
    if (sys->waits_unlisted) sb_printf(out, ", \"afterMore\": %d", sys->waits_unlisted);
    put_names(out, "alongside", (const decl *const *)sys->alongside.items, sys->alongside.count);
    if (sys->alongside_count > sys->alongside.count) {
        sb_printf(out, ", \"alongsideMore\": %d", sys->alongside_count - sys->alongside.count);
    }
}

// What purrc declares in text of its own (builtins.h: Time.Scale, Storage's events) is in no file anyone can open: "" for it.
// An engine's copy of a shared file is said as the developer's
static bool put_file(sb *out, const decl *d)
{
    const bool own = strncmp(d->unit->src->path, "<purr", 5) == 0;
    char *copied = say_copy_of(d->unit->src->path);
    sb_put(out, ", \"file\": ");
    put_json_c(out, own ? "" : copied ? copied : d->unit->src->path);
    free(copied);
    return own;
}

// A command as Unity's C# has it: a method called `called` of the component `on`, or of its namespace with none; or why it
// has no such method
static void put_command(sb *out, const shared_api *api, const decl *d, const char *called, const char *on, const shared_no *no)
{
    sb_put(out, out->len && out->data[out->len - 1] != '[' ? ",\n  {\"name\": " : "\n  {\"name\": ");
    put_json_c(out, shared_whole_name(d));
    sb_put(out, ", \"called\": ");
    put_json_c(out, called);
    sb_put(out, on ? ", \"on\": " : ", \"space\": ");
    put_json_c(out, on ? on : str_to_cstr(d->unit->ns));
    if (no->why) {
        sb_put(out, ", \"says\": ");
        put_json_c(out, shared_said(d, no));
    } else sb_printf(out, ", \"needs\": %d", shared_values_needed(api, d));
    sb_put(out, "}");
}

void print_unity_helpers(const program *prog, sb *out)
{
    sb csharp = {0}, commands = {0};
    csharp_data_print(prog, &csharp, CSHARP_UNITY_HELPERS, NULL);
    sb_put(out, ", \"csharpHelpers\": ");
    put_json_c(out, csharp.data ? csharp.data : "");
    shared_api api = {0};
    shared_find(&api, prog, SHARED_CSHARP, NULL);
    sb_put(&commands, "[");
    for (int i = 0; i < api.all.count; i++) {
        const shared *s = &api.all.items[i];
        if (shared_is_command(s->d)) {
            const shared_no no = shared_no_entity(SHARED_CSHARP, s->d);
            if (!s->on.count) put_command(&commands, &api, s->d, s->called, NULL, &no);
            continue;
        }
        shared of = {.d = s->d, .space = s->space, .called = s->called}; // (`node` is Godot's name for it)
        shared_find_members(&api, &of);
        const char *on = shared_whole_name(s->d);
        for (int k = 0; k < of.members.count; k++) put_command(&commands, &api, of.members.items[k].of->d, of.members.items[k].called, on, &(shared_no){0});
        for (int k = 0; k < of.without.count; k++) put_command(&commands, &api, of.without.items[k].of, of.without.items[k].called, on, &of.without.items[k].no);
    }
    sb_printf(out, ", \"csharpCommands\": %s]", commands.data);
}

void print_outline(const program *prog, sb *out, const bool bindings, const char *helpers, shared_api *api, const shared_text *texts, const int text_count)
{
    sb_put(out, "{\"declarations\": [");
    int count = 0;
    lines_of lines = {0};
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        const char *kind = kind_of(d);
        if (bindings) {
            if (!d->unit || !d->unit->src || !d->unit->src->authored || d->is_operator || d->generic_of) continue;
            if (d->kind == DECL_GENERIC) kind = "function";
            if (d->kind == DECL_GENERIC_STRUCT) kind = "struct";
        }
        if (!kind || d->builtin || !d->unit || !d->unit->src || d->embed_tap || d->embed_own || d->build_owner || d == prog->startup_create || d->preparation_owner || d->is_object) continue; // An asset's or a constant's code is its own declaration's
        // A command is one declaration: what it's called with and what its code takes are both said of it. Another
        // package's override of its code is a handler of its own
        if (d->kind == DECL_SYSTEM && d->is_command && !d->override_name.len) continue;
        sb_put(out, count++ ? ",\n  {" : "\n  {");
        sb_printf(out, "\"kind\": \"%s\", \"name\": ", kind);
        if (bindings) put_json_str(out, d->qualified.len ? d->qualified : d->name);
        else put_name(out, d);
        const bool own = put_file(out, d);
        sb_printf(out, ", \"line\": %d, \"column\": %d", own ? 0 : diag_file_loc(d->at).line, own ? 0 : diag_file_loc(d->at).col);
        if (bindings && d->unit->src->package) {
            sb_put(out, ", \"package\": ");
            put_json_c(out, d->unit->src->package);
        }
        const shared *s = api ? shared_of(api, d) : NULL;
        if (s && !s->no.why) {
            sb_put(out, ", \"called\": ");
            put_json_c(out, s->called);
            if (s->node) {
                sb_put(out, ", \"node\": ");
                put_json_c(out, s->node);
            }
            for (int k = 0; k < s->members.count; k++) { // Its events and its commands, by what the language calls each
                sb_put(out, k ? ", " : ", \"members\": {");
                put_json_c(out, s->members.items[k].called);
                sb_put(out, ": ");
                put_json_c(out, shared_whole_name(s->members.items[k].of->d));
            }
            if (s->members.count) sb_put(out, "}");
        }
        if (bindings && (d->kind == DECL_GENERIC || d->kind == DECL_GENERIC_STRUCT)) sb_put(out, ", \"generic\": true");
        if (d->is_local) sb_put(out, ", \"local\": true");
        if (d->is_worker) sb_put(out, ", \"worker\": true");
        if (d->is_async) sb_put(out, ", \"async\": true");
        if (d->is_extern || d->extern_system) sb_put(out, ", \"extern\": true");
        put_doc(out, &lines, d->unit->src, d->at, false);
        switch (d->kind) {
        case DECL_FUNCTION:
            if (!bindings) break;
            sb_put(out, ", \"result\": ");
            put_json_c(out, d->return_type.kind == TY_VOID ? "void" : type_name(d->return_type));
            put_as(out, api, "resultAs", d->return_type);
            if (d->fails.kind != TY_VOID && d->fails.kind != TY_ERROR) sb_put(out, ", \"fails\": true");
            sb_put(out, ", \"params\": [");
            for (int k = 0; k < d->params.count; k++) {
                const param *p = &d->params.items[k];
                sb_put(out, k ? ", {\"name\": " : "{\"name\": ");
                put_json_str(out, p->name);
                sb_put(out, ", \"type\": ");
                put_json_c(out, type_name(p->type));
                put_as(out, api, "as", p->type);
                sb_printf(out, ", \"line\": %d, \"column\": %d", diag_file_loc(p->at).line, diag_file_loc(p->at).col);
                if (p->mode == PARAM_MUT || p->is_out) sb_put(out, ", \"mut\": true");
                if (p->default_text.len) sb_put(out, ", \"default\": true");
                sb_put(out, "}");
            }
            sb_put(out, "]");
            break;
        case DECL_ALIAS:
            sb_put(out, ", \"type\": ");
            put_json_c(out, type_name(d->alias_type));
            break;
        case DECL_COMPONENT:
        case DECL_SINGLETON:
        case DECL_STRUCT:
        case DECL_INPUT:
            put_fields(out, &lines, d, bindings, api);
            if (bindings && (d->methods.count || d->generic_methods.count)) {
                int methods = 0;
                for (int k = 0; k < d->methods.count + d->generic_methods.count; k++) {
                    const decl *m = k < d->methods.count ? d->methods.items[k] : d->generic_methods.items[k - d->methods.count];
                    if (m->builtin || m->generic_of || m->is_operator) continue;
                    sb_put(out, methods++ ? ", " : ", \"methods\": [");
                    put_json_str(out, m->name);
                }
                if (methods) sb_put(out, "]");
            }
            if (d->preparation) {
                sb_printf(out, ", \"preparation\": {\"line\": %d", diag_file_loc(d->preparation->at).line);
                put_access(out, d->preparation);
                sb_put(out, "}");
            }
            break;
        case DECL_EVENT:
            put_fields(out, &lines, d, bindings, api);
            if (d->is_command) { // Its code, which is the one handler it has
                if (d->handlers.count && d->handlers.items[0]->per_entity) sb_put(out, ", \"perEntity\": true");
                if (d->handlers.count) put_access(out, d->handlers.items[0]);
                break;
            }
            put_names(out, "handlers", (const decl *const *)d->handlers.items, d->handlers.count);
            put_names(out, "localHandlers", (const decl *const *)d->listeners.items, d->listeners.count);
            break;
        case DECL_ENUM:
            // What it's stored as, where that's not an int (`enum Voxel : byte`): its bytes
            if (d->width == 1 || d->width == 2) sb_printf(out, ", \"size\": %d", d->width);
            if (d->is_flags) sb_put(out, ", \"flags\": true"); // `flags enum`: a value is any of its members together
            if (d->members.count) {
                sb_put(out, ", \"members\": [");
                for (int k = 0; k < d->members.count; k++) {
                    if (k) sb_put(out, ", ");
                    put_json_str(out, d->members.items[k].name);
                }
                sb_put(out, "]");
                if (bindings) {
                    sb_put(out, ", \"values\": [");
                    for (int k = 0; k < d->members.count; k++) {
                        sb_printf(out, "%s%lld", k ? ", " : "", (long long)d->members.items[k].number);
                    }
                    sb_put(out, "]");
                }
                // Their docs, where one has any: "" for none
                sb docs = {0};
                bool any = false;
                for (int k = 0; k < d->members.count; k++) {
                    sb one = {0};
                    put_doc(&one, &lines, d->unit->src, d->members.items[k].at, true);
                    any = any || one.len;
                    sb_put(&docs, k ? ", " : "");
                    // put_doc wrote `, "doc": "..."`: its text alone
                    sb_put(&docs, one.len ? one.data + 9 : "\"\"");
                }
                if (any) sb_printf(out, ", \"memberDocs\": [%s]", docs.data);
            }
            break;
        case DECL_SYSTEM:
            if (!d->is_view && !d->is_filter && !d->is_handler) sb_put(out, d->per_entity ? ", \"perEntity\": true" : ", \"perEntity\": false");
            else if (d->per_entity) sb_put(out, ", \"perEntity\": true");
            if (d->is_handler && d->event) {
                sb_put(out, ", \"event\": ");
                put_name(out, d->event);
            }
            put_access(out, d);
            if (d->stage > 0 && !d->is_view && !d->is_filter) put_schedule(out, d); // Views have waits among themselves too, for the measured schedule alone
            break;
        default:
            break;
        }
        sb_put(out, "}");
    }
    sb_put(out, count ? "\n]" : "]");
    shared_lefts without = {0};
    if (api) shared_left_out(api, &without);
    for (int i = 0; i < without.count; i++) {
        const shared_left *left = &without.items[i];
        sb_put(out, i ? ",\n  {\"name\": " : ", \"without\": [\n  {\"name\": ");
        put_json_c(out, left->name);
        sb_put(out, ", \"says\": ");
        put_json_c(out, left->says);
        sb_put(out, ", \"fix\": ");
        put_json_c(out, left->fix);
        put_file(out, left->d);
        const loc at = diag_file_loc(left->at);
        sb_printf(out, ", \"line\": %d, \"column\": %d}%s", at.line, at.col, i + 1 < without.count ? "" : "\n]");
    }
    if (helpers) sb_put(out, helpers);
    if (bindings) sb_put(out, ", \"files\": ["); // Also where the host's code has nothing of them
    for (int i = 0; i < text_count; i++) {
        sb_put(out, i ? ",\n  {\"path\": " : "\n  {\"path\": ");
        put_json_c(out, texts[i].path);
        sb_put(out, ", \"text\": ");
        put_json_c(out, texts[i].text);
        sb_put(out, i + 1 < text_count ? "}" : "}\n");
    }
    if (bindings) sb_put(out, "]");
    sb_put(out, "}\n");
    free(lines.starts);
}

// The paths of the files `files` are (each a loc.file), in the files' own order whatever order they were met in
static void put_files(sb *out, const int *files, const int count)
{
    int last = -1;
    for (int written = 0; written < count; written++) {
        int next = -1;
        for (int i = 0; i < count; i++) {
            if (files[i] > last && (next < 0 || files[i] < next)) next = files[i];
        }
        if (written) sb_put(out, ", ");
        put_json_c(out, diag_source(next)->path);
        last = next;
    }
}

// What the game's code does with the local fields of the match's components and singletons: each one that some
// code reads or writes, in the order they're declared, with the files whose code reads it and those whose code
// writes it, as the paths the compiler was given. The checker says it as it meets each use (field.local_readers,
// field.local_writers), of all the game's code: views, local handlers, local tasks and the functions they pass a
// component to. A field none of it names isn't listed.
//
// It's for game code that isn't Purr's: a Unity project's C# classes are components here, their `[Local]` fields
// local fields, and Unity's own C# writes and reads them outside the simulation. Whether such a write is worth
// sending, and whether a read must be given the simulation's value, is what this says (`purr unity` writes it
// beside the outline, as local-uses.json). By file, because the reader already knows what one
// of the files does (a class's own C#, lowered) from a compile later than this one.
void print_local_uses(const program *prog, sb *out)
{
    sb_put(out, "{\"localFields\": [");
    int count = 0;
    for (int i = 0; i < prog->local_parts.count; i++) {
        const decl *part = prog->local_parts.items[i];
        if (!part->part_of) continue;
        for (int k = 0; k < part->fields.count; k++) {
            const field *f = &part->fields.items[k];
            if (!f->local_readers.count && !f->local_writers.count) continue;
            sb_put(out, count++ ? ",\n  {\"of\": " : "\n  {\"of\": ");
            put_name(out, part->part_of);
            sb_put(out, ", \"field\": ");
            put_json_str(out, f->name);
            sb_put(out, ", \"reads\": [");
            put_files(out, f->local_readers.items, f->local_readers.count);
            sb_put(out, "], \"writes\": [");
            put_files(out, f->local_writers.items, f->local_writers.count);
            sb_put(out, "]}");
        }
    }
    sb_put(out, count ? "\n]}\n" : "]}\n");
}
