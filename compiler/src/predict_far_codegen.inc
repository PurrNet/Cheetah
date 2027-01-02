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

// Whether archetype `a`'s rows go with what they name by [Together], as a joint does with its bodies: what has a position of
// its own goes by that
static bool far_goes(const gen *g, const int a)
{
    const program *prog = g->prog;
    int unused = 0;
    if (!prog->predict_far || arch_local(g, a) || !arch_stores(g, a, prog->predict_far->index)) return false;
    for (int i = 0; i < prog->together.count; i++) {
        if (arch_stores(g, a, prog->together.items[i].component->index)) return far_source(g, a, &unused) == FAR_NOWHERE;
    }
    return false;
}

static bool far_goes_any(const gen *g)
{
    for (int a = 0; a < g->prog->archetypes.count; a++) if (far_goes(g, a)) return true;
    return false;
}

// Whether an unparented row of archetype `a` has its position in direct 4-byte float lanes.
static bool far_pos_lanes_f32(const gen *g, const int a, int *col_x, int *dims_out)
{
    const program *prog = g->prog;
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

// Whether rows of archetype `a` have a field that names what they're part of ([PartOf])
static bool far_part(const gen *g, const int a)
{
    for (int i = 0; i < g->prog->parts.count; i++) {
        const decl *d = g->prog->parts.items[i].component;
        if (shard_uses(g->prog, d) && arch_stores(g, a, d->index)) return true;
    }
    return false;
}

// Whether Prediction.Owned goes by such a field here: with what's under nothing, whose it is being that of what it's part of
static bool far_parts(const gen *g)
{
    const program *prog = g->prog;
    if (!prog->owned_prediction || !prog->parts.count || !prog->owner || prog->owner->index < 0
        || comp_stored_count(g, prog->owner->index) <= 0) return false;
    for (int a = 0; a < prog->archetypes.count; a++) if (!arch_local(g, a) && far_part(g, a)) return true;
    return false;
}

// ...and whether it may for rows of archetype `a`: one with an Owner of its own goes by that, but for what filters say first
static bool far_by_part(const gen *g, const int a)
{
    const int owner = g->prog->owner->index;
    return far_part(g, a) && (filters_on(g) || !arch_stores(g, a, owner) || comp_sparse(g, owner));
}

// The i-th such field, where rows have it: which of its component's lanes an Entity's four begin at (each of four bytes)
typedef struct far_field { const char *name; int from; bool sparse; } far_field;
static bool far_field_of(const gen *g, const int i, far_field *f)
{
    const field_mark *m = &g->prog->parts.items[i];
    const decl *d = m->component;
    if (!shard_uses(g->prog, d) || comp_stored_count(g, d->index) <= 0) return false;
    *f = (far_field){type_cname(d), writes_field_offset(d, &d->fields.items[m->field]) / 4, comp_sparse(g, d->index)};
    return true;
}

// What gives the entity one goes by after itself, or NULL where there's none
static const char *far_over(const gen *g)
{
    return far_parts(g) ? "purr_far_over" : g->prog->hierarchy[0] ? "purr_far_parent" : NULL;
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
    case TY_BOOL: case TY_BYTE: case TY_INT: case TY_LONG: case TY_FLOAT: case TY_DOUBLE: case TY_CHAR:
    case TY_ENUM: case TY_PLAYER: case TY_ENTITY: case TY_LOCAL_ENTITY:
    case TY_FLOAT2: case TY_FLOAT3: case TY_FLOAT4:
    case TY_DOUBLE2: case TY_DOUBLE3: case TY_DOUBLE4:
    case TY_INT2: case TY_INT3: case TY_INT4: case TY_QUATERNION:
    case TY_COLOR: case TY_RECT:
    case TY_FLOAT2X2: case TY_FLOAT3X3: case TY_FLOAT4X4:
    case TY_DOUBLE2X2: case TY_DOUBLE3X3: case TY_DOUBLE4X4:
        return type_layout(t).size;
    case TY_ARRAY: {
        if (!t.decl) return -1;
        const int b = near_plain_bytes(t.decl->fields.items[0].type);
        if (b < 0) return -1;
        const int64_t total = (int64_t)b * t.decl->array_length;
        const int sz = type_layout(t).size;
        return total == sz && sz < LAYOUT_MOST ? sz : -1;
    }
    case TY_STRUCT: case TY_COMPONENT: {
        if (!t.decl || t.decl->is_shared) return -1; // (An object's number says nothing of what it holds)
        int sum = 0;
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            if (f->native) return -1;
            const int b = near_plain_bytes(f->type);
            if (b < 0) return -1;
            sum += b;
        }
        const int sz = type_layout(t).size;
        return t.decl->fields.count && sum == sz && sz < LAYOUT_MOST ? sum : -1;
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

static bool carries_shard(gen *g)
{
    return predicts_near(g) && sharded(g) && comp_stored_count(g, g->prog->predict_far->index);
}

#include "predict_value_codegen.inc"

// Whether differing values at the edge of the range wait (purr_row_waits). Without a range there is no edge
static bool edge_waits(const gen *g)
{
    return g->prog->predict_range > 0.0 && comp_stored_count(g, g->prog->predict_far->index) > 0;
}

// How far apart the two worlds may have what waits: the range by this. With 400, a crowd that touches the edge has as many
// predicted ticks run again as with no rule. With 100 the rule saves four fifths of what it can, and half as much jumps by
// over half a unit once it is put right as with 40 or no bound (purr_perf_predict_CROWD_RANGE, kept/checker.c).
#define WAITS_WITHIN 100.0

// purr_row_waits(edge, e): whether what differs of `e` between the predicted world and the confirmed one may stay
// until the predicted ticks run again for their age (FAR_STALE_SECONDS in session.c). It may in the outermost tenth of the
// range, in both worlds, no farther from its place in one than a hundredth of the range in the other, and only values: whose
// it is, its scene and which components it has count at once. Nothing of the player's own is ever there: the range goes from
// all of it. Nor does anything wait of a player not in `near`: purr_same_live asks that of each row, and so do the rows
// of Owner where a tick wrote one.
// That bounds the difference in this tick, not what is drawn: the predicted ticks after it go on from it, and where one of
// the two turns or stops a tick before the other, they are up to twice as far apart as it goes in the ticks ahead. Only
// running them again bounds that, as for all that is predicted: what others will do isn't known either.
static void gen_row_waits(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    if (!edge_waits(g)) return;
    sb_put(o, "typedef struct purr_far_edge { const purr_world *p, *q; purr_player_id player; bool exact, made; purr_far_bounds predicted, confirmed; purr_entity last; } purr_far_edge;\n\n"
              "PURR_HELPER bool purr_at_edge(const purr_world *w, purr_entity e, const purr_far_bounds *box)\n{\n"
              "    purr_far_bounds inside = *box;\n");
    sb_printf(o, "    for (uint32_t k = 0; k < 3u; k++) {\n        inside.lo[k] += %.17g;\n        inside.hi[k] -= %.17g;\n    }\n"
                 "    return !purr_beyond(w, e, box) && purr_beyond(w, e, &inside);\n}\n\n", prog->predict_range / 10.0, prog->predict_range / 10.0);
    sb_put(o, "static __attribute__((noinline)) bool purr_row_waits(void *of, const purr_entity e)\n{\n"
              "    purr_far_edge *const edge = of;\n    const purr_world *const p = edge->p, *const q = edge->q;\n"
              "    if (edge->exact || purr_entity_is_null(e)) return false;\n"
              "    if (purr_entity_equal(edge->last, e)) return true; // Several of its values differ\n"
              "    if (!edge->made) {\n        edge->made = true;\n"
              "        edge->predicted = purr_far_bounds_of(p, edge->player);\n        edge->confirmed = purr_far_bounds_of(q, edge->player);\n    }\n"
              "    if (!purr_at_edge(p, e, &edge->predicted) || !purr_at_edge(q, e, &edge->confirmed)) return false;\n");
    if (filters_on(g)) sb_put(o, "    if (purr_filters_say(q, e, &edge->confirmed) >= 0) return false; // The edge isn't what has it predicted\n");
    sb_printf(o, "    double x[3] = {0}, y[3] = {0};\n    purr_far_where(p, e, x);\n    purr_far_where(q, e, y);\n"
                 "    if (!((x[0] - y[0]) * (x[0] - y[0]) + (x[1] - y[1]) * (x[1] - y[1]) + (x[2] - y[2]) * (x[2] - y[2]) <= %.17g)) return false;\n",
              prog->predict_range / WAITS_WITHIN * (prog->predict_range / WAITS_WITHIN));
    sb_put(o, "    const purr_location at = purr_entity_location(&p->entities, e), to = purr_entity_location(&q->entities, e);\n"
              "    if (at.archetype == PURR_ARCHETYPE_NONE || at.archetype != to.archetype) return false;\n");
    if (has_scenes(prog, false)) {
        sb_put(o, "    const purr_columns *const cols = purr_arches[at.archetype].columns;\n"
                  "    if (!purr_entity_equal(*(const purr_entity *)purr_table_get(purr_arch_table_c(p, at.archetype), cols, at.row, 1),\n"
                  "                           *(const purr_entity *)purr_table_get(purr_arch_table_c(q, to.archetype), cols, to.row, 1))) return false;\n");
    }
    for (int i = 0; i < prog->components.count; i++) {
        const decl *d = prog->components.items[i];
        if (d->is_local || d == prog->predict_far || !comp_sparse(g, i) || !comp_stored_count(g, i)) continue;
        sb_printf(o, "    if (purr_has_%s_at(p, at) != purr_has_%s_at(q, to)) return false;\n", type_cname(d), type_cname(d));
    }
    const decl *owner = prog->owner;
    if (owner && owner->index >= 0 && comp_stored_count(g, owner->index)) {
        const char *name = type_cname(owner), *player = field_cname(&owner->fields.items[0]);
        sb_printf(o, "    %s was, is;\n    if (purr_load_%s_at(p, at, &was) && purr_load_%s_at(q, to, &is)) {\n"
                     "        if (!purr_player_equal(was.%s, is.%s)) return false;\n    }\n",
                  name, name, name, player, player);
    }
    if (near_objects(g)) sb_put(o, "    if (!purr_near_held(p, q, at, to)) return false;\n");
    sb_put(o, "    edge->last = e;\n    return true;\n}\n\n");
}

// After a change of membership compare live rows by key. The placement
// of rows in memory and the free list belong to each world separately.
static void gen_same_live(gen *g, const client_codec *types)
{
    sb *o = &g->c;
    const int far = g->prog->predict_far->index;
    if (g->prog->archetypes.count > 0) {
        sb_printf(o, "static const uint8_t purr_live_special[%d] = {", g->prog->archetypes.count);
        for (int a = 0; a < g->prog->archetypes.count; a++) {
            bool spec = false;
            for (int ci = 0; !spec && !arch_local(g, a) && ci < g->prog->components.count; ci++) {
                if (ci == far || !arch_stores(g, a, ci)) continue;
                const decl *d = g->prog->components.items[ci];
                if (d->is_local || !comp_lanes(d)) continue;
                if (!comp_near_plain(d) || comp_sparse(g, ci)) spec = true;
            }
            sb_printf(o, "%s%u", a ? ", " : "", spec ? 1u : 0u);
        }
        sb_put(o, "};\n\n");
    }
    sb_put(o, "PURR_HELPER bool purr_same_row(const purr_world *p, const purr_world *q, const purr_entity_slot *s, const purr_entity_slot *t)\n{\n"
              "    const uint32_t a = s->archetype;\n"
              "    const purr_columns *cols = purr_arches[a].columns;\n"
              "    const purr_table *x = purr_arch_table_c(p, a), *y = purr_arch_table_c(q, a);\n");
    if (g->prog->archetypes.count > 0) {
        sb_put(o, "    if (!purr_live_special[a]) {\n"
                  "        const uint16_t far_c1 = purr_comp_col_purr_far[a];\n"
                  "        return purr_same_row_plain(x, y, cols, far_c1 != UINT16_MAX ? (uint32_t)(far_c1 - 1u) : UINT32_MAX, s->row, t->row);\n"
                  "    }\n");
    }
    sb_put(o, "    const uint32_t mask = (1u << cols->shift) - 1u, r = s->row & mask, z = t->row & mask;\n"
              "    purr_page *const *px = x->pages + (s->row >> cols->shift) * cols->count;\n"
              "    purr_page *const *py = y->pages + (t->row >> cols->shift) * cols->count;\n"
              "    for (uint32_t k = 1; k < cols->count; k++) {\n");
    // Components that cannot be compared raw lane-by-lane (non-plain layout, padding,
    // heap handles, native fields, or sparse presence with data lanes) go through
    // field-by-field comparison.
    for (int i = 0; i < g->prog->components.count; i++) {
        const decl *d = g->prog->components.items[i];
        if (i == far || d->is_local || !comp_lanes(d) || !comp_stored_count(g, i)) continue;
        if (comp_near_plain(d) && !comp_sparse(g, i)) continue;
        const char *name = type_cname(d);
        sb_printf(o, "        if (k == purr_comp_col_%s[a]) {\n"
                     "            %s u, v;\n"
                     "            const bool present = purr_load_%s_at(p, (purr_location){a, s->row}, &u);\n"
                     "            if (present != purr_load_%s_at(q, (purr_location){a, t->row}, &v)) return false;\n"
                     "            if (present) {\n", name, name, name, name);
        gen_near_same_value(g, types, d, "u", "v", "                ");
        sb_printf(o, "            }\n            k += %du;\n            continue;\n        }\n", comp_lanes(d) - 1);
    }
    sb_put(o, "        if (k + 1u == purr_comp_col_purr_far[a] || (r == z && px[k] == py[k])) continue;\n"
              "        const size_t n = cols->sizes[k];\n"
              "        const uint8_t *u = purr_page_data(px[k]), *v = purr_page_data(py[k]);\n"
              "        if (n == 4u ? memcmp(u + r * 4u, v + z * 4u, 4u) : memcmp(u + r * n, v + z * n, n)) return false;\n"
              "    }\n"
              "    return true;\n}\n\n");
    const bool waits = edge_waits(g);
    const char *edge_arg = waits ? ", purr_far_edge *edge" : "", *edge = waits ? ", edge" : "";
    const decl *owner = g->prog->owner;
    const bool owned = owner && owner->index >= 0 && comp_stored_count(g, owner->index);
    const bool owner_sparse = owned && comp_sparse(g, owner->index);
    const int owner_lanes = owned ? comp_lanes(owner) : 0;
    const bool cmd_escape = g->prog->command_types.count && !g->prog->owned_prediction && !g->prog->hierarchy[0];
    // A shard keeps a slot for a ghost that left. Each pass looks for live rows by key,
    // so a missing near row still fails on its live side. A release records a death.
    if (g->prog->archetypes.count > 0) {
        // Column by column. Where that finds a difference, row by row, as only what differs may wait at the edge.
        sb_printf(o, "PURR_HELPER bool purr_same_flush_pairs(const purr_world *p, const purr_world *q, uint32_t a,\n"
                     "                                       const purr_row_pair *pairs, uint32_t count%s)\n{\n"
                     "    if (!count) return true;\n"
                     "    const purr_table *const x = purr_arch_table_c(p, a), *const y = purr_arch_table_c(q, a);\n"
                     "    const purr_columns *const cols = purr_arches[a].columns;\n"
                     "    const uint16_t far_c1 = purr_comp_col_purr_far[a];\n"
                     "    const uint32_t far_col = far_c1 != UINT16_MAX ? (uint32_t)(far_c1 - 1u) : UINT32_MAX;\n", edge_arg);
        if (waits) {
            sb_put(o, "    if (purr_same_rows_plain(x, y, cols, far_col, pairs, count)) return true;\n"
                      "    for (uint32_t i = 0u; i < count; i++) {\n"
                      "        if (!purr_same_row_plain(x, y, cols, far_col, pairs[i].rx, pairs[i].ry)\n"
                      "            && !purr_row_waits(edge, *(const purr_entity *)purr_table_get(x, cols, pairs[i].rx, 0u))) return false;\n"
                      "    }\n"
                      "    return true;\n}\n\n");
        } else {
            sb_put(o, "    return purr_same_rows_plain(x, y, cols, far_col, pairs, count);\n}\n\n");
        }
    }
    sb_put(o, "static bool purr_same_live_p1(const purr_world *p, const purr_world *q, const purr_player_set *near,\n"
              "                              purr_player_id player, bool owner_changed, uint32_t i,\n"
              "                              const purr_entity_slot *s, const purr_entity_slot *t_same,\n"
              "                              uint32_t *out_q_slot, purr_row_pair *pair_buf, uint32_t *pair_arch, uint32_t *pair_n");
    sb_printf(o, "%s)\n{\n", edge_arg);
    sb_put(o, "    (void)near; (void)player; (void)owner_changed; (void)pair_buf; (void)pair_arch; (void)pair_n;\n"
              "    *out_q_slot = UINT32_MAX;\n");
    if (sharded(g)) sb_put(o, "    if (s->state == PURR_ENTITY_AWAY) return !purr_entity_died_here(&q->entities, s->entity);\n");
    else sb_put(o, "    if (s->state == PURR_ENTITY_AWAY) {\n"
              "        const purr_entity_slot *away = purr_entity_slot_of(&q->entities, i);\n"
              "        return away->state == PURR_ENTITY_AWAY && purr_entity_equal(away->entity, s->entity);\n"
              "    }\n");
    sb_put(o, "    if (s->state != PURR_ENTITY_ALIVE) return true;\n"
              "    const uint32_t a = s->archetype;\n"
              "    if (a >= PURR_ARCHETYPE_COUNT) return false;\n"
              "    if (purr_has_purr_far_at(p, (purr_location){a, s->row})) {\n");
    if (owned) {
        sb_printf(o, "        if (owner_changed || purr_comp_col_%s[a] != UINT16_MAX) {\n"
                     "            const purr_entity_slot *t = t_same;\n"
                     "            if (!t) {\n"
                     "                const uint32_t at = purr_entity_slot_hinted(&q->entities, s->entity, i);\n"
                     "                t = at != UINT32_MAX ? purr_entity_slot_of(&q->entities, at) : NULL;\n"
                     "            }\n"
                     "            %s of;\n"
                     "            if (t && purr_load_%s_at(q, (purr_location){t->archetype, t->row}, &of) && purr_player_equal(of.%s, player)%s) return false;\n"
                     "        }\n",
                  type_cname(owner), type_cname(owner), type_cname(owner), field_cname(&owner->fields.items[0]),
                  filters_on(g) ? " && !purr_filters_leave(q, s->entity, player)" : "");
    }
    sb_put(o, "        return true;\n    }\n"
              "    uint32_t at = i;\n"
              "    const purr_entity_slot *t = t_same;\n"
              "    if (!t) {\n"
              "        at = purr_entity_slot_hinted(&q->entities, s->entity, i);\n"
              "        t = at != UINT32_MAX ? purr_entity_slot_of(&q->entities, at) : NULL;\n"
              "    }\n"
              "    if (!t || t->archetype != a || t->snaps != s->snaps) return false;\n"
              "    *out_q_slot = at;\n");
    const char *const or_waits = waits ? " && !purr_row_waits(edge, s->entity)" : "";
    if (g->prog->archetypes.count > 0) {
        sb_printf(o, "    if (!purr_live_special[a]) {\n"
                     "        if (*pair_n && (*pair_arch != a || *pair_n == 256u)) {\n"
                     "            if (!purr_same_flush_pairs(p, q, *pair_arch, pair_buf, *pair_n%s)) return false;\n"
                     "            *pair_n = 0u;\n"
                     "        }\n"
                     "        *pair_arch = a;\n"
                     "        pair_buf[(*pair_n)++] = (purr_row_pair){s->row, t->row};\n"
                     "    } else if (!purr_same_row(p, q, s, t)%s) return false;\n", edge, or_waits);
    } else {
        sb_printf(o, "    if (!purr_same_row(p, q, s, t)%s) return false;\n", or_waits);
    }
    if (owned) {
        sb_printf(o, "    %s of;\n"
                     "    if (near && purr_load_%s_at(p, (purr_location){a, s->row}, &of)) {\n"
                     "        const int32_t who = purr_player_index(of.%s);\n"
                     "        if (who >= 0 && !purr_players_has(near, (uint32_t)who)) return false;\n    }\n",
                  type_cname(owner), type_cname(owner), field_cname(&owner->fields.items[0]));
    }
    sb_put(o, "    return true;\n}\n\n"
              "static bool purr_same_live_p2(const purr_world *p, const purr_world *q, purr_far_bounds *box, bool *box_ready,\n"
              "                              purr_player_id player, bool commanded, uint32_t i,\n"
              "                              const purr_entity_slot *s, const purr_entity_slot *t_same)\n{\n");
    if (sharded(g)) sb_put(o, "    if (s->state == PURR_ENTITY_AWAY) return !purr_entity_died_here(&p->entities, s->entity);\n");
    else sb_put(o, "    if (s->state == PURR_ENTITY_AWAY) {\n"
              "        const purr_entity_slot *away = purr_entity_slot_of(&p->entities, i);\n"
              "        return away->state == PURR_ENTITY_AWAY && purr_entity_equal(away->entity, s->entity);\n"
              "    }\n");
    sb_put(o, "    if (s->state != PURR_ENTITY_ALIVE) return true;\n"
              "    if (t_same) {\n"
              "        if (!commanded && s->archetype == t_same->archetype && s->entity.birth + 1u != q->purr_identity_clock) return true;\n"
              "        if (!purr_has_purr_far_at(p, (purr_location){t_same->archetype, t_same->row})) return true;\n"
              "        if (!*box_ready) { *box = purr_far_bounds_of(q, player); *box_ready = true; }\n"
              "        if (purr_beyond_slot(q, s, box)) return true;\n");
    if (cmd_escape) {
        sb_put(o, "        if (commanded && s->entity.birth + 1u != q->purr_identity_clock\n"
                  "            && s->archetype == t_same->archetype && s->snaps == t_same->snaps && purr_same_row(p, q, t_same, s)) return true;\n");
    }
    sb_put(o, "        return false;\n"
              "    }\n"
              "    if (!*box_ready) { *box = purr_far_bounds_of(q, player); *box_ready = true; }\n"
              "    if (purr_beyond_slot(q, s, box)) return true;\n"
              "    const uint32_t at = purr_entity_slot_hinted(&p->entities, s->entity, i);\n"
              "    if (at != UINT32_MAX) {\n"
              "        const purr_entity_slot *t = purr_entity_slot_of(&p->entities, at);\n"
              "        if (!commanded && s->archetype == t->archetype && s->entity.birth + 1u != q->purr_identity_clock) return true;\n"
              "        if (!purr_has_purr_far_at(p, (purr_location){t->archetype, t->row})) return true;\n");
    if (cmd_escape) {
        sb_put(o, "        // Walking past an unchanged far row doesn't make a command elsewhere a correction.\n"
                  "        if (commanded && s->entity.birth + 1u != q->purr_identity_clock\n"
                  "            && s->archetype == t->archetype && s->snaps == t->snaps && purr_same_row(p, q, t, s)) return true;\n");
    }
    sb_put(o, "    }\n    return false;\n}\n\n");
    // Fast purr_same_live: costs O(changed entity slots + births + dirty chunks + near rows).
    // Entity slot pages shared between p and q are skipped by pointer comparison; non-shared pages
    // skip identical 32-byte slots and run Pass 1/Pass 2 only on slots that changed. Plain moved-row
    // pairs are batched column-major via purr_same_rows_plain, and slots matched as near in p1 are
    // marked in p2_done so p2 skips redundant reverse lookups. Same-slot births at clock - 1 are
    // visited via purr_entities_born_begin (O(births)). Identical-slot rows' component data, Owner
    // rules and commanded checks run chunk-by-chunk over match archetypes, skipping shared pages
    // and all-far chunks in O(1).
    sb_printf(o, "static bool purr_same_live(const purr_world *p, const purr_world *q, const purr_player_set *near, purr_player_id player, bool commanded%s)\n{\n", edge_arg);
    sb_put(o, "    (void)near; (void)player;\n"
              "    if (p->entities.unplaced) return false;\n");
    if (g->prog->archetypes.count > 0) {
        sb_printf(o, "    static const int16_t purr_live_far_plan[%d] = {", g->prog->archetypes.count);
        for (int a = 0; a < g->prog->archetypes.count; a++) {
            const int pid = !arch_local(g, a) && arch_stores(g, a, g->prog->predict_far->index) ? rows_cache_far_plan(g, a) : -1;
            sb_printf(o, "%s%d", a ? ", " : "", pid);
        }
        sb_put(o, "};\n");
    }
    sb_put(o, "    bool owner_changed = false;\n");
    if (owned) {
        sb_printf(o, "    for (uint32_t ai = 0u; ai < PURR_MATCH_ARCHETYPES && !owner_changed; ai++) {\n"
                     "        const uint32_t a = purr_match_arches[ai];\n"
                     "        const uint16_t ocol = purr_comp_col_%s[a];\n"
                     "        if (ocol == UINT16_MAX) continue;\n"
                     "        const purr_table *const s = purr_arch_table_c(p, a), *const t = purr_arch_table_c(q, a);\n"
                     "        const purr_columns *const cols = purr_arches[a].columns;\n"
                     "        if (s->chunks != t->chunks || s->count != t->count) { owner_changed = true; break; }\n"
                     "        for (uint32_t c = 0u; c < s->chunks && !owner_changed; c++) {\n"
                     "            const size_t base = (size_t)c * cols->count;\n"
                     "            if (s->pages[base] != t->pages[base]) { owner_changed = true; break; }\n",
                  type_cname(owner));
        if (owner_sparse) sb_put(o, "            if (s->pages[base + ocol - 1u] != t->pages[base + ocol - 1u]) { owner_changed = true; break; }\n");
        sb_printf(o, "            for (uint32_t l = 0u; l < %du; l++) if (s->pages[base + ocol + l] != t->pages[base + ocol + l]) { owner_changed = true; break; }\n"
                     "        }\n    }\n", owner_lanes);
    }
    sb_put(o, "    purr_far_bounds box = {0};\n    bool box_ready = false;\n"
              "    purr_row_pair pair_buf[256];\n    uint32_t pair_arch = UINT32_MAX, pair_n = 0u;\n"
              "    uint64_t p2_done[128] = {0};\n    bool any_p2 = false;\n"
              "    const uint32_t p_used = purr_entity_slots_used(&p->entities), q_used = purr_entity_slots_used(&q->entities);\n"
              "    const uint32_t max_pg = p->entities.pages > q->entities.pages ? p->entities.pages : q->entities.pages;\n"
              "    for (uint32_t pg = 0u; pg < max_pg; pg++) {\n"
              "        const purr_page *const pp = pg < p->entities.pages ? p->entities.page[pg] : NULL;\n"
              "        const purr_page *const qp = pg < q->entities.pages ? q->entities.page[pg] : NULL;\n"
              "        const uint32_t base_i = pg << PURR_ENTITY_PAGE_SHIFT;\n"
              "        const uint32_t u_p = base_i < p_used ? (p_used - base_i < (1u << PURR_ENTITY_PAGE_SHIFT) ? p_used - base_i : (1u << PURR_ENTITY_PAGE_SHIFT)) : 0u;\n"
              "        const uint32_t u_q = base_i < q_used ? (q_used - base_i < (1u << PURR_ENTITY_PAGE_SHIFT) ? q_used - base_i : (1u << PURR_ENTITY_PAGE_SHIFT)) : 0u;\n"
              "        if (pp == qp && u_p == u_q) continue;\n"
              "        const purr_entity_slot *const sp = pp ? (const purr_entity_slot *)purr_page_data(pp) : NULL;\n"
              "        const purr_entity_slot *const sq = qp ? (const purr_entity_slot *)purr_page_data(qp) : NULL;\n"
              "        const uint32_t common = u_p < u_q ? u_p : u_q;\n"
              "        const uint32_t lim = u_p > u_q ? u_p : u_q;\n"
              "        for (uint32_t off = 0u; off < lim; off++) {\n"
              "            if (off < common && purr_entity_slot_same(&sp[off], &sq[off])) continue;\n"
              "            const uint32_t i = base_i + off;\n"
              "            const purr_entity_slot *const ps = off < u_p ? &sp[off] : NULL;\n"
              "            const purr_entity_slot *const qs = off < u_q ? &sq[off] : NULL;\n"
              "            const bool same_ent_slot = ps && qs && ps->state == PURR_ENTITY_ALIVE && qs->state == PURR_ENTITY_ALIVE && purr_entity_equal(ps->entity, qs->entity);\n"
              "            uint32_t q_slot = UINT32_MAX;\n"
              "            if (ps && !purr_same_live_p1(p, q, near, player, owner_changed, i, ps, same_ent_slot ? qs : NULL, &q_slot, pair_buf, &pair_arch, &pair_n");
    sb_printf(o, "%s)) return false;\n", edge);
    sb_put(o, "            if (q_slot < 8192u) p2_done[q_slot >> 6] |= UINT64_C(1) << (q_slot & 63u);\n"
              "            if (same_ent_slot) {\n"
              "                if (q_slot == UINT32_MAX && !purr_same_live_p2(p, q, &box, &box_ready, player, commanded, i, qs, ps)) return false;\n"
              "            } else if (qs && qs->state != PURR_ENTITY_FREE) {\n"
              "                any_p2 = true;\n"
              "            }\n"
              "        }\n    }\n");
    if (g->prog->archetypes.count > 0) {
        sb_printf(o, "    if (pair_n && !purr_same_flush_pairs(p, q, pair_arch, pair_buf, pair_n%s)) return false;\n", edge);
    }
    sb_put(o, "    if (any_p2) {\n"
              "        for (uint32_t pg = 0u; pg < max_pg; pg++) {\n"
              "            const purr_page *const pp = pg < p->entities.pages ? p->entities.page[pg] : NULL;\n"
              "            const purr_page *const qp = pg < q->entities.pages ? q->entities.page[pg] : NULL;\n"
              "            const uint32_t base_i = pg << PURR_ENTITY_PAGE_SHIFT;\n"
              "            const uint32_t u_p = base_i < p_used ? (p_used - base_i < (1u << PURR_ENTITY_PAGE_SHIFT) ? p_used - base_i : (1u << PURR_ENTITY_PAGE_SHIFT)) : 0u;\n"
              "            const uint32_t u_q = base_i < q_used ? (q_used - base_i < (1u << PURR_ENTITY_PAGE_SHIFT) ? q_used - base_i : (1u << PURR_ENTITY_PAGE_SHIFT)) : 0u;\n"
              "            if ((pp == qp && u_p == u_q) || !u_q) continue;\n"
              "            const purr_entity_slot *const sp = pp ? (const purr_entity_slot *)purr_page_data(pp) : NULL;\n"
              "            const purr_entity_slot *const sq = (const purr_entity_slot *)purr_page_data(qp);\n"
              "            const uint32_t common = u_p < u_q ? u_p : u_q;\n"
              "            for (uint32_t off = 0u; off < u_q; off++) {\n"
              "                if (off < common && purr_entity_slot_same(&sp[off], &sq[off])) continue;\n"
              "                const uint32_t i = base_i + off;\n"
              "                if (i < 8192u && (p2_done[i >> 6] >> (i & 63u) & 1u)) continue;\n"
              "                const purr_entity_slot *const qs = &sq[off];\n"
              "                if (qs->state == PURR_ENTITY_FREE) continue;\n"
              "                const purr_entity_slot *const ps = off < u_p ? &sp[off] : NULL;\n"
              "                if (ps && ps->state == PURR_ENTITY_ALIVE && qs->state == PURR_ENTITY_ALIVE && purr_entity_equal(ps->entity, qs->entity)) continue;\n"
              "                if (!purr_same_live_p2(p, q, &box, &box_ready, player, commanded, i, qs, NULL)) return false;\n"
              "            }\n"
              "        }\n    }\n"
              "    if (q->purr_identity_clock > 0u) {\n"
              "        purr_born_iter it;\n"
              "        purr_entities_born_begin(&it, &q->entities, q->purr_identity_clock - 1u);\n"
              "        for (uint32_t i = purr_entities_born_next(&it); i != UINT32_MAX; i = purr_entities_born_next(&it)) {\n"
              "            if (i < 8192u && (p2_done[i >> 6] >> (i & 63u) & 1u)) continue;\n"
              "            if (!purr_same_live_p2(p, q, &box, &box_ready, player, commanded, i, purr_entity_slot_of(&q->entities, i), NULL)) return false;\n"
              "        }\n    }\n");
    if (g->prog->hierarchy[0]) {
        sb_put(o, "    if (commanded) {\n"
                  "        for (uint32_t i = 0u; i < q_used; i++) {\n"
                  "            if (!purr_same_live_p2(p, q, &box, &box_ready, player, true, i, purr_entity_slot_of(&q->entities, i), NULL)) return false;\n"
                  "        }\n    }\n");
    }
    sb_put(o, "    uint16_t purr_near_buf[2048], purr_same_buf[2048];\n"
              "    for (uint32_t ai = 0u; ai < PURR_MATCH_ARCHETYPES; ai++) {\n"
              "        const uint32_t a = purr_match_arches[ai];\n"
              "        const purr_table *const s = purr_arch_table_c(p, a), *const t = purr_arch_table_c(q, a);\n"
              "        const uint32_t chunks = s->chunks < t->chunks ? s->chunks : t->chunks;\n"
              "        if (!chunks) continue;\n"
              "        const purr_columns *const cols = purr_arches[a].columns;\n"
              "        const uint16_t far_c1 = purr_comp_col_purr_far[a];\n"
              "        const uint32_t far_col = far_c1 != UINT16_MAX ? (uint32_t)(far_c1 - 1u) : UINT32_MAX;\n"
              "        const int16_t plan_id = purr_live_far_plan[a];\n"
              "        const bool special = purr_live_special[a] != 0u;\n");
    if (owned) sb_printf(o, "        const uint16_t ocol = purr_comp_col_%s[a];\n", type_cname(owner));
    sb_put(o, "        for (uint32_t c = 0u; c < chunks; c++) {\n"
              "            const uint32_t n = purr_table_rows(s, cols->shift, c), n2 = purr_table_rows(t, cols->shift, c);\n"
              "            const purr_entity *const ent = purr_table_column(s, cols, c, 0u);\n"
              "            const purr_entity *const ent2 = purr_table_column(t, cols, c, 0u);\n"
              "            const bool same_ent = ent == ent2 && n == n2;\n"
              "            const bool whole = purr_table_whole(s, c);\n"
              "            const uint8_t *const tags = far_col != UINT32_MAX ? purr_table_column(s, cols, c, far_col) : NULL;\n"
              "            const bool any_diff = special || purr_table_chunk_diff(s, t, cols, c, far_col);\n");
    if (owned) {
        sb_printf(o, "            bool owner_shared = true;\n"
                     "            if (ocol != UINT16_MAX) {\n"
                     "                const size_t base = (size_t)c * cols->count;\n"
                     "%s"
                     "                for (uint32_t l = 0u; owner_shared && l < %du; l++) owner_shared = s->pages[base + ocol + l] == t->pages[base + ocol + l];\n"
                     "                if (!same_ent || !owner_shared || n <= 64u) {\n"
                     "                    for (uint32_t r = 0u; r < n; r++) {\n"
                     "                        if (!whole && purr_row_gone(&ent[r])) continue;\n"
                     "                        if (!same_ent && (r >= n2 || !purr_entity_equal(ent[r], ent2[r]))) continue;\n"
                     "                        const uint32_t row = (c << cols->shift) + r;\n"
                     "                        %s of;\n"
                     "                        if (tags && tags[r]) {\n"
                     "                            if (purr_load_%s_at(q, (purr_location){a, row}, &of) && purr_player_equal(of.%s, player)%s) return false;\n"
                     "                        } else if (near && purr_load_%s_at(p, (purr_location){a, row}, &of)) {\n"
                     "                            const int32_t who = purr_player_index(of.%s);\n"
                     "                            if (who >= 0 && !purr_players_has(near, (uint32_t)who)) return false;\n"
                     "                        }\n"
                     "                    }\n"
                     "                }\n"
                     "            }\n"
                     "            const bool need_near_owner = ocol != UINT16_MAX && near != NULL && same_ent && owner_shared && n > 64u;\n",
                  owner_sparse ? "                owner_shared = s->pages[base + ocol - 1u] == t->pages[base + ocol - 1u];\n" : "",
                  owner_lanes, type_cname(owner), type_cname(owner), field_cname(&owner->fields.items[0]),
                  filters_on(g) ? " && !purr_filters_leave(q, ent[r], player)" : "", type_cname(owner), field_cname(&owner->fields.items[0]));
    } else {
        sb_put(o, "            const bool need_near_owner = false;\n");
    }
    if (g->prog->hierarchy[0] || g->prog->owned_prediction) {
        sb_put(o, "            const bool cmd_scan = false;\n");
    } else if (cmd_escape) {
        sb_put(o, "            const bool cmd_scan = commanded && tags != NULL && any_diff;\n");
    } else {
        sb_put(o, "            const bool cmd_scan = commanded && tags != NULL;\n");
    }
    sb_put(o, "            if (!any_diff && !need_near_owner && !cmd_scan) continue;\n"
              "            const uint16_t *near_idx = NULL;\n            uint32_t near_n = n;\n"
              "            if (tags) {\n");
    if (rows_cache_count(g)) {
        sb_put(o, "                if (plan_id >= 0) {\n"
                  "                    const purr_rows_chunk *const rc = purr_rows_cache_find(p->purr_rows_cache, (uint32_t)plan_id, a, s, cols, c, (const purr_rows_filter[]){{far_col, 0u}}, 1u);\n"
                  "                    if (rc) {\n"
                  "                        if (!rc->pass) { near_n = 0u; }\n"
                  "                        else if (rc->pass <= PURR_ROWS_CACHE_CAP) { near_idx = rc->selected; near_n = rc->pass; }\n"
                  "                    }\n"
                  "                }\n");
    } else {
        sb_put(o, "                (void)plan_id;\n");
    }
    sb_put(o, "                if (!near_idx && near_n && n <= 2048u) {\n"
              "                    near_n = purr_near_collect(ent, tags, n, whole, purr_near_buf, 2048u);\n"
              "                    if (near_n) near_idx = purr_near_buf;\n"
              "                }\n"
              "            }\n"
              "            if (near_n && (any_diff || need_near_owner)) {\n"
              "                bool filtered_ok = true;\n"
              "                if (!same_ent) {\n"
              "                    const uint32_t m = purr_near_filter_same_ent(ent, ent2, n2, tags, near_idx, near_n, whole, purr_same_buf, 2048u);\n"
              "                    if (m <= 2048u) { near_idx = purr_same_buf; near_n = m; }\n"
              "                    else filtered_ok = false;\n"
              "                }\n");
    if (owned) {
        sb_printf(o, "                if (need_near_owner && near_n) {\n"
                     "                    const uint32_t lim = near_idx ? near_n : n;\n"
                     "                    for (uint32_t k = 0u; k < lim; k++) {\n"
                     "                        const uint32_t r = near_idx ? (uint32_t)near_idx[k] : k;\n"
                     "                        if ((!whole && purr_row_gone(&ent[r])) || (!near_idx && tags && tags[r])) continue;\n"
                     "                        %s of;\n"
                     "                        if (purr_load_%s_at(p, (purr_location){a, (c << cols->shift) + r}, &of)) {\n"
                     "                            const int32_t who = purr_player_index(of.%s);\n"
                     "                            if (who >= 0 && !purr_players_has(near, (uint32_t)who)) return false;\n"
                     "                        }\n"
                     "                    }\n"
                     "                }\n",
                  type_cname(owner), type_cname(owner), field_cname(&owner->fields.items[0]));
    }
    sb_put(o, "                if (any_diff && near_n) {\n"
              "                    if (special || !filtered_ok) {\n"
              "                        const uint32_t lim = (filtered_ok && near_idx) ? near_n : n;\n"
              "                        for (uint32_t k = 0u; k < lim; k++) {\n"
              "                            const uint32_t r = (filtered_ok && near_idx) ? (uint32_t)near_idx[k] : k;\n"
              "                            if ((!whole && purr_row_gone(&ent[r])) || (!(filtered_ok && near_idx) && tags && tags[r])) continue; // (What's cached has holes)\n"
              "                            if (!same_ent && (r >= n2 || !purr_entity_equal(ent[r], ent2[r]))) continue;\n"
              "                            const purr_entity_slot st = {.archetype = a, .row = (c << cols->shift) + r};\n"
              "                            if (!purr_same_row(p, q, &st, &st)");
    sb_put(o, waits ? " && !purr_row_waits(edge, ent[r])" : "");
    sb_put(o, ") return false;\n"
              "                        }\n"
              "                    } else {\n"
              "                        const bool idx_whole = whole || near_idx == purr_near_buf || near_idx == purr_same_buf;\n"
              "                        const uint32_t seg_from[2] = {1u, far_col != UINT32_MAX ? far_col + 1u : cols->count};\n"
              "                        const uint32_t seg_to[2] = {far_col != UINT32_MAX ? far_col : cols->count, cols->count};\n"
              "                        for (uint32_t seg = 0u; seg < 2u; seg++) {\n"
              "                            if (seg_from[seg] < seg_to[seg] && !purr_near_same_range");
    sb_printf(o, "%s(s, t, cols, c, seg_from[seg], seg_to[seg] - seg_from[seg], ent, tags, near_idx, near_n, idx_whole%s)) return false;\n",
              waits ? "_but" : "", waits ? ", purr_row_waits, edge" : "");
    sb_put(o, "                        }\n"
              "                    }\n"
              "                }\n"
              "            }\n"
              "            if (cmd_scan) {\n"
              "                for (uint32_t r = 0u; r < n; r++) {\n"
              "                    if ((!whole && purr_row_gone(&ent[r])) || !tags[r]) continue;\n"
              "                    if (!same_ent && (r >= n2 || !purr_entity_equal(ent[r], ent2[r]))) continue;\n"
              "                    if (!box_ready) { box = purr_far_bounds_of(q, player); box_ready = true; }\n"
              "                    if (purr_beyond(q, ent[r], &box)) continue;\n");
    if (cmd_escape) {
        sb_put(o, "                    const purr_entity_slot st = {.archetype = a, .row = (c << cols->shift) + r};\n"
                  "                    if (purr_same_row(p, q, &st, &st)) continue;\n");
    }
    sb_put(o, "                    return false;\n                }\n            }\n"
              "        }\n    }\n    return true;\n}\n\n"
              "#ifdef PURR_TEST_SAME_LIVE\n"
              "bool purr_test_same_live_fast(const purr_world *p, const purr_world *q, const purr_player_set *near, purr_player_id player, bool commanded)\n"
              "{\n");
    const char *edge_here = waits ? "    purr_far_edge at = {.p = p, .q = q, .player = player}, *const edge = &at;\n" : "";
    sb_printf(o, "%s    return purr_same_live(p, q, near, player, commanded%s);\n}\n\n", edge_here, edge);
    sb_put(o, "bool purr_test_same_live_slow(const purr_world *p, const purr_world *q, const purr_player_set *near, purr_player_id player, bool commanded)\n"
              "{\n    (void)near;\n");
    sb_put(o, edge_here);
    sb_put(o, "    const purr_far_bounds box = purr_far_bounds_of(q, player);\n"
              "    for (uint32_t i = 0; i < purr_entity_slots_used(&p->entities); i++) {\n"
              "        const purr_entity_slot *s = purr_entity_slot_of(&p->entities, i);\n");
    if (sharded(g)) sb_put(o, "        if (s->state == PURR_ENTITY_AWAY && purr_entity_died_here(&q->entities, s->entity)) return false;\n");
    else sb_put(o, "        if (s->state == PURR_ENTITY_AWAY) {\n"
              "            const purr_entity_slot *away = purr_entity_slot_of(&q->entities, i);\n"
              "            if (away->state != PURR_ENTITY_AWAY || !purr_entity_equal(away->entity, s->entity)) return false;\n"
              "        }\n");
    sb_put(o, "        if (s->state != PURR_ENTITY_ALIVE) continue;\n"
              "        const uint32_t a = s->archetype;\n"
              "        if (a >= PURR_ARCHETYPE_COUNT) return false;\n"
              "        const uint32_t at = purr_entity_slot_hinted(&q->entities, s->entity, i);\n"
              "        const purr_entity_slot *t = purr_entity_slot_of(&q->entities, at);\n"
              "        if (purr_has_purr_far_at(p, (purr_location){a, s->row})) {\n");
    if (owned) {
        sb_printf(o, "            %s of;\n"
                     "            if (at != UINT32_MAX && purr_load_%s_at(q, (purr_location){t->archetype, t->row}, &of) && purr_player_equal(of.%s, player)%s) return false;\n",
                  type_cname(owner), type_cname(owner), field_cname(&owner->fields.items[0]),
                  filters_on(g) ? " && !purr_filters_leave(q, s->entity, player)" : "");
    }
    sb_put(o, "            continue;\n        }\n"
              "        if (at == UINT32_MAX || t->archetype != a || t->snaps != s->snaps) return false;\n");
    sb_printf(o, "        if (!purr_same_row(p, q, s, t)%s) return false;\n", waits ? " && !purr_row_waits(edge, s->entity)" : "");
    if (owned) {
        sb_printf(o, "        %s of;\n"
                     "        if (near && purr_load_%s_at(p, (purr_location){a, s->row}, &of)) {\n"
                     "            const int32_t who = purr_player_index(of.%s);\n"
                     "            if (who >= 0 && !purr_players_has(near, (uint32_t)who)) return false;\n        }\n",
                  type_cname(owner), type_cname(owner), field_cname(&owner->fields.items[0]));
    }
    sb_put(o, "    }\n"
              "    for (uint32_t i = 0; i < purr_entity_slots_used(&q->entities); i++) {\n"
              "        const purr_entity_slot *s = purr_entity_slot_of(&q->entities, i);\n");
    if (sharded(g)) sb_put(o, "        if (s->state == PURR_ENTITY_AWAY && purr_entity_died_here(&p->entities, s->entity)) return false;\n");
    else sb_put(o, "        if (s->state == PURR_ENTITY_AWAY) {\n"
              "            const purr_entity_slot *away = purr_entity_slot_of(&p->entities, i);\n"
              "            if (away->state != PURR_ENTITY_AWAY || !purr_entity_equal(away->entity, s->entity)) return false;\n"
              "        }\n");
    sb_put(o, "        if (s->state != PURR_ENTITY_ALIVE) continue;\n"
              "        const uint32_t at = purr_entity_slot_hinted(&p->entities, s->entity, i);\n"
              "        if (at != UINT32_MAX) {\n"
              "            const purr_entity_slot *t = purr_entity_slot_of(&p->entities, at);\n"
              "            if (!commanded && s->archetype == t->archetype && s->entity.birth + 1u != q->purr_identity_clock) continue;\n"
              "            if (!purr_has_purr_far_at(p, (purr_location){t->archetype, t->row})) continue;\n"
              "        }\n"
              "        if (purr_beyond(q, s->entity, &box)) continue;\n");
    if (cmd_escape) {
        sb_put(o, "        if (commanded && at != UINT32_MAX && s->entity.birth + 1u != q->purr_identity_clock) {\n"
                  "            const purr_entity_slot *t = purr_entity_slot_of(&p->entities, at);\n"
                  "            if (s->archetype == t->archetype && s->snaps == t->snaps && purr_same_row(p, q, t, s)) continue;\n"
                  "        }\n");
    }
    sb_put(o, "        return false;\n    }\n    return true;\n}\n#endif\n\n");
}

// purr_game_near_carry(later, predicted, confirmed): a singleton no code of a kept tick used isn't compared by near_same,
// so the ticks after it have its old value. They take the confirmed one, up to the first that used it, which has to run
// again: a shot fired there would add to a score of a quarter of a second ago.
static bool carries_singletons(gen *g)
{
    if (carries_shard(g)) return true;
    for (int i = 0; predicts_near(g) && i < g->prog->singletons.count; i++) {
        if (prediction_singleton_varies(g, g->prog->singletons.items[i])) return true;
    }
    return false;
}

// A handover can turn a far ghost into a near row without changing its slot.
static void gen_near_shard(gen *g, const client_codec *types)
{
    const decl *d = g->prog->shard_state;
    sb *o = &g->c;
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (!str_eq_c(f->name, "outbox") && !str_eq_c(f->name, "heard")) continue;
        const char *name = field_cname(f);
        sb_printf(o, "static bool purr_same_%s(const purr_world *p, const purr_world *q)\n{\n"
                     "    return purr_near_value%d(p, q, &p->purr_shard_state.%s, &q->purr_shard_state.%s);\n}\n\n",
                  name, client_codec_id(types, f->type), name, name);
    }
    sb_put(o, "typedef struct { const purr_world *other, *q; purr_far_bounds box; bool near; } purr_moved_rows;\n\n"
              "static void purr_moved_row(void *context, purr_entity e, int32_t source)\n{\n"
              "    (void)source;\n    purr_moved_rows *m = context;\n"
              "    if (!m->near && purr_entity_alive(&m->other->entities, e) && !purr_has_purr_ghost(m->other, e)\n"
              "        && !purr_beyond(m->q, e, &m->box)) m->near = true;\n}\n\n"
              "static bool purr_near_shard(const purr_world *p, const purr_world *q, purr_player_id player)\n{\n"
              "    const purr_shard_state *a = &p->purr_shard_state, *b = &q->purr_shard_state;\n"
              "    if (a->moves == b->moves) {\n"
              "        if (a->sent != b->sent || !purr_same_heard(p, q)) return false;\n"
              "    } else {\n"
              "        if (a->moves > b->moves) return false;\n"
              "        purr_moved_rows m = {q, q, purr_far_bounds_of(q, player), false};\n"
              "        purr_shard_held(p, purr_moved_row, &m);\n"
              "        m.other = p;\n        purr_shard_held(q, purr_moved_row, &m);\n"
              "        if (m.near) return false;\n    }\n"
              "    if (a->acked == b->acked && a->sent == b->sent) return purr_same_outbox(p, q);\n"
              "    if (a->acked > b->acked || a->sent > b->sent) return false;\n"
              "    purr_heaps *match = purr_world_heaps[PURR_IN_MATCH], *local = purr_world_heaps[PURR_IN_LOCAL];\n"
              "    uint32_t n, k;\n    uint8_t *x = purr_shard_outbox(p, &n), *y = purr_shard_outbox(q, &k);\n"
              "    purr_text_use(match, local);\n"
              "    const bool same = purr_shard_same_outbox((purr_reader){x, n, 0, false}, (purr_reader){y, k, 0, false},\n"
              "                                              (uint32_t)a->sent, (uint32_t)b->sent, (uint32_t)b->acked);\n"
              "    free(x);\n    free(y);\n    return same;\n}\n\n");
}

static void gen_near_carry(gen *g, const client_codec *types)
{
    if (!carries_singletons(g)) return;
    const program *prog = g->prog;
    sb *o = &g->c;
    bool heap = false;
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (!prediction_singleton_varies(g, d)) continue;
        const char *name = type_cname(d);
        heap |= decl_has_text(d);
        sb_printf(o, "PURR_HELPER bool purr_uses_%s(const purr_world *p)\n{\n    return ", name);
        gen_prediction_singleton_users(g, d, false);
        sb_printf(o, ";\n}\n\nPURR_HELPER bool purr_near_same_%s(const purr_world *p, const purr_world *q)\n{\n", name);
        char a[256], b[256];
        snprintf(a, sizeof a, "p->%s", name);
        snprintf(b, sizeof b, "q->%s", name);
        const size_t before = o->len;
        gen_near_same_fields(g, types, d, a, b, "    ", NEAR_VALUES); // (Its objects are the same, or no predicted tick ever uses them)
        sb_put(o, o->len == before ? "    (void)p; (void)q;\n    return true;\n}\n\n" : "    return true;\n}\n\n");
    }
    sb_put(o, "static bool purr_game_near_carry(void *later_world, const void *predicted_world, const void *confirmed_world)\n{\n"
              "    purr_world *w = later_world;\n    const purr_world *p = predicted_world, *q = confirmed_world;\n");
    if (carries_shard(g)) {
        // A later message might have used a number the server gave another. Never renumber it.
        sb_put(o, "    const purr_shard_state *a = &p->purr_shard_state, *b = &q->purr_shard_state;\n"
                  "    if (a->moves == b->moves && a->acked != b->acked) {\n"
                  "        purr_heaps *match = purr_world_heaps[PURR_IN_MATCH];\n"
                  "        purr_world_heaps[PURR_IN_MATCH] = &w->heap;\n");
        sb_printf(o, "        purr_shard_%s(w, (uint32_t)b->acked);\n", shard_tells_any(prog) ? "trim" : "acknowledged");
        sb_put(o, "        purr_world_heaps[PURR_IN_MATCH] = match;\n"
                  "    } else if (a->moves != b->moves) {\n"
                  "        purr_shard_state *s = &w->purr_shard_state;\n"
                  "        if (s->sent != a->sent || s->moves != a->moves || !purr_same_heard(p, w) || !purr_same_outbox(p, w)) return false;\n"
                  "        purr_heaps *match = purr_world_heaps[PURR_IN_MATCH], *verified = purr_world_heaps[PURR_IN_VERIFIED];\n"
                  "        purr_world_heaps[PURR_IN_MATCH] = &w->heap;\n"
                  "        purr_world_heaps[PURR_IN_VERIFIED] = (purr_heaps *)(uintptr_t)&q->heap;\n"
                  "        purr_list_set(&s->heard, (purr_list){purr_confirmed(b->heard.at)}, sizeof(purr_shard_word), PURR_IN_MATCH);\n"
                  "        purr_list_set(&s->outbox, (purr_list){purr_confirmed(b->outbox.at)}, 1, PURR_IN_MATCH);\n"
                  "        purr_world_heaps[PURR_IN_MATCH] = match;\n        purr_world_heaps[PURR_IN_VERIFIED] = verified;\n"
                  "        s->sent = b->sent;\n        s->acked = b->acked;\n        s->moves = b->moves;\n    }\n");
    }
    if (heap) sb_put(o, "    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH], *const verified = purr_world_heaps[PURR_IN_VERIFIED];\n");
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (!prediction_singleton_varies(g, d)) continue;
        const char *name = type_cname(d);
        sb_printf(o, "    if (!purr_uses_%s(p) && !purr_near_same_%s(p, q)) {\n        if (purr_uses_%s(w)) return false;\n", name, name, name);
        if (decl_has_text(d)) {
            sb_printf(o, "        purr_world_heaps[PURR_IN_MATCH] = &w->heap;\n"
                         "        purr_world_heaps[PURR_IN_VERIFIED] = (purr_heaps *)(uintptr_t)&q->heap;\n"
                         "        %s v = q->%s;\n", name, name);
            gen_confirmed_copy(o, d, "v", "        ");
            gen_near_keep_objects(o, d, name);
            sb_printf(o, "        purr_assign_%s(&w->%s, v, %s);\n"
                         "        purr_world_heaps[PURR_IN_MATCH] = match;\n        purr_world_heaps[PURR_IN_VERIFIED] = verified;\n", name, name, decl_where(d));
        } else if (decl_has_shared(d)) {
            sb_printf(o, "        %s v = q->%s;\n", name, name);
            gen_near_keep_objects(o, d, name);
            sb_printf(o, "        w->%s = v;\n", name);
        } else sb_printf(o, "        w->%s = q->%s;\n", name, name);
        sb_put(o, "    }\n");
    }
    sb_put(o, "    return true;\n}\n\n");
}

// purr_game_near_same(predicted, confirmed): whether the confirmed world is the
// predicted one of the same tick but for its far rows.
// Pages both share from the world before
// are the same without a look; the rest is compared, rows that are far in the
// predicted world left out but for who owns them: one given to this player is near from then on. What differs at the edge of
// the range waits (purr_row_waits). Command receipts are
// transport bookkeeping. What a command did, like what any other code did, counts, and so does something near owned by a
// player not in `near`: what they press counts from now on.
static void gen_near_input_same(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    if (!prog->input) return;
    sb_printf(o, "// Two inputs of a player, but for what no code of the match reads of them: that the predicted ticks are given\n"
                 "// (purr_game.give_unread), so that a player who only looks about has none of them run again.\n"
                 "PURR_HELPER bool purr_near_input_same(const %s *was, const %s *is)\n{\n"
                 "    if (memcmp(was, is, sizeof *is) == 0) return true;\n",
              type_cname(prog->input), type_cname(prog->input));
    if (camera_unread(prog)) {
        const char *camera = camera_field(prog->input, "purrCamera");
        sb_printf(o, "    %s given;\n    memcpy(&given, was, sizeof given);\n", type_cname(prog->input));
        for (size_t i = 0; i < sizeof camera_parts / sizeof camera_parts[0]; i++) {
            if (prog->camera_goes_by & camera_parts[i].part) continue;
            const char *part = camera_field(prog->camera_sent, camera_parts[i].name);
            sb_printf(o, "    given.%s.%s = is->%s.%s;\n", camera, part, camera, part);
        }
        sb_put(o, "    return memcmp(&given, is, sizeof given) == 0;\n}\n\n");
    } else sb_put(o, "    return false;\n}\n\n");
}

typedef struct near_range_item { uint16_t first, count; } near_range_item;
typedef struct near_arch_item {
    int16_t plan_id;
    uint32_t range_first, tag_first, spec_first;
    uint16_t range_count, tag_count, spec_count;
    uint8_t flags; // bit 0: has_text, bit 1: has_scene
} near_arch_item;

// purr_near_links(p, q, player): whether who is under whom came out the same for what is predicted
static void gen_near_links(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const bool walked = prog->children_asked[0] || prog->under_asked[0]; // The match reads what is under something
    const int nodes = prog->hierarchy[0]->fields.items[0].type.decl->index;
    sb_printf(o, "PURR_HELPER bool purr_near_one(const purr_world *p, const purr_entity e)\n{\n"
                 "    return purr_entity_alive(&p->entities, e) && !purr_has_purr_far(p, e);\n}\n\n"
                 "// Each thing that's predicted must be under the same, in the same order where that can be seen. What isn't may be\n"
                 "// under what it was when the predicted ticks began, as old as all it has: but not under something predicted, where\n"
                 "// it is predicted too from then on, or where what is predicted would find it\n"
                 "PURR_HELPER bool purr_near_links(const purr_world *p, const purr_world *q, const purr_player_id player)\n{\n"
                 "    if (!p->purr_hierarchy.nodes.entries.at && !q->purr_hierarchy.nodes.entries.at) return true;\n"
                 "    purr_list_view a = purr_far_nodes(p), b = purr_far_nodes(q);\n"
                 "    purr_far_bounds box = {0};\n    bool boxed = false;\n"
                 "    for (uint32_t i = 0; i < a.count || i < b.count; i++) {\n"
                 "        const uint32_t run = purr_list_view_shared(&a, &b, i, sizeof(purr_map%d_entry));\n"
                 "        if (run) { i += run - 1u; continue; }\n"
                 "        const purr_map%d_entry *const of[2] = {purr_list_view_at(&a, i, sizeof **of), purr_list_view_at(&b, i, sizeof **of)};\n"
                 "        const bool same = of[0] && of[1] && !memcmp(of[0], of[1], sizeof **of);\n"
                 "        for (uint32_t k = same; k < 2u; k++) {\n"
                 "            if (!purr_map_live(of[k]) || (same && !purr_near_one(p, of[k]->value.parent))) continue;\n"
                 "            const purr_entity e = of[k]->key;\n"
                 "            const purr_hierarchy_node x = purr_far_node(p, e), y = purr_far_node(q, e);\n"
                 "            if (purr_near_one(p, e)) {\n"
                 "                if (!purr_entity_equal(x.parent, y.parent)) return false;\n",
              nodes, nodes);
    sb_put(o, walked ? "                if (!purr_entity_equal(x.first, y.first) || !purr_far_beside(&x, &y)) return false;\n"
                     : "                if (!purr_far_beside(&x, &y) && purr_near_one(p, x.parent)) return false; // What ends with its parent ends in order\n");
    sb_put(o, "                continue;\n            }\n"
              "            if (!purr_near_one(p, x.parent) && !purr_near_one(p, y.parent)) continue;\n");
    if (walked) sb_put(o, "            if (!purr_entity_equal(x.parent, y.parent) || !purr_far_beside(&x, &y)) return false;\n");
    sb_put(o, "            if (!boxed) { box = purr_far_bounds_of(q, player); boxed = true; }\n"
              "            if (purr_entity_alive(&q->entities, e) && !purr_beyond(q, e, &box)) return false;\n"
              "        }\n    }\n    return true;\n}\n\n");
}

// purr_near_parts(p, q, player): that nothing the predicted ticks left out is part of something by now that has it predicted
static void gen_near_parts(gen *g)
{
    sb_put(&g->c, "PURR_HELPER bool purr_near_parts(const purr_world *p, const purr_world *q, const purr_player_id player)\n{\n"
                  "    const purr_far_bounds box = purr_far_bounds_of(q, player);\n"
                  "    purr_far_moves at = {0};\n"
                  "    for (purr_entity e; !purr_entity_is_null(e = purr_far_moved(q, p, &at));) {\n"
                  "        if (purr_has_purr_far(p, e) && !purr_beyond(q, e, &box)) return false;\n"
                  "    }\n    return true;\n}\n\n");
}

// Whether the game says when what's left out is as confirmed (purr_game.near_whole). A shard's ghosts come as the others
// send them, and predicted ticks are given the ones since as they run again
static bool near_wholes(const gen *g)
{
    return predicts_near(g) && !sharded(g);
}

static void gen_near_same_prelude(gen *g, const client_codec *types, const bool stored_far, const bool waits)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const char *edge = waits ? ", &edge" : "";
    sb_put(o, "    (void)near; (void)player;\n"
              "    const purr_world *p = predicted_world, *q = confirmed_world;\n");
    if (waits) sb_printf(o, "    purr_far_edge edge = {.p = p, .q = q, .player = player%s};\n    (void)edge;\n", near_wholes(g) ? ", .exact = exact" : "");
    if (filters_on(g)) sb_put(o, "    if (purr_filters_turned(p, q, player)) return false;\n");
    if (stored_far && far_parts(g)) sb_put(o, "    if (!purr_near_parts(p, q, player)) return false;\n");
    if (prog->input) { // What a player with nothing near presses changes nothing near
        sb_put(o, "    for (uint32_t i = 0; i <= PURR_SERVER_INPUT; i++) {\n"
                  "        if (near && i < PURR_GAME_PLAYERS && !purr_players_has(near, i)) continue;\n"
                  "        if (!purr_near_input_same(&p->inputs[i], &q->inputs[i]) || !purr_near_input_same(&p->previous_inputs[i], &q->previous_inputs[i])) return false;\n    }\n");
    }
    sb_put(o, "    if (p->purr_identity_clock != q->purr_identity_clock) return false;\n    if (memcmp(p->purr_lifecycle_occurrences, q->purr_lifecycle_occurrences, sizeof p->purr_lifecycle_occurrences) != 0) return false;\n"
              "    if (memcmp(&p->purr_main_occurrence, &q->purr_main_occurrence, sizeof p->purr_main_occurrence) != 0) return false;\n");
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (d->is_local || (d->builtin && str_eq_c(d->name, "purr_command_state"))) continue;
        if (d == prog->shard_state && stored_far) sb_put(o, "    if (!purr_near_shard(p, q, player)) return false;\n");
        if (d == prog->hierarchy[0] && stored_far) {
            sb_put(o, "    if (!purr_near_links(p, q, player)) return false;\n");
            continue;
        }
        // Parents are of the entities, like what they are made of: what is near may have another though no code near reads it
        const bool selected = d != prog->visibility_state && d != prog->time && d != prog->shard_state && d != prog->hierarchy[0];
        char a[256], b[256];
        snprintf(a, sizeof a, "p->%s", type_cname(d));
        snprintf(b, sizeof b, "q->%s", type_cname(d));
        const bool held = selected && decl_has_shared(d);
        // Another world's objects can't be handed to the ticks after this one (purr_near_carry), whoever else has them: one
        // that has others counts though nothing near used it, as long as anything near ever can
        if (held && !prediction_singleton_idle(g, d)) gen_near_same_fields(g, types, d, a, b, "    ", NEAR_OBJECTS);
        if (selected) gen_prediction_singleton_guard(g, d);
        gen_near_same_fields(g, types, d, a, b, "    ", held ? NEAR_VALUES : NEAR_ALL);
        if (selected) sb_put(o, "    }\n");
    }
    sb_put(o, "    if (purr_queue_hash(PURR_HASH_START, &p->commands) != purr_queue_hash(PURR_HASH_START, &q->commands)) return false;\n");
    if (match_waits(g)) sb_printf(o, "    if (!purr_near_tasks_match(p, q%s)) return false;\n", edge);
    if (match_waits(g) && sharded(g)) sb_put(o, "    if (p->purr_task_order != q->purr_task_order) return false;\n");
    if (stored_far) {
        if (far_goes_any(g)) sb_put(o, "    if (!purr_near_named(p, q, player)) return false;\n");
        sb_put(o, "    if (p->entities.unkeyed_next != q->entities.unkeyed_next) return false;\n");
        if (prog->command_types.count) {
            sb_printf(o, "    // A command can bring an old far row into the prediction set.\n"
                         "    if (memcmp(&p->purr_command_state, &q->purr_command_state, sizeof p->purr_command_state))\n"
                         "        return purr_same_live(p, q, near, player, true%s);\n", edge);
        }
        sb_printf(o, "    // Even identical keys can mean a predicted far birth and a confirmed near one.\n"
                     "    if (q->entities.key_clock + 1u == q->purr_identity_clock) return purr_same_live(p, q, near, player, false%s);\n", edge);
    }
    sb_printf(o, "    if (purr_entities_hash(PURR_HASH_START, &p->entities) != purr_entities_hash(PURR_HASH_START, &q->entities)) return %s%s%s;\n",
              stored_far ? "purr_same_live(p, q, near, player, false" : "false", stored_far ? edge : "", stored_far ? ")" : "");
}

// Table-driven comparison body: one loop over PURR_MATCH_ARCHETYPES, with plain column runs,
// sparse tag columns, and per-component comparators described as compact static data.
static void gen_near_same_arches_table(gen *g, const bool stored_far, const bool waits)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const int match_n = arch_side_count(g, false);
    if (!match_n) return;
    const int far = prog->predict_far->index;
    const int owner = prog->owner ? prog->owner->index : -1;
    const char *edge = waits ? ", &edge" : "";
    bool owner_stored_match = false;
    if (owner >= 0) {
        const decl *od = prog->components.items[owner];
        if (!od->is_local && comp_lanes(od) > 0) {
            for (int a = 0; a < prog->archetypes.count && !owner_stored_match; a++)
                owner_stored_match = !arch_local(g, a) && arch_stores(g, a, owner);
        }
    }
    VEC(near_range_item) ranges = {0};
    VEC(uint16_t) tag_cols = {0};
    VEC(uint16_t) spec_ids = {0};
    VEC(int) spec_comps = {0};
    int *comp_to_spec = arena_alloc((size_t)(prog->components.count + 1) * sizeof *comp_to_spec);
    for (int k = 0; k < prog->components.count; k++) comp_to_spec[k] = -1;
    near_arch_item *arches = arena_alloc((size_t)match_n * sizeof *arches);
    bool any_scene = false;
    int ai = 0;
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        const bool tagged = arch_stores(g, a, far);
        const int plan_id = tagged ? rows_cache_far_plan(g, a) : -1;
        bool arch_has_text = false;
        for (int k = 0; k < prog->components.count; k++) {
            if (k == far || !arch_stores(g, a, k)) continue;
            const decl *d = prog->components.items[k];
            if (!d->is_local && decl_needs_own(d)) { arch_has_text = true; break; }
        }
        const bool has_scene = arch_scene_column(g, a);
        any_scene |= has_scene;
        near_arch_item item = {
            .plan_id = (int16_t)plan_id,
            .range_first = (uint32_t)ranges.count,
            .tag_first = (uint32_t)tag_cols.count,
            .spec_first = (uint32_t)spec_ids.count,
            .flags = (uint8_t)((arch_has_text ? 1u : 0u) | (has_scene ? 2u : 0u)),
        };
        int run_first = -1, run_count = 0;
        for (int k = 0; k <= prog->components.count; k++) {
            bool is_plain = false;
            int col_start = -1, col_len = 0;
            if (k < prog->components.count && k != far && k != owner && arch_stores(g, a, k)) {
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
                near_range_item rg = {(uint16_t)run_first, (uint16_t)run_count};
                vec_push(ranges, rg);
                run_first = -1;
                run_count = 0;
            }
            if (is_plain) {
                run_first = col_start;
                run_count = col_len;
            }
        }
        item.range_count = (uint16_t)((uint32_t)ranges.count - item.range_first);
        for (int k = 0; k < prog->components.count; k++) {
            if (k == far || k == owner || !arch_stores(g, a, k)) continue;
            const decl *d = prog->components.items[k];
            if (d->is_local) continue;
            const bool sparse = comp_sparse(g, k);
            if (!sparse && comp_near_plain(d)) continue;
            const int lanes = d->fields.count ? comp_lanes(d) : 0;
            if (lanes > 0) {
                if (comp_to_spec[k] < 0) {
                    comp_to_spec[k] = spec_comps.count;
                    vec_push(spec_comps, k);
                }
                const uint16_t sid = (uint16_t)comp_to_spec[k];
                vec_push(spec_ids, sid);
            } else if (sparse) {
                const uint16_t tcol = (uint16_t)arch_presence(g, a, k);
                vec_push(tag_cols, tcol);
            }
        }
        item.tag_count = (uint16_t)((uint32_t)tag_cols.count - item.tag_first);
        item.spec_count = (uint16_t)((uint32_t)spec_ids.count - item.spec_first);
        arches[ai++] = item;
    }
    sb_put(o, "    typedef struct { int16_t plan_id; uint32_t range_first, tag_first, spec_first; uint16_t range_count, tag_count, spec_count; uint8_t flags; } purr_near_arch;\n"
              "    static const purr_near_arch purr_near_arches[PURR_MATCH_ARCHETYPES] = {\n");
    for (int i = 0; i < match_n; i++) {
        const near_arch_item *it = &arches[i];
        sb_printf(o, "%s{%d, %uu, %uu, %uu, %uu, %uu, %uu, %uu},%s",
                  i % 4 ? " " : "        ", it->plan_id, it->range_first, it->tag_first, it->spec_first,
                  it->range_count, it->tag_count, it->spec_count, it->flags, i % 4 == 3 ? "\n" : "");
    }
    sb_put(o, "\n    };\n");
    if (ranges.count) {
        sb_put(o, "    typedef struct { uint16_t first, count; } purr_near_range;\n"
                  "    static const purr_near_range purr_near_ranges[] = {\n");
        for (int i = 0; i < ranges.count; i++) {
            sb_printf(o, "%s{%uu, %uu},%s", i % 12 ? " " : "        ", ranges.items[i].first, ranges.items[i].count, i % 12 == 11 ? "\n" : "");
        }
        sb_put(o, "\n    };\n");
    }
    if (tag_cols.count) {
        sb_put(o, "    static const uint16_t purr_near_tags[] = {\n");
        for (int i = 0; i < tag_cols.count; i++) {
            sb_printf(o, "%s%uu,%s", i % 16 ? " " : "        ", tag_cols.items[i], i % 16 == 15 ? "\n" : "");
        }
        sb_put(o, "\n    };\n");
    }
    if (spec_ids.count) {
        sb_put(o, "    static const uint16_t purr_near_specs[] = {\n");
        for (int i = 0; i < spec_ids.count; i++) {
            sb_printf(o, "%s%uu,%s", i % 16 ? " " : "        ", spec_ids.items[i], i % 16 == 15 ? "\n" : "");
        }
        sb_put(o, "\n    };\n");
    }
    if (stored_far) sb_put(o, "    uint16_t purr_near_buf[2048];\n    (void)purr_near_buf;\n");
    sb_put(o, "    for (uint32_t ai = 0u; ai < PURR_MATCH_ARCHETYPES; ai++) {\n"
              "        const uint32_t a = purr_match_arches[ai];\n"
              "        const purr_table *const s = purr_arch_table_c(p, a), *const t = purr_arch_table_c(q, a);\n"
              "        if (s->chunks != t->chunks) return false;\n"
              "        if (!s->chunks) continue;\n"
              "        const purr_columns *const cols = purr_arches[a].columns;\n"
              "        const uint8_t shift = purr_arches[a].shift;\n"
              "        const purr_near_arch *const ad = &purr_near_arches[ai];\n        (void)ad;\n");
    if (stored_far) {
        sb_put(o, "        const uint16_t far_c1 = purr_comp_col_purr_far[a];\n"
                  "        const uint32_t far_col = far_c1 != UINT16_MAX ? (uint32_t)(far_c1 - 1u) : UINT32_MAX;\n");
    }
    if (owner_stored_match) {
        sb_printf(o, "        const uint16_t owner_col = purr_comp_col_%s[a];\n", type_cname(prog->components.items[owner]));
    }
    sb_put(o, "        for (uint32_t c = 0u; c < s->chunks; c++) {\n"
              "            const uint32_t n = purr_table_rows(s, shift, c);\n"
              "            if (n != purr_table_rows(t, shift, c)) return false;\n"
              "            const purr_entity *const ent = purr_table_column(s, cols, c, 0u);\n"
              "            const purr_entity *const ent2 = purr_table_column(t, cols, c, 0u);\n"
              "            if (ent != ent2 && memcmp(ent, ent2, (size_t)n * sizeof *ent) != 0) return false;\n"
              "            const bool whole = purr_table_whole(s, c);\n            (void)whole;\n");
    if (owner_stored_match) {
        const decl *od = prog->components.items[owner];
        const bool osparse = comp_sparse(g, owner);
        const int olanes = comp_lanes(od);
        sb_put(o, "            if (owner_col != UINT16_MAX) {\n");
        if (osparse) {
            sb_put(o, "                const uint8_t *const here = purr_table_column(s, cols, c, (uint32_t)owner_col - 1u);\n"
                      "                const uint8_t *const there = purr_table_column(t, cols, c, (uint32_t)owner_col - 1u);\n");
        }
        sb_printf(o, "                const uint8_t *x[%d], *y[%d];\n"
                     "                bool shared = %s;\n"
                     "                for (uint32_t l = 0u; l < %du; l++) {\n"
                     "                    x[l] = purr_table_column(s, cols, c, (uint32_t)owner_col + l);\n"
                     "                    y[l] = purr_table_column(t, cols, c, (uint32_t)owner_col + l);\n"
                     "                    shared &= x[l] == y[l];\n                }\n"
                     "                if (!shared) {\n",
                  olanes, olanes, osparse ? "here == there" : "true", olanes);
        if (stored_far) {
            sb_put(o, "                    const uint8_t *const otags = far_col != UINT32_MAX ? purr_table_column(s, cols, c, far_col) : NULL;\n");
        }
        sb_printf(o, "                    if (!purr_near_same_rows_%s(p, q, x, y, ent, %s, %s, %s, n, near, player)) return false;\n"
                     "                }\n            }\n",
                  type_cname(od), stored_far ? "otags" : "NULL", osparse ? "here" : "NULL", osparse ? "there" : "NULL");
    }
    if (stored_far) {
        sb_put(o, "            const uint8_t *const tags = far_col != UINT32_MAX ? purr_table_column(s, cols, c, far_col) : NULL;\n"
                  "            const uint16_t *near_idx = NULL;\n            uint32_t near_n = n;\n"
                  "            if (tags) {\n");
        if (rows_cache_count(g)) {
            sb_put(o, "                if (ad->plan_id >= 0) {\n"
                      "                    const purr_rows_chunk *const rc = purr_rows_cache_find(p->purr_rows_cache, (uint32_t)ad->plan_id, a, s, cols, c, (const purr_rows_filter[]){{far_col, 0u}}, 1u);\n"
                      "                    if (rc) {\n"
                      "                        if (!rc->pass) continue;\n"
                      "                        if (rc->pass <= PURR_ROWS_CACHE_CAP) { near_idx = rc->selected; near_n = rc->pass; }\n"
                      "                    }\n                }\n");
        }
        sb_put(o, "                if (!near_idx) {\n"
                  "                    if (!(ad->flags & 1u) && !purr_table_chunk_diff(s, t, cols, c, far_col)) continue;\n"
                  "                    if (n <= 2048u) {\n"
                  "                        near_n = purr_near_collect(ent, tags, n, whole, purr_near_buf, 2048u);\n"
                  "                        if (!near_n) continue;\n"
                  "                        near_idx = purr_near_buf;\n"
                  "                    }\n                }\n            }\n");
    } else {
        sb_put(o, "            const uint8_t *const tags = NULL;\n            const uint16_t *const near_idx = NULL;\n            const uint32_t near_n = n;\n");
    }
    sb_put(o, "            (void)tags; (void)near_idx; (void)near_n;\n");
    if (any_scene) {
        sb_put(o, "            if ((ad->flags & 2u) && !purr_near_same_range(s, t, cols, c, 1u, 1u, ent, tags, near_idx, near_n, whole)) return false;\n");
    }
    if (ranges.count) {
        sb_printf(o, "            for (uint32_t ri = 0u; ri < ad->range_count; ri++) {\n"
                     "                const purr_near_range *const rg = &purr_near_ranges[ad->range_first + ri];\n"
                     "                if (!purr_near_same_range%s(s, t, cols, c, rg->first, rg->count, ent, tags, near_idx, near_n, whole%s)) return false;\n"
                     "            }\n",
                  waits ? "_but" : "", waits ? ", purr_row_waits, &edge" : "");
    }
    if (tag_cols.count) {
        sb_put(o, "            for (uint32_t ti = 0u; ti < ad->tag_count; ti++) {\n"
                  "                const uint32_t tcol = purr_near_tags[ad->tag_first + ti];\n"
                  "                const uint8_t *const here = purr_table_column(s, cols, c, tcol);\n"
                  "                const uint8_t *const there = purr_table_column(t, cols, c, tcol);\n"
                  "                if (!purr_near_same_presence(here, there, ent, tags, near_idx, near_n, whole)) return false;\n"
                  "            }\n");
    }
    if (spec_ids.count) {
        sb_put(o, "            for (uint32_t si = 0u; si < ad->spec_count; si++) {\n"
                  "                switch (purr_near_specs[ad->spec_first + si]) {\n");
        for (int sid = 0; sid < spec_comps.count; sid++) {
            const int k = spec_comps.items[sid];
            const decl *d = prog->components.items[k];
            const bool sparse = comp_sparse(g, k);
            const int lanes = comp_lanes(d);
            sb_printf(o, "                case %du: {\n"
                         "                    const uint32_t scol = purr_comp_col_%s[a];\n",
                      sid, type_cname(d));
            if (sparse) {
                sb_put(o, "                    const uint8_t *const here = purr_table_column(s, cols, c, scol - 1u);\n"
                          "                    const uint8_t *const there = purr_table_column(t, cols, c, scol - 1u);\n");
            }
            sb_printf(o, "                    const uint8_t *x[%d], *y[%d];\n", lanes, lanes);
            if (!decl_has_text(d)) {
                // (The same number may be of an object that holds something else)
                sb_printf(o, "                    bool shared = %s%s;\n"
                             "                    for (uint32_t l = 0u; l < %du; l++) {\n"
                             "                        x[l] = purr_table_column(s, cols, c, scol + l);\n"
                             "                        y[l] = purr_table_column(t, cols, c, scol + l);\n"
                             "                        shared &= x[l] == y[l];\n                    }\n"
                             "                    if (!shared)\n"
                             "                        if (!purr_near_same_rows_%s(p, q, x, y, ent, tags, %s, %s, near_idx, near_n, whole%s)) return false;\n"
                             "                    break;\n                }\n",
                          sparse ? "here == there" : "true", decl_has_shared(d) ? " && purr_near_all_still" : "", lanes, type_cname(d),
                          sparse ? "here" : "NULL", sparse ? "there" : "NULL", edge);
            } else {
                sb_printf(o, "                    for (uint32_t l = 0u; l < %du; l++) {\n"
                             "                        x[l] = purr_table_column(s, cols, c, scol + l);\n"
                             "                        y[l] = purr_table_column(t, cols, c, scol + l);\n                    }\n"
                             "                    if (!purr_near_same_rows_%s(p, q, x, y, ent, tags, %s, %s, near_idx, near_n, whole%s)) return false;\n"
                             "                    break;\n                }\n",
                          lanes, type_cname(d), sparse ? "here" : "NULL", sparse ? "there" : "NULL", edge);
            }
        }
        sb_put(o, "                }\n            }\n");
    }
    sb_put(o, "        }\n    }\n");
}

// Whether the confirmed tick has something that was left out name what is predicted: that counts at once, as an owner does
static void gen_near_named(gen *g)
{
    sb_printf(&g->c, "PURR_HELPER bool purr_near_named(const purr_world *p, const purr_world *q, const purr_player_id player)\n{\n"
                  "    purr_far_bounds box = {0};\n    bool boxed = false;\n"
                  "    for (uint32_t k = 0u; k < sizeof purr_far_names / sizeof purr_far_names[0]; k++) {\n"
                  "        const uint32_t a = purr_far_names[k].arch, has = purr_far_names[k].has, at = purr_far_names[k].at;\n"
                  "        const purr_table *const t = purr_arch_table_c(p, a), *const u = purr_arch_table_c(q, a);\n"
                  "        const purr_columns *const cols = purr_arches[a].columns;\n"
                  "        for (uint32_t c = 0u; c < t->chunks; c++) {\n"
                  "            const uint32_t n = purr_table_rows(t, cols->shift, c);\n"
                  "            const purr_entity *const ent = purr_table_column(t, cols, c, 0u);\n"
                  "            bool same = c < u->chunks && n == purr_table_rows(u, cols->shift, c);\n"
                  "            const uint32_t of[6] = {0u, has == UINT16_MAX ? 0u : has, at, at + 1u, at + 2u, at + 3u};\n"
                  "            for (uint32_t i = 0u; same && i < 6u; i++) {\n"
                  "                const void *const x = purr_table_column(t, cols, c, of[i]), *const y = purr_table_column(u, cols, c, of[i]);\n"
                  "                same = x == y || memcmp(x, y, (size_t)n * cols->sizes[of[i]]) == 0;\n            }\n"
                  "            for (uint32_t i = 0u; !same && i < n; i++) {\n"
                  "                const purr_location here = {a, (c << cols->shift) + i};\n"
                  "                if (purr_row_gone(&ent[i]) || !purr_has_purr_far_at(p, here)) continue;\n%s"
                  "                const purr_location to = purr_entity_location(&q->entities, ent[i]);\n"
                  "                if (to.archetype == PURR_ARCHETYPE_NONE) continue;\n"
                  "                if (to.archetype == a && purr_entity_equal(purr_far_named(t, cols, here.row, k), purr_far_named(u, cols, to.row, k))) continue;\n"
                  "                if (!boxed) { box = purr_far_bounds_of(q, player); boxed = true; }\n"
                  "                if (!purr_beyond(q, ent[i], &box)) return false;\n"
                  "            }\n        }\n    }\n    return true;\n}\n\n",
                  sharded(g) ? "                if (purr_has_purr_ghost_at(p, here)) continue; // (Its own shard's ticks say that)\n" : "");
}

// purr_near_left(p, q, player): of all near_same leaves out, whether it's the same too, and left out from the confirmed world
// (but the tasks of what's left out, which nothing sees until the predicted ticks run again)
static void gen_near_left(gen *g, const client_codec *types)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    sb_put(o, "PURR_HELPER bool purr_near_left(const purr_world *p, const purr_world *q, const purr_player_id player)\n{\n"
              "    for (uint32_t i = 0u; i < purr_entity_slots_used(&p->entities); i++) {\n"
              "        const purr_entity_slot *const s = purr_entity_slot_of(&p->entities, i);\n"
              "        if (s->state != PURR_ENTITY_ALIVE) continue;\n"
              "        if (!purr_has_purr_far_at(p, (purr_location){s->archetype, s->row})) continue;\n"
              "        const uint32_t at = purr_entity_slot_hinted(&q->entities, s->entity, i);\n"
              "        if (at == UINT32_MAX) return false;\n"
              "        const purr_entity_slot *const t = purr_entity_slot_of(&q->entities, at);\n"
              "        if (s->archetype != t->archetype || s->snaps != t->snaps || !purr_same_row(p, q, s, t)) return false;\n    }\n");
    const decl *const kept[] = {prog->hierarchy[0], prog->visibility_state};
    for (int k = 0; k < 2; k++) {
        for (int i = 0; kept[k] && i < kept[k]->fields.count; i++) {
            char a[256], b[256];
            snprintf(a, sizeof a, "p->%s.%s", type_cname(kept[k]), field_cname(&kept[k]->fields.items[i]));
            snprintf(b, sizeof b, "q->%s.%s", type_cname(kept[k]), field_cname(&kept[k]->fields.items[i]));
            gen_near_field(o, types, kept[k]->fields.items[i].type, a, b, "    ");
        }
    }
    sb_put(o, "    const purr_far_bounds box = purr_far_bounds_of(q, player);\n"
              "    for (uint32_t i = 0u; i < purr_entity_slots_used(&q->entities); i++) {\n"
              "        const purr_entity_slot *const s = purr_entity_slot_of(&q->entities, i);\n"
              "        if (s->state != PURR_ENTITY_ALIVE) continue;\n"
              "        const uint32_t at = purr_entity_slot_hinted(&p->entities, s->entity, i);\n"
              "        if (at == UINT32_MAX) return false;\n"
              "        if (s->archetype >= PURR_ARCHETYPE_COUNT || purr_comp_col_purr_far[s->archetype] == UINT16_MAX) continue; // Never left out\n"
              "        const purr_entity_slot *const t = purr_entity_slot_of(&p->entities, at);\n"
              "        if (purr_has_purr_far_at(p, (purr_location){t->archetype, t->row}) != purr_beyond(q, s->entity, &box)) return false;\n"
              "    }\n    return true;\n}\n\n");
}

static void gen_near_same(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const int far = prog->predict_far->index;
    const bool stored_far = comp_stored_count(g, far) > 0;
    client_codec types = {0};
    for (int i = 0; i < prog->components.count; i++) {
        const decl *d = prog->components.items[i];
        if (!d->is_local && comp_stored_count(g, i)) near_types(&types, d);
    }
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (!d->is_local) near_types(&types, d);
    }
    for (int i = 0; i < g->tasks.count; i++) {
        if (task_table_in(g->tasks.items[i].fn, false)) near_types(&types, g->tasks.items[i].frame);
    }
    near_object_types(g, &types);
    gen_near_values(g, &types);
    gen_near_same_objects(g, &types);
    gen_near_input_same(g);
    const bool waits = edge_waits(g), objects = near_objects(g);
    if (waits) gen_near_held(g, &types);
    gen_row_waits(g);
    if (far_goes_any(g)) gen_near_named(g);
    if (stored_far) gen_same_live(g, &types);
    if (stored_far && prog->hierarchy[0]) gen_near_links(g);
    if (stored_far && far_parts(g)) gen_near_parts(g);
    if (carries_shard(g)) gen_near_shard(g, &types);
    // Emit per-component row comparator for Owner (which also checks far rows given to player
    // and near rows owned outside `near`), and for components that cannot be compared raw
    // lane-by-lane (sparse components, heap-bearing types, [Native] fields, or struct padding).
    const int owner = prog->owner ? prog->owner->index : -1;
    for (int k = 0; k < prog->components.count; k++) {
        const decl *d = prog->components.items[k];
        if (k == far || d->is_local || !d->fields.count || comp_lanes(d) == 0) continue;
        if (k != owner && !comp_sparse(g, k) && comp_near_plain(d)) continue;
        bool stored = false;
        for (int a = 0; a < prog->archetypes.count && !stored; a++) stored = !arch_local(g, a) && arch_stores(g, a, k);
        if (!stored) continue;
        if (waits && k != owner) {
            sb_printf(o, "PURR_HELPER bool purr_near_same_%s(const purr_world *p, const purr_world *q, const %s *u, const %s *v)\n{\n    (void)p; (void)q; (void)u; (void)v;\n",
                      type_cname(d), type_cname(d), type_cname(d));
            gen_near_same_value(g, &types, d, "(*u)", "(*v)", "    ");
            sb_put(o, "    return true;\n}\n\n");
        }
        if (k == owner) {
            sb_printf(o, "static __attribute__((noinline)) bool purr_near_same_rows_%s(const purr_world *p, const purr_world *q, const uint8_t *const *const x, const uint8_t *const *const y, const purr_entity *const ent,\n"
                         "                                    const uint8_t *const tags, const uint8_t *const here, const uint8_t *const there, const uint32_t n, const purr_player_set *const near, const purr_player_id player)\n{\n"
                         "    (void)p; (void)q;\n"
                         "    for (uint32_t i = 0u; i < n; i++) {\n"
                         "        if (purr_row_gone(&ent[i])) continue;\n"
                         "        if (tags && tags[i]) {\n            if (there && !there[i]) continue;\n"
                         "            %s v;\n            purr_gather_%s(&v, y, i);\n"
                         "            if (purr_player_equal(v.%s, player)%s) return false;\n            continue;\n        }\n"
                         "        if (here) {\n            if (here[i] != there[i]) return false;\n            if (!here[i]) continue;\n        }\n"
                         "        %s u, v;\n        purr_gather_%s(&u, x, i);\n        purr_gather_%s(&v, y, i);\n",
                      type_cname(d), type_cname(d), type_cname(d), field_cname(&d->fields.items[0]),
                      filters_on(g) ? " && !purr_filters_leave(q, ent[i], player)" : "", type_cname(d), type_cname(d), type_cname(d));
            gen_near_same_value(g, &types, d, "u", "v", "        ");
            sb_printf(o, "        const int32_t who = purr_player_index(u.%s);\n"
                         "        if (near && who >= 0 && !purr_players_has(near, (uint32_t)who)) return false;\n"
                         "    }\n    return true;\n}\n\n",
                      field_cname(&d->fields.items[0]));
            continue;
        }
        sb_printf(o, "static __attribute__((noinline)) bool purr_near_same_rows_%s(const purr_world *p, const purr_world *q, const uint8_t *const *const x, const uint8_t *const *const y, const purr_entity *const ent,\n"
                     "                                    const uint8_t *const tags, const uint8_t *const here, const uint8_t *const there, const uint16_t *const idx, const uint32_t count, const bool whole%s)\n{\n"
                     "    (void)p; (void)q;\n"
                     "    for (uint32_t k = 0u; k < count; k++) {\n"
                     "        const uint32_t i = idx ? (uint32_t)idx[k] : k;\n"
                     "        if (!whole && purr_row_gone(&ent[i])) continue;\n"
                     "        if (!idx && tags && tags[i]) continue;\n"
                     "        if (here) {\n            if (here[i] != there[i]) return false;\n            if (!here[i]) continue;\n        }\n"
                     "        %s u, v;\n        purr_gather_%s(&u, x, i);\n        purr_gather_%s(&v, y, i);\n",
                  type_cname(d), waits ? ", purr_far_edge *const edge" : "", type_cname(d), type_cname(d), type_cname(d));
        if (waits) sb_printf(o, "        if (!purr_near_same_%s(p, q, &u, &v) && !purr_row_waits(edge, ent[i])) return false;\n", type_cname(d));
        else gen_near_same_value(g, &types, d, "u", "v", "        ");
        sb_put(o, "    }\n    return true;\n}\n\n");
    }
    gen_near_tasks(g, &types, stored_far, waits);
    const bool left = stored_far && near_wholes(g), all = objects || left;
    sb_printf(o, "static bool %s(const void *predicted_world, const void *confirmed_world, const purr_player_set *near, purr_player_id player%s)\n{\n",
              all ? "purr_near_same_all" : "purr_game_near_same", waits && left ? ", const bool exact" : "");
    gen_near_same_prelude(g, &types, stored_far, waits);
    gen_near_same_arches_table(g, stored_far, waits);
    sb_put(o, "    return true;\n}\n\n");
    const char *const worlds = "const void *predicted_world, const void *confirmed_world, const purr_player_set *near, purr_player_id player";
    if (left) gen_near_left(g, &types);
    if (all) {
        sb_printf(o, "static bool %s(%s%s)\n{\n", left ? "purr_near_same_as" : "purr_game_near_same", worlds, left ? ", const bool exact" : "");
        if (objects) sb_put(o, "    const uint64_t mark = purr_scratch_mark();\n    purr_near_objects_begin(predicted_world, confirmed_world);\n");
        sb_printf(o, "    const bool same = %spurr_near_same_all(predicted_world, confirmed_world, near, player%s)%s;\n",
                  left ? "(!exact || purr_near_left(predicted_world, confirmed_world, player)) && " : "", waits && left ? ", exact" : "",
                  objects ? " && purr_near_same_objects(predicted_world, confirmed_world)" : "");
        if (objects) sb_put(o, "    purr_scratch_reset(mark);\n");
        sb_put(o, "    return same;\n}\n\n");
    }
    if (left) sb_printf(o, "static bool purr_game_near_same(%s)\n{\n    return purr_near_same_as(predicted_world, confirmed_world, near, player, false);\n}\n\n", worlds);
    if (near_wholes(g)) sb_printf(o, "static bool purr_game_near_whole(%s)\n{\n    %s\n}\n\n", worlds,
                                  left ? "return purr_near_same_as(predicted_world, confirmed_world, near, player, true);"
                                       : "(void)predicted_world; (void)confirmed_world; (void)near; (void)player;\n    return true; // (What no predicted tick runs writes only what each is given as it's confirmed: near_carry)");
    gen_near_carry(g, &types);
}

// Whether something the match runs can ask for the input of any player, whoever owns what it runs for: a player's camera
static bool asks_any_input(const program *prog)
{
    for (int i = 0; i < prog->systems.count; i++) if (prog->systems.items[i]->reads_cameras) return true;
    for (int i = 0; i < prog->handlers.count; i++) if (!prog->handlers.items[i]->is_local && prog->handlers.items[i]->reads_cameras) return true;
    return false;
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
        typedef struct { uint16_t arch, col_x, own_col, own_sp; uint8_t dims; } own_box_item;
        VEC(own_box_item) fast = {0};
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (arch_local(g, a) || !arch_stores(g, a, owner->index)) continue;
            int unused = 0;
            if (far_source(g, a, &unused) == FAR_NOWHERE && !prog->hierarchy[0]) continue;
            int col_x = 0, dims = 0, own_col = 0, own_sp = -1;
            if (far_pos_lanes_f32(g, a, &col_x, &dims) && far_direct_owner(g, a, &own_col, &own_sp)) {
                own_box_item it = {(uint16_t)a, (uint16_t)col_x, (uint16_t)own_col,
                                   own_sp >= 0 ? (uint16_t)own_sp : UINT16_MAX, (uint8_t)dims};
                vec_push(fast, it);
            }
        }
        if (fast.count) {
            sb_put(o, "    static const struct { uint16_t arch, col_x, own_col, own_sp; uint8_t dims; } purr_own_box[] = {\n");
            for (int i = 0; i < fast.count; i++) {
                const own_box_item *it = &fast.items[i];
                sb_printf(o, "%s{%uu, %uu, %uu, %uu, %uu},%s", i % 6 ? " " : "        ",
                          it->arch, it->col_x, it->own_col, it->own_sp, it->dims, i % 6 == 5 ? "\n" : "");
            }
            sb_put(o, "\n    };\n"
                      "    for (uint32_t bi = 0u; bi < sizeof purr_own_box / sizeof purr_own_box[0]; bi++) {\n"
                      "        const uint32_t a = purr_own_box[bi].arch;\n"
                      "        const purr_table *const t = purr_arch_table_c(w, a);\n"
                      "        if (!t->chunks) continue;\n"
                      "        const purr_columns *const cols = purr_arches[a].columns;\n"
                      "        const uint8_t sh = purr_arches[a].shift;\n"
                      "        const uint32_t col_x = purr_own_box[bi].col_x, own_col = purr_own_box[bi].own_col, own_sp = purr_own_box[bi].own_sp;\n"
                      "        const uint8_t dims = purr_own_box[bi].dims;\n"
                      "        for (uint32_t c = 0u; c < t->chunks; c++) {\n"
                      "            const uint32_t n = purr_table_rows(t, sh, c);\n"
                      "            const purr_entity *const ent = purr_table_column(t, cols, c, 0u);\n"
                      "            const purr_player_id *const own = purr_table_column(t, cols, c, own_col);\n"
                      "            const uint8_t *const own_p = own_sp != UINT16_MAX ? purr_table_column(t, cols, c, own_sp) : NULL;\n"
                      "            const float *const px = purr_table_column(t, cols, c, col_x);\n"
                      "            const float *const py = purr_table_column(t, cols, c, col_x + 1u);\n"
                      "            const float *const pz = dims >= 3u ? purr_table_column(t, cols, c, col_x + 2u) : NULL;\n"
                      "            for (uint32_t i = 0u; i < n; i++) {\n"
                      "                if (purr_row_gone(&ent[i]) || (own_p && !own_p[i]) || !purr_player_equal(own[i], player)) continue;\n");
            if (prog->hierarchy[0]) {
                sb_put(o, "                double p[3];\n"
                          "                if (w->purr_hierarchy.nodes.live && !purr_entity_is_null(purr_far_parent(w, ent[i]))) {\n"
                          "                    if (!purr_far_where(w, ent[i], p)) continue;\n"
                          "                } else {\n"
                          "                    p[0] = (double)px[i]; p[1] = (double)py[i]; p[2] = pz ? (double)pz[i] : 0.0;\n"
                          "                }\n");
            } else {
                sb_put(o, "                const double p[3] = {(double)px[i], (double)py[i], pz ? (double)pz[i] : 0.0};\n");
            }
            sb_put(o, "                for (uint32_t k = 0u; k < 3u; k++) {\n"
                      "                    if (!owned || p[k] < lo[k]) lo[k] = p[k];\n"
                      "                    if (!owned || p[k] > hi[k]) hi[k] = p[k];\n"
                      "                }\n                owned++;\n            }\n        }\n    }\n");
        }
        VEC(uint16_t) slow = {0};
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (arch_local(g, a) || !arch_stores(g, a, owner->index)) continue;
            int unused = 0;
            if (far_source(g, a, &unused) == FAR_NOWHERE && !prog->hierarchy[0]) continue;
            int col_x = 0, dims = 0, own_col = 0, own_sp = -1;
            if (far_pos_lanes_f32(g, a, &col_x, &dims) && far_direct_owner(g, a, &own_col, &own_sp)) continue;
            vec_push(slow, (uint16_t)a);
        }
        if (slow.count) {
            sb_put(o, "    static const uint16_t purr_own_box_slow[] = {");
            for (int i = 0; i < slow.count; i++) sb_printf(o, "%s%uu", i ? ", " : "", slow.items[i]);
            sb_printf(o, "};\n"
                         "    for (uint32_t bi = 0u; bi < sizeof purr_own_box_slow / sizeof purr_own_box_slow[0]; bi++) {\n"
                         "        const uint32_t a = purr_own_box_slow[bi];\n"
                         "        const purr_table *const t = purr_arch_table_c(w, a);\n"
                         "        if (!t->chunks) continue;\n"
                         "        const purr_columns *const cols = purr_arches[a].columns;\n"
                         "        const uint8_t sh = purr_arches[a].shift;\n"
                         "        for (uint32_t c = 0u; c < t->chunks; c++) {\n"
                         "            const uint32_t n = purr_table_rows(t, sh, c);\n"
                         "            const purr_entity *const ent = purr_table_column(t, cols, c, 0u);\n"
                         "            for (uint32_t i = 0u; i < n; i++) {\n"
                         "                if (purr_row_gone(&ent[i])) continue;\n"
                         "                %s mine;\n"
                         "                if (!purr_load_%s_at(w, (purr_location){a, (c << sh) + i}, &mine) || !purr_player_equal(mine.%s, player)) continue;\n"
                         "                double p[3] = {0.0, 0.0, 0.0};\n"
                         "                if (!purr_far_where(w, ent[i], p)) continue;\n"
                         "                for (uint32_t k = 0u; k < 3u; k++) {\n"
                         "                    if (!owned || p[k] < lo[k]) lo[k] = p[k];\n"
                         "                    if (!owned || p[k] > hi[k]) hi[k] = p[k];\n"
                         "                }\n                owned++;\n            }\n        }\n    }\n",
                      type_cname(owner), type_cname(owner), player);
        }
    }
    sb_printf(o, "    const double range = %.17g;\n"
                 "    for (uint32_t k = 0; k < 3u; k++) {\n        lo[k] -= range;\n        hi[k] += range;\n    }\n", prog->predict_range);
}

// `tagged`: the world is a predicted one, whose tags are the filters' answers; `known`: ...and the last confirmed one
static void gen_far_bounds_type(gen *g)
{
    sb_printf(&g->c, "typedef struct purr_far_bounds { purr_player_id player; double lo[3], hi[3]; uint64_t since; bool placed;%s } purr_far_bounds;\n",
              filters_on(g) ? " bool tagged; const purr_world *known;" : "");
}

#include "filter_codegen.inc"

// purr_far_whole(w, at): what a row says it's part of, or null. purr_far_over(w, e): what an entity is under, and where that's
// nothing what it's part of
static void gen_far_parts(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    sb_put(o, "PURR_HELPER purr_entity purr_far_whole(const purr_world *w, const purr_location at)\n{\n"
              "    purr_entity of = {0};\n"
              "    if (at.archetype >= PURR_ARCHETYPE_COUNT) return of;\n");
    for (int i = 0; i < prog->parts.count; i++) {
        far_field f;
        if (!far_field_of(g, i, &f)) continue;
        sb_printf(o, f.sparse ? "    if (purr_has_%s_at(w, at)) {\n" : "    if (purr_comp_col_%s[at.archetype] != UINT16_MAX) {\n", f.name);
        sb_printf(o, "        purr_table_gather(purr_arch_table_c(w, at.archetype), purr_arches[at.archetype].columns, at.row, purr_comp_col_%s[at.archetype] + %du, 4u, 4u, &of);\n"
                     "        if (!purr_entity_is_null(of)) return of;\n    }\n", f.name, f.from);
    }
    sb_put(o, "    return of;\n}\n\n"
              "// Which archetypes' rows may go by that: what they're tagged can change with nothing of theirs\n"
              "static const bool purr_far_part[PURR_ARCHETYPE_COUNT] = {");
    for (int a = 0; a < prog->archetypes.count; a++) sb_printf(o, "%s%d", a ? ", " : "", !arch_local(g, a) && far_by_part(g, a));
    sb_put(o, "};\n"
              "// The fields: each one's component, which of its lanes the field's four begin at, and whether a row may be without it\n"
              "static const struct { const uint16_t *col; uint16_t from; bool sparse; } purr_far_fields[] = {\n");
    for (int i = 0; i < prog->parts.count; i++) {
        far_field f;
        if (far_field_of(g, i, &f)) sb_printf(o, "    {purr_comp_col_%s, %du, %s},\n", f.name, f.from, f.sparse ? "true" : "false");
    }
    sb_put(o, "};\n\n"
              "// The next of `w`'s, from `at` on, that says it's part of something and not of the same in `p`, as one that's only in\n"
              "// `w` does. Null after the last\n"
              "typedef struct purr_far_moves { uint32_t field, arch, chunk, row; } purr_far_moves;\n"
              "PURR_HELPER purr_entity purr_far_moved(const purr_world *w, const purr_world *p, purr_far_moves *at)\n{\n"
              "    for (; at->field < sizeof purr_far_fields / sizeof purr_far_fields[0]; at->field++, at->arch = 0u) {\n"
              "        const uint16_t *const col = purr_far_fields[at->field].col;\n"
              "        for (; at->arch < PURR_ARCHETYPE_COUNT; at->arch++, at->chunk = 0u) {\n"
              "            if (!purr_far_part[at->arch] || col[at->arch] == UINT16_MAX) continue;\n"
              "            const purr_table *const t = purr_arch_table_c(w, at->arch), *const had = purr_arch_table_c(p, at->arch);\n"
              "            const purr_columns *const cols = purr_arches[at->arch].columns;\n"
              "            const uint32_t has = purr_far_fields[at->field].sparse ? col[at->arch] - 1u : UINT32_MAX;\n"
              "            const uint32_t first = col[at->arch] + (uint32_t)purr_far_fields[at->field].from;\n"
              "            for (; at->chunk < t->chunks; at->chunk++, at->row = 0u) {\n"
              "                if (!at->row && purr_predict_same_chunk(t, had, cols, at->chunk, has, first, 4u)) continue;\n"
              "                const uint32_t n = purr_table_rows(t, cols->shift, at->chunk);\n"
              "                const purr_entity *const ent = purr_table_column(t, cols, at->chunk, 0u);\n"
              "                while ((at->row = purr_predict_row_changed(t, had, cols, at->chunk, at->row, has, first, 4u)) < n) {\n"
              "                    const purr_entity e = ent[at->row++];\n"
              "                    if (purr_row_gone(&e)) continue;\n"
              "                    const purr_entity of = purr_far_whole(w, purr_entity_location(&w->entities, e));\n"
              "                    if (!purr_entity_equal(of, purr_far_whole(p, purr_entity_location(&p->entities, e)))) return e;\n"
              "                }\n            }\n        }\n    }\n"
              "    return (purr_entity){0};\n}\n\n"
              "// Whether all that `p` has is part of the same in `w`\n"
              "PURR_HELPER bool purr_far_parts_stay(const purr_world *w, const purr_world *p)\n{\n"
              "    purr_far_moves was = {0}, is = {0};\n"
              "    if (!purr_entity_is_null(purr_far_moved(p, w, &was))) return false; // Or gone, with what was part of it\n"
              "    for (purr_entity e; !purr_entity_is_null(e = purr_far_moved(w, p, &is));) if (purr_entity_alive(&p->entities, e)) return false;\n"
              "    return true;\n}\n\n");
    sb_put(o, "PURR_HELPER purr_entity purr_far_over(const purr_world *w, const purr_entity e)\n{\n");
    if (prog->hierarchy[0]) sb_put(o, "    const purr_entity parent = purr_far_parent(w, e);\n    if (!purr_entity_is_null(parent)) return parent;\n");
    sb_put(o, "    return purr_far_whole(w, purr_entity_location(&w->entities, e));\n}\n\n");
}

// What purr_predict_row asks: the filters, and where none has an answer who an entity is owned by, itself or what it's
// under, or where its root is
static void gen_far_asks(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    if (prog->hierarchy[0]) {
        // Asked of worlds this thread isn't on: a view asks between two updates (drawn_world), and a confirmed world is
        // asked beside a predicted one
        sb_printf(o, "PURR_HELPER purr_hierarchy_node purr_far_node(const purr_world *w, purr_entity e)\n{\n"
                     "    if (!w->purr_hierarchy.nodes.live) return (purr_hierarchy_node){0};\n%s"
                     "    const purr_hierarchy_node n = purr_hierarchy_get(w, e);\n%s    return n;\n}\n\n"
                     "PURR_HELPER purr_entity purr_far_parent(const purr_world *w, purr_entity e) { return purr_far_node(w, e).parent; }\n\n"
                     "PURR_HELPER bool purr_far_beside(const purr_hierarchy_node *a, const purr_hierarchy_node *b)\n{\n"
                     "    return purr_entity_equal(a->next, b->next) && purr_entity_equal(a->previous, b->previous);\n}\n\n",
                  prog->uses_heap ? "    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH];\n"
                                    "    purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&w->heap;\n" : "",
                  prog->uses_heap ? "    purr_world_heaps[PURR_IN_MATCH] = match;\n" : "");
        sb_printf(o, "// All there are, to find where two worlds have others\n"
                     "PURR_HELPER purr_list_view purr_far_nodes(const purr_world *w)\n{\n"
                     "    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH];\n"
                     "    purr_list_view v;\n"
                     "    purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&w->heap;\n"
                     "    purr_list_view_find(&v, w->purr_hierarchy.nodes.entries, sizeof(purr_map%d_entry));\n"
                     "    purr_world_heaps[PURR_IN_MATCH] = match;\n"
                     "    return v;\n}\n\n", prog->hierarchy[0]->fields.items[0].type.decl->index);
    }
    const bool parts = far_parts(g);
    if (parts) gen_far_parts(g);
    if (prog->filters.count) {
        if (filters_on(g)) gen_far_bounds_type(g);
        gen_filter_bodies(g);
        if (filters_on(g)) gen_filter_asks(g);
    }
    if (prog->owned_prediction) {
        sb_put(o, "PURR_HELPER bool purr_predict_owned(const purr_world *w, purr_entity e, purr_player_id player)\n{\n"
                  "    (void)w; (void)e; (void)player;\n");
        if (prog->owner) {
            const decl *owner = prog->owner;
            sb_put(o, "    for (uint32_t depth = 0; depth < 4096u; depth++) {\n");
            sb_printf(o, "        if (purr_has_%s(w, e)) return purr_player_equal(purr_get_%s(w, e).%s, player);\n",
                      type_cname(owner), type_cname(owner), field_cname(&owner->fields.items[0]));
            if (far_over(g)) sb_printf(o, "        e = %s(w, e);\n        if (purr_entity_is_null(e)) break;\n", far_over(g));
            else sb_put(o, "        break;\n");
            sb_put(o, "    }\n");
        }
        sb_put(o, "    return false;\n}\n\n");
        return;
    }
    if (prog->predict_range <= 0.0) return;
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

// What a row that goes with others names (far_goes)
static void gen_far_names(gen *g)
{
    const program *p = g->prog;
    sb *o = &g->c;
    const int count = p->archetypes.count;
    VEC(int) first = {0};
    sb_put(o, "// The Entity fields marked [Together] of what goes with what they name: where each one's lanes are, `has` the column that\n"
              "// says whether a row has the component, or none\n"
              "static const struct { uint16_t arch, at, has; } purr_far_names[] = {\n");
    int n = 0;
    for (int a = 0; a < count; a++) {
        vec_push(first, 0);
        if (!far_goes(g, a)) continue;
        for (int i = 0; i < p->together.count; i++) {
            const struct field_mark *m = &p->together.items[i];
            const int c = m->component->index;
            if (!arch_stores(g, a, c)) continue;
            const int at = writes_field_offset(m->component, &m->component->fields.items[m->field]);
            if (!first.items[a]) first.items[a] = n + 1;
            sb_printf(o, "    {%d, %d, ", a, arch_column(g, a, c) + at / 4);
            if (comp_sparse(g, c)) sb_printf(o, "%d},\n", arch_presence(g, a, c));
            else sb_put(o, "UINT16_MAX},\n");
            n++;
        }
    }
    sb_printf(o, "};\n// ...and the first of each archetype's, and one more: 0 for what doesn't\nstatic const uint16_t purr_far_goes[%d] = {", count);
    for (int a = 0; a < count; a++) sb_printf(o, "%s%d", a ? ", " : "", first.items[a]);
    sb_printf(o, "};\n\n"
                 "PURR_HELPER purr_entity purr_far_named(const purr_table *t, const purr_columns *cols, const uint32_t row, const uint32_t k)\n{\n"
                 "    const uint32_t c = row >> cols->shift, r = row & ((1u << cols->shift) - 1u);\n"
                 "    purr_entity e = {0};\n"
                 "    if (purr_far_names[k].has != UINT16_MAX && !((const uint8_t *)purr_table_column(t, cols, c, purr_far_names[k].has))[r]) return e;\n"
                 "    for (uint32_t lane = 0u; lane < sizeof e / 4u; lane++)\n"
                 "        memcpy((uint8_t *)&e + lane * 4u, (const uint8_t *)purr_table_column(t, cols, c, purr_far_names[k].at + lane) + r * 4u, 4u);\n"
                 "    return e;\n}\n\n");
}

// ...and whether any of it is predicted. What there's none of any more is as it would be without the rule, and what names
// something that goes with others itself asks for that one alone: nothing is followed twice, so it doesn't matter which is
// asked first.
static void gen_far_goes(gen *g)
{
    const program *p = g->prog;
    sb *o = &g->c;
    sb_printf(o, "// 1 where any of it is predicted, 0 where none is, -1 where there's none. `tagged`: by the tags of a world whose rows have them\n"
                 "PURR_HELPER int purr_far_with(const purr_world *w, const purr_location at, const purr_far_bounds *box, const bool tagged)\n{\n"
                 "    int with = -1;\n"
                 "    for (uint32_t k = purr_far_goes[at.archetype] - 1u; k < sizeof purr_far_names / sizeof purr_far_names[0] && purr_far_names[k].arch == at.archetype; k++) {\n"
                 "        const purr_entity e = purr_far_named(purr_arch_table_c(w, at.archetype), purr_arches[at.archetype].columns, at.row, k);\n"
                 "        const purr_location to = purr_entity_location(&w->entities, e);\n"
                 "        if (to.archetype >= PURR_ARCHETYPE_COUNT) continue;\n");
    const bool ranged = p->predict_range > 0.0;
    sb_printf(o, "%s"
                 "        if (tagged && !purr_far_goes[to.archetype] ? !purr_has_purr_far_at(w, to) : purr_predict_alone(w, e, box, %s)) return 1;\n"
                 "        with = 0;\n    }\n    return with;\n}\n\n", ranged ? "        double p[3];\n" : "", ranged ? "purr_far_where(w, e, p) ? p : NULL" : "NULL");
    sb_put(o, "PURR_HELPER bool purr_predict_with(const purr_world *w, const purr_entity e, const purr_location at, const purr_far_bounds *box, const bool tagged)\n{\n");
    if (filters_on(g)) sb_put(o, "    const int says = purr_filters_say(w, e, box);\n    if (says >= 0) return says != 0;\n");
    if (!p->owned_prediction) sb_put(o, "    // (Once admitted, what the run made stays: nothing confirmed replaces it yet)\n"
                                        "    if (box->since && e.birth >= box->since && e.birth + 1u < w->purr_identity_clock && !purr_has_purr_far_at(w, at)) return true;\n");
    if (p->owned_prediction) sb_put(o, "    return purr_predict_owned(w, e, box->player) || purr_far_with(w, at, box, tagged) > 0;\n}\n\n");
    else {
        sb_put(o, "    (void)e;\n");
        if (p->owner && p->owner->index >= 0 && comp_stored_count(g, p->owner->index)) { // (The range goes from all a player has)
            const char *name = type_cname(p->owner);
            sb_printf(o, "    %s of;\n    if (purr_load_%s_at(w, at, &of) && purr_player_equal(of.%s, box->player)) return true;\n",
                      name, name, field_cname(&p->owner->fields.items[0]));
        }
        sb_put(o, "    return purr_far_with(w, at, box, tagged) != 0;\n}\n\n");
    }
}

// Whether purr_beyond_slot may answer by a row's lanes, which computes the exact same answer as purr_predict_row: a filter
// answers in its own way.
static bool far_slot_fast(const gen *g)
{
    return !filters_on(g);
}

// The same test for an individual entity, including one only the confirmed
// world has. Build the box once for all such lookups.
static void gen_far_bounds(gen *g)
{
    const program *p = g->prog;
    sb *o = &g->c;
    if (!filters_on(g)) gen_far_bounds_type(g);
    sb_printf(o, "PURR_HELPER purr_far_bounds purr_far_bounds_of(const purr_world *w, purr_player_id player)\n{\n"
                 "    purr_far_bounds box = {.player = player%s};\n    (void)w;\n", filters_on(g) ? ", .tagged = w->purr_predicting" : "");
    if (p->predict_range > 0.0) {
        gen_own_box(g);
        sb_put(o, "    memcpy(box.lo, lo, sizeof lo);\n    memcpy(box.hi, hi, sizeof hi);\n    box.placed = owned != 0;\n");
    }
    sb_put(o, "    return box;\n}\n\n"
              "PURR_HELPER purr_far_bounds purr_far_ahead_of(const purr_world *w, const purr_world *q, purr_player_id player)\n{\n"
              "    purr_far_bounds box = purr_far_bounds_of(w, player);\n"
              "    box.since = q->purr_identity_clock;\n");
    if (filters_on(g)) sb_put(o, "    box.tagged = true;\n");
    sb_put(o, "    return box;\n}\n\n");
    const bool goes = far_goes_any(g), nowhere = (filters_on(g) || goes) && p->predict_range > 0.0 && p->hierarchy[0];
    if (nowhere) { // Without either these kinds have no tag at all
        sb_printf(o, "// What has no position of its own is never out of range, wherever what it's under is\n"
                     "static const bool purr_far_has_place[%d] = {", p->archetypes.count ? p->archetypes.count : 1);
        for (int a = 0; a < p->archetypes.count; a++) {
            int unused = 0;
            sb_printf(o, "%s%d", a ? ", " : "", !arch_local(g, a) && far_source(g, a, &unused) != FAR_NOWHERE);
        }
        sb_printf(o, "%s};\n\n", p->archetypes.count ? "" : "0");
    }
    if (goes) gen_far_names(g);
    sb_printf(o, "// The prediction set, for row walks and individual lookups alike.\n"
                 "PURR_HELPER bool %s(const purr_world *w, purr_entity e, const purr_far_bounds *box, const double *at)\n{\n", goes ? "purr_predict_alone" : "purr_predict_row");
    if (filters_on(g)) sb_put(o, "    const int says = purr_filters_say(w, e, box);\n    if (says >= 0) return says != 0;\n");
    if (nowhere) sb_put(o, "    const purr_location here = purr_entity_location(&w->entities, e);\n"
                           "    if (here.archetype < PURR_ARCHETYPE_COUNT && !purr_far_has_place[here.archetype]) return true;\n");
    if (p->owned_prediction) {
        if (filters_on(g)) sb_printf(o, "    // Looked at again in the middle of a run, one leaves it only for no longer being the player's: a filter had it predicted\n"
                                     "    if (box->known && !purr_has_purr_far(w, e) && purr_entity_alive(&box->known->entities, e)\n"
                                     "        && !purr_predict_owned(box->known, e, box->player)%s) return true;\n",
                                     goes ? " && !purr_far_goes[purr_entity_location(&w->entities, e).archetype]" : ""); // (That went with others)
        sb_put(o, "    (void)at;\n    return purr_predict_owned(w, e, box->player);\n");
    }
    else sb_put(o, "    if (!box->placed || !at) return true;\n"
                   "    // Test a birth at its first position. Once admitted, it has no confirmed row to replace it yet.\n"
                   "    if (box->since && e.birth >= box->since && e.birth + 1u < w->purr_identity_clock && !purr_has_purr_far(w, e)) return true;\n"
                   "    for (uint32_t k = 0; k < 3u; k++) if (!(at[k] >= box->lo[k] && at[k] <= box->hi[k])) return false;\n"
                   "    return true;\n");
    sb_put(o, "}\n\n");
    if (goes) {
        gen_far_goes(g);
        sb_printf(o, "PURR_HELPER bool purr_predict_row(const purr_world *w, purr_entity e, const purr_far_bounds *box, const double *at)\n{\n"
                  "    const purr_location here = purr_entity_location(&w->entities, e);\n"
                  "    if (here.archetype < PURR_ARCHETYPE_COUNT && purr_far_goes[here.archetype]) return purr_predict_with(w, e, here, box, %s);\n"
                  "    return purr_predict_alone(w, e, box, at);\n}\n\n", filters_on(g) ? "box->tagged" : "w->purr_predicting");
    }
    sb_put(o, "PURR_HELPER bool purr_beyond(const purr_world *w, purr_entity e, const purr_far_bounds *box)\n{\n");
    const bool ranged = p->predict_range > 0.0;
    if (ranged) sb_put(o, "    double p[3];\n");
    sb_printf(o, "    return !purr_predict_row(w, e, box, %s);\n}\n\n", ranged ? "purr_far_where(w, e, p) ? p : NULL" : "NULL");
    // Same answer as purr_beyond(w, s->entity, box) using the slot's archetype and row directly (no entity lookup).
    if (p->predict_range > 0.0 && p->archetypes.count && (!filters_on(g) || p->hierarchy[0])) {
        sb_put(o, "// kind: 0 = FAR_NOWHERE (never far when unparented), 2 = f32 2D, 3 = f32 3D, 4 = fallback purr_beyond.\n"
                  "static const struct { uint16_t col_x; uint8_t kind; } purr_far_pos[PURR_ARCHETYPE_COUNT] = {\n");
        for (int a = 0; a < p->archetypes.count; a++) {
            int fi = 0, col_x = 0, dims = 0;
            uint8_t kind = 4u;
            if (!arch_local(g, a)) {
                const int src = far_source(g, a, &fi);
                if (src == FAR_NOWHERE) kind = far_goes(g, a) ? 4u : 0u;
                else if (far_pos_lanes_f32(g, a, &col_x, &dims)) kind = (uint8_t)dims;
            }
            sb_printf(o, "%s{%uu, %uu},%s", a % 12 ? " " : "    ", (unsigned)col_x, (unsigned)kind, a % 12 == 11 ? "\n" : "");
        }
        sb_put(o, "\n};\n\n");
    }
    sb_put(o, "PURR_HELPER bool purr_beyond_slot(const purr_world *w, const purr_entity_slot *s, const purr_far_bounds *box)\n{\n"
              "    (void)w; (void)s; (void)box;\n");
    if (!far_slot_fast(g)) {
        sb_put(o, "    return purr_beyond(w, s->entity, box);\n}\n\n");
    } else if (p->owned_prediction) {
        if (goes) sb_put(o, "    if (s->archetype < PURR_ARCHETYPE_COUNT && purr_far_goes[s->archetype]) return purr_beyond(w, s->entity, box);\n");
        if (p->owner && p->owner->index >= 0 && comp_stored_count(g, p->owner->index)) {
            sb_printf(o, "    if (s->archetype < PURR_ARCHETYPE_COUNT) {\n"
                         "        %s of;\n"
                         "        if (purr_load_%s_at(w, (purr_location){s->archetype, s->row}, &of)) return !purr_player_equal(of.%s, box->player);\n"
                         "    }\n",
                      type_cname(p->owner), type_cname(p->owner), field_cname(&p->owner->fields.items[0]));
            if (far_over(g)) {
                sb_printf(o, "    %s{\n"
                             "        const purr_entity over = %s(w, s->entity);\n"
                             "        if (!purr_entity_is_null(over)) return !purr_predict_owned(w, over, box->player);\n"
                             "    }\n", far_parts(g) ? "" : "if (w->purr_hierarchy.nodes.live) ", far_over(g));
            }
            sb_put(o, "    return true;\n}\n\n");
        } else {
            sb_put(o, "    return true;\n}\n\n");
        }
    } else if (!p->archetypes.count) {
        sb_put(o, "    return purr_beyond(w, s->entity, box);\n}\n\n");
    } else {
        sb_put(o, "    if (!box->placed) return false;\n"
                  "    if (box->since || s->archetype >= PURR_ARCHETYPE_COUNT) return purr_beyond(w, s->entity, box);\n");
        if (p->hierarchy[0]) {
            sb_put(o, "    if (w->purr_hierarchy.nodes.live && !purr_entity_is_null(purr_far_parent(w, s->entity))) return purr_beyond(w, s->entity, box);\n");
        }
        sb_put(o, "    const uint32_t a = s->archetype;\n"
                  "    const uint8_t kind = purr_far_pos[a].kind;\n"
                  "    if (!kind) return false;\n"
                  "    if (kind > 3u) return purr_beyond(w, s->entity, box);\n"
                  "    const purr_table *const t = purr_arch_table_c(w, a);\n"
                  "    const purr_columns *const cols = purr_arches[a].columns;\n"
                  "    const uint8_t sh = purr_arches[a].shift;\n"
                  "    const uint32_t c = s->row >> sh, r = s->row & ((1u << sh) - 1u), col_x = purr_far_pos[a].col_x;\n"
                  "    const double x = (double)((const float *)purr_table_column(t, cols, c, col_x))[r];\n"
                  "    const double y = (double)((const float *)purr_table_column(t, cols, c, col_x + 1u))[r];\n"
                  "    const double z = kind >= 3u ? (double)((const float *)purr_table_column(t, cols, c, col_x + 2u))[r] : 0.0;\n"
                  "    return !(x >= box->lo[0] && x <= box->hi[0] && y >= box->lo[1] && y <= box->hi[1] && z >= box->lo[2] && z <= box->hi[2]);\n}\n\n");
    }
}

// purr_game_predict_far(world, player, near): tags each entity this player's
// machine doesn't predict as purr_far, and takes the tag from the rest: what
// they don't own (Prediction.Owned), or what has a position farther than
// predictionRange from every one of their own. Where an entity is goes by its
// root's position (purr_shard_where), as shards go by it. A player who owns
// nothing with a position has nothing to be near: nothing is tagged. Global
// work may still be left out. Positions are read from their lanes, chunk by chunk; a
// chunk's tags are written (its page made its own) only where one changes.
// `near`: whose of what it doesn't tag is.
// `box` is a pointer when shared by predict_far and predict_ahead (`box_ptr`), else local `box`.
// `said`: the table's rows that a filter has an answer for (in the confirmed world a run starts from) are tagged by it first.
// `own_col` and `own_sp` are where the loop has whose each row is.
static void gen_far_skip_begin(sb *o, const bool hier, const char *said)
{
    if (said) sb_printf(o, "        const uint32_t own_col = %s[fi].own_col != UINT16_MAX ? (uint32_t)%s[fi].own_col : UINT32_MAX;\n"
                           "        const uint32_t own_sp = %s[fi].own_sp != UINT16_MAX ? (uint32_t)%s[fi].own_sp : UINT32_MAX;\n"
                           "        const uint8_t *const says = purr_filtered_at[a] == UINT16_MAX ? NULL : w->purr_filtered->of[purr_filtered_at[a]].says;\n"
                           "        uint32_t rest = purr_table_live(t);\n"
                           "        if (says) any |= purr_predict_far_said(t, purr_arches[a].columns, %s[fi].far_col, says, own_col, own_sp, near, &rest);\n"
                           "        if (!rest) continue;\n"
                           "        const bool some = rest < purr_table_live(t);\n", said, said, said, said, said);
    if (hier) sb_printf(o, "        const uint32_t nk = arch_kids ? arch_kids[a] : 0u;\n"
                           "        if (nk && nk == purr_table_live(t)) continue;\n"
                           "        const uint64_t skip_mark = %s ? purr_scratch_mark() : 0u;\n"
                           "        %suint64_t *const skip = %s ? purr_predict_far_skip_bits(t->count, %s, kids) : NULL;\n",
                        said ? "nk || some" : "nk", said ? "" : "const ", said ? "nk || some" : "nk", said ? "nk ? arch_head[a] : UINT32_MAX" : "arch_head[a]");
    else if (said) sb_put(o, "        const uint32_t nk = 0u;\n        const uint64_t skip_mark = some ? purr_scratch_mark() : 0u;\n"
                             "        uint64_t *const skip = some ? purr_predict_far_skip_bits(t->count, UINT32_MAX, NULL) : NULL;\n");
    if (said) sb_put(o, "        if (some) purr_predict_far_skip_said(skip, says, t->count);\n");
}

static void gen_far_skip_end(sb *o, const bool said)
{
    sb_printf(o, "        if (nk%s) purr_scratch_reset(skip_mark);\n    }\n", said ? " || some" : "");
}

// What the filters say of a row with a parent, in the loop over those (pass 2): its own answer, or the nearest's above it
static void gen_far_said_above(gen *g, const int hmap, const bool owner_stored)
{
    const program *prog = g->prog;
    const bool parts = far_parts(g);
    sb *o = &g->c;
    sb_printf(o, "            int says = purr_filters_kept(w, (purr_location){a, row});\n"
                 "%s {\n"
                 "                if (!had_said || !purr_entity_equal(kids[ki].parent, said_of)) {\n"
                 "                    had_said = true;\n                    said = -1;\n"
                 "                    purr_entity up = said_of = kids[ki].parent;\n"
                 "                    for (uint32_t depth = 1u; depth < 4096u; depth++) {\n"
                 "                        const purr_location at = purr_entity_location(&w->entities, up);\n"
                 "                        said = purr_filters_kept(w, at);\n"
                 "                        if (said >= 0) break;\n"
                 "                        if (at.archetype < PURR_ARCHETYPE_COUNT ? !arch_kids[at.archetype] : !purr_entity_alive(&w->entities, up)) %s\n"
                 "                        %sup = purr_map%d_cget(&purr_said_links, w->purr_hierarchy.nodes, up).parent;\n%s"
                 "                        if (purr_entity_is_null(up)) break;\n"
                 "                    }\n                }\n                says = said;\n            }\n"
                 "            if (says >= 0) {\n"
                 "                const bool is_far = says == 0;\n                any |= is_far;\n",
              prog->owned_prediction ? "            if (says < 0)" : "            if (says < 0 && box->known) says = purr_filters_say(w, kids[ki].e, box);\n"
                                                                "            else if (says < 0)",
              parts ? "up = (purr_entity){0};" : "break;", parts ? "else " : "", hmap,
              parts ? "                        if (purr_entity_is_null(up)) up = purr_far_whole(w, at);\n" : "");
    if (owner_stored) {
        const decl *od = prog->owner;
        sb_printf(o, "                %s whose;\n"
                     "                if (!is_far && near && purr_load_%s_at(w, (purr_location){a, row}, &whose)) {\n"
                     "                    const int32_t who = purr_player_index(whose.%s);\n"
                     "                    if (who >= 0) purr_players_add(near, (uint32_t)who);\n                }\n",
                  type_cname(od), type_cname(od), field_cname(&od->fields.items[0]));
    }
    sb_put(o, "                purr_table *const st = purr_arch_table(w, a);\n"
              "                const purr_columns *const scols = purr_arches[a].columns;\n"
              "                const uint32_t sc = row >> scols->shift, sr = row & ((1u << scols->shift) - 1u);\n"
              "                if ((((const uint8_t *)purr_table_column(st, scols, sc, far_c1 - 1u))[sr] != 0u) != is_far)\n"
              "                    ((uint8_t *)purr_table_column_mut(st, scols, sc, far_c1 - 1u))[sr] = is_far ? 1u : 0u;\n"
              "                continue;\n            }\n");
}

// A row in the middle of a run (FAR_AGAIN): whose it is, and where the confirmed world has the table
static void gen_far_again_columns(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    sb_put(o, "        const purr_table *const had = purr_arch_table_c(box->known, a);\n");
    const int at = prog->owner ? prog->owner->index : -1;
    if (at >= 0 && comp_stored_count(g, at)) {
        sb_printf(o, "        const uint32_t own_col = purr_comp_col_%s[a] == UINT16_MAX ? UINT32_MAX : purr_comp_col_%s[a];\n"
                     "        const uint32_t own_sp = %s, own_lanes = %du;\n",
                  type_cname(prog->owner), type_cname(prog->owner), comp_sparse(g, at) ? "own_col == UINT32_MAX ? UINT32_MAX : own_col - 1u" : "UINT32_MAX",
                  comp_lanes(prog->owner));
    } else sb_put(o, "        const uint32_t own_col = UINT32_MAX, own_sp = UINT32_MAX, own_lanes = 0u;\n");
}

// ...and what has a parent, which goes by what that's under too, or had one in the confirmed world
static void gen_far_again_row(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    sb_put(o, "PURR_HELPER void purr_far_again_row(purr_world *w, const purr_entity e, const purr_location at, const purr_far_bounds *box, purr_player_set *near)\n{\n"
              "    (void)near;\n"
              "    if (at.archetype >= PURR_ARCHETYPE_COUNT || purr_comp_col_purr_far[at.archetype] == UINT16_MAX) return;\n"
              "    const bool is_far = purr_beyond(w, e, box);\n");
    if (prog->owner && prog->owner->index >= 0 && comp_stored_count(g, prog->owner->index)) {
        const decl *od = prog->owner;
        sb_printf(o, "    %s whose;\n"
                     "    if (!is_far && near && purr_load_%s_at(w, at, &whose)) {\n"
                     "        const int32_t who = purr_player_index(whose.%s);\n"
                     "        if (who >= 0) purr_players_add(near, (uint32_t)who);\n    }\n",
                  type_cname(od), type_cname(od), field_cname(&od->fields.items[0]));
    }
    sb_put(o, "    if (is_far == purr_has_purr_far_at(w, at)) return;\n"
              "    *(uint8_t *)purr_table_cell(purr_arch_table(w, at.archetype), purr_arches[at.archetype].columns, at.row, purr_comp_col_purr_far[at.archetype] - 1u) = is_far ? 1u : 0u;\n"
              "}\n\n");
}

static void gen_far_again_loose(gen *g, const int hmap)
{
    sb_printf(&g->c, "    if (box->known->purr_hierarchy.nodes.live) {\n"
                     "        const purr_world *const q = box->known;\n"
                     "        purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH];\n"
                     "        purr_list_view had, has;\n"
                     "        purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&q->heap;\n"
                     "        purr_list_view_find(&had, q->purr_hierarchy.nodes.entries, sizeof(purr_map%d_entry));\n"
                     "        purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&w->heap;\n"
                     "        purr_list_view_find(&has, w->purr_hierarchy.nodes.entries, sizeof(purr_map%d_entry));\n"
                     "        purr_world_heaps[PURR_IN_MATCH] = match;\n"
                     "        for (uint32_t i = 0u; i < had.count; i++) {\n"
                     "            const uint32_t run = i < has.count ? purr_list_view_shared(&had, &has, i, sizeof(purr_map%d_entry)) : 0u;\n"
                     "            if (run) {\n                i += run - 1u;\n                continue;\n            }\n"
                     "            const purr_map%d_entry *const en = purr_list_view_at(&had, i, sizeof *en);\n"
                     "            if (!en || !purr_map_live(en) || purr_entity_is_null(en->value.parent)) continue;\n"
                     "            if (!purr_entity_alive(&w->entities, en->key) || !purr_entity_is_null(purr_far_parent(w, en->key))) continue;\n"
                     "            purr_far_again_row(w, en->key, purr_entity_location(&w->entities, en->key), box, near);\n"
                     "        }\n    }\n", hmap, hmap, hmap, hmap);
}

// purr_far_parts_go(w, box, near): after the loops, which tag each row by what it has itself, what's part of something goes by
// that. Only what's part of something predicted can have the wrong tag, and with filters what's predicted itself, where one
// says no to what it's part of. Those are few, and asked one by one: again for what's part of one that turned
static void gen_far_parts_pass(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    sb_printf(o, "static void purr_far_parts_go(purr_world *w, const purr_far_bounds *box, purr_player_set *near)\n{\n"
                 "    (void)near;\n"
                 "    const uint64_t mark = purr_scratch_mark();\n"
                 "    purr_far_set *const set = purr_scratch_memory(sizeof *set);\n"
                 "    memset(set, 0, sizeof *set);\n"
                 "    for (uint32_t a = 0u; a < PURR_ARCHETYPE_COUNT; a++) {\n"
                 "        if (purr_comp_col_purr_far[a] != UINT16_MAX) purr_predict_far_near(purr_arch_table_c(w, a), purr_arches[a].columns, purr_comp_col_purr_far[a] - 1u, set);\n"
                 "    }\n"
                 "    for (bool both = %s, more = true; more; both = false) {\n"
                 "        more = false;\n"
                 "        for (uint32_t i = 0u; i < sizeof purr_far_fields / sizeof purr_far_fields[0]; i++) {\n"
                 "            for (uint32_t a = 0u; a < PURR_ARCHETYPE_COUNT; a++) {\n"
                 "                if (!purr_far_part[a] || purr_far_fields[i].col[a] == UINT16_MAX || purr_comp_col_purr_far[a] == UINT16_MAX) continue;\n"
                 "                purr_table *const t = purr_arch_table(w, a);\n"
                 "                const purr_columns *const cols = purr_arches[a].columns;\n"
                 "                const uint32_t far_col = purr_comp_col_purr_far[a] - 1u, first = purr_far_fields[i].col[a] + (uint32_t)purr_far_fields[i].from;\n"
                 "                for (uint32_t row = 0u; (row = purr_predict_far_part(t, cols, far_col, first, set, both, row)) < t->count; row++) {\n"
                 "                    const purr_entity e = *(const purr_entity *)purr_table_get(t, cols, row, 0u);\n"
                 "                    const bool is_far = purr_beyond(w, e, box);\n",
              filters_on(g) ? "true" : "false");
    if (filters_on(g)) { // (Without them one that has an Owner goes by that, and was)
        const decl *od = prog->owner;
        sb_printf(o, "                    %s of;\n"
                     "                    if (!is_far && near && purr_load_%s_at(w, (purr_location){a, row}, &of)) {\n"
                     "                        const int32_t who = purr_player_index(of.%s);\n"
                     "                        if (who >= 0) purr_players_add(near, (uint32_t)who);\n"
                     "                    }\n",
                  type_cname(od), type_cname(od), field_cname(&od->fields.items[0]));
    }
    sb_put(o, "                    if (is_far == (*(const uint8_t *)purr_table_get(t, cols, row, far_col) != 0u)) continue;\n"
              "                    *(uint8_t *)purr_table_cell(t, cols, row, far_col) = is_far ? 1u : 0u;\n"
              "                    if (is_far) continue;\n"
              "                    purr_far_set_add(set, e);\n"
              "                    more = true;\n"
              "                }\n            }\n        }\n    }\n"
              "    purr_scratch_reset(mark);\n}\n\n");
}

// By whole chunks, which a game with filters does where the world has their answers beside it, or each row by itself. _AGAIN is
// that for Prediction.Owned's look in the middle of a run: what's as in the confirmed world, `box->known`, keeps its tags
typedef enum far_way { FAR_BY_CHUNKS, FAR_BY_ROWS, FAR_AGAIN } far_way;

// What goes with what it names, by the tags that has by now: with `arrivals`, only what came from another shard after this
// tick and is this one's to run. The others keep what their run started with, as all that's there does
static void gen_far_goes_tags(gen *g, const char *box, const bool arrivals)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    sb_put(o, "    static const uint16_t purr_far_going[] = {");
    for (int a = 0, n = 0; a < prog->archetypes.count; a++) if (far_goes(g, a)) sb_printf(o, "%s%d", n++ ? ", " : "", a);
    sb_printf(o, "};\n"
                 "    for (uint32_t fi = 0u; fi < sizeof purr_far_going / sizeof purr_far_going[0]; fi++) {\n"
                 "        const uint32_t a = purr_far_going[fi];\n"
                 "        purr_table *const t = purr_arch_table(w, a);\n"
                 "        const purr_columns *const cols = purr_arches[a].columns;\n"
                 "        const uint32_t far_col = purr_comp_col_purr_far[a] - 1u;\n"
                 "        for (uint32_t c = 0u; c < t->chunks; c++) {\n"
                 "            const uint32_t n = purr_table_rows(t, cols->shift, c);\n"
                 "            const purr_entity *const ent = purr_table_column(t, cols, c, 0u);\n"
                 "            const uint8_t *tags = purr_table_column(t, cols, c, far_col);\n"
                 "            for (uint32_t i = 0u; i < n; i++) {\n"
                 "                if (purr_row_gone(&ent[i])) continue;\n"
                 "                const purr_location at = {a, (c << cols->shift) + i};\n%s"
                 "                const bool is_far = !purr_predict_with(w, ent[i], at, %s, true);\n"
                 "                any |= is_far;\n", arrivals ? "                if (purr_has_purr_ghost_at(w, at) || (purr_entity_alive(&p->entities, ent[i]) && !purr_has_purr_ghost(p, ent[i]))) continue;\n" : "", box);
    if (prog->owner && prog->owner->index >= 0 && comp_stored_count(g, prog->owner->index)) {
        const decl *od = prog->owner;
        sb_printf(o, "                %s of;\n"
                     "                if (!is_far && near && purr_load_%s_at(w, at, &of)) {\n"
                     "                    const int32_t who = purr_player_index(of.%s);\n"
                     "                    if (who >= 0) purr_players_add(near, (uint32_t)who);\n                }\n",
                  type_cname(od), type_cname(od), field_cname(&od->fields.items[0]));
    }
    sb_put(o, "                if ((tags[i] != 0u) == is_far) continue;\n"
              "                uint8_t *const own = purr_table_column_mut(t, cols, c, far_col);\n"
              "                own[i] = is_far ? 1u : 0u;\n"
              "                tags = own;\n"
              "            }\n        }\n    }\n");
}

static void gen_predict_far_body(gen *g, const bool box_ptr, const far_way way)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const int far = prog->predict_far->index;
    const bool fast_chunk = way == FAR_BY_CHUNKS, said = fast_chunk && filters_on(g), ranged = prog->predict_range > 0.0;
    const bool goes = far_goes_any(g);
    const bool hier = prog->hierarchy[0] != NULL && way != FAR_BY_ROWS && comp_stored_count(g, far) > 0; // (Or nothing can be far)
    const bool owner_stored = prog->owner && prog->owner->index >= 0 && comp_stored_count(g, prog->owner->index) > 0;
    const bool parts = far_parts(g);
    const int hmap = hier ? prog->hierarchy[0]->fields.items[0].type.decl->index : -1;
    const char *bref = box_ptr ? "box" : "&box";
    const char *bdot = box_ptr ? "box->" : "box.";
    if (hier) {
        // Scan the hierarchy's map once to find which rows actually have a parent.
        // Archetypes and chunks without any parented rows take the exact same fast
        // path as a game without a hierarchy; only parented rows walk up in Pass 2.
        sb_printf(o, "    const uint64_t purr_far_mark = purr_scratch_mark();\n"
                     "    uint32_t *arch_head = NULL, *arch_kids = NULL;\n"
                     "    purr_far_kid *kids = NULL;\n"
                     "    uint32_t kid_count = 0u;\n"
                     "    purr_heaps *const purr_far_saved_match = purr_world_heaps[PURR_IN_MATCH];\n"
                     "    purr_heaps *const purr_far_saved_local = purr_world_heaps[PURR_IN_LOCAL];\n"
                     "    if (w->purr_hierarchy.nodes.live) {\n"
                     "        purr_text_use((purr_heaps *)(uintptr_t)&w->heap, purr_far_saved_local);\n"
                     "        purr_list_view entries;\n"
                     "        purr_list_view_find(&entries, w->purr_hierarchy.nodes.entries, sizeof(purr_map%d_entry));\n"
                     "        if (entries.count) {\n"
                     "            arch_head = purr_scratch_memory((size_t)PURR_ARCHETYPE_COUNT * sizeof *arch_head);\n"
                     "            arch_kids = purr_scratch_memory((size_t)PURR_ARCHETYPE_COUNT * sizeof *arch_kids);\n"
                     "            memset(arch_head, 0xff, (size_t)PURR_ARCHETYPE_COUNT * sizeof *arch_head);\n"
                     "            memset(arch_kids, 0, (size_t)PURR_ARCHETYPE_COUNT * sizeof *arch_kids);\n"
                     "            kids = purr_scratch_memory((size_t)entries.count * sizeof *kids);\n"
                     "            for (uint32_t ei = 0u; ei < entries.count; ei++) {\n"
                     "                const purr_map%d_entry *const en = purr_list_view_at(&entries, ei, sizeof *en);\n"
                     "                if (!en || !purr_map_live(en) || purr_entity_is_null(en->value.parent)) continue;\n"
                     "                const purr_location loc = purr_entity_location(&w->entities, en->key);\n"
                     "                if (loc.archetype >= PURR_ARCHETYPE_COUNT) continue;\n"
                     "                arch_kids[loc.archetype]++;\n%s"
                     "                const uint32_t idx = kid_count++;\n"
                     "                kids[idx] = (purr_far_kid){loc.archetype, loc.row, arch_head[loc.archetype], en->key, en->value.parent};\n"
                     "                arch_head[loc.archetype] = idx;\n"
                     "            }\n"
                     "        }\n"
                     "        purr_text_use(purr_far_saved_match, purr_far_saved_local);\n"
                     "    }\n",
                  hmap, hmap, goes ? "                if (purr_far_goes[loc.archetype]) continue; // (Goes with what it names, below)\n" : "");
    }
    // Whole-chunk lane loops below give the exact same answer as purr_predict_row.
    if (fast_chunk && prog->owned_prediction) {
        typedef struct { uint16_t arch, far_col, own_col, own_sp; } far_own_item;
        VEC(far_own_item) fast = {0};
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (arch_local(g, a) || !arch_stores(g, a, far) || far_goes(g, a)) continue;
            const int far_col = arch_presence(g, a, far);
            int own_col = -1, own_sp = -1;
            const bool has_owner = prog->owner && prog->owner->index >= 0 && arch_stores(g, a, prog->owner->index);
            const bool direct_own = far_direct_owner(g, a, &own_col, &own_sp);
            if (!has_owner) {
                far_own_item it = {(uint16_t)a, (uint16_t)far_col, UINT16_MAX, UINT16_MAX};
                vec_push(fast, it);
            } else if (direct_own) {
                far_own_item it = {(uint16_t)a, (uint16_t)far_col, (uint16_t)own_col,
                                   own_sp >= 0 ? (uint16_t)own_sp : UINT16_MAX};
                vec_push(fast, it);
            }
        }
        if (fast.count) {
            sb_put(o, "    static const struct { uint16_t arch, far_col, own_col, own_sp; } purr_far_fast[] = {\n");
            for (int i = 0; i < fast.count; i++) {
                const far_own_item *it = &fast.items[i];
                sb_printf(o, "%s{%uu, %uu, %uu, %uu},%s", i % 6 ? " " : "        ",
                          it->arch, it->far_col, it->own_col, it->own_sp, i % 6 == 5 ? "\n" : "");
            }
            sb_put(o, "\n    };\n"
                      "    for (uint32_t fi = 0u; fi < sizeof purr_far_fast / sizeof purr_far_fast[0]; fi++) {\n"
                      "        const uint32_t a = purr_far_fast[fi].arch;\n"
                      "        purr_table *const t = purr_arch_table(w, a);\n"
                      "        if (!t->chunks) continue;\n"
                      "        const purr_columns *const cols = purr_arches[a].columns;\n");
            if (hier || said) {
                gen_far_skip_begin(o, hier, said ? "purr_far_fast" : NULL);
                sb_put(o, "        if (purr_far_fast[fi].own_col == UINT16_MAX)\n"
                          "            any |= purr_predict_far_all_skip(t, cols, purr_far_fast[fi].far_col, skip);\n"
                          "        else\n"
                          "            any |= purr_predict_far_owned_col_skip(t, cols, purr_far_fast[fi].far_col, purr_far_fast[fi].own_col,\n"
                          "                                                    purr_far_fast[fi].own_sp != UINT16_MAX ? (uint32_t)purr_far_fast[fi].own_sp : UINT32_MAX, player, near, skip);\n");
                gen_far_skip_end(o, said);
            } else {
                sb_put(o, "        if (purr_far_fast[fi].own_col == UINT16_MAX)\n"
                          "            any |= purr_predict_far_all(t, cols, purr_far_fast[fi].far_col);\n"
                          "        else\n"
                          "            any |= purr_predict_far_owned_col(t, cols, purr_far_fast[fi].far_col, purr_far_fast[fi].own_col,\n"
                          "                                               purr_far_fast[fi].own_sp != UINT16_MAX ? (uint32_t)purr_far_fast[fi].own_sp : UINT32_MAX, player, near);\n"
                          "    }\n");
            }
        }
    } else if (fast_chunk && !prog->owned_prediction) {
        typedef struct { uint16_t arch, far_col, col_x, own_col, own_sp; uint8_t dims; } far_box_item;
        typedef struct { uint16_t arch, far_col, own_col, own_sp; } far_none_item;
        VEC(far_box_item) fast = {0};
        VEC(far_none_item) none = {0};
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (arch_local(g, a) || !arch_stores(g, a, far) || far_goes(g, a)) continue;
            const int far_col = arch_presence(g, a, far);
            int own_col = -1, own_sp = -1, col_x = 0, dims = 0, unused = 0;
            const bool has_owner = prog->owner && prog->owner->index >= 0 && arch_stores(g, a, prog->owner->index);
            const bool direct_own = far_direct_owner(g, a, &own_col, &own_sp);
            if (!has_owner || direct_own) {
                if (ranged && far_pos_lanes_f32(g, a, &col_x, &dims)) {
                    far_box_item it = {(uint16_t)a, (uint16_t)far_col, (uint16_t)col_x,
                                       direct_own ? (uint16_t)own_col : UINT16_MAX,
                                       (direct_own && own_sp >= 0) ? (uint16_t)own_sp : UINT16_MAX, (uint8_t)dims};
                    vec_push(fast, it);
                } else if (!ranged || far_source(g, a, &unused) == FAR_NOWHERE) { // (Without a range filters alone leave things out)
                    far_none_item it = {(uint16_t)a, (uint16_t)far_col,
                                        direct_own ? (uint16_t)own_col : UINT16_MAX,
                                        (direct_own && own_sp >= 0) ? (uint16_t)own_sp : UINT16_MAX};
                    vec_push(none, it);
                }
            }
        }
        if (fast.count) {
            sb_put(o, "    static const struct { uint16_t arch, far_col, col_x, own_col, own_sp; uint8_t dims; } purr_far_fast[] = {\n");
            for (int i = 0; i < fast.count; i++) {
                const far_box_item *it = &fast.items[i];
                sb_printf(o, "%s{%uu, %uu, %uu, %uu, %uu, %uu},%s", i % 4 ? " " : "        ",
                          it->arch, it->far_col, it->col_x, it->own_col, it->own_sp, it->dims, i % 4 == 3 ? "\n" : "");
            }
            sb_printf(o, "\n    };\n"
                         "    const uint64_t since = %ssince, clock = since ? w->purr_identity_clock : 0u;\n"
                         "    for (uint32_t fi = 0u; fi < sizeof purr_far_fast / sizeof purr_far_fast[0]; fi++) {\n"
                         "        const uint32_t a = purr_far_fast[fi].arch;\n"
                         "        purr_table *const t = purr_arch_table(w, a);\n"
                         "        if (!t->chunks) continue;\n",
                      bdot);
            if (hier || said) {
                gen_far_skip_begin(o, hier, said ? "purr_far_fast" : NULL);
                sb_printf(o, "        any |= purr_predict_far_box_f32_skip(t, purr_arches[a].columns, purr_far_fast[fi].far_col,\n"
                             "                                             purr_far_fast[fi].col_x, purr_far_fast[fi].dims, %splaced, %slo, %shi, since, clock,\n"
                             "                                             purr_far_fast[fi].own_col != UINT16_MAX ? (uint32_t)purr_far_fast[fi].own_col : UINT32_MAX,\n"
                             "                                             purr_far_fast[fi].own_sp != UINT16_MAX ? (uint32_t)purr_far_fast[fi].own_sp : UINT32_MAX, near, skip);\n",
                          bdot, bdot, bdot);
                gen_far_skip_end(o, said);
            } else {
                sb_printf(o, "        any |= purr_predict_far_box_f32(t, purr_arches[a].columns, purr_far_fast[fi].far_col,\n"
                             "                                        purr_far_fast[fi].col_x, purr_far_fast[fi].dims, %splaced, %slo, %shi, since, clock,\n"
                             "                                        purr_far_fast[fi].own_col != UINT16_MAX ? (uint32_t)purr_far_fast[fi].own_col : UINT32_MAX,\n"
                             "                                        purr_far_fast[fi].own_sp != UINT16_MAX ? (uint32_t)purr_far_fast[fi].own_sp : UINT32_MAX, near);\n"
                             "    }\n",
                          bdot, bdot, bdot);
            }
        }
        if (none.count) {
            sb_put(o, "    static const struct { uint16_t arch, far_col, own_col, own_sp; } purr_far_none[] = {\n");
            for (int i = 0; i < none.count; i++) {
                const far_none_item *it = &none.items[i];
                sb_printf(o, "%s{%uu, %uu, %uu, %uu},%s", i % 6 ? " " : "        ",
                          it->arch, it->far_col, it->own_col, it->own_sp, i % 6 == 5 ? "\n" : "");
            }
            sb_put(o, "\n    };\n"
                      "    for (uint32_t fi = 0u; fi < sizeof purr_far_none / sizeof purr_far_none[0]; fi++) {\n"
                      "        const uint32_t a = purr_far_none[fi].arch;\n"
                      "        purr_table *const t = purr_arch_table(w, a);\n"
                      "        if (!t->chunks) continue;\n");
            if (hier || said) {
                gen_far_skip_begin(o, hier, said ? "purr_far_none" : NULL);
                sb_put(o, "        (void)purr_predict_far_none_skip(t, purr_arches[a].columns, purr_far_none[fi].far_col,\n"
                          "                                         purr_far_none[fi].own_col != UINT16_MAX ? (uint32_t)purr_far_none[fi].own_col : UINT32_MAX,\n"
                          "                                         purr_far_none[fi].own_sp != UINT16_MAX ? (uint32_t)purr_far_none[fi].own_sp : UINT32_MAX, near, skip);\n");
                gen_far_skip_end(o, said);
            } else {
                sb_put(o, "        (void)purr_predict_far_none_skip(t, purr_arches[a].columns, purr_far_none[fi].far_col,\n"
                          "                                         purr_far_none[fi].own_col != UINT16_MAX ? (uint32_t)purr_far_none[fi].own_col : UINT32_MAX,\n"
                          "                                         purr_far_none[fi].own_sp != UINT16_MAX ? (uint32_t)purr_far_none[fi].own_sp : UINT32_MAX, near, NULL);\n"
                          "    }\n");
            }
        }
    }
    VEC(uint16_t) slow_far = {0};
    VEC(uint16_t) always_near_own = {0};
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a) || far_goes(g, a)) continue;
        if (arch_stores(g, a, far)) {
            int own_col = -1, own_sp = -1, col_x = 0, dims = 0, unused = 0;
            const bool has_owner = prog->owner && prog->owner->index >= 0 && arch_stores(g, a, prog->owner->index);
            const bool direct_own = far_direct_owner(g, a, &own_col, &own_sp);
            if (fast_chunk && prog->owned_prediction && (!has_owner || direct_own)) continue;
            if (fast_chunk && !prog->owned_prediction && (!has_owner || direct_own)
                && (!ranged || far_pos_lanes_f32(g, a, &col_x, &dims) || far_source(g, a, &unused) == FAR_NOWHERE)) continue;
            vec_push(slow_far, (uint16_t)a);
        } else if (prog->input && prog->owner && prog->owner->index >= 0 && arch_stores(g, a, prog->owner->index)) {
            vec_push(always_near_own, (uint16_t)a);
        }
    }
    if (slow_far.count) {
        sb_put(o, "    static const uint16_t purr_far_slow[] = {");
        for (int i = 0; i < slow_far.count; i++) sb_printf(o, "%s%uu", i ? ", " : "", slow_far.items[i]);
        sb_put(o, "};\n"
                  "    for (uint32_t fi = 0u; fi < sizeof purr_far_slow / sizeof purr_far_slow[0]; fi++) {\n"
                  "        const uint32_t a = purr_far_slow[fi];\n"
                  "        purr_table *const t = purr_arch_table(w, a);\n"
                  "        if (!t->chunks) continue;\n"
                  "        const purr_columns *const cols = purr_arches[a].columns;\n"
                  "        const uint8_t sh = purr_arches[a].shift;\n"
                  "        const uint32_t far_col = purr_comp_col_purr_far[a] - 1u;\n");
        if (hier) gen_far_skip_begin(o, true, NULL);
        if (way == FAR_AGAIN) gen_far_again_columns(g);
        sb_printf(o, "        for (uint32_t c = 0u; c < t->chunks; c++) {\n"
                     "%s"
                     "            const uint32_t n = purr_table_rows(t, sh, c);\n"
                     "            const purr_entity *const ent = purr_table_column(t, cols, c, 0u);\n"
                     "            const uint8_t *const tags = purr_table_column(t, cols, c, far_col);\n"
                     "            uint8_t *tags_rw = NULL;\n"
                     "            for (uint32_t i = 0u; i < n; i++) {\n"
                     "                if (purr_row_gone(&ent[i])) continue;\n%s"
                     "                const bool is_far = purr_beyond(w, ent[i], %s);\n"
                     "                any |= is_far;\n",
                  way == FAR_AGAIN ? "            if (purr_predict_same_chunk(t, had, cols, c, own_sp, own_col, own_col == UINT32_MAX ? 0u : own_lanes)) continue;\n" : "",
                  hier ? "                if (skip) { const uint32_t row = (c << sh) + i; if (skip[row >> 6] >> (row & 63u) & 1u) continue; }\n" : "",
                  bref);
        if (owner_stored) {
            const decl *od = prog->owner;
            sb_printf(o, "                if (!is_far && near) {\n"
                         "                    %s of;\n"
                         "                    if (purr_load_%s_at(w, (purr_location){a, (c << sh) + i}, &of)) {\n"
                         "                        const int32_t who = purr_player_index(of.%s);\n"
                         "                        if (who >= 0) purr_players_add(near, (uint32_t)who);\n"
                         "                    }\n                }\n",
                      type_cname(od), type_cname(od), field_cname(&od->fields.items[0]));
        }
        sb_printf(o, "                if ((tags[i] != 0u) == is_far) continue;\n"
                     "                if (!tags_rw) tags_rw = purr_table_column_mut(t, cols, c, far_col);\n"
                     "                tags_rw[i] = is_far ? 1u : 0u;\n"
                     "            }\n        }\n%s    }\n",
                  hier ? "        if (nk) purr_scratch_reset(skip_mark);\n" : "");
    }
    if (hier) {
        // Pass 2: tag only the rows that have a parent, walking up with a cached map view
        // and reusing the last parent's answer across sibling children.
        sb_put(o, "    if (kid_count) {\n"
                  "        purr_text_use((purr_heaps *)(uintptr_t)&w->heap, purr_far_saved_local);\n");
        if (said) sb_put(o, "        purr_map_view purr_said_links;\n        purr_map_view_none(&purr_said_links);\n"
                            "        purr_entity said_of = {0};\n        bool had_said = false;\n        int said = -1;\n");
        if (way == FAR_AGAIN) {
            sb_put(o, "        for (uint32_t ki = 0u; ki < kid_count; ki++) purr_far_again_row(w, kids[ki].e, (purr_location){kids[ki].arch, kids[ki].row}, box, near);\n");
        } else if (!prog->owned_prediction && !ranged) { // Only by what the filters say
            sb_put(o, "        for (uint32_t ki = 0u; ki < kid_count; ki++) {\n"
                      "            const uint32_t a = kids[ki].arch, row = kids[ki].row;\n"
                      "            const uint16_t far_c1 = purr_comp_col_purr_far[a];\n"
                      "            if (far_c1 == UINT16_MAX) continue;\n");
            gen_far_said_above(g, hmap, owner_stored);
            sb_put(o, "            uint8_t *const tag = purr_table_column_mut(purr_arch_table(w, a), purr_arches[a].columns, row >> purr_arches[a].shift, far_c1 - 1u);\n"
                      "            tag[row & ((1u << purr_arches[a].shift) - 1u)] = 0u;\n        }\n");
        } else if (prog->owned_prediction) {
            if (owner_stored) {
                const decl *od = prog->owner;
                sb_printf(o, "        purr_map_view purr_far_links;\n"
                             "        purr_map_view_none(&purr_far_links);\n"
                             "        purr_entity last_parent = {0};\n"
                             "        bool have_last = false, last_far = true;\n"
                             "        for (uint32_t ki = 0u; ki < kid_count; ki++) {\n"
                             "            const uint32_t a = kids[ki].arch, row = kids[ki].row;\n"
                             "            const uint16_t far_c1 = purr_comp_col_purr_far[a];\n"
                             "            if (far_c1 == UINT16_MAX) continue;\n");
                if (said) gen_far_said_above(g, hmap, owner_stored);
                sb_printf(o, "            bool is_far = true, own_found = false;\n"
                             "            %s of;\n"
                             "            if (purr_comp_col_%s[a] != UINT16_MAX && purr_load_%s_at(w, (purr_location){a, row}, &of)) {\n"
                             "                is_far = !purr_player_equal(of.%s, player);\n"
                             "                own_found = true;\n"
                             "            } else if (have_last && purr_entity_equal(kids[ki].parent, last_parent)) {\n"
                             "                is_far = last_far;\n"
                             "            } else {\n"
                             "                purr_entity at = kids[ki].parent;\n"
                             "                for (uint32_t depth = 1u; depth < 4096u; depth++) {\n"
                             "                    const purr_location aloc = purr_entity_location(&w->entities, at);\n"
                             "                    if (aloc.archetype < PURR_ARCHETYPE_COUNT) {\n"
                             "                        if (purr_comp_col_%s[aloc.archetype] != UINT16_MAX) {\n"
                             "                            %s aof;\n"
                             "                            if (purr_load_%s_at(w, aloc, &aof)) { is_far = !purr_player_equal(aof.%s, player); break; }\n"
                             "                        }\n"
                             "%s"
                             "                    } else if (aloc.archetype == PURR_ARCHETYPE_NONE && !purr_entity_alive(&w->entities, at)) {\n"
                             "                        break;\n"
                             "                    }\n"
                             "                    at = purr_map%d_cget(&purr_far_links, w->purr_hierarchy.nodes, at).parent;\n%s"
                             "                    if (purr_entity_is_null(at)) break;\n"
                             "                }\n"
                             "                last_parent = kids[ki].parent;\n"
                             "                last_far = is_far;\n"
                             "                have_last = true;\n"
                             "            }\n"
                             "            any |= is_far;\n"
                             "            if (!is_far && near && own_found) {\n"
                             "                const int32_t who = purr_player_index(of.%s);\n"
                             "                if (who >= 0) purr_players_add(near, (uint32_t)who);\n"
                             "            }\n"
                             "            purr_table *const t = purr_arch_table(w, a);\n"
                             "            const purr_columns *const cols = purr_arches[a].columns;\n"
                             "            const uint8_t sh = purr_arches[a].shift;\n"
                             "            const uint32_t c = row >> sh, r = row & ((1u << sh) - 1u), far_col = (uint32_t)(far_c1 - 1u);\n"
                             "            const uint8_t *const tags = purr_table_column(t, cols, c, far_col);\n"
                             "            if ((tags[r] != 0u) != is_far) ((uint8_t *)purr_table_column_mut(t, cols, c, far_col))[r] = is_far ? 1u : 0u;\n"
                             "        }\n",
                          type_cname(od), type_cname(od), type_cname(od), field_cname(&od->fields.items[0]),
                          type_cname(od), type_cname(od), type_cname(od), field_cname(&od->fields.items[0]),
                          parts ? "                        if (!arch_kids[aloc.archetype]) {\n"
                                  "                            at = purr_far_whole(w, aloc);\n"
                                  "                            if (purr_entity_is_null(at)) break;\n"
                                  "                            continue;\n                        }\n"
                                : "                        if (!arch_kids[aloc.archetype]) break;\n",
                          hmap, parts ? "                    if (purr_entity_is_null(at)) at = purr_far_whole(w, aloc);\n" : "",
                          field_cname(&od->fields.items[0]));
            } else {
                sb_put(o, "        for (uint32_t ki = 0u; ki < kid_count; ki++) {\n"
                          "            const uint32_t a = kids[ki].arch, row = kids[ki].row;\n"
                          "            const uint16_t far_c1 = purr_comp_col_purr_far[a];\n"
                          "            if (far_c1 == UINT16_MAX) continue;\n");
                if (said) gen_far_said_above(g, hmap, owner_stored);
                sb_put(o, "            any = true;\n"
                          "            purr_table *const t = purr_arch_table(w, a);\n"
                          "            const purr_columns *const cols = purr_arches[a].columns;\n"
                          "            const uint8_t sh = purr_arches[a].shift;\n"
                          "            const uint32_t c = row >> sh, r = row & ((1u << sh) - 1u), far_col = (uint32_t)(far_c1 - 1u);\n"
                          "            const uint8_t *const tags = purr_table_column(t, cols, c, far_col);\n"
                          "            if (!tags[r]) ((uint8_t *)purr_table_column_mut(t, cols, c, far_col))[r] = 1u;\n"
                          "        }\n");
            }
        } else {
            sb_printf(o, "        purr_map_view purr_far_links;\n"
                         "        purr_map_view_none(&purr_far_links);\n"
                         "        const uint64_t since = %ssince, clock = since ? w->purr_identity_clock : 0u;\n"
                         "        const bool keep_born = since && clock > 1u;\n"
                         "        purr_entity last_parent = {0};\n"
                         "        bool have_last = false, last_far = false;\n"
                         "        for (uint32_t ki = 0u; ki < kid_count; ki++) {\n"
                         "            const uint32_t a = kids[ki].arch, row = kids[ki].row;\n"
                         "            const uint16_t far_c1 = purr_comp_col_purr_far[a];\n"
                         "            if (far_c1 == UINT16_MAX) continue;\n", bdot);
            if (said) gen_far_said_above(g, hmap, owner_stored);
            sb_printf(o, "            bool root_far = false;\n"
                         "            if (%splaced%s) {\n"
                         "                if (have_last && purr_entity_equal(kids[ki].parent, last_parent)) {\n"
                         "                    root_far = last_far;\n"
                         "                } else {\n"
                         "                    purr_entity root = kids[ki].parent;\n"
                         "                    purr_location rloc = purr_entity_location(&w->entities, root);\n"
                         "                    uint32_t depth = 1u;\n"
                         "                    for (; depth < 4096u; depth++) {\n"
                         "                        if (rloc.archetype < PURR_ARCHETYPE_COUNT) {\n"
                         "                            if (!arch_kids[rloc.archetype]) break;\n"
                         "                        } else if (rloc.archetype == PURR_ARCHETYPE_NONE && !purr_entity_alive(&w->entities, root)) {\n"
                         "                            break;\n"
                         "                        }\n"
                         "                        const purr_entity up = purr_map%d_cget(&purr_far_links, w->purr_hierarchy.nodes, root).parent;\n"
                         "                        if (purr_entity_is_null(up)) break;\n"
                         "                        root = up;\n"
                         "                        rloc = purr_entity_location(&w->entities, root);\n"
                         "                    }\n"
                         "                    if (rloc.archetype < PURR_ARCHETYPE_COUNT) {\n"
                         "                        const uint8_t kind = purr_far_pos[rloc.archetype].kind;\n"
                         "                        if (kind == 2u || kind == 3u) {\n"
                         "                            const purr_table *const rt = purr_arch_table_c(w, rloc.archetype);\n"
                         "                            const purr_columns *const rcols = purr_arches[rloc.archetype].columns;\n"
                         "                            const uint8_t rsh = purr_arches[rloc.archetype].shift;\n"
                         "                            const uint32_t rc = rloc.row >> rsh, rr = rloc.row & ((1u << rsh) - 1u), col_x = purr_far_pos[rloc.archetype].col_x;\n"
                         "                            const double x = (double)((const float *)purr_table_column(rt, rcols, rc, col_x))[rr];\n"
                         "                            const double y = (double)((const float *)purr_table_column(rt, rcols, rc, col_x + 1u))[rr];\n"
                         "                            const double z = kind >= 3u ? (double)((const float *)purr_table_column(rt, rcols, rc, col_x + 2u))[rr] : 0.0;\n"
                         "                            root_far = !(x >= %slo[0] && x <= %shi[0] && y >= %slo[1] && y <= %shi[1] && z >= %slo[2] && z <= %shi[2]);\n"
                         "                        } else if (kind > 3u) {\n"
                         "                            double p[3];\n"
                         "                            if (purr_shard_where(w, root, p))\n"
                         "                                root_far = !(p[0] >= %slo[0] && p[0] <= %shi[0] && p[1] >= %slo[1] && p[1] <= %shi[1] && p[2] >= %slo[2] && p[2] <= %shi[2]);\n"
                         "                        }\n"
                         "                    }\n"
                         "                    last_parent = kids[ki].parent;\n"
                         "                    last_far = root_far;\n"
                         "                    have_last = true;\n"
                         "                }\n"
                         "            }\n"
                         "            purr_table *const t = purr_arch_table(w, a);\n"
                         "            const purr_columns *const cols = purr_arches[a].columns;\n"
                         "            const uint8_t sh = purr_arches[a].shift;\n"
                         "            const uint32_t c = row >> sh, r = row & ((1u << sh) - 1u), far_col = (uint32_t)(far_c1 - 1u);\n"
                         "            const uint8_t *const tags = purr_table_column(t, cols, c, far_col);\n"
                         "            bool is_far = root_far;\n"
                         "            if (is_far && keep_born && !tags[r] && kids[ki].e.birth >= since && kids[ki].e.birth + 1u < clock) is_far = false;\n"
                         "            any |= is_far;\n",
                      bdot, said ? " && purr_far_has_place[a]" : "", hmap, bdot, bdot, bdot, bdot, bdot, bdot, bdot, bdot, bdot, bdot, bdot, bdot);
            if (owner_stored) {
                const decl *od = prog->owner;
                sb_printf(o, "            if (!is_far && near && purr_comp_col_%s[a] != UINT16_MAX) {\n"
                             "                %s of;\n"
                             "                if (purr_load_%s_at(w, (purr_location){a, row}, &of)) {\n"
                             "                    const int32_t who = purr_player_index(of.%s);\n"
                             "                    if (who >= 0) purr_players_add(near, (uint32_t)who);\n"
                             "                }\n            }\n",
                          type_cname(od), type_cname(od), type_cname(od), field_cname(&od->fields.items[0]));
            }
            sb_put(o, "            if ((tags[r] != 0u) != is_far) ((uint8_t *)purr_table_column_mut(t, cols, c, far_col))[r] = is_far ? 1u : 0u;\n"
                      "        }\n");
        }
        sb_put(o, "        purr_text_use(purr_far_saved_match, purr_far_saved_local);\n"
                  "    }\n"
                  "    purr_scratch_reset(purr_far_mark);\n");
        if (way == FAR_AGAIN) gen_far_again_loose(g, hmap);
    }
    if (parts && way != FAR_BY_ROWS && comp_stored_count(g, far) > 0) sb_printf(o, "    purr_far_parts_go(w, %s, near);\n", bref);
    if (goes) gen_far_goes_tags(g, bref, false);
    if (always_near_own.count) {
        const decl *od = prog->owner;
        sb_put(o, "    if (near) {\n        static const uint16_t purr_near_own[] = {");
        for (int i = 0; i < always_near_own.count; i++) sb_printf(o, "%s%uu", i ? ", " : "", always_near_own.items[i]);
        sb_printf(o, "};\n"
                     "        for (uint32_t fi = 0u; fi < sizeof purr_near_own / sizeof purr_near_own[0]; fi++) {\n"
                     "            const uint32_t a = purr_near_own[fi];\n"
                     "            const purr_table *const t = purr_arch_table_c(w, a);\n"
                     "            if (!t->chunks) continue;\n"
                     "            const purr_columns *const cols = purr_arches[a].columns;\n"
                     "            const uint8_t sh = purr_arches[a].shift;\n");
        if (way == FAR_AGAIN) gen_far_again_columns(g);
        sb_printf(o, "            for (uint32_t c = 0u; c < t->chunks; c++) {\n"
                     "%s"
                     "                const uint32_t n = purr_table_rows(t, sh, c);\n"
                     "                const purr_entity *const ent = purr_table_column(t, cols, c, 0u);\n"
                     "                for (uint32_t i = 0u; i < n; i++) {\n"
                     "                    if (purr_row_gone(&ent[i])) continue;\n"
                     "                    %s of;\n"
                     "                    if (purr_load_%s_at(w, (purr_location){a, (c << sh) + i}, &of)) {\n"
                     "                        const int32_t who = purr_player_index(of.%s);\n"
                     "                        if (who >= 0) purr_players_add(near, (uint32_t)who);\n"
                     "                    }\n                }\n            }\n        }\n    }\n",
                  way == FAR_AGAIN ? "                if (purr_predict_same_chunk(t, had, cols, c, own_sp, own_col, own_col == UINT32_MAX ? 0u : own_lanes)) continue;\n" : "",
                  type_cname(od), type_cname(od), field_cname(&od->fields.items[0]));
    }
    if (asks_any_input(prog)) sb_put(o, "    for (uint32_t i = 0; near && i < PURR_GAME_PLAYERS; i++) purr_players_add(near, i); // A camera is anyone's\n");
    if (match_waits(g)) sb_put(o, "    if (w->purr_waiting.far_skipped) purr_waits_free(&w->purr_waiting);\n");
    sb_put(o, "    (void)near;\n    w->purr_predicting = true;\n");
}

// An entity the tick made, in a loop over those: with `goes`, only what goes with what it names, which has its tag by then
static void gen_far_born(gen *g, const bool goes)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    sb_printf(o, "                const purr_entity_slot *s = purr_entity_slot_of(&w->entities, i);\n"
                 "                const uint32_t a = s->archetype;\n"
                 "                if (a < PURR_ARCHETYPE_COUNT%s) {\n"
                 "                    const uint32_t col = purr_comp_col_purr_far[a];\n"
                 "                    if (col != UINT16_MAX && %s) {\n"
                 "                        *(uint8_t *)purr_table_cell(purr_arch_table(w, a), purr_arches[a].columns, s->row, col - 1u) = 1u;\n"
                 "                    }", goes ? " && purr_far_goes[a]" : far_goes_any(g) ? " && !purr_far_goes[a]" : "",
              goes ? "!purr_predict_with(w, s->entity, (purr_location){a, s->row}, &box, true)" : "purr_beyond_slot(w, s, &box)");
    if (prog->input && prog->owner && prog->owner->index >= 0) {
        const char *name = type_cname(prog->owner);
        sb_printf(o, " else if (near) {\n"
                     "                        %s of;\n"
                     "                        if (purr_load_%s_at(w, (purr_location){a, s->row}, &of)) {\n"
                     "                            const int32_t who = purr_player_index(of.%s);\n"
                     "                            if (who >= 0) purr_players_add(near, (uint32_t)who);\n"
                     "                        }\n                    }",
                  name, name, field_cname(&prog->owner->fields.items[0]));
    }
    sb_put(o, "\n                }\n");
}

static void gen_predict_far(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    if (!predicts_near(g)) return;
    const int far = prog->predict_far->index;
    const bool stored = comp_stored_count(g, far) > 0; // Something can be far
    const bool globals = prediction_plan_of(g)->skips_globals;
    if (stored && far_parts(g)) gen_far_parts_pass(g);
    if (stored && !prog->owned_prediction) {
        sb_put(o, "PURR_HELPER bool purr_predict_far_run(purr_world *w, const purr_far_bounds *box, const purr_player_id player, purr_player_set *near)\n{\n"
                  "    bool any = false;\n    (void)w; (void)box; (void)player;\n");
        gen_predict_far_body(g, true, filters_on(g) ? FAR_BY_ROWS : FAR_BY_CHUNKS);
        if (filters_on(g)) {
            sb_put(o, "    return any;\n}\n\n"
                      "// The same where the filters' answers are beside the world\n"
                      "PURR_HELPER bool purr_predict_far_start(purr_world *w, const purr_far_bounds *box, const purr_player_id player, purr_player_set *near)\n{\n"
                      "    bool any = false;\n    (void)box; (void)player;\n");
            gen_predict_far_body(g, true, FAR_BY_CHUNKS);
        }
        sb_put(o, "    return any;\n}\n\n"
                  "static bool purr_game_predict_far(void *world, const purr_player_id player, purr_player_set *near)\n{\n"
                  "    purr_world *w = world;\n");
        sb_put(o, "    const purr_far_bounds box = purr_far_bounds_of(w, player);\n");
        if (filters_on(g) && sharded(g)) sb_put(o, "    purr_filters_arrived(w, &box);\n");
        if (filters_on(g) && prog->predict_range <= 0.0 && !globals) {
            sb_put(o, "    if (w->purr_filtered && !w->purr_filtered->left_out) { // No filter says no, and the rest is predicted\n"
                      "        purr_filtered_share(&w->purr_filtered, NULL);\n        w->purr_predicting = true;\n        return false;\n    }\n");
        }
        sb_put(o, filters_on(g) ? "    const bool any = w->purr_filtered ? purr_predict_far_start(w, &box, player, near) : purr_predict_far_run(w, &box, player, near);\n"
                                : "    const bool any = purr_predict_far_run(w, &box, player, near);\n");
        if (filters_on(g)) sb_put(o, "    purr_filtered_share(&w->purr_filtered, NULL); // Its tags say it from here on\n");
        if (globals) sb_put(o, "    (void)any;\n    return true; // Work can be excluded even without a far entity.\n}\n\n");
        else sb_put(o, "    return any;\n}\n\n");
        sb_put(o, "static bool purr_game_predict_ahead(void *world, const void *confirmed, purr_player_id player, purr_player_set *near)\n{\n"
                  "    purr_world *w = world;\n    const purr_world *q = confirmed;\n");
        if (filters_on(g)) { // As below, by what the filters said of the confirmed world
            if (prog->predict_range <= 0.0 && !sharded(g) && !globals) {
                sb_put(o, "    if (!(q->purr_filtered && q->purr_filtered->left_out) && w->entities.key_clock + 1u < w->purr_identity_clock) {\n"
                          "        w->purr_predicting = true; // Nothing was born, and no filter says no\n        return false;\n    }\n");
            }
            sb_put(o, "    purr_far_bounds box = purr_far_bounds_of(w, player);\n    box.tagged = true;\n    box.known = q;\n");
            if (prog->predict_range > 0.0) {
                sb_put(o, "    const bool born = w->entities.key_clock >= q->purr_identity_clock;\n"
                          "    if (born && w->purr_identity_clock > q->purr_identity_clock + 1u) box.since = q->purr_identity_clock;\n");
            }
            sb_put(o, "    purr_filtered_share(&w->purr_filtered, NULL);\n"
                      "    if (q->purr_filtered) w->purr_filtered = purr_filters_carried(w, q);\n"
                      "    purr_filters_arrived(w, &box);\n"
                      "    const bool any = w->purr_filtered ? purr_predict_far_start(w, &box, player, near) : purr_predict_far_run(w, &box, player, near);\n"
                      "    purr_filtered_share(&w->purr_filtered, NULL);\n");
            if (globals) sb_put(o, "    (void)any;\n");
            sb_put(o, globals ? "    return true;\n}\n\n" : prog->predict_range > 0.0 ? "    return any || born;\n}\n\n" : "    return any;\n}\n\n");
        } else sb_put(o, "    if (w->entities.key_clock < q->purr_identity_clock) return purr_game_predict_far(w, player, near);\n"
                  "    // Fix the set at the first pending birth even if nothing else is far. Its next tick may leave range.\n"
                  "    if (w->purr_identity_clock <= q->purr_identity_clock + 1u) {\n"
                  "        purr_game_predict_far(w, player, near);\n        return true;\n    }\n"
                  "    const purr_far_bounds box = purr_far_ahead_of(w, q, player);\n"
                  "    (void)purr_predict_far_run(w, &box, player, near);\n"
                  "    return true;\n}\n\n");
    } else if (filters_on(g)) { // Prediction.Owned
        sb_put(o, "PURR_HELPER void purr_predict_far_run(purr_world *w, const purr_far_bounds *box, const purr_player_id player, purr_player_set *near)\n{\n"
                  "    bool any = false;\n    (void)w; (void)box; (void)player;\n");
        gen_predict_far_body(g, true, FAR_BY_ROWS);
        sb_put(o, "    (void)any;\n}\n\n"
                  "// The same where the filters' answers are beside the world\n"
                  "PURR_HELPER void purr_predict_far_start(purr_world *w, const purr_far_bounds *box, const purr_player_id player, purr_player_set *near)\n{\n"
                  "    bool any = false;\n    (void)box; (void)player;\n");
        gen_predict_far_body(g, true, FAR_BY_CHUNKS);
        sb_put(o, "    (void)any;\n}\n\n");
        if (prog->hierarchy[0]) gen_far_again_row(g);
        sb_put(o, "// ...and again in the middle of a run, as far as it's another world than the confirmed one\n"
                  "PURR_HELPER void purr_predict_far_again(purr_world *w, const purr_far_bounds *box, purr_player_set *near)\n{\n"
                  "    bool any = false;\n");
        gen_predict_far_body(g, true, FAR_AGAIN);
        sb_printf(o, "    (void)any;\n}\n\n"
                  "static bool purr_game_predict_far(void *world, const purr_player_id player, purr_player_set *near)\n{\n"
                  "    purr_world *w = world;\n    const purr_far_bounds box = purr_far_bounds_of(w, player);\n"
                  "%s"
                  "    if (w->purr_filtered) purr_predict_far_start(w, &box, player, near);\n"
                  "    else purr_predict_far_run(w, &box, player, near);\n"
                  "    purr_filtered_share(&w->purr_filtered, NULL); // Its tags say it from here on\n"
                  "    return true; // Work can be excluded even without a far entity.\n}\n\n"
                  "static bool purr_game_predict_ahead(void *world, const void *confirmed, purr_player_id player, purr_player_set *near)\n{\n"
                  "    purr_world *w = world;\n    purr_far_bounds box = purr_far_bounds_of(w, player);\n"
                  "    box.tagged = true;\n    box.known = confirmed;\n"
                  "    purr_predict_far_again(w, &box, near);\n    return true;\n}\n\n",
                  sharded(g) ? "    purr_filters_arrived(w, &box);\n" : "");
    } else {
        sb_put(o, "static bool purr_game_predict_far(void *world, const purr_player_id player, purr_player_set *near)\n{\n"
                  "    purr_world *w = world;\n    bool any = false;\n    (void)w;\n    (void)player;\n");
        if (stored) sb_put(o, "    const purr_far_bounds box = purr_far_bounds_of(w, player);\n    (void)box;\n");
        gen_predict_far_body(g, false, FAR_BY_CHUNKS);
        if (globals || prog->owned_prediction) sb_put(o, "    (void)any;\n    return true; // Work can be excluded even without a far entity.\n}\n\n");
        else sb_put(o, "    return any;\n}\n\n");
    }
    if (stored || globals) {
        sb_put(o, "static bool purr_game_predict_born(void *world, const void *prev, purr_player_id player, purr_player_set *near)\n{\n"
                  "    purr_world *w = world;\n    (void)prev; (void)near; (void)player;\n"
                  "    w->purr_predicting = true; // The following tick can reuse this set.\n");
        if (stored) {
            sb_put(o, "    const uint64_t born = w->purr_identity_clock - 1u;\n"
                      "    if (born && w->entities.key_clock == born) {\n"
                      "        purr_born_iter it;\n"
                      "        purr_entities_born_begin(&it, &w->entities, born);\n"
                      "        uint32_t i = purr_entities_born_next(&it);\n"
                      "        if (i != UINT32_MAX) {\n"
                      "            const purr_far_bounds box = purr_far_bounds_of(w, player);\n"
                      "            do {\n");
            gen_far_born(g, false);
            sb_put(o, "                i = purr_entities_born_next(&it);\n            } while (i != UINT32_MAX);\n");
            if (far_goes_any(g)) {
                sb_put(o, "            purr_entities_born_begin(&it, &w->entities, born);\n"
                          "            while ((i = purr_entities_born_next(&it)) != UINT32_MAX) {\n");
                gen_far_born(g, true);
                sb_put(o, "            }\n");
            }
            sb_put(o, "        }\n    }\n");
        }
        if (prog->owned_prediction) {
            sb_put(o, "    if (!prev) return false;\n"
                      "    const purr_world *const p = prev;\n    (void)p;\n");
            if (prog->owner && prog->owner->index >= 0) {
                const int oi = prog->owner->index;
                VEC(uint16_t) own_arches = {0};
                for (int a = 0; a < prog->archetypes.count; a++) {
                    if (!arch_local(g, a) && arch_stores(g, a, oi)) vec_push(own_arches, (uint16_t)a);
                }
                if (own_arches.count) {
                    sb_put(o, "    static const uint16_t purr_owner_arches[] = {");
                    for (int i = 0; i < own_arches.count; i++) sb_printf(o, "%s%uu", i ? ", " : "", own_arches.items[i]);
                    sb_printf(o, "};\n"
                                 "    for (uint32_t i = 0u; i < sizeof purr_owner_arches / sizeof purr_owner_arches[0]; i++) {\n"
                                 "        const uint32_t a = purr_owner_arches[i];\n"
                                 "        const uint32_t ocol = purr_comp_col_%s[a];\n"
                                 "        if (!purr_predict_same_cols(purr_arch_table_c(w, a), purr_arch_table_c(p, a), purr_arches[a].columns, %s, ocol, %du)) return false;\n"
                                 "    }\n",
                              type_cname(prog->owner), comp_sparse(g, oi) ? "ocol - 1u" : "UINT32_MAX", (uint32_t)comp_lanes(prog->owner));
                }
            }
            if (far_parts(g)) sb_put(o, "    if (!purr_far_parts_stay(w, p)) return false;\n");
            if (far_goes_any(g)) {
                sb_put(o, "    for (uint32_t i = 0u; i < sizeof purr_far_names / sizeof purr_far_names[0]; i++) { // What a joint holds can be another\n"
                          "        const uint32_t a = purr_far_names[i].arch, has = purr_far_names[i].has;\n"
                          "        if (!purr_predict_same_cols(purr_arch_table_c(w, a), purr_arch_table_c(p, a), purr_arches[a].columns, has == UINT16_MAX ? UINT32_MAX : has, purr_far_names[i].at, 4u)) return false;\n"
                          "    }\n");
            }
            if (prog->hierarchy[0]) {
                const int mid = prog->hierarchy[0]->fields.items[0].type.decl->index;
                sb_printf(o, "    if (!purr_predict_same_list(&w->heap, w->purr_hierarchy.nodes.entries, &p->heap, p->purr_hierarchy.nodes.entries, sizeof(purr_map%d_entry))) return false;\n", mid);
            }
        }
        sb_put(o, "    return true;\n}\n\n");
    }
    gen_filters_kept(g);
    gen_near_same(g);
}

// What no selected system writes comes from the same clock as far rows.
// Time itself advances even in a tick with no systems.
static bool far_singleton(const gen *g, const decl *d)
{
    return predicts_near(g) && d != g->prog->time && !d->is_local;
}

static void gen_far_singletons(gen *g)
{
    sb *o = &g->c;
    for (int i = 0; i < g->prog->singletons.count; i++) {
        const decl *d = g->prog->singletons.items[i];
        if (!far_singleton(g, d)) continue;
        const char *name = type_cname(d);
        sb_printf(o, "PURR_HELPER bool purr_predicts_%s(const purr_world *p)\n{\n    (void)p;\n    return ", name);
        gen_prediction_singleton_users(g, d, true);
        sb_put(o, ";\n}\n\n");
        if (decl_corrects(d)) {
            sb_printf(o, "PURR_HELPER %s purr_presented_%s(const purr_view_correction *c, const purr_world *w, const purr_world *prev)\n{\n"
                         "    float alpha = c->alpha;\n"
                         "    if (c->verified && !purr_predicts_%s(w)) {\n"
                         "        w = c->verified; prev = c->verified_previous; alpha = c->verified_alpha;\n    }\n"
                         "    %s v = w->%s;\n"
                         "    if (alpha < 1.0f) purr_blend_%s(&v, prev ? &prev->%s : NULL, alpha);\n"
                         "    return v;\n}\n\n", name, name, name, name, name, name, name);
        }
        sb_printf(o, "PURR_HELPER bool purr_far_singleton_%s(const purr_world *p, %s *v)\n{\n"
                     "    if (!purr_far_verified || p == purr_far_verified || purr_predicts_%s(p)) return false;\n"
                     "    *v = purr_far_verified->%s;\n", name, name, name, name);
        if (decl_blends(d)) sb_printf(o, "    if (purr_far_vprev && purr_far_valpha < 1.0f) %s(v, &purr_far_vprev->%s, purr_far_valpha%s);\n",
                                     view_blender(d), name, blend_reads_heap(d) ? ", purr_far_vprev, purr_far_verified" : "");
        gen_confirmed_copy(o, d, "(*v)", "    ");
        sb_put(o, "    return true;\n}\n\n");
    }
}

// Shown and Hidden keep their own picture of the frame, including query rows.
static bool far_available(const program *p, const decl *d)
{
    if (!hears_visibility(p) || d->is_local) return false;
    for (int i = 0; i < p->handlers.count; i++) {
        const decl *h = p->handlers.items[i];
        if (!h->listens || h->listens_verified || (h->event != p->shown && h->event != p->hidden)) continue;
        for (int k = 0; k < h->params.count; k++) {
            const param *v = &h->params.items[k];
            if (v->type.decl == d) return true;
            if (v->type.kind == TY_QUERY && d->kind == DECL_COMPONENT && mask_has(v->query_need_mask, d->index)) return true;
        }
        for (int k = 0; k < h->world_uses.count; k++) if (h->world_uses.items[k].component == d) return true;
        if (d == p->owner && h->ownership != OWNERSHIP_NONE) return true;
    }
    return false;
}

// Views may also look through World, outside their parameters and queries
// (including hierarchy Transform walks, which check.c records in world_uses).
// Give those reads a snapshot with the referenced components as confirmed.
static bool far_lookup(const program *p, const decl *d)
{
    if (d->is_local || d == p->predict_far) return false;
    for (int i = 0; i < p->views.count; i++) {
        const decl *v = p->views.items[i];
        if (d == p->owner && v->ownership != OWNERSHIP_NONE) return true;
        for (int k = 0; k < v->world_uses.count; k++) if (v->world_uses.items[k].component == d) return true;
    }
    return far_available(p, d);
}

static bool far_cameras(const program *p)
{
    for (int i = 0; p->input && i < p->views.count; i++) if (p->views.items[i]->reads_cameras) return true;
    return false;
}

static bool far_reads(const gen *g)
{
    if (!predicts_near(g)) return false;
    if (comp_stored_count(g, g->prog->predict_far->index) || far_cameras(g->prog)) return true;
    for (int i = 0; i < g->prog->singletons.count; i++) if (far_available(g->prog, g->prog->singletons.items[i])) return true;
    for (int i = 0; i < g->prog->components.count; i++) if (far_lookup(g->prog, g->prog->components.items[i])) return true;
    return false;
}

// Whether who is under whom can be one thing in what's predicted and another in what's confirmed, and frames say it
static bool far_links(const gen *g)
{
    return far_reads(g) && g->prog->hierarchy[0] && comp_stored_count(g, g->prog->predict_far->index);
}

// With only ordinary row views, a missing far row can be skipped at the
// loop. A query, World lookup or event can see membership outside that loop.
static bool draw_rows_only(const gen *g)
{
    const program *p = g->prog;
    if (!predicts_near(g) || !comp_stored_count(g, p->predict_far->index) || !p->views.count
        || sharded(g) || hears_visibility(p) || program_hears(p) || far_cameras(p) || p->local_parts.count) return false;
    for (int i = 0; i < p->components.count; i++) {
        const decl *d = p->components.items[i];
        if (far_lookup(p, d) || (!d->is_local && d != p->predict_far && comp_sparse(g, i) && comp_stored_count(g, i))) return false;
    }
    for (int i = 0; i < p->views.count; i++) {
        const decl *v = p->views.items[i];
        if (v->world_uses.count || v->embed_late) return false;
        for (int k = 0; k < v->params.count; k++) {
            const param *u = &v->params.items[k];
            if (u->verified || u->type.kind == TY_QUERY || u->type.kind == TY_WORLD) return false;
        }
    }
    return true;
}

static void gen_far_reads(gen *g)
{
    if (!far_reads(g)) return;
    const program *p = g->prog;
    sb *o = &g->c;
    const bool members = comp_stored_count(g, p->predict_far->index) != 0;
    int plain_lookups = 0, rich_lookups = 0, avail_singletons = 0;
    bool kept_heap = false;
    for (int i = 0; i < p->components.count; i++) {
        const decl *d = p->components.items[i];
        if (!far_lookup(p, d)) continue;
        if (far_available(p, d) && decl_has_text(d)) kept_heap = true;
        if (comp_lanes(d) > 0 && comp_stored_count(g, i) > 0) {
            if (decl_has_text(d) || decl_has_shared(d)) rich_lookups++;
            else plain_lookups++;
        }
    }
    for (int i = 0; i < p->singletons.count; i++) {
        const decl *d = p->singletons.items[i];
        if (!far_singleton(g, d) || !far_available(p, d)) continue;
        avail_singletons++;
        kept_heap |= decl_has_text(d);
    }
    const bool lookups = plain_lookups > 0 || rich_lookups > 0 || avail_singletons > 0;
    int sparse = 0;
    if (members) {
        for (int i = 0; i < p->components.count; i++) {
            const decl *d = p->components.items[i];
            if (d->is_local || d == p->predict_far || !comp_sparse(g, i) || !comp_stored_count(g, i)) continue;
            if (!sparse) sb_put(o, "static const uint16_t *const purr_far_presence[] = {\n");
            sparse++;
            sb_printf(o, "    purr_comp_col_%s,\n", type_cname(d));
        }
        if (sparse) sb_put(o, "};\n\n");
        sb_put(o, "// A frame has the predicted near rows and the confirmed far rows.\n"
                  "// A key can be in different slots on the two timelines.\n"
                  "PURR_HELPER bool purr_same_places(const purr_world *p, const purr_world *q)\n"
                  "{\n"
                  "    const purr_entities *a = &p->entities, *b = &q->entities;\n"
                  "    if (a->next_unused != b->next_unused || a->pages != b->pages) return false;\n"
                  "    for (uint32_t i = 0; i < a->pages; i++) if (a->page[i] != b->page[i]) return false;\n");
        sb_put(o, "    return true;\n}\n\n"
                  "PURR_HELPER bool purr_draw_shared(const purr_world *p, const purr_world *q, uint32_t i)\n{\n"
                  "    return !(i & ((1u << PURR_ENTITY_PAGE_SHIFT) - 1u)) && purr_entities_page_shared(&p->entities, &q->entities, i >> PURR_ENTITY_PAGE_SHIFT);\n}\n\n");
        if (sparse) {
            sb_printf(o, "PURR_HELPER bool purr_draw_presence(purr_world *draw, const purr_world *p, const purr_world *q)\n{\n"
                         "    for (uint32_t h = 0; h < PURR_ARCHETYPE_COUNT; h++) {\n"
                         "        const uint16_t far_c1 = purr_comp_col_purr_far[h];\n"
                         "        if (far_c1 == UINT16_MAX) continue;\n"
                         "        const purr_table *s = purr_arch_table_c(p, h), *t = purr_arch_table_c(q, h);\n"
                         "        if (!s->chunks || !t->chunks) continue;\n"
                         "        const purr_columns *cols = purr_arches[h].columns;\n"
                         "        for (uint32_t k = 0; k < %du; k++) {\n"
                         "            const uint32_t col = purr_far_presence[k][h];\n"
                         "            if (col == UINT16_MAX) continue;\n"
                         "            if (!purr_draw_far_presence(draw ? purr_arch_table(draw, h) : NULL, s, t, cols, (uint32_t)(far_c1 - 1u), col - 1u)) return false;\n"
                         "        }\n    }\n    return true;\n}\n\n", sparse);
        }
        sb_put(o, "// Entity `e` as `from` has it, if it has: what `draw` had of it goes\n"
                  "PURR_HELPER void purr_draw_put(purr_world *draw, const purr_world *from, const purr_entity e, const uint8_t far)\n{\n"
                  "    purr_entities *all = &draw->entities;\n"
                  "    const purr_location had = purr_entity_location(all, e), at = purr_entity_location(&from->entities, e);\n"
                  "    if (had.archetype < PURR_ARCHETYPE_COUNT) purr_table_remove(purr_arch_table(draw, had.archetype), purr_arches[had.archetype].columns, had.row, all, had.archetype);\n"
                  "    purr_entity_erase(all, e);\n"
                  "    if (at.archetype >= PURR_ARCHETYPE_COUNT || !purr_entity_install(all, e)) return;\n"
                  "    purr_table *to = purr_arch_table(draw, at.archetype);\n"
                  "    const purr_table *t = purr_arch_table_c(from, at.archetype);\n"
                  "    const purr_columns *cols = purr_arches[at.archetype].columns;\n"
                  "    const uint32_t row = purr_table_add_raw(to, cols);\n"
                  "    for (uint32_t k = 0; k < cols->count; k++)\n"
                  "        memcpy(purr_table_cell(to, cols, row, k), purr_table_get(t, cols, at.row, k), cols->sizes[k]);\n"
                  "    if (purr_comp_col_purr_far[at.archetype] != UINT16_MAX)\n"
                  "        *(uint8_t *)purr_table_cell(to, cols, row, purr_comp_col_purr_far[at.archetype] - 1u) = far;\n"
                  "    purr_entity_set_location_direct(all, e, (purr_location){at.archetype, row});\n"
                  "    const uint32_t snaps = purr_entity_snaps(&from->entities, e);\n"
                  "    if (snaps) purr_entity_set_snaps(all, e, snaps);\n}\n\n"
                  "PURR_HELPER void purr_draw_members(purr_world *draw, const purr_world *w, const purr_world *q, purr_player_id player)\n"
                  "{\n");
        if (sparse) sb_put(o, "    purr_draw_presence(draw, w, q);\n");
        sb_put(o, "    const purr_far_bounds box = purr_far_bounds_of(q, player);\n"
                  "    const purr_far_bounds ahead = purr_far_ahead_of(w, q, player);\n"
                  "    purr_entities *all = &draw->entities;\n"
                  "    const uint32_t q_used = purr_entity_slots_used(&q->entities);\n"
                  "    for (uint32_t i = 0; i < purr_entity_slots_used(all); i++) {\n"
                  "        if (purr_draw_shared(w, q, i)) { i += (1u << PURR_ENTITY_PAGE_SHIFT) - 1u; continue; }\n"
                  "        const purr_entity_slot *s = purr_entity_slot_of(all, i);\n"
                  "        if (i < q_used && purr_entity_slot_same(s, purr_entity_slot_of(&q->entities, i))) continue;\n"
                  "        if (s->state != PURR_ENTITY_ALIVE) continue;\n"
                  "        const purr_entity e = s->entity;\n"
                  "        const uint32_t a = s->archetype, row = s->row;\n"
                  "        if (a >= PURR_ARCHETYPE_COUNT || purr_comp_col_purr_far[a] == UINT16_MAX) continue;\n"
                  "        if (!purr_has_purr_far_at(draw, (purr_location){a, row})\n"
                  "            && (e.birth < q->purr_identity_clock || !purr_beyond(w, e, &ahead))) continue;\n"
                  "        const uint32_t at = purr_entity_slot_hinted(&q->entities, e, i);\n"
                  "        const purr_entity_slot *t = purr_entity_slot_of(&q->entities, at);\n"
                  "        if (at != UINT32_MAX && t->archetype == a) {\n"
                  "            if (s->snaps != t->snaps) purr_entity_set_snaps(all, e, t->snaps);\n");
        if (sparse) {
            sb_printf(o, "            if (row != t->row) for (uint32_t k = 0; k < %du; k++) {\n"
                         "                const uint32_t col = purr_far_presence[k][a];\n"
                         "                if (col == UINT16_MAX) continue;\n"
                         "                const purr_columns *cols = purr_arches[a].columns;\n"
                         "                const uint8_t has = *(const uint8_t *)purr_table_get(purr_arch_table_c(q, a), cols, t->row, col - 1u);\n"
                         "                purr_table *to = purr_arch_table(draw, a);\n"
                         "                if (has != *(const uint8_t *)purr_table_get(to, cols, row, col - 1u))\n"
                         "                    *(uint8_t *)purr_table_cell(to, cols, row, col - 1u) = has;\n"
                         "            }\n", sparse);
        }
        sb_put(o, "            continue;\n"
                  "        }\n"
                  "        purr_table_remove(purr_arch_table(draw, a), purr_arches[a].columns, row, all, a);\n"
                  "        purr_entity_erase(all, e);\n"
                  "    }\n"
                  "    const uint32_t d_used = purr_entity_slots_used(all);\n"
                  "    for (uint32_t i = 0; i < q_used; i++) {\n"
                  "        if (purr_draw_shared(w, q, i)) { i += (1u << PURR_ENTITY_PAGE_SHIFT) - 1u; continue; }\n"
                  "        const purr_entity_slot *s = purr_entity_slot_of(&q->entities, i);\n"
                  "        if (i < d_used && purr_entity_slot_same(s, purr_entity_slot_of(all, i))) continue;\n"
                  "        if (s->state != PURR_ENTITY_ALIVE) continue;\n"
                  "        const uint32_t a = s->archetype;\n"
                  "        if (a >= PURR_ARCHETYPE_COUNT || purr_comp_col_purr_far[a] == UINT16_MAX) continue;\n"
                  "        const purr_entity e = s->entity;\n"
                  "        if (purr_entity_slot_hinted(all, e, i) != UINT32_MAX) continue;\n"
                  "        // A far row can change archetype without changing which clock draws it.\n"
                  "        if (!purr_beyond(q, e, &box) && !purr_has_purr_far(w, e)) continue;\n"
                  "        purr_draw_put(draw, q, e, 1u);\n"
                  "    }\n"
                  "}\n"
                  "\n");
    }
    const bool parents = far_links(g);
    if (parents) {
        const int nodes = p->hierarchy[0]->fields.items[0].type.decl->index;
        // (What the root of a tree is at, where a player can't see what it's under)
        const int anchors = p->visibility_state ? p->visibility_state->fields.items[3].type.decl->index : -1;
        sb_put(o, "static int purr_draw_side(const void *world, const purr_entity e)\n{\n"
                  "    const purr_world *const draw = world;\n"
                  "    const purr_location at = purr_entity_location(&draw->entities, e);\n"
                  "    if (at.archetype >= PURR_ARCHETYPE_COUNT) return PURR_DRAWN_GONE;\n"
                  "    return purr_has_purr_far_at(draw, at) ? PURR_DRAWN_CONFIRMED : PURR_DRAWN_PREDICTED;\n}\n\n");
        sb_printf(o, "// What's far is drawn as confirmed, and so is what it's under: a predicted tick can have put it elsewhere, or ended it.\n"
                     "// Where what it's under has ended, it's drawn as the predicted ticks left it. What's near is drawn with what it's\n"
                     "// under, which can be far and not confirmed yet. With no `draw`, whether any of what's far is under or beside another,\n"
                     "// and in `moved`, if given, whether any row is drawn from a world its own mark doesn't say\n"
                     "PURR_HELPER bool purr_draw_parents(purr_world *draw, const purr_world *w, const purr_world *q, bool *moved)\n{\n"
                     "    if (moved) *moved = false;\n"
                     "    if (!w->purr_hierarchy.nodes.entries.at && !q->purr_hierarchy.nodes.entries.at) return false;\n"
                     "    purr_list_view had = purr_far_nodes(w), has = purr_far_nodes(q);\n"
                     "    const purr_world *const now = draw ? draw : w;\n"
                     "    bool any = false;\n");
        sb_printf(o, "    for (uint32_t i = 0; (i < had.count || i < has.count) && (draw || !any || (moved && !*moved)); i++) {\n"
                     "        const uint32_t run = purr_list_view_shared(&had, &has, i, sizeof(purr_map%d_entry));\n"
                     "        if (run) { i += run - 1u; continue; }\n"
                     "        const purr_map%d_entry *const of[2] = {purr_list_view_at(&had, i, sizeof **of), purr_list_view_at(&has, i, sizeof **of)};\n"
                     "        if (of[0] && of[1] && memcmp(of[0], of[1], sizeof **of) == 0) continue;\n"
                     "        for (uint32_t k = 0; k < 2u; k++) {\n"
                     "            if (!purr_map_live(of[k])) continue;\n"
                     "            const purr_entity child = of[k]->key;\n"
                     "            if (!purr_entity_alive(&now->entities, child)) continue;\n"
                     "            const bool far = purr_has_purr_far(now, child) && purr_entity_alive(&q->entities, child);\n"
                     "            const purr_hierarchy_node was = purr_far_node(w, child), is = purr_far_node(q, child);\n"
                     "            if (far && purr_entity_equal(was.parent, is.parent) && (draw || purr_far_beside(&was, &is))) continue;\n"
                     "            any |= far;\n"
                     "            if (!draw && moved) {\n"
                     "                if (far) *moved |= !purr_entity_is_null(is.parent) && !purr_entity_alive(&w->entities, is.parent);\n"
                     "                for (purr_entity up = far ? (purr_entity){0} : was.parent; !*moved && purr_entity_alive(&w->entities, up); up = purr_far_parent(w, up))\n"
                     "                    *moved = purr_has_purr_far(w, up) && !purr_entity_alive(&q->entities, up);\n"
                     "            }\n"
                     "            if (!draw) continue;\n"
                     "            if (far) {\n"
                     "                purr_entity up = is.parent;\n"
                     "                while (purr_entity_alive(&draw->entities, up) && !purr_entity_alive(&w->entities, up)) up = purr_far_parent(q, up);\n"
                     "                if (purr_entity_is_null(up) || purr_entity_alive(&draw->entities, up)) continue;\n"
                     "                purr_draw_put(draw, w, child, 0u);\n"
                     "            }\n"
                     "            for (purr_entity up = was.parent; !purr_entity_is_null(up) && !purr_entity_alive(&draw->entities, up) && purr_entity_alive(&w->entities, up); up = purr_far_parent(w, up))\n"
                     "                purr_draw_put(draw, w, up, 0u);\n"
                     "        }\n    }\n", nodes, nodes);
        if (anchors >= 0) {
            sb_printf(o, "    if (!draw) return any || !purr_predict_same_list(&w->heap, w->purr_visibility_state.anchors.entries, &q->heap, q->purr_visibility_state.anchors.entries, sizeof(purr_map%d_entry));\n", anchors);
        } else sb_put(o, "    if (!draw) return any;\n");
        sb_printf(o, "    _Static_assert(sizeof(purr_map%d_entry) == sizeof(purr_links_entry), \"a link's entry\");\n"
                     "    const purr_drawn d = {.world = draw, .entities = &draw->entities, .side = purr_draw_side,\n"
                     "                          .heap = &draw->heap, .predicted_heap = &w->heap, .confirmed_heap = &q->heap};\n"
                     "    purr_drawn_links(&d, &draw->purr_hierarchy.nodes, w->purr_hierarchy.nodes, q->purr_hierarchy.nodes, &purr_map%d_kind);\n", nodes, nodes);
        if (anchors >= 0) {
            sb_printf(o, "    purr_drawn_values(&d, &draw->purr_visibility_state.anchors, w->purr_visibility_state.anchors, q->purr_visibility_state.anchors, &purr_map%d_kind);\n", anchors);
        }
        sb_put(o, "    return true;\n}\n\n");
    }
    if (draw_rows_only(g)) {
        sb_put(o, "static const purr_world *purr_draw_filtered;\n"
                  "static purr_far_bounds purr_draw_ahead;\n\n"
                  "PURR_HELPER bool purr_draw_subset(const purr_world *w, const purr_world *q, purr_player_id player)\n{\n"
                  "    const purr_far_bounds box = purr_far_bounds_of(q, player);\n"
                  "    const uint32_t w_used = purr_entity_slots_used(&w->entities);\n"
                  "    for (uint32_t i = 0; i < purr_entity_slots_used(&q->entities); i++) {\n"
                  "        if (purr_draw_shared(w, q, i)) { i += (1u << PURR_ENTITY_PAGE_SHIFT) - 1u; continue; }\n"
                  "        const purr_entity_slot *s = purr_entity_slot_of(&q->entities, i);\n"
                  "        if (i < w_used && purr_entity_slot_same(s, purr_entity_slot_of(&w->entities, i))) continue;\n"
                  "        if (s->state != PURR_ENTITY_ALIVE || s->archetype >= PURR_ARCHETYPE_COUNT || purr_comp_col_purr_far[s->archetype] == UINT16_MAX) continue;\n"
                  "        const uint32_t at = purr_entity_slot_hinted(&w->entities, s->entity, i);\n"
                  "        if (at == UINT32_MAX) {\n"
                  "            if (purr_beyond(q, s->entity, &box)) return false;\n"
                  "        } else {\n"
                  "            const purr_entity_slot *t = purr_entity_slot_of(&w->entities, at);\n"
                  "            if (s->archetype != t->archetype || s->snaps != t->snaps) return false;\n"
                  "        }\n"
                  "    }\n    return true;\n}\n\n"
                  "PURR_HELPER bool purr_draw_skip(const purr_world *w, purr_entity e, purr_location loc, purr_location *verified)\n{\n"
                  "    if (w != purr_draw_filtered || !purr_far_verified || purr_comp_col_purr_far[loc.archetype] == UINT16_MAX) return false;\n"
                  "    if (!purr_has_purr_far_at(w, loc) && (e.birth < purr_far_verified->purr_identity_clock || !purr_beyond(w, e, &purr_draw_ahead))) return false;\n"
                  "    *verified = purr_draw_location(purr_far_verified, e, loc);\n"
                  "    return verified->archetype >= PURR_ARCHETYPE_COUNT;\n}\n\n");
    }
    // A packet and a late pass often follow a frame of exactly these worlds.
    // Pin the input pages: pointer equality alone can't detect a world edited in place.
    bool cache = members && g->opts->embed;
    for (int i = 0; members && i < p->views.count; i++) cache |= p->views.items[i]->embed_late;
    sb_put(o, "typedef struct purr_draw_cache {\n    purr_world draw;\n");
    if (cache) sb_put(o, "    purr_world source, confirmed, layout;\n    purr_player_id player;\n    bool valid;\n");
    sb_put(o, "} purr_draw_cache;\n\n");
    if (cache) {
        sb_put(o, "PURR_HELPER bool purr_draw_same(const purr_world *p, const purr_world *q)\n{\n"
                  "    if (p->purr_identity_clock != q->purr_identity_clock || !purr_same_places(p, q)) return false;\n"
                  "    for (uint32_t i = 0; i < PURR_MATCH_ARCHETYPES; i++) {\n"
                  "        const uint32_t a = purr_match_arches[i];\n"
                  "        const purr_table *s = purr_arch_table_c(p, a), *t = purr_arch_table_c(q, a);\n"
                  "        if (s->count != t->count || s->chunks != t->chunks) return false;\n"
                  "        if (s->chunks && memcmp(s->pages, t->pages, sizeof *s->pages * s->chunks * purr_arches[a].columns->count)) return false;\n"
                  "    }\n    return true;\n}\n\n"
                  "PURR_HELPER void purr_draw_copy(purr_world *to, const purr_world *from)\n{\n"
                  "    to->purr_identity_clock = from->purr_identity_clock;\n"
                  "    purr_entities_copy(&to->entities, &from->entities);\n"
                  "    for (uint32_t i = 0; i < PURR_MATCH_ARCHETYPES; i++) {\n"
                  "        const uint32_t a = purr_match_arches[i];\n"
                  "        purr_table_copy(purr_arch_table(to, a), purr_arch_table_c(from, a), purr_arches[a].columns);\n"
                  "    }\n}\n\n");
    }
    if (members && plain_lookups > 0) {
        sb_put(o, "static const struct { const uint16_t *cols; uint16_t lanes; bool sparse; } purr_far_lookups[] = {\n");
        for (int i = 0; i < p->components.count; i++) {
            const decl *d = p->components.items[i];
            if (!far_lookup(p, d) || comp_lanes(d) <= 0 || comp_stored_count(g, i) <= 0 || decl_has_text(d) || decl_has_shared(d)) continue;
            sb_printf(o, "    {purr_comp_col_%s, %uu, %s},\n", type_cname(d), (unsigned)comp_lanes(d), comp_sparse(g, i) ? "true" : "false");
        }
        sb_put(o, "};\n\n");
    }
    sb_put(o, "PURR_HELPER purr_world *purr_draw_reads(const purr_world *w, const purr_world *q, purr_local *local, uint32_t side, bool packet)\n{\n"
              "    (void)packet;\n"
              "    if (!w || !q || w == q || !local) return NULL;\n");
    if (members) {
        sb_printf(o, "    const bool changed = !purr_same_places(w, q)%s;\n", sparse ? " || !purr_draw_presence(NULL, w, q)" : "");
        if (parents) sb_printf(o, "%s    const bool parents = purr_draw_parents(NULL, w, q, %s);\n", draw_rows_only(g) ? "    bool moved;\n" : "",
                               draw_rows_only(g) ? "packet ? NULL : &moved" : "NULL");
        const char *const moved = parents ? " && !parents" : "";
        sb_printf(o, "    if (!changed%s%s) return NULL;\n", moved, (lookups || far_cameras(p)) ? " && packet" : "");
        if (!far_cameras(p) && !avail_singletons && !rich_lookups && plain_lookups > 0) {
            sb_printf(o, "    if (!changed%s) {\n", moved);
            sb_put(o, "        bool any_diff = false;\n"
                      "        for (uint32_t a = 0u; !any_diff && a < PURR_ARCHETYPE_COUNT; a++) {\n"
                      "            const uint16_t far_c1 = purr_comp_col_purr_far[a];\n"
                      "            if (far_c1 == UINT16_MAX) continue;\n"
                      "            const purr_table *wt = purr_arch_table_c(w, a), *qt = purr_arch_table_c(q, a);\n"
                      "            if (!wt->chunks) continue;\n"
                      "            const purr_columns *cols = purr_arches[a].columns;\n"
                      "            for (uint32_t k = 0u; k < sizeof purr_far_lookups / sizeof purr_far_lookups[0]; k++) {\n"
                      "                const uint16_t col = purr_far_lookups[k].cols[a];\n"
                      "                if (col == UINT16_MAX) continue;\n"
                      "                if (purr_draw_far_component_differs(wt, qt, cols, (uint32_t)(far_c1 - 1u), col, purr_far_lookups[k].lanes)) {\n"
                      "                    any_diff = true;\n"
                      "                    break;\n"
                      "                }\n"
                      "            }\n"
                      "        }\n"
                      "        if (!any_diff) return NULL;\n"
                      "    }\n");
        }
        sb_printf(o, "    const purr_player_id player = local->%s.%s;\n", type_cname(p->session), field_cname(&p->session->fields.items[1]));
    }
    if (draw_rows_only(g)) sb_printf(o, "    if (!packet%s && purr_draw_subset(w, q, player)) {\n"
                                      "        purr_draw_filtered = w;\n        purr_draw_ahead = purr_far_ahead_of(w, q, player);\n        return NULL;\n    }\n", parents ? " && !moved" : "");
    sb_put(o, "    purr_draw_cache *cache = local->purr_draw[side];\n"
              "    if (!cache) local->purr_draw[side] = cache = purr_alloc_zeroed(1, sizeof *cache);\n"
              "    purr_world *draw = &cache->draw;\n    purr_world_copy(draw, w);\n");
    if (members) {
        if (cache) sb_put(o, "    if (changed) {\n"
                             "        if (cache->valid && purr_player_equal(player, cache->player) && purr_draw_same(&cache->source, w) && purr_draw_same(&cache->confirmed, q)) {\n"
                             "            purr_draw_copy(draw, &cache->layout);\n"
                             "        } else {\n"
                             "            purr_draw_members(draw, w, q, player);\n"
                             "            purr_draw_copy(&cache->layout, draw);\n"
                             "            purr_draw_copy(&cache->source, w);\n"
                             "            purr_draw_copy(&cache->confirmed, q);\n"
                             "            cache->player = player;\n            cache->valid = true;\n"
                             "        }\n    }\n");
        else sb_put(o, "    if (changed) purr_draw_members(draw, w, q, player);\n");
        if (parents) sb_put(o, "    if (changed || parents) purr_draw_parents(draw, w, q, NULL);\n");
        sb_put(o, "    if (packet) return draw;\n    w = draw;\n");
    }
    if (kept_heap) sb_put(o, "    purr_heaps *heap = purr_world_heaps[PURR_IN_MATCH];\n    purr_world_heaps[PURR_IN_MATCH] = &draw->heap;\n");
    for (int i = 0; i < p->singletons.count; i++) {
        const decl *d = p->singletons.items[i];
        if (!far_singleton(g, d) || !far_available(p, d)) continue;
        const char *name = type_cname(d);
        sb_printf(o, "    {\n        if (!purr_predicts_%s(w)) {\n            %s v = q->%s;\n", name, name, name);
        gen_confirmed_copy(o, d, "v", "            ");
        if (decl_has_text(d)) sb_printf(o, "            purr_own_%s(&v, %s);\n", name, decl_where(d));
        sb_printf(o, "            draw->%s = v;\n        }\n    }\n", name);
    }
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
    if (members && plain_lookups > 0) {
        sb_put(o, "    for (uint32_t a = 0u; a < PURR_ARCHETYPE_COUNT; a++) {\n"
                  "        const uint16_t far_c1 = purr_comp_col_purr_far[a];\n"
                  "        if (far_c1 == UINT16_MAX) continue;\n"
                  "        purr_table *dt = purr_arch_table(draw, a);\n"
                  "        const purr_table *qt = purr_arch_table_c(q, a);\n"
                  "        if (!dt->chunks || !qt->chunks) continue;\n"
                  "        const purr_columns *cols = purr_arches[a].columns;\n"
                  "        for (uint32_t k = 0u; k < sizeof purr_far_lookups / sizeof purr_far_lookups[0]; k++) {\n"
                  "            const uint16_t col = purr_far_lookups[k].cols[a];\n"
                  "            if (col == UINT16_MAX) continue;\n"
                  "            purr_draw_far_component(dt, qt, cols, &q->entities, a, (uint32_t)(far_c1 - 1u), col, purr_far_lookups[k].lanes, purr_far_lookups[k].sparse);\n"
                  "        }\n    }\n");
    }
    if (members && rich_lookups > 0) {
        for (int i = 0; i < p->components.count; i++) {
            const decl *d = p->components.items[i];
            if (!far_lookup(p, d) || comp_lanes(d) <= 0 || comp_stored_count(g, i) <= 0 || (!decl_has_text(d) && !decl_has_shared(d))) continue;
            const char *n = type_cname(d);
            sb_printf(o, "    for (uint32_t a = 0u; a < PURR_ARCHETYPE_COUNT; a++) {\n"
                         "        const uint16_t far_c1 = purr_comp_col_purr_far[a];\n"
                         "        if (far_c1 == UINT16_MAX || purr_comp_col_%s[a] == UINT16_MAX) continue;\n"
                         "        const purr_table *dt = purr_arch_table_c(draw, a);\n"
                         "        if (!dt->chunks) continue;\n"
                         "        const purr_columns *cols = purr_arches[a].columns;\n"
                         "        for (uint32_t c = 0u; c < dt->chunks; c++) {\n"
                         "            const uint32_t n = purr_table_rows(dt, cols->shift, c);\n"
                         "            const uint8_t *far = purr_table_column(dt, cols, c, (uint32_t)(far_c1 - 1u));\n"
                         "            if (purr_bytes_all_zero(far, n)) continue;\n"
                         "            const purr_entity *ent = purr_table_column(dt, cols, c, 0u);\n"
                         "            for (uint32_t r = 0u; r < n; r++) {\n"
                         "                if (purr_row_gone(ent + r) || !far[r]) continue;\n"
                         "                %s v;\n"
                         "                if (purr_load_%s(q, ent[r], &v)) {\n", n, n, n);
            gen_confirmed_copy(o, d, "v", "                    ");
            if (far_available(p, d) && decl_has_text(d)) sb_printf(o, "                    purr_own_%s(&v, %s);\n", n, decl_where(d));
            sb_printf(o, "                    purr_set_%s(draw, ent[r], v);\n                }\n            }\n        }\n    }\n", n);
        }
    }
    if (kept_heap) sb_put(o, "    purr_world_heaps[PURR_IN_MATCH] = heap;\n");
    sb_put(o, "    return draw;\n}\n\n"
              "PURR_HELPER void purr_drop_reads(purr_draw_cache *cache)\n{\n"
              "    if (!cache) return;\n    purr_world_free(&cache->draw);\n");
    if (cache) sb_put(o, "    purr_world_free(&cache->source);\n    purr_world_free(&cache->confirmed);\n    purr_world_free(&cache->layout);\n");
    sb_put(o, "    free(cache);\n}\n\n");
}

static void gen_draw_worlds(gen *g, const bool more, const bool packet)
{
    sb *o = &g->c;
    if (packet) sb_put(o, "    purr_local *local = (purr_local *)(uintptr_t)l;\n    const purr_world *verified = out->far_world;\n");
    sb_printf(o, "    const uint64_t purr_draw_mark = purr_scratch_mark();\n"
                 "    purr_world *draw = purr_draw_reads(w, verified, local, 0, %s);\n    if (draw) w = draw;\n", packet ? "true" : "false");
    if (g->prog->uses_heap) sb_put(o, "    purr_heaps *purr_draw_heaps[PURR_WORLD_HEAPS];\n    purr_text_keep(purr_draw_heaps);\n"
                                       "    if (draw) purr_world_heaps[PURR_IN_MATCH] = &draw->heap;\n");
    if (sharded(g)) sb_put(o, "    const purr_world *purr_draw_origin = purr_view_home.current;\n"
                              "    purr_view_home.current = w;\n"
                              "    if (draw) purr_shard_use(w, purr_shard_owns_world, purr_shard_moves_world);\n");
    if (more && sharded(g)) {
        sb_printf(o, "    purr_world *draw_more[PURR_SESSION_VIEWS] = {0};\n"
                  "    for (uint32_t k = 0; k < purr_view_more_count; k++) {\n"
                  "        purr_view_switch((int32_t)k, local);\n"
                  "        purr_view_worlds *v = &purr_view_more[k];\n"
                  "        draw_more[k] = purr_draw_reads(v->current, v->verified, local, k + 1u, %s);\n"
                  "        if (draw_more[k]) v->current = draw_more[k];\n    }\n"
                  "    if (purr_view_more_count) purr_view_switch(-1, local);\n", packet ? "true" : "false");
    }
}

// The worlds a frame or a packet draws, and then which of them draws what two of them own: what's far from the player is
// there as the confirmed world has it, and so is whose it is
static void gen_draw_begin(gen *g, const bool more, const bool packet)
{
    if (far_reads(g)) gen_draw_worlds(g, more, packet);
    if (sharded(g)) sb_put(&g->c, "    purr_view_begin();\n");
}

static void gen_draw_end(gen *g, bool more)
{
    if (!far_reads(g)) return;
    (void)more;
    if (draw_rows_only(g)) sb_put(&g->c, "    purr_draw_filtered = NULL;\n");
    if (sharded(g)) sb_put(&g->c, "    if (draw) purr_shard_use(purr_draw_origin, purr_shard_owns_world, purr_shard_moves_world);\n");
    if (g->prog->uses_heap) sb_put(&g->c, "    purr_text_put_back(purr_draw_heaps);\n");
    sb_put(&g->c, "    purr_scratch_reset(purr_draw_mark);\n");
}
