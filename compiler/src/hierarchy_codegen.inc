// Whether a link of this build's worlds only ever names entities born no later than the last one its world's
// table made (purr_entities.key_clock, the greatest birth of a keyed entity). A link is made between two entities
// that are alive (set_parent_now refuses any other), and a match entity is made by purr_entity_create_key, at the
// world's clock, which is the table's from then on. So a world from bytes that names a younger entity in a link
// is none any build made, and is refused (purr_parents_fit), and what follows from it is what lets a delta's
// check pass over the entities spawned since its base: no link the base has can name one of them. Not where
// entities are put in a table as they are (purr_entity_install: a sharded game's, and a client's of a game with
// projections), which leaves the table's clock alone: there every link is asked about, as before.
static bool links_dated(const program *prog)
{
    return !prog->shard_state && !prog->visibility_state;
}

// purr_parents_fit_from: purr_parents_fit (below) of a world taken as a delta, where only what the delta changed
// is held again. `pairs`: the build holds a link by its two ends (program.above_settled), else by its child's alone.
//
// Why that is enough. Say a world fits where purr_parents_fit takes it: each live link of its hierarchy whose
// parent is alive in an archetype that lifts has its child gone, or in an archetype the build's tables put under
// the parent's. Every world a process holds fits, by how it came to be:
//   - made by this build's code, from a start and its ticks: no site makes another link (derive_under and
//     derive_above in check.c), which a build that checks holds at every tick's end (PURR_PARENT_CHECKS);
//   - taken whole from bytes (purr_world_unpack: a save, the world a reload or a migration carries over, a
//     recording's kept tick, a checkpoint, a shard's recovery): held whole, by purr_parents_fit;
//   - taken as a delta with no base (purr_world_unpack_delta with NULL: how a recording keeps its worlds, and
//     a client's first world where it has none to build it from): the bytes say a whole world and nothing of
//     it was held before, so it is held whole;
//   - a copy of one that fits (purr_world_copy: a rollback's restore is a copy, and no unpack);
//   - taken as a delta from a base, by this function. The base is a world of this process, so one of these:
//     a session's is its own world at the tick whose pages' hashes it answered with, the match as this build's
//     code started it, or the world its host gave it as the last it had (base_for and purr_client_create in
//     engine/src/session.c). A world a game's or a host's own C wrote by hand is that C's to keep fitting.
// (A client of a game with projections takes its worlds another way, purr_client_unpack_state, and neither
// function holds them: its world is the server's with entities left out.)
//
// Given a base that fits, a link of the taken world fits where both of these hold:
//   - its entry among the hierarchy's entries is the base's entry at the same place, live, with the same child
//     and the same parent: a link the base has, which fit there;
//   - purr_entities_placed_since names neither its child nor its parent. An entity it doesn't name that is alive
//     here in one of the build's archetypes is alive in the base in the same slot, in the same archetype or in
//     one a move from which changes nothing (below); a key is in one slot of a table and a location is read
//     from its slot, so the base says the same of it. An end that isn't alive here, or is in no archetype yet,
//     makes its link fit whatever the base had.
// Every other live link is looked up as purr_parents_fit looks it up: one whose entry is new or changed (a link
// made, or to another parent), and one whose child or parent was spawned since the base, came back from away,
// is in another slot, or moved between archetypes that are apart. So it takes the worlds purr_parents_fit
// takes, of those whose base fits; a build that checks runs both and stops where they differ.
//
// Which moves are apart. An entity goes from archetype A to archetype B with its links as they were. As a
// parent, the links to it still fit where B doesn't lift, or A lifted and every archetype that can be under A
// can be under B. As a child, its link still fits where every archetype that lifts and can have A under it can
// have B under it. A move that is both changes nothing a link is held by, and its entity isn't named; `apart`
// has a bit for each move that isn't. This build's code makes none of those (in the reckoning an entity goes
// on to every archetype Add and Remove can move it to, keeping its parent and its children); bytes can.
//
// How it finds a moved entity's children with no list of them. The entries are gone through once, in their own
// order and by their own bytes: never by the map's index or the siblings' links, which bytes from elsewhere need
// not have kept true. A chunk of entries the delta left alone is the base's own page (purr_list_view_shared)
// and is passed over in one comparison where no entity was placed; where some were, each entry asks the set of
// them for its child, and for its parent once for a run of links to it. A delta that places more entities than
// the world has links is held whole (purr_entities_placed_since stops counting there): the set would cost more
// than the lookups it saves.
static void gen_parents_fit_from(gen *g, const char *map, const bool pairs)
{
    const program *prog = g->prog;
    const bool dated = links_dated(prog);
    const int n = prog->archetypes.count, words = (n + 63) / 64, wide = (MAX_ARCHETYPES + 63) / 64;
    sb *o = &g->c;
    // What can be under each archetype, and which archetypes that lift each can be under: a link is held by
    // these (by the child's archetype alone, the same set under every parent)
    uint64_t *children = arena_alloc(((size_t)n * (size_t)words + 1u) * sizeof *children);
    uint64_t *lifters = arena_alloc(((size_t)n * (size_t)words + 1u) * sizeof *lifters);
    for (int p = 0; p < n; p++) {
        for (int a = 0; a < n; a++) {
            const bool can = pairs ? (prog->parents[(size_t)a * (size_t)wide + (size_t)(p / 64)] >> (p % 64) & 1u) != 0
                                   : prog->under.items[a] != 0;
            if (!can) continue;
            children[(size_t)p * (size_t)words + (size_t)(a / 64)] |= (uint64_t)1 << (a % 64);
            if (prog->lifts.items[p]) lifters[(size_t)a * (size_t)words + (size_t)(p / 64)] |= (uint64_t)1 << (p % 64);
        }
    }
    // For tests and measurements (a build that says PURR_PARENT_STATS; no other has it): the deltas held by what they
    // changed, those held whole, the links one of the first looked up, and the nanoseconds unpacks spent holding
    sb_put(o, "#ifdef PURR_PARENT_STATS\nuint64_t purr_parents_stats[4];\n#endif\n"
              "PURR_HELPER bool purr_parents_fit_from(const purr_world *w, const purr_world *base)\n{\n"
              "    if (!base) return purr_parents_fit(w, true); // Nothing of it was held before\n"
              "    static const uint8_t lifts[] = {");
    for (int a = 0; a < n; a++) sb_printf(o, "%s%d", a ? ", " : "", prog->lifts.items[a] ? 1 : 0);
    if (pairs) {
        sb_printf(o, "};\n    static const uint64_t children[][%d] = {", words);
        for (int p = 0; p < n; p++) {
            sb_put(o, p ? ", {" : "{");
            for (int k = 0; k < words; k++) sb_printf(o, "%s0x%llxull", k ? ", " : "", (unsigned long long)children[(size_t)p * (size_t)words + (size_t)k]);
            sb_put(o, "}");
        }
    } else {
        sb_put(o, "};\n    static const uint8_t under[] = {");
        for (int a = 0; a < n; a++) sb_printf(o, "%s%d", a ? ", " : "", prog->under.items[a] ? 1 : 0);
    }
    sb_printf(o, "};\n    // For each archetype an entity was in, the archetypes a move to which changes what a link of it is held by\n"
                 "    static const uint64_t apart[][%d] = {", words);
    for (int a = 0; a < n; a++) {
        sb_put(o, a ? ", {" : "{");
        for (int k = 0; k < words; k++) {
            uint64_t bits = 0;
            for (int b = k * 64; b < n && b < (k + 1) * 64; b++) {
                if (b == a) continue;
                bool parent_same = !prog->lifts.items[b], child_same = true;
                if (!parent_same && prog->lifts.items[a]) {
                    parent_same = true;
                    for (int j = 0; parent_same && j < words; j++) {
                        parent_same = !(children[(size_t)a * (size_t)words + (size_t)j] & ~children[(size_t)b * (size_t)words + (size_t)j]);
                    }
                }
                for (int j = 0; child_same && j < words; j++) {
                    child_same = !(lifters[(size_t)a * (size_t)words + (size_t)j] & ~lifters[(size_t)b * (size_t)words + (size_t)j]);
                }
                if (!parent_same || !child_same) bits |= (uint64_t)1 << (b % 64);
            }
            sb_printf(o, "%s0x%llxull", k ? ", " : "", (unsigned long long)bits);
        }
        sb_put(o, "}");
    }
    sb_printf(o, "};\n    purr_heaps *const saved_match = purr_world_heaps[PURR_IN_MATCH];\n"
                 "    purr_heaps *const saved_local = purr_world_heaps[PURR_IN_LOCAL];\n"
                 "    purr_list_view was, entries; // The base's links and this world's, each read through its own heap\n"
                 "    purr_text_use((purr_heaps *)(uintptr_t)&base->heap, saved_local);\n"
                 "    purr_list_view_find(&was, base->purr_hierarchy.nodes.entries, sizeof(purr_map%s_entry));\n"
                 "    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, saved_local);\n"
                 "    purr_list_view_find(&entries, w->purr_hierarchy.nodes.entries, sizeof(purr_map%s_entry));\n"
                 "    purr_placed placed = {0};\n"
                 "    const bool whole = entries.count && (%s!purr_entities_placed_since(&w->entities, &base->entities, apart[0], %du, %s, entries.count, &placed));\n"
                 "    bool fits = true;\n"
                 "    purr_entity above = {0}; // The parent asked of last: one parent's children are mostly side by side\n"
                 "    bool above_placed = false;\n"
                 "    const purr_map%s_entry *entry = NULL, *before = NULL; // The entry at i, and the base's at the same place\n"
                 "    for (uint32_t i = 0, run = 0; fits && !whole && i < entries.count; i++) {\n"
                 "        if (run) { // On in a run of entries that are the base's own memory\n"
                 "            before = ++entry;\n"
                 "        } else {\n"
                 "            run = purr_list_view_shared(&entries, &was, i, sizeof(purr_map%s_entry));\n"
                 "            if (run && !placed.count) { // Nothing was placed: the base's own links, all of the run\n"
                 "                i += run - 1u;\n                run = 0;\n                continue;\n            }\n"
                 "            entry = purr_list_view_at(&entries, i, sizeof *entry);\n"
                 "            before = run ? entry : purr_list_view_at(&was, i, sizeof *before);\n"
                 "            if (!run) run = 1u;\n"
                 "        }\n"
                 "        run--;\n"
                 "        if (!purr_map_live(entry) || purr_entity_is_null(entry->value.parent)) continue;\n"
                 "        bool held = before == entry || (before && purr_map_live(before) && purr_entity_equal(before->key, entry->key)\n"
                 "            && purr_entity_equal(before->value.parent, entry->value.parent)); // The base's own link\n"
                 "        if (held && placed.count) {\n"
                 "            if (!purr_entity_equal(entry->value.parent, above)) {\n"
                 "                above = entry->value.parent;\n"
                 "                above_placed = purr_placed_has(&placed, above);\n"
                 "            }\n"
                 "            held = !above_placed && !purr_placed_has(&placed, entry->key); // ...of two entities where they were\n"
                 "        }\n"
                 "        if (held) continue;\n"
                 "#ifdef PURR_PARENT_STATS\n        purr_parents_stats[2]++;\n#endif\n"
                 "%s"
                 "        const purr_location parent = purr_entity_location(&w->entities, entry->value.parent);\n"
                 "        if (parent.archetype >= %du || !lifts[parent.archetype]) continue; // Gone, or nothing is read through it\n"
                 "        const purr_location child = purr_entity_location(&w->entities, entry->key);\n"
                 "        if (child.archetype >= %du || %s) continue;\n"
                 "        purr_debug_log(\"purr: this world is from another build and can't be used: it has an entity under a \"\n"
                 "                       \"parent this build never puts it under\");\n"
                 "        fits = false;\n    }\n"
                 "    purr_text_use(saved_match, saved_local);\n"
                 "    purr_placed_free(&placed);\n"
                 "#ifdef PURR_PARENT_STATS\n    purr_parents_stats[whole ? 1 : 0]++;\n#endif\n"
                 "    if (whole) return purr_parents_fit(w, true);\n"
                 "#ifdef PURR_PARENT_CHECKS\n"
                 "    // A build that checks holds the world whole too: the two say the same of a world whose base fits\n"
                 "    if (purr_parents_fit(base, false) && purr_parents_fit(w, false) != fits) {\n"
                 "        fprintf(stderr, \"purr: a world taken as a delta was %%s by what the delta changed and %%s whole \"\n"
                 "                        \"(PURR_PARENT_CHECKS): report this as a purrc bug\\n\", fits ? \"taken\" : \"refused\", fits ? \"refused\" : \"taken\");\n"
                 "        abort();\n    }\n"
                 "#endif\n"
                 "    return fits;\n}\n\n",
              map, map, dated ? "base->entities.key_clock > w->entities.key_clock || " : "", n, dated ? "base->entities.key_clock" : "UINT64_MAX", map, map,
              dated ? "        if (entry->key.birth > w->entities.key_clock || entry->value.parent.birth > w->entities.key_clock) {\n"
                      "            purr_debug_log(\"purr: this world is damaged and can't be used: it links to an entity it never made\");\n"
                      "            fits = false;\n            continue;\n        }\n" : "",
              n, n,
              pairs ? "(children[parent.archetype][child.archetype >> 6] >> (child.archetype & 63u) & 1u)" : "under[child.archetype]");
}

// What is under an entity, for world.ChildCount, Child, FirstChild and NextSibling (check.c), written only for a world
// whose code asks: a game that never does has the C it had. No state is new: each entity's node already keeps its
// parent, its first child and its two siblings, and set_parent_now puts a child given a parent before the others
// (`first`). So the links have a parent's newest child first, and Unity's order, the first given first, is theirs
// from the end: Unity's first child is the last of the links, and the one after a child is the one before it in them
// (`previous`). A walk costs the entity's children and no more. Each call ends whatever links a world holds: the walks
// are bounded by the world's slots, as the others here are, and FirstChild gives a child only where the links end
// after it. A game's own loop, `for (c = FirstChild(e); c != default; c = NextSibling(c))`, ends too, with no bound
// in it: NextSibling steps back from a child only where the one before names it as the one after, as every list
// set_parent_now and hierarchy_unlink leave does. So no child is met twice. Were the walk L, c1, ..., cj to meet ci
// again (i < j, ci the first met twice), then ci's next is c(i-1) and cj's is c(j-1), one child met twice before; or
// i is 0, and cj's next is c(j-1) where L's is none. Links from bytes, which the intake check doesn't hold (they are
// entities, not blocks), and a shard's ghosts, whose links are records of other ticks, can
// name anything: the walk ends early there.
//
// A walk finds the lists the links are in once (purr_map_view), as nothing in it changes them: PURR_LINKS(at) is the node of an
// entity, and holds none for one without links.
static void gen_children(gen *g, const bool local, const char *map, const char *state)
{
    if (!g->prog->children_asked[local]) return;
    const char *p = world_prefix(local), *w = world_type(local);
    sb_printf(&g->c, "#define PURR_LINKS(at) purr_map%s_cget(&links, w->%s.nodes, at)\n", map, state);
    sb_printf(&g->c, "PURR_HELPER int32_t %schild_count(const %s *w, purr_entity e)\n{\n"
                     "    if (!purr_entity_alive(&w->entities, e)) return 0;\n"
                     "    purr_map_view links;\n    purr_map_view_none(&links);\n"
                     "    const uint32_t slots = purr_entity_slots_used(&w->entities);\n"
                     "    uint32_t count = 0;\n"
                     "    for (purr_entity at = PURR_LINKS(e).first; !purr_entity_is_null(at) && count < slots; at = PURR_LINKS(at).next) count++;\n"
                     "    return (int32_t)count;\n}\n\n", p, w);
    // Unity's GetChild(index); no entity for an index out of range, where Unity throws
    sb_printf(&g->c, "PURR_HELPER purr_entity %schild_at(const %s *w, purr_entity e, int32_t index)\n{\n"
                     "    const int32_t count = %schild_count(w, e);\n"
                     "    if (index < 0 || index >= count) return (purr_entity){0};\n"
                     "    purr_map_view links;\n    purr_map_view_none(&links);\n"
                     "    purr_entity at = PURR_LINKS(e).first;\n"
                     "    for (int32_t i = count - 1; i > index; i--) at = PURR_LINKS(at).next;\n"
                     "    return at;\n}\n\n", p, w, p);
    sb_printf(&g->c, "PURR_HELPER purr_entity %sfirst_child(const %s *w, purr_entity e)\n{\n"
                     "    if (!purr_entity_alive(&w->entities, e)) return (purr_entity){0};\n"
                     "    purr_map_view links;\n    purr_map_view_none(&links);\n"
                     "    purr_entity at = PURR_LINKS(e).first;\n"
                     "    for (uint32_t left = purr_entity_slots_used(&w->entities); !purr_entity_is_null(at) && left; left--) {\n"
                     "        const purr_entity next = PURR_LINKS(at).next;\n"
                     "        if (purr_entity_is_null(next)) return at;\n"
                     "        at = next;\n"
                     "    }\n"
                     "    return (purr_entity){0};\n}\n\n", p, w);
    sb_printf(&g->c, "PURR_HELPER purr_entity %snext_sibling(const %s *w, purr_entity e)\n{\n"
                     "    if (!purr_entity_alive(&w->entities, e)) return (purr_entity){0};\n"
                     "    purr_map_view links;\n    purr_map_view_none(&links);\n"
                     "    const purr_entity before = PURR_LINKS(e).previous;\n"
                     "    if (purr_entity_is_null(before) || !purr_entity_equal(PURR_LINKS(before).next, e)) return (purr_entity){0};\n"
                     "    return before;\n}\n\n", p, w);
    // world.NextUnder(root, e, down): the entity after `e` depth first under `root`, a child before the one after it.
    // It takes a child only where the child names the entity it is under as its parent, and never `root`, and goes up
    // no further than the world has slots
    if (g->prog->under_asked[local]) {
        sb_printf(&g->c, "PURR_HELPER purr_entity %snext_under(const %s *w, purr_entity root, purr_entity e, bool down)\n{\n"
                         "    if (!purr_entity_alive(&w->entities, e)) return (purr_entity){0};\n"
                         "    purr_map_view links;\n    purr_map_view_none(&links);\n"
                         "    const uint32_t slots = purr_entity_slots_used(&w->entities);\n"
                         "    purr_hierarchy_node node = PURR_LINKS(e);\n"
                         "    purr_entity at = down ? node.first : (purr_entity){0};\n"
                         "    for (uint32_t left = slots; !purr_entity_is_null(at) && left; left--) {\n"
                         "        const purr_hierarchy_node child = PURR_LINKS(at);\n"
                         "        if (purr_entity_is_null(child.next)) {\n"
                         "            if (purr_entity_equal(child.parent, e) && !purr_entity_equal(at, root) && purr_entity_alive(&w->entities, at)) return at;\n"
                         "            break;\n        }\n"
                         "        at = child.next;\n"
                         "    }\n"
                         "    at = e;\n"
                         "    for (uint32_t left = slots; left && !purr_entity_equal(at, root); left--) {\n"
                         "        const purr_entity before = node.previous, above = node.parent;\n"
                         "        if (!purr_entity_is_null(before) && !purr_entity_equal(before, root) && purr_entity_alive(&w->entities, before)) {\n"
                         "            const purr_hierarchy_node beside = PURR_LINKS(before);\n"
                         "            if (purr_entity_equal(beside.next, at) && purr_entity_equal(beside.parent, above)) return before;\n"
                         "        }\n"
                         "        if (purr_entity_is_null(above) || !purr_entity_alive(&w->entities, above)) break;\n"
                         "        at = above;\n"
                         "        node = PURR_LINKS(at);\n"
                         "    }\n"
                         "    return (purr_entity){0};\n}\n\n", p, w);
    }
    sb_put(&g->c, "#undef PURR_LINKS\n\n");
}

// Private generated hierarchy helpers. All retained links are values in the
// owning world's heap; scratch ancestor chains never escape a call.
static const char CHAIN_FROM[] = "", CHAIN_END[] = "";

static void gen_hierarchy(gen *g)
{
    static const char *const lines[] = {
        "",
        "PURR_HELPER void @P@destroy_leaf(@W@ *w, purr_entity e);",
        "PURR_HELPER purr_hierarchy_node @P@hierarchy_get(const @W@ *w, purr_entity e)",
        "{",
        "    return purr_map@M@_get(w->@S@.nodes, e);",
        "}",
        "PURR_HELPER void @P@hierarchy_put(@W@ *w, purr_entity e, purr_hierarchy_node n)",
        "{",
        "    if (purr_entity_is_null(n.parent) && purr_entity_is_null(n.first)",
        "        && purr_entity_is_null(n.next) && purr_entity_is_null(n.previous)) {",
        "        (void)purr_map@M@_remove(&w->@S@.nodes, e, @WHERE@);",
        "    } else purr_map@M@_set(&w->@S@.nodes, e, n, @WHERE@);",
        "}",
        "PURR_HELPER purr_entity @P@parent_of(const @W@ *w, purr_entity e)",
        "{",
        "    if (!purr_entity_alive(&w->entities, e)) return (purr_entity){0};",
        "    return @P@hierarchy_get(w, e).parent;",
        "}",
        "PURR_HELPER bool @P@matrix_finite(purr_float4x4 m)",
        "{",
        "    const purr_float4 c[4] = {m.c0, m.c1, m.c2, m.c3};",
        "    for (int i = 0; i < 4; i++) {",
        "        if (!purr_is_finite_f(c[i].x) || !purr_is_finite_f(c[i].y)",
        "            || !purr_is_finite_f(c[i].z) || !purr_is_finite_f(c[i].w)) return false;",
        "    }",
        "    return true;",
        "}",
        // The product, root to leaf, of the Transforms an entity and its ancestors hold (after the anchor of its
        // root, where a projection gave it one), and whether there was any. One that holds none contributes
        // nothing, and nothing is multiplied by an identity that stands for none: the first is taken as it is.
        // The matrix, the turn (purr_turn), or both: what its caller has a place for.
        // (Written twice where code that runs may hold a copy of one it has changed: transform_chain_held takes that copy
        // where it comes to it, and the row of any other)
        CHAIN_FROM,
        "PURR_HELPER bool @P@transform_chain@HELD@(const @W@ *w, @BOUND@purr_entity e, purr_float4x4 *matrix, purr_turn *turn)",
        "{",
        "    purr_float4x4 result = purr_identity_f4x4();",
        "    purr_turn turned = purr_turn_none();",
        "    bool any = false;",
        "    if (matrix) *matrix = result;",
        "    if (turn) *turn = turned;",
        "    if (!purr_entity_alive(&w->entities, e)) return false;",
        "    if (purr_entity_is_null(@P@parent_of(w, e))) {",
        "        @ROOT_ANCHOR@",
        "        @T@ t;",
        "        if (@COPY@purr_load_@T@(w, e, &t)) {",
        "            const purr_quaternion local = purr_normalize_q(t.localRotation);",
        "            if (matrix) {",
        "                const purr_float4x4 localMatrix = purr_trs_f4x4(t.localPosition, local, t.localScale);",
        "                result = any ? purr_mul_f4x4(result, localMatrix) : localMatrix;",
        "            }",
        "            if (turn) turned = any ? purr_turn_under(turned, purr_turn_of(local, t.localScale)) : purr_turn_of(local, t.localScale);",
        "            any = true;",
        "        }",
        "        if (matrix) *matrix = result;",
        "        if (turn) *turn = turned;",
        "        return any;",
        "    }",
        "    uint32_t count = 0;",
        "    const uint32_t slots = purr_entity_slots_used(&w->entities); // A bound only: a chain that ends has fewer",
        "    for (purr_entity at = e; !purr_entity_is_null(at); at = @P@parent_of(w, at)) {",
        "        if (!purr_entity_alive(&w->entities, at) || count >= slots) {",
        "            fprintf(stderr, \"purr: invalid transform hierarchy\\n\");",
        "            return false;",
        "        }",
        "        count++;",
        "    }",
        "    if ((uint64_t)count * sizeof(purr_entity) > SIZE_MAX) return false;",
        "    const uint64_t mark = purr_scratch_mark();",
        "    purr_entity *chain = purr_scratch_memory((size_t)count * sizeof(*chain));",
        "    purr_entity at = e;",
        "    for (uint32_t i = 0; i < count; i++) { chain[i] = at; at = @P@parent_of(w, at); }",
        "    @CHAIN_ANCHOR@",
        "    for (uint32_t i = count; i-- > 0;) {",
        "        @T@ t;",
        "        if (!(@COPY_AT@purr_load_@T@(w, chain[i], &t))) continue;",
        "        const purr_quaternion local = purr_normalize_q(t.localRotation);",
        "        if (matrix) {",
        "            const purr_float4x4 localMatrix = purr_trs_f4x4(t.localPosition, local, t.localScale);",
        "            result = any ? purr_mul_f4x4(result, localMatrix) : localMatrix;",
        "        }",
        "        if (turn) turned = any ? purr_turn_under(turned, purr_turn_of(local, t.localScale)) : purr_turn_of(local, t.localScale);",
        "        any = true;",
        "    }",
        "    purr_scratch_reset(mark);",
        "    if (matrix) *matrix = result;",
        "    if (turn) *turn = turned;",
        "    return any;",
        "}",
        // Where it puts the entity: the matrix's last column, c3.xyz, of which one under nothing is its localPosition as
        // it stands. No matrix is made for that, nor its rotation normalized
        "PURR_HELPER purr_float3 @P@world_point@HELD@(const @W@ *w, @BOUND@purr_entity e)",
        "{",
        "    @T@ t;",
        "    if (purr_entity_alive(&w->entities, e) && purr_entity_is_null(@P@hierarchy_get(w, e).parent)@NO_ANCHOR@",
        "        && (@COPY@purr_load_@T@(w, e, &t))) return t.localPosition;",
        "    purr_float4x4 result;",
        "    (void)@P@transform_chain@HELD@(w, @GIVEN@e, &result, NULL);",
        "    return purr_column_xyz(result.c3);",
        "}",
        CHAIN_END,
        "PURR_HELPER purr_float4x4 @P@local_to_world(const @W@ *w, purr_entity e)",
        "{",
        "    purr_float4x4 result;",
        "    (void)@P@transform_chain(w, e, &result, NULL);",
        "    return result;",
        "}",
        "PURR_HELPER void @P@hierarchy_unlink(@W@ *w, purr_entity e)",
        "{",
        "    purr_hierarchy_node n = @P@hierarchy_get(w, e);",
        "    if (!purr_entity_is_null(n.parent)) {",
        "        purr_hierarchy_node p = @P@hierarchy_get(w, n.parent);",
        "        if (purr_entity_equal(p.first, e)) p.first = n.next;",
        "        @P@hierarchy_put(w, n.parent, p);",
        "    }",
        "    if (!purr_entity_is_null(n.previous)) {",
        "        purr_hierarchy_node previous = @P@hierarchy_get(w, n.previous);",
        "        previous.next = n.next;",
        "        @P@hierarchy_put(w, n.previous, previous);",
        "    }",
        "    if (!purr_entity_is_null(n.next)) {",
        "        purr_hierarchy_node next = @P@hierarchy_get(w, n.next);",
        "        next.previous = n.previous;",
        "        @P@hierarchy_put(w, n.next, next);",
        "    }",
        "    n.parent = n.next = n.previous = (purr_entity){0};",
        "    @P@hierarchy_put(w, e, n);",
        "}",
        "PURR_HELPER void @P@hierarchy_destroy(@W@ *w, purr_entity root)",
        "{",
        "    if (!purr_entity_alive(&w->entities, root)) return;",
        "    purr_entity at = root;",
        "    uint64_t left = (uint64_t)purr_entity_slots_used(&w->entities) * 2u + 1u;",
        "    while (left--) {",
        "        const purr_hierarchy_node n = @P@hierarchy_get(w, at);",
        "        if (!purr_entity_is_null(n.first) && purr_entity_alive(&w->entities, n.first)) { at = n.first; continue; }",
        "        const purr_entity parent = n.parent;",
        "        const bool last = purr_entity_equal(at, root);",
        "        @P@destroy_leaf(w, at);",
        "        @REMOVE_ANCHOR@",
        "        @P@hierarchy_unlink(w, at);",
        "        (void)purr_map@M@_remove(&w->@S@.nodes, at, @WHERE@);",
        "        if (last) return;",
        "        if (!purr_entity_alive(&w->entities, parent)) return;",
        "        at = parent;",
        "    }",
        "    fprintf(stderr, \"purr: invalid hierarchy while destroying descendants\\n\");",
        "}",
        "PURR_HELPER void @P@set_parent_now(@W@ *w, purr_entity child, purr_entity parent, bool keep)",
        "{",
        "    if (!purr_entity_alive(&w->entities, child)",
        "        || (!purr_entity_is_null(parent) && !purr_entity_alive(&w->entities, parent))) {",
        "        fprintf(stderr, \"purr: SetParent rejected: child or parent no longer exists\\n\"); return;",
        "    }",
        "    if (@P@scene_root(w, child) && !purr_entity_is_null(parent)) {",
        "        fprintf(stderr, \"purr: SetParent rejected: a loaded scene is an independent root\\n\"); return;",
        "    }",
        "    uint64_t left = (uint64_t)purr_entity_slots_used(&w->entities) + 1u;",
        "    for (purr_entity at = parent; !purr_entity_is_null(at); at = @P@parent_of(w, at)) {",
        "        if (!left-- || purr_entity_equal(at, child)) {",
        "            fprintf(stderr, \"purr: SetParent rejected: the parent is the child or one of its descendants\\n\"); return;",
        "        }",
        "    }",
        "    @SAME_PARENT@",
        "    @T@ changed = {0};",
        "    if (keep) {",
        "        if (!purr_load_@T@(w, child, &changed)) {",
        "            fprintf(stderr, \"purr: SetParent rejected: preserving world placement requires a Transform on the child\\n\"); return;",
        "        }",
        "        purr_float4x4 old, parentWorld;",
        "        purr_turn oldTurn, parentTurn;",
        "        (void)@P@transform_chain(w, child, &old, &oldTurn);",
        "        (void)@P@transform_chain(w, parent, &parentWorld, &parentTurn);",
        "        const purr_float4x4 inverseParent = purr_inverse_f4x4(parentWorld);",
        "        changed.localPosition = purr_transform_f4x4(inverseParent, purr_f3(old.c3.x, old.c3.y, old.c3.z));",
        "        changed.localRotation = purr_flipped_q(parentTurn.flips, purr_normalize_q(purr_mul_q(purr_inverse_q(parentTurn.rotation), oldTurn.rotation)));",
        "        const purr_float4x4 basis = purr_mul_f4x4(parentWorld,",
        "            purr_trs_f4x4(purr_f3(0, 0, 0), changed.localRotation, purr_f3(1, 1, 1)));",
        "        if (!@P@matrix_finite(inverseParent) || !@P@matrix_finite(basis)) {",
        "            fprintf(stderr, \"purr: SetParent rejected: the new parent has a singular or nonfinite world transform\\n\"); return;",
        "        }",
        "        // As long along each of its axes as it was, as Unity keeps lossyScale: what it's under may skew it another way",
        "        const purr_float4x4 axes = purr_trs_f4x4(purr_f3(0, 0, 0), oldTurn.rotation, purr_f3(1, 1, 1));",
        "        changed.localScale = purr_f3(purr_dot_f3(purr_column_xyz(axes.c0), purr_column_xyz(old.c0)) / purr_dot_f3(purr_column_xyz(axes.c0), purr_column_xyz(basis.c0)),",
        "                                     purr_dot_f3(purr_column_xyz(axes.c1), purr_column_xyz(old.c1)) / purr_dot_f3(purr_column_xyz(axes.c1), purr_column_xyz(basis.c1)),",
        "                                     purr_dot_f3(purr_column_xyz(axes.c2), purr_column_xyz(old.c2)) / purr_dot_f3(purr_column_xyz(axes.c2), purr_column_xyz(basis.c2)));",
        "        if (!@P@matrix_finite(purr_trs_f4x4(changed.localPosition, changed.localRotation, changed.localScale))) {",
        "            fprintf(stderr, \"purr: SetParent rejected: the resulting local transform is nonfinite\\n\"); return;",
        "        }",
        "    }",
        "    @CLEAR_ANCHOR@",
        "    const purr_entity oldScene = @P@scene_of(w, child);",
        "    const purr_entity newScene = purr_entity_is_null(parent) ? oldScene : @P@scene_of(w, parent);",
        "    @P@hierarchy_unlink(w, child);",
        "    purr_hierarchy_node n = @P@hierarchy_get(w, child);",
        "    n.parent = parent;",
        "    if (!purr_entity_is_null(parent)) {",
        "        purr_hierarchy_node p = @P@hierarchy_get(w, parent);",
        "        n.next = p.first;",
        "        if (!purr_entity_is_null(p.first)) {",
        "            purr_hierarchy_node first = @P@hierarchy_get(w, p.first);",
        "            first.previous = child;",
        "            @P@hierarchy_put(w, p.first, first);",
        "        }",
        "        p.first = child;",
        "        @P@hierarchy_put(w, parent, p);",
        "    }",
        "    @P@hierarchy_put(w, child, n);",
        "    if (keep) purr_store_@T@(w, child, &changed);",
        "    if (!purr_entity_equal(oldScene, newScene)) {",
        "        purr_entity at = child;",
        "        uint64_t remaining = (uint64_t)purr_entity_slots_used(&w->entities) * 3u + 1u;",
        "        while (remaining--) {",
        "            @P@set_scene(w, at, newScene);",
        "            purr_hierarchy_node current = @P@hierarchy_get(w, at);",
        "            if (!purr_entity_is_null(current.first)) { at = current.first; continue; }",
        "            while (!purr_entity_equal(at, child) && purr_entity_is_null(current.next)) {",
        "                if (!remaining) { fprintf(stderr, \"purr: invalid hierarchy while moving scene membership\\n\"); return; }",
        "                remaining--;",
        "                at = current.parent;",
        "                current = @P@hierarchy_get(w, at);",
        "            }",
        "            if (purr_entity_equal(at, child)) break;",
        "            at = current.next;",
        "        }",
        "    }",
        "}",
    };
    // The first three parts of a column of a matrix the walk up gives, taken from one walk (codegen.c, column_of_walk)
    if (g->prog->hierarchy[0] || g->prog->hierarchy[1]) {
        sb_put(&g->c, "PURR_HELPER purr_float3 purr_column_xyz(const purr_float4 column)\n{\n"
                      "    return (purr_float3){column.x, column.y, column.z};\n}\n"
                      "// A turn as what's around scales of these signs has it, and those signs with one more scale's\n"
                      "PURR_HELPER purr_quaternion purr_flipped_q(const purr_float3 flips, purr_quaternion q)\n{\n"
                      "    q.value.x *= flips.y * flips.z;\n    q.value.y *= flips.x * flips.z;\n    q.value.z *= flips.x * flips.y;\n    return q;\n}\n"
                      "PURR_HELPER purr_float3 purr_flipped_by(const purr_float3 flips, const purr_float3 scale)\n{\n"
                      "    return purr_f3(scale.x < 0.0f ? -flips.x : flips.x, scale.y < 0.0f ? -flips.y : flips.y, scale.z < 0.0f ? -flips.z : flips.z);\n}\n"
                      "PURR_HELPER purr_turn purr_turn_none(void)\n{\n    return (purr_turn){purr_identity_q(), purr_f3(1, 1, 1)};\n}\n"
                      "// The turn a Transform makes by itself, and the one of `under` beneath one with the turn `above`\n"
                      "PURR_HELPER purr_turn purr_turn_of(const purr_quaternion rotation, const purr_float3 scale)\n{\n"
                      "    return (purr_turn){rotation, purr_flipped_by(purr_f3(1, 1, 1), scale)};\n}\n"
                      "PURR_HELPER purr_turn purr_turn_under(const purr_turn above, const purr_turn under)\n{\n"
                      "    return (purr_turn){purr_normalize_q(purr_mul_q(above.rotation, purr_flipped_q(above.flips, under.rotation))),\n"
                      "                       purr_flipped_by(above.flips, under.flips)};\n}\n");
    }
    for (int side = 0; side < 2; side++) {
        const decl *state = g->prog->hierarchy[side];
        if (!state) continue;
        const decl *transform = side ? g->prog->transform->local_placement : g->prog->transform;
        sb map = {0};
        sb_printf(&map, "%d", state->fields.items[0].type.decl->index);
        const bool anchors = side == 0 && g->prog->visibility_state;
        sb remove_anchor = {0}, clear_anchor = {0}, same_parent = {0}, no_anchor = {0};
        if (!anchors) sb_printf(&same_parent, "if (purr_entity_equal(%sparent_of(w, child), parent)) return;", world_prefix(side != 0));
        if (anchors) {
            const int index = g->prog->visibility_state->fields.items[3].type.decl->index;
            sb_printf(&remove_anchor, "(void)purr_map%d_remove(&w->purr_visibility_state.anchors, at, PURR_IN_MATCH);", index);
            sb_printf(&clear_anchor, "(void)purr_map%d_remove(&w->purr_visibility_state.anchors, child, PURR_IN_MATCH);", index);
            sb_printf(&no_anchor, " && !purr_map%d_has(w->purr_visibility_state.anchors, e)", index);
            sb_printf(&same_parent, "if (purr_entity_equal(purr_parent_of(w, child), parent) && !purr_map%d_has(w->purr_visibility_state.anchors, child)) return;", index);
            sb_printf(&g->c, "PURR_HELPER bool purr_hierarchy_anchor(const purr_world *w, purr_entity e, purr_float4x4 *matrix, purr_turn *turn)\n{\n"
                       "    if (!purr_map%d_has(w->purr_visibility_state.anchors, e)) return false;\n"
                       "    const purr_visibility_anchor anchor = purr_map%d_get(w->purr_visibility_state.anchors, e);\n"
                       "    if (matrix) *matrix = anchor.matrix;\n    if (turn) *turn = (purr_turn){anchor.rotation, purr_column_xyz(anchor.flips)};\n    return true;\n}\n\n",
                      g->prog->visibility_state->fields.items[3].type.decl->index,
                      g->prog->visibility_state->fields.items[3].type.decl->index);
        }
        const char *const keys[] = {"@P@", "@W@", "@S@", "@M@", "@T@", "@WHERE@",
                                   "@ROOT_ANCHOR@", "@CHAIN_ANCHOR@",
                                   "@REMOVE_ANCHOR@", "@CLEAR_ANCHOR@", "@SAME_PARENT@", "@NO_ANCHOR@",
                                   "@HELD@", "@BOUND@", "@COPY_AT@", "@COPY@", "@GIVEN@"};
        const bool held = transform->world_held && transform->above_read;
        sb copy = {0}, copy_at = {0};
        sb_printf(&copy, "purr_bound_load_%s(bindings, w, e, &t) || ", type_cname(transform));
        sb_printf(&copy_at, "purr_bound_load_%s(bindings, w, chain[i], &t) || ", type_cname(transform));
        const char *values[] = {world_prefix(side != 0), world_type(side != 0), type_cname(state), map.data,
                                     type_cname(transform), world_where(side != 0),
            anchors ? "any = purr_hierarchy_anchor(w, e, &result, &turned);" : "",
            anchors ? "any = purr_hierarchy_anchor(w, chain[count - 1u], &result, &turned);" : "",
            anchors ? remove_anchor.data : "", anchors ? clear_anchor.data : "",
            same_parent.data, anchors ? no_anchor.data : "", "", "", "", "", ""};
        const size_t held_values = sizeof values / sizeof values[0] - 5u;
        gen_hierarchy_scenes(g, side != 0);
        size_t chain_from = 0;
        for (size_t i = 0; i < sizeof lines / sizeof lines[0]; i++) {
            const char *at = lines[i];
            if (at == CHAIN_FROM) { chain_from = i; continue; }
            if (at == CHAIN_END) {
                const bool again = held && !values[held_values][0];
                values[held_values] = again ? "_held" : "";
                values[held_values + 1u] = again ? "const purr_component_binding *bindings, " : "";
                values[held_values + 2u] = again ? copy_at.data : "";
                values[held_values + 3u] = again ? copy.data : "";
                values[held_values + 4u] = again ? "bindings, " : "";
                if (again) i = chain_from;
                continue;
            }
            while (*at) {
                int replacement = -1;
                for (size_t k = 0; k < sizeof keys / sizeof keys[0]; k++) if (strncmp(at, keys[k], strlen(keys[k])) == 0) { replacement = (int)k; break; }
                if (replacement < 0) sb_putn(&g->c, at++, 1);
                else { sb_put(&g->c, values[replacement]); at += strlen(keys[replacement]); }
            }
            sb_put(&g->c, "\n");
        }
        gen_children(g, side != 0, map.data, type_cname(state));
        // What is above an entity: its parent's chain, or its own anchor where a projection cut it from a hidden
        // parent. False where nothing above it holds a Transform, with the identity. Then a point in its parent's
        // space is the point in the world, bit for bit (parent_point): Transform.position is its localPosition.
        const char *prefix = world_prefix(side != 0);
        // The scale of an entity's Transform by itself, which is all world.ParentFlips goes by: a system that writes the
        // rest of those rows can run beside one that asks it (decl.row_scales)
        const int scale = side == 0 && g->prog->turns_asked[0] && comp_stored_count(g, transform->index) > 0 ? scale_lane(g->prog) : -1;
        if (scale >= 0) {
            sb_printf(&g->c, "PURR_HELPER bool purr_load_scale(const purr_world *w, purr_entity e, purr_float3 *scale)\n{\n"
                             "    const purr_location loc = purr_entity_location(&w->entities, e);\n"
                             "    if (loc.archetype >= PURR_ARCHETYPE_COUNT) return false;\n"
                             "    const uint16_t purr_col = purr_comp_col_%s[loc.archetype];\n"
                             "    if (purr_col == UINT16_MAX) return false;\n"
                             "    const purr_arch_desc *const purr_ad = &purr_arches[loc.archetype];\n"
                             "    const purr_table *const purr_t = (const purr_table *)(const void *)((const uint8_t *)w + purr_ad->table_offset);\n"
                             "    const size_t purr_off = (size_t)(loc.row & ((1u << purr_ad->shift) - 1u)) * 4u;\n"
                             "    purr_page *const *const purr_pages = &purr_t->pages[(loc.row >> purr_ad->shift) * purr_ad->col_count + purr_col + %du];\n"
                             "    memcpy(&scale->x, (const uint8_t *)purr_page_data(purr_pages[0]) + purr_off, 4);\n"
                             "    memcpy(&scale->y, (const uint8_t *)purr_page_data(purr_pages[1]) + purr_off, 4);\n"
                             "    memcpy(&scale->z, (const uint8_t *)purr_page_data(purr_pages[2]) + purr_off, 4);\n"
                             "    return true;\n}\n\n", type_cname(transform), scale);
        }
        for (int again = 0; again <= held; again++) {
            const char *of = again ? "_held" : "", *bound = again ? "const purr_component_binding *bindings, " : "", *given = again ? "bindings, " : "";
            const char *w = world_type(side != 0);
            sb_printf(&g->c, "PURR_HELPER bool %sparent_chain%s(const %s *w, %spurr_entity e, purr_float4x4 *matrix)\n{\n"
                             "    const purr_entity parent = %sparent_of(w, e);\n"
                             "    if (!purr_entity_is_null(parent)) return %stransform_chain%s(w, %sparent, matrix, NULL);\n"
                             "    *matrix = purr_identity_f4x4();\n", prefix, of, w, bound, prefix, prefix, of, given);
            if (anchors) sb_put(&g->c, "    if (purr_entity_alive(&w->entities, e)) return purr_hierarchy_anchor(w, e, matrix, NULL);\n");
            sb_printf(&g->c, "    return false;\n}\n\n"
                             "PURR_HELPER purr_float4x4 %sparent_to_world%s(const %s *w, %spurr_entity e)\n{\n"
                             "    purr_float4x4 result;\n    (void)%sparent_chain%s(w, %se, &result);\n    return result;\n}\n\n"
                             "PURR_HELPER purr_float3 %sparent_point%s(const %s *w, %spurr_entity e, purr_float3 point)\n{\n"
                             "    purr_float4x4 above;\n"
                             "    return %sparent_chain%s(w, %se, &above) ? purr_transform_f4x4(above, point) : point;\n}\n\n",
                      prefix, of, w, bound, prefix, of, given, prefix, of, w, bound, prefix, of, given);
            if (again) sb_printf(&g->c, "PURR_HELPER purr_float4x4 %slocal_to_world_held(const %s *w, const purr_component_binding *bindings, purr_entity e)\n{\n"
                                        "    purr_float4x4 result;\n"
                                        "    (void)%stransform_chain_held(w, bindings, e, &result, NULL);\n    return result;\n}\n\n", prefix, w, prefix);
            // The turn of what is above an entity (world.ParentTurn): its parent's chain without the matrices. And the
            // axes the scales in it flip alone (world.ParentFlips), whose order says nothing: no chain to keep
            if (!g->prog->turns_asked[side]) continue;
            sb_printf(&g->c, "PURR_HELPER purr_quaternion %sparent_turn%s(const %s *w, %spurr_entity e)\n{\n"
                             "    purr_turn turn = purr_turn_none();\n"
                             "    const purr_entity parent = %sparent_of(w, e);\n"
                             "    if (!purr_entity_is_null(parent)) (void)%stransform_chain%s(w, %sparent, NULL, &turn);\n", prefix, of, w, bound, prefix, prefix, of, given);
            if (anchors) sb_put(&g->c, "    else if (purr_entity_alive(&w->entities, e)) (void)purr_hierarchy_anchor(w, e, NULL, &turn);\n");
            // (from_flips: with `at`, its parent, known)
            sb_printf(&g->c, "    return turn.rotation;\n}\n\n"
                             "PURR_HELPER purr_float3 %sfrom_flips%s(const %s *w, %spurr_entity e, purr_entity at)\n{\n"
                             "    purr_float3 flips = purr_f3(1, 1, 1);\n"
                             "    for (uint32_t left = purr_entity_slots_used(&w->entities); !purr_entity_is_null(at); left--) {\n"
                             "        if (!left || !purr_entity_alive(&w->entities, at)) return purr_f3(1, 1, 1); // (transform_chain says so)\n",
                      prefix, of, w, bound);
            if (again) sb_printf(&g->c, "        %s held;\n", type_cname(transform));
            if (scale >= 0) sb_put(&g->c, "        purr_float3 scale;\n        ");
            else sb_printf(&g->c, "        %s t;\n        ", type_cname(transform));
            if (again) sb_printf(&g->c, "if (purr_bound_load_%s(bindings, w, at, &held)) flips = purr_flipped_by(flips, held.localScale);\n        else ", type_cname(transform));
            if (scale >= 0) sb_put(&g->c, "if (purr_load_scale(w, at, &scale)) flips = purr_flipped_by(flips, scale);\n");
            else sb_printf(&g->c, "if (purr_load_%s(w, at, &t)) flips = purr_flipped_by(flips, t.localScale);\n", type_cname(transform));
            sb_printf(&g->c, "%s        at = %sparent_of(w, at);\n    }\n", anchors ? "        e = at;\n" : "", prefix);
            if (!anchors) sb_put(&g->c, "    (void)e; // (What's at the top may be under one that's hidden, in a game that hides any)\n");
            if (anchors) sb_put(&g->c, "    purr_turn hidden;\n"
                                       "    if (purr_entity_alive(&w->entities, e) && purr_hierarchy_anchor(w, e, NULL, &hidden)) flips = purr_flipped_by(flips, hidden.flips);\n");
            sb_printf(&g->c, "    return flips;\n}\n\n"
                             "PURR_HELPER purr_float3 %sparent_flips%s(const %s *w, %spurr_entity e)\n{\n"
                             "    return %sfrom_flips%s(w, %se, %sparent_of(w, e));\n}\n\n", prefix, of, w, bound, prefix, of, given, prefix);
        }
        // The three above for the entity a system's row runs for, walked up once for the row (check.c,
        // settle_position_walks): the first ask makes purr_parent_chain's walk and the row keeps what it found.
        // The entity is the row's, so it is alive, which purr_parent_of looks up by its key each time and this
        // does not: a row's entity has a place in a table, and only an entity that is alive has (a build that
        // checks asks all the same, and stops where it isn't).
        // A run of rows (purr_above_run, which the system's rows function has and hands each row) finds the links
        // once: the entity's parent is read through the run's view of them, which is found again only when the
        // list may have changed (purr_map_find_in), where purr_hierarchy_get finds both of the map's lists for
        // every key. And where the run keeps (decl.row_keeps), what is above a parent is walked up for the first
        // row under it and is the next row's too while the parent is the same: nothing the walk reads is written
        // between the two. The matrix is the one the walk gave, so each row has the bits it had. It stays where
        // the run has it and the row reads it there (`shared`): a run whose every row has another parent copies
        // nothing a row walking for itself wouldn't.
        // purr_row_flat and purr_row_inverse: whether that matrix has no inverse, and its inverse, as the setter
        // of position asks them of purr_determinant_f4x4 and purr_inverse_f4x4, made once for the row, and once
        // for the rows under one parent where the run keeps: the same functions of the same matrix.
        bool alone = false;
        for (int i = 0; side == 0 && i < g->prog->systems.count; i++) alone |= g->prog->systems.items[i]->row_scales;
        // ...and of a row that asks for nothing but world.ParentFlips(this): no matrix, no turn, and no lane but the scales'
        if (alone) {
            sb_printf(&g->c, "PURR_HELPER purr_float3 purr_row_scales(purr_above_row *row, const purr_world *w, purr_entity e)\n{\n"
                             "    if (row->known) return row->turn.flips;\n"
                             "    purr_above_run *const run = row->run;\n"
                             "    const purr_entity parent = run ? purr_map%s_cget(&run->nodes, w->purr_hierarchy.nodes, e).parent : purr_hierarchy_get(w, e).parent;\n"
                             "    if (run && run->keeps && !purr_entity_is_null(parent)) {\n"
                             "        if (!purr_entity_equal(run->parent, parent)) run->turn.flips = purr_from_flips(w, e, parent);\n"
                             "        run->parent = parent;\n        row->turn.flips = run->turn.flips;\n"
                             "    } else row->turn.flips = purr_from_flips(w, e, parent);\n"
                             "    row->known = true;\n    return row->turn.flips;\n}\n\n", map.data);
        }
        if (side == 0 && row_walks(g->prog)) {
            sb_printf(&g->c, "PURR_HELPER bool purr_row_chain(purr_above_row *row, const purr_world *w, purr_entity e)\n{\n"
                             "    if (row->known) return row->any;\n"
                             "#ifdef PURR_PARENT_CHECKS\n"
                             "    if (!purr_entity_alive(&w->entities, e)) {\n"
                             "        fputs(\"purr: a system's row ran for an entity that isn't alive (PURR_PARENT_CHECKS): report this as a purrc bug\\n\", stderr);\n"
                             "        abort();\n    }\n"
                             "#endif\n"
                             "    purr_above_run *const run = row->run;\n"
                             "    const purr_entity parent = run ? purr_map%s_cget(&run->nodes, w->purr_hierarchy.nodes, e).parent : purr_hierarchy_get(w, e).parent;\n"
                             "    row->shared = row->inverted = false;\n"
                             "    if (purr_entity_is_null(parent)) {\n"
                             "        row->matrix = purr_identity_f4x4();\n        row->turn = purr_turn_none();\n        row->any = %s;\n"
                             "    } else if (run && run->keeps) {\n"
                             "        if (!purr_entity_equal(run->parent, parent)) {\n"
                             "            run->any = purr_transform_chain(w, parent, &run->matrix, row->turns ? &run->turn : NULL);\n"
                             "            run->parent = parent;\n            run->inverted = false;\n        }\n"
                             "        row->any = run->any;\n        row->shared = true;\n"
                             "    } else row->any = purr_transform_chain(w, parent, &row->matrix, row->turns ? &row->turn : NULL);\n"
                             "    row->known = true;\n    return row->any;\n}\n\n"
                             "PURR_HELPER purr_float4x4 purr_row_above(purr_above_row *row, const purr_world *w, purr_entity e)\n{\n"
                             "    (void)purr_row_chain(row, w, e);\n    return row->shared ? row->run->matrix : row->matrix;\n}\n\n"
                             "PURR_HELPER purr_quaternion purr_row_turn(purr_above_row *row, const purr_world *w, purr_entity e)\n{\n"
                             "    (void)purr_row_chain(row, w, e);\n    return row->shared ? row->run->turn.rotation : row->turn.rotation;\n}\n\n"
                             "PURR_HELPER purr_float3 purr_row_flips(purr_above_row *row, const purr_world *w, purr_entity e)\n{\n"
                             "    (void)purr_row_chain(row, w, e);\n    return row->shared ? row->run->turn.flips : row->turn.flips;\n}\n\n"
                             "PURR_HELPER purr_float3 purr_row_point(purr_above_row *row, const purr_world *w, purr_entity e, purr_float3 point)\n{\n"
                             "    if (!purr_row_chain(row, w, e)) return point;\n"
                             "    return purr_transform_f4x4(row->shared ? row->run->matrix : row->matrix, point);\n}\n\n"
                             "PURR_HELPER bool purr_row_flat(purr_above_row *row, const purr_world *w, purr_entity e)\n{\n"
                             "    (void)purr_row_chain(row, w, e);\n"
                             "    if (row->shared) {\n"
                             "        purr_above_run *const run = row->run;\n"
                             "        if (!run->inverted) {\n"
                             "            run->flat = purr_determinant_f4x4(run->matrix) == 0.0f;\n"
                             "            run->inverse = run->flat ? run->matrix : purr_inverse_f4x4(run->matrix); // (None to give: never read)\n"
                             "            run->inverted = true;\n        }\n"
                             "        return run->flat;\n    }\n"
                             "    if (!row->inverted) {\n"
                             "        row->flat = purr_determinant_f4x4(row->matrix) == 0.0f;\n"
                             "        row->inverse = row->flat ? row->matrix : purr_inverse_f4x4(row->matrix);\n"
                             "        row->inverted = true;\n    }\n"
                             "    return row->flat;\n}\n\n"
                             "PURR_HELPER purr_float4x4 purr_row_inverse(purr_above_row *row, const purr_world *w, purr_entity e)\n{\n"
                             "    (void)purr_row_flat(row, w, e);\n    return row->shared ? row->run->inverse : row->inverse;\n}\n\n",
                      map.data, anchors ? "purr_hierarchy_anchor(w, e, &row->matrix, &row->turn)" : "false");
        }
        // A system's Transform.position is compiled as its entities' localPosition where this build's code can put
        // none of them under a Transform (settle_position_roots in check.c). A world taken from bytes may be another
        // build's, carried over by name, whose code gave parents this one's never does: it's refused where a link
        // has a child of an archetype that is never under and a parent of one that holds a Transform or can come
        // under one. One this build made has none, and a world with none stays so (derive_under).
        // The links are a map in the world's own heap, and a map is read through the thread's heaps
        // (purr_world_heaps): an unpack sets none, so the check reads through the unpacked world's and puts back
        // what the thread had. Read through another world's, it judged that world's links, or read where none are.
        // An entity's archetype is found by its key, which is most of what a link costs here: the parent's is
        // found once for a run of links to it, and the child's only under a parent that lifts.
        // `taken` is an unpack's call, which says why it refuses. The other caller is the tick's own end in a build
        // that checks (PURR_PARENT_CHECKS, gen_world_tick): there a link that doesn't fit is purrc's reckoning
        // gone wrong, and the tick says so and stops.
        // Where a system's schedule goes by who can be above whom (settle_position_above in check.c), a link is held
        // by its two ends: a child under a parent that lifts is of an archetype some site puts under one of the
        // parent's (program.parents; such a child is one that can be under, so this is the check above and more).
        // The parent's row of the pairs is found with the parent, once for a run of links to it, and the child's
        // archetype is then a bit of it: what the check read before, and a shift.
        const bool dated = links_dated(g->prog);
        if (side == 0 && g->prog->above_settled) {
            const int n = g->prog->archetypes.count, words = (n + 63) / 64, wide = (MAX_ARCHETYPES + 63) / 64;
            sb_put(&g->c, "PURR_HELPER bool purr_parents_fit(const purr_world *w, const bool taken)\n{\n    static const uint8_t lifts[] = {");
            for (int a = 0; a < n; a++) sb_printf(&g->c, "%s%d", a ? ", " : "", g->prog->lifts.items[a] ? 1 : 0);
            sb_printf(&g->c, "};\n    // For each archetype a parent can be in, the archetypes its children can: a bit each\n"
                             "    static const uint64_t children[][%d] = {", words);
            for (int p = 0; p < n; p++) {
                sb_put(&g->c, p ? ", {" : "{");
                for (int k = 0; k < words; k++) {
                    uint64_t bits = 0;
                    for (int a = k * 64; a < n && a < (k + 1) * 64; a++) {
                        if (g->prog->parents[(size_t)a * (size_t)wide + (size_t)(p / 64)] >> (p % 64) & 1u) bits |= (uint64_t)1 << (a % 64);
                    }
                    sb_printf(&g->c, "%s0x%llxull", k ? ", " : "", (unsigned long long)bits);
                }
                sb_put(&g->c, "}");
            }
            sb_printf(&g->c, "};\n    purr_heaps *const saved_match = purr_world_heaps[PURR_IN_MATCH];\n"
                             "    purr_heaps *const saved_local = purr_world_heaps[PURR_IN_LOCAL];\n"
                             "    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, saved_local);\n"
                             "    bool fits = true;\n"
                             "    purr_list_view entries; // Found the once: every link is read\n"
                             "    purr_list_view_find(&entries, w->purr_hierarchy.nodes.entries, sizeof(purr_map%s_entry));\n"
                             "    purr_entity above = {0}; // The parent looked up last: one parent's children are mostly side by side\n"
                             "    const uint64_t *under = NULL; // ...and the archetypes its children can be in, where it lifts\n"
                             "    uint32_t beside = 0; // The slot after the last child's\n"
                             "    for (uint32_t i = 0; i < entries.count; i++) {\n"
                             "        const purr_map%s_entry *entry = purr_list_view_at(&entries, i, sizeof *entry);\n"
                             "        if (!purr_map_live(entry) || purr_entity_is_null(entry->value.parent)) continue;\n"
                             "%s"
                             "        if (!purr_entity_equal(entry->value.parent, above)) {\n"
                             "            above = entry->value.parent;\n"
                             "            const purr_location parent = purr_entity_location(&w->entities, above);\n"
                             "            under = parent.archetype < %du && lifts[parent.archetype] ? children[parent.archetype] : NULL; // Gone: nothing is read through it\n"
                             "        }\n"
                             "        if (!under) continue; // The child is looked up only under a parent that would move it\n"
                             "        // Its slot is tried beside the last child's before it is found by its key: entities made one after\n"
                             "        // another are in slots side by side, and so are the links given them, so most are one read\n"
                             "        uint32_t at = beside;\n"
                             "        const purr_entity_slot *slot = purr_entity_slot_of(&w->entities, at);\n"
                             "        if (slot->state != PURR_ENTITY_ALIVE || !purr_entity_equal(slot->entity, entry->key)) {\n"
                             "            at = purr_entity_slot_index(&w->entities, entry->key);\n"
                             "            if (at == UINT32_MAX) continue; // Gone\n"
                             "            slot = purr_entity_slot_of(&w->entities, at);\n"
                             "        }\n"
                             "        beside = at + 1u;\n"
                             "        if (slot->archetype >= %du || (under[slot->archetype >> 6] >> (slot->archetype & 63u) & 1u)) continue;\n"
                             "        if (taken) purr_debug_log(\"purr: this world is from another build and can't be used: it has an entity under a \"\n"
                             "                                  \"parent this build never puts it under\");\n"
                             "        fits = false;\n        break;\n    }\n"
                             "    purr_text_use(saved_match, saved_local);\n    return fits;\n}\n\n",
                      map.data, map.data,
                      dated ? "        if (entry->key.birth > w->entities.key_clock || entry->value.parent.birth > w->entities.key_clock) {\n"
                              "            // (No code leaves a link to an entity born after the last one its world made: links_dated)\n"
                              "            if (taken) purr_debug_log(\"purr: this world is damaged and can't be used: it links to an entity it never made\");\n"
                              "            fits = false;\n            break;\n        }\n" : "",
                      n, n);
            gen_parents_fit_from(g, map.data, true);
        } else if (side == 0 && g->prog->roots_settled) {
            sb_put(&g->c, "PURR_HELPER bool purr_parents_fit(const purr_world *w, const bool taken)\n{\n    static const uint8_t under[] = {");
            for (int a = 0; a < g->prog->archetypes.count; a++) sb_printf(&g->c, "%s%d", a ? ", " : "", g->prog->under.items[a] ? 1 : 0);
            sb_put(&g->c, "};\n    static const uint8_t lifts[] = {");
            for (int a = 0; a < g->prog->archetypes.count; a++) sb_printf(&g->c, "%s%d", a ? ", " : "", g->prog->lifts.items[a] ? 1 : 0);
            sb_printf(&g->c, "};\n    purr_heaps *const saved_match = purr_world_heaps[PURR_IN_MATCH];\n"
                             "    purr_heaps *const saved_local = purr_world_heaps[PURR_IN_LOCAL];\n"
                             "    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, saved_local);\n"
                             "    bool fits = true;\n"
                             "    purr_list_view entries; // Found the once: every link is read\n"
                             "    purr_list_view_find(&entries, w->purr_hierarchy.nodes.entries, sizeof(purr_map%s_entry));\n"
                             "    purr_entity above = {0}; // The parent looked up last: one parent's children are mostly side by side\n"
                             "    bool above_lifts = false;\n"
                             "    uint32_t beside = 0; // The slot after the last child's\n"
                             "    for (uint32_t i = 0; i < entries.count; i++) {\n"
                             "        const purr_map%s_entry *entry = purr_list_view_at(&entries, i, sizeof *entry);\n"
                             "        if (!purr_map_live(entry) || purr_entity_is_null(entry->value.parent)) continue;\n"
                             "%s"
                             "        if (!purr_entity_equal(entry->value.parent, above)) {\n"
                             "            above = entry->value.parent;\n"
                             "            const purr_location parent = purr_entity_location(&w->entities, above);\n"
                             "            above_lifts = parent.archetype < %du && lifts[parent.archetype]; // Gone: nothing is read through it\n"
                             "        }\n"
                             "        if (!above_lifts) continue; // The child is looked up only under a parent that would move it\n"
                             "        // Its slot is tried beside the last child's before it is found by its key: entities made one after\n"
                             "        // another are in slots side by side, and so are the links given them, so most are one read\n"
                             "        uint32_t at = beside;\n"
                             "        const purr_entity_slot *slot = purr_entity_slot_of(&w->entities, at);\n"
                             "        if (slot->state != PURR_ENTITY_ALIVE || !purr_entity_equal(slot->entity, entry->key)) {\n"
                             "            at = purr_entity_slot_index(&w->entities, entry->key);\n"
                             "            if (at == UINT32_MAX) continue; // Gone\n"
                             "            slot = purr_entity_slot_of(&w->entities, at);\n"
                             "        }\n"
                             "        beside = at + 1u;\n"
                             "        if (slot->archetype >= %du || under[slot->archetype]) continue;\n"
                             "        if (taken) purr_debug_log(\"purr: this world is from another build and can't be used: it has an entity under a \"\n"
                             "                                  \"parent this build never puts it under\");\n"
                             "        fits = false;\n        break;\n    }\n"
                             "    purr_text_use(saved_match, saved_local);\n    return fits;\n}\n\n",
                      map.data, map.data,
                      dated ? "        if (entry->key.birth > w->entities.key_clock || entry->value.parent.birth > w->entities.key_clock) {\n"
                              "            // (No code leaves a link to an entity born after the last one its world made: links_dated)\n"
                              "            if (taken) purr_debug_log(\"purr: this world is damaged and can't be used: it links to an entity it never made\");\n"
                              "            fits = false;\n            break;\n        }\n" : "",
                      g->prog->archetypes.count, g->prog->archetypes.count);
            gen_parents_fit_from(g, map.data, false);
        }
    }
}
