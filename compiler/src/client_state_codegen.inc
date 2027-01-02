// Per-recipient state uses values rather than storage offsets. In particular,
// an otherwise identical client's heap can have a different allocation history.
// This file is included by codegen.c after the ordinary storage helpers.

static bool client_singleton(const program *prog, const decl *d)
{
    return !d->is_local && d != prog->visibility_state && d != prog->hierarchy[0] && d != prog->task_slots[0]
        && d != prog->preparation_order;
}

// A C library's own fields ([Native]: its handles, and its bookkeeping of
// them) go with its Resident, which a projection hasn't: so they're 0 in one,
// as wherever an entity arrives (a shard zeroes them too), and the library
// makes its state again from the rest on the client. Their values, which may
// say what's hidden (a physics world's bodies), stay on the server. The
// value codecs keep them: local handlers' records and shards use those too.
static bool client_natives(const decl *d)
{
    for (int k = 0; k < d->fields.count; k++) if (d->fields.items[k].native) return true;
    return false;
}

// A copy of `from` named `name` with its [Native] fields 0, for a projection
static void gen_client_bare(gen *g, const decl *d, const char *name, const char *from, const char *indent)
{
    sb *o = &g->c;
    sb_printf(o, "%s%s %s = %s;\n", indent, type_cname(d), name, from);
    for (int k = 0; k < d->fields.count; k++) {
        const field *f = &d->fields.items[k];
        if (f->native) sb_printf(o, "%smemset(&%s.%s, 0, sizeof %s.%s);\n", indent, name, field_cname(f), name, field_cname(f));
    }
}

// A singleton `w->d` put by `writer` with its [Native] fields 0: copied to the
// heap, as a singleton can be bigger than a stack has room for
static void gen_client_put_singleton(gen *g, const client_codec *codec, const decl *d, const char *writer)
{
    sb *o = &g->c;
    const char *name = type_cname(d);
    if (!client_natives(d)) {
        sb_printf(o, "    purr_client_put%d(%s, &w->%s, 0);\n", client_codec_id(codec, (type){TY_SINGLETON, (decl *)d}), writer, name);
        return;
    }
    sb_printf(o, "    {\n        %s *bare = malloc(sizeof *bare);\n        if (!bare) purr_out_of_memory();\n"
                 "        *bare = w->%s;\n", name, name);
    for (int k = 0; k < d->fields.count; k++) {
        const field *f = &d->fields.items[k];
        if (f->native) sb_printf(o, "        memset(&bare->%s, 0, sizeof bare->%s);\n", field_cname(f), field_cname(f));
    }
    sb_printf(o, "        purr_client_put%d(%s, bare, 0);\n        free(bare);\n    }\n",
              client_codec_id(codec, (type){TY_SINGLETON, (decl *)d}), writer);
}

static void gen_client_hierarchy_codec(gen *g)
{
    const program *prog = g->prog;
    if (!prog->hierarchy[0]) return;
    sb *o = &g->c;
    sb_printf(o, "PURR_HELPER bool purr_client_hierarchy_cut(const purr_world *w, purr_entity e, purr_player_id recipient)\n{\n"
                 "    const purr_entity parent = purr_hierarchy_get(w, e).parent;\n"
                 "    return !purr_entity_is_null(parent) && (!purr_visibility_entity(w, parent, recipient)\n"
                 "        || (purr_has_Transform(w, parent) && !purr_visibility_component(w, parent, %du, recipient)));\n}\n\n",
              prog->transform->index);
    sb_put(o, "PURR_HELPER purr_entity purr_client_visible_sibling(const purr_world *w, purr_entity e, purr_player_id recipient, bool next)\n{\n"
              "    for (uint32_t left = purr_entity_slots_used(&w->entities); !purr_entity_is_null(e) && left; left--) {\n"
              "        if (purr_visibility_entity(w, e, recipient) && !purr_client_hierarchy_cut(w, e, recipient)) return e;\n"
              "        const purr_hierarchy_node node = purr_hierarchy_get(w, e);\n"
              "        e = next ? node.next : node.previous;\n    }\n    return (purr_entity){0};\n}\n\n"
              "PURR_HELPER purr_hierarchy_node purr_client_hierarchy_node(const purr_world *w, purr_entity e, purr_player_id recipient)\n{\n"
              "    purr_hierarchy_node node = purr_hierarchy_get(w, e);\n"
              "    node.first = purr_client_visible_sibling(w, node.first, recipient, true);\n"
              "    if (purr_entity_is_null(node.parent) || purr_client_hierarchy_cut(w, e, recipient)) {\n"
              "        node.parent = node.next = node.previous = (purr_entity){0};\n"
              "    } else {\n"
              "        node.next = purr_client_visible_sibling(w, node.next, recipient, true);\n"
              "        node.previous = purr_client_visible_sibling(w, node.previous, recipient, false);\n    }\n    return node;\n}\n\n");
    sb_printf(o, "PURR_HELPER bool purr_client_hierarchy_needs_anchor(const purr_world *w, purr_entity root, purr_player_id recipient)\n{\n"
                 "    purr_entity at = root;\n    uint64_t left = (uint64_t)purr_entity_slots_used(&w->entities) * 2u + 1u;\n"
                 "    while (left--) {\n"
                 "        if (purr_visibility_component(w, at, %du, recipient)) return true;\n"
                 "        purr_hierarchy_node node = purr_client_hierarchy_node(w, at, recipient);\n"
                 "        if (!purr_entity_is_null(node.first)) { at = node.first; continue; }\n"
                 "        while (!purr_entity_equal(at, root) && purr_entity_is_null(node.next)) {\n"
                 "            if (!left || purr_entity_is_null(node.parent)) return false;\n"
                 "            left--;\n            at = node.parent;\n            node = purr_client_hierarchy_node(w, at, recipient);\n        }\n"
                 "        if (purr_entity_equal(at, root)) return false;\n        at = node.next;\n    }\n    return false;\n}\n\n",
              prog->transform->index);
    const int anchors = prog->visibility_state->fields.items[3].type.decl->index;
    // What a recipient is given in place of the hidden entities above one: their chain's product, as the server's
    // own reads work it out (purr_transform_chain). False where nothing in it holds a Transform: there is nothing
    // to stand in for then, and the entity is a root to the recipient, as it is in effect to the server
    sb_put(o, "PURR_HELPER bool purr_client_parent_transform(const purr_world *w, purr_entity e, purr_visibility_anchor *anchor)\n{\n"
              "    purr_float4x4 result = purr_identity_f4x4();\n"
              "    purr_turn turn = purr_turn_none();\n"
              "    bool any = false;\n"
              "    anchor->matrix = result;\n    anchor->rotation = turn.rotation;\n    anchor->flips = (purr_float4){1, 1, 1, 0};\n"
              "    uint32_t count = 0;\n"
              "    const uint32_t slots = purr_entity_slots_used(&w->entities);\n"
              "    for (purr_entity at = e; !purr_entity_is_null(at); at = purr_parent_of(w, at)) {\n"
              "        if (!purr_entity_alive(&w->entities, at) || count >= slots) return false;\n"
              "        count++;\n    }\n"
              "    if ((uint64_t)count * sizeof(purr_entity) > SIZE_MAX) return false;\n"
              "    const uint64_t mark = purr_scratch_mark();\n"
              "    purr_entity *chain = purr_scratch_memory((size_t)count * sizeof *chain);\n"
              "    purr_entity at = e;\n"
              "    for (uint32_t i = 0; i < count; i++) { chain[i] = at; at = purr_parent_of(w, at); }\n"
              "    if (count) any = purr_hierarchy_anchor(w, chain[count - 1u], &result, &turn);\n"
              "    for (uint32_t i = count; i-- > 0;) {\n"
              "        Transform t;\n        if (!purr_load_Transform(w, chain[i], &t)) continue;\n"
              "        const purr_quaternion local = purr_normalize_q(t.localRotation);\n"
              "        const purr_float4x4 localMatrix = purr_trs_f4x4(t.localPosition, local, t.localScale);\n"
              "        result = any ? purr_mul_f4x4(result, localMatrix) : localMatrix;\n"
              "        turn = any ? purr_turn_under(turn, purr_turn_of(local, t.localScale)) : purr_turn_of(local, t.localScale);\n"
              "        any = true;\n    }\n"
              "    purr_scratch_reset(mark);\n    anchor->matrix = result;\n    anchor->rotation = turn.rotation;\n    anchor->flips = (purr_float4){turn.flips.x, turn.flips.y, turn.flips.z, 0};\n    return any;\n}\n\n");
    sb_printf(o, "PURR_HELPER bool purr_client_hierarchy_anchor(const purr_world *w, purr_entity e, purr_player_id recipient, purr_visibility_anchor *anchor)\n{\n"
                 "    if (purr_client_hierarchy_cut(w, e, recipient)) {\n"
                 "        if (!purr_client_hierarchy_needs_anchor(w, e, recipient)) return false;\n"
                 "        return purr_client_parent_transform(w, purr_hierarchy_get(w, e).parent, anchor);\n"
                 "    }\n"
                 "    if (!purr_map%d_has(w->purr_visibility_state.anchors, e)) return false;\n"
                 "    *anchor = purr_map%d_get(w->purr_visibility_state.anchors, e);\n    return true;\n}\n\n", anchors, anchors);
    // The recipient's hierarchy, apart from its entities' records, so that a record, a row's hash and a repair of
    // one entity are its own alone: what a recipient may know of the links (a parent it may see, siblings it may see)
    // and an anchor where its parent is hidden depend on other entities. The entities that have links or an anchor
    // are those in the two maps, few in a world of chunks; the section lists the visible ones whose links or anchor
    // say anything, by their identities, so a server's and a recipient's are alike byte for byte.
    const int nodes = prog->hierarchy[0]->fields.items[0].type.decl->index;
    sb_put(o, "PURR_HELPER int purr_client_entity_order(const void *a_, const void *b_)\n{\n"
              "    const purr_entity *a = a_, *b = b_;\n"
              "    if (a->birth != b->birth) return a->birth < b->birth ? -1 : 1;\n"
              "    return a->lineage < b->lineage ? -1 : a->lineage > b->lineage ? 1 : 0;\n}\n\n");
    sb_printf(o, "// The entities that have links or an anchor, in the order of their identities, each once: to free()\n"
                 "PURR_HELPER purr_entity *purr_client_hierarchy_keys(const purr_world *w, uint32_t *count)\n{\n"
                 "    const purr_map nodes = w->purr_hierarchy.nodes, anchors = w->purr_visibility_state.anchors;\n"
                 "    const uint64_t most = (uint64_t)purr_map_entries(nodes) + (uint64_t)purr_map_entries(anchors);\n"
                 "    if (most > SIZE_MAX / sizeof(purr_entity) - 1u) purr_out_of_memory();\n"
                 "    purr_entity *keys = malloc(((size_t)most + 1u) * sizeof *keys);\n    if (!keys) purr_out_of_memory();\n"
                 "    uint32_t n = 0;\n"
                 "    for (int32_t i = 0; i < purr_map_entries(nodes); i++) {\n"
                 "        const purr_map%d_entry *entry = purr_map_entry(nodes, i, &purr_map%d_kind);\n"
                 "        if (purr_map_live(entry)) keys[n++] = entry->key;\n    }\n"
                 "    for (int32_t i = 0; i < purr_map_entries(anchors); i++) {\n"
                 "        const purr_map%d_entry *entry = purr_map_entry(anchors, i, &purr_map%d_kind);\n"
                 "        if (purr_map_live(entry)) keys[n++] = entry->key;\n    }\n"
                 "    qsort(keys, n, sizeof *keys, purr_client_entity_order);\n"
                 "    uint32_t kept = 0;\n"
                 "    for (uint32_t i = 0; i < n; i++) {\n"
                 "        if (kept && purr_entity_equal(keys[kept - 1u], keys[i])) continue;\n        keys[kept++] = keys[i];\n    }\n"
                 "    *count = kept;\n    return keys;\n}\n\n", nodes, nodes, anchors, anchors);
    sb_put(o, "PURR_HELPER void purr_client_put_hierarchy_of(purr_writer *out, const purr_world *w, const purr_player_id recipient,\n"
              "                                             const purr_entity *keys, const uint32_t count)\n{\n"
              "    purr_writer items = {.grows = true};\n    uint32_t written = 0;\n"
              "    for (uint32_t i = 0; i < count; i++) {\n"
              "        const purr_entity e = keys[i];\n"
              "        if (!purr_entity_alive(&w->entities, e) || !purr_visibility_entity(w, e, recipient)) continue;\n"
              "        const purr_hierarchy_node node = purr_client_hierarchy_node(w, e, recipient);\n"
              "        purr_visibility_anchor anchor = {0};\n"
              "        const bool anchored = purr_client_hierarchy_anchor(w, e, recipient, &anchor);\n"
              "        if (!anchored && purr_entity_is_null(node.parent) && purr_entity_is_null(node.first)\n"
              "            && purr_entity_is_null(node.next) && purr_entity_is_null(node.previous)) continue;\n"
              "        purr_write_u64(&items, e.birth);\n        purr_write_u64(&items, e.lineage);\n"
              "        purr_write_bytes(&items, &node, sizeof node);\n"
              "        purr_write_u8(&items, anchored ? 1u : 0u);\n"
              "        if (anchored) purr_write_bytes(&items, &anchor, sizeof anchor);\n"
              "        written++;\n    }\n"
              "    if (items.overflow) purr_out_of_memory();\n"
              "    purr_write_varint(out, written);\n    if (items.size) purr_write_bytes(out, items.data, items.size);\n"
              "    free(items.data);\n}\n\n"
              "PURR_HELPER void purr_client_put_hierarchy(purr_writer *out, const purr_world *w, const purr_player_id recipient)\n{\n"
              "    uint32_t count;\n    purr_entity *keys = purr_client_hierarchy_keys(w, &count);\n"
              "    purr_client_put_hierarchy_of(out, w, recipient, keys, count);\n    free(keys);\n}\n\n");
    // ...and a recipient's world taking it: its links and anchors are the section's and nothing else's
    sb_printf(o, "PURR_HELPER bool purr_client_take_hierarchy(purr_world *next, purr_reader *in)\n{\n"
                 "    purr_map%d_clear(&next->purr_hierarchy.nodes, PURR_IN_MATCH);\n"
                 "    purr_map%d_clear(&next->purr_visibility_state.anchors, PURR_IN_MATCH);\n"
                 "    const uint32_t count = purr_read_varint(in);\n"
                 "    if (in->failed || count > (in->size - in->at) / (16u + sizeof(purr_hierarchy_node) + 1u)) return false;\n"
                 "    purr_entity last = {0};\n"
                 "    for (uint32_t i = 0; i < count; i++) {\n"
                 "        purr_entity e;\n        e.birth = purr_read_u64(in);\n        e.lineage = purr_read_u64(in);\n"
                 "        const uint8_t *bytes = purr_read_bytes(in, sizeof(purr_hierarchy_node));\n"
                 "        if (!bytes) return false;\n"
                 "        purr_hierarchy_node node = {0};\n        memcpy(&node, bytes, sizeof node);\n"
                 "        const uint8_t anchored = purr_read_u8(in);\n"
                 "        // Each once, in their order, of the world's entities; an anchor only for one with no parent\n"
                 "        if (in->failed || anchored > 1u || !purr_entity_alive(&next->entities, e)\n"
                 "            || (i && purr_client_entity_order(&last, &e) >= 0) || (anchored && !purr_entity_is_null(node.parent))) return false;\n"
                 "        last = e;\n"
                 "        purr_hierarchy_put(next, e, node);\n"
                 "        if (!anchored) continue;\n"
                 "        const uint8_t *value = purr_read_bytes(in, sizeof(purr_visibility_anchor));\n"
                 "        if (!value) return false;\n"
                 "        purr_visibility_anchor anchor = {0};\n        memcpy(&anchor, value, sizeof anchor);\n"
                 "        if (!purr_matrix_finite(anchor.matrix) || !purr_is_finite_f(anchor.rotation.value.x)\n"
                 "            || !purr_is_finite_f(anchor.rotation.value.y) || !purr_is_finite_f(anchor.rotation.value.z)\n"
                 "            || !purr_is_finite_f(anchor.rotation.value.w) || (anchor.flips.x != 1.0f && anchor.flips.x != -1.0f)\n"
                 "            || (anchor.flips.y != 1.0f && anchor.flips.y != -1.0f) || (anchor.flips.z != 1.0f && anchor.flips.z != -1.0f)) return false;\n"
                 "        purr_map%d_set(&next->purr_visibility_state.anchors, e, anchor, PURR_IN_MATCH);\n    }\n"
                 "    return !in->failed;\n}\n\n", nodes, anchors, anchors);
    sb_put(o,
              "PURR_HELPER size_t purr_client_entity_number(const purr_world *w, purr_entity e, const size_t *offsets)\n{\n"
              "    const purr_location loc = purr_entity_location(&w->entities, e);\n"
              "    if (loc.archetype == PURR_ARCHETYPE_NONE) return SIZE_MAX;\n"
              "    return offsets[loc.archetype] + loc.row;\n}\n\n"
              "PURR_HELPER bool purr_client_hierarchy_valid(const purr_world *w)\n{\n");
    sb_printf(o, "    size_t offsets[%d] = {0};\n    size_t total = 0;\n", prog->archetypes.count ? prog->archetypes.count : 1);
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    offsets[%d] = total;\n    total += w->%s.count;\n", a, arch_name(g, a));
    }
    sb_put(o, "    uint8_t *colors = total ? calloc(total, 1) : NULL;\n"
              "    if (total && !colors) purr_out_of_memory();\n    bool valid = true;\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    for (uint32_t row = 0; valid && row < w->%s.count; row++) {\n", arch_name(g, a));
        sb_printf(o, "        if (purr_row_gone(%s)) continue; // A hole (purr_table_remove)\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        sb_printf(o, "        const purr_entity e = *%s;\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        sb_put(o, "        const purr_hierarchy_node node = purr_hierarchy_get(w, e);\n"
                  "        if (!purr_entity_is_null(node.parent) && !purr_entity_alive(&w->entities, node.parent)) { valid = false; break; }\n"
                  "        if (purr_entity_is_null(node.parent) && (!purr_entity_is_null(node.next) || !purr_entity_is_null(node.previous))) { valid = false; break; }\n"
                  "        if (!purr_entity_is_null(node.first)) {\n"
                  "            const purr_hierarchy_node child = purr_hierarchy_get(w, node.first);\n"
                  "            if (!purr_entity_alive(&w->entities, node.first) || !purr_entity_equal(child.parent, e) || !purr_entity_is_null(child.previous)) { valid = false; break; }\n        }\n"
                  "        if (!purr_entity_is_null(node.previous)) {\n"
                  "            const purr_hierarchy_node before = purr_hierarchy_get(w, node.previous);\n"
                  "            if (!purr_entity_alive(&w->entities, node.previous) || !purr_entity_equal(before.parent, node.parent) || !purr_entity_equal(before.next, e)) { valid = false; break; }\n"
                  "        } else if (!purr_entity_is_null(node.parent) && !purr_entity_equal(purr_hierarchy_get(w, node.parent).first, e)) { valid = false; break; }\n"
                  "        if (!purr_entity_is_null(node.next)) {\n"
                  "            const purr_hierarchy_node after = purr_hierarchy_get(w, node.next);\n"
                  "            if (!purr_entity_alive(&w->entities, node.next) || !purr_entity_equal(after.parent, node.parent) || !purr_entity_equal(after.previous, e)) { valid = false; break; }\n        }\n"
                  "        purr_entity at = e;\n"
                  "        while (!purr_entity_is_null(at)) {\n"
                  "            const size_t n = purr_client_entity_number(w, at, offsets);\n"
                  "            if (n == SIZE_MAX || n >= total || (colors[n] & 3u) == 1u) { valid = false; break; }\n"
                  "            if ((colors[n] & 3u) == 2u) break;\n"
                  "            colors[n] = (uint8_t)((colors[n] & 4u) | 1u);\n"
                  "            at = purr_hierarchy_get(w, at).parent;\n        }\n"
                  "        at = e;\n"
                  "        while (valid && !purr_entity_is_null(at)) {\n"
                  "            const size_t n = purr_client_entity_number(w, at, offsets);\n"
                  "            if ((colors[n] & 3u) != 1u) break;\n"
                  "            colors[n] = (uint8_t)((colors[n] & 4u) | 2u);\n"
                  "            at = purr_hierarchy_get(w, at).parent;\n        }\n"
                  "        at = node.first;\n"
                  "        while (valid && !purr_entity_is_null(at)) {\n"
                  "            const size_t n = purr_client_entity_number(w, at, offsets);\n"
                  "            if (n == SIZE_MAX || n >= total || (colors[n] & 4u)) { valid = false; break; }\n"
                  "            colors[n] |= 4u;\n            at = purr_hierarchy_get(w, at).next;\n        }\n    }\n");
    }
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    for (uint32_t row = 0; valid && row < w->%s.count; row++) {\n", arch_name(g, a));
        sb_printf(o, "        if (purr_row_gone(%s)) continue; // A hole (purr_table_remove)\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        sb_printf(o, "        const purr_entity e = *%s;\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        sb_printf(o, "        if (!purr_entity_is_null(purr_hierarchy_get(w, e).parent) && !(colors[offsets[%d] + row] & 4u)) valid = false;\n    }\n", a);
    }
    sb_put(o, "    free(colors);\n    return valid;\n}\n\n");
}

// The components of archetype `a` a recipient can be denied while it has the
// entity (visibility.Set<T>), in component order: bit k of a mask is the k-th
static int client_deniable(const gen *g, const int a, int *out)
{
    int n = 0;
    for (int c = 0; c < g->prog->components.count; c++) {
        if (arch_stores(g, a, c) && g->prog->components.items[c]->visibility_optional) out[n++] = c;
    }
    return n;
}

// What an entity of archetype `a` has to do with the input of the player who owns it, or with the server's where nobody
// does (program.input_works, settle_inputs in visibility_check.inc)
typedef struct input_rows {
    bool takes;       // Some of its rows are run for with that input...
    const char *took; // ...those this says, or every one (NULL)
    bool whole;       // A player who can't see one isn't told the input...
    const char *held; // ...of those this says, or every one (NULL)
    comp_mask uses;   // ...nor one who lacks one of these that it has
} input_rows;

// Which rows of archetype `a` have the sparse components `code` needs, as C: added to `said`, a test for each code that
// runs for some of them, or true where it runs for them all
static bool input_rows_of(const gen *g, const int a, const decl *code, sb *said)
{
    sb row = {0};
    for (int c = 0; c < g->prog->components.count; c++) {
        if (!mask_has(code->need_mask, c) || !comp_sparse(g, c)) continue;
        sb_printf(&row, "%s%s", row.len ? " && " : "(", presence_cell(g, "w", a, c, "row", false));
    }
    if (!row.len) return true;
    sb_put(&row, ")");
    if (!said->len || !strstr(said->data, row.data)) sb_printf(said, "%s%s", said->len ? " || " : "", row.data);
    return false;
}

static input_rows client_input_rows(const gen *g, const int a)
{
    const program *prog = g->prog;
    input_rows of = {.uses = prog->input_uses};
    bool every_took = false, every_held = false;
    sb took = {0}, held = {0};
    for (int i = 0; i < prog->input_works.count; i++) {
        const input_work *w = &prog->input_works.items[i];
        if (!w->code) {
            // (What was made with one may have had it taken off since)
            const comp_mask with = w->changed ? w->with : mask_andnot(w->with, prog->removed_mask);
            if (mask_subset(with, mask_or(prog->archetypes.items[a], prog->possible.items[a]))) of.whole = every_held = true;
            continue;
        }
        if (!filters_admit(prog, w->code, a)) continue;
        of.whole = true;
        every_held |= input_rows_of(g, a, w->code, &held);
        if (!w->takes) continue;
        of.takes = true;
        every_took |= input_rows_of(g, a, w->code, &took);
        of.uses = mask_or(of.uses, w->own);
    }
    if (prog->input_hides) { // All a player owns counts
        of.takes = of.whole = every_took = every_held = true;
        for (int c = 0; c < prog->components.count; c++) of.uses = mask_or(of.uses, mask_bit(c));
    }
    comp_mask uses = mask_none();
    for (int c = 0; c < prog->components.count; c++) {
        if (mask_has(of.uses, c) && arch_stores(g, a, c) && prog->components.items[c]->visibility_optional) uses = mask_or(uses, mask_bit(c));
    }
    of.uses = uses;
    of.took = every_took || !of.takes ? NULL : took.data;
    of.held = every_held || !of.whole ? NULL : held.data;
    return of;
}

// Something reads any player's camera: who sees anything of a player's is told their input (short of what's held back),
// whatever takes it
static bool input_told_by_sight(const program *prog)
{
    return prog->input_cameras && !prog->input_hides;
}

// Whether the server's input is one to tell before any row is looked at
static const char *server_input_found(const program *prog)
{
    return !prog->input_hides && (prog->input_cameras || prog->input_of_server) ? "true" : "false";
}

// Archetype `a`'s part of who is told each slot's input: into <prefix>audience, who sees all that slot's input has to do
// with, <prefix>found, whether there's any of it, and <prefix>seen, who sees anything of that player's
// (input_told_by_sight). `kept`: who may have each row, and each component of it, is worked out already, in the hashes'
// audience<a> and denied<a>. The one place that says it for the masks and the hashes, which have to agree
static void gen_input_walk(gen *g, const int a, const char *prefix, const bool kept)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const input_rows of = client_input_rows(g, a);
    const bool owned = arch_stores(g, a, prog->owner->index), all = input_told_by_sight(prog) && owned;
    if (!of.takes && !of.whole && !mask_any(of.uses) && !all) return; // Nothing of an input's
    sb_printf(o, "    for (uint32_t row = 0; row < w->%s.count; row++) {\n", arch_name(g, a));
    sb_printf(o, "        if (purr_row_gone(%s)) continue; // A hole (purr_table_remove)\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
    if (owned) {
        sb_printf(o, "        %s owner;\n        memset(&owner, 0, sizeof owner);\n        (void)purr_load_%s_at(w, (purr_location){%du, row}, &owner);\n"
                     "        const int32_t owner_index = purr_player_index(owner.player);\n", type_cname(prog->owner), type_cname(prog->owner), a);
        sb_put(o, "        const uint32_t slot = owner_index >= 0 && (uint32_t)owner_index < PURR_GAME_PLAYERS ? (uint32_t)owner_index : PURR_GAME_PLAYERS;\n");
    } else sb_put(o, "        const uint32_t slot = PURR_GAME_PLAYERS;\n");
    if (of.took) sb_printf(o, "        if (%s) %sfound[slot] = true;\n", of.took, prefix);
    else if (of.takes) sb_printf(o, "        %sfound[slot] = true;\n", prefix);
    // (A slot nobody may have already stays so: the rest of an archetype of unowned rows changes nothing)
    sb_printf(o, "        if (memcmp(&%saudience[slot], &(Audience){0}, sizeof(Audience)) == 0) %s;\n", prefix, owned ? "continue" : "break");
    const bool some = of.whole && of.held; // (Rows that hold nothing back are passed by where that's all they're for)
    if (some && !all && !mask_any(of.uses)) sb_printf(o, "        if (!(%s)) continue;\n", of.held);
    if (kept) {
        if (of.whole || all) sb_printf(o, "        const Audience base = audience%d[row];\n", a);
    } else {
        sb_printf(o, "        const purr_entity e = *%s;\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        sb_printf(o, "        Visibility policy = {0};\n        bool has_policy = false;\n        int64_t groups[2];\n"
                     "        const Audience base = purr_visibility_base_at(w, e, (purr_location){%du, row}, &policy, &has_policy, &walk, groups);\n", a);
    }
    if (all) sb_printf(o, "        %sseen[slot] = purr_audience_unite(%sseen[slot], base);\n", prefix, prefix);
    if (of.whole) {
        if (some && (all || mask_any(of.uses))) sb_printf(o, "        if (%s) ", of.held);
        else sb_put(o, "        ");
        sb_printf(o, "%saudience[slot] = purr_audience_intersect(%saudience[slot], base);\n", prefix, prefix);
    }
    int *deniable = arena_alloc(sizeof *deniable * ((size_t)prog->components.count + 1u));
    const int n = client_deniable(g, a, deniable);
    for (int k = 0; k < n; k++) {
        const int c = deniable[k];
        if (!mask_has(of.uses, c)) continue;
        if (kept) {
            sb_printf(o, "        %saudience[slot] = purr_audience_intersect(%saudience[slot], denied%d[row * %du + %du]);\n",
                      prefix, prefix, a, (unsigned)n, (unsigned)k);
        } else {
            sb_printf(o, "        if (%s) %saudience[slot] = purr_audience_intersect(%saudience[slot], purr_visibility_denied_at(w, &policy, has_policy, base, %du));\n",
                      comp_sparse(g, c) ? presence_cell(g, "w", a, c, "row", false) : "true", prefix, prefix, (unsigned)c);
        }
    }
    sb_put(o, "    }\n");
}

// A player's input is told to who sees all of that player's it has to do with, and some of it
static void gen_client_input_filter(gen *g)
{
    const program *prog = g->prog;
    if (!prog->input) return;
    sb *o = &g->c;
    const bool sees = input_told_by_sight(prog);
    sb_put(o, "PURR_HELPER void purr_client_input_mask(const purr_world *w, purr_player_id recipient, bool allowed[PURR_GAME_PLAYERS + 1u])\n{\n"
              "    for (uint32_t slot = 0; slot <= PURR_GAME_PLAYERS; slot++) allowed[slot] = true;\n"
              "    if (w->purr_visibility_state.client) return;\n"
              "    purr_text_use((purr_heaps *)&w->heap, NULL);\n"
              "    bool found[PURR_GAME_PLAYERS + 1u] = {0};\n");
    sb_printf(o, "    found[PURR_GAME_PLAYERS] = %s;\n", server_input_found(prog));
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        const input_rows rows = client_input_rows(g, a), *of = &rows;
        const bool owned = arch_stores(g, a, prog->owner->index);
        if (!of->takes && !of->whole && !mask_any(of->uses) && !(sees && owned)) continue; // Nothing of an input's
        sb_printf(o, "    for (uint32_t row = 0; row < w->%s.count; row++) {\n", arch_name(g, a));
        sb_printf(o, "        if (purr_row_gone(%s)) continue; // A hole (purr_table_remove)\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        sb_printf(o, "        const purr_entity e = *%s;\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        if (owned) {
            sb_printf(o, "        const %s owner = purr_get_%s(w, e);\n", type_cname(prog->owner), type_cname(prog->owner));
            sb_put(o, "        const int32_t owner_index = purr_player_index(owner.player);\n"
                      "        const uint32_t slot = owner_index >= 0 && (uint32_t)owner_index < PURR_GAME_PLAYERS ? (uint32_t)owner_index : PURR_GAME_PLAYERS;\n");
        } else sb_put(o, "        const uint32_t slot = PURR_GAME_PLAYERS;\n");
        if (sees) sb_put(o, "        found[slot] = found[slot] || purr_visibility_entity(w, e, recipient);\n");
        else if (of->took) sb_printf(o, "        if (%s) found[slot] = true;\n", of->took);
        else if (of->takes) sb_put(o, "        found[slot] = true;\n");
        if (of->whole || mask_any(of->uses)) sb_put(o, "        if (slot == (uint32_t)purr_player_index(recipient) || !allowed[slot]) continue;\n");
        if (of->whole) {
            sb_printf(o, "        if (%s%s%s!purr_visibility_entity(w, e, recipient)) { allowed[slot] = false; continue; }\n",
                      of->held ? "(" : "", of->held ? of->held : "", of->held ? ") && " : "");
        }
        for (int c = 0; c < prog->components.count; c++) {
            if (!mask_has(of->uses, c)) continue;
            sb_printf(o, "        if (purr_has_%s(w, e) && !purr_visibility_component(w, e, %du, recipient)) allowed[slot] = false;\n",
                      type_cname(prog->components.items[c]), c);
        }
        sb_put(o, "    }\n");
    }
    sb_put(o, "    for (uint32_t slot = 0; slot <= PURR_GAME_PLAYERS; slot++)\n"
              "        allowed[slot] = slot == (uint32_t)purr_player_index(recipient) || (found[slot] && allowed[slot]);\n}\n\n"
              "static void purr_game_filter_client_input(const void *world, purr_player_id recipient, uint32_t slot, void *input)\n{\n"
              "    if (slot > PURR_GAME_PLAYERS) return;\n"
              "    bool allowed[PURR_GAME_PLAYERS + 1u];\n"
              "    purr_client_input_mask(world, recipient, allowed);\n"
              "    if (allowed[slot]) return;\n    *(" );
    sb_printf(o, "%s *)input = ", type_cname(prog->input));
    gen_value(g, o, prog->input, NULL, 0);
    sb_put(o, ";\n}\n\n");
    // Every recipient's at once (purr_game.client_input_masks): who may have each
    // slot's owner's entities, worked out once, then each recipient's bytes
    sb_printf(o, "static void purr_game_client_input_masks(const void *world, const purr_player_id *recipients, const uint32_t count,\n"
                 "                                         uint8_t *allowed, void *none)\n{\n"
                 "    const purr_world *w = world;\n    *(%s *)none = ", type_cname(prog->input));
    gen_value(g, o, prog->input, NULL, 0);
    sb_put(o, ";\n    const uint32_t slots = PURR_GAME_PLAYERS + 1u;\n"
              "    if (w->purr_visibility_state.client) {\n        memset(allowed, 1, (size_t)count * slots);\n        return;\n    }\n"
              "    purr_text_use((purr_heaps *)&w->heap, NULL);\n");
    const bool small_players = prog->audience->fields.count <= 8;
    if (small_players) {
        sb_put(o, "    Audience audience[PURR_GAME_PLAYERS + 1u];\n    bool found[PURR_GAME_PLAYERS + 1u];\n");
        if (sees) {
            sb_put(o, "    Audience seen[PURR_GAME_PLAYERS + 1u];\n"
                      "    memset(seen, 0, sizeof seen);\n    seen[PURR_GAME_PLAYERS] = PURR_AUDIENCE_ALL;\n");
        }
    } else {
        sb_put(o, "    // On the heap: an audience of the most players a game takes is 8 KiB\n"
                  "    Audience *audience = malloc((size_t)slots * sizeof *audience);\n    bool *found = malloc(slots);\n"
                  "    if (!audience || !found) purr_out_of_memory();\n");
        if (sees) {
            sb_put(o, "    // Who sees anything of each slot's owner's\n"
                      "    Audience *seen = malloc((size_t)slots * sizeof *seen);\n    if (!seen) purr_out_of_memory();\n"
                      "    memset(seen, 0, (size_t)slots * sizeof *seen);\n    seen[PURR_GAME_PLAYERS] = PURR_AUDIENCE_ALL;\n");
        }
    }
    sb_put(o, "    for (uint32_t slot = 0; slot < slots; slot++) {\n        audience[slot] = PURR_AUDIENCE_ALL;\n        found[slot] = false;\n    }\n");
    sb_printf(o, "    found[PURR_GAME_PLAYERS] = %s;\n", server_input_found(prog));
    sb_put(o, "    // Each row where it is, the directory through one view\n"
              "    purr_visibility_walk walk = {0};\n    purr_map_view_none(&walk.groups);\n    (void)walk;\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (!arch_local(g, a)) gen_input_walk(g, a, "", false);
    }
    // Where every slot's effective audience is either all players or none, copy one row per recipient instead of testing each bit
    if (small_players) sb_put(o, "    uint8_t uniform_row[PURR_GAME_PLAYERS + 1u];\n");
    else sb_put(o, "    uint8_t *uniform_row = malloc(slots);\n    if (!uniform_row) purr_out_of_memory();\n");
    sb_printf(o, "    bool all_uniform = true;\n"
                 "    for (uint32_t slot = 0; slot < slots; slot++) {\n"
                 "        const Audience eff = %s;\n"
                 "        if (!purr_audience_any(eff)) uniform_row[slot] = 0u;\n"
                 "        else if (purr_audience_equal(eff, PURR_AUDIENCE_ALL)) uniform_row[slot] = 1u;\n"
                 "        else { all_uniform = false; break; }\n"
                 "    }\n"
                 "    if (all_uniform) {\n"
                 "        for (uint32_t i = 0; i < count; i++) {\n"
                 "            const int32_t own = purr_player_index(recipients[i]);\n"
                 "            uint8_t *row = allowed + (size_t)i * slots;\n"
                 "            if (own >= 0 && (uint32_t)own < PURR_GAME_PLAYERS) {\n"
                 "                memcpy(row, uniform_row, slots);\n"
                 "                row[(uint32_t)own] = 1u;\n"
                 "            } else {\n"
                 "                memset(row, 0, slots);\n"
                 "                if (own >= 0 && (uint32_t)own < slots) row[(uint32_t)own] = 1u;\n"
                 "            }\n"
                 "        }\n"
                 "    } else {\n"
                 "        for (uint32_t i = 0; i < count; i++) {\n"
                 "            const int32_t own = purr_player_index(recipients[i]);\n"
                 "            for (uint32_t slot = 0; slot < slots; slot++)\n"
                 "                allowed[(size_t)i * slots + slot] = (own >= 0 && slot == (uint32_t)own)\n"
                 "                    || (%s && purr_audience_contains(audience[slot], recipients[i]));\n"
                 "        }\n    }\n",
              sees ? "purr_audience_intersect(seen[slot], audience[slot])" : "found[slot] ? audience[slot] : (Audience){0}",
              sees ? "purr_audience_contains(seen[slot], recipients[i])" : "found[slot]");
    if (!small_players) sb_printf(o, "    free(uniform_row);\n    free(audience);\n    free(found);\n%s", sees ? "    free(seen);\n" : "");
    sb_put(o, "}\n\n");
    sb_printf(o, "static void purr_game_filter_client_inputs(const void *world, purr_player_id recipient, void *all_slots)\n{\n"
                 "    %s *inputs = all_slots;\n"
                 "    bool allowed[PURR_GAME_PLAYERS + 1u];\n"
                 "    purr_client_input_mask(world, recipient, allowed);\n"
                 "    for (uint32_t slot = 0; slot <= PURR_GAME_PLAYERS; slot++) {\n"
                 "        if (!allowed[slot]) inputs[slot] = ", type_cname(prog->input));
    gen_value(g, o, prog->input, NULL, 0);
    sb_put(o, ";\n    }\n}\n\n");
}

// The projection hash of the singletons, as a tree (purr_client_hv<id>): a
// value's bytes are its codec's (purr_client_put<id>), but each list, map, set
// and grid in it is the 8 bytes of its own hash, of its bytes so made. So what
// a container hashes to is a function of its value alone, as the whole was,
// and it can be kept: a container at a place in the heap hashes to what it did
// while every heap page its value was read from (its blocks, its elements' and
// all it holds) still hashes to what it did then. Pages keep their hashes until
// they change (purr/page.h), and the server has just hashed its world, so a
// container nothing changed costs a comparison a page. What's kept, by heap
// place and codec, is for the eight worlds last hashed, whichever thread hashes
// them; it's only ever a shortcut to the hash the value has, never another one.
// Values read from outside the match's heaps (the pack's) aren't kept.
//
// A world has a heap for each owner, and an owner's has runs (purr/heap.h), so
// a page is named by its place in the heap its block's handle says: the heap's
// id and run (a `where` without its world, as purr_heaps_of takes them) above
// 32 bits, the page's first place below (purr_client_place). A value's blocks
// can be in several heaps (a row's grid in a run's heap, its text in another's).
static void gen_client_hash_helpers(gen *g)
{
    sb *o = &g->c;
    // For measuring (a build that says PURR_CLIENT_COUNTS): what a server's checks read again, and why, printed at
    // the program's end. Nothing of it is in any other build
    sb_put(o, "#ifdef PURR_CLIENT_COUNTS\n#include \"purr/time.h\"\n"
              "static PURR_THREAD_LOCAL bool purr_client_counting; // A server's check, not one worked out twice\n"
              "static uint64_t purr_client_counts[36];\n"
              "#define PURR_CLIENT_COUNT_BY(i, n) do { if (purr_client_counting) __atomic_add_fetch(&purr_client_counts[i], (uint64_t)(n), __ATOMIC_RELAXED); } while (0)\n"
              "#define PURR_CLIENT_COUNT(i) PURR_CLIENT_COUNT_BY(i, 1u)\n"
              "// ...and how long each part of a check took, in nanoseconds: from the mark before\n"
              "static uint64_t purr_client_times[16];\n"
              "#define PURR_CLIENT_FROM(v) const uint64_t v = purr_client_counting ? purr_client_now() : 0u\n"
              "#define PURR_CLIENT_TO(i, v) do { if (purr_client_counting) __atomic_add_fetch(&purr_client_times[i], purr_client_now() - v, __ATOMIC_RELAXED); } while (0)\n"
              "static PURR_THREAD_LOCAL uint64_t purr_client_mark_at;\n"
              "#define purr_client_now purr_time_now_ns\n"
              "#define PURR_CLIENT_TIMED(i, what) do { const uint64_t from_ = purr_client_counting ? purr_client_now() : 0u; what; if (purr_client_counting) __atomic_add_fetch(&purr_client_times[i], purr_client_now() - from_, __ATOMIC_RELAXED); } while (0)\n"
              "#define PURR_CLIENT_MARK(i) do { if (purr_client_counting) { const uint64_t now_ = purr_client_now();\\\n"
              "    if ((i) >= 0) __atomic_add_fetch(&purr_client_times[(i) < 0 ? 0 : (i)], now_ - purr_client_mark_at, __ATOMIC_RELAXED); purr_client_mark_at = now_; } } while (0)\n"
              "static void purr_client_counts_print(void);\n"
              "__attribute__((constructor)) static void purr_client_counts_at_exit(void)\n{\n    atexit(purr_client_counts_print);\n}\n"
              "static void purr_client_counts_print(void)\n{\n"
              "    static const char *const names[36] = {\"calls\", \"pieces looked at\", \"read: nothing kept\", \"read: a column's run\",\n"
              "        \"read: a heap page\", \"read: a slot's page\", \"rows in pieces read\", \"rows read from the heap again\",\n"
              "        \"...for their pages alone\", \"grids encoded\", \"containers encoded\", \"rows fresh\", \"blocks hashed again\",\n"
              "        \"...and found the same\", \"bytes of blocks hashed\", \"heap pages looked at\",\n"
              "        \"slot pages looked at\", \"columns' runs hashed\", \"their bytes\", \"pieces read whose arrays stood\",\n"
              "        \"big containers' chunks read again\", \"...and kept\", \"blocks kept by the lines written\",\n"
              "        \"slots kept by the lines written\",\n"
              "        \"repairs from the rows written down\", \"repairs that walked every row\", \"rows the first looked at\", \"rows written down\",\n"
              "        \"walked: the world wasn't one a check left\", \"walked: nor the one it was\", \"walked: too many rows between\", \"\",\n"
              "        \"pieces' heap pages kept by the lines written\", \"pieces' slots' pages kept by the lines written\", \"\", \"\"};\n"
              "    for (uint32_t i = 0; i < 36u; i++) if (names[i][0]) fprintf(stderr, \"purr client counts: %s %llu\\n\", names[i], (unsigned long long)purr_client_counts[i]);\n"
              "    static const char *const parts[16] = {\"singletons\", \"rows (the rest)\", \"groups\", \"audiences\", \"sums\", \"pieces checked\",\n"
              "        \"rows of pieces read\", \"pieces kept\", \"...of which pages by their blocks\", \"...slots by their snaps\",\n"
              "        \"grids encoded\", \"maps and sets encoded\", \"lists encoded\", \"rows read from the heap again\",\n"
              "        \"the world's hash, for the repairs\", \"...of the pieces checked, the walk\"};\n"
              "    for (uint32_t i = 0; i < 16u; i++) if (parts[i][0]) fprintf(stderr, \"purr client counts: %s %.3f ms\\n\", parts[i], (double)purr_client_times[i] / 1e6);\n"
              "}\n"
              "#else\n#define PURR_CLIENT_TIMED(i, what) what\n#define PURR_CLIENT_COUNT(i) ((void)0)\n#define PURR_CLIENT_COUNT_BY(i, n) ((void)0)\n#define PURR_CLIENT_MARK(i) ((void)0)\n#define PURR_CLIENT_FROM(v) ((void)0)\n#define PURR_CLIENT_TO(i, v) ((void)0)\n#endif\n\n");
    sb_put(o, "// What a value was read from, by its key (purr_client_key): a block smaller than a page, or a page whole; the\n"
              "// hash its page had (0: not looked at yet), and a block's own bytes' hash. A block's page that hashes as it did\n"
              "// says the block is as it was; one that doesn't has the block's bytes hashed again (another entity's block in the\n"
              "// page changed, not this one), and where they're as they were, the page's hash now is kept in its place\n"
              "typedef struct purr_client_item { uint64_t key, page, block; } purr_client_item;\n"
              "// What a chunk of a big container's list came to (purr_client_memo_sums): its page's hash and how many elements\n"
              "// of it were read (none: nothing kept), and their sum (a map's or a set's entries) or hash (a list's). The page's\n"
              "// hash says its bytes, wherever the chunk is\n"
              "typedef struct purr_client_sum { uint64_t page, sum; uint32_t count; } purr_client_sum;\n"
              "typedef struct purr_client_memo_entry {\n"
              "    uint64_t at; // The container's handle; 0: an empty slot\n"
              "    uint64_t hash;\n    purr_client_item *items; // Every block and page its value was read from, and their hashes then\n"
              "    purr_client_sum *sums; // A container too big for one chunk of its list: what each chunk came to\n"
              "    uint32_t type, used, count, room, sum_room;\n    bool broken; // Read from a piece of a bigger page: it never holds\n} purr_client_memo_entry;\n"
              "struct purr_client_kept; // What the world's rows came to, 64 rows of a table chunk at a time (client_spans_codegen.inc)\n"
              "PURR_HELPER void purr_client_kept_free(struct purr_client_kept *k);\n"
              "typedef struct purr_client_memo {\n    const void *world;\n    purr_client_memo_entry *slots;\n    struct purr_client_kept *rows; // What its rows came to\n"
              "    uint32_t room, count, call, kept; // kept: entries this call used\n"
              "    uint32_t swept; // Entries after the last sweep of those whose pages changed\n"
              "    uint32_t readers; // Threads reading it and writing nothing (purr_client_memo_share): no one writes it meanwhile\n"
              "    bool busy; // A thread is hashing with it\n} purr_client_memo;\n"
              "typedef struct purr_client_hasher {\n    purr_writer out;\n    purr_heaps *heaps; // The world's\n    purr_client_memo *memo;\n"
              "    // Hashing on several threads at once (a server's repairs): `shared` is the memo, read and never written, and\n"
              "    // nothing is kept (no `memo`, no `reach`)\n"
              "    const purr_client_memo *shared;\n    bool reading;\n"
              "    // ...or a part of a check's rows, read on any thread (purr_client_stage): the memo's entries it uses are its\n"
              "    // stage's, and nothing of the memo is written until the parts are done (no `memo`)\n"
              "    struct purr_client_stage *stage;\n"
              "    purr_client_item *reach; // The blocks and pages read so far (their hashes where a memo's entry had them)\n"
              "    uint32_t reached, reach_room;\n    uint32_t floor; // Where the container being read started its pages\n    bool poisoned; // Something was read from outside the heaps\n} purr_client_hasher;\n\n"
              "// A page's place: its heap (the id and run of a `where`) above 32 bits, its first place in that heap below\n"
              "PURR_HELPER uint64_t purr_client_place(const uint32_t heap, const uint32_t first)\n{\n"
              "    return (uint64_t)heap << 32 | first;\n}\n\n"
              "// The heap a handle's block is in, as a page's place names it (purr_heaps_of's id and run)\n"
              "PURR_HELPER uint32_t purr_client_heap_of(const purr_handle at)\n{\n"
              "    return purr_handle_where(at) >> PURR_WHERE_HEAP_SHIFT;\n}\n\n"
              "// A world's heap with that id and run, where there is one: none is made here (the world is only read)\n"
              "PURR_HELPER purr_heap *purr_client_heap(purr_heaps *heaps, const uint32_t heap)\n{\n"
              "    purr_heap *all = __atomic_load_n(&heaps->all, __ATOMIC_ACQUIRE);\n"
              "    if (!all) return NULL;\n"
              "    purr_heap *h = all + purr_heap_slots[heap & (PURR_HEAP_IDS - 1u)];\n"
              "    const uint32_t run = heap >> PURR_HEAP_ID_BITS & (PURR_HEAP_RUNS - 1u);\n"
              "    if (!run) return h;\n"
              "    purr_heap *runs = __atomic_load_n(&h->runs, __ATOMIC_ACQUIRE);\n"
              "    return runs ? runs + (run - 1u) : NULL;\n}\n\n"
              "");
    sb_put(o, "// The page at a place (purr_client_place), and its heap, where a page starts there; else NULL\n"
              "PURR_HELPER const purr_page *purr_client_place_page(purr_heaps *heaps, const uint64_t place, purr_heap **heap)\n{\n"
              "    purr_heap *h = purr_client_heap(heaps, (uint32_t)(place >> 32));\n"
              "    const uint32_t first = (uint32_t)place;\n"
              "    if (!h || first >= h->pages) return NULL;\n"
              "    const purr_page *page = h->page[first];\n"
              "    if (!page || page->first != first) return NULL;\n"
              "    *heap = h;\n    return page;\n}\n\n"
              "// A heap page's hash, as purr_heap_block_hash gives it: the one the page keeps where it's of the bytes in use (the\n"
              "// world's hash has just asked for every page's), read here as cached_codegen.inc's keys read it; else asked for\n"
              "PURR_HELPER uint64_t purr_client_page_hash(purr_heap *h, const purr_page *page)\n{\n"
              "    const uint32_t bytes = purr_heap_page_used(h, page);\n"
              "    if (__atomic_load_n(&page->hashed, __ATOMIC_ACQUIRE) == bytes) return __atomic_load_n(&page->hash, __ATOMIC_RELAXED);\n"
              "    return purr_heap_block_hash(h, (uint64_t)page->first << PURR_HEAP_PAGE_SHIFT);\n}\n\n"
              "// ...and its size and hash\n"
              "PURR_HELPER bool purr_client_place_hash(purr_heaps *heaps, const uint64_t place, uint32_t *size, uint64_t *hash)\n{\n"
              "    purr_heap *h = NULL;\n"
              "    const purr_page *page = purr_client_place_page(heaps, place, &h);\n"
              "    if (!page) return false;\n"
              "    *size = page->size;\n"
              "    *hash = purr_client_page_hash(h, page);\n"
              "    return true;\n}\n\n");
    sb_put(o, "// What a block is kept by: its page's place (purr_client_place) above 15 bits, and below them, for a block smaller\n"
              "// than a page in a page of one place, its size class plus one (4 bits) and its offset in the page in 16 bytes (10\n"
              "// bits); 0 there for a page whole (a block of a page or more, a list's chunk). A place is below 49 bits (a heap's\n"
              "// id and run are 17), so a key is never all ones. A block's size is its header's, or `bytes` where its reader\n"
              "// says (a grid's chunk, whose header is cells: purr/grid.h): what the reader reads of it, from its start\n"
              "#define PURR_CLIENT_KEY_SHIFT 15u\n"
              "PURR_HELPER uint64_t purr_client_key_place(const uint64_t key)\n{\n    return key >> PURR_CLIENT_KEY_SHIFT;\n}\n\n"
              "PURR_HELPER uint64_t purr_client_key(const purr_heap *h, const uint32_t heap, const uint64_t block, const uint32_t bytes)\n{\n"
              "    const purr_page *p = h->page[block >> PURR_HEAP_PAGE_SHIFT];\n"
              "    const uint64_t key = purr_client_place(heap, p->first) << PURR_CLIENT_KEY_SHIFT;\n"
              "    const uint64_t start = (uint64_t)p->first << PURR_HEAP_PAGE_SHIFT;\n"
              "    if (p->size > (1u << PURR_HEAP_PAGE_SHIFT) || (block & 15u) || block < start) return key;\n"
              "    uint32_t size_class = 0;\n"
              "    if (!bytes) size_class = purr_block_class(purr_heap_block(h, block));\n"
              "    else while (size_class + 4u < PURR_HEAP_PAGE_SHIFT && (16u << size_class) < bytes) size_class++;\n"
              "    const uint32_t at = (uint32_t)(block - start);\n"
              "    if (size_class + 4u >= PURR_HEAP_PAGE_SHIFT || at + (16u << size_class) > p->size) return key;\n"
              "    return key | (uint64_t)(size_class + 1u) << 10 | at >> 4;\n}\n\n"
              "// A block's bytes hashed, in its page (purr_client_place_page), where the key is a block's and the page has room for\n"
              "// it as far as its heap has handed out; else false\n"
              "PURR_HELPER bool purr_client_page_block(const purr_heap *h, const purr_page *page, const uint64_t key, uint64_t *hash)\n{\n"
              "    const uint32_t tag = (uint32_t)(key >> 10) & 15u;\n"
              "    if (!tag) return false;\n"
              "    const uint32_t at = (uint32_t)(key & 1023u) << 4, bytes = 16u << (tag - 1u);\n"
              "    if (at + bytes > page->size || purr_heap_page_used(h, page) < at + bytes) return false;\n"
              "    *hash = purr_hash_wide((const uint8_t *)purr_page_data(page) + at, bytes);\n    PURR_CLIENT_COUNT_BY(14, bytes);\n"
              "    return true;\n}\n\n");
    sb_put(o, "// An item's hashes as its block and page are now; false where its page doesn't start at its place\n"
              "PURR_HELPER bool purr_client_item_fill(purr_heaps *heaps, purr_client_item *it)\n{\n"
              "    purr_heap *h = NULL;\n"
              "    const purr_page *page = purr_client_place_page(heaps, purr_client_key_place(it->key), &h);\n"
              "    if (!page) return false;\n"
              "    it->page = purr_client_page_hash(h, page);\n"
              "    it->block = 0;\n"
              "    return !(it->key >> 10 & 15u) || purr_client_page_block(h, page, it->key, &it->block);\n}\n\n"
              "// Whether an item's block (or page) is as it was, its page being `page` (of heap `h`) and hashing to `now`: the\n"
              "// page's hash is one as of which the block is known to be (the item's, or `kept`: for a piece's rows' blocks, the\n"
              "// piece's, purr_client_piece.page_hashes, which go on where its page changed in other lines alone); else, where\n"
              "// the page hashed to `kept` before it was last written, none of the lines of it the block is in was written in\n"
              "// between (purr/page.h, Lines written: another block of the page changed); else its block's bytes'. The page's\n"
              "// hash now is then kept as the item's\n"
              "PURR_HELPER bool purr_client_item_same_by(const purr_heap *h, const purr_page *page, const uint64_t now, purr_client_item *it,\n"
              "                                          const uint64_t kept)\n{\n"
              "    if (now == it->page || (kept && now == kept)) {\n        it->page = now;\n        return true;\n    }\n"
              "    const uint32_t tag = (uint32_t)(it->key >> 10) & 15u;\n"
              "    if (!tag) return false;\n"
              "    const uint32_t at = (uint32_t)(it->key & 1023u) << 4, bytes = 16u << (tag - 1u);\n"
              "    if (kept && at + bytes <= purr_heap_page_used(h, page) && purr_page_same_since(page, kept, at, bytes)) {\n"
              "        PURR_CLIENT_COUNT(22);\n        it->page = now;\n        return true;\n    }\n"
              "    PURR_CLIENT_COUNT(12);\n"
              "    uint64_t block;\n"
              "    if (!purr_client_page_block(h, page, it->key, &block) || block != it->block) return false;\n"
              "    PURR_CLIENT_COUNT(13);\n"
              "    it->page = now;\n    return true;\n}\n\n"
              "PURR_HELPER bool purr_client_item_same_in(const purr_heap *h, const purr_page *page, const uint64_t now, purr_client_item *it)\n{\n"
              "    return purr_client_item_same_by(h, page, now, it, it->page);\n}\n\n"
              "PURR_HELPER bool purr_client_item_same_as(purr_heaps *heaps, purr_client_item *it, const uint64_t kept)\n{\n"
              "    purr_heap *h = NULL;\n"
              "    const purr_page *page = purr_client_place_page(heaps, purr_client_key_place(it->key), &h);\n"
              "    return page && purr_client_item_same_by(h, page, purr_client_page_hash(h, page), it, kept);\n}\n\n"
              "PURR_HELPER bool purr_client_item_same(purr_heaps *heaps, purr_client_item *it)\n{\n"
              "    return purr_client_item_same_as(heaps, it, it->page);\n}\n\n"
              "// The same, writing nothing: for a memo read by several threads at once (purr_client_memo_share)\n"
              "PURR_HELPER bool purr_client_item_holds(purr_heaps *heaps, const purr_client_item *it)\n{\n"
              "    purr_heap *h = NULL;\n"
              "    const purr_page *page = purr_client_place_page(heaps, purr_client_key_place(it->key), &h);\n"
              "    if (!page) return false;\n"
              "    // (Its hash as purr_client_page_hash has it, but where it isn't kept, worked out and not kept: the page's\n"
              "    // world is read by other threads too)\n"
              "    const uint32_t used = purr_heap_page_used(h, page);\n"
              "    const uint64_t now = __atomic_load_n(&page->hashed, __ATOMIC_ACQUIRE) == used ? __atomic_load_n(&page->hash, __ATOMIC_RELAXED)\n"
              "        : purr_hash_wide((const uint8_t *)purr_page_data(page), used);\n"
              "    if (now == it->page) return true;\n"
              "    const uint32_t tag = (uint32_t)(it->key >> 10) & 15u;\n"
              "    if (!tag) return false;\n"
              "    const uint32_t at = (uint32_t)(it->key & 1023u) << 4, bytes = 16u << (tag - 1u);\n"
              "    if (it->page && at + bytes <= purr_heap_page_used(h, page) && purr_page_same_since(page, it->page, at, bytes)) return true;\n"
              "    uint64_t block;\n"
              "    return purr_client_page_block(h, page, it->key, &block) && block == it->block;\n}\n\n");
    sb_put(o, ""
              "// The process's, one for each world hashed (a server's, or a player's machine's, whose worlds share one): a\n"
              "// world is hashed on one thread at a time, and a memo is one thread's while it hashes (busy). Made as they're\n"
              "// asked for; one nobody asked for in a while goes to another world. Globals, so they're never lost with a thread\n"
              "#define PURR_CLIENT_MEMOS_MOST 1024u\n"
              "static purr_client_memo **purr_client_memos;\n"
              "static uint32_t purr_client_memo_count;\nstatic uint32_t purr_client_memo_calls;\nstatic uint32_t purr_client_memo_lock;\n\n");
    sb_put(o, "PURR_HELPER void purr_client_memo_clear(purr_client_memo *m)\n{\n"
              "    for (uint32_t i = 0; i < m->room; i++) {\n        free(m->slots[i].items);\n        free(m->slots[i].sums);\n    }\n"
              "    if (m->rows) {\n        purr_client_kept_free(m->rows);\n        free(m->rows);\n    }\n"
              "    free(m->slots);\n    memset(m, 0, sizeof *m);\n}\n\n");
    sb_put(o, "// The world's memo; or one nobody asked for in a while (four times as long as it would take every memo to be\n"
              "// asked for once), emptied, for it; or a new one. NULL while every one of the most there are is busy\n"
              "PURR_HELPER purr_client_memo *purr_client_memo_for(const void *world)\n{\n"
              "    while (__atomic_exchange_n(&purr_client_memo_lock, 1u, __ATOMIC_ACQUIRE)) {\n    }\n"
              "    purr_client_memo *pick = NULL, *idle = NULL;\n"
              "    for (uint32_t i = 0; i < purr_client_memo_count && !pick; i++) {\n"
              "        purr_client_memo *m = purr_client_memos[i];\n"
              "        if (m->world == world && !m->busy && !m->readers) pick = m;\n"
              "        else if (!m->busy && !m->readers && m->world != world && (!idle || m->call < idle->call)) idle = m;\n    }\n"
              "    const bool stale = idle && purr_client_memo_calls - idle->call > 4u * purr_client_memo_count;\n"
              "    if (!pick && idle && (stale || purr_client_memo_count >= PURR_CLIENT_MEMOS_MOST)) {\n"
              "        purr_client_memo_clear(idle);\n        idle->world = world;\n        pick = idle;\n"
              "    } else if (!pick && purr_client_memo_count < PURR_CLIENT_MEMOS_MOST) {\n"
              "        purr_client_memo **grown = realloc(purr_client_memos, ((size_t)purr_client_memo_count + 1u) * sizeof *grown);\n"
              "        purr_client_memo *made = calloc(1, sizeof *made);\n"
              "        if (!grown || !made) purr_out_of_memory();\n"
              "        purr_client_memos = grown;\n        purr_client_memos[purr_client_memo_count++] = made;\n"
              "        made->world = world;\n        pick = made;\n    }\n"
              "    if (pick) {\n        pick->busy = true;\n        pick->call = ++purr_client_memo_calls;\n        pick->kept = 0;\n    }\n"
              "    __atomic_store_n(&purr_client_memo_lock, 0u, __ATOMIC_RELEASE);\n"
              "    return pick;\n}\n\n"
              "// A world that goes takes its memo with it (purr_world_free): a world made where it was is another, which what\n"
              "// was kept of the first would be wrong about\n"
              "PURR_HELPER void purr_client_memo_forget(const void *world)\n{\n"
              "    while (__atomic_exchange_n(&purr_client_memo_lock, 1u, __ATOMIC_ACQUIRE)) {\n    }\n"
              "    for (uint32_t i = 0; i < purr_client_memo_count; i++) {\n"
              "        if (purr_client_memos[i]->world == world && !purr_client_memos[i]->busy && !purr_client_memos[i]->readers)\n"
              "            purr_client_memo_clear(purr_client_memos[i]);\n    }\n"
              "    __atomic_store_n(&purr_client_memo_lock, 0u, __ATOMIC_RELEASE);\n}\n\n"
              "// The world's memo to read and not write, by as many threads at once as ask (a server's repairs, read on several):\n"
              "// none while a thread hashes with it, as it's then being written; NULL where there's none. Nothing takes it from\n"
              "// its world or writes it until each has let go of it (purr_client_memo_unshare)\n"
              "PURR_HELPER const purr_client_memo *purr_client_memo_share(const void *world)\n{\n"
              "    while (__atomic_exchange_n(&purr_client_memo_lock, 1u, __ATOMIC_ACQUIRE)) {\n    }\n"
              "    purr_client_memo *pick = NULL;\n"
              "    for (uint32_t i = 0; i < purr_client_memo_count && !pick; i++) {\n"
              "        if (purr_client_memos[i]->world == world && !purr_client_memos[i]->busy) pick = purr_client_memos[i];\n    }\n"
              "    if (pick) pick->readers++;\n"
              "    __atomic_store_n(&purr_client_memo_lock, 0u, __ATOMIC_RELEASE);\n"
              "    return pick;\n}\n\n"
              "PURR_HELPER void purr_client_memo_unshare(const purr_client_memo *m)\n{\n"
              "    if (!m) return;\n"
              "    while (__atomic_exchange_n(&purr_client_memo_lock, 1u, __ATOMIC_ACQUIRE)) {\n    }\n"
              "    ((purr_client_memo *)(uintptr_t)m)->readers--;\n"
              "    __atomic_store_n(&purr_client_memo_lock, 0u, __ATOMIC_RELEASE);\n}\n\n"
              "// Once its entries have doubled since the last time, those whose pages changed go (what they were kept for is\n"
              "// gone or another value); then the memo is free again\n"
              "PURR_HELPER void purr_client_memo_done(purr_client_memo *m, purr_heaps *heaps);\n\n");
    sb_put(o, "PURR_HELPER uint32_t purr_client_memo_slot(const purr_client_memo *m, const uint64_t at, const uint32_t type)\n{\n"
              "    uint32_t i = (uint32_t)purr_client_mix(at * 0x9e3779b97f4a7c15ull + type) & (m->room - 1u);\n"
              "    while (m->slots[i].at && (m->slots[i].at != at || m->slots[i].type != type)) i = (i + 1u) & (m->room - 1u);\n"
              "    return i;\n}\n\n");
    sb_put(o, "// Whether every block and page an entry's value was read from is as it was\n"
              "PURR_HELPER bool purr_client_memo_holds(purr_client_memo_entry *e, purr_heaps *heaps)\n{\n"
              "    if (e->broken) return false;\n"
              "    for (uint32_t i = 0; i < e->count; i++) {\n"
              "        if (!purr_client_item_same(heaps, &e->items[i])) return false;\n    }\n"
              "    return true;\n}\n\n");
    sb_put(o, "// Into `room` slots: every entry, or (with heaps) those whose pages are as they were\n");
    sb_put(o, "PURR_HELPER void purr_client_memo_rehash(purr_client_memo *m, const uint32_t room, purr_heaps *heaps)\n{\n"
              "    purr_client_memo_entry *was = m->slots;\n    const uint32_t had = m->room;\n"
              "    m->slots = calloc(room, sizeof *m->slots);\n    if (!m->slots) purr_out_of_memory();\n"
              "    m->room = room;\n    m->count = 0;\n"
              "    for (uint32_t i = 0; i < had; i++) {\n"
              "        if (!was[i].at) continue;\n"
              "        if (heaps && !purr_client_memo_holds(&was[i], heaps)) {\n            free(was[i].items);\n            free(was[i].sums);\n            continue;\n        }\n"
              "        m->slots[purr_client_memo_slot(m, was[i].at, was[i].type)] = was[i];\n        m->count++;\n    }\n"
              "    free(was);\n}\n\n");
    sb_put(o, "PURR_HELPER void purr_client_memo_done(purr_client_memo *m, purr_heaps *heaps)\n{\n"
              "    if (!m) return;\n"
              "    // (Not by what this call used: a table chunk kept whole uses none of its rows' entries, which still hold)\n"
              "    if (heaps && m->count > 64u && m->count > m->swept * 2u) {\n"
              "        uint32_t live = 0;\n"
              "        for (uint32_t i = 0; i < m->room; i++) live += m->slots[i].at && purr_client_memo_holds(&m->slots[i], heaps);\n"
              "        uint32_t room = 128u;\n        while (room < live * 2u) room *= 2u;\n"
              "        purr_client_memo_rehash(m, room, heaps);\n"
              "        m->swept = m->count;\n    }\n"
              "    while (__atomic_exchange_n(&purr_client_memo_lock, 1u, __ATOMIC_ACQUIRE)) {\n    }\n"
              "    m->busy = false;\n    __atomic_store_n(&purr_client_memo_lock, 0u, __ATOMIC_RELEASE);\n}\n\n");
    // A check's rows read in parts on several threads at once (client_spans_codegen.inc, purr_client_part): what each
    // part does to the memo is what one thread reading the parts in turn would do, kept apart until they're done
    sb_put(o, "// A part of a check's rows, hashed on any thread while other parts are (client_spans_codegen.inc): the memo is\n"
              "// read and not written meanwhile. An entry the part uses is copied into its stage the first time (or made there),\n"
              "// and from then on changed there as the memo's own would be; each put and each sums, which the memo grows by, is\n"
              "// noted in order. Once every part is done, their stages go into the memo in the parts' order\n"
              "// (purr_client_stage_merge): it grows as one thread putting the same in that order grows it, and each entry\n"
              "// used is the part's. A container read by one part alone (any whose value is one entity's) is then the memo's\n"
              "// as one thread leaves it; one that two parts read is the later one's, which holds as the earlier's does, the\n"
              "// hashes it keeps being of the same bytes\n"
              "typedef struct purr_client_stage_op { uint64_t at; uint32_t type; } purr_client_stage_op;\n"
              "typedef struct purr_client_stage {\n    const purr_client_memo *memo; // Read meanwhile, never written\n"
              "    purr_client_memo_entry *entries; // The entries the part used, in the order it first did\n"
              "    uint32_t count, room;\n"
              "    uint32_t *table; // Each one's place in `entries` + 1, by its handle and type; 0 for an empty slot\n"
              "    uint32_t table_room;\n"
              "    purr_client_stage_op *ops; // Each put and sums, in order\n    uint32_t op_count, op_room;\n} purr_client_stage;\n\n"
              "PURR_HELPER uint32_t purr_client_stage_hash(const uint64_t at, const uint32_t type)\n{\n"
              "    return (uint32_t)purr_client_mix(at * 0x9e3779b97f4a7c15ull + type);\n}\n\n"
              "PURR_HELPER void purr_client_stage_note(purr_client_stage *s, const uint64_t at, const uint32_t type)\n{\n"
              "    if (s->op_count == s->op_room) {\n"
              "        s->op_room = s->op_room ? s->op_room * 2u : 64u;\n"
              "        s->ops = realloc(s->ops, (size_t)s->op_room * sizeof *s->ops);\n"
              "        if (!s->ops) purr_out_of_memory();\n    }\n"
              "    s->ops[s->op_count++] = (purr_client_stage_op){at, type};\n}\n\n");
    sb_put(o, "// The part's entry for a container: its own, or the memo's copied, or (`make`) a new one with nothing in it where\n"
              "// the memo has none (`made` says so); NULL where there's none and none is to be made\n"
              "PURR_HELPER purr_client_memo_entry *purr_client_stage_entry(purr_client_stage *s, const uint64_t at, const uint32_t type,\n"
              "                                                            const bool make, bool *made)\n{\n"
              "    if (made) *made = false;\n"
              "    for (uint32_t i = s->table_room ? purr_client_stage_hash(at, type) & (s->table_room - 1u) : 0u; s->table_room && s->table[i];\n"
              "         i = (i + 1u) & (s->table_room - 1u)) {\n"
              "        purr_client_memo_entry *e = &s->entries[s->table[i] - 1u];\n"
              "        if (e->at == at && e->type == type) return e;\n    }\n"
              "    const purr_client_memo *m = s->memo;\n"
              "    const purr_client_memo_entry *had = m && m->room ? &m->slots[purr_client_memo_slot(m, at, type)] : NULL;\n"
              "    if (had && !had->at) had = NULL;\n"
              "    if (!had && !make) return NULL;\n"
              "    if (s->count == s->room) {\n"
              "        s->room = s->room ? s->room * 2u : 16u;\n"
              "        s->entries = realloc(s->entries, (size_t)s->room * sizeof *s->entries);\n"
              "        if (!s->entries) purr_out_of_memory();\n    }\n"
              "    if ((s->count + 1u) * 2u > s->table_room) {\n"
              "        free(s->table);\n        s->table_room = s->table_room ? s->table_room * 2u : 64u;\n"
              "        s->table = calloc(s->table_room, sizeof *s->table);\n        if (!s->table) purr_out_of_memory();\n"
              "        for (uint32_t k = 0; k < s->count; k++) {\n"
              "            uint32_t i = purr_client_stage_hash(s->entries[k].at, s->entries[k].type) & (s->table_room - 1u);\n"
              "            while (s->table[i]) i = (i + 1u) & (s->table_room - 1u);\n"
              "            s->table[i] = k + 1u;\n        }\n    }\n"
              "    purr_client_memo_entry *e = &s->entries[s->count];\n"
              "    if (had) {\n"
              "        *e = *had;\n        e->items = NULL;\n        e->sums = NULL;\n        e->room = had->count;\n"
              "        if (had->count) {\n"
              "            e->items = malloc((size_t)had->count * sizeof *e->items);\n            if (!e->items) purr_out_of_memory();\n"
              "            memcpy(e->items, had->items, (size_t)had->count * sizeof *e->items);\n        }\n"
              "        if (had->sum_room) {\n"
              "            e->sums = malloc((size_t)had->sum_room * sizeof *e->sums);\n            if (!e->sums) purr_out_of_memory();\n"
              "            memcpy(e->sums, had->sums, (size_t)had->sum_room * sizeof *e->sums);\n        }\n"
              "    } else {\n        memset(e, 0, sizeof *e);\n        e->at = at;\n        e->type = type;\n        if (made) *made = true;\n    }\n"
              "    uint32_t i = purr_client_stage_hash(at, type) & (s->table_room - 1u);\n"
              "    while (s->table[i]) i = (i + 1u) & (s->table_room - 1u);\n"
              "    s->table[i] = ++s->count;\n"
              "    return e;\n}\n\n");
    sb_put(o, "// The part's stage into the memo, after the parts before it: the memo grows by its puts and sums in order, as\n"
              "// one thread's would, and each entry it used becomes the part's. The stage is empty after\n"
              "PURR_HELPER void purr_client_stage_merge(purr_client_memo *m, purr_client_stage *s)\n{\n"
              "    for (uint32_t i = 0; i < s->op_count; i++) {\n"
              "        if ((m->count + 1u) * 2u > m->room) purr_client_memo_rehash(m, m->room ? m->room * 2u : 128u, NULL);\n"
              "        purr_client_memo_entry *e = &m->slots[purr_client_memo_slot(m, s->ops[i].at, s->ops[i].type)];\n"
              "        if (!e->at) {\n            e->at = s->ops[i].at;\n            e->type = s->ops[i].type;\n            m->count++;\n        }\n    }\n"
              "    for (uint32_t i = 0; i < s->count; i++) {\n"
              "        purr_client_memo_entry *from = &s->entries[i];\n"
              "        purr_client_memo_entry *e = m->room ? &m->slots[purr_client_memo_slot(m, from->at, from->type)] : NULL;\n"
              "        if (!e || !e->at) { // (Never so: an entry a part used was the memo's, or it put or summed it)\n"
              "            free(from->items);\n            free(from->sums);\n            continue;\n        }\n"
              "        if (from->used == m->call && e->used != m->call) m->kept++;\n"
              "        free(e->items);\n        free(e->sums);\n        *e = *from;\n    }\n"
              "    free(s->entries);\n    free(s->table);\n    free(s->ops);\n"
              "    const purr_client_memo *memo = s->memo;\n    memset(s, 0, sizeof *s);\n    s->memo = memo;\n}\n\n");
    sb_put(o, "PURR_HELPER void purr_client_reach_item(purr_client_hasher *hs, const purr_client_item it)\n{\n"
              "    if (hs->reached > hs->floor && hs->reach[hs->reached - 1u].key == it.key) return;\n"
              "    if (hs->reached == hs->reach_room) {\n"
              "        hs->reach_room = hs->reach_room ? hs->reach_room * 2u : 256u;\n"
              "        hs->reach = realloc(hs->reach, (size_t)hs->reach_room * sizeof *hs->reach);\n"
              "        if (!hs->reach) purr_out_of_memory();\n    }\n"
              "    hs->reach[hs->reached++] = it;\n}\n\n");
    sb_put(o, "// The block read (purr_client_key: its page whole where it's a page or more); false (and nothing kept) for one\n"
              "// outside the match's heaps. By the heap it's in and its offset there, as a list's chunks and a grid's are kept\n"
              "PURR_HELPER bool purr_client_reach_block(purr_client_hasher *hs, const uint32_t heap, const uint64_t block, const uint32_t bytes)\n{\n"
              "    const purr_heap *h = purr_client_heap(hs->heaps, heap);\n"
              "    const uint64_t place = block >> PURR_HEAP_PAGE_SHIFT;\n"
              "    if (!block || !h || place >= h->pages) {\n        hs->poisoned = true;\n        return false;\n    }\n"
              "    purr_client_reach_item(hs, (purr_client_item){purr_client_key(h, heap, block, bytes), 0, 0});\n    return true;\n}\n\n"
              "PURR_HELPER bool purr_client_reach(purr_client_hasher *hs, const purr_handle at)\n{\n"
              "    if (!at) return false;\n"
              "    if (purr_handle_world(at) != PURR_IN_MATCH) {\n        hs->poisoned = true;\n        return false;\n    }\n"
              "    return purr_client_reach_block(hs, purr_client_heap_of(at), purr_handle_offset(at), 0u);\n}\n\n");
    sb_put(o, "// A list's block and its chunks', which are in its block's heap (purr/list.h)\n");
    sb_put(o, "PURR_HELPER void purr_client_reach_list(purr_client_hasher *hs, const purr_list l)\n{\n"
              "    if (!purr_client_reach(hs, l.at)) return;\n"
              "    const uint32_t heap = purr_client_heap_of(l.at);\n"
              "    const purr_block *b = purr_heap_block(purr_client_heap(hs->heaps, heap), purr_handle_offset(l.at));\n"
              "    if (b->b == PURR_LIST_ASSET || !(b->b & PURR_LIST_CHUNKED)) return;\n"
              "    const uint32_t chunks = b->b & ~PURR_LIST_CHUNKED;\n"
              "    const uint64_t *at = (const uint64_t *)(const void *)(b + 1);\n"
              "    for (uint32_t i = 0; i < chunks; i++) (void)purr_client_reach_block(hs, heap, at[i], 1u << PURR_HEAP_PAGE_SHIFT);\n}\n\n");
    sb_put(o, "// The container at `at`'s hash, when every block and page it was read from is as it was\n");
    sb_put(o, "PURR_HELPER bool purr_client_memo_get(purr_client_hasher *hs, const uint64_t at, const uint32_t type, uint64_t *hash)\n{\n"
              "#ifdef PURR_CLIENT_MEMO_OFF // For tests: every hash made again\n    (void)hs; (void)at; (void)type; (void)hash;\n    return false;\n#endif\n"
              "    purr_client_memo *m = hs->memo;\n"
              "    if (hs->reading) { // The memo read and not written, as other threads read it too; nothing is kept\n"
              "        const purr_client_memo *shared = hs->shared;\n"
              "        if (!shared || !shared->room) return false;\n"
              "        const purr_client_memo_entry *e = &shared->slots[purr_client_memo_slot(shared, at, type)];\n"
              "        if (!e->at || e->broken) return false;\n"
              "        for (uint32_t i = 0; i < e->count; i++) {\n"
              "            if (!purr_client_item_holds(hs->heaps, &e->items[i])) return false;\n        }\n"
              "        *hash = e->hash;\n        return true;\n    }\n"
              "    purr_client_memo_entry *e;\n    uint32_t call;\n"
              "    if (hs->stage) { // A part of a check's rows: the part's entry (purr_client_stage)\n"
              "        e = purr_client_stage_entry(hs->stage, at, type, false, NULL);\n"
              "        if (!e) return false;\n        call = hs->stage->memo->call;\n"
              "    } else {\n"
              "        if (!m || !m->room) return false;\n"
              "        e = &m->slots[purr_client_memo_slot(m, at, type)];\n        call = m->call;\n    }\n"
              "    if (!e->at) return false;\n"
              "    if (!purr_client_memo_holds(e, hs->heaps)) return false;\n"
              "    if (e->used != call) {\n        e->used = call;\n        if (!hs->stage) m->kept++;\n    }\n"
              "    for (uint32_t i = 0; i < e->count; i++) purr_client_reach_item(hs, e->items[i]);\n"
              "    *hash = e->hash;\n    return true;\n}\n\n");
    sb_put(o, "static int purr_client_item_order(const void *a, const void *b)\n{\n"
              "    const uint64_t x = ((const purr_client_item *)a)->key, y = ((const purr_client_item *)b)->key;\n"
              "    return (x > y) - (x < y);\n}\n\n");
    sb_put(o, "// Keeps the container at `at`'s hash, with the blocks and pages read since `from`, which are left once each, their\n"
              "// hashes worked out (so a row that reads the container has them)\n");
    sb_put(o, "PURR_HELPER void purr_client_memo_put(purr_client_hasher *hs, const uint64_t at, const uint32_t type, const uint64_t hash, const uint32_t from)\n{\n"
              "    if (hs->reading) {\n        hs->reached = from;\n        return;\n    }\n"
              "    purr_client_item *r = hs->reach + from;\n    const uint32_t n = hs->reached - from;\n"
              "    if (n > 1u) qsort(r, n, sizeof *r, purr_client_item_order);\n"
              "    uint32_t unique = 0;\n"
              "    for (uint32_t i = 0; i < n; i++) {\n"
              "        if (unique && r[unique - 1u].key == r[i].key) {\n"
              "            if (!r[unique - 1u].page) r[unique - 1u] = r[i]; // (One a memo's entry had: its hashes)\n"
              "            continue;\n        }\n"
              "        r[unique++] = r[i];\n    }\n"
              "    hs->reached = from + unique;\n"
              "    bool broken = false;\n"
              "    for (uint32_t i = 0; i < unique; i++) {\n"
              "        // (A piece of a bigger page, whose own place isn't the page's: the entry never holds)\n"
              "        if (!r[i].page && !purr_client_item_fill(hs->heaps, &r[i])) {\n            r[i].page = r[i].block = 0;\n            broken = true;\n        }\n    }\n"
              "    purr_client_memo *m = hs->memo;\n"
              "    purr_client_memo_entry *e;\n    uint32_t call;\n"
              "    if (hs->stage) { // A part of a check's rows: into the part's entry, the put noted (purr_client_stage)\n"
              "        purr_client_stage_note(hs->stage, at, type);\n"
              "        e = purr_client_stage_entry(hs->stage, at, type, true, NULL);\n        call = hs->stage->memo->call;\n"
              "    } else {\n"
              "        if (!m) return;\n"
              "        if ((m->count + 1u) * 2u > m->room) purr_client_memo_rehash(m, m->room ? m->room * 2u : 128u, NULL);\n"
              "        e = &m->slots[purr_client_memo_slot(m, at, type)];\n"
              "        if (!e->at) {\n            e->at = at;\n            e->type = type;\n            m->count++;\n        }\n"
              "        call = m->call;\n    }\n"
              "    if (e->room < unique) {\n"
              "        free(e->items);\n        e->items = malloc((size_t)unique * sizeof *e->items);\n"
              "        if (!e->items) purr_out_of_memory();\n        e->room = unique;\n    }\n"
              "    if (unique) memcpy(e->items, r, (size_t)unique * sizeof *r);\n"
              "    e->count = unique;\n    e->hash = hash;\n    e->broken = broken;\n"
              "    if (e->used != call) {\n        e->used = call;\n        if (!hs->stage) m->kept++;\n    }\n}\n\n");
    // A container too big for one chunk of its list (purr/list.h) hashes as a tree of its chunks, so a change costs the
    // chunks it's in. What it hashes to is a function of its value alone, as ever, and another function than a small
    // container's: a map or a set is the sum of its live entries' hashes (each its order, key and value: the orders say
    // the order, so the sum says the map, wherever its entries are stored); a list is the hashes of its elements a
    // chunk's worth at a time (PURR_LIST_CHUNK over an element's size: by its count, not by how it's stored). Which one
    // a container takes goes by its count alone (gen_client_hv), never by how its list is stored: a player's machine
    // stores a map's live entries alone, the server its dead ones among them.
    sb_put(o, "// The elements of `size` bytes a chunk of a list holds (purr/list.h); one, for an element bigger than a chunk\n"
              "PURR_HELPER uint32_t purr_client_chunk_holds(const size_t size)\n{\n"
              "    return size && size <= PURR_LIST_CHUNK ? PURR_LIST_CHUNK / (uint32_t)size : 1u;\n}\n\n");
    sb_put(o, "// What each chunk of the big container at `l` came to, as the memo keeps it (`chunks` of them, nothing kept of one\n"
              "// never read): NULL where nothing's kept (no memo), or its list isn't in that many chunks in the match's heaps.\n"
              "// The memo's entry is made where there's none; it holds nothing until purr_client_memo_put\n"
              "PURR_HELPER purr_client_sum *purr_client_memo_sums(purr_client_hasher *hs, const purr_list l, const uint32_t type, const uint32_t chunks)\n{\n"
              "#ifdef PURR_CLIENT_MEMO_OFF // For tests: every hash made again\n    (void)hs; (void)l; (void)type; (void)chunks;\n    return NULL;\n#else\n"
              "    purr_client_memo *m = hs->memo;\n"
              "    if ((!m && !hs->stage) || !l.at || purr_handle_world(l.at) != PURR_IN_MATCH) return NULL;\n"
              "    const purr_heap *h = purr_client_heap(hs->heaps, purr_client_heap_of(l.at));\n"
              "    if (!h || purr_handle_offset(l.at) >> PURR_HEAP_PAGE_SHIFT >= h->pages) return NULL;\n"
              "    const purr_block *b = purr_heap_block(h, purr_handle_offset(l.at));\n"
              "    if (b->b == PURR_LIST_ASSET || !(b->b & PURR_LIST_CHUNKED) || (b->b & ~PURR_LIST_CHUNKED) < chunks) return NULL;\n"
              "    purr_client_memo_entry *e;\n"
              "    if (hs->stage) { // A part of a check's rows: the part's entry, made as the memo's would be (purr_client_stage)\n"
              "        purr_client_stage_note(hs->stage, l.at, type);\n"
              "        bool made;\n        e = purr_client_stage_entry(hs->stage, l.at, type, true, &made);\n"
              "        if (made) e->broken = true;\n"
              "    } else {\n"
              "        if ((m->count + 1u) * 2u > m->room) purr_client_memo_rehash(m, m->room ? m->room * 2u : 128u, NULL);\n"
              "        e = &m->slots[purr_client_memo_slot(m, l.at, type)];\n"
              "        if (!e->at) {\n            e->at = l.at;\n            e->type = type;\n            e->broken = true;\n            m->count++;\n        }\n    }\n"
              "    if (e->sum_room < chunks) {\n"
              "        e->sums = realloc(e->sums, (size_t)chunks * sizeof *e->sums);\n"
              "        if (!e->sums) purr_out_of_memory();\n"
              "        memset(e->sums + e->sum_room, 0, (size_t)(chunks - e->sum_room) * sizeof *e->sums);\n"
              "        e->sum_room = chunks;\n    }\n"
              "    return e->sums;\n#endif\n}\n\n"
              "// Whether chunk `c` of the list `l` (in chunks: purr_client_memo_sums) is as it was when `s` was kept of it: its\n"
              "// page hashing as it did, with `count` elements read of it (a list that lost its last element has the bytes it\n"
              "// had). Where it isn't, `s` is the chunk as it is now, for its `sum` to be worked out again\n"
              "PURR_HELPER bool purr_client_sum_kept(purr_client_hasher *hs, purr_client_sum *s, const purr_list l, const uint32_t c, const uint32_t count)\n{\n"
              "    purr_heap *h = purr_client_heap(hs->heaps, purr_client_heap_of(l.at));\n"
              "    const purr_block *b = purr_heap_block(h, purr_handle_offset(l.at));\n"
              "    const uint64_t chunk = ((const uint64_t *)(const void *)(b + 1))[c];\n"
              "    const purr_page *page = chunk >> PURR_HEAP_PAGE_SHIFT < h->pages ? h->page[chunk >> PURR_HEAP_PAGE_SHIFT] : NULL;\n"
              "    if (!page) { // (Never so: a list's chunks are its heap's)\n        s->count = 0;\n        return false;\n    }\n"
              "    const uint64_t hash = purr_client_page_hash(h, page);\n"
              "    if (s->count == count && s->page == hash) {\n        PURR_CLIENT_COUNT(21);\n        return true;\n    }\n"
              "    PURR_CLIENT_COUNT(20);\n"
              "    s->page = hash;\n    s->count = count;\n    return false;\n}\n\n");
    sb_put(o, "// A container's hash: from the memo when nothing it was read from changed, else made from\n");
    sb_put(o, "// its bytes, written from `mark` on, which make way for it\n");
    sb_put(o, "PURR_HELPER void purr_client_hv_end(purr_client_hasher *hs, const uint64_t at, const uint32_t type, const bool keep,\n"
              "                                    const uint32_t mark, const uint32_t from, const uint32_t floor, const bool poisoned)\n{\n"
              "    if (hs->out.overflow) purr_out_of_memory();\n"
              "    const uint64_t hash = purr_hash(hs->out.data + mark, hs->out.size - mark);\n"
              "    hs->out.size = mark;\n"
              "    if (keep && !hs->poisoned) purr_client_memo_put(hs, at, type, hash, from);\n"
              "    hs->poisoned |= poisoned;\n    hs->floor = floor;\n"
              "    purr_client_write(&hs->out, &hash, sizeof hash);\n}\n\n");
}

// A value of `t` at `place` (a pointer expression) into the hasher `hs`: by its tree hash if it holds
// anything in the heap, else its codec's bytes
static void gen_client_hv_call(gen *g, const client_codec *codec, const type t, const char *place, const char *indent)
{
    sb *o = &g->c;
    const int id = client_codec_id(codec, t);
    if (client_codec_heapy(g->prog, t)) sb_printf(o, "%spurr_client_hv%d(hs, %s, depth + 1u);\n", indent, id, place);
    else sb_printf(o, "%spurr_client_put%d(&hs->out, %s, depth + 1u);\n", indent, id, place);
}

// What a container's purr_client_hv starts with: its hash kept, when it's big enough to keep
static void gen_client_hv_begin(gen *g, const int id, const char *handle, const char *keep)
{
    sb_printf(&g->c, "    const bool keep = %s && purr_handle_world(%s) == PURR_IN_MATCH && (%s);\n"
                     "    uint64_t kept;\n"
                     "    if (keep && purr_client_memo_get(hs, %s, %du, &kept)) {\n"
                     "        purr_client_write(&hs->out, &kept, sizeof kept);\n        return;\n    }\n"
                     "    if (keep) PURR_CLIENT_COUNT(10);\n    PURR_CLIENT_FROM(began);\n"
                     "    const uint32_t mark = hs->out.size, from = hs->reached, floor = hs->floor;\n"
                     "    const bool poisoned = hs->poisoned;\n    hs->poisoned = false;\n    hs->floor = from;\n",
              handle, handle, keep, handle, id);
}

static void gen_client_hv(gen *g, const client_codec *codec, const int id)
{
    const type t = codec->items[id];
    const char *ct = elem_ctype(t);
    sb *o = &g->c;
    sb_printf(o, "PURR_HELPER void purr_client_hv%d(purr_client_hasher *hs, const %s *v, uint32_t depth)\n{\n", id, ct);
    sb_put(o, "    if (depth > 256u) { fputs(\"purr: visibility value nesting exceeds 256; split recursive data across entities\\n\", stderr); abort(); }\n");
    if (t.kind == TY_STRING) {
        sb_put(o, "    (void)purr_client_reach(hs, v->at);\n");
        sb_printf(o, "    purr_client_put%d(&hs->out, v, depth);\n", id);
    } else if (t.kind == TY_RECORD && t.decl->array_of) {
        sb_printf(o, "    for (uint32_t i = 0; i < %du; i++) {\n", t.decl->array_length);
        gen_client_hv_call(g, codec, (type){TY_RECORD, t.decl->array_of}, "&v->at[i]", "        ");
        sb_put(o, "    }\n");
    } else if (t.kind == TY_STRUCT || t.kind == TY_COMPONENT || t.kind == TY_SINGLETON || t.kind == TY_INPUT || t.kind == TY_EVENT || t.kind == TY_RECORD) {
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            // [Native] fields aren't a recipient's (client_natives): a projection has them 0
            if (f->typed || recipient_private_field(g->prog, t.decl, f)
                || ((t.kind == TY_SINGLETON || t.kind == TY_COMPONENT) && f->native)) continue;
            char place[256];
            snprintf(place, sizeof place, "&v->%s", field_cname(f));
            gen_client_hv_call(g, codec, f->type, place, "    ");
        }
    } else if (t.kind == TY_ARRAY) {
        sb_printf(o, "    for (uint32_t i = 0; i < %du; i++) {\n", t.decl->array_length);
        gen_client_hv_call(g, codec, t.decl->fields.items[0].type, "&v->at[i]", "        ");
        sb_put(o, "    }\n");
    } else if (t.kind == TY_LIST) {
        const type et = t.decl->fields.items[0].type;
        sb_put(o, "    const uint32_t count = (uint32_t)purr_list_count(*v);\n");
        char keep[128];
        snprintf(keep, sizeof keep, "(uint64_t)count * sizeof(%s) >= 256u", elem_ctype(et));
        gen_client_hv_begin(g, id, "v->at", keep);
        // A list whose elements are more than one chunk holds is the hashes of its elements a chunk's worth at a time
        // (purr_client_sum, above), each kept where the elements hold nothing in the heap; what a chunk's worth is goes
        // by the element's size, not by how the list is stored (a pack's is one run)
        char place[256];
        snprintf(place, sizeof place, "(const %s *)purr_list_cached_at(&cache, *v, (int32_t)i, sizeof(%s))", elem_ctype(et), elem_ctype(et));
        sb_printf(o, "    purr_client_reach_list(hs, *v);\n"
                     "    purr_write_varint(&hs->out, count);\n"
                     "    purr_list_cache cache = {0};\n"
                     "    if ((uint64_t)count * sizeof(%s) > PURR_LIST_CHUNK) {\n"
                     "        const uint32_t per = purr_client_chunk_holds(sizeof(%s)), base = hs->out.size;\n"
                     "        purr_client_sum *const sums = %s && sizeof(%s) <= PURR_LIST_CHUNK ? purr_client_memo_sums(hs, *v, %du, (count + per - 1u) / per) : NULL;\n"
                     "        uint64_t tree = PURR_HASH_START;\n"
                     "        for (uint32_t c = 0, lo = 0; lo < count; c++, lo += per) {\n"
                     "            const uint32_t hi = count - lo < per ? count : lo + per;\n"
                     "            uint64_t part;\n"
                     "            if (sums && purr_client_sum_kept(hs, &sums[c], *v, c, hi - lo)) part = sums[c].sum;\n"
                     "            else {\n",
                  elem_ctype(et), elem_ctype(et), client_codec_heapy(g->prog, et) ? "false" : "keep", elem_ctype(et), id);
        if (client_codec_raw(g->prog, et)) {
            // (Its bytes are its codec's: hashed where they are when the chunk's worth is one run, as a list in chunks has it)
            sb_printf(o, "                const %s *run = purr_list_cached_at(&cache, *v, (int32_t)lo, sizeof *run);\n"
                         "                if (cache.at == v->at && cache.at && lo - cache.first < cache.count && cache.first + cache.count - lo >= hi - lo)\n"
                         "                    part = purr_hash(run, (size_t)(hi - lo) * sizeof *run);\n"
                         "                else {\n"
                         "                    for (uint32_t i = lo; i < hi; i++) purr_client_write(&hs->out, %s, (uint32_t)sizeof *run);\n"
                         "                    if (hs->out.overflow) purr_out_of_memory();\n"
                         "                    part = purr_hash(hs->out.data + base, hs->out.size - base);\n"
                         "                    hs->out.size = base;\n                }\n", elem_ctype(et), place);
        } else {
            sb_put(o, "                for (uint32_t i = lo; i < hi; i++) {\n");
            gen_client_hv_call(g, codec, et, place, "                    ");
            sb_put(o, "                }\n"
                      "                if (hs->out.overflow) purr_out_of_memory();\n"
                      "                part = purr_hash(hs->out.data + base, hs->out.size - base);\n"
                      "                hs->out.size = base;\n");
        }
        sb_put(o, "                if (sums) sums[c].sum = part;\n            }\n"
                  "            tree = purr_hash_more(tree, &part, sizeof part);\n        }\n"
                  "        purr_write_u8(&hs->out, 2u); // (Its chunks' hashes, not its elements' bytes)\n"
                  "        purr_write_u64(&hs->out, purr_hash_end(tree));\n"
                  "    } else ");
        if (client_codec_raw(g->prog, et)) {
            sb_printf(o, "for (uint32_t i = 0; i < count;) {\n"
                         "        const %s *element = purr_list_cached_at(&cache, *v, (int32_t)i, sizeof *element);\n"
                         "        uint32_t n = cache.at == v->at && cache.at && i - cache.first < cache.count ? cache.first + cache.count - i : 1u;\n"
                         "        if (n > count - i) n = count - i;\n"
                         "        if (n > (1u << 30) / sizeof *element) n = (uint32_t)((1u << 30) / sizeof *element);\n", elem_ctype(et));
            gen_client_write_raw(o, et, "&hs->out", "element", "(uint32_t)(n * sizeof *element)", "        ");
            sb_put(o, "        i += n;\n    }\n");
        } else {
            sb_put(o, "for (uint32_t i = 0; i < count; i++) {\n");
            gen_client_hv_call(g, codec, et, place, "        ");
            sb_put(o, "    }\n");
        }
        sb_printf(o, "    purr_client_hv_end(hs, v->at, %du, keep, mark, from, floor, poisoned);\n    if (keep) PURR_CLIENT_TO(12, began);\n", id);
    } else if (t.kind == TY_MAP || t.kind == TY_SET) {
        const int map = t.decl->index;
        char keep[128];
        snprintf(keep, sizeof keep, "(uint64_t)v->live * sizeof(purr_map%d_entry) >= 256u", map);
        // Its count and its last order are the map's own, not its pages': outside what's kept by its pages (a
        // player's machine makes a map again with its live entries alone, and the same pages can then go with
        // another last order)
        sb_put(o, "    purr_write_varint(&hs->out, v->live);\n"
                  "    purr_write_u64(&hs->out, (uint64_t)v->last_order);\n");
        gen_client_hv_begin(g, id, "v->entries.at", keep);
        // A map whose live entries are more than one chunk of its list holds is the sum of their hashes (purr_client_sum,
        // above): each chunk's part is kept where its entries hold nothing in the heap, so they are what their bytes are
        const bool plain = !client_codec_heapy(g->prog, t.decl->fields.items[0].type)
            && (t.kind == TY_SET || !client_codec_heapy(g->prog, t.decl->fields.items[1].type));
        sb_printf(o, "    purr_client_reach_list(hs, v->entries);\n    purr_client_reach_list(hs, v->index);\n"
                     "    if ((uint64_t)v->live * sizeof(purr_map%d_entry) > PURR_LIST_CHUNK) {\n"
                     "        const uint32_t entries = (uint32_t)purr_map_entries(*v), per = purr_client_chunk_holds(sizeof(purr_map%d_entry));\n"
                     "        purr_client_sum *const sums = %s && sizeof(purr_map%d_entry) <= PURR_LIST_CHUNK\n"
                     "            ? purr_client_memo_sums(hs, v->entries, %du, (entries + per - 1u) / per) : NULL;\n"
                     "        purr_list_cache cache = {0};\n        uint64_t sum = 0;\n"
                     "        for (uint32_t c = 0, lo = 0; lo < entries; c++, lo += per) {\n"
                     "            const uint32_t hi = entries - lo < per ? entries : lo + per;\n"
                     "            if (sums && purr_client_sum_kept(hs, &sums[c], v->entries, c, hi - lo)) {\n"
                     "                sum += sums[c].sum;\n                continue;\n            }\n"
                     "            uint64_t part = 0;\n"
                     "            for (uint32_t i = lo; i < hi; i++) {\n"
                     "                const purr_map%d_entry *entry = purr_list_cached_at(&cache, v->entries, (int32_t)i, sizeof *entry);\n"
                     "                if (!purr_map_live(entry)) continue;\n"
                     "                purr_write_u64(&hs->out, (uint64_t)entry->purr_order);\n",
                  map, map, plain ? "keep" : "false", map, id, map);
        gen_client_hv_call(g, codec, t.decl->fields.items[0].type, "&entry->key", "                ");
        if (t.kind == TY_MAP) gen_client_hv_call(g, codec, t.decl->fields.items[1].type, "&entry->value", "                ");
        sb_put(o, "                if (hs->out.overflow) purr_out_of_memory();\n"
                  "                part += purr_client_mix(purr_hash(hs->out.data + mark, hs->out.size - mark));\n"
                  "                hs->out.size = mark;\n            }\n"
                  "            if (sums) sums[c].sum = part;\n"
                  "            sum += part;\n        }\n"
                  "        purr_write_u8(&hs->out, 1u); // (Its entries' sum, not their bytes)\n"
                  "        purr_write_u64(&hs->out, sum);\n"
                  "    } else {\n"
                  "        int64_t order = 0;\n        int32_t next = 0;\n        int32_t i;\n");
        sb_printf(o, "        while ((i = purr_map_next(*v, &purr_map%d_kind, &order, &next)) >= 0) {\n", map);
        sb_printf(o, "            const purr_map%d_entry *entry = purr_map_entry(*v, i, &purr_map%d_kind);\n", map, map);
        sb_put(o, "            purr_write_u64(&hs->out, (uint64_t)order);\n");
        gen_client_hv_call(g, codec, t.decl->fields.items[0].type, "&entry->key", "            ");
        if (t.kind == TY_MAP) gen_client_hv_call(g, codec, t.decl->fields.items[1].type, "&entry->value", "            ");
        sb_put(o, "        }\n    }\n");
        sb_printf(o, "    purr_client_hv_end(hs, v->entries.at, %du, keep, mark, from, floor, poisoned);\n    if (keep) PURR_CLIENT_TO(11, began);\n", id);
    } else if (t.kind == TY_GRID) {
        const type cell = t.decl->fields.items[0].type;
        sb_put(o, "    const purr_grid_dir *dir = purr_grid_dir_of(*v);\n");
        gen_client_hv_begin(g, id, "v->at", "dir && dir->records");
        sb_put(o, "    if (keep) PURR_CLIENT_COUNT(9);\n");
        sb_put(o, "    (void)purr_client_reach(hs, v->at);\n"
                  "    int32_t size[3] = {0};\n    purr_grid_size(*v, size);\n"
                  "    purr_write_bytes(&hs->out, size, sizeof size);\n"
                  "    purr_write_varint(&hs->out, dir ? dir->records : 0u);\n"
                  "    if (dir) {\n"
                  "        if ((uint64_t)dir->records * sizeof(purr_grid_record) > SIZE_MAX) purr_out_of_memory();\n"
                  "        purr_grid_record *records = malloc((size_t)dir->records * sizeof *records);\n"
                  "        if (!records && dir->records) purr_out_of_memory();\n"
                  "        if (dir->records) memcpy(records, purr_grid_records(dir), (size_t)dir->records * sizeof *records);\n"
                  "        if (dir->records > 1u) qsort(records, dir->records, sizeof *records, purr_client_grid_compare);\n"
                  "        for (uint32_t i = 0; i < dir->records; i++) {\n"
                  "            // (Its chunks are in its directory's heap: purr/grid.h. A chunk's header is cells, so its size is said)\n");
        sb_printf(o, "            if (purr_handle_world(v->at) == PURR_IN_MATCH)\n"
                     "                (void)purr_client_reach_block(hs, purr_client_heap_of(v->at), records[i].block, purr_grid_chunk_bytes(&%s));\n",
                  grid_shape_name(t.decl));
        sb_put(o, "            purr_write_bytes(&hs->out, records[i].chunk, sizeof records[i].chunk);\n");
        sb_put(o, "            const uint8_t *cells = purr_grid_chunk_at(purr_heap_read(purr_handle_where(v->at)), records[i].block);\n");
        if (client_codec_raw(g->prog, cell)) {
            // (Cells whose bytes are their codec's go as they are, a chunk at once: the bytes a cell at a time made)
            sb bytes = {0};
            sb_printf(&bytes, "(uint32_t)(purr_grid_chunk_bytes(&%s) / sizeof(%s) * sizeof(%s))", grid_shape_name(t.decl), elem_ctype(cell),
                      elem_ctype(cell));
            gen_client_write_raw(o, cell, "&hs->out", "cells", bytes.data, "            ");
        } else {
            sb_printf(o, "            for (uint32_t k = 0; k < purr_grid_chunk_bytes(&%s) / sizeof(%s); k++) {\n",
                      grid_shape_name(t.decl), elem_ctype(cell));
            char place[256];
            snprintf(place, sizeof place, "(const %s *)(const void *)(cells + (size_t)k * sizeof(%s))", elem_ctype(cell), elem_ctype(cell));
            gen_client_hv_call(g, codec, cell, place, "                ");
            sb_put(o, "            }\n");
        }
        sb_put(o, "        }\n        free(records);\n    }\n");
        sb_printf(o, "    purr_client_hv_end(hs, v->at, %du, keep, mark, from, floor, poisoned);\n    if (keep) PURR_CLIENT_TO(10, began);\n", id);
    }
    sb_put(o, "}\n\n");
}

// The tree hashes of the codec's types that hold anything in the heap
static void gen_client_hvs(gen *g, const client_codec *codec)
{
    sb *o = &g->c;
    gen_client_hash_helpers(g);
    for (int i = 0; i < codec->count; i++) {
        if (!client_codec_heapy(g->prog, codec->items[i])) continue;
        sb_printf(o, "PURR_HELPER void purr_client_hv%d(purr_client_hasher *, const %s *, uint32_t);\n", i, elem_ctype(codec->items[i]));
    }
    sb_put(o, "\n");
    for (int i = 0; i < codec->count; i++) {
        if (client_codec_heapy(g->prog, codec->items[i])) gen_client_hv(g, codec, i);
    }
}

// Whether the game's projection hashes go by trees (purr_client_hv<id>): singletons holding anything in the heap
// go in as their tree hashes, kept while nothing they were read from changed, and so do entities' components, so
// a chunk's grid is hashed again only when one of its pages changed.
static bool client_hash_heapy(const gen *g)
{
    const program *prog = g->prog;
    if (objects_keyed(prog)) return true; // (What they have goes by who has it, gen_client_objects_hashes)
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (client_singleton(prog, d) && !(d->builtin && str_eq_c(d->name, "purr_command_state"))
            && client_codec_heapy(prog, (type){TY_SINGLETON, (decl *)d})) return true;
    }
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        for (int c = 0; c < prog->components.count; c++) {
            if (arch_stores(g, a, c) && client_codec_heapy(prog, (type){TY_COMPONENT, prog->components.items[c]})) return true;
        }
    }
    return false;
}

// Whether a raw type (client_codec_raw) can be hashed directly from memory without invoking purr_client_put
// (no task handle noting). NaNs are folded identically by purr_hash_inline.
static bool client_codec_raw_hashable(const program *prog, const type t)
{
    if (!client_codec_raw(prog, t)) return false;
    if (t.kind == TY_ARRAY) return client_codec_raw_hashable(prog, t.decl->fields.items[0].type);
    if (t.kind == TY_STRUCT) {
        if (t.decl->task_handle) return false;
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            if (f->typed || recipient_private_field(prog, t.decl, f)) continue;
            if (!client_codec_raw_hashable(prog, f->type)) return false;
        }
    }
    return true;
}

// Whether a type may contain floating-point values whose NaNs need canonical folding when hashed.
static bool client_type_has_float(const program *prog, const type t)
{
    switch (t.kind) {
    case TY_BOOL: case TY_BYTE: case TY_CHAR: case TY_INT: case TY_LONG:
    case TY_INT2: case TY_INT3: case TY_INT4:
    case TY_ENTITY: case TY_LOCAL_ENTITY: case TY_PLAYER: case TY_ENUM: return false;
    case TY_ARRAY: return client_type_has_float(prog, t.decl->fields.items[0].type);
    case TY_STRUCT: case TY_COMPONENT: case TY_INPUT:
        if (t.decl->is_shared) return false; // (Its key: what it has is hashed in its store)
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            if (f->typed || f->native || recipient_private_field(prog, t.decl, f)) continue;
            if (client_type_has_float(prog, f->type)) return true;
        }
        return false;
    default: return true;
    }
}

// Whether a component's codec bytes are its exact in-memory bytes (no padding, private, native, or typed fields).
static bool client_codec_raw_comp(const program *prog, const decl *d)
{
    if (!d || d->task_handle || !d->fields.count) return false;
    int64_t bytes = 0;
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (f->typed || f->native || recipient_private_field(prog, d, f) || !client_codec_raw_hashable(prog, f->type)) return false;
        bytes += type_layout(f->type).size;
    }
    return bytes > 0 && bytes == decl_layout(d).size && bytes < LAYOUT_MOST;
}

// An entity's hash is the sum of a term for what says which entity it is and a term for each component it has (0
// for one it hasn't), so what it hashes to for a recipient denied some of its components is that sum less their
// terms, and a term can be kept while its component's lanes are as they were (client_spans_codegen.inc). Generated
// for archetype `a`: purr_client_entity_id<a>, purr_client_term<a>_<c> for each component it stores (a component
// holding anything in the heap, in a game whose hashes go by trees, takes the hasher and reaches its pages), and
// purr_client_entity_hash<a>, the sum, with the terms of the components that can be denied in `terms`.
// (`loc` is where the entity is, which a walk over rows knows: nothing of it is looked up by its handle but its snaps)
static void gen_client_entity_parts(gen *g, const client_codec *codec, const int a, const bool heapy, const int *deniable, const int n)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const bool has_scene = arch_scene_column(g, a);
    sb_printf(o, "PURR_HELPER uint64_t purr_client_entity_id_of%d(const purr_entity e, const uint32_t snaps%s)\n{\n",
              a, has_scene ? ", const purr_entity scene" : "");
    if (heapy) {
        sb_printf(o, "    uint8_t buf[%u];\n    const uint32_t arch = %du;\n"
                     "    memcpy(buf, &arch, 4u);\n    memcpy(buf + 4, &e.birth, 8u);\n    memcpy(buf + 12, &e.lineage, 8u);\n"
                     "    memcpy(buf + 20, &snaps, 4u);\n",
                  has_scene ? 40u : 24u, (unsigned)a);
        if (has_scene) sb_put(o, "    memcpy(buf + 24, &scene, 16u);\n");
        sb_printf(o, "    return purr_hash_inline(buf, %uu);\n}\n\n", has_scene ? 40u : 24u);
    } else if (has_scene) {
        sb_printf(o, "    const uint64_t has_s = (scene.birth | scene.lineage) != 0 ? 1ull : 0ull;\n"
                     "    uint64_t h = purr_hash_add_word(PURR_HASH_START ^ (has_s << 63), ((uint64_t)%du << 32) | snaps);\n"
                     "    h = purr_hash_add_word(h, e.birth);\n    h = purr_hash_add_word(h, e.lineage);\n"
                     "    if (has_s) {\n        h = purr_hash_add_word(h, scene.birth);\n        h = purr_hash_add_word(h, scene.lineage);\n    }\n"
                     "    return purr_hash_finish(h);\n}\n\n", (unsigned)a);
    } else {
        sb_printf(o, "    uint64_t h = purr_hash_add_word(PURR_HASH_START, ((uint64_t)%du << 32) | snaps);\n"
                     "    h = purr_hash_add_word(h, e.birth);\n    h = purr_hash_add_word(h, e.lineage);\n"
                     "    return purr_hash_finish(h);\n}\n\n", (unsigned)a);
    }
    sb_printf(o, "PURR_HELPER uint64_t purr_client_entity_id%d(const purr_world *w, const purr_entity e, const purr_location loc, purr_writer *out)\n{\n"
                 "    (void)loc;\n    (void)out;\n    const uint32_t snaps = w->entities.correction_marks ? purr_entity_snaps(&w->entities, e) : 0u;\n", a);
    if (has_scene) {
        sb_printf(o, "    const purr_entity scene = *%s;\n    return purr_client_entity_id_of%d(e, snaps, scene);\n}\n\n",
                  arch_cell(g, "w", a, 1, "purr_entity", "loc.row", false), a);
    } else sb_printf(o, "    return purr_client_entity_id_of%d(e, snaps);\n}\n\n", a);
    for (int c = 0; c < prog->components.count; c++) {
        if (!arch_stores(g, a, c)) continue;
        const decl *d = prog->components.items[c];
        const type ct = (type){TY_COMPONENT, (decl *)d};
        const bool comp_heapy = client_codec_heapy(prog, ct);
        const bool tree = heapy && comp_heapy;
        const uint64_t fixed = comp_heapy ? UINT64_MAX : client_codec_minbytes(prog, ct);
        const bool has_float = client_type_has_float(prog, ct);
        sb_printf(o, "PURR_HELPER uint64_t purr_client_term%d_%d(const purr_world *w, const purr_entity e, const purr_location loc, const bool present, %s)\n{\n"
                     "    (void)e;\n    if (!present) return 0;\n",
                  a, c, tree ? "purr_client_hasher *hs" : "purr_writer *out");
        if (!tree && fixed == 0) {
            sb_put(o, "    (void)w;\n    (void)loc;\n    (void)out;\n");
            if (heapy) sb_printf(o, "    return purr_client_mix(purr_hash_inline(NULL, 0u) + 0x9e3779b97f4a7c15ull * %du);\n}\n\n", (unsigned)c + 1u);
            else sb_printf(o, "    return purr_hash_finish(purr_hash_add_word(PURR_HASH_START ^ (0x9e3779b97f4a7c15ull * %du), 0ull));\n}\n\n", (unsigned)c + 1u);
            continue;
        }
        if (!tree && client_codec_raw_comp(prog, d)) {
            sb_printf(o, "    (void)out;\n    _Static_assert(sizeof(%s) == %d, \"raw component hash matches codec bytes\");\n"
                         "    %s value;\n    memset(&value, 0, sizeof value);\n    (void)purr_load_%s_at(w, loc, &value);\n",
                      type_cname(d), decl_layout(d).size, type_cname(d), type_cname(d));
            if (heapy) {
                sb_printf(o, "    return purr_client_mix(purr_hash_inline(&value, sizeof value) + 0x9e3779b97f4a7c15ull * %du);\n}\n\n", (unsigned)c + 1u);
            } else {
                sb_printf(o, "    return purr_hash_inline_seeded(PURR_HASH_START ^ (0x9e3779b97f4a7c15ull * %du), &value, sizeof value, %s);\n}\n\n",
                          (unsigned)c + 1u, has_float ? "true" : "false");
            }
            continue;
        }
        if (!tree && fixed <= 256u) {
            sb_printf(o, "    (void)out;\n    uint8_t buf[%u];\n    purr_writer local = {buf, %uu, 0, false, false};\n"
                         "    %s value;\n    memset(&value, 0, sizeof value);\n    (void)purr_load_%s_at(w, loc, &value);\n",
                      (unsigned)fixed, (unsigned)fixed, type_cname(d), type_cname(d));
            for (int f = 0; f < d->fields.count; f++) {
                const field *fd = &d->fields.items[f];
                if (fd->native) sb_printf(o, "    memset(&value.%s, 0, sizeof value.%s);\n", field_cname(fd), field_cname(fd));
            }
            sb_printf(o, "    purr_client_put%d(&local, &value, 0);\n    if (local.overflow) purr_out_of_memory();\n",
                      client_codec_id(codec, ct));
            if (heapy) {
                sb_printf(o, "    return purr_client_mix(purr_hash_inline(buf, local.size) + 0x9e3779b97f4a7c15ull * %du);\n}\n\n", (unsigned)c + 1u);
            } else {
                sb_printf(o, "    return purr_hash_inline_seeded(PURR_HASH_START ^ (0x9e3779b97f4a7c15ull * %du), buf, local.size, %s);\n}\n\n",
                          (unsigned)c + 1u, has_float ? "true" : "false");
            }
            continue;
        }
        if (tree) sb_put(o, "    purr_writer *out = &hs->out;\n");
        sb_printf(o, "    out->size = 0;\n    %s value;\n    memset(&value, 0, sizeof value);\n    (void)purr_load_%s_at(w, loc, &value);\n",
                  type_cname(d), type_cname(d));
        for (int f = 0; f < d->fields.count; f++) { // [Native] fields aren't a recipient's (client_natives)
            const field *fd = &d->fields.items[f];
            if (fd->native) sb_printf(o, "    memset(&value.%s, 0, sizeof value.%s);\n", field_cname(fd), field_cname(fd));
        }
        if (tree) sb_printf(o, "    purr_client_hv%d(hs, &value, 1u);\n", client_codec_id(codec, ct));
        else sb_printf(o, "    purr_client_put%d(out, &value, 0);\n", client_codec_id(codec, ct));
        sb_printf(o, "    if (out->overflow) purr_out_of_memory();\n"
                     "    return purr_client_mix(purr_hash(out->data, out->size) + 0x9e3779b97f4a7c15ull * %du);\n}\n\n", (unsigned)c + 1u);
    }
    sb_printf(o, "PURR_HELPER uint64_t purr_client_entity_hash%d(const purr_world *w, const purr_entity e, const purr_location loc,\n"
                 "                                              const uint64_t mask, %s, uint64_t *terms)\n{\n",
              a, heapy ? "purr_client_hasher *hs" : "purr_writer *out");
    if (heapy) sb_put(o, "    purr_writer *out = &hs->out;\n    hs->reached = 0;\n    hs->floor = 0;\n    hs->poisoned = false;\n");
    sb_printf(o, "    (void)mask;\n    (void)terms;\n    uint64_t sum = purr_client_entity_id%d(w, e, loc, out);\n", a);
    for (int c = 0; c < prog->components.count; c++) {
        if (!arch_stores(g, a, c)) continue;
        const decl *d = prog->components.items[c];
        const bool tree = heapy && client_codec_heapy(prog, (type){TY_COMPONENT, (decl *)d});
        int k = -1;
        for (int i = 0; i < n; i++) if (deniable[i] == c) k = i;
        sb_printf(o, "    {\n        const uint64_t term = purr_client_term%d_%d(w, e, loc, ", a, c);
        if (k >= 0) sb_printf(o, "((mask >> %d) & 1u) != 0", k);
        else if (comp_sparse(g, c)) sb_printf(o, "%s != 0", presence_cell(g, "w", a, c, "loc.row", false));
        else sb_put(o, "true");
        sb_printf(o, ", %s);\n        sum += term;\n", tree ? "hs" : "out");
        if (k >= 0) sb_printf(o, "        terms[%d] = term;\n", k);
        sb_put(o, "    }\n");
    }
    sb_put(o, "    return sum;\n}\n\n");
}

// Hoists column pointers for a chunk's narrow raw components and sparse presence columns,
// and emits the inline term expression for each component of archetype `a` in a non-heapy game.
static void gen_client_hash_arch_plain_hoist(gen *g, const int a, const bool need_owner)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const char *table = arch_name(g, a), *columns = arch_columns(g, a);
    for (int c = 0; c < prog->components.count; c++) {
        if (!arch_stores(g, a, c)) continue;
        const decl *d = prog->components.items[c];
        if (comp_sparse(g, c)) {
            sb_printf(o, "                const uint8_t *const pres_%d = purr_table_column(&w->%s, %s, chunk, %du);\n",
                      c, table, columns, (unsigned)arch_presence(g, a, c));
        }
        const bool want = client_codec_raw_comp(prog, d) || (need_owner && !comp_sparse(g, c) && c == prog->owner->index);
        if (want && comp_lanes(d) > 0 && comp_lanes(d) < LANES_LOOPED) {
            const int from = arch_column(g, a, c), lanes = comp_lanes(d);
            sb_printf(o, "                const uint8_t *const lanes_%d[%d] = {", c, lanes);
            for (int k = 0; k < lanes; k++) {
                sb_printf(o, "%spurr_table_column(&w->%s, %s, chunk, %du)", k ? ", " : "", table, columns, (unsigned)(from + k));
            }
            sb_put(o, "};\n");
        }
    }
}

static void gen_client_hash_arch_plain_terms(gen *g, const int a, const int *deniable, const int n, const bool save_terms)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    for (int c = 0; c < prog->components.count; c++) {
        if (!arch_stores(g, a, c)) continue;
        const decl *d = prog->components.items[c];
        const type ct = (type){TY_COMPONENT, (decl *)d};
        const uint64_t fixed = client_codec_minbytes(prog, ct);
        const bool has_float = client_type_has_float(prog, ct);
        int k = -1;
        for (int i = 0; i < n; i++) if (deniable[i] == c) k = i;
        char present[64];
        if (comp_sparse(g, c)) snprintf(present, sizeof present, "pres_%d[r] != 0", c);
        else snprintf(present, sizeof present, "true");
        sb_put(o, "                    {\n");
        if (fixed == 0) {
            sb_printf(o, "                        const uint64_t term = (%s) ? purr_hash_finish(purr_hash_add_word(PURR_HASH_START ^ (0x9e3779b97f4a7c15ull * %du), 0ull)) : 0u;\n",
                      present, (unsigned)c + 1u);
        } else if (client_codec_raw_comp(prog, d) && comp_lanes(d) > 0 && comp_lanes(d) < LANES_LOOPED
                   && (comp_width(d) == 4 || comp_width(d) == 8) && comp_lanes(d) * comp_width(d) == decl_layout(d).size) {
            sb_printf(o, "                        const uint64_t term = (%s) ? purr_hash_lanes%d(PURR_HASH_START ^ (0x9e3779b97f4a7c15ull * %du), lanes_%d, r, %du, %s) : 0u;\n",
                      present, comp_width(d), (unsigned)c + 1u, c, (unsigned)comp_lanes(d), has_float ? "true" : "false");
        } else if (client_codec_raw_comp(prog, d) && comp_lanes(d) > 0 && comp_lanes(d) < LANES_LOOPED) {
            sb_printf(o, "                        uint64_t term = 0;\n                        if (%s) {\n"
                         "                            %s val;\n                            purr_lanes_gather(lanes_%d, r, %du, %du, &val);\n"
                         "                            term = purr_hash_inline_seeded(PURR_HASH_START ^ (0x9e3779b97f4a7c15ull * %du), &val, sizeof val, %s);\n                        }\n",
                      present, type_cname(d), c, (unsigned)comp_lanes(d), (unsigned)comp_width(d), (unsigned)c + 1u, has_float ? "true" : "false");
        } else {
            sb_printf(o, "                        const uint64_t term = purr_client_term%d_%d(w, e, (purr_location){%du, row}, %s, &scratch);\n",
                      a, c, (unsigned)a, present);
        }
        sb_put(o, "                        sum += term;\n");
        if (save_terms && k >= 0) sb_printf(o, "                        terms[%d] = term;\n", k);
        sb_put(o, "                    }\n");
    }
}

// Single-pass chunk walk for archetype `a` in a non-heapy game: hashes each visible row inline and routes it
// directly into `all_sum`/`all_seen` or `sums` without per-row heap allocations.
static void gen_client_hash_arch_plain(gen *g, const int a, const int *deniable, const int n)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const char *table = arch_name(g, a), *columns = arch_columns(g, a);
    const bool has_scene = arch_scene_column(g, a);
    const bool has_vis = arch_stores(g, a, prog->visibility->index);
    const int groups_map = prog->visibility_state->fields.items[1].type.decl->index;
    const input_rows of = prog->input ? client_input_rows(g, a) : (input_rows){0};
    const bool owned = prog->input && arch_stores(g, a, prog->owner->index);
    const bool sees = prog->input && input_told_by_sight(prog);
    const bool all_in = sees && owned;
    const bool does_input = prog->input && (of.takes || of.whole || mask_any(of.uses) || all_in);

    sb_printf(o, "    if (w->%s.count) {\n"
                 "        if (client) {\n"
                 "            if (valid_asked) for (uint32_t chunk = 0; chunk < w->%s.chunks; chunk++) {\n"
                 "                const uint32_t first = chunk << (%s)->shift, here = purr_table_rows(&w->%s, (%s)->shift, chunk);\n"
                 "                const purr_entity *const entities = purr_table_column(&w->%s, %s, chunk, 0u);\n",
              table, table, columns, table, columns, table, columns);
    if (has_scene) sb_printf(o, "                const purr_entity *const scenes = purr_table_column(&w->%s, %s, chunk, 1u);\n", table, columns);
    gen_client_hash_arch_plain_hoist(g, a, false);
    sb_put(o, "                uint32_t slot_hint = 0;\n"
              "                for (uint32_t r = 0; r < here; r++) {\n"
              "                    const purr_entity e = entities[r];\n"
              "                    if (purr_row_gone(&e)) continue;\n"
              "                    const uint32_t row = first + r;\n                    (void)row;\n");
    if (has_scene) {
        sb_put(o, "                    const purr_entity scene = scenes[r];\n"
                  "                    if (!purr_entity_is_null(scene) && !purr_entity_equal(scene, e)) {\n"
                  "                        if (!purr_entity_equal(scene, walk.scene)) {\n"
                  "                            Visibility root = {0};\n                            walk.scene = scene;\n"
                  "                            const bool rooted = purr_load_Visibility(w, scene, &root);\n"
                  "                            walk.scene_group = rooted ? root.group.id : 0;\n"
                  "                            walk.audience = rooted && root.group.id < 0 ? (Audience){0} : PURR_AUDIENCE_ALL;\n"
                  "                        }\n                        if (walk.scene_group < 0) continue;\n                    }\n");
    }
    if (has_vis) {
        sb_printf(o, "                    {\n                        Visibility vis = {0};\n"
                     "                        if (purr_load_Visibility_at(w, (purr_location){%du, row}, &vis) && vis.group.id < 0) continue;\n                    }\n",
                  (unsigned)a);
    }
    sb_printf(o, "                    const uint32_t snaps = has_snaps ? purr_entity_snaps_hinted(&w->entities, e, &slot_hint) : 0u;\n"
                 "                    uint64_t sum = purr_client_entity_id_of%d(e, snaps%s);\n",
              a, has_scene ? ", scene" : "");
    gen_client_hash_arch_plain_terms(g, a, deniable, n, false);
    sb_put(o, "                    all_sum += purr_client_mix(sum);\n                    all_seen++;\n                }\n            }\n"
              "        } else {\n");
    sb_printf(o, "            if (%svalid_asked) for (uint32_t chunk = 0; chunk < w->%s.chunks; chunk++) {\n"
                 "                const uint32_t first = chunk << (%s)->shift, here = purr_table_rows(&w->%s, (%s)->shift, chunk);\n"
                 "                const purr_entity *const entities = purr_table_column(&w->%s, %s, chunk, 0u);\n",
              does_input ? "true || " : "", table, columns, table, columns, table, columns);
    if (has_scene) sb_printf(o, "                const purr_entity *const scenes = purr_table_column(&w->%s, %s, chunk, 1u);\n", table, columns);
    gen_client_hash_arch_plain_hoist(g, a, does_input && owned);
    sb_put(o, "                uint32_t slot_hint = 0;\n"
              "                for (uint32_t r = 0; r < here; r++) {\n"
              "                    const purr_entity e = entities[r];\n"
              "                    if (purr_row_gone(&e)) continue;\n"
              "                    const uint32_t row = first + r;\n                    (void)row;\n"
              "                    Audience base = PURR_AUDIENCE_ALL;\n");
    if (has_scene) {
        sb_put(o, "                    const purr_entity scene = scenes[r];\n"
                  "                    if (!purr_entity_is_null(scene) && !purr_entity_equal(scene, e)) {\n"
                  "                        if (!purr_entity_equal(scene, walk.scene)) {\n"
                  "                            Visibility root = {0};\n                            walk.scene = scene;\n"
                  "                            const bool rooted = purr_load_Visibility(w, scene, &root);\n"
                  "                            walk.scene_group = rooted ? root.group.id : 0;\n"
                  "                            walk.audience = rooted\n"
                  "                                ? purr_audience_intersect(PURR_AUDIENCE_ALL, purr_visibility_group_audience(w, root.group)) : PURR_AUDIENCE_ALL;\n"
                  "                        }\n                        base = walk.audience;\n                    }\n");
    }
    if (has_vis) {
        sb_printf(o, "                    Visibility policy = {0};\n"
                     "                    const bool has_policy = purr_load_Visibility_at(w, (purr_location){%du, row}, &policy);\n"
                     "                    if (has_policy && policy.group.id) {\n"
                     "                        base = purr_audience_intersect(base, policy.group.id > 0\n"
                     "                            ? purr_map%d_cget(&walk.groups, w->purr_visibility_state.groups, policy.group.id) : (Audience){0});\n"
                     "                    }\n",
                  (unsigned)a, groups_map);
    }
    if (n > 0 && has_vis) {
        sb_printf(o, "                    uint64_t mask = 0;\n                    Audience denied[%d];\n", n);
        for (int k = 0; k < n; k++) {
            if (comp_sparse(g, deniable[k])) sb_printf(o, "                    if (pres_%d[r]) mask |= 1ull << %d;\n", deniable[k], k);
            else sb_printf(o, "                    mask |= 1ull << %d;\n", k);
        }
        sb_put(o, "                    const bool has_overrides = has_policy && policy.overrides.live != 0;\n"
                  "                    if (has_overrides) {\n");
        for (int k = 0; k < n; k++) {
            sb_printf(o, "                        denied[%d] = ((mask >> %d) & 1u) ? purr_visibility_denied_at(w, &policy, true, base, %du) : PURR_AUDIENCE_ALL;\n",
                      k, k, (unsigned)deniable[k]);
        }
        sb_put(o, "                    }\n");
    }
    if (does_input) {
        sb_put(o, "                    {\n");
        if (owned) {
            const decl *od = prog->owner;
            if (!comp_sparse(g, od->index) && comp_lanes(od) > 0 && comp_lanes(od) < LANES_LOOPED) {
                sb_printf(o, "                        %s owner;\n                        purr_lanes_gather(lanes_%d, r, %du, %du, &owner);\n",
                          type_cname(od), od->index, (unsigned)comp_lanes(od), (unsigned)comp_width(od));
            } else {
                sb_printf(o, "                        %s owner;\n                        memset(&owner, 0, sizeof owner);\n"
                             "                        (void)purr_load_%s_at(w, (purr_location){%du, row}, &owner);\n",
                          type_cname(od), type_cname(od), (unsigned)a);
            }
            sb_put(o, "                        const int32_t owner_index = purr_player_index(owner.player);\n"
                      "                        const uint32_t slot = owner_index >= 0 && (uint32_t)owner_index < PURR_GAME_PLAYERS ? (uint32_t)owner_index : PURR_GAME_PLAYERS;\n");
        } else sb_put(o, "                        const uint32_t slot = PURR_GAME_PLAYERS;\n");
        if (of.took) sb_printf(o, "                        if (%s) slot_found[slot] = true;\n", of.took);
        else if (of.takes) sb_put(o, "                        slot_found[slot] = true;\n");
        sb_put(o, "                        if (purr_audience_any(slot_audience[slot])) {\n");
        if (all_in) sb_put(o, "                            slot_seen[slot] = purr_audience_unite(slot_seen[slot], base);\n");
        if (of.whole) {
            if (of.held) sb_printf(o, "                            if (%s) slot_audience[slot] = purr_audience_intersect(slot_audience[slot], base);\n", of.held);
            else sb_put(o, "                            slot_audience[slot] = purr_audience_intersect(slot_audience[slot], base);\n");
        }
        for (int k = 0; k < n; k++) {
            if (!mask_has(of.uses, deniable[k])) continue;
            if (has_vis) {
                sb_printf(o, "                            if ((mask >> %d) & 1u) slot_audience[slot] = purr_audience_intersect(slot_audience[slot], has_overrides ? denied[%d] : base);\n",
                          k, k);
            } else if (comp_sparse(g, deniable[k])) {
                sb_printf(o, "                            if (pres_%d[r]) slot_audience[slot] = purr_audience_intersect(slot_audience[slot], base);\n", deniable[k]);
            } else {
                sb_put(o, "                            slot_audience[slot] = purr_audience_intersect(slot_audience[slot], base);\n");
            }
        }
        sb_put(o, "                        }\n                    }\n");
    }
    sb_put(o, "                    const Audience reach = purr_audience_intersect(base, asked_mask);\n"
              "                    if (!purr_audience_any(reach)) continue;\n");
    if (n > 0 && has_vis) sb_printf(o, "                    uint64_t terms[%d];\n", n);
    sb_printf(o, "                    const uint32_t snaps = has_snaps ? purr_entity_snaps_hinted(&w->entities, e, &slot_hint) : 0u;\n"
                 "                    uint64_t sum = purr_client_entity_id_of%d(e, snaps%s);\n",
              a, has_scene ? ", scene" : "");
    gen_client_hash_arch_plain_terms(g, a, deniable, n, n > 0 && has_vis);
    sb_put(o, "                    bool all_full = purr_audience_equal(reach, asked_mask);\n");
    if (n > 0 && has_vis) {
        sb_put(o, "                    if (all_full && has_overrides) {\n");
        for (int k = 0; k < n; k++) {
            sb_printf(o, "                        if (((mask >> %d) & 1u) && !purr_audience_covers(denied[%d], reach)) all_full = false;\n", k, k);
        }
        sb_put(o, "                    }\n");
    }
    sb_put(o, "                    if (all_full) {\n                        all_sum += purr_client_mix(sum);\n                        all_seen++;\n                    } else {\n"
              "                        uint32_t words[sizeof(Audience) / sizeof(uint32_t)];\n                        memcpy(words, &reach, sizeof words);\n"
              "                        for (uint32_t word = 0; word < sizeof words / sizeof words[0]; word++) {\n"
              "                            for (uint32_t bits = words[word]; bits; bits &= bits - 1u) {\n"
              "                                const uint32_t p = word * 32u + (uint32_t)__builtin_ctz(bits);\n"
              "                                if (p >= PURR_GAME_PLAYERS || asked[p] < 0) continue;\n"
              "                                const uint32_t i = (uint32_t)asked[p];\n                                const purr_player_id recipient = recipients[i];\n                                (void)recipient;\n"
              "                                uint64_t h = sum;\n");
    if (n > 0 && has_vis) {
        sb_put(o, "                                if (has_overrides) {\n");
        for (int k = 0; k < n; k++) {
            sb_printf(o, "                                    if (((mask >> %d) & 1u) && !purr_audience_contains(denied[%d], recipient)) h -= terms[%d];\n", k, k, k);
        }
        sb_put(o, "                                }\n");
    }
    sb_put(o, "                                sums[i * 2u] += purr_client_mix(h);\n                                sums[i * 2u + 1u]++;\n"
              "                            }\n                        }\n                    }\n                }\n            }\n        }\n    }\n");
}

// Every recipient's projection hash at once (purr_game.client_hashes), and one
// recipient's as the same sum. What's alike for every recipient is worked out
// once: the singletons, each input slot, and each entity, both its audiences
// and what it hashes to with everything it has. A recipient's hash adds up the
// entities it may have, as their hashes are with the components it may have,
// and its inputs, as permitted. The sum doesn't depend on where rows are, which
// a client's tables, missing hidden rows, needn't agree with the server's on.
// Games with transform hierarchies hash their projection's bytes, as each
// recipient's cut links differ.
static void gen_client_hashes(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    client_codec codec = g->value_codec;
    int *deniable = malloc(((size_t)prog->components.count + 1u) * sizeof *deniable);
    if (!deniable) abort();
    sb_put(o, "PURR_HELPER uint64_t purr_client_mix(uint64_t h)\n{\n"
              "    h ^= h >> 33;\n    h *= 0xff51afd7ed558ccdull;\n    h ^= h >> 33;\n    h *= 0xc4ceb9fe1a85ec53ull;\n"
              "    h ^= h >> 33;\n    return h;\n}\n\n");
    const bool heapy = client_hash_heapy(g);
    const bool small_players = prog->audience->fields.count <= 8;
    if (heapy) gen_client_hvs(g, &codec);
    if (heapy) gen_client_span_helpers(g);
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        const int n = client_deniable(g, a, deniable);
        if (n > 64) {
            diag_error_rule(prog->components.items[deniable[0]]->at, "at most 64 components can have their own visibility");
            break;
        }
        gen_client_entity_parts(g, &codec, a, heapy, deniable, n);
    }
    if (heapy) {
        // The rows' part a table chunk's pieces at a time, which a check reads in parts on the pool (client_spans_codegen.inc)
        int *parts = malloc(((size_t)prog->components.count + 1u) * sizeof *parts);
        if (!parts) abort();
        gen_client_rows_parts(g, deniable, parts);
        free(parts);
    }

    gen_client_give(g);
    // (`again`: nothing kept is used or left: every row read, for PURR_CLIENT_SPANS_CHECK)
    sb_put(o, "static void purr_client_hashes_work(const void *world, const purr_player_id *recipients, const uint32_t count, uint64_t *out,\n"
              "                                    const uint64_t *world_hash, const bool again)\n{\n"
              "    (void)world_hash;\n    (void)again;\n"
              "    const purr_world *w = world;\n    purr_text_use((purr_heaps *)&w->heap, NULL);\n"
              "    const bool client = w->purr_visibility_state.client != 0;\n");
    gen_client_values_by(g, o, "w", "PURR_VALUE_NONE", "    ");
    sb_put(o, "    purr_writer scratch = {.grows = true};\n"
              "    // The singletons, alike for every recipient but the commands, which are each one's own\n");
    const decl *commands = NULL;
    const uint32_t max_players = prog->max_players ? prog->max_players : PURR_PLAYERS_DEFAULT;
    uint64_t singletons_fixed = 4u + 8u + 8u + (uint64_t)max_players * 8u;
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (!client_singleton(prog, d)) continue;
        if (d->builtin && str_eq_c(d->name, "purr_command_state")) {
            commands = d;
            continue;
        }
        if (!heapy) singletons_fixed += client_codec_minbytes(prog, (type){TY_SINGLETON, (decl *)d});
    }
    const bool shared_on_stack = !heapy && singletons_fixed <= 1024u;
    if (heapy) {
        // A player's machine hashes a different world each tick, the one it confirmed, of the worlds it keeps: they
        // share their pages, and a kept hash goes by its pages alone, so they share one memo, the player's
        sb_put(o, "    const void *memo_of = client ? (const void *)(uintptr_t)(uint32_t)w->purr_visibility_state.client : world;\n"
                  "    purr_client_hasher hasher = {.out = {.grows = true}, .heaps = (purr_heaps *)(uintptr_t)&w->heap, .memo = again ? NULL : purr_client_memo_for(memo_of)};\n"
                  "    purr_client_hasher *hs = &hasher;\n    const uint32_t depth = 0;\n"
                  "    // What the rows came to last time, with the world's memo: its own, or nothing kept where it has none\n"
                  "    struct purr_client_kept *own = NULL, *kept = again || !hs->memo ? NULL : hs->memo->rows;\n"
                  "    if (!kept && !again && hs->memo) kept = hs->memo->rows = calloc(1, sizeof *kept);\n"
                  "    if (!kept) kept = own = calloc(1, sizeof *kept);\n"
                  "    if (!kept) purr_out_of_memory();\n"
                  "    hs->out.data = kept->scratch_out_data;\n    hs->out.capacity = kept->scratch_out_cap;\n"
                  "    hs->reach = kept->scratch_reach;\n    hs->reach_room = kept->scratch_reach_room;\n"
                  "#ifdef PURR_CLIENT_COUNTS\n    purr_client_counting = !client && !again;\n    PURR_CLIENT_COUNT(0);\n    PURR_CLIENT_MARK(-1);\n#endif\n"
                  "    purr_write_u32(&hs->out, 0x33564954u);\n    purr_write_u64(&hs->out, w->purr_identity_clock);\n    for (uint32_t i = 0; i < PURR_GAME_PLAYERS; i++) purr_write_u64(&hs->out, w->purr_lifecycle_occurrences[i]);\n    purr_write_u64(&hs->out, w->purr_main_occurrence);\n");
    } else if (shared_on_stack) {
        sb_printf(o, "    uint8_t shared_buf[%u];\n    purr_writer shared_w = {shared_buf, %uu, 0, false, false};\n"
                     "    purr_write_u32(&shared_w, 0x32564954u);\n    purr_write_u64(&shared_w, w->purr_identity_clock);\n"
                     "    for (uint32_t i = 0; i < PURR_GAME_PLAYERS; i++) purr_write_u64(&shared_w, w->purr_lifecycle_occurrences[i]);\n"
                     "    purr_write_u64(&shared_w, w->purr_main_occurrence);\n",
                  (unsigned)singletons_fixed, (unsigned)singletons_fixed);
    } else {
        sb_put(o, "    purr_write_u32(&scratch, 0x32564954u);\n    purr_write_u64(&scratch, w->purr_identity_clock);\n    for (uint32_t i = 0; i < PURR_GAME_PLAYERS; i++) purr_write_u64(&scratch, w->purr_lifecycle_occurrences[i]);\n    purr_write_u64(&scratch, w->purr_main_occurrence);\n");
    }
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (!client_singleton(prog, d) || d == commands) continue;
        char place[256];
        snprintf(place, sizeof place, "&w->%s", type_cname(d));
        // (depth + 1u, as the codecs' fields are: 1). A tree hash leaves [Native] fields out (gen_client_hv)
        if (heapy) gen_client_hv_call(g, &codec, (type){TY_SINGLETON, (decl *)d}, place, "    ");
        else gen_client_put_singleton(g, &codec, d, shared_on_stack ? "&shared_w" : "&scratch");
    }
    if (heapy) {
        sb_put(o, "    if (hs->out.overflow) purr_out_of_memory();\n"
                  "    const uint64_t shared = purr_hash(hs->out.data, hs->out.size);\n    PURR_CLIENT_MARK(0);\n");
    } else if (shared_on_stack) {
        sb_put(o, "    if (shared_w.overflow) purr_out_of_memory();\n    const uint64_t shared = purr_hash_inline(shared_buf, shared_w.size);\n");
    } else {
        sb_put(o, "    if (scratch.overflow) purr_out_of_memory();\n"
                  "    const uint64_t shared = purr_hash(scratch.data, scratch.size);\n");
    }
    sb_put(o, "    for (uint32_t i = 0; i < count; i++) out[i] = purr_client_mix(shared + 0x9e3779b97f4a7c15ull * ((uint64_t)recipients[i].id + 1u));\n");
    if (commands) {
        sb_put(o, "    for (uint32_t i = 0; i < count; i++) {\n        const purr_player_id recipient = recipients[i];\n"
                  "        scratch.size = 0;\n");
        sb_printf(o, "        %s permitted_commands = {0};\n", type_cname(commands));
        for (int k = 0; k < commands->fields.count; k++) {
            const field *f = &commands->fields.items[k];
            uint32_t player = 0;
            int start = 0;
            while (start < f->name.len && (f->name.ptr[start] < '0' || f->name.ptr[start] > '9')) start++;
            for (; start < f->name.len && f->name.ptr[start] >= '0' && f->name.ptr[start] <= '9'; start++)
                player = player * 10u + (uint32_t)(f->name.ptr[start] - '0');
            sb_printf(o, "        if (recipient.id == %uu) permitted_commands.%s = w->%s.%s;\n", player + 1u, field_cname(f),
                      type_cname(commands), field_cname(f));
        }
        sb_printf(o, "        purr_client_put%d(&scratch, &permitted_commands, 0);\n", client_codec_id(&codec, (type){TY_SINGLETON, (decl *)commands}));
        sb_put(o, "        if (scratch.overflow) purr_out_of_memory();\n"
                  "        out[i] = purr_client_mix(out[i] ^ purr_hash(scratch.data, scratch.size));\n    }\n");
    }
    // Where each requested player sits in `recipients` (its first place), and the bitmask of requested players
    sb_put(o, "    uint64_t sums_stack[512];\n"
              "    uint64_t *const sums = count <= 256u ? sums_stack : calloc(count, 2u * sizeof *sums);\n"
              "    if (!sums) purr_out_of_memory();\n"
              "    if (count <= 256u && count) memset(sums, 0, (size_t)count * 2u * sizeof *sums);\n");
    if (small_players) {
        sb_put(o, "    int32_t asked[PURR_GAME_PLAYERS];\n");
    } else {
        sb_put(o, "    int32_t *const asked = malloc(PURR_GAME_PLAYERS * sizeof *asked);\n    if (!asked) purr_out_of_memory();\n");
    }
    sb_put(o, "    for (uint32_t p = 0; p < PURR_GAME_PLAYERS; p++) asked[p] = -1;\n"
              "    Audience asked_mask = {0};\n    uint32_t valid_asked = 0;\n"
              "    for (uint32_t i = 0; i < count; i++) {\n        const int32_t p = purr_player_index(recipients[i]);\n"
              "        if (p >= 0 && (uint32_t)p < PURR_GAME_PLAYERS && asked[p] < 0) {\n"
              "            asked[p] = (int32_t)i;\n            purr_audience_add(&asked_mask, recipients[i]);\n            valid_asked++;\n        }\n    }\n"
              "    (void)asked_mask;\n    (void)valid_asked;\n"
              "    uint64_t all_sum = 0, all_seen = 0;\n");
    if (prog->input) {
        if (small_players) {
            sb_put(o, "    Audience slot_audience[PURR_GAME_PLAYERS + 1u];\n    bool slot_found[PURR_GAME_PLAYERS + 1u];\n"
                      "    uint64_t slot_hash[PURR_GAME_PLAYERS + 1u];\n");
            if (input_told_by_sight(prog)) sb_put(o, "    Audience slot_seen[PURR_GAME_PLAYERS + 1u];\n");
        } else {
            sb_put(o, "    // On the heap: an audience of the most players a game takes is 8 KiB\n"
                      "    Audience *slot_audience = malloc((PURR_GAME_PLAYERS + 1u) * sizeof *slot_audience);\n"
                      "    bool *slot_found = malloc(PURR_GAME_PLAYERS + 1u);\n"
                      "    uint64_t *slot_hash = malloc((PURR_GAME_PLAYERS + 1u) * sizeof *slot_hash);\n"
                      "    if (!slot_audience || !slot_found || !slot_hash) purr_out_of_memory();\n");
            if (input_told_by_sight(prog)) {
                sb_put(o, "    Audience *slot_seen = malloc((PURR_GAME_PLAYERS + 1u) * sizeof *slot_seen);\n    if (!slot_seen) purr_out_of_memory();\n");
            }
        }
        sb_put(o, "    if (!client) {\n        for (uint32_t slot = 0; slot <= PURR_GAME_PLAYERS; slot++) {\n"
                  "            slot_audience[slot] = PURR_AUDIENCE_ALL;\n            slot_found[slot] = false;\n        }\n");
        sb_printf(o, "        slot_found[PURR_GAME_PLAYERS] = %s;\n", server_input_found(prog));
        if (input_told_by_sight(prog)) {
            sb_put(o, "        memset(slot_seen, 0, (PURR_GAME_PLAYERS + 1u) * sizeof *slot_seen);\n"
                      "        slot_seen[PURR_GAME_PLAYERS] = PURR_AUDIENCE_ALL;\n");
        }
        sb_put(o, "    }\n");
    }
    if (heapy) {
        int *parts = malloc(((size_t)prog->components.count + 1u) * sizeof *parts);
        if (!parts) abort();
        gen_client_hash_rows(g, deniable, parts);
        free(parts);
        // (In parts, each piece was routed as its audiences were worked out: purr_client_parts_seen)
        sb_put(o, "    if (!parted && !client && !kept->route_sums) {\n"
                  "        kept->route_sums = calloc(PURR_GAME_PLAYERS, 2u * sizeof *kept->route_sums);\n"
                  "        kept->route_touched = malloc(PURR_GAME_PLAYERS * sizeof *kept->route_touched);\n"
                  "        if (!kept->route_sums || !kept->route_touched) purr_out_of_memory();\n    }\n");
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (arch_local(g, a)) continue;
            const char *table = arch_name(g, a);
            sb_printf(o, "    for (uint32_t chunk = 0; chunk < w->%s.chunks; chunk++) {\n"
                         "        const uint32_t pieces = purr_client_span_pieces(&kept%d->spans[chunk], purr_table_rows(&w->%s, (%s)->shift, chunk));\n"
                         "        if (!parted) purr_client_route_chunk%d(w, kept, client, any_hidden, chunk, 0u, pieces, kept->route_sums, kept->route_touched);\n"
                         "        for (uint32_t p = 0; p < pieces; p++) {\n"
                         "            const purr_client_piece *piece = &kept%d->spans[chunk].pieces[p];\n"
                         "            all_sum += piece->route_all_sum;\n"
                         "            all_seen += piece->route_all_seen;\n"
                         "            for (uint32_t j = 0; j < piece->route_count; j++) {\n"
                         "                const int32_t i = asked[piece->route_players[j]];\n"
                         "                if (i < 0) continue;\n"
                         "                sums[(uint32_t)i * 2u] += piece->route_sums[j * 2u];\n"
                         "                sums[(uint32_t)i * 2u + 1u] += piece->route_sums[j * 2u + 1u];\n"
                         "            }\n        }\n    }\n",
                      table, a, table, arch_columns(g, a), a, a);
        }
        sb_put(o, "    if (parted) purr_client_parts_end(&split);\n");
        gen_client_objects_hashes(g, deniable);
    } else {
        sb_put(o, "    const bool has_snaps = w->entities.correction_marks != 0;\n    (void)has_snaps;\n"
                  "    purr_visibility_walk walk = {0};\n    purr_map_view_none(&walk.groups);\n    (void)walk;\n");
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (arch_local(g, a)) continue;
            const int n = client_deniable(g, a, deniable);
            gen_client_hash_arch_plain(g, a, deniable, n);
        }
    }
    if (prog->input) {
        const type it = (type){TY_INPUT, prog->input};
        const int input = client_codec_id(&codec, it);
        const bool input_heapy = client_codec_heapy(prog, it);
        const bool input_raw = !heapy && !input_heapy && client_codec_raw_comp(prog, prog->input);
        const bool input_float = client_type_has_float(prog, it);
        const uint64_t input_fixed = input_heapy ? UINT64_MAX : client_codec_minbytes(prog, it);
        const bool input_stack = !input_heapy && !input_raw && (heapy ? input_fixed <= 128u : input_fixed <= 256u);
        const bool sees = input_told_by_sight(prog);
        sb_printf(o, "    const %s none_in = ", type_cname(prog->input));
        gen_value(g, o, prog->input, NULL, 0);
        sb_put(o, ";\n    uint64_t none_one = 0, none_hash;\n    (void)none_one;\n");
        if (heapy) {
            if (input_stack) {
                sb_printf(o, "    {\n        uint8_t ibuf[%u];\n        purr_writer iw = {ibuf, %uu, 0, false, false};\n"
                             "        purr_client_put%d(&iw, &none_in, 0);\n        purr_client_put%d(&iw, &none_in, 0);\n"
                             "        if (iw.overflow) purr_out_of_memory();\n"
                             "        none_hash = purr_hash_inline(ibuf, iw.size);\n    }\n",
                          (unsigned)(input_fixed ? input_fixed * 2u : 1u), (unsigned)(input_fixed ? input_fixed * 2u : 1u), input, input);
            } else {
                sb_printf(o, "    {\n        scratch.size = 0;\n"
                             "        purr_client_put%d(&scratch, &none_in, 0);\n        purr_client_put%d(&scratch, &none_in, 0);\n"
                             "        if (scratch.overflow) purr_out_of_memory();\n        none_hash = purr_hash(scratch.data, scratch.size);\n    }\n",
                          input, input);
            }
        } else {
            if (input_raw) {
                sb_printf(o, "    _Static_assert(sizeof(%s) == %d, \"raw input hash matches codec bytes\");\n"
                             "    none_one = purr_hash_inline_seeded(PURR_HASH_START, &none_in, sizeof none_in, %s);\n",
                          type_cname(prog->input), decl_layout(prog->input).size, input_float ? "true" : "false");
            } else if (input_stack) {
                sb_printf(o, "    {\n        uint8_t ibuf[%u];\n        purr_writer iw = {ibuf, %uu, 0, false, false};\n"
                             "        purr_client_put%d(&iw, &none_in, 0);\n        if (iw.overflow) purr_out_of_memory();\n"
                             "        none_one = purr_hash_inline_seeded(PURR_HASH_START, ibuf, iw.size, %s);\n    }\n",
                          (unsigned)(input_fixed ? input_fixed : 1u), (unsigned)(input_fixed ? input_fixed : 1u), input, input_float ? "true" : "false");
            } else {
                sb_printf(o, "    {\n        scratch.size = 0;\n"
                             "        purr_client_put%d(&scratch, &none_in, 0);\n"
                             "        if (scratch.overflow) purr_out_of_memory();\n        none_one = purr_hash(scratch.data, scratch.size);\n    }\n",
                          input);
            }
            sb_put(o, "    none_hash = purr_hash_finish(purr_hash_add_word(purr_hash_add_word(PURR_HASH_START, none_one), none_one));\n");
        }
        // Hash each slot's input once (reusing none_one or the prior slot's hash when identical),
        // then fold the shared input sums in O(slots) instead of O(recipients * slots)
        sb_put(o, "    uint64_t rec_inputs_stack[256];\n"
                  "    uint64_t *const rec_inputs = count <= 256u ? rec_inputs_stack : calloc(count, sizeof *rec_inputs);\n"
                  "    if (!rec_inputs) purr_out_of_memory();\n"
                  "    if (count <= 256u && count) memset(rec_inputs, 0, (size_t)count * sizeof *rec_inputs);\n");
        if (small_players) {
            sb_put(o, "    uint64_t slot_one[PURR_GAME_PLAYERS + 1u], slot_nt[PURR_GAME_PLAYERS + 1u], slot_vt[PURR_GAME_PLAYERS + 1u];\n"
                      "    Audience slot_who[PURR_GAME_PLAYERS + 1u];\n    (void)slot_one;\n");
        } else {
            sb_put(o, "    uint64_t *const slot_one = malloc((PURR_GAME_PLAYERS + 1u) * sizeof *slot_one);\n"
                      "    uint64_t *const slot_nt = malloc((PURR_GAME_PLAYERS + 1u) * sizeof *slot_nt);\n"
                      "    uint64_t *const slot_vt = malloc((PURR_GAME_PLAYERS + 1u) * sizeof *slot_vt);\n"
                      "    Audience *const slot_who = malloc((PURR_GAME_PLAYERS + 1u) * sizeof *slot_who);\n"
                      "    if (!slot_one || !slot_nt || !slot_vt || !slot_who) purr_out_of_memory();\n");
        }
        sb_put(o, "    uint64_t base_inputs = 0, none_inputs = 0, all_val_inputs = 0;\n"
                  "    for (uint32_t slot = 0; slot <= PURR_GAME_PLAYERS; slot++) {\n"
                  "        if (memcmp(&w->inputs[slot], &none_in, sizeof none_in) == 0) { slot_one[slot] = none_one; slot_hash[slot] = none_hash; }\n"
                  "        else if (slot > 0u && memcmp(&w->inputs[slot], &w->inputs[slot - 1u], sizeof none_in) == 0) { slot_one[slot] = slot_one[slot - 1u]; slot_hash[slot] = slot_hash[slot - 1u]; }\n"
                  "        else {\n");
        if (heapy) {
            if (input_stack) {
                sb_printf(o, "            uint8_t ibuf[%u];\n            purr_writer iw = {ibuf, %uu, 0, false, false};\n"
                             "            purr_client_put%d(&iw, &w->inputs[slot], 0);\n            purr_client_put%d(&iw, &w->inputs[slot], 0);\n"
                             "            if (iw.overflow) purr_out_of_memory();\n"
                             "            slot_one[slot] = 0;\n            slot_hash[slot] = purr_hash_inline(ibuf, iw.size);\n",
                          (unsigned)(input_fixed ? input_fixed * 2u : 1u), (unsigned)(input_fixed ? input_fixed * 2u : 1u), input, input);
            } else {
                sb_printf(o, "            scratch.size = 0;\n"
                             "            purr_client_put%d(&scratch, &w->inputs[slot], 0);\n            purr_client_put%d(&scratch, &w->inputs[slot], 0);\n"
                             "            if (scratch.overflow) purr_out_of_memory();\n"
                             "            slot_one[slot] = 0;\n            slot_hash[slot] = purr_hash(scratch.data, scratch.size);\n",
                          input, input);
            }
        } else if (input_raw) {
            sb_printf(o, "            const uint64_t one = purr_hash_inline_seeded(PURR_HASH_START, &w->inputs[slot], sizeof none_in, %s);\n"
                         "            slot_one[slot] = one;\n"
                         "            slot_hash[slot] = purr_hash_finish(purr_hash_add_word(purr_hash_add_word(PURR_HASH_START, one), one));\n",
                      input_float ? "true" : "false");
        } else if (input_stack) {
            sb_printf(o, "            uint8_t ibuf[%u];\n            purr_writer iw = {ibuf, %uu, 0, false, false};\n"
                         "            purr_client_put%d(&iw, &w->inputs[slot], 0);\n            if (iw.overflow) purr_out_of_memory();\n"
                         "            const uint64_t one = purr_hash_inline_seeded(PURR_HASH_START, ibuf, iw.size, %s);\n"
                         "            slot_one[slot] = one;\n"
                         "            slot_hash[slot] = purr_hash_finish(purr_hash_add_word(purr_hash_add_word(PURR_HASH_START, one), one));\n",
                      (unsigned)(input_fixed ? input_fixed : 1u), (unsigned)(input_fixed ? input_fixed : 1u), input, input_float ? "true" : "false");
        } else {
            sb_printf(o, "            scratch.size = 0;\n"
                         "            purr_client_put%d(&scratch, &w->inputs[slot], 0);\n"
                         "            if (scratch.overflow) purr_out_of_memory();\n"
                         "            const uint64_t one = purr_hash(scratch.data, scratch.size);\n"
                         "            slot_one[slot] = one;\n"
                         "            slot_hash[slot] = purr_hash_finish(purr_hash_add_word(purr_hash_add_word(PURR_HASH_START, one), one));\n",
                      input);
        }
        sb_printf(o, "        }\n"
                     "        const uint64_t k = 0x94d049bb133111ebull * (slot + 1u);\n"
                     "        const uint64_t nt = purr_client_mix(none_hash + k);\n"
                     "        const uint64_t vt = slot_hash[slot] == none_hash ? nt : purr_client_mix(slot_hash[slot] + k);\n"
                     "        slot_nt[slot] = nt;\n        slot_vt[slot] = vt;\n"
                     "        none_inputs += nt;\n        all_val_inputs += vt;\n"
                     "        const Audience who = client ? PURR_AUDIENCE_ALL : (%s);\n"
                     "        slot_who[slot] = who;\n"
                     "        if (vt == nt) { base_inputs += nt; continue; }\n"
                     "        const Audience reach = purr_audience_intersect(who, asked_mask);\n"
                     "        if (!purr_audience_any(reach)) { base_inputs += nt; continue; }\n"
                     "        if (purr_audience_equal(reach, asked_mask)) { base_inputs += vt; continue; }\n"
                     "        base_inputs += nt;\n        const uint64_t diff = vt - nt;\n"
                     "        uint32_t words[sizeof(Audience) / sizeof(uint32_t)];\n        memcpy(words, &reach, sizeof words);\n"
                     "        for (uint32_t word = 0; word < sizeof words / sizeof words[0]; word++) {\n"
                     "            for (uint32_t bits = words[word]; bits; bits &= bits - 1u) {\n"
                     "                const uint32_t p = word * 32u + (uint32_t)__builtin_ctz(bits);\n"
                     "                if (p < PURR_GAME_PLAYERS && asked[p] >= 0) rec_inputs[(uint32_t)asked[p]] += diff;\n"
                     "            }\n        }\n    }\n",
                  sees ? "purr_audience_intersect(slot_seen[slot], slot_audience[slot])"
                       : "slot_found[slot] ? slot_audience[slot] : (Audience){0}");
    }
    if (prog->hierarchy[0]) sb_put(o, "    uint32_t hierarchy_count;\n    purr_entity *hierarchy_keys = purr_client_hierarchy_keys(w, &hierarchy_count);\n");
    sb_put(o, "    for (uint32_t i = 0; i < count; i++) {\n        const purr_player_id recipient = recipients[i];\n"
              "        // A player asked for twice has its first's\n"
              "        const int32_t p = purr_player_index(recipient);\n"
              "        const bool valid_p = p >= 0 && (uint32_t)p < PURR_GAME_PLAYERS;\n"
              "        const uint32_t first = valid_p ? (uint32_t)asked[p] : i;\n"
              "        const uint64_t sum = sums[first * 2u] + (valid_p ? all_sum : 0u);\n"
              "        const uint64_t seen = sums[first * 2u + 1u] + (valid_p ? all_seen : 0u);\n"
              "        out[i] = purr_client_mix(out[i] ^ purr_client_mix(sum + 0xbf58476d1ce4e5b9ull * seen));\n");
    if (prog->input) {
        const type it = (type){TY_INPUT, prog->input};
        const int input = client_codec_id(&codec, it);
        const bool input_heapy = client_codec_heapy(prog, it);
        const bool input_raw = !heapy && !input_heapy && client_codec_raw_comp(prog, prog->input);
        const bool input_float = client_type_has_float(prog, it);
        const uint64_t input_fixed = input_heapy ? UINT64_MAX : client_codec_minbytes(prog, it);
        const bool input_stack = !input_heapy && !input_raw && (heapy ? input_fixed <= 128u : input_fixed <= 256u);
        sb_put(o, "        uint64_t inputs = valid_p ? base_inputs + rec_inputs[first] : (client ? all_val_inputs : none_inputs);\n"
                  "        if (p >= 0 && (uint32_t)p <= PURR_GAME_PLAYERS) {\n"
                  "            const uint32_t own = (uint32_t)p;\n"
                  "            uint64_t own_h;\n"
                  "            if (memcmp(&w->inputs[own], &w->previous_inputs[own], sizeof none_in) == 0) own_h = slot_hash[own];\n"
                  "            else {\n");
        if (heapy) {
            if (input_stack) {
                sb_printf(o, "                uint8_t ibuf[%u];\n                purr_writer iw = {ibuf, %uu, 0, false, false};\n"
                             "                purr_client_put%d(&iw, &w->inputs[own], 0);\n                purr_client_put%d(&iw, &w->previous_inputs[own], 0);\n"
                             "                if (iw.overflow) purr_out_of_memory();\n"
                             "                own_h = purr_hash_inline(ibuf, iw.size);\n",
                          (unsigned)(input_fixed ? input_fixed * 2u : 1u), (unsigned)(input_fixed ? input_fixed * 2u : 1u), input, input);
            } else {
                sb_printf(o, "                scratch.size = 0;\n"
                             "                purr_client_put%d(&scratch, &w->inputs[own], 0);\n                purr_client_put%d(&scratch, &w->previous_inputs[own], 0);\n"
                             "                if (scratch.overflow) purr_out_of_memory();\n                own_h = purr_hash(scratch.data, scratch.size);\n",
                          input, input);
            }
        } else {
            sb_put(o, "                uint64_t prev_h;\n"
                      "                if (memcmp(&w->previous_inputs[own], &none_in, sizeof none_in) == 0) prev_h = none_one;\n"
                      "                else {\n");
            if (input_raw) {
                sb_printf(o, "                    prev_h = purr_hash_inline_seeded(PURR_HASH_START, &w->previous_inputs[own], sizeof none_in, %s);\n",
                          input_float ? "true" : "false");
            } else if (input_stack) {
                sb_printf(o, "                    uint8_t ibuf[%u];\n                    purr_writer iw = {ibuf, %uu, 0, false, false};\n"
                             "                    purr_client_put%d(&iw, &w->previous_inputs[own], 0);\n                    if (iw.overflow) purr_out_of_memory();\n"
                             "                    prev_h = purr_hash_inline_seeded(PURR_HASH_START, ibuf, iw.size, %s);\n",
                          (unsigned)(input_fixed ? input_fixed : 1u), (unsigned)(input_fixed ? input_fixed : 1u), input, input_float ? "true" : "false");
            } else {
                sb_printf(o, "                    scratch.size = 0;\n"
                             "                    purr_client_put%d(&scratch, &w->previous_inputs[own], 0);\n"
                             "                    if (scratch.overflow) purr_out_of_memory();\n                    prev_h = purr_hash(scratch.data, scratch.size);\n",
                          input);
            }
            sb_put(o, "                }\n"
                      "                own_h = purr_hash_finish(purr_hash_add_word(purr_hash_add_word(PURR_HASH_START, slot_one[own]), prev_h));\n");
        }
        sb_put(o, "            }\n"
                  "            const uint64_t got_t = (client || (valid_p && purr_audience_contains(slot_who[own], recipient))) ? slot_vt[own] : slot_nt[own];\n"
                  "            const uint64_t own_t = purr_client_mix(own_h + 0x94d049bb133111ebull * (own + 1u));\n"
                  "            inputs += own_t - got_t;\n        }\n"
                  "        out[i] = purr_client_mix(out[i] ^ inputs);\n");
    }
    if (prog->hierarchy[0]) {
        sb_put(o, "        // Its links and anchors, as the section a projection and a repair carry\n"
                  "        scratch.size = 0;\n"
                  "        purr_client_put_hierarchy_of(&scratch, w, recipient, hierarchy_keys, hierarchy_count);\n"
                  "        if (scratch.overflow) purr_out_of_memory();\n"
                  "        out[i] = purr_client_mix(out[i] ^ (purr_hash(scratch.data, scratch.size) + 0x2545f4914f6cdd1dull));\n");
    }
    sb_put(o, "    }\n");
    if (prog->hierarchy[0]) sb_put(o, "    free(hierarchy_keys);\n");
    if (prog->input) {
        sb_put(o, "    if (count > 256u) free(rec_inputs);\n");
        if (!small_players) {
            sb_put(o, "    free(slot_audience);\n    free(slot_found);\n    free(slot_hash);\n"
                      "    free(slot_one);\n    free(slot_nt);\n    free(slot_vt);\n    free(slot_who);\n");
            if (input_told_by_sight(prog)) sb_put(o, "    free(slot_seen);\n");
        }
    }
    if (heapy) sb_put(o, "    kept->scratch_out_data = hs->out.data;\n    kept->scratch_out_cap = hs->out.capacity;\n"
                         "    kept->scratch_reach = hs->reach;\n    kept->scratch_reach_room = hs->reach_room;\n"
                         "    if (own) {\n        purr_client_kept_free(own);\n        free(own);\n    }\n"
                         "    PURR_CLIENT_MARK(4);\n    purr_client_memo_done(hs->memo, hs->heaps);\n"
                         "#ifdef PURR_CLIENT_COUNTS\n    purr_client_counting = false;\n#endif\n");
    sb_put(o, "    if (count > 256u) free(sums);\n");
    if (!small_players) sb_put(o, "    free(asked);\n");
    if (objects_keyed(prog)) sb_put(o, "    purr_value_by = values_by;\n");
    sb_put(o, "    free(scratch.data);\n}\n\n"
              "static void purr_game_client_hashes(const void *world, const purr_player_id *recipients, const uint32_t count, uint64_t *out,\n"
              "                                    const uint64_t *world_hash)\n{\n"
              "    purr_client_hashes_work(world, recipients, count, out, world_hash, false);\n"
              "#ifdef PURR_CLIENT_SPANS_CHECK // Every hash again from the rows themselves: what's kept is only ever a shortcut to it\n"
              "    uint64_t *rows = malloc((size_t)(count ? count : 1u) * sizeof *rows);\n    if (!rows) purr_out_of_memory();\n"
              "    purr_client_hashes_work(world, recipients, count, rows, NULL, true);\n"
              "    for (uint32_t i = 0; i < count; i++) {\n        if (rows[i] == out[i]) continue;\n"
              "        fprintf(stderr, \"purr: player %u's projection hash from what's kept (%016llx) isn't its rows' own (%016llx)\\n\",\n"
              "                recipients[i].id, (unsigned long long)out[i], (unsigned long long)rows[i]);\n        abort();\n    }\n"
              "    free(rows);\n#endif\n}\n\n"
              "static uint64_t purr_game_client_hash(const void *world, purr_player_id recipient)\n{\n"
              "    uint64_t hash;\n    purr_game_client_hashes(world, &recipient, 1u, &hash, NULL);\n    return hash;\n}\n\n");
    // Whom entities came to (purr_game.client_came): the players a visibility group's audience gained in the checks
    // of this world since this was last asked, as the checks' own comparison of the directory found them
    sb_put(o, "static void purr_game_client_came(const void *world, const purr_player_id *recipients, const uint32_t count, bool *out)\n{\n"
              "    for (uint32_t i = 0; i < count; i++) out[i] = false;\n");
    if (heapy) {
        sb_put(o, "    while (__atomic_exchange_n(&purr_client_memo_lock, 1u, __ATOMIC_ACQUIRE)) {\n    }\n"
                  "    for (uint32_t m = 0; m < purr_client_memo_count; m++) {\n"
                  "        purr_client_memo *memo = purr_client_memos[m];\n"
                  "        if (memo->world != world || memo->busy || !memo->rows) continue;\n"
                  "        for (uint32_t i = 0; i < count; i++) out[i] = purr_audience_contains(memo->rows->came, recipients[i]);\n"
                  "        memo->rows->came = (Audience){0};\n    }\n"
                  "    __atomic_store_n(&purr_client_memo_lock, 0u, __ATOMIC_RELEASE);\n");
    } else sb_put(o, "    (void)world; (void)recipients;\n");
    sb_put(o, "}\n\n");
    free(deniable);
}

// Reading archetype `a`'s rows from `in` into `next`, as purr_game_load_client_state
// does: opens a block and the loop over rows, which the caller closes ("        }\n    }\n").
static void gen_client_load_rows(gen *g, const client_codec *codec, const int a)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    sb_put(o, "    {\n        const uint32_t count = purr_read_varint(&in);\n"
              "        if (count > (in.size - in.at) / 20u) goto invalid;\n"
              "        for (uint32_t i = 0; i < count; i++) {\n"
              "            purr_entity e;\n            e.birth = purr_read_u64(&in);\n            e.lineage = purr_read_u64(&in);\n"
              "            const uint32_t snaps = purr_read_u32(&in);\n"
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

// Loading a projection over the one before it (purr_game.reload_client_state),
// for games without transform hierarchies: the world as it was loaded, shared
// page by page (purr_world_copy), keeps each singleton and each archetype's
// table whose bytes are the same in both; the others are let go of, what they
// held in the heap with them, and read as purr_game_load_client_state reads
// them. The entity slots are made again: of a table kept, from its rows, with
// their snaps as they were. The values come out as a fresh load's would; only
// where the heap keeps them differs, which nothing reads.
// Lets go of what a value of `d` at `value` (a place, "next->X" or "value")
// holds in its owner's heap (decl_where: whichever run's, each block through
// its own), as purr_release_<d> does: built-in singletons and components have
// no such function of their own.
static void gen_client_release(gen *g, const decl *d, const char *value, const char *indent)
{
    sb *o = &g->c;
    path_list paths = {0};
    text_paths(d, "", &paths);
    const char *where = decl_where(d);
    for (int k = 0; k < paths.count; k++) {
        const heap_path *hp = &paths.items[k];
        if (hp->shared) sb_printf(o, "%spurr_release_%s(&%s.%s, %s);\n", indent, type_cname(hp->shared), value, hp->path, where);
        else if (hp->list) sb_printf(o, "%spurr_list%d_release(&%s.%s, %s);\n", indent, hp->list->index, value, hp->path, where);
        else if (hp->array) sb_printf(o, "%spurr_array%d_release(&%s.%s, %s);\n", indent, hp->array->index, value, hp->path, where);
        else if (hp->map) sb_printf(o, "%spurr_map%d_release(&%s.%s, %s);\n", indent, hp->map->index, value, hp->path, where);
        else if (hp->grid) sb_printf(o, "%spurr_grid_release(&%s.%s, &%s, %s);\n", indent, value, hp->path, grid_shape_name(hp->grid), where);
        else sb_printf(o, "%spurr_text_release(&%s.%s, %s);\n", indent, value, hp->path, where);
    }
}

// Whether a projection's reader is at its waits, the last thing in it: how many bytes they are is said after them, so
// they can be told from the rest without reading that
static void gen_client_at_waits(gen *g)
{
    sb_put(&g->c, "PURR_HELPER bool purr_client_at_waits(const purr_reader *in)\n{\n"
                  "    if (in->failed || in->size - in->at < 4u) return false;\n"
                  "    purr_reader last = {in->data, in->size, in->size - 4u, false};\n"
                  "    return purr_read_u32(&last) == in->size - in->at - 4u;\n}\n\n");
    if (!match_waits(g)) return;
    // A wait the player isn't told is the one its own ticks started, if they did. One that was due by now, and didn't go
    // on in the last tick, is of the older world this one was made from: the server ran it, and what it did is in what
    // the server sent. This machine's own run of the ticks up to now has none of those, and keeps every wait
    sb *o = &g->c;
    sb_put(o, "// Ends the waits an older world left in one the server's state was put in\n"
              "PURR_HELPER void purr_client_end_passed(purr_world *next)\n{\n"
              "    const uint32_t went_last = (purr_task_went(next) - PURR_TASK_DOUBTS) / PURR_TASK_DOUBTS; // In the tick that made it\n");
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        if (!task_waits(ti->fn)) continue;
        const char *id = task_id(ti->fn);
        sb_printf(o, "    for (uint32_t row = 0; row < next->purr_tasks_%s.count; row++) {\n"
                     "        const purr_task *t = purr_table_get(&next->purr_tasks_%s, &purr_columns_tasks_%s, row, 0);\n"
                     "        if (t->wake >= 0 && t->wake < next->Time.tick && t->went / PURR_TASK_DOUBTS != went_last) purr_task_end(next, %du, row);\n    }\n",
                  id, id, id, i);
    }
    sb_put(o, "}\n\n");
}

// ...once what's gone is let go of: the released blocks freed for reuse, and
// the singletons that aren't alike read again from their bytes.
static void gen_client_reload_values(gen *g, const client_codec *codec)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    sb_put(o, "    purr_heaps_flush(&next->heap);\n");
    int n = 0;
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (!client_singleton(prog, d)) continue;
        sb_printf(o, "    if (!value_same[%d]) {\n        purr_reader in = {data, value_to[%d], value_from[%d], false};\n"
                     "        if (!purr_client_get%d(&in, &next->%s, %s, 0, &budget) || in.at != value_to[%d]) goto invalid;\n    }\n",
                  n, n, n, client_codec_id(codec, (type){TY_SINGLETON, (decl *)d}), type_cname(d), decl_where(d), n);
        n++;
    }
}

static void gen_client_reload(gen *g, const client_codec *codec)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    int archetypes = 0;
    for (int a = 0; a < prog->archetypes.count; a++) if (!arch_local(g, a)) archetypes++;
    // Each archetype's bytes, skipped: where they end
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "PURR_HELPER bool purr_client_skip_rows%d(purr_reader *in)\n{\n"
                     "    const uint32_t count = purr_read_varint(in);\n"
                     "    if (count > (in->size - in->at) / 12u) return false;\n"
                     "    for (uint32_t i = 0; i < count; i++) {\n"
                     "        if (!purr_client_read(in, 20u)) return false;\n", a);
        if (arch_scene_column(g, a)) sb_put(o, "        if (!purr_client_read(in, sizeof(purr_entity))) return false;\n");
        for (int c = 0; c < prog->components.count; c++) {
            if (!arch_stores(g, a, c)) continue;
            const int id = client_codec_id(codec, (type){TY_COMPONENT, prog->components.items[c]});
            if (comp_sparse(g, c)) {
                sb_printf(o, "        {\n            const uint8_t *present = purr_client_read(in, 1u);\n"
                             "            if (!present || *present > 1u || (*present && !purr_client_skip%d(in, 0))) return false;\n        }\n", id);
            } else {
                sb_printf(o, "        if (!purr_client_skip%d(in, 0)) return false;\n", id);
            }
        }
        sb_put(o, "    }\n    return !in->failed;\n}\n\n");
    }
    sb_put(o, "static bool purr_game_reload_client_state(void *world, const uint8_t *data, uint32_t size, const uint8_t *had, uint32_t had_size)\n{\n"
              "    purr_world *w = world;\n"
              "    purr_reader whole = {data, size, 0, false}, old = {had, had_size, 0, false};\n"
              "    uint64_t budget = SIZE_MAX;\n"
              "    if (purr_read_u32(&whole) != 0x34564954u || purr_read_u32(&old) != 0x34564954u) return false;\n"
              "    const uint32_t recipient = purr_read_u32(&whole);\n"
              "    if (!recipient || recipient > PURR_GAME_PLAYERS || purr_read_u32(&old) != recipient\n"
              "        || w->purr_visibility_state.client != (int32_t)recipient) return false;\n"
              "    const uint64_t clock = purr_read_u64(&whole);\n    if (!clock || purr_read_u64(&old) != w->purr_identity_clock) return false;\n"
              "    purr_world *next = calloc(1, sizeof *next);\n    if (!next) purr_out_of_memory();\n    purr_entities kept = {0};\n    bool kept_taken = false;\n    purr_world_copy(next, w);\n    next->purr_identity_clock = clock;\n    for (uint32_t i = 0; i < PURR_GAME_PLAYERS; i++) {\n        next->purr_lifecycle_occurrences[i] = purr_read_u64(&whole);\n        if (purr_read_u64(&old) != w->purr_lifecycle_occurrences[i]) goto invalid;\n    }\n    next->purr_main_occurrence = purr_read_u64(&whole);\n    if (purr_read_u64(&old) != w->purr_main_occurrence) goto invalid;\n    purr_text_use(&next->heap, NULL);\n"
              );
    // The singletons: which are alike, and what those that aren't held in the heap goes
    int singletons = 0;
    for (int i = 0; i < prog->singletons.count; i++) singletons += client_singleton(prog, prog->singletons.items[i]);
    if (singletons) sb_printf(o, "    uint32_t value_from[%d], value_to[%d];\n    bool value_same[%d];\n", singletons, singletons, singletons);
    int n = 0;
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (!client_singleton(prog, d)) continue;
        const int id = client_codec_id(codec, (type){TY_SINGLETON, (decl *)d});
        const char *name = type_cname(d);
        sb_printf(o, "    {\n        const uint32_t had_from = old.at;\n        value_from[%d] = whole.at;\n"
                     "        if (!purr_client_skip%d(&whole, 0) || !purr_client_skip%d(&old, 0)) goto invalid;\n"
                     "        value_to[%d] = whole.at;\n"
                     "        value_same[%d] = whole.at - value_from[%d] == old.at - had_from\n"
                     "            && memcmp(data + value_from[%d], had + had_from, whole.at - value_from[%d]) == 0;\n",
                  n, id, id, n, n, n, n, n);
        sb_printf(o, "        if (!value_same[%d]) {\n", n);
        char place[256];
        snprintf(place, sizeof place, "next->%s", name);
        if (decl_has_text(d)) gen_client_release(g, d, place, "            ");
        sb_printf(o, "            memset(&next->%s, 0, sizeof next->%s);\n        }\n    }\n", name, name);
        n++;
    }
    if (prog->input) {
        const int input = client_codec_id(codec, (type){TY_INPUT, prog->input});
        sb_printf(o, "    for (uint32_t slot = 0; slot <= PURR_GAME_PLAYERS; slot++) {\n"
                     "        if (!purr_client_get%d(&whole, &next->inputs[slot], PURR_IN_MATCH, 0, &budget)\n"
                     "            || !purr_client_get%d(&whole, &next->previous_inputs[slot], PURR_IN_MATCH, 0, &budget)\n"
                     "            || !purr_client_skip%d(&old, 0) || !purr_client_skip%d(&old, 0)) goto invalid;\n    }\n",
                  input, input, input, input);
    }
    if (archetypes) {
        // Which tables are alike, from where each one's bytes start and end
        sb_printf(o, "    uint32_t from[%d], to[%d];\n    bool same[%d];\n", archetypes, archetypes, archetypes);
        int k = 0;
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (arch_local(g, a)) continue;
            sb_printf(o, "    {\n        const uint32_t had_from = old.at;\n        from[%d] = whole.at;\n"
                         "        if (!purr_client_skip_rows%d(&whole) || !purr_client_skip_rows%d(&old)) goto invalid;\n"
                         "        to[%d] = whole.at;\n"
                         "        same[%d] = whole.at - from[%d] == old.at - had_from && memcmp(data + from[%d], had + had_from, whole.at - from[%d]) == 0;\n    }\n",
                      k, a, a, k, k, k, k, k);
            k++;
        }
        sb_put(o, "    if (!purr_client_at_waits(&whole) || !purr_client_at_waits(&old)) goto invalid;\n");
        // What the tables read again held in the heap goes, while their entities can still be found
        k = 0;
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (arch_local(g, a)) continue;
            bool heap = false;
            for (int c = 0; c < prog->components.count; c++) heap |= arch_stores(g, a, c) && decl_has_text(prog->components.items[c]);
            sb_printf(o, "    if (!same[%d]) {\n", k);
            if (heap) {
                sb_printf(o, "        for (uint32_t row = 0; row < next->%s.count; row++) {\n", arch_name(g, a));
                sb_printf(o, "            if (purr_row_gone(%s)) continue;\n", arch_cell(g, "next", a, 0, "purr_entity", "row", false));
                sb_printf(o, "            const purr_entity e = *%s;\n", arch_cell(g, "next", a, 0, "purr_entity", "row", false));
                for (int c = 0; c < prog->components.count; c++) {
                    const decl *d = prog->components.items[c];
                    if (!arch_stores(g, a, c) || !decl_has_text(d)) continue;
                    sb_printf(o, "            if (purr_has_%s(next, e)) {\n                %s value = purr_get_%s(next, e);\n",
                              type_cname(d), type_cname(d), type_cname(d));
                    gen_client_release(g, d, "value", "                ");
                    sb_put(o, "            }\n");
                }
                sb_put(o, "        }\n");
            }
            sb_printf(o, "        purr_table_free(&next->%s, %s);\n        memset(&next->%s, 0, sizeof next->%s);\n    }\n",
                      arch_name(g, a), arch_columns(g, a), arch_name(g, a), arch_name(g, a));
            k++;
        }
        gen_client_reload_values(g, codec);
        sb_put(o, "    kept = next->entities;\n    kept_taken = true;\n    memset(&next->entities, 0, sizeof next->entities);\n");
        k = 0;
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (arch_local(g, a)) continue;
            sb_printf(o, "    if (same[%d]) {\n", k);
            sb_printf(o, "        for (uint32_t row = 0; row < next->%s.count; row++) {\n", arch_name(g, a));
            sb_printf(o, "            if (purr_row_gone(%s)) goto invalid;\n", arch_cell(g, "next", a, 0, "purr_entity", "row", false));
            sb_printf(o, "            const purr_entity e = *%s;\n", arch_cell(g, "next", a, 0, "purr_entity", "row", false));
            sb_printf(o, "            if (!purr_client_reserve_entity(&next->entities, e, &budget)) goto invalid;\n"
                         "            purr_entity_set_location(&next->entities, e, (purr_location){%du, row});\n"
                         "            purr_entity_set_snaps(&next->entities, e, purr_entity_snaps(&kept, e));\n        }\n", a);
            sb_printf(o, "    } else {\n        purr_reader in = {data, to[%d], from[%d], false};\n", k, k);
            gen_client_load_rows(g, codec, a);
            sb_printf(o, "        }\n    }\n        if (in.failed || in.at != to[%d]) goto invalid;\n    }\n", k);
            k++;
        }
    } else {
        sb_put(o, "    if (!purr_client_at_waits(&whole) || !purr_client_at_waits(&old)) goto invalid;\n");
        gen_client_reload_values(g, codec);
    }
    if (waits_told(g)) { // The same bytes are the same waits, as the world has them already
        sb_put(o, "    if (whole.size - whole.at == old.size - old.at && memcmp(data + whole.at, had + old.at, whole.size - whole.at) == 0) whole.at = whole.size - 4u;\n"
                  "    else if (!purr_client_take_waits(next, &whole, true)) goto invalid;\n");
    }
    sb_put(o, "    if (whole.failed || whole.at != whole.size - 4u) goto invalid;\n");
    if (match_waits(g)) sb_put(o, "    purr_client_end_passed(next);\n");
    sb_put(o, "    if (kept_taken) purr_entities_free(&kept);\n"
              "    next->entities.free_head = 0; // Unseen slots are reserved, not available for prediction.\n"
              "    purr_world_free(w);\n    *w = *next;\n    free(next);\n    // What reading it let go of (a list outgrown as it was read) is free before the world ticks: a tick that\n    // starts with blocks waiting would have whatever system flushes first take them, on whichever thread\n    purr_heaps_flush(&w->heap);\n    purr_text_use(&w->heap, NULL);\n    return true;\n"
              "invalid:\n    if (kept_taken) purr_entities_free(&kept);\n    purr_world_free(next);\n    free(next);\n    purr_text_use(&w->heap, NULL);\n    return false;\n}\n\n");
}

static void gen_client_state(gen *g)
{
    const program *prog = g->prog;
    if (!prog->visibility_state) return;
    sb *o = &g->c;
    gen_client_objects(g);
    gen_client_waits(g);
    gen_client_at_waits(g);
    const bool waits = waits_told(g);
    client_codec codec = g->value_codec;
    gen_client_hierarchy_codec(g);
    gen_client_input_filter(g);

    // Which of an archetype's entities (in the order of their identities) a recipient may have: their places in
    // `seen`, in that order. A server's world is every player's, tens of thousands of entities of which a few are
    // the recipient's (a player joining is sent theirs out of all of them), so each is found once where it is, its
    // scene's root and the directory found once for the rows that share them; and where a frame's pool was handed to
    // this thread (purr_loops_enter: the session does, around a whole projection), in parts on its threads. Each
    // part reads the world alone and writes its own flags, so the places are the same either way.
    sb_put(o, "#define PURR_CLIENT_SEE_PART 2048u\n\n"
              "typedef struct purr_client_seeing {\n"
              "    const purr_world *w;\n    purr_player_id recipient;\n    const purr_entity *keys;\n    const uint32_t *slots;\n"
              "    uint32_t count;\n    uint8_t *seen;\n} purr_client_seeing;\n\n"
              "static void purr_client_see_part(void *context, const uint32_t task)\n{\n"
              "    const purr_client_seeing *s = context;\n    const purr_world *w = s->w;\n"
              "    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL); // (The thread's, for the directory read: a pool's thread has another's)\n"
              "    purr_visibility_walk walk = {0};\n    purr_map_view_none(&walk.groups);\n"
              "    const uint32_t from = task * PURR_CLIENT_SEE_PART;\n"
              "    const uint32_t to = s->count - from < PURR_CLIENT_SEE_PART ? s->count : from + PURR_CLIENT_SEE_PART;\n"
              "    for (uint32_t k = from; k < to; k++) {\n"
              "        const purr_location loc = purr_entity_location_at(&w->entities, s->slots[k], s->keys[k]);\n"
              "        s->seen[k] = purr_visibility_entity_at(w, s->keys[k], loc, s->recipient, &walk) ? 1u : 0u;\n"
              "    }\n}\n\n"
              "PURR_HELPER uint32_t purr_client_see_keys(const purr_world *w, const purr_player_id recipient, const purr_entity *keys,\n"
              "                                          const uint32_t *slots, const uint32_t count, uint32_t *seen)\n{\n"
              "    uint32_t n = 0;\n"
              "    const purr_jobs *pool = purr_loops_enter(NULL);\n    purr_loops_leave(pool);\n"
              "    if (!w->purr_visibility_state.client && pool && pool->threads >= 2u && count >= 2u * PURR_CLIENT_SEE_PART) {\n"
              "        uint8_t *flags = malloc(count);\n        if (!flags) purr_out_of_memory();\n"
              "        purr_client_seeing s = {w, recipient, keys, slots, count, flags};\n"
              "        purr_parallel_for((count + PURR_CLIENT_SEE_PART - 1u) / PURR_CLIENT_SEE_PART, purr_client_see_part, &s, (uint64_t)1u << 40);\n"
              "        purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);\n"
              "        for (uint32_t k = 0; k < count; k++) {\n            if (flags[k]) seen[n++] = k;\n        }\n"
              "        free(flags);\n        return n;\n    }\n"
              "    purr_visibility_walk walk = {0};\n    purr_map_view_none(&walk.groups);\n"
              "    for (uint32_t k = 0; k < count; k++) {\n"
              "        const purr_location loc = purr_entity_location_at(&w->entities, slots[k], keys[k]);\n"
              "        if (purr_visibility_entity_at(w, keys[k], loc, recipient, &walk)) seen[n++] = k;\n"
              "    }\n    return n;\n}\n\n");
    const bool handles = handles_told(g);
    sb_put(o, "static uint8_t *purr_game_client_state(const void *world, purr_player_id recipient, uint32_t *size)\n{\n"
              "    const purr_world *w = world;\n    purr_text_use((purr_heaps *)&w->heap, NULL);\n");
    gen_client_values_by(g, o, "w", "PURR_VALUE_KEYS", "    ");
    if (handles) sb_put(o, "    purr_client_handles noted = {0};\n    purr_client_noting = &noted;\n");
    sb_put(o, "    purr_writer out = {.grows = true};\n"
              "    purr_write_u32(&out, 0x34564954u);\n    purr_write_u32(&out, recipient.id);\n    purr_write_u64(&out, w->purr_identity_clock);\n    for (uint32_t i = 0; i < PURR_GAME_PLAYERS; i++) purr_write_u64(&out, w->purr_lifecycle_occurrences[i]);\n    purr_write_u64(&out, w->purr_main_occurrence);\n");
    if (objects_keyed(prog)) sb_put(o, "    purr_client_put_objects_of(&out, w, recipient);\n");
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (!client_singleton(prog, d)) continue;
        if (d->builtin && str_eq_c(d->name, "purr_command_state")) {
            sb_printf(o, "    %s permitted_commands = {0};\n", type_cname(d));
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
            sb_printf(o, "    purr_client_put%d(&out, &permitted_commands, 0);\n", client_codec_id(&codec, (type){TY_SINGLETON, (decl *)d}));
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
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        // Its entities in the order of their identities, not of their rows: the bytes say what the recipient
        // has, the same wherever each world keeps it (a recipient's rows are where its own ticks and its
        // repairs put them, purr_game_apply_client_changes)
        // Who may have each is found once, where it is, with its scene's root and the directory found once for the
        // rows that share them (a server's world is every player's: tens of thousands of entities, a few of them
        // the recipient's), and those it may have are then written
        sb_printf(o, "    {\n        uint32_t count = 0, purr_key_count = 0;\n        const uint32_t purr_archetype = %du;\n"
                     "        const uint32_t *purr_key_slots = NULL;\n"
                     "        const purr_entity *purr_keys = purr_entities_ordered_archetypes_slots(&w->entities, &purr_archetype, 1u, &purr_key_count, &purr_key_slots);\n", a);
        sb_put(o, "        uint32_t *purr_seen = purr_key_count ? malloc((size_t)purr_key_count * sizeof *purr_seen) : NULL;\n"
                  "        if (purr_key_count && !purr_seen) purr_out_of_memory();\n"
                  "        count = purr_client_see_keys(w, recipient, purr_keys, purr_key_slots, purr_key_count, purr_seen);\n"
                  "        purr_write_varint(&out, count);\n");
        sb_put(o, "        for (uint32_t purr_i = 0; purr_i < count; purr_i++) {\n"
                  "            const uint32_t purr_k = purr_seen[purr_i];\n"
                  "            const purr_entity e = purr_keys[purr_k];\n"
                  "            const uint32_t row = purr_entity_location_at(&w->entities, purr_key_slots[purr_k], e).row;\n            (void)row;\n"
                  "            purr_write_u64(&out, e.birth);\n            purr_write_u64(&out, e.lineage);\n"
                  "            purr_write_u32(&out, purr_entity_snaps(&w->entities, e));\n");
        if (arch_scene_column(g, a)) {
            sb_printf(o, "            const purr_entity scene = *%s;\n", arch_cell(g, "w", a, 1, "purr_entity", "row", false));
            sb_put(o, "            purr_write_bytes(&out, &scene, sizeof scene);\n");
        }
        for (int c = 0; c < prog->components.count; c++) {
            if (!arch_stores(g, a, c)) continue;
            const decl *d = prog->components.items[c];
            sb_put(o, "            {\n");
            if (comp_sparse(g, c)) {
                sb_printf(o, "                const bool present = purr_visibility_component(w, e, %du, recipient);\n", c);
                sb_put(o, "                purr_write_u8(&out, present ? 1u : 0u);\n                if (present) {\n");
            }
            if (client_natives(d)) {
                char from[256];
                snprintf(from, sizeof from, "purr_get_%s(w, e)", type_cname(d));
                gen_client_bare(g, d, "value", from, "                ");
            } else sb_printf(o, "                const %s value = purr_get_%s(w, e);\n", type_cname(d), type_cname(d));
            sb_printf(o, "                purr_client_put%d(&out, &value, 0);\n", client_codec_id(&codec, (type){TY_COMPONENT, (decl *)d}));
            if (comp_sparse(g, c)) sb_put(o, "                }\n");
            sb_put(o, "            }\n");
        }
        sb_put(o, "        }\n        free(purr_seen);\n    }\n");
    }
    if (prog->hierarchy[0]) sb_put(o, "    purr_client_put_hierarchy(&out, w, recipient);\n");
    // The waits it's told, and how many bytes they are: a player's own world says the same of everything before them,
    // and can have other waits (purr/session.h, client_state)
    sb_put(o, "    const uint32_t waits_from = out.size;\n");
    if (waits) sb_put(o, "    purr_client_put_every_wait(&out, w, recipient);\n");
    if (handles) sb_put(o, "    purr_client_noting = NULL;\n    purr_client_put_ended(&out, w, recipient, &noted, NULL);\n    purr_client_handles_free(&noted);\n");
    if (waits_ask_objects(g, NULL)) sb_put(o, "    purr_client_had_end();\n");
    sb_put(o, "    purr_write_u32(&out, out.size - waits_from);\n");
    if (objects_keyed(prog)) sb_put(o, "    purr_value_by = values_by;\n");
    sb_put(o, "    if (out.overflow) purr_out_of_memory();\n    *size = out.size;\n    return out.data;\n}\n\n");
    gen_client_hashes(g);

    sb_put(o, "PURR_HELPER bool purr_client_reserve_entity(purr_entities *entities, purr_entity e, uint64_t *budget)\n{\n"
              "    if (purr_entity_is_null(e) || !e.birth) return false;\n"
              "    if (!purr_client_budget(budget, sizeof(purr_entity_slot) + 64u)) return false;\n"
              "    return purr_entity_install(entities, e);\n}\n\n"
              "static bool purr_game_load_client_state(void *world, const uint8_t *data, uint32_t size)\n{\n"
              "    purr_world *w = world;\n"
              "    purr_reader in = {data, size, 0, false};\n"
              "    uint64_t budget = SIZE_MAX;\n"
              "    if (purr_read_u32(&in) != 0x34564954u) return false;\n"
              "    const uint32_t recipient = purr_read_u32(&in);\n"
              "    if (!recipient || recipient > PURR_GAME_PLAYERS) return false;\n"
              "    purr_world *next = calloc(1, sizeof *next);\n    if (!next) purr_out_of_memory();\n");
    const bool keyed = objects_keyed(prog);
    gen_client_values_by(g, o, "next", "PURR_VALUE_KEYS", "    ");
    if (keyed) sb_put(o, "    purr_object_keys keys = {0};\n    purr_value_keys = &keys;\n");
    sb_put(o, "    purr_text_use(&next->heap, NULL);\n    next->purr_visibility_state.client = (int32_t)recipient;\n    next->purr_identity_clock = purr_read_u64(&in);\n    if (!next->purr_identity_clock) goto invalid;\n    for (uint32_t i = 0; i < PURR_GAME_PLAYERS; i++) next->purr_lifecycle_occurrences[i] = purr_read_u64(&in);\n    next->purr_main_occurrence = purr_read_u64(&in);\n");
    if (keyed) {
        gen_store_clock(g, o, "    ", "next");
        sb_put(o, "    if (!purr_client_take_objects(next, &in, &keys, &budget)) goto invalid;\n");
    }
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (!client_singleton(prog, d)) continue;
        sb_printf(o, "    if (!purr_client_get%d(&in, &next->%s, %s, 0, &budget)) goto invalid;\n",
                  client_codec_id(&codec, (type){TY_SINGLETON, (decl *)d}), type_cname(d), decl_where(d));
    }
    if (prog->input) {
        const int input = client_codec_id(&codec, (type){TY_INPUT, prog->input});
        sb_printf(o, "    for (uint32_t slot = 0; slot <= PURR_GAME_PLAYERS; slot++) {\n"
                     "        if (!purr_client_get%d(&in, &next->inputs[slot], PURR_IN_MATCH, 0, &budget)\n"
                     "            || !purr_client_get%d(&in, &next->previous_inputs[slot], PURR_IN_MATCH, 0, &budget)) goto invalid;\n    }\n", input, input);
    }
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        gen_client_load_rows(g, &codec, a);
        sb_put(o, "        }\n    }\n");
    }
    if (sharded(g)) sb_put(o, "    if (!purr_shard_words_valid(next)) goto invalid;\n");
    if (prog->hierarchy[0]) sb_put(o, "    if (!purr_client_take_hierarchy(next, &in) || !purr_client_hierarchy_valid(next)) goto invalid;\n");
    sb_printf(o, "    if (!purr_client_at_waits(&in)%s) goto invalid;\n", waits ? " || !purr_client_take_waits(next, &in, true)" : "");
    sb_put(o, "    if (in.failed || in.at != in.size - 4u) goto invalid;\n"
              "    next->entities.free_head = 0; // Unseen slots are reserved, not available for prediction.\n");
    if (keyed) sb_put(o, "    purr_reclaim_all_stores(next);\n    purr_object_keys_free(&keys);\n    purr_value_keys = NULL;\n    purr_value_by = values_by;\n");
    sb_put(o, "    purr_world_free(w);\n    *w = *next;\n    free(next);\n    // What reading it let go of (a list outgrown as it was read) is free before the world ticks: a tick that\n    // starts with blocks waiting would have whatever system flushes first take them, on whichever thread\n    purr_heaps_flush(&w->heap);\n    purr_text_use(&w->heap, NULL);\n");
    gen_client_stores(g, o, "w", "    ");
    sb_put(o, "    return true;\ninvalid:\n");
    if (keyed) sb_put(o, "    purr_object_keys_free(&keys);\n    purr_value_keys = NULL;\n    purr_value_by = values_by;\n");
    sb_put(o, "    purr_world_free(next);\n    free(next);\n    purr_text_use(&w->heap, NULL);\n");
    gen_client_stores(g, o, "w", "    ");
    sb_put(o, "    return false;\n}\n\n"
              "static uint32_t purr_game_client_destroyed(const void *world, const void *previous, purr_player_id recipient, purr_entity *out, uint32_t capacity)\n{\n"
              "    const purr_world *w = world, *had = previous;\n    if (!had) return 0;\n"
              "    purr_text_use((purr_heaps *)&had->heap, NULL);\n    uint32_t count = 0;\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    for (uint32_t row = 0; row < had->%s.count; row++) {\n", arch_name(g, a));
        sb_printf(o, "        if (purr_row_gone(%s)) continue; // A hole (purr_table_remove)\n", arch_cell(g, "had", a, 0, "purr_entity", "row", false));
        sb_printf(o, "        const purr_entity e = *%s;\n", arch_cell(g, "had", a, 0, "purr_entity", "row", false));
        sb_put(o, "        if (!purr_entity_alive(&w->entities, e) && purr_visibility_entity(had, e, recipient)) {\n"
                  "            if (out && count < capacity) out[count] = e;\n            count++;\n        }\n    }\n");
    }
    sb_put(o, "    return count;\n}\n\n");
    if (client_reloads(prog)) gen_client_reload(g, &codec);
}
