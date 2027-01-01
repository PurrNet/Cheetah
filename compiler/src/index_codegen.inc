// ---------------------------------------------------------------------------
// Indexed loops: the code
//
// A loop whose guard bounds a few numbers of each row (stmt.index) visits only
// the rows an index (purr/index.h) gives for the bounds, in the loop's own
// order, with its body, guard and all, run for each as the plain loop runs it.
// The index gives every row that can pass and maybe more, never fewer, so
// what the loop does is what the plain loop does, to the bit.
//
// An index is kept where it can be known to still hold, at a place of its
// own (a site, purr_ix_site), and checked each time the loop starts against
// what it was made from (its facts, a run of numbers):
// - A world's query: each admitted table's chunks, each chunk's rows and the
//   pages its index read (the entity column, the presence bytes the query's
//   filters read, the lanes holding the keys). The site holds a reference to
//   each page, so whoever writes one copies it first (purr/page.h): a page
//   that's the same page holds the same bytes. In the world's own cache
//   (purr_index_cache), never copied, hashed or packed.
// - A list in a singleton a system or a view reads: the list and its count,
//   during one run of the tick (or frame), when nothing that can change it runs
//   (the scheduler's promise: the code only reads it).
// - A view's rows (gen_query_fill): the rows themselves, made once a view's
//   run, counted (purr_ix_made).
// - A list in a local the code never writes after declaring it (indexing.c,
//   loop_index.list_local): the declaration's run (a stamp) and the list.
// Anything else gets an index of its own at each run of the loop. Every loop
// the analysis plans goes through an index: gen_stmt checks (ix_check).
//
// Many threads may run one per-entity system at once: an index is checked and
// built under its site's lock, once, and searched outside it, which purr/index.h
// allows. A search running when the facts say a site's index no longer holds
// leaves it be and builds one of its own.

#define IX_LEAST 32 // Rows below which a loop goes through them all: an index costs more than it saves
#define IX_MOST 6   // A search of a world's query that finds more than one row in this many goes through them all too
#define IX_ORDERED 4 // Kinds of entity in a query up to which its index knows whether its rows are in the entities' order

// The loops with an index in code: whether there's any, and the locals whose lists are kept (ix_locals).
static bool ix_stmt_any(gen *g, const stmt *s);
static bool ix_expr_any(gen *g, const expr *e)
{
    if (!e) return false;
    bool any = ix_expr_any(g, e->object);
    any |= ix_expr_any(g, e->lhs);
    any |= ix_expr_any(g, e->rhs);
    any |= ix_expr_any(g, e->cond);
    for (int i = 0; i < e->args.count; i++) any |= ix_expr_any(g, e->args.items[i]);
    any |= ix_stmt_any(g, e->block);
    return any;
}

static bool ix_stmt_any(gen *g, const stmt *s)
{
    if (!s) return false;
    bool any = false;
    if ((s->kind == S_FOREACH || s->kind == S_PARALLEL) && s->index) {
        any = true;
        if (s->index->list_local) vec_push(g->ix_locals, s->index->list_local);
    }
    any |= ix_expr_any(g, s->cond);
    any |= ix_expr_any(g, s->value);
    any |= ix_stmt_any(g, s->init);
    any |= ix_stmt_any(g, s->step);
    any |= ix_stmt_any(g, s->then_stmt);
    any |= ix_stmt_any(g, s->else_stmt);
    for (int i = 0; i < s->stmts.count; i++) any |= ix_stmt_any(g, s->stmts.items[i]);
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].body.count; k++) any |= ix_stmt_any(g, s->cases.items[i].body.items[k]);
    }
    return any;
}

static int ix_stmt_count(const stmt *s);
static int ix_expr_count(const expr *e)
{
    if (!e) return 0;
    int n = ix_expr_count(e->object) + ix_expr_count(e->lhs) + ix_expr_count(e->rhs) + ix_expr_count(e->cond);
    for (int i = 0; i < e->args.count; i++) n += ix_expr_count(e->args.items[i]);
    n += ix_stmt_count(e->block);
    return n;
}
static int ix_stmt_count(const stmt *s)
{
    if (!s) return 0;
    int n = ((s->kind == S_FOREACH || s->kind == S_PARALLEL) && s->index) ? 1 : 0;
    n += ix_expr_count(s->cond) + ix_expr_count(s->value);
    n += ix_stmt_count(s->init) + ix_stmt_count(s->step) + ix_stmt_count(s->then_stmt) + ix_stmt_count(s->else_stmt);
    for (int i = 0; i < s->stmts.count; i++) n += ix_stmt_count(s->stmts.items[i]);
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].body.count; k++) n += ix_stmt_count(s->cases.items[i].body.items[k]);
    }
    return n;
}

// Whether an indexed query's loop body reads the row variable whole or its `.entity` field.
static bool ix_reads_entity_stmt(const stmt *s, const str row_name, const str ent_name);
static bool ix_reads_entity_expr(const expr *e, const str row_name, const str ent_name)
{
    if (!e) return false;
    if (e->kind == E_MEMBER && e->object && e->object->kind == E_NAME && str_eq(e->object->name, row_name)) {
        return str_eq(e->member, ent_name);
    }
    if (e->kind == E_NAME && str_eq(e->name, row_name)) return true; // Whole row used (passed/copied)
    if (ix_reads_entity_expr(e->object, row_name, ent_name)) return true;
    if (ix_reads_entity_expr(e->lhs, row_name, ent_name)) return true;
    if (ix_reads_entity_expr(e->rhs, row_name, ent_name)) return true;
    if (ix_reads_entity_expr(e->cond, row_name, ent_name)) return true;
    if (ix_reads_entity_expr(e->lambda_body, row_name, ent_name)) return true;
    for (int i = 0; i < e->args.count; i++) if (ix_reads_entity_expr(e->args.items[i], row_name, ent_name)) return true;
    for (int i = 0; i < e->inits.count; i++) if (ix_reads_entity_expr(e->inits.items[i].value, row_name, ent_name)) return true;
    return ix_reads_entity_stmt(e->block, row_name, ent_name);
}
static bool ix_reads_entity_stmt(const stmt *s, const str row_name, const str ent_name)
{
    if (!s) return false;
    if (ix_reads_entity_expr(s->cond, row_name, ent_name) || ix_reads_entity_expr(s->value, row_name, ent_name)) return true;
    if (ix_reads_entity_expr(s->target, row_name, ent_name) || ix_reads_entity_expr(s->property_set, row_name, ent_name)) return true;
    if (ix_reads_entity_stmt(s->init, row_name, ent_name) || ix_reads_entity_stmt(s->step, row_name, ent_name)) return true;
    if (ix_reads_entity_stmt(s->then_stmt, row_name, ent_name) || ix_reads_entity_stmt(s->else_stmt, row_name, ent_name)) return true;
    for (int i = 0; i < s->stmts.count; i++) if (ix_reads_entity_stmt(s->stmts.items[i], row_name, ent_name)) return true;
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].body.count; k++) {
            if (ix_reads_entity_stmt(s->cases.items[i].body.items[k], row_name, ent_name)) return true;
        }
    }
    return false;
}

// Whether the game has a loop that goes through an index: its worlds then have a cache of them.
static bool ix_program(gen *g)
{
    if (g->opts->no_loop_indexes) return false;
    bool any = kept_any(g);
    for (int i = 0; i < g->prog->decls.count; i++) {
        const decl *d = g->prog->decls.items[i];
        if (d->kind == DECL_SYSTEM || d->kind == DECL_FUNCTION) any |= ix_stmt_any(g, d->body);
        for (int k = 0; k < d->methods.count; k++) any |= ix_stmt_any(g, d->methods.items[k]->body);
    }
    return any;
}

// After a loop is written: one the analysis planned an index for went through it. Anything else is purrc's bug,
// which a game would see as its loop looking at every row: refused instead.
static void ix_check(gen *g, const stmt *s)
{
    if (!g->ix_any || !s->index || (s->kind != S_FOREACH && s->kind != S_PARALLEL)) return;
    for (int i = g->ix_used.count - 1; i >= 0; i--) {
        if (g->ix_used.items[i] == s) return;
    }
    diag_error_purr(s->at, "internal error in purrc: this loop's index wasn't generated. Report this bug");
}

// The loop's place in its world's cache, for the code being generated (a borrowed query's for its source).
static int ix_site(gen *g, const stmt *s)
{
    for (int i = 0; i < g->ix_loops.count; i++) {
        if (g->ix_loops.items[i] == s && g->ix_variants.items[i] == (const void *)g->borrow) return i;
    }
    vec_push(g->ix_loops, s);
    vec_push(g->ix_variants, (const void *)g->borrow);
    vec_push(g->ix_shared, NULL);
    return g->ix_loops.count - 1;
}

// The same for a loop whose index is of the tick's start: one site for every loop, in whatever code, that makes
// the same index (`plan`, all an index is made from), so it's built at most once a tick for all of them.
static int ix_site_shared(gen *g, const stmt *s, const char *plan)
{
    for (int i = 0; i < g->ix_shared.count; i++) {
        if (g->ix_shared.items[i] && strcmp(g->ix_shared.items[i], plan) == 0) return i;
    }
    vec_push(g->ix_loops, s);
    vec_push(g->ix_variants, (const void *)g->borrow);
    vec_push(g->ix_shared, plan);
    return g->ix_loops.count - 1;
}

// Whether the code being generated is a system's own, for one run of it a tick: what its loops read can't change
// while it runs, as only it could, and it doesn't (indexing.c), so an index found to hold holds till it's done.
static bool ix_fast(const gen *g)
{
    const decl *code = g->code;
    return code && code->kind == DECL_SYSTEM && !code->is_handler && !code->is_view && !code->is_filter && !code->is_local && !g->borrow
        && !g->routine && !g->frame && !g->task && !g->par_loop;
}

// What the generated code needs of every cached index, once (after the columns: they read tables).
static void gen_index_helpers(gen *g)
{
    if (!g->ix_any) return;
    sb *o = &g->c;
    sb_printf(o, "// Indexed loops: where an index is kept, and what it was made from\n"
                 "#define PURR_INDEX_CACHE_ABI %du\n#define PURR_IX_LEAST %du\n#define PURR_IX_MOST %du\n", kept_any(g) ? 8 : 7, IX_LEAST, IX_MOST);
    if (kept_any(g)) gen_kept_types(g);
    sb_put(o,
        "typedef struct purr_ix_site {\n"
        "    uint32_t lock;      // Checking and building (purr_index_lock)\n"
        "    uint32_t readers;   // Searches of `ix` running now\n"
        "    uint32_t ready;     // `ix` is of what `fact` says\n"
        "    uint32_t facts, fact_room, holds, hold_room;\n"
        "    uint32_t most;      // Searches in a row that found most of the rows (purr_ix_most)\n"
        "    uint32_t pass;      // Runs of the loop still to go through every row without searching\n"
        "    uint32_t portable;  // Its facts are pages and their rows alone: it's right for any world that has them, so a\n"
        "                        // copy of the world takes it (purr_ix_site_share). A list's has its cache's run among them\n"
        "    uint32_t ordered;   // Its rows, kind by kind, are in the entities' order (gen_ix_ordered)\n"
        "    uint64_t plan;      // What the code that made it reads, which a reload can change\n"
        "    uint64_t valid;     // A system's own loop's: the tick's run (epoch/phase) its index was found to hold in\n"
        "    uint64_t *fact;     // What it was made from: numbers, and pages as numbers, in the order they're checked\n"
        "    purr_page **held;   // The pages among them, each with a reference of the site's (NULL: none taken)\n"
        "    purr_index *ix;     // The site's, or one it holds with the sites it was copied from and to (purr_index_shared):\n"
        "                        // such a one is only searched, and a site that needs another makes its own\n"
        "    purr_index *spare;  // Unshared buffer retained across purr_ix_site_share for zero-malloc COW thaw\n"
        "    // A site whose index follows its tables (purr_ix_follow): the facts and pages its walk writes, which\n"
        "    // become the site's when the walk ends, the site's then kept for the next\n"
        "    uint64_t *fact_next;\n"
        "    purr_page **held_next;\n"
        "    uint32_t fact_next_room, hold_next_room;\n");
    if (kept_any(g)) sb_put(o,
        "    purr_kept *kept;      // A cached function's own: the result it gave last, read with no lock\n"
        "    purr_kept *kept_gone; // ...the ones it replaced since the world last ran, which code may be reading\n"
        "    uint32_t kept_made;   // ...and how many it kept since\n");
    sb_put(o,
        "} purr_ix_site;\n"
        "struct purr_index_cache {\n"
        "    uint32_t abi, sites;\n"
        "    uint64_t epoch; // The tick's run (a world's) or the frame (the local state's) whose lists a site holds for\n"
        "    purr_ix_site *site;\n"
        "    uint32_t holders; // Its world, and each copy of the world that has yet to take its sites\n"
        "    // A copied world's: the cache of the world it was copied from, whose sites it takes when it next runs\n"
        "    // (purr_index_cache_prepare). A world kept and never run takes none, and costs its source nothing\n"
        "    struct purr_index_cache *from;\n"
        "};\n"
        "#ifdef PURR_INDEX_STATS\n"
        "// For tests (a build that says PURR_INDEX_STATS): loops' starts that found their site's index as it was, that\n"
        "// took in the table chunks that changed, and that made it whole; the table chunks taken in; the sites a\n"
        "// copied world took from its source; the rows looked at in the chunks taken in (and in whole ones); and\n"
        "// the indexes copied for a site whose rows changed while others held its index\n"
        "uint64_t purr_index_stats[7];\n"
        "#define PURR_IX_STAT(i, n) __atomic_add_fetch(&purr_index_stats[i], (uint64_t)(n), __ATOMIC_RELAXED)\n"
        "#else\n"
        "#define PURR_IX_STAT(i, n) ((void)0)\n"
        "#endif\n"
        "static uint32_t purr_index_sites(void);\n"
        "// A loop's site of its own, outside the worlds (a view's rows, a local's list): purr_loop_indexes_free lets go\n"
        "static struct purr_ix_site *purr_ix_static(uint32_t id) __attribute__((unused));\n"
        "static uint64_t purr_ix_made __attribute__((unused)); // Rows made for views, counted: an index of a view's rows holds while they're the last\n"
        "static uint64_t purr_ix_calls; // Declarations of locals whose list a loop's index is kept for, counted (purr_ix_call)\n\n");
    sb_put(o,
        "PURR_HELPER double purr_ix_min(const double a, const double b)\n{\n"
        "    return a != a || b != b ? __builtin_nan(\"\") : a < b ? a : b;\n}\n\n"
        "PURR_HELPER double purr_ix_max(const double a, const double b)\n{\n"
        "    return a != a || b != b ? __builtin_nan(\"\") : a > b ? a : b;\n}\n\n"
        "PURR_HELPER void purr_ix_let_go(purr_page **pages, const uint32_t from, const uint32_t to)\n{\n"
        "    for (uint32_t i = from; i < to; i++) if (pages[i]) purr_page_release(pages[i], 1u);\n}\n\n"
        "PURR_HELPER void purr_ix_site_free(purr_ix_site *s)\n{\n");
    if (kept_any(g)) sb_put(o, "    purr_kept_release(s->kept);\n    purr_kept_let_go(&s->kept_gone);\n");
    sb_put(o,
        "    purr_ix_let_go(s->held, 0u, s->holds);\n"
        "    free(s->held);\n    free(s->fact);\n    free(s->held_next);\n    free(s->fact_next);\n"
        "    purr_index_free(s->ix);\n    purr_index_free(s->spare);\n    memset(s, 0, sizeof *s);\n}\n\n"
        "// A world lets go of its cache, or a copy of the cache it was to take sites from: freed with its last holder\n"
        "PURR_HELPER void purr_index_cache_free(struct purr_index_cache *c)\n{\n"
        "    // (One of another build of purrc, met after a reload, is laid out some other way: left where it is)\n"
        "    while (c && c->abi == PURR_INDEX_CACHE_ABI && __atomic_sub_fetch(&c->holders, 1u, __ATOMIC_ACQ_REL) == 0u) {\n"
        "        struct purr_index_cache *const from = c->from;\n"
        "        for (uint32_t i = 0; i < c->sites; i++) purr_ix_site_free(&c->site[i]);\n"
        "        free(c->site);\n        free(c);\n        c = from;\n    }\n}\n\n"
        "PURR_HELPER struct purr_index_cache *purr_index_cache_make(void)\n{\n"
        "    struct purr_index_cache *c = purr_alloc_zeroed(1u, sizeof *c);\n"
        "    c->abi = PURR_INDEX_CACHE_ABI;\n    c->sites = purr_index_sites();\n    c->holders = 1u;\n"
        "    c->site = purr_alloc_zeroed(c->sites ? c->sites : 1u, sizeof *c->site);\n"
        "    return c;\n}\n\n");
    sb_put(o,
        "// A copy of a world (purr_world_copy): its cache is to take the sites of the world it was copied from, when\n"
        "// it next runs. A source that was itself copied and hasn't run since passes on the cache it was to take from\n"
        "PURR_HELPER void purr_index_cache_share(struct purr_index_cache **slot, struct purr_index_cache *from)\n{\n"
        "    struct purr_index_cache *to = *slot;\n"
        "    if (to && to->abi != PURR_INDEX_CACHE_ABI) return; // Another build's: purr_index_cache_prepare's to let go\n"
        "    if (from && from->abi != PURR_INDEX_CACHE_ABI) from = NULL;\n"
        "    if (from && from->from) from = from->from;\n"
        "    if (from == to) from = NULL; // Copied back from its own copy: what it has is the source's\n"
        "    if (!to && !from) return;\n"
        "    if (!to) *slot = to = purr_index_cache_make();\n"
        "    if (to->from == from) return;\n"
        "    if (from) __atomic_add_fetch(&from->holders, 1u, __ATOMIC_ACQ_REL);\n"
        "    purr_index_cache_free(to->from);\n"
        "    to->from = from;\n}\n\n");
    sb_put(o,
        "// A copy's site takes its source's: what it was made from, a reference to each page, and the index itself,\n"
        "// which both then hold and neither changes. Under the source's lock, as its world may be running; the copy's\n"
        "// isn't. A site the source can't give (not made, a list's, a page that can take no more references) leaves\n"
        "// the copy's as it was: its own, of its own facts\n"
        "PURR_HELPER void purr_ix_site_share(purr_ix_site *to, purr_ix_site *from)\n{\n"
        "    purr_index_lock(&from->lock);\n");
    if (kept_any(g)) sb_put(o,
        "    if (from->kept && from->kept != to->kept) {\n"
        "        __atomic_add_fetch(&from->kept->refs, 1u, __ATOMIC_RELAXED);\n"
        "        purr_kept_release(to->kept);\n        to->kept = from->kept;\n    }\n");
    sb_put(o,
        "    bool can = from->ready && from->portable && from->ix;\n"
        "    bool changed_holds = false;\n"
        "    if (can) {\n"
        "        const uint32_t fh = from->holds, th = to->holds;\n"
        "        uint32_t retained = 0u;\n"
        "        changed_holds = fh != th;\n"
        "        for (uint32_t i = 0; i < fh; i++) {\n"
        "            purr_page *const fp = from->held[i];\n"
        "            if (!fp) { can = false; break; }\n"
        "            if (i < th && to->held[i] == fp) continue;\n"
        "            changed_holds = true;\n"
        "            if (!purr_page_try_retain(fp)) { can = false; break; }\n"
        "            retained = i + 1u;\n"
        "        }\n"
        "        if (can && changed_holds) {\n"
        "            for (uint32_t i = 0; i < th; i++) {\n"
        "                if (to->held[i] && (i >= fh || to->held[i] != from->held[i])) purr_page_release(to->held[i], 1u);\n"
        "            }\n"
        "        } else if (!can) {\n"
        "            for (uint32_t i = 0; i < retained; i++) {\n"
        "                if (i < th && to->held[i] == from->held[i]) continue;\n"
        "                purr_page_release(from->held[i], 1u);\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "    if (can) {\n"
        "        if (to->ix != from->ix) {\n"
        "            if (to->ix) {\n"
        "                if (!to->spare && !purr_index_shared(to->ix)) to->spare = to->ix;\n"
        "                else purr_index_free(to->ix);\n"
        "            }\n"
        "            to->ix = from->ix;\n            purr_index_share(to->ix);\n"
        "        }\n"
        "        if (from->facts > to->fact_room) {\n"
        "            to->fact = purr_realloc(to->fact, (size_t)to->fact_room * sizeof *to->fact, (size_t)from->facts * sizeof *to->fact);\n"
        "            to->fact_room = from->facts;\n        }\n"
        "        if (from->holds > to->hold_room) {\n"
        "            to->held = purr_realloc(to->held, (size_t)to->hold_room * sizeof *to->held, (size_t)from->holds * sizeof *to->held);\n"
        "            to->hold_room = from->holds;\n        }\n"
        "        if (from->facts) memcpy(to->fact, from->fact, (size_t)from->facts * sizeof *to->fact);\n"
        "        if (from->holds && changed_holds) memcpy(to->held, from->held, (size_t)from->holds * sizeof *to->held);\n"
        "        to->facts = from->facts;\n        to->holds = from->holds;\n"
        "        to->plan = from->plan;\n        to->portable = 1u;\n        to->ordered = from->ordered;\n"
        "        to->ready = 1u;\n"
        "        to->most = __atomic_load_n(&from->most, __ATOMIC_RELAXED);\n"
        "        to->pass = __atomic_load_n(&from->pass, __ATOMIC_RELAXED);\n"
        "        __atomic_store_n(&to->valid, 0u, __ATOMIC_RELEASE);\n"
        "        PURR_IX_STAT(4, 1);\n    }\n"
        "    purr_index_unlock(&from->lock);\n}\n\n");
    sb_put(o,
        "// Serial, before code runs: a cache for this build's sites, and the next run of the tick or frame\n"
        "PURR_HELPER void purr_index_cache_prepare(struct purr_index_cache **slot)\n{\n"
        "    const uint32_t sites = purr_index_sites();\n"
        "    struct purr_index_cache *c = *slot;\n"
        "    if (c && (c->abi != PURR_INDEX_CACHE_ABI || c->sites != sites)) {\n"
        "        purr_index_cache_free(c);\n        c = NULL;\n    }\n"
        "    if (!c) *slot = c = purr_index_cache_make();\n"
        "    if (c->from) { // The world was copied since it last ran: its source's sites, while they're this build's\n"
        "        struct purr_index_cache *const from = c->from;\n"
        "        c->from = NULL;\n"
        "        if (from->abi == PURR_INDEX_CACHE_ABI && from->sites == sites) {\n"
        "            for (uint32_t i = 0; i < sites; i++) purr_ix_site_share(&c->site[i], &from->site[i]);\n        }\n"
        "        purr_index_cache_free(from);\n    }\n");
    if (kept_any(g)) sb_put(o,
        "    for (uint32_t i = 0; i < sites; i++) { // No code of this world's is reading a result\n"
        "        if (c->site[i].kept_gone) purr_kept_let_go(&c->site[i].kept_gone);\n"
        "        c->site[i].kept_made = 0u;\n    }\n");
    sb_put(o,
        "    c->epoch++;\n}\n\n"
        "// A local's declaration's run: a number no other has\n"
        "PURR_HELPER uint64_t purr_ix_call(void)\n{\n"
        "    return __atomic_add_fetch(&purr_ix_calls, 1u, __ATOMIC_RELAXED);\n}\n\n"
        "PURR_HELPER purr_ix_site *purr_ix_site_at(struct purr_index_cache *c, const uint32_t id)\n{\n"
        "    return c && c->abi == PURR_INDEX_CACHE_ABI && id < c->sites ? &c->site[id] : NULL;\n}\n\n");
    sb_put(o,
        "// Checking a site's facts, under its lock: they're compared as they come, and from the first that differs\n"
        "// they're taken anew, its pages held\n"
        "typedef struct purr_ix_walk {\n    purr_ix_site *s;\n    uint32_t at, held;\n    bool same, full;\n} purr_ix_walk;\n\n"
        "PURR_HELPER purr_ix_walk purr_ix_walk_begin(purr_ix_site *s, const uint64_t plan, const bool portable)\n{\n"
        "    if (s->plan != plan) {\n"
        "        purr_ix_let_go(s->held, 0u, s->holds);\n"
        "        s->holds = s->facts = s->ready = s->ordered = 0u;\n        s->plan = plan;\n"
        "        __atomic_store_n(&s->valid, 0u, __ATOMIC_RELEASE);\n    }\n"
        "    s->portable = portable;\n"
        "    return (purr_ix_walk){s, 0u, 0u, true, false};\n}\n\n"
        "PURR_HELPER void purr_ix_differ(purr_ix_walk *w)\n{\n"
        "    purr_ix_site *s = w->s;\n"
        "    w->same = false;\n"
        "    purr_ix_let_go(s->held, w->held, s->holds);\n"
        "    s->holds = w->held;\n    s->facts = w->at;\n}\n\n"
        "PURR_HELPER void purr_ix_fact(purr_ix_walk *w, const uint64_t v)\n{\n"
        "    purr_ix_site *s = w->s;\n"
        "    if (s->facts == s->fact_room) {\n"
        "        const uint32_t room = s->fact_room ? s->fact_room * 2u : 16u;\n"
        "        if (room <= s->fact_room) purr_out_of_memory();\n"
        "        s->fact = purr_realloc(s->fact, (size_t)s->fact_room * sizeof *s->fact, (size_t)room * sizeof *s->fact);\n"
        "        s->fact_room = room;\n    }\n"
        "    s->fact[s->facts++] = v;\n    w->at++;\n}\n\n"
        "PURR_HELPER void purr_ix_num(purr_ix_walk *w, const uint64_t v)\n{\n"
        "    if (w->same) {\n"
        "        if (w->at < w->s->facts && w->s->fact[w->at] == v) {\n            w->at++;\n            return;\n        }\n"
        "        purr_ix_differ(w);\n    }\n"
        "    purr_ix_fact(w, v);\n}\n\n"
        "PURR_HELPER void purr_ix_page(purr_ix_walk *w, purr_page *p)\n{\n"
        "    purr_ix_site *s = w->s;\n"
        "    const uint64_t v = (uint64_t)(uintptr_t)p;\n"
        "    if (w->same) {\n"
        "        if (w->at < s->facts && s->fact[w->at] == v && w->held < s->holds) {\n"
        "            w->at++;\n            w->held++;\n            return;\n        }\n"
        "        purr_ix_differ(w);\n    }\n"
        "    purr_ix_fact(w, v);\n"
        "    if (s->holds == s->hold_room) {\n"
        "        const uint32_t room = s->hold_room ? s->hold_room * 2u : 16u;\n"
        "        if (room <= s->hold_room) purr_out_of_memory();\n"
        "        s->held = purr_realloc(s->held, (size_t)s->hold_room * sizeof *s->held, (size_t)room * sizeof *s->held);\n"
        "        s->hold_room = room;\n    }\n"
        "    const bool room = purr_page_try_retain(p); // A site never wraps a page's references: it just can't hold this one\n"
        "    w->full |= !room;\n"
        "    s->held[s->holds++] = room ? p : NULL;\n    w->held++;\n}\n\n");
    sb_put(o,
        "// Whether the site's index is of what was walked\n"
        "PURR_HELPER bool purr_ix_walk_end(purr_ix_walk *w)\n{\n"
        "    if (w->same && w->at != w->s->facts) purr_ix_differ(w);\n"
        "    return w->same && w->s->ready;\n}\n\n"
        "// Under the lock (with a site): the index to search, and whether to build it first. The site's, or with\n"
        "// searches of the site's running, or no site, one of the loop's own\n"
        "PURR_HELPER purr_index *purr_ix_take(purr_ix_site *s, purr_ix_walk *w, bool *own, bool *build)\n{\n"
        "    *own = true;\n    *build = true;\n"
        "    if (!s) return purr_index_make();\n"
        "    if (purr_ix_walk_end(w)) {\n        *own = *build = false;\n        PURR_IX_STAT(0, 1);\n        return s->ix;\n    }\n"
        "    PURR_IX_STAT(2, 1);\n"
        "    __atomic_store_n(&s->valid, 0u, __ATOMIC_RELEASE);\n"
        "    if (__atomic_load_n(&s->readers, __ATOMIC_ACQUIRE) == 0u) {\n"
        "        if (s->ix && purr_index_shared(s->ix)) { // Others hold it as it is: the site's own from here\n"
        "            purr_index_free(s->ix);\n            s->ix = NULL;\n        }\n"
        "        if (!s->ix) s->ix = purr_index_make();\n"
        "        s->ready = !w->full;\n        *own = false;\n        return s->ix;\n    }\n"
        "    s->ready = 0u;\n    return purr_index_make();\n}\n\n"
        "// Whether a site's index is to be searched as it is, with no lock: with `fast`, a system's own loop's that\n"
        "// was found to hold in this run of the tick/phase, which nothing can change till the system is done (the tick's\n"
        "// schedule: the system only reads what the index is of). Otherwise its lock is taken, for checking it\n"
        "PURR_HELPER bool purr_ix_hold(purr_ix_site *s, const uint64_t stamp, const bool fast)\n{\n"
        "    if (!s) return false;\n"
        "    if (fast && __atomic_load_n(&s->valid, __ATOMIC_ACQUIRE) == stamp) return true;\n"
        "    purr_index_lock(&s->lock);\n"
        "    if (!fast || __atomic_load_n(&s->valid, __ATOMIC_ACQUIRE) != stamp) return false;\n"
        "    purr_index_unlock(&s->lock);\n    return true;\n}\n\n"
        "// Built: searched outside the lock\n"
        "PURR_HELPER void purr_ix_searching(purr_ix_site *s, const bool own, const uint64_t stamp, const bool fast)\n{\n"
        "    if (!s) return;\n"
        "    if (!own) __atomic_add_fetch(&s->readers, 1u, __ATOMIC_ACQ_REL);\n"
        "    if (fast && !own && s->ready) __atomic_store_n(&s->valid, stamp, __ATOMIC_RELEASE);\n"
        "    purr_index_unlock(&s->lock);\n}\n\n"
        "PURR_HELPER void purr_ix_searched(purr_ix_site *s, purr_index *ix, const bool own, const bool held)\n{\n"
        "    if (held) return;\n"
        "    if (own) purr_index_free(ix);\n"
        "    else __atomic_sub_fetch(&s->readers, 1u, __ATOMIC_ACQ_REL);\n}\n\n"
        "// A search that finds most of a query's rows saves nothing: the loop then goes through every row as the plain\n"
        "// loop does, which is what it would have done to each candidate, and cheaper a row. A site whose searches keep\n"
        "// finding most rows stops searching for a while (1, 3, 7... up to 63 runs of its loop), so an index nothing\n"
        "// is gained from isn't checked or built for each run either. Which way a loop goes changes no result. The\n"
        "// counts are a site's own, read and written by whichever thread runs the loop: any value they hold is fine.\n"
        "PURR_HELPER bool purr_ix_pass(purr_ix_site *s)\n{\n"
        "    if (!s) return false;\n"
        "    const uint32_t left = __atomic_load_n(&s->pass, __ATOMIC_RELAXED);\n"
        "    if (!left) return false;\n"
        "    __atomic_store_n(&s->pass, left - 1u, __ATOMIC_RELAXED);\n"
        "    return true;\n}\n\n"
        "PURR_HELPER bool purr_ix_most(purr_ix_site *s, const uint32_t found, const uint64_t rows)\n{\n"
        "    const bool most = (uint64_t)found * PURR_IX_MOST > rows;\n"
        "    if (!s) return most;\n"
        "    if (!most) { // Written only where it changes: every thread's searches read this site's line\n"
        "        if (__atomic_load_n(&s->most, __ATOMIC_RELAXED)) __atomic_store_n(&s->most, 0u, __ATOMIC_RELAXED);\n"
        "        return false;\n    }\n"
        "    uint32_t n = __atomic_load_n(&s->most, __ATOMIC_RELAXED);\n"
        "    if (n < 6u) n++;\n"
        "    __atomic_store_n(&s->most, n, __ATOMIC_RELAXED);\n"
        "    __atomic_store_n(&s->pass, (1u << n) - 1u, __ATOMIC_RELAXED);\n"
        "    return true;\n}\n\n");
    sb_put(o,
        "// A site whose index follows its tables (a query's, by an exact key). Its facts are, for each table in turn, its\n"
        "// chunks, then for each chunk its rows and the pages the index read of it, as many for every chunk of a table.\n"
        "// A loop's start goes through them once only looking; if any differs it goes through them again, taking in\n"
        "// each chunk that differs: the rows of it that changed, found by comparing the pages the site holds of it\n"
        "// with the table's (purr_ix_differs), are put in the index or dropped from it, and the site holds the new\n"
        "// pages. One never made, and one a page couldn't be held for, are made whole instead, by the same code: every\n"
        "// chunk taken with nothing known of it. An index others hold (a copied world's and its source's) is never\n"
        "// changed: its site still takes the chunks' new pages for the ones it held while their rows are the same,\n"
        "// which is most ticks (a page is another page once anything is written to it, whatever was written), and at\n"
        "// the first row that differs takes a copy of the index for its own (purr_index_copy) and goes on with that.\n"
        "typedef struct purr_ix_follow {\n"
        "    purr_ix_site *s;          // NULL: an index of the loop's own, whole\n"
        "    purr_index *ix;\n"
        "    uint32_t exact, dims, room;\n"
        "    uint32_t at, held;        // Where it is in the site's facts and pages as they were\n"
        "    uint32_t next, next_held; // ...and in the ones it writes\n"
        "    uint32_t chunks, chunk;   // The table's chunks as the site had them, and the one it's at\n"
        "    uint32_t was;             // A taken chunk's rows as the site had them (0: none known)\n"
        "    purr_page **pages;        // ...and its pages, held until purr_ix_follow_taken (NULL: none known)\n"
        "    purr_page **new_pages;    // ...and the new chunk's held slots, to avoid retaining/releasing unchanged pages\n"
        "    bool looking, differs, fresh, own, full;\n"
        "    bool frozen;              // Others hold the index: no entry of it is changed (purr_ix_follow_thaw)\n"
        "    bool ent_changed;         // Any table chunk count, row count, or entity-column page changed\n"
        "    bool was_holes;           // Whether the taken chunk had holes when the site last recorded it\n"
        "} purr_ix_follow;\n\n"
        "typedef struct purr_ix_column {\n"
        "    const uint8_t *was, *is; // A chunk's rows of a column: as the site held them, and as they are\n"
        "    uint32_t width;\n"
        "} purr_ix_column;\n\n");
    sb_put(o,
        "static inline bool purr_ix_ent_liveness_diff(const purr_ix_column col, const uint32_t r)\n{\n"
        "    if (!col.was) return true;\n"
        "    return purr_row_gone((const purr_entity *)col.was + r) != purr_row_gone((const purr_entity *)col.is + r);\n"
        "}\n\n"
        "static inline bool purr_ix_row_diff(const purr_ix_column col, const uint32_t r)\n{\n"
        "    if (col.width == 4u) {\n"
        "        uint32_t a, b;\n"
        "        memcpy(&a, col.was + (size_t)r * 4u, 4u);\n"
        "        memcpy(&b, col.is + (size_t)r * 4u, 4u);\n"
        "        return a != b;\n"
        "    }\n"
        "    if (col.width == 1u) return col.was[r] != col.is[r];\n"
        "    if (col.width == 16u) {\n"
        "        uint64_t a[2], b[2];\n"
        "        memcpy(a, col.was + (size_t)r * 16u, 16u);\n"
        "        memcpy(b, col.is + (size_t)r * 16u, 16u);\n"
        "        return a[0] != b[0] || a[1] != b[1];\n"
        "    }\n"
        "    return memcmp(col.was + (size_t)r * col.width, col.is + (size_t)r * col.width, col.width) != 0;\n"
        "}\n\n"
        "static inline uint32_t purr_ix_differs_u32(const uint8_t *const was, const uint8_t *const is, uint32_t from, const uint32_t to)\n{\n"
        "    if (from >= to) return to;\n"
        "    if (__builtin_expect(!was, 0)) return from;\n"
        "    while (to - from >= 8u) {\n"
        "        uint64_t a0, a1, a2, a3, b0, b1, b2, b3;\n"
        "        const size_t off = (size_t)from * 4u;\n"
        "        memcpy(&a0, was + off, 8u); memcpy(&b0, is + off, 8u);\n"
        "        memcpy(&a1, was + off + 8u, 8u); memcpy(&b1, is + off + 8u, 8u);\n"
        "        memcpy(&a2, was + off + 16u, 8u); memcpy(&b2, is + off + 16u, 8u);\n"
        "        memcpy(&a3, was + off + 24u, 8u); memcpy(&b3, is + off + 24u, 8u);\n"
        "        if (((a0 ^ b0) | (a1 ^ b1) | (a2 ^ b2) | (a3 ^ b3)) != 0ull) break;\n"
        "        from += 8u;\n"
        "    }\n"
        "    while (to - from >= 2u) {\n"
        "        uint64_t a0, b0;\n"
        "        const size_t off = (size_t)from * 4u;\n"
        "        memcpy(&a0, was + off, 8u); memcpy(&b0, is + off, 8u);\n"
        "        if (a0 != b0) break;\n"
        "        from += 2u;\n"
        "    }\n"
        "    while (from < to) {\n"
        "        uint32_t a, b;\n"
        "        memcpy(&a, was + (size_t)from * 4u, 4u);\n"
        "        memcpy(&b, is + (size_t)from * 4u, 4u);\n"
        "        if (a != b) return from;\n"
        "        from++;\n"
        "    }\n"
        "    return to;\n"
        "}\n\n");
    sb_put(o,
        "// The first row from `from` and below `to` whose index-relevant bytes differ in any column, or `to`.\n"
        "// Column 0 is always the entity column, read only for hole/live transitions (skipped when !check_holes).\n"
        "PURR_HELPER uint32_t purr_ix_differs(const purr_ix_column *cols, const uint32_t n, uint32_t from, const uint32_t to,\n"
        "                                     const bool check_holes)\n{\n"
        "    if (from >= to) return to;\n"
        "    const bool ent_diff = check_holes && cols[0].was != cols[0].is;\n"
        "    if (ent_diff && !cols[0].was) return from;\n"
        "    uint32_t diff_idx[8], nd = 0u;\n"
        "    if (n <= 8u) {\n"
        "        for (uint32_t c = 1u; c < n; c++) if (cols[c].was != cols[c].is) diff_idx[nd++] = c;\n"
        "        if (nd == 0u) {\n"
        "            if (!ent_diff) return to;\n"
        "            const purr_entity *const ew = (const purr_entity *)cols[0].was;\n"
        "            const purr_entity *const ei = (const purr_entity *)cols[0].is;\n"
        "            while (from < to) {\n"
        "                if (purr_row_gone(&ew[from]) != purr_row_gone(&ei[from])) return from;\n"
        "                from++;\n"
        "            }\n"
        "            return to;\n"
        "        }\n"
        "        if (nd == 1u) {\n"
        "            const purr_ix_column col = cols[diff_idx[0]];\n"
        "            if (col.width == 4u) {\n"
        "                if (ent_diff) {\n"
        "                    const purr_entity *const ew = (const purr_entity *)cols[0].was;\n"
        "                    const purr_entity *const ei = (const purr_entity *)cols[0].is;\n"
        "                    while (from < to) {\n"
        "                        uint32_t a, b;\n"
        "                        memcpy(&a, col.was + (size_t)from * 4u, 4u);\n"
        "                        memcpy(&b, col.is + (size_t)from * 4u, 4u);\n"
        "                        if (a != b || purr_row_gone(&ew[from]) != purr_row_gone(&ei[from])) return from;\n"
        "                        from++;\n"
        "                    }\n"
        "                    return to;\n"
        "                }\n"
        "                return purr_ix_differs_u32(col.was, col.is, from, to);\n"
        "            }\n"
        "            if (!ent_diff && col.width == 1u) {\n"
        "                while (from < to && col.was[from] == col.is[from]) from++;\n"
        "                return from;\n"
        "            }\n"
        "            if (!ent_diff && col.width == 16u) {\n"
        "                while (from < to && !purr_ix_row_diff(col, from)) from++;\n"
        "                return from;\n"
        "            }\n"
        "        }\n");
    sb_put(o,
        "        if (from & 63u) {\n"
        "            uint32_t end = (from + 63u) & ~63u;\n"
        "            if (end > to) end = to;\n"
        "            for (uint32_t r = from; r < end; r++) {\n"
        "                if (ent_diff && purr_ix_ent_liveness_diff(cols[0], r)) return r;\n"
        "                for (uint32_t k = 0; k < nd; k++) if (purr_ix_row_diff(cols[diff_idx[k]], r)) return r;\n"
        "            }\n"
        "            from = end;\n"
        "        }\n"
        "        while (from < to) {\n"
        "            const uint32_t run = to - from < 64u ? to - from : 64u;\n"
        "            bool same = !ent_diff || memcmp(cols[0].was + (size_t)from * cols[0].width, cols[0].is + (size_t)from * cols[0].width, (size_t)run * cols[0].width) == 0;\n"
        "            for (uint32_t k = 0; same && k < nd; k++) {\n"
        "                const purr_ix_column col = cols[diff_idx[k]];\n"
        "                same = memcmp(col.was + (size_t)from * col.width, col.is + (size_t)from * col.width, (size_t)run * col.width) == 0;\n"
        "            }\n"
        "            if (same) { from += run; continue; }\n"
        "            for (uint32_t r = from; r < from + run; r++) {\n"
        "                if (ent_diff && purr_ix_ent_liveness_diff(cols[0], r)) return r;\n"
        "                for (uint32_t k = 0; k < nd; k++) if (purr_ix_row_diff(cols[diff_idx[k]], r)) return r;\n"
        "            }\n"
        "            from += run;\n"
        "        }\n"
        "        return to;\n"
        "    }\n"
        "    while (from < to) {\n"
        "        const uint32_t run = to - from < 64u ? to - from : 64u;\n"
        "        bool same = !ent_diff || memcmp(cols[0].was + (size_t)from * cols[0].width, cols[0].is + (size_t)from * cols[0].width, (size_t)run * cols[0].width) == 0;\n"
        "        for (uint32_t c = 1u; same && c < n; c++) {\n"
        "            const size_t w = cols[c].width;\n"
        "            same = cols[c].was == cols[c].is || memcmp(cols[c].was + from * w, cols[c].is + from * w, run * w) == 0;\n"
        "        }\n"
        "        if (same) { from += run; continue; }\n"
        "        for (uint32_t r = from; r < from + run; r++) {\n"
        "            if (ent_diff && purr_ix_ent_liveness_diff(cols[0], r)) return r;\n"
        "            for (uint32_t c = 1u; c < n; c++) {\n"
        "                const size_t w = cols[c].width;\n"
        "                if (cols[c].was != cols[c].is && memcmp(cols[c].was + r * w, cols[c].is + r * w, w) != 0) return r;\n"
        "            }\n        }\n"
        "        from += run;\n    }\n"
        "    return to;\n}\n\n");
    sb_put(o,
        "static inline bool purr_ix_flt_at(const uint8_t *col, const uint32_t r, const uint32_t fwidth, const uint32_t fsize,\n"
        "                                  const uint32_t fsub, const uint32_t fval)\n{\n"
        "    if (fsize == 1u) return col[(size_t)r * fwidth + fsub] == (uint8_t)fval;\n"
        "    uint32_t v;\n    memcpy(&v, col + (size_t)r * 4u, 4u);\n    return v == fval;\n}\n\n"
        "// Filter-first diff scan for a followed index with a single-lane constant filter at cols[fcol]:\n"
        "// skips rows where neither the old nor the new filter value equals fval.\n"
        "PURR_HELPER uint32_t purr_ix_differs_flt(const purr_ix_column *cols, const uint32_t n,\n"
        "                                         const uint32_t fcol, const uint32_t fwidth, const uint32_t fsize,\n"
        "                                         const uint32_t fsub, const uint32_t fval,\n"
        "                                         uint32_t from, const uint32_t was_n, const uint32_t now_n,\n"
        "                                         const bool check_holes)\n{\n"
        "    const uint32_t both = was_n < now_n ? was_n : now_n;\n"
        "    const uint32_t most = was_n > now_n ? was_n : now_n;\n"
        "    const uint8_t *const fw = cols[fcol].was, *const fi = cols[fcol].is;\n"
        "    if (was_n > 0u && !fw) return from < most ? from : most;\n"
        "    if (from < both) {\n"
        "        const bool ent_diff = check_holes && cols[0].was != cols[0].is;\n"
        "        uint32_t diff_idx[8], nd = 0u;\n"
        "        const bool small = n <= 8u;\n"
        "        if (small) {\n"
        "            for (uint32_t c = 1u; c < n; c++) if (cols[c].was != cols[c].is) diff_idx[nd++] = c;\n"
        "            if (nd == 0u && !ent_diff) from = both;\n"
        "        }\n"
        "        if (from < both) {\n"
        "            if (fwidth == 4u && fsize == 1u && fval != 0u) {\n"
        "#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__\n"
        "                const uint32_t shift = fsub * 8u;\n"
        "                const uint32_t mask32 = 0xFFu << shift;\n"
        "                const uint64_t mask64 = (uint64_t)mask32 | ((uint64_t)mask32 << 32);\n"
        "                const uint32_t target = (fval & 0xFFu) << shift;\n"
        "                while (from < both) {\n"
        "                    if (from + 3u < both) {\n"
        "                        uint64_t a0, a1, b0, b1;\n"
        "                        memcpy(&a0, fw + (size_t)from * 4u, 8u);\n"
        "                        memcpy(&a1, fw + (size_t)(from + 2u) * 4u, 8u);\n"
        "                        memcpy(&b0, fi + (size_t)from * 4u, 8u);\n"
        "                        memcpy(&b1, fi + (size_t)(from + 2u) * 4u, 8u);\n"
        "                        if (((a0 | a1 | b0 | b1) & mask64) == 0ull) { from += 4u; continue; }\n"
        "                    } else if (from + 1u < both) {\n"
        "                        uint64_t a0, b0;\n"
        "                        memcpy(&a0, fw + (size_t)from * 4u, 8u);\n"
        "                        memcpy(&b0, fi + (size_t)from * 4u, 8u);\n"
        "                        if (((a0 | b0) & mask64) == 0ull) { from += 2u; continue; }\n"
        "                    }\n"
        "                    uint32_t a, b;\n"
        "                    memcpy(&a, fw + (size_t)from * 4u, 4u);\n"
        "                    memcpy(&b, fi + (size_t)from * 4u, 4u);\n"
        "                    const bool wm = (a & mask32) == target, im = (b & mask32) == target;\n"
        "                    if (wm || im) {\n"
        "                        if (wm != im) return from;\n"
        "                        if (ent_diff && purr_ix_ent_liveness_diff(cols[0], from)) return from;\n"
        "                        if (small) {\n"
        "                            for (uint32_t k = 0; k < nd; k++) if (purr_ix_row_diff(cols[diff_idx[k]], from)) return from;\n"
        "                        } else {\n"
        "                            for (uint32_t c = 1u; c < n; c++) if (cols[c].was != cols[c].is && purr_ix_row_diff(cols[c], from)) return from;\n"
        "                        }\n"
        "                    }\n"
        "                    from++;\n"
        "                }\n"
        "#else\n");
    sb_put(o,
        "                while (from < both) {\n"
        "                    const bool wm = fw[(size_t)from * 4u + fsub] == (uint8_t)fval;\n"
        "                    const bool im = fi[(size_t)from * 4u + fsub] == (uint8_t)fval;\n"
        "                    if (wm || im) {\n"
        "                        if (wm != im) return from;\n"
        "                        if (ent_diff && purr_ix_ent_liveness_diff(cols[0], from)) return from;\n"
        "                        if (small) {\n"
        "                            for (uint32_t k = 0; k < nd; k++) if (purr_ix_row_diff(cols[diff_idx[k]], from)) return from;\n"
        "                        } else {\n"
        "                            for (uint32_t c = 1u; c < n; c++) if (cols[c].was != cols[c].is && purr_ix_row_diff(cols[c], from)) return from;\n"
        "                        }\n"
        "                    }\n"
        "                    from++;\n"
        "                }\n"
        "#endif\n"
        "            } else {\n"
        "                while (from < both) {\n"
        "                    const bool wm = purr_ix_flt_at(fw, from, fwidth, fsize, fsub, fval);\n"
        "                    const bool im = purr_ix_flt_at(fi, from, fwidth, fsize, fsub, fval);\n"
        "                    if (wm || im) {\n"
        "                        if (wm != im) return from;\n"
        "                        if (ent_diff && purr_ix_ent_liveness_diff(cols[0], from)) return from;\n"
        "                        if (small) {\n"
        "                            for (uint32_t k = 0; k < nd; k++) if (purr_ix_row_diff(cols[diff_idx[k]], from)) return from;\n"
        "                        } else {\n"
        "                            for (uint32_t c = 1u; c < n; c++) if (cols[c].was != cols[c].is && purr_ix_row_diff(cols[c], from)) return from;\n"
        "                        }\n"
        "                    }\n"
        "                    from++;\n"
        "                }\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "    if (from < now_n) {\n");
    sb_put(o,
        "        if (fwidth == 4u && fsize == 1u && fval != 0u) {\n"
        "#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__\n"
        "            const uint32_t shift = fsub * 8u;\n"
        "            const uint32_t mask32 = 0xFFu << shift;\n"
        "            const uint64_t mask64 = (uint64_t)mask32 | ((uint64_t)mask32 << 32);\n"
        "            const uint32_t target = (fval & 0xFFu) << shift;\n"
        "            while (from < now_n) {\n"
        "                if (from + 3u < now_n) {\n"
        "                    uint64_t b0, b1;\n"
        "                    memcpy(&b0, fi + (size_t)from * 4u, 8u);\n"
        "                    memcpy(&b1, fi + (size_t)(from + 2u) * 4u, 8u);\n"
        "                    if (((b0 | b1) & mask64) == 0ull) { from += 4u; continue; }\n"
        "                } else if (from + 1u < now_n) {\n"
        "                    uint64_t b0;\n"
        "                    memcpy(&b0, fi + (size_t)from * 4u, 8u);\n"
        "                    if ((b0 & mask64) == 0ull) { from += 2u; continue; }\n"
        "                }\n"
        "                uint32_t b;\n"
        "                memcpy(&b, fi + (size_t)from * 4u, 4u);\n"
        "                if ((b & mask32) == target) return from;\n"
        "                from++;\n"
        "            }\n"
        "#else\n"
        "            while (from < now_n) {\n"
        "                if (fi[(size_t)from * 4u + fsub] == (uint8_t)fval) return from;\n"
        "                from++;\n"
        "            }\n"
        "#endif\n"
        "        } else {\n"
        "            while (from < now_n) {\n"
        "                if (purr_ix_flt_at(fi, from, fwidth, fsize, fsub, fval)) return from;\n"
        "                from++;\n"
        "            }\n"
        "        }\n"
        "        return most;\n"
        "    }\n"
        "    if (from < was_n) {\n"
        "        while (from < was_n) {\n"
        "            if (purr_ix_flt_at(fw, from, fwidth, fsize, fsub, fval)) return from;\n"
        "            from++;\n"
        "        }\n"
        "        return most;\n"
        "    }\n"
        "    return most;\n}\n\n");
    sb_put(o,
        "// The site's facts are to be taken again, and its index changed with them: where it is, or with `fresh` by\n"
        "// making it whole. With searches of it running, the loop makes one of its own and the site is left as it is;\n"
        "// with others holding it, its entries are left (purr_ix_follow.frozen) unless it's to be whole, the site's own\n"
        "PURR_HELPER void purr_ix_follow_start(purr_ix_follow *f, bool fresh)\n{\n"
        "    purr_ix_site *s = f->s;\n"
        "    __atomic_store_n(&s->valid, 0u, __ATOMIC_RELEASE);\n"
        "    f->looking = f->differs = f->frozen = false;\n"
        "    f->ent_changed = fresh;\n"
        "    f->at = f->held = f->next = f->next_held = 0u;\n"
        "    if (__atomic_load_n(&s->readers, __ATOMIC_ACQUIRE) != 0u) { // Searches of its index are running\n"
        "        f->s = NULL;\n"
        "        f->ix = purr_index_make();\n"
        "        purr_index_begin_followed(f->ix, f->exact, f->dims, f->room);\n"
        "        f->fresh = f->own = true;\n"
        "        return;\n    }\n"
        "    const bool shared = s->ix && purr_index_shared(s->ix);\n"
        "    if (shared && fresh) { // Others hold it as it is: the site's own from here\n"
        "        purr_index_free(s->ix);\n        s->ix = s->spare;\n        s->spare = NULL;\n    }\n"
        "    if (fresh) {\n"
        "        purr_ix_let_go(s->held, 0u, s->holds);\n"
        "        s->holds = s->facts = 0u;\n"
        "        if (!s->ix) s->ix = purr_index_make();\n"
        "        purr_index_begin_followed(s->ix, f->exact, f->dims, f->room);\n    }\n"
        "    s->ready = 0u;\n"
        "    f->ix = s->ix;\n    f->fresh = fresh;\n    f->frozen = shared && !fresh;\n}\n\n"
        "// A row differs, or a chunk is gone, and others hold the index, which can't take it in: the site takes a copy\n"
        "// of it for its own, as it is (of what the site's facts said), and the walk goes on with that\n"
        "PURR_HELPER void purr_ix_follow_thaw(purr_ix_follow *f)\n{\n"
        "    purr_ix_site *s = f->s;\n"
        "    purr_index *const own = purr_index_copy_into(s->spare, s->ix);\n"
        "    s->spare = NULL;\n"
        "    purr_index_free(s->ix);\n"
        "    f->ix = s->ix = own;\n"
        "    f->frozen = false;\n"
        "    PURR_IX_STAT(6, 1);\n}\n\n"
        "// Under the site's lock (with a site)\n"
        "PURR_HELPER purr_ix_follow purr_ix_follow_begin(purr_ix_site *s, const uint64_t plan, const uint32_t exact, const uint32_t dims,\n"
        "                                               const uint64_t rows)\n{\n"
        "    purr_ix_follow f = {0};\n"
        "    f.s = s;\n    f.exact = exact;\n    f.dims = dims;\n    f.room = rows < (1u << 30) ? (uint32_t)rows : 1u << 30;\n"
        "    if (!s) {\n"
        "        f.ix = purr_index_make();\n"
        "        purr_index_begin_followed(f.ix, exact, dims, f.room);\n"
        "        f.fresh = f.own = true;\n"
        "        return f;\n    }\n"
        "    if (s->plan != plan) {\n"
        "        purr_ix_let_go(s->held, 0u, s->holds);\n"
        "        s->holds = s->facts = s->ready = s->ordered = 0u;\n        s->plan = plan;\n"
        "        __atomic_store_n(&s->valid, 0u, __ATOMIC_RELEASE);\n    }\n"
        "    s->portable = 1u;\n"
        "    f.ix = s->ix;\n"
        "    f.looking = s->ready && s->ix && purr_index_followed(s->ix, exact, dims);\n"
        "    if (!f.looking) purr_ix_follow_start(&f, true);\n"
        "    return f;\n}\n\n"
        "PURR_HELPER void purr_ix_follow_room(purr_ix_site *s, const uint32_t facts, const uint32_t holds)\n{\n"
        "    if (facts > s->fact_next_room) {\n"
        "        uint32_t room = s->fact_next_room ? s->fact_next_room : 64u;\n"
        "        while (room < facts) {\n            if (room > UINT32_MAX / 2u) purr_out_of_memory();\n            room *= 2u;\n        }\n"
        "        s->fact_next = purr_realloc(s->fact_next, (size_t)s->fact_next_room * sizeof *s->fact_next, (size_t)room * sizeof *s->fact_next);\n"
        "        s->fact_next_room = room;\n    }\n"
        "    if (holds > s->hold_next_room) {\n"
        "        uint32_t room = s->hold_next_room ? s->hold_next_room : 64u;\n"
        "        while (room < holds) {\n            if (room > UINT32_MAX / 2u) purr_out_of_memory();\n            room *= 2u;\n        }\n"
        "        s->held_next = purr_realloc(s->held_next, (size_t)s->hold_next_room * sizeof *s->held_next, (size_t)room * sizeof *s->held_next);\n"
        "        s->hold_next_room = room;\n    }\n}\n\n");
    sb_put(o,
        "// A table's chunks. What comes back is how many to go through: the table's, or the site's when it had more,\n"
        "// those past the table's being gone (purr_ix_follow_gone)\n"
        "PURR_HELPER uint32_t purr_ix_follow_table(purr_ix_follow *f, const uint32_t chunks)\n{\n"
        "    purr_ix_site *s = f->s;\n"
        "    f->chunk = f->chunks = 0u;\n"
        "    if (!s) return chunks;\n"
        "    const bool known = !f->fresh && f->at < s->facts;\n"
        "    const uint32_t old = known ? (uint32_t)s->fact[f->at] : 0u;\n"
        "    if (known) f->at++;\n"
        "    f->chunks = old;\n"
        "    if (f->looking) {\n"
        "        if (!known) f->differs = true;\n"
        "        if (old != chunks) f->differs = true;\n"
        "        return chunks;\n    }\n"
        "    purr_ix_follow_room(s, f->next + 1u, f->next_held);\n"
        "    s->fact_next[f->next++] = chunks;\n"
        "    if (!known || old != chunks) f->ent_changed = true;\n"
        "    return old > chunks ? old : chunks;\n}\n\n"
        "// A chunk's facts, `n` of them: its rows, then its pages. True: it's to be taken, purr_ix_follow.was and\n"
        "// .pages saying what the site had of it, and purr_ix_follow_taken called once it has been\n"
        "PURR_HELPER bool purr_ix_follow_chunk(purr_ix_follow *f, const uint64_t *fact, const uint32_t n)\n{\n"
        "    purr_ix_site *s = f->s;\n"
        "    f->was = 0u;\n    f->was_holes = false;\n    f->pages = NULL;\n    f->new_pages = NULL;\n"
        "    if (!s) return true;\n"
        "    const bool known = !f->fresh && f->chunk < f->chunks && f->at + n <= s->facts && f->held + (n - 1u) <= s->holds;\n"
        "    f->chunk++;\n"
        "    const bool same = known && memcmp(s->fact + f->at, fact, (size_t)n * sizeof *fact) == 0;\n"
        "    if (f->looking) {\n"
        "        if (!same) f->differs = true;\n"
        "        f->at += n;\n        f->held += n - 1u;\n"
        "        return false;\n    }\n"
        "    purr_ix_follow_room(s, f->next + n, f->next_held + (n - 1u));\n"
        "    memcpy(s->fact_next + f->next, fact, (size_t)n * sizeof *fact);\n"
        "    purr_page **const held = s->held_next + f->next_held;\n"
        "    f->next += n;\n    f->next_held += n - 1u;\n"
        "    if (same) { // As the site has it: its references go with it\n"
        "        memcpy(held, s->held + f->held, (size_t)(n - 1u) * sizeof *held);\n"
        "        f->at += n;\n        f->held += n - 1u;\n"
        "        return false;\n    }\n"
        "    if (!known || s->fact[f->at] != fact[0] || (n > 1u && s->fact[f->at + 1u] != fact[1])) f->ent_changed = true;\n"
        "    for (uint32_t i = 1; i < n; i++) {\n"
        "        if (known && fact[i] == s->fact[f->at + i] && s->held[f->held + i - 1u]) {\n"
        "            held[i - 1u] = s->held[f->held + i - 1u];\n"
        "        } else {\n"
        "            purr_page *const p = (purr_page *)(uintptr_t)fact[i];\n"
        "            const bool room = purr_page_try_retain(p);\n"
        "            held[i - 1u] = room ? p : NULL;\n"
        "            f->full |= !room;\n"
        "        }\n"
        "    }\n"
        "    if (known) {\n        f->was = (uint32_t)s->fact[f->at];\n        f->was_holes = (s->fact[f->at] >> 32) != 0u;\n        f->pages = s->held + f->held;\n        f->new_pages = held;\n    }\n"
        "    if (!f->fresh) PURR_IX_STAT(3, 1);\n"
        "    return true;\n}\n\n");
    sb_put(o,
        "// After a taken chunk's rows: the pages the site had of it are let go (skipping transferred unchanged pages)\n"
        "PURR_HELPER void purr_ix_follow_taken(purr_ix_follow *f, const uint32_t n)\n{\n"
        "    if (!f->pages) return;\n"
        "    const uint32_t count = n - 1u;\n"
        "    for (uint32_t i = 0; i < count; i++) {\n"
        "        if (f->pages[i] && (!f->new_pages || f->pages[i] != f->new_pages[i])) purr_page_release(f->pages[i], 1u);\n"
        "    }\n"
        "    f->pages = NULL;\n    f->new_pages = NULL;\n"
        "    f->at += n;\n    f->held += count;\n}\n\n"
        "// A chunk the site had that its table has no more: its pages let go (its entries are the caller's to clear)\n"
        "PURR_HELPER void purr_ix_follow_gone(purr_ix_follow *f, const uint32_t n)\n{\n"
        "    purr_ix_site *s = f->s;\n"
        "    if (!s || f->looking || f->fresh || f->at + n > s->facts || f->held + (n - 1u) > s->holds) return;\n"
        "    purr_ix_let_go(s->held + f->held, 0u, n - 1u);\n"
        "    f->at += n;\n    f->held += n - 1u;\n"
        "    PURR_IX_STAT(3, 1);\n}\n\n");
    sb_put(o,
        "// After the tables. True: go through them again, this time taking in what differs\n"
        "PURR_HELPER bool purr_ix_follow_end(purr_ix_follow *f)\n{\n"
        "    purr_ix_site *s = f->s;\n"
        "    if (!s) {\n        purr_index_end(f->ix);\n        return false;\n    }\n"
        "    if (f->looking) {\n"
        "        if (!f->differs && f->at == s->facts) {\n            PURR_IX_STAT(0, 1);\n            return false;\n        }\n"
        "        purr_ix_follow_start(f, false);\n"
        "        return true;\n    }\n"
        "    PURR_IX_STAT(f->fresh ? 2 : 1, 1);\n"
        "    uint64_t *const fact = s->fact;\n"
        "    purr_page **const held = s->held;\n"
        "    const uint32_t fact_room = s->fact_room, hold_room = s->hold_room;\n"
        "    s->fact = s->fact_next;\n    s->fact_room = s->fact_next_room;\n"
        "    s->held = s->held_next;\n    s->hold_room = s->hold_next_room;\n"
        "    s->fact_next = fact;\n    s->fact_next_room = fact_room;\n"
        "    s->held_next = held;\n    s->hold_next_room = hold_room;\n"
        "    s->facts = f->next;\n    s->holds = f->next_held;\n"
        "    purr_index_end(s->ix);\n"
        "    s->ready = !f->full;\n"
        "    return false;\n}\n\n"
        "// Whether a single table's live entities are in strictly ascending canonical order.\n"
        "// What a search needs of an index that holds while a system runs, kept beside its rows' loop and copied into the\n"
        "// system's own locals: a search in its loops reads none of it from memory\n"
        "typedef struct purr_ix_quick {\n"
        "    purr_index *ix; // NULL: not known to hold yet\n"
        "    const uint32_t *heads; // NULL: not one to walk without a search (purr_index_fast)\n"
        "    const uint16_t *dense_heads; // Non-NULL iff dense direct-addressed 1-key mode is active\n"
        "    const purr_index_followed_entry *places;\n"
        "    const purr_index_dense_entry *dense_places;\n"
        "    const int64_t *whole;\n"
        "    int64_t dense_base;\n"
        "    uint64_t bloom;  // 64-bit key filter for small sparse 1-key hash indexes (~0ULL when inactive)\n"
        "    uint32_t dense_span;\n"
        "    uint32_t mask;\n"
        "    uint32_t live;\n"
        "    uint32_t most;   // More rows found than this are most of them (PURR_IX_MOST)\n"
        "    bool ordered;    // purr_ix_site.ordered\n"
        "    bool quick;      // Held, with heads: its system's rows run its quick form (purr_quick_<System>)\n"
        "} purr_ix_quick;\n\n");
    sb_put(o,
        "PURR_HELPER purr_ix_quick purr_ix_quick_of(purr_index *ix, const bool ordered, const uint64_t rows)\n{\n"
        "    const purr_index_fast *const f = (const purr_index_fast *)ix;\n"
        "    const uint64_t most = rows / PURR_IX_MOST;\n"
        "    const bool dense = f->fast_one && f->dense_heads != NULL;\n"
        "    const bool has_heads = dense || ((f->fast_one || f->fast_two) && f->heads);\n"
        "    uint64_t bloom = ~UINT64_C(0);\n"
        "    if (!dense && f->fast_one && f->heads && f->live <= 24u && f->mask < 256u) {\n"
        "        bloom = 0u;\n"
        "        if (f->live > 0u) {\n"
        "            const uint32_t slots = f->mask + 1u;\n"
        "            for (uint32_t s = 0; s < slots; s++) {\n"
        "                const uint32_t raw = f->heads[s];\n"
        "                if (!raw) continue;\n"
        "                const uint32_t first = (raw & PURR_IX_HEAD_MASK) - 1u;\n"
        "                uint32_t place = first;\n"
        "                do {\n"
        "                    const purr_index_followed_entry *const e = &f->places[place];\n"
        "                    bloom |= UINT64_C(1) << ((uint32_t)e->hash & 63u);\n"
        "                    place = e->next;\n"
        "                } while (place != first);\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "    return (purr_ix_quick){ix, f->fast_one || f->fast_two ? f->heads : NULL, dense ? f->dense_heads : NULL,\n"
        "                           f->places, dense ? f->dense_places : NULL, f->place_whole, f->dense_base, bloom,\n"
        "                           dense ? f->dense_span : 0u, f->mask, f->live,\n"
        "                           most < UINT32_MAX ? (uint32_t)most : UINT32_MAX, ordered, has_heads};\n}\n\n"
        "// Dominant single-chunk flat query column pointers hoisted once per rows call for quick forms.\n"
        "#define PURR_IX_FLAT_COLS 12u\n"
        "typedef struct purr_ix_flat {\n"
        "    uint64_t arch_base;\n"
        "    uint32_t count;\n"
        "    uint32_t holes;\n"
        "    const purr_entity *ent;\n"
        "    const uint8_t *col[PURR_IX_FLAT_COLS];\n"
        "} purr_ix_flat;\n\n");
    sb_put(&g->c,
        "// A bucket of several whose rows aren't in the entities' order, as a ring that is: its rows with the key searched\n"
        "// for, from place 0 (NULL with *out_n == 0 where there are none). In `few`, or allocated for more than that has\n"
        "// room for, which is the caller's to free.\n"
        "#define PURR_IX_RING 32u\n"
        "PURR_HELPER __attribute__((noinline, cold)) purr_index_followed_entry *purr_ix_ring_ordered(const purr_world *w,\n"
        "    const purr_ix_quick *q, const uint32_t first, const uint64_t hash, const int64_t *two, purr_index_followed_entry *few, uint32_t *out_n)\n{\n"
        "    purr_canonical_candidate inline_found[PURR_IX_RING], *found = inline_found;\n"
        "    uint32_t n = 0u, room = PURR_IX_RING, place = first - 1u;\n"
        "    do {\n"
        "        const purr_index_followed_entry *const e = &q->places[place];\n"
        "        const uint32_t at = place;\n"
        "        place = e->next;\n"
        "        if (e->hash != hash || (two && (q->whole[(size_t)at * 2u] != two[0] || q->whole[(size_t)at * 2u + 1u] != two[1]))) continue;\n"
        "        const uint32_t a = (uint32_t)(e->ordinal >> 32), row = (uint32_t)e->ordinal;\n"
        "        const purr_table *const t = purr_arch_table_c(w, a);\n"
        "        if (row >= t->count) continue;\n"
        "        if (n == room) {\n"
        "            purr_canonical_candidate *const more = purr_alloc((size_t)room * 2u * sizeof *more);\n"
        "            memcpy(more, found, (size_t)n * sizeof *more);\n"
        "            if (found != inline_found) free(found);\n"
        "            found = more;\n"
        "            room *= 2u;\n"
        "        }\n"
        "        found[n].entity = *(const purr_entity *)purr_table_get(t, purr_arches[a].columns, row, 0);\n"
        "        found[n++].ordinal = e->ordinal;\n"
        "    } while (place != first - 1u);\n"
        "    *out_n = n;\n"
        "    if (n == 0u) {\n"
        "        if (found != inline_found) free(found);\n"
        "        return few;\n"
        "    }\n"
        "    if (n > 1u) purr_canonical_sort(found, n);\n"
        "    purr_index_followed_entry *const ring = n <= PURR_IX_RING ? few : purr_alloc((size_t)n * sizeof *ring);\n"
        "    for (uint32_t i = 0; i < n; i++) {\n"
        "        ring[i] = (purr_index_followed_entry){.ordinal = found[i].ordinal, .hash = hash, .next = i + 1u < n ? i + 1u : 0u};\n"
        "    }\n"
        "    if (found != inline_found) free(found);\n"
        "    return ring;\n}\n\n");
    sb_put(&g->c,
        "PURR_HELPER __attribute__((noinline, cold)) purr_index_dense_entry *purr_ix_ring_ordered_dense(const purr_world *w,\n"
        "    const purr_ix_quick *q, const uint32_t first, purr_index_dense_entry *few, uint32_t *out_n)\n{\n"
        "    purr_canonical_candidate inline_found[PURR_IX_RING], *found = inline_found;\n"
        "    uint32_t n = 0u, room = PURR_IX_RING, place = first - 1u;\n"
        "    do {\n"
        "        const purr_index_dense_entry *const e = &q->dense_places[place];\n"
        "        place = e->next;\n"
        "        const uint32_t a = (uint32_t)(e->ordinal >> 32), row = (uint32_t)e->ordinal;\n"
        "        const purr_table *const t = purr_arch_table_c(w, a);\n"
        "        if (row >= t->count) continue;\n"
        "        if (n == room) {\n"
        "            purr_canonical_candidate *const more = purr_alloc((size_t)room * 2u * sizeof *more);\n"
        "            memcpy(more, found, (size_t)n * sizeof *more);\n"
        "            if (found != inline_found) free(found);\n"
        "            found = more;\n"
        "            room *= 2u;\n"
        "        }\n"
        "        found[n].entity = *(const purr_entity *)purr_table_get(t, purr_arches[a].columns, row, 0);\n"
        "        found[n++].ordinal = e->ordinal;\n"
        "    } while (place != first - 1u);\n"
        "    *out_n = n;\n"
        "    if (n == 0u) {\n"
        "        if (found != inline_found) free(found);\n"
        "        return few;\n"
        "    }\n"
        "    if (n > 1u) purr_canonical_sort(found, n);\n"
        "    purr_index_dense_entry *const ring = n <= PURR_IX_RING ? few : purr_alloc((size_t)n * sizeof *ring);\n"
        "    for (uint32_t i = 0; i < n; i++) {\n"
        "        ring[i] = (purr_index_dense_entry){.ordinal = found[i].ordinal, .next = (uint16_t)(i + 1u < n ? i + 1u : 0u)};\n"
        "    }\n"
        "    if (found != inline_found) free(found);\n"
        "    return ring;\n}\n\n"
        "PURR_HELPER bool purr_ix_table_ordered(const purr_table *t, const purr_columns *cols, purr_entity *last)\n{\n"
        "    purr_entity prev = *last;\n" // No entity is before {0, 0}
        "    const uint32_t shift = cols->shift;\n"
        "    for (uint32_t c = 0; c < t->chunks; c++) {\n"
        "        const uint32_t n = purr_table_rows(t, shift, c);\n"
        "        const purr_entity *e = purr_table_column(t, cols, c, 0);\n"
        "        for (uint32_t i = 0; i < n; i++) {\n"
        "            if (purr_row_gone(&e[i])) continue;\n"
        "            if (purr_entity_compare(prev, e[i]) >= 0) return false;\n"
        "            prev = e[i];\n"
        "        }\n"
        "    }\n"
        "    *last = prev;\n    return true;\n}\n\n");
}

// The number of sites, now that every loop has been written.
static void gen_index_sites(gen *g)
{
    if (!g->ix_any) return;
    const int sites = g->ix_loops.count;
    sb_printf(&g->c, "static uint32_t purr_index_sites(void)\n{\n    return %du;\n}\n\n", sites);
    sb_printf(&g->c, "static purr_ix_site purr_ix_statics[%d];\n\n"
                     "static __attribute__((unused)) purr_ix_site *purr_ix_static(const uint32_t id)\n{\n    return &purr_ix_statics[id];\n}\n\n"
                     "// Before the game's library is unloaded (purr_run_unload): the loops' own sites' indexes\n"
                     "void purr_loop_indexes_free(void)\n{\n"
                     "    for (uint32_t i = 0; i < %du; i++) purr_ix_site_free(&purr_ix_statics[i]);\n}\n\n",
              sites > 0 ? sites : 1, sites);
}

// A bound, as a double worked out before the loop (indexing.h)
static void gen_ix_bound(gen *g, sb *o, const bound *b)
{
    switch (b->op) {
    case BOUND_LEAF:
        if (b->comp >= 0) sb_printf(o, "(double)((%s).%c)", expr_text(g, b->leaf), "xyzw"[b->comp & 3]);
        else sb_printf(o, "(double)(%s)", expr_text(g, b->leaf));
        return;
    case BOUND_ADD:
    case BOUND_SUB:
        sb_put(o, "(");
        gen_ix_bound(g, o, b->a);
        sb_put(o, b->op == BOUND_ADD ? " + " : " - ");
        gen_ix_bound(g, o, b->b);
        sb_put(o, ")");
        return;
    case BOUND_SQRT:
        sb_put(o, "__builtin_sqrt(");
        gen_ix_bound(g, o, b->a);
        sb_put(o, ")");
        return;
    case BOUND_MIN:
    case BOUND_MAX:
        sb_put(o, b->op == BOUND_MIN ? "purr_ix_min(" : "purr_ix_max(");
        gen_ix_bound(g, o, b->a);
        sb_put(o, ", ");
        gen_ix_bound(g, o, b->b);
        sb_put(o, ")");
        return;
    }
}

// Whether a plan is one the code below writes: one to three doubles, or an exact key of one to INDEX_EXACT_MOST
// whole numbers and up to three doubles beside it
static bool ix_plan_fits(const loop_index *plan)
{
    if (!plan || plan->count < 1 || plan->exact < 0 || plan->exact > INDEX_EXACT_MOST || plan->exact > plan->count) return false;
    return plan->count - plan->exact <= 3;
}

// The doubles of a plan's entries: all its keys, or those after its exact key's whole numbers
static int ix_doubles(const loop_index *plan)
{
    return plan->count - plan->exact;
}

// Whether a bound of the plan reads an object that this machine's own code may have to say isn't there. The loop says so
// for each row it asks, and so goes through them all then, as it would with no index (gen_ix_bounds)
static bool ix_bound_misses(const gen *g, const bound *b)
{
    return b && ((b->op == BOUND_LEAF && !once_harmless(g, b->leaf)) || (b->op != BOUND_LEAF && (ix_bound_misses(g, b->a) || ix_bound_misses(g, b->b))));
}

static bool ix_misses(const gen *g, const loop_index *plan)
{
    for (int k = 0; k < plan->count; k++) if (ix_bound_misses(g, plan->keys[k].lo) || ix_bound_misses(g, plan->keys[k].hi)) return true;
    return false;
}

// The bounds as `<lo>[k]` and `<hi>[k]` (k counting the doubles), from the code around the loop: a missing one is
// infinite. An exact key's whole numbers as purr_xeq[k], each the one value its key is. Where an object they're worked out
// of isn't there (ix_misses), purr_xmissing isn't 0.
static void gen_ix_bounds(gen *g, const loop_index *plan, const char *lo, const char *hi)
{
    sb *o = &g->c;
    const int doubles = ix_doubles(plan), room = doubles ? doubles : 1;
    if (ix_misses(g, plan)) {
        line(g, o, "uint32_t purr_xmissing = 0u;");
        g->once_asks = "purr_xmissing";
    }
    if (plan->exact) {
        indent(g, o);
        sb_printf(o, "const int64_t purr_xeq[%d] = {", plan->exact);
        for (int k = 0; k < plan->exact; k++) {
            const bound *b = plan->keys[k].lo; // One value: a leaf of a whole number (indexing.c, exact_bound)
            if (k) sb_put(o, ", ");
            if (b->comp >= 0) sb_printf(o, "(int64_t)((%s).%c)", expr_text(g, b->leaf), "xyzw"[b->comp & 3]);
            else sb_printf(o, "(int64_t)(%s)", expr_text(g, b->leaf));
        }
        sb_put(o, "};\n");
        line(g, o, "(void)purr_xeq;");
    }
    line(g, o, "double %s[%d], %s[%d];", lo, room, hi, room);
    if (!doubles) line(g, o, "%s[0] = %s[0] = 0.0;", lo, hi);
    for (int d = 0; d < doubles; d++) {
        const index_key *key = &plan->keys[plan->exact + d];
        indent(g, o);
        sb_printf(o, "%s[%d] = ", lo, d);
        if (key->lo) gen_ix_bound(g, o, key->lo);
        else sb_put(o, "-__builtin_inf()");
        sb_put(o, ";\n");
        indent(g, o);
        sb_printf(o, "%s[%d] = ", hi, d);
        if (key->hi) gen_ix_bound(g, o, key->hi);
        else sb_put(o, "__builtin_inf()");
        sb_put(o, ";\n");
    }
    g->once_asks = NULL;
}

// A key of a row, as C: its path from `root` (the row, or a list's element), through the fields named, then its
// component.
static void ix_path_text(sb *o, const expr *path, const char *root)
{
    if (path->kind == E_MEMBER && path->object && path->field) {
        ix_path_text(o, path->object, root);
        sb_printf(o, ".%s", field_cname(path->field));
        return;
    }
    sb_put(o, root);
}

// ...as a double, or as a whole number (an exact key's)
static const char *ix_key_as(const index_key *key, const char *root, const bool whole)
{
    sb b = {0};
    sb_put(&b, whole ? "(int64_t)(" : "(double)(");
    ix_path_text(&b, key->path, root);
    if (key->comp >= 0) sb_printf(&b, ".%c", "xyzw"[key->comp & 3]);
    sb_put(&b, ")");
    return b.data;
}

static const char *ix_key_text(const loop_index *plan, const int k, const char *root)
{
    return ix_key_as(&plan->keys[k], root, k < plan->exact);
}

// A row's keys: its doubles as purr_xkey, and an exact key's whole numbers as purr_xwhole
static void gen_ix_keys(gen *g, const loop_index *plan, const char *root)
{
    sb *o = &g->c;
    const int doubles = ix_doubles(plan);
    if (plan->exact) {
        indent(g, o);
        sb_printf(o, "const int64_t purr_xwhole[%d] = {", plan->exact);
        for (int k = 0; k < plan->exact; k++) sb_printf(o, "%s%s", k ? ", " : "", ix_key_text(plan, k, root));
        sb_put(o, "};\n");
    }
    indent(g, o);
    sb_printf(o, "const double purr_xkey[%d] = {", doubles ? doubles : 1);
    for (int d = 0; d < doubles; d++) sb_printf(o, "%s%s", d ? ", " : "", ix_key_text(plan, plan->exact + d, root));
    if (!doubles) sb_put(o, "0.0");
    sb_put(o, "};\n");
}

// Starting the index `ix` again for the plan's entries
static void gen_ix_begin(gen *g, const loop_index *plan, const char *ix)
{
    if (plan->exact) line(g, &g->c, "purr_index_begin_exact(%s, %du, %du);", ix, plan->exact, ix_doubles(plan));
    else line(g, &g->c, "purr_index_begin(%s, %du);", ix, plan->count);
}

// An entry of the keys gen_ix_keys wrote, with its ordinal
static void gen_ix_add(gen *g, const loop_index *plan, const char *ix, const char *ordinal)
{
    if (plan->exact) line(g, &g->c, "purr_index_add_exact(%s, purr_xwhole, purr_xkey, %s);", ix, ordinal);
    else line(g, &g->c, "purr_index_add(%s, purr_xkey, %s);", ix, ordinal);
}

// The search for the bounds gen_ix_bounds wrote, into `hits`
static void gen_ix_find(gen *g, const loop_index *plan, const char *ix, const char *hits)
{
    if (plan->exact == 1 && ix_doubles(plan) == 0) line(g, &g->c, "purr_index_find_one(%s, purr_xeq[0], &%s);", ix, hits);
    else if (plan->exact == 2 && ix_doubles(plan) == 0) line(g, &g->c, "purr_index_find_two(%s, purr_xeq[0], purr_xeq[1], &%s);", ix, hits);
    else if (plan->exact) line(g, &g->c, "purr_index_find_exact(%s, purr_xeq, purr_xlo, purr_xhi, &%s);", ix, hits);
    else line(g, &g->c, "purr_index_find(%s, purr_xlo, purr_xhi, &%s);", ix, hits);
}

static uint64_t ix_hash(const char *text)
{
    uint64_t h = 0xCBF29CE484222325ull;
    for (const char *p = text; p && *p; p++) h = (h ^ (uint8_t)*p) * 0x100000001B3ull;
    return h ? h : 1u;
}

// Where `f` starts in `d`'s bytes, as decl_layout lays it out; -1 when it can't say.
static int ix_field_offset(const decl *d, const field *f)
{
    int64_t at = 0;
    for (int i = 0; d && i < d->fields.count; i++) {
        const layout l = type_layout(d->fields.items[i].type);
        if (l.size == LAYOUT_MOST || l.align <= 0) return -1;
        at = (at + l.align - 1) / l.align * l.align;
        if (&d->fields.items[i] == f) return at > INT32_MAX ? -1 : (int)at;
        at += l.size;
    }
    return -1;
}

// ---------------------------------------------------------------------------
// A query's loop over a world's tables

typedef struct ix_query {
    const param *q, *selection;
    const decl *row;
    const char *world;     // The world's pointer, as C
    int binding[INDEX_KEYS_MOST]; // The query binding each key is in (its place in q->query)
    int lane_lo[INDEX_KEYS_MOST], lane_hi[INDEX_KEYS_MOST]; // ...and the lanes of its component holding it
    int filter_binding[INDEX_EXACT_MOST]; // Same for constant exact-key filters
    int filter_lane_lo[INDEX_EXACT_MOST], filter_lane_hi[INDEX_EXACT_MOST];
    // The keys are in a `previous` binding: the index is of the tables the tick kept (previous_codegen.inc), which
    // nothing changes while its systems run, so it's checked once a tick's run and searched with no lock after
    bool before;
    loop_layouts layouts;  // Which of its archetypes have a body between them
} ix_query;

// The table of archetype `a` an index of the query is made from, as C.
static const char *ix_table(const ix_query *x, const int a)
{
    return x->before ? layout_previous(&x->layouts, x->world, a) : layout_table(&x->layouts, x->world, a);
}

// The binding a key/filter path starts with, and the bytes of its component it occupies (off, size: -1 unknown).
static int ix_path_binding(const ix_query *x, const expr *path, const int comp, int *off, int *size)
{
    // The path's members from the row: the row's field (a binding), then fields of its component and inside
    const expr *members[32];
    int n = 0;
    for (const expr *e = path; e && e->kind == E_MEMBER && n < 32; e = e->object) members[n++] = e;
    if (n == 0 || n == 32 || !members[n - 1]->field) return -1;
    const field *rowfield = members[n - 1]->field;
    int binding = -1;
    for (int i = 0, f = 1; i < x->q->query.count; i++) {
        const param *p = &x->q->query.items[i];
        if (!param_binding(p)) continue;
        const field *value = &x->row->fields.items[f++];
        if (value == rowfield || str_eq(value->name, rowfield->name)) binding = i;
    }
    if (binding < 0) return -1;
    *off = 0;
    for (int k = n - 2; k >= 0 && *off >= 0; k--) {
        const expr *m = members[k];
        const type ot = m->object->type;
        const int at = m->field ? ix_field_offset(ot.decl, m->field) : -1;
        *off = at < 0 ? -1 : *off + at;
    }
    const type kt = comp >= 0 ? type_scalar(path->type) : path->type;
    *size = type_layout(kt).size;
    if (*off >= 0 && comp >= 0) *off += comp * *size;
    return binding;
}

static bool ix_lane_seen(const ix_query *x, const loop_index *plan, const bool is_filter, const int idx, const int b, const int l)
{
    const int key_end = is_filter ? plan->count : idx;
    for (int j = 0; j < key_end; j++) {
        if (x->binding[j] == b && x->lane_lo[j] <= l && l <= x->lane_hi[j]) return true;
    }
    if (is_filter) {
        for (int j = 0; j < idx; j++) {
            if (x->filter_binding[j] == b && x->filter_lane_lo[j] <= l && l <= x->filter_lane_hi[j]) return true;
        }
    }
    return false;
}

// A table chunk's columns as its rows are read for an index: purr_qe, the entity's; purr_qpres<c>, the presence
// bytes the query's filters read; purr_xcol<binding>_<lane>, the lanes holding the keys and constant filters, and
// no other: the rest of a wide component is neither looked up nor copied
static void gen_ix_chunk_columns(gen *g, const ix_query *x, const loop_index *plan, const int a)
{
    sb *o = &g->c;
    line(g, o, "const purr_entity *purr_qe = purr_table_column(purr_qt, %s, purr_qc, 0);", layout_columns(&x->layouts, a));
    for (int c = 0; c < g->prog->components.count; c++) {
        if (!comp_sparse(g, c) || !arch_stores(g, a, c)) continue;
        if (!mask_has(x->selection->query_need_mask, c) && !mask_has(x->selection->query_without_mask, c)) continue;
        line(g, o, "const uint8_t *purr_qpres%d = purr_table_column(purr_qt, %s, purr_qc, %s);", c, layout_columns(&x->layouts, a),
             layout_presence(&x->layouts, a, c));
    }
    for (int k = 0; k < plan->count; k++) {
        const int b = x->binding[k];
        const decl *comp = x->q->query.items[b].type.decl;
        for (int l = x->lane_lo[k]; l <= x->lane_hi[k]; l++) {
            if (ix_lane_seen(x, plan, false, k, b, l)) continue;
            line(g, o, "const uint8_t *const purr_xcol%d_%d = purr_table_column(purr_qt, %s, purr_qc, %s);", b, l,
                 layout_columns(&x->layouts, a), layout_column(&x->layouts, a, comp->index, l));
        }
    }
    for (int f = 0; f < plan->filter_count; f++) {
        const int b = x->filter_binding[f];
        const decl *comp = x->q->query.items[b].type.decl;
        for (int l = x->filter_lane_lo[f]; l <= x->filter_lane_hi[f]; l++) {
            if (ix_lane_seen(x, plan, true, f, b, l)) continue;
            line(g, o, "const uint8_t *const purr_xcol%d_%d = purr_table_column(purr_qt, %s, purr_qc, %s);", b, l,
                 layout_columns(&x->layouts, a), layout_column(&x->layouts, a, comp->index, l));
        }
    }
}

// Evaluates constant exact-key filters on row `purr_qi` into `const bool <var>`, reading only filter lanes.
static void gen_ix_row_filter(gen *g, const ix_query *x, const loop_index *plan, const char *var)
{
    if (plan->filter_count <= 0) return;
    sb *o = &g->c;
    line(g, o, "struct {");
    g->indent++;
    for (int i = 0; i < x->row->fields.count; i++) {
        const field *f = &x->row->fields.items[i];
        line(g, o, "%s %s;", c_type(f->type), field_cname(f));
    }
    g->indent--;
    line(g, o, "} purr_xfrow;");
    for (int i = 0, fidx = 1; i < x->q->query.count; i++) {
        const param *p = &x->q->query.items[i];
        if (!param_binding(p)) continue;
        const field *value = &x->row->fields.items[fidx++];
        const int width = comp_width(p->type.decl);
        for (int f = 0; f < plan->filter_count; f++) {
            if (x->filter_binding[f] != i) continue;
            for (int l = x->filter_lane_lo[f]; l <= x->filter_lane_hi[f]; l++) {
                bool before = false;
                for (int j = 0; j < f; j++) before |= x->filter_binding[j] == i && x->filter_lane_lo[j] <= l && l <= x->filter_lane_hi[j];
                if (before) continue;
                line(g, o, "memcpy((uint8_t *)&purr_xfrow.%s + %d, purr_xcol%d_%d + (size_t)purr_qi * %d, %d);",
                     field_cname(value), l * width, i, l, width, width);
            }
        }
    }
    indent(g, o);
    sb_printf(o, "const bool %s = ", var);
    for (int f = 0; f < plan->filter_count; f++) {
        const index_filter *flt = &plan->filters[f];
        if (f > 0) sb_put(o, " && ");
        sb_put(o, "(int64_t)(");
        ix_path_text(o, flt->path, "purr_xfrow");
        if (flt->comp >= 0) sb_printf(o, ".%c", "xyzw"[flt->comp & 3]);
        if (flt->value == INT64_MIN) sb_put(o, ") == (-9223372036854775807ll - 1ll)");
        else sb_printf(o, ") == %lldll", (long long)flt->value);
    }
    sb_put(o, ";\n");
}

// Row purr_qi's keys, from those columns: purr_xwhole and purr_xkey (gen_ix_keys)
static void gen_ix_row_keys(gen *g, const ix_query *x, const loop_index *plan)
{
    sb *o = &g->c;
    line(g, o, "struct {");
    g->indent++;
    for (int i = 0; i < x->row->fields.count; i++) {
        const field *f = &x->row->fields.items[i];
        line(g, o, "%s %s;", c_type(f->type), field_cname(f));
    }
    g->indent--;
    line(g, o, "} purr_xrow;");
    for (int i = 0, f = 1; i < x->q->query.count; i++) {
        const param *p = &x->q->query.items[i];
        if (!param_binding(p)) continue;
        const field *value = &x->row->fields.items[f++];
        const int width = comp_width(p->type.decl);
        for (int k = 0; k < plan->count; k++) {
            if (x->binding[k] != i) continue;
            for (int l = x->lane_lo[k]; l <= x->lane_hi[k]; l++) {
                bool before = false;
                for (int j = 0; j < k; j++) before |= x->binding[j] == i && x->lane_lo[j] <= l && l <= x->lane_hi[j];
                if (before) continue;
                line(g, o, "memcpy((uint8_t *)&purr_xrow.%s + %d, purr_xcol%d_%d + (size_t)purr_qi * %d, %d);",
                     field_cname(value), l * width, i, l, width, width);
            }
        }
    }
    gen_ix_keys(g, plan, "purr_xrow");
}

// The rows of each admitted table, in the loop's order, those a query's filters let through, each added to the
// index purr_xi by its keys
static void gen_ix_query_rows(gen *g, const ix_query *x, const loop_index *plan)
{
    sb *o = &g->c;
    gen_layouts_walk(g, &x->layouts);
    for (int a = 0; a < g->prog->archetypes.count; a++) {
        if (!layouts_body(&x->layouts, a)) continue;
        gen_layouts_table(g, &x->layouts, a);
        line(g, o, "const purr_table *purr_qt = %s;", ix_table(x, a));
        line(g, o, "for (uint32_t purr_qc = 0; purr_qc < purr_qt->chunks; purr_qc++) {");
        g->indent++;
        line(g, o, "const uint32_t purr_qn = purr_table_rows(purr_qt, %d, purr_qc);", arch_shift(g, a));
        gen_ix_chunk_columns(g, x, plan, a);
        line(g, o, "for (uint32_t purr_qi = 0; purr_qi < purr_qn; purr_qi++) {");
        g->indent++;
        line(g, o, "if (purr_row_gone(&purr_qe[purr_qi])) continue;");
        for (int c = 0; c < g->prog->components.count; c++) {
            if (!comp_sparse(g, c) || !arch_stores(g, a, c)) continue;
            if (mask_has(x->selection->query_need_mask, c)) line(g, o, "if (!purr_qpres%d[purr_qi]) continue;", c);
            else if (mask_has(x->selection->query_without_mask, c)) line(g, o, "if (purr_qpres%d[purr_qi]) continue;", c);
        }
        if (plan->filter_count > 0) {
            gen_ix_row_filter(g, x, plan, "purr_xmatch");
            line(g, o, "if (!purr_xmatch) continue;");
        }
        line(g, o, "const uint64_t purr_xord = (uint64_t)%s << 32 | (uint64_t)((purr_qc << %d) + purr_qi);", layout_number(&x->layouts, a), arch_shift(g, a));
        gen_ix_row_keys(g, x, plan);
        gen_ix_add(g, plan, "purr_xi", "purr_xord");
        g->indent--;
        line(g, o, "}");
        g->indent--;
        line(g, o, "}");
        gen_layouts_tabled(g, &x->layouts);
    }
    gen_layouts_walked(g, &x->layouts);
}

// The columns of a table chunk a followed index reads, in the order of its facts after the chunk's rows: the
// entity column, the presence bytes the query's filters read, and the lanes holding the keys, each once. Their
// numbers in `cols` (NULL: only counted); how many
static int ix_chunk_cols(const gen *g, const ix_query *x, const loop_index *plan, const int a, const char **cols, int *widths)
{
    int n = 0;
    if (cols) cols[n] = "0", widths[n] = 0; // The entity's: sizeof(purr_entity)
    n++;
    for (int c = 0; c < g->prog->components.count; c++) {
        if (!comp_sparse(g, c) || !arch_stores(g, a, c)) continue;
        if (!mask_has(x->selection->query_need_mask, c) && !mask_has(x->selection->query_without_mask, c)) continue;
        if (cols) cols[n] = layout_presence(&x->layouts, a, c), widths[n] = 1;
        n++;
    }
    for (int k = 0; k < plan->count; k++) {
        const int b = x->binding[k];
        const decl *comp = x->q->query.items[b].type.decl;
        for (int l = x->lane_lo[k]; l <= x->lane_hi[k]; l++) {
            if (ix_lane_seen(x, plan, false, k, b, l)) continue;
            if (cols) cols[n] = layout_column(&x->layouts, a, comp->index, l), widths[n] = comp_width(comp);
            n++;
        }
    }
    for (int f = 0; f < plan->filter_count; f++) {
        const int b = x->filter_binding[f];
        const decl *comp = x->q->query.items[b].type.decl;
        for (int l = x->filter_lane_lo[f]; l <= x->filter_lane_hi[f]; l++) {
            if (ix_lane_seen(x, plan, true, f, b, l)) continue;
            if (cols) cols[n] = layout_column(&x->layouts, a, comp->index, l), widths[n] = comp_width(comp);
            n++;
        }
    }
    return n;
}

// Picks a single-lane constant filter suitable for filter-first follow scanning, returning its column index in
// purr_xcols (exact match to ix_chunk_cols order) and lane geometry, or false if none qualifies.
static bool ix_pick_fast_filter(const gen *g, const ix_query *x, const loop_index *plan, const int a,
                                int *fcol_out, int *fwidth_out, int *fsize_out, int *fsub_out, uint32_t *fval_out)
{
    if (plan->filter_count <= 0) return false;
    int best_f = -1, best_w = 0, best_sz = 0, best_sub = 0;
    uint32_t best_val = 0;
    for (int pass = 0; pass < 2 && best_f < 0; pass++) {
        for (int f = 0; f < plan->filter_count; f++) {
            const index_filter *flt = &plan->filters[f];
            if ((pass == 0) != (flt->value != 0)) continue; // Prefer non-zero constant filter (enables word zero-skip)
            if (x->filter_lane_lo[f] != x->filter_lane_hi[f]) continue;
            int off = -1, size = -1;
            const int b = ix_path_binding(x, flt->path, flt->comp, &off, &size);
            if (b != x->filter_binding[f] || off < 0 || (size != 1 && size != 4)) continue;
            const decl *comp = x->q->query.items[b].type.decl;
            const int w = comp_width(comp);
            if (!((w == 1 && size == 1) || (w == 4 && (size == 1 || size == 4)))) continue;
            const int sub = off % w;
            if (sub + size > w || off / w != x->filter_lane_lo[f]) continue;
            const type ft = flt->comp >= 0 ? type_scalar(flt->path->type) : flt->type;
            uint32_t val = 0;
            if (size == 1) {
                if (ft.kind == TY_BOOL) {
                    if (flt->value != 0 && flt->value != 1) continue;
                    val = (uint32_t)flt->value;
                } else if (ft.kind == TY_BYTE || (ft.kind == TY_ENUM && ft.decl && ft.decl->width == 1)) {
                    if (flt->value < 0 || flt->value > 255) continue;
                    val = (uint32_t)flt->value;
                } else continue;
            } else {
                if (ft.kind == TY_INT || (ft.kind == TY_ENUM && ft.decl && ft.decl->width == 4)) {
                    if (flt->value < INT32_MIN || flt->value > INT32_MAX) continue;
                    val = (uint32_t)(int32_t)flt->value;
                } else if (ft.kind == TY_CHAR) {
                    if (flt->value < 0 || flt->value > (int64_t)UINT32_MAX) continue;
                    val = (uint32_t)flt->value;
                } else continue;
            }
            best_f = f;
            best_w = w;
            best_sz = size;
            best_sub = sub;
            best_val = val;
            break;
        }
    }
    if (best_f < 0) return false;
    // Replay ix_chunk_cols order to find the exact index of (best_b, best_l) in purr_xcols[].
    const int best_b = x->filter_binding[best_f], best_l = x->filter_lane_lo[best_f];
    int col = 1; // 0 is entity
    for (int c = 0; c < g->prog->components.count; c++) {
        if (!comp_sparse(g, c) || !arch_stores(g, a, c)) continue;
        if (!mask_has(x->selection->query_need_mask, c) && !mask_has(x->selection->query_without_mask, c)) continue;
        col++;
    }
    for (int k = 0; k < plan->count; k++) {
        const int b = x->binding[k];
        for (int l = x->lane_lo[k]; l <= x->lane_hi[k]; l++) {
            if (ix_lane_seen(x, plan, false, k, b, l)) continue;
            if (b == best_b && l == best_l) {
                *fcol_out = col;
                *fwidth_out = best_w;
                *fsize_out = best_sz;
                *fsub_out = best_sub;
                *fval_out = best_val;
                return true;
            }
            col++;
        }
    }
    for (int f = 0; f < plan->filter_count; f++) {
        const int b = x->filter_binding[f];
        for (int l = x->filter_lane_lo[f]; l <= x->filter_lane_hi[f]; l++) {
            if (ix_lane_seen(x, plan, true, f, b, l)) continue;
            if (b == best_b && l == best_l) {
                *fcol_out = col;
                *fwidth_out = best_w;
                *fsize_out = best_sz;
                *fsub_out = best_sub;
                *fval_out = best_val;
                return true;
            }
            col++;
        }
    }
    return false;
}

static uint64_t ix_query_plan(const gen *g, const ix_query *x, const loop_index *plan);

// A query's index that follows its tables (an exact key's): each table chunk whose rows or pages aren't the ones
// the site has is taken in, row by row where the pages differ, and the rest left (purr_ix_follow, above). The
// index to search is purr_xf.ix once this has run
static void gen_ix_query_follow(gen *g, const ix_query *x, const loop_index *plan)
{
    sb *o = &g->c;
    line(g, o, "purr_ix_follow purr_xf = purr_ix_follow_begin(purr_xs, %lluull, %du, %du, %s);",
         (unsigned long long)ix_query_plan(g, x, plan), plan->exact, ix_doubles(plan),
         plan->filter_count ? "8u" : "purr_xrows");
    line(g, o, "do {");
    g->indent++;
    gen_layouts_walk(g, &x->layouts);
    for (int a = 0; a < g->prog->archetypes.count; a++) {
        if (!layouts_body(&x->layouts, a)) continue;
        const int shift = arch_shift(g, a);
        const int n = ix_chunk_cols(g, x, plan, a, NULL, NULL);
        const char **cols = arena_alloc((size_t)n * sizeof *cols);
        int *widths = arena_alloc((size_t)n * sizeof *widths);
        ix_chunk_cols(g, x, plan, a, cols, widths);
        gen_layouts_table(g, &x->layouts, a);
        line(g, o, "const purr_table *purr_qt = %s;", ix_table(x, a));
        line(g, o, "const uint32_t purr_xcs = purr_ix_follow_table(&purr_xf, purr_qt->chunks);");
        line(g, o, "for (uint32_t purr_qc = 0; purr_qc < purr_xcs; purr_qc++) {");
        g->indent++;
        line(g, o, "const uint64_t purr_xg = (uint64_t)%s << 32 | (uint64_t)purr_qc << %d; // Its rows' ordinals start here", layout_number(&x->layouts, a), shift);
        line(g, o, "if (purr_qc >= purr_qt->chunks) { // The table has no such chunk any more");
        g->indent++;
        line(g, o, "if (purr_xf.frozen) purr_ix_follow_thaw(&purr_xf); // Others hold the index: a copy of the site's own");
        line(g, o, "purr_ix_follow_gone(&purr_xf, %du);", n + 1);
        line(g, o, "purr_index_group(purr_xf.ix, purr_xg, 1u);");
        line(g, o, "purr_index_clear(purr_xf.ix);");
        line(g, o, "continue;");
        g->indent--;
        line(g, o, "}");
        line(g, o, "purr_page *const *purr_xp = purr_qt->pages + (size_t)purr_qc * (%s)->count;", layout_columns(&x->layouts, a));
        line(g, o, "const uint32_t purr_qn = purr_table_rows(purr_qt, %d, purr_qc);", shift);
        line(g, o, "const bool purr_xhole = purr_qt->holes != 0u && purr_qt->chunk_holes[purr_qc] != 0u;");
        indent(g, o);
        sb_printf(o, "const uint64_t purr_xfact[%d] = {(uint64_t)purr_qn | ((uint64_t)purr_xhole << 32)", n + 1);
        for (int i = 0; i < n; i++) sb_printf(o, ", (uint64_t)(uintptr_t)purr_xp[%s]", cols[i]);
        sb_put(o, "};\n");
        line(g, o, "if (!purr_ix_follow_chunk(&purr_xf, purr_xfact, %du)) continue;", n + 1);
        line(g, o, "bool purr_xnamed = false; // The index told which group its next entries are in");
        // The rows that differ from what the site held of the chunk; past the fewer of its rows then and now, all
        line(g, o, "const purr_ix_column purr_xcols[%d] = {", n);
        g->indent++;
        for (int i = 0; i < n; i++) {
            sb width = {0};
            if (i == 0) sb_put(&width, "(uint32_t)sizeof(purr_entity)");
            else sb_printf(&width, "%du", widths[i]);
            line(g, o, "{purr_xf.pages ? purr_page_data(purr_xf.pages[%d]) : NULL, purr_page_data(purr_xp[%s]), %s}%s", i, cols[i],
                 width.data, i + 1 < n ? "," : "");
        }
        g->indent--;
        line(g, o, "};");
        line(g, o, "const uint32_t purr_xmost = purr_xf.was > purr_qn ? purr_xf.was : purr_qn;");
        line(g, o, "const bool purr_xchk_holes = purr_xf.was_holes || purr_xhole;");
        gen_ix_chunk_columns(g, x, plan, a);
        line(g, o, "const uint32_t purr_xspan = purr_qc == 0u && purr_qt->chunks == 1u ? (purr_xmost > purr_qt->last_room ? purr_xmost : purr_qt->last_room) : %uu;", 1u << shift);
        const bool dense_inline = plan->exact == 1 && ix_doubles(plan) == 0;
        if (dense_inline) {
            line(g, o, "purr_index_dense_edit purr_xde = {0};");
            line(g, o, "int32_t purr_xdlive = 0;");
            line(g, o, "uint64_t purr_xdchg = 0u;");
        }
        int fcol = 0, fwidth = 0, fsize = 0, fsub = 0;
        uint32_t fval = 0;
        if (ix_pick_fast_filter(g, x, plan, a, &fcol, &fwidth, &fsize, &fsub, &fval)) {
            line(g, o, "for (uint32_t purr_qi = purr_ix_differs_flt(purr_xcols, %du, %du, %du, %du, %du, %uu, 0u, purr_xf.was, purr_qn, purr_xchk_holes); purr_qi < purr_xmost;",
                 n, fcol, fwidth, fsize, fsub, fval);
            line(g, o, "     purr_qi = purr_ix_differs_flt(purr_xcols, %du, %du, %du, %du, %du, %uu, purr_qi + 1u, purr_xf.was, purr_qn, purr_xchk_holes)) {",
                 n, fcol, fwidth, fsize, fsub, fval);
        } else if (n == 2 && widths[1] == 4) {
            line(g, o, "const uint32_t purr_xboth = purr_xf.was < purr_qn ? purr_xf.was : purr_qn;");
            line(g, o, "const bool purr_xu32 = !purr_xchk_holes;");
            line(g, o, "const uint8_t *const purr_xkw = purr_xcols[1].was, *const purr_xki = purr_xcols[1].is;");
            line(g, o, "const bool purr_xksame = purr_xu32 && purr_xkw == purr_xki;");
            line(g, o, "for (uint32_t purr_qi = purr_xksame ? purr_xboth : (purr_xu32 ? purr_ix_differs_u32(purr_xkw, purr_xki, 0u, purr_xboth) : purr_ix_differs(purr_xcols, 2u, 0u, purr_xboth, true)); purr_qi < purr_xmost;");
            line(g, o, "     purr_qi = purr_qi + 1u < purr_xboth ? (purr_xu32 ? purr_ix_differs_u32(purr_xkw, purr_xki, purr_qi + 1u, purr_xboth) : purr_ix_differs(purr_xcols, 2u, purr_qi + 1u, purr_xboth, true)) : purr_qi + 1u) {");
        } else {
            line(g, o, "const uint32_t purr_xboth = purr_xf.was < purr_qn ? purr_xf.was : purr_qn;");
            line(g, o, "for (uint32_t purr_qi = purr_ix_differs(purr_xcols, %du, 0u, purr_xboth, purr_xchk_holes); purr_qi < purr_xmost;", n);
            line(g, o, "     purr_qi = purr_qi + 1u < purr_xboth ? purr_ix_differs(purr_xcols, %du, purr_qi + 1u, purr_xboth, purr_xchk_holes) : purr_qi + 1u) {", n);
        }
        g->indent++;
        // No entry for a row past the chunk's rows, a hole, or one the query's/constant filters keep out.
        // Skip thawing and group creation altogether when an excluded row isn't in the index.
        indent(g, o);
        sb_put(o, "bool purr_xdrop = purr_qi >= purr_qn || (__builtin_expect(purr_xhole, 0) && purr_row_gone(&purr_qe[purr_qi]))");
        for (int c = 0; c < g->prog->components.count; c++) {
            if (!comp_sparse(g, c) || !arch_stores(g, a, c)) continue;
            if (mask_has(x->selection->query_need_mask, c)) sb_printf(o, " || !purr_qpres%d[purr_qi]", c);
            else if (mask_has(x->selection->query_without_mask, c)) sb_printf(o, " || purr_qpres%d[purr_qi]", c);
        }
        sb_put(o, ";\n");
        if (plan->filter_count > 0) {
            line(g, o, "if (!purr_xdrop) {");
            g->indent++;
            gen_ix_row_filter(g, x, plan, "purr_xmatch");
            line(g, o, "if (!purr_xmatch) purr_xdrop = true;");
            g->indent--;
            line(g, o, "}");
        }
        line(g, o, "if (purr_xdrop) {");
        g->indent++;
        if (dense_inline) {
            line(g, o, "if (purr_xnamed && purr_xde.places) {");
            g->indent++;
            line(g, o, "if (purr_qi >= purr_xde.group_span || purr_xde.places[purr_xde.group_base + purr_qi].state == 0u) continue;");
            line(g, o, "PURR_IX_STAT(5, 1);");
            line(g, o, "purr_index_dense_drop_in(&purr_xde, purr_qi, &purr_xdlive, &purr_xdchg);");
            line(g, o, "continue;");
            g->indent--;
            line(g, o, "}");
            line(g, o, "if (!purr_index_has(purr_xf.ix, purr_xg, purr_qi)) continue;");
            line(g, o, "if (purr_xf.frozen) purr_ix_follow_thaw(&purr_xf);");
            line(g, o, "if (!purr_xnamed) { purr_xde = purr_index_group_edit(purr_xf.ix, purr_xg, purr_xspan); purr_xnamed = true; }");
            line(g, o, "PURR_IX_STAT(5, 1);");
            line(g, o, "if (purr_xde.places) purr_index_dense_drop_in(&purr_xde, purr_qi, &purr_xdlive, &purr_xdchg);");
            line(g, o, "else purr_index_drop(purr_xf.ix, purr_xg + purr_qi);");
            line(g, o, "continue;");
        } else {
            line(g, o, "if (!purr_index_has(purr_xf.ix, purr_xg, purr_qi)) continue;");
            line(g, o, "if (purr_xf.frozen) purr_ix_follow_thaw(&purr_xf);");
            line(g, o, "if (!purr_xnamed) purr_index_group(purr_xf.ix, purr_xg, purr_xspan);");
            line(g, o, "purr_xnamed = true;");
            line(g, o, "PURR_IX_STAT(5, 1);");
            line(g, o, "purr_index_drop(purr_xf.ix, purr_xg + purr_qi);");
            line(g, o, "continue;");
        }
        g->indent--;
        line(g, o, "}");
        line(g, o, "if (purr_xf.frozen) purr_ix_follow_thaw(&purr_xf); // Others hold the index: a copy of the site's own takes this row");
        if (dense_inline) {
            line(g, o, "if (!purr_xnamed) { purr_xde = purr_index_group_edit(purr_xf.ix, purr_xg, purr_xspan); purr_xnamed = true; }");
        } else {
            line(g, o, "if (!purr_xnamed) purr_index_group(purr_xf.ix, purr_xg, purr_xspan);");
            line(g, o, "purr_xnamed = true;");
        }
        line(g, o, "const uint64_t purr_xord = purr_xg + purr_qi;");
        line(g, o, "PURR_IX_STAT(5, 1);");
        gen_ix_row_keys(g, x, plan);
        if (dense_inline) {
            line(g, o, "if (!purr_xde.places || !purr_index_dense_put_in(&purr_xde, purr_qi, purr_xord, purr_xwhole[0], &purr_xdlive, &purr_xdchg)) {");
            g->indent++;
            line(g, o, "if (purr_xdchg) { purr_index_dense_note(purr_xf.ix, purr_xdlive, purr_xdchg); purr_xdlive = 0; purr_xdchg = 0u; }");
            line(g, o, "purr_index_put(purr_xf.ix, purr_xwhole, purr_xkey, purr_xord);");
            line(g, o, "if (purr_xde.places) purr_xde = purr_index_group_edit(purr_xf.ix, purr_xg, purr_xspan);");
            g->indent--;
            line(g, o, "}");
        } else {
            line(g, o, "purr_index_put(purr_xf.ix, purr_xwhole, purr_xkey, purr_xord);");
        }
        g->indent--;
        line(g, o, "}");
        if (dense_inline) line(g, o, "if (purr_xdchg) purr_index_dense_note(purr_xf.ix, purr_xdlive, purr_xdchg);");
        line(g, o, "purr_ix_follow_taken(&purr_xf, %du);", n + 1);
        g->indent--;
        line(g, o, "}");
        gen_layouts_tabled(g, &x->layouts);
    }
    gen_layouts_walked(g, &x->layouts);
    g->indent--;
    line(g, o, "} while (purr_ix_follow_end(&purr_xf));");
}

// What the index of a query's rows is made from, in the order it's checked.
static void gen_ix_query_facts(gen *g, const ix_query *x, const loop_index *plan)
{
    sb *o = &g->c;
    gen_layouts_walk(g, &x->layouts);
    for (int a = 0; a < g->prog->archetypes.count; a++) {
        if (!layouts_body(&x->layouts, a)) continue;
        gen_layouts_table(g, &x->layouts, a);
        line(g, o, "const purr_table *purr_qt = %s;", ix_table(x, a));
        line(g, o, "purr_ix_num(&purr_xw, purr_qt->chunks);");
        line(g, o, "for (uint32_t purr_qc = 0; purr_qc < purr_qt->chunks; purr_qc++) {");
        g->indent++;
        line(g, o, "purr_page *const *purr_xp = purr_qt->pages + (size_t)purr_qc * (%s)->count;", layout_columns(&x->layouts, a));
        line(g, o, "purr_ix_num(&purr_xw, purr_table_rows(purr_qt, %d, purr_qc));", arch_shift(g, a));
        line(g, o, "purr_ix_page(&purr_xw, purr_xp[0]);");
        for (int c = 0; c < g->prog->components.count; c++) {
            if (!comp_sparse(g, c) || !arch_stores(g, a, c)) continue;
            if (!mask_has(x->selection->query_need_mask, c) && !mask_has(x->selection->query_without_mask, c)) continue;
            line(g, o, "purr_ix_page(&purr_xw, purr_xp[%s]);", layout_presence(&x->layouts, a, c));
        }
        for (int k = 0; k < plan->count; k++) {
            const decl *comp = x->q->query.items[x->binding[k]].type.decl;
            for (int l = x->lane_lo[k]; l <= x->lane_hi[k]; l++) {
                line(g, o, "purr_ix_page(&purr_xw, purr_xp[%s]);", layout_column(&x->layouts, a, comp->index, l));
            }
        }
        for (int f = 0; f < plan->filter_count; f++) {
            const decl *comp = x->q->query.items[x->filter_binding[f]].type.decl;
            for (int l = x->filter_lane_lo[f]; l <= x->filter_lane_hi[f]; l++) {
                line(g, o, "purr_ix_page(&purr_xw, purr_xp[%s]);", layout_column(&x->layouts, a, comp->index, l));
            }
        }
        g->indent--;
        line(g, o, "}");
        gen_layouts_tabled(g, &x->layouts);
    }
    gen_layouts_walked(g, &x->layouts);
}

// Canonical key description independent of the query's local binding parameter name, so loops in different
// systems querying the same component/fields share one site.
static const char *ix_key_plan_text(const ix_query *x, const loop_index *plan, const int k)
{
    const index_key *key = &plan->keys[k];
    const expr *members[32];
    int n = 0;
    for (const expr *e = key->path; e && e->kind == E_MEMBER && n < 32; e = e->object) members[n++] = e;
    sb b = {0};
    sb_put(&b, k < plan->exact ? "i:" : "d:");
    if (n > 0 && n < 32) {
        const decl *comp = x->q->query.items[x->binding[k]].type.decl;
        sb_put(&b, type_cname(comp));
        for (int i = n - 2; i >= 0; i--) {
            if (members[i]->field) sb_printf(&b, ".%s", field_cname(members[i]->field));
        }
        if (key->comp >= 0) sb_printf(&b, ".%c", "xyzw"[key->comp & 3]);
    } else {
        sb_put(&b, ix_key_text(plan, k, "r"));
    }
    return b.data;
}

static const char *ix_filter_plan_text(const ix_query *x, const loop_index *plan, const int f)
{
    const index_filter *flt = &plan->filters[f];
    const expr *members[32];
    int n = 0;
    for (const expr *e = flt->path; e && e->kind == E_MEMBER && n < 32; e = e->object) members[n++] = e;
    sb b = {0};
    sb_put(&b, "f:");
    if (n > 0 && n < 32) {
        const decl *comp = x->q->query.items[x->filter_binding[f]].type.decl;
        sb_put(&b, type_cname(comp));
        for (int i = n - 2; i >= 0; i--) {
            if (members[i]->field) sb_printf(&b, ".%s", field_cname(members[i]->field));
        }
        if (flt->comp >= 0) sb_printf(&b, ".%c", "xyzw"[flt->comp & 3]);
    }
    sb_printf(&b, "=%lld", (long long)flt->value);
    return b.data;
}

// The site's plan: what its code reads, which a reload that keeps the cache may have changed.
static const char *ix_query_plan_text(const gen *g, const ix_query *x, const loop_index *plan)
{
    sb d = {0};
    // (One of the tick's start or of the match's world is the same index whichever code asks: ix_site_shared shares it)
    sb_printf(&d, "query %s %d %d %d", x->before ? "as the tick started" : x->world, plan->count, plan->exact, plan->filter_count);
    for (int a = 0; a < g->prog->archetypes.count; a++) {
        if (!query_admits(g, x->selection, a)) continue;
        sb_printf(&d, " [%d %s %d %d", a, arch_name(g, a), arch_shift(g, a), arch_column_count(g, a));
        for (int c = 0; c < g->prog->components.count; c++) {
            if (!comp_sparse(g, c) || !arch_stores(g, a, c)) continue;
            if (mask_has(x->selection->query_need_mask, c)) sb_printf(&d, " +%d", arch_presence(g, a, c));
            else if (mask_has(x->selection->query_without_mask, c)) sb_printf(&d, " -%d", arch_presence(g, a, c));
        }
        for (int k = 0; k < plan->count; k++) {
            const decl *comp = x->q->query.items[x->binding[k]].type.decl;
            sb_printf(&d, " %s@%d:%d-%d %s", type_cname(comp), arch_column(g, a, comp->index), x->lane_lo[k], x->lane_hi[k],
                      ix_key_plan_text(x, plan, k));
        }
        for (int f = 0; f < plan->filter_count; f++) {
            const decl *comp = x->q->query.items[x->filter_binding[f]].type.decl;
            sb_printf(&d, " %s@%d:%d-%d %s", type_cname(comp), arch_column(g, a, comp->index), x->filter_lane_lo[f], x->filter_lane_hi[f],
                      ix_filter_plan_text(x, plan, f));
        }
        sb_put(&d, "]");
    }
    return d.data;
}

// Whether an earlier system in the tick could mutate any component/filter column read by `x`'s index.
static bool ix_system_writes_query(const gen *g, const decl *earlier, const ix_query *x, const loop_index *plan)
{
    if (!earlier) return true;
    if (earlier->extern_system || earlier->starts_tasks) return true;
    for (int i = 0; i < earlier->params.count; i++) {
        const param *p = &earlier->params.items[i];
        if (p->mode != PARAM_MUT || p->type.kind != TY_COMPONENT || !p->type.decl) continue;
        const int ci = p->type.decl->index;
        for (int k = 0; k < plan->count; k++) {
            if (x->q->query.items[x->binding[k]].type.decl->index == ci) return true;
        }
        for (int f = 0; f < plan->filter_count; f++) {
            if (x->q->query.items[x->filter_binding[f]].type.decl->index == ci) return true;
        }
        if (comp_sparse(g, ci) && (mask_has(x->selection->query_need_mask, ci) || mask_has(x->selection->query_without_mask, ci))) {
            return true;
        }
    }
    for (int i = 0; i < earlier->world_uses.count; i++) {
        const world_use *u = &earlier->world_uses.items[i];
        if (!u->writes) continue;
        if (!u->component) return true;
        const int ci = u->component->index;
        for (int k = 0; k < plan->count; k++) {
            if (x->q->query.items[x->binding[k]].type.decl->index == ci) return true;
        }
        for (int f = 0; f < plan->filter_count; f++) {
            if (x->q->query.items[x->filter_binding[f]].type.decl->index == ci) return true;
        }
        if (comp_sparse(g, ci) && (mask_has(x->selection->query_need_mask, ci) || mask_has(x->selection->query_without_mask, ci))) {
            return true;
        }
    }
    return false;
}

// Read-phase number for a shared match-query site in the current system: systems with no intervening writer
// share the same phase (lock-free concurrent reads); any intervening writer advances the phase.
static uint32_t ix_query_phase(const gen *g, const ix_query *x, const loop_index *plan)
{
    if (x->before) return 1u;
    const decl *sys = g->code;
    if (!sys || sys->kind != DECL_SYSTEM || sys->is_handler || sys->is_view || sys->is_local) return 0u;
    uint32_t phase = 2u;
    for (int i = 0; i < g->prog->systems.count; i++) {
        const decl *earlier = g->prog->systems.items[i];
        if (earlier == sys) break;
        if (ix_system_writes_query(g, earlier, x, plan)) phase++;
    }
    return phase;
}

static uint64_t ix_query_plan(const gen *g, const ix_query *x, const loop_index *plan)
{
    return ix_hash(ix_query_plan_text(g, x, plan));
}

static void gen_query_fresh(gen *g, const param *q, const char *name);
static void gen_query_walk(gen *g, const stmt *s, const char *gather);

// The loop went through its index: gen_stmt checks every planned loop did (ix_check).
static void ix_used(gen *g, const stmt *s)
{
    vec_push(g->ix_used, s);
}

// After the hits are found: the cleanup that frees them however the loop is left, pushed as a container. Returns
// the container count the loop's target starts with.
static int ix_hits_open(gen *g, const char *hits, sb *cleanup)
{
    sb_printf(cleanup, "purr_index_hits_release(&%s);", hits);
    const gen_open open = {.cleanup = cleanup->data};
    vec_push(g->containers, open);
    return g->containers.count;
}

// purr_xs->ordered: 0 = not ordered, 1 = verified ordered by purr_ix_table_ordered, 2 = trivial (live <= 1)
static void gen_ix_ordered(gen *g, const ix_query *x)
{
    sb *o = &g->c;
    line(g, o, "    if (purr_index_count(purr_xi) <= 1u) {");
    line(g, o, "        purr_xs->ordered = 2u;");
    line(g, o, "    } else {");
    line(g, o, "        purr_entity purr_xlast = {0, 0};");
    indent(g, o);
    sb_put(o, "        purr_xs->ordered = ");
    bool first = true;
    for (int a = 0; a < g->prog->archetypes.count; a++) {
        if (!query_admits(g, x->selection, a)) continue;
        sb_printf(o, "%spurr_ix_table_ordered(&%s->%s, %s, &purr_xlast)", first ? "" : " && ", x->world, arch_name(g, a), arch_columns(g, a));
        first = false;
    }
    sb_put(o, " ? 1u : 0u;\n");
    line(g, o, "    }");
}

// Flat single-chunk column hoisting metadata helpers for BODY_QUICK systems.
static int system_flat_count(const gen *g, const decl *sys)
{
    int count = 0;
    for (int i = 0; i < g->ix_quick_flats.count; i++) count += g->ix_quick_flats.items[i].sys == sys;
    return count;
}

static const ix_flat_slot *ix_find_flat_slot(const gen *g, const decl *sys, const int fn_slot)
{
    if (!sys || fn_slot < 0) return NULL;
    for (int i = 0; i < g->ix_quick_flats.count; i++) {
        if (g->ix_quick_flats.items[i].sys == sys && g->ix_quick_flats.items[i].fn_slot == fn_slot) {
            return &g->ix_quick_flats.items[i];
        }
    }
    return NULL;
}

static void gen_ix_flat_init(gen *g, const decl *sys)
{
    const int n = system_flat_count(g, sys);
    if (n <= 0) return;
    sb *o = &g->c;
    sb_printf(o, "    purr_ix_flat purr_qf_c[%d];\n", n);
    for (int i = 0; i < g->ix_quick_flats.count; i++) {
        const ix_flat_slot *fl = &g->ix_quick_flats.items[i];
        if (fl->sys != sys) continue;
        sb_printf(o, "    {\n        purr_qf_c[%d] = (purr_ix_flat){.arch_base = UINT64_MAX};\n", fl->flat_idx);
        if (fl->arch_count == 1) {
            const int a = fl->arches[0];
            sb_printf(o, "        const purr_table *const purr_qt = &purr_w->%s;\n"
                         "        if (__builtin_expect(purr_qt->chunks == 1u, 1)) {\n"
                         "            purr_page *const *const purr_xp = purr_qt->pages;\n"
                         "            purr_qf_c[%d].arch_base = (uint64_t)%uu << 32;\n"
                         "            purr_qf_c[%d].count = purr_qt->count;\n"
                         "            purr_qf_c[%d].holes = purr_qt->holes;\n",
                      arch_name(g, a), fl->flat_idx, a, fl->flat_idx, fl->flat_idx);
            if (fl->entity_read) {
                sb_printf(o, "            purr_qf_c[%d].ent = (const purr_entity *)purr_page_data(purr_xp[0]);\n", fl->flat_idx);
            } else {
                sb_printf(o, "            purr_qf_c[%d].ent = purr_qt->holes ? (const purr_entity *)purr_page_data(purr_xp[0]) : NULL;\n",
                          fl->flat_idx);
            }
            for (int j = 0; j < fl->col_count; j++) {
                sb_printf(o, "            purr_qf_c[%d].col[%d] = (const uint8_t *)purr_page_data(purr_xp[%d]);\n",
                          fl->flat_idx, j, arch_column(g, a, fl->col_comp[j]) + fl->col_lane[j]);
            }
            sb_put(o, "        }\n    }\n");
        } else {
            sb_put(o, "        uint32_t purr_qbest = 0u, purr_qa_best = UINT32_MAX;\n");
            for (int k = 0; k < fl->arch_count; k++) {
                const int a = fl->arches[k];
                sb_printf(o, "        if (purr_w->%s.chunks == 1u && purr_w->%s.count > purr_qbest) { purr_qbest = purr_w->%s.count; purr_qa_best = %uu; }\n",
                          arch_name(g, a), arch_name(g, a), arch_name(g, a), a);
            }
            sb_put(o, "        switch (purr_qa_best) {\n");
            for (int k = 0; k < fl->arch_count; k++) {
                const int a = fl->arches[k];
                sb_printf(o, "        case %uu: {\n"
                             "            const purr_table *const purr_qt = &purr_w->%s;\n"
                             "            purr_page *const *const purr_xp = purr_qt->pages;\n"
                             "            purr_qf_c[%d].arch_base = (uint64_t)%uu << 32;\n"
                             "            purr_qf_c[%d].count = purr_qt->count;\n"
                             "            purr_qf_c[%d].holes = purr_qt->holes;\n",
                          a, arch_name(g, a), fl->flat_idx, a, fl->flat_idx, fl->flat_idx);
                if (fl->entity_read) {
                    sb_printf(o, "            purr_qf_c[%d].ent = (const purr_entity *)purr_page_data(purr_xp[0]);\n", fl->flat_idx);
                } else {
                    sb_printf(o, "            purr_qf_c[%d].ent = purr_qt->holes ? (const purr_entity *)purr_page_data(purr_xp[0]) : NULL;\n",
                              fl->flat_idx);
                }
                for (int j = 0; j < fl->col_count; j++) {
                    sb_printf(o, "            purr_qf_c[%d].col[%d] = (const uint8_t *)purr_page_data(purr_xp[%d]);\n",
                              fl->flat_idx, j, arch_column(g, a, fl->col_comp[j]) + fl->col_lane[j]);
                }
                sb_put(o, "        } break;\n");
            }
            sb_put(o, "        default: break;\n        }\n    }\n");
        }
    }
}

// The row at purr_xr of the archetype purr_xa, which a search found, into the loop's `name`: the columns the body reads,
// or on to the next one (`continue`) where it isn't in the query any more. `only`: the one archetype there is, or -1.
static void gen_ix_row_found(gen *g, const ix_query *x, const char *name, const bool *before, const bool any_before,
                             const bool late, const bool entity_read, const query_lane_read *reads, const int only,
                             const int flat_slot)
{
    sb *o = &g->c;
    const ix_flat_slot *const fl = g->ix_quick && flat_slot >= 0 ? ix_find_flat_slot(g, g->code, flat_slot) : NULL;
    const bool use_flat = fl && fl->entity_read == entity_read && !any_before && !late && !x->q->local_use;
    if (use_flat) {
        line(g, o, "const uint64_t purr_xfd = purr_xord - purr_qf_c[%d].arch_base;", fl->flat_idx);
        line(g, o, "if (__builtin_expect(purr_xfd < purr_qf_c[%d].count, 1)) {", fl->flat_idx);
        g->indent++;
        line(g, o, "const uint32_t purr_xr = (uint32_t)purr_xfd;");
        line(g, o, "if (__builtin_expect(purr_qf_c[%d].holes != 0u, 0) && purr_row_gone(&purr_qf_c[%d].ent[purr_xr])) continue;",
             fl->flat_idx, fl->flat_idx);
        if (entity_read) {
            line(g, o, "%s.%s = purr_qf_c[%d].ent[purr_xr];", name, field_cname(&x->row->fields.items[0]), fl->flat_idx);
        }
        int col_j = 0;
        for (int i = 0, f = 1; i < x->q->query.count; i++) {
            const param *p = &x->q->query.items[i];
            if (!param_binding(p)) continue;
            const field *value = &x->row->fields.items[f++];
            const decl *comp = p->type.decl;
            const int width = comp_width(comp);
            for (int k = 0; k < comp_lanes(comp); k++) {
                if (reads[i].some && !query_reads_lane(&reads[i], k)) continue;
                line(g, o, "memcpy((uint8_t *)&%s.%s + %d, purr_qf_c[%d].col[%d] + (size_t)purr_xr * %d, %d);",
                     name, field_cname(value), k * width, fl->flat_idx, col_j, width, width);
                col_j++;
            }
        }
        g->indent--;
        line(g, o, "} else {");
        g->indent++;
        line(g, o, "const uint32_t purr_xa = (uint32_t)(purr_xord >> 32), purr_xr = (uint32_t)purr_xord; (void)purr_xa;");
    }
    bool first = true;
    if (only < 0 && x->layouts.any) line(g, o, "switch (purr_xa) {");
    for (int a = 0; a < g->prog->archetypes.count; a++) {
        if (only >= 0 ? a != only : !layouts_body(&x->layouts, a)) continue;
        const int shift = arch_shift(g, a);
        const char *const columns = layout_columns(&x->layouts, a);
        if (only >= 0) line(g, o, "{");
        else if (x->layouts.any) {
            gen_layouts_cases(g, &x->layouts, a);
            line(g, o, "{");
        } else line(g, o, "%sif (purr_xa == %du) {", first ? "" : "} else ", a);
        first = false;
        g->indent++;
        gen_layouts_here(g, &x->layouts, a, "purr_xa");
        line(g, o, "const purr_table *purr_qt = %s;", layout_table(&x->layouts, x->world, a));
        line(g, o, "if (purr_xr >= purr_qt->count) continue;");
        if (any_before && !late) {
            line(g, o, "const purr_table *purr_qp = %s;", layout_previous(&x->layouts, x->world, a));
            line(g, o, "if (purr_xr >= purr_qp->count) continue; // Not there as the tick started");
        }
        line(g, o, "const uint32_t purr_xri = purr_xr & %uu;", (1u << shift) - 1u);
        line(g, o, "purr_page *const *const purr_xp = purr_qt->pages + (size_t)(purr_xr >> %d) * %s;", shift, layout_column_count(&x->layouts, a));
        line(g, o, "if (__builtin_expect(purr_qt->holes != 0u, 0) && purr_row_gone(&((const purr_entity *)purr_page_data(purr_xp[0]))[purr_xri])) continue;");
        for (int c = 0; c < g->prog->components.count; c++) {
            if (!comp_sparse(g, c) || !arch_stores(g, a, c)) continue;
            if (mask_has(x->selection->query_need_mask, c)) {
                line(g, o, "if (!((const uint8_t *)purr_page_data(purr_xp[%s]))[purr_xri]) continue;", layout_presence(&x->layouts, a, c));
            } else if (mask_has(x->selection->query_without_mask, c)) {
                line(g, o, "if (((const uint8_t *)purr_page_data(purr_xp[%s]))[purr_xri]) continue;", layout_presence(&x->layouts, a, c));
            }
        }
        gen_query_scene(g, x->selection, x->world, "((const purr_entity *)purr_page_data(purr_xp[1]))[purr_xri]");
        if (entity_read || (any_before && late)) {
            line(g, o, "const purr_entity purr_xe = ((const purr_entity *)purr_page_data(purr_xp[0]))[purr_xri];");
            if (entity_read) line(g, o, "%s.%s = purr_xe;", name, field_cname(&x->row->fields.items[0]));
        }
        for (int i = 0, f = 1; i < x->q->query.count; i++) {
            const param *p = &x->q->query.items[i];
            if (!param_binding(p)) continue;
            const field *value = &x->row->fields.items[f++];
            const decl *comp = p->type.decl;
            if (before[i] && late) {
                line(g, o, "if (!purr_previous_%s(%s, purr_xe, &%s.%s)) continue; // Not there as the tick started",
                     type_cname(comp), x->world, name, field_cname(value));
                continue;
            }
            if (reads[i].some) {
                const int width = comp_width(comp);
                for (int k = 0; k < comp_lanes(comp); k++) {
                    if (!query_reads_lane(&reads[i], k)) continue;
                    if (before[i]) {
                        line(g, o, "memcpy((uint8_t *)&%s.%s + %d, purr_table_get(purr_qp, %s, purr_xr, %s), %d);", name,
                             field_cname(value), k * width, columns, layout_column(&x->layouts, a, comp->index, k), width);
                    } else {
                        line(g, o, "memcpy((uint8_t *)&%s.%s + %d, (const uint8_t *)purr_page_data(purr_xp[%s]) + (size_t)purr_xri * %d, %d);",
                             name, field_cname(value), k * width, layout_column(&x->layouts, a, comp->index, k), width, width);
                    }
                }
            } else {
                line(g, o, "purr_table_gather(%s, %s, purr_xr, %s, %du, %du, &%s.%s);", before[i] ? "purr_qp" : "purr_qt",
                     columns, layout_column(&x->layouts, a, comp->index, 0), comp_lanes(comp), comp_width(comp), name,
                     field_cname(value));
            }
            if (before[i]) {
                sb place = {0};
                sb_printf(&place, "%s.%s", name, field_cname(value));
                gen_previous_value(g, comp, place.data, &reads[i]);
            }
        }
        g->indent--;
        if (only >= 0) line(g, o, "}");
        else if (x->layouts.any) line(g, o, "} break;");
    }
    if (only < 0) line(g, o, x->layouts.any ? "default: continue; }" : "} else continue;");
    if (use_flat) {
        g->indent--;
        line(g, o, "}");
    }
}

// What a walk of one bucket is written from (gen_ix_bucket)
typedef struct ix_direct {
    const char *name; // The loop's row
    const bool *before;
    bool any_before, late, entity_read, causes, two; // two: the key is two whole numbers
    const query_lane_read *reads;
    const decl *cause_code;
    int only, slot;   // The one archetype it has, or -1; its cache (purr_xq<slot>), or -1
} ix_direct;

// The rows of the bucket at purr_xfirst whose key is purr_xeq (hashed purr_xhv), each a run of the loop's step, as they
// come: for a bucket in the entities' order, or of one (or in a quick form, any: purr_ix_ring_ordered[_dense]).
// When `!known_nonempty`, leaves its `if (purr_xfirst) {` open, with purr_xfound the rows.
static void gen_ix_bucket(gen *g, const stmt *s, const ix_query *x, const ix_direct *d, const bool dense,
                          const bool known_nonempty, const bool hoisted_few)
{
    sb *o = &g->c;
    const char *end = made_up(g, "query_end");
    const ix_flat_slot *const fl = g->ix_quick && d->slot >= 0 ? ix_find_flat_slot(g, g->code, d->slot) : NULL;
    const bool use_flat = fl && fl->entity_read == d->entity_read && !d->any_before && !d->late && !x->q->local_use;
    if (!known_nonempty) {
        line(g, o, "if (purr_xfirst) {");
        g->indent++;
    }
    gen_query_fresh(g, x->q, d->name);
    if (d->causes) line(g, o, "const uint64_t purr_query_cause = purr_causal_next(&purr_causal, %uu); (void)purr_query_cause;", rows_place(g, s));
    line(g, o, "%suint32_t purr_xstop = purr_xfirst - 1u;", g->ix_quick ? "" : "const ");
    line(g, o, "uint32_t purr_xfound = 0u;");
    if (dense) {
        char dplaces[48] = "purr_xfast->dense_places";
        if (d->slot >= 0) snprintf(dplaces, sizeof dplaces, "purr_xq%d.dense_places", d->slot);
        line(g, o, "const purr_index_dense_entry *%spurr_xpl = %s;", g->ix_quick ? "" : "const ", dplaces);
        if (g->ix_quick) {
            if (!hoisted_few) line(g, o, "purr_index_dense_entry purr_xfew[PURR_IX_RING];");
            line(g, o, "purr_index_dense_entry *purr_xring = NULL;");
            line(g, o, "bool purr_xrun = true;");
            line(g, o, "if (__builtin_expect(!purr_xq%d.ordered || (purr_xfirst & PURR_IX_DENSE_UNSORTED) != 0u, 0)) {", d->slot);
            line(g, o, "    const uint32_t purr_xhead = purr_xfirst & PURR_IX_DENSE_MASK;");
            line(g, o, "    purr_xstop = purr_xhead - 1u;");
            line(g, o, "    if (purr_xpl[purr_xstop].next != purr_xstop) {");
            line(g, o, "        uint32_t purr_xrn = 0u;");
            line(g, o, "        const purr_ix_quick purr_xqr = purr_xq%d; // purr_xq_c's own may be gone: a bucket before had most rows", d->slot);
            line(g, o, "        purr_xring = purr_ix_ring_ordered_dense(%s, &purr_xqr, purr_xhead, purr_xfew, &purr_xrn);", x->world);
            line(g, o, "        purr_xpl = purr_xring; if (purr_xring == purr_xfew) purr_xring = NULL;");
            line(g, o, "        purr_xstop = 0u; purr_xrun = purr_xrn != 0u;");
            line(g, o, "    }");
            line(g, o, "}");
            const gen_open open = {.cleanup = "if (__builtin_expect(purr_xring != NULL, 0)) free(purr_xring);"};
            vec_push(g->containers, open);
            line(g, o, "if (purr_xrun) {");
            g->indent++;
        }
        line(g, o, "uint32_t purr_xplace = purr_xstop;");
        line(g, o, "do {");
        g->indent++;
        line(g, o, "const purr_index_dense_entry *const purr_xent = &purr_xpl[purr_xplace];");
        line(g, o, "purr_xplace = purr_xent->next;");
        line(g, o, "purr_xfound++;");
        if (use_flat) line(g, o, "const uint64_t purr_xord = purr_xent->ordinal;");
        else line(g, o, "const uint32_t purr_xa = (uint32_t)(purr_xent->ordinal >> 32), purr_xr = (uint32_t)purr_xent->ordinal; (void)purr_xa;");
    } else {
        char places[48] = "purr_xfast->places", wholes[48] = "purr_xfast->place_whole";
        if (d->slot >= 0) {
            snprintf(places, sizeof places, "purr_xq%d.places", d->slot);
            snprintf(wholes, sizeof wholes, "purr_xq%d.whole", d->slot);
        }
        line(g, o, "const purr_index_followed_entry *%spurr_xpl = %s;", g->ix_quick ? "" : "const ", places);
        if (d->two) line(g, o, "const int64_t *%spurr_xpw = %s;", g->ix_quick ? "" : "const ", wholes);
        if (g->ix_quick) { // Of several and not in the entities' order (or lazily unsorted bucket): a sorted ring of its own
            if (!hoisted_few) line(g, o, "purr_index_followed_entry purr_xfew[PURR_IX_RING];");
            line(g, o, "purr_index_followed_entry *purr_xring = NULL;");
            line(g, o, "bool purr_xcheck = true; (void)purr_xcheck;");
            line(g, o, "bool purr_xrun = true;");
            line(g, o, "if (__builtin_expect(!purr_xq%d.ordered || (purr_xfirst & PURR_IX_HEAD_UNSORTED) != 0u, 0)) {", d->slot);
            line(g, o, "    const uint32_t purr_xhead = purr_xfirst & PURR_IX_HEAD_MASK;");
            line(g, o, "    purr_xstop = purr_xhead - 1u;");
            line(g, o, "    if (purr_xpl[purr_xstop].next != purr_xstop) {");
            line(g, o, "        uint32_t purr_xrn = 0u;");
            line(g, o, "        const purr_ix_quick purr_xqr = purr_xq%d; // As above", d->slot);
            line(g, o, "        purr_xring = purr_ix_ring_ordered(%s, &purr_xqr, purr_xhead, purr_xhv, %s, purr_xfew, &purr_xrn);",
                 x->world, d->two ? "purr_xeq" : "NULL");
            line(g, o, "        purr_xpl = purr_xring; if (purr_xring == purr_xfew) purr_xring = NULL;");
            line(g, o, "        purr_xstop = 0u; purr_xcheck = false; purr_xrun = purr_xrn != 0u;%s",
                 d->two ? " purr_xpw = NULL; // Those with the key alone" : "");
            line(g, o, "    }");
            line(g, o, "}");
            const gen_open open = {.cleanup = "if (__builtin_expect(purr_xring != NULL, 0)) free(purr_xring);"};
            vec_push(g->containers, open);
            line(g, o, "if (purr_xrun) {");
            g->indent++;
        }
        line(g, o, "uint32_t purr_xplace = purr_xstop;");
        line(g, o, "do {");
        g->indent++;
        line(g, o, "const uint32_t purr_xpcur = purr_xplace; (void)purr_xpcur;");
        line(g, o, "const purr_index_followed_entry *const purr_xent = &purr_xpl[purr_xpcur];");
        line(g, o, "purr_xplace = purr_xent->next;");
        if (!d->two) {
            if (g->ix_quick) line(g, o, "if (purr_xcheck && purr_xent->hash != purr_xhv) continue;");
            else line(g, o, "if (purr_xent->hash != purr_xhv) continue;");
        } else {
            line(g, o, "if (%s(purr_xent->hash != purr_xhv || purr_xpw[(size_t)purr_xpcur * 2u] != purr_xeq[0] || purr_xpw[(size_t)purr_xpcur * 2u + 1u] != purr_xeq[1])) continue;",
                 g->ix_quick ? "purr_xcheck && " : "");
        }
        line(g, o, "purr_xfound++;");
        if (use_flat) line(g, o, "const uint64_t purr_xord = purr_xent->ordinal;");
        else line(g, o, "const uint32_t purr_xa = (uint32_t)(purr_xent->ordinal >> 32), purr_xr = (uint32_t)purr_xent->ordinal; (void)purr_xa;");
    }
    line(g, o, "struct {");
    g->indent++;
    for (int i = 0; i < x->row->fields.count; i++) {
        const field *f = &x->row->fields.items[i];
        line(g, o, "%s %s;", c_type(f->type), field_cname(f));
    }
    g->indent--;
    line(g, o, "} %s;", d->name);
    gen_ix_row_found(g, x, d->name, d->before, d->any_before, d->late, d->entity_read, d->reads, d->only, d->slot);
    line(g, o, "(void)%s;", d->name);
    gen_query_field_refs(g, x->q, d->name);
    const gen_target loop = {g->frame, g->containers.count, true, true, end, false, made_up(g, "next"), false, true};
    vec_push(g->targets, loop);
    if (d->causes) gen_row_cause(g, d->cause_code, d->name, field_cname(&x->row->fields.items[0]));
    const size_t step_at = o->len;
    gen_body_stmt(g, s->then_stmt);
    causal_held(g, s, step_at);
    const gen_target done = g->targets.items[--g->targets.count];
    if (done.next_used) line(g, o, "%s:;", done.next);
    g->indent--;
    line(g, o, "} while (purr_xplace != purr_xstop);");
    if (g->ix_quick) {
        g->indent--;
        line(g, o, "}");
    }
    if (done.end_used) line(g, o, "%s:;", end);
    if (g->ix_quick) {
        line(g, o, "%s", g->containers.items[--g->containers.count].cleanup);
    }
}

// Records flat single-chunk column metadata during BODY_SYSTEM for a quick-eligible query when the system
// cannot mutate any queried component or table layout during purr_rows_* (zero aliasing with restrict lanes).
static void ix_maybe_record_flat(gen *g, const ix_query *x, const ix_direct *d, const int fn_slot)
{
    const decl *sys = g->code;
    if (!sys || sys->kind != DECL_SYSTEM || !sys->per_entity || sys->is_handler || sys->is_view || sys->is_local) return;
    if (!rows_alone(sys) || world_reads_own_writes(sys) || sys->extern_system || sys->reaches_extern || sys->starts_tasks) return;
    if (strcmp(x->world, "purr_w") != 0 || d->any_before || d->late || x->q->local_use || fn_slot < 0 || fn_slot >= 64) return;
    if (asks_scenes(&x->selection->query_scenes)) return; // Each row's scene is asked (gen_ix_row_found)
    ix_flat_slot slot = {0};
    slot.sys = sys;
    slot.fn_slot = fn_slot;
    slot.entity_read = d->entity_read;
    for (int a = 0; a < g->prog->archetypes.count; a++) {
        if (!query_admits(g, x->selection, a)) continue;
        if (slot.arch_count >= IX_FLAT_ARCHES) return;
        for (int c = 0; c < g->prog->components.count; c++) {
            if (!comp_sparse(g, c) || !arch_stores(g, a, c)) continue;
            if (mask_has(x->selection->query_need_mask, c) || mask_has(x->selection->query_without_mask, c)) return;
        }
        slot.arches[slot.arch_count++] = a;
    }
    if (slot.arch_count == 0) return;
    for (int i = 0; i < x->q->query.count; i++) {
        const param *p = &x->q->query.items[i];
        if (!param_binding(p)) continue;
        const decl *comp = p->type.decl;
        if (comp_sparse(g, comp->index) || changes_component(sys, comp->index, false) || world_sets_component(sys, comp)) return;
        for (int k = 0; k < comp_lanes(comp); k++) {
            if (d->reads[i].some && !query_reads_lane(&d->reads[i], k)) continue;
            if (slot.col_count >= IX_FLAT_COLS) return;
            slot.col_comp[slot.col_count] = comp->index;
            slot.col_lane[slot.col_count] = k;
            slot.col_count++;
        }
    }
    slot.flat_idx = system_flat_count(g, sys);
    vec_push(g->ix_quick_flats, slot);
}

static bool gen_indexed_query_of(gen *g, const stmt *s, const char *gather);

static void gen_ix_bound_asks(gen *g, const bound *b)
{
    if (!b) return;
    if (b->op == BOUND_LEAF) line(g, &g->c, "(void)(%s);", expr_text(g, b->leaf));
    else {
        gen_ix_bound_asks(g, b->a);
        gen_ix_bound_asks(g, b->b);
    }
}

// ...the plain loop alone where an object its bounds are worked out of isn't there (ix_misses)
static bool gen_indexed_query(gen *g, const stmt *s, const char *gather)
{
    if (!s->index || !ix_misses(g, s->index)) return gen_indexed_query_of(g, s, gather);
    sb *o = &g->c;
    const size_t before = o->len;
    const int before_line = o->line;
    line(g, o, "{");
    g->indent++;
    line(g, o, "uint32_t purr_xgone = 0u;");
    g->once_asks = "purr_xgone";
    for (int k = 0; k < s->index->count; k++) {
        gen_ix_bound_asks(g, s->index->keys[k].lo);
        gen_ix_bound_asks(g, s->index->keys[k].hi);
    }
    g->once_asks = NULL;
    line(g, o, "if (!purr_xgone) {");
    g->indent++;
    const bool indexed = gen_indexed_query_of(g, s, gather);
    g->indent--;
    if (!indexed) {
        g->indent--;
        o->len = before;
        o->line = before_line;
        o->data[before] = 0;
        return false;
    }
    line(g, o, "} else {");
    g->indent++;
    gen_query_walk(g, s, gather);
    g->indent--;
    line(g, o, "}");
    g->indent--;
    line(g, o, "}");
    return true;
}

// A foreach over a world's query with an index: its candidates, then the body for each. With `gather` (a parallel
// loop's, its row type), each candidate row copied onto the end of purr_rows instead, as purr_rown of purr_rowcap,
// for the loop's steps (gen_parallel_query_call). Fewer rows than PURR_IX_LEAST go through the plain loop, which
// reads columns as they are: the body is written twice, and runs once. False: it isn't one.
static bool gen_indexed_query_of(gen *g, const stmt *s, const char *gather)
{
    if (!g->ix_any || !s->index || s->kind != (gather ? S_PARALLEL : S_FOREACH)) return false;
    const loop_index *plan = s->index;
    if (!ix_plan_fits(plan)) return false;
    ix_query x = {0};
    x.q = s->query;
    x.row = x.q->type.decl;
    const bool borrowed = x.q->function_param;
    const borrow_source source = borrowed ? query_source(g->routine, g->borrow, x.q) : (borrow_source){0};
    x.selection = borrowed ? source_query(source) : x.q;
    if (x.selection->query_rows) return false; // gen_indexed_rows
    x.world = borrowed ? local_cname(g, x.q->name) : x.q->query_local ? "purr_l" : "purr_w";
    int row_lanes = 0; // What reading a row found takes
    for (int i = 0; i < x.q->query.count; i++) if (param_binding(&x.q->query.items[i])) row_lanes += comp_lanes(x.q->query.items[i].type.decl);
    x.layouts = loop_layouts_of(g, x.selection, NULL, 0, row_lanes);
    for (int k = 0; k < plan->count; k++) {
        int off = -1, size = 0;
        x.binding[k] = ix_path_binding(&x, plan->keys[k].path, plan->keys[k].comp, &off, &size);
        if (x.binding[k] < 0 || x.binding[k] >= 64) return false;
        const decl *comp = x.q->query.items[x.binding[k]].type.decl;
        const int width = comp_width(comp), lanes = comp_lanes(comp);
        if (off < 0 || size <= 0 || off + size > lanes * width) {
            x.lane_lo[k] = 0;
            x.lane_hi[k] = lanes - 1;
        } else {
            x.lane_lo[k] = off / width;
            x.lane_hi[k] = (off + size - 1) / width;
        }
    }
    for (int f = 0; f < plan->filter_count; f++) {
        int off = -1, size = 0;
        x.filter_binding[f] = ix_path_binding(&x, plan->filters[f].path, plan->filters[f].comp, &off, &size);
        if (x.filter_binding[f] < 0 || x.filter_binding[f] >= 64) return false;
        const decl *comp = x.q->query.items[x.filter_binding[f]].type.decl;
        const int width = comp_width(comp), lanes = comp_lanes(comp);
        if (off < 0 || size <= 0 || off + size > lanes * width) {
            x.filter_lane_lo[f] = 0;
            x.filter_lane_hi[f] = lanes - 1;
        } else {
            x.filter_lane_lo[f] = off / width;
            x.filter_lane_hi[f] = (off + size - 1) / width;
        }
    }
    const bool canonical = !x.selection->query_local;
    bool *before = arena_alloc((size_t)(x.q->query.count ? x.q->query.count : 1) * sizeof *before);
    bool any_before = false;
    for (int i = 0; i < x.q->query.count; i++) any_before |= before[i] = canonical && query_binding_previous(x.q, x.selection, i);
    x.before = before[x.binding[0]];
    ix_used(g, s);
    bool any = false;
    int admitted_count = 0, only_arch = -1;
    for (int a = 0; a < g->prog->archetypes.count; a++) {
        if (query_admits(g, x.selection, a)) {
            any = true;
            admitted_count++;
            only_arch = a;
        }
    }
    // Whether the hits as they come, ascending, are in the entities' order: worked out where the index changes. A game's
    // players and its bots are two kinds (one has an Owner), so it's kept for a few of them
    const bool track_ordered = canonical && !x.before && admitted_count <= IX_ORDERED;
    // A handler's rows have moved since the tick started, so its `previous` values are found by the entity: a
    // loop keyed by one goes through every row (a function handed a handler's query comes here)
    const decl *asker = borrowed ? source.owner : g->code;
    const bool late = any_before && asker && asker->is_handler;
    if (late && x.before) any = false;
    // An exact key's numbers in bindings of which the caller's query takes some `previous` and some not (a borrowed
    // query: the analysis kept them alike for the function's own): they're in two tables, which no index is of
    for (int k = 1; k < plan->count; k++) any &= before[x.binding[k]] == x.before;
    for (int f = 0; f < plan->filter_count; f++) any &= before[x.filter_binding[f]] == x.before;
    if (!any || s->rows_own) { // No table has rows it could take: nothing to index. Or its steps change its own row (held_rows.inc)
        gen_query_walk(g, s, gather);
        return true;
    }

    sb *o = &g->c;
    const bool share_site = x.before || (!borrowed && !x.selection->query_local && strcmp(x.world, "purr_w") == 0);
    const int site = share_site ? ix_site_shared(g, s, ix_query_plan_text(g, &x, plan)) : ix_site(g, s);
    const uint32_t phase = ix_query_phase(g, &x, plan);
    const bool is_fast = (x.before || (ix_fast(g) && strcmp(x.world, "purr_w") == 0
        && (!world_reads_own_writes(g->code) || !ix_system_writes_query(g, g->code, &x, plan))))
        && phase > 0u && phase < (1u << 20);
    const bool use_fn_cache = is_fast && !gather && g->ix_fn_caches > 0 && g->ix_fn_slot < g->ix_fn_caches;
    const int fn_slot = use_fn_cache ? g->ix_fn_slot++ : -1;
    const bool fast_empty_one = plan->exact == 1 && ix_doubles(plan) == 0 && !gather;
    const bool fast_empty_two = plan->exact == 2 && ix_doubles(plan) == 0 && !gather;
    const bool direct_walk = canonical && !x.before && !any_before && !x.q->local_use
        && (fast_empty_one || fast_empty_two) && ix_stmt_count(s->then_stmt) == 0;
    const char *name = local_cname(g, s->name);
    const char *end = made_up(g, "query_end");
    const char *hits = made_up(g, "xh");
    const decl *cause_code = NULL;
    const bool causes = loop_causes(g, s, &cause_code);
    const bool entity_read = gather || causes || x.q->local_use || any_before
        || ix_reads_entity_stmt(s->then_stmt, s->name, x.row->fields.items[0].name);
    // A row's copy holds the lanes the body reads, as the plain loop's does (match_query_lanes)
    query_lane_read *reads = arena_alloc((size_t)x.q->query.count * sizeof *reads);
    memset(reads, 0, (size_t)x.q->query.count * sizeof *reads);
    for (int i = 0, f = 1; i < x.q->query.count; i++) {
        const param *p = &x.q->query.items[i];
        if (!param_binding(p)) continue;
        const field *binding = &x.row->fields.items[f++];
        reads[i].some = canonical && !gather && match_query_lanes(g, s, p, binding, reads[i].words);
        if (!before[i]) continue; // What the tick keeps for it: the lanes read, or by the entity, all
        if (late || !reads[i].some) previous_wants(g, p->type.decl, -1);
        else for (int k = 0; k < comp_lanes(p->type.decl); k++) if (query_reads_lane(&reads[i], k)) previous_wants(g, p->type.decl, k);
    }
    if (x.before) {
        for (int k = 0; k < plan->count; k++) { // ...and the lanes its index is made of
            for (int l = x.lane_lo[k]; l <= x.lane_hi[k]; l++) previous_wants(g, x.q->query.items[x.binding[k]].type.decl, l);
        }
        for (int f = 0; f < plan->filter_count; f++) {
            for (int l = x.filter_lane_lo[f]; l <= x.filter_lane_hi[f]; l++) previous_wants(g, x.q->query.items[x.filter_binding[f]].type.decl, l);
        }
    }
    const ix_direct d = {name, before, any_before, late, entity_read, causes, fast_empty_two, reads, cause_code,
                         admitted_count == 1 ? only_arch : -1, fn_slot};
    if (direct_walk && use_fn_cache && track_ordered && fn_slot < 64) {
        g->ix_quick_mask |= UINT64_C(1) << fn_slot;
        if (!g->ix_quick) ix_maybe_record_flat(g, &x, &d, fn_slot);
        if (g->ix_quick) { // Its index is held: the bucket, and no more
            line(g, o, "{ // Through an index: %s", loop_index_summary(s));
            g->indent++;
            if (plan->filter_count > 0) {
                line(g, o, "if (purr_xq%d.live) {", fn_slot);
                g->indent++;
            }
            gen_ix_bounds(g, plan, "purr_xlo", "purr_xhi");
            line(g, o, "(void)purr_xlo; (void)purr_xhi;");
            if (fast_empty_one) {
                line(g, o, "if (purr_xq%d.dense_heads) {", fn_slot);
                g->indent++;
                line(g, o, "const uint64_t purr_xd = (uint64_t)purr_xeq[0] - (uint64_t)purr_xq%d.dense_base;", fn_slot);
                line(g, o, "const uint32_t purr_xfirst = purr_xd < purr_xq%d.dense_span ? (uint32_t)purr_xq%d.dense_heads[purr_xd] : 0u;", fn_slot, fn_slot);
                gen_ix_bucket(g, s, &x, &d, true, false, false);
                line(g, o, "if (__builtin_expect(purr_xfound > purr_xq%d.most, 0)) {", fn_slot);
                g->indent++;
                line(g, o, "if (purr_xq_c[%d].quick) {", fn_slot);
                g->indent++;
                indent(g, o);
                sb_printf(o, "(void)purr_ix_most(purr_ix_site_at(%s->purr_index_cache, %du), purr_xfound, 0u", x.world, site);
                for (int a = 0; a < g->prog->archetypes.count; a++) {
                    if (query_admits(g, x.selection, a)) sb_printf(o, " + %s->%s.count", x.world, arch_name(g, a));
                }
                sb_put(o, ");\n");
                line(g, o, "purr_xq_c[%d] = (purr_ix_quick){0};", fn_slot);
                g->indent--;
                line(g, o, "}");
                g->indent--;
                line(g, o, "}");
                g->indent--;
                line(g, o, "}");
                g->indent--;
                line(g, o, "} else {");
                g->indent++;
                line(g, o, "const uint64_t purr_xhv = purr_index_hash_one(purr_xeq[0]);");
                line(g, o, "const uint32_t purr_xfirst = (purr_xq%d.bloom & (UINT64_C(1) << ((uint32_t)purr_xhv & 63u)))"
                           " ? purr_xq%d.heads[purr_index_slot(purr_xhv, purr_xq%d.mask)] : 0u;", fn_slot, fn_slot, fn_slot);
                gen_ix_bucket(g, s, &x, &d, false, false, false);
                line(g, o, "if (__builtin_expect(purr_xfound > purr_xq%d.most, 0)) {", fn_slot);
                g->indent++;
                line(g, o, "if (purr_xq_c[%d].quick) {", fn_slot);
                g->indent++;
                indent(g, o);
                sb_printf(o, "(void)purr_ix_most(purr_ix_site_at(%s->purr_index_cache, %du), purr_xfound, 0u", x.world, site);
                for (int a = 0; a < g->prog->archetypes.count; a++) {
                    if (query_admits(g, x.selection, a)) sb_printf(o, " + %s->%s.count", x.world, arch_name(g, a));
                }
                sb_put(o, ");\n");
                line(g, o, "purr_xq_c[%d] = (purr_ix_quick){0};", fn_slot);
                g->indent--;
                line(g, o, "}");
                g->indent--;
                line(g, o, "}");
                g->indent--;
                line(g, o, "}");
                g->indent--;
                line(g, o, "}");
            } else {
                line(g, o, "const uint64_t purr_xhv = purr_index_hash_two(purr_xeq[0], purr_xeq[1]);");
                line(g, o, "const uint32_t purr_xfirst = purr_xq%d.heads[purr_index_slot(purr_xhv, purr_xq%d.mask)];", fn_slot, fn_slot);
                gen_ix_bucket(g, s, &x, &d, false, false, false);
                // Most rows found: the rows after this one go by the plain loop, as the whole form's do
                line(g, o, "if (__builtin_expect(purr_xfound > purr_xq%d.most, 0)) {", fn_slot);
                g->indent++;
                line(g, o, "if (purr_xq_c[%d].quick) {", fn_slot);
                g->indent++;
                indent(g, o);
                sb_printf(o, "(void)purr_ix_most(purr_ix_site_at(%s->purr_index_cache, %du), purr_xfound, 0u", x.world, site);
                for (int a = 0; a < g->prog->archetypes.count; a++) {
                    if (query_admits(g, x.selection, a)) sb_printf(o, " + %s->%s.count", x.world, arch_name(g, a));
                }
                sb_put(o, ");\n");
                line(g, o, "purr_xq_c[%d] = (purr_ix_quick){0};", fn_slot);
                g->indent--;
                line(g, o, "}");
                g->indent--;
                line(g, o, "}");
                g->indent--;
                line(g, o, "}");
            }
            if (plan->filter_count > 0) {
                g->indent--;
                line(g, o, "}");
            }
            g->indent--;
            line(g, o, "}");
            return true;
        }
    }
    line(g, o, "{ // Through an index: %s", loop_index_summary(s));
    g->indent++;
    indent(g, o);
    sb_put(o, "const uint64_t purr_xrows = 0u");
    for (int a = 0; a < g->prog->archetypes.count; a++) {
        if (query_admits(g, x.selection, a)) sb_printf(o, " + %s->%s.count", x.world, arch_name(g, a));
    }
    sb_put(o, ";\n");
    const char *fast = is_fast ? "true" : "false";
    if (use_fn_cache) {
        line(g, o, "purr_index *purr_xi = purr_xq%d.ix;", fn_slot);
        line(g, o, "bool purr_xheld = purr_xi != NULL;");
        line(g, o, "bool purr_xown = false;");
        line(g, o, "bool purr_xall = false;");
        line(g, o, "purr_ix_site *purr_xs = NULL;");
        if (track_ordered) line(g, o, "bool purr_xordered = purr_xq%d.ordered;", fn_slot);
    } else {
        line(g, o, "purr_ix_site *const purr_xs = purr_ix_site_at(%s->purr_index_cache, %du);", x.world, site);
        line(g, o, "bool purr_xall = purr_xrows < PURR_IX_LEAST || purr_ix_pass(purr_xs);");
        line(g, o, "bool purr_xheld = false;");
        line(g, o, "purr_index *purr_xi = NULL;");
        line(g, o, "bool purr_xown = false;");
        if (track_ordered) line(g, o, "bool purr_xordered = false;");
    }
    if (use_fn_cache) {
        line(g, o, "if (__builtin_expect(!purr_xheld, 0)) {");
        g->indent++;
        line(g, o, "purr_xs = purr_ix_site_at(%s->purr_index_cache, %du);", x.world, site);
        line(g, o, "purr_xall = purr_xrows < PURR_IX_LEAST || purr_ix_pass(purr_xs);");
        line(g, o, "if (!purr_xall) {");
        g->indent++;
        line(g, o, "const uint64_t purr_xstamp = (%s->purr_index_cache->epoch << 20) | %uu;", x.world, phase);
        line(g, o, "purr_xheld = purr_ix_hold(purr_xs, purr_xstamp, true);");
        line(g, o, "purr_xi = purr_xheld ? purr_xs->ix : NULL;");
        line(g, o, "if (!purr_xheld) {");
        g->indent++;
    } else {
        line(g, o, "if (!purr_xall) {");
        g->indent++;
        if (is_fast) line(g, o, "const uint64_t purr_xstamp = (%s->purr_index_cache->epoch << 20) | %uu;", x.world, phase);
        else line(g, o, "const uint64_t purr_xstamp = 0u;");
        line(g, o, "purr_xheld = purr_ix_hold(purr_xs, purr_xstamp, %s);", fast);
        line(g, o, "purr_xi = purr_xheld ? purr_xs->ix : NULL;");
        line(g, o, "if (!purr_xheld) {");
        g->indent++;
    }
    if (plan->exact) { // An exact key's index takes in what changed
        gen_ix_query_follow(g, &x, plan);
        line(g, o, "purr_xi = purr_xf.ix;");
        line(g, o, "purr_xown = purr_xf.own;");
        if (track_ordered) {
            line(g, o, "if (purr_xs && !purr_xown && !purr_xf.looking && (purr_xf.ent_changed || purr_xs->ordered == 2u)) {");
            gen_ix_ordered(g, &x);
            line(g, o, "}");
        }
    } else { // One of doubles is laid out by all of its entries: made whole when any differs
        line(g, o, "purr_ix_walk purr_xw = {0};");
        line(g, o, "if (purr_xs) {");
        g->indent++;
        line(g, o, "purr_xw = purr_ix_walk_begin(purr_xs, %lluull, true);", (unsigned long long)ix_query_plan(g, &x, plan));
        gen_ix_query_facts(g, &x, plan);
        g->indent--;
        line(g, o, "}");
        line(g, o, "bool purr_xbuild;");
        line(g, o, "purr_xi = purr_ix_take(purr_xs, &purr_xw, &purr_xown, &purr_xbuild);");
        line(g, o, "if (purr_xbuild) {");
        g->indent++;
        gen_ix_begin(g, plan, "purr_xi");
        gen_ix_query_rows(g, &x, plan);
        line(g, o, "purr_index_end(purr_xi);");
        if (track_ordered) {
            line(g, o, "if (purr_xs && !purr_xown) {");
            gen_ix_ordered(g, &x);
            line(g, o, "}");
        }
        g->indent--;
        line(g, o, "}");
    }
    line(g, o, "purr_ix_searching(purr_xs, purr_xown, purr_xstamp, %s);", fast);
    g->indent--;
    line(g, o, "}");
    if (track_ordered) line(g, o, "purr_xordered = purr_xs && !purr_xown && purr_xs->ordered != 0u;");
    if (use_fn_cache) {
        line(g, o, "if (purr_xheld || (!purr_xown && purr_xs && purr_xs->ready)) {");
        line(g, o, "    purr_xq_c[%d] = purr_xq%d = purr_ix_quick_of(purr_xi, %s, purr_xrows);", fn_slot, fn_slot, track_ordered ? "purr_xordered" : "false");
        line(g, o, "}");
        g->indent--;
        line(g, o, "}");
        g->indent--;
        line(g, o, "}");
    } else {
        g->indent--;
        line(g, o, "}");
    }
    bool empty_skip = false;
    if (direct_walk) {
        empty_skip = true;
        const char *fast_flag = fast_empty_one ? "fast_one" : "fast_two";
        gen_ix_bounds(g, plan, "purr_xlo", "purr_xhi");
        line(g, o, "(void)purr_xlo; (void)purr_xhi;");
        if (!use_fn_cache) line(g, o, "const purr_index_fast *const purr_xfast = purr_xheld ? (const purr_index_fast *)purr_xi : NULL;");
        if (fast_empty_one) line(g, o, "const uint64_t purr_xhv = purr_index_hash_one(purr_xeq[0]);");
        else line(g, o, "const uint64_t purr_xhv = purr_index_hash_two(purr_xeq[0], purr_xeq[1]);");
        if (use_fn_cache) {
            line(g, o, "const bool purr_xquick = purr_xheld && purr_xq%d.quick;", fn_slot);
            if (fast_empty_one) {
                line(g, o, "const bool purr_xqd = purr_xquick && purr_xq%d.dense_heads != NULL;", fn_slot);
                line(g, o, "uint32_t purr_xfirst = 0u;");
                line(g, o, "if (purr_xquick && purr_xq%d.live) {", fn_slot);
                line(g, o, "    if (purr_xqd) {");
                line(g, o, "        const uint64_t purr_xd = (uint64_t)purr_xeq[0] - (uint64_t)purr_xq%d.dense_base;", fn_slot);
                line(g, o, "        purr_xfirst = purr_xd < purr_xq%d.dense_span ? (uint32_t)purr_xq%d.dense_heads[purr_xd] : 0u;", fn_slot, fn_slot);
                line(g, o, "    } else {");
                line(g, o, "        purr_xfirst = purr_xq%d.heads[purr_index_slot(purr_xhv, purr_xq%d.mask)];", fn_slot, fn_slot);
                line(g, o, "    }");
                line(g, o, "}");
                line(g, o, "const uint32_t purr_xub = purr_xqd ? (uint32_t)PURR_IX_DENSE_UNSORTED : PURR_IX_HEAD_UNSORTED;");
            } else {
                line(g, o, "const bool purr_xqd = false; (void)purr_xqd;");
                line(g, o, "const uint32_t purr_xfirst = purr_xquick && purr_xq%d.live ? purr_xq%d.heads[purr_index_slot(purr_xhv, purr_xq%d.mask)] : 0u;", fn_slot, fn_slot, fn_slot);
                line(g, o, "const uint32_t purr_xub = PURR_IX_HEAD_UNSORTED;");
            }
            line(g, o, "if (__builtin_expect(purr_xquick && (!purr_xfirst || (!(purr_xfirst & purr_xub) && (%s(purr_xqd ? purr_xq%d.dense_places[purr_xfirst - 1u].next == purr_xfirst - 1u : purr_xq%d.places[purr_xfirst - 1u].next == purr_xfirst - 1u)))), 1)) {",
                 track_ordered ? "purr_xordered || " : "", fn_slot, fn_slot);
        } else {
            if (fast_empty_one) {
                line(g, o, "const bool purr_xqd = purr_xfast && purr_xfast->fast_one && purr_xfast->dense_heads != NULL;");
                line(g, o, "uint32_t purr_xfirst = 0u;");
                line(g, o, "if (purr_xfast && purr_xfast->fast_one && purr_xfast->live) {");
                line(g, o, "    if (purr_xqd) {");
                line(g, o, "        const uint64_t purr_xd = (uint64_t)purr_xeq[0] - (uint64_t)purr_xfast->dense_base;");
                line(g, o, "        purr_xfirst = purr_xd < purr_xfast->dense_span ? (uint32_t)purr_xfast->dense_heads[purr_xd] : 0u;");
                line(g, o, "    } else {");
                line(g, o, "        purr_xfirst = purr_xfast->heads[purr_index_slot(purr_xhv, purr_xfast->mask)];");
                line(g, o, "    }");
                line(g, o, "}");
                line(g, o, "const uint32_t purr_xub = purr_xqd ? (uint32_t)PURR_IX_DENSE_UNSORTED : PURR_IX_HEAD_UNSORTED;");
            } else {
                line(g, o, "const bool purr_xqd = false; (void)purr_xqd;");
                line(g, o, "const uint32_t purr_xfirst = (purr_xfast && purr_xfast->%s && purr_xfast->live) ? purr_xfast->heads[purr_index_slot(purr_xhv, purr_xfast->mask)] : 0u;", fast_flag);
                line(g, o, "const uint32_t purr_xub = PURR_IX_HEAD_UNSORTED;");
            }
            line(g, o, "if (__builtin_expect(!purr_xall && purr_xheld && purr_xfast->%s && (!purr_xfirst || (!(purr_xfirst & purr_xub) && (%s(purr_xqd ? purr_xfast->dense_places[purr_xfirst - 1u].next == purr_xfirst - 1u : purr_xfast->places[purr_xfirst - 1u].next == purr_xfirst - 1u)))), 1)) {", fast_flag,
                 track_ordered ? "purr_xordered || " : "");
        }
        g->indent++;
        if (fast_empty_one) {
            line(g, o, "if (purr_xqd) {");
            g->indent++;
            gen_ix_bucket(g, s, &x, &d, true, false, false);
            if (use_fn_cache) {
                line(g, o, "if (__builtin_expect(purr_xfound > purr_xq%d.most, 0)) {", fn_slot);
                line(g, o, "    (void)purr_ix_most(purr_xs ? purr_xs : purr_ix_site_at(%s->purr_index_cache, %du), purr_xfound, purr_xrows);", x.world, site);
                line(g, o, "    purr_xq_c[%d] = (purr_ix_quick){0}; purr_xq%d.ix = NULL;", fn_slot, fn_slot);
                line(g, o, "} else if (__builtin_expect(purr_xs && __atomic_load_n(&purr_xs->most, __ATOMIC_RELAXED), 0)) {");
                line(g, o, "    __atomic_store_n(&purr_xs->most, 0u, __ATOMIC_RELAXED);");
                line(g, o, "}");
            } else {
                line(g, o, "(void)purr_ix_most(purr_xs, purr_xfound, purr_xrows);");
            }
            g->indent--;
            line(g, o, "} else if (__builtin_expect(purr_xs && __atomic_load_n(&purr_xs->most, __ATOMIC_RELAXED), 0)) {");
            line(g, o, "    __atomic_store_n(&purr_xs->most, 0u, __ATOMIC_RELAXED);");
            line(g, o, "}");
            g->indent--;
            line(g, o, "} else {");
            g->indent++;
            gen_ix_bucket(g, s, &x, &d, false, false, false);
            if (use_fn_cache) {
                line(g, o, "if (__builtin_expect(purr_xfound > purr_xq%d.most, 0)) {", fn_slot);
                line(g, o, "    (void)purr_ix_most(purr_xs ? purr_xs : purr_ix_site_at(%s->purr_index_cache, %du), purr_xfound, purr_xrows);", x.world, site);
                line(g, o, "    purr_xq_c[%d] = (purr_ix_quick){0}; purr_xq%d.ix = NULL;", fn_slot, fn_slot);
                line(g, o, "} else if (__builtin_expect(purr_xs && __atomic_load_n(&purr_xs->most, __ATOMIC_RELAXED), 0)) {");
                line(g, o, "    __atomic_store_n(&purr_xs->most, 0u, __ATOMIC_RELAXED);");
                line(g, o, "}");
            } else {
                line(g, o, "(void)purr_ix_most(purr_xs, purr_xfound, purr_xrows);");
            }
            g->indent--;
            line(g, o, "} else if (__builtin_expect(purr_xs && __atomic_load_n(&purr_xs->most, __ATOMIC_RELAXED), 0)) {");
            line(g, o, "    __atomic_store_n(&purr_xs->most, 0u, __ATOMIC_RELAXED);");
            line(g, o, "}");
            g->indent--;
            line(g, o, "}");
        } else {
            gen_ix_bucket(g, s, &x, &d, false, false, false);
            if (use_fn_cache) {
                line(g, o, "if (__builtin_expect(purr_xfound > purr_xq%d.most, 0)) {", fn_slot);
                line(g, o, "    (void)purr_ix_most(purr_xs ? purr_xs : purr_ix_site_at(%s->purr_index_cache, %du), purr_xfound, purr_xrows);", x.world, site);
                line(g, o, "    purr_xq_c[%d] = (purr_ix_quick){0}; purr_xq%d.ix = NULL;", fn_slot, fn_slot);
                line(g, o, "} else if (__builtin_expect(purr_xs && __atomic_load_n(&purr_xs->most, __ATOMIC_RELAXED), 0)) {");
                line(g, o, "    __atomic_store_n(&purr_xs->most, 0u, __ATOMIC_RELAXED);");
                line(g, o, "}");
            } else {
                line(g, o, "(void)purr_ix_most(purr_xs, purr_xfound, purr_xrows);");
            }
            g->indent--;
            line(g, o, "} else if (__builtin_expect(purr_xs && __atomic_load_n(&purr_xs->most, __ATOMIC_RELAXED), 0)) {");
            line(g, o, "    __atomic_store_n(&purr_xs->most, 0u, __ATOMIC_RELAXED);");
            line(g, o, "}");
        }
        g->indent--;
        line(g, o, "} else {");
        g->indent++;
    } else if (fast_empty_one || fast_empty_two) {
        empty_skip = true;
        gen_ix_bounds(g, plan, "purr_xlo", "purr_xhi");
        line(g, o, "(void)purr_xlo; (void)purr_xhi;");
        if (fast_empty_one) {
            line(g, o, "if (!purr_xall && purr_xheld && purr_index_one_empty(purr_xi, purr_xeq[0])) {");
        } else {
            line(g, o, "if (!purr_xall && purr_xheld && purr_index_two_empty(purr_xi, purr_xeq[0], purr_xeq[1])) {");
        }
        g->indent++;
        line(g, o, "if (__builtin_expect(purr_xs && __atomic_load_n(&purr_xs->most, __ATOMIC_RELAXED), 0)) __atomic_store_n(&purr_xs->most, 0u, __ATOMIC_RELAXED);");
        g->indent--;
        line(g, o, "} else {");
        g->indent++;
    }
    // Few rows, or a site whose searches find most of them (purr_ix_pass): the plain loop, with no search
    line(g, o, "purr_index_hits %s;", hits);
    line(g, o, "purr_index_hits_init(&%s);", hits);
    line(g, o, "if (!purr_xall) {");
    g->indent++;
    if (!empty_skip) gen_ix_bounds(g, plan, "purr_xlo", "purr_xhi");
    gen_ix_find(g, plan, "purr_xi", hits);
    line(g, o, "purr_ix_searched(purr_xs, purr_xi, purr_xown, purr_xheld);");
    if (use_fn_cache) {
        line(g, o, "if (__builtin_expect((uint64_t)%s.count * PURR_IX_MOST > purr_xrows, 0)) {", hits);
        line(g, o, "    purr_xall = purr_ix_most(purr_xs ? purr_xs : purr_ix_site_at(%s->purr_index_cache, %du), %s.count, purr_xrows);", x.world, site, hits);
        line(g, o, "    purr_xq_c[%d] = (purr_ix_quick){0}; purr_xq%d.ix = NULL;", fn_slot, fn_slot);
        line(g, o, "} else if (__builtin_expect(purr_xs && __atomic_load_n(&purr_xs->most, __ATOMIC_RELAXED), 0)) {");
        line(g, o, "    __atomic_store_n(&purr_xs->most, 0u, __ATOMIC_RELAXED);");
        line(g, o, "}");
    } else {
        line(g, o, "purr_xall = purr_ix_most(purr_xs, %s.count, purr_xrows); // Most rows found: the plain loop is cheaper", hits);
    }
    g->indent--;
    line(g, o, "}");
    line(g, o, "if (purr_xall) {");
    g->indent++;
    line(g, o, "purr_index_hits_release(&%s);", hits);
    gen_query_walk(g, s, gather);
    g->indent--;
    line(g, o, "} else {");
    g->indent++;
    gen_query_fresh(g, x.q, name);
    if (causes && !gather) line(g, o, "const uint64_t purr_query_cause = purr_causal_next(&purr_causal, %uu); (void)purr_query_cause;", rows_place(g, s));
    line(g, o, "const uint64_t *const purr_xo = %s.items;", hits);
    line(g, o, "const uint32_t purr_xn = %s.count;", hits);
    sb cleanup = {0};
    const int containers = ix_hits_open(g, hits, &cleanup);
    if (canonical) {
        line(g, o, "purr_canonical_candidate purr_xinline[64];");
        line(g, o, "purr_canonical_candidate *purr_xsorted = NULL;");
        line(g, o, "if (%s) {", track_ordered ? "purr_xn > 1u && !purr_xordered" : "purr_xn > 1u"); g->indent++;
        line(g, o, "purr_xsorted = purr_xn <= 64u ? purr_xinline : purr_alloc_zeroed(purr_xn, sizeof *purr_xsorted);");
        line(g, o, "for (uint32_t k = 0; k < purr_xn; k++) {"); g->indent++;
        line(g, o, "purr_xsorted[k].ordinal = purr_xo[k]; purr_xsorted[k].entity = (purr_entity){0};");
        line(g, o, "const uint32_t a = (uint32_t)(purr_xo[k] >> 32), r = (uint32_t)purr_xo[k];");
        if (x.layouts.any) {
            line(g, o, "const purr_table *const purr_qt = purr_arch_table_c(%s, a);", x.world);
            line(g, o, "if (r < purr_qt->count) purr_xsorted[k].entity = *(const purr_entity *)purr_table_get(purr_qt, purr_arches[a].columns, r, 0);");
        } else {
            line(g, o, "switch (a) {"); g->indent++;
            for (int a = 0; a < g->prog->archetypes.count; a++) {
                if (!query_admits(g, x.selection, a)) continue;
                line(g, o, "case %d: if (r < %s->%s.count) purr_xsorted[k].entity = *(const purr_entity *)purr_table_get(&%s->%s, %s, r, 0); break;", a, x.world, arch_name(g, a), x.world, arch_name(g, a), arch_columns(g, a));
            }
            line(g, o, "default: break;"); g->indent--; line(g, o, "}");
        }
        g->indent--; line(g, o, "}");
        line(g, o, "purr_canonical_sort(purr_xsorted, purr_xn);");
        g->indent--; line(g, o, "}");
        sb_put(&cleanup, " if (__builtin_expect(purr_xsorted && purr_xsorted != purr_xinline, 0)) free(purr_xsorted);");
        g->containers.items[g->containers.count - 1].cleanup = cleanup.data;
    }
    line(g, o, "for (uint32_t purr_xk = 0; purr_xk < purr_xn; purr_xk++) {");
    g->indent++;
    if (canonical) line(g, o, "const uint64_t purr_xordinal = purr_xsorted ? purr_xsorted[purr_xk].ordinal : purr_xo[purr_xk];");
    else line(g, o, "const uint64_t purr_xordinal = purr_xo[purr_xk];");
    line(g, o, "const uint32_t purr_xa = (uint32_t)(purr_xordinal >> 32), purr_xr = (uint32_t)purr_xordinal;");
    line(g, o, "(void)purr_xr;");
    if (gather) {
        line(g, o, "%s %s;", gather, name);
    } else {
        line(g, o, "struct {");
        g->indent++;
        for (int i = 0; i < x.row->fields.count; i++) {
            const field *f = &x.row->fields.items[i];
            line(g, o, "%s %s;", c_type(f->type), field_cname(f));
        }
        g->indent--;
        line(g, o, "} %s;", name);
    }
    gen_ix_row_found(g, &x, name, before, any_before, late, entity_read, reads, -1, -1);
    if (gather) { // Onto the end of the rows the parallel loop goes through
        line(g, o, "if (purr_rown == purr_rowcap) {");
        g->indent++;
        line(g, o, "const uint32_t purr_more = purr_rowcap ? 2u * purr_rowcap : 64u;");
        line(g, o, "purr_rows = purr_realloc(purr_rows, (size_t)purr_rowcap * sizeof *purr_rows, (size_t)purr_more * sizeof *purr_rows);");
        line(g, o, "purr_rowcap = purr_more;");
        g->indent--;
        line(g, o, "}");
        line(g, o, "purr_rows[purr_rown++] = %s;", name);
        g->indent--;
        line(g, o, "}");
    } else {
        line(g, o, "(void)%s;", name);
        gen_query_field_refs(g, x.q, name);
        const gen_target loop = {g->frame, containers, true, true, end, false, made_up(g, "next"), false, true};
        vec_push(g->targets, loop);
        if (causes) gen_row_cause(g, cause_code, name, field_cname(&x.row->fields.items[0]));
        const size_t step_at = o->len;
        gen_body_stmt(g, s->then_stmt);
        causal_held(g, s, step_at);
        const gen_target done = g->targets.items[--g->targets.count];
        if (done.next_used) line(g, o, "%s:;", done.next);
        g->indent--;
        line(g, o, "}");
        if (done.end_used) line(g, o, "%s:;", end);
    }
    g->containers.count = containers - 1;
    line(g, o, "%s", cleanup.data);
    g->indent--;
    line(g, o, "}");
    if (empty_skip) {
        g->indent--;
        line(g, o, "}");
    }
    g->indent--;
    line(g, o, "}");
    return true;
}

// ---------------------------------------------------------------------------
// Branchless bucket gathering for nested `for` loops around a 1-key direct-walk indexed query.
// Collects non-empty buckets without branching on `heads[...] != 0`, then walks only the non-empty ones in exact order.

#define IX_GATHER_DEPTH_MOST 4
#define IX_GATHER_PREFIX_MOST 16
#define IX_GATHER_READS_MOST 32

typedef struct ix_gather_reads {
    const stmt *locals[IX_GATHER_READS_MOST];
    int nlocals;
    const param *params[IX_GATHER_READS_MOST];
    const field *fields[IX_GATHER_READS_MOST]; // NULL: whole parameter read
    int nparams;
    bool overflow;
} ix_gather_reads;

static bool ix_gather_exact_type(const type t)
{
    return t.kind == TY_BYTE || t.kind == TY_INT || t.kind == TY_LONG || t.kind == TY_CHAR || t.kind == TY_ENUM || t.kind == TY_BOOL;
}

static bool ix_gather_pure_expr(const expr *e)
{
    if (!e) return true;
    if (e->hoisted || e->lambda || e->is_out || e->arg_mut || e->arg_out || e->block) return false;
    switch (e->kind) {
    case E_INT:
    case E_FLOAT:
    case E_BOOL:
    case E_DEFAULT:
    case E_NAME:
    case E_THIS:
        return true;
    case E_MEMBER:
        if (e->property || e->edge != EDGE_NONE || e->typed_text || e->asset_ref_value) return false;
        return ix_gather_pure_expr(e->object);
    case E_UNARY:
        return !e->method && ix_gather_pure_expr(e->lhs);
    case E_BINARY:
        return !e->method && ix_gather_pure_expr(e->lhs) && ix_gather_pure_expr(e->rhs);
    case E_CONDITIONAL:
        return ix_gather_pure_expr(e->cond) && ix_gather_pure_expr(e->lhs) && ix_gather_pure_expr(e->rhs);
    case E_CALL:
    case E_METHOD: {
        bool ok = false;
        if (e->call == CALL_CONSTRUCT) ok = true;
        else if (e->call == CALL_BUILTIN && e->object && e->object->kind == E_NAME && str_eq_c(e->object->name, "Math")) ok = true;
        else if (e->call == CALL_FUNCTION && e->method && e->method->pure && !e->method->is_extern
                 && !e->method->is_async && !e->method->is_worker && e->method->world_uses.count == 0
                 && e->method->fails.kind == TY_VOID) ok = true;
        if (!ok) return false;
        for (int i = 0; i < e->args.count; i++) {
            if (!ix_gather_pure_expr(e->args.items[i])) return false;
        }
        for (int i = 0; i < e->inits.count; i++) {
            if (!ix_gather_pure_expr(e->inits.items[i].value)) return false;
        }
        return true;
    }
    default:
        return false;
    }
}

static bool ix_gather_pure_step(const stmt *s, const stmt *loop_var)
{
    if (!s || !loop_var) return false;
    if (s->kind == S_ASSIGN) {
        return !s->property_set && !s->operator_decl && s->target && s->target->kind == E_NAME
            && s->target->bind == BIND_LOCAL && s->target->local == loop_var
            && ix_gather_pure_expr(s->value);
    }
    if (s->kind == S_EXPR) {
        return s->value && s->value->kind == E_STEP && ix_gather_pure_step(s->value->step, loop_var);
    }
    return false;
}

static bool ix_gather_is_inner_local(const stmt *local, const stmt *const *inner, const int ninner)
{
    for (int i = 0; i < ninner; i++) {
        if (inner[i] == local) return true;
    }
    return false;
}

static void ix_gather_note_param(ix_gather_reads *r, const param *p, const field *f)
{
    for (int i = 0; i < r->nparams; i++) {
        if (r->params[i] == p && (r->fields[i] == NULL || r->fields[i] == f)) return;
        if (r->params[i] == p && f == NULL) {
            r->fields[i] = NULL;
            return;
        }
    }
    if (r->nparams >= IX_GATHER_READS_MOST) {
        r->overflow = true;
        return;
    }
    r->params[r->nparams] = p;
    r->fields[r->nparams] = f;
    r->nparams++;
}

static void ix_gather_collect_expr(ix_gather_reads *r, const expr *e, const stmt *const *inner, const int ninner)
{
    if (!e || r->overflow) return;
    if (e->kind == E_MEMBER && e->object && e->object->kind == E_NAME && e->object->bind == BIND_PARAM && e->object->param) {
        ix_gather_note_param(r, e->object->param, e->field);
        return;
    }
    if (e->kind == E_NAME) {
        if (e->bind == BIND_PARAM && e->param) {
            ix_gather_note_param(r, e->param, NULL);
        } else if (e->bind == BIND_LOCAL && e->local && !ix_gather_is_inner_local(e->local, inner, ninner)) {
            for (int i = 0; i < r->nlocals; i++) if (r->locals[i] == e->local) return;
            if (r->nlocals >= IX_GATHER_READS_MOST) {
                r->overflow = true;
                return;
            }
            r->locals[r->nlocals++] = e->local;
        }
        return;
    }
    ix_gather_collect_expr(r, e->object, inner, ninner);
    ix_gather_collect_expr(r, e->lhs, inner, ninner);
    ix_gather_collect_expr(r, e->rhs, inner, ninner);
    ix_gather_collect_expr(r, e->cond, inner, ninner);
    for (int i = 0; i < e->args.count; i++) ix_gather_collect_expr(r, e->args.items[i], inner, ninner);
    for (int i = 0; i < e->inits.count; i++) ix_gather_collect_expr(r, e->inits.items[i].value, inner, ninner);
    if (e->kind == E_STEP && e->step) {
        ix_gather_collect_expr(r, e->step->target, inner, ninner);
        ix_gather_collect_expr(r, e->step->value, inner, ninner);
    }
}

static bool ix_gather_conflicts_write(const ix_gather_reads *r, const expr *target, const stmt *const *inner,
                                      const int ninner, const stmt *key_local)
{
    if (!target) return true;
    // Unwrap index/member chains down to root local or param (+ top-level field).
    const expr *root = target;
    const field *top_field = NULL;
    while (root && (root->kind == E_MEMBER || root->kind == E_INDEX)) {
        if (root->kind == E_MEMBER && root->object && root->object->kind == E_NAME && root->object->bind == BIND_PARAM) {
            top_field = root->field;
        }
        root = root->object;
    }
    if (!root || root->kind != E_NAME) return true;
    if (root->bind == BIND_LOCAL) {
        if (key_local && root->local == key_local) return true;
        if (ix_gather_is_inner_local(root->local, inner, ninner)) return true;
        for (int i = 0; i < r->nlocals; i++) if (r->locals[i] == root->local) return true;
        return false;
    }
    if (root->bind == BIND_PARAM && root->param) {
        for (int i = 0; i < r->nparams; i++) {
            if (r->params[i] != root->param) continue;
            if (!r->fields[i] || !top_field || r->fields[i] == top_field) return true;
        }
        return false;
    }
    return true;
}

static bool ix_gather_body_stmt_ok(const stmt *s, const ix_gather_reads *r, const stmt *const *inner, const int ninner,
                                   const stmt *key_local);

static bool ix_gather_body_expr_ok(const expr *e, const ix_gather_reads *r, const stmt *const *inner, const int ninner,
                                   const stmt *key_local)
{
    if (!e) return true;
    if (e->kind == E_AWAIT || e->lambda) return false;
    if (e->kind == E_NAME && e->bind == BIND_LOCAL && e->local) {
        if (ix_gather_is_inner_local(e->local, inner, ninner) && e->local != key_local) return false;
    }
    if (e->kind == E_STEP && e->step) {
        if (!ix_gather_body_stmt_ok(e->step, r, inner, ninner, key_local)) return false;
    }
    if (e->kind == E_CALL || e->kind == E_METHOD) {
        if (e->call == CALL_WORLD) return false;
        if (e->call == CALL_FUNCTION || e->call == CALL_METHOD) {
            const decl *d = e->method;
            if (!d || d->is_extern || d->is_async || d->is_worker || d->world_uses.count > 0 || d->fails.kind != TY_VOID) return false;
            for (int i = 0; i < d->params.count; i++) {
                const param *p = &d->params.items[i];
                if (p->type.kind == TY_WORLD || (p->type.kind == TY_SINGLETON && p->mode != PARAM_READ)) return false;
            }
            for (int i = 0; i < e->args.count; i++) {
                const bool writes = (i < 32 && ((e->arg_mut | e->arg_out) & (1u << i)))
                    || (i < d->params.count && (d->params.items[i].mode != PARAM_READ || d->params.items[i].is_out));
                if (writes && ix_gather_conflicts_write(r, e->args.items[i], inner, ninner, key_local)) return false;
            }
        } else if (e->call != CALL_CONSTRUCT && e->call != CALL_BUILTIN) {
            return false;
        } else {
            for (int i = 0; i < e->args.count; i++) {
                if (i < 32 && ((e->arg_mut | e->arg_out) & (1u << i))
                    && ix_gather_conflicts_write(r, e->args.items[i], inner, ninner, key_local)) return false;
            }
        }
    }
    if (!ix_gather_body_expr_ok(e->object, r, inner, ninner, key_local)) return false;
    if (!ix_gather_body_expr_ok(e->lhs, r, inner, ninner, key_local)) return false;
    if (!ix_gather_body_expr_ok(e->rhs, r, inner, ninner, key_local)) return false;
    if (!ix_gather_body_expr_ok(e->cond, r, inner, ninner, key_local)) return false;
    for (int i = 0; i < e->args.count; i++) {
        if (!ix_gather_body_expr_ok(e->args.items[i], r, inner, ninner, key_local)) return false;
    }
    for (int i = 0; i < e->inits.count; i++) {
        if (!ix_gather_body_expr_ok(e->inits.items[i].value, r, inner, ninner, key_local)) return false;
    }
    return ix_gather_body_stmt_ok(e->block, r, inner, ninner, key_local);
}

static bool ix_gather_body_stmt_ok(const stmt *s, const ix_gather_reads *r, const stmt *const *inner, const int ninner,
                                   const stmt *key_local)
{
    if (!s) return true;
    switch (s->kind) {
    case S_RETURN:
    case S_FAIL:
        return false;
    case S_BLOCK:
        for (int i = 0; i < s->stmts.count; i++) {
            if (!ix_gather_body_stmt_ok(s->stmts.items[i], r, inner, ninner, key_local)) return false;
        }
        return true;
    case S_IF:
        return ix_gather_body_expr_ok(s->cond, r, inner, ninner, key_local)
            && ix_gather_body_stmt_ok(s->then_stmt, r, inner, ninner, key_local)
            && ix_gather_body_stmt_ok(s->else_stmt, r, inner, ninner, key_local);
    case S_VAR:
        return ix_gather_body_expr_ok(s->value, r, inner, ninner, key_local);
    case S_ASSIGN:
        if (s->property_set || ix_gather_conflicts_write(r, s->target, inner, ninner, key_local)) return false;
        return ix_gather_body_expr_ok(s->target, r, inner, ninner, key_local)
            && ix_gather_body_expr_ok(s->value, r, inner, ninner, key_local);
    case S_EXPR:
        return ix_gather_body_expr_ok(s->value, r, inner, ninner, key_local);
    case S_WHILE:
    case S_FOR:
        return ix_gather_body_stmt_ok(s->init, r, inner, ninner, key_local)
            && ix_gather_body_expr_ok(s->cond, r, inner, ninner, key_local)
            && ix_gather_body_stmt_ok(s->step, r, inner, ninner, key_local)
            && ix_gather_body_stmt_ok(s->then_stmt, r, inner, ninner, key_local);
    case S_FOREACH:
    case S_PARALLEL:
        return ix_gather_body_expr_ok(s->value, r, inner, ninner, key_local)
            && ix_gather_body_stmt_ok(s->then_stmt, r, inner, ninner, key_local);
    case S_SWITCH:
        if (!ix_gather_body_expr_ok(s->value, r, inner, ninner, key_local)) return false;
        for (int i = 0; i < s->cases.count; i++) {
            for (int k = 0; k < s->cases.items[i].body.count; k++) {
                if (!ix_gather_body_stmt_ok(s->cases.items[i].body.items[k], r, inner, ninner, key_local)) return false;
            }
        }
        return true;
    case S_BREAK:
    case S_CONTINUE:
        return true;
    default:
        return false;
    }
}

static bool ix_gather_const_int(const expr *e, int64_t *out, const int depth)
{
    if (!e || depth > 8) return false;
    switch (e->kind) {
    case E_INT:
        *out = e->int_value;
        return true;
    case E_NAME:
    case E_MEMBER:
        if (e->bind == BIND_CONST && e->constant && !e->constant->build_fn && e->constant->value) {
            return ix_gather_const_int(e->constant->value, out, depth + 1);
        }
        return false;
    case E_UNARY: {
        int64_t v = 0;
        if (e->op == T_PLUS) return ix_gather_const_int(e->lhs, out, depth + 1);
        if (e->op == T_MINUS && ix_gather_const_int(e->lhs, &v, depth + 1) && v != INT64_MIN) {
            *out = -v;
            return true;
        }
        return false;
    }
    default:
        return false;
    }
}

static bool ix_gather_step_inc(const stmt *s, const stmt *loop_var, int64_t *inc)
{
    if (!s || !loop_var) return false;
    if (s->kind == S_EXPR && s->value && s->value->kind == E_STEP) return ix_gather_step_inc(s->value->step, loop_var, inc);
    if (s->kind != S_ASSIGN || !s->target || s->target->kind != E_NAME || s->target->bind != BIND_LOCAL || s->target->local != loop_var)
        return false;
    if (s->op == T_PLUS_PLUS) {
        *inc = 1;
        return true;
    }
    int64_t k = 0;
    if (s->op == T_PLUS_ASSIGN && ix_gather_const_int(s->value, &k, 0) && k >= 1 && k <= 1024) {
        *inc = k;
        return true;
    }
    if (s->op == T_ASSIGN && s->value && s->value->kind == E_BINARY && s->value->op == T_PLUS
        && s->value->lhs && s->value->lhs->kind == E_NAME && s->value->lhs->bind == BIND_LOCAL && s->value->lhs->local == loop_var
        && ix_gather_const_int(s->value->rhs, &k, 0) && k >= 1 && k <= 1024) {
        *inc = k;
        return true;
    }
    return false;
}

static bool ix_gather_expr_uses_locals(const expr *e, const stmt *const *locals, const int n)
{
    if (!e) return false;
    if (e->kind == E_NAME && e->bind == BIND_LOCAL && e->local) {
        if (ix_gather_is_inner_local(e->local, locals, n)) return true;
    }
    if (ix_gather_expr_uses_locals(e->object, locals, n)) return true;
    if (ix_gather_expr_uses_locals(e->lhs, locals, n)) return true;
    if (ix_gather_expr_uses_locals(e->rhs, locals, n)) return true;
    if (ix_gather_expr_uses_locals(e->cond, locals, n)) return true;
    for (int i = 0; i < e->args.count; i++) {
        if (ix_gather_expr_uses_locals(e->args.items[i], locals, n)) return true;
    }
    for (int i = 0; i < e->inits.count; i++) {
        if (ix_gather_expr_uses_locals(e->inits.items[i].value, locals, n)) return true;
    }
    return false;
}

static bool ix_gather_same_expr(const expr *a, const expr *b, const int depth)
{
    if (a == b) return true;
    if (!a || !b || depth > 16 || a->kind != b->kind || a->type.kind != b->type.kind) return false;
    switch (a->kind) {
    case E_INT:
        return a->int_value == b->int_value;
    case E_NAME:
        if (a->bind != b->bind) return false;
        if (a->bind == BIND_LOCAL) return a->local && a->local == b->local;
        if (a->bind == BIND_PARAM) return a->param && a->param == b->param;
        if (a->bind == BIND_CONST) return a->constant && a->constant == b->constant;
        return false;
    case E_MEMBER:
        if (a->bind != b->bind || a->property || b->property || a->edge != EDGE_NONE || b->edge != EDGE_NONE
            || a->local_field != b->local_field || a->c_constant != b->c_constant
            || a->enum_member != b->enum_member || a->swizzle_len != b->swizzle_len) {
            return false;
        }
        if (a->swizzle_len > 0) {
            for (int i = 0; i < a->swizzle_len; i++) {
                if (a->swizzle[i] != b->swizzle[i]) return false;
            }
        } else if (a->field || b->field) {
            if (!a->field || a->field != b->field) return false;
        } else if (a->constant || b->constant) {
            if (!a->constant || a->constant != b->constant) return false;
        } else {
            return false;
        }
        return ix_gather_same_expr(a->object, b->object, depth + 1);
    case E_UNARY:
        return !a->method && !b->method && a->op == b->op && ix_gather_same_expr(a->lhs, b->lhs, depth + 1);
    case E_BINARY:
        return !a->method && !b->method && a->op == b->op && ix_gather_same_expr(a->lhs, b->lhs, depth + 1)
            && ix_gather_same_expr(a->rhs, b->rhs, depth + 1);
    default:
        return false;
    }
}

// Unfolds an immutable S_VAR declared immediately before `outer` in the same statement run (with only pure
// immutable S_VARs in between, so nothing read by its initializer can have been mutated before `outer`).
static const expr *ix_gather_unfold_local(const gen *g, const stmt *outer, const expr *e, const int depth)
{
    if (!e || depth > 4 || e->kind != E_NAME || e->bind != BIND_LOCAL || !e->local) return e;
    if (!g->run || g->run_at < 0 || g->run_at >= g->run_count || g->run[g->run_at] != outer) return e;
    for (int j = g->run_at - 1; j >= 0; j--) {
        const stmt *st = g->run[j];
        if (!st || st->kind != S_VAR || st->is_mut || st->out_decl || st->delayed || !st->value
            || !ix_gather_pure_expr(st->value)) {
            return e;
        }
        if (st == e->local) {
            if (st->type.kind != st->value->type.kind) return e;
            return ix_gather_unfold_local(g, outer, st->value, depth + 1);
        }
    }
    return e;
}

static bool ix_gather_affine(const expr *e, const expr **base, int64_t *off)
{
    if (!e || (e->type.kind != TY_INT && e->type.kind != TY_LONG)) return false;
    if (e->kind == E_BINARY && (e->op == T_PLUS || e->op == T_MINUS)) {
        int64_t c = 0;
        if (ix_gather_const_int(e->rhs, &c, 0) && c >= -1000000 && c <= 1000000
            && e->lhs && e->lhs->type.kind == e->type.kind) {
            *base = e->lhs;
            *off = e->op == T_PLUS ? c : -c;
            return true;
        }
        if (e->op == T_PLUS && ix_gather_const_int(e->lhs, &c, 0) && c >= -1000000 && c <= 1000000
            && e->rhs && e->rhs->type.kind == e->type.kind) {
            *base = e->rhs;
            *off = c;
            return true;
        }
    }
    *base = e;
    *off = 0;
    return true;
}

static bool ix_gather_div_affine(const expr *e, const expr **base, int64_t *off, int64_t *div_out)
{
    if (!e || e->kind != E_BINARY || e->op != T_SLASH || (e->type.kind != TY_INT && e->type.kind != TY_LONG))
        return false;
    int64_t d = 0;
    if (!ix_gather_const_int(e->rhs, &d, 0) || d < 2 || d > 1000000) return false;
    if (!e->lhs || e->lhs->type.kind != e->type.kind) return false;
    if (!ix_gather_affine(e->lhs, base, off)) return false;
    *div_out = d;
    return true;
}

// Statically proves total loop iterations <= 64 so the gather loop needs no chunked-drain machinery.
// Handles constant bounds, divided windows `(base + c1) / D .. (base + c2) / D` (D >= 2, c1 <= c2), and
// `<`-bounded affine windows `base + c1 ..< base + c2` with step +1; also returns the tight buffer size.
static bool ix_gather_bounded_64(const gen *g, const stmt *outer, const stmt *const *loops, const int depth,
                                 const stmt *const *inner_locals, const int ninner, uint32_t *max_trips_out)
{
    uint64_t total = 1u;
    for (int d = 0; d < depth; d++) {
        const stmt *l = loops[d];
        if (l->init->type.kind != TY_INT && l->init->type.kind != TY_LONG) return false;
        if (!l->cond || l->cond->kind != E_BINARY || (l->cond->op != T_LT && l->cond->op != T_LE)) return false;
        if (!l->cond->lhs || l->cond->lhs->kind != E_NAME || l->cond->lhs->bind != BIND_LOCAL || l->cond->lhs->local != l->init)
            return false;
        int64_t inc = 0;
        if (!ix_gather_step_inc(l->step, l->init, &inc)) return false;
        const expr *lo_e = ix_gather_unfold_local(g, outer, l->init->value, 0);
        const expr *hi_e = ix_gather_unfold_local(g, outer, l->cond->rhs, 0);
        int64_t lo = 0, hi = 0;
        uint64_t trips = 0u;
        if (ix_gather_const_int(lo_e, &lo, 0) && ix_gather_const_int(hi_e, &hi, 0)) {
            if (lo < -1000000 || hi > 1000000) return false;
            const int64_t end = l->cond->op == T_LE ? hi + 1 : hi;
            if (lo >= end) {
                total = 0u;
                continue;
            }
            trips = (uint64_t)((end - lo + inc - 1) / inc);
        } else {
            if (!lo_e || !hi_e || lo_e->type.kind != l->init->type.kind || hi_e->type.kind != l->init->type.kind)
                return false;
            const expr *b1 = NULL, *b2 = NULL;
            int64_t c1 = 0, c2 = 0, d1 = 0, d2 = 0;
            if (ix_gather_div_affine(lo_e, &b1, &c1, &d1) && ix_gather_div_affine(hi_e, &b2, &c2, &d2)
                && d1 == d2 && c1 <= c2 && c2 - c1 <= 1000000
                && !ix_gather_expr_uses_locals(b1, inner_locals, ninner)
                && ix_gather_same_expr(b1, b2, 0)) {
                // With D >= 2 and c1 <= c2, hi <= MAX/2 (step cannot wrap) and single-sided wrap makes lo > hi (0 trips);
                // otherwise trunc(hi) - trunc(lo) <= ceil((c2 - c1) / D).
                const int64_t span = (c2 - c1 + d1 - 1) / d1 + (l->cond->op == T_LE ? 1 : 0);
                if (span == 0) {
                    total = 0u;
                    continue;
                }
                trips = (uint64_t)((span + inc - 1) / inc);
            } else if (l->cond->op == T_LT && inc == 1
                       && ix_gather_affine(lo_e, &b1, &c1) && ix_gather_affine(hi_e, &b2, &c2)
                       && c1 <= c2 && c2 - c1 <= 64
                       && !ix_gather_expr_uses_locals(b1, inner_locals, ninner)
                       && ix_gather_same_expr(b1, b2, 0)) {
                // Strict `<` with inc == 1 cannot wrap at INT_MAX; single-sided wrap makes lo > hi (0 trips).
                if (c1 == c2) {
                    total = 0u;
                    continue;
                }
                trips = (uint64_t)(c2 - c1);
            } else {
                return false;
            }
        }
        if (trips > 64u || total > 64u / trips) return false;
        total *= trips;
    }
    if (total > 64u) return false;
    *max_trips_out = total ? (uint32_t)total : 1u;
    return true;
}

static bool gen_indexed_gather_for(gen *g, const stmt *outer)
{
    if (!g->ix_any || !g->ix_quick || !outer || outer->kind != S_FOR) return false;
    const stmt *loops[IX_GATHER_DEPTH_MOST];
    const stmt *prefixes[IX_GATHER_PREFIX_MOST];
    int prefix_from[IX_GATHER_DEPTH_MOST], prefix_to[IX_GATHER_DEPTH_MOST];
    const stmt *inner_locals[IX_GATHER_DEPTH_MOST + IX_GATHER_PREFIX_MOST];
    int depth = 0, nprefix = 0, ninner = 0;
    const stmt *cur = outer;
    const stmt *fe = NULL;
    while (cur && cur->kind == S_FOR && depth < IX_GATHER_DEPTH_MOST) {
        if (!cur->init || cur->init->kind != S_VAR || !(cur->init->is_mut || cur->init->loop_var)
            || cur->init->out_decl || cur->init->delayed || !cur->init->value
            || type_has_text(cur->init->type) || typed_list_local(g, cur->init)
            || !ix_gather_pure_expr(cur->init->value)) return false;
        if (!ix_gather_pure_expr(cur->cond) || !ix_gather_pure_step(cur->step, cur->init)) return false;
        for (int i = 0; i < ninner; i++) {
            if (str_eq(inner_locals[i]->name, cur->init->name)) return false;
        }
        loops[depth] = cur;
        inner_locals[ninner++] = cur->init;
        prefix_from[depth] = nprefix;
        const stmt *body = cur->then_stmt;
        if (!body) return false;
        const stmt *tail = body;
        if (body->kind == S_BLOCK) {
            if (body->stmts.count == 0) return false;
            for (int i = 0; i + 1 < body->stmts.count; i++) {
                const stmt *st = body->stmts.items[i];
                if (st->kind != S_VAR || st->is_mut || st->out_decl || st->delayed || !st->value
                    || type_has_text(st->type) || typed_list_local(g, st)
                    || !ix_gather_pure_expr(st->value) || nprefix >= IX_GATHER_PREFIX_MOST) return false;
                for (int k = 0; k < ninner; k++) {
                    if (str_eq(inner_locals[k]->name, st->name)) return false;
                }
                prefixes[nprefix++] = st;
                inner_locals[ninner++] = st;
            }
            tail = body->stmts.items[body->stmts.count - 1];
        }
        prefix_to[depth] = nprefix;
        depth++;
        if (tail->kind == S_FOREACH) {
            fe = tail;
            break;
        }
        if (tail->kind == S_FOR) {
            cur = tail;
            continue;
        }
        return false;
    }
    if (!fe || !fe->index || !fe->query) return false;
    const loop_index *plan = fe->index;
    if (!ix_plan_fits(plan) || plan->exact != 1 || ix_doubles(plan) != 0 || plan->filter_count != 0) return false;
    const bound *kb = plan->keys[0].lo;
    if (!kb || kb != plan->keys[0].hi || kb->op != BOUND_LEAF || kb->inexact || kb->comp >= 0 || !kb->leaf) return false;
    if (!ix_gather_pure_expr(kb->leaf)) return false;
    const stmt *key_local = NULL;
    if (kb->leaf->kind == E_NAME && kb->leaf->bind == BIND_LOCAL && kb->leaf->local) {
        if (ix_gather_is_inner_local(kb->leaf->local, inner_locals, ninner)) {
            key_local = kb->leaf->local;
            if (!ix_gather_exact_type(key_local->type)) return false;
        }
    }

    // Collect reads of outer loop headers, prefixes, and key expression; verify fe->then_stmt doesn't interfere.
    ix_gather_reads reads_set = {0};
    for (int d = 0; d < depth; d++) {
        ix_gather_collect_expr(&reads_set, loops[d]->init->value, inner_locals, ninner);
        ix_gather_collect_expr(&reads_set, loops[d]->cond, inner_locals, ninner);
        if (loops[d]->step->kind == S_ASSIGN) ix_gather_collect_expr(&reads_set, loops[d]->step->value, inner_locals, ninner);
        else if (loops[d]->step->kind == S_EXPR) ix_gather_collect_expr(&reads_set, loops[d]->step->value, inner_locals, ninner);
    }
    for (int p = 0; p < nprefix; p++) ix_gather_collect_expr(&reads_set, prefixes[p]->value, inner_locals, ninner);
    ix_gather_collect_expr(&reads_set, kb->leaf, inner_locals, ninner);
    if (reads_set.overflow) return false;
    if (!ix_gather_body_stmt_ok(fe->then_stmt, &reads_set, inner_locals, ninner, key_local)) return false;

    // Verify the inner foreach matches the exact BODY_QUICK direct-walk contract.
    ix_query x = {0};
    x.q = fe->query;
    x.row = x.q->type.decl;
    const bool borrowed = x.q->function_param;
    const borrow_source source = borrowed ? query_source(g->routine, g->borrow, x.q) : (borrow_source){0};
    x.selection = borrowed ? source_query(source) : x.q;
    if (x.selection->query_rows || x.selection->query_local || x.q->local_use) return false;
    x.world = borrowed ? local_cname(g, x.q->name) : "purr_w";
    int row_lanes = 0;
    for (int i = 0; i < x.q->query.count; i++) if (param_binding(&x.q->query.items[i])) row_lanes += comp_lanes(x.q->query.items[i].type.decl);
    x.layouts = loop_layouts_of(g, x.selection, NULL, 0, row_lanes);
    int off = -1, size = 0;
    x.binding[0] = ix_path_binding(&x, plan->keys[0].path, plan->keys[0].comp, &off, &size);
    if (x.binding[0] < 0 || x.binding[0] >= 64) return false;
    const decl *comp = x.q->query.items[x.binding[0]].type.decl;
    const int width = comp_width(comp), lanes = comp_lanes(comp);
    if (off < 0 || size <= 0 || off + size > lanes * width) {
        x.lane_lo[0] = 0;
        x.lane_hi[0] = lanes - 1;
    } else {
        x.lane_lo[0] = off / width;
        x.lane_hi[0] = (off + size - 1) / width;
    }
    bool *before = arena_alloc((size_t)(x.q->query.count ? x.q->query.count : 1) * sizeof *before);
    bool any_before = false;
    for (int i = 0; i < x.q->query.count; i++) any_before |= before[i] = query_binding_previous(x.q, x.selection, i);
    if (any_before) return false;
    x.before = false;
    int admitted_count = 0, only_arch = -1;
    for (int a = 0; a < g->prog->archetypes.count; a++) {
        if (query_admits(g, x.selection, a)) {
            admitted_count++;
            only_arch = a;
        }
    }
    if (admitted_count == 0 || admitted_count > IX_ORDERED) return false;
    const uint32_t phase = ix_query_phase(g, &x, plan);
    const bool is_fast = (ix_fast(g) && strcmp(x.world, "purr_w") == 0
        && (!world_reads_own_writes(g->code) || !ix_system_writes_query(g, g->code, &x, plan)))
        && phase > 0u && phase < (1u << 20);
    if (!is_fast || g->ix_fn_caches <= 0 || g->ix_fn_slot >= g->ix_fn_caches || g->ix_fn_slot >= 64) return false;
    if (ix_stmt_count(fe->then_stmt) != 0 || fe->rows_put) return false;
    const decl *cause_code = NULL;
    const bool causes = loop_causes(g, fe, &cause_code);
    if (causes) return false;

    // Committed: consume fn_slot and emit bounded-stack chunked gather + walk.
    const int fn_slot = g->ix_fn_slot++;
    const bool share_site = !borrowed && strcmp(x.world, "purr_w") == 0;
    const int site = share_site ? ix_site_shared(g, fe, ix_query_plan_text(g, &x, plan)) : ix_site(g, fe);
    ix_used(g, fe);
    g->ix_quick_mask |= UINT64_C(1) << fn_slot;
    const char *name = local_cname(g, fe->name);
    const bool entity_read = ix_reads_entity_stmt(fe->then_stmt, fe->name, x.row->fields.items[0].name);
    query_lane_read *reads = arena_alloc((size_t)x.q->query.count * sizeof *reads);
    memset(reads, 0, (size_t)x.q->query.count * sizeof *reads);
    for (int i = 0, f = 1; i < x.q->query.count; i++) {
        const param *p = &x.q->query.items[i];
        if (!param_binding(p)) continue;
        const field *binding = &x.row->fields.items[f++];
        reads[i].some = match_query_lanes(g, fe, p, binding, reads[i].words);
    }
    const ix_direct d = {name, before, false, false, entity_read, false, false, reads, NULL,
                         admitted_count == 1 ? only_arch : -1, fn_slot};

    sb *o = &g->c;
    uint32_t max_trips = 64u;
    const bool bounded_64 = ix_gather_bounded_64(g, outer, loops, depth, inner_locals, ninner, &max_trips);
    bool hoist_init[IX_GATHER_DEPTH_MOST] = {0};
    for (int ld = 1; ld < depth; ld++) {
        const stmt *iv = loops[ld]->init;
        int64_t dummy = 0;
        if ((iv->type.kind == TY_INT || iv->type.kind == TY_LONG) && !local_borrows(g, iv)
            && !ix_gather_const_int(iv->value, &dummy, 0)
            && !ix_gather_expr_uses_locals(iv->value, inner_locals, ninner)) {
            hoist_init[ld] = true;
        }
    }
    const char *drain = (!bounded_64 && depth > 1) ? made_up(g, "xgdrain") : NULL;
    line(g, o, "{ // Gathered buckets for nested loops: %s", loop_index_summary(fe));
    g->indent++;
    for (int ld = 1; ld < depth; ld++) {
        if (!hoist_init[ld]) continue;
        const stmt *iv = loops[ld]->init;
        indent(g, o);
        sb_printf(o, "const %s purr_xgl%d = ", c_type(iv->type), ld);
        gen_value_of(g, o, iv->value, iv->type);
        sb_put(o, ";\n");
    }
    const bool dense_need_key = key_local != NULL;
    const bool dense_key_i32 = dense_need_key && key_local->type.kind == TY_INT && kb->leaf->type.kind == TY_INT;
    line(g, o, "if (purr_xq%d.dense_heads) {", fn_slot);
    g->indent++;
    for (int mode = 0; mode < 2; mode++) {
        const bool is_dense = mode == 0;
        if (mode == 1) {
            g->indent--;
            line(g, o, "} else {");
            g->indent++;
        }
        const char *mdrain = (!bounded_64 && depth > 1) ? made_up(g, "xgdrain") : NULL;
        if (is_dense) {
            line(g, o, "uint16_t purr_xgf[%u];", max_trips);
            if (dense_need_key) line(g, o, "%s purr_xgk[%u];", dense_key_i32 ? "int32_t" : "int64_t", max_trips);
            line(g, o, "const uint16_t *const purr_xgdh = purr_xq%d.dense_heads;", fn_slot);
            line(g, o, "const uint64_t purr_xgbase = (uint64_t)purr_xq%d.dense_base;", fn_slot);
            line(g, o, "const uint32_t purr_xgspan = purr_xq%d.dense_span;", fn_slot);
        } else {
            line(g, o, "uint32_t purr_xgf[%u];", max_trips);
            line(g, o, "int64_t purr_xgk[%u];", max_trips);
        }
        if (bounded_64) {
            line(g, o, "uint32_t purr_xgn = 0u;");
            for (int ld = 0; ld < depth; ld++) {
                line(g, o, "{");
                g->indent++;
                if (hoist_init[ld]) {
                    const stmt *iv = loops[ld]->init;
                    const char *vname = local_cname(g, iv->name);
                    line(g, o, "%s %s = purr_xgl%d; (void)%s;", c_type(iv->type), vname, ld, vname);
                } else {
                    gen_stmt(g, loops[ld]->init);
                }
                line(g, o, "while (%s) {", loops[ld]->cond ? condition_text(g, loops[ld]->cond) : "1");
                g->indent++;
                for (int p = prefix_from[ld]; p < prefix_to[ld]; p++) gen_stmt(g, prefixes[p]);
            }
            line(g, o, "const int64_t purr_xgkv = (int64_t)(%s);", expr_text(g, kb->leaf));
            if (is_dense) {
                line(g, o, "const uint64_t purr_xgd = (uint64_t)purr_xgkv - purr_xgbase;");
                line(g, o, "const uint16_t purr_xgfirst = purr_xgd < purr_xgspan ? purr_xgdh[purr_xgd] : 0u;");
            } else {
                line(g, o, "const uint64_t purr_xghv = purr_index_hash_one(purr_xgkv);");
                line(g, o, "const uint32_t purr_xgfirst = purr_xq%d.heads[purr_index_slot(purr_xghv, purr_xq%d.mask)];", fn_slot, fn_slot);
            }
            line(g, o, "purr_xgf[purr_xgn] = purr_xgfirst;");
            if (!is_dense) line(g, o, "purr_xgk[purr_xgn] = purr_xgkv;");
            else if (dense_need_key) line(g, o, "purr_xgk[purr_xgn] = %spurr_xgkv;", dense_key_i32 ? "(int32_t)" : "");
            line(g, o, "purr_xgn += (uint32_t)(purr_xgfirst != 0u);");
            for (int ld = depth - 1; ld >= 0; ld--) {
                gen_stmt(g, loops[ld]->step);
                g->indent--;
                line(g, o, "}");
                g->indent--;
                line(g, o, "}");
            }
        } else {
            gen_stmt(g, loops[0]->init);
            if (depth > 1) {
                line(g, o, "bool purr_xgresume = false;");
                for (int ld = 1; ld < depth; ld++) {
                    const stmt *iv = loops[ld]->init;
                    const char *vname = local_cname(g, iv->name);
                    indent(g, o);
                    sb_printf(o, "%s %s = ", c_type(iv->type), vname);
                    gen_default(g, o, iv->type);
                    sb_put(o, ";\n");
                    line(g, o, "(void)%s;", vname);
                }
            }
            line(g, o, "for (;;) {");
            g->indent++;
            line(g, o, "uint32_t purr_xgn = 0u;");
            line(g, o, "bool purr_xgfull = false;");
            for (int ld = 0; ld < depth; ld++) {
                if (ld > 0) {
                    const stmt *iv = loops[ld]->init;
                    const char *vname = local_cname(g, iv->name);
                    line(g, o, "if (__builtin_expect(!purr_xgresume, 1)) {");
                    g->indent++;
                    if (hoist_init[ld]) {
                        line(g, o, "%s = purr_xgl%d;", vname, ld);
                    } else {
                        indent(g, o);
                        sb_printf(o, "%s = ", vname);
                        if (local_borrows(g, iv)) gen_as(g, o, iv->value, iv->type);
                        else gen_value_of(g, o, iv->value, iv->type);
                        sb_put(o, ";\n");
                    }
                    g->indent--;
                    if (ld + 1 == depth) line(g, o, "} else { purr_xgresume = false; }");
                    else line(g, o, "}");
                }
                line(g, o, "while (%s) {", loops[ld]->cond ? condition_text(g, loops[ld]->cond) : "1");
                g->indent++;
                for (int p = prefix_from[ld]; p < prefix_to[ld]; p++) gen_stmt(g, prefixes[p]);
            }
            line(g, o, "const int64_t purr_xgkv = (int64_t)(%s);", expr_text(g, kb->leaf));
            if (is_dense) {
                line(g, o, "const uint64_t purr_xgd = (uint64_t)purr_xgkv - purr_xgbase;");
                line(g, o, "const uint16_t purr_xgfirst = purr_xgd < purr_xgspan ? purr_xgdh[purr_xgd] : 0u;");
            } else {
                line(g, o, "const uint64_t purr_xghv = purr_index_hash_one(purr_xgkv);");
                line(g, o, "const uint32_t purr_xgfirst = purr_xq%d.heads[purr_index_slot(purr_xghv, purr_xq%d.mask)];", fn_slot, fn_slot);
            }
            line(g, o, "purr_xgf[purr_xgn] = purr_xgfirst;");
            if (!is_dense) line(g, o, "purr_xgk[purr_xgn] = purr_xgkv;");
            else if (dense_need_key) line(g, o, "purr_xgk[purr_xgn] = %spurr_xgkv;", dense_key_i32 ? "(int32_t)" : "");
            line(g, o, "purr_xgn += (uint32_t)(purr_xgfirst != 0u);");
            gen_stmt(g, loops[depth - 1]->step);
            if (depth == 1) line(g, o, "if (__builtin_expect(purr_xgn == 64u, 0)) { purr_xgfull = true; break; }");
            else line(g, o, "if (__builtin_expect(purr_xgn == 64u, 0)) { purr_xgfull = true; purr_xgresume = true; goto %s; }", mdrain);
            g->indent--;
            line(g, o, "}");
            for (int ld = depth - 2; ld >= 0; ld--) {
                gen_stmt(g, loops[ld]->step);
                g->indent--;
                line(g, o, "}");
            }
            if (depth > 1) line(g, o, "%s:;", mdrain);
        }
        line(g, o, "%s purr_xfew[PURR_IX_RING];", is_dense ? "purr_index_dense_entry" : "purr_index_followed_entry");
        line(g, o, "for (uint32_t purr_xgi = 0u; purr_xgi < purr_xgn; purr_xgi++) {");
        g->indent++;
        line(g, o, "const uint32_t purr_xfirst = purr_xgf[purr_xgi];");
        if (!is_dense) {
            line(g, o, "const int64_t purr_xeq[1] = {purr_xgk[purr_xgi]}; (void)purr_xeq;");
            line(g, o, "const uint64_t purr_xhv = purr_index_hash_one(purr_xeq[0]);");
            if (key_local) {
                const char *kname = local_cname(g, key_local->name);
                line(g, o, "const %s %s = (%s)purr_xeq[0]; (void)%s;", c_type(key_local->type), kname, c_type(key_local->type), kname);
            }
        } else if (key_local) {
            const char *kname = local_cname(g, key_local->name);
            line(g, o, "const %s %s = (%s)purr_xgk[purr_xgi]; (void)%s;", c_type(key_local->type), kname, c_type(key_local->type), kname);
        }
        gen_ix_bucket(g, fe, &x, &d, is_dense, true, true);
        line(g, o, "if (__builtin_expect(purr_xfound > purr_xq%d.most, 0)) {", fn_slot);
        g->indent++;
        line(g, o, "if (purr_xq_c[%d].quick) {", fn_slot);
        g->indent++;
        indent(g, o);
        sb_printf(o, "(void)purr_ix_most(purr_ix_site_at(%s->purr_index_cache, %du), purr_xfound, 0u", x.world, site);
        for (int a = 0; a < g->prog->archetypes.count; a++) {
            if (query_admits(g, x.selection, a)) sb_printf(o, " + %s->%s.count", x.world, arch_name(g, a));
        }
        sb_put(o, ");\n");
        line(g, o, "purr_xq_c[%d] = (purr_ix_quick){0};", fn_slot);
        g->indent--;
        line(g, o, "}");
        g->indent--;
        line(g, o, "}");
        g->indent--;
        line(g, o, "}"); // closes `for (purr_xgi)`
        if (!bounded_64) {
            line(g, o, "if (__builtin_expect(!purr_xgfull, 1)) break;");
            g->indent--;
            line(g, o, "}"); // closes `for (;;)`
        }
    }
    g->indent--;
    line(g, o, "}");
    g->indent--;
    line(g, o, "}");
    (void)drain;
    return true;
}

// ---------------------------------------------------------------------------
// Rows made for the code: a view's (or a borrowed query's, from a view), made once a view's run, or a local
// handler's, a tick's record

typedef struct ix_rows {
    const param *q, *selection;
    const decl *owner; // The view or handler the rows were made for
    bool borrowed;
    int qi;
    sb array, count;   // As C
} ix_rows;

static bool ix_rows_of(gen *g, const stmt *s, ix_rows *r)
{
    memset(r, 0, sizeof *r);
    r->q = s->query;
    r->borrowed = r->q->function_param;
    const borrow_source source = r->borrowed ? query_source(g->routine, g->borrow, r->q) : (borrow_source){0};
    r->selection = r->borrowed ? source_query(source) : r->q;
    r->owner = r->borrowed ? source.owner : g->code;
    if (!r->selection->query_rows || !r->owner) return false;
    r->qi = r->borrowed ? source.index : query_index(g->code, r->q);
    if (r->borrowed) {
        sb_put(&r->array, local_cname(g, r->q->name));
        sb_put(&r->count, borrow_count_name(r->array.data));
    } else {
        sb_printf(&r->array, "purr_q%d", r->qi);
        sb_printf(&r->count, "purr_q%dn", r->qi);
    }
    return true;
}

// The row `index` of the rows, as the loop's row `name` (the query's row type, or for a borrowed query the
// helper's, filled from its source's as gen_query_walk does).
static void gen_ix_row_of(gen *g, const ix_rows *r, const char *name, const char *index)
{
    sb *o = &g->c;
    const decl *row = r->q->type.decl;
    if (!r->borrowed) {
        line(g, o, "const %s %s = %s[%s];", query_row_type(g->code, r->qi), name, r->array.data, index);
        return;
    }
    line(g, o, "struct {");
    g->indent++;
    for (int i = 0; i < row->fields.count; i++) line(g, o, "%s %s;", c_type(row->fields.items[i].type), field_cname(&row->fields.items[i]));
    g->indent--;
    line(g, o, "} %s;", name);
    const decl *source_row = r->selection->type.decl;
    for (int i = 0; i < row->fields.count; i++) {
        const field *f = &row->fields.items[i];
        const field *from = &source_row->fields.items[0];
        if (i) for (int k = 1; k < source_row->fields.count; k++) {
            if (f->type.kind == source_row->fields.items[k].type.kind && f->type.decl == source_row->fields.items[k].type.decl) {
                from = &source_row->fields.items[k];
                break;
            }
        }
        line(g, o, "%s.%s = %s[%s].%s;", name, field_cname(f), r->array.data, index, field_cname(from));
    }
}

// The candidates among the rows: purr_xo (NULL: every row, for few) and purr_xn, into `hits`. A view's are made
// once a view's run (counted, purr_ix_made), so their index is kept for that run at a site of the loop's own
// (purr_ix_static); a local handler's are a tick's record, made again for each: an index for each run.
static void gen_ix_rows_search(gen *g, const stmt *s, const ix_rows *r, const char *hits)
{
    sb *o = &g->c;
    const loop_index *plan = s->index;
    const bool kept = r->owner->is_view;
    gen_ix_bounds(g, plan, "purr_xlo", "purr_xhi");
    line(g, o, "purr_index_hits %s;", hits);
    line(g, o, "purr_index_hits_init(&%s);", hits);
    line(g, o, "const uint64_t *purr_xo = NULL; // NULL: every row");
    line(g, o, "uint32_t purr_xn = %s;", r->count.data);
    line(g, o, "if (%s >= PURR_IX_LEAST%s) {", r->count.data, ix_misses(g, plan) ? " && !purr_xmissing" : "");
    g->indent++;
    if (kept) line(g, o, "purr_ix_site *const purr_xs = purr_ix_static(%du); // Views run one at a time", ix_site(g, s));
    else line(g, o, "purr_ix_site *const purr_xs = NULL; // A tick's record of rows: an index of the loop's own");
    line(g, o, "purr_ix_walk purr_xw = {0};");
    line(g, o, "(void)purr_ix_hold(purr_xs, 0u, false); // Its lock, for checking it");
    if (kept) {
        line(g, o, "if (purr_xs) {");
        g->indent++;
        line(g, o, "purr_xw = purr_ix_walk_begin(purr_xs, 1u, false);");
        line(g, o, "purr_ix_num(&purr_xw, purr_ix_made);");
        line(g, o, "purr_ix_num(&purr_xw, (uint64_t)(uintptr_t)%s);", r->array.data);
        line(g, o, "purr_ix_num(&purr_xw, %s);", r->count.data);
        g->indent--;
        line(g, o, "}");
    }
    line(g, o, "bool purr_xown, purr_xbuild;");
    line(g, o, "purr_index *const purr_xi = purr_ix_take(purr_xs, &purr_xw, &purr_xown, &purr_xbuild);");
    line(g, o, "if (purr_xbuild) {");
    g->indent++;
    gen_ix_begin(g, plan, "purr_xi");
    line(g, o, "for (uint32_t purr_xq = 0; purr_xq < %s; purr_xq++) {", r->count.data);
    g->indent++;
    gen_ix_row_of(g, r, "purr_xr", "purr_xq");
    gen_ix_keys(g, plan, "purr_xr");
    gen_ix_add(g, plan, "purr_xi", "purr_xq");
    g->indent--;
    line(g, o, "}");
    line(g, o, "purr_index_end(purr_xi);");
    g->indent--;
    line(g, o, "}");
    line(g, o, "purr_ix_searching(purr_xs, purr_xown, 0u, false);");
    gen_ix_find(g, plan, "purr_xi", hits);
    line(g, o, "purr_ix_searched(purr_xs, purr_xi, purr_xown, false);");
    line(g, o, "purr_xo = %s.items;", hits);
    line(g, o, "purr_xn = %s.count;", hits);
    g->indent--;
    line(g, o, "}");
    line(g, o, "(void)purr_xlo;");
    line(g, o, "(void)purr_xhi;");
}

static bool gen_indexed_rows(gen *g, const stmt *s)
{
    if (!g->ix_any || !s->index || s->kind != S_FOREACH) return false;
    const loop_index *plan = s->index;
    if (!ix_plan_fits(plan)) return false;
    ix_rows r;
    if (!ix_rows_of(g, s, &r)) return false;
    // A local handler's rows are a tick's record, made again for each run: their index would be this run's alone
    // (gen_indexed_list says why that's the plain loop's)
    if (!r.owner->is_view && !s->indexed) {
        ix_used(g, s);
        return false;
    }
    ix_used(g, s);
    sb *o = &g->c;
    const char *name = local_cname(g, s->name);
    const char *end = made_up(g, "query_end");
    const char *hits = made_up(g, "xh");
    line(g, o, "{ // Through an index: %s", loop_index_summary(s));
    g->indent++;
    gen_query_fresh(g, r.q, name);
    gen_ix_rows_search(g, s, &r, hits);
    sb cleanup = {0};
    const int containers = ix_hits_open(g, hits, &cleanup);
    line(g, o, "for (uint32_t purr_xk = 0; purr_xk < purr_xn; purr_xk++) {");
    g->indent++;
    line(g, o, "const uint32_t purr_qi = purr_xo ? (uint32_t)purr_xo[purr_xk] : purr_xk;");
    line(g, o, "if (purr_qi >= %s) continue;", r.count.data);
    gen_ix_row_of(g, &r, name, "purr_qi");
    line(g, o, "(void)%s;", name);
    gen_query_field_refs(g, r.q, name);
    const gen_target loop = {g->frame, containers, true, true, end, false, made_up(g, "next"), false, true};
    vec_push(g->targets, loop);
    gen_body_stmt(g, s->then_stmt);
    const gen_target done = g->targets.items[--g->targets.count];
    if (done.next_used) line(g, o, "%s:;", done.next);
    g->indent--;
    line(g, o, "}");
    if (done.end_used) line(g, o, "%s:;", end);
    g->containers.count = containers - 1;
    line(g, o, "%s", cleanup.data);
    g->indent--;
    line(g, o, "}");
    return true;
}

// A parallel loop over rows made for the code: the candidate rows, copied into an array of the loop's own
// (purr_xrows, freed after the steps) that purr_rows and purr_rown then are. False: it isn't indexed.
static bool gen_ix_parallel_rows(gen *g, const stmt *s, const char *row)
{
    if (!g->ix_any || !s->index || s->kind != S_PARALLEL || !ix_plan_fits(s->index)) return false;
    ix_rows r;
    if (!ix_rows_of(g, s, &r) || r.borrowed) return false;
    ix_used(g, s);
    sb *o = &g->c;
    line(g, o, "const %s *purr_rows = %s;", row, r.array.data);
    line(g, o, "uint32_t purr_rown = %s;", r.count.data);
    line(g, o, "%s *purr_xrows = NULL;", row);
    line(g, o, "{ // Through an index: %s", loop_index_summary(s));
    g->indent++;
    gen_ix_rows_search(g, s, &r, "purr_xh");
    line(g, o, "if (purr_xo) {");
    g->indent++;
    line(g, o, "purr_xrows = purr_xn ? purr_alloc((size_t)purr_xn * sizeof *purr_xrows) : NULL;");
    line(g, o, "uint32_t purr_xm = 0u;");
    line(g, o, "for (uint32_t purr_xk = 0; purr_xk < purr_xn; purr_xk++) {");
    line(g, o, "    if (purr_xo[purr_xk] < %s) purr_xrows[purr_xm++] = %s[purr_xo[purr_xk]];", r.count.data, r.array.data);
    line(g, o, "}");
    line(g, o, "purr_rows = purr_xrows;");
    line(g, o, "purr_rown = purr_xm;");
    g->indent--;
    line(g, o, "}");
    line(g, o, "purr_index_hits_free(&purr_xh);");
    g->indent--;
    line(g, o, "}");
    return true;
}

// ---------------------------------------------------------------------------
// Lists
//
// A list in a singleton a system or a view only reads keeps its index in the world's cache for the run of the tick
// (or frame); a list in a local the code never writes after declaring it, in a site of the loop's own for as long as
// the declaration (its call stamp, purr_ix_call); any other list's index is the loop's own, made at each run.

// The world the list is read from for a site to hold for the code's run: a system's (the match), a view's (the
// local state's, by the frame), or NULL when the list could change while the code runs.
static const char *ix_list_world(const gen *g, const stmt *s)
{
    const decl *code = g->code;
    if (!code || g->routine || g->frame || g->task || g->par_loop || code->kind != DECL_SYSTEM) return NULL;
    if (code->is_handler || code->is_local || code->extern_system) return NULL;
    const expr *root = s->value;
    while (root && root->kind == E_MEMBER && root->object && root->field && !root->property && !root->local_field) root = root->object;
    if (!root || root->kind != E_NAME || root->bind != BIND_PARAM) return NULL;
    const param *p = root->param;
    if (p->mode != PARAM_READ || p->type.kind != TY_SINGLETON || !p->type.decl || p->type.decl->is_local || p->verified) return NULL;
    return code->is_view ? "purr_l" : "purr_w";
}

// The C name of a local's call stamp (gen_ix_stamp), when it has one where the loop is
static const char *ix_stamp_of(const gen *g, const stmt *local)
{
    if (!local || g->task) return NULL;
    for (int i = g->ix_stamped.count - 1; i >= 0; i--) {
        if (g->ix_stamped.items[i] == local) return g->ix_stamp_names.items[i];
    }
    return NULL;
}

// After a local's declaration: its stamp, a number no other declaration's run has, which an index of its list
// is kept with (a loop's index of a list in a local nothing writes).
static void gen_ix_stamp(gen *g, const stmt *s)
{
    if (!g->ix_any || g->task || s->kind != S_VAR) return;
    bool planned = false;
    for (int i = 0; i < g->ix_locals.count && !planned; i++) planned = g->ix_locals.items[i] == s;
    if (!planned) return;
    const char *name = made_up(g, "xcall");
    line(g, &g->c, "const uint64_t %s = purr_ix_call(); // Its list's index holds while this declaration does", name);
    line(g, &g->c, "(void)%s;", name);
    vec_push(g->ix_stamped, s);
    vec_push(g->ix_stamp_names, name);
}

static bool gen_indexed_list(gen *g, const stmt *s)
{
    if (!g->ix_any || !s->index || s->kind != S_FOREACH || s->value->type.kind != TY_LIST) return false;
    const loop_index *plan = s->index;
    if (!ix_plan_fits(plan)) return false;
    const char *world = ix_list_world(g, s);
    const char *stamp = world ? NULL : ix_stamp_of(g, plan->list_local);
    // No proof the list is as it was the run before: an index would be built for this run alone, a pass over
    // every element to take its keys and a sort, where the plain loop is one pass that tests them. So the plain
    // loop, unless the code asks for the index by name (`indexed foreach`).
    if (!world && !stamp && !s->indexed) {
        ix_used(g, s); // Seen to, as the plain loop
        return false;
    }
    ix_used(g, s);
    sb *o = &g->c;
    const int site = ix_site(g, s);
    const bool borrows = foreach_borrows(g, s, s->type);
    const int k = s->value->type.decl->index;
    const char *hits = made_up(g, "xh");
    const char *end = made_up(g, "loop_end");
    const int mark = task_mark(g);
    line(g, o, "{ // Through an index: %s", loop_index_summary(s));
    g->indent++;
    const char *list = foreach_value(g, s, NULL);
    gen_ix_bounds(g, plan, "purr_xlo", "purr_xhi");
    line(g, o, "purr_index_hits %s;", hits);
    line(g, o, "purr_index_hits_init(&%s);", hits);
    line(g, o, "const int32_t purr_xcount = purr_list_count(%s);", list);
    line(g, o, "const uint64_t *purr_xo = NULL; // NULL: every element");
    line(g, o, "uint32_t purr_xn = (uint32_t)purr_xcount;");
    line(g, o, "if (purr_xcount >= (int32_t)PURR_IX_LEAST%s) {", ix_misses(g, plan) ? " && !purr_xmissing" : "");
    g->indent++;
    const char *fast = world && ix_fast(g) && strcmp(world, "purr_w") == 0 ? "true" : "false";
    if (world) {
        line(g, o, "purr_ix_site *const purr_xs = purr_ix_site_at(%s->purr_index_cache, %du);", world, site);
        line(g, o, "const bool purr_xheld = purr_ix_hold(purr_xs, %s->purr_index_cache->epoch, %s);", world, fast);
    } else if (stamp) {
        line(g, o, "purr_ix_site *const purr_xs = purr_ix_static(%du);", site);
        line(g, o, "const bool purr_xheld = purr_ix_hold(purr_xs, 0u, false);");
    } else {
        line(g, o, "purr_ix_site *const purr_xs = NULL; // No proof the list is as it was: an index of the loop's own");
        line(g, o, "const bool purr_xheld = false;");
    }
    line(g, o, "if (purr_xheld) {");
    g->indent++;
    gen_ix_find(g, plan, "purr_xs->ix", hits);
    g->indent--;
    line(g, o, "} else {");
    g->indent++;
    line(g, o, "purr_ix_walk purr_xw = {0};");
    line(g, o, "if (purr_xs) {");
    g->indent++;
    line(g, o, "purr_xw = purr_ix_walk_begin(purr_xs, %lluull, false);",
         (unsigned long long)ix_hash(c_type(s->type)) ^ (unsigned long long)plan->count
             ^ (unsigned long long)plan->exact << 8);
    if (world) {
        line(g, o, "purr_ix_num(&purr_xw, %s->purr_index_cache->epoch);", world);
        if (strcmp(world, "purr_l") == 0) line(g, o, "purr_ix_num(&purr_xw, (uint64_t)(uintptr_t)purr_w);");
    } else {
        line(g, o, "purr_ix_num(&purr_xw, %s);", stamp ? stamp : "0u");
    }
    line(g, o, "purr_ix_num(&purr_xw, (uint64_t)(%s).at);", list);
    line(g, o, "purr_ix_num(&purr_xw, (uint64_t)purr_xcount);");
    g->indent--;
    line(g, o, "}");
    line(g, o, "bool purr_xown, purr_xbuild;");
    line(g, o, "purr_index *const purr_xi = purr_ix_take(purr_xs, &purr_xw, &purr_xown, &purr_xbuild);");
    line(g, o, "if (purr_xbuild) {");
    g->indent++;
    gen_ix_begin(g, plan, "purr_xi");
    line(g, o, "for (int32_t purr_xe = 0; purr_xe < purr_xcount; purr_xe++) {");
    g->indent++;
    line(g, o, "const %s purr_xel = purr_list%d_get(%s, purr_xe);", elem_vtype(s->type), k, list);
    gen_ix_keys(g, plan, "purr_xel");
    gen_ix_add(g, plan, "purr_xi", "(uint64_t)purr_xe");
    g->indent--;
    line(g, o, "}");
    line(g, o, "purr_index_end(purr_xi);");
    g->indent--;
    line(g, o, "}");
    if (world) line(g, o, "purr_ix_searching(purr_xs, purr_xown, %s->purr_index_cache->epoch, %s);", world, fast);
    else line(g, o, "purr_ix_searching(purr_xs, purr_xown, 0u, false);");
    gen_ix_find(g, plan, "purr_xi", hits);
    line(g, o, "purr_ix_searched(purr_xs, purr_xi, purr_xown, false);");
    g->indent--;
    line(g, o, "}");
    line(g, o, "purr_xo = %s.items;", hits);
    line(g, o, "purr_xn = %s.count;", hits);
    g->indent--;
    line(g, o, "}");
    line(g, o, "(void)purr_xlo;");
    line(g, o, "(void)purr_xhi;");
    sb cleanup = {0};
    const int containers = ix_hits_open(g, hits, &cleanup);
    line(g, o, "for (uint32_t purr_xk = 0; purr_xk < purr_xn; purr_xk++) {");
    g->indent++;
    const int round = task_mark(g);
    const char *index = made_up(g, "i");
    line(g, o, "const int32_t %s = purr_xo ? (int32_t)purr_xo[purr_xk] : (int32_t)purr_xk;", index);
    const bool copy = type_has_list(s->type) && !borrows;
    line(g, o, "%s%s %s = %spurr_list%d_get(%s, %s)%s;", g->task || s->is_mut ? "" : "const ", elem_vtype(s->type), local_cname(g, s->name),
         copy ? element_copy_open(s->type) : "", k, list, index, copy ? ")" : "");
    line(g, o, "(void)%s;", local_cname(g, s->name));
    task_declare_local(g, local_cname(g, s->name), s->type, s);
    const gen_target loop = {g->frame, containers, true, true, end, false, made_up(g, "next"), false, false};
    vec_push(g->targets, loop);
    gen_body_stmt(g, s->then_stmt);
    const gen_target done = g->targets.items[--g->targets.count];
    if (done.next_used) line(g, o, "%s:;", done.next);
    task_pop(g, round);
    g->indent--;
    line(g, o, "}");
    if (done.end_used) line(g, o, "%s:;", end);
    g->containers.count = containers - 1;
    line(g, o, "%s", cleanup.data);
    g->indent--;
    line(g, o, "}");
    task_pop(g, mark);
    return true;
}

// ---------------------------------------------------------------------------
// A parallel loop over a list: its steps for the elements the index gives

static bool ix_par_list(const gen *g, const stmt *s)
{
    return g->ix_any && s->kind == S_PARALLEL && s->index && ix_plan_fits(s->index) && s->value
        && s->value->type.kind == TY_LIST;
}

// Before the steps: purr_xm, a bit for each element the index gives (NULL: every element, for a short list), of
// purr_xmn. The steps change elements, so the index is the loop's own, made from the list as the loop starts.
static void gen_ix_par_marks(gen *g, const stmt *s)
{
    ix_used(g, s);
    sb *o = &g->c;
    const loop_index *plan = s->index;
    const int k = s->value->type.decl->index;
    const char *list = expr_text(g, s->value);
    line(g, o, "uint64_t *purr_xm = NULL;");
    line(g, o, "int32_t purr_xmn = 0;");
    line(g, o, "{ // Through an index: %s", loop_index_summary(s));
    g->indent++;
    gen_ix_bounds(g, plan, "purr_xlo", "purr_xhi");
    line(g, o, "const int32_t purr_xcount = purr_list_count(%s);", list);
    line(g, o, "if (purr_xcount >= (int32_t)PURR_IX_LEAST%s) {", ix_misses(g, plan) ? " && !purr_xmissing" : "");
    g->indent++;
    line(g, o, "purr_index *const purr_xi = purr_index_make();");
    gen_ix_begin(g, plan, "purr_xi");
    line(g, o, "for (int32_t purr_xe = 0; purr_xe < purr_xcount; purr_xe++) {");
    g->indent++;
    line(g, o, "const %s purr_xel = purr_list%d_get(%s, purr_xe);", elem_vtype(list_elem(s->value->type.decl)), k, list);
    gen_ix_keys(g, plan, "purr_xel");
    gen_ix_add(g, plan, "purr_xi", "(uint64_t)purr_xe");
    g->indent--;
    line(g, o, "}");
    line(g, o, "purr_index_end(purr_xi);");
    line(g, o, "purr_index_hits purr_xh;");
    line(g, o, "purr_index_hits_init(&purr_xh);");
    gen_ix_find(g, plan, "purr_xi", "purr_xh");
    line(g, o, "purr_xm = purr_alloc_zeroed(((size_t)purr_xcount + 63u) / 64u, sizeof *purr_xm);");
    line(g, o, "for (uint32_t purr_xk = 0; purr_xk < purr_xh.count; purr_xk++) {");
    g->indent++;
    line(g, o, "const uint64_t purr_xo = purr_xh.items[purr_xk];");
    line(g, o, "if (purr_xo < (uint64_t)purr_xcount) purr_xm[purr_xo >> 6] |= (uint64_t)1 << (purr_xo & 63u);");
    g->indent--;
    line(g, o, "}");
    line(g, o, "purr_xmn = purr_xcount;");
    line(g, o, "purr_index_hits_free(&purr_xh);");
    line(g, o, "purr_index_free(purr_xi);");
    g->indent--;
    line(g, o, "}");
    line(g, o, "(void)purr_xlo;");
    line(g, o, "(void)purr_xhi;");
    g->indent--;
    line(g, o, "}");
}
