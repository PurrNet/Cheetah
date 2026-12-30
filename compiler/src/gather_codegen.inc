// ---------------------------------------------------------------------------
// Gathering systems: a per-entity system that changes a singleton, its
// entities on threads
//
// A system that runs for each entity and takes a singleton `mut` sees, in
// each row, what the rows before it wrote there: so its entities went in
// order on one thread. Most such systems never look: they count, sum, keep a
// least or a most, add to a list, or hand the singleton to a function that
// does. Each statement that touches the singleton then only changes it, from
// values of the row, and nothing else in the row reads it back.
//
// For those the rows go to threads in runs of the entities' order, as a
// system that queues changes does (system_splits_in_order). A run doesn't
// run those statements: it logs each one it comes to, its number and the
// row's values it takes (purr/jobs.h, purr_gather). Once every run is done,
// one thread runs the logs in the runs' order (purr_replay_<System>, from
// purr_done_<System>): the same statements with the same values in the order
// one thread runs them, so the singleton, its lists and its heap come out bit
// for bit as on one thread, float sums included. Nothing is regrouped.
//
// What makes a system one (system_gather_plan): every statement that names a
// singleton it takes `mut` is an assignment into it, or a call that changes
// it, and can be cut in two:
// - what it takes from the row, the largest parts of it that don't name the
//   singleton: plain values (fields, locals, constants, operators, Math and
//   constructors of those; no text, list, call of the game's or anything that
//   changes something), worked out in the row and logged. Text written out
//   or interpolated from such values is made again from them, from the log;
// - the rest, which names the singleton: its fields, indexes, operators, list
//   and map methods, and functions of the game's that don't queue, spawn,
//   roll, start tasks or reach C. That part runs from the log.
// A read-only singleton, or a field of one, may stay in the second part as it
// is: nothing changes it while the system runs. Anywhere else in the code a
// `mut` singleton may only be read where the system's code never writes it
// (its bytes by field, as the schedule has them): those reads are the same
// in the row as in order.
//
// A component the system takes, or one of a row of its queries, is a plain
// value whole: logged by value as it is where the statement is. Where the
// statement hands it to code that asks whose it is (a method that names
// `this` or its component's `world`, a function that calls one on its
// parameter), its entity is worked out in the row and logged beside it, and
// the code is handed that and the match's world, in place and from the log
// alike (gather_hands_owner, gather_owner): the row's own.
//
// With one piece (a tick on one thread, or too little work to share) nothing
// is logged: purr_task_gather is NULL and each statement runs where it is.
// The code doesn't ask the thread's own for each statement: a function with
// the system's rows in it reads it once, before them, and the code is handed
// it as `purr_log` (codegen.c, gen_log_local), so a row tests a local.
//
// A system whose rows do little else than add stays in order on one thread
// (gather_plan.little): the adding is its work, and that's one thread's
// either way. So does one whose rows are a little arithmetic and an add
// (GATHER_ENTRY_WORK): logging the add and running it after the rows costs
// more than the threads save.
//
// World writes put off. A per-entity system that changes other
// entities' components through its World, world.Edit<T>(entity, name) { ... }
// and world.Set<T>(entity, value), went in order for the same reason: two
// rows can name one entity, and the second finds what the first left. Such a
// statement is logged the same way, whole, and run from the log (gather_world):
// - what it takes from the row is the entity and the plain values its block,
//   or its value, is made of, worked out in the row before anything of the
//   statement runs. They're plain, so working them out early, or for a block
//   that turns out to be skipped, changes nothing and can't fail;
// - the rest runs from the log: the look for the entity's component (one
//   that's gone, or has none, skips the block there as it did in the row),
//   the block, and the store. The block names the components being edited,
//   the locals it declares, read-only singletons and constants. It changes
//   nothing else, queues nothing, rolls nothing, calls no C, and doesn't
//   leave by `return`, or by `break` or `continue` of a loop around the
//   statement: the row has run by the time the log does, and couldn't be cut
//   short. Another Edit or Set inside it is part of it.
// For every component `T` the system writes so, nothing else of the system
// reads T's values (gather_world_rules): no Get or TryGet of it, no parameter
// or query binding of it, no function that reaches it through the World. A
// row then can't tell whether the rows before it have made their edits, and
// the edits themselves are made in the rows' order: T's bytes come out as on
// one thread. Has<T>, and anything of the tick's start (GetPrevious, a
// `previous` binding), are the same either way: nothing adds or removes a
// component while systems run. T holds no text, lists or grids, and isn't one
// of the engine's. A system can gather into its singletons and put off World
// writes: one log, one order. An Edit's block doesn't name such a singleton.
// Whatever keeps a system's World writes where they are has a sentence of its
// own, and a place, in what the schedule says (gather_keeps, decl.world_kept):
// nothing fails a plan in silence.
//
// World writes in functions. The write may be a statement of a
// function or a method the system calls, or of one that calls: Hit(world,
// unit.target, 3), gun.Fire(world). Such a function is written twice
// (decl.puts_off): as it is, for everything else that calls it, and as
// purr_put_off_<name>, the same code with each of its World writes cut as a
// system's is (gather_routine_plan: what it takes from the function's
// parameters, fields and locals is worked out where the statement is and
// logged; the rest runs from the log), and with its calls of such functions
// going to their second forms. The system's rows call the second form, so the
// function's own work stays in the row, on its thread, and its writes join the
// system's log at the place in the row's order where one thread makes them:
// a row's statements run one after another on its thread whatever function
// they're in, and purr_gather_push adds to its task's log, which the second
// form is handed first (`purr_log`, from the rows that call it). One log, one
// order.
// The log's run has a case for each such statement the system reaches
// (gather_plan.through), numbered apart from every system's own (gather_tag).
// The block of a call that's copied into the code (a function that takes an
// Action) is the code's own: its statements are cut with it.
// Nothing else of the system, in its code or in any function it reaches, reads
// a component it writes so (gather_reach): the rule above, followed through
// the calls, where it was "calls no function that reaches it".
//
// The reads that go with a write. "Reads nothing through the
// World" and "nothing else reads T" above are narrower now:
// - a read of a component nothing the code reaches writes through the World is
//   a plain value, worked out in the row with the others (gather_plain_read):
//   no row changes it, and a Get of an entity that's gone reads as zeros;
// - a read of T inside a put-off statement is kept there and made when the log
//   runs, of the world as the entries before it left it (gather_keep_read),
//   which is what one thread's row finds;
// - a statement whose own line reads T (an `if` that decides a write, a
//   variable the writes are made from) is put off whole, with the statements
//   after it that name what it declares, as one entry (gather_run, below:
//   "Statements put off for what they read"); a guard, `if (...) return;` in
//   the body's own statements, takes the rest of the body with it;
// - and no read of T is anywhere else (gather_reaches, after the plan): one
//   whose value reaches the row's own code keeps the system in order, with a
//   sentence that says what it reaches.
// Where nothing is logged such an entry runs the statements as they're written
// (gather_lazy): one thread's code is the code in order.

typedef struct gather_capture {
    const expr *value; // Worked out in the row
    expr *named;       // What stands for it in the statement run from the log: a name, `purr_gc<n>`
    // A component of the row's, logged whole, that the statement hands to code that asks whose it is (a method
    // that names `this` or its component's `world`, a function that calls one on its parameter): its entity is
    // logged beside it, and where the statement is written the two are `purr_gc<n>_entity` and
    // `purr_gc<n>_world` (gather_owner), as a function's own parameter has `purr_owner_entity_<name>`
    bool owner;
} gather_capture;

// A write through the World in a statement the log runs, with the entity it names, which the row knows before
// the statement runs (The log's run by share, below). Or a read the log's run makes there of what an entry may
// write (gather_read_ordered): the entity it reads is one the entry must share its order with, as one it writes.
typedef struct gather_target {
    const expr *write; // In the statement as the log runs it (gather_stmt.replay): the write, or the read
    int capture;       // Which of the row's values its entity is; -1 for one that's the same whenever it's read (a
                       // constant, a field of a read-only singleton), which the row reads as the log would
    bool read;         // A read: the row finds its entity's share, and logs no place for it
} gather_target;

typedef struct gather_stmt {
    const stmt *from; // The statement, in the system's code: of a run of them (gather_run), the last
    stmt *replay;     // ...and with its captures named
    VEC(gather_capture) captures;
    // In the block of a call that's copied into the code: written wherever the function runs its block, which
    // may be nowhere (what's checked of the generated code leaves it out, gather_missed)
    bool in_block;
    // A statement put off for what it reads (gather_run): it, and the statements after it that name what it
    // declares, in the code's order. They're one entry, written where the last of them is; the others are written
    // nowhere (gather_member). Empty for a write that's a statement by itself.
    VEC(const stmt *) run;
    // The reads through the World it keeps for the log's run (gather_keep_read): reads of what the code writes
    // through its World, which nothing else of the code may make (gather_reaches)
    VEC(const expr *) reads;
    // The log's run by share (gather_aims): the entities it writes and those it reads so (a kept read), each a
    // target; and whether its entry must run in the rows' order among every entry of the log, which keeps the
    // whole run on one thread. Set that for an entry whose result depends on another entry's by anything but a
    // target they share.
    VEC(gather_target) targets;
    bool one_thread;
} gather_stmt;

typedef struct gather_plan {
    const decl *sys; // The system; or the function or method, for the plan of one a system writes through
    bool ok;
    // It could, but what's left to its rows is less work than what they add, or its rows are less arithmetic
    // than logging what they add costs (GATHER_ENTRY_WORK): it stays in order
    bool little;
    bool world;  // Some of its statements are writes through its World
    // What keeps its World writes where they are, when something of them does (decl.world_kept)
    world_kept kept;
    const decl *kept_of, *kept_by;
    const char *kept_words;
    loc kept_at;
    const decl *kept_in; // ...and the function it's in, where it isn't the system's own code
    VEC(gather_stmt) stmts;
    // A system's: the functions it writes through its World in, or on the way to one, each with its plan. Their
    // statements are the log's too (gen_gather_replay).
    VEC(const struct gather_plan *) through;
    // A function's: its statements are logged under numbers of their own, after every system's (gather_tag)
    int base;
    // The log's run stays on one thread, in the rows' order (gather_aims): some statement of it says so, or one
    // of a function it writes through, or its code logs. Otherwise a system that writes through its World has
    // its log's run shared out by target (gather_by_share).
    bool one_thread;
} gather_plan;

static VEC(gather_plan) gather_plans;
static VEC(const gather_plan *) gather_routine_plans;
static int gather_routine_stmts; // How many statements the functions' plans have, all told

// The plans are the last compilation's, in its arena, which is gone
static void gather_forget(void)
{
    memset(&gather_plans, 0, sizeof gather_plans);
    memset(&gather_routine_plans, 0, sizeof gather_routine_plans);
    gather_routine_stmts = 0;
}

// A part of a write through the World, for what the schedule says of one that isn't put off: what it's called,
// what's said where nothing more is known than that the log can't run it, and where it names a singleton the
// system gathers into
typedef struct gather_part {
    const char *name, *plain, *singleton;
} gather_part;

static const gather_part gather_part_block = {"its block", "its block takes more than plain values from the row",
                                              "its block names a singleton the system changes"};
static const gather_part gather_part_entity = {"the entity it names", "the entity it names isn't a plain value of the row",
                                               "the entity it names is read from a singleton the system changes"};
static const gather_part gather_part_value = {"the value it sets", "the value it sets isn't made of plain values of the row",
                                              "the value it sets is read from a singleton the system changes"};
// A statement put off for what it reads of a component the code writes (gather_run): what's said of it names the
// component, "what it reads of Health reaches code that sends" (WORLD_KEPT_REACHES), so these are what follows
// "code that"; its name is for a function it can't call (WORLD_KEPT_CALLEE)
static const gather_part gather_part_reach = {"what it puts off with a read", "takes more than plain values from the row",
                                              "names a singleton the system changes"};

// The most parameters a system that gathers has, and the most statements it logs (a bit each in what the
// generated code is checked by, gen.gather_hit); and the most statements one entry is a run of (a bit each too,
// gen.gather_skipped)
enum { GATHER_PARAMS = 64, GATHER_STMTS = 64, GATHER_RUN = 64 };

// The work rule's measured line (system_gather_plan): what a row of arithmetic in a straight line must be
// reckoned at (step_cost, with what gather_left_out leaves out for it) for each statement it logs for a
// singleton. Measured (release, put off over in order by the least tick of the runs): rows reckoned
// at 8 to 68 with one add take 1.7 to 2.5 times as long put off on two threads, 1.1 to 1.7 on four, 1.2 to 1.7
// on twenty-four up to 40,000 rows and as long at 400,000 and more; with two adds at 79, 1.4 to 2.2 everywhere.
// At 124 it's 1.3 to 1.4 on two threads and about the same on more; at 208 it pays on four (0.6).
enum { GATHER_ENTRY_WORK = 70 };

typedef struct gather_walk {
    const program *prog;
    const decl *sys;
    data_bytes written[GATHER_PARAMS]; // By parameter: what the system's code writes of each singleton it gathers
    gather_stmt *into;      // The statement being cut
    bool failed;
    // A write through the World being cut (gather_world): what it runs from the log names its blocks'
    // components and the locals they declare, where a singleton's statement names the singleton
    bool editing;
    const gather_part *part; // ...and which part of it
    const stmt *locals[64]; // The locals its blocks declare
    int local_count;
    int loops, breaks;      // The loops of its blocks around the statement gone through, and those and the switches
    int blocks;             // The blocks of calls copied into the code that the statement is in
    stmt *const *round;     // The statements of the body of the nearest loop around it, or NULL
    // A statement put off for what it reads (gather_run): the component its own line reads, and how many Edits'
    // blocks the walk is inside of in it (what keeps a statement of a block is said of the block)
    const decl *reads_of;
    int edits;
    // What keeps the system's World writes where they are: the first thing found (gather_keeps)
    world_kept kept;
    const decl *kept_of, *kept_by, *kept_in;
    const char *kept_words;
    loc kept_at;
    // Following what the system reaches (gather_reach): the functions gone through, the one its own code calls
    // on the way to where the walk is, and that one, NULL in the system's code
    VEC(const decl *) reached;
    const decl *reach_from, *reach_in;
    gather_plan *reach_plan;
    // ...and the plan of the code the walk is in, the system's or that function's, whose statements read what
    // they keep from the log's run: NULL for a function that writes nothing through the World
    const gather_plan *reach_cut;
} gather_walk;

// (A function's plan is cut by the same walk, with the function for `sys`: it gathers into no singleton, and a
// singleton it's handed is a value of the row's like any other parameter)
static bool gather_param(const decl *sys, const param *p)
{
    return sys->kind == DECL_SYSTEM && p && p >= sys->params.items && p < sys->params.items + sys->params.count
        && p->type.kind == TY_SINGLETON && p->mode == PARAM_MUT;
}

static bool gather_names_param(const expr *e, const void *sys)
{
    return e->kind == E_NAME && e->bind == BIND_PARAM && gather_param(sys, e->param);
}

// Whether anything in `e` names a singleton the system takes `mut`
static bool gather_refs(const expr *e, const decl *sys)
{
    return find_in_expr(e, gather_names_param, sys) != NULL;
}

static bool gather_refs_stmt(const stmt *s, const decl *sys)
{
    return find_in_stmt(s, gather_names_param, sys) != NULL;
}

// What a write through the World runs from the log names: a component an Edit's block has under its name, or
// a local such a block declares
static bool gather_names_edited(const expr *e, const void *walk)
{
    const gather_walk *w = walk;
    if (e->kind != E_NAME) return false;
    if (e->bind == BIND_PARAM) return e->param && e->param->edit;
    for (int i = 0; e->bind == BIND_LOCAL && i < w->local_count; i++) {
        if (w->locals[i] == e->local) return true;
    }
    return false;
}

static bool world_write(const expr *e);
static bool world_written(const decl *sys, const decl *component);

// A read through the World that a statement run from the log keeps for that run. The values of a component the
// code writes through its World: they're what the entries before it left, which is what one thread's row finds
// there. And any TryGet, whose variable is the entry's own to declare (a Get of a component nothing writes is a
// plain value, worked out in the row: gather_plain_read).
static bool gather_reads_kept(const decl *sys, const expr *e)
{
    if (e->kind != E_METHOD || e->call != CALL_WORLD || !e->type_decl || world_write(e)) return false;
    if (str_eq_c(e->name, "TryGet")) return true;
    return !e->world_previous && str_eq_c(e->name, "Get") && world_reads_what_it_writes(sys, e->type_decl);
}

// (find_in_expr's test) What a write through the World runs from the log names, or reads there
static bool gather_names_kept(const expr *e, const void *walk)
{
    const gather_walk *w = walk;
    return gather_names_edited(e, w) || gather_reads_kept(w->sys, e);
}

// Whether anything in `e` names what its statement keeps for the log: a singleton the system gathers; in a write
// through the World, what its blocks edit and declare, and what they read of the components the code writes
static bool gather_named(const gather_walk *w, const expr *e)
{
    return w->editing ? find_in_expr(e, gather_names_kept, w) != NULL : gather_refs(e, w->sys);
}

// Whether a place is in what a write through the World edits or declares: `health.slots[i]` in `health`
static bool gather_edited_place(const gather_walk *w, const expr *e)
{
    while (e && (e->kind == E_MEMBER || e->kind == E_INDEX)) e = e->object;
    return e && gather_names_edited(e, w);
}

// Whether what a call changes, a method's receiver or a `mut` argument, is the log's to change: a place in a
// singleton the system gathers; in a write through the World, a place in what it edits or declares
static bool gather_changed(const gather_walk *w, const expr *place)
{
    return w->editing ? gather_edited_place(w, place) : gather_refs(place, w->sys);
}

// What keeps the system as it was. Of a write through its World, the rule, the first found, for the schedule
// to say (decl.world_kept): `words` where the rule has several things to say
static void gather_keeps(gather_walk *w, const world_kept kept, const decl *of, const decl *by, const char *words, const loc at)
{
    if (w->kept == WORLD_KEPT_NONE) {
        w->kept = kept;
        w->kept_of = of;
        w->kept_by = by;
        w->kept_words = words;
        w->kept_at = at;
        w->kept_in = w->sys->kind == DECL_SYSTEM ? w->reach_in : w->sys;
    }
    w->failed = true;
}

// ...said of a part of a write (`words` are whole: "its block sends"), or of a statement put off for what it
// reads, where they follow the read: "what it reads of Health reaches code that sends" (WORLD_KEPT_REACHES)
static void gather_says(gather_walk *w, const gather_part *part, const char *words, const loc at)
{
    if (part == &gather_part_reach) gather_keeps(w, WORLD_KEPT_REACHES, w->reads_of, NULL, words, at);
    else gather_keeps(w, WORLD_KEPT_WORDS, NULL, NULL, words, at);
}

// The part a statement of what's put off is in: an Edit's block; or, outside every block, the statement that was
// put off for what it reads
static const gather_part *gather_block_part(const gather_walk *w)
{
    return w->reads_of && !w->edits ? &gather_part_reach : &gather_part_block;
}

// What a statement of what's put off does that keeps it: "its block returns", or what the read reaches
static void gather_block_keeps(gather_walk *w, const char *does, const loc at)
{
    const gather_part *part = gather_block_part(w);
    if (part == &gather_part_reach) {
        gather_says(w, part, does, at);
        return;
    }
    const size_t size = strlen(part->name) + strlen(does) + 2u;
    char *words = arena_alloc(size);
    snprintf(words, size, "%s %s", part->name, does);
    gather_says(w, part, words, at);
}

// A value that's the same wherever it's worked out: a number, a constant, an enum's member
static bool gather_constant(const expr *e)
{
    if (!e || e->hoisted || e->lambda) return false;
    switch (e->kind) {
    case E_INT: case E_FLOAT: case E_BOOL: return true;
    case E_NAME: return e->bind == BIND_CONST && guard_value(e->type);
    case E_MEMBER: return e->enum_member != NULL || (e->constant && guard_value(e->type));
    case E_UNARY: return !e->method && e->op == T_MINUS && gather_constant(e->lhs);
    default: return false;
    }
}

// A read-only singleton the system takes, or a field of one: nothing changes it while the system runs
static bool gather_settled(const decl *sys, const expr *e)
{
    if (!e || e->hoisted || sys->kind != DECL_SYSTEM) return false; // (The log's run has no parameter of a function's)
    if (e->kind == E_NAME) {
        return e->bind == BIND_PARAM && e->param >= sys->params.items && e->param < sys->params.items + sys->params.count
            && e->param->type.kind == TY_SINGLETON && e->param->mode == PARAM_READ && !e->param->type.decl->is_local;
    }
    return e->kind == E_MEMBER && e->field && !e->property && !e->local_field && e->swizzle_len <= 0 && gather_settled(sys, e->object);
}

// What a built-in is called on, `Math` in Math.Clamp(...): a name, no value
static bool gather_static(const expr *e)
{
    return e && e->kind == E_NAME && !e->hoisted && (e->bind == BIND_TYPE || e->bind == BIND_NAMESPACE || e->bind == BIND_NONE);
}

static bool gather_plain(const decl *sys, const expr *e);

// A read through the World that's a plain value: the same worked out in the row, on its thread, as where one
// thread's row reads it. Whether an entity has a component, which nothing changes while systems run. Anything as
// the tick started. And a component's values, where nothing the code reaches writes that component through the
// World: no other system writes it meanwhile (the schedule has the read), and a system that takes it `mut`
// keeps its rows in order (world_reads_own_writes). The read is of a plain entity; one that's gone, or has no
// such component, reads as the component's zero, and as false: it can't fail, allocates nothing and changes
// nothing (purr_get_<T> is a memset and purr_load_<T>), so it may be worked out early, or for a statement that
// turns out to be skipped, as any plain value is.
// A function's plan goes by what the function writes. A system that writes the component somewhere else and
// reaches the function finds the read outside what's put off, and stays in order (gather_reaches).
// A component the code does write, but only of entities none of which its reads can be of, is the same: its
// references say so, an Entity<Enemy> read and an Entity<Tower> written where no entity is both
// (world_reads_what_it_writes; parallel.c, "The schedule narrowed by typed references").
static bool gather_plain_read(const decl *sys, const expr *e)
{
    const bool has = str_eq_c(e->name, "Has");
    if (!has && !str_eq_c(e->name, "Get")) return false; // (A TryGet makes a variable: gather_keep_read)
    if (!e->type_decl || e->type_decl->is_local || e->local_world || e->args.count != 1 || e->arg_order.count) return false;
    const expr *entity = e->args.items[0];
    if (entity->type.kind != TY_ENTITY || !gather_plain(sys, entity)) return false;
    return has || e->world_previous || !world_reads_what_it_writes(sys, e->type_decl);
}

static bool gather_ends(const decl *m);

static bool gather_loops(const stmt *s)
{
    if (!s) return false;
    if (s->kind == S_WHILE || s->kind == S_FOR || s->kind == S_FOREACH || s->kind == S_PARALLEL) return true;
    if (gather_loops(s->then_stmt) || gather_loops(s->else_stmt)) return true;
    for (int i = 0; i < s->stmts.count; i++) if (gather_loops(s->stmts.items[i])) return true;
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].body.count; k++) if (gather_loops(s->cases.items[i].body.items[k])) return true;
    }
    return false;
}

static bool gather_calls_on(const expr *e, const void *unused)
{
    (void)unused;
    return e->block || e->lambda || ((e->call == CALL_FUNCTION || e->call == CALL_METHOD || e->method) && !gather_ends(e->method));
}

// A function of the game's (or one a front end wrote for it, UnityVector3Normalized) whose value may be worked out
// early, or for a statement that turns out to be skipped, as any plain value may: it's pure (purity.h), and it always
// ends, soon, having no loop and calling only such functions, never itself.
static bool gather_ends(const decl *m)
{
    if (!m) return false;
    decl *asked = (decl *)(uintptr_t)m;
    if (!m->ends) {
        asked->ends = 2; // (While it's asked: one that comes back to itself)
        if (m->pure && m->body && !m->is_extern && !m->is_async && m->fails.kind == TY_VOID && !m->is_cached && !gather_loops(m->body)
            && !find_in_stmt(m->body, gather_calls_on, NULL)) asked->ends = 1;
    }
    return m->ends == 1;
}

// Whether `e` is a plain value of the row: fields of what the system takes, its locals, constants, operators,
// Math, constructors and small pure functions of those (gather_ends), and reads through the World of what its entities
// can't change (gather_plain_read). Nothing that allocates, rolls or changes anything.
static bool gather_plain(const decl *sys, const expr *e)
{
    if (!e || e->hoisted || e->lambda || e->block || e->is_out) return false;
    switch (e->kind) {
    case E_INT: case E_FLOAT: case E_BOOL: return true;
    case E_DEFAULT: return guard_value(e->type);
    case E_THIS: return e->type.kind == TY_ENTITY;
    case E_NAME:
        if (e->bind == BIND_CONST) return guard_value(e->type);
        // (One an `out` argument declared, `out var link`, was declared by a statement before this one: a
        // statement that's cut holds no call that makes one, but a TryGet's, which is the entry's own and kept)
        if (e->bind == BIND_LOCAL) return e->local != NULL;
        // A method's own field, as it is where the statement is
        if (e->bind == BIND_FIELD) return sys->kind == DECL_METHOD && e->field && guard_value(e->type);
        if (e->bind != BIND_PARAM || !e->param || gather_param(sys, e->param)) return false;
        if (e->param->type.kind == TY_COMPONENT || e->param->type.kind == TY_SINGLETON) return !e->param->type.decl->is_local;
        // What a function is handed: a number, an Entity, a struct of those, as it is where the statement is
        return sys->kind != DECL_SYSTEM && !e->param->is_out && !e->param->edit && guard_value(e->param->type);
    case E_MEMBER:
        if (e->enum_member) return true;
        if (e->constant) return guard_value(e->type);
        if (e->property || e->local_field || e->edge != EDGE_NONE || e->c_constant || e->typed_text || e->asset_ref_value) return false;
        if (!e->field && e->swizzle_len <= 0) return false;
        return gather_plain(sys, e->object);
    case E_INDEX: // An element of a fixed array
        return e->object && e->object->type.kind == TY_ARRAY && gather_plain(sys, e->object) && gather_plain(sys, e->lhs)
            && guard_value(e->lhs->type);
    case E_UNARY: return !e->method && gather_plain(sys, e->lhs) && guard_value(e->type);
    case E_BINARY:
        return !e->method && gather_plain(sys, e->lhs) && gather_plain(sys, e->rhs) && guard_value(e->lhs->type)
            && guard_value(e->rhs->type) && guard_value(e->type);
    case E_CONDITIONAL: return gather_plain(sys, e->cond) && gather_plain(sys, e->lhs) && gather_plain(sys, e->rhs);
    case E_LITERAL:
        if (e->prefab || !guard_value(e->type)) return false;
        for (int i = 0; i < e->inits.count; i++) {
            if (!gather_plain(sys, e->inits.items[i].value) || !guard_value(e->inits.items[i].value->type)) return false;
        }
        return true;
    case E_METHOD:
        if (e->call == CALL_WORLD) return gather_plain_read(sys, e);
        if (e->call == CALL_EXISTS) return !e->local_world && gather_plain(sys, e->args.items[0]); // One answer all through a tick
        if (e->call == CALL_METHOD ? !gather_plain(sys, e->object) || !guard_value(e->object->type)
                                   : (e->call != CALL_BUILTIN && e->call != CALL_FUNCTION) || !gather_static(e->object)) return false;
        // fallthrough
    case E_CALL:
        if (e->call == CALL_FUNCTION || e->call == CALL_METHOD) {
            if (!gather_ends(e->method) || (e->call == CALL_METHOD && !e->object) || e->task_start_value) return false;
        } else if (e->call != CALL_CONSTRUCT && e->call != CALL_BUILTIN) {
            return false;
        }
        if (e->arg_order.count || e->arg_mut || e->arg_out) return false;
        for (int i = 0; i < e->args.count; i++) {
            if (!gather_plain(sys, e->args.items[i]) || !guard_value(e->args.items[i]->type)) return false;
        }
        return guard_value(e->type);
    default: return false;
    }
}

// A function or method of the game's that a statement run from the log may call: its code is all it does, and
// what it does is to what it's handed
static bool gather_callee(const decl *m)
{
    return m && m->body && !m->is_extern && !m->reaches_extern && !m->is_async && !m->starts_tasks && !m->is_virtual && !m->is_override
        && !m->replaced_by && !m->is_worker && !m->acts[0] && !m->acts[1] && !m->spawns && !m->rolls && !m->view_context
        && m->world_uses.count == 0;
}

// A call of a function of the game's from a statement run from the log. Where the function can't be called from
// there for what it is, not for something it does (which gather_part_keeps finds), a write through the World is
// kept by that, and the schedule names the function (WORLD_KEPT_CALLEE): one that's `virtual` or an `override`
// may have another package's code run in its place, which this compilation's flags don't speak for; a worker's
// and a view's aren't the match's to run.
static void gather_calls(gather_walk *w, const decl *m, const loc at)
{
    if (gather_callee(m)) return;
    if (w->editing && m && (m->is_virtual || m->is_override || m->replaced_by || m->is_worker || m->view_context)) {
        gather_keeps(w, WORLD_KEPT_CALLEE, NULL, m, w->part->name, at);
    }
    w->failed = true;
}

static void gather_cut(gather_walk *w, expr **slot);

// A component the row knows the entity of, and whose world is the match's: one the system takes, or a binding of
// a row of one of its queries
static bool gather_owned(const decl *sys, const expr *e)
{
    // (A function's parameter is whose its caller says, in a world its caller names: not followed)
    if (sys->kind != DECL_SYSTEM) return false;
    if (!e || e->hoisted || e->type.kind != TY_COMPONENT || !e->type.decl || e->type.decl->is_local) return false;
    if (e->kind == E_NAME) {
        const param *p = e->bind == BIND_PARAM ? e->param : NULL;
        return p && p >= sys->params.items && p < sys->params.items + sys->params.count && !p->verified;
    }
    const param *binding = query_component(e);
    return binding && !binding->verified && !(binding->query_source && binding->query_source->function_param);
}

// A call asks whose a component it's handed is: the receiver of a method that names `this` or its component's
// `world`, an argument of a function that calls such a method on its parameter. What the statement names (what
// an Edit edits) has its entity where the log runs (gen_world_edit). A component it took from the row was logged
// by value, which belongs to no entity: its entity is logged with it (gather_capture.owner), and its world is
// the match's wherever the statement runs.
static void gather_hands_owner(gather_walk *w, const expr *handed)
{
    if (w->failed || !handed) return;
    for (int i = 0; i < w->into->captures.count; i++) {
        gather_capture *c = &w->into->captures.items[i];
        if (c->named != handed) continue;
        if (gather_owned(w->sys, c->value) || got_from_world(c->value)) c->owner = true;
        else gather_keeps(w, WORLD_KEPT_WORDS, NULL, NULL, "it passes on a component whose entity isn't known there", handed->at);
        return;
    }
    if (handed->kind == E_NAME && handed->bind == BIND_PARAM && handed->param && handed->param->edit) return;
    if (got_from_world(handed)) return; // Read there, by the entity it names
    gather_keeps(w, WORLD_KEPT_WORDS, NULL, NULL, "it passes on a component whose entity isn't known there", handed->at);
}

// A read through the World in a statement run from the log: made there, of the world as the entries before it
// left it. world.Get<Health>(unit.target) in a block that edits Health, in the condition of an `if` put off with
// its write, in the entity or the value of a write. Its entity is cut as any part is. A TryGet's variable is the
// entry's own: one it declares (`out var health`), or one a statement of the entry declared; it holds no text,
// which the log's run would have to make.
// (Get, TryGet and Has look the entity up and copy its lanes. None asks the code's bindings, purr_bindings,
// which the log's run has none of: a read inside an Edit's block of the entity being edited reads what's stored,
// in a row and from the log alike.)
static expr *gather_keep_read(gather_walk *w, const expr *e)
{
    expr *n = NEW(expr);
    *n = *e;
    const bool try_get = str_eq_c(e->name, "TryGet");
    if (e->hoisted || e->arg_order.count || e->block || !e->type_decl || e->type_decl->is_local || e->local_world
        || e->args.count != (try_get ? 2 : 1) || (!try_get && !str_eq_c(e->name, "Get") && !str_eq_c(e->name, "Has"))) {
        w->failed = true;
        return n;
    }
    n->args.items = arena_alloc(sizeof *n->args.items * (size_t)e->args.count);
    memcpy(n->args.items, e->args.items, sizeof *n->args.items * (size_t)e->args.count);
    gather_cut(w, &n->args.items[0]);
    if (try_get && !w->failed) {
        const expr *into = e->args.items[1];
        if (decl_needs_own(e->type_decl)) {
            w->failed = true;
        } else if (into->is_out && into->out_local) {
            if (w->local_count >= (int)(sizeof w->locals / sizeof *w->locals)) w->failed = true;
            else w->locals[w->local_count++] = into->out_local;
        } else if (into->kind != E_NAME || into->hoisted || !gather_names_edited(into, w)) {
            // Into something of the row's, which the row would read
            gather_block_keeps(w, "fills a variable declared outside the block; declare it there with 'out var'", into->at);
        }
    }
    if (!w->failed) vec_push(w->into->reads, e);
    return n;
}

// A part of the statement that names the singleton: kept, with what it takes from the row cut out of it
static expr *gather_keep(gather_walk *w, const expr *e)
{
    if (w->editing && e->kind == E_METHOD && e->call == CALL_WORLD && !world_write(e)) return gather_keep_read(w, e);
    if (e->hoisted || e->lambda || e->lambda_body || e->block || e->step || e->compare[0] || e->compare[1] || e->out_local || e->binding
        || e->priority_arg || e->callable_receiver || e->task_source
        || e->prefab || e->is_out || e->arg_order.count || e->property || e->local_field) {
        w->failed = true;
        return (expr *)(uintptr_t)e;
    }
    expr *n = NEW(expr);
    *n = *e;
    switch (e->kind) {
    case E_NAME: return n;
    case E_MEMBER:
        if (!e->field && e->swizzle_len <= 0 && !(e->object && e->object->type.kind == TY_LIST && str_eq_c(e->member, "count"))) w->failed = true;
        gather_cut(w, &n->object);
        return n;
    case E_INDEX:
        gather_cut(w, &n->object);
        gather_cut(w, &n->lhs);
        return n;
    case E_UNARY: case E_BINARY: case E_CONDITIONAL:
        if (e->method) gather_calls(w, e->method, e->at);
        for (int i = 0; e->method && i < e->method->params.count; i++) w->failed |= e->method->params.items[i].mode == PARAM_MUT;
        if (n->cond) gather_cut(w, &n->cond);
        if (n->lhs) gather_cut(w, &n->lhs);
        if (n->rhs) gather_cut(w, &n->rhs);
        return n;
    case E_LITERAL:
        if (e->inits.count) {
            n->inits.items = arena_alloc(sizeof *n->inits.items * (size_t)e->inits.count);
            memcpy(n->inits.items, e->inits.items, sizeof *n->inits.items * (size_t)e->inits.count);
        }
        for (int i = 0; i < n->inits.count; i++) gather_cut(w, &n->inits.items[i].value);
        return n;
    case E_CALL: case E_METHOD: {
        const bool routine = e->call == CALL_FUNCTION || e->call == CALL_METHOD;
        if (!routine && e->call != CALL_CONSTRUCT && e->call != CALL_BUILTIN && e->call != CALL_LIST && e->call != CALL_MAP) w->failed = true;
        if (routine) gather_calls(w, e->method, e->at);
        // IsDead() inside a method is of the value the method was called on, which the log's run has none of
        if (routine && e->kind == E_CALL && e->method && e->method->owner && !w->failed) {
            gather_block_keeps(w, "calls a method of the value its own method is called on", e->at);
        }
        if (e->arg_mut || e->arg_out) w->failed = true;
        // What a call changes is the singleton's: a list or a map of its own, a `mut` argument that's a place in it
        if ((e->call == CALL_LIST || e->call == CALL_MAP || (routine && e->method && e->method->is_mut_method)) && e->kind == E_METHOD
            && !gather_changed(w, e->object)) w->failed = true;
        if (e->args.count) {
            n->args.items = arena_alloc(sizeof *n->args.items * (size_t)e->args.count);
            memcpy(n->args.items, e->args.items, sizeof *n->args.items * (size_t)e->args.count);
        }
        for (int i = 0; i < n->args.count && !w->failed; i++) {
            const bool mut = routine && e->method && i < e->method->params.count && e->method->params.items[i].mode == PARAM_MUT;
            if (mut && !gather_changed(w, e->args.items[i])) w->failed = true; // It would change something of the row's
            gather_cut(w, &n->args.items[i]);
        }
        if (n->object && !(e->call == CALL_BUILTIN && gather_static(e->object))) gather_cut(w, &n->object);
        // Whose the components it's handed are, where its code asks
        if (routine && e->method && e->kind == E_METHOD && e->method->uses_this) gather_hands_owner(w, n->object);
        for (int i = 0; routine && e->method && i < n->args.count && i < e->method->params.count; i++) {
            if (e->method->params.items[i].owner_context) gather_hands_owner(w, n->args.items[i]);
        }
        return n;
    }
    default:
        w->failed = true;
        return n;
    }
}

static void gather_cut(gather_walk *w, expr **slot)
{
    const expr *e = *slot;
    if (!e || w->failed) return;
    if (w->editing && gather_refs(e, w->sys)) { // What's put off for the World leaves the system's singletons alone
        gather_says(w, w->part, w->part->singleton, e->at);
        return;
    }
    if (gather_named(w, e)) {
        *slot = gather_keep(w, e);
        return;
    }
    if (gather_constant(e) || gather_settled(w->sys, e)) return; // The same from the log as in the row
    // Text isn't logged: it's made again from the log, of the row's plain values, where one thread's row made it
    if (e->kind == E_STRING && !e->hoisted) return;
    if (e->kind == E_INTERP && !e->hoisted && !e->lambda && !e->block) {
        expr *n = NEW(expr);
        *n = *e;
        if (e->args.count) {
            n->args.items = arena_alloc(sizeof *n->args.items * (size_t)e->args.count);
            memcpy(n->args.items, e->args.items, sizeof *n->args.items * (size_t)e->args.count);
        }
        for (int i = 0; i < n->args.count; i++) gather_cut(w, &n->args.items[i]);
        *slot = n;
        return;
    }
    if (!gather_plain(w->sys, e) || !guard_value(e->type) || e->type.kind == TY_VOID) {
        w->failed = true;
        return;
    }
    expr *named = NEW(expr);
    *named = (expr){.kind = E_NAME, .at = e->at, .type = e->type};
    char *name = arena_alloc(24);
    snprintf(name, 24, "purr_gc%d", w->into->captures.count);
    named->hoisted = name;
    const gather_capture c = {e, named, false};
    vec_push(w->into->captures, c);
    *slot = named;
}

// The parameter a place is in, `crowd.sum[i].x` in `crowd`: NULL where it's no place of a parameter
static const param *gather_root(const expr *e)
{
    while (e && (e->kind == E_MEMBER || e->kind == E_INDEX)) e = e->object;
    return e && e->kind == E_NAME && e->bind == BIND_PARAM ? e->param : NULL;
}

// Code that runs in the row: it may name a singleton the system gathers only to read what the system's code
// never writes of it
static void gather_free(gather_walk *w, const expr *e)
{
    if (!e || w->failed || !gather_refs(e, w->sys)) return;
    if (e->kind == E_NAME || e->kind == E_MEMBER || e->kind == E_INDEX) {
        const param *root = gather_root(e);
        if (root && gather_param(w->sys, root)) {
            const data_bytes *written = &w->written[root - w->sys->params.items];
            const writes_place p = writes_place_of(e, root);
            if (!p.rooted || written->size <= 0 || p.off < 0 || p.size <= 0 || p.off + p.size > written->size) {
                w->failed = true;
                return;
            }
            // By whole fields, as the schedule has what's written
            const decl *d = root->type.decl;
            for (int i = 0; i < d->fields.count && !w->failed; i++) {
                int off = 0, size = 0;
                if (!field_bytes(d, &d->fields.items[i], &off, &size)) w->failed = true;
                else if (off < p.off + p.size && p.off < off + size) {
                    for (int k = off; k < off + size; k++) w->failed |= written->writes[k] != 0;
                }
            }
            for (const expr *part = e; part && (part->kind == E_MEMBER || part->kind == E_INDEX); part = part->object) {
                if (part->property || part->local_field) w->failed = true;
                if (part->kind == E_INDEX) gather_free(w, part->lhs);
            }
            return;
        }
    }
    if (e->lambda || e->lambda_body || e->block || e->step || e->compare[0] || e->compare[1] || e->out_local || e->binding
        || e->priority_arg || e->callable_receiver || e->task_source) {
        w->failed = true; // Names it somewhere this doesn't follow
        return;
    }
    gather_free(w, e->object);
    gather_free(w, e->lhs);
    gather_free(w, e->rhs);
    gather_free(w, e->cond);
    for (int i = 0; i < e->args.count; i++) gather_free(w, e->args.items[i]);
    for (int i = 0; i < e->inits.count; i++) gather_free(w, e->inits.items[i].value);
}

// An assignment into a singleton the system gathers, cut in two
static void gather_assign(gather_walk *w, gather_plan *plan, const stmt *from, const stmt *assign)
{
    const param *root = gather_root(assign->target);
    if (!root || !gather_param(w->sys, root) || assign->property_set || assign->kind != S_ASSIGN) {
        w->failed = true; // It reads the singleton into something of the row's
        return;
    }
    gather_stmt made = {.from = from, .replay = NEW(stmt)};
    *made.replay = *assign;
    w->into = &made;
    gather_cut(w, &made.replay->target);
    gather_cut(w, &made.replay->value);
    w->into = NULL;
    if (!w->failed) vec_push(plan->stmts, made);
}

// ---------------------------------------------------------------------------
// World writes put off (the head of this file has the rule)

// world.Edit<T>(entity, name) { ... } or world.Set<T>(entity, value): a write through the World
static bool world_write(const expr *e)
{
    return e && e->kind == E_METHOD && e->call == CALL_WORLD && !e->world_previous && e->type_decl
        && (str_eq_c(e->name, "Edit") || str_eq_c(e->name, "Set"));
}

static bool gather_is(const expr *e, const void *other)
{
    return e == other;
}

// Whether a test holds somewhere in a logged statement as the code has it: in each statement of a run
static const expr *gather_logged_find(const gather_stmt *gs, find_test *test, const void *with)
{
    if (!gs->run.count) return find_in_stmt(gs->from, test, with);
    for (int i = 0; i < gs->run.count; i++) {
        const expr *found = find_in_stmt(gs->run.items[i], test, with);
        if (found) return found;
    }
    return NULL;
}

// A write through the World that's in none of the plan's statements: it would run in the rows, on threads
static bool gather_stray_write(const expr *e, const void *plan)
{
    if (!world_write(e)) return false;
    const gather_plan *p = plan;
    for (int i = 0; i < p->stmts.count; i++) {
        if (gather_logged_find(&p->stmts.items[i], gather_is, e)) return false;
    }
    return true;
}

// Whether a read through the World is one a statement of the plan's keeps for the log's run
static bool gather_read_kept(const gather_plan *plan, const expr *e)
{
    for (int i = 0; plan && i < plan->stmts.count; i++) {
        const gather_stmt *gs = &plan->stmts.items[i];
        for (int k = 0; k < gs->reads.count; k++) {
            if (gs->reads.items[k] == e) return true;
        }
    }
    return false;
}

static bool world_written(const decl *sys, const decl *component)
{
    for (int i = 0; i < sys->world_uses.count; i++) {
        if (sys->world_uses.items[i].writes && sys->world_uses.items[i].component == component) return true;
    }
    return false;
}

// A component the system writes through its World that function `m`, or what's built in its place, reaches
// through the World or a query: NULL where it reaches none
static const decl *world_reached(const decl *sys, const decl *m)
{
    for (int depth = 0; m && depth < 8; m = m->replaced_by, depth++) {
        for (int i = 0; i < m->world_uses.count; i++) {
            if (world_written(sys, m->world_uses.items[i].component)) return m->world_uses.items[i].component;
        }
    }
    return NULL;
}

// Code handed on as a value: what runs it isn't followed to what it reaches
static bool gather_passes_code(const expr *e, const void *with)
{
    (void)with;
    return e->lambda || e->lambda_body || e->callable_reference;
}

// ---------------------------------------------------------------------------
// World writes in functions (the head of this file has the rule)

// Whether a function's code can be written a second time, logging its World writes (decl.puts_off): its code is
// all that runs for a call of it, on the thread that calls it, and it's a function of its own. (One that takes
// an Action is copied into each call instead, and logs where it's copied into code that does: gen_inline.)
static bool gather_through(const decl *m)
{
    return m->body && !m->is_extern && !m->is_async && !m->is_virtual && !m->is_override && !m->replaced_by && !m->is_worker
        && !m->view_context && !m->accessor && !m->is_operator && !m->is_interpolate && !m->is_build && !takes_task(m)
        && (!m->borrows_queries || m->takes_action);
}

static void gather_statement(gather_walk *w, gather_plan *plan, const stmt *s);
static bool gather_stray_write(const expr *e, const void *plan);
static void gather_aims(gather_plan *plan);

// A function's plan: its own writes through the World, each cut as a system's is, with the function's
// parameters, fields and locals for the row's values. `ok` where each is a statement that can be logged; where
// not, what keeps it there. Worked out once for a compilation, whatever systems reach the function.
static const gather_plan *gather_routine_plan(const program *prog, const decl *m)
{
    for (int i = 0; i < gather_routine_plans.count; i++) {
        if (gather_routine_plans.items[i]->sys == m) return gather_routine_plans.items[i];
    }
    gather_plan *plan = NEW(gather_plan);
    *plan = (gather_plan){.sys = m, .base = gather_routine_stmts};
    gather_walk w = {.prog = prog, .sys = m};
    gather_statement(&w, plan, m->body);
    const expr *stray = !w.failed ? find_in_stmt(m->body, gather_stray_write, plan) : NULL;
    if (stray) gather_keeps(&w, WORLD_KEPT_WORDS, NULL, NULL, "does it inside another statement", stray->at);
    if (!w.failed && plan->stmts.count > GATHER_STMTS) {
        gather_keeps(&w, WORLD_KEPT_WORDS, NULL, NULL, "more than 64 of its statements would be put off", plan->stmts.items[GATHER_STMTS].from->at);
    }
    if (w.failed && w.kept == WORLD_KEPT_NONE) gather_keeps(&w, WORLD_KEPT_WORDS, NULL, NULL, "does it in a way that can't be put off", m->at);
    plan->ok = !w.failed;
    plan->world = plan->ok && plan->stmts.count > 0;
    if (plan->ok) gather_aims(plan); // (The log's run by share)
    if (plan->ok) {
        gather_routine_stmts += plan->stmts.count;
    } else {
        plan->kept = w.kept;
        plan->kept_of = w.kept_of;
        plan->kept_by = w.kept_by;
        plan->kept_words = w.kept_words;
        plan->kept_at = w.kept_at;
        plan->kept_in = m;
    }
    vec_push(gather_routine_plans, plan);
    return plan;
}

// The plan of a function some system puts off its World writes through: NULL for any other. (Worked out again
// where generating C has forgotten the schedule's: the same plan, and the one the systems' own then find.)
static const gather_plan *gather_routine_found(const program *prog, const decl *m)
{
    return m && m->puts_off ? gather_routine_plan(prog, m) : NULL;
}

static void gather_reach_body(gather_walk *w, const stmt *body);

// A read of a component's values as they are, through the World: a Get or a TryGet of it, or one of a
// Transform's places among its parents'
static bool gather_reads_values(const expr *e)
{
    return e->call == CALL_TRANSFORM
        || (e->call == CALL_WORLD && !e->world_previous && (str_eq_c(e->name, "Get") || str_eq_c(e->name, "TryGet")));
}

// ...of one the system writes through its World (find_in_expr's test)
static bool gather_reads_written(const expr *e, const void *sys)
{
    return gather_reads_values(e) && e->type_decl && world_reads_what_it_writes(sys, e->type_decl);
}

// What code the system reaches does with a component the system writes through its World (find_in_expr's test,
// which stops at what keeps the writes where they are). A read of its values, a Get or a TryGet, anywhere but in
// a statement that's put off, where the log's run makes it (gather_keep_read): a row could tell whether the rows
// before it had made their edits. (Has, and anything of the tick's start, are the same whenever they're asked.)
// That's every read: one a function's plan took for a plain value, of a component the function doesn't write
// and the system does, is none its statements keep. A call of a function that reaches the component: followed
// into the function's code, once. Where the function writes it, it's one a second form can be written of
// (gather_through), called as a function is, and its writes are statements that can be logged
// (gather_routine_plan): it joins the system's plan.
static bool gather_reaches(const expr *e, const void *walk)
{
    gather_walk *w = (gather_walk *)(uintptr_t)walk;
    const decl *sys = w->sys;
    if (gather_reads_values(e)) {
        if (!e->type_decl || !world_reads_what_it_writes(sys, e->type_decl)) return false;
        if (gather_read_kept(w->reach_cut, e)) return false; // The log's run makes it
        if (w->reach_in) gather_keeps(w, WORLD_KEPT_READS, e->type_decl, w->reach_from, NULL, e->at);
        else gather_keeps(w, WORLD_KEPT_GET, e->type_decl, NULL, NULL, e->at);
        return true;
    }
    const decl *m = e->method;
    const decl *reached = world_reached(sys, m);
    if (!reached) return false;
    bool writes = false;
    for (const decl *r = m; r; r = r == m->replaced_by ? NULL : m->replaced_by) { // (Which sentence, for one that's replaced)
        for (int i = 0; i < r->world_uses.count; i++) writes |= r->world_uses.items[i].writes;
    }
    const bool called = (e->kind == E_CALL || e->kind == E_METHOD) && (e->call == CALL_FUNCTION || e->call == CALL_METHOD);
    // Another package's code may run in a virtual function's place: this compilation's summary of it speaks for
    // that, its code here doesn't. It isn't followed, and it's no function to write a second form of.
    const bool replaceable = m->is_virtual || m->is_override || m->replaced_by;
    // One that writes is called as a function is, by its name, which the second form's takes the place of: a
    // property or an operator isn't
    if (replaceable || !m->body || (writes && !called)) {
        gather_keeps(w, writes && called ? WORLD_KEPT_THROUGH : WORLD_KEPT_CALL, writes && called ? NULL : reached, m, NULL, e->at);
        return true;
    }
    if (writes && !gather_through(m)) {
        gather_keeps(w, WORLD_KEPT_THROUGH, NULL, m, NULL, e->at);
        return true;
    }
    for (int i = 0; i < w->reached.count; i++) {
        if (w->reached.items[i] == m) return false; // Gone through already
    }
    vec_push(w->reached, m);
    const decl *in = w->reach_in, *from = w->reach_from;
    const gather_plan *cut = w->reach_cut;
    if (!in) w->reach_from = m;
    w->reach_in = m;
    w->reach_cut = NULL;
    if (writes) {
        // (Before its plan: a write inside code handed on is that, not a statement that couldn't be cut)
        const expr *code = find_in_stmt(m->body, gather_passes_code, NULL);
        if (code) gather_keeps(w, WORLD_KEPT_WORDS, NULL, NULL, "it passes code as a value, which could read what it changes", code->at);
        const gather_plan *plan = !w->failed ? gather_routine_plan(w->prog, m) : NULL;
        if (plan && !plan->ok) {
            if (w->kept == WORLD_KEPT_NONE) {
                w->kept = plan->kept;
                w->kept_of = plan->kept_of;
                w->kept_by = plan->kept_by;
                w->kept_words = plan->kept_words;
                w->kept_at = plan->kept_at;
                w->kept_in = m;
            }
            w->failed = true;
        } else if (plan) {
            vec_push(w->reach_plan->through, plan);
            w->reach_cut = plan; // What its statements read from the log's run is no read of its rows'
        }
    }
    if (!w->failed) gather_reach_body(w, m->body);
    w->reach_in = in;
    w->reach_from = from;
    w->reach_cut = cut;
    return w->failed;
}

// Code the system reaches, its own or a function's: nothing in it reads what the system writes through its
// World, and nothing hands code on
static void gather_reach_body(gather_walk *w, const stmt *body)
{
    (void)find_in_stmt(body, gather_reaches, w);
    if (w->failed) return;
    const expr *code = find_in_stmt(body, gather_passes_code, NULL);
    if (code) gather_keeps(w, WORLD_KEPT_WORDS, NULL, NULL, "it passes code as a value, which could read what it changes", code->at);
}

// Whether a statement holds a write through the World of one component
static bool gather_writes_component(const expr *e, const void *component)
{
    return world_write(e) && e->type_decl == component;
}

// Whether some statement the system logs, its own or a function's, writes `component`
static bool gather_logs_component(const gather_plan *plan, const decl *component)
{
    for (int i = 0; i < plan->stmts.count; i++) {
        if (gather_logged_find(&plan->stmts.items[i], gather_writes_component, component)) return true;
    }
    for (int i = 0; i < plan->through.count; i++) {
        const gather_plan *p = plan->through.items[i];
        for (int k = 0; k < p->stmts.count; k++) {
            if (gather_logged_find(&p->stmts.items[k], gather_writes_component, component)) return true;
        }
    }
    return false;
}

// Whether a value is only read where it is: a name, or a field of one
static bool gather_read_only(const expr *e)
{
    while (e && e->kind == E_MEMBER && !e->property) e = e->object;
    return e && (e->kind == E_NAME || e->kind == E_THIS);
}

// A constructor's call, which step_cost reckons at thirty operations: a conversion, or a few stores
static bool gather_constructs(const stmt *s, const expr *call, const void *with, uint64_t *instead)
{
    (void)s;
    (void)with;
    (void)instead;
    return call && call->call == CALL_CONSTRUCT;
}

// What working out the values a logged statement takes from its row costs: `power * Math.Sqrt(reach)` of
// `target.hp -= power * Math.Sqrt(reach);`. It's the row's work, on its thread, as it would be in a local before the
// statement. A value that's only read costs what logging it does, and counts for neither; nor does a conversion.
static uint64_t gather_taken_cost(const gather_stmt *gs)
{
    bool (*const was)(const stmt *, const expr *, const void *, uint64_t *) = cost_leaves_out;
    cost_leaves_out = gather_constructs;
    uint64_t cost = 0;
    for (int i = 0; i < gs->captures.count; i++) {
        if (!gather_read_only(gs->captures.items[i].value)) cost += value_cost(gs->captures.items[i].value);
    }
    cost_leaves_out = was;
    return cost;
}

// What the work rule leaves out of a row's cost (cost_leaves_out). Always what a call of a function the system
// writes through costs by itself: such a call is there to reach a statement of the log, and the same row with
// the write as its own statement has none and is reckoned the same. And, to find what the rows keep, each
// statement the system logs, its own or a function's, wherever the reckoning comes to it: all but the values it
// takes from the row, which the row works out before it logs them (gather_taken_cost).
// Where the row is reckoned for the measured line (GATHER_ENTRY_WORK), two calls more, each by itself, with
// what it's handed still counted: a constructor's (`float(x)`, `int(y)` and `float3(a, b, c)` are a conversion
// or a few stores, where a call is reckoned at thirty operations: step_cost), and a logged statement's own
// (`log.seen.Add(x)`: the log's run makes that call, not the row).
typedef struct gather_without {
    const gather_plan *plan;
    bool logged;   // The logged statements too
    bool measured; // ...and what the measured line doesn't count
} gather_without;

static bool gather_left_out(const stmt *s, const expr *call, const void *with, uint64_t *instead)
{
    const gather_without *w = with;
    if (call) {
        if (w->measured && call->call == CALL_CONSTRUCT) return true;
        for (int i = 0; w->measured && i < w->plan->stmts.count; i++) {
            const stmt *from = w->plan->stmts.items[i].from;
            if (from->kind == S_EXPR && from->value == call) return true;
        }
        return (call->call == CALL_FUNCTION || call->call == CALL_METHOD) && call->method && gather_goes_through(w->plan, call->method);
    }
    if (!w->logged) return false;
    // (Each statement of a run that's one entry is the log's: gather_member. What the run takes is counted at its last)
    for (int i = -1; i < w->plan->through.count; i++) {
        const gather_plan *p = i < 0 ? w->plan : w->plan->through.items[i];
        const int index = gather_index(p, s);
        if (index >= 0) *instead = gather_taken_cost(&p->stmts.items[index]);
        if (index >= 0 || gather_member(p, s, NULL) >= 0) return true;
    }
    return false;
}

// Roughly what a row costs, as step_cost counts it (the functions called counted in as deep as it goes, a loop's
// statements as often as the loop is reckoned to run): all of it, or without what it logs; as the line from
// before counts it, or as the measured one does
static uint64_t gather_row_cost(const gather_plan *plan, const stmt *body, const bool kept, const bool measured)
{
    const gather_without without = {plan, kept, measured};
    cost_leaves_out = gather_left_out;
    cost_leaves_with = &without;
    const uint64_t cost = step_cost(body);
    cost_leaves_out = NULL;
    cost_leaves_with = NULL;
    return cost;
}

// Whether an expression is more than arithmetic on what's at hand: a call that isn't a constructor's (a
// property's getter among them: `transform.position`), an element looked up, a choice between two values, text
// put together, anything that waits or can fail
static bool gather_heavy(const expr *e, const void *with)
{
    (void)with;
    switch (e->kind) {
    case E_INT: case E_FLOAT: case E_BOOL: case E_NAME: case E_BINARY: case E_UNARY: case E_LITERAL: case E_THIS: case E_DEFAULT:
    case E_STEP:
        return false;
    case E_MEMBER:
        return e->property != NULL;
    case E_CALL: case E_METHOD:
        return e->call != CALL_CONSTRUCT;
    default:
        return true;
    }
}

// Whether what a row does is arithmetic in a straight line: declarations, assignments and expressions one after
// another, with no loop, no `if` or `switch`, no `return`, and nothing gather_heavy finds. Such rows are what
// the work rule's measured line was measured on (system_gather_plan). A singleton's own call that the plan logs
// (`log.seen.Add(x)`) is one thread's either way, and what it's handed is the row's: held to the same.
static bool gather_straight(const gather_plan *plan, const stmt *s)
{
    if (!s) return true;
    if (s->kind != S_BLOCK && s->kind != S_VAR && s->kind != S_ASSIGN && s->kind != S_EXPR) return false;
    if (gather_index(plan, s) >= 0 && s->kind == S_EXPR && s->value && (s->value->kind == E_CALL || s->value->kind == E_METHOD)) {
        if (find_in_expr(s->value->object, gather_heavy, NULL)) return false;
        for (int i = 0; i < s->value->args.count; i++) if (find_in_expr(s->value->args.items[i], gather_heavy, NULL)) return false;
        return true;
    }
    if (find_in_expr(s->value, gather_heavy, NULL) || find_in_expr(s->target, gather_heavy, NULL) || s->property_set) return false;
    for (int i = 0; i < s->stmts.count; i++) if (!gather_straight(plan, s->stmts.items[i])) return false;
    return true;
}

// The rules a system's writes through its World are put off by, but for what each statement is (gather_world,
// gather_run) and what its code reads outside them (gather_reach_body, once the statements are cut): what the
// components are, and that the system has none of them as a parameter or in a query, which a row reads where it
// is. Where one doesn't hold, what keeps them (gather_keeps).
static void gather_world_rules(gather_walk *w)
{
    const decl *sys = w->sys;
    for (int i = 0; i < sys->world_uses.count && !w->failed; i++) {
        const world_use *u = &sys->world_uses.items[i];
        if (!u->writes) continue;
        const decl *d = u->component;
        // (Transform's fields are places among its parents'; a component with text changes a heap)
        if (d->builtin) gather_keeps(w, WORLD_KEPT_COMPONENT, d, NULL, "is one of the engine's", u->write_at);
        else if (d->is_scene) gather_keeps(w, WORLD_KEPT_COMPONENT, d, NULL, "is a scene", u->write_at);
        else if (decl_needs_own(d)) gather_keeps(w, WORLD_KEPT_COMPONENT, d, NULL, decl_has_text(d) ? "holds text, lists or grids" : "holds objects", u->write_at);
        else if (d->is_local) gather_keeps(w, WORLD_KEPT_COMPONENT, d, NULL, "is each machine's own", u->write_at);
        else if (d->has_preparation_state) gather_keeps(w, WORLD_KEPT_COMPONENT, d, NULL, "has a scene's preparation", u->write_at);
        else if (!u->through_world) gather_keeps(w, WORLD_KEPT_COMPONENT, d, NULL, "is changed some other way than through the World", u->write_at);
        else if (u->query_read) gather_keeps(w, WORLD_KEPT_QUERY, d, NULL, NULL, u->at);
        for (int k = 0; k < sys->params.count && !w->failed; k++) {
            const param *p = &sys->params.items[k];
            if (p->type.kind != TY_COMPONENT || p->type.decl != d || p->previous) continue;
            if (p->mode == PARAM_READ || p->mode == PARAM_MUT) gather_keeps(w, WORLD_KEPT_PARAM, d, NULL, p->mode == PARAM_MUT ? "mut" : NULL, p->at);
        }
    }
}

// What of a system keeps its rows in order whatever it writes through its World, in the schedule's words, and
// where in its code that is, if it's somewhere: NULL where it's none of these. (Every test system_gather_plan's
// `plain` makes of the system itself is one of these.) `of`: the component, where it's that it changes one of its own
// entities' and reads others'.
static const char *gather_system_keeps(const program *prog, const decl *sys, loc *at, const decl **of)
{
    *at = (loc){0};
    *of = NULL;
    if (sys->reaches_extern) return "it calls C";
    if (sys->asks_tasks) return "it counts or ends an entity's tasks";
    if (sys->starts_tasks || sys->is_async) return "it starts tasks";
    if (sys->is_virtual || sys->is_override || sys->replaced_by) return "it's virtual, or overrides another";
    if (sys->preparation_cpu || sys->preparation_owner) return "it prepares a scene";
    if (prog->shard_state) return "the game has shards";
    if (prog->rows_whole) return "this build keeps its rows whole, for a debugger";
    if (sys->params.count > GATHER_PARAMS) {
        *at = sys->params.items[GATHER_PARAMS].at;
        return "it takes more than 64 parameters";
    }
    if ((sys->task_access[0] | sys->task_access[1]) & 2u) {
        *at = sys->task_write_at;
        return "it changes tasks";
    }
    const world_use *read = world_reads_own_writes(sys);
    if (read) {
        *of = read->component;
        return "it changes one and reads others'";
    }
    if (sys->writes_text) return "it changes text, lists or grids";
    return NULL;
}

static const char *const gather_does_words[] = {
    "sends", "spawns", "adds or removes a component", "destroys an entity", "rolls", "reads through the World", "calls C",
    "starts a task", "calls a function that sends, spawns or changes what entities have", "hands the World to a function",
    "passes an error on with 'try'",
};

static bool gather_does(const expr *e, const void *what)
{
    const decl *m = e->method;
    switch (*(const int *)what) {
    case 0: return e->call == CALL_SEND;
    case 1: return e->call == CALL_SPAWN || e->call == CALL_LOAD;
    case 2: return e->call == CALL_ADD || e->call == CALL_REMOVE;
    case 3: return e->call == CALL_DESTROY || e->call == CALL_UNLOAD || e->call == CALL_FINISH || e->call == CALL_JOIN_AGAIN || e->call == CALL_KEEP || e->call == CALL_MOVE_SCENE;
    case 4: return e->call == CALL_ROLL || e->call == CALL_RANDOM || (m && m->rolls);
    case 5: // In a function it calls, or some way that's neither the log's run's to make nor a plain value
            // (gather_keep_read, gather_plain_read): a machine's own component, a Transform's place among its parents'
        return (e->call == CALL_WORLD && !world_write(e) && e->type_decl && e->type_decl->is_local) || e->call == CALL_TRANSFORM
            || (e->call == CALL_EXISTS && e->local_world)
            || (m && m->world_uses.count > 0);
    case 6: return m && (m->is_extern || m->reaches_extern);
    case 7: return m && (m->is_async || m->starts_tasks);
    case 8: return m && (m->acts[0] || m->acts[1] || m->spawns);
    case 9: // (One that reads only the tick's start through it reaches nothing the schedule notes)
        for (int i = 0; (e->kind == E_CALL || e->kind == E_METHOD) && i < e->args.count; i++) {
            if (e->args.items[i] && e->args.items[i]->type.kind == TY_WORLD) return true;
        }
        return false;
    case 10: return e->kind == E_TRY; // It would leave the function from inside the block, as a `return` would
    default: return false;
    }
}

// What keeps a write through the World where it is, where cutting a part of it failed and nothing said why: the
// first thing in the part a log can't do, "its block sends", or that the part is more than plain values
static void gather_part_keeps(gather_walk *w, const gather_part *part, const expr *e, const stmt *s, const loc at)
{
    w->failed = true;
    if (w->kept != WORLD_KEPT_NONE) return;
    for (int what = 0; what < (int)(sizeof gather_does_words / sizeof *gather_does_words); what++) {
        const expr *found = e ? find_in_expr(e, gather_does, &what) : find_in_stmt(s, gather_does, &what);
        if (!found) continue;
        if (part == &gather_part_reach) { // "what it reads of Health reaches code that sends"
            gather_says(w, part, gather_does_words[what], found->at);
            return;
        }
        const size_t size = strlen(part->name) + strlen(gather_does_words[what]) + 2u;
        char *words = arena_alloc(size);
        snprintf(words, size, "%s %s", part->name, gather_does_words[what]);
        gather_keeps(w, WORLD_KEPT_WORDS, NULL, NULL, words, found->at);
        return;
    }
    gather_says(w, part, part->plain, at);
}

static stmt *gather_block(gather_walk *w, const stmt *s);

// The write itself, kept for the log: its entity cut from it, then its value (a Set) or its block (an Edit)
static expr *gather_write(gather_walk *w, const expr *e)
{
    expr *n = NEW(expr);
    *n = *e;
    const bool edit = str_eq_c(e->name, "Edit");
    if (e->args.count != 2 || e->hoisted || e->arg_order.count || (edit && (!e->block || !e->edit_binding))) {
        w->failed = true;
        return n;
    }
    n->args.items = arena_alloc(sizeof *n->args.items * 2u);
    memcpy(n->args.items, e->args.items, sizeof *n->args.items * 2u);
    const gather_part *around = w->part; // (One inside a block, or in a statement put off for what it reads: that goes on)
    w->part = &gather_part_entity;
    gather_cut(w, &n->args.items[0]);
    if (w->failed) gather_part_keeps(w, w->part, e->args.items[0], NULL, e->args.items[0]->at);
    w->part = edit ? &gather_part_block : &gather_part_value;
    if (edit) {
        w->edits++;
        n->block = gather_block(w, e->block);
        w->edits--;
        w->part = around;
        return n;
    }
    gather_cut(w, &n->args.items[1]);
    if (w->failed) gather_part_keeps(w, w->part, e->args.items[1], NULL, e->args.items[1]->at);
    w->part = around;
    return n;
}

// A statement of an Edit's block, kept for the log with the row's values cut from it. It changes the components
// being edited and the locals the block declares, and nothing else; it leaves the block by its end alone.
static stmt *gather_block_cut(gather_walk *w, const stmt *s)
{
    stmt *n = NEW(stmt);
    *n = *s;
    switch (s->kind) {
    case S_BLOCK:
        if (s->stmts.count) n->stmts.items = arena_alloc(sizeof *n->stmts.items * (size_t)s->stmts.count);
        for (int i = 0; i < s->stmts.count; i++) n->stmts.items[i] = gather_block(w, s->stmts.items[i]);
        return n;
    case S_IF:
        gather_cut(w, &n->cond);
        n->then_stmt = gather_block(w, s->then_stmt);
        n->else_stmt = gather_block(w, s->else_stmt);
        return n;
    case S_VAR: // A local of the block's: a plain value, which the log's run declares as the row's would
        if (w->local_count >= (int)(sizeof w->locals / sizeof *w->locals)) {
            gather_block_keeps(w, "declares more than 64 variables", s->at);
            return n;
        }
        if (s->out_decl || !guard_value(s->type)) {
            w->failed = true;
            return n;
        }
        gather_cut(w, &n->value);
        w->locals[w->local_count++] = s;
        return n;
    case S_ASSIGN:
        if (!gather_edited_place(w, s->target)) {
            gather_block_keeps(w, "changes more than what it edits", s->at);
            return n;
        }
        if (s->property_set) w->failed = true;
        if (s->operator_decl) gather_calls(w, s->operator_decl, s->at);
        for (int i = 0; s->operator_decl && i < s->operator_decl->params.count; i++) {
            w->failed |= s->operator_decl->params.items[i].mode == PARAM_MUT;
        }
        gather_cut(w, &n->target);
        gather_cut(w, &n->value);
        return n;
    case S_EXPR: {
        const expr *e = s->value;
        if (e && e->kind == E_STEP && e->step) return gather_block(w, e->step); // health.hits++: its assignment
        if (world_write(e)) { // Another, inside this one: part of it
            n->value = gather_write(w, e);
            return n;
        }
        // A function or a method of the game's, handed a place in what's edited to change
        if (!e || (e->kind != E_CALL && e->kind != E_METHOD) || (e->call != CALL_FUNCTION && e->call != CALL_METHOD)) {
            w->failed = true;
            return n;
        }
        gather_cut(w, &n->value);
        return n;
    }
    case S_WHILE:
    case S_FOR:
        w->loops++;
        w->breaks++;
        n->init = gather_block(w, s->init);
        gather_cut(w, &n->cond);
        n->step = gather_block(w, s->step);
        n->then_stmt = gather_block(w, s->then_stmt);
        w->loops--;
        w->breaks--;
        return n;
    case S_SWITCH:
        gather_cut(w, &n->cond);
        w->breaks++;
        if (s->cases.count) {
            n->cases.items = arena_alloc(sizeof *n->cases.items * (size_t)s->cases.count);
            memcpy(n->cases.items, s->cases.items, sizeof *n->cases.items * (size_t)s->cases.count);
        }
        for (int i = 0; i < s->cases.count; i++) { // (Its labels are constants)
            const switch_case *from = &s->cases.items[i];
            switch_case *section = &n->cases.items[i];
            if (from->body.count) section->body.items = arena_alloc(sizeof *section->body.items * (size_t)from->body.count);
            for (int k = 0; k < from->body.count; k++) section->body.items[k] = gather_block(w, from->body.items[k]);
        }
        w->breaks--;
        return n;
    case S_BREAK:
    case S_CONTINUE: // Out of a loop around the write, it would skip what's left of the row's round: the row has run
        if ((s->kind == S_BREAK ? w->breaks : w->loops) <= 0) {
            gather_block_keeps(w, "leaves a loop around it", s->at);
        }
        return n;
    case S_RETURN: // It would end the row
        gather_block_keeps(w, "returns", s->at);
        return n;
    case S_FAIL: // ...and so would this, a function's that can fail
        gather_block_keeps(w, "fails", s->at);
        return n;
    default:
        gather_block_keeps(w, "has a 'foreach' or a 'parallel' loop", s->at);
        return n;
    }
}

static stmt *gather_block(gather_walk *w, const stmt *s)
{
    if (!s || w->failed) return (stmt *)(uintptr_t)s;
    stmt *n = gather_block_cut(w, s);
    if (w->failed) gather_part_keeps(w, gather_block_part(w), NULL, s, s->at);
    return n;
}

// A statement that writes through the World, cut in two: what its row logs, and the statement run from the log
static void gather_world(gather_walk *w, gather_plan *plan, const stmt *s)
{
    gather_stmt made = {.from = s, .replay = NEW(stmt)};
    *made.replay = *s;
    w->into = &made;
    w->editing = true;
    w->reads_of = NULL;
    w->edits = 0;
    w->local_count = 0;
    w->loops = w->breaks = 0;
    made.replay->value = gather_write(w, s->value);
    w->editing = false;
    w->into = NULL;
    if (w->failed) {
        gather_part_keeps(w, &gather_part_block, NULL, s, s->at);
        return;
    }
    plan->world = true;
    made.in_block = w->blocks > 0;
    vec_push(plan->stmts, made);
}

// ---------------------------------------------------------------------------
// Statements put off for what they read
//
// A row may read a component its system writes through the World only where the read's value goes nowhere but
// into what's put off: then the read is put off with it, and the log's run makes it, of the world as the
// entries before it left it, which is what one thread's row finds there.
//
// A statement is put off whole (gather_run) when its own line reads such a component: the condition of an `if`
// (with every `else`), of a `while` or a `for`, what a `switch` goes by, the value a variable is declared from.
// What it reads there is a Get or a TryGet of a component the code writes through its World (gather_own_read).
// With it go the statements after it in its block, through the last one that names a variable it declares, or
// that one of them declares: `var hp = world.Get<Health>(t).value; if (hp > 0) world.Edit<Health>(t, h) { ... }`
// is one entry, and so is an `if` whose TryGet's `out var` a later statement names. Between the first and the
// last, a `var` whose value is plain values of the row, and names nothing of the run's, stays in the row where
// it is: it changes nothing, so what the entry takes from the row is the same where the last statement is as
// where each statement of the run was. Every other statement there is the run's.
//
// What's put off is cut as an Edit's block is (gather_block): it changes what its Edits edit and the variables
// it declares, and nothing else; it writes through the World, declares, loops, branches, and calls functions that
// do only what they're handed; it sends, spawns, queues and rolls nothing, and leaves by its end alone. So a read
// whose value reaches an assignment of the row's own, a send, a `return`, a call that changes something of the
// row's, keeps the system in order, and the schedule says which read and what it reaches (WORLD_KEPT_REACHES).
// A statement with no read of its own in it is the row's: its parts are gone through one by one.
//
// Why the world comes out the same: an entry runs the statements one thread's row runs there, on the values
// that row had there (the plain values it took are the row's, which nothing between changes), against a world
// that holds the writes of every entry before it in the rows' order and nothing else of this system's (every
// write of the components is an entry; no row reads them outside one, gather_reaches). That is the world one
// thread's row finds at that statement, for those components; nothing else it reads differs.

// The first read, in a statement's own line, of the values of a component the code writes through its World:
// NULL where its line reads none. (The statements in it are gone through after it.)
static const expr *gather_own_read(const gather_walk *w, const stmt *s)
{
    const decl *sys = w->sys;
    bool writes = false;
    for (int i = 0; i < sys->world_uses.count && !writes; i++) writes = sys->world_uses.items[i].writes;
    if (!writes) return NULL;
    const expr *found = NULL;
    const expr *e = s->value;
    // A write through the World keeps its own reads (gather_world); the block of a call that's copied into the
    // code is the code's own statements
    if (s->kind == S_EXPR && world_write(e)) return NULL;
    if (s->kind == S_EXPR && e && e->call == CALL_FUNCTION && e->method && e->method->takes_action && e->block) {
        for (int i = 0; i < e->args.count; i++) {
            if ((found = find_in_expr(e->args.items[i], gather_reads_written, sys))) return found;
        }
        return find_in_expr(e->object, gather_reads_written, sys);
    }
    if ((found = find_in_expr(s->cond, gather_reads_written, sys)) || (found = find_in_expr(s->value, gather_reads_written, sys))
        || (found = find_in_expr(s->target, gather_reads_written, sys)) || (found = find_in_expr(s->property_set, gather_reads_written, sys))
        || (found = find_in_expr(s->by, gather_reads_written, sys)) || (found = find_in_expr(s->offset, gather_reads_written, sys))) return found;
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].labels.count; k++) {
            if ((found = find_in_expr(s->cases.items[i].labels.items[k], gather_reads_written, sys))) return found;
        }
    }
    // (A loop's own line: what starts it and what steps it)
    if (s->kind == S_FOR && ((found = find_in_stmt(s->init, gather_reads_written, sys))
                             || (found = find_in_stmt(s->step, gather_reads_written, sys)))) return found;
    return NULL;
}

// `if (...) return;` among the statements of the code's own body, where the code returns nothing: what ends a
// row early. In a run it ends the entry early instead, which is the same where the run goes on to the body's
// last statement: nothing of the row comes after it. The log's run has it as `if (!(...)) { the rest }`.
// So is `if (...) continue;` among the statements of a loop's body, which ends that round of it.
static bool gather_guard(const gather_walk *w, const stmt *s, stmt *const *list)
{
    const decl *code = w->sys;
    if (s->kind != S_IF || s->else_stmt || !s->cond) return false;
    const stmt *then = s->then_stmt;
    if (then && then->kind == S_BLOCK && then->stmts.count == 1) then = then->stmts.items[0];
    if (!then) return false;
    if (then->kind == S_CONTINUE) return list == w->round;
    if (!code->body || list != code->body->stmts.items || w->blocks > 0) return false;
    if (code->kind != DECL_SYSTEM && code->return_type.kind != TY_VOID) return false;
    return then->kind == S_RETURN && !then->value;
}

// The statement at `first` of a list, whose own line makes `read`, put off with what follows of it: the last
// statement of the list it took, which the list's walk goes on after
static int gather_run(gather_walk *w, gather_plan *plan, stmt *const *list, const int count, const int first, const expr *read)
{
    gather_stmt made = {0};
    stmt *block = NEW(stmt);
    *block = (stmt){.kind = S_BLOCK, .at = list[first]->at};
    stmt *into = block; // Where the run's statements go: the block, or what follows a guard in it
    w->into = &made;
    w->editing = true;
    w->part = &gather_part_reach;
    w->reads_of = read->type_decl;
    w->edits = 0;
    w->local_count = 0;
    w->loops = w->breaks = 0;
    int last = first;
    for (int i = first; i <= last && !w->failed; i++) {
        const stmt *s = list[i];
        // A variable of the row's own between two of them: the row declares it, where it is
        if (i > first && s->kind == S_VAR && !s->out_decl && (!s->value || (!gather_named(w, s->value) && gather_plain(w->sys, s->value)))) continue;
        if (made.run.count >= GATHER_RUN) {
            gather_block_keeps(w, "is more than 64 statements", s->at);
            break;
        }
        if (gather_guard(w, s, list)) { // The rest of the body, the code's or the loop's, is the run's, under what the guard lets through
            vec_push(made.run, s);
            stmt *guard = NEW(stmt);
            *guard = *s;
            gather_cut(w, &guard->cond);
            if (w->failed) {
                gather_part_keeps(w, &gather_part_reach, s->cond, NULL, s->cond->at);
                break;
            }
            expr *passes = guard->cond;
            if (passes->kind == E_UNARY && passes->op == T_NOT && !passes->method && !passes->hoisted) {
                guard->cond = passes->lhs;
            } else {
                guard->cond = NEW(expr);
                *guard->cond = (expr){.kind = E_UNARY, .op = T_NOT, .at = passes->at, .type = passes->type, .lhs = passes};
            }
            guard->then_stmt = NEW(stmt);
            *guard->then_stmt = (stmt){.kind = S_BLOCK, .at = s->at};
            vec_push(into->stmts, guard);
            into = guard->then_stmt;
            last = count - 1;
            continue;
        }
        // (One that names nothing of the run's is in it for where it stands: where it can't be put off, that's said)
        const bool between = i > first && w->kept == WORLD_KEPT_NONE && !find_in_stmt(s, gather_names_kept, w);
        vec_push(made.run, s);
        stmt *cut = gather_block(w, s);
        vec_push(into->stmts, cut);
        if (w->failed && between) {
            w->kept = WORLD_KEPT_NONE;
            gather_keeps(w, WORLD_KEPT_WORDS, NULL, NULL, "a statement between a read it puts off and the read's use could go "
                                                          "above the read", s->at);
        }
        // Every statement after it that names what the run has declared is the run's too, and all between
        for (int k = count - 1; k > last && !w->failed; k--) {
            if (!find_in_stmt(list[k], gather_names_edited, w)) continue;
            last = k;
            break;
        }
    }
    w->editing = false;
    w->into = NULL;
    w->reads_of = NULL;
    w->part = NULL;
    if (w->failed) return last;
    made.from = made.run.items[made.run.count - 1];
    made.replay = made.run.count == 1 ? block->stmts.items[0] : block;
    made.in_block = w->blocks > 0;
    plan->world = true;
    vec_push(plan->stmts, made);
    return last;
}

static void gather_statement(gather_walk *w, gather_plan *plan, const stmt *s);

// The statements of a block, or of a `switch`'s section, one by one, and those put off for what they read in runs
static void gather_list(gather_walk *w, gather_plan *plan, stmt *const *list, const int count)
{
    for (int i = 0; i < count && !w->failed; i++) {
        const expr *read = gather_own_read(w, list[i]);
        if (read) i = gather_run(w, plan, list, count, i, read);
        else gather_statement(w, plan, list[i]);
    }
}

static void gather_statement(gather_walk *w, gather_plan *plan, const stmt *s)
{
    if (!s || w->failed) return;
    // One that reads what the code writes through its World, and is no statement of a list (an `if`'s only one)
    const expr *read = gather_own_read(w, s);
    if (read) {
        stmt *one = (stmt *)(uintptr_t)s;
        (void)gather_run(w, plan, &one, 1, 0, read);
        return;
    }
    switch (s->kind) {
    case S_ASSIGN: {
        const param *root = gather_root(s->target);
        if (root && gather_param(w->sys, root)) {
            gather_assign(w, plan, s, s);
            return;
        }
        break; // Into something of the row's: what it reads of the singleton is checked below
    }
    case S_EXPR: {
        const expr *e = s->value;
        if (world_write(e)) { // world.Edit, world.Set: logged whole, with what it takes from the row
            gather_world(w, plan, s);
            return;
        }
        // The block of a call that's copied into the code (a function that takes an Action, gen_inline) is the
        // code's own, run where the function says: its statements are cut as the rest are. (One that names a
        // singleton the system gathers isn't followed: gather_free, below.)
        if (e && e->call == CALL_FUNCTION && e->method && e->method->takes_action && e->block && !gather_refs(e, w->sys)) {
            w->blocks++;
            gather_statement(w, plan, e->block);
            w->blocks--;
            return;
        }
        if (!gather_refs(e, w->sys)) return;
        if (e->kind == E_STEP && e->step) { // crowd.count++ as a statement: its assignment
            gather_assign(w, plan, s, e->step);
            return;
        }
        // A call that changes the singleton: a method of a place in it, or a function handed one `mut`
        bool changes = e->kind == E_METHOD && gather_refs(e->object, w->sys);
        const bool routine = e->call == CALL_FUNCTION || e->call == CALL_METHOD;
        for (int i = 0; routine && e->method && i < e->args.count && i < e->method->params.count; i++) {
            changes |= e->method->params.items[i].mode == PARAM_MUT && gather_refs(e->args.items[i], w->sys);
        }
        if ((e->kind != E_CALL && e->kind != E_METHOD) || !changes) break; // It only reads it: checked below
        gather_stmt made = {.from = s, .replay = NEW(stmt)};
        *made.replay = *s;
        w->into = &made;
        gather_cut(w, &made.replay->value);
        w->into = NULL;
        if (!w->failed) vec_push(plan->stmts, made);
        return;
    }
    case S_PARALLEL: // Its steps are on other threads again
        if (gather_refs_stmt(s, w->sys)) w->failed = true;
        return;
    case S_FOR: // What starts and steps a loop names no singleton the system gathers
        // (A write through the World there, `for (...; ...; world.Set<Mark>(...))`, is a statement as any other
        // is: what starts a loop and what steps it are written as statements, gen_stmt)
        if (gather_refs_stmt(s->init, w->sys) || gather_refs_stmt(s->step, w->sys)) w->failed = true;
        break;
    default: break;
    }
    gather_free(w, s->cond);
    gather_free(w, s->value);
    gather_free(w, s->target);
    gather_free(w, s->property_set);
    gather_free(w, s->by);
    gather_free(w, s->offset);
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].labels.count; k++) gather_free(w, s->cases.items[i].labels.items[k]);
        gather_list(w, plan, s->cases.items[i].body.items, s->cases.items[i].body.count);
    }
    gather_list(w, plan, s->stmts.items, s->stmts.count);
    gather_statement(w, plan, s->init);
    gather_statement(w, plan, s->step);
    stmt *const *const round = w->round;
    const bool loop = s->kind == S_FOR || s->kind == S_WHILE || s->kind == S_FOREACH;
    if (loop) w->round = s->then_stmt && s->then_stmt->kind == S_BLOCK ? s->then_stmt->stmts.items : NULL;
    gather_statement(w, plan, s->then_stmt);
    w->round = round;
    gather_statement(w, plan, s->else_stmt);
}

// ---------------------------------------------------------------------------
// The log's run by share
//
// A statement put off for the World changes the components of the entities it
// names and nothing else: its block names what it edits, the locals it
// declares, the row's values it logged, read-only singletons and constants.
// So two entries that name different entities can run in either order, or at
// once, and leave the same bytes; only the entries of one entity have an
// order, the rows'. The log's run is shared out by that:
// - an entry's targets are the entities of every write in its statement: an
//   Edit's, each name's of an Edit of two, those of the Edits and Sets inside
//   its block (whether or not the block comes to them), a Set's; in a run of
//   statements put off for what they read, those of every write in the run.
//   Each is a value the row logs, or one that's the same whenever it's read
//   (a constant, a field of a read-only singleton), so the row knows it
//   before the statement runs (gather_aims). The row finds where each is
//   stored and logs that with the entry (struct purr_gather_..., `l<n>`): an
//   entity's place is the same whenever it's asked while the tick's systems
//   run, as what it has is (they come, go and move at the tick's end), and
//   the log's run then reads and writes by place where it looked the entity
//   up twice (purr_world_edit_<T>_at, purr_store_<T>_at,
//   purr_world_set_<T>_at);
// - the entities it reads when the log runs, of a component an entry may
//   write, are its targets too (gather_read_ordered: a Get or a TryGet kept
//   for the log's run, gather_keep_read). What such a read finds is what the
//   entries before it in the rows' order left of that entity, so the entry
//   keeps its place among the entries that write that entity exactly as it
//   does among those that write the ones it writes. The row finds such an
//   entity's share and logs no place for it (the read is by entity, as in a
//   row); one that's a target already isn't found twice;
// - a share is a chunk of an archetype's rows (purr_gather_share, purr/jobs.h):
//   a target's place says which. The pages a write may copy and put in its
//   table's place are a chunk's, so one share's entries are the only ones that
//   touch them, and what stores a component needs nothing more to be called
//   from several threads; and threads write different cache lines;
// - an entry all of whose targets are in one share is pushed to it
//   (purr_gather_push_to): each task's log keeps a share's entries together,
//   in the order they were pushed, and each share's entries run in the tasks'
//   order: the rows' order. Every entry that names an entity is in that
//   entity's share, so an entity's entries run in the rows' order whichever
//   thread takes its share, and whichever order the shares are run in;
// - an entry whose targets are in two shares is no share's
//   (PURR_GATHER_CROSSED). It and every entry with targets that its task logs
//   after it are kept in the order pushed, and that tick's run of the
//   system's log is one thread's, a task's log after another: its shares'
//   entries, which were all pushed before the others, then the others. An
//   entity's entries are in the rows' order still;
// - an entry none of whose targets is stored anywhere changes nothing, and
//   isn't logged (PURR_GATHER_NOWHERE): gone, or spawned this tick. (What's
//   put off does nothing but write through the World, and every entity it
//   writes is a target; what it reads goes only into that);
// - the entries a system that also gathers into its singletons logs for them
//   keep one order among themselves, with their rows' ends: a share of their
//   own (PURR_GATHER_ORDERED), which one thread runs beside the others. They
//   and the World's entries change different things and read nothing of each
//   other's: a block names no singleton the system changes, and what a
//   singleton's statement reads through the World is a component nothing the
//   system reaches writes, worked out in its row (gather_plain_read).
// What keeps a whole run on one thread, as the code was (gather_plan.one_thread):
// - a write, or a read of what an entry may write, whose entity the row
//   doesn't know: read from what an Edit around it edits, from a local its
//   block declares, or from another such read
//   (`world.Get<Health>(world.Get<Health>(a).next)`). Which entries it shares
//   a target with depends on what other entries leave;
// - code that logs (Debug.Log, Debug.Assert, in a function a block calls):
//   what it prints comes in the order its calls run;
// - gather_stmt.one_thread, for whatever else makes an entry's result depend on
//   another's by anything but a target they share.
// Such a system's entries are pushed with no share (purr_gather_push) and run
// by the loop it had. A function it writes through may push to shares, for
// the systems whose logs are shared out: its rows say first that their log is
// in the order pushed (purr_gather_plain, gather_goes_plain).
// Whether a run that could be shared out is, is asked each tick of what the
// logs hold (purr_gather_shared): where the answer is no, one thread goes
// through each task's log in turn, a share's entries after another's.

static bool gather_by_share(const gather_plan *plan)
{
    return !plan->one_thread && (plan->world || plan->sys->kind != DECL_SYSTEM);
}

typedef struct gather_aim {
    gather_stmt *into;
    const decl *sys;
} gather_aim;

// A read the log's run makes (gather_keep_read) that must find what the entries before it in the rows' order
// left, and nothing of those after: a Get or a TryGet, of the world as it is, of a component an entry may write
// of the entity read.
// One question, and one answer to it, decides both where a read is made and whether it's a target: whether a
// read of the component, anywhere in what the system reaches, can be of an entity an entry writes it of
// (world_reads_what_it_writes: the system's summary, through the functions it reaches too, by the archetypes its
// references say). Where it can, a Get is made by the log's run (gather_reads_kept) and its entity is a target,
// as a TryGet's is and that of every other read of the component the run makes, whatever the one call's own
// reference says: the answer is the code's and the component's, not a call's. Where it can't (the system writes
// none of it, or only of entities none of which a read of its can be of), a Get of an entity the row knows is a
// plain value of the row (gather_plain_read), which is no part of the entry as the log runs it and so no
// target; and a read the run makes all the same (a TryGet, or a Get of an entity read from what the statement
// edits) is of what no entry writes, the same whenever it's made: no target either, and nothing that keeps the
// log on one thread.
// A function's plan is every caller's, and a caller may write what the function only reads, so there every such
// read counts. (Whether an entity has a component is the same whenever it's asked, and so is the tick's start.)
static bool gather_read_ordered(const decl *sys, const expr *e)
{
    if (e->kind != E_METHOD || e->call != CALL_WORLD || world_write(e) || e->world_previous || !e->type_decl) return false;
    if (!str_eq_c(e->name, "Get") && !str_eq_c(e->name, "TryGet")) return false;
    return sys->kind != DECL_SYSTEM || world_reads_what_it_writes(sys, e->type_decl);
}

// Whether two of a row's values are one place of it, read at the same moment: a name, or a field of one
static bool gather_same_value(const expr *a, const expr *b)
{
    if (!a || !b || a->kind != b->kind || a->hoisted || b->hoisted) return false;
    if (a->kind == E_NAME) {
        return a->bind == b->bind && (a->bind == BIND_LOCAL ? a->local == b->local : a->bind == BIND_PARAM && a->param == b->param);
    }
    return a->kind == E_MEMBER && a->field && a->field == b->field && !a->property && !b->property && a->swizzle_len <= 0
        && b->swizzle_len <= 0 && gather_same_value(a->object, b->object);
}

// (find_in_expr's test, which goes on through everything: the writes inside a write's block, and each statement
// of a run)
static bool gather_aims_at(const expr *e, const void *with)
{
    const gather_aim *aim = with;
    const bool write = world_write(e);
    if (!write && !gather_read_ordered(aim->sys, e)) return false;
    gather_stmt *gs = aim->into;
    const expr *entity = e->args.count ? e->args.items[0] : NULL;
    int capture = -1;
    for (int i = 0; i < gs->captures.count; i++) {
        if (gs->captures.items[i].named == entity) capture = i;
    }
    if (capture < 0 && !gather_constant(entity) && !gather_settled(aim->sys, entity)) {
        gs->one_thread = true; // Read from what the statement edits, declares or reads when the log runs
        return false;
    }
    const gather_target target = {e, capture, !write};
    vec_push(gs->targets, target);
    return false;
}

// How many of a statement's targets the row logs a place for: its writes
static int gather_placed_count(const gather_stmt *gs)
{
    int count = 0;
    for (int i = 0; i < gs->targets.count; i++) count += !gs->targets.items[i].read;
    return count;
}

// What each statement of a plan writes, and reads of what's written, and whether the plan's log can be run by
// share. (A singleton's statement has nothing through the World as the log runs it: no target.)
static void gather_aims(gather_plan *plan)
{
    plan->one_thread = plan->sys->logs;
    for (int i = 0; i < plan->stmts.count; i++) {
        gather_stmt *gs = &plan->stmts.items[i];
        const gather_aim aim = {gs, plan->sys};
        (void)find_in_stmt(gs->replay, gather_aims_at, &aim);
        plan->one_thread |= gs->one_thread;
        // A read of an entity that's a target already adds nothing to the entry's share, and the row needn't
        // find it again: `if (world.Get<Health>(gun.target).value > 0) world.Edit<Health>(gun.target, ...)`.
        // (Of two reads of one entity the first stays.)
        for (int k = 0; k < gs->targets.count; k++) {
            gather_target *t = &gs->targets.items[k];
            for (int m = 0; t->read && t->capture >= 0 && m < gs->targets.count; m++) {
                const gather_target *other = &gs->targets.items[m];
                if (m == k || other->capture < 0 || (other->read && m > k)) continue;
                if (!gather_same_value(gs->captures.items[other->capture].value, gs->captures.items[t->capture].value)) continue;
                t->capture = -2;
                break;
            }
        }
        int kept = 0;
        for (int k = 0; k < gs->targets.count; k++) {
            if (gs->targets.items[k].capture != -2) gs->targets.items[kept++] = gs->targets.items[k];
        }
        gs->targets.count = kept;
    }
    for (int i = 0; i < plan->through.count; i++) plan->one_thread |= plan->through.items[i]->one_thread;
}

// Whether a system's rows must say that their log is in the order pushed (purr_gather_plain): its log's run is
// one thread's, and a function it writes through pushes to shares, as it does for the systems whose logs are
// shared out
static bool gather_goes_plain(const gather_plan *plan)
{
    if (!plan->ok || !plan->one_thread) return false;
    for (int i = 0; i < plan->through.count; i++) {
        if (gather_by_share(plan->through.items[i])) return true;
    }
    return false;
}

// The place a statement's row logged for a write of it, as the log's run names it: NULL where the code being
// written isn't the log's run of a statement that logs places, or the write isn't one of its targets
static const char *gather_place(const gen *g, const expr *write)
{
    const gather_stmt *gs = g->gathered;
    for (int i = 0; gs && g->gather_placed && i < gs->targets.count; i++) {
        if (gs->targets.items[i].write != write || gs->targets.items[i].read) continue;
        sb name = {0};
        sb_printf(&name, "purr_gl%d", i);
        return name.data;
    }
    return NULL;
}

// A system's plan: `ok` when it gathers. Worked out once for a compilation (schedule_bytes_reset forgets it).
static const gather_plan *system_gather_plan(const program *prog, const decl *sys)
{
    for (int i = 0; i < gather_plans.count; i++) {
        if (gather_plans.items[i].sys == sys) return &gather_plans.items[i];
    }
    gather_plan plan = {.sys = sys};
    gather_walk w = {.prog = prog, .sys = sys};
    int gathered = 0;
    // What it writes through its World is logged too, by rules of its own (gather_world_rules, gather_world)
    bool world = false;
    for (int i = 0; i < sys->world_uses.count; i++) world |= sys->world_uses.items[i].writes;
    world = world && sys->per_entity && sys->body && !sys->is_view && !sys->is_handler && !sys->extern_system && !sys->is_local;
    // (C a system calls ran on one thread, in its entities' order, for as long as the singleton kept it there: a
    // physics world's joints made as its rows come. It stays so.)
    bool plain = sys->per_entity && sys->body && !sys->is_view && !sys->is_handler && !sys->extern_system && !sys->reaches_extern && !sys->starts_tasks
        && !sys->is_async && !sys->is_virtual && !sys->is_override && !sys->replaced_by && !sys->is_local && !sys->preparation_cpu
        && !sys->preparation_owner && !prog->shard_state && !prog->rows_whole
        && sys->params.count <= GATHER_PARAMS && !((sys->task_access[0] | sys->task_access[1]) & 2u) && !world_reads_own_writes(sys);
    for (int i = 0; plain && !world && i < sys->world_uses.count; i++) plain = !sys->world_uses.items[i].writes;
    for (int i = 0; plain && i < sys->params.count; i++) {
        const param *p = &sys->params.items[i];
        if (!gather_param(sys, p)) continue;
        const decl *d = p->type.decl;
        w.written[i] = system_param_bytes(prog, sys, i);
        plain = !d->builtin && !d->is_local && !d->has_preparation_state && !p->local_use && !p->task_own && !p->task_ref;
        gathered++;
    }
    // Its text and lists are the singletons': what's changed of them is changed from the log, in order
    for (int i = 0; plain && sys->writes_text && i < sys->heap_owners.count; i++) {
        bool own = false;
        for (int k = 0; k < sys->params.count; k++) {
            own |= gather_param(sys, &sys->params.items[k]) && sys->params.items[k].type.decl == sys->heap_owners.items[i];
        }
        plain = own;
    }
    // What it has just spawned is in the queue of the thread its rows run on, and there no longer once they have run
    const expr *look = sys->made_run ? sees_made_in(sys, sys->body) : NULL;
    const expr *const added = sys->made_run && !look ? sees_added_in(sys, sys->body) : NULL;
    if (added) look = added;
    if (look) {
        plain = false;
        if (world) gather_keeps(&w, WORLD_KEPT_WORDS, NULL, NULL, added ? "it looks at components it has just added" : "it looks at entities it has just spawned", look->at);
    }
    if (world) {
        w.reach_plan = &plan;
        gather_world_rules(&w);
        // What keeps its rows in order anyway, said of its World writes where it has no singleton to say it of
        loc keeps_at;
        const decl *of;
        const char *keeps = !w.failed && !plain ? gather_system_keeps(prog, sys, &keeps_at, &of) : NULL;
        if (keeps && !gathered) gather_keeps(&w, of ? WORLD_KEPT_OWN : WORLD_KEPT_WORDS, of, NULL, keeps, keeps_at);
    }
    if (plain && !w.failed && (gathered || world)) {
        gather_statement(&w, &plan, sys->body);
        // Nothing reads a component it writes through its World but a statement that's put off, in its own code
        // and in every function it reaches the component through; the functions it writes through join its plan
        if (world && !w.failed) {
            w.reach_cut = &plan;
            gather_reach_body(&w, sys->body);
        }
        // Every write through its World is a statement of the plan's, or in one: one anywhere else would run in
        // the rows, on threads. (A loop's own line is found as it's come to, the block of a call that's copied
        // in is gone through, and a `parallel` loop's steps change only their own places: nothing is known to
        // be left.) The same is true of each function it writes through (gather_routine_plan).
        const expr *stray = world && !w.failed ? find_in_stmt(sys->body, gather_stray_write, &plan) : NULL;
        if (stray) gather_keeps(&w, WORLD_KEPT_WORDS, NULL, NULL, "does it inside another statement", stray->at);
        if (world && !w.failed && plan.stmts.count > GATHER_STMTS) {
            gather_keeps(&w, WORLD_KEPT_WORDS, NULL, NULL, "more than 64 of its statements would be put off", plan.stmts.items[GATHER_STMTS].from->at);
        }
        // ...and each component the schedule has it writing is written by a statement that was found: were one
        // written some way the walk doesn't follow, that write would be in the rows
        int logs = plan.stmts.count;
        for (int i = 0; i < plan.through.count; i++) logs += plan.through.items[i]->stmts.count;
        for (int i = 0; world && !w.failed && i < sys->world_uses.count; i++) {
            const world_use *u = &sys->world_uses.items[i];
            if (u->writes && !gather_logs_component(&plan, u->component)) {
                gather_keeps(&w, WORLD_KEPT_COMPONENT, u->component, NULL, "is changed somewhere that isn't followed", u->write_at);
            }
        }
        plan.world |= !w.failed && logs > plan.stmts.count;
        plan.ok = !w.failed && logs > 0 && plan.stmts.count <= GATHER_STMTS;
        // Worth it only where the rows keep work for the threads: what's run from the log is still one thread's,
        // and logging it costs about what a cheap statement does. By purrc's reckoning of the code as written
        // (the functions called counted in), the rows keep at least as much as the log takes. Measured on a
        // system that only adds (a thousand rows: a count, a sum and a list's Add each): 0.24 ms in order,
        // 0.28 logged and run after; and on one whose rows are a loop of three writes through a function and
        // nothing else (40,000 rows): 2.6 ms in order, 2.8 on one thread and 3.4 on twelve logged and run after.
        // What the log takes is the row's cost less what it keeps, so a statement in a loop counts as often as
        // its loop is reckoned to run, and one in a function wherever the function is called.
        // The measured line:
        // of what that lets through, a system that writes nothing through its World stays in order where its
        // rows are arithmetic in a straight line (gather_straight) reckoned at less than GATHER_ENTRY_WORK for
        // each statement they log. Such rows take 1.2 to 2.5 times as long put off as in order on two threads,
        // on four, and on twenty-four up to 40,000 rows, and as long above that. A row that calls anything,
        // loops or tests is left to the line above (one sine is enough for putting off to pay on four threads,
        // and how many threads a tick has isn't known here), and so is a system that writes through its World,
        // which wasn't measured with more than the lightest row.
        if (plan.ok) {
            const uint64_t whole = gather_row_cost(&plan, sys->body, false, false);
            const uint64_t kept = gather_row_cost(&plan, sys->body, true, false);
            const uint64_t taken = whole > kept ? whole - kept : 0; // What the log takes
            plan.little = kept < taken;
            if (!plan.little && !plan.world && gather_straight(&plan, sys->body)) {
                plan.little = gather_row_cost(&plan, sys->body, false, true) < (uint64_t)plan.stmts.count * GATHER_ENTRY_WORK;
            }
            plan.ok = !plan.little;
            if (plan.little && plan.world) {
                gather_keeps(&w, WORLD_KEPT_WORDS, NULL, NULL, gathered ? "that and what it adds to its singletons are most of what its entities do"
                                                                        : "that is most of what its entities do", (loc){0});
            }
        }
    }
    if (plan.ok) gather_aims(&plan); // (The log's run by share)
    if (!plan.ok) {
        plan.world = false;
        plan.through.count = 0;
        plan.kept = w.kept;
        plan.kept_of = w.kept_of;
        plan.kept_by = w.kept_by;
        plan.kept_words = w.kept_words;
        plan.kept_at = w.kept_at;
        plan.kept_in = w.kept_in;
    }
    vec_push(gather_plans, plan);
    return &gather_plans.items[gather_plans.count - 1];
}

void system_gather_check(const program *prog, decl *sys)
{
    const gather_plan *plan = system_gather_plan(prog, sys);
    sys->gathers = plan->ok;
    sys->gathers_little = plan->little;
    sys->gathers_world = plan->world;
    sys->gathers_shared = plan->ok && gather_by_share(plan);
    sys->world_kept = plan->kept;
    sys->world_kept_of = plan->kept_of;
    sys->world_kept_by = plan->kept_by;
    sys->world_kept_words = plan->kept_words;
    sys->world_kept_at = plan->kept_at;
    sys->world_kept_in = plan->kept_in;
    // The functions it writes through its World in are written a second time, for its rows to call
    for (int i = 0; i < plan->through.count; i++) ((decl *)(uintptr_t)plan->through.items[i]->sys)->puts_off = true;
}

// ---------------------------------------------------------------------------
// Generated C

// Which of the plan's statements `s` is, or -1
static int gather_index(const gather_plan *plan, const stmt *s)
{
    for (int i = 0; plan && i < plan->stmts.count; i++) {
        if (plan->stmts.items[i].from == s) return i;
    }
    return -1;
}

// Which statement of a run `s` is, where it's one and not the run's last, and which of the plan's entries the
// run is (`of`): -1 for anything else. Such a statement is written where the run's last one is, as part of the
// entry, and nowhere else.
static int gather_member(const gather_plan *plan, const stmt *s, int *of)
{
    for (int i = 0; plan && i < plan->stmts.count; i++) {
        const gather_stmt *gs = &plan->stmts.items[i];
        for (int k = 0; k + 1 < gs->run.count; k++) {
            if (gs->run.items[k] != s) continue;
            if (of) *of = i;
            return k;
        }
    }
    return -1;
}

// The statements of a loop that has no rows, as no entity can be in its query: none of them is written anywhere, and
// none has to be (gather_missed)
static void gather_no_rows(gen *g, const stmt *s)
{
    if (!s || !g->gather_of) return;
    const int index = gather_index(g->gather_of, s);
    if (index >= 0 && index < GATHER_STMTS) g->gather_hit |= UINT64_C(1) << index;
    int of = -1;
    const int member = gather_member(g->gather_of, s, &of);
    if (member >= 0 && of < GATHER_STMTS && member < GATHER_RUN) g->gather_skipped[of] |= UINT64_C(1) << member;
    for (int i = 0; i < s->stmts.count; i++) gather_no_rows(g, s->stmts.items[i]);
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].body.count; k++) gather_no_rows(g, s->cases.items[i].body.items[k]);
    }
    gather_no_rows(g, s->init);
    gather_no_rows(g, s->step);
    gather_no_rows(g, s->then_stmt);
    gather_no_rows(g, s->else_stmt);
}

// The number a statement is logged under: a system's own from 1 (0 is a row's end); a function's after every
// system's, the same whichever system's rows log it
static uint32_t gather_tag(const gather_plan *plan, const int index)
{
    return plan->sys->kind == DECL_SYSTEM ? (uint32_t)index + 1u : (uint32_t)(GATHER_STMTS + 1 + plan->base + index);
}

// struct purr_gather_<System>_<n>, struct purr_put_off_<function>_<n>: what statement n takes from its row
static const char *gather_entry(const gather_plan *plan, const int index)
{
    sb name = {0};
    if (plan->sys->kind == DECL_SYSTEM) sb_printf(&name, "purr_gather_%s_%d", decl_cname(plan->sys), index);
    else sb_printf(&name, "%s_%d", put_off_cname(plan->sys), index);
    return name.data;
}

// Whether a function is one the system's plan found it writes through its World in, or on the way to one: its
// statements have their cases in the log's run
static bool gather_goes_through(const gather_plan *plan, const decl *m)
{
    for (int i = 0; i < plan->through.count; i++) {
        if (plan->through.items[i]->sys == m) return true;
    }
    return false;
}

// Whether a statement of the plan's that the code as generated must log wasn't written as its entry, going by
// the bits of those that were (gen.gather_hit): it would have been written some other way, and run in the rows
// The same of a run's other statements, going by those that were come to as statements and written nowhere
// (gen.gather_skipped): one written some other way would run in the rows, and from the log again.
static bool gather_missed(const gather_plan *plan, const uint64_t hit, const uint64_t *skipped)
{
    if (plan->stmts.count > GATHER_STMTS) return true;
    for (int i = 0; i < plan->stmts.count; i++) {
        const gather_stmt *gs = &plan->stmts.items[i];
        if (gs->in_block) continue;
        if (!(hit & (UINT64_C(1) << i))) return true;
        if (gs->run.count > GATHER_RUN) return true;
        for (int k = 0; k + 1 < gs->run.count; k++) {
            if (!(skipped[i] & (UINT64_C(1) << k))) return true;
        }
    }
    return false;
}

static void gen_gather_types(gen *g, const gather_plan *plan)
{
    sb *o = &g->c;
    for (int i = 0; i < plan->stmts.count; i++) {
        const gather_stmt *gs = &plan->stmts.items[i];
        const int targets = gather_by_share(plan) ? gs->targets.count : 0;
        if (!gs->captures.count && !(targets && gather_placed_count(gs))) continue;
        sb_printf(o, "struct %s {\n", gather_entry(plan, i));
        for (int k = 0; k < gs->captures.count; k++) {
            sb_printf(o, "    %s c%d;\n", c_type(gs->captures.items[k].value->type), k);
            if (gs->captures.items[k].owner) sb_printf(o, "    purr_entity o%d;\n", k); // Whose it is
        }
        for (int k = 0; k < targets; k++) { // Where each entity it writes is stored
            if (!gs->targets.items[k].read) sb_printf(o, "    purr_location l%d;\n", k);
        }
        sb_put(o, "};\n");
    }
}

// The most rows a chunk has in any archetype, as a power of two: what a target's share is worked out by
// (purr_gather_share), so that no chunk is in two shares
static int gather_shift(const gen *g)
{
    int shift = 0;
    for (int a = 0; a < g->prog->archetypes.count; a++) {
        if (arch_shift(g, a) > shift) shift = arch_shift(g, a);
    }
    return shift;
}

// By place, for the log's run of a statement whose row found its targets: what stores a component, and what
// world.Edit and world.Set begin with (gen_component_access has them by entity). Written once for a component,
// before the first log's run that needs it.
static void gen_gather_places(gen *g, const gather_plan *plan)
{
    sb *o = &g->c;
    if (!gather_by_share(plan)) return;
    for (int i = 0; i < plan->stmts.count; i++) {
        const gather_stmt *gs = &plan->stmts.items[i];
        for (int k = 0; k < gs->targets.count; k++) {
            if (gs->targets.items[k].read) continue; // (Read by entity, as in a row)
            const decl *d = gs->targets.items[k].write->type_decl;
            bool made = false;
            for (int m = 0; m < g->gather_places.count; m++) made |= g->gather_places.items[m] == d;
            if (made) continue;
            vec_push(g->gather_places, d);
            const char *name = type_cname(d);
            const int c = d->index, lanes = comp_lanes(d), width = comp_width(d);
            sb_printf(o, "PURR_HELPER bool purr_store_%s_at(purr_world *w, const purr_location loc, const %s *v)\n{\n"
                         "    (void)w;\n    (void)v;\n    switch (loc.archetype) {\n", name, name);
            for (int a = 0; a < g->prog->archetypes.count; a++) {
                if (!arch_stores(g, a, c)) continue;
                sb_printf(o, "    case %d: ", a);
                if (comp_sparse(g, c)) sb_printf(o, "if (!%s) return false; ", presence_cell(g, "w", a, c, "loc.row", false));
                sb_printf(o, "purr_table_scatter(&w->%s, %s, loc.row, %d, %du, %du, v); return true;\n", arch_name(g, a),
                          arch_columns(g, a), arch_column(g, a, c), lanes, width);
            }
            sb_put(o, "    default: return false;\n    }\n}\n\n");
            sb_printf(o, "PURR_HELPER %s *purr_world_edit_%s_at(purr_world *w, const purr_component_binding *bindings, const purr_entity e,\n"
                         "                                        const purr_location loc, %s *row)\n{\n"
                         "    %s *const active = purr_bound_component(bindings, w, e, %du);\n"
                         "    if (active) return active;\n"
                         "    return purr_load_%s_at(w, loc, row) ? row : NULL;\n}\n\n", name, name, name, name, c, name);
            // (Whether the entity had one, for a Set the C# didn't test: expr.expected)
            sb_printf(o, "PURR_HELPER bool purr_world_set_%s_at(purr_world *w, const purr_component_binding *bindings, const purr_entity e,\n"
                         "                                        const purr_location loc, const %s value)\n{\n"
                         "    %s row;\n    if (!purr_load_%s_at(w, loc, &row)) return false;\n"
                         "    %s *const active = purr_bound_component(bindings, w, e, %du);\n"
                         "    row = value;\n    purr_store_%s_at(w, loc, &row);\n    if (active) *active = row;\n    return true;\n}\n\n",
                      name, name, name, name, name, c, name);
        }
    }
}

static void gen_stmt(gen *g, const stmt *s);

// What a logged component's entity, or its world, is called where its statement is written, in the row and in
// the log's run (gather_capture.owner; gen_component_owner and component_owner_world ask): NULL for anything else
static const char *gather_owner(const gen *g, const expr *e, const bool world)
{
    const gather_stmt *gs = g->gathered;
    if (!gs || !e || e->kind != E_NAME || !e->hoisted) return NULL;
    for (int k = 0; k < gs->captures.count; k++) {
        if (gs->captures.items[k].named != e || !gs->captures.items[k].owner) continue;
        sb name = {0};
        sb_printf(&name, "%s_%s", e->hoisted, world ? "world" : "entity");
        return name.data;
    }
    return NULL;
}

// The statement as the log runs it, with its captures under their names: in the row where nothing is logged,
// and in purr_replay_<System>
static void gen_gather_run(gen *g, const gather_stmt *gs)
{
    const gather_stmt *around = g->gathered;
    g->gathered = gs;
    gen_stmt(g, gs->replay);
    g->gathered = around;
}

// A read through the World, or a call of the game's code
static bool gather_works(const expr *e, const void *unused)
{
    (void)unused;
    return (e->call == CALL_WORLD && !world_write(e)) || e->call == CALL_FUNCTION || e->call == CALL_METHOD;
}

// Whether an entry is written, for where nothing is logged, as the statements it's of rather than as its cut
// copy on the values worked out for the log: a run of statements, and a write through the World that reads
// through it. The cut copy has every value any branch could use worked out before the statement, which costs
// nothing where the values are fields and sums; a read through the World is a lookup, a function is its code, and a
// run's guard decides whether it's used at all, so one thread's code would do more than the code in order does. As
// written, it is the code in order. (An entry with nothing of those is written as it was.)
static bool gather_lazy(const gather_stmt *gs)
{
    if (gs->run.count) return true;
    if (gs->from->kind != S_EXPR || !world_write(gs->from->value)) return false;
    if (gs->reads.count) return true;
    for (int k = 0; k < gs->captures.count; k++) {
        if (find_in_expr(gs->captures.items[k].value, gather_works, NULL)) return true;
    }
    return false;
}

// A statement as it's written, whatever the plan has of it
static void gen_gather_written(gen *g, const stmt *s)
{
    gen_stmt_now(g, s);
    gen_ix_stamp(g, s);
    ix_check(g, s);
}

// In the system's code, or a function's second form: the row's values, then the statement where it is, or its
// entry in the task's log
static void gen_gather_stmt(gen *g, const gather_plan *plan, const int index)
{
    sb *o = &g->c;
    const gather_stmt *gs = &plan->stmts.items[index];
    line_directive(g, gs->from->at);
    if (index < GATHER_STMTS && plan == g->gather_of) g->gather_hit |= UINT64_C(1) << index;
    line(g, o, "{");
    g->indent++;
    const bool lazy = gather_lazy(gs);
    // (purr_log: the task's log, which the code was handed, and a local to test: codegen.c, gen_log_local)
    if (lazy) { // The values are the log's alone: worked out where there is one
        line(g, o, "if (purr_logs(purr_log)) {");
        g->indent++;
    }
    for (int k = 0; k < gs->captures.count; k++) {
        const gather_capture *c = &gs->captures.items[k];
        indent(g, o);
        sb_printf(o, "const %s %s = ", c_type(c->value->type), c->named->hoisted);
        gen_expr(g, o, c->value);
        sb_put(o, ";\n");
        if (!c->owner) continue;
        // Whose it is, as the call it's handed to would have been told where the statement is
        indent(g, o);
        sb_printf(o, "const purr_entity %s_entity = ", c->named->hoisted);
        gen_component_owner(g, o, c->value);
        sb_put(o, ";\n");
        line(g, o, "const purr_world *const %s_world = %s;", c->named->hoisted, component_owner_world(g, c->value));
        line(g, o, "(void)%s_entity; (void)%s_world;", c->named->hoisted, c->named->hoisted);
    }
    if (!lazy) {
        line(g, o, "if (purr_logs(purr_log)) {");
        g->indent++;
    }
    // Where the log's run can be shared out, the entry goes to its targets' share: the row finds where each
    // is stored, which the log's run then needn't for those it writes. A singleton's entry goes with those in
    // the rows' order.
    const bool shares = gather_by_share(plan);
    const int targets = shares ? gs->targets.count : 0;
    const bool entry = gs->captures.count || (targets && gather_placed_count(gs));
    if (entry) {
        line(g, o, "struct %s purr_ge;", gather_entry(plan, index));
        line(g, o, "memset(&purr_ge, 0, sizeof purr_ge);");
        for (int k = 0; k < gs->captures.count; k++) {
            line(g, o, "purr_ge.c%d = %s;", k, gs->captures.items[k].named->hoisted);
            if (gs->captures.items[k].owner) line(g, o, "purr_ge.o%d = %s_entity;", k, gs->captures.items[k].named->hoisted);
        }
    }
    for (int k = 0; k < targets; k++) {
        const gather_target *t = &gs->targets.items[k];
        char at[32]; // An entity it writes: its place is the entry's. One it only reads: the row's, for its share
        snprintf(at, sizeof at, t->read ? "purr_gr%d" : "purr_ge.l%d", k);
        indent(g, o);
        sb_printf(o, "%s%s = purr_entity_location(&purr_w->entities, ", t->read ? "const purr_location " : "", at);
        if (t->capture >= 0) sb_put(o, gs->captures.items[t->capture].named->hoisted);
        else gen_expr(g, o, t->write->args.items[0]);
        sb_put(o, ");\n");
        if (k == 0) line(g, o, "uint32_t purr_gto = purr_gather_share(%s, %du);", at, gather_shift(g));
        else line(g, o, "purr_gto = purr_gather_share_with(purr_gto, purr_gather_share(%s, %du));", at, gather_shift(g));
    }
    sb to = {0};
    if (shares) sb_printf(&to, ", %s", targets ? "purr_gto" : "PURR_GATHER_ORDERED");
    if (entry) {
        line(g, o, "purr_gather_push%s(purr_log, %uu, &purr_ge, (uint32_t)sizeof purr_ge%s);", shares ? "_to" : "", gather_tag(plan, index),
             to.data ? to.data : "");
    } else {
        line(g, o, "purr_gather_push%s(purr_log, %uu, NULL, 0u%s);", shares ? "_to" : "", gather_tag(plan, index), to.data ? to.data : "");
    }
    g->indent--;
    line(g, o, "} else {");
    g->indent++;
    if (!lazy) gen_gather_run(g, gs);
    else if (!gs->run.count) gen_gather_written(g, gs->from);
    for (int k = 0; lazy && k < gs->run.count; k++) gen_gather_written(g, gs->run.items[k]);
    g->indent--;
    line(g, o, "}");
    g->indent--;
    line(g, o, "}");
}

// A statement's case in purr_replay_<System>: the values its row logged under their names, and the statement
static void gen_gather_case(gen *g, const gather_plan *plan, const int i)
{
    sb *o = &g->c;
    const gather_stmt *gs = &plan->stmts.items[i];
    line(g, o, "case %uu: {", gather_tag(plan, i));
    g->indent++;
    const int targets = gather_by_share(plan) ? gs->targets.count : 0;
    if (gs->captures.count || (targets && gather_placed_count(gs))) {
        line(g, o, "struct %s purr_ge;", gather_entry(plan, i));
        line(g, o, "memcpy(&purr_ge, purr_gv, sizeof purr_ge);");
        for (int k = 0; k < gs->captures.count; k++) {
            const char *name = gs->captures.items[k].named->hoisted;
            line(g, o, "const %s %s = purr_ge.c%d;", c_type(gs->captures.items[k].value->type), name, k);
            if (!gs->captures.items[k].owner) continue;
            // (A component the row had is the match's, a system's parameter or a row of its query: gather_owned)
            line(g, o, "const purr_entity %s_entity = purr_ge.o%d;", name, k);
            line(g, o, "const purr_world *const %s_world = purr_w;", name);
            line(g, o, "(void)%s_entity; (void)%s_world;", name, name);
        }
        // Where its row found each entity it writes: the writes go there (gather_place)
        for (int k = 0; k < targets; k++) {
            if (!gs->targets.items[k].read) line(g, o, "const purr_location purr_gl%d = purr_ge.l%d; (void)purr_gl%d;", k, k, k);
        }
    }
    const bool placed = g->gather_placed;
    g->gather_placed = targets > 0;
    gen_gather_run(g, gs);
    g->gather_placed = placed;
    g->indent--;
    line(g, o, "} break;");
}

// The cases of the log's run: a row's end, the system's own statements and those of the functions it writes
// through its World in
static void gen_gather_cases(gen *g, const gather_plan *plan, const char *row_end)
{
    sb *o = &g->c;
    line(g, o, "case 0u: {%s } break; // A row's end", row_end);
    for (int i = 0; i < plan->stmts.count; i++) gen_gather_case(g, plan, i);
    for (int k = 0; k < plan->through.count; k++) {
        const gather_plan *p = plan->through.items[k];
        if (p->stmts.count) line(g, o, "// %s", routine_cname(p->sys));
        for (int i = 0; i < p->stmts.count; i++) gen_gather_case(g, p, i);
    }
    line(g, o, "default: break;");
}

// (One entry: a statement, or each statement of a run, less what its row worked out for it)
static uint64_t gather_logged_cost(const gather_stmt *gs)
{
    uint64_t cost = gs->run.count ? 0u : step_cost(gs->from);
    for (int i = 0; i < gs->run.count; i++) cost += step_cost(gs->run.items[i]);
    const uint64_t taken = gather_taken_cost(gs);
    return cost > taken ? cost - taken : 1u;
}

// What an entry of the system's log is reckoned to cost, as the work of its rows is (step_cost): the statements
// it logs, each counted once. What purr_gather_shared goes by.
static uint32_t gather_entry_cost(const gather_plan *plan)
{
    uint64_t cost = 0;
    int count = plan->stmts.count;
    for (int i = 0; i < plan->stmts.count; i++) cost += gather_logged_cost(&plan->stmts.items[i]);
    for (int k = 0; k < plan->through.count; k++) {
        const gather_plan *p = plan->through.items[k];
        for (int i = 0; i < p->stmts.count; i++) cost += gather_logged_cost(&p->stmts.items[i]);
        count += p->stmts.count;
    }
    cost = count ? cost / (uint64_t)count : 1u;
    return cost < 1u ? 1u : cost > 1000000u ? 1000000u : (uint32_t)cost;
}

// In purr_replay_<System>: the logs of the system's tasks in order, each entry's statement run with the values
// its row logged, and a row's end where the system's code would have let go of what it made. The statements are
// the system's own and those of the functions it writes through its World in.
static void gen_gather_replay(gen *g, const gather_plan *plan, const char *row_end)
{
    sb *o = &g->c;
    if (gather_by_share(plan)) {
        // One share's entries (purr_gto), or each log's in turn (PURR_GATHER_ALL: its shares', then those in the
        // order pushed, then its singletons'). Text an entry with targets made goes at its end, where no row's
        // end comes: such an entry takes plain values from its row, and nothing that another entry made.
        line(g, o, "for (uint32_t purr_gt = 0; purr_gt < purr_gn; purr_gt++) {");
        g->indent++;
        line(g, o, "purr_gather_walk purr_gk = purr_gather_begin(&purr_gs[purr_gt], purr_gto);");
        line(g, o, "for (const uint8_t *purr_gat; (purr_gat = purr_gather_next(&purr_gk));) {");
        g->indent++;
        line(g, o, "uint32_t purr_gtag;");
        line(g, o, "memcpy(&purr_gtag, purr_gat, sizeof purr_gtag);");
        line(g, o, "const uint8_t *const purr_gv = purr_gat + 8u;");
        line(g, o, "(void)purr_gv;");
        line(g, o, "switch (purr_gtag) {");
        gen_gather_cases(g, plan, row_end);
        line(g, o, "}");
        // (Only where the system's code makes text at all, which is where its rows let go of it too: the log
        // of one that makes none, run on one thread, is then the loop it was before the shares, and no more)
        if (g->prog->uses_text && touches_text(plan->sys)) line(g, o, "if (!purr_gk.ordered) purr_scratch_reset(purr_mark);");
        g->indent--;
        line(g, o, "}");
        g->indent--;
        line(g, o, "}");
        return;
    }
    line(g, o, "uint32_t purr_gn = 0u;");
    line(g, o, "const purr_gather *const purr_gs = purr_gathered(&purr_gn);");
    line(g, o, "for (uint32_t purr_gt = 0; purr_gt < purr_gn; purr_gt++) {");
    g->indent++;
    line(g, o, "for (uint32_t purr_gat = 0; purr_gat < purr_gs[purr_gt].used;) {");
    g->indent++;
    line(g, o, "uint32_t purr_gh[2];");
    line(g, o, "memcpy(purr_gh, purr_gs[purr_gt].bytes + purr_gat, sizeof purr_gh);");
    line(g, o, "const uint8_t *const purr_gv = purr_gs[purr_gt].bytes + purr_gat + 8u;");
    line(g, o, "purr_gat += 8u + ((purr_gh[1] + 7u) & ~7u);");
    line(g, o, "(void)purr_gv;");
    line(g, o, "switch (purr_gh[0]) {");
    gen_gather_cases(g, plan, row_end);
    line(g, o, "}");
    g->indent--;
    line(g, o, "}");
    g->indent--;
    line(g, o, "}");
}

// purr_replay_<System>(purr_w): the system's singletons where they are, and its tasks' logs run in order. Called
// by purr_done_<System>, on one thread, before anything that waits for the system starts. Where the log's run
// can be shared out (gather_by_share) the entries' code is purr_replay_some_<System>, of one share's entries or
// of them all, and purr_replay_<System> asks which it is this tick: the shares at once, each a task of a loop
// the tick's threads take (purr_replay_share_<System>), or every entry in order on this thread.
static void gen_gather_function(gen *g, const decl *sys, const char *row_end)
{
    sb *o = &g->c;
    const gather_plan *plan = system_gather_plan(g->prog, sys);
    const char *name = decl_cname(sys);
    const bool shares = gather_by_share(plan);
    gen_gather_places(g, plan);
    for (int i = 0; i < plan->through.count; i++) gen_gather_places(g, plan->through.items[i]);
    sb_printf(o, "// system " STR_FMT ": what its rows logged for its singletons and its World, in the rows' order\n", STR_ARG(sys->qualified));
    if (shares) {
        sb_printf(o, "static void purr_replay_some_%s(purr_world *purr_w, const purr_gather *const purr_gs, const uint32_t purr_gn,\n"
                     "                                const uint32_t purr_gto)\n{\n", name);
    } else {
        sb_printf(o, "static void purr_replay_%s(purr_world *purr_w)\n{\n", name);
    }
    g->indent = 1;
    names_start(g);
    g->routine = NULL;
    g->code = sys;
    g->has_scene = false;
    for (int i = 0; i < sys->params.count; i++) {
        const param *p = &sys->params.items[i];
        if (p->type.kind != TY_SINGLETON || (p->mode != PARAM_READ && p->mode != PARAM_MUT) || p->type.decl->is_local) continue;
        line(g, o, "%s%s *restrict %s = &purr_w->%s;", p->mode == PARAM_MUT ? "" : "const ", c_type(p->type), local_cname(g, p->name),
             singleton_place(g, sys, p));
        line(g, o, "(void)%s;", local_cname(g, p->name));
    }
    {
        sb path = {0};
        sb_printf(&path, "purr_causal_entity(UINT64_C(%llu), (purr_entity){0})", (unsigned long long)causal_code(sys));
        gen_causal_local(g, sys, path.data);
    }
    if (g->prog->uses_text) line(g, o, "const uint64_t purr_mark = purr_scratch_mark(); (void)purr_mark;");
    // A write through the World looks first for the code's own `mut` binding of the entity's component
    // (gen_world_edit): the system has none of a component it writes so (gather_world_rules)
    if (plan->world) {
        line(g, o, "const purr_component_binding *const purr_bindings = NULL;");
        line(g, o, "(void)purr_bindings;");
    }
    // Builds that check whose heaps a system changes (PURR_HEAP_CHECKS): the log's are the system's
    if (g->prog->uses_heap && sys->writes_text) {
        sb ids = {0};
        bool done[PURR_HEAP_IDS] = {false};
        int allowed = 0;
        for (int k = 0; k < sys->heap_owners.count; k++) {
            const decl *owner = sys->heap_owners.items[k];
            const uint32_t id = owner ? owner->heap_id : 0u;
            if (done[id]) continue;
            done[id] = true;
            sb_printf(&ids, "%s%u", allowed++ ? ", " : "", id);
        }
        sb who = {0};
        gen_c_literal(&who, diagnostic_name(g, tool_name(sys), "system", sys->index), false);
        sb_put(o, "#ifdef PURR_HEAP_CHECKS\n");
        line(g, o, "static const uint16_t purr_replay_allowed[] = {%s};", ids.data ? ids.data : "0");
        line(g, o, "purr_heaps_allow(&purr_w->heap, purr_replay_allowed, %d, %s);", allowed, who.data);
        sb_put(o, "#endif\n");
    }
    gen_grid_caches(g);
    gen_gather_replay(g, plan, row_end);
    close_list_caches(g);
    if (g->prog->uses_heap && sys->writes_text) {
        sb_put(o, "#ifdef PURR_HEAP_CHECKS\n");
        line(g, o, "purr_heaps_allow(NULL, NULL, 0, NULL);");
        sb_put(o, "#endif\n");
    }
    g->indent = 0;
    sb_put(o, "}\n\n");
    line_reset(g);
    g->code = NULL;
    if (!shares) return;
    sb_printf(o, "static void purr_replay_share_%s(void *purr_context, const uint32_t purr_task)\n{\n"
                 "    const purr_gather_run *const purr_run = purr_context;\n"
                 "    purr_replay_some_%s(purr_run->world, purr_run->logs, purr_run->tasks, purr_run->share[purr_task]);\n}\n\n",
              name, name);
    sb_printf(o, "static void purr_replay_%s(purr_world *purr_w)\n{\n"
                 "    purr_gather_run purr_run;\n"
                 "    purr_run.world = purr_w;\n"
                 "    purr_run.logs = purr_gathered(&purr_run.tasks);\n"
                 "    if (purr_gather_shared(&purr_run, %uu)) purr_parallel_for(purr_run.count, purr_replay_share_%s, &purr_run, purr_run.cost);\n"
                 "    else purr_replay_some_%s(purr_w, purr_run.logs, purr_run.tasks, PURR_GATHER_ALL);\n}\n\n",
              name, gather_entry_cost(plan), name, name);
}
