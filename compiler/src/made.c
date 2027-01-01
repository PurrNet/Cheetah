#include "made.h"

#include "find.h"
#include "say.h"
#include "types.h"

// What can hold the handle of an entity the run made: a local (its S_VAR or its loop), a parameter, a field of any value
// of its type, and what a function returns or is a method of (keys of its own, below)
typedef struct cells {
    const void **at; // An open table of `room` places
    int count, room;
} cells;

// The components a run may have added so far: to any entity; and, of a step of a foreach over a query, to its row's own and
// each to its own by the steps before it (made_adds.inc)
typedef struct adds_so_far {
    comp_mask any, own, rows;
} adds_so_far;

// A piece of code, once for the program: whether its own text spawns, and what it calls
typedef struct piece {
    decl *code;
    bool spawns;
    VEC(struct piece *) calls;
    int run; // The last run that got to it
    // The components it may add, and those it asks for after they may have been, itself or in what it calls: of the entity
    // each of its parameters is, and of any other. `asks_itself`: what its own text asks for (made_adds.inc)
    comp_mask adds, asks, asks_itself;
    comp_mask *adds_to, *asks_to;
    VEC(const expr *) sites; // Its calls of functions
    // What a run may have added as it starts, and the parameters that are always the row's entity where a step calls it
    adds_so_far starts;
    uint64_t starts_row;
    bool seen; // Gone through since that last changed
} piece;

typedef struct pieces {
    piece **at; // An open table of `room` places, by the code
    int count, room;
    int runs;
} pieces;

typedef struct flow {
    cells held;
    VEC(piece *) reach; // The run's code: its own, then every function it gets to
    decl *code; // Whose text is being gone through
    VEC(decl *) looked; // The components with a [Made] function it looks at
    loc look; // ...and the first call that does
    bool beneath[2]; // It can put one it made under an entity that has a row, of the match and local
    bool over[2];    // ...and one that has a row under one it made
    bool changed;
    bool marked;
} flow;

// ---------------------------------------------------------------------------
// The places

static int start_of(const void *key, const int room)
{
    return (int)(((uint64_t)(uintptr_t)key * UINT64_C(0x9E3779B97F4A7C15)) >> 33) & (room - 1);
}

static int place_of(const cells *c, const void *key)
{
    int at = start_of(key, c->room);
    while (c->at[at] && c->at[at] != key) at = (at + 1) & (c->room - 1);
    return at;
}

static bool held(const flow *f, const void *key)
{
    return key && f->held.count && f->held.at[place_of(&f->held, key)] != NULL;
}

static void hold(flow *f, const void *key)
{
    cells *c = &f->held;
    if (!key || held(f, key)) return;
    if (c->count * 2 >= c->room) {
        const cells was = *c;
        c->room = was.room ? was.room * 2 : 64;
        c->at = arena_alloc(sizeof(*c->at) * (size_t)c->room);
        memset(c->at, 0, sizeof(*c->at) * (size_t)c->room);
        for (int i = 0; i < was.room; i++) if (was.at[i]) c->at[place_of(c, was.at[i])] = was.at[i];
    }
    c->at[place_of(c, key)] = key;
    c->count++;
    f->changed = true;
}

// What a function returns, and the entity its value is of, where it's a component's method
static const void *returned(const decl *m)
{
    return m;
}

static const void *whose(const decl *m)
{
    return m ? (const char *)m + 1 : NULL;
}

// ---------------------------------------------------------------------------
// The values

static bool can_hold_in(const type t, type_walk *been)
{
    if (t.kind == TY_ENTITY || t.kind == TY_LOCAL_ENTITY) return true;
    switch (t.kind) {
    case TY_LIST: case TY_MAP: case TY_SET: case TY_GRID: case TY_ARRAY: case TY_STRUCT: case TY_EVENT: case TY_OPTIONAL: case TY_FAILABLE:
        break;
    default:
        return false;
    }
    if (!t.decl || !type_walk_new(been, t.decl)) return false;
    for (int i = 0; t.decl && i < t.decl->fields.count; i++) if (can_hold_in(t.decl->fields.items[i].type, been)) return true;
    return false;
}

static bool can_hold(const type t)
{
    type_walk been = {0};
    return can_hold_in(t, &been);
}

static bool is_component(const expr *e)
{
    return e && e->type.kind == TY_COMPONENT;
}

static bool made(const flow *f, const expr *e);

// Whether the entity a component's value is of can be one the run made: an Edit's name for it, what Get gives, a
// function's parameter for either, a method's own, and a local or what a function returns that was given such a value
static bool of_made(const flow *f, const expr *e)
{
    if (!e) return false;
    if (e->kind == E_NAME && e->bind == BIND_LOCAL) return held(f, e->local);
    if (e->kind == E_CONDITIONAL) return of_made(f, e->lhs) || of_made(f, e->rhs);
    if (e->kind == E_NAME && e->bind == BIND_PARAM && e->param) {
        if (e->param->edit) return e->param->edit->args.count && made(f, e->param->edit->args.items[0]);
        return held(f, e->param);
    }
    if (e->kind == E_METHOD && e->call == CALL_WORLD && !e->world_previous) return e->args.count && made(f, e->args.items[0]);
    return (e->kind == E_CALL || e->kind == E_METHOD) && e->method && held(f, returned(e->method));
}

// ...or a value holds a handle to one
static bool gives_made(const flow *f, const expr *e)
{
    return is_component(e) ? of_made(f, e) : made(f, e);
}

// A field the prefab fills with what is under it (`barrel = Barrel`): of a made entity, that is made too
static bool made_part(const flow *f, const expr *e)
{
    return e->field->names_part && e->object && gives_made(f, e->object);
}

bool looks_under(const expr *e)
{
    static const char *const names[] = {"FirstChild", "NextSibling", "ChildCount", "Child", "NextUnder"};
    for (size_t i = 0; e->call == CALL_TRANSFORM && i < sizeof names / sizeof names[0]; i++) if (str_eq_c(e->name, names[i])) return true;
    return false;
}

// ...or for what is above one: its parent, or a place that goes by it
static bool looks_above(const expr *e)
{
    static const char *const names[] = {"Parent", "LocalToWorld", "ParentToWorld", "ParentTurn", "ParentFlips", "ParentPoint"};
    for (size_t i = 0; e->call == CALL_TRANSFORM && i < sizeof names / sizeof names[0]; i++) if (str_eq_c(e->name, names[i])) return true;
    return false;
}

bool looks_moved(const expr *e, const bool beneath, const bool over)
{
    return ((beneath || over) && looks_under(e)) || (over && looks_above(e));
}

// Whether an entity is one the run made whatever happened: a Spawn, or a local that is only ever one
static bool surely_made(const expr *e)
{
    if (e->kind == E_NAME && e->bind == BIND_LOCAL && e->local && e->local->kind == S_VAR && !e->local->is_mut && !e->local->loop_var && !e->local->out_decl
        && !e->local->delayed && e->local->value) e = e->local->value;
    return e->call == CALL_SPAWN || e->call == CALL_LOAD;
}

static bool any_made(const flow *f, const expr *const *items, const int count)
{
    for (int i = 0; i < count; i++) if (made(f, items[i])) return true;
    return false;
}

static bool made(const flow *f, const expr *e)
{
    if (!e || !can_hold(e->type)) return false;
    switch (e->kind) {
    case E_THIS:
        return held(f, whose(f->code));
    case E_NAME:
        return e->bind == BIND_LOCAL ? held(f, e->local) : e->bind == BIND_PARAM ? held(f, e->param) : held(f, e->field);
    case E_MEMBER:
        if (e->field) return held(f, e->field) || made_part(f, e);
        return gives_made(f, e->object);
    case E_CALL:
    case E_METHOD:
        if (e->call == CALL_SPAWN || e->call == CALL_LOAD) return true;
        if (e->method) return held(f, returned(e->method));
        if (f->beneath[e->local_world] && looks_under(e)) return true;
        if (f->over[e->local_world] && looks_above(e)) return true; // (The parent of one with a row, too)
        return made(f, e->object) || any_made(f, (const expr *const *)e->args.items, e->args.count);
    case E_LITERAL: // Its fields hold what it's given
    case E_IS:
        return false;
    default:
        return made(f, e->object) || made(f, e->lhs) || made(f, e->rhs) || any_made(f, (const expr *const *)e->args.items, e->args.count);
    }
}

// A place is given such a handle, or something that holds one
static void put(flow *f, const expr *place)
{
    for (const expr *e = place; e; e = e->object) {
        if (e->field && (e->kind == E_MEMBER || e->kind == E_NAME)) {
            hold(f, e->field);
            return;
        }
        if (e->kind != E_NAME) continue;
        if (e->bind == BIND_PARAM) hold(f, e->param);
        if (e->bind != BIND_LOCAL || !e->local) return;
        hold(f, e->local);
        if (e->local->kind != S_FOREACH) return;
        e = e->local->value; // An element of what the loop goes through
        if (!e) return;
        put(f, e);
        return;
    }
}

// ---------------------------------------------------------------------------
// The code

static decl *runs(decl *m)
{
    while (m && m->replaced_by) m = m->replaced_by;
    return m;
}

static piece *piece_of(pieces *all, decl *code);

typedef struct gone_through {
    pieces *all;
    piece *of;
} gone_through;

static void calls(gone_through *g, decl *m)
{
    if (!m || m->is_extern || !m->body) return;
    piece *to = piece_of(g->all, m);
    for (int i = 0; i < g->of->calls.count; i++) if (g->of->calls.items[i] == to) return;
    vec_push(g->of->calls, to);
}

static void piece_expr(const expr *e, void *with)
{
    gone_through *g = with;
    if (e->call == CALL_SPAWN || e->call == CALL_LOAD) g->of->spawns = true;
    if (!e->method) return;
    calls(g, e->method);
    calls(g, runs(e->method));
}

static void piece_stmt(const stmt *s, void *with)
{
    if (s->operator_decl) calls(with, s->operator_decl);
}

static piece *piece_of(pieces *all, decl *code)
{
    if (all->count * 2 >= all->room) {
        const pieces was = *all;
        all->room = was.room ? was.room * 2 : 256;
        all->at = arena_alloc(sizeof(*all->at) * (size_t)all->room);
        memset(all->at, 0, sizeof(*all->at) * (size_t)all->room);
        for (int i = 0; i < was.room; i++) {
            if (!was.at[i]) continue;
            int to = start_of(was.at[i]->code, all->room);
            while (all->at[to]) to = (to + 1) & (all->room - 1);
            all->at[to] = was.at[i];
        }
    }
    int at = start_of(code, all->room);
    for (; all->at[at]; at = (at + 1) & (all->room - 1)) if (all->at[at]->code == code) return all->at[at];
    piece *p = NEW(piece);
    p->code = code;
    all->at[at] = p;
    all->count++;
    each_in_stmt(code->body, &(each_in){piece_expr, piece_stmt, &(gone_through){all, p}});
    return p;
}

static void hand(flow *f, const expr *e, decl *m)
{
    for (int i = 0; i < m->params.count && i < e->args.count; i++) {
        const param *p = &m->params.items[i];
        const expr *arg = e->args.items[i];
        if (gives_made(f, arg)) hold(f, p);
        if ((p->mode == PARAM_MUT || p->is_out) && !is_component(arg) && held(f, p)) put(f, arg);
    }
    if (m->uses_this && (e->task_for ? of_made(f, e->task_for) : e->kind == E_CALL ? held(f, whose(f->code)) : of_made(f, e->object))) hold(f, whose(m));
    if (held(f, returned(m))) hold(f, returned(e->method));
}

static void flow_expr(const expr *e, void *with)
{
    flow *f = with;
    for (int i = 0; i < e->inits.count; i++) if (e->inits.items[i].field && made(f, e->inits.items[i].value)) hold(f, e->inits.items[i].field);
    if (e->kind == E_IS && made(f, e->lhs)) hold(f, e->binding);
    if (e->kind != E_CALL && e->kind != E_METHOD) return;
    if (e->call == CALL_PARENT && !f->beneath[e->local_world] && e->args.items[0]->kind != E_DEFAULT && !surely_made(e->args.items[0]) && made(f, e->object)) {
        f->beneath[e->local_world] = f->changed = true;
    }
    if (e->call == CALL_PARENT && !f->over[e->local_world] && !surely_made(e->object) && made(f, e->args.items[0])) {
        f->over[e->local_world] = f->changed = true;
    }
    if (e->method) {
        hand(f, e, e->method);
        if (e->method->replaced_by) hand(f, e, runs(e->method));
        return;
    }
    const bool given = any_made(f, (const expr *const *)e->args.items, e->args.count);
    if (given && e->call == CALL_WORLD && !e->world_previous && e->args.count > 1 && e->args.items[1]->is_out) put(f, e->args.items[1]); // world.TryGet<Hand>(made, out var hand)
    if (given && e->object && can_hold(e->object->type)) put(f, e->object); // list.Add(made)
    if (!made(f, e->object)) return;
    for (int i = 0; i < e->args.count; i++) if (e->args.items[i]->is_out) put(f, e->args.items[i]); // map.TryGet(key, out var made)
    for (int i = 0; i < e->lambda_params.count; i++) hold(f, &e->lambda_params.items[i]);
}

static void flow_stmt(const stmt *s, void *with)
{
    flow *f = with;
    if ((s->kind == S_VAR || s->kind == S_FOREACH) && gives_made(f, s->value)) hold(f, s);
    if (s->kind == S_ASSIGN && !s->property_set && gives_made(f, s->value)) put(f, s->target);
    if (s->kind == S_RETURN && gives_made(f, s->value)) hold(f, returned(f->code));
}

// Whether a call takes a component's value: one that asks only whether it's there doesn't, nor what is under what
static bool takes_value(const expr *e)
{
    if (e->call == CALL_TRANSFORM) return str_eq_c(e->name, "LocalToWorld") || reads_above_alone(e->name) || str_eq_c(e->name, "ParentPoint");
    return e->call == CALL_WORLD && e->type_decl && !str_eq_c(e->name, "Has");
}

// The [Made] function a look runs first
static const decl *made_by_of(const expr *e)
{
    return e->made && takes_value(e) ? e->type_decl->made_by : NULL;
}

// The code asks for `comp` of an entity it has made, at `at`
static void looks_at(flow *f, decl *comp, const bool runs_made_by, const loc at)
{
    comp->made_looked = true;
    bool known = !runs_made_by || !comp->made_by;
    for (int i = 0; i < f->looked.count && !known; i++) known = f->looked.items[i] == comp;
    if (known) return;
    if (!f->looked.count) f->look = at;
    vec_push(f->looked, comp);
}

// A task started for an entity the run made: its first step, up to where it waits, is the run's, and takes the entity's
// components from what it was spawned with
static void mark_start(flow *f, const expr *e)
{
    decl *task = runs(e->method);
    if (!task || !task->is_async) return;
    for (int i = 0; i < task->params.count; i++) {
        const param *p = &task->params.items[i];
        if (p->type.kind != TY_COMPONENT || !p->type.decl || (p->mode != PARAM_READ && p->mode != PARAM_MUT) || !held(f, p)) continue;
        looks_at(f, p->type.decl, true, e->at);
        task->made_started = task->sees_made = f->code->sees_made = f->marked = true;
    }
}

static void mark_expr(const expr *e, void *with)
{
    flow *f = with;
    mark_start(f, e);
    // (Whether an entity is there is known from the table, but for one that must have a component: Exists of an Entity<T>)
    const bool asks = (e->call == CALL_WORLD && !e->world_previous) || e->call == CALL_TRANSFORM || e->call == CALL_SCENE_OF || (e->call == CALL_EXISTS && e->through);
    if (!asks) return;
    if (!looks_moved(e, f->beneath[e->local_world], f->over[e->local_world]) && !any_made(f, (const expr *const *)e->args.items, e->args.count < 2 || str_eq_c(e->name, "NextUnder") ? e->args.count : 1)) return;
    ((expr *)(uintptr_t)e)->made = true;
    if (e->type_decl && e->type_decl->kind == DECL_COMPONENT) looks_at(f, e->type_decl, made_by_of(e) != NULL, e->at);
    if (e->through) e->through->made_looked = true; // (One read through an Entity<T> has a T, or is no entity)
    f->code->sees_made = true;
    f->marked = true;
}

// A change of an entity the run made, through an Entity<T>: whether that has a T is known as the change is asked for, so what
// the run sees of it after is what comes of it
static void mark_change(const expr *e, void *with)
{
    const flow *f = with;
    if (e->call != CALL_ADD && e->call != CALL_REMOVE && e->call != CALL_PARENT) return;
    for (int i = 0; i < 2; i++) {
        decl *of = i ? e->through_parent : e->through;
        if (!of || (i && e->call != CALL_PARENT) || !made(f, i ? e->args.items[0] : e->object)) continue;
        of->made_looked = true;
        ((expr *)(uintptr_t)e)->made_through |= i ? ADDED_PARENT : ADDED_THROUGH;
    }
}

// The run looks at a component whose [Made] function says what it starts as: that runs too, for the made entity
static bool readies(flow *f, pieces *all, const int number)
{
    bool more = false;
    for (int i = 0; i < f->looked.count; i++) {
        decl *by = f->looked.items[i]->made_by;
        for (int k = 0; k < by->params.count; k++) if (by->params.items[k].type.kind != TY_WORLD) hold(f, &by->params.items[k]);
        piece *p = piece_of(all, by);
        if (p->run == number) continue;
        p->run = number;
        vec_push(f->reach, p);
        more = true;
    }
    return more;
}

// ...and what that function reads of other entities the run's code reads, wherever they are: the schedule, and the
// copies the code holds of its own, go by it
static void takes(decl *code, const decl *by, const loc at)
{
    for (int i = 0; i < by->world_uses.count; i++) {
        const world_use *theirs = &by->world_uses.items[i];
        if (!theirs->through_world) continue;
        world_use *own = NULL;
        for (int k = 0; k < code->world_uses.count; k++) if (code->world_uses.items[k].component == theirs->component) own = &code->world_uses.items[k];
        if (!own) {
            const world_use use = {.component = theirs->component, .at = at};
            vec_push(code->world_uses, use);
            own = &code->world_uses.items[code->world_uses.count - 1];
        }
        own->through_world = own->others = true;
        own->takes_value |= theirs->takes_value;
        own->read_unwritten = false;
        own->above = NULL;
        own->reads = (world_reach){.any = true, .every = true, .beyond = true};
    }
}

static void nothing(const stmt *s, void *with)
{
    (void)s;
    (void)with;
}

// Every function the run's code gets to. Whether any of it spawns
static bool reach_all(flow *f, const int number)
{
    bool spawns = false;
    for (int i = 0; i < f->reach.count; i++) {
        const piece *p = f->reach.items[i];
        spawns |= p->spawns;
        for (int k = 0; k < p->calls.count; k++) {
            if (p->calls.items[k]->run == number) continue;
            p->calls.items[k]->run = number;
            vec_push(f->reach, p->calls.items[k]);
        }
    }
    return spawns;
}

// Whoever calls code that looks does too
static void callers_see(const flow *f)
{
    for (bool more = true; more;) {
        more = false;
        for (int i = 0; i < f->reach.count; i++) {
            const piece *p = f->reach.items[i];
            for (int k = 0; k < p->calls.count && !p->code->sees_made; k++) {
                if (p->calls.items[k]->code->sees_made) p->code->sees_made = more = true;
            }
        }
    }
}

static void run(program *prog, pieces *all, decl *code)
{
    if (!code->body) return;
    flow f = {0};
    const int number = ++all->runs;
    piece *own = piece_of(all, code);
    own->run = number;
    vec_push(f.reach, own);
    if (!reach_all(&f, number)) return;
    do {
        (void)reach_all(&f, number); // (What a [Made] function calls, once one is known)
        do {
            f.changed = false;
            for (int i = 0; i < f.reach.count; i++) {
                f.code = f.reach.items[i]->code;
                each_in_stmt(f.code->body, &(each_in){flow_expr, flow_stmt, &f});
            }
        } while (f.changed);
        for (int i = 0; i < f.reach.count; i++) {
            f.code = f.reach.items[i]->code;
            each_in_stmt(f.code->body, &(each_in){mark_expr, nothing, &f});
        }
    } while (readies(&f, all, number));
    if (!f.marked) return;
    for (int i = 0; i < f.reach.count; i++) {
        f.code = f.reach.items[i]->code;
        each_in_stmt(f.code->body, &(each_in){mark_change, nothing, &f});
    }
    code->made_run = true;
    code->made_over_own = f.over[0];
    prog->sees_made = true;
    for (int i = 0; i < 2; i++) prog->made_beneath[i] |= f.beneath[i], prog->made_over[i] |= f.over[i];
    for (int i = 0; i < f.reach.count; i++) f.reach.items[i]->code->made_in = true;
    callers_see(&f);
    for (int i = 0; i < f.looked.count; i++) {
        for (int k = 0; k < f.reach.count; k++) if (f.reach.items[k]->code->sees_made) takes(f.reach.items[k]->code, f.looked.items[i]->made_by, f.look);
    }
}

// What a [Made] function can't do: it runs in the middle of the code that looks, once or many times, for an entity with no row
typedef struct wrong {
    decl *comp;
    const expr *at;
    const char *what;
    bool looked; // Only what it can't do because something looks: each look would roll others, and none says what the last did
} wrong;

static void wrong_expr(const expr *e, void *with)
{
    wrong *w = with;
    if (w->at) return;
    if (w->looked) {
        if (e->call == CALL_ROLL) w->at = e, w->what = "roll random numbers";
        return;
    }
    // Where the root it goes by is in a [Made] function's hands too: a look inside a look, which may come round to the first
    if (takes_value(e) && e->type_decl->made_by) w->comp->made_again = true;
    if (e->call == CALL_SPAWN || e->call == CALL_LOAD || e->call == CALL_SEND || e->call == CALL_ADD || e->call == CALL_REMOVE || e->call == CALL_DESTROY) {
        w->what = "spawn, send, add, remove or destroy";
    } else return;
    w->at = e;
}

static void check_made_by(pieces *all, decl *comp, const bool looked)
{
    flow f = {0};
    const int number = ++all->runs;
    piece *own = piece_of(all, comp->made_by);
    own->run = number;
    vec_push(f.reach, own);
    (void)reach_all(&f, number);
    wrong w = {comp, NULL, NULL, looked};
    for (int i = 0; i < f.reach.count && !w.at; i++) each_in_stmt(f.reach.items[i]->code->body, &(each_in){wrong_expr, nothing, &w});
    if (!w.at) return;
    diag_error_rule(w.at->at, "a [Made] function can't %s", w.what);
    diag_note_purr("'" STR_FMT "' says what a new entity's " STR_FMT " starts as, and runs each time the code that spawned it looks. Do this in an "
              "event(EarlySpawned) handler", STR_ARG(comp->made_by->name), STR_ARG(comp->name));
}

bool made_look_reads(const expr *e, const decl *comp)
{
    const decl *by = made_by_of(e);
    for (int i = 0; by && i < by->world_uses.count; i++) {
        if (by->world_uses.items[i].component == comp && by->world_uses.items[i].through_world && by->world_uses.items[i].takes_value) return true;
    }
    return false;
}

bool made_look_goes_by(const expr *e, const decl *comp)
{
    if (made_look_reads(e, comp)) return true;
    const decl *by = made_by_of(e);
    for (int i = 0; by && i < by->params.count; i++) if (by->params.items[i].type.decl == comp) return true;
    return false;
}

static bool looks(const expr *e, const void *with)
{
    (void)with;
    return e->made || (e->method && (e->method->sees_made || (e->method->replaced_by && runs(e->method)->sees_made)));
}

static bool looks_added(const expr *e, const void *with)
{
    (void)with;
    return e->added || (e->method && (e->method->sees_added || (e->method->replaced_by && runs(e->method)->sees_added)));
}

const expr *sees_made_in(const decl *code, const stmt *s)
{
    return code->made_in ? find_in_stmt(s, looks, NULL) : NULL;
}

const expr *sees_added_in(const decl *code, const stmt *s)
{
    return code->made_in ? find_in_stmt(s, looks_added, NULL) : NULL;
}

static bool names_part(const expr *e, const void *with)
{
    (void)with;
    return e->prefab_reference;
}

static void part_fields(const expr *e, void *with)
{
    (void)with;
    for (int i = 0; i < e->inits.count; i++) {
        const field_init *in = &e->inits.items[i];
        if (in->field && in->value && find_in_expr(in->value, names_part, NULL)) in->field->names_part = true;
    }
}

static void each_run(program *prog, pieces *all, void (*of)(program *, pieces *, decl *))
{
    for (int i = 0; i < prog->systems.count; i++) of(prog, all, prog->systems.items[i]);
    for (int i = 0; i < prog->views.count; i++) of(prog, all, prog->views.items[i]);
    for (int i = 0; i < prog->handlers.count; i++) of(prog, all, prog->handlers.items[i]);
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        if (d->is_async && (d->kind == DECL_FUNCTION || d->kind == DECL_METHOD)) of(prog, all, d);
    }
}

#include "made_adds.inc"

void find_made(program *prog)
{
    for (int i = 0; i < prog->decls.count; i++) {
        const prefab_instance *p = prog->decls.items[i]->prefab_checked;
        for (int k = 0; p && k < p->entities.count; k++) each_in_expr(p->entities.items[k].spawn, &(each_in){part_fields, nothing, NULL});
    }
    pieces all = {0};
    for (int i = 0; i < prog->components.count; i++) if (prog->components.items[i]->made_by) check_made_by(&all, prog->components.items[i], false);
    each_run(prog, &all, run);
    for (int i = 0; i < prog->components.count; i++) {
        decl *const d = prog->components.items[i];
        if (d->made_by && d->made_looked && d->made_by->rolls) check_made_by(&all, d, true);
    }
    find_added(prog, &all);
}
