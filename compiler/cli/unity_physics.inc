// The package's bodies, wheels and joints and Unity's own colliders as the simulation's physics.
// They are mapped as completely as they can be, and the body is the package's own component, so that Unity's
// physics is left alone. Every
// PurrRigidbody, joint of the package's and collider of Unity's in a baked scene or prefab is the simulation's, baked
// into the Box3D package's components, but those on an object with UnityOnlyPhysics or a Rigidbody of Unity's own, or
// under one, which stay Unity's physics'.
//
// Included by unity_assets.c, whose types and helpers it uses: its reading (physics_read) runs as an asset is
// expanded, after the Purr components, and its writing (physics_write) as an entity is.

// The kinds read, by the key Unity writes each under (a document's one key: "Rigidbody:"). Unity's class IDs are
// not used: the key is what a file says, in every editor.
typedef enum physics_kind {
    PHYSICS_RIGIDBODY,
    PHYSICS_BOX,
    PHYSICS_SPHERE,
    PHYSICS_CAPSULE,
    PHYSICS_MESH,
    PHYSICS_TERRAIN,
    PHYSICS_WHEEL,
    PHYSICS_CONTROLLER,
    PHYSICS_HINGE,
    PHYSICS_FIXED,
    PHYSICS_SPRING,
    PHYSICS_CHARACTER_JOINT,
    PHYSICS_CONFIGURABLE,
    PHYSICS_ARTICULATION,
    PHYSICS_CLOTH,
    PHYSICS_CONSTANT_FORCE,
    // Unity's 2D physics, the Box2D package's (unity_physics2d.inc)
    PHYSICS_RIGIDBODY_2D,
    PHYSICS_BOX_2D,
    PHYSICS_CIRCLE_2D,
    PHYSICS_CAPSULE_2D,
    PHYSICS_POLYGON_2D, // Cut into convex pieces (unity_physics2d.inc)
    PHYSICS_EDGE_2D,    // A segment between each two points
    PHYSICS_HINGE_2D,   // Its joints, each a joint of its own (unity_joints2d.inc)
    PHYSICS_FIXED_2D,
    PHYSICS_DISTANCE_2D,
    PHYSICS_SPRING_2D,
    PHYSICS_SLIDER_2D,
    PHYSICS_WHEEL_2D,
    PHYSICS_FRICTION_2D,
    PHYSICS_TILEMAP_2D,   // Its shapes as the editor exported them (unity_physics2d.inc, physics2d_exported)
    PHYSICS_COMPOSITE_2D, // ...and a composite's, which merges the colliders it names
    PHYSICS_2D,       // Any other of Unity's 2D physics components: its key is kept as the flat PHYSICS_TYPE
    PHYSICS_UNITY_ONLY, // The package's UnityOnlyPhysics (a MonoBehaviour of PURR_UNITY_ONLY_PHYSICS_GUID)
    PHYSICS_UNITYS_BODY, // A Rigidbody or a Rigidbody2D of Unity's own: Unity's physics', with what is under it; its key
                         // is kept as the flat PHYSICS_TYPE
    PHYSICS_UNITYS_WHEEL, // A WheelCollider of Unity's own, which the match hasn't: the match's is the package's
    PHYSICS_KINDS
} physics_kind;

static const char *const physics_keys[PHYSICS_KINDS] = {
    "Rigidbody",      "BoxCollider",       "SphereCollider",  "CapsuleCollider", "MeshCollider",   "TerrainCollider",
    "WheelCollider",  "CharacterController", "HingeJoint",    "FixedJoint",      "SpringJoint",    "CharacterJoint",
    "ConfigurableJoint", "ArticulationBody", "Cloth",         "ConstantForce",   "Rigidbody2D",    "BoxCollider2D",
    "CircleCollider2D", "CapsuleCollider2D", "PolygonCollider2D", "EdgeCollider2D", "HingeJoint2D", "FixedJoint2D",
    "DistanceJoint2D", "SpringJoint2D", "SliderJoint2D", "WheelJoint2D", "FrictionJoint2D", "TilemapCollider2D", "CompositeCollider2D", "Physics2D", "UnityOnlyPhysics",
    "UnitysBody", "UnitysWheel"};

// The components a GameObject's slots (owned) hold them as: one of each kind (and of a collider's, more: physics_more),
// with no fields of a shape, its values as Unity's property paths have them ("m_Size.x"), which a prefab instance's
// changes name too
static map_component physics_components[PHYSICS_KINDS];

#define PHYSICS_TYPE "@type"   // A 2D component's key, as the bake names it, and the key of a body or a wheel of Unity's own
#define PHYSICS_TWIN "@twin"   // The package's class one of its own was read from ("PurrRigidbody"), which the record lists it by
#define PHYSICS_FROM "@from"   // The GUID of the file whose document it is: what it's said of there, and only there
#define PHYSICS_TILED "@tiled" // The GUID of the last file whose instance changed what Auto Tiling makes a 2D collider of, on it or its SpriteRenderer
#define PHYSICS_TWICE "@twice" // "1" where the object has two of a kind that isn't a shape: the first in the Inspector is read

// A kind's name as a message says it: the package's class where the match's is one (PurrRigidbody, PurrHingeJoint)
static const char *physics_said_key(const int kind)
{
    const char *twin = purr_twin_of(physics_keys[kind]);
    return twin ? twin : physics_keys[kind];
}

static void physics_kinds_named(void)
{
    if (physics_components[0].name) return;
    for (int k = 0; k < PHYSICS_KINDS; k++) physics_components[k].name = (char *)physics_keys[k];
}

// Use the same keys as the full bake. Unity's own bodies and joints have a Cheetah twin.
static bool is_3d_physics_header(const char *line, const size_t len)
{
    for (int k = 0; k < PHYSICS_RIGIDBODY_2D; k++) {
        const char *key = physics_keys[k];
        if (key[0] == line[0] && strlen(key) == len && !memcmp(key, line, len)) return !purr_twin_of(key);
    }
    return false;
}

// Whether a document's key is one of Unity's 2D physics components: Rigidbody2D, BoxCollider2D, HingeJoint2D,
// AreaEffector2D...
static bool physics_2d(const char *type)
{
    const size_t n = strlen(type);
    return n > 2 && strcmp(type + n - 2, "2D") == 0
           && (strstr(type, "Rigidbody") || strstr(type, "Collider") || strstr(type, "Joint") || strstr(type, "Effector"));
}

// The kind of a document of Unity's, or -1 for none of physics. The match's body, wheel and joints are the package's own
// components (a MonoBehaviour of a script of purr_twins: PurrRigidbody, PurrHingeJoint, PurrRigidbody2D...), each the
// kind named as Unity's of its name: its fields are saved under the names Unity saves that kind's (m_Mass,
// m_LinearDamping, m_IsKinematic...). Unity's physics has no body for its object. Unity's own Rigidbody and Rigidbody2D
// are Unity's physics' (PHYSICS_UNITYS_BODY), its own WheelCollider is said where the match's body would have it
// (PHYSICS_UNITYS_WHEEL), and its own joints, which are only ever on such a body's object, are none of the bake's.
static int physics_kind_of(const yaml_document *d)
{
    if (!d->type) return -1;
    const char *type = d->type;
    if (d->class_id == UNITY_MONO_BEHAVIOUR) {
        char guid[33];
        yaml_reference(yaml_get(d->body, "m_Script"), guid);
        if (strcmp(guid, PURR_UNITY_ONLY_PHYSICS_GUID) == 0) return PHYSICS_UNITY_ONLY;
        type = purr_twin_scripted(guid);
        if (!type) return -1;
    } else if (purr_twin_named(type)) {
        type = purr_twin_named(type); // By its class's name (`purr unity --kinds`)
    } else if (purr_twin_of(type)) {
        if (strcmp(type, physics_keys[PHYSICS_WHEEL]) == 0) return PHYSICS_UNITYS_WHEEL;
        return strcmp(type, "Rigidbody") == 0 || strcmp(type, "Rigidbody2D") == 0 ? PHYSICS_UNITYS_BODY : -1;
    }
    for (int k = 0; k < PHYSICS_2D; k++) {
        if (strcmp(type, physics_keys[k]) == 0) return k;
    }
    return physics_2d(type) ? PHYSICS_2D : -1;
}

static void animator_bone(emitter *e, const node *n, const owned *o, physics_kind kind, const node *body, int depth,
                          const char *others); // (unity_animators.inc)
typedef struct physics_placed physics_placed;
// A shape as physics_shape has it: a box's size, or a sphere's or a capsule's radius and a capsule's height
typedef struct part_size {
    double box[3], radius, height;
} part_size;
static void part_at(emitter *e, const node *n, const node *body, const char *shape, const physics_placed *placed, const part_size *size,
                    int depth); // (unity_moved.inc)
static bool codes_size(const node *n);
static bool bone_leads(const node *n, const node *body);
static void part_sizes(emitter *e, const owned *o, physics_kind kind, bool follows, int depth);
static bool resizes(const node *n);
static bool moved_by_code(const node *n, bool scale);
static bool bone_goes(const node *n);
static bool physics2d_on_bone(const node *n);
static bool scenery_moves(const node *n);
static void character_resizes(emitter *e, const node *n, int depth);
static void wheel_resizes(emitter *e, const node *n, const node *body, int depth);
static void body_left_at(emitter *e, const node *n, const char *package, int depth);
static bool body_at_bone(emitter *e, const node *n, const char *package, int depth);
static void body_shaped_at(emitter *e, const node *n, const char *package, bool still, int depth);

// Where `component` is among its GameObject's in the Inspector (the document's m_Component), or -1
static int physics_place(const yaml_document *game_object, const int64_t component)
{
    const yaml_node *list = game_object ? yaml_get(game_object->body, "m_Component") : NULL;
    for (int i = 0; list && list->kind == YAML_SEQ && i < list->count; i++) {
        char unused[33];
        if (yaml_reference(yaml_get(list->items[i], "component"), unused) == component) return i;
    }
    return -1;
}

// Whether the component `file_id` of the file `guid`, the second of `c`'s kind read of `n`, comes before the one read
// first in the Inspector, and is the one read: the file's documents are in the order of their numbers, not the
// Inspector's. One a prefab instance adds comes after the prefab's own. Read only of an object with two of a kind
// that isn't a shape (a shape's each are read: physics_more).
static bool physics_first_in_inspector(const yaml_file *f, const char *guid, node *n, const map_component *c,
                                       const int64_t file_id)
{
    ident *kept = NULL;
    int64_t game_object = 0;
    for (int i = 0; i < n->id_count; i++) {
        ident *id = &n->ids[i];
        if (strcmp(id->guid, guid) != 0) {
            if (id->what == 3 && id->component == c) return false; // The prefab's, and this one an instance's
            continue;
        }
        if (id->what == 0) game_object = id->file_id;
        else if (id->what == 3 && id->component == c) kept = id;
    }
    const yaml_document *g = game_object ? document(f, game_object) : NULL;
    const int at = physics_place(g, file_id), before = kept ? physics_place(g, kept->file_id) : -1;
    if (at < 0 || before < 0 || at > before) return false;
    kept->file_id = 0; // The one read first is read of nothing since: an instance's change to it changes nothing
    return true;
}

// ---------------------------------------------------------------------------
// Several colliders of a kind on one object: each is read into a slot of its own, the first of a kind as
// physics_components' and each after it as a component of the kind's more (physics_more), so that its values, its ID
// and an instance's changes and removal of it are its own. Their order is the Inspector's (PHYSICS_PLACE): the first
// is the object's shape, and each after it one more part of the body, an entity of its own (physics_write).

#define PHYSICS_PLACE "@place" // Where it is among its object's components in the Inspector

static bool physics_shape_kind(const int kind)
{
    return (kind >= PHYSICS_BOX && kind <= PHYSICS_TERRAIN) || (kind >= PHYSICS_BOX_2D && kind <= PHYSICS_EDGE_2D);
}

// A MeshCollider's, from the mesh the editor exported, and a TerrainCollider's, from its terrain (unity_meshes.inc)
static bool mesh_carried(const node *n, const owned *o);
static void mesh_unsaid(const emitter *e, const node *n);
static void mesh_shape(emitter *e, const node *n, const owned *o, const node *body, bool mass, bool solid, int depth);
static bool terrain_carried(const node *n, const owned *o);
static void terrain_unsaid(const emitter *e, const node *n);
static void terrain_shape(emitter *e, const node *n, const owned *o, int depth);

// The kinds an object has several of, each read: the shapes, and the joints (unity_joints.inc), each a joint of its own
static bool joint_kind(int kind);

static bool physics_several(const int kind)
{
    return physics_shape_kind(kind) || joint_kind(kind);
}

static map_component **physics_more[PHYSICS_KINDS];
static int physics_more_count[PHYSICS_KINDS], physics_more_capacity[PHYSICS_KINDS];

// The component the `index`th more collider of a shape's kind on an object is read as: made the first time one is,
// and the same for every object since
static const map_component *physics_more_of(const physics_kind kind, const int index)
{
    const int k = kind;
    while (physics_more_count[k] <= index) {
        grow((void **)&physics_more[k], &physics_more_capacity[k], physics_more_count[k], sizeof *physics_more[k]);
        map_component *c = grab(sizeof *c);
        c->name = (char *)physics_keys[kind];
        physics_more[k][physics_more_count[k]++] = c;
    }
    return physics_more[k][index];
}

// The kind of Unity's physics a component read is, -1 for none
static int physics_kind_named(const map_component *c)
{
    if (c >= physics_components && c < physics_components + PHYSICS_KINDS) return (int)(c - physics_components);
    for (int k = 0; k < PHYSICS_KINDS; k++) {
        for (int i = 0; i < physics_more_count[k]; i++) {
            if (physics_more[k][i] == c) return k;
        }
    }
    return -1;
}

static bool physics_component(const map_component *c)
{
    return physics_kind_named(c) >= 0 || c == &animator_component || c == &mesh_collider_component
           || c == &chunk_viewer_component || c == &car_component || c == &controller_2d_component || c == &agent_component || c == &obstacle_component || link_component(c) || c == &tilemap_component || c == &grid_component
           || navmesh_place(c) >= 0 // (each baked like physics)
           || animated_component(c) || c == &unitys_sprite; // (and these three not at all)
}

// A reference at `path` to an object kept in the file itself (`{fileID: N}`, no GUID: a mesh ProBuilder made, or one a
// script made and the scene saved) as one to that object of the file `guid`, which the editor exports as it does an
// asset's
static void physics_kept_in(owned *o, const char *path, const char *guid)
{
    char at[256];
    snprintf(at, sizeof at, "%s.fileID", path);
    const char *id = get_flat(o, at);
    if (!id || strtoll(id, NULL, 10) == 0) return;
    snprintf(at, sizeof at, "%s.guid", path);
    const char *own = get_flat(o, at);
    if (!own || !own[0]) set_flat(o, at, guid);
}

// The file's documents of Unity's physics, each into a slot of its object's: what Unity serialized of it, by property
// path. A scene's own document of an instance's object (a component added to it) is its object's as a Purr
// component's is.
static void physics_read(struct expansion *x)
{
    physics_kinds_named();
    const yaml_file *f = x->f;
    for (int i = 0; i < f->count; i++) {
        const yaml_document *d = &f->documents[i];
        if (d->stripped) continue;
        const int kind = physics_kind_of(d);
        if (kind < 0) continue;
        char unused[33];
        const int64_t game_object = yaml_reference(yaml_get(d->body, "m_GameObject"), unused);
        node *n = node_of(x, game_object);
        if (!n) continue;
        const map_component *c = &physics_components[kind];
        if (kind == PHYSICS_UNITYS_BODY) {
            // Nothing of it is baked: that it is there keeps its object's physics Unity's, and whether Unity's physics
            // moves it is said where the match places the object too (physics_unitys_said)
            const int at = owned_slot(n, c); // (which may move the object's slots)
            owned *kept = &n->owned[at];
            kept->removed = false;
            flatten(kept, "m_IsKinematic", yaml_get(d->body, "m_IsKinematic"));
            flatten(kept, "m_BodyType", yaml_get(d->body, "m_BodyType"));
            set_flat(kept, PHYSICS_TYPE, d->type);
            set_flat(kept, PHYSICS_FROM, x->file->guid);
            add_id_indexed(x, n, x->file->guid, d->file_id, 3, c);
            continue;
        }
        bool second = false;
        int slots = 0;
        for (int k = 0; k < n->owned_count; k++) {
            if (physics_kind_named(n->owned[k].component) != kind) continue;
            slots++;
            second |= !n->owned[k].removed;
        }
        if (second && physics_several(kind)) {
            c = physics_more_of((physics_kind)kind, slots - 1); // One more of the kind: read, and simulated
        } else if (second && !physics_first_in_inspector(f, x->file->guid, n, c, d->file_id)) {
            // The other comes first in the Inspector, and is the one read: this one's values and changes are read of
            // nothing
            set_flat(&n->owned[owned_slot(n, c)], PHYSICS_TWICE, "1");
            continue;
        }
        const int slot = owned_slot(n, c);
        owned *o = &n->owned[slot];
        o->removed = false;
        const yaml_node *body = d->body;
        for (int k = 0; body && body->kind == YAML_MAP && k < body->count; k++) {
            const char *key = body->keys[k];
            if (strcmp(key, "m_GameObject") == 0 || strcmp(key, "m_CorrespondingSourceObject") == 0
                || strcmp(key, "m_PrefabInstance") == 0 || strcmp(key, "m_PrefabAsset") == 0)
                continue;
            flatten(o, key, body->items[k]);
        }
        set_flat(o, PHYSICS_FROM, x->file->guid);
        if (kind == PHYSICS_MESH) physics_kept_in(o, "m_Mesh", x->file->guid);
        if (kind == PHYSICS_2D || kind == PHYSICS_UNITYS_WHEEL) set_flat(o, PHYSICS_TYPE, d->type);
        if (d->class_id == UNITY_MONO_BEHAVIOUR && kind != PHYSICS_UNITY_ONLY) {
            char script[33];
            yaml_reference(yaml_get(body, "m_Script"), script);
            const char *twin = purr_twin_class(script);
            if (twin) set_flat(o, PHYSICS_TWIN, twin);
        }
        if (second && !physics_several(kind)) set_flat(o, PHYSICS_TWICE, "1");
        // A joint's Connected Body (a 2D joint's Connected Rigid Body): the object of the Rigidbody it names, once every
        // object of the file is read
        if (joint_kind(kind)) {
            const char *connected = kind >= PHYSICS_HINGE_2D ? "m_ConnectedRigidBody" : "m_ConnectedBody";
            component_reference(x, n, slot, connected, yaml_get(body, connected));
        }
        if (kind == PHYSICS_WHEEL) component_reference(x, n, slot, "m_WheelMesh", yaml_get(body, "m_WheelMesh"));
        // Its place in the Inspector: one added to an instance's object (whose document here is stripped, with no
        // components listed) after the prefab's own
        const int at = physics_place(document(f, game_object), d->file_id);
        char place[32];
        snprintf(place, sizeof place, "%d", at >= 0 ? at : 1000000 + i);
        set_flat(o, PHYSICS_PLACE, place);
        add_id_indexed(x, n, x->file->guid, d->file_id, 3, c);
    }
}

static bool physics2d_tiles(const owned *o, const char *path);

// A prefab instance's change of one of them, by its property path: an object's reference is kept as its GUID and ID (0 for
// None); a MeshCollider's mesh kept in the instance's own file (`file`), as that file's
static void physics_modified(owned *o, const char *path, const char *value, const yaml_node *reference, const char *file)
{
    const char *was = get_flat(o, path);
    if (physics2d_tiles(o, path) && !(was && strcmp(was, value) == 0)) set_flat(o, PHYSICS_TILED, file);
    char guid[33], at[512], number[32];
    const int64_t id = yaml_reference(reference, guid);
    snprintf(at, sizeof at, "%s.fileID", path);
    if (!id && !guid[0] && !get_flat(o, at)) { // No reference
        set_flat(o, path, value);
        return;
    }
    snprintf(number, sizeof number, "%lld", (long long)id);
    set_flat(o, at, number);
    snprintf(at, sizeof at, "%s.guid", path);
    set_flat(o, at, id && !guid[0] && strcmp(path, "m_Mesh") == 0 && physics_kind_named(o->component) == PHYSICS_MESH ? file : guid);
}

static const owned *physics_owned(const node *n, const physics_kind kind)
{
    if (!physics_components[0].name) return NULL;
    for (int i = 0; i < n->owned_count; i++) {
        if (n->owned[i].component == &physics_components[kind] && !n->owned[i].removed) return &n->owned[i];
    }
    return NULL;
}

static double physics_number(const owned *o, const char *path, const double otherwise)
{
    const char *v = o ? get_flat(o, path) : NULL;
    return v && v[0] ? strtod(v, NULL) : otherwise;
}

// The colliders of a shape's kind an object has (`kind`), in the order of the Inspector, into `out` (freed by the
// caller): how many
static int physics_colliders(const node *n, const physics_kind kind, const owned ***out)
{
    *out = NULL;
    int count = 0, capacity = 0;
    if (!physics_components[0].name) return 0;
    for (int i = 0; i < n->owned_count; i++) {
        const owned *o = &n->owned[i];
        if (o->removed || physics_kind_named(o->component) != (int)kind) continue;
        grow((void **)out, &capacity, count, sizeof **out);
        // Kept in order as each comes: a few at most
        int at = count++;
        const double place = physics_number(o, PHYSICS_PLACE, 0);
        while (at > 0 && physics_number((*out)[at - 1], PHYSICS_PLACE, 0) > place) {
            (*out)[at] = (*out)[at - 1];
            at--;
        }
        (*out)[at] = o;
    }
    return count;
}

// Unity 6 renamed some (m_Drag to m_LinearDamping): the first of the two names a file has
static double physics_renamed(const owned *o, const char *now, const char *before, const double otherwise)
{
    return o && get_flat(o, now) ? physics_number(o, now, otherwise) : physics_number(o, before, otherwise);
}

// The object's Rigidbody or Rigidbody2D of Unity's own, which keeps its physics Unity's; NULL for none. The Rigidbody2D
// Unity requires beside a CompositeCollider2D, and won't let be removed, isn't one where it says nothing of who moves the
// object: a Static one moves nothing, so a level of tiles merged by one is the match's static scenery, as an object with
// no Rigidbody2D is; and beside a PurrRigidbody2D the object is that one's, whatever Unity's Body Type
static const owned *physics_unitys_own(const node *n)
{
    const owned *o = physics_owned(n, PHYSICS_UNITYS_BODY);
    const char *type = o ? get_flat(o, PHYSICS_TYPE) : NULL;
    if (type && strcmp(type, "Rigidbody2D") == 0 && physics_owned(n, PHYSICS_COMPOSITE_2D)
        && (physics_number(o, "m_BodyType", 0) == 2 || physics_owned(n, PHYSICS_RIGIDBODY_2D)))
        return NULL;
    return o;
}

// Whether the object or one above it has UnityOnlyPhysics, or a Rigidbody or Rigidbody2D of Unity's own: its physics
// is Unity's own, and so is everything's under it. Unity's physics moves a body of its own with the colliders on it and
// under it, which the match can't have too; the match's body is the package's (PurrRigidbody, PurrRigidbody2D)
static bool physics_unity_only(const node *n)
{
    for (const node *at = n; at; at = at->parent) {
        if (physics_owned(at, PHYSICS_UNITY_ONLY) || physics_unitys_own(at)) return true;
    }
    return false;
}

// ...and the object whose Rigidbody of Unity's own keeps it so, where no UnityOnlyPhysics does: NULL for any other
static const node *physics_unitys_body(const node *n)
{
    const node *by = NULL;
    for (const node *at = n; at; at = at->parent) {
        if (physics_owned(at, PHYSICS_UNITY_ONLY)) return NULL;
        if (!by && physics_unitys_own(at)) by = at;
    }
    return by;
}

// ---------------------------------------------------------------------------
// Where a collider is, as Unity has it

// An object's placement as Unity has it in its file's world: `m`, its localToWorldMatrix's 3x3 (row-major; its
// columns where its own x, y and z go, scaled), `p` its origin, and `turn` its rotation (Transform.rotation, which has
// none of the scale, but mirrors a turn under a flipped object), which a body of its own has too (the glue's TurnUnder)
typedef struct physics_frame {
    double m[3][3], p[3], turn[4];
    double flips[3]; // Each axis -1 where the object and those above it flip it, or 1
} physics_frame;
static void anim_mul(const double a[4], const double b[4], double out[4]);

static void physics_rotation_matrix(const double q[4], double r[3][3])
{
    const double x = q[0], y = q[1], z = q[2], w = q[3];
    r[0][0] = 1 - 2 * (y * y + z * z), r[0][1] = 2 * (x * y - z * w), r[0][2] = 2 * (x * z + y * w);
    r[1][0] = 2 * (x * y + z * w), r[1][1] = 1 - 2 * (x * x + z * z), r[1][2] = 2 * (y * z - x * w);
    r[2][0] = 2 * (x * z - y * w), r[2][1] = 2 * (y * z + x * w), r[2][2] = 1 - 2 * (x * x + y * y);
}

// A rotation as one: one a file has as one already, to the last bits of its floats, is kept as it's written
static void physics_unit(double q[4])
{
    const double squared = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
    if (fabs(squared - 1) < 1e-6) return;
    const double length = sqrt(squared);
    if (!(length > 0)) {
        q[0] = q[1] = q[2] = 0;
        q[3] = 1;
        return;
    }
    for (int a = 0; a < 4; a++) q[a] /= length;
}

// An object's own scale along an axis, as its colliders are sized by it. Where it's none and code sizes the object, they are
// made as large as they are at 1: the match makes them nothing in its first step, and has their size as the object grows
static double physics_own_scale(const node *n, const int axis)
{
    const double s = n->scale[axis];
    return fabs(s) < 0.001 && moved_by_code(n, true) ? 1 : s;
}

static physics_frame physics_frame_of(const node *n)
{
    physics_frame f;
    for (int a = 0; a < 3; a++) f.flips[a] = n->scale[a] < 0 ? -1 : 1;
    double q[4];
    memcpy(q, n->rot, sizeof q);
    physics_unit(q);
    double r[3][3];
    physics_rotation_matrix(q, r);
    double local[3][3];
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) local[i][j] = r[i][j] * physics_own_scale(n, j);
    }
    if (!n->parent) {
        memcpy(f.m, local, sizeof f.m);
        memcpy(f.p, n->pos, sizeof f.p);
        memcpy(f.turn, q, sizeof f.turn);
        return f;
    }
    const physics_frame up = physics_frame_of(n->parent);
    for (int i = 0; i < 3; i++) {
        f.p[i] = up.p[i];
        for (int j = 0; j < 3; j++) {
            f.m[i][j] = up.m[i][0] * local[0][j] + up.m[i][1] * local[1][j] + up.m[i][2] * local[2][j];
            f.p[i] += up.m[i][j] * n->pos[j];
        }
    }
    mirrored(up.flips, q);
    for (int a = 0; a < 3; a++) f.flips[a] *= up.flips[a];
    const double *a = up.turn, *b = q;
    f.turn[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    f.turn[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    f.turn[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    f.turn[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    physics_unit(f.turn);
    return f;
}

// The object's scale as Unity's Transform.lossyScale has it: its rotation's axes against where the matrix takes them,
// each with its sign. Where that is the product of the scales from the object up but for a turn's last bits (any
// object turned a quarter, or none, under scales the same on every axis), it's that product as the file has it.
// False where the matrix isn't that rotation and those scales (a turn under an object scaled unevenly shears it),
// which no box is.
static bool physics_lossy(const node *n, const physics_frame *f, double s[3])
{
    double r[3][3];
    physics_rotation_matrix(f->turn, r);
    double largest = 0, product[3] = {1, 1, 1};
    for (const node *at = n; at; at = at->parent) {
        for (int a = 0; a < 3; a++) product[a] *= physics_own_scale(at, a);
    }
    for (int a = 0; a < 3; a++) {
        s[a] = r[0][a] * f->m[0][a] + r[1][a] * f->m[1][a] + r[2][a] * f->m[2][a];
        largest = fmax(largest, fabs(s[a]));
    }
    bool sheared = false;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) sheared |= fabs(f->m[i][j] - r[i][j] * s[j]) > 1e-6 * largest;
    }
    for (int a = 0; a < 3; a++) {
        const double as_written = fabs(product[a]);
        s[a] = fabs(fabs(s[a]) - as_written) <= 1e-6 * as_written ? copysign(as_written, s[a]) : (float)s[a];
    }
    return !sheared;
}

// Rounding's dust, as none: a shape on its body's own object is where the object is, but for the last bits
static double physics_clean(const double v)
{
    return fabs(v) < 1e-9 ? 0 : v;
}

// A collider as its body has it: `offset`, its center in the body's frame (the body's object's position and rotation,
// as a Rigidbody's are), and `q`, its turn there, the body's own conjugate times the collider's object's rotation
struct physics_placed {
    double offset[3], q[4];
};

static physics_placed physics_place_on(const node *n, const owned *o, const node *body)
{
    physics_placed placed;
    const physics_frame at = physics_frame_of(n), frame = physics_frame_of(body);
    double center[3], world[3], from[3], back[4];
    read_vector(o, "m_Center", 3, center);
    for (int i = 0; i < 3; i++) {
        world[i] = at.p[i] + at.m[i][0] * center[0] + at.m[i][1] * center[1] + at.m[i][2] * center[2];
        from[i] = world[i] - frame.p[i];
    }
    conjugate(frame.turn, back);
    rotate(back, from, placed.offset);
    // To the shape's floats: a turn there and back isn't a place, nor is what's below a float's last bits of the
    // offset's largest axis
    const double largest = fmax(fabs(placed.offset[0]), fmax(fabs(placed.offset[1]), fabs(placed.offset[2])));
    for (int a = 0; a < 3; a++) {
        const double v = placed.offset[a];
        placed.offset[a] = fabs(v) <= 5e-7 * largest ? 0 : physics_clean((float)v);
    }
    const double *a = back, *b = at.turn;
    placed.q[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    placed.q[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    placed.q[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    placed.q[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    physics_unit(placed.q);
    return placed;
}

// A capsule's axis (Direction: 0 X, 1 Y, 2 Z), which the package's stands along y: Unity's own axis, any other
// read as Y as Unity reads one
static int physics_axis(const owned *o)
{
    const int d = (int)physics_number(o, "m_Direction", 1);
    return d == 0 || d == 2 ? d : 1;
}

// Whether the class, or one above it, turns its object's collider off and on from code (the facts'
// `switchesColliders`: the lowering's UnityColliderEnabled)
static bool switches_colliders(const map_component *c)
{
    for (; c; c = c->above) {
        if (c->switches_colliders) return true;
    }
    return false;
}

// Whether a simulated class on the object sends its Rigidbody to a place over a step (its code says MovePosition,
// MoveRotation or Move of its own body: Lowerer.Unity.Physics.Move.cs), which needs the object's Box3D.Target, `need`;
// or its Rigidbody2D, the same of Box2D's (Lowerer.Unity.Physics2D.Move.cs). The lowering lists what a class above
// another's needs for the class under it too
static bool physics_sent(const node *n, const char *need)
{
    for (int i = 0; i < n->owned_count; i++) {
        const map_component *c = n->owned[i].component;
        if (n->owned[i].removed || !c->identity) continue;
        for (int k = 0; k < c->require_count; k++) {
            if (strcmp(c->requires[k], need) == 0) return true;
        }
    }
    return false;
}

// The mark that the object has no Rigidbody of its own, where a class of its asks (Box3D's or Box2D's ColliderOnly)
static void physics_collider_only(emitter *e, const node *n, const char *mark, const int depth)
{
    if (!physics_sent(n, mark)) return;
    indent(&e->out, depth);
    putf(&e->out, "%s;\n", mark);
}

// Whether a simulated class on the object turns its 3D collider off and on (`GetComponent<Collider>().enabled = on`)
static bool physics_switched(const node *n)
{
    for (int i = 0; i < n->owned_count; i++) {
        const owned *c = &n->owned[i];
        if (!c->removed && c->component->identity && switches_colliders(c->component)) return true;
    }
    return false;
}

// Whether code may turn on a 3D collider that is off in the Inspector: a class of its object's, or code that switches
// another object's (every_collider), or a clip. It's the simulation's all the same then, made off, a filter of no category and no
// mask (physics_write), and weighs what a trigger does (physics_weightless)
static bool physics_switchable(const node *n) { return every_collider.switches_3d || n->clip_switches || physics_switched(n); }

// Whether each of the object's 3D colliders is an entity of its own, the first of them the object's: where code turns
// one off, makes one a trigger, or asks which of them is one
static bool physics_apart(const node *n) { return every_collider.apart_3d || physics_switchable(n) || codes_size(n); }

// Whether a collider adds nothing to its body's mass where a solid one is there: a trigger, or one that's off, as Unity
// has them
static bool physics_weightless(const owned *o)
{
    return physics_number(o, "m_IsTrigger", 0) != 0 || physics_number(o, "m_Enabled", 1) == 0;
}

// Whether a collider is one the simulation has: on (or one code turns on: physics_switchable), of a shape it can make,
// for a box not sheared, and for a mesh one it can have (mesh_carried)
static bool physics_carried(const node *n, const owned *o, const physics_kind kind)
{
    if (!o || !physics_shape_kind(kind) || (physics_number(o, "m_Enabled", 1) == 0 && !physics_switchable(n))) return false;
    if (kind == PHYSICS_MESH) return mesh_carried(n, o);
    if (kind == PHYSICS_TERRAIN) return terrain_carried(n, o);
    if (kind != PHYSICS_BOX) return true;
    const physics_frame f = physics_frame_of(n);
    double s[3];
    return physics_lossy(n, &f, s);
}

// Where each collider the simulation has of an object is baked: its first the object's own entity's, with the first of
// each other kind where code tells none of them apart, and each other an entity under it (physics_more_part), named by
// `place`, its place among its kind. `collider` is its place among all of them in the Inspector's order, by which code
// knows a part (UnityColliderPart); a CharacterController's capsule is the first of its object's
typedef struct physics_laid {
    const owned *o;
    physics_kind kind;
    int place, collider;
    bool own;
} physics_laid;

static const owned *physics_controller(const node *n);
static int physics_mixed(const node *n, const owned *o);
static project *meshes_project(void); // The bake's (unity_meshes.inc)

// The object's, by kind, or in the Inspector's order where each is an entity of its own, into `out` (freed by the
// caller): how many
static int physics_lay(const node *n, physics_laid **out)
{
    *out = NULL;
    int count = 0, capacity = 0;
    const owned *cc = physics_controller(n);
    const bool apart = physics_apart(n);
    for (int k = PHYSICS_BOX; k <= PHYSICS_TERRAIN; k++) {
        const owned **all;
        const int found = physics_colliders(n, (physics_kind)k, &all);
        const bool capsule = cc && k == PHYSICS_CAPSULE; // The controller's is the object's own
        int carried = 0;
        for (int i = 0; i < found; i++) {
            if (!physics_carried(n, all[i], (physics_kind)k)) continue;
            grow((void **)out, &capacity, count, sizeof **out);
            carried++;
            (*out)[count++] = (physics_laid){all[i], (physics_kind)k, carried + capsule, 0, carried == 1 && !capsule};
        }
        free((void *)all);
    }
    for (int i = 0; i < count; i++) {
        physics_laid *a = &(*out)[i];
        const double place = physics_number(a->o, PHYSICS_PLACE, 0);
        a->collider = cc != NULL;
        for (int j = 0; j < count; j++) {
            const double other = physics_number((*out)[j].o, PHYSICS_PLACE, 0);
            a->collider += other < place || (other == place && j < i);
        }
        if (apart) a->own = a->collider == 0;
    }
    // An entity's Mixing is all its shapes', so a collider that mixes otherwise than its first is a part of its own
    int mixed = -1;
    for (int i = 0; !apart && i < count; i++) {
        const int as = (*out)[i].own ? physics_mixed(n, (*out)[i].o) : -1;
        if (mixed < 0) mixed = as;
        else if (as >= 0 && as != mixed) (*out)[i].own = false;
    }
    for (int i = 1; apart && i < count; i++) {
        const physics_laid moved = (*out)[i];
        int at = i;
        for (; at > 0 && (*out)[at - 1].collider > moved.collider; at--) (*out)[at] = (*out)[at - 1];
        (*out)[at] = moved;
    }
    return count;
}

// Whether the object has a collider the simulation has as one more part of its body
static bool physics_more_colliders(const node *n)
{
    physics_laid *all;
    const int count = physics_lay(n, &all);
    bool more = false;
    for (int i = 0; i < count; i++) more = more || !all[i].own;
    free(all);
    return more;
}

static bool physics_shaped(const node *n)
{
    for (int k = PHYSICS_BOX; k <= PHYSICS_TERRAIN; k++) {
        const owned **all;
        const int count = physics_colliders(n, (physics_kind)k, &all);
        bool carried = false;
        for (int i = 0; i < count && !carried; i++) carried = physics_carried(n, all[i], (physics_kind)k);
        free((void *)all);
        if (carried) return true;
    }
    return false;
}

// The object's CharacterController, where it's the simulation's: a character its code moves, a capsule on a kinematic
// body of its own (physics_controller_write). UnityOnlyPhysics keeps it Unity's
static const owned *physics_controller(const node *n)
{
    if (!physics_components[0].name || physics_unity_only(n)) return NULL;
    return physics_owned(n, PHYSICS_CONTROLLER);
}

// The object's PurrWheelCollider, where it's the simulation's: UnityOnlyPhysics keeps it out. One with no PurrRigidbody
// on its object or above it holds nothing up, as Unity's, which is said (physics_unsaid)
static const owned *physics_wheel(const node *n)
{
    if (!physics_components[0].name || physics_unity_only(n)) return NULL;
    return physics_owned(n, PHYSICS_WHEEL);
}

// ...and whether one of its or of an object under it is on the body of `body`'s object
static bool physics_wheels_under(const node *n, const node *body)
{
    if (n != body && physics_owned(n, PHYSICS_RIGIDBODY)) return false;
    if (physics_wheel(n)) return true;
    for (int i = 0; i < n->child_count; i++) {
        if (physics_wheels_under(n->children[i], body)) return true;
    }
    return false;
}

// A PurrCar's settings: the name each is saved under, the Box3D package's, and what both start as
static const struct {
    const char *key, *field;
    double starts;
} car_fields[] = {
    {"m_TopSpeed", "topSpeed", 40},
    {"m_ReverseSpeed", "reverseSpeed", 10},
    {"m_Acceleration", "acceleration", 6},
    {"m_BrakeForce", "brakeForce", 9},
    {"m_SteerAngle", "steerAngle", 35},
    {"m_SteerAngleAtTopSpeed", "steerAngleAtTopSpeed", 8},
    {"m_SteerSpeed", "steerSpeed", 120},
    {"m_AntiRoll", "antiRoll", 0.5},
    {"m_Downforce", "downforce", 0.3},
};

static void physics_car_read(owned *o, const yaml_node *body, const char *file)
{
    set_flat(o, PHYSICS_FROM, file);
    flatten(o, "m_Drive", yaml_get(body, "m_Drive"));
    for (size_t i = 0; i < sizeof car_fields / sizeof car_fields[0]; i++) flatten(o, car_fields[i].key, yaml_get(body, car_fields[i].key));
}

// ...and whether it has a WheelCollider of Unity's own
static bool physics_unitys_wheel(const node *n)
{
    return physics_components[0].name && physics_owned(n, PHYSICS_UNITYS_WHEEL);
}

// Whether the object is an entity for its physics: an active one with a Rigidbody, a CharacterController, a wheel, or a
// collider the simulation has, that isn't Unity's own
static bool physics_entity(const node *n)
{
    if (!physics_components[0].name || physics_unity_only(n)) return false;
    return physics_owned(n, PHYSICS_RIGIDBODY) || physics_owned(n, PHYSICS_CONTROLLER) || physics_owned(n, PHYSICS_WHEEL) || physics_shaped(n);
}

// Whether the object's Rigidbody is the simulation's, a Box3D.Body on its entity: what a simulated class's
// GetComponent<Rigidbody>() reads (Lowerer.Unity.Physics.cs), so the class's need of a Box3D.Body is had
static bool physics_has_body(const node *n)
{
    return physics_entity(n) && physics_owned(n, PHYSICS_RIGIDBODY);
}

// The object whose Rigidbody the colliders of `n` are on: `n`'s own, else the nearest above with one, as Unity has
// it; NULL for none, which makes them static scenery
static const node *physics_body(const node *n)
{
    for (const node *at = n; at; at = at->parent) {
        if (physics_owned(at, PHYSICS_RIGIDBODY)) return at;
    }
    return NULL;
}

// Whether a script of the object's hears what `touches` says of the physics' touch events (TOUCHES_3D...): a simulated
// class whose methods do, or one it derives from. Unity sends a trigger's messages to the scripts of the collider's
// object as well as to its Rigidbody's, and Unity's 2D physics a collision's too, so a part whose object has one hears
// those touches too (the package's "partsSource": PartHears, and the handlers that send a part what its body is sent
// of it). A 3D collision is the Rigidbody's object's alone (physics_part_unheard)
static bool physics_hears(const node *n, const unsigned touches)
{
    for (int i = 0; i < n->owned_count; i++) {
        if (n->owned[i].removed) continue;
        for (const map_component *c = n->owned[i].component; c; c = c->above) {
            if (c->identity && (c->touches & touches)) return true;
        }
    }
    return false;
}

// The package's glue as the game has it: `glue` (its own, with what the time scale adds), and its "partsSource" where
// a part of that package's hears touches (physics_hears), its "movedSource" where the code moves objects by their
// Transforms or gives them a parent, or a body is under one that goes another way (body_carried), its "partsMovedSource"
// where a collider may go on its body or be sized (unity_moved.inc), its "partsOffsetSource" where code sets such a one's
// Offset, its "partsSizedSource" where code sets one's own size, and its "boneSource" where a body is on an animated bone
// (body_at_bone), which BODIES_ON_BONES tells the others. A game with none has the glue it always had, byte for byte
static char *parts_glue(const project *p, const unity_glue *g, char *glue)
{
    if (!g->package) return glue;
    char lower[16] = {0};
    for (size_t i = 0; i + 1 < sizeof lower && g->package[i]; i++) lower[i] = (char)tolower((unsigned char)g->package[i]);
    const bool three = strcmp(lower, "box3d") == 0;
    const char *hears = (three ? p->parts_hear_3d : strcmp(lower, "box2d") == 0 && p->parts_hear_2d) ? g->parts : NULL;
    const char *switched = three && p->parts_switch_3d ? g->switched : NULL;
    const bool carried = three ? p->bodies_carried_3d : strcmp(lower, "box2d") == 0 && p->bodies_carried_2d;
    const char *moved = moves.any || moves.parents || carried ? g->moved : NULL;
    const char *parts_moved = (three ? p->parts_moved_3d : strcmp(lower, "box2d") == 0 && p->parts_moved_2d) ? g->parts_moved : NULL;
    const char *offset = !three && p->parts_offset_2d ? g->parts_offset : NULL;
    const char *own_size = parts_moved && (three ? p->parts_sized_3d : p->parts_sized_2d) ? g->parts_sized : NULL;
    const char *bone = (three ? p->bone_bodies_3d : strcmp(lower, "box2d") == 0 && p->bone_bodies_2d) ? g->bone : NULL;
    if (!hears && !switched && !moved && !parts_moved && !bone) return glue;
    text t = {0};
    putf(&t, "%s%s%s%s%s%s%s%s%s", bone ? "#define BODIES_ON_BONES\n" : "", glue, hears ? hears : "", switched ? switched : "",
         moved ? moved : "", parts_moved ? parts_moved : "", parts_moved && offset ? offset : "", own_size ? own_size : "", bone ? bone : "");
    free(glue);
    return t.s;
}

// An entity's shapes were sized by its object's scale (physics_shape): in a game whose code sets a Transform's scale,
// what it was is kept for the package to size them again by the scale the entity is spawned at (Box3D.MadeAt). Not on
// a scene's object, which is never spawned, and not on one with no Transform (physics_no_transform); nor on one sized in
// every step, its first among them (unity_moved.inc), itself or with the animator's object or the bone it's on
static void made_at(emitter *e, const node *n, const char *package, const int depth)
{
    if (!scales_set || e->scene || resizes(n) || bone_goes(n) || physics2d_on_bone(n)) return;
    const physics_frame f = physics_frame_of(n);
    double s[3];
    physics_lossy(n, &f, s);
    indent(&e->out, depth);
    putf(&e->out, "%s.MadeAt { scale = ", package);
    puts_(&e->out, "float3(");
    for (int a = 0; a < 3; a++) {
        if (a) puts_(&e->out, ", ");
        number(&e->out, physics_clean(s[a]));
    }
    puts_(&e->out, ") };\n");
}

static void collect(node *n, node ***out, int *count, int *capacity);

static bool physics_more_colliders(const node *n);

// Whether an entity is static scenery whose body needs no Transform: physics alone makes it one, with no Rigidbody
// on it or above it, in a scene, where nothing moves it (scenery_moves), and with no entity under it, whose placement would be its
// (a second collider of a kind is one: physics_more_part). Its body is where Unity has the object, in the scene's
// world; the GameObject stays where Unity has it.
static bool physics_no_transform(const emitter *e, const node *n)
{
    if (!e->scene || n->purr || !physics_entity(n) || physics_body(n) || physics_more_colliders(n) || physics_controller(n) || physics_wheel(n)) return false;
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

// The volume of a collider as the simulation has it, in the world's units: a solid one's, or with `triggers` that of a
// trigger or one that's off (physics_weightless), and 0 for the other
static double physics_volume_of(const node *n, const owned *o, const physics_kind kind, const bool triggers)
{
    // A terrain is only ever static scenery's, whose volume nothing asks
    if (kind == PHYSICS_TERRAIN || !physics_carried(n, o, kind) || physics_weightless(o) != triggers) return 0;
    const physics_frame f = physics_frame_of(n);
    double s[3];
    physics_lossy(n, &f, s);
    for (int a = 0; a < 3; a++) s[a] = fabs(s[a]);
    const double pi = 3.14159265358979323846;
    if (kind == PHYSICS_MESH) return 1; // A Convex one's hull: whether a body has one is all its volume is asked
    if (kind == PHYSICS_BOX) {
        return fabs(physics_number(o, "m_Size.x", 1) * physics_number(o, "m_Size.y", 1) * physics_number(o, "m_Size.z", 1))
               * s[0] * s[1] * s[2];
    }
    if (kind == PHYSICS_SPHERE) {
        const double r = fabs(physics_number(o, "m_Radius", 0.5)) * fmax(s[0], fmax(s[1], s[2]));
        return 4.0 / 3.0 * pi * r * r * r;
    }
    const int axis = physics_axis(o);
    const double r = fabs(physics_number(o, "m_Radius", 0.5)) * fmax(s[(axis + 1) % 3], s[(axis + 2) % 3]);
    const double h = fmax(fabs(physics_number(o, "m_Height", 2)) * s[axis], 2 * r);
    return pi * r * r * (h - 2 * r) + 4.0 / 3.0 * pi * r * r * r;
}

// The volume of a body's colliders: its object's, and those of the objects under it that have no Rigidbody of their
// own (each is a body of its own), as Unity's Rigidbody has them. The solid ones', or with `triggers` the triggers'. A
// body saved off has what it will once code turns it on
static double physics_volume(const node *n, const node *body, const bool triggers)
{
    if (physics_unity_only(n) || (n != body && (!turned_on(n) || physics_owned(n, PHYSICS_RIGIDBODY)))) return 0;
    double v = 0;
    for (int k = PHYSICS_BOX; k <= PHYSICS_TERRAIN; k++) {
        const owned **all;
        const int count = physics_colliders(n, (physics_kind)k, &all);
        for (int i = 0; i < count; i++) v += physics_volume_of(n, all[i], (physics_kind)k, triggers);
        free((void *)all);
    }
    for (int i = 0; i < n->child_count; i++) v += physics_volume(n->children[i], body, triggers);
    return v;
}

// Said once where the component is the file's own (a prefab's are said at the prefab, not at each instance of it)
static bool physics_said_here(const emitter *e, const owned *o)
{
    const char *from = get_flat(o, PHYSICS_FROM);
    return from && strcmp(from, e->file->guid) == 0;
}

static void physics_warn(const emitter *e, const node *n, const char *what, const char *why)
{
    hints_note(e, n, what, why); // ...and into the editor's record of the object (unity_hints.inc)
    char *object = object_said(e, n);
    say_warning_at(e->file->local, 0, 0, "%s has %s, %s", object, what, why);
    free(object);
}

// ---------------------------------------------------------------------------
// A collider's Physics Material

// Unity's PhysicsMaterialCombine, as a material's file has it
enum { PHYSICS_AVERAGE = 0, PHYSICS_MULTIPLY = 1, PHYSICS_MINIMUM = 2, PHYSICS_MAXIMUM = 3 };

typedef struct physics_material {
    double friction, bounce;            // Dynamic Friction and Bounciness: the shape's friction and bounce
    int friction_combine, bounce_combine;
    const char *name;                   // Its asset's m_Name, or NULL for Unity's default
    bool missing;                       // Named, and not found in the project
} physics_material;

// A material's value by the name Unity 6 saves it as, or by the one before that: Unity 2022 writes it, and an asset made
// there keeps it until it's saved again
static double physics_material_value(const yaml_document *d, const char *now, const char *before, const double otherwise)
{
    return yaml_number(d->body, now, yaml_number(d->body, before, otherwise));
}

static yaml_node *physics_settings_read(const project *p, const char *file, yaml_file *f);

#define PACKAGES_SLEEP_SPEED 0.05 // Box3D.BodySettings.sleepSpeed's own, and Box2D.Body's
static const struct physics_defaults *physics_defaults_of(project *p, const bool flat)
{
    struct physics_defaults *all = &p->physics_defaults[flat];
    if (all->read) return all;
    yaml_file f;
    const yaml_node *settings = physics_settings_read(p, flat ? "Physics2DSettings.asset" : "DynamicsManager.asset", &f);
    const yaml_node *material = yaml_get(settings, "m_DefaultMaterial");
    all->material = strtoll(yaml_text(material, "fileID", "0"), NULL, 10);
    snprintf(all->guid, sizeof all->guid, "%s", yaml_text(material, "guid", ""));
    // Linear Sleep Tolerance is that speed. Sleep Threshold is an energy by mass, of the speeds of a fifth of a second's steps
    // added up, ten at Unity's rate (measured: at 0.5 a body sleeps below 0.1 m/s). The packages' own speed is above both of
    // Unity's, so a setting that was raised never makes a body sleep later
    const double own = flat ? 0.01 : 0.005;
    const double set = fmax(yaml_number(settings, flat ? "m_LinearSleepTolerance" : "m_SleepThreshold", own), 0);
    const double slow = flat ? set : sqrt(2 * set) / 10;
    all->sleep_speed = fabs(set - own) <= own * 1e-5 || (set > own && slow <= PACKAGES_SLEEP_SPEED) ? -1 : slow;
    yaml_free(&f);
    all->read = true;
    return all;
}

// The project's Default Material of 3D physics, or of 2D's, which a collider has where it names none: its asset's guid, or
// NULL, where the project names none either and Unity's own default is meant
static const char *physics_default_material(project *p, const bool flat, int64_t *id)
{
    const struct physics_defaults *all = physics_defaults_of(p, flat);
    *id = all->material;
    return all->material && all->guid[0] ? all->guid : NULL;
}

// How slow a body is that may fall asleep, in meters a second, where the project changed that: 0 for never, and -1 where it
// didn't, which is the package's own then
static double physics_sleep_speed(project *p, const bool flat)
{
    return physics_defaults_of(p, flat)->sleep_speed;
}

// The Physics Material that is object `id` of the asset `guid`, into `m`: whether it's in the project
static bool physics_material_at(project *p, const char *guid, const int64_t id, physics_material *m)
{
    asset *a = guid ? asset_of_kind(p, guid, META_MATERIAL) : NULL;
    const yaml_file *f = a ? yaml_of(p, a) : NULL;
    const yaml_document *d = f ? document(f, id) : NULL;
    // Unity 6 writes a PhysicsMaterial, Unity 2022 a PhysicMaterial
    if (!d || !d->type || (strcmp(d->type, "PhysicsMaterial") != 0 && strcmp(d->type, "PhysicMaterial") != 0)) return false;
    m->friction = physics_material_value(d, "m_DynamicFriction", "dynamicFriction", 0.6);
    m->bounce = physics_material_value(d, "m_Bounciness", "bounciness", 0);
    m->friction_combine = (int)physics_material_value(d, "m_FrictionCombine", "frictionCombine", PHYSICS_AVERAGE);
    m->bounce_combine = (int)physics_material_value(d, "m_BounceCombine", "bounceCombine", PHYSICS_AVERAGE);
    m->name = yaml_text(d->body, "m_Name", "");
    // Box3D has one friction, for what rests and what slides
    if (!p->quiet && !a->still_said && fabs(physics_material_value(d, "m_StaticFriction", "staticFriction", m->friction) - m->friction) > 1e-6) {
        a->still_said = true;
        say_warning_at(a->local, 0, 0, "%s has a Static Friction of its own, which does nothing in the match. Set it to its Dynamic Friction, %g",
                       m->name, m->friction);
    }
    return true;
}

// A collider's own material, else the project's Default Material, else Unity's: a friction of 0.6 (static and dynamic), no
// bounce, both averaged
static physics_material physics_material_of(project *p, const owned *o)
{
    physics_material m = {0.6, 0, PHYSICS_AVERAGE, PHYSICS_AVERAGE, NULL, false};
    int64_t id = (int64_t)physics_number(o, "m_Material.fileID", 0);
    if (id != 0) {
        if (physics_material_at(p, get_flat(o, "m_Material.guid"), id, &m)) return m;
        m.missing = true;
    }
    const char *guid = physics_default_material(p, false, &id);
    if (guid) physics_material_at(p, guid, id, &m);
    return m;
}

// How an entity's shapes mix their friction and bounce with what they touch (the package's Mixing), each by its name in the
// package's Mix, NULL for Unity's default way, which is written nowhere: a game all of whose materials have it names no
// Mixing. Where only one of two that touch has one, the other's counts as Unity's default, below it.
static void mixing_put(emitter *e, const char *package, const char *friction, const char *bounce, const int depth)
{
    if (!friction && !bounce) return;
    indent(&e->out, depth);
    putf(&e->out, "%s.Mixing { ", package);
    if (friction) putf(&e->out, "friction = %s.Mix.%s", package, friction);
    if (bounce) putf(&e->out, "%sbounce = %s.Mix.%s", friction ? ", " : "", package, bounce);
    puts_(&e->out, " };\n");
}

// ...a Physics Material's combine mode by that name
static const char *physics_mix(const int combine)
{
    return combine == PHYSICS_MULTIPLY ? "Multiply" : combine == PHYSICS_MINIMUM ? "Minimum" : combine == PHYSICS_MAXIMUM ? "Maximum" : NULL;
}

// The two modes of a collider's material as one number, 0 for Unity's default; -1 for a trigger, which stops nothing (but
// where code may make it solid: physics_apart)
static int physics_mixed(const node *n, const owned *o)
{
    if (physics_number(o, "m_IsTrigger", 0) != 0 && !physics_apart(n)) return -1;
    const physics_material m = physics_material_of(meshes_project(), o);
    return (physics_mix(m.friction_combine) ? m.friction_combine : 0) | (physics_mix(m.bounce_combine) ? m.bounce_combine << 2 : 0);
}

static void physics_mixing(emitter *e, const node *n, const owned *o, const int depth)
{
    const int mixed = physics_mixed(n, o);
    if (mixed > 0) mixing_put(e, "Box3D", physics_mix(mixed & 3), physics_mix(mixed >> 2), depth);
}

static void physics_joints_unsaid(const emitter *e, const node *n);
static void physics_joints_write(emitter *e, node *n, int depth);

// What the simulation can't carry yet, each said at the object, with what to do (physics_unsaid), and said of the kind
// by `purr unity --kinds` (unity_hints.inc): "a <kind>, <why>"
static const char *const physics_left[PHYSICS_KINDS] = {
    [PHYSICS_ARTICULATION] = "an ArticulationBody, which isn't supported, so it's left out. Use a PurrRigidbody, or "
                             "add UnityOnlyPhysics to keep Unity's physics",
    [PHYSICS_CLOTH] = "a Cloth, which stays Unity's own and isn't simulated",
    [PHYSICS_CONSTANT_FORCE] = "a ConstantForce, which isn't supported yet, so nothing pushes the body. Use AddForce "
                               "in code",
};

// ...and of a WheelCollider of Unity's own where the body it would hold up is the match's
static const char physics_unitys_wheel_left[] = "which isn't in the match, so nothing holds the body up there. Convert it to a "
                                                "PurrWheelCollider (right-click the object > PurrNet Cheetah > Make Bodies "
                                                "Simulated), or add UnityOnlyPhysics to keep Unity's physics";

static void physics_unsaid(const emitter *e, const node *n)
{
    for (int k = PHYSICS_MESH; k <= PHYSICS_CONSTANT_FORCE; k++) {
        const owned *o = physics_owned(n, (physics_kind)k);
        if (o && physics_left[k] && physics_said_here(e, o)) {
            const char *what = physics_left[k];
            const char *comma = strstr(what, ", ");
            text t = {0};
            put(&t, what, (size_t)(comma - what));
            physics_warn(e, n, t.s, comma + 2);
            free(t.s);
        }
    }
    for (int k = PHYSICS_BOX; k <= PHYSICS_CAPSULE; k++) {
        const owned **all;
        const int count = physics_colliders(n, (physics_kind)k, &all);
        for (int i = 0; i < count; i++) {
            const owned *o = all[i];
            if (!physics_said_here(e, o) || (physics_number(o, "m_Enabled", 1) == 0 && !physics_switchable(n))) continue;
            if (!physics_carried(n, o, (physics_kind)k)) {
                physics_warn(e, n, "a BoxCollider sheared by its rotation and an uneven scale above it",
                                   "so it's left out of the simulation. Scale the objects above it evenly, or don't "
                                   "rotate it under them");
                continue;
            }
            const physics_material m = physics_material_of(e->p, o);
            if (m.missing) {
                char what[96];
                snprintf(what, sizeof what, "a %s whose Physics Material isn't in the project", physics_keys[k]);
                physics_warn(e, n, what, "so it uses Unity's default (0.6 friction, no bounce). Set it to a material in the project");
            }
        }
        free((void *)all);
    }
    mesh_unsaid(e, n); // Its MeshColliders (unity_meshes.inc)
    terrain_unsaid(e, n); // Its TerrainColliders (unity_meshes.inc)
    physics_joints_unsaid(e, n); // Its joints (unity_joints.inc)
    const owned *rb = physics_owned(n, PHYSICS_RIGIDBODY);
    const owned *cc = physics_controller(n);
    const owned *wheel = physics_wheel(n), *unitys = physics_owned(n, PHYSICS_UNITYS_WHEEL);
    if (wheel && physics_said_here(e, wheel) && !physics_body(n)) {
        physics_warn(e, n, "a PurrWheelCollider and no PurrRigidbody", "so it holds nothing up and never touches the ground. "
                           "Add a PurrRigidbody to the car: this object, or one above it");
    }
    const owned *car = purr_extra_owned(n, &car_component);
    if (car && physics_said_here(e, car)) {
        if (!rb) {
            physics_warn(e, n, "a PurrCar and no PurrRigidbody on the same object", "so nothing drives it. Add a PurrRigidbody to "
                               "this object, or move the PurrCar to the one that has it");
        } else if (!physics_wheels_under(n, n)) {
            physics_warn(e, n, "a PurrCar and no PurrWheelCollider under it", "so nothing drives it. Add an object under it for each "
                               "wheel, with a PurrWheelCollider");
        }
    }
    if (wheel && physics_said_here(e, wheel)) {
        const char *at = get_flat(wheel, "m_WheelMesh");
        const long k = at && at[0] == '@' ? strtol(at + 1, NULL, 10) : -1;
        const node *mesh = k >= 0 && k < wheel->ref_count ? wheel->refs[k].target : NULL;
        for (const node *up = n; mesh && up; up = up->parent) {
            if (up != mesh) continue;
            physics_warn(e, n, "a PurrWheelCollider whose Wheel Mesh is the wheel's own object or one above it",
                         "so moving it would move the wheel with it, and it's left where it is. Set Wheel Mesh to an object of "
                         "its own, beside the wheel's under the PurrRigidbody");
        }
    }
    if (unitys && physics_said_here(e, unitys)) {
        if (wheel) {
            physics_warn(e, n, "a WheelCollider and a PurrWheelCollider", "so the PurrWheelCollider is the match's wheel and "
                               "the WheelCollider does nothing. Remove the WheelCollider");
        } else {
            physics_warn(e, n, "a WheelCollider of Unity's own", physics_unitys_wheel_left);
        }
    }
    if (cc && rb && physics_said_here(e, cc)) {
        physics_warn(e, n, "a CharacterController and a PurrRigidbody", "which both move the object, so the PurrRigidbody is "
                           "left out. Remove the PurrRigidbody");
    }
    if (rb && !cc && physics_said_here(e, rb)) {
        if (physics_number(rb, "m_IsKinematic", 0) == 0 && physics_volume(n, n, false) == 0 && physics_volume(n, n, true) == 0) {
            physics_warn(e, n, "a PurrRigidbody and no simulated collider", "so torque doesn't turn it and nothing hits it. Add "
                               "a BoxCollider, SphereCollider or CapsuleCollider (a trigger if nothing should hit it), or "
                               "turn on Is Kinematic");
        }
    }
}

static void physics_put(text *t, const char *name, const double v)
{
    putf(t, "%s%s = ", t->n ? ", " : "", name);
    number(t, v);
}

static void physics_put_vector(text *t, const char *name, const double v[3])
{
    putf(t, "%s%s = ", t->n ? ", " : "", name);
    put_vector(t, "float3", 3, v);
}

// A quaternion's field, where it isn't the identity (to the last few bits of a turn made and undone)
static void physics_put_turn(text *t, const char *name, const double q[4])
{
    if (fabs(q[0]) < 1e-9 && fabs(q[1]) < 1e-9 && fabs(q[2]) < 1e-9) return;
    const double sign = q[3] < 0 ? -1 : 1; // The same turn, its w not below 0
    putf(t, "%s%s = quaternion(", t->n ? ", " : "", name);
    for (int a = 0; a < 4; a++) {
        if (a) puts_(t, ", ");
        number(t, physics_clean(sign * q[a]));
    }
    puts_(t, ")");
}

// A collider `o` of `n`'s as the Box3D package's shape on `body`'s Body (`n` itself for its own, scenery's too): its
// size by its object's scale as Unity sizes it (Transform.lossyScale: a box's by each axis, a sphere's by the largest,
// a capsule's radius by the larger of the two across its axis and its height by its axis), and where and how turned
// its object and its Center put it on the body. A capsule along X or Z is turned a quarter onto it. `mass` says the
// body has a Rigidbody, whose shapes spread its mass by their volumes, with Box3D's one density; a trigger has none of
// it where the body has a solid collider (`solid`), as Unity's adds none; one code may switch keeps its own, which the
// package leaves out while it is a trigger or off (box3d/src/shape.h, b3ShapeWeighsAs). `leads` says it's the one of its
// entity's that follows a bone, where its object is on one (animator_bone).
static void physics_shape(emitter *e, const node *n, const owned *o, const physics_kind kind, const node *body,
                          const bool mass, const bool solid, const bool leads, const int depth)
{
    if (kind == PHYSICS_MESH) {
        mesh_shape(e, n, o, body, mass, solid, depth); // A static body's, or Convex a hull on any (unity_meshes.inc)
        return;
    }
    if (kind == PHYSICS_TERRAIN) {
        terrain_shape(e, n, o, depth); // Its object's static body's height field (unity_meshes.inc)
        return;
    }
    const physics_frame f = physics_frame_of(n);
    double s[3];
    physics_lossy(n, &f, s);
    for (int a = 0; a < 3; a++) s[a] = fabs(s[a]);
    physics_placed placed = physics_place_on(n, o, body);
    text values = {0};
    puts_(&values, "");
    const char *shape = kind == PHYSICS_BOX ? "Box" : kind == PHYSICS_SPHERE ? "Sphere" : "Capsule";
    bool turns = kind != PHYSICS_SPHERE;
    part_size sizes = {0};
    if (kind == PHYSICS_BOX) {
        static const char *const axes[] = {"m_Size.x", "m_Size.y", "m_Size.z"};
        double size[3];
        for (int a = 0; a < 3; a++) size[a] = fabs(physics_number(o, axes[a], 1)) * s[a];
        if (size[0] != 1 || size[1] != 1 || size[2] != 1) physics_put_vector(&values, "size", size);
        memcpy(sizes.box, size, sizeof size);
    } else if (kind == PHYSICS_SPHERE) {
        const double r = fabs(physics_number(o, "m_Radius", 0.5)) * fmax(s[0], fmax(s[1], s[2]));
        if (r != 0.5) physics_put(&values, "radius", r);
        sizes.radius = r;
    } else {
        const int axis = physics_axis(o);
        const double r = fabs(physics_number(o, "m_Radius", 0.5)) * fmax(s[(axis + 1) % 3], s[(axis + 2) % 3]);
        const double h = fabs(physics_number(o, "m_Height", 2)) * s[axis];
        if (r != 0.5) physics_put(&values, "radius", r);
        sizes.radius = r;
        sizes.height = h;
        if (h <= 2 * r && !resizes(n) && !codes_size(n)) {
            shape = "Sphere"; // As Unity makes one no longer than it's wide (the package's is one too, till a scale makes it longer)
            turns = false;
        } else if (h != 2) {
            physics_put(&values, "height", h);
        }
        if (turns && axis != 1) {
            // Its y onto its axis: a quarter turn about z for X (y to x), about x for Z (y to z)
            const double h2 = sqrt(0.5);
            const double onto[4] = {axis == 2 ? h2 : 0, 0, axis == 0 ? -h2 : 0, h2};
            const double *a = placed.q, *b = onto;
            const double q[4] = {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
                                 a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
                                 a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
                                 a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
            memcpy(placed.q, q, sizeof q);
        }
    }
    if (placed.offset[0] != 0 || placed.offset[1] != 0 || placed.offset[2] != 0) physics_put_vector(&values, "offset", placed.offset);
    if (turns) physics_put_turn(&values, "rotation", placed.q);
    const physics_material m = physics_material_of(e->p, o);
    if (m.friction != 0.6) physics_put(&values, "friction", m.friction);
    if (m.bounce != 0) physics_put(&values, "bounce", m.bounce);
    if (mass && solid && !physics_switchable(n) && physics_weightless(o))
        physics_put(&values, "density", 0); // As Unity's, but where nothing else weighs
    if (physics_number(o, "m_IsTrigger", 0) != 0) puts_(&values, values.n ? ", sensor = true" : "sensor = true");
    if (clip_shapes_off(n)) puts_(&values, values.n ? ", off = true" : "off = true");
    indent(&e->out, depth);
    if (values.n) putf(&e->out, "Box3D.%s { %s };\n", shape, values.s);
    else putf(&e->out, "Box3D.%s;\n", shape);
    free(values.s);
    // Where it is on its own object, which code may move or size, or how large there, which code may set (unity_moved.inc)
    if (codes_size(n)) part_sizes(e, o, kind, leads && bone_leads(n, body), depth);
    else part_at(e, n, body, shape, &placed, &sizes, depth);
}

// What the objects from `n` down have that the simulation can't carry yet, said of each (physics_unsaid): every
// active object, an entity or not (an object whose only collider is a MeshCollider left out is none), and nothing of what
// UnityOnlyPhysics keeps Unity's. An inactive object is none of the simulation's, so nothing of it is said.
static void physics2d_unsaid(const emitter *e, const node *n);
static void settings_unsaid(const emitter *e, const node *n);

// The name of the body of Unity's own an object has: "Rigidbody" or "Rigidbody2D"
static const char *physics_unitys_type(const node *n)
{
    const owned *o = physics_owned(n, PHYSICS_UNITYS_BODY);
    const char *type = o ? get_flat(o, PHYSICS_TYPE) : NULL;
    return type && strcmp(type, "Rigidbody2D") == 0 ? "Rigidbody2D" : "Rigidbody";
}

// What is said of an object with a Rigidbody (or a Rigidbody2D) of Unity's own, which keeps its physics Unity's: that
// it has the package's body too, which is then left out; or that the match places the object (a simulated class or a
// PurrEntity on it) while Unity's physics moves it, where the body isn't kinematic. A prefab with nothing of the
// match's on it may be one a view alone makes, so nothing is said of its root
static void physics_unitys_said(const emitter *e, const node *n)
{
    const owned *o = physics_unitys_own(n);
    if (!o || !physics_said_here(e, o)) return;
    const char *unitys = physics_unitys_type(n);
    const bool flat = strcmp(unitys, "Rigidbody2D") == 0;
    const char *ours = flat ? "PurrRigidbody2D" : "PurrRigidbody";
    char what[160], why[640];
    if (physics_owned(n, flat ? PHYSICS_RIGIDBODY_2D : PHYSICS_RIGIDBODY)) {
        snprintf(what, sizeof what, "a %s and a %s", unitys, ours);
        snprintf(why, sizeof why, "so Unity's %s moves the object and the %s is left out of the simulation. Remove the %s "
                                  "to simulate the body, or the %s to keep Unity's physics",
                 unitys, ours, unitys, ours);
        physics_warn(e, n, what, why);
        return;
    }
    bool placed = n->purr;
    for (int i = 0; i < n->owned_count; i++) placed |= !n->owned[i].removed && n->owned[i].component->identity;
    const bool kinematic = flat ? physics_number(o, "m_BodyType", 0) != 0 : physics_number(o, "m_IsKinematic", 0) != 0;
    if (!placed || kinematic) return;
    snprintf(what, sizeof what, "a %s of Unity's own on a simulated object", unitys);
    snprintf(why, sizeof why, "so Unity and the match both move it. Convert it to a %s (right-click the object > PurrNet "
                              "Cheetah > Make Bodies Simulated), or keep the %s for visuals only by making it %s",
             ours, unitys, flat ? "Kinematic (its Body Type)" : "Is Kinematic");
    physics_warn(e, n, what, why);
}

static void physics_said(const emitter *e, const node *n)
{
    if (!physics_components[0].name || !turned_on(n) || physics_owned(n, PHYSICS_UNITY_ONLY)) return;
    if (physics_unitys_own(n)) {
        physics_unitys_said(e, n);
        return;
    }
    physics_unsaid(e, n);
    physics2d_unsaid(e, n); // Unity's 2D physics (unity_physics2d.inc)
    settings_unsaid(e, n); // What it has changed that does nothing (unity_settings.inc)
    for (int i = 0; i < n->child_count; i++) physics_said(e, n->children[i]);
}

static const char *physics_ordinal(const int i, char *buffer, const size_t size)
{
    static const char *const words[] = {"first", "second", "third", "fourth", "fifth", "sixth", "seventh", "eighth", "ninth", "tenth"};
    if (i >= 1 && i <= 10) return words[i - 1];
    const int tens = i % 100, ones = i % 10; // 11th to 13th, 21st, 22nd, 23rd (an edge's segments run past ten)
    snprintf(buffer, size, "%d%s", i, tens >= 11 && tens <= 13 ? "th" : ones == 1 ? "st" : ones == 2 ? "nd" : ones == 3 ? "rd" : "th");
    return buffer;
}

static void unity_layer_filter(text *out, int depth, const char *component, int layer, const uint32_t rows[UNITY_LAYERS]);
static const uint32_t *physics_layer_rows(project *p);

static void part_name(const node *n, const char *is, int place, int piece, char *name, size_t size);

// The name of the entity one of the object's colliders is as a part of its own, which a field set to that collider
// names too (put_collider): no entity under the object has it, whose names are all given before any is written
static void physics_part_name(const node *n, const physics_kind kind, const int place, const int piece, char *name, const size_t size)
{
    part_name(n, physics_keys[kind], place, piece, name, size);
}

// ...and of any other component's that is a part (unity_links.inc)
static void part_name(const node *n, const char *is, const int place, const int piece, char *name, const size_t size)
{
    node **kids = NULL;
    int count = 0, capacity = 0;
    collect((node *)n, &kids, &count, &capacity);
    if (piece > 1) snprintf(name, size, "%s_%d_%d", is, place, piece);
    else snprintf(name, size, "%s_%d", is, place);
    for (bool taken = true; taken;) {
        taken = false;
        for (int i = 0; i < count; i++) taken |= kids[i]->emitted && strcmp(kids[i]->emitted, name) == 0;
        if (taken && strlen(name) + 2 < size) strcat(name, "_");
        else taken = false;
    }
    free(kids);
}

// The mark of a part by which code finds the object's collider it is of (the lowering's UnityColliderPart), where the
// text has it: which of the object's, and which of that collider's pieces
static void physics_part_mark(emitter *e, const int collider, const int piece, const int depth)
{
    if (!every_collider.marked) return;
    indent(&e->out, depth);
    puts_(&e->out, "UnityColliderPart { collider = ");
    putf(&e->out, "%d", collider);
    if (piece) putf(&e->out, ", piece = %d", piece);
    puts_(&e->out, " };\n");
}

// A collider of an object's past the first of its kind, as one more part of the body: an entity of its own, under
// the object's, named for its kind and its place (`BoxCollider_2`, where no entity under the object has that name
// already); for a 2D collider cut into pieces (a polygon's convex pieces, an edge's segments), each piece that is a part
// is named for its piece too past the first (`PolygonCollider2D_1_2`: `piece` 2; 0 for a collider of one shape). It
// has no GameObject of its own: Unity's collider is on the object's, and follows it. Its Transform is
// the object's place (none of its own), and its tag and its layer the object's, so that a query's
// `hit.collider.transform` and `CompareTag` of it are the object's, as Unity's are, and it meets what the object's
// first collider meets.
//
// physics_part_begin writes it up to its shape: its name, its Transform, its tag and `part` (a package's Part
// component), for the 2D bake's parts too (unity_physics2d.inc). The caller writes its shape, then its layer's filter
// (the package's filter component after the shape, as on the object's own entity: `unity_layer_filter` with the
// package's component and its matrix's rows, which 3D's physics_more_part writes and 2D's physics2d_filter where a
// filter is needed: `n->layer` is the object's layer for either), and the "}" that ends it.
static void physics_part_begin(emitter *e, node *n, const physics_kind kind, const int place, const int piece,
                               const char *part, const int depth)
{
    char name[96], buffer[32], again[32];
    physics_part_name(n, kind, place, piece, name, sizeof name);
    indent(&e->out, depth);
    putf(&e->out, "entity %s // %s's %s %s", name, n->name, physics_ordinal(place, buffer, sizeof buffer), physics_keys[kind]);
    if (piece > 0) putf(&e->out, ", its %s piece", physics_ordinal(piece, again, sizeof again));
    puts_(&e->out, "\n");
    indent(&e->out, depth);
    puts_(&e->out, "{\n");
    indent(&e->out, depth + 1);
    puts_(&e->out, "offered Transform { localPosition = float3(0, 0, 0), localRotation = quaternion(0, 0, 0, 1), "
                   "localScale = float3(1, 1, 1) };\n");
    if (n->tag) {
        indent(&e->out, depth + 1);
        putf(&e->out, "UnityEngine.Tags.%s;\n", n->tag->name);
    }
    indent(&e->out, depth + 1);
    putf(&e->out, "%s;\n", part);
    // Counted for the systems that keep such parts on their objects' layers where code sets one (layer_parts)
    if (strcmp(part, "Box3D.Part") == 0) e->p->parts_3d++;
    else e->p->parts_2d++;
}

// Whether a 3D part's collider is a trigger, whose object's scripts Unity's PhysX tells of the trigger's touches: `o`,
// or one the part's own entity carries (physics_lay). A solid one's object hears none
// (measured in Unity 6000.0.85f2: ChildCollidersMeasured's Tip)
static bool physics_part_trigger(const node *n, const owned *o)
{
    if (o) return physics_number(o, "m_IsTrigger", 0) != 0;
    bool trigger = false;
    physics_laid *all;
    const int count = physics_lay(n, &all);
    for (int i = 0; i < count; i++) trigger = trigger || (all[i].own && physics_number(all[i].o, "m_IsTrigger", 0) != 0);
    free(all);
    return trigger;
}

// A part whose object has a script that hears touches (physics_hears): the package's PartHears, with which its body
// sends it each touch and parting of its shapes (unity.json's "partsSource"); in 3D only a trigger's, `o` or the
// part's own (physics_part_trigger). One whose collider code may make a trigger, or solid, hears while it is one: it has
// the package's PartSwitches instead ("partsSwitchedSource"). `above` on a collider that is an entity under the object's,
// whose touches go to the object's entity. Marked so the build adds that glue
static void physics_part_hears(emitter *e, const node *n, const owned *o, const char *package, const bool three,
                               const int depth, const bool above)
{
    if (!physics_hears(n, three ? TOUCHES_3D : TOUCHES_2D) || (three && !physics_switchable(n) && !physics_part_trigger(n, o))) return;
    const bool switched = three && physics_switchable(n);
    indent(&e->out, depth);
    putf(&e->out, "%s.%s%s;\n", package, switched ? "PartSwitches" : "PartHears", above ? " { above = true }" : "");
    if (switched) e->p->parts_switch_3d = true;
    else if (three) e->p->parts_hear_3d = true;
    else e->p->parts_hear_2d = true;
}

// A 3D part's script that hears a solid touch, which it never hears: Unity's PhysX sends a collision to the scripts
// of the Rigidbody's object alone (OnCollisionEnter and OnCollisionExit, the facts' `collisions`), and so does the
// simulation, Box3D's Hit too, which says no collider. A solid collider's object hears no touch at all: its touch of
// another object's trigger goes to the Rigidbody's object too. Said at the object, where its collider is from, with
// where to hear it instead
static void physics_part_unheard(emitter *e, const node *n, const node *body)
{
    const owned *collider = NULL;
    for (int k = PHYSICS_BOX; !collider && k <= PHYSICS_TERRAIN; k++) {
        const owned **all;
        const int count = physics_colliders(n, (physics_kind)k, &all);
        for (int i = 0; i < count && !collider; i++) collider = physics_carried(n, all[i], (physics_kind)k) ? all[i] : NULL;
        free((void *)all);
    }
    if (!collider || !physics_said_here(e, collider)) return;
    const bool trigger = physics_part_trigger(n, NULL);
    for (int i = 0; i < n->owned_count; i++) {
        if (n->owned[i].removed || !n->owned[i].component->identity) continue;
        text never = {0};
        int said = 0;
        bool hit = false, heard = false;
        for (const map_component *c = n->owned[i].component; c; c = c->above) { // ...or a class it derives from
            for (int k = 0; k < c->collision_count; k++) {
                if (strstr(never.s ? never.s : "", c->collisions[k])) continue;
                putf(&never, "%s%s", said++ ? " and " : "", c->collisions[k]);
            }
            hit = hit || (c->touches & HITS_3D);
            heard = heard || (c->touches & TOUCHES_3D);
        }
        if (hit) putf(&never, "%sits handler of Hit", said++ ? " and " : "");
        // A collision's message hears a touch too, and the facts don't tell it from a trigger's handler or OnTouched:
        // those are named where the class has no collision message, and the why says a trigger's touch goes on
        if (heard && !trigger && !said && !physics_switchable(n)) { // (one code may make a trigger hears them then)
            puts_(&never, "handlers of a touch");
            said = 2; // ...which run, many
        }
        if (said && !trigger) {
            char what[512], why[1024];
            snprintf(what, sizeof what, "%s, whose %s never %s on a solid collider's object under a PurrRigidbody",
                     n->owned[i].component->name, never.s, said > 1 ? "run" : "runs");
            snprintf(why, sizeof why, "because only scripts on the body's object, %s, get collisions, as in Unity. Move it to "
                                      "a script on %s and read `collision.GetContact(0).thisCollider`, or make this "
                                      "collider a trigger and use OnTriggerEnter and OnTriggerExit here",
                     body->name, body->name);
            physics_warn(e, n, what, why);
        } else if (said) {
            char what[512], why[1024];
            snprintf(what, sizeof what, "%s, whose %s never %s on a collider's object under a PurrRigidbody",
                     n->owned[i].component->name, never.s, said > 1 ? "run" : "runs");
            snprintf(why, sizeof why, "because only scripts on the body's object, %s, get collisions, as in Unity. Move "
                                      "it to a script on %s and read `collision.GetContact(0).thisCollider`. "
                                      "OnTriggerEnter and OnTriggerExit do run here",
                     body->name, body->name);
            physics_warn(e, n, what, why);
        }
        free(never.s);
    }
}

static void physics_filter(emitter *e, const node *n, const bool off, const int depth)
{
    if (!off) {
        unity_layer_filter(&e->out, depth, "Box3D.CollisionFilter", n->layer, physics_layer_rows(e->p));
        return;
    }
    indent(&e->out, depth);
    puts_(&e->out, "Box3D.CollisionFilter { category = 0, mask = 0x0 };\n");
}

static void physics_more_part(emitter *e, node *n, const physics_laid *laid, const node *body, const bool mass, const bool solid,
                              const int depth)
{
    const owned *o = laid->o;
    const physics_kind kind = laid->kind;
    physics_part_begin(e, n, kind, laid->place, 0, "Box3D.Part", depth);
    physics_part_mark(e, laid->collider, 0, depth + 1);
    if (body != n) physics_part_hears(e, n, o, "Box3D", true, depth + 1, true); // A part's second of a kind
    if (body != n) active_body(e, n, depth + 1, "Box3D"); // Out of the body above it where its object is off
    physics_shape(e, n, o, kind, body, mass, solid, true, depth + 1);
    physics_mixing(e, n, o, depth + 1);
    made_at(e, n, "Box3D", depth + 1); // Its Transform is none of its own, so its scale is its object's
    physics_filter(e, n, physics_number(o, "m_Enabled", 1) == 0, depth + 1);
    animator_bone(e, n, o, kind, mass ? body : NULL, depth + 1, NULL); // On a bone, it follows it (unity_animators.inc)
    clip_puts_write(e, n, o, depth + 1); // ...and what clips set of it (unity_clip_match.inc)
    indent(&e->out, depth);
    puts_(&e->out, "}\n");
}

// A CharacterController as the Box3D package's: a kinematic body of its own, upright, which its glue sends to the
// object's Transform at each step (unity.json, MoverAtTransform) with its Target; its capsule, sized by the object's
// scale as a CapsuleCollider along Y is, around its Center scaled along the world's axes (where it would be on the
// object unturned); and the controller's settings, which code reads and its moves go by
static void physics_controller_write(emitter *e, node *n, const owned *cc, const int depth)
{
    indent(&e->out, depth);
    puts_(&e->out, physics_number(cc, "m_Rewind", 0) != 0 ? "Box3D.Body { type = Box3D.BodyType.Kinematic, rewind = true };\n"
                                                          : "Box3D.Body { type = Box3D.BodyType.Kinematic };\n");
    physics_collider_only(e, n, PHYSICS_ONLY_NEED, depth);
    active_body(e, n, depth, "Box3D"); // Out of the physics where its object is off (unity_active.inc)
    const physics_frame f = physics_frame_of(n);
    double s[3], center[3], offset[3];
    physics_lossy(n, &f, s);
    read_vector(cc, "m_Center", 3, center);
    for (int a = 0; a < 3; a++) offset[a] = physics_clean(center[a] * s[a]);
    const double r = fabs(physics_number(cc, "m_Radius", 0.5)) * fmax(fabs(s[0]), fabs(s[2]));
    const double h = fabs(physics_number(cc, "m_Height", 2)) * fabs(s[1]);
    text values = {0};
    puts_(&values, "");
    if (r != 0.5) physics_put(&values, "radius", r);
    if (h != 2) physics_put(&values, "height", h);
    if (offset[0] != 0 || offset[1] != 0 || offset[2] != 0) physics_put_vector(&values, "offset", offset);
    const physics_material m = physics_material_of(e->p, cc); // What a body rubs and bounces on, as it does on any collider
    if (m.friction != 0.6) physics_put(&values, "friction", m.friction);
    if (m.bounce != 0) physics_put(&values, "bounce", m.bounce);
    indent(&e->out, depth);
    if (values.n) putf(&e->out, "Box3D.Capsule { %s };\n", values.s);
    else puts_(&e->out, "Box3D.Capsule;\n");
    free(values.s);
    static const char *const keys[] = {"m_SlopeLimit", "m_StepOffset", "m_SkinWidth", "m_MinMoveDistance"};
    static const char *const fields[] = {"slopeLimit", "stepOffset", "skinWidth", "minMoveDistance"};
    static const double unity[] = {45, 0.3, 0.08, 0.001};
    text settings = {0};
    puts_(&settings, "");
    for (int i = 0; i < 4; i++) {
        const double v = physics_number(cc, keys[i], unity[i]);
        if (v != unity[i]) physics_put(&settings, fields[i], v);
    }
    // What its capsule was sized by, which code that asks its height, radius or center divides by
    double scale[3];
    for (int a = 0; a < 3; a++) scale[a] = physics_clean(s[a]);
    if (scale[0] != 1 || scale[1] != 1 || scale[2] != 1) physics_put_vector(&settings, "scale", scale);
    // Unticked in the Inspector, it's off: a move doesn't move it and nothing meets it, until its code turns it on
    if (physics_number(cc, "m_Enabled", 1) == 0) putf(&settings, "%senabled = false", settings.n ? ", " : "");
    if (physics_number(cc, "m_DetectCollisions", 1) == 0) putf(&settings, "%sdetectCollisions = false", settings.n ? ", " : "");
    indent(&e->out, depth);
    if (settings.n) putf(&e->out, "Box3D.CharacterController { %s };\n", settings.s);
    else puts_(&e->out, "Box3D.CharacterController;\n");
    free(settings.s);
    indent(&e->out, depth);
    puts_(&e->out, "Box3D.Target;\n");
    character_resizes(e, n, depth); // Where code may size its object (unity_moved.inc)
}

// One of a wheel's two friction curves, where it isn't what the package's starts as (`unity`, Unity's own)
static void physics_wheel_friction(text *values, const owned *o, const char *curve, const char *field, const double unity[5])
{
    static const char *const keys[] = {"m_ExtremumSlip", "m_ExtremumValue", "m_AsymptoteSlip", "m_AsymptoteValue", "m_Stiffness"};
    static const char *const fields[] = {"extremumSlip", "extremumValue", "asymptoteSlip", "asymptoteValue", "stiffness"};
    double v[5];
    bool changed = false;
    for (int i = 0; i < 5; i++) {
        char path[64];
        snprintf(path, sizeof path, "%s.%s", curve, keys[i]);
        v[i] = physics_number(o, path, unity[i]);
        changed |= v[i] != unity[i];
    }
    if (!changed) return;
    putf(values, "%s%s = Box3D.WheelFriction { ", values->n ? ", " : "", field); // (all five: a struct written has no more than it says)
    for (int i = 0; i < 5; i++) {
        putf(values, "%s%s = ", i ? ", " : "", fields[i]);
        number(values, v[i]);
    }
    puts_(values, " }");
}

// A PurrWheelCollider as the Box3D package's Wheel, on the body it is on or under: its center where its object and its
// Center put it on the body, and its radius, its travel and where it pushes sized by its object's scale up its
// suspension, each as Unity's WheelCollider's are. Its suspension is along
// the body's own y and it rolls along the body's z however its object is turned, as Unity's
static void physics_wheel_write(emitter *e, const node *n, const owned *o, const node *body, const int depth)
{
    const physics_frame f = physics_frame_of(n);
    double s[3];
    physics_lossy(n, &f, s);
    const double up = fabs(s[1]);
    const physics_placed placed = physics_place_on(n, o, body ? body : n);
    text values = {0};
    puts_(&values, "");
    if (placed.offset[0] != 0 || placed.offset[1] != 0 || placed.offset[2] != 0) physics_put_vector(&values, "center", placed.offset);
    // Each the name Unity saves it under, the package's, what it starts as in both, and whether it is a length
    static const struct {
        const char *key, *field;
        double unity;
        bool length;
    } fields[] = {
        {"m_Radius", "radius", 0.5, true},
        {"m_Mass", "mass", 20, false},
        {"m_WheelDampingRate", "dampingRate", 0.25, false},
        {"m_SuspensionDistance", "suspensionDistance", 0.3, true},
        {"m_ForceAppPointDistance", "forceAppPointDistance", 0, true},
        {"m_SuspensionSpring.spring", "spring", 35000, false},
        {"m_SuspensionSpring.damper", "damper", 4500, false},
        {"m_SuspensionSpring.targetPosition", "targetPosition", 0.5, false},
    };
    for (size_t i = 0; i < sizeof fields / sizeof fields[0]; i++) {
        const double v = physics_number(o, fields[i].key, fields[i].unity) * (fields[i].length ? up : 1);
        if (v != fields[i].unity) physics_put(&values, fields[i].field, v);
    }
    static const double forward[5] = {0.4, 1, 0.8, 0.5, 1}, sideways[5] = {0.2, 1, 0.5, 0.75, 1};
    physics_wheel_friction(&values, o, "m_ForwardFriction", "forwardFriction", forward);
    physics_wheel_friction(&values, o, "m_SidewaysFriction", "sidewaysFriction", sideways);
    const uint32_t excluded = (uint32_t)(int64_t)physics_number(o, "m_ExcludeLayers.m_Bits", 0);
    if (excluded) putf(&values, "%smask = %lld", values.n ? ", " : "", ~(long long)excluded);
    if (physics_number(o, "m_Enabled", 1) == 0) putf(&values, "%senabled = false", values.n ? ", " : "");
    indent(&e->out, depth);
    if (values.n) putf(&e->out, "Box3D.Wheel { %s };\n", values.s);
    else puts_(&e->out, "Box3D.Wheel;\n");
    free(values.s);
    wheel_resizes(e, n, body ? body : n, depth); // Where code may size its object (unity_moved.inc)
}

// A PurrCar as the Box3D package's Car, beside its PurrRigidbody's Body: what isn't what the package's starts as
static void physics_car_write(emitter *e, const owned *o, const int depth)
{
    static const char *const drives[] = {"Rear", "Front", "All"}; // (as CarDrive has them, in C# and in the package)
    text values = {0};
    puts_(&values, "");
    const int drive = (int)physics_number(o, "m_Drive", 0);
    if (drive == 1 || drive == 2) putf(&values, "drive = Box3D.CarDrive.%s", drives[drive]);
    for (size_t i = 0; i < sizeof car_fields / sizeof car_fields[0]; i++) {
        const double v = physics_number(o, car_fields[i].key, car_fields[i].starts);
        if (v != car_fields[i].starts) physics_put(&values, car_fields[i].field, v);
    }
    indent(&e->out, depth);
    if (values.n) putf(&e->out, "Box3D.Car { %s };\n", values.s);
    else puts_(&e->out, "Box3D.Car;\n");
    free(values.s);
}

// An entity's physics as the Box3D package's components: its Rigidbody's Body, its CharacterController's
// (physics_controller_write), or a static body of its colliders' own, or for one under a Rigidbody a part of that
// body; then its colliders' shapes, the first of each kind its own and each after it a part of its own
// (physics_more_part): on an object with a CharacterController, whose capsule is its own, each CapsuleCollider is a
// part; and its wheel's Wheel, on the body's own entity or a part of it. With no Box3D in the build, an error that says
// to add it.
static void physics_write(emitter *e, node *n, const int depth)
{
    if (!physics_components[0].name) return;
    if (!physics_entity(n)) return;
    if (!unity_rules_of(&e->p->mappings, "Box3D.Body")) {
        const owned *o = physics_owned(n, PHYSICS_RIGIDBODY);
        if (!o) o = physics_controller(n);
        if (!o) o = physics_wheel(n);
        for (int k = PHYSICS_BOX; !o && k <= PHYSICS_TERRAIN; k++) {
            const owned **all;
            if (physics_colliders(n, (physics_kind)k, &all) > 0) o = all[0];
            free((void *)all);
        }
        if (o && physics_said_here(e, o)) {
            char *object = object_said(e, n);
            say_error_at(e->file->local, 0, 0,
                         "%s has a %s, but the build has no Box3D package. Build with purr unity, which adds "
                         "it, or run `purr add box3d`", object, physics_said_key(physics_kind_named(o->component)));
            e->p->failed = true;
            free(object);
        }
        return;
    }
    const owned *cc = physics_controller(n);
    const owned *rb = cc ? NULL : physics_owned(n, PHYSICS_RIGIDBODY);
    const owned *wheel = physics_wheel(n);
    const node *body = cc ? NULL : physics_body(n);
    const bool shaped = physics_shaped(n);
    text values = {0};
    puts_(&values, "");
    if (cc) {
        physics_controller_write(e, n, cc, depth);
    } else if (rb) {
        if (physics_number(rb, "m_IsKinematic", 0) != 0) puts_(&values, "type = Box3D.BodyType.Kinematic");
        if (physics_number(rb, "m_UseGravity", 1) == 0) physics_put(&values, "gravityScale", 0);
        const double linear = physics_renamed(rb, "m_LinearDamping", "m_Drag", 0);
        const double angular = physics_renamed(rb, "m_AngularDamping", "m_AngularDrag", 0.05);
        if (linear != 0) physics_put(&values, "linearDamping", linear);
        if (angular != 0) physics_put(&values, "angularDamping", angular);
        if (physics_number(rb, "m_CollisionDetection", 0) == 2) puts_(&values, values.n ? ", bullet = true" : "bullet = true");
        if (physics_number(rb, "m_Rewind", 0) != 0) puts_(&values, values.n ? ", rewind = true" : "rewind = true");
        // Its Mass, whatever its colliders' volumes (0 would be the package's "from their densities"; Unity holds a
        // mass to 1e-7 and more), and its own Center Of Mass where Automatic Center Of Mass is off
        physics_put(&values, "mass", fmax(fabs(physics_number(rb, "m_Mass", 1)), 1e-7));
        if (physics_number(rb, "m_ImplicitCom", 1) == 0) {
            double center[3];
            read_vector(rb, "m_CenterOfMass", 3, center);
            puts_(&values, ", automaticCenterOfMass = false");
            physics_put_vector(&values, "centerOfMass", center);
        }
        indent(&e->out, depth);
        putf(&e->out, "Box3D.Body { %s };\n", values.s);
        if (!body_at_bone(e, n, "Box3D", depth)) { // Under another's object, which code may move (unity_moved.inc)
            body_left_at(e, n, "Box3D", depth);
            body_shaped_at(e, n, "Box3D", false, depth);
        }
        active_body(e, n, depth, "Box3D"); // Out of the physics where its object is off (unity_active.inc)
        const owned *car = purr_extra_owned(n, &car_component);
        if (car) physics_car_write(e, car, depth);
        // Its Constraints as the package's locks, an axis a bit (RigidbodyConstraints: FreezePositionX is 2 up to
        // FreezeRotationZ's 64). Box3D locks the world's axes, as Unity's position constraints are. A body whose class's
        // code reads or sets them (physics_sent), or in a game whose code does another object's (the facts'
        // "locksEveryBody"), has the settings with none locked too, which that code locks
        const long frozen = (long)physics_number(rb, "m_Constraints", 0);
        const double slow = physics_number(rb, "m_IsKinematic", 0) != 0 ? -1 : physics_sleep_speed(e->p, false);
        if ((frozen & 126) || slow >= 0 || physics_sent(n, PHYSICS_SETTINGS_NEED) || e->p->locks_every_body) {
            static const char *const locks[] = {"lockPositionX", "lockPositionY", "lockPositionZ",
                                                "lockRotationX", "lockRotationY", "lockRotationZ"};
            text set = {0};
            puts_(&set, "");
            for (int a = 0; a < 6; a++) {
                if (frozen & (2L << a)) putf(&set, "%s%s = true", set.n ? ", " : "", locks[a]);
            }
            if (slow == 0) puts_(&set, set.n ? ", sleeping = false" : "sleeping = false");
            if (slow > 0) physics_put(&set, "sleepSpeed", slow);
            indent(&e->out, depth);
            if (set.n) putf(&e->out, "Box3D.BodySettings { %s };\n", set.s);
            else puts_(&e->out, "Box3D.BodySettings;\n");
            free(set.s);
        }
        // What its class's code sends it to a place with (physics_sent), or any code another's (the facts'
        // "sendsEveryBody"), there from the start and set when it's sent
        if (physics_sent(n, PHYSICS_TARGET_NEED) || e->p->sends_every_body) {
            indent(&e->out, depth);
            puts_(&e->out, "Box3D.Target;\n");
        }
    } else if (!body && shaped) {
        puts_(&values, "type = Box3D.BodyType.Static");
        if (physics_no_transform(e, n)) {
            // Where Unity has it in the world, which nothing moves: Box3D's own defaults left out
            const trs at = world_of(n);
            if (at.pos[0] != 0 || at.pos[1] != 0 || at.pos[2] != 0) physics_put_vector(&values, "position", at.pos);
            if (at.rot[0] != 0 || at.rot[1] != 0 || at.rot[2] != 0 || at.rot[3] != 1) {
                putf(&values, ", rotation = quaternion(");
                for (int a = 0; a < 4; a++) {
                    if (a) puts_(&values, ", ");
                    number(&values, at.rot[a]);
                }
                puts_(&values, ")");
            }
        }
        indent(&e->out, depth);
        putf(&e->out, "Box3D.Body { %s };\n", values.s);
        body_shaped_at(e, n, "Box3D", true, depth); // (unity_moved.inc)
        physics_collider_only(e, n, PHYSICS_ONLY_NEED, depth);
        active_body(e, n, depth, "Box3D"); // Out of the physics where its object is off (unity_active.inc)
    } else if (body && (shaped || wheel)) {
        indent(&e->out, depth);
        puts_(&e->out, "Box3D.Part;\n");
        physics_part_hears(e, n, NULL, "Box3D", true, depth, false); // Where its object's scripts hear its touches
        physics_part_unheard(e, n, body);
        if (shaped && !wheel) active_body(e, n, depth, "Box3D"); // Its shapes out of the body where its object is off
    }
    free(values.s);
    if (wheel) {
        physics_wheel_write(e, n, wheel, body, depth);
        if (!rb && !cc && (body || !shaped)) active_body(e, n, depth, "Box3D"); // Out of its car where its object is off
    }
    const node *on = body ? body : n; // Scenery's colliders are on its own static body
    const bool mass = body != NULL;
    const bool solid = mass && physics_volume(body, body, false) > 0;
    // Those the object's own entity has (physics_lay), then the others, each a part of its own. A shape is on its object's
    // layer (unity_layer_filter), as Unity's collider is on its GameObject's, and off (a filter of no category and no
    // mask) where the Inspector has it off and code turns it on (physics_switchable)
    physics_laid *all;
    const int count = physics_lay(n, &all);
    bool filtered = cc != NULL, off = false; // (a controller's capsule is under one)
    const owned *mixes = cc; // Whose material says how they all mix (physics_lay): a controller's capsule is the entity's own
    const physics_laid *first = NULL; // The entity's first collider, and the others' kinds: which follows a bone (animator_bone)
    text others = {0};
    for (int i = 0; i < count; i++) {
        if (!all[i].own) continue;
        physics_shape(e, n, all[i].o, all[i].kind, on, mass, solid, !first, depth);
        filtered = true;
        if (!mixes && physics_mixed(n, all[i].o) >= 0) mixes = all[i].o;
        off = off || physics_number(all[i].o, "m_Enabled", 1) == 0;
        if (!first) first = &all[i];
        else putf(&others, "%s%s", others.n ? " and " : "", physics_keys[all[i].kind]);
    }
    if (mixes) physics_mixing(e, n, mixes, depth);
    if (filtered) physics_filter(e, n, off, depth);
    if (first) animator_bone(e, n, first->o, first->kind, body, depth, others.s); // On a bone, it follows it (unity_animators.inc)
    if (first || cc || wheel) made_at(e, n, "Box3D", depth); // The scale its shapes were sized by, where code sets one
    free(others.s);
    for (int i = 0; i < count; i++) {
        if (!all[i].own) physics_more_part(e, n, &all[i], on, mass, solid, depth);
    }
    free(all);
    if (rb) physics_joints_write(e, n, depth); // Its joints, each an entity under its own (unity_joints.inc)
}

// ---------------------------------------------------------------------------
// The project's settings: Unity's Time and Physics

// What a Unity settings asset of the project's (ProjectSettings/<file>) says, malloc'd, or NULL where it has none
static char *physics_settings_text(const project *p, const char *file)
{
    text path = {0};
    put(&path, p->assets, p->project_length);
    putf(&path, "ProjectSettings/%s", file);
    char *body = disk_read(path.s, NULL);
    free(path.s);
    return body;
}

// ...as its document's top map, or NULL
static yaml_node *physics_settings_read(const project *p, const char *file, yaml_file *f)
{
    char *body = physics_settings_text(p, file);
    memset(f, 0, sizeof *f);
    if (!body || !yaml_read(body, f)) {
        free(body);
        return NULL;
    }
    free(body);
    return f->count ? f->documents[0].body : NULL;
}

// What leaves a settings file unread, or read only as far as it goes: how a line of it starts, what that says it is, and
// what to do
typedef struct settings_fault {
    const char *line, *what, *fix;
} settings_fault;

static bool has_line(const char *body, const char *start)
{
    const size_t length = strlen(start);
    while (body && strncmp(body, start, length) != 0) {
        body = strchr(body, '\n');
        if (body) body++;
    }
    return body != NULL;
}

static const settings_fault *physics_settings_fault(const char *body)
{
    static const settings_fault known[] = {
        {"<<<<<<< ", "has merge conflict markers", "Resolve the conflict and build again"},
        {"version https://git-lfs.github.com/spec/", "is a Git LFS pointer", "Run `git lfs pull` and build again"},
    };
    static const settings_fault other = {
        NULL, "can't be read",
        "Set Asset Serialization to Force Text in Project Settings > Editor and save the project, or restore the file"};
    for (size_t i = 0; i < sizeof known / sizeof known[0]; i++) {
        if (has_line(body, known[i].line)) return &known[i];
    }
    yaml_file f;
    const bool read = yaml_read(body, &f) && f.count && f.documents[0].body && f.documents[0].body->kind == YAML_MAP;
    yaml_free(&f);
    return read ? NULL : &other;
}

static void settings_warn(const char *file, const char *format, ...) __attribute__((format(printf, 2, 3)));

// A warning at ProjectSettings/<file>
static void settings_warn(const char *file, const char *format, ...)
{
    char path[256], said[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(said, sizeof said, format, args);
    va_end(args);
    snprintf(path, sizeof path, "ProjectSettings/%s", file);
    say_warning_at(path, 0, 0, "%s", said);
}

// Whether the project has a settings file the build can't read, or not all of, which it says: each setting it doesn't find
// is Unity's default, as with no file, which is no fault. `defaults` says which those are. Asked once a build for each file
static bool physics_settings_unread(const project *p, const char *file, const char *defaults)
{
    char *body = physics_settings_text(p, file);
    const settings_fault *fault = body ? physics_settings_fault(body) : NULL;
    if (fault) {
        settings_warn(file, "this file %s, so the simulation may use Unity's default %s. %s", fault->what, defaults, fault->fix);
    }
    free(body);
    return fault != NULL;
}

// ---------------------------------------------------------------------------
// Unity's layers: the one a collider is on, which layers each meets, and the names the game's code says them by. 2D's
// physics (unity_physics2d.inc) takes the same: the matrix read from its own settings file (Physics2DSettings.asset
// has its own, in the same form) and the filter written as its own package's component, each named where it's called.

#define LAYER_MATRIX_KEY "m_LayerCollisionMatrix"
#define PHYSICS_DEFAULTS "settings, where every layer collides with every other" // ...of a file with a matrix
#define NO_TOP_SPIN 1e9 // The most either's top spin is written as: Unity's may be infinite, and Purr has no number that is

// A settings file's Layer Collision Matrix (LAYER_MATRIX_KEY in ProjectSettings/<file>) into `rows`: for each layer, a bit
// for each layer its colliders meet. Unity writes the rows as an array of 32-bit numbers (yaml_packed_count). A file, or a
// matrix, the project hasn't is Unity's default: every layer meets every other. So is a matrix whose line can't be read,
// which is said, with `page`, the page of Project Settings that has it: this is asked once a build for each file. (Unity
// keeps a matrix cut short as short as it is when a box of it is changed, and writes all of it where its line is gone.)
// A whole file that can't be read is said by physics_settings_unread.
static void unity_layer_matrix(const project *p, const char *file, const char *page, uint32_t rows[UNITY_LAYERS])
{
    for (int i = 0; i < UNITY_LAYERS; i++) rows[i] = UINT32_MAX;
    yaml_file f;
    const yaml_node *matrix = yaml_get(physics_settings_read(p, file, &f), LAYER_MATRIX_KEY);
    const char *packed = matrix && matrix->kind == YAML_SCALAR ? matrix->text : NULL;
    if (packed && yaml_packed_count(packed, sizeof rows[0]) == UNITY_LAYERS) {
        for (size_t i = 0; i < UNITY_LAYERS; i++) rows[i] = (uint32_t)yaml_packed_at(packed, sizeof rows[0], i);
    } else if (matrix && (!packed || packed[0])) {
        // What is there instead, so that a warning someone sends says which form it is
        char found[128] = "a list";
        const size_t n = packed ? strlen(packed) : 0;
        if (packed) snprintf(found, sizeof found, "%zu characters ending in \"%s\"", n, packed + (n > 8 ? n - 8 : 0));
        settings_warn(file, "Cheetah can't read which layers collide (the Layer Collision Matrix in Project "
                      "Settings > %s), so in the match every layer collides with every other. Update PurrNet Cheetah: a newer "
                      "Unity can save the matrix in a way this version doesn't know. If the warning stays, close Unity, open "
                      "ProjectSettings/%s in a text editor, delete the line that starts with " LAYER_MATRIX_KEY ", open Unity, set "
                      "the matrix again and save the project. (Cheetah found %s there, instead of 256 hex digits.)",
                      page, file, found);
    }
    yaml_free(&f);
}

// The 3D physics' matrix (DynamicsManager.asset's), read once for the project
static const uint32_t *physics_layer_rows(project *p)
{
    if (!p->layer_rows_read) unity_layer_matrix(p, "DynamicsManager.asset", "Physics", p->layer_rows);
    p->layer_rows_read = true;
    return p->layer_rows;
}

// The filter of an object's colliders on `layer`, as the package's `component` (Box3D.CollisionFilter): its category
// the layer's bit, and its mask the layers the layer's row of the matrix meets and bit 32, which is the queries'. Box3D
// has two shapes meet where each one's category is in the other's mask, as the matrix's layers do (it's the same both
// ways). A query of Unity's (the lowering's UnityQueryFilter) is of every category with the layers it asks for as its
// mask, so it meets a collider whose layer it asks for, by bit 32, even where that layer meets no other layer (a row
// of none): bit 32 is past Unity's 32 layers, no collider's category, so no two colliders meet by it.
static void unity_layer_filter(text *out, const int depth, const char *component, const int layer, const uint32_t rows[UNITY_LAYERS])
{
    indent(out, depth);
    putf(out, "%s { category = %llu, mask = 0x%llX };\n", component, 1ULL << layer,
         (unsigned long long)rows[layer] | 1ULL << 32);
}

static const uint32_t *physics2d_layer_rows(project *p);

// Unity's own names of its layers, which a project's Tags and Layers has unless it says otherwise
static const char *const layer_builtins[UNITY_LAYERS] = {"Default", "TransparentFX", "Ignore Raycast", NULL, "Water", "UI"};

// UnityEngine.LayerColliders, which a layer set from code calls (the lowering's UnitySetLayer), by the physics packages
// in the build: the filter of the object's own colliders, its category the layer's bit and its mask what the layer's row
// of the package's matrix meets and bit 32, the queries', as unity_layer_filter bakes one. A 2D object on Default whose
// row meets every layer is baked without a filter (physics2d_filter), so it's given one, which comes in at the tick's
// end. A 3D filter of no category is a collider code turned off (`collider.enabled = false`): it stays off, and comes
// back on on the new layer. A 2D one turned off is the filter's `off`, which the layer leaves as it is. Where the code
// changes Physics 2D's matrix (`live2d`), a 2D filter meets every layer and is `layered`, as physics2d_filter bakes every
// one there: the match's rows say which layers meet. One of a PlatformEffector2D's Collider Mask, whose category has bit
// 32 too (physics2d_filter), keeps that mask on every layer. The lowering writes the same text for a folder's C#
// (Lowerer.Unity.Physics.Layers.cs, LayerColliders): change both together.
static void layer_colliders(text *t, const bool box3d, const bool box2d, const bool live2d)
{
    puts_(t, "\n// An object's colliders on the layer code set (UnitySetLayer): the filter of its own entity's, as the build\n"
             "// bakes one on its object's layer\nnamespace UnityEngine\n{\n"
             "    void LayerColliders(mut World world, Entity entity, int layer)\n    {\n");
    if (box3d) {
        puts_(t, "        if (world.TryGet<Box3D.CollisionFilter>(entity, out var had) && had.category != 0)\n"
                 "        {\n"
                 "            world.Edit<Box3D.CollisionFilter>(entity, filter)\n"
                 "            {\n"
                 "                filter.category = 1L << layer;\n"
                 "                filter.mask = (long(UnityEngine.LayerMatrix.COLLIDES[layer]) & 0xFFFFFFFFL) | 0x100000000L;\n"
                 "            }\n"
                 "        }\n");
    }
    if (box2d && live2d) {
        puts_(t, "        if (world.Has<Box2D.CollisionFilter>(entity))\n"
                 "        {\n"
                 "            world.Edit<Box2D.CollisionFilter>(entity, filter)\n"
                 "            {\n"
                 "                filter.layered = (filter.category & 0x100000000L) == 0;\n"
                 "                filter.mask = filter.layered ? 0x1FFFFFFFFL : filter.mask;\n"
                 "                filter.category = 1L << layer | (filter.category & 0x100000000L);\n"
                 "            }\n"
                 "        }\n"
                 "        else if (world.Has<Box2D.Body>(entity) || world.Has<Box2D.Part>(entity))\n"
                 "        {\n"
                 "            entity.Add(Box2D.CollisionFilter { category = 1L << layer, mask = 0x1FFFFFFFFL, layered = true });\n"
                 "        }\n");
    } else if (box2d) {
        puts_(t, "        long mask2D = (long(UnityEngine.LayerMatrix2D.COLLIDES[layer]) & 0xFFFFFFFFL) | 0x100000000L;\n"
                 "        if (world.Has<Box2D.CollisionFilter>(entity))\n"
                 "        {\n"
                 "            world.Edit<Box2D.CollisionFilter>(entity, filter)\n"
                 "            {\n"
                 "                filter.mask = (filter.category & 0x100000000L) != 0 ? filter.mask : mask2D;\n"
                 "                filter.category = 1L << layer | (filter.category & 0x100000000L);\n"
                 "            }\n"
                 "        }\n"
                 "        else if (world.Has<Box2D.Body>(entity) || world.Has<Box2D.Part>(entity))\n"
                 "        {\n"
                 "            entity.Add(Box2D.CollisionFilter { category = 1L << layer, mask = mask2D });\n"
                 "        }\n");
    }
    puts_(t, "    }\n}\n");
}

// UnityEngine.PhysicsStep3D and PhysicsStep2D, the steps `[Before(Stages.Physics)]` and `[After(Stages.Physics)]` name
// (the facts' "physicsSteps", TickOrder): each is the package's own stages where the build has the package, and a stage
// with nothing in it where it hasn't, which orders nothing. The lowering names these and no package: one assembly's code
// can't know which packages the project has, and a package's name in the lowered text brings that package into the build
// (unity_physics_packages).
static void layer_steps(text *t, const bool box3d, const bool box2d)
{
    puts_(t, "\n// Where each physics package steps, for a system that sets a layer to be before: the package's own stages\n"
             "// where the build has it, and a stage with nothing in it where it hasn't\nnamespace UnityEngine\n{\n");
    puts_(t, box3d ? "    using PhysicsStep3D = Box3D.PhysicsStages;\n" : "    enum PhysicsStep3D\n    {\n        Step\n    }\n");
    puts_(t, box2d ? "    using PhysicsStep2D = Box2D.PhysicsStages;\n" : "    enum PhysicsStep2D\n    {\n        Step\n    }\n");
    puts_(t, "}\n");
}

// The systems that keep an object's second collider of a kind on the object's layer where code sets one: each such
// collider is a part of its own, an entity under the object's (physics_part_begin: a Box3D.Part or a Box2D.Part, with no
// UnityEngine.Source of its own), which LayerColliders can't reach, as nothing in Purr lists an entity's children. So
// once a tick, before the step, each such part reads its object's layer and takes its filter where it isn't on it:
// from the step of the tick that sets it, or the next one's (where the object's layer was added, or the system ran
// first). Each runs once a tick over a query, not for each entity, so a part that's only in a prefab nothing spawns
// says nothing ("never runs" is said of a system for each entity), of a system the game's author didn't write. Written
// only where code sets layers and such parts were baked, for each package that has them. Where the code changes Physics
// 2D's matrix (`live2d`), a 2D part's filter meets every layer and is `layered`, as layer_colliders' is.
static void layer_parts(text *t, const bool box3d, const bool box2d, const bool live2d)
{
    if (box3d) {
        puts_(t, "\n// Each second collider of a kind on an object (a part of its own) on the object's layer, where code sets one\n"
                 "namespace UnityEngine\n{\n"
                 "    [Before(Box3D.PhysicsStages.Step)]\n"
                 "    system PartLayers3D(mut World world, query (Box3D.CollisionFilter filter, with Box3D.Part, without UnityEngine.Source) parts)\n"
                 "    {\n"
                 "        foreach (var part in parts)\n"
                 "        {\n"
                 "            int layer = world.TryGet<UnityEngine.Layer>(world.Parent(part.entity), out var on) ? on.value : 0;\n"
                 "            if (part.filter.category == 1L << layer || part.filter.category == 0)\n"
                 "            {\n"
                 "                continue;\n"
                 "            }\n"
                 "            world.Edit<Box3D.CollisionFilter>(part.entity, changed)\n"
                 "            {\n"
                 "                changed.category = 1L << layer;\n"
                 "                changed.mask = (long(UnityEngine.LayerMatrix.COLLIDES[layer]) & 0xFFFFFFFFL) | 0x100000000L;\n"
                 "            }\n"
                 "        }\n"
                 "    }\n}\n");
    }
    if (box2d) {
        // A 2D part on Default with no filter is on its object's layer while that's Default
        puts_(t, "\n// Each second 2D collider of a kind on an object (a part of its own) on the object's layer, where code sets one\n"
                 "namespace UnityEngine\n{\n"
                 "    [Before(Box2D.PhysicsStages.Step)]\n"
                 "    system PartLayers2D(mut World world, query (with Box2D.Part, without UnityEngine.Source) parts)\n"
                 "    {\n"
                 "        foreach (var each in parts)\n"
                 "        {\n"
                 "            int layer = world.TryGet<UnityEngine.Layer>(world.Parent(each.entity), out var on) ? on.value : 0;\n"
                 "            long mask = ");
        puts_(t, live2d ? "0x1FFFFFFFFL;\n" : "(long(UnityEngine.LayerMatrix2D.COLLIDES[layer]) & 0xFFFFFFFFL) | 0x100000000L;\n");
        puts_(t, "            if (world.TryGet<Box2D.CollisionFilter>(each.entity, out var filter))\n"
                 "            {\n"
                 "                if ((filter.category & 0xFFFFFFFFL) == 1L << layer)\n"
                 "                {\n"
                 "                    continue;\n"
                 "                }\n"
                 "                world.Edit<Box2D.CollisionFilter>(each.entity, changed)\n"
                 "                {\n"
                 "                    changed.mask = (changed.category & 0x100000000L) != 0 ? changed.mask : mask;\n");
        if (live2d) puts_(t, "                    changed.layered = (changed.category & 0x100000000L) == 0;\n");
        puts_(t, "                    changed.category = 1L << layer | (changed.category & 0x100000000L);\n");
        puts_(t, "                }\n"
                 "            }\n"
                 "            else if (layer != 0)\n"
                 "            {\n");
        puts_(t, live2d ? "                each.entity.Add(Box2D.CollisionFilter { category = 1L << layer, mask = mask, layered = true });\n"
                        : "                each.entity.Add(Box2D.CollisionFilter { category = 1L << layer, mask = mask });\n");
        puts_(t, "            }\n"
                 "        }\n"
                 "    }\n}\n");
    }
}

// What the build declares of the layers, after `before` (malloc'd, or NULL; taken): each layer the game's code names,
// its number (`LayerMask.NameToLayer`) and its bit (`LayerMask.GetMask`) by the project's Tags and Layers
// (ProjectSettings/TagManager.asset's `layers`), -1 and none for a name the project hasn't, as Unity's are, which is
// said; where its code reads an object's layer, the component an object on a layer other than Default has
// (UnityEngine.Layer: write_entity); and where it reads the Layer Collision Matrix, the matrix, and Physics 2D's where
// it reads that one. Where it sets an object's layer, what that does to the object's colliders (layer_colliders,
// layer_parts) by the physics packages in the build, with each one's matrix. NULL where there's nothing to declare and
// nothing before. A folder's C# has the lowering write the same for its one text, but for the parts.
static char *layer_declarations(project *p, char *before)
{
    const bool box3d = p->layers_set && unity_rules_of(&p->mappings, "Box3D.Body");
    const bool box2d = p->layers_set && unity_rules_of(&p->mappings, "Box2D.Body");
    // The steps are named by code that sets a layer, and by `[Before(Stages.Physics)]`, `[After(Stages.Physics)]`
    const bool steps = p->layers_set || p->physics_steps;
    p->layer_matrix = p->layer_matrix || box3d || clips_switch_3d; // (a clip that turns a collider on has it meet its layer's again)
    p->object_layers = p->object_layers || clips_switch_3d;
    // Where the code changes Physics 2D's matrix, the match's rows start from the project's (physics2d_statics)
    p->layer_matrix_2d = p->layer_matrix_2d || box2d || p->layers_live_2d;
    // An assembly's code that reads the matrix as the project's can't see what another's changes as the game runs: the
    // lowering of one assembly knows only its own code (Lowerer.Unity.Physics2D.LayerMatrix.cs)
    if (p->matrix_2d_read && p->matrix_2d_set) {
        say_error_at(NULL, 0, 0, "simulated code in assembly %s reads Physics 2D's Layer Collision Matrix, but doesn't see the "
                     "changes assembly %s makes to it at runtime. Read it through a method in %s that %s calls",
                p->matrix_2d_read, p->matrix_2d_set, p->matrix_2d_set, p->matrix_2d_read);
        p->failed = true;
    }
    if (!p->layer_count && !p->object_layers && !p->layer_matrix && !p->layer_matrix_2d && !steps) return before;
    text t = {0};
    puts_(&t, before ? before : "");
    if (before) puts_(&t, "\n");
    free(before);
    if (p->layer_count) {
        const bool unread = physics_settings_unread(p, "TagManager.asset", "layers");
        yaml_file f;
        const yaml_node *tags = physics_settings_read(p, "TagManager.asset", &f);
        const yaml_node *names = yaml_get(tags, "layers");
        int *numbers = grab(sizeof *numbers * (size_t)p->layer_count);
        for (int i = 0; i < p->layer_count; i++) {
            numbers[i] = -1;
            for (int k = 0; k < UNITY_LAYERS && numbers[i] < 0; k++) {
                const char *name = names && names->kind == YAML_SEQ ? (k < names->count && names->items[k]->kind == YAML_SCALAR ? names->items[k]->text : NULL)
                                                                    : layer_builtins[k];
                if (name && strcmp(name, p->layers[i].layer) == 0) numbers[i] = k;
            }
            if (numbers[i] < 0 && !unread) {
                say_warning_at("ProjectSettings/TagManager.asset", 0, 0,
                               "simulated code uses the layer \"%s\", which isn't in the "
                               "project. Add it in Project Settings > Tags and Layers, or fix the name in "
                               "LayerMask.NameToLayer or GetMask", p->layers[i].layer);
            }
        }
        yaml_free(&f);
        puts_(&t, "// Unity's layers that the game's C# names, by the project's Tags and Layers: each one's number\n"
                  "// (LayerMask.NameToLayer), -1 for one the project hasn't\nnamespace UnityEngine.Layers\n{\n");
        for (int i = 0; i < p->layer_count; i++) putf(&t, "    const int %s = %d;\n", p->layers[i].name, numbers[i]);
        puts_(&t, "}\n\n// ...and each one's bit (LayerMask.GetMask), none for one the project hasn't\n"
                  "namespace UnityEngine.LayerMasks\n{\n");
        for (int i = 0; i < p->layer_count; i++) {
            putf(&t, "    const int %s = 0x%X;\n", p->layers[i].name, numbers[i] < 0 ? 0u : 1u << numbers[i]);
        }
        puts_(&t, "}\n");
        free(numbers);
    }
    if (p->object_layers) {
        if (p->layer_count) puts_(&t, "\n");
        puts_(&t, "// An object's layer (`gameObject.layer`), where it isn't Default\nnamespace UnityEngine\n{\n"
                  "    component Layer\n    {\n        int value;\n    }\n}\n");
    }
    if (p->layer_matrix) {
        if (p->layer_count || p->object_layers) puts_(&t, "\n");
        const uint32_t *rows = physics_layer_rows(p);
        puts_(&t, "// The Layer Collision Matrix (ProjectSettings/DynamicsManager.asset): for each layer, a bit for each layer\n"
                  "// its colliders meet (Physics.GetIgnoreLayerCollision)\nnamespace UnityEngine.LayerMatrix\n{\n"
                  "    const int[32] COLLIDES = [");
        for (int i = 0; i < UNITY_LAYERS; i++) putf(&t, "%s0x%X", i ? ", " : "", rows[i]);
        puts_(&t, "];\n}\n");
    }
    if (p->layer_matrix_2d) {
        if (p->layer_count || p->object_layers || p->layer_matrix) puts_(&t, "\n");
        const uint32_t *rows = physics2d_layer_rows(p);
        puts_(&t, "// Physics 2D's Layer Collision Matrix (ProjectSettings/Physics2DSettings.asset): for each layer, a bit for\n"
                  "// each layer its 2D colliders meet (Physics2D.GetIgnoreLayerCollision)\nnamespace UnityEngine.LayerMatrix2D\n{\n"
                  "    const int[32] COLLIDES = [");
        for (int i = 0; i < UNITY_LAYERS; i++) putf(&t, "%s0x%X", i ? ", " : "", rows[i]);
        puts_(&t, "];\n}\n");
    }
    if (steps) layer_steps(&t, unity_rules_of(&p->mappings, "Box3D.Body"), unity_rules_of(&p->mappings, "Box2D.Body"));
    if (p->layers_set) {
        layer_colliders(&t, box3d, box2d, p->layers_live_2d);
        layer_parts(&t, box3d && p->parts_3d > 0, box2d && p->parts_2d > 0, p->layers_live_2d);
    }
    return t.s;
}

static void physics2d_settings(const project *p, text *t);
static void project_settings_said(const project *p, const yaml_node *settings, bool flat);

// The source of what the project's settings say of the match (UNITY_PROJECT_PATH), NULL for nothing: with Box3D in the
// build, Physics' gravity, Bounce Threshold and Default Max Angular Speed as the match starts, bodies damped as Unity
// damps them and two materials averaged as Unity does; and with Box2D, Physics 2D's (physics2d_settings).
// A setting the project has no file of is Unity's default, which its editor writes as it opens the project. Fixed
// Timestep is Unity's own physics': the match's rate is given as the game starts.
static char *physics_project_source(const project *p)
{
    text t = {0};
    puts_(&t, "// What the Unity project's settings say of the match, as purr unity read them\n");
    if (unity_rules_of(&p->mappings, "Box3D.Body")) {
        physics_settings_unread(p, "DynamicsManager.asset", PHYSICS_DEFAULTS);
        yaml_file physics;
        const yaml_node *dynamics = physics_settings_read(p, "DynamicsManager.asset", &physics);
        const yaml_node *gravity = yaml_get(dynamics, "m_Gravity");
        const double g[3] = {yaml_number(gravity, "x", 0), yaml_number(gravity, "y", -9.81), yaml_number(gravity, "z", 0)};
        const double bounce = yaml_number(dynamics, "m_BounceThreshold", 2);
        const double top_spin = fabs(yaml_number(dynamics, "m_DefaultMaxAngularSpeed", 50));
        // The simulation's queries meet triggers unless a query says QueryTriggerInteraction.Ignore, as Unity's do by
        // its default setting: a project that turned it off is told, where its simulated code asks
        const bool hit_triggers = yaml_number(dynamics, "m_QueriesHitTriggers", 1) != 0;
        project_settings_said(p, dynamics, false); // (unity_settings.inc)
        if (dynamics) yaml_free(&physics);
        // (each query it lowers asks through UnityQueryFilter: Lowerer.Unity.Physics.Queries.cs)
        if (!hit_triggers && csharp_says(p, (const char *const[]){"UnityQueryFilter(", NULL})) {
            say_warning_at("ProjectSettings/DynamicsManager.asset", 0, 0,
                           "Queries Hit Triggers is off, but simulated queries "
                           "still hit triggers. Pass QueryTriggerInteraction.Ignore to each query that shouldn't, or turn the "
                           "setting on (Project Settings > Physics)");
        }
        puts_(&t, "\nnamespace UnityEngine\n{\n    // Gravity, Bounce Threshold and Default Max Angular Speed (ProjectSettings/DynamicsManager.asset), as "
                  "the match starts:\n    // code that sets one goes over it. And Linear and Angular Damping slow a body once a step, and\n"
                  "    // two Physics Materials average their friction and their bounciness, as in Unity\n"
                  "    event(EarlySpawned) ProjectPhysics(with Main, mut Box3D.Physics physics)\n    {\n        physics.gravity = ");
        put_vector(&t, "float3", 3, g);
        puts_(&t, ";\n        physics.bounceSpeed = ");
        number(&t, bounce);
        puts_(&t, ";\n        Box3D.SetSpinLimit(physics, ");
        number(&t, top_spin <= NO_TOP_SPIN ? top_spin : NO_TOP_SPIN);
        puts_(&t, ");\n        physics.dampOnce = true;\n        physics.frictionMix = Box3D.Mix.Average;\n"
                  "        physics.bounceMix = Box3D.Mix.Average;\n    }\n}\n");
    }
    physics2d_settings(p, &t);
    return t.s;
}

// ---------------------------------------------------------------------------
// Which of purr's packages a Unity project's scenes and prefabs ask for. What its code names, the resolver finds
// (compiler/lsp/packages.c).

typedef struct package_files {
    char **paths;
    int count, capacity;
    int assets; // From which on they are .asset files, where only the packages' prefabs are looked for
    scan_guid_table guids;
    uint32_t (*wanted)(uint32_t found); // Which flags are still looked for once some are found: one file's is enough
    atomic_uint found;
    uint32_t packaged; // SCAN_PACKAGED where a package of the project's has prefabs
    source_list named[MAX_READERS]; // ...and those of them that the files of each reader name
} package_files;

static void collect_package_file(void *user, const char *path, const int ext, const uint64_t stamp)
{
    (void)stamp;
    (void)ext;
    package_files *files = user;
    grow((void **)&files->paths, &files->capacity, files->count, sizeof *files->paths);
    files->paths[files->count++] = dup(path);
}

static void collect_package_asset(void *user, const char *path)
{
    collect_package_file(user, path, 0, 0);
}

static void scan_package_files(void *user)
{
    const file_lane *lane = user;
    package_files *files = lane->user;
    for (int i = lane->first; i < files->count; i += lane->stride) {
        const uint32_t want = files->wanted(atomic_load_explicit(&files->found, memory_order_relaxed));
        if (!want) break;
        const uint32_t flags = scan_unity_file(files->paths[i], &files->guids, (i < files->assets ? want : 0) | files->packaged, false,
                                               files->packaged ? &files->named[lane->first] : NULL, NULL);
        if (flags) atomic_fetch_or_explicit(&files->found, flags, memory_order_relaxed);
    }
}

// Which of the flags `wanted` asks for, and maybe others, are in the prefabs, the scenes and the editor's unsaved
// copies of them, and in the packages' prefabs that those have instances of, or that a field of theirs or of a
// ScriptableObject's asset holds. `scripts`: the GUIDs that are SCAN_SCRIPT.
static uint32_t scan_project(const char *dir, const char *project, uint32_t (*wanted)(uint32_t), const char (*scripts)[33], const int count)
{
    package_files files = {.wanted = wanted};
    packaged_files packaged = packaged_read(project);
    build_scan_guids(&files.guids, scripts, count, packaged.count);
    for (int i = 0; i < packaged.count; i++) {
        if (!ends_with(packaged.items[i].path, ".prefab")) continue;
        scan_guid_insert(&files.guids, packaged.items[i].guid, SCAN_PACKAGED);
        files.packaged = SCAN_PACKAGED;
    }
    static const char *const exts[2] = {".unity", ".prefab"};
    disk_find_multi(dir, exts, 2, collect_package_file, &files);
    char *unsaved = path_join(project, UNITY_UNSAVED_FOLDER);
    if (disk_is_dir(unsaved)) {
        static const char *const uext[1] = {".unity"};
        disk_find_multi(unsaved, uext, 1, collect_package_file, &files);
    }
    free(unsaved);
    files.assets = files.count;
    if (files.packaged) disk_find(dir, ".asset", collect_package_asset, &files);
    read_in_parallel(files.count, scan_package_files, &files);
    for (int i = 0; i < files.count; i++) free(files.paths[i]);
    free(files.paths);
    uint32_t found = atomic_load_explicit(&files.found, memory_order_relaxed);
    source_list named = {0};
    for (int r = 0; r < MAX_READERS; r++) {
        for (int i = 0; i < files.named[r].count; i++) source_list_add(&named, files.named[r].guids[i]);
        free(files.named[r].guids);
        free(files.named[r].buckets);
    }
    for (int i = 0; i < named.count && wanted(found); i++) { // (one can name more)
        const packaged_file *f = packaged_find(&packaged, named.guids[i]);
        disk_note(f->path);
        found |= scan_unity_file(f->path, &files.guids, wanted(found) | SCAN_PACKAGED, false, &named, NULL);
    }
    free(named.guids);
    free(named.buckets);
    free(files.guids.slots);
    packaged_clear(&packaged);
    return found;
}

static uint32_t scripts_wanted(const uint32_t found)
{
    return SCAN_SCRIPT & ~found;
}

bool unity_assets_hold(const char *assets, const char (*scripts)[33], const int count)
{
    if (!count) return false;
    char *dir = path_join(assets, "");
    char *absolute = path_absolute(assets);
    char *project = path_dir(absolute);
    const bool held = (scan_project(dir, project, scripts_wanted, scripts, count) & SCAN_SCRIPT) != 0;
    free(project);
    free(absolute);
    free(dir);
    return held;
}

// Those that ask for a package. A collider's two are one here: either asks for Box3D.
static uint32_t packages_wanted(const uint32_t found)
{
    const uint32_t flat = (SCAN_PHYSICS_2D | SCAN_ANIMATOR | SCAN_CHUNK_VIEWER) & ~found;
    return found & (SCAN_PHYSICS_3D | SCAN_MESH_COLLIDER) ? flat : flat | SCAN_PHYSICS_3D | SCAN_MESH_COLLIDER;
}

static uint32_t packages_scan(const char *dir, const char *project)
{
    const uint32_t flags = scan_project(dir, project, packages_wanted, NULL, 0);
    return (flags & (SCAN_PHYSICS_2D | SCAN_ANIMATOR | SCAN_CHUNK_VIEWER))
           | (flags & (SCAN_PHYSICS_3D | SCAN_MESH_COLLIDER) ? SCAN_PHYSICS_3D : 0u);
}

// ...kept as a bake is (unity_kept.inc): no prefab is read again for a line of C#
static uint32_t packages_flags(const char *dir, const char *project)
{
    if (!kept_folder) return packages_scan(dir, project);
    text key = {0};
    putf(&key, "%s\n%s\n", kept_by, dir);
    kept k;
    long long was = -1;
    if (kept_open(KEPT_PACKAGES, &key, &k)) was = kept_number(&k);
    if (k.bad) was = -1;
    free(k.body);
    uint32_t flags = (uint32_t)was;
    if (was < 0 || kept_checked()) {
        disk_notes_begin();
        flags = packages_scan(dir, project);
        text made = {0};
        block_number(&made, flags);
        kept_save(KEPT_PACKAGES, &key, &made, true);
        free(made.s);
        if (was >= 0 && was != (long long)flags) kept_wrong(KEPT_PACKAGES);
    }
    free(key.s);
    return flags;
}

int unity_physics_packages(const char *assets, const char **names)
{
    char *dir = path_join(assets, "");
    char *absolute = path_absolute(assets);
    char *project = path_dir(absolute);
    const uint32_t flags = packages_flags(dir, project);
    free(project);
    free(absolute);
    free(dir);
    int count = 0;
    if (flags & SCAN_PHYSICS_3D) names[count++] = "box3d";
    if (flags & SCAN_PHYSICS_2D) names[count++] = "box2d";
    if (flags & SCAN_ANIMATOR) names[count++] = "animator";
    if (flags & SCAN_CHUNK_VIEWER) names[count++] = "chunks";
    return count;
}
