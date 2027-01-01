// Included by lower.c: Unreal's Data Tables in the match. A table is a data asset, a row of one
// `data` type (assets.inc), and so is each of its rows: a USTRUCT that derives from FTableRowBase has a class of assets
// beside it, decl.rows, which a FWeaponRow* points at one of. What the editor writes of a table is its rows' names, in its
// order and sorted for a search, and a list of the rows for each family of USTRUCTs the code asks (PurrBuild.cpp).

static char table_types[] =
    "UCLASS() class UDataTable : public UDataAsset { GENERATED_BODY()\n"
    // PurrKeys: the names in small letters, sorted by their letters. PurrOrder: which row each is. PurrOther: one whose rows
    // are of no USTRUCT the code asks for, which the editor didn't read
    "UPROPERTY() TArray<FName> PurrNames; UPROPERTY() TArray<FString> PurrKeys; UPROPERTY() TArray<int32> PurrOrder; UPROPERTY() bool PurrOther = false; };\n"
    "UCLASS() class UCompositeDataTable : public UDataTable { GENERATED_BODY() };\n"
    "USTRUCT() struct FDataTableRowHandle { GENERATED_BODY() UPROPERTY() TObjectPtr<UDataTable> DataTable; UPROPERTY() FName RowName;\n"
    "bool IsNull() const { return DataTable == nullptr || RowName == NAME_None; }\n"
    "bool operator==(const FDataTableRowHandle& Other) const { return DataTable == Other.DataTable && RowName == Other.RowName; } };\n";

static decl *table_class(lowering *l)
{
    decl *d = cpp_find(&l->prog, str_from("UDataTable"));
    cpp_parse_decl(&l->prog, d);
    use_assets(l, d);
    return d;
}

// What `table` has by this name, for the editor to write of each
static char *of_table(lowering *l, const char *table, const char *name)
{
    field *f = (field *)(uintptr_t)field_of(table_class(l), str_from(name), NULL);
    if (!f->purr) f->purr = f->name.len ? str_to_cstr(f->name) : NULL;
    ask_of_row(l, &f->named);
    return text("%s.%s", table, f->purr);
}

// ...its rows' names, for code that may ask those of any table
static value names_of(lowering *l, const char *table)
{
    l->table_names = true;
    return (value){.s = of_table(l, table, "PurrNames"), .type = list_of(&t_name), .simple = true, .asset = table};
}

// ...its rows, as those of `row`'s family
static value rows_in(lowering *l, const decl *row, const char *table)
{
    decl *const root = use_assets(l, row), *const of = table_class(l);
    const char *name = text("PurrRows_" STR_FMT, STR_ARG(root->row_of->name));
    if (!field_of(of, str_from(name), NULL)) {
        vec_push(of->fields, ((field){.name = str_from(name), .type = list_of(asset_type(root)), .at = row->at}));
        l->grew = true;
    }
    return (value){.s = of_table(l, table, name), .type = list_of(asset_type(root)), .simple = true, .asset = table};
}

// *Row, all a row has: read of the row itself where one member of it is asked for (value.row)
static value whole_row(lowering *l, const value v, const loc at)
{
    decl *const d = v.type->of->row_of;
    use(l, d);
    if (!d->rows->whole) d->rows->whole = l->grew = true;
    value *row = NEW(value);
    *row = v;
    row->s = (char *)(uintptr_t)named_asset(l, v, at);
    row->simple = true;
    return (value){.s = text("UnrealRow_" STR_FMT "(%s)", STR_ARG(d->name), row->s), .type = struct_type(d), .simple = true, .row = row, .asset = row->s};
}

// The class of the rows FindRow<FWeaponRow> and the like ask for: `t`, what they name. NULL once an error is said
static decl *rows_named(lowering *l, const loc at, const type *t, const str n)
{
    decl *d = t ? t->of : NULL;
    if (d && d->row_of) return d;
    if (d && d->rows) return d->rows;
    SAY(l, at, "PUE0005: " STR_FMT " asks for a table's rows by their USTRUCT%s", STR_ARG(n), d || (t && t->kind != K_BAD) ? text(", which " STR_FMT " isn't", STR_ARG(said_name(t))) : "");
    NOTE(l, "name the one the table was made with, which derives from FTableRowBase: %s" STR_FMT "<FWeaponRow>(...)", str_eq_c(n, "GetRow") ? "Weapon." : "Weapons->", STR_ARG(n));
    return NULL;
}

// What says whether a table's rows are `d`'s, which it calls by a function of its own (put_tables)
static const char *rows_are(lowering *l, decl *d, const char *table, const char *context)
{
    rows_in(l, d, table);
    of_table(l, table, "PurrNames");
    of_table(l, table, "PurrOther");
    ask_of_row(l, &table_class(l)->asks_name);
    if (d != assets_of(d)) is_asset_of(l, table, d);
    if (!d->rows_asked) d->rows_asked = l->grew = true;
    acts(l, "asks a DataTable for its rows, which writes to the log where it has none");
    return text("UnrealRowsAre_" STR_FMT "(%s, %s)", STR_ARG(d->row_of->name), table, context);
}

// The row of `table` by this name. `says`: whether one that isn't there is said, by `context`
static value row_named(lowering *l, const loc at, decl *d, const char *table, const value name, const char *context, const bool says)
{
    (void)at;
    rows_are(l, d, table, context);
    if (!d->row_found) d->row_found = l->grew = true;
    own_need(l, "UnrealNameText(");
    of_table(l, table, "PurrKeys");
    of_table(l, table, "PurrOrder");
    acts(l, "looks a row up, which writes to the log where there's none");
    return made(text("UnrealFindRow_" STR_FMT "(%s, %s, %s, %s, %s)", STR_ARG(d->row_of->name), table, in_small(name), name.s, context, says ? "true" : "false"), asset_type(d));
}

// Whether the argument `i` of `call`, bWarnIfMissing, is written false: a missing row is said unless it is
static bool says_missing(lowering *l, const expr *call, const int i)
{
    if (i >= call->args.count) return true;
    const value v = lower_for(l, call->args.items[i], &t_bool);
    if (strcmp(v.s, "false") == 0 || strcmp(v.s, "true") == 0) return v.s[0] == 't';
    SAY(l, call->args.items[i]->at, "PUE0005: whether a missing row is said is written true or false here");
    return true;
}

// An array by a name that no code has, for a call of the lowering's own
static expr *named_apart(lowering *l, const loc at, const char *name, const value v)
{
    value *is = NEW(value);
    *is = v;
    add_local(l, str_from(name), v.type)->is = is;
    expr *e = NEW(expr);
    *e = (expr){.kind = E_NAME, .at = at, .name = str_from(name)};
    return e;
}

static void put_call_of(lowering *l, const expr *to, const char *method, expr *one)
{
    expr member = {.kind = E_MEMBER, .at = to->at, .a = (expr *)(uintptr_t)to, .name = str_from(method)}, call = {.kind = E_CALL, .at = to->at, .a = &member};
    vec_push(call.args, one);
    lower_expr_stmt(l, &call);
}

// Weapons->FindRow<FWeaponRow>(TEXT("Rifle"), TEXT("Fire")), and what else a UDataTable is asked. False for anything else
static bool table_call(lowering *l, const expr *call, const str n, const value *on, value *gives)
{
    const decl *root = assets_of(on->type->of);
    if (!str_eq_c(root->name, "UDataTable")) return false;
    const loc at = call->at;
    const bool finds = str_eq_c(n, "FindRow"), all = str_eq_c(n, "GetAllRows"), each = str_eq_c(n, "ForeachRow");
    if (str_eq_c(n, "GetRowNames") && takes(l, call, 0, 0)) {
        const char *table = named_asset(l, *on, at);
        *gives = names_of(l, table);
        return true;
    }
    if (str_eq_c(n, "GetRowMap") || str_eq_c(n, "FindRowUnchecked") || str_eq_c(n, "GetRowStruct") || str_eq_c(n, "AddRow") || str_eq_c(n, "RemoveRow") || str_eq_c(n, "EmptyTable")) {
        const bool changes = str_eq_c(n, "AddRow") || str_eq_c(n, "RemoveRow") || str_eq_c(n, "EmptyTable");
        SAY(l, at, changes ? "PUE0021: a Data Table is the same the whole match: simulated code can't call " STR_FMT : "PUE0021: simulated code can't call " STR_FMT ", which gives a row as bytes", STR_ARG(n));
        NOTE(l, "%s", changes ? "keep what changes in a UPROPERTY of the Actor's: a TArray or a TMap of the row's USTRUCT" : "go through them by their USTRUCT: Weapons->ForeachRow<FWeaponRow>(TEXT(\"\"), [&](const FName& Name, const FWeaponRow& Row) { ... });");
        *gives = lost(l);
        return true;
    }
    if (!finds && !all && !each) return false;
    if (!takes(l, call, 2, finds ? 3 : 2)) {
        *gives = lost(l);
        return true;
    }
    const type *asks = call->type;
    if (all && !asks) { // By the array it fills
        const value into = looked_at(l, call->args.items[1], NULL);
        asks = into.type->kind == K_LIST ? into.type->item : into.type;
    }
    decl *d = rows_named(l, at, asks, n);
    if (!d) {
        *gives = lost(l);
        return true;
    }
    if (finds) {
        const value name = made(arg(l, call, 0, &t_name), &t_name);
        const char *context = arg(l, call, 1, &t_string);
        const bool says = says_missing(l, call, 2);
        *gives = row_named(l, at, d, named_asset(l, *on, at), name, context, says);
        return true;
    }
    const char *context = arg(l, call, 0, &t_string), *table = named_asset(l, *on, at);
    value rows = rows_in(l, d, table);
    rows.type = list_of(asset_type(d));
    const int had = l->locals.count;
    *gives = made("", &t_void);
    put(l, at, "if (%s)", rows_are(l, d, table, context));
    put_open(l);
    if (all) put_call_of(l, call->args.items[1], "Append", named_apart(l, at, " rows", rows));
    else {
        const round r = open_round(l, at, rows, NULL, R_COUNTS);
        ask(l, call->args.items[1], (value[]){{.s = text("%s[%s]", of_table(l, table, "PurrNames"), r.at), .type = &t_name}, whole_row(l, r.item, at)}, 2, &t_void, true);
        put_close(l);
    }
    put_close(l);
    l->locals.count = had;
    return true;
}

// Weapon.GetRow<FWeaponRow>(TEXT("Fire")), of a FDataTableRowHandle. False for anything else
static bool row_handle_call(lowering *l, const expr *call, const str n, const value on, value *gives)
{
    if (!str_eq_c(on.type->of->name, "FDataTableRowHandle") || !str_eq_c(n, "GetRow")) return false;
    decl *d = takes(l, call, 1, 1) ? rows_named(l, call->at, call->type, n) : NULL;
    if (!d) {
        *gives = lost(l);
        return true;
    }
    const char *context = arg(l, call, 0, &t_string), *all = on.s;
    if (!on.simple) {
        all = text("purrHandle%d", ++l->made);
        put(l, call->at, "%s %s = %s;", type_name(l, on.type, call->at), all, on.s);
    }
    *gives = row_named(l, call->at, d, text("%s.DataTable", all), (value){.s = text("%s.RowName", all), .type = &t_name, .simple = true}, context, true);
    return true;
}

// UDataTableFunctionLibrary's, which are Blueprint's nodes. False for anything else
static bool table_node(lowering *l, const expr *call, const str of, const str n, value *gives)
{
    if (!str_eq_c(of, "UDataTableFunctionLibrary")) return false;
    const bool names = str_eq_c(n, "GetDataTableRowNames"), has = str_eq_c(n, "DoesDataTableRowExist");
    if (!names && !has) {
        SAY(l, call->at, "PUE0021: simulated code can't call " STR_FMT, STR_ARG(n));
        NOTE(l, "a table is asked for its rows: Weapons->FindRow<FWeaponRow>(Name, TEXT(\"\")), and in a graph by Get Data Table Row, Does Data Table Row Exist and Get Data Table Row Names");
    }
    if ((!names && !has) || !takes(l, call, 2, 2)) {
        *gives = lost(l);
        return true;
    }
    const value on = lower_for(l, call->args.items[0], asset_type(table_class(l)));
    if (on.type->kind == K_BAD) {
        *gives = lost(l);
        return true;
    }
    const char *table = named_asset(l, made(as(l, on, asset_type(table_class(l)), call->args.items[0]->at), asset_type(table_class(l))), call->at);
    if (has) {
        l->finds_rows = l->table_names = true;
        of_table(l, table, "PurrKeys");
        of_table(l, table, "PurrOrder");
        *gives = (value){.s = text("UnrealRowAt(%s, %s) >= 0", table, in_small(made(arg(l, call, 1, &t_name), &t_name))), .type = &t_bool, .compound = true};
        return true;
    }
    const int had = l->locals.count;
    expr all = {.kind = E_ASSIGN, .at = call->at, .name = str_from("="), .a = call->args.items[1]};
    all.b = named_apart(l, call->at, " names", names_of(l, table));
    lower_expr_stmt(l, &all);
    l->locals.count = had;
    *gives = made("", &t_void);
    return true;
}

// The searches the code asks, and what makes a whole row of one. Where nothing used the last kind, there's none (`out`)
static void put_tables(lowering *l)
{
    bool finds = l->finds_rows;
    if (l->said && l->table_names) sb_printf(&l->held, "tables\tnames\n");
    for (int i = 0; i < l->prog.decls.count; i++) {
        decl *const d = l->prog.decls.items[i];
        if (!d->row_of) continue;
        const str of = d->row_of->name;
        const char *rows = text("PurrRows_" STR_FMT, STR_ARG(assets_of(d)->row_of->name));
        finds |= d->row_found;
        const char *const one = d == assets_of(d) ? NULL : is_asset_of(l, "first", d);
        if (d->rows_asked) {
            put(l, (loc){0}, "bool UnrealRowsAre_" STR_FMT "(UDataTable table, string context)", STR_ARG(of));
            put_open(l);
            put(l, (loc){0}, "if (table == default)");
            put_open(l);
            put(l, (loc){0}, "Debug.Log($\"'{context}' asked no DataTable for its rows.\");");
            put(l, (loc){0}, "return false;");
            put_close(l);
            put(l, (loc){0}, "if (table.PurrNames.count == 0 && !table.PurrOther) return true;");
            if (one) put(l, (loc){0}, "if (table.%s.count > 0)", rows);
            else put(l, (loc){0}, "if (table.%s.count > 0) return true;", rows);
            if (one) {
                put_open(l);
                put(l, (loc){0}, "var first = table.%s[0];", rows);
                put(l, (loc){0}, "if (%s) return true;", one);
                put_close(l);
            }
            put(l, (loc){0}, "Debug.Log($\"'{context}' asked DataTable '{table.purrName}' for rows of " STR_FMT ", which its Row Structure isn't.\");", STR_ARG(of));
            put(l, (loc){0}, "return false;");
            put_close(l);
            put(l, (loc){0}, "");
        }
        if (d->row_found) {
            put(l, (loc){0}, STR_FMT " UnrealFindRow_" STR_FMT "(UDataTable table, string key, string name, string context, bool says)", STR_ARG(assets_of(d)->name), STR_ARG(of));
            put_open(l);
            put(l, (loc){0}, "if (!UnrealRowsAre_" STR_FMT "(table, context)) return default;", STR_ARG(of));
            put(l, (loc){0}, "int at = UnrealRowAt(table, key);");
            put(l, (loc){0}, "if (at >= 0) return table.%s[at];", rows);
            put(l, (loc){0}, "if (says) Debug.Log($\"Row '{UnrealNameText(name)}' not found in DataTable '{table.purrName}' for context '{context}'.\");");
            put(l, (loc){0}, "return default;");
            put_close(l);
            put(l, (loc){0}, "");
        }
        if (!d->whole || !strstr(l->out.data, text("UnrealRow_" STR_FMT "(", STR_ARG(of)))) continue;
        const decl *const s = d->row_of;
        sb all = {0};
        for (int k = 0; k < s->fields.count; k++) {
            if (s->fields.items[k].constant) continue;
            const type *const no = not_in_row(l, s->fields.items[k].type);
            if (no) {
                SAY(l, s->fields.items[k].at, "PUE0021: a copy of a whole " STR_FMT ", as *Row makes, has its " STR_FMT ", and the match has no " STR_FMT " of a table's row", STR_ARG(of), STR_ARG(s->fields.items[k].name), STR_ARG(said_name(no)));
                NOTE(l, "read what you need by the pointer, Row->" STR_FMT ", or make it a TArray", STR_ARG(k ? s->fields.items[0].name : str_from("Damage")));
                continue;
            }
            const expr row = {.kind = E_NAME, .at = s->at, .name = str_from("row")}, member = {.kind = E_MEMBER, .at = s->fields.items[k].at, .a = (expr *)(uintptr_t)&row, .name = s->fields.items[k].name};
            const value v = asset_member(l, (value){.s = "row", .type = asset_type(d), .simple = true}, &member);
            sb_printf(&all, "%s%s = %s", all.data ? ", " : "", purr_of(&s->fields.items[k]), v.s);
        }
        put(l, s->at, STR_FMT " UnrealRow_" STR_FMT "(" STR_FMT " row) { return " STR_FMT " { %s }; }", STR_ARG(of), STR_ARG(of), STR_ARG(assets_of(d)->name), STR_ARG(of), all.data ? all.data : "");
        put(l, (loc){0}, "");
    }
    if (!finds) return;
    put(l, (loc){0}, "int UnrealRowAt(UDataTable table, string key)");
    put_open(l);
    put(l, (loc){0}, "if (table == default) return -1;");
    put(l, (loc){0}, "mut int low = 0;");
    put(l, (loc){0}, "mut int high = table.PurrKeys.count;");
    put(l, (loc){0}, "while (low < high)");
    put_open(l);
    put(l, (loc){0}, "int half = (low + high) / 2;");
    put(l, (loc){0}, "int way = table.PurrKeys[half].CompareTo(key);");
    put(l, (loc){0}, "if (way == 0) return table.PurrOrder[half];");
    put(l, (loc){0}, "if (way < 0) low = half + 1;");
    put(l, (loc){0}, "else high = half;");
    put_close(l);
    put(l, (loc){0}, "return -1;");
    put_close(l);
    put(l, (loc){0}, "");
}
