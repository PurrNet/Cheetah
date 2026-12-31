// Prediction near this player alone (`settings { predictionRange = 40; }`):
// purr_game.predict_far, which a client calls on the world a predicted tick
// starts from. Included
// by codegen.c.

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
        sb_printf(o, "%s            if (!purr_entity_is_null(purr_parent_of(w, ent[i]))) placed = purr_far_where(w, ent[i], p);\n"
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
// Pages both share from the world before
// are the same without a look; the rest is compared, rows that are far in the
// predicted world left out. Anything else that differs, an entity made or
// destroyed, a list, a command, an input of a player in `near`, says they aren't.
static void gen_near_same(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const int far = prog->predict_far->index;
    // A chunk's rows of one component in the two worlds, compared once for the component: every archetype that
    // stores it calls this, where each had the rows' gathers and its fields' comparisons of its own (a wide
    // component in many archetypes was seconds of the plumbing's compile). `tags` leaves the far rows out, and
    // `here` and `there` say which rows have a sparse one; NULL for neither.
    for (int k = 0; k < prog->components.count; k++) {
        const decl *d = prog->components.items[k];
        if (k == far || d->is_local || comp_lanes(d) == 0) continue;
        bool stored = false;
        for (int a = 0; a < prog->archetypes.count && !stored; a++) stored = !arch_local(g, a) && arch_stores(g, a, k);
        if (!stored) continue;
        sb_printf(o, "static __attribute__((noinline)) bool purr_near_same_rows_%s(const uint8_t *const *const x, const uint8_t *const *const y, const purr_entity *const ent,\n"
                     "                                    const uint8_t *const tags, const uint8_t *const here, const uint8_t *const there, const uint32_t n)\n{\n"
                     "    for (uint32_t i = 0; i < n; i++) {\n"
                     "        if (purr_row_gone(&ent[i]) || (tags && tags[i])) continue;\n"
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
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        const char *cols = arch_columns(g, a);
        sb_printf(o, "    {\n        const purr_table *const s = &p->%s, *const t = &q->%s;\n"
                     "        if (s->chunks != t->chunks) return false;\n"
                     "        for (uint32_t c = 0; c < s->chunks; c++) {\n"
                     "            const uint32_t n = purr_table_rows(s, %d, c);\n"
                     "            if (n != purr_table_rows(t, %d, c)) return false;\n"
                     "            const purr_entity *const ent = purr_table_column(s, %s, c, 0);\n"
                     "            const purr_entity *const ent2 = purr_table_column(t, %s, c, 0);\n"
                     "            if (ent != ent2 && memcmp(ent, ent2, n * sizeof *ent) != 0) return false;\n",
                  arch_name(g, a), arch_name(g, a), arch_shift(g, a), arch_shift(g, a), cols, cols);
        const bool tagged = arch_stores(g, a, far);
        if (tagged) sb_printf(o, "            const uint8_t *const tags = purr_table_column(s, %s, c, %d);\n", cols, arch_presence(g, a, far));
        const char *skip = tagged ? "purr_row_gone(&ent[i]) || tags[i]" : "purr_row_gone(&ent[i])";
        if (arch_scene_column(g, a)) {
            sb_printf(o, "            {\n                const purr_entity *const x = purr_table_column(s, %s, c, 1), *const y = purr_table_column(t, %s, c, 1);\n"
                         "                for (uint32_t i = 0; x != y && i < n; i++) {\n"
                         "                    if (%s) continue;\n"
                         "                    if (memcmp(&x[i], &y[i], sizeof x[i]) != 0) return false;\n"
                         "                }\n            }\n", cols, cols, skip);
        }
        for (int k = 0; k < prog->components.count; k++) {
            if (k == far || !arch_stores(g, a, k)) continue;
            const decl *d = prog->components.items[k];
            if (d->is_local) continue;
            const bool sparse = comp_sparse(g, k);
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
                sb_printf(o, "                if (!purr_near_same_rows_%s(x, y, ent, %s, %s, %s, n)) return false;\n            }\n            next_%d_%d:;\n",
                          type_cname(d), tagged ? "tags" : "NULL", sparse ? "here" : "NULL", sparse ? "there" : "NULL", a, k);
                continue;
            }
            if (!sparse) sb_printf(o, "                (void)n;\n");
            sb_put(o, "                for (uint32_t i = 0; i < n; i++) {\n");
            sb_printf(o, "                    if (%s) continue;\n", skip);
            if (sparse) sb_put(o, "                    if (here[i] != there[i]) return false;\n                    if (!here[i]) continue;\n");
            sb_printf(o, "                }\n            }\n            next_%d_%d:;\n", a, k);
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

// What gen_is_far asks: who an entity is owned by, itself or what it's under, or where its root is
static void gen_far_asks(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    if (prog->owned_prediction) {
        sb_put(o, "PURR_HELPER bool purr_predict_owned(const purr_world *w, purr_entity e, purr_player_id player)\n{\n"
                  "    (void)w; (void)e; (void)player;\n");
        if (prog->owner) {
            const decl *owner = prog->owner;
            sb_put(o, "    for (uint32_t depth = 0; depth < 4096u; depth++) {\n");
            sb_printf(o, "        if (purr_has_%s(w, e)) return purr_player_equal(purr_get_%s(w, e).%s, player);\n",
                      type_cname(owner), type_cname(owner), field_cname(&owner->fields.items[0]));
            if (prog->hierarchy[0]) {
                sb_put(o, "        e = purr_parent_of(w, e);\n        if (purr_entity_is_null(e)) break;\n");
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
                  "        const purr_entity parent = purr_parent_of(w, e);\n"
                  "        if (purr_entity_is_null(parent)) break;\n"
                  "        e = parent;\n    }\n");
    }
    sb_put(o, "    return purr_shard_where(w, e, p);\n}\n\n");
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
    sb_put(o, "static bool purr_game_predict_far(void *world, const purr_player_id player, purr_player_set *near)\n{\n"
              "    purr_world *w = world;\n    bool any = false;\n    (void)w;\n    (void)player;\n");
    if (!prog->owned_prediction && stored) gen_own_box(g);
    const char *pad = "                ";
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        if (arch_stores(g, a, far)) {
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
                      pad, arch_presence(g, a, far), pad, pad, arch_presence(g, a, far));
        } else if (prog->input && prog->owner && prog->owner->index >= 0 && arch_stores(g, a, prog->owner->index)) { // Always near
            sb_put(o, "    if (near)\n");
            gen_far_rows(g, a, "    ", false);
            gen_near_owner(g, a, pad);
            sb_put(o, "            }\n        }\n    }\n");
        }
    }
    if (asks_any_input(prog)) sb_put(o, "    for (uint32_t i = 0; near && i < PURR_GAME_PLAYERS; i++) purr_players_add(near, i); // A camera is anyone's\n");
    sb_put(o, "    (void)near;\n");
    if (prog->owned_prediction) sb_put(o, "    w->purr_owned_predicting = true;\n    (void)any;\n    return true; // Singleton work can be excluded even without a Far entity.\n}\n\n");
    else sb_put(o, "    return any;\n}\n\n");
    gen_near_same(g);
}

// What no selected system writes comes from the same clock as far rows.
// Time itself advances even in a tick with no systems.
static bool far_singleton(const gen *g, const decl *d)
{
    return g->prog->owned_prediction && d != g->prog->time && !d->is_local;
}

static void gen_far_singletons(gen *g)
{
    sb *o = &g->c;
    for (int i = 0; i < g->prog->singletons.count; i++) {
        const decl *d = g->prog->singletons.items[i];
        if (!far_singleton(g, d)) continue;
        const char *name = type_cname(d);
        sb_printf(o, "PURR_HELPER bool purr_far_singleton_%s(const purr_world *p, %s *v)\n{\n"
                     "    if (!purr_far_verified || p == purr_far_verified || ", name, name);
        gen_owned_singleton_users(g, d, true);
        sb_printf(o, ") return false;\n    *v = purr_far_verified->%s;\n", name);
        if (decl_blends(d)) sb_printf(o, "    if (purr_far_vprev && purr_far_valpha < 1.0f) %s(v, &purr_far_vprev->%s, purr_far_valpha%s);\n",
                                     view_blender(d), name, blend_reads_heap(d) ? ", purr_far_vprev, purr_far_verified" : "");
        gen_confirmed_copy(o, d, "(*v)", "    ");
        sb_put(o, "    return true;\n}\n\n");
    }
}

// Views may also look through World, outside their parameters and queries.
// Give those reads a snapshot with the referenced components as confirmed.
static bool far_lookup(const program *p, const decl *d)
{
    if (d->is_local || d == p->predict_far) return false;
    for (int i = 0; i < p->views.count; i++) {
        const decl *v = p->views.items[i];
        for (int k = 0; k < v->world_uses.count; k++) if (v->world_uses.items[k].component == d) return true;
    }
    return d == p->transform && p->hierarchy[0];
}

static bool far_cameras(const program *p)
{
    for (int i = 0; p->input && i < p->views.count; i++) if (p->views.items[i]->reads_cameras) return true;
    return false;
}

static bool far_reads(const gen *g)
{
    if (!predicts_near(g)) return false;
    if (far_cameras(g->prog)) return true;
    for (int i = 0; i < g->prog->components.count; i++) if (far_lookup(g->prog, g->prog->components.items[i])) return true;
    return false;
}

static void gen_far_reads(gen *g)
{
    if (!far_reads(g)) return;
    const program *p = g->prog;
    sb *o = &g->c;
    sb_put(o, "PURR_HELPER purr_world *purr_draw_reads(const purr_world *w, const purr_world *q)\n{\n"
              "    if (!w || !q || w == q) return NULL;\n"
              "    purr_world *draw = purr_alloc_zeroed(1, sizeof *draw);\n    purr_world_copy(draw, w);\n");
    if (far_cameras(p)) {
        sb_put(o, "    purr_player_set owners = {0};\n    purr_player_set *near = &owners;\n");
        for (int a = 0; p->owner && p->owner->index >= 0 && a < p->archetypes.count; a++) {
            if (arch_local(g, a) || !arch_stores(g, a, p->owner->index)) continue;
            gen_far_rows(g, a, "    ", false);
            if (arch_stores(g, a, p->predict_far->index))
                sb_printf(o, "                if (((const uint8_t *)purr_table_column(t, cols, c, %d))[i]) continue;\n", arch_presence(g, a, p->predict_far->index));
            gen_near_owner(g, a, "                ");
            sb_put(o, "            }\n        }\n    }\n");
        }
        sb_put(o, "    for (uint32_t i = 0; i < PURR_GAME_PLAYERS; i++) if (!purr_players_has(near, i)) {\n"
                  "        draw->inputs[i] = q->inputs[i];\n        draw->previous_inputs[i] = q->previous_inputs[i];\n    }\n");
    }
    if (comp_stored_count(g, p->predict_far->index)) {
        sb_put(o, "    for (uint32_t i = 0; i < purr_entity_slots_used(&w->entities); i++) {\n"
                  "        const purr_entity e = purr_entity_in_slot(&w->entities, i);\n"
                  "        if (purr_entity_is_null(e) || !purr_has_purr_far(w, e)) continue;\n");
        for (int i = 0; i < p->components.count; i++) {
            const decl *d = p->components.items[i];
            if (!far_lookup(p, d) || !comp_lanes(d)) continue;
            const char *n = type_cname(d);
            sb_printf(o, "        { %s v;\n            if (purr_load_%s(q, e, &v)) {\n", n, n);
            gen_confirmed_copy(o, d, "v", "                ");
            sb_printf(o, "                purr_set_%s(draw, e, v);\n            }\n        }\n", n);
        }
        sb_put(o, "    }\n");
    }
    sb_put(o, "    return draw;\n}\n\n"
              "PURR_HELPER void purr_drop_reads(purr_world *draw)\n{\n    if (draw) { purr_world_free(draw); free(draw); }\n}\n\n");
}

static void gen_draw_begin(gen *g, bool more)
{
    if (!far_reads(g)) return;
    sb *o = &g->c;
    sb_put(o, "    const uint64_t purr_draw_mark = purr_scratch_mark();\n"
              "    purr_world *draw = purr_draw_reads(w, verified);\n    if (draw) w = draw;\n");
    if (sharded(g)) sb_put(o, "    purr_view_home.current = w;\n");
    if (more && sharded(g)) {
        sb_put(o, "    purr_world *draw_more[PURR_SESSION_VIEWS] = {0};\n"
                  "    for (uint32_t k = 0; k < purr_view_more_count; k++) {\n"
                  "        purr_view_switch((int32_t)k, local);\n"
                  "        purr_view_worlds *v = &purr_view_more[k];\n"
                  "        draw_more[k] = purr_draw_reads(v->current, v->verified);\n"
                  "        if (draw_more[k]) v->current = draw_more[k];\n    }\n"
                  "    if (purr_view_more_count) purr_view_switch(-1, local);\n");
    }
}

static void gen_draw_end(gen *g, bool more)
{
    if (!far_reads(g)) return;
    if (more && sharded(g)) sb_put(&g->c, "    for (uint32_t k = 0; k < purr_view_more_count; k++) purr_drop_reads(draw_more[k]);\n");
    sb_put(&g->c, "    purr_drop_reads(draw);\n    purr_scratch_reset(purr_draw_mark);\n");
}
