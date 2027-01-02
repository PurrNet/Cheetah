// Included by unity_assets.c. A prefab instanced many times in a bake is expanded twice at the most: the second time, its
// objects are kept as they are before an instance changes them, and each instance after has a copy. Most of a big nested
// project's bake was the same few prefabs expanded for every instance of them. PURR_KEPT_CHECK expands each one all the
// same, so the bake it holds a kept one to has no copies in it.

static void *copied(const void *items, const int count, const size_t size)
{
    if (!count) return NULL;
    void *out = malloc((size_t)count * size);
    if (!out) abort();
    memcpy(out, items, (size_t)count * size);
    return out;
}

// The tree as it is but for its references, which still name the original's objects: each of those says its `copy`
static node *copy_objects(node *n)
{
    node *to = copied(n, 1, sizeof *n);
    n->copy = to;
    to->copy = NULL;
    to->name = dup(n->name);
    to->components = copied(n->components, n->component_count, sizeof *n->components);
    to->component_capacity = n->component_count;
    for (int i = 0; i < n->component_count; i++) {
        to->components[i].type = dup(n->components[i].type);
        to->components[i].values = dup(n->components[i].values);
    }
    to->owned = copied(n->owned, n->owned_count, sizeof *n->owned);
    to->owned_capacity = n->owned_count;
    for (int i = 0; i < n->owned_count; i++) {
        const owned *o = &n->owned[i];
        owned *c = &to->owned[i];
        c->flats = copied(o->flats, o->flat_count, sizeof *o->flats);
        c->flat_capacity = o->flat_count;
        for (int k = 0; k < o->flat_count; k++) {
            c->flats[k].path = dup(o->flats[k].path);
            c->flats[k].value = o->flats[k].value ? dup(o->flats[k].value) : NULL;
        }
        c->index = copied(o->index, o->index_capacity, sizeof *o->index);
        c->refs = copied(o->refs, o->ref_count, sizeof *o->refs);
        c->ref_capacity = o->ref_count;
    }
    to->refs = copied(n->refs, n->ref_count, sizeof *n->refs);
    to->ref_capacity = n->ref_count;
    to->ids = copied(n->ids, n->id_count, sizeof *n->ids);
    to->id_capacity = n->id_count;
    to->emitted = n->emitted ? dup(n->emitted) : NULL;
    to->children = copied(n->children, n->child_count, sizeof *n->children);
    to->child_capacity = n->child_count;
    for (int i = 0; i < n->child_count; i++) {
        to->children[i] = copy_objects(n->children[i]);
        to->children[i]->parent = to;
    }
    return to;
}

static void copy_references(reference *refs, const int count)
{
    for (int i = 0; i < count; i++) {
        if (refs[i].target) refs[i].target = refs[i].target->copy;
        if (refs[i].on) refs[i].on = refs[i].on->copy;
    }
}

static void copy_targets(node *n)
{
    copy_references(n->refs, n->ref_count);
    for (int i = 0; i < n->owned_count; i++) copy_references(n->owned[i].refs, n->owned[i].ref_count);
    for (int i = 0; i < n->child_count; i++) copy_targets(n->children[i]);
}

// Every object of an expansion is under one of its roots (take_root), so every reference has its copy
static node **copy_roots(node **roots, const int count)
{
    node **out = grab(sizeof *out * (size_t)(count + 1));
    for (int i = 0; i < count; i++) out[i] = copy_objects(roots[i]);
    for (int i = 0; i < count; i++) copy_targets(out[i]);
    return out;
}

static void free_kept_source(asset *a)
{
    for (int i = 0; i < a->kept_count; i++) free_node(a->kept[i]);
    free(a->kept);
    a->kept = NULL;
    a->kept_count = 0;
}

// The objects of a prefab (or a model) for one instance of it, `depth` files down, with what's wrong with its own
// simulated classes marked as said there: a prefab is read as an asset of its own too, but a package's
static bool expand_source(project *p, asset *source, const int depth, node ***roots, int *root_count)
{
    if (source->kept && depth + source->kept_below <= DEPTH_MOST) {
        if (p->deepest < depth + source->kept_below) p->deepest = depth + source->kept_below;
        *roots = copy_roots(source->kept, source->kept_count);
        *root_count = source->kept_count;
        return true;
    }
    // One that says something says it for each instance, so it is never kept
    const bool failed = p->failed;
    const size_t warned = say_so_far();
    const int deepest = p->deepest;
    p->failed = false;
    p->deepest = depth;
    const bool ok = expand_with_body(p, source, depth, NULL, roots, root_count);
    const bool said = p->failed || say_so_far() != warned;
    const int below = p->deepest - depth;
    p->failed |= failed;
    if (p->deepest < deepest) p->deepest = deepest;
    if (!ok) return false;
    for (int k = 0; !source->packaged && ends_with(source->path, ".prefab") && k < *root_count; k++) {
        node *n = (*roots)[k];
        if (*root_count == 1) said_by_source(n, true);
        else if (in_match(n)) said_by_source(n, emitted_entity(n));
    }
    if (said || p->quiet || source->kept || kept_checked()) return true;
    if (!source->instanced) {
        source->instanced = true; // Kept from its second instance on: most prefabs have one
        return true;
    }
    source->kept = copy_roots(*roots, *root_count);
    source->kept_count = *root_count;
    source->kept_below = below;
    return true;
}
