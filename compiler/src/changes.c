#include "changes.h"

#include "find.h"
#include "made.h"
#include "purity.h"
#include "types.h"

// What code changes: see changes.h.

static bool held_type(const type t)
{
    return (t.kind == TY_COMPONENT || t.kind == TY_SINGLETON) && t.decl;
}

static bool type_shared(const type t) { return t.kind == TY_STRUCT && t.decl && t.decl->is_shared; }

static void anything(change_seen *seen, void *with)
{
    seen(&(change){.anything = true}, with);
}

// A place that's written: the component or singleton it's in, or the local
static void place(const expr *e, change_seen *seen, void *with)
{
    const field *in = NULL;
    for (; e; e = e->object) {
        // (A component in a local is the local's own copy: `out var bag`)
        const bool own = e->kind == E_NAME && e->bind == BIND_LOCAL && e->local && e->local->kind == S_VAR && !e->local->query;
        if (held_type(e->type) && !own) {
            seen(&(change){.of = e->type.decl, .in = in}, with);
            return;
        }
        if (e->kind == E_MEMBER && !e->property && !e->local_field) {
            if (e->field) in = e->field;
            if (type_shared(e->object->type)) {
                seen(&(change){.object = e->object->type.decl, .in = in}, with);
                return;
            }
            continue;
        }
        if (e->kind == E_INDEX) continue;
        const stmt *local = e->kind == E_NAME && e->bind == BIND_LOCAL ? e->local : NULL;
        if (!local || local->query) break;
        // An element of what a loop goes through is written there
        if (local->kind == S_FOREACH && !local->value) break;
        seen(&(change){.local = local}, with);
        if (local->kind == S_FOREACH) place(local->value, seen, with);
        return;
    }
    // A caller's variable, a method's own fields, or what isn't known
    seen(&(change){.anything = true, .param = e && e->kind == E_NAME && e->bind == BIND_PARAM ? e->param : NULL}, with);
}

// Whether a function is C, or calls it, and is handed the World to change, whole. Any other C changes what it's handed and
// what's its own, as its declaration says: the schedule goes by that too.
static bool world_in_c(const decl *m)
{
    for (int i = 0; (m->is_extern || m->reaches_extern) && i < m->params.count; i++) {
        if (m->params.items[i].type.kind == TY_WORLD && m->params.items[i].mode != PARAM_READ) return true;
    }
    return m->calls_c && !m->reaches_extern;
}

// A function of the game's: what it writes through its World, and of what it's handed
static void routine(const expr *e, const decl *m, change_seen *seen, void *with)
{
    if (!m) {
        anything(seen, with);
        return;
    }
    if (m->pure || m->looks) return;
    if ((!m->body && !m->is_extern) || world_in_c(m) || m->is_async || m->is_worker || m->starts_tasks || m->asks_tasks || m->acts[0]
        || m->acts[1] || m->spawns || m->loads_scenes || m->takes_action || m->borrows_queries || m->is_virtual || m->is_override || m->replaced_by
        || mask_any(m->shared_writes) || mask_any(m->shared_allocs) || mask_any(m->shared_rcs)
        || e->args.count > m->params.count || (m->is_mut_method && !e->object)) {
        anything(seen, with);
        return;
    }
    for (int i = 0; i < m->world_uses.count; i++) {
        if (m->world_uses.items[i].writes) seen(&(change){.of = m->world_uses.items[i].component}, with);
    }
    if (m->is_mut_method) place(e->object, seen, with);
    for (int i = 0; i < m->params.count; i++) {
        const param *p = &m->params.items[i];
        if ((p->mode == PARAM_READ && !p->is_out) || p->type.kind == TY_WORLD || p->ref) continue; // (A name it only reads: refs.h)
        if (i < e->args.count) place(e->args.items[i], seen, with);
        else anything(seen, with);
    }
}

static bool named(const expr *e, const char *const *names)
{
    for (; *names; names++) if (str_eq_c(e->name, *names)) return true;
    return false;
}

static void call(const expr *e, change_seen *seen, void *with)
{
    static const char *const list_reads[] = {"Contains", "IndexOf", NULL}, *const map_reads[] = {"Has", "Get", "TryGet", NULL};
    if (e->io_operation || e->web_fetch || e->storage_flush || e->storage_await || e->task_start_value) {
        anything(seen, with);
        return;
    }
    // (Whatever a call is, an argument it's handed to change is changed)
    for (int i = 0; i < e->args.count; i++) {
        if ((i < 32 && ((e->arg_mut | e->arg_out) >> i & 1u)) || e->args.items[i]->is_out) place(e->args.items[i], seen, with);
    }
    switch (e->call) {
    case CALL_CONSTRUCT: case CALL_ENUM_COUNT: case CALL_ENUM_VALUES: case CALL_TEXT: case CALL_JSON: case CALL_GRID_BYTES:
    case CALL_NEW_GRID: case CALL_NEW_MESH: case CALL_MESH_DECODE: case CALL_TRANSFORM: case CALL_EXISTS: case CALL_IS_PREPARED:
    case CALL_SCENE_OF: case CALL_PLAYER_CAMERA: case CALL_EXPECTED:
    case CALL_ROLL: // The match's dice are read by nothing else
        return;
    case CALL_LIST:
        if (!named(e, list_reads)) place(e->object, seen, with);
        return;
    case CALL_MAP:
        if (!named(e, map_reads)) place(e->object, seen, with);
        return;
    case CALL_GRID: case CALL_RANDOM:
        place(e->object, seen, with);
        return;
    case CALL_BUILTIN: // A value's own (at.Normalized()), Math's and the like, and the log's: another is the engine's, which isn't looked into
        if (e->kind == E_METHOD && (!names_no_value(e->object) || pure_owner_name(e->object->name) || str_eq_c(e->object->name, "Debug"))) return;
        break;
    case CALL_WORLD:
        if (str_eq_c(e->name, "Set") || str_eq_c(e->name, "Edit")) seen(&(change){.of = e->type_decl}, with);
        return;
    case CALL_FUNCTION: case CALL_METHOD:
        if (e->block) break; // It runs the caller's code
        routine(e, e->method, seen, with);
        return;
    default:
        break;
    }
    anything(seen, with);
}

void changes_of_expr(const expr *e, change_seen *seen, void *with)
{
    switch (e->kind) {
    case E_CALL:
    case E_METHOD:
        call(e, seen, with);
        return;
    case E_STEP:
        place(e->lhs, seen, with);
        return;
    case E_AWAIT: // Ticks go by
        anything(seen, with);
        return;
    case E_MEMBER:
        if (e->property) routine(e, e->property->get, seen, with);
        return;
    case E_UNARY:
    case E_BINARY:
        if (e->method) routine(e, e->method, seen, with);
        return;
    default:
        return;
    }
}

void changes_of_stmt(const stmt *s, change_seen *seen, void *with)
{
    if (s->kind == S_ASSIGN) {
        if (s->operator_decl && !s->operator_decl->pure) anything(seen, with);
        if (!s->property_set) place(s->target, seen, with); // (A property's setter is a call, which the walk comes to)
    }
}

typedef struct told {
    change_seen *seen;
    void *with;
} told;

static void tell_expr(const expr *e, void *with)
{
    const told *t = with;
    changes_of_expr(e, t->seen, t->with);
}

static void tell_stmt(const stmt *s, void *with)
{
    const told *t = with;
    changes_of_stmt(s, t->seen, t->with);
}

void changes_in_expr(const expr *e, change_seen *seen, void *with)
{
    told t = {seen, with};
    each_in_expr(e, &(each_in){tell_expr, tell_stmt, &t});
}

void changes_in_stmt(const stmt *s, change_seen *seen, void *with)
{
    told t = {seen, with};
    each_in_stmt(s, &(each_in){tell_expr, tell_stmt, &t});
}

// ---------------------------------------------------------------------------

static bool meets_parts(const change *c, const expr *e)
{
    if (change_meets(c, e->object) || change_meets(c, e->lhs) || change_meets(c, e->rhs) || change_meets(c, e->cond)) return true;
    for (int i = 0; i < e->args.count; i++) if (change_meets(c, e->args.items[i])) return true;
    for (int i = 0; i < e->inits.count; i++) if (change_meets(c, e->inits.items[i].value)) return true;
    return false;
}

bool change_meets(const change *c, const expr *e)
{
    if (!e) return false;
    if (c->anything) return true;
    if (c->object) {
        if (e->kind == E_MEMBER && e->object && type_shared(e->object->type) && e->object->type.decl == c->object && (!c->in || !e->field || e->field == c->in)) return true;
        return e->stored || meets_parts(c, e);
    }
    if (c->local) return (e->kind == E_NAME && e->bind == BIND_LOCAL && e->local == c->local) || meets_parts(c, e);
    // (The tick's start is what it is, whatever the tick changes)
    if (held_type(e->type) && e->type.decl == c->of && !e->world_previous) return true;
    // One field of the component changes nothing of another
    if (e->kind == E_MEMBER && e->object && held_type(e->object->type) && e->object->type.decl == c->of && e->field && c->in && e->field != c->in) {
        return meets_parts(c, e->object);
    }
    if ((e->kind == E_CALL || e->kind == E_METHOD) && e->call == CALL_TRANSFORM && e->type_decl == c->of) return true;
    if (made_look_goes_by(e, c->of)) return true; // One just spawned is as what it goes by has it: a body where its Transform is
    if (e->method) {
        for (int i = 0; i < e->method->world_uses.count; i++) if (e->method->world_uses.items[i].component == c->of) return true;
    }
    return meets_parts(c, e);
}
