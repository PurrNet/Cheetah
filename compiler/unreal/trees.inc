// Behavior trees: `static inline const TBehaviorTree<AGuard> Brain =
// TBehaviorTree<AGuard>::Selector(&AGuard::See, ...)`. Where an Actor is in it is `purrTree_<Name>` of the class's component.
// Run and Reset are methods of the class's, `<Name>_Run` and `<Name>_Reset`, called, reached and given what they need as
// any other: `Brain.Run(this)` is `Brain_Run()`, whose body is a `tree` statement,
// and `Brain.Reset(Other)` is `Other->Brain_Reset()`. What's wrong with a tree's shape is purrc's to say.

typedef enum tree_kind { TREE_LEAF, TREE_SEQUENCE, TREE_SELECTOR, TREE_INVERTER, TREE_SUCCEEDER, TREE_REPEAT, TREE_WAIT, TREE_COOLDOWN } tree_kind;

// As TBehaviorTree has them and as Purr does, in tree_kind's order, and whether each takes a number first
static const struct {
    const char *name;
    bool number;
} tree_nodes[] = {
    [TREE_LEAF] = {"Leaf", false},         [TREE_SEQUENCE] = {"Sequence", false}, [TREE_SELECTOR] = {"Selector", false}, [TREE_INVERTER] = {"Inverter", false},
    [TREE_SUCCEEDER] = {"Succeeder", false}, [TREE_REPEAT] = {"Repeat", true},    [TREE_WAIT] = {"Wait", true},          [TREE_COOLDOWN] = {"Cooldown", true},
};

typedef struct tree_node {
    tree_kind kind;
    loc at;
    const expr *number; // A Repeat's, Wait's or Cooldown's
    method *leaf;       // A leaf's
    int first, next;    // -1 for none
} tree_node;

struct behavior_tree {
    decl *owner;
    str name;
    loc at;
    VEC(tree_node) nodes; // The root first
    method *run, *reset;
};

static const char *tree_shape(const behavior_tree *tree)
{
    return text("TBehaviorTree<" STR_FMT ">", STR_ARG(tree->owner->name));
}

// `&AGuard::Patrol`: a method of the class's or of one above it that says how it went, and takes nothing
static bool read_leaf(lowering *l, behavior_tree *tree, tree_node *node, const tok *t)
{
    const str c = tree->owner->name;
    const expr *e = cpp_parse_value(&l->prog, t);
    if (e->kind != E_UNARY || !str_eq_c(e->name, "&") || e->a->kind != E_SCOPE) {
        diag_error_rule(t->at, "PUE0017: a leaf is one of " STR_FMT "'s methods, as &" STR_FMT "::Patrol", STR_ARG(c), STR_ARG(c));
        return false;
    }
    const decl *d = str_eq_c(e->a->scope, "ThisClass") ? tree->owner : cpp_find(&l->prog, e->a->scope);
    const str n = e->a->name;
    method *m = d && is_a(tree->owner, d) ? method_of(d, n) : NULL;
    if (!m) {
        diag_error_rule(e->at, "PUE0017: " STR_FMT " has no method " STR_FMT "::" STR_FMT " for a leaf", STR_ARG(c), STR_ARG(e->a->scope), STR_ARG(n));
        return false;
    }
    if (m->params.count || m->is_static || m->returns->kind != K_ENUM || !str_eq_c(m->returns->of->name, "EBehaviorStatus")) {
        diag_error_rule(e->at, "PUE0017: " STR_FMT "::" STR_FMT " %s, and a leaf is a method of the Actor's that takes nothing and returns an EBehaviorStatus", STR_ARG(m->owner->name),
            STR_ARG(n), m->is_static ? "is static" : m->params.count ? "takes parameters" : "doesn't say how it went");
        diag_note("write EBehaviorStatus " STR_FMT "(), and return EBehaviorStatus::Success, Failure, or Running to be asked again next tick", STR_ARG(n));
        return false;
    }
    if (m->mark) {
        diag_error_rule(e->at, "PUE0017: " STR_FMT " is marked already, and a leaf is a method only its tree runs", STR_ARG(n));
        diag_note("move what both need to a method of its own, and call it from both");
        return false;
    }
    node->leaf = m;
    return true;
}

// The node at `t` and those under it, `parent` the node it's of. False once something in it was said
static bool read_node(lowering *l, behavior_tree *tree, const tok *t, const int parent, const int before)
{
    const int at = tree->nodes.count;
    tree_node node = {.at = t->at, .first = -1, .next = -1};
    if (parent >= 0) {
        if (before < 0) tree->nodes.items[parent].first = at;
        else tree->nodes.items[before].next = at;
    }
    if (!tok_is(t, "TBehaviorTree")) {
        if (!read_leaf(l, tree, &node, t)) return false;
        vec_push(tree->nodes, node);
        return true;
    }
    const char *shape = tree_shape(tree);
    t++;
    if (tok_is(t, "<")) {
        const bool own = str_eq(t[1].s, tree->owner->name) || tok_is(t + 1, "ThisClass");
        if (!own || !tok_is(t + 2, ">")) {
            diag_error_rule(t->at, "PUE0017: " STR_FMT " is " STR_FMT "'s, so each node of it is a %s's", STR_ARG(tree->name), STR_ARG(tree->owner->name), shape);
            return false;
        }
        t += 3;
    }
    int kind = -1;
    for (int k = TREE_SEQUENCE; tok_is(t, "::") && k <= TREE_COOLDOWN; k++)
        if (tok_is(t + 1, tree_nodes[k].name)) kind = k;
    if (kind < 0 || !tok_is(t + 2, "(")) {
        diag_error_rule(node.at, "PUE0017: %s has Selector, Sequence, Inverter, Succeeder, Repeat, Cooldown and Wait", shape);
        diag_note("a leaf is a method alone: &" STR_FMT "::Patrol", STR_ARG(tree->owner->name));
        return false;
    }
    node.kind = (tree_kind)kind;
    const char *name = tree_nodes[kind].name;
    vec_push(tree->nodes, node);
    const tok *a = t + 3;
    if (tree_nodes[kind].number) {
        if (tok_is(a, ")") || tok_is(a, "&") || tok_is(a, "TBehaviorTree")) {
            diag_error_rule(node.at, "PUE0017: %s takes %s first", name, kind == TREE_REPEAT ? "how many times (0 for ever)" : "how many ticks");
            if (kind == TREE_WAIT) diag_note("write %s::Wait(30)", shape);
            else diag_note("write %s::%s(10, &" STR_FMT "::Patrol)", shape, name, STR_ARG(tree->owner->name));
            return false;
        }
        tree->nodes.items[at].number = cpp_parse_value(&l->prog, a);
        a = past_argument(a);
        if (tok_is(a, ",")) a++;
    }
    for (int last = -1; !tok_is(a, ")") && a->kind != T_EOF;) {
        if (kind == TREE_WAIT) {
            diag_error_rule(a->at, "PUE0017: Wait takes how many ticks alone");
            diag_note("what follows it goes after it in a Sequence");
            return false;
        }
        const int child = tree->nodes.count;
        if (!read_node(l, tree, a, at, last)) return false;
        last = child;
        a = past_argument(a);
        if (tok_is(a, ",")) a++;
    }
    return true;
}

// A tree's Run or Reset, of its class's from here on
static method *tree_method(const behavior_tree *tree, const field *f, const char *name, const type *returns)
{
    const str whole = str_from(text(STR_FMT "_%s", STR_ARG(tree->name), name));
    const method *has = cpp_method(tree->owner, whole);
    if (has) {
        diag_error_rule(has->at, "PUE0017: " STR_FMT "::" STR_FMT " has the name of " STR_FMT "'s own function in the match: rename the method, or the tree",
            STR_ARG(tree->owner->name), STR_ARG(whole), STR_ARG(tree->name));
        return NULL;
    }
    method *m = NEW(method);
    *m = (method){.name = whole, .at = tree->at, .owner = tree->owner, .returns = returns, .from = f->value, .parsed = true, .tree = tree};
    return m;
}

// Each TBehaviorTree a simulated class declares, read once before the passes: what's wrong with one's shape is said here
static void find_trees(lowering *l)
{
    decl *status = cpp_find(&l->prog, str_from("EBehaviorStatus"));
    type *says = NEW(type);
    *says = (type){.kind = K_ENUM, .of = status, .name = status->name};
    for (int i = 0; i < l->prog.decls.count; i++) {
        decl *d = l->prog.decls.items[i];
        if (!d->simulated) continue;
        for (int k = 0; k < d->plain.count; k++)
            if (is_tree_type(d->plain.items[k].type))
                diag_error_rule(d->plain.items[k].at, "PUE0017: a behavior tree is the class's, built once: static inline const " STR_FMT " " STR_FMT " = ...",
                    STR_ARG(d->plain.items[k].type->name), STR_ARG(d->plain.items[k].name));
        for (int k = 0; k < d->fields.count; k++) {
            const field *f = &d->fields.items[k];
            if (!is_tree_type(f->type)) continue;
            if (!f->constant) {
                diag_error_rule(f->at, "PUE0017: a behavior tree is the class's, built once: static inline const " STR_FMT " " STR_FMT " = ...", STR_ARG(f->type->name),
                    STR_ARG(f->name));
                diag_note("and with no UPROPERTY: where each Actor is in it is in the Actor's component already");
                continue;
            }
            behavior_tree *tree = NEW(behavior_tree);
            *tree = (behavior_tree){.owner = d, .name = f->name, .at = f->at};
            const char *shape = tree_shape(tree);
            if (!str_eq_c(f->type->name, shape) && !str_eq_c(f->type->name, "TBehaviorTree<ThisClass>")) {
                diag_error_rule(f->at, "PUE0017: a tree of " STR_FMT "'s runs " STR_FMT "'s methods: declare it as %s", STR_ARG(d->name), STR_ARG(d->name), shape);
                continue;
            }
            if (!f->value) {
                diag_error_rule(f->at, "PUE0017: give " STR_FMT " its nodes where it's declared: = %s::Selector(&" STR_FMT "::Patrol)", STR_ARG(f->name), shape, STR_ARG(d->name));
                continue;
            }
            if (!read_node(l, tree, f->value, -1, -1)) continue;
            tree->run = tree_method(tree, f, "Run", says);
            tree->reset = tree_method(tree, f, "Reset", &t_void);
            if (!tree->run || !tree->reset) continue;
            cpp_add_method(&l->prog, d, tree->run);
            cpp_add_method(&l->prog, d, tree->reset);
            vec_push(l->trees, tree);
        }
    }
}

// The tree `name` of `d` or a class above it, NULL for none, hidden as a state machine is (machine_named)
static behavior_tree *tree_named(const lowering *l, const decl *d, const str name)
{
    for (; d; d = d->parent) {
        for (int i = 0; i < l->trees.count; i++)
            if (l->trees.items[i]->owner == d && str_eq(l->trees.items[i]->name, name)) return l->trees.items[i];
        for (int k = 0; k < d->fields.count; k++)
            if (str_eq(d->fields.items[k].name, name)) return NULL;
        for (int k = 0; k < d->plain.count; k++)
            if (str_eq(d->plain.items[k].name, name)) return NULL;
    }
    return NULL;
}

static bool any_tree(const lowering *l, const str name)
{
    for (int i = 0; i < l->trees.count; i++)
        if (str_eq(l->trees.items[i]->name, name)) return true;
    return false;
}

// `Brain`, `AGuard::Brain` or `this->Brain`, the tree a call is on: NULL where it isn't one
static behavior_tree *tree_of(const lowering *l, const expr *e)
{
    if (e->kind == E_NAME) return l->m && !find_local(l, e->name) ? tree_named(l, l->m->owner, e->name) : NULL;
    if (e->kind == E_MEMBER && e->a->kind == E_THIS) return l->m ? tree_named(l, l->m->owner, e->name) : NULL;
    if (e->kind != E_SCOPE) return NULL;
    const decl *d = scope_class(l, e->scope);
    return d ? tree_named(l, d, e->name) : NULL;
}

static value tree_held(lowering *l, const loc at, const str name)
{
    SAY(l, at, "PUE0017: " STR_FMT " is a behavior tree, which is called, not held: " STR_FMT ".Run(this) or " STR_FMT ".Reset(this)", STR_ARG(name), STR_ARG(name), STR_ARG(name));
    return lost(l);
}

// Brain.Run(this) on this Actor, and Brain.Reset(this) or of any other
static value tree_call(lowering *l, const expr *call, const behavior_tree *tree, const str n)
{
    const bool run = str_eq_c(n, "Run");
    if (!run && !str_eq_c(n, "Reset")) {
        SAY(l, call->at, "PUE0017: a TBehaviorTree has Run and Reset, not " STR_FMT, STR_ARG(n));
        return lost(l);
    }
    if (call->args.count != 1) {
        SAY(l, call->at, "PUE0017: say whose: " STR_FMT "." STR_FMT "(this)", STR_ARG(tree->name), STR_ARG(n));
        return lost(l);
    }
    const expr *whose = call->args.items[0];
    if (whose->kind == E_THIS && (!l->m || l->m->is_static || !is_a(l->m->owner, tree->owner))) {
        SAY(l, call->at, "PUE0017: " STR_FMT " is " STR_FMT "'s, and this isn't one", STR_ARG(tree->name), STR_ARG(tree->owner->name));
        return lost(l);
    }
    if (run && whose->kind != E_THIS) {
        SAY(l, call->at, "PUE0017: a tree runs on its own Actor: " STR_FMT ".Run(this) in a SIMULATE method of " STR_FMT "'s", STR_ARG(tree->name), STR_ARG(tree->owner->name));
        NOTE(l, "to have another start again from its root, call " STR_FMT ".Reset(Other)", STR_ARG(tree->name));
        return lost(l);
    }
    if (!run && whose->kind != E_THIS) { // Told of here, as the class it's a pointer to may have no such method
        const value on = lower_expr(l, whose);
        if (on.type->kind == K_BAD) return lost(l);
        if (on.type->kind != K_OBJECT || !on.type->of || !is_a(on.type->of, tree->owner)) {
            SAY(l, whose->at, "PUE0017: " STR_FMT ".Reset takes " STR_FMT "*, whose tree it is", STR_ARG(tree->name), STR_ARG(tree->owner->name));
            return lost(l);
        }
    }
    const method *m = run ? tree->run : tree->reset;
    expr *f = NEW(expr), *made_call = NEW(expr);
    *f = whose->kind == E_THIS ? (expr){.kind = E_NAME, .at = call->at, .name = m->name} : (expr){.kind = E_MEMBER, .at = call->at, .name = m->name, .a = call->args.items[0]};
    *made_call = (expr){.kind = E_CALL, .at = call->at, .a = f};
    const bool line = l->line == call;
    const expr *had = l->line;
    if (line) l->line = made_call;
    const value v = lower_expr(l, made_call);
    l->line = had;
    return v;
}

// A Repeat's, Wait's or Cooldown's number: the class's, not an Actor's, though it's written in a method
static const char *tree_number(lowering *l, const behavior_tree *tree, const expr *number)
{
    method *m = l->m;
    const decl *in = l->in;
    l->m = NULL;
    l->in = tree->owner;
    const value v = lower_as(l, number, &t_int);
    l->m = m;
    l->in = in;
    return v.s;
}

// A node and those under it, each at the line that has it
static void put_tree_node(lowering *l, const behavior_tree *tree, const int index)
{
    const tree_node *n = &tree->nodes.items[index];
    if (n->kind == TREE_LEAF) {
        // Called as code calls a method. A virtual one takes lines to find whose it is, and those are the leaf's too
        const since had = put_so_far(l);
        expr f = {.kind = E_NAME, .at = n->at, .name = n->leaf->name}, call = {.kind = E_CALL, .at = n->at, .a = &f};
        const value v = call_method(l, &call, n->leaf, NULL, tree->owner);
        const bool lines = put_any(l, had);
        if (lines) {
            const taken its = take_back(l, had);
            put(l, n->at, "{");
            put_back(l, its);
        }
        put(l, n->at, "BehaviorTrees.Status(int(%s));", v.s);
        if (lines) put(l, (loc){0}, "}");
        return;
    }
    const char *name = tree_nodes[n->kind].name;
    const char *head = n->number ? text("%s (%s)", name, tree_number(l, tree, n->number)) : name;
    if (n->kind == TREE_WAIT) {
        put(l, n->at, "%s;", head);
        return;
    }
    put(l, n->at, "%s", head);
    put(l, (loc){0}, "{");
    l->depth++;
    for (int child = n->first; child >= 0; child = tree->nodes.items[child].next) put_tree_node(l, tree, child);
    l->depth--;
    put(l, (loc){0}, "}");
}

// The body of a tree's Run, or of its Reset
static void put_tree_body(lowering *l, const method *m)
{
    const behavior_tree *tree = m->tree;
    reach_class(l, tree->owner, true);
    const char *mind = text("%s.purrTree_" STR_FMT, self_of(l, tree->owner), STR_ARG(tree->name));
    if (m == tree->reset) {
        put(l, tree->at, "%s.Reset();", mind);
        return;
    }
    reach(l, N_TIME);
    put(l, tree->at, "tree (%s, purrTime.tick)", mind);
    put(l, (loc){0}, "{");
    l->depth++;
    put_tree_node(l, tree, 0);
    l->depth--;
    put(l, (loc){0}, "}");
    put(l, tree->at, "return EBehaviorStatus(int(%s.last));", mind);
}
