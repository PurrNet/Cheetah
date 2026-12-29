#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sharing.h"

#include "find.h"
#include "purity.h"
#include "types.h"

// Which places keep objects nobody else keeps: see sharing.h, which says every form the proof takes.
//
// A place is a number (`places`). What an expression gives is a `val`: the places it names, and everything whose change
// ends the name. Each function is walked in the order it runs, with a val for every local that can hold an object, both
// ways through an `if` and a loop's rounds until nothing changes. What it does to what it's handed is kept beside it
// (`code`) and used at its calls, with the arguments' places for its parameters'. All functions are gone through again
// until nothing new is found, which only ever adds: places kept twice, and what functions do.

// ---------------------------------------------------------------------------
// Sets of places, never changed once made

typedef struct set {
    const int *items; // In order
    int count;
} set;

static bool set_has(const set s, const int id)
{
    for (int i = 0; i < s.count && s.items[i] <= id; i++) if (s.items[i] == id) return true;
    return false;
}

static set set_with(const set s, const int id)
{
    if (id < 0 || set_has(s, id)) return s;
    int *items = arena_alloc((size_t)(s.count + 1) * sizeof *items);
    int n = 0;
    while (n < s.count && s.items[n] < id) items[n] = s.items[n], n++;
    items[n] = id;
    for (int i = n; i < s.count; i++) items[i + 1] = s.items[i];
    return (set){items, s.count + 1};
}

static bool set_holds(const set a, const set b)
{
    int at = 0;
    for (int i = 0; i < b.count; i++) {
        while (at < a.count && a.items[at] < b.items[i]) at++;
        if (at == a.count || a.items[at] != b.items[i]) return false;
    }
    return true;
}

static set set_both(const set a, const set b)
{
    if (!b.count || a.items == b.items || set_holds(a, b)) return a;
    if (!a.count || set_holds(b, a)) return b;
    set out = a;
    for (int i = 0; i < b.count; i++) out = set_with(out, b.items[i]);
    return out;
}

static bool set_same(const set a, const set b)
{
    return a.count == b.count && (a.items == b.items || memcmp(a.items, b.items, (size_t)a.count * sizeof *a.items) == 0);
}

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
    F_NONE,
    F_PLACE,    // a.x = b.x;
    F_PLACED,   // ...into a list or an object that is only this code's own: found.Add(bag[i]);
    F_SHIFTED,  // list[i] = list[j];
    F_BACK,     // var s = bag[i]; ... bag[i] = s;
    F_SENT,     // An event's or a command's: Send(Hit { bag = c.bag });
    F_TASK,     // Handed to a task that goes on
    F_FIXED,    // A constant's or a data row's
    F_PUT_KEPT, // a = x; b = x;
    F_PUT_USED, // a = x; x.Add(1);
    F_CHANGED,  // var s = bag[0]; bag.RemoveAt(0); s.n++;
    F_WAITED,   // var s = bag[0]; await ...; s.n++;
    F_COPIED,   // var c = world.Get<Bag>(e); (changed elsewhere) c.items.count
    F_THROUGH,  // var row = rows[0]; row.items.Add(1); of a plain value `row`
    F_CHOICE,   // (a or b).Add(1);
    F_GIVEN,    // var s = Find(bag); s.n++;
    F_CALL,     // F(c.items) given c, which F reaches as c.items too
    F_SHALLOW,  // b = a.Copy(); of a list of objects
    F_UNKNOWN,  // Not a form this file knows
    F_COUNT,
} form;

static const char *const form_names[F_COUNT] = {
    "none", "place", "placed", "shifted", "back", "sent", "task", "fixed", "put-kept", "put-used", "changed", "waited", "copied",
    "through", "choice", "given", "call", "shallow", "unknown",
};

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
    P_WHOLE,  // A component, a singleton or an event as such, which is no object here: its fields are what's kept
    P_LOCAL,  // A local
    P_PARAM,  // A parameter's, until a call says whose: `index`, the last for a method's own value
    P_RESULT, // What a function gives
    P_MADE,   // What an expression makes
    P_TASK,   // What a task has kept of what it was handed
    P_FIXED,  // A constant's
} place_kind;

typedef struct touch {
    int code;
    bool looped; // In a loop of its code
} touch;

typedef struct place {
    place_kind kind;
    type type;
    const decl *owner; // P_FIELD: whose; P_WHOLE
    int field;
    int code;          // P_LOCAL, P_PARAM, P_RESULT, P_TASK: whose
    int index;         // P_LOCAL, P_PARAM: which
    const void *of_ast;
    int of;            // P_INSIDE
    int inside;        // The place of what it holds, once asked for, or -1
    int root, depth;   // The first that isn't P_INSIDE, and how many are
    int same;          // Another that keeps its objects the same way (lists moved from one to the other), or itself
    VEC(int) those;    // ...of the one that stands for them, all of them
    bool twice;        // Kept twice
    bool has_own;      // P_LOCAL: something is ever its own, and not a name for what's elsewhere
    bool settled;      // An object, or holds one
    bool of_game, of_param, of_code; // Of any of `those`: its root is the game's own, a parameter, or a local and the like
    VEC(reason) reasons;
    VEC(touch) touches;
} place;

// ---------------------------------------------------------------------------
// What an expression gives

// Whose what's named is, a bit each: a parameter's (the last ones share a bit), a method's own value's, something this
// code found itself, or an object of its own
#define BY_PARAMS 61
#define BY_THIS (1ull << 61)
#define BY_WORLD (1ull << 62)
#define BY_OWN (1ull << 63)

typedef struct val {
    bool object;    // It is an object or holds one. Otherwise `to` is what it was read from
    bool own;       // It is one nobody else has (as well as what it names, where ways through the code differ)
    bool several;   // One of those it names
    bool copy;      // A copy of a value that holds them, which reads them as they were
    bool given;     // A call gave it
    bool entry;     // A map's entry: `to` names the map
    bool gone;      // What it names may have changed: the first use says so
    bool all_stale; // A copy the code has waited since
    form why;
    int made;       // Its own: the place that says what's in it, or -1
    set to;         // The places it names
    set by;         // Every place on the way: another object there ends it
    set put;        // A local's own object: where it has been put since
    set stale;      // A copy: what has changed since it was made
    uint64_t whose;
    uint64_t kept;  // Parameters a task has kept
} val;

static const val nothing = {.made = -1};

typedef struct state {
    bool over;  // Nothing comes here
    val *slots; // The parameters, a method's own value, then the locals
} state;

// What a function does, for its calls
typedef struct effect {
    int route; // The bit of `whose`
    int place;
    int does;
} effect;
enum { READS = 1, EDITS = 2, REPLACES = 4 };

typedef struct called_from {
    int code;
    bool looped;
} called_from;

typedef struct code {
    const decl *d;
    const stmt *body;
    const char *part; // An input's Sample and the like
    int params;       // How many, a method's own value not counted
    int slots;        // ...and with it and the locals
    int *own;         // The place of each parameter, and of the method's own value, or -1
    int result;
    int *task;        // The place each is kept in once it's a task's, or -1
    set *puts;        // Where it puts what it's handed
    val gives;
    bool returns;
    VEC(effect) effects;
    table effect_of;
    bool waits;
    bool anything;    // It runs code nobody here knows
    int walked;       // The round it was last walked in
    bool walking;
    VEC(called_from) calls;
    int heat;
} code;

typedef struct pending {
    val *v;
    struct pending *next;
} pending;

typedef struct sharing {
    program *prog;
    VEC(place *) places;
    VEC(code *) codes;
    table code_of, fields, wholes, slots, made, fixed, holds, entries, plain;
    bool changed;
    int round;
    bool last; // Everything is known: this round only notes who touches what
} sharing;

typedef struct ctx {
    sharing *s;
    code *code;
    int id;
    state now;
    pending *waiting; // Values worked out, and not used yet
    VEC(state *) breaks, continues;
    int looped;
    int comparing;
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
    if (holder(t)) return true;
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

static bool whole_kind(const type t)
{
    return t.decl && (t.kind == TY_COMPONENT || t.kind == TY_SINGLETON || t.kind == TY_EVENT || t.kind == TY_INPUT);
}

static type inside_type(const type of)
{
    const type t = unwrapped(of);
    if (!holder(t) || !t.decl) return (type){TY_ERROR, NULL};
    return t.decl->fields.items[t.kind == TY_MAP ? 1 : 0].type;
}

// ---------------------------------------------------------------------------
// Making and joining places

static int place_new(sharing *s, const place_kind kind, const type t)
{
    place *p = NEW(place);
    p->kind = kind;
    p->type = t;
    p->of = p->inside = p->field = p->code = -1;
    p->same = p->root = s->places.count;
    p->settled = holds(s, t);
    p->of_game = kind == P_FIELD || kind == P_WHOLE || kind == P_FIXED;
    p->of_param = kind == P_PARAM;
    p->of_code = !p->of_game && !p->of_param;
    vec_push(p->those, s->places.count);
    vec_push(s->places, p);
    return s->places.count - 1;
}

static int first(const sharing *s, int id)
{
    while (s->places.items[id]->same != id) id = s->places.items[id]->same;
    return id;
}

static place *place_at(const sharing *s, const int id) { return s->places.items[first(s, id)]; }

static int place_field(sharing *s, const decl *owner, const field *f)
{
    const field *const items = owner->fields.items;
    int index = f >= items && f < items + owner->fields.count ? (int)(f - items) : -1;
    for (int i = 0; index < 0 && i < owner->fields.count; i++) if (str_eq(items[i].name, f->name)) index = i;
    if (index < 0) return -1;
    int id = table_get(&s->fields, &items[index]);
    if (id >= 0) return id;
    id = place_new(s, P_FIELD, items[index].type);
    s->places.items[id]->owner = owner;
    s->places.items[id]->field = index;
    table_put(&s->fields, &items[index], id);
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
    place *const in = s->places.items[id];
    in->of = of;
    in->root = s->places.items[of]->root;
    in->depth = s->places.items[of]->depth + 1;
    in->code = s->places.items[of]->code;
    const place_kind root = s->places.items[in->root]->kind;
    in->of_game = root == P_FIELD || root == P_WHOLE || root == P_FIXED;
    in->of_param = root == P_PARAM;
    in->of_code = !in->of_game && !in->of_param;
    p->inside = id;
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
    if (p->reasons.count < 64) vec_push(p->reasons, why);
}

// The objects a place keeps are kept elsewhere too: its own, or, of a plain value, those in it
static void twice(sharing *s, const int id, const reason why, const int depth)
{
    if (id < 0 || depth > 16) return;
    place *const p = place_at(s, id);
    if (is_object(s, p->type)) {
        add_reason(s, p, why);
        return;
    }
    const type t = unwrapped(p->type);
    if (!p->settled || !t.decl) return;
    p->twice = true; // (Of itself nothing, but what is made of it asks)
    for (int i = 0; i < t.decl->fields.count; i++) {
        const field *f = &t.decl->fields.items[i];
        if (whole_kind(f->type)) twice(s, place_whole(s, f->type), why, depth + 1);
        else if (holds(s, f->type)) twice(s, place_field(s, t.decl, f), why, depth + 1);
    }
}

static void all_twice(sharing *s, const set of, const reason why)
{
    for (int i = 0; i < of.count; i++) twice(s, of.items[i], why, 0);
}

// Two places whose objects are kept the same way from here on, as a list went from one to the other
static void keep_alike(sharing *s, const int a, const int b)
{
    if (a < 0 || b < 0) return;
    const int into = first(s, a), from = first(s, b);
    if (into == from) return;
    place *const p = s->places.items[into], *const q = s->places.items[from];
    q->same = into;
    s->changed = true;
    for (int i = 0; i < q->those.count; i++) vec_push(p->those, q->those.items[i]);
    p->twice |= q->twice;
    p->of_game |= q->of_game;
    p->of_param |= q->of_param;
    p->of_code |= q->of_code;
    for (int i = 0; i < q->reasons.count; i++) add_reason(s, p, q->reasons.items[i]);
    for (int i = 0; i < q->touches.count; i++) vec_push(p->touches, q->touches.items[i]);
    if (p->inside < 0) p->inside = q->inside;
    else if (q->inside >= 0) keep_alike(s, p->inside, q->inside);
}

// What the lists in two places hold is kept the same way: the list itself went from one to the other
static void insides_alike(sharing *s, const int a, const int b)
{
    if (a < 0 || b < 0 || first(s, a) == first(s, b)) return;
    if (!holder(unwrapped(place_at(s, a)->type)) || !holds(s, inside_type(place_at(s, a)->type))) return;
    if (!holder(unwrapped(place_at(s, b)->type))) return;
    keep_alike(s, place_inside(s, a), place_inside(s, b));
}

// A name for one of several lists reads all of them the same way
static void names_alike(sharing *s, const set of)
{
    for (int i = 1; i < of.count; i++) insides_alike(s, of.items[0], of.items[i]);
}

// ---------------------------------------------------------------------------
// The code's state

static state state_copy(const ctx *c, const state of)
{
    state out = {.over = of.over, .slots = arena_alloc((size_t)(c->code->slots + 1) * sizeof(val))};
    memcpy(out.slots, of.slots, (size_t)c->code->slots * sizeof(val));
    return out;
}

static val val_join(const val a, const val b)
{
    if (!a.object && !a.to.count && !a.own) return b;
    if (!b.object && !b.to.count && !b.own) return a;
    val out = a;
    out.object |= b.object;
    out.several |= b.several || !set_same(a.to, b.to) || (a.own != b.own && (a.to.count || b.to.count));
    out.own |= b.own;
    out.copy |= b.copy;
    out.given |= b.given;
    out.entry |= b.entry;
    out.gone |= b.gone;
    out.all_stale |= b.all_stale;
    if (!a.gone && b.gone) out.why = b.why;
    if (out.made < 0) out.made = b.made;
    out.to = set_both(a.to, b.to);
    out.by = set_both(a.by, b.by);
    out.put = set_both(a.put, b.put);
    out.stale = set_both(a.stale, b.stale);
    out.whose |= b.whose;
    out.kept |= b.kept;
    return out;
}

static bool val_same(const val a, const val b)
{
    return a.object == b.object && a.own == b.own && a.several == b.several && a.copy == b.copy && a.given == b.given && a.entry == b.entry
        && a.gone == b.gone && a.all_stale == b.all_stale && a.whose == b.whose && a.kept == b.kept && set_same(a.to, b.to)
        && set_same(a.by, b.by) && set_same(a.put, b.put) && set_same(a.stale, b.stale);
}

// Into `into`; whether that changed it
static bool state_join(const ctx *c, state *into, const state from)
{
    if (from.over) return false;
    if (into->over) {
        *into = state_copy(c, from);
        return true;
    }
    bool changed = false;
    for (int i = 0; i < c->code->slots; i++) {
        const val v = val_join(into->slots[i], from.slots[i]);
        if (val_same(v, into->slots[i])) continue;
        into->slots[i] = v;
        changed = true;
    }
    return changed;
}

static reason because(const ctx *c, const form f, const loc at)
{
    return (reason){f, at, c->code->d};
}

static bool may_meet(const uint64_t a, const uint64_t b)
{
    return (a & b & BY_OWN) || ((a & ~BY_OWN) && (b & ~BY_OWN));
}

static void each_val(ctx *c, void (*of)(ctx *c, val *v, const void *with), const void *with)
{
    for (int i = 0; i < c->code->slots; i++) of(c, &c->now.slots[i], with);
    for (pending *p = c->waiting; p; p = p->next) of(c, p->v, with);
}

typedef struct meeting {
    int place;
    uint64_t whose;
    form why;
} meeting;

static void now_gone(ctx *c, val *v, const void *with)
{
    const meeting *m = with;
    if (!may_meet(v->whose, m->whose)) return;
    if (v->copy) v->stale = set_with(v->stale, m->place);
    for (int i = 0; i < v->by.count && !v->gone; i++) {
        if (first(c->s, v->by.items[i]) != m->place) continue;
        v->gone = true;
        v->why = m->why;
    }
}

static void now_stale(ctx *c, val *v, const void *with)
{
    (void)c;
    const meeting *m = with;
    if (v->copy && may_meet(v->whose, m->whose)) v->stale = set_with(v->stale, m->place);
}

static void note_effect(ctx *c, const uint64_t whose, const int id, const int does)
{
    const place *p = place_at(c->s, id);
    if (p->kind == P_WHOLE) return;
    if (c->s->last) {
        place *const at = place_at(c->s, id);
        const touch t = {c->id, c->looped > 0};
        if (!at->touches.count || memcmp(&at->touches.items[at->touches.count - 1], &t, sizeof t)) vec_push(at->touches, t);
        return;
    }
    if (!p->of_game && !p->of_param) return;
    for (int r = 0; r < 63; r++) {
        if (!(whose >> r & 1)) continue;
        // (The place's address and the route in one key)
        const void *key = (const void *)((((size_t)id + 1) << 10 | (size_t)(r + 1)) << 4);
        const int at = table_get(&c->code->effect_of, key);
        if (at >= 0) {
            if ((c->code->effects.items[at].does & does) == does) continue;
            c->code->effects.items[at].does |= does;
        } else {
            const effect e = {r, id, does};
            table_put(&c->code->effect_of, key, c->code->effects.count);
            vec_push(c->code->effects, e);
        }
        c->s->changed = true;
    }
}

static void place_read(ctx *c, const uint64_t whose, const int id) { note_effect(c, whose, id, READS); }

static void place_edited(ctx *c, const uint64_t whose, const int id)
{
    note_effect(c, whose, id, EDITS);
    each_val(c, now_stale, &(meeting){first(c->s, id), whose, F_COPIED});
}

static void place_replaced(ctx *c, const uint64_t whose, const int id)
{
    note_effect(c, whose, id, REPLACES);
    each_val(c, now_gone, &(meeting){first(c->s, id), whose, F_CHANGED});
}

static void hold(ctx *c, pending *p, val *v)
{
    p->v = v;
    p->next = c->waiting;
    c->waiting = p;
}

static void let_go(ctx *c) { c->waiting = c->waiting->next; }

// ---------------------------------------------------------------------------
// Uses

typedef enum use {
    U_READ, // On the spot
    U_EDIT, // Changed where it is
    U_KEEP, // Stored somewhere
} use;

// The slot of the local or parameter of this code a place is in, or -1
static int slot_in(const ctx *c, const int id)
{
    const place *root = c->s->places.items[c->s->places.items[id]->root];
    if (root->code != c->id) return -1;
    return root->kind == P_LOCAL || root->kind == P_PARAM ? root->index : -1;
}

// A value is used: what it names is still there, and its object wasn't put away. Whether it was not so: another place
// that takes it now keeps what one has already
static bool used(ctx *c, val *v, const use how, const loc at)
{
    bool again = v->gone;
    names_alike(c->s, v->to);
    if (v->gone) {
        all_twice(c->s, v->to, because(c, v->why, at));
        all_twice(c->s, v->put, because(c, v->why, at));
        v->gone = false;
    }
    set put = v->put;
    for (int i = 0; i < v->by.count; i++) { // (Whatever it's in was put away: the object is there now)
        const int slot = slot_in(c, v->by.items[i]);
        if (slot >= 0) put = set_both(put, c->now.slots[slot].put);
    }
    if (put.count) all_twice(c->s, put, because(c, how == U_KEEP ? F_PUT_KEPT : F_PUT_USED, at));
    again |= put.count > 0;
    if (how == U_EDIT && v->several) all_twice(c->s, v->to, because(c, F_CHOICE, at));
    if (how == U_EDIT && v->given) all_twice(c->s, v->to, because(c, F_GIVEN, at));
    for (int i = 0; v->kept && i <= c->code->params; i++) {
        if (!(v->kept >> (i < BY_PARAMS ? i : BY_PARAMS - 1) & 1) || c->code->own[i] < 0) continue;
        if (c->code->task[i] < 0) {
            c->code->task[i] = place_new(c->s, P_TASK, c->s->places.items[c->code->own[i]]->type);
            c->s->places.items[c->code->task[i]]->code = c->id;
        }
        const set puts = set_with(c->code->puts[i], c->code->task[i]);
        if (puts.count != c->code->puts[i].count) c->s->changed = true;
        c->code->puts[i] = puts;
    }
    return again;
}

// Something whose form isn't known has it
static void unknown(ctx *c, val *v, const loc at)
{
    if (!v->object) return;
    used(c, v, U_KEEP, at);
    all_twice(c->s, v->to, because(c, F_UNKNOWN, at));
    if (v->made >= 0) twice(c->s, v->made, because(c, F_UNKNOWN, at), 0);
}

static bool inner_object(const ctx *c, const int id)
{
    const place_kind k = c->s->places.items[c->s->places.items[id]->root]->kind;
    return k == P_LOCAL || k == P_MADE || k == P_RESULT;
}

// `v`'s object goes into the place `into`
static void put_in(ctx *c, val *v, const int into, const bool shifted, const bool again, const loc at)
{
    if (!v->object || into < 0) return;
    sharing *const s = c->s;
    if (again) twice(s, into, because(c, F_PUT_KEPT, at), 0);
    const place *target = s->places.items[into];
    form how = target->kind == P_FIELD && target->owner->kind == DECL_EVENT ? F_SENT : target->kind == P_TASK ? F_TASK
        : inner_object(c, into) ? F_PLACED : F_PLACE;
    if (how == F_PLACE && v->to.count == 1 && first(s, v->to.items[0]) == first(s, into)) how = shifted ? F_SHIFTED : F_BACK;
    for (int i = 0; i < v->to.count; i++) {
        const int from = v->to.items[i];
        const place *p = s->places.items[from];
        if ((p->kind == P_LOCAL || p->kind == P_PARAM) && p->code == c->id) { // Handed on: nothing may use it after
            val *const slot = &c->now.slots[p->index];
            slot->put = set_with(slot->put, into);
            if (p->kind == P_PARAM) {
                const set puts = set_with(c->code->puts[p->index], into);
                if (puts.count != c->code->puts[p->index].count) s->changed = true;
                c->code->puts[p->index] = puts;
            }
            if (place_at(s, from)->twice) {
                const place *q = place_at(s, from);
                for (int k = 0; k < q->reasons.count; k++) twice(s, into, q->reasons.items[k], 0);
            }
        } else {
            const reason why = because(c, p->kind == P_FIXED ? F_FIXED : how, at);
            twice(s, from, why, 0);
            twice(s, into, why, 0);
        }
        insides_alike(s, into, from);
    }
    if (v->own && v->made >= 0) {
        const place *q = place_at(s, v->made);
        for (int k = 0; q->twice && k < q->reasons.count; k++) twice(s, into, q->reasons.items[k], 0);
        insides_alike(s, into, v->made);
    }
}

static void stored(ctx *c, val *v, const int into, const bool shifted, const loc at)
{
    if (!v->object || into < 0) return;
    put_in(c, v, into, shifted, used(c, v, U_KEEP, at), at);
}

// Ticks go by: only what's this code's own, or its task's, is as it was
static void waited(ctx *c, val *v, const void *with)
{
    (void)with;
    if (v->copy) v->all_stale = true;
    for (int i = 0; i < v->to.count; i++) {
        const place *p = place_at(c->s, v->to.items[i]), *root = c->s->places.items[c->s->places.items[v->to.items[i]]->root];
        if (p->kind == P_WHOLE || (!p->of_game && !p->of_param)) continue;
        if (!p->of_game && root->kind == P_PARAM && root->code == c->id) {
            v->kept |= 1ull << (root->index < BY_PARAMS ? root->index : BY_PARAMS - 1);
        } else if (!v->gone) {
            v->gone = true;
            v->why = F_WAITED;
        }
    }
}

typedef struct moved {
    int own;
    set put;
} moved;

static void now_put(ctx *c, val *v, const void *with)
{
    (void)c;
    const moved *m = with;
    if (set_has(v->by, m->own)) v->put = set_both(v->put, m->put);
}

// A name for a local is given what `v` is
static void bound(ctx *c, const int slot, const int own, val v, const type t, const loc at)
{
    sharing *const s = c->s;
    if (v.given && v.object) all_twice(s, v.to, because(c, F_GIVEN, at));
    if (own >= 0) {
        if (v.object) names_alike(s, set_with(v.to, own)); // One name for all it ever is
        // Another name for what the local held is all that's left of it
        each_val(c, now_put, &(moved){own, c->now.slots[slot].put});
        each_val(c, now_gone, &(meeting){first(s, own), BY_OWN, F_CHANGED});
    }
    if (!v.object) v = nothing;
    if (v.own && own >= 0) {
        s->places.items[own]->has_own = true;
        if (v.made >= 0) {
            const place *q = place_at(s, v.made);
            for (int k = 0; q->twice && k < q->reasons.count; k++) twice(s, own, q->reasons.items[k], 0);
            insides_alike(s, own, v.made);
        }
    }
    v.made = -1;
    v.given = false;
    v.put = (set){0};
    if (v.to.count && !v.entry && !is_object(s, t)) v.copy = true;
    if (!v.copy) v.stale = (set){0};
    c->now.slots[slot] = v;
}

// ---------------------------------------------------------------------------
// Expressions

static val value(ctx *c, const expr *e, use how);
static void walk(ctx *c, const stmt *s);
static val run(ctx *c, const expr *e, use how);

static int local_place(const ctx *c, const stmt *local) { return table_get(&c->s->slots, local); }

static int bit_of(const int param) { return param < BY_PARAMS ? param : BY_PARAMS - 1; }

static val slot_value(ctx *c, const int slot, const int own, const use how, const loc at)
{
    val v = c->now.slots[slot];
    if (!v.object) return nothing;
    if (v.own) {
        v.several |= v.to.count > 0;
        v.own = false;
        v.to = set_with(v.to, own);
        v.by = set_with(v.by, own);
        v.whose |= BY_OWN;
    }
    used(c, &v, how, at);
    c->now.slots[slot].gone = false;
    v.put = (set){0};
    return v;
}

static val whole_value(ctx *c, const type t, const uint64_t whose)
{
    val v = nothing;
    v.object = holds(c->s, t);
    v.whose = whose;
    if (whole_kind(t)) v.to = set_with(v.to, place_whole(c->s, t));
    v.by = v.to;
    return v;
}

// A field of what `o` is
static val field_value(ctx *c, const val o, const type owner, const field *f, const use how, const loc at)
{
    sharing *const s = c->s;
    val v = o;
    v.own = false;
    v.made = -1;
    v.put = (set){0};
    for (int i = 0; i < o.to.count; i++) place_read(c, o.whose, o.to.items[i]);
    if (whole_kind(f->type)) { // A query's row: the component
        const val w = whole_value(c, f->type, o.whose);
        return w;
    }
    const int id = place_field(s, owner.decl, f);
    if (o.own) v.whose |= BY_OWN;
    if (id < 0 || !holds(s, f->type)) {
        if (id >= 0 && !holds(s, f->type) && s->places.items[id]->index == -2) place_read(c, v.whose, id); // Handed by `mut` somewhere
        v.object = false;
        return v;
    }
    v.object = true;
    v.several = v.given = v.entry = false;
    v.to = set_with((set){0}, id);
    v.by = set_with(o.by, id);
    if (v.copy) {
        bool changed = o.all_stale;
        for (int i = 0; i < o.stale.count && !changed; i++) changed = first(s, o.stale.items[i]) == first(s, id);
        if (changed) twice(s, id, because(c, o.all_stale ? F_WAITED : F_COPIED, at), 0);
        if (how == U_EDIT) twice(s, id, because(c, F_THROUGH, at), 0);
    }
    place_read(c, v.whose, id);
    return v;
}

// What the list, map or grid `o` holds
static val inside_value(ctx *c, const val o, const use how, const loc at)
{
    sharing *const s = c->s;
    val v = o;
    v.own = v.entry = false;
    v.made = -1;
    v.put = (set){0};
    v.to = (set){0};
    names_alike(s, o.to);
    if (o.own && o.made >= 0) names_alike(s, set_with(o.to, o.made));
    for (int i = 0; i < o.to.count; i++) {
        place_read(c, o.whose, o.to.items[i]);
        v.to = set_with(v.to, place_inside(s, o.to.items[i]));
    }
    if (o.own) {
        v.whose |= BY_OWN;
        if (o.made >= 0) v.to = set_with(v.to, place_inside(s, o.made));
    }
    v.by = set_both(o.by, v.to);
    bool object = false;
    for (int i = 0; i < v.to.count; i++) {
        const place *p = place_at(s, v.to.items[i]);
        object |= p->settled;
        place_read(c, v.whose, v.to.items[i]);
        bool changed = v.copy && o.all_stale;
        for (int k = 0; v.copy && k < o.stale.count && !changed; k++) changed = first(s, o.stale.items[k]) == first(s, v.to.items[i]);
        if (changed) twice(s, v.to.items[i], because(c, o.all_stale ? F_WAITED : F_COPIED, at), 0);
        if (v.copy && how == U_EDIT) twice(s, v.to.items[i], because(c, F_THROUGH, at), 0);
    }
    v.object = object;
    if (!object) v.to = o.to; // What it was read from
    if (!object && !v.to.count && o.own) return nothing;
    return v;
}

static val own_value(ctx *c, const type t, const int made)
{
    val v = nothing;
    v.object = holds(c->s, t);
    v.own = v.object;
    v.made = made;
    return v;
}

static int made_place(ctx *c, const void *at, const type t)
{
    int id = table_get(&c->s->made, at);
    if (id >= 0) return id;
    id = place_new(c->s, P_MADE, t);
    c->s->places.items[id]->of_ast = at;
    table_put(&c->s->made, at, id);
    return id;
}

// `.Copy()`, which the front ends write where the language makes one: the objects in it are the same ones
static val copied(ctx *c, const expr *e, val v)
{
    sharing *const s = c->s;
    if (!v.object) return v;
    const type t = unwrapped(e->type);
    const reason why = because(c, F_SHALLOW, e->at);
    used(c, &v, U_READ, e->at);
    const int made = made_place(c, e, e->type);
    if (holder(t)) {
        const val in = inside_value(c, v, U_READ, e->at);
        if (in.object) {
            all_twice(s, in.to, why);
            twice(s, place_inside(s, made), why, 0);
        }
    } else if (t.decl) {
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            if (holds(s, f->type) && !whole_kind(f->type)) twice(s, place_field(s, t.decl, f), why, 0);
        }
    }
    return own_value(c, e->type, made);
}

// What's in an expression nothing here knows: all of it is kept twice
static void unknown_name(const expr *e, void *with)
{
    ctx *const c = with;
    if (e->kind != E_NAME && e->kind != E_MEMBER && e->kind != E_INDEX) return;
    if (e->kind == E_NAME && e->bind != BIND_LOCAL && e->bind != BIND_PARAM && e->bind != BIND_FIELD) return;
    if (!holds(c->s, e->type)) return;
    val v = value(c, e, U_KEEP);
    unknown(c, &v, e->at);
}
static void unknown_stmt(const stmt *s, void *with) { (void)s; (void)with; }

static val two_ways(ctx *c, const expr *a, const expr *b, const use how)
{
    const state before = state_copy(c, c->now);
    val x = a ? value(c, a, how) : nothing;
    const state after = c->now;
    c->now = before;
    pending p;
    hold(c, &p, &x);
    const val y = b ? value(c, b, how) : nothing;
    let_go(c);
    state both = state_copy(c, after);
    state_join(c, &both, c->now);
    c->now = both;
    return val_join(x, y);
}

static val value_of(ctx *c, const expr *e, const use how)
{
    sharing *const s = c->s;
    switch (e->kind) {
    case E_INT: case E_FLOAT: case E_BOOL: case E_STRING: case E_HAS: case E_THIS:
        return nothing;
    case E_DEFAULT: case E_NULL:
        return own_value(c, e->type, -1);
    case E_NAME:
        switch (e->bind) {
        case BIND_LOCAL: {
            const stmt *l = e->local;
            if (l->query) {
                val row = nothing;
                row.whose = BY_WORLD;
                row.object = true;
                return row;
            }
            const int own = local_place(c, l);
            if (own < 0 || s->places.items[own]->code != c->id) return nothing;
            return slot_value(c, s->places.items[own]->index, own, how, e->at);
        }
        case BIND_PARAM: {
            const param *p = e->param;
            if (p->edit) return whole_value(c, p->type, BY_WORLD);
            for (int i = 0; i < c->code->params; i++) {
                if (&c->code->d->params.items[i] != p) continue;
                if (c->code->own[i] >= 0) {
                    if (!holds(s, p->type)) { // A plain value handed by `mut`
                        val v = nothing;
                        v.to = set_with(v.to, c->code->own[i]);
                        v.whose = 1ull << bit_of(i);
                        if (how != U_EDIT) place_read(c, v.whose, c->code->own[i]);
                        return v;
                    }
                    const val v = slot_value(c, i, c->code->own[i], how, e->at);
                    if (v.object) place_read(c, v.whose, c->code->own[i]);
                    return v;
                }
                if (whole_kind(p->type)) return slot_value(c, i, -1, how, e->at);
                return nothing;
            }
            return nothing; // A sampled input's devices and the like
        }
        case BIND_FIELD: {
            const decl *owner = c->code->d->owner ? c->code->d->owner : c->code->d;
            val self;
            if (c->code->own[c->code->params] >= 0) self = slot_value(c, c->code->params, c->code->own[c->code->params], how == U_KEEP ? U_READ : how, e->at);
            else self = whole_value(c, (type){owner->kind == DECL_SINGLETON ? TY_SINGLETON : owner->kind == DECL_INPUT ? TY_INPUT : TY_COMPONENT, (decl *)owner}, BY_THIS);
            if (!e->field) return nothing;
            return field_value(c, self, (type){TY_COMPONENT, (decl *)owner}, e->field, how, e->at);
        }
        case BIND_CONST: case BIND_TWEAK: case BIND_ASSET: {
            if (!holds(s, e->type) || !e->constant) return nothing;
            int id = table_get(&s->fixed, e->constant);
            if (id < 0) {
                id = place_new(s, P_FIXED, e->type);
                s->places.items[id]->owner = e->constant;
                table_put(&s->fixed, e->constant, id);
            }
            val v = nothing;
            v.object = true;
            v.to = v.by = set_with(v.to, id);
            v.whose = BY_WORLD;
            return v;
        }
        default: return nothing;
        }
    case E_MEMBER: {
        if (names_no_value(e->object)) {
            if (e->bind != BIND_CONST && e->bind != BIND_TWEAK && e->bind != BIND_ASSET) return nothing;
            if (!holds(s, e->type) || !e->constant) return nothing;
            int id = table_get(&s->fixed, e->constant);
            if (id < 0) {
                id = place_new(s, P_FIXED, e->type);
                s->places.items[id]->owner = e->constant;
                table_put(&s->fixed, e->constant, id);
            }
            val v = nothing;
            v.object = true;
            v.to = v.by = set_with(v.to, id);
            v.whose = BY_WORLD;
            return v;
        }
        if (e->property) return run(c, e, how);
        const val o = value(c, e->object, how == U_KEEP ? U_READ : how);
        if (e->data_field) {
            if (!holds(s, e->type)) return nothing;
            int id = table_get(&s->fixed, e->data_field);
            if (id < 0) {
                id = place_new(s, P_FIXED, e->type);
                table_put(&s->fixed, e->data_field, id);
            }
            val v = nothing;
            v.object = true;
            v.to = v.by = set_with(v.to, id);
            v.whose = BY_WORLD;
            return v;
        }
        const type of = unwrapped(e->object->type);
        if (o.entry && of.decl && table_get(&s->entries, of.decl) >= 0) {
            if (!str_eq_c(e->member, "value")) return nothing;
            return inside_value(c, o, how, e->at);
        }
        if (e->field && of.decl && (of.kind == TY_STRUCT || whole_kind(of))) {
            const type owner = e->local_field && of.decl->local_part ? (type){of.kind, of.decl->local_part} : of;
            return field_value(c, o, owner, e->field, how, e->at);
        }
        for (int i = 0; i < o.to.count; i++) place_read(c, o.whose, o.to.items[i]);
        val v = o;
        v.object = false;
        v.own = false;
        if (holds(s, e->type)) unknown(c, &(val){.object = true, .to = o.to, .made = -1, .whose = o.whose}, e->at);
        return v;
    }
    case E_INDEX: {
        val o = value(c, e->object, how == U_KEEP ? U_READ : how);
        pending p;
        hold(c, &p, &o);
        value(c, e->lhs, U_READ);
        let_go(c);
        if (o.gone) used(c, &o, U_READ, e->at);
        if (!holder(unwrapped(e->object->type))) return nothing; // Text, a device's touches
        return inside_value(c, o, how, e->at);
    }
    case E_UNARY:
    case E_BINARY:
        if (e->method) return run(c, e, how);
        value(c, e->lhs, U_READ);
        if (e->op == T_AND || e->op == T_OR) two_ways(c, e->rhs, NULL, U_READ);
        else if (e->rhs) value(c, e->rhs, U_READ);
        return nothing;
    case E_CONDITIONAL:
        value(c, e->cond, U_READ);
        return two_ways(c, e->lhs, e->rhs, how);
    case E_COALESCE: {
        val v = value(c, e->lhs, how);
        pending p;
        hold(c, &p, &v);
        const val other = two_ways(c, e->rhs, NULL, how);
        let_go(c);
        return val_join(v, other);
    }
    case E_TRY: case E_DEFAULTED:
        return value(c, e->lhs, how);
    case E_IS: {
        val v = value(c, e->lhs, U_READ);
        const int own = e->binding ? local_place(c, e->binding) : -1;
        if (own >= 0) bound(c, s->places.items[own]->index, own, v, e->binding->type, e->at);
        return nothing;
    }
    case E_SWITCH: {
        value(c, e->object, U_READ);
        const state before = state_copy(c, c->now);
        state after = {.over = true};
        val v = nothing;
        pending p;
        hold(c, &p, &v);
        for (int i = 0; i < e->args.count; i++) {
            c->now = state_copy(c, before);
            const val one = value(c, e->args.items[i], how);
            v = val_join(v, one);
            state_join(c, &after, c->now);
        }
        let_go(c);
        if (!after.over) c->now = after;
        return v;
    }
    case E_INTERP:
        for (int i = 0; i < e->args.count; i++) value(c, e->args.items[i], U_READ);
        return nothing;
    case E_LIST: {
        const type t = unwrapped(e->type);
        const bool objects = holder(t) && holds(s, inside_type(t));
        const int made = holds(s, e->type) ? made_place(c, e, e->type) : -1;
        for (int i = 0; i < e->args.count; i++) {
            const bool kept = objects && !e->sized && (!e->entries || i % 2 == 1);
            val v = value(c, e->args.items[i], kept ? U_KEEP : U_READ);
            if (kept) stored(c, &v, place_inside(s, made), false, e->args.items[i]->at);
        }
        return own_value(c, e->type, made);
    }
    case E_LITERAL: {
        const type t = unwrapped(e->type);
        const decl *of = t.decl ? t.decl : e->type_decl;
        for (int i = 0; i < e->inits.count; i++) {
            const field_init *in = &e->inits.items[i];
            if (!in->value) continue;
            const field *f = in->field;
            for (int k = 0; !f && of && k < of->fields.count; k++) if (str_eq(of->fields.items[k].name, in->name)) f = &of->fields.items[k];
            const bool kept = f && of && holds(s, f->type);
            val v = value(c, in->value, kept ? U_KEEP : U_READ);
            if (!v.object) continue;
            if (kept) stored(c, &v, place_field(s, of, f), false, in->value->at);
            else unknown(c, &v, in->value->at);
        }
        return own_value(c, e->type, -1);
    }
    case E_AWAIT: {
        val v = value(c, e->lhs, how);
        pending p;
        hold(c, &p, &v);
        each_val(c, waited, NULL);
        let_go(c);
        if (!c->code->waits) s->changed = c->code->waits = true;
        return v;
    }
    case E_STEP: {
        const val v = value(c, e->lhs, U_EDIT);
        for (int i = 0; i < v.to.count; i++) place_edited(c, v.whose, v.to.items[i]);
        return nothing;
    }
    case E_BLOCK:
        walk(c, e->block);
        return value(c, e->lhs, how);
    case E_CALL:
    case E_METHOD:
        return run(c, e, how);
    }
    return nothing;
}

static val value(ctx *c, const expr *e, const use how)
{
    if (!e || c->now.over) return nothing;
    if (e->lambda) {
        each_in_expr(e->lambda_body, &(each_in){unknown_name, unknown_stmt, c});
        return nothing;
    }
    if (!e->copied) return value_of(c, e, how);
    return copied(c, e, value_of(c, e, U_READ));
}

// ---------------------------------------------------------------------------
// Calls

// What a call is handed, its receiver last
typedef struct handed {
    val *v;
    int count;
} handed;

static int route_param(const code *f, const int route)
{
    return route == 61 ? f->params : route < f->params ? route : -1;
}

static set handed_places(const val *v)
{
    return v->own && v->made >= 0 ? set_with(v->to, v->made) : v->to;
}

static set insides_of(sharing *s, const set of)
{
    set in = {0};
    for (int i = 0; i < of.count; i++) in = set_with(in, place_inside(s, of.items[i]));
    return in;
}

// The caller's places for one of the function's: what it's handed in place of its parameters
static set theirs(ctx *c, const int fn, const handed h, const int id)
{
    sharing *const s = c->s;
    const place *p = place_at(s, id);
    set out = {0};
    bool param = false;
    for (int i = 0; i < p->those.count && p->of_param; i++) {
        const place *one = s->places.items[p->those.items[i]], *root = s->places.items[one->root];
        if (root->kind != P_PARAM || root->code != fn) continue;
        param = true;
        set at = handed_places(&h.v[root->index]);
        for (int d = 0; d < one->depth; d++) at = insides_of(s, at);
        out = set_both(out, at);
    }
    return param && !p->of_game ? out : set_with(out, id);
}

static uint64_t whose_is(const code *f, const handed h, const uint64_t whose)
{
    uint64_t out = whose & (BY_WORLD | BY_OWN);
    for (int r = 0; r < 62; r++) {
        if (!(whose >> r & 1)) continue;
        const int i = route_param(f, r);
        out |= i < 0 ? BY_WORLD : h.v[i].whose | (h.v[i].own ? BY_OWN : 0);
    }
    return out;
}

static code *code_named(sharing *s, const decl *d)
{
    const int at = table_get(&s->code_of, d);
    return at < 0 ? NULL : s->codes.items[at];
}

static void walk_code(sharing *s, int id);

// A place of the caller's, or several, and one of the function's that stands for it, with all that's inside: they're kept
// the same way
static void alike_at_call(ctx *c, const int fn, const handed h, int its, set mine)
{
    sharing *const s = c->s;
    for (int depth = 0; its >= 0 && mine.count; depth++) {
        const place *p = place_at(s, its);
        for (int k = 0; p->twice && k < p->reasons.count; k++) all_twice(s, mine, p->reasons.items[k]);
        if (depth && (p->of_game || p->of_param)) { // Joined with a place of the game's, or with another parameter's
            const set other = theirs(c, fn, h, its);
            for (int a = 0; a < mine.count; a++) for (int b = 0; b < other.count; b++) keep_alike(s, other.items[b], mine.items[a]);
        }
        its = place_at(s, its)->inside;
        mine = insides_of(s, mine);
    }
}

// Two of the call's ways to a place, one of which changes it
static void two_names(ctx *c, const code *f, const int fn, const handed h, const loc at)
{
    sharing *const s = c->s;
    typedef struct seen { int place; uint64_t any, edits; } seen;
    VEC(seen) all = {0};
    table where = {0};
    for (int i = 0; i < f->effects.count; i++) {
        const effect *e = &f->effects.items[i];
        const set to = theirs(c, fn, h, e->place);
        for (int k = 0; k < to.count; k++) {
            const int id = first(s, to.items[k]);
            const void *key = s->places.items[id];
            int n = table_get(&where, key);
            if (n < 0) {
                n = all.count;
                const seen one = {id, 0, 0};
                vec_push(all, one);
                table_put(&where, key, n);
            }
            all.items[n].any |= 1ull << e->route;
            if (e->does != READS) all.items[n].edits |= 1ull << e->route;
        }
    }
    for (int i = 0; i < all.count; i++) {
        const seen *one = &all.items[i];
        if (!one->edits || !(one->any & (one->any - 1))) continue;
        bool met = false;
        for (int a = 0; a < 63 && !met; a++) {
            if (!(one->edits >> a & 1)) continue;
            for (int b = 0; b < 63 && !met; b++) {
                if (a == b || !(one->any >> b & 1)) continue;
                const int pa = route_param(f, a), pb = route_param(f, b);
                const val *va = pa < 0 ? NULL : &h.v[pa], *vb = pb < 0 ? NULL : &h.v[pb];
                const bool oa = pa >= 0 && f->own[pa] >= 0, ob = pb >= 0 && f->own[pb] >= 0;
                if (!oa && !ob) continue; // Components, one entity's or two: the front ends' to tell
                if ((va && va->own && !va->to.count) || (vb && vb->own && !vb->to.count)) continue;
                if (!may_meet(va ? va->whose : BY_WORLD, vb ? vb->whose : BY_WORLD)) continue;
                met = true;
            }
        }
        if (!met) continue;
        place *const p = s->places.items[one->place];
        if (p->settled) twice(s, one->place, because(c, F_CALL, at), 0);
        else add_reason(s, p, because(c, F_CALL, at)); // A plain value, by `mut`
    }
}

static val call_known(ctx *c, const expr *e, const decl *d, const handed h)
{
    sharing *const s = c->s;
    code *const f = code_named(s, d);
    const int fn = table_get(&s->code_of, d);
    if (f->walked != s->round && !f->walking) walk_code(s, fn);
    const called_from edge = {fn, c->looped > 0};
    if (s->last) vec_push(c->code->calls, edge);
    if (f->anything) {
        for (int i = 0; i < h.count; i++) unknown(c, &h.v[i], e->at);
        if (!c->code->anything) s->changed = c->code->anything = true;
    }
    for (int i = 0; i <= f->params; i++) if (f->own[i] >= 0) alike_at_call(c, fn, h, f->own[i], handed_places(&h.v[i]));
    two_names(c, f, fn, h, e->at);
    for (int i = 0; i <= f->params; i++) {
        const bool again = f->puts[i].count && h.v[i].object && used(c, &h.v[i], U_KEEP, e->at);
        for (int k = 0; k < f->puts[i].count; k++) {
            const set into = theirs(c, fn, h, f->puts[i].items[k]);
            for (int n = 0; n < into.count; n++) put_in(c, &h.v[i], into.items[n], false, again, e->at);
        }
    }
    for (int i = 0; i < f->effects.count; i++) {
        const effect *x = &f->effects.items[i];
        const uint64_t whose = whose_is(f, h, 1ull << x->route);
        const set to = theirs(c, fn, h, x->place);
        for (int k = 0; k < to.count; k++) {
            if (x->does & READS) place_read(c, whose, to.items[k]);
            if (x->does & EDITS) place_edited(c, whose, to.items[k]);
            if (x->does & REPLACES) place_replaced(c, whose, to.items[k]);
        }
    }
    if (!f->returns || !holds(s, e->type)) return nothing;
    val v = f->gives;
    v.given = v.to.count > 0;
    set to = {0}, by = {0};
    for (int i = 0; i < f->gives.to.count; i++) {
        to = set_both(to, theirs(c, fn, h, f->gives.to.items[i]));
        const place *p = place_at(s, f->gives.to.items[i]);
        for (int k = 0; k < p->those.count; k++) { // What it was handed is what it gives: one nobody has a place for stays so
            const place *one = s->places.items[p->those.items[k]];
            if (one->kind == P_PARAM && one->code == fn && h.v[one->index].own) v.own = true;
        }
    }
    for (int i = 0; i < f->gives.by.count; i++) {
        by = set_both(by, theirs(c, fn, h, f->gives.by.items[i]));
        const place *root = s->places.items[s->places.items[f->gives.by.items[i]]->root];
        if (root->kind == P_PARAM && root->code == fn) by = set_both(by, h.v[root->index].by);
    }
    v.to = to;
    v.by = by;
    v.whose = whose_is(f, h, f->gives.whose);
    v.made = -1;
    if (v.own || holder(unwrapped(e->type))) { // Whether it, and what's in it, is somewhere already
        v.made = made_place(c, e, e->type);
        alike_at_call(c, fn, h, f->result, set_with((set){0}, v.made));
    }
    return v;
}

// Arguments of what the engine or C does: read on the spot, or changed where they are
static void engine_args(ctx *c, const expr *e, const decl *d)
{
    for (int i = 0; i < e->args.count; i++) {
        const expr *a = e->args.items[i];
        const param *p = d && i < d->params.count ? &d->params.items[i] : NULL;
        const bool changes = a->is_out || (i < 32 && ((e->arg_mut | e->arg_out) >> i & 1u)) || (p && (p->mode == PARAM_MUT || p->is_out));
        const stmt *made = a->out_local ? a->out_local : a->is_out && a->kind == E_NAME && a->bind == BIND_LOCAL ? a->local : NULL;
        if (made) {
            const int own = local_place(c, made);
            if (own >= 0) bound(c, c->s->places.items[own]->index, own, own_value(c, made->type, -1), made->type, a->at);
            continue;
        }
        const val v = value(c, a, changes ? U_EDIT : U_READ);
        if (!changes) continue;
        for (int k = 0; k < v.to.count; k++) {
            place_edited(c, v.whose, v.to.items[k]);
            place_replaced(c, v.whose, v.to.items[k]);
            const int in = holder(unwrapped(place_at(c->s, v.to.items[k])->type)) ? place_inside(c->s, v.to.items[k]) : -1;
            if (in >= 0) place_replaced(c, v.whose, in);
        }
    }
}

// Where a plain value handed by `mut` is kept, if that's a field or in a list
static val plain_place(ctx *c, const expr *a)
{
    sharing *const s = c->s;
    val v = value(c, a, U_EDIT);
    if (v.object || !v.whose) return v;
    if (a->kind == E_MEMBER && a->field && !a->property && !names_no_value(a->object)) {
        const type of = unwrapped(a->object->type);
        if (!of.decl || (of.kind != TY_STRUCT && !whole_kind(of))) return v;
        const int id = place_field(s, a->local_field && of.decl->local_part ? of.decl->local_part : of.decl, a->field);
        v.to = set_with((set){0}, id);
    } else if (a->kind == E_NAME && a->bind == BIND_FIELD && a->field) {
        const decl *owner = c->code->d->owner ? c->code->d->owner : c->code->d;
        v.to = set_with((set){0}, place_field(s, owner, a->field));
    } else if (a->kind == E_INDEX) {
        set in = {0};
        for (int i = 0; i < v.to.count; i++) in = set_with(in, place_inside(s, v.to.items[i]));
        v.to = in;
    }
    return v;
}

static val call_routine(ctx *c, const expr *e, const decl *d, const use how)
{
    (void)how;
    sharing *const s = c->s;
    const code *f = d ? code_named(s, d) : NULL;
    if (!f) {
        if (d && (d->is_extern || d->builtin || !d->body)) { // The engine's or C's: what it makes is nobody else's
            if (e->object && !names_no_value(e->object)) {
                const val o = value(c, e->object, d->is_mut_method ? U_EDIT : U_READ);
                for (int i = 0; d->is_mut_method && i < o.to.count; i++) place_edited(c, o.whose, o.to.items[i]);
            }
            engine_args(c, e, d);
            return own_value(c, e->type, holds(s, e->type) ? made_place(c, e, e->type) : -1);
        }
        for (int i = 0; i < e->args.count; i++) {
            val v = value(c, e->args.items[i], U_KEEP);
            unknown(c, &v, e->args.items[i]->at);
        }
        if (!c->code->anything) s->changed = c->code->anything = true;
        return own_value(c, e->type, -1);
    }
    const int count = d->params.count + 1;
    val *vals = arena_alloc((size_t)count * sizeof *vals);
    pending *held = arena_alloc((size_t)count * sizeof *held);
    const expr *const two[2] = {e->lhs, e->rhs};
    const bool operator = e->kind == E_BINARY || e->kind == E_UNARY;
    int holding = 0;
    for (int i = 0; i < count; i++) vals[i] = nothing;
    if (d->owner && !d->is_operator) {
        val *const self = &vals[d->params.count];
        if (e->object && !names_no_value(e->object)) *self = value(c, e->object, d->is_mut_method ? U_EDIT : U_READ);
        else if (c->code->own[c->code->params] >= 0) *self = slot_value(c, c->code->params, c->code->own[c->code->params], U_READ, e->at);
        else *self = whole_value(c, (type){d->owner->kind == DECL_SINGLETON ? TY_SINGLETON : TY_COMPONENT, d->owner}, BY_THIS);
        hold(c, &held[holding++], self);
    }
    for (int i = 0; i < d->params.count; i++) {
        const expr *a = operator ? (i < 2 ? two[i] : NULL) : i < e->args.count ? e->args.items[i] : NULL;
        const param *p = &d->params.items[i];
        const bool mut = p->mode == PARAM_MUT || p->is_out;
        if (!a) continue;
        if (a->out_local || (a->is_out && a->kind == E_NAME && a->bind == BIND_LOCAL)) continue; // Made below
        vals[i] = mut && !holds(s, p->type) ? plain_place(c, a) : value(c, a, mut ? U_EDIT : U_READ);
        if (p->type.kind == TY_QUERY) vals[i].whose = BY_WORLD;
        hold(c, &held[holding++], &vals[i]);
    }
    while (holding--) let_go(c);
    for (int i = 0; i < count; i++) if (vals[i].gone) used(c, &vals[i], U_READ, e->at);
    const handed h = {vals, count};
    if (e->block) { // It runs this code's lines somewhere among its own
        for (int i = 0; i < count; i++) unknown(c, &vals[i], e->at);
    }
    for (int i = 0; i < d->params.count && !operator; i++) {
        const expr *a = i < e->args.count ? e->args.items[i] : NULL;
        const stmt *made = !a ? NULL : a->out_local ? a->out_local : a->is_out && a->kind == E_NAME && a->bind == BIND_LOCAL ? a->local : NULL;
        const int own = made ? local_place(c, made) : -1;
        if (own < 0) continue;
        bound(c, s->places.items[own]->index, own, own_value(c, made->type, -1), made->type, a->at);
        vals[i] = c->now.slots[s->places.items[own]->index];
        vals[i].own = false;
        vals[i].to = vals[i].by = set_with((set){0}, own);
        vals[i].whose = BY_OWN;
    }
    const val given = call_known(c, e, d, h);
    if (e->block) {
        c->looped++;
        state before = state_copy(c, c->now);
        walk(c, e->block);
        state_join(c, &before, c->now);
        c->now = before;
        c->looped--;
    }
    return given;
}

static bool one_of(const str name, const char *const *names)
{
    for (; *names; names++) if (str_eq_c(name, *names)) return true;
    return false;
}

static val call_list(ctx *c, const expr *e, const use how)
{
    static const char *const reads[] = {"Contains", "IndexOf", "Has", "Get", "TryGet", "Copy", "Decode", "ToBytes", NULL};
    static const char *const grows[] = {"Add", "Insert", NULL};
    sharing *const s = c->s;
    const bool map = e->call == CALL_MAP;
    const bool read = one_of(e->name, reads), grow = !map && one_of(e->name, grows);
    val o = value(c, e->object, read ? (how == U_KEEP ? U_READ : how) : U_EDIT);
    pending p;
    hold(c, &p, &o);
    val last = nothing;
    for (int i = 0; i < e->args.count; i++) {
        const expr *a = e->args.items[i];
        if (a->is_out) continue;
        const bool kept = grow && i == e->args.count - 1;
        last = value(c, a, kept ? U_KEEP : U_READ);
    }
    let_go(c);
    if (o.gone) used(c, &o, U_EDIT, e->at);
    if (map && (str_eq_c(e->name, "Get") || str_eq_c(e->name, "TryGet"))) {
        const val v = inside_value(c, o, how, e->at);
        if (str_eq_c(e->name, "Get")) return v;
        const expr *a = e->args.count > 1 ? e->args.items[1] : NULL;
        const stmt *made = !a ? NULL : a->out_local ? a->out_local : a->kind == E_NAME && a->bind == BIND_LOCAL ? a->local : NULL;
        const int own = made ? local_place(c, made) : -1;
        if (own >= 0) bound(c, s->places.items[own]->index, own, v, made->type, e->at);
        return nothing;
    }
    if (e->call == CALL_GRID && str_eq_c(e->name, "Copy")) return own_value(c, e->type, -1);
    const bool again = grow && last.object && used(c, &last, U_KEEP, e->at);
    if (grow && o.own && o.made >= 0) put_in(c, &last, place_inside(s, o.made), false, again, e->at);
    for (int i = 0; i < o.to.count; i++) {
        if (read) {
            place_read(c, o.whose, o.to.items[i]);
            continue;
        }
        place_edited(c, o.whose, o.to.items[i]);
        const int in = holder(unwrapped(place_at(s, o.to.items[i])->type)) ? place_inside(s, o.to.items[i]) : -1;
        if (grow) put_in(c, &last, in, false, again, e->at);
        if (in >= 0 && !(grow && str_eq_c(e->name, "Add"))) place_replaced(c, o.whose, in);
    }
    for (int i = 0; i < 2; i++) { // Sort's two elements, which its block compares
        const int own = e->compare[i] ? local_place(c, e->compare[i]) : -1;
        if (own >= 0) bound(c, s->places.items[own]->index, own, inside_value(c, o, U_READ, e->at), e->compare[i]->type, e->at);
    }
    if (e->block) {
        const state before = state_copy(c, c->now);
        c->looped++;
        c->comparing++;
        walk(c, e->block);
        c->comparing--;
        c->looped--;
        c->now = before;
    }
    return nothing;
}

static val call_world(ctx *c, const expr *e)
{
    sharing *const s = c->s;
    const type of = e->type_decl ? (type){e->type_decl->kind == DECL_SINGLETON ? TY_SINGLETON : TY_COMPONENT, e->type_decl} : e->type;
    const bool sets = str_eq_c(e->name, "Set"), edits = str_eq_c(e->name, "Edit");
    for (int i = 0; i < e->args.count; i++) {
        const expr *a = e->args.items[i];
        if (a->is_out || a->out_local || (edits && i == 1)) continue;
        val v = value(c, a, sets && i == 1 ? U_KEEP : U_READ);
        if (sets && i == 1 && whole_kind(of)) stored(c, &v, place_whole(s, of), false, e->at);
    }
    if (sets && holds(s, of)) {
        for (int i = 0; i < of.decl->fields.count; i++) {
            if (holds(s, of.decl->fields.items[i].type)) place_replaced(c, BY_WORLD, place_field(s, of.decl, &of.decl->fields.items[i]));
        }
    }
    if (edits && e->block) walk(c, e->block);
    for (int i = 0; i < e->args.count; i++) {
        const expr *a = e->args.items[i];
        const stmt *made = a->out_local ? a->out_local : a->is_out && a->kind == E_NAME && a->bind == BIND_LOCAL ? a->local : NULL;
        const int own = made ? local_place(c, made) : -1;
        if (own >= 0) bound(c, s->places.items[own]->index, own, whole_value(c, made->type, BY_WORLD), made->type, a->at);
    }
    return whole_kind(e->type) ? whole_value(c, e->type, BY_WORLD) : nothing;
}

static val run(ctx *c, const expr *e, const use how)
{
    sharing *const s = c->s;
    if (e->kind == E_MEMBER) return call_routine(c, e, e->property->get, how);
    if (e->kind == E_UNARY || e->kind == E_BINARY) return call_routine(c, e, e->method, how);
    value(c, e->priority_arg, U_READ);
    switch (e->call) {
    case CALL_FUNCTION:
    case CALL_METHOD:
        return call_routine(c, e, e->method, how);
    case CALL_LIST:
    case CALL_MAP:
    case CALL_GRID:
        return call_list(c, e, how);
    case CALL_WORLD:
        return call_world(c, e);
    case CALL_SPAWN: case CALL_LOAD: case CALL_ADD: case CALL_SEND:
        // Each component made for it, or the event: what's in it was stored as it was made
        if (e->object && !names_no_value(e->object)) value(c, e->object, U_READ);
        for (int i = 0; i < e->args.count; i++) {
            const expr *a = e->args.items[i];
            val v = value(c, a, U_KEEP);
            if (v.object && whole_kind(unwrapped(a->type))) stored(c, &v, place_whole(s, unwrapped(a->type)), false, a->at);
            else unknown(c, &v, a->at);
        }
        return nothing;
    // What only reads its arguments, on the spot, and gives what's nobody else's
    case CALL_CONSTRUCT: case CALL_ENUM_COUNT: case CALL_ENUM_VALUES: case CALL_TEXT: case CALL_JSON: case CALL_GRID_BYTES:
    case CALL_NEW_GRID: case CALL_NEW_MESH: case CALL_MESH_DECODE: case CALL_BUILTIN: case CALL_RANDOM: case CALL_ROLL: case CALL_SKINNED:
    case CALL_TRANSFORM: case CALL_EXISTS: case CALL_IS_PREPARED: case CALL_SCENE_OF: case CALL_PLAYER_CAMERA: case CALL_EXPECTED:
    case CALL_REMOVE: case CALL_DESTROY: case CALL_PARENT: case CALL_UNLOAD: case CALL_FINISH: case CALL_JOIN_AGAIN: case CALL_KEEP:
    case CALL_MOVE_SCENE: case CALL_SESSION: case CALL_CLIPBOARD: case CALL_QUIT: case CALL_SNAP: case CALL_WAIT: case CALL_TASK:
    case CALL_TASKS: case CALL_VISIBILITY: {
        if (e->object && !names_no_value(e->object)) value(c, e->object, U_READ);
        engine_args(c, e, NULL);
        return own_value(c, e->type, holds(s, e->type) ? made_place(c, e, e->type) : -1);
    }
    default: // An Action, a call through a function value, and what isn't known
        if (e->object && !names_no_value(e->object)) {
            val v = value(c, e->object, U_KEEP);
            unknown(c, &v, e->at);
        }
        for (int i = 0; i < e->args.count; i++) {
            val v = value(c, e->args.items[i], U_KEEP);
            unknown(c, &v, e->args.items[i]->at);
        }
        if (!c->code->anything) s->changed = c->code->anything = true;
        return own_value(c, e->type, -1);
    }
}

// ---------------------------------------------------------------------------
// Statements

static void loop(ctx *c, const stmt *s, val *over, const int own)
{
    state left = {.over = true}, again = {.over = true};
    state head = state_copy(c, c->now);
    c->looped++;
    for (int round = 0; round < 64; round++) {
        c->now = state_copy(c, head);
        if (s->cond && s->kind != S_FOREACH) value(c, s->cond, U_READ);
        if (over) { // Its next element: what it goes over is still the same, and what's in it still where it was
            if (over->gone) used(c, over, U_READ, s->at);
        }
        state_join(c, &left, c->now);
        if (own >= 0) {
            val in = *over;
            in.entry = unwrapped(s->value->type).kind == TY_MAP;
            if (!in.entry) in = inside_value(c, *over, s->is_mut ? U_EDIT : U_READ, s->at);
            else in.object = true;
            in.given = false;
            bound(c, c->s->places.items[own]->index, own, in, s->type, s->at);
        }
        again = (state){.over = true};
        vec_push(c->breaks, &left);
        vec_push(c->continues, &again);
        walk(c, s->then_stmt);
        c->breaks.count--;
        c->continues.count--;
        state_join(c, &again, c->now);
        c->now = again;
        if (!again.over && s->step) walk(c, s->step);
        if (!state_join(c, &head, c->now)) break;
    }
    c->looped--;
    c->now = left;
}

static void assign(ctx *c, const stmt *s)
{
    sharing *const all = c->s;
    const expr *t = s->target;
    const bool whole = s->op == T_ASSIGN;
    while (t && (t->kind == E_DEFAULTED || t->kind == E_TRY)) t = t->lhs;
    if (s->property_set) {
        value(c, s->property_set, U_READ);
        return;
    }
    if (s->operator_decl) { // `money += tip`
        val v = value(c, t, U_KEEP);
        unknown(c, &v, s->at);
        v = value(c, s->value, U_KEEP);
        unknown(c, &v, s->at);
        return;
    }
    if (whole && t->kind == E_NAME && t->bind == BIND_LOCAL && !t->local->query) {
        const val v = value(c, s->value, U_READ);
        const int own = local_place(c, t->local);
        if (own >= 0) bound(c, all->places.items[own]->index, own, v, t->local->type, s->at);
        return;
    }
    if (whole && t->kind == E_NAME && t->bind == BIND_PARAM && !t->param->edit) {
        for (int i = 0; i < c->code->params; i++) {
            if (&c->code->d->params.items[i] != t->param) continue;
            const int own = c->code->own[i];
            val v = value(c, s->value, U_KEEP);
            if (whole_kind(t->param->type)) {
                stored(c, &v, place_whole(all, t->param->type), false, s->at);
                const decl *d = t->param->type.decl;
                for (int k = 0; k < d->fields.count; k++) {
                    if (holds(all, d->fields.items[k].type)) place_replaced(c, 1ull << bit_of(i), place_field(all, d, &d->fields.items[k]));
                }
            } else if (own >= 0) {
                if (v.to.count && set_has(v.to, own)) { // The parameter's own, put back in it
                    twice(all, own, because(c, F_BACK, s->at), 0);
                    return;
                }
                stored(c, &v, own, false, s->at);
                place_replaced(c, 1ull << bit_of(i), own);
                val *const slot = &c->now.slots[i];
                slot->put = (set){0};
                slot->gone = false;
            }
            return;
        }
        return;
    }
    // A field, or in a list: what it's in is worked out first
    val o = nothing;
    if (t->kind == E_MEMBER || t->kind == E_INDEX) {
        o = value(c, t->object, U_EDIT);
        pending p, q;
        hold(c, &p, &o);
        if (t->kind == E_INDEX) value(c, t->lhs, U_READ);
        const bool kept = whole && holds(all, t->type);
        val v = value(c, s->value, kept ? U_KEEP : U_READ);
        hold(c, &q, &v);
        let_go(c);
        let_go(c);
        if (o.gone) used(c, &o, U_EDIT, s->at);
        for (int i = 0; i < o.to.count; i++) place_edited(c, o.whose, o.to.items[i]);
        if (!whole && !holds(all, t->type)) {
            if (t->kind == E_MEMBER && t->field && !names_no_value(t->object)) {
                const type of = unwrapped(t->object->type);
                if (of.decl && (of.kind == TY_STRUCT || whole_kind(of))) {
                    const int id = place_field(all, t->local_field && of.decl->local_part ? of.decl->local_part : of.decl, t->field);
                    if (id >= 0 && all->places.items[id]->index == -2) place_replaced(c, o.whose, id);
                }
            }
            return;
        }
        set into = {0};
        const type of = unwrapped(t->object->type);
        if (t->kind == E_INDEX && holder(of)) {
            for (int i = 0; i < o.to.count; i++) into = set_with(into, place_inside(all, o.to.items[i]));
            if (o.own && o.made >= 0) into = set_with(into, place_inside(all, o.made));
        } else if (t->kind == E_MEMBER && t->field && of.decl && (of.kind == TY_STRUCT || whole_kind(of))) {
            into = set_with(into, place_field(all, t->local_field && of.decl->local_part ? of.decl->local_part : of.decl, t->field));
        }
        const bool shifted = t->kind == E_INDEX && s->value->kind == E_INDEX;
        const bool again = kept && v.object && used(c, &v, U_KEEP, s->at);
        for (int i = 0; i < into.count; i++) {
            const place *p2 = all->places.items[into.items[i]];
            if (kept) {
                if (o.copy) twice(all, into.items[i], because(c, F_THROUGH, s->at), 0);
                put_in(c, &v, into.items[i], shifted, again, s->at);
            }
            if (p2->settled || p2->kind == P_INSIDE || p2->index == -2) place_replaced(c, o.whose | (o.own ? BY_OWN : 0), into.items[i]);
        }
        return;
    }
    const val into = value(c, t, U_EDIT);
    const bool kept = whole && t->kind == E_NAME && t->bind == BIND_FIELD && t->field && holds(all, t->type);
    val v = value(c, s->value, kept ? U_KEEP : U_READ);
    for (int i = 0; i < into.to.count; i++) {
        if (kept) stored(c, &v, into.to.items[i], false, s->at);
        else if (v.object) unknown(c, &v, s->at);
        place_edited(c, into.whose, into.to.items[i]);
        if (whole) place_replaced(c, into.whose, into.to.items[i]);
    }
    if (t->kind == E_NAME && t->bind == BIND_FIELD && t->field && !holds(all, t->type)) {
        const decl *owner = c->code->d->owner ? c->code->d->owner : c->code->d;
        const int id = place_field(all, owner, t->field);
        if (id >= 0 && all->places.items[id]->index == -2) place_replaced(c, BY_THIS, id);
    }
}

static void gives_back(ctx *c, const stmt *s)
{
    val v = value(c, s->value, U_READ);
    code *const f = c->code;
    if (c->comparing || !v.object || f->result < 0) return;
    sharing *const all = c->s;
    if (used(c, &v, U_READ, s->at)) twice(all, f->result, because(c, F_PUT_USED, s->at), 0); // Kept somewhere already
    val out = nothing;
    out.object = true;
    out.own = v.own;
    out.copy = v.copy;
    out.whose = v.whose;
    for (int i = 0; i < v.to.count; i++) {
        const place *p = all->places.items[v.to.items[i]];
        if (p->kind == P_LOCAL && p->code == c->id) { // Its own: the caller's from here
            out.own = true;
            const place *q = place_at(all, v.to.items[i]);
            for (int k = 0; q->twice && k < q->reasons.count; k++) twice(all, f->result, q->reasons.items[k], 0);
            insides_alike(all, f->result, v.to.items[i]);
        } else {
            out.to = set_with(out.to, v.to.items[i]);
            insides_alike(all, f->result, v.to.items[i]);
        }
    }
    if (out.to.count) out.by = v.by;
    else out.whose = 0;
    if (v.own && v.made >= 0) {
        const place *q = place_at(all, v.made);
        for (int k = 0; q->twice && k < q->reasons.count; k++) twice(all, f->result, q->reasons.items[k], 0);
        insides_alike(all, f->result, v.made);
    }
    const val before = f->gives, after = f->returns ? val_join(before, out) : out;
    if (!f->returns || !val_same(before, after)) all->changed = true;
    f->returns = true;
    f->gives = after;
}

static void walk(ctx *c, const stmt *s)
{
    if (!s || c->now.over) return;
    sharing *const all = c->s;
    switch (s->kind) {
    case S_BLOCK:
        for (int i = 0; i < s->stmts.count; i++) walk(c, s->stmts.items[i]);
        return;
    case S_EXPR:
        value(c, s->value, U_READ);
        return;
    case S_VAR: {
        const int own = local_place(c, s);
        const val v = s->value ? value(c, s->value, U_READ) : own_value(c, s->type, -1);
        if (own >= 0) bound(c, all->places.items[own]->index, own, v, s->type, s->at);
        return;
    }
    case S_ASSIGN:
        assign(c, s);
        return;
    case S_IF: {
        value(c, s->cond, U_READ);
        const state before = state_copy(c, c->now);
        walk(c, s->then_stmt);
        state after = c->now;
        c->now = before;
        walk(c, s->else_stmt);
        state_join(c, &after, c->now);
        c->now = after;
        return;
    }
    case S_SWITCH: {
        value(c, s->cond, U_READ);
        const state before = state_copy(c, c->now);
        state after = {.over = true};
        bool all_ways = false;
        for (int i = 0; i < s->cases.count; i++) {
            const switch_case *part = &s->cases.items[i];
            c->now = state_copy(c, before);
            for (int k = 0; k < part->labels.count; k++) all_ways |= !part->labels.items[k];
            vec_push(c->breaks, &after);
            for (int k = 0; k < part->body.count; k++) walk(c, part->body.items[k]);
            c->breaks.count--;
            state_join(c, &after, c->now);
        }
        if (!all_ways) state_join(c, &after, before);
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
        val over = s->query ? nothing : value(c, s->value, U_READ);
        value(c, s->by, U_READ);
        value(c, s->offset, U_READ);
        pending p;
        hold(c, &p, &over);
        loop(c, s, &over, s->query ? -1 : local_place(c, s));
        let_go(c);
        return;
    }
    case S_BREAK:
        if (c->breaks.count) state_join(c, c->breaks.items[c->breaks.count - 1], c->now);
        c->now.over = true;
        return;
    case S_CONTINUE:
        if (c->continues.count) state_join(c, c->continues.items[c->continues.count - 1], c->now);
        c->now.over = true;
        return;
    case S_RETURN:
        if (s->value) gives_back(c, s);
        c->now.over = true;
        return;
    case S_FAIL:
        value(c, s->value, U_READ);
        c->now.over = true;
        return;
    }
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
    if (s->kind != S_VAR && s->kind != S_FOREACH) return;
    if (s->query || !s->type.decl || table_get(&n->s->slots, s) >= 0) return;
    const bool entry = table_get(&n->s->entries, s->type.decl) >= 0;
    if (!entry && !holds(n->s, s->type)) return;
    const int id = place_new(n->s, P_LOCAL, s->type);
    n->s->places.items[id]->code = n->id;
    n->s->places.items[id]->index = n->f->slots++;
    n->s->places.items[id]->of_ast = s;
    table_put(&n->s->slots, s, id);
}

// Plain values handed by `mut`: their fields are places too, which a call can have two names for
static void find_handed(const expr *e, void *with)
{
    counting *const n = with;
    if (e->call != CALL_FUNCTION && e->call != CALL_METHOD) return;
    if (!e->method || (e->kind != E_CALL && e->kind != E_METHOD)) return;
    for (int i = 0; i < e->method->params.count && i < e->args.count; i++) {
        const param *p = &e->method->params.items[i];
        const expr *a = e->args.items[i];
        if ((p->mode != PARAM_MUT && !p->is_out) || holds(n->s, p->type) || whole_kind(p->type) || !a->field) continue;
        const type of = a->kind == E_MEMBER && a->object ? unwrapped(a->object->type) : (type){TY_ERROR, NULL};
        const decl *owner = a->kind == E_NAME && a->bind == BIND_FIELD ? (n->f->d->owner ? n->f->d->owner : n->f->d) : of.decl;
        if (!owner || (a->kind == E_MEMBER && of.kind != TY_STRUCT && !whole_kind(of))) continue;
        if (a->local_field && owner->local_part) owner = owner->local_part;
        const int id = place_field(n->s, owner, a->field);
        if (id >= 0) n->s->places.items[id]->index = -2;
    }
}

static void add_code(sharing *s, const decl *d, const stmt *body, const char *part)
{
    if (!body) return;
    code *f = NEW(code);
    f->d = d;
    f->body = body;
    f->part = part;
    f->params = part ? 0 : d->params.count;
    f->slots = f->params + 1;
    const int id = s->codes.count;
    vec_push(s->codes, f);
    if (!part) table_put(&s->code_of, d, id);
    f->own = arena_alloc((size_t)(f->params + 1) * sizeof *f->own);
    f->task = arena_alloc((size_t)(f->params + 1) * sizeof *f->task);
    f->puts = arena_alloc((size_t)(f->params + 1) * sizeof *f->puts);
    for (int i = 0; i <= f->params; i++) {
        f->own[i] = f->task[i] = -1;
        const param *p = i < f->params ? &d->params.items[i] : NULL;
        const type t = p ? p->type : d->owner && !d->is_operator ? (type){d->owner->kind == DECL_STRUCT ? TY_STRUCT : TY_COMPONENT, d->owner} : (type){TY_ERROR, NULL};
        const bool plain = p && (p->mode == PARAM_MUT || p->is_out) && (type_dim(t) > 0 || t.kind == TY_BOOL || t.kind == TY_LONG
            || t.kind == TY_ENUM || t.kind == TY_ENTITY || t.kind == TY_QUATERNION || t.kind == TY_STRUCT || t.kind == TY_PLAYER || t.kind == TY_COLOR);
        if (whole_kind(t) || (!holds(s, t) && !plain)) continue;
        f->own[i] = place_new(s, P_PARAM, t);
        s->places.items[f->own[i]]->code = id;
        s->places.items[f->own[i]]->index = i;
    }
    f->result = -1;
    if (!part && holds(s, d->return_type)) {
        f->result = place_new(s, P_RESULT, d->return_type);
        s->places.items[f->result]->code = id;
    }
}

static void walk_code(sharing *s, const int id)
{
    code *const f = s->codes.items[id];
    f->walked = s->round;
    f->walking = true;
    ctx c = {.s = s, .code = f, .id = id};
    c.now.slots = arena_alloc((size_t)(f->slots + 1) * sizeof(val));
    for (int i = 0; i < f->slots; i++) c.now.slots[i] = nothing;
    for (int i = 0; i <= f->params; i++) {
        val v = nothing;
        const param *p = i < f->params ? &f->d->params.items[i] : NULL;
        const uint64_t whose = p ? 1ull << bit_of(i) : BY_THIS;
        if (p && whole_kind(p->type)) {
            v = whole_value(&c, p->type, whose);
            v.object = true;
            v.copy = p->mode == PARAM_READ && (f->d->kind == DECL_FUNCTION || f->d->kind == DECL_METHOD);
        } else if (f->own[i] >= 0) {
            v.object = s->places.items[f->own[i]]->settled;
            v.to = v.by = set_with(v.to, f->own[i]);
            v.whose = whose;
            v.copy = p && p->mode == PARAM_READ && v.object && !is_object(s, p->type);
        }
        c.now.slots[i] = v;
    }
    walk(&c, f->body);
    f->walking = false;
}

// What a field starts as, for every one made
static void walk_defaults(sharing *s, const decl *d)
{
    static decl none;
    code f = {.d = &none, .slots = 1, .result = -1};
    int own[1] = {-1}, task[1] = {-1};
    set puts[1] = {{0}};
    f.own = own;
    f.task = task;
    f.puts = puts;
    ctx c = {.s = s, .code = &f, .id = -2};
    c.now.slots = arena_alloc(2 * sizeof(val));
    for (int i = 0; i < d->fields.count; i++) {
        const field *x = &d->fields.items[i];
        if (!x->default_value || !holds(s, x->type)) continue;
        val v = value(&c, x->default_value, U_KEEP);
        if (v.object) stored(&c, &v, place_field(s, d, x), false, x->at);
    }
}

// How often its code runs: 0 now and then, 1 once a tick, 2 for each entity each tick, 3 in a loop of that
static void warm(const sharing *s, const int id, const int heat, const int depth)
{
    code *const f = s->codes.items[id];
    if (f->heat >= heat || depth > 64) return;
    f->heat = heat;
    for (int i = 0; i < f->calls.count; i++) {
        warm(s, f->calls.items[i].code, f->calls.items[i].looped ? 3 : heat, depth + 1);
    }
}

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

static bool put_place(const sharing *s, sb *out, const int id, const str owner, const char *kind, const str name, const char *path, const loc at, bool any)
{
    const place *p = place_at(s, id);
    const type t = unwrapped(p->type);
    if (is_object(s, p->type)) {
        int heat = 0;
        bool changes = false;
        for (int i = 0; i < p->touches.count; i++) {
            const touch *one = &p->touches.items[i];
            const int warmth = one->code < 0 ? 0 : s->codes.items[one->code]->heat;
            const int here = warmth && one->looped ? 3 : warmth;
            if (here > heat) heat = here;
            changes = true;
        }
        const source *src = diag_source(at.file);
        sb_printf(out, "%s\n{\"of\":", any ? "," : "");
        put_text(out, owner);
        sb_printf(out, ",\"kind\":\"%s\",\"name\":", kind);
        put_text(out, name);
        sb_printf(out, ",\"path\":\"%s\",\"type\":\"%s\",\"holds\":\"%s\",\"line\":%d,\"package\":%s,\"twice\":%s,\"touched\":%s,\"heat\":%d,", path,
                  type_name(t), holder(t) ? "holder" : "struct", at.line, src && src->package ? "true" : "false", p->twice ? "true" : "false",
                  changes ? "true" : "false", heat);
        put_reasons(out, p);
        sb_put(out, "}");
        any = true;
    }
    if (holder(t) && holds((sharing *)s, inside_type(t)) && strlen(path) < 32) {
        const int in = p->inside >= 0 ? p->inside : place_inside((sharing *)s, id);
        sb deeper = {0};
        sb_printf(&deeper, "%s[]", path);
        return put_place(s, out, in, owner, kind, name, deeper.data, at, any);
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
        any = put_place(s, out, place_field(s, d, f), d->part_of ? d->part_of->name : d->name, kind, f->name, "", f->at, any);
    }
    return any;
}

static bool with_fields(const decl *d)
{
    return !d->builtin && !d->query_row
        && (d->kind == DECL_COMPONENT || d->kind == DECL_SINGLETON || d->kind == DECL_STRUCT || d->kind == DECL_EVENT || d->kind == DECL_INPUT);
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
            if (name.len == len && memcmp(name.ptr, names, (size_t)len) == 0) table_put(&s->plain, d, 1);
        }
        names = end ? end + 1 : NULL;
    }
}

void settle_sharing(program *prog)
{
    sharing all = {.prog = prog}, *const s = &all;
    diag_phase(NULL);
    read_plain(s, prog, prog->sharing->values);
    for (int i = 0; i < prog->maps.count; i++) if (prog->maps.items[i]->entry) table_put(&s->entries, prog->maps.items[i]->entry, i);
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        if (d->kind == DECL_FUNCTION || d->kind == DECL_SYSTEM) add_code(s, d, d->body, NULL);
        if (d->kind == DECL_INPUT) {
            add_code(s, d, d->body, "Sample");
            add_code(s, d, d->sanitize, "Sanitize");
            add_code(s, d, d->extrapolate, "Extrapolate");
        }
        for (int k = 0; k < d->methods.count; k++) {
            const decl *m = d->methods.items[k];
            add_code(s, m, m->body, NULL);
            if (m->placement_method) add_code(s, m->placement_method, m->placement_method->body, NULL);
        }
    }
    for (int i = 0; i < s->codes.count; i++) {
        counting n = {s, s->codes.items[i], i};
        each_in_stmt(n.f->body, &(each_in){find_handed, count_local, &n});
    }
    do {
        s->round++;
        s->changed = false;
        for (int i = 0; i < prog->decls.count; i++) if (with_fields(prog->decls.items[i])) walk_defaults(s, prog->decls.items[i]);
        for (int i = 0; i < s->codes.count; i++) if (s->codes.items[i]->walked != s->round) walk_code(s, i);
    } while (s->changed && s->round < 200);
    const int rounds = s->round;
    diag_phase("proving objects unshared");
    if (!prog->sharing->out) return;

    s->last = true;
    s->round++;
    for (int i = 0; i < s->codes.count; i++) if (s->codes.items[i]->walked != s->round) walk_code(s, i);
    for (int i = 0; i < s->codes.count; i++) {
        const decl *d = s->codes.items[i]->d;
        if (d->kind != DECL_SYSTEM || d->is_view || d->is_handler) continue;
        bool each = false;
        for (int k = 0; k < d->params.count; k++) each |= d->params.items[k].type.kind == TY_COMPONENT;
        warm(s, i, each ? 2 : 1, 0);
    }
    sb out = {0};
    sb_printf(&out, "{\"rounds\":%d,\"functions\":%d,\"places\":[", rounds, s->codes.count);
    bool any = false;
    for (int i = 0; i < prog->decls.count; i++) if (with_fields(prog->decls.items[i])) any = put_fields(s, &out, prog->decls.items[i], any);
    for (int i = 0; i < prog->local_parts.count; i++) any = put_fields(s, &out, prog->local_parts.items[i], any);
    sb_put(&out, "],\"locals\":[");
    any = false;
    for (int i = 0, count = s->places.count; i < count; i++) { // Lists and objects this code's own, and what's in them
        const place *p = s->places.items[i];
        if (p->kind != P_LOCAL || !p->settled || !p->has_own) continue;
        const stmt *l = p->of_ast;
        any = put_place(s, &out, i, s->codes.items[p->code]->d->name, "local", l->name, "", l->at, any);
    }
    sb_put(&out, "],\"plain\":[");
    any = false;
    for (int i = 0; i < s->places.count; i++) { // Plain values with two names in a call
        const place *p = s->places.items[i];
        if (p->settled || p->same != i || !p->twice || !p->reasons.count) continue;
        sb_printf(&out, "%s\n{\"name\":", any ? "," : "");
        put_text(&out, p->kind == P_FIELD ? p->owner->fields.items[p->field].name : str_from("parameter"));
        sb_put(&out, ",");
        put_reasons(&out, p);
        sb_put(&out, "}");
        any = true;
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
