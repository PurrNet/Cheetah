// Whether the local state keeps which prefab each of its prefab roots is of (purr_prefabs): a build for another program
// (purrc --embed) whose local code spawns or loads a prefab, whose view rules show local entities by their prefab
// (purr_packet.shown_local_prefabs)
static bool local_prefab_roots(const gen *g)
{
    if (!g->opts->embed) return false;
    for (int s = 0; s < g->prog->prefab_sites.count; s++) {
        if (g->prog->prefab_sites.items[s]->local_world) return true;
    }
    return false;
}

// A prefab's place among the game's prefabs, as the schema lists them (purr_embed_game.prefabs: their declarations'
// order), or -1
static int prefab_number(const program *prog, const decl *prefab)
{
    int n = 0;
    for (int i = 0; i < prog->decls.count; i++) {
        if (prog->decls.items[i]->kind != DECL_PREFAB) continue;
        if (prog->decls.items[i] == prefab) return n;
        n++;
    }
    return -1;
}

// What notes a local prefab's root and which prefab it's of, and finds it: a table beside the local world's entities
// (purr/attached.h), a row for each root, the rows of entities that are gone taken out each time it doubles. Local
// handles are never made again, so a row left over is no other entity's.
static void gen_prefab_roots(gen *g)
{
    if (!local_prefab_roots(g)) return;
    sb_put(&g->c, "static const uint32_t purr_sizes_prefabs[] = {sizeof(purr_entity), sizeof(uint32_t)};\n"
                  "static const purr_columns purr_columns_prefabs = {2, 6, purr_sizes_prefabs};\n\n"
                  "// A local prefab's root: which prefab it's of, its number among the game's (purr_embed_game.prefabs)\n"
                  "PURR_HELPER void purr_note_prefab(purr_local *l, const purr_entity e, const uint32_t prefab)\n{\n"
                  "    purr_attached *a = &l->purr_prefabs;\n"
                  "    if (a->rows.count >= 64u && (a->rows.count & (a->rows.count - 1u)) == 0u) {\n"
                  "        for (uint32_t i = a->rows.count; i-- > 0;) {\n"
                  "            if (!purr_entity_alive(&l->entities, purr_attached_entity(a, &purr_columns_prefabs, i))) {\n"
                  "                purr_attached_remove(a, &purr_columns_prefabs, i);\n"
                  "            }\n"
                  "        }\n"
                  "    }\n"
                  "    uint32_t row = purr_attached_find(a, &purr_columns_prefabs, e);\n"
                  "    if (row == PURR_ATTACHED_NONE) row = purr_attached_add(a, &purr_columns_prefabs, e);\n"
                  "    *(uint32_t *)purr_attached_cell(a, &purr_columns_prefabs, row) = prefab;\n}\n\n"
                  "// ...and the prefab a local entity is the root of, or UINT32_MAX for none\n"
                  "PURR_HELPER uint32_t purr_prefab_of(const purr_local *l, const purr_entity e)\n{\n"
                  "    const uint32_t row = purr_attached_find(&l->purr_prefabs, &purr_columns_prefabs, e);\n"
                  "    return row == PURR_ATTACHED_NONE ? UINT32_MAX\n"
                  "                                     : *(const uint32_t *)purr_attached_get(&l->purr_prefabs, &purr_columns_prefabs, row);\n}\n\n");
}

// What a prefab gives a component's field: an initializer's value, or its declared default, or NULL for its type's
static expr *prefab_field_value(const expr *component, const field *f)
{
    expr *value = declared_default(f);
    for (int k = 0; k < component->inits.count; k++) if (component->inits.items[k].field == f) value = component->inits.items[k].value;
    return value;
}

// Whether that is no more than zero bytes, as a row that says nothing of the field has them
static bool prefab_field_zero(const field *f, const expr *value)
{
    if (!value) return !default_makes(f->type) && (f->type.kind != TY_STRUCT || !has_defaults(f->type.decl));
    if (value->kind != E_DEFAULT) return false;
    switch (f->type.kind) {
    case TY_STRING: case TY_LIST: case TY_MAP: case TY_SET: case TY_RESIDENT: return true;
    default: return false;
    }
}

// Whether C can have it in a constant
static bool prefab_field_constant(const field *f, const expr *value)
{
    if (prefab_field_zero(f, value)) return true;
    return value ? data_static_const_ok(value, f->type) : data_static_struct_ok(f->type.decl, NULL, 0);
}

// The recorders sites share. A Spawn through a value is a site for each prefab it can name (check_prefab_choice), and
// a game's few such Spawns, each written out for every prefab, were 2,018 recorders of 598 kinds: a quarter of a big
// game's C. What a recorder is depends on its prefab, on where it goes, on whether it's loaded, and on which of the
// root's components and fields the site gives; the values given are its parameters. Below the root it depends on the
// prefab and where it goes alone, so recorders that differ in what the root is given share the rows below it.
static bool prefab_rows_alike(const expr *a, const expr *b)
{
    const prefab_instance *p = a->prefab, *q = b->prefab;
    if (p->declaration != q->declaration || a->local_world != b->local_world || p->entities.count != q->entities.count) return false;
    for (int i = 1; i < p->entities.count; i++) {
        const prefab_entity *x = &p->entities.items[i], *y = &q->entities.items[i];
        if (x->parent != y->parent || x->spawn->spawn_archetype != y->spawn->spawn_archetype
            || x->spawn->args.count != y->spawn->args.count) return false;
    }
    return true;
}

static bool prefab_recorders_alike(const expr *a, const expr *b)
{
    const prefab_instance *p = a->prefab, *q = b->prefab;
    const expr *x = p->entities.items[0].spawn, *y = q->entities.items[0].spawn;
    if (p->load != q->load || x->spawn_archetype != y->spawn_archetype || x->args.count != y->args.count
        || p->overrides.count != q->overrides.count) return false;
    for (int j = 0; j < x->args.count; j++) if (x->args.items[j]->type_decl != y->args.items[j]->type_decl) return false;
    for (int j = 0; j < p->overrides.count; j++) {
        const expr *v = p->overrides.items[j], *u = q->overrides.items[j];
        if (v->type_decl != u->type_decl || (v->kind == E_LITERAL) != (u->kind == E_LITERAL)) return false;
        if (v->kind != E_LITERAL) continue;
        if (v->inits.count != u->inits.count) return false;
        for (int k = 0; k < v->inits.count; k++) if (v->inits.items[k].field != u->inits.items[k].field) return false;
    }
    return prefab_rows_alike(a, b);
}

// purr_prefab<number of the prefab>_<which of its recorders>: names that stay as code that spawns other prefabs is
// written, so that an edit leaves the generated files these are in as they were
static void prefab_recorder_name(const gen *g, sb *o, const int site)
{
    const prefab_recorder *const r = &g->prefab_recorders[g->prefab_recorders[site].same];
    sb_printf(o, "purr_prefab%d_%d", r->number, r->nth);
}

static bool prefab_choices_alike(const gen *g, const expr *a, const expr *b)
{
    if (a->local_world != b->local_world || a->prefab_choices.count != b->prefab_choices.count || !a->prefab_choices.count) return false;
    for (int k = 0; k < a->prefab_choices.count; k++) {
        const expr *x = a->prefab_choices.items[k], *y = b->prefab_choices.items[k];
        if (x->prefab_choice != y->prefab_choice || g->prefab_recorders[x->prefab->index].same != g->prefab_recorders[y->prefab->index].same) return false;
    }
    return true; // (What each gives the root is among what makes its recorder)
}

static void share_prefab_recorders(gen *g)
{
    const program *prog = g->prog;
    const int count = prog->prefab_sites.count;
    g->prefab_choice_same = arena_alloc(sizeof(int) * (size_t)(prog->prefab_choices.count + 1));
    for (int s = 0; s < prog->prefab_choices.count; s++) g->prefab_choice_same[s] = s;
    if (!count) return;
    // The sites of each prefab in order, found by the prefab
    uint32_t slots = 16;
    while (slots < (uint32_t)count * 2u) slots *= 2;
    typedef struct { const decl *of; int first, last, number, made; } prefab_place;
    prefab_place *places = arena_alloc(sizeof *places * slots);
    memset(places, 0, sizeof *places * slots);
    int *next = arena_alloc(sizeof *next * (size_t)count);
    g->prefab_recorders = arena_alloc(sizeof *g->prefab_recorders * (size_t)count);
    int number = 0;
    VEC(const decl *) prefabs = {0};
    for (int i = 0; i < prog->decls.count; i++) if (prog->decls.items[i]->kind == DECL_PREFAB) vec_push(prefabs, prog->decls.items[i]);
    // Every prefab a site names has its place first, so its number is its own among the game's (prefab_number)
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < (pass ? prefabs.count : count); i++) {
            const decl *of = pass ? prefabs.items[i] : prog->prefab_sites.items[i]->prefab->declaration;
            uint32_t at = (uint32_t)((uintptr_t)of >> 4) * 0x9E3779B1u & (slots - 1u);
            while (places[at].of && places[at].of != of) at = (at + 1u) & (slots - 1u);
            if (pass) {
                if (places[at].of) places[at].number = number;
                number++;
                continue;
            }
            next[i] = -1;
            if (!places[at].of) places[at] = (prefab_place){.of = of, .first = i, .last = i, .number = -1};
            else {
                next[places[at].last] = i;
                places[at].last = i;
            }
        }
    }
    for (uint32_t at = 0; at < slots; at++) {
        if (!places[at].of) continue;
        for (int i = places[at].first; i >= 0; i = next[i]) {
            const expr *site = prog->prefab_sites.items[i];
            prefab_recorder *const r = &g->prefab_recorders[i];
            *r = (prefab_recorder){.same = i, .rows = i, .number = places[at].number};
            for (int j = places[at].first; j != i; j = next[j]) {
                const prefab_recorder *const other = &g->prefab_recorders[j];
                if (r->rows == i && other->rows == j && prefab_rows_alike(prog->prefab_sites.items[j], site)) r->rows = j;
                if (other->same == j && prefab_recorders_alike(prog->prefab_sites.items[j], site)) {
                    r->same = j;
                    break;
                }
            }
            if (r->same == i) r->nth = places[at].made++;
        }
    }
    for (int s = 0; s < prog->prefab_choices.count; s++) {
        for (int j = 0; j < s && g->prefab_choice_same[s] == s; j++) {
            if (g->prefab_choice_same[j] == j && prefab_choices_alike(g, prog->prefab_choices.items[j], prog->prefab_choices.items[s])) g->prefab_choice_same[s] = j;
        }
    }
}

// Whether any of the entities `p` makes, or with NULL those any prefab does, is under nothing (`loose entity`)
static bool prefab_loose(const program *prog, const prefab_instance *p)
{
    for (int i = 1; p && i < p->entities.count; i++) if (p->entities.items[i].parent < 0) return true;
    for (int s = 0; !p && s < prog->prefab_sites.count; s++) if (prefab_loose(prog, prog->prefab_sites.items[s]->prefab)) return true;
    return false;
}

// What records an entity of a tree from the row it starts with. The rows are constants and this is one function, so
// a prefab is data to the C compiler, with code for what a constant can't be alone: a handle, an asset, text.
static void gen_prefab_push(gen *g, const bool local)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const char *p = world_prefix(local);
    bool any = false, below = false;
    bool *under = arena_alloc((size_t)(prog->archetypes.count + 1)); // The archetypes entities below a root start in
    memset(under, 0, (size_t)(prog->archetypes.count + 1));
    for (int s = 0; s < prog->prefab_sites.count; s++) {
        const expr *site = prog->prefab_sites.items[s];
        if (site->local_world != local) continue;
        any = true;
        for (int i = 1; i < site->prefab->entities.count; i++) under[site->prefab->entities.items[i].spawn->spawn_archetype] = below = true;
    }
    if (!any) return;
    sb_printf(o, "PURR_HELPER __attribute__((noinline)) purr_command *%sprefab_push(%s *w, const purr_entity scene, const purr_entity e, const purr_prefab_row *row)\n{\n"
                 "    purr_command *const c = %scmd_push(w, PURR_CMD_SPAWN, row->kind, e, row->size);\n"
                 "    c->prefab_pending = 1;\n    memcpy((uint8_t *)c + row->at, row->values, row->bytes);\n    c->data.scene = scene;\n    return c;\n}\n\n",
              p, world_type(local), p);
    if (!below) return;
    if (!local && prefabs_own_loose(prog))
        sb_put(o, "PURR_HELPER void purr_own_loose(purr_world *w, const purr_entity e, const purr_entity root)\n{\n"
                  "    purr_command *const c = purr_cmd_push(w, PURR_CMD_OWN_LOOSE, 0, e, PURR_COMMAND_SIZE(parent));\n"
                  "    memset(&c->data.parent, 0, sizeof c->data.parent);\n    c->data.parent.parent = root;\n}\n\n");
    sb_printf(o, "// The rows from `from` to `to` of a tree, each as it's written\n"
                 "PURR_HELPER __attribute__((noinline)) void %sprefab_rows(%s *w, const purr_entity scene, const purr_entity *nodes, const purr_prefab_row *rows, const uint32_t from, const uint32_t to)\n{\n"
                 "    for (uint32_t i = from; i < to; i++) {\n        purr_command *const c = %sprefab_push(w, scene, nodes[i], &rows[i]);\n        (void)c;\n", p, world_type(local), p);
    bool text = false;
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (!under[a] || !spawn_has_text(g, a)) continue;
        if (!text) sb_put(o, "        switch (rows[i].kind) {\n");
        text = true;
        sb_printf(o, "        case %d: purr_own_spawn%d(&c->data.spawn%d.values, %s); break;\n", a, a, a, world_where(local));
    }
    if (text) sb_put(o, "        default: break;\n        }\n");
    sb_put(o, "    }\n}\n\n");
    sb_printf(o, "// ...then what each is under, and then that each is there, the root first\n"
                 "PURR_HELPER __attribute__((noinline)) void %sprefab_ready(%s *w, const purr_entity *nodes, const purr_prefab_row *rows, const uint32_t count, const uint32_t root)\n{\n"
                 "    for (uint32_t i = 1; i < count; i++) %s%scmd_parent(w, nodes[i], nodes[rows[i].parent], false);\n%s"
                 "    %scmd_push(w, PURR_CMD_PREFAB_READY, root, nodes[0], PURR_COMMAND_HEAD);\n"
                 "    for (uint32_t i = 1; i < count; i++) %scmd_push(w, PURR_CMD_PREFAB_READY, rows[i].kind, nodes[i], PURR_COMMAND_HEAD);\n}\n\n",
              p, world_type(local), prefab_loose(prog, NULL) ? "if (rows[i].parent != UINT32_MAX) " : "", p,
              !local && prefabs_own_loose(prog) ? "    for (uint32_t i = 1; i < count; i++) if (rows[i].parent == UINT32_MAX) purr_own_loose(w, nodes[i], nodes[0]);\n" : "", p, p);
}

// The place a row says what it's under has of an entity of `p`
static const char *prefab_under(const prefab_instance *p, const int n)
{
    static char under[16];
    if (n && p->entities.items[n].parent < 0) return "UINT32_MAX";
    snprintf(under, sizeof under, "%d", n ? p->entities.items[n].parent : 0);
    return under;
}

// A component's value as a constant, without the fields that aren't one: those are given after (gen_prefab_given)
static void gen_prefab_constant(gen *g, sb *o, const expr *component)
{
    const decl *d = component->type_decl;
    sb_put(o, "{");
    int written = 0;
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        const expr *value = prefab_field_value(component, f);
        if (prefab_field_zero(f, value) || !prefab_field_constant(f, value)) continue;
        sb_printf(o, "%s.%s = ", written++ ? ", " : "", field_cname(f));
        if (value) gen_data_static_const(g, o, value, f->type);
        else gen_data_static_struct(g, o, f->type.decl, NULL, 0);
    }
    if (!written) sb_put(o, "0");
    sb_put(o, "}");
}

static void gen_prefab_row(gen *g, sb *body, const expr *spawn)
{
    sb_put(body, "{");
    if (!spawn->args.count) sb_put(body, "0");
    for (int j = 0; j < spawn->args.count; j++) {
        const expr *v = spawn->args.items[j];
        const char *name = type_cname(v->type_decl);
        sb_printf(body, ".%s = ", name);
        gen_prefab_constant(g, body, v);
        sb_put(body, ", ");
        if (v->type_decl->is_sparse) sb_printf(body, ".purr_has_%s = 1, ", name);
    }
    sb_put(body, "}");
}

// The fields of an entity's row that no constant can be: `at` is its values, in its command
static void gen_prefab_given(gen *g, sb *o, const expr *spawn, const char *at)
{
    for (int j = 0; j < spawn->args.count; j++) {
        const expr *v = spawn->args.items[j];
        const decl *d = v->type_decl;
        for (int i = 0; i < d->fields.count; i++) {
            const field *f = &d->fields.items[i];
            expr *value = prefab_field_value(v, f);
            if (prefab_field_constant(f, value)) continue;
            sb_printf(o, "    %s.%s.%s = ", at, type_cname(d), field_cname(f));
            if (!value) gen_default(g, o, f->type);
            else if (f->type.kind == TY_STRING) { // Borrowed: the world takes its own copy below
                sb_put(o, "purr_text_temp(");
                gen_expr(g, o, value);
                sb_put(o, ")");
            } else gen_value_of(g, o, value, f->type);
            sb_put(o, ";\n");
        }
    }
}

// Whether a component says where an entity is: its Transform, or its body in a physics package's world
static bool says_place(const program *prog, const decl *comp)
{
    return comp == prog->transform || str_eq_c(comp->qualified, "Box3D.Body") || str_eq_c(comp->qualified, "Box2D.Body");
}

// Whether override `j`, of a component the prefab's root hasn't, is a place that another of them says too: a front end
// that can't tell what the prefab is says it both ways (a Godot scene made as a Node3D, which a body is too), and the one
// the root has takes it. Of a root that has neither, the first is the one said to be missing
static bool place_taken(const program *prog, const expr *spawn, const prefab_instance *p, const int j)
{
    if (!says_place(prog, p->overrides.items[j]->type_decl)) return false;
    for (int i = 0; i < p->overrides.count; i++) {
        const decl *other = p->overrides.items[i]->type_decl;
        if (i == j || !says_place(prog, other)) continue;
        if (i < j) return true;
        for (int k = 0; k < spawn->args.count; k++)
            if (spawn->args.items[k]->type_decl == other) return true;
    }
    return false;
}

// Records entity `n` from its row, a C expression: what no constant can be is given to its command there, and what
// the site gives the root, before the world takes its own copy of its text
static void gen_prefab_command(gen *g, sb *o, const prefab_instance *p, const int n, const bool local, const char *row)
{
    const expr *spawn = p->entities.items[n].spawn;
    const int a = spawn->spawn_archetype;
    sb_printf(o, "    purr_command *const c%d = %sprefab_push(w, scene, purr_nodes[%d], %s);\n    (void)c%d;\n", n, world_prefix(local), n, row, n);
    char at[64], by[48];
    snprintf(at, sizeof at, "c%d->data.spawn%d.values", n, a);
    snprintf(by, sizeof by, "purr_nodes[%d].lineage", n); // (Its objects are of the entity itself)
    const made_by was = gen_by_given(g, local ? by_this_machine : by);
    gen_prefab_given(g, o, spawn, at);
    g->by = was;
    for (int j = 0; n == 0 && j < p->overrides.count; j++) {
        const expr *value = p->overrides.items[j];
        const decl *comp = value->type_decl;
        const decl *placed = comp->local_placement && local ? comp->local_placement : comp;
        bool held = false; // (One given `ifPresent:` that the prefab's root has none of is set nowhere)
        for (int k = 0; k < spawn->args.count && !held; k++) held = spawn->args.items[k]->type_decl == placed;
        if (!held) {
            // ...and a front end's is a line of the developer's that did nothing, said once as a use that misses is (untested.h)
            // (a release says C#'s alone)
            const diag_host host = diag_host_of(value->at);
            if (host == DIAG_HOST_PURR || (g->opts->strip_names && host != DIAG_HOST_UNITY && host != DIAG_HOST_GODOT_CSHARP)) continue;
            if (place_taken(g->prog, spawn, p, j)) continue;
            char type[128], from[256];
            host_type_name(value->at, str_to_cstr(comp->qualified), type, sizeof type);
            sb text = {0};
            sb_printf(&text, host_text(value->at, HW_MISSED_MADE), host_prefab_name(value->at, str_to_cstr(p->declaration->name), from, sizeof from),
                      type, type);
            expr said = *value;
            said.expected = str_from(text.data);
            sb_put(o, "    ");
            gen_missed(g, o, &said);
            sb_put(o, ";\n");
            continue;
        }
        if (value->kind != E_LITERAL) {
            sb_printf(o, "    %s.%s = override%d;\n", at, type_cname(placed), j);
        } else {
            for (int f = 0; f < value->inits.count; f++) {
                const field *field = value->inits.items[f].field;
                if (!field) continue;
                sb_printf(o, "    %s.%s.%s = override%d.%s;\n", at, type_cname(placed), field_cname(field), j, field_cname(field));
            }
        }
    }
    if (spawn_has_text(g, a)) sb_printf(o, "    purr_own_spawn%d(&%s, %s);\n", a, at, world_where(local));
}

// (An object a row's values start with is made in the match)
static const char *prefab_world(const gen *g, const bool local)
{
    return g->prog->uses_shared && !local ? "    purr_world *const purr_w = w;\n    (void)purr_w;\n" : "";
}

static void gen_prefab_entity(gen *g, sb *o, const prefab_instance *p, const int n, const bool local)
{
    const expr *spawn = p->entities.items[n].spawn;
    const int a = spawn->spawn_archetype;
    sb_printf(o, "    static const purr_spawn%d values%d = ", a, n);
    gen_prefab_row(g, o, spawn);
    sb_printf(o, ";\n    static const purr_prefab_row row%d = PURR_PREFAB_ROW(%d, %s, &values%d);\n", n, a, prefab_under(p, n), n);
    char row[32];
    snprintf(row, sizeof row, "&row%d", n);
    gen_prefab_command(g, o, p, n, local, row);
}

// A Unity level is one prefab. Emit constant rows as data, not thousands of independent
// initializers in one function. A row needing live handles, assets or heap values uses the
// ordinary recorder in a bounded helper. Only the storage is grouped, never the commands.
static bool prefab_static_row(const expr *spawn)
{
    for (int j = 0; j < spawn->args.count; j++) {
        const expr *v = spawn->args.items[j];
        for (int i = 0; i < v->type_decl->fields.count; i++) {
            const field *f = &v->type_decl->fields.items[i];
            if (!prefab_field_constant(f, prefab_field_value(v, f))) return false;
        }
    }
    return true;
}

enum { PREFAB_BATCH = 32 };
typedef struct prefab_rows { int first, last, count; } prefab_rows;
typedef struct prefab_table {
    prefab_rows *tables;
    int *next;
    int dynamic;
    sb layout;
} prefab_table;

// Keep just the row indices until the enclosing recorder can be emitted. Building
// the values into per-type strings and then a function-sized string kept two extra
// copies (including each builder's growth buffers) alive for the entire compile.
static void gen_prefab_batches(gen *g, const prefab_instance *p, const bool local, prefab_table *table)
{
    table->tables = arena_alloc((size_t)g->prog->archetypes.count * sizeof *table->tables);
    table->next = arena_alloc((size_t)p->entities.count * sizeof *table->next);
    sb *body = &table->layout;
    const int count = p->entities.count;
    sb name = {0};
    prefab_recorder_name(g, &name, p->index);
    int dynamic = 0;
    sb *o = &g->c;
    sb_printf(body, "    static const struct { int parent, kind, row; } layout[%d] = {\n"
                    "        {-1, %d, 0},\n", count, p->entities.items[0].spawn->spawn_archetype);
    for (int i = 1; i < count; i++) {
        const prefab_entity *item = &p->entities.items[i];
        const expr *spawn = item->spawn;
        const int a = spawn->spawn_archetype;
        int row;
        if (prefab_static_row(spawn)) {
            prefab_rows *t = &table->tables[a];
            row = t->count++;
            if (t->last) table->next[t->last] = i;
            else t->first = i;
            t->last = i;
        } else {
            // Negative rows select a helper. Each sees the complete handle array for forward references.
            row = -1 - dynamic / PREFAB_BATCH;
            if (dynamic % PREFAB_BATCH == 0) {
                sb_printf(o, "PURR_HELPER __attribute__((noinline)) void %s_batch%d(%s *w, purr_entity scene, "
                          "const purr_entity *purr_nodes, int i)\n{\n%s    switch (i) {\n", name.data, dynamic / PREFAB_BATCH, world_type(local),
                          prefab_world(g, local));
            }
            sb_printf(o, "    case %d: {\n", i);
            gen_prefab_entity(g, o, p, i, local);
            sb_put(o, "        break;\n    }\n");
            if (++dynamic % PREFAB_BATCH == 0) sb_put(o, "    }\n}\n\n");
        }
        sb_printf(body, "        {%d, %d, %d},\n", item->parent, a, row);
    }
    if (dynamic % PREFAB_BATCH) sb_put(o, "    }\n}\n\n");
    table->dynamic = dynamic;
}

// Repeated scenery usually varies only in node id and transform. Store its common
// values once. Keep the ordinary table for different component/field lists, values
// without an exact comparison, or enough variation to make a row copy preferable.
enum { PREFAB_COLUMNS = 8 };
typedef struct prefab_column { int component, init; } prefab_column;

static int prefab_columns(const prefab_instance *p, const prefab_table *table, const int a, prefab_column *columns)
{
    const prefab_rows *rows = &table->tables[a];
    if (rows->count < PREFAB_BATCH) return -1;
    const expr *base = p->entities.items[rows->first].spawn;
    int fields = 0, count = 0;
    for (int j = 0; j < base->args.count; j++) {
        const expr *v = base->args.items[j];
        const decl *d = v->type_decl;
        fields += d->fields.count;
        for (int k = 0; k < v->inits.count; k++) {
            const field *f = v->inits.items[k].field;
            // gen_data_static_struct only writes fields bound to this placement.
            int m = 0;
            while (m < d->fields.count && &d->fields.items[m] != f) m++;
            if (m == d->fields.count) return -1;
        }
    }
    for (int i = table->next[rows->first]; i; i = table->next[i]) {
        const expr *spawn = p->entities.items[i].spawn;
        if (spawn->args.count != base->args.count) return -1;
        for (int j = 0; j < base->args.count; j++) {
            const expr *v = base->args.items[j], *other = spawn->args.items[j];
            if (v->type_decl != other->type_decl || v->inits.count != other->inits.count) return -1;
            for (int k = 0; k < v->inits.count; k++) {
                const field_init *x = &v->inits.items[k], *y = &other->inits.items[k];
                if (x->field != y->field) return -1;
                if (x->value->enum_member && x->value->enum_member == y->value->enum_member) continue;
                if (!x->numbers || !y->numbers) return -1;
                if (prefab_same_numbers(x->numbers, y->numbers)) continue;
                if (x->field->type.kind < TY_BOOL || x->field->type.kind > TY_QUATERNION) return -1;
                int n = 0;
                while (n < count && (columns[n].component != j || columns[n].init != k)) n++;
                if (n < count) continue;
                if (count == PREFAB_COLUMNS || count >= fields / 2) return -1;
                columns[count++] = (prefab_column){j, k};
            }
        }
    }
    return count;
}

static const field_init *prefab_cell(const expr *spawn, const prefab_column column)
{
    return &spawn->args.items[column.component]->inits.items[column.init];
}

static void gen_prefab_values(gen *g, const prefab_instance *p, const prefab_table *table, const int a, const char *prefix)
{
    sb *body = &g->c;
    const int first = table->tables[a].first;
    const expr *base = p->entities.items[first].spawn;
    prefab_column columns[PREFAB_COLUMNS];
    const int count = prefab_columns(p, table, a, columns);
    if (count >= 0) {
        sb_printf(body, "            static const purr_spawn%d base = ", a);
        gen_prefab_row(g, body, base);
        sb_put(body, ";\n");
    }
    if (count != 0) {
        if (count < 0) sb_printf(body, "            static const purr_spawn%d values[] = {\n", a);
        else {
            sb_put(body, "            static const struct {");
            for (int n = 0; n < count; n++)
                sb_printf(body, " %s f%d;", c_type(prefab_cell(base, columns[n])->field->type), n);
            sb_put(body, " } values[] = {\n");
        }
        for (int i = first; i; i = table->next[i]) {
            const expr *spawn = p->entities.items[i].spawn;
            sb_put(body, "            ");
            if (count < 0) gen_prefab_row(g, body, spawn);
            else {
                sb_put(body, "{");
                for (int n = 0; n < count; n++) {
                    if (n) sb_put(body, ", ");
                    const field_init *cell = prefab_cell(spawn, columns[n]);
                    gen_data_static_const(g, body, cell->value, cell->field->type);
                }
                sb_put(body, "}");
            }
            sb_put(body, ",\n");
        }
        sb_put(body, "            };\n");
    }
    sb_printf(body, "            purr_command *c = %scmd_push(w, PURR_CMD_SPAWN, %d, purr_nodes[i], PURR_COMMAND_SIZE(spawn%d));\n"
                    "            c->prefab_pending = 1;\n            c->data.spawn%d.values = %s;\n",
              prefix, a, a, a, count < 0 ? "values[row]" : "base");
    for (int n = 0; n < count; n++) {
        const expr *v = base->args.items[columns[n].component];
        sb_printf(body, "            c->data.spawn%d.values.%s.%s = values[row].f%d;\n", a,
                  type_cname(v->type_decl), field_cname(prefab_cell(base, columns[n])->field), n);
    }
    sb_put(body, "            c->data.scene = scene;\n");
}

static void gen_prefab_table(gen *g, const prefab_instance *p, const bool local, const prefab_table *table)
{
    const char *prefix = world_prefix(local);
    const int count = p->entities.count;
    sb name = {0};
    prefab_recorder_name(g, &name, p->index);
    sb *body = &g->c;
    sb_putn(body, table->layout.data, table->layout.len);
    sb_printf(body, "    };\n    for (int i = 1; i < %d; i++) {\n", count);
    sb_put(body, "        const int row = layout[i].row;\n"
                 "        switch (row < 0 ? row : layout[i].kind) {\n");
    for (int a = 0; a < g->prog->archetypes.count; a++) {
        if (!table->tables[a].count) continue;
        sb_printf(body, "        case %d: {\n", a);
        gen_prefab_values(g, p, table, a, prefix);
        if (spawn_has_text(g, a)) sb_printf(body, "            purr_own_spawn%d(&c->data.spawn%d.values, %s);\n", a, a, world_where(local));
        sb_put(body, "            break;\n        }\n");
    }
    for (int k = 0; k * PREFAB_BATCH < table->dynamic; k++)
        sb_printf(body, "        case %d: %s_batch%d(w, scene, purr_nodes, i); break;\n", -1 - k, name.data, k);
    sb own = {0};
    sb_put(&own, "");
    if (!local && p->owns_below && prefab_loose(g->prog, p))
        sb_printf(&own, "    for (int i = 1; i < %d; i++) if (layout[i].parent < 0) purr_own_loose(w, purr_nodes[i], purr_nodes[0]);\n", count);
    sb_printf(body, "        }\n    }\n"
                    "    for (int i = 1; i < %d; i++) %s%scmd_parent(w, purr_nodes[i], purr_nodes[layout[i].parent], false);\n%s"
                    "    for (int i = 0; i < %d; i++) %scmd_push(w, PURR_CMD_PREFAB_READY, i ? (uint32_t)layout[i].kind : root, purr_nodes[i], PURR_COMMAND_HEAD);\n",
              count, prefab_loose(g->prog, p) ? "if (layout[i].parent >= 0) " : "", prefix, own.data, count, prefix);
}

// The rows of a tree below its root, what each is under and that each is there: <recorder>_rows
static void gen_prefab_below(gen *g, const prefab_instance *p, const bool local, const char *name)
{
    sb *o = &g->c;
    const int count = p->entities.count;
    const char *prefix = world_prefix(local);
    prefab_table table = {0};
    const bool large = count > 128;
    if (large) gen_prefab_batches(g, p, local, &table);
    sb_printf(o, "PURR_HELPER __attribute__((noinline)) void %s_rows(%s *w, const purr_entity scene, const purr_entity *purr_nodes, const uint32_t root)\n{\n%s", name, world_type(local), prefab_world(g, local));
    if (large) {
        gen_prefab_table(g, p, local, &table);
        sb_put(o, "}\n\n");
        return;
    }
    // The rows of each archetype together, in the order of the tree
    int *place = arena_alloc(sizeof *place * (size_t)count);
    for (int i = 1; i < count; i++) {
        const int a = p->entities.items[i].spawn->spawn_archetype;
        bool first = true;
        for (int j = 1; j < i && first; j++) first = p->entities.items[j].spawn->spawn_archetype != a;
        if (!first) continue;
        sb_printf(o, "    static const purr_spawn%d values%d[] = {\n", a, a);
        int rows = 0;
        for (int j = i; j < count; j++) {
            if (p->entities.items[j].spawn->spawn_archetype != a) continue;
            place[j] = rows++;
            sb_put(o, "        ");
            gen_prefab_row(g, o, p->entities.items[j].spawn);
            sb_put(o, ",\n");
        }
        sb_put(o, "    };\n");
    }
    sb_put(o, "    static const purr_prefab_row rows[] = {\n        {0},\n");
    for (int i = 1; i < count; i++) {
        const int a = p->entities.items[i].spawn->spawn_archetype;
        sb_printf(o, "        PURR_PREFAB_ROW(%d, %s, &values%d[%d]),\n", a, prefab_under(p, i), a, place[i]);
    }
    sb_put(o, "    };\n");
    for (int i = 1; i < count;) {
        int to = i;
        while (to < count && prefab_static_row(p->entities.items[to].spawn)) to++;
        if (to > i) {
            sb_printf(o, "    %sprefab_rows(w, scene, purr_nodes, rows, %d, %d);\n", prefix, i, to);
            i = to;
            continue;
        }
        char row[32];
        snprintf(row, sizeof row, "&rows[%d]", i);
        gen_prefab_command(g, o, p, i, local, row);
        i++;
    }
    sb_printf(o, "    %sprefab_ready(w, purr_nodes, rows, %d, root);\n}\n\n", prefix, count);
}

// The recorders of the prefabs code spawns. Handles are reserved together, followed by all rows,
// parenting and only then initialization notifications.
static void gen_prefab_recorders(gen *g)
{
    sb *o = &g->c;
    gen_prefab_roots(g);
    gen_prefab_push(g, false);
    gen_prefab_push(g, true);
    for (int s = 0; s < g->prog->prefab_sites.count; s++) {
        const prefab_recorder *const r = &g->prefab_recorders[s];
        if (r->same != s) continue;
        const expr *site = g->prog->prefab_sites.items[s];
        const prefab_instance *p = site->prefab;
        const bool local = site->local_world;
        const int count = p->entities.count;
        const bool active = g->stores_active;
        g->stores_active = local; // Its objects are this machine's own, made with the stores the code that spawns it has
        sb name = {0}, below = {0};
        prefab_recorder_name(g, &name, s);
        prefab_recorder_name(g, &below, r->rows);
        if (count > 1 && r->rows == s) gen_prefab_below(g, p, local, name.data);
        sb_printf(o, "PURR_HELPER purr_entity %s(%s *w, purr_entity scene%s", name.data, world_type(local), local ? "" : ", uint64_t cause");
        for (int j = 0; j < p->overrides.count; j++) sb_printf(o, ", %s override%d", type_cname(p->overrides.items[j]->type_decl), j);
        sb_printf(o, ")\n{\n    (void)scene;\n%s", prefab_world(g, local));
        for (int j = 0; j < p->overrides.count; j++) sb_printf(o, "    (void)override%d;\n", j);
        const bool large = count > 128;
        if (large) {
            sb_printf(o, "    const uint64_t mark = purr_scratch_mark();\n"
                         "    purr_entity *purr_nodes = purr_scratch_memory(%du * sizeof(purr_entity));\n", count);
        } else sb_printf(o, "    purr_entity purr_nodes[%d];\n", count);
        if (local) sb_printf(o, "    for (int i = 0; i < %d; i++) purr_nodes[i] = purr_entity_create(&w->entities);\n", count);
        else sb_printf(o, "    for (int i = 0; i < %d; i++) purr_nodes[i] = purr_new_entity_key(&w->entities, (purr_entity){w->purr_identity_clock, purr_causal_mix(cause, (uint64_t)i)});\n", count);
        if (p->load) sb_put(o, "    scene = purr_nodes[0];\n");
        const int number = local && local_prefab_roots(g) ? prefab_number(g->prog, p->declaration) : -1;
        if (number >= 0) sb_printf(o, "    purr_note_prefab(w, purr_nodes[0], %du);\n", number);
        gen_prefab_entity(g, o, p, 0, local);
        const int a = p->entities.items[0].spawn->spawn_archetype;
        if (count > 1) sb_printf(o, "    %s_rows(w, scene, purr_nodes, %d);\n", below.data, a);
        else sb_printf(o, "    %scmd_push(w, PURR_CMD_PREFAB_READY, %d, purr_nodes[0], PURR_COMMAND_HEAD);\n", world_prefix(local), a);
        if (large) sb_put(o, "    const purr_entity root = purr_nodes[0];\n    purr_scratch_reset(mark);\n    return root;\n}\n\n");
        else sb_put(o, "    return purr_nodes[0];\n}\n\n");
        g->stores_active = active;
    }
    // Spawn(value, ...) (check_prefab_choice): the recorder of the prefab the value names, of those it can name.
    // For any other number it makes nothing and gives the null entity: no prefab, and a value past its set, which
    // is bytes from outside the game's code or a prefab that left the set in a reload.
    for (int s = 0; s < g->prog->prefab_choices.count; s++) {
        if (g->prefab_choice_same[s] != s) continue;
        const expr *call = g->prog->prefab_choices.items[s];
        const decl *value = g->prog->prefab_value;
        const bool local = call->local_world;
        sb_printf(o, "PURR_HELPER purr_entity purr_prefab_choice%d(%s *w, purr_entity scene%s, %s which", s, world_type(local),
                  local ? "" : ", uint64_t cause", type_cname(value));
        int overrides = 0;
        for (int i = 1; i < call->args.count; i++) {
            if (choice_override(call->args.items[i])) sb_printf(o, ", %s override%d", type_cname(call->args.items[i]->type_decl), overrides++);
        }
        sb_put(o, ")\n{\n    switch (which) {\n");
        for (int k = 0; k < call->prefab_choices.count; k++) {
            const expr *site = call->prefab_choices.items[k];
            sb_printf(o, "    case %s: return ", enum_member_cname(value, &value->members.items[site->prefab_choice]));
            prefab_recorder_name(g, o, site->prefab->index);
            sb_put(o, local ? "(w, scene" : "(w, scene, cause");
            for (int j = 0; j < overrides; j++) sb_printf(o, ", override%d", j);
            sb_put(o, ");\n");
        }
        sb_printf(o, "    default: break;\n    }\n    (void)w; (void)scene;%s\n", local ? "" : " (void)cause;");
        for (int j = 0; j < overrides; j++) sb_printf(o, "    (void)override%d;\n", j);
        sb_put(o, "    return (purr_entity){0};\n}\n\n");
    }
}
