// Audience/group policies use generated containers and ordinary world ownership.
// Nothing retained here is a pointer into simulation state.
static void gen_visibility(gen *g)
{
    const program *prog = g->prog;
    if (!prog->visibility_state) return;
    sb *o = &g->c;
    const int groups = prog->visibility_state->fields.items[1].type.decl->index;
    const int overrides = prog->visibility->fields.items[1].type.decl->index;
    sb_put(o, "PURR_HELPER Audience purr_audience_all(void) { return PURR_AUDIENCE_ALL; }\n\n");
    sb_put(o, "PURR_HELPER bool purr_audience_contains(Audience a, purr_player_id player)\n{\n"
              "    const int32_t i = purr_player_index(player);\n"
              "    if (i < 0 || i >= (int32_t)PURR_GAME_PLAYERS) return false;\n"
              "    const uint32_t words[] = {");
    for (int i = 0; i < prog->audience->fields.count; i++)
        sb_printf(o, "%s(uint32_t)a.%s", i ? ", " : "", str_to_cstr(prog->audience->fields.items[i].name));
    sb_put(o, "};\n    return (words[(uint32_t)i >> 5] & (1u << (i & 31))) != 0;\n}\n\n");
    sb_put(o, "PURR_HELPER void purr_audience_change(Audience *a, purr_player_id player, bool add)\n{\n"
              "    const int32_t i = purr_player_index(player);\n"
              "    if (!a || i < 0 || i >= (int32_t)PURR_GAME_PLAYERS) return;\n"
              "    const int32_t bit = (int32_t)(1u << (i & 31));\n    switch ((uint32_t)i >> 5) {\n");
    for (int i = 0; i < prog->audience->fields.count; i++) {
        const char *name = str_to_cstr(prog->audience->fields.items[i].name);
        sb_printf(o, "    case %d: if (add) a->%s |= bit; else a->%s &= ~bit; break;\n", i, name, name);
    }
    sb_put(o, "    default: break;\n    }\n}\n\n"
              "PURR_HELPER void purr_audience_add(Audience *a, purr_player_id p) { purr_audience_change(a, p, true); }\n"
              "PURR_HELPER void purr_audience_remove(Audience *a, purr_player_id p) { purr_audience_change(a, p, false); }\n"
              "PURR_HELPER Audience purr_audience_only(purr_player_id p)\n{\n"
              "    Audience a = {0}; purr_audience_add(&a, p); return a;\n}\n\n");
    for (int i = 0; i < prog->lists.count; i++) {
        if (list_elem(prog->lists.items[i]).kind != TY_PLAYER) continue;
        sb_printf(o, "PURR_HELPER Audience purr_audience_from(purr_list players)\n{\n"
                     "    Audience a = {0};\n    const int32_t count = purr_list_count(players);\n"
                     "    for (int32_t i = 0; i < count; i++) purr_audience_add(&a, purr_list%d_get(players, i));\n"
                     "    return a;\n}\n\n", i);
        break;
    }
    sb_put(o, "PURR_HELPER Audience purr_audience_intersect(Audience a, Audience b)\n{\n");
    for (int i = 0; i < prog->audience->fields.count; i++) {
        const char *name = str_to_cstr(prog->audience->fields.items[i].name);
        sb_printf(o, "    a.%s &= b.%s;\n", name, name);
    }
    sb_put(o, "    return a;\n}\n\n");
    if (prog->input_cameras) { // (gen_client_input_filter)
        sb_put(o, "PURR_HELPER Audience purr_audience_unite(Audience a, Audience b)\n{\n");
        for (int i = 0; i < prog->audience->fields.count; i++) {
            const char *name = str_to_cstr(prog->audience->fields.items[i].name);
            sb_printf(o, "    a.%s |= b.%s;\n", name, name);
        }
        sb_put(o, "    return a;\n}\n\n");
    }
    sb_put(o, "PURR_HELPER bool purr_audience_equal(Audience a, Audience b)\n{\n    return ");
    for (int i = 0; i < prog->audience->fields.count; i++) {
        const char *name = str_to_cstr(prog->audience->fields.items[i].name);
        sb_printf(o, "%sa.%s == b.%s", i ? " && " : "", name, name);
    }
    sb_put(o, ";\n}\n\n");
    sb_put(o, "PURR_HELPER bool purr_audience_any(Audience a)\n{\n    return (");
    for (int i = 0; i < prog->audience->fields.count; i++) {
        const char *name = str_to_cstr(prog->audience->fields.items[i].name);
        sb_printf(o, "%s(uint32_t)a.%s", i ? " | " : "", name);
    }
    sb_put(o, ") != 0;\n}\n\n");
    sb_put(o, "PURR_HELPER bool purr_audience_covers(Audience a, Audience b)\n{\n    return ");
    for (int i = 0; i < prog->audience->fields.count; i++) {
        const char *name = str_to_cstr(prog->audience->fields.items[i].name);
        sb_printf(o, "%s((uint32_t)a.%s & (uint32_t)b.%s) == (uint32_t)b.%s", i ? " && " : "", name, name, name);
    }
    sb_put(o, ";\n}\n\n");
    // In a sharded game the directory is the root's: another shard's code
    // changing it waits on the border, borrowing it (shard_codegen.inc)
    char create_border[96] = "", border_void[96] = "";
    if (sharded(g)) {
        const int n = shard_singleton(prog, prog->visibility_state);
        snprintf(create_border, sizeof create_border, "    if (!purr_shard_singleton_may(w, %du)) return group;\n", n);
        snprintf(border_void, sizeof border_void, "    if (!purr_shard_singleton_may(w, %du)) return;\n", n);
    }
    sb_printf(o,
        "PURR_HELPER VisibilityGroup purr_visibility_create_group(purr_world *w, Audience audience)\n{\n"
        "    VisibilityGroup group = {.id = -1};\n"
        "    if (w->purr_visibility_state.client) {\n"
        "        // The server numbers groups. A client's prediction can only say whether what it puts in one is its own\n"
        "        // to see (0, everyone's as far as it knows) or not (-1, which hides it: purr_visibility_client_hidden)\n"
        "        if (purr_audience_contains(audience, (purr_player_id){(uint32_t)w->purr_visibility_state.client})) group.id = 0;\n"
        "        return group;\n    }\n"
        "    if (w->purr_visibility_state.next == INT64_MAX) return group;\n"
        "%s"
        "    group.id = ++w->purr_visibility_state.next;\n"
        "    purr_map%d_set(&w->purr_visibility_state.groups, group.id, purr_audience_intersect(audience, PURR_AUDIENCE_ALL), PURR_IN_MATCH);\n"
        "    return group;\n}\n\n"
        "PURR_HELPER void purr_visibility_set_group(purr_world *w, VisibilityGroup group, Audience audience)\n{\n"
        "    if (w->purr_visibility_state.client || group.id <= 0) return;\n"
        "    // Found once, and written where it is: a group that's there keeps its entry (nothing is added, so no\n"
        "    // list grows or moves), and a game that changes a whole view's groups in a tick looks each up in a\n"
        "    // directory of tens of thousands\n"
        "    const int32_t found = purr_map_find(w->purr_visibility_state.groups, &purr_map%d_kind, &group.id);\n"
        "    if (found < 0) return;\n"
        "%s"
        "    audience = purr_audience_intersect(audience, PURR_AUDIENCE_ALL);\n"
        "    const purr_map%d_entry *const old = purr_map_entry(w->purr_visibility_state.groups, found, &purr_map%d_kind);\n"
        "    if (!old || memcmp(&old->value, &audience, sizeof audience) == 0) return;\n"
        "    purr_list_prepare(&w->purr_visibility_state.groups.entries, sizeof(purr_map%d_entry), PURR_IN_MATCH);\n"
        "    purr_map%d_entry *const entry = purr_map_entry_mut(w->purr_visibility_state.groups, found, &purr_map%d_kind);\n"
        "    if (entry) entry->value = audience;\n}\n\n"
        "PURR_HELPER void purr_visibility_destroy_group(purr_world *w, VisibilityGroup group)\n{\n"
        "%s"
        "    if (!w->purr_visibility_state.client && group.id > 0)\n"
        "        (void)purr_map%d_remove(&w->purr_visibility_state.groups, group.id, PURR_IN_MATCH);\n}\n\n"
        "PURR_HELPER bool purr_visibility_group_client_hidden(VisibilityGroup group) { return group.id < 0; }\n\n"
        "PURR_HELPER Audience purr_visibility_group_audience(const purr_world *w, VisibilityGroup group)\n{\n"
        "    if (!group.id) return PURR_AUDIENCE_ALL;\n"
        "    return group.id > 0 ? purr_map%d_get(w->purr_visibility_state.groups, group.id) : (Audience){0};\n}\n\n",
        create_border, groups, groups, border_void, groups, groups, groups, groups, groups, border_void, groups, groups);
    // A system in runs whose rows set groups' audiences (system_logs_groups): where its rows are on threads
    // (purr_task_gather, purr/jobs.h) each logs what it sets, and its `done` sets them in its entities' order, its
    // tasks' logs (each in its rows' order) merged by entity. Nothing of the system reads the directory, so the
    // directory comes out as one thread, setting each where it is, leaves it.
    bool logs = false;
    for (int i = 0; i < prog->systems.count && !logs; i++) {
        logs = system_logs_groups(prog->systems.items[i]) && system_heap_runs(prog->systems.items[i]);
    }
    if (logs) {
        sb_put(o, "typedef struct purr_group_set { purr_entity e; int64_t id; Audience audience; } purr_group_set;\n\n"
                  "PURR_HELPER void purr_visibility_set_group_logged(purr_world *w, const purr_entity e, const VisibilityGroup group,\n"
                  "                                                  const Audience audience)\n{\n"
                  "    purr_gather *const purr_log = purr_task_gather; // What logs is handed the log (purr/jobs.h)\n"
                  "    if (!purr_log) {\n"
                  "        // One piece: set where it is, the directory's heap (the match's own, which has no runs) this thread's\n"
                  "        // to change while it does, as it is outside runs\n"
                  "        const uint32_t was = purr_heap_run_enter(0u);\n"
                  "        purr_visibility_set_group(w, group, audience);\n"
                  "        purr_heap_run_leave(was);\n        return;\n    }\n"
                  "    purr_group_set set;\n    memset(&set, 0, sizeof set);\n"
                  "    set.e = e;\n    set.id = group.id;\n    set.audience = audience;\n"
                  "    purr_gather_push(purr_log, 1u, &set, (uint32_t)sizeof set);\n}\n\n"
                  "// A log's next entry of a group set at or after `*at`, or false\n"
                  "PURR_HELPER bool purr_group_set_next(const purr_gather *log, uint32_t *at, purr_entity *e)\n{\n"
                  "    while (*at + 8u <= log->used) {\n"
                  "        uint32_t head[2];\n        memcpy(head, log->bytes + *at, sizeof head);\n"
                  "        if (head[0] == 1u && head[1] == (uint32_t)sizeof(purr_group_set) && log->used - *at - 8u >= head[1]) {\n"
                  "            memcpy(e, log->bytes + *at + 8u, sizeof *e);\n            return true;\n        }\n"
                  "        *at += 8u + ((head[1] + 7u) & ~7u);\n    }\n    return false;\n}\n\n"
                  "PURR_HELPER void purr_visibility_set_logged(purr_world *w)\n{\n"
                  "    uint32_t tasks = 0;\n    const purr_gather *logs = purr_gathered(&tasks);\n    if (!logs || !tasks) return;\n"
                  "    uint32_t *at = calloc(tasks, sizeof *at);\n    if (!at) purr_out_of_memory();\n"
                  "    for (;;) {\n"
                  "        uint32_t pick = UINT32_MAX;\n        purr_entity least = {0};\n"
                  "        for (uint32_t t = 0; t < tasks; t++) {\n"
                  "            purr_entity e;\n"
                  "            if (!purr_group_set_next(&logs[t], &at[t], &e)) continue;\n"
                  "            // (An entity's rows are one task's: no two tasks' entries have one entity)\n"
                  "            if (pick == UINT32_MAX || purr_entity_compare(e, least) < 0) {\n                pick = t;\n                least = e;\n            }\n"
                  "        }\n"
                  "        if (pick == UINT32_MAX) break;\n"
                  "        purr_group_set set;\n        memcpy(&set, logs[pick].bytes + at[pick] + 8u, sizeof set);\n"
                  "        at[pick] += 8u + (((uint32_t)sizeof set + 7u) & ~7u);\n"
                  "        purr_visibility_set_group(w, (VisibilityGroup){.id = set.id}, set.audience);\n    }\n"
                  "    free(at);\n}\n\n");
    }
    sb_printf(o,
        "PURR_HELPER void purr_visibility_set_policy(Visibility *v, int64_t component, purr_visibility_policy policy, uint32_t where)\n{\n"
        "    if (!v) return;\n"
        "    if (purr_map%d_has(v->overrides, component)) {\n"
        "        const purr_visibility_policy old = purr_map%d_get(v->overrides, component);\n"
        "        if (memcmp(&old, &policy, sizeof policy) == 0) return;\n    }\n"
        "    purr_map%d_set(&v->overrides, component, policy, where);\n}\n\n"
        "PURR_HELPER void purr_visibility_set_audience(Visibility *v, int64_t component, Audience audience, uint32_t where)\n{\n"
        "    purr_visibility_policy policy = {0};\n"
        "    policy.audience = purr_audience_intersect(audience, PURR_AUDIENCE_ALL);\n    policy.direct = true;\n"
        "    purr_visibility_set_policy(v, component, policy, where);\n}\n\n"
        "PURR_HELPER void purr_visibility_set_component_group(Visibility *v, int64_t component, VisibilityGroup group, uint32_t where)\n{\n"
        "    purr_visibility_policy policy = {0};\n    policy.group = group;\n"
        "    purr_visibility_set_policy(v, component, policy, where);\n}\n\n"
        "PURR_HELPER void purr_visibility_reset(Visibility *v, int64_t component, uint32_t where)\n{\n"
        "    if (v) (void)purr_map%d_remove(&v->overrides, component, where);\n}\n\n",
        overrides, overrides, overrides, overrides);
    sb_put(o, "PURR_HELPER purr_entity purr_visibility_scene(const purr_world *w, purr_entity e)\n{\n"
              "    const purr_location loc = purr_entity_location(&w->entities, e);\n    (void)loc;\n    switch (loc.archetype) {\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a) || !arch_scene_column(g, a)) continue;
        sb_printf(o, "    case %d: return *%s;\n", a, arch_cell(g, "w", a, 1, "purr_entity", "loc.row", false));
    }
    sb_put(o, "    default: return (purr_entity){0};\n    }\n}\n\n"
              "PURR_HELPER int64_t purr_visibility_component_key(uint32_t component)\n{\n    switch (component) {\n");
    for (int i = 0; i < prog->components.count; i++) {
        const decl *d = prog->components.items[i];
        if (!d->is_local) sb_printf(o, "    case %d: return %lldLL;\n", i, (long long)visibility_key(d));
        for (int k = 0; k < i; k++) {
            const decl *before = prog->components.items[k];
            if (!d->is_local && !before->is_local && visibility_key(d) == visibility_key(before))
                diag_error_rule(d->at, "two components have the same internal ID: rename one of them");
        }
    }
    sb_put(o, "    default: return 0;\n    }\n}\n\n"
              "PURR_HELPER bool purr_client_has_component(const purr_world *w, purr_entity e, uint32_t component)\n{\n"
              "    switch (component) {\n");
    for (int i = 0; i < prog->components.count; i++) {
        const decl *d = prog->components.items[i];
        if (!d->is_local) sb_printf(o, "    case %d: return purr_has_%s(w, e);\n", i, type_cname(d));
    }
    sb_put(o, "    default: return false;\n    }\n}\n\n"
              "PURR_HELPER Audience purr_visibility_audience(const purr_world *w, purr_entity e, int32_t component)\n{\n"
              "    if (!purr_entity_alive(&w->entities, e)) return (Audience){0};\n"
              "    const purr_entity scene = purr_visibility_scene(w, e);\n"
              "    Audience audience = PURR_AUDIENCE_ALL;\n"
              "    Visibility visibility = {0};\n"
              "    if (!purr_entity_is_null(scene) && !purr_entity_equal(scene, e) && purr_load_Visibility(w, scene, &visibility))\n"
              "        audience = purr_audience_intersect(audience, purr_visibility_group_audience(w, visibility.group));\n"
              "    if (!purr_load_Visibility(w, e, &visibility)) return audience;\n"
              "    audience = purr_audience_intersect(audience, purr_visibility_group_audience(w, visibility.group));\n"
              "    if (component >= 0) {\n    const int64_t key = purr_visibility_component_key((uint32_t)component);\n");
    sb_printf(o, "        if (key && purr_map%d_has(visibility.overrides, key)) {\n"
                 "            const purr_visibility_policy policy = purr_map%d_get(visibility.overrides, key);\n"
                 "            audience = purr_audience_intersect(audience, policy.direct ? policy.audience : purr_visibility_group_audience(w, policy.group));\n"
                 "        }\n    }\n    return audience;\n}\n\n", overrides, overrides);
    // The same for a walk over an archetype's rows, which knows where each entity is: nothing is looked up by its
    // handle but a scene's root, once for the rows of one scene that come together. `base` is who may have the
    // entity, and purr_visibility_denied_at who may have one of its components, of that.
    sb_put(o, "typedef struct purr_visibility_walk { purr_entity scene; Audience audience; int64_t scene_group; purr_map_view groups; } purr_visibility_walk;\n\n"
              "PURR_HELPER purr_entity purr_visibility_scene_at(const purr_world *w, const purr_location loc)\n{\n"
              "    (void)w;\n    switch (loc.archetype) {\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a) || !arch_scene_column(g, a)) continue;
        sb_printf(o, "    case %d: return *%s;\n", a, arch_cell(g, "w", a, 1, "purr_entity", "loc.row", false));
    }
    sb_put(o, "    default: return (purr_entity){0};\n    }\n}\n\n"
              "// (`groups`: its own group and its scene's, 0 for none, which its audience goes by)\n"
              "PURR_HELPER Audience purr_visibility_base_at(const purr_world *w, const purr_entity e, const purr_location loc,\n"
              "                                             Visibility *visibility, bool *has, purr_visibility_walk *walk, int64_t *groups)\n{\n"
              "    groups[0] = groups[1] = 0;\n"
              "    const purr_entity scene = purr_visibility_scene_at(w, loc);\n"
              "    Audience audience = PURR_AUDIENCE_ALL;\n"
              "    if (!purr_entity_is_null(scene) && !purr_entity_equal(scene, e)) {\n"
              "        if (!purr_entity_equal(scene, walk->scene)) {\n"
              "            Visibility root = {0};\n            walk->scene = scene;\n"
              "            const bool rooted = purr_load_Visibility(w, scene, &root);\n"
              "            walk->scene_group = rooted ? root.group.id : 0;\n"
              "            walk->audience = rooted\n"
              "                ? purr_audience_intersect(PURR_AUDIENCE_ALL, purr_visibility_group_audience(w, root.group)) : PURR_AUDIENCE_ALL;\n"
              "        }\n        audience = walk->audience;\n        groups[1] = walk->scene_group;\n    }\n"
              "    *has = purr_load_Visibility_at(w, loc, visibility);\n"
              "    // Its group's audience through the walk's view of the directory, found once for every row\n");
    sb_printf(o, "    if (*has) groups[0] = visibility->group.id;\n"
                 "    if (*has && visibility->group.id) {\n"
                 "        audience = purr_audience_intersect(audience, visibility->group.id > 0\n"
                 "            ? purr_map%d_cget(&walk->groups, w->purr_visibility_state.groups, visibility->group.id) : (Audience){0});\n"
                 "    }\n    return audience;\n}\n\n", groups);
    sb_printf(o, "PURR_HELPER Audience purr_visibility_denied_at(const purr_world *w, const Visibility *visibility, const bool has,\n"
                 "                                               Audience base, const uint32_t component)\n{\n"
                 "    if (!has || !visibility->overrides.live) return base;\n"
                 "    const int64_t key = purr_visibility_component_key(component);\n"
                 "    if (key && purr_map%d_has(visibility->overrides, key)) {\n"
                 "        const purr_visibility_policy policy = purr_map%d_get(visibility->overrides, key);\n"
                 "        base = purr_audience_intersect(base, policy.direct ? policy.audience : purr_visibility_group_audience(w, policy.group));\n"
                 "    }\n    return base;\n}\n\n", overrides, overrides);
    sb_printf(o, "// Whether a Visibility restricts one of its components to a group, whose audience it then goes by\n"
                 "PURR_HELPER bool purr_visibility_by_groups(const Visibility *v)\n{\n"
                 "    if (!v->overrides.live) return false;\n"
                 "    int64_t order = 0;\n    int32_t next = 0, i;\n"
                 "    while ((i = purr_map_next(v->overrides, &purr_map%d_kind, &order, &next)) >= 0) {\n"
                 "        const purr_map%d_entry *entry = purr_map_entry(v->overrides, i, &purr_map%d_kind);\n"
                 "        if (!entry->value.direct) return true;\n    }\n"
                 "    return false;\n}\n\n", overrides, overrides, overrides);
    // A client's world holds what it was sent, which it sees, and what its own
    // ticks made. Of those, what it put in a group hidden from it (above) is
    // the server's alone: not in what it says its world is (client_state, its
    // hashes), as it isn't in the server's projection for it.
    sb_put(o, "PURR_HELPER bool purr_visibility_client_any_hidden(const purr_world *w)\n{\n"
              "    if (!w->purr_visibility_state.client) return false;\n");
    const int vis = prog->visibility->index;
    const bool vis_sparse = comp_sparse(g, vis);
    const bool vis_word_lanes = comp_width(prog->visibility) == 4;
    bool any_vis_arch = false;
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a) || !arch_stores(g, a, vis)) continue;
        any_vis_arch = true;
        break;
    }
    if (any_vis_arch && vis_word_lanes) {
        sb_put(o, "    _Static_assert(offsetof(Visibility, group) == 0 && offsetof(VisibilityGroup, id) == 0 && sizeof(((Visibility *)0)->group.id) == 8,\n"
                  "                   \"Visibility.group.id is the first two four-byte lanes\");\n");
    }
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a) || !arch_stores(g, a, vis)) continue;
        const char *table = arch_name(g, a), *columns = arch_columns(g, a);
        const int col = arch_column(g, a, vis);
        sb_printf(o, "    if (w->%s.count) {\n"
                     "        const purr_table *const t = &w->%s;\n"
                     "        const purr_columns *const cols = %s;\n"
                     "        for (uint32_t chunk = 0; chunk < t->chunks; chunk++) {\n"
                     "            const uint32_t n = purr_table_rows(t, cols->shift, chunk);\n"
                     "            const bool whole = purr_table_whole(t, chunk);\n"
                     "            const purr_entity *const ent = purr_table_column(t, cols, chunk, 0u);\n",
                  table, table, columns);
        if (vis_sparse) {
            sb_printf(o, "            const uint8_t *const pres = purr_table_column(t, cols, chunk, %du);\n",
                      (unsigned)arch_presence(g, a, vis));
        }
        if (vis_word_lanes) {
            sb_printf(o, "            const uint8_t *const l0 = purr_table_column(t, cols, chunk, %du);\n"
                         "            const uint8_t *const l1 = purr_table_column(t, cols, chunk, %du);\n"
                         "            for (uint32_t r = 0; r < n; r++) {\n"
                         "                if (!whole && purr_row_gone(&ent[r])) continue;\n%s"
                         "                uint32_t pair[2];\n"
                         "                memcpy(&pair[0], l0 + (size_t)r * 4u, 4u);\n"
                         "                memcpy(&pair[1], l1 + (size_t)r * 4u, 4u);\n"
                         "                int64_t id;\n"
                         "                memcpy(&id, pair, sizeof id);\n"
                         "                if (id < 0) return true;\n"
                         "            }\n",
                      (unsigned)col, (unsigned)(col + 1), vis_sparse ? "                if (!pres[r]) continue;\n" : "");
        } else {
            sb_printf(o, "            const uint32_t first = chunk << cols->shift;\n"
                         "            for (uint32_t r = 0; r < n; r++) {\n"
                         "                if (!whole && purr_row_gone(&ent[r])) continue;\n%s"
                         "                Visibility vis = {0};\n"
                         "                if (purr_load_Visibility_at(w, (purr_location){%du, first + r}, &vis) && vis.group.id < 0) return true;\n"
                         "            }\n",
                      vis_sparse ? "                if (!pres[r]) continue;\n" : "", (unsigned)a);
        }
        sb_put(o, "        }\n    }\n");
    }
    sb_put(o, "    return false;\n}\n\n"
              "PURR_HELPER bool purr_visibility_client_hidden(const purr_world *w, purr_entity e)\n{\n");
    if (!any_vis_arch) {
        sb_put(o, "    (void)w;\n    (void)e;\n    return false;\n}\n\n"
                  "PURR_HELPER bool purr_visibility_client_hidden_at(const purr_world *w, const purr_entity e, const purr_location loc,\n"
                  "                                                  purr_visibility_walk *walk)\n{\n"
                  "    (void)w;\n    (void)e;\n    (void)loc;\n    (void)walk;\n    return false;\n}\n\n");
    } else {
        sb_put(o, "    const purr_location loc = purr_entity_location(&w->entities, e);\n"
                  "    if (loc.archetype == PURR_ARCHETYPE_NONE) return false;\n"
                  "    Visibility visibility = {0};\n"
                  "    const purr_entity scene = purr_visibility_scene_at(w, loc);\n"
                  "    if (!purr_entity_is_null(scene) && !purr_entity_equal(scene, e) && purr_load_Visibility(w, scene, &visibility)\n"
                  "        && visibility.group.id < 0) return true;\n"
                  "    return loc.archetype < PURR_ARCHETYPE_COUNT && purr_comp_col_Visibility[loc.archetype] != UINT16_MAX\n"
                  "        && purr_load_Visibility_at(w, loc, &visibility) && visibility.group.id < 0;\n}\n\n"
                  "PURR_HELPER bool purr_visibility_client_hidden_at(const purr_world *w, const purr_entity e, const purr_location loc,\n"
                  "                                                  purr_visibility_walk *walk)\n{\n"
                  "    const purr_entity scene = purr_visibility_scene_at(w, loc);\n"
                  "    if (!purr_entity_is_null(scene) && !purr_entity_equal(scene, e)) {\n"
                  "        if (!purr_entity_equal(scene, walk->scene)) {\n"
                  "            Visibility root = {0};\n            walk->scene = scene;\n"
                  "            const bool rooted = purr_load_Visibility(w, scene, &root);\n"
                  "            walk->scene_group = rooted ? root.group.id : 0;\n"
                  "            walk->audience = rooted && root.group.id < 0 ? (Audience){0} : PURR_AUDIENCE_ALL;\n"
                  "        }\n        if (walk->scene_group < 0) return true;\n    }\n"
                  "    if (loc.archetype >= PURR_ARCHETYPE_COUNT || purr_comp_col_Visibility[loc.archetype] == UINT16_MAX) return false;\n"
                  "    Visibility visibility = {0};\n"
                  "    return purr_load_Visibility_at(w, loc, &visibility) && visibility.group.id < 0;\n}\n\n");
    }
    sb_put(o, "PURR_HELPER bool purr_visibility_entity(const purr_world *w, purr_entity e, purr_player_id player)\n{\n"
              "    if (w->purr_visibility_state.client) return purr_entity_alive(&w->entities, e) && !purr_visibility_client_hidden(w, e);\n"
              "    return purr_audience_contains(purr_visibility_audience(w, e, -1), player);\n}\n\n"
              "// purr_visibility_entity for a live entity at `loc`, in a walk over many (its scene's root and the directory\n"
              "// found once for the rows that share them): the same answer, without looking the entity up\n"
              "PURR_HELPER bool purr_visibility_entity_at(const purr_world *w, const purr_entity e, const purr_location loc,\n"
              "                                          const purr_player_id player, purr_visibility_walk *walk)\n{\n"
              "    if (w->purr_visibility_state.client) return !purr_visibility_client_hidden_at(w, e, loc, walk);\n"
              "    Visibility visibility;\n    memset(&visibility, 0, sizeof visibility);\n"
              "    bool has = false;\n    int64_t groups[2];\n"
              "    return purr_audience_contains(purr_visibility_base_at(w, e, loc, &visibility, &has, walk, groups), player);\n}\n\n"
              "// What purr_visibility_entity says of an entity for every player, worked out once for a loop over them all: an\n"
              "// audience is a walk to the entity, its scene and their groups, which asking for each player walked again\n"
              "typedef struct purr_visibility_seers {\n    bool client;\n    bool seen;\n    Audience audience;\n} purr_visibility_seers;\n\n"
              "PURR_HELPER purr_visibility_seers purr_visibility_seers_of(const purr_world *w, const purr_entity e)\n{\n"
              "    purr_visibility_seers s;\n    memset(&s, 0, sizeof s);\n"
              "    s.client = w->purr_visibility_state.client != 0;\n"
              "    if (s.client) s.seen = purr_entity_alive(&w->entities, e) && !purr_visibility_client_hidden(w, e);\n"
              "    else s.audience = purr_visibility_audience(w, e, -1);\n"
              "    return s;\n}\n\n"
              "PURR_HELPER bool purr_visibility_seer(const purr_visibility_seers *s, const purr_player_id player)\n{\n"
              "    return s->client ? s->seen : purr_audience_contains(s->audience, player);\n}\n\n"
              "PURR_HELPER bool purr_visibility_component(const purr_world *w, purr_entity e, uint32_t component, purr_player_id player)\n{\n"
              "    if (w->purr_visibility_state.client) return purr_client_has_component(w, e, component) && !purr_visibility_client_hidden(w, e);\n"
              "    return purr_client_has_component(w, e, component) && purr_audience_contains(purr_visibility_audience(w, e, (int32_t)component), player);\n}\n\n"
              "bool purr_world_visible(const purr_world *w, purr_entity e, purr_player_id player)\n{\n"
              "    purr_text_use((purr_heaps *)&w->heap, NULL);\n    return purr_visibility_entity(w, e, player);\n}\n\n"
              "bool purr_world_component_visible(const purr_world *w, purr_entity e, uint32_t component, purr_player_id player)\n{\n"
              "    purr_text_use((purr_heaps *)&w->heap, NULL);\n    return purr_visibility_component(w, e, component, player);\n}\n\n");
}
