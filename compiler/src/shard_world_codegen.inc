// Shards: what a shard takes from the others (purr_shard_receive), what it
// does after each tick (borrowing, lending, moving), and the purr_shard_game
// the runtime calls. Included by codegen.c after shard_messages_codegen.inc.

static void gen_shard_receive(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const client_codec *codec = &g->value_codec;
    const bool trees = prog->hierarchy[0] != 0;
    // What changed of a tree this shard holds a ghost of, `n` bytes of runs (GHOSTS): its
    // bytes as this shard packs its ghost, which are what the sender sent it,
    // with the changes on them, taken as a whole tree would be. A base that
    // isn't the one it was sent changes nothing, and asks for the tree whole.
    // Where entities go under others, the trees are read first (`trees`): taking one changes another's
    sb_printf(o, "PURR_SHARD_FN bool purr_shard_take_changes(purr_world *w, purr_reader *r, const uint32_t n, const uint32_t from%s)\n{\n"
              "    purr_entity root;\n    root.birth = purr_read_varint64(r);\n    root.lineage = purr_read_u64(r);\n"
              "    const uint64_t hash = purr_read_u64(r);\n"
              "    const uint8_t *changes = purr_read_bytes(r, n);\n"
              "    if (r->failed || !changes) return false;\n"
              "    bool took = false;\n"
              "    if (purr_entity_alive(&w->entities, root) && purr_has_purr_ghost(w, root)\n"
              "        && purr_get_purr_ghost(w, root).source == (int32_t)from) {\n"
              "        purr_writer was = {.grows = true};\n        purr_shard_put_tree(&was, w, root);\n"
              "        if (was.overflow) purr_out_of_memory();\n"
              "        if (purr_hash(was.data, was.size) == hash) {\n"
              "            purr_reader c = {changes, n, 0, false};\n            uint32_t at = 0;\n"
              "            while (c.at < c.size && !c.failed) {\n"
              "                const uint32_t run = purr_read_varint(&c), same = run >> 3u;\n"
              "                const uint32_t more = (run & 7u) == 7u ? purr_read_varint(&c) : 0u;\n"
              "                if (c.failed || same > was.size - at || more > was.size || (run & 7u) + more > was.size - at - same) { c.failed = true; break; }\n"
              "                const uint32_t changed = (run & 7u) + more;\n"
              "                at += same;\n"
              "                for (uint32_t i = 0; i < changed; i++) was.data[at++] ^= purr_read_u8(&c);\n            }\n"
              "%s        }\n"
              "        free(was.data);\n    }\n"
              "    if (!took) { // Asked for whole\n"
              "        purr_writer m = purr_shard_begin(w, PURR_SHARD_STALE, true);\n"
              "        purr_write_u64(&m, root.birth);\n        purr_write_u64(&m, root.lineage);\n"
              "        purr_shard_post(w, PURR_SHARD_TO_SHARD, from, (purr_entity){0}, &m);\n    }\n"
              "    return true;\n}\n\n",
              trees ? ", purr_writer *trees" : "",
              trees ? "            if (!c.failed) {\n                purr_write_bytes(trees, was.data, was.size);\n                took = true;\n            }\n"
                    : "            if (!c.failed) {\n"
                      "                purr_reader tree = {was.data, was.size, 0, false};\n"
                      "                took = purr_shard_take_tree(w, &tree, true, (int32_t)from, NULL) && tree.at == tree.size;\n            }\n");
    const char *use = prog->assets.count ? "    purr_pack_use();\n" : "";
    sb_printf(o, "// A message for the coming tick (purr/shard.h), applied before it on the server and on each of its\n"
                 "// players, in the order the server took them\n"
                 "PURR_SHARD_FN bool purr_shard_receive(void *world, const uint8_t *data, const uint32_t size)\n{\n"
                 "    purr_world *w = world;\n%s    purr_text_use(&w->heap, NULL);\n"
                 "    purr_shard_state *s = &w->purr_shard_state;\n"
                 "    purr_reader r = {data, size, 0, false};\n"
                 "    const uint8_t kind = purr_read_u8(&r);\n    const uint32_t from = purr_read_u32(&r);\n"
                 "    const uint32_t number = purr_read_u32(&r);\n"
                 "    if (r.failed) return false;\n"
                 // A numbered message applies once, in its sender's order: one heard already is dropped
                 "    if (number) {\n"
                 "        const int32_t at = purr_shard_find_long(s->heard, (int64_t)from, 2);\n"
                 "        if (at >= 0 && purr_shard_long(s->heard, at + 1) >= (int64_t)number) return true;\n"
                 "        if (at >= 0) *(int64_t *)purr_list_at_mut(s->heard, at + 1, 24u) = (int64_t)number;\n"
                 "        else {\n            purr_shard_push(&s->heard, (int64_t)from);\n            purr_shard_push(&s->heard, (int64_t)number);\n        }\n"
                 "    }\n"
                 "    switch (kind) {\n", use);
    // CONFIG and MAP: who it is, and the regions
    sb_printf(o, "    case PURR_SHARD_CONFIG:\n    case PURR_SHARD_MAP: {\n"
                 "        uint32_t id = 0;\n        uint8_t role = 0;\n"
                 "        if (kind == PURR_SHARD_CONFIG) {\n            id = purr_read_u32(&r);\n            role = purr_read_u8(&r);\n            w->purr_identity_clock = purr_read_u64(&r);\n        }\n"
                 "        const uint32_t regions = purr_read_u32(&r);\n"
                 "        if (r.failed || regions > (r.size - r.at) / 60u) return false;\n"
                 "        double *values = malloc((size_t)regions * 7u * sizeof *values + 1u);\n"
                 "        uint64_t *matches = malloc((size_t)regions * sizeof *matches + 1u);\n"
                 "        if (!values || !matches) purr_out_of_memory();\n"
                 "        for (uint32_t i = 0; i < regions; i++) {\n"
                 "            values[i * 7u] = (double)purr_read_u32(&r);\n"
                 "            const uint8_t *box = purr_read_bytes(&r, 48u);\n"
                 "            if (box) memcpy(values + i * 7u + 1u, box, 48u);\n"
                 "            matches[i] = purr_read_u64(&r);\n        }\n"
                 "        // What each shard had sent before this one was, which this one is not told (CONFIG's end)\n"
                 "        const uint32_t before = kind == PURR_SHARD_CONFIG && r.at < r.size ? purr_read_u32(&r) : 0u;\n"
                 "        if (before > (r.size - r.at) / 8u) r.failed = true;\n"
                 "        if (r.failed) { free(values); free(matches); return false; }\n"
                 "        for (uint32_t i = 0; i < before; i++) {\n"
                 "            purr_shard_push(&s->heard, (int64_t)purr_read_u32(&r));\n"
                 "            purr_shard_push(&s->heard, (int64_t)purr_read_u32(&r));\n        }\n"
                 "        purr_list_clear(&s->regions, 8u);\n"
                 "        purr_list_clear(&s->matches, 24u);\n"
                 "        for (uint32_t i = 0; i < regions * 7u; i++) *(double *)purr_list_add(&s->regions, 8u, PURR_IN_MATCH) = values[i];\n"
                 "        for (uint32_t i = 0; i < regions; i++) purr_shard_push(&s->matches, (int64_t)matches[i]);\n"
                 "        free(values);\n        free(matches);\n"
                 "        if (kind == PURR_SHARD_MAP) return true;\n"
                 "        s->shard = (int32_t)id + 1;\n        s->role = role;\n"
                 "        if (role == PURR_SHARD_ROOT_ROLE) s->singletons = (int64_t)%s;\n"
                 "        return !r.failed;\n    }\n",
              shard_singleton_count(prog) >= 64 ? "UINT64_MAX" : "((UINT64_C(1) << PURR_SHARD_SINGLETONS) - 1u)");
    // GHOSTS: copies near the border, what went from it, and the singletons
    sb_put(o, "    case PURR_SHARD_GHOSTS: {\n"
              "        const uint32_t trees = purr_read_u32(&r);\n");
    if (trees) {
        sb_put(o, "        purr_writer all = {.grows = true};\n"
                  "        bool took = true;\n"
                  "        for (uint32_t i = 0; i < trees && took; i++) {\n"
                  "            const uint32_t form = purr_read_varint(&r); // 0: a tree whole; else what changed of one, in so many bytes and 1\n"
                  "            if (form) took = !r.failed && purr_shard_take_changes(w, &r, form - 1u, from, &all);\n"
                  "            else {\n"
                  "                const uint32_t at = r.at;\n"
                  "                for (uint32_t left = purr_read_u32(&r); left-- && !r.failed;) purr_read_bytes(&r, purr_read_u32(&r));\n"
                  "                took = !r.failed;\n"
                  "                if (took) purr_write_bytes(&all, r.data + at, r.at - at);\n            }\n        }\n"
                  "        if (all.overflow) purr_out_of_memory();\n"
                  "        purr_reader each = {all.data, all.size, 0, false};\n"
                  "        while (took && each.at < each.size) took = purr_shard_take_tree(w, &each, true, (int32_t)from, NULL);\n"
                  "        free(all.data);\n"
                  "        if (!took) return false;\n");
    } else {
        sb_put(o, "        for (uint32_t i = 0; i < trees && !r.failed; i++) {\n"
                  "            const uint32_t form = purr_read_varint(&r); // 0: a tree whole; else what changed of one, in so many bytes and 1\n"
                  "            if (r.failed || !(form == 0u ? purr_shard_take_tree(w, &r, true, (int32_t)from, NULL)\n"
                  "                                         : purr_shard_take_changes(w, &r, form - 1u, from))) return false;\n        }\n");
    }
    sb_printf(o, "        const uint32_t drops = purr_read_u32(&r);\n"
              "        if (r.failed || drops > (r.size - r.at) / 16u) return false;\n"
              "        for (uint32_t i = 0; i < drops; i++) {\n"
              "            purr_entity e;\n            e.birth = purr_read_u64(&r);\n            e.lineage = purr_read_u64(&r);\n"
              "%s"
              "            if (purr_entity_alive(&w->entities, e) && purr_has_purr_ghost(w, e) && purr_get_purr_ghost(w, e).source == (int32_t)from) {\n"
              "                purr_shard_remove_tree(w, e, true);\n            }\n        }\n"
              "        if (r.at < r.size && purr_read_u8(&r)) {\n"
              "            const uint32_t count = purr_read_u32(&r);\n"
              "            for (uint32_t k = 0; k < count && !r.failed; k++) {\n"
              "                const uint32_t i = purr_read_u32(&r);\n"
              "                const bool mine = (((uint64_t)s->singletons >> (i & 63u)) & 1u) != 0;\n"
              "                if (r.failed || i >= PURR_SHARD_SINGLETONS || !purr_shard_take_singleton(w, &r, i, !mine)) return false;\n"
              "            }\n"
              "            // The root's fields of singletons holding [Native] state: kept, and in the world from now on, on any shard but the root\n"
              "            if (r.at < r.size) {\n"
              "                const uint32_t n = purr_read_u32(&r);\n"
              "                const uint8_t *shared = purr_read_bytes(&r, n);\n"
              "                if (!shared) return false;\n"
              "                if (s->role != PURR_SHARD_ROOT_ROLE) {\n"
              "                    purr_shard_bytes_set(&s->shared, shared, n, PURR_IN_MATCH);\n"
              "                    purr_shard_apply_shared(w);\n                }\n            }\n"
              "        }\n"
              "        return !r.failed;\n    }\n",
              trees ? "            if (!purr_entity_is_null(purr_parent_of(w, e))) continue; // No tree of its own any more: in another, that came\n" : "");
    // ARRIVE: an entity this shard owns from now on
    sb_put(o, "    case PURR_SHARD_ARRIVE: {\n"
              "        const uint8_t flags = purr_read_u8(&r);\n        purr_read_u32(&r);\n"
              "        purr_read_u32(&r); // The tick, which its server waited for\n"
              "        purr_entity root = {0};\n"
              "        if (r.failed || !purr_shard_take_tree(w, &r, false, 0, &root)) return false;\n"
              "        purr_shard_mark_tree(w, root, false, 0);\n"
              "        if (!purr_shard_take_tasks(w, &r)) return false;\n");
    if (shard_tells_any(prog)) sb_put(o, "        if (!purr_shard_take_heard(w, &r, from, number, root)) return false;\n");
    if (trees) {
        sb_put(o, "        uint64_t left = purr_shard_tree_links(w);\n"
                  "        for (purr_entity e = root; !purr_entity_is_null(e); e = purr_shard_tree_next(w, e, root, &left)) purr_shard_unask_ref(w, purr_shard_key(e));\n");
    } else sb_put(o, "        purr_shard_unask_ref(w, purr_shard_key(root));\n");
    sb_put(o, "        if (flags & PURR_SHARD_BORROWED) purr_shard_pin(w, purr_shard_key(root));\n"
              "        return true;\n    }\n");
    // BORROW: lent once this tick has run and nothing holds it, or the request goes on to its owner
    sb_put(o, "    case PURR_SHARD_BORROW:\n    case PURR_SHARD_BORROW_SINGLETON: {\n"
              "        const uint32_t asker = purr_read_u32(&r);\n"
              "        purr_shard_ref key;\n"
              "        if (kind == PURR_SHARD_BORROW) {\n"
              "            const uint64_t birth = purr_read_u64(&r), lineage = purr_read_u64(&r);\n"
              "            key = purr_shard_key((purr_entity){birth, lineage});\n"
              "        } else key = purr_shard_singleton_ref(purr_read_u32(&r));\n"
              "        if (key.singleton > PURR_SHARD_SINGLETONS) return false;\n"
              "        if (r.failed || (int32_t)asker == purr_shard_self(w)) return !r.failed;\n"
              "        purr_shard_ask_of(w, key, (int32_t)asker, true);\n        return true;\n    }\n");
    sb_put(o, "    case PURR_SHARD_SHARED: return purr_shard_take_shared(w, &r);\n");
    sb_put(o, "    case PURR_SHARD_STALE: return true; // The sender's agent's (purr_shard_agent_apply)\n");
    sb_put(o, "    case PURR_SHARD_FREED: {\n"
              "        const uint64_t birth = purr_read_u64(&r);\n        const uint64_t lineage = purr_read_u64(&r);\n"
              "        if (r.failed) return false;\n"
              "        (void)purr_entity_release(&w->entities, (purr_entity){birth, lineage});\n"
              "        return true;\n    }\n");
    sb_put(o, "    case PURR_SHARD_GONE: {\n"
              "        purr_entity e;\n        e.birth = purr_read_u64(&r);\n        e.lineage = purr_read_u64(&r);\n"
              "        if (r.failed) return false;\n"
              "        purr_shard_unask_ref(w, purr_shard_key(e));\n"
              "        if (purr_shard_find(s->gone, purr_shard_key(e), 1) < 0) purr_shard_push_ref(&s->gone, purr_shard_key(e));\n"
              "        return true;\n    }\n");
    // EVENT: to an entity this shard owns, it's sent here; else it goes on
    sb_put(o, "    case PURR_SHARD_EVENT: {\n"
              "        purr_entity target;\n        target.birth = purr_read_u64(&r);\n        target.lineage = purr_read_u64(&r);\n"
              "        const uint32_t event = purr_read_u32(&r);\n        const purr_player_id sender = {purr_read_u32(&r)};\n"
              "        const uint64_t cause = purr_read_u64(&r);\n"
              "        (void)sender;\n        (void)cause;\n        uint64_t budget = SIZE_MAX;\n        (void)budget;\n"
              "        if (r.failed) return false;\n"
              "        if (!purr_shard_owned(w, target) && !purr_entity_died_here(&w->entities, target)) {\n"
              "            purr_writer m = purr_shard_begin(w, PURR_SHARD_EVENT, true);\n"
              "            purr_write_bytes(&m, data + 9u, size - 9u);\n"
              "            purr_shard_post(w, PURR_SHARD_TO_OWNER, 0u, target, &m);\n"
              "            return true;\n        }\n"
              "        switch (event) {\n");
    for (int i = 0; i < prog->events.count; i++) {
        const decl *d = prog->events.items[i];
        if (d->is_local || !has_handlers(d, false) || !is_queued(prog, d)) continue;
        const char *name = type_cname(d);
        sb_printf(o, "        case %du: {\n            %s value;\n            memset(&value, 0, sizeof value);\n"
                     "            if (!purr_client_get%d(&r, &value, PURR_IN_MATCH, 0, &budget)) {",
                  d->index, name, client_codec_id(codec, (type){TY_EVENT, (decl *)d}));
        if (decl_has_text(d)) sb_printf(o, " purr_release_%s(&value, PURR_IN_MATCH);", name);
        sb_put(o, " return false; }\n");
        sb_printf(o, "            purr_command *c = purr_cmd_push(w, PURR_CMD_EVENT, %d, target, PURR_COMMAND_SIZE(event_%s));\n"
                     "            c->cause = cause;\n            c->data.event_%s = value;\n", d->index, name, name);
        if (prog->command_types.count) sb_put(o, "            c->sender = sender;\n");
        sb_put(o, "            return true;\n        }\n");
    }
    sb_put(o, "        default: return false;\n        }\n    }\n");
    // TOLD: sent to the match on another shard, for this one's tick (purr_shard_hear_told)
    if (shard_tells_any(prog)) {
        sb_put(o, "    case PURR_SHARD_TOLD:\n    case PURR_SHARD_HEARD:\n"
                  "        purr_shard_keep_told(w, from, number, kind == PURR_SHARD_HEARD ? 5u : 1u, data + 9u, size - 9u);\n        return true;\n"
                  "    case PURR_SHARD_SETTLED: {\n"
                  "        const uint32_t through = purr_read_u32(&r);\n        if (r.failed) return false;\n"
                  "        (void)purr_shard_told_settled(w, from, through);\n        return true;\n    }\n");
    }
    sb_put(o, "    case PURR_SHARD_UNLOAD: {\n"
              "        purr_entity scene;\n        scene.birth = purr_read_u64(&r);\n        scene.lineage = purr_read_u64(&r);\n"
              "        if (r.failed) return false;\n");
    if (has_scenes(prog, false)) sb_put(o, "        purr_shard_unload_members(w, scene);\n");
    else sb_put(o, "        (void)scene;\n");
    sb_put(o, "        return true;\n    }\n"
              "    case PURR_SHARD_ACK: {\n"
              "        const uint32_t through = purr_read_u32(&r);\n"
              "        if (r.failed) return false;\n        purr_shard_acknowledged(w, through);\n        return true;\n    }\n");
    sb_printf(o, "    case PURR_SHARD_PLAYER: {\n"
                 "        const uint8_t joined = purr_read_u8(&r);\n        const purr_player_id player = {purr_read_u32(&r)};\n"
                 "        const int32_t slot = purr_player_index(player);\n"
                 "        if (r.failed || joined > 1u || slot < 0 || slot >= (int32_t)PURR_GAME_PLAYERS) return false;\n"
                 "        const int32_t word = slot / 64;\n"
                 "        if (word >= purr_list_count(s->members)) {\n"
                 "            if (!joined) return true;\n"
                 "            purr_list_resize(&s->members, word + 1, 24u, PURR_IN_MATCH);\n"
                 "        }\n"
                 "        uint64_t *members = purr_list_at_mut(s->members, word, 24u);\n"
                 "        const uint64_t mask = UINT64_C(1) << ((uint32_t)slot & 63u);\n"
                 "        if (((*members & mask) != 0) == (joined != 0)) return true;\n"
                 "        *members ^= mask;\n"
                 "        if (joined) purr_cmd_send_%s(w, (purr_entity){0}, (%s){.player = player, .rejoined = purr_player_before(w, player)});\n"
                 "        else purr_cmd_send_%s(w, (purr_entity){0}, (%s){.player = player});\n"
                 "        return true;\n    }\n",
              type_cname(prog->player_joined), type_cname(prog->player_joined), type_cname(prog->player_left),
              type_cname(prog->player_left));
    // ROUTE: a player's home shard and what their machine follows, a record each
    // (the player, the home, how many, then each shard and match)
    sb_put(o, "    case PURR_SHARD_ROUTE: {\n"
              "        const uint32_t player = purr_read_u32(&r);\n        const uint32_t home = purr_read_u32(&r);\n"
              "        const uint32_t count = purr_read_u32(&r);\n"
              "        if (r.failed || count > (r.size - r.at) / 12u) return false;\n"
              "        const int32_t at = purr_shard_route_at(s->routes, (int64_t)player);\n"
              "        if (at >= 0) purr_shard_drop(&s->routes, at, 3 + 2 * (int32_t)purr_shard_long(s->routes, at + 2));\n"
              "        if (!count) return true;\n"
              "        purr_shard_push(&s->routes, (int64_t)player);\n        purr_shard_push(&s->routes, (int64_t)home);\n"
              "        purr_shard_push(&s->routes, (int64_t)count);\n"
              "        for (uint32_t i = 0; i < count; i++) {\n"
              "            purr_shard_push(&s->routes, (int64_t)purr_read_u32(&r));\n"
              "            purr_shard_push(&s->routes, (int64_t)purr_read_u64(&r));\n        }\n"
              "        return !r.failed;\n    }\n");
    sb_put(o, "    case PURR_SHARD_RETIRE: {\n"
              "        const uint32_t into = purr_read_u32(&r);\n"
              "        if (r.failed || into == (uint32_t)purr_shard_self(w) || into > INT32_MAX - 1u) return false;\n"
              "        s->into = (int32_t)into + 1;\n        return true;\n    }\n");
    sb_put(o, "    case PURR_SHARD_SINGLETON: {\n"
              "        const uint32_t i = purr_read_u32(&r);\n        purr_read_u32(&r);\n"
              "        if (r.failed || i >= PURR_SHARD_SINGLETONS || !purr_shard_take_singleton(w, &r, i, true)) return false;\n"
              "        s->singletons = (int64_t)((uint64_t)s->singletons | ((uint64_t)1 << i));\n"
              "        const purr_shard_ref mark = purr_shard_singleton_ref(i);\n"
              "        purr_shard_unask_ref(w, mark);\n"
              "        if (s->role != PURR_SHARD_ROOT_ROLE) purr_shard_pin(w, mark);\n"
              "        return true;\n    }\n"
              "    default: return false;\n    }\n}\n\n");
}

// What another shard asked for: lent once nothing here holds it (an entity, at the end of the tick); or
// asked of the shard that has it; or, gone, the asker is told so
static void gen_shard_lending(gen *g)
{
    sb *o = &g->c;
    const bool trees = g->prog->hierarchy[0] != 0;
    sb_printf(o, "PURR_HELPER void purr_shard_wait_to_lend(purr_world *w, const purr_shard_ref key, const int32_t asker)\n{\n"
              "    purr_writer r = {.grows = true};\n"
              "    purr_write_u32(&r, 44u);\n    purr_write_u32(&r, PURR_SHARD_LEND);\n"
              "    purr_shard_write_ref(&r, key);\n"
              "    purr_write_u32(&r, (uint32_t)w->Time.tick);\n    purr_write_u32(&r, (uint32_t)asker);\n    purr_write_u32(&r, 0u);\n"
              "    if (r.overflow) purr_out_of_memory();\n"
              "    purr_shard_bytes_append(&w->purr_shard_state.waits, r.data, r.size, PURR_IN_MATCH);\n    free(r.data);\n}\n\n"
              // Whether this shard keeps what it owns from a shard that asks for it, for now:
              // it's borrowed, or its own code that waits needs it, and the asker
              // comes after it. A shard with a lower number always gets what it
              // asks for, so code waiting on several shards' entities can't wait
              // on each other forever
              "PURR_HELPER bool purr_shard_keeps(const purr_world *w, const purr_shard_ref key, const int32_t asker)\n{\n"
              "%s}\n\n"
              // An entity asked for as a tick's messages are applied goes after that tick: it hears what they
              // said the match was told, and code that waited for it goes on, before it leaves
              "PURR_SHARD_FN void purr_shard_ask_of(purr_world *w, const purr_shard_ref key, const int32_t asker, const bool applying)\n{\n"
              "    const purr_entity e = key.entity;\n    if (key.singleton) {\n"
              "        if (!purr_shard_owned_ref(w, key) || purr_shard_keeps(w, key, asker)) purr_shard_wait_to_lend(w, key, asker);\n"
              "        else purr_shard_lend(w, key, asker);\n        return;\n    }\n"
              "    if (purr_entity_alive(&w->entities, e) && !purr_has_purr_ghost(w, e)) {\n"
              "        if (applying || purr_shard_keeps(w, key, asker)) purr_shard_wait_to_lend(w, key, asker);\n"
              "        else purr_shard_lend(w, key, asker);\n        return;\n    }\n"
              "    if (purr_entity_died_here(&w->entities, e) || purr_shard_find(w->purr_shard_state.gone, purr_shard_key(e), 1) >= 0) {\n"
              "        purr_writer m = purr_shard_begin(w, PURR_SHARD_GONE, true);\n"
              "        purr_write_u64(&m, e.birth);\n        purr_write_u64(&m, e.lineage);\n"
              "        purr_shard_post(w, PURR_SHARD_TO_SHARD, (uint32_t)asker, e, &m);\n        return;\n    }\n"
              // Another shard has it: the request goes on there, still the asker's
              "    purr_writer m = purr_shard_begin(w, PURR_SHARD_BORROW, true);\n"
              "    purr_write_u32(&m, (uint32_t)asker);\n    purr_write_u64(&m, e.birth);\n    purr_write_u64(&m, e.lineage);\n"
              "    purr_shard_post(w, PURR_SHARD_TO_OWNER, 0u, e, &m);\n}\n\n",
              trees ? "    if (asker <= purr_shard_self(w)) return false;\n"
                      "    if (key.singleton) return purr_shard_pinned(w, key) || purr_shard_find(w->purr_shard_state.held, key, 1) >= 0;\n"
                      "    uint32_t count; // Its tree goes whole\n    purr_entity *const kept = purr_shard_kept(w, &count);\n"
                      "    const bool keeps = purr_shard_kept_has(kept, count, purr_shard_top(w, key.entity));\n"
                      "    free(kept);\n    return keeps;\n"
                    : "    return asker > purr_shard_self(w) && (purr_shard_pinned(w, key) || purr_shard_find(w->purr_shard_state.held, key, 1) >= 0);\n");
}

// After each tick: what code that waited touched is asked for, what others
// asked for is lent once it can be, what was borrowed goes back once nothing
// held it a while, and entities that left this shard's region move
static void gen_shard_after(gen *g)
{
    sb *o = &g->c;
    // What acts on what (Shards.Together and Apart): the last run's, sorted so the
    // shard's list comes out the same whatever order its threads said them in,
    // summed into it; a pair is gone at 0, and when neither is here
    sb_put(o, "static int purr_shard_pair_order(const void *x, const void *y)\n{\n"
              "    const purr_shard_pair *p = x, *q = y;\n"
              "    const int a = purr_entity_compare(p->a, q->a);\n    if (a) return a;\n"
              "    const int b = purr_entity_compare(p->b, q->b);\n    if (b) return b;\n"
              "    if (p->delta != q->delta) return p->delta < q->delta ? -1 : 1;\n"
              "    return 0;\n}\n\n"
              "PURR_SHARD_FN void purr_shard_touching(purr_world *w, const purr_shard_tick *t)\n{\n"
              "    purr_shard_state *s = &w->purr_shard_state;\n"
              "    if (t->pair_count) {\n"
              "        purr_shard_pair *pairs = malloc((size_t)t->pair_count * sizeof *pairs);\n"
              "        if (!pairs) purr_out_of_memory();\n"
              "        for (uint32_t i = 0; i < t->pair_count; i++) {\n"
              "            pairs[i] = t->pairs[i];\n"
              "            if (purr_entity_compare(pairs[i].b, pairs[i].a) < 0) {\n"
              "                pairs[i].a = t->pairs[i].b;\n                pairs[i].b = t->pairs[i].a;\n            }\n        }\n"
              "        qsort(pairs, t->pair_count, sizeof *pairs, purr_shard_pair_order);\n"
              "        for (uint32_t i = 0; i < t->pair_count; i++) {\n"
              "            const purr_shard_ref a = purr_shard_key(pairs[i].a), b = purr_shard_key(pairs[i].b);\n"
              "            int32_t at = -1;\n"
              "            for (int32_t k = 0; k + 3 <= purr_list_count(s->touching) && at < 0; k += 3) {\n"
              "                if (!purr_shard_ref_compare(purr_shard_ref_at(s->touching, k), a) && !purr_shard_ref_compare(purr_shard_ref_at(s->touching, k + 1), b)) at = k;\n            }\n"
              "            if (at >= 0) *(int64_t *)purr_list_at_mut(s->touching, at + 2, 24u) += pairs[i].delta;\n"
              "            else if (pairs[i].delta > 0) {\n"
              "                purr_shard_push_ref(&s->touching, a);\n                purr_shard_push_ref(&s->touching, b);\n"
              "                purr_shard_push(&s->touching, pairs[i].delta);\n            }\n        }\n"
              "        free(pairs);\n    }\n"
              "    for (int32_t k = purr_list_count(s->touching) - 3; k >= 0; k -= 3) {\n"
              "        const purr_entity a = purr_shard_unkey(purr_shard_ref_at(s->touching, k));\n"
              "        const purr_entity b = purr_shard_unkey(purr_shard_ref_at(s->touching, k + 1));\n"
              "        if (purr_shard_long(s->touching, k + 2) > 0\n"
              "            && (purr_entity_alive(&w->entities, a) || purr_entity_alive(&w->entities, b))) continue;\n"
              "        purr_shard_drop(&s->touching, k, 3);\n    }\n}\n\n");
    sb_put(o, "static int purr_shard_span_order(const void *x, const void *y)\n{\n"
              "    const purr_entity a = ((const purr_shard_span *)x)->e, b = ((const purr_shard_span *)y)->e;\n"
              "    return purr_entity_compare(a, b);\n}\n\n"
              "PURR_SHARD_FN void purr_shard_spanning(purr_world *w, const purr_shard_tick *t)\n{\n"
              "    purr_shard_state *s = &w->purr_shard_state;\n"
              "    purr_list_clear(&s->spanned, 24u);\n    purr_list_clear(&s->spans, 8u);\n"
              "    if (!t->span_count) return;\n"
              "    purr_shard_span *spans = malloc((size_t)t->span_count * sizeof *spans);\n"
              "    if (!spans) purr_out_of_memory();\n"
              "    memcpy(spans, t->spans, (size_t)t->span_count * sizeof *spans);\n"
              "    qsort(spans, t->span_count, sizeof *spans, purr_shard_span_order);\n"
              "    for (uint32_t i = 0; i < t->span_count;) {\n"
              "        purr_shard_span span = spans[i];\n"
              "        uint32_t next = i + 1u;\n"
              "        for (; next < t->span_count && purr_entity_equal(spans[next].e, span.e); next++) {\n"
              "            for (uint32_t k = 0; k < 3u; k++) {\n"
              "                if (spans[next].lo[k] < span.lo[k]) span.lo[k] = spans[next].lo[k];\n"
              "                if (spans[next].hi[k] > span.hi[k]) span.hi[k] = spans[next].hi[k];\n            }\n        }\n"
              "        i = next;\n"
              "        double p[3];\n"
              "        if (!purr_entity_alive(&w->entities, span.e) || !purr_shard_where(w, span.e, p)) continue;\n"
              "        bool past = false; // What its position shares already, within reach of it, needs no span\n"
              "        for (uint32_t k = 0; k < PURR_SHARD_DIMS; k++) {\n"
              "            past |= span.lo[k] < p[k] - PURR_SHARD_REACH || span.hi[k] > p[k] + PURR_SHARD_REACH;\n        }\n"
              "        if (!past) continue;\n"
              "        purr_shard_push_ref(&s->spanned, purr_shard_key(span.e));\n"
              "        for (uint32_t k = 0; k < 3u; k++) *(double *)purr_list_add(&s->spans, 8u, PURR_IN_MATCH) = span.lo[k];\n"
              "        for (uint32_t k = 0; k < 3u; k++) *(double *)purr_list_add(&s->spans, 8u, PURR_IN_MATCH) = span.hi[k];\n    }\n"
              "    free(spans);\n}\n\n");
    sb_put(o, "PURR_SHARD_FN void purr_shard_after(purr_world *w, const purr_shard_tick *t)\n{\n"
              "    purr_shard_state *s = &w->purr_shard_state;\n"
              "    if (!s->shard) return;\n");
    // What it has to tell of the last few ticks, ahead of a singleton that goes: its next shard's changes come after its own
    if (shard_pack_kind(g->prog, NULL)) sb_put(o, "    if (s->due <= w->Time.tick) purr_shard_pack_go(w);\n");
    sb_put(o, "    purr_shard_touching(w, t);\n"
              "    purr_shard_spanning(w, t); // What reaches past its position, for the border\n"
              "    purr_shard_send_shared(w); // What its code wrote of the root's settings goes to the root\n"
              // What its code that waits needs: the entities it ran for, and what they touched
              "    purr_list_clear(&s->held, 24u);\n"
              "    for (uint32_t i = 0; i < t->skip_count; i++) {\n"
              "        const purr_shard_ref both[2] = {purr_shard_key(t->skip[i].entity), t->skip[i].touched};\n"
              "        for (uint32_t k = 0; k < 2u; k++) {\n"
              "            if ((!purr_entity_is_null(both[k].entity) || both[k].singleton) && purr_shard_find(s->held, both[k], 1) < 0) {\n"
              "                purr_shard_push_ref(&s->held, both[k]);\n            }\n        }\n    }\n"
              "    if (purr_list_count(s->waits)) {\n"
              "        uint32_t size;\n        bool copied;\n"
              "        const uint8_t *flat = purr_shard_bytes_flat(s->waits, &size, &copied);\n"
              "        for (uint32_t at = 0; at + 4u <= size;) {\n"
              "            purr_reader r = {flat + at, size - at, 0, false};\n"
              "            const uint32_t record = purr_read_u32(&r);\n"
              "            if (record < 4u || record > size - at) break;\n"
              "            if (purr_read_u32(&r) != PURR_SHARD_LEND) {\n"
              "                purr_entity e;\n                e.birth = purr_read_u64(&r);\n                e.lineage = purr_read_u64(&r);\n"
              "                purr_read_u32(&r);\n                purr_read_u32(&r);\n"
              "                const uint32_t needs = purr_read_u32(&r);\n"
              "                purr_shard_ref key = purr_shard_key(e);\n                for (uint32_t k = 0; k <= needs && !r.failed; k++) {\n"
              "                    if (k) key = purr_shard_read_ref(&r);\n"
              "                    if (!r.failed && (!purr_entity_is_null(key.entity) || key.singleton) && purr_shard_find(s->held, key, 1) < 0) {\n"
              "                        purr_shard_push_ref(&s->held, key);\n                    }\n                }\n            }\n"
              "            at += record;\n        }\n"
              "        purr_shard_bytes_done(s->waits, flat, copied);\n    }\n");
    // What its code that waits touched, asked for
    sb_put(o, "    for (int32_t i = 0; i < purr_list_count(s->held); i++) {\n"
              "        const purr_shard_ref key = purr_shard_ref_at(s->held, i);\n        const purr_entity e = key.entity;\n"
              "        if (purr_shard_owned_ref(w, key) || purr_shard_requested(w, key)) continue;\n"
              "        purr_shard_requested_now(w, key);\n"
              "        if (key.singleton) {\n"
              "            purr_writer m = purr_shard_begin(w, PURR_SHARD_BORROW_SINGLETON, true);\n"
              "            purr_write_u32(&m, (uint32_t)purr_shard_self(w));\n            purr_write_u32(&m, (uint32_t)(key.singleton - 1u));\n"
              "            purr_shard_post(w, PURR_SHARD_TO_SHARD, PURR_SHARD_ROOT, (purr_entity){0}, &m);\n"
              "        } else {\n"
              "            purr_writer m = purr_shard_begin(w, PURR_SHARD_BORROW, true);\n"
              "            purr_write_u32(&m, (uint32_t)purr_shard_self(w));\n"
              "            purr_write_u64(&m, e.birth);\n            purr_write_u64(&m, e.lineage);\n"
              "            purr_shard_post(w, PURR_SHARD_TO_OWNER, 0u, e, &m);\n        }\n    }\n");
    // Requests waiting to be lent, in the order they came
    sb_put(o, "    if (purr_list_count(s->waits)) {\n"
              "        uint32_t size;\n        bool copied;\n"
              "        const uint8_t *flat = purr_shard_bytes_flat(s->waits, &size, &copied);\n"
              "        uint8_t *all = malloc(size ? size : 1u);\n        if (!all) purr_out_of_memory();\n"
              "        memcpy(all, flat, size);\n        purr_shard_bytes_done(s->waits, flat, copied);\n"
              "        purr_writer keep = {.grows = true};\n        bool lent = false;\n"
              "        for (uint32_t at = 0; at + 4u <= size;) {\n"
              "            purr_reader r = {all + at, size - at, 0, false};\n"
              "            const uint32_t record = purr_read_u32(&r);\n"
              "            if (record < 4u || record > size - at) break;\n"
              "            const uint32_t code = purr_read_u32(&r);\n"
              "            const purr_shard_ref key = code == PURR_SHARD_LEND ? purr_shard_read_ref(&r) : (purr_shard_ref){0};\n"
              "            if (code != PURR_SHARD_LEND) { purr_read_u64(&r); purr_read_u64(&r); }\n"
              "            purr_read_u32(&r);\n            const int32_t asker = (int32_t)purr_read_u32(&r);\n"
              "            const bool held = purr_shard_owned_ref(w, key) && purr_shard_keeps(w, key, asker);\n"
              "            if (code == PURR_SHARD_LEND && !r.failed && !held && (!key.singleton || purr_shard_owned_ref(w, key))) {\n"
              "                lent = true;\n"
              "                purr_shard_ask_of(w, key, asker, false);\n"
              "            } else purr_write_bytes(&keep, all + at, record);\n"
              "            at += record;\n        }\n"
              "        if (lent) {\n"
              "            uint32_t added;\n            bool more;\n"
              "            const uint8_t *now = purr_shard_bytes_flat(s->waits, &added, &more);\n"
              // What lending put in waits meanwhile stays, after what was kept
              "            if (added > size) purr_write_bytes(&keep, now + size, added - size);\n"
              "            purr_shard_bytes_done(s->waits, now, more);\n"
              "            if (keep.overflow) purr_out_of_memory();\n"
              "            purr_shard_bytes_set(&s->waits, keep.data, keep.size, PURR_IN_MATCH);\n        }\n"
              "        free(keep.data);\n        free(all);\n    }\n"
              // Borrowed singletons go back to the root once nothing held them a while
              "    for (int32_t at = 0; at + 2 <= purr_list_count(s->pins);) {\n"
              "        const purr_shard_ref key = purr_shard_ref_at(s->pins, at);\n"
              "        if (purr_shard_long(s->pins, at + 1) > (int64_t)w->Time.tick) { at += 2; continue; }\n"
              "        purr_shard_drop(&s->pins, at, 2);\n"
              "        if (key.singleton && s->role != PURR_SHARD_ROOT_ROLE && purr_shard_owned_ref(w, key)) purr_shard_lend(w, key, PURR_SHARD_ROOT);\n"
              "    }\n"
              "    purr_shard_handoff(w);\n"
              "    for (int32_t at = purr_list_count(s->asked) - 2; at >= 0; at -= 2) {\n"
              "        const purr_shard_ref key = purr_shard_ref_at(s->asked, at);\n"
              "        const uint32_t since = (uint32_t)purr_shard_long(s->asked, at + 1);\n"
              "        if (purr_shard_find(s->held, key, 1) < 0 || (uint32_t)w->Time.tick - since >= PURR_SHARD_PIN_TICKS)\n"
              "            purr_shard_drop(&s->asked, at, 2);\n"
              "    }\n}\n\n");
}

// What the runtime asks of a world (purr_shard_game)
static void gen_shard_queries(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const int ghost = prog->shard_ghost->index;
    // Whether an entity reaches into `box` past its position (Shards.Spans, as its shard kept it this tick)
    sb_put(o, "PURR_SHARD_FN bool purr_shard_spans_into(const purr_world *w, const purr_entity e, const purr_shard_box *box)\n{\n"
              "    const purr_shard_state *s = &w->purr_shard_state;\n"
              "    const int32_t at = purr_shard_find(s->spanned, purr_shard_key(e), 1);\n"
              "    if (at < 0) return false;\n"
              "    for (int32_t k = 0; k < (int32_t)PURR_SHARD_DIMS; k++) {\n"
              "        const double lo = *(const double *)purr_list_at(s->spans, at * 6 + k, 8u);\n"
              "        const double hi = *(const double *)purr_list_at(s->spans, at * 6 + 3 + k, 8u);\n"
              "        if (!(lo < box->hi[k] && hi >= box->lo[k])) return false;\n    }\n"
              "    return true;\n}\n\n");
    // ...and whether an entity is near `box`: its position in it, or its span reaching it
    sb_put(o, "PURR_SHARD_FN bool purr_shard_near(const purr_world *w, const purr_entity e, const purr_shard_box *box, bool *placed)\n{\n"
              "    double p[3];\n    *placed = purr_shard_where(w, e, p);\n"
              "    return (*placed && purr_shard_box_holds(box, p, PURR_SHARD_DIMS)) || purr_shard_spans_into(w, e, box);\n}\n\n");
    // The trees this shard owns near `box`: on the root, the ones with no position too, and elsewhere one with
    // no position that goes with an entity near it (a part with its body)
    sb_put(o, "PURR_SHARD_FN void purr_shard_border(const void *world, const purr_shard_box *box, purr_shard_each each, void *context)\n{\n"
              "    const purr_world *w = world;\n    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);\n"
              "    const bool root = purr_shard_root(w);\n    (void)root;\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    for (uint32_t row = 0; row < w->%s.count; row++) {\n", arch_name(g, a));
        sb_printf(o, "        if (purr_row_gone(%s)) continue; // A hole (purr_table_remove)\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        sb_printf(o, "        if (%s) continue;\n", presence_cell(g, "w", a, ghost, "row", false));
        sb_printf(o, "        const purr_entity e = *%s;\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        if (prog->hierarchy[0]) sb_put(o, "        if (!purr_entity_is_null(purr_parent_of(w, e))) continue;\n");
        sb_put(o, "        bool placed;\n        bool near = purr_shard_near(w, e, box, &placed);\n");
        sb named = {0};
        if (!shard_placed(g, a)) shard_named(g, a, &named);
        if (named.len) { // With no position: near where what it goes with is
            sb_printf(o, "        if (!near && !placed && !root) {\n"
                         "            const purr_entity first = %spurr_shard_first_named_%d(w, e, true)%s;\n"
                         "            bool first_placed;\n"
                         "            near = !purr_entity_is_null(first) && purr_shard_near(w, first, box, &first_placed);\n        }\n",
                      prog->hierarchy[0] ? "purr_shard_top(w, " : "", a, prog->hierarchy[0] ? ")" : "");
        }
        sb_put(o, "        if (!near && (placed || !root)) continue;\n"
                  "        purr_writer out = {.grows = true};\n        purr_shard_put_tree(&out, w, e);\n"
                  "        if (out.overflow) purr_out_of_memory();\n"
                  "        each(context, e, out.data, out.size);\n        free(out.data);\n    }\n");
    }
    sb_put(o, "}\n\n");
    // Owned entities: how many, and the box around their positions
    sb_put(o, "PURR_SHARD_FN uint32_t purr_shard_load(const void *world, purr_shard_box *box)\n{\n"
              "    const purr_world *w = world;\n    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);\n"
              "    uint32_t count = 0;\n"
              "    for (uint32_t k = 0; k < 3u; k++) { box->lo[k] = 0.0; box->hi[k] = 0.0; }\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    for (uint32_t row = 0; row < w->%s.count; row++) {\n", arch_name(g, a));
        sb_printf(o, "        if (purr_row_gone(%s)) continue; // A hole (purr_table_remove)\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        sb_printf(o, "        if (%s) continue;\n", presence_cell(g, "w", a, ghost, "row", false));
        sb_printf(o, "        const purr_entity e = *%s;\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        sb_put(o, "        double p[3];\n        const bool placed = purr_shard_where(w, e, p);\n"
                  "        if (placed) {\n"
                  "            for (uint32_t k = 0; k < 3u; k++) {\n"
                  "                if (!count || p[k] < box->lo[k]) box->lo[k] = p[k];\n"
                  "                if (!count || p[k] > box->hi[k]) box->hi[k] = p[k];\n            }\n        }\n"
                  "        count++;\n    }\n");
    }
    sb_put(o, "    return count;\n}\n\n");
    sb_put(o, "PURR_SHARD_FN uint32_t purr_shard_sample(const void *world, const uint32_t stride, double (*out)[3], const uint32_t capacity)\n{\n"
              "    const purr_world *w = world;\n    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);\n"
              "    uint32_t seen = 0, count = 0;\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    for (uint32_t row = 0; row < w->%s.count && count < capacity; row++) {\n", arch_name(g, a));
        sb_printf(o, "        if (purr_row_gone(%s)) continue; // A hole (purr_table_remove)\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        sb_printf(o, "        if (%s) continue;\n", presence_cell(g, "w", a, ghost, "row", false));
        sb_printf(o, "        const purr_entity e = *%s;\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        sb_put(o, "        double p[3];\n        if (!purr_shard_where(w, e, p)) continue;\n"
                  "        if (stride > 1u && seen++ % stride) continue;\n"
                  "        memcpy(out[count++], p, sizeof p);\n    }\n");
    }
    sb_put(o, "    return count;\n}\n\n");
    // Each player owning entities here: how many, and where
    sb_put(o, "PURR_SHARD_FN uint32_t purr_shard_presence_of(const void *world, purr_shard_presence *out, const uint32_t capacity)\n{\n"
              "    const purr_world *w = world;\n    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);\n"
              "    uint32_t count = 0;\n    (void)out;\n    (void)capacity;\n");
    if (shard_uses(prog, prog->owner)) {
        const char *owner = type_cname(prog->owner);
        const char *player = field_cname(&prog->owner->fields.items[0]);
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (arch_local(g, a) || !arch_stores(g, a, prog->owner->index)) continue;
            sb_printf(o, "    for (uint32_t row = 0; row < w->%s.count; row++) {\n", arch_name(g, a));
            sb_printf(o, "        if (purr_row_gone(%s)) continue; // A hole (purr_table_remove)\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
            sb_printf(o, "        if (%s) continue;\n", presence_cell(g, "w", a, ghost, "row", false));
            if (comp_sparse(g, prog->owner->index)) sb_printf(o, "        if (!%s) continue;\n", presence_cell(g, "w", a, prog->owner->index, "row", false));
            sb_printf(o, "        const purr_entity e = *%s;\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
            sb_printf(o, "        const %s owner = purr_get_%s(w, e);\n", owner, owner);
            sb_printf(o, "        if (!owner.%s.id) continue;\n", player);
            if (prog->hierarchy[0]) { // One on a cart is where the cart is, and goes with it if that's the player's too
                sb_printf(o, "        double p[3];\n        const purr_entity top = purr_shard_top(w, e);\n"
                             "        const bool placed = purr_shard_where(w, top, p)\n"
                             "            && (purr_entity_equal(top, e) || !purr_has_%s(w, top) || purr_get_%s(w, top).%s.id != owner.%s.id);\n",
                          owner, owner, player, player);
            } else sb_put(o, "        double p[3];\n        const bool placed = purr_shard_where(w, e, p);\n");
            sb_put(o, "        uint32_t i = 0;\n");
            sb_printf(o, "        while (i < count && i < capacity && out[i].player.id != owner.%s.id) i++;\n", player);
            sb_printf(o, "        if (i == count) {\n            if (count < capacity) out[count] = (purr_shard_presence){owner.%s, 0u, {{0}, {0}}};\n"
                         "            count++;\n        }\n", player);
            sb_put(o, "        if (i >= capacity) continue;\n"
                      "        if (placed) {\n"
                      "            for (uint32_t k = 0; k < 3u; k++) {\n"
                      "                if (!out[i].count || p[k] < out[i].box.lo[k]) out[i].box.lo[k] = p[k];\n"
                      "                if (!out[i].count || p[k] > out[i].box.hi[k]) out[i].box.hi[k] = p[k];\n            }\n"
                      "            out[i].count++;\n        }\n    }\n");
        }
    }
    sb_put(o, "    return count;\n}\n\n");
    sb_put(o, "PURR_SHARD_FN void purr_shard_ghosts_of(const void *world, void (*each)(void *context, purr_entity e, int32_t source),\n"
              "                                       void *context)\n{\n"
              "    const purr_world *w = world;\n    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    for (uint32_t row = 0; row < w->%s.count; row++) {\n", arch_name(g, a));
        sb_printf(o, "        if (purr_row_gone(%s)) continue; // A hole (purr_table_remove)\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        sb_printf(o, "        if (!%s) continue;\n", presence_cell(g, "w", a, ghost, "row", false));
        sb_printf(o, "        const purr_entity e = *%s;\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        if (prog->hierarchy[0]) sb_put(o, "        if (!purr_entity_is_null(purr_parent_of(w, e))) continue;\n");
        sb_put(o, "        each(context, e, purr_get_purr_ghost(w, e).source);\n    }\n");
    }
    sb_put(o, "}\n\n");
    sb_put(o, "PURR_SHARD_FN void purr_shard_owned_of(const void *world, void (*each)(void *context, purr_entity e), void *context)\n{\n"
              "    const purr_world *w = world;\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    for (uint32_t row = 0; row < w->%s.count; row++) {\n", arch_name(g, a));
        sb_printf(o, "        if (purr_row_gone(%s)) continue; // A hole (purr_table_remove)\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        sb_printf(o, "        if (!%s) each(context, *%s);\n    }\n", presence_cell(g, "w", a, ghost, "row", false),
                  arch_cell(g, "w", a, 0, "purr_entity", "row", false));
    }
    sb_put(o, "}\n\n");
    sb_put(o, "PURR_SHARD_FN void purr_shard_taken_of(const void *world, void (*each)(void *context, uint32_t shard, uint32_t number), void *context)\n{\n"
              "    const purr_world *w = world;\n    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);\n"
              "    const purr_list heard = w->purr_shard_state.heard;\n"
              "    for (int32_t i = 0; i + 2 <= purr_list_count(heard); i += 2)\n"
              "        each(context, (uint32_t)purr_shard_long(heard, i), (uint32_t)purr_shard_long(heard, i + 1));\n}\n\n");
    sb_put(o, "PURR_SHARD_FN uint32_t purr_shard_sent_of(const void *world)\n{\n"
              "    return (uint32_t)((const purr_world *)world)->purr_shard_state.sent;\n}\n\n");
    sb_put(o, "PURR_SHARD_FN uint32_t purr_shard_route_of(const void *world, const purr_player_id player, uint32_t *home,\n"
              "                                          purr_shard_link *out, const uint32_t capacity)\n{\n"
              "    const purr_world *w = world;\n    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);\n"
              "    const purr_list routes = w->purr_shard_state.routes;\n"
              "    const int32_t at = purr_shard_route_at(routes, (int64_t)player.id);\n"
              "    if (at < 0) return 0u;\n"
              "    *home = (uint32_t)purr_shard_long(routes, at + 1);\n"
              "    const uint32_t count = (uint32_t)purr_shard_long(routes, at + 2);\n"
              "    for (uint32_t i = 0; i < count && i < capacity; i++) {\n"
              "        out[i].shard = (uint32_t)purr_shard_long(routes, at + 3 + 2 * (int32_t)i);\n"
              "        out[i].match = (uint64_t)purr_shard_long(routes, at + 4 + 2 * (int32_t)i);\n    }\n"
              "    return count;\n}\n\n");
    // The regions, as a machine watching an area finds the shards owning it
    sb_put(o, "PURR_SHARD_FN uint32_t purr_shard_regions_of(const void *world, purr_shard_region *out, const uint32_t capacity)\n{\n"
              "    const purr_world *w = world;\n    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);\n"
              "    const purr_shard_state *s = &w->purr_shard_state;\n"
              "    const uint32_t count = (uint32_t)(purr_list_count(s->regions) / 7);\n"
              "    for (uint32_t i = 0; i < count && i < capacity; i++) {\n"
              "        const int32_t at = (int32_t)(i * 7u);\n"
              "        out[i].shard = (uint32_t)*(const double *)purr_list_at(s->regions, at, 8u);\n"
              "        for (int32_t k = 0; k < 3; k++) {\n"
              "            out[i].box.lo[k] = *(const double *)purr_list_at(s->regions, at + 1 + k, 8u);\n"
              "            out[i].box.hi[k] = *(const double *)purr_list_at(s->regions, at + 4 + k, 8u);\n        }\n"
              "        out[i].match = (uint64_t)purr_shard_long(s->matches, (int32_t)i);\n    }\n"
              "    return count;\n}\n\n");
    sb_put(o, "PURR_SHARD_FN void purr_shard_status_of(const void *world, purr_shard_status *out)\n{\n"
              "    const purr_world *w = world;\n    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);\n"
              "    const purr_shard_state *s = &w->purr_shard_state;\n"
              "    memset(out, 0, sizeof *out);\n"
              "    out->id = s->shard - 1;\n    out->role = (uint32_t)s->role;\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    for (uint32_t row = 0; row < w->%s.count; row++) {\n", arch_name(g, a));
        sb_printf(o, "        if (purr_row_gone(%s)) continue; // A hole (purr_table_remove)\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        sb_printf(o, "        if (%s) out->ghosts++;\n        else out->owned++;\n    }\n", presence_cell(g, "w", a, ghost, "row", false));
    }
    sb_put(o, "    out->outbox = purr_list_count(s->pack) != 0; // The next one\n"
              "    uint32_t size;\n    bool copied;\n"
              "    const uint8_t *flat = purr_shard_bytes_flat(s->waits, &size, &copied);\n"
              "    for (uint32_t at = 0; at + 8u <= size;) {\n"
              "        purr_reader r = {flat + at, size - at, 0, false};\n"
              "        const uint32_t record = purr_read_u32(&r);\n"
              "        if (record < 8u || record > size - at) break;\n"
              "        if (purr_read_u32(&r) == PURR_SHARD_LEND) out->lent++;\n        else out->waiting++;\n"
              "        at += record;\n    }\n"
              "    purr_shard_bytes_done(s->waits, flat, copied);\n"
              "    flat = purr_shard_bytes_flat(s->outbox, &size, &copied);\n"
              "    purr_reader r = {flat, size, 0, false};\n    purr_shard_outgoing m;\n"
              "    while (purr_shard_next_outgoing(&r, &m)) out->outbox++;\n"
              "    purr_shard_bytes_done(s->outbox, flat, copied);\n"
              "    if (s->into) { // Retiring: the singletons it borrowed go back before it ends\n"
              "        for (uint64_t has = (uint64_t)s->singletons; has; has &= has - 1u) out->lent++;\n    }\n"
              "    out->identity_clock = w->purr_identity_clock;\n}\n\n");
}

// Read a neighbour's own row directly. Never import its ghost tag, prediction tag or native handles.
static void gen_shard_pull(gen *g)
{
    const program *p = g->prog;
    sb *o = &g->c;
    sb_put(o, "PURR_SHARD_FN void purr_shard_held(const void *world, void (*each)(void *, purr_entity, int32_t), void *context)\n{\n"
              "    const purr_world *w = world;\n"
              "    for (uint32_t a = 0; a < PURR_ARCHETYPE_COUNT; a++) {\n"
              "        const uint32_t col = purr_comp_col_purr_ghost[a];\n"
              "        if (col == UINT16_MAX) continue;\n"
              "        const purr_table *t = purr_arch_table_c(w, a);\n"
              "        const purr_columns *cols = purr_arches[a].columns;\n"
              "        for (uint32_t c = 0; c < t->chunks; c++) {\n"
              "            const uint8_t *tags = purr_table_column(t, cols, c, col - 1u);\n"
              "            const uint32_t n = purr_table_rows(t, cols->shift, c);\n"
              "            const purr_entity *es = purr_table_column(t, cols, c, 0);\n"
              "            const int32_t *from = purr_table_column(t, cols, c, col);\n"
              "            for (const uint8_t *p = tags; (p = memchr(p, 1, (size_t)(tags + n - p))) != NULL; p++) {\n"
              "                const uint32_t i = (uint32_t)(p - tags);\n"
              "                if (!purr_row_gone(es + i)) each(context, es[i], from[i]);\n"
              "            }\n        }\n    }\n}\n\n");
    if (p->hierarchy[0]) { // Each world's links are on its own heap
        sb_put(o, "// Whether an entity is linked in its tree here as it is at home\n"
                  "PURR_HELPER bool purr_shard_linked_as(const purr_world *w, const purr_world *s, const purr_entity e)\n{\n"
                  "    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH];\n"
                  "    purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&w->heap;\n"
                  "    const purr_hierarchy_node here = purr_hierarchy_get(w, e);\n"
                  "    purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&s->heap;\n"
                  "    const purr_hierarchy_node there = purr_hierarchy_get(s, e);\n"
                  "    purr_world_heaps[PURR_IN_MATCH] = match;\n"
                  "    return !memcmp(&here, &there, sizeof here);\n}\n\n");
    }
    const bool fars = p->hierarchy[0] && predicts_near(g) && comp_stored_count(g, p->predict_far->index);
    sb_printf(o, "// The tree an entity is in at home, whole, as a copy here%s\n"
              "PURR_HELPER bool purr_shard_pull_tree(purr_world *w, const purr_world *s, const purr_entity e, const uint32_t source)\n{\n"
              "    purr_writer tree = {.grows = true};\n"
              "    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH];\n"
              "    purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&s->heap;\n",
              fars ? ". False where anything of it is far, here or there: that stands\n// still as it was confirmed, so the rest of the tree has to" : "");
    if (p->hierarchy[0]) {
        sb_put(o, "    const purr_entity root = purr_shard_top(s, e);\n");
        if (fars) {
            sb_put(o, "    uint64_t left = purr_shard_tree_links(s);\n"
                      "    for (purr_entity m = root; !purr_entity_is_null(m); m = purr_shard_tree_next(s, m, root, &left)) {\n"
                      "        if (!purr_has_purr_far(s, m) && !purr_has_purr_far(w, m)) continue;\n"
                      "        purr_world_heaps[PURR_IN_MATCH] = match;\n        return false;\n    }\n");
        }
    }
    sb_printf(o, "    purr_shard_put_tree(&tree, s, %s);\n", p->hierarchy[0] ? "root" : "e");
    sb_put(o, "    if (tree.overflow) purr_out_of_memory();\n"
              "    purr_world_heaps[PURR_IN_MATCH] = &w->heap;\n"
              "    purr_reader in = {tree.data, tree.size, 0, false};\n"
              "    const bool took = purr_shard_take_tree(w, &in, true, (int32_t)source, NULL);\n"
              "    purr_world_heaps[PURR_IN_MATCH] = match;\n"
              "    free(tree.data);\n    return took;\n}\n\n");
    sb_put(o, "PURR_SHARD_FN int purr_shard_pull(void *to, const void *here, const void *home, purr_entity e, uint32_t source)\n{\n"
              "    const purr_world *w = here, *s = home;\n"
              "    const purr_location x = purr_entity_location(&w->entities, e), y = purr_entity_location(&s->entities, e);\n"
              "    if (x.archetype >= PURR_ARCHETYPE_COUNT || y.archetype != x.archetype || !purr_has_purr_ghost_at(w, x)\n"
              "        || (uint32_t)purr_get_purr_ghost(w, e).source != source || purr_has_purr_ghost_at(s, y)) return -1;\n"
              "    const uint32_t a = x.archetype, ghost = purr_comp_col_purr_ghost[a];\n");
    if (predicts_near(g) && comp_stored_count(g, p->predict_far->index)) {
        sb_put(o, "    if (to && (purr_has_purr_far_at(w, x) || purr_has_purr_far_at(s, y))) return -1;\n"
                  "    const uint32_t far = purr_comp_col_purr_far[a];\n");
    } else sb_put(o, "    const uint32_t far = UINT16_MAX;\n");
    if (p->hierarchy[0]) sb_put(o, "    if (!purr_shard_linked_as(w, s, e)) return !to || purr_shard_pull_tree(to, s, e, source) ? 1 : -1;\n");
    sb_put(o, "    const purr_table *left = purr_arch_table_c(w, a), *right = purr_arch_table_c(s, a);\n"
              "    const purr_columns *cols = purr_arches[a].columns;\n"
              "    const uint32_t snaps = purr_entity_snaps(&s->entities, e);\n"
              "    bool changed = snaps != purr_entity_snaps(&w->entities, e);\n"
              "    if (to && changed) purr_entity_set_snaps(&((purr_world *)to)->entities, e, snaps);\n");
    // Heap handles are relative to a world. Retag the borrowed values, then own a copy here.
    for (int c = 0; c < p->components.count; c++) {
        const decl *d = p->components.items[c];
        if (d->is_local || !comp_stored_count(g, c) || !decl_has_text(d)) continue;
        const char *name = type_cname(d);
        sb_printf(o, "    if (to && purr_comp_col_%s[a] != UINT16_MAX) {\n"
                     "        %s before, value = {0};\n"
                     "        const bool had = purr_load_%s_at(w, x, &before), has = purr_load_%s_at(s, y, &value);\n"
                     "        if (had || has) {\n"
                     "            const uint64_t mark = purr_scratch_mark();\n"
                     "            purr_heaps *match = purr_world_heaps[PURR_IN_MATCH], *verified = purr_world_heaps[PURR_IN_VERIFIED];\n"
                     "            purr_text_use(&((purr_world *)to)->heap, purr_world_heaps[PURR_IN_LOCAL]);\n"
                     "            purr_text_use_verified(&s->heap);\n"
                     "            if (had) purr_release_%s(&before, PURR_IN_MATCH);\n"
                     "            if (has) {\n", name, name, name, name, name);
        for (int i = 0; i < d->fields.count; i++) {
            if (d->fields.items[i].native) sb_printf(o, "                value.%s = 0;\n", field_cname(&d->fields.items[i]));
        }
        gen_confirmed_copy(o, d, "value", "                ");
        sb_printf(o, "                purr_own_%s(&value, PURR_IN_MATCH);\n            }\n"
                     "            purr_table_scatter(purr_arch_table(to, a), cols, x.row, purr_comp_col_%s[a], %du, %du, &value);\n"
                     "            purr_text_use(match, purr_world_heaps[PURR_IN_LOCAL]);\n"
                     "            purr_text_use_verified(verified);\n"
                     "            purr_scratch_reset(mark);\n"
                     "            changed = true;\n        }\n    }\n", name, name, comp_lanes(d), comp_width(d));
    }
    sb_put(o, "    for (uint32_t col = 1; col < cols->count; col++) {\n"
              "        if (col == ghost || col + 1u == ghost || col == far || col + 1u == far) continue;\n");
    for (int c = 0; c < p->components.count; c++) {
        const decl *d = p->components.items[c];
        if (d->is_local || !comp_stored_count(g, c) || !comp_lanes(d)) continue;
        if (decl_has_text(d)) {
            sb_printf(o, "        if (col - (uint32_t)purr_comp_col_%s[a] < %du) continue;\n", type_cname(d), comp_lanes(d));
        } else for (int i = 0; i < d->fields.count; i++) {
            const field *f = &d->fields.items[i];
            if (!f->native) continue;
            const int off = writes_field_offset(d, f), width = comp_width(d);
            sb_printf(o, "        if (col - (uint32_t)purr_comp_col_%s[a] - %du < %du) continue;\n", type_cname(d), off / width,
                      (off + type_layout(f->type).size + width - 1) / width - off / width);
        }
    }
    sb_put(o, "        const void *v = purr_table_get(right, cols, y.row, col);\n"
              "        if (!memcmp(purr_table_get(left, cols, x.row, col), v, cols->sizes[col])) continue;\n"
              "        if (!to) return 1;\n"
              "        memcpy(purr_table_cell(purr_arch_table(to, a), cols, x.row, col), v, cols->sizes[col]);\n"
              "        changed = true;\n    }\n");
    sb_put(o, "    return changed ? 1 : 0;\n}\n\n");
    if (!predicts_near(g)) sb_put(o, "PURR_SHARD_FN uint64_t purr_shard_predicted_hash(const void *w) { return purr_world_hash(w); }\n\n");
}

static bool shard_tags_arrivals(const gen *g)
{
    return predicts_near(g) && !g->prog->owned_prediction && comp_stored_count(g, g->prog->predict_far->index);
}

// The same border as ghosts_for, restricted to the rows this neighbour is predicting.
static void gen_shard_pull_border(gen *g)
{
    const program *p = g->prog;
    sb *o = &g->c;
    sb_put(o, "PURR_SHARD_FN bool purr_shard_pull_border(void *world, const void *home, uint32_t source, purr_player_id player, purr_player_set *near)\n{\n"
              "    purr_world *w = world;\n    const purr_world *s = home;\n    (void)near;\n"
              "    purr_heaps *match = purr_world_heaps[PURR_IN_MATCH];\n"
              "    purr_world_heaps[PURR_IN_MATCH] = &w->heap;\n"
              "    const purr_list regions = w->purr_shard_state.regions;\n"
              "    purr_shard_box box;\n    bool region = false, changed = false, ready = false;\n"
              "    purr_far_bounds range;\n"
              "    for (int32_t at = 0; at + 7 <= purr_list_count(regions); at += 7) {\n"
              "        if ((int32_t)*(const double *)purr_list_at(regions, at, 8u) != purr_shard_self(w)) continue;\n"
              "        for (int32_t k = 0; k < 3; k++) {\n"
              "            box.lo[k] = *(const double *)purr_list_at(regions, at + 1 + k, 8u) - PURR_SHARD_REACH;\n"
              "            box.hi[k] = *(const double *)purr_list_at(regions, at + 4 + k, 8u) + PURR_SHARD_REACH;\n        }\n"
              "        region = true;\n        break;\n    }\n"
              "    for (uint32_t a = 0; a < PURR_ARCHETYPE_COUNT; a++) {\n"
              "        const uint32_t far = purr_comp_col_purr_far[a], ghost = purr_comp_col_purr_ghost[a];\n"
              "        if (far == UINT16_MAX || ghost == UINT16_MAX) continue;\n"
              "        const purr_table *t = purr_arch_table_c(s, a);\n"
              "        const purr_columns *cols = purr_arches[a].columns;\n"
              "        for (uint32_t c = 0; c < t->chunks; c++) {\n"
              "            const uint8_t *tags = purr_table_column(t, cols, c, far - 1u);\n"
              "            const uint8_t *copies = purr_table_column(t, cols, c, ghost - 1u);\n"
              "            const purr_entity *es = purr_table_column(t, cols, c, 0);\n"
              "            const uint32_t n = purr_table_rows(t, cols->shift, c);\n"
              "            for (const uint8_t *p = tags; (p = memchr(p, 0, (size_t)(tags + n - p))) != NULL; p++) {\n"
              "                const uint32_t i = (uint32_t)(p - tags);\n"
              "                if (copies[i] || purr_row_gone(es + i)) continue;\n"
              "                const purr_entity e = es[i];\n"
              "                const bool held = purr_entity_alive(&w->entities, e);\n"
              "                if (held && (!purr_has_purr_ghost(w, e) || purr_has_purr_far(w, e)\n"
              "                             || (uint32_t)purr_get_purr_ghost(w, e).source != source)) continue;\n"
              "                bool placed = false;\n"
              "                purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&s->heap; // Who it's under there\n");
    sb_printf(o, "                const purr_entity top = %s;\n", p->hierarchy[0] ? "purr_shard_top(s, e)" : "e");
    sb_put(o, "                const bool inside = region && purr_shard_near(s, top, &box, &placed);\n"
              "                purr_world_heaps[PURR_IN_MATCH] = &w->heap;\n"
              "                if (held && placed && !inside) {\n"
              "                    purr_shard_remove_tree(w, e, true);\n                    changed = true;\n"
              "                    continue;\n                }\n");
    sb_printf(o, "                if (held%s) {\n", p->hierarchy[0] ? " && purr_shard_linked_as(w, s, e)" : "");
    sb_put(o, "                    if (purr_shard_pull(w, w, s, e, source) > 0) changed = true;\n"
              "                    continue;\n                }\n"
              "                if (!held && (!placed || !inside)) continue;\n"
              "                if (!ready) { range = purr_far_bounds_of(w, player); ready = true; }\n");
    if (filters_on(g)) sb_put(o, "                range.tagged = true; // The neighbour's has its tags, or nothing is far there\n");
    sb_put(o, "                if (purr_beyond(s, e, &range)) continue;\n"
              "                if (!purr_shard_pull_tree(w, s, e, source)) continue;\n"
              "                changed = true;\n");
    if (p->owner && p->owner->index >= 0 && comp_stored_count(g, p->owner->index)) {
        const char *name = type_cname(p->owner);
        const char *const player = field_cname(&p->owner->fields.items[0]);
        sb_put(o, "                if (!near) continue;\n");
        if (p->hierarchy[0]) {
            sb_printf(o, "                const purr_entity root = purr_shard_top(w, e);\n"
                         "                uint64_t left = purr_shard_tree_links(w);\n"
                         "                for (purr_entity m = root; !purr_entity_is_null(m); m = purr_shard_tree_next(w, m, root, &left)) {\n"
                         "                    const int32_t who = purr_has_%s(w, m) ? purr_player_index(purr_get_%s(w, m).%s) : -1;\n"
                         "                    if (who >= 0) purr_players_add(near, (uint32_t)who);\n                }\n", name, name, player);
        } else {
            sb_printf(o, "                const int32_t who = purr_has_%s(w, e) ? purr_player_index(purr_get_%s(w, e).%s) : -1;\n"
                         "                if (who >= 0) purr_players_add(near, (uint32_t)who);\n", name, name, player);
        }
    }
    sb_put(o, "            }\n        }\n    }\n    purr_world_heaps[PURR_IN_MATCH] = match;\n    return changed;\n}\n\n");
}

static bool far_goes_any(const gen *g); // predict_far_codegen.inc
static void gen_far_goes_tags(gen *g, const char *box, bool arrivals);

// The other rows keep the range they started from. Their positions here are guesses.
static void gen_shard_tag_arrivals(gen *g)
{
    if (!shard_tags_arrivals(g)) return;
    gen_shard_pull_border(g);
    const program *p = g->prog;
    sb *o = &g->c;
    sb_put(o, "PURR_SHARD_FN void purr_shard_tag_arrivals(void *world, const void *previous, const void *confirmed, purr_player_id player, purr_player_set *near)\n{\n"
              "    purr_world *w = world;\n    const purr_world *p = previous, *q = confirmed;\n    (void)near; (void)q;\n");
    const bool filters = filters_on(g);
    sb_printf(o, "    %spurr_far_bounds box = purr_far_bounds_of(w, player);\n", filters ? "" : "const ");
    // What was here keeps what the filters said as the run started, whatever another shard's ticks made of it, also where it
    // was gone for some: that's put back in the first pass, before anything goes by what it's under
    if (filters) sb_put(o, "    for (uint32_t pass = 0; pass < 2u; pass++)\n");
    sb_put(o, "    for (uint32_t i = 0; i < purr_entity_slots_used(&w->entities); i++) {\n"
              "        const purr_entity_slot *s = purr_entity_slot_of(&w->entities, i);\n"
              "        if (s->state != PURR_ENTITY_ALIVE || s->archetype >= PURR_ARCHETYPE_COUNT) continue;\n"
              "        if (purr_has_purr_ghost(w, s->entity)) continue;\n"
              "        if (purr_entity_alive(&p->entities, s->entity) && !purr_has_purr_ghost(p, s->entity)) continue;\n");
    if (filters) sb_put(o, "        const bool had = p->purr_predicting && purr_entity_alive(&p->entities, s->entity); // (The confirmed world has no tags)\n"
                           "        const int says = pass || had || !q->purr_filtered ? -1 : purr_filters_kept(q, purr_entity_location(&q->entities, s->entity));\n"
                           "        box.tagged = pass;\n");
    sb_put(o, "        const uint32_t a = s->archetype, col = purr_comp_col_purr_far[a];\n"
              "        if (col != UINT16_MAX) {\n");
    sb_printf(o, "            const bool far = %spurr_beyond(w, s->entity, &box);\n", filters ? "!pass && had ? purr_has_purr_far(p, s->entity) : says >= 0 ? !says : " : "");
    sb_put(o, "            if (far != purr_has_purr_far_at(w, (purr_location){a, s->row}))\n"
              "                *(uint8_t *)purr_table_cell(purr_arch_table(w, a), purr_arches[a].columns, s->row, col - 1u) = far;\n");
    sb_printf(o, "            if (far%s) continue;\n        }\n", filters ? " || !pass" : "");
    if (p->owner && p->owner->index >= 0 && comp_stored_count(g, p->owner->index)) {
        const char *name = type_cname(p->owner);
        sb_printf(o, "        if (near && purr_has_%s(w, s->entity)) {\n"
                     "            const int32_t who = purr_player_index(purr_get_%s(w, s->entity).%s);\n"
                     "            if (who >= 0) purr_players_add(near, (uint32_t)who);\n        }\n",
                  name, name, field_cname(&p->owner->fields.items[0]));
    }
    sb_put(o, "    }\n");
    if (far_goes_any(g)) {
        sb_put(o, "    bool any = false; // ...and then those that go with any of the rest\n");
        gen_far_goes_tags(g, "&box", true);
        sb_put(o, "    (void)any;\n");
    }
    sb_put(o, "}\n\n");
}

// Starting a shard: the root as a match starts, a region with nothing in it,
// at the world's tick, then told who it is (a CONFIG message)
static void gen_shard_start(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    sb_printf(o, "PURR_SHARD_FN void purr_shard_start(void *world, const float dt, const void *start, const uint32_t seed, const uint32_t tick,\n"
                 "                             const uint8_t *config, const uint32_t size)\n{\n"
                 "    purr_world *w = world;\n"
                 "    purr_shard_starting_empty = !(size >= 14u && config[13] == PURR_SHARD_ROOT_ROLE);\n"
                 "    %s;\n"
                 "    purr_shard_starting_empty = false;\n"
                 "    w->Time.tick = (int32_t)tick;\n    w->Time.t = (float)w->Time.tick * w->Time.dt;\n"
                 "    (void)purr_shard_receive(w, config, size);\n}\n\n",
              prog->uses_seed ? "purr_world_start_seeded(w, dt, start, seed)" : "(void)seed;\n    purr_world_start(w, dt, start)");
    gen_shard_pull(g);
    if (shard_tags_arrivals(g))
        sb_put(o, "PURR_SHARD_FN bool purr_shard_pull_border(void *, const void *, uint32_t, purr_player_id, purr_player_set *);\n"
                  "PURR_SHARD_FN void purr_shard_tag_arrivals(void *, const void *, const void *, purr_player_id, purr_player_set *);\n");
    sb_printf(o, "static const purr_shard_game purr_shard_api = {\n"
                 "    .range = PURR_SHARD_REACH,\n    .dims = PURR_SHARD_DIMS,\n    .start = purr_shard_start,\n"
                 "    .receive = purr_shard_receive,\n    .outbox = purr_shard_outbox,\n    .border = purr_shard_border,\n"
                 "    .singletons = purr_shard_singletons_of,\n    .load = purr_shard_load,\n    .sample = purr_shard_sample,\n"
                 "    .presence = purr_shard_presence_of,\n    .status = purr_shard_status_of,\n    .ghosts = purr_shard_ghosts_of,\n"
                 "    .route = purr_shard_route_of,\n    .regions = purr_shard_regions_of,\n    .owned = purr_shard_owned_of,\n    .taken = purr_shard_taken_of,\n"
                 "    .sent = purr_shard_sent_of,\n    .held = purr_shard_held,\n    .pull = purr_shard_pull,\n");
    if (shard_tags_arrivals(g)) sb_put(o, "    .tag_arrivals = purr_shard_tag_arrivals,\n    .pull_border = purr_shard_pull_border,\n");
    if (!predicts_near(g)) sb_put(o, "    .predicted_hash = purr_shard_predicted_hash,\n");
    sb_put(o, "};\n\n");
}

// A scene unloaded on the shard that owns it: its entities here go too
static void gen_shard_unload(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    if (!has_scenes(prog, false)) return;
    sb_put(o, "PURR_SHARD_FN void purr_shard_unload_members(purr_world *w, const purr_entity scene)\n{\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        const char *name = arch_name(g, a);
        sb_printf(o, "    for (uint32_t i = w->%s.count; i-- > 0;) {\n", name);
        sb_printf(o, "        if (i >= w->%s.count) continue;\n", name);
        sb_printf(o, "        if (purr_row_gone(%s)) continue; // A hole (purr_table_remove)\n", arch_cell(g, "w", a, 0, "purr_entity", "i", false));
        sb_printf(o, "        const purr_entity e = *%s;\n", arch_cell(g, "w", a, 0, "purr_entity", "i", false));
        sb_printf(o, "        if (!purr_entity_equal(*%s, scene) || purr_entity_equal(e, scene)) continue;\n",
                  arch_cell(g, "w", a, 1, "purr_entity", "i", false));
        sb_put(o, "        if (purr_has_purr_ghost(w, e)) purr_shard_remove_tree(w, e, true);\n"
                  "        else purr_destroy_now(w, e);\n    }\n");
    }
    sb_put(o, "}\n\n");
}

// A sharded world's tick: it runs, and when code touched what this shard
// doesn't own, the world goes back to how the tick found it and the tick runs
// again without that code, until a run touches nothing it shouldn't. Each run
// is the same on the server and its players, so they agree with nothing sent.
// What a run thrown away asked of the store or heard locally goes with it.
// Then what waited is asked for, and what left the region moves.
static void gen_shard_tick(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const bool hears = program_hears(prog);
    sb_put(o, "static void purr_world_tick_once(purr_world *w, const purr_jobs *jobs);\n\n"
              "void purr_world_tick_on(purr_world *w, const purr_jobs *jobs)\n{\n"
              "    purr_shard_use(w, purr_shard_owns_world, purr_shard_moves_world);\n"
              "    if (!w->purr_shard_state.shard) {\n        purr_world_tick_once(w, jobs);\n        return;\n    }\n"
              "    purr_text_use(&w->heap, NULL); // Its lists are read in its own heap, whatever world this thread ran last\n"
              "    purr_shard_apply_shared(w); // The root's fields of singletons holding [Native] state, whatever was written here\n"
              "    purr_shard_tick t = {0};\n    purr_world before = {0};\n    purr_world_copy(&before, w);\n");
    // What a run asked of the store goes back with the world: the store hears only the run that stands
    if (prog->uses_storage) sb_put(o, "    const purr_storage_mark asked = purr_storage_marked(w);\n");
    if (hears) {
        sb_put(o, "    const uint32_t heard_size = purr_listening ? purr_listening->size : 0u;\n"
                  "    const uint32_t heard_count = purr_listening ? purr_listening->count : 0u;\n"
                  "    const uint32_t heard_first = purr_listening ? purr_listening->first_tick : 0u;\n");
    }
    sb_put(o, "    for (;;) {\n"
              "        purr_shard_tick_begin(&t, PURR_SHARD_CODES);\n"
              "        w->purr_shard_now = &t;\n"
              "        purr_shard_code = 0u;\n        purr_shard_this = (purr_entity){0};\n        purr_shard_occurrence = 0u;\n"
              "        purr_world_tick_once(w, jobs);\n"
              "        w->purr_shard_now = NULL;\n        purr_shard_code = 0u;\n"
              "        if (!t.noted_count) break;\n"
              "        if (t.unknown || t.runs >= PURR_SHARD_RUNS) { // No run can leave it out: what it changed across the border is dropped\n"
              "            purr_shard_note_dropped(t.noted_count);\n            break;\n        }\n"
              "        purr_shard_tick_again(&t);\n"
              "        purr_world_copy(w, &before);\n");
    if (prog->uses_storage) sb_put(o, "        purr_storage_rewind(asked);\n");
    if (hears) {
        sb_put(o, "        if (purr_listening) {\n"
                  "            purr_listening->size = heard_size;\n            purr_listening->count = heard_count;\n"
                  "            purr_listening->first_tick = heard_first;\n        }\n");
    }
    sb_put(o, "    }\n"
              "    purr_world_free(&before);\n"
              "    purr_text_use(&w->heap, NULL);\n"
              "    purr_shard_after(w, &t);\n"
              "    purr_heaps_flush(&w->heap);\n    purr_heaps_settle(&w->heap);\n"
              "    purr_shard_tick_free(&t);\n}\n\n");
}

// Tasks go with the entities they belong to (after gen_tasks: what a frame
// holds is only known once their code is): an entity that moves or is lent
// takes its waiting tasks with it, in the order they started, and they go on
// there. The frames go through value codecs of their own, appended to the rest.
static void gen_shard_tasks(gen *g)
{
    if (!sharded(g)) return;
    const program *prog = g->prog;
    sb *o = &g->c;
    client_codec *codec = &g->value_codec;
    const int first = codec->count;
    bool any = false;
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        if (!task_table_in(ti->fn, false)) continue;
        any = true;
        bool kept = false;
        for (int k = 0; k < ti->frame->fields.count && !kept; k++) kept = refuse_waiting(ti->fn, ti->frame->fields.items[k].type);
        client_codec_type(codec, (type){TY_STRUCT, ti->frame});
    }
    sb_put(o, "// ---------------------------------------------------------------------------\n"
              "// Shards: tasks go with their entities\n\n");
    for (int i = first; i < codec->count; i++) {
        const char *ct = elem_ctype(codec->items[i]);
        sb_printf(o, "PURR_HELPER void purr_client_put%d(purr_writer *, const %s *, uint32_t);\n", i, ct);
        sb_printf(o, "PURR_HELPER bool purr_client_get%d(purr_reader *, %s *, uint32_t, uint32_t, uint64_t *);\n", i, ct);
    }
    for (int i = first; i < codec->count; i++) gen_client_codec_value(g, codec, i);
    if (!any) {
        sb_put(o, "PURR_SHARD_FN void purr_shard_send_tasks(purr_writer *out, purr_world *w, const purr_entity root)\n{\n"
                  "    (void)w;\n    (void)root;\n    purr_write_u32(out, 0u);\n}\n\n"
                  "PURR_SHARD_FN bool purr_shard_take_tasks(purr_world *w, purr_reader *in)\n{\n"
                  "    (void)w;\n    return purr_read_u32(in) == 0u && !in->failed;\n}\n\n");
        return;
    }
    // Whether `e` is `root` or one of its descendants
    sb_put(o, "PURR_HELPER bool purr_shard_in_tree(const purr_world *w, const purr_entity root, purr_entity e)\n{\n");
    if (prog->hierarchy[0]) {
        sb_put(o, "    for (uint64_t left = (uint64_t)purr_entity_slots_used(&w->entities) + 1u; !purr_entity_is_null(e) && left--; e = purr_parent_of(w, e)) {\n"
                  "        if (purr_entity_equal(e, root)) return true;\n    }\n    return false;\n}\n\n");
    } else {
        sb_put(o, "    (void)w;\n    return purr_entity_equal(e, root);\n}\n\n");
    }
    // The tree's tasks, written and taken out of this world: how many, then
    // each one's kind, wake, owner, scene and frame
    sb_put(o, "PURR_SHARD_FN void purr_shard_send_tasks(purr_writer *out, purr_world *w, const purr_entity root)\n{\n"
              "    uint32_t count = 0, room = 0;\n    purr_due *going = NULL;\n");
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        if (!task_table_in(ti->fn, false)) continue;
        const char *id = task_id(ti->fn);
        sb_printf(o, "    for (uint32_t row = 0; row < w->purr_tasks_%s.count; row++) {\n"
                     "        const purr_task_%s *t = purr_table_get(&w->purr_tasks_%s, &purr_columns_tasks_%s, row, 0);\n"
                     "        if (t->task.wake < 0 || !purr_shard_in_tree(w, root, t->task.owner)) continue;\n"
                     "        if (count == room) {\n            room = room ? room * 2u : 8u;\n"
                     "            going = realloc(going, room * sizeof *going);\n            if (!going) purr_out_of_memory();\n        }\n"
                     "        going[count++] = (purr_due){.order = t->task.order, .kind = %du, .row = row};\n    }\n",
                  id, id, id, id, i);
    }
    sb_put(o, "    if (count) qsort(going, count, sizeof *going, purr_due_compare);\n"
              "    purr_write_u32(out, count);\n"
              "    for (uint32_t k = 0; k < count; k++) {\n"
              "        purr_write_u32(out, going[k].kind);\n"
              "        switch (going[k].kind) {\n");
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        if (!task_table_in(ti->fn, false)) continue;
        const char *id = task_id(ti->fn);
        sb_printf(o, "        case %du: {\n"
                     "            const purr_task_%s *t = purr_table_get(&w->purr_tasks_%s, &purr_columns_tasks_%s, going[k].row, 0);\n"
                     "            purr_write_u32(out, (uint32_t)t->task.wake);\n"
                     "            purr_write_u64(out, t->task.owner.birth);\n            purr_write_u64(out, t->task.owner.lineage);\n"
                     "            purr_write_u64(out, t->task.scene.birth);\n            purr_write_u64(out, t->task.scene.lineage);\n"
                     "            purr_client_put%d(out, &t->frame, 0);\n            break;\n        }\n",
                  i, id, id, id, client_codec_id(codec, (type){TY_STRUCT, ti->frame}));
    }
    sb_put(o, "        default: break;\n        }\n    }\n    free(going);\n");
    // What is kept beside the tables is made from them again: rows leave here that no pass ended
    if (match_waits(g)) sb_put(o, "    if (count) purr_waits_free(&w->purr_waiting);\n");
    // ...then out of this world, from the last row, as a row removed takes the last one's place
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        if (!task_table_in(ti->fn, false)) continue;
        const char *id = task_id(ti->fn);
        sb_printf(o, "    for (uint32_t row = w->purr_tasks_%s.count; row-- > 0;) {\n"
                     "        purr_task_%s *t = purr_table_cell(&w->purr_tasks_%s, &purr_columns_tasks_%s, row, 0);\n"
                     "        if (t->task.wake < 0 || !purr_shard_in_tree(w, root, t->task.owner)) continue;\n"
                     "        purr_release_%s(&t->frame, PURR_IN_MATCH);\n"
                     "        purr_table_remove_row(&w->purr_tasks_%s, &purr_columns_tasks_%s, row);\n    }\n",
                  id, id, id, id, type_cname(ti->frame), id, id);
    }
    sb_put(o, "}\n\n");
    // Taken into this world, each started here now (a frame that isn't one changes nothing more)
    sb_put(o, "PURR_SHARD_FN bool purr_shard_take_tasks(purr_world *w, purr_reader *in)\n{\n"
              "    const uint32_t count = purr_read_u32(in);\n"
              "    if (in->failed || count > (in->size - in->at) / 24u) return false;\n"
              "    uint64_t budget = SIZE_MAX;\n"
              "    for (uint32_t k = 0; k < count; k++) {\n"
              "        const uint32_t kind = purr_read_u32(in);\n        const int32_t wake = (int32_t)purr_read_u32(in);\n"
              "        purr_entity owner, scene;\n"
              "        owner.birth = purr_read_u64(in);\n        owner.lineage = purr_read_u64(in);\n"
              "        scene.birth = purr_read_u64(in);\n        scene.lineage = purr_read_u64(in);\n"
              "        if (in->failed || wake < 0) return false;\n"
              "        switch (kind) {\n");
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        if (!task_table_in(ti->fn, false)) continue;
        const char *id = task_id(ti->fn);
        const char *frame = type_cname(ti->frame);
        sb_printf(o, "        case %du: {\n"
                     "            %s f;\n            memset(&f, 0, sizeof f);\n"
                     "            if (!purr_client_get%d(in, &f, PURR_IN_MATCH, 0, &budget)) {\n"
                     "                purr_release_%s(&f, PURR_IN_MATCH);\n                return false;\n            }\n"
                     "            const uint32_t row = purr_table_add(&w->purr_tasks_%s, &purr_columns_tasks_%s);\n"
                     "            purr_task_%s *t = purr_table_cell(&w->purr_tasks_%s, &purr_columns_tasks_%s, row, 0);\n"
                     "            t->task = (purr_task){w->purr_task_order++, wake, owner, scene, 0u, 0u};\n"
                     "            t->frame = f;\n",
                  i, frame, client_codec_id(codec, (type){TY_STRUCT, ti->frame}), frame, id, id, id, id, id);
        if (task_waits(ti->fn)) sb_printf(o, "            purr_waits_started(w, &purr_match_tasks, %du, row, t->task.order, wake, owner, false);\n", i);
        // One that waits for the store asks again here, the shard that has it now: the answer to the shard it came
        // from finds no task there (the server binds its store around the messages it takes before a tick)
        if (task_awaits_store(ti->fn, 0)) sb_printf(o, "            purr_stored_ask_%s(w, &t->frame);\n", frame);
        sb_put(o, "            break;\n        }\n");
    }
    sb_put(o, "        default: return false;\n        }\n    }\n    return true;\n}\n\n");
}

// Everything after the codecs and the dispatchers, in the order it's called
static void gen_shard_main(gen *g)
{
    if (!sharded(g)) return;
    sb *o = &g->c;
    sb_printf(o, "// ---------------------------------------------------------------------------\n"
                 "// Shards: records, messages and what the runtime calls (purr/shard.h)\n\n"
                 "#define PURR_SHARD_REACH %.17g\n#define PURR_SHARD_DIMS %uu\n#define PURR_SHARD_SINGLETONS %du\n\n",
              g->prog->shard_range, shard_dims(g->prog), shard_singleton_count(g->prog));
    gen_shard_where(g);
    gen_shard_records(g);
    gen_shard_outbox(g);
    gen_shard_pins(g);
    gen_shard_singletons(g);
    gen_shard_moves(g);
    gen_shard_events(g);
    gen_shard_unload(g);
    sb_put(o, "PURR_SHARD_FN void purr_shard_unloaded(purr_world *w, const purr_entity scene)\n{\n"
              "    if (!w->purr_shard_state.shard || !purr_entity_alive(&w->entities, scene) || purr_has_purr_ghost(w, scene)) return;\n"
              "    purr_writer m = purr_shard_begin(w, PURR_SHARD_UNLOAD, true);\n"
              "    purr_write_u64(&m, scene.birth);\n    purr_write_u64(&m, scene.lineage);\n"
              "    purr_shard_post(w, PURR_SHARD_TO_ALL, 0u, scene, &m);\n}\n\n");
    sb_put(o, "PURR_SHARD_FN void purr_shard_ask_of(purr_world *w, purr_shard_ref key, int32_t asker, bool applying);\n\n");
    gen_shard_receive(g);
    gen_shard_lending(g);
    gen_shard_after(g);
    gen_shard_queries(g);
    gen_shard_start(g);
}
