// The objects of bags.purr, for checker.c: what a packet doesn't say of them, which is who has the same one, and what those it
// has no plain value of hold (a medal, a link). Each world is gone through by itself, and told as text in which an object has
// its place among those met before it, never its number. Two worlds are alike where their texts are.
#pragma once

#include <stdarg.h>
#include <stddef.h>

typedef struct telling {
    char *text;
    size_t size, room;
    uint64_t *had; // The objects met, each its store and number
    uint32_t count, had_room;
} telling;

static void tell(telling *t, const char *format, ...)
{
    if (t->room < t->size + 256u) MUST(t->text = realloc(t->text, t->room = t->room * 2u + 4096u));
    va_list args;
    va_start(args, format);
    const int n = vsnprintf(t->text + t->size, t->room - t->size, format, args);
    va_end(args);
    MUST(n >= 0 && (size_t)n < t->room - t->size);
    t->size += (size_t)n;
}

// Tells which object it is. Whether what it holds is to be told too: where it's the first time
static bool tell_object(telling *t, const uint32_t store, const uint32_t id)
{
    if (!id) {
        tell(t, "none ");
        return false;
    }
    const uint64_t it = (uint64_t)store << 32 | id;
    uint32_t i = 0;
    while (i < t->count && t->had[i] != it) i++;
    tell(t, "#%u", i);
    if (i < t->count) {
        tell(t, " ");
        return false;
    }
    if (t->count == t->had_room) MUST(t->had = realloc(t->had, (t->had_room = t->had_room * 2u + 64u) * sizeof *t->had));
    t->had[t->count++] = it;
    return true;
}

// An object's field, or what a place holds that several can have
#define HELD(w, kind, column, id) ((const void *)purr_objects_read_at(&(w)->purr_stores[PURR_STORE_##kind], column##u, sizeof(kind##_##column), id))
enum { PURR_STORE_Medal, PURR_STORE_Link, PURR_STORE_Crate, PURR_STORE_Token, PURR_STORE_Notes, PURR_STORE_Bag, PURR_STORE_Bags, PURR_STORE_Weights, PURR_STORE_Named, PURR_STORE_Won };
typedef int32_t Medal_0, Link_0, Token_0, Bag_0, Bag_1, Crate_0;
typedef purr_optional_Link Link_1;
typedef purr_text Bag_2;
typedef Token_object Bag_3;
typedef PurrKept_List_int Bag_4;
typedef purr_list Notes_0, Bags_0;
typedef float Bag_5;
typedef purr_map Weights_0, Named_0, Won_0;

static void tell_token(telling *t, const purr_world *w, const Token_object it)
{
    if (!tell_object(t, PURR_STORE_Token, it.id)) return;
    const int32_t *const worth = HELD(w, Token, 0, it.id);
    MUST(worth);
    tell(t, "(%d) ", *worth);
}

static void tell_bag(telling *t, const purr_world *w, const Bag_object it)
{
    if (!tell_object(t, PURR_STORE_Bag, it.id)) return;
    const int32_t *const coins = HELD(w, Bag, 0, it.id), *const spent = HELD(w, Bag, 1, it.id);
    const purr_text *const name = HELD(w, Bag, 2, it.id);
    const Token_object *const mark = HELD(w, Bag, 3, it.id);
    const PurrKept_List_int *const notes = HELD(w, Bag, 4, it.id);
    const float *const hue = HELD(w, Bag, 5, it.id);
    MUST(coins && spent && name && mark && notes && hue);
    const purr_str s = purr_text_view(*name);
    tell(t, "(%d %d %.*s %a ", *coins, *spent, (int)s.bytes, s.ptr, (double)*hue);
    if (tell_object(t, PURR_STORE_Notes, notes->id)) {
        const purr_list all = *(const purr_list *)HELD(w, Notes, 0, notes->id);
        tell(t, "[");
        for (int32_t i = 0; i < purr_list_count(all); i++) tell(t, "%d ", *(const int32_t *)purr_list_at(all, i, sizeof(int32_t)));
        tell(t, "] ");
    }
    tell_token(t, w, *mark);
    tell(t, ") ");
}

static void tell_medal(telling *t, const purr_world *w, const Medal it)
{
    if (!tell_object(t, PURR_STORE_Medal, it.id)) return;
    const int32_t *const of = HELD(w, Medal, 0, it.id);
    MUST(of);
    tell(t, "(%d) ", *of);
}

static void tell_links(telling *t, const purr_world *w, purr_optional_Link at)
{
    while (at.ok && tell_object(t, PURR_STORE_Link, at.value.id)) {
        const int32_t *const number = HELD(w, Link, 0, at.value.id);
        const purr_optional_Link *const next = HELD(w, Link, 1, at.value.id);
        MUST(number && next);
        tell(t, "(%d) ", *number);
        at = *next;
    }
    tell(t, at.ok ? ". " : "none ");
}

static void tell_bags(telling *t, const purr_world *w, const purr_list all)
{
    for (int32_t i = 0; i < purr_list_count(all); i++) tell_bag(t, w, *(const Bag_object *)purr_list_at(all, i, sizeof(Bag_object)));
}

// What a map or set has `n`th, in the order they were added: each key and value here is a number or an object's
typedef struct pair { int64_t order; uint32_t key, value; } pair;
static bool pair_at(const purr_map weights, const int32_t n, pair *out)
{
    const purr_map_kind kind = {.entry_size = sizeof *out, .key_offset = offsetof(pair, key)};
    int64_t order = 0;
    int32_t next = 0, i = -1;
    if (n >= purr_map_count(weights)) return false;
    for (int32_t k = 0; k <= n; k++) if ((i = purr_map_next(weights, &kind, &order, &next)) < 0) return false;
    memcpy(out, purr_map_entry(weights, i, &kind), sizeof *out);
    return true;
}

// What an entity leads to. (Its own fields are in the packet)
static void tell_entity(telling *t, const purr_world *w, const purr_entity e)
{
    purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&w->heap;
    if (purr_has_Carrier(w, e)) tell_bag(t, w, purr_get_Carrier(w, e).bag);
    if (purr_has_Purse(w, e)) {
        const Purse it = purr_get_Purse(w, e);
        tell_bag(t, w, it.bag);
        tell_token(t, w, it.mark);
    }
    if (purr_has_Dropped(w, e)) tell_bag(t, w, purr_get_Dropped(w, e).bag);
#if KEPT_MINTS
    if (purr_has_Mint(w, e)) {
        const Mint it = purr_get_Mint(w, e);
        tell_bag(t, w, it.bag);
        tell_bags(t, w, *(const purr_list *)HELD(w, Bags, 0, it.row.id));
    }
#endif
    if (purr_has_Chain(w, e)) tell_links(t, w, purr_get_Chain(w, e).head);
    if (purr_has_Rack(w, e)) {
        const Rack it = purr_get_Rack(w, e);
        const purr_list *const bags = HELD(w, Bags, 0, it.bags.id);
        MUST(bags);
        tell_bags(t, w, *bags);
        tell_medal(t, w, it.medal);
        pair of;
        for (int32_t n = 0; pair_at(*(const purr_map *)HELD(w, Weights, 0, it.weights.id), n, &of); n++) {
            tell_medal(t, w, (Medal){of.key});
            tell(t, "= %d, ", (int)of.value);
        }
    }
    if (purr_has_Shelf(w, e)) {
        const Shelf it = purr_get_Shelf(w, e);
        pair of;
        tell_bag(t, w, it.bag);
        for (int32_t n = 0; pair_at(*(const purr_map *)HELD(w, Named, 0, it.named.id), n, &of); n++) {
            tell(t, "%d: ", (int)of.key);
            tell_bag(t, w, (Bag_object){of.value});
        }
        for (int32_t n = 0; pair_at(*(const purr_map *)HELD(w, Won, 0, it.won.id), n, &of); n++) tell_medal(t, w, (Medal){of.key});
    }
}

static void tell_vault(telling *t, const purr_world *w)
{
    purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&w->heap;
    tell_bag(t, w, w->Vault.best);
    tell_bags(t, w, *(const purr_list *)HELD(w, Bags, 0, w->Vault.all.id));
}

// What the views add up (Worth and the like in bags.purr)
static int64_t worth_of(const purr_world *w, const Bag_object it)
{
    const purr_str name = purr_text_view(*(const purr_text *)HELD(w, Bag, 2, it.id));
    const purr_list notes = *(const purr_list *)HELD(w, Notes, 0, ((const PurrKept_List_int *)HELD(w, Bag, 4, it.id))->id);
    int64_t sum = *(const int32_t *)HELD(w, Bag, 0, it.id) * 3ll + *(const int32_t *)HELD(w, Bag, 1, it.id) * 5ll + name.bytes * 7ll
                  + *(const int32_t *)HELD(w, Token, 0, ((const Token_object *)HELD(w, Bag, 3, it.id))->id) * 11ll;
    for (int32_t i = 0; i < purr_list_count(notes); i++) sum += *(const int32_t *)purr_list_at(notes, i, sizeof(int32_t)) * (13ll + i);
    return sum;
}

static int64_t worth_in(const purr_world *w, const purr_entity e)
{
    int64_t sum = 0;
    purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&w->heap;
    if (purr_has_Carrier(w, e)) sum += worth_of(w, purr_get_Carrier(w, e).bag);
    if (purr_has_Dropped(w, e)) sum += worth_of(w, purr_get_Dropped(w, e).bag) * 37;
#if KEPT_MINTS
    if (purr_has_Mint(w, e)) {
        const Mint it = purr_get_Mint(w, e);
        const purr_list row = *(const purr_list *)HELD(w, Bags, 0, it.row.id);
        sum += worth_of(w, it.bag) * 53;
        for (int32_t i = 0; i < purr_list_count(row); i++) sum += worth_of(w, *(const Bag_object *)purr_list_at(row, i, sizeof(Bag_object))) * (59 + i);
    }
#endif
    if (purr_has_Purse(w, e)) {
        const Purse it = purr_get_Purse(w, e);
        sum += worth_of(w, it.bag) * 17 + *(const int32_t *)HELD(w, Token, 0, it.mark.id);
    }
    if (purr_has_Chain(w, e)) {
        purr_optional_Link at = purr_get_Chain(w, e).head;
        for (int32_t i = 1; i <= 12 && at.ok; i++) {
            sum += *(const int32_t *)HELD(w, Link, 0, at.value.id) * (int64_t)i;
            at = *(const purr_optional_Link *)HELD(w, Link, 1, at.value.id);
        }
    }
    if (purr_has_Rack(w, e)) {
        const Rack it = purr_get_Rack(w, e);
        const purr_list bags = *(const purr_list *)HELD(w, Bags, 0, it.bags.id);
        for (int32_t i = 0; i < purr_list_count(bags); i++) sum += worth_of(w, *(const Bag_object *)purr_list_at(bags, i, sizeof(Bag_object))) * (i + 1);
        sum += *(const int32_t *)HELD(w, Medal, 0, it.medal.id) * 19ll;
        pair of;
        for (int32_t n = 0; pair_at(*(const purr_map *)HELD(w, Weights, 0, it.weights.id), n, &of); n++) {
            sum += *(const int32_t *)HELD(w, Medal, 0, of.key) * 23ll + (int32_t)of.value * 29ll;
        }
    }
    if (purr_has_Shelf(w, e)) {
        const Shelf it = purr_get_Shelf(w, e);
        pair of;
        sum += worth_of(w, it.bag) * 41;
        for (int32_t n = 0; pair_at(*(const purr_map *)HELD(w, Named, 0, it.named.id), n, &of); n++) sum += worth_of(w, (Bag_object){of.value}) * (43 + (int32_t)of.key);
        for (int32_t n = 0; pair_at(*(const purr_map *)HELD(w, Won, 0, it.won.id), n, &of); n++) sum += *(const int32_t *)HELD(w, Medal, 0, of.key) * 47ll;
    }
    return sum;
}

static float hue_of(const purr_world *w, const Bag_object it, const purr_world *had, const Bag_object was, const float t)
{
    const float is = *(const float *)HELD(w, Bag, 5, it.id);
    return had ? purr_lerp_f(*(const float *)HELD(had, Bag, 5, was.id), is, t) : is;
}

// ...and of the decimals, which are on their way from what each field's object had in the tick before, `had`, whichever it was
static double hue_in(const purr_world *w, const purr_world *had, const float t, const purr_entity e)
{
    double sum = 0;
    if (t >= 1.0f) had = NULL;
    if (purr_has_Carrier(w, e)) {
        const Carrier it = purr_get_Carrier(w, e);
        const purr_world *const from = had && purr_has_Carrier(had, e) ? had : NULL;
        sum += (double)hue_of(w, it.bag, from, from ? purr_get_Carrier(from, e).bag : it.bag, t) * (1 + it.kind);
    }
    if (purr_has_Purse(w, e)) {
        const purr_world *const from = had && purr_has_Purse(had, e) ? had : NULL;
        sum += (double)hue_of(w, purr_get_Purse(w, e).bag, from, purr_get_Purse(from ? from : w, e).bag, t) * 9;
    }
    if (purr_has_Dropped(w, e)) {
        const purr_world *const from = had && purr_has_Dropped(had, e) ? had : NULL;
        sum += (double)hue_of(w, purr_get_Dropped(w, e).bag, from, purr_get_Dropped(from ? from : w, e).bag, t) * 11;
    }
#if KEPT_MINTS
    if (purr_has_Mint(w, e)) {
        const purr_world *const from = had && purr_has_Mint(had, e) ? had : NULL;
        sum += (double)hue_of(w, purr_get_Mint(w, e).bag, from, purr_get_Mint(from ? from : w, e).bag, t) * 13;
    }
#endif
    return sum;
}

static int32_t stock_of(const purr_world *w) { return *(const int32_t *)HELD(w, Crate, 0, w->Stock.crate.id) * 100 + w->Stock.count; }

static int64_t worth_of_vault(const purr_world *w)
{
    purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&w->heap;
    const purr_list all = *(const purr_list *)HELD(w, Bags, 0, w->Vault.all.id);
    int64_t sum = worth_of(w, w->Vault.best);
    for (int32_t i = 0; i < purr_list_count(all); i++) sum += worth_of(w, *(const Bag_object *)purr_list_at(all, i, sizeof(Bag_object))) * (i + 1);
    return sum;
}
