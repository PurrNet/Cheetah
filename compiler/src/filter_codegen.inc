// The game's own filters (`predict ChasesMe(Enemy enemy, PlayerID player) { ... }`): whether a client predicts an entity,
// asked of a world of the match. Included by predict_far_codegen.inc.

// Each filter's code, as purr_filter_<Name>: a system's for one row, which answers with a bool.
static void gen_filter_bodies(gen *g)
{
    for (int i = 0; i < g->prog->filters.count; i++) gen_system_body_variant(g, g->prog->filters.items[i], BODY_FILTER);
}

// purr_asks_<Name>(w, e, at, player, yes): whether the filter matches the entity, and if so what it says of it in *yes.
// The world's heap and stores are the ones in use.
static void gen_filter_ask(gen *g, const decl *f)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const char *name = decl_cname(f);
    const int words = (prog->archetypes.count + 63) / 64;
    sb_printf(o, "PURR_HELPER bool purr_asks_%s(const purr_world *w, const purr_entity e, const purr_location at, const purr_player_id player, bool *yes)\n{\n"
                 "    static const uint64_t on[%d] = {", name, words ? words : 1);
    bool scenes = false, any = false;
    for (int k = 0; k < words; k++) {
        uint64_t bits = 0;
        for (int a = k * 64; a < (k + 1) * 64 && a < prog->archetypes.count; a++) {
            if (arch_local(g, a) || !runs_on(g, f, a)) continue;
            bits |= UINT64_C(1) << (a & 63);
            any = true;
            scenes |= scene_filtered(g, f, a);
        }
        sb_printf(o, "%sUINT64_C(0x%llx)", k ? ", " : "", (unsigned long long)bits);
    }
    if (!words) sb_put(o, "0");
    sb_put(o, "};\n    (void)w; (void)e; (void)player; (void)yes;\n"
              "    if (!(on[at.archetype >> 6] >> (at.archetype & 63u) & 1u)) return false;\n");
    if (!any) {
        sb_put(o, "    return false;\n}\n\n");
        return;
    }
    for (int c = 0; c < prog->components.count; c++) {
        if (!comp_sparse(g, c) || !comp_stored_count(g, c)) continue;
        const char *comp = type_cname(prog->components.items[c]);
        if (mask_has(f->need_mask, c)) sb_printf(o, "    if (!purr_has_%s_at(w, at)) return false;\n", comp);
        else if (mask_has(f->without_mask, c)) sb_printf(o, "    if (purr_has_%s_at(w, at)) return false;\n", comp);
    }
    if (scenes) {
        sb pass = {0};
        row_scene_pass(&f->scenes, "w", "scene", &pass);
        sb_printf(o, "    const purr_entity scene = *(const purr_entity *)purr_table_get(purr_arch_table_c(w, at.archetype), purr_arches[at.archetype].columns, at.row, 1u);\n"
                     "    if (!(%s)) return false;\n", pass.data);
    }
    sb args = {0};
    for (int i = 0; i < f->params.count; i++) {
        const param *p = &f->params.items[i];
        if (p->mode == PARAM_WITH || p->mode == PARAM_WITHOUT) continue;
        if (p->mode == PARAM_SENDER) sb_put(&args, ", &player");
        else if (p->type.kind == TY_SINGLETON) sb_printf(&args, ", &w->%s", singleton_place(g, f, p));
        else if (p->type.kind == TY_COMPONENT) {
            const char *comp = type_cname(p->type.decl);
            sb_printf(o, "    %s v%d = {0};\n", comp, i);
            if (comp_lanes(p->type.decl)) sb_printf(o, "    if (!purr_load_%s_at(w, at, &v%d)) return false;\n", comp, i);
            sb_printf(&args, ", &v%d", i);
        }
    }
    sb_printf(o, "    *yes = purr_filter_%s((purr_world *)(uintptr_t)w, e%s%s);\n    return true;\n}\n\n", name, args.len ? args.data : "",
              has_scenes(prog, false) ? ", (purr_entity){0}" : "");
}

// purr_filters_say(w, e, player): what the filters say of an entity, by the nearest thing at or above it that one matches:
// 1 where any says yes, 0 where none does, and -1 where none matches anything there.
static void gen_filter_asks(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    for (int i = 0; i < prog->filters.count; i++) gen_filter_ask(g, prog->filters.items[i]);
    sb_put(o, "PURR_HELPER int purr_filters_ask(const purr_world *w, const purr_entity e, const purr_player_id player)\n{\n"
              "    const purr_location at = purr_entity_location(&w->entities, e);\n"
              "    if (at.archetype >= PURR_ARCHETYPE_COUNT) return -1;\n"
              "    const uint64_t mark = purr_scratch_mark();\n");
    if (prog->uses_heap) sb_put(o, "    purr_heaps *kept[PURR_WORLD_HEAPS];\n    purr_text_keep(kept);\n"
                                   "    purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&w->heap;\n");
    if (prog->uses_shared) sb_put(o, "    purr_store *const stores = purr_active_stores;\n    purr_stores_use((purr_store *)(uintptr_t)w->purr_stores);\n");
    sb_put(o, "    int says = -1;\n    bool yes = false;\n");
    for (int i = 0; i < prog->filters.count; i++) {
        sb_printf(o, "    if (says < 1 && purr_asks_%s(w, e, at, player, &yes)) says = yes ? 1 : 0;\n", decl_cname(prog->filters.items[i]));
    }
    if (prog->uses_shared) sb_put(o, "    purr_stores_use(stores);\n");
    if (prog->uses_heap) sb_put(o, "    purr_text_put_back(kept);\n");
    sb_put(o, "    purr_scratch_reset(mark);\n    return says;\n}\n\n"
              "PURR_HELPER int purr_filters_say(const purr_world *w, purr_entity e, const purr_player_id player)\n{\n");
    if (prog->hierarchy[0]) {
        sb_put(o, "    for (uint32_t depth = 0; depth < 4096u; depth++) { // A hierarchy is never deeper, but nothing loops forever\n"
                  "        const int says = purr_filters_ask(w, e, player);\n"
                  "        if (says >= 0) return says;\n"
                  "        e = purr_far_parent(w, e);\n"
                  "        if (purr_entity_is_null(e)) break;\n"
                  "    }\n    return -1;\n}\n\n");
    } else sb_put(o, "    return purr_filters_ask(w, e, player);\n}\n\n");
}
