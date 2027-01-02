// A constant, or a field of a data type's rows, that the match has in another place too: a list a component takes from it is
// that list, and what the component adds to it the constant has as well, as in the language the game is written in.
//
// The build's value of one is a plain value, as every constant's is, and it's what an array's length or another constant
// reads. The match has objects of its own of them, but for those the game only reads (constant_reads.h): they are in the one
// object there is of PurrConstantObjects
// (OBJECTS_PRELUDE_PATH), a field for each such constant, and one for each such data field with a list of what every row has
// there, by the row's number. A match makes it as it starts, before any other object, so its number is 1, and it's never let
// go of (gen_constant_objects). A game that has no such constant has none of this.

static void check_constant(checker *c, decl *k);
static decl *value_function(checker *c, decl *owner, const char *prefix, type_ref *result, expr *value);
static expr *prefab_copy_expr(const expr *from, const unit *unit, str scope, int self);

// The one object of them
static expr *constants_object(const checker *c, const loc at)
{
    decl *const d = c->prog->object_constants;
    sb number = {0};
    sb_printf(&number, "((" STR_FMT "){1u})", STR_ARG(d->name));
    expr *e = lb_expr(E_MEMBER, at);
    e->object = lb_expr(E_NAME, at);
    e->object->name = d->name;
    e->object->bind = BIND_TYPE;
    e->object->type_decl = d;
    e->object->prechecked = true;
    e->c_constant = number.data;
    e->type = (type){TY_STRUCT, d};
    e->prechecked = true;
    return e;
}

// ...and its field number `kept` - 1 (decl.kept_as, field.kept_as)
static expr *constants_field(const checker *c, const int kept, const loc at)
{
    decl *const d = c->prog->object_constants;
    field *const f = &d->fields.items[kept - 1];
    expr *e = lb_expr(E_MEMBER, at);
    e->object = constants_object(c, at);
    e->member = f->name;
    e->field = f;
    e->type = f->type;
    e->prechecked = true;
    return e;
}

static int constants_add(checker *c, const type t, expr *value, const char *of, const loc at)
{
    decl *const d = c->prog->object_constants;
    sb name = {0};
    sb_printf(&name, "kept%d", d->fields.count);
    field one = {0};
    one.name = (str){name.data, (int)name.len};
    one.at = at;
    one.type = t;
    one.default_value = value;
    one.kept_name = str_from(of);
    vec_push(d->fields, one);
    return d->fields.count;
}

// The build's value of a constant, or of a row's field, read as that
static expr *built_value(expr *e, const type t)
{
    e->type = t;
    e->taken = e->prechecked = true;
    return e;
}

// What a list of rows has for a `T?` field: a list can't hold a `T?` itself
static expr *row_maybe(decl *maybe, expr *value, const loc at)
{
    expr *e = lb_expr(E_LITERAL, at);
    e->name = maybe->name;
    e->made_type = maybe;
    const field_init one = {.name = maybe->fields.items[0].name, .at = at, .value = value};
    vec_push(e->inits, one);
    return e;
}

// Once every field has its type: which constants and which fields of data types have objects in them, and what the build has
// of each
static void constants_kept(checker *c)
{
    program *const prog = c->prog;
    decl *const all = prog->object_constants;
    if (!all) return;
    const unit *const was = c->unit;
    // (A constant can name a row's)
    for (int i = 0; i < prog->data_types.count; i++) {
        decl *d = prog->data_types.items[i];
        for (int n = 0; n < d->data_shape->fields.count; n++) {
            field *f = &d->data_shape->fields.items[n];
            if (!holds_objects(f->type)) continue;
            const type t = f->type, plain = valued(c, t, f->at);
            f->type = plain;
            sb name = {0};
            sb_printf(&name, STR_FMT "." STR_FMT, STR_ARG(d->qualified), STR_ARG(f->name));
            if (constant_only_read(prog, (str){name.data, (int)name.len})) continue;
            const type inner = is_stored_optional(t) ? t.decl->fields.items[0].type : T_ERR;
            decl *const maybe = inner.decl ? struct_instance(c, prog->object_maybe, &inner, f->at, false, NULL, NULL) : NULL;
            expr *rows = lb_expr(E_LIST, f->at);
            for (int row = -1; row < d->data_rows.count; row++) { // The first is of no row
                expr *of = lb_expr(row < 0 ? E_DEFAULT : E_MEMBER, f->at);
                if (row >= 0) {
                    of->object = lb_name(f->at, d->name);
                    of->object->bind = BIND_TYPE;
                    of->object->type_decl = d;
                    of->object->prechecked = true;
                    of->member = d->data_rows.items[row]->name;
                    of->enum_member = &d->members.items[row + 1];
                    of->type_decl = d;
                }
                expr *value = lb_expr(E_MEMBER, f->at);
                value->object = built_value(of, (type){TY_ENUM, d});
                value->member = f->name;
                value->data_field = f;
                built_value(value, read_type(plain));
                vec_push(rows->args, maybe ? row_maybe(maybe, value, f->at) : value);
            }
            f->kept_as = constants_add(c, list_of(prog, maybe ? (type){TY_STRUCT, maybe} : t), rows, name.data, f->at);
        }
    }
    for (int i = 0; i < prog->decls.count; i++) {
        decl *k = prog->decls.items[i];
        if (k->kind != DECL_CONST || k->is_tweak) continue;
        const type_ref *const r = type_ref_or_text(k->return_type_ref, k->return_type_name);
        const loc at = k->return_type_qual_at.line ? k->return_type_qual_at : k->return_type_at;
        if (r->args.count && !str_eq_c(r->name, "List")) continue; // (No constant can be one: constant_type says so)
        c->unit = k->unit;
        c->keeps_constant = true;
        const type t = resolve_type(c, r, PLACE_CONST, at);
        c->keeps_constant = false;
        if (t.kind == TY_ERROR || !holds_objects(t) || constant_only_read(prog, k->qualified)) continue;
        check_constant(c, k);
        if (k->return_type.kind == TY_ERROR) continue;
        expr *value = lb_expr(E_NAME, k->at);
        value->name = k->name;
        value->bind = k->asset && !k->build_fn ? BIND_ASSET : BIND_CONST;
        value->constant = k;
        k->kept_as = constants_add(c, t, built_value(value, k->return_type), str_to_cstr(k->qualified), k->at);
        if (k->build_fn) k->match_fn = value_function(c, k, "PurrMade", (type_ref *)r, prefab_copy_expr(k->build_fn->body->stmts.items[0]->value, k->unit, (str){0}, 0));
    }
    c->unit = was;
    if (all->fields.count) return;
    prog->object_constants = NULL;
    int left = 0;
    for (int i = 0; i < prog->decls.count; i++) if (prog->decls.items[i] != all) prog->decls.items[left++] = prog->decls.items[i];
    prog->decls.count = left;
    prog->by_name = prog->by_c_name = prog->in_folders = (decl_index){0}; // (Each goes by how many declarations there are)
}

// Whether the code being checked has the build's value of a constant the match keeps objects of: what the build itself reads,
// and code that has no match to read. That one would have another object than the match, which is said once it's known that the
// game does more than read it (constant_reads.h)
static bool reads_built(const checker *c, const int kept, const str name, const loc at)
{
    if (kept && c->fills_constants) return false;
    if (!kept || (c->constants_only && !c->assets_constant) || (c->declaring && c->declaring->data_shape)) return true;
    if (c->in_case && !c->prog->constants_read) return c->prog->constants_asked = true; // (A case that an object is in is none)
    const decl *m = c->method ? c->method : c->system;
    const char *code = c->in_input ? "an input's code" : m && m->is_worker ? "a worker" : m && m->listens ? "local code that hears an event" : NULL;
    if (!code) return false;
    if (!c->prog->objects_said) return true;
    if (!c->prog->constants_read) return c->prog->constants_asked = true;
    diag_error_rule(at, "%s can't read the constant '" STR_FMT "', because the match can change it", code, STR_ARG(name));
    diag_note(c->in_input ? "read it in a system"
              : m->is_worker ? "hand it to the worker" : "send what you need of it in the event");
    return true;
}

static void constant_note_read(const checker *c, const int kept)
{
    const constant_read read = {reading_code(c), kept};
    if (read.by) vec_push(c->prog->constant_reads, read);
}

// A constant's value: the match's object, or objects, where it has them
static type kept_constant(const checker *c, expr *e, const decl *k)
{
    if ((k->kept_as || c->in_value) && !c->prog->constants_read) constant_mentioned(c->prog, k->qualified, e->at); // (Another's value can name it before it's looked at)
    if (reads_built(c, k->kept_as, k->name, e->at)) return k->return_type;
    constant_note_read(c, k->kept_as);
    expr *const read = constants_field(c, k->kept_as, e->at);
    read->constant = (decl *)k;
    read->end = e->end;
    *e = *read;
    return e->type;
}

// `item.drops`, of the row `e->object`
static type kept_row(checker *c, expr *e, const field *f)
{
    if (f->kept_as && !c->prog->constants_read) constant_mentioned(c->prog, c->prog->object_constants->fields.items[f->kept_as - 1].kept_name, e->at);
    if (reads_built(c, f->kept_as, f->name, e->at)) return f->type;
    constant_note_read(c, f->kept_as);
    expr *const number = lb_expr(E_CALL, e->at);
    number->name = str_from("int");
    expr *const row = NEW(expr);
    *row = *e->object;
    moved_expr(c, e->object, row);
    row->prechecked = true;
    vec_push(number->args, row);
    expr *const at = lb_expr(E_INDEX, e->at);
    at->object = constants_field(c, f->kept_as, e->at);
    at->lhs = number;
    at->end = e->end;
    if (!is_stored_optional(f->type)) {
        *e = *at;
        return check_expr_any(c, e);
    }
    expr *const value = lb_expr(E_MEMBER, e->at);
    value->object = at;
    value->member = c->prog->object_maybe->fields.items[0].name;
    value->end = e->end;
    *e = *value;
    return check_expr_any(c, e);
}

static int constant_kept(const expr *e)
{
    if (e->kind == E_MEMBER && e->data_field) return e->data_field->kept_as;
    return (e->bind == BIND_CONST || e->bind == BIND_ASSET) && e->constant ? e->constant->kept_as : 0;
}

// A constant or a row can have another's object in it: `const List<Item> STOCK = [SWORD, SWORD];`. The match makes each from the
// build's plain value first, but for those: they're filled in after, each once what it names is there, by its value as it's
// written, where a constant's name is the match's object (constants_rest)
static bool names_any(const expr *e, const void *with)
{
    (void)with;
    return e->kind == E_NAME || e->kind == E_MEMBER;
}

static void constant_note(program *prog, const expr *value, const unit *of)
{
    if (!value || !objects_unit(prog, of) || !find_in_expr(value, names_any, NULL)) return;
    const constant_written one = {value, prefab_copy_expr(value, of, (str){0}, 0)};
    vec_push(prog->constants_written, one);
}

// Before any of them is checked
static void constants_note(program *prog)
{
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        if (d->kind == DECL_CONST && !d->is_tweak) constant_note(prog, d->value, d->unit);
        for (int n = 0; d->data_shape && n < d->data_shape->fields.count; n++) constant_note(prog, d->data_shape->fields.items[n].default_value, d->unit);
    }
    for (int i = 0; i < prog->data_rows.count; i++) {
        const data_row *r = prog->data_rows.items[i];
        for (int n = 0; r->value && n < r->value->inits.count; n++) constant_note(prog, r->value->inits.items[n].value, r->unit);
    }
}

// Whether the value `e` of a constant or of a row has another's object in it, or one from inside another's: `STOCK[0]`. A copy
// has those that are in what it's of
static bool constant_shares(const checker *c, const expr *e)
{
    if (!e) return false;
    while (e->kind == E_CALL && e->method && e->method->generic_of == c->prog->object_remake && e->args.count == 1) e = e->args.items[0];
    for (const expr *of = e; of; of = of->kind == E_MEMBER || of->kind == E_INDEX ? of->object : NULL) {
        if (!constant_kept(of)) continue;
        const type t = kept_type(c, whole(c, e->type, e->at), e->at);
        if (!e->copied || !is_kept(t)) return holds_objects(t);
        for (int i = 0; i < t.decl->fields.count; i++) if (holds_objects(t.decl->fields.items[i].type)) return true;
        return false;
    }
    if (e->copied) return false;
    for (int i = 0; e->kind == E_LIST && i < e->args.count; i++) if (constant_shares(c, e->args.items[i])) return true;
    for (int i = 0; e->kind == E_LITERAL && i < e->inits.count; i++) if (constant_shares(c, e->inits.items[i].value)) return true;
    return e->kind == E_CONDITIONAL && (constant_shares(c, e->lhs) || constant_shares(c, e->rhs));
}

typedef struct constant_cell {
    int kept;            // Which field of the constants' object (decl.kept_as)...
    int row;             // ...and which row's of it, or 0
    const field *of;     // That row's field
    const expr *checked;
    expr *written;
    loc at;
    bool done;
} constant_cell;

typedef VEC(constant_cell) constant_cells;

static void constant_cell_add(const checker *c, constant_cells *cells, constant_cell cell)
{
    if (!constant_shares(c, cell.checked)) return;
    for (int i = 0; i < c->prog->constants_written.count && !cell.written; i++) {
        const constant_written *w = &c->prog->constants_written.items[i];
        if (w->checked == cell.checked) cell.written = cell.row ? prefab_copy_expr(w->written, w->written->authored_unit, (str){0}, 0) : w->written;
    }
    if (cell.written) vec_push(*cells, cell); // (One of Purr's own files copies)
}

static void constant_filled(checker *c, constant_cells *cells, int n);

// Those that `e` names come first
static void constant_needs(checker *c, constant_cells *cells, const expr *e)
{
    if (!e) return;
    const int kept = constant_kept(e);
    int row = 0;
    if (kept && e->kind == E_MEMBER && e->object->enum_member) row = (int)(e->object->enum_member - e->object->type.decl->members.items);
    for (int i = 0; kept && i < cells->count; i++) if (cells->items[i].kept == kept && (cells->items[i].row == row || (e->kind == E_MEMBER && !row))) constant_filled(c, cells, i);
    if (kept) return;
    for (int i = 0; i < e->args.count; i++) constant_needs(c, cells, e->args.items[i]);
    for (int i = 0; i < e->inits.count; i++) constant_needs(c, cells, e->inits.items[i].value);
    constant_needs(c, cells, e->object);
    constant_needs(c, cells, e->lhs);
    constant_needs(c, cells, e->rhs);
    constant_needs(c, cells, e->cond);
}

// `<the constants' object>.kept3 = [SWORD, SWORD];`, or a row's: `<...>.kept4[2] = STEPS;`
static void constant_filled(checker *c, constant_cells *cells, const int n)
{
    if (cells->items[n].done) return;
    cells->items[n].done = true;
    constant_needs(c, cells, cells->items[n].checked);
    const constant_cell cell = cells->items[n];
    expr *place = constants_field(c, cell.kept, cell.at), *value = cell.written;
    if (cell.row) {
        const type each = list_element(place->type);
        expr *const at = lb_expr(E_INDEX, cell.at);
        at->object = place;
        at->lhs = lb_int(cell.at, cell.row);
        place = at;
        if (is_stored_optional(cell.of->type)) value = row_maybe(each.decl, value, cell.at);
    }
    stmt *const fill = lb_set(cell.at, place, value);
    const unit *const was = c->unit;
    c->unit = cell.written->authored_unit;
    c->fills_constants = true;
    check_stmt(c, fill);
    c->fills_constants = false;
    c->unit = was;
    vec_push(c->prog->constants_rest, ((constant_fill){fill, cell.kept, !cell.row}));
}

// Once their values are checked. `const List<int> SAME = STEPS;` is the same list, whole
static void constants_settle(const checker *c)
{
    const program *const prog = c->prog;
    if (!prog->object_constants) return;
    for (int i = 0; i < prog->decls.count; i++) {
        decl *k = prog->decls.items[i];
        if (k->kind != DECL_CONST || !k->kept_as || !k->value || k->build_fn) continue;
        const expr *v = k->value;
        while (v->bind == BIND_CONST && !v->copied && v->constant && v->constant != k && v->constant->value && !v->constant->build_fn) {
            if (v->constant->kept_as) k->kept_as = v->constant->kept_as;
            v = v->constant->value;
        }
    }
}

// ...and the rows' too: what of them the match fills in, in turn
static void constants_rest(checker *c)
{
    const program *const prog = c->prog;
    if (!prog->object_constants || diag_error_count()) return;
    constant_cells cells = {0};
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *k = prog->decls.items[i];
        if (k->kind != DECL_CONST || !k->kept_as || !k->value || k->build_fn || (constant_kept(k->value) && !k->value->copied)) continue; // (The last is another's name)
        constant_cell_add(c, &cells, (constant_cell){.kept = k->kept_as, .checked = k->value, .at = k->at});
    }
    for (int i = 0; i < prog->data_types.count; i++) {
        const decl *d = prog->data_types.items[i];
        for (int n = 0; n < d->data_shape->fields.count; n++) {
            const field *f = &d->data_shape->fields.items[n];
            for (int r = 0; f->kept_as && r < d->data_rows.count; r++) {
                const expr *value = f->default_value, *row = d->data_rows.items[r]->value;
                for (int k = 0; k < row->inits.count; k++) if (row->inits.items[k].field == f) value = row->inits.items[k].value;
                constant_cell_add(c, &cells, (constant_cell){.kept = f->kept_as, .row = r + 1, .of = f, .checked = value, .at = d->data_rows.items[r]->at});
            }
        }
    }
    for (int i = 0; i < cells.count; i++) constant_filled(c, &cells, i);
}

// A constant that build code makes (build_check.inc) can have another's object in it, `const List<Item> STOCK = Doubled(SWORD);`,
// or one of its own twice. The build's value of it says neither, so the match runs that code itself as it starts, once what it
// reads is there. One that has no such object, `const List<int> PRIMES = Sieve(100);`, is the build's value, as any constant is
static void constant_made(checker *c, decl *k)
{
    if (!k->match_fn || k->match_fill) return;
    decl *const fn = k->match_fn;
    k->match_fill = lb_set(k->at, constants_field(c, k->kept_as, k->at), NULL); // (Not again, for one that reads itself: build_code.c says so)
    VEC(const decl *) seen = {0};
    vec_push(seen, fn);
    const type t = c->prog->object_constants->fields.items[k->kept_as - 1].type;
    bool objects = false;
    for (int i = 0; i < t.decl->fields.count; i++) objects |= holds_objects(t.decl->fields.items[i].type);
    const decl *built = NULL;
    for (int at = 0; at < seen.count; at++) {
        for (int i = 0; i < c->prog->constant_reads.count; i++) {
            const constant_read *r = &c->prog->constant_reads.items[i];
            if (r->by != seen.items[at]) continue;
            objects = true;
            for (int n = 0; n < c->prog->build_roots.count; n++) if (c->prog->build_roots.items[n]->kept_as == r->kept) constant_made(c, c->prog->build_roots.items[n]);
        }
        for (int i = 0; i < c->calls.count; i++) {
            const call_site *site = &c->calls.items[i];
            if (site->from != seen.items[at]) continue;
            if (site->to->is_build) built = site->to;
            bool known = false;
            for (int n = 0; n < seen.count && !known; n++) known = seen.items[n] == site->to;
            if (!known) vec_push(seen, site->to);
        }
    }
    expr *value = NEW(expr);
    if (!objects) *value = *c->prog->object_constants->fields.items[k->kept_as - 1].default_value;
    else {
        if (built) {
            diag_error_rule(k->at, "'" STR_FMT "' runs only as the game builds, but what it makes belongs to the match", STR_ARG(built->name));
            diag_note("remove 'build'");
        }
        value = lb_expr(E_CALL, k->at);
        value->name = fn->name;
        value->call = CALL_FUNCTION;
        value->method = fn;
        value->names_taken = value->prechecked = true;
        value->type = fn->return_type;
        fn->is_build = false;
        vec_push(c->prog->constants_made, k);
    }
    k->match_fill->value = value;
    check_stmt(c, k->match_fill);
}

static void constants_made(checker *c)
{
    if (diag_error_count()) return;
    for (int i = 0; i < c->prog->build_roots.count; i++) constant_made(c, c->prog->build_roots.items[i]);
}
