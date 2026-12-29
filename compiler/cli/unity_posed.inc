// Objects of the match on an animated skeleton, in the bake. Included by unity_assets.c.
//
// A bone of a PurrAnimator's that is an entity (a field set to it, a script or a collider on it) has the package's Posed
// (packages/animator/posed.purr): its Transform is the pose's after each step, as Unity's Animator leaves it. What is
// kept on a bone and is none itself (a muzzle on the hand, a sword) keeps its own Transform, which code may move, and
// goes with the bone it's on: so the nearest bone above any entity is an entity too. Above one the code can name, every
// bone is, up to the animator's object, so that its `localPosition` and `localEulerAngles` are on the bone Unity has it on.
// A hitbox alone needs no more than the nearest: its place in the world is all there is to ask of it.
//
// One with a CharacterController of its own is where that puts it, not the pose. One with a Rigidbody goes with the pose
// while it isn't dynamic: its body follows its Transform (the packages' AtBone, StaticAtTransform).

// What an entity asks of the bones above it
typedef enum posed_need { POSED_NONE, POSED_NEAREST, POSED_ALL } posed_need;

// Marks the bones of `a`'s, which plays `x`, from `n` down, `path` being `n`'s from `a`: what those above `n` are to be
static posed_need posed_mark(node *n, const node *a, const anim_pair *x, const char *path);

// ...and of every PurrAnimator the match has from `n` down
static void posed_marks(node *n)
{
    anim_pair *x;
    const owned *o = animator_owned(n);
    const bool carried = o && animator_reason_of(o, &x) == ANIMATOR_CARRIED;
    for (int i = 0; i < n->child_count; i++) {
        node *c = n->children[i];
        if (!in_match(c)) continue;
        posed_marks(c);
        if (carried) posed_mark(c, n, x, c->name);
    }
}

// Whether an object is an entity for more than the physics on it: code can ask its place by a field, a script or a name
static bool posed_code_knows(const node *n)
{
    bool knows = n->purr || n->referenced || children_entity(n) || named_entity(n) || active_between(n);
    for (int i = 0; !knows && i < n->owned_count; i++) knows = !n->owned[i].removed && n->owned[i].component->identity;
    return knows;
}

static posed_need posed_mark(node *n, const node *a, const anim_pair *x, const char *path)
{
    posed_need under = POSED_NONE;
    // What is under another PurrAnimator is on its skeleton, not on this one
    for (int i = 0; !animator_owned(n) && i < n->child_count; i++) {
        node *c = n->children[i];
        if (!in_match(c)) continue;
        const size_t size = strlen(path) + strlen(c->name) + 2;
        char *below = grab(size);
        snprintf(below, size, "%s/%s", path, c->name);
        const posed_need need = posed_mark(c, a, x, below);
        if (need > under) under = need;
        free(below);
    }
    const posed_need own = !emitted_entity(n) ? POSED_NONE : posed_code_knows(n) ? POSED_ALL : POSED_NEAREST;
    for (int k = 0; k < x->is->bones.count; k++) {
        if (!str_eq_c(x->is->bones.items[k], path)) continue;
        n->posed_by = a;
        n->posed_bone = k;
        n->carries_posed |= under != POSED_NONE;
        return under == POSED_ALL || own == POSED_ALL ? POSED_ALL : POSED_NONE;
    }
    return own > under ? own : under;
}

static void posed_write(emitter *e, const node *n, const int depth)
{
    if (!n->posed_by || (physics_entity(n) && physics_owned(n, PHYSICS_CONTROLLER))) return;
    const node *above = n->parent;
    while (above != n->posed_by && !emitted_entity(above)) above = above->parent;
    if (above != n->posed_by && above->posed_by != n->posed_by) return; // (not one of the skeleton's: its place is no pose's)
    char *animated = joint_path(e, n->posed_by);
    indent(&e->out, depth);
    putf(&e->out, "Animator.Posed { animated = %s, ", animated);
    if (above == n->posed_by) {
        putf(&e->out, "above = %s, bone = %d };\n", animated, n->posed_bone);
    } else {
        char *on = joint_path(e, above);
        putf(&e->out, "above = %s, bone = %d, under = %d };\n", on, n->posed_bone, above->posed_bone);
        free(on);
    }
    free(animated);
}
