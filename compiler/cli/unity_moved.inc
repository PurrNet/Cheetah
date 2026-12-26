// Objects with physics on them that the game's code moves by their Transforms (the facts' "movesTransforms",
// "movesOthers" and a class's "movesTransform": Lowerer.Unity.Physics.Moved.cs). Included by unity_assets.c.
//
// - A Rigidbody's object takes its body along: the package's "movedSource" does it, in a game whose code moves any. A body
//   under another entity's object has the package's LeftAt, by which it tells its own object's move from one above it.
// - A collider under a Rigidbody's goes where its object goes on the body: its shape is baked where the scene or the
//   prefab has it (physics_place_on), and beside it where that is on its own object (the package's BoxAt, SphereAt...),
//   from which "partsMovedSource" puts the shape again through the Transforms between the two. Only on a part that may go:
//   its object's class, or one's between it and the body, moves its own object, or some code moves any.

static void moves_read(const json *facts)
{
    const json *any = json_get(facts, "movesTransforms"), *others = json_get(facts, "movesOthers");
    moves_transforms = moves_transforms || (any && any->kind == JSON_TRUE);
    moves_others = moves_others || (others && others->kind == JSON_TRUE);
}

static bool emitted_entity(const node *n);

// The entity an entity's object is under as it is written (collect), up to `top`: `top` itself where none is between
static const node *moved_above(const node *n, const node *top)
{
    const node *at = n->parent;
    while (at && at != top && !emitted_entity(at)) at = at->parent;
    return at;
}

// Whether a collider of `n`'s on `body` (an object above it) may go on it: some code may move its object, or one between.
// One on a bone goes where that goes (animator_bone)
static bool part_moves(const node *n, const node *body)
{
    if (!moves_transforms || !body || body == n) return false;
    bool may = moves_others;
    for (const node *at = n; at && at != body && !may; at = at->parent) {
        for (int i = 0; i < at->owned_count && !may; i++) {
            if (at->owned[i].removed) continue;
            for (const map_component *c = at->owned[i].component; c && !may; c = c->above) may = c->moves_transform;
        }
    }
    const node *a, *b;
    const owned *ao;
    anim_pair *x;
    int bone;
    return may && !anim_bone_of(n, &a, &ao, &x, &bone, &b);
}

// A point of `n`'s object in the object of `body`, above it, as the entities' Transforms between the two have it (each
// written as placement_under has it), and `turn` how it's turned there: what the package's Under works out
static void part_under(const node *n, const node *body, double v[3], double turn[4])
{
    static const double none[4] = {0, 0, 0, 1};
    memcpy(turn, none, sizeof none);
    for (const node *at = n; at && at != body;) {
        const node *above = moved_above(at, body);
        trs t = trs_of(at);
        for (const node *up = at->parent; up && up != above; up = up->parent) t = compose(trs_of(up), t);
        double scaled[3], turned[3];
        for (int i = 0; i < 3; i++) scaled[i] = t.scale[i] * v[i];
        rotate(t.rot, scaled, turned);
        for (int i = 0; i < 3; i++) v[i] = t.pos[i] + turned[i];
        anim_mul(t.rot, turn, turn);
        at = above;
    }
    physics_unit(turn);
}

// ...and that point in the body's own axes, sized as its object is in the world (the package's Sized)
static void part_sized(const node *body, double v[3])
{
    double turned[4] = {0, 0, 0, 1}, back[4], out[3];
    for (const node *at = body; at; at = at->parent) {
        for (int i = 0; i < 3; i++) out[i] = at->scale[i] * v[i];
        rotate(at->rot, out, v);
        anim_mul(at->rot, turned, turned);
    }
    physics_unit(turned);
    conjugate(turned, back);
    rotate(back, v, out);
    memcpy(v, out, sizeof out);
}

// What takes a point of a part's object to its body's axes: three columns and a place. False where it flattens one, so
// that nothing takes a point back
typedef struct part_map {
    double m[3][3], at[3], turn[4];
} part_map;

static bool part_mapped(const node *n, const node *body, part_map *to)
{
    double unused[4];
    memset(to, 0, sizeof *to);
    part_under(n, body, to->at, to->turn);
    part_sized(body, to->at);
    for (int j = 0; j < 3; j++) {
        double v[3] = {j == 0, j == 1, j == 2};
        part_under(n, body, v, unused);
        part_sized(body, v);
        for (int i = 0; i < 3; i++) to->m[i][j] = v[i] - to->at[i];
    }
    const double (*m)[3] = (const double (*)[3])to->m;
    const double size = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
                        + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    return fabs(size) > 1e-12;
}

// The point of the part's object that `to` takes to `v`
static void part_back(const part_map *to, const double v[3], double out[3])
{
    const double (*m)[3] = (const double (*)[3])to->m;
    double d[3];
    for (int i = 0; i < 3; i++) d[i] = v[i] - to->at[i];
    const double size = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
                        + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    for (int k = 0; k < 3; k++) {
        const int a = (k + 1) % 3, b = (k + 2) % 3; // Cramer's rule, by the columns that aren't the k-th
        const double cross[3] = {m[1][a] * m[2][b] - m[2][a] * m[1][b], m[2][a] * m[0][b] - m[0][a] * m[2][b], m[0][a] * m[1][b] - m[1][a] * m[0][b]};
        out[k] = physics_clean((float)((d[0] * cross[0] + d[1] * cross[1] + d[2] * cross[2]) / size));
    }
}

static void part_at_put(emitter *e, const char *what, text *values, const int depth)
{
    indent(&e->out, depth);
    if (values->n) putf(&e->out, "%s { %s };\n", what, values->s);
    else putf(&e->out, "%s;\n", what);
    free(values->s);
}

// Beside a 3D part's shape (`shape`, at `placed` on `body`, a capsule's turn onto its axis in it), where it is on `n`
static void part_at(emitter *e, const node *n, const node *body, const char *shape, const physics_placed *placed, const int depth)
{
    part_map to;
    if (!part_moves(n, body) || !part_mapped(n, body, &to)) return;
    e->p->parts_moved_3d = true;
    text values = {0};
    puts_(&values, "");
    if (strcmp(shape, "HullCollider") == 0) {
        // Moved as a whole from where it was cooked: that place and turn, before the body's object sizes it
        double at[3] = {0, 0, 0}, turn[4];
        part_under(n, body, at, turn);
        anim_put_vector(&values, "at", at);
        physics_put_turn(&values, "turn", turn);
        part_at_put(e, "Box3D.HullAt", &values, depth);
        return;
    }
    double center[3], back[4], axis[4];
    part_back(&to, placed->offset, center);
    anim_put_vector(&values, "center", center);
    if (strcmp(shape, "Sphere") != 0) {
        conjugate(to.turn, back);
        anim_mul(back, placed->q, axis);
        physics_unit(axis);
        for (int i = 0; i < 4; i++) axis[i] = fabs(axis[i]) < 1e-7 ? 0 : axis[i]; // (a turn there and back is none)
        physics_put_turn(&values, "axis", axis);
    }
    part_at_put(e, strcmp(shape, "Box") == 0 ? "Box3D.BoxAt" : strcmp(shape, "Sphere") == 0 ? "Box3D.SphereAt" : "Box3D.CapsuleAt", &values, depth);
}

// Whether an entity's body tells its own object's moves from those of what is above it (the package's LeftAt): it's
// under another entity's object, which a scene's own entity isn't, and the code moves some
static void body_left_at(emitter *e, const node *n, const char *package, const int depth)
{
    if (!moves_transforms) return;
    const node *above = moved_above(n, NULL);
    if (!above) {
        const node *root = n;
        while (root->parent) root = root->parent;
        if (root == n || e->scene) return; // (a prefab's root is an entity whatever it has)
    }
    indent(&e->out, depth);
    putf(&e->out, "%s.LeftAt;\n", package);
}
