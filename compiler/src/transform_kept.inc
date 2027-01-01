// ---------------------------------------------------------------------------
// The Transforms prefabs offer, kept where something can reach them
//
// Unity has a Transform on every GameObject, so `purr unity` writes one for every entity of a prefab or a scene,
// and marks `offered` the ones no PurrEntity lists. An offered Transform nothing reads is 40 bytes a row, an
// archetype of its own beside the same components without it, and what makes everything below it "under a
// Transform" to the schedule (derive_under). So an entity is spawned with its offered Transform only where
// something can reach it: decided here, once every effect of the code is known and before the archetypes derive.
// It goes by the sources alone, so every build of a game makes the same entities (a build that kept more would be
// another layout and another simulation, which couldn't play with the rest). A reload into a build whose code
// reaches other ones starts over: offered_note below.
//
// What reaches an entity's Transform. Each is asked of the entity as it would be with every offered Transform
// kept, and with every component the Adds and Removes that reach it can give it or take from it (kept_reach):
//   1. A system, handler or view whose filters name Transform, taking it or leaving it out, `verified` or not,
//      and admit the entity whichever way Transform falls. Game C# reaches its own `transform` this way alone, and
//      so does Transform.position, whose accessors read the Transforms above an entity whose own the code has.
//   2. A query that names Transform, likewise.
//   3. A World call of Transform (Get, Has, TryGet, Set, Edit, and those of the tick's start), world.LocalToWorld
//      and ParentToWorld, a SetParent as its child or its parent (a detach too: keeping the child where it is
//      reads and writes its Transform, and refuses a child with none), an Add or a Remove of Transform, each on an
//      entity that can be this one. Whose it can be is followed back to where the handle comes from (kept_from): the
//      code's own entity, a query's row, what a Spawn made, and what a prefab's text names in a component's field
//      that no code writes (Unity's Inspector: `public Transform target`, a PlayerSpawner's spawnPoints), which is
//      an entity of that prefab the text names there. A local is every value it's given, a parameter every call's
//      argument. (Where lists are objects such a field's list can have another name, by which it changes: kept_list_alone.)
//      What comes from anywhere else (a field some code writes, a singleton's, an event's, what a function
//      or a World call returns) can be any entity: every offered Transform of that world is kept, and --schedule
//      names the place. One read through an Entity<T> is also an entity that can have T
//      (through it, one that has no T is no entity), and those alone are kept. Any
//      call through an Entity<Transform> whose entity isn't known to have one is such a place too: its test asks
//      whether the entity has a Transform now, whatever component the call names (check.c's note_through records
//      it), and every entity that can have one keeps it.
//   4. The Spawn or Scene.Load that gives its root a Transform of its own.
//   5. An entity below it in the prefab that holds a Transform, or that 3 reaches: where that one is goes by every
//      Transform above it. Nothing else can be below it: a SetParent that names it as the parent is 3.
//   6. A sharded match, and predictionRange: where an entity is, is its Transform's (purr_shard_where). All kept.
//      Prediction.Owned goes by an entity's Owner and its parents' (purr_predict_owned), and reads no Transform.
//   7. Visibility's Set<Transform> and Reset<Transform>: who may have an entity's Transform decides where a
//      recipient's hierarchy is cut (purr_client_hierarchy_cut). All kept.
// Nothing else reads one or asks whether it's there. world.Parent reads the links alone, as Destroy does. Changed
// refuses the engine's components. C is handed what a system's filters name (1). Snapshots, deltas, hashes and
// migration go by what an archetype stores. Entities come in the order of their identities, which no component is
// part of, so every other component of every entity is what it was. What draws the game (Unity, through the
// embed's packet) finds no Transform row for the entity, and leaves its GameObject where its prefab put it.

// The Transform of a world's entities: NULL where nothing of that world names one
static const decl *kept_transform(const program *prog, const bool local)
{
    const decl *t = prog->transform && local ? prog->transform->local_placement : prog->transform;
    return t && t->index >= 0 && t->index < prog->components.count && prog->components.items[t->index] == t ? t : NULL;
}

// What an entity can have of components, whatever the tick: `may` is its own and everything an Add that reaches it
// names, `must` its own that no Remove that reaches it names. Transform is in `may` and not in `must`: it's asked
// both ways. More than the entity's archetypes hold between them, never less.
typedef struct kept_reach {
    comp_mask may, must;
} kept_reach;

// Whether filters that need `need` and exclude `without` can admit an entity. A sparse component's presence is the
// row's, which nothing here follows: filters by one admit either way (`sparse`).
static bool kept_admits(const comp_mask need, const comp_mask without, const kept_reach *r, const comp_mask sparse)
{
    return mask_subset(mask_andnot(need, sparse), r->may) && !mask_intersects(mask_andnot(without, sparse), r->must);
}

// Whether a site said by `from` and `spawn` (change_site) can be of an instance's entity: `made` is the instance's
// Spawn or Scene.Load, which a local set to it names the root of.
// `of`: with neither, the T of the Entity<T> the site reads its entity through, which is then one that can have T.
// `row`: ...and the query it's a row's of, whose filters admit it.
static bool kept_site_reaches(const decl *from, const expr *spawn, const decl *of, const param *row, const expr *made, const bool root,
                              const kept_reach *r, const comp_mask sparse)
{
    if (spawn) return root && spawn == made;
    if (from) return kept_admits(from->need_mask, from->without_mask, r, sparse);
    if (row && !kept_admits(row->query_need_mask, row->query_without_mask, r, sparse)) return false;
    return !of || mask_has(sparse, of->index) || mask_has(r->may, of->index);
}

// Where a site's entity can come from, each of the places its handle does (kept_from)
typedef enum { KEPT_OF_ANY, KEPT_OF_FILTER, KEPT_OF_SPAWN, KEPT_OF_FIELD, KEPT_OF_HELD } kept_of;

typedef struct kept_source {
    kept_of kind;
    const transform_site *site;
    comp_mask need, without;  // KEPT_OF_FILTER: the code's own entity or a query's row, by what its filters ask
    const expr *spawn;        // KEPT_OF_SPAWN: what this Spawn or Scene.Load made, or one of a value's prefabs
    const decl *holder;       // KEPT_OF_FIELD: what the prefabs' text names in this component's field, which no code writes
    const field *named;       // (KEPT_OF_HELD: a Prefab read from an entity's `holder`, prefab_reached.inc)
    loc at;                   // KEPT_OF_ANY: the handle that can be any entity's
} kept_source;

typedef struct kept_flow {
    const checker *c;
    VEC(const call_site *) calls; // Those that hand on an entity, by whose parameters they fill
    VEC(kept_source) sources;     // Of every site, in the sites' order
    VEC(const void *) seen;       // The locals and parameters the site's handle came through
    VEC(const field *) named;     // The fields whose list of entities has another name somewhere (kept_list_alone), once asked
    const expr *read;             // (The list that what was gone through last reads, which gives it none)
    bool names_known;
} kept_flow;

static int kept_call_order(const void *a, const void *b)
{
    const call_site *x = *(const call_site *const *)a, *y = *(const call_site *const *)b;
    const uintptr_t i = (uintptr_t)x->to->params.items, j = (uintptr_t)y->to->params.items;
    if (i != j) return i < j ? -1 : 1;
    return x < y ? -1 : x > y; // One callee's in the code's order
}

static bool kept_seen(kept_flow *f, const void *what)
{
    for (int i = 0; i < f->seen.count; i++) if (f->seen.items[i] == what) return true;
    vec_push(f->seen, what);
    return false;
}

static void kept_any(kept_flow *f, const transform_site *site, const loc at)
{
    const kept_source any = {.kind = KEPT_OF_ANY, .site = site, .at = at};
    vec_push(f->sources, any);
}

// Whether nothing but the prefabs' text puts a value in a match component's field: no code of the game's, no C, and
// not the scene that is loaded with values
static bool kept_text_alone(const checker *c, const decl *holder, const field *named)
{
    if (holder->kind != DECL_COMPONENT || holder->is_local || holder->placement_of || holder->is_scene || holder->builtin
        || holder->c_written || named->code_writes || named->is_local || named->hidden || named->native) return false;
    for (int i = 0; i < c->prog->decls.count; i++) {
        const decl *d = c->prog->decls.items[i];
        if (!d->is_extern) continue;
        if (d->return_type.decl == holder) return false;
        for (int k = 0; k < d->params.count; k++) {
            if (d->params.items[k].type.decl == holder && d->params.items[k].mode == PARAM_MUT) return false;
        }
    }
    return true;
}

// Whether `e` is what's in a list that is an object (open_box), `spawner.spots` of `spawner.spots[i]`: it reads the object and
// gives it no other name
static bool kept_reads_box(const expr *e) { return e->kind == E_MEMBER && e->object && is_box(e->object->type); }

static void kept_list_named(const expr *e, void *with)
{
    kept_flow *const f = with;
    if (kept_reads_box(e)) f->read = e->object;
    else if (e != f->read && e->field && is_box(e->type) && (e->kind == E_MEMBER || (e->kind == E_NAME && e->bind == BIND_FIELD))) vec_push(f->named, e->field);
}

static void kept_lists_named(const decl *d, const each_in *all)
{
    if (!d) return;
    each_in_stmt(d->body, all);
    each_in_stmt(d->sanitize, all);
    each_in_stmt(d->extrapolate, all);
    each_in_expr(d->value, all);
    for (int i = 0; i < d->methods.count; i++) {
        kept_lists_named(d->methods.items[i], all);
        kept_lists_named(d->methods.items[i]->placement_method, all);
    }
}

// Whether the list in a component's field, an object, has nothing in it but what the prefabs' text put there. Each field's
// is one of its own, as the text made it, and one that code puts in the field is a write of it (kept_text_alone). So it
// has while no code changes a list of its type where it is, whoever has it, or while nothing else has this field's:
// `var mine = spawner.spots`, an argument, a field it's put in.
static bool kept_list_alone(kept_flow *f, const expr *list)
{
    if (!list->type.decl->fields.items[0].code_writes) return true;
    if (!f->names_known) {
        const each_in all = {.expr = kept_list_named, .with = f};
        for (int i = 0; i < f->c->prog->decls.count; i++) kept_lists_named(f->c->prog->decls.items[i], &all);
        for (int i = 0; i < f->c->prog->local_parts.count; i++) kept_lists_named(f->c->prog->local_parts.items[i], &all);
        f->names_known = true;
    }
    for (int i = 0; i < f->named.count; i++) if (f->named.items[i] == list->field) return false;
    return true;
}

static void kept_from(kept_flow *f, const transform_site *site, const expr *e, const decl *code, bool within);
static const decl *prefab_held_by(const expr *e);

// Whether a value of type `t` is a Prefab, or a list or an array of them
static bool holds_prefab_value(const type t)
{
    return is_prefab_value(t.kind == TY_LIST || t.kind == TY_ARRAY ? t.decl->fields.items[0].type : t);
}

// The first of the calls whose parameters aren't all before `p`: those of the code it's a parameter of, if any
static int kept_first_call(const kept_flow *f, const param *p)
{
    int low = 0, high = f->calls.count;
    while (low < high) {
        const int middle = (low + high) / 2;
        const decl *to = f->calls.items[middle]->to;
        if ((uintptr_t)(to->params.items + to->params.count) <= (uintptr_t)p) low = middle + 1;
        else high = middle;
    }
    return low;
}

// What every call hands to parameter `p`
static void kept_from_param(kept_flow *f, const transform_site *site, const param *p, const loc at, const bool within)
{
    if (p->mode != PARAM_READ || p->is_out) {
        kept_any(f, site, at);
        return;
    }
    if (kept_seen(f, p)) return;
    bool called = false;
    for (int i = kept_first_call(f, p); i < f->calls.count; i++) {
        const call_site *call = f->calls.items[i];
        const decl *to = call->to;
        if ((uintptr_t)p < (uintptr_t)to->params.items) break;
        const int k = (int)(p - to->params.items);
        // An operator's operands are no arguments, a type's own code can be called for another's, and a worker is
        // another program's to start
        if (to->is_operator || to->is_interpolate || to->is_virtual || to->is_override || to->is_worker || to->is_extern
            || k >= call->call->args.count) {
            kept_any(f, site, at);
            return;
        }
        called = true;
        kept_from(f, site, call->call->args.items[k], call->from, within);
    }
    if (!called) kept_any(f, site, at); // Something else calls it: a system's or a handler's own parameter
}

// Every place the entity `e` names, in the text of `code`, can come from; with `within`, those that the list or the
// array `e` holds can
static void kept_from(kept_flow *f, const transform_site *site, const expr *e, const decl *code, const bool within)
{
    switch (e->kind) {
    case E_DEFAULT:
    case E_NULL:
        return; // No entity's
    case E_THIS:
        if (within || !code || code->kind != DECL_SYSTEM || !code->per_entity) break;
        {
            const kept_source own = {.kind = KEPT_OF_FILTER, .site = site, .need = code->need_mask, .without = code->without_mask};
            vec_push(f->sources, own);
        }
        return;
    case E_LIST:
        if (!within || e->entries) break;
        for (int i = 0; i < e->args.count; i++) kept_from(f, site, e->args.items[i], code, false);
        return;
    case E_CONDITIONAL:
        kept_from(f, site, e->lhs, code, within);
        kept_from(f, site, e->rhs, code, within);
        return;
    case E_CALL:
        if (within) break;
        if (e->call == CALL_CONSTRUCT && e->ctor == CTOR_ENTITY_OF && e->args.count == 1) { // Entity<Enemy>(e): `e`'s
            kept_from(f, site, e->args.items[0], code, false);
            return;
        }
        if (e->call == CALL_SPAWN || e->call == CALL_LOAD) {
            const kept_source made = {.kind = KEPT_OF_SPAWN, .site = site, .spawn = e};
            vec_push(f->sources, made);
            return;
        }
        break;
    case E_INDEX:
        if (within || (e->object->type.kind != TY_LIST && e->object->type.kind != TY_ARRAY)) break;
        kept_from(f, site, e->object, code, true);
        return;
    case E_MEMBER: {
        if (holds_prefab_value(e->type)) {
            const kept_source held = {.kind = KEPT_OF_HELD, .site = site, .holder = prefab_held_by(e), .at = e->at};
            if (!held.holder) break;
            vec_push(f->sources, held);
            return;
        }
        if (within && kept_reads_box(e)) {
            kept_from(f, site, e->object, code, true);
            return;
        }
        const decl *holder = e->object ? e->object->type.decl : NULL;
        if (!holder || e->property) break;
        if (!within && holder->query_row && str_eq_c(e->member, "entity") && holder->query_source) {
            const kept_source row = {.kind = KEPT_OF_FILTER, .site = site, .need = holder->query_source->query_need_mask,
                                     .without = holder->query_source->query_without_mask};
            vec_push(f->sources, row);
            return;
        }
        if (e->object->type.kind != TY_COMPONENT || !e->field || e->local_field || !kept_text_alone(f->c, holder, e->field)) break;
        if (is_box(e->type) && !kept_list_alone(f, e)) break;
        const kept_source named = {.kind = KEPT_OF_FIELD, .site = site, .holder = holder, .named = e->field};
        vec_push(f->sources, named);
        return;
    }
    case E_NAME:
        if (e->bind == BIND_PARAM && e->param) {
            kept_from_param(f, site, e->param, e->at, within);
            return;
        }
        if (e->bind != BIND_LOCAL || !e->local) break;
        {
            const stmt *local = e->local;
            if (local->kind == S_FOREACH) { // An element of what it goes through
                if (within || !local->value || (local->value->type.kind != TY_LIST && local->value->type.kind != TY_ARRAY)) break;
                kept_from(f, site, local->value, code, true);
                return;
            }
            // (A list that changes is written through its name, which no value given to it says)
            if (local->kind != S_VAR || local->out_decl || (within && local->is_mut)) break;
            if (!local->value && !local->is_mut && !local->delayed) break; // `x is Entity name`
            if (kept_seen(f, local)) return;
            if (local->value) kept_from(f, site, local->value, code, within);
            for (const entity_given *given = local->given; given; given = given->next) {
                if (given->value) kept_from(f, site, given->value, given->code, within);
                else kept_any(f, site, e->at);
            }
        }
        return;
    default: break;
    }
    kept_any(f, site, e->at);
}

// The calls that hand on an entity, or with `prefabs` a Prefab, or a list of either, by whose parameters they fill
static void kept_calls(kept_flow *f, const bool prefabs)
{
    for (int i = 0; i < f->c->calls.count; i++) {
        const call_site *call = &f->c->calls.items[i];
        for (int k = 0; k < call->to->params.count; k++) {
            const type t = call->to->params.items[k].type;
            if (prefabs ? !holds_prefab_value(t) : !type_is_entity(t) && t.kind != TY_LIST && t.kind != TY_ARRAY) continue;
            vec_push(f->calls, call);
            break;
        }
    }
    if (f->calls.count > 1) qsort(f->calls.items, (size_t)f->calls.count, sizeof(call_site *), kept_call_order);
}

// The sources of every site
static void kept_follow(kept_flow *f)
{
    const program *prog = f->c->prog;
    kept_calls(f, false);
    for (int i = 0; i < prog->transform_sites.count; i++) {
        const transform_site *site = &prog->transform_sites.items[i];
        f->seen.count = 0;
        if (site->anyone) kept_any(f, site, site->at);
        else kept_from(f, site, site->entity, site->code, false);
    }
}

// Whether the source can be an instance's entity: `made` is the instance's Spawn or Scene.Load. One a prefab's text
// names is that entity's alone, which kept_names finds.
static bool kept_source_reaches(const kept_source *s, const expr *made, const bool root, const kept_reach *r, const comp_mask sparse)
{
    const decl *of = s->site->of;
    if (of && !mask_has(sparse, of->index) && !mask_has(r->may, of->index)) return false;
    switch (s->kind) {
    case KEPT_OF_ANY: return true;
    case KEPT_OF_FILTER: return kept_admits(s->need, s->without, r, sparse);
    case KEPT_OF_SPAWN:
        if (!root) return false;
        for (int i = 0; i < s->spawn->prefab_choices.count; i++) if (s->spawn->prefab_choices.items[i] == made) return true;
        return s->spawn == made;
    default: return false;
    }
}

static kept_reach kept_reach_of(const program *prog, const comp_mask own, const decl *t, const expr *made, const bool root,
                                const bool local, const comp_mask sparse)
{
    kept_reach r = {mask_or(own, mask_bit(t->index)), mask_andnot(own, mask_bit(t->index))};
    for (bool again = true; again;) {
        again = false;
        for (int pass = 0; pass < 2; pass++) {
            const change_sites *sites = pass ? &prog->removes : &prog->adds;
            for (int i = 0; i < sites->count; i++) {
                const change_site *s = &sites->items[i];
                if (s->local != local || !kept_site_reaches(s->from, s->spawn, s->of, s->row, made, root, &r, sparse)) continue;
                const comp_mask next = pass ? mask_andnot(r.must, s->comps) : mask_or(r.may, s->comps);
                if (mask_eq(next, pass ? r.must : r.may)) continue;
                if (pass) r.must = next;
                else r.may = next;
                again = true;
            }
        }
    }
    return r;
}

// An instance whose entities the fields of its prefab's text name, and the first source that names each (or NULL)
typedef struct kept_named {
    const program *prog;
    const expr *made;
    const decl *transform;
    comp_mask sparse;
    bool local;
    const kept_source **by;
} kept_named;

// Whether an entity of the instance, named through an Entity<T>, can have a T: one that can't is none there
static bool kept_named_has(const kept_named *n, const int named, const decl *of)
{
    if (!of || mask_has(n->sparse, of->index)) return true;
    const comp_mask own = n->made->prefab->entities.items[named].spawn->spawn_mask;
    return mask_has(kept_reach_of(n->prog, own, n->transform, n->made, named == 0, n->local, n->sparse).may, of->index);
}

// What names an entity of the instance, of the sources that are what a prefab's text says: the entity whose component
// holds the field (`self`) and the values it's given there
static void kept_name(const kept_named *n, const kept_source *s, const expr *value, const int self)
{
    if (value->prefab_reference) {
        const int named = value->kind == E_THIS ? self : value->prefab_entity;
        if (!n->by[named] && kept_named_has(n, named, s->site->of)) n->by[named] = s;
    }
    value = unboxed(value);
    for (int i = 0; value->kind == E_LIST && i < value->args.count; i++) kept_name(n, s, value->args.items[i], self);
}

static const kept_source **kept_names(const program *prog, const kept_flow *f, const expr *made, const decl *t, const bool local,
                                      const comp_mask sparse)
{
    const prefab_instance *p = made->prefab;
    const kept_named names = {prog, made, t, sparse, local, arena_alloc(sizeof *names.by * (size_t)p->entities.count)};
    for (int i = 0; i < p->entities.count; i++) names.by[i] = NULL;
    for (int k = 0; k < f->sources.count; k++) {
        const kept_source *s = &f->sources.items[k];
        if (s->kind != KEPT_OF_FIELD || s->site->local != local) continue;
        for (int i = 0; i < p->entities.count; i++) {
            const expr *spawn = p->entities.items[i].spawn;
            for (int a = 0; a < spawn->args.count; a++) {
                const expr *held = spawn->args.items[a];
                if (held->kind != E_LITERAL || held->type_decl != s->holder) continue;
                for (int j = 0; j < held->inits.count; j++) {
                    if (str_eq(held->inits.items[j].name, s->named->name)) kept_name(&names, s, held->inits.items[j].value, i);
                }
            }
        }
    }
    return names.by;
}

static void kept_by(prefab_entity *pe, const kept_source *s)
{
    pe->kept = KEPT_REACHED;
    pe->kept_what = s->site->what;
    pe->kept_through = s->kind == KEPT_OF_ANY ? s->site->of : NULL;
    pe->kept_holder = s->holder;
    pe->kept_field = s->named;
    pe->kept_at = s->site->at;
}

// What keeps entity `pe`'s offered Transform, of itself: KEPT_NOT where nothing reaches it
static void kept_decide(const program *prog, const kept_flow *f, prefab_entity *pe, const decl *t, const kept_reach *r, const expr *made,
                        const bool root, const bool local, const comp_mask sparse)
{
    const prefab_instance *p = made->prefab;
    const comp_mask placing = placing_components(prog);
    for (int i = 0; root && i < p->overrides.count; i++) {
        if (!is_transform(prog, p->overrides.items[i]->type_decl)) continue;
        pe->kept = KEPT_GIVEN;
        return;
    }
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        if (d->kind != DECL_SYSTEM || mask_intersects(d->need_mask, placing)) continue; // (what places it reads it for nobody)
        const comp_mask need = mask_or(d->need_mask, d->verified_need), without = mask_or(d->without_mask, d->verified_without);
        if (!mask_has(mask_or(need, without), t->index) || !kept_admits(need, without, r, sparse)) continue;
        pe->kept = KEPT_FILTER;
        pe->kept_code = d;
        pe->kept_without = !mask_has(need, t->index);
        return;
    }
    for (int i = 0; i < prog->transform_queries.count; i++) {
        const transform_query *q = &prog->transform_queries.items[i];
        if (!mask_has(mask_or(q->need, q->without), t->index) || !kept_admits(q->need, q->without, r, sparse)) continue;
        pe->kept = KEPT_QUERY;
        pe->kept_code = q->code;
        pe->kept_without = !mask_has(q->need, t->index);
        pe->kept_at = q->at;
        return;
    }
    for (int i = 0; i < f->sources.count; i++) {
        const kept_source *s = &f->sources.items[i];
        if (s->site->local != local || !kept_source_reaches(s, made, root, r, sparse)) continue;
        kept_by(pe, s);
        return;
    }
}

// What keeps the Transform of an entity that isn't a root goes by its components alone (a local set to a Spawn
// names the root, and nothing else of kept_decide is the instance's): decided once for each set of them, since a
// scene's entities are many, of few kinds
typedef struct kept_memo {
    comp_mask own;
    prefab_entity decided; // Its `kept` and what says why
} kept_memo;

// What a reload needs of it. A world a build made is carried
// into the next one, whose code may reach other Transforms. An entity the old build made without its offered
// Transform can't be given it back (nothing in a world says which prefab's entity one is), and one made with it has
// nowhere to go where the new build makes none like it. So a build says, of each entity a prefab offers a Transform,
// whether it spawns it with one and without: its layout description names them all (purr_layout_offered), by which
// purr_migrate_world refuses a world with an entity the new build makes no other like, and its header says a
// fingerprint of the ones some Spawn makes without, so that a build that keeps others is another layout, whose
// worlds are carried by name and never kept where they are.
static void offered_note(program *prog, const prefab_instance *p, const prefab_entity *pe, const bool local)
{
    const str prefab = p->declaration->name;
    const size_t size = (local ? 6u : 0u) + (size_t)prefab.len + (pe->path.len ? 1u + (size_t)pe->path.len : 0u) + 1u;
    char *name = arena_alloc(size);
    if (pe->path.len) snprintf(name, size, "%s" STR_FMT "." STR_FMT, local ? "local " : "", STR_ARG(prefab), STR_ARG(pe->path));
    else snprintf(name, size, "%s" STR_FMT, local ? "local " : "", STR_ARG(prefab));
    const offered_name one = {name, pe->kept != KEPT_NOT, pe->kept == KEPT_NOT};
    vec_push(prog->offered_names, one);
}

static int offered_order(const void *a, const void *b)
{
    return strcmp(((const offered_name *)a)->name, ((const offered_name *)b)->name);
}

// Each name once, in the order of their bytes, and the fingerprint of the ones made without
static void offered_settle(program *prog)
{
    if (prog->offered_names.count > 1) qsort(prog->offered_names.items, (size_t)prog->offered_names.count, sizeof(offered_name), offered_order);
    int count = 0;
    for (int i = 0; i < prog->offered_names.count; i++) {
        const offered_name one = prog->offered_names.items[i];
        if (count && strcmp(prog->offered_names.items[count - 1].name, one.name) == 0) {
            prog->offered_names.items[count - 1].kept |= one.kept;
            prog->offered_names.items[count - 1].dropped |= one.dropped;
        } else {
            prog->offered_names.items[count++] = one;
        }
    }
    prog->offered_names.count = count;
    uint64_t print = UINT64_C(0xcbf29ce484222325); // FNV-1a
    for (int i = 0; i < count; i++) {
        const offered_name *one = &prog->offered_names.items[i];
        if (!one->dropped) continue;
        prog->offered_dropped = true;
        for (const char *ch = one->name; ; ch++) {
            print = (print ^ (uint8_t)*ch) * UINT64_C(0x100000001b3);
            if (!*ch) break;
        }
        print = (print ^ (one->kept ? 3u : 2u)) * UINT64_C(0x100000001b3);
    }
    prog->offered_print = print;
}

static void keep_offered_transforms(const checker *c)
{
    program *prog = c->prog;
    prog->transforms_offered = prog->transforms_kept = 0;
    prog->offered_names.count = 0;
    prog->offered_dropped = false;
    prog->offered_print = 0;
    prog->transforms_beside[0] = prog->transforms_beside[1] = mask_none();
    comp_mask sparse = mask_none();
    for (int i = 0; i < prog->components.count; i++) {
        if (sparse_component(prog, prog->components.items[i])) sparse = mask_or(sparse, mask_bit(i));
    }
    kept_flow flow = {.c = c};
    if (prog->prefab_sites.count) kept_follow(&flow);
    // What keeps every one of a world's: a site that can be of any of its entities, through a plain Entity
    for (int local = 0; local < 2; local++) {
        transform_keeper all = KEPT_NOT;
        int site = 0;
        if (prog->keep_transforms) all = KEPT_SWITCH;
        else if (!local && (prog->shards || prog->predict_range > 0)) all = KEPT_SETTING;
        for (int i = 0; all == KEPT_NOT && i < flow.sources.count; i++) {
            const kept_source *s = &flow.sources.items[i];
            if (s->site->local != (local != 0) || s->kind != KEPT_OF_ANY || (s->site->of && !s->site->anyone)) continue;
            all = KEPT_ANYWHERE;
            site = 1 + (int)(s->site - prog->transform_sites.items);
            prog->transforms_from[local] = s->at;
        }
        prog->transforms_all[local] = all;
        prog->transforms_site[local] = site;
    }
    VEC(kept_memo) memo[2] = {{0}, {0}};
    for (int s = 0; s < prog->prefab_sites.count; s++) {
        expr *made = prog->prefab_sites.items[s];
        prefab_instance *p = made->prefab;
        const bool local = made->local_world;
        const decl *t = kept_transform(prog, local);
        const int count = p->entities.count;
        if (!t || !count) continue;
        const kept_source **names = prog->transforms_all[local] == KEPT_NOT ? kept_names(prog, &flow, made, t, local, sparse) : NULL;
        // Each entity's Transform among what it's spawned with, or -1; and whether what's above it is read through
        // it: it holds one, or code reaches it by its handle (`carries`: the entity at or below it that does, or -1)
        int *held = arena_alloc(sizeof(int) * (size_t)count);
        int *carries = arena_alloc(sizeof(int) * (size_t)count);
        for (int i = 0; i < count; i++) {
            prefab_entity *pe = &p->entities.items[i];
            const expr *spawn = pe->spawn;
            held[i] = carries[i] = -1;
            for (int j = 0; j < spawn->args.count; j++) {
                if (spawn->args.items[j]->type_decl == t) held[i] = j;
            }
            pe->offered = held[i] >= 0 && spawn->args.items[held[i]]->offered;
            pe->kept = KEPT_NOT;
            if (!pe->offered) {
                if (held[i] >= 0) carries[i] = i;
                else if (prog->transforms_all[local] == KEPT_NOT) {
                    // One with no Transform that a World call or a SetParent reaches: its place is asked for
                    const kept_reach r = kept_reach_of(prog, spawn->spawn_mask, t, made, i == 0, local, sparse);
                    if (names[i]) carries[i] = i;
                    for (int k = 0; k < flow.sources.count && carries[i] < 0; k++) {
                        const kept_source *source = &flow.sources.items[k];
                        if (source->site->local == local && kept_source_reaches(source, made, i == 0, &r, sparse)) carries[i] = i;
                    }
                }
                continue;
            }
            prog->transforms_offered++;
            if (prog->transforms_all[local] != KEPT_NOT) {
                pe->kept = prog->transforms_all[local];
                continue;
            }
            int at = 0;
            while (i > 0 && at < memo[local].count && !mask_eq(memo[local].items[at].own, spawn->spawn_mask)) at++;
            if (i == 0 || at == memo[local].count) {
                const kept_reach r = kept_reach_of(prog, spawn->spawn_mask, t, made, i == 0, local, sparse);
                prog->transforms_beside[local] = mask_or(prog->transforms_beside[local], r.may);
                kept_decide(prog, &flow, pe, t, &r, made, i == 0, local, sparse);
                const kept_memo fresh = {spawn->spawn_mask, *pe};
                if (i > 0) vec_push(memo[local], fresh);
            } else {
                const prefab_entity *as = &memo[local].items[at].decided;
                pe->kept = as->kept;
                pe->kept_code = as->kept_code;
                pe->kept_without = as->kept_without;
                pe->kept_what = as->kept_what;
                pe->kept_through = as->kept_through;
                pe->kept_at = as->kept_at;
            }
            if (pe->kept == KEPT_NOT && names[i]) kept_by(pe, names[i]);
            if (pe->kept != KEPT_NOT) carries[i] = i;
        }
        // 5: an entity is made after the one above it, so from the last one up each has heard from all below it
        for (int i = count - 1; i > 0; i--) {
            const int above = p->entities.items[i].parent;
            if (carries[i] < 0 || above < 0) continue;
            prefab_entity *pe = &p->entities.items[above];
            if (pe->offered && pe->kept == KEPT_NOT) {
                pe->kept = KEPT_BELOW;
                pe->kept_below = carries[i];
            }
            if (carries[above] < 0) carries[above] = carries[i];
        }
        // The rest are spawned without one
        for (int i = 0; i < count; i++) {
            prefab_entity *pe = &p->entities.items[i];
            if (!pe->offered) continue;
            if (!prog->keep_transforms) offered_note(prog, p, pe, local);
            if (pe->kept != KEPT_NOT) {
                prog->transforms_kept++;
                continue;
            }
            expr *spawn = pe->spawn;
            for (int j = held[i]; j + 1 < spawn->args.count; j++) spawn->args.items[j] = spawn->args.items[j + 1];
            spawn->args.count--;
            spawn->spawn_mask = mask_andnot(spawn->spawn_mask, mask_bit(t->index));
            if (i == 0) made->spawn_mask = mask_andnot(made->spawn_mask, mask_bit(t->index));
        }
    }
    for (int i = 0; i < flow.sources.count; i++) {
        const kept_source *s = &flow.sources.items[i];
        if (s->kind == KEPT_OF_FIELD && prog->transforms_all[0] == KEPT_NOT) ((field *)s->named)->places = true;
    }
    offered_settle(prog);
}

// ---------------------------------------------------------------------------
// What `purrc --schedule` says of them

static void kept_place(sb *out, const loc at)
{
    if (at.line <= 0) return;
    sb_put(out, " (");
    schedule_put_place(out, at);
    sb_put(out, ")");
}

static void kept_entity_name(sb *out, const prefab_instance *p, const int i)
{
    schedule_put_name(out, p->declaration->at, p->declaration->name);
    if (p->entities.items[i].path.len) sb_printf(out, "." STR_FMT, STR_ARG(p->entities.items[i].path));
}

static void kept_code_name(sb *out, const decl *code)
{
    sb_printf(out, "%s ", code->kind == DECL_SYSTEM ? system_what(code) : code->kind == DECL_FUNCTION ? "function" : "method");
    schedule_put_name(out, code->at, code->qualified.len ? code->qualified : code->name);
}

// Whether two entities' Transforms are kept by the same thing, said once for both: those kept for what's below them
// are, whichever entity that is, so a scene's lines are as many as the places in the code that reach it, and one
static bool kept_alike(const prefab_entity *a, const prefab_entity *b)
{
    return a->kept == b->kept && a->kept_code == b->kept_code && a->kept_without == b->kept_without && a->kept_what == b->kept_what
        && a->kept_field == b->kept_field && a->kept_at.line == b->kept_at.line && a->kept_at.file == b->kept_at.file;
}

// `many`: it's said of several entities
static void kept_reason(sb *out, const prefab_instance *p, const prefab_entity *pe, const bool many)
{
    switch (pe->kept) {
    case KEPT_GIVEN:
        sb_printf(out, "the %s gives it one", p->load ? "Scene.Load" : "Spawn");
        break;
    case KEPT_FILTER:
        kept_code_name(out, pe->kept_code);
        sb_put(out, pe->kept_without ? " leaves out entities that have a Transform" : " takes Transform");
        break;
    case KEPT_QUERY:
        sb_put(out, "a query of ");
        kept_code_name(out, pe->kept_code);
        sb_put(out, pe->kept_without ? " leaves out entities that have a Transform" : " takes Transform");
        kept_place(out, pe->kept_at);
        break;
    case KEPT_REACHED:
        if (pe->kept_what == through_transform_what) {
            sb_printf(out, "%s asks whether %s one now", pe->kept_what, many ? "they have" : "it has");
        } else if (pe->kept_through) {
            sb_printf(out, "%s of an Entity<", pe->kept_what);
            schedule_put_name(out, pe->kept_through->at, pe->kept_through->name);
            sb_printf(out, "> reaches %s, which can have ", many ? "them" : "it");
            schedule_put_name(out, pe->kept_through->at, pe->kept_through->name);
        } else if (pe->kept_field) {
            sb_printf(out, "%s reaches what ", pe->kept_what);
            schedule_put_name(out, pe->kept_holder->at, pe->kept_holder->name);
            sb_printf(out, "." STR_FMT " names", STR_ARG(pe->kept_field->name));
        } else sb_printf(out, "%s reaches %s", pe->kept_what, many ? "them" : "it");
        kept_place(out, pe->kept_at);
        break;
    case KEPT_BELOW:
        sb_printf(out, "an entity below is placed by %s, as ", many ? "them" : "it");
        kept_entity_name(out, p, pe->kept_below);
        sb_put(out, " is");
        break;
    default: break;
    }
}

void print_transforms_kept(const program *prog, sb *out)
{
    if (!prog->transforms_offered) return;
    sb_printf(out, "\nTransforms that prefabs offer (a Unity GameObject's own, which no PurrEntity lists): %d of %d kept. An entity "
                   "keeps one that code can reach, and has none otherwise.\n", prog->transforms_kept, prog->transforms_offered);
    for (int local = 0; local < 2; local++) {
        int offered = 0;
        for (int s = 0; s < prog->prefab_sites.count; s++) {
            const expr *made = prog->prefab_sites.items[s];
            for (int i = 0; made->local_world == (local != 0) && i < made->prefab->entities.count; i++) offered += made->prefab->entities.items[i].offered;
        }
        if (!offered) continue;
        const char *whose = local ? "the local world's" : "the match's";
        switch (prog->transforms_all[local]) {
        case KEPT_SWITCH:
            sb_printf(out, "         every one of %s is kept: --keep-transforms\n", whose);
            continue;
        case KEPT_SETTING:
            sb_printf(out, "         every one of %s is kept: %s where an entity is, which is its Transform's\n", whose,
                      prog->shards ? "a sharded match goes by" : "predictionRange goes by");
            continue;
        case KEPT_ANYWHERE: {
            const transform_site *site = &prog->transform_sites.items[prog->transforms_site[local] - 1];
            sb_printf(out, "         every one of %s is kept: %s", whose, site->what);
            kept_place(out, site->at);
            if (site->anyone) {
                sb_put(out, " says who may have an entity's, and what's under one a player may not have is cut from it\n");
            } else {
                sb_put(out, " is of an entity that can be any");
                const loc from = prog->transforms_from[local];
                if (from.line != site->at.line || from.file != site->at.file) {
                    sb_put(out, ", as it comes from");
                    kept_place(out, from);
                }
                sb_put(out, ": it isn't 'this', a query's row, what a Spawn made, nor what a prefab's text alone names\n"
                            "           a system that takes 'Transform' reaches its own entity's alone, and so does a call on 'this'\n"
                            "           an 'Entity<T>' reaches the entities that can have T alone\n");
            }
            continue;
        }
        default: break;
        }
        for (int s = 0; s < prog->prefab_sites.count; s++) {
            const expr *made = prog->prefab_sites.items[s];
            const prefab_instance *p = made->prefab;
            if (made->local_world != (local != 0)) continue;
            int had = 0, kept = 0;
            for (int i = 0; i < p->entities.count; i++) {
                had += p->entities.items[i].offered;
                kept += p->entities.items[i].offered && p->entities.items[i].kept != KEPT_NOT;
            }
            if (!had) continue;
            sb_printf(out, "         %s%s(", local ? "local " : "", p->load ? "Scene.Load" : "Spawn");
            schedule_put_name(out, p->declaration->at, p->declaration->name);
            sb_put(out, ")");
            kept_place(out, made->at);
            if (kept) sb_printf(out, ": %d of %d kept\n", kept, had);
            else sb_printf(out, ": none of %d kept\n", had);
            // Those one thing keeps, on one line: the first eight by name
            for (int i = 0; i < p->entities.count; i++) {
                const prefab_entity *pe = &p->entities.items[i];
                if (!pe->offered || pe->kept == KEPT_NOT) continue;
                bool said = false;
                for (int k = 0; k < i && !said; k++) {
                    const prefab_entity *before = &p->entities.items[k];
                    said = before->offered && before->kept != KEPT_NOT && kept_alike(before, pe);
                }
                if (said) continue;
                sb_put(out, "           ");
                int named = 0, more = 0;
                for (int k = i; k < p->entities.count; k++) {
                    const prefab_entity *other = &p->entities.items[k];
                    if (!other->offered || other->kept == KEPT_NOT || !kept_alike(pe, other)) continue;
                    if (named == 8) {
                        more++;
                        continue;
                    }
                    if (named++) sb_put(out, ", ");
                    kept_entity_name(out, p, k);
                }
                if (more) sb_printf(out, " and %d more", more);
                sb_put(out, ": ");
                kept_reason(out, p, pe, named > 1);
                sb_put(out, "\n");
            }
        }
    }
}
