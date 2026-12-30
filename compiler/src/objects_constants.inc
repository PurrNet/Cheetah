// A constant, or a field of a data type's rows, that the match has in another place too: a list a component takes from it is
// that list, and what the component adds to it the constant has as well, as in the language the game is written in.
//
// The build's value of one is a plain value, as every constant's is, and it's what an array's length or another constant
// reads. The match has objects of its own of them: they are in the one object there is of PurrConstantObjects
// (OBJECTS_PRELUDE_PATH), a field for each such constant, and one for each such data field with a list of what every row has
// there, by the row's number. A match makes it as it starts, before any other object, so its number is 1, and it's never let
// go of (gen_constant_objects). A game that has no such constant has none of this.

static void check_constant(checker *c, decl *k);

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

static int constants_add(checker *c, const type t, expr *value, const loc at)
{
    decl *const d = c->prog->object_constants;
    sb name = {0};
    sb_printf(&name, "kept%d", d->fields.count);
    field one = {0};
    one.name = (str){name.data, (int)name.len};
    one.at = at;
    one.type = t;
    one.default_value = value;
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

// Once every field has its type: which constants and which fields of data types have objects in them, and what the build has
// of each
static void constants_kept(checker *c)
{
    program *const prog = c->prog;
    decl *const all = prog->object_constants;
    if (!all) return;
    const unit *const was = c->unit;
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
        if (t.kind == TY_ERROR || !holds_objects(t)) continue;
        check_constant(c, k);
        if (k->return_type.kind == TY_ERROR) continue;
        expr *value = lb_expr(E_NAME, k->at);
        value->name = k->name;
        value->bind = k->asset && !k->build_fn ? BIND_ASSET : BIND_CONST;
        value->constant = k;
        k->kept_as = constants_add(c, t, built_value(value, k->return_type), k->at);
    }
    for (int i = 0; i < prog->data_types.count; i++) {
        decl *d = prog->data_types.items[i];
        for (int n = 0; n < d->data_shape->fields.count; n++) {
            field *f = &d->data_shape->fields.items[n];
            if (!holds_objects(f->type)) continue;
            const type t = f->type, plain = valued(c, t, f->at);
            f->type = plain;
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
                expr *const slot = maybe ? lb_expr(E_LITERAL, f->at) : value;
                if (maybe) {
                    slot->name = maybe->name;
                    slot->made_type = maybe;
                    const field_init one = {.name = maybe->fields.items[0].name, .at = f->at, .value = value};
                    vec_push(slot->inits, one);
                }
                vec_push(rows->args, slot);
            }
            f->kept_as = constants_add(c, list_of(prog, maybe ? (type){TY_STRUCT, maybe} : t), rows, f->at);
        }
    }
    c->unit = was;
    if (all->fields.count) return;
    prog->object_constants = NULL;
    int left = 0;
    for (int i = 0; i < prog->decls.count; i++) if (prog->decls.items[i] != all) prog->decls.items[left++] = prog->decls.items[i];
    prog->decls.count = left;
}

// Whether the code being checked has the build's value of a constant the match keeps objects of: what the build itself reads,
// and code that has no match to read. That one would have another object than the match, which is said where the two could
// differ
static bool reads_built(const checker *c, const int kept, const type t, const str name, const loc at)
{
    if (!kept || (c->constants_only && !c->assets_constant) || (c->declaring && c->declaring->data_shape)) return true;
    const decl *m = c->method ? c->method : c->system;
    const char *code = c->in_input ? "an input's code" : m && m->is_worker ? "a worker" : m && m->listens ? "local code that hears an event" : NULL;
    if (!code) return false;
    if (c->prog->objects != OBJECTS_MARKED) return true;
    diag_error(at, "the %s '" STR_FMT "' is an object the match has in another place too, and %s can't read the match's", type_name(t), STR_ARG(name), code);
    diag_note(c->in_input ? "read it in a system, or give the other place one of its own with '.Copy()'"
              : m->is_worker ? "give it to the worker, as one of its arguments" : "send what's needed of it in the event");
    return true;
}

// A constant's value: the match's object, or objects, where it has them
static type kept_constant(const checker *c, expr *e, const decl *k)
{
    if (reads_built(c, k->kept_as, k->return_type, k->name, e->at)) return k->return_type;
    expr *const read = constants_field(c, k->kept_as, e->at);
    read->end = e->end;
    *e = *read;
    return e->type;
}

// `item.drops`, of the row `e->object`
static type kept_row(checker *c, expr *e, const field *f)
{
    if (reads_built(c, f->kept_as, f->type, f->name, e->at)) return f->type;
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

// The value of a constant or of a row, which has another's object in it: each has its own, as the match makes them
static void constants_apart(const expr *e)
{
    if (!e) return;
    for (int i = 0; e->kind == E_LIST && i < e->args.count; i++) constants_apart(e->args.items[i]);
    for (int i = 0; e->kind == E_LITERAL && i < e->inits.count; i++) constants_apart(e->inits.items[i].value);
    if (e->kind == E_CONDITIONAL) constants_apart(e->lhs), constants_apart(e->rhs);
    if (!constant_kept(e) || e->copied) return;
    diag_error(e->at, "this %s is an object the match has in another place too, and one constant can't have another's yet", type_name(e->type));
    diag_note("write its value out here, or give this place one of its own with '.Copy()'");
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
        while (v->bind == BIND_CONST && v->constant && v->constant != k && v->constant->value && !v->constant->build_fn) {
            if (v->constant->kept_as) k->kept_as = v->constant->kept_as;
            v = v->constant->value;
        }
        if (v == k->value && prog->objects == OBJECTS_MARKED) constants_apart(v);
    }
}

static void constants_settle_rows(const checker *c)
{
    const program *const prog = c->prog;
    if (!prog->object_constants || prog->objects != OBJECTS_MARKED) return;
    for (int i = 0; i < prog->data_types.count; i++) {
        const decl *d = prog->data_types.items[i];
        for (int n = 0; n < d->data_shape->fields.count; n++) if (d->data_shape->fields.items[n].kept_as) constants_apart(d->data_shape->fields.items[n].default_value);
        for (int r = 0; r < d->data_rows.count; r++) {
            const expr *row = d->data_rows.items[r]->value;
            for (int n = 0; n < row->inits.count; n++) if (row->inits.items[n].field && row->inits.items[n].field->kept_as) constants_apart(row->inits.items[n].value);
        }
    }
}
