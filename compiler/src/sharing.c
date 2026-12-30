#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sharing.h"

#include "find.h"
#include "lines_map.h"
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
    F_BESIDE,   // var x = early ? a : b; where `b` is kept twice: `x` can be a name for either
    F_UNKNOWN,  // Not a form this file knows
    F_COUNT,
} form;

static const char *const form_names[F_COUNT] = {
    "none", "place", "placed", "shifted", "back", "sent", "task", "fixed", "put-kept", "put-used", "changed", "waited", "copied",
    "through", "choice", "given", "call", "shallow", "beside", "unknown",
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
    int kin;           // Another one local, parameter or result is a name for as well, or itself: see `kin_of`
    int kin_game;      // ...of the one that stands for them, one that is the game's own, or -1
    bool handed;       // ...and whether some call hands the function an object kept twice there
    VEC(int) those;    // ...of the one that stands for them, all of them
    bool twice;        // Kept twice
    bool has_own;      // P_LOCAL: something is ever its own, and not a name for what's elsewhere
    bool altered;      // Its object is changed there, or by what has a name for it: not only while a local has it alone
    bool copied;       // Kept twice, and nobody can tell: its class is one nothing changes
    bool settled;      // An object, or holds one
    bool of_game, of_param, of_code; // Of any of `those`: its root is the game's own, a parameter, or a local and the like
    VEC(reason) reasons;
    VEC(reason) numbers; // A plain value that holds objects: calls that have two names for it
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
    bool copy;      // A copy of a value that holds them, or of an object, which reads them as they were
    bool given;     // A call gave it, or a list of copies: it can be read
    bool entry;     // A map's entry: `to` names the map
    bool value;     // A parameter that is only read, or a field of it: handed as a value, so what changes it by another name isn't in it
    bool early;     // An argument handed so, while those after it are worked out
    bool gone;      // What it names may have changed: the first use says so
    bool all_stale; // A copy the code has waited since
    form why;
    int made;       // Its own: the place that says what's in it, or -1
    const expr *path; // A name: the text it was read from, while that says the same place (`bag[i]`), or NULL
    set to;         // The places it names
    set by;         // Every place on the way: another object there ends it
    set put;        // A local's own object: where it has been put since
    set stale;      // A copy: what has changed since it was made
    set lent;       // A list of this code's own: the places whose objects it has copies of too
    const expr *lent_from; // ...all of one list's, each once: where that is
    const expr *lent_by;   // ...and the line that put them in
    set late;       // A name: where something else was put, or a list grew, since. Whether that's where it is may be the calls' to say
    set old;        // An argument that's a value: ...since it was one, for what the call reads in it
    uint64_t whose;
    uint64_t kept;  // Parameters a task has kept
    set via;        // A name: the locals it goes through, by slot. Only in the last round, as the next
    set since;      // ...and what has changed since the first of them was bound, not by itself
    int through;    // The one it was read from just now, by slot from 1 on
    bool dirty;     // A local's: something was changed through it, which isn't put back
    bool put_by;    // ...or its object went where it's a name for now
} val;

static const val nothing = {.made = -1};

typedef struct state {
    bool over;  // Nothing comes here
    val *slots; // The parameters, a method's own value, then the locals
} state;

typedef struct tie {
    int slot, with;
} tie;

// What a function does, for its calls
typedef struct effect {
    int route; // The bit of `whose`
    int place;
    int does;
} effect;
enum { READS = 1, EDITS = 2, REPLACES = 4, GROWS = 8, WITHIN = 16 }; // (GROWS is of what a list holds, which may move; WITHIN of what has the edited one in it)

// An object it takes out of what it was handed, and where that goes: a place, what it gives, or a local on the way
typedef struct going {
    int from, into;
} going;

// It uses `used`, which is in `in`, after something else was put into `put`, or that grew: the same place in some calls
typedef struct lateness {
    int in, put, used;
} lateness;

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
    VEC(int) locals;  // The place of each local, from slot params + 1
    int *task;        // The place each is kept in once it's a task's, or -1
    set *puts;        // Where it puts what it's handed
    VEC(lateness) late;
    val gives;
    bool returns;
    VEC(effect) effects;
    table effect_of;
    VEC(going) moves;
    bool waits;
    bool anything;    // It runs code nobody here knows
    int walked;       // The round it was last walked in
    bool walking;
    bool *follows;    // Which locals and parameters are changed as a name for a place, or read as one after it was changed
    VEC(tie) ties;    // ...and which do where another does
    VEC(called_from) calls;
    int heat;
} code;

typedef struct pending {
    val *v;
    struct pending *next;
} pending;

// What a line does to a local, or to a parameter
typedef struct turning {
    const void *line;
    int visit;
    int code, slot;
    loc at;
    int does; // A sharing_is, or a sharing_turn_kind from TURNS on
} turning;

enum { TURNS = 16 }; // Those of a sharing_turn_kind start here

typedef struct sharing {
    program *prog;
    VEC(place *) places;
    VEC(code *) codes;
    table code_of, fields, wholes, slots, made, fixed, holds, entries, plain, games, quiet, writer, heard, compared, elements;
    VEC(expr *) element;
    VEC(uint64_t) writes; // Of each function, by `writer`'s number
    lines_map **maps; // Of each file, where a front end lowered it
    bool *objects;    // ...and whether it says it's of a language with objects
    bool said;        // One of them does: the others are Purr, whose lists are values
    int files;
    bool lowered;     // One of them has
    bool changed;
    int round;
    bool last; // Everything is known: this round only notes who touches what, and what each line does to the locals
    VEC(turning) turns;
    table visits; // How often each line was gone through in it: what the last time found holds for all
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
    int editor; // What is changed is so through this local, by slot from 1 on
    const stmt *over; // The foreach whose body this is, no other loop between
    const void *line; // The one gone through
    const expr *emptied; // The next line puts something else where this says, or takes it out of there
    const expr *was_emptied; // ...of the line before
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
    p->of = p->inside = p->field = p->code = -1;
    p->same = p->root = p->kin = s->places.count;
    p->settled = holds(s, t);
    p->of_game = kind == P_FIELD || kind == P_WHOLE || kind == P_FIXED;
    p->of_param = kind == P_PARAM;
    p->of_code = !p->of_game && !p->of_param;
    p->kin_game = p->of_game ? s->places.count : -1;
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
    in->kin_game = in->of_game ? id : -1;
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

// Places that one name can be of. The name is a number of the store's or a place's own, never one or the other, so all of
// them keep their objects the same way
static int kin_of(const sharing *s, int id)
{
    id = first(s, id);
    while (s->places.items[id]->kin != id) id = s->places.items[id]->kin;
    return id;
}

static void make_kin(sharing *s, const int a, const int b)
{
    const int into = kin_of(s, a), from = kin_of(s, b);
    if (into == from) return;
    s->places.items[from]->kin = into;
    if (s->places.items[into]->kin_game < 0) s->places.items[into]->kin_game = s->places.items[from]->kin_game;
    s->places.items[into]->handed |= s->places.items[from]->handed;
    s->changed = true;
}

// Two places whose objects are kept the same way from here on, as a list went from one to the other
static void keep_alike(sharing *s, const int a, const int b)
{
    if (a < 0 || b < 0) return;
    const int into = first(s, a), from = first(s, b);
    if (into == from) return;
    place *const p = s->places.items[into], *const q = s->places.items[from];
    make_kin(s, into, from);
    if (kin_of(s, into) == from) { // The one that stands for `into` from here on stands for them
        q->kin = into;
        p->kin = into;
        if (p->kin_game < 0) p->kin_game = q->kin_game;
        p->handed |= q->handed;
    }
    q->same = into;
    s->changed = true;
    for (int i = 0; i < q->those.count; i++) vec_push(p->those, q->those.items[i]);
    p->twice |= q->twice;
    p->altered |= q->altered;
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

// A name for one of several objects is a name for each the same way, and reads what they hold the same way
static void names_alike(sharing *s, const set of)
{
    for (int i = 1; i < of.count; i++) {
        insides_alike(s, of.items[0], of.items[i]);
        if (is_object(s, s->places.items[of.items[0]]->type) && is_object(s, s->places.items[of.items[i]]->type)) make_kin(s, of.items[0], of.items[i]);
    }
}

// Once one place a name can be of is kept twice, all are
static void settle_kin(sharing *s)
{
    int *const of = arena_alloc((size_t)(s->places.count + 1) * sizeof *of);
    for (int i = 0; i < s->places.count; i++) of[i] = -1;
    for (int i = 0; i < s->places.count; i++) {
        const place *p = s->places.items[i];
        if (p->same == i && p->twice && is_object(s, p->type)) of[kin_of(s, i)] = i;
    }
    for (int i = 0; i < s->places.count; i++) {
        const place *p = s->places.items[i];
        if (p->same != i || p->twice || !is_object(s, p->type)) continue;
        const int by = of[kin_of(s, i)];
        if (by < 0) continue;
        reason why = s->places.items[by]->reasons.items[0];
        why.form = F_BESIDE;
        twice(s, i, why, 0);
    }
}

// Two objects of a type are told apart, or found alike
static void compared(sharing *s, const type of)
{
    const type t = unwrapped(of);
    if (t.kind == TY_STRUCT && t.decl) table_put(&s->compared, t.decl, 1);
}

// ---------------------------------------------------------------------------
// The code's state

static state state_copy(const ctx *c, const state of)
{
    state out = {.over = of.over, .slots = arena_alloc((size_t)(c->code->slots + 1) * sizeof(val))};
    memcpy(out.slots, of.slots, (size_t)c->code->slots * sizeof(val));
    return out;
}

static bool same_path(const expr *a, const expr *b);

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
    out.value |= b.value;
    out.early |= b.early;
    out.gone |= b.gone;
    out.all_stale |= b.all_stale;
    if (!a.gone && b.gone) out.why = b.why;
    if (out.made < 0) out.made = b.made;
    out.to = set_both(a.to, b.to);
    out.by = set_both(a.by, b.by);
    out.put = set_both(a.put, b.put);
    out.stale = set_both(a.stale, b.stale);
    out.late = set_both(a.late, b.late);
    out.lent = set_both(a.lent, b.lent);
    if (!a.lent.count) out.lent_from = b.lent_from, out.lent_by = b.lent_by;
    else if (b.lent.count && (a.lent_by != b.lent_by || !same_path(a.lent_from, b.lent_from))) out.lent_from = NULL;
    out.whose |= b.whose;
    out.kept |= b.kept;
    out.dirty |= b.dirty;
    out.put_by |= b.put_by;
    if (a.through != b.through) out.through = 0;
    out.via = set_both(a.via, b.via);
    out.since = set_both(a.since, b.since);
    // (Of one made here where the place had none, `bag[i] ?? Slot { }`, it is the place's)
    if (a.to.count && b.to.count) out.path = same_path(a.path, b.path) ? a.path : NULL;
    else out.path = a.to.count ? a.path : b.path;
    return out;
}

static bool val_same(const val a, const val b)
{
    return a.object == b.object && a.own == b.own && a.several == b.several && a.copy == b.copy && a.given == b.given && a.entry == b.entry && a.value == b.value
        && a.gone == b.gone && a.all_stale == b.all_stale && a.path == b.path && a.whose == b.whose && a.kept == b.kept && set_same(a.to, b.to)
        && set_same(a.by, b.by) && set_same(a.put, b.put) && set_same(a.stale, b.stale) && set_same(a.late, b.late)
        && a.dirty == b.dirty && a.put_by == b.put_by && set_same(a.via, b.via) && set_same(a.since, b.since) && set_same(a.lent, b.lent) && a.lent_from == b.lent_from && a.lent_by == b.lent_by;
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

// Noted for what compiles the line (sharing.h)
static void turns(const ctx *c, const int slot, const loc at, const int does)
{
    if (!c->s->last || slot < 0) return;
    const turning one = {c->line, table_get(&c->s->visits, c->line), c->id, slot, at, does};
    vec_push(c->s->turns, one);
}

static void turns_val(const ctx *c, const val *v, const loc at, const int does)
{
    if (v >= c->now.slots && v < c->now.slots + c->code->slots) turns(c, (int)(v - c->now.slots), at, does);
}

// Gone through once more: what it did before was with less known
static void visit(ctx *c, const void *s)
{
    c->line = s;
    if (c->s->last) table_put(&c->s->visits, s, table_get(&c->s->visits, s) + 1);
}

// Whether what's changed is so through that very local, whose copy would have it
static bool by_itself(const ctx *c, const val *v)
{
    return c->editor && (v->through == c->editor || v == &c->now.slots[c->editor - 1]);
}

typedef struct meeting {
    int place;
    uint64_t whose;
    form why;
} meeting;

static void now_late(ctx *c, val *v, const void *with)
{
    const meeting *m = with;
    if (v->object && v->to.count && may_meet(v->whose, m->whose)) v->late = set_with(v->late, first(c->s, m->place));
}

static void now_gone(ctx *c, val *v, const void *with)
{
    const meeting *m = with;
    if (!may_meet(v->whose, m->whose)) return;
    if (v->via.count && !by_itself(c, v)) v->since = set_with(v->since, m->place);
    if (v->copy || v->lent.count) v->stale = set_with(v->stale, m->place);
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
    if (!may_meet(v->whose, m->whose)) return;
    if (v->via.count && !by_itself(c, v)) v->since = set_with(v->since, m->place);
    if (v->copy || v->lent.count) v->stale = set_with(v->stale, m->place);
}

// It's edited where it is: one handed as a value before that is as it was
static void now_edited(ctx *c, val *v, const void *with)
{
    const meeting *m = with;
    if (!v->value && !v->early) return;
    if (!v->object || !v->to.count || !may_meet(v->whose, m->whose)) return;
    if (place_at(c->s, m->place)->kind == P_WHOLE) return; // (A number of the component's)
    v->late = set_with(v->late, first(c->s, m->place));
    // (One changed by its own name, or by another for it, is handed as the caller's: that is what `mut` is written for)
    if (!v->early && v->whose == m->whose) return;
    for (int i = 0; i < v->by.count && !v->gone; i++) {
        if (first(c->s, v->by.items[i]) != m->place) continue;
        v->gone = true;
        v->why = F_CALL;
    }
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
    if (whose & ~BY_OWN) place_at(c->s, id)->altered = true;
    note_effect(c, whose, id, EDITS);
    each_val(c, now_stale, &(meeting){first(c->s, id), whose, F_COPIED});
    each_val(c, now_edited, &(meeting){first(c->s, id), whose, F_CALL});
}

// An object in the place's own is edited
static void place_within(ctx *c, const uint64_t whose, const int id)
{
    if (holder(unwrapped(place_at(c->s, id)->type)) || place_at(c->s, id)->kind == P_WHOLE) return;
    note_effect(c, whose, id, WITHIN);
    each_val(c, now_edited, &(meeting){first(c->s, id), whose, F_CALL});
}

// What `v` names is edited
static void all_edited(ctx *c, const val *v)
{
    c->editor = v->through;
    for (int i = 0; i < v->to.count; i++) place_edited(c, v->whose, v->to.items[i]);
    for (int i = 0; i < v->by.count; i++) if (!set_has(v->to, v->by.items[i])) place_within(c, v->whose, v->by.items[i]);
    c->editor = 0;
}

static void place_replaced(ctx *c, const uint64_t whose, const int id)
{
    note_effect(c, whose, id, REPLACES);
    each_val(c, now_gone, &(meeting){first(c->s, id), whose, F_CHANGED});
    each_val(c, now_late, &(meeting){id, whose, F_CALL});
}

// A list has more in it: what it holds may be elsewhere now, which a name of this code's says again as it is used
static void place_grown(ctx *c, const uint64_t whose, const int id)
{
    if (id < 0) return;
    note_effect(c, whose, id, GROWS);
    each_val(c, now_late, &(meeting){id, whose, F_CALL});
}

static void hold(ctx *c, pending *p, val *v)
{
    p->v = v;
    p->next = c->waiting;
    c->waiting = p;
}

static void let_go(ctx *c) { c->waiting = c->waiting->next; }

// ---------------------------------------------------------------------------
// The text of a name
//
// `var s = bag[i];` names what `bag[i]` says, and a later `bag[i] = s;` or `bag.RemoveAt(i)` is of the same object for as
// long as the text says the same: nothing wrote what it reads, but for the object itself.

static const expr *bare(const expr *e)
{
    while (e && (e->kind == E_DEFAULTED || e->kind == E_TRY) && !e->copied) e = e->lhs;
    return e;
}

static bool quiet(const sharing *s, const decl *d);

// What a call of `d` runs: the one that replaced a virtual one. (A dispatch is written out as the cases it asks for)
static const decl *runs(const decl *d)
{
    while (d && d->replaced_by) d = d->replaced_by;
    return d;
}

// The fields a function and what it calls write, a bit for a name, and one for a type of list whose elements it writes
static uint64_t fields_written(const sharing *s, const decl *d)
{
    const int at = table_get(&s->writer, d);
    return at < 0 ? 0 : s->writes.items[at];
}

// Whether `e` says the same until something it reads is written: no code of the game's runs in it
static bool steady(const sharing *s, const expr *e)
{
    e = bare(e);
    if (!e) return true;
    if (e->copied || e->lambda) return false;
    switch (e->kind) {
    case E_INT: case E_FLOAT: case E_BOOL: case E_STRING: case E_THIS: case E_NAME: case E_HAS:
        return true;
    case E_MEMBER:
        return !e->property && (names_no_value(e->object) || steady(s, e->object));
    case E_INDEX: case E_BINARY: case E_UNARY:
        return !e->method && steady(s, e->kind == E_INDEX ? e->object : NULL) && steady(s, e->lhs) && steady(s, e->rhs);
    case E_CALL: case E_METHOD: {
        const bool ours = e->call == CALL_CONSTRUCT || e->call == CALL_BUILTIN || e->call == CALL_ENUM_COUNT
            || (e->call == CALL_WORLD && (str_eq_c(e->name, "Get") || str_eq_c(e->name, "Edit")) && !e->block)
            || (e->call == CALL_FUNCTION && !e->object && e->method && quiet(s, runs(e->method)) && !e->arg_mut && !e->arg_out);
        if (!ours || (e->object && !names_no_value(e->object) && !steady(s, e->object))) return false;
        for (int i = 0; i < e->args.count; i++) if (e->args.items[i]->is_out || !steady(s, e->args.items[i])) return false;
        return true;
    }
    default:
        return false;
    }
}

static bool same_path(const expr *a, const expr *b)
{
    a = bare(a), b = bare(b);
    if (a == b) return true;
    if (!a || !b || a->kind != b->kind) return false;
    switch (a->kind) {
    case E_INT: return a->int_value == b->int_value;
    case E_FLOAT: case E_STRING: return str_eq(a->text, b->text);
    case E_BOOL: return a->bool_value == b->bool_value;
    case E_THIS: return true;
    case E_NAME: return a->bind == b->bind && a->local == b->local && a->param == b->param && str_eq(a->name, b->name);
    case E_MEMBER: return str_eq(a->member, b->member) && same_path(a->object, b->object);
    case E_INDEX: return same_path(a->object, b->object) && same_path(a->lhs, b->lhs);
    case E_UNARY: return a->op == b->op && same_path(a->lhs, b->lhs);
    case E_BINARY: return a->op == b->op && same_path(a->lhs, b->lhs) && same_path(a->rhs, b->rhs);
    case E_CALL: case E_METHOD:
        if (a->call != b->call || a->method != b->method || !str_eq(a->name, b->name) || a->type_decl != b->type_decl) return false;
        if (a->args.count != b->args.count || !same_path(a->object, b->object)) return false;
        for (int i = 0; i < a->args.count; i++) if (!same_path(a->args.items[i], b->args.items[i])) return false;
        return true;
    default: return false;
    }
}

static uint32_t hash_name(uint32_t hash, const str name)
{
    for (int i = 0; i < name.len; i++) hash = (hash ^ (unsigned char)name.ptr[i]) * 16777619u;
    return hash;
}

static uint64_t bit_named(const str name) { return 1ull << (hash_name(2166136261u, name) % 40); }

// How many a list of the type has, and which: no list of another type is the same one
static uint64_t bit_of_lists(const type of)
{
    const type t = unwrapped(of);
    if (!holder(t)) return 0;
    const type in = unwrapped(inside_type(t));
    const uint32_t hash = (2166136261u ^ (uint32_t)(t.kind * 64 + in.kind)) * 16777619u;
    return 1ull << (40 + (in.decl ? hash_name(hash, in.decl->name) : hash) % 24);
}

// What is written: a local, a parameter, or fields by their bits
typedef struct written {
    const stmt *local;
    const param *param;
    uint64_t fields;
} written;

// Whether the text reads it. What the object itself is in (`in_key` false) is told by its places instead: a list that was
// put there has ended the name already
static bool reads_it(sharing *s, const expr *e, const written *w, const bool in_key)
{
    e = bare(e);
    if (!e) return false;
    switch (e->kind) {
    case E_NAME:
        if (e->bind == BIND_LOCAL) return e->local == w->local;
        if (e->bind == BIND_PARAM) return e->param == w->param;
        return e->bind == BIND_FIELD && (in_key || !holds(s, e->type)) && (w->fields & bit_named(e->name));
    case E_MEMBER:
        if (holder(unwrapped(e->object->type))) return (w->fields & bit_of_lists(e->object->type)) || reads_it(s, e->object, w, in_key); // list.count
        if ((in_key || !holds(s, e->type)) && (w->fields & bit_named(e->member))) return true;
        return reads_it(s, e->object, w, in_key);
    case E_INDEX:
        return (in_key && (w->fields & bit_of_lists(e->object->type))) || reads_it(s, e->object, w, in_key) || reads_it(s, e->lhs, w, true);
    default:
        break;
    }
    if (reads_it(s, e->object, w, true) || reads_it(s, e->lhs, w, true) || reads_it(s, e->rhs, w, true)) return true;
    for (int i = 0; i < e->args.count; i++) if (reads_it(s, e->args.items[i], w, true)) return true;
    return false;
}

static void now_written(ctx *c, val *v, const void *with)
{
    if (v->path && reads_it(c->s, v->path, with, false)) v->path = NULL;
    if (v->lent_from && reads_it(c->s, v->lent_from, with, false)) v->lent_from = NULL;
}

// What an assignment to `t`, or handing it by `mut`, writes
static written writes_of(const expr *t)
{
    written w = {0};
    t = bare(t);
    if (!t) return w;
    if (t->kind == E_NAME && t->bind == BIND_LOCAL) w.local = t->local;
    else if (t->kind == E_NAME && t->bind == BIND_PARAM) w.param = t->param;
    else if (t->kind == E_NAME) w.fields = bit_named(t->name);
    else if (t->kind == E_MEMBER) w.fields = bit_named(t->member);
    else w.fields = t->kind == E_INDEX && holder(unwrapped(t->object->type)) ? bit_of_lists(t->object->type) : ~0ull;
    w.fields |= bit_of_lists(t->type);
    if (whole_kind(unwrapped(t->type))) w.fields = ~0ull; // All its fields
    return w;
}

static void wrote(ctx *c, const written w)
{
    if (w.local || w.param || w.fields) each_val(c, now_written, &w);
}

static void wrote_there(ctx *c, const expr *t) { wrote(c, writes_of(t)); }

// Whether what a call writes of an argument is told by the fields its function writes: a component, handed as it is
static bool told_by_fields(const expr *arg, const decl *d) { return d && d->body && whole_kind(unwrapped(arg->type)); }

static expr *path_at(const expr *list, const expr *key, const type t)
{
    if (!list || !key) return NULL;
    expr *e = NEW(expr);
    e->kind = E_INDEX;
    e->object = (expr *)list;
    e->lhs = (expr *)key;
    e->type = t;
    return e;
}

// The text a value has its name from: its own, or that of the local it's read through
static const expr *path_of(const ctx *c, const expr *e)
{
    e = bare(e);
    if (!e || e->copied) return NULL;
    if (e->kind == E_COALESCE) return path_of(c, e->lhs);
    if (e->kind == E_NAME && e->bind == BIND_LOCAL && !e->local->query) {
        const int own = table_get(&c->s->slots, e->local);
        if (own < 0 || c->s->places.items[own]->code != c->id) return NULL;
        const val *slot = &c->now.slots[c->s->places.items[own]->index];
        return slot->gone ? NULL : slot->path;
    }
    if ((e->call == CALL_MAP || e->call == CALL_GRID) && str_eq_c(e->name, "Get") && e->args.count == 1) {
        return steady(c->s, e->object) && steady(c->s, e->args.items[0]) ? path_at(e->object, e->args.items[0], e->type) : NULL;
    }
    if (e->kind != E_NAME && e->kind != E_MEMBER && e->kind != E_INDEX) return NULL;
    return steady(c->s, e) ? e : NULL;
}

// ---------------------------------------------------------------------------
// Uses

// The text of a foreach's element: in the list it goes over, where no other text says
static const expr *element_of(sharing *s, const stmt *loop)
{
    const int at = table_get(&s->elements, loop);
    return at < 0 ? NULL : s->element.items[at];
}

static const expr *element_in(ctx *c, const stmt *loop)
{
    const expr *list = bare(loop->value);
    if (loop->kind != S_FOREACH || path_of(c, list) != list) return NULL;
    if (!element_of(c->s, loop)) {
        table_put(&c->s->elements, loop, c->s->element.count);
        vec_push(c->s->element, path_at(list, NEW(expr), inside_type(list->type)));
        c->s->element.items[c->s->element.count - 1]->lhs->kind = E_NULL;
    }
    return element_of(c->s, loop);
}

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

// Only what a parameter is handed says whether the two are one place
static void used_late(ctx *c, const int in, const int put, const int used)
{
    sharing *const s = c->s;
    const place *a = s->places.items[in], *b = s->places.items[put];
    const place_kind ka = s->places.items[a->root]->kind, kb = s->places.items[b->root]->kind;
    if ((ka != P_PARAM && !b->of_param) || first(s, in) == first(s, put)) return;
    if ((ka != P_PARAM && ka != P_FIELD) || (kb != P_PARAM && kb != P_FIELD && !b->of_param && !b->of_game)) return;
    for (int i = 0; i < c->code->late.count; i++) {
        const lateness *l = &c->code->late.items[i];
        if (l->in == in && l->put == put && l->used == used) return;
    }
    const lateness one = {in, put, used};
    vec_push(c->code->late, one);
    s->changed = true;
}

// `to` is changed, reached by way of `by`, which this code has itself: whether something else has it too. It was kept
// there before, it's what a copy has too, or another local names it
static void changed_elsewhere(ctx *c, const set by, const set to)
{
    sharing *const s = c->s;
    bool shared = false;
    for (int i = 0; i < by.count && !shared; i++) {
        const place_kind root = s->places.items[s->places.items[by.items[i]]->root]->kind;
        shared = root != P_FIELD && root != P_WHOLE && place_at(s, by.items[i])->twice;
        const int slot = slot_in(c, by.items[i]);
        for (int k = 0; slot >= 0 && k < c->code->slots && !shared; k++) shared = k != slot && c->now.slots[k].object && set_has(c->now.slots[k].by, by.items[i]);
    }
    for (int i = 0; shared && i < to.count; i++) place_at(s, to.items[i])->altered = true;
}

// A value is used: what it names is still there, and its object wasn't put away. Whether it was not so: another place
// that takes it now keeps what one has already
static void late_now(ctx *c, const val *v)
{
    for (int i = 0; i < v->by.count; i++) for (int k = 0; k < v->late.count; k++) for (int n = 0; n < v->to.count; n++) {
        used_late(c, v->by.items[i], v->late.items[k], v->to.items[n]);
    }
}

// Whether what's kept in `in` is the place `id`, or has it somewhere in it. Of what a parameter is handed only its type says
static bool there(sharing *s, const int in, const int id, table *seen)
{
    const place *p = place_at(s, in), *q = place_at(s, id);
    if (p == q || ((p->of_param || q->of_param) && unwrapped(p->type).decl == unwrapped(q->type).decl)) return true;
    if (table_get(seen, p) >= 0) return false;
    table_put(seen, p, 1);
    const type t = unwrapped(p->type);
    if (holder(t)) return p->inside >= 0 && there(s, p->inside, id, seen);
    for (int i = 0; t.decl && (t.kind == TY_STRUCT || whole_kind(t)) && i < t.decl->fields.count; i++) {
        if (holds(s, t.decl->fields.items[i].type) && there(s, place_field(s, t.decl, &t.decl->fields.items[i]), id, seen)) return true;
    }
    return false;
}

// Where the one local has to, so has each of those: the line moves what they are names for, not a copy of it
static void follows_with(ctx *c, const int slot, const set via)
{
    for (int i = 0; c->s->last && i < via.count; i++) {
        const tie one = {slot, via.items[i]};
        if (one.with != slot) vec_push(c->code->ties, one);
    }
}

// The local has to be the name it is, and so has each its name came by
static void follows(ctx *c, const int slot)
{
    c->code->follows[slot] = true;
    for (int i = 0; i < c->now.slots[slot].via.count; i++) c->code->follows[c->now.slots[slot].via.items[i]] = true;
}

// `v` is used. A local that names a place can be a plain copy, as of the line it was bound on, where that says the same:
// where what it names wasn't changed since, and what's changed through it is put back before anything else looks. (An
// object, or one in it: a number of the one and of the other are told apart by neither)
static void followed(ctx *c, const val *v, const use how)
{
    if (!c->s->last || !v->object || (v->entry && how == U_READ)) return; // (A map's entry, whose key says nothing of what's under it)
    for (int i = 0; i < c->code->slots; i++) { // Changed through that one, and not there yet
        const val *x = &c->now.slots[i];
        if (!x->dirty || v->through == i + 1 || c->code->follows[i] || !may_meet(v->whose, x->whose)) continue;
        for (int a = 0; a < v->to.count && !c->code->follows[i]; a++) for (int b = 0; b < x->to.count; b++) {
            table seen = {0}, around = {0};
            if (there(c->s, x->to.items[b], v->to.items[a], &seen) || (how == U_KEEP && there(c->s, v->to.items[a], x->to.items[b], &around))) follows(c, i);
        }
    }
    bool changed = false;
    for (int i = 0; v->via.count && i < v->to.count && !changed; i++) {
        for (int k = 0; k < v->since.count && !changed; k++) {
            table seen = {0};
            changed = there(c->s, v->to.items[i], v->since.items[k], &seen);
        }
    }
    changed |= how == U_KEEP && v->put_by; // It's in a second place then
    for (int i = 0; changed && i < v->via.count; i++) c->code->follows[v->via.items[i]] = true;
    for (int i = 0; how == U_EDIT && i < v->via.count; i++) if (!v->through || v->through == v->via.items[i] + 1) c->now.slots[v->via.items[i]].dirty = true;
}

// What was changed through it by now is there for whatever comes next
static void looked_at(ctx *c, const int slot)
{
    if (c->now.slots[slot].dirty) follows(c, slot);
    c->now.slots[slot].dirty = false;
}

static void all_looked_at(ctx *c)
{
    for (int i = 0; c->s->last && i < c->code->slots; i++) looked_at(c, i);
}

static bool used(ctx *c, val *v, const use how, const loc at)
{
    bool again = v->gone;
    followed(c, v, how);
    names_alike(c->s, v->to);
    late_now(c, v);
    if (v->copy && v->object) { // An object's copy, or in a copy, told as it was: what it's a copy of is still that
        bool changed = v->all_stale;
        for (int i = 0; i < v->stale.count && !changed; i++) for (int k = 0; k < v->to.count; k++) changed |= first(c->s, v->stale.items[i]) == first(c->s, v->to.items[k]);
        if (changed) all_twice(c->s, v->to, because(c, v->all_stale ? F_WAITED : F_COPIED, at));
    }
    if (v->gone) {
        all_twice(c->s, v->to, because(c, v->why, at));
        all_twice(c->s, v->put, because(c, v->why, at));
        v->gone = false;
    }
    // Whatever it's in was put away: the object is there now, and here still. (Where it was is kept so too: a call that
    // puts it somewhere can't say where that is)
    const reason kept = because(c, how == U_KEEP ? F_PUT_KEPT : F_PUT_USED, at);
    set put = v->put;
    if (put.count) all_twice(c->s, v->to, kept);
    for (int i = 0; i < v->by.count; i++) {
        const int slot = slot_in(c, v->by.items[i]);
        if (slot < 0 || !c->now.slots[slot].put.count) continue;
        put = set_both(put, c->now.slots[slot].put);
        twice(c->s, v->by.items[i], kept, 0);
    }
    all_twice(c->s, put, kept);
    if (how == U_EDIT) {
        for (int i = 0; put.count && i < v->to.count; i++) place_at(c->s, v->to.items[i])->altered = true;
        for (int i = 0; i < put.count; i++) place_at(c->s, put.items[i])->altered = true;
        changed_elsewhere(c, v->by, v->to);
        if (v->made >= 0 && place_at(c->s, v->made)->twice) place_at(c->s, v->made)->altered = true;
    }
    again |= put.count > 0;
    if (how == U_EDIT && v->several) {
        int places = 0; // (One, or what was made here where it had none, is that one's name)
        for (int i = 0; i < v->to.count; i++) places += slot_in(c, v->to.items[i]) < 0 || c->s->places.items[v->to.items[i]]->kind != P_LOCAL;
        if (places > 1) all_twice(c->s, v->to, because(c, F_CHOICE, at));
    }
    if (how == U_EDIT && v->copy && v->object) all_twice(c->s, v->to, because(c, v->given ? F_GIVEN : F_THROUGH, at));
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

// A list of this code's own goes where its objects can be reached from, or changed: those it has copies of are kept twice
static void lent_out(ctx *c, val *v, const loc at)
{
    sharing *const s = c->s;
    if (!v->lent.count) return;
    const reason why = because(c, F_PLACED, at);
    all_twice(s, v->lent, why);
    for (int i = 0; i < v->to.count; i++) if (holder(unwrapped(place_at(s, v->to.items[i])->type))) twice(s, place_inside(s, v->to.items[i]), why, 0);
    if (v->made >= 0) twice(s, place_inside(s, v->made), why, 0);
    v->lent = (set){0};
    v->lent_from = v->lent_by = NULL;
}

// Something whose form isn't known has it
static void unknown(ctx *c, val *v, const loc at)
{
    if (!v->object) return;
    lent_out(c, v, at);
    used(c, v, U_KEEP, at);
    all_twice(c->s, v->to, because(c, F_UNKNOWN, at));
    if (v->made >= 0) twice(c->s, v->made, because(c, F_UNKNOWN, at), 0);
    for (int i = 0; i < v->to.count; i++) place_at(c->s, v->to.items[i])->altered = true;
}

static bool inner_object(const ctx *c, const int id)
{
    const place_kind k = c->s->places.items[c->s->places.items[id]->root]->kind;
    return k == P_LOCAL || k == P_MADE || k == P_RESULT;
}

// An object leaves `from`, where nothing has it any more, for `into`: kept by several there, it still is here. Of what a
// parameter holds, that's the calls' to say
static void goes(ctx *c, const int from, const int into)
{
    sharing *const s = c->s;
    if (from < 0 || into < 0 || first(s, from) == first(s, into)) return;
    const place *p = place_at(s, from);
    for (int k = 0; p->twice && k < p->reasons.count; k++) twice(s, into, p->reasons.items[k], 0);
    const int count = c->code->moves.count;
    if (p->of_param) {
        for (int i = 0; i < count; i++) if (c->code->moves.items[i].from == from && c->code->moves.items[i].into == into) return;
        const going one = {from, into};
        vec_push(c->code->moves, one);
        s->changed = true;
    }
    for (int i = 0; i < count; i++) if (c->code->moves.items[i].into == from) goes(c, c->code->moves.items[i].from, into); // It came from there
}

typedef struct handing {
    int own, slot;
    loc at;
    const val *home;
    bool copied; // A plain value: the place has one of its own, with the same objects in it
} handing;

// What was the local's is the place's: other names for it, and for what's in it, are of there
static void now_handed(ctx *c, val *v, const void *with)
{
    const handing *h = with;
    if (!set_has(v->by, h->own)) return;
    if (v != &c->now.slots[h->slot] && !v->gone) turns_val(c, v, h->at, TURNS + SHARING_GOES);
    set to = {0}, by = {0};
    const bool named = set_has(v->to, h->own);
    for (int i = 0; i < v->to.count; i++) if (v->to.items[i] != h->own) to = set_with(to, v->to.items[i]);
    for (int i = 0; i < v->by.count; i++) if (v->by.items[i] != h->own) by = set_with(by, v->by.items[i]);
    v->to = named ? set_both(to, h->home->to) : to;
    v->by = set_both(by, h->home->by);
    v->whose |= h->home->whose;
    v->copy |= h->copied && v->object;
}

// The object of a local or a parameter has gone to the place `home` says: the local is a name for that from here on
static void handed_on(ctx *c, const int slot, const int own, const val *home, const bool surely, const loc at)
{
    turns(c, slot, at, TURNS + SHARING_PUTS);
    val n = nothing;
    n.object = true;
    n.to = home->to;
    n.by = home->by;
    n.whose = home->whose;
    n.path = home->path;
    n.several = home->several;
    n.copy = !is_object(c->s, c->s->places.items[own]->type);
    if (c->s->last) n.via = set_with(n.via, slot);
    n.put_by = true;
    if (surely) each_val(c, now_handed, &(handing){own, slot, at, home, n.copy});
    val *const v = &c->now.slots[slot];
    *v = surely ? n : val_join(*v, n);
}

typedef struct leaving {
    const expr *from;
    int into;
} leaving;

// A name for what has left for where this code can't say, in one of several or by a call: nothing may use it after
static void now_away(ctx *c, val *v, const void *with)
{
    (void)c;
    const leaving *l = with;
    if (!v->object || !v->path || !same_path(v->path, l->from)) return;
    v->put = set_with(v->put, l->into);
}

static void now_nowhere(ctx *c, val *v, const void *with)
{
    (void)c;
    const leaving *l = with;
    if (v->path && same_path(v->path, l->from)) v->path = NULL;
}

// Whether the place is of an event nothing in the match hears: it's for what the match shows, told as things are then
static bool only_shown(const sharing *s, const place *into)
{
    const place *root = s->places.items[into->root];
    return root->kind == P_FIELD && root->owner->kind == DECL_EVENT && table_get(&s->heard, root->owner) < 0;
}

// `v`'s object goes into the place `into`, which `home` says all of, if that's known
static void put_in(ctx *c, val *v, const int into, const bool shifted, const bool again, const val *home, const loc at)
{
    // The next line takes it out of where it is named
    const bool left = !again && c->emptied && v->path && v->to.count == 1 && !v->own && !v->copy && !v->several && !v->given && same_path(v->path, c->emptied);
    if (!v->object || into < 0) return;
    lent_out(c, v, at);
    sharing *const s = c->s;
    const place *target = s->places.items[into];
    if (only_shown(s, target)) {
        for (int i = 0; i < v->to.count; i++) goes(c, v->to.items[i], into);
        return;
    }
    if (again) twice(s, into, because(c, F_PUT_KEPT, at), 0);
    form how = target->kind == P_FIELD && target->owner->kind == DECL_EVENT ? F_SENT : target->kind == P_TASK ? F_TASK
        : inner_object(c, into) ? F_PLACED : F_PLACE;
    if (how == F_PLACE && v->to.count == 1 && first(s, v->to.items[0]) == first(s, into)) how = shifted ? F_SHIFTED : F_BACK;
    for (int i = 0; i < v->to.count; i++) {
        const int from = v->to.items[i];
        const place *p = s->places.items[from];
        if ((p->kind == P_LOCAL || p->kind == P_PARAM) && p->code == c->id) { // Handed on: nothing may use it after, as itself
            val *const slot = &c->now.slots[p->index];
            follows_with(c, p->index, v->via);
            if (home && !v->given) handed_on(c, p->index, from, home, v->to.count == 1 && !v->several && home->to.count == 1, at);
            else slot->put = set_with(slot->put, into);
            if (p->kind == P_PARAM) {
                const set puts = set_with(c->code->puts[p->index], into);
                if (puts.count != c->code->puts[p->index].count) s->changed = true;
                c->code->puts[p->index] = puts;
            }
            goes(c, from, into);
        } else if (left) { // Taken out of there at once
            goes(c, from, into);
            if (!home || home->to.count != 1) each_val(c, now_away, &(leaving){c->emptied, into});
        } else {
            const reason why = because(c, p->kind == P_FIXED ? F_FIXED : how, at);
            twice(s, from, why, 0);
            twice(s, into, why, 0);
        }
        insides_alike(s, into, from);
    }
    if (v->own && v->made >= 0) {
        goes(c, v->made, into);
        insides_alike(s, into, v->made);
    }
}

static void stored(ctx *c, val *v, const int into, const loc at)
{
    if (!v->object || into < 0) return;
    put_in(c, v, into, false, used(c, v, U_KEEP, at), NULL, at);
}

typedef struct taking {
    int from, own;
    uint64_t whose;
} taking;

static void now_taken(ctx *c, val *v, const void *with)
{
    const taking *t = with;
    if (!may_meet(v->whose, t->whose)) return;
    for (int i = 0; i < v->lent.count; i++) if (first(c->s, v->lent.items[i]) == t->from) v->lent = set_with(v->lent, t->own);
    bool named = false;
    for (int i = 0; i < v->to.count; i++) named |= first(c->s, v->to.items[i]) == t->from;
    if (!named) return;
    v->to = set_with(v->to, t->own); // (Which it may be: its end is this one's too)
    v->by = set_with(v->by, t->own);
    v->whose |= BY_OWN;
}

// What `path` says is about to be taken out of there, or something else put there: the local that names it has it alone
static void taken_out(ctx *c, const expr *path, const loc at)
{
    sharing *const s = c->s;
    if (!path) return;
    int own = -1; // The last one declared
    for (int i = 0; i < c->code->locals.count; i++) {
        const place *p = s->places.items[c->code->locals.items[i]];
        const val *v = &c->now.slots[p->index];
        if (!v->object || v->own || v->gone || v->copy || v->several || v->to.count != 1 || !v->path || !same_path(v->path, path)) continue;
        const loc made = ((const stmt *)p->of_ast)->at, last = own < 0 ? (loc){0} : ((const stmt *)s->places.items[own]->of_ast)->at;
        if (own < 0 || made.line > last.line || (made.line == last.line && made.col > last.col)) own = c->code->locals.items[i];
    }
    if (own < 0) return;
    val *const v = &c->now.slots[s->places.items[own]->index];
    const int from = v->to.items[0];
    followed(c, v, U_READ);
    const taking t = {first(s, from), own, v->whose};
    val had = nothing;
    had.object = had.own = true;
    *v = had;
    turns_val(c, v, at, TURNS + SHARING_TAKES);
    each_val(c, now_taken, &t);
    s->places.items[own]->has_own = true;
    goes(c, from, own);
    insides_alike(s, own, from);
}

typedef struct moving {
    const expr *from;
    const val *home;
    loc at;
    set via; // What the line has it through
} moving;

static void now_moved(ctx *c, val *v, const void *with)
{
    const moving *m = with;
    if (!v->object || v->own || v->gone || v->several || v->to.count != 1 || !v->path || !same_path(v->path, m->from)) return;
    v->to = m->home->to;
    v->by = m->home->by;
    v->whose = m->home->whose;
    v->path = m->home->path;
    v->dirty = false;
    if (v >= c->now.slots && v < c->now.slots + c->code->slots) follows_with(c, (int)(v - c->now.slots), m->via);
    turns_val(c, v, m->at, TURNS + SHARING_GOES);
}

// Ticks go by: only what's this code's own, or its task's, is as it was
static void waited(ctx *c, val *v, const void *with)
{
    (void)with;
    if (v->copy || v->lent.count) v->all_stale = true;
    if (v >= c->now.slots && v < c->now.slots + c->code->slots) looked_at(c, (int)(v - c->now.slots));
    for (int i = 0; i < v->to.count; i++) {
        const place *p = place_at(c->s, v->to.items[i]), *root = c->s->places.items[c->s->places.items[v->to.items[i]]->root];
        if (p->kind == P_WHOLE || whole_kind(p->type) || (!p->of_game && !p->of_param)) continue;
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
    if (!v.own) lent_out(c, &v, at);
    if (own >= 0) {
        if (v.object) names_alike(s, set_with(v.to, own)); // One name for all it ever is
        // Another name for what the local held is all that's left of it
        each_val(c, now_put, &(moved){own, c->now.slots[slot].put});
        each_val(c, now_gone, &(meeting){first(s, own), BY_OWN, F_CHANGED});
        const written w = {.local = s->places.items[own]->of_ast};
        wrote(c, w);
        if (v.path && reads_it(s, v.path, &w, false)) v.path = NULL;
    }
    if (!v.object) v = nothing;
    if (!v.to.count) v.path = NULL;
    looked_at(c, slot);
    for (const pending *p = s->last ? c->waiting : NULL; p; p = p->next) if (p->v->object && set_has(p->v->via, slot)) follows(c, slot); // (A foreach goes on over the one it had)
    if (v.own && own >= 0) {
        s->places.items[own]->has_own = true;
        if (v.made >= 0) {
            goes(c, v.made, own);
            insides_alike(s, own, v.made);
        }
    }
    v.made = -1;
    v.early = false;
    v.given &= v.object && is_object(s, t) && !v.entry; // (No line says where it is: a copy, to be read)
    v.put = (set){0};
    if (v.given || (v.to.count && !v.entry && !is_object(s, t))) v.copy = true;
    if (!v.copy && !v.lent.count) v.stale = (set){0};
    if (v.copy) followed(c, &v, U_KEEP);
    v.through = 0;
    v.dirty = false;
    if (v.copy || !v.to.count) v.via = v.since = (set){0};
    follows_with(c, slot, v.via);
    if (s->last && v.to.count && !v.copy) v.via = set_with(v.via, slot);
    c->now.slots[slot] = v;
    if (v.object) turns(c, slot, at, v.copy ? SHARING_COPY : !v.own ? SHARING_NAME : v.to.count ? SHARING_EITHER : SHARING_OWN);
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
    if (own >= 0) names_alike(c->s, set_with(v.to, own));
    v.through = slot + 1;
    used(c, &v, how, at);
    c->now.slots[slot].gone = false;
    v.put = (set){0};
    if (v.copy && own >= 0 && c->s->places.items[own]->kind == P_LOCAL) { // What's in the copy is named by the local that has it
        v.by = set_with(v.by, own);
        v.whose |= BY_OWN;
    }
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
    v.path = NULL;
    v.put = (set){0};
    for (int i = 0; i < o.to.count; i++) place_read(c, o.whose, o.to.items[i]);
    if (whole_kind(f->type)) { // A query's row: the component
        const val w = whole_value(c, f->type, o.whose);
        return w;
    }
    const int id = place_field(s, owner.decl, f);
    if (o.own) v.whose |= BY_OWN;
    if (how == U_EDIT && id >= 0 && o.made >= 0 && place_at(s, o.made)->twice) place_at(s, id)->altered = true;
    if (how == U_EDIT) changed_elsewhere(c, o.by, o.to);
    if (id < 0 || !holds(s, f->type)) {
        if (id >= 0 && !holds(s, f->type) && s->places.items[id]->index == -2) place_read(c, v.whose, id); // Handed by `mut` somewhere
        v.object = false;
        return v;
    }
    v.object = true;
    v.several = v.given = v.entry = v.early = false;
    v.to = set_with((set){0}, id);
    v.by = set_with(o.by, id);
    if (v.copy) {
        bool changed = o.all_stale;
        for (int i = 0; i < o.stale.count && !changed; i++) changed = first(s, o.stale.items[i]) == first(s, id);
        if (changed) twice(s, id, because(c, o.all_stale ? F_WAITED : F_COPIED, at), 0);
        if (how == U_EDIT) twice(s, id, because(c, F_THROUGH, at), 0);
    }
    place_read(c, v.whose, id);
    if (v.value) late_now(c, &v);
    if (how == U_EDIT) changed_elsewhere(c, v.by, v.to);
    followed(c, &v, how);
    return v;
}

// What the list, map or grid `o` holds
static val inside_value(ctx *c, const val o, const use how, const loc at)
{
    sharing *const s = c->s;
    val v = o;
    v.own = v.entry = v.early = false; // (A value's elements are the list's own until one is written, which may give that a list of its own)
    v.made = -1;
    v.path = NULL;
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
    if (o.lent.count) {
        v.to = set_both(v.to, o.lent);
        v.copy = v.given = true;
        v.lent = (set){0};
        v.lent_from = v.lent_by = NULL;
    }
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
    if (v.value) late_now(c, &v);
    if (how == U_EDIT) changed_elsewhere(c, v.by, v.to);
    followed(c, &v, how);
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

// `list`, this code's own, gets what `in` names too, to read. `from`: the list that all of it is in, where that's known
static void lends(ctx *c, val *list, const val in, const int inside, const expr *from, const expr *by)
{
    sharing *const s = c->s;
    const bool same = !list->lent_by || (list->lent_by == by && same_path(list->lent_from, from));
    list->lent_from = same ? from : NULL;
    list->lent_by = by;
    list->lent = set_both(list->lent, in.to);
    list->whose |= in.whose;
    list->stale = set_both(list->stale, in.stale);
    list->all_stale |= in.all_stale;
    for (int i = 0; i < in.to.count; i++) {
        goes(c, in.to.items[i], inside);
        insides_alike(s, inside, in.to.items[i]);
    }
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
    lent_out(c, &v, e->at);
    const type t = unwrapped(e->type);
    const reason why = because(c, F_SHALLOW, e->at);
    used(c, &v, U_READ, e->at);
    followed(c, &v, U_KEEP);
    const int made = made_place(c, e, e->type);
    if (holder(t)) {
        const val in = inside_value(c, v, U_READ, e->at);
        val out = own_value(c, e->type, made);
        if (!in.object) return out;
        const expr *from = path_of(c, e);
        lends(c, &out, in, place_inside(s, made), from, e);
        return out;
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
            else self = c->now.slots[c->code->params].object ? c->now.slots[c->code->params]
                : whole_value(c, (type){owner->kind == DECL_SINGLETON ? TY_SINGLETON : owner->kind == DECL_INPUT ? TY_INPUT : TY_COMPONENT, (decl *)owner}, BY_THIS);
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
                s->places.items[id]->of_ast = e->data_field;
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
        if (o.gone || o.late.count) used(c, &o, U_READ, e->at);
        if (!holder(unwrapped(e->object->type))) return nothing; // Text, a device's touches
        return inside_value(c, o, how, e->at);
    }
    case E_UNARY:
    case E_BINARY:
        if (e->method) return run(c, e, how);
        if ((e->op == T_EQ || e->op == T_NE) && e->lhs->kind != E_NULL && e->rhs->kind != E_NULL) compared(c->s, e->lhs->type);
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
        const expr *path = path_of(c, e->lhs);
        val v = value(c, e->lhs, U_READ);
        v.path = path;
        const int own = e->binding ? local_place(c, e->binding) : -1;
        if (own >= 0) bound(c, s->places.items[own]->index, own, v, e->binding->type, e->binding->at);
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
            if (kept) stored(c, &v, place_inside(s, made), e->args.items[i]->at);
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
            if (kept) stored(c, &v, place_field(s, of, f), in->value->at);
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
        all_edited(c, &v);
        wrote_there(c, e->lhs);
        return nothing;
    }
    case E_BLOCK: // (Its last value is one of the block's names)
        for (int i = 0; i < e->block->stmts.count; i++) walk(c, e->block->stmts.items[i]);
        if (e->lhs->kind == E_NAME && e->lhs->bind == BIND_LOCAL && e->lhs->local->typed && holds(s, e->type)) { // A list it made
            const int own = local_place(c, e->lhs->local);
            val v = own >= 0 ? c->now.slots[s->places.items[own]->index] : nothing;
            if (v.own && !v.to.count && !v.put.count) {
                c->now.slots[s->places.items[own]->index] = nothing;
                v.made = own;
                return v;
            }
        }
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

// Where one name in the function can be of two of its parameters', or of one's and a place of the game's, what a call hands
// it is kept the same way too. The function runs on objects kept twice in the places a call hands it such a one, and in all
// that goes through there
static void alike_given(ctx *c, const code *f, const handed h)
{
    sharing *const s = c->s;
    typedef struct one { int kin, place; } one;
    VEC(one) seen = {0};
    for (int i = 0; i <= f->params; i++) {
        int its = f->own[i];
        set mine = handed_places(&h.v[i]);
        for (; its >= 0 && mine.count; mine = insides_of(s, mine), its = place_at(s, its)->inside) {
            if (!is_object(s, s->places.items[its]->type)) continue;
            place *const all = s->places.items[kin_of(s, its)];
            names_alike(s, mine);
            if (all->kin_game >= 0) make_kin(s, mine.items[0], all->kin_game);
            for (int k = 0; k < seen.count; k++) if (seen.items[k].kin == kin_of(s, its)) make_kin(s, mine.items[0], seen.items[k].place);
            const one now = {kin_of(s, its), mine.items[0]};
            vec_push(seen, now);
            bool kept = s->places.items[kin_of(s, mine.items[0])]->handed;
            for (int k = 0; k < mine.count; k++) kept |= place_at(s, mine.items[k])->twice;
            if (kept && !all->handed) s->changed = all->handed = true;
        }
    }
}

static void of_its_numbers(place *p, const reason why)
{
    if (!p->numbers.count || p->numbers.items[p->numbers.count - 1].at.line != why.at.line) vec_push(p->numbers, why);
}

// Two of the call's ways to a plain value, handed by `mut`, one of which changes it
static void two_names(ctx *c, const code *f, const int fn, const handed h, const loc at)
{
    sharing *const s = c->s;
    typedef struct seen { int place; uint64_t any, edits; } seen;
    VEC(seen) all = {0};
    table where = {0};
    for (int i = 0; i < f->effects.count; i++) {
        const effect *e = &f->effects.items[i];
        if (is_object(s, place_at(s, e->place)->type)) continue;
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
                const bool oa = pa >= 0 && f->own[pa] >= 0 && !whole_kind(s->places.items[f->own[pa]]->type);
                const bool ob = pb >= 0 && f->own[pb] >= 0 && !whole_kind(s->places.items[f->own[pb]]->type);
                if (!oa && !ob) continue; // Components, one entity's or two: the front ends' to tell
                if ((va && va->own && !va->to.count) || (vb && vb->own && !vb->to.count)) continue;
                if (!may_meet(va ? va->whose : BY_WORLD, vb ? vb->whose : BY_WORLD)) continue;
                met = true;
            }
        }
        if (!met) continue;
        place *const p = s->places.items[one->place];
        const reason why = because(c, F_CALL, at);
        if (!p->settled) add_reason(s, p, why); // (Of one that holds objects these are about its numbers, and no more)
        else of_its_numbers(p, why);
    }
}

// A plain value in a list is part of the list: it's that which has another name
static int object_at(const sharing *s, int id)
{
    while (s->places.items[id]->kind == P_INSIDE && !is_object(s, s->places.items[id]->type)) id = s->places.items[id]->of;
    return id;
}

// What the call uses of what it was handed after something else was put there
static void late_uses(ctx *c, const code *f, const int fn, const handed h, const loc at)
{
    sharing *const s = c->s;
    for (int i = 0; i < f->late.count; i++) {
        const lateness l = f->late.items[i];
        const place *p = s->places.items[l.in];
        const set in = p->kind == P_PARAM ? h.v[p->index].by : theirs(c, fn, h, l.in), put = theirs(c, fn, h, l.put), used = theirs(c, fn, h, l.used);
        for (int a = 0; a < in.count; a++) for (int b = 0; b < put.count; b++) {
            const bool met = first(s, in.items[a]) == first(s, put.items[b]);
            for (int k = 0; k < used.count; k++) {
                const int on = object_at(s, used.items[k]);
                place *const q = place_at(s, on);
                if (!met) {
                    used_late(c, in.items[a], put.items[b], used.items[k]);
                    continue;
                }
                const int of = object_at(s, in.items[a]);
                if (of != in.items[a]) twice(s, of, because(c, F_CALL, at), 0);
                if (q->settled) {
                    twice(s, on, because(c, F_CALL, at), 0);
                    if (of == in.items[a] && place_at(s, of)->settled && p->kind != P_WHOLE) twice(s, in.items[a], because(c, F_CALL, at), 0); // (Or what's handed is a copy of it, with what it held)
                } else add_reason(s, q, because(c, F_CALL, at));
            }
        }
    }
}

// Whether it comes to where an argument is by any other way
static bool touches(ctx *c, const code *f, const int fn, const handed h, const int arg)
{
    for (int i = 0; i < f->effects.count; i++) {
        const effect *x = &f->effects.items[i];
        if (route_param(f, x->route) == arg) continue;
        const set at = theirs(c, fn, h, x->place);
        for (int a = 0; a < at.count; a++) for (int b = 0; b < h.v[arg].by.count; b++) if (first(c->s, at.items[a]) == first(c->s, h.v[arg].by.items[b])) return true;
    }
    return false;
}

// Whether the function changes what the argument names by it
static bool changes_by(const code *f, const int arg)
{
    for (int i = 0; i < f->effects.count; i++) if (f->effects.items[i].does & ~READS && route_param(f, f->effects.items[i].route) == arg) return true;
    return false;
}

// An element the function changes as its argument, and where that is by another way as well: `Hit(c, c.rows[i])`, which has
// a line `c.rows[0].n = 1;` beside `row.n += 1;`. Two names for one object, both of them written through, and the list may
// move what it holds meanwhile. (A field stays where it is, so both are written there: `state.Update(this)`)
static void changed_both_ways(ctx *c, const code *f, const int fn, const handed h, const loc at)
{
    for (int arg = 0; arg < h.count; arg++) {
        const val *v = &h.v[arg];
        bool element = false;
        for (int n = 0; n < v->by.count; n++) element |= c->s->places.items[v->by.items[n]]->kind == P_INSIDE;
        if (!v->object || !v->to.count || !element || !changes_by(f, arg)) continue;
        for (int i = 0; i < f->effects.count; i++) {
            const effect *x = &f->effects.items[i];
            if (!(x->does & ~READS) || route_param(f, x->route) == arg) continue;
            const set to = theirs(c, fn, h, x->place);
            for (int k = 0; k < to.count; k++) for (int n = 0; n < v->by.count; n++) {
                if (first(c->s, to.items[k]) == first(c->s, v->by.items[n])) all_twice(c->s, v->to, because(c, F_CALL, at));
            }
        }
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
    for (int i = 0; i < h.count; i++) lent_out(c, &h.v[i], e->at);
    if (f->anything) {
        all_looked_at(c);
        for (int i = 0; i < h.count; i++) unknown(c, &h.v[i], e->at);
        if (!c->code->anything) s->changed = c->code->anything = true;
    }
    for (int i = 0; i <= f->params; i++) if (f->own[i] >= 0) alike_at_call(c, fn, h, f->own[i], handed_places(&h.v[i]));
    alike_given(c, f, h);
    two_names(c, f, fn, h, e->at);
    late_uses(c, f, fn, h, e->at);
    changed_both_ways(c, f, fn, h, e->at);
    for (int i = 0; i <= f->params; i++) {
        const bool again = f->puts[i].count && h.v[i].object && used(c, &h.v[i], U_KEEP, e->at);
        if (c->emptied && (f->puts[i].count > 1 || f->waits || touches(c, f, fn, h, i))) h.v[i].path = NULL; // (Two places, or it sees both)
        for (int k = 0; k < f->puts[i].count; k++) {
            const set into = theirs(c, fn, h, f->puts[i].items[k]);
            for (int n = 0; n < into.count; n++) put_in(c, &h.v[i], into.items[n], false, again, NULL, e->at);
        }
        if (f->puts[i].count && h.v[i].path) each_val(c, now_nowhere, &(leaving){h.v[i].path, -1});
    }
    for (int i = 0; i < f->moves.count; i++) {
        const going *g = &f->moves.items[i];
        const place *to = s->places.items[g->into];
        const bool on_its_way = to->kind == P_LOCAL || to->kind == P_MADE; // (What's kept twice still is in the local that takes it)
        const set from = theirs(c, fn, h, g->from);
        const set into = on_its_way ? set_with((set){0}, g->into)
            : g->into == f->result ? set_with((set){0}, made_place(c, e, e->type)) : theirs(c, fn, h, g->into);
        for (int a = 0; a < from.count; a++) for (int b = 0; b < into.count; b++) goes(c, from.items[a], into.items[b]);
    }
    for (int i = 0; i < f->effects.count; i++) {
        const effect *x = &f->effects.items[i];
        const uint64_t whose = whose_is(f, h, 1ull << x->route);
        const set to = theirs(c, fn, h, x->place);
        const int through = route_param(f, x->route);
        c->editor = through >= 0 ? h.v[through].through : 0;
        val seen = {.object = true, .to = to, .whose = whose, .through = c->editor};
        followed(c, &seen, U_READ);
        if (x->does & READS && through >= 0 && h.v[through].old.count) { // Edited since it was handed
            const set late = seen.late = h.v[through].old;
            seen.by = set_both(h.v[through].by, to);
            late_now(c, &seen);
            for (int k = 0; k < to.count; k++) for (int n = 0; n < late.count; n++) {
                if (first(s, late.items[n]) == first(s, to.items[k])) twice(s, to.items[k], because(c, F_CALL, e->at), 0);
            }
        }
        if (x->does & READS && through >= 0 && h.v[through].copy) { // What's in the copy, changed since that was made
            const val *v = &h.v[through];
            for (int k = 0; k < to.count; k++) {
                bool changed = v->all_stale;
                for (int n = 0; n < v->stale.count && !changed; n++) changed = first(s, v->stale.items[n]) == first(s, to.items[k]);
                if (changed) twice(s, to.items[k], because(c, v->all_stale ? F_WAITED : F_COPIED, e->at), 0);
            }
        }
        if (x->does & (EDITS | REPLACES | GROWS) && through >= 0 && h.v[through].copy) all_twice(s, to, because(c, h.v[through].given ? F_GIVEN : F_THROUGH, e->at)); // (It's the copy that would change)
        for (int k = 0; k < to.count; k++) {
            if (x->does & READS) place_read(c, whose, to.items[k]);
            if (x->does & EDITS) place_edited(c, whose, to.items[k]);
            if (x->does & EDITS && through >= 0) changed_elsewhere(c, h.v[through].by, to);
            if (x->does & WITHIN) place_within(c, whose, to.items[k]);
            if (x->does & REPLACES) place_replaced(c, whose, to.items[k]);
            if (x->does & GROWS) place_grown(c, whose, to.items[k]);
        }
    }
    for (int i = 0; i < f->effects.count; i++) { // ...and what each argument is in
        const effect *x = &f->effects.items[i];
        const int through = route_param(f, x->route);
        if (!(x->does & ~READS) || through < 0) continue;
        const val *v = &h.v[through];
        c->editor = v->through;
        for (int k = 0; k < v->by.count; k++) if (!set_has(v->to, v->by.items[k])) place_within(c, v->whose, v->by.items[k]);
    }
    c->editor = 0;
    wrote(c, (written){.fields = f->anything ? ~0ull : fields_written(s, d)});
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

// What `v` names is changed by code nobody sees: itself, what's in it, and what's in a queue's own list
static void changed_there(ctx *c, const val v)
{
    sharing *const s = c->s;
    all_edited(c, &v);
    c->editor = v.through;
    for (int k = 0; k < v.to.count; k++) {
        const type t = unwrapped(place_at(s, v.to.items[k])->type);
        place_replaced(c, v.whose, v.to.items[k]);
        if (holder(t)) place_replaced(c, v.whose, place_inside(s, v.to.items[k]));
        for (int i = 0; t.kind == TY_STRUCT && t.decl && purrs_own(s, t.decl->at) && i < t.decl->fields.count; i++) {
            const int id = holds(s, t.decl->fields.items[i].type) ? place_field(s, t.decl, &t.decl->fields.items[i]) : -1;
            if (id < 0) continue;
            place_replaced(c, v.whose, id);
            if (place_inside(s, id) >= 0) place_replaced(c, v.whose, place_inside(s, id));
        }
    }
    c->editor = 0;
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

// An argument that's only read, worked out before those after it: what changed before is in what it hands
static void handed_early(val *v)
{
    v->early = true;
    if (v->value) return;
    v->old = v->late;
    v->late = (set){0};
}

// Where a local that's an `out` argument gets what it's given: at its own declaration, or at the argument
static loc made_at(const expr *a) { return a->out_local ? a->out_local->at : a->at; }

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
            if (own >= 0) bound(c, c->s->places.items[own]->index, own, own_value(c, made->type, -1), made->type, made_at(a));
            continue;
        }
        const val v = !changes ? value(c, a, U_READ) : holds(c->s, a->type) ? value(c, a, U_EDIT) : plain_place(c, a);
        if (!changes) followed(c, &v, U_KEEP);
        if (!changes) continue;
        if (v.object || a->kind != E_NAME || a->bind == BIND_PARAM) changed_there(c, v);
        wrote_there(c, a);
    }
}

static val call_routine(ctx *c, const expr *e, const decl *d, const use how)
{
    (void)how;
    d = runs(d);
    sharing *const s = c->s;
    const code *f = d ? code_named(s, d) : NULL;
    if (!f) {
        if (d && (d->is_extern || d->builtin || !d->body || quiet(s, d))) { // The engine's, C's or Purr's own: what it makes is nobody else's
            if (e->object && !names_no_value(e->object)) {
                const val o = value(c, e->object, d->is_mut_method ? U_EDIT : U_READ);
                if (d->is_mut_method) changed_there(c, o), wrote(c, (written){.fields = ~0ull});
            }
            wrote(c, (written){.fields = fields_written(s, d)});
            engine_args(c, e, d);
            return own_value(c, e->type, holds(s, e->type) ? made_place(c, e, e->type) : -1);
        }
        for (int i = 0; i < e->args.count; i++) {
            val v = value(c, e->args.items[i], U_KEEP);
            unknown(c, &v, e->args.items[i]->at);
        }
        if (!c->code->anything) s->changed = c->code->anything = true;
        all_looked_at(c);
        wrote(c, (written){.fields = ~0ull});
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
        if (!d->is_mut_method) handed_early(self);
        hold(c, &held[holding++], self);
    }
    for (int i = 0; i < d->params.count; i++) {
        const expr *a = operator ? (i < 2 ? two[i] : NULL) : i < e->args.count ? e->args.items[i] : NULL;
        const param *p = &d->params.items[i];
        const bool mut = p->mode == PARAM_MUT || p->is_out;
        if (!a) continue;
        if (a->out_local || (a->is_out && a->kind == E_NAME && a->bind == BIND_LOCAL)) continue; // Made below
        const expr *path = path_of(c, a);
        vals[i] = mut && !holds(s, p->type) ? plain_place(c, a) : value(c, a, mut ? U_EDIT : U_READ);
        vals[i].path = path;
        if (!mut) handed_early(&vals[i]);
        if (p->type.kind == TY_QUERY) vals[i].whose = BY_WORLD;
        hold(c, &held[holding++], &vals[i]);
    }
    while (holding--) let_go(c);
    for (int i = 0; i < count; i++) {
        const set before = vals[i].old, since = vals[i].late;
        vals[i].old = vals[i].value || vals[i].early ? since : (set){0};
        vals[i].late = set_both(before, since);
        vals[i].value = vals[i].early = false;
    }
    for (int i = 0; i < count; i++) if (vals[i].gone || vals[i].late.count) used(c, &vals[i], U_READ, e->at);
    const handed h = {vals, count};
    if (e->block) { // It runs this code's lines somewhere among its own
        for (int i = 0; i < count; i++) unknown(c, &vals[i], e->at);
    }
    for (int i = 0; i < d->params.count && !operator; i++) {
        const expr *a = i < e->args.count ? e->args.items[i] : NULL;
        const stmt *made = !a ? NULL : a->out_local ? a->out_local : a->is_out && a->kind == E_NAME && a->bind == BIND_LOCAL ? a->local : NULL;
        const int own = made ? local_place(c, made) : -1;
        if (own < 0) continue;
        bound(c, s->places.items[own]->index, own, own_value(c, made->type, -1), made->type, made_at(a));
        vals[i] = c->now.slots[s->places.items[own]->index];
        vals[i].own = false;
        vals[i].to = vals[i].by = set_with((set){0}, own);
        vals[i].whose = BY_OWN;
    }
    const val given = call_known(c, e, d, h);
    for (int i = 0; i < d->params.count && !operator && i < e->args.count; i++) {
        const expr *a = e->args.items[i];
        if ((d->params.items[i].mode == PARAM_MUT || d->params.items[i].is_out) && !told_by_fields(a, d)) wrote_there(c, a);
    }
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

// The rest of what's said of a place in `o`, once `home` has the place
static void home_of(val *home, const val o)
{
    home->by = set_both(o.by, home->to);
    home->whose = o.whose | (o.own ? BY_OWN : 0);
    home->own = home->copy = home->given = home->entry = home->gone = home->all_stale = false;
    home->several = home->to.count > 1;
    home->made = -1;
    home->path = NULL;
    home->put = home->stale = (set){0};
    home->kept = 0;
}

// `few.Add(one);` of a list of this code's own and an object that's in a place: it has a copy, to read. Whether it could
static bool lend_to(ctx *c, const expr *e, const val *o, const val *last)
{
    sharing *const s = c->s;
    if (e->object->bind != BIND_LOCAL || o->to.count != 1 || o->copy || !last->object || last->own || !last->to.count || last->entry) return false;
    const place *mine = s->places.items[o->to.items[0]];
    if (mine->kind != P_LOCAL || mine->code != c->id || local_place(c, e->object->local) != o->to.items[0]) return false;
    val *const list = &c->now.slots[mine->index];
    if (!list->own || list->to.count || !is_object(s, inside_type(mine->type))) return false;
    for (int i = 0; i < last->to.count; i++) if (slot_in(c, last->to.items[i]) >= 0) return false; // This code's own goes in itself
    if (last->path && c->emptied && same_path(last->path, c->emptied)) return false; // ...and so does what leaves where it was
    // Each of a list's once: the foreach that goes over it, and this line of it
    const expr *from = last->path && last->path->kind == E_INDEX && c->over && last->path == element_of(s, c->over) ? last->path->object : NULL;
    lends(c, list, *last, place_inside(s, o->to.items[0]), from, e);
    return true;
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
        const expr *path = kept ? path_of(c, a) : NULL;
        last = value(c, a, kept ? U_KEEP : U_READ);
        last.path = path;
    }
    let_go(c);
    if (!map && e->args.count && one_of(e->name, (const char *const[]){"Contains", "IndexOf", "Remove", NULL})) compared(s, e->args.items[0]->type);
    if (o.gone || o.late.count) used(c, &o, U_EDIT, e->at);
    const expr *where = steady(s, e->object) ? e->object : NULL;
    if (map && (str_eq_c(e->name, "Get") || str_eq_c(e->name, "TryGet"))) {
        val v = inside_value(c, o, how, e->at);
        if (str_eq_c(e->name, "Get")) return v;
        if (e->args.count && steady(s, e->args.items[0])) v.path = path_at(where, e->args.items[0], v.to.count ? place_at(s, v.to.items[0])->type : e->type);
        const expr *a = e->args.count > 1 ? e->args.items[1] : NULL;
        const stmt *made = !a ? NULL : a->out_local ? a->out_local : a->kind == E_NAME && a->bind == BIND_LOCAL ? a->local : NULL;
        const int own = made ? local_place(c, made) : -1;
        if (own >= 0) bound(c, s->places.items[own]->index, own, v, made->type, made_at(a));
        return nothing;
    }
    if (e->call == CALL_GRID && str_eq_c(e->name, "Copy")) return own_value(c, e->type, -1);
    const bool again = grow && last.object && used(c, &last, U_KEEP, e->at);
    if (!grow && where && e->args.count == 1 && (str_eq_c(e->name, "RemoveAt") || (map && str_eq_c(e->name, "Remove"))) && steady(s, e->args.items[0])) {
        taken_out(c, path_at(where, e->args.items[0], e->type), e->at);
    }
    if (!read) all_edited(c, &o);
    else followed(c, &o, U_KEEP);
    c->editor = o.through;
    for (int i = 0; i < o.to.count; i++) {
        if (read) {
            place_read(c, o.whose, o.to.items[i]);
            continue;
        }
        const int in = holder(unwrapped(place_at(s, o.to.items[i])->type)) ? place_inside(s, o.to.items[i]) : -1;
        if (in >= 0 && !(grow && str_eq_c(e->name, "Add"))) place_replaced(c, o.whose, in);
        else place_grown(c, o.whose, in);
    }
    c->editor = 0;
    if (!read) wrote(c, (written){.fields = bit_of_lists(e->object->type)});
    if (grow) {
        val home = o;
        home.to = insides_of(s, handed_places(&o));
        home_of(&home, o);
        const expr *const from = last.path;
        if (e->object->kind == E_NAME && !again && lend_to(c, e, &o, &last)) return nothing;
        const bool leaves = c->emptied && from && home.to.count == 1 && last.to.count == 1 && !last.own && same_path(from, c->emptied);
        for (int i = 0; i < home.to.count; i++) put_in(c, &last, home.to.items[i], false, again, &home, e->at);
        if (leaves) each_val(c, now_moved, &(moving){from, &home, e->at, last.via});
        else if (c->emptied && from && same_path(from, c->emptied)) each_val(c, now_nowhere, &(leaving){from, -1});
    }
    for (int i = 0; i < 2; i++) { // Sort's two elements, which its block compares
        const int own = e->compare[i] ? local_place(c, e->compare[i]) : -1;
        if (own >= 0) bound(c, s->places.items[own]->index, own, inside_value(c, o, U_READ, e->at), e->compare[i]->type, e->compare[i]->at);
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
        if (sets && i == 1 && whole_kind(of)) stored(c, &v, place_whole(s, of), e->at);
    }
    if (sets) wrote(c, (written){.fields = ~0ull});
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
        if (own >= 0) bound(c, s->places.items[own]->index, own, whole_value(c, made->type, BY_WORLD), made->type, made_at(a));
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
            if (v.object && whole_kind(unwrapped(a->type))) stored(c, &v, place_whole(s, unwrapped(a->type)), a->at);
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
        all_looked_at(c);
        wrote(c, (written){.fields = ~0ull});
        return own_value(c, e->type, -1);
    }
}

// ---------------------------------------------------------------------------
// Statements

static bool within(const stmt *s, const expr *e)
{
    const loc from = s->at, to = s->then_stmt ? s->then_stmt->end : s->at;
    if (e->at.file != from.file || to.line < from.line) return true; // (Not known)
    return (e->at.line > from.line || (e->at.line == from.line && e->at.col >= from.col)) && (e->at.line < to.line || (e->at.line == to.line && e->at.col <= to.col));
}

static void loop(ctx *c, const stmt *s, val *over, const int own)
{
    state left = {.over = true}, again = {.over = true};
    for (int i = 0; i < c->code->slots; i++) { // Gone over again: what one puts elsewhere a second time isn't there once
        if (c->now.slots[i].lent_by && s->kind == S_FOREACH && within(s, c->now.slots[i].lent_by)) c->now.slots[i].lent_from = NULL;
    }
    const expr *const element = over && s->kind == S_FOREACH ? element_in(c, s) : NULL;
    const stmt *const around = c->over;
    c->over = s->kind == S_FOREACH ? s : NULL;
    state head = state_copy(c, c->now);
    c->looped++;
    for (int round = 0; round < 64; round++) {
        c->now = state_copy(c, head);
        visit(c, &s->then_stmt); // (What it goes over is the statement's own)
        if (s->cond && s->kind != S_FOREACH) value(c, s->cond, U_READ);
        if (over) { // Its next element: what it goes over is still the same, and what's in it still where it was
            if (over->gone || over->late.count) used(c, over, U_READ, s->at);
        }
        state_join(c, &left, c->now);
        if (own >= 0) {
            val in = *over;
            in.entry = unwrapped(s->value->type).kind == TY_MAP;
            if (!in.entry) in = inside_value(c, *over, s->is_mut ? U_EDIT : U_READ, s->at);
            else in.object = true;
            if (!over->lent.count) in.given = false;
            in.path = in.to.count == 1 && !in.copy ? element : NULL;
            bound(c, c->s->places.items[own]->index, own, in, s->type, s->at);
        } else if (over) {
            wrote(c, (written){.local = s});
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
    c->over = around;
    c->now = left;
}

// `list[purr_kept0] = list[purr_at0];`, a line purrc writes (list_blocks.inc)
static bool moves_down(const stmt *s)
{
    const expr *to = bare(s->target), *from = bare(s->value);
    if (!to || !from || to->kind != E_INDEX || from->kind != E_INDEX || !same_path(to->object, from->object)) return false;
    const expr *a = to->lhs, *b = from->lhs;
    return a->kind == E_NAME && a->bind == BIND_LOCAL && a->local->typed && str_starts_with_c(a->name, "purr_") && b->kind == E_NAME
        && b->bind == BIND_LOCAL && b->local->typed && str_starts_with_c(b->name, "purr_");
}

// `deck = deck.Where(...);`: whether the list has what's in the one it takes the place of, each once, and nothing else has
// that one: then it's where they are from here on
static bool made_of(ctx *c, const val *v, const val home)
{
    sharing *const s = c->s;
    if (home.to.count != 1 || !home.path || !v->lent_from || !same_path(v->lent_from, home.path) || v->all_stale || v->several) return false;
    const place *list = place_at(s, home.to.items[0]);
    if (list->twice || !holder(unwrapped(list->type))) return false;
    const int inside = first(s, place_inside(s, home.to.items[0]));
    for (int i = 0; i < v->lent.count; i++) if (first(s, v->lent.items[i]) != inside) return false;
    for (int i = 0; i < v->stale.count; i++) if (!place_at(s, v->stale.items[i])->of_code || place_at(s, v->stale.items[i])->of_game) return false;
    for (int i = 0; i < v->to.count; i++) if (slot_in(c, v->to.items[i]) < 0 || s->places.items[v->to.items[i]]->kind != P_LOCAL) return false;
    for (int i = 0; i < c->code->slots; i++) { // A name for the old list, which that one has alone from here on
        const val *other = &c->now.slots[i];
        if (other->object && other->path && same_path(other->path, home.path)) return false;
        if (other->lent.count && !(v->to.count == 1 && slot_in(c, v->to.items[0]) == i)) return false;
    }
    return true;
}

// `v`, which was read from `from`, is put where `home` says
static void put_there(ctx *c, const stmt *s, val *v, val home, const expr *from)
{
    sharing *const all = c->s;
    if (v->lent.count && made_of(c, v, home)) {
        for (int i = 0; i < v->to.count; i++) c->now.slots[slot_in(c, v->to.items[i])].lent = (set){0};
        v->lent = (set){0};
    }
    const expr *const emptied = c->emptied;
    c->emptied = NULL;
    const bool again = v->object && used(c, v, U_KEEP, s->at);
    c->editor = home.through;
    // What it names in places, not what this code has itself
    set there = {0};
    for (int i = 0; i < v->to.count; i++) {
        if (all->places.items[v->to.items[i]]->kind != P_LOCAL || slot_in(c, v->to.items[i]) < 0) there = set_with(there, v->to.items[i]);
    }
    const bool one = !again && there.count == 1 && home.to.count == 1 && from && home.path;
    if (one && first(all, there.items[0]) == first(all, home.to.items[0]) && same_path(from, home.path) && !v->stale.count && !v->all_stale) {
        // Back where it came from: it never left. One made here where the place had none goes in
        // (`x.mods = x.mods;` puts nothing of `x` back)
        if (v->through && bare(s->value)->kind == E_NAME) c->now.slots[v->through - 1].dirty = false;
        if (!v->own && v->to.count == 1) return;
        set mine = {0};
        for (int i = 0; i < v->to.count; i++) if (!set_has(there, v->to.items[i])) mine = set_with(mine, v->to.items[i]);
        v->to = mine;
        v->several = mine.count > 1;
        place_replaced(c, home.whose, home.to.items[0]);
        put_in(c, v, home.to.items[0], false, false, &home, s->at);
        return;
    }
    if (one && emptied && v->to.count == 1 && !v->own && !v->copy && !v->several && !v->given && same_path(from, emptied)) {
        // What it left is filled, or gone, before anything looks: it went from one place to the other
        const int into = home.to.items[0], was = there.items[0];
        taken_out(c, home.path, s->at);
        place_replaced(c, home.whose, into);
        goes(c, was, into);
        insides_alike(all, into, was);
        each_val(c, now_moved, &(moving){from, &home, s->at, v->via});
        return;
    }
    if (one && moves_down(s)) { // RemoveAll's, of an element that stays: where it was is filled in turn, or cut off
        place_replaced(c, home.whose, home.to.items[0]);
        return;
    }
    taken_out(c, home.path, s->at);
    const bool shifted = s->target && bare(s->target)->kind == E_INDEX && s->value->kind == E_INDEX;
    for (int i = 0; i < home.to.count; i++) place_replaced(c, home.whose, home.to.items[i]);
    for (int i = 0; i < home.to.count; i++) put_in(c, v, home.to.items[i], shifted, again, &home, s->at);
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
    const expr *const from = path_of(c, s->value);
    if (whole && t->kind == E_NAME && t->bind == BIND_LOCAL && !t->local->query) {
        val v = value(c, s->value, U_READ);
        const int own = local_place(c, t->local);
        v.path = from;
        if (own >= 0) bound(c, all->places.items[own]->index, own, v, t->local->type, s->at);
        else wrote_there(c, t);
        return;
    }
    if (whole && t->kind == E_NAME && t->bind == BIND_PARAM && !t->param->edit) {
        for (int i = 0; i < c->code->params; i++) {
            if (&c->code->d->params.items[i] != t->param) continue;
            const int own = c->code->own[i];
            val v = value(c, s->value, U_KEEP);
            wrote_there(c, t);
            if (whole_kind(t->param->type)) {
                stored(c, &v, place_whole(all, t->param->type), s->at);
                const decl *d = t->param->type.decl;
                for (int k = 0; k < d->fields.count; k++) {
                    if (holds(all, d->fields.items[k].type)) place_replaced(c, 1ull << bit_of(i), place_field(all, d, &d->fields.items[k]));
                }
            } else if (own >= 0) {
                if (v.to.count && set_has(v.to, own)) { // The parameter's own, put back in it
                    twice(all, own, because(c, F_BACK, s->at), 0);
                    return;
                }
                stored(c, &v, own, s->at);
                place_replaced(c, 1ull << bit_of(i), own);
                val *const slot = &c->now.slots[i];
                slot->put = (set){0};
                slot->gone = false;
            }
            return;
        }
        wrote_there(c, t);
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
        if (o.gone && all->last && !is_object(all, t->object->type)) {
            // `rows[0].mods = Next();`, a plain row, where that gives `rows` another list: C# writes to the old one's
            for (int i = 0; i < o.to.count; i++) of_its_numbers(place_at(all, o.to.items[i]), because(c, F_CHANGED, s->at));
        }
        if (o.gone || o.late.count) used(c, &o, U_EDIT, s->at);
        all_edited(c, &o);
        wrote_there(c, t);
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
        val home = o;
        home.to = into;
        home_of(&home, o);
        home.path = steady(all, t) ? t : NULL;
        if (kept) {
            if (o.copy) all_twice(all, into, because(c, F_THROUGH, s->at));
            put_there(c, s, &v, home, from);
            c->editor = 0;
            return;
        }
        c->editor = o.through;
        for (int i = 0; i < into.count; i++) {
            const place *p2 = all->places.items[into.items[i]];
            if (p2->settled || p2->kind == P_INSIDE || p2->index == -2) place_replaced(c, home.whose, into.items[i]);
        }
        c->editor = 0;
        return;
    }
    const val into = value(c, t, U_EDIT);
    const bool kept = whole && t->kind == E_NAME && t->bind == BIND_FIELD && t->field && holds(all, t->type);
    val v = value(c, s->value, kept ? U_KEEP : U_READ);
    wrote_there(c, t);
    if (kept) {
        val home = into;
        home_of(&home, into);
        home.path = t;
        const int self = c->code->own[c->code->params];
        if (self >= 0) place_edited(c, BY_THIS, self); // The object it's a field of has another
        all_edited(c, &into);
        put_there(c, s, &v, home, from);
        c->editor = 0;
        return;
    }
    c->editor = into.through;
    for (int i = 0; i < into.to.count; i++) {
        if (v.object) unknown(c, &v, s->at);
        place_edited(c, into.whose, into.to.items[i]);
        if (whole && into.object) place_replaced(c, into.whose, into.to.items[i]);
    }
    c->editor = 0;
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
    lent_out(c, &v, s->at);
    followed(c, &v, U_KEEP);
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
            goes(c, v.to.items[i], f->result);
            insides_alike(all, f->result, v.to.items[i]);
        } else {
            out.to = set_with(out.to, v.to.items[i]);
            insides_alike(all, f->result, v.to.items[i]);
        }
    }
    if (out.to.count) names_alike(all, set_with(out.to, f->result));
    if (out.to.count) out.by = v.by;
    else out.whose = 0;
    if (v.own && v.made >= 0) {
        goes(c, v.made, f->result);
        insides_alike(all, f->result, v.made);
    }
    const val before = f->gives, after = f->returns ? val_join(before, out) : out;
    if (!f->returns || !val_same(before, after)) all->changed = true;
    f->returns = true;
    f->gives = after;
}

// `if (at >= 0) bag.RemoveAt(at);`, as `bag.Remove(one)` is written: the line in it. Where `bag[at]` was read before, there is one
static const stmt *surely(const stmt *s)
{
    if (s->kind != S_IF || s->else_stmt) return NULL;
    const expr *test = s->cond;
    const stmt *one = s->then_stmt;
    if (one && one->kind == S_BLOCK && one->stmts.count == 1) one = one->stmts.items[0];
    if (!one || one->kind != S_EXPR || one->value->call != CALL_LIST || !str_eq_c(one->value->name, "RemoveAt") || one->value->args.count != 1) return NULL;
    if (test->kind != E_BINARY || test->op != T_GE || test->rhs->kind != E_INT || test->rhs->int_value != 0) return NULL;
    return same_path(test->lhs, one->value->args.items[0]) ? one : NULL;
}

// Whether `next` puts something of this code's own where `from` says, or takes what's there out
static bool empties(const ctx *c, const stmt *next, const expr *from)
{
    if (next->kind == S_ASSIGN && next->op == T_ASSIGN && !next->property_set && !next->operator_decl && same_path(next->target, from)) {
        const expr *v = next->value;
        return v->kind == E_DEFAULT || v->kind == E_NULL || (v->kind == E_NAME && v->bind == BIND_LOCAL && !v->copied)
            || (v->kind == E_LIST && !v->args.count) || (v->kind == E_LITERAL && !v->inits.count);
    }
    if (next->kind == S_IF) next = surely(next);
    const expr *e = next && next->kind == S_EXPR ? next->value : NULL;
    if (!e || (e->call != CALL_LIST && e->call != CALL_MAP) || e->args.count != 1 || from->kind != E_INDEX) return false;
    if (!str_eq_c(e->name, e->call == CALL_MAP ? "Remove" : "RemoveAt") || !steady(c->s, e->object)) return false;
    return same_path(e->object, from->object) && same_path(e->args.items[0], from->lhs);
}

// The names a block declared are gone with it
static void left(ctx *c, const stmt *block)
{
    if (block->end.file != block->at.file || block->end.line < block->at.line || c->now.over) return;
    for (int i = 0; i < c->code->locals.count; i++) {
        const place *p = c->s->places.items[c->code->locals.items[i]];
        const loc at = ((const stmt *)p->of_ast)->at;
        const bool after = at.line > block->at.line || (at.line == block->at.line && at.col > block->at.col);
        const bool before = at.line < block->end.line || (at.line == block->end.line && at.col < block->end.col);
        if (at.file != block->at.file || !after || !before) continue;
        if (c->s->last) looked_at(c, p->index);
        c->now.slots[p->index] = nothing;
    }
}

// Whether a local names `list[at]`, or did until its object was put elsewhere
static bool named_at(const ctx *c, const expr *list, const expr *at)
{
    const expr where = {.kind = E_INDEX, .object = (expr *)list, .lhs = (expr *)at};
    if (c->was_emptied && same_path(c->was_emptied, &where)) return true;
    for (int i = 0; i < c->code->locals.count; i++) {
        const val *v = &c->now.slots[c->s->places.items[c->code->locals.items[i]]->index];
        if (v->object && !v->gone && v->path && same_path(v->path, &where)) return true;
    }
    return false;
}

static void walk(ctx *c, const stmt *s)
{
    if (!s || c->now.over) return;
    sharing *const all = c->s;
    visit(c, s);
    switch (s->kind) {
    case S_BLOCK:
        for (int i = 0; i < s->stmts.count; i++) {
            const stmt *one = s->stmts.items[i];
            c->was_emptied = c->emptied;
            c->emptied = NULL;
            const stmt *next = i + 1 < s->stmts.count ? s->stmts.items[i + 1] : NULL;
            const expr *call = one->kind == S_EXPR ? one->value : NULL;
            if (next && one->kind == S_ASSIGN && one->op == T_ASSIGN) {
                const expr *from = path_of(c, one->value);
                if (from && empties(c, next, from)) c->emptied = from;
            }
            for (int k = 0; next && call && (call->call == CALL_LIST || call->call == CALL_FUNCTION || call->call == CALL_METHOD) && k < call->args.count; k++) {
                const expr *from = path_of(c, call->args.items[k]);
                if (from && !c->emptied && empties(c, next, from)) c->emptied = from;
            }
            walk(c, one);
        }
        c->emptied = NULL;
        left(c, s);
        return;
    case S_EXPR:
        value(c, s->value, U_READ);
        return;
    case S_VAR: {
        const int own = local_place(c, s);
        const expr *path = s->value ? path_of(c, s->value) : NULL;
        val v = s->value ? value(c, s->value, U_READ) : own_value(c, s->type, -1);
        v.path = path;
        if (own >= 0) bound(c, all->places.items[own]->index, own, v, s->type, s->at);
        else wrote(c, (written){.local = s});
        return;
    }
    case S_ASSIGN:
        assign(c, s);
        return;
    case S_IF: {
        const stmt *sure = surely(s);
        if (sure && steady(all, sure->value->object) && named_at(c, sure->value->object, sure->value->args.items[0])) {
            walk(c, sure);
            return;
        }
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
        all_looked_at(c);
        c->now.over = true;
        return;
    case S_FAIL:
        value(c, s->value, U_READ);
        all_looked_at(c);
        c->now.over = true;
        return;
    }
}

// ---------------------------------------------------------------------------
// Purr's own code
//
// A package's functions and the helpers a front end writes are Purr, whose lists are values: what they are handed is
// read on the spot or, by `mut`, changed where it is, and what they give is nobody else's. The engine's do the same. That
// holds for as long as no object of the game's comes by, whose second name would be the game's too: then the function is
// gone through as the game's own code is.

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

// What takes an object out of what it's handed, or moves what's in there. That each is still in one place then can't be
// seen from its lines, so it is said here
static bool takes_out(const decl *d)
{
    static const char *const names[] = {"MapTake", "QueueTryDequeue", "ListRemoveRange", NULL}, *const methods[] = {"Queue.Dequeue", "Stack.Pop", NULL};
    const str name = d->generic_of ? d->generic_of->name : d->name;
    if (!d->owner) {
        for (int i = 0; names[i]; i++) if (str_eq_c(name, names[i])) return true;
        return false;
    }
    const str of = d->owner->generic_of ? d->owner->generic_of->name : d->owner->name;
    for (int i = 0; methods[i]; i++) {
        const char *const dot = strchr(methods[i], '.');
        if (of.len == dot - methods[i] && memcmp(of.ptr, methods[i], (size_t)of.len) == 0 && str_eq_c(name, dot + 1)) return true;
    }
    return false;
}

// Lists in lists, whose own elements a call would have to say more of
static bool holds_deep(sharing *s, const type of)
{
    const type t = unwrapped(of);
    return holder(t) && holds(s, inside_type(t)) && holder(unwrapped(inside_type(t))) && holds(s, inside_type(inside_type(t)));
}

static bool quiet(const sharing *s, const decl *d) { return table_get(&s->quiet, d) == 1; }

// Finds the functions of Purr's own that nothing of the game's goes through
static void find_quiet(sharing *s, const program *prog)
{
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        for (int k = -1; k < d->methods.count; k++) {
            const decl *f = k < 0 ? d : d->methods.items[k];
            for (int p = 0; f->body && p < f->params.count; p++) {
                if (f->params.items[p].type.kind == TY_EVENT) table_put(&s->heard, f->params.items[p].type.decl, 1);
            }
        }
    }
    typedef struct one { const decl *d; hears h; bool out; } one;
    VEC(one) all = {0};
    for (int i = 0; s->lowered && i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        for (int k = -1; k < d->methods.count; k++) {
            const decl *f = k < 0 ? d : d->methods.items[k];
            if (!f->body || (k < 0 && f->kind != DECL_FUNCTION && f->kind != DECL_SYSTEM) || !purrs_own(s, f->at)) continue;
            one n = {f, {.s = s}, false};
            bool deep = false;
            for (int p = 0; p < f->params.count; p++) {
                const type t = f->params.items[p].type;
                n.h.game |= t.kind == TY_ACTION || (t.decl && t.decl->callable) || holds_games(s, t);
                deep |= holds_deep(s, t);
            }
            n.h.game |= holds_games(s, f->return_type) || (f->owner && holds_games(s, (type){f->owner->kind == DECL_STRUCT ? TY_STRUCT : TY_COMPONENT, (decl *)f->owner}));
            if (takes_out(f) && !deep) {
                table_put(&s->quiet, f, 1);
                continue;
            }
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

typedef struct writing {
    uint64_t fields;
    VEC(const decl *) calls;
} writing;

static void writes_expr(const expr *e, void *with)
{
    writing *const w = with;
    if (e->kind == E_STEP) w->fields |= writes_of(e->lhs).fields;
    if (e->method) vec_push(w->calls, runs(e->method));
    if (e->property && e->property->get) vec_push(w->calls, runs(e->property->get));
    if (e->kind != E_CALL && e->kind != E_METHOD) return;
    for (int i = 0; i < e->args.count; i++) {
        const param *p = e->method && i < e->method->params.count ? &e->method->params.items[i] : NULL;
        if (told_by_fields(e->args.items[i], e->method)) continue;
        if (e->args.items[i]->is_out || (i < 32 && (e->arg_mut >> i & 1u)) || (p && (p->mode == PARAM_MUT || p->is_out))) w->fields |= writes_of(e->args.items[i]).fields;
    }
    static const char *const reads[] = {"Contains", "IndexOf", "Has", "Get", "TryGet", "Copy", "Decode", "ToBytes", NULL};
    if ((e->call == CALL_LIST || e->call == CALL_MAP || e->call == CALL_GRID) && !one_of(e->name, reads)) w->fields |= e->object ? bit_of_lists(e->object->type) : ~0ull;
    if (e->call == CALL_NONE || (e->call == CALL_WORLD && !str_eq_c(e->name, "Get") && !str_eq_c(e->name, "Has"))) w->fields = ~0ull;
}

static void writes_stmt(const stmt *s, void *with)
{
    writing *const w = with;
    if (s->kind == S_ASSIGN) w->fields |= s->property_set || s->operator_decl ? ~0ull : writes_of(s->target).fields;
}

static void find_writes(sharing *s, const program *prog)
{
    VEC(writing) all = {0};
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        for (int k = -1; k < d->methods.count; k++) {
            const decl *f = k < 0 ? d : d->methods.items[k];
            if (!f->body) continue;
            writing w = {0};
            each_in_stmt(f->body, &(each_in){writes_expr, writes_stmt, &w});
            table_put(&s->writer, f, all.count);
            vec_push(all, w);
            vec_push(s->writes, w.fields);
        }
    }
    for (bool again = true; again;) {
        again = false;
        for (int i = 0; i < all.count; i++) {
            uint64_t now = s->writes.items[i];
            for (int k = 0; k < all.items[i].calls.count; k++) now |= fields_written(s, all.items[i].calls.items[k]);
            again |= now != s->writes.items[i];
            s->writes.items[i] = now;
        }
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
    vec_push(n->f->locals, id);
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

// A component as a value, which nobody's entity has yet
static bool by_value(const decl *d, const param *p)
{
    return p && p->type.kind == TY_COMPONENT && p->mode == PARAM_READ && !p->is_out && !p->edit && !p->given && !p->itself
        && (d->kind == DECL_FUNCTION || d->kind == DECL_METHOD);
}

static void add_code(sharing *s, const decl *d, const stmt *body, const char *part)
{
    if (!body || quiet(s, d)) return;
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
        // (A component handed as a value is one of the caller's making, as a struct is)
        if (whole_kind(t) ? !by_value(d, p) || !holds(s, t) : !holds(s, t) && !plain) continue;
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
            if (f->own[i] >= 0) v.to = v.by = set_with((set){0}, f->own[i]);
            v.object = true;
            v.copy = p->mode == PARAM_READ && !p->given && !p->itself && (f->d->kind == DECL_FUNCTION || f->d->kind == DECL_METHOD);
        } else if (f->own[i] >= 0) {
            v.object = s->places.items[f->own[i]]->settled;
            v.to = v.by = set_with(v.to, f->own[i]);
            v.whose = whose;
            v.copy = p && p->mode == PARAM_READ && v.object && !is_object(s, p->type);
        } else if (!p && f->d->kind == DECL_METHOD && f->d->owner && f->d->owner->kind != DECL_STRUCT && !f->d->is_operator) {
            v = whole_value(&c, (type){f->d->owner->kind == DECL_SINGLETON ? TY_SINGLETON : TY_COMPONENT, (decl *)f->d->owner}, whose);
        }
        const bool called = f->d->kind == DECL_FUNCTION || f->d->kind == DECL_METHOD;
        v.value = called && v.object && (p ? p->mode == PARAM_READ && !p->is_out : !f->d->is_mut_method);
        c.now.slots[i] = v;
    }
    walk(&c, f->body);
    if (!c.now.over) all_looked_at(&c);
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
        if (v.object) stored(&c, &v, place_field(s, d, x), x->at);
    }
}

// How often its code runs: 0 now and then, 1 once a tick, 2 for each entity each tick, 3 in a loop of that
// ---------------------------------------------------------------------------
// Classes nothing changes
//
// `current = waves[i];` where no code changes a wave once it's kept, nor asks whether two are the same one: a copy says
// all that a second name would. Such a class is a plain value, in every place and local there is.

static bool never_inside(sharing *s, const decl *d, table *seen);

// What's kept in the place, which is in an object of such a class: a copy of that has a copy of this
static bool never_there(sharing *s, const int id, table *seen)
{
    const place *p = place_at(s, id);
    const type t = unwrapped(p->type);
    if (p->twice && is_object(s, t)) return true; // (Or a name for what the store keeps)
    if (p->altered) return false;
    if (holder(t)) return !holds(s, inside_type(t)) || never_there(s, place_inside(s, id), seen);
    return t.kind != TY_STRUCT || !t.decl || never_inside(s, t.decl, seen);
}

static bool never_inside(sharing *s, const decl *d, table *seen)
{
    if (table_get(seen, d) >= 0) return true;
    table_put(seen, d, 1);
    for (int i = 0; i < d->fields.count; i++) {
        if (holds(s, d->fields.items[i].type) && !never_there(s, place_field(s, d, &d->fields.items[i]), seen)) return false;
    }
    return true;
}

static void find_unchanged(sharing *s, const program *prog, table *unchanged)
{
    table changed = {0};
    const int count = s->places.count;
    for (int i = 0; i < count; i++) {
        const type t = unwrapped(s->places.items[i]->type);
        const place *p = place_at(s, i); // (What a function does to what it's handed is said at its calls, of the caller's)
        if (t.kind == TY_STRUCT && t.decl && p->altered && (p->of_game || p->of_code)) table_put(&changed, t.decl, 1);
    }
    for (int i = 0; i < prog->maps.count; i++) compared(s, prog->maps.items[i]->fields.items[0].type);
    VEC(const decl *) still = {0};
    table known = {0};
    for (int i = 0; i < count; i++) {
        const type t = unwrapped(s->places.items[i]->type);
        if (!place_at(s, i)->twice || t.kind != TY_STRUCT || !is_object(s, t) || table_get(&known, t.decl) >= 0) continue;
        table_put(&known, t.decl, 1);
        table seen = {0};
        if (table_get(&changed, t.decl) < 0 && table_get(&s->compared, t.decl) < 0 && never_inside(s, t.decl, &seen)) {
            vec_push(still, t.decl);
            table_put(unchanged, t.decl, 1);
        }
    }
    for (int i = 0; i < count; i++) {
        place *const p = place_at(s, i);
        const type t = unwrapped(p->type);
        for (int k = 0; p->twice && t.kind == TY_STRUCT && k < still.count; k++) {
            if (still.items[k] != t.decl) continue;
            p->twice = false;
            p->copied = true;
        }
    }
}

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
        sb_printf(out, "%s\n{\"of\":", any ? "," : "");
        put_text(out, owner);
        sb_printf(out, ",\"kind\":\"%s\",\"name\":", kind);
        put_text(out, name);
        sb_printf(out, ",\"path\":\"%s\",\"type\":\"%s\",\"holds\":\"%s\",\"line\":%d,\"purrs\":%s,\"twice\":%s,\"copied\":%s,\"touched\":%s,\"heat\":%d,", path,
                  type_name(t), holder(t) ? "holder" : "struct", at.line, purrs_own(s, at) && !holds_games((sharing *)s, p->type) ? "true" : "false", p->twice ? "true" : "false", p->copied ? "true" : "false",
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

// ---------------------------------------------------------------------------
// What it found, for what compiles the game (sharing.h)
//
// By name and by place in the source: the game may be parsed and checked again before it's asked.

struct sharing_found {
    uint64_t *keys;
    int *values; // One of `whys`, from 1 on; a sharing_is; or the first of `turns`, and how many above that
    int count, room;
    bool kept;
    VEC(sharing_why) whys;
    VEC(sharing_turn) turns;
};

enum { TURN_ROOM = 1 << 24 }; // `values` of a line's turns: the first below it, how many above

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
        if (p->twice && is_object(s, p->type)) {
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
        if (holds(s, x->type) && !whole_kind(x->type)) found_place(s, f, key_of('f', d, x->at, x->name), place_field(s, d, x));
    }
}

static int place_of_slot(const code *f, const sharing *s, const int slot)
{
    if (slot <= f->params) return f->own[slot];
    for (int i = 0; i < f->locals.count; i++) if (s->places.items[f->locals.items[i]]->index == slot) return f->locals.items[i];
    return -1;
}

static sharing_turn turn_of(const sharing *s, const turning *t)
{
    const code *f = s->codes.items[t->code];
    sharing_turn one = {.kind = t->does < TURNS ? SHARING_TAKES : (sharing_turn_kind)(t->does - TURNS), .name = str_from("this")};
    if (t->slot < f->params) {
        one.local = f->d->params.items[t->slot].at;
        one.name = f->d->params.items[t->slot].name;
    } else if (t->slot > f->params) {
        const stmt *l = s->places.items[place_of_slot(f, s, t->slot)]->of_ast;
        one.local = l->at;
        one.name = l->name;
    }
    return one;
}

static uint64_t key_of_binding(const decl *code, const loc local, const str name, const loc at)
{
    return key_at(key_of('b', code, local, name), at);
}

static int by_line(const void *a, const void *b)
{
    const turning *x = a, *y = b;
    if (x->code != y->code) return x->code < y->code ? -1 : 1;
    if (x->at.file != y->at.file) return x->at.file < y->at.file ? -1 : 1;
    if (x->at.line != y->at.line) return x->at.line < y->at.line ? -1 : 1;
    if (x->at.col != y->at.col) return x->at.col < y->at.col ? -1 : 1;
    if (x->does != y->does) return x->does < y->does ? -1 : 1; // (As sharing_turn_kind has them)
    return x->slot - y->slot;
}

// What the last time each line was gone through said of it, and of a local that's no name anyone needs, nothing but how it
// starts. Of a class nothing changes every name is a copy, which can't be told from it
static void found_lines(sharing *s, sharing_found *f, const table *unchanged)
{
    VEC(turning) all = {0};
    for (int i = 0; i < s->turns.count; i++) {
        turning t = s->turns.items[i];
        if (t.visit != table_get(&s->visits, t.line) || (t.does >= TURNS && !s->codes.items[t.code]->follows[t.slot])) continue;
        const type of = unwrapped(s->places.items[place_of_slot(s->codes.items[t.code], s, t.slot)]->type);
        if (of.decl && table_get(unchanged, of.decl) > 0) {
            if (t.does >= TURNS) continue;
            if (t.does != SHARING_OWN) t.does = SHARING_COPY;
        }
        vec_push(all, t);
    }
    if (all.count) qsort(all.items, (size_t)all.count, sizeof *all.items, by_line);
    s->turns.count = 0;
    for (int i = 0; i < all.count; i++) {
        const turning *t = &all.items[i], *was = s->turns.count ? &s->turns.items[s->turns.count - 1] : NULL;
        if (was && by_line(t, was) == 0) continue;
        const decl *d = s->codes.items[t->code]->d;
        const sharing_turn one = turn_of(s, t);
        if (t->does < TURNS) {
            found_put(f, key_of_binding(d, one.local, one.name, t->at), t->does);
        } else {
            const uint64_t key = key_of('t', d, t->at, (str){0});
            const int had = found_get(f, key);
            if (f->turns.count < TURN_ROOM) {
                found_put(f, key, had ? had + TURN_ROOM : TURN_ROOM | f->turns.count);
                vec_push(f->turns, one);
            }
        }
        vec_push(s->turns, *t);
    }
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

bool sharing_param_follows(const sharing_found *found, const decl *code, const int index)
{
    return found_get(found, key_deep(key_of('q', code, code->at, code->name), index));
}

bool sharing_only_reads(const sharing_found *found, const decl *code, const int index)
{
    return found_get(found, key_deep(key_of('e', code, code->at, code->name), index));
}

sharing_is sharing_binds(const sharing_found *found, const decl *code, const stmt *local, const loc at)
{
    return (sharing_is)found_get(found, key_of_binding(code, local->at, local->name, at));
}

const sharing_turn *sharing_turns(const sharing_found *found, const decl *code, const loc at, int *count)
{
    const int turns = found_get(found, key_of('t', code, at, (str){0}));
    *count = turns / TURN_ROOM;
    return *count ? &found->turns.items[turns % TURN_ROOM] : NULL;
}

static const sharing_found *what_it_found(sharing *s, const program *prog, const table *unchanged)
{
    sharing_found *f = NEW(sharing_found);
    for (int i = 0; i < prog->decls.count; i++) if (with_fields(prog->decls.items[i])) found_fields(s, f, prog->decls.items[i]);
    for (int i = 0; i < prog->local_parts.count; i++) found_fields(s, f, prog->local_parts.items[i]);
    for (int i = 0, count = s->places.count; i < count; i++) {
        const place *p = s->places.items[i];
        if (!p->settled) continue;
        const code *in = p->kind == P_LOCAL || p->kind == P_PARAM || p->kind == P_RESULT ? s->codes.items[p->code] : NULL;
        if (p->kind == P_LOCAL) {
            const stmt *l = p->of_ast;
            const uint64_t follows = key_of('w', in->d, l->at, l->name);
            found_place(s, f, key_of('l', in->d, l->at, l->name), i);
            if (in->follows[p->index]) found_put(f, follows, 1);
        } else if (p->kind == P_PARAM || p->kind == P_RESULT) {
            found_place(s, f, key_deep(key_of('p', in->d, in->d->at, in->d->name), p->kind == P_RESULT ? -1 : p->index), i);
            if (p->kind == P_PARAM && in->follows[p->index]) found_put(f, key_deep(key_of('q', in->d, in->d->at, in->d->name), p->index), 1);
        } else if (p->kind == P_FIXED) {
            const loc at = p->owner ? p->owner->at : ((const field *)p->of_ast)->at;
            found_place(s, f, key_of('c', NULL, at, p->owner ? p->owner->name : ((const field *)p->of_ast)->name), i);
        }
    }
    for (int i = 0; i < s->codes.count; i++) {
        const code *const c = s->codes.items[i];
        for (int k = 0; !c->anything && k <= c->params; k++) {
            if (!changes_by(c, k)) found_put(f, key_deep(key_of('e', c->d, c->d->at, c->d->name), k), 1);
        }
    }
    found_lines(s, f, unchanged);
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
    find_writes(s, prog);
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
        settle_kin(s);
    } while (s->changed && s->round < 200);
    const int rounds = s->round;
    for (int i = 0; s->changed && i < s->places.count; i++) twice(s, i, (reason){F_UNKNOWN}, 0); // (Never seen: it only ever adds)
    s->last = true;
    s->round++;
    for (int i = 0; i < s->codes.count; i++) s->codes.items[i]->follows = arena_alloc((size_t)s->codes.items[i]->slots + 1);
    for (int i = 0; i < s->codes.count; i++) if (s->codes.items[i]->walked != s->round) walk_code(s, i);
    for (int i = 0; i < s->codes.count; i++) {
        code *const f = s->codes.items[i];
        for (bool more = f->ties.count > 0; more;) {
            more = false;
            for (int k = 0; k < f->ties.count; k++) {
                const tie one = f->ties.items[k];
                if (!f->follows[one.slot] || f->follows[one.with]) continue;
                f->follows[one.with] = more = true;
            }
        }
    }
    table unchanged = {0};
    find_unchanged(s, prog, &unchanged);
    prog->found = what_it_found(s, prog, &unchanged);
    diag_phase("proving objects unshared");
    if (!prog->sharing->out) {
        for (int i = 0; i < s->files; i++) lines_map_free(s->maps[i]);
        return;
    }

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
    sb_put(&out, "],\"params\":[");
    any = false;
    for (int i = 0, count = s->places.count; i < count; i++) {
        const place *p = s->places.items[i];
        const decl *d = p->kind == P_PARAM ? s->codes.items[p->code]->d : NULL;
        if (!d || !p->settled) continue;
        const bool own = p->index == s->codes.items[p->code]->params;
        any = put_place(s, &out, i, d->name, "parameter", own ? str_from("this") : d->params.items[p->index].name, "", own ? d->at : d->params.items[p->index].at, any);
    }
    sb_put(&out, "],\"plain\":[");
    any = false;
    for (int i = 0; i < s->places.count; i++) { // Plain values with two names in a call
        const place *p = s->places.items[i];
        if (p->same != i || (p->settled ? !p->numbers.count : !p->twice || !p->reasons.count)) continue;
        sb_printf(&out, "%s\n{\"name\":", any ? "," : "");
        const place *root = s->places.items[p->root];
        put_text(&out, root->kind == P_FIELD ? root->owner->fields.items[root->field].name : str_from("parameter"));
        sb_put(&out, ",");
        place only = *p;
        if (p->settled) memcpy(&only.reasons, &p->numbers, sizeof only.reasons);
        put_reasons(&out, &only);
        sb_put(&out, "}");
        any = true;
    }
    sb_put(&out, "],\"lines\":[");
    for (int i = 0; i < s->turns.count; i++) { // What each line does to the locals and parameters
        static const char *const bindings[] = {"plain", "own", "name", "copy", "either"}, *const turns_of[] = {"takes", "puts", "goes"};
        const turning *t = &s->turns.items[i];
        sb_printf(&out, "%s\n{\"does\":\"%s\",\"name\":", i ? "," : "", t->does < TURNS ? bindings[t->does] : turns_of[t->does - TURNS]);
        put_text(&out, turn_of(s, t).name);
        sb_put(&out, ",\"code\":");
        put_text(&out, s->codes.items[t->code]->d->name);
        sb_printf(&out, ",\"line\":%d,\"col\":%d,\"follows\":%s}", t->at.line, t->at.col, s->codes.items[t->code]->follows[t->slot] ? "true" : "false");
    }
    sb_put(&out, "]}\n");
    for (int i = 0; i < s->files; i++) lines_map_free(s->maps[i]);
    FILE *file = strcmp(prog->sharing->out, "-") == 0 ? stdout : fopen(prog->sharing->out, "wb");
    if (!file) {
        diag_error((loc){0}, "can't write '%s'", prog->sharing->out);
        return;
    }
    fwrite(out.data, 1, out.len, file);
    if (file != stdout) fclose(file);
}
