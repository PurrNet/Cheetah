// Uses of a reference nothing on their path tested (untested.h): the flow through each body, what a function's callers
// must have tested for it, and the words said of a use that wasn't.
//
// Every value an expression gives has a number here, and two reads of one place with nothing put in it between have
// the same one: a test is of a number, so it holds for every name of it. A place is a node of what names it (the first
// parameter's `target`; `next` of the Health that entity 7 has), made once, and a state keeps the number of each place
// something was put in, everything else having the number its place got first.
#include "untested.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host_words.h"
#include "objects.h"
#include "types.h"

// What is known of an entity: that it has the component `of`, that it is there (NULL), or that it is one the code is
// sure of, whatever is asked of it (SURE). LIKELY is no test: where it is missing the game says so, but it is there in
// most games (the object's own GetComponent<Collider>(), an element an engine's query wrote), so an editor has no hint.
// MET: an engine's own event or cast says it met it, so it is there with what the engine keeps of it
#define SURE ((const decl *)1)
#define LIKELY ((const decl *)2)
#define MET ((const decl *)3)
// SPAWNED: made by a Spawn of this tick. Where the Spawn is, the code is sure of it too (a front end refuses there what
// can't be yet); what a function of the developer's gives it to has an entity that is in the match once the tick ends
#define SPAWNED ((const decl *)4)
// ADDED: said to be of a class the code just gave it (`other.Add(Shield)`, then `Entity<Shield>(other)`), which it finds
// from there on (made.h)
#define ADDED ((const decl *)5)

typedef struct fact {
    int id;
    const decl *of;
} fact;

typedef enum step {
    ST_SELF,     // The value a method is of, whose fields it names bare
    ST_PARAM,    // A parameter: `aux` its index
    ST_LOCAL,    // A local: `key` its statement
    ST_HAS,      // The component `key` of entity `aux`
    ST_HAD,      // ...as the tick started
    ST_VALUE,    // What has the number `aux`, whatever it was read from
    ST_FIELD,    // `up`'s field, by its name's number `key`
    ST_ELEMENTS, // What is known of every element of the list `up`
    ST_ELEMENT,  // One: `key` the number its list's elements had, `aux` its index's
    ST_SAME,     // No place: a value that is the same each time it is worked out, by `key`, `aux` and what is above
} step;

typedef struct place_node {
    step kind;
    int up; // -1 for none
    int aux;
    uint64_t key;
    int first; // The number its value got first, or -1
} place_node;

typedef struct held {
    int place;
    int id;
} held;

typedef struct state {
    VEC(held) held;  // By place
    VEC(fact) facts; // By number, then by component
    bool dead;   // No path leads here
    bool waited; // After an await: what a caller tested was a tick ago
} state;

// What a value that is a bool says where it is true, or false
typedef struct truth {
    int id;
    bool when;
    fact says;
} truth;

// An entity a function's code uses and doesn't test, by how it is named from its parameters, and the component it uses:
// `bad` once some call of the function hands it one nothing tested (or, HANDED_LIKELY, one that is only likely there: said
// where it isn't, with no hint). Kept across bodies, so by malloc.
typedef enum handed { HANDED_TESTED, HANDED_LIKELY, HANDED_UNTESTED } handed;

typedef struct need {
    char *place;
    const decl *of;
    handed bad;
} need;

typedef enum given_kind { GIVES_NEVER, GIVES_SURE, GIVES_SPAWNED, GIVES_PLACE, GIVES_ANY } given_kind;

typedef struct code_info {
    decl *code;
    bool runs;  // A system or a handler: nothing calls it
    bool again; // What it was gone through by has changed since
    bool uses;  // It has a use nothing in it tested
    bool keeps; // It puts something in a bool field
    int *callers; // Those that call it, by their place in infos
    int caller_count, caller_room;
    bool own;    // No developer wrote it: a front end's helper, or a library's in Purr. Its callers' lines say it
    bool root;   // Nothing does, so nothing tested what it is handed
    need *needs;
    int need_count, need_room;
    // What it gives, where it gives an entity: not known yet, one the code is sure of, the one named from its
    // parameters, or any
    given_kind gives;
    char *gives_place;
    bool gives_added;  // ...or one it has just given the class it says it has
    bool gives_unsure; // ...or one that may not have it
    bool gives_loose; // ...or a list of entities some of which may be gone
    bool gives_none;  // ...or, of a front end's helper, an entity that may be none though those it was handed are there
    // What is so where it gives true (`bool Alive(Enemy e) => e != null && e.hp > 0`), each by a name from its parameters
    need *says;
    int say_count, say_room;
    // What every way out of it leaves the entities its callers named with, as it adds it (`void Arm(Enemy e)`)
    need *leaves;
    int leave_count, leave_room;
} code_info;

// A bool field that keeps a test (`has_target = is_instance_valid(target)`): what is so, of the fields beside it, wherever
// the game's code puts something that may be true in it (`said`: it does)
typedef struct kept_test {
    const decl *in;
    char *field;
    bool said;
    need *says; // Each by its path from the field's own component: `target`
    int say_count, say_room;
} kept_test;

typedef struct marked {
    expr *use;
    char *text;
    char *hint;
    const decl *code;
    loc at;
    char *name;
    const decl *of;
    bool shown; // Its hint is one an editor has
} marked;

typedef struct untested {
    program *prog;
    bool release;
    code_info *infos;
    int info_count;
    int *slots; // infos by their decl's address, 1 + the index
    int slot_mask;
    bool marking;
    bool keeping; // Going through the bodies that change a bool field, for what it keeps
    kept_test *tests;
    int test_count, test_room;
    marked *marks;
    int mark_count, mark_room;
} untested;

typedef struct loop {
    state *breaks, *continues;
    bool is_switch;
} loop;

typedef struct number_info {
    int place;   // The place it is the first number of, or -1
    int base;    // The entity it is, said to be of another class (`other.GetComponent<Health>()`), or 0
    bool joined; // Made where paths join
    bool above;  // What another is under (world.Parent): what's given it for a parent goes beside that one, at the top too
} number_info;

typedef struct said {
    const char *place;
    const decl *of;
} said;
typedef VEC(said) saids;

typedef struct flow {
    untested *u;
    const decl *code;
    code_info *info;
    VEC(number_info) numbers;
    VEC(place_node) places;
    int *place_slots; // places by what they are, 1 + the index
    int place_mask;
    VEC(str) words; // The fields' names
    VEC(truth) truths;
    VEC(const param *) edits; // The Edits around here, and the entity each is of
    VEC(int) edit_ids;
    VEC(loop) loops;
    int quiet;    // Going through a loop's body only for what it leaves
    int sorting;  // In a Sort's comparison, whose Gets are read into keys
    int asked;    // In what a `Maybe` names, which the developer's own test covers whole
    // A use of the entity `part_of` for a change or a method of its class, `part_class`: nothing, where another use says
    // it (PART_QUIET); that it has none of that class (PART_CLASS); or, where that was tested, none of what the class has
    // beside it, which is no line of the developer's to test (PART_UNHINTED)
    enum { PART_NONE, PART_UNHINTED, PART_CLASS, PART_QUIET } part;
    int part_of;
    const decl *part_class;
    saids says; // What each return that gives true said, where `gave_true`
    bool gave_true;
    saids leaves; // ...and what each way out leaves, where it `left` by one
    bool left;
    const stmt *keeping; // The line of a RemoveAll's loop that keeps an element, and what is known of one there
    VEC(const decl *) keeps;
    int copying;  // How many copies of copies `settled` is in
    // The call whose argument, or receiver, is being gone through
    const expr *handed_to;
    const expr *handed;
} flow;

static const char *textf(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    char small[256];
    va_list again;
    va_copy(again, args);
    const int n = vsnprintf(small, sizeof small, fmt, args);
    va_end(args);
    char *out = arena_alloc((size_t)(n < 0 ? 0 : n) + 1);
    if (n >= 0 && n < (int)sizeof small) memcpy(out, small, (size_t)n + 1);
    else if (n > 0) vsnprintf(out, (size_t)n + 1, fmt, again);
    va_end(again);
    return out;
}

static char *kept(const char *text)
{
    const size_t n = strlen(text) + 1;
    char *out = malloc(n);
    if (!out) abort();
    memcpy(out, text, n);
    return out;
}

static void *grown(void *items, const int count, int *room, const size_t size)
{
    if (count < *room) return items;
    *room = *room ? *room * 2 : 8;
    void *out = realloc(items, (size_t)*room * size);
    if (!out) abort();
    return out;
}

// ---- The code there is ----

static unsigned code_hash(const decl *code)
{
    return (unsigned)((uintptr_t)code >> 4) * 2654435761u;
}

static code_info *info_of(const untested *u, const decl *code)
{
    for (unsigned at = code_hash(code);; at++) {
        const int slot = u->slots[at & (unsigned)u->slot_mask];
        if (!slot) return NULL;
        if (u->infos[slot - 1].code == code) return &u->infos[slot - 1];
    }
}

static need *need_of(code_info *info, const char *place, const decl *of, const bool make)
{
    for (int i = 0; i < info->need_count; i++) {
        if (info->needs[i].of == of && strcmp(info->needs[i].place, place) == 0) return &info->needs[i];
    }
    if (!make) return NULL;
    info->needs = grown(info->needs, info->need_count, &info->need_room, sizeof *info->needs);
    info->needs[info->need_count] = (need){.place = kept(place), .of = of};
    return &info->needs[info->need_count++];
}

// `info` changed, so what calls it is to be gone through again
static void callers_again(untested *u, const code_info *info)
{
    for (int i = 0; i < info->caller_count; i++) u->infos[info->callers[i]].again = true;
}

// ---- Values and places ----

static int number(flow *f)
{
    vec_push(f->numbers, ((number_info){.place = -1}));
    return f->numbers.count - 1;
}

static uint32_t place_hash(const step kind, const int up, const int aux, const uint64_t key)
{
    uint64_t h = (key ^ (key >> 33)) * 0xff51afd7ed558ccdULL;
    h = (h ^ (uint64_t)(uint32_t)up ^ ((uint64_t)(uint32_t)aux << 32)) * 0xc4ceb9fe1a85ec53ULL;
    h = (h ^ (h >> 29) ^ (uint64_t)kind) * 0x9e3779b97f4a7c15ULL;
    return (uint32_t)(h >> 32);
}

static int at_place(flow *f, const step kind, const int up, const int aux, const uint64_t key)
{
    if (f->places.count * 2 >= f->place_mask) {
        const int room = f->place_mask ? (f->place_mask + 1) * 2 : 64;
        f->place_slots = arena_alloc((size_t)room * sizeof *f->place_slots);
        memset(f->place_slots, 0, (size_t)room * sizeof *f->place_slots);
        f->place_mask = room - 1;
        for (int i = 0; i < f->places.count; i++) {
            const place_node *n = &f->places.items[i];
            uint32_t at = place_hash(n->kind, n->up, n->aux, n->key);
            while (f->place_slots[at & (uint32_t)f->place_mask]) at++;
            f->place_slots[at & (uint32_t)f->place_mask] = i + 1;
        }
    }
    uint32_t at = place_hash(kind, up, aux, key);
    for (;; at++) {
        const int slot = f->place_slots[at & (uint32_t)f->place_mask];
        if (!slot) break;
        const place_node *n = &f->places.items[slot - 1];
        if (n->kind == kind && n->up == up && n->aux == aux && n->key == key) return slot - 1;
    }
    vec_push(f->places, ((place_node){kind, up, aux, key, -1}));
    f->place_slots[at & (uint32_t)f->place_mask] = f->places.count;
    return f->places.count - 1;
}

static int value_place(flow *f, const int id)
{
    return at_place(f, ST_VALUE, -1, id, 0);
}

static int field_place(flow *f, const int up, const str name)
{
    int word = 0;
    while (word < f->words.count && !str_eq(f->words.items[word], name)) word++;
    if (word == f->words.count) vec_push(f->words, name);
    return at_place(f, ST_FIELD, up, 0, (uint64_t)word);
}

static int local_place(flow *f, const stmt *s)
{
    return at_place(f, ST_LOCAL, -1, 0, (uint64_t)(uintptr_t)s);
}

// The entity `id` is, whatever class it is said to be of
static int base_of(const flow *f, int id)
{
    while (id > 0 && f->numbers.items[id].base) id = f->numbers.items[id].base;
    return id;
}

static int component_place(flow *f, const decl *of, const int entity, const bool previous)
{
    return at_place(f, previous ? ST_HAD : ST_HAS, -1, base_of(f, entity), (uint64_t)(uintptr_t)of);
}

static int elements_place(flow *f, const int list)
{
    return at_place(f, ST_ELEMENTS, list, 0, 0);
}

static int held_index(const state *st, const int place)
{
    int low = 0, high = st->held.count;
    while (low < high) {
        const int mid = low + (high - low) / 2;
        if (st->held.items[mid].place < place) low = mid + 1;
        else high = mid;
    }
    return low;
}

static int held_id(const state *st, const int place)
{
    const int i = held_index(st, place);
    return i < st->held.count && st->held.items[i].place == place ? st->held.items[i].id : -1;
}

static bool under(const flow *f, int place, const int above)
{
    while (place >= 0 && place != above) place = f->places.items[place].up;
    return place >= 0;
}

static int settled(flow *f, const state *st, int place);

// Where value `id` can be read: the place it was first read from, while that is as it was (`var next = target.next;`
// and what a TryGet gave are parts of that place still), or by its number
static int copied_from(flow *f, const state *st, const int id)
{
    const int from = f->numbers.items[id].place;
    if (from < 0 || f->copying > 8) return value_place(f, id);
    f->copying++;
    const bool same = settled(f, st, from) == from;
    f->copying--;
    if (!same) return value_place(f, id);
    for (int i = 0; i < st->held.count; i++) {
        if (under(f, st->held.items[i].place, from)) return value_place(f, id);
    }
    return from;
}

// `place` with what was put around it since: `was.next` once `was` got value 7 is value 7's `next`
static int settled(flow *f, const state *st, const int place)
{
    const place_node n = f->places.items[place];
    if (n.up < 0) return place;
    int up = settled(f, st, n.up);
    const int id = held_id(st, up);
    if (id >= 0) up = copied_from(f, st, id);
    return up == n.up ? place : at_place(f, n.kind, up, n.aux, n.key);
}

static int value_at(flow *f, const state *st, const int place)
{
    const int key = settled(f, st, place), put = held_id(st, key);
    if (put >= 0) return put;
    if (f->places.items[key].first < 0) {
        const int id = number(f);
        f->numbers.items[id].place = key;
        f->places.items[key].first = id;
    }
    return f->places.items[key].first;
}

// Whatever was put in the place `key` or in a part of it is forgotten
static void forget_under(const flow *f, state *st, const int key)
{
    int left = 0;
    for (int i = 0; i < st->held.count; i++) {
        if (!under(f, st->held.items[i].place, key)) st->held.items[left++] = st->held.items[i];
    }
    st->held.count = left;
}

static void put_at(flow *f, state *st, const int place, const int id)
{
    const int key = settled(f, st, place);
    forget_under(f, st, key);
    const held now = {key, id};
    vec_push(st->held, now);
    int i = st->held.count - 1;
    for (; i > 0 && st->held.items[i - 1].place > key; i--) st->held.items[i] = st->held.items[i - 1];
    st->held.items[i] = now;
}

static int fact_index(const state *st, const int id, const decl *of)
{
    int low = 0, high = st->facts.count;
    while (low < high) {
        const int mid = low + (high - low) / 2;
        const fact *one = &st->facts.items[mid];
        if (one->id < id || (one->id == id && (uintptr_t)one->of < (uintptr_t)of)) low = mid + 1;
        else high = mid;
    }
    return low;
}

static bool fact_is(const state *st, const int id, const decl *of)
{
    const int i = fact_index(st, id, of);
    return i < st->facts.count && st->facts.items[i].id == id && st->facts.items[i].of == of;
}

static void learn(state *st, const int id, const decl *of)
{
    if (id < 0) return;
    const int at = fact_index(st, id, of);
    const fact now = {id, of};
    if (at < st->facts.count && st->facts.items[at].id == id && st->facts.items[at].of == of) return;
    vec_push(st->facts, now);
    for (int i = st->facts.count - 1; i > at; i--) st->facts.items[i] = st->facts.items[i - 1];
    st->facts.items[at] = now;
}

// The first of what is known of `id` (NULL sorts first), and whether there is any
static int facts_from(const state *st, const int id)
{
    return fact_index(st, id, NULL);
}

static bool anything_known(const state *st, const int id)
{
    for (int i = facts_from(st, id); i < st->facts.count && st->facts.items[i].id == id; i++) {
        if (st->facts.items[i].of != LIKELY && st->facts.items[i].of != SPAWNED && st->facts.items[i].of != ADDED) return true;
    }
    return false;
}

// Whether a fact is that the entity has a component, and none of the words above
static bool is_class(const decl *of)
{
    return (uintptr_t)of > (uintptr_t)ADDED;
}

static bool likely(const state *st, const int id)
{
    return anything_known(st, id) || fact_is(st, id, LIKELY);
}

static void forget_facts(state *st, const int id)
{
    const int from = facts_from(st, id);
    int to = from;
    while (to < st->facts.count && st->facts.items[to].id == id) to++;
    for (int i = to; i < st->facts.count; i++) st->facts.items[from + i - to] = st->facts.items[i];
    st->facts.count -= to - from;
}


static state copy_of(const state *st)
{
    state out = {.dead = st->dead, .waited = st->waited};
    for (int i = 0; i < st->held.count; i++) vec_push(out.held, st->held.items[i]);
    for (int i = 0; i < st->facts.count; i++) vec_push(out.facts, st->facts.items[i]);
    return out;
}

// What is known of `a` in one state and of `b` in another, of `to` in a third, which may be one of them
static void learn_both(state *into, const int to, const state *sa, const int a, const state *sb, const int b)
{
    const bool all_a = fact_is(sa, a, SURE), all_b = fact_is(sb, b, SURE);
    VEC(const decl *) both = {0};
    for (int i = facts_from(sa, a); i < sa->facts.count && sa->facts.items[i].id == a; i++) {
        const decl *of = sa->facts.items[i].of;
        if (of != LIKELY && (all_b || fact_is(sb, b, of))) vec_push(both, of);
    }
    for (int i = facts_from(sb, b); all_a && i < sb->facts.count && sb->facts.items[i].id == b; i++) vec_push(both, sb->facts.items[i].of);
    // Each has something, and not the same: it is there
    if (anything_known(sa, a) && anything_known(sb, b)) vec_push(both, NULL);
    else if (likely(sa, a) && likely(sb, b)) vec_push(both, LIKELY);
    // (`other.GetComponent<Shield>() ?? other.gameObject.AddComponent<Shield>()`: it has one, whichever it is)
    if (fact_is(sa, a, ADDED) || fact_is(sb, b, ADDED)) {
        bool has = false;
        for (int i = 0; i < both.count; i++) has |= is_class(both.items[i]);
        if (has) vec_push(both, ADDED);
    }
    for (int i = 0; i < both.count; i++) learn(into, to, both.items[i]);
}

// What is known of `from` is of `to` too
static void learn_same(state *st, const int from, const int to)
{
    VEC(const decl *) all = {0};
    for (int i = facts_from(st, from); i < st->facts.count && st->facts.items[i].id == from; i++) vec_push(all, st->facts.items[i].of);
    for (int i = 0; i < all.count; i++) learn(st, to, all.items[i]);
}

static state nowhere(void)
{
    return (state){.dead = true};
}

// What the code gave an entity on the way of `a`, and it had on the way of `b` (`if (!e.Has<Shield>()) e.Add(Shield);`): it
// has it where they come together
static void join_added(const flow *f, state *out, const state *a, const state *b)
{
    for (int i = 0; i < a->facts.count; i++) {
        const fact one = a->facts.items[i];
        if (!is_class(one.of) || !fact_is(a, one.id, ADDED)) continue;
        for (int k = 0; k < b->facts.count; k++) {
            if (b->facts.items[k].of != one.of || base_of(f, b->facts.items[k].id) != base_of(f, one.id)) continue;
            learn(out, one.id, one.of);
            learn(out, one.id, ADDED);
            break;
        }
    }
}

// Two paths come together in `into`. Whether it knows less than it did.
static bool join(flow *f, state *into, const state *other)
{
    if (other->dead) return false;
    if (into->dead) {
        *into = copy_of(other);
        return true;
    }
    state out = {.waited = into->waited || other->waited};
    bool less = out.waited != into->waited;
    // A number either has facts of: kept where both do
    for (int i = 0; i < into->facts.count; i++) {
        const fact one = into->facts.items[i];
        if (one.of == SPAWNED) {
            if (fact_is(other, one.id, SPAWNED)) learn(&out, one.id, SPAWNED);
        } else if (one.of == LIKELY && !anything_known(into, one.id)) {
            if (likely(other, one.id)) learn(&out, one.id, LIKELY);
            else less = true;
        } else if (fact_is(other, one.id, one.of) || fact_is(other, one.id, SURE)) {
            learn(&out, one.id, one.of);
        } else if (fact_is(other, one.id, LIKELY) && !anything_known(other, one.id)) {
            learn(&out, one.id, LIKELY);
            less = true;
        } else if (anything_known(other, one.id)) {
            learn(&out, one.id, NULL);
            less |= one.of != NULL;
        } else {
            less = true;
        }
    }
    for (int i = 0, k = 0; i < into->held.count || k < other->held.count;) {
        const int mine = i < into->held.count ? into->held.items[i].place : INT32_MAX;
        const int theirs = k < other->held.count ? other->held.items[k].place : INT32_MAX;
        const int place = mine < theirs ? mine : theirs;
        i += mine == place;
        k += theirs == place;
        // A local only one path has is one of a block that ended there
        if (mine != theirs && f->places.items[place].kind == ST_LOCAL) continue;
        const int a = value_at(f, into, place), b = value_at(f, other, place);
        int id = a;
        if (a != b) {
            if (!f->numbers.items[a].joined) {
                id = number(f);
                f->numbers.items[id].joined = true;
                less = true;
            }
            forget_facts(&out, id); // (What was known of the number `id` had in `into` isn't of what it is now)
            const int before = out.facts.count;
            learn_both(&out, id, into, a, other, b);
            int had = 0;
            for (int n = facts_from(into, a); n < into->facts.count && into->facts.items[n].id == a; n++) had++;
            less |= out.facts.count - before < had;
        }
        vec_push(out.held, ((held){place, id}));
    }
    join_added(f, &out, into, other);
    join_added(f, &out, other, into);
    *into = out;
    return less;
}

static void forget_waited(state *st)
{
    int left = 0;
    for (int i = 0; i < st->facts.count; i++) {
        if (st->facts.items[i].id == 0) st->facts.items[left++] = st->facts.items[i];
    }
    st->facts.count = left;
    st->waited = true;
}

static const char *outside_of(const flow *f, int id);

// How the place is named from the function's parameters, as its callers read it (from_inside), or NULL: an element
// isn't, nor is anything a value in the body names
static const char *place_outside(const flow *f, const int place)
{
    if (place < 0 || f->info->runs) return NULL;
    int chain[32], count = 0;
    for (int at = place; at >= 0; at = f->places.items[at].up) {
        if (count == 32) return NULL;
        chain[count++] = at;
    }
    sb out = {0};
    while (count > 0) {
        const place_node *n = &f->places.items[chain[--count]];
        switch (n->kind) {
        case ST_SELF: sb_put(&out, "$s"); break;
        case ST_PARAM: sb_printf(&out, "$%d", n->aux); break;
        case ST_HAS: case ST_HAD: {
            const char *entity = outside_of(f, n->aux);
            if (!entity) return NULL;
            sb_printf(&out, "<%c%p@{%s}>", n->kind == ST_HAD ? '!' : ' ', (void *)(uintptr_t)n->key, entity);
            break;
        }
        case ST_FIELD: sb_printf(&out, "." STR_FMT, STR_ARG(f->words.items[n->key])); break;
        default: return NULL;
        }
    }
    return out.data;
}

static const char *outside_of(const flow *f, const int id)
{
    return id < 0 ? NULL : place_outside(f, f->numbers.items[base_of(f, id)].place);
}

// ---- Whether a use's entity was tested ----

static bool is_transform(const program *prog, const decl *d)
{
    return d && prog->transform && (d == prog->transform || d->placement_of == prog->transform);
}

// Whether no developer wrote the declaration: an engine's component as a package or a front end has it
static bool engines(const decl *d)
{
    return d && (diag_host_of(d->at) == DIAG_HOST_PURR || !diag_developers(d->at));
}

static bool class_name(loc at, const decl *d, char *out, size_t room);

// Whether the engine at `at` has a component of its own in `of` that may be missing where `has` is: Unity's PurrAnimator,
// of an object with a PurrRigidbody or a shape. (A joint is two in Purr: its kind, and what every joint has.)
static bool two_parts(const loc at, const decl *has, const decl *of)
{
    char one[128], other[128];
    if (diag_host_of(at) != DIAG_HOST_UNITY || !class_name(at, of, other, sizeof other)) return false;
    if (class_name(at, has, one, sizeof one)) return strcmp(one, other) != 0 && !(strstr(one, "Joint") && strstr(other, "Joint"));
    const str a = has->qualified, b = of->qualified;
    int same = 0;
    while (same < a.len && same < b.len && a.ptr[same] == b.ptr[same] && a.ptr[same] != '.') same++;
    return !(same < a.len && same < b.len && a.ptr[same] == '.' && b.ptr[same] == '.');
}

// Whether what an engine's event or cast met may be without the engine's `of`: it has a collider, and mostly a body
static bool met_without(const program *prog, const loc at, const decl *of)
{
    char name[128];
    return !is_transform(prog, of) && diag_host_of(at) == DIAG_HOST_UNITY && class_name(at, of, name, sizeof name) && !strstr(name, "Rigidbody");
}

// Whether an entity found to have `has` (NULL: found there) has `of`, in the terms of the engine at `at`. A node and
// a TypeScript object is of one class, so one that is there is what its reference says; a GameObject or an Actor is
// there with or without a component. `named`: the class the reference itself is of.
static bool tells(const program *prog, const loc at, const decl *has, const decl *of, const decl *named)
{
    if (has == LIKELY || has == SPAWNED || has == ADDED) return false;
    if (has == MET) return !of || of == prog->owner || (engines(of) && !met_without(prog, at, of));
    if (has == SURE || !of || has == of || is_transform(prog, of) || of == prog->owner || (!has && of == named)) return true;
    // (what an engine's one component is baked as, a Rigidbody's Body, BodySettings and Weight, is there together)
    if (engines(of) && engines(has ? has : named)) return !two_parts(at, has ? has : named, of);
    const diag_host host = diag_host_of(at);
    if (host == DIAG_HOST_GODOT || host == DIAG_HOST_WEB || (host == DIAG_HOST_GODOT_CSHARP && engines(of))) return true;
    if (host == DIAG_HOST_UNREAL) return !has || of->name.ptr[0] != 'U'; // (An Actor's own body and wheels are made with it)
    const decl *is = has ? has : named; // (one found there is of the class its reference says, and of what that derives from)
    return is && diag_csharp_derives(of->at, is->qualified, of->qualified);
}

// Whether entity `id` is a reference said to be of another class, for what needs none of it: a parent, a Destroy, its place
static bool of_any(const flow *f, const int id, const decl *of)
{
    return f->numbers.items[id].base && (!of || is_transform(f->u->prog, of));
}

// Whether the code gave entity `id` its `of` on the way here
static bool added(const flow *f, const state *st, const int id, const decl *of)
{
    for (int i = 0; of && id > 0 && i < st->facts.count; i++) {
        const fact one = st->facts.items[i];
        if (one.of == of && f->numbers.items[one.id].base && base_of(f, one.id) == base_of(f, id) && fact_is(st, one.id, ADDED)) return true;
    }
    return false;
}

static bool tested(const flow *f, const state *st, const int id, const decl *of, const decl *named, const loc at)
{
    if (id == 0) return true;
    for (int i = 0; id > 0 && i < st->facts.count; i++) {
        if (st->facts.items[i].id == id && tells(f->u->prog, at, st->facts.items[i].of, of, named)) return true;
    }
    if (added(f, st, id, of)) return true;
    return id > 0 && of_any(f, id, of) && tested(f, st, f->numbers.items[id].base, of, named, at);
}

// Whether nothing tested entity `id` for its `of`, and it is there in most games all the same
static bool is_likely(const flow *f, const state *st, const int id, const decl *of, const decl *named, const loc at)
{
    return id > 0 && ((fact_is(st, id, LIKELY) && (engines(of) || tells(f->u->prog, at, NULL, of, named)))
        || (of_any(f, id, of) && is_likely(f, st, f->numbers.items[id].base, of, named, at)));
}

// ---- What is said of one that wasn't ----

typedef struct naming {
    sb text;
    bool field; // It starts at a field of the code's own class
    bool own;   // It starts at the code's own object
    bool gave;  // It is what a call gave
    bool loose; // An index in it is said as `...`, so it is no code to test with
    bool arrow; // It names an object so far, whose members the host's language reaches with `->`
} naming;

static bool name_parts(const flow *f, naming *n, const expr *e, int depth);

static bool name_expr(const flow *f, naming *n, const expr *e, const int depth)
{
    if (!e || depth > 12 || !name_parts(f, n, e, depth)) return false;
    if (e->type.kind == TY_ENTITY) n->arrow = diag_host_of(e->at) == DIAG_HOST_UNREAL;
    return true;
}

// ...as the developer writes it whole: TypeScript has its own members through `this`
static bool name_whole(const flow *f, naming *n, const expr *e, const int depth)
{
    if (!name_expr(f, n, e, depth) || !n->text.len) return false;
    if (n->own && diag_host_of(e->at) == DIAG_HOST_WEB) {
        const char *rest = n->text.data;
        n->text = (sb){0};
        sb_printf(&n->text, "this.%s", rest);
    }
    return true;
}

// Between what is named so far and its member
static void put_dot(naming *n)
{
    if (n->text.len) sb_put(&n->text, n->arrow ? "->" : ".");
    n->arrow = false;
}

static const char *last_part(const char *name)
{
    const char *dot = strrchr(name, '.');
    return dot ? dot + 1 : name;
}

// Whether the component parameter `p` of `code` is the value of the class its code is written in
static bool own_class(const decl *code, const param *p)
{
    if (!code || p->type.kind != TY_COMPONENT || !p->type.decl) return false;
    const str cls = p->type.decl->name;
    return code->name.len > cls.len && memcmp(code->name.ptr, cls.ptr, (size_t)cls.len) == 0 && code->name.ptr[cls.len] == '_';
}

// Whether `e` is the entity the code is of, which every front end calls `self` where a function is handed it
static bool is_own(const expr *e)
{
    return (e->kind == E_THIS && e->type.kind != TY_STRUCT) || (e->kind == E_NAME && e->bind == BIND_PARAM && e->param && str_eq_c(e->param->name, "self"));
}

// Whether the developer wrote `name`: one a front end made up starts with `purr`
static bool named_by_code(const str name) { return name.len < 4 || memcmp(name.ptr, "purr", 4) != 0; }

static bool put_name(naming *n, const str name)
{
    if (!named_by_code(name)) return false;
    put_dot(n);
    sb_printf(&n->text, STR_FMT, STR_ARG(name));
    return true;
}

static bool name_index(const flow *f, sb *out, const expr *e, const int depth)
{
    if (e->kind == E_INT) {
        sb_printf(out, STR_FMT, STR_ARG(e->text));
        return e->text.len > 0;
    }
    if (e->kind == E_BINARY && !e->method && (e->op == T_PLUS || e->op == T_MINUS || e->op == T_PERCENT || e->op == T_STAR)) {
        if (!name_index(f, out, e->lhs, depth + 1)) return false;
        sb_put(out, e->op == T_PLUS ? " + " : e->op == T_MINUS ? " - " : e->op == T_PERCENT ? " % " : " * ");
        return name_index(f, out, e->rhs, depth + 1);
    }
    naming inner = {0};
    // (a list's count is another word in each language)
    if (e->kind == E_MEMBER && e->object && e->object->type.kind == TY_LIST && str_eq_c(e->member, "count")) {
        if (!name_whole(f, &inner, e->object, depth + 1) || inner.loose) return false;
        sb_printf(out, "%s.%s", inner.text.data, host_text(e->at, HW_LIST_COUNT));
        return true;
    }
    if ((e->kind != E_NAME && e->kind != E_MEMBER) || !name_whole(f, &inner, e, depth + 1) || inner.loose) return false;
    sb_put(out, inner.text.data);
    return true;
}

// What a front end's helper stands for (`GetComponent<Health>()`, `Collider.enabled`), or a method's name (`Seeker.Find`)
static const char *found_by(const decl *m)
{
    return diag_named(m->at, m->qualified.len ? m->qualified : m->name).name;
}

static bool name_parts(const flow *f, naming *n, const expr *e, const int depth)
{
    switch (e->kind) {
    case E_THIS: return n->own = true; // Nothing before the first field
    case E_NAME:
        if (e->bind == BIND_FIELD) {
            n->field = n->own = true;
            return put_name(n, e->name);
        }
        if (e->bind == BIND_LOCAL && e->local) {
            // (one the front end made for its own lines of the statement is what it was given: `Find("Gate").SetActive(false)`)
            // (...but for an element of a loop by an index that is the front end's too: `units.LastOrDefault(u => u.hp > 0)`)
            const bool given = !e->local->is_mut && e->local->value;
            if (given && e->local->kind == S_VAR && diag_one_line(e->local->at, e->at)) {
                naming whole = {0};
                sb_put(&whole.text, n->text.len ? n->text.data : "");
                if (name_expr(f, &whole, e->local->value, depth + 1) && whole.text.len && (whole.loose == n->loose || !named_by_code(e->name))) {
                    *n = whole;
                    return true;
                }
            }
            return put_name(n, e->name) || (given && name_expr(f, n, e->local->value, depth + 1));
        }
        if (e->bind != BIND_PARAM || !e->param) return false;
        if (is_own(e)) return n->own = true;
        if (e->param->edit) return name_expr(f, n, e->param->edit->args.items[0], depth + 1);
        if (own_class(f->code, e->param) || e->param->command_payload) {
            n->field = n->own = !e->param->command_payload;
            return true;
        }
        if (e->param->type.kind == TY_SINGLETON && e->param->type.decl) { // A class's statics
            const decl *of = e->param->type.decl;
            const char *name = diag_named(of->at, of->qualified.len ? of->qualified : of->name).name;
            if (name) return put_name(n, str_from(last_part(name)));
        }
        return put_name(n, e->name);
    case E_MEMBER: {
        if (e->swizzle_len || !e->object || !name_expr(f, n, e->object, depth + 1)) return false;
        const str member = e->field ? e->field->name : e->member;
        const decl *in = e->object->type.decl;
        if (in && in->is_box) return true; // `all`, a list that's an object: what's in it has no name of its own
        if (in && in->kind == DECL_STRUCT && engines(in)) { // An engine's own struct as Purr has it: a hit's `transform`
            const char *name = diag_named(in->at, str_from(textf(STR_FMT "." STR_FMT, STR_ARG(in->name), STR_ARG(member)))).name;
            if (name) return put_name(n, str_from(last_part(name)));
        }
        return put_name(n, member);
    }
    case E_INDEX: {
        if (!e->object || !name_expr(f, n, e->object, depth + 1)) return false;
        sb index = {0};
        const bool said = name_index(f, &index, e->lhs, depth + 1);
        n->loose |= !said;
        sb_printf(&n->text, "[%s]", said ? index.data : "...");
        n->arrow = false;
        return true;
    }
    case E_CALL:
    case E_METHOD:
        if (e->call == CALL_CONSTRUCT && e->ctor == CTOR_ENTITY_OF) return name_expr(f, n, e->args.items[0], depth + 1);
        if (e->call == CALL_WORLD && str_eq_c(e->name, "Get")) return name_expr(f, n, e->args.items[0], depth + 1);
        if (e->property && e->object) return name_expr(f, n, e->object, depth + 1) && put_name(n, e->property->name);
        if (e->call == CALL_TRANSFORM && (str_eq_c(e->name, "Parent") || str_eq_c(e->name, "Child"))) {
            if (!name_expr(f, n, e->args.items[0], depth + 1)) return false;
            n->field = false;
            sb index = {0};
            const bool child = e->args.count > 1, whole = !child || name_index(f, &index, e->args.items[1], depth + 1);
            n->loose |= !whole;
            put_dot(n);
            sb_put(&n->text, child ? textf(host_text(e->at, HW_CHILD), whole ? index.data : "...") : host_text(e->at, HW_PARENT));
            return true;
        }
        if ((e->call == CALL_FUNCTION || e->call == CALL_METHOD) && e->method) {
            const char *found = found_by(e->method);
            if (!found) return false;
            const expr *on = e->kind == E_METHOD && e->object && e->method->owner ? e->object : NULL;
            for (int i = 0; i < e->args.count && !on; i++) {
                const type_kind kind = e->args.items[i]->type.kind;
                if (kind == TY_WORLD) continue;
                if (kind == TY_COMPONENT || (kind == TY_ENTITY && engines(e->method))) on = e->args.items[i];
                break;
            }
            if (on && !name_expr(f, n, on, depth + 1)) return false;
            if (on && strcmp(found, ".") == 0) return true; // Named "." alone, it gives what it's handed or nothing
            n->gave = true;
            if (engines(e->method)) { // (`.attachedRigidbody`: a property of what is before it)
                found += found[0] == '.';
                put_dot(n);
                sb_put(&n->text, found);
                return true;
            }
            put_dot(n);
            sb_printf(&n->text, "%s()", last_part(found));
            return true;
        }
        return false;
    default: return false;
    }
}

// What the developer calls the class `d`, into `out`: false for a component that is no class of theirs, nor the engine's
static bool class_name(const loc at, const decl *d, char *out, const size_t room)
{
    if (!d) return false;
    const decl *of = d->placement_of ? d->placement_of : d;
    const str name = of->qualified.len ? of->qualified : of->name;
    if (diag_host_of(of->at) != DIAG_HOST_PURR && diag_developers(of->at)) {
        const diag_name host = diag_named(of->at, name); // (A map names the ones Purr calls something else)
        snprintf(out, room, "%s", last_part(host.name ? host.name : str_to_cstr(name)));
        return true;
    }
    return host_type_of(diag_host_of(at), str_to_cstr(name), out, room);
}

// What a method of the game's is called where the developer wrote it, or NULL
static const char *method_name(const decl *m)
{
    if (!m) return NULL;
    const diag_name host = diag_named(m->at, m->qualified.len ? m->qualified : m->name);
    return host.name ? last_part(host.name) : NULL;
}

// Whether the C# class `d` is a component of an object, which GetComponent finds: a struct is the World's alone
static bool on_object(const decl *d)
{
    return diag_csharp_class(d->at, d->qualified.len ? d->qualified : d->name);
}

// The one call an Edit's block is for, through the Edits written as one with it: its statement's, or what the statement
// keeps the value of
static const expr *edits_call(const expr *edit, bool *kept_value)
{
    const stmt *s = edit->block;
    for (;;) {
        while (s && s->kind == S_BLOCK && s->stmts.count == 1) s = s->stmts.items[0];
        if (!s || !s->value || s->kind != S_EXPR || s->value->call != CALL_WORLD || !str_eq_c(s->value->name, "Edit")) break;
        s = s->value->block;
    }
    if (!s || !s->value || (s->kind != S_EXPR && s->kind != S_ASSIGN && s->kind != S_VAR)) return NULL;
    const expr *call = s->value, *to = s->kind == S_ASSIGN ? s->target : NULL;
    *kept_value = s->kind != S_EXPR;
    while (to && (to->kind == E_MEMBER || to->kind == E_INDEX)) to = to->object;
    if (to && to->bind == BIND_PARAM && to->param && to->param->edit) return NULL; // (a change of the entity's own)
    if ((call->call != CALL_FUNCTION && call->call != CALL_METHOD) || !call->method) return NULL;
    if (call->kind == E_METHOD && call->object && call->object->bind == BIND_PARAM && call->object->param == edit->edit_binding) return call;
    for (int i = 0; i < call->args.count; i++) {
        const expr *arg = call->args.items[i];
        if (arg && arg->kind == E_NAME && arg->bind == BIND_PARAM && arg->param && arg->param->edit) return call;
    }
    return NULL;
}

// The developer's method that is all a front end's helper runs of the entity it is handed (`target.hurt(1)` as
// `Call_Health_hurt(world, target, 1)`), or NULL. One that runs a class's own of several has the base's last
static const decl *method_run(const stmt *s)
{
    if (!s) return NULL;
    if (s->kind == S_IF) return method_run(s->else_stmt);
    if (s->kind == S_BLOCK) {
        const decl *only = NULL;
        for (int i = 0; i < s->stmts.count; i++) {
            const stmt *each = s->stmts.items[i];
            const bool result = each->kind == S_RETURN || (each->kind == S_VAR && !(each->value && each->value->method)); // `r = default`
            if (result) continue;
            if (only) return NULL;
            only = method_run(each);
            if (!only) return NULL;
        }
        return only;
    }
    if ((s->kind != S_EXPR && s->kind != S_ASSIGN) || !s->value) return NULL;
    const expr *call = s->value;
    bool kept_value;
    if (call->call == CALL_WORLD && str_eq_c(call->name, "Edit")) call = edits_call(call, &kept_value);
    if (!call || (call->call != CALL_FUNCTION && call->call != CALL_METHOD) || !call->method) return NULL;
    return !engines(call->method) && method_name(call->method) ? call->method : NULL;
}

static bool is_entity(const expr *e)
{
    return e->type.kind == TY_ENTITY || e->type.kind == TY_LOCAL_ENTITY;
}

// What the use gave: "this read gave zeros"
static const char *outcome(const flow *f, const expr *entity, const expr *use, const expr *call, const char *type)
{
    if (call) { // Handed to a helper
        const decl *ran = engines(call->method) ? method_run(call->method->body) : call->method;
        const char *name = call->property ? NULL : method_name(ran);
        if (name) return textf(call->method->result.kind == TY_VOID ? "%s did not run" : "%s did not run and gave its default", name);
        return call->method->result.kind == TY_VOID ? "this change did nothing" : "this read gave zeros";
    }
    if (use->call == CALL_WORLD && str_eq_c(use->name, "Edit")) {
        bool gives = false;
        const expr *ran = edits_call(use, &gives);
        const char *name = ran ? method_name(ran->method) : NULL;
        return !name ? "this change did nothing" : textf(gives ? "%s did not run and gave its default" : "%s did not run", name);
    }
    if (use->call == CALL_WORLD && str_eq_c(use->name, "Set")) return "this change did nothing";
    if (use->call == CALL_DESTROY) return "this destroyed nothing";
    if (use->call == CALL_PARENT && use->object != entity) return "this gave it no parent";
    if (use->call == CALL_ADD || use->call == CALL_REMOVE || use->call == CALL_PARENT) return "this change did nothing";
    if (use->call == CALL_TRANSFORM && str_eq_c(use->name, "ChildCount")) return "this count gave 0";
    if (use->call == CALL_TRANSFORM && is_entity(use)) return "this read gave nothing";
    if (use->call == CALL_EXPECTED) return "this did nothing";
    if (f->handed_to && f->handed == use && !f->handed_to->property && use->call == CALL_WORLD) {
        const char *name = method_name(f->handed_to->method);
        const bool on = f->handed_to->object == use || (f->handed_to->args.count && f->handed_to->args.items[0] == use);
        const char *a = strchr("AEIOUaeiou", type[0]) ? "an" : "a";
        if (name) return textf(on ? "%s ran on %s %s of zeros" : "%s was handed %s %s of zeros", name, a, type);
    }
    return "this read gave zeros";
}

// `text` as a hint says it, of what would happen: "this read gives zeros"
static const char *would(const char *text)
{
    static const char *const turns[][2] = {{" did not run and gave ", " doesn't run, gives "}, {" did not run", " doesn't run"},
        {" did nothing", " does nothing"}, {" gave ", " gives "}, {" ran on ", " runs on "}, {" was handed ", " gets "},
        {" destroyed ", " destroys "}};
    for (size_t i = 0; i < sizeof turns / sizeof turns[0]; i++) {
        const char *at = strstr(text, turns[i][0]);
        if (at) return textf("%.*s%s%s", (int)(at - text), text, turns[i][1], at + strlen(turns[i][0]));
    }
    return text;
}

// The test of a reference named `name` in `host`'s code, by the text it has for one (host_word)
static const char *test_text(const diag_host host, const int test, const char *name)
{
    return textf(host_text_in(host, test), name);
}

// ...of whether the entity has the component `type`, a struct's: `if (!world.Has<Armor>(target)) return;`
static const char *has_test_text(const diag_host host, const int test, const char *name, const char *type)
{
    const char *plain = host_text_in(host, test), *is = strstr(plain, "%s == null"), *isnt = strstr(plain, "%s != null");
    const char *from = is ? is : isnt;
    if (!from) return test_text(host, test, name);
    return textf("%.*s%sworld.Has<%s>(%s)%s", (int)(from - plain), plain, is ? "!" : "", type, name, from + strlen("%s == null"));
}


// The entity said to be of a class, as it was before that: the `hit.collider` of `hit.collider.GetComponent<Health>()`
static const expr *uncast(const expr *e)
{
    while (e->call == CALL_CONSTRUCT && e->ctor == CTOR_ENTITY_OF) e = e->args.items[0];
    return e;
}

// `entity` as the developer has it, without the class a call `at` it was given it as
static expr *ungiven(expr *entity)
{
    while (entity->given_as) entity = entity->args.items[0];
    return entity;
}

static void mark(flow *f, expr *site, const expr *entity, const decl *of, const loc at, const expr *use, const expr *call, const bool hinted)
{
    untested *u = f->u;
    if (!u->marking || f->quiet || site->expected.len || f->info->own) return;
    const diag_host host = diag_host_of(at);
    if (host == DIAG_HOST_PURR || !diag_developers(at)) return;
    if (u->release) {
        // What a release has always said, of C#'s alone, and nothing it would pay more for
        if (call || use->call != CALL_WORLD || is_transform(u->prog, use->type_decl)) return;
        if (host != DIAG_HOST_UNITY && host != DIAG_HOST_GODOT_CSHARP) return;
    }
    for (int i = 0; i < u->mark_count; i++) {
        if (u->marks[i].use == site) return;
    }
    if (site == entity) u->prog->exists_asked[0] = true; // It is looked up itself: a sharded view's by purr_view_exists
    char type[128];
    // (a helper's own name says which component it is of: `Collider.enabled`)
    const char *of_helper = call && engines(call->method) ? found_by(call->method) : NULL;
    bool classed = class_name(at, of, type, sizeof type) || class_name(at, entity->type.of, type, sizeof type);
    if (!classed && of_helper && !strchr(of_helper, '(')) {
        const char *dot = strrchr(of_helper, '.');
        snprintf(type, sizeof type, "%.*s", dot ? (int)(dot - of_helper) : (int)strlen(of_helper), of_helper);
        classed = true;
    }
    // ...and a method called through an interface, or by a front end's helper, says that: `IDamageable.TakeDamage`
    const str called = !classed && call ? call->method->name : (str){0};
    const decl *ran = !classed && call && engines(call->method) ? method_run(call->method->body) : NULL;
    const char *of_method = ran ? found_by(ran) : called.len > 4 && memcmp(called.ptr + called.len - 4, "_any", 4) == 0 ? found_by(call->method) : NULL;
    const char *method_dot = of_method ? strrchr(of_method, '.') : NULL;
    if (method_dot) {
        const char *cls = method_dot;
        while (cls > of_method && cls[-1] != '.') cls--;
        snprintf(type, sizeof type, "%.*s", (int)(method_dot - cls), cls);
        classed = true;
    }
    naming n = {0};
    bool named = name_whole(f, &n, entity, 0);
    // ...and what gave it says it best: the PurrHingeJoint of `door.GetComponent<PurrHingeJoint>()`
    const char *asked = named && n.gave ? strrchr(n.text.data, '<') : NULL;
    const char *asked_end = asked ? strchr(asked, '>') : NULL;
    if (asked_end && strcmp(asked_end, ">()") == 0) {
        snprintf(type, sizeof type, "%.*s", (int)(asked_end - asked - 1), asked + 1);
        classed = true;
    }
    if (!classed) snprintf(type, sizeof type, "%s", host_text_in(host, HW_MISSED_NOUN));
    n.loose |= !classed && host == DIAG_HOST_WEB; // (`alive` is a class's: an Entity as such has no test in one line)
    // Another class of an object than the reference's own, as Unity asks for it: `target.GetComponent<Armor>()`, or
    // the World's component of an entity
    const decl *own_type = uncast(entity)->type.of;
    bool asks_world = false;
    if (named && !n.gave && (host == DIAG_HOST_UNITY || host == DIAG_HOST_GODOT_CSHARP) && of && !engines(of) && of != own_type
        && !(own_type && diag_csharp_derives(of->at, own_type->qualified, of->qualified))) {
        asks_world = !on_object(of);
        if (!asks_world && host == DIAG_HOST_UNITY) {
            sb_printf(&n.text, ".GetComponent<%s>()", type);
            n.gave = true;
        }
    }
    named &= n.text.len <= 60;
    const char *subject = named ? textf("'%s'", n.text.data) : "This reference";
    const bool gives = f->code && f->code->kind != DECL_SYSTEM && f->code->result.kind != TY_VOID && !f->code->is_async;
    bool in_loop = false;
    for (int i = 0; i < f->loops.count; i++) in_loop |= !f->loops.items[i].is_switch;
    const int test = in_loop ? HW_MISSED_TEST_LOOP : gives ? HW_MISSED_TEST_VALUE
        : f->code && f->code->is_async ? HW_MISSED_TEST_TASK : HW_MISSED_TEST;
    const bool blueprint = f->code && strstr(diag_named(f->code->at, f->code->name).file ? diag_named(f->code->at, f->code->name).file : "", "PurrBlueprints");
    // (one Purr has as an entity alone may be a GameObject, which is there without the engine's component)
    const bool vague = host == DIAG_HOST_UNITY && !n.gave && !call && !own_type && engines(of) && !is_transform(u->prog, of);
    const char *tests = !named ? "" : asks_world ? has_test_text(host, test, n.text.data, type)
        : test_text(host, test, vague ? textf("%s.GetComponent<%s>()", n.text.data, type) : n.text.data);
    const char *fix = blueprint ? "Test it first with Is Valid."
        : !named || n.loose ? "Test it before this line."
        : textf(host_text_in(host, n.field && !n.gave ? HW_MISSED_SET : HW_MISSED_FIRST), tests);
    const char *did = outcome(f, entity, use, call, type);
    const char *text = textf(host_text_in(host, n.gave && named ? HW_MISSED_GAVE : classed ? HW_MISSED : HW_MISSED_OBJECT), subject,
                             type, did, fix);
    const char *first = named && !n.loose && !blueprint ? textf(host_text_in(host, HW_MISSED_FIRST), tests) : fix;
    const char *hint = textf("%s may have no %s here. If so, %s and logs an error once. %s", subject, type, would(did), first);
    u->marks = grown(u->marks, u->mark_count, &u->mark_room, sizeof *u->marks);
    u->marks[u->mark_count++] = (marked){.use = site, .text = kept(text), .hint = hinted ? kept(hint) : NULL, .code = f->code, .at = at, .of = of,
                                         .name = kept(named ? n.text.data : "")};
}

// The function needs `of` of the entity its callers name `outside`: those are to test it
static const need *needs(const flow *f, const char *outside, const decl *of)
{
    const int had = f->info->need_count;
    const need *n = need_of(f->info, outside, of, true);
    if (f->info->need_count != had) callers_again(f->u, f->info);
    return n;
}

// Whether the entity `code`'s callers name `place` is the one its code is of, which every front end calls `self`: they
// call it through a reference, so their line is the one to say it at
static bool receiver(const decl *code, const char *place)
{
    if (place[0] != '$' || place[1] == 's' || strchr(place, '.')) return false;
    const int i = atoi(place + 1);
    return i < code->params.count && str_eq_c(code->params.items[i].name, "self");
}

// Whether a function only hands on what it is handed, to the body its entity's class has: the line to test it at is its
// callers', in code a developer wrote
static bool hands_on(const decl *code)
{
    return code->dispatch.count > 0 || code->dispatch_hands;
}

// A use of entity `id`, which `entity` gives, for its `of` (NULL: that it is there). `site` takes the mark.
static void use_of(flow *f, const state *st, expr *site, const expr *entity, const int id, const decl *of, const expr *use, const expr *call,
                   const loc at)
{
    if (st->dead || f->quiet || f->sorting || f->asked || site->expected.len || entity->maybe || entity->given_again || entity->type.kind != TY_ENTITY) return;
    const bool part = f->part == PART_UNHINTED && base_of(f, id) == f->part_of;
    if (f->part > PART_UNHINTED && base_of(f, id) == f->part_of) {
        if (f->part == PART_QUIET) return;
        of = f->part_class;
    }
    if (tested(f, st, id, of, entity->type.of, at)) return;
    f->info->uses = true;
    const char *outside = st->waited ? NULL : outside_of(f, id);
    bool there = is_likely(f, st, id, of, entity->type.of, at);
    if (outside) {
        // (one method called through an interface is one body of each class that has it: any of them does)
        const bool self = receiver(f->code, outside);
        const need *n = needs(f, outside, self && !f->code->params.items[atoi(outside + 1)].type.of ? NULL : of);
        if (f->info->own || self || hands_on(f->code) || !(n->bad || f->info->root)) return;
        there |= n->bad == HANDED_LIKELY && !f->info->root;
    }
    mark(f, site, entity, of, at, use, call, !part && !there);
}

// ---- Going through the code ----

static int value(flow *f, state *st, expr *e);
static int place(flow *f, state *st, expr *e);
static void cond(flow *f, state *st, expr *e, state *yes, state *no);
static void statement(flow *f, state *st, stmt *s);

// `id` said to be of the class `to` where its own reference is of `from`: another number, of which only what says a
// component is known. That something is there says nothing of what it has
static int cast_of(flow *f, state *st, const int id, const decl *from, const decl *to)
{
    if (id <= 0 || !to || from == to) return id;
    const int as = value_at(f, st, at_place(f, ST_SAME, value_place(f, id), -3, (uint64_t)(uintptr_t)to));
    if (as == id) return id;
    f->numbers.items[as].base = id;
    for (int i = facts_from(st, id); i < st->facts.count && st->facts.items[i].id == id; i++) { // (`as` sorts after them)
        const fact one = st->facts.items[i];
        if (one.of && one.of != LIKELY && one.of != SPAWNED && one.of != ADDED && (one.of != MET || engines(to))) learn(st, as, one.of);
    }
    return as;
}

// What an Add gives entity `id`, and a Remove takes from it again
static void given(flow *f, state *st, const expr *e, const int id)
{
    for (int i = 0; i < e->args.count; i++) {
        const decl *of = e->args.items[i] ? e->args.items[i]->type_decl : NULL;
        if (!of || of->kind != DECL_COMPONENT || of->tick_end) continue;
        const int as = cast_of(f, st, id, e->object->type.of, of);
        if (as == id) continue; // (its own class, or the code's own entity)
        if (e->call == CALL_ADD) learn(st, as, of), learn(st, as, ADDED);
        else if (fact_is(st, as, ADDED)) forget_facts(st, as);
    }
}

// ...so a test of it is one of the entity
static void learn_found(const flow *f, state *st, int id, const decl *of)
{
    learn(st, id, of);
    while (id > 0 && f->numbers.items[id].base) learn(st, id = f->numbers.items[id].base, of);
}

// The number of a list's elements: what is known of that is known of each
static int elements_of(flow *f, const state *st, const int list)
{
    return value_at(f, st, elements_place(f, list));
}

static int fresh_like(flow *f, state *st, const int like)
{
    const int id = number(f);
    learn_same(st, like, id);
    return id;
}

// A list, or the object of one (objects_check.inc), which has it in its one field
static bool is_list(const type t) { return t.kind == TY_LIST || (t.kind == TY_STRUCT && t.decl->is_box && t.decl->fields.items[0].type.kind == TY_LIST); }

// ...that is value `id`, and what is known of its elements
static int list_elements(flow *f, const state *st, const int id, const type t)
{
    const int on = value_place(f, id);
    return elements_of(f, st, t.kind == TY_LIST ? on : field_place(f, on, t.decl->fields.items[0].name));
}

// A list just made, `sure` where it has no element that may be gone
static int made_list(flow *f, state *st, const type t, const bool sure)
{
    const int id = number(f);
    if (sure) learn(st, list_elements(f, st, id, t), SURE);
    return id;
}

typedef struct passed {
    int places[64]; // -1: a value of no place
    int ids[64];
    int self;
} passed;

// What a function's name for an entity (`$1`, `$0.target`, `<Health@{$1}>.next`) is at a call: its number, or -1
static int from_inside(flow *f, const state *st, const passed *with, const char *name)
{
    int base = -1;
    const char *rest = name;
    if (name[0] == '$' && name[1] == 's') {
        base = with->self;
        rest += 2;
    } else if (name[0] == '$') {
        char *end;
        const long i = strtol(name + 1, &end, 10);
        rest = end;
        if (i < 0 || i >= 64) return -1;
        if (!*rest) return with->ids[i];
        base = with->places[i] >= 0 ? with->places[i] : with->ids[i] >= 0 ? value_place(f, with->ids[i]) : -1;
    } else {
        void *of = NULL;
        const char *open = strstr(name, "@{"), *close = NULL;
        if (!open || sscanf(name + 2, "%p", &of) != 1) return -1;
        int depth = 0;
        for (const char *p = open + 1; *p && !close; p++) {
            depth += (*p == '{') - (*p == '}');
            if (!depth) close = p;
        }
        if (!close) return -1;
        const int entity = from_inside(f, st, with, textf("%.*s", (int)(close - open - 2), open + 2));
        if (entity < 0) return -1;
        base = component_place(f, of, entity, name[1] == '!');
        rest = close + 2;
    }
    if (base < 0) return -1;
    while (*rest == '.') {
        const size_t n = strcspn(rest + 1, ".");
        base = field_place(f, base, (str){rest + 1, (int)n});
        rest += 1 + n;
    }
    return value_at(f, st, base);
}

// What a function leaves the entities it was handed with, of what it added
static void given_by(flow *f, state *st, const code_info *info, const passed *with)
{
    for (int i = 0; i < info->leave_count; i++) {
        const int id = from_inside(f, st, with, info->leaves[i].place), as = cast_of(f, st, id, NULL, info->leaves[i].of);
        if (as > 0) learn(st, as, info->leaves[i].of), learn(st, as, ADDED);
    }
}

// `code` calls `callee`
static void call_found(untested *u, code_info *callee, const code_info *code)
{
    const int by = (int)(code - u->infos);
    for (int i = callee->caller_count - 1; i >= 0; i--) {
        if (callee->callers[i] == by) return;
    }
    callee->callers = grown(callee->callers, callee->caller_count, &callee->caller_room, sizeof *callee->callers);
    callee->callers[callee->caller_count++] = by;
}

static bool names_class(const decl *m, const decl *cls)
{
    return cls && cls->kind == DECL_COMPONENT && m->name.len > cls->name.len && memcmp(m->name.ptr, cls->name.ptr, (size_t)cls->name.len) == 0
        && m->name.ptr[cls->name.len] == '_';
}

// Whether the component `arg` a method is handed is another entity's than `id`, which `entity` gives: the Arena of
// `arena.Show(pawn)`, where the pawn is what is asked about
static bool of_another(flow *f, state *st, expr *arg, const expr *entity, const int id)
{
    f->quiet++;
    const int at = place(f, st, arg);
    f->quiet--;
    const place_node *node = at >= 0 ? &f->places.items[at] : NULL;
    if (node && node->kind == ST_HAS) return node->aux != base_of(f, id);
    return node && node->kind == ST_PARAM && !is_own(entity); // The code's own, of whatever it was handed
}

// The class the method `call` runs is written in, where it is one entity `id`, which `entity` gives, has: what its
// reference is of, or what is known of it
static const decl *class_of(flow *f, state *st, const expr *call, const expr *entity, const int id)
{
    const decl *m = call->method;
    if (!m || engines(m)) return NULL;
    for (int i = 0; i < m->params.count; i++) {
        if (!own_class(m, &m->params.items[i])) continue;
        if (i < call->args.count && of_another(f, st, call->args.items[i], entity, id)) return NULL;
        return m->params.items[i].type.decl;
    }
    if (names_class(m, uncast(entity)->type.of)) return uncast(entity)->type.of;
    for (int i = facts_from(st, base_of(f, id)); i < st->facts.count && st->facts.items[i].id == base_of(f, id); i++) {
        const decl *of = st->facts.items[i].of;
        if (of && of != SURE && of != LIKELY && of != MET && of != SPAWNED && of != ADDED && names_class(m, of)) return of;
    }
    return NULL;
}

static bool is_get(const expr *e)
{
    return e && e->kind == E_METHOD && e->call == CALL_WORLD && str_eq_c(e->name, "Get") && e->args.count > 0;
}

// A call of a function with code: what it needs that nothing tested, and the number of what it gives
static int call_of(flow *f, state *st, expr *e)
{
    const decl *m = e->method;
    passed with = {.self = -1};
    for (int i = 0; i < 64; i++) with.places[i] = with.ids[i] = -1;
    const expr *outer_to = f->handed_to, *outer = f->handed;
    if (m->owner && e->kind == E_METHOD && e->object) {
        f->handed_to = e;
        f->handed = e->object;
        with.self = place(f, st, e->object);
    } else if (m->owner) {
        with.self = at_place(f, ST_SELF, -1, 0, 0);
    } else if (e->kind == E_METHOD && e->object && e->object->bind != BIND_NAMESPACE && e->object->bind != BIND_TYPE) {
        (void)value(f, st, e->object);
    }
    bool changes = m->is_mut_method;
    int same = at_place(f, ST_SAME, with.self < 0 ? -1 : settled(f, st, with.self), -1, (uint64_t)(uintptr_t)m);
    // A class's method is handed what the class has beside it (its Transform, its Armor) of the same entity: the class's own
    const int part_was = f->part, part_of_was = f->part_of;
    const decl *part_class_was = f->part_class;
    bool parts = false;
    for (int i = 0; i < e->args.count && !parts; i++) {
        const expr *arg = e->args.items[i];
        if (!is_get(arg)) continue;
        f->quiet++;
        expr *of = ungiven(arg->args.items[0]);
        const int id = value(f, st, of);
        f->quiet--;
        const decl *cls = id > 0 ? class_of(f, st, e, of, id) : NULL;
        if (!cls) continue;
        parts = true;
        f->part_of = base_of(f, id);
        f->part_class = cls;
        f->part = tested(f, st, id, cls, uncast(of)->type.of, arg->at) ? PART_UNHINTED : PART_CLASS;
    }
    int part = f->part;
    for (int i = 0; i < e->args.count; i++) {
        expr *arg = e->args.items[i];
        const param *p = i < m->params.count ? &m->params.items[i] : NULL;
        if (!arg || (p && (p->type.kind == TY_WORLD || p->type.kind == TY_QUERY || p->type.kind == TY_INPUT))) continue;
        f->handed_to = e;
        f->handed = arg;
        if (parts) f->part = is_get(arg) ? part : PART_NONE;
        const bool out = arg->is_out || (p && p->is_out);
        const int at = out || arg->type.kind == TY_COMPONENT || arg->type.kind == TY_STRUCT || arg->type.kind == TY_LIST
            || arg->type.kind == TY_EVENT || (p && p->mode == PARAM_MUT) ? place(f, st, arg) : -1;
        const int id = out ? -1 : at >= 0 ? value_at(f, st, at) : value(f, st, arg);
        // (the first of them says there is none of the class)
        if (part == PART_CLASS && is_get(arg) && at >= 0 && f->places.items[at].kind == ST_HAS && f->places.items[at].aux == f->part_of) part = PART_QUIET;
        if (i < 64) {
            with.places[i] = at;
            with.ids[i] = id;
        }
        if (p && p->mode == PARAM_MUT) changes = true;
        same = at_place(f, ST_SAME, same, id, 0);
    }
    f->handed_to = outer_to;
    f->handed = outer;
    f->part = part_was;
    f->part_of = part_of_was;
    f->part_class = part_class_was;
    code_info *info = info_of(f->u, m);
    if (info && !f->quiet && !st->dead) {
        call_found(f->u, info, f->info);
        for (int i = 0; i < info->need_count; i++) {
            const need n = info->needs[i];
            const int id = from_inside(f, st, &with, n.place);
            expr *arg = n.place[0] == '$' && n.place[1] != 's' && !strchr(n.place, '.') ? e->args.items[atoi(n.place + 1)] : NULL;
            const expr *whose = arg ? ungiven(arg) : NULL;
            // A helper's own needs are met by an entity that is there: which component it reads is its own affair
            if (tested(f, st, id, info->own ? NULL : n.of, whose ? whose->type.of : NULL, e->at)) continue;
            if (info->own || receiver(m, n.place) || hands_on(m)) {
                if (arg && is_entity(arg)) use_of(f, st, arg, whose, id, info->own ? NULL : n.of, e, e, e->at);
                continue;
            }
            const char *outside = st->waited ? NULL : outside_of(f, id);
            const handed mine = outside ? needs(f, outside, n.of)->bad : HANDED_UNTESTED;
            handed bad = f->info->root || f->info->own ? HANDED_UNTESTED : mine;
            if (bad && is_likely(f, st, id, n.of, whose ? whose->type.of : NULL, e->at)) bad = HANDED_LIKELY;
            if (bad > info->needs[i].bad) {
                info->needs[i].bad = bad;
                info->again = true;
            }
        }
    }
    // What it was handed to change is another value now; a component keeps what was tested of its fields, as a test
    // before a call of the class's own method is still one the developer made
    int put[64];
    for (int i = 0; i < 64; i++) put[i] = -1;
    for (int i = 0; i < e->args.count && i < 64; i++) {
        const param *p = i < m->params.count ? &m->params.items[i] : NULL;
        const bool out = e->args.items[i] && (e->args.items[i]->is_out || (p && p->is_out));
        if (with.places[i] >= 0 && (out || (p && p->mode == PARAM_MUT && p->type.kind != TY_COMPONENT && p->type.kind != TY_SINGLETON))) {
            put[i] = number(f);
            put_at(f, st, with.places[i], put[i]);
            // (an engine's query wrote a buffer's elements, and gave how many)
            if (p && p->type.kind == TY_LIST && engines(m)) learn(st, elements_of(f, st, with.places[i]), LIKELY);
        }
    }
    if (e->block) { // Run by the function, as often as it does
        state inside = copy_of(st);
        statement(f, &inside, e->block);
        join(f, st, &inside);
    }
    if (info) given_by(f, st, info, &with);
    if (type_is_entity(e->type) && info) {
        if (info->gives_added && !info->gives_unsure) {
            const int id = number(f);
            learn(st, id, SURE);
            learn(st, id, ADDED);
            return id;
        }
        if (info->gives == GIVES_SURE || info->gives == GIVES_NEVER) {
            const int id = number(f);
            learn(st, id, SURE);
            return id;
        }
        if (info->gives == GIVES_SPAWNED) {
            const int id = number(f);
            learn(st, id, SPAWNED);
            learn(st, id, info->own ? SURE : LIKELY);
            return id;
        }
        if (info->gives == GIVES_PLACE) {
            const int id = from_inside(f, st, &with, info->gives_place);
            if (id >= 0) return id;
        }
    }
    if (is_list(e->type)) return made_list(f, st, e->type, info && !info->gives_loose);
    const int id = changes ? number(f) : value_at(f, st, same);
    if (type_is_entity(e->type) && engines(m)) {
        // The code's own object's part, GetComponent<Collider>(), or what is there where the entity it is of is (its root)
        const char *found = found_by(m);
        const bool its = found && strncmp(found, "GetComponent<", 13) == 0;
        bool there = its || (info && !info->gives_none);
        for (int i = 0; i < e->args.count && i < 64 && there; i++) {
            there = !is_entity(e->args.items[i]) || with.ids[i] == 0 || is_own(e->args.items[i]) || (!its && likely(st, with.ids[i]));
        }
        if (there) learn(st, id, LIKELY);
    }
    // (`bool TryFind(out Enemy found)`: what it says of `found` is of what it put there)
    for (int i = 0; i < 64; i++) {
        if (put[i] >= 0) with.ids[i] = put[i];
    }
    for (int i = 0; info && e->type.kind == TY_BOOL && i < info->say_count; i++) {
        const int said_of = from_inside(f, st, &with, info->says[i].place);
        if (said_of > 0) vec_push(f->truths, ((truth){id, true, {said_of, info->says[i].of}}));
    }
    return id;
}

// What a list's method leaves of what is known of its elements
static int list_call(flow *f, state *st, expr *e)
{
    const int list = place(f, st, e->object);
    if (str_eq_c(e->name, "Sort")) f->sorting++;
    int added = -1;
    for (int i = 0; i < e->args.count; i++) {
        const int id = value(f, st, e->args.items[i]);
        if (is_entity(e->args.items[i])) added = id;
    }
    if (e->block) {
        state inside = copy_of(st);
        statement(f, &inside, e->block);
        join(f, st, &inside);
    }
    if (str_eq_c(e->name, "Sort")) f->sorting--;
    if (list < 0) return number(f);
    const int elements = elements_place(f, list);
    const int were = elements_of(f, st, list);
    if (str_eq_c(e->name, "Add") || str_eq_c(e->name, "Insert") || str_eq_c(e->name, "Push") || str_eq_c(e->name, "Enqueue")) {
        if (added < 0 && !str_eq_c(e->name, "Insert")) return number(f);
        const int now = number(f);
        learn_both(st, now, st, were, st, added);
        // (as an Add of one that is there: a list of entities that all are still is one)
        if (added >= 0 && fact_is(st, were, SURE) && anything_known(st, added)) learn(st, now, SURE);
        // An Add leaves the elements before it where they were
        if (!str_eq_c(e->name, "Insert") && anything_known(st, now) == anything_known(st, were)) return number(f);
        put_at(f, st, elements, now);
    } else if (str_eq_c(e->name, "Clear")) {
        const int now = number(f);
        learn(st, now, SURE);
        put_at(f, st, elements, now);
    } else if (str_eq_c(e->name, "RemoveAt") || str_eq_c(e->name, "Remove") || str_eq_c(e->name, "RemoveLast") || str_eq_c(e->name, "Pop")
               || str_eq_c(e->name, "Dequeue") || str_eq_c(e->name, "Sort") || str_eq_c(e->name, "Reverse") || str_eq_c(e->name, "RemoveAll")
               || str_eq_c(e->name, "Swap") || str_eq_c(e->name, "RemoveSwap") || str_eq_c(e->name, "RemoveRange")) {
        const int now = fresh_like(f, st, were);
        put_at(f, st, elements, now);
    } else if (str_eq_c(e->name, "AddRange") || str_eq_c(e->name, "Resize")) {
        put_at(f, st, elements, number(f));
    }
    if (is_entity(e)) return fresh_like(f, st, were);
    return is_list(e->type) ? made_list(f, st, e->type, fact_is(st, were, SURE)) : number(f);
}

// A World call of an entity: its use, or its test, which `cond` takes from here
static int world_call(flow *f, state *st, expr *e, int *entity)
{
    *entity = -1;
    if (e->args.count == 0) return number(f);
    expr *of = ungiven(e->args.items[0]);
    f->asked += of->maybe;
    const int id = value(f, st, of);
    f->asked -= of->maybe;
    *entity = id;
    const bool edit = str_eq_c(e->name, "Edit");
    if (e->call == CALL_WORLD && str_eq_c(e->name, "TryGet")) {
        const int component = value_at(f, st, component_place(f, e->type_decl, id, e->world_previous));
        for (int i = 1; i < e->args.count; i++) {
            const int at = place(f, st, e->args.items[i]);
            if (at >= 0) put_at(f, st, at, component);
        }
        return number(f);
    }
    if (e->call == CALL_WORLD && (edit || str_eq_c(e->name, "Get") || str_eq_c(e->name, "Set"))) {
        bool gives = false;
        const expr *ran = edit ? edits_call(e, &gives) : NULL;
        const decl *cls = ran ? class_of(f, st, ran, of, id) : NULL;
        const int part_was = f->part, part_of_was = f->part_of;
        const decl *part_class_was = f->part_class;
        if (cls) { // A method's Edits, of its class and of what that has beside it
            f->part_of = base_of(f, id);
            f->part_class = cls;
            f->part = tested(f, st, id, cls, uncast(of)->type.of, e->at) ? PART_UNHINTED : PART_CLASS;
        } else if (edit) {
            f->part = PART_NONE;
        }
        use_of(f, st, e, of, id, e->type_decl, e, NULL, e->at);
        f->part = part_was;
        f->part_of = part_of_was;
        f->part_class = part_class_was;
        for (int i = 1; !edit && i < e->args.count; i++) (void)value(f, st, e->args.items[i]);
        if (!edit || !e->block) return value_at(f, st, component_place(f, e->type_decl, id, false));
        state inside = copy_of(st);
        learn(&inside, id, of->maybe ? SURE : e->type_decl);
        if (cls) learn(&inside, id, cls);
        vec_push(f->edits, e->edit_binding);
        vec_push(f->edit_ids, id);
        statement(f, &inside, e->block);
        f->edits.count--;
        f->edit_ids.count--;
        join(f, st, &inside);
        return number(f);
    }
    if (e->call == CALL_TRANSFORM && (str_eq_c(e->name, "LocalToWorld") || reads_above_alone(e->name))) {
        use_of(f, st, of, of, id, e->type_decl, e, NULL, e->at);
    }
    // What is above it or under it (not the next of one a loop has: that is there)
    if (e->call == CALL_TRANSFORM && (str_eq_c(e->name, "ChildCount") || str_eq_c(e->name, "Child") || str_eq_c(e->name, "FirstChild")
                                      || str_eq_c(e->name, "Parent"))) {
        use_of(f, st, of, of, id, NULL, e, NULL, e->at);
    }
    if (!is_entity(e)) {
        for (int i = 1; i < e->args.count; i++) (void)value(f, st, e->args.items[i]);
        return number(f);
    }
    // (world.Parent(e), world.Child(e, 0): the same entity each time it's asked, till something moves)
    int same = at_place(f, ST_SAME, -1, base_of(f, id), 0);
    for (int i = 1; i < e->args.count; i++) same = at_place(f, ST_SAME, same, value(f, st, e->args.items[i]), 0);
    const int gave = value_at(f, st, field_place(f, same, e->name));
    if (str_eq_c(e->name, "Parent")) f->numbers.items[gave].above = true;
    // (a place among its children the code counted, or the next in a loop a front end wrote over them)
    if (likely(st, id) || str_eq_c(e->name, "FirstChild") || str_eq_c(e->name, "NextSibling")) learn(st, gave, LIKELY);
    return gave;
}

// The place `e` is, going through what it is made of; -1 for a value of none
static int place(flow *f, state *st, expr *e)
{
    if (!e) return -1;
    switch (e->kind) {
    case E_NAME:
        if (e->bind == BIND_FIELD) return field_place(f, at_place(f, ST_SELF, -1, 0, 0), e->name);
        if (e->bind == BIND_LOCAL) return local_place(f, e->out_local && !e->local ? (const void *)e->out_local : (const void *)e->local);
        if (e->bind != BIND_PARAM || !e->param) return -1;
        for (int i = f->edits.count - 1; i >= 0; i--) {
            if (f->edits.items[i] == e->param) return component_place(f, e->param->type.decl, f->edit_ids.items[i], false);
        }
        for (int i = 0; i < f->code->params.count; i++) {
            if (e->param != &f->code->params.items[i]) continue;
            // A system's components are those of the entity it runs for, as a World call of `this` finds them
            if (f->info->runs && f->code->per_entity && e->param->type.kind == TY_COMPONENT) return component_place(f, e->param->type.decl, 0, false);
            return at_place(f, ST_PARAM, -1, i, 0);
        }
        return at_place(f, ST_LOCAL, -1, 0, (uint64_t)(uintptr_t)e->param);
    case E_MEMBER: {
        if (!e->object) return -1;
        if (e->swizzle_len) { // Its parts, a value of their own
            (void)value(f, st, e->object);
            return -1;
        }
        if (e->object->bind == BIND_NAMESPACE || e->object->bind == BIND_TYPE || e->enum_member || e->c_constant) return -1;
        const str name = e->field ? e->field->name : e->member;
        if (e->object->type.kind != TY_LIST && is_list(e->object->type)) return field_place(f, value_place(f, value(f, st, e->object)), name); // (The object, whichever place it's read from)
        const int on = place(f, st, e->object);
        return field_place(f, on >= 0 ? on : value_place(f, number(f)), name);
    }
    case E_INDEX: {
        const int on = place(f, st, e->object);
        const int at = value(f, st, e->lhs);
        return on < 0 ? -1 : at_place(f, ST_ELEMENT, on, at, (uint64_t)elements_of(f, st, on));
    }
    case E_METHOD:
        if (e->call == CALL_WORLD && str_eq_c(e->name, "Get")) {
            int entity;
            (void)world_call(f, st, e, &entity);
            return component_place(f, e->type_decl, entity, e->world_previous);
        }
        break;
    default: break;
    }
    return value_place(f, value(f, st, e));
}

// The entity a World call asks about and what it asks, for one that is a test
static bool asks(const expr *e, const decl **of)
{
    if (e->kind != E_METHOD) return false;
    if (e->call == CALL_EXISTS) {
        *of = NULL;
        return true;
    }
    if (e->call != CALL_WORLD || !(str_eq_c(e->name, "Has") || str_eq_c(e->name, "TryGet"))) return false;
    *of = e->type_decl;
    return true;
}

// Whether each entity in an element of a list, a struct of an engine's (what a cast of all it meets gave), is there
static bool hits_there(const state *st, const type t, const int elements)
{
    return t.kind == TY_STRUCT && engines(t.decl) && fact_is(st, elements, SURE);
}

// What a call that isn't the game's says of what it wrote where it gives true: a cast or a query of the engine's that hit
// (`if (physics.Raycast(..., out var hit)) hit.entity`) gives what it hit
static void hit_says(flow *f, state *st, const expr *e, const int id)
{
    if (e->type.kind != TY_BOOL || (e->method && !engines(e->method))) return;
    for (int i = 0; i < e->args.count; i++) {
        expr *out = e->args.items[i];
        if (!out || !out->is_out) continue;
        const int at = place(f, st, out);
        if (at < 0) continue;
        if (is_entity(out)) vec_push(f->truths, ((truth){id, true, {value_at(f, st, at), MET}}));
        for (int k = 0; out->type.kind == TY_STRUCT && out->type.decl && k < out->type.decl->fields.count; k++) {
            const field *fd = &out->type.decl->fields.items[k];
            if (type_is_entity(fd->type)) vec_push(f->truths, ((truth){id, true, {value_at(f, st, field_place(f, at, fd->name)), MET}}));
        }
    }
}

// The entity `e` gives was found there, so what it was read from was too: `target?.next != null`, a Get of target's `next`
static void learn_read_from(flow *f, state *st, const expr *e)
{
    f->quiet++;
    for (e = uncast(e); e->kind == E_MEMBER && is_get(e->object) && !e->object->world_previous; e = uncast(e->object->args.items[0])) {
        expr *from = e->object->args.items[0];
        const expr_kind kind = uncast(from)->kind;
        if (kind != E_NAME && kind != E_MEMBER) break; // (A call isn't made again)
        learn_found(f, st, value(f, st, from), e->object->type_decl);
    }
    f->quiet--;
}

// The bool field at `at`, one of a component's or of a method's own class, as what may keep a test: NULL for no such
static kept_test *test_of(flow *f, const state *st, const expr *e, const int at, const bool make)
{
    const decl *in = e->kind == E_MEMBER ? e->object->type.decl : e->kind == E_NAME && e->bind == BIND_FIELD ? f->code->owner : NULL;
    if (e->type.kind != TY_BOOL || !in || at < 0 || f->places.items[settled(f, st, at)].kind != ST_FIELD) return NULL;
    const str name = f->words.items[f->places.items[settled(f, st, at)].key];
    untested *u = f->u;
    for (int i = 0; i < u->test_count; i++) {
        if (u->tests[i].in == in && str_eq_c(name, u->tests[i].field)) return &u->tests[i];
    }
    if (!make) return NULL;
    u->tests = grown(u->tests, u->test_count, &u->test_room, sizeof *u->tests);
    u->tests[u->test_count] = (kept_test){.in = in, .field = kept(str_to_cstr(name))};
    return &u->tests[u->test_count++];
}

// `place` by its path from `above`, fields alone, or NULL
static const char *path_under(const flow *f, const int place, const int above)
{
    const char *path = NULL;
    for (int at = place; at != above; at = f->places.items[at].up) {
        if (at < 0 || f->places.items[at].kind != ST_FIELD) return NULL;
        const str name = f->words.items[f->places.items[at].key];
        path = path ? textf(STR_FMT ".%s", STR_ARG(name), path) : textf(STR_FMT, STR_ARG(name));
    }
    return path;
}

// Value `id` goes in the bool field at `at`: what is so of the fields beside it where it is true
static void keep_test(flow *f, state *st, const expr *target, const expr *from, const int at, const int id)
{
    if (f->quiet || st->dead || (from && from->kind == E_BOOL && !from->bool_value)) return;
    kept_test *test = test_of(f, st, target, at, true);
    if (!test) return;
    const int above = f->places.items[settled(f, st, at)].up;
    state yes = copy_of(st);
    for (int i = 0; i < f->truths.count; i++) {
        if (f->truths.items[i].id == id && f->truths.items[i].when) learn_found(f, &yes, f->truths.items[i].says.id, f->truths.items[i].says.of);
    }
    VEC(said) now = {0};
    for (int i = 0; i < yes.facts.count; i++) {
        const fact one = yes.facts.items[i];
        const int place = one.id > 0 ? f->numbers.items[base_of(f, one.id)].place : -1;
        const char *path = place >= 0 && base_of(f, value_at(f, st, place)) == base_of(f, one.id) ? path_under(f, settled(f, st, place), above) : NULL;
        if (path) vec_push(now, ((said){path, one.of}));
    }
    for (int i = 0; i < yes.held.count; i++) {
        const char *path = likely(&yes, yes.held.items[i].id) ? path_under(f, yes.held.items[i].place, above) : NULL;
        if (path) vec_push(now, ((said){path, NULL}));
    }
    int left = 0;
    for (int i = 0; i < (test->said ? test->say_count : now.count); i++) {
        const char *path = test->said ? test->says[i].place : now.items[i].place;
        bool still = !test->said;
        for (int k = 0; k < now.count && !still; k++) still = strcmp(now.items[k].place, path) == 0;
        for (int k = 0; k < left && still && !test->said; k++) still = strcmp(test->says[k].place, path) != 0;
        if (test->said) {
            if (still) test->says[left++] = test->says[i];
            else free(test->says[i].place);
        } else if (still) {
            test->says = grown(test->says, left, &test->say_room, sizeof *test->says);
            test->says[left++] = (need){.place = kept(path)};
        }
    }
    test->say_count = left;
    test->said = true;
}

// ...and where the game's code reads it as true, each is likely there still: a tick later it may be gone, so the game says
// so then, and an editor has no hint of it
static void read_test(flow *f, state *st, const expr *e, const int at, const int id)
{
    const kept_test *test = f->u->keeping || !f->u->test_count ? NULL : test_of(f, st, e, at, false);
    for (int i = 0; test && i < test->say_count; i++) {
        int beside = f->places.items[settled(f, st, at)].up;
        for (const char *from = test->says[i].place; from;) {
            const char *dot = strchr(from, '.');
            beside = field_place(f, beside, (str){from, dot ? (int)(dot - from) : (int)strlen(from)});
            from = dot ? dot + 1 : NULL;
        }
        vec_push(f->truths, ((truth){id, true, {value_at(f, st, beside), LIKELY}}));
    }
}

static void bool_says(flow *f, const int id, const state *before, const state *yes, const state *no)
{
    for (int side = 0; side < 2; side++) {
        const state *after = side ? yes : no;
        for (int i = 0; !after->dead && i < after->facts.count; i++) {
            const fact one = after->facts.items[i];
            if (!fact_is(before, one.id, one.of)) vec_push(f->truths, ((truth){id, side != 0, one}));
        }
    }
}

// A list's method with a block, the loop it is (list_blocks.inc), then the local its answer is in. The elements a
// RemoveAll leaves are what its block found of those it kept: where its loop's last line moves one down
static int list_block(flow *f, state *st, expr *e)
{
    const stmt *const was = f->keeping;
    const stmt *line = NULL;
    for (int i = 0; str_eq_c(e->name, "RemoveAll") && i < e->block->stmts.count; i++) {
        const stmt *loop = e->block->stmts.items[i];
        if (loop->kind == S_FOR && loop->then_stmt->stmts.count) line = loop->then_stmt->stmts.items[loop->then_stmt->stmts.count - 1];
    }
    f->keeping = line;
    f->keeps.count = 0;
    for (int i = 0; i < e->block->stmts.count && !st->dead; i++) statement(f, st, e->block->stmts.items[i]);
    f->keeping = was;
    const int id = e->lhs && !st->dead ? value(f, st, e->lhs) : number(f);
    if (line) {
        const stmt *moved = line->then_stmt->stmts.items[0]->then_stmt; // `items[kept] = items[place];`
        const int list = place(f, st, moved->value->object), now = number(f);
        for (int i = 0; i < f->keeps.count; i++) learn(st, now, f->keeps.items[i]);
        if (list >= 0) put_at(f, st, elements_place(f, list), now);
    }
    return id;
}

// The number of what `e` gives, going through it as it runs
static int value(flow *f, state *st, expr *e)
{
    if (!e) return -1;
    switch (e->kind) {
    case E_THIS: return e->type.kind == TY_STRUCT ? -1 : 0; // (An object's method has its object)
    case E_INT:
    case E_BOOL:
    case E_FLOAT:
    case E_STRING:
        return e->kind == E_INT ? value_at(f, st, at_place(f, ST_SAME, -1, -2, (uint64_t)e->int_value)) : number(f);
    case E_DEFAULT:
        if (is_list(e->type)) return made_list(f, st, e->type, true);
        return number(f);
    case E_NAME:
    case E_MEMBER:
    case E_INDEX: {
        const int at = place(f, st, e);
        if (at < 0) return number(f);
        const int id = value_at(f, st, at);
        if (e->type.kind == TY_BOOL) read_test(f, st, e, at, id);
        if (!is_entity(e)) return id;
        // A row of a query is there while the code runs, so is what an engine's own event says it met, and an element is
        // what its list's are
        const expr *object = e->object;
        const decl *in = object ? object->type.decl : NULL;
        if (e->kind == E_MEMBER && in && in->query_row && str_eq_c(e->member, "entity")) {
            learn(st, id, NULL);
            for (int i = 0; in->query_source && i < in->query_source->query.count; i++) {
                const param *has = &in->query_source->query.items[i];
                if (has->mode != PARAM_WITHOUT && has->type.kind == TY_COMPONENT) learn(st, id, has->type.decl);
            }
        }
        if (e->kind == E_MEMBER && in && object->type.kind == TY_EVENT && engines(in)) learn(st, id, MET);
        if (e->kind == E_MEMBER && in) {
            const int up = f->places.items[settled(f, st, at)].up;
            if (up >= 0 && f->places.items[up].kind == ST_ELEMENT && hits_there(st, object->type, (int)f->places.items[up].key)) learn(st, id, MET);
        }
        if (e->kind == E_INDEX && object && object->type.kind == TY_LIST) {
            learn_same(st, (int)f->places.items[at].key, id);
        }
        return id;
    }
    case E_CALL:
    case E_METHOD: {
        if (e->call == CALL_CONSTRUCT && e->ctor == CTOR_ENTITY_OF) {
            const int id = value(f, st, e->args.items[0]);
            return e->given_as ? id : cast_of(f, st, id, e->args.items[0]->type.of, e->type.of);
        }
        if ((e->call == CALL_FUNCTION || e->call == CALL_METHOD) && e->method) {
            const int id = call_of(f, st, e);
            hit_says(f, st, e, id);
            return id;
        }
        if (e->call == CALL_WORLD || e->call == CALL_EXISTS || e->call == CALL_TRANSFORM) {
            int entity;
            const int id = world_call(f, st, e, &entity);
            const decl *of;
            if (asks(e, &of)) vec_push(f->truths, ((truth){id, true, {entity, of}}));
            return id;
        }
        if (e->call == CALL_EXPECTED) { // A helper's: whoever calls it is to have an entity there
            expr *of = ungiven(e->args.items[0]);
            const int id = value(f, st, of);
            use_of(f, st, of, of, id, NULL, e, NULL, e->at);
            return id;
        }
        if (e->call == CALL_LIST && e->object) return list_call(f, st, e);
        int to = -1; // The entity it adds something to, or takes it from
        if (e->kind == E_METHOD && e->object && e->object->bind != BIND_NAMESPACE && e->object->bind != BIND_TYPE) {
            const int on = value(f, st, e->object);
            if (e->call == CALL_ADD || e->call == CALL_REMOVE) to = on;
            if (e->call == CALL_DESTROY || e->call == CALL_ADD || e->call == CALL_REMOVE || e->call == CALL_PARENT) {
                use_of(f, st, e->object, e->object, on, NULL, e, NULL, e->at);
            }
        }
        for (int i = 0; i < e->args.count; i++) {
            expr *arg = e->args.items[i];
            if (!arg) continue;
            if (arg->is_out) {
                const int at = place(f, st, arg);
                if (at >= 0) put_at(f, st, at, number(f));
            } else {
                const int id = value(f, st, arg);
                const bool given = e->call == CALL_PARENT && i == 0 && arg->kind != E_DEFAULT && !f->numbers.items[base_of(f, id)].above;
                if (given) use_of(f, st, arg, arg, id, NULL, e, NULL, e->at);
            }
        }
        if (e->priority_arg) (void)value(f, st, e->priority_arg);
        if (e->block) {
            state inside = copy_of(st);
            statement(f, &inside, e->block);
            join(f, st, &inside);
        }
        const int id = number(f);
        if (e->call == CALL_SPAWN || e->call == CALL_LOAD || e->call == CALL_SCENE_OF) learn(st, id, SURE);
        if (e->call == CALL_SPAWN) learn(st, id, SPAWNED);
        if (to >= 0) given(f, st, e, to);
        hit_says(f, st, e, id);
        return id;
    }
    case E_BINARY:
        if ((e->op == T_AND || e->op == T_OR || ((e->op == T_EQ || e->op == T_NE) && type_is_entity(e->lhs->type))) && !e->method) {
            const state before = copy_of(st);
            state yes, no;
            cond(f, st, e, &yes, &no);
            const int id = number(f);
            bool_says(f, id, &before, &yes, &no);
            *st = yes;
            join(f, st, &no);
            return id;
        }
        {
            const int a = value(f, st, e->lhs), b = value(f, st, e->rhs);
            return value_at(f, st, at_place(f, ST_SAME, at_place(f, ST_SAME, -1, a, (uint64_t)e->op), b, 1));
        }
    case E_UNARY: {
        const int a = value(f, st, e->lhs);
        const int id = number(f);
        if (e->op == T_NOT && !e->method) {
            for (int i = 0, count = f->truths.count; i < count; i++) {
                const truth one = f->truths.items[i];
                if (one.id == a) vec_push(f->truths, ((truth){id, !one.when, one.says}));
            }
        }
        return id;
    }
    case E_CONDITIONAL: {
        state yes, no;
        cond(f, st, e->cond, &yes, &no);
        const int a = value(f, &yes, e->lhs), b = value(f, &no, e->rhs);
        state out = yes;
        join(f, &out, &no);
        *st = out;
        const int id = number(f);
        if (yes.dead) learn_same(st, b, id);
        else if (no.dead) learn_same(st, a, id);
        else learn_both(st, id, &yes, a, &no, b);
        // (`e.Has<Shield>() ? Entity<Shield>(e) : default`: where that is one, `e` has it)
        for (int i = facts_from(&yes, a); a > 0 && e->rhs->kind == E_DEFAULT && i < yes.facts.count && yes.facts.items[i].id == a; i++) {
            if (is_class(yes.facts.items[i].of)) vec_push(f->truths, ((truth){id, true, yes.facts.items[i]}));
        }
        return id;
    }
    case E_SWITCH: {
        (void)value(f, st, e->object);
        state after = nowhere();
        for (int i = 0; i < e->args.count; i++) {
            state arm = copy_of(st);
            (void)value(f, &arm, e->args.items[i]);
            join(f, &after, &arm);
        }
        *st = after;
        return number(f);
    }
    case E_COALESCE: {
        (void)value(f, st, e->lhs);
        state right = copy_of(st);
        (void)value(f, &right, e->rhs);
        join(f, st, &right);
        return number(f);
    }
    case E_AWAIT:
        (void)value(f, st, e->lhs);
        forget_waited(st);
        return number(f);
    case E_STEP: {
        if (e->object) { // A property's: what its setter does
            (void)value(f, st, e->object);
            return number(f);
        }
        const int at = place(f, st, e->lhs);
        const int id = number(f);
        if (at >= 0) put_at(f, st, at, id);
        return id;
    }
    case E_IS:
    case E_TRY:
    case E_DEFAULTED:
        (void)value(f, st, e->lhs);
        return number(f);
    case E_BLOCK: return list_block(f, st, e);
    case E_LIST: {
        const int id = made_list(f, st, (type){TY_LIST}, true);
        const int elements = elements_place(f, value_place(f, id));
        if (e->sized) put_at(f, st, elements, number(f));
        for (int i = 0; i < e->args.count; i++) {
            const int one = value(f, st, e->args.items[i]);
            if (e->sized || !is_entity(e->args.items[i])) continue;
            const int were = value_at(f, st, elements), now = number(f);
            learn_both(st, now, st, were, st, one);
            put_at(f, st, elements, now);
        }
        return id;
    }
    case E_LITERAL: {
        int one = -1;
        for (int i = 0; i < e->inits.count; i++) one = value(f, st, e->inits.items[i].value);
        const int id = number(f);
        if (one >= 0 && is_list(e->type)) put_at(f, st, field_place(f, value_place(f, id), e->type.decl->fields.items[0].name), one); // (The list itself)
        return id;
    }
    case E_INTERP:
        for (int i = 0; i < e->args.count; i++) (void)value(f, st, e->args.items[i]);
        return number(f);
    default: return number(f);
    }
}

// ...and what the value or the entity `id` says, where it is true, or there, in `yes`, and where it isn't in `no`
static void learn_truths(const flow *f, const int id, state *yes, state *no)
{
    for (int i = 0; i < f->truths.count; i++) {
        const truth one = f->truths.items[i];
        if (one.id == id) learn_found(f, one.when ? yes : no, one.says.id, one.says.of);
    }
}

// `st` as it is where `e` is true, and where it is false
static void cond(flow *f, state *st, expr *e, state *yes, state *no)
{
    const decl *of;
    if (e->kind == E_UNARY && e->op == T_NOT && !e->method) {
        cond(f, st, e->lhs, no, yes);
        return;
    }
    if (e->kind == E_BINARY && (e->op == T_AND || e->op == T_OR) && !e->method) {
        state left_yes, left_no, right_yes, right_no;
        cond(f, st, e->lhs, &left_yes, &left_no);
        const bool both = e->op == T_AND;
        cond(f, both ? &left_yes : &left_no, e->rhs, &right_yes, &right_no);
        *yes = right_yes;
        *no = right_no;
        join(f, both ? no : yes, both ? &left_no : &left_yes);
        return;
    }
    if (e->kind == E_BOOL) {
        *yes = e->bool_value ? copy_of(st) : nowhere();
        *no = e->bool_value ? nowhere() : copy_of(st);
        return;
    }
    if (e->kind == E_CONDITIONAL) {
        state first, second, other_yes, other_no;
        cond(f, st, e->cond, &first, &second);
        cond(f, &first, e->lhs, yes, no);
        cond(f, &second, e->rhs, &other_yes, &other_no);
        join(f, yes, &other_yes);
        join(f, no, &other_no);
        return;
    }
    if (asks(e, &of)) {
        int id;
        (void)world_call(f, st, e, &id);
        *yes = copy_of(st);
        *no = copy_of(st);
        learn_found(f, yes, id, of);
        learn_truths(f, id, yes, no);
        learn_read_from(f, yes, ungiven(e->args.items[0]));
        return;
    }
    if (e->kind == E_BINARY && (e->op == T_EQ || e->op == T_NE) && !e->method && is_entity(e->lhs)) {
        const int a = value(f, st, e->lhs), b = value(f, st, e->rhs);
        *yes = copy_of(st);
        *no = copy_of(st);
        state *same = e->op == T_EQ ? yes : no, *other = e->op == T_EQ ? no : yes;
        const bool none_a = e->lhs->kind == E_DEFAULT, none_b = e->rhs->kind == E_DEFAULT;
        if (none_a || none_b) {
            // (a page's `x !== null` is as true of an object that was destroyed: a use after it says so as the game runs)
            learn(other, none_a ? b : a, diag_host_of(e->at) == DIAG_HOST_WEB ? LIKELY : NULL);
            learn_truths(f, none_a ? b : a, other, same);
            learn_read_from(f, other, none_a ? e->rhs : e->lhs);
        } else {
            learn_same(same, a, b);
            learn_same(same, b, a);
            if (a == 0) learn(same, b, SURE);
            if (b == 0) learn(same, a, SURE);
        }
        return;
    }
    const int id = value(f, st, e);
    *yes = copy_of(st);
    *no = copy_of(st);
    learn_truths(f, id, yes, no);
}

// A loop's body, from `head`: what it leaves where it ends (`out`), going through it until what its start knows stays
static void looped(flow *f, state *head, expr *when, stmt *body, stmt *step, stmt *each, state *out)
{
    for (int round = 0; round < (f->quiet ? 1 : 4); round++) {
        f->quiet++;
        state yes, no, breaks = nowhere(), continues = nowhere();
        state start = copy_of(head);
        if (when) cond(f, &start, when, &yes, &no);
        else yes = start;
        if (each) put_at(f, &yes, local_place(f, each), number(f));
        vec_push(f->loops, ((loop){&breaks, &continues, false}));
        statement(f, &yes, body);
        f->loops.count--;
        join(f, &continues, &yes);
        if (step) statement(f, &continues, step);
        f->quiet--;
        if (!join(f, head, &continues)) break;
    }
    state yes, no, breaks = nowhere(), continues = nowhere();
    state start = copy_of(head);
    if (when) {
        cond(f, &start, when, &yes, &no);
    } else {
        yes = start;
        no = each ? copy_of(head) : nowhere();
    }
    if (each) {
        const int id = number(f);
        put_at(f, &yes, local_place(f, each), id);
        if (each->value && each->value->type.kind == TY_LIST) {
            const int list = place(f, &yes, each->value);
            const int elements = list >= 0 ? elements_of(f, &yes, list) : -1;
            if (elements >= 0 && type_is_entity(each->type)) learn_same(&yes, elements, id);
            for (int k = 0; elements >= 0 && hits_there(&yes, each->type, elements) && k < each->type.decl->fields.count; k++) {
                const field *fd = &each->type.decl->fields.items[k];
                if (type_is_entity(fd->type)) learn(&yes, value_at(f, &yes, field_place(f, local_place(f, each), fd->name)), MET);
            }
        }
    }
    vec_push(f->loops, ((loop){&breaks, &continues, false}));
    statement(f, &yes, body);
    f->loops.count--;
    join(f, &continues, &yes);
    if (step) statement(f, &continues, step);
    if (each) join(f, &no, &continues);
    *out = no;
    join(f, out, &breaks);
}

// What is so where a function that gives a bool gives true, of what its callers named: what each `return` that may give it
// says, in `yes` (a field it changes says what it holds then)
static void says_true(flow *f, const state *yes)
{
    if (f->info->runs || f->quiet || yes->dead) return;
    const bool web = diag_host_of(f->code->at) == DIAG_HOST_WEB; // (whose `!== null` is LIKELY: cond)
    VEC(said) now = {0};
    for (int i = 0; i < yes->facts.count && !yes->waited; i++) {
        const fact one = yes->facts.items[i];
        if (one.id == 0 || one.of == SPAWNED || one.of == ADDED || (one.of == LIKELY && !web)) continue;
        const int place = f->numbers.items[base_of(f, one.id)].place;
        const int put = place >= 0 ? held_id(yes, settled(f, yes, place)) : -1;
        const char *name = put < 0 || put == one.id ? place_outside(f, place) : NULL;
        if (name) vec_push(now, ((said){name, one.of}));
    }
    for (int i = 0; i < yes->held.count && !yes->waited; i++) {
        const int id = yes->held.items[i].id;
        const char *name = (web ? likely : anything_known)(yes, id) ? place_outside(f, yes->held.items[i].place) : NULL;
        for (int k = facts_from(yes, id); name && k < yes->facts.count && yes->facts.items[k].id == id; k++) {
            if (yes->facts.items[k].of != SPAWNED && yes->facts.items[k].of != ADDED && (yes->facts.items[k].of != LIKELY || web)) vec_push(now, ((said){name, yes->facts.items[k].of}));
        }
    }
    // An engine's hit that met something met it whole: its body as its collider
    for (int i = 0, count = now.count; i < count; i++) {
        const char *dot = strchr(now.items[i].place, '.');
        const int at = now.items[i].place[0] == '$' && now.items[i].place[1] != 's' && dot && !strchr(dot + 1, '.') ? atoi(now.items[i].place + 1) : -1;
        if (at < 0 || at >= f->code->params.count) continue;
        const type of = f->code->params.items[at].type;
        for (int k = 0; of.kind == TY_STRUCT && engines(of.decl) && k < of.decl->fields.count; k++) {
            const field *fd = &of.decl->fields.items[k];
            if (type_is_entity(fd->type)) vec_push(now, ((said){textf("$%d." STR_FMT, at, STR_ARG(fd->name)), MET}));
        }
    }
    if (!f->gave_true) {
        f->gave_true = true;
        for (int i = 0; i < now.count; i++) vec_push(f->says, now.items[i]);
        return;
    }
    int left = 0;
    for (int i = 0; i < f->says.count; i++) {
        said was = f->says.items[i];
        bool any = false, same = false, sure = was.of != LIKELY;
        for (int k = 0; k < now.count; k++) {
            if (strcmp(now.items[k].place, was.place) != 0) continue;
            any = true;
            same |= now.items[k].of == was.of;
            sure &= now.items[k].of != LIKELY;
        }
        if (!any) continue;
        if (!same) was.of = sure ? NULL : LIKELY;
        f->says.items[left++] = was;
    }
    f->says.count = left;
}

// What a way out of a function leaves the entities its callers named with, of what it added
static void leaves(flow *f, const state *st)
{
    if (f->info->runs || f->quiet || st->dead) return;
    saids now = {0};
    for (int i = 0; i < st->facts.count && !st->waited; i++) {
        const fact one = st->facts.items[i];
        const char *name = is_class(one.of) && fact_is(st, one.id, ADDED) ? outside_of(f, one.id) : NULL;
        if (name) vec_push(now, ((said){name, one.of}));
    }
    if (!f->left) {
        f->left = true;
        f->leaves = now;
        return;
    }
    int left = 0;
    for (int i = 0; i < f->leaves.count; i++) {
        bool too = false;
        for (int k = 0; k < now.count && !too; k++) too = now.items[k].of == f->leaves.items[i].of && strcmp(now.items[k].place, f->leaves.items[i].place) == 0;
        if (too) f->leaves.items[left++] = f->leaves.items[i];
    }
    f->leaves.count = left;
}

// ...each kept once the function was gone through, and what calls it gone through again where that is other than it was
static void keep(const flow *f, const saids *now, need **list, int *count, int *room)
{
    bool same = *count == now->count;
    for (int i = 0; i < now->count && same; i++) same = (*list)[i].of == now->items[i].of && strcmp((*list)[i].place, now->items[i].place) == 0;
    if (same) return;
    for (int i = 0; i < *count; i++) free((*list)[i].place);
    *count = 0;
    for (int i = 0; i < now->count; i++) {
        *list = grown(*list, *count, room, sizeof **list);
        (*list)[(*count)++] = (need){.place = kept(now->items[i].place), .of = now->items[i].of};
    }
    callers_again(f->u, f->info);
}

static void returns(flow *f, state *st, const expr *e, const int id)
{
    code_info *info = f->info;
    if (info->runs || f->quiet || st->dead) return;
    if (is_list(e->type)) {
        if (!info->gives_loose && !fact_is(st, list_elements(f, st, id, e->type), SURE)) {
            info->gives_loose = true;
            callers_again(f->u, info);
        }
        return;
    }
    if (!is_entity(e)) return;
    // (`if (other.Has<Shield>()) return other's; return other.Add<Shield>();`: it has one, whichever it is)
    if (fact_is(st, id, ADDED) ? !info->gives_added : !info->gives_unsure && !tested(f, st, id, e->type.of, e->type.of, e->at)) {
        *(fact_is(st, id, ADDED) ? &info->gives_added : &info->gives_unsure) = true;
        callers_again(f->u, info);
    }
    if (info->own && !info->gives_none && !likely(st, id)) {
        info->gives_none = true;
        callers_again(f->u, info);
    }
    const char *outside = outside_of(f, id);
    const given_kind gives = fact_is(st, id, SPAWNED) ? GIVES_SPAWNED : id == 0 || fact_is(st, id, SURE) ? GIVES_SURE : outside ? GIVES_PLACE : GIVES_ANY;
    const given_kind was = info->gives;
    if (was == GIVES_NEVER) {
        info->gives = gives;
        if (gives == GIVES_PLACE) info->gives_place = kept(outside);
    } else if ((was == GIVES_SURE && gives == GIVES_SPAWNED) || (was == GIVES_SPAWNED && gives == GIVES_SURE)) {
        info->gives = GIVES_SPAWNED;
    } else if (was != gives || (gives == GIVES_PLACE && strcmp(info->gives_place, outside) != 0)) {
        info->gives = GIVES_ANY;
    }
    if (info->gives != was) callers_again(f->u, info);
}

// What an Edit's code reads through the World is worked out before it, on lines of its own a front end wrote at the
// Edit's place: a `Maybe`'s, the developer's test covers those too, and any other's the Edit says itself, but for what the
// entity's class has beside it (`f->part`). The entity's number where such lines start at `from`, and the Edit's place in
// `end`; -1 for none
static int read_before(flow *f, state *st, const stmt *block, const int from, int *end)
{
    int i = from;
    while (i < block->stmts.count && block->stmts.items[i]->kind == S_VAR) i++;
    if (i == from || i == block->stmts.count) return -1;
    const stmt *edit = block->stmts.items[i];
    const expr *e = edit->kind == S_EXPR ? edit->value : NULL;
    if (!e || e->call != CALL_WORLD || !str_eq_c(e->name, "Edit")) return -1;
    const str none = {0};
    const diag_name there = diag_named(edit->at, none), here = diag_named(block->stmts.items[from]->at, none);
    if (!there.file || !here.file || strcmp(there.file, here.file) != 0 || there.line != here.line) return -1;
    *end = i;
    f->quiet++;
    expr *of = ungiven(e->args.items[0]);
    const int id = value(f, st, of);
    f->quiet--;
    bool gives = false;
    const expr *ran = edits_call(e, &gives);
    const decl *cls = ran ? class_of(f, st, ran, of, id) : NULL;
    f->part = !of->maybe && tested(f, st, id, cls ? cls : e->type_decl, uncast(of)->type.of, e->at) ? PART_UNHINTED : PART_QUIET;
    return base_of(f, id);
}

static void statement(flow *f, state *st, stmt *s)
{
    if (!s || st->dead) return;
    switch (s->kind) {
    case S_BLOCK:
        for (int i = 0, end = -1; i < s->stmts.count && !st->dead; i++) {
            if (i > end) {
                const int id = read_before(f, st, s, i, &end);
                if (id > 0) f->part_of = id;
                else f->part = PART_NONE;
            }
            if (i >= end) f->part = PART_NONE;
            statement(f, st, s->stmts.items[i]);
        }
        for (int i = 0; i < s->stmts.count && !st->dead; i++) { // Its locals end here
            if (s->stmts.items[i]->kind == S_VAR) forget_under(f, st, local_place(f, s->stmts.items[i]));
        }
        break;
    case S_IF: {
        state yes, no;
        cond(f, st, s->cond, &yes, &no);
        if (s == f->keeping && is_entity(s->then_stmt->stmts.items[0]->then_stmt->value)) {
            const int id = value(f, &yes, s->then_stmt->stmts.items[0]->then_stmt->value);
            f->keeps.count = 0;
            for (int i = facts_from(&yes, id); i < yes.facts.count && yes.facts.items[i].id == id; i++) vec_push(f->keeps, yes.facts.items[i].of);
        }
        statement(f, &yes, s->then_stmt);
        statement(f, &no, s->else_stmt);
        *st = yes;
        join(f, st, &no);
        break;
    }
    case S_WHILE:
    case S_FOR: {
        statement(f, st, s->init);
        state head = copy_of(st);
        looped(f, &head, s->cond, s->then_stmt, s->step, NULL, st);
        break;
    }
    case S_FOREACH:
    case S_PARALLEL: {
        if (s->by) (void)value(f, st, s->by);
        if (s->offset) (void)value(f, st, s->offset);
        if (s->value && !s->query) (void)value(f, st, s->value);
        state head = copy_of(st);
        looped(f, &head, NULL, s->then_stmt, NULL, s, st);
        break;
    }
    case S_SWITCH: {
        (void)value(f, st, s->cond);
        state after = nowhere();
        bool has_default = false;
        vec_push(f->loops, ((loop){&after, NULL, true}));
        for (int i = 0; i < s->cases.count; i++) {
            const switch_case *section = &s->cases.items[i];
            for (int k = 0; k < section->labels.count; k++) has_default |= section->labels.items[k] == NULL;
            state inside = copy_of(st);
            for (int k = 0; k < section->body.count; k++) statement(f, &inside, section->body.items[k]);
            join(f, &after, &inside);
        }
        f->loops.count--;
        if (!has_default) join(f, &after, st);
        *st = after;
        break;
    }
    case S_VAR: {
        const bool maybe = s->value && s->value->maybe; // Whose a call `at Maybe(...)` is, worked out before it (given.inc)
        f->asked += maybe;
        const int id = s->value ? value(f, st, s->value) : number(f);
        f->asked -= maybe;
        const int at = local_place(f, s);
        put_at(f, st, at, id);
        if (!s->value && is_list(s->type)) put_at(f, st, at, made_list(f, st, s->type, true));
        break;
    }
    case S_ASSIGN:
        if (s->property_set) {
            (void)value(f, st, s->property_set);
            break;
        }
        {
            const int id = s->value ? value(f, st, s->value) : number(f);
            expr *target = s->target;
            int at = place(f, st, target);
            if (at < 0) break;
            if (target->kind == E_INDEX) { // Any other element may be the one
                const place_node was = f->places.items[at];
                const int now = number(f);
                if (is_entity(target)) learn_both(st, now, st, (int)was.key, st, id);
                put_at(f, st, elements_place(f, was.up), now);
                at = at_place(f, ST_ELEMENT, was.up, was.aux, (uint64_t)now);
            }
            if (target->type.kind == TY_BOOL && target->kind != E_INDEX) {
                f->info->keeps = true;
                if (f->u->keeping) keep_test(f, st, target, s->op == T_ASSIGN ? s->value : NULL, at, s->op == T_ASSIGN ? id : -1);
            }
            put_at(f, st, at, s->op == T_ASSIGN ? id : number(f));
        }
        break;
    case S_EXPR:
        if (s->value) (void)value(f, st, s->value);
        break;
    case S_RETURN:
        if (s->value && s->value->type.kind == TY_BOOL) {
            state yes, no;
            cond(f, st, s->value, &yes, &no);
            says_true(f, &yes);
        } else if (s->value) {
            returns(f, st, s->value, value(f, st, s->value));
        }
        leaves(f, st);
        *st = nowhere();
        break;
    case S_FAIL:
        if (s->value) (void)value(f, st, s->value);
        *st = nowhere();
        break;
    case S_BREAK:
        if (f->loops.count) join(f, f->loops.items[f->loops.count - 1].breaks, st);
        *st = nowhere();
        break;
    case S_CONTINUE:
        for (int i = f->loops.count - 1; i >= 0; i--) {
            if (f->loops.items[i].is_switch) continue;
            join(f, f->loops.items[i].continues, st);
            break;
        }
        *st = nowhere();
        break;
    }
}

static void go_through(untested *u, code_info *info)
{
    const arena_mark start = arena_checkpoint();
    flow f = {.u = u, .code = info->code, .info = info};
    state st = {0};
    (void)number(&f); // 0: the entity the code runs for
    learn(&st, 0, SURE);
    // (what a front end's helper gives of entities that are there: gives_none)
    for (int i = 0; info->own && i < info->code->params.count; i++) {
        if (type_is_entity(info->code->params.items[i].type)) learn(&st, value_at(&f, &st, at_place(&f, ST_PARAM, -1, i, 0)), LIKELY);
    }
    statement(&f, &st, info->code->body);
    leaves(&f, &st);
    if (info->code->result.kind == TY_BOOL && !info->runs) keep(&f, &f.says, &info->says, &info->say_count, &info->say_room);
    if (!info->runs) keep(&f, &f.leaves, &info->leaves, &info->leave_count, &info->leave_room);
    arena_rewind(start);
}

static void add_code(untested *u, decl *code, int *room)
{
    if (!code->body || code->is_extern || code->is_build) return;
    u->infos = grown(u->infos, u->info_count, room, sizeof *u->infos);
    // (one at a developer's line its map has no name for is what a front end wrote for a declaration: an event's raise)
    const bool nameless = code->kind == DECL_FUNCTION && !code->owner && !found_by(code);
    u->infos[u->info_count++] = (code_info){.code = code, .again = true, .runs = code->kind == DECL_SYSTEM, .own = engines(code) || nameless};
}

// Whether two places in the Purr are of one line of the developer's
static bool same_line(const loc a, const loc b)
{
    const str none = {0};
    const diag_name first = diag_named(a, none), second = diag_named(b, none);
    return first.file && second.file ? first.line == second.line && strcmp(first.file, second.file) == 0
        : !first.file && !second.file && a.file == b.file && a.line == b.line;
}

// Whether `code` is a method of a class as a plain value, whose objects are in the store: one of those has its own, which is called
static bool is_spare(const program *prog, const decl *code)
{
    return code->owner && code->owner->is_class && !code->owner->is_object && prog->objects;
}

// What each function's calls tested for it, taken as all of it until a call is found that didn't. Each is gone through once,
// and again where what it calls turned out to need, or to give, something else
static void go_rounds(untested *u)
{
    for (int round = 0, left = 1; left && round < 64; round++) {
        left = 0;
        for (int i = u->info_count - 1; i >= 0; i--) { // (A function is mostly written after what calls it)
            code_info *info = &u->infos[i];
            if (!info->again) continue;
            info->again = false;
            go_through(u, info);
            left++;
        }
        for (int i = 0; round == 0 && i < u->info_count; i++) {
            code_info *info = &u->infos[i];
            info->root = !info->runs && !info->caller_count && !is_spare(u->prog, info->code);
            info->again |= info->root && info->need_count;
        }
    }
}

void mark_untested(program *prog, const bool release)
{
    bool lowered = false;
    for (int i = 0; i < prog->units.count; i++) {
        const source *src = prog->units.items[i]->src;
        lowered |= src && diag_host_of((loc){.line = 1, .col = 1, .file = src->file}) != DIAG_HOST_PURR;
    }
    if (!lowered) return;
    untested u = {.prog = prog, .release = release};
    int room = 0;
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        if (d->kind == DECL_FUNCTION || d->kind == DECL_SYSTEM) add_code(&u, d, &room);
        for (int k = 0; k < d->methods.count; k++) add_code(&u, d->methods.items[k], &room);
    }
    int slots = 16;
    while (slots < u.info_count * 2) slots *= 2;
    u.slot_mask = slots - 1;
    u.slots = calloc((size_t)slots, sizeof *u.slots);
    if (!u.slots) abort();
    for (int i = 0; i < u.info_count; i++) {
        unsigned at = code_hash(u.infos[i].code);
        while (u.slots[at & (unsigned)u.slot_mask]) at++;
        u.slots[at & (unsigned)u.slot_mask] = i + 1;
    }
    go_rounds(&u);
    // What a bool field keeps, then once more with that known
    u.keeping = true;
    for (int i = 0; i < u.info_count; i++) {
        if (u.infos[i].keeps) go_through(&u, &u.infos[i]);
    }
    u.keeping = false;
    bool kept_any = false;
    for (int i = 0; i < u.test_count; i++) kept_any |= u.tests[i].say_count > 0;
    for (int i = 0; kept_any && i < u.info_count; i++) {
        for (int k = 0; k < u.infos[i].need_count; k++) u.infos[i].needs[k].bad = HANDED_TESTED;
        u.infos[i].again = true;
    }
    if (kept_any) go_rounds(&u);
    u.marking = true;
    for (int i = 0; i < u.info_count; i++) {
        if (u.infos[i].uses) go_through(&u, &u.infos[i]);
    }
    for (int i = 0; i < u.mark_count; i++) {
        marked *m = &u.marks[i];
        m->use->expected = str_from(str_to_cstr(str_from(m->text)));
        // Its first untested use of each reference is the one an editor's hint is at (one with no whole name is one of its
        // line, and an object's PurrAnimator is no word on its PurrRigidbody), and a method written once for each class
        // under its own has it once
        bool first = m->hint != NULL;
        const bool whole = m->name[0] && !strstr(m->name, "[...]");
        for (int k = 0; k < i && first; k++) {
            const marked *was = &u.marks[k];
            if (!was->shown || strcmp(was->name, m->name) != 0) continue;
            const bool other_part = engines(was->of) && engines(m->of) && two_parts(m->at, was->of, m->of);
            first = !same_line(was->at, m->at) && !(whole && !other_part && was->code == m->code);
        }
        m->shown = first;
        if (first) {
            const untested_use use = {m->at, m->code, str_to_cstr(str_from(m->name)), str_to_cstr(str_from(m->hint))};
            vec_push(prog->untested_uses, use);
        }
    }
    for (int i = 0; i < u.mark_count; i++) {
        free(u.marks[i].text);
        free(u.marks[i].hint);
        free(u.marks[i].name);
    }
    for (int i = 0; i < u.info_count; i++) {
        for (int k = 0; k < u.infos[i].say_count; k++) free(u.infos[i].says[k].place);
        free(u.infos[i].says);
        for (int k = 0; k < u.infos[i].leave_count; k++) free(u.infos[i].leaves[k].place);
        free(u.infos[i].leaves);
        for (int k = 0; k < u.infos[i].need_count; k++) free(u.infos[i].needs[k].place);
        free(u.infos[i].needs);
        free(u.infos[i].gives_place);
        free(u.infos[i].callers);
    }
    for (int i = 0; i < u.test_count; i++) {
        for (int k = 0; k < u.tests[i].say_count; k++) free(u.tests[i].says[k].place);
        free(u.tests[i].says);
        free(u.tests[i].field);
    }
    free(u.tests);
    free(u.marks);
    free(u.infos);
    free(u.slots);
}
