// The match's task pass, and what it tells the runtime of the match's task tables (purr/tasks.h).
// The tables are what they were, row for row: what changed is how a pass
// finds the tasks to end and the ones to go on with, which it is handed (purr_waits_pass) where it went through
// every row of every table. What it then does with each is gen_task_pass's own, in the same order: the ended ones by
// table and row, the due ones in the order they started, the rows taken out from each table's last row down. The
// local world's pass is still gen_task_pass: what ends a local task is asked of the match each frame.

// A task's number for the runtime: its place among the program's tasks, as purr_due.kind always was
static bool task_waits(const decl *fn)
{
    return !task_is_completion(fn) && task_table_in(fn, false);
}

// Whether the match's tasks are kept findable: any that waits in the match
static bool match_waits(const gen *g)
{
    for (int i = 0; i < g->tasks.count; i++) {
        if (task_waits(g->tasks.items[i].fn)) return true;
    }
    return false;
}

// Whether any of the match's waiting tasks changes nothing but its own entity
static bool match_waits_own_only(const gen *g)
{
    for (int i = 0; i < g->tasks.count; i++) {
        if (task_waits(g->tasks.items[i].fn) && g->tasks.items[i].fn->changes_own_only) return true;
    }
    return false;
}

// Whether any of the match's waiting tasks can be cancelled through a handle
static bool match_waits_cancel(const gen *g)
{
    for (int i = 0; i < g->tasks.count; i++) {
        if (task_waits(g->tasks.items[i].fn) && g->tasks.items[i].fn->handles_tasks) return true;
    }
    return false;
}

// Whether the match keeps the tasks that are running findable: some code counts or ends an entity's tasks
// (Task.Count, Task.CancelAll), and the match has tasks that wait
static bool match_asks(const gen *g)
{
    return g->prog->asks_tasks && match_waits(g);
}

// A task of kind `kind` is about to run a step, for `owner`, from row `row` (PURR_WAIT_NONE: it is being started), with
// its frame `frame`: it is the innermost of the ones running until gen_task_going_leave. Nothing in a program that asks
// nothing of an entity's tasks.
static void gen_task_going_enter(gen *g, const int kind, const char *owner, const char *row, const char *frame, const char *pad)
{
    if (!match_asks(g)) return;
    sb own = {0};
    sb_put(&own, frame);
    task_own(g, &g->tasks.items[kind], &own);
    sb_printf(&g->c, "%spurr_task_going purr_go = {purr_tasks_going, %s, %du, %s, &%s, 0u};\n%spurr_tasks_going = &purr_go;\n",
              pad, owner, kind, row, own.data, pad);
}

// ...and its step is done, with `purr_r` what it gave: one told to end meanwhile (Task.CancelAll of its own entity's)
// ends here, as one whose handle was cancelled does. A [Coroutine] first goes on to the end of what it awaits
// (task_told_to_end), unless that was named too
static void gen_task_going_leave(gen *g, const task_info *ti, const char *frame, const char *pad)
{
    if (!match_asks(g)) return;
    const char *waits = task_ends_where_it_waits(g, ti, frame);
    sb_printf(&g->c, "%spurr_tasks_going = purr_go.outer;\n", pad);
    if (!waits[0]) sb_printf(&g->c, "%sif ((purr_go.stopped & (PURR_ENDS_ITSELF | PURR_ENDS_ALL)) && purr_r >= 0) purr_r = PURR_TASK_GONE;\n", pad);
    else sb_printf(&g->c, "%sif (purr_go.stopped >= PURR_ENDS_ITSELF + PURR_ENDS_AWAITED || (%s(purr_go.stopped & PURR_ENDS_ITSELF))) {\n"
                          "%s    if (purr_r >= 0) purr_r = PURR_TASK_GONE;\n%s}\n", pad, waits, pad, pad);
}

// Whether a task of `fn` can be awaiting `awaited` in its frame, at any depth
static bool task_awaits(const decl *fn, const decl *awaited)
{
    for (int i = 0; i < fn->awaits.count; i++) {
        if (fn->awaits.items[i] == awaited || task_awaits(fn->awaits.items[i], awaited)) return true;
    }
    return false;
}

// ...a [Coroutine]'s task of kind `task`, where Task.CancelAll names its function: naming both ends it where the awaited
// one waits (gen_task_going_leave)
static bool coroutine_awaits(const gen *g, const int task, const int awaited)
{
    const task_info *ti = &g->tasks.items[task];
    if (!task_waits(ti->fn) || !ti->fn->ended_by_name) return false;
    const decl *own = task_own(g, ti, NULL)->fn;
    return own->waits_each && task_awaits(own, g->tasks.items[awaited].fn);
}

// ...any of them (`awaited` -1: whether there's such a pair at all)
static bool any_coroutine_awaits(const gen *g, const int awaited)
{
    for (int i = 0; i < g->tasks.count; i++) {
        for (int k = awaited < 0 ? 0 : awaited; k < (awaited < 0 ? g->tasks.count : awaited + 1); k++) {
            if (coroutine_awaits(g, i, k)) return true;
        }
    }
    return false;
}

// Task.Count(entity[, Burn]) and Task.CancelAll(entity[, Burn]): the entity, then the kinds the name stands for
// (none written: every kind). A name none of whose tasks wait in the match counts none and ends none, but is still said
// where a [Coroutine] can be awaiting it.
static void gen_tasks_call(gen *g, sb *o, const expr *e)
{
    sb kinds = {0};
    int count = 0;
    for (int i = 0; i < e->task_fns.count; i++) {
        for (int k = 0; k < g->tasks.count; k++) {
            if (g->tasks.items[k].fn != e->task_fns.items[i]) continue;
            if (!task_waits(g->tasks.items[k].fn) && !(e->tasks_call == 2 && any_coroutine_awaits(g, k))) continue;
            sb_printf(&kinds, "%s%du", count++ ? ", " : "", k);
        }
    }
    if (!match_asks(g) || (e->task_fns.count && !count)) {
        sb_put(o, "((void)(");
        gen_expr(g, o, e->args.items[0]);
        sb_put(o, e->tasks_call == 1 ? "), (int32_t)0)" : "))");
        return;
    }
    sb_printf(o, "%s(purr_w, ", e->tasks_call == 1 ? "purr_tasks_count" : "purr_tasks_cancel");
    gen_expr(g, o, e->args.items[0]);
    if (count) sb_printf(o, ", (const uint32_t[]){%s}, %du)", kinds.data, count);
    else sb_put(o, ", NULL, 0u)");
}

// purr_task_end: for Task.CancelAll, and for a player's machine that has a wait the server doesn't
// (client_changes_codegen.inc). After everything a task's end calls.
static void gen_task_end(gen *g)
{
    if (!match_asks(g) && !(match_waits(g) && journals_clients(g->prog))) return;
    sb *o = &g->c;
    // (A handler that runs for what a task sent runs after the tick's pass, so a task it ends keeps its row to the
    // next tick's pass, through the tick's hash, a snapshot, a packed world. What goes through the row then finds
    // nothing that was given back: letting go of a frame's text, lists, maps and grids leaves each of those fields
    // empty where it is. Its other values stay as they were, and are the row's bytes until it leaves.)
    sb_put(o, "// Ends a task of the match where it waits, as the pass ends one whose owner is gone: its row leaves at the\n"
              "// next pass's end, and holds nothing of the heap's until then\n"
              "PURR_HELPER void purr_task_end(purr_world *purr_w, const uint32_t purr_kind, const uint32_t purr_i)\n{\n"
              "    switch (purr_kind) {\n");
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        if (!task_waits(ti->fn)) continue;
        const char *id = task_id(ti->fn);
        sb_printf(o, "    case %du: {\n"
                     "        purr_task_%s *purr_gone = purr_table_cell(&purr_w->purr_tasks_%s, &purr_columns_tasks_%s, purr_i, 0);\n", i, id, id, id);
        if (ti->fn->handles_tasks) sb_printf(o, "        purr_task_match_complete_%s(purr_w, &purr_gone->frame, PURR_TASK_GONE%s);\n", id,
                                              handles_by_start(g, false) ? ", purr_gone->task.owner" : "");
        // A frame that held handles holds none now (task_trace_codegen.inc)
        if (holds_match_task(g, (type){TY_STRUCT, ti->frame})) sb_put(o, "        purr_task_touch();\n");
        sb_printf(o, "        purr_release_%s(&purr_gone->frame, PURR_IN_MATCH);\n"
                     "        purr_gone->task.wake = PURR_TASK_DONE;\n        break;\n    }\n", type_cname(ti->frame));
    }
    sb_put(o, "    default: return;\n    }\n"
              "    purr_waits_ended_early(purr_w, &purr_match_tasks, purr_kind, purr_i);\n}\n\n");
}

// purr_tasks_count and purr_tasks_cancel, for Task.Count and Task.CancelAll. Before the pass.
static void gen_task_asks(gen *g)
{
    if (!match_asks(g)) return;
    sb *o = &g->c;
    sb_put(o, "// Task.Count: an entity's tasks of `kinds` (NULL: of every kind) that have not ended and were not stopped. The\n"
              "// ones running now are counted too: the one being started, which has no row yet, and not one told to end.\n"
              "PURR_HELPER int32_t purr_tasks_count(purr_world *w, const purr_entity owner, const uint32_t *kinds, const uint32_t count)\n{\n"
              "    if (purr_entity_is_null(owner)) return 0;\n"
              "    uint32_t n = 0;\n"
              "    for (uint32_t k = 0; k < (kinds ? count : 1u); k++) {\n"
              "        const uint32_t kind = kinds ? kinds[k] : PURR_TASK_ANY;\n"
              "        if (!purr_tasks_going) { // No task is running: a system's own code asks\n"
              "            n += purr_waits_count(w, &purr_match_tasks, owner, kind, w->Time.tick);\n"
              "            continue;\n"
              "        }\n"
              "        const purr_task_at *at;\n"
              "        const uint32_t owned = purr_waits_owned(w, &purr_match_tasks, owner, kind, w->Time.tick, &at);\n"
              "        n += owned;\n"
              "        for (const purr_task_going *go = purr_tasks_going; go; go = go->outer) {\n"
              "            if (!purr_entity_equal(go->owner, owner) || (kind != PURR_TASK_ANY && go->kind != kind)) continue;\n"
              "            const bool stopped = go->stopped & (PURR_ENDS_ITSELF | PURR_ENDS_ALL);\n"
              "            if (go->row == PURR_WAIT_NONE) n += !stopped;\n"
              "            else if (stopped) { // Told to end, and in its row until its step is done\n"
              "                for (uint32_t i = 0; i < owned; i++) {\n"
              "                    if (at[i].kind == go->kind && at[i].row == go->row) { n--; break; }\n"
              "                }\n"
              "            }\n"
              "        }\n"
              "    }\n"
              "    return n > (uint32_t)INT32_MAX ? INT32_MAX : (int32_t)n;\n}\n\n");
    sb_put(o, "// Whether a [Coroutine]'s task of kind `task` can be awaiting a function of kind `kind` in its frame\n"
              "PURR_HELPER bool purr_task_awaits(const uint32_t task, const uint32_t kind)\n{\n    (void)kind;\n    switch (task) {\n");
    for (int i = 0; i < g->tasks.count; i++) {
        int count = 0;
        for (int k = 0; k < g->tasks.count; k++) {
            if (!coroutine_awaits(g, i, k)) continue;
            if (!count) sb_printf(o, "    case %du: return ", i);
            sb_printf(o, "%skind == %du", count++ ? " || " : "", k);
        }
        if (count) sb_put(o, ";\n");
    }
    sb_put(o, "    default: return false;\n    }\n}\n\n");
    const bool ends_after = any_coroutine_awaits(g, -1);
    if (ends_after) {
        sb_put(o, "// ...and whether one was told to end already and waits for the one it awaits to: naming it again does nothing, and\n"
                  "// naming what it awaits ends it now\n"
                  "PURR_HELPER bool purr_task_ends_after(const purr_world *w, const uint32_t task, const uint32_t row)\n{\n    switch (task) {\n");
        for (int i = 0; i < g->tasks.count; i++) {
            const task_info *ti = &g->tasks.items[i];
            sb own = {0};
            if (!task_waits(ti->fn) || !ti->fn->ended_by_name || !task_own(g, ti, &own)->fn->waits_each) continue;
            const char *id = task_id(ti->fn);
            sb_printf(o, "    case %du: return ((const purr_task_%s *)purr_table_get(&w->purr_tasks_%s, &purr_columns_tasks_%s, row, 0))->frame%s.purr_state < 0;\n",
                      i, id, id, id, own.data ? own.data : "");
        }
        sb_put(o, "    default: return false;\n    }\n}\n\n");
    }
    sb_put(o, "// Task.CancelAll: they end now, by kind and row, and go on no more. One that is running now (the task that\n"
              "// asks, or one it is inside) is told, and ends where it next waits.\n"
              "PURR_HELPER void purr_tasks_cancel(purr_world *w, const purr_entity owner, const uint32_t *kinds, const uint32_t count)\n{\n"
              "    if (purr_entity_is_null(owner)) return;\n"
              "    for (uint32_t k = 0; k < (kinds ? count : 1u); k++) {\n"
              "        const uint32_t kind = kinds ? kinds[k] : PURR_TASK_ANY;\n"
              "        for (purr_task_going *go = purr_tasks_going; go; go = go->outer) {\n"
              "            if (!purr_entity_equal(go->owner, owner)) continue;\n"
              "            if (kind == PURR_TASK_ANY) go->stopped |= PURR_ENDS_ALL;\n"
              "            else if (go->kind == kind) go->stopped |= PURR_ENDS_ITSELF;\n"
              "            else if (purr_task_awaits(go->kind, kind)) go->stopped |= PURR_ENDS_AWAITED;\n"
              "        }\n"
              "        const purr_task_at *at;\n");
    sb_printf(o, "        const uint32_t owned = purr_waits_owned(w, &purr_match_tasks, owner, %s, w->Time.tick, &at);\n"
              "        for (uint32_t i = 0; i < owned; i++) {\n%s"
              "            bool going = false;\n"
              "            for (const purr_task_going *go = purr_tasks_going; go && !going; go = go->outer) going = go->kind == at[i].kind && go->row == at[i].row;\n"
              "            if (!going) purr_task_end(w, at[i].kind, at[i].row);\n"
              "        }\n"
              "    }\n}\n\n",
              ends_after ? "PURR_TASK_ANY" : "kind",
              !ends_after ? "" : "            if (kind != PURR_TASK_ANY) {\n"
                                 "                const bool named = at[i].kind == kind;\n"
                                 "                if (!named && !purr_task_awaits(at[i].kind, kind)) continue;\n"
                                 "                if (named == purr_task_ends_after(w, at[i].kind, at[i].row)) continue;\n"
                                 "            }\n");
}

// purr_match_tasks: where the match keeps each kind's table, and how to ask whether a task was cancelled. After the
// tasks' row types and before anything that starts one.
static void gen_task_wait_tables(gen *g)
{
    if (!match_waits(g)) return;
    sb *o = &g->c;
    sb_put(o, "// The match's task tables, for what is kept beside them (purr/tasks.h)\n"
              "static const purr_task_kind purr_task_kinds[] = {\n");
    for (int i = 0; i < g->tasks.count; i++) {
        const decl *fn = g->tasks.items[i].fn;
        if (task_waits(fn)) sb_printf(o, "    {offsetof(purr_world, purr_tasks_%s), &purr_columns_tasks_%s}, // %d: " STR_FMT "\n",
                                      task_id(fn), task_id(fn), i, STR_ARG(fn->qualified));
        else sb_printf(o, "    {0, NULL}, // %d: none of it waits in the match\n", i);
    }
    sb_put(o, "};\n\n");
    const bool cancels = match_waits_cancel(g);
    if (cancels) {
        sb_put(o, "// Whether a task was cancelled through its handle: what the pass asked of every task\n"
                  "static bool purr_task_match_cancelled(const void *world, const uint32_t kind, const uint32_t row)\n{\n"
                  "    const purr_world *w = world;\n    switch (kind) {\n");
        for (int i = 0; i < g->tasks.count; i++) {
            const decl *fn = g->tasks.items[i].fn;
            if (!task_waits(fn) || !fn->handles_tasks) continue;
            const char *id = task_id(fn);
            sb_printf(o, "    case %du: {\n"
                         "        const purr_task_%s *t = purr_table_get(&w->purr_tasks_%s, &purr_columns_tasks_%s, row, 0);\n"
                         "        return t->frame.purr_handle_id && %spurr_task_match_status(w, t->frame.purr_handle_id, t->frame.purr_handle_slot) == 3;\n"
                         "    }\n", i, id, id, id, task_ends_where_it_waits(g, &g->tasks.items[i], "t->frame"));
        }
        sb_put(o, "    default: return false;\n    }\n}\n\n");
    }
    sb_printf(o, "static const purr_task_tables purr_match_tasks = {purr_task_kinds, %du, offsetof(purr_world, purr_waiting),\n"
                 "                                                 offsetof(purr_world, entities), %s};\n\n",
              g->tasks.count, cancels ? "purr_task_match_cancelled" : "NULL");
    if (!match_asks(g)) return;
    // What Task.Count and Task.CancelAll are told of the tasks that are running a step now, which are in no list a
    // look from their owner finds as they will be: the one being started has no row yet, and one told to end is in
    // its row until its step is done
    sb_put(o, "enum { PURR_ENDS_ITSELF = 1, PURR_ENDS_AWAITED = 2, PURR_ENDS_ALL = 4 };\n"
              "typedef struct purr_task_going {\n"
              "    struct purr_task_going *outer; // The task whose step started this one, or that the pass went on with\n"
              "    purr_entity owner;\n"
              "    uint32_t kind, row; // row: PURR_WAIT_NONE while it is being started\n"
              "    const void *frame; // Its own, which none of a function it awaits is\n"
              "    uint32_t stopped; // What Task.CancelAll named: its function, one it awaits, or every task (it ends where it next waits)\n"
              "} purr_task_going;\n"
              "static _Thread_local purr_task_going *purr_tasks_going;\n"
              "PURR_HELPER int32_t purr_tasks_count(purr_world *w, purr_entity owner, const uint32_t *kinds, uint32_t count);\n"
              "PURR_HELPER void purr_tasks_cancel(purr_world *w, purr_entity owner, const uint32_t *kinds, uint32_t count);\n\n");
}

// The match's pass.
static void gen_task_wait_pass(gen *g)
{
    sb *o = &g->c;
    const bool slots = g->prog->task_slots[0] != NULL;
    if (slots)
        sb_put(o, "// What the match's pass works in where tasks can await tasks: this thread's, kept from pass to pass and never\n"
                  "// freed (a thread runs one pass at a time, and a pass runs no other)\n"
                  "static _Thread_local struct {\n"
                  "    purr_due *due;\n"
                  "    uint32_t *by_slot, *stack;\n"
                  "    uint32_t due_room, by_slot_room, stack_room;\n"
                  "} purr_pass_kept;\n"
                  "PURR_HELPER void *purr_pass_room(void *items, uint32_t *room, const uint64_t count, const size_t size, const bool zeroed)\n{\n"
                  "    if (count <= *room) return items;\n"
                  "    uint64_t grown = *room ? *room : 64u;\n"
                  "    while (grown < count) grown *= 2u;\n"
                  "    if (grown > UINT32_MAX || grown > SIZE_MAX / size) purr_out_of_memory();\n"
                  "    items = realloc(items, (size_t)grown * size);\n"
                  "    if (!items) purr_out_of_memory();\n"
                  "    if (zeroed) memset((uint8_t *)items + (size_t)*room * size, 0, (size_t)(grown - *room) * size);\n"
                  "    *room = (uint32_t)grown;\n"
                  "    return items;\n}\n\n");
    sb_put(o, "static void purr_run_tasks(purr_world *purr_w)\n{\n"
              "    const int32_t purr_now = purr_w->Time.tick;\n"
              "    const purr_task_at *purr_ending;\n"
              "    const purr_wait_due *purr_going;\n"
              "    uint32_t purr_ending_count, purr_count;\n");
    if (predicts_near(g) && comp_stored_count(g, g->prog->predict_far->index))
        sb_put(o, "    if (!purr_w->purr_predicting && purr_w->purr_waiting.far_skipped) purr_waits_free(&purr_w->purr_waiting);\n");
    sb_put(o, "    if (!purr_waits_pass(purr_w, &purr_match_tasks, purr_now, &purr_ending, &purr_ending_count, &purr_going, &purr_count)) return;\n");
    // Every task whose handle was cancelled before this point is among the ones to end (purr_waits_stop, and a world
    // made from its tables asks of each): a task that goes on is asked only if one was cancelled since, by a task
    // that went on before it in this pass
    if (match_waits_cancel(g)) sb_put(o, "    const uint32_t purr_pass_cancels = purr_task_cancels;\n");
    // The ones that end with their owner or their cancellation, before any goes on
    sb_put(o, "    for (uint32_t purr_e = 0; purr_e < purr_ending_count; purr_e++) {\n"
              "        const uint32_t purr_i = purr_ending[purr_e].row;\n"
              "        switch (purr_ending[purr_e].kind) {\n");
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        if (!task_waits(ti->fn)) continue;
        const char *id = task_id(ti->fn);
        sb_printf(o, "        case %du: {\n"
                     "            purr_task_%s *purr_gone = purr_table_cell(&purr_w->purr_tasks_%s, &purr_columns_tasks_%s, purr_i, 0);\n", i, id, id, id);
        if (ti->fn->handles_tasks) sb_printf(o, "            purr_task_match_complete_%s(purr_w, &purr_gone->frame, PURR_TASK_GONE%s);\n", id,
                                              handles_by_start(g, false) ? ", purr_gone->task.owner" : "");
        if (holds_match_task(g, (type){TY_STRUCT, ti->frame})) sb_put(o, "            purr_task_touch(); // Its frame's handles go\n");
        sb_printf(o, "            purr_release_%s(&purr_gone->frame, PURR_IN_MATCH);\n"
                     "            purr_gone->task.wake = PURR_TASK_DONE;\n            break;\n        }\n", type_cname(ti->frame));
    }
    sb_put(o, "        default: break;\n        }\n"
              "        purr_waits_went_far(purr_w, &purr_match_tasks, PURR_WAIT_NONE, purr_ending[purr_e].kind, purr_i, 0u, PURR_TASK_DONE);\n    }\n");
    sb_put(o, "    const uint64_t purr_mark = purr_scratch_mark();\n");
    if (predicts_near(g) && comp_stored_count(g, g->prog->predict_far->index))
        sb_put(o, "    uint32_t purr_far_hint = 0u;\n    (void)purr_far_hint;\n");
    if (slots) {
        // A task awaited by another that is due too goes on before it, whatever order they started in: each due
        // task's handle and the one it waits for, as the pass always listed them
        // (In this thread's memory, kept from pass to pass: a pass allocates nothing once it has grown to what its
        // world needs. The places by slot are all 0 between passes, and only a pass in which some task awaits
        // another fills them, and the stack: the others go straight down their list.)
        sb_put(o, "    const int32_t purr_slots = purr_list_count(purr_w->");
        sb_put(o, task_store_name(g, false));
        sb_put(o, ".slots);\n"
                  "    purr_due *const purr_due_list = purr_pass_kept.due = purr_pass_room(purr_pass_kept.due, &purr_pass_kept.due_room, purr_count, sizeof(purr_due), false);\n"
                  "    uint32_t purr_awaits = 0;\n"
                  "    for (uint32_t i = 0; i < purr_count; i++) {\n"
                  "        purr_due *due = &purr_due_list[i];\n"
                  "        *due = (purr_due){.order = purr_going[i].order, .kind = purr_going[i].kind, .row = purr_going[i].row, .slot = -1, .waiting_slot = -1};\n"
                  "        switch (due->kind) {\n");
        for (int i = 0; i < g->tasks.count; i++) {
            const task_info *ti = &g->tasks.items[i];
            if (!task_waits(ti->fn)) continue;
            const char *id = task_id(ti->fn);
            sb_printf(o, "        case %du: {\n"
                         "            const purr_task_%s *purr_t = purr_table_get(&purr_w->purr_tasks_%s, &purr_columns_tasks_%s, due->row, 0);\n", i, id, id, id);
            // (Where the slots are a table by the handle's number, its place there is what the pass goes by)
            const bool found = handles_by_start(g, false);
            if (ti->fn->handles_tasks) sb_printf(o, "            due->id = purr_t->frame.purr_handle_id; due->slot = %s;\n",
                                                 found ? "purr_task_match_at(purr_w, due->id, 0)" : "purr_t->frame.purr_handle_slot");
            sb_printf(o, "            purr_task_waiting_%s(&purr_t->frame, &due->waiting_id, &due->waiting_slot);\n%s            break;\n        }\n",
                      type_cname(ti->frame), found ? "            if (due->waiting_id) due->waiting_slot = purr_task_match_at(purr_w, due->waiting_id, 0);\n" : "");
        }
        sb_put(o, "        default: break;\n        }\n"
                  "        purr_awaits += due->waiting_id != 0;\n"
                  "    }\n"
                  "    uint32_t *purr_by_slot = NULL, *purr_stack = NULL;\n"
                  "    if (purr_awaits) {\n"
                  "        purr_by_slot = purr_pass_kept.by_slot = purr_pass_room(purr_pass_kept.by_slot, &purr_pass_kept.by_slot_room, (uint64_t)(uint32_t)purr_slots + 1u, sizeof(uint32_t), true);\n"
                  "        purr_stack = purr_pass_kept.stack = purr_pass_room(purr_pass_kept.stack, &purr_pass_kept.stack_room, purr_count, sizeof(uint32_t), false);\n"
                  "        for (uint32_t i = 0; i < purr_count; i++) {\n"
                  "            const purr_due *due = &purr_due_list[i];\n"
                  "            if (due->id && due->slot >= 0 && due->slot < purr_slots) purr_by_slot[due->slot] = i + 1u;\n"
                  "        }\n"
                  "    }\n"
                  "    for (uint32_t purr_d = 0; purr_d < purr_count; purr_d++) {\n"
                  "        uint32_t purr_top = 0, purr_current = purr_d;\n"
                  "        for (;;) {\n"
                  "        purr_due *due = &purr_due_list[purr_current];\n"
                  "        if (!due->seen) {\n"
                  "            due->seen = 1;\n"
                  "            if (purr_awaits && due->waiting_id && due->waiting_slot >= 0 && due->waiting_slot < purr_slots) {\n"
                  "                const uint32_t next = purr_by_slot[due->waiting_slot];\n"
                  "                if (next && purr_due_list[next - 1u].id == due->waiting_id && !purr_due_list[next - 1u].seen) {\n"
                  "                    purr_stack[purr_top++] = purr_current; purr_current = next - 1u; continue;\n"
                  "                }\n"
                  "            }\n"
                  "        }\n"
                  "        if (due->seen == 1) {\n"
                  "        due->seen = 2;\n"
                  "        const purr_task_at purr_due_v = {due->kind, due->row};\n"
                  "        const uint32_t purr_at = purr_current;\n");
    } else sb_put(o, "    for (uint32_t purr_d = 0; purr_d < purr_count; purr_d++) {\n"
                     "        const purr_task_at purr_due_v = {purr_going[purr_d].kind, purr_going[purr_d].row};\n"
                     "        const uint32_t purr_at = purr_d;\n");
    sb_put(o, "        switch (purr_due_v.kind) {\n");
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        if (!task_waits(ti->fn)) continue;
        const char *id = task_id(ti->fn);
        const char *bindings = task_takes_bindings(ti->fn) ? ", NULL" : "";
        sb_printf(o, "        case %du: { // " STR_FMT "\n", i, STR_ARG(ti->fn->qualified));
        // A copy goes on, as tasks it starts may move the table's rows
        sb_printf(o, "            const purr_task_%s *purr_t = purr_table_get(&purr_w->purr_tasks_%s, &purr_columns_tasks_%s, purr_due_v.row, 0);\n",
                  id, id, id);
        sb_put(o, "            const purr_task purr_task_v = purr_t->task;\n");
        // Ended since the pass began, or looked at and not due (one whose time is the pass after this one waits
        // among the ones to look at: purr/tasks.h). Nothing ran: there is no scratch to give back and no heap to
        // flush
        sb_put(o, "            if (purr_task_v.wake < 0 || purr_task_v.wake > purr_now) goto purr_looked;\n");
        if (predicts_near(g) && comp_stored_count(g, g->prog->predict_far->index) && prediction_plan_of(g)->private_tasks[i])
            sb_printf(o, "            if (purr_w->purr_predicting && purr_has_purr_far_hinted(purr_w, purr_task_v.owner, &purr_far_hint)) {\n"
                         "                purr_waits_skip_far(purr_w, &purr_match_tasks, purr_at, %du, purr_due_v.row, purr_task_v.order);\n"
                         "                goto purr_looked;\n"
                         "            }\n", i);
        if (sharded(g)) { // A resume that touched another shard's waits, and goes on at a later tick
            sb_printf(o, "            if (purr_w->purr_shard_state.shard) {\n"
                         "                purr_shard_code = %du;\n                purr_shard_this = purr_task_v.owner;\n"
                         "                purr_shard_occurrence = purr_task_v.order;\n"
                         "                if (purr_shard_skips(purr_w->purr_shard_now, purr_shard_code, purr_shard_this, purr_shard_occurrence)) goto purr_looked;\n"
                         "            }\n",
                      shard_code_task(g->prog, i));
        }
        sb_printf(o, "            %s purr_f = purr_t->frame;\n", type_cname(ti->frame));

        // A step of a task whose frame holds handles can let one go: a local out of scope, its end (task_trace_codegen.inc)
        if (holds_match_task(g, (type){TY_STRUCT, ti->frame})) sb_put(o, "            purr_task_touch();\n");
        gen_task_running_enter(g, ti, false, "purr_f", "            ");
        gen_task_going_enter(g, i, "purr_task_v.owner", "purr_due_v.row", "purr_f", "            ");
        // Its handle is asked before it goes on only if this thread cancelled a handle since the pass began (a task
        // some earlier one of this pass cancelled ends here), and after its step only if it cancelled one meanwhile
        // (purr_task_cancels): nothing else makes a handle that was good say otherwise while its task waits or runs
        if (ti->fn->handles_tasks)
            sb_printf(o, "            const uint32_t purr_cancels = purr_task_cancels;\n"
                         "            int32_t purr_r = purr_pass_cancels != purr_cancels && purr_f.purr_handle_id && %spurr_task_match_status(purr_w, purr_f.purr_handle_id, purr_f.purr_handle_slot) == 3 ? PURR_TASK_GONE :\n"
                         "                %s(purr_w, &purr_f, purr_task_v.owner, purr_task_v.owner_local != 0, purr_task_v.scene%s);\n",
                      task_ends_where_it_waits(g, ti, "purr_f"), task_resume_name(ti->fn, false), bindings);
        else sb_printf(o, "            int32_t purr_r = %s(purr_w, &purr_f, purr_task_v.owner, purr_task_v.owner_local != 0, purr_task_v.scene%s);\n",
                       task_resume_name(ti->fn, false), bindings);
        gen_task_running_leave(g, "            ");
        gen_task_going_leave(g, ti, "purr_f", "            ");
        if (ti->fn->handles_tasks) {
            sb_printf(o, "            if (purr_cancels != purr_task_cancels && purr_f.purr_handle_id && %spurr_task_match_status(purr_w, purr_f.purr_handle_id, purr_f.purr_handle_slot) == 3) purr_r = PURR_TASK_GONE;\n",
                      task_ends_where_it_waits(g, ti, "purr_f"));
            sb_printf(o, "            if (purr_r < 0) purr_task_match_complete_%s(purr_w, &purr_f, purr_r%s);\n", id,
                      handles_by_start(g, false) ? ", purr_task_v.owner" : "");
        }
        sb_printf(o, "            if (purr_r < 0) purr_release_%s(&purr_f, PURR_IN_MATCH);\n", type_cname(ti->frame));
        sb_printf(o, "            purr_task_%s *purr_back = purr_table_cell(&purr_w->purr_tasks_%s, &purr_columns_tasks_%s, purr_due_v.row, 0);\n",
                  id, id, id);
        sb_put(o, "            purr_back->frame = purr_f;\n");
        sb_put(o, "            purr_back->task.wake = purr_r < 0 ? PURR_TASK_DONE : purr_r;\n");
        if (journals_clients(g->prog)) sb_put(o, "            purr_back->task.went = purr_task_went(purr_w);\n");
        sb_printf(o, "            purr_waits_went(purr_w, &purr_match_tasks, purr_at, %du, purr_due_v.row, purr_task_v.order, purr_back->task.wake);\n", i);
        if (sharded(g)) sb_put(o, "            purr_shard_code = 0u;\n");
        sb_put(o, "            break;\n        }\n");
    }
    sb_put(o, "        default: break;\n        }\n");
    sb_put(o, "        purr_scratch_reset(purr_mark);\n        purr_heaps_flush(&purr_w->heap);\n        purr_looked:;\n");
    if (slots) sb_put(o, "        }\n"
                         "        if (!purr_top) break;\n"
                         "        purr_current = purr_stack[--purr_top];\n"
                         "        }\n"
                         "    }\n"
                         "    for (uint32_t i = 0; purr_awaits && i < purr_count; i++) { // The places by slot, left all 0 as they were found\n"
                         "        const purr_due *due = &purr_due_list[i];\n"
                         "        if (due->id && due->slot >= 0 && due->slot < purr_slots) purr_by_slot[due->slot] = 0u;\n"
                         "    }\n");
    else sb_put(o, "    }\n");
    // The ended ones leave their tables: each table's from its last row down, the last row taking a row's place
    sb_put(o, "    const purr_task_at *purr_leaving;\n"
              "    const uint32_t purr_left = purr_waits_leaving(purr_w, &purr_match_tasks, &purr_leaving);\n"
              "    for (uint32_t purr_e = 0; purr_e < purr_left; purr_e++) {\n"
              "        const uint32_t purr_i = purr_leaving[purr_e].row;\n");
    if (match_waits_cancel(g)) {
        // The task that moves into the row says so to its handle
        sb_put(o, "        switch (purr_leaving[purr_e].kind) {\n");
        for (int i = 0; i < g->tasks.count; i++) {
            const task_info *ti = &g->tasks.items[i];
            if (!task_waits(ti->fn) || !ti->fn->handles_tasks) continue;
            const char *id = task_id(ti->fn);
            sb_printf(o, "        case %du:\n"
                         "            if (purr_i + 1u < purr_w->purr_tasks_%s.count) {\n"
                         "                const purr_task_%s *last = purr_table_get(&purr_w->purr_tasks_%s, &purr_columns_tasks_%s, purr_w->purr_tasks_%s.count - 1u, 0);\n"
                         "                if (last->task.wake >= 0 && last->frame.purr_handle_id) purr_task_match_bind(purr_w, last->frame.purr_handle_id, last->frame.purr_handle_slot, (int32_t)purr_i);\n"
                         "            }\n            break;\n", i, id, id, id, id, id);
        }
        sb_put(o, "        default: break;\n        }\n");
    }
    sb_put(o, "        purr_waits_remove(purr_w, &purr_match_tasks, purr_leaving[purr_e].kind, purr_i);\n    }\n}\n\n");
}
