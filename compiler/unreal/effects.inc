// Included by lower.c: nothing in a line is lost either. A line can be written and a call inside it dropped: its Purr was made,
// and what was made of it left it out. So each expression that does something (a call, an assignment, ++, a co_await) is held
// to account by itself. Its Purr carries a mark, which is in the match's text where that Purr is, and is taken out of it once all
// of it is written (effects_lost): an effect whose mark isn't there is lost, at its own line and column, unless its statement was
// left out for a reason (left_out), or it does nothing but work a value out (only_asks).

// A mark is where its effect is, between two characters no C++ has
#define MARK "\x01%d,%d,%d\x02"

static bool is_effect(const expr *e)
{
    return e->kind == E_CALL || e->kind == E_ASSIGN || e->kind == E_POSTFIX || (e->kind == E_UNARY && (op(e, "++") || op(e, "--") || op(e, "co_await")));
}

// `e`, which the code that read it wrote by itself, with no text of its own to carry a mark
static void came(lowering *l, const expr *e)
{
    if (l->said) vec_push(l->came, e->at);
}

static const char *mark_of(const lowering *l, const expr *e)
{
    return l->said ? text(MARK, e->at.file, e->at.line, e->at.col) : "";
}

// `s`, the Purr of `e`, with its mark in its last parentheses, where it stands in nothing's way
static char *marked(const lowering *l, const expr *e, char *s)
{
    const char *const at = l->said ? strrchr(s, ')') : NULL;
    return at ? text("%.*s%s%s", (int)(at - s), s, mark_of(l, e), at) : s;
}

static int compare_names(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

// Whether a method or a function of the game's has this name
static bool of_the_game(lowering *l, const str name)
{
    if (!l->game_names.count) {
        vec_push(l->game_names, "");
        for (int i = 0; i < l->prog.decls.count; i++)
            for (int k = 0; !l->prog.decls.items[i]->unreals && k < l->prog.decls.items[i]->methods.count; k++) vec_push(l->game_names, str_to_cstr(l->prog.decls.items[i]->methods.items[k]->name));
        qsort(l->game_names.items, (size_t)l->game_names.count, sizeof *l->game_names.items, compare_names);
    }
    const char *const is = str_to_cstr(name);
    return bsearch(&is, l->game_names.items, (size_t)l->game_names.count, sizeof *l->game_names.items, compare_names) != NULL;
}

// A call that does nothing but work out a value, so that it's the same whether it's made or not: one that looks something up, one
// of a type of Unreal's, which makes a value of it, and an operator's as a macro
static bool only_asks(lowering *l, const expr *e)
{
    static const char *const starts[] = {"Get", "Is", "Has", "Find", "Cast", "Create", "Static", "MinElement", "MaxElement", "ECC_TO_BITFIELD"};
    static const char *const scopes[] = {"FMath", "UKismetMathLibrary"};
    if (e->kind != E_CALL || (e->a->kind != E_NAME && e->a->kind != E_SCOPE && e->a->kind != E_MEMBER)) return false;
    const str n = e->a->name;
    const bool makes = e->a->kind == E_NAME && n.len > 1 && (*n.ptr == 'F' || *n.ptr == 'T') && isupper((unsigned char)n.ptr[1]);
    bool asks = makes;
    for (size_t i = 0; i < sizeof scopes / sizeof *scopes; i++) asks |= e->a->kind == E_SCOPE && str_eq_c(e->a->scope, scopes[i]);
    for (size_t i = 0; i < sizeof starts / sizeof *starts; i++) asks |= str_starts_with_c(n, starts[i]) && !str_starts_with_c(n, "FindOrAdd");
    return asks && !of_the_game(l, n);
}

typedef struct effect {
    size_t out;
    int puts, around;
} effect;

static effect begin_effect(lowering *l)
{
    const effect had = {l->out.len, l->puts, l->effects};
    l->effects = 0;
    return had;
}

// `v`, what came of `e`, with its mark in it. One with no place for a mark came where it wrote lines of its own, and the last
// of them has it
static value end_effect(lowering *l, const expr *e, value v, const effect had)
{
    const int wrote = l->puts - had.puts;
    if (!is_effect(e)) {
        l->effects += had.around;
        return v;
    }
    if (l->said && v.type->kind != K_BAD && !only_asks(l, e)) {
        // (what a line writes of another entity's is its `path`, not the text it's read by)
        if (v.s && !v.is_constant && !v.entity && strchr(v.s, ')')) v.s = marked(l, e, v.s);
        else if (wrote > l->effects && l->out.len > had.out) {
            l->out.len--;
            l->out.line--;
            sb_printf(&l->out, "%s\n", mark_of(l, e));
        } else if (e->kind == E_CALL && v.s && *v.s) came(l, e); // A call that Purr has as none: Items.Num() is its count
    }
    l->effects = had.around + wrote;
    return v;
}

// What `e`, in a statement of a body just written, does is to be in the match
static void owe_in(lowering *l, const expr *e)
{
    if (!e || e->kind == E_LAMBDA) return; // ...whose statements are held by themselves (mark_lost_in)
    if (is_effect(e) && !only_asks(l, e)) {
        const expr *from = e;
        while (from->a && from->kind != E_UNARY && from->kind != E_CAST && from->kind != E_PAREN) from = from->a;
        vec_push(l->owed, ((struct owed){e->at, from->at}));
    }
    owe_in(l, e->a);
    owe_in(l, e->b);
    owe_in(l, e->c);
    for (int i = 0; i < e->args.count; i++) owe_in(l, e->args.items[i]);
}

static int by_place(const loc a, const loc b)
{
    return a.file != b.file ? a.file - b.file : a.line != b.line ? a.line - b.line : a.col - b.col;
}

static int compare_places(const void *a, const void *b) { return by_place(*(const loc *)a, *(const loc *)b); }
static int compare_owed(const void *a, const void *b) { return by_place(((const struct owed *)a)->from, ((const struct owed *)b)->from); }

// Takes the marks out of what is written, and marks each effect that has none there as lost
static void effects_lost(lowering *l)
{
    char *to = l->out.data;
    for (const char *from = to; from && from < l->out.data + l->out.len;) {
        loc at = {0};
        int past = 0;
        if (*from == '\x01' && sscanf(from, "\x01%d,%d,%d\x02%n", &at.file, &at.line, &at.col, &past) == 3 && past) {
            vec_push(l->came, at);
            from += past;
        } else *to++ = *from++;
    }
    if (!to) return;
    *to = '\0';
    l->out.len = (size_t)(to - l->out.data);
    if (l->came.count) qsort(l->came.items, (size_t)l->came.count, sizeof *l->came.items, compare_places);
    if (l->owed.count) qsort(l->owed.items, (size_t)l->owed.count, sizeof *l->owed.items, compare_owed);
    for (int i = 0; i < l->owed.count; i++)
        if (!l->came.count || !bsearch(&l->owed.items[i].at, l->came.items, (size_t)l->came.count, sizeof *l->came.items, compare_places))
            put(l, l->owed.items[i].from, DIAG_LOST);
}
