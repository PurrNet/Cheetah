// State machines and behavior trees as statements, what every front end lowers
// its own to:
//
//     machine (self.purrMachine_Mode, self.mode, time.tick)
//     {
//         case Mode.Patrol: simulate Guard_Patrol(self);
//         case Mode.Chase: enter Guard_Shout(self); simulate Guard_Chase(self, time); exit Guard_Calm(self);
//     }
//
//     tree (self.purrTree_Brain, time.tick)
//     {
//         Selector
//         {
//             Sequence { Guard_See(self); Guard_Attack(self); }
//             Cooldown (30) { Guard_Patrol(self); }
//         }
//     }
//
// Each is written out here as the tokens of the plain statements it stands for, over packages/statemachines' Machine or
// packages/behaviortrees' Mind, and those are parsed. So nothing after the parser knows of either, and what a mistake
// inside one says is said at the place it was written. Included by parser.c.

typedef VEC(token) form_tokens;

static token form_word(const char *word, const int len, const loc at)
{
    static const struct {
        const char *text;
        tok_kind kind;
    } words[] = {
        {"(", T_LPAREN}, {")", T_RPAREN}, {"{", T_LBRACE}, {"}", T_RBRACE}, {"[", T_LBRACKET}, {"]", T_RBRACKET},
        {";", T_SEMI}, {",", T_COMMA}, {".", T_DOT}, {":", T_COLON}, {"=", T_ASSIGN}, {"=>", T_ARROW}, {"==", T_EQ},
        {"<", T_LT}, {">", T_GT}, {"-", T_MINUS}, {"if", T_IF}, {"else", T_ELSE}, {"while", T_WHILE},
        {"switch", T_SWITCH}, {"case", T_CASE}, {"break", T_BREAK}, {"var", T_VAR},
    };
    char *text = arena_alloc((size_t)len + 1);
    memcpy(text, word, (size_t)len);
    text[len] = '\0';
    token t = {.kind = word[0] >= '0' && word[0] <= '9' ? T_INT : T_IDENT, .text = {text, len}, .at = at};
    for (size_t i = 0; i < sizeof words / sizeof *words; i++)
        if (strcmp(words[i].text, text) == 0) t.kind = words[i].kind;
    return t;
}

// `text`'s words, a space between each, as tokens at `at`
static void form_put(form_tokens *out, const loc at, const char *text)
{
    while (*text) {
        while (*text == ' ') text++;
        const char *end = text;
        while (*end && *end != ' ') end++;
        if (end > text) vec_push(*out, form_word(text, (int)(end - text), at));
        text = end;
    }
}

static void form_put_number(form_tokens *out, const loc at, const int number)
{
    char digits[16];
    snprintf(digits, sizeof digits, "%d", number);
    form_put(out, at, digits);
}

// Tokens [from, to) of the file's
typedef struct form_span {
    int from, to;
} form_span;

static void form_copy(form_tokens *out, const parser *p, const form_span span)
{
    for (int i = span.from; i < span.to; i++) vec_push(*out, p->toks[i]);
}

static bool form_same(const parser *p, const form_span a, const form_span b)
{
    if (a.to - a.from != b.to - b.from) return false;
    for (int i = 0; i < a.to - a.from; i++) {
        const token *x = &p->toks[a.from + i], *y = &p->toks[b.from + i];
        if (x->kind != y->kind || !str_eq(x->text, y->text)) return false;
    }
    return true;
}

// The first token of kind `stop` from `i` on that's in no brackets opened since, or the bracket that closes around `i`
static int form_until(const parser *p, int i, const tok_kind stop)
{
    for (int depth = 0;; i++) {
        const tok_kind k = p->toks[i].kind;
        if (k == T_EOF || (depth == 0 && k == stop)) return i;
        if (k == T_LPAREN || k == T_LBRACE || k == T_LBRACKET) depth++;
        else if ((k == T_RPAREN || k == T_RBRACE || k == T_RBRACKET) && depth-- == 0) return i;
    }
}

// A call and its ';' or a block, which the parser stands before and then after. The tokens leave a call's ';' out.
static form_span form_code(parser *p, const char *what)
{
    if (at(p, T_LBRACE)) {
        const int close = form_until(p, p->pos + 1, T_RBRACE);
        if (p->toks[close].kind != T_RBRACE) fail_at(p, &p->toks[close], "'}'");
        const form_span block = {p->pos, close + 1};
        p->pos = close + 1;
        return block;
    }
    const form_span call = {p->pos, form_until(p, p->pos, T_SEMI)};
    if (call.to == call.from) fail_at(p, peek(p), what);
    p->pos = call.to;
    expect(p, T_SEMI, "';'");
    return call;
}

// (first, second, ...): exactly `count` values
static void form_arguments(parser *p, form_span *values, const int count, const char *what)
{
    expect(p, T_LPAREN, "'('");
    for (int i = 0; i < count; i++) {
        values[i] = (form_span){p->pos, form_until(p, p->pos, T_COMMA)};
        p->pos = values[i].to;
        if (values[i].to == values[i].from || !at(p, i + 1 < count ? T_COMMA : T_RPAREN)) fail_at(p, peek(p), what);
        advance(p);
    }
}

// The last name of a machine's or a tree's place, `self.purrTree_Brain`: purrTree_Brain
static str form_name(const parser *p, const form_span place)
{
    const token *last = &p->toks[place.to - 1];
    return last->kind == T_IDENT ? last->text : str_from("purrForm");
}

// ...as its host's code names it, Brain, for a message
static str form_said(const parser *p, const form_span place)
{
    return state_form_name(form_name(p, place));
}

// Parses `out` in place of the file's tokens, as a statement or as a constant. What's wrong in it is said where the
// file has it, and goes to where a syntax error does.
static void form_parse(parser *p, form_tokens *out, stmt **code, decl **constant)
{
    token *const toks = p->toks;
    const int pos = p->pos;
    vec_push(*out, ((token){.kind = T_EOF, .text = {"", 0}, .at = out->items[out->count - 1].at}));
    p->toks = out->items;
    p->pos = 0;
    jmp_buf outer;
    memcpy(outer, p->fail, sizeof outer);
    const bool failed = setjmp(p->fail) != 0;
    if (!failed && code) *code = parse_stmt(p);
    if (!failed && constant) *constant = parse_const(p);
    memcpy(p->fail, outer, sizeof outer);
    p->toks = toks;
    p->pos = pos;
    p->has_rest = false;
    if (failed) longjmp(p->fail, 1);
}

// The block that stands for a machine or a tree, from its tokens; the parser is just past the statement
static stmt *form_statement(parser *p, form_tokens *out)
{
    const loc end = p->toks[p->pos - 1].at; // Its '}'
    stmt *code = NULL;
    form_parse(p, out, &code, NULL);
    code->form_end = (loc){end.line, end.col + 1, end.file};
    return code;
}

// What stands for a machine or a tree that's wrong and said, so what's after it is read and said too
static stmt *form_nothing(parser *p, const loc at)
{
    form_tokens out = {0};
    form_put(&out, at, "{ }");
    return form_statement(p, &out);
}

// Whether `machine (...) {` or `tree (...) {` is ahead: a call named so has no block of cases or nodes, and one that
// takes a block is written @machine(...) { }.
static bool at_state_form(const parser *p, const char *word)
{
    const token *t = peek(p);
    if (p->has_rest || t->kind != T_IDENT || t->escaped || !str_eq_c(t->text, word) || peek_at(p, 1)->kind != T_LPAREN) return false;
    const int close = form_until(p, p->pos + 2, T_RPAREN);
    return p->toks[close].kind == T_RPAREN && p->toks[close + 1].kind == T_LBRACE;
}

enum { STATE_ENTER, STATE_SIMULATE, STATE_EXIT, STATE_CODES };

typedef struct form_state {
    loc at;
    form_span value;
    form_span code[STATE_CODES]; // Empty where the state has none
} form_state;

typedef VEC(form_state) form_states;

// `if (<place>.entered == 1) <code>; else if ...` for the states that have code of that kind
static void form_dispatch(form_tokens *out, const parser *p, const form_states *states, const int kind, const form_span place)
{
    bool first = true;
    for (int i = 0; i < states->count; i++) {
        const form_state *state = &states->items[i];
        const form_span code = state->code[kind];
        if (code.to == code.from) continue;
        const loc at_code = p->toks[code.from].at;
        form_put(out, at_code, first ? "if (" : "else if (");
        if (kind == STATE_EXIT) {
            form_put(out, at_code, "purrFrom");
        } else {
            form_copy(out, p, place);
            form_put(out, at_code, ". entered");
        }
        form_put(out, at_code, "==");
        form_put_number(out, at_code, i);
        form_put(out, at_code, ")");
        form_copy(out, p, code);
        if (p->toks[code.from].kind != T_LBRACE) form_put(out, at_code, ";");
        first = false;
    }
}

// machine (place, state, tick) { case <value>: enter ...; simulate ...; exit ...; }: a state set since the last run is
// entered, the exit of the one it leaves first; then the state's simulate runs, each tick.
static stmt *parse_machine(parser *p)
{
    const token *word = advance(p);
    form_span head[3];
    form_arguments(p, head, 3, "a machine's place, its state and the tick: 'machine (self.machine, self.mode, time.tick)'");
    expect(p, T_LBRACE, "'{' and the machine's states");
    static const char *const kinds[STATE_CODES] = {"enter", "simulate", "exit"};
    form_states states = {0};
    while (!at(p, T_RBRACE)) {
        expect(p, T_CASE, "'case' and a state");
        form_state state = {.at = peek(p)->at, .value = {p->pos, form_until(p, p->pos, T_COLON)}};
        if (state.value.to == state.value.from) fail_at(p, peek(p), "a state");
        p->pos = state.value.to;
        expect(p, T_COLON, "':' after the state");
        while (at(p, T_IDENT)) {
            const token *part = peek(p);
            int kind = 0;
            while (kind < STATE_CODES && !str_eq_c(part->text, kinds[kind])) kind++;
            if (kind == STATE_CODES) fail_at(p, part, "'enter', 'simulate' or 'exit' and what it runs");
            advance(p);
            if (state.code[kind].to != state.code[kind].from) {
                diag_error_rule(part->at, "this state has its %s already", kinds[kind]);
                longjmp(p->fail, 1);
            }
            state.code[kind] = form_code(p, "a call or a block");
        }
        vec_push(states, state);
    }
    const loc end = advance(p)->at;
    if (states.count == 0) {
        const str name = form_said(p, head[0]);
        diag_error_host(word->at, HW_MACHINE_EMPTY, STR_ARG(name));
        return form_nothing(p, word->at);
    }

    bool exits = false;
    for (int i = 0; i < states.count; i++) exits |= states.items[i].code[STATE_EXIT].to != states.items[i].code[STATE_EXIT].from;
    form_tokens out = {0};
    form_put(&out, word->at, "{ if (");
    form_copy(&out, p, head[0]);
    form_put(&out, word->at, ". Change (");
    form_copy(&out, p, head[1]);
    vec_push(out, ((token){.kind = T_SWITCH, .text = {states_switch, 6}, .at = word->at}));
    form_put(&out, word->at, "{");
    for (int i = 0; i < states.count; i++) {
        form_copy(&out, p, states.items[i].value);
        form_put(&out, states.items[i].at, "=>");
        form_put_number(&out, states.items[i].at, i);
        form_put(&out, states.items[i].at, ",");
    }
    form_put(&out, word->at, "_ => - 1 } ,");
    form_copy(&out, p, head[2]);
    form_put(&out, word->at, exits ? ", out var purrFrom ) ) {" : ", out _ ) ) {");
    form_dispatch(&out, p, &states, STATE_EXIT, head[0]);
    form_dispatch(&out, p, &states, STATE_ENTER, head[0]);
    form_put(&out, word->at, "}");
    form_dispatch(&out, p, &states, STATE_SIMULATE, head[0]);
    form_put(&out, end, "}");
    return form_statement(p, &out);
}

// What a tree is made of, beside its leaves
static const struct {
    const char *name;
    bool number; // Repeat (3) { ... }: how many times, or ticks
    int children; // -1: one or more
} form_kinds[] = {
    {"Sequence", false, -1}, {"Selector", false, -1}, {"Inverter", false, 1}, {"Succeeder", false, 1},
    {"Repeat", true, 1},     {"Cooldown", true, 1},   {"Wait", true, 0},
};

typedef struct form_node {
    loc at;
    int kind;         // In form_kinds, -1 for a leaf
    form_span number;
    int leaf;
    int parent, first, next; // -1 for none
} form_node;

typedef struct form_tree {
    VEC(form_node) nodes;
    VEC(form_span) leaves; // Each once, however often the tree has it
} form_tree;

static int form_kind_ahead(const parser *p)
{
    const token *t = peek(p);
    if (t->kind != T_IDENT || t->escaped) return -1;
    for (int k = 0; k < (int)(sizeof form_kinds / sizeof *form_kinds); k++) {
        if (!str_eq_c(t->text, form_kinds[k].name)) continue;
        return peek_at(p, 1)->kind == (form_kinds[k].number ? T_LPAREN : T_LBRACE) ? k : -1;
    }
    return -1;
}

static void parse_tree_node(parser *p, form_tree *tree, const int parent, const int before)
{
    const int index = tree->nodes.count;
    form_node node = {.at = peek(p)->at, .kind = form_kind_ahead(p), .parent = parent, .first = -1, .next = -1};
    if (before >= 0) tree->nodes.items[before].next = index;
    else if (parent >= 0) tree->nodes.items[parent].first = index;
    if (node.kind < 0) {
        const form_span code = form_code(p, "a node: a call that says how it went, or Selector, Sequence, Inverter, Succeeder, Repeat, Cooldown or Wait");
        while (node.leaf < tree->leaves.count && !form_same(p, tree->leaves.items[node.leaf], code)) node.leaf++;
        if (node.leaf == tree->leaves.count) vec_push(tree->leaves, code);
        vec_push(tree->nodes, node);
        return;
    }
    const token *word = advance(p);
    if (form_kinds[node.kind].number) form_arguments(p, &node.number, 1, "how many");
    vec_push(tree->nodes, node);
    if (form_kinds[node.kind].children == 0) {
        expect(p, T_SEMI, "';'");
        return;
    }
    expect(p, T_LBRACE, "'{' and the node's children");
    int children = 0, last = -1;
    while (!at(p, T_RBRACE)) {
        if (at(p, T_EOF)) fail_at(p, peek(p), "'}'");
        const int child = tree->nodes.count;
        parse_tree_node(p, tree, index, last);
        last = child;
        children++;
    }
    advance(p);
    const bool one = form_kinds[node.kind].children == 1;
    if (one ? children == 1 : children > 0) return;
    char name[32];
    diag_error_host(word->at, one ? HW_TREE_ONE_CHILD : HW_TREE_NO_CHILD, host_method_name(word->at, form_kinds[node.kind].name, name, sizeof name));
}

// Where the last statement of a leaf's block starts: what it gives is how the leaf went
static int form_last_statement(const parser *p, const form_span block)
{
    int start = block.from + 1, last = start;
    for (int i = start; i < block.to - 1; i++) {
        const tok_kind k = p->toks[i].kind;
        if (k == T_LPAREN || k == T_LBRACE || k == T_LBRACKET) {
            i = form_until(p, i + 1, T_EOF);
            if (k == T_LBRACE && p->toks[i + 1].kind != T_ELSE && p->toks[i + 1].kind != T_SEMI && i + 1 < block.to - 1) last = i + 1;
        } else if (k == T_SEMI && i + 1 < block.to - 1) {
            last = i + 1;
        }
    }
    return last;
}

// tree (place, tick) { <root> }: the tree goes on from where it was, its leaves run in their turn until one says it's
// still running or the root is done. How it last went is <place>.last.
static stmt *parse_tree(parser *p)
{
    const token *word = advance(p);
    form_span head[2];
    form_arguments(p, head, 2, "a tree's place and the tick: 'tree (self.tree, time.tick)'");
    expect(p, T_LBRACE, "'{' and the tree's root");
    form_tree tree = {0};
    const int errors = diag_error_count();
    parse_tree_node(p, &tree, -1, -1);
    const loc end = expect(p, T_RBRACE, "'}' after the tree's root: a tree has one")->at;
    if (diag_error_count() != errors) return form_nothing(p, word->at);

    // Its nodes, the same on every machine and no part of the world, are a constant beside the code
    char name[256];
    const str place = form_name(p, head[0]);
    snprintf(name, sizeof name, STR_FMT "_Nodes%d", STR_ARG(place), p->prog->trees++);
    form_tokens nodes = {0};
    form_put(&nodes, word->at, "List < BehaviorTrees . Node >");
    form_put(&nodes, word->at, name);
    form_put(&nodes, word->at, "= [");
    for (int i = 0; i < tree.nodes.count; i++) {
        const form_node *n = &tree.nodes.items[i];
        form_put(&nodes, n->at, i ? ", BehaviorTrees . Node { kind = BehaviorTrees . Kind ." : "BehaviorTrees . Node { kind = BehaviorTrees . Kind .");
        form_put(&nodes, n->at, n->kind < 0 ? "Leaf" : form_kinds[n->kind].name);
        if (n->kind < 0 ? n->leaf > 0 : form_kinds[n->kind].number) {
            form_put(&nodes, n->at, ", value =");
            if (n->kind < 0) form_put_number(&nodes, n->at, n->leaf);
            else form_copy(&nodes, p, n->number);
        }
        const struct {
            const char *text;
            int node;
        } links[] = {{", parent =", n->parent}, {", first =", n->first}, {", next =", n->next}};
        for (int k = 0; k < 3; k++) {
            if (links[k].node < 0) continue;
            form_put(&nodes, n->at, links[k].text);
            form_put_number(&nodes, n->at, links[k].node);
        }
        form_put(&nodes, n->at, "}");
    }
    form_put(&nodes, end, "] ;");
    decl *constant = NULL;
    form_parse(p, &nodes, NULL, &constant);
    constant->form_made = true;
    vec_push(p->prog->decls, constant);

    form_tokens out = {0};
    form_put(&out, word->at, "{ while (");
    form_copy(&out, p, head[0]);
    form_put(&out, word->at, ". Next (");
    form_put(&out, word->at, name);
    form_put(&out, word->at, ",");
    form_copy(&out, p, head[1]);
    form_put(&out, word->at, ", out var purrLeaf ) ) switch ( purrLeaf ) {");
    for (int i = 0; i < tree.leaves.count; i++) {
        const form_span code = tree.leaves.items[i];
        const loc at_leaf = p->toks[code.from].at;
        const bool block = p->toks[code.from].kind == T_LBRACE;
        form_put(&out, at_leaf, "case");
        form_put_number(&out, at_leaf, i);
        form_put(&out, at_leaf, ": {");
        form_span says = code;
        if (block) {
            says = (form_span){form_last_statement(p, code), code.to - 1};
            form_copy(&out, p, (form_span){code.from + 1, says.from});
            if (says.to > says.from && p->toks[says.to - 1].kind == T_SEMI) says.to--;
        }
        form_copy(&out, p, head[0]);
        form_put(&out, at_leaf, ". Report (");
        form_copy(&out, p, says);
        form_put(&out, at_leaf, ") ; break ; }");
    }
    form_put(&out, end, "} }");
    return form_statement(p, &out);
}
