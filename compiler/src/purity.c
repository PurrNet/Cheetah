#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purity.h"
#include "types.h"

// Pure functions: see purity.h.
//
// Purity is a whitelist. A body is gone through once every body is checked,
// and anything in it this file doesn't know to be free of effects and to read
// only what the code was given makes its function not pure: a construct added
// to the language later is impure until it's listed here. Writes need no rule
// of their own: with no `mut` or `out` parameter (and a method not `mut`),
// the checker already refuses every write but one to a `mut` local, which is
// the function's own.
//
// The flags the checker keeps of what code does through its calls (acts,
// rolls, calls_c and the rest) are checked as well, after the walk: they're
// what the rest of the compiler goes by, so a function this file's walk would
// let through that one of them marks is not pure either.

// ---------------------------------------------------------------------------
// What keeps a function from being pure

typedef struct called {
    decl *to;
    loc at;
} called;

typedef struct pctx {
    const program *prog;
    decl *code;
    bool native; // Checking the standalone call graph, independently of purity for call merging
    bool looks;  // Finding what only reads entities (decl.looks): a read through the World is let
    bool rows;   // Finding what a `cached` function can keep (decl.keeps): going through a query's rows is let
    bool rests;  // Finding what a [Rests] system's rows go by (decl.rests_still): what is above its entity is let
    unsigned above; // ...and what of it they ask, as ABOVE_ bits
    bool filter; // Checking a filter's code (check_filters): everything the match has is its to read
    VEC(called) calls; // The functions and methods the code calls, where it first calls each
} pctx;

static const char *text(const char *fmt, ...)
{
    char buffer[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buffer, sizeof buffer, fmt, args);
    va_end(args);
    return str_to_cstr(str_from(buffer));
}

// The first thing found is the one said.
static void impure(pctx *c, const loc at, const char *why)
{
    if (!c->code->pure) return;
    c->code->pure = false;
    c->code->impure_why = why;
    c->code->impure_at = at;
    c->code->impure_through = NULL;
}

static void calls(pctx *c, decl *to, const loc at)
{
    if (!to) return;
    for (int i = 0; i < c->calls.count; i++) {
        if (c->calls.items[i].to == to) return;
    }
    const called call = {to, at};
    vec_push(c->calls, call);
}

// A value that is this machine's handle to something outside the code: what
// it names can change with no write the code makes.
static const char *outside_type(const type t)
{
    switch (t.kind) {
    case TY_WORLD: return "reads the World";
    case TY_QUERY: return "reads a query's entities";
    case TY_ACTION: return "runs an Action";
    case TY_UNITY_MESH: case TY_UNITY_MATERIAL: case TY_UNITY_CLIP: return "uses a Unity object";
    case TY_RESIDENT: return "uses a C library's state";
    case TY_RECORD: return "reads Devices";
    default: return NULL;
    }
}

// The names whose functions only work a value out of their arguments: Math,
// Path, and the numeric types' own (quaternion.AxisAngle, float4x4.TRS).
bool pure_owner_name(const str name)
{
    if (str_eq_c(name, "Math") || str_eq_c(name, "Path") || str_eq_c(name, "string")) return true;
    type t;
    if (!builtin_type_named(name, &t)) return false;
    return type_dim(t) > 0 || matrix_dim(t) > 0 || t.kind == TY_QUATERNION || t.kind == TY_COLOR || t.kind == TY_RECT
        || t.kind == TY_BOOL || t.kind == TY_LONG || t.kind == TY_CHAR || t.kind == TY_STRING;
}

// A name that is no variable: Math, a type, a namespace.
bool names_no_value(const expr *e)
{
    return e && e->kind == E_NAME && (e->bind == BIND_NONE || e->bind == BIND_TYPE || e->bind == BIND_NAMESPACE);
}

// Only values with a fixed, host-independent representation. Buffers are borrowed at the outer boundary only.
static bool native_value(const type t, const int depth)
{
    if (t.kind == TY_STRUCT) {
        if (depth > 32 || !t.decl || t.decl->asset_ref_of || !t.decl->fields.count) return false;
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            if (f->is_local || f->hidden || !native_value(f->type, depth + 1)) return false;
        }
        return true;
    }
    return (t.kind >= TY_BOOL && t.kind <= TY_FLOAT4 && t.kind != TY_CHAR)
        || (t.kind >= TY_DOUBLE && t.kind <= TY_DOUBLE4) || t.kind == TY_QUATERNION
        || t.kind == TY_COLOR || t.kind == TY_RECT || t.kind == TY_ENUM;
}

// Whether a new `t` with nothing said of it has an object made for it: a class's instance, or a field that holds one
static bool makes_objects_in(const type t, type_walk *been)
{
    if (!t.decl) return false;
    if (t.kind == TY_ARRAY) return makes_objects_in(t.decl->fields.items[0].type, been);
    if (t.kind != TY_STRUCT && t.kind != TY_COMPONENT && t.kind != TY_EVENT && t.kind != TY_SINGLETON) return false;
    if (always_object(t.decl)) return true;
    if (t.decl->is_shared || t.decl->optional_of) return false;
    if (!type_walk_new(been, t.decl)) return false;
    for (int i = 0; i < t.decl->fields.count; i++) if (makes_objects_in(t.decl->fields.items[i].type, been)) return true;
    return false;
}

static bool makes_objects(const type t)
{
    type_walk been = {0};
    return makes_objects_in(t, &been);
}

// Whether a component's state is all in its own rows: text and lists are elsewhere, where they change alone
static bool whole_in_row(const type t, const int depth)
{
    if (t.kind != TY_STRUCT && t.kind != TY_COMPONENT && t.kind != TY_ARRAY) return pure_plain_value(t);
    for (int i = 0; i < t.decl->fields.count; i++) {
        const field *f = &t.decl->fields.items[i];
        if (!f->is_local && (depth > 16 || !whole_in_row(f->type, depth + 1))) return false;
    }
    return true;
}

// A call on one of the engine's own names that changes nothing of the match: a filter's to make
static bool only_looks(const expr *e)
{
    return str_eq_c(e->object->name, "Debug") || (str_eq_c(e->object->name, "Shards") && (str_eq_c(e->name, "Owns") || str_eq_c(e->name, "Of")));
}

static void walk_stmt(pctx *c, const stmt *s);
static void walk_expr(pctx *c, const expr *e);

// In a [Rests] system's code: an ask of what is above its entity, or its own Transform's position, which is what the
// Transform holds and what is above (check.c, settle_position_walks), or what it holds alone where nothing can be above
// (settle_position_roots). Gone through here, as the code of neither is the system's to go by.
static bool walk_above(pctx *c, const expr *e)
{
    if (e->kind != E_METHOD) return false;
    if (e->call == CALL_TRANSFORM) {
        if (e->local_world || e->args.count != 1 || e->args.items[0]->kind != E_THIS) return false;
        if (str_eq_c(e->name, "Parent")) c->above |= ABOVE_LINK;
        else if (str_eq_c(e->name, "ParentToWorld")) c->above |= ABOVE_MATRIX;
        else if (str_eq_c(e->name, "ParentTurn")) c->above |= ABOVE_TURN;
        else if (str_eq_c(e->name, "ParentFlips")) c->above |= ABOVE_FLIPS;
        else return false;
        return true;
    }
    const decl *to = e->method;
    if (!to || !to->accessor || !to->builtin || to->owner != c->prog->transform || !e->object || e->object->bind != BIND_PARAM) return false;
    if (e->row_walk) c->above |= ABOVE_POSITION;
    else if (!to->is_mut_method || !str_eq_c(to->name, "rootPosition")) return false;
    for (int i = 0; i < e->args.count; i++) walk_expr(c, e->args.items[i]);
    return true;
}

static void walk_expr(pctx *c, const expr *e)
{
    if (!e || !c->code->pure) return;
    if (c->rests && walk_above(c, e)) return;
    if (c->native) {
        // A buffer has no handle in the game. Its only uses are count and indexing. Even another
        // pure function must not take it by value, resize it, or retain it after the host unpins it.
        if (e->object && e->object->type.kind == TY_LIST && e->object->bind == BIND_PARAM &&
            (e->kind == E_INDEX || (e->kind == E_MEMBER && str_eq_c(e->member, "count")))) {
            walk_expr(c, e->lhs);
            return;
        }
        if (e->bind == BIND_ASSET || e->data_field || e->kind == E_INTERP || e->kind == E_LIST ||
            (e->type.kind != TY_ERROR && e->type.kind != TY_VOID && !native_value(e->type, 0) && !names_no_value(e))) {
            impure(c, e->at, "uses data outside plain values and indexed buffer access");
            return;
        }
    }
    // (A filter's own objects go with what it was asked on: filter_objects.inc says which it changes)
    const char *outside = outside_type(e->type);
    if (c->filter && (e->type.kind == TY_WORLD || e->type.kind == TY_QUERY || e->type.kind == TY_RESIDENT)) outside = NULL;
    if (outside && !(c->looks && e->type.kind == TY_WORLD) && !(c->rows && e->type.kind == TY_QUERY && e->kind == E_NAME)) {
        impure(c, e->at, outside);
        return;
    }
    if (e->lambda) {
        impure(c, e->at, "makes a function value");
        return;
    }
    switch (e->kind) {
    case E_DEFAULT:
        if (!c->filter && makes_objects(e->type)) impure(c, e->at, "creates an object");
        return;
    case E_INT: case E_FLOAT: case E_BOOL: case E_STRING: case E_NULL: case E_HAS: case E_THIS:
        return;
    case E_NAME:
        if (e->bind == BIND_DEVICES) impure(c, e->at, "reads Devices");
        else if (e->bind == BIND_FIELD && (!c->filter || (c->code->owner && c->code->owner->kind == DECL_INPUT))) impure(c, e->at, "reads the input's fields");
        return;
    case E_MEMBER:
        if (!c->filter && e->object && e->object->type.kind == TY_STRUCT && e->object->type.decl && e->object->type.decl->is_shared) {
            impure(c, e->at, "uses a shared struct");
            return;
        }
        if (e->local_field) {
            impure(c, e->at, text("reads the local field '" STR_FMT "'", STR_ARG(e->member)));
            return;
        }
        if (e->edge != EDGE_NONE || e->typed_text) {
            impure(c, e->at, "reads Devices");
            return;
        }
        if (e->task_completion && !c->filter) {
            impure(c, e->at, "reads a task's state");
            return;
        }
        if (e->property) { // A getter not yet a call: its code is the getter's
            if (!e->property->get) {
                impure(c, e->at, text("reads the property '" STR_FMT "'", STR_ARG(e->member)));
                return;
            }
            calls(c, e->property->get, e->at);
        }
        if (names_no_value(e->object)) {
            // Page.Title and quaternion.identity are constants; Frame.dt, Random.seed and Cursor.locked aren't
            if (e->enum_member || e->bind == BIND_CONST || e->bind == BIND_ASSET || e->object->bind == BIND_NAMESPACE) return;
            // (Of a filter, check_filter_code says which of these aren't the match's)
            if (!c->filter && e->object->bind == BIND_NONE && !pure_owner_name(e->object->name)) {
                impure(c, e->at, text("reads " STR_FMT "." STR_FMT, STR_ARG(e->object->name), STR_ARG(e->member)));
            }
            return;
        }
        walk_expr(c, e->object);
        return;
    case E_INDEX:
        walk_expr(c, e->object);
        walk_expr(c, e->lhs);
        return;
    case E_UNARY:
    case E_BINARY:
        if (e->method) calls(c, e->method, e->at);
        walk_expr(c, e->lhs);
        walk_expr(c, e->rhs);
        return;
    case E_CONDITIONAL:
        walk_expr(c, e->cond);
        walk_expr(c, e->lhs);
        walk_expr(c, e->rhs);
        return;
    case E_DEFAULTED:
        if (!c->filter && makes_objects(e->type)) impure(c, e->at, "creates an object where there's no value");
        walk_expr(c, e->lhs);
        return;
    case E_COALESCE: case E_TRY: case E_IS:
        walk_expr(c, e->lhs);
        walk_expr(c, e->rhs);
        return;
    case E_STEP: // ++i: of a `mut` local, the only thing the code could write
        walk_expr(c, e->lhs);
        walk_stmt(c, e->step);
        return;
    case E_BLOCK: // A list method's loop: its statements, and a local of theirs
        walk_stmt(c, e->block);
        return;
    case E_SWITCH:
        walk_expr(c, e->object);
        for (int i = 0; i < e->inits.count; i++) walk_expr(c, e->inits.items[i].value);
        for (int i = 0; i < e->args.count; i++) walk_expr(c, e->args.items[i]);
        return;
    case E_INTERP:
    case E_LIST:
        if (!c->filter && e->sized && makes_objects(e->type.decl->fields.items[0].type)) impure(c, e->at, "creates an object");
        for (int i = 0; i < e->args.count; i++) walk_expr(c, e->args.items[i]);
        return;
    case E_LITERAL:
        if (!c->filter && e->type.kind == TY_STRUCT && e->type.decl && e->type.decl->is_shared) {
            impure(c, e->at, "creates a shared struct");
            return;
        }
        if (!c->filter && makes_objects(e->type)) {
            impure(c, e->at, "creates an object");
            return;
        }
        for (int i = 0; i < e->inits.count; i++) walk_expr(c, e->inits.items[i].value);
        return;
    case E_AWAIT:
        impure(c, e->at, "waits");
        return;
    case E_CALL:
    case E_METHOD:
        break;
    }
    if (e->task_start_value) {
        impure(c, e->at, "starts a task");
        return;
    }
    if (e->io_operation || e->web_fetch || e->storage_flush) {
        impure(c, e->at, e->io_operation ? "reads or writes files" : "uses this machine's resources");
        return;
    }
    if (e->block) { // An Action's: code of the caller's that the call runs
        if (!c->filter) {
            impure(c, e->at, text("runs a block with '" STR_FMT "'", STR_ARG(e->name)));
            return;
        }
        walk_stmt(c, e->block);
    }
    switch (e->call) {
    case CALL_CONSTRUCT:
    case CALL_ENUM_COUNT:
    case CALL_ENUM_VALUES:
    case CALL_TEXT:
    case CALL_LIST:  // A list, a map, a set or a grid it could change is a `mut` local of its own
    case CALL_MAP:
    case CALL_GRID:
    case CALL_GRID_BYTES: // Cells to bytes and back, worked out from what it's given alone
    case CALL_NEW_GRID:
    case CALL_NEW_MESH:
    case CALL_MESH_DECODE:
    case CALL_JSON:
    case CALL_RANDOM: // A generator of its own, from a seed it was given
    case CALL_SKINNED:
        break;
    case CALL_BUILTIN:
        if (e->kind == E_CALL) { // Random(seed): a generator from its seed alone
            if (e->c_callee && strcmp(e->c_callee, "purr_random_seeded") == 0) break;
            impure(c, e->at, text("calls '" STR_FMT "', which the engine runs", STR_ARG(e->name)));
            return;
        }
        if (names_no_value(e->object)) {
            if (!c->native && str_eq_c(e->object->name, "Debug") && str_eq_c(e->name, "Assert")) break; // Says nothing while it holds
            if (!pure_owner_name(e->object->name) && !(c->filter && only_looks(e))) {
                impure(c, e->at, str_eq_c(e->object->name, "Debug") ? "writes to the log"
                                 : text("calls " STR_FMT "." STR_FMT, STR_ARG(e->object->name), STR_ARG(e->name)));
                return;
            }
            for (int i = 0; i < e->args.count; i++) walk_expr(c, e->args.items[i]);
            return;
        }
        break; // A value's own: position.Normalized()
    case CALL_FUNCTION:
    case CALL_METHOD:
        if (!e->method) {
            impure(c, e->at, "calls through a function value");
            return;
        }
        if (e->method->is_async || e->method->is_worker) { // Awaited or not: an await is refused where it's written
            impure(c, e->at, text("starts '" STR_FMT "', which runs as a task", STR_ARG(e->method->name)));
            return;
        }
        calls(c, e->method, e->at);
        break;
    case CALL_ROLL: impure(c, e->at, "rolls with Random"); return;
    case CALL_SPAWN: case CALL_LOAD: impure(c, e->at, "spawns"); return;
    case CALL_SEND: impure(c, e->at, "sends an event"); return;
    case CALL_FINISH: impure(c, e->at, "finishes the match"); return;
    case CALL_JOIN_AGAIN: impure(c, e->at, "makes players join again"); return;
    case CALL_ADD: case CALL_REMOVE: case CALL_DESTROY: case CALL_PARENT: case CALL_UNLOAD: case CALL_SNAP: case CALL_KEEP: case CALL_MOVE_SCENE:
        impure(c, e->at, "changes entities");
        return;
    case CALL_WORLD: case CALL_TRANSFORM: case CALL_EXISTS:
        if ((c->looks || c->filter) && !str_eq_c(e->name, "Set") && !str_eq_c(e->name, "Edit")) break; // (A TryGet's variable is a local's place)
        impure(c, e->at, "reads the World");
        return;
    case CALL_SCENE_OF: case CALL_PLAYER_CAMERA: case CALL_EXPECTED:
        if (c->filter) break;
        impure(c, e->at, "reads the World");
        return;
    case CALL_IS_PREPARED: impure(c, e->at, c->filter ? "asks whether a scene is prepared" : "reads the World"); return;
    case CALL_SESSION: impure(c, e->at, "uses the Session"); return;
    case CALL_ACTION:
        if (c->filter) break; // The block is its caller's, gone through there
        impure(c, e->at, "runs an Action");
        return;
    case CALL_WAIT: case CALL_TASK: impure(c, e->at, "waits"); return;
    case CALL_TASKS: case CALL_VISIBILITY:
        if (c->filter && (e->call == CALL_TASKS ? e->tasks_call == 1 : !(e->visibility_operation & (VISIBILITY_MUT | VISIBILITY_STORAGE)))) break;
        // fall through
    default:
        impure(c, e->at, text("calls '" STR_FMT "', which has side effects", STR_ARG(e->name)));
        return;
    }
    if (!names_no_value(e->object)) walk_expr(c, e->object);
    for (int i = 0; i < e->args.count; i++) walk_expr(c, e->args.items[i]);
    walk_expr(c, e->priority_arg);
    for (int i = 0; i < 2; i++) walk_stmt(c, e->compare[i]);
}

static void walk_stmt(pctx *c, const stmt *s)
{
    if (!s || !c->code->pure) return;
    if (s->kind == S_PARALLEL || s->parallel) {
        impure(c, s->at, "runs a parallel loop");
        return;
    }
    if (s->query && !c->filter && !(c->rows && s->kind == S_FOREACH)) {
        impure(c, s->at, "reads a query's entities");
        return;
    }
    if (s->operator_decl) calls(c, s->operator_decl, s->at);
    walk_expr(c, s->cond);
    walk_expr(c, s->value);
    if (!c->rests || !s->property_set) walk_expr(c, s->target); // (The set has what it's of)
    walk_expr(c, s->property_set);
    walk_expr(c, s->by);
    walk_expr(c, s->offset);
    walk_stmt(c, s->init);
    walk_stmt(c, s->step);
    walk_stmt(c, s->then_stmt);
    walk_stmt(c, s->else_stmt);
    for (int i = 0; i < s->stmts.count; i++) walk_stmt(c, s->stmts.items[i]);
    for (int i = 0; i < s->cases.count; i++) {
        const switch_case *part = &s->cases.items[i];
        for (int k = 0; k < part->labels.count; k++) walk_expr(c, part->labels.items[k]);
        for (int k = 0; k < part->body.count; k++) walk_stmt(c, part->body.items[k]);
    }
}

static bool has_code(const decl *d)
{
    return (d->kind == DECL_FUNCTION || d->kind == DECL_METHOD) && d->body && !d->is_extern;
}

// What the declaration says of itself, before its body is read.
static void check_signature(pctx *c)
{
    decl *d = c->code;
    if (d->is_async) impure(c, d->async_at, "runs as a task ('async')");
    else if (d->is_worker) impure(c, d->worker_at, "is a worker");
    else if (d->is_mut_method) impure(c, d->at, "is a 'mut' method, so it changes the value it's called on");
    else if (d->takes_action) impure(c, d->at, "runs an Action");
    else if (d->borrows_queries && !c->rows && !c->filter) impure(c, d->at, "reads a query's entities");
    for (int i = 0; i < d->params.count && d->pure; i++) {
        const param *p = &d->params.items[i];
        if (c->rows) { // Its queries alone: what it keeps is found by where their rows are, and by nothing else
            if (p->type.kind != TY_QUERY) impure(c, p->at, text("takes '" STR_FMT "' beside a query, and one that goes through rows takes queries alone", STR_ARG(p->name)));
            for (int k = 0; k < p->query.count && d->pure; k++) {
                const param *of = &p->query.items[k];
                if (of->mode == PARAM_MUT) impure(c, of->at, text("can change the rows of '" STR_FMT "'", STR_ARG(p->name)));
                else if (of->previous || of->verified) impure(c, of->at, "reads rows as they were before");
                else if (of->name.len && !whole_in_row(of->type, 0)) impure(c, of->at, text("reads '" STR_FMT "', which holds text or lists", STR_ARG(of->type_name)));
            }
        } else if (p->is_out) {
            impure(c, p->at, text("sets its 'out' parameter '" STR_FMT "'", STR_ARG(p->name)));
        } else if (p->mode != PARAM_READ) {
            impure(c, p->at, text("takes '" STR_FMT "' as 'mut', so it can change the caller's value", STR_ARG(p->name)));
        } else if (outside_type(p->type) && !(c->looks && p->type.kind == TY_WORLD)) {
            impure(c, p->at, outside_type(p->type));
        } else if (p->type.kind == TY_SINGLETON && p->type.decl == c->prog->time && !names_unscaled(c->prog, p)) {
            impure(c, p->at, "reads Time");
        } else if (p->type.kind == TY_SINGLETON && p->type.decl == c->prog->session) {
            impure(c, p->at, "reads the Session");
        }
    }
}

// What the checker found the code to do, itself or through its calls.
static void check_flags(pctx *c)
{
    decl *d = c->code;
    if (d->acts[0] || d->acts[1]) {
        const int side = d->acts[0] ? 0 : 1;
        impure(c, d->acts_at[side], d->acts_what[side] ? d->acts_what[side] : "sends, spawns or changes entities");
    }
    if (d->rolls) impure(c, d->rolls_at, "rolls with Random");
    if (d->reads_seed) impure(c, d->reads_seed_at, "reads Random.seed");
    if (d->reads_tweaks) impure(c, d->at, "reads tweaks, which can change in a dev build");
    if (d->frame_time) impure(c, d->frame_time_at, "reads Frame.dt");
    if (d->view_context) impure(c, d->view_context_at, "reads Devices");
    if (d->uses_io) impure(c, d->io_at, d->io_network ? "reaches the network" : "reads or writes files");
    if (d->render_resources) impure(c, d->render_resources_at, "uses this machine's rendering resources");
    if (d->starts_tasks) impure(c, d->starts_at, d->starts_what ? d->starts_what : "starts a task");
    if (d->uses_workers) impure(c, d->worker_at, "awaits a worker");
    if (d->reaches_extern) impure(c, d->at, "reaches a function written in C");
    if (d->calls_c) impure(c, d->at, "makes engine calls that must keep their order");
    if (c->looks || c->rows || c->rests ? d->world_local || d->world_sets : d->world_match || d->world_local || d->world_sets || d->world_uses.count) impure(c, d->at, "reads the World");
    if ((d->uses_this && !c->rests) || d->uses_owner_world) impure(c, d->at, "reads the entity it runs for");
    if (d->loads_scenes || d->preparation_reads) impure(c, d->at, "loads or reads scenes");
    for (int i = 0; i < DEVICE_WORDS; i++) {
        if (d->device_uses[i]) impure(c, d->at, "reads Devices");
    }
}

// Enqueue helpers once, including cycles. Reuse the purity whitelist, but check a copy so a
// writable buffer never makes its function pure for the optimizer.
void check_native_entries(const program *prog)
{
    pctx c = {.prog = prog, .native = true};
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        if (d->native_entry) calls(&c, d, d->at);
    }
    for (int i = 0; i < c.calls.count; i++) {
        const decl *fn = c.calls.items[i].to;
        if (!has_code(fn) || fn->is_cached || fn->is_build || (!fn->native_entry && !fn->pure)) {
            diag_error_rule(c.calls.items[i].at, "[Native] can't call '" STR_FMT "': %s. Pass plain values to a pure helper",
                       STR_ARG(fn->name), fn->impure_why ? fn->impure_why : "it needs runtime state");
            continue;
        }
        decl copy = *fn;
        c.code = &copy;
        copy.pure = true;
        if (fn->result.kind != TY_VOID && !native_value(fn->result, 0))
            impure(&c, fn->at, "must return a plain value or void");
        for (int k = 0; k < fn->params.count; k++) {
            const param *p = &fn->params.items[k];
            const bool buffer = fn->native_entry && p->type.kind == TY_LIST;
            if (p->is_out || (p->mode != PARAM_READ && !(buffer && p->mode == PARAM_MUT)) ||
                !native_value(buffer ? p->type.decl->fields.items[0].type : p->type, 0))
                impure(&c, p->at, "must take plain values or buffers of plain values");
        }
        check_flags(&c);
        walk_stmt(&c, fn->body);
        if (!copy.pure) diag_error_rule(copy.impure_at, "[Native] can't run '" STR_FMT "' independently: it %s. Pass plain values and index buffers directly",
                                   STR_ARG(fn->name), copy.impure_why);
    }
}

static bool calls_only(const pctx *c, const bool looks)
{
    for (int i = 0; i < c->calls.count; i++) {
        const decl *to = c->calls.items[i].to;
        if (!has_code(to) || !(to->pure || (looks && to->looks))) return false;
    }
    return true;
}

// The functions that are pure but for what they read through a World (decl.looks), once it's known which are pure: gone
// through the same way, as copies, whose own marks stay what keeps them from being pure
static void infer_looks(const program *prog, decl *const *code, const int count)
{
    VEC(pctx) each = {0};
    VEC(decl *) of = {0};
    for (int i = 0; i < count; i++) {
        decl *d = code[i];
        d->looks = false;
        bool reads = false;
        for (int k = 0; k < d->params.count; k++) reads |= d->params.items[k].type.kind == TY_WORLD && d->params.items[k].mode == PARAM_READ;
        if (d->pure || !reads || d->world_sets) continue;
        decl *copy = NEW(decl);
        *copy = *d;
        copy->pure = true;
        pctx c = {.prog = prog, .code = copy, .looks = true};
        check_signature(&c);
        walk_stmt(&c, copy->body);
        check_flags(&c);
        if (!copy->pure) continue;
        d->looks = true;
        vec_push(each, c);
        vec_push(of, d);
    }
    for (bool changed = true; changed;) {
        changed = false;
        for (int i = 0; i < of.count; i++) {
            if (!of.items[i]->looks || calls_only(&each.items[i], true)) continue;
            of.items[i]->looks = false;
            changed = true;
        }
    }
}

// The `cached` functions that aren't pure but give the same while the rows they go through are the same (decl.keeps)
static void infer_keeps(const program *prog, decl *const *code, const int count)
{
    for (int i = 0; i < count; i++) {
        decl *d = code[i];
        d->keeps = false;
        if (!d->is_cached || d->pure || !d->borrows_queries || d->kind != DECL_FUNCTION) continue;
        decl *copy = NEW(decl);
        *copy = *d;
        copy->pure = true;
        pctx c = {.prog = prog, .code = copy, .rows = true};
        check_signature(&c);
        walk_stmt(&c, copy->body);
        check_flags(&c);
        for (int k = 0; k < c.calls.count && copy->pure; k++) {
            const decl *to = c.calls.items[k].to;
            if (!has_code(to) || !to->pure) impure(&c, c.calls.items[k].at, text("calls '" STR_FMT "', which isn't pure", STR_ARG(to->name)));
        }
        d->keeps = copy->pure;
        if (copy->pure) continue;
        d->impure_why = copy->impure_why;
        d->impure_at = copy->impure_at;
        d->impure_through = NULL;
    }
}

// What a [Rests] system takes: components, whose rows say all they hold, and the World, of which its code may ask what
// is above its entity (walk_above)
static void check_rests_signature(pctx *c)
{
    const decl *d = c->code;
    if (d->is_async) impure(c, d->async_at, "runs as a task ('async')");
    for (int i = 0; i < d->params.count && d->pure; i++) {
        const param *p = &d->params.items[i];
        if (p->type.kind == TY_WORLD && p->mode == PARAM_READ) continue;
        if (p->type.kind != TY_COMPONENT) impure(c, p->at, text("takes '" STR_FMT "', which isn't its entity's", STR_ARG(p->name)));
        else if (p->previous || p->verified) impure(c, p->at, "reads rows as they were before");
        else if (p->mode == PARAM_WITH || p->mode == PARAM_WITHOUT) continue;
        else if (p->mode != PARAM_READ && p->mode != PARAM_MUT) impure(c, p->at, text("takes '" STR_FMT "' another way than to read or change it", STR_ARG(p->name)));
        else if (p->type.decl->is_local) impure(c, p->at, text("reads '" STR_FMT "', which is this machine's", STR_ARG(p->type_name)));
        else if (!whole_in_row(p->type, 0)) impure(c, p->at, text("reads '" STR_FMT "', which holds text or lists", STR_ARG(p->type_name)));
    }
}

void infer_rests(program *prog)
{
    for (int i = 0; i < prog->systems.count; i++) {
        decl *d = prog->systems.items[i];
        d->rests_still = false;
        d->rests_above = 0;
        d->rests_why = NULL;
        if (!d->rests || !d->body) continue;
        decl *copy = NEW(decl);
        *copy = *d;
        copy->pure = true;
        copy->impure_why = NULL;
        pctx c = {.prog = prog, .code = copy, .rests = true};
        check_rests_signature(&c);
        walk_stmt(&c, copy->body);
        check_flags(&c);
        for (int k = 0; k < c.calls.count && copy->pure; k++) {
            const decl *to = c.calls.items[k].to;
            if (!has_code(to) || !to->pure) impure(&c, c.calls.items[k].at, text("calls '" STR_FMT "', which isn't pure", STR_ARG(to->name)));
        }
        d->rests_still = copy->pure;
        d->rests_above = copy->pure ? c.above : 0;
        d->rests_why = copy->impure_why;
        d->rests_why_at = copy->impure_at;
    }
}

// What a filter, or what it calls, takes and says of itself. Its reads are its own affair; what it can't read, the
// checker has refused or the walk says
static void check_filter_code(pctx *c)
{
    decl *d = c->code;
    if (d->is_async) impure(c, d->async_at, "runs as a task ('async')");
    else if (d->is_worker) impure(c, d->worker_at, "is a worker");
    for (int i = 0; i < d->params.count && d->pure; i++) {
        const param *p = &d->params.items[i];
        if (p->mode == PARAM_MUT && p->type.kind == TY_WORLD) impure(c, p->at, "can change the World");
        else if (p->type.kind == TY_RECORD) impure(c, p->at, "reads Devices");
    }
    walk_stmt(c, d->body);
    const bool counts = d->acts_what[0] && strcmp(d->acts_what[0], COUNTS_TASKS) == 0; // (The walk finds what else there is)
    if ((d->acts[0] && !counts) || d->acts[1]) {
        const int side = d->acts[0] && !counts ? 0 : 1;
        impure(c, d->acts_at[side], d->acts_what[side] ? d->acts_what[side] : "sends, spawns or changes entities");
    }
    if (d->rolls) impure(c, d->rolls_at, "rolls with Random");
    if (d->frame_time) impure(c, d->frame_time_at, "reads Frame.dt");
    if (d->view_context) impure(c, d->view_context_at, "reads Devices");
    if (d->uses_io) impure(c, d->io_at, d->io_network ? "reaches the network" : "reads or writes files");
    if (d->render_resources) impure(c, d->render_resources_at, "uses this machine's rendering resources");
    if (d->starts_tasks && !(d->starts_what && strcmp(d->starts_what, COUNTS_TASKS) == 0)) impure(c, d->starts_at, d->starts_what ? d->starts_what : "starts a task");
    if (d->uses_workers) impure(c, d->worker_at, "awaits a worker");
    if (d->world_sets) impure(c, d->at, "changes the World");
    if (d->world_local) impure(c, d->at, "reads this machine's own state");
    if (d->loads_scenes || d->preparation_reads) impure(c, d->at, "loads scenes");
}

static void say_filter_error(const decl *f, const decl *of, const loc at, const char *why)
{
    if (of == f) diag_error_rule(at, "filter '" STR_FMT "' %s, and a filter can only read the match", STR_ARG(f->name), why);
    else diag_error_rule(at, "filter '" STR_FMT "' calls '" STR_FMT "', which %s, and a filter can only read the match", STR_ARG(f->name),
                         STR_ARG(of->name), why);
    diag_note("do it in a system: a filter says what this player's machine predicts");
}

#include "filter_objects.inc"

void check_filters(const program *prog)
{
    for (int i = 0; i < prog->filters.count; i++) {
        decl *const f = prog->filters.items[i];
        pctx c = {.prog = prog, .filter = true};
        calls(&c, f, f->at);
        bool said = false;
        for (int k = 0; k < c.calls.count; k++) {
            decl *const to = c.calls.items[k].to;
            decl copy = *to;
            copy.pure = true;
            copy.impure_why = NULL;
            copy.impure_at = to->at;
            c.code = &copy;
            if (to == f || has_code(to)) check_filter_code(&c);
            // (C says with `mut` what it changes, and a filter has nothing it could hand it there)
            else if (!to->is_extern) impure(&c, c.calls.items[k].at, "calls the engine");
            if (copy.pure) continue;
            say_filter_error(f, to, copy.impure_at, copy.impure_why);
            said = true;
            break;
        }
        if (said) continue;
        VEC(const decl *) code = {0};
        for (int k = 0; k < c.calls.count; k++) if (c.calls.items[k].to == f || has_code(c.calls.items[k].to)) vec_push(code, c.calls.items[k].to);
        loc at = f->at;
        const decl *const changes = changes_match_object(code.items, code.count, &at);
        if (changes) say_filter_error(f, changes, at, "can change an object the match has");
    }
}

static void say_cached_errors(const program *prog);

void infer_purity(program *prog)
{
    VEC(decl *) code = {0};
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        if (has_code(d)) vec_push(code, d);
        for (int k = 0; k < d->methods.count; k++) {
            decl *m = d->methods.items[k];
            if (has_code(m)) vec_push(code, m);
            if (m->placement_method && has_code(m->placement_method)) vec_push(code, m->placement_method);
        }
    }
    pctx *each = code.count ? arena_alloc((size_t)code.count * sizeof *each) : NULL;
    for (int i = 0; i < code.count; i++) {
        pctx *c = &each[i];
        c->prog = prog;
        c->code = code.items[i];
        c->code->pure = true; // Until something says otherwise
        c->code->impure_why = NULL;
        c->code->impure_through = NULL;
        check_signature(c);
        walk_stmt(c, c->code->body);
    }
    // A function that calls one that isn't pure isn't either. One that calls
    // itself, or others that call it back, is as pure as the rest of what
    // they all do. Then what the checker's own marks say of the ones still
    // pure, which is nothing unless this file's walk missed something, and
    // the calls again for those.
    for (int pass = 0; pass < 2; pass++) {
        for (bool changed = true; changed;) {
            changed = false;
            for (int i = 0; i < code.count; i++) {
                pctx *c = &each[i];
                if (!c->code->pure) continue;
                for (int k = 0; k < c->calls.count; k++) {
                    const decl *to = c->calls.items[k].to;
                    if (to->pure && has_code(to)) continue;
                    c->code->pure = false;
                    c->code->impure_at = c->calls.items[k].at;
                    c->code->impure_through = to;
                    c->code->impure_why = to->is_extern ? text("calls '" STR_FMT "', which is written in C", STR_ARG(to->name))
                                        : has_code(to)  ? text("calls '" STR_FMT "', which isn't pure", STR_ARG(to->name))
                                                        : text("calls '" STR_FMT "', which the engine runs", STR_ARG(to->name));
                    changed = true;
                    break;
                }
            }
        }
        for (int i = 0; pass == 0 && i < code.count; i++) check_flags(&each[i]);
    }
    infer_looks(prog, code.items, code.count);
    infer_keeps(prog, code.items, code.count);
    say_cached_errors(prog);
}

// ---------------------------------------------------------------------------
// `cached`

// Whether a value of the type holds a grid: a cached function's result is
// copied out to each caller, and a grid is never copied.
static bool holds_grid_in(const type t, type_walk *been)
{
    if (t.kind == TY_GRID) return true;
    // A shared value is held by its handle, and its type may name itself
    if (t.kind == TY_STRUCT && t.decl && t.decl->is_shared) return false;
    if (!t.decl || !type_walk_new(been, t.decl)) return false;
    switch (t.kind) {
    case TY_STRUCT: case TY_LIST: case TY_MAP: case TY_SET: case TY_ARRAY: case TY_OPTIONAL: case TY_FAILABLE:
        for (int i = 0; i < t.decl->fields.count; i++) {
            if (holds_grid_in(t.decl->fields.items[i].type, been)) return true;
        }
        return false;
    default: return false;
    }
}

static bool holds_grid(const type t)
{
    type_walk been = {0};
    return holds_grid_in(t, &been);
}

static void say_cached_errors(const program *prog)
{
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        if (!d->is_cached || d->kind != DECL_FUNCTION || !d->body) continue;
        if (d->return_type.kind == TY_VOID) {
            diag_error_rule(d->cached_at, "'" STR_FMT "' is cached, but it returns nothing", STR_ARG(d->name));
            diag_note("give it a return type, or remove 'cached'");
            suggest_replacement(str_from("cached "), "");
            continue;
        }
        if (d->keeps) {
            const type of = d->return_type.kind == TY_LIST ? d->return_type.decl->fields.items[0].type : d->return_type;
            if (pure_plain_value(of)) continue;
            diag_error_rule(d->cached_at, "'" STR_FMT "' is cached and goes through a query's rows, so it returns a plain value or a list of them", STR_ARG(d->name));
            diag_note("return entities or numbers, such as List<Entity>, or remove 'cached'");
            continue;
        }
        if (!d->pure) {
            // What makes it so, which may be in a function it calls, and the line of each call on the way there
            const decl *cause = d;
            for (int depth = 0; depth < 8 && cause->impure_through && cause->impure_through->impure_why && has_code(cause->impure_through);
                 depth++) {
                cause = cause->impure_through;
            }
            diag_error_rule(d->cached_at, "'" STR_FMT "' is cached, but it isn't pure: it %s", STR_ARG(d->name),
                       cause->impure_why ? cause->impure_why : "has side effects");
            const decl *at = d;
            for (int depth = 0; depth < 8 && at != cause; depth++) {
                diag_note_at(at->impure_at, "%s calls '" STR_FMT "' on line %d", at == d ? "it" : "which",
                             STR_ARG(at->impure_through->name), at->impure_at.line);
                at = at->impure_through;
            }
            diag_note_at(cause->impure_at, cause == d ? "on line %d" : "which does on line %d", cause->impure_at.line);
            diag_note("pass what it needs as read-only parameters, or remove 'cached'");
            continue;
        }
        bool input = false;
        for (int k = 0; k < d->params.count && !input; k++) {
            const param *p = &d->params.items[k];
            if (p->type.kind != TY_INPUT) continue;
            input = true;
            diag_error_rule(p->at, "'" STR_FMT "' is cached, so it can't take the input", STR_ARG(d->name));
            diag_note("pass the fields it reads as values: 'cached float Turn(float2 move)'");
        }
        if (input) continue;
        if (holds_grid(d->return_type)) {
            diag_error_rule(d->cached_at, "'" STR_FMT "' is cached, so it can't return a grid, which can't be copied",
                       STR_ARG(d->name));
            diag_note("return what the caller needs from the grid, or remove 'cached'");
        }
    }
}

const char *purity_summary(const decl *d)
{
    if (!d || !has_code(d)) return NULL;
    if (d->keeps) return "Cached: a repeated call gives the result it remembers, until a row it goes through changes.";
    if (d->pure) {
        return d->is_cached ? "Pure and cached: a repeated call with the same arguments gives the result it "
                              "remembers."
                            : "Pure: its result depends only on its arguments, so repeated calls with the same ones "
                              "run once.";
    }
    if (!d->impure_why) return NULL;
    return text("Not pure: it %s (line %d).", d->impure_why, d->impure_at.line);
}

// ---------------------------------------------------------------------------
// The same expression

static bool same_type(const type a, const type b)
{
    return a.kind == b.kind && a.decl == b.decl;
}

// An entity said to be one of another component, Entity<Enemy>(unit.target), is that entity
static const expr *entity_named(const expr *e)
{
    while (e && e->kind == E_CALL && e->call == CALL_CONSTRUCT && e->type.kind == TY_ENTITY && e->args.count == 1
           && e->args.items[0]->type.kind == TY_ENTITY) e = e->args.items[0];
    return e;
}

// (What its own type says an entity has is no part of which it is)
bool pure_same_entity(const expr *a, const expr *b)
{
    a = entity_named(a);
    b = entity_named(b);
    if (a->kind != b->kind || a->type.decl == b->type.decl) return pure_same_expr(a, b);
    expr as = *a;
    as.type = b->type;
    return pure_same_expr(&as, b);
}

static bool same_args(const expr *a, const expr *b)
{
    if (a->args.count != b->args.count) return false;
    for (int i = 0; i < a->args.count; i++) {
        const expr *x = a->args.items[i], *y = b->args.items[i];
        const bool entities = x && y && x->type.kind == TY_ENTITY && y->type.kind == TY_ENTITY;
        if (!(entities ? pure_same_entity(x, y) : pure_same_expr(x, y))) return false;
    }
    if (a->arg_want.count != b->arg_want.count) return false;
    for (int i = 0; i < a->arg_want.count; i++) {
        if (!same_type(a->arg_want.items[i], b->arg_want.items[i])) return false;
    }
    return true;
}

static bool same_text(const char *a, const char *b)
{
    return a == b || (a && b && strcmp(a, b) == 0);
}

// A comparison whose two sides are held to each other (pure_sort_key): its elements stand for each other, and a variable
// its block declares first is what it was given
static _Thread_local const expr *comparing;

static const expr *compared_value(const expr *e)
{
    while (comparing && e && e->kind == E_NAME && e->bind == BIND_LOCAL && e->local) {
        const stmt *block = comparing->block, *found = NULL;
        for (int i = 0; i < block->stmts.count && block->stmts.items[i]->kind == S_VAR; i++) {
            if (block->stmts.items[i] == e->local) found = e->local;
        }
        if (!found || found->is_mut || !found->value || !same_type(found->type, found->value->type)) break;
        e = found->value;
    }
    return e;
}

bool pure_same_expr(const expr *a, const expr *b)
{
    if (comparing) {
        a = compared_value(a);
        b = compared_value(b);
    } else if (a == b) return true;
    if (!a || !b || a->kind != b->kind || !same_type(a->type, b->type)) return false;
    switch (a->kind) {
    case E_INT: return a->int_value == b->int_value && a->is_long == b->is_long && a->is_char == b->is_char;
    case E_FLOAT: return str_eq(a->text, b->text) && a->is_double == b->is_double && a->is_degrees == b->is_degrees;
    case E_BOOL: return a->bool_value == b->bool_value;
    case E_STRING: return str_eq(a->text, b->text);
    case E_DEFAULT: case E_NULL: case E_THIS: return true;
    case E_NAME:
        if (a->bind != b->bind) return false;
        if (a->bind == BIND_PARAM) return a->param == b->param;
        if (a->bind == BIND_LOCAL && comparing) {
            for (int i = 0; i < 2; i++) {
                if (a->local == comparing->compare[i]) return b->local == comparing->compare[1 - i];
            }
        }
        if (a->bind == BIND_LOCAL) return a->local == b->local;
        if (a->bind == BIND_CONST || a->bind == BIND_ASSET) return a->constant == b->constant && a->asset_reference == b->asset_reference;
        return str_eq(a->name, b->name) && a->type_decl == b->type_decl;
    case E_MEMBER:
        return a->field == b->field && a->swizzle_len == b->swizzle_len && memcmp(a->swizzle, b->swizzle, sizeof a->swizzle) == 0
            && a->enum_member == b->enum_member && same_text(a->c_constant, b->c_constant) && str_eq(a->member, b->member)
            && a->bind == b->bind && a->constant == b->constant && a->asset_ref_value == b->asset_ref_value
            && a->mesh_part == b->mesh_part && a->property == b->property && pure_same_expr(a->object, b->object);
    case E_INDEX:
        return pure_same_expr(a->object, b->object) && pure_same_expr(a->lhs, b->lhs);
    case E_UNARY:
    case E_BINARY:
        return a->op == b->op && a->method == b->method && pure_same_expr(a->lhs, b->lhs)
            && (a->kind == E_UNARY || pure_same_expr(a->rhs, b->rhs));
    case E_CONDITIONAL:
        return pure_same_expr(a->cond, b->cond) && pure_same_expr(a->lhs, b->lhs) && pure_same_expr(a->rhs, b->rhs);
    case E_CALL:
    case E_METHOD:
        if (a->call != b->call || a->method != b->method || a->ctor != b->ctor || !same_text(a->c_callee, b->c_callee)
            || !same_text(a->c_pack, b->c_pack) || !str_eq(a->name, b->name) || !str_eq(a->type_arg, b->type_arg)
            || a->type_decl != b->type_decl || a->skin_operation != b->skin_operation || a->path_operation != b->path_operation
            // (Of the tick's start or of now, and what an Entity<T> must have for its entity to be found)
            || a->world_previous != b->world_previous || a->through != b->through) {
            return false;
        }
        if ((a->object == NULL) != (b->object == NULL)) return false;
        if (a->object && !pure_same_expr(a->object, b->object)) return false;
        return same_args(a, b);
    case E_LITERAL:
        if (a->type_decl != b->type_decl || a->inits.count != b->inits.count) return false;
        for (int i = 0; i < a->inits.count; i++) {
            if (a->inits.items[i].field != b->inits.items[i].field
                || !pure_same_expr(a->inits.items[i].value, b->inits.items[i].value)) return false;
        }
        return true;
    case E_LIST:
        return a->entries == b->entries && a->sized == b->sized && same_args(a, b);
    case E_INTERP:
        if (a->parts.count != b->parts.count || a->formats.count != b->formats.count) return false;
        for (int i = 0; i < a->parts.count; i++) {
            if (!str_eq(a->parts.items[i], b->parts.items[i])) return false;
        }
        for (int i = 0; i < a->formats.count; i++) {
            if (!str_eq(a->formats.items[i], b->formats.items[i])) return false;
        }
        return same_args(a, b);
    default:
        return false;
    }
}

// ---------------------------------------------------------------------------
// Values that stay what they are

// Whether the code can change the world it reads while it runs: a component or
// singleton it was handed read-only is then not sure to stay as it was.
bool code_changes_world(const decl *code)
{
    if (code->world_sets || code->reaches_extern || code->starts_tasks || code->is_async) return true;
    for (int i = 0; i < code->world_uses.count; i++) {
        if (code->world_uses.items[i].writes) return true;
    }
    for (int i = 0; i < code->params.count; i++) {
        const param *p = &code->params.items[i];
        if (p->type.kind == TY_WORLD && p->mode == PARAM_MUT) return true;
        // A query whose rows it can write: one of them may be the entity it runs for
        for (int k = 0; k < p->query.count; k++) {
            if (p->query.items[k].mode == PARAM_MUT) return true;
        }
    }
    return false;
}

static bool plain_number(const type t)
{
    return type_dim(t) > 0 || matrix_dim(t) > 0 || t.kind == TY_BOOL || t.kind == TY_LONG || t.kind == TY_CHAR || t.kind == TY_ENUM
        || t.kind == TY_QUATERNION || t.kind == TY_COLOR || t.kind == TY_RECT || t.kind == TY_ENTITY || t.kind == TY_PLAYER;
}

static bool plain_routine_call(const expr *e)
{
    return (e->kind == E_CALL || e->kind == E_METHOD) && (e->call == CALL_FUNCTION || e->call == CALL_METHOD) && e->method
        && has_code(e->method) && e->method->fails.kind == TY_VOID && !e->block && !e->task_start_value && !e->lambda;
}

bool pure_plain_value(const type t)
{
    return plain_number(t);
}

bool pure_call(const expr *e)
{
    return plain_routine_call(e) && e->method->pure;
}

bool pure_turn(const expr *e)
{
    if (e->type.kind != TY_QUATERNION && matrix_dim(e->type) <= 0) return false;
    if (e->kind == E_BINARY) return !e->method;
    return e->kind == E_METHOD && e->call == CALL_BUILTIN && !e->arg_mut && !e->arg_out && !e->block && names_no_value(e->object)
        && pure_owner_name(e->object->name);
}

bool pure_look(const expr *e)
{
    if ((e->kind != E_CALL && e->kind != E_METHOD) || e->block || e->expected.len || e->arg_order.count) return false;
    if (e->call == CALL_WORLD) return e->args.count == 1 && (str_eq_c(e->name, "Get") || str_eq_c(e->name, "Has"));
    return e->call == CALL_TRANSFORM || e->call == CALL_EXISTS || (plain_routine_call(e) && e->method->looks);
}

// What's asked is whether an expression is made only of names, what's in them and looks (pure_followed_expr), and not
// whether it stays what it is
static _Thread_local bool following;

static bool stable(const decl *code, const expr *e, const bool world_changes)
{
    if (!e) return true;
    if (e->lambda || e->is_out || e->window || (outside_type(e->type) && !(following && e->type.kind == TY_WORLD))) return false;
    switch (e->kind) {
    case E_INT: case E_FLOAT: case E_BOOL: case E_STRING: case E_NULL:
        return true;
    case E_DEFAULT:
        return plain_number(e->type);
    case E_THIS:
        return e->type.kind == TY_ENTITY || e->type.kind == TY_LOCAL_ENTITY || (!following && !code->is_mut_method && !world_changes);
    case E_NAME:
        if (e->bind == BIND_CONST || e->bind == BIND_ASSET) return true;
        if (comparing) return e->bind == BIND_LOCAL || e->bind == BIND_PARAM; // Nothing changes while a list is sorted
        if (following) return (e->bind == BIND_LOCAL && e->local) || (e->bind == BIND_PARAM && e->param && !e->param->task_ref);
        if (e->bind == BIND_LOCAL) {
            const stmt *local = e->local;
            // One that isn't `mut` never changes. Not a for's own variable, which its step changes, a query's
            // row, which reads the world as it is, or one an `is` or an `out` argument declares partway through
            // a statement.
            if (!local || local->is_mut || local->loop_var || local->query || local->out_decl || local->delayed
                || local->discard) return false;
            if (local->kind == S_VAR) return local->value != NULL;
            return local->kind == S_FOREACH && !local->parallel;
        }
        if (e->bind == BIND_PARAM) {
            const param *p = e->param;
            if (!p || p->mode != PARAM_READ || p->is_out || p->task_ref || p->verified || p->placement_local) return false;
            // A function's own copy; but a list may be its caller's, and a system's component or singleton is
            // the world's, which stays as it was unless the code changes the world
            if (plain_number(p->type) || p->type.kind == TY_STRING) return true;
            return !world_changes;
        }
        return false;
    case E_MEMBER:
        if (e->property || e->local_field || e->edge != EDGE_NONE || e->typed_text || e->task_completion || e->mesh_part)
            return false;
        if (names_no_value(e->object)) {
            if (e->enum_member || e->bind == BIND_CONST || e->bind == BIND_ASSET) return true;
            return e->object->bind == BIND_NONE && pure_owner_name(e->object->name) && e->c_constant != NULL;
        }
        return e->object && stable(code, e->object, world_changes);
    case E_INDEX:
        return e->object && stable(code, e->object, world_changes) && stable(code, e->lhs, world_changes);
    case E_UNARY:
        return (!e->method || (e->method->pure && has_code(e->method))) && stable(code, e->lhs, world_changes);
    case E_BINARY:
        return (!e->method || (e->method->pure && has_code(e->method))) && stable(code, e->lhs, world_changes)
            && stable(code, e->rhs, world_changes);
    case E_CONDITIONAL:
        return stable(code, e->cond, world_changes) && stable(code, e->lhs, world_changes) && stable(code, e->rhs, world_changes);
    case E_LITERAL:
        // (Each one worked out is an object of its own)
        if ((e->type.kind == TY_STRUCT && e->type.decl && e->type.decl->is_shared) || makes_objects(e->type)) return false;
        for (int i = 0; i < e->inits.count; i++) {
            if (!stable(code, e->inits.items[i].value, world_changes)) return false;
        }
        return true;
    case E_LIST:
    case E_INTERP:
        if (e->sized && makes_objects(e->type.decl->fields.items[0].type)) return false;
        for (int i = 0; i < e->args.count; i++) {
            if (!stable(code, e->args.items[i], world_changes)) return false;
        }
        return true;
    case E_CALL:
    case E_METHOD: {
        if (e->block || e->task_start_value || e->io_operation) return false;
        bool ok = false;
        if (e->call == CALL_CONSTRUCT) ok = true;
        else if (e->call == CALL_BUILTIN) ok = e->kind == E_METHOD && names_no_value(e->object) && pure_owner_name(e->object->name);
        else if (e->call == CALL_TEXT) ok = true;
        else if (e->call == CALL_WORLD) ok = (comparing || following) && !e->expected.len && (str_eq_c(e->name, "Get") || str_eq_c(e->name, "Has"));
        else if (following && pure_look(e)) ok = true;
        else if (e->call == CALL_LIST) ok = str_eq_c(e->name, "Contains") || str_eq_c(e->name, "IndexOf");
        else if (e->call == CALL_MAP) ok = str_eq_c(e->name, "Has") || str_eq_c(e->name, "Get");
        else ok = pure_call(e);
        if (!ok) return false;
        if (e->object && e->call != CALL_WORLD && !names_no_value(e->object) && !stable(code, e->object, world_changes)) return false;
        for (int i = 0; i < e->args.count; i++) {
            if (!stable(code, e->args.items[i], world_changes)) return false;
        }
        return true;
    }
    default:
        return false;
    }
}

bool pure_stable_expr(const decl *code, const expr *e)
{
    return stable(code, e, code_changes_world(code));
}

bool pure_followed_expr(const expr *e)
{
    following = true;
    const bool ok = stable(NULL, e, true);
    following = false;
    return ok;
}

// ---------------------------------------------------------------------------
// A sort by a key

bool pure_sort_reads(const expr *sort, const expr *e, const stmt *local)
{
    if (!e) return false;
    if (e->kind == E_NAME && e->bind == BIND_LOCAL) {
        if (e->local == local) return true;
        for (int i = 0; i < sort->block->stmts.count && sort->block->stmts.items[i]->kind == S_VAR; i++) {
            if (sort->block->stmts.items[i] == e->local) return pure_sort_reads(sort, e->local->value, local);
        }
        return false;
    }
    if (pure_sort_reads(sort, e->object, local) || pure_sort_reads(sort, e->lhs, local) || pure_sort_reads(sort, e->rhs, local)
        || pure_sort_reads(sort, e->cond, local)) return true;
    for (int i = 0; i < e->args.count; i++) {
        if (pure_sort_reads(sort, e->args.items[i], local)) return true;
    }
    for (int i = 0; i < e->inits.count; i++) {
        if (pure_sort_reads(sort, e->inits.items[i].value, local)) return true;
    }
    return false;
}

// The variable or parameter a list is, or is a part of: the list being sorted moves under what reads it
static const void *sorted_root(const expr *e)
{
    while (e && (e->kind == E_MEMBER || e->kind == E_INDEX)) e = e->object;
    if (!e || e->kind != E_NAME) return NULL;
    return e->bind == BIND_LOCAL ? (const void *)e->local : e->bind == BIND_PARAM ? (const void *)e->param : NULL;
}

static bool reads_root(const expr *e, const void *root)
{
    if (!e) return false;
    if (e->kind == E_NAME) {
        const expr *value = compared_value(e);
        return value != e ? reads_root(value, root) : sorted_root(e) == root;
    }
    if (reads_root(e->object, root) || reads_root(e->lhs, root) || reads_root(e->rhs, root) || reads_root(e->cond, root)) return true;
    for (int i = 0; i < e->args.count; i++) {
        if (reads_root(e->args.items[i], root)) return true;
    }
    for (int i = 0; i < e->inits.count; i++) {
        if (reads_root(e->inits.items[i].value, root)) return true;
    }
    return false;
}

static bool whole_number(const expr *e, const int value)
{
    if (e->kind == E_UNARY && e->op == T_MINUS && !e->method) return e->lhs->kind == E_INT && e->lhs->int_value == -(long long)value;
    return e->kind == E_INT && e->int_value == value;
}

// The two sides of `x < y` or `y > x`, the one that goes first by it first
typedef struct sides {
    const expr *first;
    const expr *second;
    bool ties; // Asked only where the two are not equal
} sides;

static sides less(const expr *e)
{
    if (e->kind != E_BINARY || e->method || (e->op != T_LT && e->op != T_GT)) return (sides){0};
    return e->op == T_LT ? (sides){e->lhs, e->rhs, false} : (sides){e->rhs, e->lhs, false};
}

// `value < 0` (or `> 0`) where the value is how C#'s CompareTo of two numbers is written, `x < y ? -1 : x > y ? 1 : 0`,
// or that of one key where two differ and another's where they don't, `x != y ? (that) : ...`
static sides less_than_zero(const expr *value, const bool above)
{
    if (value->kind == E_METHOD && value->call == CALL_TEXT && same_text(value->c_callee, "purr_str_compare") && value->args.count == 1) {
        const expr *text = value->object, *with = value->args.items[0];
        return above ? (sides){with, text, false} : (sides){text, with, false};
    }
    if (value->kind != E_CONDITIONAL) return (sides){0};
    const expr *cond = value->cond, *other = value->rhs;
    if (cond->kind == E_BINARY && cond->op == T_NE && !cond->method) {
        sides s = less_than_zero(value->lhs, above);
        if (!s.first || !((pure_same_expr(cond->lhs, s.first) && pure_same_expr(cond->rhs, s.second))
                          || (pure_same_expr(cond->lhs, s.second) && pure_same_expr(cond->rhs, s.first)))) return (sides){0};
        s.ties = true;
        return s;
    }
    const sides one = less(cond);
    if (!one.first || other->kind != E_CONDITIONAL) return (sides){0};
    const sides two = less(other->cond);
    const int sign = whole_number(value->lhs, -1) ? -1 : whole_number(value->lhs, 1) ? 1 : 0;
    // (The second asks the first's question the other way round. The sides are one code of the two elements, so each is
    // held to the other's element)
    if (!sign || !two.first || !whole_number(other->lhs, -sign) || !whole_number(other->rhs, 0)
        || !pure_same_expr(one.first, two.first) || !pure_same_expr(one.second, two.second)) return (sides){0};
    return (sign < 0) != above ? one : two;
}

static sides answer(const expr *e)
{
    if (e && e->kind == E_BINARY && !e->method && (e->op == T_LT || e->op == T_GT) && whole_number(e->rhs, 0)) {
        const sides s = less_than_zero(e->lhs, e->op == T_GT);
        if (s.first) return s;
    }
    return e ? less(e) : (sides){0};
}

static const expr *returned(const stmt *s)
{
    while (s && s->kind == S_BLOCK && s->stmts.count == 1) s = s->stmts.items[0];
    return s && s->kind == S_RETURN ? s->value : NULL;
}

sort_by_key pure_sort_key(const expr *sort)
{
    sort_by_key out = {0};
    const stmt *block = sort->block, *a = sort->compare[0], *b = sort->compare[1];
    int at = 0;
    while (at < block->stmts.count && block->stmts.items[at]->kind == S_VAR) at++;
    if (at == block->stmts.count) return out;
    const stmt *s = block->stmts.items[at];
    comparing = sort;
    sides found = {0};
    if (s->kind == S_RETURN) {
        found = answer(s->value);
    } else if (s->kind == S_IF && s->cond && s->cond->kind == E_BINARY && s->cond->op == T_NE && !s->cond->method) {
        const expr *cond = s->cond;
        found = answer(returned(s->then_stmt));
        if (found.first && !((pure_same_expr(cond->lhs, found.first) && pure_same_expr(cond->rhs, found.second))
                             || (pure_same_expr(cond->lhs, found.second) && pure_same_expr(cond->rhs, found.first)))) found.first = NULL;
        found.ties = true;
    }
    if (found.first) {
        const bool up = pure_sort_reads(sort, found.first, a);
        const expr *key = up ? found.first : found.second, *other = up ? found.second : found.first;
        const type t = key->type;
        const void *root = sorted_root(sort->object);
        const bool sorts = t.kind == TY_INT || t.kind == TY_BYTE || t.kind == TY_CHAR || t.kind == TY_ENUM || t.kind == TY_LONG
                         || t.kind == TY_FLOAT || t.kind == TY_DOUBLE || t.kind == TY_STRING;
        if (sorts && root && pure_sort_reads(sort, key, a) && !pure_sort_reads(sort, key, b) && pure_sort_reads(sort, other, b)
            && !pure_sort_reads(sort, other, a) && pure_same_expr(key, other) && !reads_root(key, root)
            && stable(NULL, key, false)) {
            out = (sort_by_key){key, !up, found.ties};
        }
        // The variables it is written by are worked out for each element too
        for (int i = 0; i < at && out.key; i++) {
            const stmt *local = block->stmts.items[i];
            if (local->is_mut || !local->value || local->query || local->out_decl
                || (!pure_sort_reads(sort, local->value, b) && !stable(NULL, local->value, false))) out.key = NULL;
        }
    }
    comparing = NULL;
    return out;
}
