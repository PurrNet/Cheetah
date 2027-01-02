// Unity's own 2D physics as the simulation's: every Rigidbody2D, BoxCollider2D, CircleCollider2D, CapsuleCollider2D,
// PolygonCollider2D and EdgeCollider2D in a baked scene or prefab is baked into the Box2D package's components,
// with the PhysicsMaterial2D each has, but those on an object with
// UnityOnlyPhysics or under one, which stay Unity's own. They are
// mapped as completely as they can be.
//
// Included by unity_assets.c after unity_physics.inc, which reads these components into their objects' slots as it
// reads its own (PHYSICS_RIGIDBODY_2D to PHYSICS_EDGE_2D; any other of Unity's 2D physics is PHYSICS_2D), and whose
// helpers this uses. Its writing (physics2d_write) runs as an entity is written, after the 3D bake's.
//
// What a shape is, by what Unity's 2D physics makes of each collider (Collider2D.GetShapes, read in 6000.0.85f2:
// tests/unity_own_physics2d/unity-shapes.txt): a circle's radius by the larger of its object's lossy scale's x and y;
// a box four corners through its object's whole 2D placement, scaled, turned and sheared, with its Edge Radius as
// it is; a capsule's size by the length each of its object's axes has, its radius half its width across, and no
// longer than it is wide a circle; a polygon's paths through that placement too, cut into convex pieces of at most
// eight corners, a path inside another a hole in it; an edge a segment between each two of its points, or with an
// Edge Radius a capsule that weighs nothing. Each is placed in its body's frame, as a Box2D shape is.

// Unity's default PhysicsMaterial2D's friction, where a collider and its Rigidbody2D name none (Box2D's own is 0.6).
// Its bounciness is Box2D's, none, and Unity's default mixing of two the package's: the geometric mean of the
// frictions (Unity's Mean), the larger bounciness (Unity's Maximum)
#define PHYSICS2D_FRICTION 0.4

// Box2D's shapes, which a Unity collider is one or more of
typedef enum physics2d_form {
    PHYSICS2D_BOX,
    PHYSICS2D_CIRCLE,
    PHYSICS2D_CAPSULE,
    PHYSICS2D_POLYGON,
    PHYSICS2D_SEGMENT,
    PHYSICS2D_PIECES, // What the tiles of the match's Tilemaps are, as they're now (unity_tilemaps.inc)
    PHYSICS2D_FORMS
} physics2d_form;

static const char *const physics2d_forms[PHYSICS2D_FORMS] = {"Box", "Circle", "Capsule", "Polygon", "Segment", "Pieces"};

static const owned *physics2d_rigidbody(const node *n)
{
    return physics_owned(n, PHYSICS_RIGIDBODY_2D);
}

// Whether a Rigidbody2D is in Unity's simulation: one whose Simulated is off is out of it with every collider on
// it, in Unity and so in the simulation, where it's a body that's `paused` (the Box2D package's Body), which code can
// put back in (`rb.simulated = true`)
static bool physics2d_simulated(const owned *rb)
{
    return physics_number(rb, "m_Simulated", 1) != 0;
}

// The object whose Rigidbody2D the 2D colliders of `n` are on: `n`'s own, else the nearest above with one, as Unity
// has it; NULL for none, which makes them static scenery
static const node *physics2d_body(const node *n)
{
    for (const node *at = n; at; at = at->parent) {
        if (physics2d_rigidbody(at)) return at;
    }
    return NULL;
}

// The simulated class on the object that needs `need` of it; NULL for none
static const map_component *physics2d_needing(const node *n, const char *need)
{
    for (int i = 0; i < n->owned_count; i++) {
        const map_component *c = n->owned[i].component;
        if (n->owned[i].removed || !c->identity) continue;
        for (int k = 0; k < c->require_count; k++) {
            if (strcmp(c->requires[k], need) == 0) return c;
        }
    }
    return NULL;
}

// The simulated class on the object that turns its collider on and off or makes it a trigger (its code sets `enabled`
// or `isTrigger` of its own Collider2D: Lowerer.Unity.Physics2D.Colliders.cs), which needs the object's
// CollisionFilter; NULL for none
static const map_component *physics2d_switched(const node *n) { return physics2d_needing(n, PHYSICS2D_FILTER_NEED); }

// ...and the one that sets its own Collider2D's offset or material, or reads its offset
// (Lowerer.Unity.Physics2D.Materials.cs), which needs the object's UnityCollider2DShape; NULL for none
static const map_component *physics2d_shaping(const node *n) { return physics2d_needing(n, PHYSICS2D_SHAPE_NEED); }

// Whether code may turn a 2D collider of the object off or on, or make it a trigger: a class of its object's, or code
// that switches another object's (every_collider), or a clip. One that is off in the Inspector is the simulation's then too, its
// filter `off`
static bool physics2d_switchable(const node *n) { return every_collider.switches_2d || n->clip_switches || physics2d_switched(n) != NULL; }

// ...or set its offset or its material
static bool physics2d_moved(const node *n) { return every_collider.shapes_2d || n->clip_offsets || physics2d_shaping(n) != NULL; }

// Whether each of the object's 2D colliders is entities of its own, the first of them the object's: where code changes
// one, or asks which of them is one, a trigger or a kind of Unity's
static bool physics2d_apart(const node *n)
{
    return every_collider.apart_2d || every_collider.kinds_2d || physics2d_switchable(n) || physics2d_moved(n) || codes_size_2d(n);
}

// Whether code sets a 2D collider's own size, or reads it: a box's, a circle's or a capsule's (codes_size_2d)
static bool physics2d_codes(const node *n, const physics_kind kind)
{
    return (kind == PHYSICS_BOX_2D || kind == PHYSICS_CIRCLE_2D || kind == PHYSICS_CAPSULE_2D) && codes_size_2d(n);
}

// Whether a 2D collider is one the simulation has: on, and of a kind it reads (on a body Unity doesn't simulate too, which
// is paused), or off where code may turn it on (physics2d_switchable), baked turned off
static bool physics2d_merged(const node *n, const owned *o);
static const mesh_export *physics2d_export(const node *n, const owned *o);

// Whether a TilemapCollider2D or a CompositeCollider2D is on, or code may turn it on. A composite always is: Unity 6000.3 keeps one on whatever
// its file says (enabled = false leaves it on in the editor, and one saved off merges its colliders in Play Mode as
// one on does: Tilemap2DTests' Unmerged level), so purr has it as Unity does
static bool physics2d_exported_on(const node *n, const owned *o, const physics_kind kind)
{
    return kind == PHYSICS_COMPOSITE_2D || physics_number(o, "m_Enabled", 1) != 0 || physics2d_switchable(n);
}

static bool tiles_collide(const node *n, const owned *o, physics_kind kind); // Whether its shapes are the match's own Tilemaps' (unity_tilemaps.inc)

static bool physics2d_carried(const node *n, const owned *o, const physics_kind kind)
{
    if (!o) return false;
    // A tilemap or a composite: on (or to be), its shapes exported by the editor, and a tilemap not merged into a composite
    if (kind == PHYSICS_TILEMAP_2D || kind == PHYSICS_COMPOSITE_2D) {
        if (!physics2d_exported_on(n, o, kind) || (kind == PHYSICS_TILEMAP_2D && physics2d_merged(n, o))) return false;
        if (tiles_collide(n, o, kind)) return true;
        const mesh_export *x = physics2d_export(n, o);
        return x && x->state == MESH_READ;
    }
    if (kind < PHYSICS_BOX_2D || kind > PHYSICS_EDGE_2D || physics2d_merged(n, o)) return false;
    return physics_number(o, "m_Enabled", 1) != 0 || physics2d_switchable(n);
}

// The kinds of 2D collider an object's shapes are of, in the order they're written: Unity's five the bake reads, then
// the two whose shapes the editor exports
static const physics_kind physics2d_kinds[] = {PHYSICS_BOX_2D, PHYSICS_CIRCLE_2D, PHYSICS_CAPSULE_2D, PHYSICS_POLYGON_2D,
                                               PHYSICS_EDGE_2D, PHYSICS_TILEMAP_2D, PHYSICS_COMPOSITE_2D};
#define PHYSICS2D_KINDS ((int)(sizeof physics2d_kinds / sizeof physics2d_kinds[0]))

static bool physics2d_shaped(const node *n)
{
    for (int at = 0; at < PHYSICS2D_KINDS; at++) {
        const physics_kind k = physics2d_kinds[at];
        const owned **all;
        const int count = physics_colliders(n, (physics_kind)k, &all);
        bool carried = false;
        for (int i = 0; i < count && !carried; i++) carried = physics2d_carried(n, all[i], (physics_kind)k);
        free((void *)all);
        if (carried) return true;
    }
    return false;
}

// Whether the object is an entity for its 2D physics: one with a Rigidbody2D (Simulated or not), or a 2D collider the
// simulation has, that isn't Unity's own (emitted_entity asks it of an active one)
static bool physics2d_entity(const node *n)
{
    if (!physics_components[0].name || physics_unity_only(n)) return false;
    return physics2d_rigidbody(n) || physics2d_shaped(n);
}

// Whether the object's Rigidbody2D is the simulation's, a Box2D.Body on its entity: what a simulated class's
// GetComponent<Rigidbody2D>() reads (Lowerer.Unity.Physics2D.cs), so the class's need of a Box2D.Body is had
static bool physics2d_has_body(const node *n)
{
    return physics2d_entity(n) && physics2d_rigidbody(n);
}

// The CompositeCollider2D the colliders of `n` merge into where their Composite Operation names one (Used By Composite
// before 6000): the one beside the Rigidbody2D on `n` or the nearest above it, as Unity merges them; NULL for none
static const owned *physics2d_composite_of(const node *n)
{
    for (const node *at = n; at; at = at->parent) {
        if (physics_owned(at, PHYSICS_UNITYS_BODY) || physics_owned(at, PHYSICS_RIGIDBODY_2D))
            return physics_owned(at, PHYSICS_COMPOSITE_2D);
    }
    return NULL;
}

// Whether a collider of `n`'s is merged into a CompositeCollider2D, whose shapes it is (physics2d_carried has the
// composite's, as the editor exported them): it has none of its own, in the simulation as in Unity
static bool physics2d_merged(const node *n, const owned *o)
{
    if (physics_number(o, "m_CompositeOperation", 0) == 0 && physics_number(o, "m_UsedByComposite", 0) == 0) return false;
    return physics2d_composite_of(n) != NULL;
}

// The editor's export of the shapes of `n`'s TilemapCollider2D or CompositeCollider2D `o` (unity_meshes.inc,
// shapes2d_export_of), as they are in the file being baked, a scene or a prefab: an instance of a prefab may have other
// tiles than the prefab, or another Grid, so it has an export of its own, by its ID in that file. Each file it's
// instanced in added one (add_instance_ids), the file being baked the last
static const mesh_export *physics2d_export(const node *n, const owned *o)
{
    for (int i = n->id_count - 1; i >= 0; i--) {
        if (n->ids[i].what == 3 && n->ids[i].component == o->component) return shapes2d_export_of(n, &n->ids[i], false);
    }
    return NULL;
}

// ---------------------------------------------------------------------------
// Where a collider is on its body

// A body's frame as Box2D's body has it: its object's x and y in its file's world, and the angle the package's
// StartAtTransform gives it, twice that of its turn's z and w (an object turned about z alone has its turn; one
// turned about x or y too, what the package makes of that, which its shapes are then placed against)
typedef struct physics2d_frame {
    double p[2], angle, c, s;
} physics2d_frame;

static physics2d_frame physics2d_frame_of(const node *body)
{
    const physics_frame f = physics_frame_of(body);
    physics2d_frame b;
    b.p[0] = f.p[0];
    b.p[1] = f.p[1];
    const double sign = f.turn[3] < 0 ? -1 : 1; // The same turn, the short way, as the package's
    b.angle = 2 * atan2(f.turn[2] * sign, f.turn[3] * sign);
    b.c = cos(b.angle);
    b.s = sin(b.angle);
    if (f.turn[0] == 0 && f.turn[1] == 0 && f.turn[2] == 0) b.angle = 0, b.c = 1, b.s = 0;
    return b;
}

// A collider's object on its body: `m` takes a point of the object's own x and y into the body's frame (its whole
// 2D placement, scale, turn and shear, then the body's turn back), and `d` is where its origin is there
typedef struct physics2d_place {
    double m[2][2], d[2];
} physics2d_place;

static physics2d_place physics2d_place_on(const node *n, const physics2d_frame *b)
{
    const physics_frame f = physics_frame_of(n);
    physics2d_place at;
    for (int j = 0; j < 2; j++) {
        at.m[0][j] = b->c * f.m[0][j] + b->s * f.m[1][j];
        at.m[1][j] = -b->s * f.m[0][j] + b->c * f.m[1][j];
    }
    const double dx = f.p[0] - b->p[0], dy = f.p[1] - b->p[1];
    at.d[0] = b->c * dx + b->s * dy;
    at.d[1] = -b->s * dx + b->c * dy;
    return at;
}

static void physics2d_point(const physics2d_place *at, const double x, const double y, double out[2])
{
    out[0] = at->m[0][0] * x + at->m[0][1] * y + at->d[0];
    out[1] = at->m[1][0] * x + at->m[1][1] * y + at->d[1];
}

#define PHYSICS2D_CORNERS 8 // The most a Box2D polygon has (B2_MAX_POLYGON_VERTICES)

// A shape as the package has it, and what it weighs
typedef struct physics2d_shape {
    physics2d_form form;
    double size[2], offset[2];               // A Box's size and center, a Circle's center
    double radius;                           // A Circle's and a Capsule's, a Polygon's rounding (a box's Edge Radius)
    double a[2], b[2];                       // A Capsule's and a Segment's ends
    double points[PHYSICS2D_CORNERS][2];     // A Polygon's corners
    int count;                               // ...how many
    double unity_area, area;                 // Its area as Unity's 2D physics weighs it, and as Box2D does
    double moments[6];                       // Pieces': that area, and how much of it x, y, xx, xy and yy are
    double density;                          // Unity's (Density, which Unity weighs by where Auto Mass is on)
    bool sensor;
    bool light; // Weighs nothing where the body has a solid collider: a trigger, or one that's off
} physics2d_shape;

// Coordinates as the shape's floats have them, rounding's dust below the last bits of the largest of them none
static void physics2d_tidy(double *v, const int count)
{
    double largest = 0;
    for (int i = 0; i < count; i++) largest = fmax(largest, fabs(v[i]));
    for (int i = 0; i < count; i++) v[i] = fabs(v[i]) <= 5e-7 * largest ? 0 : physics_clean((float)v[i]);
}

// The corners Box2D weighs a polygon by (b2ComputePolygonMass), counterclockwise into `v`: with a rounding, pushed out
// along the halfway of their sides' normals by 1.412 times it, which is near the rounded shape's own
static void physics2d_polygon_weighed(double points[][2], const int count, const double radius, double v[8][2])
{
    double signed_area = 0;
    for (int i = 0; i < count; i++) {
        const double *p = points[i], *q = points[(i + 1) % count];
        signed_area += p[0] * q[1] - p[1] * q[0];
    }
    for (int i = 0; i < count; i++) { // Counterclockwise, as Box2D's hull has them
        const int from = signed_area < 0 ? count - 1 - i : i;
        v[i][0] = points[from][0];
        v[i][1] = points[from][1];
    }
    if (radius > 0) {
        double normals[8][2], pushed[8][2];
        for (int i = 0; i < count; i++) {
            const double ex = v[(i + 1) % count][0] - v[i][0], ey = v[(i + 1) % count][1] - v[i][1];
            const double length = hypot(ex, ey);
            normals[i][0] = length > 0 ? ey / length : 0;
            normals[i][1] = length > 0 ? -ex / length : 0;
        }
        for (int i = 0; i < count; i++) {
            const int j = i == 0 ? count - 1 : i - 1;
            const double mx = normals[j][0] + normals[i][0], my = normals[j][1] + normals[i][1];
            const double length = hypot(mx, my);
            pushed[i][0] = v[i][0] + (length > 0 ? 1.412 * radius * mx / length : 0);
            pushed[i][1] = v[i][1] + (length > 0 ? 1.412 * radius * my / length : 0);
        }
        memcpy(v, pushed, sizeof pushed);
    }
}

// ...and the area it weighs it by
static double physics2d_polygon_area(double points[][2], const int count, const double radius)
{
    double v[8][2];
    physics2d_polygon_weighed(points, count, radius, v);
    double area = 0;
    for (int i = 0; i < count; i++) {
        const double *p = v[i], *q = v[(i + 1) % count];
        area += p[0] * q[1] - p[1] * q[0];
    }
    return fabs(area) / 2;
}

#define TILING "m_SpriteTilingProperty."

// How the sprite is drawn that a collider's Auto Tiling follows
typedef struct physics2d_drawn {
    int mode; // Simple, Sliced or Tiled; Simple with Auto Tiling off
    bool adaptive; // Its tiles are stretched a little, so that the last one fits
    double size[2];
} physics2d_drawn;

// Whether an object has a collider with Auto Tiling on
static bool physics2d_follows_sprite(const node *n)
{
    for (int i = 0; i < n->owned_count; i++) {
        const int kind = physics_kind_named(n->owned[i].component);
        if ((kind == PHYSICS_BOX_2D || kind == PHYSICS_POLYGON_2D) && physics_number(&n->owned[i], "m_AutoTiling", 0) != 0) return true;
    }
    return false;
}

// What of an object's SpriteRenderer that is. In a scene, which has the most of them, only where a collider follows it: no
// file has an instance of its objects, to turn Auto Tiling on there
static void physics2d_sprite_read(expansion *x, const yaml_document *d)
{
    char unused[33];
    node *n = node_of(x, yaml_reference(yaml_get(d->body, "m_GameObject"), unused));
    if (!n || (ends_with(x->file->local, ".unity") && !physics2d_follows_sprite(n))) return;
    const int slot = owned_slot(n, &unitys_sprite);
    owned *o = &n->owned[slot];
    o->removed = false;
    flatten(o, "m_Sprite.fileID", yaml_get(yaml_get(d->body, "m_Sprite"), "fileID"));
    static const char *const keys[] = {"m_DrawMode", "m_Size", "m_SpriteTileMode"};
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) flatten(o, keys[i], yaml_get(d->body, keys[i]));
    set_flat(o, PHYSICS_TILED, x->file->guid);
    add_id_indexed(x, n, x->file->guid, d->file_id, 4, &unitys_sprite);
}

// ...and an instance's change `m` of that
static void physics2d_sprite_modified(owned *o, const yaml_node *m, const char *file)
{
    const char *path = yaml_text(m, "propertyPath", "");
    if (strcmp(path, "m_Sprite") == 0 || physics2d_tiles(o, path))
        physics_modified(o, path, yaml_text(m, "value", ""), yaml_get(m, "objectReference"), file);
}

// ...as Unity has it: the renderer's, on or off. The collider's own document has a copy, which Unity saves only with a change
// of the collider, so that of a prefab's instance whose renderer alone was changed is still the prefab's. With no renderer, or
// one with no sprite, Unity goes by the copy too
static physics2d_drawn physics2d_drawn_as(const node *n, const owned *o)
{
    physics2d_drawn as = {0};
    if (physics_number(o, "m_AutoTiling", 0) == 0) return as;
    const owned *sprite = purr_extra_owned(n, &unitys_sprite);
    if (physics_number(sprite, "m_Sprite.fileID", 0) == 0) sprite = NULL;
    as.mode = (int)physics_number(sprite, "m_DrawMode", physics_number(o, TILING "drawMode", 0));
    as.adaptive = physics_number(sprite, "m_SpriteTileMode", physics_number(o, TILING "adaptiveTiling", 0)) != 0;
    as.size[0] = physics_number(sprite, "m_Size.x", physics_number(o, TILING "newSize.x", 0));
    as.size[1] = physics_number(sprite, "m_Size.y", physics_number(o, TILING "newSize.y", 0));
    return as;
}

// A BoxCollider2D's Size and Offset. With Auto Tiling on they're over the sprite drawn once, and Unity's box is where its
// renderer draws that, Sliced or Tiled at its Size: the sprite's borders stay as they are and what's between them is
// stretched, or tiled, the last tile cut where the sprite ends. Whether Unity's is this one box: where it covers only part of
// a Tiled sprite, Unity has a box for each tile and gaps between them
static bool physics2d_box(const node *n, const owned *o, double size[2], double offset[2])
{
    static const char *const names[2][6] = {
        {"m_Size.x", "m_Offset.x", TILING "pivot.x", TILING "oldSize.x", TILING "border.x", TILING "border.z"},
        {"m_Size.y", "m_Offset.y", TILING "pivot.y", TILING "oldSize.y", TILING "border.y", TILING "border.w"},
    };
    const physics2d_drawn as = physics2d_drawn_as(n, o);
    const int mode = as.mode;
    const bool adaptive = as.adaptive;
    bool one = true;
    for (int i = 0; i < 2; i++) {
        size[i] = fabs(physics_number(o, names[i][0], 1));
        offset[i] = physics_number(o, names[i][1], 0);
        const double pivot = physics_number(o, names[i][2], 0), whole = physics_number(o, names[i][3], 0);
        const double sized = as.size[i], drawn = fabs(sized); // (one below zero is drawn mirrored)
        const double low = physics_number(o, names[i][4], 0), high = physics_number(o, names[i][5], 0);
        if (mode == 0 || !(whole > 0) || !(drawn > 0)) continue;
        double from = offset[i] - size[i] / 2 + pivot * whole, to = from + size[i]; // From the sprite's low end
        if (low == 0 && high == 0) from = fmax(from, 0), to = fmin(to, whole);      // Unity cuts off what's past one with no borders
        // What's between the borders, once (none where they fill the sprite, whatever rounding makes of that) and as it's drawn
        const double tile = fmax(whole - low - high, 0), room = drawn - low - high;
        if (room < 0) { // Nothing of it, and the borders squeezed
            one = one && fmax(from, 0) + fmax(whole - to, 0) <= 0.1 * whole;
            from = fmin(from, low) * drawn / (low + high), to = drawn - fmin(whole - to, high) * drawn / (low + high);
        } else {
            const bool stretched = mode == 1 || (adaptive && room < tile);
            const double gap = fmax(from - low, 0) + fmax(whole - high - to, 0); // (nothing falls into a narrow one)
            one = one && !(mode == 2 && gap > 0.1 * fmin(tile, 1) && room > tile * (1 + 1e-5));
            // The last tile, or the one before it where that is cut before its box begins
            double last = tile > 0 ? (ceil(room / tile - 1e-5) - 1) * tile : 0;
            if (last > 0 && last + fmax(from - low, 0) > room - 1e-5) last -= tile;
            double *const ends[2] = {&from, &to};
            for (int j = 0; j < 2; j++) {
                double *const x = ends[j];
                if (*x >= whole - high) *x += drawn - whole;
                else if (*x > low && stretched) *x = low + (*x - low) * room / tile;
                else if (*x > low && j == 1) *x = adaptive ? *x + drawn - whole : fmin(*x + last, low + room);
            }
        }
        if (!(from < to)) { // Beside the sprite, where Unity's has no shape
            one = false;
            continue;
        }
        size[i] = to - from;
        offset[i] = copysign(1, sized) * ((from + to) / 2 - pivot * drawn);
    }
    return one;
}

// Whether a collider's Auto Tiling makes another shape of it: its sprite is drawn at another size than its own
static bool physics2d_tiled(const node *n, const owned *o)
{
    const physics2d_drawn as = physics2d_drawn_as(n, o);
    return as.mode != 0 && (fabs(as.size[0] - physics_number(o, TILING "oldSize.x", 0)) > 1e-5
                            || fabs(as.size[1] - physics_number(o, TILING "oldSize.y", 0)) > 1e-5);
}

// Whether an instance's change of `path`, of a collider or of a SpriteRenderer, is of what Auto Tiling makes the shape of
static bool physics2d_tiles(const owned *o, const char *path)
{
    if (o->component == &unitys_sprite) {
        return strcmp(path, "m_DrawMode") == 0 || strcmp(path, "m_SpriteTileMode") == 0 || strncmp(path, "m_Size.", 7) == 0;
    }
    const int kind = physics_kind_named(o->component);
    if (kind != PHYSICS_BOX_2D && kind != PHYSICS_POLYGON_2D) return false;
    if (strncmp(path, TILING, sizeof TILING - 1) == 0 || strcmp(path, "m_AutoTiling") == 0) return true;
    return kind == PHYSICS_BOX_2D && (strncmp(path, "m_Size.", 7) == 0 || strncmp(path, "m_Offset.", 9) == 0);
}

#undef TILING

// A 2D collider `o` of `n`'s (of `kind`) as a Box2D shape on the body whose frame is `b`
static bool physics2d_goes(const node *n);
static bool physics2d_sizes(const node *n);

static physics2d_shape physics2d_shape_of(const node *n, const owned *o, const physics_kind kind, const physics2d_frame *b)
{
    physics2d_shape sh;
    memset(&sh, 0, sizeof sh);
    const double pi = 3.14159265358979323846;
    const physics2d_place at = physics2d_place_on(n, b);
    double offset[3], center[2], size[2];
    if (kind == PHYSICS_BOX_2D) physics2d_box(n, o, size, offset);
    else read_vector(o, "m_Offset", 2, offset);
    physics2d_point(&at, offset[0], offset[1], center);
    sh.sensor = physics_number(o, "m_IsTrigger", 0) != 0;
    sh.density = physics_number(o, "m_Density", 1);
    if (kind == PHYSICS_CIRCLE_2D) {
        const physics_frame f = physics_frame_of(n);
        double s[3];
        physics_lossy(n, &f, s);
        sh.form = PHYSICS2D_CIRCLE;
        sh.radius = fabs(physics_number(o, "m_Radius", 0.5)) * fmax(fabs(s[0]), fabs(s[1]));
        memcpy(sh.offset, center, sizeof center);
        physics2d_tidy(sh.offset, 2);
        sh.unity_area = sh.area = pi * sh.radius * sh.radius;
    } else if (kind == PHYSICS_BOX_2D) {
        const double w = size[0], h = size[1];
        const double edge = fabs(physics_number(o, "m_EdgeRadius", 0));
        double largest = 0;
        for (int i = 0; i < 2; i++) {
            for (int j = 0; j < 2; j++) largest = fmax(largest, fabs(at.m[i][j]));
        }
        // (one code may turn on its body, or size, itself or its object, is a polygon from the start: unity_moved.inc)
        const bool square = fabs(at.m[0][1]) <= 1e-7 * largest && fabs(at.m[1][0]) <= 1e-7 * largest && !physics2d_goes(n) && !physics2d_codes(n, kind);
        sh.unity_area = w * h * fabs(at.m[0][0] * at.m[1][1] - at.m[0][1] * at.m[1][0]); // Unity's leaves out the rounding
        if (square && edge == 0) {
            sh.form = PHYSICS2D_BOX;
            // To its floats: a turn there and back isn't a scale
            sh.size[0] = (float)(w * fabs(at.m[0][0]));
            sh.size[1] = (float)(h * fabs(at.m[1][1]));
            memcpy(sh.offset, center, sizeof center);
            physics2d_tidy(sh.offset, 2);
            sh.area = w * h * fabs(at.m[0][0] * at.m[1][1]);
        } else {
            // Its corners where Unity's are, in GetShapes' order; rounded by its Edge Radius, which no scale changes
            static const double corners[4][2] = {{1, -1}, {1, 1}, {-1, 1}, {-1, -1}};
            sh.form = PHYSICS2D_POLYGON;
            sh.count = 4;
            for (int i = 0; i < 4; i++) {
                physics2d_point(&at, offset[0] + corners[i][0] * w / 2, offset[1] + corners[i][1] * h / 2, sh.points[i]);
            }
            physics2d_tidy(&sh.points[0][0], 8);
            sh.radius = edge;
            sh.area = edge > 0 ? physics2d_polygon_area(sh.points, 4, edge) : sh.unity_area;
        }
    } else {
        // Its size by the length each of its object's axes has on the body, along the one it stands along (Direction:
        // 0 Vertical, its y; 1 Horizontal, its x)
        const double x_axis = hypot(at.m[0][0], at.m[1][0]), y_axis = hypot(at.m[0][1], at.m[1][1]);
        const double w = fabs(physics_number(o, "m_Size.x", 0.5)) * x_axis, h = fabs(physics_number(o, "m_Size.y", 1)) * y_axis;
        const bool horizontal = physics_number(o, "m_Direction", 0) == 1;
        const double across = horizontal ? h : w, along = horizontal ? w : h;
        sh.radius = across / 2;
        double half = along / 2 - sh.radius;
        const bool stays = physics2d_sizes(n) || physics2d_codes(n, kind); // (sized again later, it's a capsule from the start, of no length till a scale makes it longer)
        if (stays && !(half > 1e-6 * along)) half = 0;
        if (!stays && !(half > 1e-6 * along)) {
            sh.form = PHYSICS2D_CIRCLE; // As Unity makes one no longer than it's wide
            memcpy(sh.offset, center, sizeof center);
            physics2d_tidy(sh.offset, 2);
            sh.unity_area = sh.area = pi * sh.radius * sh.radius;
        } else {
            const double length = horizontal ? x_axis : y_axis;
            const double dx = length > 0 ? (horizontal ? at.m[0][0] : at.m[0][1]) / length : 0;
            const double dy = length > 0 ? (horizontal ? at.m[1][0] : at.m[1][1]) / length : 0;
            sh.form = PHYSICS2D_CAPSULE;
            double ends[4] = {center[0] - dx * half, center[1] - dy * half, center[0] + dx * half, center[1] + dy * half};
            physics2d_tidy(ends, 4);
            sh.a[0] = ends[0], sh.a[1] = ends[1], sh.b[0] = ends[2], sh.b[1] = ends[3];
            sh.unity_area = sh.area = pi * sh.radius * sh.radius + 2 * sh.radius * 2 * half;
        }
    }
    return sh;
}

// ---------------------------------------------------------------------------
// A PolygonCollider2D cut into Box2D's convex polygons
//
// Its paths, placed on the body, are filled as Unity fills them: a path inside an odd number of the others is a hole.
// Each hole is joined to the path around it by a cut there and back, from its rightmost point to a point of that path
// it sees; each path is then cut into triangles by its ears, and the triangles joined again, two that share a side
// where they make a convex piece of at most eight corners (Hertel and Mehlhorn's), as Unity's own pieces are (Eberly,
// "Triangulation by Ear Clipping", 2002, for the cut and the ears). The pieces aren't Unity's own, which its
// GetShapes says: they fill what Unity's fill.

#define PHYSICS2D_HELD 16   // The points a piece holds as it's put together, those along its sides among them
#define PHYSICS2D_THIN 0.01 // A piece no wider than this Box2D's hull makes nothing of (twice its linear slop)
#define PHYSICS2D_SHORT 0.005 // ...and a segment no longer than this (its linear slop)

typedef struct physics2d_points {
    double (*p)[2];
    int count, capacity;
} physics2d_points;

static void physics2d_add(physics2d_points *list, const double p[2])
{
    grow((void **)&list->p, &list->capacity, list->count, sizeof *list->p);
    list->p[list->count][0] = p[0];
    list->p[list->count][1] = p[1];
    list->count++;
}

typedef struct physics2d_piece {
    double p[PHYSICS2D_HELD][2];
    int count;
} physics2d_piece;

typedef struct physics2d_pieces {
    physics2d_piece *items;
    int count, capacity;
} physics2d_pieces;

// How the cut went: whole, or a path crossed itself (or another) where no ear was left, the rest of it left out
typedef enum physics2d_cut { PHYSICS2D_WHOLE, PHYSICS2D_CROSSED } physics2d_cut;

static double physics2d_cross(const double o[2], const double a[2], const double b[2])
{
    return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
}

static bool physics2d_same(const double a[2], const double b[2])
{
    return a[0] == b[0] && a[1] == b[1];
}

// How far `at` is from the line from `prev` to `next`, on its left above 0; 0 where the two are one point
static double physics2d_off(const double prev[2], const double at[2], const double next[2])
{
    const double length = hypot(next[0] - prev[0], next[1] - prev[1]);
    return length > 0 ? physics2d_cross(prev, at, next) / length : 0;
}

static double physics2d_signed_area(const double (*p)[2], const int count)
{
    double area = 0;
    for (int i = 0; i < count; i++) {
        const double *a = p[i], *b = p[(i + 1) % count];
        area += a[0] * b[1] - a[1] * b[0];
    }
    return area / 2;
}

static void physics2d_reverse(double (*p)[2], const int count)
{
    for (int i = 0, j = count - 1; i < j; i++, j--) {
        const double x = p[i][0], y = p[i][1];
        p[i][0] = p[j][0], p[i][1] = p[j][1];
        p[j][0] = x, p[j][1] = y;
    }
}

// A path with its repeated points and those on a straight line between their neighbours taken out (none within `tol`
// of the one before it or of that line), which cut nothing and fill nothing
static void physics2d_straighten(physics2d_points *path, const double tol)
{
    for (bool changed = true; changed && path->count >= 3;) {
        changed = false;
        for (int i = 0; i < path->count && path->count >= 3; i++) {
            const int n = path->count;
            const double *prev = path->p[(i + n - 1) % n], *at = path->p[i], *next = path->p[(i + 1) % n];
            if (hypot(at[0] - prev[0], at[1] - prev[1]) > tol && fabs(physics2d_off(prev, at, next)) > tol
                && hypot(next[0] - prev[0], next[1] - prev[1]) > tol)
                continue;
            memmove(&path->p[i], &path->p[i + 1], sizeof *path->p * (size_t)(n - i - 1));
            path->count--;
            changed = true;
        }
    }
    if (path->count < 3) path->count = 0;
}

// Whether the sides from `a` to `b` and from `c` to `d` cross, each through the other (not where they meet at an end)
static bool physics2d_crosses(const double a[2], const double b[2], const double c[2], const double d[2])
{
    const double d1 = physics2d_cross(c, d, a), d2 = physics2d_cross(c, d, b);
    const double d3 = physics2d_cross(a, b, c), d4 = physics2d_cross(a, b, d);
    return ((d1 > 0 && d2 < 0) || (d1 < 0 && d2 > 0)) && ((d3 > 0 && d4 < 0) || (d3 < 0 && d4 > 0));
}

// Whether a side of a path crosses a side of it or of another
static bool physics2d_crossed(const physics2d_points *paths, const int count)
{
    for (int i = 0; i < count; i++) {
        for (int e = 0; e < paths[i].count; e++) {
            const double *a = paths[i].p[e], *b = paths[i].p[(e + 1) % paths[i].count];
            for (int j = i; j < count; j++) {
                for (int f = i == j ? e + 1 : 0; f < paths[j].count; f++) {
                    if (physics2d_crosses(a, b, paths[j].p[f], paths[j].p[(f + 1) % paths[j].count])) return true;
                }
            }
        }
    }
    return false;
}

// Whether `q` is inside the path (even-odd)
static bool physics2d_inside(const double q[2], const physics2d_points *path)
{
    bool in = false;
    for (int i = 0, j = path->count - 1; i < path->count; j = i++) {
        const double *a = path->p[i], *b = path->p[j];
        if ((a[1] > q[1]) != (b[1] > q[1]) && q[0] < (b[0] - a[0]) * (q[1] - a[1]) / (b[1] - a[1]) + a[0]) in = !in;
    }
    return in;
}

// Whether the path `inner` is inside `outer`: most of its points are
static bool physics2d_within(const physics2d_points *inner, const physics2d_points *outer)
{
    int in = 0;
    for (int i = 0; i < inner->count; i++) in += physics2d_inside(inner->p[i], outer);
    return 2 * in > inner->count;
}

// Whether the line from the outline's point `k` to `m` starts inside the outline (counterclockwise): between the
// sides that meet at the point, on their inner side
static bool physics2d_sees(const physics2d_points *o, const int k, const double m[2])
{
    const int n = o->count;
    const double *prev = o->p[(k + n - 1) % n], *at = o->p[k], *next = o->p[(k + 1) % n];
    if (physics2d_cross(prev, at, next) >= 0) return physics2d_cross(at, next, m) >= 0 && physics2d_cross(prev, at, m) >= 0;
    return physics2d_cross(at, next, m) >= 0 || physics2d_cross(prev, at, m) >= 0;
}

// The hole `h` (clockwise) joined to the outline `o` (counterclockwise, the holes joined to it before among it) by a
// cut there and back from its rightmost point M to a point P of the outline that M sees: the nearest the ray from M
// along x meets, or of the outline's points that turn inward inside the triangle M, where it meets, and that point,
// the one nearest the ray's way
static void physics2d_bridge(physics2d_points *o, const physics2d_points *h)
{
    int m = 0;
    for (int i = 1; i < h->count; i++) {
        if (h->p[i][0] > h->p[m][0] || (h->p[i][0] == h->p[m][0] && h->p[i][1] < h->p[m][1])) m = i;
    }
    const double *M = h->p[m];
    int k = -1;
    double nearest = INFINITY, met[2] = {0, 0};
    for (int i = 0; i < o->count; i++) {
        const double *a = o->p[i], *b = o->p[(i + 1) % o->count];
        if ((a[1] > M[1]) == (b[1] > M[1])) continue;
        const double x = a[0] + (M[1] - a[1]) * (b[0] - a[0]) / (b[1] - a[1]);
        if (x < M[0] || x >= nearest) continue;
        nearest = x;
        met[0] = x, met[1] = M[1];
        k = a[1] == M[1] ? i : b[1] == M[1] ? (i + 1) % o->count : a[0] > b[0] ? i : (i + 1) % o->count;
    }
    if (k < 0) return; // Nothing around it: it isn't a hole of this outline
    if (!physics2d_same(o->p[k], met)) {
        // A point of the outline that turns inward in the triangle hides P from M: the one nearest the ray's way
        const double *P = o->p[k];
        const bool up = physics2d_cross(M, met, P) > 0;
        double best = -2, best_distance = INFINITY;
        int seen = k;
        for (int i = 0; i < o->count; i++) {
            const double *r = o->p[i];
            if (i == k || physics2d_same(r, P)) continue;
            const int n = o->count;
            if (physics2d_cross(o->p[(i + n - 1) % n], r, o->p[(i + 1) % n]) >= 0) continue; // Turns outward
            const double s1 = physics2d_cross(M, met, r), s2 = physics2d_cross(met, P, r), s3 = physics2d_cross(P, M, r);
            const bool in = up ? s1 >= 0 && s2 >= 0 && s3 >= 0 : s1 <= 0 && s2 <= 0 && s3 <= 0;
            if (!in) continue;
            const double distance = hypot(r[0] - M[0], r[1] - M[1]);
            if (distance == 0) continue;
            const double along = (r[0] - M[0]) / distance;
            if (along > best || (along == best && distance < best_distance)) best = along, best_distance = distance, seen = i;
        }
        k = seen;
    }
    // Of the outline's points where P is (a cut before made two of it), the one M is seen from
    for (int i = 0; i < o->count; i++) {
        if (physics2d_same(o->p[i], o->p[k]) && physics2d_sees(o, i, M)) {
            k = i;
            break;
        }
    }
    physics2d_points joined = {0};
    for (int i = 0; i <= k; i++) physics2d_add(&joined, o->p[i]);
    for (int i = 0; i <= h->count; i++) physics2d_add(&joined, h->p[(m + i) % h->count]);
    for (int i = k; i < o->count; i++) physics2d_add(&joined, o->p[i]);
    free(o->p);
    *o = joined;
}

// The outline (counterclockwise) cut into triangles by its ears, onto `pieces`: crossed where none is left before the
// last, the rest left out
static physics2d_cut physics2d_ears(const physics2d_points *o, physics2d_pieces *pieces)
{
    int n = o->count;
    int *at = malloc(sizeof *at * (size_t)(n > 0 ? n : 1));
    if (!at) abort();
    for (int i = 0; i < n; i++) at[i] = i;
    physics2d_cut cut = PHYSICS2D_WHOLE;
    for (int i = 0, tried = 0; n >= 3;) {
        const double *a = o->p[at[(i + n - 1) % n]], *b = o->p[at[i]], *c = o->p[at[(i + 1) % n]];
        bool ear = physics2d_cross(a, b, c) > 0;
        for (int j = 0; ear && j < n && n > 3; j++) {
            const double *r = o->p[at[j]];
            if (physics2d_same(r, a) || physics2d_same(r, b) || physics2d_same(r, c)) continue;
            ear = !(physics2d_cross(a, b, r) >= 0 && physics2d_cross(b, c, r) >= 0 && physics2d_cross(c, a, r) >= 0);
        }
        if (ear) {
            grow((void **)&pieces->items, &pieces->capacity, pieces->count, sizeof *pieces->items);
            physics2d_piece *t = &pieces->items[pieces->count++];
            t->count = 3;
            memcpy(t->p[0], a, sizeof t->p[0]);
            memcpy(t->p[1], b, sizeof t->p[1]);
            memcpy(t->p[2], c, sizeof t->p[2]);
            if (n == 3) break;
        } else if (n == 3) {
            break; // The last three, no triangle: nothing
        } else if (++tried < n) {
            i = (i + 1) % n;
            continue;
        } else {
            cut = PHYSICS2D_CROSSED; // A lap and no ear: the point is left out, and what it held
        }
        memmove(&at[i], &at[i + 1], sizeof *at * (size_t)(n - i - 1));
        n--;
        if (i >= n) i = 0;
        tried = 0;
    }
    free(at);
    return cut;
}

// How many of a piece's points are corners (none within `tol` of the line between its neighbours), -1 where one turns
// inward
static int physics2d_corners(const physics2d_piece *piece, const double tol)
{
    int corners = 0;
    for (int i = 0; i < piece->count; i++) {
        const int n = piece->count;
        const double off = physics2d_off(piece->p[(i + n - 1) % n], piece->p[i], piece->p[(i + 1) % n]);
        if (off < -tol) return -1;
        corners += off > tol;
    }
    return corners;
}

// Two pieces that share a side as one, into `out`: whether they share one
static bool physics2d_join(const physics2d_piece *a, const physics2d_piece *b, physics2d_piece *out)
{
    for (int i = 0; i < a->count; i++) {
        const double *p = a->p[i], *q = a->p[(i + 1) % a->count];
        for (int j = 0; j < b->count; j++) {
            if (!physics2d_same(b->p[j], q) || !physics2d_same(b->p[(j + 1) % b->count], p)) continue;
            if (a->count + b->count - 2 > PHYSICS2D_HELD) return false;
            out->count = 0;
            for (int s = 1; s <= a->count; s++) memcpy(out->p[out->count++], a->p[(i + s) % a->count], sizeof out->p[0]);
            for (int s = 2; s < b->count; s++) memcpy(out->p[out->count++], b->p[(j + s) % b->count], sizeof out->p[0]);
            return true;
        }
    }
    return false;
}

// The triangles joined, each two that share a side where they make a convex piece of at most eight corners, until no
// two do
static void physics2d_join_all(physics2d_pieces *all, const double tol)
{
    for (bool joined = true; joined;) {
        joined = false;
        for (int i = 0; i < all->count; i++) {
            for (int j = i + 1; j < all->count; j++) {
                physics2d_piece one;
                if (!physics2d_join(&all->items[i], &all->items[j], &one)) continue;
                const int corners = physics2d_corners(&one, tol);
                if (corners < 3 || corners > PHYSICS2D_CORNERS) continue;
                all->items[i] = one;
                memmove(&all->items[j], &all->items[j + 1], sizeof *all->items * (size_t)(all->count - j - 1));
                all->count--;
                joined = true;
                j = i; // The piece grown, again from the one after it
            }
        }
    }
}

// Whether Box2D's hull makes nothing of a piece (b2ComputeHull): every point of it within PHYSICS2D_THIN of the line
// through the point farthest from their middle and the point farthest from that one
static bool physics2d_thin(const physics2d_piece *piece)
{
    double c[2] = {0, 0};
    for (int i = 0; i < piece->count; i++) c[0] += piece->p[i][0] / piece->count, c[1] += piece->p[i][1] / piece->count;
    int f1 = 0, f2 = 0;
    for (int i = 1; i < piece->count; i++) {
        if (hypot(piece->p[i][0] - c[0], piece->p[i][1] - c[1]) > hypot(piece->p[f1][0] - c[0], piece->p[f1][1] - c[1])) f1 = i;
    }
    const double *p1 = piece->p[f1];
    for (int i = 1; i < piece->count; i++) {
        if (hypot(piece->p[i][0] - p1[0], piece->p[i][1] - p1[1]) > hypot(piece->p[f2][0] - p1[0], piece->p[f2][1] - p1[1])) f2 = i;
    }
    for (int i = 0; i < piece->count; i++) {
        if (fabs(physics2d_off(p1, piece->p[i], piece->p[f2])) >= PHYSICS2D_THIN) return false;
    }
    return true;
}

// A PolygonCollider2D `o` of `n`'s as convex pieces on the body whose frame is `b`, into `pieces` (its items freed by
// the caller), each counterclockwise with its corners alone
static physics2d_cut physics2d_cut_polygon(const node *n, const owned *o, const physics2d_frame *b, physics2d_pieces *pieces)
{
    memset(pieces, 0, sizeof *pieces);
    const physics2d_place at = physics2d_place_on(n, b);
    double offset[3];
    read_vector(o, "m_Offset", 2, offset);
    const int count = (int)physics_number(o, "m_Points.m_Paths.Array.size", 0);
    physics2d_points *paths = calloc((size_t)(count > 0 ? count : 1), sizeof *paths);
    if (!paths) abort();
    double low[2] = {INFINITY, INFINITY}, high[2] = {-INFINITY, -INFINITY};
    for (int i = 0; i < count; i++) {
        char path[160];
        snprintf(path, sizeof path, "m_Points.m_Paths.Array.data[%d].Array.size", i);
        const int points = (int)physics_number(o, path, 0);
        for (int j = 0; j < points; j++) {
            double xy[2], placed[2];
            snprintf(path, sizeof path, "m_Points.m_Paths.Array.data[%d].Array.data[%d].x", i, j);
            xy[0] = physics_number(o, path, 0);
            snprintf(path, sizeof path, "m_Points.m_Paths.Array.data[%d].Array.data[%d].y", i, j);
            xy[1] = physics_number(o, path, 0);
            physics2d_point(&at, offset[0] + xy[0], offset[1] + xy[1], placed);
            physics2d_add(&paths[i], placed);
            for (int a = 0; a < 2; a++) low[a] = fmin(low[a], placed[a]), high[a] = fmax(high[a], placed[a]);
        }
    }
    // What's no point apart, where they're this far apart: a millionth of their span
    const double tol = 1e-6 * fmax(hypot(high[0] - low[0], high[1] - low[1]), 1e-6);
    for (int i = 0; i < count; i++) physics2d_straighten(&paths[i], tol);
    physics2d_cut cut = physics2d_crossed(paths, count) ? PHYSICS2D_CROSSED : PHYSICS2D_WHOLE;
    // Each path inside how many others: an odd number a hole, in the one around it inside one fewer
    int *depth = calloc((size_t)(count > 0 ? count : 1), sizeof *depth);
    if (!depth) abort();
    for (int i = 0; i < count; i++) {
        for (int j = 0; j < count; j++) {
            if (i != j && paths[i].count && paths[j].count && physics2d_within(&paths[i], &paths[j])) depth[i]++;
        }
    }
    for (int i = 0; i < count; i++) {
        if (!paths[i].count || depth[i] % 2) continue;
        physics2d_points outline = {0};
        for (int j = 0; j < paths[i].count; j++) physics2d_add(&outline, paths[i].p[j]);
        if (physics2d_signed_area((const double (*)[2])outline.p, outline.count) < 0) physics2d_reverse(outline.p, outline.count);
        // Its holes, the rightmost first
        int *holes = malloc(sizeof *holes * (size_t)count), held = 0;
        if (!holes) abort();
        for (int j = 0; j < count; j++) {
            if (paths[j].count && depth[j] == depth[i] + 1 && physics2d_within(&paths[j], &paths[i])) holes[held++] = j;
        }
        double *rightmost = malloc(sizeof *rightmost * (size_t)(held > 0 ? held : 1));
        if (!rightmost) abort();
        for (int h = 0; h < held; h++) {
            rightmost[h] = -INFINITY;
            for (int j = 0; j < paths[holes[h]].count; j++) rightmost[h] = fmax(rightmost[h], paths[holes[h]].p[j][0]);
        }
        for (int h = 1; h < held; h++) {
            for (int g = h; g > 0 && rightmost[g] > rightmost[g - 1]; g--) {
                const double r = rightmost[g];
                rightmost[g] = rightmost[g - 1], rightmost[g - 1] = r;
                const int x = holes[g];
                holes[g] = holes[g - 1], holes[g - 1] = x;
            }
        }
        for (int h = 0; h < held; h++) {
            physics2d_points hole = {0};
            for (int j = 0; j < paths[holes[h]].count; j++) physics2d_add(&hole, paths[holes[h]].p[j]);
            if (physics2d_signed_area((const double (*)[2])hole.p, hole.count) > 0) physics2d_reverse(hole.p, hole.count);
            physics2d_bridge(&outline, &hole);
            free(hole.p);
        }
        free(rightmost);
        free(holes);
        if (physics2d_ears(&outline, pieces) == PHYSICS2D_CROSSED) cut = PHYSICS2D_CROSSED;
        free(outline.p);
    }
    for (int i = 0; i < count; i++) free(paths[i].p);
    free(paths);
    free(depth);
    physics2d_join_all(pieces, tol);
    // Each piece's corners alone; one Box2D makes nothing of left out
    int kept = 0;
    for (int i = 0; i < pieces->count; i++) {
        physics2d_piece *piece = &pieces->items[i], corners = {.count = 0};
        for (int j = 0; j < piece->count; j++) {
            const int c = piece->count;
            if (physics2d_off(piece->p[(j + c - 1) % c], piece->p[j], piece->p[(j + 1) % c]) > tol) {
                memcpy(corners.p[corners.count++], piece->p[j], sizeof corners.p[0]);
            }
        }
        if (corners.count >= 3 && corners.count <= PHYSICS2D_CORNERS && !physics2d_thin(&corners)) pieces->items[kept++] = corners;
    }
    pieces->count = kept;
    return cut;
}

// ---------------------------------------------------------------------------
// An EdgeCollider2D: a segment between each two of its points, two-sided as Unity's edges are; with an Edge Radius a
// capsule, which weighs nothing (an edge adds nothing to its body's mass in Unity). Box2D's segments have no
// neighbours, which Unity's edges have (its own, and Use Adjacent Start Point's and End Point's): a body sliding
// along one can catch where two meet, as Unity's doesn't.

// The edge's points placed on the body whose frame is `b`, into `points` (its p freed by the caller)
static void physics2d_edge_points(const node *n, const owned *o, const physics2d_frame *b, physics2d_points *points)
{
    memset(points, 0, sizeof *points);
    const physics2d_place at = physics2d_place_on(n, b);
    double offset[3];
    read_vector(o, "m_Offset", 2, offset);
    const int count = (int)physics_number(o, "m_Points.Array.size", 0);
    for (int j = 0; j < count; j++) {
        char path[96];
        double xy[2], placed[2];
        snprintf(path, sizeof path, "m_Points.Array.data[%d].x", j);
        xy[0] = physics_number(o, path, 0);
        snprintf(path, sizeof path, "m_Points.Array.data[%d].y", j);
        xy[1] = physics_number(o, path, 0);
        physics2d_point(&at, offset[0] + xy[0], offset[1] + xy[1], placed);
        physics2d_add(points, placed);
    }
}

// The shape of the segment from `a` to `b` of an edge whose Edge Radius is `radius`
static physics2d_shape physics2d_segment(const owned *o, const double a[2], const double b[2], const double radius)
{
    physics2d_shape sh;
    memset(&sh, 0, sizeof sh);
    double ends[4] = {a[0], a[1], b[0], b[1]};
    physics2d_tidy(ends, 4);
    sh.a[0] = ends[0], sh.a[1] = ends[1], sh.b[0] = ends[2], sh.b[1] = ends[3];
    sh.sensor = physics_number(o, "m_IsTrigger", 0) != 0;
    sh.density = physics_number(o, "m_Density", 1);
    if (radius > 0) {
        sh.form = PHYSICS2D_CAPSULE;
        sh.radius = radius;
        sh.area = 3.14159265358979323846 * radius * radius + 2 * radius * hypot(b[0] - a[0], b[1] - a[1]);
    } else {
        sh.form = PHYSICS2D_SEGMENT;
    }
    return sh; // unity_area 0: it weighs nothing
}

// ---------------------------------------------------------------------------
// Each collider's shapes

// A shape of a collider of an object's the simulation has, as it's written: its kind, its place among those of its
// kind the object has (from 1, the Inspector's order), which of the collider's pieces it is (from 1, 0 for a collider
// of one shape), its shape, and which of the object's colliders in the Inspector's order it is of
typedef struct physics2d_collider {
    const owned *o;
    physics_kind kind;
    int place, piece;
    physics2d_shape shape;
    int collider;
} physics2d_collider;

static void physics2d_collider_add(physics2d_collider **out, int *count, int *capacity, const physics2d_collider c)
{
    grow((void **)out, capacity, *count, sizeof **out);
    (*out)[(*count)++] = c;
}

// The shapes of a tilemap or a composite `o` of `n`'s as the editor exported them (physics2d_export: Unity's own, its
// points in the object's space), the `place`th of its kind, on the body whose frame is `b`, added to `out`: each convex
// polygon a Box2D.Polygon of its corners (rounded by its radius, a composite's Edge Radius), each chain of edges (a
// composite's Outlines) a segment between each two points, or with a radius a capsule, as an EdgeCollider2D's; each the
// object's or a part, as a polygon's pieces are. A line it can't read ends what's read of it
static void physics2d_exported_in(const mesh_export *x, const node *n, const owned *o, const physics_kind k, const int place,
                                  const physics2d_frame *b, physics2d_collider **out, int *count, int *capacity)
{
    if (!x || !x->shapes) return;
    const physics2d_place at = physics2d_place_on(n, b);
    const bool sensor = physics_number(o, "m_IsTrigger", 0) != 0;
    const double density = physics_number(o, "m_Density", 1);
    physics2d_collider *made = NULL;
    int made_count = 0, made_capacity = 0;
    for (const char *line = strchr(x->shapes, '\n'); line && *line;) {
        while (*line == '\n' || *line == '\r') line++;
        const char form = *line;
        if (form != 'p' && form != 'e') break;
        char *end;
        const double radius = fabs(strtod(line + 1, &end));
        const long points = strtol(end, &end, 10);
        if (points < 0 || points > 1000000) break;
        physics2d_points placed = {0};
        bool whole = true;
        for (long j = 0; j < points && whole; j++) {
            const char *from = end;
            const double px = strtod(from, &end), py = strtod(end, &end);
            whole = end != from && isfinite(px) && isfinite(py);
            double p[2];
            physics2d_point(&at, px, py, p);
            if (whole) physics2d_add(&placed, p);
        }
        if (!whole) {
            free(placed.p);
            break;
        }
        line = strchr(end, '\n');
        if (form == 'p' && placed.count >= 3 && placed.count <= PHYSICS2D_CORNERS) {
            if (physics2d_signed_area((const double (*)[2])placed.p, placed.count) < 0) physics2d_reverse(placed.p, placed.count);
            physics2d_shape sh;
            memset(&sh, 0, sizeof sh);
            sh.form = PHYSICS2D_POLYGON;
            sh.count = placed.count;
            memcpy(sh.points, placed.p, sizeof sh.points[0] * (size_t)sh.count);
            sh.unity_area = sh.area = fabs(physics2d_signed_area((const double (*)[2])sh.points, sh.count));
            physics2d_tidy(&sh.points[0][0], 2 * sh.count);
            sh.radius = radius;
            sh.density = density;
            sh.sensor = sensor;
            physics2d_collider_add(&made, &made_count, &made_capacity, (physics2d_collider){o, k, place, 0, sh, 0});
        } else if (form == 'e') {
            for (int j = 0; j + 1 < placed.count; j++) {
                if (!(hypot(placed.p[j + 1][0] - placed.p[j][0], placed.p[j + 1][1] - placed.p[j][1]) > PHYSICS2D_SHORT)) continue;
                physics2d_collider_add(&made, &made_count, &made_capacity,
                                       (physics2d_collider){o, k, place, 0, physics2d_segment(o, placed.p[j], placed.p[j + 1], radius), 0});
            }
        }
        free(placed.p);
    }
    for (int i = 0; i < made_count; i++) {
        made[i].piece = made_count > 1 ? i + 1 : 0;
        physics2d_collider_add(out, count, capacity, made[i]);
    }
    free(made);
}

static physics2d_shape tiles_shape(const node *n, const owned *o, physics_kind kind, const physics2d_frame *b); // (unity_tilemaps.inc)

static void physics2d_exported(const node *n, const owned *o, const physics_kind k, const int place, const physics2d_frame *b,
                               physics2d_collider **out, int *count, int *capacity)
{
    if (tiles_collide(n, o, k)) physics2d_collider_add(out, count, capacity, (physics2d_collider){o, k, place, 0, tiles_shape(n, o, k, b), 0});
    else physics2d_exported_in(physics2d_export(n, o), n, o, k, place, b, out, count, capacity);
}

// Which of the object's colliders each of its `shapes` is of, in the Inspector's order; and whether it weighs nothing
// where a solid one is there, as a trigger does and one that's off
static void physics2d_colliders_numbered(physics2d_collider *shapes, const int count)
{
    for (int i = 0; i < count; i++) {
        shapes[i].shape.light = shapes[i].shape.sensor || (shapes[i].kind != PHYSICS_COMPOSITE_2D && physics_number(shapes[i].o, "m_Enabled", 1) == 0);
        if (i > 0 && shapes[i].o == shapes[i - 1].o) {
            shapes[i].collider = shapes[i - 1].collider;
            continue;
        }
        const double place = physics_number(shapes[i].o, PHYSICS_PLACE, 0);
        for (int j = 0; j < count; j++) {
            if (shapes[j].o == shapes[i].o || (j > 0 && shapes[j].o == shapes[j - 1].o)) continue; // Each collider once
            const double other = physics_number(shapes[j].o, PHYSICS_PLACE, 0);
            shapes[i].collider += other < place || (other == place && j < i);
        }
    }
}

static int physics2d_in_order(const void *a, const void *b)
{
    const physics2d_collider *x = a, *y = b;
    return x->collider != y->collider ? x->collider - y->collider : x->piece - y->piece;
}

// The shapes of the 2D colliders of `n` the simulation has, on the body whose frame is `b`, by kind and each kind's in
// the Inspector's order, or all in it where each is entities of its own (physics2d_apart), each collider's pieces in
// turn, into `out` (freed by the caller): how many
static int physics2d_colliders_of(const node *n, const physics2d_frame *b, physics2d_collider **out)
{
    *out = NULL;
    int count = 0, capacity = 0;
    for (int at = 0; at < PHYSICS2D_KINDS; at++) {
        const physics_kind k = physics2d_kinds[at];
        const owned **all;
        const int of_kind = physics_colliders(n, (physics_kind)k, &all);
        int place = 0;
        for (int i = 0; i < of_kind; i++) {
            if (!physics2d_carried(n, all[i], (physics_kind)k)) continue;
            place++;
            if (k == PHYSICS_TILEMAP_2D || k == PHYSICS_COMPOSITE_2D) {
                physics2d_exported(n, all[i], k, place, b, out, &count, &capacity);
            } else if (k == PHYSICS_POLYGON_2D) {
                physics2d_pieces pieces;
                physics2d_cut_polygon(n, all[i], b, &pieces);
                for (int p = 0; p < pieces.count; p++) {
                    physics2d_shape sh;
                    memset(&sh, 0, sizeof sh);
                    sh.form = PHYSICS2D_POLYGON;
                    sh.count = pieces.items[p].count;
                    memcpy(sh.points, pieces.items[p].p, sizeof sh.points[0] * (size_t)sh.count);
                    sh.unity_area = sh.area = fabs(physics2d_signed_area((const double (*)[2])sh.points, sh.count));
                    physics2d_tidy(&sh.points[0][0], 2 * sh.count);
                    sh.density = physics_number(all[i], "m_Density", 1);
                    sh.sensor = physics_number(all[i], "m_IsTrigger", 0) != 0;
                    physics2d_collider_add(out, &count, &capacity, (physics2d_collider){all[i], (physics_kind)k, place, pieces.count > 1 ? p + 1 : 0, sh, 0});
                }
                free(pieces.items);
            } else if (k == PHYSICS_EDGE_2D) {
                physics2d_points points;
                physics2d_edge_points(n, all[i], b, &points);
                const double radius = fabs(physics_number(all[i], "m_EdgeRadius", 0));
                int segments = 0;
                for (int j = 0; j + 1 < points.count; j++) segments += hypot(points.p[j + 1][0] - points.p[j][0], points.p[j + 1][1] - points.p[j][1]) > PHYSICS2D_SHORT;
                for (int j = 0, piece = 0; j + 1 < points.count; j++) {
                    if (!(hypot(points.p[j + 1][0] - points.p[j][0], points.p[j + 1][1] - points.p[j][1]) > PHYSICS2D_SHORT)) continue;
                    piece++;
                    physics2d_collider_add(out, &count, &capacity, (physics2d_collider){all[i], (physics_kind)k, place, segments > 1 ? piece : 0, physics2d_segment(all[i], points.p[j], points.p[j + 1], radius), 0});
                }
                free(points.p);
            } else {
                physics2d_collider_add(out, &count, &capacity, (physics2d_collider){all[i], (physics_kind)k, place, 0, physics2d_shape_of(n, all[i], (physics_kind)k, b), 0});
            }
        }
        free((void *)all);
    }
    physics2d_colliders_numbered(*out, count);
    if (count > 1 && physics2d_apart(n)) qsort(*out, (size_t)count, sizeof **out, physics2d_in_order);
    return count;
}

// The frame the colliders of `n` are placed in: their body's, or for scenery `n`'s own
static physics2d_frame physics2d_frame_for(const node *n)
{
    const node *body = physics2d_body(n);
    return physics2d_frame_of(body ? body : n);
}

// The object's PlatformEffector2D, where it's on, or code may turn it on: a one-way platform of its object's colliders
// that are Used By Effector (an effector uses its own object's alone)
static const owned *physics2d_effector(const node *n) // ...on or off
{
    const owned *flat = physics_owned(n, PHYSICS_2D);
    return flat && strcmp(get_flat(flat, PHYSICS_TYPE), "PlatformEffector2D") == 0 ? flat : NULL;
}

// Whether code changes or reads the object's effector: its own class's (PHYSICS2D_PLATFORM_NEED), or any of the game's
static bool physics2d_platform_coded(const node *n)
{
    return every_collider.platforms_2d || physics2d_needing(n, PHYSICS2D_PLATFORM_NEED);
}

static const owned *physics2d_platform(const node *n)
{
    const owned *flat = physics2d_effector(n);
    return flat && (physics_number(flat, "m_Enabled", 1) != 0 || physics2d_platform_coded(n)) ? flat : NULL;
}

// The number of an object's effector among its body's, from 1, by which the platform's colliders let a body through as one
// (Box2D.OneWay.group): two effectors on one body are two platforms, as Unity has them
static bool physics2d_effector_counted(const node *at, const node *body, const node *n, int *count)
{
    if (at != body && physics2d_rigidbody(at)) return false;
    if (physics2d_effector(at)) ++*count;
    if (at == n) return true;
    for (int i = 0; i < at->child_count; i++)
        if (physics2d_effector_counted(at->children[i], body, n, count)) return true;
    return false;
}

static int physics2d_effector_number(const node *n)
{
    const node *body = physics2d_body(n);
    int count = 0;
    return body && physics2d_effector_counted(body, body, n, &count) ? count : 1;
}

static bool physics2d_used_by_effector(const owned *collider)
{
    return physics_number(collider, "m_UsedByEffector", 0) != 0;
}

// Whether it's of a collider of several shapes: cut into pieces, or the match's tiles, which are as many as there are now
static bool physics2d_several(const physics2d_collider *c) { return c->piece > 0 || c->shape.form == PHYSICS2D_PIECES; }

// Which of an object's colliders' shapes (`all`) are its entity's own, into `own`: the first of each of Box2D's forms
// (an entity has one shape of each), of those that mix as its first solid one does (Mixing is all its shapes'), and beside a PlatformEffector2D only those as one-way as the first is, Used By
// Effector or not, since the entity's OneWay is all its shapes'. Each other is a part of its own. Where code tells the
// object's colliders apart (physics2d_apart), the first shape of the first of them is the entity's alone; so is the first
// of one of several shapes, whose other pieces are that entity's too (physics2d_piece_put), where it comes first, and one that
// comes later has none of its pieces the entity's. Whether any is a part
static int physics2d_mixed(const node *n, const owned *o);

static bool physics2d_own(const node *n, const physics2d_collider *all, const int count, bool *own)
{
    const bool platform = physics2d_platform(n) != NULL, apart = physics2d_apart(n);
    const bool first = count > 0 && physics2d_used_by_effector(all[0].o), cut = count > 0 && physics2d_several(&all[0]);
    bool had[PHYSICS2D_FORMS] = {false}, parts = false;
    int mixed = -1;
    for (int i = 0; i < count; i++) {
        own[i] = !had[all[i].shape.form] && (!apart || i == 0) && (cut ? i == 0 : !physics2d_several(&all[i])) && (!platform || physics2d_used_by_effector(all[i].o) == first);
        const int as = own[i] ? physics2d_mixed(n, all[i].o) : -1;
        if (mixed < 0) mixed = as;
        else if (as >= 0 && as != mixed) own[i] = false;
        if (own[i]) had[all[i].shape.form] = true;
        else parts = true;
    }
    return parts;
}

// Where a class turns its object's PlatformEffector2D (PHYSICS2D_PLATFORM_NEED, Lowerer.Unity.Physics2D.Platform.cs),
// what leaves nothing for it to change, said as the end of a sentence about the object; NULL where there is a platform: a
// PlatformEffector2D and a collider that is Used By Effector
static const char *physics2d_platform_unturned(const node *n)
{
    if (!physics2d_platform(n))
        return "has no PlatformEffector2D. Add one";
    const physics2d_frame b = physics2d_frame_for(n);
    physics2d_collider *all;
    const int count = physics2d_colliders_of(n, &b, &all);
    bool used = false;
    for (int i = 0; i < count; i++) used = used || physics2d_used_by_effector(all[i].o);
    free(all);
    return used ? NULL : "has no collider with Used By Effector. Turn it on for its collider";
}

// Whether the object has a collider the simulation makes a part of its body of (physics2d_own)
static bool physics2d_more(const node *n)
{
    const physics2d_frame b = physics2d_frame_for(n);
    physics2d_collider *all;
    const int count = physics2d_colliders_of(n, &b, &all);
    bool *own = calloc((size_t)(count > 0 ? count : 1), sizeof *own);
    if (!own) abort();
    const bool more = physics2d_own(n, all, count, own);
    free(own);
    free(all);
    return more;
}

static bool tilemap_entity(const node *n); // Whether it has a Tilemap or a Grid that is the match's (unity_tilemaps.inc)

// Whether an entity is 2D static scenery whose body needs no Transform, as 3D's physics_no_transform says of 3D's: a
// 2D collider alone makes it one, with no Rigidbody2D on it or above it, in a scene, with nothing under it that's an
// entity and no part. Its body is where Unity has it in the scene's world; the GameObject stays where Unity has it.
static bool physics2d_no_transform(const emitter *e, const node *n)
{
    if (!e->scene || n->purr || !physics2d_entity(n) || physics2d_body(n) || physics2d_more(n) || tilemap_entity(n)) return false;
    for (int i = 0; i < n->owned_count; i++) {
        if (!n->owned[i].removed && n->owned[i].component->identity) return false;
    }
    if (scenery_moves(n)) return false;
    node **kids = NULL;
    int count = 0, capacity = 0;
    collect((node *)n, &kids, &count, &capacity);
    free(kids);
    return count == 0;
}

// Whether an entity's Transform is left out: scenery of one of Unity's physics alone, 3D's or 2D's, whose body is
// where Unity has it. One of both keeps its Transform, which places each body.
static bool physics_transformless(const emitter *e, const node *n)
{
    if (animator_owned(n)) return false; // Animated: root motion moves it, and bones' colliders are placed from it
    if (obstacle_entity(n) || link_entity(n)) return false; // Its hole is cut where it is, and its link is there
    if (tilemap_entity(n)) return false; // Code asks where its cells are
    const bool three = physics_entity(n), two = physics2d_entity(n);
    if (three && two) return false;
    return three ? physics_no_transform(e, n) : two && physics2d_no_transform(e, n);
}

// ---------------------------------------------------------------------------
// What a Rigidbody2D weighs

// The weight of a body's colliders as Unity's 2D physics has it (each one's Density times its area): its object's,
// and those under it that have no Rigidbody2D of their own, solid and triggers apart
typedef struct physics2d_weights {
    double solid, triggers;
    int colliders; // How many weigh anything, solid or not
    bool switched; // Whether code may turn one of them off or on, or make it a trigger or solid (physics2d_switchable)
    bool tiles; // Whether one is of tiles, which come and go
} physics2d_weights;

static void physics2d_weigh(const node *n, const node *body, const physics2d_frame *b, physics2d_weights *w)
{
    // (a body saved off weighs what it will once code turns it on)
    if (physics_unity_only(n) || (n != body && (!turned_on(n) || physics2d_rigidbody(n)))) return;
    physics2d_collider *all;
    const int count = physics2d_colliders_of(n, b, &all);
    for (int i = 0; i < count; i++) {
        const physics2d_shape *sh = &all[i].shape;
        *(sh->light ? &w->triggers : &w->solid) += sh->density * sh->unity_area;
        w->tiles |= sh->form == PHYSICS2D_PIECES;
        if (sh->unity_area == 0) continue;
        w->colliders += i == 0 || all[i].o != all[i - 1].o;
        w->switched |= physics2d_switchable(n) || clip_turns_shapes(n);
    }
    free(all);
    for (int i = 0; i < n->child_count; i++) physics2d_weigh(n->children[i], body, b, w);
}

// A Rigidbody2D's Mass, as Unity holds one: from 0.0001 to a million
static double physics2d_mass(const owned *rb)
{
    return fmin(fmax(fabs(physics_number(rb, "m_Mass", 1)), 1e-4), 1e6);
}

// The density a shape of a Rigidbody2D's has for Box2D, which weighs a body by its shapes' densities, to weigh what
// Unity's does: by its colliders' own Densities with Auto Mass on; else its Mass, spread over them by those Densities.
// A trigger adds nothing to it, as Unity's doesn't, but where the body has no solid collider: then its triggers carry
// the Mass (1 with Auto Mass, as Unity's is). Where code may switch one, a trigger or one that's off has what it would
// weigh solid: the package leaves it out while it isn't (box2d/src/shape.h, b2ShapeWeighsAs). A rounded box weighs as its box alone, as Unity's does, and an edge's
// capsule nothing.
static double physics2d_density(const physics2d_shape *sh, const owned *rb, const physics2d_weights *w)
{
    if (sh->unity_area == 0) return 0;
    const bool automatic = physics_number(rb, "m_UseAutoMass", 0) != 0;
    const double mass = physics2d_mass(rb);
    double k;
    if (w->solid > 0) {
        if (sh->light && !w->switched) return 0;
        k = automatic ? 1 : mass / w->solid;
    } else if (w->triggers > 0) {
        k = (automatic ? 1 : mass) / w->triggers;
    } else {
        return sh->density;
    }
    return sh->area > 0 ? sh->density * k * sh->unity_area / sh->area : sh->density;
}

// What Box2D works out of a shape and its density (b2ComputeCircleMass, b2ComputeCapsuleMass, b2ComputePolygonMass),
// in double: its mass, its center, and its inertia about that center. A segment weighs nothing
typedef struct physics2d_mass_data {
    double mass, center[2], inertia;
} physics2d_mass_data;

static physics2d_mass_data tiles_mass(const physics2d_shape *sh, double density); // (unity_tilemaps.inc)

static physics2d_mass_data physics2d_mass_of(const physics2d_shape *sh, const double density)
{
    if (sh->form == PHYSICS2D_PIECES) return tiles_mass(sh, density);
    const double pi = 3.14159265358979323846;
    physics2d_mass_data m = {0, {0, 0}, 0};
    if (!(density > 0)) return m;
    if (sh->form == PHYSICS2D_CIRCLE) {
        const double rr = sh->radius * sh->radius;
        m.mass = density * pi * rr;
        m.center[0] = sh->offset[0], m.center[1] = sh->offset[1];
        m.inertia = m.mass * 0.5 * rr;
    } else if (sh->form == PHYSICS2D_BOX) {
        const double w = sh->size[0], h = sh->size[1];
        m.mass = density * w * h;
        m.center[0] = sh->offset[0], m.center[1] = sh->offset[1];
        m.inertia = m.mass * (w * w + h * h) / 12;
    } else if (sh->form == PHYSICS2D_CAPSULE) {
        const double r = sh->radius, rr = r * r, length = hypot(sh->b[0] - sh->a[0], sh->b[1] - sh->a[1]);
        const double circle = density * pi * rr, box = density * 2 * r * length;
        const double lc = 4 * r / (3 * pi), h = length / 2;
        m.mass = circle + box;
        m.center[0] = (sh->a[0] + sh->b[0]) / 2, m.center[1] = (sh->a[1] + sh->b[1]) / 2;
        m.inertia = circle * (0.5 * rr + h * h + 2 * h * lc) + box * (4 * rr + length * length) / 12;
    } else if (sh->form == PHYSICS2D_POLYGON && sh->count >= 3) {
        // Triangles from the first corner, as Box2D's
        double v[8][2], points[8][2];
        memcpy(points, sh->points, sizeof points);
        physics2d_polygon_weighed(points, sh->count, sh->radius, v);
        double area = 0, cx = 0, cy = 0, inertia = 0;
        for (int i = 1; i + 1 < sh->count; i++) {
            const double e1x = v[i][0] - v[0][0], e1y = v[i][1] - v[0][1];
            const double e2x = v[i + 1][0] - v[0][0], e2y = v[i + 1][1] - v[0][1];
            const double d = e1x * e2y - e1y * e2x, triangle = d / 2;
            area += triangle;
            cx += triangle * (e1x + e2x) / 3, cy += triangle * (e1y + e2y) / 3;
            inertia += d / 12 * (e1x * e1x + e2x * e1x + e2x * e2x + e1y * e1y + e2y * e1y + e2y * e2y);
        }
        if (!(area > 0)) return m;
        cx /= area, cy /= area;
        m.mass = density * area;
        m.center[0] = v[0][0] + cx, m.center[1] = v[0][1] + cy;
        m.inertia = density * inertia - m.mass * (cx * cx + cy * cy);
    }
    return m;
}

// What a body's shapes weigh to Box2D, as b2UpdateBodyMassData sums them: those of `n`, the body's object or one under
// it with no Rigidbody2D of its own, at the densities the bake gives them (physics2d_density), into `sum`'s mass, its
// weighted center, and each one's own (kept for the inertia about the whole's center, physics2d_inertia_of)
typedef struct physics2d_mass_sum {
    physics2d_mass_data *each;
    int count, capacity;
} physics2d_mass_sum;

static void physics2d_masses(const node *n, const node *body, const physics2d_frame *b, const owned *rb, const physics2d_weights *w,
                             physics2d_mass_sum *sum)
{
    if (physics_unity_only(n) || (n != body && (!turned_on(n) || physics2d_rigidbody(n)))) return;
    physics2d_collider *all;
    const int count = physics2d_colliders_of(n, b, &all);
    for (int i = 0; i < count; i++) {
        if (all[i].shape.light) continue; // Asked only of a body with a solid one
        const physics2d_mass_data m = physics2d_mass_of(&all[i].shape, physics2d_density(&all[i].shape, rb, w));
        if (!(m.mass > 0)) continue;
        grow((void **)&sum->each, &sum->capacity, sum->count, sizeof *sum->each);
        sum->each[sum->count++] = m;
    }
    free(all);
    for (int i = 0; i < n->child_count; i++) physics2d_masses(n->children[i], body, b, rb, w, sum);
}

// A Rigidbody2D's shapes' inertia for each kilogram, as Box2D works it out of the shapes the bake gives it: the
// Weight's `inertiaPerKilogram`, which a read of the inertia goes by before Box2D has the body (the tick its object is
// made: Lowerer.Unity.Physics2D.Weight.cs, UnityInertia2D). 0 where nothing solid weighs anything, whose inertia is 1
static double physics2d_inertia_of(const node *body, const physics2d_frame *b, const owned *rb, const physics2d_weights *w)
{
    if (!(w->solid > 0)) return 0;
    physics2d_mass_sum sum = {NULL, 0, 0};
    physics2d_masses(body, body, b, rb, w, &sum);
    double mass = 0, cx = 0, cy = 0, inertia = 0;
    for (int i = 0; i < sum.count; i++) {
        mass += sum.each[i].mass;
        cx += sum.each[i].mass * sum.each[i].center[0], cy += sum.each[i].mass * sum.each[i].center[1];
    }
    if (mass > 0) {
        cx /= mass, cy /= mass;
        for (int i = 0; i < sum.count; i++) {
            const double dx = cx - sum.each[i].center[0], dy = cy - sum.each[i].center[1];
            inertia += sum.each[i].inertia + sum.each[i].mass * (dx * dx + dy * dy);
        }
    }
    free(sum.each);
    return mass > 0 ? inertia / mass : 0;
}

// ---------------------------------------------------------------------------
// Writing

static void physics2d_put_vector(text *t, const char *name, const double v[2])
{
    putf(t, "%s%s = ", t->n ? ", " : "", name);
    put_vector(t, "float2", 2, v);
}

static void physics2d_flag(text *t, const char *name)
{
    putf(t, "%s%s = true", t->n ? ", " : "", name);
}

// Physics 2D's Layer Collision Matrix (Physics2DSettings.asset's, in the form of 3D's: unity_layer_matrix), read once
// for the project
static const uint32_t *physics2d_layer_rows(project *p)
{
    if (!p->layer_rows_2d_read) unity_layer_matrix(p, "Physics2DSettings.asset", "Physics 2D", p->layer_rows_2d);
    p->layer_rows_2d_read = true;
    return p->layer_rows_2d;
}

// How an object's filter is written: as its layer has it, left out where that's Box2D's default; always, where a class
// turns its collider on and off (the switch is the filter's `off`); and so, turned off, where that collider is off in the
// scene
typedef enum { PHYSICS2D_LAYERED, PHYSICS2D_SWITCHED, PHYSICS2D_SWITCHED_OFF } physics2d_switch;

// The filter of an object's 2D colliders, after their shapes: on its layer, meeting what the layer's row of Physics
// 2D's matrix meets, as Box2D.CollisionFilter (unity_layer_filter, whose bit 32 is the queries', as 3D's is). Where it
// changes nothing it's left out: a shape with no filter is Box2D's default, Default's category meeting every category,
// which is a collider on Default where Default's row meets every layer (the matrix is the same both ways, so every
// other layer's row meets Default). So a project that keeps its colliders on Default with Unity's default matrix bakes
// as it did before layers were read, its world's hash the same. Where a class turns the collider on and off it's
// written all the same, since the code turns the filter: `off` where the collider is off in the scene. Where the code
// changes the matrix as the game runs (the facts' "layerMatrix2DSet"), every collider's filter is written, Default's
// too, meeting every layer and `layered`: the match's rows say which layers meet (Box2D.UseLayerMatrix).
//
// A collider that is Used By Effector of a PlatformEffector2D with Use Collider Mask on, as Unity's default has it, meets
// the layers of its Collider Mask in place of its layer's row, even where the effector is off (measured in 6000.0.85f2).
// Its category has bit 32 too, which every other 2D collider's mask has, so that their rows don't say whether they meet
// it: written where the mask isn't the layer's row, or where code sets layers, the matrix or the platform's own mask.
static void physics2d_filter(emitter *e, const node *n, const int depth, const physics2d_switch how, const owned *collider)
{
    const owned *platform = physics2d_used_by_effector(collider) ? physics2d_effector(n) : NULL;
    if (platform && physics_number(platform, "m_UseColliderMask", 1) != 0) {
        const uint32_t mask = (uint32_t)(uint64_t)physics_number(platform, "m_ColliderMask.m_Bits", UINT32_MAX);
        if (e->p->layers_live_2d || e->p->layers_set || physics2d_platform_coded(n) || mask != physics2d_layer_rows(e->p)[n->layer]) {
            indent(&e->out, depth);
            putf(&e->out, "Box2D.CollisionFilter { category = 0x%llX, mask = 0x%llX%s };\n", 1ULL << n->layer | 1ULL << 32,
                 (unsigned long long)mask | 1ULL << 32, how == PHYSICS2D_SWITCHED_OFF ? ", off = true" : "");
            return;
        }
    }
    if (e->p->layers_live_2d) {
        indent(&e->out, depth);
        putf(&e->out, "Box2D.CollisionFilter { category = %llu, mask = 0x1FFFFFFFF, %slayered = true };\n",
             1ULL << n->layer, how == PHYSICS2D_SWITCHED_OFF ? "off = true, " : "");
        return;
    }
    const uint32_t *rows = physics2d_layer_rows(e->p);
    if (how == PHYSICS2D_LAYERED && n->layer == 0 && rows[0] == UINT32_MAX && !(platform && physics2d_platform_coded(n))) return;
    if (how != PHYSICS2D_SWITCHED_OFF) {
        unity_layer_filter(&e->out, depth, "Box2D.CollisionFilter", n->layer, rows);
        return;
    }
    indent(&e->out, depth);
    putf(&e->out, "Box2D.CollisionFilter { category = %llu, mask = 0x%llX, off = true };\n", 1ULL << n->layer,
         (unsigned long long)rows[n->layer] | 1ULL << 32);
}

// How the filter of the entity with the shape `s` is written
static physics2d_switch physics2d_switch_of(const node *n, const physics2d_collider *s)
{
    if (!physics2d_switchable(n)) return PHYSICS2D_LAYERED;
    const bool off = s->kind != PHYSICS_COMPOSITE_2D && physics_number(s->o, "m_Enabled", 1) == 0;
    return off ? PHYSICS2D_SWITCHED_OFF : PHYSICS2D_SWITCHED;
}

// ---------------------------------------------------------------------------
// A collider's PhysicsMaterial2D

// Unity's PhysicsMaterialCombine2D, as a material's file has it
enum { PHYSICS2D_AVERAGE, PHYSICS2D_MEAN, PHYSICS2D_MULTIPLY, PHYSICS2D_MINIMUM, PHYSICS2D_MAXIMUM };

typedef struct physics2d_material {
    double friction, bounce;
    int friction_combine, bounce_combine;
    const char *name; // Its asset's m_Name, NULL for Unity's default
    int64_t which;    // Which of the project's it is, above 0: what the C#'s `==` compares (physics2d_material_which)
} physics2d_material;

// Which material object `id` of the asset `guid` is, as a match holds it: the same in every build of the project, above 0,
// where one made in code is below and none is 0 (Lowerer.Unity.Physics2D.Materials.cs)
static int64_t physics2d_material_which(const char *guid, const int64_t id)
{
    uint64_t h = 14695981039346656037ull;
    for (const char *c = guid; *c; c++) h = (h ^ (uint64_t)(unsigned char)*c) * 1099511628211ull;
    for (int i = 0; i < 64; i += 8) h = (h ^ (((uint64_t)id >> i) & 255u)) * 1099511628211ull;
    return (int64_t)(h >> 2 | 1ull << 61);
}

// The PhysicsMaterial2D that is object `id` of the asset `guid`, into `m`: whether it's in the project. Unity 2022's
// has no combine modes, and mixes as 6000's defaults do.
static bool physics2d_material_at(project *p, const char *guid, const int64_t id, physics2d_material *m)
{
    asset *a = guid ? asset_of_kind(p, guid, META_MATERIAL) : NULL;
    const yaml_file *f = a ? yaml_of(p, a) : NULL;
    const yaml_document *d = f ? document(f, id) : NULL;
    if (!d || !d->type || strcmp(d->type, "PhysicsMaterial2D") != 0) return false;
    m->friction = strtod(yaml_text(d->body, "friction", "0.4"), NULL);
    m->bounce = strtod(yaml_text(d->body, "bounciness", "0"), NULL);
    m->friction_combine = (int)strtol(yaml_text(d->body, "m_FrictionCombine", "1"), NULL, 10);
    m->bounce_combine = (int)strtol(yaml_text(d->body, "m_BounceCombine", "4"), NULL, 10);
    if (m->friction_combine < 0 || m->friction_combine > PHYSICS2D_MAXIMUM) m->friction_combine = PHYSICS2D_MEAN;
    if (m->bounce_combine < 0 || m->bounce_combine > PHYSICS2D_MAXIMUM) m->bounce_combine = PHYSICS2D_MAXIMUM;
    m->name = yaml_text(d->body, "m_Name", "");
    m->which = physics2d_material_which(guid, id);
    return true;
}

// The material `o` names (its m_Material), into `m`: whether it names one purr reads; `missing` where it names one
// that isn't in the project
static bool physics2d_material_named(project *p, const owned *o, physics2d_material *m, bool *missing)
{
    *missing = false;
    const int64_t id = (int64_t)physics_number(o, "m_Material.fileID", 0);
    if (id == 0) return false;
    if (physics2d_material_at(p, get_flat(o, "m_Material.guid"), id, m)) return true;
    *missing = true;
    return false;
}

// What a collider has with no material of its own or of its Rigidbody2D: the project's Default Material, else Unity's (a
// friction of 0.4, no bounce, Mean and Maximum: Box2D's mixing)
static physics2d_material physics2d_default(project *p)
{
    physics2d_material m = {PHYSICS2D_FRICTION, 0, PHYSICS2D_MEAN, PHYSICS2D_MAXIMUM, NULL, 0};
    int64_t id;
    const char *guid = physics_default_material(p, true, &id);
    if (guid) physics2d_material_at(p, guid, id, &m);
    m.which = 0; // (code reads no material there)
    return m;
}

// A collider's material as Unity's 2D physics has it: its own, else its Rigidbody2D's, else the default
static physics2d_material physics2d_material_of(project *p, const node *n, const owned *o)
{
    physics2d_material m = physics2d_default(p);
    bool missing;
    if (physics2d_material_named(p, o, &m, &missing)) return m;
    const node *body = physics2d_body(n);
    if (body) physics2d_material_named(p, physics2d_rigidbody(body), &m, &missing);
    return m;
}

// A material's friction or bounciness combine mode by its name in the package's Mix, NULL for Unity's default (Mean for the
// friction and Maximum for the bounciness), which is Box2D's own way
static const char *physics2d_mix(const int combine, const int usual)
{
    static const char *const ways[] = {"Average", "Mean", "Multiply", "Minimum", "Maximum"};
    return combine != usual && combine >= 0 ? ways[combine] : NULL;
}

// The two modes of a collider's material as one number, 0 for Unity's defaults; -1 for a trigger, which stops nothing (but
// where code may make it solid, or gives it another material: physics2d_apart)
static int physics2d_mixed(const node *n, const owned *o)
{
    if (physics_number(o, "m_IsTrigger", 0) != 0 && !physics2d_apart(n)) return -1;
    const physics2d_material m = physics2d_material_of(meshes.p, n, o);
    return (physics2d_mix(m.friction_combine, PHYSICS2D_MEAN) ? m.friction_combine + 1 : 0)
         | (physics2d_mix(m.bounce_combine, PHYSICS2D_MAXIMUM) ? (m.bounce_combine + 1) << 3 : 0);
}

// How a collider mixes, where that isn't Unity's default way; or where code may give it a material that says another, which
// changes the Mixing it finds (UnityCollider2DSetMaterial) and adds none: an Add in code is one to any entity there is,
// which has every kind of entity of the game a second time, with it, for each tick to go through
static void physics2d_mixing(emitter *e, const node *n, const owned *o, const int depth)
{
    const int mixed = o ? physics2d_mixed(n, o) : -1;
    if (mixed <= 0) {
        if (!every_collider.mixes_2d || !physics2d_moved(n)) return;
        indent(&e->out, depth);
        puts_(&e->out, "Box2D.Mixing;\n");
        return;
    }
    mixing_put(e, "Box2D", physics2d_mix((mixed & 7) - 1, PHYSICS2D_MEAN), physics2d_mix((mixed >> 3) - 1, PHYSICS2D_MAXIMUM), depth);
}

// `which`, a material's number, as the field `name` of a value
static void physics2d_put_which(text *values, const char *name, const int64_t which)
{
    putf(values, "%s%s = 0x%llx", values->n ? ", " : "", name, (unsigned long long)which);
}

// A material's combine modes where they aren't Unity's defaults, as the lowering's UnityPhysicsMaterial2D and
// UnityCollider2DShape have them: Unity's own numbers
static void physics2d_put_modes(text *values, const physics2d_material *m)
{
    if (physics2d_mix(m->friction_combine, PHYSICS2D_MEAN)) physics_put(values, "frictionCombine", m->friction_combine);
    if (physics2d_mix(m->bounce_combine, PHYSICS2D_MAXIMUM)) physics_put(values, "bounceCombine", m->bounce_combine);
}

// What code knows the collider by whose shape `s` is on an entity, where it asks: where it sets a Collider2D's offset or
// material or reads its offset, its UnityCollider2DShape, that collider's Offset and its object's x and y axes on its
// body, through which code moves its shape by an Offset less another (Lowerer.Unity.Physics2D.Materials.cs); and on the
// first of its shapes, which of Unity's kinds it is
static void physics2d_shape_need_put(emitter *e, const node *n, const physics2d_frame *frame, const physics2d_collider *s,
                                     const int depth)
{
    if (physics2d_codes(n, s->kind)) {
        // ...where it sets or reads the collider's own size, Unity's own members, as the Inspector has them, or for a box
        // its sprite tiles as large as that makes it (Lowerer.Unity.Physics.Sizes.cs), of which the package makes its
        // PolygonAt, CircleAt or CapsuleAt
        text kept = {0};
        puts_(&kept, "");
        if (s->kind == PHYSICS_CIRCLE_2D) {
            const double radius = physics_number(s->o, "m_Radius", 0.5);
            if (radius != 0.5) physics_put(&kept, "radius", radius);
        } else {
            const double width = s->kind == PHYSICS_BOX_2D ? 1 : 0.5;
            double size[2] = {physics_number(s->o, "m_Size.x", width), physics_number(s->o, "m_Size.y", 1)}, middle[2];
            if (s->kind == PHYSICS_BOX_2D) physics2d_box(n, s->o, size, middle);
            if (size[0] != width || size[1] != 1) physics2d_put_vector(&kept, "size", size);
            const double edge = physics_number(s->o, "m_EdgeRadius", 0);
            if (s->kind == PHYSICS_BOX_2D && edge != 0) physics_put(&kept, "edgeRadius", edge);
            if (s->kind == PHYSICS_CAPSULE_2D && physics_number(s->o, "m_Direction", 0) != 0) putf(&kept, "%sdirection = 1", kept.n ? ", " : "");
        }
        part_at_put(e, s->kind == PHYSICS_BOX_2D ? "UnityBoxCollider2DShape" : s->kind == PHYSICS_CIRCLE_2D ? "UnityCircleCollider2DShape"
                       : "UnityCapsuleCollider2DShape", &kept, depth);
        e->p->parts_sized_2d = true;
    }
    if (every_collider.kinds_2d && s->piece <= 1) {
        int kind = 0;
        while (kind < PHYSICS2D_KINDS && physics2d_kinds[kind] != s->kind) kind++;
        indent(&e->out, depth);
        putf(&e->out, "UnityCollider2DKind { kind = %d };\n", kind + 1); // (the lowering's Collider2DKinds)
    }
    if (!physics2d_moved(n)) return;
    const physics2d_place at = physics2d_place_on(n, frame);
    double offset[3], x[2] = {at.m[0][0], at.m[1][0]}, y[2] = {at.m[0][1], at.m[1][1]};
    read_vector(s->o, "m_Offset", 2, offset);
    physics2d_tidy(x, 2);
    physics2d_tidy(y, 2);
    text values = {0};
    puts_(&values, "");
    if (offset[0] != 0 || offset[1] != 0) physics2d_put_vector(&values, "offset", offset);
    if (x[0] != 1 || x[1] != 0) physics2d_put_vector(&values, "x", x);
    if (y[0] != 0 || y[1] != 1) physics2d_put_vector(&values, "y", y);
    // ...which PhysicsMaterial2D of its own it has, and what it has where code gives it none: its Rigidbody2D's
    physics2d_material own, without = physics2d_default(e->p);
    bool missing;
    const node *body = physics2d_body(n);
    if (body) physics2d_material_named(e->p, physics2d_rigidbody(body), &without, &missing);
    if (without.friction != PHYSICS2D_FRICTION) physics_put(&values, "friction", without.friction);
    if (without.bounce != 0) physics_put(&values, "bounce", without.bounce);
    physics2d_put_modes(&values, &without);
    const physics2d_material now = physics2d_material_of(e->p, n, s->o);
    if (physics2d_mix(now.friction_combine, PHYSICS2D_MEAN) || physics2d_mix(now.bounce_combine, PHYSICS2D_MAXIMUM))
        physics_put(&values, "combines", now.friction_combine | now.bounce_combine << 3);
    if (physics2d_material_named(e->p, s->o, &own, &missing)) physics2d_put_which(&values, "material", own.which);
    indent(&e->out, depth);
    if (values.n) putf(&e->out, "UnityCollider2DShape { %s };\n", values.s);
    else puts_(&e->out, "UnityCollider2DShape;\n");
    free(values.s);
}

// What a component's material is to the simulation, said at the object: one not in the project
static void physics2d_material_unsaid(const emitter *e, const node *n, const owned *o, const char *of, const char *without)
{
    physics2d_material m;
    bool missing;
    char what[192];
    if (!physics2d_material_named(e->p, o, &m, &missing) && missing) {
        snprintf(what, sizeof what, "%s whose Physics Material 2D isn't in the project", of);
        physics_warn(e, n, what, without);
    }
}

// A simulated class's field of a PhysicsMaterial2D (the facts' form "material2d": Lowerer.Unity.Physics2D.Materials.cs),
// as its value: the friction and bounciness of the asset it names, a UnityPhysicsMaterial2D the match holds and code
// hands a collider (`col.sharedMaterial = onIce ? ice : rubber;`), and `which` it is. Nothing named is none, a null as
// Unity's is, which a collider handed it takes its Rigidbody2D's for; an asset not in the project is that too, said
static bool put_material2d(emitter *e, const node *n, const owned *o, const map_shape *s, const char *path, const char *v,
                           text *t)
{
    const long k = v[0] == '@' ? strtol(v + 1, NULL, 10) : -1;
    const reference *r = k >= 0 && k < o->ref_count ? &o->refs[k] : NULL;
    physics2d_material m = {PHYSICS2D_FRICTION, 0, PHYSICS2D_MEAN, PHYSICS2D_MAXIMUM, NULL, 0};
    text field = {0};
    field_said(e, o, path, &field);
    const bool there = r && r->object && r->guid[0] && physics2d_material_at(e->p, r->guid, r->file_id, &m);
    if (!there && r && r->object) {
        char what[256];
        snprintf(what, sizeof what, "%s, whose Physics Material 2D isn't in the project", field.s);
        physics_warn(e, n, what, "so it's null, and a collider given it uses its Rigidbody2D's. Set the field to a Physics "
                                 "Material 2D in Assets");
    }
    free(field.s);
    text values = {0};
    puts_(&values, "");
    physics_put(&values, "friction", m.friction);
    physics_put(&values, "bounciness", m.bounce);
    physics2d_put_modes(&values, &m);
    if (there) physics2d_put_which(&values, "which", m.which);
    putf(t, "%s { %s }", s->type, values.s);
    free(values.s);
    return true;
}

// ---------------------------------------------------------------------------
// Writing the shapes

// A shape's component, of material `m`; `density` where it's on a Rigidbody2D's body (`weighed`); `off` until a clip turns it on
static void physics2d_shape_put(emitter *e, const physics2d_shape *sh, const physics2d_material *m, const bool weighed,
                                const double density, const bool off, const int depth)
{
    text values = {0};
    puts_(&values, "");
    if (sh->form == PHYSICS2D_BOX) {
        if (sh->size[0] != 1 || sh->size[1] != 1) physics2d_put_vector(&values, "size", sh->size);
    } else if (sh->form == PHYSICS2D_CIRCLE) {
        if (sh->radius != 0.5) physics_put(&values, "radius", sh->radius);
    } else if (sh->form == PHYSICS2D_CAPSULE) {
        if (sh->a[0] != 0 || sh->a[1] != -0.5) physics2d_put_vector(&values, "a", sh->a);
        if (sh->b[0] != 0 || sh->b[1] != 0.5) physics2d_put_vector(&values, "b", sh->b);
        if (sh->radius != 0.5) physics_put(&values, "radius", sh->radius);
    } else if (sh->form == PHYSICS2D_SEGMENT) {
        if (sh->a[0] != -0.5 || sh->a[1] != 0) physics2d_put_vector(&values, "a", sh->a);
        if (sh->b[0] != 0.5 || sh->b[1] != 0) physics2d_put_vector(&values, "b", sh->b);
    } else {
        puts_(&values, "points = [");
        for (int i = 0; i < sh->count; i++) {
            if (i) puts_(&values, ", ");
            put_vector(&values, "float2", 2, sh->points[i]);
        }
        puts_(&values, "]");
        if (sh->radius != 0) physics_put(&values, "radius", sh->radius);
    }
    if ((sh->form == PHYSICS2D_BOX || sh->form == PHYSICS2D_CIRCLE) && (sh->offset[0] != 0 || sh->offset[1] != 0)) {
        physics2d_put_vector(&values, "offset", sh->offset);
    }
    if (weighed && density != 1 && sh->form != PHYSICS2D_SEGMENT) physics_put(&values, "density", density);
    physics_put(&values, "friction", m->friction);
    if (m->bounce != 0) physics_put(&values, "bounce", m->bounce);
    if (sh->sensor) physics2d_flag(&values, "sensor");
    if (off) physics2d_flag(&values, "off");
    indent(&e->out, depth);
    putf(&e->out, "Box2D.%s { %s };\n", physics2d_forms[sh->form], values.s);
    free(values.s);
}

// Whether the 2D colliders of `n` are on a bone of a PurrAnimator's, on the Rigidbody2D of its object or one above it: the
// bone's Transform is the pose's (Animator.Posed), so each goes on the body where its object does, as one that code moves
static bool physics2d_on_bone(const node *n)
{
    const node *a, *b;
    const owned *ao;
    anim_pair *x;
    int bone;
    return anim_follows(n, physics2d_body(n), &a, &ao, &x, &bone, &b);
}

// Whether code may size `n`, or a clip the bone it's on
static bool physics2d_sizes(const node *n)
{
    return resizes(n) || physics2d_on_bone(n);
}

// ...or either may move it on the body it's a part of (part_moves), or a clip set its Offset
static bool physics2d_goes(const node *n)
{
    return part_moves(n, physics2d_body(n)) || physics2d_sizes(n) || n->clip_offsets;
}

// Beside a shape of the collider `o`, where it is on `n`'s own object: the point of it each point of the shape is, in the
// package's CircleAt, CapsuleAt, SegmentAt or PolygonAt, from which the package makes the shape again (unity_moved.inc); and
// where code may size it, a circle's and a capsule's radius before any scale, and a capsule's ends with their rounds
static bool physics2d_points_at(const emitter *e, const node *n, const owned *o, const physics2d_shape *sh, double points[][2], int *count,
                                double *radius)
{
    part_map to;
    const bool sized = physics2d_sizes(n);
    const node *body = physics2d_body(n) ? physics2d_body(n) : n;
    if ((!physics2d_goes(n) && !body_tilts(e, body)) || !part_mapped(n, body, &to)) return false;
    // The body's axes are its angle's alone (physics2d_frame_of), and its object's may be turned about x and y too
    const physics2d_frame frame = physics2d_frame_of(body);
    const physics_frame whole = physics_frame_of(body);
    double m[2][2], d[2];
    for (int j = 0; j < 3; j++) {
        const double from[3] = {j < 2 ? to.m[0][j] : to.at[0], j < 2 ? to.m[1][j] : to.at[1], j < 2 ? to.m[2][j] : to.at[2]};
        double v[3];
        rotate(whole.turn, from, v);
        const double x = frame.c * v[0] + frame.s * v[1], y = -frame.s * v[0] + frame.c * v[1];
        if (j < 2) m[0][j] = x, m[1][j] = y;
        else d[0] = x, d[1] = y;
    }
    const double size = m[0][0] * m[1][1] - m[0][1] * m[1][0];
    if (!(fabs(size) > 1e-12)) return false;
    memcpy(points[0], sh->offset, sizeof points[0]);
    *count = 1;
    if (sh->form == PHYSICS2D_CAPSULE || sh->form == PHYSICS2D_SEGMENT) {
        memcpy(points[0], sh->a, sizeof points[0]);
        memcpy(points[1], sh->b, sizeof points[1]);
        *count = 2;
    } else if (sh->form == PHYSICS2D_POLYGON) {
        memcpy(points, sh->points, sizeof points[0] * (size_t)sh->count);
        *count = sh->count;
    }
    for (int i = 0; i < *count; i++) {
        const double x = points[i][0] - d[0], y = points[i][1] - d[1];
        points[i][0] = (m[1][1] * x - m[0][1] * y) / size;
        points[i][1] = (m[0][0] * y - m[1][0] * x) / size;
    }
    if (sized && (sh->form == PHYSICS2D_CIRCLE || sh->form == PHYSICS2D_CAPSULE)) {
        const double x_axis = hypot(m[0][0], m[1][0]), y_axis = hypot(m[0][1], m[1][1]);
        const bool horizontal = physics_number(o, "m_Direction", 0) == 1;
        *radius = part_unscaled(sh->radius, sh->form == PHYSICS2D_CIRCLE ? fmax(x_axis, y_axis) : horizontal ? y_axis : x_axis);
        if (sh->form == PHYSICS2D_CAPSULE) {
            const int along = horizontal ? 0 : 1;
            const double middle[2] = {(points[0][0] + points[1][0]) / 2, (points[0][1] + points[1][1]) / 2};
            const double half = fabs(physics_number(o, horizontal ? "m_Size.x" : "m_Size.y", horizontal ? 0.5 : 1)) / 2;
            for (int i = 0; i < 2; i++) {
                points[i][0] = middle[0];
                points[i][1] = middle[1];
                points[i][along] += i ? half : -half;
            }
        }
    }
    return true;
}

// ...of a box, a circle or a capsule whose own size code sets: from what the Inspector has of it alone, whatever scale its
// object has
static void physics2d_points_own(const node *n, const owned *o, const physics_kind kind, double points[][2], int *count, double *radius)
{
    double offset[3];
    read_vector(o, "m_Offset", 2, offset);
    if (kind == PHYSICS_CIRCLE_2D) {
        memcpy(points[0], offset, sizeof points[0]);
        *count = 1;
        *radius = fmax(fabs(physics_number(o, "m_Radius", 0.5)), PART_LEAST);
        return;
    }
    double size[2] = {fabs(physics_number(o, "m_Size.x", 0.5)), fabs(physics_number(o, "m_Size.y", 1))};
    if (kind == PHYSICS_BOX_2D) physics2d_box(n, o, size, offset);
    const double half[2] = {size[0] / 2, size[1] / 2};
    if (kind == PHYSICS_BOX_2D) {
        static const double corners[4][2] = {{1, -1}, {1, 1}, {-1, 1}, {-1, -1}}; // (physics2d_shape_of's)
        *count = 4;
        for (int i = 0; i < 8; i++) points[i / 2][i % 2] = offset[i % 2] + corners[i / 2][i % 2] * half[i % 2];
        return;
    }
    const int along = physics_number(o, "m_Direction", 0) != 0 ? 0 : 1;
    *count = 2;
    *radius = fmax(half[1 - along], PART_LEAST);
    for (int i = 0; i < 2; i++) {
        memcpy(points[i], offset, sizeof points[i]);
        points[i][along] += i ? half[along] : -half[along];
    }
}

static void physics2d_offset_at(emitter *e, const node *n, const owned *o, int depth);

// Beside a shape of the collider `o` of `n`'s, those points as the package's (physics2d_points_at)
static void physics2d_part_at(emitter *e, const node *n, const owned *o, const physics_kind kind, const physics2d_shape *sh, const int depth)
{
    double points[PHYSICS2D_CORNERS][2] = {{0}}, radius = 0;
    int count = 1;
    if (physics2d_codes(n, kind)) physics2d_points_own(n, o, kind, points, &count, &radius);
    else if (!physics2d_points_at(e, n, o, sh, points, &count, &radius)) return;
    e->p->parts_moved_2d = true;
    physics2d_tidy(&points[0][0], 2 * count);
    text values = {0};
    puts_(&values, "");
    if (sh->form == PHYSICS2D_POLYGON) {
        puts_(&values, "points = [");
        for (int i = 0; i < count; i++) {
            if (i) puts_(&values, ", ");
            put_vector(&values, "float2", 2, points[i]);
        }
        puts_(&values, "]");
    } else if (count == 2) {
        physics2d_put_vector(&values, "a", points[0]);
        physics2d_put_vector(&values, "b", points[1]);
    } else if (points[0][0] != 0 || points[0][1] != 0) {
        physics2d_put_vector(&values, "center", points[0]);
    }
    if (radius > 0) physics_put(&values, "radius", radius);
    char what[32];
    snprintf(what, sizeof what, "Box2D.%sAt", physics2d_forms[sh->form]);
    part_at_put(e, what, &values, depth);
    physics2d_offset_at(e, n, o, depth);
}

// The Offset the points beside a shape have, which code may set (UnityCollider2DShape)
static void physics2d_offset_at(emitter *e, const node *n, const owned *o, const int depth)
{
    if (!physics2d_moved(n)) return;
    double offset[3];
    read_vector(o, "m_Offset", 2, offset);
    text has = {0};
    puts_(&has, "");
    if (offset[0] != 0 || offset[1] != 0) physics2d_put_vector(&has, "offset", offset);
    part_at_put(e, "Box2D.OffsetAt", &has, depth);
    e->p->parts_offset_2d = true;
}

// A one-way platform's OneWay, after its shapes, in radians where Unity has degrees: its up turned by Rotational
// Offset (counterclockwise, as Unity's and Box2D's turns are) and by its object's turn on its body, where it's a part of
// another's; Surface Arc, the arc about up from which a body is held, the whole turn where Use One Way is off (its
// sides' friction and bounce still as asked); and where Use Side Friction or Use Side Bounce is off, as both are in
// Unity's default, its Side Arc and which; and with Use One Way Grouping its effector's number, by which its colliders let
// a body through as one. The package's defaults are Unity's but for a side, which keeps its friction and bounce there. One
// that's off, which code may turn on, is solid from everywhere, its sides too.
static void physics2d_one_way(emitter *e, const node *n, const owned *platform, const int depth)
{
    const double pi = 3.14159265358979323846, degrees = pi / 180;
    double angle = physics_number(platform, "m_RotationalOffset", 0) * degrees + physics2d_frame_of(n).angle
                   - physics2d_frame_for(n).angle;
    angle = remainder(angle, 2 * pi);
    text values = {0};
    puts_(&values, "");
    if (fabs(angle) > 1e-9) physics_put(&values, "angle", angle);
    const bool on = physics_number(platform, "m_Enabled", 1) != 0;
    const bool through = on && physics_number(platform, "m_UseOneWay", 1) != 0;
    const double arc = through ? physics_number(platform, "m_SurfaceArc", 180) : 360;
    if (arc != 180) physics_put(&values, "arc", arc * degrees);
    const bool friction = !on || physics_number(platform, "m_UseSideFriction", 0) != 0;
    const bool bounce = !on || physics_number(platform, "m_UseSideBounce", 0) != 0;
    if (!friction || !bounce) {
        physics_put(&values, "sideArc", physics_number(platform, "m_SideArc", 1) * degrees);
        if (!friction) puts_(&values, ", sideFriction = false");
        if (!bounce) puts_(&values, ", sideBounce = false");
    }
    if (through && physics_number(platform, "m_UseOneWayGrouping", 0) != 0)
        putf(&values, "%sgroup = %d", values.n ? ", " : "", physics2d_effector_number(n));
    indent(&e->out, depth);
    if (values.n) putf(&e->out, "Box2D.OneWay { %s };\n", values.s);
    else puts_(&e->out, "Box2D.OneWay;\n");
    free(values.s);
    if (!part_moves(n, physics2d_body(n)) && !physics2d_on_bone(n)) return;
    e->p->parts_moved_2d = true; // Its up turns with its object on the body (unity_moved.inc)
    const double turn = remainder(physics2d_frame_of(n).angle - physics2d_frame_for(n).angle, 2 * pi);
    text was = {0};
    puts_(&was, "");
    if (fabs(turn) > 1e-9) physics_put(&was, "turn", turn);
    part_at_put(e, "Box2D.OneWayAt", &was, depth);
}

// Where a class turns the platform (PHYSICS2D_PLATFORM_NEED), or code any object's (every_collider), its
// UnityPlatformEffector2D on the object's entity, whichever of its colliders are one-way: each of its members as Unity has
// it where it isn't a new one's, the object's turn on its body in radians, which the code's offset is turned by too, and
// its number among its body's effectors (the lowering's UnityPlatformShape)
static void physics2d_platform_need_put(emitter *e, const node *n, const int depth)
{
    const owned *platform = physics2d_effector(n);
    if (!platform || !physics2d_platform_coded(n)) return;
    const double pi = 3.14159265358979323846;
    const double turn = remainder(physics2d_frame_of(n).angle - physics2d_frame_for(n).angle, 2 * pi);
    const double offset = physics_number(platform, "m_RotationalOffset", 0);
    text values = {0};
    puts_(&values, "");
    if (offset != 0) physics_put(&values, "rotationalOffset", offset);
    const double surface = physics_number(platform, "m_SurfaceArc", 180), side = physics_number(platform, "m_SideArc", 1);
    if (surface != 180) physics_put(&values, "surfaceArc", surface);
    if (side != 1) physics_put(&values, "sideArc", side);
    if (fabs(turn) > 1e-9) physics_put(&values, "turn", turn);
    const uint32_t mask = (uint32_t)(uint64_t)physics_number(platform, "m_ColliderMask.m_Bits", UINT32_MAX);
    if (mask != UINT32_MAX) putf(&values, "%scolliderMask = 0x%X", values.n ? ", " : "", mask);
    if (physics2d_effector_number(n) != 1) putf(&values, "%sgroup = %d", values.n ? ", " : "", physics2d_effector_number(n));
    static const struct { const char *unity, *name; int unless; } flags[] = {
        {"m_UseOneWay", "useOneWay", 1}, {"m_UseOneWayGrouping", "useOneWayGrouping", 0},
        {"m_UseSideFriction", "useSideFriction", 0}, {"m_UseSideBounce", "useSideBounce", 0},
        {"m_UseColliderMask", "useColliderMask", 1}, {"m_Enabled", "enabled", 1},
    };
    for (size_t i = 0; i < sizeof flags / sizeof *flags; i++) {
        const int is = physics_number(platform, flags[i].unity, flags[i].unless) != 0;
        if (is != flags[i].unless) putf(&values, "%s%s = %s", values.n ? ", " : "", flags[i].name, is ? "true" : "false");
    }
    indent(&e->out, depth);
    if (values.n) putf(&e->out, "UnityPlatformEffector2D { %s };\n", values.s);
    else puts_(&e->out, "UnityPlatformEffector2D;\n");
    free(values.s);
}

static void physics2d_joints_write(emitter *e, node *n, int depth);
static void physics2d_joints_unsaid(const emitter *e, const node *n);

// Whether a collider of `body`'s, its object's or one's under it with no Rigidbody2D of its own, may be sized by code
// or a clip (physics2d_sizes, codes_size_2d), or with `spawned` is one at all, which the object may be spawned at another scale with
static bool physics2d_sized_on(const node *n, const node *body, const bool spawned)
{
    if (n != body && physics2d_rigidbody(n)) return false;
    if (physics2d_shaped(n) && (spawned || physics2d_sizes(n) || codes_size_2d(n))) return true;
    for (int i = 0; i < n->child_count; i++) {
        if (physics2d_sized_on(n->children[i], body, spawned)) return true;
    }
    return false;
}

// Whether a Rigidbody2D's object has a Weight: where its class's code reads or sets its mass or inertia (physics_sent),
// and every one where any code of the game does another object's (the facts' "weighsEveryBody2D"); and where code may
// switch one of several colliders of a body that moves, or one that Auto Mass weighs, or size one, or spawn it at another
// scale, or it has tiles, so its mass stays what Unity's does as they leave it, come back and grow. One collider's alone is its Mass whatever
// it is, and needs none. And a body that moves with nothing on it that weighs anything (edges, a composite's Outlines, or
// no collider at all), which Box2D would give no mass, so it would never fall: Unity's falls by its Mass
static bool physics2d_weighed(const emitter *e, const node *n)
{
    if (physics_sent(n, PHYSICS2D_WEIGHT_NEED) || e->p->weighs_every_body_2d) return true;
    const owned *rb = physics2d_rigidbody(n);
    if (!rb || (physics_number(rb, "m_BodyType", 0) != 0 && !e->p->sets_body_type_2d)) return false;
    if (physics2d_sized_on(n, n, scales_set && !e->scene)) return true;
    const physics2d_frame frame = physics2d_frame_of(n);
    physics2d_weights w = {0};
    physics2d_weigh(n, n, &frame, &w);
    if ((w.solid == 0 && w.triggers == 0) || w.tiles) return true;
    return w.switched && (w.colliders > 1 || physics_number(rb, "m_UseAutoMass", 0) != 0);
}

// A Rigidbody2D's Box2D.Weight: its Mass, or with Use Auto Mass its solid colliders' (1 where they weigh nothing), as
// Unity's has it, and its shapes' inertia for each kilogram (physics2d_inertia_of). Its inertia is none said, as Unity's
// is until code sets it: Unity keeps none of an Inspector's
static void physics2d_weight_put(emitter *e, const node *n, const owned *rb, const physics2d_frame *frame, const int depth)
{
    physics2d_weights w = {0};
    physics2d_weigh(n, n, frame, &w);
    const bool automatic = physics_number(rb, "m_UseAutoMass", 0) != 0;
    text values = {0};
    puts_(&values, "");
    physics_put(&values, "mass", automatic ? (w.solid > 0 ? w.solid : 1) : physics2d_mass(rb));
    const double per = physics2d_inertia_of(n, frame, rb, &w);
    if (per > 0) physics_put(&values, "inertiaPerKilogram", per);
    if (automatic) physics2d_flag(&values, "automatic");
    indent(&e->out, depth);
    putf(&e->out, "Box2D.Weight { %s };\n", values.s);
    free(values.s);
}

// A piece of a collider cut into several (`all`'s `at`), but its first: the entity that has the first, by which the
// simulation knows them as one collider (Box2D.PieceOf), so that a query gives it once, as Unity's does
static void physics2d_piece_put(emitter *e, const node *n, const physics2d_collider *all, const bool *own, const int at, const int depth)
{
    if (all[at].piece <= 1) return;
    int first = at;
    while (all[first].piece > 1) first--; // (a collider's pieces are in turn: physics2d_colliders_of)
    indent(&e->out, depth);
    if (own[first]) {
        char *path = joint_path(e, n);
        putf(&e->out, "Box2D.PieceOf { collider = %s };\n", path);
        free(path);
        return;
    }
    char name[96];
    physics_part_name(n, all[first].kind, all[first].place, all[first].piece, name, sizeof name);
    char *path = path_to(e, n);
    putf(&e->out, "Box2D.PieceOf { collider = %s%s%s };\n", path ? path : "", path ? "." : "", name);
    free(path);
}

// An entity's 2D physics as the Box2D package's components: its Rigidbody2D's Body, or a static body of its
// colliders' own, or for one under a Rigidbody2D a part of that body; then its colliders' shapes, the first of each
// of Box2D's kinds its own and each after it a part of its own. With no Box2D in the build, an error that says to
// add it.
static void tiles_put_collider(emitter *e, const node *n, const physics2d_collider *c, const physics2d_material *m, bool weighed, double density,
                               const physics2d_frame *b, bool own, int depth); // (unity_tilemaps.inc)

// A collider's shape on `n`'s own entity (`own`) or on a part's under it, and where it is on its object
static void physics2d_collider_put(emitter *e, const node *n, const physics2d_collider *c, const owned *weighs, const physics2d_weights *w,
                                   const physics2d_frame *b, const bool own, const int depth)
{
    const physics2d_material m = physics2d_material_of(e->p, n, c->o);
    const double density = weighs ? physics2d_density(&c->shape, weighs, w) : 1;
    if (c->shape.form == PHYSICS2D_PIECES) {
        tiles_put_collider(e, n, c, &m, weighs != NULL, density, b, own, depth);
        return;
    }
    physics2d_shape_put(e, &c->shape, &m, weighs != NULL, density, clip_shapes_off(n), depth);
    physics2d_part_at(e, n, c->o, c->kind, &c->shape, depth);
}

// A PurrCharacterController2D's settings: the name each is saved under, the Box2D package's, and what both start as
static const struct {
    const char *key, *field;
    double starts;
} controller_2d_fields[] = {
    {"m_SlopeLimit", "slopeLimit", 45},
    {"m_StickSpeed", "stickSpeed", 5},
    {"m_GravityScale", "gravityScale", 1},
};

static void physics2d_controller_read(owned *o, const yaml_node *body, const char *file)
{
    set_flat(o, PHYSICS_FROM, file);
    for (size_t i = 0; i < sizeof controller_2d_fields / sizeof controller_2d_fields[0]; i++) {
        flatten(o, controller_2d_fields[i].key, yaml_get(body, controller_2d_fields[i].key));
    }
    flatten(o, "m_LayerMask", yaml_get(body, "m_LayerMask"));
}

// ...as the Box2D package's CharacterController, beside its PurrRigidbody2D's Body: what isn't what the package's starts as
static void physics2d_controller_write(emitter *e, const owned *o, const int depth)
{
    text values = {0};
    puts_(&values, "");
    for (size_t i = 0; i < sizeof controller_2d_fields / sizeof controller_2d_fields[0]; i++) {
        const double v = physics_number(o, controller_2d_fields[i].key, controller_2d_fields[i].starts);
        if (v != controller_2d_fields[i].starts) physics_put(&values, controller_2d_fields[i].field, v);
    }
    // (Unity saves a mask's 32 bits as a number of its own size, and older editors as a signed one)
    const long long layers = (long long)physics_number(o, "m_LayerMask.m_Bits", 4294967295.0) & 0xFFFFFFFFLL;
    if (layers != 0xFFFFFFFFLL) putf(&values, "%slayerMask = %lld", values.n ? ", " : "", layers > 0x7FFFFFFFLL ? layers - 0x100000000LL : layers);
    indent(&e->out, depth);
    if (values.n) putf(&e->out, "Box2D.CharacterController { %s };\n", values.s);
    else puts_(&e->out, "Box2D.CharacterController;\n");
    free(values.s);
}

// Whether a collider is on the body of `body`'s object: on it, or on one under it with no PurrRigidbody2D of its own
static bool physics2d_shapes_under(const node *n, const node *body)
{
    if (n != body && physics2d_rigidbody(n)) return false;
    if (physics2d_shaped(n)) return true;
    for (int i = 0; i < n->child_count; i++) {
        if (physics2d_shapes_under(n->children[i], body)) return true;
    }
    return false;
}

static void physics2d_write(emitter *e, node *n, const int depth)
{
    if (!physics2d_entity(n)) return;
    const owned *rb = physics2d_rigidbody(n);
    if (!unity_rules_of(&e->p->mappings, "Box2D.Body")) {
        const owned *o = rb;
        for (int at = 0; !o && at < PHYSICS2D_KINDS; at++) {
            const owned **all;
            if (physics_colliders(n, physics2d_kinds[at], &all) > 0) o = all[0];
            free((void *)all);
        }
        if (o && physics_said_here(e, o)) {
            char *object = object_said(e, n);
            say_error_at(e->file->local, 0, 0,
                         "%s has a %s, but the build has no Box2D package. Build with purr unity, which adds "
                         "it, or run `purr add box2d`", object, physics_said_key(physics_kind_named(o->component)));
            e->p->failed = true;
            free(object);
        }
        return;
    }
    const node *body = physics2d_body(n);
    const physics2d_frame frame = physics2d_frame_of(body ? body : n);
    text values = {0};
    puts_(&values, "");
    if (rb) {
        const int type = (int)physics_number(rb, "m_BodyType", 0); // 0 Dynamic, 1 Kinematic, 2 Static
        if (type == 1) puts_(&values, "type = Box2D.BodyType.Kinematic");
        if (type == 2) puts_(&values, "type = Box2D.BodyType.Static");
        const double gravity = physics_number(rb, "m_GravityScale", 1);
        if (gravity != 1) physics_put(&values, "gravityScale", gravity);
        // Unity 6 renamed them: Linear Drag to Linear Damping, Angular Drag to Angular Damping
        const double linear = physics_renamed(rb, "m_LinearDamping", "m_LinearDrag", 0);
        const double angular = physics_renamed(rb, "m_AngularDamping", "m_AngularDrag", 0.05);
        if (linear != 0) physics_put(&values, "linearDamping", linear);
        if (angular != 0) physics_put(&values, "angularDamping", angular);
        // Sleeping Mode: 0 Never Sleep, 1 Start Awake, 2 Start Asleep
        const int sleeping = (int)physics_number(rb, "m_SleepingMode", 1);
        const double slow = sleeping == 0 ? 0 : type == 0 ? physics_sleep_speed(e->p, true) : -1;
        if (slow >= 0) physics_put(&values, "sleepSpeed", slow);
        const long frozen = (long)physics_number(rb, "m_Constraints", 0);
        if (frozen & 4) physics2d_flag(&values, "fixedRotation"); // Freeze Rotation
        if (frozen & 1) physics2d_flag(&values, "lockPositionX"); // Freeze Position X
        if (frozen & 2) physics2d_flag(&values, "lockPositionY"); // ...and Y
        if (physics_number(rb, "m_CollisionDetection", 0) == 1) physics2d_flag(&values, "bullet"); // Continuous
        if (sleeping == 2 && type != 2) physics2d_flag(&values, "asleep");
        if (!physics2d_simulated(rb)) physics2d_flag(&values, "paused"); // Simulated off: out of the physics, as Unity's is
        if (physics_number(rb, "m_Rewind", 0) != 0) physics2d_flag(&values, "rewind");
        indent(&e->out, depth);
        if (values.n) putf(&e->out, "Box2D.Body { %s };\n", values.s);
        else puts_(&e->out, "Box2D.Body;\n");
        if (!body_at_bone(e, n, "Box2D", depth)) { // Under another's object, which code may move (unity_moved.inc)
            body_left_at(e, n, "Box2D", depth);
            if (type != 2) body_shaped_at(e, n, "Box2D", false, depth);
        }
        // Its object's own, which a Static one is told from scenery's by where any code asks (Box2D.OwnBody)
        if (e->p->asks_bodies_2d && (type == 2 || e->p->sets_body_type_2d)) {
            indent(&e->out, depth);
            puts_(&e->out, "Box2D.OwnBody;\n");
        }
        active_body(e, n, depth, "Box2D"); // Out of the physics where its object is off (unity_active.inc)
        // What its class's code sends it to a place with (physics_sent), or any code another's (the facts'
        // "sendsEveryBody2D"), there from the start and set when it's sent
        // ...or what its PurrCharacterController2D moves it by
        const owned *controller = purr_extra_owned(n, &controller_2d_component);
        if (controller || physics_sent(n, PHYSICS2D_TARGET_NEED) || e->p->sends_every_body_2d) {
            indent(&e->out, depth);
            puts_(&e->out, "Box2D.Target;\n");
        }
        if (controller) physics2d_controller_write(e, controller, depth);
        // ...and what it weighs, where its class's code reads or sets its mass or inertia, or any code another's
        if (physics2d_weighed(e, n)) physics2d_weight_put(e, n, rb, &frame, depth);
    } else if (!body) {
        puts_(&values, "type = Box2D.BodyType.Static");
        if (physics2d_no_transform(e, n)) {
            // Where Unity has it in the world, which nothing moves: Box2D's own defaults left out
            if (frame.p[0] != 0 || frame.p[1] != 0) physics2d_put_vector(&values, "position", frame.p);
            if (frame.angle != 0) physics_put(&values, "angle", frame.angle);
        }
        indent(&e->out, depth);
        putf(&e->out, "Box2D.Body { %s };\n", values.s);
        physics_collider_only(e, n, PHYSICS2D_ONLY_NEED, depth);
        active_body(e, n, depth, "Box2D"); // Out of the physics where its object is off (unity_active.inc)
    } else {
        indent(&e->out, depth);
        puts_(&e->out, "Box2D.Part;\n");
        physics_part_hears(e, n, NULL, "Box2D", false, depth, false); // Where its object's scripts hear its touches
        active_body(e, n, depth, "Box2D"); // Its shapes out of the body where its object is off (unity_active.inc)
    }
    free(values.s);
    // What its shapes weigh, where they're a Rigidbody2D's
    const owned *weighs = body ? physics2d_rigidbody(body) : NULL;
    physics2d_weights w = {0};
    if (weighs) physics2d_weigh(body, body, &frame, &w);
    physics2d_collider *all;
    const int count = physics2d_colliders_of(n, &frame, &all);
    bool *written = calloc((size_t)(count > 0 ? count : 1), sizeof *written);
    if (!written) abort();
    physics2d_own(n, all, count, written);
    const owned *mixes = NULL; // Whose material says how they all mix (physics2d_own)
    for (int i = 0; i < count; i++) {
        if (!written[i]) continue;
        physics2d_collider_put(e, n, &all[i], weighs, &w, &frame, true, depth);
        if (!mixes && physics2d_mixed(n, all[i].o) >= 0) mixes = all[i].o;
    }
    if (count > 0) physics2d_mixing(e, n, mixes, depth);
    if (count > 0) physics2d_filter(e, n, depth, physics2d_switch_of(n, &all[0]), all[0].o);
    if (count > 0) physics2d_shape_need_put(e, n, &frame, &all[0], depth);
    bool shaped = false;
    for (int i = 0; i < count; i++) shaped = shaped || written[i];
    if (shaped) made_at(e, n, "Box2D", depth); // The scale its shapes were sized by, where code sets one (unity_physics.inc)
    // A one-way platform's colliders that are Used By Effector: the entity's own shapes are all or none of them
    const owned *platform = physics2d_platform(n);
    if (platform && count > 0 && physics2d_used_by_effector(all[0].o)) physics2d_one_way(e, n, platform, depth);
    physics2d_platform_need_put(e, n, depth); // ...and what code that turns it needs
    for (int i = 0; i < count; i++) {
        if (written[i]) continue;
        physics_part_begin(e, n, all[i].kind, all[i].place, all[i].piece, "Box2D.Part", depth);
        physics_part_mark(e, all[i].collider, all[i].piece > 0 ? all[i].piece - 1 : 0, depth + 1);
        physics2d_piece_put(e, n, all, written, i, depth + 1);
        if (body && body != n) physics_part_hears(e, n, NULL, "Box2D", false, depth + 1, true); // A part's second, or piece
        if (body && body != n) active_body(e, n, depth + 1, "Box2D"); // Out of the body above it where its object is off
        physics2d_collider_put(e, n, &all[i], weighs, &w, &frame, false, depth + 1);
        physics2d_mixing(e, n, all[i].o, depth + 1);
        made_at(e, n, "Box2D", depth + 1);
        physics2d_filter(e, n, depth + 1, physics2d_switch_of(n, &all[i]), all[i].o);
        physics2d_shape_need_put(e, n, &frame, &all[i], depth + 1);
        if (platform && physics2d_used_by_effector(all[i].o)) physics2d_one_way(e, n, platform, depth + 1);
        clip_puts_write(e, n, all[i].o, depth + 1); // What clips set of it (unity_clip_match.inc)
        indent(&e->out, depth);
        puts_(&e->out, "}\n");
    }
    free(written);
    free(all);
    if (rb) physics2d_joints_write(e, n, depth); // Its joints, each an entity under its own (unity_joints2d.inc)
}

// ---------------------------------------------------------------------------
// What the simulation can't carry yet, each said at the object, with what to do (physics_said runs it as it runs
// 3D's physics_unsaid)

// What's said of a TilemapCollider2D or a CompositeCollider2D the simulation leaves out, with what to do, or has from
// an export older than its scene or prefab, in each file that has it, as each has an export of its own; and of its
// material, at its own file. A tilemap merged into a composite is the composite's
#define PHYSICS2D_EXPORTED_MATERIAL "so it uses its Rigidbody2D's material, or Unity's default (0.4 friction, no bounce). Set it to a material in the project"
static const mesh_export *tiles_rest_export(const node *n, const owned *o, physics_kind kind); // What a composite merges besides tiles (unity_tilemaps.inc)
static void physics2d_exported_unsaid(const emitter *e, const node *n)
{
    for (int k = PHYSICS_TILEMAP_2D; k <= PHYSICS_COMPOSITE_2D; k++) {
        const owned *o = physics_owned(n, (physics_kind)k);
        if (!o || !physics2d_exported_on(n, o, (physics_kind)k)) continue;
        if (k == PHYSICS_TILEMAP_2D && physics2d_merged(n, o)) continue;
        char what[160];
        const bool tiles = tiles_collide(n, o, (physics_kind)k);
        const mesh_export *x = tiles ? tiles_rest_export(n, o, (physics_kind)k) : physics2d_export(n, o);
        if (!x && tiles && physics_said_here(e, o)) {
            snprintf(what, sizeof what, "a %s", physics_keys[k]);
            physics2d_material_unsaid(e, n, o, what, PHYSICS2D_EXPORTED_MATERIAL);
        }
        if (!x) continue;
        const char *state = x->state == MESH_MISSING ? "the editor hasn't exported" : "purr can't read as the editor exported";
        if (x->state != MESH_READ && meshes.required) {
            char *object = object_said(e, n);
            say_error_at(e->file->local, 0, 0,
                         "%s has a %s whose shapes %s. Build the game in the editor, then build the player again "
                         "(on a build server, first run the editor with -executeMethod "
                         "PurrNet.Cheetah.Editor.PurrBuild.Batch)", object, physics_keys[k], state);
            free(object);
            meshes.p->failed = true;
            continue;
        }
        if (x->state != MESH_READ) {
            snprintf(what, sizeof what, "a %s whose shapes %s%s", physics_keys[k], state, x->state == MESH_MISSING ? " yet" : "");
            physics_warn(e, n, what, "so it's left out of this build. The editor will export them and rebuild. If you use purr "
                                     "alone, build in the editor first");
            continue;
        }
        if (x->stale) {
            snprintf(what, sizeof what, "a %s whose shapes were exported before its scene or prefab last changed", physics_keys[k]);
            physics_warn(e, n, what, "so the simulation uses the old ones. Build in the editor to update them");
        }
        if (!physics_said_here(e, o)) continue;
        snprintf(what, sizeof what, "a %s", physics_keys[k]);
        physics2d_material_unsaid(e, n, o, what, PHYSICS2D_EXPORTED_MATERIAL);
    }
}

// A 2D collider on a bone that stays where the scene has it: one on a dynamic body under the animator's object, which the
// physics places, or one merged into the composite of a body the bone moves on, whose shapes are its own object's
static void physics2d_bone_unsaid(const emitter *e, const node *n)
{
    const node *a, *b, *body = physics2d_body(n);
    const owned *ao;
    anim_pair *x;
    int bone;
    if (!body || !anim_bone_of(n, &a, &ao, &x, &bone, &b)) return;
    const bool follows = !bone_carries(n, body) || physics_number(physics2d_rigidbody(body), "m_BodyType", 0) != 0;
    bool fixed = false; // Whether the bone is the body's own, or above it: the collider goes nowhere on it
    for (const node *at = body; at && !fixed; at = at->parent) fixed = at == b;
    for (int k = PHYSICS_BOX_2D; k <= PHYSICS_EDGE_2D; k++) {
        const owned **all;
        const int count = physics_colliders(n, (physics_kind)k, &all);
        for (int i = 0; i < count; i++) {
            const owned *o = all[i];
            const bool merged = !fixed && physics2d_merged(n, o);
            if ((follows && !merged) || !physics_said_here(e, o)) continue;
            if (physics_number(o, "m_Enabled", 1) == 0 && !physics2d_switchable(n)) continue;
            char *animator = object_said(e, a);
            text what = {0}, why = {0};
            putf(&what, "a %s on the bone \"%s\" of the PurrAnimator on %s", physics_keys[k], str_to_cstr(x->is->bones.items[bone]), animator);
            if (merged) puts_(&why, "which doesn't follow the bone because it's merged into a CompositeCollider2D. Set its Composite "
                                    "Operation to None (before Unity 6, turn off Used By Composite)");
            else putf(&why, "which doesn't follow the bone because its PurrRigidbody2D (on %s) is Dynamic, so physics moves it. Set its "
                            "Body Type to Kinematic, or move the PurrRigidbody2D to the animator's object or one above it", body->name);
            physics_warn(e, n, what.s, why.s);
            free(animator);
            free(what.s);
            free(why.s);
        }
        free((void *)all);
    }
}

// What the match hasn't of a box's or a polygon's Auto Tiling: said in the collider's own file, and in one whose instance
// draws its sprite at another size
static void physics2d_tiling_unsaid(const emitter *e, const node *n, const owned *o, const physics_kind kind)
{
    const owned *sprite = purr_extra_owned(n, &unitys_sprite);
    const char *changed = get_flat(o, PHYSICS_TILED), *drawn = sprite ? get_flat(sprite, PHYSICS_TILED) : NULL;
    const bool here = (changed && strcmp(changed, e->file->guid) == 0) || (drawn && strcmp(drawn, e->file->guid) == 0);
    if (!here && !physics_said_here(e, o)) return;
    if (kind == PHYSICS_POLYGON_2D && physics2d_tiled(n, o)) {
        physics_warn(e, n, "a PolygonCollider2D with Auto Tiling", "which isn't supported, so its shape isn't tiled or stretched "
                           "with its sprite. Turn Auto Tiling off and draw its path around the whole sprite");
    }
    if (kind != PHYSICS_BOX_2D) return;
    double size[2], offset[2];
    if (!physics2d_box(n, o, size, offset)) {
        physics_warn(e, n, "a BoxCollider2D with Auto Tiling that covers only part of its sprite", "so its shape isn't quite "
                           "Unity's: it's one box, with no gaps between the tiles. Set its Size to the whole sprite's, or turn "
                           "Auto Tiling off and set its Size and Offset yourself");
    }
    if (!physics2d_tiled(n, o) || !codes_size_2d(n)) return;
    // Code that sizes some other object's collider may be of any of them: said of the first in a file
    const bool own = physics2d_needing(n, COLLIDER2D_SIZE_NEED) != NULL;
    if (!own && e->p->tiled_said == e->file) return;
    if (!own) e->p->tiled_said = e->file;
    physics_warn(e, n, own ? "a BoxCollider2D with Auto Tiling whose size your code uses"
                           : "a BoxCollider2D with Auto Tiling whose size your code may use",
                 "so in the match its size is the whole box's, where Unity's is one sprite's. Turn Auto Tiling off and set its "
                 "Size and Offset yourself");
}

static void physics2d_unsaid(const emitter *e, const node *n)
{
    char what[192];
    physics2d_bone_unsaid(e, n);
    physics2d_joints_unsaid(e, n); // Its joints (unity_joints2d.inc)
    physics2d_exported_unsaid(e, n); // Its tilemap's and composite's shapes
    const owned *flat = physics_owned(n, PHYSICS_2D);
    if (flat && physics_said_here(e, flat)) {
        const char *type = get_flat(flat, PHYSICS_TYPE);
        snprintf(what, sizeof what, "%s %s", type[0] && strchr("AEIOU", type[0]) ? "an" : "a", type);
        if (strcmp(type, "TargetJoint2D") == 0) {
            physics_warn(e, n, what, "which isn't supported, so nothing pulls the body to its Target. In a [Simulate] method, "
                                     "use rb.AddForce((target - rb.position) * pull - rb.linearVelocity * damping), or add "
                                     "UnityOnlyPhysics to keep Unity's physics");
        } else if (strcmp(type, "RelativeJoint2D") == 0) {
            physics_warn(e, n, what, "which isn't supported, so the bodies aren't held at their offset. Use a "
                                     "PurrFixedJoint2D (its Frequency makes it soft), or add UnityOnlyPhysics to keep "
                                     "Unity's physics");
        } else if (strstr(type, "Joint")) {
            physics_warn(e, n, what, "which isn't supported yet, so the bodies aren't joined. Add UnityOnlyPhysics to keep "
                                     "Unity's physics");
        } else if (strcmp(type, "PlatformEffector2D") == 0) {
            // Unity's one-way platform, all of which the simulation has (physics2d_one_way, physics2d_filter)
        } else if (strstr(type, "Effector")) {
            // What the simulation's code does in its place: a surface's, on what touches it; the others', on what's in
            // their trigger. A list of GameObjects, as simulated code can keep no list of PurrRigidbody2Ds (PCS0510)
            const bool surface = strcmp(type, "SurfaceEffector2D") == 0;
            const char *does = surface ? "set each one's PurrRigidbody2D's linearVelocity along it"
                               : strcmp(type, "BuoyancyEffector2D") == 0 ? "AddForce up on each one's PurrRigidbody2D, by how deep it is"
                               : strcmp(type, "PointEffector2D") == 0 ? "AddForce on each one's PurrRigidbody2D, toward or away from its point"
                                                                      : "AddForce on each one's PurrRigidbody2D";
            char why[640];
            snprintf(why, sizeof why, "which isn't supported yet, so it has no effect. Instead, add %s to a List<GameObject> in %s, "
                     "remove it in %s, and in a [Simulate] method %s. Or add UnityOnlyPhysics to keep Unity's physics",
                     surface ? "collision.gameObject" : "other.gameObject", surface ? "OnCollisionEnter2D" : "OnTriggerEnter2D",
                     surface ? "OnCollisionExit2D" : "OnTriggerExit2D", does);
            physics_warn(e, n, what, why);
        } else if (strstr(type, "Collider")) {
            physics_warn(e, n, what, "which isn't supported yet, so it's left out of the simulation. Use another 2D collider "
                                     "(box, circle, capsule, polygon or edge), or add UnityOnlyPhysics to keep Unity's "
                                     "physics");
        } else {
            physics_warn(e, n, what, "which isn't supported yet, so it's left out of the simulation. Add UnityOnlyPhysics to "
                                     "keep Unity's physics");
        }
    }
    for (int k = PHYSICS_BOX_2D; k <= PHYSICS_EDGE_2D; k++) {
        const owned **all;
        const int count = physics_colliders(n, (physics_kind)k, &all);
        for (int i = 0; i < count; i++) {
            const owned *o = all[i];
            if (physics_number(o, "m_Enabled", 1) == 0 && !physics2d_switchable(n)) continue;
            if (physics2d_merged(n, o)) continue; // Its shapes are its composite's, said of it (physics2d_exported_unsaid)
            physics2d_tiling_unsaid(e, n, o, (physics_kind)k);
            if (!physics_said_here(e, o)) continue;
            snprintf(what, sizeof what, "a %s", physics_keys[k]);
            physics2d_material_unsaid(e, n, o, what, "so it uses its PurrRigidbody2D's material, or Unity's default (0.4 "
                                                     "friction, no bounce). Set it to a material in the project");
            if (k == PHYSICS_POLYGON_2D) {
                const physics2d_frame b = physics2d_frame_for(n);
                physics2d_pieces pieces;
                const physics2d_cut cut = physics2d_cut_polygon(n, o, &b, &pieces);
                free(pieces.items);
                if (cut == PHYSICS2D_CROSSED) {
                    physics_warn(e, n, "a PolygonCollider2D whose path crosses itself or another", "so parts of it may be "
                                       "left out. Fix its paths so none of them cross");
                } else if (pieces.count == 0) {
                    physics_warn(e, n, "a PolygonCollider2D that fills nothing", "or is under a centimeter wide, so "
                                       "it's left out of the simulation. Give it a path of at least three points with "
                                       "some area");
                }
            }
            if (k == PHYSICS_EDGE_2D && (physics_number(o, "m_UseAdjacentStartPoint", 0) != 0
                                         || physics_number(o, "m_UseAdjacentEndPoint", 0) != 0)) {
                physics_warn(e, n, "an EdgeCollider2D with Use Adjacent Start Point or End Point", "which aren't "
                                   "supported, so bodies can catch on its ends. Turn them off, or add UnityOnlyPhysics to "
                                   "keep Unity's physics");
            }
            // Used By Effector: off beside a PlatformEffector2D, the collider is solid from every side, as Unity's is;
            // the effector's other kinds are said by their own line (an effector uses its object's colliders alone),
            // and with none on the object Unity's collider is an ordinary one, as the simulation's is
            if (physics2d_platform(n) && !physics2d_used_by_effector(o)) {
                snprintf(what, sizeof what, "a %s that isn't Used By Effector beside a PlatformEffector2D", physics_keys[k]);
                physics_warn(e, n, what, "so it's solid from every side. Turn on Used By Effector to make it one-way");
            }
        }
        free((void *)all);
    }
    const owned *rb = physics2d_rigidbody(n);
    if (!rb || !physics_said_here(e, rb)) return;
    const int type = (int)physics_number(rb, "m_BodyType", 0);
    const physics_frame f = physics_frame_of(n);
    if (fabs(f.turn[0]) > 1e-6 || fabs(f.turn[1]) > 1e-6) {
        physics_warn(e, n, "a PurrRigidbody2D on an object rotated around X or Y", "which is lost once the body moves, because 2D "
                           "bodies only rotate around Z. Use SpriteRenderer's Flip, or rotate a child object");
    }
    if (type == 1 && physics_number(rb, "m_UseFullKinematicContacts", 0) != 0) {
        physics_warn(e, n, "a PurrRigidbody2D with Use Full Kinematic Contacts", "which isn't supported, so it only "
                           "collides with dynamic bodies. Turn it off, or add UnityOnlyPhysics to keep Unity's physics");
    }
    if (purr_extra_owned(n, &controller_2d_component)) {
        if (type != 1) {
            physics_warn(e, n, "a PurrCharacterController2D on a PurrRigidbody2D that isn't Kinematic", "so physics moves it too. Set "
                               "the PurrRigidbody2D's Body Type to Kinematic");
        }
        if (!physics2d_shapes_under(n, n)) {
            physics_warn(e, n, "a PurrCharacterController2D and no Collider2D", "so it falls through the ground. Add a "
                               "CapsuleCollider2D or a CircleCollider2D");
        }
    }
    physics2d_material_unsaid(e, n, rb, "a PurrRigidbody2D", "so its colliders use Unity's default (0.4 friction, no "
                                                         "bounce). Set it to a material in the project");
}

// ---------------------------------------------------------------------------
// A field set to a collider

// Whether a field's class is one of Unity's whose entity an object's collider or effector is: `Collider`, `Collider2D`,
// a kind of either, or PlatformEffector2D
static bool collider_named(const char *name)
{
    if (strcmp(name, "Collider") == 0 || strcmp(name, "Collider2D") == 0 || strcmp(name, "PlatformEffector2D") == 0
        || strcmp(name, "CustomCollider2D") == 0)
        return true;
    for (int k = PHYSICS_BOX; k <= PHYSICS_TERRAIN; k++) {
        if (strcmp(name, physics_keys[k]) == 0) return true;
    }
    for (int k = 0; k < PHYSICS2D_KINDS; k++) {
        if (strcmp(name, physics_keys[physics2d_kinds[k]]) == 0) return true;
    }
    return false;
}

// ...and whether the object has one, in the match or not
static bool has_collider(const node *n, const char *name)
{
    const bool any = strcmp(name, "Collider") == 0, flat = strcmp(name, "Collider2D") == 0;
    for (int i = 0; i < n->owned_count; i++) {
        const int kind = physics_kind_named(n->owned[i].component);
        if (kind < 0 || n->owned[i].removed) continue;
        if (any && ((kind >= PHYSICS_BOX && kind <= PHYSICS_TERRAIN) || kind == PHYSICS_CONTROLLER)) return true;
        const char *type = kind == PHYSICS_2D ? get_flat(&n->owned[i], PHYSICS_TYPE) : physics_keys[kind];
        if (type && (strcmp(type, name) == 0 || (flat && strstr(type, "Collider2D")))) return true;
    }
    return false;
}

// The kinds of collider the object has, by each name a field may ask for one by (collider_named): how many, into `names`
static int colliders_had(const node *n, const char *names[COLLIDER_NAMES])
{
    static const char *const others[] = {"Collider", "Collider2D", "PlatformEffector2D", "CustomCollider2D"};
    _Static_assert(sizeof others / sizeof others[0] + PHYSICS_TERRAIN - PHYSICS_BOX + 1 + sizeof physics2d_kinds / sizeof physics2d_kinds[0] <= COLLIDER_NAMES,
                   "COLLIDER_NAMES has room for them all");
    int count = 0;
    for (size_t i = 0; i < sizeof others / sizeof others[0]; i++) {
        if (has_collider(n, others[i])) names[count++] = others[i];
    }
    for (int k = PHYSICS_BOX; k <= PHYSICS_TERRAIN; k++) {
        if (has_collider(n, physics_keys[k])) names[count++] = physics_keys[k];
    }
    for (int k = 0; k < PHYSICS2D_KINDS; k++) {
        if (has_collider(n, physics_keys[physics2d_kinds[k]])) names[count++] = physics_keys[physics2d_kinds[k]];
    }
    return count;
}

// The value of a field set to the collider `part` of the object `n`, where that isn't the object's entity (then false,
// and it is written as any reference to the object is): the part it is baked as (physics_part_name), or none where the
// simulation hasn't it, so that a change of it is said and no other collider of the object's takes it
static bool put_collider(const emitter *e, const node *n, const map_component *part, text *t)
{
    const int kind = part ? physics_kind_named(part) : -1;
    if (!n || (!n->emitted && n != e->root) || !(physics_shape_kind(kind) || kind == PHYSICS_TILEMAP_2D || kind == PHYSICS_COMPOSITE_2D)) return false;
    char name[96] = "";
    bool own = false;
    if (kind >= PHYSICS_BOX && kind <= PHYSICS_TERRAIN) {
        physics_laid *all;
        const int count = physics_entity(n) ? physics_lay(n, &all) : 0;
        for (int i = 0; i < count; i++) {
            if (all[i].o->component != part) continue;
            own = all[i].own;
            if (!own) physics_part_name(n, all[i].kind, all[i].place, 0, name, sizeof name);
        }
        if (count) free(all);
    } else if (physics2d_entity(n)) {
        const physics2d_frame b = physics2d_frame_for(n);
        physics2d_collider *all;
        const int count = physics2d_colliders_of(n, &b, &all);
        bool *mine = calloc((size_t)(count > 0 ? count : 1), sizeof *mine);
        if (!mine) abort();
        physics2d_own(n, all, count, mine);
        for (int i = count - 1; i >= 0; i--) { // (its first shape's last)
            if (all[i].o->component != part) continue;
            own = mine[i];
            if (!own) physics_part_name(n, all[i].kind, all[i].place, all[i].piece, name, sizeof name);
        }
        free(mine);
        free(all);
    }
    if (own) return false;
    if (!name[0]) {
        puts_(t, "default");
        return true;
    }
    char *path = path_to(e, n);
    putf(t, "%s%s%s", path ? path : "", path ? "." : "", name);
    free(path);
    return true;
}

// ---------------------------------------------------------------------------
// The project's Physics 2D settings

// With Box2D in the build, Physics 2D's gravity, Bounce Threshold (Velocity Threshold before Unity 6), Max Rotation
// Speed and Max Translation Speed as the match starts, into what the project's settings say of it (physics_project_source). The simulation's 2D queries are
// as Unity's with Queries Hit Triggers and Queries Start In Colliders on, their defaults: a project that turned either
// off is told, where its simulated code asks
static void physics2d_settings(const project *p, text *t)
{
    if (!unity_rules_of(&p->mappings, "Box2D.Body")) return;
    physics_settings_unread(p, "Physics2DSettings.asset", PHYSICS_DEFAULTS);
    yaml_file file;
    const yaml_node *settings = physics_settings_read(p, "Physics2DSettings.asset", &file);
    const yaml_node *gravity = yaml_get(settings, "m_Gravity");
    const double g[3] = {yaml_number(gravity, "x", 0), yaml_number(gravity, "y", -9.81), 0};
    const double bounce = yaml_get(settings, "m_BounceThreshold") ? yaml_number(settings, "m_BounceThreshold", 1)
                                                                  : yaml_number(settings, "m_VelocityThreshold", 1);
    const double turns = yaml_number(settings, "m_MaxRotationSpeed", 360), goes = yaml_number(settings, "m_MaxTranslationSpeed", 100);
    const bool hit_triggers = yaml_number(settings, "m_QueriesHitTriggers", 1) != 0;
    const bool start_inside = yaml_number(settings, "m_QueriesStartInColliders", 1) != 0;
    project_settings_said(p, settings, true); // (unity_settings.inc)
    if (settings) yaml_free(&file);
    if (!hit_triggers || !start_inside) {
        // Each query it lowers asks through UnityQueryFilter2D (Lowerer.Unity.Physics2D.Queries.cs)
        const bool asks = csharp_says(p, (const char *const[]){"UnityQueryFilter2D(", NULL});
        if (asks && !hit_triggers) {
            say_warning_at("ProjectSettings/Physics2DSettings.asset", 0, 0, "Queries Hit Triggers is off, but simulated 2D "
                           "queries still hit triggers. Put triggers on a layer those queries mask out, or turn the "
                           "setting on (Project Settings > Physics 2D)");
        }
        if (asks && !start_inside) {
            say_warning_at("ProjectSettings/Physics2DSettings.asset", 0, 0,
                           "Queries Start In Colliders is off, but simulated "
                           "2D rays and casts still hit a collider they start in. Mask out that collider's layer, or "
                           "turn the setting on (Project Settings > Physics 2D)");
        }
    }
    puts_(t, "\nnamespace UnityEngine\n{\n    // Physics 2D's Gravity, Bounce Threshold and Max Rotation Speed (ProjectSettings/Physics2DSettings.asset), "
             "as the\n    // match starts: code that sets one goes over it\n"
             "    event(EarlySpawned) ProjectPhysics2D(with Main, mut Box2D.Physics physics)\n    {\n        physics.gravity = ");
    put_vector(t, "float2", 2, g);
    puts_(t, ";\n        physics.bounceSpeed = ");
    number(t, bounce);
    puts_(t, ";\n        physics.engineTurnLimit = ");
    number(t, turns <= 0.0001 ? 0.0001 : turns <= NO_TOP_SPIN ? turns : NO_TOP_SPIN); // (as Unity takes it)
    // Max Translation Speed is how far one goes in a step: at Unity's 100 that's past Box2D's own 400 meters a second
    if (fabs(goes - 100) > 1e-3) {
        puts_(t, ";\n        physics.engineSpeedLimit = ");
        number(t, goes <= 0.0001 ? 0.0001 : goes <= NO_TOP_SPIN ? goes : NO_TOP_SPIN);
    }
    puts_(t, ";\n    }\n}\n");
}

// Physics2D's statics that the match keeps, after `before` (malloc'd, or NULL; taken), by what the game's C# does: the
// singleton a method that does is handed, as a simulated class's statics are, and the systems that tell Box2D of them
// before each step. Where it ignores pairs of colliders or asks of them (the facts' "ignoresCollisions2D":
// Physics2D.IgnoreCollision, GetIgnoreCollision), the pairs (Box2D.IgnorePairs); where it changes Physics 2D's Layer
// Collision Matrix ("layerMatrix2DSet": IgnoreLayerCollision, SetLayerCollisionMask), the matrix's rows, the project's
// until the code first changes them (Box2D.UseLayerMatrix). A game whose C# does neither has none of it. The lowering
// writes the same text where the C# is a folder's (Lowerer.Unity.Physics2D.LayerMatrix.cs, Physics2DStaticsText):
// change both together. The systems are inside Box2D's stage, and written above the game's own, as Unity.purr is given
// purr before the game's lowered C# (unity_assets_read): one below them would order a system of the game's that asks
// the physics before itself, between Box2D's Enter and the step, where Leave writes over the speeds it sets.
static char *physics2d_statics(const project *p, char *before)
{
    const bool ignores = p->ignores_2d, live = p->layers_live_2d;
    if (!ignores && !live) return before;
    text t = {0};
    puts_(&t, before ? before : "");
    free(before);
    if (ignores && live)
        puts_(&t, "\n// Physics2D's statics that the match keeps, as a simulated class's are: the pairs of colliders the code said never\n"
                  "// touch (Physics2D.IgnoreCollision), Physics 2D's Layer Collision Matrix as the code changes it\n"
                  "// (Physics2D.IgnoreLayerCollision, SetLayerCollisionMask), and each as the last step had it\n");
    else if (ignores)
        puts_(&t, "\n// Physics2D's statics that the match keeps, as a simulated class's are: the pairs of colliders the code said never\n"
                  "// touch (Physics2D.IgnoreCollision), and those the last step had\n");
    else
        puts_(&t, "\n// Physics2D's statics that the match keeps, as a simulated class's are: Physics 2D's Layer Collision Matrix as the\n"
                  "// code changes it (Physics2D.IgnoreLayerCollision, SetLayerCollisionMask), and as the last step had it\n");
    puts_(&t, "namespace UnityEngine\n{\n    singleton Physics2DStatics\n    {\n");
    if (ignores) puts_(&t, "        List<Box2D.IgnoredPair> ignored;\n        List<Box2D.IgnoredPair> applied;\n");
    if (live) puts_(&t, "        List<int> layerRows;\n        List<int> layerRowsApplied;\n");
    puts_(&t, "    }\n");
    if (ignores)
        puts_(&t, "\n"
                  "    // ...which Box2D is told before each step (Box2D.IgnorePairs)\n"
                  "    [Stage(Box2D.PhysicsStages.Step, 19)]\n"
                  "    system IgnoredPairs2D(mut Physics2DStatics statics, mut Box2D.Physics physics, World world)\n"
                  "    {\n"
                  "        Box2D.IgnorePairs(physics, world, statics.ignored, statics.applied);\n"
                  "    }\n");
    if (live)
        puts_(&t, "\n"
                  "    // The matrix's rows, each a bit for each layer that layer's 2D colliders meet: the project's\n"
                  "    // (UnityEngine.LayerMatrix2D) until the code first changes them\n"
                  "    void ReadyLayerRows2D(mut Physics2DStatics statics)\n"
                  "    {\n"
                  "        if (statics.layerRows.count == 32)\n"
                  "        {\n"
                  "            return;\n"
                  "        }\n"
                  "        statics.layerRows.Clear();\n"
                  "        statics.layerRowsApplied.Clear();\n"
                  "        for (int i = 0; i < 32; i++)\n"
                  "        {\n"
                  "            statics.layerRows.Add(UnityEngine.LayerMatrix2D.COLLIDES[i]);\n"
                  "            statics.layerRowsApplied.Add(UnityEngine.LayerMatrix2D.COLLIDES[i]);\n"
                  "        }\n"
                  "    }\n"
                  "\n"
                  "    // ...which Box2D is told before each step (Box2D.UseLayerMatrix)\n"
                  "    [Stage(Box2D.PhysicsStages.Step, 19)]\n"
                  "    system LayerRows2D(mut Physics2DStatics statics, mut Box2D.Physics physics)\n"
                  "    {\n"
                  "        ReadyLayerRows2D(statics);\n"
                  "        Box2D.UseLayerMatrix(physics, statics.layerRows, statics.layerRowsApplied);\n"
                  "    }\n");
    puts_(&t, "}\n");
    return t.s;
}
