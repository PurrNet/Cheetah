// What another program is given of what holds objects of the match's store (plain.h): each such type's C with their
// values in it, and what makes one of a value of the match's (purr_plain_show_<type>).

static void embed_fix_value(sb *o, type t, const char *lvalue, const char *indent);

// Whether this machine has objects of its own (program.local_objects), so that a place of its may have one of the match's that
// isn't there to read, which shows nothing
static bool plain_shown_beside;

// The types, before anything that has a value of one: purr_plain_<type>
static void gen_plain_types(gen *g)
{
    const program *prog = g->prog;
    plain_shown_beside = prog->local_objects;
    if (!prog->plains.count || (!g->opts->embed && !inspect_set_command(prog))) return;
    sb *o = &g->c;
    sb_put(o, "// The match's types as another program has them: with the values of the objects they hold\n\n");
    for (int i = 0; i < prog->plains.count; i++) {
        const decl *p = prog->plains.items[i];
        if (p->kind == DECL_LIST || p->kind == DECL_MAP) continue; // (Every list is a purr_list)
        if (p->kind != DECL_ARRAY) {
            gen_type(g, o, p);
            continue;
        }
        const char *name = array_cname(p);
        sb_printf(o, "typedef struct %s {\n    %s at[%d];\n} %s;\n\n", name, elem_ctype(p->fields.items[0].type), p->array_length, name);
    }
}

// `to` (C, an lvalue of plain_type(t)) made what the value `from` of type `t` is: the objects in it as they are now, its
// text and containers the packet's (embed_fix_value). `out` is the packet, and the stores those the objects are in
// (purr_stores_use)
static void gen_plain_value(sb *o, const type t, const char *from, const char *to, const char *indent, const int depth)
{
    if (!plain_differs(t)) {
        sb_printf(o, "%s%s = %s;\n", indent, to, from);
        embed_fix_value(o, t, to, indent);
        gen_glide_value(o, t, to, false, indent);
        return;
    }
    sb deeper = {0};
    sb_printf(&deeper, "%s    ", indent);
    if (t.decl->is_box) {
        const field *f = &t.decl->fields.items[0];
        sb held = {0};
        sb_printf(&held, "(*purr_held%d)", depth);
        sb id = {0};
        if (plain_shown_beside) sb_printf(&id, "(%s){purr_objects_shown(purr_objects_active(%du), %s.id)}", type_cname(t.decl), t.decl->shared_index, from);
        else sb_put(&id, from);
        sb_printf(o, "%s{\n%s    const %s *const purr_held%d = purr_sref_%s_%s(purr_objects_active(%du), %s);\n", indent, indent,
                  shared_column_type(f->type), depth, type_cname(t.decl), field_cname(f), t.decl->shared_index, id.data);
        gen_plain_value(o, f->type, held.data, to, deeper.data, depth + 1);
        sb_printf(o, "%s}\n", indent);
        return;
    }
    switch (t.kind) {
    case TY_LIST:
        sb_printf(o, "%s%s.at = purr_embed_list%d(%s, out);\n", indent, to, t.decl->index, from);
        return;
    case TY_MAP: case TY_SET: // The packet's handle is its first word, the rest zero (embed_fix_value)
        sb_printf(o, "%s{\n%s    const uint32_t purr_at = purr_embed_map%d(%s, out);\n%s    memset(&%s, 0, sizeof %s);\n"
                     "%s    memcpy(&%s, &purr_at, sizeof purr_at);\n%s}\n",
                  indent, indent, t.decl->index, from, indent, to, to, indent, to, indent);
        return;
    case TY_ARRAY: {
        sb one = {0}, into = {0};
        sb_printf(&one, "%s.at[purr_n%d]", from, depth);
        sb_printf(&into, "%s.at[purr_n%d]", to, depth);
        sb_printf(o, "%sfor (int32_t purr_n%d = 0; purr_n%d < %d; purr_n%d++) {\n", indent, depth, depth, t.decl->array_length, depth);
        gen_plain_value(o, t.decl->fields.items[0].type, one.data, into.data, deeper.data, depth + 1);
        sb_printf(o, "%s}\n", indent);
        return;
    }
    default:
        sb_printf(o, "%spurr_plain_show_%s(%s%s, &%s, out);\n", indent, type_cname(t.decl), t.decl->is_object ? "" : "&", from, to);
        return;
    }
}

// Whether `d` has a function that makes its plain value: a struct, a component, a singleton or an event with objects in it,
// and a class whose objects are in a store
static bool plain_shows(const decl *d)
{
    if (d->is_object) return !d->is_box;
    return d->plain && d->kind != DECL_LIST && d->kind != DECL_MAP && d->kind != DECL_ARRAY;
}

static void gen_plain_show_head(sb *o, const decl *d)
{
    const char *name = type_cname(d);
    if (d->is_object) sb_printf(o, "PURR_HELPER void purr_plain_show_%s(const %s v, %s *to, purr_packet *out)", name, name, type_cname(plain_decl(d->value_of)));
    else sb_printf(o, "PURR_HELPER void purr_plain_show_%s(const %s *v, %s *to, purr_packet *out)", name, name, type_cname(d->plain));
}

static bool plain_leaves(const decl *d, const int field)
{
    return store_field(d, field) || (d->is_object && !d->is_box ? d->value_of : d)->fields.items[field].plain_left;
}

static void gen_plain_show(gen *g, const decl *d)
{
    sb *o = &g->c;
    gen_plain_show_head(o, d);
    sb_put(o, "\n{\n    (void)v;\n    (void)out;\n    memset(to, 0, sizeof *to);\n");
    if (d->is_object) sb_printf(o, "    const purr_store *const purr_st = purr_objects_active(%du);\n    (void)purr_st;\n", d->shared_index);
    const char *const v = d->is_object && g->prog->local_objects ? "shown" : "v";
    if (v[0] == 's') sb_printf(o, "    const %s shown = {purr_objects_shown(purr_st, v.id)};\n    (void)shown;\n", type_cname(d));
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (plain_leaves(d, i)) continue;
        const char *name = field_cname(f);
        sb from = {0}, to = {0};
        if (d->is_object) sb_printf(&from, "(*purr_sref_%s_%s(purr_st, %s))", type_cname(d), name, v);
        else sb_printf(&from, "v->%s", name);
        sb_printf(&to, "to->%s", name);
        gen_plain_value(o, f->type, from.data, to.data, "    ", 0);
    }
    sb_put(o, "}\n\n");
}

// What the program's functions of them are made of: the structs that hold objects, then the classes
static decl_list plain_shown(const program *prog)
{
    decl_list all = {0};
    for (int i = 0; i < prog->plains.count; i++) {
        const decl *d = prog->plains.items[i]->plain_of;
        if (plain_shows(d)) vec_push(all, d);
    }
    for (int i = 0; prog->plains.count && i < prog->shared_structs.count; i++) {
        if (plain_shows(prog->shared_structs.items[i])) vec_push(all, prog->shared_structs.items[i]);
    }
    return all;
}

// Where the byte `offset` of `d`'s plain value is in the match (purr_plain_at_<type>), or NULL: for a dev build's inspector,
// which changes one number, bool or entity of it (purr_inspect_writable). In an object of `stores`, those in use, that object's
// own, which every place that has it shows; none where there's no object, or not the writer's to change, and in a list or a map,
// which it doesn't look in
static void gen_plain_at_head(sb *o, const decl *d)
{
    const char *name = type_cname(d);
    sb_printf(o, "PURR_HELPER uint8_t *purr_plain_at_%s(purr_store *stores, %s %sv, const uint32_t offset)", name, name, d->is_object ? "" : "*");
}

static void gen_plain_at(sb *o, const decl *d)
{
    const decl *plain = d->is_object ? plain_decl(d->value_of) : d->plain;
    const char *name = type_cname(d), *pname = type_cname(plain);
    gen_plain_at_head(o, d);
    sb_put(o, "\n{\n    (void)stores;\n    (void)v;\n    (void)offset;\n");
    if (d->is_object) sb_printf(o, "    if (!purr_objects_writes(&stores[%du], &purr_objects_desc_%s, v.id)) return NULL;\n", d->shared_index, name);
    for (int i = 0; i < d->fields.count; i++) {
        const type t = d->fields.items[i].type;
        const char *f = field_cname(&d->fields.items[i]);
        const bool differs = plain_differs(t);
        if (plain_leaves(d, i)) continue;
        if (differs && (t.decl->is_box || t.kind != TY_STRUCT)) continue;
        sb_printf(o, "    if (offset - (uint32_t)offsetof(%s, %s) < (uint32_t)sizeof(((%s *)0)->%s)) {\n        const uint32_t in = offset - (uint32_t)offsetof(%s, %s);\n",
                  pname, f, pname, f, pname, f);
        if (d->is_object) sb_printf(o, "        %s *const at = purr_smut_%s_%s(&stores[%du], v);\n", shared_column_type(t), name, f, d->shared_index);
        else sb_printf(o, "        %s *const at = &v->%s;\n", elem_ctype(t), f);
        if (differs) sb_printf(o, "        return at ? purr_plain_at_%s(stores, %sat, in) : NULL;\n    }\n", type_cname(t.decl), t.decl->is_object ? "*" : "");
        else sb_put(o, "        return at ? (uint8_t *)at + in : NULL;\n    }\n");
    }
    sb_put(o, "    return NULL;\n}\n\n");
}

static void gen_plain_ats(gen *g)
{
    const decl_list all = plain_shown(g->prog);
    for (int i = 0; i < all.count; i++) {
        gen_plain_at_head(&g->c, all.items[i]);
        sb_put(&g->c, ";\n");
    }
    for (int i = 0; i < all.count; i++) gen_plain_at(&g->c, all.items[i]);
}

static void gen_plain_heads(gen *g)
{
    const decl_list all = plain_shown(g->prog);
    for (int i = 0; i < all.count; i++) {
        gen_plain_show_head(&g->c, all.items[i]);
        sb_put(&g->c, ";\n");
    }
}

static void gen_plain_shows(gen *g)
{
    const decl_list all = plain_shown(g->prog);
    for (int i = 0; i < all.count; i++) gen_plain_show(g, all.items[i]);
}
