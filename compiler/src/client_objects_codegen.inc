// The match's objects as a player may have them, in a match that hides things (included by codegen.c before
// client_state_codegen.inc). An object has no visibility of its own: a player may have the ones that a place they may
// have refers to, a singleton's or an entity's, or another object they may have, and so no more and no less than where
// each place has a value of its own. What refers to one says which by its key (decl.key_field), which is of what made
// it, as an entity's identity is: the numbers of the store would say how many a player isn't told of.
//
// The rest goes as entities do. Each check adds what a player's objects come to, and which each place refers to, to the
// hash of what they may have (purr_client_hashes_work); a repair has a record for each object that differs, as if it
// were a row of an archetype after the last, one for each type (purr_client_compare); and a whole projection has them
// first, so whatever refers to one after finds it. A wait that keeps one is told to who has it by such a place as well
// (purr_client_had_of): every place a player may see can have let go of it.

static bool client_singleton(const program *prog, const decl *d); // client_state_codegen.inc
static int client_deniable(const gen *g, int a, int *out);
static int client_deniable_at(const int *deniable, int n, int c); // client_spans_codegen.inc
typedef VEC(type) type_list;
static bool waits_ask_objects(gen *g, type_list *kinds); // client_waits_codegen.inc

static VEC(type) refs_types; // Those with a purr_client_refs_ function, by its number

static int refs_type(const type t)
{
    for (int i = 0; i < refs_types.count; i++) if (refs_types.items[i].kind == t.kind && refs_types.items[i].decl == t.decl) return i;
    const int id = refs_types.count;
    vec_push(refs_types, t);
    if (t.kind == TY_STRUCT && t.decl->is_shared) return id;
    for (int i = 0; i < t.decl->fields.count; i++) if (type_has_shared(t.decl->fields.items[i].type)) refs_type(t.decl->fields.items[i].type);
    return id;
}

static void gen_refs_call(sb *o, const type t, const char *place, const char *pad)
{
    if (type_has_shared(t)) sb_printf(o, "%spurr_client_refs%d(%s, objects);\n", pad, refs_type(t), place);
}

// The objects a value refers to, each place's in the order the codecs have them
static void gen_refs(gen *g, const int id)
{
    const type t = refs_types.items[id];
    const char *ct = elem_ctype(t);
    sb *o = &g->c;
    sb_printf(o, "PURR_HELPER void purr_client_refs%d(const %s *v, purr_client_objects *objects)\n{\n", id, ct);
    if (t.kind == TY_STRUCT && t.decl->is_shared) {
        const int s = t.decl->shared_index;
        sb_printf(o, "    purr_client_object_met(objects, %du, v->id, v->id ? (uint64_t)purr_sget_%s_%s(&objects->w->purr_stores[%d], *v) : 0u);\n", s,
                  type_cname(t.decl), field_cname(&t.decl->fields.items[t.decl->key_field - 1]), s);
    } else if (t.kind == TY_LIST) {
        const type et = t.decl->fields.items[0].type;
        sb_printf(o, "    purr_list_cache cache = {0};\n    const int32_t count = purr_list_count(*v);\n"
                     "    for (int32_t i = 0; i < count; i++)\n");
        sb place = {0};
        sb_printf(&place, "purr_list_cached_at(&cache, *v, i, sizeof(%s))", elem_ctype(et));
        gen_refs_call(o, et, place.data, "        ");
    } else if (t.kind == TY_GRID) { // A chunk at a time, in the order of where they are
        const type cell = t.decl->fields.items[0].type;
        sb_put(o, "    const purr_grid_dir *const dir = purr_grid_dir_of(*v);\n    if (!dir || !dir->records) return;\n"
                  "    const uint32_t count = dir->records;\n"
                  "    purr_grid_record *const records = malloc((size_t)count * sizeof *records);\n    if (!records) purr_out_of_memory();\n"
                  "    memcpy(records, purr_grid_records(dir), (size_t)count * sizeof *records);\n"
                  "    if (count > 1u) qsort(records, count, sizeof *records, purr_client_grid_compare);\n"
                  "    for (uint32_t i = 0; i < count; i++) {\n");
        sb_printf(o, "        const %s *const cells = (const %s *)(const void *)purr_grid_chunk_at(purr_heap_read(purr_handle_where(v->at)), records[i].block);\n"
                     "        for (uint32_t k = 0; k < %uu; k++)\n", elem_ctype(cell), elem_ctype(cell), grid_chunk_cells(t.decl));
        gen_refs_call(o, cell, "&cells[k]", "            ");
        sb_put(o, "    }\n    free(records);\n");
    } else if (t.kind == TY_ARRAY) {
        sb_printf(o, "    for (uint32_t i = 0; i < %du; i++)\n", t.decl->array_length);
        gen_refs_call(o, t.decl->fields.items[0].type, "&v->at[i]", "        ");
    } else if (t.kind == TY_MAP || t.kind == TY_SET) {
        const int map = t.decl->index;
        sb_printf(o, "    int64_t order = 0;\n    int32_t next = 0, i;\n"
                     "    while ((i = purr_map_next(*v, &purr_map%d_kind, &order, &next)) >= 0) {\n"
                     "        const purr_map%d_entry *entry = purr_map_entry(*v, i, &purr_map%d_kind);\n", map, map, map);
        gen_refs_call(o, t.decl->fields.items[0].type, "&entry->key", "        ");
        if (t.kind == TY_MAP) gen_refs_call(o, t.decl->fields.items[1].type, "&entry->value", "        ");
        sb_put(o, "    }\n");
    } else if (t.kind == TY_OPTIONAL || t.kind == TY_FAILABLE) {
        sb_put(o, "    if (!v->ok) return;\n");
        gen_refs_call(o, t.decl->fields.items[0].type, "&v->value", "    ");
    } else {
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            if (f->typed || recipient_private_field(g->prog, t.decl, f)) continue;
            char place[256];
            snprintf(place, sizeof place, "&v->%s", field_cname(f));
            gen_refs_call(o, f->type, place, "    ");
        }
    }
    sb_put(o, "}\n\n");
}

// The components of archetype `a` that refer to objects
static bool arch_refers(const gen *g, const int a)
{
    for (int c = 0; c < g->prog->components.count; c++) if (arch_stores(g, a, c) && decl_has_shared(g->prog->components.items[c])) return true;
    return false;
}

// `purr_stores_use` beside the heap in use, for what reads or makes objects of world `w` (a pointer's name)
static void gen_client_stores(const gen *g, sb *o, const char *w, const char *pad)
{
    if (objects_keyed(g->prog)) sb_printf(o, "%spurr_stores_use((purr_store *)(uintptr_t)%s->purr_stores);\n", pad, w);
}

// ...and what the codecs write for an object from here on (`by`), until `purr_value_by` has `values_by` again
static void gen_client_values_by(const gen *g, sb *o, const char *w, const char *by, const char *pad)
{
    if (!objects_keyed(g->prog)) return;
    gen_client_stores(g, o, w, pad);
    sb_printf(o, "%sconst uint8_t values_by = purr_value_by;\n%spurr_value_by = %s;\n", pad, pad, by);
}

// Whether a player's world takes a projection over the one it has, table by table (gen_client_reload): not where some of it
// says what another part has by where it is
static bool client_reloads(const program *prog) { return !prog->hierarchy[0] && !objects_keyed(prog); }

// The fields of an object a player is told: all but what the store keeps for itself
static bool told_field(const program *prog, const decl *d, const int i)
{
    const field *f = &d->fields.items[i];
    return !store_field(d, i) && !f->typed && !recipient_private_field(prog, d, f);
}

static void gen_client_objects(gen *g)
{
    const program *prog = g->prog;
    if (!objects_keyed(prog)) return;
    sb *o = &g->c;
    const client_codec *codec = &g->value_codec;
    const int stores = prog->shared_structs.count, archetypes = prog->archetypes.count;
    refs_types.count = 0;
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (client_singleton(prog, d) && decl_has_shared(d)) refs_type((type){TY_SINGLETON, (decl *)d});
    }
    for (int i = 0; i < prog->components.count; i++) {
        const decl *d = prog->components.items[i];
        if (!d->is_local && decl_has_shared(d)) refs_type((type){TY_COMPONENT, (decl *)d});
    }
    for (int s = 0; s < stores; s++) {
        const decl *d = prog->shared_structs.items[s];
        refs_type((type){TY_STRUCT, (decl *)d});
        for (int i = 0; i < d->fields.count; i++) if (told_field(prog, d, i) && type_has_shared(d->fields.items[i].type)) refs_type(d->fields.items[i].type);
    }
    type_list asked = {0};
    const bool asks = waits_ask_objects(g, &asked);
    for (int i = 0; i < asked.count; i++) refs_type(asked.items[i]);
    sb_printf(o, "// ---------------------------------------------------------------------------\n"
                 "// The match's objects a player may have\n\n"
                 "#define PURR_CLIENT_OBJECT_TYPES %du\n#define PURR_CLIENT_ARCHETYPES %du // (An object's record says the one after these its type is)\n\n",
              stores, archetypes);
    // One walk, for a player (`who` NULL) or for them all: from places the caller goes through, each with who may have it in
    // `now`, and on through the objects themselves
    sb_put(o, "typedef struct purr_client_objects {\n"
              "    const purr_world *w;\n"
              "    uint32_t first[PURR_CLIENT_OBJECT_TYPES + 1u]; // Where each store's are in these\n"
              "    uint8_t *met;           // 1: a place that may be told of refers to it, 2: it's to be gone through\n"
              "    uint32_t *who;          // The players who may have each, a word at a time\n"
              "    purr_object_ref *queue;\n    uint32_t queued, room;\n"
              "    uint32_t now[sizeof(Audience) / sizeof(uint32_t)];\n"
              "    uint64_t said;          // What the place being gone through refers to, so far\n"
              "} purr_client_objects;\n\n"
              "PURR_HELPER void purr_client_objects_begin(purr_client_objects *objects, const purr_world *w, const bool everyone)\n{\n"
              "    memset(objects, 0, sizeof *objects);\n    objects->w = w;\n    uint32_t count = 0;\n"
              "    for (uint32_t s = 0; s < PURR_CLIENT_OBJECT_TYPES; s++) {\n        objects->first[s] = count;\n        count += w->purr_stores[s].count;\n    }\n"
              "    objects->first[PURR_CLIENT_OBJECT_TYPES] = count;\n"
              "    objects->met = calloc(count ? count : 1u, 1u);\n"
              "    if (everyone) objects->who = calloc(count ? count : 1u, sizeof(Audience));\n"
              "    if (!objects->met || (everyone && !objects->who)) purr_out_of_memory();\n}\n\n"
              "PURR_HELPER void purr_client_objects_end(purr_client_objects *objects)\n{\n"
              "    free(objects->met);\n    free(objects->who);\n    free(objects->queue);\n}\n\n"
              "static void purr_client_object_met(purr_client_objects *objects, const uint32_t store, const uint32_t id, const uint64_t key)\n{\n"
              "    objects->said = purr_causal_mix(objects->said, key);\n"
              "    if (!id || id > objects->w->purr_stores[store].count) return;\n"
              "    const uint32_t at = objects->first[store] + id - 1u;\n"
              "    bool more = !objects->met[at];\n"
              "    if (objects->who) {\n"
              "        more = false;\n        uint32_t *const who = objects->who + (size_t)at * (sizeof(Audience) / sizeof(uint32_t));\n"
              "        for (uint32_t i = 0; i < sizeof(Audience) / sizeof(uint32_t); i++) {\n"
              "            more |= (objects->now[i] & ~who[i]) != 0u;\n            who[i] |= objects->now[i];\n        }\n    }\n"
              "    if (!more || objects->met[at] & 2u) return;\n"
              "    objects->met[at] = 3u;\n"
              "    if (objects->queued == objects->room) {\n"
              "        objects->room = objects->room ? objects->room * 2u : 64u;\n"
              "        objects->queue = realloc(objects->queue, (size_t)objects->room * sizeof *objects->queue);\n"
              "        if (!objects->queue) purr_out_of_memory();\n    }\n"
              "    objects->queue[objects->queued++] = (purr_object_ref){store, id};\n}\n\n");
    for (int i = 0; i < refs_types.count; i++) {
        sb_printf(o, "PURR_HELPER void purr_client_refs%d(const %s *v, purr_client_objects *objects);\n", i, elem_ctype(refs_types.items[i]));
    }
    sb_put(o, "\n");
    for (int i = 0; i < refs_types.count; i++) gen_refs(g, i);

    sb_put(o, "// ...and on through the objects, whatever they lead to\n"
              "PURR_HELPER void purr_client_objects_through(purr_client_objects *objects)\n{\n"
              "    const purr_world *const w = objects->w;\n    (void)w;\n"
              "    while (objects->queued) {\n"
              "        const purr_object_ref one = objects->queue[--objects->queued];\n"
              "        const uint32_t at = objects->first[one.store] + one.id - 1u;\n"
              "        objects->met[at] = 1u;\n"
              "        if (objects->who) memcpy(objects->now, objects->who + (size_t)at * (sizeof(Audience) / sizeof(uint32_t)), sizeof(Audience));\n"
              "        switch (one.store) {\n");
    for (int s = 0; s < stores; s++) {
        const decl *d = prog->shared_structs.items[s];
        if (!decl_has_shared(d)) continue;
        sb_printf(o, "        case %du:\n", s);
        for (int i = 0; i < d->fields.count; i++) {
            const type ft = d->fields.items[i].type;
            if (!told_field(prog, d, i) || !type_has_shared(ft)) continue;
            sb_printf(o, "            purr_client_refs%d(purr_sref_%s_%s(&w->purr_stores[%d], (%s){one.id}), objects);\n", refs_type(ft), type_cname(d),
                      field_cname(&d->fields.items[i]), s, type_cname(d));
        }
        sb_put(o, "            break;\n");
    }
    sb_put(o, "        default: break;\n        }\n    }\n}\n\n");

    // The places everyone may have: the singletons', and what the game's code has by name
    sb_put(o, "// What everyone may have refers to: `now` says who that is\n"
              "PURR_HELPER uint64_t purr_client_objects_shared(purr_client_objects *objects)\n{\n"
              "    const purr_world *const w = objects->w;\n    (void)w;\n    objects->said = UINT64_C(0x6f626a65637473);\n");
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (client_singleton(prog, d) && decl_has_shared(d)) sb_printf(o, "    purr_client_refs%d(&w->%s, objects);\n", refs_type((type){TY_SINGLETON, (decl *)d}), type_cname(d));
    }
    const decl *const fixed = prog->object_constants;
    if (fixed) sb_printf(o, "    purr_client_refs%d(&(const %s){1u}, objects);\n", refs_type((type){TY_STRUCT, (decl *)fixed}), type_cname(fixed));
    sb_put(o, "    return objects->said;\n}\n\n");
    // ...and one component of an entity's
    for (int c = 0; c < prog->components.count; c++) {
        const decl *d = prog->components.items[c];
        if (d->is_local || !decl_has_shared(d)) continue;
        const char *name = type_cname(d);
        sb_printf(o, "PURR_HELPER uint64_t purr_client_objects_of_%s(purr_client_objects *objects, const purr_entity e, const purr_location loc)\n{\n"
                     "    %s value;\n    memset(&value, 0, sizeof value);\n    (void)purr_load_%s_at(objects->w, loc, &value);\n"
                     "    objects->said = purr_causal_mix(purr_causal_mix(e.birth, e.lineage), %du);\n"
                     "    purr_client_refs%d(&value, objects);\n    return objects->said;\n}\n\n",
                  name, name, name, c + 1, refs_type((type){TY_COMPONENT, (decl *)d}));
    }

    // An object's record: its fields, those it refers to by their keys
    sb_put(o, "PURR_HELPER void purr_client_put_object(purr_writer *out, const purr_world *w, const uint32_t store, const uint32_t id)\n{\n"
              "    (void)out;\n    (void)id;\n");
    gen_client_values_by(g, o, "w", "PURR_VALUE_KEYS", "    ");
    sb_put(o, "    switch (store) {\n");
    for (int s = 0; s < stores; s++) {
        const decl *d = prog->shared_structs.items[s];
        sb_printf(o, "    case %du: // " STR_FMT "\n", s, STR_ARG((d->value_of ? d->value_of : d)->qualified));
        for (int i = 0; i < d->fields.count; i++) {
            if (!told_field(prog, d, i)) continue;
            sb_printf(o, "        purr_client_put%d(out, purr_sref_%s_%s(&w->purr_stores[%d], (%s){id}), 0u);\n",
                      client_codec_id(codec, d->fields.items[i].type), type_cname(d), field_cname(&d->fields.items[i]), s, type_cname(d));
        }
        sb_put(o, "        break;\n");
    }
    sb_put(o, "    default: break;\n    }\n    purr_value_by = values_by;\n}\n\n");
    // ...taken: what the object had goes
    sb_put(o, "PURR_HELPER bool purr_client_take_object(purr_world *w, const uint32_t store, const uint32_t id, purr_reader *in, uint64_t *budget)\n{\n"
              "    (void)w;\n    (void)id;\n    (void)budget;\n    switch (store) {\n");
    for (int s = 0; s < stores; s++) {
        const decl *d = prog->shared_structs.items[s];
        const char *name = type_cname(d);
        sb_printf(o, "    case %du: {\n        purr_store *const st = &w->purr_stores[%d];\n        (void)st;\n", s, s);
        if (shared_drops(g, d)) sb_printf(o, "        purr_sdrop_%s(w->purr_stores, id);\n", name);
        for (int i = 0; i < d->fields.count; i++) {
            const field *f = &d->fields.items[i];
            if (store_field(d, i)) continue;
            const char *ct = shared_column_type(f->type);
            sb_printf(o, "        {\n            %s v = {0};\n", ct);
            if (told_field(prog, d, i)) sb_printf(o, "            if (!purr_client_get%d(in, &v, %s, 0u, budget)) return false;\n", client_codec_id(codec, f->type), decl_where(d));
            sb_printf(o, "            *purr_smut_%s_%s(st, (%s){id}) = v;\n        }\n", name, field_cname(f), name);
        }
        sb_put(o, "        break;\n    }\n");
    }
    sb_put(o, "    default: return false;\n    }\n    return !in->failed;\n}\n\n");
    // ...and an empty one with its key, for what refers to it before its record is read: held by nothing yet
    sb_put(o, "PURR_HELPER uint32_t purr_client_new_object(purr_world *w, const uint32_t store, const uint64_t key)\n{\n    uint32_t id = 0;\n    switch (store) {\n");
    for (int s = 0; s < stores; s++) {
        const decl *d = prog->shared_structs.items[s];
        sb_printf(o, "    case %du:\n        id = purr_objects_alloc(&w->purr_stores[%d], &purr_objects_desc_%s);\n"
                     "        *purr_smut_%s_%s(&w->purr_stores[%d], (%s){id}) = (int64_t)key;\n        break;\n",
                  s, s, type_cname(d), type_cname(d), field_cname(&d->fields.items[d->key_field - 1]), s, type_cname(d));
    }
    sb_put(o, "    default: break;\n    }\n    return id;\n}\n\n");
    // What an object comes to in a player's hash
    sb_put(o, "PURR_HELPER uint64_t purr_client_object_hash(const purr_world *w, const uint32_t store, const uint32_t id, const uint64_t key, purr_writer *scratch)\n{\n"
              "    scratch->size = 0;\n    purr_client_put_object(scratch, w, store, id);\n    if (scratch->overflow) purr_out_of_memory();\n"
              "    return purr_causal_mix(purr_causal_mix(purr_hash(scratch->data, scratch->size), key), store);\n}\n\n"
              "PURR_HELPER uint64_t purr_client_object_key(const purr_world *w, const uint32_t store, const uint32_t id)\n{\n    uint64_t key;\n"
              "    memcpy(&key, purr_objects_read_at(&w->purr_stores[store], purr_objects_descs[store]->key - 1u, 8u, id), sizeof key);\n    return key;\n}\n\n");

    // For one player: the places of the entities they may have, for a whole projection
    sb_put(o, "PURR_HELPER void purr_client_objects_rows(purr_client_objects *objects, const purr_player_id recipient)\n{\n"
              "    const purr_world *const w = objects->w;\n    (void)w;\n    (void)recipient;\n");
    for (int a = 0; a < archetypes; a++) {
        if (arch_local(g, a) || !arch_refers(g, a)) continue;
        sb_printf(o, "    for (uint32_t row = 0; row < w->%s.count; row++) {\n        const purr_entity e = *%s;\n"
                     "        if (purr_row_gone(&e) || !purr_visibility_entity(w, e, recipient)) continue;\n", arch_name(g, a),
                  arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        for (int c = 0; c < prog->components.count; c++) {
            const decl *d = prog->components.items[c];
            if (!arch_stores(g, a, c) || !decl_has_shared(d)) continue;
            sb_put(o, "        ");
            if (comp_sparse(g, c)) sb_printf(o, "if (purr_visibility_component(w, e, %du, recipient)) ", c);
            sb_printf(o, "(void)purr_client_objects_of_%s(objects, e, (purr_location){%du, row});\n", type_cname(d), a);
        }
        sb_put(o, "    }\n");
    }
    sb_put(o, "}\n\n");

    if (asks) sb_put(o, "// Those of a world a recipient may have, for the waits that keep some: until purr_client_had_end, so what's worked out of\n"
                        "// two worlds at once asks the places of each once\n"
                        "typedef struct purr_client_had { purr_client_objects objects; purr_player_id recipient; } purr_client_had;\n"
                        "static _Thread_local purr_client_had purr_client_hads[2];\n\n"
                        "PURR_HELPER void purr_client_had_end(void)\n{\n"
                        "    for (uint32_t i = 0; i < 2u; i++) if (purr_client_hads[i].objects.w) purr_client_objects_end(&purr_client_hads[i].objects);\n"
                        "    memset(purr_client_hads, 0, sizeof purr_client_hads);\n}\n\n"
                        "// Every place was gone through\n"
                        "PURR_HELPER purr_client_objects *purr_client_had_keep(const purr_client_objects *objects, const purr_player_id recipient)\n{\n"
                        "    if (purr_client_hads[1].objects.w) purr_client_objects_end(&purr_client_hads[1].objects);\n"
                        "    purr_client_hads[1] = purr_client_hads[0];\n"
                        "    purr_client_hads[0] = (purr_client_had){*objects, recipient};\n    return &purr_client_hads[0].objects;\n}\n\n"
                        "PURR_HELPER purr_client_objects *purr_client_had_of(const purr_world *w, const purr_player_id recipient)\n{\n"
                        "    for (uint32_t i = 0; i < 2u; i++) {\n"
                        "        if (purr_client_hads[i].objects.w == w && purr_client_hads[i].recipient.id == recipient.id) return &purr_client_hads[i].objects;\n    }\n"
                        "    purr_client_objects objects;\n    purr_client_objects_begin(&objects, w, false);\n"
                        "    (void)purr_client_objects_shared(&objects);\n    purr_client_objects_rows(&objects, recipient);\n"
                        "    purr_client_objects_through(&objects);\n    return purr_client_had_keep(&objects, recipient);\n}\n\n"
                        "// Whether what was gone through since has only those\n"
                        "PURR_HELPER bool purr_client_had_all(purr_client_objects *objects)\n{\n"
                        "    const bool all = !objects->queued;\n"
                        "    while (objects->queued) {\n"
                        "        const purr_object_ref one = objects->queue[--objects->queued];\n"
                        "        objects->met[objects->first[one.store] + one.id - 1u] = 0u;\n    }\n"
                        "    return all;\n}\n\n");
    // A whole projection's: which there are, in the order of their keys, and then each one's record
    sb_put(o, "typedef struct purr_client_object { uint64_t key; uint32_t id; } purr_client_object;\n\n"
              "static int purr_client_object_order(const void *a, const void *b)\n{\n"
              "    const uint64_t x = ((const purr_client_object *)a)->key, y = ((const purr_client_object *)b)->key;\n    return x < y ? -1 : x > y;\n}\n\n"
              "PURR_HELPER void purr_client_put_objects_of(purr_writer *out, const purr_world *w, const purr_player_id recipient)\n{\n"
              "    purr_client_objects objects;\n    purr_client_objects_begin(&objects, w, false);\n"
              "    (void)purr_client_objects_shared(&objects);\n    purr_client_objects_rows(&objects, recipient);\n");
    sb_put(o, "    purr_client_objects_through(&objects);\n"
              "    const uint32_t most = objects.first[PURR_CLIENT_OBJECT_TYPES];\n"
              "    purr_client_object *const items = malloc((size_t)(most ? most : 1u) * sizeof *items);\n    if (!items) purr_out_of_memory();\n"
              "    uint32_t from[PURR_CLIENT_OBJECT_TYPES + 1u] = {0}, n = 0;\n"
              "    for (uint32_t s = 0; s < PURR_CLIENT_OBJECT_TYPES; s++) {\n        from[s] = n;\n"
              "        for (uint32_t i = objects.first[s]; i < objects.first[s + 1u]; i++) {\n"
              "            const uint32_t id = i - objects.first[s] + 1u;\n"
              "            if (objects.met[i]) items[n++] = (purr_client_object){purr_client_object_key(w, s, id), id};\n        }\n"
              "        qsort(items + from[s], n - from[s], sizeof *items, purr_client_object_order);\n"
              "        purr_write_varint(out, n - from[s]);\n"
              "        for (uint32_t i = from[s]; i < n; i++) purr_write_u64(out, items[i].key);\n    }\n"
              "    from[PURR_CLIENT_OBJECT_TYPES] = n;\n"
              "    for (uint32_t s = 0; s < PURR_CLIENT_OBJECT_TYPES; s++) {\n"
              "        for (uint32_t i = from[s]; i < from[s + 1u]; i++) purr_client_put_object(out, w, s, items[i].id);\n    }\n"
              "    free(items);\n");
    sb_put(o, asks ? "    (void)purr_client_had_keep(&objects, recipient);\n}\n\n" : "    purr_client_objects_end(&objects);\n}\n\n");
    sb_put(o, ""
              // ...read into a world with none, in the stores in use, whose `keys` those after go by
              "PURR_HELPER bool purr_client_take_objects(purr_world *next, purr_reader *in, purr_object_keys *keys, uint64_t *budget)\n{\n"
              "    for (uint32_t s = 0; s < PURR_CLIENT_OBJECT_TYPES; s++) {\n"
              "        const uint32_t count = purr_read_varint(in);\n"
              "        if (in->failed || count > (in->size - in->at) / 8u || !purr_client_budget(budget, (uint64_t)count * 64u)) return false;\n"
              "        uint64_t before = 0;\n"
              "        for (uint32_t i = 0; i < count; i++) {\n            const uint64_t key = purr_read_u64(in);\n"
              "            if (key <= before) return false;\n            before = key;\n"
              "            purr_object_keys_add(keys, key, s, purr_client_new_object(next, s, key));\n        }\n    }\n"
              "    for (uint32_t s = 0; s < PURR_CLIENT_OBJECT_TYPES; s++) {\n"
              "        for (uint32_t id = 1; id <= next->purr_stores[s].count; id++) if (!purr_client_take_object(next, s, id, in, budget)) return false;\n    }\n");
    if (fixed) sb_printf(o, "    if (next->purr_stores[%d].count != 1u) return false;\n    purr_objects_retain(&next->purr_stores[%d], &purr_objects_desc_%s, 1u);\n",
                         fixed->shared_index, fixed->shared_index, type_cname(fixed));
    sb_put(o, "    return !in->failed;\n}\n\n");
}

// In every player's hash at once (purr_client_hashes_work): which objects each place refers to, for who may have the place,
// and what each object is, for who may have it. What each row has and who may have it is worked out already (`kept`)
static void gen_client_objects_hashes(gen *g, int *deniable)
{
    const program *prog = g->prog;
    if (!objects_keyed(prog)) return;
    sb *o = &g->c;
    sb_put(o, "    // The match's objects: which each place refers to, and what each of them is\n"
              "    purr_client_objects objects;\n    purr_client_objects_begin(&objects, w, true);\n"
              "    memcpy(objects.now, &PURR_AUDIENCE_ALL, sizeof objects.now);\n"
              "    all_sum += purr_client_objects_shared(&objects);\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a) || !arch_refers(g, a)) continue;
        const int n = client_deniable(g, a, deniable);
        sb_printf(o, "    for (uint32_t row = 0; row < w->%s.count; row++) {\n        const purr_entity e = *%s;\n        if (purr_row_gone(&e)) continue;\n",
                  arch_name(g, a), arch_cell(g, "w", a, 0, "purr_entity", "row", false));
        for (int c = 0; c < prog->components.count; c++) {
            const decl *d = prog->components.items[c];
            if (!arch_stores(g, a, c) || !decl_has_shared(d)) continue;
            const int k = client_deniable_at(deniable, n, c);
            sb_put(o, "        ");
            if (comp_sparse(g, c)) sb_printf(o, "if (%s) ", presence_cell(g, "w", a, c, "row", false));
            sb_put(o, "{\n");
            if (k >= 0) sb_printf(o, "            const Audience who = client ? audience%d[row] : purr_audience_intersect(audience%d[row], denied%d[row * %du + %du]);\n",
                                  a, a, a, (unsigned)n, (unsigned)k);
            else sb_printf(o, "            const Audience who = audience%d[row];\n", a);
            sb_printf(o, "            memcpy(objects.now, &who, sizeof objects.now);\n"
                         "            if (purr_audience_any(who)) purr_client_give(sums, &all_sum, asked, &asked_mask, &who, purr_client_objects_of_%s(&objects, e, (purr_location){%du, row}));\n"
                         "        }\n", type_cname(d), a);
        }
        sb_put(o, "    }\n");
    }
    sb_put(o, "    purr_client_objects_through(&objects);\n"
              "    for (uint32_t s = 0; s < PURR_CLIENT_OBJECT_TYPES; s++) {\n"
              "        for (uint32_t i = objects.first[s]; i < objects.first[s + 1u]; i++) {\n"
              "            if (!objects.met[i]) continue;\n            const uint32_t id = i - objects.first[s] + 1u;\n            Audience who;\n"
              "            memcpy(&who, objects.who + (size_t)i * (sizeof(Audience) / sizeof(uint32_t)), sizeof who);\n"
              "            if (purr_audience_any(purr_audience_intersect(who, asked_mask)))\n"
              "                purr_client_give(sums, &all_sum, asked, &asked_mask, &who, purr_client_object_hash(w, s, id, purr_client_object_key(w, s, id), &scratch));\n"
              "        }\n    }\n"
              "    purr_client_objects_end(&objects);\n");
}

// ...what's for some players added to each one's sum. Before purr_client_hashes_work
static void gen_client_give(gen *g)
{
    if (!objects_keyed(g->prog)) return;
    sb_put(&g->c, "PURR_HELPER void purr_client_give(uint64_t *sums, uint64_t *all, const int32_t *asked, const Audience *asked_mask, const Audience *who,\n"
                  "                                  const uint64_t term)\n{\n"
                  "    const Audience reach = purr_audience_intersect(*who, *asked_mask);\n"
                  "    if (purr_audience_equal(reach, *asked_mask)) { *all += term; return; }\n"
                  "    uint32_t words[sizeof(Audience) / sizeof(uint32_t)];\n    memcpy(words, &reach, sizeof words);\n"
                  "    for (uint32_t word = 0; word < sizeof words / sizeof words[0]; word++) {\n"
                  "        for (uint32_t bits = words[word]; bits; bits &= bits - 1u) {\n"
                  "            const uint32_t p = word * 32u + (uint32_t)__builtin_ctz(bits);\n"
                  "            if (p < PURR_GAME_PLAYERS && asked[p] >= 0) sums[(uint32_t)asked[p] * 2u] += term;\n"
                  "        }\n    }\n}\n\n");
}

// The objects a player has of a world, each as an entity of its own: at the end of purr_client_see, once every row's places
// were gone through
static void gen_client_objects_seen(gen *g)
{
    if (!objects_keyed(g->prog)) return;
    sb *o = &g->c;
    sb_put(o, "// The objects that places the player may have lead to, after the entities\n"
              "PURR_HELPER void purr_client_see_objects(purr_client_objects *objects, const purr_player_id recipient, purr_client_seen_list *seen)\n{\n"
              "    (void)purr_client_objects_shared(objects);\n");
    sb_put(o, "    purr_client_objects_through(objects);\n    purr_writer scratch = {.grows = true};\n"
              "    for (uint32_t s = 0; s < PURR_CLIENT_OBJECT_TYPES; s++) {\n"
              "        for (uint32_t i = objects->first[s]; i < objects->first[s + 1u]; i++) {\n"
              "            if (!objects->met[i]) continue;\n            const uint32_t id = i - objects->first[s] + 1u;\n"
              "            const uint64_t key = purr_client_object_key(objects->w, s, id);\n"
              "            purr_client_seen_push(seen, (purr_entity){.birth = 0, .lineage = key}, PURR_CLIENT_ARCHETYPES + s, id - 1u,\n"
              "                                  purr_client_object_hash(objects->w, s, id, key, &scratch));\n        }\n    }\n"
              "    free(scratch.data);\n");
    sb_put(o, waits_ask_objects(g, NULL) ? "    (void)purr_client_had_keep(objects, recipient);\n}\n\n" : "    (void)recipient;\n    purr_client_objects_end(objects);\n}\n\n");
}

// In a row's hash as one player has it: which objects its components refer to, of those the player may have. `kept`: by what
// the world's last check worked out (`r`), else by `policy` and `base`. In scope: w, e, row, recipient, objects, sum
static void gen_client_row_objects(gen *g, const int a, const int *deniable, const int n, const bool kept, const char *pad)
{
    const program *prog = g->prog;
    if (!objects_keyed(prog)) return;
    sb *o = &g->c;
    for (int c = 0; c < prog->components.count; c++) {
        const decl *d = prog->components.items[c];
        if (!arch_stores(g, a, c) || !decl_has_shared(d)) continue;
        const int k = client_deniable_at(deniable, n, c);
        sb when = {0};
        if (comp_sparse(g, c)) sb_printf(&when, "%s", presence_cell(g, "w", a, c, "row", false));
        if (k >= 0 && kept) sb_printf(&when, "%spurr_audience_contains(r->denied[(size_t)row * %du + %du], recipient)", when.len ? " && " : "", (unsigned)n, (unsigned)k);
        else if (k >= 0) sb_printf(&when, "%s(client || purr_audience_contains(purr_visibility_denied_at(w, &policy, has_policy, base, %du), recipient))",
                                   when.len ? " && " : "", (unsigned)c);
        sb_printf(o, "%s%s%s%srefs += purr_client_objects_of_%s(objects, e, (purr_location){%du, row});\n", pad, when.len ? "if (" : "", when.len ? when.data : "",
                  when.len ? ") " : "", type_cname(d), a);
    }
}
