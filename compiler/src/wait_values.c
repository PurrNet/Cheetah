#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "purity.h"
#include "types.h"
#include "wait_values.h"

// Where the values a waiting task holds come from: see wait_values.h.
//
// A value is followed from where the match keeps it (a component's field, a player's input) to the locals, arguments,
// results and payloads it goes into, through all the match's code, until nothing changes. What a condition decides
// comes from what the condition does. It goes by variable, not by when: a local that ever holds a hidden value is taken
// to hold it always. Anything this file doesn't know is taken for something some player may lack, so a construct added
// to the language later only keeps the waits it's in from being told, until it's listed here.
//
// Two things end it. A value put in a component or a singleton is that one's from then on: whoever sees it sees what is
// in it. And that a task waits, and until when, is told to those who see its object, so code after a wait isn't said to
// come from what decided it: a loop that waits says nothing of its condition.
//
// "Own" is by the entity the code runs for. A function has none of its own: it is about the one its component
// parameters are of (its subject), and a parameter that names that entity at every call is as good as `this`.

typedef struct var {
    const void *key;
    value_from from;
    int depth;     // A local: how many conditions its declaration is under (code_ctx.under)
    bool not_this; // Something it's given isn't the entity its code runs for, or its function's subject
    bool reached;  // A function: some code of the match calls or starts it
} var;

typedef struct heard_await {
    const expr *await;
    const void **reads; // The variables read after it, by address
    int count;
} heard_await;

struct wait_values {
    const program *prog;
    var *vars;
    uint32_t mask, count;
    value_from c_state; // What code written in C was handed: all it gives back can come from it
    bool groups;        // Some entity can be hidden whole
    bool changed;
    VEC(const decl *) called;   // The functions to go through this time
    VEC(const decl *) unseen;   // Those with no call this sees: their arguments can be anything
    VEC(heard_await) awaits;    // By address
};

typedef struct code_loop {
    const stmt *loop;
    int depth;
    bool waits;
} code_loop;

typedef struct code_ctx {
    wait_values *w;
    const decl *code;
    bool plain;            // A function that isn't a task: what it's handed is its caller's to say
    VEC(value_from) under; // The conditions the code being gone through is under, outermost first
    value_from all;        // Everything the statement being gone through works out
    VEC(code_loop) loops;
} code_ctx;

static const value_from public_value = {0};
static const value_from unknown_value = {.other = true};

static bool mask_empty(const comp_mask m) { return mask_subset(m, mask_none()); }

static value_from join(const value_from a, const value_from b)
{
    return (value_from){mask_or(a.own, b.own), a.row || b.row, a.other || b.other, a.args || b.args};
}

static bool adds_nothing(const value_from to, const value_from v)
{
    return mask_subset(v.own, to.own) && (to.row || !v.row) && (to.other || !v.other) && (to.args || !v.args);
}

// As another entity's code has it: a hidden component of the one it comes from is none that entity has
static value_from across(value_from v)
{
    if (!mask_empty(v.own)) v.other = true;
    v.own = mask_none();
    return v;
}

// ---------------------------------------------------------------------------
// What each variable, function and event can hold

static uint32_t place_in(const uint32_t mask, const void *key) { return ((uint32_t)((uintptr_t)key >> 2) * 2654435761u >> 7) & mask; }

static var *find_var(wait_values *w, const void *key)
{
    if (!w->mask || (w->count + 1) * 2 > w->mask) {
        const uint32_t was = w->mask ? w->mask + 1 : 0, cap = was ? was * 2 : 1024;
        const var *old = w->vars;
        w->vars = arena_alloc(sizeof *w->vars * cap);
        w->mask = cap - 1;
        for (uint32_t i = 0; i < was; i++) {
            if (!old[i].key) continue;
            uint32_t at = place_in(w->mask, old[i].key);
            while (w->vars[at].key) at = (at + 1) & w->mask;
            w->vars[at] = old[i];
        }
    }
    uint32_t at = place_in(w->mask, key);
    while (w->vars[at].key && w->vars[at].key != key) at = (at + 1) & w->mask;
    if (!w->vars[at].key) {
        w->vars[at].key = key;
        w->count++;
    }
    return &w->vars[at];
}

static const var *known_var(const wait_values *w, const void *key)
{
    if (!w->mask) return NULL;
    uint32_t at = place_in(w->mask, key);
    while (w->vars[at].key && w->vars[at].key != key) at = (at + 1) & w->mask;
    return w->vars[at].key ? &w->vars[at] : NULL;
}

static value_from held(const wait_values *w, const void *key)
{
    const var *v = known_var(w, key);
    return v ? v->from : public_value;
}

static void put(wait_values *w, const void *key, const value_from from)
{
    var *v = find_var(w, key);
    if (adds_nothing(v->from, from)) return;
    v->from = join(v->from, from);
    w->changed = true;
}

static void put_not_this(wait_values *w, const void *key)
{
    var *v = find_var(w, key);
    if (v->not_this) return;
    v->not_this = true;
    w->changed = true;
}

// Keys beside a node's own, each a place in it. What a function is handed is by its declaration; this is what it gives
// back, in its result and in what it's handed to change
static const void *given_back(const decl *fn) { return &fn->result; }
// Whether `this`, in a function, is another entity than its subject at some call
static const void *this_moved(const decl *fn) { return &fn->params; }
// What decides how often a loop goes round
static const void *decided(const stmt *loop) { return &loop->then_stmt; }
// Everything a statement works out
static const void *worked_out(const stmt *s) { return &s->at; }

// ---------------------------------------------------------------------------
// What the match's code reads

// A name that is no variable: Math, a type, a namespace
static bool outside_name(const expr *e)
{
    return !e || (e->kind == E_NAME && (e->bind == BIND_NONE || e->bind == BIND_TYPE || e->bind == BIND_NAMESPACE));
}

// The names whose functions only work a value out of their arguments (as pure_owner in purity.c), and Debug, which
// gives none
static bool only_works_out(const str name)
{
    if (str_eq_c(name, "Math") || str_eq_c(name, "Path") || str_eq_c(name, "string") || str_eq_c(name, "Debug")) return true;
    type t;
    if (!builtin_type_named(name, &t)) return false;
    return type_dim(t) > 0 || matrix_dim(t) > 0 || t.kind == TY_QUATERNION || t.kind == TY_COLOR || t.kind == TY_RECT
        || t.kind == TY_BOOL || t.kind == TY_LONG || t.kind == TY_CHAR || t.kind == TY_STRING;
}

static bool plain_function(const decl *d)
{
    return (d->kind == DECL_FUNCTION || d->kind == DECL_METHOD) && !d->is_async && !d->is_worker;
}

// Whether a parameter is a value of the code's own: a function's, or a copy of what an async function was started with
static bool is_variable(const code_ctx *c, const param *p)
{
    if (p->edit) return false; // Its entity's component itself
    return c->plain || (c->code->kind != DECL_SYSTEM && !p->task_ref);
}

// Whether an expression names the entity the code runs for, or a component of it
static bool names_this(const code_ctx *c, const expr *e)
{
    if (!e) return false;
    if (e->kind == E_THIS) {
        const var *moved = c->plain ? known_var(c->w, this_moved(c->code)) : NULL;
        return !moved || !moved->not_this;
    }
    if (e->kind == E_CALL && e->call == CALL_CONSTRUCT && e->ctor == CTOR_ENTITY_OF && e->args.count == 1) return names_this(c, e->args.items[0]);
    if (e->kind != E_NAME) return false;
    if (e->bind == BIND_LOCAL && e->local) {
        const var *v = known_var(c->w, e->local);
        return e->type.kind == TY_ENTITY && !(v && v->not_this);
    }
    if (e->bind != BIND_PARAM || !e->param) return false;
    const param *p = e->param;
    if (p->edit) return names_this(c, p->edit->args.items[0]);
    if (!is_variable(c, p)) return p->type.kind == TY_COMPONENT && !p->query_source;
    if (p->type.kind != TY_ENTITY && !(c->plain && p->type.kind == TY_COMPONENT)) return false;
    const var *v = known_var(c->w, p);
    return !(v && v->not_this);
}

// What a component of an entity shows, or that the entity has it
static value_from of_component(const wait_values *w, const decl *component, const bool own)
{
    value_from v = {0};
    if (!component || component->is_local) return unknown_value; // This machine's own
    if (component->kind != DECL_COMPONENT || component->index < 0) return v; // Every player has the singletons
    if (own) {
        if (component->visibility_optional) v.own = mask_bit(component->index);
    } else {
        v.other = component->visibility_optional;
        v.row = w->groups;
    }
    return v;
}

static value_from of_mask(const wait_values *w, const comp_mask mask)
{
    value_from v = {.row = w->groups};
    for (int i = 0; i < w->prog->components.count; i++) {
        if (mask_has(mask, i)) v = join(v, of_component(w, w->prog->components.items[i], false));
    }
    return v;
}

// Which entities scene filters take: what's loaded says it, by the component a scene is
static value_from of_scenes(const wait_values *w, const scene_filters *scenes)
{
    value_from v = {.row = w->groups};
    for (int i = 0; i < scenes->in.count; i++) v = join(v, of_component(w, scenes->in.items[i], false));
    for (int i = 0; i < scenes->out.count; i++) v = join(v, of_component(w, scenes->out.items[i], false));
    return v;
}

// Which rows a query has: the entities there are with what it asks
static value_from of_query(const wait_values *w, const param *query)
{
    value_from v = join(of_mask(w, mask_or(query->query_need_mask, query->query_without_mask)), of_scenes(w, &query->query_scenes));
    for (int i = 0; i < query->query.count; i++) {
        const param *part = &query->query.items[i];
        if (part->type.kind == TY_COMPONENT) v = join(v, of_component(w, part->type.decl, false));
    }
    if (query->query_local) v.other = true;
    return v;
}

// ---------------------------------------------------------------------------
// The code

static value_from ev(code_ctx *c, const expr *e);
static void walk(code_ctx *c, const stmt *s);

// What decides whether the code being gone through runs, of what's decided inside `depth` conditions
static value_from decides(const code_ctx *c, const int depth)
{
    value_from v = public_value;
    for (int i = depth; i < c->under.count; i++) v = join(v, c->under.items[i]);
    return v;
}

static void declare(code_ctx *c, const stmt *local) { find_var(c->w, local)->depth = c->under.count; }

// A value with what the function's callers hand it in place of `args`
static value_from handed(const code_ctx *c, value_from v)
{
    if (!v.args) return v;
    v.args = false;
    return join(v, held(c->w, c->code));
}

static value_from of_param(code_ctx *c, const param *p)
{
    wait_values *const w = c->w;
    if (p->edit) {
        const expr *entity = p->edit->args.items[0];
        return join(ev(c, entity), of_component(w, p->type.decl, names_this(c, entity)));
    }
    switch (p->type.kind) {
    case TY_WORLD:
    case TY_QUERY:
        return public_value; // What is read through it says where it's from
    case TY_SINGLETON:
        return p->type.decl && p->type.decl->is_local ? unknown_value : public_value;
    default:
        break;
    }
    if (is_variable(c, p)) {
        value_from v = held(w, p);
        v.args |= c->plain;
        return v;
    }
    if (p->type.kind == TY_COMPONENT) {
        value_from v = of_component(w, p->type.decl, p->query_source == NULL);
        v.other |= p->placement_local;
        return v;
    }
    if ((p->mode == PARAM_EVENT || p->mode == PARAM_SENDER) && c->code->event) return held(w, c->code->event);
    return unknown_value; // A player's input, their ViewTime, Devices
}

static bool of_object(const expr *e) { return e && e->type.kind == TY_STRUCT && e->type.decl && e->type.decl->is_shared; }

// The name at the root of a place, or NULL for one in the match's own storage, as a row's component is and an object
static const expr *root_of(const expr *e)
{
    while (e && (e->kind == E_MEMBER || e->kind == E_INDEX || e->kind == E_DEFAULTED)) {
        if (e->kind == E_MEMBER && (e->type.kind == TY_COMPONENT || of_object(e->object))) return NULL;
        e = e->kind == E_DEFAULTED ? e->lhs : e->object;
    }
    return e && e->kind == E_NAME ? e : NULL;
}

// Puts a value in a place: in the variable it's of. One of the match's own is that one's from then on
static void give(code_ctx *c, const expr *place, value_from from, const bool of_this)
{
    const expr *root = root_of(place);
    if (!root) return;
    if (root->bind == BIND_LOCAL && root->local) {
        put(c->w, root->local, join(from, decides(c, find_var(c->w, root->local)->depth)));
        if (!of_this) put_not_this(c->w, root->local);
        return;
    }
    from = join(from, decides(c, 0));
    if (root->bind == BIND_FIELD && c->plain) put(c->w, given_back(c->code), from); // A method's own value
    if (root->bind != BIND_PARAM || !root->param || !is_variable(c, root->param)) return;
    put(c->w, root->param, from);
    if (!of_this) put_not_this(c->w, root->param);
    if (c->plain) put(c->w, given_back(c->code), from); // What it puts in a parameter can be its caller's
}

static void reach(wait_values *w, const decl *fn)
{
    find_var(w, fn)->reached = true;
    if (!plain_function(fn)) return; // (An async function's code is gone through each time)
    for (int i = 0; i < w->called.count; i++) {
        if (w->called.items[i] == fn) return;
    }
    vec_push(w->called, fn);
}

// The entity a component argument is an Edit's of, or NULL
static const expr *edited(const expr *e)
{
    return e && e->kind == E_NAME && e->bind == BIND_PARAM && e->param && e->param->edit ? e->param->edit->args.items[0] : NULL;
}

// What a function of the game's, called with values from `in`, gives back
static value_from result_of_call(code_ctx *c, const decl *fn, const value_from in)
{
    put(c->w, fn, handed(c, in));
    reach(c->w, fn);
    value_from out = held(c->w, given_back(fn));
    if (!out.args) return out;
    out.args = false;
    return join(out, in);
}

// A call of a function of the game's, or a task started: what it's handed goes to its parameters
static value_from call_of(code_ctx *c, const expr *e, const decl *fn, const bool task)
{
    wait_values *const w = c->w;
    // Whom the function is about: the entity its component arguments are of, or this code's own
    const bool of_method = !task && fn->kind == DECL_METHOD && !outside_name(e->object) && e->object->type.kind == TY_COMPONENT;
    const expr *subject = task ? e->task_for : of_method ? e->object : NULL;
    for (int i = 0; !task && !subject && i < e->args.count && i < fn->params.count; i++) {
        if (fn->params.items[i].type.kind == TY_COMPONENT) subject = e->args.items[i];
    }
    const bool same = !subject || names_this(c, subject);
    const expr *entity = same ? NULL : edited(subject);
    if (!same) put_not_this(w, this_moved(fn));
    value_from given = outside_name(e->object) ? public_value : ev(c, e->object), in = given;
    for (int i = 0; i < e->args.count; i++) {
        const expr *arg = e->args.items[i];
        const value_from v = ev(c, arg);
        given = join(given, v);
        if (i >= fn->params.count) continue;
        const param *p = &fn->params.items[i];
        const type_kind kind = p->type.kind;
        if (kind == TY_ENTITY && !(same ? names_this(c, arg) : entity && pure_same_expr(entity, arg))) put_not_this(w, p);
        if (kind == TY_COMPONENT && !task) {
            const expr *its = edited(arg);
            if (!(same ? names_this(c, arg) : entity && its && pure_same_expr(entity, its))) put_not_this(w, p);
        }
        if (p->task_ref || kind == TY_WORLD || kind == TY_QUERY || kind == TY_SINGLETON) continue;
        in = join(in, v);
        if (task) put(w, p, same ? handed(c, v) : across(handed(c, v)));
    }
    if (task) {
        reach(w, fn);
        return public_value; // The task, not what it gives
    }
    in = handed(c, in);
    put(w, fn, same ? in : across(in));
    reach(w, fn);
    value_from out = held(w, given_back(fn));
    if (!same) out = across(out);
    if (out.args) {
        out.args = false;
        out = join(out, given);
    }
    for (int i = 0; i < e->args.count && i < fn->params.count; i++) {
        if (fn->params.items[i].mode == PARAM_MUT) give(c, e->args.items[i], out, false);
    }
    if (fn->is_mut_method && e->object) give(c, e->object, out, false);
    return out;
}

// A call of code written in C: what it gives back can come from anything any of it was handed, and from the match's rows
static value_from call_of_c(code_ctx *c, const expr *e, const decl *fn)
{
    value_from in = public_value;
    for (int i = 0; i < e->args.count; i++) in = join(in, ev(c, e->args.items[i]));
    const value_from kept = across(handed(c, in));
    if (!adds_nothing(c->w->c_state, kept)) {
        c->w->c_state = join(c->w->c_state, kept);
        c->w->changed = true;
    }
    value_from out = join(in, c->w->c_state);
    out.row |= c->w->groups;
    for (int i = 0; i < e->args.count; i++) {
        const param *p = i < fn->params.count ? &fn->params.items[i] : NULL;
        if (!p || p->mode == PARAM_MUT || p->is_out) give(c, e->args.items[i], out, false);
    }
    return out;
}

// What the match shows of an entity by its handle: a component of it, or with NULL, that it's there
static value_from read_by_handle(const code_ctx *c, const expr *e, const expr *entity, const decl *component)
{
    const bool own = names_this(c, entity);
    value_from v = component ? of_component(c->w, component, own) : (value_from){.row = c->w->groups && !own};
    v.other |= e->local_world || e->placement_local;
    return v;
}

static void walk_under(code_ctx *c, const value_from condition, const stmt *s)
{
    if (!s) return;
    vec_push(c->under, condition);
    walk(c, s);
    c->under.count--;
}

static value_from ev_under(code_ctx *c, const value_from condition, const expr *e)
{
    vec_push(c->under, condition);
    const value_from v = ev(c, e);
    c->under.count--;
    return v;
}

static value_from call_of_code(code_ctx *c, const expr *e)
{
    value_from v = unknown_value;
    if (!e->method || e->method->is_worker) { // Which it is, nothing here says, or a worker's own
        for (int i = 0; i < e->args.count; i++) {
            ev(c, e->args.items[i]);
            if (!e->method) give(c, e->args.items[i], unknown_value, false);
        }
    } else if (e->method->is_extern) v = call_of_c(c, e, e->method);
    else v = call_of(c, e, e->method, e->method->is_async);
    walk_under(c, v, e->block);
    return v;
}

static value_from ev_call(code_ctx *c, const expr *e)
{
    wait_values *const w = c->w;
    if (e->call == CALL_FUNCTION || e->call == CALL_METHOD) return call_of_code(c, e);
    value_from object = public_value, args = public_value;
    if (!outside_name(e->object)) object = ev(c, e->object);
    for (int i = 0; i < e->args.count; i++) args = join(args, ev(c, e->args.items[i]));
    if (e->io_operation || e->web_fetch || e->storage_flush || e->storage_await) return unknown_value;
    value_from v = join(object, args);
    const expr *entity = e->args.count ? e->args.items[0] : e->object;
    bool changes = false; // The value it's called on
    switch (e->call) {
    case CALL_CONSTRUCT: case CALL_ENUM_COUNT: case CALL_ENUM_VALUES: case CALL_TEXT: case CALL_NEW_GRID: case CALL_NEW_MESH:
    case CALL_MESH_DECODE: case CALL_JSON: case CALL_GRID_BYTES: case CALL_WAIT:
    case CALL_ROLL: // The match's own dice, which every player's machine rolls
    case CALL_EXPECTED: // The entity it is handed
        break;
    case CALL_LIST: changes = !str_eq_c(e->name, "Contains") && !str_eq_c(e->name, "IndexOf"); break;
    case CALL_MAP: changes = !str_eq_c(e->name, "Has") && !str_eq_c(e->name, "Get") && !str_eq_c(e->name, "TryGet"); break;
    case CALL_GRID: case CALL_RANDOM: case CALL_SKINNED: changes = true; break;
    case CALL_BUILTIN:
        if (e->kind == E_CALL ? !(e->c_callee && strcmp(e->c_callee, "purr_random_seeded") == 0)
            : outside_name(e->object) && !only_works_out(e->object->name)) v = unknown_value;
        break;
    case CALL_TRANSFORM: // Where an entity is, or which are above and under it: those can be hidden from who sees it
        v = join(v, read_by_handle(c, e, entity, e->type_decl));
        if (e->type.kind != TY_FLOAT4X4) v = join(v, of_component(w, e->type_decl, false));
        break;
    case CALL_EXISTS: case CALL_SCENE_OF:
        v = join(v, read_by_handle(c, e, entity, NULL));
        break;
    case CALL_WORLD:
        v = join(v, read_by_handle(c, e, entity, e->type_decl));
        if (str_eq_c(e->name, "TryGet") && e->args.count > 1) give(c, e->args.items[1], v, false);
        walk_under(c, v, e->block);
        break;
    case CALL_SEND: {
        const bool own = e->kind == E_METHOD ? names_this(c, e->object) : e->implicit_target && !c->plain;
        const value_from payload = handed(c, args);
        if (e->type_decl) put(w, e->type_decl, own ? payload : across(payload));
        v = public_value;
        break;
    }
    case CALL_TASK: v = object; break; // Whether another task still waits: told, as every wait is
    case CALL_SPAWN: case CALL_LOAD: // A new entity's handle says nothing of what it's made with
    case CALL_ADD: case CALL_REMOVE: case CALL_DESTROY: case CALL_PARENT: case CALL_UNLOAD: case CALL_FINISH: case CALL_JOIN_AGAIN:
    case CALL_SNAP: case CALL_KEEP: case CALL_MOVE_SCENE: case CALL_ACTION:
        v = public_value;
        break;
    case CALL_VISIBILITY:
        changes = (e->visibility_operation & VISIBILITY_MUT) != 0;
        if (e->visibility_operation & (VISIBILITY_WORLD | VISIBILITY_COMPONENT | VISIBILITY_STORAGE)) v = unknown_value;
        break;
    default:
        v = unknown_value;
        break;
    }
    if (e->call != CALL_WORLD) {
        for (int i = 0; i < 2; i++) { // A sort's own two elements
            if (!e->compare[i]) continue;
            declare(c, e->compare[i]);
            put(w, e->compare[i], v);
            put_not_this(w, e->compare[i]);
        }
        walk(c, e->block);
    }
    if (changes && !outside_name(e->object)) give(c, e->object, v, false);
    for (int i = 0; i < e->args.count && i < 32; i++) {
        if (((e->arg_mut | e->arg_out) >> i) & 1u) give(c, e->args.items[i], v, false);
    }
    return v;
}

// Whether an object is read straight out of the match's state: whoever may have that place then has all that's in it. Not
// one that a variable has, or a function gave: every such place can have let go of it, and hidden ones have it since
static bool read_in_place(const code_ctx *c, const expr *e)
{
    for (; e; e = e->object) {
        if (e->kind == E_NAME) break;
        if ((e->kind != E_MEMBER && e->kind != E_INDEX) || e->property || e->payload_value) return false;
        if (e->type.kind == TY_COMPONENT) { // A row's, in code that goes through the rows at once
            return e->object && e->object->type.decl && e->object->type.decl->query_row && !c->code->is_async;
        }
    }
    if (!e) return false;
    if (e->bind == BIND_FIELD) { // A component's own, in its method
        const var *moved = known_var(c->w, this_moved(c->code));
        return c->plain && !e->stored && c->code->owner && c->code->owner->kind == DECL_COMPONENT && !(moved && moved->not_this);
    }
    if (e->bind != BIND_PARAM || !e->param) return false;
    if (e->type.kind == TY_COMPONENT && c->plain) return names_this(c, e);
    return (e->type.kind == TY_COMPONENT || e->type.kind == TY_SINGLETON) && !is_variable(c, e->param);
}

static value_from ev_member(code_ctx *c, const expr *e)
{
    if (e->payload_value) return c->code->event ? held(c->w, c->code->event) : unknown_value;
    if (e->local_field || e->typed_text || e->edge != EDGE_NONE) return unknown_value;
    if (outside_name(e->object)) {
        // Page.Title and quaternion.identity are constants; Frame.dt and Cursor.locked aren't
        if (e->enum_member || e->bind == BIND_CONST || e->bind == BIND_ASSET || e->bind == BIND_TWEAK) return public_value;
        if (e->object && e->object->bind == BIND_NONE && !only_works_out(e->object->name) && !str_eq_c(e->object->name, "Random")) return unknown_value;
        return public_value;
    }
    value_from v = ev(c, e->object);
    if (of_object(e->object) && !read_in_place(c, e->object)) return unknown_value; // Any place can have it
    if (e->type.kind == TY_COMPONENT) v = join(v, of_component(c->w, e->type.decl, false)); // A row's
    return e->property && e->property->get ? result_of_call(c, e->property->get, v) : v;
}

// What a kept task gives: some task kept in the match that gives such a value, of whichever entity
static value_from of_handle(code_ctx *c, const decl *handle)
{
    value_from v = public_value;
    if (handle->task_value.kind == TY_VOID) return v;
    for (int i = 0; i < c->w->prog->decls.count; i++) {
        const decl *fn = c->w->prog->decls.items[i];
        if (!fn->is_async || !fn->handles_tasks || fn->result.kind != handle->task_value.kind || fn->result.decl != handle->task_value.decl) continue;
        v = join(v, across(held(c->w, given_back(fn))));
    }
    return v;
}

static value_from ev_parts(code_ctx *c, const expr *e)
{
    wait_values *const w = c->w;
    value_from v = public_value;
    switch (e->kind) {
    case E_INT: case E_FLOAT: case E_BOOL: case E_STRING: case E_DEFAULT: case E_NULL: case E_HAS: case E_THIS:
        return v;
    case E_NAME:
        if (e->bind == BIND_LOCAL && e->local) return held(w, e->local);
        if (e->bind == BIND_PARAM && e->param) return of_param(c, e->param);
        if (e->bind == BIND_FIELD && e->stored) return unknown_value;
        if (e->bind == BIND_FIELD && c->plain) return join(held(w, given_back(c->code)), (value_from){.args = true});
        return e->bind == BIND_DEVICES || e->bind == BIND_FIELD ? unknown_value : v;
    case E_MEMBER:
        return ev_member(c, e);
    case E_INDEX:
        return join(ev(c, e->object), ev(c, e->lhs));
    case E_UNARY:
    case E_BINARY:
        v = ev(c, e->lhs);
        v = join(v, ev_under(c, e->op == T_AND || e->op == T_OR ? v : public_value, e->rhs));
        return e->method ? result_of_call(c, e->method, v) : v;
    case E_CONDITIONAL:
        v = ev(c, e->cond);
        return join(v, join(ev_under(c, v, e->lhs), ev_under(c, v, e->rhs)));
    case E_IS:
        v = ev(c, e->lhs);
        if (e->binding) {
            declare(c, e->binding);
            put(w, e->binding, v);
            put_not_this(w, e->binding);
        }
        return v;
    case E_TRY: // Gives back what kept it from a value
        v = ev(c, e->lhs);
        put(w, given_back(c->code), join(v, decides(c, 0)));
        return v;
    case E_COALESCE:
    case E_DEFAULTED:
        v = ev(c, e->lhs);
        return join(v, ev_under(c, v, e->rhs));
    case E_STEP:
        walk(c, e->step);
        return ev(c, e->lhs);
    case E_BLOCK:
        walk(c, e->block);
        return ev(c, e->lhs);
    case E_SWITCH: {
        const value_from condition = v = ev(c, e->object);
        for (int i = 0; i < e->inits.count; i++) v = join(v, ev(c, e->inits.items[i].value));
        for (int i = 0; i < e->args.count; i++) v = join(v, ev_under(c, condition, e->args.items[i]));
        return v;
    }
    case E_INTERP:
    case E_LIST:
        for (int i = 0; i < e->args.count; i++) v = join(v, ev(c, e->args.items[i]));
        return v;
    case E_LITERAL:
        for (int i = 0; i < e->inits.count; i++) v = join(v, ev(c, e->inits.items[i].value));
        return v;
    case E_AWAIT: {
        const expr *call = e->lhs;
        put(w, e, ev(c, call)); // Of a Wait's, how long; of a kept task's, its handle
        if (call->call == CALL_WAIT) return v;
        if (call->type.kind == TY_STRUCT && call->type.decl && call->type.decl->task_handle) return of_handle(c, call->type.decl);
        if (!call->method || !call->method->is_async || call->method->is_worker) return unknown_value;
        return held(w, given_back(call->method)); // It runs for the same entity
    }
    case E_CALL:
    case E_METHOD:
        return ev_call(c, e);
    }
    return unknown_value;
}

static value_from ev(code_ctx *c, const expr *e)
{
    if (!e) return public_value;
    if (e->out_local) declare(c, e->out_local);
    const value_from v = e->lambda ? unknown_value : ev_parts(c, e);
    c->all = join(c->all, v);
    return v;
}

// ---------------------------------------------------------------------------
// An expression's own parts, each handed to `take`

typedef void (*take_expr)(void *with, const expr *e);

static void parts_of(const expr *e, const take_expr take, void *with)
{
    if (!outside_name(e->object)) take(with, e->object);
    if (e->cond) take(with, e->cond);
    if (e->lhs) take(with, e->lhs);
    if (e->rhs) take(with, e->rhs);
    for (int i = 0; i < e->args.count; i++) if (e->args.items[i]) take(with, e->args.items[i]);
    for (int i = 0; i < e->inits.count; i++) if (e->inits.items[i].value) take(with, e->inits.items[i].value);
    if (e->priority_arg) take(with, e->priority_arg);
}

static void find_wait(void *with, const expr *e)
{
    bool *waits = with;
    if (!*waits && e->kind == E_AWAIT) *waits = true;
    if (!*waits) parts_of(e, find_wait, with);
}

static bool expr_waits(const expr *e)
{
    bool waits = false;
    if (e) find_wait(&waits, e);
    return waits;
}

static bool stmt_waits(const stmt *s)
{
    if (!s) return false;
    if (expr_waits(s->cond) || expr_waits(s->value) || expr_waits(s->target) || expr_waits(s->property_set)) return true;
    if (stmt_waits(s->init) || stmt_waits(s->step) || stmt_waits(s->then_stmt) || stmt_waits(s->else_stmt)) return true;
    for (int i = 0; i < s->stmts.count; i++) if (stmt_waits(s->stmts.items[i])) return true;
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].body.count; k++) if (stmt_waits(s->cases.items[i].body.items[k])) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Statements

// The code ends the innermost `count` loops here: whether they go round again is by what decides that
static void ends_loops(code_ctx *c, const int count)
{
    for (int i = c->loops.count - 1; i >= 0 && i >= c->loops.count - count; i--) {
        const code_loop *loop = &c->loops.items[i];
        if (!loop->waits) put(c->w, decided(loop->loop), decides(c, loop->depth));
    }
}

static void walk_loop(code_ctx *c, const stmt *s, const value_from condition)
{
    const code_loop loop = {s, c->under.count, stmt_waits(s)};
    if (!loop.waits) put(c->w, decided(s), condition);
    vec_push(c->loops, loop);
    vec_push(c->under, loop.waits ? public_value : held(c->w, decided(s)));
    if (s->kind == S_FOREACH || s->kind == S_PARALLEL) {
        declare(c, s);
        put(c->w, s, condition);
        put_not_this(c->w, s);
    }
    walk(c, s->then_stmt);
    walk(c, s->step);
    c->under.count--;
    c->loops.count--;
}

static void walk_parts(code_ctx *c, const stmt *s)
{
    wait_values *const w = c->w;
    switch (s->kind) {
    case S_BLOCK:
        for (int i = 0; i < s->stmts.count; i++) walk(c, s->stmts.items[i]);
        return;
    case S_IF:
    case S_SWITCH: {
        const value_from condition = ev(c, s->cond);
        walk_under(c, condition, s->then_stmt);
        walk_under(c, condition, s->else_stmt);
        for (int i = 0; i < s->cases.count; i++) {
            for (int k = 0; k < s->cases.items[i].body.count; k++) walk_under(c, condition, s->cases.items[i].body.items[k]);
        }
        return;
    }
    case S_WHILE:
    case S_FOR:
        walk(c, s->init);
        walk_loop(c, s, ev(c, s->cond));
        return;
    case S_FOREACH:
    case S_PARALLEL:
        walk_loop(c, s, join(s->query ? of_query(w, s->query) : ev(c, s->value), join(ev(c, s->by), ev(c, s->offset))));
        if (s->is_mut && s->value) give(c, s->value, held(w, s), false); // What it changes are the elements themselves
        return;
    case S_VAR:
        declare(c, s);
        put(w, s, ev(c, s->value));
        if (!names_this(c, s->value)) put_not_this(w, s);
        return;
    case S_ASSIGN: {
        value_from v = join(ev(c, s->value), ev(c, s->property_set));
        if (s->target && s->target->kind != E_NAME) v = join(v, ev(c, s->target)); // Which place it is
        if (s->operator_decl) v = result_of_call(c, s->operator_decl, join(v, ev(c, s->target)));
        give(c, s->target, v, s->op == T_ASSIGN && s->target && s->target->kind == E_NAME && names_this(c, s->value));
        return;
    }
    case S_EXPR:
        ev(c, s->value);
        return;
    case S_RETURN:
    case S_FAIL:
        put(w, given_back(c->code), join(ev(c, s->value), decides(c, 0)));
        ends_loops(c, c->loops.count);
        return;
    case S_BREAK:
    case S_CONTINUE:
        ends_loops(c, 1);
        return;
    }
}

static void walk(code_ctx *c, const stmt *s)
{
    if (!s) return;
    const value_from outer = c->all;
    c->all = public_value;
    walk_parts(c, s);
    put(c->w, worked_out(s), c->all);
    c->all = join(outer, c->all);
}

// Code the match runs by itself: its systems and handlers, and its tasks
static bool match_code(const decl *d)
{
    return d->kind == DECL_SYSTEM ? !d->is_view && !d->is_local && !d->extern_system : d->is_async && !d->is_worker && d->task_side != TASK_LOCAL;
}

static void walk_code(wait_values *w, const decl *d)
{
    if (!d->body) return;
    code_ctx c = {.w = w, .code = d, .plain = plain_function(d)};
    walk(&c, d->body);
}

static void go_through(wait_values *w)
{
    do {
        w->changed = false;
        w->called.count = 0;
        for (int i = 0; i < w->prog->decls.count; i++) {
            if (match_code(w->prog->decls.items[i])) walk_code(w, w->prog->decls.items[i]);
        }
        for (int i = 0; i < w->unseen.count; i++) reach(w, w->unseen.items[i]);
        for (int i = 0; i < w->called.count; i++) walk_code(w, w->called.items[i]);
    } while (w->changed);
}

// What the code starts from: the events' values that no code of the match's works out, and what C is handed
static void start_from(wait_values *w)
{
    const program *prog = w->prog;
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        if (d->kind == DECL_EVENT && d->is_command) {
            // A command's values are the players' who run it: who see all its code uses of its entity
            const value_from sent = {.own = d->client_uses, .other = d->server_only || !mask_empty(d->client_beyond)};
            put(w, d, sent);
        } else if (d->kind == DECL_EVENT && d->watches) put(w, d, of_component(w, d->watches, true)); // A change of the entity's own
        else if (d->kind == DECL_EVENT && d->builtin) put(w, d, unknown_value); // The engine sends it
        else if (d->kind == DECL_SYSTEM && d->extern_system) { // It goes through the rows itself
            value_from rows = join(of_mask(w, mask_or(d->need_mask, d->without_mask)), of_scenes(w, &d->scenes));
            for (int k = 0; k < d->params.count; k++) {
                if (d->params.items[k].type.kind == TY_COMPONENT) rows = join(rows, of_component(w, d->params.items[k].type.decl, false));
            }
            w->c_state = join(w->c_state, rows);
        }
    }
    for (int i = 0; i < w->unseen.count; i++) {
        const decl *d = w->unseen.items[i];
        put(w, d, unknown_value);
        put_not_this(w, this_moved(d));
        for (int k = 0; k < d->params.count; k++) {
            put(w, &d->params.items[k], unknown_value);
            put_not_this(w, &d->params.items[k]);
        }
    }
}

// ---------------------------------------------------------------------------
// What a task reads again after it waits, from the end of its code back

typedef VEC(const void *) read_set;

typedef struct read_ctx {
    wait_values *w;
    read_set *now;           // What is read from here on
    const read_set *ends;    // ...from where a `break` goes on, and a `continue`
    const read_set *goes_on;
    bool record;             // The loops around are settled: what's read after an await is known
} read_ctx;

static bool set_add(read_set *set, const void *variable)
{
    if (!variable) return false;
    for (int i = 0; i < set->count; i++) if (set->items[i] == variable) return false;
    vec_push(*set, variable);
    return true;
}

static bool set_join(read_set *set, const read_set *with)
{
    bool grew = false;
    for (int i = 0; with && i < with->count; i++) grew |= set_add(set, with->items[i]);
    return grew;
}

static void set_remove(read_set *set, const void *variable)
{
    for (int i = 0; i < set->count; i++) {
        if (set->items[i] == variable) set->items[i--] = set->items[--set->count];
    }
}

static read_set set_copy(const read_set *set)
{
    read_set copy = {0};
    set_join(&copy, set);
    return copy;
}

static void reads_of_stmt(read_set *set, const stmt *s);

static void reads_of(void *with, const expr *e)
{
    read_set *set = with;
    if (!e) return;
    if (e->kind == E_NAME) {
        if (e->bind == BIND_LOCAL) set_add(set, e->local);
        if (e->bind == BIND_PARAM && e->param) {
            set_add(set, e->param);
            if (e->param->edit) reads_of(set, e->param->edit->args.items[0]);
        }
        return;
    }
    parts_of(e, reads_of, with);
    reads_of_stmt(set, e->step);
    reads_of_stmt(set, e->block);
}

// Every variable a statement names: one that no wait is inside of
static void reads_of_stmt(read_set *set, const stmt *s)
{
    if (!s) return;
    const expr *const own[] = {s->cond, s->value, s->target, s->property_set, s->by, s->offset};
    for (int i = 0; i < 6; i++) reads_of(set, own[i]);
    set_add(set, s->query);
    reads_of_stmt(set, s->init);
    reads_of_stmt(set, s->step);
    reads_of_stmt(set, s->then_stmt);
    reads_of_stmt(set, s->else_stmt);
    for (int i = 0; i < s->stmts.count; i++) reads_of_stmt(set, s->stmts.items[i]);
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].body.count; k++) reads_of_stmt(set, s->cases.items[i].body.items[k]);
    }
}

static int by_address(const void *a, const void *b)
{
    const uintptr_t x = (uintptr_t)*(const void *const *)a, y = (uintptr_t)*(const void *const *)b;
    return x < y ? -1 : x > y;
}

static void hear_awaits(void *with, const expr *e)
{
    const read_ctx *c = with;
    if (e->kind == E_AWAIT) {
        heard_await heard = {.await = e, .count = c->now->count};
        heard.reads = arena_alloc(sizeof *heard.reads * (size_t)(heard.count + 1));
        if (heard.count) {
            memcpy(heard.reads, c->now->items, sizeof *heard.reads * (size_t)heard.count);
            qsort(heard.reads, (size_t)heard.count, sizeof *heard.reads, by_address);
        }
        vec_push(c->w->awaits, heard);
    }
    parts_of(e, hear_awaits, with);
}

// An expression, the code after it reading `now`. One that is an await and nothing else has read all it names by the
// time it waits; any other may read what's left of it after each of its awaits
static void back_expr(read_ctx *c, const expr *e)
{
    if (!e) return;
    const expr *whole = e;
    while (whole->kind == E_TRY || (whole->kind == E_DEFAULTED && !whole->rhs)) whole = whole->lhs;
    const bool alone = whole->kind == E_AWAIT && !expr_waits(whole->lhs);
    if (!alone) reads_of(c->now, e);
    if (c->record) hear_awaits(c, e);
    if (alone) reads_of(c->now, e);
}

static void back(read_ctx *c, const stmt *s);

static void back_run(read_ctx *c, stmt *const *run, const int count)
{
    for (int i = count; i-- > 0;) back(c, run[i]);
}

// One round of a loop, back from its end to its top: what its code reads from the top on, once `head` is that
static read_set back_round(const read_ctx *c, const stmt *s, const read_set *head, const read_set *after, const bool record)
{
    read_set now = set_copy(head);
    read_ctx round = {c->w, &now, after, NULL, record};
    back(&round, s->step);
    const read_set step = set_copy(&now);
    round.goes_on = &step;
    back(&round, s->then_stmt);
    if (s->kind == S_FOREACH || s->kind == S_PARALLEL) set_remove(&now, s);
    set_join(&now, after);
    back_expr(&round, s->cond);
    reads_of(&now, s->value); // (A place it goes over is found again each round)
    set_add(&now, s->query);
    return now;
}

static void back(read_ctx *c, const stmt *s)
{
    if (!s) return;
    read_set *const now = c->now;
    const read_set after = set_copy(now);
    switch (s->kind) {
    case S_BLOCK:
        back_run(c, s->stmts.items, s->stmts.count);
        return;
    case S_IF: {
        read_set other = set_copy(&after);
        back(c, s->then_stmt);
        c->now = &other;
        back(c, s->else_stmt);
        c->now = now;
        set_join(now, &other);
        back_expr(c, s->cond);
        return;
    }
    case S_SWITCH: {
        read_ctx part = *c;
        part.ends = &after;
        for (int i = 0; i < s->cases.count; i++) {
            read_set section = set_copy(&after);
            part.now = &section;
            back_run(&part, s->cases.items[i].body.items, s->cases.items[i].body.count);
            set_join(now, &section);
        }
        back_expr(c, s->cond);
        return;
    }
    case S_WHILE:
    case S_FOR:
    case S_FOREACH:
    case S_PARALLEL: {
        read_set head = set_copy(&after);
        for (;;) {
            const read_set round = back_round(c, s, &head, &after, false);
            if (!set_join(&head, &round)) break;
        }
        if (c->record) back_round(c, s, &head, &after, true);
        set_join(now, &head);
        back_expr(c, s->value);
        back(c, s->init);
        return;
    }
    case S_VAR:
        set_remove(now, s);
        back_expr(c, s->value);
        return;
    case S_ASSIGN:
        if (s->op == T_ASSIGN && s->target && s->target->kind == E_NAME && !s->property_set) {
            if (s->target->bind == BIND_LOCAL) set_remove(now, s->target->local);
            if (s->target->bind == BIND_PARAM) set_remove(now, s->target->param);
        } else reads_of(now, s->target);
        reads_of(now, s->property_set);
        back_expr(c, s->value);
        return;
    case S_EXPR:
        back_expr(c, s->value);
        return;
    case S_RETURN:
    case S_FAIL:
    case S_BREAK:
    case S_CONTINUE:
        now->count = 0;
        if (s->kind == S_BREAK) set_join(now, c->ends);
        if (s->kind == S_CONTINUE) set_join(now, c->goes_on);
        back_expr(c, s->value);
        return;
    }
}

static int by_await(const void *a, const void *b)
{
    const uintptr_t x = (uintptr_t)((const heard_await *)a)->await, y = (uintptr_t)((const heard_await *)b)->await;
    return x < y ? -1 : x > y;
}

// ---------------------------------------------------------------------------

wait_values *wait_values_of(const program *prog)
{
    if (!prog->visibility_state) return NULL;
    wait_values *w = NEW(wait_values);
    w->prog = prog;
    for (int i = 0; prog->visibility && i < prog->visibility->fields.count; i++) {
        const field *f = &prog->visibility->fields.items[i];
        if (str_eq_c(f->name, "group") && f->code_writes) w->groups = true;
    }
    start_from(w);
    go_through(w);
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *of = prog->decls.items[i];
        for (int k = -1; k < of->methods.count; k++) {
            const decl *d = k < 0 ? of : of->methods.items[k];
            const bool task = d->is_async && d->kind == DECL_FUNCTION && match_code(d);
            if (d->body && (task || plain_function(d)) && !find_var(w, d)->reached) vec_push(w->unseen, d);
        }
    }
    start_from(w);
    go_through(w);
    // Now that every name of `this` is known, once more from nothing: until then a name could pass for `this` and what
    // was read through it for the entity's own
    for (uint32_t i = 0; i <= w->mask; i++) w->vars[i].from = public_value;
    w->c_state = public_value;
    start_from(w);
    go_through(w);
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        if (!d->is_async || !d->body || !match_code(d)) continue;
        read_set now = {0};
        read_ctx c = {.w = w, .now = &now, .record = true};
        back(&c, d->body);
    }
    if (w->awaits.count) qsort(w->awaits.items, (size_t)w->awaits.count, sizeof *w->awaits.items, by_await);
    return w;
}

static value_from known(const wait_values *w, const void *key)
{
    const var *v = known_var(w, key);
    return v ? v->from : unknown_value;
}

value_from wait_value_variable(const wait_values *values, const void *variable) { return known(values, variable); }
value_from wait_value_event(const wait_values *values, const decl *event) { return known(values, event); }
value_from wait_value_within(const wait_values *values, const stmt *s) { return s ? known(values, worked_out(s)) : unknown_value; }
value_from wait_value_amount(const wait_values *values, const expr *await) { return known(values, await); }
value_from wait_value_result(const wait_values *values, const decl *fn) { return known(values, given_back(fn)); }

bool wait_value_read(const wait_values *values, const expr *await, const void *variable)
{
    int low = 0;
    for (int end = values->awaits.count; low < end;) {
        const int middle = low + (end - low) / 2;
        if ((uintptr_t)values->awaits.items[middle].await < (uintptr_t)await) low = middle + 1;
        else end = middle;
    }
    if (low == values->awaits.count || values->awaits.items[low].await != await) return true;
    const heard_await *heard = &values->awaits.items[low];
    return bsearch(&variable, heard->reads, (size_t)heard->count, sizeof *heard->reads, by_address) != NULL;
}
