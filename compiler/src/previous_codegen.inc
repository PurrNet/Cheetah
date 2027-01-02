// ---------------------------------------------------------------------------
// `previous` bindings: a query reading components as the tick started
//
// A component some system's query binds `previous` (decl.kept_previous) is
// kept for the length of the tick's systems: before they run, on one thread,
// purr_previous_keep takes a reference to each page of its lanes in every
// archetype that stores it, with the archetype's entity column and presence
// bytes (purr_table_keep), and a copy of the heap its text and lists are in
// (purr_heaps_keep), which shares its pages. Whoever writes one of those
// pages copies it first, as beside any snapshot, so what was kept is what the
// tick started with for as long as it's kept: until the systems have joined
// (purr_previous_release), before the tick's queued changes apply.
//
// It's beside the world, never of it: a pointer the world's struct ends with,
// which copies, hashes, packs and snapshots leave out, as they do the loops'
// indexes (index_codegen.inc).
//
// While systems run no row moves (structural changes are queued), so a row of
// the world's table is the same row of the kept one: a query's loop goes
// through the world as it is and reads a `previous` binding's lanes from the
// kept table instead. What such a value holds in a heap is read from the kept
// heap: its handles are retagged as a `verified` value's are (purr_confirmed,
// PURR_IN_VERIFIED), and each of the tick's threads says the kept heaps are
// what that names (purr_text_use_verified), which a tick has no other use for.
// Nor has it for what its objects say then (PURR_STORE_CONFIRMED): they're read
// in stores kept beside the heaps (purr_stores_use_confirmed). No place has one
// of those: what code keeps of a kept component is a copy (objects_copied.inc).

// Whether archetype `a` (the match's) stores a component the tick keeps.
static bool arch_keeps(const gen *g, const int a)
{
    if (!g->prog->keeps_previous || arch_local(g, a)) return false;
    for (int c = 0; c < g->prog->components.count; c++) {
        if (g->prog->components.items[c]->kept_previous && arch_stores(g, a, c)) return true;
    }
    return false;
}

// Whether the tick keeps objects: code reads some of a kept component (collect_previous_objects)
static bool previous_objects(const gen *g) { return g->previous_types.count > 0; }

// Whether the tick keeps a heap: some kept component, or an object it leads to, holds text, lists, maps, sets or grids.
static bool previous_heap(const gen *g)
{
    if (!g->prog->keeps_previous || !g->prog->uses_heap) return false;
    for (int c = 0; c < g->prog->components.count; c++) {
        const decl *d = g->prog->components.items[c];
        if (d->kept_previous && decl_has_text(d)) return true;
    }
    for (int i = 0; i < g->previous_types.count; i++) if (decl_has_text(g->previous_types.items[i])) return true;
    return false;
}

// Code that keeps the heap `d`'s text and lists are in, once for each of them
static void gen_previous_heap(sb *o, const decl *d, uint32_t ids[64], int *count)
{
    if (!decl_has_text(d)) return;
    for (int k = 0; k < *count; k++) if (ids[k] == (uint32_t)d->heap_id) return;
    if (*count == 64) return;
    ids[(*count)++] = (uint32_t)d->heap_id;
    sb_printf(o, "    purr_heaps_keep(&p->heap, &w->heap, %uu); // %s\n", (unsigned)d->heap_id, type_cname(d));
}

// Whether binding `i` of query `q` reads the tick's start: its own word, or, for a query a function was handed,
// its source's binding of the same component.
static bool query_binding_previous(const param *q, const param *selection, const int i)
{
    const param *p = &q->query.items[i];
    if (!param_binding(p)) return false;
    if (selection == q || !selection) return p->previous;
    for (int k = 0; k < selection->query.count; k++) {
        const param *from = &selection->query.items[k];
        if (param_binding(from) && from->type.decl == p->type.decl) return from->previous;
    }
    return false;
}

static int previous_kept_count(const gen *g)
{
    int n = 0;
    for (int a = 0; a < g->prog->archetypes.count; a++) n += arch_keeps(g, a);
    return n;
}

static int previous_kept_slot(const gen *g, const int target)
{
    int n = 0;
    for (int a = 0; a < target; a++) n += arch_keeps(g, a);
    return arch_keeps(g, target) ? n : -1;
}

// The kept table of archetype `a` in world `world`, as C.
static const char *previous_table(const gen *g, const char *world, const int a)
{
    sb b = {0};
    sb_printf(&b, "&%s->purr_previous->tables[%d]", world, previous_kept_slot(g, a));
    return b.data;
}

// As many spaces as the code being written is indented by, for generators that take their padding as text.
static const char *indent_pad(const gen *g)
{
    sb b = {0};
    for (int i = 0; i < g->indent; i++) sb_put(&b, "    ");
    sb_put(&b, "");
    return b.data ? b.data : "";
}

static void gen_confirmed_copy(sb *o, const decl *d, const char *value, const char *pad);
static void gen_confirm_value(sb *o, type t, const char *place, const char *pad, int depth);

// The fields of `d`, a part of `comp` from byte `base`, that hold text, lists, maps, sets, grids or objects and were read into
// `value`. A field the loop doesn't use isn't in its row: there's no handle there to retag, and the row isn't zeroed.
static void gen_previous_fields(gen *g, const decl *comp, const decl *d, const char *value, const int base,
                                const query_lane_read *reads)
{
    const int width = comp_width(comp);
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (!type_needs_own(f->type)) continue;
        const int at = writes_field_offset(d, f);
        sb place = {0};
        sb_printf(&place, "%s.%s", value, field_cname(f));
        const type_kind k = f->type.kind;
        if (at >= 0 && !(k == TY_STRUCT && f->type.decl->is_shared) && k != TY_STRING && k != TY_LIST && k != TY_MAP && k != TY_SET && k != TY_GRID && k != TY_ARRAY) {
            gen_previous_fields(g, comp, f->type.decl, place.data, base + at, reads);
            continue;
        }
        bool read = at < 0;
        const int end = base + at + type_layout(f->type).size;
        for (int lane = (base + at) / width; !read && lane * width < end; lane++) read = query_reads_lane(reads, lane);
        if (read) gen_confirm_value(&g->c, f->type, place.data, indent_pad(g), 0);
    }
}

// After the lanes `reads` of a row's `previous` binding were read into `value`: what they hold in a heap is the
// kept heap's.
static void gen_previous_value(gen *g, const decl *comp, const char *value, const query_lane_read *reads)
{
    if (decl_needs_own(comp)) gen_previous_fields(g, comp, comp, value, 0, reads);
}

// What the struct holds, as a number: a world carried over to new code (hot reload) may come with one the code
// before made, of other tables.
static uint64_t previous_plan(const gen *g)
{
    const program *prog = g->prog;
    sb shape = {0};
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_keeps(g, a)) sb_printf(&shape, "%s %d;", arch_name(g, a), arch_column_count(g, a));
    }
    sb_printf(&shape, "heap %d entities %d objects %d", previous_heap(g), prog->keeps_previous_entities, previous_objects(g) ? prog->shared_structs.count : 0);
    uint64_t plan = 0xCBF29CE484222325ull;
    for (const char *c = shape.data; *c; c++) plan = (plan ^ (uint8_t)*c) * 0x100000001B3ull;
    return plan;
}

// Code being written reads lane `lane` of `comp` as the tick started (every lane, below 0): the tick keeps it.
// Every place that writes a read of a kept table says so, or the page it reads isn't there.
static void previous_wants(gen *g, const decl *comp, const int lane)
{
    const int count = g->prog->components.count;
    if (!g->previous_lanes) {
        g->previous_lanes = arena_alloc((size_t)count * LANE_MASK_WORDS * sizeof *g->previous_lanes);
        memset(g->previous_lanes, 0, (size_t)count * LANE_MASK_WORDS * sizeof *g->previous_lanes);
    }
    uint64_t *words = g->previous_lanes + (size_t)comp->index * LANE_MASK_WORDS;
    if (lane < 0 || lane >= LANE_MASK_WORDS * 64) {
        memset(words, 0xFF, LANE_MASK_WORDS * sizeof *words);
        return;
    }
    words[lane >> 6] |= UINT64_C(1) << (lane & 63);
}

static bool previous_wanted(const gen *g, const decl *comp, const int lane)
{
    if (!g->previous_lanes) return false;
    const uint64_t *words = g->previous_lanes + (size_t)comp->index * LANE_MASK_WORDS;
    if (lane >= LANE_MASK_WORDS * 64) return words[0] == UINT64_MAX && words[LANE_MASK_WORDS - 1] == UINT64_MAX; // Past the mask: all or none
    return (words[lane >> 6] >> (lane & 63) & 1u) != 0;
}

// Keeping, once every loop is written and the lanes they read are known.
static void gen_previous_keep(gen *g)
{
    const program *prog = g->prog;
    if (!prog->keeps_previous) return;
    sb *o = &g->c;
    const bool heap = previous_heap(g);
    const bool late = prog->keeps_previous_entities;
    const uint64_t plan = previous_plan(g);
    const int kept_count = previous_kept_count(g);
    if (kept_count > 0) {
        sb_put(o, "static const uint32_t purr_kept_cols[] = {");
        int total_cols = 0;
        VEC(int) starts = {0};
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (!arch_keeps(g, a)) continue;
            vec_push(starts, total_cols);
            sb_printf(o, "%s0u", total_cols++ ? ", " : "");
            for (int c = 0; c < prog->components.count; c++) {
                if (!arch_stores(g, a, c)) continue;
                const decl *d = prog->components.items[c];
                if (comp_sparse(g, c)) {
                    sb_printf(o, ", %du", arch_presence(g, a, c));
                    total_cols++;
                }
                if (!d->kept_previous) continue;
                // The lanes some code reads of the tick's start, and no others: a lane nobody reads is nobody's to keep
                for (int k = 0; k < comp_lanes(d); k++) {
                    if (previous_wanted(g, d, k)) {
                        sb_printf(o, ", %du", arch_column(g, a, c) + k);
                        total_cols++;
                    }
                }
            }
        }
        vec_push(starts, total_cols);
        sb_printf(o, "};\nstatic const uint32_t purr_kept_starts[%d] = {", kept_count + 1);
        for (int i = 0; i < starts.count; i++) sb_printf(o, "%s%du", i ? ", " : "", starts.items[i]);
        sb_put(o, "};\n\n");
    }
    sb_put(o, "// Serial, before the tick's systems: what they read as the tick started\n"
              "static void purr_previous_keep(purr_world *w)\n{\n"
              "    struct purr_previous *p = w->purr_previous;\n");
    // Another build's holds no page between ticks, only its tables' room, which goes with it unknown
    sb_printf(o, "    if (p && p->plan != %lluull) {\n        free(p);\n        p = NULL;\n    }\n"
                 "    if (!p) {\n        w->purr_previous = p = purr_alloc_zeroed(1u, sizeof *p);\n        p->plan = %lluull;\n    }\n",
              (unsigned long long)plan, (unsigned long long)plan);
    if (kept_count > 0) {
        sb_printf(o, "    for (uint32_t purr_ki = 0u; purr_ki < %du; purr_ki++) {\n"
                     "        const uint16_t purr_a = purr_kept_arches[purr_ki];\n"
                     "        purr_table_keep(&p->tables[purr_ki], purr_arch_table(w, purr_a), purr_arches[purr_a].columns,\n"
                     "                        purr_kept_cols + purr_kept_starts[purr_ki], purr_kept_starts[purr_ki + 1u] - purr_kept_starts[purr_ki]);\n"
                     "    }\n", kept_count);
    }
    if (heap) {
        // Each kept owner's heap, once: those C can write, and every owner of a game of one heap, are in the match's
        uint32_t ids[64];
        int count = 0;
        for (int c = 0; c < prog->components.count; c++) if (prog->components.items[c]->kept_previous) gen_previous_heap(o, prog->components.items[c], ids, &count);
        for (int i = 0; i < g->previous_types.count; i++) gen_previous_heap(o, g->previous_types.items[i], ids, &count);
        sb_put(o, "    purr_text_use_verified(&p->heap);\n");
    }
    if (previous_objects(g)) {
        for (int i = 0; i < g->previous_types.count; i++) {
            const int s = g->previous_types.items[i]->shared_index;
            sb_printf(o, "    purr_objects_copy(&p->stores[%d], &w->purr_stores[%d], purr_objects_descs[%d]);\n", s, s, s);
        }
        sb_put(o, "    purr_stores_use_confirmed(p->stores);\n");
    }
    if (late) sb_put(o, "    purr_entities_copy(&p->entities, &w->entities);\n");
    sb_put(o, "    p->kept = true;\n}\n\n");

}

// The struct, and keeping and letting go, once the archetypes' columns and component tables are written.
static void gen_previous_helpers(gen *g)
{
    const program *prog = g->prog;
    if (!prog->keeps_previous) return;
    sb *o = &g->c;
    const bool heap = previous_heap(g);
    const bool late = prog->keeps_previous_entities;
    const uint64_t plan = previous_plan(g);
    const int kept_count = previous_kept_count(g);
    sb_put(o, "// Components as the tick started, for queries' `previous` bindings: pages kept while the tick's systems run\n"
              "struct purr_previous {\n    uint64_t plan; // Which tables these are\n");
    if (kept_count > 0) sb_printf(o, "    purr_table tables[%d];\n", kept_count);
    if (heap) sb_put(o, "    purr_heaps heap; // ...and the heaps their text and lists are in, as they were\n");
    if (previous_objects(g)) sb_printf(o, "    purr_store stores[%d]; // ...and the objects they lead to\n", prog->shared_structs.count);
    if (late) sb_put(o, "    purr_entities entities; // ...and where each entity was: a handler finds one by it once rows have moved\n");
    sb_put(o, "    bool kept;\n};\n\n");
    if (kept_count > 0) {
        // Where in purr_previous.kept each archetype's table is, for shared loops and component lookups
        sb_put(o, "static const uint16_t purr_kept_index[PURR_ARCHETYPE_COUNT] __attribute__((unused)) = {");
        for (int a = 0, slot = 0; a < prog->archetypes.count; a++) {
            if (arch_keeps(g, a)) sb_printf(o, "%s%du", a ? ", " : "", slot++);
            else sb_printf(o, "%sUINT16_MAX", a ? ", " : "");
        }
        sb_printf(o, "};\nstatic const uint16_t purr_kept_arches[%d] __attribute__((unused)) = {", kept_count);
        for (int a = 0, n = 0; a < prog->archetypes.count; a++) {
            if (arch_keeps(g, a)) sb_printf(o, "%s%du", n++ ? ", " : "", a);
        }
        sb_put(o, "};\n\n");
    }

    // (Defined once every loop is written, when the lanes they read are known: gen_previous_keep)
    sb_put(o, "static void purr_previous_keep(purr_world *w);\n\n");

    sb_put(o, "// Serial, once the systems have joined: the pages are the world's alone again\n"
              "PURR_HELPER void purr_previous_release(purr_world *w, const bool all)\n{\n"
              "    struct purr_previous *p = w->purr_previous;\n");
    sb_printf(o, "    if (!p) return;\n    if (p->plan != %lluull) { // Another build's (a reload): nothing of it is known\n"
                 "        if (all) {\n            free(p);\n            w->purr_previous = NULL;\n        }\n        return;\n    }\n",
              (unsigned long long)plan);
    if (kept_count > 0) {
        sb_printf(o, "    for (uint32_t purr_ki = 0u; purr_ki < %du; purr_ki++)\n"
                     "        purr_table_unkeep(&p->tables[purr_ki], purr_arches[purr_kept_arches[purr_ki]].columns, all);\n",
                  kept_count);
    }
    if (heap) sb_put(o, "    if (p->kept || all) purr_heaps_free(&p->heap);\n");
    if (previous_objects(g)) {
        sb_put(o, "    if (p->kept || all) {\n");
        for (int i = 0; i < g->previous_types.count; i++) {
            const int s = g->previous_types.items[i]->shared_index;
            sb_printf(o, "        purr_objects_free(&p->stores[%d], purr_objects_descs[%d]);\n", s, s);
        }
        sb_put(o, "    }\n");
    }
    if (late) sb_put(o, "    if (p->kept || all) purr_entities_free(&p->entities);\n");
    sb_put(o, "    p->kept = false;\n"
              "    if (all) {\n        free(p);\n        w->purr_previous = NULL;\n    }\n}\n\n");

    // One entity's component as the tick started, by its handle: for World.GetPrevious, HasPrevious and
    // TryGetPrevious, and for a handler's query, whose rows have moved since. The entity is found where it was:
    // by the entities as the tick started where the game keeps them (a handler or a function asks), else by the
    // world's own, which while systems run are the same places.
    for (int c = 0; c < prog->components.count; c++) {
        const decl *d = prog->components.items[c];
        if (!d->kept_previous || d->is_local) continue;
        const char *name = type_cname(d);
        const bool has_any = kept_count > 0 && comp_stored_count(g, c) > 0;
        sb_printf(o, "// An entity's %s as the tick started, into *out (NULL: only whether it had one): false when it had none, or\n"
                     "// nothing is kept (outside a tick, or once its changes are in)\n"
                     "PURR_HELPER bool purr_previous_%s(const purr_world *w, const purr_entity e, %s *out)\n{\n", name, name, name);
        if (!has_any) {
            sb_put(o, "    (void)w;\n    (void)e;\n    (void)out;\n    return false;\n}\n\n");
        } else {
            sb_printf(o, "    const struct purr_previous *p = w->purr_previous;\n"
                         "    if (!p || !p->kept) return false;\n"
                         "    const purr_location at = purr_entity_location(&%s->entities, e);\n"
                         "    if (at.archetype >= PURR_ARCHETYPE_COUNT) return false;\n"
                         "    const uint16_t slot = purr_kept_index[at.archetype];\n"
                         "    if (slot == UINT16_MAX) return false;\n"
                         "    const uint16_t col = purr_comp_col_%s[at.archetype];\n"
                         "    if (col == UINT16_MAX) return false;\n"
                         "    const purr_table *t = &p->tables[slot];\n"
                         "    if (at.row >= t->count) return false;\n",
                      late ? "p" : "w", name);
            if (comp_sparse(g, c) || comp_lanes(d) > 0) {
                sb_put(o, "    const purr_columns *cols = purr_arches[at.archetype].columns;\n");
            }
            if (comp_sparse(g, c)) {
                sb_put(o, "    if (!*(const uint8_t *)purr_table_get(t, cols, at.row, col - 1u)) return false;\n");
            }
            bool put = decl_needs_own(d);
            if (comp_lanes(d) > 0) {
                put = true;
                sb_printf(o, "    if (out) purr_table_gather(t, cols, at.row, col, %du, %du, out);\n", comp_lanes(d), comp_width(d));
            }
            if (decl_needs_own(d)) {
                sb_put(o, "    if (out) {\n");
                gen_confirmed_copy(o, d, "(*out)", "        ");
                sb_put(o, "    }\n");
            }
            if (!put) sb_put(o, "    (void)out;\n");
            sb_put(o, "    return true;\n}\n\n");
        }
        sb_printf(o, "PURR_HELPER %s purr_previous_get_%s(const purr_world *w, const purr_entity e)\n{\n    %s v;\n"
                     "    memset(&v, 0, sizeof v);\n    (void)purr_previous_%s(w, e, &v);\n    return v;\n}\n\n", name, name, name, name);
    }
}
