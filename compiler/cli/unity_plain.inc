// The plain GameObjects above the match's objects, in the bake: those with nothing of the match on them. Included by
// unity_assets.c.
//
// What such a GameObject does to an object under it is folded into that object's own place (placement_under), so the
// match has nothing of it, and an object's local place is counted from the entity above it or from the world. In Unity
// it's counted from the GameObject. So one is an entity with its place, and no more, where something asks for it:
//
// - it's moved, turned or sized, and code reads, sets or keeps the local place of an object under it (the facts'
//   "localPlace", of a class's objects, and "localPlaceOfAny": Lowerer.Identity.Plain.cs);
// - code names what is above an object under it ("above", "aboveOfAny": `transform.parent`, `transform.root`);
// - code asks an object's place among its siblings ("siblings", "siblingsOfAny"), and the GameObject is above that object,
//   or beside it with an entity under it;
// - code keeps an object under it across scene loads, or moves it to another scene, which only one at the top can do
//   ("keeps", "movesScene");
// - a path the code finds an object under it by tells what is right above that object (unity_names.inc);
// - it has a tag the code names, by which that code finds it;
// - it's moved, turned or sized over an object whose PurrEntity lists a Transform with values: what it says is of its place
//   under its parent;
// - it's sized unevenly over something turned: folding it is no place, a turn and a scale any more, and what is under
//   that object would stand elsewhere than in Unity;
// - root motion may move an object under it, and it's flipped or sized unevenly, or is under one that is: which way that
//   goes and turns hangs on each one above (root_motion.purr, RootMovesApart).
//
// So what code is answered never hangs on what other code asks: each question alone has the GameObjects it needs. One
// that is sized to nothing, or is under one that is with no entity between, stays folded: what is under nothing has no
// place to set (a screen's Canvas is saved with a scale of 0, and Unity sizes it as it plays). A project with no such
// GameObject, or whose code asks none of these, gets the bytes it would without this file.
//
// The match has it where its file has it. Unity's side can move it, turn it off or destroy it, and the match, which is
// the same on every machine, doesn't follow: the map says which nodes are these, with the place each was baked at, and
// the runner leaves their GameObjects alone until the match itself changes them (PurrRunner.Plain.cs).

static struct {
    bool place, above, siblings; // Of any object
} plain_any;

static void plain_reset(void)
{
    memset(&plain_any, 0, sizeof plain_any);
}

static bool plain_said(const json *of, const char *fact)
{
    const json *is = json_get(of, fact);
    return is && is->kind == JSON_TRUE;
}

static void plain_read(const json *facts)
{
    plain_any.place = plain_any.place || plain_said(facts, "localPlaceOfAny");
    plain_any.above = plain_any.above || plain_said(facts, "aboveOfAny");
    plain_any.siblings = plain_any.siblings || plain_said(facts, "siblingsOfAny");
}

static void plain_read_class(map_component *m, const json *identity)
{
    m->asks_place = plain_said(identity, "localPlace");
    m->asks_above = plain_said(identity, "above");
    m->asks_siblings = plain_said(identity, "siblings");
}

typedef struct plain_asked {
    bool place, above, siblings, scene;
} plain_asked;

// What code asks of an entity's object: by a class of it, or its base's (an object of a derived class has the base's
// component too), or as it may be any's
static plain_asked plain_asked_of(const node *n)
{
    plain_asked asked = {plain_any.place, plain_any.above, plain_any.siblings, false};
    for (int i = 0; i < n->owned_count; i++) {
        const map_component *c = n->owned[i].component;
        if (n->owned[i].removed || !c->identity) continue;
        asked.place |= c->asks_place;
        asked.above |= c->asks_above;
        asked.siblings |= c->asks_siblings;
        for (const map_component *at = c; at; at = at->above) asked.scene |= at->keeps || at->moves_scene;
    }
    return asked;
}

// An entity whose place is all the match has it for: no code can reach it, so nothing else is said to be on it
static bool plain_unnamed(const node *n)
{
    return n->plain && !n->plain_named;
}

// Whether a path tells an object from others by what is right above it: a name after the first, from the scene's top, or
// under the object `transform.Find` goes down from
static bool plain_told(const node *n)
{
    for (int i = 0; i < paths_count; i++) {
        const path_found *p = &paths_found[i];
        for (int k = 0; k < p->count; k++) {
            if ((k > 0 || p->rooted || !p->scene) && named_as(n, p->parts[k])) return true;
        }
    }
    return false;
}

// Whether a GameObject puts what is under it anywhere else than it would be at the top. A bone goes with its pose
static bool plain_places(const node *n)
{
    for (int i = 0; i < 3; i++) {
        if (n->pos[i] != 0 || fabs(n->rot[i]) > 1e-7 || fabs(n->scale[i] - 1) > 1e-7) return true;
    }
    return n->posed_by != NULL;
}

// Whether a turn under a scale is a place, a turn and a scale again: the axes the scale tells apart stay as they are
static bool plain_folds(const double scale[3], const double turn[4])
{
    double sized[3][3]; // The scale as the turned object has it: its axes, each sized and turned back
    double back[4] = {-turn[0], -turn[1], -turn[2], turn[3]};
    double most = 0;
    for (int k = 0; k < 3; k++) most = fmax(most, fabs(scale[k]));
    for (int k = 0; k < 3; k++) {
        const double axis[3] = {k == 0, k == 1, k == 2};
        double v[3];
        rotate(turn, axis, v);
        for (int i = 0; i < 3; i++) v[i] *= scale[i];
        rotate(back, v, sized[k]);
        for (int i = 0; i < 3; i++) {
            if (fabs(sized[k][i] - (i == k ? scale[k] : 0)) > 1e-6 * most) return false;
        }
    }
    return true;
}

static bool plain_uneven(const double scale[3])
{
    return scale[0] != scale[1] || scale[1] != scale[2];
}

// Whether an entity is under an object, whatever is between
static bool plain_holds(const node *n)
{
    for (int i = 0; i < n->child_count; i++) {
        const node *c = n->children[i];
        if (in_match(c) && (c->plain_besides || plain_holds(c))) return true;
    }
    return false;
}

// Whether a GameObject stays folded, whatever is asked of it
static bool plain_stays(node *n)
{
    if (n->plain_stays) return n->plain_stays > 0; // Known already
    bool stays = false;
    for (const node *at = n; at && !stays && !at->plain_besides; at = at->parent) stays = at->scale[0] == 0 || at->scale[1] == 0 || at->scale[2] == 0;
    n->plain_stays = stays ? 1 : -1;
    return stays;
}

// Whether an object's PurrEntity says where it is, over what its file does
static bool plain_authored(const node *n)
{
    for (int i = 0; i < n->component_count; i++) {
        if (strcmp(n->components[i].type, "Transform") == 0 && n->components[i].values[0]) return true;
    }
    return false;
}

// Whether root motion may move an object
static bool plain_animated(const node *n)
{
    anim_pair *pair;
    const owned *animator = animator_owned(n);
    return animator && animator_reason_of(animator, &pair) == ANIMATOR_CARRIED;
}

// Whether an object, or one above it up to an entity, is flipped or sized by more on one axis than on another
static bool plain_bends(const node *n)
{
    for (const node *at = n; at && !at->plain_besides; at = at->parent) {
        if (plain_uneven(at->scale) || at->scale[0] < 0) return true;
    }
    return false;
}

static void plain_mark(node *n, const bool named)
{
    if (plain_stays(n)) return;
    n->plain = true;
    n->plain_named |= named;
}

static void plain_mark_above(const emitter *e, node *n)
{
    const plain_asked asked = plain_asked_of(n);
    const bool link = asked.above || asked.siblings || asked.scene || plain_told(n), placed = !physics_transformless(e, n) && !referenced_unplaced(n);
    const bool place = asked.place || plain_authored(n), rolls = plain_animated(n);
    trs folded = trs_of(n); // As placement_under has it, up to the last one that is an entity
    bool own = true;        // No other entity is between
    for (node *up = n->parent; up; up = up->parent) {
        if (up->plain_besides) {
            own = false;
            if (!link) break;
            continue;
        }
        const bool shears = own && placed && !plain_folds(up->scale, folded.rot);
        const bool tagged = up->tag && strcmp(up->tag->tag, "Untagged") != 0;
        if (link || tagged || shears || (own && place && plain_places(up)) || (own && rolls && plain_bends(up))) plain_mark(up, asked.above || tagged);
        folded = up->plain ? trs_of(up) : compose(trs_of(up), folded);
    }
    for (int i = 0; asked.siblings && n->parent && i < n->parent->child_count; i++) {
        node *beside = n->parent->children[i];
        if (in_match(beside) && !beside->plain_besides && plain_holds(beside)) plain_mark(beside, false);
    }
}

// Which are entities without this file, known of every object before the first is marked
static void plain_marks_none(node *n, const bool root)
{
    n->plain = n->plain_named = false;
    n->plain_stays = 0;
    n->plain_besides = root || emitted_besides(n);
    for (int i = 0; i < n->child_count; i++) {
        if (in_match(n->children[i])) plain_marks_none(n->children[i], false);
    }
}

static void plain_marks_above(const emitter *e, node *n)
{
    if (n->plain_besides && n != e->root) plain_mark_above(e, n);
    for (int i = 0; i < n->child_count; i++) {
        if (in_match(n->children[i])) plain_marks_above(e, n->children[i]);
    }
}

// What code reaches from one it can name, which the match has for that alone: a child of it (`transform.parent.GetChild(0)`),
// or one it finds under it by name. Known once each that can be named is
static void plain_marks_under(node *n, const bool under)
{
    if (!n->plain_besides && ((under && children_any) || emitted_besides(n)) && !(plain_stays(n) && plain_holds(n))) {
        n->plain = n->plain_named = true;
    }
    for (int i = 0; i < n->child_count; i++) {
        if (in_match(n->children[i])) plain_marks_under(n->children[i], under || n->plain_named);
    }
}

// Marks the objects of an asset, expanded, that are entities for what is asked of them alone, under the entity it's
// written as (e->root): once every other is known (referenced_mark, posed_marks), and before anything is written
static void plain_marks(const emitter *e)
{
    plain_marks_none(e->root, true);
    plain_marks_above(e, e->root);
    plain_marks_under(e->root, false);
}

// The map's record of one, `at` its node: the place it is baked at, by which the runner knows whether the match moved it,
// and whether code can name it, by which it could
static void plain_write(emitter *e, const node *n, const trs placement, const int at)
{
    if (!n->plain) return;
    putf(&e->plain, "%s%d", e->plain.n ? ", " : "", at);
    if (n->plain_named) putf(&e->plain_reached, "%s%d", e->plain_reached.n ? ", " : "", at);
    const double *const parts[] = {placement.pos, placement.rot, placement.scale};
    const int counts[] = {3, 4, 3};
    for (int k = 0; k < 3; k++) {
        for (int i = 0; i < counts[k]; i++) {
            if (e->plain_places.n) puts_(&e->plain_places, ", ");
            number(&e->plain_places, parts[k][i]);
        }
    }
}

// Whether an object of the match above another sizes it, or may once code gives one a scale
static bool plain_sizes(const emitter *e, const node *n)
{
    bool above = false;
    for (const node *at = n->parent; at; at = at->parent) {
        if (e->scene && at == e->root) break; // The scene's own entity, which has no place
        above = above || at->plain || at->plain_besides;
        if (!above) continue; // Folded into the object's own scale
        if (scales_set || plain_uneven(at->scale) || at->scale[0] != 1) return true;
        if (at == e->root) break;
    }
    return false;
}

// An agent's or an obstacle's shape on a body, whose place is the world's, goes by how large its object is there. Where its own
// Transform doesn't say that, the bake marks it. No other object has one, nor a game without these
static void plain_sized_above(emitter *e, const node *n, const int depth)
{
    if (!physics_owned(n, PHYSICS_RIGIDBODY) || (!purr_extra_owned(n, &agent_component) && !obstacle_owned(n)) || !plain_sizes(e, n)) return;
    indent(&e->out, depth);
    puts_(&e->out, "Box3D.SizedAbove;\n");
}
