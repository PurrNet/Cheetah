// Objects with physics on them that the game's code moves or sizes by their Transforms (the facts' "movesTransforms" and
// its like: Lowerer.Unity.Physics.Moved.cs). Included by unity_assets.c.
//
// - A Rigidbody's object takes its body along, and so does an object above it: the package's "movedSource" does it, in a
//   game where any may go. A body under another entity's object has the package's LeftAt, where that left it.
// - A collider under a Rigidbody's goes where its object goes on the body, and any is as large as its object is: its shape
//   is baked where and as the scene or the prefab has it (physics_place_on), and beside it where that is on its own object,
//   and how large before any scale (the package's BoxAt, SphereAt...), from which "partsMovedSource" works the shape out
//   again through the Transforms. Only on one that may go (part_moves) or be sized (resizes).
// - A box, a sphere or a capsule whose own size code sets (codes_size: `box.size = v;`) has what the code reads and sets
//   beside it too, Unity's own members (UnityBoxColliderShape...), from which "partsSizedSource" sets where and how large
//   that is before any scale.
// - Scenery, a collider with no Rigidbody, is where its object is: it has a Transform where code may move that
//   (scenery_moves), and none anywhere else (physics_no_transform).

static void moves_read(const json *facts)
{
    const struct {
        const char *fact;
        bool *kept;
    } said[] = {{"movesTransforms", &moves.any}, {"movesHeld", &moves.held}, {"movesFound", &moves.found},
                {"scalesHeld", &moves.scales_held}, {"scalesFound", &moves.scales_found}, {"setsParents", &moves.parents}};
    for (size_t i = 0; i < sizeof said / sizeof said[0]; i++) {
        const json *is = json_get(facts, said[i].fact);
        *said[i].kept = *said[i].kept || (is && is->kind == JSON_TRUE);
    }
    moves.scales_any = moves.scales_any || moves.scales_held || moves.scales_found;
}

static bool emitted_entity(const node *n);
static const map_component *physics2d_needing(const node *n, const char *need);

// Whether code sets, or reads, the size of the object's own 3D colliders: a class of its, or code that does another
// object's (every_collider); or a clip sets it
static bool codes_size(const node *n)
{
    return every_collider.sizes_3d || n->clip_sizes || physics2d_needing(n, COLLIDER_SIZE_NEED) != NULL;
}

// ...and of its 2D ones
static bool codes_size_2d(const node *n)
{
    return every_collider.sizes_2d || n->clip_sizes || physics2d_needing(n, COLLIDER2D_SIZE_NEED) != NULL;
}

// The entity an entity's object is under as it is written (collect), up to `top`: `top` itself where none is between
static const node *moved_above(const node *n, const node *top)
{
    const node *at = n->parent;
    while (at && at != top && !emitted_entity(at)) at = at->parent;
    return at;
}

// Whether code may move an object, or with `scale` size it: by its class, by a class of an object above it that does so to
// what is under it, by a field set to it, or by finding any object there is
static bool moved_by_code(const node *n, const bool scale)
{
    if (scale ? moves.scales_found : moves.found) return true;
    if (n->referenced && (scale ? moves.scales_held : moves.held)) return true;
    for (const node *at = n; at; at = at->parent) {
        for (int i = 0; i < at->owned_count; i++) {
            if (at->owned[i].removed) continue;
            for (const map_component *c = at->owned[i].component; c; c = c->above) {
                if (at == n ? (scale ? c->scales_transform : c->moves_transform) : c->moves_under) return true;
            }
        }
    }
    return false;
}

// Whether a collider of `n`'s is on a bone, which it goes with (animator_bone)
static bool part_on_bone(const node *n)
{
    const node *a, *b;
    const owned *ao;
    anim_pair *x;
    int bone;
    return anim_bone_of(n, &a, &ao, &x, &bone, &b);
}

static const node *physics2d_body(const node *n);

// Whether `n` is scenery on a bone, a collider with no body on it or above it: its static body goes where the bone's
// Transform does (Animator.Posed, StaticAtTransform), as Unity's collider goes with its GameObject
static bool scenery_on_bone(const node *n)
{
    return part_on_bone(n) && !physics_body(n) && !physics2d_body(n) && !physics_owned(n, PHYSICS_CONTROLLER);
}

// Whether `body`, which a collider of `n`'s on a bone is on, is under the animator's object: on a bone itself, or under one
// (body_at_bone), with maybe other bones between it and the collider
static bool bone_carries(const node *n, const node *body)
{
    const node *a, *b;
    const owned *ao;
    anim_pair *x;
    int bone;
    return body && anim_bone_of(n, &a, &ao, &x, &bone, &b) && !anim_follows(n, body, &a, &ao, &x, &bone, &b);
}

// Whether an object's scale in the world may change once the match has it: code sizes it, or one above it; or gives an
// object a parent, whose scale it then has too, and sizes some object (one code can't name, it gives none); or it's
// scenery on a bone, or on a body that is, which clips may size
static bool resizes(const node *n)
{
    if (part_on_bone(n)) return scenery_on_bone(n) || bone_carries(n, physics_body(n)) || bone_carries(n, physics2d_body(n));
    if (!moves.scales_any) return false;
    bool named = false;
    for (const node *at = n; at; at = at->parent) {
        if (moved_by_code(at, true)) return true;
        named = named || at->referenced;
        for (int i = 0; i < at->owned_count && !named; i++) named = !at->owned[i].removed && at->owned[i].component->identity;
    }
    return moves.parents && named;
}

// Whether a collider of `n`'s on `body` (an object above it) may go on it: code may move its object, or one between, or
// size one of them or one above, which its place on the body goes by. The body's own place moves nothing on it
static bool part_moves(const node *n, const node *body)
{
    if (!body || body == n) return false;
    if (part_on_bone(n)) return bone_carries(n, body);
    for (const node *at = n; at && at != body; at = at->parent) {
        if (moved_by_code(at, false)) return true;
    }
    return resizes(n);
}

// The entity an entity's object is under, or NULL: a prefab's root is one whatever it has, and a scene's own entity isn't one
static const node *entity_above(const emitter *e, const node *n)
{
    const node *above = moved_above(n, NULL);
    if (above || e->scene) return above;
    const node *root = n;
    while (root->parent) root = root->parent;
    return root == n ? NULL : root;
}

// Whether an entity's object is under one scaled unevenly, or that code may scale so: a turn there makes other shapes of its
// colliders
static bool under_uneven(const emitter *e, const node *n)
{
    for (const node *at = entity_above(e, n); at; at = at->parent) {
        const double x = fabs(physics_own_scale(at, 0)), y = fabs(physics_own_scale(at, 1)), z = fabs(physics_own_scale(at, 2));
        if (x != y || y != z || moved_by_code(at, true)) return true;
    }
    return false;
}

// Whether code may turn the object of `body`, a collider's own or the one it's on, where that makes other shapes of it
static bool body_tilts(const emitter *e, const node *body)
{
    return body && moved_by_code(body, false) && under_uneven(e, body);
}

// Whether the animator's object of the bone a collider of `n`'s is on may go on that collider's body, or be sized
static bool bone_goes(const node *n)
{
    const node *a, *b, *body = physics_body(n);
    const owned *ao;
    anim_pair *x;
    int bone;
    return anim_follows(n, body, &a, &ao, &x, &bone, &b) && (resizes(a) || part_moves(a, body));
}

// Whether a collider of `n`'s on `body` follows a bone, if it's the one of its entity's that does (animator_bone)
static bool bone_leads(const node *n, const node *body)
{
    const node *a, *b;
    const owned *ao;
    anim_pair *x;
    int bone;
    return anim_follows(n, body, &a, &ao, &x, &bone, &b);
}

// Whether scenery may be moved or sized: its object, or one above it, by code or by a body of its own; or its collider's
// own size or its Offset set, which its object's Transform then scales
static bool scenery_moves(const node *n)
{
    if (codes_size(n) || codes_size_2d(n) || n->clip_offsets) return true;
    for (const node *at = n; at; at = at->parent) {
        if (moved_by_code(at, false) || physics_owned(at, PHYSICS_CONTROLLER) || physics_owned(at, PHYSICS_RIGIDBODY)
            || physics_owned(at, PHYSICS_RIGIDBODY_2D)) return true;
    }
    return resizes(n);
}

// An object's place under its parent, its scale as its colliders are sized by it
static trs part_trs(const node *n)
{
    trs t = trs_of(n);
    for (int i = 0; i < 3; i++) t.scale[i] = physics_own_scale(n, i);
    return t;
}

// A point of `n`'s object in the object of `body`, above it, as the entities' Transforms between the two have it (each
// written as placement_under has it), and `turn` how it's turned there: what the package's Under works out
static void part_under(const node *n, const node *body, double v[3], double turn[4])
{
    static const double none[4] = {0, 0, 0, 1};
    memcpy(turn, none, sizeof none);
    for (const node *at = n; at && at != body;) {
        const node *above = moved_above(at, body);
        trs t = part_trs(at);
        for (const node *up = at->parent; up && up != above; up = up->parent) t = compose(part_trs(up), t);
        double scaled[3], turned[3];
        for (int i = 0; i < 3; i++) scaled[i] = t.scale[i] * v[i];
        rotate(t.rot, scaled, turned);
        for (int i = 0; i < 3; i++) v[i] = t.pos[i] + turned[i];
        mirrored(t.scale, turn);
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
        for (int i = 0; i < 3; i++) out[i] = physics_own_scale(at, i) * v[i];
        rotate(at->rot, out, v);
        mirrored(at->scale, turned);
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
    for (const node *up = body; up; up = up->parent) mirrored(up->scale, to->turn);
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

// What `to` makes of the length of each of the object's own axes, along the axis as it's turned (the package's ScaleOn)
static void part_scale(const part_map *to, double scale[3])
{
    for (int j = 0; j < 3; j++) {
        const double axis[3] = {j == 0, j == 1, j == 2};
        double turned[3];
        rotate(to->turn, axis, turned);
        scale[j] = fabs(to->m[0][j] * turned[0] + to->m[1][j] * turned[1] + to->m[2][j] * turned[2]);
    }
}

// A shape's length made at `scale`, before it: tidied to its float
static double part_unscaled(const double length, const double scale)
{
    return scale > 0 ? (float)(length / scale) : 0;
}

#define PART_LEAST 1e-6 // The smallest a size of an object's own is kept, as none is what nothing sizes (partsSizedSource)

static void part_at_put(emitter *e, const char *what, text *values, const int depth)
{
    indent(&e->out, depth);
    if (values->n) putf(&e->out, "%s { %s };\n", what, values->s);
    else putf(&e->out, "%s;\n", what);
    free(values->s);
}

// Beside a 3D collider's shape (`shape`, at `placed` on `body`, a capsule's turn onto its axis in it, and of `size`), where
// it is on its own object `n`, and how large there where code may size it
static void part_at(emitter *e, const node *n, const node *body, const char *shape, const physics_placed *placed, const part_size *size,
                    const int depth)
{
    part_map to;
    const bool sized = resizes(n);
    if ((!sized && !part_moves(n, body) && !body_tilts(e, body)) || !part_mapped(n, body, &to)) return;
    e->p->parts_moved_3d = true;
    text values = {0};
    puts_(&values, "");
    if (strcmp(shape, "MeshCollider") == 0) {
        part_at_put(e, "Box3D.MeshAt", &values, depth);
        return;
    }
    if (strcmp(shape, "HullCollider") == 0) {
        // Moved as a whole from where it was cooked: that place and turn, before the body's object sizes it, or its own
        // object's frame where it's sized too (mesh_shape)
        if (sized) {
            puts_(&values, "sized = true");
        } else {
            double at[3] = {0, 0, 0}, turn[4];
            part_under(n, body, at, turn);
            anim_put_vector(&values, "at", at);
            physics_put_turn(&values, "turn", turn);
        }
        part_at_put(e, "Box3D.HullAt", &values, depth);
        return;
    }
    double center[3], back[4], axis[4] = {0, 0, 0, 1}, scale[3];
    part_back(&to, placed->offset, center);
    anim_put_vector(&values, "center", center);
    if (strcmp(shape, "Sphere") != 0) {
        conjugate(to.turn, back);
        anim_mul(back, placed->q, axis);
        physics_unit(axis);
        for (int i = 0; i < 4; i++) axis[i] = fabs(axis[i]) < 1e-7 ? 0 : axis[i]; // (a turn there and back is none)
        physics_put_turn(&values, "axis", axis);
    }
    part_scale(&to, scale);
    if (sized && strcmp(shape, "Box") == 0) {
        double unscaled[3];
        for (int i = 0; i < 3; i++) unscaled[i] = part_unscaled(size->box[i], scale[i]);
        physics_put_vector(&values, "size", unscaled);
    } else if (sized && strcmp(shape, "Sphere") == 0) {
        physics_put(&values, "radius", part_unscaled(size->radius, fmax(scale[0], fmax(scale[1], scale[2]))));
    } else if (sized) {
        const double up[3] = {0, 1, 0};
        double along[3];
        rotate(axis, up, along);
        int is = 1;
        for (int i = 0; i < 3; i++) is = fabs(along[i]) > fabs(along[is]) + 1e-6 ? i : is;
        physics_put(&values, "radius", part_unscaled(size->radius, fmax(scale[(is + 1) % 3], scale[(is + 2) % 3])));
        physics_put(&values, "height", part_unscaled(size->height, scale[is]));
    }
    part_at_put(e, strcmp(shape, "Box") == 0 ? "Box3D.BoxAt" : strcmp(shape, "Sphere") == 0 ? "Box3D.SphereAt" : "Box3D.CapsuleAt", &values, depth);
}

// The turn that takes a capsule's y to its Direction's axis, as physics_shape turns one
static void part_along(const int direction, double turn[4])
{
    const double h = sqrt(0.5);
    const double onto[4] = {direction == 2 ? h : 0, 0, direction == 0 ? -h : 0, direction == 1 ? 1 : h};
    memcpy(turn, onto, sizeof onto);
}

// Beside the shape of a 3D collider `o` of `n`'s whose size code sets: the size and Center that code reads, as the
// Inspector has them, and the same as the package's BoxAt, SphereAt or CapsuleAt (part_at), of which the shape is made.
// One that `follows` a bone has none of those: its OnBone is what the size goes to (bone_sized)
static void part_sizes(emitter *e, const owned *o, const physics_kind kind, const bool follows, const int depth)
{
    e->p->parts_moved_3d = e->p->parts_sized_3d = true;
    static const char *const axes[] = {"m_Size.x", "m_Size.y", "m_Size.z"};
    text kept = {0}, at = {0};
    puts_(&kept, "");
    puts_(&at, "");
    double center[3], size[3];
    read_vector(o, "m_Center", 3, center);
    if (center[0] != 0 || center[1] != 0 || center[2] != 0) {
        physics_put_vector(&kept, "center", center);
        physics_put_vector(&at, "center", center);
    }
    if (kind == PHYSICS_BOX) {
        for (int i = 0; i < 3; i++) size[i] = physics_number(o, axes[i], 1);
        if (size[0] != 1 || size[1] != 1 || size[2] != 1) physics_put_vector(&kept, "size", size);
        for (int i = 0; i < 3; i++) size[i] = fmax(fabs(size[i]), PART_LEAST);
        physics_put_vector(&at, "size", size);
    } else {
        const double radius = physics_number(o, "m_Radius", 0.5);
        if (radius != 0.5) physics_put(&kept, "radius", radius);
        if (kind == PHYSICS_CAPSULE) {
            const double height = physics_number(o, "m_Height", 2);
            double turn[4];
            if (height != 2) physics_put(&kept, "height", height);
            if (physics_axis(o) != 1) putf(&kept, "%sdirection = %d", kept.n ? ", " : "", physics_axis(o));
            part_along(physics_axis(o), turn);
            physics_put_turn(&at, "axis", turn);
            physics_put(&at, "radius", fmax(fabs(radius), PART_LEAST));
            physics_put(&at, "height", fmax(fabs(height), PART_LEAST));
        } else {
            physics_put(&at, "radius", fmax(fabs(radius), PART_LEAST));
        }
    }
    const char *shape = kind == PHYSICS_BOX ? "Box" : kind == PHYSICS_SPHERE ? "Sphere" : "Capsule";
    char what[40];
    snprintf(what, sizeof what, "Unity%sColliderShape", shape);
    part_at_put(e, what, &kept, depth);
    snprintf(what, sizeof what, "Box3D.%sAt", shape);
    if (follows) free(at.s);
    else part_at_put(e, what, &at, depth);
}

// What resizes a CharacterController's capsule as its object's scale changes, which its controller says it was sized by
static void character_resizes(emitter *e, const node *n, const int depth)
{
    if (!resizes(n)) return;
    e->p->parts_moved_3d = true;
    indent(&e->out, depth);
    puts_(&e->out, "Box3D.Resizes;\n");
}

// ...and a wheel's: what it was sized by, and what its body was, which its place goes by
static void wheel_resizes(emitter *e, const node *n, const node *body, const int depth)
{
    if (!resizes(n)) return;
    e->p->parts_moved_3d = true;
    const physics_frame own = physics_frame_of(n), whole = physics_frame_of(body);
    double scale[3], of[3];
    physics_lossy(n, &own, scale);
    physics_lossy(body, &whole, of);
    text values = {0};
    puts_(&values, "");
    if (scale[0] != 1 || scale[1] != 1 || scale[2] != 1) physics_put_vector(&values, "scale", scale);
    if (of[0] != 1 || of[1] != 1 || of[2] != 1) physics_put_vector(&values, "body", of);
    part_at_put(e, "Box3D.WheelAt", &values, depth);
}

// Whether an object above a body's may go with no line of the code's that writes its place or its turn: it's a
// CharacterController's (Move), an animator's (root motion), or sized
static bool body_carried(const node *n)
{
    for (const node *at = n->parent; at; at = at->parent) {
        if (physics_owned(at, PHYSICS_CONTROLLER) || animator_owned(at) || (moves.scales_any && moved_by_code(at, true))) return true;
    }
    return false;
}

// A body under another entity's object, which a scene's own entity isn't, goes where that does (the package's LeftAt), in a
// game where one may
static void body_left_at(emitter *e, const node *n, const char *package, const int depth)
{
    const bool carried = body_carried(n);
    if ((!moves.any && !moves.parents && !carried) || !entity_above(e, n)) return;
    if (carried) *(strcmp(package, "Box3D") == 0 ? &e->p->bodies_carried_3d : &e->p->bodies_carried_2d) = true;
    indent(&e->out, depth);
    putf(&e->out, "%s.LeftAt;\n", package);
}

static bool physics2d_sizes(const node *n);

// Whether a collider on `body`, `n`'s or one's under it, is made again as code moves or sizes objects
static bool shapes_go(const node *n, const node *body, const bool three)
{
    if (n != body && physics_owned(n, three ? PHYSICS_RIGIDBODY : PHYSICS_RIGIDBODY_2D)) return false;
    if (part_moves(n, body) || (three ? resizes(n) || codes_size(n) : physics2d_sizes(n) || codes_size_2d(n) || n->clip_offsets)) return true;
    for (int i = 0; i < n->child_count; i++) {
        if (shapes_go(n->children[i], body, three)) return true;
    }
    return false;
}

// Where a body's object is under one scaled unevenly and its colliders are made again: how it was turned as they were (the
// package's ShapedAt), as they stay as they are while the physics turns it. 3D scenery's (`still`) keep their size too
static void body_shaped_at(emitter *e, const node *n, const char *package, const bool still, const int depth)
{
    const bool three = strcmp(package, "Box3D") == 0;
    if (!under_uneven(e, n) || !(still ? resizes(n) || codes_size(n) : body_tilts(e, n) || shapes_go(n, n, three))) return;
    if (three) e->p->parts_moved_3d = true;
    else e->p->parts_moved_2d = true;
    indent(&e->out, depth);
    putf(&e->out, "%s.ShapedAt;\n", package);
}

// Whether a body is on a bone of a PurrAnimator's above it, or under one: it goes with its Transform while it's kinematic
// (the package's AtBone), and needs no LeftAt to tell its own object's move
static bool body_at_bone(emitter *e, const node *n, const char *package, const int depth)
{
    if (!part_on_bone(n)) return false;
    if (strcmp(package, "Box3D") == 0) e->p->bone_bodies_3d = true;
    else e->p->bone_bodies_2d = true;
    indent(&e->out, depth);
    putf(&e->out, "%s.AtBone;\n", package);
    return true;
}
