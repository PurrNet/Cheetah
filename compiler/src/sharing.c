#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sharing.h"

#include "find.h"
#include "lines_map.h"
#include "purity.h"
#include "types.h"

// Which places keep objects nobody else keeps: see sharing.h, which says the rule.
//
// All code is walked in the order it runs, both ways through an `if` and a loop until its rounds add nothing, and all of that
// again until nothing new is found. What is found is only ever added, so it ends by itself, and the order the functions
// are gone through in changes nothing of it.
//
// - A place is a number: a field of a type, what the list in one holds, a local, a parameter, what a function gives. An
//   object that goes from one to another makes them one place from then on (`join`), whichever entity's or object's they
//   are. So a name for an object is of the very place the object is in, and no call has to be told whose place is meant.
// - `below` is all that can be got to from a place.
// - A value is what it is to the code that has it (OWN, NAME, COPY...), and `strike` ends names and copies as something
//   is written.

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
    F_LATE,    // var x = bag[0]; bag.RemoveAt(0); x.n++;
    F_WAITED,  // var x = bag[0]; await ...; x.n++;
    F_COPY,    // var row = rows[0]; row.items.Add(1); of a plain value `row`
    F_ONE_OF,  // var x = early ? a.x : b.x; x.n++;
    F_UNKNOWN, // Not something this file knows
    F_COUNT,
} form;

static const char *const form_names[F_COUNT] = {"kept", "after", "late", "waited", "copy", "one of", "unknown"};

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
// What a value is to the code that has it

enum {
    OWN = 1,       // The object itself, which nothing else has
    NAME = 2,      // A name for the place it is in: it says what is there now
    COPY = 4,      // Of the place it is in, as it was then: a plain value with objects in it
    HANDED = 8,    // A parameter's: the calls say what it is
    READ = 16,     // ...and it's only read, or it's a name for that or for what's in it. Of an argument, while the others are worked out
    PUT = 32,      // Its object was stored
    LATE = 64,     // What it names may be gone from there, or what it's a copy of may say something else by now
    WAITED = 128,  // ...as the code waited
    CHANGED = 256, // A name's: what it names was changed, by another way than it
    ONE_OF = 512,  // `early ? x : y`: no line says which
    NONE = 1024,   // No object, or none that is known yet
};

// What it was reached through, a bit each: a parameter, a method's own value, or the world. None of them: this code has it
#define BY_LAST 60 // The bit of all the parameters after the 60th
#define BY_THIS (1ull << 61)
#define BY_WORLD (1ull << 62)

typedef struct slots {
    int slot;
    const struct slots *next;
} slots;

typedef struct val {
    int at;          // The place it's in, or -1 for what has no object in it
    int object;      // Of a plain value or a number: the object it's part of, or -1
    unsigned is;
    uint64_t by;
    const slots *of;  // The locals and parameters it was read from, themselves
    const slots *via; // ...or by way of
} val;

static const val nothing = {.at = -1, .object = -1}, none = {.at = -1, .object = -1, .is = NONE};

enum { BY_ITSELF = -1, BY_TWO = -2 };

typedef struct slot {
    unsigned is;
    uint64_t by;
    int line; // Which binding made it the name it is, and one more; or BY_ITSELF, with what it has itself; or BY_TWO of those
} slot;

typedef struct state {
    bool over;   // Nothing comes here
    slot *slots; // The parameters, a method's own value, then the locals
} state;

// It writes `place`, by way of a parameter or (-1) of anything else
typedef struct effect {
    int param, place;
} effect;

typedef struct tie {
    int slot, with;
} tie;

typedef struct binding {
    int slot, next; // `next`: another of the same line's, or -1
    loc at;
    unsigned is;
} binding;

typedef struct code {
    const decl *d;
    const stmt *body;
    int params;    // How many, a method's own value not counted
    int slots;     // ...and with it and the locals
    VEC(int) at;   // The place of each slot, or -1
    int result;
    bool returns;  // An object, on some way
    bool *keeps;   // What it's handed there it stores, gives back or has while it waits: the caller has to have let go of it
    bool *late;    // Of a plain value handed by `mut`: written or read after the object it's in may be elsewhere
    bool *changes; // By way of that one it writes something
    VEC(effect) effects;
    table effect_of;
    bool anything; // It runs code nobody here knows
    bool *follows; // The local has to be the name it is (sharing.h)
    loc *two;      // ...and where it's used first with two lines behind it, each of which can have said what it is
    VEC(tie) ties; // ...as another has that was read through it
    VEC(binding) bindings;
    table binding_of; // The first of each line's
    int walked;    // The round it was last walked in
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
    table code_of, fields, wholes, slots, made, fixed, holds, entries, plain, games, quiet;
    VEC(int) packages; // The fields of packages' own components that hold objects
    lines_map **maps;  // Of each file, where a front end lowered it
    bool *objects;     // ...and whether it says it's of a language with objects
    bool said;         // One of them does: the others are Purr, whose lists are values
    int files;
    bool lowered;      // One of them has
    bool changed;
    int round, depth;
} sharing;

typedef struct way_out {
    state *to;
    int declared; // How many locals there are around it
} way_out;

typedef struct ctx {
    sharing *s;
    code *code;
    int id;
    state now;
    pending *waiting; // Values worked out, and not used yet
    VEC(int) declared; // The slots of the blocks this is in
    VEC(way_out) breaks, continues, returns; // (`returns` of a block that is handed to a call)
} ctx;

// ---------------------------------------------------------------------------
// Types

static type unwrapped(type t)
{
    for (int i = 0; i < 16 && t.decl; i++) {
        if (t.kind == TY_OPTIONAL || t.kind == TY_FAILABLE) t = t.decl->fields.items[0].type;
        else if (t.kind == TY_STRUCT && t.decl->optional_of) t = t.decl->fields.items[0].type;
        else break;
    }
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
    if (!t.decl) return false;
    if (is_object(s, t)) return true;
    switch (t.kind) {
    case TY_STRUCT: case TY_COMPONENT: case TY_SINGLETON: case TY_EVENT: case TY_INPUT: break;
    default: return false;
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

// Whether what an object in `of` says, or those in a plain value there, changes as `written` is: it is in it
static bool told_by(sharing *s, const int of, const int written)
{
    const place *p = place_at(s, of);
    if (p->object) return reaches(s, of, written) && (p != place_at(s, written) || p->round);
    const type t = unwrapped(p->type);
    for (int i = 0; p->holds && i < t.decl->fields.count; i++) {
        const field *f = &t.decl->fields.items[i];
        const int in = !holds(s, f->type) ? -1 : whole_kind(f->type) ? place_whole(s, f->type) : place_field(s, t.decl, f, false);
        if (in >= 0 && (s->places.items[in]->object ? reaches(s, in, written) : told_by(s, in, written))) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// The code's state

static state nowhere(const ctx *c) { return (state){true, arena_alloc((size_t)(c->code->slots + 1) * sizeof(slot))}; }

static state state_copy(const ctx *c, const state of)
{
    state out = {.over = of.over, .slots = arena_alloc((size_t)(c->code->slots + 1) * sizeof(slot))};
    memcpy(out.slots, of.slots, (size_t)c->code->slots * sizeof(slot));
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
        slot *const a = &into->slots[i];
        const slot *b = &from.slots[i];
        const int line = a->line == b->line || !b->line ? a->line : a->line ? BY_TWO : b->line;
        changed |= (a->is | b->is) != a->is || (a->by | b->by) != a->by || a->line != line;
        *a = (slot){a->is | b->is, a->by | b->by, line};
    }
    return changed;
}

static reason because(const ctx *c, const form f, const loc at) { return (reason){f, at, c->code->d}; }

static void hold(ctx *c, pending *p, val *v)
{
    p->v = v;
    p->next = c->waiting;
    c->waiting = p;
}

static void let_go(ctx *c) { c->waiting = c->waiting->next; }

static bool set_flag(const ctx *c, bool *flag)
{
    if (!*flag) c->s->changed = *flag = true;
    return *flag;
}

static const slots *slots_with(const slots *of, const int slot)
{
    for (const slots *p = of; p; p = p->next) if (p->slot == slot) return of;
    slots *one = NEW(slots);
    *one = (slots){slot, of};
    return one;
}

static const slots *slots_both(const slots *a, const slots *b)
{
    for (; b; b = b->next) a = slots_with(a, b->slot);
    return a;
}

static val val_join(const ctx *c, const val a, const val b)
{
    if (a.at < 0) return b;
    if (b.at < 0) return a;
    if (!place_at(c->s, a.at)->holds || !place_at(c->s, b.at)->holds) return nothing; // Numbers
    join(c->s, a.at, b.at);
    return (val){a.at, a.object < 0 ? b.object : a.object, a.is | b.is | ONE_OF, a.by | b.by, slots_both(a.of, b.of), slots_both(a.via, b.via)};
}

// ---------------------------------------------------------------------------
// What ends a name
//
// A name says a place as it was when it was bound: `bag[2]`, whatever is there. It is good until something is written that the
// object may be in: `bag[2]` itself, another element, as those after it may move, `bag`, or what that is in. A copy is
// good until something in it is written.

typedef struct writing {
    int place;
    uint64_t by;
    unsigned ends; // LATE, and what else to say
} writing;

static unsigned struck(ctx *c, const val *v, const writing *w, const bool waits)
{
    // (A local's own object, as a line has mentioned it, is the local's: it's a name until the line uses it)
    const unsigned is = waits && v->of && v->is & OWN ? v->is | NAME : v->is;
    if (v->at < 0 || !(is & (NAME | COPY | HANDED))) return 0;
    // (Written by way of the parameter: it's where it was, and says so)
    const bool itself = is & HANDED && !(is & (NAME | COPY)) && v->by == w->by && !(v->by & (BY_WORLD | 1ull << BY_LAST));
    if (itself && !waits) return 0;
    const bool moved = reaches(c->s, w->place, v->at), told = told_by(c->s, v->at, w->place);
    unsigned out = told ? CHANGED : 0;
    if ((is & NAME && moved) || (is & (COPY | READ) && told) || (is & HANDED && (moved || (told && !itself)))) out |= w->ends;
    return out;
}

static void strike(ctx *c, const writing w)
{
    for (int i = 0; i < c->code->slots; i++) {
        slot *const x = &c->now.slots[i];
        if (!(x->is & (NAME | COPY | HANDED)) || c->code->at.items[i] < 0) continue;
        const val v = {.at = c->code->at.items[i], .is = x->is, .by = x->by};
        x->is |= struck(c, &v, &w, false);
    }
    for (pending *p = c->waiting; p; p = p->next) p->v->is |= struck(c, p->v, &w, true);
}

static uint64_t param_bit(const int param) { return 1ull << (param < BY_LAST ? param : BY_LAST); }

// Something else is put into `what`, which was come to by `by`
static void written(ctx *c, const int what, const uint64_t by)
{
    if (what < 0) return;
    sharing *const s = c->s;
    code *const f = c->code;
    const int at = first(s, what);
    if (s->places.items[at]->kind == P_WHOLE) return; // (Its fields are what's put elsewhere: it stays what it was)
    for (int param = -1; by && param <= f->params; param++) { // For its calls
        if (!(by & (param < 0 ? BY_WORLD : param == f->params ? BY_THIS : param_bit(param)))) continue;
        const void *key = (const void *)((((size_t)at + 1) << 10 | (size_t)(param + 2)) << 4);
        if (table_get(&f->effect_of, key) >= 0) continue;
        const effect e = {param, at};
        table_put(&f->effect_of, key, f->effects.count);
        vec_push(f->effects, e);
        if (param >= 0) f->changes[param] = true;
        s->changed = true;
    }
    strike(c, (writing){at, by, LATE});
}

// The object of the local or the parameter `of`, which is in `from`, is stored or dropped: what was a name for it, or in it,
// isn't one any more, and what this code came to by way of it others come to as well
static void gone(ctx *c, const int of, const int from)
{
    for (int i = 0; i < c->code->slots; i++) {
        slot *const x = &c->now.slots[i];
        const int at = c->code->at.items[i];
        if (i == of || at < 0 || !(x->is & (NAME | COPY | HANDED))) continue;
        if (x->is & (NAME | HANDED) && reaches(c->s, from, at)) x->is |= LATE;
        x->by |= BY_WORLD;
    }
    for (pending *p = c->waiting; p; p = p->next) {
        val *const v = p->v;
        if (v->at < 0 || !(v->is & (NAME | COPY) || v->of)) continue;
        if ((v->is & (NAME | HANDED) || v->of) && reaches(c->s, from, v->at)) v->is |= LATE;
        v->by |= BY_WORLD;
    }
}

// Code nobody here knows ran, or ticks went by. (What only this code has is after a wait what it was before)
static void all_late(ctx *c, const unsigned why)
{
    const bool waits = why & WAITED;
    for (int i = 0; i < c->code->slots; i++) {
        slot *const x = &c->now.slots[i];
        const int at = c->code->at.items[i];
        if (at < 0 || !(x->is & (NAME | COPY | HANDED)) || (c->s->places.items[at]->kind == P_WHOLE && !(x->is & COPY)) || (waits && !x->by)) continue;
        x->is |= why;
    }
    for (pending *p = c->waiting; p; p = p->next) {
        val *const v = p->v;
        if (v->at >= 0 && (v->is & (NAME | COPY | HANDED) || v->of) && !(waits && !v->by)) v->is |= why;
    }
}

// The caller's object that what `v` names is in may be elsewhere by now. (Of a parameter that is a part of one: only it knows)
static void late_there(ctx *c, const val *v)
{
    for (const slots *p = v->object < 0 ? v->via : NULL; p; p = p->next) {
        if (p->slot <= c->code->params && c->now.slots[p->slot].is & HANDED) set_flag(c, &c->code->late[p->slot]);
    }
}

static void follow(ctx *c, const slots *of)
{
    for (; of; of = of->next) c->code->follows[of->slot] = true;
}

// `v` is looked at
static void use(ctx *c, val *v, const loc at)
{
    if (v->is & (PUT | LATE) && v->at >= 0) {
        const reason why = because(c, v->is & PUT ? F_AFTER : v->is & WAITED ? F_WAITED : F_LATE, at);
        twice(c->s, v->at, why);
        twice(c->s, v->object, why);
        late_there(c, v);
    }
    if (v->is & CHANGED) follow(c, v->via);
    v->is &= ~(unsigned)(PUT | LATE | WAITED | CHANGED);
}

// What `v` names is changed by way of it: `written` is, which is in it
static void edited(ctx *c, const val *v, const int written, const loc at)
{
    sharing *const s = c->s;
    follow(c, v->via);
    if (v->at < 0 || !(v->is & (COPY | READ | ONE_OF))) return;
    const reason why = because(c, v->is & ONE_OF ? F_ONE_OF : F_COPY, at);
    if (v->object >= 0) twice(s, v->object, why);
    const place *p = place_at(s, v->at);
    const type t = unwrapped(p->type);
    if (p->object) twice(s, v->at, why);
    for (int i = 0; !p->object && p->holds && i < t.decl->fields.count; i++) { // In one of a plain value's objects
        const field *f = &t.decl->fields.items[i];
        if (!holds(s, f->type) || whole_kind(f->type)) continue;
        const int in = place_field(s, t.decl, f, true);
        if (written >= 0 && reaches(s, in, written) && first(s, in) != first(s, written)) twice(s, in, why);
    }
}

// `v` goes into the place `into`
static void stored(ctx *c, val *v, const int into, const loc at)
{
    sharing *const s = c->s;
    if (v->at < 0 || into < 0 || !place_at(s, v->at)->holds) return;
    use(c, v, at);
    join(s, into, v->at);
    if (v->is & (NAME | COPY)) {
        twice(s, into, because(c, F_KEPT, at));
        twice(s, v->object, because(c, F_KEPT, at));
    }
    for (const slots *p = v->of; p; p = p->next) {
        slot *const x = &c->now.slots[p->slot];
        if (x->is & HANDED) set_flag(c, &c->code->keeps[p->slot]);
        x->is |= PUT;
        x->by |= BY_WORLD;
        gone(c, p->slot, c->code->at.items[p->slot]);
    }
}

// Something nobody here knows has it
static void unknown(ctx *c, val *v, const loc at)
{
    if (v->at < 0 || !place_at(c->s, v->at)->holds) return;
    stored(c, v, v->at, at);
    twice(c->s, v->at, because(c, F_UNKNOWN, at));
    twice(c->s, v->object, because(c, F_UNKNOWN, at));
}

// The locals declared since there were `mark` go
static void leave(ctx *c, const int mark)
{
    for (int i = mark; i < c->declared.count; i++) {
        const int at = c->declared.items[i];
        slot *const x = &c->now.slots[at];
        const slot was = *x;
        *x = (slot){0};
        if (was.is & OWN) gone(c, at, c->code->at.items[at]);
    }
}

static void jump(ctx *c, const way_out *to)
{
    leave(c, to->declared);
    state_join(c, to->to, c->now);
    c->now.over = true;
}

static binding *binding_at(code *f, const void *line, const int slot, const loc at)
{
    const int had = table_get(&f->binding_of, line);
    for (int i = had; i >= 0; i = f->bindings.items[i].next) if (f->bindings.items[i].slot == slot) return &f->bindings.items[i];
    const binding one = {slot, had, at, 0};
    table_put(&f->binding_of, line, f->bindings.count);
    vec_push(f->bindings, one);
    return &f->bindings.items[f->bindings.count - 1];
}

// A local is given `v`, by `line`
static void bound(ctx *c, const int to, val v, const void *line, const loc at)
{
    sharing *const s = c->s;
    code *const f = c->code;
    slot *const x = &c->now.slots[to];
    const int own = f->at.items[to];
    if (v.at >= 0) {
        use(c, &v, at);
        join(s, own, v.at);
    }
    for (const pending *p = c->waiting; p; p = p->next) { // (A foreach goes on over the one it had)
        for (const slots *k = p->v->via; k; k = k->next) if (k->slot == to) f->follows[to] = true;
    }
    if (x->is & OWN) {
        pending p;
        hold(c, &p, &v);
        gone(c, to, own);
        let_go(c);
        if (v.at >= 0) use(c, &v, at);
    }
    *x = (slot){.line = BY_ITSELF};
    if (v.at < 0) return;
    unsigned is = v.is & (OWN | NAME | COPY | READ | ONE_OF);
    if (v.of) { // Another local's or a parameter's, which has it still
        is = (is & ~(unsigned)OWN) | (v.is & (OWN | HANDED) ? NAME : 0);
    }
    if (!(is & NAME)) is &= ~(unsigned)ONE_OF; // (Of two made on the spot, the local has the one)
    if (!place_at(s, own)->object && is & NAME) is = (is & ~(unsigned)NAME) | COPY;
    x->is = is;
    x->by = v.by;
    for (const slots *p = v.via; p; p = p->next) {
        const tie one = {to, p->slot};
        bool had = one.slot == one.with;
        for (int i = 0; i < f->ties.count && !had; i++) had = f->ties.items[i].slot == one.slot && f->ties.items[i].with == one.with;
        if (!had) vec_push(f->ties, one);
    }
    binding *const b = binding_at(f, line, to, at);
    b->is |= is;
    if (is & NAME && !(is & (COPY | ONE_OF))) x->line = (int)(b - f->bindings.items) + 1;
    if (is & OWN) s->places.items[own]->has_own = true;
}

// ---------------------------------------------------------------------------
// Expressions

static val value(ctx *c, const expr *e);
static val value_of(ctx *c, const expr *e, bool writes);
static void walk(ctx *c, const stmt *s);
static val run(ctx *c, const expr *e);

static int slot_of_local(const ctx *c, const stmt *local)
{
    const int id = table_get(&c->s->slots, local);
    return id < 0 || c->s->places.items[id]->code != c->id ? -1 : c->s->places.items[id]->index;
}

static val slot_value(ctx *c, const int at, const loc where)
{
    if (at < 0 || c->code->at.items[at] < 0) return (val){.at = -1, .object = -1, .is = OWN}; // No object is in it: nor is a part of it in one
    const slot *x = &c->now.slots[at];
    if (x->line == BY_TWO && !c->code->two[at].line) c->code->two[at] = where;
    const slots *of = slots_with(NULL, at);
    val v = {c->code->at.items[at], -1, x->is, x->by, of, of};
    const place *p = place_at(c->s, v.at);
    if (p->object || (x->is & HANDED && (x->is & LATE || !p->holds))) use(c, &v, where);
    return v;
}

static val whole_value(ctx *c, const type t, const uint64_t by)
{
    return (val){.at = place_whole(c->s, t), .object = -1, .is = NAME, .by = by};
}

// What has it made is nobody else's
static val own_value(ctx *c, const void *at, const type t)
{
    if (!holds(c->s, t)) return nothing;
    return (val){.at = place_of(c->s, &c->s->made, P_MADE, at, NULL, t), .object = -1, .is = OWN};
}

static val fixed_value(ctx *c, const void *at, const decl *constant, const type t)
{
    if (!holds(c->s, t) || !at) return nothing;
    return (val){.at = place_of(c->s, &c->s->fixed, P_FIXED, at, constant, t), .object = -1, .is = NAME, .by = BY_WORLD};
}

// A part of what `o` is, which is in `id`
static val part_of(ctx *c, const val *o, const int id)
{
    if (id < 0) return nothing;
    if (o->at < 0 && o->is & OWN) return *o;
    const place *p = place_at(c->s, id), *in = o->at < 0 ? NULL : place_at(c->s, o->at);
    val v = {.at = id, .object = in && in->object ? o->at : o->object, .by = o->by, .via = o->via};
    if (p->object) v.object = -1;
    v.is = o->is & (NAME | COPY | READ | OWN | ONE_OF);
    if (o->of && o->is & (OWN | HANDED)) v.is = (v.is & ~(unsigned)OWN) | NAME; // (Of a value this line alone has, the part is all that's left)
    if (!in || !in->object) v.is |= o->is & (PUT | LATE | WAITED | CHANGED);
    if (!v.is && !o->via) v.is = NAME, v.by |= BY_WORLD; // (Not known to be anyone's: it's somewhere)
    return v;
}

static val field_value(ctx *c, const val *o, const type owner, const field *f, const bool writes)
{
    if (whole_kind(f->type)) { // A query's row: the component
        val v = whole_value(c, f->type, o->by);
        if (o->is & COPY) v.is = COPY;
        return v;
    }
    return part_of(c, o, place_field(c->s, owner.decl, f, writes || holds(c->s, f->type)));
}

static val inside_value(ctx *c, const val *o) { return o->at < 0 ? nothing : part_of(c, o, place_inside(c->s, o->at)); }

// The one or the other, of which either may be none
static val two_ways(ctx *c, const expr *a, const expr *b)
{
    const state before = state_copy(c, c->now);
    val x = value(c, a);
    state after = state_copy(c, c->now);
    c->now = before;
    pending p;
    hold(c, &p, &x);
    const val y = value(c, b);
    let_go(c);
    state_join(c, &after, c->now);
    c->now = after;
    return val_join(c, x, y);
}

// `.Copy()`, which the front ends write where the language makes one: the objects in it are the same ones
static val copied(ctx *c, const expr *e, val v)
{
    sharing *const s = c->s;
    use(c, &v, e->at);
    const val out = own_value(c, e, e->type);
    if (out.at < 0) return out;
    const type t = unwrapped(e->type);
    const reason why = because(c, F_KEPT, e->at);
    if (holder(t) && holds(s, inside_type(t))) {
        join(s, place_inside(s, out.at), place_inside(s, v.at));
        twice(s, place_inside(s, v.at), why);
    }
    for (int i = 0; !holder(t) && i < t.decl->fields.count; i++) {
        const field *f = &t.decl->fields.items[i];
        if (holds(s, f->type) && !whole_kind(f->type)) twice(s, place_field(s, t.decl, f, true), why);
    }
    return out;
}

static val constant_value(ctx *c, const expr *e)
{
    return e->bind == BIND_CONST || e->bind == BIND_TWEAK || e->bind == BIND_ASSET ? fixed_value(c, e->constant, e->constant, e->type) : nothing;
}

static type own_type(const ctx *c)
{
    const decl *owner = c->code->d->owner ? c->code->d->owner : c->code->d;
    return (type){owner->kind == DECL_SINGLETON ? TY_SINGLETON : owner->kind == DECL_INPUT ? TY_INPUT : owner->kind == DECL_STRUCT ? TY_STRUCT : TY_COMPONENT, (decl *)owner};
}

// What a method's or an input's own code is of
static val own_self(ctx *c, const loc at)
{
    return c->code->at.items[c->code->params] >= 0 ? slot_value(c, c->code->params, at) : whole_value(c, own_type(c), BY_THIS);
}

static val name_value(ctx *c, const expr *e, const bool writes)
{
    switch (e->bind) {
    case BIND_LOCAL:
        if (e->local->query) return (val){.at = -1, .object = -1, .is = NAME, .by = BY_WORLD};
        return slot_value(c, slot_of_local(c, e->local), e->at);
    case BIND_PARAM:
        if (e->param->edit) return whole_value(c, e->param->type, BY_WORLD);
        for (int i = 0; i < c->code->params; i++) if (&c->code->d->params.items[i] == e->param) return slot_value(c, i, e->at);
        return nothing; // A sampled input's devices and the like
    case BIND_FIELD: {
        const val self = own_self(c, e->at);
        return e->field ? field_value(c, &self, own_type(c), e->field, writes) : nothing;
    }
    default: return constant_value(c, e);
    }
}

static val member_value(ctx *c, const expr *e, const bool writes)
{
    sharing *const s = c->s;
    if (names_no_value(e->object)) return constant_value(c, e);
    if (e->property) return run(c, e);
    val o = value(c, e->object);
    if (e->data_field) return fixed_value(c, e->data_field, NULL, e->type);
    const type of = unwrapped(e->object->type);
    if (of.decl && table_get(&s->entries, of.decl) >= 0) return str_eq_c(e->member, "value") ? o : nothing; // (The entry is what's under the key)
    if (e->field && of.decl && (of.kind == TY_STRUCT || whole_kind(of) || o.at < 0)) {
        return field_value(c, &o, e->local_field && of.decl->local_part ? (type){of.kind, of.decl->local_part} : of, e->field, writes);
    }
    if (holds(s, e->type)) unknown(c, &o, e->at);
    return nothing;
}

static val value_at(ctx *c, const expr *e, const bool writes)
{
    sharing *const s = c->s;
    switch (e->kind) {
    case E_INT: case E_FLOAT: case E_BOOL: case E_STRING: case E_HAS: case E_THIS:
        return nothing;
    case E_NULL:
        return none;
    case E_DEFAULT:
        return own_value(c, e, e->type);
    case E_NAME:
        return name_value(c, e, writes);
    case E_MEMBER:
        return member_value(c, e, writes);
    case E_INDEX: {
        val o = value(c, e->object);
        pending p;
        hold(c, &p, &o);
        value(c, e->lhs);
        let_go(c);
        use(c, &o, e->at);
        return holder(unwrapped(e->object->type)) ? inside_value(c, &o) : nothing; // (Text, a device's touches)
    }
    case E_UNARY:
    case E_BINARY: {
        if (e->method) return run(c, e);
        if (e->op == T_AND || e->op == T_OR) {
            value(c, e->lhs);
            two_ways(c, e->rhs, NULL);
            return nothing;
        }
        const bool tests = e->op == T_EQ || e->op == T_NE;
        val a = value(c, e->lhs);
        pending p;
        hold(c, &p, &a);
        val b = value(c, e->rhs);
        let_go(c);
        if (tests && e->lhs->kind != E_NULL && e->rhs->kind != E_NULL) unknown(c, &a, e->at), unknown(c, &b, e->at); // Whether the two are one
        return nothing;
    }
    case E_CONDITIONAL:
        value(c, e->cond);
        return two_ways(c, e->lhs, e->rhs);
    case E_COALESCE: {
        val v = value(c, e->lhs);
        pending p;
        hold(c, &p, &v);
        const val other = two_ways(c, e->rhs, NULL);
        let_go(c);
        return val_join(c, v, other);
    }
    case E_TRY: case E_DEFAULTED:
        return value(c, e->lhs);
    case E_IS: {
        const val v = value(c, e->lhs);
        const int to = e->binding ? slot_of_local(c, e->binding) : -1;
        if (to >= 0) {
            vec_push(c->declared, to);
            bound(c, to, v, e->binding, e->binding->at);
        }
        return nothing;
    }
    case E_SWITCH: {
        value(c, e->object);
        const state before = state_copy(c, c->now);
        state after = nowhere(c);
        val v = none;
        pending p;
        hold(c, &p, &v);
        for (int i = 0; i < e->args.count; i++) {
            c->now = state_copy(c, before);
            const val one = value(c, e->args.items[i]);
            v = val_join(c, v, one);
            state_join(c, &after, c->now);
        }
        let_go(c);
        if (e->args.count) c->now = after;
        return v;
    }
    case E_INTERP:
        for (int i = 0; i < e->args.count; i++) value(c, e->args.items[i]);
        return nothing;
    case E_LIST: {
        const type t = unwrapped(e->type);
        const val out = own_value(c, e, e->type);
        const bool objects = out.at >= 0 && holder(t) && holds(s, inside_type(t));
        for (int i = 0; i < e->args.count; i++) {
            val v = value(c, e->args.items[i]);
            if (objects && !e->sized && (!e->entries || i % 2 == 1)) stored(c, &v, place_inside(s, out.at), e->args.items[i]->at);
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
            val v = value(c, in->value);
            if (f && of) stored(c, &v, v.at < 0 ? -1 : place_field(s, of, f, true), in->value->at);
            else unknown(c, &v, in->value->at);
        }
        if (whole_kind(t)) return (val){.at = place_whole(s, t), .object = -1, .is = OWN};
        return own_value(c, e, e->type);
    }
    case E_AWAIT: {
        val v = value(c, e->lhs);
        pending p;
        hold(c, &p, &v);
        all_late(c, LATE | WAITED);
        let_go(c);
        return v;
    }
    case E_STEP: {
        const val v = value_of(c, e->lhs, true);
        edited(c, &v, v.at, e->at);
        written(c, v.at, v.by);
        return nothing;
    }
    case E_BLOCK: { // Its value is one of the block's names
        const int mark = c->declared.count;
        for (int i = 0; i < e->block->stmts.count; i++) walk(c, e->block->stmts.items[i]);
        val v = value(c, e->lhs);
        const slots *outer = NULL;
        for (const slots *p = v.of; p; p = p->next) { // What a local of the block has goes on in the value
            bool inner = false;
            for (int i = mark; i < c->declared.count; i++) inner |= c->declared.items[i] == p->slot;
            if (inner) c->now.slots[p->slot].is &= ~(unsigned)OWN;
            else outer = slots_with(outer, p->slot);
        }
        v.of = outer;
        pending p;
        hold(c, &p, &v);
        leave(c, mark);
        c->declared.count = mark;
        let_go(c);
        return v;
    }
    case E_CALL:
    case E_METHOD:
        return run(c, e);
    }
    return nothing;
}

// The value of `e`, or the place where it `writes`. An object nothing above says the place of is anyone's
static val value_of(ctx *c, const expr *e, const bool writes)
{
    if (!e || c->now.over) return none;
    val v = value_at(c, e, writes);
    if (v.at >= 0 || v.is || !holds(c->s, e->type) || c->now.over || names_no_value(e)) return v;
    v = own_value(c, e, e->type);
    unknown(c, &v, e->at);
    return v;
}

static val value(ctx *c, const expr *e)
{
    val v = value_of(c, e, false);
    if (v.at < 0) return v;
    if (place_at(c->s, v.at)->object) use(c, &v, e->at);
    return e->copied ? copied(c, e, v) : v;
}

// ---------------------------------------------------------------------------
// Calls

// What a call of `d` runs: the one that replaced a virtual one. (A dispatch is written out as the cases it asks for)
static const decl *runs(const decl *d)
{
    while (d && d->replaced_by) d = d->replaced_by;
    return d;
}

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

// A local that's an `out` argument is given `v`, at its own declaration or at the argument
static void bound_out(ctx *c, const expr *a, const val v)
{
    const stmt *l = made_by(a);
    const int to = l ? slot_of_local(c, l) : -1;
    if (to < 0) return;
    if (a->out_local) vec_push(c->declared, to);
    bound(c, to, v, a, a->out_local ? l->at : a->at);
}

// A call puts an object of its own into the variable `v`
static void given_own(ctx *c, const val *v)
{
    for (const slots *p = v->of; p; p = p->next) if (p->slot > c->code->params) c->now.slots[p->slot].is |= OWN;
}

// The place may have another by now, and all that is in it
static void all_written(ctx *c, const int at, const uint64_t by)
{
    reaches(c->s, at, at);
    const uint32_t *const below = place_at(c->s, at)->below;
    for (int i = 0, words = place_at(c->s, at)->words; i < words * 32; i++) if (below[i / 32] >> i % 32 & 1) written(c, i, by);
}

static void changed_all(ctx *c, val *v, const loc at)
{
    if (v->at < 0) return;
    use(c, v, at);
    edited(c, v, v->at, at);
    all_written(c, v->at, v->by);
    given_own(c, v);
}

// Arguments of what the engine, C or Purr's own code does: read on the spot, or changed where they are
static void engine_args(ctx *c, const expr *e, const decl *d)
{
    for (int i = 0; i < e->args.count; i++) {
        const expr *a = e->args.items[i];
        const param *p = d && i < d->params.count ? &d->params.items[i] : NULL;
        const bool changes = a->is_out || (i < 32 && ((e->arg_mut | e->arg_out) >> i & 1u)) || (p && (p->mode == PARAM_MUT || p->is_out));
        if (made_by(a)) {
            bound_out(c, a, own_value(c, a, made_by(a)->type));
            continue;
        }
        val v = changes ? value_of(c, a, true) : value(c, a);
        use(c, &v, a->at);
        if (changes) changed_all(c, &v, a->at);
    }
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

// The arguments are worked out: those the function stores or changes, what it writes, and what it gives
static val call_known(ctx *c, const expr *e, const decl *d, val *vals, const int count)
{
    sharing *const s = c->s;
    const int fn = table_get(&s->code_of, d);
    code *const f = s->codes.items[fn];
    if (f->walked != s->round && !f->walking && s->depth < 100) walk_code(s, fn); // (Else what's known of it so far: it is asked again)
    for (int i = 0; i < count; i++) {
        val *const v = &vals[i];
        const int own = f->at.items[i];
        if (v->at >= 0) join(s, own, v->at);
        if (f->late[i]) {
            twice(s, v->object, because(c, F_LATE, e->at));
            late_there(c, v);
        }
        if (!f->keeps[i]) continue;
        stored(c, v, own, e->at);
        v->by |= BY_WORLD;
    }
    for (int i = 0; i < f->effects.count; i++) {
        const effect one = f->effects.items[i];
        const val *const v = one.param < 0 ? NULL : &vals[one.param];
        if (v && v->at >= 0) {
            edited(c, v, one.place, e->at);
            if (v->of && first(s, one.place) == first(s, v->at)) { // It gives the variable another object, or what is like it
                if (v->is & (NAME | COPY)) twice(s, v->at, because(c, F_COPY, e->at)); // ...which is a name: `ref x`
                given_own(c, v);
            }
        }
        written(c, one.place, v && v->at >= 0 ? v->by : BY_WORLD);
    }
    if (f->anything) {
        set_flag(c, &c->code->anything);
        all_late(c, LATE);
    }
    return f->returns ? (val){.at = f->result, .object = -1, .is = OWN} : none;
}

// The call runs this code's lines, as often as it likes; of a function not only them
static void often(ctx *c, const stmt *block, const bool others)
{
    const int mark = c->declared.count;
    state head = state_copy(c, c->now);
    do {
        state after = nowhere(c);
        const way_out back = {&after, mark};
        vec_push(c->returns, back);
        c->now = state_copy(c, head);
        walk(c, block);
        if (!c->now.over) jump(c, &back);
        c->returns.count--;
        c->declared.count = mark;
        c->now = after;
        if (others && !c->now.over) all_late(c, LATE);
    } while (state_join(c, &head, c->now));
    c->now = head;
}

static val call_routine(ctx *c, const expr *e, const decl *d)
{
    d = runs(d);
    sharing *const s = c->s;
    if (d && d->body && !d->is_extern && !d->builtin && !quiet(s, d)) add_code(s, d, d->body, false);
    if (!d || !code_named(s, d)) {
        const bool known = d; // The engine's, C's, or Purr's own on lists of its own, which are values
        if (e->object && !names_no_value(e->object)) {
            val o = value(c, e->object);
            use(c, &o, e->at);
            if (!known) unknown(c, &o, e->at);
            else if (d->is_mut_method) changed_all(c, &o, e->at);
        }
        if (known) {
            engine_args(c, e, d);
            for (int i = 0; quiet(s, d) && writes_world(d) && i < s->packages.count; i++) all_written(c, s->packages.items[i], BY_WORLD);
            return own_value(c, e, e->type);
        }
        for (int i = 0; i < e->args.count; i++) {
            val v = value(c, e->args.items[i]);
            unknown(c, &v, e->args.items[i]->at);
        }
        set_flag(c, &c->code->anything);
        all_late(c, LATE);
        return nothing;
    }
    const int count = d->params.count + 1;
    val *vals = arena_alloc((size_t)count * sizeof *vals);
    unsigned *was = arena_alloc((size_t)count * sizeof *was);
    pending *held = arena_alloc((size_t)count * sizeof *held);
    const expr *const two[2] = {e->lhs, e->rhs};
    const bool operator = e->kind == E_BINARY || e->kind == E_UNARY;
    int holding = 0;
    for (int i = 0; i < count; i++) vals[i] = nothing;
    if (d->owner && !d->is_operator) {
        val *const self = &vals[d->params.count];
        *self = e->object && !names_no_value(e->object) ? value(c, e->object) : own_self(c, e->at);
        was[d->params.count] = self->is;
        if (!d->is_mut_method && (self->is & NAME || self->of)) self->is |= READ;
        hold(c, &held[holding++], self);
    }
    for (int i = 0; i < d->params.count; i++) {
        const param *p = &d->params.items[i];
        const expr *a = operator ? (i < 2 ? two[i] : NULL) : i < e->args.count ? e->args.items[i] : p->default_value;
        const bool mut = p->mode == PARAM_MUT || p->is_out;
        if (!a || made_by(a)) continue; // (Made below)
        vals[i] = mut ? value_of(c, a, true) : value(c, a);
        was[i] = vals[i].is;
        if (!mut && (vals[i].is & NAME || vals[i].of)) vals[i].is |= READ; // Handed as it is now, while the rest are worked out
        hold(c, &held[holding++], &vals[i]);
    }
    for (int i = 0; i < count; i++) {
        use(c, &vals[i], e->at);
        if (!(was[i] & READ)) vals[i].is &= ~(unsigned)READ;
    }
    for (int i = 0; i < d->params.count && !operator && i < e->args.count; i++) {
        const stmt *made = made_by(e->args.items[i]);
        const int to = made ? slot_of_local(c, made) : -1;
        if (to < 0) continue;
        bound_out(c, e->args.items[i], own_value(c, e->args.items[i], made->type));
        vals[i] = slot_value(c, to, e->at);
    }
    const val given = call_known(c, e, d, vals, count);
    while (holding--) let_go(c); // (`Two(x, x)`: the first of them has it)
    if (e->block) {
        all_late(c, LATE);
        often(c, e->block, true);
    }
    return given;
}

static bool one_of(const str name, const char *const *names)
{
    for (; *names; names++) if (str_eq_c(name, *names)) return true;
    return false;
}

static val call_list(ctx *c, const expr *e)
{
    static const char *const reads[] = {"Contains", "IndexOf", "Has", NULL}, *const tests[] = {"Contains", "IndexOf", "Remove", NULL};
    sharing *const s = c->s;
    const bool map = e->call == CALL_MAP, read = one_of(e->name, reads);
    const bool grow = !map && (str_eq_c(e->name, "Add") || str_eq_c(e->name, "Insert"));
    val o = value(c, e->object);
    pending p, q;
    hold(c, &p, &o);
    val last = nothing;
    hold(c, &q, &last);
    for (int i = 0; !e->compare[0] && i < e->args.count; i++) { // (Sort's are the names its block has for two elements)
        const expr *a = e->args.items[i];
        if (made_by(a)) continue;
        last = value(c, a);
        if (last.at >= 0 && (one_of(e->name, tests) || !(grow && i == e->args.count - 1))) unknown(c, &last, a->at); // (Which one it is matters)
    }
    let_go(c);
    let_go(c);
    use(c, &o, e->at);
    const int inside = o.at < 0 ? -1 : place_inside(s, o.at);
    if (map && (str_eq_c(e->name, "Get") || str_eq_c(e->name, "TryGet"))) {
        const val v = inside_value(c, &o);
        if (str_eq_c(e->name, "Get")) return v;
        if (e->args.count > 1) bound_out(c, e->args.items[1], v);
        return nothing;
    }
    if (str_eq_c(e->name, "Copy")) return copied(c, e, o);
    if (read) return nothing;
    if (grow) stored(c, &last, inside, e->at);
    for (int i = 0; i < 2; i++) { // Sort's two elements, which its block compares
        const int to = e->compare[i] ? slot_of_local(c, e->compare[i]) : -1;
        if (to >= 0) bound(c, to, inside_value(c, &o), e->compare[i], e->compare[i]->at);
    }
    if (e->block) often(c, e->block, false);
    edited(c, &o, inside, e->at);
    written(c, inside, o.by);
    return nothing;
}

static val call_world(ctx *c, const expr *e)
{
    sharing *const s = c->s;
    const type of = e->type_decl ? (type){e->type_decl->kind == DECL_SINGLETON ? TY_SINGLETON : TY_COMPONENT, e->type_decl} : e->type;
    const bool sets = str_eq_c(e->name, "Set"), edits = str_eq_c(e->name, "Edit");
    for (int i = 0; i < e->args.count; i++) {
        const expr *a = e->args.items[i];
        if (made_by(a) || a->is_out || (edits && i == 1)) continue;
        val v = value(c, a);
        if (!sets || i != 1 || !whole_kind(of)) continue;
        stored(c, &v, place_whole(s, of), a->at);
        for (int k = 0; k < of.decl->fields.count; k++) written(c, place_field(s, of.decl, &of.decl->fields.items[k], false), BY_WORLD);
    }
    val there = whole_kind(of) ? whole_value(c, of, BY_WORLD) : nothing;
    there.is = COPY;
    if (edits && e->block) walk(c, e->block);
    for (int i = 0; i < e->args.count; i++) if (made_by(e->args.items[i])) bound_out(c, e->args.items[i], there);
    return whole_kind(unwrapped(e->type)) ? there : nothing;
}

static val run(ctx *c, const expr *e)
{
    sharing *const s = c->s;
    if (e->kind == E_MEMBER) return call_routine(c, e, e->property->get);
    if (e->kind == E_UNARY || e->kind == E_BINARY) return call_routine(c, e, e->method);
    value(c, e->priority_arg);
    switch (e->call) {
    case CALL_FUNCTION:
    case CALL_METHOD:
        return call_routine(c, e, e->method);
    case CALL_LIST:
    case CALL_MAP:
    case CALL_GRID:
        return call_list(c, e);
    case CALL_WORLD:
        return call_world(c, e);
    case CALL_SPAWN: case CALL_LOAD: case CALL_ADD: case CALL_SEND:
        // Each component made for it, or the event: what's in it was stored as it was made
        if (e->object && !names_no_value(e->object)) value(c, e->object);
        for (int i = 0; i < e->args.count; i++) {
            const expr *a = e->args.items[i];
            val v = value(c, a);
            if (v.at >= 0 && whole_kind(unwrapped(a->type))) stored(c, &v, place_whole(s, unwrapped(a->type)), a->at);
            else unknown(c, &v, a->at);
        }
        return nothing;
    // What only reads its arguments, on the spot, and gives what's nobody else's
    case CALL_CONSTRUCT: case CALL_ENUM_COUNT: case CALL_ENUM_VALUES: case CALL_TEXT: case CALL_JSON: case CALL_GRID_BYTES:
    case CALL_NEW_GRID: case CALL_NEW_MESH: case CALL_MESH_DECODE: case CALL_BUILTIN: case CALL_RANDOM: case CALL_ROLL: case CALL_SKINNED:
    case CALL_TRANSFORM: case CALL_EXISTS: case CALL_IS_PREPARED: case CALL_SCENE_OF: case CALL_PLAYER_CAMERA: case CALL_EXPECTED:
    case CALL_REMOVE: case CALL_DESTROY: case CALL_PARENT: case CALL_UNLOAD: case CALL_FINISH: case CALL_JOIN_AGAIN: case CALL_KEEP:
    case CALL_MOVE_SCENE: case CALL_SESSION: case CALL_CLIPBOARD: case CALL_QUIT: case CALL_SNAP: case CALL_WAIT: case CALL_TASK:
    case CALL_TASKS: case CALL_VISIBILITY:
        if (e->object && !names_no_value(e->object)) value(c, e->object);
        engine_args(c, e, NULL);
        return own_value(c, e, e->type);
    default: { // An Action, a call through a function value, and what isn't known
        if (e->object && !names_no_value(e->object)) {
            val o = value(c, e->object);
            unknown(c, &o, e->at);
        }
        for (int i = 0; i < e->args.count; i++) {
            val v = value(c, e->args.items[i]);
            unknown(c, &v, e->args.items[i]->at);
        }
        set_flag(c, &c->code->anything);
        all_late(c, LATE);
        return nothing;
    }
    }
}

// ---------------------------------------------------------------------------
// Statements

static void loop(ctx *c, const stmt *s, val *over, const int element)
{
    const int mark = c->declared.count;
    state left = nowhere(c), head = state_copy(c, c->now);
    for (;;) {
        c->now = state_copy(c, head);
        if (s->cond && s->kind != S_FOREACH) value(c, s->cond);
        if (over) use(c, over, s->at); // Its next element: of what it goes over still
        state_join(c, &left, c->now);
        if (element >= 0) {
            vec_push(c->declared, element);
            bound(c, element, inside_value(c, over), s, s->at);
        }
        state again = nowhere(c);
        const way_out out = {&left, mark}, next = {&again, mark};
        vec_push(c->breaks, out);
        vec_push(c->continues, next);
        walk(c, s->then_stmt);
        if (!c->now.over) jump(c, &next);
        c->breaks.count--;
        c->continues.count--;
        c->declared.count = mark;
        c->now = again;
        if (!c->now.over && s->step) walk(c, s->step);
        if (over) use(c, over, s->at);
        if (!state_join(c, &head, c->now)) break;
    }
    c->now = left;
}

// `t = ...;`, `t += ...;` and the like
static void assign(ctx *c, const stmt *s)
{
    sharing *const all = c->s;
    if (s->property_set) {
        value(c, s->property_set);
        return;
    }
    const expr *t = s->target;
    while (t->kind == E_DEFAULTED || t->kind == E_TRY) t = t->lhs;
    if (s->operator_decl) { // `money += tip`
        val v = value(c, t);
        unknown(c, &v, s->at);
        v = value(c, s->value);
        unknown(c, &v, s->at);
        return;
    }
    if (t->kind == E_NAME && t->bind == BIND_LOCAL && !t->local->query) {
        const val v = value(c, s->value);
        const int to = slot_of_local(c, t->local);
        if (to >= 0 && s->op == T_ASSIGN) bound(c, to, v, s, s->at);
        return;
    }
    if (t->kind == E_NAME && t->bind == BIND_PARAM && !t->param->edit) {
        val v = value(c, s->value);
        for (int i = 0; i < c->code->params; i++) {
            if (&c->code->d->params.items[i] != t->param || c->code->at.items[i] < 0) continue;
            slot *const x = &c->now.slots[i];
            const int own = c->code->at.items[i];
            const type of = unwrapped(t->param->type);
            if (whole_kind(of)) {
                stored(c, &v, own, s->at);
                for (int k = 0; k < of.decl->fields.count; k++) written(c, place_field(all, of.decl, &of.decl->fields.items[k], false), x->by);
            } else if (t->param->mode == PARAM_MUT || t->param->is_out) { // What the caller has there is another
                x->is &= ~(unsigned)PUT;
                val was = slot_value(c, i, s->at);
                use(c, &was, s->at);
                stored(c, &v, own, s->at);
                written(c, own, x->by);
                x->is &= ~(unsigned)(PUT | LATE);
            } else {
                bound(c, i, v, s, s->at);
            }
        }
        return;
    }
    // A field, or in a list: what it's in is worked out first
    const bool field = t->kind == E_NAME, index = t->kind == E_INDEX;
    val o = field ? own_self(c, t->at) : value(c, t->object);
    pending p, q;
    hold(c, &p, &o);
    if (index) value(c, t->lhs);
    val v = value(c, s->value);
    hold(c, &q, &v);
    let_go(c);
    let_go(c);
    use(c, &o, s->at);
    const type of = field ? own_type(c) : unwrapped(t->object->type);
    val to = nothing;
    if (index) to = holder(of) ? inside_value(c, &o) : nothing;
    else if (t->field && of.decl) to = field_value(c, &o, t->local_field && of.decl->local_part ? (type){of.kind, of.decl->local_part} : of, t->field, true);
    if (to.at < 0) {
        unknown(c, &v, s->at);
        return;
    }
    if (s->op == T_ASSIGN) stored(c, &v, to.at, s->at);
    edited(c, &o, to.at, s->at);
    written(c, to.at, to.by);
}

static void gives_back(ctx *c, const stmt *s)
{
    val v = value(c, s->value);
    code *const f = c->code;
    if (c->returns.count || v.at < 0 || f->result < 0) return;
    stored(c, &v, f->result, s->at);
    set_flag(c, &f->returns);
}

static void walk(ctx *c, const stmt *s)
{
    if (!s || c->now.over) return;
    const int mark = c->declared.count;
    switch (s->kind) {
    case S_BLOCK:
        for (int i = 0; i < s->stmts.count; i++) walk(c, s->stmts.items[i]);
        if (s->given_several) return; // The statements are the block's around it
        if (!c->now.over) leave(c, mark);
        c->declared.count = mark;
        return;
    case S_EXPR:
        value(c, s->value);
        return;
    case S_VAR: {
        const val v = s->value ? value(c, s->value) : own_value(c, s, s->type);
        const int to = slot_of_local(c, s);
        if (to < 0) return;
        vec_push(c->declared, to);
        bound(c, to, v, s, s->at);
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
        state after = nowhere(c);
        bool all = false;
        for (int i = 0; i < s->cases.count; i++) {
            const switch_case *part = &s->cases.items[i];
            const way_out out = {&after, mark};
            c->now = state_copy(c, before);
            for (int k = 0; k < part->labels.count; k++) all |= !part->labels.items[k];
            vec_push(c->breaks, out);
            for (int k = 0; k < part->body.count; k++) walk(c, part->body.items[k]);
            c->breaks.count--;
            if (!c->now.over) jump(c, &out);
            c->declared.count = mark;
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
        if (!c->now.over) leave(c, mark);
        c->declared.count = mark;
        return;
    case S_FOREACH:
    case S_PARALLEL: {
        val over = s->query ? nothing : value(c, s->value);
        value(c, s->by);
        value(c, s->offset);
        pending p;
        hold(c, &p, &over);
        loop(c, s, &over, s->query || over.at < 0 ? -1 : slot_of_local(c, s));
        if (!c->now.over && over.is & OWN && !over.of) gone(c, -1, over.at);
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
    case S_RETURN:
        if (s->value) gives_back(c, s);
        if (c->returns.count) jump(c, &c->returns.items[c->returns.count - 1]);
        c->now.over = true;
        return;
    case S_FAIL:
        value(c, s->value);
        c->now.over = true;
        return;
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
    if (e->method) vec_push(h->calls, runs(e->method));
    if (e->property && e->property->get) vec_push(h->calls, runs(e->property->get));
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
    code *f = NEW(code);
    f->d = d;
    f->body = body;
    f->params = part ? 0 : d->params.count; // (Of an input's Sample and the like: its devices)
    f->slots = f->params + 1;
    const int id = s->codes.count;
    vec_push(s->codes, f);
    if (!part) table_put(&s->code_of, d, id);
    f->keeps = arena_alloc((size_t)(f->params + 1) * sizeof *f->keeps);
    f->late = arena_alloc((size_t)(f->params + 1) * sizeof *f->late);
    f->changes = arena_alloc((size_t)(f->params + 1) * sizeof *f->changes);
    for (int i = 0; i <= f->params; i++) {
        const param *p = i < f->params ? &d->params.items[i] : NULL;
        const type t = p ? p->type : part || !d->owner || d->is_operator ? (type){TY_ERROR, NULL}
            : (type){d->owner->kind == DECL_STRUCT ? TY_STRUCT : d->owner->kind == DECL_SINGLETON ? TY_SINGLETON : TY_COMPONENT, d->owner};
        // (A number handed by `mut` is one in some object)
        const bool plain = p && (p->mode == PARAM_MUT || p->is_out) && (type_dim(t) > 0 || t.kind == TY_BOOL || t.kind == TY_LONG
            || t.kind == TY_ENUM || t.kind == TY_ENTITY || t.kind == TY_QUATERNION || t.kind == TY_STRUCT || t.kind == TY_PLAYER || t.kind == TY_COLOR);
        const int at = whole_kind(t) ? place_whole(s, t) : holds(s, t) || plain ? place_new(s, P_PARAM, t) : -1;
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
    f->follows = arena_alloc((size_t)(f->slots + 1) * sizeof *f->follows);
    f->two = arena_alloc((size_t)(f->slots + 1) * sizeof *f->two);
}

static void walk_code(sharing *s, const int id)
{
    code *const f = s->codes.items[id];
    f->walked = s->round;
    f->walking = true;
    s->depth++;
    ctx c = {.s = s, .code = f, .id = id};
    c.now.slots = arena_alloc((size_t)(f->slots + 1) * sizeof(slot));
    const bool called = f->d->kind == DECL_FUNCTION || f->d->kind == DECL_METHOD;
    for (int i = 0; i <= f->params; i++) {
        const param *p = i < f->params ? &f->d->params.items[i] : NULL;
        if (f->at.items[i] < 0) continue;
        const bool whole = s->places.items[f->at.items[i]]->kind == P_WHOLE, read = p ? p->mode == PARAM_READ && !p->is_out : !f->d->is_mut_method;
        slot *const x = &c.now.slots[i];
        x->by = p ? param_bit(i) : BY_THIS;
        x->line = BY_ITSELF;
        if (whole) x->is = read && called ? COPY : NAME;
        else x->is = f->d->is_async ? OWN : read ? HANDED | READ : HANDED;
        if (f->d->is_async && !whole) set_flag(&c, &f->keeps[i]); // Its task has it
    }
    walk(&c, f->body);
    f->walking = false;
    s->depth--;
}

// What a field starts as, for every one made, and what the prefabs give it
static void walk_values(sharing *s, const decl *d)
{
    static decl none;
    bool flags[3] = {false};
    code f = {.d = &none, .slots = 1, .result = -1, .keeps = &flags[0], .late = &flags[1], .changes = &flags[2]};
    vec_push(f.at, -1);
    ctx c = {.s = s, .code = &f, .id = -2};
    c.now.slots = arena_alloc(2 * sizeof(slot));
    for (int i = 0; with_fields(d) && i < d->fields.count; i++) {
        const field *x = &d->fields.items[i];
        if (!x->default_value || !holds(s, x->type)) continue;
        val v = value(&c, x->default_value);
        stored(&c, &v, place_field(s, d, x, true), x->at);
    }
    for (int i = 0; d->prefab_checked && i < d->prefab_checked->entities.count; i++) value(&c, d->prefab_checked->entities.items[i].spawn);
}

// Which locals have to be the names they are: with one, what it was read through, as a name through a copy is of the copy.
// Where one is used there's one line that said what it is, then, and that says one place
static void settle_names(sharing *s, const code *f)
{
    for (bool more = f->ties.count > 0; more;) {
        more = false;
        for (int i = 0; i < f->ties.count; i++) {
            const tie one = f->ties.items[i];
            if (f->follows[one.slot] && !f->follows[one.with]) f->follows[one.with] = more = true;
        }
    }
    for (int i = 0; i < f->bindings.count; i++) {
        const binding *b = &f->bindings.items[i];
        if (b->is & ONE_OF && f->follows[b->slot]) twice(s, f->at.items[b->slot], (reason){F_ONE_OF, b->at, f->d});
    }
    for (int i = 0; i < f->slots; i++) {
        if (f->follows[i] && f->two[i].line) twice(s, f->at.items[i], (reason){F_ONE_OF, f->two[i], f->d});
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
    if (holder(t) && holds(s, inside_type(t)) && strlen(path) < 32) {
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
    for (int depth = 0; depth < 32 && id >= 0; depth++) {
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
    return found_get(found, key_of('w', code, local->at, local->name));
}

bool sharing_only_reads(const sharing_found *found, const decl *code, const int index)
{
    return found_get(found, key_deep(key_of('e', code, code->at, code->name), index));
}

sharing_is sharing_binds(const sharing_found *found, const decl *code, const stmt *local, const loc at)
{
    return (sharing_is)found_get(found, key_of_binding(code, local->at, local->name, at));
}

static sharing_is binds(const unsigned is)
{
    return is & (COPY | ONE_OF) ? SHARING_COPY : is & NAME ? SHARING_NAME : is & OWN ? SHARING_OWN : SHARING_PLAIN;
}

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
            if (!c->changes[k]) found_put(f, key_deep(key_of('e', c->d, c->d->at, c->d->name), k), 1);
        }
        for (int k = 0; k < c->bindings.count; k++) {
            const binding *b = &c->bindings.items[k];
            if (b->slot <= c->params) continue; // (A parameter given another value is the function's own from there on)
            const stmt *l = s->places.items[c->at.items[b->slot]]->of_ast;
            found_put(f, key_of_binding(c->d, l->at, l->name, b->at), binds(b->is));
            if (c->follows[b->slot] && binds(b->is) != SHARING_OWN) found_put(f, key_of('w', c->d, l->at, l->name), 1);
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
    sb_printf(&out, "{\"rounds\":%d,\"functions\":%d,\"places\":[", s->round, s->codes.count);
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
    sb_put(&out, "],\"lines\":[");
    any = false;
    for (int i = 0; i < s->codes.count; i++) { // What each line makes of a local
        static const char *const names[] = {"plain", "own", "name", "copy"};
        const code *f = s->codes.items[i];
        for (int k = 0; k < f->bindings.count; k++) {
            const binding *b = &f->bindings.items[k];
            if (b->slot <= f->params) continue;
            sb_printf(&out, "%s\n{\"does\":\"%s\",\"name\":", any ? "," : "", names[binds(b->is)]);
            put_text(&out, ((const stmt *)s->places.items[f->at.items[b->slot]]->of_ast)->name);
            sb_put(&out, ",\"code\":");
            put_text(&out, f->d->name);
            sb_printf(&out, ",\"line\":%d,\"col\":%d,\"follows\":%s}", b->at.line, b->at.col, f->follows[b->slot] ? "true" : "false");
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
        for (int i = 0; i < s->codes.count; i++) if (s->codes.items[i]->walked != s->round) walk_code(s, i);
        for (int i = 0; i < s->codes.count; i++) settle_names(s, s->codes.items[i]);
    } while (s->changed);
    prog->found = what_it_found(s, prog);
    diag_phase("proving objects unshared");
    if (prog->sharing->out) write_out(s, prog);
    for (int i = 0; i < s->files; i++) lines_map_free(s->maps[i]);
}
