// What changed for one recipient between two worlds of a match, entity by
// entity (purr_game.client_changes), and a recipient's world taking it
// (apply_client_changes): a repair that costs what changed, not what the
// recipient has. A world of chunks sends the chunks that came into sight, not
// its projection again. Included by codegen.c after client_state_codegen.inc.
// A game with transform hierarchies sends its recipient's links and anchors as
// one section after the records, whole each time (purr_client_put_hierarchy),
// and a game with waits those of them that differ as the last one
// (purr/client_waits.h). `was` has none: a wait is told whole.
//
// Three byte strings. The plan names the entities whose permitted values differ
// (by their projection hashes, kept from the tick's own: purr_client_hv) or that
// came into the recipient's sight, and those that left it: one both machines have
// by a few bytes of its identity's hash (purr_client_name), as an identity is 16
// that nothing packs. `now` is what's alike
// for every such repair (the clock, singletons and inputs, as a projection
// starts) and then each named entity's record; `was` is the same of the world
// the recipient last confirmed, which it makes again itself, so the session
// sends `now` as what differs from `was` (engine/src/recipient_delta.h).
//
// A recipient that ran the ticks itself has most of that already. It says so in a
// sum for each group of the entities its run changed (client_changes_sums), and the
// server leaves out the groups that came out the same there. The recipient puts the
// others back as they were in the world it confirmed (client_changes_back) and takes
// the plan over its own run.

// A row's record: its snaps, scene and components as the recipient may have them. In scope: out
// (purr_writer *), w, e, row, recipient.
static void gen_client_put_row(gen *g, const client_codec *codec, const int a)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    sb_put(o, "        purr_write_u32(out, purr_entity_snaps(&w->entities, e));\n");
    if (arch_scene_column(g, a)) {
        sb_printf(o, "        {\n            const purr_entity scene = *%s;\n", arch_cell(g, "w", a, 1, "purr_entity", "row", false));
        sb_put(o, "            purr_write_bytes(out, &scene, sizeof scene);\n        }\n");
    }
    for (int c = 0; c < prog->components.count; c++) {
        if (!arch_stores(g, a, c)) continue;
        const decl *d = prog->components.items[c];
        sb_put(o, "        {\n");
        if (comp_sparse(g, c)) {
            sb_printf(o, "            const bool present = purr_visibility_component(w, e, %du, recipient);\n", c);
            sb_put(o, "            purr_write_u8(out, present ? 1u : 0u);\n            if (present) {\n");
        }
        if (client_natives(d)) {
            char from[256];
            snprintf(from, sizeof from, "purr_get_%s(w, e)", type_cname(d));
            gen_client_bare(g, d, "value", from, "            ");
        } else sb_printf(o, "            const %s value = purr_get_%s(w, e);\n", type_cname(d), type_cname(d));
        sb_printf(o, "            purr_client_put%d(out, &value, 0);\n", client_codec_id(codec, (type){TY_COMPONENT, (decl *)d}));
        if (comp_sparse(g, c)) sb_put(o, "            }\n");
        sb_put(o, "        }\n");
    }
}

// Reading such a record into a new row of `next` for `e`, as a projection's rows load (gen_client_load_rows).
// In scope: next, in (a purr_reader), budget, e; `invalid` is where bytes that aren't one go.
static void gen_client_take_row(gen *g, const client_codec *codec, const int a)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    sb_put(o, "            const uint32_t snaps = purr_read_u32(&in);\n"
              "            if (in.failed || !purr_client_reserve_entity(&next->entities, e, &budget)) goto invalid;\n");
    sb_printf(o, "            const uint32_t row = purr_table_add(&next->%s, %s);\n", arch_name(g, a), arch_columns(g, a));
    sb_printf(o, "            *%s = e;\n", arch_cell(g, "next", a, 0, "purr_entity", "row", true));
    sb_printf(o, "            purr_entity_set_location(&next->entities, e, (purr_location){%du, row});\n", a);
    sb_put(o, "            purr_entity_set_snaps(&next->entities, e, snaps);\n");
    if (arch_scene_column(g, a)) {
        sb_put(o, "            const uint8_t *scene = purr_read_bytes(&in, sizeof(purr_entity));\n            if (!scene) goto invalid;\n");
        sb_printf(o, "            memcpy(%s, scene, sizeof(purr_entity));\n", arch_cell(g, "next", a, 1, "purr_entity", "row", true));
    }
    for (int c = 0; c < prog->components.count; c++) {
        if (!arch_stores(g, a, c)) continue;
        const decl *d = prog->components.items[c];
        sb_put(o, "            {\n");
        if (comp_sparse(g, c)) {
            sb_put(o, "                const uint8_t present = purr_read_u8(&in);\n                if (present > 1u) goto invalid;\n");
            sb_printf(o, "                %s = present;\n", presence_cell(g, "next", a, c, "row", true));
            sb_put(o, "                if (present) {\n");
        }
        // Into its owner's heap, as its own code would make it (decl_where)
        sb_printf(o, "                %s value = {0};\n", type_cname(d));
        sb_printf(o, "                if (!purr_client_get%d(&in, &value, %s, 0, &budget)) goto invalid;\n",
                  client_codec_id(codec, (type){TY_COMPONENT, (decl *)d}), decl_where(d));
        sb_printf(o, "                %s;\n", comp_put(g, "next", a, c, "row", "value"));
        if (comp_sparse(g, c)) sb_put(o, "                }\n");
        sb_put(o, "            }\n");
    }
}

// What a row of archetype `a` has of the Box3D world its own let go of (`reset_box3d`), let go of too: its next tick makes
// that world again (gen_projected_box3d), where a number left here is another entity's body
static void gen_client_let_handles_go(gen *g, const int a)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    for (int c = 0; c < prog->components.count; c++) {
        const decl *d = prog->components.items[c];
        const char *name = type_cname(d);
        if (!arch_stores(g, a, c) || strncmp(name, "Box3D_", 6) || !client_natives(d)) continue;
        sb_put(o, "        if (reset_box3d");
        if (comp_sparse(g, c)) sb_printf(o, " && %s", presence_cell(g, "next", a, c, "row", false));
        sb_put(o, ") {\n");
        for (int k = 0; k < d->fields.count; k++) {
            const field *f = &d->fields.items[k];
            if (!f->native) continue;
            sb_printf(o, "            purr_client_clear_handle(&next->%s, %s, row, %du, offsetof(%s, %s), sizeof ((%s *)0)->%s);\n",
                      arch_name(g, a), arch_columns(g, a), arch_column(g, a, c), name, field_cname(f), name, field_cname(f));
        }
        sb_put(o, "        }\n");
    }
}

static void gen_client_changes(gen *g)
{
    const program *prog = g->prog;
    if (!prog->visibility_state) return;
    sb *o = &g->c;
    client_codec codec = g->value_codec;
    const bool heapy = client_hash_heapy(g);
    const char *hasher_type = heapy ? "purr_client_hasher *" : "purr_writer *";
    const bool waits = waits_told(g), handles = handles_told(g);
    // A match of objects that says which each is (client_objects_codegen.inc): what goes through the places of those
    const bool keyed = objects_keyed(prog), asks = waits_ask_objects(g, NULL);
    const char *had_end = asks ? "    purr_client_had_end();\n" : ""; // (What purr_client_compare kept, for what's told of the waits)
    const char *objects_param = keyed ? ", purr_client_objects *objects" : "", *objects_arg = keyed ? ", objects" : "";
    const char *values_back = keyed ? "    purr_value_by = values_by;\n" : "";
    int *deniable = malloc(((size_t)prog->components.count + 1u) * sizeof *deniable);
    if (!deniable) abort();

    // What every such repair starts with, as a projection does: whose it is, the clock, the singletons, the inputs
    sb_put(o, "PURR_HELPER void purr_client_put_shared(purr_writer *out_, const purr_world *w, const purr_player_id recipient)\n{\n"
              "    purr_writer out = *out_;\n");
    gen_client_values_by(g, o, "w", "PURR_VALUE_KEYS", "    ");
    sb_put(o, "    purr_write_u32(&out, recipient.id);\n    purr_write_u64(&out, w->purr_identity_clock);\n"
              "    for (uint32_t i = 0; i < PURR_GAME_PLAYERS; i++) purr_write_u64(&out, w->purr_lifecycle_occurrences[i]);\n"
              "    purr_write_u64(&out, w->purr_main_occurrence);\n");
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (!client_singleton(prog, d)) continue;
        if (d->builtin && str_eq_c(d->name, "purr_command_state")) {
            sb_printf(o, "    {\n    %s permitted_commands = {0};\n", type_cname(d));
            for (int k = 0; k < d->fields.count; k++) {
                const field *f = &d->fields.items[k];
                uint32_t player = 0;
                int start = 0;
                while (start < f->name.len && (f->name.ptr[start] < '0' || f->name.ptr[start] > '9')) start++;
                for (; start < f->name.len && f->name.ptr[start] >= '0' && f->name.ptr[start] <= '9'; start++)
                    player = player * 10u + (uint32_t)(f->name.ptr[start] - '0');
                sb_printf(o, "    if (recipient.id == %uu) permitted_commands.%s = w->%s.%s;\n", player + 1u,
                          field_cname(f), type_cname(d), field_cname(f));
            }
            sb_printf(o, "    purr_client_put%d(&out, &permitted_commands, 0);\n    }\n", client_codec_id(&codec, (type){TY_SINGLETON, (decl *)d}));
        } else gen_client_put_singleton(g, &codec, d, "&out");
    }
    if (prog->input) {
        const int input = client_codec_id(&codec, (type){TY_INPUT, prog->input});
        sb_put(o, "    bool allowed[PURR_GAME_PLAYERS + 1u];\n    purr_client_input_mask(w, recipient, allowed);\n"
                  "    for (uint32_t slot = 0; slot <= PURR_GAME_PLAYERS; slot++) {\n");
        sb_printf(o, "        %s current = w->inputs[slot], previous = w->previous_inputs[slot];\n", type_cname(prog->input));
        sb_put(o, "        if (!allowed[slot]) { current = ");
        gen_value(g, o, prog->input, NULL, 0);
        sb_put(o, "; previous = current; }\n"
                  "        if (slot != (uint32_t)purr_player_index(recipient)) previous = current;\n");
        sb_printf(o, "        purr_client_put%d(&out, &current, 0);\n        purr_client_put%d(&out, &previous, 0);\n    }\n", input, input);
    }
    sb_printf(o, "%s    *out_ = out;\n}\n\n", values_back);

    // One entity's record, or an object's
    sb_put(o, "PURR_HELPER void purr_client_put_record(purr_writer *out, const purr_world *w, const purr_entity e, const uint32_t archetype,\n"
              "                                        const uint32_t row, const purr_player_id recipient)\n{\n"
              "    (void)row;\n    (void)recipient;\n");
    if (keyed) sb_put(o, "    if (archetype >= PURR_CLIENT_ARCHETYPES) { purr_client_put_object(out, w, archetype - PURR_CLIENT_ARCHETYPES, row + 1u); return; }\n");
    gen_client_values_by(g, o, "w", "PURR_VALUE_KEYS", "    ");
    sb_put(o, "    switch (archetype) {\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    case %d: {\n", a);
        gen_client_put_row(g, &codec, a);
        sb_put(o, "        break;\n    }\n");
    }
    sb_printf(o, "    default: break;\n    }\n%s}\n\n", values_back);

    // For tests (a build that says PURR_CLIENT_CHANGES_STATS): the repairs worked out from the rows written down, those
    // that walked every row, and the rows the first looked at
    sb_put(o, "#ifdef PURR_CLIENT_CHANGES_STATS\nuint64_t purr_client_changes_stats[3];\n#endif\n\n");
    // The entities a recipient may have, each with what it hashes to as permitted
    sb_put(o, "typedef struct purr_client_seen { purr_entity e; uint64_t hash; uint32_t archetype, row; } purr_client_seen;\n"
              "typedef struct purr_client_seen_list { purr_client_seen *items; uint32_t count, room; } purr_client_seen_list;\n\n"
              "PURR_HELPER void purr_client_seen_push(purr_client_seen_list *l, const purr_entity e, const uint32_t archetype, const uint32_t row,\n"
              "                                       const uint64_t hash)\n{\n"
              "    if (l->count == l->room) {\n        l->room = l->room ? l->room * 2u : 256u;\n"
              "        l->items = realloc(l->items, (size_t)l->room * sizeof *l->items);\n        if (!l->items) purr_out_of_memory();\n    }\n"
              "    l->items[l->count++] = (purr_client_seen){e, hash, archetype, row};\n}\n\n");
    gen_client_objects_seen(g);
    // One row, read where it is: who may have it and each component that can be denied, through the walk's views
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        const int n = client_deniable(g, a, deniable);
        sb_printf(o, "PURR_HELPER void purr_client_see_row%d(const purr_world *w, const purr_player_id recipient, const uint32_t row, %shs,\n"
                     "                                      purr_visibility_walk *walk%s, purr_client_seen_list *seen)\n{\n", a, hasher_type, objects_param);
        sb_printf(o, "    const purr_entity e = *%s;\n    const purr_location loc = {%du, row};\n",
                  arch_cell(g, "w", a, 0, "purr_entity", "row", false), a);
        sb_put(o, "    Visibility policy = {0};\n    bool has_policy = false;\n    int64_t groups[2];\n"
                  "    // (A player's world has no groups: what it holds is what the player may have, but what its own ticks hid from it)\n"
                  "    const bool client = w->purr_visibility_state.client != 0;\n"
                  "    const Audience base = !client ? purr_visibility_base_at(w, e, loc, &policy, &has_policy, walk, groups)\n"
                  "        : purr_visibility_client_hidden_at(w, e, loc, walk) ? (Audience){0} : PURR_AUDIENCE_ALL;\n"
                  "    if (!purr_audience_contains(base, recipient)) return;\n");
        sb_printf(o, "    uint64_t mask = 0, terms[%d];\n", n ? n : 1);
        for (int k = 0; k < n; k++) {
            if (comp_sparse(g, deniable[k])) sb_printf(o, "    if (%s) mask |= 1ull << %d;\n", presence_cell(g, "w", a, deniable[k], "row", false), k);
            else sb_printf(o, "    mask |= 1ull << %d;\n", k);
        }
        sb_printf(o, "    uint64_t sum = purr_client_entity_hash%d(w, e, loc, mask, hs, terms);\n", a);
        for (int k = 0; k < n; k++) {
            sb_printf(o, "    if (!client && ((mask >> %d) & 1u) && !purr_audience_contains(purr_visibility_denied_at(w, &policy, has_policy, base, %du), recipient))\n"
                         "        sum -= terms[%d];\n", k, (unsigned)deniable[k], k);
        }
        if (keyed && arch_refers(g, a)) {
            sb_put(o, "    uint64_t refs = 0; // Which objects it refers to, as it is in the hash (gen_client_objects_hashes)\n");
            gen_client_row_objects(g, a, deniable, n, false, "    ");
            sb_printf(o, "    purr_client_seen_push(seen, e, %du, row, purr_client_mix(sum) + refs);\n}\n\n", a);
            continue;
        }
        sb_printf(o, "%s    purr_client_seen_push(seen, e, %du, row, purr_client_mix(sum));\n}\n\n", keyed ? "    (void)objects;\n" : "", a);
    }
    // The rows to look at where only some are (`bits`, a bit a row for each archetype): the first at or after `from`,
    // or `end`
    sb_put(o, "PURR_HELPER uint32_t purr_client_bit_from(const uint64_t *bits, uint32_t from, const uint32_t end)\n{\n"
              "    while (from < end) {\n"
              "        const uint64_t word = bits[from >> 6] >> (from & 63u);\n"
              "        if (word) {\n            from += (uint32_t)__builtin_ctzll(word);\n            return from < end ? from : end;\n        }\n"
              "        if ((from | 63u) == UINT32_MAX) return end;\n"
              "        from = (from | 63u) + 1u;\n    }\n"
              "    return end;\n}\n\n");
    sb_printf(o, "PURR_HELPER void purr_client_see(const purr_world *w, const purr_player_id recipient, %shs%s, purr_client_seen_list *seen,\n"
                 "                                 uint64_t *const *bits)\n{\n"
                 "    purr_visibility_walk walk = {0};\n    purr_map_view_none(&walk.groups);\n", hasher_type, objects_param);
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    for (uint32_t row = 0; row < w->%s.count; row++) {\n", arch_name(g, a));
        sb_printf(o, "        if (bits && (row = purr_client_bit_from(bits[%d], row, w->%s.count)) >= w->%s.count) break;\n", a, arch_name(g, a), arch_name(g, a));
        sb_printf(o, "        if (purr_row_gone(%s)) continue; // A hole (purr_table_remove)\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        sb_printf(o, "        purr_client_see_row%d(w, recipient, row, hs, &walk%s, seen);\n    }\n", a, objects_arg);
    }
    sb_put(o, "}\n\n");
    if (heapy) {
        // The world the tick's check last hashed, with what it kept of each row (client_spans_codegen.inc): who may
        // have it and the terms of its sum, read rather than worked out again. A row with nothing kept is read.
        sb_printf(o, "PURR_HELPER void purr_client_see_kept(const purr_world *w, const purr_player_id recipient, struct purr_client_kept *kept,\n"
                     "                                      purr_client_hasher *hs%s, purr_client_seen_list *seen, uint64_t *const *bits)\n{\n"
                     "    purr_visibility_walk walk = {0};\n    purr_map_view_none(&walk.groups);\n", objects_param);
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (arch_local(g, a)) continue;
            const int n = client_deniable(g, a, deniable);
            int m = 0;
            for (int c = 0; c < prog->components.count; c++) m += arch_stores(g, a, c);
            if (!m) m = 1;
            sb_printf(o, "    {\n        const purr_client_rows *r = &kept->rows[%d];\n", a);
            sb_printf(o, "        for (uint32_t row = 0; row < w->%s.count; row++) {\n", arch_name(g, a));
            sb_printf(o, "            if (bits && (row = purr_client_bit_from(bits[%d], row, w->%s.count)) >= w->%s.count) break;\n", a, arch_name(g, a), arch_name(g, a));
            sb_printf(o, "            if (purr_row_gone(%s)) continue;\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
            sb_printf(o, "            if (row >= r->room || r->parts != %du || (r->flags[row] & (PURR_CLIENT_HASHED | PURR_CLIENT_SEEN)) != (PURR_CLIENT_HASHED | PURR_CLIENT_SEEN)) {\n"
                         "                purr_client_see_row%d(w, recipient, row, hs, &walk%s, seen);\n                continue;\n            }\n", (unsigned)m, a, objects_arg);
            sb_put(o, "            if (!purr_audience_contains(r->audience[row], recipient)) continue;\n"
                      "            uint64_t sum = r->has[row * 2u + 1u];\n");
            for (int k = 0; k < n; k++) {
                sb_printf(o, "            if (((r->has[row * 2u] >> %d) & 1u) && !purr_audience_contains(r->denied[(size_t)row * %du + %du], recipient))\n"
                             "                sum -= r->terms[(size_t)row * %du + %du];\n",
                          k, (unsigned)n, (unsigned)k, (unsigned)m, (unsigned)client_part_of(g, a, deniable[k]));
            }
            const bool refers = keyed && arch_refers(g, a);
            if (refers) {
                sb_printf(o, "            const purr_entity e = *%s;\n            uint64_t refs = 0;\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
                gen_client_row_objects(g, a, deniable, n, true, "            ");
            }
            sb_printf(o, "            purr_client_seen_push(seen, *%s, %du, row, purr_client_mix(sum)%s);\n        }\n    }\n",
                      arch_cell(g, "w", a, 0, "purr_entity", "row", false), a, refers ? " + refs" : "");
        }
        sb_put(o, "}\n\n");
    }
    // An identity's hash: the slot it's looked for from, the name a plan gives it (its first bytes), and from its
    // upper half its group in a machine's sums
    sb_put(o, "PURR_HELPER uint64_t purr_client_name(const purr_entity e)\n{\n"
              "    return purr_client_mix(e.birth * 0x9e3779b97f4a7c15ull ^ e.lineage);\n}\n\n"
              "PURR_HELPER uint32_t purr_client_seen_slot(const purr_entity e, const uint32_t slots)\n{\n"
              "    return (uint32_t)purr_client_name(e) & (slots - 1u);\n}\n\n"
              "PURR_HELPER uint32_t purr_client_group(const purr_entity e, const uint32_t groups)\n{\n"
              "    return (uint32_t)(purr_client_name(e) >> 32) & (groups - 1u);\n}\n\n"
              "PURR_HELPER bool purr_client_group_apart(const uint8_t *apart, const uint32_t group)\n{\n"
              "    return apart[group >> 3] >> (group & 7u) & 1u;\n}\n\n");

    // The server's side: the plan, `now` and `was`. Every row of both worlds is looked at (`walk`, or nothing better is
    // known), or only the rows the ticks' checks wrote down as changed between the two (`found`): the lists of what
    // the recipient may have then leave out rows that are the same in both, which no plan names, so the plan, `now`
    // and `was` are the same bytes either way
    const bool masked = heapy && client_changes_masked(prog);
    const int archetypes = prog->archetypes.count > 0 ? prog->archetypes.count : 1; // (C has no empty arrays)
    if (heapy) {
        // Where two worlds are in the journal (by their hashes, so by what they hold: not a world's address or its
        // tick, which a world changed outside a tick would still have), the nodes between them: every row that differs
        // for anyone is in those after the earlier, up to the later. Not where a check between them wrote none (one of
        // a run that each wrote most of the world's rows), or they're more in all than it's worth. The world the match ticks, at the tick its check last kept its
        // rows at (`current`), is the last node, as it is the world those rows are trusted to be (purr_client_see_kept)
        sb_put(o, "#ifdef PURR_CLIENT_COUNTS\n#define PURR_CLIENT_WALKED(i) __atomic_add_fetch(&purr_client_counts[i], 1u, __ATOMIC_RELAXED)\n"
                  "#else\n#define PURR_CLIENT_WALKED(i) ((void)0)\n#endif\n");
        sb_put(o, "PURR_HELPER bool purr_client_journal_between(const purr_client_journal *j, const purr_world *w, const purr_world *b,\n"
                  "                                             const bool current, const uint64_t rows, uint32_t *after, uint32_t *upto)\n{\n"
                  "    if (!j->node_count) return false;\n"
                  "    int64_t at = current ? (int64_t)j->node_count - 1 : -1, base = -1;\n"
                  "    if (at < 0) {\n"
                  "        const uint64_t now = purr_world_hash(w);\n"
                  "        for (uint32_t i = j->node_count; i-- > 0 && at < 0;) if (j->nodes[i].world == now) at = i;\n    }\n"
                  "    if (at < 0) {\n        PURR_CLIENT_WALKED(28);\n        return false;\n    }\n"
                  "    const uint64_t was = purr_world_hash(b);\n"
                  "    for (uint32_t i = j->node_count; i-- > 0 && base < 0;) if (j->nodes[i].world == was) base = i;\n"
                  "    if (base < 0) {\n        PURR_CLIENT_WALKED(29);\n        return false;\n    }\n"
                  "    *after = (uint32_t)(at < base ? at : base);\n    *upto = (uint32_t)(at < base ? base : at);\n"
                  "    uint64_t all = 0;\n"
                  "    for (uint32_t i = *after + 1u; i <= *upto; i++) {\n"
                  "        if (j->nodes[i].all) all = UINT64_MAX;\n        else if (all != UINT64_MAX) all += j->nodes[i].count;\n    }\n"
                  "    if (all > 8u * rows + 4096u) {\n        PURR_CLIENT_WALKED(30);\n        return false;\n    }\n"
                  "    return true;\n}\n\n");
        sb_printf(o, "// ...and a bit for each of their rows that could be another for `recipient` (`bits`, of `rows` rows an archetype)\n"
                     "PURR_HELPER void purr_client_journal_mark(const purr_client_journal *j, const uint32_t after, const uint32_t upto,\n"
                     "                                          const purr_player_id recipient, uint64_t *const *bits, const uint32_t *rows)\n{\n"
                     "    (void)recipient;\n"
                     "    const purr_client_change *c = j->items + j->nodes[after + 1u].from;\n"
                     "    const purr_client_change *const end = j->items + j->nodes[upto].from + j->nodes[upto].count;\n"
                     "    for (; c < end; c++) {\n"
                     "        if (c->archetype >= %du || c->row >= rows[c->archetype]%s) continue;\n"
                     "        bits[c->archetype][c->row >> 6] |= 1ull << (c->row & 63u);\n    }\n}\n\n",
                  archetypes, masked ? " || !purr_audience_contains(c->who, recipient)" : "");
    }
    // The entities of two worlds as a recipient may have them, each of the world's against the one it was
    sb_put(o, "typedef struct purr_client_compared {\n"
              "    purr_client_seen_list now, was; // The world's, and those of the one before\n"
              "    uint8_t *kind;   // Each of `now`: 0 the same, 1 another value of it, 2 new to the recipient\n"
              "    uint32_t *match; // ...and where it is in `was`, for one it had\n"
              "    uint8_t *left;   // Each of `was`: 1 where the recipient still has it\n"
              "    uint32_t records, had, gone; // How many of `now` aren't the same, those of them it had, and of `was` that left\n");
    if (waits) sb_put(o, "    purr_client_waits waits; // The waits it's told that aren't the same (purr/client_waits.h)\n");
    sb_put(o, "} purr_client_compared;\n\n"
              "PURR_HELPER void purr_client_compared_free(purr_client_compared *c)\n{\n"
              "    free(c->now.items);\n    free(c->was.items);\n    free(c->kind);\n    free(c->match);\n    free(c->left);\n");
    if (waits) sb_put(o, "    purr_client_waits_free(&c->waits);\n");
    sb_put(o, "    memset(c, 0, sizeof *c);\n}\n\n"
              "// Both worlds the match's, or both one player's machine's\n"
              "static bool purr_client_compare(const purr_world *w, const purr_world *b, const void *lineage, const purr_player_id recipient,\n"
              "                                const bool walk, bool *found, purr_client_compared *out)\n{\n"
              "    (void)lineage;\n    (void)walk;\n    *found = false;\n    memset(out, 0, sizeof *out);\n"
              "    if (w->purr_visibility_state.client != b->purr_visibility_state.client) return false;\n"
              "    purr_client_seen_list ln = {0}, lb = {0};\n");
    gen_client_values_by(g, o, "w", "PURR_VALUE_NONE", "    ");
    if (keyed) sb_put(o, "    purr_client_objects objects;\n");
    if (heapy) {
        sb_printf(o, "    // Both worlds are one match's, sharing their pages: one memo, the match's own (the world it ticks), read and\n"
                     "    // not written, so the server can read several players' repairs at once (each on its own thread)\n"
                     "    const purr_client_memo *memo = purr_client_memo_share(lineage);\n"
                     "    purr_client_hasher hasher = {.out = {.grows = true}, .shared = memo, .reading = true};\n    purr_client_hasher *hs = &hasher;\n"
                     "    // The rows to look at, where the match's checks wrote down what changed between the two worlds\n"
                     "    uint64_t *bits[%d] = {0}, *marks = NULL;\n    uint32_t after = 0, upto = 0;\n"
                     "    const uint32_t rows[%d] = {", archetypes, archetypes);
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (arch_local(g, a)) sb_printf(o, "%s0u", a ? ", " : "");
            else sb_printf(o, "%sw->%s.count > b->%s.count ? w->%s.count : b->%s.count", a ? ", " : "", arch_name(g, a), arch_name(g, a),
                           arch_name(g, a), arch_name(g, a));
        }
        if (!prog->archetypes.count) sb_put(o, "0u");
        sb_printf(o, "};\n    uint64_t every = 0;\n    size_t words = 0;\n"
                     "    for (uint32_t a = 0; a < %du; a++) {\n        every += rows[a];\n        words += (rows[a] + 63u) >> 6;\n    }\n"
                     "    // (The world the match ticks, as this tick's check left it: below)\n"
                     "    const bool current = w == lineage && memo && memo->world == lineage && memo->rows && memo->rows->any\n"
                     "        && memo->rows->tick == (uint32_t)w->Time.tick;\n"
                     "    if (!walk && memo && memo->world == lineage && memo->rows\n"
                     "        && purr_client_journal_between(&memo->rows->journal, w, b, current, every, &after, &upto)) {\n"
                     "        marks = calloc(words ? words : 1u, sizeof *marks);\n        if (!marks) purr_out_of_memory();\n"
                     "        words = 0;\n"
                     "        for (uint32_t a = 0; a < %du; a++) {\n            bits[a] = marks + words;\n            words += (rows[a] + 63u) >> 6;\n        }\n"
                     "        if (upto > after) purr_client_journal_mark(&memo->rows->journal, after, upto, recipient, bits, rows);\n",
                  archetypes, archetypes);
        // An object isn't in a row, and one the recipient has is one some place they have leads to: those are all looked at
        for (int a = 0; keyed && a < prog->archetypes.count; a++) {
            if (!arch_local(g, a) && arch_refers(g, a)) sb_printf(o, "        if (rows[%d]) memset(bits[%d], 0xff, (size_t)((rows[%d] + 63u) >> 6) * sizeof *marks);\n", a, a, a);
        }
        sb_put(o,    "        *found = true;\n"
                     "#if defined(PURR_CLIENT_COUNTS) || defined(PURR_CLIENT_CHANGES_STATS)\n"
                     "        uint64_t looked = 0;\n        for (size_t i = 0; i < words; i++) looked += (uint64_t)__builtin_popcountll(marks[i]);\n#endif\n"
                     "#ifdef PURR_CLIENT_COUNTS\n        __atomic_add_fetch(&purr_client_counts[26], looked, __ATOMIC_RELAXED);\n#endif\n"
                     "#ifdef PURR_CLIENT_CHANGES_STATS\n        __atomic_add_fetch(&purr_client_changes_stats[2], looked, __ATOMIC_RELAXED);\n#endif\n"
                     "    }\n"
                     "    uint64_t *const *const some = *found ? bits : NULL;\n");
        sb_put(o, "    purr_text_use((purr_heaps *)&b->heap, NULL);\n");
        const char *see_objects = keyed ? ", &objects" : "";
        if (keyed) sb_put(o, "    purr_client_objects_begin(&objects, b, false);\n");
        sb_printf(o, "    hs->heaps = (purr_heaps *)(uintptr_t)&b->heap;\n    purr_client_see(b, recipient, hs%s, &lb, some);\n", see_objects);
        if (keyed) sb_put(o, "    purr_client_see_objects(&objects, recipient, &lb);\n    purr_client_objects_begin(&objects, w, false);\n");
        sb_printf(o, "    purr_text_use((purr_heaps *)&w->heap, NULL);\n"
                  "    hs->heaps = (purr_heaps *)(uintptr_t)&w->heap;\n"
                  "    // The world the match ticks, as this tick's check left it: what it kept of each row. Kept at another tick\n"
                  "    // (no check since the world last ticked), what it kept is of another world, and each row is read\n"
                  "    if (current) purr_client_see_kept(w, recipient, memo->rows, hs%s, &ln, some);\n"
                  "    else purr_client_see(w, recipient, hs%s, &ln, some);\n%s"
                  "    free(marks);\n"
                  "    purr_client_memo_unshare(memo);\n    free(hs->out.data);\n    free(hs->reach);\n", see_objects, see_objects,
                  keyed ? "    purr_client_see_objects(&objects, recipient, &ln);\n" : "");
    } else {
        sb_put(o, "    purr_writer scratch = {.grows = true};\n"
                  "    purr_text_use((purr_heaps *)&b->heap, NULL);\n    purr_client_see(b, recipient, &scratch, &lb, NULL);\n"
                  "    purr_text_use((purr_heaps *)&w->heap, NULL);\n    purr_client_see(w, recipient, &scratch, &ln, NULL);\n"
                  "    free(scratch.data);\n");
    }
    sb_put(o, "    // Each of the world's against the one it was: 0 the same, 1 another value of it, 2 new to the recipient\n"
              "    uint32_t slots = 16u;\n    while (slots < lb.count * 2u) slots *= 2u;\n"
              "    uint32_t *table = calloc(slots, sizeof *table);\n"
              "    uint8_t *left = calloc(lb.count ? lb.count : 1u, 1), *kind = calloc(ln.count ? ln.count : 1u, 1);\n"
              "    uint32_t *match = calloc(ln.count ? ln.count : 1u, sizeof *match);\n"
              "    if (!table || !left || !kind || !match) purr_out_of_memory();\n    uint32_t had = 0;\n"
              "    for (uint32_t i = 0; i < lb.count; i++) {\n"
              "        uint32_t s = purr_client_seen_slot(lb.items[i].e, slots);\n"
              "        while (table[s]) s = (s + 1u) & (slots - 1u);\n        table[s] = i + 1u;\n    }\n"
              "    uint32_t records = 0, gone = lb.count;\n"
              "    for (uint32_t i = 0; i < ln.count; i++) {\n"
              "        const purr_client_seen *n = &ln.items[i];\n        uint32_t found = 0;\n"
              "        for (uint32_t s = purr_client_seen_slot(n->e, slots); table[s]; s = (s + 1u) & (slots - 1u)) {\n"
              "            if (purr_entity_equal(lb.items[table[s] - 1u].e, n->e)) { found = table[s]; break; }\n        }\n"
              "        if (!found) { kind[i] = 2u; records++; continue; }\n"
              "        const purr_client_seen *h = &lb.items[found - 1u];\n"
              "        left[found - 1u] = 1u;\n        gone--;\n        match[i] = found - 1u;\n"
              "        if (h->archetype != n->archetype || h->hash != n->hash) { kind[i] = 1u; records++; had++; }\n    }\n"
              "    free(table);\n"
              "    *out = (purr_client_compared){.now = ln, .was = lb, .kind = kind, .match = match, .left = left, .records = records, .had = had, .gone = gone};\n");
    gen_client_waits_compared(g);
    if (keyed) {
        sb_put(o, values_back);
        gen_client_stores(g, o, "w", "    ");
    }
    sb_put(o, "    return true;\n}\n\n"
              "// A sum for each group of the entities that aren't the same (purr_client_sums, purr/session.h)\n"
              "PURR_HELPER void purr_client_sum_up(const purr_client_compared *c, purr_client_sums *sums)\n{\n"
              "    uint64_t of[PURR_CLIENT_GROUPS_MOST] = {0};\n"
              "    for (uint32_t i = 0; i < c->now.count; i++) {\n        if (!c->kind[i]) continue;\n"
              "        const purr_client_seen *n = &c->now.items[i];\n"
              "        of[purr_client_group(n->e, sums->count)] += purr_client_mix(purr_client_name(n->e) + 0x9e3779b97f4a7c15ull * (n->hash ^ n->archetype));\n    }\n"
              "    for (uint32_t i = 0; i < c->was.count; i++) {\n        if (c->left[i]) continue;\n"
              "        of[purr_client_group(c->was.items[i].e, sums->count)] += purr_client_mix(purr_client_name(c->was.items[i].e) ^ 0x676f6e6521ull);\n    }\n");
    if (waits) sb_put(o, "    purr_client_waits_sum(&purr_client_wait_game_of, &c->waits, of, sums->count);\n");
    sb_printf(o, ""
              "    for (uint32_t i = 0; i < sums->count; i++) sums->of[i] = of[i] ? (uint16_t)purr_client_mix(of[i]) : 0u;\n}\n\n"
              "// Leaves out what isn't in a group marked `apart`, as if it were the same in both%s\n"
              "PURR_HELPER void purr_client_compared_keep(purr_client_compared *c, const uint8_t *apart, const uint32_t groups%s)\n{\n"
              "    for (uint32_t i = 0; i < c->now.count; i++) {\n%s",
              // One that's gone on both machines is in no such group, and what's put back can say it till the server's plan is taken
              keyed ? ". But, going `back`, no object the machine hasn't got:\n// what's put back can have one that the server's plan, taken next, takes from it again" : "",
              keyed ? ", const bool back" : "", keyed ? "        if (back && c->kind[i] == 2u && c->now.items[i].archetype >= PURR_CLIENT_ARCHETYPES) continue;\n" : "");
    sb_put(o, ""
              "        if (!c->kind[i] || purr_client_group_apart(apart, purr_client_group(c->now.items[i].e, groups))) continue;\n"
              "        c->had -= c->kind[i] == 1u;\n        c->records--;\n        c->kind[i] = 0;\n    }\n"
              "    for (uint32_t i = 0; i < c->was.count; i++) {\n"
              "        if (c->left[i] || purr_client_group_apart(apart, purr_client_group(c->was.items[i].e, groups))) continue;\n"
              "        c->left[i] = 1u;\n        c->gone--;\n    }\n");
    if (waits) sb_put(o, "    purr_client_waits_keep(&purr_client_wait_game_of, &c->waits, apart, groups);\n");
    sb_put(o, "}\n\n");
    if (keyed) sb_put(o, "// One of the objects a plan says, and where the comparison has it\n"
                         "typedef struct purr_client_told {\n    purr_client_seen seen;\n    uint32_t match;\n    uint8_t kind;\n} purr_client_told;\n\n"
                         "static int purr_client_told_order(const void *x, const void *y)\n{\n"
                         "    const purr_client_seen *a = &((const purr_client_told *)x)->seen, *b = &((const purr_client_told *)y)->seen;\n"
                         "    if (a->archetype != b->archetype) return a->archetype < b->archetype ? -1 : 1;\n"
                         "    return a->e.lineage < b->e.lineage ? -1 : a->e.lineage > b->e.lineage ? 1 : 0;\n}\n\n"
                         "// An object goes with the last place that has it, so a plan says none of those that left. The others it says by\n"
                         "// their keys: the order the machine has them in says what else was made and let go\n"
                         "PURR_HELPER void purr_client_compared_objects(purr_client_compared *c)\n{\n"
                         "    uint32_t from = 0, n = 0;\n"
                         "    while (from < c->now.count && c->now.items[from].archetype < PURR_CLIENT_ARCHETYPES) from++;\n"
                         "    for (uint32_t i = from; i < c->now.count; i++) n += c->kind[i] != 0u;\n"
                         "    if (n > 1u) {\n"
                         "        purr_client_told *told = malloc((size_t)n * sizeof *told);\n        if (!told) purr_out_of_memory();\n"
                         "        n = 0;\n"
                         "        for (uint32_t i = from; i < c->now.count; i++) if (c->kind[i]) told[n++] = (purr_client_told){c->now.items[i], c->match[i], c->kind[i]};\n"
                         "        qsort(told, n, sizeof *told, purr_client_told_order);\n        n = 0;\n"
                         "        for (uint32_t i = from; i < c->now.count; i++) {\n            if (!c->kind[i]) continue;\n"
                         "            c->now.items[i] = told[n].seen;\n            c->match[i] = told[n].match;\n            c->kind[i] = told[n++].kind;\n        }\n"
                         "        free(told);\n    }\n"
                         "    for (uint32_t i = 0; i < c->was.count; i++) {\n"
                         "        if (c->left[i] || c->was.items[i].archetype < PURR_CLIENT_ARCHETYPES) continue;\n"
                         "        c->left[i] = 1u;\n        c->gone--;\n    }\n}\n\n");
    // The plan: how many bytes a name has, the records in runs of one archetype, had or new, and those that left. An
    // entity both machines have goes by its name, as few of its bytes as tell it from every other of `of` entities (but
    // once in 65,536 repairs, which the recipient refuses, and has its world again); a new one by its identity. `of` is
    // what the recipient said it has: this machine's own count has those hidden from it in it, and a name's length
    // would tell of them
    sb_put(o, "PURR_HELPER void purr_client_put_name(purr_writer *out, const purr_entity e, const uint32_t bytes)\n{\n"
              "    const uint64_t name = purr_client_name(e);\n"
              "    for (uint32_t i = 0; i < bytes; i++) purr_write_u8(out, (uint8_t)(name >> (8u * i)));\n}\n\n"
              "PURR_HELPER void purr_client_put_plan(purr_writer *plan, const purr_client_compared *c, const uint64_t of)\n{\n"
              "    uint32_t bytes = 3u;\n    const uint64_t named = (uint64_t)c->had + c->gone;\n"
              "    while (bytes < 8u && named && of > ((UINT64_C(1) << (8u * bytes - 16u)) - 1u) / named) bytes++;\n"
              "    purr_write_u8(plan, (uint8_t)(0x50u | bytes));\n    purr_write_varint(plan, c->records);\n"
              "    uint64_t birth = 0;\n"
              "    // Changed (`kind == 1`) records first so they align one-for-one with `was`, then newly visible (`kind == 2`).\n"
              "    for (uint8_t want = 1u; want <= 2u; want++) {\n"
              "        for (uint32_t i = 0; i < c->now.count; i++) {\n            if (c->kind[i] != want) continue;\n"
              "            const uint32_t archetype = c->now.items[i].archetype;\n"
              "            uint32_t run = 0, end = i;\n"
              "            for (uint32_t k = i; k < c->now.count; k++) {\n                if (c->kind[k] != want) continue;\n"
              "                if (c->now.items[k].archetype != archetype) break;\n                run++;\n                end = k;\n            }\n"
              "            purr_write_varint64(plan, (uint64_t)run << 1 | (want == 1u));\n            purr_write_varint(plan, archetype);\n"
              "            for (uint32_t k = i; k <= end; k++) {\n                if (c->kind[k] != want) continue;\n"
              "                const purr_entity e = c->now.items[k].e;\n"
              "                if (want == 1u) { purr_client_put_name(plan, e, bytes); continue; }\n"
              "                // (A birth is a small clock value shared by many entities: 0 repeats the last, else birth + 1)\n"
              "                purr_write_varint64(plan, e.birth == birth ? 0u : e.birth + 1u);\n"
              "                birth = e.birth;\n                purr_write_u64(plan, e.lineage);\n            }\n"
              "            i = end;\n        }\n    }\n"
              "    purr_write_varint(plan, c->gone);\n"
              "    for (uint32_t i = 0; i < c->was.count; i++) if (!c->left[i]) purr_client_put_name(plan, c->was.items[i].e, bytes);\n}\n\n");
    // The recipient's side: how many entities it has, and objects of the match's, for the server to name them by
    sb_put(o, "static uint64_t purr_game_client_rows(const void *world)\n{\n    const purr_world *w = world;\n    uint64_t rows = 1u;\n    (void)w;\n");
    for (int a = 0; a < prog->archetypes.count; a++) if (!arch_local(g, a)) sb_printf(o, "    rows += w->%s.count;\n", arch_name(g, a));
    if (keyed) sb_put(o, "    for (uint32_t s = 0; s < PURR_CLIENT_OBJECT_TYPES; s++) rows += w->purr_stores[s].count;\n");
    sb_put(o, "    return rows;\n}\n\n");
    sb_put(o, "static bool purr_client_changes_work(const void *world, const void *before, const void *lineage, const purr_player_id recipient,\n"
              "                                     const uint64_t rows, const purr_client_sums *own, uint8_t *apart, purr_writer *plan_out, purr_writer *now_out,\n"
              "                                     purr_writer *was_out, uint32_t *changed_size, purr_writer *ends_out, const bool walk, bool *found)\n{\n"
              "    const purr_world *w = world, *b = before;\n    purr_client_compared c;\n    *found = false;\n"
              "    if (own && (!own->count || own->count > PURR_CLIENT_GROUPS_MOST || (own->count & (own->count - 1u)))) return false;\n"
              "    if (w->purr_visibility_state.client || b->purr_visibility_state.client) return false;\n"
              "    if (!purr_client_compare(w, b, lineage, recipient, walk, found, &c)) return false;\n"
              "    if (own) {\n"
              "        // The groups its own run left otherwise than this one: their entities alone are sent\n"
              "        purr_client_sums sums = {.count = own->count};\n        purr_client_sum_up(&c, &sums);\n"
              "        memset(apart, 0, PURR_CLIENT_GROUPS_MOST / 8u);\n"
              "        for (uint32_t i = 0; i < sums.count; i++) if (sums.of[i] != own->of[i]) apart[i >> 3] |= (uint8_t)(1u << (i & 7u));\n"
              "        purr_client_compared_keep(&c, apart, sums.count");
    sb_put(o, keyed ? ", false);\n    }\n" : ");\n    }\n");
    if (keyed) sb_put(o, "    purr_client_compared_objects(&c);\n");
    sb_put(o, "    // Into the caller's writers, from their starts, in the room they have\n"
              "    purr_writer plan = *plan_out, nw = *now_out, ws = *was_out;\n"
              "    purr_writer en = ends_out ? *ends_out : (purr_writer){0};\n"
              "    plan.size = nw.size = ws.size = en.size = 0;\n    plan.overflow = nw.overflow = ws.overflow = en.overflow = false;\n"
              "    plan.grows = nw.grows = ws.grows = en.grows = true;\n"
              "    purr_client_put_plan(&plan, &c, rows);\n"
              "    if (ends_out) purr_write_u32(&en, c.records);\n"
              "    uint32_t changed = 0;\n");
    if (handles) sb_put(o, "    purr_client_handles noted = {0}, had = {0};\n    purr_client_noting = &noted;\n");
    sb_put(o, "    purr_client_put_shared(&nw, w, recipient);\n"
              "    if (ends_out) purr_write_u32(&en, nw.size);\n"
              "    for (uint8_t want = 1u; want <= 2u; want++) {\n"
              "        for (uint32_t i = 0; i < c.now.count; i++) {\n            if (c.kind[i] != want) continue;\n"
              "            const uint32_t at = nw.size;\n"
              "            purr_client_put_record(&nw, w, c.now.items[i].e, c.now.items[i].archetype, c.now.items[i].row, recipient);\n"
              "            if (want == 1u) changed += nw.size - at;\n"
              "            if (ends_out) { purr_write_u32(&en, nw.size); purr_write_u32(&en, c.now.items[i].archetype); purr_write_u8(&en, want == 1u); }\n"
              "        }\n    }\n");
    if (prog->hierarchy[0]) sb_put(o, "    purr_client_put_hierarchy(&nw, w, recipient);\n");
    if (waits) sb_put(o, "    purr_client_waits_put(&purr_client_wait_game_of, w, &c.waits, recipient, &nw, w->Time.tick, false);\n");
    if (handles) sb_put(o, "    purr_client_noting = &had;\n");
    sb_put(o, ""
              "    purr_text_use((purr_heaps *)&b->heap, NULL);\n"
              "    purr_client_put_shared(&ws, b, recipient);\n"
              "    if (ends_out) purr_write_u32(&en, ws.size);\n"
              "    for (uint32_t i = 0; i < c.now.count; i++) {\n        if (c.kind[i] != 1u) continue;\n"
              "        const purr_client_seen *h = &c.was.items[c.match[i]];\n"
              "        purr_client_put_record(&ws, b, h->e, h->archetype, h->row, recipient);\n"
              "        if (ends_out) purr_write_u32(&en, ws.size);\n    }\n");
    if (prog->hierarchy[0]) sb_put(o, "    purr_client_put_hierarchy(&ws, b, recipient);\n");
    if (handles) {
        sb_put(o, "    purr_client_noting = NULL;\n    purr_client_handles known = purr_client_known_ended(b, recipient, &had);\n"
                  "    purr_text_use((purr_heaps *)&w->heap, NULL);\n"
                  "    purr_client_waits_note_over(&purr_client_wait_game_of, &c.waits, &noted);\n"
                  "    purr_client_put_ended(&nw, w, recipient, &noted, &known);\n"
                  "    purr_client_handles_free(&noted);\n    purr_client_handles_free(&had);\n    purr_client_handles_free(&known);\n");
    }
    sb_put(o, had_end);
    gen_client_stores(g, o, "w", "    ");
    sb_put(o, ""
              "    purr_text_use((purr_heaps *)&w->heap, NULL);\n"
              "    purr_client_compared_free(&c);\n"
              "    *plan_out = plan;\n    *now_out = nw;\n    *was_out = ws;\n"
              "    if (ends_out) *ends_out = en;\n"
              "    if (plan.overflow || nw.overflow || ws.overflow || en.overflow) purr_out_of_memory();\n"
              "    if (changed_size) *changed_size = changed;\n    return true;\n}\n\n");
    // PURR_CLIENT_SPANS_CHECK works a repair from the rows written down out again from every row, and stops the program
    // where a byte differs, as it does a tick's hashes
    sb_put(o, "static bool purr_game_client_changes(const void *world, const void *before, const void *lineage, const purr_player_id recipient,\n"
              "                                     const uint64_t rows, const purr_client_sums *own, uint8_t *apart, purr_writer *plan, purr_writer *now,\n"
              "                                     purr_writer *was, uint32_t *changed_size, purr_writer *ends)\n{\n"
              "    bool found = false;\n"
              "    const bool made = purr_client_changes_work(world, before, lineage, recipient, rows, own, apart, plan, now, was, changed_size, ends, false, &found);\n"
              "#ifdef PURR_CLIENT_COUNTS\n    if (made) __atomic_add_fetch(&purr_client_counts[found ? 24 : 25], 1u, __ATOMIC_RELAXED);\n#endif\n"
              "#ifdef PURR_CLIENT_CHANGES_STATS\n    if (made) __atomic_add_fetch(&purr_client_changes_stats[found ? 0 : 1], 1u, __ATOMIC_RELAXED);\n#endif\n"
              "#ifdef PURR_CLIENT_SPANS_CHECK\n"
              "    if (made && found) {\n"
              "        uint32_t changed_all = 0;\n        purr_writer plan_all = {0}, now_all = {0}, was_all = {0};\n        bool again = false;\n"
              "        uint8_t apart_all[PURR_CLIENT_GROUPS_MOST / 8u];\n"
              "        const bool all = purr_client_changes_work(world, before, lineage, recipient, rows, own, apart_all, &plan_all, &now_all, &was_all,\n"
              "                                                  &changed_all, NULL, true, &again);\n"
              "        if (!all || plan_all.size != plan->size || memcmp(plan_all.data, plan->data, plan->size) != 0 || now_all.size != now->size\n"
              "            || memcmp(now_all.data, now->data, now->size) != 0 || was_all.size != was->size\n"
              "            || memcmp(was_all.data, was->data, was->size) != 0 || (changed_size && changed_all != *changed_size)) {\n"
              "            fprintf(stderr, \"purr: player %u's repair from the rows written down isn't the one from every row\\n\", recipient.id);\n"
              "            abort();\n        }\n"
              "        free(plan_all.data);\n        free(now_all.data);\n        free(was_all.data);\n    }\n"
              "#endif\n"
              "    return made;\n}\n\n");

    // The recipient's side: a plan read, its names found among a world's entities (to free(); NULL for bytes that
    // aren't one, or a name no entity it has goes by, or two do). Each entity's name is looked up among the plan's,
    // as those are few and the world's entities many
    sb_printf(o, "typedef struct purr_client_planned { purr_entity e; uint32_t archetype%s; bool had; } purr_client_planned;\n\n", keyed ? ", row" : "");
    sb_put(o, "static bool purr_client_find_names(const purr_world *w, purr_client_planned *items, const uint64_t *names, const uint32_t count,\n"
              "                                   const uint32_t bytes)\n{\n"
              "    (void)w;\n    uint32_t wanted = 0, found = 0;\n    for (uint32_t i = 0; i < count; i++) wanted += items[i].had;\n"
              "    if (!wanted) return true;\n"
              "    uint64_t slots = 16u;\n    while (slots < (uint64_t)wanted * 4u) slots *= 2u;\n"
              "    uint32_t *table = calloc(slots, sizeof *table);\n    if (!table) purr_out_of_memory();\n"
              "    const uint64_t mask = bytes < 8u ? (1ull << (8u * bytes)) - 1u : UINT64_MAX;\n    (void)mask;\n    bool ok = true;\n"
              "    for (uint32_t i = 0; ok && i < count; i++) {\n        if (!items[i].had) continue;\n"
              "        uint64_t s = names[i] & (slots - 1u);\n"
              "        for (; table[s]; s = (s + 1u) & (slots - 1u)) if (names[table[s] - 1u] == names[i]) ok = false;\n"
              "        table[s] = i + 1u;\n    }\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    for (uint32_t row = 0; ok && row < w->%s.count; row++) {\n", arch_name(g, a));
        sb_printf(o, "        const purr_entity e = *%s;\n        if (purr_row_gone(&e)) continue;\n",
                  arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        sb_put(o, "        const uint64_t name = purr_client_name(e) & mask;\n"
                  "        for (uint64_t s = name & (slots - 1u); table[s]; s = (s + 1u) & (slots - 1u)) {\n"
                  "            if (names[table[s] - 1u] != name) continue;\n"
                  "            if (purr_visibility_client_hidden(w, e)) break;\n"
                  "            purr_client_planned *const item = &items[table[s] - 1u];\n"
                  "            if (!purr_entity_is_null(item->e)) ok = false;\n            item->e = e;\n            found++;\n            break;\n"
                  "        }\n    }\n");
    }
    if (keyed) {
        sb_put(o, "    for (uint32_t s = 0; s < PURR_CLIENT_OBJECT_TYPES; s++) {\n"
                  "        for (uint32_t id = 1; ok && id <= w->purr_stores[s].count; id++) {\n"
                  "            if (!purr_objects_is_alive(&w->purr_stores[s], purr_objects_descs[s], id)) continue;\n"
                  "            const purr_entity e = {.birth = 0, .lineage = purr_client_object_key(w, s, id)};\n"
                  "            const uint64_t name = purr_client_name(e) & mask;\n"
                  "            for (uint64_t at = name & (slots - 1u); table[at]; at = (at + 1u) & (slots - 1u)) {\n"
                  "                if (names[table[at] - 1u] != name) continue;\n"
                  "                purr_client_planned *const item = &items[table[at] - 1u];\n"
                  "                if (!purr_entity_is_null(item->e) || item->archetype != PURR_CLIENT_ARCHETYPES + s) ok = false;\n"
                  "                item->e = e;\n                item->row = id - 1u;\n                found++;\n                break;\n"
                  "            }\n        }\n    }\n");
    }
    sb_put(o, "    free(table);\n    return ok && found == wanted;\n}\n\n");
    gen_client_waits_find(g);
    sb_put(o, "// The records first, `records` of them, and then those that left, `gone` of them\n"
              "static purr_client_planned *purr_client_read_plan(const purr_world *w, const uint8_t *plan, const uint32_t size, uint32_t *records,\n"
              "                                                  uint32_t *gone)\n{\n"
              "    purr_reader p = {plan, size, 0, false};\n    const uint8_t head = purr_read_u8(&p);\n    const uint32_t bytes = head & 15u;\n"
              "    *records = purr_read_varint(&p);\n    *gone = 0;\n"
              "    // (Each takes three of the plan's bytes at least)\n"
              "    if (p.failed || (head & 0xf0u) != 0x50u || bytes < 3u || bytes > 8u || *records > size / 3u) return NULL;\n"
              "    purr_client_planned *items = calloc((size_t)size / 3u + 1u, sizeof *items);\n"
              "    uint64_t *names = calloc((size_t)size / 3u + 1u, sizeof *names);\n"
              "    if (!items || !names) purr_out_of_memory();\n    uint32_t count = 0;\n    uint64_t birth = 0;\n    bool ok = true;\n"
              "    while (ok && count < *records) {\n"
              "        const uint64_t run = purr_read_varint64(&p);\n        const uint32_t archetype = purr_read_varint(&p);\n"
              "        const bool had = run & 1u;\n"
              "        if (p.failed || !(run >> 1) || run >> 1 > *records - count || run >> 1 > (p.size - p.at) / (had ? bytes : 9u)) {\n            ok = false;\n            break;\n        }\n"
              "        for (uint64_t i = run >> 1; i-- > 0; count++) {\n"
              "            items[count].archetype = archetype;\n            items[count].had = had;\n"
              "            if (had) {\n                for (uint32_t k = 0; k < bytes; k++) names[count] |= (uint64_t)purr_read_u8(&p) << (8u * k);\n                continue;\n            }\n"
              "            const uint64_t next_birth = purr_read_varint64(&p);\n"
              "            if (next_birth) birth = next_birth - 1u;\n"
              "            items[count].e.birth = birth;\n            items[count].e.lineage = purr_read_u64(&p);\n"
              "            if (p.failed || purr_entity_is_null(items[count].e)) ok = false;\n        }\n    }\n"
              "    if (ok) *gone = purr_read_varint(&p);\n"
              "    if (p.failed || *gone > (p.size - p.at) / bytes) ok = false;\n"
              "    for (uint32_t i = 0; ok && i < *gone; i++, count++) {\n        items[count].had = true;\n"
              "        for (uint32_t k = 0; k < bytes; k++) names[count] |= (uint64_t)purr_read_u8(&p) << (8u * k);\n    }\n"
              "    ok = ok && !p.failed && p.at == p.size && purr_client_find_names(w, items, names, count, bytes);\n"
              "    free(names);\n    if (ok) return items;\n    free(items);\n    return NULL;\n}\n\n");

    // `was` again, from the world it confirmed
    sb_put(o, "static uint8_t *purr_game_client_changes_base(const void *world, const purr_player_id recipient, const uint8_t *plan,\n"
              "                                             const uint32_t plan_size, uint32_t *size, purr_writer *ends_out)\n{\n"
              "    const purr_world *w = world;\n    purr_text_use((purr_heaps *)&w->heap, NULL);\n"
              "    uint32_t records = 0, gone = 0;\n"
              "    purr_client_planned *planned = purr_client_read_plan(w, plan, plan_size, &records, &gone);\n"
              "    if (!planned) return NULL;\n"
              "    purr_writer ws = {.grows = true};\n"
              "    purr_writer en = ends_out ? *ends_out : (purr_writer){0};\n"
              "    en.size = 0; en.overflow = false; en.grows = true;\n"
              "    purr_client_put_shared(&ws, w, recipient);\n"
              "    if (ends_out) { purr_write_u32(&en, records); purr_write_u32(&en, ws.size); }\n"
              "    for (uint32_t i = 0; i < records; i++) {\n"
              "        if (ends_out) { purr_write_u32(&en, planned[i].archetype); purr_write_u8(&en, planned[i].had ? 1u : 0u); }\n"
              "        if (!planned[i].had) continue;\n");
    sb_printf(o, "        const purr_location loc = %spurr_entity_location(&w->entities, planned[i].e);\n",
              keyed ? "planned[i].archetype >= PURR_CLIENT_ARCHETYPES ? (purr_location){planned[i].archetype, planned[i].row}\n            : " : "");
    sb_put(o, "        purr_client_put_record(&ws, w, planned[i].e, loc.archetype, loc.row, recipient);\n"
              "        if (ends_out) purr_write_u32(&en, ws.size);\n    }\n"
              "    free(planned);\n");
    if (prog->hierarchy[0]) sb_put(o, "    purr_client_put_hierarchy(&ws, w, recipient);\n");
    sb_put(o, ""
              "    if (ends_out) *ends_out = en;\n"
              "    if (ws.overflow || en.overflow) purr_out_of_memory();\n    *size = ws.size;\n"
              "    if (!ws.data) ws.data = calloc(1, 1);\n    return ws.data;\n}\n\n");

    // Taking an entity out of a recipient's world with nothing happening to it: what it held in the heap goes
    sb_put(o, "PURR_HELPER void purr_client_drop(purr_world *w, const purr_entity e)\n{\n"
              "    const purr_location loc = purr_entity_location(&w->entities, e);\n    switch (loc.archetype) {\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    case %d: {\n", a);
        for (int c = 0; c < prog->components.count; c++) {
            const decl *comp = prog->components.items[c];
            if (!arch_stores(g, a, c) || !decl_needs_own(comp)) continue;
            if (comp_sparse(g, c)) sb_printf(o, "        if (%s)", presence_cell(g, "w", a, c, "loc.row", false));
            else sb_put(o, "       ");
            sb_printf(o, " {\n            %s purr_old;\n            %s;\n", type_cname(comp), comp_take(g, "w", a, c, "loc.row", "purr_old"));
            gen_client_release(g, comp, "purr_old", "            ");
            sb_put(o, "        }\n");
        }
        sb_printf(o, "        purr_table_remove(&w->%s, %s, loc.row, &w->entities, %d);\n        break;\n    }\n", arch_name(g, a), arch_columns(g, a), a);
    }
    sb_put(o, "    default: break;\n    }\n    (void)purr_entity_erase(&w->entities, e);\n}\n\n");

    // A ticked projection owns a resident. Only detach lanes holding its handles,
    // keeping the other pages shared with the confirmed world.
    const bool box3d = has_projected_box3d(prog);
    if (box3d) {
        sb_put(o, "PURR_HELPER void purr_client_clear_handle(purr_table *table, const purr_columns *cols, uint32_t row,\n"
                  "                                         uint32_t first, uint32_t offset, uint32_t size)\n{\n"
                  "    const uint32_t width = cols->sizes[first];\n"
                  "    while (size) {\n"
                  "        const uint32_t lane = first + offset / width, start = offset % width;\n"
                  "        const uint32_t n = size < width - start ? size : width - start;\n"
                  "        if (memcmp((const uint8_t *)purr_table_get(table, cols, row, lane) + start, &(uint32_t){0}, n))\n"
                  "            memset((uint8_t *)purr_table_cell(table, cols, row, lane) + start, 0, n);\n"
                  "        offset += n;\n        size -= n;\n    }\n}\n\n");
    }
    // ...and its world, a copy of the one it confirmed, becoming the world the server says it has now. Not `whole`: its
    // own run of the ticks, a part of it put back (client_changes_back), which a plan of the server's is then taken over
    sb_put(o, "static bool purr_client_take_changes(purr_world *next, const uint8_t *plan, const uint32_t plan_size, const uint8_t *now,\n"
              "                                     const uint32_t now_size, const uint8_t *was, const uint32_t was_size, const bool whole)\n{\n"
              "    if (!next->purr_visibility_state.client) return false;\n");
    // Rows taken in and dropped: its handles' collector goes through them at its next tick (task_trace_codegen.inc)
    if (prog->task_slots[0]) sb_put(o, "    next->purr_task_seen = 0;\n");
    sb_put(o, "    purr_text_use(&next->heap, NULL);\n    uint64_t budget = SIZE_MAX;\n"
              "    uint32_t records = 0, gone = 0;\n"
              "    purr_client_planned *planned = purr_client_read_plan(next, plan, plan_size, &records, &gone);\n    if (!planned) return false;\n");
    gen_client_values_by(g, o, "next", "PURR_VALUE_KEYS", "    ");
    if (keyed) sb_put(o, "    purr_object_keys keys = {0};\n    purr_value_keys = &keys;\n    purr_object_keys_of(&keys, next->purr_stores, purr_objects_descs, PURR_CLIENT_OBJECT_TYPES);\n");
    sb_put(o, "    purr_reader in = {now, now_size, 0, false}, old = {was, was_size, 0, false};\n"
              "    if (purr_read_u32(&in) != (uint32_t)next->purr_visibility_state.client || purr_read_u32(&old) != (uint32_t)next->purr_visibility_state.client) goto invalid;\n"
              "    const uint64_t clock = purr_read_u64(&in);\n    if (!clock || purr_read_u64(&old) != next->purr_identity_clock) goto invalid;\n"
              "    next->purr_identity_clock = clock;\n");
    if (keyed) gen_store_clock(g, o, "    ", "next");
    sb_put(o, ""
              "    for (uint32_t i = 0; i < PURR_GAME_PLAYERS; i++) {\n        next->purr_lifecycle_occurrences[i] = purr_read_u64(&in);\n        (void)purr_read_u64(&old);\n    }\n"
              "    next->purr_main_occurrence = purr_read_u64(&in);\n    (void)purr_read_u64(&old);\n"
              "    if (in.failed || old.failed) goto invalid;\n");
    if (keyed) sb_put(o, "    // The objects that came into its sight, with nothing in them yet, so whatever has one finds it. (Its own ticks can\n"
                         "    // have made one the server's did too)\n"
                         "    for (uint32_t i = 0; i < records; i++) {\n        if (planned[i].had || planned[i].archetype < PURR_CLIENT_ARCHETYPES) continue;\n"
                         "        const uint32_t s = planned[i].archetype - PURR_CLIENT_ARCHETYPES;\n"
                         "        if (s >= PURR_CLIENT_OBJECT_TYPES || planned[i].e.birth || !purr_client_budget(&budget, 64u)) goto invalid;\n"
                         "        uint32_t id = purr_object_keys_find(&keys, planned[i].e.lineage, s);\n"
                         "        if (!id) purr_object_keys_add(&keys, planned[i].e.lineage, s, id = purr_client_new_object(next, s, planned[i].e.lineage));\n"
                         "        planned[i].row = id - 1u;\n    }\n");
    if (box3d) sb_put(o, "    const bool reset_box3d = next->Box3D_Physics.stamp != 0;\n");
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (!client_singleton(prog, d)) continue;
        const int id = client_codec_id(&codec, (type){TY_SINGLETON, (decl *)d});
        const char *name = type_cname(d);
        sb_printf(o, "    {\n        const uint32_t from = in.at, had_from = old.at;\n"
                     "        if (!purr_client_skip%d(&in, 0) || !purr_client_skip%d(&old, 0)) goto invalid;\n"
                     "        if (%sin.at - from != old.at - had_from || memcmp(now + from, was + had_from, in.at - from) != 0) {\n",
                  id, id, box3d && !strcmp(name, "Box3D_Physics") ? "reset_box3d || " : "");
        char place[256];
        snprintf(place, sizeof place, "next->%s", name);
        if (box3d && !strcmp(name, "Box3D_Physics")) sb_put(o, "            purr_resident_free(&next->Box3D_Physics.state);\n");
        if (decl_needs_own(d)) gen_client_release(g, d, place, "            ");
        sb_printf(o, "            memset(&next->%s, 0, sizeof next->%s);\n"
                     "            purr_reader one = {now, in.at, from, false};\n"
                     "            if (!purr_client_get%d(&one, &next->%s, %s, 0, &budget) || one.at != in.at) goto invalid;\n"
                     "        }\n    }\n", name, name, id, name, decl_where(d));
    }
    if (prog->input) {
        const int input = client_codec_id(&codec, (type){TY_INPUT, prog->input});
        sb_printf(o, "    for (uint32_t slot = 0; slot <= PURR_GAME_PLAYERS; slot++) {\n"
                     "        if (!purr_client_get%d(&in, &next->inputs[slot], PURR_IN_MATCH, 0, &budget)\n"
                     "            || !purr_client_get%d(&in, &next->previous_inputs[slot], PURR_IN_MATCH, 0, &budget)) goto invalid;\n    }\n",
                  input, input);
    }
    sb_put(o, "    for (uint32_t i = 0; i < records; i++) {\n        const purr_entity e = planned[i].e;\n");
    if (keyed) sb_put(o, "        if (planned[i].archetype >= PURR_CLIENT_ARCHETYPES) {\n"
                         "            if (!purr_client_take_object(next, planned[i].archetype - PURR_CLIENT_ARCHETYPES, planned[i].row + 1u, &in, &budget)) goto invalid;\n"
                         "            continue;\n        }\n");
    sb_put(o, "        // Its old row goes: the one it had, or one this machine's own ticks made that the server hid from it; and\n"
              "        // where those destroyed it, what says so\n"
              "        if (purr_entity_alive(&next->entities, e)) purr_client_drop(next, e);\n"
              "        else if (planned[i].had) goto invalid;\n"
              "        else (void)purr_entity_erase(&next->entities, e);\n"
              "        switch (planned[i].archetype) {\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "        case %d: {\n", a);
        gen_client_take_row(g, &codec, a);
        sb_put(o, "            break;\n        }\n");
    }
    sb_printf(o, "        default: goto invalid;\n        }\n    }\n"
                 "    if (in.failed%s) goto invalid;\n", prog->hierarchy[0] || waits ? "" : " || in.at != in.size");
    sb_put(o, ""
              "    for (uint32_t i = 0; i < gone; i++) {\n"
              "        if (!purr_entity_alive(&next->entities, planned[records + i].e)) goto invalid;\n"
              "        purr_client_drop(next, planned[records + i].e);\n    }\n"
              "    free(planned);\n    planned = NULL;\n"
              "    if (!whole) {\n");
    // The server's plan comes over this one with no Box3D world left to say that there are handles to one
    for (int a = 0; box3d && a < prog->archetypes.count; a++) {
        bool holds = false;
        for (int c = 0; c < prog->components.count; c++) {
            const decl *d = prog->components.items[c];
            holds |= !arch_local(g, a) && arch_stores(g, a, c) && !strncmp(type_cname(d), "Box3D_", 6) && client_natives(d);
        }
        if (!holds) continue;
        sb_printf(o, "    for (uint32_t row = 0; reset_box3d && row < next->%s.count; row++) {\n"
                     "        if (purr_row_gone(%s)) continue;\n", arch_name(g, a), arch_cell(g, "next", a, 0, "purr_entity", "row", false));
        gen_client_let_handles_go(g, a);
        sb_put(o, "    }\n");
    }
    if (waits) sb_put(o, "        if (!purr_client_take_waits(next, &in, false) || in.at != in.size) goto invalid;\n");
    // (What nothing has any more stays for the server's plan, which says nothing of one that's the same on both machines)
    const char *taken = keyed ? "    purr_object_keys_free(&keys);\n    purr_value_keys = NULL;\n    purr_value_by = values_by;\n" : "";
    if (keyed) sb_put(o, taken);
    sb_put(o, "        purr_heaps_flush(&next->heap);\n        purr_text_use(&next->heap, NULL);\n        return true;\n    }\n"
              "    // What this machine's own ticks made that the server hides from it goes, as it does when a whole\n"
              "    // projection loads: the world is what the server says it has, and nothing else. A scene's members first, while\n"
              "    // their scene's own entity still says whether they're hidden; scenes' own entities after, as a scene unloads\n");
    for (int pass = 0; pass < 2; pass++) {
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (arch_local(g, a) || arch_scene_root(g, a) != (pass == 1)) continue;
            sb_printf(o, "    for (uint32_t row = next->%s.count; row-- > 0;) {\n        if (row >= next->%s.count) continue;\n",
                      arch_name(g, a), arch_name(g, a));
            sb_printf(o, "        const purr_entity e = *%s;\n", arch_cell(g, "next", a, 0, "purr_entity", "row", false));
            sb_put(o, "        if (purr_row_gone(&e)) continue;\n"
                      "        if (purr_visibility_client_hidden(next, e)) { purr_client_drop(next, e); continue; }\n");
            if (box3d) gen_client_let_handles_go(g, a);
            sb_put(o, "    }\n");
        }
    }
    if (prog->hierarchy[0]) {
        sb_printf(o, "    // Its links and anchors, once the entities are all there\n"
                     "    if (!purr_client_take_hierarchy(next, &in)%s || !purr_client_hierarchy_valid(next)) goto invalid;\n",
                  waits ? "" : " || in.at != in.size");
    }
    if (waits) sb_put(o, "    if (!purr_client_take_waits(next, &in, false) || in.at != in.size) goto invalid;\n");
    if (match_waits(g)) sb_put(o, "    purr_client_end_passed(next);\n");
    if (keyed) sb_put(o, "    purr_reclaim_all_stores(next);\n");
    sb_put(o, "    purr_heaps_flush(&next->heap);\n");
    if (sharded(g)) sb_put(o, "    if (!purr_shard_words_valid(next)) goto invalid;\n");
    sb_printf(o, "%s    purr_text_use(&next->heap, NULL);\n    return true;\n"
                 "invalid:\n%s    free(planned);\n    purr_text_use(&next->heap, NULL);\n    return false;\n}\n\n", taken, taken);
    sb_put(o, ""
              "static bool purr_game_apply_client_changes(void *world, const uint8_t *plan, const uint32_t plan_size, const uint8_t *now,\n"
              "                                           const uint32_t now_size, const uint8_t *was, const uint32_t was_size)\n{\n"
              "    return purr_client_take_changes(world, plan, plan_size, now, now_size, was, was_size, true);\n}\n\n");
    // Its own run's waits: some can be of what didn't happen (an event a tick sent that came out otherwise)
    if (match_waits(g)) {
        const bool own_only = match_waits_own_only(g);
        if (own_only) sb_put(o, "// Whether an entity came out of this machine's own run of the ticks as the server has it\n"
                  "PURR_HELPER bool purr_client_ran_right(const purr_world *w, const purr_world *own, const purr_entity e, const purr_player_id recipient)\n{\n"
                  "    if (!purr_entity_alive(&w->entities, e) || !purr_entity_alive(&own->entities, e)) return false;\n"
                  "    const purr_location is = purr_entity_location(&w->entities, e), was = purr_entity_location(&own->entities, e);\n"
                  "    if (is.archetype != was.archetype) return false;\n"
                  "    purr_writer now = {.grows = true}, ran = {.grows = true};\n"
                  "    purr_text_use((purr_heaps *)&own->heap, NULL);\n"
                  "    purr_client_put_record(&ran, own, e, was.archetype, was.row, recipient);\n"
                  "    purr_text_use((purr_heaps *)&w->heap, NULL);\n"
                  "    purr_client_put_record(&now, w, e, is.archetype, is.row, recipient);\n"
                  "    if (now.overflow || ran.overflow) purr_out_of_memory();\n"
                  "    const bool same = now.size == ran.size && (!now.size || memcmp(now.data, ran.data, now.size) == 0);\n"
                  "    free(now.data);\n    free(ran.data);\n    return same;\n}\n\n");
        sb_put(o, "// A wait, by where it started, and how many of its goes came out otherwise\n"
                  "typedef struct purr_client_doubt {\n    int64_t born, path;\n    uint32_t times;\n} purr_client_doubt;\n\n"
                  "PURR_HELPER int purr_client_doubt_order(const void *a, const void *b)\n{\n"
                  "    const purr_client_doubt *x = a, *y = b;\n"
                  "    if (x->born != y->born) return x->born < y->born ? -1 : 1;\n    return x->path < y->path ? -1 : x->path > y->path;\n}\n\n"
                  "// `w` is this machine's own run of the ticks after `b`, the first of which came out otherwise than the server's.\n"
                  "// A wait that went on since, or started, may be one the server doesn't have. One that did in three such ticks,\n"
                  "// and in none that came out the same between them, ends here: a wait of nothing that goes on and on would have\n"
                  "// every tick it does put right again. (One the server does have is made good by a repair where it goes on, and\n"
                  "// one in a part of the world that came out the same is no doubt: what was repaired was something else)\n"
                  "// No sum has a wait the player isn't told of. One of those that changes nothing but its own entity is asked of\n"
                  "// once `w` is put right: it's no doubt where that entity came out of `ran`, the run as it was, as it is there\n"
                  "static void purr_client_doubt_waits(purr_world *w, const purr_world *b, const purr_player_id recipient, const uint8_t *apart,\n"
                  "                                    const uint32_t groups, const purr_world *ran)\n{\n"
                  "    (void)recipient; (void)apart; (void)groups; (void)ran;\n"
                  "    purr_text_use(&w->heap, NULL);\n");
        gen_client_stores(g, o, "w", "    "); // (What one that ends had goes from there)
        sb_put(o, "    uint32_t count = 0, room = 0;\n    purr_client_doubt *had = NULL;\n");
        for (int i = 0; i < g->tasks.count; i++) {
            if (!task_waits(g->tasks.items[i].fn)) continue;
            const char *id = task_id(g->tasks.items[i].fn);
            sb_printf(o, "    for (uint32_t row = 0; row < b->purr_tasks_%s.count; row++) {\n"
                         "        const purr_task_%s *at = purr_table_get(&b->purr_tasks_%s, &purr_columns_tasks_%s, row, 0);\n"
                         "        const purr_task *t = &at->task;\n"
                         "        if (t->wake < 0 || t->went %% PURR_TASK_DOUBTS == 0u) continue;\n"
                         "        if (count == room) {\n            room = room ? room * 2u : 16u;\n"
                         "            had = realloc(had, (size_t)room * sizeof *had);\n            if (!had) purr_out_of_memory();\n        }\n"
                         "        had[count++] = (purr_client_doubt){at->frame.purr_born, at->frame.purr_cause_path, t->went %% PURR_TASK_DOUBTS};\n    }\n",
                      id, id, id, id);
        }
        sb_put(o, "    if (count > 1u) qsort(had, count, sizeof *had, purr_client_doubt_order);\n"
                  "    const uint32_t ticks = (uint32_t)w->Time.tick - (uint32_t)b->Time.tick;\n");
        for (int i = 0; i < g->tasks.count; i++) {
            if (!task_waits(g->tasks.items[i].fn)) continue;
            const char *id = task_id(g->tasks.items[i].fn);
            sb looks = {0};
            if (prog->task_slots[0]) // One that waits for another task looks at every tick, and hasn't gone on
                sb_printf(&looks, "        int64_t other;\n        int32_t slot;\n        if (purr_task_waiting_%s(&at->frame, &other, &slot)) continue;\n",
                          type_cname(g->tasks.items[i].frame));
            if (g->tasks.items[i].fn->changes_own_only) {
                if (wait_kind_told(g, &g->tasks.items[i])) sb_printf(&looks, "        if (purr_client_wait_told(w, %du, row, recipient) == (ran != NULL)) continue;\n", i);
                else sb_put(&looks, "        if (!ran) continue;\n");
                sb_put(&looks, "        if (ran && purr_client_ran_right(w, ran, t->owner, recipient)) continue;\n");
            } else if (own_only) sb_put(&looks, "        if (ran) continue;\n");
            if (waits) sb_printf(&looks, "        if (!ran && purr_client_waits_agreed(&purr_client_wait_game_of, w, %du, row, recipient, apart, groups)) continue;\n", i);
            sb_printf(o, "    for (uint32_t row = 0; row < w->purr_tasks_%s.count; row++) {\n"
                         "        const purr_task_%s *at = purr_table_get(&w->purr_tasks_%s, &purr_columns_tasks_%s, row, 0);\n"
                         "        const purr_task *t = &at->task;\n"
                         "        const uint32_t ago = ((uint32_t)w->Time.tick - t->went / PURR_TASK_DOUBTS) %% (UINT32_MAX / PURR_TASK_DOUBTS + 1u);\n"
                         "        if (t->wake < 0 || !ago || ago > ticks) continue;\n%s"
                         "        const purr_client_doubt key = {at->frame.purr_born, at->frame.purr_cause_path, 0};\n"
                         "        const purr_client_doubt *before = count ? bsearch(&key, had, count, sizeof *had, purr_client_doubt_order) : NULL;\n"
                         "        const uint32_t times = before ? before->times + 1u : 1u;\n"
                         "        if (times == PURR_TASK_DOUBTS - 1u) { purr_task_end(w, %du, row); continue; }\n"
                         "        purr_task *const mine = purr_table_cell(&w->purr_tasks_%s, &purr_columns_tasks_%s, row, 0);\n"
                         "        mine->went = mine->went / PURR_TASK_DOUBTS * PURR_TASK_DOUBTS + times;\n    }\n", id, id, id, id, looks.data ? looks.data : "", i, id, id);
        }
        sb_put(o, "    free(had);\n}\n\n");
        if (own_only) sb_printf(o, "static void purr_game_client_doubt_waits(void *world, const void *own, const void *before, const purr_player_id recipient)\n{\n"
                                   "    purr_client_doubt_waits(world, before, recipient, NULL, 0, own);\n%s}\n\n", had_end);
    }
    // A player's machine saying what its own run of the ticks after the world it confirmed came to, and putting back the
    // parts of it that came out otherwise. A player's worlds share one memo of what's hashed (its key: gen_client_hashes)
    sb_put(o, "static bool purr_game_client_changes_sums(const void *world, const void *before, const purr_player_id recipient, purr_client_sums *sums)\n{\n"
              "    const purr_world *w = world, *b = before;\n    purr_client_compared c;\n    bool found = false;\n"
              "    const uint32_t most = sums->count < PURR_CLIENT_GROUPS_MOST ? sums->count : PURR_CLIENT_GROUPS_MOST;\n"
              "    memset(sums, 0, sizeof *sums);\n"
              "    if (!w->purr_visibility_state.client || !most) return false;\n"
              "    const void *memo_of = (const void *)(uintptr_t)(uint32_t)w->purr_visibility_state.client;\n"
              "    if (!purr_client_compare(w, b, memo_of, recipient, false, &found, &c)) return false;\n"
              "    // A group for every four that changed: one that came out otherwise then has a few sent that didn't, and the\n"
              "    // sums are half a byte an entity\n"
              "    sums->count = 1u;\n"
              "    while (sums->count * 2u <= most && (sums->count < 8u || (uint64_t)sums->count * 4u < (uint64_t)c.records + c.gone)) sums->count *= 2u;\n"
              "    purr_client_sum_up(&c, sums);\n    purr_client_compared_free(&c);\n");
    sb_put(o, had_end);
    sb_put(o, ""
              "    purr_text_use((purr_heaps *)&w->heap, NULL);\n    return true;\n}\n\n"
              "static bool purr_game_client_changes_back(void *world, const void *before, const purr_player_id recipient, const uint8_t *apart,\n"
              "                                          const uint32_t groups)\n{\n"
              "    purr_world *w = world;\n    const purr_world *b = before;\n    purr_client_compared c;\n    bool found = false;\n"
              "    if (!w->purr_visibility_state.client || !groups || groups > PURR_CLIENT_GROUPS_MOST || (groups & (groups - 1u))) return false;\n"
              "    const void *memo_of = (const void *)(uintptr_t)(uint32_t)w->purr_visibility_state.client;\n"
              "    if (!purr_client_compare(b, w, memo_of, recipient, false, &found, &c)) return false;\n"
              "    purr_client_compared_keep(&c, apart, groups");
    sb_put(o, keyed ? ", true);\n" : ");\n");
    if (keyed) sb_put(o, "    purr_client_compared_objects(&c);\n");
    if (waits) sb_put(o, "    purr_client_waits_keep_told(&c.waits);\n");
    if (match_waits(g)) sb_put(o, "    purr_client_doubt_waits(w, b, recipient, apart, groups, NULL);\n");
    if (handles) sb_put(o, "    purr_client_handles noted = {0};\n    purr_client_noting = &noted;\n");
    sb_put(o, "    purr_writer plan = {.grows = true}, now = {.grows = true}, was = {.grows = true};\n"
              "    purr_client_put_plan(&plan, &c, UINT32_MAX); // (Read here, so its names can be long)\n"
              "    purr_text_use((purr_heaps *)&b->heap, NULL);\n    purr_client_put_shared(&now, b, recipient);\n"
              "    for (uint8_t want = 1u; want <= 2u; want++) {\n"
              "        for (uint32_t i = 0; i < c.now.count; i++) {\n"
              "            if (c.kind[i] == want) purr_client_put_record(&now, b, c.now.items[i].e, c.now.items[i].archetype, c.now.items[i].row, recipient);\n"
              "        }\n    }\n");
    if (waits) sb_put(o, "    purr_client_waits_put(&purr_client_wait_game_of, b, &c.waits, recipient, &now, b->Time.tick, false);\n");
    if (handles) sb_put(o, "    purr_client_noting = NULL;\n    purr_client_waits_note_over(&purr_client_wait_game_of, &c.waits, &noted);\n"
                           "    purr_client_put_ended(&now, b, recipient, &noted, NULL);\n    purr_client_handles_free(&noted);\n");
    sb_put(o, had_end);
    sb_put(o, ""
              "    purr_text_use(&w->heap, NULL);\n    purr_client_put_shared(&was, w, recipient);\n"
              "    if (plan.overflow || now.overflow || was.overflow) purr_out_of_memory();\n"
              "    purr_client_compared_free(&c);\n"
              "    const bool ok = purr_client_take_changes(w, plan.data, plan.size, now.data, now.size, was.data, was.size, false);\n"
              "    free(plan.data);\n    free(now.data);\n    free(was.data);\n    return ok;\n}\n\n");
    free(deniable);
}
