// What another program writes into a place that holds objects (purr_embed_game.write_local, write_match_field): the way
// back from gen_plain_value. What it says is a value with no objects in it, made one of the plain type in the scratch area
// first (embed_make_value). A place that has an object keeps it, with what's said in it from then on, so every other place
// that has the same one shows it. One that has none, or one that isn't the writer's to change (the match's, or a constant's,
// in this machine's own state), keeps what it has where that's what is said, and has an object of its own where it isn't.
// A list's elements are the objects it had: one that's said as it was is itself, wherever it is now, and one that's not is the
// one that was in its place (purr_embed_pairs). A map's are by their keys, and where those are objects, as a list's.
//
// Another program says every place's whole value, also where it changed one of two that have the same object. So what a place
// had is what it had before any of it is written: only an object's fields that are said to be other than they were are, and all
// of them once everything is made (purr_embed_later).
//
// In each of these, `v` is what the place has and `made` what's said, C lvalues of the place's type and its plain one;
// `said`, or NULL, is where `made` came from, for the text and containers that are left as they are (PURR_EMBED_KEEP), and
// `guard`, or NULL, the pointer it's reached by, which is NULL where nothing is left so. `by` is what makes the objects it's
// made with (gen_by), of which each part of a value has its own.

// The types those functions are written for: each class, struct, list and map with objects in it
typedef struct plain_puts {
    decl_list structs, lists, maps;
} plain_puts;

static void plain_puts_of(plain_puts *puts, type t)
{
    if (!plain_differs(t)) return;
    if (plain_one(t)) t.decl = (decl *)(uintptr_t)one_class(t);
    if (t.kind != TY_ARRAY) {
        decl_list *const into = t.kind == TY_LIST ? &puts->lists : t.kind == TY_MAP || t.kind == TY_SET ? &puts->maps : &puts->structs;
        if (embed_reached(into, t.decl)) return;
        vec_push(*into, t.decl);
    }
    for (int i = 0; i < t.decl->fields.count; i++) if (!plain_leaves(t.decl, i)) plain_puts_of(puts, t.decl->fields.items[i].type);
}

// Whether what's said of a place leaves it as it is, C, or NULL where it can't
static const char *plain_kept(const type t, const char *said, const char *guard)
{
    if (!said || (t.kind != TY_STRING && t.kind != TY_LIST && t.kind != TY_GRID && t.kind != TY_MAP && t.kind != TY_SET)) return NULL;
    sb b = {0};
    if (guard) sb_printf(&b, "%s && ", guard);
    if (t.kind == TY_MAP || t.kind == TY_SET) sb_printf(&b, "purr_embed_said_map(&%s) == PURR_EMBED_KEEP", said);
    else sb_printf(&b, "(uint32_t)%s.at == PURR_EMBED_KEEP", said);
    return b.data;
}

static const char *plain_part(const char *of, const char *part)
{
    if (!of) return NULL;
    sb b = {0};
    sb_printf(&b, "%s%s", of, part);
    return b.data;
}

static const char *plain_field(const char *of, const field *f)
{
    sb part = {0};
    sb_printf(&part, ".%s", field_cname(f));
    return plain_part(of, part.data);
}

// `said` as a pointer, for a function
static const char *plain_said(const char *said, const char *guard)
{
    if (!said) return "NULL";
    sb b = {0};
    if (guard) sb_printf(&b, "%s ? &%s : NULL", guard, said);
    else sb_printf(&b, "&%s", said);
    return b.data;
}

// ...of its part `n`, C
static const char *plain_by(const char *by, const char *n)
{
    if (!causal_keyed) return by;
    sb b = {0};
    sb_printf(&b, "purr_causal_mix(%s, %s)", by, n);
    return b.data;
}

static const char *plain_by_field(const char *by, const int i)
{
    char n[16];
    snprintf(n, sizeof n, "%du", i);
    return plain_by(by, n);
}

static const char *plain_by_each(const char *by, const int depth)
{
    char n[32];
    snprintf(n, sizeof n, "(uint64_t)purr_k%d", depth);
    return plain_by(by, n);
}

// The elements of a value of the array type `t`, one at a time: `line` opened at `indent`, and what's in it
static const char *plain_each(sb *o, const type t, const char *indent, const int depth, const char **deeper)
{
    sb in = {0}, at = {0};
    sb_printf(&in, "%s    ", indent);
    *deeper = in.data;
    sb_printf(o, "%sfor (int32_t purr_k%d = 0; purr_k%d < %d; purr_k%d++) {\n", indent, depth, depth, t.decl->array_length, depth);
    sb_printf(&at, ".at[purr_k%d]", depth);
    return at.data;
}

// `return false;` where the place has something other than what's said
static void gen_plain_same(sb *o, const type t, const char *v, const char *made, const char *said, const char *guard, const char *indent, const int depth)
{
    if (embed_kept(plain_type(t))) return;
    const char *const kept = plain_kept(t, said, guard);
    sb unless = {0};
    if (kept) sb_printf(&unless, "!(%s) && ", kept);
    const char *const leaves = kept ? unless.data : "";
    if (t.kind == TY_ARRAY) {
        const char *deeper, *const at = plain_each(o, t, indent, depth, &deeper);
        gen_plain_same(o, t.decl->fields.items[0].type, plain_part(v, at), plain_part(made, at), plain_part(said, at), guard, deeper, depth + 1);
        sb_printf(o, "%s}\n", indent);
        return;
    }
    if (plain_differs(t)) {
        if (plain_one(t)) {
            sb_printf(o, "%sif (!purr_embed_same_one_%s(%s, &%s, %s)) return false;\n", indent, type_cname(one_class(t)), one_object(t, v), made, plain_said(said, guard));
        } else if (t.kind == TY_LIST || t.kind == TY_MAP || t.kind == TY_SET) {
            sb_printf(o, "%sif (%s!purr_embed_same_%s%d(%s, %s)) return false;\n", indent, leaves, t.kind == TY_LIST ? "list" : "map", t.decl->index, v, made);
        } else {
            sb_printf(o, "%sif (!purr_embed_same_%s(%s%s, &%s, %s)) return false;\n", indent, type_cname(t.decl), t.decl->is_object ? "" : "&", v, made,
                      plain_said(said, guard));
        }
        return;
    }
    switch (t.kind) {
    case TY_STRING:
        sb_printf(o, "%sif (%s!purr_str_eq(purr_text_view(%s), purr_text_view(%s))) return false;\n", indent, leaves, v, made);
        return;
    case TY_LIST: {
        const char *const c = elem_ctype(list_elem(t.decl));
        sb deeper = {0}, one = {0}, two = {0};
        sb_printf(&deeper, "%s    ", indent);
        sb_printf(&one, "(*purr_a%d)", depth);
        sb_printf(&two, "(*purr_b%d)", depth);
        sb_printf(o, "%sif (%spurr_list_count(%s) != purr_list_count(%s)) return false;\n", indent, leaves, v, made);
        sb_printf(o, "%sfor (int32_t purr_k%d = 0; %s%s%spurr_k%d < purr_list_count(%s); purr_k%d++) {\n", indent, depth, kept ? "!(" : "", kept ? kept : "",
                  kept ? ") && " : "", depth, made, depth);
        sb_printf(o, "%s    const %s *const purr_a%d = purr_list_at(%s, purr_k%d, sizeof(%s)), *const purr_b%d = purr_list_at(%s, purr_k%d, sizeof(%s));\n"
                     "%s    if (!purr_a%d || !purr_b%d) return false;\n",
                  indent, c, depth, v, depth, c, depth, made, depth, c, indent, depth, depth);
        gen_plain_same(o, list_elem(t.decl), one.data, two.data, NULL, NULL, deeper.data, depth + 1);
        sb_printf(o, "%s}\n", indent);
        return;
    }
    case TY_MAP:
    case TY_SET: { // Its keys in the order they were added, which is part of what it is
        const int k = t.decl->index;
        sb_printf(o, "%sif (%spurr_map_count(%s) != purr_map_count(%s)) return false;\n%s{\n", indent, leaves, v, made, indent);
        sb_printf(o, "%s    int64_t purr_o%d[2] = {0, 0};\n%s    int32_t purr_n%d[2] = {0, 0};\n", indent, depth, indent, depth);
        sb_printf(o, "%s    for (int32_t purr_k%d = 0; %s%s%spurr_k%d < purr_map_count(%s); purr_k%d++) {\n", indent, depth, kept ? "!(" : "", kept ? kept : "",
                  kept ? ") && " : "", depth, made, depth);
        sb_printf(o, "%s        const int32_t purr_i%d = purr_map_next(%s, &purr_map%d_kind, &purr_o%d[0], &purr_n%d[0]);\n"
                     "%s        const int32_t purr_j%d = purr_map_next(%s, &purr_map%d_kind, &purr_o%d[1], &purr_n%d[1]);\n"
                     "%s        if (purr_i%d < 0 || purr_j%d < 0) return false;\n",
                  indent, depth, v, k, depth, depth, indent, depth, made, k, depth, depth, indent, depth, depth);
        sb_printf(o, "%s        const purr_map%d_entry *const purr_a%d = purr_map_entry(%s, purr_i%d, &purr_map%d_kind), *const purr_b%d = purr_map_entry(%s, purr_j%d, &purr_map%d_kind);\n"
                     "%s        if (!purr_a%d || !purr_b%d) return false;\n",
                  indent, k, depth, v, depth, k, depth, made, depth, k, indent, depth, depth);
        sb deeper = {0};
        sb_printf(&deeper, "%s        ", indent);
        for (int i = 0; i < (t.decl->is_set ? 1 : 2); i++) {
            sb one = {0}, two = {0};
            sb_printf(&one, "purr_a%d->%s", depth, i ? "value" : "key");
            sb_printf(&two, "purr_b%d->%s", depth, i ? "value" : "key");
            gen_plain_same(o, t.decl->fields.items[i].type, one.data, two.data, NULL, NULL, deeper.data, depth + 1);
        }
        sb_printf(o, "%s    }\n%s}\n", indent, indent);
        return;
    }
    case TY_GRID: // Its cells aren't gone through: one that's said is another
        sb_printf(o, "%sif (%s(%s.at || %s.at)) return false;\n", indent, leaves, v, made);
        return;
    case TY_STRUCT:
        if (t.decl->fields.count) {
            const bool may = t.decl->optional_of != NULL;
            sb deeper = {0};
            sb_printf(&deeper, "%s    ", indent);
            for (int i = t.decl->fields.count - 1; i >= 0; i--) { // A T?'s value counts only where it has one, which its last field says
                const field *f = &t.decl->fields.items[i];
                if (may && i == 0) sb_printf(o, "%sif (%s) {\n", indent, plain_field(made, &t.decl->fields.items[1]));
                gen_plain_same(o, f->type, plain_field(v, f), plain_field(made, f), plain_field(said, f), guard, may && i == 0 ? deeper.data : indent, depth);
                if (may && i == 0) sb_printf(o, "%s}\n", indent);
            }
            return;
        }
        break;
    default: break;
    }
    sb_printf(o, "%sif (memcmp(&%s, &%s, sizeof %s) != 0) return false;\n", indent, v, made, made);
}

// The parts of `to`, just set to what's said, that are left as they are
static void gen_plain_keep(sb *o, const type t, const char *to, const char *v, const char *said, const char *guard, const char *indent, const int depth)
{
    if (embed_kept(t)) {
        sb_printf(o, "%s%s = %s;\n", indent, to, v);
        return;
    }
    if (!embed_needs_put(t)) return;
    const char *const kept = plain_kept(t, said, guard);
    if (kept) sb_printf(o, "%sif (%s) %s = %s;\n", indent, kept, to, v);
    else if (t.kind == TY_ARRAY) {
        const char *deeper, *const at = plain_each(o, t, indent, depth, &deeper);
        gen_plain_keep(o, t.decl->fields.items[0].type, plain_part(to, at), plain_part(v, at), plain_part(said, at), guard, deeper, depth + 1);
        sb_printf(o, "%s}\n", indent);
    } else if (t.kind == TY_STRUCT) {
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            gen_plain_keep(o, f->type, plain_field(to, f), plain_field(v, f), plain_field(said, f), guard, indent, depth);
        }
    }
}

// `to`, a value of `t` nothing holds yet, made what the place has from here on
static void gen_plain_into(sb *o, const type t, const char *to, const char *v, const char *made, const char *said, const char *guard, const char *by,
                           const char *indent, const int depth)
{
    if (!plain_differs(t)) {
        if (!embed_kept(t)) sb_printf(o, "%s%s = %s;\n", indent, to, made);
        gen_plain_keep(o, t, to, v, said, guard, indent, depth);
        return;
    }
    const char *const kept = plain_kept(t, said, guard);
    const char *const makes = causal_keyed ? ", " : "", *const maker = causal_keyed ? by : "";
    if (t.kind == TY_ARRAY) {
        const char *deeper, *const at = plain_each(o, t, indent, depth, &deeper);
        gen_plain_into(o, t.decl->fields.items[0].type, plain_part(to, at), plain_part(v, at), plain_part(made, at), plain_part(said, at), guard,
                       plain_by_each(by, depth), deeper, depth + 1);
        sb_printf(o, "%s}\n", indent);
    } else if (plain_one(t)) {
        const char *const into = t.decl->optional_of ? plain_field(to, &t.decl->fields.items[0]) : to;
        sb_printf(o, "%s%s = purr_embed_into_one_%s(%s, &%s, %s%s%s);\n", indent, into, type_cname(one_class(t)), one_object(t, v), made, plain_said(said, guard), makes, maker);
        if (t.decl->optional_of) sb_printf(o, "%s%s = %s.id != 0u;\n", indent, plain_field(to, &t.decl->fields.items[1]), into);
    } else if (t.kind == TY_LIST || t.kind == TY_MAP || t.kind == TY_SET) {
        sb_printf(o, "%s%s = ", indent, to);
        if (kept) sb_printf(o, "%s ? %s : ", kept, v);
        sb_printf(o, "purr_embed_into_%s%d(%s, %s%s%s);\n", t.kind == TY_LIST ? "list" : "map", t.decl->index, v, made, makes, maker);
    } else if (t.decl->is_object) {
        sb_printf(o, "%s%s = purr_embed_into_%s(%s, &%s, %s%s%s);\n", indent, to, type_cname(t.decl), v, made, plain_said(said, guard), makes, maker);
    } else {
        sb_printf(o, "%spurr_embed_into_%s(&%s, &%s, &%s, %s%s%s);\n", indent, type_cname(t.decl), to, v, made, plain_said(said, guard), makes, maker);
    }
}

// What's said put in `cell`, a place in `where`: a struct's fields one by one, as one that stays isn't assigned (a list given
// itself would be emptied first)
static void gen_plain_put(sb *o, const type t, const char *cell, const char *made, const char *said, const char *where, const char *by,
                          const char *indent, const int depth)
{
    if (!plain_differs(t)) {
        embed_put_value(o, t, cell, made, said, where, indent, 0);
        return;
    }
    sb deeper = {0}, at = {0};
    sb_printf(&deeper, "%s    ", indent);
    sb_printf(&at, "&%s", cell);
    if (t.kind == TY_ARRAY) {
        const char *in, *const each = plain_each(o, t, indent, depth, &in);
        gen_plain_put(o, t.decl->fields.items[0].type, plain_part(cell, each), plain_part(made, each), plain_part(said, each), where,
                      plain_by_each(by, depth), in, depth + 1);
        sb_printf(o, "%s}\n", indent);
        return;
    }
    if (t.kind == TY_STRUCT && !t.decl->is_object && !plain_one(t)) {
        const field *const has = t.decl->optional_of ? &t.decl->fields.items[1] : NULL; // A T?: its value, then whether it has one
        if (has) {
            sb none = {0};
            sb_printf(&none, "(%s){0}", elem_ctype(t));
            sb_printf(o, "%sif (!%s) {\n%s    ", indent, plain_field(made, has), indent);
            gen_shared_keep(o, t, "assign", at.data, none.data, where);
            sb_printf(o, "\n%s} else {\n%s    %s = true;\n", indent, indent, plain_field(cell, has));
        }
        for (int i = 0; i < (has ? 1 : t.decl->fields.count); i++) {
            const field *f = &t.decl->fields.items[i];
            if (plain_leaves(t.decl, i)) continue;
            gen_plain_put(o, f->type, plain_field(cell, f), plain_field(made, f), plain_field(said, f), where, plain_by_field(by, i),
                          has ? deeper.data : indent, depth);
        }
        if (has) sb_printf(o, "%s}\n", indent);
        return;
    }
    const char *const kept = plain_kept(t, said, NULL);
    if (kept) sb_printf(o, "%sif (!(%s)) {\n", indent, kept);
    else sb_printf(o, "%s{\n", indent);
    sb_printf(o, "%s    %s next;\n%s    memset(&next, 0, sizeof next);\n", indent, elem_ctype(t), indent);
    gen_plain_into(o, t, "next", cell, made, kept ? NULL : said, NULL, by, deeper.data, 0);
    sb_put(o, deeper.data);
    gen_shared_keep(o, t, "assign", at.data, "next", where);
    sb_printf(o, "\n%s}\n", indent);
}

// ...and once every place has what's said
static void gen_plain_put_end(sb *o, const bool any, const char *indent)
{
    if (any) sb_printf(o, "%spurr_embed_lates_put();\n", indent);
}

// ...of the whole of `d`, a component, a singleton or its local fields, at `cell`
static void gen_plain_puts(sb *o, const decl *d, const char *where, const char *by, const char *indent)
{
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (plain_leaves(d, i)) continue;
        gen_plain_put(o, f->type, plain_part("cell->", field_cname(f)), plain_field("made", f), plain_field("said", f), where,
                      plain_by_field(by, i), indent, 0);
    }
    gen_plain_put_end(o, true, indent);
}

// What another program says one of `d` is, C
static const char *plain_struct(const decl *d)
{
    return d->is_object && !d->is_box ? type_cname(plain_decl(d->value_of)) : elem_ctype(plain_type((type){TY_STRUCT, (decl *)(uintptr_t)d}));
}

static bool plain_puts_one(const decl *d) { return d->is_object && !d->is_box && d->value_of->plain_one; }

static void gen_plain_put_heads(sb *o, const plain_puts *puts, const bool ends)
{
    const char *const end = ends ? ";\n" : "";
    for (int i = 0; i < puts->structs.count; i++) {
        const decl *d = puts->structs.items[i];
        const char *name = type_cname(d), *said = plain_struct(d), *p = d->is_object ? "" : "*";
        if (plain_puts_one(d)) sb_printf(o, "PURR_HELPER bool purr_embed_same_one_%s(%s v, const purr_list *made, const purr_list *said)%sPURR_HELPER %s purr_embed_into_one_%s(%s v, const purr_list *made, const purr_list *said%s)%s",
                                         name, name, end, name, name, name, by_param(true), end);
        sb_printf(o, "PURR_HELPER bool purr_embed_same_%s(%s%s %sv, const %s *made, const %s *said)%s", name, d->is_object ? "" : "const ", name, p, said, said, end);
        if (d->is_object) sb_printf(o, "PURR_HELPER %s purr_embed_into_%s(%s v, const %s *made, const %s *said%s)%s", name, name, name, said, said, by_param(true), end);
        else sb_printf(o, "PURR_HELPER void purr_embed_into_%s(%s *to, const %s *v, const %s *made, const %s *said%s)%s", name, name, name, said, said, by_param(true), end);
    }
    for (int i = 0; i < puts->lists.count; i++) {
        const int k = puts->lists.items[i]->index;
        sb_printf(o, "PURR_HELPER bool purr_embed_same_list%d(purr_list v, purr_list made)%sPURR_HELPER purr_list purr_embed_into_list%d(purr_list v, purr_list made%s)%s", k, end, k,
                  by_param(true), end);
    }
    for (int i = 0; i < puts->maps.count; i++) {
        const int k = puts->maps.items[i]->index;
        sb_printf(o, "PURR_HELPER bool purr_embed_same_map%d(purr_map v, purr_map made)%sPURR_HELPER purr_map purr_embed_into_map%d(purr_map v, purr_map made%s)%s", k, end, k,
                  by_param(true), end);
    }
}

// The pair a map whose values hold objects is said in, `m` being its plain type: no code has such a map, so it's made as the
// list of them, in its `entries`
static void gen_plain_pairs(sb *o, const decl *m)
{
    sb_printf(o, "typedef struct purr_embed_pair%d {\n    %s key;\n", m->index, elem_ctype(m->fields.items[0].type));
    if (!m->is_set) sb_printf(o, "    %s value;\n", elem_ctype(m->fields.items[1].type));
    sb_printf(o, "} purr_embed_pair%d;\n\n", m->index);
}

// What's written to objects once all is made: each a field's new value, by the function that puts it there
static void gen_plain_laters(sb *o)
{
    sb_put(o, "typedef struct purr_embed_late {\n    struct purr_embed_late *next;\n    void (*put)(uint32_t id, const void *value);\n    uint32_t id;\n} purr_embed_late;\n\n"
              "#define PURR_EMBED_LATE ((sizeof(purr_embed_late) + 15u) & ~(size_t)15u)\n\n"
              "static purr_embed_late *purr_embed_lates, **purr_embed_lates_end = &purr_embed_lates;\n\n"
              "PURR_HELPER void purr_embed_later(void (*const put)(uint32_t id, const void *value), const uint32_t id, const void *value, const uint32_t size)\n{\n"
              "    purr_embed_late *const one = purr_scratch_memory(PURR_EMBED_LATE + size);\n"
              "    *one = (purr_embed_late){NULL, put, id};\n    memcpy((uint8_t *)one + PURR_EMBED_LATE, value, size);\n"
              "    *purr_embed_lates_end = one;\n    purr_embed_lates_end = &one->next;\n}\n\n"
              "PURR_HELPER void purr_embed_lates_put(void)\n{\n"
              "    for (const purr_embed_late *one = purr_embed_lates; one; one = one->next) one->put(one->id, (const uint8_t *)one + PURR_EMBED_LATE);\n"
              "    purr_embed_lates = NULL;\n    purr_embed_lates_end = &purr_embed_lates;\n}\n\n");
}

static void gen_plain_object_puts(gen *g, const decl *d)
{
    sb *o = &g->c;
    const char *name = type_cname(d), *said = plain_struct(d);
    const int s = d->shared_index;
    // A place that has one of the match's that isn't there any more has an empty one
    sb id = {0};
    if (g->prog->local_objects) sb_printf(&id, "purr_objects_shown(purr_objects_active(%du), v.id)", s);
    else sb_put(&id, "v.id");
    for (int i = 0; i < d->fields.count; i++) { // Whether one of its fields is as said; and what puts another value in it
        const field *f = &d->fields.items[i];
        if (plain_leaves(d, i) || embed_kept(plain_type(f->type))) continue;
        const char *const fn = field_cname(f), *const c = elem_ctype(f->type);
        sb had = {0};
        sb_printf(&had, "(*purr_sref_%s_%s(st, had))", name, fn);
        sb_printf(o, "PURR_HELPER bool purr_embed_same_%s_%s(const %s had, const %s *made, const %s *said)\n{\n"
                     "    const purr_store *const st = purr_objects_active(%du);\n    (void)said;\n", name, fn, name, said, said, s);
        gen_plain_same(o, f->type, had.data, d->is_box ? "(*made)" : plain_field("(*made)", f), d->is_box ? "(*said)" : plain_field("(*said)", f), "said", "    ", 0);
        sb_printf(o, "    return true;\n}\n\nPURR_HELPER void purr_embed_late_%s_%s(const uint32_t id, const void *value)\n{\n"
                     "    %s next;\n    memcpy(&next, value, sizeof next);\n    purr_sset_%s_%s(purr_objects_active(%du), (%s){id}, %s);\n}\n\n",
                  name, fn, c, name, fn, s, name, f->type.kind == TY_STRING ? "purr_text_view(next)" : "next");
    }
    sb_printf(o, "PURR_HELPER bool purr_embed_same_%s(const %s v, const %s *made, const %s *said)\n{\n    const %s had = {%s};\n"
                 "    (void)had;\n    (void)made;\n    (void)said;\n    return true", name, name, said, said, name, id.data);
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (!plain_leaves(d, i) && !embed_kept(plain_type(f->type))) sb_printf(o, "\n        && purr_embed_same_%s_%s(had, made, said)", name, field_cname(f));
    }
    sb_printf(o, ";\n}\n\n"
                 "PURR_HELPER %s purr_embed_into_%s(const %s v, const %s *made, const %s *said%s)\n{\n"
                 "    purr_store *const st = purr_objects_active(%du);\n    const %s had = {%s};\n    (void)made;\n    (void)said;\n"
                 "    if (purr_objects_writes(st, &purr_objects_desc_%s, had.id)) {\n",
              name, name, name, said, said, by_param(true), s, name, id.data, name);
    for (int pass = 0; pass < 2; pass++) { // Its object's fields, then a new one's
        for (int i = 0; i < d->fields.count; i++) {
            const field *f = &d->fields.items[i];
            if (plain_leaves(d, i)) continue;
            const char *const fn = field_cname(f);
            sb was = {0}, to = {0};
            sb_printf(&was, "(*purr_sref_%s_%s(st, had))", name, fn);
            sb_printf(&to, pass ? "init.%s" : "next", fn);
            const char *made_of = d->is_box ? "(*made)" : plain_field("(*made)", f), *said_of = d->is_box ? "(*said)" : plain_field("(*said)", f);
            if (pass) {
                gen_plain_into(o, f->type, to.data, was.data, made_of, said_of, "said", plain_by_field("purr_by", i), "    ", 0);
                continue;
            }
            if (embed_kept(plain_type(f->type))) continue;
            sb_printf(o, "        if (!purr_embed_same_%s_%s(had, made, said)) {\n            %s next;\n            memset(&next, 0, sizeof next);\n", name, fn, elem_ctype(f->type));
            gen_plain_into(o, f->type, to.data, was.data, made_of, said_of, "said", plain_by_field("purr_by", i), "            ", 0);
            sb_printf(o, "            purr_embed_later(purr_embed_late_%s_%s, had.id, &next, (uint32_t)sizeof next);\n        }\n", name, fn);
        }
        if (!pass) sb_printf(o, "        return v;\n    }\n    if (v.id && purr_embed_same_%s(v, made, said)) return v;\n"
                                "    purr_shared_data_%s init;\n    memset(&init, 0, sizeof init);\n", name, name);
    }
    sb_printf(o, "    return purr_snew_%s(st, init%s);\n}\n\n", name, causal_keyed ? ", purr_by" : "");
    if (!plain_puts_one(d)) return;
    // ...and where what's said of a place is a list of none or one
    const char *const one = "    const %s *const one = purr_list_count(*made) > 0 ? purr_list_at(*made, 0, sizeof(%s)) : NULL;\n";
    sb_printf(o, "PURR_HELPER bool purr_embed_same_one_%s(const %s v, const purr_list *made, const purr_list *said)\n{\n"
                 "    if (said && (uint32_t)said->at == PURR_EMBED_KEEP) return true;\n", name, name);
    sb_printf(o, one, said, said);
    sb_printf(o, "    const bool has = %s != 0u;\n    return one && has ? purr_embed_same_%s(v, one, NULL) : !one && !has;\n}\n\n", id.data, name);
    sb_printf(o, "PURR_HELPER %s purr_embed_into_one_%s(const %s v, const purr_list *made, const purr_list *said%s)\n{\n"
                 "    if (said && (uint32_t)said->at == PURR_EMBED_KEEP) return v;\n", name, name, name, by_param(true));
    sb_printf(o, one, said, said);
    sb_printf(o, "    return one ? purr_embed_into_%s(v, one, NULL%s) : (%s){0};\n}\n\n", name, causal_keyed ? ", purr_by" : "", name);
}

static void gen_plain_struct_puts(gen *g, const decl *d)
{
    sb *o = &g->c;
    const char *name = type_cname(d), *said = type_cname(d->plain);
    const bool may = d->optional_of != NULL; // A T?: its value, then whether it has one
    sb_printf(o, "PURR_HELPER bool purr_embed_same_%s(const %s *v, const %s *made, const %s *said)\n{\n    (void)said;\n", name, name, said, said);
    if (may) {
        const char *const has = field_cname(&d->fields.items[1]);
        sb_printf(o, "    if (v->%s != made->%s) return false;\n    if (!made->%s) return true;\n", has, has, has);
    }
    for (int i = 0; i < (may ? 1 : d->fields.count); i++) {
        const field *f = &d->fields.items[i];
        if (!plain_leaves(d, i)) gen_plain_same(o, f->type, plain_field("(*v)", f), plain_field("(*made)", f), plain_field("(*said)", f), "said", "    ", 0);
    }
    sb_printf(o, "    return true;\n}\n\nPURR_HELPER void purr_embed_into_%s(%s *to, const %s *v, const %s *made, const %s *said%s)\n{\n"
                 "    (void)said;\n    *to = %s;\n", name, name, name, said, said, by_param(true), may ? "(__typeof__(*to)){0}" : "*v");
    if (may) {
        const field *f = &d->fields.items[0];
        const char *const has = field_cname(&d->fields.items[1]);
        sb_printf(o, "    if (!made->%s) return;\n    to->%s = true;\n    %s was;\n    memset(&was, 0, sizeof was);\n    if (v->%s) was = v->%s;\n", has, has,
                  elem_ctype(f->type), has, field_cname(f));
        gen_plain_into(o, f->type, plain_field("(*to)", f), "was", plain_field("(*made)", f), plain_field("(*said)", f), "said",
                       "purr_by", "    ", 0);
    }
    for (int i = 0; !may && i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (plain_leaves(d, i)) continue;
        gen_plain_into(o, f->type, plain_field("(*to)", f), plain_field("(*v)", f), plain_field("(*made)", f), plain_field("(*said)", f), "said",
                       plain_by_field("purr_by", i), "    ", 0);
    }
    sb_put(o, "}\n\n");
}

static void gen_plain_list_puts(gen *g, const decl *list)
{
    sb *o = &g->c;
    const type element = list_elem(list);
    const char *c = elem_ctype(element), *said = elem_ctype(plain_type(element));
    const int k = list->index;
    sb_printf(o, "// Whether element `i` of what a list has is as `n` of what's said (`of`, the two)\n"
                 "static bool purr_embed_same_at%d(const void *of, const int32_t i, const int32_t n)\n{\n"
                 "    const purr_list *const two = of;\n"
                 "    const %s *const a = purr_list_at(two[0], i, sizeof(%s));\n    const %s *const b = purr_list_at(two[1], n, sizeof(%s));\n"
                 "    if (!a || !b) return false;\n", k, c, c, said, said);
    gen_plain_same(o, element, "(*a)", "(*b)", NULL, NULL, "    ", 0);
    sb_printf(o, "    return true;\n}\n\nPURR_HELPER bool purr_embed_same_list%d(const purr_list v, const purr_list made)\n{\n"
                 "    const purr_list two[2] = {v, made};\n    const int32_t count = purr_list_count(made);\n    if (purr_list_count(v) != count) return false;\n"
                 "    for (int32_t i = 0; i < count; i++) if (!purr_embed_same_at%d(two, i, i)) return false;\n    return true;\n}\n\n", k, k);
    sb_printf(o, "PURR_HELPER purr_list purr_embed_into_list%d(const purr_list v, const purr_list made%s)\n{\n"
                 "    const purr_list two[2] = {v, made};\n    const int32_t count = purr_list_count(made);\n    if (count <= 0) return (purr_list){0};\n"
                 "    int32_t *const at = purr_scratch_memory((size_t)count * sizeof *at);\n"
                 "    purr_embed_pairs(at, count, purr_list_count(v), purr_embed_same_at%d, two);\n"
                 "    %s *const to = purr_scratch_memory((size_t)count * sizeof(%s));\n    memset(to, 0, (size_t)count * sizeof(%s));\n"
                 "    for (int32_t i = 0; i < count; i++) {\n"
                 "        %s was;\n        memset(&was, 0, sizeof was);\n"
                 "        const %s *const one = at[i] >= 0 ? purr_list_at(v, at[i], sizeof(%s)) : NULL;\n        if (one) was = *one;\n"
                 "        const %s *const said = purr_list_at(made, i, sizeof(%s));\n        if (!said) continue;\n",
              k, by_param(true), k, c, c, c, c, c, c, said, said);
    gen_plain_into(o, element, "to[i]", "was", "(*said)", NULL, NULL, plain_by("purr_by", "(uint64_t)i"), "        ", 0);
    sb_printf(o, "    }\n    return purr_list_from_in(to, count, (uint32_t)sizeof(%s), PURR_IN_SCRATCH);\n}\n\n", c);
}

// Where `made`, a value of the plain type of the map or set `m`, has its next entry: `b`, with `key` and `value`. As pairs, or
// where the game has such a map of its own, one of those
static void gen_plain_next(sb *o, const decl *m, const char *indent)
{
    const int p = m->plain->index;
    if (m->plain->plain_of) sb_printf(o, "%sconst purr_embed_pair%d *const b = purr_list_at(made.entries, i, sizeof *b);\n", indent, p);
    else sb_printf(o, "%sconst purr_map%d_entry *const b = purr_map_entry(made, purr_map_next(made, &purr_map%d_kind, &said, &said_next), &purr_map%d_kind);\n", indent, p, p, p);
}

static void gen_plain_map_puts(gen *g, const decl *m)
{
    sb *o = &g->c;
    const type key = m->fields.items[0].type, value = m->is_set ? (type){TY_VOID, NULL} : m->fields.items[1].type;
    const int k = m->index;
    const bool pairs = m->plain->plain_of != NULL;
    const char *const count = pairs ? "purr_list_count(made.entries)" : "purr_map_count(made)";
    const char *const from = pairs ? "" : "    int64_t said = 0;\n    int32_t said_next = 0;\n";
    const char *const entry = pairs ? "purr_embed_pair" : "purr_map", *const tail = pairs ? "" : "_entry";
    sb_printf(o, "// Whether an entry of a map is as one of what's said\n"
                 "PURR_HELPER bool purr_embed_same_entry%d(const purr_map%d_entry *a, const %s%d%s *b)\n{\n    if (!a || !b) return false;\n", k, k, entry, m->plain->index, tail);
    gen_plain_same(o, key, "a->key", "b->key", NULL, NULL, "    ", 0);
    if (!m->is_set) gen_plain_same(o, value, "a->value", "b->value", NULL, NULL, "    ", 0);
    sb_put(o, "    return true;\n}\n\n");
    if (plain_differs(key)) sb_printf(o, "static bool purr_embed_same_entries%d(const void *of, const int32_t i, const int32_t n)\n{\n"
                                         "    const void *const *const two = of;\n"
                                         "    return purr_embed_same_entry%d(((const purr_map%d_entry *const *)two[0])[i], ((const %s%d%s *const *)two[1])[n]);\n}\n\n",
                                      k, k, k, entry, m->plain->index, tail);
    sb_printf(o, "PURR_HELPER bool purr_embed_same_map%d(const purr_map v, const purr_map made)\n{\n"
                 "    const int32_t count = %s;\n    if (purr_map_count(v) != count) return false;\n"
                 "    int64_t order = 0;\n    int32_t next = 0;\n%s    for (int32_t i = 0; i < count; i++) {\n"
                 "        const int32_t at = purr_map_next(v, &purr_map%d_kind, &order, &next);\n        if (at < 0) return false;\n",
              k, count, from, k);
    gen_plain_next(o, m, "        ");
    sb_printf(o, "        if (!purr_embed_same_entry%d(purr_map_entry(v, at, &purr_map%d_kind), b)) return false;\n    }\n    return true;\n}\n\n", k, k);
    sb_printf(o, "PURR_HELPER purr_map purr_embed_into_map%d(const purr_map v, const purr_map made%s)\n{\n"
                 "    const int32_t count = %s;\n    purr_map to;\n    memset(&to, 0, sizeof to);\n%s", k, by_param(true), count, from);
    const char *const by_value = plain_by("purr_by", "(uint64_t)i"), *const by_key = plain_by("~purr_by", "(uint64_t)i");
    if (!plain_differs(key)) {
        const char *const said = key.kind == TY_STRING ? "purr_text_view(b->key)" : "b->key";
        sb_put(o, "    for (int32_t i = 0; i < count; i++) {\n");
        gen_plain_next(o, m, "        ");
        sb_printf(o, "        if (!b) break;\n        const %s was = purr_map%d_get(v, %s);\n        %s next;\n        memset(&next, 0, sizeof next);\n",
                  elem_ctype(value), k, said, elem_ctype(value));
        gen_plain_into(o, value, "next", "was", "b->value", NULL, NULL, by_value, "        ", 0);
        sb_printf(o, "        purr_map%d_set(&to, %s, next, PURR_IN_SCRATCH);\n    }\n    return to;\n}\n\n", k, said);
        return;
    }
    sb_printf(o, "    if (count <= 0) return to;\n    const int32_t had = purr_map_count(v);\n"
                 "    const purr_map%d_entry **const were = purr_scratch_memory((size_t)(had + 1) * sizeof *were);\n"
                 "    const %s%d%s **const all = purr_scratch_memory((size_t)count * sizeof *all);\n"
                 "    int64_t order = 0;\n    int32_t next_at = 0;\n"
                 "    for (int32_t i = 0; i < had; i++) {\n        const int32_t at = purr_map_next(v, &purr_map%d_kind, &order, &next_at);\n"
                 "        were[i] = at < 0 ? NULL : purr_map_entry(v, at, &purr_map%d_kind);\n    }\n    for (int32_t i = 0; i < count; i++) {\n",
              k, entry, m->plain->index, tail, k, k);
    gen_plain_next(o, m, "        ");
    sb_printf(o, "        all[i] = b;\n    }\n    const void *const two[2] = {were, all};\n    int32_t *const at = purr_scratch_memory((size_t)count * sizeof *at);\n"
                 "    purr_embed_pairs(at, count, had, purr_embed_same_entries%d, two);\n"
                 "    for (int32_t i = 0; i < count; i++) {\n"
                 "        purr_map%d_entry was, next;\n        memset(&was, 0, sizeof was);\n        memset(&next, 0, sizeof next);\n"
                 "        if (at[i] >= 0 && were[at[i]]) was = *were[at[i]];\n        if (!all[i]) break;\n", k, k);
    gen_plain_into(o, key, "next.key", "was.key", "all[i]->key", NULL, NULL, by_key, "        ", 0);
    if (!m->is_set) gen_plain_into(o, value, "next.value", "was.value", "all[i]->value", NULL, NULL, by_value, "        ", 0);
    if (m->is_set) sb_printf(o, "        (void)purr_map%d_add(&to, next.key, PURR_IN_SCRATCH);\n", k);
    else sb_printf(o, "        purr_map%d_set(&to, next.key, %s, PURR_IN_SCRATCH);\n", k, value.kind == TY_STRING ? "purr_text_view(next.value)" : "next.value");
    sb_put(o, "    }\n    return to;\n}\n\n");
}

static void gen_plain_puts_of(gen *g, const plain_puts *puts)
{
    if (!puts->structs.count) return; // (What holds an object comes to its class)
    gen_plain_laters(&g->c);
    gen_plain_put_heads(&g->c, puts, true);
    sb_put(&g->c, "\n");
    for (int i = 0; i < puts->structs.count; i++) {
        if (puts->structs.items[i]->is_object) gen_plain_object_puts(g, puts->structs.items[i]);
        else gen_plain_struct_puts(g, puts->structs.items[i]);
    }
    for (int i = 0; i < puts->lists.count; i++) gen_plain_list_puts(g, puts->lists.items[i]);
    for (int i = 0; i < puts->maps.count; i++) gen_plain_map_puts(g, puts->maps.items[i]);
}
