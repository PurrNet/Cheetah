// A dev build's inspector (purr/inspect.h): the match's and the local world's state as view packets, and changes to
// a field of either. A change of the match's is a command (PurrSetField, inspect_prelude), which the server applies
// with purr_inspect_apply in its handler's place.

// The prelude's PurrSetField, or NULL in a build without dev
static const decl *inspect_set_command(const program *prog)
{
    for (int i = 0; i < prog->events.count; i++) {
        if (prog->events.items[i]->inspect_set) return prog->events.items[i];
    }
    return NULL;
}

// PurrSetField's field `name`, as C names it
static const char *inspect_field(const decl *set, const char *name)
{
    for (int i = 0; i < set->fields.count; i++) {
        if (str_eq_c(set->fields.items[i].name, name)) return field_cname(&set->fields.items[i]);
    }
    return name;
}

// What PurrSetField's dispatcher calls in its handler's place: the change written, if it's one purr_inspect_writable
// allows, into the component of the target, if it still has it, or into a singleton of the match (no target).
// Before the dispatchers, which call it.
static void gen_inspect_apply(gen *g)
{
    const program *prog = g->prog;
    const decl *set = inspect_set_command(prog);
    if (!set) return;
    sb *o = &g->c;
    const layout_decls types = layout_types(prog);
    const char *name = type_cname(set);
    sb_put(o, "// A dev build's inspector's change of a field of the match (purr/inspect.h), which PurrSetField takes to the server\n"
              "#include \"purr/inspect.h\"\n\nextern const purr_layout purr_game_layout;\nextern const purr_shapes purr_game_shapes;\n");
    if (prog->plains.count) {
        sb_put(o, "static const purr_layout purr_plain_layout;\n\n");
        gen_plain_ats(g);
    } else {
        sb_put(o, "\n");
    }
    sb_printf(o, "PURR_HELPER void purr_inspect_apply(purr_world *w, const purr_entity target, const %s *f)\n{\n"
                 "    const int64_t words[4] = {f->%s, f->%s, f->%s, f->%s};\n"
                 "    uint8_t bytes[sizeof words];\n    memcpy(bytes, words, sizeof bytes);\n"
                 "    if (f->%s <= 0 || f->%s > (int32_t)sizeof bytes || f->%s < 0) return;\n"
                 "    const uint32_t offset = (uint32_t)f->%s, size = (uint32_t)f->%s;\n"
                 "    if (!purr_inspect_writable(&%s, &purr_game_shapes, f->%s, offset, bytes, size)) return;\n"
                 "%s"
                 "    switch (f->%s) {\n",
              name, inspect_field(set, "a"), inspect_field(set, "b"), inspect_field(set, "c"), inspect_field(set, "d"),
              inspect_field(set, "size"), inspect_field(set, "size"), inspect_field(set, "offset"),
              inspect_field(set, "offset"), inspect_field(set, "size"), plain_layout(prog), inspect_field(set, "type"),
              // Bytes written over that may be a task's handle (task_trace_codegen.inc)
              prog->task_slots[0] ? "    purr_task_touch();\n" : "", inspect_field(set, "type"));
    for (int c = 0; c < prog->components.count; c++) {
        const decl *d = prog->components.items[c];
        if (d->is_local || !embed_component_kept(g, c)) continue;
        const char *cname = type_cname(d);
        if (d->plain) {
            sb_printf(o, "    case %d: { // " STR_FMT "\n        %s v;\n        if (!purr_load_%s(w, target, &v)) return;\n"
                         "        uint8_t *const at = purr_plain_at_%s(w->purr_stores, &v, offset);\n        if (at) memcpy(at, bytes, size);\n"
                         "        purr_store_%s(w, target, &v);\n        return;\n    }\n",
                      layout_index(&types, d), STR_ARG(d->qualified), cname, cname, cname, cname);
            continue;
        }
        sb_printf(o, "    case %d: { // " STR_FMT "\n        %s v;\n        if (!purr_load_%s(w, target, &v)) return;\n"
                     "        memcpy((uint8_t *)&v + offset, bytes, size);\n        purr_store_%s(w, target, &v);\n        return;\n    }\n",
                  layout_index(&types, d), STR_ARG(d->qualified), cname, cname, cname);
    }
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (d->is_local || layout_index(&types, d) < 0) continue;
        if (d->plain) {
            const char *cname = type_cname(d);
            sb_printf(o, "    case %d: { // " STR_FMT "\n        uint8_t *const at = purr_entity_is_null(target) ? purr_plain_at_%s(w->purr_stores, &w->%s, offset) : NULL;\n"
                         "        if (at) memcpy(at, bytes, size);\n        return;\n    }\n",
                      layout_index(&types, d), STR_ARG(d->qualified), cname, cname);
            continue;
        }
        sb_printf(o, "    case %d: // " STR_FMT "\n        if (purr_entity_is_null(target)) memcpy((uint8_t *)&w->%s + offset, bytes, size);\n"
                     "        return;\n",
                  layout_index(&types, d), STR_ARG(d->qualified), type_cname(d));
    }
    sb_put(o, "    default:\n        return;\n    }\n}\n\n");
}

// For each row of the local world's archetype `a`: `body`, with `e` the entity and `i` its row
static void gen_inspect_local_rows(gen *g, const int a, const int c, const char *body)
{
    sb *o = &g->c;
    sb_printf(o, "        for (uint32_t i = 0; i < l->%s.count; i++) {\n", arch_name(g, a));
    sb_printf(o, "            if (purr_row_gone(%s)) continue;\n", arch_cell(g, "l", a, 0, "purr_entity", "i", false));
    if (c >= 0 && comp_sparse(g, c)) sb_printf(o, "            if (!%s) continue;\n", presence_cell(g, "l", a, c, "i", false));
    sb_printf(o, "            const purr_entity e = *%s;\n            (void)e;\n", arch_cell(g, "l", a, 0, "purr_entity", "i", false));
    if (c >= 0) {
        sb_printf(o, "#define PURR_INSPECT_ROW purr_row_%s(&l->%s, %s, %d, i)\n", type_cname(g->prog->components.items[c]),
                  arch_name(g, a), arch_columns(g, a), arch_column(g, a, c));
    }
    sb_put(o, body);
    if (c >= 0) sb_put(o, "#undef PURR_INSPECT_ROW\n");
    sb_put(o, "        }\n");
}

// The inspector's table (purr_game_inspect): the packets, and changes sent to the match or written here
static void gen_inspect(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const decl *set = inspect_set_command(prog);
    if (!set) {
        sb_put(o, "const struct purr_inspect_api *purr_game_inspect(void)\n{\n    return NULL;\n}\n\n");
        return;
    }
    const layout_decls types = layout_types(prog);
    sb_put(o, "// A dev build's inspector (purr/inspect.h)\n\n");
    if (!g->opts->embed) gen_embed_packers(g); // What the packets' text and containers are written with
    if (!g->opts->embed) gen_shapes(g, NULL);
    sb_printf(o, "\nextern const purr_shapes purr_game_shapes;\nconst purr_shapes purr_game_shapes = %s;\n\n", g->shape_table);
    gen_packet_view(g, "purr_inspect_match", false);

    // The local world's packet: its entities, their components, and its singletons (the match's singletons' local
    // fields among them)
    // ...read where it has objects of the match's in the match it's beside, `w`
    sb_printf(o, "static void purr_inspect_local(%sconst purr_local *l, purr_packet *out)\n{\n    purr_packet_begin(out);\n",
              prog->local_objects ? "const purr_world *w, " : "");
    if (world_heap(prog, true)) sb_printf(o, "    purr_text_use(%s, (purr_heaps *)(uintptr_t)&l->heap);\n",
                                          prog->local_objects && world_heap(prog, false) ? "w ? (purr_heaps *)(uintptr_t)&w->heap : NULL" : "NULL");
    if (prog->local_objects) sb_printf(o, "    purr_store beside[%d];\n    purr_stores_with(beside, w ? w->purr_stores : NULL, (purr_local *)(uintptr_t)l);\n"
                                          "    purr_stores_between(beside, purr_objects_descs, %du);\n", prog->shared_structs.count, prog->shared_structs.count);
    const bool confirms = prog->local_objects && confirms_objects(g); // It's shown one world, for what a view kept of the confirmed one too
    if (confirms) sb_put(o, "    purr_stores_use_confirmed(w ? w->purr_stores : NULL);\n");
    if (confirms && world_heap(prog, false)) sb_put(o, "    purr_text_use_verified(w ? &w->heap : NULL);\n");
    sb_put(o, "    const uint64_t mark = purr_scratch_mark();\n    uint32_t n = 0;\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (!arch_local(g, a)) continue;
        sb_put(o, "    {\n");
        gen_inspect_local_rows(g, a, -1, "            const uint32_t row[8] = {(uint32_t)e.birth, (uint32_t)(e.birth >> 32), (uint32_t)e.lineage,\n"
                                         "                                     (uint32_t)(e.lineage >> 32), 0u, PURR_PACKET_NONE, PURR_PACKET_NONE, 0u};\n"
                                         "            memcpy(purr_packet_grow(out, PURR_PACKET_ENTITY, false), row, sizeof row);\n"
                                         "            purr_packet_entity_place(out, e, n);\n            n++;\n");
        sb_put(o, "    }\n");
    }
    for (int c = 0; c < prog->components.count; c++) {
        const decl *d = prog->components.items[c];
        bool kept = false;
        for (int a = 0; a < prog->archetypes.count; a++) kept |= arch_local(g, a) && arch_stores(g, a, c);
        if (!d->is_local || !kept || layout_index(&types, d) < 0) continue;
        const char *name = type_cname(d);
        sb_printf(o, "    { // %s\n        uint32_t count = 0;\n", name);
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (arch_local(g, a) && arch_stores(g, a, c)) gen_inspect_local_rows(g, a, c, "            count++;\n");
        }
        sb_printf(o, "        uint32_t *rows;\n"
                     "        uint8_t *values = purr_packet_section(out, PURR_PACKET_COMPONENT, %du, count, (uint32_t)sizeof(%s), &rows);\n"
                     "        uint32_t k = 0;\n", layout_index(&types, d), embed_ctype(d));
        sb body = {0};
        sb_printf(&body, "            %s value = PURR_INSPECT_ROW;\n", name);
        const char *made = gen_embed_made(&body, d, "            ");
        sb_printf(&body, "            rows[k] = purr_packet_find_entity(out, e);\n"
                         "            memcpy(values + (size_t)k * sizeof %s, &%s, sizeof %s);\n            k++;\n", made, made, made);
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (arch_local(g, a) && arch_stores(g, a, c)) gen_inspect_local_rows(g, a, c, body.data);
        }
        sb_put(o, "    }\n");
    }
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (!d->is_local || layout_index(&types, d) < 0) continue;
        const char *name = type_cname(d);
        sb_printf(o, "    { // %s\n        %s value = l->%s;\n", name, name, name);
        const char *made = gen_embed_made(o, d, "        ");
        sb_printf(o, "        memcpy(purr_packet_section(out, PURR_PACKET_SINGLETON, %du, 1, (uint32_t)sizeof %s, NULL), &%s, sizeof %s);\n    }\n",
                  layout_index(&types, d), made, made, made);
    }
    if (prog->local_objects) sb_put(o, "    purr_stores_use(w ? (purr_store *)(uintptr_t)w->purr_stores : NULL);\n");
    sb_printf(o, "    purr_scratch_reset(mark);\n    purr_packet_end(out, 0x%016llXull, false, 0, 0, 1.0f, n);\n}\n\n",
              (unsigned long long)g->game_hash);

    sb_printf(o, "static void purr_inspect_view(const void *world, const void *local_state, purr_packet *match, purr_packet *local)\n{\n"
                 "    purr_inspect_match(world, NULL, 1.0f, local_state, 0u, match);\n"
                 "    purr_inspect_local(%slocal_state, local);\n}\n\n", prog->local_objects ? "world, " : "");

    // A change of the match's, to the server
    const char *name = type_cname(set);
    sb_printf(o, "static void purr_inspect_set(void *local_state, const purr_entity target, const int32_t type, const uint32_t offset,\n"
                 "                             const void *bytes, const uint32_t size)\n{\n"
                 "    if (!bytes || size == 0 || size > PURR_INSPECT_BYTES || offset > INT32_MAX) return;\n"
                 "    int64_t words[4] = {0, 0, 0, 0};\n    memcpy(words, bytes, size);\n"
                 "    %s v;\n    memset(&v, 0, sizeof v);\n"
                 "    v.%s = type;\n    v.%s = (int32_t)offset;\n    v.%s = (int32_t)size;\n"
                 "    v.%s = words[0];\n    v.%s = words[1];\n    v.%s = words[2];\n    v.%s = words[3];\n"
                 "    purr_local_send_%s((purr_local *)local_state, target, v);\n}\n\n",
              name, inspect_field(set, "type"), inspect_field(set, "offset"), inspect_field(set, "size"),
              inspect_field(set, "a"), inspect_field(set, "b"), inspect_field(set, "c"), inspect_field(set, "d"), name);

    // ...and one of the local world's, here
    sb_put(o, "static bool purr_inspect_set_local(void *local_state, const purr_entity target, const int32_t type, const uint32_t offset,\n"
              "                                   const void *bytes, const uint32_t size)\n{\n"
              "    purr_local *l = local_state;\n    (void)l;\n    (void)target;\n"
              "    if (!purr_inspect_writable(&");
    sb_put(o, plain_layout(prog));
    sb_put(o, ", &purr_game_shapes, type, offset, bytes, size)) return false;\n");
    if (prog->local_objects) sb_printf(o, "    purr_store beside[%d];\n    purr_stores_beside(beside, NULL, l->purr_stores, purr_objects_descs, %du);\n    (void)beside;\n",
                                       prog->shared_structs.count, prog->shared_structs.count);
    sb_put(o, "    switch (type) {\n");
    for (int c = 0; c < prog->components.count; c++) {
        const decl *d = prog->components.items[c];
        if (!d->is_local || layout_index(&types, d) < 0) continue;
        const char *cname = type_cname(d);
        if (d->plain) {
            sb_printf(o, "    case %d: { // " STR_FMT "\n        %s v;\n        if (!purr_load_%s(l, target, &v)) return false;\n"
                         "        uint8_t *const at = purr_plain_at_%s(beside, &v, offset);\n        if (!at) return false;\n"
                         "        memcpy(at, bytes, size);\n        return purr_store_%s(l, target, &v);\n    }\n",
                      layout_index(&types, d), STR_ARG(d->qualified), cname, cname, type_cname(plain_owner(d)), cname);
            continue;
        }
        sb_printf(o, "    case %d: { // " STR_FMT "\n        %s v;\n        if (!purr_load_%s(l, target, &v)) return false;\n"
                     "        memcpy((uint8_t *)&v + offset, bytes, size);\n        return purr_store_%s(l, target, &v);\n    }\n",
                  layout_index(&types, d), STR_ARG(d->qualified), cname, cname, cname);
    }
    for (int i = 0; i < prog->local_parts.count; i++) { // The local fields of the match's entities
        const decl *part = prog->local_parts.items[i];
        if (part->kind != DECL_COMPONENT || !part->part_of || layout_index(&types, part) < 0) continue;
        const char *owner = type_cname(part->part_of), *pname = type_cname(part);
        if (part->plain) {
            sb_printf(o, "    case %d: { // " STR_FMT "'s local fields\n        if (purr_entity_is_null(target)) return false;\n"
                         "        %s v = purr_get_%s_local(l, target);\n        uint8_t *const at = purr_plain_at_%s(beside, &v, offset);\n"
                         "        if (!at) return false;\n        memcpy(at, bytes, size);\n        purr_set_%s_local(l, target, v);\n        return true;\n    }\n",
                      layout_index(&types, part), STR_ARG(part->part_of->qualified), pname, owner, pname, owner);
            continue;
        }
        sb_printf(o, "    case %d: { // " STR_FMT "'s local fields\n        if (purr_entity_is_null(target)) return false;\n"
                     "        %s v = purr_get_%s_local(l, target);\n        memcpy((uint8_t *)&v + offset, bytes, size);\n"
                     "        purr_set_%s_local(l, target, v);\n        return true;\n    }\n",
                  layout_index(&types, part), STR_ARG(part->part_of->qualified), pname, owner, owner);
    }
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (!d->is_local || layout_index(&types, d) < 0) continue;
        if (d->plain) {
            sb_printf(o, "    case %d: { // " STR_FMT "\n        uint8_t *const at = purr_entity_is_null(target) ? purr_plain_at_%s(beside, &l->%s, offset) : NULL;\n"
                         "        if (at) memcpy(at, bytes, size);\n        return at != NULL;\n    }\n",
                      layout_index(&types, d), STR_ARG(d->qualified), type_cname(d), type_cname(d));
            continue;
        }
        sb_printf(o, "    case %d: // " STR_FMT "\n        if (!purr_entity_is_null(target)) return false;\n"
                     "        memcpy((uint8_t *)&l->%s + offset, bytes, size);\n        return true;\n",
                  layout_index(&types, d), STR_ARG(d->qualified), type_cname(d));
    }
    sb_printf(o, "    default:\n        return false;\n    }\n}\n\n"
                 "static const purr_inspect_api purr_inspect = {&%s, &purr_game_shapes, purr_inspect_view, purr_inspect_set, purr_inspect_set_local};\n",
              plain_layout(prog));
    sb_put(o, "const struct purr_inspect_api *purr_game_inspect(void)\n{\n    return &purr_inspect;\n}\n\n");
}
