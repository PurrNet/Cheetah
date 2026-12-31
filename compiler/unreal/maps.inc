// Included by lower.c: TMap's and TSet's methods, and a loop by an iterator

static value map_refused(lowering *l, const expr *call, const str n, const bool set)
{
    SAY(l, call->at, "PUE0002: simulated code can't call %s::" STR_FMT " this way", set ? "TSet" : "TMap", STR_ARG(n));
    if (str_eq_c(n, "CreateIterator") || str_eq_c(n, "CreateConstIterator")) NOTE(l, "write for (auto It = %s.CreateIterator(); It; ++It), or for (auto& One : %s)", set ? "Set" : "Map", set ? "Set" : "Map");
    else NOTE(l, "%s", set ? "it has Num, IsEmpty, Contains(Item), Add(Item), Remove(Item), Append(Items), Array(), Union, Intersect, Difference, SymmetricDifference and Includes(Set), Sort(Lambda), "
            "Empty() and Reset(), and for (const auto& Item : Set) goes through it"
        : "it has Num, IsEmpty, Contains(Key), [Key], Find(Key), FindRef(Key), FindChecked(Key), FindOrAdd(Key), FindKey(Value), Add(Key, Value), Remove(Key), RemoveAndCopyValue(Key, Out), "
          "FindAndRemoveChecked(Key), Append(Map), KeySort(Lambda), ValueSort(Lambda), FilterByPredicate(Lambda), Empty(), Reset(), GetKeys(Out), GenerateKeyArray(Out) and "
          "GenerateValueArray(Out), and for (auto& Pair : Map) goes through it");
    return lost(l);
}

static const type *list_of(const type *item)
{
    type *list = NEW(type);
    *list = (type){.kind = K_LIST, .item = item, .name = {"TArray", 6}};
    return list;
}

// Every one of `from`, a set or an array, that `test` doesn't have, added to the set `v`
static void put_each(lowering *l, const loc at, const value v, const char *from, const char *test, const bool has)
{
    const char *one = text("purrOne%d", ++l->made);
    put(l, at, "foreach (var %s in %s)", one, from);
    put_open(l);
    if (test) put(l, at, "if (%s%s.Has(%s)) continue;", has ? "!" : "", test, one);
    put_change(l, at, v, "", text(".Add(%s)", one));
    put_close(l);
}

// TSet's methods of two sets. False for another
static bool two_sets(lowering *l, const expr *call, const value v, const str n, value *gives)
{
    const bool either = str_eq_c(n, "Union"), both = str_eq_c(n, "Intersect"), rest = str_eq_c(n, "Difference"), one = str_eq_c(n, "SymmetricDifference"), has = str_eq_c(n, "Includes");
    if (!either && !both && !rest && !one && !has) return false;
    const loc at = call->at;
    *gives = (value){.s = "default", .type = &bad};
    const value to = takes(l, call, 1, 1) ? lower_for(l, call->args.items[0], v.type) : lost(l);
    if (to.type->kind == K_BAD) return true;
    if (!same(to.type, v.type)) {
        SAY(l, call->args.items[0]->at, "PUE0005: " STR_FMT " takes a TSet of what this one holds", STR_ARG(n));
        *gives = lost(l);
        return true;
    }
    const int k = ++l->made;
    char *a = text("purrA%d", k), *b = text("purrB%d", k), *all = text("purrAll%d", k);
    put(l, at, "%s %s = %s;", type_name(l, v.type, at), a, v.s);
    put(l, at, "%s %s = %s;", type_name(l, v.type, at), b, to.s);
    if (has) { // Whether every one of the other is in this one
        put(l, at, "mut bool %s = %s.count <= %s.count;", all, b, a);
        put(l, at, "foreach (var purrOne%d in %s)", k, b);
        put_open(l);
        put(l, at, "if (!%s) break;", all);
        put(l, at, "%s = %s.Has(purrOne%d);", all, a, k);
        put_close(l);
        *gives = (value){.s = all, .type = &t_bool, .simple = true};
        return true;
    }
    const value made_of = {.s = all, .type = v.type, .simple = true};
    put(l, at, "mut %s %s = %s;", type_name(l, v.type, at), all, either ? a : "[]");
    if (either) put_each(l, at, made_of, b, NULL, false);
    if (both) { // In the order of the smaller, as Unreal's
        put(l, at, "if (%s.count > %s.count)", a, b);
        put_open(l);
        put_each(l, at, made_of, b, a, true);
        put_close(l);
        put(l, at, "else");
        put_open(l);
        put_each(l, at, made_of, a, b, true);
        put_close(l);
    }
    if (rest || one) put_each(l, at, made_of, a, b, false);
    if (one) put_each(l, at, made_of, b, a, false);
    *gives = made_of;
    return true;
}

// A map's keys, or a set, in the order `written` says, or in that of a map's values
static void sort_map(lowering *l, const loc at, const value v, const expr *written, const bool by_value)
{
    const bool set = v.type->kind == K_SET;
    const type *key = set ? v.type->item : v.type->key;
    const int n = ++l->made;
    const char *was = text("purrWas%d", n), *keys = text("purrKeys%d", n), *one = text("purrOne%d", n);
    put(l, at, "%s %s = %s;", type_name(l, v.type, at), was, v.s);
    put(l, at, "mut List<%s> %s = [];", type_name(l, key, at), keys);
    put(l, at, "foreach (var %s in %s) %s.Add(%s%s);", one, was, keys, one, set ? "" : ".key");
    if (by_value) {
        const value a = {.s = text("%s[purrA%d]", was, n), .type = v.type->item}, b = {.s = text("%s[purrB%d]", was, n), .type = v.type->item};
        put(l, at, "%s.Sort(purrA%d, purrB%d)", keys, n, n);
        put_open(l);
        put(l, at, "return %s;", goes_first(l, at, written, a, b));
        put_close(l);
    } else put_sort(l, at, keys, key, written, NULL);
    put_change(l, at, v, "", ".Clear()");
    put(l, at, "foreach (var %s in %s)", one, keys);
    put_open(l);
    if (set) put_change(l, at, v, "", text(".Add(%s)", one));
    else put_change(l, at, map_at(v, one), "", text(" = %s[%s]", was, one));
    put_close(l);
}

#define IS(name) str_eq_c(n, name)

// The methods that go through a map or a set whole. False for another
static bool whole_map_call(lowering *l, const expr *call, const value v, const str n, value *gives)
{
    const bool set = v.type->kind == K_SET, wanted = l->line != call;
    const type *item = v.type->item, *of = set ? item : v.type->key;
    const int args = call->args.count;
    const loc at = call->at;
    *gives = made("", &t_void);
    if ((IS("Reserve") && args == 1) || ((IS("Shrink") || IS("Compact") || IS("CompactStable")) && !args)) {
        room_asked(l, call);
        because(l, keeps_room);
        return true;
    }
    if ((IS("Empty") || IS("Reset")) && args <= 1) {
        if (!can_change(l, call->a->a, v)) {
            *gives = lost(l);
            return true;
        }
        room_asked(l, call);
        put_change(l, at, v, "", ".Clear()");
        return true;
    }
    const bool to_keys = IS("GenerateKeyArray") || IS("GetKeys");
    if (!set && args == 1 && (to_keys || IS("GenerateValueArray"))) {
        const value out = lower_expr(l, call->args.items[0]);
        const bool to_set = IS("GetKeys") && out.type->kind == K_SET;
        if ((out.type->kind != K_LIST && !to_set) || !same(out.type->item, to_keys ? of : item)) {
            if (out.type->kind != K_BAD) SAY(l, at, "PUE0005: " STR_FMT " fills a TArray of the map's %s", STR_ARG(n), to_keys ? "keys" : "values");
            *gives = lost(l);
            return true;
        }
        if (!can_change(l, call->args.items[0], out)) {
            *gives = lost(l);
            return true;
        }
        const char *row = text("purrPair%d", ++l->made);
        put_change(l, at, out, "", ".Clear()");
        put(l, at, "foreach (var %s in %s)", row, v.s);
        put_open(l);
        put_change(l, at, out, "", text(".Add(%s.%s)", row, to_keys ? "key" : "value"));
        put_close(l);
        if (IS("GetKeys") && wanted) *gives = (value){.s = text("%s.count", out.s), .type = &t_int};
        return true;
    }
    if (set && two_sets(l, call, v, n, gives)) return true;
    if (set && IS("Array") && !args) {
        const type *list = list_of(item);
        const int k = ++l->made;
        put(l, at, "mut %s purrAll%d = [];", type_name(l, list, at), k);
        put(l, at, "foreach (var purrOne%d in %s) purrAll%d.Add(purrOne%d);", k, v.s, k, k);
        *gives = (value){.s = text("purrAll%d", k), .type = list, .simple = true};
        return true;
    }
    const bool by_key = IS("KeySort") || IS("KeyStableSort"), by_value = IS("ValueSort") || IS("ValueStableSort");
    if (args == 1 && (set ? IS("Sort") || IS("StableSort") : by_key || by_value)) {
        if (can_change(l, call->a->a, v)) sort_map(l, at, v, call->args.items[0], by_value);
        else *gives = lost(l);
        return true;
    }
    if (!set && IS("FilterByPredicate") && args == 1) {
        char *all = text("purrAll%d", ++l->made);
        put(l, at, "mut %s %s = [];", type_name(l, v.type, at), all);
        const round r = open_round(l, at, v, NULL, R_EACH);
        put(l, at, "if (%s) %s[%s.key] = %s.value;", holds(l, call->args.items[0], r.item), all, r.item.s, r.item.s);
        put_close(l);
        *gives = (value){.s = all, .type = v.type, .simple = true};
        return true;
    }
    if (!set && IS("FindKey") && args == 1) { // The first key that has this value: in a list of it, or an empty one
        char *it = held(l, call, 0, item);
        const value found_of = {.s = text("purrKey%d", ++l->made), .type = list_of(of), .simple = true};
        put(l, at, "mut %s %s = [];", type_name(l, found_of.type, at), found_of.s);
        const round r = open_round(l, at, v, NULL, R_EACH);
        const value one = {.s = text("%s.value", r.item.s), .type = item};
        const bool words = item->kind == K_STRING;
        put(l, at, "if (%s == %s)", words ? in_small(one) : one.s, words ? in_small(made(it, item)) : it);
        put_open(l);
        put(l, at, "%s.Add(%s.key);", found_of.s, r.item.s);
        put(l, at, "break;");
        put_close(l);
        put_close(l);
        *gives = found_item(found_of, "0");
        gives->s = text("(%s.count > 0)", found_of.s);
        return true;
    }
    if (!IS("Append") || args != 1) return false;
    const value from = lower_for(l, call->args.items[0], v.type);
    if (from.type->kind == K_BAD) *gives = lost(l);
    else if (set ? (from.type->kind != K_SET && from.type->kind != K_LIST) || !same(from.type->item, item) : !same(from.type, v.type)) {
        SAY(l, call->args.items[0]->at, set ? "PUE0005: Append takes a TSet or a TArray of what this one holds" : "PUE0005: Append takes a TMap of the same types");
        *gives = lost(l);
    } else if (!can_change(l, call->a->a, v)) *gives = lost(l);
    else {
        const char *all = text("purrFrom%d", ++l->made), *one = text("purrOne%d", l->made);
        put(l, at, "%s %s = %s;", type_name(l, from.type, at), all, from.s);
        put(l, at, "foreach (var %s in %s)", one, all);
        put_open(l);
        if (set) put_change(l, at, v, "", text(".Add(%s)", one));
        else put_change(l, at, map_at(v, text("%s.key", one)), "", text(" = %s.value", one));
        put_close(l);
    }
    return true;
}

// A TMap's or a TSet's methods. `sets`: what is done with what it gives (lowering.sets)
static value map_call(lowering *l, const expr *call, const value v, const str n, const int sets)
{
    const bool set = v.type->kind == K_SET, wanted = l->line != call;
    const type *item = v.type->item, *of = set ? item : v.type->key;
    const int args = call->args.count;
    const loc at = call->at;
    const bool adds = IS("Add") || IS("Emplace");
    if (set && v.s[0] == '[') { // TSet<int32>({ 1, 1 }).Num(): in the Purr [1, 1] is a list till a Set holds it
        value held = {.s = text("purrAt%d", ++l->made), .type = v.type, .simple = true};
        put(l, at, "%s %s = %s;", type_name(l, v.type, at), held.s, v.s);
        return map_call(l, call, held, n, sets);
    }
    if (IS("Num") && takes(l, call, 0, 0)) return (value){.s = text("%s.count", wrap(v)), .type = &t_int, .simple = v.simple};
    if (IS("IsEmpty") && takes(l, call, 0, 0)) return (value){.s = text("%s.count == 0", wrap(v)), .type = &t_bool, .compound = true};
    value gives;
    if (whole_map_call(l, call, v, n, &gives)) return gives;
    const bool copies = !set && IS("RemoveAndCopyValue") && args == 2, takes_out = !set && IS("FindAndRemoveChecked") && args == 1;
    const bool finds = !set && (IS("Find") || IS("FindRef") || IS("FindOrAdd") || IS("FindChecked"));
    const bool with = args == 2 && !set && (adds || IS("FindRef") || IS("FindOrAdd")), says = set && adds && args == 2;
    if (!(args == 1 && (finds || adds || IS("Contains") || IS("Remove"))) && !with && !copies && !takes_out && !says) return map_refused(l, call, n, set);
    const expr *key_of = call->args.items[0];
    const value first = lower_for(l, key_of, of);
    if (first.type->kind == K_BAD) return lost(l);
    value key = {.s = as(l, first, of, key_of->at), .type = of, .simple = first.simple, .is_constant = first.is_constant, .own = first.own};
    if (IS("Contains")) return made(text("%s.Has(%s)", wrap(v), key.s), &t_bool);
    if (IS("FindChecked")) return map_at(v, once(l, key, of, at));
    if (IS("Find")) {
        found *it = NEW(found);
        *it = (found){.map = v, .key = once(l, key, of, at)};
        type *t = NEW(type);
        *t = (type){.kind = K_FOUND, .item = item, .name = str_from(text(STR_FMT "*", STR_ARG(said_name(item))))};
        return (value){.s = text("%s.Has(%s)", wrap(v), it->key), .type = t, .found = it};
    }
    // Written more than once: worked out once
    const bool zero = IS("FindRef") && (item->kind == K_STRUCT || with), makes = IS("FindOrAdd") && (with || sets < (item->kind == K_STRUCT ? 2 : 1));
    if ((zero || makes || copies || takes_out || says || (adds && !set && wanted)) && !key.simple && !key.is_constant) {
        const bool had = l->captures;
        l->captures = true;
        key.s = once(l, key, of, at);
        l->captures = had;
    } else if (!IS("FindRef")) key.s = once(l, key, of, at);
    if (IS("FindRef")) {
        const char *it = map_at(v, key.s).s; // One that isn't there is a zero in the match, and what its struct declares in C++
        if (!zero) return made(text("%s", it), item);
        return made(text("(%s.Has(%s) ? %s : %s)", wrap(v), key.s, it, with ? wrap((value){.s = arg(l, call, 1, item), .compound = true}) : default_of(l, item, at)), item);
    }
    if (!can_change(l, call->a->a, v)) return lost(l);
    if (IS("FindOrAdd")) {
        const value there = map_at(v, key.s);
        if (!makes) return there;
        put_change(l, at, there, text("if (!%s%s.Has(%s)) ", v.entity ? "purrOther." : "", v.entity ? v.path : v.s, key.s),
            text(" = %s", with ? settled(l, v, arg(l, call, 1, item), item, false, at) : default_of(l, item, at)));
        return there;
    }
    const char *removes = text(".Remove(%s)", key.s);
    if (copies || takes_out) {
        const int k = ++l->made;
        value was = {.s = text(copies ? "purrWas%d" : "purrTook%d", k), .type = copies ? &t_bool : item, .simple = true};
        lent out = {0};
        if (copies && !lend_arg(l, call, 1, item, &out)) return lost(l);
        if (takes_out && !wanted) put(l, at, "_ = %s;", map_at(v, key.s).s); // One that isn't there stops the match, as Unreal's does
        else if (takes_out) put(l, at, "%s %s = %s;", type_name(l, item, at), was.s, map_at(v, key.s).s);
        else {
            put(l, at, "bool %s = %s.Has(%s);", was.s, wrap(v), key.s);
            put(l, at, "if (%s) %s = %s;", was.s, out.name, map_at(v, key.s).s);
        }
        put_change(l, at, v, "", removes);
        if (copies && out.later) put_change(l, at, out.to, text("if (%s) ", was.s), text(" = %s", out.name));
        return wanted ? was : made("", &t_void);
    }
    if (says) { // Add(Item, &bWasThere)
        lent out;
        if (!lend_arg(l, call, 1, &t_bool, &out)) return lost(l);
        put(l, at, "%s = %s.Has(%s);", out.name, wrap(v), key.s);
        if (out.later) put_change(l, at, out.to, "", text(" = %s", out.name));
    }
    if (adds) {
        if (set) put_change(l, at, v, "", text(".Add(%s)", key.s));
        else put_change(l, at, map_at(v, key.s), "", text(" = %s", args == 2 ? settled(l, v, arg(l, call, 1, item), item, false, at) : default_of(l, item, at)));
        return wanted && !set ? map_at(v, key.s) : made("", &t_void);
    }
    if (!wanted) {
        put_change(l, at, v, "", removes);
        return made("", &t_void);
    }
    if (v.entity || copied(v, false)) { // How many went, where changing it takes a line
        const char *gone = text("purrGone%d", ++l->made);
        put(l, at, "mut int %s = 0;", gone);
        put_change(l, at, v, text("if ("), text("%s) %s = 1", removes, gone));
        return made((char *)(uintptr_t)gone, &t_int);
    }
    write_to(l, v);
    return made(text("(%s%s ? 1 : 0)", v.s, removes), &t_int);
}
#undef IS

// ---------------------------------------------------------------------------
// for (auto It = Items.CreateIterator(); It; ++It)

// What an iterator goes through: a value's `over`
struct walked {
    value all;
    const char *at; // Which item, the pair or the item itself
};

static bool stmt_calls(const stmt *s, const char *name);

static bool expr_calls(const expr *e, const char *name)
{
    if (!e) return false;
    if ((e->kind == E_CALL && str_eq_c(e->a->name, name)) || (e->code && stmt_calls(e->code->body, name))) return true;
    for (int i = 0; i < e->args.count; i++)
        if (expr_calls(e->args.items[i], name)) return true;
    return expr_calls(e->a, name) || expr_calls(e->b, name) || expr_calls(e->c, name);
}

static bool stmt_calls(const stmt *s, const char *name)
{
    if (!s) return false;
    for (int i = 0; i < s->list.count; i++)
        if (stmt_calls(s->list.items[i], name)) return true;
    return expr_calls(s->e, name) || expr_calls(s->step, name) || stmt_calls(s->init, name) || stmt_calls(s->body, name) || stmt_calls(s->other, name);
}

// It.Key(), It.Value(), It.GetIndex(), It.RemoveCurrent()
static value walk_call(lowering *l, const expr *call, const value it, const str n)
{
    const value all = it.over->all;
    const bool list = all.type->kind == K_LIST, map = all.type->kind == K_MAP, swaps = list && str_eq_c(n, "RemoveCurrentSwap");
    if (!takes(l, call, 0, 0)) return lost(l);
    if (map && str_eq_c(n, "Key")) return entry_key(it.entry);
    if (map && str_eq_c(n, "Value")) return entry_value(l, it.entry);
    if (list && str_eq_c(n, "GetIndex")) return (value){.s = (char *)(uintptr_t)it.over->at, .type = &t_int, .simple = true};
    if (str_eq_c(n, "RemoveCurrent") || swaps) {
        if (!can_change(l, call->a->a, all)) return lost(l);
        if (swaps) remove_range(l, call->at, all, it.over->at, "1", true);
        else put_change(l, call->at, all, "", text(list ? ".RemoveAt(%s)" : map ? ".Remove(%s.key)" : ".Remove(%s)", it.over->at));
        if (list) put(l, call->at, "%s--;", it.over->at);
        return made("", &t_void);
    }
    SAY(l, call->at, "PUE0002: simulated code can't call an iterator's " STR_FMT, STR_ARG(n));
    NOTE(l, "%s", map ? "it has Key(), Value(), ->Key, ->Value and RemoveCurrent()" : list ? "it has *, ->, GetIndex(), RemoveCurrent() and RemoveCurrentSwap()" : "it has * and RemoveCurrent()");
    return lost(l);
}

// *It: the item, a map's as its pair
static value walked_item(const value it)
{
    if (it.over->all.type->kind == K_LIST) return found_at(it);
    value one = it;
    one.over = NULL;
    return one;
}

// The loop, where `s` is one. False for any other `for`
static bool lower_walk(lowering *l, const stmt *s)
{
    const expr *made_by = s->init && s->init->kind == S_LOCAL ? s->init->e : NULL;
    if (!made_by || made_by->kind != E_CALL || made_by->a->kind != E_MEMBER) return false;
    const bool fixed = str_eq_c(made_by->a->name, "CreateConstIterator");
    if (!fixed && !str_eq_c(made_by->a->name, "CreateIterator")) return false;
    const str name = s->init->name;
    const bool steps = s->step && ((s->step->kind == E_UNARY && op(s->step, "++")) || s->step->kind == E_POSTFIX) && s->step->a->kind == E_NAME && str_eq(s->step->a->name, name);
    if (!steps || !s->e || s->e->kind != E_NAME || !str_eq(s->e->name, name) || made_by->args.count) {
        SAY(l, s->at, "PUE0002: an iterator goes through its container one by one: for (auto " STR_FMT " = Items.CreateIterator(); " STR_FMT "; ++" STR_FMT ")", STR_ARG(name), STR_ARG(name), STR_ARG(name));
        return true;
    }
    came(l, s->step);
    came(l, made_by);
    const bool captures = l->captures;
    l->captures = true;
    const value v = lower_expr(l, made_by->a->a);
    l->captures = captures;
    if (v.type->kind == K_BAD) return true;
    if (v.type->kind != K_LIST && v.type->kind != K_MAP && v.type->kind != K_SET) {
        SAY(l, s->at, "PUE0005: " STR_FMT " has no iterator in simulated code", STR_ARG(said_name(v.type)));
        return true;
    }
    const int had = l->locals.count, n = ++l->made;
    struct walked *over = NEW(struct walked);
    value *is = NEW(value);
    over->all = v;
    if (v.type->kind == K_LIST) {
        char *i = text("purrI%d", n);
        over->at = i;
        *is = found_item(v, i);
        is->s = text("(%s < %s.count)", i, v.s);
        put(l, s->at, "for (mut int %s = 0; %s < %s.count; %s++)", i, i, v.s, i);
        add_local(l, name, is->type)->is = is;
    } else {
        char *row = text("purrOne%d", n);
        const char *all = v.s;
        if (stmt_calls(s->body, "RemoveCurrent")) { // What it takes out is still in what it goes through
            all = text("purrAll%d", n);
            put(l, s->at, "var %s = %s;", all, v.s);
        }
        over->at = row;
        *is = (value){.s = row, .type = v.type->item, .simple = true};
        local *it = add_local(l, name, v.type->item);
        if (v.type->kind == K_MAP) {
            entry *of = NEW(entry);
            *of = (entry){.row = row, .map = v, .refers = !fixed && v.place, .slot = it->slot};
            type *pair = NEW(type);
            *pair = (type){.kind = K_PAIR, .key = v.type->key, .item = v.type->item, .name = {"TPair", 5}};
            is->type = pair;
            is->entry = of;
        }
        it->is = is;
        put(l, s->at, "foreach (var %s in %s)", row, all);
    }
    is->over = over;
    lower_body(l, s->body);
    l->locals.count = had;
    return true;
}
