// What `purrc --schedule` says of tasks that take the World (compiler/src/task_world.inc).
// Part of parallel.c.
//
// A task's steps after its first wait are no system's: they run in the pass at the tick's end, one task at a time,
// so nothing waits for them and they wait for nothing. What a task reaches through its World before its first wait
// runs inside the system that starts it, and is among that system's own reads and writes above. Each system that
// starts such a task says which of the two it is; the closing list says each task's whole reach and its start's.

// Each use of `start_uses` as archetypes, as settle_reaches does a function's own
static void settle_task_reaches(program *prog)
{
    for (int i = 0; i < prog->decls.count; i++) {
        decl *fn = prog->decls.items[i];
        for (int j = 0; j < fn->start_uses.count; j++) {
            world_use *u = &fn->start_uses.items[j];
            world_reach *sides[2] = {&u->reads, &u->writes_of};
            for (int s = 0; s < 2; s++) {
                sides[s]->where = reach_archetypes(prog, u->component, sides[s]);
                sides[s]->own = sides[s]->where ? false : sides[s]->any;
                sides[s]->said = sides[s]->where ? reach_kinds(prog, sides[s], false) : NULL;
                sides[s]->said_above = sides[s]->where ? reach_kinds(prog, sides[s], true) : NULL;
            }
        }
    }
}

// "writes Health of entities with Enemy; reads any entity's Armor": what a list of uses reaches through the World.
// False where it's nothing.
static bool put_task_reach(sb *out, const world_use_list *uses)
{
    int parts = 0;
    for (int writes = 1; writes >= 0; writes--) {
        sb names = {0};
        int count = 0, written = 0;
        for (int i = 0; i < uses->count; i++) count += world_use_said(&uses->items[i], writes) == 1;
        for (int i = 0; i < uses->count; i++) {
            const world_use *u = &uses->items[i];
            if (world_use_said(u, writes) != 1) continue;
            sb_put(&names, written == 0 ? "" : written == count - 1 ? " and " : ", ");
            put_decl_name(&names, u->component, "", NULL);
            written++;
        }
        if (count) sb_printf(out, "%s%s any entity's %s", parts++ ? "; " : "", writes ? "writes" : "reads", names.data);
        for (int i = 0; i < uses->count; i++) {
            const world_use *u = &uses->items[i];
            if (world_use_said(u, writes) != 2) continue;
            sb_printf(out, "%s%s ", parts++ ? "; " : "", writes ? "writes" : "reads");
            put_decl_name(out, u->component, "", NULL);
            sb_put(out, " of ");
            put_reach(out, writes ? &u->writes_of : &u->reads, "", NULL);
        }
    }
    return parts > 0;
}

// A system that starts tasks: one line for each, with no margin and no end of line, as `purrc --schedule` and an
// editor's line above the system both say it (ast.h). First those that take the World: whether what the task
// reaches before its first wait is among the system's own reads and writes, or it reaches nothing until it has
// waited. Then those whose queries the start leaves out (task_world.inc, "A query left out"): the task goes through
// them only once it has waited, so nothing of their entities is among the system's reads. False past the last.
bool task_start_said(const decl *sys, const int which, sb *out, const decl **started)
{
    const int worlds = sys->task_starts.count;
    if (which < 0 || which >= worlds + sys->task_query_starts.count) return false;
    const decl *task = which < worlds ? sys->task_starts.items[which] : sys->task_query_starts.items[which - worlds];
    if (started) *started = task;
    sb_put(out, "starts ");
    put_decl_name(out, task, "", NULL);
    if (which >= worlds) {
        int own = 0;
        for (int k = 0; k < task->params.count; k++) own += task->params.items[k].mode == PARAM_QUERY;
        sb_printf(out, ": it goes through its %s only once it has waited, at the tick's end, so its start reads nothing here",
                  own == 1 ? "query" : "queries");
        return true;
    }
    sb reach = {0};
    if (put_task_reach(&reach, &task->start_uses)) {
        sb_printf(out, ": what it reaches through its World before its first wait is this system's (%s)", reach.data);
    } else {
        sb_put(out, ": it reaches nothing through its World until it has waited, and what it reaches then is its task's, "
                    "at the tick's end");
    }
    return true;
}

static void put_task_starts(sb *out, const decl *sys)
{
    for (int i = 0;; i++) {
        sb line = {0};
        if (!task_start_said(sys, i, &line, NULL)) return;
        sb_printf(out, "         %s\n", line.data);
    }
}

// After "Tasks go on after the tick's changes...": each task that takes the World, with what it reaches as it goes
// on and how much of that its start does
static void put_task_worlds(sb *out, const program *prog)
{
    bool any = false;
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *fn = prog->decls.items[i];
        if (!fn->task_world || !fn->is_async) continue;
        if (!any) {
            sb_put(out, "Tasks that take the World reach other entities as they go on, one task at a time, so no system waits for "
                        "that. What one reaches before its first wait is the reach of the code that starts it:\n");
        }
        any = true;
        sb whole = {0}, start = {0};
        sb_put(out, "         ");
        put_decl_name(out, fn, "", NULL);
        sb_put(out, ": ");
        if (!put_task_reach(&whole, &fn->world_uses)) sb_put(&whole, "reaches nothing through its World");
        sb_put(out, whole.data);
        if (!put_task_reach(&start, &fn->start_uses)) sb_put(out, "; nothing before its first wait\n");
        else if (strcmp(start.data, whole.data) == 0) sb_put(out, "; before its first wait too\n");
        else sb_printf(out, "; before its first wait, %s\n", start.data);
    }
}
