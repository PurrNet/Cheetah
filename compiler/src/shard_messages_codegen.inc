// Shards' messages (purr/shard.h): the outbox, moving and lending entities,
// events to other shards' entities and deliveries that wait, and what a shard
// takes from the others. Included by codegen.c after shard_codegen.inc.

// What was sent to the match and told every shard (PURR_SHARD_TOLD), as each keeps it: a record's size, the shard that
// told it and that message's number (its own, on the shard it was sent on), its marks (1: the coming tick is to take it,
// 2: ...and is the last to need it, 4: it's a PURR_SHARD_HEARD, which no entity hears) and what the message says. An
// entity on its way may leave before its shard is told and come after this one was: it comes with the messages its shard
// had taken by then (purr_shard_take_heard), and hears what it missed here. A record is kept until nothing can be on its
// way that long (PURR_SHARD_SETTLED).
static void gen_shard_told_log(sb *o)
{
    sb_put(o, "#define PURR_SHARD_TOLD_AT 13u // A record's bytes before what its message says\n\n"
              "PURR_HELPER void purr_shard_keep_told(purr_world *w, const uint32_t from, const uint32_t number, const uint8_t marks,\n"
              "                                      const uint8_t *data, const uint32_t size)\n{\n"
              "    purr_writer r = {.grows = true};\n"
              "    purr_write_u32(&r, size + PURR_SHARD_TOLD_AT);\n    purr_write_u32(&r, from);\n    purr_write_u32(&r, number);\n"
              "    purr_write_u8(&r, marks);\n    purr_write_bytes(&r, data, size);\n"
              "    if (r.overflow) purr_out_of_memory();\n"
              "    purr_shard_bytes_append(&w->purr_shard_state.told, r.data, r.size, PURR_IN_MATCH);\n    free(r.data);\n}\n\n"
              // Its bytes to free(), as what it takes from them changes the world
              "PURR_HELPER uint8_t *purr_shard_told_copy(const purr_world *w, uint32_t *size)\n{\n"
              "    bool copied;\n    const uint8_t *flat = purr_shard_bytes_flat(w->purr_shard_state.told, size, &copied);\n"
              "    uint8_t *all = malloc(*size ? *size : 1u);\n    if (!all) purr_out_of_memory();\n"
              "    if (*size) memcpy(all, flat, *size);\n"
              "    purr_shard_bytes_done(w->purr_shard_state.told, flat, copied);\n    return all;\n}\n\n"
              // What `from` told through `through` goes, or once the coming tick took it where that still needs it: whether there was any
              "PURR_HELPER bool purr_shard_told_settled(purr_world *w, const uint32_t from, const uint32_t through)\n{\n"
              "    if (!purr_list_count(w->purr_shard_state.told)) return false;\n"
              "    uint32_t size;\n    uint8_t *all = purr_shard_told_copy(w, &size);\n"
              "    uint32_t kept = 0;\n    bool any = false;\n"
              "    for (uint32_t at = 0; at + PURR_SHARD_TOLD_AT <= size;) {\n"
              "        purr_reader r = {all + at, size - at, 0, false};\n"
              "        const uint32_t record = purr_read_u32(&r), teller = purr_read_u32(&r), number = purr_read_u32(&r);\n"
              "        if (record < PURR_SHARD_TOLD_AT || record > size - at) break;\n"
              "        const bool settled = teller == from && number <= through, needed = purr_read_u8(&r) || purr_list_count(w->purr_shard_state.late);\n"
              "        any |= settled;\n"
              "        if (!settled || needed) {\n"
              "            if (settled) all[at + PURR_SHARD_TOLD_AT - 1u] |= 2u;\n"
              "            memmove(all + kept, all + at, record);\n            kept += record;\n        }\n"
              "        at += record;\n    }\n"
              "    if (any) purr_shard_bytes_set(&w->purr_shard_state.told, all, kept, PURR_IN_MATCH);\n"
              "    free(all);\n    return any;\n}\n\n"
              "PURR_HELPER bool purr_shard_heard_early(const purr_world *w, const purr_entity e, const uint32_t from, const uint32_t number)\n{\n"
              "    const purr_list early = w->purr_shard_state.early;\n    const purr_shard_ref key = purr_shard_key(e);\n"
              "    for (int32_t i = 0; i + 3 <= purr_list_count(early); i += 3) {\n"
              "        if (!purr_shard_ref_compare(purr_shard_ref_at(early, i), key) && purr_shard_long(early, i + 1) == (int64_t)from\n"
              "            && purr_shard_long(early, i + 2) >= (int64_t)number) return true;\n    }\n"
              "    return false;\n}\n\n");
}

// What an entity that moves had heard of what the match was told: the messages its shard has taken of each other and the
// last of them that told something still kept, those it told itself being the ones before the message it goes in. Then
// what it heard early or missed, where it comes. A shard that restarted is given again what came to it since, and what
// told it something may come after an entity that heard that already: so early says through which, until it came.
static void gen_shard_told_moves(gen *g)
{
    sb *o = &g->c;
    sb_put(o, "PURR_HELPER uint32_t purr_shard_last_told(const uint8_t *all, const uint32_t size, const uint32_t from)\n{\n"
              "    uint32_t last = 0;\n"
              "    for (uint32_t at = 0; at + PURR_SHARD_TOLD_AT <= size;) {\n"
              "        purr_reader r = {all + at, size - at, 0, false};\n"
              "        const uint32_t record = purr_read_u32(&r), teller = purr_read_u32(&r), number = purr_read_u32(&r);\n"
              "        if (record < PURR_SHARD_TOLD_AT || record > size - at) break;\n"
              "        if (teller == from && number > last) last = number;\n        at += record;\n    }\n"
              "    return last;\n}\n\n"
              "PURR_HELPER void purr_shard_put_heard(purr_writer *out, const purr_world *w, const purr_entity root)\n{\n"
              "    const purr_list heard = w->purr_shard_state.heard, early = w->purr_shard_state.early;\n"
              "    const purr_shard_ref key = purr_shard_key(root);\n"
              "    const int32_t n = purr_list_count(heard) / 2;\n    uint32_t before = 0;\n"
              "    for (int32_t i = 0; i + 3 <= purr_list_count(early); i += 3) before += !purr_shard_ref_compare(purr_shard_ref_at(early, i), key);\n"
              "    uint32_t size;\n    uint8_t *all = purr_shard_told_copy(w, &size);\n"
              "    purr_write_varint(out, (uint32_t)n + before);\n"
              "    for (int32_t i = 0; i < n; i++) {\n"
              "        const uint32_t from = (uint32_t)purr_shard_long(heard, i * 2);\n"
              "        purr_write_varint(out, from);\n        purr_write_varint(out, (uint32_t)purr_shard_long(heard, i * 2 + 1));\n"
              "        purr_write_varint(out, purr_shard_last_told(all, size, from));\n    }\n"
              "    for (int32_t i = 0; i + 3 <= purr_list_count(early); i += 3) { // What hasn't come here yet\n"
              "        if (purr_shard_ref_compare(purr_shard_ref_at(early, i), key)) continue;\n"
              "        purr_write_varint(out, (uint32_t)purr_shard_long(early, i + 1));\n        purr_write_varint(out, 0u);\n"
              "        purr_write_varint(out, (uint32_t)purr_shard_long(early, i + 2));\n    }\n"
              "    free(all);\n}\n\n"
              // Through which of a shard's messages it had heard
              "PURR_HELPER uint32_t purr_shard_heard_through(purr_reader in, const uint32_t n, const uint32_t from)\n{\n"
              "    uint32_t through = 0;\n"
              "    for (uint32_t i = 0; i < n; i++) {\n"
              "        const uint32_t shard = purr_read_varint(&in), taken = purr_read_varint(&in), last = purr_read_varint(&in);\n"
              "        if (shard != from) continue;\n"
              "        if (taken > through) through = taken;\n        if (last > through) through = last;\n    }\n"
              "    return through;\n}\n\n"
              "PURR_HELPER void purr_shard_note_told(purr_world *w, const purr_entity e, const uint32_t from, const uint32_t number, const bool early)\n{\n"
              "    purr_list *l = early ? &w->purr_shard_state.early : &w->purr_shard_state.late;\n"
              "    purr_shard_push_ref(l, purr_shard_key(e));\n    purr_shard_push(l, (int64_t)from);\n    purr_shard_push(l, (int64_t)number);\n}\n\n"
              "PURR_HELPER void purr_shard_note_tree(purr_world *w, const purr_entity root, const uint32_t from, const uint32_t number, const bool early)\n{\n");
    if (g->prog->hierarchy[0]) {
        sb_put(o, PURR_SHARD_EACH_OF_TREE " purr_shard_note_told(w, e, from, number, early);\n}\n\n");
    } else {
        sb_put(o, "    purr_shard_note_told(w, root, from, number, early);\n}\n\n");
    }
    sb_put(o, "PURR_HELPER int64_t purr_shard_taken(const purr_world *w, const uint32_t from)\n{\n"
              "    const int32_t at = purr_shard_find_long(w->purr_shard_state.heard, (int64_t)from, 2);\n"
              "    return at >= 0 ? purr_shard_long(w->purr_shard_state.heard, at + 1) : 0;\n}\n\n"
              "PURR_HELPER bool purr_shard_take_heard(purr_world *w, purr_reader *in, const uint32_t from, const uint32_t message, const purr_entity root)\n{\n"
              "    const uint32_t n = purr_read_varint(in);\n    if (in->failed || n > (in->size - in->at) / 3u) return false;\n"
              "    const purr_reader heard = *in;\n"
              "    for (uint32_t i = 0; i < n * 3u; i++) (void)purr_read_varint(in);\n    if (in->failed) return false;\n"
              "    purr_reader each = heard;\n"
              "    for (uint32_t i = 0; i < n; i++) {\n"
              "        const uint32_t shard = purr_read_varint(&each);\n        (void)purr_read_varint(&each);\n        const uint32_t told = purr_read_varint(&each);\n"
              "        if ((int32_t)shard != purr_shard_self(w) && (int64_t)told > purr_shard_taken(w, shard)) purr_shard_note_tree(w, root, shard, told, true);\n    }\n"
              "    if (!purr_list_count(w->purr_shard_state.told)) return true;\n"
              "    uint32_t size;\n    uint8_t *all = purr_shard_told_copy(w, &size);\n"
              "    for (uint32_t at = 0; at + PURR_SHARD_TOLD_AT <= size;) {\n"
              "        purr_reader r = {all + at, size - at, 0, false};\n"
              "        const uint32_t record = purr_read_u32(&r), teller = purr_read_u32(&r), number = purr_read_u32(&r);\n"
              "        const bool coming = (purr_read_u8(&r) & 1u) != 0;\n"
              "        if (record < PURR_SHARD_TOLD_AT || record > size - at) break;\n"
              "        at += record;\n"
              "        const uint32_t through = teller == from ? message - (message != 0u) : purr_shard_heard_through(heard, n, teller);\n"
              // Otherwise it hears it with the others here, or heard it as they did
              "        if ((through >= number) == coming) purr_shard_note_tree(w, root, teller, number, coming);\n"
              "    }\n    free(all);\n    return true;\n}\n\n");
}

// The outbox, and messages into it: a record of where each goes (route,
// target, entity), its number and size, then the message.
static void gen_shard_outbox(gen *g)
{
    sb *o = &g->c;
    const bool tells = shard_tells_any(g->prog);
    if (tells) gen_shard_told_log(o);
    sb_put(o, "PURR_HELPER purr_writer purr_shard_begin(purr_world *w, const uint8_t kind, const bool numbered)\n{\n"
              "    purr_writer out = {.grows = true};\n"
              "    purr_shard_header(&out, (purr_shard_kind)kind, (uint32_t)purr_shard_self(w),\n"
              "                      numbered ? (uint32_t)++w->purr_shard_state.sent : 0u);\n"
              "    return out;\n}\n\n"
              "PURR_HELPER void purr_shard_post(purr_world *w, const uint32_t route, const uint32_t target, const purr_entity entity,\n"
              "                                 purr_writer *message)\n{\n"
              "    if (message->overflow || message->size < 9u) purr_out_of_memory();\n"
              "    const uint32_t number = (uint32_t)message->data[5] | (uint32_t)message->data[6] << 8\n"
              "                          | (uint32_t)message->data[7] << 16 | (uint32_t)message->data[8] << 24;\n"
              "    purr_writer record = {.grows = true};\n"
              "    purr_write_u32(&record, route);\n    purr_write_u32(&record, target);\n"
              "    purr_write_u64(&record, entity.birth);\n    purr_write_u64(&record, entity.lineage);\n"
              "    purr_write_u32(&record, number);\n    purr_write_u32(&record, message->size);\n"
              "    purr_write_bytes(&record, message->data, message->size);\n"
              "    if (record.overflow) purr_out_of_memory();\n"
              "    purr_shard_bytes_append(&w->purr_shard_state.outbox, record.data, record.size, PURR_IN_MATCH);\n"
              "    free(record.data);\n    free(message->data);\n    *message = (purr_writer){0};\n}\n\n");
    // A receipt on a kept prediction only retires messages. It cannot settle a later broadcast.
    const bool trim = tells && predicts_near(g);
    sb_printf(o, "PURR_HELPER void purr_shard_%s(purr_world *w, const uint32_t through)\n{\n",
              trim ? "trim" : "acknowledged");
    sb_put(o, "    purr_shard_state *s = &w->purr_shard_state;\n"
              "    uint32_t size;\n    bool copied;\n"
              "    const uint8_t *flat = purr_shard_bytes_flat(s->outbox, &size, &copied);\n"
              "    purr_writer keep = {.grows = true};\n"
              "    purr_reader r = {flat, size, 0, false};\n    purr_shard_outgoing m;\n"
              "    while (purr_shard_next_outgoing(&r, &m)) {\n"
              "        if (m.number && m.number <= through) continue;\n"
              "        purr_write_u32(&keep, m.route);\n        purr_write_u32(&keep, m.target);\n"
              "        purr_write_u64(&keep, m.entity.birth);\n        purr_write_u64(&keep, m.entity.lineage);\n"
              "        purr_write_u32(&keep, m.number);\n        purr_write_u32(&keep, m.size);\n"
              "        purr_write_bytes(&keep, m.data, m.size);\n    }\n"
              "    purr_shard_bytes_done(s->outbox, flat, copied);\n"
              "    if (keep.overflow) purr_out_of_memory();\n"
              "    purr_shard_bytes_set(&s->outbox, keep.data, keep.size, PURR_IN_MATCH);\n"
              "    free(keep.data);\n"
              "    if ((int32_t)through > s->acked) s->acked = (int32_t)through;\n");
    if (trim) sb_put(o, "}\n\nPURR_HELPER void purr_shard_acknowledged(purr_world *w, const uint32_t through)\n{\n"
                        "    purr_shard_trim(w, through);\n");
    // Every shard has what this one told them, and what they had sent before they did is ahead of this: nobody needs it kept
    if (tells) {
        sb_put(o, "    if (purr_shard_told_settled(w, (uint32_t)purr_shard_self(w), through)) {\n"
                  "        purr_writer m = purr_shard_begin(w, PURR_SHARD_SETTLED, true);\n"
                  "        purr_write_u32(&m, through);\n"
                  "        purr_shard_post(w, PURR_SHARD_TO_ALL, 0u, (purr_entity){0}, &m);\n    }\n");
    }
    sb_put(o, "}\n\n"
              "PURR_SHARD_FN uint8_t *purr_shard_outbox(const void *world, uint32_t *size)\n{\n"
              "    const purr_world *w = world;\n    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);\n"
              "    bool copied;\n    uint32_t n;\n"
              "    const uint8_t *flat = purr_shard_bytes_flat(w->purr_shard_state.outbox, &n, &copied);\n"
              "    *size = n;\n    if (!n) return NULL;\n"
              "    uint8_t *bytes = malloc(n);\n    if (!bytes) purr_out_of_memory();\n"
              "    memcpy(bytes, flat, n);\n    purr_shard_bytes_done(w->purr_shard_state.outbox, flat, copied);\n"
              "    return bytes;\n}\n\n");
}

// Pins: what this shard borrowed, kept a while (its key, then the tick it may go)
static void gen_shard_pins(gen *g)
{
    sb *o = &g->c;
    sb_put(o, "#define PURR_SHARD_PIN_TICKS 30 // What a shard borrowed stays its own this long, at least, once it has it\n\n"
              "PURR_HELPER bool purr_shard_pinned(const purr_world *w, const purr_shard_ref key)\n{\n"
              "    const int32_t at = purr_shard_find(w->purr_shard_state.pins, key, 2);\n"
              "    return at >= 0 && purr_shard_long(w->purr_shard_state.pins, at + 1) > (int64_t)w->Time.tick;\n}\n\n"
              "PURR_HELPER void purr_shard_pin(purr_world *w, const purr_shard_ref key)\n{\n"
              "    purr_shard_state *s = &w->purr_shard_state;\n"
              "    const int64_t until = (int64_t)w->Time.tick + PURR_SHARD_PIN_TICKS;\n"
              "    const int32_t at = purr_shard_find(s->pins, key, 2);\n"
              "    if (at >= 0) *(int64_t *)purr_list_at_mut(s->pins, at + 1, 24u) = until;\n"
              "    else {\n        purr_shard_push_ref(&s->pins, key);\n        purr_shard_push(&s->pins, until);\n    }\n}\n\n"
              "PURR_HELPER void purr_shard_unask_ref(purr_world *w, const purr_shard_ref key)\n{\n"
              "    const int32_t at = purr_shard_find(w->purr_shard_state.asked, key, 2);\n"
              "    if (at >= 0) purr_shard_drop(&w->purr_shard_state.asked, at, 2);\n}\n\n");
    sb_put(o, "PURR_HELPER bool purr_shard_requested(purr_world *w, const purr_shard_ref key)\n{\n"
              "    purr_shard_state *s = &w->purr_shard_state;\n"
              "    if (purr_shard_find(s->held, key, 1) < 0) purr_shard_push_ref(&s->held, key);\n"
              "    return purr_shard_find(s->asked, key, 2) >= 0;\n}\n\n"
              "PURR_HELPER void purr_shard_requested_now(purr_world *w, const purr_shard_ref key)\n{\n"
              "    purr_shard_push_ref(&w->purr_shard_state.asked, key);\n"
              "    purr_shard_push(&w->purr_shard_state.asked, (int64_t)(uint32_t)w->Time.tick);\n}\n\n");
    if (!g->prog->hierarchy[0]) return;
    sb_put(o, "// The top of each tree this shard keeps for now: it borrowed it, or code of its own that waits needs something in it\n"
              "PURR_HELPER purr_entity *purr_shard_kept(const purr_world *w, uint32_t *count)\n{\n"
              "    const purr_list pins = w->purr_shard_state.pins, held = w->purr_shard_state.held;\n"
              "    const int32_t pinned = purr_list_count(pins) / 2, all = pinned + purr_list_count(held);\n"
              "    *count = 0;\n    if (!all) return NULL;\n"
              "    purr_entity *tops = malloc((size_t)all * sizeof *tops);\n    if (!tops) purr_out_of_memory();\n"
              "    for (int32_t i = 0; i < all; i++) {\n"
              "        if (i < pinned && purr_shard_long(pins, i * 2 + 1) <= (int64_t)w->Time.tick) continue;\n"
              "        const purr_shard_ref key = i < pinned ? purr_shard_ref_at(pins, i * 2) : purr_shard_ref_at(held, i - pinned);\n"
              "        if (!key.singleton) tops[(*count)++] = purr_shard_top(w, key.entity);\n    }\n"
              "    return tops;\n}\n\n"
              "PURR_HELPER bool purr_shard_kept_has(const purr_entity *kept, const uint32_t count, const purr_entity top)\n{\n"
              "    for (uint32_t i = 0; i < count; i++) {\n        if (purr_entity_equal(kept[i], top)) return true;\n    }\n    return false;\n}\n\n");
}

// Singletons: each the root's, read everywhere as copies, lent to be changed

// Releases what a singleton's value holds on the heap (`value`: the C that
// names it, ending in '.'), as one statement or none: the engine's own
// singletons (the visibility directory) have no release function of their own
static void put_singleton_release(sb *o, const decl *d, const char *value)
{
    if (!decl_has_text(d)) return;
    path_list paths = {0};
    text_paths(d, "", &paths);
    for (int k = 0; k < paths.count; k++) {
        const heap_path *hp = &paths.items[k];
        if (hp->list) sb_printf(o, " purr_list%d_release(&%s%s, PURR_IN_MATCH);", hp->list->index, value, hp->path);
        else if (hp->map) sb_printf(o, " purr_map%d_release(&%s%s, PURR_IN_MATCH);", hp->map->index, value, hp->path);
        else if (hp->grid) sb_printf(o, " purr_grid_release(&%s%s, &%s, PURR_IN_MATCH);", value, hp->path, grid_shape_name(hp->grid));
        else if (hp->array) sb_printf(o, " purr_array%d_release(&%s%s, PURR_IN_MATCH);", hp->array->index, value, hp->path);
        else sb_printf(o, " purr_text_release(&%s%s, PURR_IN_MATCH);", value, hp->path);
    }
}

static void gen_shard_singletons(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const client_codec *codec = &g->value_codec;
    sb_put(o, "PURR_HELPER void purr_shard_put_singleton(purr_writer *out, const purr_world *w, const uint32_t i)\n{\n"
              "    (void)out;\n    (void)w;\n    switch (i) {\n");
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (!shard_shares(prog, d)) continue;
        sb_printf(o, "    case %du: purr_client_put%d(out, &w->%s, 0); break;\n", shard_singleton(prog, d),
                  client_codec_id(codec, (type){TY_SINGLETON, (decl *)d}), type_cname(d));
    }
    sb_put(o, "    default: break;\n    }\n}\n\n");
    // Read into the world (`keep`), what it had going; or read past. False,
    // changing nothing, for bytes that aren't one
    sb_put(o, "PURR_HELPER bool purr_shard_take_singleton(purr_world *w, purr_reader *in, const uint32_t i, const bool keep)\n{\n"
              "    uint64_t budget = SIZE_MAX;\n    (void)budget;\n    (void)w;\n    (void)in;\n    (void)keep;\n    switch (i) {\n");
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (!shard_shares(prog, d)) continue;
        const char *name = type_cname(d);
        sb_printf(o, "    case %du: {\n        %s v;\n        memset(&v, 0, sizeof v);\n"
                     "        if (!purr_client_get%d(in, &v, PURR_IN_MATCH, 0, &budget)) {", shard_singleton(prog, d), name,
                  client_codec_id(codec, (type){TY_SINGLETON, (decl *)d}));
        put_singleton_release(o, d, "v.");
        sb_put(o, " return false; }\n        if (!keep) {");
        put_singleton_release(o, d, "v.");
        sb_put(o, " return true; }\n        ");
        char current[160];
        snprintf(current, sizeof current, "w->%s.", name);
        put_singleton_release(o, d, current);
        sb_put(o, "\n");
        sb_printf(o, "        w->%s = v;\n        return true;\n    }\n", name);
    }
    sb_put(o, "    default: return false;\n    }\n}\n\n");
    // The fields of singletons holding a C library's state ([Native]) but those, the root's, as their bytes
    sb_put(o, "PURR_HELPER void purr_shard_put_shared(purr_writer *out, const purr_world *w)\n{\n    (void)out;\n    (void)w;\n");
    sb shared_size = {0};
    sb_put(&shared_size, "0u");
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (!d->native_state) continue;
        for (int k = 0; k < d->fields.count; k++) {
            const field *f = &d->fields.items[k];
            if (f->native || f->hidden || f->is_local) continue;
            sb_printf(o, "    purr_write_bytes(out, &w->%s.%s, sizeof w->%s.%s);\n", type_cname(d), field_cname(f), type_cname(d), field_cname(f));
            sb_printf(&shared_size, " + sizeof(((purr_world *)0)->%s.%s)", type_cname(d), field_cname(f));
        }
    }
    sb_put(o, "}\n\n");
    // ...and taken back into the world, on any shard but the root
    sb_printf(o, "PURR_HELPER void purr_shard_apply_shared(purr_world *w)\n{\n"
                 "    const purr_shard_state *s = &w->purr_shard_state;\n"
                 "    if (!s->shard || s->role == PURR_SHARD_ROOT_ROLE || purr_list_count(s->shared) != (int32_t)(%s)) return;\n"
                 "    uint32_t size;\n    bool copied;\n"
                 "    const uint8_t *flat = purr_shard_bytes_flat(s->shared, &size, &copied);\n"
                 "    purr_reader r = {flat, size, 0, false};\n    (void)r;\n", shared_size.data);
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (!d->native_state) continue;
        for (int k = 0; k < d->fields.count; k++) {
            const field *f = &d->fields.items[k];
            if (f->native || f->hidden || f->is_local) continue;
            sb_printf(o, "    memcpy(&w->%s.%s, purr_read_bytes(&r, sizeof w->%s.%s), sizeof w->%s.%s);\n", type_cname(d),
                      field_cname(f), type_cname(d), field_cname(f), type_cname(d), field_cname(f));
        }
    }
    if (prog->time_scale) sb_put(o, "    purr_time_latch(w);\n");
    sb_put(o, "    purr_shard_bytes_done(s->shared, flat, copied);\n}\n\n");
    // A region's code wrote them: they go to the root, which takes them as its own
    // (PURR_SHARD_SHARED), and the region keeps them meanwhile
    sb_printf(o, "PURR_HELPER void purr_shard_send_shared(purr_world *w)\n{\n"
                 "    purr_shard_state *s = &w->purr_shard_state;\n"
                 "    if (!s->shard || s->role == PURR_SHARD_ROOT_ROLE || !(%s)) return;\n"
                 "    purr_writer now = {.grows = true};\n    purr_shard_put_shared(&now, w);\n"
                 "    if (now.overflow) purr_out_of_memory();\n"
                 "    uint32_t size;\n    bool copied;\n"
                 "    const uint8_t *flat = purr_shard_bytes_flat(s->shared, &size, &copied);\n"
                 "    const bool same = size == now.size && (!size || memcmp(flat, now.data, size) == 0);\n"
                 "    purr_shard_bytes_done(s->shared, flat, copied);\n"
                 "    if (!same && size == now.size) { // What the root last said, written over: tell it\n"
                 "        purr_writer m = purr_shard_begin(w, PURR_SHARD_SHARED, true);\n"
                 "        purr_write_bytes(&m, now.data, now.size);\n"
                 "        purr_shard_post(w, PURR_SHARD_TO_SHARD, (uint32_t)PURR_SHARD_ROOT, (purr_entity){0}, &m);\n"
                 "        purr_shard_bytes_set(&s->shared, now.data, now.size, PURR_IN_MATCH);\n    }\n"
                 "    free(now.data);\n}\n\n", shared_size.data);
    // ...and the root's, taking what a region wrote
    sb_printf(o, "PURR_HELPER bool purr_shard_take_shared(purr_world *w, purr_reader *r)\n{\n"
                 "    if (r->size - r->at != (uint32_t)(%s)) return false;\n"
                 "    if (w->purr_shard_state.role != PURR_SHARD_ROOT_ROLE) return true; // Not its to keep\n", shared_size.data);
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (!d->native_state) continue;
        for (int k = 0; k < d->fields.count; k++) {
            const field *f = &d->fields.items[k];
            if (f->native || f->hidden || f->is_local) continue;
            if (d == prog->time_scale && k > 0) { // What the match has lost to its scale is the root's to count
                sb_printf(o, "    (void)purr_read_bytes(r, sizeof w->%s.%s);\n", type_cname(d), field_cname(f));
                continue;
            }
            sb_printf(o, "    memcpy(&w->%s.%s, purr_read_bytes(r, sizeof w->%s.%s), sizeof w->%s.%s);\n", type_cname(d),
                      field_cname(f), type_cname(d), field_cname(f), type_cname(d), field_cname(f));
        }
    }
    sb_put(o, "    (void)w;\n    return !r->failed;\n}\n\n");
    sb_printf(o, "PURR_SHARD_FN uint8_t *purr_shard_singletons_of(const void *world, uint32_t *size)\n{\n"
                 "    const purr_world *w = world;\n    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);\n"
                 "    const uint64_t owned = (uint64_t)w->purr_shard_state.singletons;\n"
                 "    *size = 0;\n    if (!w->purr_shard_state.shard) return NULL;\n"
                 "    purr_writer out = {.grows = true};\n    uint32_t count = 0;\n"
                 "    for (uint32_t i = 0; i < %du; i++) count += (owned >> i) & 1u;\n"
                 "    purr_write_u32(&out, count);\n"
                 "    for (uint32_t i = 0; i < %du; i++) {\n"
                 "        if (!((owned >> i) & 1u)) continue;\n"
                 "        purr_write_u32(&out, i);\n        purr_shard_put_singleton(&out, w, i);\n    }\n"
                 "    // Then the root's fields of its singletons holding [Native] state: u32 their size, and their bytes\n"
                 "    const uint32_t at = out.size;\n    purr_write_u32(&out, 0u);\n    purr_shard_put_shared(&out, w);\n"
                 "    if (!out.overflow) purr_shard_patch_u32(out.data + at, out.size - at - 4u);\n"
                 "    if (out.overflow) purr_out_of_memory();\n    *size = out.size;\n    return out.data;\n}\n\n",
              shard_singleton_count(prog), shard_singleton_count(prog));
}

// Whether an archetype's entities have a position: a [Position] or a Transform
static bool shard_placed(gen *g, const int a)
{
    const program *prog = g->prog;
    if (shard_uses(prog, prog->transform) && arch_stores(g, a, prog->transform->index)) return true;
    for (int k = 0; k < prog->positions.count; k++) {
        const decl *d = prog->positions.items[k].component;
        if (shard_uses(prog, d) && arch_stores(g, a, d->index)) return true;
    }
    return false;
}

// The Entity fields of an archetype's components, the engine's aside, in
// order: one with no position goes with the first of them that names one. In
// `out`, the C that reads each, by entity `e`; empty for none
static void shard_named(gen *g, const int a, sb *out)
{
    const program *prog = g->prog;
    for (int c = 0; c < prog->components.count; c++) {
        const decl *comp = prog->components.items[c];
        if (!arch_stores(g, a, c) || comp->builtin || comp->is_local || comp->is_scene) continue;
        for (int k = 0; k < comp->fields.count; k++) {
            const field *f = &comp->fields.items[k];
            if (f->type.kind != TY_ENTITY || f->is_local || f->hidden) continue;
            sb_put(out, "    ");
            if (comp_sparse(g, c)) sb_printf(out, "if (%s) ", presence_cell(g, "w", a, c, "row", false));
            sb_printf(out, "{\n        const purr_entity n = purr_get_%s(w, e).%s;\n"
                           "        if (!purr_entity_is_null(n) && !purr_entity_equal(n, e) && (!here || purr_entity_alive(&w->entities, n))) return n;\n    }\n",
                      type_cname(comp), field_cname(f));
        }
    }
}

// Lending what this shard owns to the shard that asked, and moving what's
// left its region: either goes as an ARRIVE, and what went stays here as a
// ghost of the shard it went to (on the root, which holds no copies, it goes)
static void gen_shard_moves(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const char *heard = shard_tells_any(prog) ? "    purr_shard_put_heard(&m, w, root); // ...and what it heard of what the match was told\n" : "";
    if (heard[0]) gen_shard_told_moves(g);
    sb_printf(o, "PURR_HELPER void purr_shard_send_tree(purr_world *w, const purr_entity root, const int32_t to, const uint8_t flags)\n{\n"
              "    purr_writer m = purr_shard_begin(w, PURR_SHARD_ARRIVE, true);\n"
              "    purr_write_u8(&m, flags);\n    purr_write_u32(&m, (uint32_t)purr_shard_self(w));\n"
              "    purr_write_u32(&m, (uint32_t)w->Time.tick); // It ran every one before\n"
              "    purr_shard_put_tree(&m, w, root);\n"
              "    purr_shard_send_tasks(&m, w, root); // Its tasks go on where it goes\n"
              "%s"
              "    purr_shard_post(w, PURR_SHARD_TO_SHARD, (uint32_t)to, root, &m);\n"
              "    w->purr_shard_state.moves++; // It left\n"
              "    if (w->purr_shard_state.role == PURR_SHARD_ROOT_ROLE && !purr_shard_regional(w)) purr_shard_remove_tree(w, root, true);\n"
              "    else purr_shard_mark_tree(w, root, true, to);\n}\n\n"
              "PURR_HELPER void purr_shard_lend(purr_world *w, const purr_shard_ref key, const int32_t to)\n{\n"
              "    const purr_entity e = key.entity;\n    if (key.singleton) {\n"
              "        purr_writer m = purr_shard_begin(w, PURR_SHARD_SINGLETON, true);\n"
              "        purr_write_u32(&m, (uint32_t)(key.singleton - 1u));\n        purr_write_u32(&m, (uint32_t)purr_shard_self(w));\n"
              "        purr_shard_put_singleton(&m, w, (uint32_t)(key.singleton - 1u));\n"
              "        purr_shard_post(w, PURR_SHARD_TO_SHARD, (uint32_t)to, (purr_entity){0}, &m);\n"
              "        w->purr_shard_state.singletons = (int64_t)((uint64_t)w->purr_shard_state.singletons & ~((uint64_t)1 << (key.singleton - 1u)));\n"
              "        return;\n    }\n"
              "    purr_shard_send_tree(w, %s, to, PURR_SHARD_BORROWED);\n}\n\n"
              // An entity with no position, to the shard that owns the entity
              // it goes with, whichever that is now: it goes from here
              "PURR_HELPER void purr_shard_send_tree_with(purr_world *w, const purr_entity root, const purr_entity anchor)\n{\n"
              "    purr_writer m = purr_shard_begin(w, PURR_SHARD_ARRIVE, true);\n"
              "    purr_write_u8(&m, 0u);\n    purr_write_u32(&m, (uint32_t)purr_shard_self(w));\n"
              "    purr_write_u32(&m, (uint32_t)w->Time.tick);\n"
              "    purr_shard_put_tree(&m, w, root);\n"
              "    purr_shard_send_tasks(&m, w, root);\n"
              "%s"
              "    purr_shard_post(w, PURR_SHARD_TO_OWNER, 0u, anchor, &m);\n"
              "    w->purr_shard_state.moves++;\n"
              "    purr_shard_remove_tree(w, root, true);\n}\n\n"
              "\n", heard, prog->hierarchy[0] ? "purr_shard_top(w, e)" : "e", heard);
    // Entities kept together: each [Together] field joins the entity that has
    // it and the one it names, and an entity with no position joins the first
    // entity it names. Each group goes where its lead is: the member with a
    // position, then the lowest handle, so every shard that sees the group
    // picks the same one
    sb_printf(o, "typedef struct purr_shard_tie {\n    purr_shard_ref key;\n    purr_entity e;\n    uint32_t up, lead;\n    bool placed;\n} purr_shard_tie;\n\n"
              "typedef struct purr_shard_ties {\n    purr_shard_tie *at;\n    uint32_t count, room, *slots, slot_count;\n} purr_shard_ties;\n\n"
              "PURR_HELPER uint32_t purr_shard_tie_slot(const purr_shard_ref key, const uint32_t slot_count)\n{\n"
              "    return (uint32_t)(purr_entity_hash(key.singleton, key.entity)) & (slot_count - 1u);\n}\n\n"
              "PURR_HELPER uint32_t purr_shard_tie_find(const purr_shard_ties *l, const purr_entity e)\n{\n"
              "    if (!l->slot_count) return UINT32_MAX;\n"
              "    const purr_shard_ref key = purr_shard_key(e);\n"
              "    for (uint32_t h = purr_shard_tie_slot(key, l->slot_count);; h = (h + 1u) & (l->slot_count - 1u)) {\n"
              "        const uint32_t at = l->slots[h];\n"
              "        if (!at) return UINT32_MAX;\n"
              "        if (!purr_shard_ref_compare(l->at[at - 1u].key, key)) return at - 1u;\n    }\n}\n\n"
              "PURR_HELPER uint32_t purr_shard_tie_add(purr_shard_ties *l, const purr_world *w, const purr_entity e)\n{\n"
              "    const uint32_t found = purr_shard_tie_find(l, e);\n"
              "    if (found != UINT32_MAX) return found;\n"
              "    if (l->count == l->room) {\n"
              "        l->room = l->room ? l->room * 2u : 16u;\n"
              "        l->at = realloc(l->at, l->room * sizeof *l->at);\n        if (!l->at) purr_out_of_memory();\n    }\n"
              "    if ((l->count + 1u) * 2u > l->slot_count) { // The slots again, twice as many\n"
              "        free(l->slots);\n"
              "        l->slot_count = l->slot_count ? l->slot_count * 2u : 32u;\n"
              "        l->slots = calloc(l->slot_count, sizeof *l->slots);\n        if (!l->slots) purr_out_of_memory();\n"
              "        for (uint32_t i = 0; i < l->count; i++) {\n"
              "            uint32_t h = purr_shard_tie_slot(l->at[i].key, l->slot_count);\n"
              "            while (l->slots[h]) h = (h + 1u) & (l->slot_count - 1u);\n"
              "            l->slots[h] = i + 1u;\n        }\n    }\n"
              "    const uint32_t n = l->count++;\n"
              "    double p[3];\n"
              "    l->at[n] = (purr_shard_tie){purr_shard_key(e), e, n, n, purr_shard_where(w, e, p)};\n"
              "    uint32_t h = purr_shard_tie_slot(l->at[n].key, l->slot_count);\n"
              "    while (l->slots[h]) h = (h + 1u) & (l->slot_count - 1u);\n"
              "    l->slots[h] = n + 1u;\n    return n;\n}\n\n"
              "PURR_HELPER uint32_t purr_shard_tie_top(purr_shard_ties *l, uint32_t i)\n{\n"
              "    while (l->at[i].up != i) {\n        l->at[i].up = l->at[l->at[i].up].up;\n        i = l->at[i].up;\n    }\n"
              "    return i;\n}\n\n"
              // The lower handle tops a group, so its lead starts as the lowest
              "PURR_HELPER void purr_shard_tie_join(purr_shard_ties *l, const purr_world *w, %spurr_entity a, %spurr_entity b)\n{\n"
              "%s"
              "    if (purr_entity_is_null(b) || purr_entity_equal(a, b) || !purr_entity_alive(&w->entities, b)) return;\n"
              "    uint32_t x = purr_shard_tie_top(l, purr_shard_tie_add(l, w, a));\n"
              "    uint32_t y = purr_shard_tie_top(l, purr_shard_tie_add(l, w, b));\n"
              "    if (x == y) return;\n"
              "    if (purr_shard_ref_compare(l->at[y].key, l->at[x].key) < 0) {\n        const uint32_t t = x;\n        x = y;\n        y = t;\n    }\n"
              "    l->at[y].up = x;\n}\n\n"
              // The entity the group of `e` goes with, or null for one in none
              "PURR_HELPER purr_entity purr_shard_tie_lead(purr_shard_ties *l, const purr_entity e)\n{\n"
              "    const uint32_t at = purr_shard_tie_find(l, e);\n"
              "    if (at == UINT32_MAX) return (purr_entity){0};\n"
              "    return l->at[l->at[purr_shard_tie_top(l, at)].lead].e;\n}\n\n",
              prog->hierarchy[0] ? "" : "const ", prog->hierarchy[0] ? "" : "const ",
              prog->hierarchy[0] ? "    a = purr_shard_top(w, a); // A tree goes whole\n    b = purr_shard_top(w, b);\n" : "");
    // The first entity an entity with no position names (only one alive here, with `here`)
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a) || shard_placed(g, a)) continue;
        sb named = {0};
        shard_named(g, a, &named);
        if (named.len) {
            sb_printf(o, "PURR_HELPER purr_entity purr_shard_first_named_%d(const purr_world *w, const purr_entity e, const bool here)\n{\n"
                         "    const purr_location loc = purr_entity_location(&w->entities, e);\n"
                         "    const uint32_t row = loc.row;\n    (void)row;\n%s    return (purr_entity){0};\n}\n\n", a, named.data);
        }
    }
    sb_put(o, "PURR_HELPER void purr_shard_ties_of(purr_shard_ties *l, const purr_world *w)\n{\n    (void)l;\n    (void)w;\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb body = {0};
        for (int m = 0; m < prog->together.count; m++) {
            const struct field_mark *mark = &prog->together.items[m];
            const int c = mark->component->index;
            if (!shard_uses(prog, mark->component) || !arch_stores(g, a, c)) continue;
            sb_put(&body, "        ");
            if (comp_sparse(g, c)) sb_printf(&body, "if (%s) ", presence_cell(g, "w", a, c, "row", false));
            sb_printf(&body, "purr_shard_tie_join(l, w, e, purr_get_%s(w, e).%s);\n", type_cname(mark->component),
                      field_cname(&mark->component->fields.items[mark->field]));
        }
        if (!shard_placed(g, a)) { // With no position: with the first entity it names that's here
            sb named = {0};
            shard_named(g, a, &named);
            if (named.len) {
                if (prog->hierarchy[0]) sb_put(&body, "        if (purr_entity_is_null(purr_parent_of(w, e))) {\n");
                else sb_put(&body, "        {\n");
                sb_printf(&body, "            const purr_entity first = purr_shard_first_named_%d(w, e, true);\n"
                                 "            if (!purr_entity_is_null(first)) purr_shard_tie_join(l, w, e, first);\n        }\n", a);
            }
        }
        if (body.len) {
            sb_printf(o, "    for (uint32_t row = 0; row < w->%s.count; row++) {\n", arch_name(g, a));
            sb_printf(o, "        if (purr_row_gone(%s)) continue; // A hole (purr_table_remove)\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
            sb_printf(o, "        const purr_entity e = *%s;\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
            sb_put(o, body.data);
            sb_put(o, "    }\n");
        }
    }
    // What acts on what (Shards.Together): each pair one group while it does
    sb_put(o, "    const purr_list touching = w->purr_shard_state.touching;\n"
              "    for (int32_t k = 0; k + 3 <= purr_list_count(touching); k += 3) {\n"
              "        const purr_entity a = purr_shard_unkey(purr_shard_ref_at(touching, k));\n"
              "        if (purr_entity_alive(&w->entities, a)) purr_shard_tie_join(l, w, a, purr_shard_unkey(purr_shard_ref_at(touching, k + 1)));\n"
              "    }\n");
    // Each group's lead: a member with a position before one without, then the lowest handle
    sb_put(o, "    for (uint32_t i = 0; i < l->count; i++) {\n"
              "        const uint32_t top = purr_shard_tie_top(l, i);\n"
              "        const purr_shard_tie *lead = &l->at[l->at[top].lead];\n"
              "        if (l->at[i].placed && (!lead->placed || purr_shard_ref_compare(l->at[i].key, lead->key) < 0)) l->at[top].lead = i;\n    }\n}\n\n");
    // Each entity this shard owns whose position is in another shard's region
    // (a quarter of its range past its own, so one on the border doesn't go
    // back and forth), unless it's borrowed for now or held; one in a group
    // where its group's lead is; one with no position where what it names is,
    // or the entity whose code spawned it (purr_follows); and on a retiring
    // shard, everything. What a group this shard leads has elsewhere is asked for
    sb_put(o, "PURR_SHARD_FN void purr_shard_handoff(purr_world *w)\n{\n"
              "    purr_shard_state *s = &w->purr_shard_state;\n"
              "    if (!s->shard || !purr_list_count(s->regions)) return;\n"
              "    purr_shard_ties links = {0};\n    purr_shard_ties_of(&links, w);\n"
              "    uint32_t count = 0, room = 0;\n    purr_entity *going = NULL, *with = NULL;\n    int32_t *to = NULL;\n"
              // What stays with a lead that's here: it goes along if the lead goes now
              "    uint32_t staying = 0, staying_room = 0;\n    purr_entity *stays = NULL, *led_by = NULL;\n");
    if (prog->hierarchy[0]) sb_put(o, "    uint32_t kept_count;\n    purr_entity *const kept = purr_shard_kept(w, &kept_count);\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    for (uint32_t row = 0; row < w->%s.count; row++) {\n", arch_name(g, a));
        sb_printf(o, "        if (purr_row_gone(%s)) continue; // A hole (purr_table_remove)\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        sb_printf(o, "        if (%s) continue; // A ghost: another shard's\n", presence_cell(g, "w", a, prog->shard_ghost->index, "row", false));
        sb_printf(o, "        const purr_entity e = *%s;\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        sb_put(o, "        double p[3];\n"
                  "        const bool placed = purr_shard_where(w, e, p);\n");
        if (prog->hierarchy[0]) {
            sb_put(o, "        if (!placed && !purr_entity_is_null(purr_parent_of(w, e))) continue; // It goes with its root\n"
                      "        if (purr_shard_kept_has(kept, kept_count, e)) continue; // Borrowed, or code that waits here needs it\n");
        } else {
            sb_put(o, "        if (purr_shard_pinned(w, purr_shard_key(e))) continue;\n"
                      "        if (purr_shard_find(s->held, purr_shard_key(e), 1) >= 0) continue; // Code that waits here needs it\n");
        }
        sb_put(o, "        int32_t there = -1;\n        purr_entity anchor = {0};\n        bool led = false;\n"
                  "        const purr_entity lead = purr_shard_tie_lead(&links, e);\n"
                  "        if (!purr_entity_is_null(lead) && !purr_entity_equal(lead, e)) {\n"
                  "            if (purr_has_purr_ghost(w, lead)) { // Its group's lead is another shard's: it goes there\n"
                  "                led = true;\n                there = purr_get_purr_ghost(w, lead).source;\n"
                  "            } else { // Here: it stays with it, and goes along if it goes\n"
                  "                if (staying == staying_room) {\n"
                  "                    staying_room = staying_room ? staying_room * 2u : 16u;\n"
                  "                    stays = realloc(stays, staying_room * sizeof *stays);\n"
                  "                    led_by = realloc(led_by, staying_room * sizeof *led_by);\n"
                  "                    if (!stays || !led_by) purr_out_of_memory();\n                }\n"
                  "                stays[staying] = e;\n                led_by[staying++] = lead;\n"
                  "                continue;\n            }\n        }\n");
        sb named = {0};
        if (!shard_placed(g, a)) shard_named(g, a, &named);
        sb_put(o, "        if (led) {\n"
                  "        } else if (placed) {\n"
                  "            if (purr_shard_mine(w, p, PURR_SHARD_REACH * 0.25)) continue; // Its own region's: the root's too, when it has one\n"
                  "            there = purr_shard_region_of(w, p);\n        }");
        if (named.len) { // What it names isn't here, and isn't known to be gone: it goes to whichever shard has that
            sb_printf(o, " else if (!purr_entity_is_null(purr_shard_first_named_%d(w, e, false))\n"
                         "                   && !purr_entity_alive(&w->entities, purr_shard_first_named_%d(w, e, false))\n"
                         "                   && !purr_shard_owned(w, purr_shard_first_named_%d(w, e, false))) {\n"
                         "            anchor = purr_shard_first_named_%d(w, e, false);\n        }", a, a, a, a);
        }
        sb_printf(o, " else if (%s) {\n"
                     "            anchor = purr_get_purr_follows(w, e).of;\n"
                     "            if (purr_shard_owned(w, anchor)) anchor = (purr_entity){0}; // It's here\n"
                     "            else if (purr_entity_alive(&w->entities, anchor) && purr_has_purr_ghost(w, anchor)) {\n"
                     "                there = purr_get_purr_ghost(w, anchor).source;\n                anchor = (purr_entity){0};\n            }\n"
                     "        }\n",
                  presence_cell(g, "w", a, prog->shard_anchor->index, "row", false));
        sb_put(o, "        if (there < 0 && purr_entity_is_null(anchor) && s->into) there = s->into - 1; // Retiring\n"
                  "        if (purr_entity_is_null(anchor) && (there < 0 || there == purr_shard_self(w))) continue;\n"
                  "        if (count == room) {\n"
                  "            room = room ? room * 2u : 16u;\n"
                  "            going = realloc(going, room * sizeof *going);\n            to = realloc(to, room * sizeof *to);\n"
                  "            with = realloc(with, room * sizeof *with);\n"
                  "            if (!going || !to || !with) purr_out_of_memory();\n        }\n"
                  "        going[count] = e;\n        with[count] = anchor;\n        to[count++] = there;\n    }\n");
    }
    // What stays with a lead that goes now goes with it, in the same tick: a
    // body, its parts, its joint and the joint's other body move together
    sb_put(o, "    for (uint32_t k = 0; k < staying; k++) {\n"
              "        for (uint32_t i = 0; i < count; i++) {\n"
              "            if (!purr_entity_equal(going[i], led_by[k])) continue;\n"
              "            if (count == room) {\n"
              "                room = room ? room * 2u : 16u;\n"
              "                going = realloc(going, room * sizeof *going);\n                to = realloc(to, room * sizeof *to);\n"
              "                with = realloc(with, room * sizeof *with);\n"
              "                if (!going || !to || !with) purr_out_of_memory();\n            }\n"
              "            going[count] = stays[k];\n            with[count] = with[i];\n            to[count++] = to[i];\n"
              "            break;\n        }\n    }\n"
              "    free(stays);\n    free(led_by);\n");
    if (prog->hierarchy[0]) sb_put(o, "    free(kept);\n");
    // A group this shard leads and stays with: what it has on other shards comes here
    sb_put(o, "    for (uint32_t i = 0; i < links.count; i++) {\n"
              "        const purr_entity e = links.at[i].e, lead = purr_shard_tie_lead(&links, e);\n"
              "        if (!purr_has_purr_ghost(w, e) || purr_has_purr_ghost(w, lead)) continue;\n"
              "        bool leaving = false;\n"
              "        for (uint32_t k = 0; k < count && !leaving; k++) leaving = purr_entity_equal(going[k], lead);\n"
              "        if (leaving || purr_shard_requested(w, purr_shard_key(e))) continue;\n"
              "        purr_shard_requested_now(w, purr_shard_key(e));\n"
              "        purr_writer m = purr_shard_begin(w, PURR_SHARD_BORROW, true);\n"
              "        purr_write_u32(&m, (uint32_t)purr_shard_self(w));\n"
              "        purr_write_u64(&m, e.birth);\n        purr_write_u64(&m, e.lineage);\n"
              "        purr_shard_post(w, PURR_SHARD_TO_OWNER, 0u, e, &m);\n    }\n"
              "    free(links.at);\n    free(links.slots);\n");
    sb_put(o, "    for (uint32_t i = 0; i < count; i++) {\n"
              "        if (!purr_entity_alive(&w->entities, going[i]) || purr_has_purr_ghost(w, going[i])) continue;\n"
              "        if (purr_entity_is_null(with[i])) purr_shard_send_tree(w, going[i], to[i], 0u);\n"
              "        else purr_shard_send_tree_with(w, going[i], with[i]);\n"
              "    }\n    free(going);\n    free(with);\n    free(to);\n}\n\n");
}

static void gen_shard_tells(gen *g);

// An event to another shard's entity goes there; a delivery that waits is
// kept with its event and what it touched, and runs when this shard owns all of it
static void gen_shard_events(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const client_codec *codec = &g->value_codec;
    for (int i = 0; i < prog->events.count; i++) {
        const decl *d = prog->events.items[i];
        if (d->is_local || !has_handlers(d, false)) continue;
        const char *name = type_cname(d);
        const bool queued = is_queued(prog, d);
        if (queued) {
            sb_printf(o, "PURR_SHARD_FN void purr_shard_forward_%s(purr_world *w, const purr_entity target, const %s *value, const purr_player_id *sender)\n{\n"
                         "    purr_writer m = purr_shard_begin(w, PURR_SHARD_EVENT, true);\n"
                         "    purr_write_u64(&m, target.birth);\n    purr_write_u64(&m, target.lineage);\n"
                         "    purr_write_u32(&m, %du);\n    purr_write_u32(&m, sender ? sender->id : 0u);\n"
                         "    purr_write_u64(&m, purr_event_cause);\n"
                         "    purr_client_put%d(&m, value, 0);\n"
                         "    purr_shard_post(w, PURR_SHARD_TO_OWNER, 0u, target, &m);\n}\n\n",
                      name, name, d->index, client_codec_id(codec, (type){TY_EVENT, (decl *)d}));
        }
        if (!shard_parks(prog, d)) continue;
        // An [Each] handler's, for one entity: that waits to be here too, as it may be lent meanwhile
        const bool each = shard_has_each(prog, d);
        const char *itself = each ? "itself" : "0u";
        sb_printf(o, "PURR_SHARD_FN void purr_shard_park_%s(purr_world *w, const purr_entity target, const %s *value, const purr_player_id *sender)\n{\n"
                     "    (void)value;\n"
                     "    purr_writer r = {.grows = true};\n    purr_write_u32(&r, 0u); // Its size, once written\n"
                     "    purr_write_u32(&r, purr_shard_code);\n    purr_write_u64(&r, target.birth);\n    purr_write_u64(&r, target.lineage);\n"
                     "    purr_write_u32(&r, (uint32_t)(purr_shard_since ? purr_shard_since : w->Time.tick));\n"
                     "    purr_write_u32(&r, sender ? sender->id : 0u);\n"
                     "    const uint32_t needs = purr_shard_touched(w->purr_shard_now, purr_shard_code, target, purr_shard_occurrence, NULL, 0u);\n"
                     "    purr_shard_ref *touched = needs ? malloc(needs * sizeof *touched) : NULL;\n"
                     "    if (needs && !touched) purr_out_of_memory();\n"
                     "    purr_shard_touched(w->purr_shard_now, purr_shard_code, target, purr_shard_occurrence, touched, needs);\n", name, name);
        if (each) sb_printf(o, "    const uint32_t itself = purr_shard_code != %du;\n", shard_code_event(prog, d));
        sb_printf(o, "    purr_write_u32(&r, needs + %s);\n"
                     "    for (uint32_t k = 0; k < needs; k++) {\n"
                     "        purr_shard_write_ref(&r, touched[k]);\n    }\n", itself);
        if (each) sb_put(o, "    if (itself) purr_shard_write_ref(&r, purr_shard_key(target));\n");
        sb_put(o, "    free(touched);\n    purr_write_u64(&r, purr_event_cause);\n");
        if (queued) sb_printf(o, "    purr_client_put%d(&r, value, 0);\n", client_codec_id(codec, (type){TY_EVENT, (decl *)d}));
        sb_put(o, "    if (r.overflow) purr_out_of_memory();\n    purr_shard_patch(&r, 0u, r.size);\n"
                  "    purr_shard_bytes_append(&w->purr_shard_state.waits, r.data, r.size, PURR_IN_MATCH);\n    free(r.data);\n}\n\n");
    }

    // A destroy whose Destroyed handlers touched what this shard doesn't own
    // waits with them: the entity and its tree stay, marked purr_dying, which
    // nothing runs for, until this shard owns what they touched
    const int dying = prog->shard_dying->index;
    sb_put(o, "PURR_HELPER void purr_shard_dying_one(purr_world *w, const purr_entity e, const bool dying)\n{\n"
              "    const purr_location loc = purr_entity_location(&w->entities, e);\n"
              "    const purr_dying v = {dying ? (purr_shard_since ? purr_shard_since : w->Time.tick) : 0};\n    (void)v;\n"
              "    switch (loc.archetype) {\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    case %d: %s = dying ? 1u : 0u; %s; break;\n", a, presence_cell(g, "w", a, dying, "loc.row", true),
                  comp_put(g, "w", a, dying, "loc.row", "v"));
    }
    sb_put(o, "    default: break;\n    }\n}\n\n"
              "PURR_HELPER void purr_shard_dying_tree(purr_world *w, const purr_entity root, const bool dying)\n{\n");
    if (prog->hierarchy[0]) {
        sb_put(o, PURR_SHARD_EACH_OF_TREE " purr_shard_dying_one(w, e, dying);\n}\n\n");
    } else {
        sb_put(o, "    purr_shard_dying_one(w, root, dying);\n}\n\n");
    }
    sb_printf(o, "PURR_SHARD_FN bool purr_shard_destroy_waits(purr_world *w, const purr_entity e)\n{\n"
                 "    if (!w->purr_shard_state.shard || !purr_entity_alive(&w->entities, e)\n"
                 "        || !purr_shard_skips(w->purr_shard_now, %du, e, 0u)) return false;\n"
                 "    const uint32_t needs = purr_shard_touched(w->purr_shard_now, %du, e, 0u, NULL, 0u);\n"
                 "    purr_shard_ref *touched = malloc((needs + 1u) * sizeof *touched);\n"
                 "    if (!touched) purr_out_of_memory();\n"
                 "    purr_shard_touched(w->purr_shard_now, %du, e, 0u, touched, needs);\n"
                 "    touched[needs] = purr_shard_key(e); // ...and the entity itself, which may be lent meanwhile\n"
                 "    purr_writer r = {.grows = true};\n    purr_write_u32(&r, 0u);\n"
                 "    purr_write_u32(&r, %du);\n    purr_write_u64(&r, e.birth);\n    purr_write_u64(&r, e.lineage);\n"
                 "    purr_write_u32(&r, (uint32_t)(purr_shard_since ? purr_shard_since : w->Time.tick));\n    purr_write_u32(&r, 0u);\n"
                 "    purr_write_u32(&r, needs + 1u);\n"
                 "    for (uint32_t k = 0; k <= needs; k++) {\n"
                 "        purr_shard_write_ref(&r, touched[k]);\n    }\n"
                 "    free(touched);\n    purr_write_u64(&r, purr_event_cause);\n"
                 "    if (r.overflow) purr_out_of_memory();\n    purr_shard_patch(&r, 0u, r.size);\n"
                 "    purr_shard_bytes_append(&w->purr_shard_state.waits, r.data, r.size, PURR_IN_MATCH);\n    free(r.data);\n"
                 "    purr_shard_dying_tree(w, e, true);\n"
                 "    return true;\n}\n\n",
              shard_code_event(prog, prog->destroyed), shard_code_event(prog, prog->destroyed),
              shard_code_event(prog, prog->destroyed), shard_code_event(prog, prog->destroyed));

    // The deliveries that waited and can run now, as the tick's changes start:
    // each in full, as when it was sent, knowing how long it waited (Shards.delay)
    sb_put(o, "PURR_SHARD_FN void purr_shard_resume(purr_world *w)\n{\n"
              "    purr_shard_state *s = &w->purr_shard_state;\n"
              "    if (!s->shard || !purr_list_count(s->waits)) return;\n"
              "    uint32_t size;\n    bool copied;\n"
              "    const uint8_t *flat = purr_shard_bytes_flat(s->waits, &size, &copied);\n"
              "    uint8_t *all = malloc(size ? size : 1u);\n    if (!all) purr_out_of_memory();\n"
              "    memcpy(all, flat, size);\n    purr_shard_bytes_done(s->waits, flat, copied);\n"
              "    purr_writer keep = {.grows = true};\n"
              "    uint32_t *ready = NULL;\n    uint32_t count = 0;\n"
              "    for (uint32_t at = 0; at + 4u <= size;) {\n"
              "        purr_reader r = {all + at, size - at, 0, false};\n"
              "        const uint32_t record = purr_read_u32(&r);\n"
              "        if (record < 4u || record > size - at) break;\n"
              "        const uint32_t code = purr_read_u32(&r);\n"
              "        purr_read_u64(&r);\n        purr_read_u64(&r);\n        purr_read_u32(&r);\n        purr_read_u32(&r);\n"
              "        const uint32_t needs = purr_read_u32(&r);\n"
              "        bool go = code != PURR_SHARD_LEND && !r.failed;\n"
              "        for (uint32_t k = 0; k < needs && go; k++) {\n"
              "            const purr_shard_ref key = purr_shard_read_ref(&r);\n"
              "            go = !r.failed && purr_shard_owned_ref(w, key);\n        }\n"
              "        if (go) {\n"
              "            uint32_t *grown = realloc(ready, (count + 1u) * sizeof *ready);\n"
              "            if (!grown) purr_out_of_memory();\n            ready = grown;\n            ready[count++] = at;\n"
              "        } else purr_write_bytes(&keep, all + at, record);\n"
              "        at += record;\n    }\n"
              "    if (keep.overflow) purr_out_of_memory();\n"
              "    if (count) purr_shard_bytes_set(&s->waits, keep.data, keep.size, PURR_IN_MATCH);\n"
              "    free(keep.data);\n"
              "    const uint64_t cause = purr_event_cause;\n"
              "    for (uint32_t i = 0; i < count; i++) {\n"
              "        purr_reader r = {all + ready[i], size - ready[i], 0, false};\n"
              "        r.size = purr_read_u32(&r);\n"
              "        const uint32_t code = purr_read_u32(&r);\n"
              "        purr_entity target;\n        target.birth = purr_read_u64(&r);\n        target.lineage = purr_read_u64(&r);\n"
              "        const int32_t since = (int32_t)purr_read_u32(&r);\n"
              "        const purr_player_id sender = {purr_read_u32(&r)};\n        (void)sender;\n"
              "        const uint32_t needs = purr_read_u32(&r);\n"
              "        for (uint32_t k = 0; k < needs; k++) (void)purr_shard_read_ref(&r);\n"
              "        purr_event_cause = purr_read_u64(&r);\n"
              "        if (r.failed) continue;\n"
              "        purr_shard_resuming = true;\n"
              "        purr_shard_since = since;\n        purr_shard_delay_now = purr_sub_i(w->Time.tick, since);\n"
              "        uint64_t budget = SIZE_MAX;\n        (void)budget;\n"
              "        switch (code) {\n");
    for (int i = 0; i < prog->events.count; i++) {
        const decl *d = prog->events.items[i];
        if (d->is_local || !has_handlers(d, false) || !shard_parks(prog, d)) continue;
        const char *name = type_cname(d);
        sb_printf(o, "        case %du: {\n", shard_code_event(prog, d));
        if (is_queued(prog, d)) {
            sb_printf(o, "            %s value;\n            memset(&value, 0, sizeof value);\n"
                         "            if (purr_client_get%d(&r, &value, PURR_IN_MATCH, 0, &budget)) purr_dispatch_%s(w, target, &value%s);\n",
                      name, client_codec_id(codec, (type){TY_EVENT, (decl *)d}), name, d->is_command ? ", &sender" : "");
            if (decl_has_text(d)) sb_printf(o, "            purr_release_%s(&value, PURR_IN_MATCH);\n", name);
        } else {
            sb_printf(o, "            purr_dispatch_%s(w, target, &(%s){0});\n", name, name);
        }
        sb_put(o, "            break;\n        }\n");
        for (int k = 0; k < d->handlers.count; k++) { // ...and an [Each] handler's, for the entity it waited for
            const decl *h = d->handlers.items[k];
            if (!shard_each(prog, h)) continue;
            sb_printf(o, "        case %du: {\n            %s value;\n            memset(&value, 0, sizeof value);\n"
                         "            if (purr_client_get%d(&r, &value, PURR_IN_MATCH, 0, &budget)) purr_shard_each_%s(w, target, &value, 0u, 0u);\n",
                      shard_code_each(prog, h), name, client_codec_id(codec, (type){TY_EVENT, (decl *)d}), decl_cname(h));
            if (decl_has_text(d)) sb_printf(o, "            purr_release_%s(&value, PURR_IN_MATCH);\n", name);
            sb_put(o, "            break;\n        }\n");
        }
    }
    // A destroy that waited: its entity isn't dying any more, and goes as any destroyed does
    sb_printf(o, "        case %du:\n"
                 "            if (purr_entity_alive(&w->entities, target)) {\n"
                 "                purr_shard_dying_tree(w, target, false);\n                purr_destroy_now(w, target);\n            }\n"
                 "            break;\n",
              shard_code_event(prog, prog->destroyed));
    sb_put(o, "        default: break;\n        }\n"
              "        purr_shard_resuming = false;\n        purr_shard_since = 0;\n        purr_shard_delay_now = 0;\n    }\n"
              "    purr_event_cause = cause;\n"
              "    free(ready);\n    free(all);\n}\n\n");
    gen_shard_tells(g);
}

// The events the match has no part in, which only local handlers hear: a shard gathers those of a few ticks and tells them
// all the others as one message (PURR_SHARD_HEARD), so however many a game sends, what the match is played by doesn't wait
// behind them. What may go is counted (`spent`): the first is what every kind of event has together, then what each has of
// its own once that is used up, each as the tick, in bytes, it's used up to.
static void gen_shard_pack(gen *g, const int kinds)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const client_codec *codec = &g->value_codec;
    sb_printf(o, "#define PURR_SHARD_PACK_KINDS %d\n\n", kinds);
    sb_put(o, "PURR_SHARD_FN void purr_shard_hear_pack(purr_world *w, purr_reader *in, const uint32_t from)\n{\n"
              "    uint32_t nth = purr_read_varint(in), tick = purr_read_varint(in);\n    uint64_t budget = SIZE_MAX;\n    (void)budget;\n"
              "    while (in->at < in->size && !in->failed) {\n"
              "        const uint32_t what = purr_read_varint(in);\n"
              "        if (!what) { tick++; continue; }\n"
              "        const uint32_t number = nth++;\n"
              "        switch (what) {\n        case 1u: break;\n");
    for (int i = 0; i < prog->events.count; i++) {
        const decl *d = prog->events.items[i];
        if (!shard_packs(prog, d)) continue;
        const char *name = type_cname(d);
        sb_printf(o, "        case %du: {\n            %s value;\n            memset(&value, 0, sizeof value);\n"
                     "            if (purr_client_get%d(in, &value, PURR_IN_MATCH, 0, &budget)) purr_shard_told_%s(w, (purr_entity){0}, &value, from, 0u, tick, number);\n"
                     "            else in->failed = true;\n",
                  shard_pack_kind(prog, d) + 2, name, client_codec_id(codec, (type){TY_EVENT, (decl *)d}), name);
        if (decl_has_text(d)) sb_printf(o, "            purr_release_%s(&value, PURR_IN_MATCH);\n", name);
        sb_put(o, "            break;\n        }\n");
    }
    sb_put(o, "        default: in->failed = true; break;\n        }\n    }\n}\n\n");
    sb_put(o, "PURR_HELPER bool purr_shard_pack_room(const purr_world *w, const int32_t kind)\n{\n"
              "    const purr_list spent = w->purr_shard_state.spent;\n    if (!purr_list_count(spent)) return true;\n"
              "    const int64_t until = (int64_t)w->Time.tick + PURR_SHARD_HEARD_BURST;\n"
              "    return purr_shard_long(spent, 0) < until * PURR_SHARD_HEARD_BYTES || purr_shard_long(spent, kind + 1) < until * PURR_SHARD_HEARD_SPARE;\n}\n\n"
              // The others' it shares what goes to a machine with: the root shares with nobody
              "PURR_HELPER int32_t purr_shard_pack_others(const purr_world *w)\n{\n"
              "    const int32_t others = purr_shard_root(w) ? 1 : purr_list_count(w->purr_shard_state.regions) / 7 - 1;\n"
              "    return others > 1 ? others : 1;\n}\n\n"
              "PURR_SHARD_FN void purr_shard_pack_go(purr_world *w)\n{\n"
              "    purr_shard_state *s = &w->purr_shard_state;\n    if (!purr_list_count(s->pack)) return;\n"
              "    uint32_t size;\n    bool copied;\n"
              "    const uint8_t *flat = purr_shard_bytes_flat(s->pack, &size, &copied);\n"
              "    purr_writer m = purr_shard_begin(w, PURR_SHARD_HEARD, true);\n    purr_write_bytes(&m, flat, size);\n"
              "    purr_shard_bytes_done(s->pack, flat, copied);\n    if (m.overflow) purr_out_of_memory();\n"
              "    if (purr_sub_i(w->Time.tick, s->came) < PURR_SHARD_HEARD_CAME && !purr_shard_root(w)) {\n"
              "        purr_reader own = {m.data + 9u, m.size - 9u, 0, false};\n"
              "        purr_shard_hear_pack(w, &own, (uint32_t)purr_shard_self(w)); // Those that heard it as it was sent know its number\n    }\n"
              "    purr_list_clear(&s->pack, 1u);\n"
              "    int32_t every = purr_shard_pack_others(w) / 8;\n"
              "    every = every < PURR_SHARD_HEARD_EVERY ? PURR_SHARD_HEARD_EVERY : every > PURR_SHARD_HEARD_SELDOM ? PURR_SHARD_HEARD_SELDOM : every;\n"
              "    s->due = purr_add_i(w->Time.tick, every);\n"
              "    purr_shard_post(w, PURR_SHARD_TO_ALL, 0u, (purr_entity){0}, &m);\n}\n\n"
              // One of a kind the match has a part in goes by itself, its number between theirs
              "PURR_SHARD_FN void purr_shard_pack_pass(purr_world *w)\n{\n"
              "    static const uint8_t passed = 1u;\n"
              "    if (purr_list_count(w->purr_shard_state.pack)) purr_shard_bytes_append(&w->purr_shard_state.pack, &passed, 1u, PURR_IN_MATCH);\n}\n\n"
              // `ordered`: it goes with this tick's messages, ahead of what is sent after it
              "PURR_SHARD_FN void purr_shard_pack_add(purr_world *w, const int32_t kind, purr_writer *event, const bool ordered)\n{\n"
              "    purr_shard_state *s = &w->purr_shard_state;\n    const int32_t tick = w->Time.tick;\n"
              "    if (!purr_list_count(s->spent)) purr_list_resize(&s->spent, PURR_SHARD_PACK_KINDS + 1, 24u, PURR_IN_MATCH);\n"
              "    const bool own = purr_shard_long(s->spent, 0) >= ((int64_t)tick + PURR_SHARD_HEARD_BURST) * PURR_SHARD_HEARD_BYTES;\n"
              "    int64_t *spent = purr_list_at_mut(s->spent, own ? kind + 1 : 0, 24u);\n"
              "    const int64_t now = (int64_t)tick * (own ? PURR_SHARD_HEARD_SPARE : PURR_SHARD_HEARD_BYTES);\n"
              "    *spent = (*spent > now ? *spent : now) + (int64_t)event->size * purr_shard_pack_others(w) * (own ? PURR_SHARD_PACK_KINDS : 1);\n"
              "    purr_writer m = {.grows = true};\n"
              "    s->tells = (int32_t)((uint32_t)s->tells + 1u);\n"
              "    if (!purr_list_count(s->pack)) {\n"
              "        purr_write_varint(&m, (uint32_t)s->tells);\n        purr_write_varint(&m, (uint32_t)tick);\n        s->packed = tick;\n    }\n"
              "    for (; s->packed < tick; s->packed++) purr_write_varint(&m, 0u);\n"
              "    purr_write_bytes(&m, event->data, event->size);\n    if (m.overflow) purr_out_of_memory();\n"
              "    purr_shard_bytes_append(&s->pack, m.data, m.size, PURR_IN_MATCH);\n"
              "    free(m.data);\n    free(event->data);\n"
              "    if (ordered && s->due > tick) s->due = tick;\n}\n\n");
}

// Telling every other shard what was sent to the match, after this one's own handlers took it, and what this shard was
// told, as its tick's changes start: for each entity here but those that heard it before they came, and what came here
// without having heard it
static void gen_shard_tells(gen *g)
{
    const program *prog = g->prog;
    if (!shard_tells_any(prog)) return;
    sb *o = &g->c;
    const client_codec *codec = &g->value_codec;
    const int packs = shard_pack_kind(prog, NULL);
    if (packs) gen_shard_pack(g, packs);
    for (int i = 0; i < prog->events.count; i++) {
        const decl *d = prog->events.items[i];
        if (!shard_tells(prog, d)) continue;
        const char *name = type_cname(d);
        const int put = client_codec_id(codec, (type){TY_EVENT, (decl *)d});
        // What local handlers hear in the order it happened in, whichever shard sent it (purr/shard_client.h): it goes in that order
        const char *ordered = d->builtin ? "true" : "purr_shard_root(w)";
        sb_printf(o, "PURR_SHARD_FN void purr_shard_tell_%s(purr_world *w, const %s *value)\n{\n", name, name);
        if (shard_packs(prog, d)) {
            const int kind = shard_pack_kind(prog, d);
            sb_printf(o, "    if (!w->purr_shard_state.shard || !purr_shard_pack_room(w, %d)) return;\n"
                         "    purr_writer m = {.grows = true};\n    purr_write_varint(&m, %du);\n"
                         "    purr_client_put%d(&m, value, 0);\n    if (m.overflow) purr_out_of_memory();\n"
                         "    purr_shard_pack_add(w, %d, &m, %s);\n}\n\n",
                      kind, kind + 2, put, kind, ordered);
            continue;
        }
        sb_put(o, "    if (!w->purr_shard_state.shard) return;\n    uint32_t nth = 0u;\n");
        if (shard_heard_by_all(prog, d)) {
            if (packs) sb_printf(o, "    if (%s) purr_shard_pack_go(w);\n    else purr_shard_pack_pass(w);\n", ordered);
            sb_put(o, "    nth = (uint32_t)w->purr_shard_state.tells + 1u;\n    w->purr_shard_state.tells = (int32_t)nth;\n");
        }
        sb_printf(o, "    purr_writer m = purr_shard_begin(w, PURR_SHARD_TOLD, true);\n"
                     "    purr_write_u32(&m, %du);\n    purr_write_u64(&m, purr_event_cause);\n    purr_write_u32(&m, (uint32_t)w->Time.tick);\n"
                     "    purr_write_u32(&m, nth); // Whether every machine's local handlers hear it\n"
                     "    purr_client_put%d(&m, value, 0);\n    if (m.overflow) purr_out_of_memory();\n"
                     "    purr_shard_keep_told(w, (uint32_t)purr_shard_self(w), (uint32_t)w->purr_shard_state.sent, 0u, m.data + 9u, m.size - 9u);\n"
                     "    purr_shard_post(w, PURR_SHARD_TO_ALL, 0u, (purr_entity){0}, &m);\n}\n\n",
                  d->index, put);
    }
    sb_put(o, "PURR_SHARD_FN void purr_shard_hear_told(purr_world *w)\n{\n"
              "    purr_shard_state *s = &w->purr_shard_state;\n"
              "    if (!s->shard || !purr_list_count(s->told)) return;\n"
              "    uint32_t size;\n    uint8_t *all = purr_shard_told_copy(w, &size);\n"
              "    const uint64_t cause = purr_event_cause;\n    bool any = false;\n"
              "    for (uint32_t at = 0, record; at + PURR_SHARD_TOLD_AT <= size; at += record) {\n"
              "        purr_reader r = {all + at, size - at, 0, false};\n"
              "        record = purr_read_u32(&r);\n"
              "        if (record < PURR_SHARD_TOLD_AT || record > size - at) break;\n"
              "        r.size = record;\n"
              "        const uint32_t from = purr_read_u32(&r), number = purr_read_u32(&r);\n"
              "        const uint8_t marks = purr_read_u8(&r);\n        const bool coming = (marks & 1u) != 0;\n"
              "        if (!coming && !purr_list_count(s->late)) continue;\n"
              "        any = true;\n");
    if (packs) sb_put(o, "        if (marks & 4u) {\n            purr_shard_hear_pack(w, &r, from);\n            continue;\n        }\n");
    sb_put(o, "        const uint32_t event = purr_read_u32(&r);\n        purr_event_cause = purr_read_u64(&r);\n"
              "        const uint32_t tick = purr_read_u32(&r), nth = purr_read_u32(&r);\n        uint64_t budget = SIZE_MAX;\n"
              "        (void)number;\n        (void)tick;\n        (void)nth;\n        (void)budget;\n"
              "        if (r.failed) break;\n"
              "        switch (event) {\n");
    for (int i = 0; i < prog->events.count; i++) {
        const decl *d = prog->events.items[i];
        if (!shard_tells(prog, d) || shard_packs(prog, d)) continue;
        const char *name = type_cname(d);
        sb_printf(o, "        case %du: {\n            %s value;\n            memset(&value, 0, sizeof value);\n"
                     "            if (purr_client_get%d(&r, &value, PURR_IN_MATCH, 0, &budget)) {\n"
                     "                if (coming) purr_shard_told_%s(w, (purr_entity){0}, &value, from, number, tick, nth);\n"
                     "                for (int32_t k = 0; !coming && k + 3 <= purr_list_count(s->late); k += 3) {\n"
                     "                    if (purr_shard_long(s->late, k + 1) != (int64_t)from || purr_shard_long(s->late, k + 2) != (int64_t)number) continue;\n"
                     "                    purr_shard_told_%s(w, purr_shard_unkey(purr_shard_ref_at(s->late, k)), &value, 0u, 0u, 0u, 0u);\n"
                     "                }\n            }\n",
                  d->index, name, client_codec_id(codec, (type){TY_EVENT, (decl *)d}), name, name);
        if (decl_has_text(d)) sb_printf(o, "            purr_release_%s(&value, PURR_IN_MATCH);\n", name);
        sb_put(o, "            break;\n        }\n");
    }
    sb_put(o, "        default: break;\n        }\n    }\n"
              "    purr_event_cause = cause;\n"
              "    uint32_t kept = 0;\n"
              "    for (uint32_t at = 0, record; any && at + PURR_SHARD_TOLD_AT <= size; at += record) {\n"
              "        purr_reader r = {all + at, size - at, 0, false};\n"
              "        record = purr_read_u32(&r);\n"
              "        if (record < PURR_SHARD_TOLD_AT || record > size - at) break;\n"
              "        uint8_t *const marks = &all[at + PURR_SHARD_TOLD_AT - 1u];\n"
              "        if (*marks & 6u) continue;\n"
              "        *marks = 0u; // Taken, from now on\n"
              "        memmove(all + kept, all + at, record);\n        kept += record;\n    }\n"
              "    if (any) purr_shard_bytes_set(&s->told, all, kept, PURR_IN_MATCH);\n"
              "    free(all);\n"
              "    for (int32_t i = purr_list_count(s->early) - 3; i >= 0; i -= 3) { // Those still to come stay known\n"
              "        const bool here = purr_shard_owned_ref(w, purr_shard_ref_at(s->early, i));\n"
              "        if (!here || purr_shard_long(s->early, i + 2) <= purr_shard_taken(w, (uint32_t)purr_shard_long(s->early, i + 1)))\n"
              "            purr_shard_drop(&s->early, i, 3);\n    }\n"
              "    purr_list_clear(&s->late, 24u);\n}\n\n");
}
