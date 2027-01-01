// Part of check.c: the ticks that read or move an entity a step places (tick_order.inc runs them after it).
//
// A component a step only gives, `[After(AnimatorStages.Step)] component Posed`, with no [Before] that step, says the step
// gives its entity's Transform too: an entity on a bone is where the pose has it. So is what's under that entity. A tick
// that reads a Transform that can be such an entity's runs after the step, as one that reads the component does. So does
// one that moves such an entity, which the step would put back: and it runs before the first step the component is
// [Before] that it can (AnimatorStages.Taken), which takes where code put it.
//
// Which entities are such is what the prefabs' text and the code's Spawns say. Whose Transform a piece of code reads is
// followed back to where the handle comes from (placed_value), and is one of theirs where that's
//   - the code's own entity or a query's row, by filters such an entity passes;
//   - what such a Spawn made, or an entity code puts under one of theirs (SetParent);
//   - a field, of a component, of a struct in one or of an event, that some prefab's text or some code sets to such an
//     entity; an element of a list that holds one; or what a function returns of these. (Where lists are objects, of any
//     list of that type: the field of their box, which every name of one reads.)
// A tick whose handle comes from elsewhere (a raycast, a search) isn't put anywhere: most code that reads a Transform is
// after no bone's, and moving it would change what it's written before and after. `[After(...Step)]` says it.

typedef struct placed_field {
    const void *holder; // The type that has it; a local that is a list, or a function for what it returns, with no name
    str name;
} placed_field;

typedef struct placed_entity {
    const expr *made;
    comp_mask own;
    bool root;
} placed_entity;

typedef struct placed_reads {
    const checker *c;
    const program *prog;
    const decl *transform;
    comp_mask places, sparse;
    VEC(placed_entity) entities; // One of each kind
    VEC(placed_field) fields;
    VEC(const expr *) spawned;   // The Spawns in code that make one
    VEC(const void *) seen;      // The locals and parameters a handle came through
    VEC(const decl *) code;      // What reads one's Transform, then what calls that
    bool reading;                // A handle is followed for its reads: whose text it comes from goes to `code`
    bool own;                    // Only what the step itself places counts, not what's under it
} placed_reads;

// The components that say a step places their entity
static comp_mask placing_components(const program *prog)
{
    comp_mask places = mask_none();
    for (int i = 0; i < prog->components.count; i++) {
        const decl *d = prog->components.items[i];
        bool gives = false;
        for (int a = 0; a < d->attributes.count; a++) {
            const attribute *attr = &d->attributes.items[a];
            for (int k = 0; k < attr->args.count; k++) {
                const enum_member *member = attr->args.items[k].enum_member;
                gives |= member && str_eq_c(attr->name, "After") && !names_member(d, "Before", member);
            }
        }
        if (gives) places = mask_or(places, mask_bit(i));
    }
    return places;
}

static bool placed_has_field(const placed_reads *r, const void *holder, const str name)
{
    for (int k = 0; k < r->fields.count; k++) {
        if (r->fields.items[k].holder == holder && str_eq(r->fields.items[k].name, name)) return true;
    }
    return false;
}

static bool placed_field_add(placed_reads *r, const void *holder, const str name)
{
    if (!holder || placed_has_field(r, holder, name)) return false;
    const placed_field one = {holder, name};
    vec_push(r->fields, one);
    return true;
}

static bool placed_names(const expr *value, const bool *placed, const int self)
{
    if (value->prefab_reference) return placed[value->kind == E_THIS ? self : value->prefab_entity];
    for (int i = 0; value->kind == E_LIST && i < value->args.count; i++) {
        if (placed_names(value->args.items[i], placed, self)) return true;
    }
    return false;
}

// The fields the text of `held` sets to a placed entity, through its structs' and its lists'
static void placed_fields(placed_reads *r, const expr *held, const bool *placed, const int self)
{
    if (held->kind == E_LIST) {
        for (int i = 0; i < held->args.count; i++) placed_fields(r, held->args.items[i], placed, self);
    }
    if (held->kind != E_LITERAL) return;
    for (int i = 0; i < held->inits.count; i++) {
        const expr *value = held->inits.items[i].value;
        if (!value) continue;
        placed_fields(r, value, placed, self);
        if (!placed_names(value, placed, self)) continue;
        placed_field_add(r, written_struct(held->type_decl), held->inits.items[i].name);
    }
}

static void placed_collect(placed_reads *r)
{
    for (int s = 0; s < r->prog->prefab_sites.count; s++) {
        const expr *made = r->prog->prefab_sites.items[s];
        const prefab_instance *p = made->prefab;
        if (made->local_world || !p->entities.count) continue;
        bool *placed = arena_alloc(sizeof(bool) * (size_t)p->entities.count);
        bool any = false;
        for (int i = 0; i < p->entities.count; i++) { // (each after the one it's under)
            const prefab_entity *pe = &p->entities.items[i];
            placed[i] = mask_intersects(pe->spawn->spawn_mask, r->places) || (i > 0 && pe->parent >= 0 && placed[pe->parent]);
            if (!placed[i]) continue;
            any = true;
            bool known = false;
            for (int k = 0; k < r->entities.count && !known; k++) {
                const placed_entity *had = &r->entities.items[k];
                known = i > 0 && !had->root && mask_eq(had->own, pe->spawn->spawn_mask);
            }
            const placed_entity one = {made, pe->spawn->spawn_mask, i == 0};
            if (!known) vec_push(r->entities, one);
        }
        for (int i = 0; any && i < p->entities.count; i++) {
            const expr *spawn = p->entities.items[i].spawn;
            for (int a = 0; a < spawn->args.count; a++) placed_fields(r, spawn->args.items[a], placed, i);
        }
    }
}

static bool placed_admitted(const placed_reads *r, const comp_mask need, const comp_mask without)
{
    for (int i = 0; i < r->entities.count; i++) {
        const placed_entity *e = &r->entities.items[i];
        if (r->own && !mask_intersects(e->own, r->places)) continue;
        const kept_reach reach = kept_reach_of(r->prog, e->own, r->transform, e->made, e->root, false, r->sparse);
        if (kept_admits(need, without, &reach, r->sparse)) return true;
    }
    return false;
}

static void placed_read_by(placed_reads *r, const decl *code)
{
    for (int i = 0; i < r->code.count; i++) if (r->code.items[i] == code) return;
    if (code) vec_push(r->code, code);
}

// Whether the handle `e`, in the text of `code`, can name an entity a step places, or, being a list, hold one
static bool placed_value(placed_reads *r, const expr *e, const decl *code);

static bool placed_seen(placed_reads *r, const void *what)
{
    for (int i = 0; i < r->seen.count; i++) if (r->seen.items[i] == what) return true;
    vec_push(r->seen, what);
    return false;
}

// What every call hands to parameter `p`
static bool placed_param(placed_reads *r, const param *p)
{
    if (p->is_out || placed_seen(r, p)) return false;
    bool any = false;
    for (int i = 0; i < r->c->calls.count; i++) {
        const call_site *call = &r->c->calls.items[i];
        const decl *to = call->to;
        if ((uintptr_t)p < (uintptr_t)to->params.items || (uintptr_t)p >= (uintptr_t)(to->params.items + to->params.count)) continue;
        const int k = (int)(p - to->params.items);
        if (!to->is_operator && k < call->call->args.count) any |= placed_value(r, call->call->args.items[k], call->from);
    }
    return any;
}

static bool placed_local(placed_reads *r, const stmt *local, const decl *code)
{
    if (placed_seen(r, local)) return false;
    bool any = placed_has_field(r, local, (str){0});
    if (any && r->reading) placed_read_by(r, code);
    if (local->value) any |= placed_value(r, local->value, code);
    for (const entity_given *given = local->given; given; given = given->next) {
        if (given->value) any |= placed_value(r, given->value, given->code);
    }
    return any;
}

static bool placed_value(placed_reads *r, const expr *e, const decl *code)
{
    bool is = false; // ...as this expression itself says
    switch (e->kind) {
    case E_THIS: is = code && code->kind == DECL_SYSTEM && code->per_entity && placed_admitted(r, code->need_mask, code->without_mask); break;
    case E_LIST: {
        bool any = false;
        for (int i = 0; i < e->args.count; i++) any |= placed_value(r, e->args.items[i], code);
        return any;
    }
    case E_CONDITIONAL:
    case E_COALESCE: {
        const bool one = placed_value(r, e->lhs, code), other = placed_value(r, e->rhs, code);
        return one || other;
    }
    case E_INDEX: return placed_value(r, e->object, code);
    case E_NAME:
        if (e->bind == BIND_PARAM && e->param) return placed_param(r, e->param);
        if (e->bind == BIND_LOCAL && e->local) return placed_local(r, e->local, code);
        is = e->bind == BIND_FIELD && e->field && code && placed_has_field(r, written_struct(code->owner), e->field->name);
        break;
    case E_MEMBER: {
        const decl *holder = e->object ? e->object->type.decl : NULL;
        if (!holder) return false;
        if (holder->query_row && str_eq_c(e->member, "entity") && holder->query_source)
            is = placed_admitted(r, holder->query_source->query_need_mask, holder->query_source->query_without_mask);
        else is = e->field && placed_has_field(r, written_struct(holder), e->field->name);
        break;
    }
    case E_CALL:
    case E_METHOD:
        if (e->call == CALL_CONSTRUCT && e->ctor == CTOR_ENTITY_OF && e->args.count == 1) return placed_value(r, e->args.items[0], code);
        for (int i = 0; e->call == CALL_SPAWN && i < r->spawned.count && !is; i++) is = r->spawned.items[i] == e;
        if (e->method) is = placed_has_field(r, e->method, (str){0});
        break;
    default: break;
    }
    if (is && r->reading) placed_read_by(r, code);
    return is;
}

static bool placed_entity_add(placed_reads *r, const expr *made, const comp_mask own, const bool root)
{
    for (int i = 0; i < r->entities.count; i++) {
        const placed_entity *had = &r->entities.items[i];
        if (had->made == made && had->root == root && mask_eq(had->own, own)) return false;
    }
    const placed_entity one = {made, own, root};
    vec_push(r->entities, one);
    return true;
}

static bool placed_spawn_add(placed_reads *r, const expr *spawn)
{
    for (int i = 0; i < r->spawned.count; i++) if (r->spawned.items[i] == spawn) return false;
    vec_push(r->spawned, spawn);
    placed_entity_add(r, spawn, spawn->spawn_mask, true);
    return true;
}

// An entity code puts under one a step places is where that is too, so what names it here names one everywhere
static bool placed_under(placed_reads *r, const expr *child, const decl *code)
{
    while (child->kind == E_CALL && child->call == CALL_CONSTRUCT && child->ctor == CTOR_ENTITY_OF && child->args.count == 1) child = child->args.items[0];
    if (child->kind == E_CALL && child->call == CALL_SPAWN) return placed_spawn_add(r, child);
    if (child->kind == E_NAME && child->bind == BIND_LOCAL && child->local && child->local->value && child->local->value != child)
        return placed_under(r, child->local->value, code);
    if (child->kind == E_MEMBER && child->field && child->object) return placed_field_add(r, written_struct(child->object->type.decl), child->field->name);
    if (child->kind == E_THIS && code && code->kind == DECL_SYSTEM && code->per_entity) return placed_entity_add(r, NULL, code->need_mask, false);
    return false;
}

// What code spawns with a component that says so, and what it gives of these to fields, lists, callers and children
static void placed_follow(placed_reads *r)
{
    const program *prog = r->prog;
    for (int i = 0; i < r->c->spawns.count; i++) {
        const expr *spawn = r->c->spawns.items[i];
        if (!spawn->prefab && !spawn->local_world && mask_intersects(spawn->spawn_mask, r->places)) placed_spawn_add(r, spawn);
    }
    for (bool again = r->entities.count > 0; again;) {
        again = false;
        for (int i = 0; i < prog->entity_gives.count; i++) {
            const entity_give *give = &prog->entity_gives.items[i];
            if (!give->under && placed_has_field(r, give->to, give->field)) continue;
            r->seen.count = 0;
            if (!placed_value(r, give->under ? give->under : give->value, give->code)) continue;
            again |= give->under ? placed_under(r, give->value, give->code) : placed_field_add(r, give->to, give->field);
        }
    }
}

// Marks the systems among `r->code` and what calls it
static void placed_mark(placed_reads *r, uint8_t *does, const uint8_t what)
{
    for (int i = 0; i < r->code.count; i++) { // (which grows as it goes)
        for (int k = 0; k < r->c->calls.count; k++) {
            if (r->c->calls.items[k].to == r->code.items[i]) placed_read_by(r, r->c->calls.items[k].from);
        }
    }
    for (int i = 0; i < r->prog->systems.count; i++) {
        for (int k = 0; k < r->code.count; k++) if (r->code.items[k] == r->prog->systems.items[i]) does[i] |= what;
    }
    r->code.count = 0;
}

// What each system does with the Transform of an entity a step places, itself or through what it calls: PLACED_READ,
// PLACED_MOVED or both. NULL where the game has none
static uint8_t *ticks_using_placed(const checker *c)
{
    const program *prog = c->prog;
    placed_reads r = {.c = c, .prog = prog, .transform = kept_transform(prog, false), .places = placing_components(prog), .sparse = mask_none()};
    if (!r.transform || !mask_any(r.places)) return NULL;
    for (int i = 0; i < prog->components.count; i++) {
        if (sparse_component(prog, prog->components.items[i])) r.sparse = mask_or(r.sparse, mask_bit(i));
    }
    placed_collect(&r);
    placed_follow(&r);
    if (!r.entities.count) return NULL;
    uint8_t *does = arena_alloc((size_t)(prog->systems.count ? prog->systems.count : 1));
    memset(does, 0, (size_t)prog->systems.count);
    // Its own, taken as a parameter
    for (int i = 0; i < prog->systems.count; i++) {
        const decl *d = prog->systems.items[i];
        for (int k = 0; d->tick && k < d->params.count; k++) {
            const param *p = &d->params.items[k];
            if (!param_binding(p) || p->type.kind != TY_COMPONENT || p->type.decl != r.transform || p->mode != PARAM_READ || p->verified || p->previous) continue;
            if (placed_admitted(&r, d->need_mask, d->without_mask)) placed_read_by(&r, d);
        }
    }
    for (int i = 0; i < prog->transform_queries.count; i++) {
        const transform_query *q = &prog->transform_queries.items[i];
        if (mask_has(q->need, r.transform->index) && placed_admitted(&r, q->need, q->without)) placed_read_by(&r, q->code);
    }
    r.reading = true;
    for (int i = 0; i < prog->transform_sites.count; i++) {
        const transform_site *site = &prog->transform_sites.items[i];
        r.seen.count = 0;
        if (!site->local && !site->anyone) placed_value(&r, site->entity, site->code);
    }
    placed_mark(&r, does, PLACED_READ);

    // Moved: its own where the step places that very entity (one under a bone is where its code has it on the bone,
    // whenever), and any it reaches by a handle
    for (int i = 0; i < prog->transform_sites.count; i++) {
        const transform_site *site = &prog->transform_sites.items[i];
        r.seen.count = 0;
        if (site->writes && !site->local && !site->anyone) placed_value(&r, site->entity, site->code);
    }
    r.own = true;
    for (int i = 0; i < prog->systems.count; i++) {
        const decl *d = prog->systems.items[i];
        for (int k = 0; d->tick && k < d->params.count; k++) {
            const param *p = &d->params.items[k];
            if (!param_binding(p) || p->type.kind != TY_COMPONENT || p->type.decl != r.transform || p->mode != PARAM_MUT) continue;
            if (placed_admitted(&r, d->need_mask, d->without_mask)) placed_read_by(&r, d);
        }
    }
    placed_mark(&r, does, PLACED_MOVED);
    return does;
}
