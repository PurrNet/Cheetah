// Included by lower.c: TArray's methods

// Whether a method of a container's by this name changes it, which code of this machine alone can't do to the match's
static bool changes_container(const str n)
{
    static const char *const changes[] = {"Add", "Add_GetRef", "AddDefaulted", "AddDefaulted_GetRef", "AddZeroed", "AddZeroed_GetRef", "AddUnique", "Append", "Emplace", "Emplace_GetRef", "EmplaceAt",
        "Empty", "FindAndRemoveChecked", "FindOrAdd", "HeapSort", "Init", "Insert", "InsertDefaulted", "InsertZeroed", "Insert_GetRef", "KeySort", "KeyStableSort", "Pop", "Push", "Remove",
        "RemoveAll", "RemoveAllSwap", "RemoveAndCopyValue", "RemoveAt", "RemoveAtSwap", "RemoveSingle", "RemoveSingleSwap", "RemoveSwap", "Reset", "SetNum", "SetNumZeroed", "Sort", "StableSort",
        "Swap", "SwapMemory", "ValueSort", "ValueStableSort"};
    for (size_t i = 0; i < sizeof changes / sizeof *changes; i++)
        if (str_eq_c(n, changes[i])) return true;
    return false;
}

// A call's value as a name that stays what it is, for what reads it more than once or after a change
static char *held(lowering *l, const expr *call, const int i, const type *to)
{
    const value v = lower_for(l, call->args.items[i], to);
    char *s = as(l, v, to, call->args.items[i]->at);
    if (v.is_constant || v.own || v.local) return s;
    const bool had = l->captures;
    l->captures = true;
    s = once(l, (value){.s = s}, to, call->at);
    l->captures = had;
    return s;
}

// Where `it` is in the list `in`, and whether it's there: text as its == compares it, whatever its case
static char *at_in_list(lowering *l, const type *item, const char *in, const char *it)
{
    if (own_equals(l, item)) {
        same_items(l, item->of->at, (value){.s = "", .type = item}, "");
        if (!item->of->finds) item->of->finds = l->grew = true;
        return text(STR_FMT "_FindIn(%s, %s)", STR_ARG(item->of->name), in, it);
    }
    if (item->kind != K_STRING) return text("%s.IndexOf(%s)", in, it);
    unreal_sum_need("UnrealFindText(", &l->sums);
    return text("UnrealFindText(%s, %s)", in, it);
}

static char *in_list(lowering *l, const type *item, const char *in, const char *it, const bool there)
{
    if (item->kind == K_STRING || own_equals(l, item)) return text(there ? "(%s >= 0)" : "%s < 0", at_in_list(l, item, in, it));
    return text("%s%s.Contains(%s)", there ? "" : "!", in, it);
}

// The methods that name where their list is more than once: what it's reached by is worked out once
static bool writes_twice(const str n)
{
    static const char *const once[] = {"Add", "Push", "Emplace", "Insert", "Remove", "RemoveSingle", "RemoveAt", "Empty", "Reset"};
    static const char *const reads[] = {"FindLast", "FindRef", "FindChecked", "FindKey", "FindByKey", "FindArbitraryElement", "FilterByPredicate", "ContainsByPredicate", "IndexOfByKey",
        "IndexOfByPredicate", "FindByPredicate", "FindLastByPredicate", "IsValidIndex", "GetKeys", "GenerateKeyArray", "GenerateValueArray", "Array", "Union", "Intersect", "Difference",
        "SymmetricDifference", "Includes"};
    for (size_t i = 0; i < sizeof once / sizeof *once; i++)
        if (str_eq_c(n, once[i])) return false;
    for (size_t i = 0; i < sizeof reads / sizeof *reads; i++)
        if (str_eq_c(n, reads[i])) return true;
    return changes_container(n);
}

// `what` as a local, read at once: what comes after may change it
static value read_now(lowering *l, const expr *call, const char *what, const type *t)
{
    char *name = text("purrAt%d", ++l->made);
    put(l, call->at, "%s %s = %s;", type_name(l, t, call->at), name, what);
    return (value){.s = name, .type = t, .simple = true};
}

// How many values a call hands, without the last that only says whether the array's memory may shrink
static int given(const expr *call, const int least)
{
    const expr *last = call->args.count > least ? call->args.items[call->args.count - 1] : NULL;
    const bool shrinks = last && ((last->kind == E_SCOPE && str_eq_c(last->scope, "EAllowShrinking")) || last->kind == E_BOOL);
    return call->args.count - shrinks;
}

static value list_refused(lowering *l, const expr *call, const str n)
{
    SAY(l, call->at, "PUE0002: simulated code can't call TArray::" STR_FMT " this way", STR_ARG(n));
    if (str_eq_c(n, "GetData")) NOTE(l, "go through it by for (const auto& One : Items), or by Items[Index]");
    else if (str_eq_c(n, "Max") || str_eq_c(n, "GetSlack")) NOTE(l, "Num() is how many it holds: the match keeps room by itself");
    else if (str_eq_c(n, "SetNumUninitialized") || str_eq_c(n, "AddUninitialized")) NOTE(l, "write %s, which every machine makes the same", str_eq_c(n, "SetNumUninitialized") ? "SetNum(Count)" : "AddDefaulted(Count)");
    else if (str_starts_with_c(n, "Heap")) NOTE(l, "keep the array sorted by Sort(...), or take the first by Algo::MinElement(Items, ...)");
    else if (str_eq_c(n, "CreateIterator") || str_eq_c(n, "CreateConstIterator")) NOTE(l, "write for (auto It = Items.CreateIterator(); It; ++It), or for (auto& One : Items)");
    else NOTE(l, "it has Num, IsEmpty, [Index], Last, Top, IsValidIndex, Contains, Find, FindLast, FindByKey, IndexOfByKey, Add, AddUnique, AddDefaulted, Add_GetRef, Emplace, Push, Pop, Insert, "
        "Append, +=, Init, SetNum, Remove, RemoveSingle, RemoveAt, their Swap forms, Swap, Empty, Reset, Sort, StableSort, and with a lambda ContainsByPredicate, FindByPredicate, "
        "IndexOfByPredicate, FindLastByPredicate, FilterByPredicate, RemoveAll and RemoveAllSwap");
    return lost(l);
}

// The item a search ended at, for what C++ gives a pointer to: K_FOUND. `at`: its place, -1 for none
static value found_item(const value v, char *at)
{
    found *it = NEW(found);
    *it = (found){.map = v, .key = at};
    type *t = NEW(type);
    *t = (type){.kind = K_FOUND, .item = v.type->item, .name = str_from(text(STR_FMT "*", STR_ARG(said_name(v.type->item))))};
    return (value){.s = text("(%s >= 0)", at), .type = t, .found = it};
}

// Whether `asks` may change the items it's handed, by its `auto&`
static bool may_change_items(lowering *l, const value v, const expr *asks)
{
    int there;
    const expr *lambda = asks ? lambda_of(l, asks, &there) : NULL;
    return lambda && lambda->code && lambda->code->params.count && lambda->code->params.items[0].changes && v.place;
}

// Opens `list.FindIndex(one) { ... };`, `RemoveAll`, `Any`, `Where`, which Purr's list has with a block,
// and gives the item the block says yes or no to. `into`: what its answer goes in, "" for
// nothing. `asks`: what the item is handed to first, whose `auto&` may change it
static value open_list_block(lowering *l, const loc at, const char *into, const value v, const char *method, const char *more, const expr *asks)
{
    const int n = ++l->made;
    const bool may = may_change_items(l, v, asks), changes = may && is_changed(l, l->slots); // Each is then the one in the list
    const char *list = v.s, *from = more[0] || !changes || !str_eq_c(str_from(method), "FindIndex") ? more : ", from: 0"; // (by its places, as it changes them)
    if (*list == '[') { // Written there: it's made first
        list = text("purrAll%d", n);
        put(l, at, "%s %s = %s;", type_name(l, v.type, at), list, v.s);
    }
    char *one = text("purrOne%d", n), *i = text("purrI%d", n);
    put(l, at, "%s%s.%s(%s%s%s)", into, list, method, one, changes ? text(", %s", i) : "", from);
    put_open(l);
    return changes ? item_at(v, i, i) : (value){.s = one, .type = v.type->item, .simple = true, .place = may};
}

static void close_list_block(lowering *l)
{
    l->depth--;
    put(l, (loc){0}, "};");
}

// ...the whole of it: whether `asks` says yes to the item, or it's `equals`
static void put_list_block(lowering *l, const loc at, const char *into, const value v, const char *method, const char *more, const expr *asks, const char *equals)
{
    const value item = open_list_block(l, at, into, v, method, more, asks);
    if (!asks) put(l, at, "return %s;", same_items(l, at, item, equals));
    else if (!put_answers(l, asks, &item, 1)) put(l, at, "return %s;", holds(l, asks, item));
    close_list_block(l);
}

// The place of the first item `asks` says yes to, or that is `equals`, or of the last (`method`), as a name
static char *place_of(lowering *l, const expr *call, const value v, const char *method, const char *more, const expr *asks, const char *equals)
{
    char *at = text("purrAt%d", ++l->made);
    put_list_block(l, call->at, text("int %s = ", at), v, method, more, asks, equals);
    return at;
}

// Every item `asks` says yes to is taken out, the others in the order they were. How many went, as a name
static char *remove_all(lowering *l, const expr *call, const value v, const expr *asks, const char *equals)
{
    const loc at = call->at;
    const value all = at_hand(l, at, v);
    char *gone = text("purrGone%d", ++l->made);
    put_list_block(l, at, l->line != call || all.s != v.s ? text("int %s = ", gone) : "", all, "RemoveAll", "", asks, equals);
    put_hand(l, at, v, all, text("if (%s > 0) ", gone));
    return gone;
}

// ...with the last put where each was, which is Unreal's own
static char *remove_all_swap(lowering *l, const expr *call, const value v, const expr *asks, const char *equals)
{
    const loc at = call->at;
    const bool counts = l->line != call;
    const value all = at_hand(l, at, v);
    char *had = text("purrHad%d", ++l->made), *gone = text("purrGone%d", l->made);
    if (counts || all.s != v.s) put(l, at, "int %s = %s.count;", had, all.s);
    const round r = open_round(l, at, all, asks, R_COUNTS);
    put(l, at, "if (!(%s)) continue;", asks ? holds(l, asks, r.item) : same_items(l, at, r.item, equals));
    put(l, at, "%s[%s] = %s[%s.count - 1];", all.s, r.at, all.s, all.s);
    put(l, at, "%s.RemoveAt(%s.count - 1);", all.s, all.s);
    put(l, at, "%s--;", r.at);
    put_close(l);
    if (counts || all.s != v.s) put(l, at, "int %s = %s - %s.count;", gone, had, all.s);
    put_hand(l, at, v, all, text("if (%s > 0) ", gone));
    return gone;
}

// `count` items from `at` on taken out
static void remove_range(lowering *l, const loc where, const value v, const char *at, const char *count, const bool swap)
{
    const value all = at_hand(l, where, v);
    const int n = ++l->made;
    put(l, where, "int purrGone%d = Math.Clamp(%s, 0, Math.Max(%s.count - %s, 0));", n, count, all.s, at);
    if (swap) {
        put(l, where, "int purrMoved%d = Math.Min(purrGone%d, %s.count - %s - purrGone%d);", n, n, all.s, at, n);
        put(l, where, "for (mut int purrI%d = 0; purrI%d < purrMoved%d; purrI%d++) %s[%s + purrI%d] = %s[%s.count - purrMoved%d + purrI%d];", n, n, n, n, all.s, at, n, all.s, all.s, n, n);
    } else put(l, where, "for (mut int purrI%d = %s; purrI%d < %s.count - purrGone%d; purrI%d++) %s[purrI%d] = %s[purrI%d + purrGone%d];", n, at, n, all.s, n, n, all.s, n, all.s, n, n);
    put(l, where, "%s.Resize(%s.count - purrGone%d);", all.s, all.s, n);
    put_hand(l, where, v, all, "");
}

// `if` the list `s` has an item at `at`
static const char *item_there(const char *s, const char *at)
{
    return at[strspn(at, "0123456789")] ? text("if (%s >= 0 && %s < %s.count) ", at, at, s) : text("if (%s < %s.count) ", at, s);
}

// The items of `from` put in at `at`
static void insert_all(lowering *l, const loc where, const value v, const char *from, const char *at)
{
    const int n = ++l->made;
    put(l, where, "%s purrFrom%d = %s;", type_name(l, v.type, where), n, from); // Kept as it was: it may be this list
    const value all = at_hand(l, where, v);
    put(l, where, "%s.Resize(%s.count + purrFrom%d.count);", all.s, all.s, n);
    put(l, where, "for (mut int purrI%d = %s.count - 1; purrI%d >= %s + purrFrom%d.count; purrI%d--) %s[purrI%d] = %s[purrI%d - purrFrom%d.count];", n, all.s, n, at, n, n, all.s, n, all.s, n, n);
    put(l, where, "for (mut int purrJ%d = 0; purrJ%d < purrFrom%d.count; purrJ%d++) %s[%s + purrJ%d] = purrFrom%d[purrJ%d];", n, n, n, n, all.s, at, n, n, n);
    put_hand(l, where, v, all, "");
}

// Whether two arrays hold the same: as many, each as the other's there
static value same_lists(lowering *l, const expr *e, const value a, const value b, const bool differ)
{
    const int n = ++l->made;
    const char *same = text("purrSame%d", n), *x = text("purrA%d", n), *y = text("purrB%d", n), *i = text("purrI%d", n);
    put(l, e->at, "%s %s = %s;", type_name(l, a.type, e->at), x, a.s);
    put(l, e->at, "%s %s = %s;", type_name(l, a.type, e->at), y, b.s);
    put(l, e->at, "mut bool %s = %s.count == %s.count;", same, x, y);
    put(l, e->at, "for (mut int %s = 0; %s && %s < %s.count; %s++)", i, same, i, x, i);
    put_open(l);
    const value is = lower_operator(l, e, (value){.s = text("%s[%s]", x, i), .type = a.type->item}, (value){.s = text("%s[%s]", y, i), .type = a.type->item}, "==");
    put(l, e->at, "%s = %s;", same, is.s);
    put_close(l);
    return is.type->kind == K_BAD ? lost(l) : made(text("%s%s", differ ? "!" : "", same), &t_bool);
}

// Two maps or two sets, whatever order theirs were added in, as Blueprint compares them. C++ has no == of theirs
static value same_maps(lowering *l, const expr *e, const value a, const value b, const bool differ)
{
    const int n = ++l->made;
    const char *same = text("purrSame%d", n), *x = text("purrA%d", n), *y = text("purrB%d", n), *one = text("purrOne%d", n);
    put(l, e->at, "%s %s = %s;", type_name(l, a.type, e->at), x, a.s);
    put(l, e->at, "%s %s = %s;", type_name(l, a.type, e->at), y, b.s);
    put(l, e->at, "mut bool %s = %s.count == %s.count;", same, x, y);
    put(l, e->at, "foreach (var %s in %s)", one, x);
    put_open(l);
    const char *key = a.type->kind == K_SET ? one : text("%s.key", one);
    put(l, e->at, "%s = %s && %s.Has(%s);", same, same, y, key);
    put(l, e->at, "if (!%s) break;", same);
    if (a.type->kind == K_MAP) {
        const value is = lower_operator(l, e, (value){.s = text("%s.value", one), .type = a.type->item}, (value){.s = text("%s[%s]", y, key), .type = a.type->item}, "==");
        put(l, e->at, "%s = %s;", same, is.s);
    }
    put_close(l);
    return made(text("%s%s", differ ? "!" : "", same), &t_bool);
}

static void sort_list(lowering *l, const loc at, const value v, const expr *written, const expr *by)
{
    const value all = at_hand(l, at, v);
    put_sort(l, at, all.s, v.type->item, written, by);
    put_hand(l, at, v, all, "");
}

// What is added: the item, or one made of several values, as Emplace makes it, from the argument `first` on
static char *added(lowering *l, const expr *call, const int first, const type *item)
{
    if (call->args.count == first) return default_of(l, item, call->at);
    if (call->args.count == first + 1) return arg(l, call, first, item);
    expr *of = NEW(expr);
    *of = (expr){.kind = E_MAKE, .at = call->at, .type = item};
    for (int i = first; i < call->args.count; i++) vec_push(of->args, call->args.items[i]);
    return lower_as(l, of, item).s;
}

// The methods that change a list. False for another, or one called another way
static bool list_change(lowering *l, const expr *call, const value v, const str n, value *gives)
{
#define IS(name) str_eq_c(n, name)
    const type *item = v.type->item;
    const loc at = call->at;
    const bool wanted = l->line != call;
    const bool ref = str_eq_c(n, "Add_GetRef") || IS("Emplace_GetRef") || IS("AddDefaulted_GetRef") || IS("AddZeroed_GetRef") || IS("Insert_GetRef")
        || IS("InsertDefaulted_GetRef") || IS("EmplaceAt_GetRef");
    const bool empties = IS("AddDefaulted") || IS("AddZeroed"), sizes = IS("SetNum") || IS("SetNumZeroed"), pops = IS("Pop"), clears = IS("Empty") || IS("Reset");
    const bool places = IS("EmplaceAt") || IS("EmplaceAt_GetRef") || IS("InsertDefaulted") || IS("InsertDefaulted_GetRef") || IS("InsertZeroed"); // The place comes first
    const bool cuts = IS("RemoveAt") || IS("RemoveAtSwap"), swaps = IS("RemoveSwap") || IS("RemoveSingleSwap") || IS("RemoveAtSwap") || IS("RemoveAllSwap");
    const int args = given(call, pops ? 0 : 1);
    bool takes_these = false;
    static const struct {
        const char *name;
        int least, most;
    } changes_it[] = {{"Add", 1, 1}, {"Push", 1, 1}, {"Emplace", 0, 32}, {"Add_GetRef", 1, 1}, {"Emplace_GetRef", 0, 32},
        {"AddDefaulted_GetRef", 0, 0}, {"AddZeroed_GetRef", 0, 0},
        {"AddDefaulted", 0, 1}, {"AddZeroed", 0, 1}, {"AddUnique", 1, 1}, {"Insert", 2, 2}, {"Insert_GetRef", 2, 2}, {"EmplaceAt", 1, 32}, {"EmplaceAt_GetRef", 1, 32}, {"InsertDefaulted", 1, 2},
        {"InsertZeroed", 1, 2}, {"InsertDefaulted_GetRef", 1, 1}, {"Append", 1, 1}, {"Init", 2, 2}, {"SetNum", 1, 1}, {"SetNumZeroed", 1, 1}, {"Swap", 2, 2},
        {"SwapMemory", 2, 2}, {"Pop", 0, 0}, {"Remove", 1, 1}, {"RemoveSingle", 1, 1}, {"RemoveAt", 1, 2}, {"RemoveAll", 1, 1}, {"RemoveSwap", 1, 1}, {"RemoveSingleSwap", 1, 1},
        {"RemoveAtSwap", 1, 2}, {"RemoveAllSwap", 1, 1}, {"Empty", 0, 1}, {"Reset", 0, 1}, {"Reserve", 1, 1}, {"Shrink", 0, 0}, {"Sort", 0, 1}, {"StableSort", 0, 1}, {"HeapSort", 0, 1}};
    for (size_t i = 0; i < sizeof changes_it / sizeof *changes_it && !takes_these; i++) {
        const int count = str_starts_with_c(n, "Emplace") ? call->args.count : args;
        takes_these = IS(changes_it[i].name) && count >= changes_it[i].least && count <= changes_it[i].most;
    }
    if (!takes_these) return false;
    *gives = made("", &t_void);
    if (v.every) {
        SAY(l, at, "PUE0005: what Match::FindAll finds is a new array each time, so changing it there does nothing");
        NOTE(l, "keep it first: auto Found = Match::FindAll<" STR_FMT ">();", STR_ARG(v.every->name));
        *gives = lost(l);
        return true;
    }
    if (!can_change(l, call->a->a, v)) {
        *gives = lost(l);
        return true;
    }
    const char *in = v.entity ? text("purrOther.%s", v.path) : v.s; // Where the change is made
    if (IS("Reserve") || IS("Shrink")) {
        room_asked(l, call);
        because(l, keeps_room);
        return true;
    }
    if (clears) {
        room_asked(l, call);
        put_change(l, at, v, "", ".Clear()");
    }
    else if (IS("Sort") || IS("StableSort") || IS("HeapSort")) sort_list(l, at, v, args ? call->args.items[0] : NULL, NULL);
    else if (IS("RemoveAll") || IS("RemoveAllSwap")) *gives = (value){.s = (swaps ? remove_all_swap : remove_all)(l, call, v, call->args.items[0], NULL), .type = &t_int, .simple = true};
    else if (cuts && args == 1 && !swaps) put_change(l, at, v, "", text(".RemoveAt(%s)", arg(l, call, 0, &t_int)));
    else if (cuts) {
        const char *from = held(l, call, 0, &t_int);
        remove_range(l, at, v, from, args == 2 ? held(l, call, 1, &t_int) : "1", swaps);
    } else if (pops) {
        if (wanted) *gives = read_now(l, call, text("%s[%s.count - 1]", v.s, v.s), item);
        put_change(l, at, v, "", text(".RemoveAt(%s.count - 1)", in));
    } else if (IS("Add") || IS("Push") || IS("Add_GetRef") || (!places && str_starts_with_c(n, "Emplace") && call->args.count)) {
        put_change(l, at, v, "", text(".Add(%s)", settled(l, v, added(l, call, 0, item), item, false, at)));
        if (wanted || ref) *gives = read_now(l, call, text("%s.count - 1", v.s), &t_int);
    } else if (IS("Emplace") || IS("Emplace_GetRef") || IS("AddDefaulted_GetRef") || IS("AddZeroed_GetRef")) {
        put_change(l, at, v, "", text(".Add(%s)", default_of(l, item, at)));
        if (wanted || ref) *gives = read_now(l, call, text("%s.count - 1", v.s), &t_int);
    } else if (places) {
        const bool empty = IS("InsertDefaulted") || IS("InsertZeroed") || IS("InsertDefaulted_GetRef");
        const char *place = held(l, call, 0, &t_int);
        if (empty && args == 2) {
            const char *count = held(l, call, 1, &t_int), *one = default_of(l, item, at);
            const int n = ++l->made;
            const char *many = text("purrFrom%d", n);
            put(l, at, "mut %s %s = [];", type_name(l, v.type, at), many);
            put(l, at, "for (mut int purrI%d = 0; purrI%d < %s; purrI%d++) %s.Add(%s);", n, n, count, n, many, one);
            insert_all(l, at, v, many, place);
        } else put_change(l, at, v, "", text(".Insert(%s, %s)", place, empty ? default_of(l, item, at) : settled(l, v, added(l, call, 1, item), item, false, at)));
        if (ref) *gives = (value){.s = (char *)(uintptr_t)place, .type = &t_int, .simple = true};
    } else if (IS("Insert") || IS("Insert_GetRef")) {
        const expr *what = call->args.items[0];
        const bool several = what->kind == E_MAKE && !what->type && item->kind != K_STRUCT && item->kind != K_LIST;
        const value one = several ? lower_for(l, what, v.type) : what->kind == E_MAKE && !what->type ? (value){.type = &bad} : lower_for(l, what, item);
        if (one.type->kind == K_LIST && item->kind != K_LIST) {
            if (same(one.type, v.type)) insert_all(l, at, v, one.s, held(l, call, 1, &t_int));
            else {
                SAY(l, what->at, "PUE0005: Insert takes a TArray of what this one holds");
                *gives = lost(l);
            }
            return true;
        }
        const char *it = settled(l, v, one.s ? as(l, one, item, what->at) : arg(l, call, 0, item), item, false, at);
        const char *place = held(l, call, 1, &t_int);
        put_change(l, at, v, "", text(".Insert(%s, %s)", place, it));
        if (wanted || ref) *gives = (value){.s = (char *)(uintptr_t)place, .type = &t_int, .simple = true};
    } else if (IS("AddUnique")) {
        const char *it = held(l, call, 0, item);
        put_change(l, at, v, text("if (%s) ", in_list(l, item, in, it, false)), text(".Add(%s)", it));
        if (wanted) *gives = read_now(l, call, at_in_list(l, item, v.s, it), &t_int);
    } else if (IS("Swap") || IS("SwapMemory")) {
        const char *a = held(l, call, 0, &t_int), *b = held(l, call, 1, &t_int), *was = text("purrAt%d", ++l->made);
        put(l, at, "%s %s = %s[%s];", type_name(l, item, at), was, v.s, a);
        put_change(l, at, item_at(v, a, a), item_there(in, b), text(" = %s[%s]", in, b)); // (one past the end changes neither)
        put_change(l, at, item_at(v, b, b), item_there(in, a), text(" = %s", was));
    } else if (IS("Init") || empties) {
        const char *it = empties ? default_of(l, item, at) : held(l, call, 0, item);
        const char *count = empties ? (args ? held(l, call, 0, &t_int) : "1") : held(l, call, 1, &t_int), *i = text("purrI%d", ++l->made);
        if (wanted && empties) *gives = read_now(l, call, text("%s.count", v.s), &t_int);
        if (!empties) put_change(l, at, v, "", ".Clear()");
        if (empties && !args) put_change(l, at, v, "", text(".Add(%s)", it));
        else put_change(l, at, v, text("for (mut int %s = 0; %s < %s; %s++) ", i, i, count, i), text(".Add(%s)", it));
    } else if (sizes) {
        const char *to = held(l, call, 0, &t_int);
        if (item->kind != K_STRUCT) put_change(l, at, v, "", text(".Resize(%s)", to));
        else { // One it makes is as its struct declares it
            const char *i = text("purrAt%d", ++l->made);
            put_change(l, at, v, text("if (%s < %s.count) ", to, in), text(".Resize(%s)", to));
            put_change(l, at, v, text("for (mut int %s = %s.count; %s < %s; %s++) ", i, in, i, to, i), text(".Add(%s)", default_of(l, item, at)));
        }
    } else if (IS("Append")) {
        const value from = is_find_all(call->args.items[0]) ? every_one(l, call->args.items[0]) : lower_for(l, call->args.items[0], v.type);
        const bool set = from.type->kind == K_SET;
        if (from.type->kind == K_BAD) *gives = lost(l);
        else if ((from.type->kind != K_LIST && !set) || !same(from.type->item, item)) {
            SAY(l, call->args.items[0]->at, "PUE0005: Append takes a TArray of what this one holds");
            *gives = lost(l);
        } else if (from.every) {
            const round r = open_round(l, at, from, NULL, R_EACH);
            put_change(l, at, v, "", text(".Add(%s)", r.item.s));
            put_close(l);
        } else { // Kept as it was: it may be this list, or be reached through it
            const char *all = text("purrAt%d", ++l->made), *each = text("purrOne%d", l->made);
            put(l, at, "%s %s = %s;", type_name(l, from.type, at), all, from.s);
            put_change(l, at, v, text("foreach (var %s in %s) ", each, all), text(".Add(%s)", each));
        }
    } else if (IS("RemoveSwap")) *gives = (value){.s = remove_all_swap(l, call, v, NULL, item->kind == K_STRING ? in_small(made(held(l, call, 0, item), item)) : held(l, call, 0, item)), .type = &t_int, .simple = true};
    else if (IS("RemoveSingleSwap")) {
        const char *it = held(l, call, 0, item);
        const value place = read_now(l, call, at_in_list(l, item, v.s, it), &t_int);
        put(l, at, "if (%s >= 0)", place.s);
        put_open(l);
        remove_range(l, at, v, place.s, "1", true);
        put_close(l);
        *gives = made(text("(%s >= 0 ? 1 : 0)", place.s), &t_int);
    } else if (own_equals(l, item) && IS("Remove")) {
        *gives = (value){.s = remove_all(l, call, v, NULL, held(l, call, 0, item)), .type = &t_int, .simple = true};
    } else if (own_equals(l, item)) {
        const value place = read_now(l, call, at_in_list(l, item, v.s, held(l, call, 0, item)), &t_int);
        put_change(l, at, v, text("if (%s >= 0) ", place.s), text(".RemoveAt(%s)", place.s));
        *gives = (value){.s = text("(%s >= 0 ? 1 : 0)", place.s), .type = &t_int};
    } else { // Remove, every one of them, and RemoveSingle, the first
        const char *it = held(l, call, 0, item);
        const bool words = item->kind == K_STRING, every = IS("Remove");
        if (words) unreal_sum_need("UnrealRemoveText(", &l->sums);
        const char *open = words ? "UnrealRemoveText(" : "", *removes = text(words ? ", %s)" : ".Remove(%s)", it);
        if (!wanted) put_change(l, at, v, text("%s%s", every ? "while (" : "", open), text("%s%s", removes, every ? ") continue" : ""));
        else {
            const char *gone = text("purrGone%d", ++l->made);
            put(l, at, "mut int %s = 0;", gone);
            put_change(l, at, v, text("%s%s", every ? "while (" : "if (", open), text("%s) %s += 1", removes, gone));
            *gives = (value){.s = (char *)(uintptr_t)gone, .type = &t_int, .simple = true};
        }
    }
    if (ref && gives->type->kind == K_INT) *gives = item_at(v, gives->s, gives->s);
    if (!wanted && gives->type->kind != K_BAD) *gives = made("", &t_void);
    return true;
}

static value list_call(lowering *l, const expr *call, const value from, const str n)
{
    const int args = call->args.count;
    const bool counts = IS("Num") || IS("IsEmpty") || IS("FilterByPredicate") || IS("ContainsByPredicate");
    value gives;
    if (from.every && list_change(l, call, from, n, &gives)) return gives;
    const value v = from.every && !counts ? listed_now(l, call->at, from) : from;
    const type *item = v.type->item;
    if (v.every && (IS("Num") || IS("IsEmpty")) && takes(l, call, 0, 0)) {
        const char *count = text("purrCount%d", ++l->made);
        put(l, call->at, "mut int %s = 0;", count);
        put(l, call->at, IS("Num") ? "foreach (var purrRow%d in every" STR_FMT ") %s++;" : "foreach (var purrRow%d in every" STR_FMT ") { %s = 1; break; }", l->made, STR_ARG(v.every->name), count);
        return IS("Num") ? (value){.s = (char *)(uintptr_t)count, .type = &t_int, .simple = true} : (value){.s = text("%s == 0", count), .type = &t_bool, .compound = true};
    }
    if (v.table) { // A constant's, which its own functions give one at a time
        const char *many = text("%s_Num", v.table);
        if (IS("Num") && takes(l, call, 0, 0)) return (value){.s = (char *)(uintptr_t)many, .type = &t_int, .simple = true, .is_constant = true};
        if (IS("IsEmpty") && takes(l, call, 0, 0)) return (value){.s = text("%s == 0", many), .type = &t_bool, .compound = true};
        if (IS("Last") && !args) return made(text("%s_At(%s - 1)", v.table, many), item);
        if (IS("IsValidIndex") && takes(l, call, 1, 1)) {
            const char *i = once(l, (value){.s = arg(l, call, 0, &t_int)}, &t_int, call->at);
            return (value){.s = text("%s >= 0 && %s < %s", i, i, many), .type = &t_bool, .compound = true};
        }
        value all = made(text("purrAll%d", ++l->made), v.type);
        all.simple = true;
        put(l, call->at, "%s %s = %s;", type_name(l, v.type, call->at), all.s, v.s);
        return list_call(l, call, all, n);
    }
    if (IS("Num") && takes(l, call, 0, 0)) return (value){.s = text("%s.count", v.s), .type = &t_int, .simple = v.simple};
    if (IS("IsEmpty") && takes(l, call, 0, 0)) return (value){.s = text("%s.count == 0", v.s), .type = &t_bool, .compound = true};
    if (IS("Contains") && takes(l, call, 1, 1)) return made(in_list(l, item, v.s, arg(l, call, 0, item), true), &t_bool);
    if ((IS("Last") && args <= 1) || (IS("Top") && !args)) { // Last(1) is the one before the last
        const char *back = args ? wrap((value){.s = text("1 + %s", arg(l, call, 0, &t_int)), .compound = true}) : "1";
        return item_at(v, text("%s.count - %s", v.s, back), v.path ? text("purrOther.%s.count - %s", v.path, back) : NULL);
    }
    if (IS("IsValidIndex") && takes(l, call, 1, 1)) {
        value at = {.s = arg(l, call, 0, &t_int), .compound = call->args.items[0]->kind != E_NAME};
        const bool captures = l->captures;
        l->captures |= moves_on(l, call->args.items[0]);
        at = (value){.s = once(l, at, &t_int, call->at), .compound = !l->captures && at.compound};
        l->captures = captures;
        const char *i = wrap(at);
        return made(text("(%s >= 0 && %s < %s.count)", i, i, v.s), &t_bool);
    }
    const bool last = IS("FindLast");
    if (((IS("Find") || last) && args >= 1 && args <= 2) || (IS("IndexOfByKey") && args == 1)) {
        char *at = last ? place_of(l, call, v, "FindLastIndex", "", NULL, item->kind == K_STRING ? in_small(made(held(l, call, 0, item), item)) : held(l, call, 0, item))
            : at_in_list(l, item, v.s, arg(l, call, 0, item));
        if (args == 1) return made(at, &t_int);
        value where; // Find(Item, Index): whether it's there, and where
        if (!lend_arg(l, call, 1, &t_int, &where)) return lost(l);
        const value place = read_now(l, call, at, &t_int);
        put_change(l, call->at, where, "", text(" = %s", place.s));
        return l->line == call ? made("", &t_void) : made(text("%s >= 0", place.s), &t_bool);
    }
    if (IS("FindByKey") && args == 1) return found_item(v, read_now(l, call, at_in_list(l, item, v.s, arg(l, call, 0, item)), &t_int).s);
    const expr *asks = args ? call->args.items[0] : NULL;
    if ((IS("IndexOfByPredicate") || IS("FindByPredicate")) && args == 1) {
        char *at = place_of(l, call, v, "FindIndex", "", asks, NULL);
        return IS("FindByPredicate") ? found_item(v, at) : (value){.s = at, .type = &t_int, .simple = true};
    }
    if (IS("FindLastByPredicate") && args >= 1 && args <= 2)
        return (value){.s = place_of(l, call, v, "FindLastIndex", args == 2 ? text(", from: %s - 1", held(l, call, 1, &t_int)) : "", asks, NULL), .type = &t_int, .simple = true};
    if (IS("ContainsByPredicate") && args == 1) {
        char *has = text("purrHas%d", ++l->made);
        if (!v.every) put_list_block(l, call->at, text("bool %s = ", has), v, "Any", "", asks, NULL);
        else {
            put(l, call->at, "mut bool %s = false;", has);
            const round r = open_round(l, call->at, v, asks, R_EACH);
            put(l, call->at, "if (%s)", holds(l, asks, r.item));
            put_open(l);
            put(l, call->at, "%s = true;", has);
            put(l, call->at, "break;");
            put_close(l);
            put_close(l);
        }
        return (value){.s = has, .type = &t_bool, .simple = true};
    }
    if (IS("FilterByPredicate") && args == 1) {
        char *all = text("purrAll%d", ++l->made);
        if (!v.every) put_list_block(l, call->at, text("%s %s = ", type_name(l, v.type, call->at), all), v, "Where", "", asks, NULL);
        else {
            put(l, call->at, "mut %s %s = [];", type_name(l, v.type, call->at), all);
            const round r = open_round(l, call->at, v, asks, R_EACH);
            put(l, call->at, "if (%s) %s.Add(%s);", holds(l, asks, r.item), all, r.item.s);
            put_close(l);
        }
        return (value){.s = all, .type = v.type, .simple = true};
    }
    if (list_change(l, call, v, n, &gives)) return gives;
    return list_refused(l, call, n);
}
#undef IS
