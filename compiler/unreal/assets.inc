// Included by lower.c: the game's data assets, whose classes derive from UDataAsset. A class
// that derives from Unreal's own and all that derive from it are one `data` type of the Purr, and each asset of theirs a
// row, which the editor writes with the values it has (PurrBuild.cpp). An asset is the same the whole match.

static decl *assets_of(const decl *d)
{
    while (d->parent) d = d->parent;
    return (decl *)(uintptr_t)d;
}

static type *asset_type(decl *d)
{
    type *t = NEW(type);
    *t = (type){.kind = K_ASSET, .of = d, .name = d->name};
    return t;
}

// What a method of no Actor's is called on
static const type *self_type(decl *d)
{
    return d->asset ? asset_type(d) : struct_type(d);
}

// `d` and those that derive from it, each numbered before its own: what derives from `d` is from d->first to d->last
static void number_assets(lowering *l, decl *d, int *number)
{
    use(l, d);
    d->first = ++*number;
    for (int i = 0; i < d->methods.count; i++) {
        method *m = d->methods.items[i], *base = d->parent ? cpp_same_method(d->parent, m) : NULL;
        if (base && base->is_virtual) {
            m->is_virtual = true;
            m->over = base;
        }
        if (m->mark == M_NONE) continue;
        diag_error(m->mark_at, "PUE0003: " STR_FMT " is a data asset, which nothing runs: " STR_FMT " is for a method of a simulated class", STR_ARG(d->name), STR_ARG(m->name));
        diag_note("take its mark off, and call it from the Actor that has the asset: Weapon->" STR_FMT "()", STR_ARG(m->name));
    }
    for (int i = 0; i < l->prog.decls.count; i++)
        if (l->prog.decls.items[i]->asset && l->prog.decls.items[i]->parent == d) number_assets(l, l->prog.decls.items[i], number);
    d->last = *number;
}

static void ask_of_row(lowering *l, bool *asked)
{
    if (*asked) return;
    *asked = l->grew = true;
}

static bool is_curve(const decl *root)
{
    return str_eq_c(root->name, "UCurveBase");
}

// The class whose `data` type `d`'s assets are rows of, which the match has from now on
static decl *use_assets(lowering *l, const decl *d)
{
    decl *const root = assets_of(d);
    int number = 0;
    if (!root->first) number_assets(l, root, &number);
    return root;
}

// The project's own code names a class of curves: each asset of it is a row, as code can be sent any
static decl *name_assets(lowering *l, const decl *d, const loc at)
{
    decl *const root = use_assets(l, d);
    if (is_curve(root) && l->source_count && at.file >= l->sources[0].file) ask_of_row(l, &((decl *)(uintptr_t)d)->named_row);
    return root;
}

// Whether `row` is an asset of `d`'s or of a class that derives from it, for an && or a ?
static char *is_asset_of(lowering *l, const char *row, const decl *d)
{
    decl *const root = use_assets(l, d);
    if (d == root) return text("%s != default", row);
    ask_of_row(l, &root->asks_class);
    return d->first == d->last ? text("%s.purrClass == %d", row, d->first) : text("%s.purrClass >= %d && %s.purrClass <= %d", row, d->first, row, d->last);
}

// The asset `v` is, by a name that can be written more than once
static const char *named_asset(lowering *l, const value v, const loc at)
{
    if (v.simple) return v.s;
    const char *name = text("purrAt%d", ++l->made);
    put(l, at, "%s %s = %s;", type_name(l, v.type, at), name, v.s);
    return name;
}

// Cast<UGun>(Weapon), Weapon->IsA<UGun>(). False once an error says that no asset can be both
static bool may_be(lowering *l, const loc at, const value v, const decl *d)
{
    if (v.type->kind == K_ASSET && d && d->asset && (is_a(v.type->of, d) || is_a(d, v.type->of))) return true;
    if (v.type->kind == K_BAD) return false;
    SAY(l, at, "PUE0005: a " STR_FMT " is never a " STR_FMT, STR_ARG(said_name(v.type)), STR_ARG(d ? d->name : str_from("simulated class")));
    if (v.type->kind == K_ASSET && !(d && d->asset)) NOTE(l, "a data asset is cast to a class that derives from its own");
    return false;
}

static value asset_cast(lowering *l, const loc at, const value v, decl *d)
{
    if (!may_be(l, at, v, d)) return lost(l);
    use_assets(l, d);
    if (is_a(v.type->of, d)) return (value){.s = v.s, .type = asset_type(d), .simple = v.simple, .compound = v.compound};
    const char *row = named_asset(l, v, at);
    return made(text("(%s ? %s : default)", is_asset_of(l, row, d), row), asset_type(d));
}

// The first type in `t` a row can't hold, NULL for none
static const type *not_in_row(lowering *l, const type *t)
{
    if (t->kind == K_LIST) return t->item->kind == K_LIST ? t : not_in_row(l, t->item);
    if (t->kind == K_STRUCT && !t->of->purr && !is_input(t)) {
        cpp_parse_decl(&l->prog, t->of);
        for (int i = 0; i < t->of->fields.count; i++) {
            const type *in = t->of->fields.items[i].constant ? NULL : not_in_row(l, t->of->fields.items[i].type);
            if (in) return in;
        }
        return NULL;
    }
    return (t->kind >= K_BOOL && t->kind <= K_TURN) || t->kind == K_ENUM || t->kind == K_STRUCT || t->kind == K_CLASS || t->kind == K_ASSET ? NULL : t;
}

static void say_no_row(lowering *l, const loc at, const decl *d, const field *f, const type *t)
{
    const str is = said_name(t);
    SAY(l, at, "PUE0021: simulated code can't read " STR_FMT "'s " STR_FMT ": the match has no " STR_FMT " of a %s", STR_ARG(type_shown(d)), STR_ARG(f->name), STR_ARG(is), d->row_of ? "table's row" : "data asset");
    if (t->kind == K_MAP || t->kind == K_SET)
        NOTE(l, "%s", t->kind == K_MAP ? "write a TArray of a USTRUCT with the key in it: USTRUCT(BlueprintType) struct FCost { GENERATED_BODY() UPROPERTY(EditAnywhere) EAmmo Ammo; UPROPERTY(EditAnywhere) int32 Cost = 0; };"
            : "write a TArray");
    else if (t->kind == K_OBJECT) NOTE(l, "an asset names no Actor of a level. A class to spawn is a TSubclassOf<" STR_FMT ">", STR_ARG(t->of ? t->of->name : str_from("ASimulatedActor")));
    else if (str_eq_c(is, "FText")) NOTE(l, "write FString, or an enum class for a fixed set of names");
    else if (is.len && is.ptr[is.len - 1] == ']') NOTE(l, "write TArray");
    else NOTE(l, "what only Unreal has is read where this machine shows it, in Tick or an ON(..., Local) method, from the same %s", d->row_of ? "row" : "asset");
}

// What a curve is asked in the match, where it's asked something else
static void say_curve(lowering *l, const decl *d)
{
    const bool places = str_eq_c(d->name, "UCurveVector") || str_eq_c(d->name, "FRuntimeVectorCurve");
    NOTE(l, "a curve is the same the whole match, and what it's asked is its value at a time: %s, or GetTimeRange. For another curve, draw a second in Details and choose: (bBoosted ? Boost : Speed)",
        str_eq_c(d->name, "UCurveFloat") ? "Curve->GetFloatValue(Time)" : str_eq_c(d->name, "UCurveLinearColor") ? "Curve->GetLinearColorValue(Time)" : str_eq_c(d->name, "FRuntimeCurveLinearColor") ? "Curve.GetLinearColorValue(Time)" : places && d->name.ptr[0] == 'U' ? "Curve->GetVectorValue(Time)" : places ? "Curve.GetValue(Time)"
            : str_eq_c(d->name, "FRichCurve") ? "Curve.Eval(Time)" : "Curve.GetRichCurveConst()->Eval(Time)");
}

// What an asset has, by its name: Weapon->Damage. `a`: which asset
static value asset_member(lowering *l, const value a, const expr *e)
{
    decl *const d = a.type->of, *const root = use_assets(l, d);
    if (str_eq_c(d->name, "UCurveFloat") && str_eq_c(e->name, "FloatCurve")) { // Curve->FloatCurve.Eval(Time), which is the same row
        value v = a;
        v.type = asset_type(cpp_find(&l->prog, str_from("FRichCurve")));
        return v;
    }
    const decl *of = NULL;
    field *const f = (field *)(uintptr_t)field_of(d, e->name, &of);
    if (f && f->constant) return lower_constant(l, (decl *)(uintptr_t)of, f, text(STR_FMT "_" STR_FMT, STR_ARG(of->name), STR_ARG(f->name)));
    if (f) {
        const type *no = not_in_row(l, f->type);
        if (no) {
            say_no_row(l, e->at, of, f, no);
            return lost(l);
        }
        if (!f->purr) f->purr = of == root ? str_to_cstr(f->name) : text(STR_FMT "_" STR_FMT, STR_ARG(of->name), STR_ARG(f->name));
        ask_of_row(l, &f->named);
        return (value){.s = text("%s.%s", wrap(a), f->purr), .type = f->type, .simple = a.simple, .asset = wrap(a)};
    }
    for (const decl *c = d; c; c = c->parent)
        for (int i = 0; i < c->plain.count; i++) {
            if (!str_eq(c->plain.items[i].name, e->name)) continue;
            SAY(l, e->at, "PUE0021: simulated code can't read " STR_FMT "'s " STR_FMT ", which has no UPROPERTY: no asset saves it", STR_ARG(c->name), STR_ARG(e->name));
            NOTE(l, "put UPROPERTY(EditAnywhere) before it, and set it in each asset");
            return lost(l);
        }
    SAY(l, e->at, "PUE0007: " STR_FMT " has no '" STR_FMT "' simulated code can read", STR_ARG(type_shown(d)), STR_ARG(e->name));
    suggestion near = suggest_start(e->name);
    for (const decl *c = d; c; c = c->parent)
        for (int i = 0; i < c->fields.count; i++) suggest_consider(&near, c->fields.items[i].name);
    if (is_curve(root)) say_curve(l, d);
    else if (l->said) suggest_note(&near);
    return lost(l);
}

// Weapon->GetName(), and GetNameSafe(Weapon), which is "None" for none
static value asset_name(lowering *l, const value v, const bool safely, const loc at)
{
    ask_of_row(l, &use_assets(l, v.type->of)->asks_name);
    if (!safely) return (value){.s = text("%s.purrName", wrap(v)), .type = &t_string, .simple = v.simple};
    const char *row = named_asset(l, v, at);
    return made(text("(%s != default ? %s.purrName : \"None\")", row, row), &t_string);
}

// A call of a virtual method of an asset's, one of whose classes has its own: the one of the class the asset is of, asked
// from the deepest. What it's handed is worked out once, before
static value any_assets(lowering *l, const expr *call, method *m, const methods *over, const value *self, values *given, const exprs *from)
{
    const loc at = call->at;
    const bool line = l->line == call;
    value on = *self;
    on.s = (char *)(uintptr_t)named_asset(l, on, at);
    on.simple = true;
    on.compound = false;
    value *const each = arena_alloc(sizeof(value) * (size_t)(over->count + 1));
    for (int i = 0; i <= over->count; i++) { // The same asset, as the class whose method it is
        each[i] = on;
        each[i].type = asset_type((i < over->count ? over->items[i] : m)->owner);
    }
    bool lines = m->returns->kind == K_VOID || waits(m);
    for (int i = 0; i < given->count; i++) {
        const type *t = m->params.items[i].type;
        lines |= m->params.items[i].changes;
        if (m->params.items[i].changes || given->items[i].type->kind == K_BAD || (given->items[i].simple && same(given->items[i].type, t)) || is_input(t)) continue;
        const char *name = text("purrGiven%d", ++l->made);
        put(l, at, "%s %s = %s;", type_name(l, t, at), name, as(l, given->items[i], t, from->items[i]->at));
        given->items[i] = (value){.s = (char *)(uintptr_t)name, .type = t, .simple = true};
    }
    const bool based = !m->pure || m->from;
    if (!lines) {
        sb all = {0};
        sb_put(&all, "(");
        for (int i = 0; i < over->count; i++)
            sb_printf(&all, "%s ? %s : ", is_asset_of(l, on.s, over->items[i]->owner), run_function(l, at, false, over->items[i], &each[i], given->items, from->items).s);
        sb_printf(&all, "%s)", based ? run_function(l, at, false, m, &each[over->count], given->items, from->items).s : default_of(l, m->returns, at));
        return made(all.data, m->returns);
    }
    const bool says = m->returns->kind != K_VOID && !line;
    if (says && waits(m)) {
        SAY(l, at, "PUE0002: " STR_FMT " can be started here, and not kept or waited for: it's virtual, and which one runs isn't known", STR_ARG(m->name));
        return lost(l);
    }
    const char *into = says ? text("purrSaid%d", ++l->made) : NULL;
    if (says) put(l, at, "mut %s %s = %s;", type_name(l, m->returns, at), into, default_of(l, m->returns, at));
    for (int i = 0; i < over->count + based; i++) {
        method *one = i < over->count ? over->items[i] : m;
        if (one != m) put(l, at, "%sif (%s)", i ? "else " : "", is_asset_of(l, on.s, one->owner));
        else put(l, at, "else");
        put(l, (loc){0}, "{");
        l->depth++;
        const value v = run_function(l, at, !says, one, &each[i], given->items, from->items);
        if (says) put(l, at, "%s = %s;", into, as(l, v, m->returns, at));
        else if (v.s[0]) put(l, at, "%s;", v.s);
        l->depth--;
        put(l, (loc){0}, "}");
    }
    return says ? (value){.s = (char *)(uintptr_t)into, .type = m->returns, .simple = true} : made("", &t_void);
}

static bool table_call(lowering *l, const expr *call, str n, const value *on, value *gives); // tables.inc

// Weapon->Fired(3), of a data asset's
static value asset_call(lowering *l, const expr *call, const str n, const value *on)
{
    decl *const d = on->type->of, *const root = use_assets(l, d);
    const methods all = methods_named(l, d, n);
    if (all.count) return function_call(l, call, &all, on);
    value gives;
    if (table_call(l, call, n, on, &gives)) return gives;
    if (!d->row_of && str_eq_c(n, "GetName") && takes(l, call, 0, 0)) return asset_name(l, *on, false, call->at);
    if (!d->row_of && str_eq_c(n, "IsA") && call->args.count == !call->type) { // IsA<UGun>(), IsA(UGun::StaticClass())
        const expr *named = call->type ? NULL : call->args.items[0];
        const bool one = named && named->kind == E_CALL && named->a->kind == E_SCOPE && str_eq_c(named->a->name, "StaticClass");
        decl *const as_one = call->type ? call->type->of : one ? cpp_find(&l->prog, named->a->scope) : NULL;
        if (!call->type && !one) {
            SAY(l, call->at, "PUE0021: IsA asks of a class by its name in simulated code: Weapon->IsA<UGun>()");
            return lost(l);
        }
        if (!may_be(l, call->at, *on, as_one)) return lost(l);
        return (value){.s = is_asset_of(l, named_asset(l, *on, call->at), is_a(d, as_one) ? root : as_one), .type = &t_bool, .compound = true};
    }
    SAY(l, call->at, "PUE0007: " STR_FMT " has no " STR_FMT " simulated code can call", STR_ARG(type_shown(d)), STR_ARG(n));
    suggestion near = suggest_start(n);
    for (const decl *c = d; c; c = c->parent)
        for (int i = 0; i < c->methods.count; i++) suggest_consider(&near, c->methods.items[i]->name);
    if (is_curve(root)) say_curve(l, d);
    else if (l->said) suggest_note(&near);
    return lost(l);
}

// NewObject<UGun>(this), LoadObject<UGun>(...): false for anything else
static bool makes_asset(lowering *l, const expr *call, const str n)
{
    if (!call->type || !call->type->of || !call->type->of->asset) return false;
    if (!str_eq_c(n, "NewObject") && !str_eq_c(n, "DuplicateObject") && !str_eq_c(n, "LoadObject") && !str_eq_c(n, "StaticLoadObject")) return false;
    const str d = call->type->of->name;
    SAY(l, call->at, "PUE0021: a match's data assets are those of the project, with the values they were built with: simulated code makes and loads none");
    NOTE(l, "make the asset in the Content Browser, and name it by a field: UPROPERTY(EditAnywhere) TObjectPtr<" STR_FMT "> Data;. What changes in a match is a USTRUCT's", STR_ARG(d));
    return true;
}

// A write to what an asset has
static void say_asset(lowering *l, const loc at)
{
    SAY(l, at, "PUE0021: this is a data asset's or a Data Table's, which is the same the whole match");
    NOTE(l, "keep what changes in a UPROPERTY of the Actor's or in a copy: UPROPERTY() int32 Shots = 0;, set where it comes into the match, Shots = Weapon->Shots;");
}

// The item of a loop through what an asset has, by auto&: a write to it is one to the asset's
static void of_asset(const stmt *s, local *item, const value v)
{
    if (!s->init->refers || s->init->constant) return;
    value *is = NEW(value);
    *is = (value){.s = item->out, .type = item->type, .simple = true, .asset = v.asset};
    item->is = is;
}

// for (const FStage& Stage : Weapon->Stages), each read out of the build's own with no list made. False where the items
// have a text or a list in them, whose list is made as it's read
static bool each_of_asset(lowering *l, const stmt *s, const value v)
{
    const size_t row = strlen(v.asset);
    const char *of = strncmp(v.s, v.asset, row) == 0 && v.s[row] == '.' ? v.s + row : NULL;
    if (!of || strpbrk(of + 1, ".[") || v.type->kind != K_LIST || !plain(v.type->item)) return false;
    const int had = l->locals.count, number = ++l->made;
    const char *at = text("purrAt%d", number);
    put(l, s->at, "var purrRow%d = %s;", number, v.asset);
    put(l, s->at, "for (mut int %s = 0; %s < purrRow%d%s.count; %s++)", at, at, number, of, at);
    put(l, (loc){0}, "{");
    l->depth++;
    local *item = add_local(l, s->init->name, v.type->item);
    item->constant = true;
    of_asset(s, item, v);
    put(l, s->at, "%s %s = purrRow%d%s[%s];", type_name(l, item->type, s->at), item->out, number, of, at);
    if (s->body->kind == S_BLOCK) lower_list(l, s->body);
    else lower_stmt(l, s->body);
    l->depth--;
    put(l, (loc){0}, "}");
    l->locals.count = had;
    return true;
}

// The `data` type of a family's assets: what simulated code reads of them, which is all the editor writes of each
static void put_rows(lowering *l, const decl *root)
{
    put(l, root->at, "data " STR_FMT, STR_ARG(root->name));
    put(l, (loc){0}, "{");
    l->depth++;
    if (root->asks_name) put(l, (loc){0}, "string purrName;");
    if (root->asks_class) put(l, (loc){0}, "int purrClass;");
    bool any = root->asks_name || root->asks_class;
    for (int i = 0; i < l->prog.decls.count; i++) {
        const decl *d = l->prog.decls.items[i];
        if (!d->asset || assets_of(d) != root) continue;
        if (is_curve(root)) { // Which of the project's are rows, and those drawn in Details with them (PurrCurveRows.cpp)
            if (l->said && d->name.ptr[0] == 'U') sb_printf(&l->held, "curves\t" STR_FMT "\t%d\t%s\t%s\n", STR_ARG(d->name), root->asks_class ? d->first : 0, d->named_row ? "All" : "-", root->asks_name ? "Named" : "-");
        } else if (l->said && d->row_of) sb_printf(&l->held, "rows\t" STR_FMT "\t" STR_FMT "\t" STR_FMT "\t%d\n", STR_ARG(d->row_of->name), STR_ARG(d->name), STR_ARG(root->name), root->asks_class ? d->first : 0);
        else if (l->said) sb_printf(&l->held, "asset\t" STR_FMT "\t" STR_FMT "\t%d\t%s\n", STR_ARG(d->name), STR_ARG(root->name), root->asks_class ? d->first : 0, root->asks_name ? "Named" : "-");
        for (int k = 0; k < d->fields.count; k++) {
            const field *f = &d->fields.items[k];
            if (!f->named || f->constant) continue;
            any = true;
            put(l, f->at, "%s %s;", type_name(l, f->type, f->at), f->purr);
            if (l->said) sb_printf(&l->held, STR_FMT "\t" STR_FMT "\t%s\n", STR_ARG(d->name), STR_ARG(f->name), f->purr);
        }
    }
    if (!any) put(l, (loc){0}, "bool purrNothing;"); // Only which one it is is asked
    l->depth--;
    put(l, (loc){0}, "}");
    put(l, (loc){0}, "");
}
