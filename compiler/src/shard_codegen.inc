// Shards: one match world split across servers by where things are
// (the runtime's side is purr/shard.h).
// Included by codegen.c. A game without `settings { shards = true; }` gets
// none of this, and its generated C is what it was.
//
// A shard's world is an ordinary match world with a hidden singleton
// (purr_shard_state) and a hidden sparse component on its ghosts (purr_ghost:
// other shards' entities near its border, which it only reads). Everything
// it hears from other shards comes as messages applied before a tick
// (purr_shard_receive), and everything it says goes in its outbox, which is
// world state, so a shard's clients keep what its server keeps.
//
// Code that would change what its shard doesn't own is noted under its
// identity (purr_shard_code: a system's, or an event delivery's), and the
// tick runs again from where it started with that code left out (the tick
// wrapper in gen_shard_main): a skipped system row runs again the next tick,
// and a skipped event delivery waits, with its event, until this shard owns
// what it touched, then runs in full.

// The numbers code is noted by: a system's, then each event's deliveries. 0 is
// code that can't wait, whose changes across a border are dropped (counted:
// purr_shard_dropped), such as a task's resume.
static int shard_code_system(const decl *sys)
{
    return 1 + sys->index;
}

static int shard_code_event(const program *prog, const decl *event)
{
    return 1 + prog->systems.count + event->index;
}

static int shard_code_eaches(const program *prog)
{
    int most = 0;
    for (int i = 0; i < prog->events.count; i++) {
        if (prog->events.items[i]->index + 1 > most) most = prog->events.items[i]->index + 1;
    }
    return 1 + prog->systems.count + most;
}

// ...then each [Each] handler's, which waits for one entity without the others
static int shard_code_each(const program *prog, const decl *h)
{
    int n = 0;
    for (int i = 0; i < prog->handlers.count && prog->handlers.items[i] != h; i++) n += prog->handlers.items[i]->each;
    return shard_code_eaches(prog) + n;
}

static int shard_code_tasks(const program *prog)
{
    return shard_code_each(prog, NULL);
}

// Whether a handler is an [Each] one that runs for some entity of this build
static bool shard_each(const program *prog, const decl *h)
{
    if (!h->each) return false;
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (handler_runs_for(prog, h, a)) return true;
    }
    return false;
}

static bool shard_has_each(const program *prog, const decl *event)
{
    for (int i = 0; i < event->handlers.count; i++) {
        if (shard_each(prog, event->handlers.items[i])) return true;
    }
    return false;
}

static bool same_package(const decl *a, const decl *b)
{
    const char *pa = a->unit ? a->unit->src->package : NULL;
    const char *pb = b->unit ? b->unit->src->package : NULL;
    return pa == pb || (pa && pb && strcmp(pa, pb) == 0);
}

// Whether a library that runs on every shard (shard_everywhere) declares an event: each shard's sends its own
static bool shard_library_event(const program *prog, const decl *event)
{
    if (!event->unit || !event->unit->src->package) return false;
    for (int i = 0; i < prog->singletons.count; i++) {
        if (prog->singletons.items[i]->native_state && same_package(event, prog->singletons.items[i])) return true;
    }
    return false;
}

// Whether a game's event was lowered from C#, which says the ones its plain code hears (decl.embed_hears)
static bool shard_event_of_csharp(const decl *event)
{
    const source *src = event->unit ? event->unit->src : NULL;
    for (int i = 0; src && src->line_files && i < src->line_count; i++) {
        if (src->line_files[i]) return lines_path_host(src->line_files[i]) == DIAG_HOST_UNITY;
    }
    return false;
}

// Whether some code of the game hears an event on its machine. Another program is handed every event the game declares
// (purrc --embed's taps), whether or not it does anything with it
static bool shard_listened(const decl *event)
{
    if (event->embed_hears) return true;
    const bool said = !event->builtin && shard_event_of_csharp(event);
    for (int i = 0; i < event->listeners.count; i++) {
        if (!said || !event->listeners.items[i]->embed_tap) return true;
    }
    return false;
}

// Whether local handlers of an event sent to the match hear it on every machine, whichever shards it follows
bool shard_heard_by_all(const program *prog, const decl *event)
{
    const bool of_entity = event->shown_line && event->fields.count > 0 && event->fields.items[0].type.kind == TY_ENTITY;
    return shard_listened(event) && !of_entity && !shard_library_event(prog, event);
}

// Whether an event sent to the match (to no entity) is told every other shard (PURR_SHARD_TOLD): its [Each] handlers run
// for each entity, wherever that is, and its handlers of no entity once, where it was sent
static bool shard_tells(const program *prog, const decl *event)
{
    return prog->shard_state && !event->is_local && is_queued(prog, event)
        && (shard_has_each(prog, event) || shard_heard_by_all(prog, event));
}

// ...with those the match has no part in, which only local handlers hear, a few ticks' at a time (PURR_SHARD_HEARD)
static bool shard_packs(const program *prog, const decl *event)
{
    return shard_tells(prog, event) && !shard_has_each(prog, event);
}

// Which of those it is, or with NULL how many there are
static int shard_pack_kind(const program *prog, const decl *event)
{
    int n = 0;
    for (int i = 0; i < prog->events.count && prog->events.items[i] != event; i++) n += shard_packs(prog, prog->events.items[i]);
    return n;
}

static bool shard_tells_any(const program *prog)
{
    for (int i = 0; i < prog->events.count; i++) {
        if (shard_tells(prog, prog->events.items[i])) return true;
    }
    return false;
}

// ...then each kind of task's resumes (g->tasks), by the task's owner and order
static int shard_code_task(const program *prog, const int task)
{
    return shard_code_tasks(prog) + task;
}

static int shard_codes(const gen *g)
{
    return shard_code_tasks(g->prog) + g->tasks.count;
}

// The game's own match singletons: those that live with the root shard, read
// everywhere as copies and borrowed to be changed elsewhere. So does the
// visibility directory (its groups' audiences), as a group means the same on
// every shard. The engine's other ones (Time, the shard state, hierarchy
// links) are each shard's, and so are those holding a C library's state
// ([Native] fields), whose other fields are the root's (purr_shard_apply_shared).
static bool shard_shares(const program *prog, const decl *d)
{
    return d == prog->visibility_state || (!d->is_local && !d->builtin && !d->native_state);
}

// Whether a component has fields holding a C library's state ([Native]), 0 on another shard
static bool native_fields(const decl *comp)
{
    for (int k = 0; k < comp->fields.count; k++) {
        if (comp->fields.items[k].native) return true;
    }
    return false;
}

// Whether code for no entity runs on every shard: a library's own code taking
// its singleton with [Native] state, which keeps that state on each shard.
// Other code for no entity, a game's using the library among it, runs once, on
// the root.
static bool shard_everywhere(const decl *sys)
{
    for (int i = 0; i < sys->params.count; i++) {
        const param *p = &sys->params.items[i];
        if (p->type.kind == TY_SINGLETON && p->type.decl->native_state && same_package(sys, p->type.decl)) return true;
    }
    return false;
}

static int shard_singleton(const program *prog, const decl *d)
{
    int n = 0;
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *s = prog->singletons.items[i];
        if (s == d) return shard_shares(prog, s) ? n : -1;
        if (shard_shares(prog, s)) n++;
    }
    return -1;
}

static int shard_singleton_count(const program *prog)
{
    int n = 0;
    for (int i = 0; i < prog->singletons.count; i++) n += shard_shares(prog, prog->singletons.items[i]);
    return n;
}

// Whether an event's deliveries wait on their own: one that's queued (sent by
// code), and EarlySpawned and Spawned, which run again for their entity. Destroyed's
// wait with the destroy they're part of (purr_shard_destroy_waits).
static bool shard_parks(const program *prog, const decl *event)
{
    return is_queued(prog, event) || event == prog->early_spawned || event == prog->spawned;
}

// The value codecs a shard packs entities, singletons and events with.
static void collect_shard_codecs(gen *g)
{
    const program *prog = g->prog;
    if (!sharded(g)) return;
    static const char who[] = "another server of the match";
    for (int i = 0; i < prog->components.count; i++) {
        const decl *d = prog->components.items[i];
        if (!d->is_local) sent_codec(g, (type){TY_COMPONENT, (decl *)d}, who);
    }
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (shard_shares(prog, d)) sent_codec(g, (type){TY_SINGLETON, (decl *)d}, who);
        else if (d->native_state) refuse_fields(d, who); // Its other fields are the root's, sent as their bytes
    }
    for (int i = 0; i < prog->events.count; i++) {
        const decl *d = prog->events.items[i];
        if (!d->is_local && is_queued(prog, d)) sent_codec(g, (type){TY_EVENT, (decl *)d}, who);
    }
}

// Declarations the code before gen_shard_early calls.
static void gen_shard_prelude(gen *g)
{
    if (!sharded(g)) return;
    sb *o = &g->c;
    sb_printf(o, "// Shards (purr/shard.h): what this world's shard owns, and the code that waits on its border\n"
                 "#define PURR_SHARD_FN static __attribute__((unused))\n"
                 "#define PURR_SHARD_CODES %du\n"
                 "#define PURR_SHARD_RUNS 8u // Runs of a tick before code that keeps touching another shard's is dropped\n"
                 "#define PURR_SHARD_LEND 0xFFFFFFFFu // A wait for what another shard asked for, to lend it\n"
                 "PURR_HELPER bool purr_shard_owned(const purr_world *w, purr_entity e);\n"
                 "PURR_HELPER bool purr_shard_may(purr_world *w, purr_entity e);\n"
                 "PURR_HELPER bool purr_shard_singleton_may(purr_world *w, uint32_t i);\n"
                 "PURR_HELPER purr_writer purr_shard_begin(purr_world *w, uint8_t kind, bool numbered);\n"
                 "PURR_HELPER void purr_shard_post(purr_world *w, uint32_t route, uint32_t target, purr_entity entity, purr_writer *message);\n"
                 "PURR_SHARD_FN purr_entity purr_shard_create(void *world);\n"
                 "PURR_SHARD_FN void purr_shard_resume(purr_world *w);\n"
                 "PURR_SHARD_FN void purr_shard_unloaded(purr_world *w, purr_entity scene);\n"
                 "PURR_SHARD_FN bool purr_shard_starting_empty; // A region's world starts with nothing in it\n"
                 "PURR_SHARD_FN int32_t purr_shard_since; // While a waiting delivery runs: the tick it first tried\n"
                 "PURR_SHARD_FN PURR_THREAD_LOCAL bool purr_shard_resuming; // ...and whether one does\n"
                 "PURR_SHARD_FN PURR_THREAD_LOCAL uint64_t purr_shard_told_now; // Another shard's that local handlers hear now: which\n"
                 "PURR_SHARD_FN void purr_shard_hear_told(purr_world *w);\n"
                 "PURR_SHARD_FN bool purr_shard_destroy_waits(purr_world *w, purr_entity e);\n"
                 "PURR_SHARD_FN void purr_shard_send_tasks(purr_writer *out, purr_world *w, purr_entity root);\n"
                 "PURR_SHARD_FN bool purr_shard_take_tasks(purr_world *w, purr_reader *in);\n"
                 "// The entity a destroy is of, as its tree's Destroyed handlers run: what they wait by\n"
                 "PURR_SHARD_FN PURR_THREAD_LOCAL purr_entity purr_shard_dying;\n\n",
              shard_codes(g));
}

// What views draw (purr_frame_shards): the frame's own world and each other
// shard's this machine follows, each entity once (purr_view_by). A world that
// owns it draws it. One that two of them own (what moved between two, where
// this machine heard it from one server only) is drawn from the one whose
// confirmed world is the later, as that one knows where it is now. One that
// none of them owns (yet: it can be a copy in both for a moment) is drawn from
// the first that has a copy, the frame's own first.
static void gen_shard_views(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    bool confirmed = false;
    for (int i = 0; i < prog->views.count && !confirmed; i++) confirmed = prog->views.items[i]->takes_verified;
    const bool confirmed_heap = confirmed || predicts_near(g); // A far entity's are there too (gen_far_drawn)
    // Grids copied out of other worlds for views to read (gen_scratch_value), in the local state's heap until the frame ends
    sb_put(o, "typedef struct purr_view_grid {\n    purr_grid grid;\n    const purr_grid_shape *shape;\n} purr_view_grid;\n"
              "static purr_view_grid *purr_view_grids;\nstatic uint32_t purr_view_grid_count;\nstatic uint32_t purr_view_grid_room;\n\n"
              "PURR_SHARD_FN purr_grid purr_view_keep_grid(const purr_grid g, const purr_grid_shape *s)\n{\n"
              "    if (!g.at) return g;\n"
              "    if (purr_view_grid_count == purr_view_grid_room) {\n"
              "        purr_view_grid_room = purr_view_grid_room ? purr_view_grid_room * 2u : 8u;\n"
              "        purr_view_grids = realloc(purr_view_grids, purr_view_grid_room * sizeof *purr_view_grids);\n"
              "        if (!purr_view_grids) purr_out_of_memory();\n    }\n"
              "    purr_view_grids[purr_view_grid_count++] = (purr_view_grid){g, s};\n"
              "    return g;\n}\n\n"
              "PURR_SHARD_FN void purr_view_drop_grids(void)\n{\n"
              "    for (uint32_t i = 0; i < purr_view_grid_count; i++) purr_grid_release(&purr_view_grids[i].grid, purr_view_grids[i].shape, PURR_IN_LOCAL);\n"
              "    purr_view_grid_count = 0;\n}\n\n");
    sb_put(o, "// What views draw beside the frame's own world, for the next frame (purr_frame_shards), and which they draw now:\n"
              "// -1 for the frame's own, else one of the others\n"
              "static purr_view_worlds purr_view_more[PURR_SESSION_VIEWS];\n"
              "static uint32_t purr_view_more_count;\n"
              "static purr_view_worlds purr_view_home;\n"
              "static int32_t purr_view_drawing = -1;\n"
              "#define PURR_VIEW_NONE INT32_MIN\n"
              "// What two of the worlds drawn own, and which of them draws it: the one whose confirmed world is the later. One\n"
              "// shard's server has handed it to the other, and this machine has heard that from one of them only. In the order of\n"
              "// their keys, as shown and as confirmed\n"
              "typedef struct purr_view_two {\n    purr_entity entity;\n    int32_t by;\n} purr_view_two;\n"
              "static purr_view_two *purr_view_twos[2];\nstatic uint32_t purr_view_two_count[2];\nstatic uint32_t purr_view_two_room[2];\n\n"
              "void purr_frame_shards(const purr_view_worlds *more, uint32_t count)\n{\n"
              "    if (!more) count = 0u;\n"
              "    if (count > PURR_SESSION_VIEWS) count = PURR_SESSION_VIEWS;\n"
              "    for (uint32_t i = 0; i < count; i++) purr_view_more[i] = more[i];\n"
              "    purr_view_more_count = count;\n"
              "    purr_view_two_count[0] = purr_view_two_count[1] = 0u; // Until the frame's own world is known (purr_view_find_twos)\n}\n\n"
              "PURR_SHARD_FN const purr_view_worlds *purr_view_of(const int32_t k)\n{\n"
              "    return k < 0 ? &purr_view_home : &purr_view_more[k];\n}\n\n"
              // What views read of a world: its heap, and what it owns
              "PURR_SHARD_FN void purr_view_switch(const int32_t k, purr_local *local)\n{\n"
              "    const purr_view_worlds *v = purr_view_of(k);\n"
              "    const purr_world *w = v->current;\n"
              "    purr_view_drawing = k;\n"
              "    purr_shard_use(w, w ? purr_shard_owns_world : NULL, w ? purr_shard_moves_world : NULL);\n"
              "    purr_text_use(w ? (purr_heaps *)(uintptr_t)&w->heap : NULL, &local->heap);\n");
    if (confirmed_heap) {
        sb_put(o, "    const purr_world *verified = v->verified;\n"
                  "    purr_text_use_verified(verified ? &verified->heap : w ? &w->heap : NULL);\n");
    }
    sb_put(o, "}\n\n"
              // Of the kind views read: as shown, or as confirmed
              "PURR_SHARD_FN const purr_world *purr_view_at(const int32_t k, const bool sure)\n{\n"
              "    const purr_view_worlds *v = purr_view_of(k);\n"
              "    return sure && v->verified ? v->verified : v->current;\n}\n\n"
              "PURR_SHARD_FN bool purr_view_own(const void *w, const purr_location at)\n{\n"
              "    return !purr_has_purr_ghost_at(w, at);\n}\n\n"
              "PURR_SHARD_FN int purr_view_two_order(const void *a, const void *b)\n{\n"
              "    return purr_entity_compare(((const purr_view_two *)a)->entity, ((const purr_view_two *)b)->entity);\n}\n\n"
              "// Once the worlds a frame draws are known\n"
              "PURR_SHARD_FN void purr_view_find_twos(const bool sure)\n{\n"
              "    purr_view_two_count[sure] = 0u;\n"
              "    if (!purr_view_more_count) return;\n"
              "    const purr_entities *tables[PURR_SESSION_VIEWS + 1u];\n    const void *worlds[PURR_SESSION_VIEWS + 1u];\n"
              "    int32_t at[PURR_SESSION_VIEWS + 1u];\n    uint32_t count = 0u;\n"
              "    for (int32_t k = -1; k < (int32_t)purr_view_more_count; k++) {\n"
              "        const purr_world *w = purr_view_at(k, sure);\n        if (!w) continue;\n"
              "        tables[count] = &w->entities;\n        worlds[count] = w;\n        at[count++] = k;\n    }\n"
              "    const uint64_t mark = purr_scratch_mark();\n    purr_entity *found;\n"
              "    const uint32_t n = purr_entities_owned_twice(tables, worlds, count, purr_view_own, &found);\n"
              "    if (n > purr_view_two_room[sure]) {\n"
              "        purr_view_two_room[sure] = n * 2u;\n"
              "        purr_view_twos[sure] = realloc(purr_view_twos[sure], purr_view_two_room[sure] * sizeof(purr_view_two));\n"
              "        if (!purr_view_twos[sure]) purr_out_of_memory();\n    }\n"
              "    for (uint32_t i = 0; i < n; i++) {\n"
              "        int32_t by = PURR_VIEW_NONE;\n        uint32_t latest = 0u;\n"
              "        for (uint32_t k = 0; k < count; k++) {\n"
              "            if (!purr_entity_alive(tables[k], found[i]) || purr_has_purr_ghost(worlds[k], found[i])) continue;\n"
              "            const uint32_t tick = (uint32_t)purr_view_at(at[k], true)->Time.tick; // (The match's clock, which the shards share)\n"
              "            if (by != PURR_VIEW_NONE && (int32_t)(tick - latest) <= 0) continue;\n"
              "            by = at[k];\n            latest = tick;\n        }\n"
              "        purr_view_twos[sure][i] = (purr_view_two){found[i], by};\n    }\n"
              "    if (n > 1u) qsort(purr_view_twos[sure], n, sizeof(purr_view_two), purr_view_two_order);\n"
              "    purr_view_two_count[sure] = n;\n    purr_scratch_reset(mark);\n}\n\n"
              "PURR_SHARD_FN void purr_view_begin(void)\n{\n    purr_view_find_twos(false);\n");
    if (confirmed) sb_put(o, "    purr_view_find_twos(true);\n");
    sb_put(o, "}\n\n"
              "PURR_SHARD_FN int32_t purr_view_two_by(const purr_entity e, const bool sure)\n{\n"
              "    for (uint32_t from = 0u, to = purr_view_two_count[sure]; from < to;) {\n"
              "        const uint32_t i = from + (to - from) / 2u;\n"
              "        const int order = purr_entity_compare(purr_view_twos[sure][i].entity, e);\n"
              "        if (!order) return purr_view_twos[sure][i].by;\n"
              "        if (order < 0) from = i + 1u;\n        else to = i;\n    }\n"
              "    return PURR_VIEW_NONE;\n}\n\n"
              "// Which world drawn draws an entity: the one that owns it, or the first with a copy. PURR_VIEW_NONE where none has it\n"
              "PURR_SHARD_FN int32_t purr_view_by(const purr_entity e, const bool sure)\n{\n"
              "    const int32_t two = purr_view_two_by(e, sure);\n    if (two != PURR_VIEW_NONE) return two;\n"
              "    int32_t copy = PURR_VIEW_NONE;\n"
              "    for (int32_t k = -1; k < (int32_t)purr_view_more_count; k++) {\n"
              "        const purr_world *w = purr_view_at(k, sure);\n"
              "        if (!w || !purr_entity_alive(&w->entities, e)) continue;\n"
              "        if (!purr_has_purr_ghost(w, e)) return k;\n"
              "        if (copy == PURR_VIEW_NONE) copy = k;\n    }\n"
              "    return copy;\n}\n\n"
              "// Whether another world than the one drawn now, which `w` is of (or of its confirmed ones), draws an entity `w` has\n"
              "PURR_HELPER bool purr_view_hides(const purr_world *w, const purr_entity e)\n{\n"
              "    if (!purr_view_more_count) return false;\n"
              "    const bool sure = w != purr_view_of(purr_view_drawing)->current;\n"
              "    if (purr_has_purr_ghost(w, e)) return purr_view_by(e, sure) != purr_view_drawing;\n"
              "    if (!purr_view_two_count[sure]) return false;\n"
              "    const int32_t two = purr_view_two_by(e, sure);\n"
              "    return two != PURR_VIEW_NONE && two != purr_view_drawing;\n}\n\n");
    // What a view reads of an entity by its handle: the world that draws it
    sb_put(o, "PURR_SHARD_FN const purr_world *purr_view_world_of(const purr_world *w, const purr_entity e)\n{\n"
              "    if (!purr_view_more_count || !w) return w;\n"
              "    const bool sure = w != purr_view_of(purr_view_drawing)->current;\n"
              "    if (!purr_view_two_count[sure] && purr_entity_alive(&w->entities, e) && !purr_has_purr_ghost(w, e)) return w;\n"
              "    const int32_t by = purr_view_by(e, sure);\n"
              "    return by == PURR_VIEW_NONE ? w : purr_view_at(by, sure);\n}\n\n");
    // Where an entity was a tick ago, for one the world drawn owns and had as a copy then: in the world it came from,
    // which had it itself or has the copy it left there. This one's own copy is as old as the server's last word of it
    sb_put(o, "PURR_SHARD_FN const purr_world *purr_view_before(const purr_world *w, const purr_world *now, const purr_entity e)\n{\n"
              "    if (!purr_view_more_count || !purr_has_purr_ghost(w, e) || purr_has_purr_ghost(now, e)) return w;\n"
              "    const bool shown = w == purr_view_of(purr_view_drawing)->previous; // Else it's the confirmed tick before\n"
              "    for (int32_t k = -1; k < (int32_t)purr_view_more_count; k++) {\n"
              "        const purr_world *other = shown ? purr_view_of(k)->previous : purr_view_of(k)->verified_previous;\n"
              "        if (!other || other == w || !purr_entity_alive(&other->entities, e)) continue;\n"
              "        if (!purr_has_purr_ghost(other, e) || purr_get_purr_ghost(other, e).source == purr_shard_self(now)) return other;\n"
              "    }\n"
              "    return w;\n}\n\n");
    // The world an entity was drawn from at the moment a correction is of, and the tick before's: this shard's, or
    // the one that had it then
    sb_put(o, "PURR_SHARD_FN void purr_view_was(const purr_view_correction *c, const purr_entity e, const purr_world **was, const purr_world **previous)\n{\n"
              "    const purr_world *own = c->before;\n"
              "    if (purr_entity_alive(&own->entities, e) && !purr_has_purr_ghost(own, e)) return;\n"
              "    for (uint32_t i = 0; i < c->shard_count; i++) {\n"
              "        const purr_world *other = c->shards[i].before;\n"
              "        if (!other || other == own || !purr_entity_alive(&other->entities, e) || purr_has_purr_ghost(other, e)) continue;\n"
              "        *was = other;\n        *previous = c->shards[i].before_previous;\n        return;\n    }\n}\n\n");
    // ...and what the tick before's is for one that `now` has as its own and had a copy of then: the world it came
    // from, as views blended it (purr_view_before). NULL where that isn't one of the correction's
    sb_put(o, "PURR_SHARD_FN const purr_world *purr_view_was_before(const purr_view_correction *c, const bool was, const purr_world *previous,\n"
              "                                                     const purr_world *now, const purr_entity e)\n{\n"
              "    if (!previous || !c->shard_count || !purr_has_purr_ghost(previous, e)) return previous;\n"
              "    for (uint32_t i = 0; i < c->shard_count; i++) {\n"
              "        const purr_world *other = was ? c->shards[i].before_previous : c->shards[i].after_previous;\n"
              "        if (!other || other == previous || !purr_entity_alive(&other->entities, e)) continue;\n"
              "        if (!purr_has_purr_ghost(other, e) || purr_get_purr_ghost(other, e).source == purr_shard_self(now)) return other;\n    }\n"
              "    return NULL;\n}\n\n");
    // Shards.Of: the shard that owns an entity, of the worlds drawn (or the
    // one ticked); a copy's is the shard it came from
    sb_put(o, "PURR_SHARD_FN int32_t purr_shard_of(const purr_entity e)\n{\n"
              "    const purr_world *at = purr_view_world_of((const purr_world *)purr_shard_world_now(), e);\n"
              "    if (!at || !purr_entity_alive(&at->entities, e)) return -1;\n"
              "    return purr_has_purr_ghost(at, e) ? purr_get_purr_ghost(at, e).source : purr_shard_self(at);\n}\n\n");
    for (int i = 0; i < prog->components.count; i++) {
        const decl *d = prog->components.items[i];
        if (d->is_local) continue;
        const char *name = type_cname(d);
        sb_printf(o, "PURR_SHARD_FN bool purr_view_has_%s(const purr_world *w, const purr_entity e)\n{\n"
                     "    return purr_has_%s(purr_view_world_of(w, e), e);\n}\n\n", name, name);
        // The component and whether the entity had it (*had), from the world drawn that owns the entity: a view's
        // Get, and the same look for one the C# didn't test (expr.expected), which says where it had none
        sb_printf(o, "PURR_SHARD_FN %s purr_view_had_%s(const purr_world *w, const purr_entity e, bool *had)\n{\n"
                     "    const purr_world *at = purr_view_world_of(w, e);\n"
                     "    %s value;\n    memset(&value, 0, sizeof value);\n", name, name, name);
        if (!decl_has_text(d)) {
            sb_printf(o, "    *had = purr_load_%s(at, e, &value);\n    return value;\n}\n\n", name);
        } else {
            // Another world's: what it holds of that world's heap, copied, read with that heap
            sb_printf(o, "    if (at == w) {\n        *had = purr_load_%s(w, e, &value);\n        return value;\n    }\n"
                         "    purr_heaps *const purr_match = purr_world_heaps[PURR_IN_MATCH];\n"
                         "    purr_text_use((purr_heaps *)(uintptr_t)&at->heap, purr_world_heaps[PURR_IN_LOCAL]);\n"
                         "    *had = purr_load_%s(at, e, &value);\n", name, name);
            gen_scratch_decl(o, d, "value", "    ", 0);
            sb_put(o, "    purr_text_use(purr_match, purr_world_heaps[PURR_IN_LOCAL]);\n    return value;\n}\n\n");
        }
        sb_printf(o, "PURR_SHARD_FN %s purr_view_get_%s(const purr_world *w, const purr_entity e)\n{\n"
                     "    bool had;\n    return purr_view_had_%s(w, e, &had);\n}\n\n", name, name, name);
    }
    // ...and whether it is there at all (world.Exists)
    if (prog->exists_asked[0]) {
        sb_put(o, "PURR_SHARD_FN bool purr_view_exists(const purr_world *w, const purr_entity e)\n{\n"
                  "    const purr_world *at = purr_view_world_of(w, e);\n"
                  "    return purr_entity_exists(&at->entities, e, at->purr_identity_clock);\n}\n\n");
    }
    // ...and of its place in the hierarchy, whose links are on the heap of the world they are read from
    if (prog->hierarchy[0]) {
        // (Of what is under it too, where the code asks (hierarchy_codegen.inc, gen_children): its children are in the
        // world it is in, as an entity in a hierarchy lives with its root)
        const bool turns = prog->turns_asked[0], children = prog->children_asked[0], under = children && prog->under_asked[0];
        const struct {
            bool asked;
            const char *type, *name, *params, *args;
        } reads[] = {
            {true, "purr_entity", "parent_of", "const purr_entity e", "e"},
            {true, "purr_float4x4", "local_to_world", "const purr_entity e", "e"},
            {true, "purr_float4x4", "parent_to_world", "const purr_entity e", "e"},
            {turns, "purr_quaternion", "parent_turn", "const purr_entity e", "e"},
            {turns, "purr_float3", "parent_flips", "const purr_entity e", "e"},
            {true, "purr_float3", "parent_point", "const purr_entity e, const purr_float3 point", "e, point"}, // Where a point beside it is (Transform.position)
            {children, "purr_entity", "first_child", "const purr_entity e", "e"},
            {children, "purr_entity", "next_sibling", "const purr_entity e", "e"},
            {children, "int32_t", "child_count", "const purr_entity e", "e"},
            {children, "purr_entity", "child_at", "const purr_entity e, const int32_t index", "e, index"},
            {under, "purr_entity", "next_under", "const purr_entity root, const purr_entity e, const bool down", "root, e, down"},
        };
        for (size_t i = 0; i < sizeof reads / sizeof *reads; i++) {
            if (!reads[i].asked) continue;
            sb_printf(o, "PURR_SHARD_FN %s purr_view_%s(const purr_world *w, %s)\n{\n"
                         "    const purr_world *const at = purr_view_world_of(w, e);\n"
                         "    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH];\n"
                         "    purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&at->heap;\n"
                         "    const %s found = purr_%s(at, %s);\n"
                         "    purr_world_heaps[PURR_IN_MATCH] = match;\n    return found;\n}\n\n",
                      reads[i].type, reads[i].name, reads[i].params, reads[i].type, reads[i].name, reads[i].args);
        }
    }
}

// What the change recorders and World.Set call: whether this shard owns an
// entity, noting it when not; and the handles a shard gives its spawns.
static void gen_shard_early(gen *g)
{
    if (!sharded(g)) return;
    sb *o = &g->c;
    sb_printf(o, "#define PURR_SHARD_SINGLETONS %du\n\n", shard_singleton_count(g->prog));
    sb_put(o, "// Shard dependency words retain all logical identity bits.\n"
              "PURR_HELPER purr_shard_ref purr_shard_key(const purr_entity e) { return purr_shard_entity_ref(e); }\n"
              "PURR_HELPER purr_entity purr_shard_unkey(const purr_shard_ref key) { return key.entity; }\n"
              "PURR_HELPER purr_shard_ref purr_shard_ref_at(const purr_list l, const int32_t i)\n"
              "{\n"
              "    purr_shard_ref key;\n    memcpy(&key, purr_list_at(l, i, 24u), sizeof key);\n    return key;\n"
              "}\n"
              "PURR_HELPER int64_t purr_shard_long(const purr_list l, const int32_t i)\n"
              "{\n"
              "    return *(const int64_t *)purr_list_at(l, i, 24u);\n"
              "}\n"
              "PURR_HELPER void purr_shard_push(purr_list *l, const int64_t value)\n"
              "{\n"
              "    const int64_t word[3] = {value, 0, 0};\n"
              "    memcpy(purr_list_add(l, 24u, PURR_IN_MATCH), word, sizeof word);\n"
              "}\n"
              "PURR_HELPER void purr_shard_push_ref(purr_list *l, const purr_shard_ref key)\n"
              "{\n"
              "    memcpy(purr_list_add(l, 24u, PURR_IN_MATCH), &key, sizeof key);\n"
              "}\n"
              "PURR_HELPER int32_t purr_shard_find(const purr_list l, const purr_shard_ref key, const int32_t stride)\n"
              "{\n"
              "    const int32_t n = purr_list_count(l);\n"
              "    for (int32_t i = 0; i <= n - stride; i += stride)\n"
              "        if (!purr_shard_ref_compare(purr_shard_ref_at(l, i), key)) return i;\n"
              "    return -1;\n"
              "}\n"
              "PURR_HELPER int32_t purr_shard_find_long(const purr_list l, const int64_t key, const int32_t stride)\n"
              "{\n"
              "    const int32_t n = purr_list_count(l);\n"
              "    for (int32_t i = 0; i <= n - stride; i += stride)\n"
              "        if (purr_shard_long(l, i) == key) return i;\n"
              "    return -1;\n"
              "}\n"
              "PURR_HELPER void purr_shard_drop(purr_list *l, const int32_t at, const int32_t stride)\n"
              "{\n"
              "    for (int32_t k = 0; k < stride; k++) purr_list_remove_at(l, at, 24u);\n"
              "}\n"
              "PURR_HELPER void purr_shard_write_ref(purr_writer *w, const purr_shard_ref key)\n"
              "{\n"
              "    purr_write_u64(w, key.entity.birth);\n"
              "    purr_write_u64(w, key.entity.lineage);\n"
              "    purr_write_u64(w, key.singleton);\n"
              "}\n"
              "PURR_HELPER purr_shard_ref purr_shard_read_ref(purr_reader *r)\n"
              "{\n"
              "    const uint64_t birth = purr_read_u64(r);\n"
              "    const uint64_t lineage = purr_read_u64(r);\n"
              "    const uint64_t singleton = purr_read_u64(r);\n"
              "    const purr_shard_ref key = {{birth, lineage}, singleton};\n"
              "    if (singleton && (singleton > PURR_SHARD_SINGLETONS || birth || lineage)) r->failed = true;\n"
              "    return key;\n"
              "}\n"
              "\n"
              );
    sb_put(o, "PURR_HELPER bool purr_shard_words_valid(const purr_world *w)\n"
              "{\n"
              "    const struct { purr_list list; uint32_t stride, refs, singletons; } lists[] = {\n"
              "        {w->purr_shard_state.heard, 2, 0, 0},\n"
              "        {w->purr_shard_state.pins, 2, 1, 1},\n"
              "        {w->purr_shard_state.asked, 2, 1, 1},\n"
              "        {w->purr_shard_state.gone, 1, 1, 0},\n"
              "        {w->purr_shard_state.held, 1, 1, 1},\n"
              "        {w->purr_shard_state.routes, 1, 0, 0},\n"
              "        {w->purr_shard_state.matches, 1, 0, 0},\n"
              "        {w->purr_shard_state.touching, 3, 3, 0},\n"
              "        {w->purr_shard_state.spanned, 1, 1, 0},\n"
              "        {w->purr_shard_state.members, 1, 0, 0},\n"
              "        {w->purr_shard_state.early, 3, 1, 0},\n"
              "        {w->purr_shard_state.late, 3, 1, 0},\n"
              "    };\n"
              "    purr_heaps *const previous = purr_world_heaps[PURR_IN_MATCH];\n"
              "    purr_text_use((purr_heaps *)(uintptr_t)&w->heap, purr_world_heaps[PURR_IN_LOCAL]);\n"
              "    bool ok = w->purr_identity_clock != 0;\n"
              "    for (uint32_t k = 0; ok && k < sizeof lists / sizeof *lists; k++) {\n"
              "        const int32_t count = purr_list_count(lists[k].list);\n"
              "        if (count % (int32_t)lists[k].stride) { ok = false; break; }\n"
              "        for (int32_t i = 0; i < count && ok; i++) {\n"
              "            const purr_shard_ref word = purr_shard_ref_at(lists[k].list, i);\n"
              "            const uint32_t bit = 1u << ((uint32_t)i % lists[k].stride);\n"
              "            if (!(lists[k].refs & bit)) {\n"
              "                ok = word.entity.lineage == 0 && word.singleton == 0;\n"
              "            } else if (word.singleton) {\n"
              "                ok = (lists[k].singletons & bit) && word.singleton <= PURR_SHARD_SINGLETONS\n"
              "                     && purr_entity_is_null(word.entity);\n"
              "            } else ok = !purr_entity_is_null(word.entity);\n"
              "        }\n"
              "    }\n"
              "    purr_text_use(previous, purr_world_heaps[PURR_IN_LOCAL]);\n"
              "    return ok;\n"
              "}\n"
              "\n");
    sb_put(o,
              // A player's route among the routes: a record each, the player, the
              // home, how many it follows, then each shard and match
              "PURR_HELPER int32_t purr_shard_route_at(const purr_list l, const int64_t player)\n{\n"
              "    const int32_t n = purr_list_count(l);\n"
              "    for (int32_t at = 0; at + 3 <= n;) {\n"
              "        if (purr_shard_long(l, at) == player) return at;\n"
              "        const int64_t count = purr_shard_long(l, at + 2);\n"
              "        if (count < 0 || count > n) return -1;\n"
              "        at += 3 + 2 * (int32_t)count;\n    }\n"
              "    return -1;\n}\n\n"
              );
    sb_put(o, "PURR_HELPER bool purr_shard_root(const purr_world *w)\n{\n"
              "    return !w->purr_shard_state.shard || w->purr_shard_state.role == PURR_SHARD_ROOT_ROLE;\n}\n\n"
              "PURR_HELPER int32_t purr_shard_self(const purr_world *w)\n{\n    return w->purr_shard_state.shard - 1;\n}\n\n"
              // Whether this shard has a region: the root has one when the world is one shard, or merged back into it
              "PURR_HELPER bool purr_shard_regional(const purr_world *w)\n{\n"
              "    const purr_list r = w->purr_shard_state.regions;\n"
              "    for (int32_t at = 0; at + 7 <= purr_list_count(r); at += 7) {\n"
              "        if ((int32_t)*(const double *)purr_list_at(r, at, 8u) == purr_shard_self(w)) return true;\n    }\n"
              "    return false;\n}\n\n"
              // Whether this shard owns `e`: an entity alive here that's no ghost,
              // or one spawned this tick; or one that's gone, which changing does nothing
              "PURR_HELPER bool purr_shard_owned(const purr_world *w, const purr_entity e)\n{\n"
              "    if (!w->purr_shard_state.shard || purr_entity_is_null(e)) return true;\n"
              "    if (!purr_entity_alive(&w->entities, e)) {\n"
              "        return purr_entity_died_here(&w->entities, e) || purr_shard_find(w->purr_shard_state.gone, purr_shard_key(e), 1) >= 0;\n"
              "    }\n"
              "    if (purr_entity_location(&w->entities, e).archetype == PURR_ARCHETYPE_NONE) return true; // Spawned this tick\n"
              "    return !purr_has_purr_ghost(w, e);\n}\n\n"
              "PURR_HELPER bool purr_shard_owned_ref(const purr_world *w, const purr_shard_ref key)\n{\n"
              "    if (!w->purr_shard_state.shard) return true;\n"
              "    return key.singleton ? (key.singleton <= PURR_SHARD_SINGLETONS && (((uint64_t)w->purr_shard_state.singletons >> (key.singleton - 1u)) & 1u)) : purr_shard_owned(w, key.entity);\n}\n\n"
              "PURR_SHARD_FN bool purr_shard_owns_world(const void *world, const purr_entity e)\n{\n"
              "    return purr_shard_owned(world, e);\n}\n\n"
              "PURR_SHARD_FN int64_t purr_shard_moves_world(const void *world)\n{\n"
              "    return ((const purr_world *)world)->purr_shard_state.moves;\n}\n\n"
              "PURR_HELPER bool purr_shard_may(purr_world *w, const purr_entity e)\n{\n"
              "    if (purr_shard_owned(w, e)) return true;\n"
              "    purr_shard_note(w->purr_shard_now, e); // The code waits on the border: its tick runs again without it\n"
              "    return false;\n}\n\n"
              "PURR_HELPER bool purr_shard_singleton_may(purr_world *w, const uint32_t i)\n{\n"
              "    if (purr_shard_owned_ref(w, purr_shard_singleton_ref(i))) return true;\n    purr_shard_note_singleton(w->purr_shard_now, i);\n    return false;\n}\n\n"
              );
    sb_put(o, "PURR_SHARD_FN purr_entity purr_shard_create(void *world)\n{\n"
              "    return purr_entity_create(&((purr_world *)world)->entities);\n}\n\n"
              "PURR_HELPER void purr_shard_free_slot(purr_world *w, const purr_entity e)\n{\n"
              "    purr_entity_destroy(&w->entities, e);\n"
              "    if (!w->purr_shard_state.shard) return;\n"
              "    purr_writer m = purr_shard_begin(w, PURR_SHARD_FREED, true);\n"
              "    purr_write_u64(&m, e.birth);\n    purr_write_u64(&m, e.lineage);\n"
              "    purr_shard_post(w, PURR_SHARD_TO_RELEASE, 0u, e, &m);\n}\n\n");
}

// Where a system starts: it runs for what this shard owns, and code for no
// entity runs on the root alone; a row whose last run touched another shard's
// waits; and a singleton it changes has to be this shard's.
static void gen_shard_system_entry(gen *g, const decl *sys)
{
    if (!sharded(g) || sys->is_view || sys->is_local) return;
    const program *prog = g->prog;
    sb *o = &g->c;
    bool singletons = false;
    for (int i = 0; i < sys->params.count; i++) {
        const param *p = &sys->params.items[i];
        singletons |= p->type.kind == TY_SINGLETON && p->mode == PARAM_MUT && shard_shares(prog, p->type.decl);
    }
    if (sys->is_handler && !singletons) return; // A handler's delivery is what waits (gen_shard_dispatch_entry)
    line(g, o, "if (purr_w->purr_shard_state.shard) {");
    g->indent++;
    if (!sys->is_handler) {
        if (!sys->per_entity && !shard_everywhere(sys)) {
            line(g, o, "if (purr_w->purr_shard_state.role != PURR_SHARD_ROOT_ROLE) return; // Code for no entity runs once, on the root");
        }
        line(g, o, "purr_shard_code = %du;", shard_code_system(sys));
        line(g, o, "purr_shard_this = %s;", sys->per_entity ? this_expr(g) : "(purr_entity){0}");
        line(g, o, "purr_shard_occurrence = 0u;");
        line(g, o, "if (purr_shard_skips(purr_w->purr_shard_now, purr_shard_code, purr_shard_this, 0u)) return; // It waits on the border");
    }
    for (int i = 0; i < sys->params.count; i++) {
        const param *p = &sys->params.items[i];
        if (p->type.kind != TY_SINGLETON || p->mode != PARAM_MUT || !shard_shares(prog, p->type.decl)) continue;
        line(g, o, "if (!purr_shard_singleton_may(purr_w, %du)) return; // " STR_FMT " is the root's", shard_singleton(prog, p->type.decl),
             STR_ARG(p->type.decl->name));
    }
    g->indent--;
    line(g, o, "}");
}

// Where an event's delivery starts: to another shard's entity, it goes there;
// one whose last run touched another shard's waits, with its event.
static void gen_shard_dispatch_entry(gen *g, const decl *event)
{
    if (!sharded(g) || event->is_local) return;
    const program *prog = g->prog;
    sb *o = &g->c;
    const char *name = type_cname(event);
    const char *sender = event->is_command ? "purr_sender" : "NULL";
    // Sent to the match, each [Each] handler waits on its own for each entity (gen_shard_each), so only the handlers of
    // no entity are left to wait here
    const bool each = shard_has_each(prog, event);
    if (each) sb_put(o, "    bool purr_waits = false;\n    (void)purr_waits;\n");
    sb_put(o, "    if (purr_w->purr_shard_state.shard) {\n");
    if (is_queued(prog, event)) {
        sb_printf(o, "        if (!purr_entity_is_null(purr_target) && !purr_shard_owned(purr_w, purr_target)) {\n"
                     "            purr_shard_forward_%s(purr_w, purr_target, purr_event, %s); // Another shard's: it runs there\n"
                     "            return;\n        }\n", name, sender);
    }
    if (event == prog->destroyed) { // Its whole destroy waits (purr_shard_destroy_waits), by the entity it's of
        sb_printf(o, "        purr_shard_code = purr_entity_is_null(purr_shard_dying) ? 0u : %du;\n"
                     "        purr_shard_this = purr_shard_dying;\n        purr_shard_occurrence = 0u;\n    }\n",
                  shard_code_event(prog, event));
        return;
    }
    if (!shard_parks(prog, event)) {
        sb_put(o, "        purr_shard_code = 0u; // It can't wait: what it changes across a border is dropped\n    }\n");
        return;
    }
    sb_printf(o, "        purr_shard_code = %du;\n        purr_shard_this = purr_target;\n"
                 "        purr_shard_occurrence = purr_w->purr_shard_now ? purr_w->purr_shard_now->occurrences[%d]++ : 0u;\n"
                 "        if (purr_shard_skips(purr_w->purr_shard_now, purr_shard_code, purr_shard_this, purr_shard_occurrence)) {\n"
                 "            purr_shard_park_%s(purr_w, purr_target, purr_event, %s); // It waits on the border\n"
                 "%s        }\n    }\n",
              shard_code_event(prog, event), shard_code_event(prog, event), name, sender,
              each ? "            if (!purr_entity_is_null(purr_target)) return;\n            purr_waits = true;\n" : "            return;\n");
}

// An [Each] handler of an event sent to the match, for each entity this shard owns, or for `only`: each waits on its own
// where it touches another shard's, and stays here meanwhile. `from` and `number` say which message told this shard of
// it, 0 for none: an entity that came here since and heard it where it was isn't told again.
static void gen_shard_each(const gen *g, const decl *event, const decl *h, const bool marked, sb *o)
{
    const program *prog = g->prog;
    const char *name = type_cname(event), *handler = decl_cname(h);
    int count = 0;
    sb arches = {0};
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (handler_runs_for(prog, h, a)) sb_printf(&arches, "%s%du", count++ ? ", " : "", a);
    }
    sb_printf(o, "// " STR_FMT ", for each entity this shard owns or for one\n"
                 "static void purr_shard_each_%s(purr_world *purr_w, const purr_entity purr_only, const %s *purr_event, const uint32_t purr_from,\n"
                 "    const uint32_t purr_number)\n{\n"
                 "    static const uint32_t purr_each_arches[] = {%s};\n"
                 "    const purr_entity *purr_each = &purr_only;\n    uint32_t purr_each_count = 1;\n    const uint32_t *purr_each_slots = NULL;\n"
                 "    if (purr_entity_is_null(purr_only))\n"
                 "        purr_each = purr_entities_ordered_archetypes_slots(&purr_w->entities, purr_each_arches, %du, &purr_each_count, &purr_each_slots);\n",
              STR_ARG(h->qualified), handler, name, arches.data, count);
    if (marked) sb_put(o, "    const uint64_t purr_mark = purr_scratch_mark();\n");
    sb_printf(o, "    purr_shard_tick *const purr_now = purr_w->purr_shard_now;\n"
                 "    const uint32_t purr_code = purr_shard_code, purr_occurrence = purr_shard_occurrence;\n"
                 "    const purr_entity purr_was = purr_shard_this;\n"
                 "    purr_shard_code = %du;\n    purr_shard_occurrence = purr_now ? purr_now->occurrences[%d]++ : 0u;\n"
                 "    for (uint32_t purr_k = 0; purr_k < purr_each_count; purr_k++) {\n"
                 "        const purr_entity purr_one = purr_each[purr_k];\n"
                 "        const purr_location purr_at = purr_each_slots ? purr_entity_location_at(&purr_w->entities, purr_each_slots[purr_k], purr_one)\n"
                 "                                                      : purr_entity_location(&purr_w->entities, purr_one);\n"
                 "        if (purr_at.archetype == PURR_ARCHETYPE_NONE || (purr_number && purr_shard_heard_early(purr_w, purr_one, purr_from, purr_number))) continue;\n"
                 "        purr_shard_this = purr_one;\n"
                 "        if (purr_shard_skips(purr_now, purr_shard_code, purr_one, purr_shard_occurrence)) {\n"
                 "            purr_shard_park_%s(purr_w, purr_one, purr_event, NULL); // It waits on the border\n"
                 "            continue;\n        }\n"
                 "        purr_dispatch_to_%s(purr_w, purr_one, purr_at, purr_event%s);\n    }\n"
                 "    purr_shard_code = purr_code;\n    purr_shard_occurrence = purr_occurrence;\n    purr_shard_this = purr_was;\n}\n\n",
              shard_code_each(prog, h), shard_code_each(prog, h), name, handler, marked ? ", purr_mark" : "");
}

// What the functions that apply and dispatch call of the above, and of what shards tell each other (gen_shard_events)
static void gen_shard_told_prototypes(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    if (!prog->shard_state) return;
    if (shard_tells_any(prog)) sb_put(o, "PURR_HELPER bool purr_shard_heard_early(const purr_world *w, purr_entity e, uint32_t from, uint32_t number);\n");
    if (shard_pack_kind(prog, NULL)) sb_put(o, "PURR_HELPER bool purr_shard_pack_room(const purr_world *w, int32_t kind);\n");
    for (int i = 0; i < prog->events.count; i++) {
        const decl *event = prog->events.items[i];
        if (!shard_tells(prog, event)) continue;
        const char *name = type_cname(event);
        sb_printf(o, "PURR_SHARD_FN void purr_shard_tell_%s(purr_world *w, const %s *value);\n"
                     "static void purr_shard_told_%s(purr_world *w, purr_entity only, const %s *event, uint32_t from, uint32_t number, uint32_t tick, uint32_t nth);\n",
                  name, name, name, name);
        if (!shard_has_each(prog, event)) continue;
        sb_printf(o, "PURR_SHARD_FN void purr_shard_park_%s(purr_world *w, purr_entity target, const %s *value, const purr_player_id *sender);\n",
                  name, name);
        for (int k = 0; k < event->handlers.count; k++) {
            const decl *h = event->handlers.items[k];
            if (shard_each(prog, h)) sb_printf(o, "static void purr_shard_each_%s(purr_world *purr_w, purr_entity purr_only, const %s *purr_event, uint32_t purr_from, uint32_t purr_number);\n",
                                               decl_cname(h), name);
        }
    }
    sb_put(o, "\n");
}

// What another shard told this one was sent to the match, as its tick takes it: its [Each] handlers, for each entity here
// or for one that missed it on its way (`only`), and this shard's machines' local handlers, for which it's the `nth`
static void gen_shard_told(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    for (int i = 0; i < prog->events.count; i++) {
        const decl *event = prog->events.items[i];
        if (!shard_tells(prog, event)) continue;
        const char *name = type_cname(event);
        sb_printf(o, "static void purr_shard_told_%s(purr_world *w, const purr_entity only, const %s *event, const uint32_t from, const uint32_t number,\n"
                     "    const uint32_t tick, const uint32_t nth)\n{\n    (void)w;\n    (void)only;\n    (void)event;\n    (void)from;\n    (void)number;\n    (void)tick;\n    (void)nth;\n", name, name);
        for (int k = 0; k < event->handlers.count; k++) {
            if (shard_each(prog, event->handlers.items[k])) {
                sb_printf(o, "    purr_shard_each_%s(w, only, event, from, number);\n", decl_cname(event->handlers.items[k]));
            }
        }
        if (shard_heard_by_all(prog, event)) {
            sb_printf(o, "    if (!nth || !purr_listening || !purr_entity_is_null(only)) return;\n"
                         "    purr_shard_told_now = purr_shard_told_id(from, tick, nth);\n"
                         "    purr_hear_%s(w, (purr_entity){0}, event);\n    purr_shard_told_now = 0u;\n", name);
        }
        sb_put(o, "}\n\n");
    }
}

// ---------------------------------------------------------------------------
// The rest: after the codecs and the dispatchers

// The position deciding an entity's shard: its [Position] vector, or its
// Transform's, for an entity in no hierarchy (one in one goes with its root).
static uint32_t shard_dims(const program *prog)
{
    if (!prog->positions.count) return 3;
    const field *f = &prog->positions.items[0].component->fields.items[prog->positions.items[0].field];
    return f->type.kind == TY_FLOAT2 || f->type.kind == TY_DOUBLE2 ? 2u : 3u;
}

// The [Position]s in the order an entity's is looked for: the game's, then the packages'
static const struct field_mark *shard_position(const program *prog, const int i)
{
    int n = 0;
    for (int pass = 0; pass < 2; pass++) {
        for (int k = 0; k < prog->positions.count; k++) {
            const struct field_mark *m = &prog->positions.items[k];
            const bool package = m->component->unit && m->component->unit->src->package;
            if (package != (pass == 1)) continue;
            if (n++ == i) return m;
        }
    }
    return NULL;
}

static bool shard_uses(const program *prog, const decl *component)
{
    return component && component->index >= 0 && component->index < prog->components.count
        && prog->components.items[component->index] == component;
}

// purr_shard_where: where an entity is, which a sharded game's shards and a
// client predicting near its player alone (predictionRange) go by
static void gen_position_where(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    sb_put(o, "// Where an entity is, for which shard owns it: false for one that has no position of its own\n"
              "PURR_HELPER bool purr_shard_where(const purr_world *w, const purr_entity e, double p[3])\n{\n"
              "    p[0] = p[1] = p[2] = 0.0;\n");
    if (prog->hierarchy[0]) sb_put(o, "    if (!purr_entity_is_null(purr_parent_of(w, e))) return false; // It goes with its root\n");
    // The game's [Position]s, then the packages', then Transform's
    for (int i = 0; shard_position(prog, i); i++) {
        const struct field_mark *m = shard_position(prog, i);
        const decl *d = m->component;
        if (!shard_uses(prog, d)) continue;
        const char *comp = type_cname(d);
        const field *f = &d->fields.items[m->field];
        sb_printf(o, "    if (purr_has_%s(w, e)) {\n        const %s v = purr_get_%s(w, e);\n", comp, comp, comp);
        const uint32_t dims = f->type.kind == TY_FLOAT2 || f->type.kind == TY_DOUBLE2 ? 2u : 3u;
        for (uint32_t k = 0; k < dims && k < shard_dims(prog); k++) sb_printf(o, "        p[%u] = (double)v.%s.%s;\n", k, field_cname(f), xyzw[k]);
        sb_put(o, "        return true;\n    }\n");
    }
    if (shard_uses(prog, prog->transform)) {
        sb_put(o, "    if (!purr_has_Transform(w, e)) return false;\n    const Transform t = purr_get_Transform(w, e);\n"
                  "    p[0] = (double)t.localPosition.x;\n    p[1] = (double)t.localPosition.y;\n");
        if (shard_dims(prog) == 3) sb_put(o, "    p[2] = (double)t.localPosition.z;\n");
        sb_put(o, "    return true;\n}\n\n");
    } else {
        sb_put(o, "    (void)w;\n    (void)e;\n    return false; // Nothing else has a position: it stays where it's spawned\n}\n\n");
    }
}

static void gen_shard_where(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    gen_position_where(g);
    // The regions, 7 doubles each: the shard, then its box's lo and hi
    sb_printf(o, "PURR_HELPER bool purr_shard_holds(const purr_world *w, const int32_t at, const double p[3], const double margin)\n{\n"
                 "    const purr_list r = w->purr_shard_state.regions;\n"
                 "    for (uint32_t k = 0; k < %uu; k++) {\n"
                 "        const double lo = *(const double *)purr_list_at(r, at + 1 + (int32_t)k, 8u);\n"
                 "        const double hi = *(const double *)purr_list_at(r, at + 4 + (int32_t)k, 8u);\n"
                 "        if (!(p[k] >= lo - margin && p[k] < hi + margin)) return false;\n    }\n"
                 "    return true;\n}\n\n"
                 "// The shard whose region holds a position, or -1\n"
                 "PURR_HELPER int32_t purr_shard_region_of(const purr_world *w, const double p[3])\n{\n"
                 "    const int32_t n = purr_list_count(w->purr_shard_state.regions);\n"
                 "    for (int32_t at = 0; at + 7 <= n; at += 7) {\n"
                 "        if (purr_shard_holds(w, at, p, 0.0)) return (int32_t)*(const double *)purr_list_at(w->purr_shard_state.regions, at, 8u);\n"
                 "    }\n    return -1;\n}\n\n"
                 "// Whether this shard's own region, grown by `margin`, holds a position\n"
                 "PURR_HELPER bool purr_shard_mine(const purr_world *w, const double p[3], const double margin)\n{\n"
                 "    const int32_t n = purr_list_count(w->purr_shard_state.regions);\n"
                 "    for (int32_t at = 0; at + 7 <= n; at += 7) {\n"
                 "        if ((int32_t)*(const double *)purr_list_at(w->purr_shard_state.regions, at, 8u) == purr_shard_self(w)\n"
                 "            && purr_shard_holds(w, at, p, margin)) return true;\n    }\n"
                 "    return false;\n}\n\n", shard_dims(prog));
}

// A Visibility's own fields a recipient's codec leaves out (its overrides: who
// may have each of the entity's components), which a shard taking the entity
// over needs, or its restricted components would go to everyone
static void shard_hidden_fields(gen *g, const decl *d, const bool put, const int c)
{
    if (d != g->prog->visibility) return;
    for (int k = 0; k < d->fields.count; k++) {
        const field *f = &d->fields.items[k];
        if (!f->hidden || f->typed) continue;
        const int id = client_codec_id(&g->value_codec, f->type);
        if (put) sb_printf(&g->c, "            purr_client_put%d(out, &v.%s, 0);\n", id, field_cname(f));
        else sb_printf(&g->c, "        if (p%d && !r.failed && !purr_client_get%d(&r, &v%d.%s, PURR_IN_MATCH, 0, &budget)) r.failed = true;\n",
                       c, id, c, field_cname(f));
    }
}

// An entity as a record: its size, its handle, archetype and snaps, its scene,
// each of its components (a sparse one after whether it's there), and its
// place in a hierarchy. A tree is its root's records and its descendants'.
// A tree into the world, as another shard has it, in a game where entities go under others. Each entity is in one tree:
// those of this one come out of the trees they were in here, and what was under one of them here and isn't any more goes
// (where it went to says so itself: as a tree of its own, or in another). One this shard owns, in a ghost of a tree,
// stays as it is here with what's under it: it came here since.
static void gen_shard_take_tree(sb *o, const char *head)
{
    sb_put(o, "typedef struct purr_shard_member {\n    purr_entity e;\n    purr_hierarchy_node node;\n"
              "    uint32_t under, last; // Its parent and its last child, as 1 and where they are in the tree; 0 for none\n"
              "    bool mine;\n} purr_shard_member;\n\n");
    sb_put(o, head);
    sb_put(o, "    purr_shard_member few[8] = {0}, *const m = count > 8u ? calloc(count, sizeof *m) : few;\n    if (!m) purr_out_of_memory();\n"
              "    // Who is in it, and under whom\n"
              "    purr_reader peek = *in;\n    bool same = true; // Each is here, linked as it is there: its values are all there is to take\n"
              "    for (uint32_t i = 0; i < count; i++) {\n"
              "        const uint32_t size = purr_read_u32(&peek);\n        const uint8_t *record = purr_read_bytes(&peek, size);\n"
              "        if (!record || size < 16u + PURR_SHARD_LINKS) { if (m != few) free(m); return false; }\n"
              "        purr_reader key = {record, 16u, 0, false}, links = {record + size - PURR_SHARD_LINKS, PURR_SHARD_LINKS, 0, false};\n"
              "        m[i].e.birth = purr_read_u64(&key);\n        m[i].e.lineage = purr_read_u64(&key);\n"
              "        purr_hierarchy_node n;\n        purr_entity *const each[4] = {&n.parent, &n.first, &n.next, &n.previous};\n"
              "        for (uint32_t k = 0; k < 4u; k++) { each[k]->birth = purr_read_u64(&links); each[k]->lineage = purr_read_u64(&links); }\n"
              "        uint32_t under = i; // Under the one before it, or under one that one is under\n"
              "        while (under && !purr_entity_equal(m[under - 1u].e, n.parent)) under = m[under - 1u].under;\n"
              "        if (purr_entity_is_null(m[i].e) || (i && !under)) { if (m != few) free(m); return false; }\n"
              "        m[i].under = under;\n"
              "        const bool here = purr_entity_alive(&w->entities, m[i].e)\n"
              "            && purr_entity_location(&w->entities, m[i].e).archetype != PURR_ARCHETYPE_NONE;\n"
              "        m[i].mine = ghost && ((under && m[under - 1u].mine) || (here && !purr_has_purr_ghost(w, m[i].e)));\n"
              "        if (same) {\n            const purr_hierarchy_node was = purr_hierarchy_get(w, m[i].e);\n"
              "            same = here && !m[i].mine && !memcmp(&was, &n, sizeof n);\n        }\n    }\n"
              "    if (root) *root = m[0].e;\n"
              "    if (!same) {\n"
              "        for (uint32_t i = 0; i < count; i++) {\n"
              "            if (!m[i].mine) purr_hierarchy_unlink(w, m[i].e);\n        }\n"
              "        for (uint32_t i = 0; i < count; i++) { // What's still under one of them is in this tree no more\n"
              "            while (!m[i].mine) {\n"
              "                const purr_entity left = purr_hierarchy_get(w, m[i].e).first;\n"
              "                if (purr_entity_is_null(left)) break;\n"
              "                purr_hierarchy_unlink(w, left);\n"
              "                if (purr_entity_alive(&w->entities, left) && purr_has_purr_ghost(w, left)) purr_shard_remove_tree(w, left, true);\n"
              "            }\n        }\n    }\n"
              "    bool took = true;\n"
              "    for (uint32_t i = 0; i < count && took; i++) {\n"
              "        if (m[i].mine) took = purr_read_bytes(in, purr_read_u32(in)) != NULL;\n"
              "        else took = purr_shard_take_one(w, in, ghost, source);\n    }\n"
              "    for (uint32_t i = 0; i < count && took && !same; i++) {\n"
              "        if (m[i].mine || !m[i].under) continue;\n"
              "        purr_shard_member *const up = &m[m[i].under - 1u];\n"
              "        m[i].node.parent = up->e;\n"
              "        if (up->last) {\n            m[i].node.previous = m[up->last - 1u].e;\n            m[up->last - 1u].node.next = m[i].e;\n"
              "        } else up->node.first = m[i].e;\n"
              "        up->last = i + 1u;\n    }\n"
              "    for (uint32_t i = 0; i < count && took && !same; i++) {\n"
              "        if (!m[i].mine) purr_hierarchy_put(w, m[i].e, m[i].node);\n    }\n"
              "    if (m != few) free(m);\n    return took;\n}\n\n");
}

// The C over each entity of `root`'s tree, `e`, in a game where entities go under others
#define PURR_SHARD_EACH_OF_TREE "    uint64_t left = purr_shard_tree_links(w);\n" \
    "    for (purr_entity e = root; !purr_entity_is_null(e); e = purr_shard_tree_next(w, e, root, &left))"

static void gen_shard_records(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const client_codec *codec = &g->value_codec;
    const int ghost = prog->shard_ghost->index;
    if (prog->hierarchy[0]) {
        sb_put(o, "// The top of the tree an entity is in, which is the entity itself when it's under nothing: a tree is one shard's, whole\n"
                  "PURR_HELPER purr_entity purr_shard_top(const purr_world *w, purr_entity e)\n{\n"
                  "    for (uint64_t left = purr_entity_slots_used(&w->entities); left--;) {\n"
                  "        const purr_entity up = purr_parent_of(w, e);\n        if (purr_entity_is_null(up)) break;\n        e = up;\n    }\n"
                  "    return e;\n}\n\n"
                  "// What comes after `e` in the tree of `root`, each ahead of what's under it, or null after the last. It follows\n"
                  "// `left` links at most (purr_shard_tree_links), so it ends whatever the links say\n"
                  "PURR_HELPER purr_entity purr_shard_tree_next(const purr_world *w, purr_entity e, const purr_entity root, uint64_t *left)\n{\n"
                  "    purr_hierarchy_node n = purr_hierarchy_get(w, e);\n"
                  "    if (!purr_entity_is_null(n.first)) return (*left)-- ? n.first : (purr_entity){0};\n"
                  "    while (!purr_entity_equal(e, root) && purr_entity_is_null(n.next)) {\n"
                  "        if (purr_entity_is_null(n.parent) || !*left) return (purr_entity){0};\n"
                  "        --*left;\n        e = n.parent;\n        n = purr_hierarchy_get(w, e);\n    }\n"
                  "    return purr_entity_equal(e, root) || !*left || !(*left)-- ? (purr_entity){0} : n.next;\n}\n\n"
                  "PURR_HELPER uint64_t purr_shard_tree_links(const purr_world *w) { return (uint64_t)purr_entity_slots_used(&w->entities) * 2u; }\n\n");
    }
    if (prog->hierarchy[0]) sb_put(o, "#define PURR_SHARD_LINKS 64u // What an entity is linked to in its tree, a record's last bytes\n\n");
    sb_put(o, "PURR_HELPER void purr_shard_patch(purr_writer *out, const uint32_t at, const uint32_t value)\n{\n"
              "    if (out->overflow || at + 4u > out->size) return;\n"
              "    for (uint32_t k = 0; k < 4u; k++) out->data[at + k] = (uint8_t)(value >> (8u * k));\n}\n\n");
    sb_put(o, "PURR_HELPER void purr_shard_put_one(purr_writer *out, const purr_world *w, const purr_entity e)\n{\n"
              "    const purr_location loc = purr_entity_location(&w->entities, e);\n"
              "    const uint32_t at = out->size;\n    purr_write_u32(out, 0u); // Its size, once it's written\n"
              "    purr_write_u64(out, e.birth);\n    purr_write_u64(out, e.lineage);\n    purr_write_u32(out, loc.archetype);\n"
              "    purr_write_u32(out, purr_entity_snaps(&w->entities, e));\n"
              "    switch (loc.archetype) {\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    case %d: {\n", a);
        if (arch_scene_column(g, a)) {
            sb_printf(o, "        const purr_entity scene = *%s;\n        purr_write_u64(out, scene.birth);\n        purr_write_u64(out, scene.lineage);\n",
                      arch_cell(g, "w", a, 1, "purr_entity", "loc.row", false));
        }
        for (int c = 0; c < prog->components.count; c++) {
            if (!arch_stores(g, a, c) || c == ghost) continue;
            const decl *d = prog->components.items[c];
            const int id = client_codec_id(codec, (type){TY_COMPONENT, (decl *)d});
            sb natives = {0};
            for (int k = 0; k < d->fields.count; k++) {
                if (d->fields.items[k].native) sb_printf(&natives, "            v.%s = 0;\n", field_cname(&d->fields.items[k]));
            }
            const char *zero = natives.data ? natives.data : "";
            if (comp_sparse(g, c)) {
                sb_printf(o, "        if (%s) {\n            purr_write_u8(out, 1u);\n            %s v;\n            %s;\n%s"
                             "            purr_client_put%d(out, &v, 0);\n",
                          presence_cell(g, "w", a, c, "loc.row", false), type_cname(d), comp_take(g, "w", a, c, "loc.row", "v"), zero, id);
                shard_hidden_fields(g, d, true, c);
                sb_put(o, "        } else purr_write_u8(out, 0u);\n");
            } else {
                sb_printf(o, "        {\n            %s v;\n            %s;\n%s            purr_client_put%d(out, &v, 0);\n",
                          type_cname(d), comp_take(g, "w", a, c, "loc.row", "v"), zero, id);
                shard_hidden_fields(g, d, true, c);
                sb_put(o, "        }\n");
            }
        }
        sb_put(o, "        break;\n    }\n");
    }
    sb_put(o, "    default: break;\n    }\n");
    if (prog->hierarchy[0]) { // Last, for purr_shard_take_tree to find
        sb_put(o, "    const purr_hierarchy_node node = purr_hierarchy_get(w, e);\n"
                  "    const purr_entity links[4] = {node.parent, node.first, node.next, node.previous};\n"
                  "    for (uint32_t k = 0; k < 4u; k++) { purr_write_u64(out, links[k].birth); purr_write_u64(out, links[k].lineage); }\n");
    }
    sb_put(o, "    purr_shard_patch(out, at, out->size - at - 4u);\n}\n\n");

    // A tree: how many, then the records, the root's first
    sb_put(o, "PURR_HELPER void purr_shard_put_tree(purr_writer *out, const purr_world *w, const purr_entity root)\n{\n"
              "    const uint32_t at = out->size;\n    purr_write_u32(out, 0u);\n    uint32_t count = 0;\n");
    if (prog->hierarchy[0]) {
        sb_put(o, PURR_SHARD_EACH_OF_TREE " {\n        purr_shard_put_one(out, w, e);\n        count++;\n    }\n");
    } else {
        sb_put(o, "    purr_shard_put_one(out, w, root);\n    count++;\n");
    }
    sb_put(o, "    purr_shard_patch(out, at, count);\n}\n\n");

    // Taking one out of the world without anything happening to it: no
    // handler runs, its text goes, and its slot is forgotten (`away`: it lives
    // on elsewhere) or freed
    sb_put(o, "PURR_HELPER void purr_shard_drop_row(purr_world *w, const purr_entity e)\n{\n"
              "    const purr_location loc = purr_entity_location(&w->entities, e);\n    switch (loc.archetype) {\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    case %d:", a);
        for (int c = 0; c < prog->components.count; c++) {
            const decl *comp = prog->components.items[c];
            if (!arch_stores(g, a, c) || !decl_has_text(comp)) continue;
            if (comp_sparse(g, c)) sb_printf(o, " if (%s)", presence_cell(g, "w", a, c, "loc.row", false));
            sb_printf(o, " { %s purr_old; %s; purr_release_%s(&purr_old, PURR_IN_MATCH); }", type_cname(comp),
                      comp_take(g, "w", a, c, "loc.row", "purr_old"), type_cname(comp));
        }
        sb_printf(o, " purr_table_remove(&w->%s, %s, loc.row, &w->entities, %d); break;\n", arch_name(g, a), arch_columns(g, a), a);
    }
    sb_put(o, "    default: break;\n    }\n}\n\n");
    sb_put(o, "PURR_HELPER void purr_shard_remove_one(purr_world *w, const purr_entity e, const bool away)\n{\n"
              "    if (!purr_entity_alive(&w->entities, e)) return;\n    purr_shard_drop_row(w, e);\n");
    if (prog->hierarchy[0]) sb_put(o, "    purr_hierarchy_put(w, e, (purr_hierarchy_node){0});\n");
    sb_put(o, "    purr_entity_forget(&w->entities, e, away);\n}\n\n");
    // ...and a whole tree, its descendants first
    sb_put(o, "PURR_HELPER void purr_shard_remove_tree(purr_world *w, const purr_entity root, const bool away)\n{\n");
    if (prog->hierarchy[0]) {
        sb_put(o, "    uint64_t left = (uint64_t)purr_entity_slots_used(&w->entities) + 1u;\n"
                  "    while (left-- && purr_entity_alive(&w->entities, root)) {\n"
                  "        purr_entity e = root;\n"
                  "        for (purr_hierarchy_node n = purr_hierarchy_get(w, e); !purr_entity_is_null(n.first) && purr_entity_alive(&w->entities, n.first);\n"
                  "             n = purr_hierarchy_get(w, e)) e = n.first;\n"
                  "        purr_hierarchy_unlink(w, e);\n        purr_shard_remove_one(w, e, away);\n    }\n}\n\n");
    } else {
        sb_put(o, "    purr_shard_remove_one(w, root, away);\n}\n\n");
    }

    // Taking a record into the world: the entity here as another shard has it,
    // a ghost of `source` or this shard's own. False for bytes that aren't one,
    // changing nothing. One this shard owns isn't overwritten by a ghost of it.
    sb_put(o, "PURR_HELPER void purr_shard_mark_one(purr_world *w, purr_entity e, bool ghost, int32_t source);\n\n"
              "PURR_HELPER bool purr_shard_take_one(purr_world *w, purr_reader *in, const bool ghost, const int32_t source)\n{\n"
              "    const uint32_t size = purr_read_u32(in);\n"
              "    if (in->failed || size > in->size - in->at) return false;\n"
              "    purr_reader r = {in->data + in->at, size, 0, false};\n    in->at += size;\n"
              "    purr_entity e;\n    e.birth = purr_read_u64(&r);\n    e.lineage = purr_read_u64(&r);\n"
              "    const uint32_t archetype = purr_read_u32(&r);\n    const uint32_t snaps = purr_read_u32(&r);\n"
              "    if (r.failed || purr_entity_is_null(e)) return false;\n"
              "    if (!ghost) w->purr_shard_state.moves++; // It came here\n"
              "    if (ghost && purr_entity_alive(&w->entities, e) && !purr_has_purr_ghost(w, e)\n"
              "        && purr_entity_location(&w->entities, e).archetype != PURR_ARCHETYPE_NONE) return true; // This shard's own\n"
              "    uint64_t budget = SIZE_MAX;\n    (void)budget;\n"
              "    switch (archetype) {\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    case %d: {\n", a);
        if (arch_scene_column(g, a)) {
            sb_put(o, "        purr_entity scene;\n        scene.birth = purr_read_u64(&r);\n        scene.lineage = purr_read_u64(&r);\n");
        }
        // Read every value first, so bytes that aren't a record change nothing
        sb release = {0};
        bool predicted = false;
        for (int c = 0; c < prog->components.count; c++) {
            if (!arch_stores(g, a, c) || c == ghost) continue;
            const decl *d = prog->components.items[c];
            const int id = client_codec_id(codec, (type){TY_COMPONENT, (decl *)d});
            sb_printf(o, "        %s v%d;\n        memset(&v%d, 0, sizeof v%d);\n        uint8_t p%d = 1u;\n", type_cname(d), c, c, c, c);
            if (comp_sparse(g, c)) sb_printf(o, "        p%d = purr_read_u8(&r);\n        if (p%d > 1u) r.failed = true;\n", c, c);
            sb_printf(o, "        if (p%d && !r.failed && !purr_client_get%d(&r, &v%d, PURR_IN_MATCH, 0, &budget)) r.failed = true;\n", c, id, c);
            shard_hidden_fields(g, d, false, c);
            // What isn't predicted is this world's to say, whatever the one it came from has
            if (d == prog->predict_far) {
                sb_printf(o, "        const bool far = purr_has_purr_far(w, e), stood = p%d && !far && purr_entity_location(&w->entities, e).archetype != PURR_ARCHETYPE_NONE;\n"
                             "        p%d = far;\n", c, c);
                predicted = true;
            }
            for (int k = 0; k < d->fields.count; k++) { // What meant something on the shard it came from alone
                if (d->fields.items[k].native) sb_printf(o, "        v%d.%s = 0;\n", c, field_cname(&d->fields.items[k]));
            }
            if (decl_has_text(d)) sb_printf(&release, " purr_release_%s(&v%d, PURR_IN_MATCH);", type_cname(d), c);
        }
        if (prog->hierarchy[0]) {
            sb_put(o, "        purr_read_bytes(&r, PURR_SHARD_LINKS); // Its tree's (purr_shard_take_tree)\n");
        }
        sb_printf(o, "        if (r.failed || r.at != r.size) {%s return false; }\n", release.data ? release.data : "");
        // It stood still in that shard's predicted ticks, and went on in this one's
        if (predicted) sb_printf(o, "        if (stood) {%s purr_shard_mark_one(w, e, ghost, source); return true; }\n", release.data ? release.data : "");
        // Its slot: this entity here already, or made it (another in it goes first)
        sb_printf(o, "        purr_location loc = purr_entity_location(&w->entities, e);\n"
                     "        if (loc.archetype != PURR_ARCHETYPE_NONE && loc.archetype != %du) {\n"
                     "            purr_shard_drop_row(w, e);\n            loc.archetype = PURR_ARCHETYPE_NONE;\n        }\n"
                     "        if (!purr_entity_alive(&w->entities, e)) {\n"
                     "            if (!purr_entity_install(&w->entities, e)) {%s return false; }\n        }\n"
                     "        uint32_t row = loc.row;\n", a, release.data ? release.data : "");
        sb_printf(o, "        if (loc.archetype == %du) {\n", a);
        for (int c = 0; c < prog->components.count; c++) { // The values it had go
            const decl *comp = prog->components.items[c];
            if (!arch_stores(g, a, c) || c == ghost || !decl_has_text(comp)) continue;
            if (comp_sparse(g, c)) sb_printf(o, "            if (%s)", presence_cell(g, "w", a, c, "row", false));
            else sb_put(o, "           ");
            sb_printf(o, " { %s purr_old; %s; purr_release_%s(&purr_old, PURR_IN_MATCH); }\n", type_cname(comp),
                      comp_take(g, "w", a, c, "row", "purr_old"), type_cname(comp));
        }
        sb_printf(o, "        } else {\n            row = purr_table_add(&w->%s, %s);\n            *%s = e;\n"
                     "            purr_entity_set_location(&w->entities, e, (purr_location){%du, row});\n        }\n",
                  arch_name(g, a), arch_columns(g, a), arch_cell(g, "w", a, 0, "purr_entity", "row", true), a);
        if (arch_scene_column(g, a)) sb_printf(o, "        *%s = scene;\n", arch_cell(g, "w", a, 1, "purr_entity", "row", true));
        for (int c = 0; c < prog->components.count; c++) {
            if (!arch_stores(g, a, c) || c == ghost) continue;
            if (comp_sparse(g, c)) sb_printf(o, "        %s = p%d;\n", presence_cell(g, "w", a, c, "row", true), c);
            sb value = {0};
            sb_printf(&value, "v%d", c);
            sb_printf(o, "        %s;\n", comp_put(g, "w", a, c, "row", value.data));
        }
        sb_printf(o, "        %s = ghost ? 1u : 0u;\n        purr_ghost gv = {ghost ? source : 0};\n        %s;\n",
                  presence_cell(g, "w", a, ghost, "row", true), comp_put(g, "w", a, ghost, "row", "gv"));
        sb_put(o, "        purr_entity_set_snaps(&w->entities, e, snaps);\n        return true;\n    }\n");
    }
    sb_put(o, "    default: return false;\n    }\n}\n\n");

    const char *const tree_head = "PURR_HELPER bool purr_shard_take_tree(purr_world *w, purr_reader *in, const bool ghost, const int32_t source,\n"
                                  "                                      purr_entity *root)\n{\n"
                                  "    const uint32_t count = purr_read_u32(in);\n"
                                  "    if (in->failed || !count || count > (in->size - in->at) / 20u) return false;\n";
    if (prog->hierarchy[0]) gen_shard_take_tree(o, tree_head);
    else {
        sb_put(o, tree_head);
        sb_put(o, "    for (uint32_t i = 0; i < count; i++) {\n"
                  "        if (i == 0 && root) { // Its handle, ahead of reading it\n"
                  "            purr_reader peek = *in;\n            purr_read_u32(&peek);\n"
                  "            root->birth = purr_read_u64(&peek);\n            root->lineage = purr_read_u64(&peek);\n        }\n"
                  "        if (!purr_shard_take_one(w, in, ghost, source)) return false;\n    }\n"
                  "    return true;\n}\n\n");
    }
    // An entity becoming a ghost of `source` (it went there, and what's near
    // here is copies), or this shard's own again
    sb_put(o, "PURR_HELPER void purr_shard_mark_one(purr_world *w, const purr_entity e, const bool ghost, const int32_t source)\n{\n"
              "    const purr_location loc = purr_entity_location(&w->entities, e);\n"
              "    const purr_ghost gv = {ghost ? source : 0};\n    (void)gv;\n    switch (loc.archetype) {\n");
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a)) continue;
        sb_printf(o, "    case %d: %s = ghost ? 1u : 0u; %s;", a, presence_cell(g, "w", a, ghost, "loc.row", true),
                  comp_put(g, "w", a, ghost, "loc.row", "gv"));
        // A C library's state ([Native]) is 0 on a ghost
        for (int c = 0; c < prog->components.count; c++) {
            const decl *comp = prog->components.items[c];
            if (!arch_stores(g, a, c) || c == ghost || !native_fields(comp)) continue;
            sb_printf(o, " if (ghost%s%s%s) { %s v; %s;", comp_sparse(g, c) ? " && " : "",
                      comp_sparse(g, c) ? presence_cell(g, "w", a, c, "loc.row", false) : "", "", type_cname(comp),
                      comp_take(g, "w", a, c, "loc.row", "v"));
            for (int k = 0; k < comp->fields.count; k++) {
                if (comp->fields.items[k].native) sb_printf(o, " v.%s = 0;", field_cname(&comp->fields.items[k]));
            }
            sb_printf(o, " %s; }", comp_put(g, "w", a, c, "loc.row", "v"));
        }
        sb_put(o, " break;\n");
    }
    sb_put(o, "    default: break;\n    }\n}\n\n");
    sb_put(o, "PURR_HELPER void purr_shard_mark_tree(purr_world *w, const purr_entity root, const bool ghost, const int32_t source)\n{\n");
    if (prog->hierarchy[0]) {
        sb_put(o, PURR_SHARD_EACH_OF_TREE " purr_shard_mark_one(w, e, ghost, source);\n}\n\n");
    } else {
        sb_put(o, "    purr_shard_mark_one(w, root, ghost, source);\n}\n\n");
    }
}
