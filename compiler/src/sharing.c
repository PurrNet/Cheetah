#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sharing.h"

#include "builtins.h"
#include "find.h"
#include "lines_map.h"
#include "purity.h"
#include "types.h"

// Which places keep objects nobody else keeps: see sharing.h, which says the rule.
//
// All code is walked, both ways through an `if` and a loop until its rounds add nothing, and all of that again until nothing
// new is found. What is found is only ever added, so it ends by itself, and the order the functions are gone through in
// changes nothing of it.
//
// - A place is a number: a field of a type, what the list in one holds, a local, a parameter, what a function gives. An
//   object that goes from one to another makes them one place from then on (`join`), whichever entity's or object's they
//   are. So a name for an object is of the very place the object is in, and no call has to be told whose place is meant.
// - `below` is all that can be got to from a place.
// - A value (`val`) is fresh, which only what is listed here is, or it's a name for the place it is in. A name goes nowhere:
//   it's read or written on the spot, or handed to a call. Anything else done with one keeps the place twice.
// - Each function has what it reads and writes, and by which parameter it came to it (`note`), so a call says what happens
//   to what it's handed, and to everything else, while it runs.
//
// What isn't listed is unknown, and that keeps twice whatever it meets. So no switch over the kinds of the tree or of calls
// has a default here, and one that misses a kind doesn't compile. What a list's or a map's method does with what it's handed
// is said where the checker has it from (builtins.h), and an expression no code here went to is found after the walk
// (`missed`).

#if defined(__GNUC__)
#pragma GCC diagnostic error "-Wswitch-enum"
#endif

// ---------------------------------------------------------------------------
// Numbers by address

typedef struct table {
    const void **keys;
    int *values;
    int count, room;
} table;

static size_t slot_of(const table *t, const void *key)
{
    size_t at = (((size_t)key >> 4) * 0x9E3779B97F4A7C15ull >> 20) & (size_t)(t->room - 1);
    while (t->keys[at] && t->keys[at] != key) at = (at + 1) & (size_t)(t->room - 1);
    return at;
}

static int table_get(const table *t, const void *key)
{
    if (!t->room) return -1;
    const size_t at = slot_of(t, key);
    return t->keys[at] ? t->values[at] : -1;
}

static void table_put(table *t, const void *key, const int value)
{
    if (t->count * 2 >= t->room) {
        const table old = *t;
        t->room = old.room ? old.room * 2 : 256;
        t->keys = arena_alloc((size_t)t->room * sizeof *t->keys);
        t->values = arena_alloc((size_t)t->room * sizeof *t->values);
        for (int i = 0; i < old.room; i++) {
            if (!old.keys[i]) continue;
            const size_t at = slot_of(t, old.keys[i]);
            t->keys[at] = old.keys[i];
            t->values[at] = old.values[i];
        }
    }
    const size_t at = slot_of(t, key);
    if (!t->keys[at]) t->count++;
    t->keys[at] = key;
    t->values[at] = value;
}

// ---------------------------------------------------------------------------
// Why an object counts as kept twice

typedef enum form {
    F_KEPT,    // a.x = b.x;
    F_AFTER,   // a = x; x.Add(1);
    F_NAMED,   // var x = bag[0];
    F_CROSSED, // Hit(bag[0], bag); where Hit changes what is in `bag`
    F_ONE_OF,  // Rest(early ? a.x : b.x);
    F_UNKNOWN, // Not something this file knows
    F_COUNT,
} form;

static const char *const form_names[F_COUNT] = {"kept", "after", "named", "crossed", "one of", "unknown"};

typedef struct reason {
    form form;
    loc at;
    const decl *code; // The function the line is in
} reason;

// ---------------------------------------------------------------------------
// Places

typedef enum place_kind {
    P_FIELD,  // A field, whoever's
    P_INSIDE, // What the list, map or grid in `of` holds
    P_WHOLE,  // A component, a singleton, an event or an input as such, which is no object here: its fields are what's kept
    P_LOCAL,  // A local
    P_PARAM,  // A parameter: `index`, the last for a method's own value
    P_RESULT, // What a function gives
    P_MADE,   // What an expression makes
    P_FIXED,  // A constant's, or a data row's
} place_kind;

typedef struct place {
    place_kind kind;
    type type;
    const decl *owner; // P_FIELD: whose; P_WHOLE; P_FIXED
    int code, index;   // P_LOCAL, P_PARAM, P_RESULT: whose, and which
    const void *of_ast;
    int inside;        // The place of what it holds, once asked for, or -1
    int same;          // Another it is one place with, or itself
    bool object;       // What's in it is an object
    bool holds;        // ...or a plain value with one in it
    bool twice;        // Kept twice
    bool has_own;      // P_LOCAL: something is ever its own, and not a name for what's elsewhere
    uint32_t *below;   // All that can be got to from it, a bit each, itself too...
    int words, asked;  // ...how many, and the round it is of
    bool round;        // ...and whether it can be got to from itself (`Node next;`)
    VEC(reason) reasons;
} place;

// ---------------------------------------------------------------------------
// What the code has

// Who else can come to something, a bit each: a parameter (a method's own value is the last of them) and a local's own object
// have the bit of their slot, two that are 63 apart the same one, and what's in the world is the world's. No bit at all: what
// this very expression made. Where two values have a bit in common, the one may be come to by way of the other
#define WORLD (1ull << 63)

typedef struct val {
    int at;        // The place it's in, or -1: it's in no object, and no object is in it
    int object;    // Of what is no object itself: the object it's part of, or -1
    int slot;      // The local or the parameter it is, itself, or -1
    int since;     // How much was noted when it was worked out (`still`)
    uint64_t from; // Who comes to it
    bool fresh;    // Nothing else has it: whoever takes it has it alone
    bool lost;     // (`at` is -1) It's somewhere, and this file doesn't know where
} val;

typedef struct state {
    bool over; // Nothing comes here
    bool *put; // Of each local and parameter: its object was stored on some way here, and isn't its own any more
} state;

enum {
    LOOKED = 1,  // Gone through, to what is in it
    READ = 2,    // Read with all that is in it
    WRITTEN = 4, // Something else was put there, or taken away
};
#define ANYTHING (-1) // For a place: any there is

typedef struct noted {
    int place;
    uint64_t from;
    unsigned how;
} noted;

// It reads or writes `place`, by way of a parameter or (-1) of anything else
typedef struct effect {
    int param, place;
    unsigned how;
} effect;

typedef struct binding {
    int slot, next; // `next`: another of the same line's, or -1
    loc at;
    bool own;       // The line gives it an object of its own
    bool named;     // ...or one that is another place's too, which is kept twice then
} binding;

typedef struct code {
    const decl *d;
    const stmt *body;
    int params;     // How many, a method's own value not counted
    int slots;      // ...and with it and the locals
    VEC(int) at;    // The place of each slot, or -1: no object is in it, and it's no part of one
    int result;
    bool called;    // By code that is gone through as well, and not by the match
    bool returns;   // An object, on some way
    bool *keeps;    // What it's handed there it stores, gives back or names: the caller has to have let go of it
    bool *writes;   // By way of that one it writes something
    VEC(effect) effects;
    table effect_of;
    bool anything;  // It runs code nobody here knows
    VEC(binding) bindings;
    table binding_of; // The first of each line's
    int walked;     // The round it was last walked in
    bool walking;
} code;

typedef struct pending {
    val *v;
    struct pending *next;
} pending;

typedef struct sharing {
    program *prog;
    VEC(place *) places;
    VEC(code *) codes;
    table code_of, fields, wholes, slots, made, fixed, tasks, holds, entries, plain, games, quiet, operators, went;
    VEC(expr *) operator_calls; // `money += tip`, as the call it is
    VEC(int) packages; // The fields of packages' own components that hold objects
    lines_map **maps;  // Of each file, where a front end lowered it
    bool *objects;     // ...and whether it says it's of a language with objects
    bool said;         // One of them does: the others are Purr, whose lists are values
    int files;
    bool lowered;      // One of them has
    bool changed;
    int round, depth;
    int missed;        // Expressions no code here went to
} sharing;

typedef struct way_out {
    state *to;
} way_out;

typedef struct ctx {
    sharing *s;
    code *code;
    int id;
    state now;
    pending *waiting;  // Values worked out, and not used yet
    VEC(noted) notes;  // What was read and written while they wait
    bool marks;        // The code is gone through for the first time: `went` is told of each expression
    VEC(way_out) breaks, continues, returns; // (`returns` of a block that is handed to a call)
} ctx;

// ---------------------------------------------------------------------------
// Types

static type unwrapped(type t)
{
    while (t.decl && (t.kind == TY_OPTIONAL || t.kind == TY_FAILABLE || (t.kind == TY_STRUCT && t.decl->optional_of))) t = t.decl->fields.items[0].type;
    return t;
}

static bool holder(const type t)
{
    return t.kind == TY_LIST || t.kind == TY_MAP || t.kind == TY_SET || t.kind == TY_GRID || t.kind == TY_ARRAY;
}

// Whether what has the type is an object, which its language gives a second name to where it's stored again
static bool is_object(const sharing *s, const type of)
{
    const type t = unwrapped(of);
    if (holder(t)) return !t.decl || table_get(&s->plain, t.decl) < 0;
    return t.kind == TY_STRUCT && t.decl && !t.decl->builtin && !t.decl->query_row && !t.decl->task_handle && !t.decl->callable
        && !t.decl->asset_ref_of && table_get(&s->plain, t.decl) < 0;
}

// ...or has one in it
static bool holds(sharing *s, const type of)
{
    const type t = unwrapped(of);
    if (!t.decl || t.decl->query_row) return false; // (A query's row only names components: each is said by itself, `whole_kind`)
    if (is_object(s, t)) return true;
    switch (t.kind) {
    case TY_STRUCT: case TY_COMPONENT: case TY_SINGLETON: case TY_EVENT: case TY_INPUT:
    case TY_LIST: case TY_MAP: case TY_SET: case TY_GRID: case TY_ARRAY: case TY_OPTIONAL: case TY_FAILABLE:
        break; // As what's in its fields
    case TY_ERROR: case TY_VOID: case TY_BOOL: case TY_BYTE: case TY_CHAR: case TY_INT: case TY_LONG: case TY_INT2: case TY_INT3: case TY_INT4:
    case TY_FLOAT: case TY_FLOAT2: case TY_FLOAT3: case TY_FLOAT4: case TY_QUATERNION: case TY_FLOAT2X2: case TY_FLOAT3X3: case TY_FLOAT4X4:
    case TY_DOUBLE: case TY_DOUBLE2: case TY_DOUBLE3: case TY_DOUBLE4: case TY_DOUBLE2X2: case TY_DOUBLE3X3: case TY_DOUBLE4X4:
    case TY_COLOR: case TY_STRING: case TY_RECT: case TY_ENUM: case TY_ENTITY: case TY_LOCAL_ENTITY: case TY_PLAYER:
    case TY_ACTION: case TY_WORLD: case TY_QUERY: case TY_RECORD: // Names for the code, the world and this machine's devices, which no code keeps
    case TY_RESIDENT: case TY_MESH: case TY_UNITY_MESH: case TY_UNITY_MATERIAL: case TY_UNITY_CLIP: // Assets, and what only C reads
        return false;
    }
    const int known = table_get(&s->holds, t.decl);
    if (known >= 0) return known == 1;
    table_put(&s->holds, t.decl, 0);
    bool any = false;
    for (int i = 0; i < t.decl->fields.count && !any; i++) any = holds(s, t.decl->fields.items[i].type);
    if (any) table_put(&s->holds, t.decl, 1);
    return any;
}

static type inside_type(const type of)
{
    const type t = unwrapped(of);
    if (!holder(t) || !t.decl) return (type){TY_ERROR, NULL};
    return t.decl->fields.items[t.kind == TY_MAP ? 1 : 0].type;
}

static bool whole_kind(const type t)
{
    return t.decl && (t.kind == TY_COMPONENT || t.kind == TY_SINGLETON || t.kind == TY_EVENT || t.kind == TY_INPUT);
}

// Whether Purr's own text says it: a package's, a front end's helper, or a file of Purr beside what one lowered
static bool purrs_own(const sharing *s, const loc at)
{
    const source *src = diag_source(at.file);
    if (!s->lowered || !src) return false;
    if (s->said && at.file < s->files) return !s->objects[at.file] || (s->maps[at.file] && !lines_map_at(s->maps[at.file], at.line));
    if (src->package || at.file >= s->files || !s->maps[at.file]) return true;
    return !lines_map_at(s->maps[at.file], at.line);
}

// ...or has one of the game's own in it: an object of a type the game declares, or a list of lists
static bool holds_games(sharing *s, const type of)
{
    const type t = unwrapped(of);
    if (!t.decl || !holds(s, t)) return false;
    if (holder(t)) return holder(unwrapped(inside_type(t))) ? holds(s, inside_type(t)) : holds_games(s, inside_type(t));
    if (!purrs_own(s, t.decl->at)) return true;
    const int known = table_get(&s->games, t.decl);
    if (known >= 0) return known == 1;
    table_put(&s->games, t.decl, 0);
    bool any = false;
    for (int i = 0; i < t.decl->fields.count && !any; i++) any = holds_games(s, t.decl->fields.items[i].type);
    if (any) table_put(&s->games, t.decl, 1);
    return any;
}

// ---------------------------------------------------------------------------
// Making and joining places

static int place_new(sharing *s, const place_kind kind, const type t)
{
    place *p = NEW(place);
    p->kind = kind;
    p->type = t;
    p->inside = p->code = -1;
    p->same = s->places.count;
    p->object = is_object(s, t);
    p->holds = holds(s, t);
    p->asked = -1;
    vec_push(s->places, p);
    s->changed = true;
    return s->places.count - 1;
}

static int first(const sharing *s, int id)
{
    while (s->places.items[id]->same != id) id = s->places.items[id]->same;
    return id;
}

static place *place_at(const sharing *s, const int id) { return s->places.items[first(s, id)]; }

static int place_field(sharing *s, const decl *owner, const field *f, const bool make)
{
    const field *const items = owner->fields.items;
    int index = f >= items && f < items + owner->fields.count ? (int)(f - items) : -1;
    for (int i = 0; index < 0 && i < owner->fields.count; i++) if (str_eq(items[i].name, f->name)) index = i;
    if (index < 0) return -1;
    int id = table_get(&s->fields, &items[index]);
    if (id >= 0 || !make) return id;
    id = place_new(s, P_FIELD, items[index].type);
    s->places.items[id]->owner = owner;
    table_put(&s->fields, &items[index], id);
    if ((owner->kind == DECL_COMPONENT || owner->kind == DECL_SINGLETON) && s->places.items[id]->holds && purrs_own(s, owner->at)) vec_push(s->packages, id);
    return id;
}

static int place_whole(sharing *s, const type t)
{
    int id = table_get(&s->wholes, t.decl);
    if (id >= 0) return id;
    id = place_new(s, P_WHOLE, t);
    s->places.items[id]->owner = t.decl;
    table_put(&s->wholes, t.decl, id);
    return id;
}

static int place_inside(sharing *s, const int of)
{
    place *const p = place_at(s, of);
    if (p->inside >= 0) return p->inside;
    if (!holder(unwrapped(p->type))) return -1;
    const int id = place_new(s, P_INSIDE, inside_type(p->type));
    p->inside = id;
    return id;
}

// What an expression, a constant or the like makes
static int place_of(sharing *s, table *of, const place_kind kind, const void *at, const decl *owner, const type t)
{
    int id = table_get(of, at);
    if (id >= 0) return id;
    id = place_new(s, kind, t);
    s->places.items[id]->of_ast = at;
    s->places.items[id]->owner = owner;
    table_put(of, at, id);
    return id;
}

// What the tasks that give a `t` have for whoever awaits them, or -1 where all are awaited on the spot
static int place_task(sharing *s, const type t, const bool make)
{
    const decl *of = unwrapped(t).decl;
    return of && (make || table_get(&s->tasks, of) >= 0) ? place_of(s, &s->tasks, P_MADE, of, NULL, t) : -1;
}

static void add_reason(sharing *s, place *p, const reason why)
{
    if (!p->twice) s->changed = true;
    p->twice = true;
    for (int i = 0; i < p->reasons.count; i++) {
        const reason *r = &p->reasons.items[i];
        if (r->form == why.form && r->at.line == why.at.line && r->at.file == why.at.file) return;
    }
    if (p->reasons.count < 16) vec_push(p->reasons, why);
}

// An object went from one to the other, or one name is of both
static void join(sharing *s, const int a, const int b)
{
    if (a < 0 || b < 0) return;
    const int into = first(s, a), from = first(s, b);
    if (into == from) return;
    place *const p = s->places.items[into], *const q = s->places.items[from];
    q->same = into;
    s->changed = true;
    p->asked = -1;
    p->twice |= q->twice;
    for (int i = 0; i < q->reasons.count; i++) add_reason(s, p, q->reasons.items[i]);
    if (p->inside < 0) p->inside = q->inside;
    else if (q->inside >= 0) join(s, p->inside, q->inside);
}

// What the place keeps is kept elsewhere too: the object in it, or, of a plain value, those in that
static void twice(sharing *s, const int id, const reason why)
{
    if (id < 0) return;
    place *const p = place_at(s, id);
    if (p->object) {
        add_reason(s, p, why);
        return;
    }
    const type t = unwrapped(p->type);
    for (int i = 0; p->holds && i < t.decl->fields.count; i++) { // (Plain values aren't in themselves)
        const field *f = &t.decl->fields.items[i];
        if (whole_kind(f->type)) twice(s, place_whole(s, f->type), why);
        else if (holds(s, f->type)) twice(s, place_field(s, t.decl, f, true), why);
    }
}

// ---------------------------------------------------------------------------
// What can be got to

static void go_below(sharing *s, place *from, const int id)
{
    const int at = first(s, id);
    if (from->below[at / 32] >> at % 32 & 1) {
        from->round |= s->places.items[at] == from;
        return;
    }
    from->below[at / 32] |= 1u << at % 32;
    const place *p = s->places.items[at];
    const type t = unwrapped(p->type);
    if (p->inside >= 0) go_below(s, from, p->inside);
    for (int i = 0; t.decl && (t.kind == TY_STRUCT || whole_kind(t)) && i < t.decl->fields.count; i++) {
        const int in = place_field(s, t.decl, &t.decl->fields.items[i], false);
        if (in >= 0) go_below(s, from, in);
    }
}

// Whether what's in `to` can be got to from `from`, or is it. (A place made since the round began is of the next one's)
static bool reaches(sharing *s, const int from, const int to)
{
    place *const p = place_at(s, from);
    if (p->asked != s->round) {
        const int words = s->places.count / 32 + 1;
        if (p->words < words) p->below = arena_alloc((size_t)words * sizeof *p->below);
        else memset(p->below, 0, (size_t)p->words * sizeof *p->below);
        if (p->words < words) p->words = words;
        p->asked = s->round;
        p->round = false;
        go_below(s, p, from);
    }
    const int at = first(s, to);
    return at / 32 < p->words && (p->below[at / 32] >> at % 32 & 1);
}

// A type's or a namespace's name, `Game.Helpers` in `Game.Helpers.Shoot(gun)`: it's no expression by itself
static bool no_value(const expr *e)
{
    if (!e || names_no_value(e)) return e;
    if (e->kind != E_MEMBER || !no_value(e->object) || e->property || e->data_field || e->field) return false;
    return e->bind == BIND_TYPE || e->bind == BIND_NAMESPACE || (e->bind == BIND_NONE && e->type.kind == TY_ERROR);
}

// ---------------------------------------------------------------------------
// Every expression is gone to

static void went_to(const expr *e, void *with) { table_put(with, e, 1); }
static void went_by(const stmt *s, void *with) { (void)s; (void)with; }

static void seen(ctx *c, const expr *e)
{
    if (c->marks) went_to(e, &c->s->went);
}

// Nothing comes to these, or what they are is said by others that are gone to
static void dead(ctx *c, const expr *e, const stmt *s)
{
    if (!c->marks) return;
    each_in_expr(e, &(each_in){went_to, went_by, &c->s->went});
    each_in_stmt(s, &(each_in){went_to, went_by, &c->s->went});
}

// ---------------------------------------------------------------------------
// The code's state

static state nowhere_yet(const ctx *c) { return (state){true, arena_alloc((size_t)(c->code->slots + 1) * sizeof(bool))}; }

static state state_copy(const ctx *c, const state of)
{
    const state out = {.over = of.over, .put = arena_alloc((size_t)(c->code->slots + 1) * sizeof(bool))};
    memcpy(out.put, of.put, (size_t)c->code->slots * sizeof(bool));
    return out;
}

// What holds after either of two ways here: all that holds after the one or the other
static bool state_join(const ctx *c, state *into, const state from)
{
    if (from.over) return false;
    if (into->over) {
        *into = state_copy(c, from);
        return true;
    }
    bool changed = false;
    for (int i = 0; i < c->code->slots; i++) {
        changed |= from.put[i] && !into->put[i];
        into->put[i] |= from.put[i];
    }
    return changed;
}

static reason because(const ctx *c, const form f, const loc at) { return (reason){f, at, c->code->d}; }

static bool set_flag(const ctx *c, bool *flag)
{
    if (!*flag) c->s->changed = *flag = true;
    return *flag;
}

static uint64_t slot_bit(const int slot) { return 1ull << slot % 63; }

// ---------------------------------------------------------------------------
// What the code reads and writes

// ...and how: all three are of the one place, whoever's
static void note(ctx *c, const int what, const uint64_t from, const unsigned how)
{
    sharing *const s = c->s;
    code *const f = c->code;
    if (!from) return;
    const int at = what < 0 ? ANYTHING : first(s, what);
    if (c->waiting) vec_push(c->notes, ((noted){at, from, how}));
    if (at < 0 || c->id < 0) return;
    for (int param = -1; param <= f->params; param++) { // For its calls
        if (!(from & (param < 0 ? WORLD : slot_bit(param)))) continue;
        const void *key = (const void *)((((size_t)at + 1) << 10 | (size_t)(param + 2)) << 4);
        int is = table_get(&f->effect_of, key);
        if (is < 0) {
            const effect e = {param, at, 0};
            is = f->effects.count;
            table_put(&f->effect_of, key, is);
            vec_push(f->effects, e);
        }
        if ((f->effects.items[is].how | how) == f->effects.items[is].how) continue;
        f->effects.items[is].how |= how;
        if (param >= 0) f->writes[param] |= (how & WRITTEN) != 0;
        s->changed = true;
    }
}

// Code that isn't known runs: it may read and write whatever there is
static void lose(ctx *c)
{
    set_flag(c, &c->code->anything);
    note(c, ANYTHING, ~0ull, WRITTEN);
}

static void look(ctx *c, const val *v)
{
    if (v->at >= 0) note(c, v->at, v->from, LOOKED);
}

static void read_whole(ctx *c, const val *v)
{
    if (v->at >= 0) note(c, v->at, v->from, READ);
}

static void write(ctx *c, const val *v)
{
    if (v->lost) lose(c);
    else if (v->at >= 0) note(c, v->at, v->from, WRITTEN);
}

// ---------------------------------------------------------------------------
// Values

static const val nowhere = {.at = -1, .object = -1, .slot = -1}, lost = {.at = -1, .object = -1, .slot = -1, .lost = true};

static bool related(sharing *s, const int a, const int b) { return reaches(s, a, b) || reaches(s, b, a); }

// The objects in `id` that `written` has to do with: itself, or in a plain value those it's in or that are in it
static void twice_near(sharing *s, const int id, const int written, const reason why)
{
    place *const p = place_at(s, id);
    if (p->object) {
        add_reason(s, p, why);
        return;
    }
    const type t = unwrapped(p->type);
    for (int i = 0; p->holds && i < t.decl->fields.count; i++) {
        const field *f = &t.decl->fields.items[i];
        if (!holds(s, f->type)) continue;
        const int in = whole_kind(f->type) ? place_whole(s, f->type) : place_field(s, t.decl, f, true);
        if (written < 0 || related(s, in, written)) twice_near(s, in, written, why);
    }
}

// What `v` is a name for was come to by another way as well, which wrote it, or read what `v` writes
static void crossed(ctx *c, const val *v, const int written, const loc at)
{
    const reason why = because(c, F_CROSSED, at);
    if (v->object >= 0) twice(c->s, v->object, why);
    twice_near(c->s, v->at, written, why);
}

static void hold(ctx *c, pending *p, val *v)
{
    if (!c->waiting) c->notes.count = 0;
    v->since = c->notes.count;
    p->v = v;
    p->next = c->waiting;
    c->waiting = p;
}

static void let_go(ctx *c) { c->waiting = c->waiting->next; }

// `v` was worked out, then other things were, and now it's used. It has to be what it was: nothing it is in was written
// meanwhile, nor, where all of it matters, anything in it
static void still_in(ctx *c, val *v, const int what, const bool whole, const loc at)
{
    sharing *const s = c->s;
    if (v->at < 0 || v->fresh) return;
    if (v->slot >= 0 && c->now.put[v->slot]) twice(s, v->at, because(c, F_AFTER, at));
    for (int i = v->since; i < c->notes.count; i++) {
        const noted n = c->notes.items[i];
        if (!(n.how & WRITTEN) || !(n.from & v->from)) continue;
        if (n.place == ANYTHING || reaches(s, n.place, what) || (whole && reaches(s, what, n.place))) crossed(c, v, n.place, at);
    }
    v->since = c->notes.count;
}

static void still(ctx *c, val *v, const bool whole, const loc at) { still_in(c, v, v->at, whole, at); }

// The object of a local or a parameter is stored: others come to it from here on
static void put(ctx *c, const int slot)
{
    if (slot <= c->code->params) set_flag(c, &c->code->keeps[slot]);
    c->now.put[slot] = true;
    for (pending *p = c->waiting; p; p = p->next) if (p->v->from & slot_bit(slot)) p->v->from = ~0ull;
}

// `v` goes into the place `into`, which has it from here on
static void stored(ctx *c, const val *v, const int into, const form form, const loc at)
{
    sharing *const s = c->s;
    if (v->at < 0 || into < 0 || !place_at(s, v->at)->holds) return;
    join(s, into, v->at);
    if (v->fresh) return;
    if (v->slot < 0) {
        twice(s, v->at, because(c, form, at));
        return;
    }
    if (c->now.put[v->slot]) twice(s, v->at, because(c, F_AFTER, at)); // (`Both(x, x)`: the call keeps the first, then the second)
    put(c, v->slot);
}

// Something nobody here knows has it, or it's one of two
static void anyones(ctx *c, const val *v, const form form, const loc at)
{
    if (v->at < 0 || !place_at(c->s, v->at)->holds) return;
    read_whole(c, v);
    if (v->slot >= 0) put(c, v->slot);
    twice(c->s, v->at, because(c, form, at));
}

static void unknown(ctx *c, const val *v, const loc at) { anyones(c, v, F_UNKNOWN, at); }

static val slot_value(ctx *c, const int slot, const loc where)
{
    const code *const f = c->code;
    if (slot < 0 || f->at.items[slot] < 0) return nowhere;
    val v = {.at = f->at.items[slot], .object = -1, .slot = slot, .from = slot_bit(slot)};
    if (c->now.put[slot]) {
        twice(c->s, v.at, because(c, F_AFTER, where));
        v.from = ~0ull;
    }
    if (slot > f->params) return v;
    if (!f->called || whole_kind(unwrapped(c->s->places.items[v.at]->type))) v.slot = -1, v.from |= WORLD; // It's the world's
    return v;
}

static val whole_value(const ctx *c, const type t) { return (val){.at = place_whole(c->s, t), .object = -1, .slot = -1, .from = WORLD}; }

// What has it made is nobody else's
static val fresh(ctx *c, const void *at, const type t)
{
    if (!holds(c->s, t)) return nowhere;
    return (val){.at = place_of(c->s, &c->s->made, P_MADE, at, NULL, t), .object = -1, .slot = -1, .fresh = true};
}

static val fixed_value(ctx *c, const void *at, const decl *constant, const type t)
{
    if (!holds(c->s, t) || !at) return nowhere;
    return (val){.at = place_of(c->s, &c->s->fixed, P_FIXED, at, constant, t), .object = -1, .slot = -1, .from = WORLD};
}

// A part of what `o` is, which is in `id`
static val part_of(ctx *c, const val *o, const int id)
{
    if (o->at < 0 || id < 0) return o->lost ? lost : nowhere;
    const place *p = place_at(c->s, id), *in = place_at(c->s, o->at);
    const bool shared = in->object && in->twice; // Whoever has the object has the part
    const val v = {.at = id, .object = p->object ? -1 : in->object ? o->at : o->object, .slot = -1, .fresh = o->fresh && !shared,
                   .from = shared ? ~0ull : o->from};
    look(c, &v);
    return v;
}

static val field_value(ctx *c, const val *o, const type owner, const field *f)
{
    if (whole_kind(f->type)) return whole_value(c, f->type); // A query's row: the component
    if (whole_kind(owner) && !holds(c->s, f->type)) return nowhere; // In no object
    return part_of(c, o, place_field(c->s, owner.decl, f, true));
}

static val inside_value(ctx *c, const val *o) { return o->at < 0 ? *o : part_of(c, o, place_inside(c->s, o->at)); }

// The one or the other: a name for one of two places is a name for both
static val either(ctx *c, const val a, const val b, const loc at)
{
    sharing *const s = c->s;
    if (a.at < 0 || b.at < 0 || !place_at(s, a.at)->holds || !place_at(s, b.at)->holds) {
        if (a.at >= 0) anyones(c, &a, F_ONE_OF, at);
        if (b.at >= 0) anyones(c, &b, F_ONE_OF, at);
        return lost;
    }
    join(s, a.at, b.at);
    if (a.fresh && b.fresh) return a;
    anyones(c, &a, F_ONE_OF, at);
    anyones(c, &b, F_ONE_OF, at);
    return (val){.at = a.at, .object = -1, .slot = -1, .from = ~0ull};
}

static binding *binding_at(code *f, const void *line, const int slot, const loc at)
{
    const int had = table_get(&f->binding_of, line);
    for (int i = had; i >= 0; i = f->bindings.items[i].next) if (f->bindings.items[i].slot == slot) return &f->bindings.items[i];
    const binding one = {slot, had, at, false, false};
    table_put(&f->binding_of, line, f->bindings.count);
    vec_push(f->bindings, one);
    return &f->bindings.items[f->bindings.count - 1];
}

// A local is given `v`, by `line`
static void bind(ctx *c, const int slot, const val v, const void *line, const loc at)
{
    code *const f = c->code;
    const int own = f->at.items[slot];
    binding *const b = binding_at(f, line, slot, at);
    if (v.at >= 0) {
        const bool has = v.fresh || v.slot >= 0;
        *(has ? &b->own : &b->named) = true;
        if (has) c->s->places.items[own]->has_own = true;
        stored(c, &v, own, F_NAMED, at);
    }
    c->now.put[slot] = false;
}

// ---------------------------------------------------------------------------
// Expressions

static val value(ctx *c, const expr *e);
static val value_of(ctx *c, const expr *e);
static void walk(ctx *c, const stmt *s);
static val run(ctx *c, const expr *e);

static val local_value(ctx *c, const stmt *local, const loc at)
{
    sharing *const s = c->s;
    if (local->query) return lost; // A query's row
    const int id = table_get(&s->slots, local);
    if (id < 0) return holds(s, local->type) ? lost : nowhere;
    if (s->places.items[id]->code == c->id) return slot_value(c, s->places.items[id]->index, at);
    const val v = {.at = id, .object = -1, .slot = -1, .from = ~0ull}; // Another function's: code that was made there and runs here
    unknown(c, &v, at);
    return v;
}

static int slot_of_local(const ctx *c, const stmt *local)
{
    const int id = table_get(&c->s->slots, local);
    return id < 0 || c->s->places.items[id]->code != c->id ? -1 : c->s->places.items[id]->index;
}

// The one and then, or not, the other
static val two_ways(ctx *c, const expr *a, const expr *b, const loc at)
{
    const state before = state_copy(c, c->now);
    val x = value(c, a);
    state after = state_copy(c, c->now);
    c->now = before;
    pending p;
    hold(c, &p, &x);
    const val y = b ? value(c, b) : nowhere;
    let_go(c);
    state_join(c, &after, c->now);
    c->now = after;
    return b ? either(c, x, y, at) : x;
}

// `.Copy()`, which the front ends write where the language makes one: the objects in it are the same ones
static val copied(ctx *c, const expr *e, const val *v)
{
    sharing *const s = c->s;
    const val out = fresh(c, &e->copied, e->type);
    read_whole(c, v);
    if (out.at < 0) return out;
    const type t = unwrapped(e->type);
    const reason why = because(c, F_KEPT, e->at);
    if (holder(t)) {
        if (!holds(s, inside_type(t))) return out;
        if (v->at >= 0) join(s, place_inside(s, out.at), place_inside(s, v->at));
        twice(s, place_inside(s, out.at), why);
        return out;
    }
    for (int i = 0; i < t.decl->fields.count; i++) {
        const field *f = &t.decl->fields.items[i];
        if (holds(s, f->type)) twice(s, whole_kind(f->type) ? place_whole(s, f->type) : place_field(s, t.decl, f, true), why);
    }
    return out;
}

static val constant_value(ctx *c, const expr *e)
{
    switch (e->bind) {
    case BIND_CONST: case BIND_TWEAK: case BIND_ASSET: return fixed_value(c, e->constant, e->constant, e->type);
    case BIND_NONE: case BIND_PARAM: case BIND_LOCAL: case BIND_TYPE: case BIND_FIELD: case BIND_NAMESPACE: case BIND_DEVICES: return lost;
    }
    return lost;
}

static type own_type(const ctx *c)
{
    const decl *owner = c->code->d->owner ? c->code->d->owner : c->code->d;
    return (type){owner->kind == DECL_SINGLETON ? TY_SINGLETON : owner->kind == DECL_INPUT ? TY_INPUT : owner->kind == DECL_STRUCT ? TY_STRUCT : TY_COMPONENT, (decl *)owner};
}

// What a method's or an input's own code is of
static val own_self(ctx *c, const loc at)
{
    return c->code->at.items[c->code->params] >= 0 ? slot_value(c, c->code->params, at) : whole_value(c, own_type(c));
}

static val name_value(ctx *c, const expr *e)
{
    switch (e->bind) {
    case BIND_LOCAL:
        return local_value(c, e->local, e->at);
    case BIND_PARAM:
        if (e->param->edit) return whole_value(c, e->param->type);
        for (int i = 0; i < c->code->params; i++) if (&c->code->d->params.items[i] == e->param) return slot_value(c, i, e->at);
        return lost; // A sampled input's devices and the like
    case BIND_FIELD: {
        const val self = own_self(c, e->at);
        return e->field ? field_value(c, &self, own_type(c), e->field) : lost;
    }
    case BIND_NONE: case BIND_TYPE: case BIND_NAMESPACE: case BIND_DEVICES: case BIND_CONST: case BIND_TWEAK: case BIND_ASSET:
        return constant_value(c, e);
    }
    return lost;
}

// `o.member`, `o` being worked out
static val member_part(ctx *c, const expr *e, const val *o)
{
    sharing *const s = c->s;
    const type of = unwrapped(e->object->type);
    if (e->data_field) return fixed_value(c, e->data_field, NULL, e->type);
    if (of.decl && table_get(&s->entries, of.decl) >= 0) return str_eq_c(e->member, "value") ? *o : lost; // (The entry is what's under the key)
    if (e->field && of.decl && (of.kind == TY_STRUCT || whole_kind(of))) {
        return field_value(c, o, e->local_field && of.decl->local_part ? (type){of.kind, of.decl->local_part} : of, e->field);
    }
    // What the language says of a value: a vector's x is in it, a list's count is read off it
    if (holds(s, e->type)) unknown(c, o, e->at);
    if (holds(s, e->type) || (o->at >= 0 && place_at(s, o->at)->holds)) return look(c, o), lost;
    return *o;
}

static val index_part(ctx *c, const expr *e, const val *o)
{
    if (holder(unwrapped(e->object->type))) return inside_value(c, o);
    if (o->at >= 0 && place_at(c->s, o->at)->holds) unknown(c, o, e->at);
    return lost; // Text, a device's touches
}

// A list's or a map's key and the like: it's looked for by what it says, or by which object it is
static void key(ctx *c, const expr *e)
{
    const val v = value(c, e);
    if (e && holds(c->s, e->type)) unknown(c, &v, e->at);
}

static val value_at(ctx *c, const expr *e)
{
    sharing *const s = c->s;
    switch (e->kind) {
    case E_INT: case E_FLOAT: case E_BOOL: case E_STRING: case E_HAS: case E_THIS:
        return nowhere;
    case E_NULL: case E_DEFAULT:
        return fresh(c, e, e->type);
    case E_NAME:
        return name_value(c, e);
    case E_MEMBER: {
        if (no_value(e->object)) return constant_value(c, e);
        if (e->property) return run(c, e);
        const val o = value_of(c, e->object);
        return member_part(c, e, &o);
    }
    case E_INDEX: {
        val o = value_of(c, e->object);
        pending p;
        hold(c, &p, &o);
        key(c, e->lhs);
        still(c, &o, false, e->at);
        let_go(c);
        return index_part(c, e, &o);
    }
    case E_UNARY:
    case E_BINARY: {
        if (e->method) return run(c, e);
        const val a = value(c, e->lhs);
        if (e->op == T_AND || e->op == T_OR) {
            const state before = state_copy(c, c->now);
            value(c, e->rhs);
            state_join(c, &c->now, before);
            return lost;
        }
        const val b = value(c, e->rhs);
        if (e->rhs && e->lhs->kind != E_NULL && e->rhs->kind != E_NULL) unknown(c, &a, e->at), unknown(c, &b, e->at); // Whether the two are one
        return lost;
    }
    case E_CONDITIONAL:
        value(c, e->cond);
        return two_ways(c, e->lhs, e->rhs, e->at);
    case E_COALESCE: {
        val v = value(c, e->lhs);
        pending p;
        hold(c, &p, &v);
        const state before = state_copy(c, c->now);
        const val other = value(c, e->rhs);
        state_join(c, &c->now, before);
        let_go(c);
        return either(c, v, other, e->at);
    }
    case E_TRY: case E_DEFAULTED:
        return value_of(c, e->lhs);
    case E_IS: {
        const val v = value(c, e->lhs);
        const int to = e->binding ? slot_of_local(c, e->binding) : -1;
        if (to < 0) return lost;
        bind(c, to, v, e->binding, e->binding->at);
        if (e->looks_for != IS_VALUE) twice(s, c->code->at.items[to], because(c, F_UNKNOWN, e->at)); // An error, which came from wherever it did
        return lost;
    }
    case E_SWITCH: {
        value(c, e->object);
        for (int i = 0; i < e->inits.count; i++) value(c, e->inits.items[i].value);
        const state before = state_copy(c, c->now);
        state after = nowhere_yet(c);
        val v = lost;
        pending p;
        hold(c, &p, &v);
        for (int i = 0; i < e->args.count; i++) {
            c->now = state_copy(c, before);
            const val one = value(c, e->args.items[i]);
            v = i ? either(c, v, one, e->args.items[i]->at) : one;
            state_join(c, &after, c->now);
        }
        let_go(c);
        if (e->args.count) c->now = after;
        return v;
    }
    case E_INTERP:
        for (int i = 0; i < e->args.count; i++) {
            const val v = value(c, e->args.items[i]);
            read_whole(c, &v);
        }
        return lost;
    case E_LIST: {
        const type t = unwrapped(e->type);
        const val out = fresh(c, e, e->type);
        for (int i = 0; i < e->args.count; i++) {
            if (e->sized || (e->entries && i % 2 == 0)) {
                key(c, e->args.items[i]);
                continue;
            }
            const val v = value(c, e->args.items[i]);
            if (out.at >= 0 && holder(t)) stored(c, &v, place_inside(s, out.at), F_KEPT, e->args.items[i]->at);
            else unknown(c, &v, e->args.items[i]->at);
        }
        return out;
    }
    case E_LITERAL: {
        const type t = unwrapped(e->type);
        const decl *of = t.decl ? t.decl : e->type_decl;
        for (int i = 0; i < e->inits.count; i++) {
            const field_init *in = &e->inits.items[i];
            if (!in->value) continue;
            const field *f = in->field;
            for (int k = 0; !f && of && k < of->fields.count; k++) if (str_eq(of->fields.items[k].name, in->name)) f = &of->fields.items[k];
            const val v = value(c, in->value);
            if (!holds(s, in->value->type)) continue;
            const int into = f && of ? place_field(s, of, f, true) : -1;
            if (into >= 0) stored(c, &v, into, F_KEPT, in->value->at);
            else unknown(c, &v, in->value->at);
        }
        if (whole_kind(t)) return (val){.at = place_whole(s, t), .object = -1, .slot = -1, .fresh = true};
        return fresh(c, e, e->type);
    }
    case E_AWAIT: {
        const bool call = e->lhs->kind == E_CALL || e->lhs->kind == E_METHOD;
        const val v = value(c, e->lhs);
        note(c, ANYTHING, WORLD, WRITTEN); // Ticks go by
        if (call || !holds(s, e->type)) return call ? v : lost;
        // A task that was started before: its result is had again by whoever awaits it again
        const val had = {.at = place_task(s, e->type, true), .object = -1, .slot = -1, .from = ~0ull};
        twice(s, had.at, because(c, F_KEPT, e->at));
        return had;
    }
    case E_STEP: {
        const val v = value_of(c, e->lhs);
        write(c, &v);
        dead(c, NULL, e->step); // (The same, as an assignment)
        return nowhere;
    }
    case E_BLOCK: { // Its value is one of the block's names
        val over = value_of(c, e->over); // (It goes on over the list it began with)
        pending p;
        hold(c, &p, &over);
        for (int i = 0; i < e->block->stmts.count; i++) walk(c, e->block->stmts.items[i]);
        still(c, &over, false, e->at);
        let_go(c);
        return value(c, e->lhs);
    }
    case E_CALL:
    case E_METHOD:
        return run(c, e);
    }
    return lost;
}

// What `e` is, or where, for what writes it. An object nothing above says the place of is anyone's
static val value_of(ctx *c, const expr *e)
{
    if (!e) return nowhere;
    seen(c, e);
    if (c->now.over) return dead(c, e, NULL), nowhere;
    val v = value_at(c, e);
    if (v.at < 0 && holds(c->s, e->type) && !c->now.over && !no_value(e)) {
        v = fresh(c, e, e->type);
        v.fresh = false;
        v.from = ~0ull;
        unknown(c, &v, e->at);
    }
    return e->copied ? copied(c, e, &v) : v;
}

static val value(ctx *c, const expr *e)
{
    const val v = value_of(c, e);
    if (v.at >= 0) note(c, v.at, v.from, place_at(c->s, v.at)->holds ? LOOKED : READ);
    return v;
}

// ---------------------------------------------------------------------------
// Calls

static code *code_named(const sharing *s, const decl *d)
{
    const int at = table_get(&s->code_of, d);
    return at < 0 ? NULL : s->codes.items[at];
}

static bool quiet(const sharing *s, const decl *d) { return table_get(&s->quiet, d) == 1; }

static void walk_code(sharing *s, int id);
static void add_code(sharing *s, const decl *d, const stmt *body, bool part);

static const stmt *made_by(const expr *a)
{
    return a->out_local ? a->out_local : a->is_out && a->kind == E_NAME && a->bind == BIND_LOCAL ? a->local : NULL;
}

// A variable that is an `out` argument is given `v`: a local, at its own declaration or at the argument, or a place
static void give_out(ctx *c, const expr *a, const val v)
{
    const stmt *l = made_by(a);
    seen(c, a);
    if (l) {
        const int to = slot_of_local(c, l);
        if (to >= 0) {
            bind(c, to, v, a, a->out_local ? l->at : a->at);
        } else if (holds(c->s, l->type)) unknown(c, &v, a->at);
        return;
    }
    const val into = value_of(c, a);
    if (into.at < 0) unknown(c, &v, a->at);
    else stored(c, &v, into.at, F_KEPT, a->at);
    write(c, &into);
}

// A call of what the engine, C or Purr's own code does, which keeps nothing of what it's handed: it reads it on the spot, or
// changes it where it is, and what it gives is nobody else's
static val run_engine(ctx *c, const expr *e, const decl *d, const expr *self, const expr *const *args, const int count, const bool changes_self)
{
    val *vals = arena_alloc((size_t)(count + 1) * sizeof *vals);
    pending *held = arena_alloc((size_t)(count + 1) * sizeof *held);
    vals[count] = self && !no_value(self) ? value_of(c, self) : nowhere;
    hold(c, &held[count], &vals[count]);
    for (int i = 0; i < count; i++) {
        vals[i] = !args[i] || made_by(args[i]) ? nowhere : value_of(c, args[i]);
        hold(c, &held[i], &vals[i]);
        vals[i].since = vals[count].since; // Whichever is worked out first
    }
    for (int i = 0; i <= count; i++) still(c, &vals[i], true, e->at);
    for (int i = 0; i <= count; i++) let_go(c);
    for (int i = 0; i <= count; i++) {
        const expr *a = i < count ? args[i] : NULL;
        const param *p = d && i < count && i < d->params.count ? &d->params.items[i] : NULL;
        read_whole(c, &vals[i]);
        if (a && made_by(a)) give_out(c, a, fresh(c, a, made_by(a)->type));
        else if (a ? a->is_out || i >= 32 || ((e->arg_mut | e->arg_out) >> i & 1u) || (p && (p->mode == PARAM_MUT || p->is_out)) : changes_self) write(c, &vals[i]);
    }
    return fresh(c, e, e->type);
}

// Whether the call can write what a package keeps in the world: Purr has no other way to it
static bool writes_world(const decl *d)
{
    for (int i = 0; i < d->params.count; i++) {
        const param *p = &d->params.items[i];
        if (p->mode == PARAM_MUT && (whole_kind(p->type) || p->type.kind == TY_WORLD)) return true;
    }
    return d->owner && d->is_mut_method && d->owner->kind != DECL_STRUCT;
}

// Whether the function changes what it's handed there where it is, or else a copy of its own
static bool takes_place(const decl *d, const int index)
{
    return index < d->params.count ? d->params.items[index].mode == PARAM_MUT || d->params.items[index].is_out : d->is_mut_method;
}

// The arguments are worked out: those the function stores, what it reads and writes, and what it gives.
//
// While it runs, what an argument is a name for is come to by that parameter alone. Where the function, or what it calls,
// comes to the same by another way, and one of the two writes, the place is kept twice
static val call_known(ctx *c, const expr *e, const decl *d, val *vals, const int count)
{
    sharing *const s = c->s;
    const int fn = table_get(&s->code_of, d);
    code *const f = s->codes.items[fn];
    if (f->walked != s->round && !f->walking && s->depth < 100) walk_code(s, fn); // (Else what's known of it so far: it is asked again)
    for (int i = 0; i < count; i++) {
        const val *const v = &vals[i];
        const int own = f->at.items[i];
        if (v->lost && own >= 0) lose(c);
        if (v->at < 0 || own < 0) continue;
        if (place_at(s, own)->holds) join(s, own, v->at);
        if (f->keeps[i]) stored(c, v, own, F_KEPT, e->at);
    }
    for (int i = 0; i < count; i++) {
        const val *const v = &vals[i];
        if (v->at < 0 || v->fresh || f->at.items[i] < 0) continue;
        const bool there = takes_place(d, i);
        if (there && whole_kind(unwrapped(place_at(s, v->at)->type))) continue; // The component itself: no object
        if (f->anything || (!there && f->writes[i])) crossed(c, v, -1, e->at);
        for (int k = 0; !f->anything && k < f->effects.count; k++) {
            const effect one = f->effects.items[k];
            if (one.param == i || !((one.param < 0 ? WORLD : vals[one.param].from) & v->from) || !(one.how & WRITTEN || f->writes[i])) continue;
            const int at = one.param >= 0 && one.place == f->at.items[one.param] && vals[one.param].at >= 0 ? vals[one.param].at : one.place;
            if (one.how & (WRITTEN | READ) ? related(s, at, v->at) : reaches(s, v->at, at)) crossed(c, v, at, e->at);
        }
    }
    for (int i = 0; i < f->effects.count; i++) {
        const effect one = f->effects.items[i];
        const val *const v = one.param < 0 ? NULL : &vals[one.param];
        if (v && v->at < 0) continue;
        note(c, v && one.place == f->at.items[one.param] ? v->at : one.place, v ? v->from : WORLD, one.how);
    }
    if (f->anything) lose(c);
    if (!f->returns) return fresh(c, e, e->type);
    return (val){.at = f->result, .object = -1, .slot = -1, .fresh = true};
}

// The call runs this code's lines, `once` or as often as it likes, or never
static void block_runs(ctx *c, const stmt *block, const bool once)
{
    state head = state_copy(c, c->now);
    do {
        state after = nowhere_yet(c);
        const way_out back = {&after};
        vec_push(c->returns, back);
        c->now = state_copy(c, head);
        walk(c, block);
        state_join(c, &after, c->now);
        c->returns.count--;
        c->now = after;
    } while (state_join(c, &head, c->now) && !once);
    c->now = head;
}

// `self` and `args`: what a method is called on, and what it's handed in the parameters' order, NULL where nothing is
static val call_routine(ctx *c, const expr *e, const decl *d, const expr *self, const expr *const *args, const int argc)
{
    sharing *const s = c->s;
    if (d && d->body && !d->is_extern && !d->builtin && !quiet(s, d)) add_code(s, d, d->body, false);
    if (!d) {
        const val o = value(c, self);
        unknown(c, &o, e->at);
        for (int i = 0; i < argc; i++) {
            const val v = value(c, args[i]);
            unknown(c, &v, e->at);
        }
        if (e->block) block_runs(c, e->block, false);
        lose(c);
        return lost;
    }
    if (!code_named(s, d)) { // The engine's, C's, or Purr's own on lists of its own, which are values
        const val v = run_engine(c, e, d, self, args, argc, d->is_mut_method);
        for (int i = 0; quiet(s, d) && writes_world(d) && i < s->packages.count; i++) note(c, s->packages.items[i], WORLD, WRITTEN);
        if (e->block) block_runs(c, e->block, false);
        return v;
    }
    const int count = d->params.count + 1;
    val *vals = arena_alloc((size_t)count * sizeof *vals);
    pending *held = arena_alloc((size_t)count * sizeof *held);
    for (int i = 0; i < count; i++) vals[i] = nowhere;
    if (d->owner && !d->is_operator) vals[d->params.count] = self && !no_value(self) ? value(c, self) : own_self(c, e->at);
    hold(c, &held[d->params.count], &vals[d->params.count]);
    for (int i = 0; i < d->params.count; i++) {
        const expr *a = i < argc && args[i] ? args[i] : d->params.items[i].default_value;
        if (a && !made_by(a)) vals[i] = value(c, a); // (Else made below)
        hold(c, &held[i], &vals[i]);
        vals[i].since = vals[d->params.count].since; // Whichever is worked out first
    }
    for (int i = 0; i < count; i++) still(c, &vals[i], true, e->at);
    for (int i = 0; i < d->params.count && i < argc; i++) {
        const stmt *made = args[i] ? made_by(args[i]) : NULL;
        if (!made) continue;
        give_out(c, args[i], fresh(c, args[i], made->type));
        vals[i] = slot_value(c, slot_of_local(c, made), e->at);
    }
    const val given = call_known(c, e, d, vals, count);
    for (int i = 0; i < count; i++) let_go(c);
    if (e->block) block_runs(c, e->block, false);
    return given;
}

static val call_list(ctx *c, const expr *e)
{
    const list_method *m = list_method_named(e->name);
    const bool sorts = e->compare[0] && e->compare[1];
    val o = value_of(c, e->object);
    if (!m && !sorts) return unknown(c, &o, e->at), lose(c), lost;
    val last = nowhere;
    pending p;
    hold(c, &p, &o);
    for (int i = 0; !sorts && i < e->args.count; i++) { // (Sort's are the names its block has for two elements)
        if (m->element && i == e->args.count - 1 && !m->compares) last = value(c, e->args.items[i]);
        else key(c, e->args.items[i]);
    }
    for (int i = 0; sorts && i < e->args.count; i++) seen(c, e->args.items[i]);
    still(c, &o, false, e->at);
    let_go(c);
    read_whole(c, &o);
    const val inside = inside_value(c, &o);
    if (last.at >= 0) stored(c, &last, inside.at, F_KEPT, e->at);
    for (int i = 0; sorts && i < 2; i++) {
        const int to = slot_of_local(c, e->compare[i]);
        if (to >= 0) bind(c, to, inside, e->compare[i], e->compare[i]->at);
    }
    if (e->block) block_runs(c, e->block, false);
    if (sorts || m->changes) write(c, &inside);
    return lost;
}

static val call_map(ctx *c, const expr *e)
{
    const map_method *m = map_method_named(e->name);
    val o = value_of(c, e->object);
    if (!m) return unknown(c, &o, e->at), lose(c), lost;
    pending p;
    hold(c, &p, &o);
    if (m->key && e->args.count) key(c, e->args.items[0]);
    still(c, &o, false, e->at);
    let_go(c);
    look(c, &o);
    if (m->changes) {
        const val inside = inside_value(c, &o);
        write(c, &inside);
        return lost;
    }
    if (!m->map_only) return lost;
    const val there = inside_value(c, &o); // What's under the key
    if (e->args.count < 2) return there;
    give_out(c, e->args.items[1], there);
    return lost;
}

static val call_grid(ctx *c, const expr *e)
{
    const grid_method *m = grid_method_named(e->name);
    const val o = value_of(c, e->object);
    if (!m) return unknown(c, &o, e->at), lose(c), lost;
    if (m->copies) return copied(c, e, &o);
    const val inside = inside_value(c, &o);
    if (m->changes) write(c, &inside);
    return lost;
}

static val run_unknown(ctx *c, const expr *e);

// The World's methods: `world.Get<Health>(entity)`. The component is where it is, and whatever has it from here on has its
// objects as well
static val call_world(ctx *c, const expr *e)
{
    const type of = e->type_decl ? (type){e->type_decl->kind == DECL_SINGLETON ? TY_SINGLETON : TY_COMPONENT, e->type_decl} : e->type;
    const bool sets = str_eq_c(e->name, "Set"), edits = str_eq_c(e->name, "Edit"), tries = str_eq_c(e->name, "TryGet");
    if (!whole_kind(of) || !(sets || edits || tries || str_eq_c(e->name, "Get") || str_eq_c(e->name, "Has"))) return run_unknown(c, e);
    const val there = whole_value(c, of);
    value(c, e->object);
    for (int i = 0; i < e->args.count; i++) { // (Of a singleton no entity is first)
        const expr *a = e->args.items[i];
        const bool named = edits && e->edit_binding && a->kind == E_NAME && str_eq(a->name, e->edit_binding->name);
        if (named) seen(c, a); // The block's name for the component
        if (named || made_by(a) || a->is_out) continue;
        const val v = value(c, a);
        if (!sets || !whole_kind(unwrapped(a->type))) continue;
        stored(c, &v, there.at, F_KEPT, a->at);
        write(c, &there);
    }
    if (tries && e->args.count) give_out(c, e->args.items[e->args.count - 1], there);
    if (e->block) block_runs(c, e->block, true); // (Where the entity has none it doesn't run)
    return whole_kind(unwrapped(e->type)) ? there : lost;
}

// What nothing here knows: it may keep all it's handed, and run any code
static val run_unknown(ctx *c, const expr *e)
{
    const val o = e->object && !no_value(e->object) ? value(c, e->object) : nowhere;
    unknown(c, &o, e->at);
    for (int i = 0; i < e->args.count; i++) {
        const expr *a = e->args.items[i];
        const val v = made_by(a) ? nowhere : value(c, a);
        unknown(c, &v, a->at);
        if (a->is_out) give_out(c, a, lost);
    }
    if (e->block) block_runs(c, e->block, false);
    lose(c);
    return lost;
}

static val run(ctx *c, const expr *e)
{
    if (e->kind == E_MEMBER) return call_routine(c, e, e->property->get, e->object, NULL, 0);
    if (e->kind == E_UNARY || e->kind == E_BINARY) {
        const expr *const two[2] = {e->lhs, e->rhs};
        return call_routine(c, e, e->method, NULL, two, 2);
    }
    value(c, e->priority_arg);
    const expr *const *const args = (const expr *const *)e->args.items;
    switch (e->call) {
    case CALL_FUNCTION:
    case CALL_METHOD:
        return call_routine(c, e, e->method, e->object, args, e->args.count);
    case CALL_LIST:
        return call_list(c, e);
    case CALL_MAP:
        return call_map(c, e);
    case CALL_GRID:
        return call_grid(c, e);
    case CALL_WORLD:
        return call_world(c, e);
    case CALL_SPAWN: case CALL_LOAD: case CALL_ADD: case CALL_SEND:
        // Each component made for it, or the event, which every one that hears it has
        if (e->object && !no_value(e->object)) value(c, e->object);
        for (int i = 0; i < e->args.count; i++) {
            const expr *a = e->args.items[i];
            const val v = value(c, a);
            if (whole_kind(unwrapped(a->type))) stored(c, &v, place_whole(c->s, unwrapped(a->type)), F_KEPT, a->at);
            else unknown(c, &v, a->at);
        }
        return lost;
    case CALL_CONSTRUCT: case CALL_ENUM_COUNT: case CALL_ENUM_VALUES: case CALL_TEXT: case CALL_JSON: case CALL_GRID_BYTES:
    case CALL_NEW_GRID: case CALL_NEW_MESH: case CALL_MESH_DECODE: case CALL_BUILTIN: case CALL_ROLL: case CALL_TRANSFORM: case CALL_EXISTS:
    case CALL_IS_PREPARED: case CALL_SCENE_OF: case CALL_PLAYER_CAMERA: case CALL_EXPECTED: case CALL_REMOVE: case CALL_DESTROY: case CALL_PARENT:
    case CALL_UNLOAD: case CALL_FINISH: case CALL_JOIN_AGAIN: case CALL_KEEP: case CALL_MOVE_SCENE: case CALL_SESSION: case CALL_CLIPBOARD:
    case CALL_QUIT: case CALL_SNAP: case CALL_WAIT: case CALL_TASK: case CALL_TASKS:
        return run_engine(c, e, NULL, e->object, args, e->args.count, false);
    case CALL_RANDOM: case CALL_SKINNED: case CALL_VISIBILITY:
        return run_engine(c, e, NULL, e->object, args, e->args.count, true); // `random.NextInt(6)` changes `random`
    case CALL_NONE: case CALL_ACTION:
        return run_unknown(c, e);
    }
    return run_unknown(c, e);
}

// ---------------------------------------------------------------------------
// Statements

static void jump(ctx *c, const way_out *to)
{
    state_join(c, to->to, c->now);
    c->now.over = true;
}

static void loop(ctx *c, const stmt *s, val *over, const int element)
{
    state left = nowhere_yet(c), head = state_copy(c, c->now);
    for (;;) {
        c->now = state_copy(c, head);
        if (s->kind != S_FOREACH && s->kind != S_PARALLEL) value(c, s->cond);
        state_join(c, &left, c->now);
        if (element >= 0) bind(c, element, inside_value(c, over), s, s->at);
        state again = nowhere_yet(c);
        const way_out out = {&left}, next = {&again};
        vec_push(c->breaks, out);
        vec_push(c->continues, next);
        walk(c, s->then_stmt);
        state_join(c, &again, c->now);
        c->breaks.count--;
        c->continues.count--;
        c->now = again;
        if (!c->now.over) walk(c, s->step);
        else dead(c, NULL, s->step);
        if (over && over->at >= 0) still_in(c, over, place_inside(c->s, over->at), false, s->at); // It goes on over the list it began with
        if (!state_join(c, &head, c->now)) break;
    }
    c->now = left;
}

// `t = ...;`, `t += ...;` and the like
static void assign(ctx *c, const stmt *s)
{
    sharing *const all = c->s;
    code *const f = c->code;
    if (s->property_set) {
        value(c, s->property_set);
        dead(c, s->target, NULL); // (What the call is made of)
        dead(c, s->value, NULL);
        return;
    }
    const expr *t = s->target;
    for (; t->kind == E_DEFAULTED || t->kind == E_TRY; t = t->lhs) seen(c, t);
    if (s->operator_decl) { // `money += tip`: money = money + tip
        const expr *const two[2] = {s->target, s->value};
        const int known = table_get(&all->operators, s);
        if (known < 0) {
            expr *made = NEW(expr);
            *made = (expr){.kind = E_BINARY, .at = s->at, .type = s->target->type};
            table_put(&all->operators, s, all->operator_calls.count);
            vec_push(all->operator_calls, made);
        }
        const val v = call_routine(c, all->operator_calls.items[known < 0 ? all->operator_calls.count - 1 : known], s->operator_decl, NULL, two, 2);
        const val to = value_of(c, t);
        if (to.at >= 0) stored(c, &v, to.at, F_KEPT, s->at);
        else unknown(c, &v, s->at);
        write(c, &to);
        return;
    }
    if (t->kind == E_NAME && t->bind == BIND_LOCAL) {
        const val v = value(c, s->value);
        const int to = slot_of_local(c, t->local);
        seen(c, t);
        if (to < 0) {
            const val there = local_value(c, t->local, t->at);
            if (there.at >= 0 || there.lost) write(c, &there), unknown(c, &v, s->at);
            return;
        }
        if (s->op == T_ASSIGN) bind(c, to, v, s, s->at);
        note(c, f->at.items[to], slot_bit(to), WRITTEN); // (A foreach goes on over the one it had)
        return;
    }
    if (t->kind == E_NAME && t->bind == BIND_PARAM && !t->param->edit) {
        const val v = value(c, s->value);
        seen(c, t);
        for (int i = 0; i < f->params; i++) {
            if (&f->d->params.items[i] != t->param || f->at.items[i] < 0) continue;
            stored(c, &v, f->at.items[i], F_KEPT, s->at);
            c->now.put[i] = false;
            const val there = slot_value(c, i, s->at); // (What the caller has there is another)
            write(c, &there);
        }
        return;
    }
    // A field, or in a list: what it's in is worked out first
    const bool own = t->kind == E_NAME && t->bind == BIND_FIELD && t->field, member = t->kind == E_MEMBER && !no_value(t->object) && !t->property, index = t->kind == E_INDEX;
    val o = own ? own_self(c, t->at) : member || index ? value_of(c, t->object) : value_of(c, t);
    pending p;
    seen(c, t);
    hold(c, &p, &o);
    if (index) key(c, t->lhs);
    const val v = value(c, s->value);
    still(c, &o, false, s->at);
    let_go(c);
    const val to = own ? field_value(c, &o, own_type(c), t->field) : member ? member_part(c, t, &o) : index ? index_part(c, t, &o) : o;
    if (to.at >= 0) stored(c, &v, to.at, F_KEPT, s->at);
    else if (to.lost || holds(all, t->type)) unknown(c, &v, s->at);
    write(c, &to);
}

static void walk(ctx *c, const stmt *s)
{
    if (!s) return;
    if (c->now.over) {
        dead(c, NULL, s);
        return;
    }
    switch (s->kind) {
    case S_BLOCK:
        for (int i = 0; i < s->stmts.count; i++) walk(c, s->stmts.items[i]);
        return;
    case S_EXPR:
        value(c, s->value);
        return;
    case S_VAR: {
        const val v = s->value ? value(c, s->value) : fresh(c, s, s->type);
        const int to = slot_of_local(c, s);
        if (to < 0) {
            if (holds(c->s, s->type)) unknown(c, &v, s->at);
            return;
        }
        bind(c, to, v, s, s->at);
        return;
    }
    case S_ASSIGN:
        assign(c, s);
        return;
    case S_IF: {
        value(c, s->cond);
        const state before = state_copy(c, c->now);
        walk(c, s->then_stmt);
        state after = c->now.over ? c->now : state_copy(c, c->now);
        c->now = before;
        walk(c, s->else_stmt);
        state_join(c, &after, c->now);
        c->now = after;
        return;
    }
    case S_SWITCH: {
        value(c, s->cond);
        const state before = state_copy(c, c->now);
        state after = nowhere_yet(c);
        bool all = false;
        for (int i = 0; i < s->cases.count; i++) {
            const switch_case *part = &s->cases.items[i];
            const way_out out = {&after};
            c->now = state_copy(c, before);
            for (int k = 0; k < part->labels.count; k++) {
                all |= !part->labels.items[k];
                value(c, part->labels.items[k]);
            }
            vec_push(c->breaks, out);
            for (int k = 0; k < part->body.count; k++) walk(c, part->body.items[k]);
            c->breaks.count--;
            state_join(c, &after, c->now);
        }
        if (!all) state_join(c, &after, before);
        c->now = after;
        return;
    }
    case S_WHILE:
        loop(c, s, NULL, -1);
        return;
    case S_FOR:
        walk(c, s->init);
        loop(c, s, NULL, -1);
        return;
    case S_FOREACH:
    case S_PARALLEL: {
        val over = s->query ? nowhere : value(c, s->value);
        if (s->query) dead(c, s->value, NULL); // (The query's name)
        value(c, s->by);
        value(c, s->offset);
        const int element = s->query ? -1 : slot_of_local(c, s);
        if (element < 0 && !s->query && holds(c->s, s->type)) unknown(c, &over, s->at);
        pending p;
        hold(c, &p, &over);
        loop(c, s, &over, over.at < 0 ? -1 : element);
        let_go(c);
        return;
    }
    case S_BREAK:
        if (c->breaks.count) jump(c, &c->breaks.items[c->breaks.count - 1]);
        c->now.over = true;
        return;
    case S_CONTINUE:
        if (c->continues.count) jump(c, &c->continues.items[c->continues.count - 1]);
        c->now.over = true;
        return;
    case S_RETURN: {
        const val v = value(c, s->value);
        if (c->returns.count) { // Of a block that is handed to a call
            unknown(c, &v, s->at);
            jump(c, &c->returns.items[c->returns.count - 1]);
        } else if (v.at >= 0 && place_at(c->s, v.at)->holds) {
            if (c->code->result < 0) unknown(c, &v, s->at);
            stored(c, &v, c->code->result, F_KEPT, s->at);
            if (c->code->d->is_async) join(c->s, c->code->result, place_task(c->s, c->code->d->return_type, false));
            set_flag(c, &c->code->returns);
        }
        c->now.over = true;
        return;
    }
    case S_FAIL: {
        const val v = value(c, s->value);
        unknown(c, &v, s->at);
        c->now.over = true;
        return;
    }
    }
}

// ---------------------------------------------------------------------------
// Purr's own code
//
// A package's functions and the helpers a front end writes are Purr, whose lists are values: what they are handed is
// read on the spot or, by `mut`, changed where it is, and what they give is nobody else's. That holds where nothing of the
// game's comes by. Where something does, whose second name would be the game's too, the function is gone through as the
// game's own code is.

typedef struct hears {
    sharing *s;
    bool game; // Something of the game's comes by, or code that isn't known
    VEC(const decl *) calls;
} hears;

static void hear_expr(const expr *e, void *with)
{
    hears *const h = with;
    if (e->lambda || holds_games(h->s, e->type) || (e->type_decl && whole_kind((type){TY_COMPONENT, e->type_decl})
        && holds_games(h->s, (type){TY_COMPONENT, e->type_decl}))) h->game = true;
    if (e->method) vec_push(h->calls, e->method);
    if (e->property && e->property->get) vec_push(h->calls, e->property->get);
    if (e->kind == E_CALL && e->call == CALL_NONE) h->game = true;
}

static void hear_stmt(const stmt *s, void *with)
{
    hears *const h = with;
    if (s->type.decl && holds_games(h->s, s->type)) h->game = true;
    if (s->operator_decl) vec_push(h->calls, s->operator_decl);
}

// Finds the functions of Purr's own that nothing of the game's goes through
static void find_quiet(sharing *s, const program *prog)
{
    typedef struct one { const decl *d; hears h; } one;
    VEC(one) all = {0};
    for (int i = 0; s->lowered && i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        for (int k = -1; k < d->methods.count; k++) {
            const decl *f = k < 0 ? d : d->methods.items[k];
            if (!f->body || (k < 0 && f->kind != DECL_FUNCTION && f->kind != DECL_SYSTEM) || !purrs_own(s, f->at)) continue;
            one n = {f, {.s = s}};
            for (int p = 0; p < f->params.count; p++) {
                const type t = f->params.items[p].type;
                n.h.game |= t.kind == TY_ACTION || (t.decl && t.decl->callable) || holds_games(s, t);
            }
            n.h.game |= holds_games(s, f->return_type) || (f->owner && holds_games(s, (type){f->owner->kind == DECL_STRUCT ? TY_STRUCT : TY_COMPONENT, (decl *)f->owner}));
            each_in_stmt(f->body, &(each_in){hear_expr, hear_stmt, &n.h});
            vec_push(all, n);
        }
    }
    for (int i = 0; i < all.count; i++) if (!all.items[i].h.game) table_put(&s->quiet, all.items[i].d, 1);
    for (bool again = true; again;) {
        again = false;
        for (int i = 0; i < all.count; i++) {
            one *const n = &all.items[i];
            if (n->h.game) continue;
            for (int k = 0; k < n->h.calls.count && !n->h.game; k++) {
                const decl *to = n->h.calls.items[k];
                if (to->is_extern || to->builtin || !to->body || quiet(s, to)) continue;
                n->h.game = again = true;
                table_put(&s->quiet, n->d, 0);
            }
        }
    }
}


static bool with_fields(const decl *d)
{
    return !d->builtin && !d->query_row
        && (d->kind == DECL_COMPONENT || d->kind == DECL_SINGLETON || d->kind == DECL_STRUCT || d->kind == DECL_EVENT || d->kind == DECL_INPUT);
}

// ---------------------------------------------------------------------------
// The game

typedef struct counting {
    sharing *s;
    code *f;
    int id;
} counting;

static void count_local(const stmt *s, void *with)
{
    counting *const n = with;
    if ((s->kind != S_VAR && s->kind != S_FOREACH) || s->query || !s->type.decl || table_get(&n->s->slots, s) >= 0) return;
    const int entry = table_get(&n->s->entries, s->type.decl);
    const type t = entry < 0 ? s->type : n->s->prog->maps.items[entry]->fields.items[1].type; // A map's entry is what's under the key
    if (!holds(n->s, t)) return;
    const int id = place_new(n->s, P_LOCAL, t);
    n->s->places.items[id]->code = n->id;
    n->s->places.items[id]->index = n->f->slots++;
    n->s->places.items[id]->of_ast = s;
    vec_push(n->f->at, id);
    table_put(&n->s->slots, s, id);
}

static void count_expr(const expr *e, void *with) { (void)e; (void)with; }

// `part`: an input's Sample and the like
static void add_code(sharing *s, const decl *d, const stmt *body, const bool part)
{
    if (!body || quiet(s, d) || (!part && code_named(s, d))) return;
    if (d->kind == DECL_METHOD && !d->body_checked) return; // Nothing calls it, and it isn't in the game
    code *f = NEW(code);
    f->d = d;
    f->body = body;
    f->params = part ? 0 : d->params.count; // (Of an input's Sample and the like: its devices)
    f->slots = f->params + 1;
    const int id = s->codes.count;
    vec_push(s->codes, f);
    if (!part) table_put(&s->code_of, d, id);
    f->keeps = arena_alloc((size_t)(f->params + 1) * sizeof *f->keeps);
    f->writes = arena_alloc((size_t)(f->params + 1) * sizeof *f->writes);
    f->called = !part && (d->kind == DECL_FUNCTION || d->kind == DECL_METHOD);
    for (int i = 0; i <= f->params; i++) {
        const param *p = i < f->params ? &d->params.items[i] : NULL;
        const type t = p ? p->type : part || !d->owner || d->is_operator ? (type){TY_ERROR, NULL}
            : (type){d->owner->kind == DECL_STRUCT ? TY_STRUCT : d->owner->kind == DECL_SINGLETON ? TY_SINGLETON : TY_COMPONENT, d->owner};
        // (A number handed by `mut` may be one in some object)
        const bool there = p && (p->mode == PARAM_MUT || p->is_out);
        const int at = whole_kind(t) ? place_whole(s, t) : holds(s, t) || there ? place_new(s, P_PARAM, t) : -1;
        if (at >= 0 && !whole_kind(t)) {
            s->places.items[at]->code = id;
            s->places.items[at]->index = i;
        }
        vec_push(f->at, at);
    }
    f->result = -1;
    if (!part && holds(s, d->return_type)) {
        f->result = place_new(s, P_RESULT, d->return_type);
        s->places.items[f->result]->code = id;
    }
    counting n = {s, f, id};
    each_in_stmt(body, &(each_in){count_expr, count_local, &n});
}

// An expression of the code's that nothing above went to is one this file knows nothing of
static void missed(const expr *e, void *with)
{
    ctx *const c = with;
    if (table_get(&c->s->went, e) >= 0 || no_value(e)) return; // (A type's or a namespace's name)
    c->s->missed++;
    const val v = value(c, e);
    unknown(c, &v, e->at);
    lose(c);
}

static void walk_code(sharing *s, const int id)
{
    code *const f = s->codes.items[id];
    ctx c = {.s = s, .code = f, .id = id, .marks = !f->walked};
    f->walked = s->round;
    f->walking = true;
    s->depth++;
    c.now.put = arena_alloc((size_t)(f->slots + 1) * sizeof(bool));
    for (int i = 0; i <= f->params; i++) { // What it's handed a task has as its own
        if (f->d->is_async && f->at.items[i] >= 0 && !whole_kind(unwrapped(s->places.items[f->at.items[i]]->type))) set_flag(&c, &f->keeps[i]);
    }
    walk(&c, f->body);
    if (c.marks) {
        c.now.over = false;
        each_in_stmt(f->body, &(each_in){missed, went_by, &c});
    }
    f->walking = false;
    s->depth--;
}

// What a field starts as, for every one made, what a constant is, and what prefabs, scenes and the data's rows are made of
static void walk_values(sharing *s, const decl *d)
{
    static decl nobody;
    bool flags[2] = {false};
    code f = {.d = &nobody, .slots = 1, .result = -1, .keeps = &flags[0], .writes = &flags[1]};
    vec_push(f.at, -1);
    ctx c = {.s = s, .code = &f, .id = -2};
    c.now.put = arena_alloc(2 * sizeof(bool));
    if (d->value && holds(s, d->return_type)) {
        const val v = value(&c, d->value);
        stored(&c, &v, fixed_value(&c, d, d, d->return_type).at, F_KEPT, d->at);
    }
    for (int i = 0; with_fields(d) && i < d->fields.count; i++) {
        const field *x = &d->fields.items[i];
        if (!x->default_value || !holds(s, x->type)) continue;
        const val v = value(&c, x->default_value);
        stored(&c, &v, whole_kind(x->type) ? place_whole(s, x->type) : place_field(s, d, x, true), F_KEPT, x->at);
    }
    for (int i = 0; d->prefab_checked && i < d->prefab_checked->entities.count; i++) value(&c, d->prefab_checked->entities.items[i].spawn);
    for (int i = 0; i < d->data_rows.count; i++) {
        const expr *row = d->data_rows.items[i]->value;
        for (int k = 0; row && k < row->inits.count; k++) {
            const field_init *in = &row->inits.items[k];
            if (!in->value || !in->field || !holds(s, in->field->type)) continue;
            const val v = value(&c, in->value);
            stored(&c, &v, fixed_value(&c, in->field, NULL, in->field->type).at, F_KEPT, in->at);
        }
    }
}

// ---------------------------------------------------------------------------
// What it found, written out

static void put_text(sb *out, const str text)
{
    sb_put(out, "\"");
    for (int i = 0; i < text.len; i++) {
        const char ch = text.ptr[i];
        if (ch == '"' || ch == '\\') sb_put(out, "\\");
        if (ch >= 32) sb_putn(out, &ch, 1);
    }
    sb_put(out, "\"");
}

static void put_reasons(sb *out, const place *p)
{
    sb_put(out, "\"why\":[");
    for (int i = 0; i < p->reasons.count; i++) {
        const reason *r = &p->reasons.items[i];
        const source *src = diag_source(r->at.file);
        sb_printf(out, "%s{\"form\":\"%s\",\"line\":%d,\"code\":", i ? "," : "", form_names[r->form], r->at.line);
        put_text(out, r->code && r->code->name.len ? r->code->name : str_from(""));
        if (r->code && r->code->owner) {
            sb_put(out, ",\"of\":");
            put_text(out, r->code->owner->name);
        }
        sb_put(out, ",\"file\":");
        put_text(out, str_from(src && src->path ? src->path : ""));
        sb_put(out, "}");
    }
    sb_put(out, "]");
}

static bool put_place(sharing *s, sb *out, const int id, const str owner, const char *kind, const str name, const char *path, const loc at, bool any)
{
    const place *p = place_at(s, id);
    const type t = unwrapped(p->type);
    if (p->object) {
        sb_printf(out, "%s\n{\"of\":", any ? "," : "");
        put_text(out, owner);
        sb_printf(out, ",\"kind\":\"%s\",\"name\":", kind);
        put_text(out, name);
        sb_printf(out, ",\"path\":\"%s\",\"type\":\"%s\",\"holds\":\"%s\",\"line\":%d,\"purrs\":%s,\"twice\":%s,", path, type_name(t),
                  holder(t) ? "holder" : "struct", at.line, purrs_own(s, at) && !holds_games(s, p->type) ? "true" : "false", p->twice ? "true" : "false");
        put_reasons(out, p);
        sb_put(out, "}");
        any = true;
    }
    if (holder(t) && holds(s, inside_type(t))) {
        sb deeper = {0};
        sb_printf(&deeper, "%s[]", path);
        return put_place(s, out, place_inside(s, id), owner, kind, name, deeper.data, at, any);
    }
    return any;
}

static bool put_fields(sharing *s, sb *out, const decl *d, bool any)
{
    const char *kind = d->kind == DECL_COMPONENT ? "component" : d->kind == DECL_SINGLETON ? "singleton" : d->kind == DECL_EVENT ? (d->is_command ? "command" : "event")
        : d->kind == DECL_INPUT ? "input" : "struct";
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (f->hidden || !holds(s, f->type) || whole_kind(f->type)) continue;
        any = put_place(s, out, place_field(s, d, f, true), d->part_of ? d->part_of->name : d->name, kind, f->name, "", f->at, any);
    }
    return any;
}

// ---------------------------------------------------------------------------
// What it found, for what compiles the game (sharing.h)
//
// By name and by place in the source: the game may be parsed and checked again before it's asked.

struct sharing_found {
    uint64_t *keys;
    int *values; // One of `whys`, from 1 on, or a sharing_is
    int count, room;
    bool kept;
    VEC(sharing_why) whys;
};

static uint64_t key_with(uint64_t key, const void *bytes, const size_t count)
{
    for (size_t i = 0; i < count; i++) key = (key ^ ((const unsigned char *)bytes)[i]) * 1099511628211ull;
    return (key ^ 0xFF) * 1099511628211ull;
}

static uint64_t key_at(uint64_t key, const loc at)
{
    const source *src = diag_source(at.file);
    if (src && src->path) key = key_with(key, src->path, strlen(src->path));
    const int place[2] = {at.line, at.col};
    return key_with(key, place, sizeof place);
}

// A generic's are apart for each of its types
static uint64_t key_in(uint64_t key, const decl *d)
{
    for (; d; d = d->owner) {
        key = key_with(key, d->name.ptr, (size_t)d->name.len);
        if (d->generic_name) key = key_with(key, d->generic_name, strlen(d->generic_name));
    }
    return key;
}

static uint64_t key_of(const char kind, const decl *in, const loc at, const str name)
{
    uint64_t key = key_with(14695981039346656037ull, &kind, 1);
    key = key_at(key_in(key, in), at);
    key = key_with(key, name.ptr, (size_t)name.len);
    return key ? key : 1;
}

static size_t found_slot(const sharing_found *f, const uint64_t key)
{
    size_t at = (size_t)(key ^ key >> 29) & (size_t)(f->room - 1);
    while (f->keys[at] && f->keys[at] != key) at = (at + 1) & (size_t)(f->room - 1);
    return at;
}

static int found_get(const sharing_found *f, const uint64_t key)
{
    return f && f->room ? f->values[found_slot(f, key)] : 0;
}

static void found_put(sharing_found *f, const uint64_t key, const int value)
{
    if (f->count * 2 >= f->room) {
        const sharing_found old = *f;
        f->room = old.room ? old.room * 2 : 1024;
        f->keys = arena_alloc((size_t)f->room * sizeof *f->keys);
        f->values = arena_alloc((size_t)f->room * sizeof *f->values);
        for (int i = 0; i < old.room; i++) {
            if (!old.keys[i]) continue;
            const size_t at = found_slot(f, old.keys[i]);
            f->keys[at] = old.keys[i];
            f->values[at] = old.values[i];
        }
    }
    const size_t at = found_slot(f, key);
    if (!f->keys[at]) f->count++;
    f->keys[at] = key;
    f->values[at] = value;
}

static uint64_t key_deep(const uint64_t key, const int depth) { return key_with(key, &depth, sizeof depth); }

// What is kept twice of a place and of what's in it, each depth by itself
static void found_place(sharing *s, sharing_found *f, const uint64_t key, int id)
{
    for (int depth = 0; id >= 0; depth++) { // (A type is as deep as it was written)
        const place *p = place_at(s, id);
        if (p->twice && p->object) {
            const reason *r = p->reasons.count ? &p->reasons.items[0] : NULL;
            const sharing_why why = {r ? r->at : (loc){0}, form_names[r ? r->form : F_UNKNOWN]};
            vec_push(f->whys, why);
            found_put(f, key_deep(key, depth), f->whys.count);
            f->kept = true;
        }
        if (!holder(unwrapped(p->type)) || !holds(s, inside_type(p->type))) return;
        id = place_inside(s, id);
    }
}

static const sharing_why *found_why(const sharing_found *f, const uint64_t key, const int depth)
{
    const int at = found_get(f, key_deep(key, depth));
    return at ? &f->whys.items[at - 1] : NULL;
}

static void found_fields(sharing *s, sharing_found *f, const decl *d)
{
    for (int i = 0; i < d->fields.count; i++) {
        const field *x = &d->fields.items[i];
        if (holds(s, x->type) && !whole_kind(x->type)) found_place(s, f, key_of('f', d, x->at, x->name), place_field(s, d, x, true));
    }
}

static uint64_t key_of_binding(const decl *code, const loc local, const str name, const loc at)
{
    return key_at(key_of('b', code, local, name), at);
}

bool sharing_none(const sharing_found *found) { return !found || !found->kept; }

const sharing_why *sharing_field(const sharing_found *found, const decl *owner, const field *f, const int depth)
{
    return found_why(found, key_of('f', owner, f->at, f->name), depth);
}

const sharing_why *sharing_local(const sharing_found *found, const decl *code, const stmt *local, const int depth)
{
    return found_why(found, key_of('l', code, local->at, local->name), depth);
}

const sharing_why *sharing_param(const sharing_found *found, const decl *code, const int index, const int depth)
{
    return found_why(found, key_deep(key_of('p', code, code->at, code->name), index), depth);
}

const sharing_why *sharing_fixed(const sharing_found *found, const decl *constant, const int depth)
{
    return found_why(found, key_of('c', NULL, constant->at, constant->name), depth);
}

const sharing_why *sharing_data(const sharing_found *found, const field *f, const int depth)
{
    return found_why(found, key_of('c', NULL, f->at, f->name), depth);
}

bool sharing_follows(const sharing_found *found, const decl *code, const stmt *local)
{
    (void)found, (void)code, (void)local;
    return false; // No local is a name
}

bool sharing_only_reads(const sharing_found *found, const decl *code, const int index)
{
    return found_get(found, key_deep(key_of('e', code, code->at, code->name), index));
}

sharing_is sharing_binds(const sharing_found *found, const decl *code, const stmt *local, const loc at)
{
    return (sharing_is)found_get(found, key_of_binding(code, local->at, local->name, at));
}

static sharing_is binds(const binding *b) { return b->named ? SHARING_COPY : b->own ? SHARING_OWN : SHARING_PLAIN; }

static const sharing_found *what_it_found(sharing *s, const program *prog)
{
    sharing_found *f = NEW(sharing_found);
    for (int i = 0; i < prog->decls.count; i++) if (with_fields(prog->decls.items[i])) found_fields(s, f, prog->decls.items[i]);
    for (int i = 0; i < prog->local_parts.count; i++) found_fields(s, f, prog->local_parts.items[i]);
    for (int i = 0, count = s->places.count; i < count; i++) {
        const place *p = s->places.items[i];
        if (!p->holds) continue;
        const decl *in = p->kind == P_LOCAL || p->kind == P_PARAM || p->kind == P_RESULT ? s->codes.items[p->code]->d : NULL;
        if (p->kind == P_LOCAL) {
            const stmt *l = p->of_ast;
            found_place(s, f, key_of('l', in, l->at, l->name), i);
        } else if (p->kind == P_PARAM || p->kind == P_RESULT) {
            found_place(s, f, key_deep(key_of('p', in, in->at, in->name), p->kind == P_RESULT ? -1 : p->index), i);
        } else if (p->kind == P_FIXED) {
            const loc at = p->owner ? p->owner->at : ((const field *)p->of_ast)->at;
            found_place(s, f, key_of('c', NULL, at, p->owner ? p->owner->name : ((const field *)p->of_ast)->name), i);
        }
    }
    for (int i = 0; i < s->codes.count; i++) {
        const code *const c = s->codes.items[i];
        for (int k = 0; !c->anything && k <= c->params; k++) {
            if (!c->writes[k]) found_put(f, key_deep(key_of('e', c->d, c->d->at, c->d->name), k), 1);
        }
        for (int k = 0; k < c->bindings.count; k++) {
            const binding *b = &c->bindings.items[k];
            if (b->slot <= c->params) continue; // (A parameter given another value is the function's own from there on)
            const stmt *l = s->places.items[c->at.items[b->slot]]->of_ast;
            found_put(f, key_of_binding(c->d, l->at, l->name, b->at), binds(b));
        }
    }
    return f;
}

// The last line of Purr a front end wrote from a language with objects names the structs that are values there too
// (sharing.h). NULL without one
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

static void read_plain(sharing *s, const program *prog, const char *names)
{
    while (names && *names) {
        const char *end = strchr(names, ',');
        const int len = end ? (int)(end - names) : (int)strlen(names);
        for (int i = 0; i < prog->decls.count; i++) {
            const decl *d = prog->decls.items[i];
            if (d->kind != DECL_STRUCT) continue;
            const str name = d->generic_of ? d->generic_of->name : d->name;
            const char *whole = type_name((type){TY_STRUCT, (decl *)d}); // With its package's name: Godot.Rect2
            const bool named = (name.len == len && memcmp(name.ptr, names, (size_t)len) == 0) || ((int)strlen(whole) == len && memcmp(whole, names, (size_t)len) == 0);
            if (named) table_put(&s->plain, d, 1);
        }
        for (int i = 0; len > 6 && memcmp(names, "List<", 5) == 0 && i < prog->lists.count; i++) { // C#'s events
            const type in = prog->lists.items[i]->fields.items[0].type;
            if (in.decl && in.decl->name.len == len - 6 && memcmp(in.decl->name.ptr, names + 5, (size_t)len - 6) == 0) table_put(&s->plain, prog->lists.items[i], 1);
        }
        names = end ? end + 1 : NULL;
    }
}

static void write_out(sharing *s, const program *prog)
{
    sb out = {0};
    sb_printf(&out, "{\"rounds\":%d,\"functions\":%d,\"missed\":%d,\"places\":[", s->round, s->codes.count, s->missed);
    bool any = false;
    for (int i = 0; i < prog->decls.count; i++) if (with_fields(prog->decls.items[i])) any = put_fields(s, &out, prog->decls.items[i], any);
    for (int i = 0; i < prog->local_parts.count; i++) any = put_fields(s, &out, prog->local_parts.items[i], any);
    sb_put(&out, "],\"locals\":[");
    any = false;
    for (int i = 0, count = s->places.count; i < count; i++) { // Lists and objects this code's own, and what's in them
        const place *p = s->places.items[i];
        if (p->kind != P_LOCAL || !p->holds || !p->has_own) continue;
        const stmt *l = p->of_ast;
        any = put_place(s, &out, i, s->codes.items[p->code]->d->name, "local", l->name, "", l->at, any);
    }
    sb_put(&out, "],\"params\":[");
    any = false;
    for (int i = 0, count = s->places.count; i < count; i++) {
        const place *p = s->places.items[i];
        const decl *d = p->kind == P_PARAM ? s->codes.items[p->code]->d : NULL;
        if (!d || !p->holds) continue;
        const bool own = p->index == s->codes.items[p->code]->params;
        any = put_place(s, &out, i, d->name, "parameter", own ? str_from("this") : d->params.items[p->index].name, "", own ? d->at : d->params.items[p->index].at, any);
    }
    sb_put(&out, "],\"fixed\":[");
    any = false;
    for (int i = 0, count = s->places.count; i < count; i++) { // Constants', and what the data's rows have in a field
        const place *p = s->places.items[i];
        const field *f = p->kind == P_FIXED && !p->owner ? p->of_ast : NULL;
        if (p->kind == P_FIXED) any = put_place(s, &out, i, p->owner ? p->owner->name : f->name, p->owner ? "constant" : "data", p->owner ? p->owner->name : f->name, "", p->owner ? p->owner->at : f->at, any);
    }
    sb_put(&out, "],\"lines\":[");
    any = false;
    for (int i = 0; i < s->codes.count; i++) { // What each line makes of a local
        static const char *const names[] = {"plain", "own", "name", "copy"};
        const code *f = s->codes.items[i];
        for (int k = 0; k < f->bindings.count; k++) {
            const binding *b = &f->bindings.items[k];
            if (b->slot <= f->params) continue;
            sb_printf(&out, "%s\n{\"does\":\"%s\",\"name\":", any ? "," : "", names[binds(b)]);
            put_text(&out, ((const stmt *)s->places.items[f->at.items[b->slot]]->of_ast)->name);
            sb_put(&out, ",\"code\":");
            put_text(&out, f->d->name);
            sb_printf(&out, ",\"line\":%d,\"col\":%d}", b->at.line, b->at.col);
            any = true;
        }
    }
    sb_put(&out, "]}\n");
    FILE *file = strcmp(prog->sharing->out, "-") == 0 ? stdout : fopen(prog->sharing->out, "wb");
    if (!file) {
        diag_error((loc){0}, "can't write '%s'", prog->sharing->out);
        return;
    }
    fwrite(out.data, 1, out.len, file);
    if (file != stdout) fclose(file);
}

void settle_sharing(program *prog)
{
    sharing all = {.prog = prog}, *const s = &all;
    diag_phase(NULL);
    s->files = diag_source_count();
    s->maps = arena_alloc((size_t)(s->files + 1) * sizeof *s->maps);
    s->objects = arena_alloc((size_t)(s->files + 1) * sizeof *s->objects);
    for (int i = 0; i < s->files; i++) {
        const source *src = diag_source(i);
        s->maps[i] = src && src->path && !src->package && !src->graph ? lines_map_read(src->path) : NULL;
        const char *plain = plain_line(src);
        s->objects[i] = plain != NULL;
        s->said |= plain != NULL;
        s->lowered |= s->maps[i] || plain;
        read_plain(s, prog, plain);
    }
    read_plain(s, prog, prog->sharing->values);
    find_quiet(s, prog);
    for (int i = 0; i < prog->maps.count; i++) if (prog->maps.items[i]->entry) table_put(&s->entries, prog->maps.items[i]->entry, i);
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        if (d->kind == DECL_FUNCTION || d->kind == DECL_SYSTEM) add_code(s, d, d->body, false);
        if (d->kind == DECL_INPUT) {
            add_code(s, d, d->body, true);
            add_code(s, d, d->sanitize, true);
            add_code(s, d, d->extrapolate, true);
        }
        for (int k = 0; k < d->methods.count; k++) {
            const decl *m = d->methods.items[k];
            add_code(s, m, m->body, false);
            if (m->placement_method) add_code(s, m->placement_method, m->placement_method->body, false);
        }
    }
    do {
        s->round++;
        s->changed = false;
        for (int i = 0; i < prog->decls.count; i++) walk_values(s, prog->decls.items[i]);
        for (int i = 0; i < prog->local_parts.count; i++) walk_values(s, prog->local_parts.items[i]);
        for (int i = 0; i < s->codes.count; i++) if (s->codes.items[i]->walked != s->round) walk_code(s, i);
    } while (s->changed);
    prog->found = what_it_found(s, prog);
    diag_phase("proving objects unshared");
    if (prog->sharing->out) write_out(s, prog);
    for (int i = 0; i < s->files; i++) lines_map_free(s->maps[i]);
}
