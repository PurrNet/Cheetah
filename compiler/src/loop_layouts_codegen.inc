// A loop over a query's rows in a function, a handler or a system, for the archetypes it takes. What it's written as
// for one archetype differs from what it is for the next in where its columns are and in little else, so from
// LOOP_SHARE_FROM of a kind on, or fewer where a row is wide (kinds_share), they share one body, which finds its table
// and its columns by purr_qa, the row's archetype (purr_arches, purr_comp_col_<Component>). A loop within a loop was
// written out for every two of them: 58 thousand lines for 20 of C# over the 188 kinds of object with a weapon
//
// What two archetypes of a kind have alike: which of the sparse components the query asks each row for they store,
// and which of the components the loop's body changes in place (qmut_entry).
#ifndef LOOP_SHARE_FROM
#define LOOP_SHARE_FROM 16 // Fewer keep a body each, with its columns' numbers written in it
#endif

typedef struct loop_layouts {
    const gen *g;
    const param *selection;
    int count;  // The archetypes the query takes
    int kinds;
    int *of;    // An archetype's kind, or -1 where the query doesn't take it
    int *sizes, *lasts; // A kind's archetypes, and the last of them, which its one body is written from
    int lanes;  // How many lanes a row's copy takes
    bool any;   // Whether some kind has one body for all of its archetypes
    bool match; // Of the match's world, not this machine's own
} loop_layouts;

static loop_layouts loop_layouts_of(const gen *g, const param *selection, const qmut_entry *muts, const int mut_count,
                                    const int lanes)
{
    const program *prog = g->prog;
    const int most = prog->archetypes.count + 1;
    loop_layouts out = {.g = g, .selection = selection, .match = !selection->query_local, .lanes = lanes};
    out.of = arena_alloc(sizeof(int) * (size_t)most);
    out.sizes = arena_alloc(sizeof(int) * (size_t)most);
    out.lasts = arena_alloc(sizeof(int) * (size_t)most);
    int *asked = arena_alloc(sizeof(int) * (size_t)(prog->components.count + mut_count + 1));
    int asks = 0;
    for (int c = 0; c < prog->components.count; c++) if (query_asks_rows(g, selection, c)) asked[asks++] = c;
    for (int i = 0; i < mut_count; i++) asked[asks++] = muts[i].comp->index;
    for (int a = 0; a < prog->archetypes.count; a++) {
        out.of[a] = -1;
        if (!query_admits(g, selection, a)) continue;
        out.count++;
        int kind = 0;
        for (; kind < out.kinds; kind++) {
            bool alike = true;
            for (int i = 0; alike && i < asks; i++) alike = arch_stores(g, a, asked[i]) == arch_stores(g, out.lasts[kind], asked[i]);
            if (alike) break;
        }
        if (kind == out.kinds) out.sizes[out.kinds++] = 0;
        out.of[a] = kind;
        out.lasts[kind] = a;
        out.any |= kinds_share(g, ++out.sizes[kind], LOOP_SHARE_FROM, lanes);
    }
    return out;
}

// Whether archetype `a` has no body of its own: it's in the one its kind shares
static bool layouts_shared(const loop_layouts *l, const int a)
{
    return l->of[a] >= 0 && kinds_share(l->g, l->sizes[l->of[a]], LOOP_SHARE_FROM, l->lanes);
}

// Whether a body is written at archetype `a`: its own, or its kind's
static bool layouts_body(const loop_layouts *l, const int a)
{
    return l->of[a] >= 0 && (!layouts_shared(l, a) || l->lasts[l->of[a]] == a);
}

// The labels of the body written at `a`, in a switch on the archetype
static void gen_layouts_cases(gen *g, const loop_layouts *l, const int a)
{
    if (!layouts_shared(l, a)) {
        line(g, &g->c, "case %d:", a);
        return;
    }
    sb cases = {0};
    int n = 0;
    for (int other = 0; other <= a; other++) {
        if (l->of[other] != l->of[a]) continue;
        sb_printf(&cases, "%scase %d:", n % 12 ? " " : "", other);
        if (++n % 12 == 0) {
            line(g, &g->c, "%s", cases.data);
            cases = (sb){0};
        }
    }
    if (cases.len) line(g, &g->c, "%s", cases.data);
}

// What a shared body reads its columns by, where `archetype` is the row's
static void gen_layouts_here(gen *g, const loop_layouts *l, const int a, const char *archetype)
{
    if (!layouts_shared(l, a)) return;
    if (archetype) line(g, &g->c, "const uint32_t purr_qa = %s;", archetype);
    line(g, &g->c, "const purr_columns *const purr_qcs = purr_arches[purr_qa].columns;");
    line(g, &g->c, "(void)purr_qcs;");
}

// Each archetype's place among those of the body written at `a`
static void gen_layouts_places(gen *g, const loop_layouts *l, const int a)
{
    sb *o = &g->c;
    indent(g, o);
    sb_printf(o, "static const uint16_t purr_query_places%d[PURR_ARCHETYPE_COUNT] = {", a);
    for (int other = 0, n = 0; other <= a; other++) {
        if (l->of[other] != l->of[a]) continue;
        sb_printf(o, "%s[%d] = %d", n ? ", " : "", other, n);
        n++;
    }
    sb_put(o, "};\n");
}

// Through the query's tables in the order of their archetypes. Between gen_layouts_walk and gen_layouts_walked,
// for each archetype with a body (layouts_body), gen_layouts_table and gen_layouts_tabled around what is done there.
static void gen_layouts_walk(gen *g, const loop_layouts *l)
{
    if (!l->any) return;
    sb *o = &g->c;
    line(g, o, "{");
    g->indent++;
    indent(g, o);
    sb_put(o, "static const uint16_t purr_query_tables[] = {");
    for (int a = 0, n = 0; a < g->prog->archetypes.count; a++) if (l->of[a] >= 0) sb_printf(o, "%s%d", n++ ? ", " : "", a);
    sb_put(o, "};\n");
    line(g, o, "for (uint32_t purr_qx = 0; purr_qx < %du; purr_qx++) {", l->count);
    g->indent++;
    line(g, o, "const uint32_t purr_qa = purr_query_tables[purr_qx];");
    if (l->kinds > 1) line(g, o, "switch (purr_qa) {");
}

static void gen_layouts_table(gen *g, const loop_layouts *l, const int a)
{
    if (l->any && l->kinds > 1) gen_layouts_cases(g, l, a);
    if (layouts_shared(l, a)) line(g, &g->c, "{ // %d kinds of entity", l->sizes[l->of[a]]);
    else line(g, &g->c, "{ // %s", arch_label(g, a));
    g->indent++;
    gen_layouts_here(g, l, a, NULL);
}

static void gen_layouts_tabled(gen *g, const loop_layouts *l)
{
    g->indent--;
    line(g, &g->c, l->any && l->kinds > 1 ? "} break;" : "}");
}

static void gen_layouts_walked(gen *g, const loop_layouts *l)
{
    if (!l->any) return;
    sb *o = &g->c;
    if (l->kinds > 1) line(g, o, "default: break; }");
    g->indent--;
    line(g, o, "}");
    g->indent--;
    line(g, o, "}");
}

// What a body has of archetype `a`, as C: its table, the descriptor of its columns, the first column of a component
// (and `offset` on from it), and the one that says which rows have a sparse component
static const char *layout_table(const loop_layouts *l, const char *world, const int a)
{
    sb b = {0};
    if (layouts_shared(l, a)) sb_printf(&b, "purr_%sarch_table_c(%s, purr_qa)", l->match ? "" : "local_", world);
    else sb_printf(&b, "&%s->%s", world, arch_name(l->g, a));
    return b.data;
}

static const char *layout_table_mut(const loop_layouts *l, const char *world, const int a)
{
    sb b = {0};
    if (layouts_shared(l, a)) sb_printf(&b, "purr_%sarch_table(%s, purr_qa)", l->match ? "" : "local_", world);
    else sb_printf(&b, "&%s->%s", world, arch_name(l->g, a));
    return b.data;
}

// ...and of the tables the tick kept, for a `previous` binding
static const char *layout_previous(const loop_layouts *l, const char *world, const int a)
{
    if (!layouts_shared(l, a)) return previous_table(world, a);
    sb b = {0};
    sb_printf(&b, "(const purr_table *)(const void *)((const uint8_t *)%s->purr_previous + purr_kept_offsets[purr_qa])", world);
    return b.data;
}

static const char *layout_columns(const loop_layouts *l, const int a)
{
    return layouts_shared(l, a) ? "purr_qcs" : arch_columns(l->g, a);
}

static const char *layout_column(const loop_layouts *l, const int a, const int c, const int offset)
{
    sb b = {0};
    if (!layouts_shared(l, a)) sb_printf(&b, "%d", arch_column(l->g, a, c) + offset);
    else sb_printf(&b, "purr_comp_col_%s[purr_qa] %c %du", type_cname(l->g->prog->components.items[c]), offset < 0 ? '-' : '+',
                   offset < 0 ? -offset : offset);
    return b.data;
}

static const char *layout_presence(const loop_layouts *l, const int a, const int c)
{
    return layout_column(l, a, c, -1);
}

static const char *layout_column_count(const loop_layouts *l, const int a)
{
    sb b = {0};
    if (layouts_shared(l, a)) sb_put(&b, "purr_arches[purr_qa].col_count");
    else sb_printf(&b, "%du", arch_column_count(l->g, a));
    return b.data;
}

static const char *layout_number(const loop_layouts *l, const int a)
{
    sb b = {0};
    if (layouts_shared(l, a)) sb_put(&b, "purr_qa");
    else sb_printf(&b, "%du", a);
    return b.data;
}
