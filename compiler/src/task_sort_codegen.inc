// A sort with a comparison in a task's code.
// The comparison is a C function of its own, as everywhere (gen_sort_functions), and
// is generated with the task still set, so each name in it is written as the task's body writes it. What it is
// handed is therefore the body's own: its worlds, its frame (the event it was started for and its generator are
// in it; sort_captures adds the generator where the comparison rolls), the entity it belongs to, and each
// parameter as the body has it. A component is the copy the resume function took for this step and a singleton
// is the world's own, both by their address; a value is the C local the body took back from its frame. The
// body's locals follow, as for any code (sort_captures).
//
// A comparison can't wait, start a task or change anything outside it (check_compare_expr), so nothing of the
// frame is written through what it is handed, and no wait lies between the captures and the sort that uses them.

// Its C name. A task's made-up names start at 0 for each task (gen_task_resume), which is right for what is
// inside its function and would give two tasks' comparisons one name in the file: so a comparison is named by
// its task, which is one function in one world, and by its place among that task's sorts.
static const char *task_sort_name(const gen *g, const int index)
{
    sb b = {0};
    sb_printf(&b, "%s_cmp%d", task_resume_name(g->task->info->fn, g->task->local), index);
    return b.data;
}

static void task_sort_captures(gen *g, capture_list *out)
{
    const gen_task *t = g->task;
    const decl *fn = t->info->fn;
    if (t->local) {
        capture(out, "const purr_world *", "purr_w");
        capture(out, "purr_local *", "purr_l");
    } else {
        capture(out, "purr_world *", "purr_w");
    }
    capture(out, ptr_type("", type_cname(t->info->frame)), "purr_f");
    capture(out, "purr_entity", "purr_this");
    capture(out, "bool", "purr_this_local");
    capture(out, "purr_entity", "purr_scene");
    for (int i = 0; i < fn->params.count; i++) {
        const param *p = &fn->params.items[i];
        if (p->mode == PARAM_WITH || p->mode == PARAM_WITHOUT) continue;
        if (p->mode == PARAM_EVENT) {
            capture(out, ptr_type("const ", c_type(p->type)), trigger_cname(g, fn));
            continue;
        }
        if (p->type.kind == TY_WORLD || p->type.kind == TY_QUERY) continue; // The worlds above; a query's loop finds its rows
        const char *name = local_cname(g, p->name);
        if (p->type.kind == TY_COMPONENT || p->type.kind == TY_SINGLETON) {
            const bool whole = p->type.kind == TY_COMPONENT || p->mode == PARAM_MUT; // As gen_task_resume declares each
            capture(out, ptr_type(whole ? "" : "const ", c_type(p->type)), name);
            if (has_fields_ptr(p)) {
                capture(out, ptr_type(p->mode == PARAM_MUT ? "" : "const ", type_cname(local_part_of(p->type))), fields_name(g, p->name));
            }
            continue;
        }
        capture(out, c_type(p->type), name);
    }
}
