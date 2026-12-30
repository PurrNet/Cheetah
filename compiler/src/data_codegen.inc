// Data (data_check.inc): a data type's rows in generated C, included in codegen.c.
// - A value of the type is its enum's number: member 0 no row, <type>_purr_none in C as its name has a space.
// - Each field is read through a function of the row, purr_data_<type>_<field>(row), a switch over the rows that
//   returns the row's value, the field's default where the row gives none, and the type's default for no row.
//   C's compiler makes a table of a switch of numbers. A list's field read whole is made in the scratch area, as a
//   list literal is; its elements and its count are read, and gone through, with no list (gen_data_list_readers). A
//   field the game never reads has its function all the same, a PURR_HELPER, which C's compiler drops without a word
//   (a `name` read nowhere).

// purr_data_<type>_<field>: the C function that reads field `f` of data type `d`'s rows.
static const char *data_reader(const decl *d, const field *f)
{
    sb b = {0};
    sb_printf(&b, "purr_data_%s_%s", decl_cname(d), field_cname(f));
    return b.data;
}

// The value a field of a row is: `value`, its default without one, its type's default without that.
static void gen_data_value(gen *g, sb *o, const field *f, expr *value)
{
    if (!value) value = f->default_value;
    if (value) gen_value_of(g, o, value, f->type);
    else gen_default(g, o, f->type);
}

// Static-const initializer helpers for plain data-row list fields: C17 requires
// static storage duration initializers to be compile-time constants without
// compound-literal casts or function calls (like purr_identity_q() or
// purr_f3_splat()). Everything we can emit as a pure brace/scalar constant goes
// into a single `static const` table in .rodata shared by whole-list and
// element readers, avoiding per-read stack reconstruction.
static bool data_static_const_ok(const expr *e, type want);
static void gen_data_static_const(gen *g, sb *o, const expr *e, type want);

static const char *data_static_c_constant(const char *c)
{
    if (strcmp(c, "purr_identity_q()") == 0) return "{{0.0f, 0.0f, 0.0f, 1.0f}}";
    if (strcmp(c, "purr_identity_f2x2()") == 0) return "{{1.0f, 0.0f}, {0.0f, 1.0f}}";
    if (strcmp(c, "purr_identity_f3x3()") == 0) return "{{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}";
    if (strcmp(c, "purr_identity_f4x4()") == 0)
        return "{{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}}";
    if (strcmp(c, "purr_identity_d2x2()") == 0) return "{{1.0, 0.0}, {0.0, 1.0}}";
    if (strcmp(c, "purr_identity_d3x3()") == 0) return "{{1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0}}";
    if (strcmp(c, "purr_identity_d4x4()") == 0)
        return "{{1.0, 0.0, 0.0, 0.0}, {0.0, 1.0, 0.0, 0.0}, {0.0, 0.0, 1.0, 0.0}, {0.0, 0.0, 0.0, 1.0}}";
    if (strcmp(c, "PURR_PI_F") == 0 || strcmp(c, "PURR_TAU_F") == 0 || strcmp(c, "PURR_E_F") == 0) return c;
    if (strncmp(c, "0x1.", 4) == 0) return c;
    if (strcmp(c, "PURR_COLOR_WHITE") == 0) return "{1.0f, 1.0f, 1.0f, 1.0f}";
    if (strcmp(c, "PURR_COLOR_BLACK") == 0) return "{0.0f, 0.0f, 0.0f, 1.0f}";
    if (strcmp(c, "PURR_COLOR_RED") == 0) return "{1.0f, 0.0f, 0.0f, 1.0f}";
    if (strcmp(c, "PURR_COLOR_GREEN") == 0) return "{0.0f, 1.0f, 0.0f, 1.0f}";
    if (strcmp(c, "PURR_COLOR_BLUE") == 0) return "{0.0f, 0.0f, 1.0f, 1.0f}";
    if (strcmp(c, "PURR_COLOR_YELLOW") == 0) return "{1.0f, 0.92156863f, 0.015686275f, 1.0f}";
    if (strcmp(c, "PURR_COLOR_CYAN") == 0) return "{0.0f, 1.0f, 1.0f, 1.0f}";
    if (strcmp(c, "PURR_COLOR_MAGENTA") == 0) return "{1.0f, 0.0f, 1.0f, 1.0f}";
    if (strcmp(c, "PURR_COLOR_GRAY") == 0) return "{0.5f, 0.5f, 0.5f, 1.0f}";
    if (strcmp(c, "PURR_COLOR_CLEAR") == 0) return "{0.0f, 0.0f, 0.0f, 0.0f}";
    if (strcmp(c, "PURR_COLOR_NONE") == 0) return "{0.0f, 0.0f, 0.0f, -1.0f}";
    return NULL;
}

// Text or a list, map or set with nothing in it: zeros, as a field no value is given is
static bool data_empty(const expr *e)
{
    if (e->hoisted || e->bind == BIND_CONST) return false;
    return (e->kind == E_STRING && !e->text.len)
        || (e->kind == E_LIST && !e->args.count && (e->type.kind == TY_LIST || e->type.kind == TY_MAP || e->type.kind == TY_SET));
}

static bool data_static_struct_ok(const decl *d, const field_init *inits, const int init_count)
{
    if (!d || d->optional_of || d->is_object) return false;
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        expr *value = declared_default(f);
        for (int j = 0; j < init_count; j++) {
            if (inits[j].field == f) value = inits[j].value;
        }
        if (f->type.kind == TY_STRUCT && f->type.decl->is_shared && (value || f->type.decl->is_object)) return false; // Made as it runs
        if (!value) {
            if (f->type.kind == TY_STRUCT && has_defaults(f->type.decl) && !data_static_struct_ok(f->type.decl, NULL, 0))
                return false;
            if (f->type.kind == TY_ARRAY && default_makes(f->type)) return false;
            continue;
        }
        // (Empty text or an empty list given to a T? field is a value, not zeros)
        if (is_stored_optional(f->type) || (!data_empty(value) && !data_static_const_ok(value, f->type))) return false;
    }
    return true;
}

static bool data_static_const_ok(const expr *e, const type want)
{
    if (!e || e->hoisted || e->skin_operation || e->prefab_reference) return false;
    if (e->bind == BIND_TWEAK || e->bind == BIND_ASSET) return false;
    if (is_stored_optional(want) || want.kind == TY_OPTIONAL) return false;
    if (e->bind == BIND_CONST) {
        if (!e->constant || e->constant->build_fn || !e->constant->value) return false;
        if (want.kind == e->constant->return_type.kind && want.decl == e->constant->return_type.decl)
            return data_static_const_ok(e->constant->value, want);
        return false;
    }
    const type have = e->type;
    if (want.kind == TY_COLOR && type_dim(have) == 1) return data_static_const_ok(e, (type){TY_FLOAT, NULL});
    if (type_dim(want) >= 2 && (type_dim(have) == 1 || (type_is_double_based(want) && (have.kind == TY_LONG || have.kind == TY_CHAR))))
        return data_static_const_ok(e, type_scalar(want));
    if (type_dim(want) >= 2 && type_dim(have) == type_dim(want) && want.kind != have.kind) return false;
    if (matrix_dim(want) && matrix_dim(have) == matrix_dim(want) && want.kind != have.kind) return false;
    switch (e->kind) {
    case E_INT:
    case E_FLOAT:
    case E_BOOL:
    case E_HAS:
        return want.kind != TY_STRUCT && want.kind != TY_ARRAY && want.kind != TY_LIST && want.kind != TY_STRING;
    case E_DEFAULT:
        if (default_makes(want)) return false;
        if (want.kind == TY_STRUCT && has_defaults(want.decl)) return data_static_struct_ok(want.decl, NULL, 0);
        return loop_viewed(want);
    case E_UNARY:
        if (e->op == T_MINUS && e->lhs->kind == E_INT && !e->lhs->hoisted && e->lhs->int_value >= 0) {
            if (want.kind == TY_INT && e->lhs->int_value > INT32_MAX) return false;
            return want.kind == TY_INT || want.kind == TY_LONG || want.kind == TY_FLOAT || want.kind == TY_DOUBLE;
        }
        if ((e->op == T_MINUS || e->op == T_PLUS) && (have.kind == TY_FLOAT || have.kind == TY_DOUBLE))
            return data_static_const_ok(e->lhs, have);
        if (e->op == T_NOT && have.kind == TY_BOOL) return data_static_const_ok(e->lhs, have);
        return false;
    case E_MEMBER:
        if (e->enum_member) return want.kind == have.kind && want.decl == have.decl;
        if (e->c_constant) return data_static_c_constant(e->c_constant) != NULL && want.kind == have.kind;
        return false;
    case E_CALL:
        if (e->call != CALL_CONSTRUCT) return false;
        if (e->ctor == CTOR_SPLAT && e->args.count == 1) {
            const expr *a = e->args.items[0];
            if ((type_is_int_based(want) && (a->type.kind == TY_FLOAT || a->type.kind == TY_DOUBLE))
                || (type_is_float_based(want) && a->type.kind == TY_DOUBLE))
                return false;
            return type_dim(want) >= 2 && data_static_const_ok(a, type_scalar(want));
        }
        if ((e->ctor == CTOR_COMPONENTS || e->ctor == CTOR_COLOR) && e->args.count > 0) {
            if (want.kind == TY_QUATERNION) {
                if (e->args.count != 4) return false;
                for (int i = 0; i < 4; i++)
                    if (!data_static_const_ok(e->args.items[i], (type){TY_FLOAT, NULL})) return false;
                return true;
            }
            const type scalar = type_is_double_based(want) ? (type){TY_DOUBLE, NULL}
                                : (type_is_float_based(want) || want.kind == TY_COLOR) ? (type){TY_FLOAT, NULL}
                                : (type){TY_INT, NULL};
            if (type_dim(want) < 2 && want.kind != TY_COLOR) return false;
            for (int i = 0; i < e->args.count; i++) {
                const expr *a = e->args.items[i];
                const int adim = a->type.kind == TY_LONG ? 1 : type_dim(a->type);
                if (adim != 1 || !data_static_const_ok(a, scalar)) return false;
            }
            return true;
        }
        return false;
    case E_LITERAL:
        return want.kind == TY_STRUCT && want.decl == e->type_decl && data_static_struct_ok(want.decl, e->inits.items, e->inits.count);
    default:
        return false;
    }
}

static void gen_data_static_struct(gen *g, sb *o, const decl *d, const field_init *inits, const int init_count)
{
    sb_put(o, "{");
    int written = 0;
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        expr *value = declared_default(f);
        for (int j = 0; j < init_count; j++) {
            if (inits[j].field == f) value = inits[j].value;
        }
        if (!value && f->type.kind == TY_STRUCT && has_defaults(f->type.decl)) {
            sb_printf(o, "%s.%s = ", written++ ? ", " : "", field_cname(f));
            gen_data_static_struct(g, o, f->type.decl, NULL, 0);
            continue;
        }
        if (!value || data_empty(value)) continue;
        sb_printf(o, "%s.%s = ", written++ ? ", " : "", field_cname(f));
        gen_data_static_const(g, o, value, f->type);
    }
    if (!written) sb_put(o, "0");
    sb_put(o, "}");
}

static void gen_data_static_const(gen *g, sb *o, const expr *e, const type want)
{
    if (e->bind == BIND_CONST) {
        gen_data_static_const(g, o, e->constant->value, want);
        return;
    }
    const type have = e->type;
    if (want.kind == TY_COLOR && type_dim(have) == 1) {
        sb_put(o, "{");
        for (int i = 0; i < 4; i++) {
            if (i) sb_put(o, ", ");
            gen_data_static_const(g, o, e, (type){TY_FLOAT, NULL});
        }
        sb_put(o, "}");
        return;
    }
    const int dim = type_dim(want);
    if (dim >= 2 && (type_dim(have) == 1 || (type_is_double_based(want) && (have.kind == TY_LONG || have.kind == TY_CHAR)))) {
        sb_put(o, "{");
        for (int i = 0; i < dim; i++) {
            if (i) sb_put(o, ", ");
            gen_data_static_const(g, o, e, type_scalar(want));
        }
        sb_put(o, "}");
        return;
    }
    if (want.kind == TY_DOUBLE && have.kind != TY_DOUBLE) {
        sb_put(o, "(double)(");
        gen_data_static_const(g, o, e, have);
        sb_put(o, ")");
        return;
    }
    if (want.kind == TY_FLOAT && (have.kind == TY_INT || have.kind == TY_BYTE || have.kind == TY_CHAR)) {
        if (e->kind == E_INT) sb_printf(o, "%lld.0f", (long long)e->int_value);
        else if (e->kind == E_UNARY && e->op == T_MINUS && e->lhs->kind == E_INT)
            sb_printf(o, "-%lld.0f", (long long)e->lhs->int_value);
        else {
            sb_put(o, "(float)(");
            gen_data_static_const(g, o, e, have);
            sb_put(o, ")");
        }
        return;
    }
    if (want.kind == TY_LONG && (have.kind == TY_INT || have.kind == TY_BYTE || have.kind == TY_CHAR)) {
        if (e->kind == E_INT) gen_long_literal(o, e->int_value);
        else if (e->kind == E_UNARY && e->op == T_MINUS && e->lhs->kind == E_INT) gen_long_literal(o, -e->lhs->int_value);
        else {
            sb_put(o, "(int64_t)(");
            gen_data_static_const(g, o, e, have);
            sb_put(o, ")");
        }
        return;
    }
    switch (e->kind) {
    case E_INT:
        if (e->is_long) gen_long_literal(o, e->int_value);
        else if (e->int_value == INT32_MIN) sb_put(o, "(-2147483647 - 1)");
        else if (e->int_value < 0) sb_printf(o, "(%lld)", (long long)e->int_value);
        else sb_printf(o, "%lld", (long long)e->int_value);
        break;
    case E_FLOAT:
        if (e->is_degrees) {
            char radians[32];
            snprintf(radians, sizeof(radians), "%.9g", (double)e->float_value);
            gen_float_literal(o, str_from(radians));
        } else {
            gen_float_literal(o, e->text);
        }
        break;
    case E_BOOL:
    case E_HAS:
        sb_put(o, e->bool_value ? "true" : "false");
        break;
    case E_DEFAULT:
        if (want.kind == TY_STRUCT && has_defaults(want.decl)) gen_data_static_struct(g, o, want.decl, NULL, 0);
        else if (want.kind == TY_STRUCT || want.kind == TY_ARRAY || want.kind == TY_QUATERNION || want.kind == TY_COLOR
                 || want.kind == TY_ENTITY || want.kind == TY_LOCAL_ENTITY || want.kind == TY_PLAYER || want.kind == TY_RECT
                 || type_dim(want) >= 2 || matrix_dim(want))
            sb_put(o, "{0}");
        else sb_put(o, "0");
        break;
    case E_UNARY:
        if (e->op == T_MINUS && e->lhs->kind == E_INT) {
            if (want.kind == TY_LONG) gen_long_literal(o, -e->lhs->int_value);
            else sb_printf(o, "(-%lld)", (long long)e->lhs->int_value);
        } else {
            sb_put(o, e->op == T_MINUS ? "(-" : e->op == T_NOT ? "(!" : "(+");
            gen_data_static_const(g, o, e->lhs, have);
            sb_put(o, ")");
        }
        break;
    case E_MEMBER:
        if (e->enum_member) sb_put(o, enum_member_cname(e->type_decl, e->enum_member));
        else sb_put(o, data_static_c_constant(e->c_constant));
        break;
    case E_CALL:
        if (e->ctor == CTOR_SPLAT) {
            sb_put(o, "{");
            for (int i = 0; i < dim; i++) {
                if (i) sb_put(o, ", ");
                gen_data_static_const(g, o, e->args.items[0], type_scalar(want));
            }
            sb_put(o, "}");
        } else if (want.kind == TY_QUATERNION) {
            sb_put(o, "{{");
            for (int i = 0; i < 4; i++) {
                if (i) sb_put(o, ", ");
                gen_data_static_const(g, o, e->args.items[i], (type){TY_FLOAT, NULL});
            }
            sb_put(o, "}}");
        } else {
            const type scalar = type_is_double_based(want) ? (type){TY_DOUBLE, NULL}
                                : (type_is_float_based(want) || want.kind == TY_COLOR) ? (type){TY_FLOAT, NULL}
                                : (type){TY_INT, NULL};
            sb_put(o, "{");
            for (int i = 0; i < e->args.count; i++) {
                if (i) sb_put(o, ", ");
                gen_data_static_const(g, o, e->args.items[i], scalar);
            }
            if (want.kind == TY_COLOR && e->args.count == 3) sb_put(o, ", 1.0f");
            sb_put(o, "}");
        }
        break;
    case E_LITERAL:
        gen_data_static_struct(g, o, want.decl, e->inits.items, e->inits.count);
        break;
    default:
        break;
    }
}

static bool data_list_is_static_const(const expr *items, const type element)
{
    if (!items || items->kind != E_LIST || !items->args.count) return false;
    for (int k = 0; k < items->args.count; k++) {
        if (!data_static_const_ok(items->args.items[k], element)) return false;
    }
    return true;
}

static const expr *data_list_value(const data_row *row, const field *f);
static void gen_data_list_readers(gen *g, sb *o, const decl *d, const field *f, bool has_span);

// How each of a field's readers starts, as it's declared and as it's written: the value; and a list's elements where
// they are in the program, how many it has, and one of them.
static void put_data_value_head(sb *o, const decl *d, const field *f)
{
    sb_printf(o, "PURR_HELPER %s %s(const %s row)", c_type(f->type), data_reader(d, f), type_cname(d));
}

static void put_data_span_head(sb *o, const decl *d, const field *f)
{
    sb_printf(o, "PURR_HELPER const %s *%s_span(const %s row, int32_t *count)", c_type(list_elem(f->type.decl)), data_reader(d, f),
              type_cname(d));
}

static void put_data_count_head(sb *o, const decl *d, const field *f)
{
    sb_printf(o, "PURR_HELPER int32_t %s_count(const %s row)", data_reader(d, f), type_cname(d));
}

static void put_data_at_head(sb *o, const decl *d, const field *f)
{
    sb_printf(o, "PURR_HELPER %s %s_at(const %s row, const int32_t i)", elem_vtype(list_elem(f->type.decl)), data_reader(d, f),
              type_cname(d));
}

static bool data_field_has_span(const decl *d, const field *f)
{
    if (!d || !f || !d->data_rows.count) return false;
    if (f->type.kind != TY_LIST || !loop_viewed(list_elem(f->type.decl))) return false;
    const type element = list_elem(f->type.decl);
    for (int r = 0; r < d->data_rows.count; r++) {
        const expr *value = data_list_value(d->data_rows.items[r], f);
        if (!value) continue;
        if (value->kind == E_LIST && value->args.count == 0) continue;
        if (!data_list_is_static_const(value, element)) return false;
    }
    return true;
}

// Every data type's readers, after the types they return and before code reads them.
static void gen_data_rows(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    // Every one is declared first: a row's value can read a field of any row, itself, of its type's or another's
    if (prog->data_types.count) sb_put(o, "// The readers of every data type's fields\n");
    for (int i = 0; i < prog->data_types.count; i++) {
        const decl *d = prog->data_types.items[i];
        for (int k = 0; k < d->data_shape->fields.count; k++) {
            const field *f = &d->data_shape->fields.items[k];
            if (data_field_has_span(d, f)) {
                put_data_span_head(o, d, f);
                sb_put(o, ";\n");
            }
            put_data_value_head(o, d, f);
            sb_put(o, ";\n");
            if (f->type.kind != TY_LIST) continue;
            put_data_count_head(o, d, f);
            sb_put(o, ";\n");
            put_data_at_head(o, d, f);
            sb_put(o, ";\n");
        }
    }
    if (prog->data_types.count) sb_put(o, "\n");
    for (int i = 0; i < prog->data_types.count; i++) {
        const decl *d = prog->data_types.items[i];
        const decl *shape = d->data_shape;
        sb_printf(o, "// Data " STR_FMT ": %d rows\n", STR_ARG(d->qualified.len ? d->qualified : d->name), d->data_rows.count);
        for (int k = 0; k < shape->fields.count; k++) {
            const field *f = &shape->fields.items[k];
            const char *reader = data_reader(d, f);
            const bool listed = f->type.kind == TY_LIST;
            const bool has_span = listed && data_field_has_span(d, f);
            if (has_span) {
                // One static const table per row in .rodata, shared by whole-list, element and extern readers
                const type element = list_elem(f->type.decl);
                const char *ec = c_type(element);
                bool any_items = false;
                for (int r = 0; r < d->data_rows.count && !any_items; r++) {
                    const expr *value = data_list_value(d->data_rows.items[r], f);
                    if (value && value->kind == E_LIST && value->args.count) any_items = true;
                }
                put_data_span_head(o, d, f);
                sb_put(o, "\n{\n");
                if (any_items) {
                    sb_put(o, "    switch (row) {\n");
                    for (int r = 0; r < d->data_rows.count; r++) {
                        const expr *value = data_list_value(d->data_rows.items[r], f);
                        if (!value || value->kind != E_LIST || !value->args.count) continue;
                        sb_printf(o, "    case %s: {\n        static const %s items[%d] = {",
                                  enum_member_cname(d, &d->members.items[r + 1]), ec, value->args.count);
                        for (int n = 0; n < value->args.count; n++) {
                            if (n) sb_put(o, ", ");
                            gen_data_static_const(g, o, value->args.items[n], element);
                        }
                        sb_printf(o, "};\n        *count = %d;\n        return items;\n    }\n", value->args.count);
                    }
                    sb_put(o, "    default: break;\n    }\n");
                } else {
                    sb_put(o, "    (void)row;\n");
                }
                sb_put(o, "    *count = 0;\n    return NULL;\n}\n");
            }
            put_data_value_head(o, d, f);
            sb_put(o, "\n{\n");
            if (!d->data_rows.count) {
                sb_put(o, "    (void)row;\n    return ");
                gen_default(g, o, f->type);
                sb_put(o, ";\n}\n");
                // ...and its element readers all the same, which code reads it through with no row made too
                if (listed) gen_data_list_readers(g, o, d, f, false);
                continue;
            }
            if (has_span) {
                const char *ec = c_type(list_elem(f->type.decl));
                sb_printf(o, "    int32_t count;\n    const %s *items = %s_span(row, &count);\n"
                             "    return count ? purr_list_from(items, count, sizeof(%s)) : (purr_list){0};\n}\n",
                          ec, reader, ec);
                gen_data_list_readers(g, o, d, f, true);
                continue;
            }
            sb_put(o, "    switch (row) {\n");
            for (int r = 0; r < d->data_rows.count; r++) {
                const data_row *row = d->data_rows.items[r];
                expr *value = NULL;
                for (int n = 0; n < row->value->inits.count; n++) {
                    if (row->value->inits.items[n].field == f) value = row->value->inits.items[n].value;
                }
                sb_printf(o, "    case %s: return ", enum_member_cname(d, &d->members.items[r + 1]));
                gen_data_value(g, o, f, value);
                sb_put(o, ";\n");
            }
            sb_put(o, "    default: return ");
            gen_default(g, o, f->type);
            sb_put(o, ";\n    }\n}\n");
            if (listed) gen_data_list_readers(g, o, d, f, false);
        }
        sb_put(o, "\n");
    }
}

// The value a row gives a list field, its default's without one, or NULL for none: an empty list.
static const expr *data_list_value(const data_row *row, const field *f)
{
    const expr *value = f->default_value;
    for (int n = 0; n < row->value->inits.count; n++) {
        if (row->value->inits.items[n].field == f) value = row->value->inits.items[n].value;
    }
    return value;
}

// Text written out, or a constant that is: an element a static table of text holds. NULL for any other.
static const expr *data_text_written(const expr *e)
{
    while (e->bind == BIND_CONST && !e->hoisted && e->constant && !e->constant->build_fn && e->constant->value
           && e->constant->return_type.kind == TY_STRING) e = e->constant->value;
    return e->kind == E_STRING && e->bind != BIND_CONST && !e->hoisted ? e : NULL;
}

// The element `i` of a row's list written out, in purr_data_<type>_<field>_at: returned where there is one.
static void gen_data_list_at(gen *g, sb *o, const expr *items, const type element)
{
    const char *ec = elem_vtype(element);
    bool constant = element.kind == TY_STRING || data_list_is_static_const(items, element);
    for (int k = 0; k < items->args.count && constant && element.kind == TY_STRING; k++) {
        constant = data_text_written(items->args.items[k]) != NULL;
    }
    if (!constant && !loop_viewed(element)) { // Holds text: the one element made, of all the row's
        sb_put(o, "        switch (i) {\n");
        for (int k = 0; k < items->args.count; k++) {
            sb_printf(o, "        case %d: return ", k);
            gen_as(g, o, items->args.items[k], element);
            sb_put(o, ";\n");
        }
        sb_put(o, "        default: break;\n        }\n        break;\n    }\n");
        return;
    }
    sb_printf(o, "        %sconst %s items[%d] = {", constant ? "static " : "", ec, items->args.count);
    for (int k = 0; k < items->args.count; k++) {
        expr *item = items->args.items[k];
        if (k) sb_put(o, ", ");
        if (constant && element.kind == TY_STRING) gen_text_initializer(o, data_text_written(item)->text, false);
        else if (constant) gen_data_static_const(g, o, item, element);
        else gen_as(g, o, item, element);
    }
    sb_printf(o, "};\n        if ((uint32_t)i < %du) return items[i];\n        break;\n    }\n", items->args.count);
}

// A list field has two readers more, which make no list: purr_data_<type>_<field>_count(row) and
// purr_data_<type>_<field>_at(row, i), the element of the row's values (or the element type's zero past either end,
// as a list's read). Plain elements and text written out are static constant data in .rodata; an element that holds
// text is made alone, in the scratch area. `clip.keys[i]`, `clip.keys.count` and a foreach over `clip.keys`
// read through them (listed_row, gen_data_foreach); a whole read still makes the list.
static void gen_data_list_readers(gen *g, sb *o, const decl *d, const field *f, const bool has_span)
{
    const char *reader = data_reader(d, f);
    const type element = list_elem(f->type.decl);
    const char *ec = elem_vtype(element);
    put_data_count_head(o, d, f);
    sb_put(o, "\n{\n    switch (row) {\n");
    for (int r = 0; r < d->data_rows.count; r++) {
        const data_row *row = d->data_rows.items[r];
        const expr *value = data_list_value(row, f);
        sb_printf(o, "    case %s: return ", enum_member_cname(d, &d->members.items[r + 1]));
        if (!value) sb_put(o, "0");
        else if (value->kind == E_LIST) sb_printf(o, "%d", value->args.count);
        else sb_printf(o, "purr_list_count(%s(row))", reader); // A constant's list: made as it's read
        sb_put(o, ";\n");
    }
    sb_put(o, "    default: return 0;\n    }\n}\n");
    if (has_span) {
        put_data_at_head(o, d, f);
        sb_printf(o, "\n{\n    int32_t count;\n    const %s *items = %s_span(row, &count);\n"
                     "    return (uint32_t)i < (uint32_t)count ? items[i] : (%s){0};\n}\n", ec, reader, ec);
        return;
    }
    put_data_at_head(o, d, f);
    sb_printf(o, "\n{\n%s    switch (row) {\n", d->data_rows.count ? "" : "    (void)i;\n");
    for (int r = 0; r < d->data_rows.count; r++) {
        const data_row *row = d->data_rows.items[r];
        const expr *value = data_list_value(row, f);
        const expr *items = value && value->kind == E_LIST ? value : NULL;
        sb_printf(o, "    case %s: {\n", enum_member_cname(d, &d->members.items[r + 1]));
        if (items && items->args.count) {
            gen_data_list_at(g, o, items, element);
        } else if (value && !items) {
            sb_printf(o, "        return purr_list%d_get(%s(row), i);\n    }\n", f->type.decl->index, reader);
        } else {
            sb_put(o, "        (void)i;\n        break;\n    }\n");
        }
    }
    sb_put(o, "    default: break;\n    }\n    return ");
    if (element.kind == TY_STRING) sb_put(o, "PURR_STR_EMPTY");
    else sb_printf(o, "(%s){0}", ec);
    sb_put(o, ";\n}\n");
}

// clip.keys[i] of a row's list field (listed_row): the element, with no list made.
static void gen_data_element(gen *g, sb *o, const expr *e)
{
    const expr *list = e->object;
    sb_printf(o, "%s_at(", data_reader(list->object->type.decl, list->data_field));
    gen_expr(g, o, list->object);
    sb_put(o, ", ");
    gen_as(g, o, e->lhs, (type){TY_INT, NULL});
    sb_put(o, ")");
}

// clip.keys.count of a row's list field (listed_row).
static void gen_data_count(gen *g, sb *o, const expr *list)
{
    sb_printf(o, "%s_count(", data_reader(list->object->type.decl, list->data_field));
    gen_expr(g, o, list->object);
    sb_put(o, ")");
}

// foreach (var key in clip.keys): the row is found once, then each of its list's elements, with no list made.
static void gen_data_foreach(gen *g, const stmt *s)
{
    sb *o = &g->c;
    const expr *list = s->value;
    const decl *d = list->object->type.decl;
    const char *reader = data_reader(d, list->data_field);
    const type element = list_elem(list->type.decl);
    const int mark = task_mark(g);
    const char *row = made_up(g, "row");
    const char *index = made_up(g, "i");
    line(g, o, "{");
    g->indent++;
    line(g, o, "%s = %s;", const_decl(list->object->type, row), expr_text(g, list->object));
    task_declare(g, row, list->object->type);
    // A table every row's list has: gone through where it is (a task's frame keeps no pointer)
    const bool span = !g->task && data_field_has_span(d, list->data_field);
    const char *count = made_up(g, "count");
    const char *items = made_up(g, "items");
    if (span) line(g, o, "int32_t %s;", count);
    if (span) line(g, o, "const %s *%s = %s_span(%s, &%s);", c_type(element), items, reader, row, count);
    line(g, o, "int32_t %s = 0;", index);
    task_declare_place(g, index, (type){TY_INT, NULL});
    if (span) line(g, o, "for (; %s < %s; %s++) {", index, count, index);
    else line(g, o, "for (; %s < %s_count(%s); %s++) {", index, reader, row, index);
    g->indent++;
    const int round = task_mark(g);
    const char *name = local_cname(g, s->name);
    if (span) line(g, o, "const %s %s = %s[%s];", elem_vtype(s->type), name, items, index);
    else line(g, o, "%s%s %s = %s_at(%s, %s);", g->task ? "" : "const ", elem_vtype(s->type), name, reader, row, index);
    line(g, o, "(void)%s;", name);
    task_declare_local(g, name, s->type, s);
    const gen_target loop = {g->frame, g->containers.count, true, true, made_up(g, "loop_end"), false, made_up(g, "next"), false, false};
    vec_push(g->targets, loop);
    gen_body_stmt(g, s->then_stmt);
    const gen_target done = g->targets.items[--g->targets.count];
    if (done.next_used) line(g, o, "%s:;", done.next);
    task_pop(g, round);
    g->indent--;
    line(g, o, "}");
    if (done.end_used) line(g, o, "%s:;", done.end);
    g->indent--;
    line(g, o, "}");
    task_pop(g, mark);
}

// item.maxStack: its row's field, through the reader, which returns a T? field as it's kept: read as the T? it is.
static void gen_data_read(gen *g, sb *o, const expr *e)
{
    const bool optional = is_stored_optional(e->data_field->type);
    if (optional) sb_printf(o, "%s_get(", type_cname(e->data_field->type.decl));
    sb_printf(o, "%s(", data_reader(e->object->type.decl, e->data_field));
    gen_expr(g, o, e->object);
    sb_put(o, optional ? "))" : ")");
}
