// A task started with a component the starting code holds for another: the one an Edit changes, or a function's own
// parameter.
// Included by codegen.c.
//
// A start runs the task's resume function, which takes its entity's components from the world itself. Code that
// starts a task for the entity it runs for puts back what it changed of that entity's components first and takes
// them again after (gen_entity_copies). Here the component is held by other code: an Edit's block, which has a
// copy of the edited entity's, or the code that called a function with it, whose copy the function has by its
// address (`mut`) or as a value. The task is the entity's the component is of, which an Edit's block and a function
// handed such a component know by name (owner_name: purr_owner_entity_<name>).

// The component a start names that is so held, or NULL
static const param *task_held(const expr *arg)
{
    if (!arg || arg->kind != E_NAME || arg->bind != BIND_PARAM) return NULL;
    const param *p = arg->param;
    if (p->type.kind != TY_COMPONENT) return NULL;
    return p->edit || (p->function_param && !p->task_ref) ? p : NULL;
}

// What a task started with one belongs to (expr.task_for), as C arguments: the entity the component is of, whether
// that is this machine's, and the scene of the code that starts it, which what the task spawns joins
static const char *task_owner_for(gen *g, const expr *held, const bool local)
{
    sb b = {0};
    gen_component_owner(g, &b, held);
    sb_printf(&b, ", %s, ", held->param->type.decl->is_local ? "true" : "false");
    if (g->task) sb_put(&b, "purr_scene");
    else if (own_routine(g)) sb_put(&b, "purr_task_scene");
    else sb_put(&b, g->has_scene && g->scene_local == local ? scene_expr(g) : "(purr_entity){0}");
    return b.data;
}

// Around the start of `fn` by `call`: before it (`put`), what the holder changed of each such component goes back
// to the world, and after it the holder takes the component again, with what the task's first step did. Through
// the holder's own pointer, so a function's `mut` parameter leaves its caller's copy as the task left the entity.
// A function's read-only component is a value: the code that called it put it back (task_held_put).
static void gen_task_held(gen *g, const expr *call, const decl *fn, const bool local, const char *worlds, const bool put)
{
    for (int i = 0; i < call->args.count && i < fn->params.count; i++) {
        if (!fn->params.items[i].task_ref) continue;
        const param *p = task_held(call->args.items[i]);
        if (!p || p->mode != PARAM_MUT) continue;
        const decl *d = p->type.decl;
        if (!d->is_local && local) continue; // Local code has the match as it was drawn: nothing of it to put back
        sb owner = {0};
        gen_component_owner(g, &owner, call->args.items[i]);
        const char *const world = d->is_local ? "purr_l" : local ? "purr_w" : worlds;
        indent(g, &g->c);
        // One the run has just added is the Add's, for the holder and the task's first step both (made.h)
        if (d->added_looked) {
            sb_printf(&g->c, "if (__extension__({ purr_entity purr_held = %s; !purr_added_%s(%s, &purr_held); })) ", owner.data, type_cname(d), world);
        }
        sb_printf(&g->c, "(void)purr_%s_%s(%s, %s, %s);\n", put ? "store" : "load", type_cname(d), world, owner.data, local_cname(g, p->name));
    }
}

// A call hands a function, as a value, the component the function starts a task with (param.task_own), and the
// calling code holds that component to change: what it changed goes back to the world before the call, since the
// task takes the component from its entity. The C of that, or NULL where nothing is owed: the function takes it by
// its address and puts it back itself where it starts, or the calling code only reads it.
static const char *task_held_put(gen *g, const param *to, const expr *arg)
{
    if (!to->task_own || to->type.kind != TY_COMPONENT || to->mode == PARAM_MUT) return NULL;
    if (arg->kind != E_NAME || arg->bind != BIND_PARAM || arg->param->mode != PARAM_MUT || arg->param->is_out) return NULL;
    const decl *d = arg->param->type.decl;
    if (!d->is_local && has_local(g)) return NULL; // As gen_entity_copies: local code changes nothing of the match's
    sb b = {0};
    sb_printf(&b, "(void)purr_store_%s(%s, ", type_cname(d), d->is_local ? "purr_l" : "purr_w");
    gen_component_owner(g, &b, arg);
    sb_printf(&b, ", %s)", local_cname(g, arg->param->name));
    return b.data;
}
