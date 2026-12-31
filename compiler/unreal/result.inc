// What the match came to. Included by lower.c, above match_call.
//
// Match::Result<FRaceResult>() is the match's one value of the project's USTRUCT that derives from FMatchResult: read or
// changed where it is, in any tick, as a UPROPERTY is. It is a singleton's field marked [MatchResult], which purr gives as
// JSON once the match is over and from its replay.

#define RESULT_EXAMPLE "USTRUCT(BlueprintType) struct FRaceResult : public FMatchResult { GENERATED_BODY() UPROPERTY() FPlayerID Winner; };"

static value result_call(lowering *l, const expr *call)
{
    if (!takes(l, call, 0, 0)) return lost(l);
    const type *t = call->type;
    if (!t || !t->of || t->of != l->result) {
        if (!t) SAY(l, call->at, "PUE0022: Match::Result doesn't say which result: write its type");
        else SAY(l, call->at, "PUE0022: " STR_FMT " isn't the match's result, a USTRUCT that derives from FMatchResult", STR_ARG(t->of ? t->of->name : t->name));
        if (l->result) NOTE(l, "this match's is Match::Result<" STR_FMT ">()", STR_ARG(l->result->name));
        else NOTE(l, RESULT_EXAMPLE " is one, and Match::Result<FRaceResult>().Winner = OwnerId; sets it");
        return lost(l);
    }
    use(l, l->result);
    reach(l, N_RESULT);
    return (value){.s = "purrResult.result", .type = t, .simple = true, .place = true, .of = l->result};
}

// The first field a result can't keep, which means nothing once the match is over: an Actor, a class or an asset
static const field *not_in_result(const decl *d, const decl **in, const int depth)
{
    for (int i = 0; depth < 16 && i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (f->constant) continue;
        for (const type *t = f->type; t; t = t->kind == K_LIST || t->kind == K_MAP || t->kind == K_SET ? t->item : NULL) {
            const type *each[] = {t, t->kind == K_MAP ? t->key : NULL};
            for (int k = 0; k < 2; k++) {
                if (!each[k]) continue;
                *in = d;
                if (each[k]->kind == K_OBJECT || each[k]->kind == K_CLASS || each[k]->kind == K_ASSET) return f;
                const field *inner = each[k]->kind == K_STRUCT && each[k]->of != d ? not_in_result(each[k]->of, in, depth + 1) : NULL;
                if (inner) return inner;
            }
        }
    }
    return NULL;
}

static void put_result(lowering *l)
{
    if (!l->result || !l->result->used) return;
    const decl *in = NULL;
    const field *f = not_in_result(l->result, &in, 0);
    if (f) {
        const type *t = f->type;
        while (t->kind == K_LIST || t->kind == K_SET || t->kind == K_MAP) t = t->kind == K_MAP && (t->key->kind == K_OBJECT || t->key->kind == K_CLASS || t->key->kind == K_ASSET) ? t->key : t->item;
        const bool actor = t->kind == K_OBJECT;
        SAY(l, f->at, actor ? "PUE0022: the match's result can't keep " STR_FMT "'s " STR_FMT ", an Actor, which is gone when the match is over"
                            : "PUE0022: the match's result can't keep " STR_FMT "'s " STR_FMT ", which only this build of the game can name", STR_ARG(in->name), STR_ARG(f->name));
        if (actor) NOTE(l, "keep its player, FPlayerID " STR_FMT ", a number or its name", STR_ARG(f->name));
        else NOTE(l, "keep its name, FString " STR_FMT, STR_ARG(f->name));
        lose(l, f->at);
        return;
    }
    put(l, l->result->at, "// What the match came to: Match::Result<" STR_FMT ">()", STR_ARG(l->result->name));
    put(l, l->result->at, "singleton UnrealMatchResult { [MatchResult] " STR_FMT " result = " STR_FMT " { }; }", STR_ARG(l->result->name), STR_ARG(l->result->name));
    put(l, (loc){0}, "");
    if (l->said) sb_printf(&l->held, "result\t" STR_FMT "\n", STR_ARG(l->result->name));
}

// Once every method is written: a result nothing sets would be its defaults in every match
static void say_result_unset(const lowering *l)
{
    if (!l->result || l->result_set) return;
    const decl *d = l->result;
    diag_error_rule(d->at, "PUE0022: no simulated code sets " STR_FMT ", so every match would end with the same result", STR_ARG(d->name));
    int first = 0;
    while (first < d->fields.count && d->fields.items[first].constant) first++;
    if (first < d->fields.count) diag_note("set it before the match finishes: Match::Result<" STR_FMT ">()." STR_FMT " = ...;", STR_ARG(d->name), STR_ARG(d->fields.items[first].name));
    else diag_note("give it a UPROPERTY() that says what the match came to, as FPlayerID Winner, and set that before the match finishes");
}
