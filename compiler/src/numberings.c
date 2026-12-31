// What the numbers a front end gives an engine's assets, scenes and objects stand for, so a saved world finds each again in a
// build that numbers them otherwise (purr/layout.h, purr_layout_numbering). A front end says it in the text it writes:
//
//   [Numbered("UnityEngine.Source", 4, "8a3f...", "Assets/Ball.prefab", "77120", "", "91442", "Body")] prefab Ball { ... }
//       In that numbering, 4 is the thing with that key, which messages call by that name, and its parts from 0 on are those
//       with the keys and names after it. On any declaration: that of the thing, where it has one
//   [Number("UnityEngine.Source")] int asset;       has the number of one of those things
//   [Number("GodotSource", -1)] int node;           ...where a number is made of its key: one that's gone is no other thing's
//   [Number("UnityEngine.Source", 0)] int node;     ...and of a part of the one the field right before it has the number of
//   [Number("Godot.Scene", 65536)] int node;        ...of a part of any: 65536 times its thing's number, and its place in it
//
// A list's, array's, map's or set's numbers are its elements' or keys'. "SceneLoads" numbers the scenes with [SceneNumber(2)],
// each by its name where the attribute has no key: [SceneNumber(2, "b0c4...", "Assets/Arena.unity")].

#include "ast.h"

#include "types.h"

#include <stdlib.h>

static const char scenes_numbering[] = "SceneLoads";

static bool int_of(const expr *e, int64_t *value)
{
    const bool minus = e->kind == E_UNARY && e->op == T_MINUS;
    if (minus) e = e->lhs;
    if (e->kind != E_INT) return false;
    *value = minus ? -e->int_value : e->int_value;
    return *value >= INT32_MIN && *value <= INT32_MAX;
}

static bool text_of(const attribute *a, const int i, str *text)
{
    if (i >= a->values.count || a->values.items[i]->kind != E_STRING) return false;
    *text = a->values.items[i]->text;
    return true;
}

static const attribute *named(const attribute *items, const int count, const char *name)
{
    for (int i = 0; i < count; i++) if (str_eq_c(items[i].name, name)) return &items[i];
    return NULL;
}

void check_numbered_attribute(const attribute *a)
{
    str key = {0};
    int64_t number;
    bool fits = !a->args.count && a->values.count >= 4 && a->values.count % 2 == 0 && text_of(a, 0, &key) && key.len
             && int_of(a->values.items[1], &number);
    for (int i = 2; fits && i < a->values.count; i++) fits = text_of(a, i, &key);
    if (!fits) {
        diag_error_purr(a->at, "[Numbered] takes a numbering's name, a number in it, and the key and the name of what that stands for, "
                          "then of each of its parts: '[Numbered(\"Assets\", 4, \"8a3f\", \"Ball.prefab\")]'");
    }
}

// The number a field holds, or its elements, or a map's keys (its values, where those aren't ints): an int
static bool holds_ints(type t)
{
    if (t.kind == TY_STRUCT && t.decl && t.decl->is_box) t = t.decl->fields.items[0].type; // One that's an object
    if (t.kind == TY_INT) return true;
    if (t.kind != TY_LIST && t.kind != TY_ARRAY && t.kind != TY_MAP && t.kind != TY_SET) return false;
    for (int i = 0; i < t.decl->fields.count && i < 2; i++) if (t.decl->fields.items[i].type.kind == TY_INT) return true;
    return false;
}

void check_number_attribute(const decl *d, const field *f, const attribute *a)
{
    str of = {0}, before = {0};
    int64_t step = 0;
    const bool fits = !a->args.count && a->values.count >= 1 && a->values.count <= 2 && text_of(a, 0, &of) && of.len
                   && (a->values.count == 1 || (int_of(a->values.items[1], &step) && step >= -1));
    const bool part = fits && a->values.count == 2 && step >= 0;
    if (!fits) {
        diag_error_purr(a->at, "[Number] takes the name of what numbers it, and for a part's number how many each thing has room for: "
                          "'[Number(\"Assets\")] int asset;'");
        return;
    }
    if (f->type.kind != TY_ERROR && (part ? f->type.kind != TY_INT : !holds_ints(f->type))) {
        diag_error_purr(a->at, "[Number] goes on an int%s, not %s", part ? "" : ", or a list, array, map or set of them", type_name(f->type));
        return;
    }
    if (!part || step) return;
    const field *thing = f > d->fields.items ? f - 1 : NULL;
    const attribute *its = thing ? named(thing->attributes.items, thing->attributes.count, "Number") : NULL;
    if (!its || its->values.count != 1 || !text_of(its, 0, &before) || !str_eq(of, before) || thing->type.kind != TY_INT)
        diag_error_purr(a->at, "the field before this one must have its thing's number: '[Number(\"" STR_FMT "\")] int asset;'", STR_ARG(of));
}

// What a field's [Number] names and its step (numbering.step, -1 for things). False where it has none, or a wrong one
static bool number_of(const field *f, str *of, int64_t *step, bool *kept)
{
    const attribute *a = named(f->attributes.items, f->attributes.count, "Number");
    *step = -1;
    if (!a || !text_of(a, 0, of) || (a->values.count > 1 && !int_of(a->values.items[1], step))) return false;
    *kept = a->values.count > 1 && *step < 0;
    return true;
}

static int find(const numbering_list *all, const str name, const int64_t step)
{
    for (int i = 0; i < all->count; i++) if (str_eq(all->items[i].name, name) && all->items[i].step == step) return i;
    return -1;
}

static int by_number(const void *a, const void *b)
{
    const numbered_thing *x = a, *y = b;
    if (x->number != y->number) return x->number < y->number ? -1 : 1;
    return (x->declared > y->declared) - (x->declared < y->declared);
}

// The things of a numbering, in the order of their numbers, each number's first
static void read_things(const program *prog, numbering *n)
{
    const bool scenes = str_eq_c(n->name, scenes_numbering);
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        for (int k = 0; k < d->attributes.count; k++) {
            const attribute *a = &d->attributes.items[k];
            numbered_thing one = {.scene = d->is_scene ? d : NULL, .key = d->qualified, .name = d->qualified};
            str of;
            int64_t number;
            if (scenes && d->is_scene && str_eq_c(a->name, "SceneNumber") && a->values.count && int_of(a->values.items[0], &number)) {
                if (text_of(a, 1, &one.key)) one.name = one.key;
                text_of(a, 2, &one.name);
            } else if (str_eq_c(a->name, "Numbered") && text_of(a, 0, &of) && str_eq(of, n->name) && int_of(a->values.items[1], &number)) {
                text_of(a, 2, &one.key);
                text_of(a, 3, &one.name);
                one.parts = a;
            } else continue;
            one.number = (int)number;
            one.declared = n->things.count;
            vec_push(n->things, one);
        }
    }
    if (!n->things.count) return;
    qsort(n->things.items, (size_t)n->things.count, sizeof *n->things.items, by_number);
    int kept = 1;
    for (int i = 1; i < n->things.count; i++)
        if (n->things.items[i].number != n->things.items[kept - 1].number) n->things.items[kept++] = n->things.items[i];
    n->things.count = kept;
}

static int numbering_with(const program *prog, numbering_list *all, const str name, const int64_t step)
{
    int at = find(all, name, step);
    if (at >= 0) return at;
    numbering n = {.name = name, .of = step < 0 ? -1 : numbering_with(prog, all, name, -1), .step = step};
    if (step < 0) read_things(prog, &n);
    vec_push(*all, n);
    return all->count - 1;
}

int field_numbering(const numbering_list *all, const field *f)
{
    str of;
    int64_t step;
    bool kept;
    return number_of(f, &of, &step, &kept) ? find(all, of, step) : -1;
}

numbering_list numberings_of(const program *prog, decl *const *types, const int count)
{
    numbering_list all = {0};
    for (int i = 0; i < count; i++) {
        for (int k = 0; k < types[i]->fields.count; k++) {
            str of;
            int64_t step;
            bool kept;
            if (!number_of(&types[i]->fields.items[k], &of, &step, &kept)) continue;
            const int at = numbering_with(prog, &all, of, step);
            all.items[at].kept |= kept;
        }
    }
    return all;
}

uint64_t numberings_hash(const numbering_list *all, uint64_t h)
{
#define ADD(byte) (h = (h ^ (uint8_t)(byte)) * 0x100000001B3ull)
    for (int i = 0; i < all->count; i++) {
        const numbering *n = &all->items[i];
        if (n->kept) continue;
        for (int k = 0; k < n->name.len; k++) ADD(n->name.ptr[k]);
        for (int b = 0; b < 64; b += 8) ADD((uint64_t)n->step >> b);
        for (int k = 0; k < n->things.count; k++) {
            const numbered_thing *t = &n->things.items[k];
            for (int b = 0; b < 32; b += 8) ADD((uint32_t)t->number >> b);
            for (int c = 0; c < t->key.len; c++) ADD(t->key.ptr[c]);
            for (int p = 4; t->parts && p < t->parts->values.count; p += 2) {
                const str key = t->parts->values.items[p]->text;
                ADD('\n');
                for (int c = 0; c < key.len; c++) ADD(key.ptr[c]);
            }
            ADD(0);
        }
    }
#undef ADD
    return h;
}
