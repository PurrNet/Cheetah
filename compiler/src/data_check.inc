// Data: `data ItemData { int maxStack = 99; ... }` declares a type of constant rows, and
// `data ItemData Sword { maxStack = 1 }` one row of it. The checker's part, included in check.c.
// - A data type is an enum (decl.data_shape is its fields, a struct in no list of the program's): member 0 is no
//   row, `default`, unnamed, as its name has a space; each row is a member after it, in the order the rows are
//   read. So a value of one is a number, and is hashed, packed, compared, switched on and sent as an enum is.
// - A row's values and a field's default are constants, checked as a default is (check_default).
// - `item.maxStack` reads the row's field (expr.data_field): no place of the match's, so no system's dependency,
//   and nothing writes it. No row reads each field's default (data_codegen.inc).

static bool is_data_value(const type t)
{
    return t.kind == TY_ENUM && t.decl && t.decl->data_shape;
}

// The data types and their rows, before any enum is numbered: each row is its type's member.
static void data_collect(checker *c)
{
    program *prog = c->prog;
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        if (d->kind != DECL_ENUM || !d->data_shape) continue;
        decl *shape = d->data_shape;
        shape->unit = d->unit;
        shape->qualified = d->qualified;
        vec_push(prog->data_types, d);
        if (d->is_dev) { // (`local` is refused with other declarations', collect_decls)
            diag_error_purr(d->dev_at, "a data type can't be 'dev', because its rows are in every build");
            d->is_dev = false;
        }
        if (d->is_flags) {
            diag_error_purr(d->flags_at, "'flags' only goes before an enum");
            d->is_flags = false;
        }
        if (shape->type_params.count || shape->kind == DECL_GENERIC_STRUCT) {
            diag_error_purr(shape->type_param_at.count ? shape->type_param_at.items[0] : d->at, "a data type can't be "
                       "generic");
            diag_note("give it fields of the types it holds, like 'List<Ingredient> ingredients;'");
        }
        const decl *method = shape->methods.count ? shape->methods.items[0]
                             : shape->generic_methods.count ? shape->generic_methods.items[0] : NULL;
        if (method) {
            diag_error_purr(method->at, "a data type can't have methods, only fields");
            diag_note("write a function that takes the row, like 'int " STR_FMT "(" STR_FMT " row) { ... }'",
                      STR_ARG(method->name), STR_ARG(d->name));
        }
        if (shape->tweaks.count) {
            diag_error_purr(shape->tweaks.items[0]->at, "a data type can't hold a tweak. Put it at the top of a file");
        }
    }
    for (int i = 0; i < prog->data_rows.count; i++) {
        data_row *r = prog->data_rows.items[i];
        decl *other;
        decl *d = lookup(prog, r->unit, r->type_name, NAME_TYPE, &other);
        if (!d || d->kind != DECL_ENUM || !d->data_shape) {
            if (d) {
                diag_error_purr(r->type_at, "'" STR_FMT "' isn't a data type, so it has no rows", STR_ARG(r->type_name));
                diag_note("declare the type first: 'data " STR_FMT " { ... }'", STR_ARG(r->type_name));
            } else {
                diag_error_purr(r->type_at, "no data type is named '" STR_FMT "'", STR_ARG(r->type_name));
                suggestion s = suggest_start(r->type_name);
                for (int k = 0; k < prog->data_types.count; k++) suggest_consider(&s, prog->data_types.items[k]->name);
                suggest_note(&s);
            }
            continue;
        }
        if (other) {
            diag_error_purr(r->type_at, "'" STR_FMT "' is both '" STR_FMT "' and '" STR_FMT "'", STR_ARG(r->type_name),
                       STR_ARG(d->qualified), STR_ARG(other->qualified));
            diag_note("write the full name");
            continue;
        }
        const data_row *first = NULL;
        for (int k = 0; k < d->data_rows.count && !first; k++) {
            if (str_eq(d->data_rows.items[k]->name, r->name)) first = d->data_rows.items[k];
        }
        if (first) {
            diag_error_rule(r->at, "'" STR_FMT "' already has a row '" STR_FMT "'", STR_ARG(d->name), STR_ARG(r->name));
            diag_note_at(first->at, "the first one is here");
            continue;
        }
        r->of = d;
        vec_push(d->data_rows, r);
        vec_push(d->members, ((enum_member){r->name, r->at, NULL, 0}));
    }
}

// Why a data type's field can't be of `t`, or NULL when a row can hold it: plain values, enums, text, other data
// types, prefabs, a T? of those, and structs, arrays and lists of those, the build's bytes alone, whatever machine
// reads them.
static const char *data_field_refusal(const type t, const char **note)
{
    *note = NULL;
    if (t.kind == TY_ERROR) return NULL;
    if (t.kind == TY_ENTITY || t.kind == TY_LOCAL_ENTITY) {
        *note = "use a Prefab instead";
        return "an entity";
    }
    if (holds_map_or_grid(t)) {
        *note = "use a list of structs, like 'List<Drop> drops;' with 'struct Drop { Item item; int weight; }'";
        return "a map, a set or a grid";
    }
    if (holds_callable(t) || holds_render_resource(t) || holds_local_handle(t, 0) || t.kind == TY_RESIDENT
        || t.kind == TY_MESH || t.kind == TY_RECORD || (t.kind == TY_STRUCT && t.decl->task_handle)) {
        *note = "keep it in local state";
        return type_name(t);
    }
    if (t.kind == TY_LIST && holds_list(t.decl->fields.items[0].type)) {
        *note = "make each inner list a row of its own data type, and list those";
        return "a list of lists";
    }
    if (t.kind == TY_ARRAY || t.kind == TY_LIST) {
        const char *inner_note;
        const char *inner = data_field_refusal(t.decl->fields.items[0].type, &inner_note);
        if (inner) *note = inner_note;
        return inner;
    }
    for (int i = 0; t.kind == TY_STRUCT && i < t.decl->fields.count; i++) {
        const char *inner = data_field_refusal(t.decl->fields.items[i].type, note);
        if (inner) return inner;
    }
    return NULL;
}

// A data type's fields, as a struct's are resolved, and what each can hold: after the program's.
static void data_resolve_shapes(checker *c)
{
    for (int i = 0; i < c->prog->data_types.count; i++) {
        decl *d = c->prog->data_types.items[i];
        const decl *shape = d->data_shape;
        c->unit = d->unit;
        c->declaring = d;
        resolve_field_types(c, shape);
        c->declaring = NULL;
        for (int k = 0; k < shape->fields.count; k++) {
            const field *f = &shape->fields.items[k];
            check_reserved(f->name, f->at);
            for (int j = 0; j < k; j++) {
                if (str_eq(shape->fields.items[j].name, f->name)) {
                    diag_error_purr(f->at, "field '" STR_FMT "' is declared twice", STR_ARG(f->name));
                }
            }
            const char *note;
            const char *refused = data_field_refusal(f->type, &note);
            if (!refused) continue;
            diag_error_rule(f->type_qual_at.line ? f->type_qual_at : f->at, "'" STR_FMT "' can't hold %s, because a data "
                       "row is fixed at build time", STR_ARG(f->name), refused);
            if (note) diag_note("%s", note);
        }
    }
}

// A row's lists are written out: `[default; n]` has a length and no elements for the build to keep
static bool data_sized(const expr *value)
{
    if (value->kind != E_LIST || !value->sized) return false;
    diag_error_purr(value->at, "a data row's list must be written out, and '[default; n]' is only its length");
    diag_note("write its values: '[1, 2, 3]'");
    return true;
}

// The fields' defaults and the rows' values: constants of the fields' types, each field given once.
static void data_check_rows(checker *c)
{
    for (int i = 0; i < c->prog->data_types.count; i++) {
        decl *d = c->prog->data_types.items[i];
        const decl *shape = d->data_shape;
        c->unit = d->unit;
        c->declaring = d;
        for (int k = 0; k < shape->fields.count; k++) {
            if (shape->fields.items[k].default_value && !data_sized(shape->fields.items[k].default_value)) check_default(c, &shape->fields.items[k]);
        }
        for (int k = 0; k < d->data_rows.count; k++) {
            data_row *r = d->data_rows.items[k];
            c->unit = r->unit;
            for (int n = 0; n < r->value->inits.count; n++) {
                field_init *init = &r->value->inits.items[n];
                field *f = NULL;
                for (int j = 0; j < shape->fields.count && !f; j++) {
                    if (str_eq(shape->fields.items[j].name, init->name)) f = &shape->fields.items[j];
                }
                if (!f) {
                    diag_error_purr(init->at, "'" STR_FMT "' has no field '" STR_FMT "'", STR_ARG(d->name), STR_ARG(init->name));
                    suggestion s = suggest_start(init->name);
                    for (int j = 0; j < shape->fields.count; j++) suggest_consider(&s, shape->fields.items[j].name);
                    suggest_note(&s);
                    continue;
                }
                bool twice = false;
                for (int j = 0; j < n && !twice; j++) twice = str_eq(r->value->inits.items[j].name, init->name);
                if (twice) {
                    diag_error_rule(init->at, "'" STR_FMT "' is given twice in row '" STR_FMT "'", STR_ARG(init->name), STR_ARG(r->name));
                    continue;
                }
                init->field = f;
                c->assets_constant = true;
                const bool constant = (init->value->kind == E_NULL && is_stored_optional(f->type)) // null: no value
                                      || is_constant(c, init->value);
                c->assets_constant = false;
                if (!constant) {
                    diag_error_rule(init->value->at, "'" STR_FMT "' needs a constant value, because a data row is fixed at "
                               "build time", STR_ARG(init->name));
                    diag_note_purr("use literals, constants, prefab names, other rows like '" STR_FMT "." STR_FMT "', and "
                              "lists and structs of those", STR_ARG(d->name), STR_ARG(r->name));
                    continue;
                }
                field value = *f; // The row's value, checked as the field's default is
                value.default_value = init->value;
                if (data_sized(init->value)) continue;
                check_default(c, &value);
            }
        }
        c->unit = d->unit;
        c->declaring = NULL;
    }
}

// A row's value can be another's (`price = Item.Shield.weight`), read as code reads it, so one that comes back to itself
// would be read for ever. Each field of each row is gone through once, into those its value reads.
typedef struct data_cycles {
    program *prog;
    uint8_t **state; // Of each data type, by row and field: 1 while its value is gone through, 2 after
} data_cycles;

static void data_cycle_values(data_cycles *c, const expr *e);
static void data_cycle_field(data_cycles *c, const decl *d, int row, const field *f, const expr *from);

static const expr *data_row_value(const decl *d, const int row, const field *f)
{
    const data_row *r = d->data_rows.items[row];
    for (int i = 0; i < r->value->inits.count; i++) {
        if (r->value->inits.items[i].field == f) return r->value->inits.items[i].value;
    }
    return f->default_value;
}

// Which row `e`, a value of a data type, is: a row's name, a constant's, or a field's of a row that is one. -1 for none
static int data_row_of(data_cycles *c, const expr *e)
{
    if (!e || !is_data_value(e->type)) return -1;
    if (e->bind == BIND_CONST && e->constant) return data_row_of(c, e->constant->value);
    if (e->kind != E_MEMBER) return -1;
    const decl *d = e->type.decl;
    if (!e->data_field) return e->enum_member && e->type_decl == d ? (int)(e->enum_member - d->members.items) - 1 : -1;
    const int row = data_row_of(c, e->object);
    if (row < 0) return -1;
    data_cycle_field(c, e->object->type.decl, row, e->data_field, e);
    // (One that's still being gone through is the cycle that was said)
    int type = 0;
    while (c->prog->data_types.items[type] != e->object->type.decl) type++;
    const decl *of = e->object->type.decl;
    const int at = row * of->data_shape->fields.count + (int)(e->data_field - of->data_shape->fields.items);
    return c->state[type][at] == 2u ? data_row_of(c, data_row_value(of, row, e->data_field)) : -1;
}

static void data_cycle_field(data_cycles *c, const decl *d, const int row, const field *f, const expr *from)
{
    int type = 0;
    while (type < c->prog->data_types.count && c->prog->data_types.items[type] != d) type++;
    if (type == c->prog->data_types.count) return;
    uint8_t *state = &c->state[type][row * d->data_shape->fields.count + (int)(f - d->data_shape->fields.items)];
    if (*state == 2u) return;
    if (*state == 1u) {
        diag_error_rule(from->at, "'" STR_FMT "." STR_FMT "." STR_FMT "' depends on its own value", STR_ARG(d->name),
                   STR_ARG(d->data_rows.items[row]->name), STR_ARG(f->name));
        diag_note("remove the reference back to it");
        return;
    }
    *state = 1u;
    data_cycle_values(c, data_row_value(d, row, f));
    *state = 2u;
}

static void data_cycle_values(data_cycles *c, const expr *e)
{
    if (!e) return;
    if (e->bind == BIND_CONST && e->constant) {
        data_cycle_values(c, e->constant->value);
        return;
    }
    if (e->kind == E_MEMBER && e->data_field) {
        const int row = data_row_of(c, e->object);
        if (row >= 0) data_cycle_field(c, e->object->type.decl, row, e->data_field, e);
        return;
    }
    // A written list's count is read with none of its values (gen_data_list_readers)
    const expr *list = e->kind == E_MEMBER ? e->object : NULL;
    if (list && list->kind == E_MEMBER && list->data_field && list->type.kind == TY_LIST) {
        const int row = data_row_of(c, list->object);
        const expr *value = row >= 0 ? data_row_value(list->object->type.decl, row, list->data_field) : NULL;
        if (!value || value->kind == E_LIST) return;
    }
    data_cycle_values(c, e->object);
    data_cycle_values(c, e->lhs);
    data_cycle_values(c, e->rhs);
    data_cycle_values(c, e->cond);
    for (int i = 0; i < e->args.count; i++) data_cycle_values(c, e->args.items[i]);
    for (int i = 0; i < e->inits.count; i++) data_cycle_values(c, e->inits.items[i].value);
}

static void data_check_cycles(checker *c)
{
    program *prog = c->prog;
    if (!prog->data_types.count || diag_error_count()) return; // (A value with an error can be bound to nothing)
    data_cycles cycles = {prog, arena_alloc((size_t)prog->data_types.count * sizeof *cycles.state)};
    for (int i = 0; i < prog->data_types.count; i++) {
        const decl *d = prog->data_types.items[i];
        const size_t size = (size_t)d->data_rows.count * (size_t)d->data_shape->fields.count;
        cycles.state[i] = arena_alloc(size ? size : 1u);
        memset(cycles.state[i], 0, size);
    }
    for (int i = 0; i < prog->data_types.count; i++) {
        const decl *d = prog->data_types.items[i];
        for (int row = 0; row < d->data_rows.count; row++) {
            for (int k = 0; k < d->data_shape->fields.count; k++) data_cycle_field(&cycles, d, row, &d->data_shape->fields.items[k], NULL);
        }
    }
}

// item.maxStack: the field of the row `item` names (expr.data_field), constant.
static type check_data_read(checker *c, expr *e, const type obj)
{
    (void)c;
    const decl *shape = obj.decl->data_shape;
    for (int i = 0; i < shape->fields.count; i++) {
        const field *f = &shape->fields.items[i];
        if (!str_eq(f->name, e->member)) continue;
        e->data_field = f;
        return f->type;
    }
    diag_error_purr(e->at, "%s has no field '" STR_FMT "'", type_name(obj), STR_ARG(e->member));
    bool row = false;
    for (int i = 0; i < obj.decl->data_rows.count && !row; i++) row = str_eq(obj.decl->data_rows.items[i]->name, e->member);
    if (row) {
        diag_note("'" STR_FMT "' is a row, so read it from the type: '" STR_FMT "." STR_FMT "'", STR_ARG(e->member),
                  STR_ARG(obj.decl->name), STR_ARG(e->member));
        return T_ERR;
    }
    suggestion s = suggest_start(e->member);
    for (int i = 0; i < shape->fields.count; i++) suggest_consider(&s, shape->fields.items[i].name);
    suggest_note(&s);
    return T_ERR;
}

// A row's field written, or changed through a 'mut' parameter or method: refused, as the rows are the build's.
// True when it was.
static bool data_write_refused(const expr *target)
{
    for (const expr *part = target; part->kind == E_MEMBER || part->kind == E_INDEX; part = part->object) {
        if (part->kind != E_MEMBER || !part->data_field) continue;
        diag_error_rule(target->at, "'" STR_FMT "' is a field of a data row, so it can't change", STR_ARG(part->member));
        diag_note_purr("copy it into a 'mut var', or keep what changes in a component or a singleton");
        return true;
    }
    return false;
}

// ItemData(2): refused, as a row's number is where the build put it, which says nothing of the row.
static type data_conversion_refused(checker *c, expr *e, const decl *d)
{
    for (int i = 0; i < e->args.count; i++) check_expr(c, e->args.items[i]);
    diag_error_purr(e->at, "a number can't be converted to '" STR_FMT "'", STR_ARG(d->name));
    diag_note("name a row, like '" STR_FMT "." STR_FMT "', or use 'default' for none", STR_ARG(d->name),
              STR_ARG(d->data_rows.count ? d->data_rows.items[0]->name : str_from("Row")));
    return T_ERR;
}
