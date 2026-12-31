// Prediction near this player alone (`settings { predictionRange = 40; }`):
// purr_game.predict_far, which a client calls on the world a predicted tick
// starts from. Included by codegen.c.

// Where archetype `a`'s rows have their position, the first of what
// purr_shard_where looks for that they have: a [Position] field's component
// index (its field in *field), the Transform's index, FAR_NOWHERE for rows
// with none, or FAR_LOOKUP where it depends on the row (a sparse component
// that may or may not be there), which goes through purr_shard_where.
#define FAR_NOWHERE (-1)
#define FAR_LOOKUP (-2)

static int far_source(const gen *g, const int a, int *field)
{
    const program *prog = g->prog;
    const comp_mask mask = prog->archetypes.items[a];
    for (int i = 0; shard_position(prog, i); i++) {
        const struct field_mark *m = shard_position(prog, i);
        if (!shard_uses(prog, m->component)) continue;
        const int c = m->component->index;
        if (has_component(mask, c) && !comp_sparse(g, c)) {
            *field = m->field;
            return c;
        }
        if (arch_stores(g, a, c)) return FAR_LOOKUP;
    }
    if (shard_uses(prog, prog->transform)) {
        const int c = prog->transform->index;
        if (has_component(mask, c) && !comp_sparse(g, c)) return c;
        if (arch_stores(g, a, c)) return FAR_LOOKUP;
    }
    return FAR_NOWHERE;
}

// Whether archetype `a`'s position sits in direct 4-byte float lanes (no hierarchy).
static bool far_pos_lanes_f32(const gen *g, const int a, int *col_x, int *dims_out)
{
    const program *prog = g->prog;
    if (prog->hierarchy[0]) return false;
    int fi = 0;
    const int source = far_source(g, a, &fi);
    if (source < 0) return false;
    const decl *d = prog->components.items[source];
    if (comp_width(d) != 4) return false;
    const field *f = NULL;
    if (d == prog->transform) {
        for (int i = 0; i < d->fields.count; i++) {
            if (str_eq_c(d->fields.items[i].name, "localPosition")) { f = &d->fields.items[i]; break; }
        }
    } else if (fi >= 0 && fi < d->fields.count) {
        f = &d->fields.items[fi];
    }
    if (!f) return false;
    int fdims = 0;
    if (f->type.kind == TY_FLOAT3) fdims = 3;
    else if (f->type.kind == TY_FLOAT2) fdims = 2;
    else return false;
    const int sdims = (int)shard_dims(prog);
    const int dims = fdims < sdims ? fdims : sdims;
    const int off = writes_field_offset(d, f);
    if (off < 0 || (off % 4) != 0 || (off / 4) + dims > comp_lanes(d)) return false;
    *col_x = arch_column(g, a, source) + (off / 4);
    *dims_out = dims;
    return true;
}

static bool far_direct_owner(const gen *g, const int a, int *owner_col, int *sparse_col)
{
    const decl *owner = g->prog->owner;
    if (!owner || owner->index < 0 || !arch_stores(g, a, owner->index)) return false;
    if (owner->fields.count != 1 || owner->fields.items[0].type.kind != TY_PLAYER) return false;
    if (comp_lanes(owner) != 1 || comp_width(owner) != 4) return false;
    *owner_col = arch_column(g, a, owner->index);
    *sparse_col = comp_sparse(g, owner->index) ? arch_presence(g, a, owner->index) : -1;
    return true;
}

// The start of a loop over archetype `a`'s rows chunk by chunk, with `ent`,
// `i` and, where its rows have a position of their own, `p` and `placed`:
// read from its lanes, a child in a hierarchy by its root's (purr_far_where).
// Without `places`, of its rows alone. The caller closes both loops.
static void gen_far_rows(gen *g, const int a, const char *pad, const bool places)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    int field = 0;
    const int source = places ? far_source(g, a, &field) : FAR_NOWHERE;
    sb_printf(o, "%s{\n%s    purr_table *const t = (purr_table *)(uintptr_t)&w->%s;\n%s    const purr_columns *const cols = %s;\n", pad, pad,
              arch_name(g, a), pad, arch_columns(g, a));
    sb_printf(o, "%s    for (uint32_t c = 0; c < t->chunks; c++) {\n%s        const uint32_t n = purr_table_rows(t, %d, c);\n"
                 "%s        const purr_entity *const ent = purr_table_column(t, cols, c, 0);\n", pad, pad, arch_shift(g, a), pad);
    if (source >= 0) {
        const decl *d = prog->components.items[source];
        sb_printf(o, "%s        const uint8_t *const at[%d] = {", pad, comp_lanes(d));
        for (int k = 0; k < comp_lanes(d); k++) {
            sb_printf(o, "%spurr_table_column(t, cols, c, %d)", k ? ", " : "", arch_column(g, a, source) + k);
        }
        sb_put(o, "};\n");
    }
    sb_printf(o, "%s        for (uint32_t i = 0; i < n; i++) {\n%s            if (purr_row_gone(&ent[i])) continue; // A hole (purr_table_remove)\n", pad, pad);
    if (!places) return;
    sb_printf(o, "%s            double p[3] = {0.0, 0.0, 0.0};\n%s            bool placed = false;\n", pad, pad);
    if (source == FAR_NOWHERE) {
        sb_printf(o, "%s            (void)p;\n", pad);
        if (prog->hierarchy[0]) sb_printf(o, "%s            placed = purr_far_where(w, ent[i], p);\n", pad);
        return;
    }
    if (source == FAR_LOOKUP) {
        sb_printf(o, "%s            placed = purr_far_where(w, ent[i], p);\n", pad);
        return;
    }
    const char *in = pad;
    if (prog->hierarchy[0]) {
        sb_printf(o, "%s            if (!purr_entity_is_null(purr_far_parent(w, ent[i]))) placed = purr_far_where(w, ent[i], p);\n"
                     "%s            else {\n", pad, pad);
    }
    const decl *d = prog->components.items[source];
    sb_printf(o, "%s            %s v;\n%s            purr_gather_%s(&v, at, i);\n", in, type_cname(d), in, type_cname(d));
    const bool transform = d == prog->transform;
    const char *name = transform ? "localPosition" : field_cname(&d->fields.items[field]);
    const uint32_t dims = transform ? shard_dims(prog) : (d->fields.items[field].type.kind == TY_FLOAT2
                                                          || d->fields.items[field].type.kind == TY_DOUBLE2 ? 2u : 3u);
    for (uint32_t k = 0; k < dims && k < shard_dims(prog); k++) sb_printf(o, "%s            p[%u] = (double)v.%s.%s;\n", in, k, name, xyzw[k]);
    sb_printf(o, "%s            placed = true;\n", in);
    if (prog->hierarchy[0]) sb_printf(o, "%s            }\n", pad);
}

// Sum of non-padding field bytes for types that can be compared raw lane-by-lane, or -1.
static int near_plain_bytes(const type t)
{
    switch (t.kind) {
    case TY_BOOL: case TY_BYTE: case TY_INT: case TY_FLOAT: case TY_DOUBLE: case TY_CHAR:
    case TY_ENUM: case TY_PLAYER: case TY_ENTITY: case TY_LOCAL_ENTITY:
    case TY_FLOAT2: case TY_FLOAT3: case TY_FLOAT4:
    case TY_DOUBLE2: case TY_DOUBLE3: case TY_DOUBLE4:
    case TY_INT2: case TY_INT3: case TY_QUATERNION: case TY_FLOAT4X4:
        return type_layout(t).size;
    case TY_STRUCT: case TY_COMPONENT: {
        if (!t.decl) return -1;
        int sum = 0;
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            if (f->native) return -1;
            const int b = near_plain_bytes(f->type);
            if (b < 0) return -1;
            sum += b;
        }
        return sum == type_layout(t).size ? sum : -1;
    }
    default:
        return -1;
    }
}

static bool comp_near_plain(const decl *d)
{
    const int lanes = comp_lanes(d), width = comp_width(d);
    if (lanes <= 0 || (width != 4 && width != 2 && width != 1)) return false;
    const type t = {.kind = TY_COMPONENT, .decl = (decl *)(uintptr_t)d};
    const int bytes = near_plain_bytes(t);
    return bytes > 0 && bytes == lanes * width;
}

// Whether one component's value in two worlds is the same but for its
// [Native] fields, which a package's C keeps (a physics world's handles and
// stamps): those differ between a world whose step held far bodies and one
// that stepped them all, whatever the match says.
static void gen_near_same_value(gen *g, const decl *d, const char *a, const char *b, const char *pad)
{
    sb *o = &g->c;
    for (int k = 0; k < d->fields.count; k++) {
        const field *f = &d->fields.items[k];
        if (f->native) continue;
        sb_printf(o, "%sif (memcmp(&%s.%s, &%s.%s, sizeof %s.%s) != 0) return false;\n", pad, a, field_cname(f), b,
                  field_cname(f), a, field_cname(f));
    }
}

// purr_game_near_same(predicted, confirmed): whether the confirmed world is the
// predicted one of the same tick but for its far rows.
// Pages both share from the world before are the same without a look; the rest
// is compared on near rows only, reusing purr_rows_cache when available.
static void gen_near_same(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const int far = prog->predict_far->index;
    sb_put(o,
        "PURR_HELPER uint32_t purr_near_collect(const purr_entity *const ent, const uint8_t *const tags, const uint32_t n,\n"
        "    const bool whole, uint16_t *const out)\n{\n"
        "    uint32_t count = 0u, i = 0u;\n"
        "    if (whole) {\n"
        "#if defined(__SSE2__) || defined(__wasm_simd128__)\n"
        "        typedef unsigned char purr_nb16 __attribute__((vector_size(16)));\n"
        "        typedef signed char purr_ns16 __attribute__((vector_size(16)));\n"
        "        for (; i + 16u <= n; i += 16u) {\n"
        "            purr_nb16 v;\n            memcpy(&v, tags + i, 16u);\n"
        "            const purr_ns16 m = (purr_ns16)(v == (purr_nb16){0});\n"
        "#if defined(__SSE2__)\n"
        "            uint32_t bits = (uint32_t)__builtin_ia32_pmovmskb128(m);\n"
        "#else\n"
        "            uint32_t bits = (uint32_t)__builtin_wasm_bitmask_i8x16(m);\n"
        "#endif\n"
        "            while (bits) { out[count++] = (uint16_t)(i + (uint32_t)__builtin_ctz(bits)); bits &= bits - 1u; }\n"
        "        }\n"
        "#endif\n"
        "        for (; i < n; i++) if (!tags[i]) out[count++] = (uint16_t)i;\n"
        "        return count;\n    }\n"
        "    for (; i < n; i++) if (!purr_row_gone(&ent[i]) && !tags[i]) out[count++] = (uint16_t)i;\n"
        "    return count;\n}\n\n");
    sb_put(o,
        "PURR_HELPER bool purr_near_same_lane(const uint8_t *const x, const uint8_t *const y, const uint32_t width,\n"
        "    const purr_entity *const ent, const uint16_t *const idx, const uint32_t count, const bool whole)\n{\n"
        "    if (idx) {\n"
        "        if (!whole) {\n"
        "            for (uint32_t k = 0u; k < count; k++) {\n"
        "                const uint32_t i = idx[k];\n"
        "                if (purr_row_gone(&ent[i])) continue;\n"
        "                if (memcmp(x + (size_t)i * width, y + (size_t)i * width, width) != 0) return false;\n"
        "            }\n            return true;\n        }\n"
        "        if (width == 4u) {\n"
        "            for (uint32_t k = 0u; k < count; k++) {\n"
        "                const size_t at = (size_t)idx[k] * 4u;\n"
        "                uint32_t a, b; memcpy(&a, x + at, 4u); memcpy(&b, y + at, 4u);\n"
        "                if (a != b) return false;\n            }\n            return true;\n        }\n"
        "        if (width == 2u) {\n"
        "            for (uint32_t k = 0u; k < count; k++) {\n"
        "                const size_t at = (size_t)idx[k] * 2u;\n"
        "                uint16_t a, b; memcpy(&a, x + at, 2u); memcpy(&b, y + at, 2u);\n"
        "                if (a != b) return false;\n            }\n            return true;\n        }\n"
        "        if (width == 1u) {\n"
        "            for (uint32_t k = 0u; k < count; k++) if (x[idx[k]] != y[idx[k]]) return false;\n"
        "            return true;\n        }\n"
        "        for (uint32_t k = 0u; k < count; k++) {\n"
        "            const size_t at = (size_t)idx[k] * width;\n"
        "            if (memcmp(x + at, y + at, width) != 0) return false;\n        }\n"
        "        return true;\n    }\n"
        "    if (whole) return memcmp(x, y, (size_t)count * width) == 0;\n"
        "    for (uint32_t i = 0u; i < count; i++) {\n"
        "        if (purr_row_gone(&ent[i])) continue;\n"
        "        if (memcmp(x + (size_t)i * width, y + (size_t)i * width, width) != 0) return false;\n    }\n"
        "    return true;\n}\n\n"
        "PURR_HELPER bool purr_near_same_range(const purr_table *const s, const purr_table *const t, const purr_columns *const cols,\n"
        "    const uint32_t chunk, const uint32_t first, const uint32_t cols_n, const purr_entity *const ent,\n"
        "    const uint16_t *const idx, const uint32_t count, const bool whole)\n{\n"
        "    const size_t base = (size_t)chunk * cols->count;\n"
        "    for (uint32_t col = first; col < first + cols_n; col++) {\n"
        "        const purr_page *const px = s->pages[base + col], *const py = t->pages[base + col];\n"
        "        if (px == py) continue;\n"
        "        if (!purr_near_same_lane(purr_page_data(px), purr_page_data(py), cols->sizes[col], ent, idx, count, whole)) return false;\n"
        "    }\n    return true;\n}\n\n");

    // Emit per-component row comparator only for components that cannot be compared raw lane-by-lane
    // (sparse components, or those with [Native] fields or struct padding).
    for (int k = 0; k < prog->components.count; k++) {
        const decl *d = prog->components.items[k];
        if (k == far || d->is_local || comp_lanes(d) == 0) continue;
        if (!comp_sparse(g, k) && comp_near_plain(d)) continue;
        bool stored = false;
        for (int a = 0; a < prog->archetypes.count && !stored; a++) stored = !arch_local(g, a) && arch_stores(g, a, k);
        if (!stored) continue;
        sb_printf(o, "static __attribute__((noinline)) bool purr_near_same_rows_%s(const uint8_t *const *const x, const uint8_t *const *const y, const purr_entity *const ent,\n"
                     "                                    const uint8_t *const here, const uint8_t *const there, const uint16_t *const idx, const uint32_t count, const bool whole)\n{\n"
                     "    for (uint32_t k = 0u; k < count; k++) {\n"
                     "        const uint32_t i = idx ? (uint32_t)idx[k] : k;\n"
                     "        if (!whole && purr_row_gone(&ent[i])) continue;\n"
                     "        if (here) {\n            if (here[i] != there[i]) return false;\n            if (!here[i]) continue;\n        }\n"
                     "        %s u, v;\n        purr_gather_%s(&u, x, i);\n        purr_gather_%s(&v, y, i);\n",
                  type_cname(d), type_cname(d), type_cname(d), type_cname(d));
        gen_near_same_value(g, d, "u", "v", "        ");
        sb_put(o, "    }\n    return true;\n}\n\n");
    }
    sb_put(o, "static bool purr_game_near_same(const void *predicted_world, const void *confirmed_world, const purr_player_set *near)\n{\n    (void)near;\n"
              "    const purr_world *p = predicted_world, *q = confirmed_world;\n");
    if (prog->input) { // What a player with nothing near presses changes nothing near
        sb_put(o, "    for (uint32_t i = 0; i <= PURR_SERVER_INPUT; i++) {\n"
                  "        if (near && i < PURR_GAME_PLAYERS && !purr_players_has(near, i)) continue;\n"
                  "        if (memcmp(&p->inputs[i], &q->inputs[i], sizeof p->inputs[i]) != 0) return false;\n"
                  "        if (memcmp(&p->previous_inputs[i], &q->previous_inputs[i], sizeof p->previous_inputs[i]) != 0) return false;\n    }\n");
    }
    sb_put(o, "    if (memcmp(p->purr_lifecycle_occurrences, q->purr_lifecycle_occurrences, sizeof p->purr_lifecycle_occurrences) != 0) return false;\n"
              "    if (memcmp(&p->purr_main_occurrence, &q->purr_main_occurrence, sizeof p->purr_main_occurrence) != 0) return false;\n");
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (d->is_local) continue;
        if (prog->owned_prediction) gen_owned_singleton_guard(g, d);
        char a[256], b[256];
        snprintf(a, sizeof a, "p->%s", type_cname(d));
        snprintf(b, sizeof b, "q->%s", type_cname(d));
        gen_near_same_value(g, d, a, b, "    ");
        if (prog->owned_prediction) sb_put(o, "    }\n");
    }
    sb_put(o, "    if (purr_entities_hash(PURR_HASH_START, &p->entities) != purr_entities_hash(PURR_HASH_START, &q->entities)) return false;\n"
              "    if (purr_queue_hash(PURR_HASH_START, &p->commands) != purr_queue_hash(PURR_HASH_START, &q->commands)) return false;\n");
    for (int i = 0; i < g->tasks.count; i++) {
        if (!task_table_in(g->tasks.items[i].fn, false)) continue;
        const char *id = task_id(g->tasks.items[i].fn);
        sb_printf(o, "    if (purr_table_hash(PURR_HASH_START, &p->purr_tasks_%s, &purr_columns_tasks_%s)\n"
                     "        != purr_table_hash(PURR_HASH_START, &q->purr_tasks_%s, &purr_columns_tasks_%s)) return false;\n", id, id, id, id);
    }
    if (world_has_tasks(g, false)) sb_put(o, "    if (memcmp(&p->purr_task_order, &q->purr_task_order, sizeof p->purr_task_order) != 0) return false;\n");
    if (prog->uses_heap) sb_put(o, "    if (purr_heaps_hash(PURR_HASH_START, &p->heap) != purr_heaps_hash(PURR_HASH_START, &q->heap)) return false;\n");
    sb_put(o, "    uint16_t purr_near_buf[2048];\n    (void)purr_near_buf;\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        const char *cols = arch_columns(g, a);
        const bool tagged = arch_stores(g, a, far);
        const int far_col = tagged ? arch_presence(g, a, far) : -1;
        const int plan_id = tagged ? rows_cache_far_plan(g, a) : -1;
        sb_printf(o, "    {\n        const purr_table *const s = &p->%s, *const t = &q->%s;\n"
                     "        if (s->chunks != t->chunks) return false;\n"
                     "        for (uint32_t c = 0u; c < s->chunks; c++) {\n"
                     "            const uint32_t n = purr_table_rows(s, %d, c);\n"
                     "            if (n != purr_table_rows(t, %d, c)) return false;\n"
                     "            const purr_entity *const ent = purr_table_column(s, %s, c, 0u);\n"
                     "            const purr_entity *const ent2 = purr_table_column(t, %s, c, 0u);\n"
                     "            if (ent != ent2 && memcmp(ent, ent2, (size_t)n * sizeof *ent) != 0) return false;\n"
                     "            const bool whole = purr_table_whole(s, c);\n",
                  arch_name(g, a), arch_name(g, a), arch_shift(g, a), arch_shift(g, a), cols, cols);
        if (tagged) {
            sb_put(o, "            const uint16_t *near_idx = NULL;\n            uint32_t near_n = 0u;\n");
            if (plan_id >= 0) {
                sb_printf(o, "            const purr_rows_chunk *const rc = purr_rows_cache_find(p->purr_rows_cache, %du, %du, s, %s, c, (const purr_rows_filter[]){{%du, 0u}}, 1u);\n"
                             "            if (rc) {\n"
                             "                if (!rc->pass) continue;\n"
                             "                if (rc->pass <= PURR_ROWS_CACHE_CAP) { near_idx = rc->selected; near_n = rc->pass; }\n"
                             "            }\n", plan_id, a, cols, far_col);
            }
            // Check whether any non-far column differs before scanning tags when not already cached
            sb_printf(o, "            if (!near_idx) {\n"
                         "                bool any_diff = false;\n"
                         "                const size_t base = (size_t)c * (%s)->count;\n"
                         "                for (uint32_t col = 1u; col < (%s)->count; col++) {\n"
                         "                    if (col != %du && s->pages[base + col] != t->pages[base + col]) { any_diff = true; break; }\n"
                         "                }\n"
                         "                if (!any_diff) continue;\n"
                         "                const uint8_t *const tags = purr_table_column(s, %s, c, %du);\n"
                         "                if (n <= 2048u) {\n"
                         "                    near_n = purr_near_collect(ent, tags, n, whole, purr_near_buf);\n"
                         "                    if (!near_n) continue;\n"
                         "                    near_idx = purr_near_buf;\n"
                         "                }\n"
                         "            }\n", cols, cols, far_col, cols, far_col);
        } else {
            sb_put(o, "            const uint16_t *const near_idx = NULL;\n            const uint32_t near_n = n;\n");
        }
        if (arch_scene_column(g, a)) {
            sb_printf(o, "            if (!purr_near_same_range(s, t, %s, c, 1u, 1u, ent, near_idx, near_idx ? near_n : n, whole)) return false;\n", cols);
        }
        // Coalesce contiguous plain non-sparse component column runs into minimal purr_near_same_range calls.
        int run_first = -1, run_count = 0;
        for (int k = 0; k <= prog->components.count; k++) {
            bool is_plain = false;
            int col_start = -1, col_len = 0;
            if (k < prog->components.count && k != far && arch_stores(g, a, k)) {
                const decl *d = prog->components.items[k];
                if (!d->is_local && !comp_sparse(g, k) && comp_near_plain(d)) {
                    is_plain = true;
                    col_start = arch_column(g, a, k);
                    col_len = comp_lanes(d);
                }
            }
            if (is_plain && run_first >= 0 && col_start == run_first + run_count) {
                run_count += col_len;
                continue;
            }
            if (run_first >= 0) {
                if (tagged) {
                    sb_printf(o, "            if (near_idx) { if (!purr_near_same_range(s, t, %s, c, %du, %du, ent, near_idx, near_n, whole)) return false; }\n"
                                 "            else {\n"
                                 "                const uint8_t *const tags = purr_table_column(s, %s, c, %du);\n"
                                 "                for (uint32_t col = %du; col < %du; col++) {\n"
                                 "                    if (s->pages[(size_t)c * (%s)->count + col] == t->pages[(size_t)c * (%s)->count + col]) continue;\n"
                                 "                    const uint8_t *const x = purr_table_column(s, %s, c, col), *const y = purr_table_column(t, %s, c, col);\n"
                                 "                    const uint32_t w = (%s)->sizes[col];\n"
                                 "                    for (uint32_t i = 0u; i < n; i++) if (!purr_row_gone(&ent[i]) && !tags[i] && memcmp(x + (size_t)i * w, y + (size_t)i * w, w) != 0) return false;\n"
                                 "                }\n            }\n",
                              cols, run_first, run_count, cols, far_col, run_first, run_first + run_count, cols, cols, cols, cols, cols);
                } else {
                    sb_printf(o, "            if (!purr_near_same_range(s, t, %s, c, %du, %du, ent, NULL, n, whole)) return false;\n", cols, run_first, run_count);
                }
                run_first = -1;
                run_count = 0;
            }
            if (is_plain) {
                run_first = col_start;
                run_count = col_len;
            }
        }
        // Handle sparse components and components with [Native] fields or padding.
        for (int k = 0; k < prog->components.count; k++) {
            if (k == far || !arch_stores(g, a, k)) continue;
            const decl *d = prog->components.items[k];
            if (d->is_local) continue;
            const bool sparse = comp_sparse(g, k);
            if (!sparse && comp_near_plain(d)) continue;
            const int lanes = comp_lanes(d);
            sb_put(o, "            {\n");
            if (sparse) {
                sb_printf(o, "                const uint8_t *const here = purr_table_column(s, %s, c, %d);\n"
                             "                const uint8_t *const there = purr_table_column(t, %s, c, %d);\n",
                          cols, arch_presence(g, a, k), cols, arch_presence(g, a, k));
            }
            if (lanes_looped(lanes)) {
                sb_printf(o, "                const uint8_t *x[%d], *y[%d];\n", lanes, lanes);
                gen_columns_loop(o, "                ", "x", 0, "purr_table_column", "s", cols, "c", arch_column(g, a, k), lanes);
                gen_columns_loop(o, "                ", "y", 0, "purr_table_column", "t", cols, "c", arch_column(g, a, k), lanes);
                sb_put(o, "                bool shared = true;\n");
                sb_printf(o, "                for (int l = 0; l < %d; l++) shared &= x[l] == y[l];\n", lanes);
            } else if (lanes > 0) {
                sb_printf(o, "                const uint8_t *const x[%d] = {", lanes);
                for (int l = 0; l < lanes; l++) sb_printf(o, "%spurr_table_column(s, %s, c, %d)", l ? ", " : "", cols, arch_column(g, a, k) + l);
                sb_printf(o, "};\n                const uint8_t *const y[%d] = {", lanes);
                for (int l = 0; l < lanes; l++) sb_printf(o, "%spurr_table_column(t, %s, c, %d)", l ? ", " : "", cols, arch_column(g, a, k) + l);
                sb_put(o, "};\n                bool shared = true;\n");
                sb_printf(o, "                for (int l = 0; l < %d; l++) shared &= x[l] == y[l];\n", lanes);
            } else {
                sb_put(o, "                const bool shared = true;\n");
            }
            sb_printf(o, "                if (%sshared) goto next_%d_%d;\n", sparse ? "here == there && " : "", a, k);
            if (lanes > 0) {
                if (tagged) {
                    sb_printf(o, "                if (near_idx) {\n"
                                 "                    if (!purr_near_same_rows_%s(x, y, ent, %s, %s, near_idx, near_n, whole)) return false;\n"
                                 "                } else {\n"
                                 "                    const uint8_t *const tags = purr_table_column(s, %s, c, %du);\n"
                                 "                    for (uint32_t i = 0u; i < n; i++) {\n"
                                 "                        if (purr_row_gone(&ent[i]) || tags[i]) continue;\n"
                                 "                        const uint16_t one = (uint16_t)i;\n"
                                 "                        if (!purr_near_same_rows_%s(x, y, ent, %s, %s, &one, 1u, true)) return false;\n"
                                 "                    }\n                }\n            }\n            next_%d_%d:;\n",
                              type_cname(d), sparse ? "here" : "NULL", sparse ? "there" : "NULL", cols, far_col,
                              type_cname(d), sparse ? "here" : "NULL", sparse ? "there" : "NULL", a, k);
                } else {
                    sb_printf(o, "                if (!purr_near_same_rows_%s(x, y, ent, %s, %s, NULL, n, whole)) return false;\n            }\n            next_%d_%d:;\n",
                              type_cname(d), sparse ? "here" : "NULL", sparse ? "there" : "NULL", a, k);
                }
                continue;
            }
            if (!sparse) sb_printf(o, "                (void)n;\n");
            if (sparse) {
                if (tagged) {
                    sb_printf(o, "                if (near_idx) {\n"
                                 "                    for (uint32_t m = 0u; m < near_n; m++) { const uint32_t i = near_idx[m]; if ((whole || !purr_row_gone(&ent[i])) && here[i] != there[i]) return false; }\n"
                                 "                } else {\n"
                                 "                    const uint8_t *const tags = purr_table_column(s, %s, c, %du);\n"
                                 "                    for (uint32_t i = 0u; i < n; i++) if (!purr_row_gone(&ent[i]) && !tags[i] && here[i] != there[i]) return false;\n"
                                 "                }\n", cols, far_col);
                } else {
                    sb_put(o, "                for (uint32_t i = 0u; i < n; i++) if (!purr_row_gone(&ent[i]) && here[i] != there[i]) return false;\n");
                }
            }
            sb_printf(o, "            }\n            next_%d_%d:;\n", a, k);
        }
        sb_put(o, "        }\n    }\n");
    }
    sb_put(o, "    return true;\n}\n\n");
}

// Whether something the match runs can ask for the input of any player, whoever owns what it runs for: a player's camera
static bool asks_any_input(const program *prog)
{
    for (int i = 0; i < prog->systems.count; i++) if (prog->systems.items[i]->reads_cameras) return true;
    for (int i = 0; i < prog->handlers.count; i++) if (!prog->handlers.items[i]->is_local && prog->handlers.items[i]->reads_cameras) return true;
    return false;
}

// Whether this machine leaves an entity out of its predicted ticks, as `is_far`, for each of archetype `a`'s rows that can
// be: with Prediction.Owned what isn't the player's own or under it, by purr_predict_owned; with predictionRange what's
// farther than that from the box around all of theirs.
static void gen_is_far(gen *g, const char *pad)
{
    sb *o = &g->c;
    if (g->prog->owned_prediction) {
        sb_printf(o, "%sconst bool is_far = !purr_predict_owned(w, ent[i], player);\n", pad);
        return;
    }
    sb_printf(o, "%sbool is_far = false;\n"
                 "%sif (owned && placed) for (uint32_t k = 0; k < 3u; k++) is_far |= !(p[k] >= lo[k] && p[k] <= hi[k]);\n", pad, pad);
}

// ...and the row's owner, for one that isn't left out: what they press can change what the predicted ticks run
static void gen_near_owner(gen *g, const int a, const char *pad)
{
    const decl *owner = g->prog->owner;
    sb *o = &g->c;
    if (!owner || owner->index < 0 || !arch_stores(g, a, owner->index)) return;
    const char *in = pad;
    if (comp_sparse(g, owner->index)) {
        sb_printf(o, "%sif (((const uint8_t *)purr_table_column(t, cols, c, %d))[i])\n", pad, arch_presence(g, a, owner->index));
    }
    sb_printf(o, "%s{\n%s    const uint8_t *const owners[%d] = {", in, in, comp_lanes(owner));
    for (int k = 0; k < comp_lanes(owner); k++) {
        sb_printf(o, "%spurr_table_column(t, cols, c, %d)", k ? ", " : "", arch_column(g, a, owner->index) + k);
    }
    sb_printf(o, "};\n%s    %s of;\n%s    purr_gather_%s(&of, owners, i);\n"
                 "%s    const int32_t who = purr_player_index(of.%s);\n%s    if (who >= 0) purr_players_add(near, (uint32_t)who);\n%s}\n",
              in, type_cname(owner), in, type_cname(owner), in, field_cname(&owner->fields.items[0]), in, in);
}

// The box around the player's own entities, `lo` to `hi`, `owned` of them, grown by predictionRange
static void gen_own_box(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    sb_put(o, "    double lo[3] = {0.0, 0.0, 0.0}, hi[3] = {0.0, 0.0, 0.0};\n    uint32_t owned = 0;\n");
    if (prog->owner && prog->owner->index >= 0) {
        const decl *owner = prog->owner;
        const char *player = field_cname(&owner->fields.items[0]);
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (arch_local(g, a) || !arch_stores(g, a, owner->index)) continue;
            int unused = 0;
            if (far_source(g, a, &unused) == FAR_NOWHERE && !prog->hierarchy[0]) continue; // Nothing of it has a position
            int col_x = 0, dims = 0, own_col = 0, own_sp = -1;
            if (far_pos_lanes_f32(g, a, &col_x, &dims) && far_direct_owner(g, a, &own_col, &own_sp)) {
                sb_printf(o, "    {\n        const purr_table *const t = &w->%s;\n        const purr_columns *const cols = %s;\n"
                             "        for (uint32_t c = 0u; c < t->chunks; c++) {\n"
                             "            const uint32_t n = purr_table_rows(t, %d, c);\n"
                             "            const purr_entity *const ent = purr_table_column(t, cols, c, 0u);\n"
                             "            const purr_player_id *const own = purr_table_column(t, cols, c, %du);\n",
                          arch_name(g, a), arch_columns(g, a), arch_shift(g, a), own_col);
                if (own_sp >= 0) sb_printf(o, "            const uint8_t *const own_p = purr_table_column(t, cols, c, %du);\n", own_sp);
                sb_printf(o, "            const float *const px = purr_table_column(t, cols, c, %du);\n"
                             "            const float *const py = purr_table_column(t, cols, c, %du);\n", col_x, col_x + 1);
                if (dims >= 3) sb_printf(o, "            const float *const pz = purr_table_column(t, cols, c, %du);\n", col_x + 2);
                sb_printf(o, "            for (uint32_t i = 0u; i < n; i++) {\n"
                             "                if (purr_row_gone(&ent[i])%s || !purr_player_equal(own[i], player)) continue;\n"
                             "                const double p[3] = {(double)px[i], (double)py[i], %s};\n"
                             "                for (uint32_t k = 0u; k < 3u; k++) {\n"
                             "                    if (!owned || p[k] < lo[k]) lo[k] = p[k];\n"
                             "                    if (!owned || p[k] > hi[k]) hi[k] = p[k];\n"
                             "                }\n                owned++;\n            }\n        }\n    }\n",
                          own_sp >= 0 ? " || !own_p[i]" : "", dims >= 3 ? "(double)pz[i]" : "0.0");
                continue;
            }
            gen_far_rows(g, a, "    ", true);
            const char *pad = "                ";
            sb_printf(o, "%sif (!placed) continue;\n", pad);
            if (comp_sparse(g, owner->index)) {
                sb_printf(o, "%sif (!((const uint8_t *)purr_table_column(t, cols, c, %d))[i]) continue;\n", pad, arch_presence(g, a, owner->index));
            }
            sb_printf(o, "%sconst uint8_t *const owners[%d] = {", pad, comp_lanes(owner));
            for (int k = 0; k < comp_lanes(owner); k++) {
                sb_printf(o, "%spurr_table_column(t, cols, c, %d)", k ? ", " : "", arch_column(g, a, owner->index) + k);
            }
            sb_printf(o, "};\n%s%s mine;\n%spurr_gather_%s(&mine, owners, i);\n", pad, type_cname(owner), pad, type_cname(owner));
            sb_printf(o, "%sif (!purr_player_equal(mine.%s, player)) continue;\n", pad, player);
            sb_printf(o, "%sfor (uint32_t k = 0; k < 3u; k++) {\n"
                         "%s    if (!owned || p[k] < lo[k]) lo[k] = p[k];\n"
                         "%s    if (!owned || p[k] > hi[k]) hi[k] = p[k];\n%s}\n%sowned++;\n"
                         "            }\n        }\n    }\n", pad, pad, pad, pad, pad);
        }
    }
    sb_printf(o, "    const double range = %.17g;\n"
                 "    for (uint32_t k = 0; k < 3u; k++) {\n        lo[k] -= range;\n        hi[k] += range;\n    }\n", prog->predict_range);
}

// Compact runtime helpers shared by all archetypes in purr_game_predict_far.
static void gen_far_helpers(gen *g)
{
    sb *o = &g->c;
    sb_put(o,
        "PURR_HELPER bool purr_bytes_all_nonzero(const uint8_t *const p, const uint32_t n)\n{\n"
        "    uint32_t i = 0u;\n"
        "#if defined(__SSE2__) || defined(__wasm_simd128__)\n"
        "    typedef unsigned char purr_fb16 __attribute__((vector_size(16)));\n"
        "    typedef signed char purr_fs16 __attribute__((vector_size(16)));\n"
        "    for (; i + 16u <= n; i += 16u) {\n"
        "        purr_fb16 v; memcpy(&v, p + i, 16u);\n"
        "        const purr_fs16 m = (purr_fs16)(v == (purr_fb16){0});\n"
        "#if defined(__SSE2__)\n"
        "        if (__builtin_ia32_pmovmskb128(m)) return false;\n"
        "#else\n"
        "        if (__builtin_wasm_bitmask_i8x16(m)) return false;\n"
        "#endif\n    }\n#endif\n"
        "    for (; i < n; i++) if (!p[i]) return false;\n    return true;\n}\n\n"
        "PURR_HELPER bool purr_bytes_all_zero(const uint8_t *const p, const uint32_t n)\n{\n"
        "    uint32_t i = 0u;\n"
        "#if defined(__SSE2__) || defined(__wasm_simd128__)\n"
        "    typedef unsigned char purr_fb16 __attribute__((vector_size(16)));\n"
        "    typedef signed char purr_fs16 __attribute__((vector_size(16)));\n"
        "    for (; i + 16u <= n; i += 16u) {\n"
        "        purr_fb16 v; memcpy(&v, p + i, 16u);\n"
        "        const purr_fs16 m = (purr_fs16)(v != (purr_fb16){0});\n"
        "#if defined(__SSE2__)\n"
        "        if (__builtin_ia32_pmovmskb128(m)) return false;\n"
        "#else\n"
        "        if (__builtin_wasm_bitmask_i8x16(m)) return false;\n"
        "#endif\n    }\n#endif\n"
        "    for (; i < n; i++) if (p[i]) return false;\n    return true;\n}\n\n");
    if (g->prog->owned_prediction) {
        sb_put(o,
            "PURR_HELPER bool purr_predict_far_all(purr_table *const t, const purr_columns *const cols, const uint32_t far_col)\n{\n"
            "    for (uint32_t c = 0u; c < t->chunks; c++) {\n"
            "        const uint32_t n = purr_table_rows(t, cols->shift, c);\n"
            "        const uint8_t *const tags = purr_table_column(t, cols, c, far_col);\n"
            "        if (purr_table_whole(t, c)) {\n"
            "            if (!purr_bytes_all_nonzero(tags, n)) memset(purr_table_column_mut(t, cols, c, far_col), 1, n);\n"
            "            continue;\n        }\n"
            "        const purr_entity *const ent = purr_table_column(t, cols, c, 0u);\n"
            "        uint8_t *tags_rw = NULL;\n"
            "        for (uint32_t i = 0u; i < n; i++) {\n"
            "            if (purr_row_gone(&ent[i]) || tags[i]) continue;\n"
            "            if (!tags_rw) tags_rw = purr_table_column_mut(t, cols, c, far_col);\n"
            "            tags_rw[i] = 1u;\n        }\n    }\n"
            "    return t->count > t->holes;\n}\n\n"
            "PURR_HELPER bool purr_predict_far_owned_col(purr_table *const t, const purr_columns *const cols, const uint32_t far_col,\n"
            "    const uint32_t own_col, const uint32_t own_sp, const purr_player_id player, purr_player_set *const near)\n{\n"
            "    bool any = false;\n"
            "    for (uint32_t c = 0u; c < t->chunks; c++) {\n"
            "        const uint32_t n = purr_table_rows(t, cols->shift, c);\n"
            "        const purr_entity *const ent = purr_table_column(t, cols, c, 0u);\n"
            "        const purr_player_id *const own = purr_table_column(t, cols, c, own_col);\n"
            "        const uint8_t *const sp = own_sp != UINT32_MAX ? purr_table_column(t, cols, c, own_sp) : NULL;\n"
            "        const uint8_t *const tags = purr_table_column(t, cols, c, far_col);\n"
            "        uint8_t *tags_rw = NULL;\n"
            "        for (uint32_t i = 0u; i < n; i++) {\n"
            "            if (purr_row_gone(&ent[i])) continue;\n"
            "            const bool has_own = !sp || sp[i] != 0u;\n"
            "            const bool is_far = !(has_own && purr_player_equal(own[i], player));\n"
            "            any |= is_far;\n"
            "            if (!is_far && near && has_own) {\n"
            "                const int32_t who = purr_player_index(own[i]);\n"
            "                if (who >= 0) purr_players_add(near, (uint32_t)who);\n            }\n"
            "            if ((tags[i] != 0u) == is_far) continue;\n"
            "            if (!tags_rw) tags_rw = purr_table_column_mut(t, cols, c, far_col);\n"
            "            tags_rw[i] = is_far ? 1u : 0u;\n        }\n    }\n"
            "    return any;\n}\n\n"
            "PURR_HELPER bool purr_predict_same_cols(const purr_table *const a, const purr_table *const b, const purr_columns *const cols,\n"
            "    const uint32_t pres_col, const uint32_t first_col, const uint32_t lane_count)\n{\n"
            "    if (a->count != b->count || a->chunks != b->chunks || a->holes != b->holes) return false;\n"
            "    for (uint32_t c = 0u; c < a->chunks; c++) {\n"
            "        const size_t base = (size_t)c * cols->count;\n"
            "        if (a->pages[base] != b->pages[base]) return false;\n"
            "        if (pres_col != UINT32_MAX && a->pages[base + pres_col] != b->pages[base + pres_col]) return false;\n"
            "        for (uint32_t k = 0u; k < lane_count; k++)\n"
            "            if (a->pages[base + first_col + k] != b->pages[base + first_col + k]) return false;\n"
            "    }\n    return true;\n}\n\n");
        if (g->prog->hierarchy[0]) {
            sb_put(o,
                "PURR_HELPER bool purr_predict_same_list(const purr_heaps *const ha, const purr_list a, const purr_heaps *const hb, const purr_list b,\n"
                "    const uint32_t elem_size)\n{\n"
                "    if (!a.at && !b.at) return true;\n"
                "    purr_heaps *const saved_match = purr_world_heaps[PURR_IN_MATCH];\n"
                "    purr_heaps *const saved_local = purr_world_heaps[PURR_IN_LOCAL];\n"
                "    purr_list_view va, vb;\n"
                "    purr_text_use((purr_heaps *)(uintptr_t)ha, saved_local);\n"
                "    purr_list_view_find(&va, a, elem_size);\n"
                "    purr_text_use((purr_heaps *)(uintptr_t)hb, saved_local);\n"
                "    purr_list_view_find(&vb, b, elem_size);\n"
                "    purr_text_use(saved_match, saved_local);\n"
                "    if (va.count != vb.count) return false;\n"
                "    for (uint32_t i = 0u; i < va.count; ) {\n"
                "        const uint32_t run = purr_list_view_shared(&va, &vb, i, elem_size);\n"
                "        if (!run) return false;\n"
                "        i += run;\n"
                "    }\n    return true;\n}\n\n");
        }
    } else {
        sb_put(o,
            "typedef struct purr_far_box_ctx {\n"
            "    purr_table *t;\n    const purr_columns *cols;\n"
            "    uint32_t far_col, col_x, dims;\n"
            "    double lo[3], hi[3];\n    uint32_t any;\n"
            "} purr_far_box_ctx;\n\n"
            "PURR_HELPER bool purr_predict_far_box_chunk(purr_table *const t, const purr_columns *const cols, const uint32_t c,\n"
            "    const uint32_t far_col, const uint32_t col_x, const uint32_t dims, const double lo[3], const double hi[3],\n"
            "    const uint32_t own_col, const uint32_t own_sp, purr_player_set *const near)\n{\n"
            "    const uint32_t n = purr_table_rows(t, cols->shift, c);\n"
            "    const float *const px = purr_table_column(t, cols, c, col_x);\n"
            "    const float *const py = purr_table_column(t, cols, c, col_x + 1u);\n"
            "    const float *const pz = dims >= 3u ? purr_table_column(t, cols, c, col_x + 2u) : NULL;\n"
            "    const uint8_t *const tags = purr_table_column(t, cols, c, far_col);\n"
            "    const purr_player_id *const own = own_col != UINT32_MAX && near ? purr_table_column(t, cols, c, own_col) : NULL;\n"
            "    const uint8_t *const sp = own && own_sp != UINT32_MAX ? purr_table_column(t, cols, c, own_sp) : NULL;\n"
            "    const double lo0 = lo[0], hi0 = hi[0], lo1 = lo[1], hi1 = hi[1], lo2 = lo[2], hi2 = hi[2];\n"
            "    const bool z_far = !pz && !(0.0 >= lo2 && 0.0 <= hi2);\n"
            "    bool any = false;\n    uint8_t *tags_rw = NULL;\n"
            "    if (purr_table_whole(t, c)) {\n"
            "        uint8_t want[256];\n"
            "        for (uint32_t base = 0u; base < n; base += 256u) {\n"
            "            const uint32_t m = n - base < 256u ? n - base : 256u;\n"
            "            uint8_t acc = 0u;\n"
            "            if (pz) {\n"
            "                for (uint32_t j = 0u; j < m; j++) {\n"
            "                    const double x = (double)px[base + j], y = (double)py[base + j], z = (double)pz[base + j];\n"
            "                    const uint8_t f = (uint8_t)(!(x >= lo0 && x <= hi0 && y >= lo1 && y <= hi1 && z >= lo2 && z <= hi2));\n"
            "                    want[j] = f; acc |= f;\n                }\n"
            "            } else {\n"
            "                for (uint32_t j = 0u; j < m; j++) {\n"
            "                    const double x = (double)px[base + j], y = (double)py[base + j];\n"
            "                    const uint8_t f = (uint8_t)(z_far || !(x >= lo0 && x <= hi0 && y >= lo1 && y <= hi1));\n"
            "                    want[j] = f; acc |= f;\n                }\n"
            "            }\n"
            "            any |= acc != 0u;\n"
            "            if (own) {\n"
            "                for (uint32_t j = 0u; j < m; j++) {\n"
            "                    if (want[j] || (sp && !sp[base + j])) continue;\n"
            "                    const int32_t who = purr_player_index(own[base + j]);\n"
            "                    if (who >= 0) purr_players_add(near, (uint32_t)who);\n                }\n            }\n"
            "            if (tags_rw) memcpy(tags_rw + base, want, m);\n"
            "            else if (memcmp(tags + base, want, m) != 0) {\n"
            "                tags_rw = purr_table_column_mut(t, cols, c, far_col);\n"
            "                memcpy(tags_rw + base, want, m);\n            }\n        }\n"
            "        return any;\n    }\n"
            "    const purr_entity *const ent = purr_table_column(t, cols, c, 0u);\n"
            "    for (uint32_t i = 0u; i < n; i++) {\n"
            "        if (purr_row_gone(&ent[i])) continue;\n"
            "        const double x = (double)px[i], y = (double)py[i], z = pz ? (double)pz[i] : 0.0;\n"
            "        const bool is_far = !(x >= lo0 && x <= hi0 && y >= lo1 && y <= hi1 && z >= lo2 && z <= hi2);\n"
            "        any |= is_far;\n"
            "        if (!is_far && own && (!sp || sp[i])) {\n"
            "            const int32_t who = purr_player_index(own[i]);\n"
            "            if (who >= 0) purr_players_add(near, (uint32_t)who);\n        }\n"
            "        if ((tags[i] != 0u) == is_far) continue;\n"
            "        if (!tags_rw) tags_rw = purr_table_column_mut(t, cols, c, far_col);\n"
            "        tags_rw[i] = is_far ? 1u : 0u;\n    }\n"
            "    return any;\n}\n\n");
        sb_put(o,
            "static void purr_predict_far_box_task(void *const ctx_v, const uint32_t c)\n{\n"
            "    purr_far_box_ctx *const ctx = ctx_v;\n"
            "    if (purr_predict_far_box_chunk(ctx->t, ctx->cols, c, ctx->far_col, ctx->col_x, ctx->dims, ctx->lo, ctx->hi, UINT32_MAX, UINT32_MAX, NULL))\n"
            "        __atomic_store_n(&ctx->any, 1u, __ATOMIC_RELAXED);\n}\n\n"
            "PURR_HELPER bool purr_predict_far_box_f32(purr_table *const t, const purr_columns *const cols, const uint32_t far_col,\n"
            "    const uint32_t col_x, const uint32_t dims, const uint32_t owned, const double lo[3], const double hi[3],\n"
            "    const uint32_t own_col, const uint32_t own_sp, purr_player_set *const near)\n{\n"
            "    if (!t->chunks) return false;\n"
            "    if (!owned) {\n"
            "        for (uint32_t c = 0u; c < t->chunks; c++) {\n"
            "            const uint32_t n = purr_table_rows(t, cols->shift, c);\n"
            "            const uint8_t *const tags = purr_table_column(t, cols, c, far_col);\n"
            "            if (purr_table_whole(t, c)) {\n"
            "                if (!purr_bytes_all_zero(tags, n)) memset(purr_table_column_mut(t, cols, c, far_col), 0, n);\n"
            "            } else {\n"
            "                const purr_entity *const ent = purr_table_column(t, cols, c, 0u);\n"
            "                uint8_t *tags_rw = NULL;\n"
            "                for (uint32_t i = 0u; i < n; i++) {\n"
            "                    if (purr_row_gone(&ent[i]) || !tags[i]) continue;\n"
            "                    if (!tags_rw) tags_rw = purr_table_column_mut(t, cols, c, far_col);\n"
            "                    tags_rw[i] = 0u;\n                }\n            }\n"
            "            if (own_col != UINT32_MAX && near) {\n"
            "                const purr_entity *const ent = purr_table_column(t, cols, c, 0u);\n"
            "                const purr_player_id *const own = purr_table_column(t, cols, c, own_col);\n"
            "                const uint8_t *const sp = own_sp != UINT32_MAX ? purr_table_column(t, cols, c, own_sp) : NULL;\n"
            "                for (uint32_t i = 0u; i < n; i++) {\n"
            "                    if (purr_row_gone(&ent[i]) || (sp && !sp[i])) continue;\n"
            "                    const int32_t who = purr_player_index(own[i]);\n"
            "                    if (who >= 0) purr_players_add(near, (uint32_t)who);\n                }\n            }\n        }\n"
            "        return false;\n    }\n"
            "    if ((own_col == UINT32_MAX || !near) && t->chunks >= 2u && t->count >= 4096u) {\n"
            "        purr_far_box_ctx ctx = {t, cols, far_col, col_x, dims, {lo[0], lo[1], lo[2]}, {hi[0], hi[1], hi[2]}, 0u};\n"
            "        purr_parallel_for(t->chunks, purr_predict_far_box_task, &ctx, (uint64_t)t->count * 16u);\n"
            "        return ctx.any != 0u;\n    }\n"
            "    bool any = false;\n"
            "    for (uint32_t c = 0u; c < t->chunks; c++)\n"
            "        any |= purr_predict_far_box_chunk(t, cols, c, far_col, col_x, dims, lo, hi, own_col, own_sp, near);\n"
            "    return any;\n}\n\n");
    }
}

// What gen_is_far asks: who an entity is owned by, itself or what it's under, or where its root is
static void gen_far_asks(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    if (prog->hierarchy[0]) {
        sb_printf(o, "PURR_HELPER purr_entity purr_far_parent(const purr_world *w, purr_entity e)\n{\n%s"
                     "    const purr_entity parent = purr_parent_of(w, e);\n%s    return parent;\n}\n\n",
                  prog->uses_heap ? "    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH];\n"
                                    "    purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&w->heap;\n" : "",
                  prog->uses_heap ? "    purr_world_heaps[PURR_IN_MATCH] = match;\n" : "");
    }
    if (prog->owned_prediction) {
        sb_put(o, "PURR_HELPER bool purr_predict_owned(const purr_world *w, purr_entity e, purr_player_id player)\n{\n"
                  "    (void)w; (void)e; (void)player;\n");
        if (prog->owner) {
            const decl *owner = prog->owner;
            sb_put(o, "    for (uint32_t depth = 0; depth < 4096u; depth++) {\n");
            sb_printf(o, "        if (purr_has_%s(w, e)) return purr_player_equal(purr_get_%s(w, e).%s, player);\n",
                      type_cname(owner), type_cname(owner), field_cname(&owner->fields.items[0]));
            if (prog->hierarchy[0]) {
                sb_put(o, "        e = purr_far_parent(w, e);\n        if (purr_entity_is_null(e)) break;\n");
            } else sb_put(o, "        break;\n");
            sb_put(o, "    }\n");
        }
        sb_put(o, "    return false;\n}\n\n");
        return;
    }
    if (!sharded(g)) gen_position_where(g);
    sb_put(o, "// Where an entity's root is: what a child of it is near or far by\n"
              "PURR_HELPER bool purr_far_where(const purr_world *w, purr_entity e, double p[3])\n{\n");
    if (prog->hierarchy[0]) {
        sb_put(o, "    for (uint32_t depth = 0; depth < 4096u; depth++) { // A hierarchy is never deeper, but nothing loops forever\n"
                  "        const purr_entity parent = purr_far_parent(w, e);\n"
                  "        if (purr_entity_is_null(parent)) break;\n"
                  "        e = parent;\n    }\n");
    }
    if (prog->hierarchy[0] && prog->uses_heap) {
        sb_put(o, "    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH];\n"
                  "    purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&w->heap;\n"
                  "    const bool placed = purr_shard_where(w, e, p);\n"
                  "    purr_world_heaps[PURR_IN_MATCH] = match;\n    return placed;\n}\n\n");
    } else sb_put(o, "    return purr_shard_where(w, e, p);\n}\n\n");
}

// purr_game_predict_far(world, player, near): tags each entity this player's
// machine doesn't predict as purr_far, and takes the tag from the rest: what
// they don't own (Prediction.Owned), or what has a position farther than
// predictionRange from every one of their own. Where an entity is goes by its
// root's position (purr_shard_where), as shards go by it. A player who owns
// nothing with a position has nothing to be near: nothing is tagged. True if
// anything is. Positions are read from their lanes, chunk by chunk; a
// chunk's tags are written (its page made its own) only where one changes.
// `near`: whose of what it doesn't tag is.
static void gen_predict_far(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    if (!predicts_near(g)) return;
    const int far = prog->predict_far->index;
    const bool stored = comp_stored_count(g, far) > 0; // Something can be far
    gen_far_asks(g);
    gen_far_helpers(g);
    sb_put(o, "static bool purr_game_predict_far(void *world, const purr_player_id player, purr_player_set *near)\n{\n"
              "    purr_world *w = world;\n    bool any = false;\n    (void)w;\n    (void)player;\n");
    if (!prog->owned_prediction && stored) gen_own_box(g);
    const char *pad = "                ";
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        if (arch_stores(g, a, far)) {
            const int far_col = arch_presence(g, a, far);
            int own_col = -1, own_sp = -1;
            const bool has_owner = prog->owner && prog->owner->index >= 0 && arch_stores(g, a, prog->owner->index);
            const bool direct_own = far_direct_owner(g, a, &own_col, &own_sp);
            if (prog->owned_prediction && !prog->hierarchy[0]) {
                if (!has_owner) {
                    sb_printf(o, "    any |= purr_predict_far_all(&w->%s, %s, %du);\n", arch_name(g, a), arch_columns(g, a), far_col);
                    continue;
                }
                if (direct_own) {
                    sb_printf(o, "    any |= purr_predict_far_owned_col(&w->%s, %s, %du, %du, ", arch_name(g, a), arch_columns(g, a), far_col, own_col);
                    if (own_sp >= 0) sb_printf(o, "%du, player, near);\n", own_sp);
                    else sb_put(o, "UINT32_MAX, player, near);\n");
                    continue;
                }
            }
            int col_x = 0, dims = 0;
            if (!prog->owned_prediction && far_pos_lanes_f32(g, a, &col_x, &dims) && (!has_owner || direct_own)) {
                sb_printf(o, "    any |= purr_predict_far_box_f32(&w->%s, %s, %du, %du, %du, owned, lo, hi, ",
                          arch_name(g, a), arch_columns(g, a), far_col, col_x, dims);
                if (direct_own) sb_printf(o, "%du, ", own_col);
                else sb_put(o, "UINT32_MAX, ");
                if (direct_own && own_sp >= 0) sb_printf(o, "%du, near);\n", own_sp);
                else sb_put(o, "UINT32_MAX, near);\n");
                continue;
            }
            gen_far_rows(g, a, "    ", !prog->owned_prediction);
            gen_is_far(g, pad);
            sb_printf(o, "%sany |= is_far;\n%sif (!is_far && near)\n", pad, pad);
            const size_t before = o->len;
            gen_near_owner(g, a, pad);
            if (o->len == before) sb_printf(o, "%s    (void)near;\n", pad);
            sb_printf(o, "%sconst uint8_t *const tags = purr_table_column(t, cols, c, %d);\n"
                         "%sif ((tags[i] != 0) == is_far) continue;\n"
                         "%s((uint8_t *)purr_table_column_mut(t, cols, c, %d))[i] = is_far ? 1u : 0u;\n"
                         "            }\n        }\n    }\n",
                      pad, far_col, pad, pad, far_col);
        } else if (prog->input && prog->owner && prog->owner->index >= 0 && arch_stores(g, a, prog->owner->index)) { // Always near
            sb_put(o, "    if (near)\n");
            gen_far_rows(g, a, "    ", false);
            gen_near_owner(g, a, pad);
            sb_put(o, "            }\n        }\n    }\n");
        }
    }
    if (asks_any_input(prog)) sb_put(o, "    for (uint32_t i = 0; near && i < PURR_GAME_PLAYERS; i++) purr_players_add(near, i); // A camera is anyone's\n");
    sb_put(o, "    (void)near;\n");
    if (prog->owned_prediction) {
        sb_put(o, "    w->purr_owned_predicting = true;\n    (void)any;\n    return true; // Singleton work can be excluded even without a Far entity.\n}\n\n"
                  "static bool purr_game_predict_continue(void *world, const void *prev)\n{\n"
                  "    if (!prev) return false;\n"
                  "    purr_world *const w = world;\n    const purr_world *const p = prev;\n    (void)p;\n");
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (arch_local(g, a)) continue;
            const bool has_owner = prog->owner && prog->owner->index >= 0 && arch_stores(g, a, prog->owner->index);
            if (has_owner) {
                const int oi = prog->owner->index;
                const uint32_t first = (uint32_t)arch_column(g, a, oi);
                const uint32_t lanes = (uint32_t)comp_lanes(prog->owner);
                if (comp_sparse(g, oi)) {
                    sb_printf(o, "    if (!purr_predict_same_cols(&w->%s, &p->%s, %s, %du, %du, %du)) return false;\n",
                              arch_name(g, a), arch_name(g, a), arch_columns(g, a), (uint32_t)arch_presence(g, a, oi), first, lanes);
                } else {
                    sb_printf(o, "    if (!purr_predict_same_cols(&w->%s, &p->%s, %s, UINT32_MAX, %du, %du)) return false;\n",
                              arch_name(g, a), arch_name(g, a), arch_columns(g, a), first, lanes);
                }
            } else if (arch_stores(g, a, far)) {
                sb_printf(o, "    if (!purr_predict_same_cols(&w->%s, &p->%s, %s, UINT32_MAX, 0u, 0u)) return false;\n",
                          arch_name(g, a), arch_name(g, a), arch_columns(g, a));
            }
        }
        if (prog->hierarchy[0]) {
            const int mid = prog->hierarchy[0]->fields.items[0].type.decl->index;
            sb_printf(o, "    if (!purr_predict_same_list(&w->heap, w->purr_hierarchy.nodes.entries, &p->heap, p->purr_hierarchy.nodes.entries, sizeof(purr_map%d_entry))) return false;\n", mid);
        }
        sb_put(o, "    w->purr_owned_predicting = true;\n    return true;\n}\n\n");
    } else sb_put(o, "    return any;\n}\n\n");
    gen_near_same(g);
}
