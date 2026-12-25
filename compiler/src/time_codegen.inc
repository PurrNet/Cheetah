// The match's clock in a program that changes its time scale (Time.Scale, builtins.h). Included by
// codegen.c. A program that never does has none of this, and its Time is `tick`, `dt` and `t` as they always were.
//
// The state is the singleton Time.Scale: the scale, and what the match has lost to it. What a tick makes of it is
// Time's, worked out by purr_time_latch for the tick to come: as the match starts, as each tick ends (so views read the
// clock as it is) and as it begins, and after a handler that changes the scale before any tick. In a tick the clock
// stays as it began, for its systems and for what they and its commands send: a change counts from the next.
//
// Code on the step's side, which is a [FixedStep] system, a handler of a [FixedStep] event and a task after Wait.Steps,
// is handed the step's own Time (purr_world.purr_step_time) where any other is handed the tick's. What it calls is
// handed the same, so one function reads the right delta from both.

// Whether code is on the step's side whenever it runs
static bool on_step_side(const gen *g, const decl *code)
{
    if (!g->prog->time_scale || !code || code->is_view || code->is_local) return false;
    return code->is_handler ? code->event && code->event->fixed_step : code->fixed_step;
}

// The match's singleton of parameter `p` as `code` is handed it, in the world
static const char *singleton_place(const gen *g, const decl *code, const param *p)
{
    return p->type.decl == g->prog->time && !p->verified && on_step_side(g, code) ? "purr_step_time" : type_cname(p->type.decl);
}

static void gen_time_world(gen *g, sb *o)
{
    if (!g->prog->time_scale) return;
    sb_put(o, "    Time purr_step_time; // Time, as the fixed step's side reads it: made of it, never hashed or packed\n"
              "    bool purr_ticking; // A tick has begun: its clock stays as it is until the next\n");
}

static void gen_time(gen *g)
{
    if (!g->prog->time_scale) return;
    sb *o = &g->c;
    const char *scale = type_cname(g->prog->time_scale);
    sb_printf(o, "// What the match's clock says in this tick, from its scale and what the match has lost to it\n"
                 "PURR_HELPER void purr_time_latch(purr_world *w)\n{\n"
                 "    const %s *const s = &w->%s;\n    Time *const t = &w->Time;\n", scale, scale);
    sb_put(o, "    const double before = (double)t->tick - s->lost;\n"
              "    t->rate = s->value;\n"
              "    t->delta = s->value * t->dt;\n"
              "    t->now = (float)before * t->dt;\n"
              "    t->ticks = before + (double)s->value - 1.0;\n"
              "    t->steps = (int32_t)((uint32_t)t->tick - (uint32_t)s->missed);\n"
              "    t->stepNow = (float)t->steps * t->dt;\n"
              "    t->stepping = s->owed + s->value >= 1.0f;\n"
              "    w->purr_step_time = *t;\n"
              "    w->purr_step_time.delta = t->dt;\n"
              "    w->purr_step_time.now = t->stepNow;\n"
              "    w->purr_step_time.onStep = true;\n}\n\n");
    sb_printf(o, "// The tick is over, and Time.tick is the next one's\n"
                 "PURR_HELPER void purr_time_advance(purr_world *w)\n{\n"
                 "    %s *const s = &w->%s;\n%s"
                 "        s->lost += 1.0 - (double)w->Time.rate;\n"
                 "        s->owed += w->Time.rate;\n"
                 "        if (s->owed >= 1.0f) s->owed -= 1.0f;\n"
                 "        else s->missed = (int32_t)((uint32_t)s->missed + 1u);\n"
                 "    }\n    w->purr_ticking = false;\n    purr_time_latch(w);\n}\n\n",
              scale, scale, sharded(g) ? "    if (!w->purr_shard_state.shard || w->purr_shard_state.role == PURR_SHARD_ROOT_ROLE) { // The others take the root's\n"
                                       : "    {\n");
}

// Whether a handler can change the match's scale
static bool changes_scale(const gen *g, const decl *h)
{
    for (int i = 0; g->prog->time_scale && !h->is_local && i < h->params.count; i++) {
        const param *p = &h->params.items[i];
        if (p->type.kind == TY_SINGLETON && p->type.decl == g->prog->time_scale && p->mode == PARAM_MUT) return true;
    }
    return false;
}

// After a handler that can: as the match starts, its first tick is still to come, and runs at the new scale
static void gen_time_changed(gen *g, const decl *h)
{
    if (h && changes_scale(g, h)) sb_put(&g->c, "    if (!purr_w->purr_ticking) purr_time_latch(purr_w);\n");
}

// ---- Tasks ----

// Which side of the step a task's code is on from here, as it waits (purr_frame_<Task>.purr_on_step)
static void gen_task_side(gen *g, const bool step)
{
    if (g->prog->time_scale && !g->task->local) line(g, &g->c, "purr_f->purr_on_step = %d;", step);
}

// The side a task starts on: its starter's
static void gen_task_start_side(gen *g, const expr *call, const decl *fn, const char *frame)
{
    if (!g->prog->time_scale) return;
    if (g->task) {
        if (!g->task->local) line(g, &g->c, "%s.purr_on_step = purr_f->purr_on_step;", frame);
        return;
    }
    // Code that isn't a task's says by the Time it hands over. A task handed none reads no clock, and nor does what it calls
    for (int i = 0; i < call->args.count && i < fn->params.count; i++) {
        const param *p = &fn->params.items[i];
        if (p->type.kind != TY_SINGLETON || p->type.decl != g->prog->time) continue;
        sb time = {0};
        gen_as(g, &time, call->args.items[i], call->arg_want.items[i]);
        line(g, &g->c, "%s.purr_on_step = (%s).onStep;", frame, time.data);
        return;
    }
}

// The Time a task's code reads, by the side it's on
static const char *task_time_place(const gen *g, const param *p, const bool local)
{
    return g->prog->time_scale && !local && p->type.decl == g->prog->time ? "purr_f->purr_on_step ? &purr_w->purr_step_time : &purr_w->Time" : NULL;
}

// After an awaited task, which went on until its end in this step: on the side it ended on
static void gen_task_awaited_side(gen *g, const char *child)
{
    if (!g->prog->time_scale || g->task->local) return;
    line(g, &g->c, "purr_f->purr_on_step = %s.purr_on_step;", child);
    const decl *fn = g->task->info->fn;
    for (int i = 0; i < fn->params.count; i++) {
        const param *p = &fn->params.items[i];
        if (p->type.kind != TY_SINGLETON || p->type.decl != g->prog->time || (p->mode != PARAM_READ && p->mode != PARAM_MUT)) continue;
        line(g, &g->c, "%s = %s;", local_cname(g, p->name), task_time_place(g, p, false));
    }
}

// Where the match's waits that follow its scale keep what they wait for: a count of scaled ticks, or of steps
static void task_target_field(gen *g)
{
    decl *frame = g->task->info->frame;
    for (int i = 0; i < frame->fields.count; i++) {
        if (str_eq_c(frame->fields.items[i].name, "purr_target")) return;
    }
    frame_field(frame, "purr_target", (type){TY_DOUBLE, NULL});
}

// `await Wait.Seconds(s)` and `await Wait.Steps(n)` in the match of a program with a time scale, the wait numbered `k`:
// until the match's scaled ticks, or its steps, come to what they are now and the wait's. Neither count goes up by more
// than one a tick, so the task sleeps for as many ticks as it lacks before it looks again: one look at a scale of 1, and
// never one each tick for a wait that a slow match draws out.
//
// One begun before a tick (as the match starts) can't say yet what it counts from: a handler after it may still set the
// scale that tick runs at. It keeps how long it is, below zero, which no target is, and counts from that tick once in it.
static void gen_scaled_wait(gen *g, const int k, const bool steps, const char *amount)
{
    sb *o = &g->c;
    const char *count = steps ? "(double)(purr_w->Time.steps + purr_w->Time.stepping)" : "purr_w->Time.ticks";
    task_target_field(g);
    line(g, o, "{");
    g->indent++;
    if (steps) line(g, o, "const int32_t purr_n = purr_max_i(%s, 1);", amount);
    else line(g, o, "const int32_t purr_n = purr_ticks_for(%s, purr_w->Time.dt);", amount);
    line(g, o, "purr_f->purr_target = purr_w->purr_ticking ? %s + (double)purr_n : -(double)purr_n;", count);
    line(g, o, "purr_f->purr_until = purr_task_after(purr_w->Time.tick, purr_w->purr_ticking ? purr_n : 0);");
    gen_spill_live(g);
    gen_task_side(g, steps);
    line(g, o, "purr_f->purr_state = %d;", k);
    line(g, o, "return purr_f->purr_until;");
    g->indent--;
    line(g, o, "}");
    line(g, o, "if (0) {");
    line(g, o, "purr_resume%d:;", k);
    g->indent++;
    gen_reload_live(g);
    line(g, o, "if (purr_w->Time.tick < purr_f->purr_until) return purr_f->purr_until;");
    line(g, o, "if (purr_f->purr_target < 0) purr_f->purr_target = %s - purr_f->purr_target;", count);
    line(g, o, "if (%s < purr_f->purr_target) return purr_f->purr_until = purr_task_after(purr_w->Time.tick, purr_ticks_left(purr_f->purr_target - %s));",
         count, count);
    g->indent--;
    line(g, o, "}");
}
