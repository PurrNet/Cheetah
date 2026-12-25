// Many spawns of constants, one after another, included in codegen.c: a level's
// Actors and scenery, a scene's nodes. C's compiler took 20 ms for each one of 1,000 written out in one function, more
// the more there were, so their values are `static const` data and what spawns them goes through it. The entities, their
// order and what each is known by (causal_at) are the ones the lines would make.

enum {
    PLACED_LEAST = 8, // Fewer in a block are spawned as any are
    PLACED_LOOP = 4,  // Fewer of one kind after another are a call each
};

// The spawn a statement is or a variable begins as, where every value of it is a constant, or NULL
static const expr *placed_spawn(const stmt *s)
{
    const expr *e = s->value;
    if ((s->kind != S_EXPR && s->kind != S_VAR) || !e || e->kind != E_CALL || e->call != CALL_SPAWN) return NULL;
    if (e->hoisted || e->prefab || e->spawns_value || e->switches_scene) return NULL;
    for (int i = 0; i < e->args.count; i++) {
        const expr *arg = e->args.items[i];
        if (arg->kind != E_LITERAL && arg->bind != BIND_TYPE) return NULL;
        if (!data_static_struct_ok(arg->type_decl, arg->inits.items, arg->inits.count)) return NULL;
    }
    return e;
}

// Whether a block spawns so many constants that they're worth being data
static bool places_many(const gen *g, stmt *const *run, const int count)
{
    if (count < PLACED_LEAST || g->task || g->gather || g->put_off || g->rows_task) return false;
    int found = 0;
    for (int i = 0; i < count && found < PLACED_LEAST; i++) found += placed_spawn(run[i]) != NULL;
    return found == PLACED_LEAST;
}

// The values of `e`, as an initializer of its purr_spawn<n>
static void gen_placed_values(gen *g, sb *o, const expr *e)
{
    int written = 0;
    sb_put(o, "{");
    for (int i = 0; i < e->args.count; i++) {
        const expr *arg = e->args.items[i];
        const char *name = type_cname(arg->type_decl);
        if (arg->type_decl->is_sparse) sb_printf(o, "%s.purr_has_%s = 1", written++ ? ", " : "", name);
        if (arg->bind == BIND_TYPE && !has_defaults(arg->type_decl)) continue;
        sb_printf(o, "%s.%s = ", written++ ? ", " : "", name);
        gen_data_static_struct(g, o, arg->type_decl, arg->inits.items, arg->inits.count);
    }
    if (!written) sb_put(o, "0");
    sb_put(o, "}");
}

// One of them that isn't in a loop: its values, which its call then takes (gen_spawn)
static const char *gen_placed_one(gen *g, const expr *e)
{
    const char *name = made_up(g, "given");
    indent(g, &g->c);
    sb_printf(&g->c, "static const purr_spawn%d %s = ", e->spawn_archetype, name);
    gen_placed_values(g, &g->c, e);
    sb_put(&g->c, ";\n");
    return name;
}

// The spawns of one kind from the first of `run` on, that nothing names: written as one loop, and how many they are,
// or 0 where they are too few
static int gen_placed_loop(gen *g, stmt *const *run, const int count)
{
    const expr *first = run[0]->kind == S_EXPR ? placed_spawn(run[0]) : NULL;
    if (!first) return 0;
    const uint32_t site = first->local_world ? 0u : causal_at(g, first->causal_site);
    int many = 1;
    for (; many < count && run[many]->kind == S_EXPR; many++) {
        const expr *e = placed_spawn(run[many]);
        if (!e || e->spawn_archetype != first->spawn_archetype || e->local_world != first->local_world) break;
        if (!e->local_world && causal_at(g, e->causal_site) != site + (uint32_t)many) break;
    }
    if (many < PLACED_LOOP) return 0;
    sb *o = &g->c;
    const int a = first->spawn_archetype;
    const bool local = first->local_world, in_scene = g->has_scene && g->scene_local == local;
    const char *name = made_up(g, "given"), *at = made_up(g, "nth");
    line_directive(g, run[0]->at);
    line(g, o, "static const purr_spawn%d %s[%d] = {", a, name, many);
    for (int i = 0; i < many; i++) {
        sb_put(o, "        ");
        gen_placed_values(g, o, run[i]->value);
        sb_put(o, ",\n");
    }
    line(g, o, "};");
    line(g, o, "for (uint32_t %s = 0; %s < %du; %s++) {", at, at, many, at);
    g->indent++;
    indent(g, o);
    sb_printf(o, "(void)purr_cmd_spawn%d(%s, %s, ", a, local ? "purr_l" : "purr_w", in_scene ? scene_expr(g) : "(purr_entity){0}");
    if (!local) sb_printf(o, "(purr_entity){purr_w->purr_identity_clock, purr_causal_next(&purr_causal, %uu + %s)}, ", site, at);
    sb_printf(o, "%s[%s]);\n", name, at);
    g->indent--;
    line(g, o, "}");
    return many;
}
