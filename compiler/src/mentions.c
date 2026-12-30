#include "mentions.h"

#include <stdio.h>
#include <string.h>

#include "find.h"
#include "purity.h"
#include "types.h"

// Which types of objects stay plain values: see mentions.h, which has the list this goes by.
//
// `each_in` goes to every expression and every statement of the game's code once, and to what is around one before it. What
// is around it says that it's on the list, or why it isn't (`say`). An expression that nothing said that of puts its type in
// the store, so whatever this file has never heard of does.

typedef struct finder {
    const program *prog;
    stored_types *found;
    bool *says;       // Which files are of a language with objects
    int files;
    bool all;         // No file says, so all are, for the tests
    const decl *code; // The function gone through
    const void **keys; // What was said of an expression, by its address
    mention *said;
    int count, room;
} finder;

// ---------------------------------------------------------------------------
// Types

static type unwrapped(type t)
{
    while (t.decl && (t.kind == TY_OPTIONAL || t.kind == TY_FAILABLE || (t.kind == TY_STRUCT && t.decl->optional_of))) t = t.decl->fields.items[0].type;
    return t;
}

static bool is_plain(const finder *f, const decl *d)
{
    for (int i = 0; i < f->found->plain.count; i++) if (f->found->plain.items[i] == d) return true;
    return false;
}

static bool of_objects(const finder *f, const loc at) { return f->all || (at.file < f->files && f->says[at.file]); }

// Whether what has the type is an object: each list, map, set, grid and array, and each class the game declares
static bool is_object(const finder *f, const type t)
{
    if (t.kind == TY_LIST || t.kind == TY_MAP || t.kind == TY_SET || t.kind == TY_GRID || t.kind == TY_ARRAY) return !is_plain(f, t.decl);
    if (t.kind != TY_STRUCT || t.decl->builtin || t.decl->query_row || t.decl->task_handle || t.decl->callable || t.decl->asset_ref_of) return false;
    for (int i = 0; i < f->prog->maps.count; i++) if (f->prog->maps.items[i]->entry == t.decl) return false; // (What a foreach over a map gives)
    return of_objects(f, t.decl->at) && !is_plain(f, t.decl);
}

static bool is_component(const type t) { return t.kind == TY_COMPONENT || t.kind == TY_SINGLETON; }

// (`List<Entity>` for a `List<Entity<Unit>>` too)
static const char *name_of(const type t) { return type_name((type){t.kind, t.decl}); }

static void in_store(finder *f, const type t, const mention why, const loc at)
{
    stored_type *one = NULL;
    for (int i = 0; i < f->found->types.count && !one; i++) if (f->found->types.items[i].decl == t.decl) one = &f->found->types.items[i];
    if (!one) {
        const stored_type first = {.decl = t.decl, .name = str_to_cstr(str_from(name_of(t))), .at = at};
        vec_push(f->found->types, first);
        one = &f->found->types.items[f->found->types.count - 1];
    }
    one->ways |= 1u << why;
}

// Something else has it too, or may: the type is in the store, or, of a plain value, those of the objects in it
static void store(finder *f, const type of, const mention why, const loc at)
{
    const type t = unwrapped(of);
    if (!t.decl || t.decl->query_row) return; // (A query's row only names components)
    if (is_component(t) && !t.decl->generic_of && !of_objects(f, t.decl->at)) return; // (A package's: it holds values)
    if (is_object(f, t)) in_store(f, t, why, at);
    else if (t.kind == TY_STRUCT || is_component(t) || t.kind == TY_EVENT || t.kind == TY_INPUT) {
        for (int i = 0; i < t.decl->fields.count; i++) store(f, t.decl->fields.items[i].type, why, at);
    }
}

// ---------------------------------------------------------------------------
// What was said of an expression by what is around it

static size_t slot_of(const finder *f, const void *e)
{
    size_t at = (((size_t)e >> 4) * 0x9E3779B97F4A7C15ull >> 20) & (size_t)(f->room - 1);
    while (f->keys[at] && f->keys[at] != e) at = (at + 1) & (size_t)(f->room - 1);
    return at;
}

static void say(finder *f, const expr *e, const mention what)
{
    if (!e) return;
    if (f->count * 2 >= f->room) {
        const finder old = *f;
        f->room = old.room ? old.room * 2 : 1024;
        f->keys = arena_alloc((size_t)f->room * sizeof *f->keys);
        f->said = arena_alloc((size_t)f->room * sizeof *f->said);
        for (int i = 0; i < old.room; i++) {
            if (!old.keys[i]) continue;
            const size_t at = slot_of(f, old.keys[i]);
            f->keys[at] = old.keys[i];
            f->said[at] = old.said[i];
        }
    }
    const size_t at = slot_of(f, e);
    if (!f->keys[at]) f->count++;
    f->keys[at] = e;
    f->said[at] = what;
}

static mention said_of(const finder *f, const expr *e)
{
    const size_t at = f->room ? slot_of(f, e) : 0;
    return f->room && f->keys[at] ? f->said[at] : M_OTHER;
}

// 1. Made there and then, so nothing else has it
static bool is_made(const expr *e)
{
    return !e->copied && (e->kind == E_LIST || e->kind == E_LITERAL || e->kind == E_NULL || e->kind == E_DEFAULT || (e->kind == E_CALL && e->call == CALL_NEW_GRID));
}

static void made(finder *f, const expr *e, const mention otherwise) { if (e) say(f, e, is_made(e) ? M_FINE : otherwise); }

// 2. A path that starts at a component: `c.bag[i].item`, and in the component's own code `bag[i].item`
static bool is_path(const finder *f, const expr *e)
{
    for (; e && !e->copied; e = e->kind == E_MEMBER || e->kind == E_INDEX ? e->object : e->lhs) {
        if (is_component(e->type)) return true;
        if (e->kind == E_NAME) return e->bind == BIND_FIELD && f->code && f->code->owner && f->code->owner->kind != DECL_STRUCT && f->code->owner->kind != DECL_INPUT;
        if ((e->kind != E_MEMBER && e->kind != E_INDEX && e->kind != E_DEFAULTED && e->kind != E_TRY) || e->property || e->data_field) return false;
    }
    return false;
}

static void path(finder *f, const expr *e) { if (e) say(f, e, is_path(f, e) ? M_FINE : M_ELSEWHERE); }

// ...or what one of these is called on: they give nothing but an element, and keep nothing but what is made for them
static bool is_named(const expr *e)
{
    static const char *const of_lists[] = {"Add", "Insert", "Remove", "RemoveAt", "Clear", "Resize", "Contains", "IndexOf", NULL};
    static const char *const of_maps[] = {"Add", "Has", "Get", "TryGet", "Remove", "Clear", NULL};
    const char *const *all = e->call == CALL_LIST ? of_lists : e->call == CALL_MAP ? of_maps : NULL;
    for (; all && *all; all++) if (str_eq_c(e->name, *all)) return true;
    return false;
}

// ---------------------------------------------------------------------------
// 3. What runs in the middle of a statement

// Whether other code runs there, or a list, a map or a number is changed. `whole` is all that the statement works out
static bool runs(const expr *e, const void *whole)
{
    if (e->method || e->property || e->lambda || e->block || e->kind == E_AWAIT || e->kind == E_BLOCK) return true;
    if (e->kind != E_CALL && e->kind != E_METHOD) return e->kind == E_STEP && e != whole;
    switch ((int)e->call) {
    case CALL_LIST: return e != whole && !str_eq_c(e->name, "Contains") && !str_eq_c(e->name, "IndexOf");
    case CALL_MAP: return e != whole && !str_eq_c(e->name, "Has") && !str_eq_c(e->name, "Get") && !str_eq_c(e->name, "TryGet");
    // These work something out, or note what the tick does once this code has run
    case CALL_CONSTRUCT: case CALL_ENUM_COUNT: case CALL_ENUM_VALUES: case CALL_BUILTIN: case CALL_TEXT: case CALL_RANDOM: case CALL_ROLL:
    case CALL_WORLD: case CALL_EXISTS: case CALL_TRANSFORM: case CALL_SCENE_OF: case CALL_NEW_GRID: case CALL_EXPECTED:
    case CALL_SPAWN: case CALL_ADD: case CALL_REMOVE: case CALL_DESTROY: case CALL_PARENT: case CALL_SEND:
        return false;
    }
    return true;
}

static void run_over(const expr *e, void *with)
{
    if (!is_made(e) && !is_component(e->type) && !names_no_value(e)) store(with, e->type, M_CALL, e->at);
}

static void no_stmt(const stmt *s, void *with) { (void)s, (void)with; }

// What one statement works out by itself: `what`, and not the statements in it
static void at_once(finder *f, const expr *const *what, const int count, bool running)
{
    const expr *whole = NULL;
    for (int i = 0, some = 0; i < count; i++) if (what[i]) whole = some++ ? NULL : what[i];
    for (int i = 0; i < count; i++) running |= find_in_expr(what[i], runs, whole) != NULL;
    for (int i = 0; running && i < count; i++) each_in_expr(what[i], &(each_in){run_over, no_stmt, f});
}

// ---------------------------------------------------------------------------
// The code

static void see_stmt(const stmt *s, void *with);

// Code that can't change a component it's handed has a copy of it
static void see_call(finder *f, const decl *d, const loc at)
{
    for (int i = 0; i < d->params.count; i++) {
        const param *p = &d->params.items[i];
        if (is_component(p->type) && p->mode != PARAM_MUT) store(f, p->type, M_ARGUMENT, at);
    }
    if (d->owner && (d->owner->kind == DECL_COMPONENT || d->owner->kind == DECL_SINGLETON) && !d->is_mut_method) store(f, (type){TY_COMPONENT, d->owner}, M_METHOD, at);
}

static void see_expr(const expr *e, void *with)
{
    finder *const f = with;
    const type t = unwrapped(e->type);
    if (t.decl && said_of(f, e) != M_FINE && !names_no_value(e)) {
        store(f, t, said_of(f, e), e->at);
        for (int i = 0; e->copied && i < t.decl->fields.count; i++) store(f, t.decl->fields.items[i].type, M_COPIED, e->at);
    }
    if (e->method) see_call(f, e->method, e->at);
    if (e->property && e->property->get) see_call(f, e->property->get, e->at);
    for (int i = 0; e->prefab && i < e->prefab->entities.count; i++) each_in_expr(e->prefab->entities.items[i].spawn, &(each_in){see_expr, see_stmt, f});
    for (int i = 0; i < e->lambda_params.count; i++) store(f, e->lambda_params.items[i].type, M_PARAMETER, e->at);
    switch ((int)e->kind) {
    case E_MEMBER: case E_INDEX:
        path(f, e->object);
        return;
    case E_DEFAULTED: case E_TRY: // The same object
        say(f, e->lhs, said_of(f, e));
        return;
    case E_BINARY:
        if (e->lhs->kind == E_NULL || e->rhs->kind == E_NULL) say(f, e->lhs, M_COMPARED), say(f, e->rhs, M_COMPARED);
        return;
    case E_LIST:
        for (int i = 0; i < e->args.count && !e->sized; i++) if (!e->entries || i % 2) made(f, e->args.items[i], M_KEPT); // (Not a key)
        return;
    case E_LITERAL:
        for (int i = 0; i < e->inits.count; i++) made(f, e->inits.items[i].value, M_KEPT);
        return;
    case E_CALL: case E_METHOD:
        break;
    default:
        return;
    }
    if (e->object && is_named(e)) path(f, e->object);
    else say(f, e->object, e->object && is_component(e->object->type) ? M_FINE : M_METHOD);
    const bool keeps = e->call == CALL_SPAWN || e->call == CALL_ADD || e->call == CALL_SEND || e->call == CALL_WORLD || e->call == CALL_LOAD
        || (e->call == CALL_LIST && (str_eq_c(e->name, "Add") || str_eq_c(e->name, "Insert")));
    for (int i = 0; i < e->args.count; i++) {
        const expr *a = e->args.items[i];
        if (is_component(a->type) && (e->method || e->block)) say(f, a, M_FINE); // (`see_call`, and the name an Edit's block has for it)
        else if (keeps) made(f, a, M_KEPT);
        else say(f, a, M_ARGUMENT);
    }
}

static void see_stmt(const stmt *s, void *with)
{
    finder *const f = with;
    const expr *const what[] = {s->cond, s->value, s->target, s->property_set, s->by, s->offset};
    const bool edits = s->kind == S_EXPR && s->value->call == CALL_WORLD && s->value->block; // (Its block is statements of their own)
    if (edits) at_once(f, (const expr *const *)s->value->args.items, s->value->args.count, false);
    else at_once(f, what, 6, s->operator_decl);
    switch ((int)s->kind) {
    case S_VAR:
        store(f, s->type, M_LOCAL, s->at);
        say(f, s->value, M_LOCAL);
        return;
    case S_FOREACH: case S_PARALLEL:
        if (!s->query) store(f, s->type, M_LOOP, s->at);
        say(f, s->value, M_LOOP);
        return;
    case S_RETURN:
        say(f, s->value, M_RESULT);
        return;
    case S_ASSIGN:
        if (s->op != T_ASSIGN || s->property_set) return;
        path(f, s->target);
        made(f, s->value, M_KEPT);
        return;
    }
}

static void see(finder *f, const decl *code, const expr *value, const stmt *body)
{
    f->code = code;
    const each_in all = {see_expr, see_stmt, f};
    if (value) made(f, value, M_KEPT);
    each_in_expr(value, &all);
    each_in_stmt(body, &all);
}

static void see_code(finder *f, const decl *d, const stmt *body)
{
    if (!body || !of_objects(f, d->at) || (d->kind == DECL_METHOD && !d->body_checked)) return; // (Nothing calls that one)
    see(f, d, NULL, body);
    for (int i = 0; i < d->params.count; i++) if (!is_component(d->params.items[i].type)) store(f, d->params.items[i].type, M_PARAMETER, d->params.items[i].at);
    store(f, d->return_type, M_RESULT, d->at);
    if (d->owner && d->owner->kind == DECL_STRUCT) store(f, (type){TY_STRUCT, d->owner}, M_METHOD, d->at);
}

static void see_decl(finder *f, const decl *d)
{
    if (d->kind == DECL_FUNCTION || d->kind == DECL_SYSTEM) see_code(f, d, d->body);
    if (d->kind == DECL_INPUT) see_code(f, d, d->body), see_code(f, d, d->sanitize), see_code(f, d, d->extrapolate);
    for (int i = 0; i < d->methods.count; i++) {
        const decl *m = d->methods.items[i];
        see_code(f, m, m->body);
        if (m->placement_method) see_code(f, m->placement_method, m->placement_method->body);
    }
    for (int i = 0; d->prefab_checked && i < d->prefab_checked->entities.count; i++) see(f, NULL, d->prefab_checked->entities.items[i].spawn, NULL);
    if (!of_objects(f, d->at)) return;
    see(f, NULL, d->value, NULL);
    for (int i = 0; i < d->fields.count; i++) see(f, NULL, d->fields.items[i].default_value, NULL);
    for (int i = 0; i < d->data_rows.count; i++) see(f, NULL, d->data_rows.items[i]->value, NULL);
}

// ---------------------------------------------------------------------------
// Which files are of a language with objects, and what is a plain value in it

// `// plain values: Row,Cell`, the last line of Purr a front end wrote from such a language. NULL without one
static const char *plain_line(const source *src)
{
    static const char says[] = "// plain values:";
    if (!src || !src->text) return NULL;
    size_t end = src->len;
    while (end && (src->text[end - 1] == '\n' || src->text[end - 1] == '\r' || src->text[end - 1] == ' ')) end--;
    size_t at = end;
    while (at && src->text[at - 1] != '\n') at--;
    if (end - at < sizeof says - 1 || memcmp(src->text + at, says, sizeof says - 1) != 0) return NULL;
    at += sizeof says - 1;
    while (at < end && src->text[at] == ' ') at++;
    char *names = arena_alloc(end - at + 1);
    memcpy(names, src->text + at, end - at);
    return names;
}

static void read_plain(finder *f, const char *names)
{
    const program *const prog = f->prog;
    while (names && *names) {
        const char *end = strchr(names, ',');
        const int len = end ? (int)(end - names) : (int)strlen(names);
        for (int i = 0; i < prog->decls.count; i++) {
            const decl *d = prog->decls.items[i];
            if (d->kind != DECL_STRUCT) continue;
            const str name = d->generic_of ? d->generic_of->name : d->name;
            const char *whole = type_name((type){TY_STRUCT, (decl *)d}); // With its package's name: Godot.Rect2
            if ((name.len == len && memcmp(name.ptr, names, (size_t)len) == 0) || ((int)strlen(whole) == len && memcmp(whole, names, (size_t)len) == 0)) vec_push(f->found->plain, d);
        }
        for (int i = 0; len > 6 && memcmp(names, "List<", 5) == 0 && i < prog->lists.count; i++) { // C#'s events
            const type in = prog->lists.items[i]->fields.items[0].type;
            if (in.decl && in.decl->name.len == len - 6 && memcmp(in.decl->name.ptr, names + 5, (size_t)len - 6) == 0) vec_push(f->found->plain, prog->lists.items[i]);
        }
        names = end ? end + 1 : NULL;
    }
}

// ---------------------------------------------------------------------------
// What it found

static const char *const words[M_COUNT] = {"fine", "local", "loop", "parameter", "result", "argument", "method", "kept", "compared", "copied", "elsewhere", "call", "other"};

static void write_out(const finder *f, const char *to)
{
    FILE *file = strcmp(to, "-") == 0 ? stdout : fopen(to, "wb");
    if (!file) {
        diag_error((loc){0}, "can't write '%s'", to);
        return;
    }
    for (int i = 0; i < f->found->types.count; i++) {
        const stored_type *one = &f->found->types.items[i];
        const source *src = diag_source(one->at.file);
        fprintf(file, "%s\t%s:%d\t", one->name, src && src->path ? src->path : "", one->at.line);
        for (int k = 0, any = 0; k < M_COUNT; k++) if (one->ways >> k & 1) fprintf(file, "%s%s", any++ ? "," : "", words[k]);
        fprintf(file, "\n");
    }
    if (file != stdout) fclose(file);
}

bool type_stored(const stored_types *found, const type of)
{
    const type t = unwrapped(of);
    for (int i = 0; found && t.decl && i < found->types.count; i++) if (strcmp(found->types.items[i].name, name_of(t)) == 0) return true;
    return false;
}

void settle_mentions(program *prog)
{
    finder all = {.prog = prog, .found = NEW(stored_types), .files = diag_source_count(), .all = true}, *const f = &all;
    f->says = arena_alloc((size_t)(f->files + 1) * sizeof *f->says);
    for (int i = 0; i < f->files; i++) {
        const char *plain = plain_line(diag_source(i));
        f->says[i] = plain != NULL;
        f->all &= !plain;
        read_plain(f, plain);
    }
    read_plain(f, prog->sharing->values);
    for (int i = 0; i < prog->decls.count; i++) see_decl(f, prog->decls.items[i]);
    for (int i = 0; i < prog->local_parts.count; i++) see_decl(f, prog->local_parts.items[i]);
    prog->stored = f->found;
    diag_phase("finding how objects are mentioned");
    if (prog->sharing->out) write_out(f, prog->sharing->out);
}
