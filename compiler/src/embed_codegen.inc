// What a game gives purr/embed.h (codegen_options.embed, purrc --embed):
// purr_game_embed (purr/embed_game.h), in the .c alone, so a game built for
// another program is the same game, by its hash, as one built otherwise.

// Whether a local field of this type is one another program gives a value: one of that program's own objects
// (UnityEngine.Mesh, UnityEngine.Material, UnityEngine.AudioClip).
static bool embed_given(const type t)
{
    return t.kind == TY_UNITY_MESH || t.kind == TY_UNITY_MATERIAL || t.kind == TY_UNITY_CLIP;
}

// What another language reads and writes a value as (purr_embed_shape): one for each type the schema's fields have, and
// before it those of what it holds.
typedef struct embed_shape {
    type of;
    int item, value;
} embed_shape;
typedef VEC(embed_shape) embed_shapes;

// Its place in the table, where it's put if it isn't there
static int embed_shape_of(embed_shapes *all, type t)
{
    t = layout_plain(t);
    for (int i = 0; i < all->count; i++) {
        if (all->items[i].of.kind == t.kind && all->items[i].of.decl == t.decl) return i;
    }
    embed_shape s = {t, -1, -1};
    const type *held[2];
    const int holds = type_shape_holds(t, held);
    if (holds > 0) s.item = embed_shape_of(all, *held[0]);
    if (holds > 1) s.value = embed_shape_of(all, *held[1]);
    vec_push(*all, s);
    return all->count - 1;
}

static void gen_embed_shapes(sb *o, const embed_shapes *all, const layout_decls *types, const layout_decls *enums)
{
    sb_put(o, "static const purr_embed_shape purr_embed_shapes[] = {\n");
    for (int i = 0; i < all->count; i++) {
        const embed_shape *s = &all->items[i];
        const type t = s->of;
        const int ref = t.kind == TY_STRUCT ? layout_index(types, t.decl) : t.kind == TY_ENUM ? layout_index(enums, t.decl) : -1;
        sb_printf(o, "    {\"%s\", (uint32_t)sizeof(%s), %d, %d, %d, %d, %d, %d},\n", layout_name(t), elem_ctype(t),
                  t.kind == TY_ARRAY || plain_is_one(t) ? t.decl->array_length : 0, ref, s->item, s->value, type_shape(t), type_shape_dim(t));
    }
    sb_put(o, "};\n");
}

typedef VEC(type) embed_types;
static embed_types embed_work_field_types(const program *prog);

// The table of them (purr_shapes) of the layout's types and, for another program, of `extras` and the workers', which the
// schema numbers after them. `g->shape_table` is how C writes it, for the embed's and the inspector's.
static void gen_shapes(gen *g, const layout_decls *extras)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const layout_decls types = layout_types(prog), enums = layout_enums(prog);
    embed_shapes shapes = {0};
    VEC(int) fields = {0};
    for (int i = 0; i < types.count + (extras ? extras->count : 0); i++) {
        const decl *type = i < types.count ? types.items[i] : extras->items[i - types.count], *d = plain_decl(type);
        if (type->is_shared) continue; // (What its objects have is a type of its own there, and none of another program's)
        for (int k = 0; k < d->fields.count; k++) vec_push(fields, embed_shape_of(&shapes, d->fields.items[k].type));
    }
    const embed_types worked = extras ? embed_work_field_types(prog) : (embed_types){0};
    for (int i = 0; i < worked.count; i++) vec_push(fields, embed_shape_of(&shapes, worked.items[i]));
    g->shape_table = "{0, NULL, NULL}";
    if (!fields.count) return;
    gen_embed_shapes(o, &shapes, &types, &enums);
    sb_put(o, "static const uint16_t purr_embed_field_shapes[] = {");
    for (int i = 0; i < fields.count; i++) sb_printf(o, "%s%d,", i % 24 ? " " : "\n    ", fields.items[i]);
    sb_put(o, "\n};\n");
    sb table = {0};
    sb_printf(&table, "{%d, purr_embed_shapes, purr_embed_field_shapes}", shapes.count);
    g->shape_table = table.data;
}

// The front end the game came through, whose words the host refuses a Session call in: the first of its files' that has
// one (purr/embed_game.h's purr_front, which has diag_host's order)
static diag_host embed_front(void)
{
    diag_host front = DIAG_HOST_PURR;
    for (int i = 0; i < diag_source_count() && !front; i++) front = diag_host_of((loc){.file = i, .line = 1});
    return front;
}

// A list whose elements hold nothing in a heap: bytes another program's command can give as they are.
static bool embed_list_plain(const decl *list)
{
    return !type_has_text(list_elem(list));
}

// A value of `t` at `lvalue` (C) made the packet's: its text, lists, maps, sets and grids, wherever they are in it,
// the packet's handles of them (each list, map, set and grid packed by the packers below, which do the same for what
// they hold). `out` is the packet being written.
static void embed_fix_value(sb *o, const type t, const char *lvalue, const char *indent)
{
    if (!type_has_text(t)) return;
    switch (t.kind) {
    case TY_STRING:
        sb_printf(o, "%s{\n%s    const purr_str s = purr_text_view(%s);\n%s    %s.at = s.bytes > 0 ? purr_packet_text(out, s.ptr, (uint32_t)s.bytes) : 0u;\n%s}\n",
                  indent, indent, lvalue, indent, lvalue, indent);
        break;
    case TY_LIST:
        sb_printf(o, "%s%s.at = purr_embed_list%d(%s, out);\n", indent, lvalue, t.decl->index, lvalue);
        break;
    case TY_MAP:
    case TY_SET:
        // A map's value keeps lists and counts: the packet's handle is its first word, the rest zero
        sb_printf(o, "%s{\n%s    const uint32_t h = purr_embed_map%d(%s, out);\n%s    memset(&%s, 0, sizeof %s);\n"
                     "%s    memcpy(&%s, &h, sizeof h);\n%s}\n",
                  indent, indent, t.decl->index, lvalue, indent, lvalue, lvalue, indent, lvalue, indent);
        break;
    case TY_GRID:
        sb_printf(o, "%s%s.at = purr_embed_%s(%s, out);\n", indent, lvalue, grid_shape_name(t.decl), lvalue);
        break;
    case TY_STRUCT:
        sb_printf(o, "%spurr_embed_fix_%s(&%s, out);\n", indent, type_cname(t.decl), lvalue);
        break;
    case TY_ARRAY: { // Each element, as a field of its type would be
        sb inner = {0}, element = {0};
        sb_printf(&inner, "%s    ", indent);
        sb_printf(&element, "%s.at[purr_e%d]", lvalue, (int)strlen(indent));
        sb_printf(o, "%sfor (int32_t purr_e%d = 0; purr_e%d < %d; purr_e%d++) {\n", indent, (int)strlen(indent),
                  (int)strlen(indent), t.decl->array_length, (int)strlen(indent));
        embed_fix_value(o, t.decl->fields.items[0].type, element.data, inner.data);
        sb_printf(o, "%s}\n", indent);
        break;
    }
    default:
        // An array or what else keeps text: zeroed, as the packet can't say it
        sb_printf(o, "%smemset(&%s, 0, sizeof %s);\n", indent, lvalue, lvalue);
        break;
    }
}

// Turns `d`'s heap fields in `v` (a pointer to its value, as C) into the packet's handles for them.
static void gen_embed_fix(gen *g, const decl *d)
{
    if (d->is_shared || d->plain) return;
    sb *o = &g->c;
    path_list paths = {0};
    text_paths(d, "", &paths);
    bool any = false;
    for (int i = 0; i < paths.count; i++) {
        if (!paths.items[i].shared) { any = true; break; }
    }
    if (!any) return;
    const char *name = type_cname(d);
    sb_printf(o, "PURR_HELPER void purr_embed_fix_%s(%s *v, purr_packet *out)\n{\n    (void)v;\n    (void)out;\n", name, name);
    for (int i = 0; i < paths.count; i++) {
        const heap_path *hp = &paths.items[i];
        if (hp->shared) continue;
        const type t = hp->list ? (type){TY_LIST, (decl *)hp->list}
                     : hp->map ? (type){hp->map->is_set ? TY_SET : TY_MAP, (decl *)hp->map}
                     : hp->grid ? (type){TY_GRID, (decl *)hp->grid}
                     : hp->array ? (type){TY_ARRAY, (decl *)hp->array}
                     : (type){TY_STRING, NULL};
        sb lvalue = {0};
        sb_printf(&lvalue, "v->%s", hp->path);
        embed_fix_value(o, t, lvalue.data, "    ");
    }
    sb_put(o, "}\n\n");
}

// Whether a value of `d` has something the packet says in another way than its bytes do
static bool embed_has_fix(const decl *d)
{
    if (d->is_shared) return false;
    if (d->plain) return true;
    path_list paths = {0};
    text_paths(d, "", &paths);
    for (int i = 0; i < paths.count; i++) {
        if (!paths.items[i].shared) return true;
    }
    return false;
}

// A value of `d` as the packet has it: its type in C...
static const char *embed_ctype(const decl *d) { return type_cname(plain_decl(d)); }

// ...and the code's `value` made one, the packet `out`: the name it's in then
static const char *gen_embed_made(sb *o, const decl *d, const char *indent)
{
    if (d->plain) {
        sb_printf(o, "%s%s plain;\n%spurr_plain_show_%s(&value, &plain, out);\n", indent, embed_ctype(d), indent, type_cname(plain_owner(d)));
        return "plain";
    }
    if (embed_has_fix(d)) sb_printf(o, "%spurr_embed_fix_%s(&value, out);\n", indent, type_cname(d));
    gen_glide_fields(o, d, "value", false, indent);
    return "value";
}

// The packers: each list, map, set and grid type's value into the packet's STRINGS, as purr/embed_game.h lays it out,
// what it holds made the packet's too (embed_fix_value): what a field of it holds there, 0 for empty. Their memory is
// the scratch area's, under the caller's mark.
static void gen_embed_packers(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const layout_decls types = layout_types(prog);
    sb_put(o, "// Lists, maps, sets and grids into a view packet's STRINGS (purr/embed_game.h)\n");
    for (int i = 0; i < prog->lists.count; i++) {
        sb_printf(o, "PURR_HELPER %s purr_embed_list%d(purr_list l, purr_packet *out);\n", packed_ctype(prog->lists.items[i]), prog->lists.items[i]->index);
    }
    for (int i = 0; i < prog->maps.count; i++) {
        sb_printf(o, "PURR_HELPER %s purr_embed_map%d(purr_map m, purr_packet *out);\n", packed_ctype(prog->maps.items[i]), prog->maps.items[i]->index);
    }
    for (int i = 0; i < prog->grids.count; i++) {
        sb_printf(o, "PURR_HELPER uint32_t purr_embed_%s(purr_grid g, purr_packet *out);\n", grid_shape_name(prog->grids.items[i]));
    }
    // ...and the fixes of the types they hold, the layout's, the events' and the commands'
    layout_decls fixed = {0};
    for (int i = 0; i < types.count; i++) vec_push(fixed, types.items[i]);
    for (int i = 0; i < prog->events.count; i++) vec_push(fixed, prog->events.items[i]);
    for (int i = 0; i < fixed.count; i++) {
        if (!embed_has_fix(fixed.items[i]) || fixed.items[i]->plain) continue;
        bool seen = false;
        for (int k = 0; k < i; k++) seen |= fixed.items[k] == fixed.items[i];
        if (seen) continue;
        sb_printf(o, "PURR_HELPER void purr_embed_fix_%s(%s *v, purr_packet *out);\n", type_cname(fixed.items[i]),
                  type_cname(fixed.items[i]));
    }
    gen_plain_heads(g);
    sb_put(o, "\n");
    for (int i = 0; i < fixed.count; i++) {
        bool seen = false;
        for (int k = 0; k < i; k++) seen |= fixed.items[k] == fixed.items[i];
        if (!seen) gen_embed_fix(g, fixed.items[i]);
    }
    gen_plain_shows(g);
    // A list: its elements side by side
    for (int i = 0; i < prog->lists.count; i++) {
        const decl *list = prog->lists.items[i];
        const type element = list_elem(list);
        const char *c = elem_ctype(element);
        if (plain_differs(element) && list->plain_made) {
            const char *pc = elem_ctype(plain_type(element));
            const char *const counts = "    const int32_t count = purr_list_count(l);\n";
            sb none = {0};
            sb_printf(&none, "count <= 0 || (uint64_t)count * sizeof(%s) > UINT32_MAX / 4u", pc);
            gen_hold(o, list, counts, none.data);
            sb_printf(o, "    uint8_t *items = purr_scratch_memory((size_t)count * sizeof(%s));\n"
                         "    for (int32_t i = 0; i < count; i++) {\n"
                         "        %s e;\n        const void *at = purr_list_at(l, i, (uint32_t)sizeof e);\n"
                         "        if (at) memcpy(&e, at, sizeof e);\n        else memset(&e, 0, sizeof e);\n"
                         "        %s p;\n        memset(&p, 0, sizeof p);\n",
                      pc, c, pc);
            gen_plain_value(o, element, "e", "p", "        ", 0);
            sb_put(o, "        memcpy(items + (size_t)i * sizeof p, &p, sizeof p);\n    }\n");
            sb size = {0};
            sb_printf(&size, "(uint32_t)((size_t)count * sizeof(%s))", pc);
            gen_held(o, list, counts, none.data, "items", size.data);
            continue;
        }
        sb_printf(o, "PURR_HELPER %s purr_embed_list%d(purr_list l, purr_packet *out)\n{\n", packed_ctype(list), list->index);
        if (plain_differs(element)) { // Nothing another program is given has one
            sb_put(o, "    (void)l;\n    (void)out;\n    return 0u;\n}\n\n");
            continue;
        }
        if (!type_has_text(element)) {
            sb_printf(o, "    return purr_packet_list(out, l, (uint32_t)sizeof(%s));\n}\n\n", c);
            continue;
        }
        sb_printf(o, "    const int32_t count = purr_list_count(l);\n"
                     "    if (count <= 0 || (uint64_t)count * sizeof(%s) > UINT32_MAX / 4u) return 0u;\n"
                     "    uint8_t *items = purr_scratch_memory((size_t)count * sizeof(%s));\n"
                     "    for (int32_t i = 0; i < count; i++) {\n"
                     "        %s e;\n        const void *at = purr_list_at(l, i, (uint32_t)sizeof e);\n"
                     "        if (at) memcpy(&e, at, sizeof e);\n        else memset(&e, 0, sizeof e);\n",
                  c, c, c);
        embed_fix_value(o, element, "e", "        ");
        sb_printf(o, "        memcpy(items + (size_t)i * sizeof e, &e, sizeof e);\n    }\n"
                     "    return purr_packet_text(out, items, (uint32_t)((size_t)count * sizeof(%s)));\n}\n\n", c);
    }
    // A map: its count, 0, its keys side by side (to 8 bytes), then its values side by side, in insertion order; a set
    // its keys alone
    for (int i = 0; i < prog->maps.count; i++) {
        const decl *m = prog->maps.items[i];
        const bool set = m->is_set;
        const type key = m->fields.items[0].type;
        const type value = set ? (type){TY_VOID, NULL} : m->fields.items[1].type;
        if ((plain_differs(key) || plain_differs(value)) && !m->plain_made) {
            sb_printf(o, "PURR_HELPER %s purr_embed_map%d(purr_map m, purr_packet *out)\n{\n    (void)m;\n    (void)out;\n    return 0u;\n}\n\n", packed_ctype(m), m->index);
            continue;
        }
        const char *kc = elem_ctype(plain_type(key)), *vc = set ? "uint8_t" : elem_ctype(plain_type(value));
        sb values = {0}, kept = {0};
        if (set) {
            sb_put(&values, "0u");
            sb_put(&kept, "0u");
        } else {
            sb_printf(&values, "(uint64_t)count * sizeof(%s)", vc);
            sb_printf(&kept, "(uint64_t)n * sizeof(%s)", vc);
        }
        sb counts = {0};
        sb_printf(&counts, "    const int32_t count = purr_map_count(m);\n"
                           "    const uint64_t keys = ((uint64_t)count * sizeof(%s) + 7u) & ~7ull;\n"
                           "    const uint64_t values = %s;\n", kc, values.data);
        const char *const none = "count <= 0 || 8u + keys + values > UINT32_MAX / 4u";
        gen_hold(o, m, counts.data, none);
        sb_printf(o, "    uint8_t *blob = purr_scratch_memory((size_t)(8u + keys + values));\n"
                     "    memset(blob, 0, (size_t)(8u + keys + values));\n"
                     "    int64_t order = 0;\n    int32_t next = 0, n = 0;\n"
                     "    for (int32_t i; n < count && (i = purr_map_next(m, &purr_map%d_kind, &order, &next)) >= 0; n++) {\n"
                     "        const purr_map%d_entry *entry = purr_map_entry(m, i, &purr_map%d_kind);\n",
                  m->index, m->index, m->index);
        if (plain_differs(key)) {
            sb_printf(o, "        %s k;\n        memset(&k, 0, sizeof k);\n", kc);
            gen_plain_value(o, key, "entry->key", "k", "        ", 0);
        } else {
            sb_printf(o, "        %s k = entry->%s;\n", kc, field_cname(&m->fields.items[0]));
            embed_fix_value(o, key, "k", "        ");
        }
        sb_put(o, "        memcpy(blob + 8u + (size_t)n * sizeof k, &k, sizeof k);\n");
        if (!set) {
            sb held = {0};
            sb_printf(&held, "entry->%s", field_cname(&m->fields.items[1]));
            if (plain_differs(value)) {
                sb_printf(o, "        %s v;\n        memset(&v, 0, sizeof v);\n", vc);
                gen_plain_value(o, value, held.data, "v", "        ", 0);
            } else {
                sb_printf(o, "        %s v = %s;\n", vc, held.data);
                embed_fix_value(o, value, "v", "        ");
            }
            sb_put(o, "        memcpy(blob + 8u + keys + (size_t)n * sizeof v, &v, sizeof v);\n");
        }
        sb_put(o, "    }\n    const uint32_t head[2] = {(uint32_t)n, 0u};\n    memcpy(blob, head, sizeof head);\n");
        sb size = {0};
        sb_printf(&size, "(uint32_t)(8u + keys + %s)", kept.data);
        gen_held(o, m, counts.data, none, "blob", size.data);
    }
    // A grid: its cells' size, dimensions, chunk shifts and size (0 where open), and each chunk it has: its position,
    // then its cells (to 8 bytes)
    for (int i = 0; i < prog->grids.count; i++) {
        const decl *grid = prog->grids.items[i];
        const char *shape = grid_shape_name(grid);
        sb_printf(o, "PURR_HELPER uint32_t purr_embed_%s(purr_grid g, purr_packet *out)\n{\n", shape);
        if (type_has_text(grid->fields.items[0].type)) {
            sb_put(o, "    (void)g;\n    (void)out;\n    return 0u; // Cells that hold text: not in the packet\n}\n\n");
            continue;
        }
        sb_printf(o, "    const purr_grid_shape *s = &%s;\n    const purr_grid_dir *d = purr_grid_dir_of(g);\n"
                     "    if (!d) return 0u;\n"
                     "    const uint32_t cells = purr_grid_chunk_bytes(s), each = 16u + ((cells + 7u) & ~7u);\n"
                     "    const uint64_t size = 48u + (uint64_t)d->records * each;\n"
                     "    if (size > UINT32_MAX / 4u) return 0u;\n"
                     "    uint8_t *blob = purr_scratch_memory((size_t)size);\n    memset(blob, 0, (size_t)size);\n"
                     "    const int32_t head[12] = {(int32_t)s->dims, (int32_t)s->cell, (int32_t)s->shift[0], (int32_t)s->shift[1],\n"
                     "                              (int32_t)s->shift[2], d->size[0], d->size[1], d->size[2], (int32_t)d->records, 0, 0, 0};\n"
                     "    memcpy(blob, head, sizeof head);\n"
                     "    const purr_heap *heap = purr_heap_read(purr_handle_where(g.at));\n"
                     "    const purr_grid_record *records = purr_grid_records(d);\n"
                     "    for (uint32_t r = 0; r < d->records; r++) {\n"
                     "        uint8_t *at = blob + 48u + (size_t)r * each;\n"
                     "        memcpy(at, records[r].chunk, sizeof records[r].chunk);\n"
                     "        memcpy(at + 16u, purr_grid_chunk_at(heap, records[r].block), cells);\n    }\n"
                     "    return purr_packet_text(out, blob, (uint32_t)size);\n}\n\n",
                  shape);
    }
}

// Whether any of the match's archetypes keeps component `c`.
static bool embed_component_kept(const gen *g, const int c)
{
    for (int a = 0; a < g->prog->archetypes.count; a++) {
        if (!arch_local(g, a) && arch_stores(g, a, c)) return true;
    }
    return false;
}

// Component `c`'s local placement, which this machine's local entities keep it as (the checker's component_placement:
// a component of its own in the layout, of the same value), where any local archetype keeps it: its index among the
// components, or -1
static int embed_placement(const gen *g, const int c)
{
    const decl *d = g->prog->components.items[c];
    if (d->placement_of || !d->local_placement) return -1;
    const int p = d->local_placement->index;
    for (int a = 0; a < g->prog->archetypes.count; a++) {
        if (arch_local(g, a) && arch_stores(g, a, p)) return p;
    }
    return -1;
}

// Whether the packet carries component `c`: the match's entities keep it, or this machine's local entities do
static bool embed_component_carried(const gen *g, const int c)
{
    return embed_component_kept(g, c) || embed_placement(g, c) >= 0;
}

// Whether the schema lists component `c` as one: every match component the game declares, whether or not an
// entity has it yet, as an editor can give it to one (a Unity prefab's PurrEntity), which then has it; and one only
// local entities have. The language's own that the game names (Transform, Owner) are the same: C# written of the
// schema has a component whatever a scene's objects hold
static bool embed_component_listed(const gen *g, const int c)
{
    const decl *d = g->prog->components.items[c];
    return embed_component_carried(g, c) || (!d->is_local && !d->placement_of && (d->builtin || d->unit));
}

// Whether the packet may carry local archetype `a`'s entities: it keeps a component's local placement, which another
// program shows local entities by (purr_packet.shown_local, by the component's own type)
static bool embed_local_archetype(const gen *g, const int a)
{
    if (!arch_local(g, a)) return false;
    for (int c = 0; c < g->prog->components.count; c++) {
        const decl *d = g->prog->components.items[c];
        if (d->placement_of && arch_stores(g, a, c)) return true;
    }
    return false;
}

// Whether the packet shows any local entity: the game's local archetypes keep a placed component
static bool embed_any_local(const gen *g)
{
    for (int a = 0; a < g->prog->archetypes.count; a++) {
        if (embed_local_archetype(g, a)) return true;
    }
    return false;
}

// The test of whether the packet shows local archetype `a`'s entities, as C: any of its placed components the other
// program shows local entities by. With `row`, the row `i`'s, its sparse components where it has them; else the
// archetype's, for any row (a sparse one counting as had)
static void embed_local_shown(gen *g, sb *o, const int a, const bool row)
{
    const program *prog = g->prog;
    const layout_decls types = layout_types(prog);
    int said = 0;
    for (int c = 0; c < prog->components.count; c++) {
        const decl *d = prog->components.items[c];
        if (!d->placement_of || !arch_stores(g, a, c)) continue;
        const int type = layout_index(&types, d->placement_of);
        if (type < 0) continue;
        if (row && comp_sparse(g, c)) {
            sb_printf(o, "%s(%s && purr_packet_shows_local(out, %du))", said++ ? " || " : "", presence_cell(g, "l", a, c, "i", false), type);
        } else {
            sb_printf(o, "%spurr_packet_shows_local(out, %du)", said++ ? " || " : "", type);
        }
    }
    if (!said) sb_put(o, "false");
}

// This machine's local entities the other program shows (purr_packet.shown_local) into the packet's entities, after
// the match's: each flagged local, with its own place map (purr_packet_local_place). Its parents once they all have
// their places. `indent` the code's.
static void gen_embed_local_entities(gen *g, const char *indent)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    if (!embed_any_local(g)) return;
    sb_printf(o, "%s// This machine's local entities the other program shows: theirs is the local world's namespace\n"
                 "%sconst uint32_t local_from = n;\n%s(void)local_from;\n", indent, indent, indent);
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (!embed_local_archetype(g, a)) continue;
        bool sparse = false;
        for (int c = 0; c < prog->components.count; c++) {
            sparse |= prog->components.items[c]->placement_of && arch_stores(g, a, c) && comp_sparse(g, c);
        }
        sb_printf(o, "%sif (purr_lshow%d) {\n%s    for (uint32_t i = 0; i < l->%s.count; i++) {\n", indent, a, indent, arch_name(g, a));
        sb_printf(o, "%s        if (purr_row_gone(%s)) continue;\n", indent, arch_cell(g, "l", a, 0, "purr_entity", "i", false));
        sb_printf(o, "%s        const purr_entity e = *%s;\n", indent, arch_cell(g, "l", a, 0, "purr_entity", "i", false));
        // Shown by a component it has, or by the prefab it's the root of (the prefab is said either way, for the
        // other program's rules to go by)
        if (local_prefab_roots(g)) sb_printf(o, "%s        const uint32_t prefab = purr_prefab_of(l, e);\n", indent);
        sb_printf(o, "%s        if (!(", indent);
        if (sparse) embed_local_shown(g, o, a, true);
        else sb_printf(o, "purr_lcomp%d", a);
        if (local_prefab_roots(g)) sb_put(o, " || purr_packet_shows_local_prefab(out, prefab)");
        sb_put(o, ")) continue;\n");
        sb_printf(o, "%s        const uint32_t row[8] = {(uint32_t)e.birth, (uint32_t)(e.birth >> 32), (uint32_t)e.lineage, (uint32_t)(e.lineage >> 32),\n"
                     "%s                                 PURR_PACKET_LOCAL_ENTITY, %s, PURR_PACKET_NONE, 0u};\n"
                     "%s        memcpy(purr_packet_grow(out, PURR_PACKET_ENTITY, false), row, sizeof row);\n"
                     "%s        purr_packet_local_place(out, e, n);\n%s        n++;\n%s    }\n%s}\n",
                  indent, indent, local_prefab_roots(g) ? "prefab" : "PURR_PACKET_NONE", indent, indent, indent, indent, indent);
    }
    if (prog->hierarchy[1]) { // Parents, of the local world's, now every shown one has its place
        sb_printf(o, "%sfor (uint32_t k = local_from; k < n; k++) {\n"
                     "%s    uint32_t row[8];\n%s    uint8_t *at = out->bytes + PURR_PACKET_HEADER + (size_t)k * PURR_PACKET_ENTITY;\n"
                     "%s    memcpy(row, at, sizeof row);\n"
                     "%s    const purr_entity parent = purr_local_parent_of(l, (purr_entity){(uint64_t)row[0] | (uint64_t)row[1] << 32, (uint64_t)row[2] | (uint64_t)row[3] << 32});\n"
                     "%s    row[6] = purr_packet_find_local(out, parent);\n%s    memcpy(at, row, sizeof row);\n%s}\n",
                  indent, indent, indent, indent, indent, indent, indent, indent);
    }
}

// Whether each local archetype's entities are shown, for gen_embed_local_entities and gen_embed_local_rows: by a
// component of theirs (purr_lcomp), or, where local code makes prefabs, any of them may be by its prefab
static void gen_embed_local_shows(gen *g, const char *indent)
{
    sb *o = &g->c;
    for (int a = 0; a < g->prog->archetypes.count; a++) {
        if (!embed_local_archetype(g, a)) continue;
        sb_printf(o, "%sconst bool purr_lcomp%d = ", indent, a);
        embed_local_shown(g, o, a, false);
        sb_printf(o, ";\n%sconst bool purr_lshow%d = purr_lcomp%d%s;\n%s(void)purr_lcomp%d;\n%s(void)purr_lshow%d;\n", indent, a, a,
                  local_prefab_roots(g) ? " || out->shown_local_prefabs != NULL" : "", indent, a, indent, a);
    }
    // ...and together, in the archetypes' order, for the components' functions (gen_embed_component_functions)
    sb_printf(o, "%sconst bool purr_ls[] = {", indent);
    int said = 0;
    for (int a = 0; a < g->prog->archetypes.count; a++) {
        if (embed_local_archetype(g, a)) sb_printf(o, "%spurr_lshow%d", said++ ? ", " : "", a);
    }
    sb_put(o, "};\n");
}

// For each row of a shown local entity with placement `p` (a component's on local entities): `body`, with `e` the
// entity, `place` its place among the packet's, and PURR_EMBED_ROW its value
static void gen_embed_local_rows(gen *g, const int p, const char *body)
{
    sb *o = &g->c;
    for (int a = 0; a < g->prog->archetypes.count; a++) {
        if (!embed_local_archetype(g, a) || !arch_stores(g, a, p)) continue;
        sb_printf(o, "        if (purr_lshow%d) for (uint32_t i = 0; i < l->%s.count; i++) {\n", a, arch_name(g, a));
        sb_printf(o, "            if (purr_row_gone(%s)) continue;\n", arch_cell(g, "l", a, 0, "purr_entity", "i", false));
        if (comp_sparse(g, p)) sb_printf(o, "            if (!%s) continue;\n", presence_cell(g, "l", a, p, "i", false));
        sb_printf(o, "            const purr_entity e = *%s;\n"
                     "            const uint32_t place = purr_packet_find_local(out, e);\n"
                     "            if (place == PURR_PACKET_NONE) continue; // Not shown\n",
                  arch_cell(g, "l", a, 0, "purr_entity", "i", false));
        sb_printf(o, "#define PURR_EMBED_ROW purr_row_%s(&l->%s, %s, %d, i)\n", type_cname(g->prog->components.items[p]), arch_name(g, a),
                  arch_columns(g, a), arch_column(g, a, p));
        sb_put(o, body);
        sb_put(o, "#undef PURR_EMBED_ROW\n        }\n");
    }
}

// For each of the match's rows that have component `c`: `body`, with `e` the
// entity and `i` the row of archetype `a`.
// In a sharded game, for each world the frame draws (purr_frame_shards), with
// `w`, `previous` and `alpha` that world's, what it draws of its rows
static void gen_embed_worlds_begin(gen *g)
{
    if (!sharded(g)) return;
    sb_put(&g->c, "        for (int32_t purr_k = -1; purr_k < (int32_t)purr_view_more_count; purr_k++) {\n"
                  "        const purr_view_worlds *purr_v = purr_view_of(purr_k);\n"
                  "        if (!purr_v->current) continue;\n"
                  "        purr_view_switch(purr_k, (purr_local *)(uintptr_t)l);\n"
                  "        const purr_world *w = purr_v->current;\n        const purr_world *previous = purr_v->previous;\n"
                  "        const float alpha = purr_k < 0 ? home_alpha : purr_v->alpha;\n"
                  "        (void)previous;\n        (void)alpha;\n");
    if (g->prog->plains.count) sb_put(&g->c, "        purr_stores_use((purr_store *)(uintptr_t)w->purr_stores);\n");
    if (g->prog->plains.count && predicts_near(g) && confirms_objects(g)) {
        sb_put(&g->c, "        purr_stores_use_confirmed(purr_v->verified ? ((const purr_world *)purr_v->verified)->purr_stores : w->purr_stores);\n");
    }
    gen_gliding_stores(g, "        ", "purr_there", "w", "previous", "alpha", predicts_near(g) ? "purr_v->verified" : NULL,
                       "purr_v->verified_previous", "purr_v->verified_alpha");
    if (predicts_near(g)) {
        sb_put(&g->c, "        purr_far_verified = purr_v->verified;\n        purr_far_vprev = purr_v->verified ? purr_v->verified_previous : NULL;\n"
                      "        purr_far_valpha = purr_v->verified ? purr_v->verified_alpha : 1.0f;\n");
    }
}

static void gen_embed_worlds_end(gen *g)
{
    if (!sharded(g)) return;
    if (g->prog->objects_glide) sb_put(&g->c, "        purr_gliding_end(&purr_there);\n");
    sb_put(&g->c, "        }\n        purr_view_switch(-1, (purr_local *)(uintptr_t)l);\n");
    if (predicts_near(g)) sb_put(&g->c, "        purr_far_verified = out->far_world; purr_far_vprev = out->far_previous; purr_far_valpha = out->far_alpha;\n");
}

// A sharded game's packet has a loop for each archetype, and this many archetypes a function: a loop for each, all in one
// function, is what a big game's packet was, and clang's passes over a function's loops take time by the loops times the
// function's size: 13,600 loops in a game of 350 types were 218 s in LICM alone, of that file's 256 s at -O2. So the
// loops are in runs of this many, a function a run, never inlined: each stays small however many archetypes the game
// has, and the cut (plumbing_split.inc) gives them to different files, which compile at once. Every other game's has one
// loop a component, over the tables that have rows (gen_embed_tables).
#define EMBED_RUN 16

// How many of the match's archetypes keep component `c`
static int embed_arch_count(const gen *g, const int c)
{
    int n = 0;
    for (int a = 0; a < g->prog->archetypes.count; a++) n += !arch_local(g, a) && arch_stores(g, a, c);
    return n;
}

// Where `purr_live` has the match's tables that have rows, after how many entities each archetype gave the packet and
// where its first is: how many there are, and then each one's archetype (gen_embed_live).
static int embed_live_tables(const gen *g)
{
    return g->prog->archetypes.count * 2;
}

static int embed_live_words(const gen *g)
{
    return g->prog->archetypes.count * 3 + 1;
}

// A loop over the match's tables that have rows, in the archetypes' order, which is the packet's: those that keep
// component `c`, with `purr_col` its first column, or with none (-1) each. Which columns a table has is all one
// archetype's rows differ by from another's, and it is asked once a table: a loop of its own for each was a quarter of a
// big game's C, most of it for components few games' entities have but any may be given (a tag that code sets).
static void gen_embed_tables(gen *g, const int c, const char *indent)
{
    sb *o = &g->c;
    sb_printf(o, "%sfor (uint32_t purr_ai = 0; purr_ai < purr_live[%d]; purr_ai++) {\n"
                 "%s    const uint32_t purr_a = purr_live[%d + purr_ai];\n", indent, embed_live_tables(g), indent, embed_live_tables(g) + 1);
    if (c >= 0) {
        sb_printf(o, "%s    const uint32_t purr_col = purr_comp_col_%s[purr_a];\n"
                     "%s    if (purr_col == UINT16_MAX) continue;\n", indent, type_cname(g->prog->components.items[c]), indent);
    }
    sb_printf(o, "%s    const purr_table *const purr_t = purr_arch_table_c(w, purr_a);\n"
                 "%s    const purr_columns *const purr_cols = purr_arches[purr_a].columns;\n", indent, indent);
}

// Those tables found, once a packet
static void gen_embed_live(gen *g)
{
    sb *o = &g->c;
    sb_printf(o, "    uint32_t *const purr_tables = &purr_live[%d];\n    purr_tables[0] = 0;\n", embed_live_tables(g));
    sb_put(o, "    static const uint16_t purr_match_tables[] = {");
    for (int a = 0; a < g->prog->archetypes.count; a++) {
        if (!arch_local(g, a)) sb_printf(o, "%du,", a);
    }
    sb_put(o, "UINT16_MAX};\n"
              "    for (const uint16_t *purr_a = purr_match_tables; *purr_a != UINT16_MAX; purr_a++) {\n"
              "        if (purr_arch_table_c(w, *purr_a)->count) purr_tables[++purr_tables[0]] = *purr_a;\n    }\n");
}

// Whether a component's rows of the packet may be left as the last packet has them (embed_keeps_rows)
typedef enum embed_keeps { EMBED_KEEPS_NONE, EMBED_KEEPS, EMBED_KEEPS_CORRECTED } embed_keeps;

// Whether blending a value of `d` with itself is the same at any alpha: the language's own blends are (`a + t * (a - a)`,
// and a rotation that's made of length one again), one a game writes may be anything
static bool embed_blends_plainly(const decl *d)
{
    if (d->interpolate) return false;
    if (d->is_shared) return true;
    for (int i = 0; i < d->fields.count; i++) {
        const type t = d->fields.items[i].type;
        if ((t.kind == TY_STRUCT || t.kind == TY_ARRAY) && t.decl && !embed_blends_plainly(t.decl)) return false;
    }
    return true;
}

// Whether a component's section is left as the last packet has it or written whole (purr_packet_section_kept): a sparse
// one's, whose rows are found by going through every entity that may have it, and one with no fields.
//
// How another's rows of the packet may be the last one's (gen_embed_rows): not by their pages alone, as text and
// lists are the packet's own handles, a blend of the game's own is of anything, and a local field is this machine's;
// or they may; or they may, but for those a correction is being eased out of.
static bool embed_keeps_whole(const gen *g, const int c, const bool corrects)
{
    const decl *d = g->prog->components.items[c];
    return !sharded(g) && (comp_sparse(g, c) || comp_lanes(d) <= 0) && !corrects && !embed_has_fix(d) && (d->is_local || !decl_blends(d));
}

static embed_keeps embed_keeps_rows(const gen *g, const int c, const bool corrects)
{
    const decl *d = g->prog->components.items[c];
    if (sharded(g) || comp_sparse(g, c) || comp_lanes(d) <= 0 || embed_has_fix(d)) return EMBED_KEEPS_NONE;
    if (!d->is_local && decl_blends(d) && !embed_blends_plainly(d)) return EMBED_KEEPS_NONE;
    return corrects ? EMBED_KEEPS_CORRECTED : EMBED_KEEPS;
}

// One loop shared by every Transform archetype, including split packet writers.
static bool embed_transform_rows(const gen *g, const int c)
{
    const decl *d = g->prog->components.items[c];
    return d == g->prog->transform && !sharded(g) && !comp_sparse(g, c) && comp_lanes(d) > 0
           && !d->is_local && decl_blends(d) && !d->local_part && !blend_reads_heap(d) && embed_keeps_rows(g, c, false) != EMBED_KEEPS_NONE;
}

static void gen_embed_transform_rows(gen *g, const decl *d)
{
    sb *o = &g->c;
    const char *name = type_cname(d);
    sb_printf(o, "__attribute__((noinline)) static uint32_t purr_embed_transform_rows(const purr_entity *entities, uint32_t from, uint32_t n,\n"
                 "        const uint8_t *const *now, const uint8_t *const *was, float alpha, uint32_t place, uint32_t *rows, uint8_t *values)\n{\n"
                 "    if (!entities) {\n"
                 "        for (uint32_t r = from; r < n; r++) {\n"
                 "            const uint32_t k = r - from;\n"
                 "            %s value = purr_lanes_%s(now, r);\n"
                 "            const %s prior = purr_lanes_%s(was, r);\n"
                 "            %s *v = &value; const %s *before = &prior; const float t = alpha;\n",
              name, name, name, name, name, name);
    // Keep the math in this loop even when the splitter puts purr_blend_Transform in another object.
    const int indent = g->indent;
    g->indent = 3;
    if (d->snapped) sb_put(o, "            if (before->purr_snaps == v->purr_snaps) {\n");
    gen_blend_fields(g, d);
    if (d->snapped) sb_put(o, "            }\n");
    sb_put(o,
                 "            rows[k] = place + k;\n"
                 "            memcpy(values + (size_t)k * sizeof value, &value, sizeof value);\n"
                 "        }\n        return n - from;\n    }\n"
                 "    uint32_t k = 0;\n"
                 "    for (uint32_t r = from; r < n; r++) {\n"
                 "        if (purr_row_gone(&entities[r])) continue;\n");
    sb_printf(o, "        %s value = purr_lanes_%s(now, r);\n"
                 "        const %s prior = purr_lanes_%s(was, r);\n"
                 "        %s *v = &value; const %s *before = &prior; const float t = alpha;\n",
              name, name, name, name, name, name);
    g->indent = 2;
    if (d->snapped) sb_put(o, "        if (before->purr_snaps == v->purr_snaps) {\n");
    gen_blend_fields(g, d);
    if (d->snapped) sb_put(o, "        }\n");
    g->indent = indent;
    sb_put(o,
                 "        rows[k] = place++;\n"
                 "        memcpy(values + (size_t)k++ * sizeof value, &value, sizeof value);\n"
                 "    }\n    return k;\n}\n\n");
}

// For each row that has component `c`: `body`, with `e` the entity, `i` its row, PURR_EMBED_ROW its value and
// PURR_EMBED_PLACE its entity's place among the packet's, and PURR_EMBED_WAS what the tick before's value is found by
// (gen_embed_component_functions). In a sharded game, of the match's archetypes that keep it from the `from`-th to before
// the `to`-th (EMBED_RUN).
//
// A table's rows are gone through a chunk at a time, the component's lanes of the chunk found once (and the tick
// before's lanes of the same chunk, for a component that blends): a row's value is then read where it lies, where
// asking the table for each row's was a call a row and a page looked up a lane. The rows that have a sparse component
// are found by its presence bytes (purr_packet_present). A sharded game's rows are asked of the table one at a time.
//
// The place is counted, not looked up: the packet's entities were written archetype by archetype, each archetype's
// rows in order and its holes skipped (gen_embed_entity_loops), so an archetype's k-th row that isn't a hole is at its
// first place (`purr_live`, after the counts) and k. In a sharded game an archetype's entities come from several
// worlds and some are hidden, so the place is asked of the packet's map.
//
// With `kept`, the rows of a chunk that the packet has already, where they'd go, are passed over (purr_packet_rows_due),
// and the loop is over each run of the others. The values are then of the component's own pages alone.
//
// Without `fills` the rows are only counted: `body` has no value to read, and no lane is found.
static void gen_embed_rows(gen *g, const int c, const char *body, const int from, const int to, const bool fills, const embed_keeps kept)
{
    sb *o = &g->c;
    const int archetypes = g->prog->archetypes.count;
    const decl *d = g->prog->components.items[c];
    const int lanes = comp_lanes(d), lane_room = lanes > 0 ? lanes : 1;
    const bool sparse = comp_sparse(g, c);
    const bool blends = fills && !d->is_local && decl_blends(d);
    const bool prior = blends || (kept != EMBED_KEEPS_NONE && !d->is_local); // The tick before's table is read
    // A run of rows that are where they were a tick ago (purr_packet_rows.paired) is blended in a loop of its own, with
    // no entity looked up and no correction.
    const bool transforms = embed_transform_rows(g, c);
    if (!sharded(g)) {
        gen_embed_tables(g, c, "        ");
        if (prior) sb_put(o, "        const purr_table *const purr_prior = previous ? purr_arch_table_c(previous, purr_a) : NULL;\n");
        sb_printf(o, "        uint32_t purr_place = purr_live[%d + purr_a];\n"
                     "        const uint32_t *const purr_slot_of = out->slot_of_place;\n        const uint32_t purr_slots = out->slot_count;\n"
                     "        (void)purr_slot_of;\n        (void)purr_slots;\n"
                     "        const uint32_t purr_count = purr_t->count, purr_shift = purr_cols->shift, purr_room = 1u << purr_shift;\n", archetypes);
        if (g->prog->visibility_state) sb_put(o, "        purr_visibility_walk purr_vis_walk = {0};\n        (void)purr_vis_walk;\n");
        sb_printf(o, "        for (uint32_t purr_from = 0; purr_from < purr_count; purr_from += purr_room) { // A chunk's rows, its lanes found once\n"
                     "            const uint32_t purr_chunk = purr_from >> purr_shift;\n%s"
                     "            const purr_entity *const purr_ent = purr_table_column(purr_t, purr_cols, purr_chunk, 0);\n"
                     "            const bool purr_whole_chunk = purr_table_whole(purr_t, purr_chunk);\n"
                     "            (void)purr_whole_chunk;\n",
                  kept == EMBED_KEEPS_NONE ? "            const uint32_t purr_n = purr_count - purr_from < purr_room ? purr_count - purr_from : purr_room;\n" : "");
        if (fills) {
            sb_printf(o, "            const uint8_t *purr_lane[%d] = {0};\n"
                         "            for (uint32_t purr_k = 0; purr_k < %du; purr_k++) purr_lane[purr_k] = purr_table_column(purr_t, purr_cols, purr_chunk, purr_col + purr_k);\n"
                         "            (void)purr_lane;\n", lane_room, lanes);
        }
        if (sparse) {
            sb_printf(o, "            const uint8_t *const purr_pres = purr_table_column(purr_t, purr_cols, purr_chunk, purr_col - 1u);\n"
                         "            const bool purr_whole = purr_table_whole(purr_t, purr_chunk)%s;\n",
                      g->prog->visibility_state ? " && !purr_any_hidden" : "");
        }
        if (blends) {
            // The tick before's rows of the same chunk, where it has them: nearly every entity's row is where it was
            sb_printf(o, "            const uint32_t purr_was_n = !purr_prior || purr_prior->count <= purr_from ? 0u\n"
                         "                : purr_prior->count - purr_from < purr_room ? purr_prior->count - purr_from : purr_room;\n"
                         "            const uint8_t *purr_was[%d] = {0};\n"
                         "            for (uint32_t purr_k = 0; purr_k < %du; purr_k++) purr_was[purr_k] = purr_was_n ? purr_table_column(purr_prior, purr_cols, purr_chunk, purr_col + purr_k) : NULL;\n"
                         "            (void)purr_was;\n"
                         "            const uint8_t *const purr_same = out->slot_page_same;\n            const uint32_t purr_same_n = out->slot_page_count;\n"
                         "            (void)purr_same;\n            (void)purr_same_n;\n", lane_room, lanes);
            if (sparse) sb_put(o, "            const uint8_t *const purr_was_pres = purr_was_n ? purr_table_column(purr_prior, purr_cols, purr_chunk, purr_col - 1u) : NULL;\n");
        }
        const bool far = fills && far_drawn(g, d);
        if (far) {
            sb_put(o, "            const uint32_t purr_far_col = purr_comp_col_purr_far[purr_a];\n"
                      "            const uint8_t *const purr_fars = purr_far_verified && purr_far_col != UINT16_MAX ? purr_table_column(purr_t, purr_cols, purr_chunk, purr_far_col - 1u) : NULL;\n"
                      "            (void)purr_fars;\n");
            if (!sparse) { // The confirmed worlds' lanes of the chunk, for the rows that are in the same place there
                sb_printf(o, "            const purr_table *const purr_far_t = purr_fars ? purr_arch_table_c(purr_far_verified, purr_a) : NULL;\n"
                             "            const uint32_t purr_far_n = purr_far_t && purr_far_t->count > purr_from ? purr_far_t->count - purr_from : 0u;\n"
                             "            const uint8_t *purr_far_lane[%d] = {0};\n"
                             "            for (uint32_t purr_k = 0; purr_far_n && purr_k < %du; purr_k++) purr_far_lane[purr_k] = purr_table_column(purr_far_t, purr_cols, purr_chunk, purr_col + purr_k);\n",
                          lane_room, lanes);
                if (blends) {
                    sb_printf(o, "            const purr_table *const purr_far_tb = purr_far_n && purr_far_vprev && purr_far_valpha < 1.0f ? purr_arch_table_c(purr_far_vprev, purr_a) : NULL;\n"
                                 "            const uint32_t purr_far_bn = purr_far_tb && purr_far_tb->count > purr_from ? purr_far_tb->count - purr_from : 0u;\n"
                                 "            const uint8_t *purr_far_was[%d] = {0};\n"
                                 "            for (uint32_t purr_k = 0; purr_far_bn && purr_k < %du; purr_k++) purr_far_was[purr_k] = purr_table_column(purr_far_tb, purr_cols, purr_chunk, purr_col + purr_k);\n",
                              lane_room, lanes);
                }
            }
        }
        if (kept != EMBED_KEEPS_NONE) {
            sb_printf(o, "            purr_packet_rows purr_part = {.now = purr_t, .before = %s, .columns = purr_cols, .chunk = purr_chunk,\n"
                         "                .column = purr_col, .lanes = %du, .place = purr_place, .rows = rows + k, .values = values + (size_t)k * sizeof(%s),\n"
                         "                .alpha = alpha, .blends = %s, .corrects = %s, .named = %s};\n", prior ? "purr_prior" : "NULL", lanes, type_cname(d),
                      blends ? "true" : "false", kept == EMBED_KEEPS_CORRECTED ? "true" : "false",
                      g->prog->visibility_state ? "!purr_any_hidden" : "true");
            if (far) {
                sb_printf(o, "            if (purr_fars) {\n                purr_part.far_now = purr_arch_table_c(purr_far_verified, purr_a);\n%s"
                             "                purr_part.far_column = purr_far_col - 1u;\n            }\n",
                          blends ? "                purr_part.far_before = purr_far_vprev ? purr_arch_table_c(purr_far_vprev, purr_a) : NULL;\n" : "");
            }
            sb_put(o, "            purr_packet_rows_due(out, &purr_part);\n"
                      "            while (purr_packet_rows_run(&purr_part, &k, &purr_place)) { // The packet has the others\n"
                      "            const uint32_t purr_r0 = purr_part.from, purr_r1 = purr_part.to;\n");
        } else {
            sb_put(o, "            {\n            const uint32_t purr_r0 = 0, purr_r1 = purr_n;\n");
        }
        if (transforms) {
            sb_printf(o, "            if (purr_part.paired && purr_r1 <= purr_was_n) {\n"
                         "                const uint32_t written = purr_embed_transform_rows(purr_whole_chunk ? NULL : purr_ent, purr_r0, purr_r1, purr_lane, purr_was, alpha,\n"
                         "                    purr_place, rows + k, values + (size_t)k * sizeof(%s));\n"
                         "                k += written;\n                purr_place += written;\n                continue;\n            }\n", type_cname(d));
            if (far) {
                sb_printf(o, "            if (purr_part.far_all && purr_r1 <= purr_far_n && purr_r1 <= purr_far_bn && (!purr_part.corrects || (!out->eased && !out->eased_most))) {\n"
                             "                const uint32_t written = purr_embed_transform_rows(purr_whole_chunk ? NULL : purr_ent, purr_r0, purr_r1, purr_far_lane, purr_far_was, purr_far_valpha,\n"
                             "                    purr_place, rows + k, values + (size_t)k * sizeof(%s));\n"
                             "                k += written;\n                purr_place += written;\n                continue;\n            }\n", type_cname(d));
            }
        }
        const bool gather4 = fills && !sparse && !blends && kept == EMBED_KEEPS
                             && !d->is_local && !embed_has_fix(d)
                             && comp_width(d) == 4 && lanes >= 4 && lanes * 4 == decl_layout(d).size;
        if (gather4) {
            if (!far) {
                sb_printf(o, "            if (purr_whole_chunk%s) {\n"
                             "                const uint32_t purr_cnt = purr_r1 - purr_r0;\n"
                             "                purr_packet_gather_rows4(purr_lane, purr_r0, purr_cnt, %du, purr_place, rows + k, values + (size_t)k * sizeof(%s));\n"
                             "                k += purr_cnt;\n                purr_place += purr_cnt;\n                continue;\n            }\n",
                          g->prog->visibility_state ? " && !purr_any_hidden" : "", (unsigned)lanes, type_cname(d));
            } else {
                sb_printf(o, "            if (purr_whole_chunk%s && (!purr_fars || purr_part.far_none || (purr_part.far_all && purr_r1 <= purr_far_n))) {\n"
                             "                const uint32_t purr_cnt = purr_r1 - purr_r0;\n"
                             "                purr_packet_gather_rows4(purr_fars && purr_part.far_all ? purr_far_lane : purr_lane, purr_r0, purr_cnt, %du, purr_place, rows + k, values + (size_t)k * sizeof(%s));\n"
                             "                k += purr_cnt;\n                purr_place += purr_cnt;\n                continue;\n            }\n",
                          g->prog->visibility_state ? " && !purr_any_hidden" : "", (unsigned)lanes, type_cname(d));
            }
        }
        if (far) {
            sb_printf(o, "            const bool purr_all_far = %s;\n"
                         "            const bool purr_far_all_same = out->far_all_same;\n"
                         "            const float purr_falpha = purr_far_valpha;\n"
                         "            (void)purr_all_far;\n            (void)purr_far_all_same;\n            (void)purr_falpha;\n",
                      kept != EMBED_KEEPS_NONE ? "purr_part.far_all" : "false");
        }
        sb_put(o, "        for (uint32_t purr_r = purr_r0; purr_r < purr_r1; purr_r++) {\n");
        if (sparse) { // Where every row is an entity of the packet, straight to the next that has one
            sb_put(o, "            if (purr_whole) {\n"
                      "                const uint32_t purr_next = purr_packet_present(purr_pres, purr_r, purr_r1);\n"
                      "                purr_place += purr_next - purr_r;\n                purr_r = purr_next;\n"
                      "                if (purr_r == purr_r1) break;\n            }\n");
        }
        sb_put(o, "            const uint32_t i = purr_from + purr_r;\n            (void)i;\n"
                  "            if (!purr_whole_chunk && purr_row_gone(&purr_ent[purr_r])) continue; // A hole (purr_table_remove)\n"
                  "            const purr_entity e = purr_ent[purr_r];\n            (void)e;\n");
        if (g->prog->visibility_state) {
            sb_put(o, "            if (purr_any_hidden && purr_visibility_client_hidden_at(w, e, (purr_location){purr_a, i}, &purr_vis_walk)) continue;\n");
        }
        sb_put(o, "            const uint32_t purr_here = purr_place++;\n            (void)purr_here;\n");
        if (sparse) sb_put(o, "            if (!purr_pres[purr_r]) continue;\n");
        sb_printf(o, "#define PURR_EMBED_ROW purr_lanes_%s(purr_lane, purr_r)\n#define PURR_EMBED_PLACE purr_here\n"
                     "#define PURR_EMBED_SLOT (purr_here < purr_slots ? purr_slot_of[purr_here] : UINT32_MAX)\n", type_cname(d));
        if (blends) {
            // PURR_EMBED_SAME: the entity's slot is in a page the tick before has as it is (purr_packet_slots_same),
            // so it was this entity in this row then, with the snaps it has, and PURR_EMBED_BEFORE is its value then. A
            // sparse component it may have been given since: nothing of an entity's slot says so, its presence byte does.
            sb_printf(o, "#define PURR_EMBED_WAS %s\n"
                         "#define PURR_EMBED_SAME(slot) (purr_r < purr_was_n%s && (slot) != UINT32_MAX && ((slot) >> PURR_ENTITY_PAGE_SHIFT) < purr_same_n && purr_same[(slot) >> PURR_ENTITY_PAGE_SHIFT])\n"
                         "#define PURR_EMBED_BEFORE purr_lanes_%s(purr_was, purr_r)\n",
                      sparse ? "NULL, 0u, 0u, 0u" : "purr_was_n ? purr_was : NULL, purr_a, purr_from, purr_was_n",
                      sparse ? " && purr_was_pres[purr_r]" : "", type_cname(d));
        } else {
            sb_put(o, "#define PURR_EMBED_WAS NULL, 0u, 0u, 0u\n#define PURR_EMBED_SAME(slot) false\n#define PURR_EMBED_BEFORE PURR_EMBED_ROW\n");
        }
        if (far) sb_put(o, "#define PURR_EMBED_FAR (purr_fars && (purr_all_far || purr_fars[purr_r]))\n");
        // PURR_EMBED_FAR_SAME: the entity is in this row of both confirmed worlds too (purr_packet.far_page_same). A
        // sparse component it may have there or not, so that one is always looked up
        if (far && !sparse) {
            sb_put(o, "#define PURR_EMBED_FAR_SAME(slot) (purr_r < purr_far_n && (purr_far_all_same || ((slot) != UINT32_MAX && ((slot) >> PURR_ENTITY_PAGE_SHIFT) < out->far_page_count && out->far_page_same[(slot) >> PURR_ENTITY_PAGE_SHIFT])))\n");
        }
        sb_put(o, body);
        if (far) sb_put(o, "#undef PURR_EMBED_FAR\n");
        if (far && !sparse) sb_put(o, "#undef PURR_EMBED_FAR_SAME\n");
        sb_put(o, "#undef PURR_EMBED_ROW\n#undef PURR_EMBED_PLACE\n#undef PURR_EMBED_SLOT\n#undef PURR_EMBED_WAS\n#undef PURR_EMBED_SAME\n#undef PURR_EMBED_BEFORE\n"
                  "        }\n            }\n        }\n        }\n");
        return;
    }
    for (int a = 0, at = 0; a < archetypes; a++) {
        if (arch_local(g, a) || !arch_stores(g, a, c)) continue;
        if (at++ < from) continue;
        if (at > to) break;
        if (g->prog->visibility_state) sb_put(o, "        {\n        purr_visibility_walk purr_vis_walk = {0};\n");
        sb_printf(o, "        for (uint32_t i = 0; i < w->%s.count; i++) {\n", arch_name(g, a));
        sb_printf(o, "            if (purr_row_gone(%s)) continue; // A hole (purr_table_remove)\n", arch_cell(g, "w", a, 0, "purr_entity", "i", false));
        sb_printf(o, "            const purr_entity e = *%s;\n            (void)e;\n", arch_cell(g, "w", a, 0, "purr_entity", "i", false));
        if (g->prog->visibility_state) {
            sb_printf(o, "            if (w->purr_visibility_state.client && purr_visibility_client_hidden_at(w, e, (purr_location){%du, i}, &purr_vis_walk)) continue;\n",
                      (unsigned)a);
        }
        if (sparse) sb_printf(o, "            if (!%s) continue;\n", presence_cell(g, "w", a, c, "i", false));
        sb_put(o, "            if (purr_view_hides(w, e)) continue; // Another world drawn has it\n");
        sb_printf(o, "#define PURR_EMBED_ROW purr_row_%s(&w->%s, %s, %d, i)\n", type_cname(d), arch_name(g, a), arch_columns(g, a), arch_column(g, a, c));
        sb_put(o, "#define PURR_EMBED_PLACE purr_packet_find_entity(out, e)\n");
        sb_put(o, "#define PURR_EMBED_WAS NULL, 0u, 0u, 0u\n#define PURR_EMBED_SAME(slot) false\n#define PURR_EMBED_BEFORE PURR_EMBED_ROW\n");
        if (fills && far_drawn(g, d)) sb_put(o, "#define PURR_EMBED_FAR (purr_far_verified && purr_has_purr_far(w, e))\n");
        sb_put(o, body);
        if (fills && far_drawn(g, d)) sb_put(o, "#undef PURR_EMBED_FAR\n");
        sb_put(o, "#undef PURR_EMBED_ROW\n#undef PURR_EMBED_PLACE\n#undef PURR_EMBED_WAS\n#undef PURR_EMBED_SAME\n#undef PURR_EMBED_BEFORE\n        }\n");
        if (g->prog->visibility_state) sb_put(o, "        }\n");
    }
}

// The functions `name`_<run> that go through component `c`'s rows a run of archetypes each (EMBED_RUN), where there
// are more archetypes than one run: each takes `k` and gives it back, with `body` for each row (gen_embed_rows), and
// `fills` says whether that writes the section's rows and values or only counts.
static void gen_embed_row_runs(gen *g, const int c, const char *name, const char *attributes, const char *body, const bool fills,
                               const bool corrects, const embed_keeps kept)
{
    sb *o = &g->c;
    const int count = embed_arch_count(g, c);
    if (count <= EMBED_RUN || !sharded(g)) return;
    for (int from = 0; from < count; from += EMBED_RUN) {
        sb_printf(o, "%s__attribute__((noinline)) static uint32_t %s_%d(const purr_world *w, const purr_world *previous, const float alpha, "
                     "const uint32_t *purr_live, const purr_local *l, purr_packet *out, uint32_t *rows, uint8_t *values, uint32_t k)\n{\n"
                     "    (void)previous;\n    (void)alpha;\n    (void)purr_live;\n    (void)l;\n    (void)out;\n    (void)rows;\n    (void)values;\n",
                  attributes, name, from / EMBED_RUN);
        if (corrects) sb_put(o, "    const purr_local *corrections = out->verified ? NULL : l;\n");
        if (!fills) sb_put(o, "    uint32_t count = k;\n");
        sb_put(o, "    {\n");
        gen_embed_rows(g, c, body, from, from + EMBED_RUN, fills, kept);
        sb_printf(o, "    }\n    return %s;\n}\n\n", fills ? "k" : "count");
    }
}

// Component `c`'s rows gone through where a section is written: in a sharded game for each world the frame draws
// (gen_embed_worlds_begin); the loops themselves, or where they're in functions (gen_embed_row_runs) the calls
static void gen_embed_rows_here(gen *g, const int c, const char *name, const char *body, const bool fills, const embed_keeps kept)
{
    sb *o = &g->c;
    const int count = embed_arch_count(g, c);
    gen_embed_worlds_begin(g);
    if (count <= EMBED_RUN || !sharded(g)) {
        gen_embed_rows(g, c, body, 0, count, fills, kept);
    } else {
        for (int from = 0; from < count; from += EMBED_RUN) {
            sb_printf(o, "        %s = %s_%d(w, previous, alpha, purr_live, l, out, %s, %s);\n", fills ? "k" : "count", name, from / EMBED_RUN,
                      fills ? "rows, values" : "NULL, NULL", fills ? "k" : "count");
        }
    }
    gen_embed_worlds_end(g);
}

// The match's events purrc --embed taps (add_embed_taps in compile.c): those with a tap among their local handlers.
// The schema numbers them after the commands, in the game's order.
static bool embed_tapped(const decl *event)
{
    for (int i = 0; i < event->listeners.count; i++) {
        if (event->listeners.items[i]->embed_tap) return true;
    }
    return false;
}

static int embed_event_count(const program *prog)
{
    int n = 0;
    for (int i = 0; i < prog->events.count; i++) n += embed_tapped(prog->events.items[i]);
    return n;
}

static int embed_event_type(const program *prog, const layout_decls *types, const decl *event)
{
    int n = types->count + prog->command_types.count;
    for (int i = 0; i < prog->events.count; i++) {
        if (prog->events.items[i] == event) return n;
        n += embed_tapped(prog->events.items[i]);
    }
    return -1;
}

// What the taps call as they hear an event (gen_heard), before the frame's views: kept until the other program takes a
// packet with it (purr_packet_heard), its text and containers copied out of the heap it was heard with.
static void gen_embed_heard(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    sb_put(o, "#include \"purr/embed_game.h\"\n\n");
    gen_embed_packers(g);
    if (!embed_event_count(prog)) return;
    const layout_decls types = layout_types(prog);
    sb_put(o, "// The match's events this machine heard, as its local handlers would, for another program (purr/embed.h)\n"
              "static purr_packet_heard purr_embed_heard;\n\n"
              "static uint32_t purr_embed_taken(void)\n{\n    return purr_packet_heard_taken(&purr_embed_heard);\n}\n\n"
              "static void purr_embed_hear_again(const uint32_t *events, uint32_t count)\n{\n"
              "    purr_packet_heard_again(&purr_embed_heard, events, count);\n}\n\n");
    for (int i = 0; i < prog->events.count; i++) {
        const decl *d = prog->events.items[i];
        if (!embed_tapped(d)) continue;
        const char *name = type_cname(d);
        const int type = embed_event_type(prog, &types, d);
        sb_printf(o, "PURR_HELPER void purr_embed_heard_%s(const %s *value, const bool verified, const purr_entity target, "
                     "const uint32_t tick)\n{\n"
                     "    if (!purr_packet_hears(&purr_embed_heard, %du)) return;\n", name, name, type);
        if (d->plain) {
            sb_printf(o, "    %s v;\n    const uint64_t mark = purr_scratch_mark();\n"
                         "    purr_plain_show_%s(value, &v, &purr_embed_heard.kept);\n    purr_scratch_reset(mark);\n"
                         "    purr_packet_hear(&purr_embed_heard, %du, verified, target, tick, &v, (uint32_t)sizeof v);\n}\n\n", embed_ctype(d), name, type);
            continue;
        }
        if (embed_has_fix(d)) {
            sb_printf(o, "    %s v = *value;\n    const uint64_t mark = purr_scratch_mark();\n"
                         "    purr_embed_fix_%s(&v, &purr_embed_heard.kept);\n    purr_scratch_reset(mark);\n    value = &v;\n", name, name);
        }
        sb_printf(o, "    purr_packet_hear(&purr_embed_heard, %du, verified, target, tick, value, (uint32_t)sizeof *value);\n}\n\n", type);
    }
}

// Whether the game has local singletons another program reads
static bool embed_any_local_singleton(const program *prog)
{
    const layout_decls types = layout_types(prog);
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (layout_index(&types, d) >= 0 && (d->is_local || (d->local_part && layout_index(&types, d->local_part) >= 0))) return true;
    }
    return false;
}

// The local fields of the match's singleton `d` into the view packet, at `indent`
static void gen_packet_fields(gen *g, const layout_decls *types, const decl *d, const char *indent)
{
    sb *o = &g->c;
    const char *name = type_cname(d);
    if (layout_index(types, d->local_part) < 0) return;
    const char *part = type_cname(d->local_part);
    sb_printf(o, "%sif (purr_packet_wants(out, %du)) { // %s's local fields\n%s    %s value = l->%s_local;\n", indent, layout_index(types, d),
              name, indent, part, name);
    sb inner = {0};
    sb_printf(&inner, "%s    ", indent);
    const char *made = gen_embed_made(o, d->local_part, inner.data);
    sb_printf(o, "%s    memcpy(purr_packet_section(out, PURR_PACKET_SINGLETON_LOCAL, %du, 1, (uint32_t)sizeof %s, NULL), &%s, sizeof %s);\n%s}\n",
              indent, layout_index(types, d->local_part), made, made, made, indent);
}

// This machine's local singletons into the view packet, as they are, for the other program to read as any singleton (a
// SINGLETON section of the local singleton's type), at `indent`. `outside` a match, the local fields of the match's
// singletons too, which are there with no match as with one: what a handler of Disconnected kept of why it ended.
static void gen_packet_local_singletons(gen *g, const bool outside, const char *indent)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const layout_decls types = layout_types(prog);
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (layout_index(&types, d) < 0 || !d->is_local) continue;
        const char *name = type_cname(d);
        sb_printf(o, "%sif (purr_packet_wants(out, %du)) { // %s, this machine's\n%s    %s value = l->%s;\n", indent, layout_index(&types, d),
                  name, indent, name, name);
        sb inner = {0};
        sb_printf(&inner, "%s    ", indent);
        const char *made = gen_embed_made(o, d, inner.data);
        sb_printf(o, "%s    memcpy(purr_packet_section(out, PURR_PACKET_SINGLETON, %du, 1, (uint32_t)sizeof %s, NULL), &%s, sizeof %s);\n%s}\n",
                  indent, layout_index(&types, d), made, made, made, indent);
    }
    for (int i = 0; outside && i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (layout_index(&types, d) >= 0 && !d->is_local && d->local_part) gen_packet_fields(g, &types, d, indent);
    }
}

// Each component's section, a function of its own (`fn`_c<component>, or `fn`_lc<component> outside a match), never
// inlined, and not the packet's one function with every section in it (EMBED_RUN says why): its rows and values, the
// match's (`match`, blended as views see them) and then the shown local entities' (as they are, the local placement's
// rows of it under the component's own type); then a match component's local fields. Without `match`, outside a
// match: the local entities' alone. A frame pays a call for each component the other program reads.
//
// How many rows a section has is what the packet's entities were counted as, archetype by archetype (`purr_live`,
// gen_embed_entities): the same rows, so they aren't gone through a second time to be counted. A sparse component's
// are counted here, by their presence bytes, as only some rows have it.
static void gen_embed_component_functions(gen *g, const char *fn, const bool match, const bool locals, const bool resume)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const layout_decls types = layout_types(prog);
    const char *attributes = strncmp(fn, "purr_inspect", 12) == 0 ? "__attribute__((cold, minsize)) " : "";
    for (int c = 0; c < prog->components.count; c++) {
        const decl *d = prog->components.items[c];
        const bool kept = match && embed_component_kept(g, c);
        const bool corrects = kept && !d->is_local && decl_corrects(d) && strncmp(fn, "purr_inspect", 12) != 0;
        const int placed = locals ? embed_placement(g, c) : -1;
        if (!kept && placed < 0) continue;
        const char *name = type_cname(d);
        if (kept && embed_transform_rows(g, c) && (!g->opts->embed || strcmp(fn, "purr_embed_view") == 0))
            gen_embed_transform_rows(g, d);
        sb counted = {0}, filled = {0}, part_filled = {0}, body = {0}, local_body = {0};
        sb_printf(&counted, "%s_c%d_n", fn, c);
        sb_printf(&filled, "%s_c%d_r", fn, c);
        sb_printf(&part_filled, "%s_c%d_p", fn, c);
        if (kept) {
            // What this machine doesn't predict is the confirmed world's, as compiled views draw it (gen_far_drawn)
            const bool far = far_drawn(g, d);
            const bool far_blends = far && decl_blends(d);
            if (!far) {
                sb_printf(&body, "            %s value = PURR_EMBED_ROW;\n", name);
            } else {
                sb_printf(&body, "            %s value;\n", name);
                if (!sharded(g) && !comp_sparse(g, c)) {
                    sb_printf(&body, "            if (PURR_EMBED_FAR && PURR_EMBED_FAR_SAME(PURR_EMBED_SLOT)) {\n"
                                     "                value = purr_lanes_%s(purr_far_lane, purr_r);\n", name);
                    if (far_blends) {
                        sb_printf(&body, "                if (purr_r < purr_far_bn) {\n"
                                         "                    const %s far_before = purr_lanes_%s(purr_far_was, purr_r);\n"
                                         "                    %s(&value, &far_before, purr_falpha%s);\n                }\n",
                                  name, name, view_blender(d), blend_reads_heap(d) ? ", purr_far_vprev, purr_far_verified" : "");
                    }
                    gen_confirmed_copy(&body, d, "value", "                ");
                    sb_put(&body, "            } else ");
                } else {
                    sb_put(&body, "            ");
                }
                sb_printf(&body, "if (!(PURR_EMBED_FAR && purr_far_value_%s(w, e, &value))) {\n"
                                 "                value = PURR_EMBED_ROW;\n", name);
            }
            if (!d->is_local && decl_blends(d) && !sharded(g)) {
                // Its value a tick ago (purr_prev_<component>), by the slot the entity's row was written with: where
                // the tick before has the same entity in the same slot, which it nearly always has, nothing is
                // searched for, in neither world's table. And where its row a tick ago is in the chunk whose lanes the
                // loop has in hand (`lanes`, of archetype `archetype`, `rows` rows from `from`: PURR_EMBED_WAS), which
                // it nearly always is, the value is read there
                sb_printf(o, "PURR_HELPER const %s *%s_prev%d(const purr_world *w, const purr_world *now, const purr_entity e, const uint32_t at, %s *out,\n"
                             "        const uint8_t *const *lanes, const uint32_t archetype, const uint32_t from, const uint32_t rows)\n{\n"
                             "    if (at == UINT32_MAX) return purr_prev_%s(w, now, e, out);\n"
                             "    const purr_entity_slot *const is = purr_entity_slot_of(&now->entities, at), *const was = purr_entity_slot_of(&w->entities, at);\n"
                             "    if (was != is && (was->state != PURR_ENTITY_ALIVE || !purr_entity_equal(was->entity, e))) return purr_prev_%s(w, now, e, out);\n"
                             "    if (was->snaps != is->snaps) return NULL;\n",
                          name, fn, c, name, name, name);
                sb_printf(o, "    if (lanes && was->archetype == archetype && was->row - from < rows) {\n"
                             "        *out = purr_lanes_%s(lanes, was->row - from);\n        return out;\n    }\n", name);
                sb_printf(o, "    return purr_load_%s_at(w, (purr_location){was->archetype, was->row}, out) ? out : NULL;\n}\n\n", name);
                sb_printf(&body, "            %s before_value;\n"
                                 "            const uint32_t purr_slot = PURR_EMBED_SLOT;\n"
                                 "            const %s *before = NULL;\n"
                                 "            if (previous && PURR_EMBED_SAME(purr_slot)) {\n"
                                 "                before_value = PURR_EMBED_BEFORE;\n                before = &before_value;\n"
                                 "            } else if (previous) {\n"
                                 "                before = %s_prev%d(previous, w, e, purr_slot, &before_value, PURR_EMBED_WAS);\n            }\n",
                          name, name, fn, c);
            }
            if (!d->is_local && decl_blends(d) && sharded(g)) {
                sb_printf(&body, "            %s before_value;\n"
                                 "            const %s *before = previous ? purr_prev_%s(previous, w, e, &before_value) : NULL;\n",
                          name, name, name);
            }
            if (!d->is_local && decl_blends(d)) {
                if (blend_reads_heap(d)) sb_printf(&body, "            purr_blend_owned_%s(&value, before, alpha, previous, w);\n", name);
                else sb_printf(&body, "            purr_blend_%s(&value, before, alpha);\n", name);
            }
            if (far) sb_put(&body, "            }\n");
            // [Position] and [Rotation] fields as views see them: a correction eased out, not a jump (a dev build's
            // inspector shows the match's own values)
            if (corrects) {
                sb_printf(&body, "            purr_correct_packet_%s(corrections, w, e, %s, &value);\n", name, sharded(g) ? "UINT32_MAX" : "PURR_EMBED_SLOT");
            }
            const char *made = gen_embed_made(&body, d, "            ");
            sb_printf(&body, "            rows[k] = PURR_EMBED_PLACE;\n"
                             "            memcpy(values + (size_t)k * sizeof %s, &%s, sizeof %s);\n            k++;\n", made, made, made);
            if (comp_sparse(g, c)) gen_embed_row_runs(g, c, counted.data, attributes, "            count++;\n", false, false, EMBED_KEEPS_NONE);
            gen_embed_row_runs(g, c, filled.data, attributes, body.data, true, corrects, embed_keeps_rows(g, c, corrects));
        }
        if (kept && d->local_part) {
            const char *part_name = type_cname(d->local_part);
            sb_printf(&local_body, "            %s value = purr_get_%s_local(l, e);\n", part_name, name);
            const char *made = gen_embed_made(&local_body, d->local_part, "            ");
            sb_printf(&local_body, "            rows[k] = PURR_EMBED_PLACE;\n"
                                   "            memcpy(values + (size_t)k * sizeof %s, &%s, sizeof %s);\n            k++;\n", made, made, made);
            gen_embed_row_runs(g, c, part_filled.data, attributes, local_body.data, true, false, EMBED_KEEPS_NONE);
        }
        sb_printf(o, "// %s's section of the packet%s\n%s__attribute__((noinline)) static void %s_%sc%d(", name,
                  match ? "" : ", outside a match", attributes, fn, match ? "" : "l", c);
        if (match) {
            sb_put(o, "const purr_world *w, const purr_world *previous, const float alpha, const uint32_t *purr_live, ");
            if (!sharded(g) && prog->visibility_state) sb_put(o, "const bool purr_any_hidden, ");
        }
        sb_put(o, "const purr_local *l, const bool *purr_ls, purr_packet *out)\n{\n    (void)l;\n    (void)purr_ls;\n");
        if (match) {
            sb_put(o, "    (void)w;\n    (void)previous;\n    (void)alpha;\n    (void)purr_live;\n");
            if (!sharded(g) && prog->visibility_state) sb_put(o, "    (void)purr_any_hidden;\n");
        }
        const int layouts = kept ? embed_arch_count(g, c) : 0;
        if (corrects && (layouts <= EMBED_RUN || !sharded(g))) sb_put(o, "    const purr_local *corrections = out->verified ? NULL : l;\n    (void)corrections;\n");
        if (match && sharded(g)) sb_put(o, "    const float home_alpha = alpha;\n    (void)home_alpha;\n");
        // Whether each local archetype that keeps it is shown (gen_embed_local_shows), by its place among them
        for (int a = 0, at = 0; a < prog->archetypes.count; a++) {
            if (!embed_local_archetype(g, a)) continue;
            if (placed >= 0 && arch_stores(g, a, placed)) sb_printf(o, "    const bool purr_lshow%d = purr_ls[%d];\n", a, at);
            at++;
        }
        sb counts = {0}; // What the packet's entities were counted as, of the archetypes that keep it
        if (kept && !sharded(g)) {
            sb_printf(&counts, "        for (uint32_t purr_ai = 0; purr_ai < purr_live[%d]; purr_ai++) {\n"
                               "            const uint32_t purr_a = purr_live[%d + purr_ai];\n"
                               "            if (purr_comp_col_%s[purr_a] != UINT16_MAX) count += purr_live[purr_a];\n        }\n",
                      embed_live_tables(g), embed_live_tables(g) + 1, name);
        }
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (kept && sharded(g) && !arch_local(g, a) && arch_stores(g, a, c)) sb_printf(&counts, "        count += purr_live[%d];\n", a);
        }
        const int schema = layout_index(&types, d);
        const bool whole = kept && embed_keeps_whole(g, c, corrects);
        sb_put(o, "    {\n        uint32_t count = 0;\n");
        if (placed >= 0) gen_embed_local_rows(g, placed, "            (void)place;\n            count++;\n");
        if (whole) { // As the last packet has it, where all it says is written from the same. Not with this machine's rows
            sb_put(o, "        uint64_t purr_whole = count ? 0u : purr_packet_from(out->entities_from, 1u);\n");
            gen_embed_tables(g, c, "        ");
            if (far_drawn(g, d)) { // ...and which rows are the confirmed world's, and what they are there
                sb_printf(o, "            if (purr_far_verified) {\n"
                             "                const uint32_t purr_far_col = purr_comp_col_purr_far[purr_a];\n"
                             "                if (!out->far_same) purr_whole = 0;\n"
                             "                if (purr_far_col != UINT16_MAX) purr_whole = purr_packet_columns_from_hashed(purr_whole, purr_t, purr_cols, purr_far_col - 1u, 1u);\n"
                             "                purr_whole = purr_packet_columns_from(purr_whole, purr_arch_table_c(purr_far_verified, purr_a), purr_cols, purr_col, %du);\n            }\n",
                          comp_lanes(d));
            }
            sb_printf(o, "            purr_whole = purr_packet_columns_from(purr_whole, purr_t, purr_cols, purr_col%s, %du);\n        }\n"
                         "        if (!purr_packet_section_kept(out, %du, purr_whole)) {\n",
                      comp_sparse(g, c) ? " - 1u" : "", comp_lanes(d) + (comp_sparse(g, c) ? 1 : 0), schema);
        }
        if (kept && comp_sparse(g, c)) gen_embed_rows_here(g, c, counted.data, "            count++;\n", false, EMBED_KEEPS_NONE);
        else if (kept) sb_put(o, counts.data);
        sb_printf(o, "        uint32_t *rows;\n"
                     "        uint8_t *values = purr_packet_section(out, PURR_PACKET_COMPONENT, %du, count, (uint32_t)sizeof(%s), &rows);\n"
                     "        uint32_t k = 0;\n", schema, embed_ctype(d));
        const embed_keeps keeps = kept ? embed_keeps_rows(g, c, corrects) : EMBED_KEEPS_NONE;
        if (keeps == EMBED_KEEPS_CORRECTED) {
            sb_printf(o, "        purr_packet_eased(out, corrections ? &corrections->purr_corrections_%s : NULL, &purr_columns_correction_%s, &w->entities);\n",
                      name, name);
        }
        if (kept) gen_embed_rows_here(g, c, filled.data, body.data, true, keeps);
        if (placed >= 0) { // This machine's, as they are: the local world isn't blended
            sb local_rows = {0};
            sb_printf(&local_rows, "            %s value = PURR_EMBED_ROW;\n", name);
            const char *made = gen_embed_made(&local_rows, d, "            ");
            sb_printf(&local_rows, "            rows[k] = place;\n"
                                   "            memcpy(values + (size_t)k * sizeof %s, &%s, sizeof %s);\n            k++;\n", made, made, made);
            if (keeps != EMBED_KEEPS_NONE) sb_put(o, "        const uint32_t purr_matched = k;\n");
            gen_embed_local_rows(g, placed, local_rows.data);
            if (keeps != EMBED_KEEPS_NONE) sb_put(o, "        if (k != purr_matched) purr_packet_section_written(out); // This machine's rows are written each time\n");
        }
        if (keeps != EMBED_KEEPS_NONE) sb_put(o, "        purr_packet_section_said(out);\n");
        if (whole) sb_printf(o, "        purr_packet_section_whole(out, %du, purr_whole);\n", schema);
        sb_printf(o, "        (void)rows;\n        (void)values;\n        (void)k;\n    }\n%s", whole ? "    }\n" : "");
        if (kept && d->local_part) {
            sb_printf(o, "    { // %s's local fields\n        uint32_t count = 0;\n", name);
            if (comp_sparse(g, c)) gen_embed_rows_here(g, c, counted.data, "            count++;\n", false, EMBED_KEEPS_NONE);
            else sb_put(o, counts.data);
            if (resume) sb_put(o, "        if (count) out->pass_local_rows = true;\n");
            sb_printf(o, "        uint32_t *rows;\n"
                         "        uint8_t *values = purr_packet_section(out, PURR_PACKET_COMPONENT_LOCAL, %du, count, (uint32_t)sizeof(%s), &rows);\n"
                         "        uint32_t k = 0;\n", layout_index(&types, d->local_part), embed_ctype(d->local_part));
            gen_embed_rows_here(g, c, part_filled.data, local_body.data, true, EMBED_KEEPS_NONE);
            sb_put(o, "        (void)rows;\n        (void)values;\n        (void)k;\n    }\n");
        }
        sb_put(o, "}\n\n");
    }
}

// Each component's section into the packet `fn` writes, by its function (gen_embed_component_functions), at `indent`:
// only what the other program reads (purr_packet.wanted), the rest costing this test
static void gen_embed_component_sections(gen *g, const char *fn, const bool match, const bool locals, const char *indent)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const layout_decls types = layout_types(prog);
    const char *shows = locals ? "purr_ls" : "NULL";
    for (int c = 0; c < prog->components.count; c++) {
        const decl *d = prog->components.items[c];
        const bool kept = match && embed_component_kept(g, c);
        const int placed = locals ? embed_placement(g, c) : -1;
        if (!kept && placed < 0) continue;
        sb_printf(o, "%sif (purr_packet_wants(out, %du)) ", indent, layout_index(&types, d));
        if (match) sb_printf(o, "%s_c%d(w, previous, alpha, purr_live, %sl, %s, out);", fn, c,
                             !sharded(g) && prog->visibility_state ? "purr_any_hidden, " : "", shows);
        else sb_printf(o, "%s_lc%d(l, %s, out);", fn, c, shows);
        sb_printf(o, " // %s\n", type_cname(d));
    }
}

// How many archetypes the match has
static int embed_match_archetypes(const gen *g)
{
    int n = 0;
    for (int a = 0; a < g->prog->archetypes.count; a++) n += !arch_local(g, a);
    return n;
}

// The packet's entities, each with its owner's flags (in a sharded game those of the match's archetypes from the
// `from`-th to before the `to`-th, EMBED_RUN), `n` counting them; and how many each archetype gave (`purr_live`, from `purr_at`), which is how many rows
// each of its components' sections has (gen_embed_component_functions). In a sharded game, of every world drawn.
static void gen_embed_entity_loops(gen *g, const int from, const int to)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const int owner = prog->owner ? prog->owner->index : -1;
    const bool owned = owner >= 0 && embed_component_kept(g, owner);
    for (int a = 0, at = 0; a < prog->archetypes.count; a++) {
        if (sharded(g)) {
            if (arch_local(g, a)) continue;
            if (at++ < from) continue;
            if (at > to) break;
        }
        // Room for the archetype's rows at once, and its holes' given back: not a call an entity. In a sharded game
        // each entity's place goes in the packet's map as it is written, since some are hidden and one that two
        // worlds have is the later one's.
        if (!sharded(g)) {
            // ...and its rows a chunk at a time, the chunk's entities found once (as gen_embed_rows goes through them)
            gen_embed_tables(g, -1, "    ");
            if (owned) sb_printf(o, "    const uint32_t purr_owner_col = purr_comp_col_%s[purr_a];\n", type_cname(prog->owner));
            sb_put(o, "    uint8_t *purr_rows = purr_packet_entity_rows(out, purr_t->count);\n"
                         "    uint32_t *const purr_place_of = out->place_of_slot, *const purr_slot_of = out->slot_of_place;\n"
                         "    const uint32_t purr_slots = out->slot_count;\n"
                         "    const uint32_t purr_count = purr_t->count, purr_shift = purr_cols->shift, purr_room = 1u << purr_shift;\n");
            if (prog->visibility_state) sb_put(o, "    purr_visibility_walk purr_vis_walk = {0};\n    (void)purr_vis_walk;\n");
            sb_put(o, "    for (uint32_t purr_from = 0; purr_from < purr_count; purr_from += purr_room) {\n"
                         "    const uint32_t purr_n = purr_count - purr_from < purr_room ? purr_count - purr_from : purr_room;\n"
                         "    const purr_entity *const purr_ent = purr_table_column(purr_t, purr_cols, purr_from >> purr_shift, 0);\n");
            if (owned) {
                const int lanes = comp_lanes(prog->owner);
                sb_printf(o, "    const uint8_t *purr_owner[%d] = {0};\n"
                             "    for (uint32_t purr_k = 0; purr_owner_col != UINT16_MAX && purr_k < %du; purr_k++) purr_owner[purr_k] = purr_table_column(purr_t, purr_cols, purr_from >> purr_shift, purr_owner_col + purr_k);\n",
                          lanes > 0 ? lanes : 1, lanes);
                if (comp_sparse(g, owner)) {
                    sb_put(o, "    const uint8_t *const purr_owned = purr_owner_col != UINT16_MAX ? purr_table_column(purr_t, purr_cols, purr_from >> purr_shift, purr_owner_col - 1u) : NULL;\n");
                }
            }
            sb_put(o, "    for (uint32_t purr_r = 0; purr_r < purr_n; purr_r++) {\n"
                         "        const uint32_t i = purr_from + purr_r;\n        (void)i;\n"
                         "        if (purr_row_gone(&purr_ent[purr_r])) continue; // A hole (purr_table_remove)\n"
                         "        const purr_entity e = purr_ent[purr_r];\n        uint32_t flags = 0;\n");
        } else {
            if (prog->visibility_state) sb_put(o, "    {\n    purr_visibility_walk purr_vis_walk = {0};\n");
            sb_printf(o, "    for (uint32_t i = 0; i < w->%s.count; i++) {\n", arch_name(g, a));
            sb_printf(o, "        if (purr_row_gone(%s)) continue; // A hole (purr_table_remove)\n", arch_cell(g, "w", a, 0, "purr_entity", "i", false));
            sb_printf(o, "        const purr_entity e = *%s;\n        uint32_t flags = 0;\n", arch_cell(g, "w", a, 0, "purr_entity", "i", false));
        }
        if (sharded(g)) sb_put(o, "        if (purr_view_hides(w, e)) continue; // Another world drawn has it\n");
        if (prog->visibility_state) {
            if (!sharded(g)) sb_put(o, "        if (purr_any_hidden && purr_visibility_client_hidden_at(w, e, (purr_location){purr_a, i}, &purr_vis_walk)) continue;\n");
            else sb_printf(o, "        if (w->purr_visibility_state.client && purr_visibility_client_hidden_at(w, e, (purr_location){%du, i}, &purr_vis_walk)) continue;\n", (unsigned)a);
        }
        if (sharded(g) ? owner >= 0 && arch_stores(g, a, owner) : owned) {
            const char *type = type_cname(prog->owner);
            const bool far = far_drawn(g, prog->owner);
            if (!sharded(g)) {
                sb_printf(o, "        if (%s) {\n            %s%s o = purr_lanes_%s(purr_owner, purr_r);\n",
                          comp_sparse(g, owner) ? "purr_owned && purr_owned[purr_r]" : "purr_owner_col != UINT16_MAX", far ? "" : "const ", type, type);
            } else {
                if (comp_sparse(g, owner)) sb_printf(o, "        if (%s) {\n", presence_cell(g, "w", a, owner, "i", false));
                else sb_put(o, "        {\n");
                sb_printf(o, "            %s%s o = purr_row_%s(&w->%s, %s, %d, i);\n", far ? "" : "const ", type, type,
                          arch_name(g, a), arch_columns(g, a), arch_column(g, a, owner));
            }
            if (far) sb_printf(o, "            (void)purr_far_drawn_%s(w, e, &o);\n", type);
            sb_printf(o, "            if (!purr_player_is_null(o.%s)) flags |= 2u;\n"
                         "            if (!purr_player_is_null(o.%s) && purr_player_equal(o.%s, me)) flags |= 1u;\n        }\n",
                      field_cname(&prog->owner->fields.items[0]), field_cname(&prog->owner->fields.items[0]),
                      field_cname(&prog->owner->fields.items[0]));
        }
        if (sharded(g)) {
            sb_put(o, "        const uint32_t row[8] = {(uint32_t)e.birth, (uint32_t)(e.birth >> 32), (uint32_t)e.lineage, (uint32_t)(e.lineage >> 32), flags, PURR_PACKET_NONE, PURR_PACKET_NONE, 0u};\n"
                      "        memcpy(purr_packet_grow(out, PURR_PACKET_ENTITY, false), row, sizeof row);\n"
                      "        purr_packet_entity_place(out, e, n);\n        n++;\n    }\n");
            if (prog->visibility_state) sb_put(o, "    }\n");
            sb_printf(o, "    purr_live[%d] += n - purr_at;\n    purr_at = n;\n", a);
        } else {
            // Its slot in the world's table is found once, here, and kept with its place: the packet's parents, the
            // rows' values a tick ago and the heard events' entities are asked by it, with no search (purr_packet_slots).
            // And it is the slot the last packet had at this place wherever the entities are the last packet's, which
            // a read of the slot says: the entity is looked up by its key only where it isn't (purr_packet_slot_hinted)
            sb_put(o, "        const uint32_t purr_slot = purr_packet_slot_hinted(out, &w->entities, e, n);\n"
                      "        if (n < purr_slots) {\n            purr_slot_of[n] = purr_slot;\n"
                      "            if (purr_slot != UINT32_MAX) purr_place_of[purr_slot] = n;\n        }\n"
                      "        const uint32_t row[8] = {(uint32_t)e.birth, (uint32_t)(e.birth >> 32), (uint32_t)e.lineage, (uint32_t)(e.lineage >> 32), flags, PURR_PACKET_NONE, PURR_PACKET_NONE, 0u};\n"
                      "        memcpy(purr_rows + (size_t)(n - purr_at) * PURR_PACKET_ENTITY, row, sizeof row);\n        n++;\n    }\n    }\n");
            sb_put(o, "    out->size -= (purr_count - (n - purr_at)) * PURR_PACKET_ENTITY; // Its holes' rows\n");
            sb_printf(o, "    purr_live[purr_a] = n - purr_at;\n    purr_live[%d + purr_a] = purr_at; // Its first place (gen_embed_rows)\n    purr_at = n;\n    }\n",
                      prog->archetypes.count);
            break;
        }
    }
}

// The functions `fn`_e<run> that write the packet's entities a run of archetypes each (EMBED_RUN), where the match
// has more archetypes than one run: each takes `n` and gives it back
static void gen_embed_entity_runs(gen *g, const char *fn, const char *attributes)
{
    sb *o = &g->c;
    const int count = embed_match_archetypes(g);
    if (count <= EMBED_RUN || !sharded(g)) return;
    for (int from = 0; from < count; from += EMBED_RUN) {
        sb_printf(o, "%s__attribute__((noinline)) static uint32_t %s_e%d(const purr_world *w, %spurr_packet *out, uint32_t n, uint32_t *purr_live)\n{\n"
                     "    uint32_t purr_at = n;\n%s",
                  attributes, fn, from / EMBED_RUN, g->prog->owner ? "const purr_player_id me, " : "",
                  g->prog->owner ? "    (void)me;\n" : "");
        gen_embed_entity_loops(g, from, from + EMBED_RUN);
        sb_put(o, "    return n;\n}\n\n");
    }
}

// The view packet: what views see this frame (purr/embed_game.h says its bytes), as function `fn`. With `heard_wanted`,
// the events this machine heard since the last one (purrc --embed's taps); a dev build's inspector has none
// The stores a packet is written with from here on: `stores` (C), the match's, with this machine's own beside them
static void gen_packet_stores(gen *g, const char *stores)
{
    if (g->prog->local_objects) sb_printf(&g->c, "    if (l) purr_stores_with(purr_beside, %s, (purr_local *)(uintptr_t)l);\n    else ", stores);
    else sb_put(&g->c, "    ");
    sb_printf(&g->c, "purr_stores_use((purr_store *)(uintptr_t)%s);\n", stores);
}

static void gen_packet_view(gen *g, const char *fn, const bool heard_wanted)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const layout_decls types = layout_types(prog);
    // A dev build's inspector's (purr_inspect_match) is made small, not fast: it runs while someone looks at the
    // inspector, and optimizing a big game's for speed was a second of its plumbing's compile
    const bool inspector = strncmp(fn, "purr_inspect", 12) == 0;
    // This machine's local entities a dev build's inspector has in its local packet (purr_inspect_local)
    const bool locals = !inspector && embed_any_local(g);
    bool resume = false;
    if (!inspector && !sharded(g)) {
        for (int i = 0; i < prog->views.count; i++) resume |= prog->views.items[i]->embed_pass != 0;
    }
    // Each component's section, the match's and outside a match the local entities' alone, a function each
    gen_embed_component_functions(g, fn, true, locals, resume);
    if (locals) gen_embed_component_functions(g, fn, false, true, false);
    gen_embed_entity_runs(g, fn, inspector ? "__attribute__((cold, minsize)) " : "");
    sb_printf(o, "%sstatic void %s(const void *world, const void *previous_world, float alpha, const void *local_state,\n"
              "                            uint32_t verified_tick, purr_packet *out)\n{\n"
              "    const purr_world *w = world;\n    const purr_world *previous = previous_world;\n"
              "    const purr_local *l = local_state;\n    (void)previous;\n    (void)l;\n", inspector ? "__attribute__((cold, minsize)) " : "", fn);
    if (resume) {
        // Check before and after the callback: even a previously empty local table may now have rows.
        sb_put(o, "    const bool stable = w != NULL");
        if (locals) {
            for (int a = 0; a < prog->archetypes.count; a++) {
                if (embed_local_archetype(g, a)) sb_printf(o, " && !l->%s.count", arch_name(g, a));
            }
        }
        sb_put(o, ";\n    const bool resume = stable && out->pass_resume && out->pass_size");
        if (prog->owner) sb_printf(o, " && out->pass_player == l->%s.%s.id", type_cname(prog->session),
                                   field_cname(&prog->session->fields.items[1]));
        sb_printf(o, ";\n"
                     "    if (resume) {\n        out->size = out->pass_size;\n        out->sections = out->pass_sections;\n"
                     "        out->entry_count = out->text_size = 0;\n    } else purr_packet_begin_kept(out, 0x%016llXull);\n",
                  (unsigned long long)g->game_hash);
    } else sb_printf(o, "    purr_packet_begin_kept(out, 0x%016llXull);\n", (unsigned long long)g->game_hash);
    const bool heard = heard_wanted && embed_event_count(prog) > 0;
    if (heard) sb_put(o, "    purr_packet_heard_begin(&purr_embed_heard, out, w != NULL);\n");
    if (prog->local_objects) sb_printf(o, "    purr_store purr_beside[%d]; // The match's, with this machine's own beside them\n    (void)purr_beside;\n", prog->shared_structs.count);
    sb_put(o, "    if (!w) {\n        uint32_t n = 0;\n");
    // This machine's local entities and singletons outside a match too, as local state is there before one starts and
    // after it ends (views run on it): the other program shows and reads them, and writes them from what they hold
    if (!inspector && (locals || embed_any_local_singleton(prog))) {
        sb_put(o, "        if (l) {\n");
        if (world_heap(prog, true)) sb_put(o, "            purr_text_use(NULL, (purr_heaps *)(uintptr_t)&l->heap);\n");
        if (prog->local_objects) sb_put(o, "            purr_stores_with(purr_beside, NULL, (purr_local *)(uintptr_t)l);\n");
        sb_put(o, "            const uint64_t mark = purr_scratch_mark();\n");
        if (locals) {
            gen_embed_local_shows(g, "            ");
            gen_embed_local_entities(g, "            ");
            gen_embed_component_sections(g, fn, false, true, "            ");
        }
        gen_packet_local_singletons(g, true, "            ");
        sb_put(o, "            purr_scratch_reset(mark);\n");
        if (prog->local_objects) sb_put(o, "            purr_stores_use(NULL);\n");
        sb_put(o, "        }\n");
    }
    // What the last match came to stays there to be read once it's over, for a winner screen: the singleton that has it,
    // from the world that match left (purr_session_over)
    const decl *result = inspector || !prog->result_marks.count ? NULL : prog->result_marks.items[0].component;
    if (result && layout_index(&types, result) >= 0) {
        const char *name = type_cname(result);
        sb_printf(o, "        if (previous && purr_packet_wants(out, %du)) { // %s\n", layout_index(&types, result), name);
        if (world_heap(prog, false) || world_heap(prog, true)) {
            sb_printf(o, "            purr_text_use(%s, %s);\n", world_heap(prog, false) ? "(purr_heaps *)(uintptr_t)&previous->heap" : "NULL",
                      world_heap(prog, true) ? "l ? (purr_heaps *)(uintptr_t)&l->heap : NULL" : "NULL");
        }
        sb_printf(o, "            const uint64_t mark = purr_scratch_mark();\n            %s value = previous->%s;\n", name, name);
        if (result->plain) sb_put(o, "            purr_stores_use((purr_store *)(uintptr_t)previous->purr_stores);\n");
        const char *made = gen_embed_made(o, result, "            ");
        sb_printf(o, "            memcpy(purr_packet_section(out, PURR_PACKET_SINGLETON, %du, 1, (uint32_t)sizeof %s, NULL), &%s, sizeof %s);\n"
                     "            purr_scratch_reset(mark);\n        }\n", layout_index(&types, result), made, made, made);
    }
    sb_printf(o, "        purr_packet_end(out, 0x%016llXull, false, 0, verified_tick, 1.0f, n);\n        return;\n    }\n",
              (unsigned long long)g->game_hash);
    sb_put(o, "    if (!(alpha >= 0.0f && alpha <= 1.0f)) alpha = 1.0f;\n");
    if (heard) sb_put(o, "    purr_packet_heard_strings(&purr_embed_heard, out); // First, so the heard events' handles are the packet's\n");
    if (world_heap(prog, false) || world_heap(prog, true)) {
        sb_printf(o, "    purr_text_use(%s, %s);\n", world_heap(prog, false) ? "(purr_heaps *)(uintptr_t)&w->heap" : "NULL",
                  world_heap(prog, true) ? "(purr_heaps *)(uintptr_t)&l->heap" : "NULL");
    }
    if (prog->plains.count) gen_packet_stores(g, "w->purr_stores");
    if (predicts_near(g)) { // What this machine doesn't predict is written as confirmed (gen_far_drawn)
        sb_put(o, "    purr_far_verified = out->far_world;\n    purr_far_vprev = out->far_previous;\n    purr_far_valpha = out->far_alpha;\n");
        if (world_heap(prog, false)) sb_put(o, "    purr_text_use_verified(purr_far_verified ? &purr_far_verified->heap : &w->heap);\n");
        if (confirms_objects(g)) sb_put(o, "    purr_stores_use_confirmed(purr_far_verified ? purr_far_verified->purr_stores : w->purr_stores);\n");
    }
    sb_put(o, "    const uint64_t mark = purr_scratch_mark();\n");
    // As a frame's views see them (gen_frame_between)
    gen_gliding_stores(g, "    ", "purr_shown", "w", "previous", "alpha", predicts_near(g) ? "purr_far_verified" : NULL, "purr_far_vprev", "purr_far_valpha");
    if (sharded(g)) { // Every world the frame drew: the host gave the others again (purr_frame_shards)
        sb_put(o, "    const float home_alpha = alpha;\n"
                  "    purr_view_home = (purr_view_worlds){.current = w, .previous = previous, .alpha = alpha,\n"
                  "                                       .verified = out->far_world, .verified_previous = out->far_previous, .verified_alpha = out->far_alpha};\n"
                  "");
    }
    gen_draw_begin(g, true, true);
    // How many of each archetype's entities the packet has, in the archetypes' order: what each component's section
    // has of that archetype's rows (gen_embed_component_functions). In a sharded game, of every world drawn. After
    // them, where a game isn't sharded, each archetype's first place among the packet's entities (gen_embed_rows), and
    // the tables that have rows (gen_embed_tables).
    sb_printf(o, "    uint32_t n = 0;\n    uint32_t purr_at = 0;\n    uint32_t purr_live[%d]%s;\n    (void)purr_at;\n    (void)purr_live;\n",
              sharded(g) ? (prog->archetypes.count ? prog->archetypes.count : 1) : embed_live_words(g), sharded(g) ? " = {0}" : "");
    if (resume) sb_put(o, "    if (resume) {\n        n = out->pass_entities;\n    } else {\n");
    const int owner = prog->owner ? prog->owner->index : -1;
    if (owner >= 0) {
        sb_printf(o, "    const purr_player_id me = l->%s.%s;\n    (void)me;\n", type_cname(prog->session),
                  field_cname(&prog->session->fields.items[1]));
    }
    // Every entity of the match, with its owner's flags: the loops, or where they're in functions the calls
    if (!sharded(g)) {
        gen_embed_live(g);
        sb_put(o, "    purr_packet_slots_same(out, &w->entities, previous ? &previous->entities : NULL);\n");
        if (predicts_near(g)) sb_put(o, "    if (purr_far_verified) purr_packet_far(out, &w->entities, &purr_far_verified->entities, purr_far_vprev ? &purr_far_vprev->entities : NULL);\n");
        sb_put(o, ""
                  "    // The last packet's entities, where they're this one's and as they were (purr_packet, Kept parts)\n"
                  "    uint64_t purr_from = purr_packet_entities_from(&w->entities);\n");
        if (prog->visibility_state) {
            sb_put(o, "    const bool purr_any_hidden = purr_visibility_client_any_hidden(w);\n"
                      "    if (purr_any_hidden) purr_from = 0; // Some are hidden\n");
        }
        if (owner >= 0) {
            sb_put(o, "    purr_from = purr_packet_from(purr_from, me.id);\n");
            if (embed_component_kept(g, owner)) { // Who owns each, by their lanes and, for a sparse one, their presence
                const int sparse = comp_sparse(g, owner);
                gen_embed_tables(g, owner, "    ");
                if (far_drawn(g, prog->owner)) { // ...and the confirmed world's, whose owners the far ones have
                    sb_printf(o, "        if (purr_far_verified) {\n"
                                 "            const uint32_t purr_far_col = purr_comp_col_purr_far[purr_a];\n"
                                 "            if (!out->far_same) purr_from = 0;\n"
                                 "            if (purr_far_col != UINT16_MAX) purr_from = purr_packet_columns_from_hashed(purr_from, purr_t, purr_cols, purr_far_col - 1u, 1u);\n"
                                 "            purr_from = purr_packet_columns_from(purr_from, purr_arch_table_c(purr_far_verified, purr_a), purr_cols, purr_col, %du);\n        }\n",
                              comp_lanes(prog->owner));
                }
                sb_printf(o, "        purr_from = purr_packet_columns_from(purr_from, purr_t, purr_cols, purr_col%s, %du);\n    }\n",
                          sparse ? " - 1u" : "", comp_lanes(prog->owner) + sparse);
            }
        }
        sb_printf(o, "    if (!purr_packet_entities_kept(out, purr_from, purr_live, %du, &n)) {\n"
                     "    purr_packet_slots(out, purr_entity_slots_used(&w->entities));\n", embed_live_words(g));
    }
    gen_embed_worlds_begin(g);
    const int match_archetypes = embed_match_archetypes(g);
    if (match_archetypes <= EMBED_RUN || !sharded(g)) {
        gen_embed_entity_loops(g, 0, match_archetypes);
    } else {
        for (int from = 0; from < match_archetypes; from += EMBED_RUN) {
            sb_printf(o, "    n = %s_e%d(w, %sout, n, purr_live);\n", fn, from / EMBED_RUN, owner >= 0 ? "me, " : "");
        }
    }
    gen_embed_worlds_end(g);
    // Where a place is asked of the packet after this (a parent's, a heard event's entity's), its map is made of the
    // rows just written, then and not before
    if (!sharded(g)) {
        sb_printf(o, "    purr_packet_entities_keep(out, purr_from, purr_live, %du, n);\n    }\n    purr_packet_entities_placed(out, n);\n",
                  embed_live_words(g));
    }
    // Parents, now every entity has its place: the hierarchy's own nodes gone through, each child's row given its
    // parent's place, and not every entity asked whether it has one. An entity with no node, or under none, keeps the
    // NONE its row was written with; a node whose entity the packet hasn't got is passed over.
    if (prog->hierarchy[0] && !sharded(g)) {
        const int nodes = prog->hierarchy[0]->fields.items[0].type.decl->index;
        sb_printf(o, "    if (!purr_packet_parents_kept(out, purr_packet_list_from(w->purr_hierarchy.nodes.entries))) {\n"
                     "        const purr_map purr_nodes = w->purr_hierarchy.nodes;\n"
                     "        for (int32_t k = 0, purr_n = purr_map_entries(purr_nodes); k < purr_n; k++) {\n"
                     "            const purr_map%d_entry *node = purr_map_entry(purr_nodes, k, &purr_map%d_kind);\n"
                     "            if (!purr_map_live(node) || purr_entity_is_null(node->value.parent)) continue;\n"
                     "            const uint32_t child = purr_packet_slot_place(out, purr_entity_slot_index(&w->entities, node->key));\n"
                     "            if (child == PURR_PACKET_NONE) continue;\n"
                     "            const uint32_t parent = purr_packet_slot_place(out, purr_entity_slot_index(&w->entities, node->value.parent));\n"
                     "            purr_packet_parent(out, child, parent);\n"
                     "        }\n    }\n", nodes, nodes);
    } else if (prog->hierarchy[0]) {
        // In a sharded game, as the world that owns each has it (purr_view_parent_of)
        sb_printf(o, "    for (uint32_t k = 0; k < n; k++) {\n"
                     "        uint32_t row[8];\n        uint8_t *at = out->bytes + PURR_PACKET_HEADER + (size_t)k * PURR_PACKET_ENTITY;\n"
                     "        memcpy(row, at, sizeof row);\n"
                     "        const purr_entity parent = purr_%sparent_of(w, (purr_entity){(uint64_t)row[0] | (uint64_t)row[1] << 32, (uint64_t)row[2] | (uint64_t)row[3] << 32});\n"
                     "        row[6] = purr_packet_find_entity(out, parent);\n        memcpy(at, row, sizeof row);\n    }\n",
                  sharded(g) ? "view_" : "");
    }
    // ...then this machine's local entities the other program shows, after them
    if (locals) {
        gen_embed_local_shows(g, "    ");
        gen_embed_local_entities(g, "    ");
    }
    // Each component's rows and values, the match's blended as views see them and the local entities' as they are; then
    // its local fields
    gen_embed_component_sections(g, fn, true, locals, "    ");
    if (resume) {
        // Strings in the prefix would share their indices with the hearing. Save only self-contained bytes.
        sb_put(o, "    if (stable && !out->pass_local_rows && !out->entry_count) {\n"
                  "        out->pass_size = out->size;\n        out->pass_entities = n;\n"
                  "        out->pass_sections = out->sections;\n");
        if (owner >= 0) sb_put(o, "        out->pass_player = me.id;\n");
        sb_put(o, "    }\n    }\n");
    }
    // The match's singletons, blended, and their local fields; and this machine's local singletons, as they are, for
    // the other program to read as any singleton (a SINGLETON section of the local singleton's type). A dev build's
    // inspector has them in its local packet instead (purr_inspect_local).
    if (!inspector) gen_packet_local_singletons(g, false, "    ");
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (layout_index(&types, d) < 0 || d->is_local) continue;
        const char *name = type_cname(d);
        sb_printf(o, "    if (purr_packet_wants(out, %du)) { // %s\n        %s value = w->%s;\n", layout_index(&types, d), name, name, name);
        if (far_singleton(g, d)) sb_printf(o, "        %spurr_far_singleton_%s(w, &value)%s\n", decl_blends(d) ? "if (!" : "(void)", name, decl_blends(d) ? ")" : ";");
        if (decl_blends(d)) {
            if (blend_reads_heap(d)) sb_printf(o, "        purr_blend_owned_%s(&value, previous ? &previous->%s : NULL, alpha, previous, w);\n", name, name);
            else sb_printf(o, "        purr_blend_%s(&value, previous ? &previous->%s : NULL, alpha);\n", name, name);
        }
        if (decl_corrects(d) && !inspector) sb_printf(o, "        if (!out->verified) purr_correct_packet_%s(l, w, &value);\n", name);
        const char *made = gen_embed_made(o, d, "        ");
        sb_printf(o, "        memcpy(purr_packet_section(out, PURR_PACKET_SINGLETON, %du, 1, (uint32_t)sizeof %s, NULL), &%s, sizeof %s);\n    }\n",
                  layout_index(&types, d), made, made, made);
        if (d->local_part) gen_packet_fields(g, &types, d, "    ");
    }
    // What this machine heard since the last packet the other program took
    if (heard) sb_printf(o, "    purr_packet_heard_write(&purr_embed_heard, out, %s);\n", sharded(g) ? "NULL" : "&w->entities");
    if (far_reads(g)) {
        sb_put(o, "    w = world;\n");
        gen_draw_end(g, true);
    }
    // The other worlds were for this packet alone, as for a frame
    if (sharded(g)) sb_put(o, "    purr_view_more_count = 0u;\n    purr_view_home = (purr_view_worlds){0};\n    purr_view_drop_grids();\n");
    if (predicts_near(g)) sb_put(o, "    purr_far_verified = purr_far_vprev = NULL;\n");
    if (prog->objects_glide) sb_put(o, "    purr_gliding_end(&purr_shown);\n");
    if ((prog->objects_glide && sharded(g)) || (prog->local_objects && prog->plains.count)) {
        sb_put(o, "    purr_stores_use((purr_store *)(uintptr_t)w->purr_stores);\n");
        if (confirms_objects(g)) sb_put(o, "    purr_stores_use_confirmed(w->purr_stores);\n");
    }
    sb_printf(o, "    purr_scratch_reset(mark);\n"
                 "    purr_packet_end(out, 0x%016llXull, true, (uint32_t)w->Time.tick, verified_tick, alpha, n);\n}\n\n",
              (unsigned long long)g->game_hash);
}

// ---------------------------------------------------------------------------
// Local state another program writes (purr_embed_game.write_local, purr_embed_local_value): a local part's value, or a
// wholly local singleton's, as the view packet has one, its text and containers in what follows it (as a command's:
// a u32 count, its {offset, length} entries, their bytes), each a handle of its entry's place + 1, 0 for empty, and
// PURR_EMBED_KEEP for one the other program leaves as it is. Everything is checked as it's read; what's made is the
// scratch area's until the whole value is, and then goes into the local state field by field.

// Whether a field of type `t` keeps what it has, whatever another program gives: C's resident state, a mesh or a
// model, a function, and Purr's own structs (Random...), which no other program says. Inside a list, a map or a grid
// such a value is zero. Unity's objects are numbers, given as any value.
static bool embed_kept(const type t)
{
    switch (t.kind) {
    case TY_RESIDENT:
    case TY_MESH:
    case TY_ACTION:
        return true;
    case TY_STRUCT:
        return t.decl->is_shared || (t.decl->builtin && !t.decl->optional_of);
    case TY_ARRAY:
        return embed_kept(t.decl->fields.items[0].type);
    default:
        return false;
    }
}

// Whether a value of `t` given by another program needs more than its bytes: text and containers made of what
// follows it, a bool or a char made one of its values, a kept field zeroed
static bool embed_needs_make(const type t)
{
    if (embed_kept(t)) return true;
    switch (t.kind) {
    case TY_BOOL:
    case TY_CHAR:
    case TY_STRING:
    case TY_LIST:
    case TY_MAP:
    case TY_SET:
    case TY_GRID:
        return true;
    case TY_ARRAY:
        return embed_needs_make(t.decl->fields.items[0].type);
    case TY_STRUCT:
        for (int i = 0; i < t.decl->fields.count; i++) {
            if (embed_needs_make(t.decl->fields.items[i].type)) return true;
        }
        return false;
    default:
        return false;
    }
}

// ...and whether one goes into the local state other than by its bytes: it holds text, containers or kept fields
static bool embed_needs_put(const type t)
{
    if (embed_kept(t)) return true;
    switch (t.kind) {
    case TY_STRING:
    case TY_LIST:
    case TY_MAP:
    case TY_SET:
    case TY_GRID:
        return true;
    case TY_ARRAY:
        return embed_needs_put(t.decl->fields.items[0].type);
    case TY_STRUCT:
        for (int i = 0; i < t.decl->fields.count; i++) {
            if (embed_needs_put(t.decl->fields.items[i].type)) return true;
        }
        return false;
    default:
        return false;
    }
}

// What a value given can reach: its structs (by value, in lists, maps and grids) and its containers
typedef struct embed_reach {
    decl_list structs, lists, maps, grids;
} embed_reach;

static bool embed_reached(const decl_list *list, const decl *d)
{
    for (int i = 0; i < list->count; i++) {
        if (list->items[i] == d) return true;
    }
    return false;
}

static void embed_reach_type(embed_reach *r, const type t)
{
    if (embed_kept(t)) return;
    decl_list *into = t.kind == TY_STRUCT ? &r->structs : t.kind == TY_LIST ? &r->lists
                    : t.kind == TY_MAP || t.kind == TY_SET ? &r->maps : t.kind == TY_GRID ? &r->grids : NULL;
    if (t.kind == TY_ARRAY) {
        embed_reach_type(r, t.decl->fields.items[0].type);
        return;
    }
    if (!into || embed_reached(into, t.decl)) return;
    vec_push(*into, t.decl);
    for (int i = 0; i < t.decl->fields.count; i++) embed_reach_type(r, t.decl->fields.items[i].type);
}

// A value of `t` at `lv` (C, an lvalue) made what it says: its handles the scratch area's text and containers, its
// bools and chars values of theirs, kept fields zero. Sets `ok` false for what isn't what it says.
static void embed_make_value(sb *o, const type t, const char *lv, const char *from, const char *indent, const int depth)
{
    if (!embed_needs_make(t)) return;
    if (embed_kept(t)) {
        sb_printf(o, "%smemset(&%s, 0, sizeof %s);\n", indent, lv, lv);
        return;
    }
    switch (t.kind) {
    case TY_BOOL: sb_printf(o, "%spurr_embed_said_bool(&%s);\n", indent, lv); return;
    case TY_CHAR: sb_printf(o, "%spurr_embed_said_char(&%s);\n", indent, lv); return;
    case TY_STRING:
        sb_printf(o, "%s{\n%s    purr_str s = {0};\n%s    ok = ok && purr_embed_said_text(%s, (uint32_t)%s.at, &s);\n"
                     "%s    %s = ok && s.bytes > 0 ? purr_text_temp(s) : (purr_text){0};\n%s}\n",
                  indent, indent, indent, from, lv, indent, lv, indent);
        return;
    case TY_LIST: sb_printf(o, "%sok = ok && purr_embed_unlist%d(&%s, %s);\n", indent, t.decl->index, lv, from); return;
    case TY_MAP:
    case TY_SET: sb_printf(o, "%sok = ok && purr_embed_unmap%d(&%s, %s);\n", indent, t.decl->index, lv, from); return;
    case TY_GRID: sb_printf(o, "%sok = ok && purr_embed_un_%s(&%s, %s);\n", indent, grid_shape_name(t.decl), lv, from); return;
    case TY_STRUCT: sb_printf(o, "%sok = ok && purr_embed_make_%s(&%s, %s);\n", indent, type_cname(t.decl), lv, from); return;
    case TY_ARRAY: {
        sb inner = {0}, element = {0};
        sb_printf(&inner, "%s    ", indent);
        sb_printf(&element, "%s.at[purr_a%d]", lv, depth);
        sb_printf(o, "%sfor (int32_t purr_a%d = 0; ok && purr_a%d < %d; purr_a%d++) {\n", indent, depth, depth, t.decl->array_length, depth);
        embed_make_value(o, t.decl->fields.items[0].type, element.data, from, inner.data, depth + 1);
        sb_printf(o, "%s}\n", indent);
        return;
    }
    default: return;
    }
}

// The made value `made` of `t` into `cell` (C lvalues), `said` what was given, `where` (C) the `where` of the memory
// the cell is in (purr/text.h): a kept field stays as it is, and so does text or a container given as
// PURR_EMBED_KEEP; text and containers are that memory's own copies, as an assignment makes them; the rest is the
// made value's bytes.
static void embed_put_value(sb *o, const type t, const char *cell, const char *made, const char *said, const char *where,
                            const char *indent, const int depth)
{
    if (embed_kept(t)) return;
    if (!embed_needs_put(t)) {
        sb_printf(o, "%s%s = %s;\n", indent, cell, made);
        return;
    }
    switch (t.kind) {
    case TY_STRING:
        sb_printf(o, "%sif ((uint32_t)%s.at != PURR_EMBED_KEEP) purr_text_set(&%s, purr_text_view(%s), %s);\n", indent, said,
                  cell, made, where);
        return;
    case TY_LIST:
        sb_printf(o, "%sif ((uint32_t)%s.at != PURR_EMBED_KEEP) purr_list%d_assign(&%s, %s, %s);\n", indent, said,
                  t.decl->index, cell, made, where);
        return;
    case TY_MAP:
    case TY_SET:
        sb_printf(o, "%sif (purr_embed_said_map(&%s) != PURR_EMBED_KEEP) purr_map%d_assign(&%s, %s, %s);\n", indent, said,
                  t.decl->index, cell, made, where);
        return;
    case TY_GRID:
        sb_printf(o, "%sif ((uint32_t)%s.at != PURR_EMBED_KEEP) purr_grid_set(&%s, %s, &%s, %s);\n", indent, said, cell, made,
                  grid_shape_name(t.decl), where);
        return;
    case TY_STRUCT:
        sb_printf(o, "%spurr_embed_put_%s(&%s, &%s, &%s, %s);\n", indent, type_cname(t.decl), cell, made, said, where);
        return;
    case TY_ARRAY: {
        sb inner = {0}, c = {0}, m = {0}, s = {0};
        sb_printf(&inner, "%s    ", indent);
        sb_printf(&c, "%s.at[purr_p%d]", cell, depth);
        sb_printf(&m, "%s.at[purr_p%d]", made, depth);
        sb_printf(&s, "%s.at[purr_p%d]", said, depth);
        sb_printf(o, "%sfor (int32_t purr_p%d = 0; purr_p%d < %d; purr_p%d++) {\n", indent, depth, depth, t.decl->array_length, depth);
        embed_put_value(o, t.decl->fields.items[0].type, c.data, m.data, s.data, where, inner.data, depth + 1);
        sb_printf(o, "%s}\n", indent);
        return;
    }
    default: return;
    }
}

// What an input set since the last Sample keeps of `was` (C lvalues of `t`): each bool that was true, so a press that
// began and ended between two ticks is in one. Inside a T? nothing is kept, as it may have no value now.
static void embed_keep_pressed(sb *o, const type t, const char *lv, const char *was, const char *indent, const int depth)
{
    if (t.kind == TY_BOOL) {
        sb_printf(o, "%s%s = %s || %s;\n", indent, lv, lv, was);
    } else if (t.kind == TY_STRUCT && !embed_kept(t)) {
        for (int i = 0; i < t.decl->fields.count; i++) {
            sb to = {0}, from = {0};
            sb_printf(&to, "%s.%s", lv, field_cname(&t.decl->fields.items[i]));
            sb_printf(&from, "%s.%s", was, field_cname(&t.decl->fields.items[i]));
            embed_keep_pressed(o, t.decl->fields.items[i].type, to.data, from.data, indent, depth);
        }
    } else if (t.kind == TY_ARRAY) {
        sb to = {0}, from = {0}, inner = {0}, lines = {0};
        sb_printf(&to, "%s.at[purr_b%d]", lv, depth);
        sb_printf(&from, "%s.at[purr_b%d]", was, depth);
        sb_printf(&inner, "%s    ", indent);
        embed_keep_pressed(&lines, t.decl->fields.items[0].type, to.data, from.data, inner.data, depth + 1);
        if (!lines.len) return;
        sb_printf(o, "%sfor (int32_t purr_b%d = 0; purr_b%d < %d; purr_b%d++) {\n%s%s}\n", indent, depth, depth, t.decl->array_length, depth,
                  lines.data, indent);
    }
}

// A [Gather] field of local singleton `d`, about to be written `made` (a C lvalue) over `cell`: with what was written
// since the last sample, a bool true in any of those writes and a number their sum (purr_input_taken lets them go). A bool
// written false and then true since a sample had it true is false in the next one, as a button is (purr_button_sent): what
// reads `.down` of it hears that it was let go and pressed again
static void embed_gather(sb *o, const decl *d, const field *f, const char *made, const char *cell, const char *indent)
{
    const char *name = type_cname(d);
    if (f->type.kind == TY_BOOL) {
        const char *of = field_cname(f);
        sb_printf(o, "%sl->purr_again_%s.%s |= %s && !l->purr_gathered_%s.%s && l->purr_taken_%s.%s;\n", indent, name, of, made, name, of, name, of);
        sb_printf(o, "%sl->purr_gathered_%s.%s = %s;\n%sif (l->purr_gathering_%s) %s = %s || %s;\n", indent, name, of, made, indent, name, made,
                  made, cell);
        sb_printf(o, "%sif (l->purr_again_%s.%s) %s = false;\n", indent, name, of, made);
        return;
    }
    const int dim = type_dim(f->type);
    for (int i = 0; i < dim; i++) {
        const char *part = dim == 1 ? "" : i == 0 ? ".x" : i == 1 ? ".y" : ".z";
        if (f->type.kind == TY_INT) {
            sb_printf(o, "%s%s%s = (int32_t)((uint32_t)%s%s + (uint32_t)%s%s);\n", indent, made, part, made, part, cell, part);
        } else {
            sb_printf(o, "%s%s%s += %s%s;\n", indent, made, part, cell, part);
        }
    }
}

// The [Accumulate] fields of input `d`, just set to what's in `made` (C): what was set since the last Sample (`given`)
// adds to them, until one takes it (purr_input_taken), and `set`, which the next one starts from if nothing is set by
// then, has none. One that's no number adds nothing, as in a tick's input
static void embed_accumulate(sb *o, const decl *d, const char *set, const char *given)
{
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (!field_accumulates(f)) continue;
        sb to = {0}, from = {0};
        const char *cell = field_cname(f);
        sb_printf(&to, "%s.%s", given, cell);
        sb_printf(&from, "made.%s", cell);
        sb_printf(o, "        %s.%s = (%s){0};\n", set, cell, c_type(f->type));
        gen_add_movement(o, f->type, to.data, from.data, "        ");
        sb_printf(o, "        made.%s = %s;\n", cell, to.data);
    }
}

// The input another program sets: what the next Sample starts from
// (`d`: the game's, or with several each of them, and `place` its place among those)
static void gen_embed_write_input(gen *g, const decl *d, const int index, const int place)
{
    sb *o = &g->c;
    const char *name = type_cname(d);
    const type t = {TY_STRUCT, (decl *)d};
    sb_printf(o, "    case %d: { // " STR_FMT ", %s input to send\n        if (size < sizeof(%s)) break;\n        %s made;\n"
                 "        memcpy(&made, value, sizeof made);\n"
                 "        const purr_embed_said from = {(const uint8_t *)value + sizeof made, size - (uint32_t)sizeof made, false};\n"
                 "        (void)from;\n        ok = true;\n",
              index, STR_ARG(d->qualified), d->sent_in ? "an" : "the", name, name);
    for (int k = 0; k < d->fields.count; k++) {
        sb lv = {0};
        sb_printf(&lv, "made.%s", field_cname(&d->fields.items[k]));
        embed_make_value(o, d->fields.items[k].type, lv.data, "&from", "        ", 0);
    }
    sb kept = {0};
    if (d->sent_in) { // The others stay as they are: their defaults until they're set
        sb_put(o, "        if (!ok) break;\n        if (!l->purr_input_is_given) l->purr_input_given = l->purr_input_set = ");
        gen_value(g, o, d->sent_in, NULL, 0);
        sb_printf(o, ";\n        l->purr_input_set.%s = made;\n", name);
        sb was = {0}, set = {0};
        sb_printf(&was, "l->purr_input_given.%s", name);
        sb_printf(&set, "l->purr_input_set.%s", name);
        embed_accumulate(o, d, set.data, was.data);
        embed_keep_pressed(&kept, t, "made", was.data, "            ", 0);
        if (kept.len) sb_printf(o, "        if (l->purr_input_is_new[%d]) {\n%s        }\n", place, kept.data);
        sb_printf(o, "        l->purr_input_given.%s = made;\n        l->purr_input_is_given = l->purr_input_is_new[%d] = true;\n"
                     "        break;\n    }\n", name, place);
        return;
    }
    sb_put(o, "        if (!ok) break;\n        l->purr_input_set = made;\n");
    embed_accumulate(o, d, "l->purr_input_set", "l->purr_input_given");
    embed_keep_pressed(&kept, t, "made", "l->purr_input_given", "            ", 0);
    if (kept.len) sb_printf(o, "        if (l->purr_input_is_new) {\n%s        }\n", kept.data);
    sb_put(o, "        l->purr_input_given = made;\n        l->purr_input_is_given = l->purr_input_is_new = true;\n"
              "        break;\n    }\n");
}

#include "plain_write_codegen.inc"

// Whether the local part or local singleton `d` is one another program writes: one of the layout's
static bool embed_writable(const layout_decls *types, const decl *d)
{
    return layout_index(types, d) >= 0;
}

// Whether a debugger writes field `f` of the match's (write_match_field): Purr's own hidden fields, a C library's
// state and what embed_kept keeps are Purr's and that library's
static bool embed_match_field(const field *f)
{
    return !f->hidden && !f->is_local && !f->native && !embed_kept(plain_type(f->type));
}

static bool embed_match_fields(const decl *d)
{
    for (int k = 0; k < d->fields.count; k++) {
        if (embed_match_field(&d->fields.items[k])) return true;
    }
    return false;
}

// A reference whose entity's place the code reads, and that no code writes (field.places): the entities the prefabs'
// text names in it were made with their Transform for that, and another may have none, whose place would read as
// no place at all. Such a one is refused: `value` is an entity, or a list or an array of them
static void embed_check_places(sb *o, const type t, const char *value)
{
    if (type_is_entity(t)) {
        sb_printf(o, "        if (!purr_embed_placed(w, %s)) {\n            ok = false;\n            break;\n        }\n", value);
    } else if (t.kind == TY_LIST) {
        sb_printf(o, "        for (int32_t i = 0; ok && i < purr_list_count(%s); i++) {\n"
                     "            const purr_entity *named = purr_list_at(%s, i, sizeof(purr_entity));\n"
                     "            ok = named && purr_embed_placed(w, *named);\n        }\n        if (!ok) break;\n", value, value);
    } else if (t.kind == TY_ARRAY) {
        sb_printf(o, "        for (int32_t i = 0; ok && i < %d; i++) ok = purr_embed_placed(w, %s.at[i]);\n        if (!ok) break;\n",
                  t.decl->array_length, value);
    }
}

// The same change made of a match that's between two ticks (purr_embed_game.edit_match_field), with what a tick's end
// does of one of its own (gen_changes, purr_world_tick_on): what's watched is kept before it, the match's handlers run
// on what changed until nothing more does, and what local ones hear is recorded as a tick's is. What those handlers
// spawned is named by the identity clock, which the next tick's own spawns have another of.
static void gen_embed_match_edit(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const bool hears = program_hears(prog), reacts = program_reacts(prog), watches = program_watches(prog);
    sb_put(o, "static bool purr_embed_edit_match_field(void *world, int32_t type, uint32_t offset, uint64_t birth, uint64_t lineage,\n"
              "                                        const void *value, uint32_t size, purr_event_log *events)\n{\n"
              "    purr_world *w = world;\n    if (!w) return false;\n    (void)events;\n");
    if (hears) sb_put(o, "    purr_event_log *const heard = purr_listening;\n    purr_listening = events;\n"
                         "    if (events) __atomic_add_fetch(&purr_listeners, 1u, __ATOMIC_RELAXED);\n");
    if (watches) sb_put(o, "    if (events) purr_changes_begin(w);\n");
    if (reacts) sb_put(o, "    purr_reacts_begin(w);\n");
    sb_put(o, "    const bool ok = purr_embed_write_match_field(world, type, offset, birth, lineage, value, size);\n");
    if (reacts) {
        sb_put(o, "    purr_heaps *const was[2] = {purr_world_heaps[PURR_IN_MATCH], purr_world_heaps[PURR_IN_LOCAL]};\n");
        sb_printf(o, "    if (ok%s) {\n", prog->uses_finish ? " && !w->purr_match_finish.finished" : "");
        if (prog->assets.count) sb_put(o, "        purr_pack_use();\n");
        if (prog->uses_heap) sb_put(o, "        purr_text_use(&w->heap, NULL);\n");
        sb_put(o, "        purr_react(w);\n"
                  "        if (++w->purr_identity_clock == 0u) { fputs(\"purr: entity identity clock exhausted\\n\", stderr); abort(); }\n");
        gen_store_clock(g, o, "        ", "w");
        if (prog->uses_shared) sb_put(o, "        purr_reclaim_all_stores(w);\n");
        sb_put(o, "    }\n    purr_text_use(was[0], was[1]);\n");
    }
    if (watches) sb_put(o, "    if (ok && events) purr_changes_end(w);\n");
    if (hears) {
        if (g->heard_rows.count) sb_put(o, "    if (ok && events) purr_hear_rows(w, events);\n");
        sb_put(o, "    if (events) __atomic_sub_fetch(&purr_listeners, 1u, __ATOMIC_RELAXED);\n    purr_listening = heard;\n");
    }
    sb_put(o, "    return ok;\n}\n\n");
}

// The writers of a game with nothing of theirs to write: the local state's (`local`), the match's (`match`)
static void gen_embed_no_writes(gen *g, const bool local, const bool match)
{
    sb *o = &g->c;
    if (local) {
        sb_put(o, "static bool purr_embed_write_local(void *local_state, int32_t type, uint64_t birth, uint64_t lineage, const void *value,\n"
                  "                                   uint32_t size)\n{\n"
                  "    (void)local_state;\n    (void)type;\n    (void)birth;\n    (void)lineage;\n    (void)value;\n    (void)size;\n"
                  "    return false;\n}\n\n"
                  "static bool purr_embed_write_local_field(void *local_state, int32_t type, uint32_t offset, uint64_t birth, uint64_t lineage,\n"
                  "                                         const void *value, uint32_t size)\n{\n"
                  "    (void)local_state;\n    (void)type;\n    (void)offset;\n    (void)birth;\n    (void)lineage;\n"
                  "    (void)value;\n    (void)size;\n    return false;\n}\n\n"
                  "static bool purr_embed_read_local_field(const void *local_state, int32_t type, uint32_t offset, uint64_t birth, uint64_t lineage,\n"
                  "                                        purr_packet *out)\n{\n"
                  "    (void)local_state;\n    (void)type;\n    (void)offset;\n    (void)birth;\n    (void)lineage;\n"
                  "    (void)out;\n    return false;\n}\n\n");
    }
    if (match) {
        sb_put(o, "static bool purr_embed_write_match_field(void *world, int32_t type, uint32_t offset, uint64_t birth, uint64_t lineage,\n"
                  "                                         const void *value, uint32_t size)\n{\n"
                  "    (void)world;\n    (void)type;\n    (void)offset;\n    (void)birth;\n    (void)lineage;\n"
                  "    (void)value;\n    (void)size;\n    return false;\n}\n\n");
        gen_embed_match_edit(g);
    }
}

// Plain field kinds handled by the shared table-driven match field editor: 0 = raw bytes, 1 = bool, 2 = char, -1 = specialized.
static int embed_match_plain_kind(const field *f)
{
    if (!embed_match_field(f) || f->places || embed_needs_put(f->type)) return -1;
    if (!embed_needs_make(f->type)) return 0;
    if (f->type.kind == TY_BOOL) return 1;
    if (f->type.kind == TY_CHAR) return 2;
    return -1;
}

// A debugger's change of a field of the match (purr_embed_game.write_match_field): the field at `offset` of one of
// `matched`, a component of the entity birth/lineage or a singleton, made of what's given as write_local_field makes
// a local one (its text and containers in what follows it), then put in the world's own memory as the game's
// assignment puts it there (decl_where). A field of plain bytes takes its size exactly; one that holds text or
// containers, its value and then what follows.
static void gen_embed_match_writes(gen *g, const decl_list *matched)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    if (!matched->count) {
        gen_embed_no_writes(g, false, true);
        return;
    }
    const layout_decls types = layout_types(prog);
    bool places = false;
    for (int i = 0; i < matched->count; i++) {
        for (int k = 0; k < matched->items[i]->fields.count; k++) places |= matched->items[i]->fields.items[k].places;
    }
    if (places) {
        sb_put(o, "// Whether a reference the code asks a place of can name `e`: no entity, or one that has a Transform\n"
                  "static bool purr_embed_placed(const purr_world *w, const purr_entity e)\n{\n"
                  "    return !purr_entity_alive(&w->entities, e) || purr_has_Transform(w, e);\n}\n\n");
    }
    bool *const has_special = arena_alloc((size_t)(matched->count + 1));
    int plain_types = 0, plain_fields = 0, special_types = 0;
    bool any_plain_comp = false;
    for (int i = 0; i < matched->count; i++) {
        const decl *d = matched->items[i];
        const bool can_plain = d->kind != DECL_COMPONENT || !d->has_preparation_state;
        int plain = 0, special = 0;
        for (int k = 0; k < d->fields.count; k++) {
            const field *f = &d->fields.items[k];
            if (!embed_match_field(f)) continue;
            if (can_plain && embed_match_plain_kind(f) >= 0) plain++;
            else special++;
        }
        if (plain > 0) {
            plain_types++;
            plain_fields += plain;
            if (d->kind == DECL_COMPONENT && comp_stored_count(g, d->index) > 0) any_plain_comp = true;
        }
        if (special > 0) {
            has_special[i] = true;
            special_types++;
        }
    }
    if (plain_types > 0) {
        // (`offset`: its place in what the other program is shown, `at`: in the match's own, whose lists may be objects)
        sb_put(o, "typedef struct purr_embed_edit_field {\n    uint32_t offset;\n    uint32_t at;\n    uint32_t size;\n    uint8_t kind;\n} purr_embed_edit_field;\n"
                  "typedef struct purr_embed_edit_type {\n    int32_t type;\n    uint32_t first;\n    uint32_t count;\n"
                  "    uint32_t offset_or_size;\n    const uint16_t *cols;\n    uint16_t lanes;\n    uint16_t width;\n    uint8_t flags;\n} purr_embed_edit_type;\n\n");
        sb_printf(o, "static const purr_embed_edit_field purr_embed_edit_fields[%d] = {\n", plain_fields);
        for (int i = 0; i < matched->count; i++) {
            const decl *d = matched->items[i];
            if (d->kind == DECL_COMPONENT && d->has_preparation_state) continue;
            const char *name = type_cname(d);
            for (int k = 0; k < d->fields.count; k++) {
                const field *f = &d->fields.items[k];
                const int kind = embed_match_plain_kind(f);
                if (kind < 0) continue;
                sb_printf(o, "    {(uint32_t)offsetof(%s, %s), (uint32_t)offsetof(%s, %s), (uint32_t)sizeof(%s), %uu},\n",
                          embed_ctype(d), field_cname(f), name, field_cname(f), elem_ctype(f->type), (unsigned)kind);
            }
        }
        sb_put(o, "};\n");
        sb_printf(o, "static const purr_embed_edit_type purr_embed_edit_types[%d] = {\n", plain_types);
        uint32_t field_at = 0;
        for (int i = 0; i < matched->count; i++) {
            const decl *d = matched->items[i];
            if (d->kind == DECL_COMPONENT && d->has_preparation_state) continue;
            uint32_t count = 0;
            for (int k = 0; k < d->fields.count; k++) {
                if (embed_match_plain_kind(&d->fields.items[k]) >= 0) count++;
            }
            if (!count) continue;
            const char *name = type_cname(d);
            const bool component = d->kind == DECL_COMPONENT;
            const bool stored = component && comp_stored_count(g, d->index) > 0;
            const unsigned flags = (component ? 1u : 0u) | (component && comp_sparse(g, d->index) ? 2u : 0u);
            if (component) {
                sb_printf(o, "    {%d, %uu, %uu, (uint32_t)sizeof(%s), %s%s, %du, %du, %uu},\n",
                          layout_index(&types, d), field_at, count, name,
                          stored ? "purr_comp_col_" : "NULL", stored ? name : "",
                          comp_lanes(d), comp_width(d), flags);
            } else {
                sb_printf(o, "    {%d, %uu, %uu, (uint32_t)offsetof(purr_world, %s), NULL, 0u, 0u, 0u},\n",
                          layout_index(&types, d), field_at, count, name);
            }
            field_at += count;
        }
        sb_put(o, "};\n\n");
        sb_printf(o, "__attribute__((noinline)) static bool purr_embed_edit_plain(purr_world *w, purr_entity e, int32_t type, uint32_t offset, const void *value, uint32_t size)\n{\n"
                     "    const purr_embed_edit_type *td = NULL;\n"
                     "    for (uint32_t i = 0; i < %du; i++) {\n"
                     "        if (purr_embed_edit_types[i].type == type) { td = &purr_embed_edit_types[i]; break; }\n    }\n"
                     "    if (!td) return false;\n"
                     "    const bool component = (td->flags & 1u) != 0u;\n"
                     "    if (component ? (!e.birth && !e.lineage) : (e.birth || e.lineage)) return false;\n"
                     "    const purr_embed_edit_field *f = NULL;\n"
                     "    for (uint32_t i = 0; i < td->count; i++) {\n"
                     "        if (purr_embed_edit_fields[td->first + i].offset == offset) { f = &purr_embed_edit_fields[td->first + i]; break; }\n    }\n"
                     "    if (!f || size != f->size) return false;\n"
                     "    if (!component) {\n"
                     "        uint8_t *const dst = (uint8_t *)w + td->offset_or_size + f->at;\n"
                     "        memcpy(dst, value, size);\n"
                     "        if (f->kind == 1u) purr_embed_said_bool(dst);\n"
                     "        else if (f->kind == 2u) { int32_t ch; memcpy(&ch, dst, sizeof ch); purr_embed_said_char(&ch); memcpy(dst, &ch, sizeof ch); }\n"
                     "        return true;\n    }\n", plain_types);
        if (any_plain_comp) {
            sb_put(o, "    if (!td->cols) return false;\n"
                      "    const purr_location loc = purr_entity_location(&w->entities, e);\n"
                      "    if (loc.archetype >= PURR_ARCHETYPE_COUNT) return false;\n"
                      "    const uint16_t col = td->cols[loc.archetype];\n"
                      "    if (col == UINT16_MAX) return false;\n"
                      "    const purr_arch_desc *const ad = &purr_arches[loc.archetype];\n"
                      "    purr_table *const t = (purr_table *)(void *)((uint8_t *)w + ad->table_offset);\n"
                      "    if (td->flags & 2u) {\n"
                      "        const uint32_t shift = ad->shift;\n"
                      "        if (((const uint8_t *)purr_page_data(t->pages[(loc.row >> shift) * ad->col_count + (col - 1u)]))[loc.row & ((1u << shift) - 1u)] == 0) return false;\n"
                      "    }\n"
                      "    if (td->lanes > 0u) {\n"
                      "        const size_t lane_bytes = (size_t)td->lanes * td->width;\n"
                      "        const size_t bytes = lane_bytes > td->offset_or_size ? lane_bytes : td->offset_or_size;\n"
                      "        uint8_t stack_buf[512];\n"
                      "        uint8_t *const buf = bytes <= sizeof stack_buf ? stack_buf : malloc(bytes);\n"
                      "        if (!buf) return false;\n"
                      "        memset(buf, 0, bytes);\n"
                      "        purr_table_gather(t, ad->columns, loc.row, col, td->lanes, td->width, buf);\n"
                      "        memcpy(buf + f->at, value, size);\n"
                      "        if (f->kind == 1u) purr_embed_said_bool(buf + f->at);\n"
                      "        else if (f->kind == 2u) { int32_t ch; memcpy(&ch, buf + f->at, sizeof ch); purr_embed_said_char(&ch); memcpy(buf + f->at, &ch, sizeof ch); }\n"
                      "        purr_table_scatter(t, ad->columns, loc.row, col, td->lanes, td->width, buf);\n"
                      "        if (buf != stack_buf) free(buf);\n"
                      "    }\n"
                      "    return true;\n}\n\n");
        } else {
            sb_put(o, "    return false;\n}\n\n");
        }
    }
    // Keep specialized debugger writes (text/containers/places/prepared) in one function per type.
    for (int i = 0; i < matched->count; i++) {
        if (!has_special[i]) continue;
        const decl *d = matched->items[i];
        const char *name = type_cname(d);
        const bool component = d->kind == DECL_COMPONENT;
        const bool can_plain = !component || !d->has_preparation_state;
        sb_printf(o, "__attribute__((noinline)) static bool purr_embed_edit_%s(purr_world *w, purr_entity e, uint32_t offset, const void *value, uint32_t size)\n{\n"
                     "    (void)e;\n    bool ok = false;\n    switch (offset) {\n", name);
        for (int k = 0; k < d->fields.count; k++) {
            const field *f = &d->fields.items[k];
            if (!embed_match_field(f) || (can_plain && embed_match_plain_kind(f) >= 0)) continue;
            const char *fname = field_cname(f);
            const type said = plain_type(f->type);
            const char *ft = elem_ctype(said);
            sb_printf(o, "    case offsetof(%s, %s): {\n"
                         "        if (size %s sizeof(%s)) break;\n"
                         "        %s said;\n        memcpy(&said, value, sizeof said);\n"
                         "        const purr_embed_said from = {(const uint8_t *)value + sizeof said, size - (uint32_t)sizeof said, false};\n"
                         "        (void)from;\n        %s made = said;\n        ok = true;\n",
                      type_cname(plain_decl(d)), fname, embed_needs_put(said) ? "<" : "!=", ft, ft, ft);
            if (embed_needs_make(said)) {
                embed_make_value(o, said, "made", "&from", "        ", 0);
                sb_put(o, "        if (!ok) break;\n");
            }
            if (f->places) embed_check_places(o, said, "made");
            if (component) {
                sb_printf(o, "        %s held;\n        if (!purr_load_%s(w, e, &held)) {\n            ok = false;\n            break;\n        }\n"
                             "        %s *cell = &held;\n",
                          name, name, name);
            } else {
                sb_printf(o, "        %s *cell = &w->%s;\n", name, name);
            }
            sb field_lv = {0};
            sb_printf(&field_lv, "cell->%s", fname);
            // What it makes is of this place, as the clock says now, which moves on once it's made
            sb by = {0};
            sb_printf(&by, "purr_causal_mix(purr_causal_entity(UINT64_C(0x3d6b8f2e90c417a5), e), %du)", layout_index(&types, d) * 1024 + k);
            gen_plain_put(o, f->type, field_lv.data, "made", "said", decl_where(d), by.data, "        ", 0);
            gen_plain_put_end(o, plain_differs(f->type), "        ");
            if (component) sb_printf(o, "        (void)purr_store_%s(w, e, &held);\n", name);
            sb_put(o, "        break;\n    }\n");
        }
        sb_put(o, "    default: break;\n    }\n    return ok;\n}\n\n");
    }
    sb_put(o, "static bool purr_embed_write_match_field(void *world, int32_t type, uint32_t offset, uint64_t birth, uint64_t lineage,\n"
              "                                         const void *value, uint32_t size)\n{\n"
              "    purr_world *w = world;\n    const purr_entity e = {birth, lineage};\n"
              "    (void)e;\n    (void)offset;\n    (void)size;\n"
              "    if (!w || !value) return false;\n"
              "    // The world's heaps for what's made there, and the scratch area for what's made on the way, as they were\n"
              "    purr_heaps *const was[2] = {purr_world_heaps[PURR_IN_MATCH], purr_world_heaps[PURR_IN_LOCAL]};\n");
    sb_printf(o, "    purr_text_use(%s, was[1]);\n", world_heap(prog, false) ? "&w->heap" : "was[0]");
    if (prog->plains.count) sb_put(o, "    purr_store *const stores = purr_active_stores;\n    purr_stores_use(w->purr_stores);\n");
    sb_put(o, "    const uint64_t mark = purr_scratch_mark();\n    bool ok = false;\n");
    if (special_types > 0) {
        sb_put(o, "    switch (type) {\n");
        for (int i = 0; i < matched->count; i++) {
            if (!has_special[i]) continue;
            const decl *d = matched->items[i];
            const char *name = type_cname(d);
            const bool component = d->kind == DECL_COMPONENT;
            sb_printf(o, "    case %d: // " STR_FMT "%s\n"
                         "        if (%s) ok = purr_embed_edit_%s(w, e, offset, value, size);\n        break;\n",
                      layout_index(&types, d), STR_ARG(d->qualified), component ? "" : ", the match's",
                      component ? "birth || lineage" : "!birth && !lineage", name);
        }
        sb_put(o, "    default:\n        break;\n    }\n");
    }
    if (plain_types > 0) sb_put(o, "    if (!ok) ok = purr_embed_edit_plain(w, e, type, offset, value, size);\n");
    sb_put(o, "    purr_scratch_reset(mark);\n");
    // What a tick's end does with what it let go of; and bytes written over that may be a task's handle
    // (task_trace_codegen.inc)
    if (prog->plains.count) sb_put(o, "    if (ok) purr_reclaim_all_stores(w);\n    purr_stores_use(stores);\n");
    if (causal_keyed) { // (Two writes of one place make two objects)
        sb_put(o, "    if (ok) {\n        if (++w->purr_identity_clock == 0u) { fputs(\"purr: entity identity clock exhausted\\n\", stderr); abort(); }\n");
        gen_store_clock(g, o, "        ", "w");
        sb_put(o, "    }\n");
    }
    if (world_heap(prog, false) || prog->task_slots[0]) {
        sb_printf(o, "    if (ok) {\n%s%s    }\n", world_heap(prog, false) ? "        purr_heaps_flush(&w->heap);\n        purr_heaps_settle(&w->heap);\n" : "",
                  prog->task_slots[0] ? "        purr_task_touch();\n" : "");
    }
    sb_put(o, "    purr_text_use(was[0], was[1]);\n    return ok;\n}\n\n");
    gen_embed_match_edit(g);
}

#include "embed_work_codegen.inc"

// What one of these runs with, `l` being the local state: its heap, and where it has objects of its own, the stores of the
// match it's beside (purr_embed_beside) with those beside them, as a frame's code has
static void gen_embed_local_uses(gen *g, const bool begin, const bool reads)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const char *local = !world_heap(prog, true) ? "was[1]" : reads ? "(purr_heaps *)(uintptr_t)&l->heap" : "&l->heap";
    if (!prog->local_objects) {
        if (begin) sb_printf(o, "    purr_text_use(was[0], %s);\n", local);
        return;
    }
    const bool confirms = confirms_objects(g);
    if (!begin) {
        sb_put(o, "    purr_stores_use(stores);\n    purr_embed_match = NULL;\n");
        if (confirms) sb_put(o, "    purr_stores_use_confirmed(confirmed);\n");
        sb_put(o, "    purr_embed_confirmed = NULL;\n");
        return;
    }
    sb_printf(o, "    purr_text_use(%s, %s);\n", world_heap(prog, false) ? "purr_embed_match ? (purr_heaps *)(uintptr_t)&purr_embed_match->heap : was[0]" : "was[0]", local);
    sb_printf(o, "    purr_store *const stores = purr_active_stores;\n    purr_store beside[%d];\n"
                 "    purr_stores_with(beside, purr_embed_match ? purr_embed_match->purr_stores : NULL, (purr_local *)(uintptr_t)l);\n"
                 "    purr_stores_between(beside, purr_objects_descs, %du);\n", prog->shared_structs.count, prog->shared_structs.count);
    if (confirms) sb_put(o, "    const purr_store *const confirmed = purr_confirmed_stores;\n"
                            "    purr_stores_use_confirmed(purr_embed_confirmed ? purr_embed_confirmed->purr_stores : NULL);\n");
}

// Whether a field of the plain type `t` is one purr_embed_read_local_field reads: text, a list of plain bytes, or those
static bool embed_flat(const type t)
{
    return t.kind == TY_STRING || (t.kind == TY_LIST ? embed_list_plain(t.decl) : !type_has_text(t) && !embed_kept(t));
}

// ...and its case of one whose type holds objects: what they have, as the packet says it
static void gen_embed_flat(sb *o, const decl *d, const field *f)
{
    const type plain = plain_type(f->type);
    sb cell = {0};
    sb_printf(&cell, "cell->%s", field_cname(f));
    sb_printf(o, "        case offsetof(%s, %s): {\n            out->size = 0u;\n", embed_ctype(d), field_cname(f));
    type held = f->type;
    if (held.decl->is_box && plain.kind == TY_LIST) { // A list that's an object
        held = f->type.decl->fields.items[0].type;
        const char *const box = type_cname(f->type.decl);
        sb id = {0};
        if (plain_shown_beside) sb_printf(&id, "(%s){purr_objects_shown(purr_objects_active(%du), cell->%s.id)}", box, f->type.decl->shared_index, field_cname(f));
        else sb_printf(&id, "cell->%s", field_cname(f));
        sb_printf(o, "            const purr_list list = *purr_sref_%s_%s(purr_objects_active(%du), %s);\n", box,
                  field_cname(&f->type.decl->fields.items[0]), f->type.decl->shared_index, id.data);
    } else if (plain.kind == TY_LIST) sb_printf(o, "            const purr_list list = cell->%s;\n", field_cname(f));
    if (plain.kind == TY_LIST && !plain_differs(held)) {
        sb_printf(o, "            purr_embed_read_list(out, list, (uint32_t)sizeof(%s));\n", elem_ctype(list_elem(plain.decl)));
    } else if (plain.kind == TY_LIST) {
        const char *c = elem_ctype(list_elem(held.decl)), *p = elem_ctype(list_elem(plain.decl));
        sb_printf(o, "            for (int32_t i = 0; i < purr_list_count(list); i++) {\n                %s one;\n                memset(&one, 0, sizeof one);\n"
                     "                const %s *const at = purr_list_at(list, i, sizeof(%s));\n                if (at) {\n", p, c, c);
        gen_plain_value(o, list_elem(held.decl), "(*at)", "one", "                    ", 0);
        sb_put(o, "                }\n                memcpy(purr_packet_grow(out, (uint32_t)sizeof one, false), &one, sizeof one);\n            }\n");
    } else {
        sb_printf(o, "            %s one;\n            memset(&one, 0, sizeof one);\n", elem_ctype(plain));
        gen_plain_value(o, f->type, cell.data, "one", "            ", 0);
        sb_put(o, "            purr_embed_read_bytes(out, &one, (uint32_t)sizeof one);\n");
    }
    sb_put(o, "            ok = true;\n            break;\n        }\n");
}

static void gen_embed_writes(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const layout_decls types = layout_types(prog);
    decl_list writable = {0};
    for (int i = 0; i < prog->local_parts.count; i++) {
        const decl *part = prog->local_parts.items[i];
        if (part->part_of && !part->part_of->builtin && embed_writable(&types, part)) vec_push(writable, part);
    }
    // Purr's own local singletons (Session...) are Purr's to write
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (d->is_local && !d->part_of && !d->builtin && embed_writable(&types, d)) vec_push(writable, d);
    }
    // ...and the game's components local entities have, whole, by the component's own type (Purr's own, Transform's,
    // are Purr's, as their local parts are)
    for (int c = 0; c < prog->components.count; c++) {
        const decl *d = prog->components.items[c];
        if (embed_placement(g, c) >= 0 && !d->builtin && embed_writable(&types, d)) vec_push(writable, d);
    }
    // The match's state a debugger writes a field of (purr_embed_game.write_match_field): the game's components the
    // match's entities keep and Transform, and the game's singletons of the match. Purr's own others (Owner, a scene's
    // tag, Time, the hierarchy...) are Purr's to write.
    decl_list matched = {0};
    for (int c = 0; c < prog->components.count; c++) {
        const decl *d = prog->components.items[c];
        if (!d->is_local && !d->placement_of && (!d->builtin || d == prog->transform) && embed_component_kept(g, c)
            && embed_writable(&types, d) && embed_match_fields(d)) {
            vec_push(matched, d);
        }
    }
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (!d->is_local && !d->part_of && !d->builtin && embed_writable(&types, d) && embed_match_fields(d)) vec_push(matched, d);
    }
    // Each writable type is made and put as a struct is, by its fields; a field of the match's alone, by its type
    embed_reach r = {0};
    // What holds objects is made as its plain type, and put by functions of their own (plain_write_codegen.inc)
    plain_puts puts = {0};
    for (int i = 0; i < writable.count; i++) {
        decl *const said = (decl *)(uintptr_t)plain_decl(writable.items[i]);
        if (!embed_reached(&r.structs, said)) vec_push(r.structs, said);
        for (int k = 0; k < said->fields.count; k++) embed_reach_type(&r, said->fields.items[k].type);
        for (int k = 0; k < writable.items[i]->fields.count; k++) if (!plain_leaves(writable.items[i], k)) plain_puts_of(&puts, writable.items[i]->fields.items[k].type);
    }
    for (int i = 0; i < matched.count; i++) {
        for (int k = 0; k < matched.items[i]->fields.count; k++) {
            const field *f = &matched.items[i]->fields.items[k];
            if (!embed_match_field(f)) continue;
            embed_reach_type(&r, plain_type(f->type));
            plain_puts_of(&puts, f->type);
        }
    }
    // ...and what a worker another program starts takes: made the same way, of what follows its inputs
    embed_worker_reach(prog, &r);
    // ...and the input it sets
    const sent_fields sent = sent_fields_of(prog);
    for (int k = 0; k < sent.count; k++) embed_reach_type(&r, sent.items[k].f->type);
    if (prog->local_objects) {
        sb_put(o, "// The match this machine's state is beside, for the write or the read of it that comes next (purr_embed_game.beside)\n"
                  "static const purr_world *purr_embed_match, *purr_embed_confirmed;\n\n"
                  "static void purr_embed_beside(const void *world, const void *verified)\n{\n"
                  "    purr_embed_match = world;\n    purr_embed_confirmed = verified;\n    (void)purr_embed_match;\n    (void)purr_embed_confirmed;\n}\n\n");
    }
    if (!writable.count && !matched.count && !prog->input && !embed_worker_count(prog)) {
        gen_embed_no_writes(g, true, true);
        return;
    }
    sb_put(o,"// Local state another program writes (purr_embed_game.write_local): what follows a value, and what's made of it\n"
              "#define PURR_EMBED_KEEP 0xFFFFFFFFu\n\n"
              "typedef struct purr_embed_said {\n    const uint8_t *tail;\n    uint32_t size;\n    bool list_in_match;\n} purr_embed_said;\n\n"
              "// Entry `handle`'s bytes: none for 0 or PURR_EMBED_KEEP, false for one that isn't there whole\n"
              "PURR_HELPER bool purr_embed_said_bytes(const purr_embed_said *said, const uint32_t handle, const uint8_t **bytes, uint32_t *length)\n{\n"
              "    *bytes = NULL;\n    *length = 0;\n    if (!handle || handle == PURR_EMBED_KEEP) return true;\n"
              "    uint32_t count;\n    if (said->size < sizeof count) return false;\n    memcpy(&count, said->tail, sizeof count);\n"
              "    if (handle > count || 4u + (uint64_t)count * 8u > said->size) return false;\n"
              "    uint32_t entry[2];\n    memcpy(entry, said->tail + 4u + (size_t)(handle - 1u) * 8u, sizeof entry);\n"
              "    const uint64_t start = 4u + (uint64_t)count * 8u + entry[0];\n"
              "    if (start + entry[1] > said->size || entry[1] > (uint32_t)INT32_MAX) return false;\n"
              "    *bytes = said->tail + start;\n    *length = entry[1];\n    return true;\n}\n\n"
              "// ...as text: false for text that isn't UTF-8\n"
              "PURR_HELPER bool purr_embed_said_text(const purr_embed_said *said, const uint32_t handle, purr_str *out)\n{\n"
              "    const uint8_t *bytes;\n    uint32_t length;\n    *out = (purr_str){0};\n"
              "    if (!purr_embed_said_bytes(said, handle, &bytes, &length)) return false;\n    if (!length) return true;\n"
              "    const char *text = (const char *)bytes;\n    if (!purr_utf8_valid(text, (int32_t)length)) return false;\n"
              "    *out = (purr_str){text, (int32_t)length, purr_utf8_chars(text, (int32_t)length)};\n    return true;\n}\n\n"
              "// A map's or set's handle, in its first word\n"
              "PURR_HELPER uint32_t purr_embed_said_map(const purr_map *m)\n{\n    uint32_t handle;\n    memcpy(&handle, m, sizeof handle);\n"
              "    return handle;\n}\n\n"
              "// A bool's byte other than 0 or 1, and a char that's no character, are their zero\n"
              "PURR_HELPER void purr_embed_said_bool(void *b)\n{\n    uint8_t v;\n    memcpy(&v, b, 1);\n    if (v > 1u) memset(b, 0, 1);\n}\n\n"
              "PURR_HELPER void purr_embed_said_char(int32_t *c)\n{\n"
              "    if (*c < 0 || *c > 0x10FFFF || (*c >= 0xD800 && *c <= 0xDFFF)) *c = 0;\n}\n\n");
    // What makes each struct, list, map and grid reached, declared first, as they call each other
    for (int i = 0; i < r.structs.count; i++) {
        const decl *d = r.structs.items[i];
        const char *name = type_cname(d);
        const type t = {TY_STRUCT, (decl *)d};
        if (embed_needs_make(t)) sb_printf(o, "PURR_HELPER bool purr_embed_make_%s(%s *v, const purr_embed_said *said);\n", name, name);
        if (embed_needs_put(t) && !d->plain_of) {
            sb_printf(o, "PURR_HELPER void purr_embed_put_%s(%s *cell, const %s *made, const %s *said, uint32_t where);\n", name, name,
                      name, name);
        }
    }
    for (int i = 0; i < r.lists.count; i++) {
        sb_printf(o, "PURR_HELPER bool purr_embed_unlist%d(purr_list *l, const purr_embed_said *said);\n", r.lists.items[i]->index);
    }
    for (int i = 0; i < r.maps.count; i++) {
        sb_printf(o, "PURR_HELPER bool purr_embed_unmap%d(purr_map *m, const purr_embed_said *said);\n", r.maps.items[i]->index);
    }
    for (int i = 0; i < r.grids.count; i++) {
        sb_printf(o, "PURR_HELPER bool purr_embed_un_%s(purr_grid *g, const purr_embed_said *said);\n", grid_shape_name(r.grids.items[i]));
    }
    sb_put(o, "\n");
    for (int i = 0; i < r.structs.count; i++) {
        const decl *d = r.structs.items[i];
        const char *name = type_cname(d);
        const type t = {TY_STRUCT, (decl *)d};
        if (embed_needs_make(t)) {
            sb_printf(o, "PURR_HELPER bool purr_embed_make_%s(%s *v, const purr_embed_said *said)\n{\n    bool ok = true;\n    (void)said;\n",
                      name, name);
            for (int k = 0; k < d->fields.count; k++) {
                sb lv = {0};
                sb_printf(&lv, "v->%s", field_cname(&d->fields.items[k]));
                embed_make_value(o, d->fields.items[k].type, lv.data, "said", "    ", 0);
            }
            sb_put(o, "    return ok;\n}\n\n");
        }
        if (embed_needs_put(t) && !d->plain_of) {
            sb_printf(o, "PURR_HELPER void purr_embed_put_%s(%s *cell, const %s *made, const %s *said, const uint32_t where)\n{\n"
                         "    (void)cell;\n    (void)made;\n    (void)said;\n    (void)where;\n", name, name,
                      name, name);
            for (int k = 0; k < d->fields.count; k++) {
                const char *f = field_cname(&d->fields.items[k]);
                sb c = {0}, m = {0}, s = {0};
                sb_printf(&c, "cell->%s", f);
                sb_printf(&m, "made->%s", f);
                sb_printf(&s, "said->%s", f);
                embed_put_value(o, d->fields.items[k].type, c.data, m.data, s.data, "where", "    ", 0);
            }
            sb_put(o, "}\n\n");
        }
    }
    // A list: its elements side by side, each made what it says
    for (int i = 0; i < r.lists.count; i++) {
        const decl *list = r.lists.items[i];
        const type element = list_elem(list);
        const char *c = elem_ctype(element);
        sb_printf(o, "PURR_HELPER bool purr_embed_unlist%d(purr_list *l, const purr_embed_said *said)\n{\n"
                     "    const uint32_t handle = (uint32_t)l->at;\n    *l = (purr_list){0};\n"
                     "    const uint8_t *bytes;\n    uint32_t length;\n"
                     "    if (!purr_embed_said_bytes(said, handle, &bytes, &length) || length %% sizeof(%s)) return false;\n"
                     "    if (!length) return true;\n"
                     "    const uint32_t where = said->list_in_match ? PURR_IN_MATCH : PURR_IN_SCRATCH;\n"
                     "    *l = purr_list_from_in(bytes, (int32_t)(length / sizeof(%s)), (uint32_t)sizeof(%s), where);\n",
                  list->index, c, c, c);
        if (embed_needs_make(element)) {
            sb_printf(o, "    purr_list_prepare(l, sizeof(%s), where);\n    bool ok = true;\n"
                         "    for (int32_t i = 0; ok && i < purr_list_count(*l); i++) {\n"
                         "        %s *e = purr_list_at_mut(*l, i, sizeof(%s));\n        if (!e) return false;\n",
                      c, c, c);
            embed_make_value(o, element, "(*e)", "said", "        ", 0);
            sb_put(o, "    }\n    return ok;\n}\n\n");
        } else {
            sb_put(o, "    return true;\n}\n\n");
        }
    }
    // A map: its count, 0, its keys side by side (to 8 bytes), then its values side by side, each added in order; a
    // set its keys alone
    for (int i = 0; i < r.maps.count; i++) {
        const decl *m = r.maps.items[i];
        const bool set = m->is_set, pairs = m->plain_of != NULL;
        if (pairs) gen_plain_pairs(o, m);
        const type key = m->fields.items[0].type;
        const type value = set ? (type){TY_VOID, NULL} : m->fields.items[1].type;
        const char *kc = elem_ctype(key), *vc = set ? "uint8_t" : elem_ctype(value);
        sb pair_room = {0};
        if (pairs) sb_printf(&pair_room, "    purr_embed_pair%d *const pairs = purr_scratch_memory((size_t)count * sizeof *pairs);\n    memset(pairs, 0, (size_t)count * sizeof *pairs);\n", m->index);
        sb_printf(o, "PURR_HELPER bool purr_embed_unmap%d(purr_map *m, const purr_embed_said *said)\n{\n"
                     "    const uint32_t handle = purr_embed_said_map(m);\n    memset(m, 0, sizeof *m);\n"
                     "    const uint8_t *bytes;\n    uint32_t length;\n"
                     "    if (!purr_embed_said_bytes(said, handle, &bytes, &length)) return false;\n"
                     "    if (!length) return true;\n    if (length < 8u) return false;\n"
                     "    uint32_t count;\n    memcpy(&count, bytes, sizeof count);\n"
                     "    const uint64_t keys = ((uint64_t)count * sizeof(%s) + 7u) & ~7ull;\n"
                     "    if (8u + keys + %s%s%s > length) return false;\n    bool ok = true;\n%s"
                     "    for (uint32_t i = 0; ok && i < count; i++) {\n"
                     "        %s k;\n        memcpy(&k, bytes + 8u + (size_t)i * sizeof k, sizeof k);\n",
                  m->index, kc, set ? "0u" : "(uint64_t)count * sizeof(", set ? "" : vc, set ? "" : ")", pair_room.data ? pair_room.data : "", kc);
        embed_make_value(o, key, "k", "said", "        ", 0);
        const char *karg = key.kind == TY_STRING ? "purr_text_view(k)" : "k";
        if (set && pairs) sb_put(o, "        pairs[i].key = k;\n");
        else if (set) {
            sb_printf(o, "        if (ok) (void)purr_map%d_add(m, %s, PURR_IN_SCRATCH);\n", m->index, karg);
        } else {
            sb_printf(o, "        %s v;\n        memcpy(&v, bytes + 8u + keys + (size_t)i * sizeof v, sizeof v);\n", vc);
            embed_make_value(o, value, "v", "said", "        ", 0);
            if (pairs) sb_put(o, "        pairs[i].key = k;\n        pairs[i].value = v;\n");
            else sb_printf(o, "        if (ok) purr_map%d_set(m, %s, %s, PURR_IN_SCRATCH);\n", m->index, karg,
                           value.kind == TY_STRING ? "purr_text_view(v)" : "v");
        }
        sb_put(o, "    }\n");
        if (pairs) sb_put(o, "    if (ok && count) m->entries = purr_list_from_in(pairs, (int32_t)count, (uint32_t)sizeof *pairs, PURR_IN_SCRATCH);\n");
        sb_put(o, "    return ok;\n}\n\n");
    }
    // A grid: as the view packet has one (its header, then each chunk: its place and its cells, to 8 bytes), in
    // chunks of any size: copied whole where they're the grid's own, else cell by cell
    for (int i = 0; i < r.grids.count; i++) {
        const decl *grid = r.grids.items[i];
        const char *shape = grid_shape_name(grid);
        const type cell = grid->fields.items[0].type;
        sb_printf(o, "PURR_HELPER bool purr_embed_un_%s(purr_grid *g, const purr_embed_said *said)\n{\n"
                     "    const uint32_t handle = (uint32_t)g->at;\n    *g = (purr_grid){0};\n"
                     "    const uint8_t *bytes;\n    uint32_t length;\n"
                     "    if (!purr_embed_said_bytes(said, handle, &bytes, &length)) return false;\n    if (!length) return true;\n",
                  shape);
        if (type_has_text(cell) || embed_kept(cell)) {
            sb_put(o, "    return false; // Cells that hold text or this machine's resources: no other program gives one\n}\n\n");
            continue;
        }
        sb_printf(o, "    const purr_grid_shape *s = &%s;\n    int32_t head[12];\n    if (length < sizeof head) return false;\n"
                     "    memcpy(head, bytes, sizeof head);\n"
                     "    if ((uint32_t)head[0] != s->dims || (uint32_t)head[1] != s->cell) return false;\n"
                     "    for (int a = 0; a < 3; a++) {\n        if (head[2 + a] < 0 || head[2 + a] > 12 || head[5 + a] < 0) return false;\n    }\n"
                     "    if (head[2] + head[3] + head[4] > 24 || (s->dims == 2 && (head[4] != 0 || head[7] != 0)) || head[8] < 0) return false;\n"
                     "    const uint32_t cells = 1u << (head[2] + head[3] + head[4]);\n"
                     "    const uint64_t each = 16u + (((uint64_t)cells * s->cell + 7u) & ~7ull);\n"
                     "    if (48u + (uint64_t)head[8] * each > length) return false;\n"
                     "    *g = purr_grid_new(s->dims, head[5], head[6], head[7]);\n"
                     "    const bool same = (uint32_t)head[2] == s->shift[0] && (uint32_t)head[3] == s->shift[1] && (uint32_t)head[4] == s->shift[2];\n"
                     "    for (int32_t r = 0; r < head[8]; r++) {\n"
                     "        const uint8_t *chunk = bytes + 48u + (size_t)r * each, *from = chunk + 16u;\n"
                     "        int32_t place[3];\n        memcpy(place, chunk, sizeof place);\n"
                     "        int64_t origin[3];\n        bool inside = true;\n"
                     "        for (int a = 0; a < 3; a++) {\n"
                     "            origin[a] = (int64_t)place[a] * ((int64_t)1 << head[2 + a]);\n"
                     "            inside = inside && origin[a] >= INT32_MIN && origin[a] + ((int64_t)1 << head[2 + a]) - 1 <= INT32_MAX;\n        }\n"
                     "        bool any = false;\n"
                     "        for (uint64_t b = 0; b < (uint64_t)cells * s->cell && !any; b++) any = from[b] != 0;\n"
                     "        if (!inside || !any) continue; // A chunk of zeros is none\n"
                     "        if (same) {\n"
                     "            uint8_t *to = purr_grid_poke(g, (int32_t)origin[0], (int32_t)origin[1], (int32_t)origin[2], s, true, PURR_IN_SCRATCH);\n"
                     "            if (!to) continue; // Outside the grid\n"
                     "            memcpy(to, from, (size_t)cells * s->cell);\n",
                  shape);
        if (embed_needs_make(cell)) {
            const char *cc = c_type(cell);
            sb_printf(o, "            bool ok = true;\n            for (uint32_t c = 0; c < cells; c++) {\n"
                         "                %s *e = (%s *)(void *)(to + (size_t)c * s->cell);\n", cc, cc);
            embed_make_value(o, cell, "(*e)", "said", "                ", 0);
            sb_put(o, "            }\n            (void)ok;\n");
        }
        sb_put(o, "            continue;\n        }\n"
                  "        for (uint32_t c = 0; c < cells; c++) {\n"
                  "            const uint8_t *one = from + (size_t)c * s->cell;\n            bool set = false;\n"
                  "            for (uint32_t b = 0; b < s->cell && !set; b++) set = one[b] != 0;\n            if (!set) continue;\n"
                  "            const uint32_t mx = (1u << head[2]) - 1u, my = (1u << head[3]) - 1u;\n"
                  "            const int32_t x = (int32_t)(origin[0] + (c & mx)), y = (int32_t)(origin[1] + (c >> head[2] & my));\n"
                  "            const int32_t z = (int32_t)(origin[2] + (c >> (head[2] + head[3])));\n"
                  "            uint8_t *to = purr_grid_poke(g, x, y, z, s, true, PURR_IN_SCRATCH);\n"
                  "            if (!to) continue;\n            memcpy(to, one, s->cell);\n");
        if (embed_needs_make(cell)) {
            const char *cc = c_type(cell);
            sb_printf(o, "            bool ok = true;\n            %s *e = (%s *)(void *)to;\n", cc, cc);
            embed_make_value(o, cell, "(*e)", "said", "            ", 0);
            sb_put(o, "            (void)ok;\n");
        }
        sb_put(o, "        }\n    }\n    return true;\n}\n\n");
    }

    gen_plain_puts_of(g, &puts);

    // The writer: each local part and local singleton by the schema's type, and the input
    if (!writable.count && !prog->input) {
        gen_embed_no_writes(g, true, false);
        gen_embed_match_writes(g, &matched);
        return;
    }
    sb_put(o, "static bool purr_embed_write_local(void *local_state, int32_t type, uint64_t birth, uint64_t lineage, const void *value,\n"
              "                                   uint32_t size)\n{\n"
              "    purr_local *l = local_state;\n    const purr_entity e = {birth, lineage};\n"
              "    (void)l;\n    (void)e;\n    (void)value;\n    (void)size;\n");
    sb_put(o, "    if (!l || !value) return false;\n"
              "    // The local world's heaps for what's made there, and the scratch area for what's made on the way, as they were\n"
              "    purr_heaps *const was[2] = {purr_world_heaps[PURR_IN_MATCH], purr_world_heaps[PURR_IN_LOCAL]};\n");
    gen_embed_local_uses(g, true, false);
    sb_put(o, "    const uint64_t mark = purr_scratch_mark();\n    bool ok = false;\n    switch (type) {\n");
    for (int i = 0; i < writable.count; i++) {
        const decl *d = writable.items[i];
        const char *name = type_cname(d), *said = embed_ctype(d);
        const type t = {TY_STRUCT, (decl *)(uintptr_t)plain_decl(d)};
        const bool component = d->part_of && d->kind == DECL_COMPONENT;
        const bool placed = !d->part_of && d->kind == DECL_COMPONENT; // A local entity's component, all of it local
        sb_printf(o, "    case %d: { // " STR_FMT "%s\n", layout_index(&types, d), STR_ARG(d->part_of ? d->part_of->qualified : d->qualified),
                  d->part_of ? "'s local fields" : placed ? ", of a local entity" : ", this machine's");
        sb_printf(o, "        if (size < sizeof(%s)%s) break;\n        %s said;\n        memcpy(&said, value, sizeof said);\n"
                     "        const purr_embed_said from = {(const uint8_t *)value + sizeof said, size - (uint32_t)sizeof said, false};\n"
                     "        (void)from;\n        %s made = said;\n",
                  said, component || placed ? " || (!birth && !lineage)" : "", said, said);
        if (embed_needs_make(t)) sb_printf(o, "        ok = purr_embed_make_%s(&made, &from);\n        if (!ok) break;\n", said);
        else sb_put(o, "        ok = true;\n");
        sb cell = {0};
        if (placed) {
            // Its row's value, put back once it's made: a local entity that's gone, or hasn't it, writes nothing
            const char *placement = type_cname(d->local_placement);
            sb_printf(o, "        %s held;\n        if (!purr_load_%s(l, e, &held)) {\n            ok = false;\n            break;\n        }\n"
                         "        %s *cell = &held;\n",
                      name, placement, name);
        } else if (component) {
            const char *table = fields_table(d), *columns = fields_columns(d);
            sb_printf(o, "        uint32_t row = purr_attached_find(&l->%s, %s, e);\n"
                         "        if (row == PURR_ATTACHED_NONE) row = purr_attach_%s(l, e);\n"
                         "        %s *cell = purr_attached_cell(&l->%s, %s, row);\n",
                      table, columns, name, name, table, columns);
        } else if (d->part_of) {
            sb_printf(o, "        %s *cell = &l->%s_local;\n", name, type_cname(d->part_of));
        } else {
            sb_printf(o, "        %s *cell = &l->%s;\n", name, name);
            for (int k = 0; prog->input && k < d->fields.count; k++) {
                if (!d->fields.items[k].gather) continue;
                sb one = {0}, had = {0};
                sb_printf(&one, "made.%s", field_cname(&d->fields.items[k]));
                sb_printf(&had, "cell->%s", field_cname(&d->fields.items[k]));
                embed_gather(o, d, &d->fields.items[k], one.data, had.data, "        ");
            }
            if (prog->input && decl_gathers(d)) sb_printf(o, "        l->purr_gathering_%s = true;\n", name);
        }
        sb_put(&cell, "(*cell)");
        if (d->plain) gen_plain_puts(o, d, "PURR_IN_LOCAL", by_this_machine, "        ");
        else embed_put_value(o, t, cell.data, "made", "said", "PURR_IN_LOCAL", "        ", 0);
        if (placed) sb_printf(o, "        (void)purr_store_%s(l, e, &held);\n", type_cname(d->local_placement));
        sb_put(o, "        break;\n    }\n");
    }
    for (int i = 0; several_inputs(prog) && i < prog->inputs.count; i++) {
        gen_embed_write_input(g, prog->inputs.items[i], layout_index(&types, prog->inputs.items[i]), i);
    }
    if (prog->input && !several_inputs(prog)) gen_embed_write_input(g, prog->input, layout_index(&types, prog->input), 0);
    sb_put(o, "    default:\n        break;\n    }\n    purr_scratch_reset(mark);\n");
    gen_embed_local_uses(g, false, false);
    sb_put(o, "    purr_text_use(was[0], was[1]);\n    return ok;\n}\n\n");

    // Single-field local write (purr_embed_game.write_local_field): writes only the field at `offset` of `type`
    sb_put(o, "static bool purr_embed_write_local_field(void *local_state, int32_t type, uint32_t offset, uint64_t birth, uint64_t lineage,\n"
              "                                         const void *value, uint32_t size)\n{\n"
              "    purr_local *l = local_state;\n    const purr_entity e = {birth, lineage};\n"
              "    (void)l;\n    (void)e;\n    (void)offset;\n    (void)value;\n    (void)size;\n"
              "    if (!l || !value) return false;\n"
              "    purr_heaps *const was[2] = {purr_world_heaps[PURR_IN_MATCH], purr_world_heaps[PURR_IN_LOCAL]};\n");
    gen_embed_local_uses(g, true, false);
    sb_put(o, "    const uint64_t mark = purr_scratch_mark();\n    bool ok = false;\n    switch (type) {\n");
    for (int i = 0; i < writable.count; i++) {
        const decl *d = writable.items[i];
        const char *name = type_cname(d);
        const bool component = d->part_of && d->kind == DECL_COMPONENT;
        const bool placed = !d->part_of && d->kind == DECL_COMPONENT;
        sb_printf(o, "    case %d: { // " STR_FMT "%s\n", layout_index(&types, d), STR_ARG(d->part_of ? d->part_of->qualified : d->qualified),
                  d->part_of ? "'s local fields" : placed ? ", of a local entity" : ", this machine's");
        if (component || placed) sb_put(o, "        if (!birth && !lineage) break;\n");
        sb_put(o, "        switch (offset) {\n");
        for (int k = 0; k < d->fields.count; k++) {
            const field *f = &d->fields.items[k];
            const type said = plain_type(f->type);
            if (embed_kept(said) || plain_leaves(d, k)) continue;
            const char *fname = field_cname(f);
            const char *ft = elem_ctype(said);
            sb_printf(o, "        case offsetof(%s, %s): {\n"
                         "            if (size < sizeof(%s)) break;\n"
                         "            %s said;\n            memcpy(&said, value, sizeof said);\n"
                         "            const purr_embed_said from = {(const uint8_t *)value + sizeof said, size - (uint32_t)sizeof said, false};\n"
                         "            (void)from;\n            %s made = said;\n",
                      embed_ctype(d), fname, ft, ft, ft);
            if (embed_needs_make(said)) {
                sb_put(o, "            ok = true;\n");
                embed_make_value(o, said, "made", "&from", "            ", 0);
                sb_put(o, "            if (!ok) break;\n");
            } else {
                sb_put(o, "            ok = true;\n");
            }
            if (placed) {
                const char *placement = type_cname(d->local_placement);
                sb_printf(o, "            %s held;\n            if (!purr_load_%s(l, e, &held)) {\n                ok = false;\n                break;\n            }\n"
                             "            %s *cell = &held;\n",
                          name, placement, name);
            } else if (component) {
                const char *table = fields_table(d), *columns = fields_columns(d);
                sb_printf(o, "            uint32_t row = purr_attached_find(&l->%s, %s, e);\n"
                             "            if (row == PURR_ATTACHED_NONE) row = purr_attach_%s(l, e);\n"
                             "            %s *cell = purr_attached_cell(&l->%s, %s, row);\n",
                          table, columns, name, name, table, columns);
            } else if (d->part_of) {
                sb_printf(o, "            %s *cell = &l->%s_local;\n", name, type_cname(d->part_of));
            } else {
                sb_printf(o, "            %s *cell = &l->%s;\n", name, name);
            }
            sb field_lv = {0};
            sb_printf(&field_lv, "cell->%s", fname);
            if (f->gather && prog->input) {
                embed_gather(o, d, f, "made", field_lv.data, "            ");
                sb_printf(o, "            l->purr_gathering_%s = true;\n", name);
            }
            gen_plain_put(o, f->type, field_lv.data, "made", "said", "PURR_IN_LOCAL", by_this_machine, "            ", 0);
            gen_plain_put_end(o, plain_differs(f->type), "            ");
            if (placed) sb_printf(o, "            (void)purr_store_%s(l, e, &held);\n", type_cname(d->local_placement));
            sb_put(o, "            break;\n        }\n");
        }
        sb_put(o, "        default: break;\n        }\n        break;\n    }\n");
    }
    sb_put(o, "    default:\n        break;\n    }\n    purr_scratch_reset(mark);\n");
    gen_embed_local_uses(g, false, false);
    sb_put(o, "    purr_text_use(was[0], was[1]);\n    return ok;\n}\n\n");

    // Single-field local read (purr_embed_game.read_local_field): plain value, string, or plain List<T> into `out`
    sb_put(o, "PURR_HELPER void purr_embed_read_bytes(purr_packet *out, const void *bytes, const uint32_t size)\n{\n"
              "    out->size = 0u;\n    if (!size) return;\n    memcpy(purr_packet_grow(out, size, false), bytes, size);\n}\n\n"
              "PURR_HELPER void purr_embed_read_list(purr_packet *out, const purr_list list, const uint32_t element)\n{\n"
              "    out->size = 0u;\n    const int32_t count = purr_list_count(list);\n"
              "    if (count <= 0 || !element || (uint64_t)count * element > UINT32_MAX / 4u) return;\n"
              "    const uint32_t size = (uint32_t)count * element;\n"
              "    uint8_t *to = purr_packet_grow(out, size, false);\n"
              "    for (int32_t i = 0; i < count; i++) {\n"
              "        const void *at = purr_list_at(list, i, element);\n"
              "        if (at) memcpy(to + (size_t)i * element, at, element);\n    }\n}\n\n"
              "static bool purr_embed_read_local_field(const void *local_state, int32_t type, uint32_t offset, uint64_t birth, uint64_t lineage,\n"
              "                                        purr_packet *out)\n{\n"
              "    const purr_local *l = local_state;\n    const purr_entity e = {birth, lineage};\n"
              "    (void)l;\n    (void)e;\n    (void)offset;\n    (void)out;\n"
              "    if (!l || !out) return false;\n"
              "    purr_heaps *const was[2] = {purr_world_heaps[PURR_IN_MATCH], purr_world_heaps[PURR_IN_LOCAL]};\n");
    gen_embed_local_uses(g, true, true);
    sb_put(o, "    bool ok = false;\n    switch (type) {\n");
    for (int i = 0; i < writable.count; i++) {
        const decl *d = writable.items[i];
        const char *name = type_cname(d);
        const bool component = d->part_of && d->kind == DECL_COMPONENT;
        const bool placed = !d->part_of && d->kind == DECL_COMPONENT;
        bool any_readable = false;
        for (int k = 0; k < d->fields.count; k++) {
            if (embed_flat(plain_type(d->fields.items[k].type))) {
                any_readable = true;
                break;
            }
        }
        if (!any_readable) continue;
        sb_printf(o, "    case %d: { // " STR_FMT "%s\n", layout_index(&types, d), STR_ARG(d->part_of ? d->part_of->qualified : d->qualified),
                  d->part_of ? "'s local fields" : placed ? ", of a local entity" : ", this machine's");
        if (placed) {
            const char *placement = type_cname(d->local_placement);
            sb_printf(o, "        if (!birth && !lineage) break;\n"
                         "        %s held;\n        if (!purr_load_%s(l, e, &held)) break;\n"
                         "        const %s *cell = &held;\n",
                      name, placement, name);
        } else if (component) {
            const char *table = fields_table(d), *columns = fields_columns(d);
            sb_printf(o, "        if (!birth && !lineage) break;\n"
                         "        const uint32_t row = purr_attached_find(&l->%s, %s, e);\n"
                         "        if (row == PURR_ATTACHED_NONE) break;\n"
                         "        const %s *cell = purr_attached_get(&l->%s, %s, row);\n",
                      table, columns, name, table, columns);
        } else if (d->part_of) {
            sb_printf(o, "        const %s *cell = &l->%s_local;\n", name, type_cname(d->part_of));
        } else {
            sb_printf(o, "        const %s *cell = &l->%s;\n", name, name);
        }
        sb_put(o, "        switch (offset) {\n");
        for (int k = 0; k < d->fields.count; k++) {
            const field *f = &d->fields.items[k];
            const char *fname = field_cname(f);
            if (!embed_flat(plain_type(f->type)) || plain_leaves(d, k)) continue;
            if (plain_differs(f->type)) {
                gen_embed_flat(o, d, f);
            } else if (f->type.kind == TY_LIST && embed_list_plain(f->type.decl)) {
                sb_printf(o, "        case offsetof(%s, %s): purr_embed_read_list(out, cell->%s, (uint32_t)sizeof(%s)); ok = true; break;\n",
                          embed_ctype(d), fname, fname, elem_ctype(list_elem(f->type.decl)));
            } else if (f->type.kind == TY_STRING) {
                sb_printf(o, "        case offsetof(%s, %s): { const purr_str s = purr_text_view(cell->%s); purr_embed_read_bytes(out, s.ptr, s.bytes > 0 ? (uint32_t)s.bytes : 0u); ok = true; break; }\n",
                          embed_ctype(d), fname, fname);
            } else if (!type_has_text(f->type) && !embed_kept(f->type)) {
                sb_printf(o, "        case offsetof(%s, %s): purr_embed_read_bytes(out, &cell->%s, (uint32_t)sizeof(cell->%s)); ok = true; break;\n",
                          embed_ctype(d), fname, fname, fname);
            }
        }
        sb_put(o, "        default: break;\n        }\n        break;\n    }\n");
    }
    sb_put(o, "    default:\n        break;\n    }\n");
    gen_embed_local_uses(g, false, false);
    sb_put(o, "    purr_text_use(was[0], was[1]);\n    return ok;\n}\n\n");
    gen_embed_match_writes(g, &matched);
}

// A command's value of `t` at `lvalue` (C), from another program: its text and lists, wherever they are in it, made of
// the entries of the command's tail that it names. Sets `ok` false for what the tail doesn't have.
static void embed_command_value(sb *o, const type t, const char *lvalue, const char *indent, const int depth)
{
    if (!type_has_text(t)) return;
    switch (t.kind) {
    case TY_STRING: sb_printf(o, "%sok = ok && purr_embed_command_text(tail, tail_size, &%s);\n", indent, lvalue); return;
    case TY_STRUCT:
        for (int i = 0; i < t.decl->fields.count; i++) {
            sb member = {0};
            sb_printf(&member, "%s.%s", lvalue, field_cname(&t.decl->fields.items[i]));
            embed_command_value(o, t.decl->fields.items[i].type, member.data, indent, depth);
        }
        return;
    case TY_ARRAY: { // Each element, as a field of its type would be
        sb inner = {0}, element = {0};
        sb_printf(&inner, "%s    ", indent);
        sb_printf(&element, "%s.at[purr_e%d]", lvalue, depth);
        sb_printf(o, "%sfor (int32_t purr_e%d = 0; ok && purr_e%d < %d; purr_e%d++) {\n", indent, depth, depth, t.decl->array_length, depth);
        embed_command_value(o, t.decl->fields.items[0].type, element.data, inner.data, depth + 1);
        sb_printf(o, "%s}\n", indent);
        return;
    }
    case TY_LIST:
        if (embed_list_plain(t.decl)) {
            sb_printf(o, "%sok = ok && purr_embed_command_list(tail, tail_size, &%s, (uint32_t)sizeof(%s));\n", indent, lvalue,
                      elem_ctype(list_elem(t.decl)));
            return;
        }
        // fallthrough
    default: // What another program's bytes can't hold: empty
        sb_printf(o, "%sok = ok && !%s.at;\n%smemset(&%s, 0, sizeof %s);\n", indent, lvalue, indent, lvalue, lvalue);
        return;
    }
}

// The case of purr_embed_defaults that gives what `d`, the schema's type `index`, starts as. Its text and containers are
// empty there
static void gen_embed_default(gen *g, const decl *d, const int index)
{
    sb *o = &g->c;
    const char *name = type_cname(d);
    path_list paths = {0};
    text_paths(plain_decl(d), "", &paths);
    sb_printf(o, "    case %d: { // " STR_FMT "\n        if (size != sizeof(%s)) return false;\n", index, STR_ARG(d->qualified), embed_ctype(d));
    sb value = {0};
    const bool alone = gen_value_alone(g, &value, d) || d->plain;
    if (paths.count || d->plain) sb_put(o, "        const uint64_t mark = purr_scratch_mark();\n");
    if (alone) gen_alone(g, o, true, "        ");
    sb_printf(o, "        %s %s = %s;\n", name, d->plain ? "made" : "v", value.data);
    if (d->plain) {
        sb_printf(o, "        %s v;\n        purr_packet text = {0};\n        purr_plain_show_%s(&made, &v, &text);\n        purr_packet_free(&text);\n", embed_ctype(d), type_cname(plain_owner(d)));
    }
    if (alone) gen_alone(g, o, false, "        ");
    for (int k = 0; k < paths.count; k++) sb_printf(o, "        memset(&v.%s, 0, sizeof v.%s);\n", paths.items[k].path, paths.items[k].path);
    if (paths.count || d->plain) sb_put(o, "        purr_scratch_reset(mark);\n");
    sb_put(o, "        memcpy(out, &v, sizeof v);\n        return true;\n    }\n");
}

// `offset`, one of a field of `d` that's one of the other program's own objects, made where the game has it, whose objects take
// other room than their values do in the plain type
static void gen_embed_given_at(sb *o, const decl *d)
{
    if (!d->plain) return;
    sb_put(o, "        offset = ");
    int said = 0;
    for (int k = 0; k < d->fields.count; k++) {
        const field *f = &d->fields.items[k];
        if (!embed_given(f->type)) continue;
        if (said++) sb_put(o, " : ");
        sb_printf(o, "offset == offsetof(%s, %s) ? (uint32_t)offsetof(%s, %s)", embed_ctype(d), field_cname(f), type_cname(d), field_cname(f));
    }
    sb_put(o, " : offset;\n");
}

static void gen_embed(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const layout_decls types = layout_types(prog);
    sb_put(o, "// For another program (purr/embed.h): the view packet, commands and scenes by name\n\n");
    gen_packet_view(g, "purr_embed_view", true);

    // Commands and the events another program hears: their values' layout, after the layout's types; and sending a
    // command as local code does
    layout_decls extras = {0};
    for (int k = 0; k < prog->command_types.count; k++) vec_push(extras, prog->command_types.items[k]);
    for (int k = 0; k < prog->events.count; k++) {
        if (embed_tapped(prog->events.items[k])) vec_push(extras, prog->events.items[k]);
    }
    for (int k = 0; k < extras.count; k++) {
        const decl *d = plain_decl(extras.items[k]);
        const char *name = type_cname(d);
        if (!d->fields.count) continue;
        sb_printf(o, "static const purr_layout_field purr_embed_command_fields%d[] = {\n", k);
        for (int i = 0; i < d->fields.count; i++) {
            const field *f = &d->fields.items[i];
            const type t = f->type;
            const int dim = type_dim(t) > 0 ? type_dim(t) : t.kind == TY_LONG ? 1 : 0;
            sb_printf(o, "    {\"" STR_FMT "\", \"%s\", %s, %d, %d, offsetof(%s, %s), sizeof(((%s *)0)->%s), 0, false},\n", STR_ARG(f->name),
                      layout_field_name(t), layout_kind(t), dim, t.kind == TY_STRUCT ? layout_index(&types, t.decl) : -1, name,
                      field_cname(f), name, field_cname(f));
        }
        sb_put(o, "};\n\n");
    }
    // ...and after those, what the workers another program starts take and return (embed_work_codegen.inc)
    const int work_types = embed_worker_types(prog);
    gen_embed_work_types(g, &types);
    if (extras.count || work_types) {
        sb_put(o, "static const purr_layout_type purr_embed_extra_types[] = {\n");
        for (int k = 0; k < extras.count; k++) {
            const decl *d = plain_decl(extras.items[k]);
            const type t = {TY_STRUCT, (decl *)d};
            if (d->fields.count) {
                sb_printf(o, "    {\"%s\", sizeof(%s), false, %d, purr_embed_command_fields%d, NULL},\n", layout_name(t), type_cname(d),
                          d->fields.count, k);
            } else {
                sb_printf(o, "    {\"%s\", sizeof(%s), false, 0, NULL, NULL},\n", layout_name(t), type_cname(d));
            }
        }
        gen_embed_work_type_rows(g);
        sb_put(o, "};\n\n");
    }
    // A command's text and lists come after its value, as the packet's STRINGS has them (a count, its {offset, length}
    // entries, then their bytes), each field holding its entry's place + 1, 0 for empty
    bool any_text = false;
    for (int k = 0; k < prog->command_types.count; k++) any_text |= decl_has_text(prog->command_types.items[k]);
    if (any_text) {
        sb_put(o, "// Entry `handle` of a command's tail: its bytes, or false where the tail doesn't have it whole\n"
                  "PURR_HELPER bool purr_embed_tail(const uint8_t *tail, const uint32_t size, const uint32_t handle, const uint8_t **bytes,\n"
                  "                            uint32_t *length)\n{\n"
                  "    *bytes = NULL;\n    *length = 0;\n    if (!handle) return true;\n"
                  "    uint32_t count;\n    if (size < sizeof count) return false;\n    memcpy(&count, tail, sizeof count);\n"
                  "    if (handle > count || 4u + (uint64_t)count * 8u > size) return false;\n"
                  "    uint32_t entry[2];\n    memcpy(entry, tail + 4u + (size_t)(handle - 1u) * 8u, sizeof entry);\n"
                  "    const uint64_t start = 4u + (uint64_t)count * 8u + entry[0];\n"
                  "    if (start + entry[1] > size || entry[1] > (uint32_t)INT32_MAX) return false;\n"
                  "    *bytes = tail + start;\n    *length = entry[1];\n    return true;\n}\n\n"
                  "// A command's text field, its entry made the scratch area's text: false for one that isn't there or isn't UTF-8\n"
                  "PURR_HELPER bool purr_embed_command_text(const uint8_t *tail, const uint32_t size, purr_text *field)\n{\n"
                  "    const uint8_t *bytes;\n    uint32_t length;\n"
                  "    if (field->at > UINT32_MAX || !purr_embed_tail(tail, size, (uint32_t)field->at, &bytes, &length)) return false;\n"
                  "    *field = (purr_text){0};\n    if (!length) return true;\n"
                  "    const char *text = (const char *)bytes;\n"
                  "    if (!purr_utf8_valid(text, (int32_t)length)) return false;\n"
                  "    *field = purr_text_temp((purr_str){text, (int32_t)length, purr_utf8_chars(text, (int32_t)length)});\n"
                  "    return true;\n}\n\n"
                  "// ...and a list field of `element`-byte elements side by side\n"
                  "PURR_HELPER bool purr_embed_command_list(const uint8_t *tail, const uint32_t size, purr_list *field, const uint32_t element)\n{\n"
                  "    const uint8_t *bytes;\n    uint32_t length;\n"
                  "    if (field->at > UINT32_MAX || !purr_embed_tail(tail, size, (uint32_t)field->at, &bytes, &length) || length % element) return false;\n"
                  "    *field = length ? purr_list_from(bytes, (int32_t)(length / element), element) : (purr_list){0};\n"
                  "    return true;\n}\n\n");
    }
    sb_put(o, "static purr_command_result purr_embed_command(void *local_state, int32_t type, uint64_t target_birth,\n"
              "                                              uint64_t target_lineage, const void *value, uint32_t size)\n{\n"
              "    purr_local *l = local_state;\n    const purr_entity target = {target_birth, target_lineage};\n"
              "    (void)l;\n    (void)target;\n    (void)value;\n    (void)size;\n    switch (type) {\n");
    for (int k = 0; k < prog->command_types.count; k++) {
        const decl *d = prog->command_types.items[k];
        const char *name = type_cname(d);
        sb_printf(o, "    case %d: { // " STR_FMT "\n", types.count + k, STR_ARG(d->qualified));
        if (decl_has_text(d)) {
            sb_printf(o, "        if (size < sizeof(%s)) return PURR_COMMAND_SHAPE;\n        %s v;\n        memcpy(&v, value, sizeof v);\n"
                         "        const uint8_t *tail = (const uint8_t *)value + sizeof v;\n"
                         "        const uint32_t tail_size = size - (uint32_t)sizeof v;\n        (void)tail;\n        (void)tail_size;\n"
                         "        const uint64_t mark = purr_scratch_mark();\n        bool ok = true;\n"
                         "        purr_command_result sent = PURR_COMMAND_TEXT;\n", name, name);
            for (int i = 0; i < d->fields.count; i++) {
                sb lvalue = {0};
                sb_printf(&lvalue, "v.%s", field_cname(&d->fields.items[i]));
                embed_command_value(o, d->fields.items[i].type, lvalue.data, "        ", 0);
            }
            // What local code's Send would refuse as too big for a command ends the program; this says so
            sb_put(o, "        if (ok) {\n            uint32_t room = PURR_COMMAND_BYTES;\n");
            gen_command_rooms(g, o, d, "v", "            ");
            sb_printf(o, "            uint8_t *bytes = malloc(room);\n            if (!bytes) purr_out_of_memory();\n"
                         "            const uint32_t written = purr_write_command_%s(target, v, bytes, room);\n"
                         "            ok = written && purr_game_check_command(bytes, written, NULL);\n            free(bytes);\n        }\n"
                         "        if (ok) sent = purr_try_local_send_%s(l, target, v);\n        purr_scratch_reset(mark);\n        return sent;\n    }\n",
                      name, name);
            continue;
        }
        sb_printf(o, "        if (size != sizeof(%s)) return PURR_COMMAND_SHAPE;\n        %s v;\n        memcpy(&v, value, sizeof v);\n"
                     "        return purr_try_local_send_%s(l, target, v);\n    }\n",
                  name, name, name);
    }
    sb_put(o, "    default:\n        return PURR_COMMAND_UNKNOWN;\n    }\n}\n\n");

    // A command another program gives a match's start (purr_embed_opening): onto the opening of the purr_start, as
    // the wire has it, for the start to hear first. Those of no text or lists alone, the bytes of which another
    // program's value holds whole.
    bool opens = false;
    for (int k = 0; k < prog->command_types.count; k++) {
        const decl *d = prog->command_types.items[k];
        opens |= d != prog->prepared_ack && !decl_has_text(d);
    }
    if (opens) {
        sb_put(o, "static bool purr_embed_opening(void *start, int32_t type, const void *value, uint32_t size)\n{\n"
                  "    purr_start *s = start;\n    uint8_t bytes[PURR_COMMAND_BYTES];\n    uint32_t written = 0;\n    switch (type) {\n");
        for (int k = 0; k < prog->command_types.count; k++) {
            const decl *d = prog->command_types.items[k];
            if (d == prog->prepared_ack || decl_has_text(d)) continue;
            const char *name = type_cname(d);
            sb_printf(o, "    case %d: { // " STR_FMT "\n        if (size != sizeof(%s)) return false;\n        %s v;\n"
                         "        memcpy(&v, value, sizeof v);\n"
                         "        written = purr_write_command_%s((purr_entity){0}, v, bytes, (uint32_t)sizeof bytes);\n        break;\n    }\n",
                      types.count + k, STR_ARG(d->qualified), name, name, name);
        }
        sb_put(o, "    default:\n        return false;\n    }\n"
                  "    if (!written || !purr_game_check_command(bytes, written, NULL) || s->opening_size > PURR_START_OPENING\n"
                  "        || PURR_START_OPENING - s->opening_size < 2u + written) return false;\n"
                  "    s->opening[s->opening_size] = (uint8_t)written;\n    s->opening[s->opening_size + 1u] = (uint8_t)(written >> 8u);\n"
                  "    memcpy(s->opening + s->opening_size + 2u, bytes, written);\n    s->opening_size += 2u + written;\n"
                  "    return true;\n}\n\n");
    }

    // Scenes a match can start in, by name
    sb_put(o, "static bool purr_embed_start(void *start, const char *scene)\n{\n"
              "    purr_start *s = start;\n    memset(s, 0, sizeof *s);\n    s->scene = -1;\n    if (!scene) return true;\n");
    for (int i = 0; i < prog->start_scenes.count; i++) {
        const decl *d = prog->start_scenes.items[i];
        const type t = {TY_COMPONENT, (decl *)d};
        sb_printf(o, "    if (strcmp(scene, \"%s\") == 0) {\n        s->scene = %d;\n", layout_name(t), i);
        path_list paths = {0};
        text_paths(d, "", &paths);
        if (paths.count) sb_put(o, "        const uint64_t mark = purr_scratch_mark();\n");
        sb_printf(o, "        s->value.%s = ", type_cname(d));
        gen_value(g, o, d, NULL, 0);
        sb_put(o, ";\n");
        for (int k = 0; k < paths.count; k++) {
            sb_printf(o, "        memset(&s->value.%s.%s, 0, sizeof s->value.%s.%s);\n", type_cname(d), paths.items[k].path,
                      type_cname(d), paths.items[k].path);
        }
        if (paths.count) sb_put(o, "        purr_scratch_reset(mark);\n");
        sb_put(o, "        return true;\n    }\n");
    }
    sb_put(o, "    return false;\n}\n\n");

    // Each match component's declared defaults, which an editor shows for a field nothing sets
    sb_put(o, "static bool purr_embed_defaults(int32_t type, void *out, uint32_t size)\n{\n"
              "    (void)out;\n    (void)size;\n    switch (type) {\n");
    for (int c = 0; c < prog->components.count; c++) {
        if (embed_component_listed(g, c)) gen_embed_default(g, prog->components.items[c], layout_index(&types, prog->components.items[c]));
    }
    // ...and each local singleton's of the game's, which another program's component of it is authored from
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (layout_index(&types, d) >= 0 && d->is_local && !d->builtin && !d->part_of) gen_embed_default(g, d, layout_index(&types, d));
    }
    // ...and each command's, which another program's makes start at
    for (int k = 0; k < prog->command_types.count; k++) gen_embed_default(g, prog->command_types.items[k], types.count + k);
    sb_put(o, "    default:\n        return false;\n    }\n}\n\n");

    // The local fields another program gives a value (purr_embed_local_object): one of that program's own
    // objects, of a component's or a singleton's own local fields, by its place and size. The match holds none of these, so there's nothing of its here, and one inside a struct or a list is the
    // game's own to fill.
    sb_put(o, "static bool purr_embed_set_local(void *local_state, int32_t type, uint32_t offset, uint64_t birth, uint64_t lineage,\n"
              "                                 const void *value, uint32_t size)\n{\n"
              "    purr_local *l = local_state;\n    const purr_entity e = {birth, lineage};\n"
              "    (void)l;\n    (void)e;\n    (void)offset;\n    (void)value;\n"
              "    (void)size;\n    switch (type) {\n");
    for (int i = 0; i < prog->local_parts.count; i++) {
        const decl *part = prog->local_parts.items[i];
        const int index = layout_index(&types, part);
        int given = 0;
        for (int k = 0; k < part->fields.count; k++) given += embed_given(part->fields.items[k].type);
        if (index < 0 || !given || !part->part_of) continue;
        const char *name = type_cname(part), *said_name = embed_ctype(part);
        sb_printf(o, "    case %d: { // " STR_FMT "'s local fields\n        if (", index, STR_ARG(part->part_of->qualified));
        for (int k = 0, said = 0; k < part->fields.count; k++) {
            const field *f = &part->fields.items[k];
            if (!embed_given(f->type)) continue;
            sb_printf(o, "%s(offset != offsetof(%s, %s) || size != sizeof(((%s *)0)->%s))", said++ ? " && " : "", said_name, field_cname(f),
                      said_name, field_cname(f));
        }
        sb_put(o, ") return false;\n");
        gen_embed_given_at(o, part);
        if (part->kind == DECL_COMPONENT) {
            // Into the entity's row where it is, made with its declared defaults where it has none
            const char *table = fields_table(part), *columns = fields_columns(part);
            sb_printf(o, "        if (!birth && !lineage) return false;\n"
                         "        uint32_t row = purr_attached_find(&l->%s, %s, e);\n"
                         "        if (row == PURR_ATTACHED_NONE) row = purr_attach_%s(l, e);\n"
                         "        memcpy((uint8_t *)purr_attached_cell(&l->%s, %s, row) + offset, value, size);\n",
                      table, columns, name, table, columns);
        } else {
            sb_printf(o, "        memcpy((uint8_t *)&l->%s_local + offset, value, size);\n", type_cname(part->part_of));
        }
        sb_put(o, "        return true;\n    }\n");
    }
    // ...and a component's of a local entity, by the component's own type: its row's value, put back with the field
    for (int c = 0; c < prog->components.count; c++) {
        const decl *d = prog->components.items[c];
        const int index = layout_index(&types, d);
        int given = 0;
        for (int k = 0; k < d->fields.count; k++) given += embed_given(d->fields.items[k].type);
        if (embed_placement(g, c) < 0 || d->builtin || index < 0 || !given) continue;
        const char *name = type_cname(d), *placement = type_cname(d->local_placement), *said_name = embed_ctype(d);
        sb_printf(o, "    case %d: { // " STR_FMT ", of a local entity\n        if ((!birth && !lineage) || (", index, STR_ARG(d->qualified));
        for (int k = 0, said = 0; k < d->fields.count; k++) {
            const field *f = &d->fields.items[k];
            if (!embed_given(f->type)) continue;
            sb_printf(o, "%s(offset != offsetof(%s, %s) || size != sizeof(((%s *)0)->%s))", said++ ? " && " : "", said_name, field_cname(f),
                      said_name, field_cname(f));
        }
        sb_put(o, ")) return false;\n");
        gen_embed_given_at(o, d);
        sb_printf(o, "        %s held;\n        if (!purr_load_%s(l, e, &held)) return false;\n"
                     "        memcpy((uint8_t *)&held + offset, value, size);\n        return purr_store_%s(l, e, &held);\n    }\n",
                  name, placement, placement);
    }
    // ...and a local singleton's of the game's own, which a script hands its object whole (PurrRunner.Set)
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        const int index = layout_index(&types, d);
        int given = 0;
        for (int k = 0; k < d->fields.count; k++) given += embed_given(d->fields.items[k].type);
        if (!d->is_local || d->part_of || d->builtin || index < 0 || !given) continue;
        const char *name = type_cname(d), *said_name = embed_ctype(d);
        sb_printf(o, "    case %d: { // " STR_FMT ", this machine's\n        if (birth || lineage || (", index, STR_ARG(d->qualified));
        for (int k = 0, said = 0; k < d->fields.count; k++) {
            const field *f = &d->fields.items[k];
            if (!embed_given(f->type)) continue;
            sb_printf(o, "%s(offset != offsetof(%s, %s) || size != sizeof(((%s *)0)->%s))", said++ ? " && " : "", said_name, field_cname(f),
                      said_name, field_cname(f));
        }
        sb_put(o, ")) return false;\n");
        gen_embed_given_at(o, d);
        sb_printf(o, "        memcpy((uint8_t *)&l->%s + offset, value, size);\n        return true;\n    }\n", name);
    }
    sb_put(o, "    default:\n        return false;\n    }\n}\n\n");
    gen_embed_writes(g);
    const int workers = gen_embed_work(g, types.count + extras.count);

    // The tables
    int components = 0;
    for (int c = 0; c < prog->components.count; c++) components += embed_component_listed(g, c);
    if (components) {
        sb_put(o, "static const int32_t purr_embed_components[] = {");
        for (int c = 0; c < prog->components.count; c++) {
            if (embed_component_listed(g, c)) sb_printf(o, "%d, ", layout_index(&types, prog->components.items[c]));
        }
        sb_put(o, "};\nstatic const int32_t purr_embed_component_locals[] = {");
        for (int c = 0; c < prog->components.count; c++) {
            const decl *d = prog->components.items[c];
            if (embed_component_listed(g, c)) sb_printf(o, "%d, ", d->local_part ? layout_index(&types, d->local_part) : -1);
        }
        sb_put(o, "};\nstatic const bool purr_embed_component_scenes[] = {");
        for (int c = 0; c < prog->components.count; c++) {
            if (embed_component_listed(g, c)) sb_put(o, prog->components.items[c]->is_scene ? "true, " : "false, ");
        }
        sb_put(o, "};\n");
    }
    int singletons = 0;
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        singletons += !d->is_local && layout_index(&types, d) >= 0;
    }
    if (singletons) {
        sb_put(o, "static const int32_t purr_embed_singletons[] = {");
        for (int i = 0; i < prog->singletons.count; i++) {
            const decl *d = prog->singletons.items[i];
            if (!d->is_local && layout_index(&types, d) >= 0) sb_printf(o, "%d, ", layout_index(&types, d));
        }
        sb_put(o, "};\nstatic const int32_t purr_embed_singleton_locals[] = {");
        for (int i = 0; i < prog->singletons.count; i++) {
            const decl *d = prog->singletons.items[i];
            if (!d->is_local && layout_index(&types, d) >= 0) {
                sb_printf(o, "%d, ", d->local_part ? layout_index(&types, d->local_part) : -1);
            }
        }
        sb_put(o, "};\n");
    }
    if (prog->command_types.count) {
        sb_put(o, "static const purr_embed_named purr_embed_commands[] = {\n");
        for (int k = 0; k < prog->command_types.count; k++) {
            const type t = {TY_STRUCT, (decl *)prog->command_types.items[k]};
            sb_printf(o, "    {\"%s\", %d},\n", layout_name(t), types.count + k);
        }
        sb_put(o, "};\n");
    }
    const int events = embed_event_count(prog);
    if (events) {
        sb_put(o, "static const purr_embed_named purr_embed_events[] = {\n");
        for (int k = 0; k < prog->events.count; k++) {
            const decl *d = prog->events.items[k];
            if (!embed_tapped(d)) continue;
            const type t = {TY_STRUCT, (decl *)d};
            sb_printf(o, "    {\"%s\", %d},\n", layout_name(t), embed_event_type(prog, &types, d));
        }
        sb_put(o, "};\n");
    }
    if (prog->start_scenes.count) {
        sb_put(o, "static const char *const purr_embed_scenes[] = {");
        for (int i = 0; i < prog->start_scenes.count; i++) {
            const type t = {TY_COMPONENT, (decl *)prog->start_scenes.items[i]};
            sb_printf(o, "\"%s\", ", layout_name(t));
        }
        sb_put(o, "};\n");
    }
    // The components local entities have: each one's local placement, and the component it places
    int placements = 0;
    for (int c = 0; c < prog->components.count; c++) placements += embed_placement(g, c) >= 0;
    if (placements) {
        sb_put(o, "static const int32_t purr_embed_placements[] = {");
        for (int c = 0; c < prog->components.count; c++) {
            const int p = embed_placement(g, c);
            if (p >= 0) sb_printf(o, "%d, ", layout_index(&types, prog->components.items[p]));
        }
        sb_put(o, "};\nstatic const int32_t purr_embed_placement_of[] = {");
        for (int c = 0; c < prog->components.count; c++) {
            if (embed_placement(g, c) >= 0) sb_printf(o, "%d, ", layout_index(&types, prog->components.items[c]));
        }
        sb_put(o, "};\n");
    }
    int prefabs = 0;
    for (int i = 0; i < prog->decls.count; i++) prefabs += prog->decls.items[i]->kind == DECL_PREFAB;
    if (prefabs) {
        sb_put(o, "static const char *const purr_embed_prefabs[] = {");
        for (int i = 0; i < prog->decls.count; i++) {
            const decl *d = prog->decls.items[i];
            if (d->kind == DECL_PREFAB) sb_printf(o, "\"" STR_FMT "\", ", STR_ARG(d->qualified));
        }
        sb_put(o, "};\n");
    }
    const layout_decls enums = layout_enums(prog), kinds = layout_kinds(&types);
    const bool any_enums = enums.count + kinds.count > 0;
    if (any_enums) {
        sb_put(o, "static const uint8_t purr_embed_enum_sizes[] = {");
        for (int i = 0; i < enums.count; i++) sb_printf(o, "sizeof(%s), ", type_cname(enums.items[i]));
        for (int i = 0; i < kinds.count; i++) sb_put(o, "4, ");
        sb_put(o, "};\n");
    }
    gen_shapes(g, &extras);
    bool late = false; // [Embed] views, which gen_api wrote purr_frame_late for, and [Embed(n)] ones, purr_frame_pass
    int passes = 0;
    for (int i = 0; i < prog->views.count; i++) {
        late |= prog->views.items[i]->embed_late;
        if (prog->views.items[i]->embed_pass > passes) passes = prog->views.items[i]->embed_pass;
    }
    bool dev_commands = false;
    for (int i = 0; i < prog->command_types.count; ++i) {
        const decl *d = prog->command_types.items[i];
        if (!d->is_dev || !d->handlers.count) continue;
        if (!dev_commands) sb_printf(o, "static const purr_dev_command purr_dev_commands[%d] = {\n", prog->command_types.count);
        dev_commands = true;
        const decl *h = d->handlers.items[0];
        int target = h->per_entity ? -2 : -1;
        for (int j = 1; j < h->params.count; ++j) {
            const param *p = &h->params.items[j];
            if (p->type.kind != TY_COMPONENT || p->mode == PARAM_WITHOUT) continue;
            target = layout_index(&types, p->type.decl);
            break;
        }
        sb_printf(o, "    [%d] = {true, %s, %d},\n", i, h->ownership == OWNERSHIP_WITH ? "true" : "false", target);
    }
    if (dev_commands) sb_put(o, "};\n");
    // (The types' hash by a name of its own, which purr reads in this text of a game it hasn't built: build.c, game_types_in)
    sb_printf(o, "\nextern const purr_embed_game purr_game_embed;\n\n"
                 "static const uint64_t purr_game_types_hash = 0x%016llXull;\n\n"
                 "static uint32_t purr_embed_schema(char *out, uint32_t capacity)\n{\n"
                 "    return purr_schema_json(&%s, &purr_game_embed, purr_game_api.hash, purr_game_types_hash,\n"
                 "                            purr_game_api.title ? purr_game_api.title : \"\", purr_game_api.tick_rate, %s, out, capacity);\n}\n",
              (unsigned long long)g->types_hash, plain_layout(prog), dev_commands ? "purr_dev_commands" : "NULL");
    // Main's place among the scenes a match starts in (Session.Start() names it there), or -1 where none names it
    int main_scene = -1;
    for (int i = 0; i < prog->start_scenes.count; i++) {
        if (prog->start_scenes.items[i] == prog->main) main_scene = i;
    }
    const int camera = prog->camera_now ? layout_index(&types, prog->camera_now) : -1;
    if (camera >= 0) {
        sb_printf(o, "\n_Static_assert(sizeof(%s) == sizeof(purr_camera_sent), \"the camera as the host writes it\");\n",
                  type_cname(prog->camera_now));
    }
    if (prog->input) {
        sb_put(o, "\nstatic const int32_t purr_embed_inputs[] = {");
        if (several_inputs(prog)) {
            for (int i = 0; i < prog->inputs.count; i++) sb_printf(o, "%s%d", i ? ", " : "", layout_index(&types, prog->inputs.items[i]));
        } else {
            sb_printf(o, "%d", layout_index(&types, prog->input));
        }
        sb_put(o, "}; // What this machine sends\n");
    }
    int accumulates = 0;
    for (int i = 0; prog->input && i < (several_inputs(prog) ? prog->inputs.count : 1); i++) {
        const decl *d = several_inputs(prog) ? prog->inputs.items[i] : prog->input;
        for (int k = 0; k < d->fields.count; k++) {
            if (!field_accumulates(&d->fields.items[k])) continue;
            if (!accumulates++) sb_put(o, "\nstatic const purr_embed_field purr_embed_accumulates[] = {\n");
            sb_printf(o, "    {%d, %d}, // %s.%s\n", layout_index(&types, d), k, type_cname(d), field_cname(&d->fields.items[k]));
        }
    }
    if (accumulates) sb_put(o, "};\n");
    // Who is in the match, for the host to tell the other program who joined it and left (purr_embed_session_next)
    const decl *players = NULL;
    for (int i = 0; i < prog->singletons.count; i++) {
        if (str_eq_c(prog->singletons.items[i]->qualified, "PurrEmbedPlayers")) players = prog->singletons.items[i];
    }
    if (players) {
        const field *present = &players->fields.items[1];
        const decl *set = present->type.decl;
        sb_printf(o, "\nstatic void purr_embed_present(const void *world, purr_player_set *out)\n{\n"
                     "    const purr_world *w = world;\n"
                     "    purr_heaps *const was[2] = {purr_world_heaps[PURR_IN_MATCH], purr_world_heaps[PURR_IN_LOCAL]};\n"
                     "    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);\n"
                     "    const purr_map m = w->%s.%s;\n    const int32_t count = purr_map_count(m);\n"
                     "    int64_t order = 0;\n    int32_t next = 0, n = 0;\n"
                     "    for (int32_t i; n < count && (i = purr_map_next(m, &purr_map%d_kind, &order, &next)) >= 0; n++) {\n"
                     "        const purr_map%d_entry *entry = purr_map_entry(m, i, &purr_map%d_kind);\n"
                     "        purr_players_add(out, (uint32_t)purr_player_index(entry->%s));\n    }\n"
                     "    purr_text_use(was[PURR_IN_MATCH], was[PURR_IN_LOCAL]);\n}\n",
                  type_cname(players), field_cname(present), set->index, set->index, set->index, field_cname(&set->fields.items[0]));
    }
    sb_printf(o, "\nconst purr_embed_game purr_game_embed = {\n"
                 "    %d, %s, %s, %s,\n    %d, %s, %s,\n    %d, %s,\n    %d, %s,\n    %d, %s,\n    %s,\n    %d, %s, %s,\n"
                 "    purr_embed_view, purr_embed_command, purr_embed_start, purr_embed_schema, purr_embed_defaults,\n"
                 "    %d, %s,\n    purr_embed_set_local,\n    purr_embed_write_local,\n    purr_embed_write_local_field,\n    purr_embed_read_local_field,\n    %d, %s, %s,\n    %s,\n"
                 "    purr_embed_write_match_field,\n    purr_embed_edit_match_field,\n    %s,\n    %d,\n    %d,\n    %s, %du,\n    %d, %s, %s, %s, %s, %s, %s,\n    %s,\n    %s,\n"
                 "    %du, // The front end's words (purr_front)\n    %d, %s,\n    %d, %s,\n    %s,\n    %s,\n    %s,\n    &%s,\n};\n",
              components, components ? "purr_embed_components" : "NULL", components ? "purr_embed_component_locals" : "NULL",
              components ? "purr_embed_component_scenes" : "NULL",
              singletons, singletons ? "purr_embed_singletons" : "NULL", singletons ? "purr_embed_singleton_locals" : "NULL",
              prog->command_types.count, prog->command_types.count ? "purr_embed_commands" : "NULL",
              prog->start_scenes.count, prog->start_scenes.count ? "purr_embed_scenes" : "NULL",
              prefabs, prefabs ? "purr_embed_prefabs" : "NULL",
              g->shape_table,
              extras.count + work_types, extras.count + work_types ? "purr_embed_extra_types" : "NULL",
              any_enums ? "purr_embed_enum_sizes" : "NULL", events,
              events ? "purr_embed_events" : "NULL",
              placements, placements ? "purr_embed_placements" : "NULL", placements ? "purr_embed_placement_of" : "NULL",
              late ? "purr_frame_late" : "NULL", opens ? "purr_embed_opening" : "NULL", main_scene, camera,
              passes ? "purr_frame_pass" : "NULL", passes,
              workers, workers ? "purr_embed_workers" : "NULL", workers ? "purr_embed_work" : "NULL",
              workers ? "purr_embed_work_take" : "NULL", workers ? "purr_embed_work_forget" : "NULL",
              workers ? "purr_embed_work_priority" : "NULL", workers ? "purr_embed_work_frame" : "NULL",
              events ? "purr_embed_taken" : "NULL", events ? "purr_embed_hear_again" : "NULL", (unsigned)embed_front(),
              !prog->input ? 0 : several_inputs(prog) ? prog->inputs.count : 1, prog->input ? "purr_embed_inputs" : "NULL",
              accumulates, accumulates ? "purr_embed_accumulates" : "NULL", players ? "purr_embed_present" : "NULL",
              g->opts->dev ? "true" : "false", prog->local_objects ? "purr_embed_beside" : "NULL", plain_layout(prog));
}
