// Which Spawns through a value (`Spawn(spawner.what)`, check_prefab_choice) the game can come to, settled once all its
// code is checked and before the archetypes are. Each is a Spawn of every prefab its
// value can name, whose entities' archetypes and recorders are made for it. One whose value is read from a component
// that nothing in the game can have never runs: there's no entity to read it from. It is a Spawn of nothing, as one
// with no prefab to name is. A package's class is compiled in every game that has the package, used or not: Unity's
// PlayerSpawner, in a game with none, was a Spawn of each of its prefabs and scenes.

// The component a value is read through, `spawner.waves[i].what`'s Spawner, and `wave.what`'s in a foreach over its
// waves: NULL for a value of no component's, and where the component's value can be the code's own (decl.code_makes)
static const decl *prefab_held_by(const expr *e)
{
    for (const expr *part = e; part;) {
        if (part->kind == E_NAME && part->bind == BIND_LOCAL && part->local && part != e) {
            const stmt *local = part->local; // Its value as it was read, and never another
            const bool one = local->kind == S_FOREACH || (local->kind == S_VAR && !local->is_mut && !local->out_decl);
            part = one ? local->value : NULL;
            continue;
        }
        if ((part->kind != E_MEMBER && part->kind != E_INDEX) || !part->object || part->property) return NULL;
        part = part->object;
        if (part->type.kind != TY_COMPONENT) continue;
        const decl *holder = part->type.decl;
        const decl *written = holder->placement_of ? holder->placement_of : holder;
        return holder->index < 0 || holder->builtin || holder->is_scene || written->code_makes ? NULL : holder;
    }
    return NULL;
}

// Whether one of the places the value can come from is one the game has, by the components its entities can have
static bool prefab_choice_reached(const kept_flow *f, const int first, const int count, const comp_mask had)
{
    for (int i = first; i < first + count; i++) {
        const kept_source *s = &f->sources.items[i];
        if (s->kind != KEPT_OF_HELD || mask_has(had, s->holder->index)) return true;
    }
    return false;
}

static void prefab_choice_set_idle(const expr *choice, const bool idle)
{
    for (int k = 0; k < choice->prefab_choices.count; k++) {
        expr *site = choice->prefab_choices.items[k];
        site->idle_spawn = idle;
        for (int i = 0; i < site->prefab->entities.count; i++) site->prefab->entities.items[i].spawn->idle_spawn = idle;
    }
}

static void settle_prefab_choices(checker *c)
{
    program *prog = c->prog;
    const int count = prog->prefab_choices.count;
    if (!count || prog->library || !prog->main) return; // Another program's entities can have what a library declares
    kept_flow flow = {.c = c};
    kept_calls(&flow, true);
    typedef struct { int first, count; bool reached; } choice_sources;
    choice_sources *of = arena_alloc(sizeof *of * (size_t)count);
    bool any = false;
    for (int i = 0; i < count; i++) {
        const expr *choice = prog->prefab_choices.items[i];
        of[i].first = flow.sources.count;
        flow.seen.count = 0;
        kept_from(&flow, NULL, choice->args.items[0], NULL, false);
        of[i].count = flow.sources.count - of[i].first;
        of[i].reached = prefab_choice_reached(&flow, of[i].first, of[i].count, mask_none());
        if (of[i].reached) continue;
        any = true;
        prefab_choice_set_idle(choice, true);
    }
    if (!any) return;
    // What an entity can have: what a Spawn, a Scene.Load or an Add the game can come to gives it. A Spawn come to makes
    // prefabs whose own components another reads its value from, so again until none is new
    for (bool again = true; again;) {
        again = false;
        comp_mask had = mask_none();
        for (int i = 0; i < c->spawns.count; i++) {
            if (!c->spawns.items[i]->idle_spawn) had = mask_or(had, c->spawns.items[i]->spawn_mask);
        }
        for (int i = 0; i < prog->adds.count; i++) had = mask_or(had, prog->adds.items[i].comps);
        for (int i = 0; i < count; i++) {
            if (of[i].reached || !prefab_choice_reached(&flow, of[i].first, of[i].count, had)) continue;
            of[i].reached = again = true;
            prefab_choice_set_idle(prog->prefab_choices.items[i], false);
        }
    }
    for (int i = 0; i < count; i++) {
        if (!of[i].reached) prog->prefab_choices.items[i]->prefab_choices.count = 0;
    }
    int kept = 0;
    for (int i = 0; i < prog->prefab_sites.count; i++) {
        expr *site = prog->prefab_sites.items[i];
        if (site->idle_spawn) continue;
        site->prefab->index = kept;
        prog->prefab_sites.items[kept++] = site;
    }
    prog->prefab_sites.count = kept;
    kept = 0;
    for (int i = 0; i < c->spawns.count; i++) {
        if (!c->spawns.items[i]->idle_spawn) c->spawns.items[kept++] = c->spawns.items[i];
        else vec_push(prog->idle_prefabs, c->spawns.items[i]->spawn_mask);
    }
    c->spawns.count = kept;
}
