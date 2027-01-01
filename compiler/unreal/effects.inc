// Included by lower.c: nothing in a line is lost either. A line can be written and a call inside it dropped: its Purr was made,
// and what was made of it left it out. So each expression that does something (a call, an assignment, ++, a co_await) is held
// to account by itself. Its Purr carries a mark, which is in the match's text where that Purr is, and is taken out of it once all
// of it is written (effects_lost): an effect whose mark isn't there is lost, at its own line and column, unless its statement was
// left out for a reason (left_out), or it does nothing but work a value out (harmless).

// A mark is where its effect is, which no other has, and which writing of its line this is (lowering.writing): a method that two
// classes have is written twice, and so is a lambda that is called twice. Between two characters the match's texts can't hold
// (text_of)
#define MARK "\x01%d,%d,%d,%d\x02"

static bool is_effect(const expr *e)
{
    return e->kind == E_CALL || e->kind == E_ASSIGN || e->kind == E_POSTFIX || (e->kind == E_UNARY && (op(e, "++") || op(e, "--") || op(e, "co_await")));
}

// `e`, which the code that read it wrote by itself, with no text of its own to carry a mark
static void came(lowering *l, const expr *e)
{
    if (l->said) vec_push(l->came, ((struct came){e->at, l->writing}));
}

static const char *mark_of(const lowering *l, const expr *e)
{
    return l->said ? text(MARK, e->at.file, e->at.line, e->at.col, l->writing) : "";
}

// `s`, the Purr of `e`, with its mark in its last parentheses, where it stands in nothing's way
static char *marked(const lowering *l, const expr *e, char *s)
{
    const char *const at = l->said ? strrchr(s, ')') : NULL;
    return at ? text("%.*s%s%s", (int)(at - s), s, mark_of(l, e), at) : s;
}

static int compare_names(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

// Whether a method or a function of the game's has this name
static bool of_the_game(const lowering *of, const str name)
{
    lowering *const l = (lowering *)(uintptr_t)of;
    if (!l->game_names.count) {
        vec_push(l->game_names, "");
        for (int i = 0; i < l->prog.decls.count; i++)
            for (int k = 0; !l->prog.decls.items[i]->unreals && k < l->prog.decls.items[i]->methods.count; k++) vec_push(l->game_names, str_to_cstr(l->prog.decls.items[i]->methods.items[k]->name));
        qsort(l->game_names.items, (size_t)l->game_names.count, sizeof *l->game_names.items, compare_names);
    }
    const char *const is = str_to_cstr(name);
    return bsearch(&is, l->game_names.items, (size_t)l->game_names.count, sizeof *l->game_names.items, compare_names) != NULL;
}

#include "harmless.inc"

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
    if (l->said && v.type->kind != K_BAD && !harmless(l, e)) {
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
    if (is_effect(e) && !harmless(l, e)) {
        const expr *from = e;
        while (from->a && from->kind != E_UNARY && from->kind != E_CAST && from->kind != E_PAREN) from = from->a;
        vec_push(l->owed, ((struct owed){{e->at, l->writing}, from->at}));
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

static int compare_came(const void *a, const void *b)
{
    const struct came *const x = a, *const y = b;
    return x->writing != y->writing ? x->writing - y->writing : by_place(x->at, y->at);
}

static int compare_owed(const void *a, const void *b) { return by_place(((const struct owed *)a)->from, ((const struct owed *)b)->from); }

// Past the mark `from` is in after its first character, or NULL for none. (sscanf measures all the text that's left, at each)
static const char *past_mark(const char *from, struct came *one)
{
    int *const of[] = {&one->at.file, &one->at.line, &one->at.col, &one->writing};
    for (int i = 0; i < 4; i++) {
        char *end;
        *of[i] = (int)strtol(from, &end, 10);
        if (end == from || *end != (i < 3 ? ',' : '\x02')) return NULL;
        from = end + 1;
    }
    return from;
}

// Takes the marks out of what is written, and marks each effect that has none there as lost
static void effects_lost(lowering *l)
{
    char *to = l->out.data;
    for (const char *from = to; from && from < l->out.data + l->out.len;) {
        struct came one;
        const char *const past = *from == '\x01' ? past_mark(from + 1, &one) : NULL;
        if (past) {
            vec_push(l->came, one);
            from = past;
        } else *to++ = *from++;
    }
    if (!to) return;
    *to = '\0';
    l->out.len = (size_t)(to - l->out.data);
    if (l->came.count) qsort(l->came.items, (size_t)l->came.count, sizeof *l->came.items, compare_came);
    if (l->owed.count) qsort(l->owed.items, (size_t)l->owed.count, sizeof *l->owed.items, compare_owed);
    for (int i = 0; i < l->owed.count; i++)
        if (!l->came.count || !bsearch(&l->owed.items[i].is, l->came.items, (size_t)l->came.count, sizeof *l->came.items, compare_came))
            put(l, l->owed.items[i].from, DIAG_LOST);
}
