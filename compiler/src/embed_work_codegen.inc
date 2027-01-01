// The local workers another program starts (purr_embed_game.work, purr/embed_game.h): `[Embed] local worker`.
// Its inputs come as a write of local state does (a value of its parameters side by side, then what its text and
// containers hold), are made the scratch area's values and handed to the worker as local code's call hands them; its
// result goes back as a view packet of one SINGLETON section. Neither type is in the layout: the schema numbers them
// after the commands' and the events', a worker's inputs and then its result.

static bool embed_worker(const decl *d)
{
    return d->is_worker && d->embed_worker;
}

static int embed_worker_count(const program *prog)
{
    int count = 0;
    for (int i = 0; i < prog->decls.count; i++) count += embed_worker(prog->decls.items[i]);
    return count;
}

// A parameter's or a result's type as another program gives and reads it: a `T?` as a `T?` field is kept, the struct
// of the value and whether there is one (check_embed_workers made it), and anything else itself
static type embed_work_type(const type t)
{
    return t.kind == TY_OPTIONAL ? (type){TY_STRUCT, t.decl->stored, t.of} : t;
}

// A result that can fail (`T fails E`) is read as three fields: `value` (none for `void fails E`), `error` and `ok`
static bool embed_work_fails(const decl *fn)
{
    return fn->result.kind == TY_FAILABLE;
}

// What a worker gives when it doesn't fail: TY_VOID for nothing
static type embed_work_value(const decl *fn)
{
    if (!embed_work_fails(fn)) return embed_work_type(fn->result);
    const type value = fn->result.decl->fields.items[0].type;
    return (type){value.kind, value.decl, fn->result.of};
}

static type embed_work_error(const decl *fn)
{
    return fn->result.decl->fields.items[1].type;
}

// How many fields its result type has
static int embed_work_out_fields(const decl *fn)
{
    return embed_work_fails(fn) ? (embed_work_value(fn).kind != TY_VOID) + 2 : 1;
}

// How many types the workers add to the schema: each one's inputs where it takes any, its result where it returns one
static int embed_worker_types(const program *prog)
{
    int count = 0;
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *fn = prog->decls.items[i];
        if (embed_worker(fn)) count += (fn->params.count > 0) + (fn->result.kind != TY_VOID);
    }
    return count;
}

// What the workers' inputs reach, for the functions that make them of what another program gives
static void embed_worker_reach(const program *prog, embed_reach *r)
{
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *fn = prog->decls.items[i];
        if (!embed_worker(fn)) continue;
        for (int k = 0; k < fn->params.count; k++) embed_reach_type(r, embed_work_type(fn->params.items[k].type));
    }
}

static void embed_work_field(sb *o, const layout_decls *types, const char *of, const char *member, const str name, const type t)
{
    const int dim = type_dim(t) > 0 ? type_dim(t) : t.kind == TY_LONG ? 1 : 0;
    sb_printf(o, "    {\"" STR_FMT "\", \"%s\", %s, %d, %d, offsetof(%s, %s), sizeof(((%s *)0)->%s), 0, false},\n", STR_ARG(name),
              layout_field_name(t), layout_kind(t), dim, t.kind == TY_STRUCT ? layout_index(types, t.decl) : -1, of, member, of, member);
}

// The values' C types and their fields, as the layout says a type's: before the table of the schema's extra types
static void gen_embed_work_types(gen *g, const layout_decls *types)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *fn = prog->decls.items[i];
        if (!embed_worker(fn)) continue;
        const char *id = routine_cname(fn);
        if (fn->params.count) {
            sb of = {0};
            sb_printf(&of, "purr_embed_work_in_%s", id);
            sb_printf(o, "typedef struct %s {\n", of.data);
            for (int k = 0; k < fn->params.count; k++) sb_printf(o, "    %s a%d;\n", elem_ctype(embed_work_type(fn->params.items[k].type)), k);
            sb_printf(o, "} %s;\n\nstatic const purr_layout_field purr_embed_work_in_fields_%s[] = {\n", of.data, id);
            for (int k = 0; k < fn->params.count; k++) {
                sb member = {0};
                sb_printf(&member, "a%d", k);
                embed_work_field(o, types, of.data, member.data, fn->params.items[k].outside_name.len ? fn->params.items[k].outside_name : fn->params.items[k].name, embed_work_type(fn->params.items[k].type));
            }
            sb_put(o, "};\n\n");
        }
        if (fn->result.kind != TY_VOID) {
            sb of = {0};
            sb_printf(&of, "purr_embed_work_out_%s", id);
            const type value = embed_work_value(fn);
            sb_printf(o, "typedef struct %s {\n", of.data);
            if (value.kind != TY_VOID) sb_printf(o, "    %s value;\n", elem_ctype(value));
            if (embed_work_fails(fn)) sb_printf(o, "    %s error;\n    bool ok;\n", elem_ctype(embed_work_error(fn)));
            sb_printf(o, "} %s;\n\nstatic const purr_layout_field purr_embed_work_out_fields_%s[] = {\n", of.data, id);
            if (value.kind != TY_VOID) embed_work_field(o, types, of.data, "value", (str){"value", 5}, value);
            if (embed_work_fails(fn)) {
                embed_work_field(o, types, of.data, "error", (str){"error", 5}, embed_work_error(fn));
                embed_work_field(o, types, of.data, "ok", (str){"ok", 2}, (type){TY_BOOL, NULL});
            }
            sb_put(o, "};\n\n");
        }
    }
}

// Their rows in the table of the schema's extra types, in the order embed_worker_types counts them
static void gen_embed_work_type_rows(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *fn = prog->decls.items[i];
        if (!embed_worker(fn)) continue;
        const char *id = routine_cname(fn);
        if (fn->params.count) {
            sb_printf(o, "    {\"" STR_FMT ".inputs\", sizeof(purr_embed_work_in_%s), false, %d, purr_embed_work_in_fields_%s, NULL},\n",
                      STR_ARG(fn->qualified), id, fn->params.count, id);
        }
        if (fn->result.kind != TY_VOID) {
            sb_printf(o, "    {\"" STR_FMT ".result\", sizeof(purr_embed_work_out_%s), false, %d, purr_embed_work_out_fields_%s, NULL},\n",
                      STR_ARG(fn->qualified), id, embed_work_out_fields(fn), id);
        }
    }
}

// The types of all their fields, in the order of the rows above
static embed_types embed_work_field_types(const program *prog)
{
    embed_types out = {0};
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *fn = prog->decls.items[i];
        if (!embed_worker(fn)) continue;
        for (int k = 0; k < fn->params.count; k++) vec_push(out, embed_work_type(fn->params.items[k].type));
        if (fn->result.kind == TY_VOID) continue;
        const type value = embed_work_value(fn);
        if (value.kind != TY_VOID) vec_push(out, value);
        if (!embed_work_fails(fn)) continue;
        vec_push(out, embed_work_error(fn));
        vec_push(out, ((type){TY_BOOL, NULL}));
    }
    return out;
}

// purr_embed_game's workers and its four functions of them, after what makes a value of what another program gives
// (gen_embed_writes) and what packs one (gen_embed_packers). `first` is the schema's number of the first worker type.
// Returns how many workers there are: none, and the game's table has NULLs.
static int gen_embed_work(gen *g, const int first)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const int count = embed_worker_count(prog);
    if (!count) return 0;
    sb_put(o, "// Local workers another program starts (purr_embed_game.work)\n"
              "static const purr_embed_worker purr_embed_workers[] = {\n");
    int number = first;
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *fn = prog->decls.items[i];
        if (!embed_worker(fn)) continue;
        const int inputs = fn->params.count ? number++ : -1;
        const int result = fn->result.kind != TY_VOID ? number++ : -1;
        sb_printf(o, "    {\"" STR_FMT "\", %d, %d},\n", STR_ARG(fn->qualified), inputs, result);
    }
    sb_put(o, "};\n\n");
    const char *heap = world_heap(prog, true) ? "&l->heap" : "was[1]";
    // Starting one: room first, which a full group hasn't, so inputs that wait aren't made each frame they do
    sb_put(o, "static uint32_t purr_embed_work(void *local_state, uint32_t worker, uint32_t priority, const void *value, uint32_t size,\n"
              "                                uint64_t *group, bool *refused)\n{\n"
              "    purr_local *l = local_state;\n    *group = 0u;\n    *refused = true;\n"
              "    if (!l || worker >= sizeof purr_embed_workers / sizeof purr_embed_workers[0] || (!value && size)) return 0u;\n"
              "    *refused = false;\n"
              "    if (!purr_worker_can_reserve_at(l->purr_workers, priority)) return 0u;\n"
              "    purr_heaps *const was[2] = {purr_world_heaps[PURR_IN_MATCH], purr_world_heaps[PURR_IN_LOCAL]};\n");
    sb_printf(o, "    purr_text_use(was[0], %s);\n", heap);
    sb_put(o, "    const uint64_t mark = purr_scratch_mark();\n    uint32_t ticket = 0u;\n    bool ok = false;\n    switch (worker) {\n");
    int w = 0;
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *fn = prog->decls.items[i];
        if (!embed_worker(fn)) continue;
        const char *id = routine_cname(fn);
        sb_printf(o, "    case %d: { // " STR_FMT "\n", w++, STR_ARG(fn->qualified));
        if (fn->params.count) {
            sb_printf(o, "        if (size < sizeof(purr_embed_work_in_%s)) break;\n"
                         "        const uint64_t began = purr_worker_transfer_begin(l->purr_workers);\n"
                         "        purr_worker_%s *v = purr_alloc_zeroed(1, sizeof *v);\n"
                         "        v->jobs = l->purr_worker_jobs;\n"
                         "        purr_text_use(&v->input_heap, %s);\n"
                         "        purr_embed_work_in_%s made;\n        memcpy(&made, value, sizeof made);\n"
                         "        const purr_embed_said from = {(const uint8_t *)value + sizeof made, size - (uint32_t)sizeof made, true};\n"
                         "        (void)from;\n        ok = true;\n",
                      id, id, heap, id);
            for (int k = 0; k < fn->params.count; k++) {
                sb lv = {0};
                sb_printf(&lv, "made.a%d", k);
                embed_make_value(o, embed_work_type(fn->params.items[k].type), lv.data, "&from", "        ", 0);
            }
            sb_put(o, "        if (!ok) { purr_heaps_free(&v->input_heap); free(v); break; }\n");
            for (int k = 0; k < fn->params.count; k++) {
                const type t = fn->params.items[k].type;
                if (t.kind == TY_GRID) {
                    sb_printf(o, "        v->input%d = purr_worker_grid_capture(made.a%d, &%s, purr_heaps_of(&v->input_heap, 0u), PURR_IN_MATCH);\n",
                              k, k, grid_shape_name(t.decl));
                    continue;
                }
                if (t.kind == TY_OPTIONAL) sb_printf(o, "        v->input%d = %s_get(made.a%d);\n", k, type_cname(t.decl->stored), k);
                else sb_printf(o, "        v->input%d = made.a%d;\n", k, k);
                sb place = {0};
                sb_printf(&place, "v->input%d", k);
                gen_worker_capture(g, t, place.data, "&v->input_heap", "PURR_IN_MATCH");
            }
            sb_printf(o, "        ticket = purr_worker_reserve_at(&l->purr_workers, l->purr_worker_jobs, priority);\n"
                         "        if (!ticket) { purr_heaps_free(&v->input_heap); free(v); break; }\n"
                         "        purr_worker_transferred(l->purr_workers, sizeof *v + purr_heaps_used(&v->input_heap), began, false);\n"
                         "        purr_worker_submit(l->purr_workers, ticket, purr_worker_run_%s, purr_worker_release_%s, v, sizeof *v + purr_heaps_used(&v->input_heap));\n"
                         "        break;\n    }\n",
                      id, id);
        } else {
            sb_printf(o, "        ok = true;\n"
                         "        ticket = purr_worker_reserve_at(&l->purr_workers, l->purr_worker_jobs, priority);\n"
                         "        if (ticket) purr_worker_begin_%s(l, ticket);\n"
                         "        break;\n    }\n",
                      id);
        }
    }
    sb_put(o, "    default:\n        break;\n    }\n"
              "    *refused = !ok;\n    if (ticket) *group = purr_workers_serial(l->purr_workers);\n"
              "    purr_scratch_reset(mark);\n    purr_text_use(was[0], was[1]);\n    return ticket;\n}\n\n");
    // Taking what one returned
    sb_put(o, "static uint32_t purr_embed_work_take(void *local_state, uint32_t worker, uint32_t ticket, uint64_t group, purr_packet *out)\n{\n"
              "    purr_local *l = local_state;\n"
              "    if (!l || !out || !group || purr_workers_serial(l->purr_workers) != group || !purr_worker_known(l->purr_workers, ticket)) {\n"
              "        return PURR_EMBED_TAKE_GONE;\n    }\n"
              "    purr_heaps *const was[2] = {purr_world_heaps[PURR_IN_MATCH], purr_world_heaps[PURR_IN_LOCAL]};\n");
    sb_printf(o, "    purr_text_use(was[0], %s);\n", heap);
    sb_put(o, "    const uint64_t mark = purr_scratch_mark();\n    uint32_t state = PURR_EMBED_TAKE_RUNNING;\n    switch (worker) {\n");
    w = 0;
    number = first;
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *fn = prog->decls.items[i];
        if (!embed_worker(fn)) continue;
        const char *id = routine_cname(fn);
        if (fn->params.count) number++;
        sb_printf(o, "    case %d: { // " STR_FMT "\n"
                     "        if (!purr_worker_transfer_ready(l->purr_workers)) break;\n"
                     "        purr_worker_%s *wv = purr_worker_poll(l->purr_workers, ticket);\n"
                     "        if (!wv) break;\n"
                     "        const uint64_t began = purr_worker_transfer_begin(l->purr_workers);\n"
                     "        purr_text_use(&wv->input_heap, &wv->output_heap);\n"
                     "        purr_packet_begin(out);\n",
                  w++, STR_ARG(fn->qualified), id);
        if (fn->result.kind != TY_VOID) {
            sb_printf(o, "        purr_embed_work_out_%s v;\n        memset(&v, 0, sizeof v);\n", id);
            if (embed_work_fails(fn)) { // What it gave, or why it gave nothing: the other is zeros
                const type value = embed_work_value(fn), error = embed_work_error(fn);
                sb_put(o, "        v.ok = wv->result.ok;\n        if (wv->result.ok) {\n");
                if (value.kind != TY_VOID) {
                    sb_printf(o, "            v.value = %s;\n", value.kind == TY_STRING ? "purr_text_temp(wv->result.value)" : "wv->result.value");
                    embed_fix_value(o, value, "v.value", "            ");
                }
                sb_printf(o, "        } else {\n            v.error = %s;\n", error.kind == TY_STRING ? "purr_text_temp(wv->result.error)" : "wv->result.error");
                embed_fix_value(o, error, "v.error", "            ");
                sb_put(o, "        }\n");
            } else {
                if (fn->result.kind == TY_OPTIONAL) sb_printf(o, "        v.value = %s_of(wv->result);\n", type_cname(fn->result.decl->stored));
                else sb_put(o, "        v.value = wv->result;\n");
                embed_fix_value(o, embed_work_type(fn->result), "v.value", "        ");
            }
            sb_printf(o, "        memcpy(purr_packet_section(out, PURR_PACKET_SINGLETON, %d, 1u, (uint32_t)sizeof v, NULL), &v, sizeof v);\n",
                      number++);
        }
        sb_put(o, "        purr_packet_end(out, purr_game_api.hash, false, 0u, 0u, 0.0f, 0u);\n"
                  "        purr_worker_transferred(l->purr_workers, purr_heaps_used(&wv->output_heap), began, true);\n"
                  "        purr_worker_forget(l->purr_workers, ticket);\n"
                  "        state = PURR_EMBED_TAKE_DONE;\n        break;\n    }\n");
    }
    sb_put(o, "    default:\n        state = PURR_EMBED_TAKE_GONE;\n        break;\n    }\n"
              "    purr_scratch_reset(mark);\n    purr_text_use(was[0], was[1]);\n    return state;\n}\n\n"
              "static void purr_embed_work_forget(void *local_state, uint32_t ticket, uint64_t group)\n{\n"
              "    purr_local *l = local_state;\n"
              "    if (l && group && purr_workers_serial(l->purr_workers) == group) purr_worker_forget(l->purr_workers, ticket);\n}\n\n"
              "static void purr_embed_work_frame(void *local_state, const purr_jobs *jobs)\n{\n"
              "    purr_local *l = local_state;\n    l->purr_worker_jobs = jobs;\n"
              "    purr_workers_frame(&l->purr_workers, NULL, NULL);\n}\n\n"
              "static void purr_embed_work_priority(void *local_state, uint32_t ticket, uint64_t group, uint32_t priority)\n{\n"
              "    purr_local *l = local_state;\n"
              "    if (l && group && purr_workers_serial(l->purr_workers) == group) purr_worker_priority(l->purr_workers, ticket, priority);\n}\n\n");
    return count;
}
