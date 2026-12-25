// Included by lower.c: Unreal's Algo:: over a TArray, a TSet or Match::FindAll, each one loop

static value algo_refused(lowering *l, const expr *call, const str n)
{
    SAY(l, call->at, "PUE0002: simulated code can't call Algo::" STR_FMT " this way", STR_ARG(n));
    NOTE(l, "it has AllOf, AnyOf, NoneOf, Count, CountIf, CountBy, Contains, ContainsBy, Find, FindBy, FindByPredicate, FindLast, FindLastByPredicate, IndexOf, IndexOfBy, IndexOfByPredicate, "
        "MinElement, MinElementBy, MaxElement, MaxElementBy, ForEach, ForEachIf, Transform, TransformIf, Copy, CopyIf, Accumulate, TransformAccumulate, Sort, SortBy, StableSort, StableSortBy "
        "and Reverse");
    return lost(l);
}

// `a sign b`, said at the call
static value operate(lowering *l, const expr *call, const value a, const value b, const char *sign)
{
    expr of = {.kind = E_BINARY, .at = call->at, .name = str_from(sign), .a = (expr *)(uintptr_t)call, .b = (expr *)(uintptr_t)call};
    return lower_operator(l, &of, a, b, sign);
}

static value kept_as(lowering *l, const loc at, const value v, const char *name, const bool changes)
{
    char *kept = text("%s%d", name, ++l->made);
    put(l, at, "%s%s %s = %s;", changes ? "mut " : "", type_name(l, v.type, at), kept, v.s);
    return (value){.s = kept, .type = v.type, .simple = true};
}

// What is asked of each item: a predicate, or whether it, or what `by` makes of it, is `equals`
typedef struct algo_test {
    const expr *asks, *by;
    value equals;
} algo_test;

static char *algo_holds(lowering *l, const expr *call, const algo_test *test, const value item)
{
    if (test->asks) return holds(l, test->asks, item);
    if (!test->equals.type) return as(l, item, &t_bool, call->at);
    return operate(l, call, test->by ? ask(l, test->by, &item, 1, NULL, true) : item, test->equals, "==").s;
}

// The place of the least item, or of the greatest: the first of several
static value algo_least(lowering *l, const expr *call, const value v, const expr *by, const expr *written, const bool greatest)
{
    const loc at = call->at;
    char *best = text("purrAt%d", ++l->made);
    put(l, at, "mut int %s = -1;", best);
    const since so_far = put_so_far(l);
    const round r = open_round(l, at, v, by, R_COUNTS);
    value one = r.item, least = {.s = text("%s[%s]", v.s, best), .type = v.type->item};
    if (by) {
        one = ask(l, by, &r.item, 1, NULL, true);
        if (one.type->kind != K_BAD) one = kept_as(l, at, one, "purrBy", false);
        least = (value){.s = text("purrLeast%s", best + strlen("purrAt")), .type = one.type, .simple = true};
    }
    put(l, at, "if (%s < 0 || %s)", best, wrap((value){.s = greatest ? goes_first(l, at, written, least, one) : goes_first(l, at, written, one, least), .compound = true}));
    put_open(l);
    put(l, at, "%s = %s;", best, r.at);
    if (by) put(l, at, "%s = %s;", least.s, one.s);
    put_close(l);
    put_close(l);
    if (by && one.type->kind != K_BAD) {
        const taken its = take_back(l, so_far);
        put(l, at, "mut %s %s = %s;", type_name(l, one.type, at), least.s, default_of(l, one.type, at));
        put_back(l, its);
    }
    return found_item(v, best);
}

static value algo_call(lowering *l, const expr *call, const str n)
{
#define IS(name) str_eq_c(n, name)
    const loc at = call->at;
    const int args = call->args.count;
    const expr *const *given_to = (const expr *const *)call->args.items;
    static const struct {
        const char *name;
        int least, most;
    } known[] = {{"AllOf", 1, 2}, {"AnyOf", 1, 2}, {"NoneOf", 1, 2}, {"Count", 2, 2}, {"CountIf", 2, 2}, {"CountBy", 3, 3}, {"Contains", 2, 2}, {"ContainsBy", 3, 3}, {"Find", 2, 2}, {"FindBy", 3, 3},
        {"FindByPredicate", 2, 2}, {"FindLast", 2, 2}, {"FindLastBy", 3, 3}, {"FindLastByPredicate", 2, 2}, {"IndexOf", 2, 2}, {"IndexOfBy", 3, 3}, {"IndexOfByPredicate", 2, 2}, {"MinElement", 1, 2},
        {"MinElementBy", 2, 3}, {"MaxElement", 1, 2}, {"MaxElementBy", 2, 3}, {"ForEach", 2, 2}, {"ForEachIf", 3, 3}, {"Transform", 3, 3}, {"TransformIf", 4, 4}, {"Copy", 2, 2}, {"CopyIf", 3, 3},
        {"Accumulate", 2, 3}, {"TransformAccumulate", 3, 4}, {"Sort", 1, 2}, {"SortBy", 2, 3}, {"StableSort", 1, 2}, {"StableSortBy", 2, 3}, {"Reverse", 1, 1}};
    bool has_it = false;
    for (size_t i = 0; i < sizeof known / sizeof *known && !has_it; i++) has_it = IS(known[i].name) && args >= known[i].least && args <= known[i].most;
    if (!has_it) return algo_refused(l, call, n);
    const bool captures = l->captures;
    l->captures = true;
    value v = is_find_all(given_to[0]) ? every_one(l, given_to[0]) : lower_expr(l, given_to[0]);
    l->captures = captures;
    if (v.type->kind == K_BAD) return lost(l);
    if (v.type->kind != K_LIST && v.type->kind != K_SET) {
        SAY(l, given_to[0]->at, "PUE0005: Algo::" STR_FMT " goes through a TArray, a TSet or Match::FindAll<AClass>() in simulated code, not " STR_FMT, STR_ARG(n), STR_ARG(said_name(v.type)));
        return lost(l);
    }
    const bool sorts = IS("Sort") || IS("StableSort"), sorts_by = IS("SortBy") || IS("StableSortBy"), indexes = str_starts_with_c(n, "IndexOf"), finds = str_starts_with_c(n, "Find");
    const bool least = str_starts_with_c(n, "MinElement"), greatest = str_starts_with_c(n, "MaxElement");
    if (sorts || sorts_by || IS("Reverse")) {
        if (v.type->kind != K_LIST || v.every) {
            SAY(l, given_to[0]->at, "PUE0005: Algo::" STR_FMT " changes the TArray it's given", STR_ARG(n));
            if (v.every) NOTE(l, "keep it first: auto Found = Match::FindAll<" STR_FMT ">();", STR_ARG(v.every->name));
            return lost(l);
        }
        if (!can_change(l, given_to[0], v)) return lost(l);
        if (sorts || sorts_by) sort_list(l, at, v, args > 1 + sorts_by ? given_to[1 + sorts_by] : NULL, sorts_by ? given_to[1] : NULL);
        else {
            const value all = at_hand(l, at, v);
            const int k = ++l->made;
            put(l, at, "for (mut int purrI%d = 0; purrI%d < %s.count / 2; purrI%d++)", k, k, all.s, k);
            put_open(l);
            put(l, at, "%s purrOne%d = %s[purrI%d];", type_name(l, v.type->item, at), k, all.s, k);
            put(l, at, "%s[purrI%d] = %s[%s.count - 1 - purrI%d];", all.s, k, all.s, all.s, k);
            put(l, at, "%s[%s.count - 1 - purrI%d] = purrOne%d;", all.s, all.s, k, k);
            put_close(l);
            put_hand(l, at, v, all, "");
        }
        return made("", &t_void);
    }
    if (indexes || finds || least || greatest) { // They say which: a set's, and what FindAll finds, are put in an array first
        v = listed_now(l, at, v);
        if (v.type->kind == K_SET) {
            const value all = kept_as(l, at, (value){.s = "[]", .type = list_of(v.type->item)}, "purrAll", true);
            put(l, at, "foreach (var purrOne%d in %s) %s.Add(purrOne%d);", l->made, v.s, all.s, l->made);
            v = all;
        }
    }
    if (least || greatest) {
        const bool by = args > 1 && (IS("MinElementBy") || IS("MaxElementBy"));
        return algo_least(l, call, v, by ? given_to[1] : NULL, args > 1 + by ? given_to[1 + by] : NULL, greatest);
    }
    const bool asks = IS("CountIf") || IS("FindByPredicate") || IS("FindLastByPredicate") || IS("IndexOfByPredicate") || ((IS("AllOf") || IS("AnyOf") || IS("NoneOf")) && args == 2);
    const bool compares = IS("Count") || IS("CountBy") || IS("Contains") || IS("ContainsBy") || IS("Find") || IS("FindBy") || IS("FindLast") || IS("FindLastBy") || IS("IndexOf") || IS("IndexOfBy");
    algo_test test = {.asks = asks ? given_to[1] : NULL, .by = compares && args == 3 ? given_to[2] : NULL};
    if (compares) {
        const value want = args == 3 ? lower_expr(l, given_to[1]) : lower_as(l, given_to[1], v.type->item);
        if (want.type->kind == K_BAD) return lost(l);
        test.equals = want.is_constant ? want : kept_as(l, at, want, "purrWant", false);
    }
    if (indexes || finds) {
        char *place = text("purrAt%d", ++l->made);
        const value item = open_list_block(l, at, text("int %s = ", place), v, str_starts_with_c(n, "FindLast") ? "FindLastIndex" : "FindIndex", "", asks ? given_to[1] : test.by);
        if (!test.asks || !put_answers(l, test.asks, &item, 1)) put(l, at, "return %s;", algo_holds(l, call, &test, item));
        close_list_block(l);
        return finds ? found_item(v, place) : (value){.s = place, .type = &t_int, .simple = true};
    }
    if (asks || compares || IS("AllOf") || IS("AnyOf") || IS("NoneOf")) {
        const bool counts = str_starts_with_c(n, "Count"), all = IS("AllOf");
        const value gives = kept_as(l, at, (value){.s = counts ? "0" : all ? "true" : "false", .type = counts ? &t_int : &t_bool}, counts ? "purrCount" : "purrHas", true);
        const round r = open_round(l, at, v, asks ? given_to[1] : test.by, R_EACH);
        const char *yes = algo_holds(l, call, &test, r.item);
        put(l, at, all ? "if (!(%s))" : "if (%s)", yes);
        put_open(l);
        if (counts) put(l, at, "%s++;", gives.s);
        else {
            put(l, at, "%s = %s;", gives.s, all ? "false" : "true");
            put(l, at, "break;");
        }
        put_close(l);
        put_close(l);
        return IS("NoneOf") ? made(text("!%s", gives.s), &t_bool) : gives;
    }
    if (IS("Accumulate") || IS("TransformAccumulate")) {
        const bool maps = IS("TransformAccumulate");
        const value from = lower_expr(l, given_to[1 + maps]);
        if (from.type->kind == K_BAD) return lost(l);
        const value sum = kept_as(l, at, from, "purrSum", true);
        const round r = open_round(l, at, v, maps ? given_to[1] : NULL, R_EACH);
        const value one = maps ? ask(l, given_to[1], &r.item, 1, NULL, true) : r.item;
        value next = args == 3 + maps ? ask(l, given_to[2 + maps], (value[]){sum, one}, 2, sum.type, true) : operate(l, call, sum, one, "+");
        if (next.type->kind != K_BAD) put(l, at, "%s = %s;", sum.s, as(l, next, sum.type, at));
        put_close(l);
        return sum;
    }
    // ForEach, Transform and Copy, and each If
    const bool each = str_starts_with_c(n, "ForEach"), maps = str_starts_with_c(n, "Transform"), only = IS("ForEachIf") || IS("TransformIf") || IS("CopyIf");
    value out = {0};
    if (!each) {
        out = lower_expr(l, given_to[1]);
        if (out.type->kind == K_BAD) return lost(l);
        if ((out.type->kind != K_LIST && out.type->kind != K_SET) || (!maps && !same(out.type->item, v.type->item))) {
            SAY(l, given_to[1]->at, "PUE0005: Algo::" STR_FMT " adds to a TArray or a TSet, which goes here", STR_ARG(n));
            return lost(l);
        }
        if (!can_change(l, given_to[1], out)) return lost(l);
    }
    const expr *if_so = only ? given_to[each ? 1 : 2] : NULL, *does = each || maps ? given_to[args - 1] : NULL;
    const round r = open_round(l, at, v, if_so ? if_so : does, R_EACH);
    if (if_so) put(l, at, "if (!(%s)) continue;", holds(l, if_so, r.item));
    if (each) ask(l, does, &r.item, 1, &t_void, true);
    else {
        const value one = maps ? ask(l, does, &r.item, 1, out.type->item, true) : r.item;
        put_change(l, at, out, "", text(".Add(%s)", one.s));
    }
    put_close(l);
    return made("", &t_void);
#undef IS
}
