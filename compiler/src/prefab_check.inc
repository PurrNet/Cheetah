// Authored trees are expanded at compile time. Source values are copied before
// checking: each placement and nested instance gets independent entity bindings.
enum { PREFAB_DEPTH = 128, PREFAB_EXPANDED = 16384 };

static str prefab_path(const str prefix, const str name)
{
    sb b = {0};
    if (prefix.len) sb_printf(&b, STR_FMT "%s", STR_ARG(prefix), name.len ? "." : "");
    if (name.len) sb_putn(&b, name.ptr, (size_t)name.len);
    return str_from(b.data ? b.data : "");
}

static expr *prefab_copy_expr(const expr *from, const unit *unit, const str scope, const int self)
{
    if (!from) return NULL;
    expr *e = NEW(expr);
    *e = *from;
    e->authored_unit = unit;
    e->prefab_scope = scope;
    e->prefab_entity = self;
    e->object = prefab_copy_expr(from->object, unit, scope, self);
    e->lhs = prefab_copy_expr(from->lhs, unit, scope, self);
    e->rhs = prefab_copy_expr(from->rhs, unit, scope, self);
    e->cond = prefab_copy_expr(from->cond, unit, scope, self);
    e->args.items = NULL; e->args.count = e->args.cap = 0;
    for (int i = 0; i < from->args.count; i++) vec_push(e->args, prefab_copy_expr(from->args.items[i], unit, scope, self));
    e->inits.cap = from->inits.count;
    e->inits.count = 0;
    e->inits.items = e->inits.cap ? arena_alloc((size_t)e->inits.cap * sizeof *e->inits.items) : NULL;
    for (int i = 0; i < from->inits.count; i++) {
        field_init init = from->inits.items[i];
        init.value = init.numbers ? NULL : prefab_copy_expr(init.value, unit, scope, self);
        init.field = NULL;
        vec_push(e->inits, init);
    }
    return e;
}

static decl *prefab_named(const checker *c, const expr *arg)
{
    str name;
    decl *other;
    const expr *root = chain_root(arg);
    if (!root || root->kind != E_NAME || find_local(c, root->name) || find_param(c, root->name)) return NULL;
    if (!qualified_text(arg, &name)) return NULL;
    decl *d = lookup(c->prog, c->unit, name, NAME_PREFAB, &other);
    return d ? find_named(c, name, arg->at, NAME_PREFAB) : NULL;
}

static int *prefab_path_slot(const prefab_instance *p, const str path)
{
    unsigned slot = name_hash(NAME_HASH, path.ptr, (size_t)path.len) & p->path_mask;
    while (p->paths[slot] && !str_eq(p->entities.items[p->paths[slot] - 1].path, path))
        slot = (slot + 1) & p->path_mask;
    return &p->paths[slot];
}

static int prefab_entity_named(const prefab_instance *p, const str path)
{
    if (p->paths) return *prefab_path_slot(p, path) - 1;
    for (int i = 0; i < p->entities.count; i++) if (str_eq(p->entities.items[i].path, path)) return i;
    return -1;
}

static int prefab_append_entity(prefab_instance *p, const str path, const int parent, const loc at)
{
    expr *spawn = NEW(expr);
    spawn->kind = E_CALL;
    spawn->name = str_from("Spawn");
    spawn->call = CALL_SPAWN;
    spawn->at = at;
    const int index = p->entities.count;
    vec_push(p->entities, ((prefab_entity){.path = path, .parent = parent, .spawn = spawn}));
    if (index >= 63) {
        if ((unsigned)index * 2 >= p->path_mask) {
            p->path_mask = p->path_mask ? 2 * p->path_mask + 1 : 255;
            p->paths = arena_alloc(((size_t)p->path_mask + 1) * sizeof *p->paths);
            for (int i = 0; i < index; i++) *prefab_path_slot(p, p->entities.items[i].path) = i + 1;
        }
        *prefab_path_slot(p, path) = index + 1;
    }
    return index;
}

// A directly written numeric component needs no binding to this entity. Its fields
// can be checked in place unless a merge or removal of a stale Unity field can edit
// the authored list. Components inherited from it still get private lists.
static bool prefab_plain_component(const expr *written, const decl *component)
{
    if (!written->inits.count) return false;
    for (int i = 0; i < written->inits.count; i++) {
        const field_init *init = &written->inits.items[i];
        if (!init->numbers) return false;
        bool found = false;
        for (int j = 0; j < component->fields.count; j++) {
            const field *f = &component->fields.items[j];
            if (!f->hidden && str_eq(f->name, init->name)) found = true;
        }
        if (!found) return false;
    }
    return true;
}

static void prefab_compose(checker *c, prefab_instance *p, const int index,
                           const prefab_node *node, const str scope, decl **stack, const int depth,
                           const bool inherited, const bool from_base)
{
    if (depth >= PREFAB_DEPTH) {
        diag_error_rule(node->at, "prefabs can nest at most %d levels deep", PREFAB_DEPTH);
        return;
    }
    if (inherited && node->base.len) {
        diag_error_rule(node->base_at, "an inherited entity can't change its prefab. Edit the source prefab");
        return;
    }
    const unit *saved = c->unit;
    c->unit = node->unit;
    if (node->base.len) {
        decl *other;
        decl *base = lookup(c->prog, c->unit, node->base, NAME_PREFAB, &other);
        if (base) base = find_named(c, node->base, node->base_at, NAME_PREFAB);
        ((prefab_node *)node)->base_decl = base;
        if (!base) {
            diag_error_rule(node->at, "unknown nested prefab '" STR_FMT "'", STR_ARG(node->base));
        } else {
            bool cycle = false;
            for (int i = 0; i < depth; i++) cycle |= stack[i] == base;
            if (cycle) diag_error_rule(node->at, "prefab '" STR_FMT "' can't contain itself", STR_ARG(base->qualified));
            else {
                stack[depth] = base;
                prefab_compose(c, p, index, base->prefab_root, p->entities.items[index].path, stack, depth + 1, false, true);
                stack[depth] = NULL;
            }
        }
    }
    c->unit = node->unit;
    for (int i = 0; i < node->components.count; i++) {
        expr *written = node->components.items[i];
        decl *component = find_type(c, written->name, written->at);
        // A name nothing declares: in a Unity prefab or scene, one an object's PurrEntity lists, which is fixed there
        if (!component && unity_authored(written->at)) {
            const str object = p->entities.items[index].path;
            if (object.len) diag_error_rule(written->at, "no component '" STR_FMT "' is declared, but the PurrEntity on "
                                       "'" STR_FMT "' lists it", STR_ARG(written->name), STR_ARG(object));
            else diag_error_rule(written->at, "no component '" STR_FMT "' is declared, but the PurrEntity on the asset's "
                            "root object lists it", STR_ARG(written->name));
            diag_note("remove it from the PurrEntity's list in Unity's Inspector, or declare it in the game's code");
            continue;
        }
        if (!component) {
            diag_error_rule(written->at, "no component '" STR_FMT "' is declared. Declare it ('component " STR_FMT " { ... "
                       "}'), or remove it from the entity", STR_ARG(written->name), STR_ARG(written->name));
            continue;
        }
        if (component->kind != DECL_COMPONENT || component->is_scene) {
            diag_error_rule(written->at, "a prefab entry must name a component, like 'Transform;' or 'Health { value = 100 "
                       "};'");
            continue;
        }
        // Tooling inspects the authored block as well as its expanded copy.
        written->type_decl = component;
        // `offered Transform { ... };` (transform_kept.inc): Transform alone is offered
        if (written->offered && component != c->prog->transform) {
            diag_error_rule(written->at, "'offered' only works on a Transform, not '" STR_FMT "'",
                       STR_ARG(component->name));
            diag_note("write '" STR_FMT "%s;'", STR_ARG(written->name), written->inits.count ? " { ... }" : "");
        }
        for (int j = 0; j < i; j++) {
            if (prefab_line_type(c->prog, node->unit, node->components.items[j]->name) == component) {
                diag_error_rule(written->at, "component '" STR_FMT "' appears twice in this entity block", STR_ARG(component->name));
            }
        }
        for (int f = 0; f < written->inits.count; f++) {
            for (int j = 0; j < f; j++) if (str_eq(written->inits.items[f].name, written->inits.items[j].name)) diag_error_rule(written->inits.items[f].at, "field '" STR_FMT "' is set twice", STR_ARG(written->inits.items[f].name));
        }
        expr *spawn = p->entities.items[index].spawn;
        expr *existing = NULL;
        for (int j = 0; j < spawn->args.count; j++) if (spawn->args.items[j]->type_decl == component) existing = spawn->args.items[j];
        if (inherited && !existing) {
            diag_error_rule(written->at, "inherited entity '" STR_FMT "' has no component '" STR_FMT "'. Add it in the "
                       "source prefab", STR_ARG(p->entities.items[index].path), STR_ARG(component->name));
            continue;
        }
        if (inherited && !written->inits.count) {
            diag_error_rule(written->at, "an inherited component's override must set fields, like '" STR_FMT " { field = "
                       "value };'", STR_ARG(component->name));
            continue;
        }
        if (index && !from_base && !inherited && !node->base.len && !existing && prefab_plain_component(written, component)) {
            vec_push(spawn->args, written);
            continue;
        }
        expr *value = prefab_copy_expr(written, node->unit, scope, index);
        value->type_decl = component;
        if (!existing) { vec_push(spawn->args, value); continue; }
        // One written over an offered one is the entity's own, unless it's offered too
        existing->offered = existing->offered && written->offered;
        for (int f = 0; f < value->inits.count; f++) {
            field_init init = value->inits.items[f];
            bool replaced = false;
            for (int j = 0; j < existing->inits.count; j++) {
                if (!str_eq(existing->inits.items[j].name, init.name)) continue;
                existing->inits.items[j] = init;
                replaced = true;
                break;
            }
            if (!replaced) vec_push(existing->inits, init);
        }
    }
    for (int i = 0; p->expanded <= PREFAB_EXPANDED && i < node->children.count; i++) {
        const prefab_node *child = node->children.items[i];
        const str path = prefab_path(p->entities.items[index].path, child->name);
        const int existing = prefab_entity_named(p, path);
        bool duplicate = existing >= 0 && !inherited && !node->base.len;
        if (inherited || node->base.len) {
            for (int j = 0; j < i; j++) duplicate |= str_eq(node->children.items[j]->name, child->name);
        }
        if (duplicate) {
            diag_error_rule(child->at, "entity '" STR_FMT "' already exists here. Give the child another name",
                       STR_ARG(path));
            continue;
        }
        if (existing >= 0 && child->loose) {
            diag_error_rule(child->at, "'loose' is for the entity's own prefab to say. Remove it here, or write it before 'entity "
                       STR_FMT "' in the source prefab", STR_ARG(child->name));
            continue;
        }
        if (existing >= 0) {
            // This block targets a child contributed by the base prefab. Keep
            // its entity/order and inherited value scopes; merge written fields
            // in the current source prefab's scope, without changing structure.
            prefab_compose(c, p, existing, child, scope, stack, depth + 1, true, from_base);
            continue;
        }
        if (inherited) {
            diag_error_rule(child->at, "inherited entity '" STR_FMT "' has no child '" STR_FMT "'. Add it in the source "
                       "prefab", STR_ARG(p->entities.items[index].path), STR_ARG(child->name));
            continue;
        }
        // Bound amplification, not the size of the input. Unity has already expanded
        // the objects in a level, so none of them consume this budget.
        if (from_base && ++p->expanded > PREFAB_EXPANDED) {
            if (!p->declaration->prefab_checked)
                diag_error_rule(p->declaration->at, "nested prefabs add more than %d entities. Split the tree into smaller prefabs",
                           PREFAB_EXPANDED);
            break;
        }
        const int added = prefab_append_entity(p, path, child->loose ? -1 : index, child->at);
        prefab_compose(c, p, added, child, scope, stack, depth + 1, false, from_base);
    }
    c->unit = saved;
}

// The type of a reference to the prefab's entity `index` where `expected` is asked. Where that is an Entity<T>,
// the reference is one if the prefab's text gives the
// entity a T: the text is where it can be seen, as a Spawn's components are in code. An entity with none is an
// error here and not a silent null: the reference would find no entity until some code added the T.
static type prefab_reference_type(prefab_instance *p, const expr *e, const int index, const bool local, const type expected)
{
    if (local) p->names_local = true;
    else p->names_entity = true;
    type t = local ? (type){TY_LOCAL_ENTITY, NULL} : T_ENTITY_;
    if (!expected.of || expected.kind != t.kind) return t;
    const expr *spawn = p->entities.items[index].spawn;
    for (int i = 0; i < spawn->args.count; i++) {
        const decl *d = spawn->args.items[i]->type_decl;
        if (d && (d == expected.of || d->placement_of == expected.of)) t.of = expected.of;
    }
    if (!t.of) {
        const str path = p->entities.items[index].path;
        diag_error_rule(e->at, "%s" STR_FMT "%s has no '" STR_FMT "' in prefab '" STR_FMT "', so it can't be %s %s",
                   path.len ? "'" : "the prefab's root", STR_ARG(path), path.len ? "'" : "",
                   STR_ARG(expected.of->name), STR_ARG(p->declaration->qualified),
                   t.kind == TY_LOCAL_ENTITY ? "a" : "an", type_name(expected));
        diag_note("give that entity a '" STR_FMT "', or declare the field as '%s'", STR_ARG(expected.of->name),
                  type_name(t));
        t.of = expected.of; // Said once
    }
    return t;
}

// `self`: the entity whose values these are, which `this` in them is
static void prefab_bind_expr(const checker *c, prefab_instance *p, const int self, expr *e,
                             const bool local, const bool neutral, type expected)
{
    if (!e) return;
    if (is_stored_optional(expected)) expected = type_inside(expected, expected.decl->fields.items[0].type);
    if (expected.kind == TY_OPTIONAL) expected = wrapped_value(expected);
    const bool reference_local = neutral ? expected.kind == TY_LOCAL_ENTITY : local;
    // A prefab's name where a Prefab is asked is that prefab (check_prefab_name), whatever this one's entities are called
    if (is_prefab_value(expected) && prefab_name(c, e)) return;
    str name;
    if ((e->kind == E_NAME || e->kind == E_MEMBER) && qualified_text(e, &name)) {
        const int index = prefab_entity_named(p, prefab_path(e->prefab_scope, name));
        if (index >= 0) {
            e->prefab_reference = true;
            e->prefab_entity = index;
            e->type = prefab_reference_type(p, e, index, reference_local, expected);
            return;
        }
    }
    if (e->kind == E_THIS) {
        e->prefab_reference = true;
        e->type = prefab_reference_type(p, e, self, reference_local, expected);
        return;
    }
    // `this.root`: the root of the prefab whose source wrote the value, which is the entity a path written there
    // starts from (the path of no parts). Entity 0 in a prefab's own text; in a prefab that another has as
    // `entity Weapon : Pistol`, Pistol's `this.root` is the entity Weapon. A component's own member named `root`
    // is never written this way: `this` in a prefab's text is an entity, which has no members.
    if (e->kind == E_MEMBER && e->object && e->object->kind == E_THIS && str_eq_c(e->member, "root")) {
        const int index = prefab_entity_named(p, e->prefab_scope);
        if (index >= 0) {
            e->prefab_reference = true;
            e->prefab_entity = index;
            e->type = prefab_reference_type(p, e, index, reference_local, expected);
            return;
        }
    }
    prefab_bind_expr(c, p, self, e->object, local, neutral, T_ERR);
    prefab_bind_expr(c, p, self, e->lhs, local, neutral, expected);
    prefab_bind_expr(c, p, self, e->rhs, local, neutral, expected);
    prefab_bind_expr(c, p, self, e->cond, local, neutral, T_BOOL_);
    type element = expected;
    if (e->kind == E_LIST && expected.decl && (expected.kind == TY_LIST || expected.kind == TY_ARRAY)) {
        element = type_inside(expected, expected.decl->fields.items[0].type);
    }
    const bool entries = e->kind == E_LIST && e->entries && expected.kind == TY_MAP && expected.decl; // Each key, then its value
    for (int i = 0; i < e->args.count; i++) {
        if (entries) element = type_inside(expected, expected.decl->fields.items[i % 2].type);
        prefab_bind_expr(c, p, self, e->args.items[i], local, neutral, element);
    }
    decl *literal = NULL;
    if (e->kind == E_LITERAL) {
        decl *other;
        literal = lookup(c->prog, e->authored_unit ? e->authored_unit : c->unit, e->name, NAME_TYPE, &other);
    }
    for (int i = 0; i < e->inits.count; i++) {
        type field_type = T_ERR;
        for (int f = 0; literal && f < literal->fields.count; f++) if (str_eq(literal->fields.items[f].name, e->inits.items[i].name)) field_type = literal->fields.items[f].type;
        prefab_bind_expr(c, p, self, e->inits.items[i].value, local, neutral, field_type);
    }
}

static bool prefab_required(const field *f)
{
    for (int i = 0; i < f->attributes.count; i++) if (str_eq_c(f->attributes.items[i].name, "SceneRequired")) return true;
    return false;
}

// Keep one result per initializer across placements, and the last value on each field.
// Expression sharing is part of the simulation graph. A cache collision that depends
// on a field's address would give identical builds different simulation identities.
static expr *prefab_numeric_value(checker *c, prefab_numbers *n, const field *target)
{
    if (n->checked && n->field == target) return n->checked;
    const prefab_numbers *last = target ? target->last_numbers : NULL;
    if (last && last->field == target && prefab_same_numbers(last, n)) {
        n->field = target;
        return n->checked = last->checked;
    }
    // Already parsed successfully, including overflow and suffix checks, in parse_inits.
    expr *e = parse_expression_text(c->prog, n->tokens);
    if (e) e->authored_unit = n->unit;
    return e;
}

static void prefab_check_values(checker *c, prefab_instance *p, const bool local, const bool neutral)
{
    const unit *saved = c->unit;
    const bool assets = c->assets_constant;
    c->assets_constant = true;
    for (int i = 0; i < p->entities.count; i++) {
        expr *spawn = p->entities.items[i].spawn;
        spawn->local_world = local;
        for (int j = 0; j < spawn->args.count; j++) {
            expr *value = spawn->args.items[j];
            c->unit = value->authored_unit;
            const decl *d = value->type_decl;
            const int errors = diag_error_count();
            const unsigned long warnings = diag_warnings_said();
            for (int f = 0; f < value->inits.count; f++) {
                field_init *init = &value->inits.items[f];
                const field *target = NULL;
                for (int k = 0; k < d->fields.count; k++) if (str_eq(d->fields.items[k].name, init->name)) target = &d->fields.items[k];
                if (init->numbers) {
                    init->value = prefab_numeric_value(c, init->numbers, target);
                    if (!init->value) { // A parse error has been reported.
                        c->assets_constant = assets;
                        c->unit = saved;
                        return;
                    }
                    if (init->value == init->numbers->checked) continue;
                }
                type expected = target ? target->type : T_ERR;
                if (is_stored_optional(expected)) expected = type_inside(expected, expected.decl->fields.items[0].type);
                prefab_bind_expr(c, p, i, init->value, local, neutral, expected);
                const unit *before = c->unit;
                if (init->value->authored_unit) c->unit = init->value->authored_unit;
                if (init->value->kind != E_NULL && !is_constant(c, init->value)) // null: the nothing of a T? field
                    diag_error_rule(init->at, "prefab values must be constants, assets or named entities");
                c->unit = before;
            }
            check_literal(c, value);
            // Invalid values are rechecked at their own source locations.
            if (diag_error_count() == errors && diag_warnings_said() == warnings) {
                for (int f = 0; f < value->inits.count; f++) {
                    field_init *init = &value->inits.items[f];
                    if (!init->numbers || !init->field) continue;
                    init->numbers->field = init->field;
                    init->numbers->checked = init->value;
                    init->field->last_numbers = init->numbers;
                }
            }
            for (int f = 0; f < d->fields.count; f++) {
                const field *required = &d->fields.items[f];
                if (!prefab_required(required)) continue;
                const expr *effective = required->default_value;
                for (int k = 0; k < value->inits.count; k++) if (str_eq(value->inits.items[k].name, required->name)) effective = value->inits.items[k].value;
                if (!effective || !effective->prefab_reference) {
                    diag_error_rule(value->at, "[SceneRequired] field '" STR_FMT "." STR_FMT "' needs a named entity reference in prefab '" STR_FMT "'",
                               STR_ARG(d->name), STR_ARG(required->name), STR_ARG(p->declaration->qualified));
                }
            }
        }
    }
    c->assets_constant = assets;
    c->unit = saved;
}

// A component's value in the world it's spawned in. The value may be shared with the authored tree: a local clone
// changes its declaration, never the checked numeric field values
static expr *prefab_placed(checker *c, expr *value, const bool local)
{
    decl *comp = component_placement(c->prog, value->type_decl, local, value->at);
    if (!comp) return value;
    if (comp != value->type_decl) {
        expr *placed = NEW(expr);
        *placed = *value;
        value = placed;
    }
    value->type_decl = comp;
    value->type = decl_type(comp);
    return value;
}

static prefab_instance *prefab_expand(checker *c, decl *d)
{
    prefab_instance *p = NEW(prefab_instance);
    p->declaration = d;
    prefab_append_entity(p, (str){0}, -1, d->at);
    decl *stack[PREFAB_DEPTH] = {d};
    prefab_compose(c, p, 0, d->prefab_root, (str){0}, stack, 1, false, false);
    return p;
}

// An instance of `p` for one Spawn of it: its own entities, whose components are `p`'s. What a site changes is its
// entities' (the Transforms it keeps, its root's components), never what a component's text says
static prefab_instance *prefab_instance_of(const prefab_instance *p)
{
    prefab_instance *made = NEW(prefab_instance);
    *made = *p;
    made->entities.items = arena_alloc(sizeof *made->entities.items * (size_t)p->entities.count);
    made->entities.cap = p->entities.count;
    expr *spawns = arena_alloc(sizeof *spawns * (size_t)p->entities.count);
    for (int i = 0; i < p->entities.count; i++) {
        const expr *from = p->entities.items[i].spawn;
        expr *spawn = &spawns[i];
        *spawn = *from;
        spawn->args.items = NULL;
        spawn->args.count = spawn->args.cap = 0;
        for (int j = 0; j < from->args.count; j++) vec_push(spawn->args, from->args.items[j]);
        made->entities.items[i] = p->entities.items[i];
        made->entities.items[i].spawn = spawn;
    }
    return made;
}

// Prefab `d` as a Spawn in that world makes it, its values checked. A game has a prefab's tree once for each world
// however many places spawn it: a call through a Prefab is one of every prefab it can name (check_prefab_choice), and
// a tree for each place is most of what a big game's compile would check, hash and generate.
// One that says anything as it's checked is checked, and says it, for each Spawn.
static prefab_instance *prefab_spawned(checker *c, decl *d, const bool local)
{
    if (d->prefab_spawned[local]) return prefab_instance_of(d->prefab_spawned[local]);
    // The tree checked for every prefab, spawned or not, is this one where nothing was said of it and its values name
    // its entities as this world does: checking a big game's prefabs is most of what its compile does. One world has it,
    // and the other its own, so neither world's tree has values of the other's
    prefab_instance *p = d->prefab_checked;
    if (p && !p->said && !(local ? p->names_entity : p->names_local)) {
        p->said = true;
        p = prefab_instance_of(p); // An editor reads the checked one
        for (int i = 0; i < p->entities.count; i++) p->entities.items[i].spawn->local_world = local;
    } else {
        const int errors = diag_error_count();
        const unsigned long warnings = diag_warnings_said();
        p = prefab_expand(c, d);
        prefab_check_values(c, p, local, false);
        if (diag_error_count() != errors || diag_warnings_said() != warnings) return p;
    }
    // A local world's components are the placements of the ones the prefab names (component_placement)
    for (int i = 0; i < p->entities.count; i++) {
        expr *spawn = p->entities.items[i].spawn;
        for (int j = 0; j < spawn->args.count; j++) spawn->args.items[j] = prefab_placed(c, spawn->args.items[j], local);
    }
    d->prefab_spawned[local] = p;
    return prefab_instance_of(p);
}

static decl *prefab_scene_marker(program *prog, const bool local)
{
    if (prog->prefab_scene[local]) return prog->prefab_scene[local];
    decl *d = NEW(decl);
    d->kind = DECL_COMPONENT;
    d->builtin = d->is_scene = true;
    d->is_local = local;
    d->name = d->qualified = str_from(local ? "purr_local_prefab_scene" : "purr_prefab_scene");
    d->gen_name = str_to_cstr(d->name);
    d->index = prog->components.count;
    if (d->index >= MAX_COMPONENTS) diag_error_rule((loc){1, 1, 0}, "too many components. The limit is %d for now",
                                               MAX_COMPONENTS);
    vec_push(prog->components, d);
    prog->prefab_scene[local] = d;
    return d;
}

// `ifPresent: Component { ... }` among a Spawn's components: set over the root's where the prefab has one, and never
// added where it has none, so a Spawn through a value makes no combination of components its prefabs don't have
static bool set_if_present(const expr *e, const int arg)
{
    return arg < e->arg_names.count && str_eq_c(e->arg_names.items[arg], "ifPresent");
}

// `again`: one more prefab of a Spawn through a value (check_prefab_choice), whose components after the first are
// those of the Spawn before it, checked there
static type check_prefab_spawn(checker *c, expr *e, decl *d, const bool load, const bool again)
{
    // A load's world is its code's; a function's or a task's is the match's unless it says `local Scene.Load(...)`
    const bool placed = load && (e->placement_local || (e->object && e->object->placement_local));
    const bool local = load ? (inherits(c) || in_async_function(c) ? placed : local_code(c)) : e->placement_local;
    if (in_async_function(c)) note_task_side(c, local ? TASK_LOCAL : TASK_MATCH, e->at);
    if (!inherits(c) && !in_async_function(c) && local != local_code(c)) {
        diag_error_rule(e->at, local ? "the match can't spawn a local prefab" : "local code can't change the match. "
                                                            "Use 'local Spawn(Prefab)' for local entities");
    }
    e->call = load ? CALL_LOAD : CALL_SPAWN;
    e->local_world = local;
    e->args.items[0]->bind = BIND_TYPE;
    e->args.items[0]->type_decl = d;
    if (e->args.items[0]->kind == E_MEMBER) mark_namespaces(e->args.items[0]->object);
    prefab_instance *p = prefab_spawned(c, d, local);
    e->prefab = p;
    p->index = c->prog->prefab_sites.count;
    p->load = load;
    vec_push(c->prog->prefab_sites, e);
    expr *root = p->entities.items[0].spawn;
    for (int i = 1; i < e->args.count; i++) {
        expr *arg = e->args.items[i];
        const str named = i < e->arg_names.count ? e->arg_names.items[i] : (str){0};
        const bool if_present = set_if_present(e, i);
        if (named.len && !if_present && !again) diag_error_purr(arg->at, "prefab root components take no argument name but "
                                                                    "'ifPresent'. Remove the name");
        decl *comp = !again ? check_component_arg(c, arg, load ? "Scene.Load prefab overrides" : "Spawn prefab overrides")
            : arg->type_decl && arg->type_decl->kind == DECL_COMPONENT && !arg->type_decl->is_scene ? arg->type_decl : NULL;
        if (!comp) continue;
        if (arg->kind == E_LITERAL) arg->type = T_ERR; // Only the fields it says are used: it's no component of its own (gen_override)
        for (int j = 0; j < p->overrides.count && !again; j++) if (p->overrides.items[j]->type_decl == comp) diag_error_purr(arg->at, "root component '" STR_FMT "' is overridden twice", STR_ARG(comp->name));
        vec_push(p->overrides, arg);
        // (The tree's components are their world's already, prefab_spawned)
        bool present = false;
        for (int j = 0; j < root->args.count; j++) {
            const decl *has = root->args.items[j]->type_decl;
            present |= has == comp || (local && has == comp->local_placement);
        }
        if (!present && !if_present) {
            expr *value = NEW(expr); value->kind = E_LITERAL; value->at = arg->at; value->name = comp->qualified; value->type_decl = comp;
            vec_push(root->args, value);
        }
    }
    // Spawned with an owner, what is under it that takes one is made with one too, and given the root's as the prefab
    // is there (gen_owned_below in codegen.c)
    bool owned = false;
    for (int j = 0; j < root->args.count; j++) owned |= root->args.items[j]->type_decl == c->prog->owner;
    for (int i = 1; owned && !local && i < p->entities.count; i++) {
        expr *child = p->entities.items[i].spawn;
        comp_mask has = {0};
        for (int j = 0; j < child->args.count; j++) {
            if (child->args.items[j]->type_decl) has = mask_or(has, bit(child->args.items[j]->type_decl));
        }
        if (!takes_owner(c->prog, has)) continue;
        p->owns_below = c->prog->owned_below = true;
        if (mask_has(has, c->prog->owner->index)) continue;
        expr *value = NEW(expr); value->kind = E_LITERAL; value->at = e->at; value->name = c->prog->owner->name; value->type_decl = c->prog->owner;
        vec_push(child->args, value);
    }
    e->names_taken = true;
    bool text = false;
    const unit *saved = c->unit;
    for (int i = 0; i < p->entities.count; i++) {
        expr *spawn = p->entities.items[i].spawn;
        for (int j = 0; j < spawn->args.count; j++) {
            expr *arg = spawn->args.items[j] = prefab_placed(c, spawn->args.items[j], local);
            decl *comp = component_placement(c->prog, arg->type_decl, local, arg->at);
            if (!comp) continue;
            if (!check_component_side(c, arg, comp)) continue;
            spawn->spawn_mask = mask_or(spawn->spawn_mask, bit(comp));
            text |= decl_holds_text(comp);
            note_text_write(c, decl_holds_text(comp), e->at, comp, true);
        }
        c->prog->spawned_mask = mask_or(c->prog->spawned_mask, spawn->spawn_mask);
        vec_push(c->spawns, spawn);
    }
    c->unit = saved;
    if (load) {
        decl *marker = prefab_scene_marker(c->prog, local);
        root->spawn_mask = mask_or(root->spawn_mask, bit(marker));
        e->type_decl = marker;
    }
    if (p->entities.count > 1) {
        ensure_hierarchy(c->prog, local);
        // Parenting helpers also support transformless organizational nodes.
        // Their optional Transform loads still need the placement's C type.
        decl *transform = find_type(c, str_from("Transform"), e->at);
        component_placement(c->prog, transform, local, e->at);
    }
    e->spawn_mask = root->spawn_mask;
    for (int i = 0; i < p->entities.count; i++) {
        const expr *spawn = p->entities.items[i].spawn;
        note_makes(c, spawn->spawn_mask);
        for (int j = 0; j < spawn->args.count; j++) note_made_with(c, spawn->args.items[j], spawn->spawn_mask);
    }
    for (int i = 0; i < p->overrides.count; i++) note_made_with(c, p->overrides.items[i], e->spawn_mask);
    vec_push(c->spawns, e);
    if (inherits(c)) {
        note_act(c, local, e->at, load ? (local ? "loads local prefab scenes" : "loads prefab scenes")
                                       : local ? "spawns local prefab entities" : "spawns prefab entities", true, text);
        if (load && !local) c->method->acts_turn = "loads prefab scenes";
    }
    note_spawn(c);
    return local ? (type){TY_LOCAL_ENTITY, NULL} : T_ENTITY_;
}

// The components of a Spawn through a value that can name no prefab, checked as check_prefab_spawn checks them for
// the first prefab it can name: where it can name one, they are that prefab's root's
static void check_choice_overrides(checker *c, expr *e)
{
    for (int i = 1; i < e->args.count; i++) {
        expr *arg = e->args.items[i];
        const str named = i < e->arg_names.count ? e->arg_names.items[i] : (str){0};
        if (named.len && !set_if_present(e, i)) diag_error_purr(arg->at, "prefab root components take no argument name but 'ifPresent'. Remove the name");
        decl *comp = check_component_arg(c, arg, "Spawn prefab overrides");
        if (!comp) continue;
        if (arg->kind == E_LITERAL) arg->type = T_ERR; // (As in check_prefab_spawn)
        for (int j = 1; j < i; j++) {
            if (e->args.items[j]->type_decl == comp) diag_error_purr(arg->at, "root component '" STR_FMT "' is overridden twice", STR_ARG(comp->name));
        }
        (void)check_component_side(c, arg, component_placement(c->prog, comp, e->local_world, arg->at));
    }
}

// Spawn(value, components...): a Spawn of the prefab `value` names. The build
// knows every prefab it can name, so the call is checked as a Spawn of each one's name with the same components,
// and each of those is a site as any Spawn of a prefab is: its entities' archetypes, the Transforms it offers, what
// is under what and what the schedule says of spawning are reckoned for each, by the code that reckons them for a
// prefab named in the code. The call itself is none of them: it picks one as it runs (purr_prefab_choice<n>), and
// makes nothing where the value names none of them. What it makes is known to have what every one's root has.
static type check_prefab_choice(checker *c, expr *e, const type value)
{
    const bool local = e->placement_local;
    type made = local ? (type){TY_LOCAL_ENTITY, NULL} : T_ENTITY_;
    made.of = value.of;
    e->call = CALL_SPAWN;
    e->local_world = local;
    e->names_taken = true;
    e->spawns_value = true;
    if (!inherits(c) && !in_async_function(c) && local != local_code(c)) {
        diag_error_rule(e->at, local ? "the match can't spawn a local prefab" : "local code can't change the match. "
                                                            "Use 'local Spawn(prefab)' for local entities");
        return made;
    }
    e->prefab_choice = c->prog->prefab_choices.count;
    vec_push(c->prog->prefab_choices, e);
    comp_mask all = {0};
    for (int i = 0; i < c->prog->prefab_valued.count; i++) {
        decl *d = c->prog->prefab_valued.items[i];
        if (!prefab_value_names(c->prog, value, d)) continue;
        expr *name = NEW(expr);
        name->kind = E_NAME;
        name->at = e->args.items[0]->at;
        name->name = d->qualified.len ? d->qualified : d->name;
        expr *site = NEW(expr);
        *site = *e;
        site->spawns_value = false;
        site->prefab_choices.items = NULL; site->prefab_choices.count = site->prefab_choices.cap = 0;
        site->args.items = NULL; site->args.count = site->args.cap = 0;
        vec_push(site->args, name);
        for (int k = 1; k < e->args.count; k++) vec_push(site->args, e->args.items[k]);
        site->prefab_choice = i + 1;
        check_prefab_spawn(c, site, d, false, e->prefab_choices.count > 0);
        all = e->prefab_choices.count ? mask_and(all, site->spawn_mask) : site->spawn_mask;
        vec_push(e->prefab_choices, site);
    }
    // No prefab it can name, in this build: the call makes nothing, and its components are still checked and passed
    // as they are where it names some (a game that has none yet, or a Prefab<T> of a component no prefab's root has)
    if (!e->prefab_choices.count) {
        check_choice_overrides(c, e);
        // ...and a function that makes nothing is one that spawns, as it is with a prefab: its callers hand it a cause
        if (inherits(c)) note_act(c, local, e->at, local ? "spawns local entities" : "spawns entities", true, false);
    }
    // A Transform that one of them only offers is no part of what the entity is known to have (spawn_offers)
    for (int i = 0; i < c->prog->components.count; i++) {
        const decl *held = c->prog->components.items[i];
        if (!mask_has(all, i)) continue;
        for (int k = 0; k < e->prefab_choices.count; k++) {
            if (spawn_offers(c->prog, e->prefab_choices.items[k], held)) all = mask_andnot(all, bit(held));
        }
    }
    e->spawn_mask = all;
    return made;
}
