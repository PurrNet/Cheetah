// Unity's MeshCollider as the Box3D package's MeshCollider, from the mesh the editor exported,
// and its TerrainCollider as the package's HeightFieldCollider, from the terrain it exported.
// The editor writes each mesh a MeshCollider names as MESH_EXPORTS<guid>_<fileID>.mesh, its points and triangles as the
// model's import has them; the bake names it as an asset of the game's (UNITY_MESHES_PATH), so a step compares the
// asset's ID and a join carries no mesh, and lists every mesh it read (meshes_take), which the editor exports before
// its next build and after this one, building once more where this one had none. A mesh kept in a scene's or a
// prefab's own file (ProBuilder's) is named by that file's GUID and the mesh's fileID (physics_kept_in), and read the same.
//
// What a MeshCollider is in the simulation, as Box3D has meshes: a static body's surface; Convex, a hull of its points
// (the package's HullCollider) on any body, as a box is. One not Convex that is a trigger or on a Rigidbody's body, a
// Convex one with no inside, one sheared, too big, or not exported is left out, and said at its object.
//
// Included by unity_assets.c after unity_physics.inc, whose helpers it uses; unity_physics.inc declares what it calls.

#include "../../packages/box3d/box3d_limits.h"
#include "hulls.h"

#define MESH_EXPORTS "Library/Purr/meshes/"                // From the project's folder, and the declarations' own
#define MESH_ROOM (BOX3D_GEOMETRY_MOST * 1048576.0)          // Bytes Box3D keeps for collision meshes and terrain together, at the most
#define MESH_BUILTIN_GUID "0000000000000000e000000000000000" // Unity's built-in meshes, by their IDs (mesh_named)

enum { MESH_MISSING, MESH_UNREADABLE, MESH_READ };

// A mesh as the editor exported it, read once a bake: its head, and whether it's older than its model
typedef struct mesh_export {
    char guid[33];
    int64_t id;
    int state;
    bool stale;
    bool written; // A collider written names it: its asset is declared
    uint32_t points, indices;
    bool xyz_read;
    float *xyz; // Its points, read where a Convex one has it (mesh_points)
    // A TerrainCollider's terrain (terrain_export_of): its heights' columns and rows, its holes, and the trees with a
    // collider the editor found on it
    bool terrain;
    uint32_t columns, rows, holes, trees;
    // A TilemapCollider2D's or CompositeCollider2D's shapes as Unity's 2D physics has them (shapes2d_export_of,
    // unity_physics2d.inc): its guid and id are its scene's or prefab's and the collider's there, and `shapes` the
    // export's text
    bool shapes2d;
    bool rest; // ...of what a composite merges besides the match's tiles
    char *shapes;
} mesh_export;

// A Convex one's hull as the match builds it (mesh_hull_of), once a bake for each mesh, scale and place
typedef enum mesh_hull_state { HULL_KEPT = BAKED_HULL_KEPT, HULL_CUT = BAKED_HULL_CUT, HULL_FLAT = BAKED_HULL_FLAT, HULL_FAR = BAKED_HULL_FAR, HULL_UNREAD } mesh_hull_state;
typedef struct mesh_hull {
    int mesh;         // In meshes.items
    float values[10]; // Its scale, offset and rotation, as the match has them
    mesh_hull_state state;
    int corners; // The hull's, where it has one
} mesh_hull;

// The bytes a scene's colliders cook to, each once (Box3D keeps a mesh cooked once for every place that has it the same)
typedef struct mesh_cooked {
    const char *scene; // The asset's `local`
    char *key;
    double bytes;
} mesh_cooked;

static struct {
    project *p;
    bool required; // A player's build: a mesh not exported is an error (unity_assets_set_meshes)
    mesh_export *items;
    int count, capacity;
    mesh_cooked *cooked;
    int cooked_count, cooked_capacity;
    mesh_hull *hulls;
    int hull_count, hull_capacity;
} meshes;

void unity_assets_set_meshes(const bool required)
{
    meshes.required = required;
}

static project *meshes_project(void) { return meshes.p; }

static void meshes_begin(project *p)
{
    meshes.p = p;
    for (int i = 0; i < meshes.count; i++) free(meshes.items[i].xyz), free(meshes.items[i].shapes);
    meshes.count = 0;
    for (int i = 0; i < meshes.cooked_count; i++) free(meshes.cooked[i].key);
    meshes.cooked_count = 0;
    meshes.hull_count = 0;
}

// The path of a mesh's export, or of what's beside it, from the project's folder
static char *mesh_path(const char *guid, const int64_t id, const char *ending)
{
    text t = {0};
    put(&t, meshes.p->assets, meshes.p->project_length);
    putf(&t, MESH_EXPORTS "%s_%lld%s", guid, (long long)id, ending);
    return t.s;
}

static const mesh_export *mesh_export_of(const char *guid, const int64_t id)
{
    for (int i = 0; i < meshes.count; i++) {
        if (!meshes.items[i].terrain && !meshes.items[i].shapes2d && meshes.items[i].id == id
            && strcmp(meshes.items[i].guid, guid) == 0)
            return &meshes.items[i];
    }
    grow((void **)&meshes.items, &meshes.capacity, meshes.count, sizeof *meshes.items);
    mesh_export *x = &meshes.items[meshes.count++];
    *x = (mesh_export){.id = id, .state = MESH_MISSING};
    snprintf(x->guid, sizeof x->guid, "%s", guid);
    char *path = mesh_path(guid, id, ".mesh");
    FILE *f = disk_open(path);
    if (f) {
        // "PURRMESH", its version, its points and its indices, a word kept 0: then all of them and nothing after
        uint8_t head[24];
        uint32_t words[4];
        const bool whole = fread(head, 1, sizeof head, f) == sizeof head;
        fclose(f);
        memcpy(words, head + 8, sizeof words);
        const int64_t size = disk_size(path);
        x->state = whole && memcmp(head, "PURRMESH", 8) == 0 && words[0] == 1 && words[3] == 0 && words[2] % 3 == 0
                           && size == 24 + 12 * (int64_t)words[1] + 4 * (int64_t)words[2]
                       ? MESH_READ
                       : MESH_UNREADABLE;
        x->points = words[1];
        x->indices = words[2];
        // Older than its model or its import settings: the editor exports it again before it builds
        const asset *model = strcmp(guid, MESH_BUILTIN_GUID) == 0 ? NULL : asset_of(meshes.p, guid);
        if (model) {
            text meta = {0};
            putf(&meta, "%s.meta", model->path);
            const int64_t written = disk_mtime(path);
            x->stale = disk_mtime(model->path) > written || disk_mtime(meta.s) > written;
            free(meta.s);
        }
    }
    free(path);
    return x;
}

// A Convex one's export's points, read once a bake; NULL where they can't be, and the export unreadable
static const float *mesh_points(mesh_export *x)
{
    if (x->xyz_read) return x->xyz;
    x->xyz_read = true;
    if (x->points == 0) return NULL;
    char *path = mesh_path(x->guid, x->id, ".mesh");
    FILE *f = disk_open(path);
    free(path);
    float *p = malloc((size_t)x->points * 3 * sizeof *p);
    const bool whole = f && p && fseek(f, 24, SEEK_SET) == 0 && fread(p, 3 * sizeof *p, x->points, f) == x->points;
    if (f) fclose(f);
    if (!whole) {
        x->state = MESH_UNREADABLE;
        free(p);
        return NULL;
    }
    x->xyz = p;
    return p;
}

// What a MeshCollider's shape is written with beside its mesh (mesh_shape): its scale (Transform.lossyScale, each axis
// with its sign), and its place and turn on `body`. A Convex one on a bone of a PurrAnimator's on its body: its place
// and turn in the bone's frame, where its hull is cooked, and the bone's on the body (`bone_at`, `bone_turn`), the
// HullCollider's move there, which the bone's pose moves it by each tick (unity_animators.inc, FollowBonesHull)
typedef struct mesh_placing {
    double scale[3];
    physics_placed placed;
    bool on_bone;
    double bone_at[3], bone_turn[4];
} mesh_placing;

static bool animator_hull_frame(const node *n, const node *body, physics_placed *placed, double at[3], double turn[4]);
static bool mesh_convex(const owned *o);
static bool animator_mesh_refused(const emitter *e, const node *n, const node *body);

static mesh_placing mesh_placing_of(const node *n, const owned *o, const node *body)
{
    mesh_placing m;
    const physics_frame f = physics_frame_of(n);
    physics_lossy(n, &f, m.scale);
    m.placed = physics_place_on(n, o, body);
    m.on_bone = mesh_convex(o) && body == physics_body(n) &&
                animator_hull_frame(n, body, &m.placed, m.bone_at, m.bone_turn);
    return m;
}

// A number as the match has it: the float of the text written (number), which the compiler reads as C's strtof does
static float mesh_float(const double v)
{
    text t = {0};
    number(&t, v);
    const float f = strtof(t.s, NULL);
    free(t.s);
    return f;
}

// What the match's hull of a Convex one is (hulls.c): of the export's points, by the floats written (a turn as
// physics_put_turn writes one). Once a bake for each mesh and floats.
static const mesh_hull *mesh_hull_of(mesh_export *x, const mesh_placing *m)
{
    mesh_hull h = {.mesh = (int)(x - meshes.items)};
    const double *q = m->placed.q;
    const bool written = !(fabs(q[0]) < 1e-9 && fabs(q[1]) < 1e-9 && fabs(q[2]) < 1e-9);
    const double sign = q[3] < 0 ? -1 : 1;
    for (int a = 0; a < 3; a++) {
        h.values[a] = mesh_float(m->scale[a]);
        h.values[3 + a] = mesh_float(m->placed.offset[a]);
    }
    for (int a = 0; a < 4; a++) h.values[6 + a] = written ? mesh_float(physics_clean(sign * q[a])) : a == 3;
    for (int i = 0; i < meshes.hull_count; i++) {
        if (meshes.hulls[i].mesh == h.mesh && memcmp(meshes.hulls[i].values, h.values, sizeof h.values) == 0)
            return &meshes.hulls[i];
    }
    const float *xyz = mesh_points(x);
    h.state = xyz ? (mesh_hull_state)box3d_hull_of(xyz, x->points > INT32_MAX ? INT32_MAX : (int)x->points, h.values, &h.corners) : HULL_UNREAD;
    grow((void **)&meshes.hulls, &meshes.hull_capacity, meshes.hull_count, sizeof *meshes.hulls);
    meshes.hulls[meshes.hull_count] = h;
    return &meshes.hulls[meshes.hull_count++];
}

// About what Box3D keeps of a mesh cooked: its points, its triangles and the tree over them (packages/box3d/bridge.c)
static double mesh_bytes(const mesh_export *x)
{
    return 256.0 + 12.0 * x->points + 36.0 * (x->indices / 3);
}

// Whether the mesh of `guid` is kept in a scene's or a prefab's file (physics_kept_in), not a model's
static bool mesh_kept(const char *guid)
{
    const asset *a = asset_of(meshes.p, guid);
    const size_t n = a ? strlen(a->local) : 0;
    return (n > 6 && strcmp(a->local + n - 6, ".unity") == 0) || (n > 7 && strcmp(a->local + n - 7, ".prefab") == 0);
}

// The mesh a reference names, as an author knows it: a built-in's name, its model's file, or the scene or prefab it's
// kept in
static void mesh_named(const char *guid, const int64_t id, text *out)
{
    static const struct { int64_t id; const char *name; } builtin[] = {
        {10202, "Cube"}, {10206, "Cylinder"}, {10207, "Sphere"}, {10208, "Capsule"}, {10209, "Plane"}, {10210, "Quad"}};
    if (strcmp(guid, MESH_BUILTIN_GUID) == 0) {
        for (size_t i = 0; i < sizeof builtin / sizeof builtin[0]; i++) {
            if (builtin[i].id == id) {
                putf(out, "Unity's %s", builtin[i].name);
                return;
            }
        }
        putf(out, "Unity's built-in mesh %lld", (long long)id);
        return;
    }
    const asset *a = asset_of(meshes.p, guid);
    if (a) putf(out, "a mesh %s %s", mesh_kept(guid) ? "kept in" : "of", a->local);
    else putf(out, "the mesh %s:%lld, which isn't in the project's Assets", guid, (long long)id);
}

// Why a MeshCollider is left out, or MESH_CARRIED
typedef enum mesh_reason {
    MESH_CARRIED,
    MESH_NONE,
    MESH_FLAT,
    MESH_FAR,
    MESH_TRIGGER,
    MESH_ON_BODY,
    MESH_SHEARED,
    MESH_NOT_EXPORTED,
    MESH_BAD_EXPORT,
    MESH_TOO_MANY,
} mesh_reason;

// Convex: a hull, on any body
static bool mesh_convex(const owned *o)
{
    return physics_number(o, "m_Convex", 0) != 0;
}

// Why a MeshCollider `o` of `n`'s is left out, or MESH_CARRIED; the export it names, and a Convex one's hull (`hull`,
// where it's asked) as the match builds it
static mesh_reason mesh_reason_of(const node *n, const owned *o, const mesh_export **found, const mesh_hull **hull)
{
    *found = NULL;
    if (hull) *hull = NULL;
    const char *id_text = get_flat(o, "m_Mesh.fileID"), *guid = get_flat(o, "m_Mesh.guid");
    const int64_t id = id_text ? strtoll(id_text, NULL, 10) : 0;
    // (a mesh kept in the scene or prefab has its file's GUID: physics_kept_in)
    if (id == 0 || !guid || strlen(guid) != 32 || strspn(guid, "0123456789abcdef") != 32) return MESH_NONE;
    const bool convex = mesh_convex(o);
    if (!convex && physics_number(o, "m_IsTrigger", 0) != 0) return MESH_TRIGGER;
    if (!convex && physics_body(n)) return MESH_ON_BODY;
    const physics_frame f = physics_frame_of(n);
    double s[3];
    if (!physics_lossy(n, &f, s)) return MESH_SHEARED;
    const mesh_export *x = mesh_export_of(guid, id);
    *found = x;
    if (x->state == MESH_MISSING) return MESH_NOT_EXPORTED;
    if (x->state == MESH_UNREADABLE) return MESH_BAD_EXPORT;
    if (x->points > BOX3D_MESH_POINTS || x->indices / 3 > BOX3D_MESH_POINTS) return MESH_TOO_MANY;
    if (convex) {
        const node *body = physics_body(n);
        const mesh_placing m = mesh_placing_of(n, o, body ? body : n); // As mesh_shape's, on the body physics_write gives
        const mesh_hull *h = mesh_hull_of(&meshes.items[x - meshes.items], &m);
        if (hull) *hull = h;
        return h->state == HULL_UNREAD ? MESH_BAD_EXPORT : h->state == HULL_FAR ? MESH_FAR : h->state == HULL_FLAT ? MESH_FLAT : MESH_CARRIED;
    }
    return MESH_CARRIED;
}

static bool mesh_carried(const node *n, const owned *o)
{
    const mesh_export *x;
    return mesh_reason_of(n, o, &x, NULL) == MESH_CARRIED;
}

// Its asset's name in UnityEngine.Meshes: M_<guid>_<fileID>, a fileID below 0 as n and its digits
static void mesh_asset_name(const mesh_export *x, text *out)
{
    putf(out, "M_%s_%s%lld", x->guid, x->id < 0 ? "n" : "", (long long)(x->id < 0 ? -x->id : x->id));
}

// What's said of each MeshCollider of the object's own file that the simulation leaves out, with what to do, and of
// one it has from an export older than its model; and of its Physics Material, as of a box's
static void mesh_unsaid(const emitter *e, const node *n)
{
    const owned **all;
    const int count = physics_colliders(n, PHYSICS_MESH, &all);
    for (int i = 0; i < count; i++) {
        const owned *o = all[i];
        if (!physics_said_here(e, o) || (physics_number(o, "m_Enabled", 1) == 0 && !physics_switchable(n))) continue;
        const mesh_export *x;
        const mesh_hull *hull;
        const mesh_reason reason = mesh_reason_of(n, o, &x, &hull);
        text what = {0}, why = {0}, named = {0};
        puts_(&what, "");
        puts_(&why, "");
        puts_(&named, "");
        if (x) mesh_named(x->guid, x->id, &named);
        switch (reason) {
        case MESH_CARRIED:
            if (x->stale) {
                putf(&what, "a MeshCollider whose mesh (%s) was exported before its %s", named.s,
                     mesh_kept(x->guid) ? "file was last saved" : "model last changed");
                puts_(&why, "so the simulation uses the old one. Build in the editor to update it");
            } else if (hull && hull->state == HULL_CUT) {
                putf(&what, "a Convex MeshCollider whose mesh (%s, %u points) needs a hull over the limit of 128 corners, "
                            "128 faces and 128 edges", named.s, x->points);
                putf(&why, "so only the %d outermost corners are kept, and the hull is a little smaller than Unity's. Use a "
                           "simpler collision mesh (44 points or fewer always fits)", hull->corners);
            }
            break;
        case MESH_NONE:
            puts_(&what, "a MeshCollider with no Mesh");
            puts_(&why, "so it's left out of the simulation. Give it a mesh, or remove it");
            break;
        case MESH_FLAT:
            putf(&what, "a Convex MeshCollider whose mesh (%s) is flat", named.s);
            puts_(&why, "so it's left out of the simulation. Turn Convex off if it's static scenery, or give the mesh some "
                        "depth");
            break;
        case MESH_FAR:
            putf(&what, "a Convex MeshCollider whose mesh (%s) has an invalid point, or one over 1,000 km from its body", named.s);
            puts_(&why, "so it's left out of the simulation. Fix the model's points");
            break;
        case MESH_TRIGGER:
            puts_(&what, "a MeshCollider that is a trigger and isn't Convex");
            puts_(&why, "which Unity doesn't support either, so it's left out of the simulation. Turn on Convex, or use a "
                        "BoxCollider, SphereCollider or CapsuleCollider");
            break;
        case MESH_ON_BODY:
            if (animator_mesh_refused(e, n, physics_body(n))) break; // On an animated bone: an error
            puts_(&what, "a MeshCollider on a PurrRigidbody that isn't Convex");
            puts_(&why, "which only works for static scenery, so it's left out of the simulation. Turn on Convex, or move "
                        "it to an object with no PurrRigidbody on it or above it");
            break;
        case MESH_SHEARED:
            puts_(&what, "a MeshCollider sheared by its rotation and an uneven scale above it");
            puts_(&why, "so it's left out of the simulation. Scale the objects above it evenly, or don't rotate it under "
                        "them");
            break;
        case MESH_NOT_EXPORTED:
        case MESH_BAD_EXPORT:
            if (meshes.required) {
                char *object = object_said(e, n);
                say_error_at(e->file->local, 0, 0,
                             "%s has a MeshCollider whose mesh (%s) %s. Build the game in the editor, then build "
                             "the player again (on a build server, first run the editor with -executeMethod "
                             "PurrNet.Cheetah.Editor.PurrBuild.Batch)", object, named.s,
                        reason == MESH_NOT_EXPORTED ? "the editor hasn't exported" : "purr can't read as the editor exported it");
                free(object);
                meshes.p->failed = true;
                break;
            }
            putf(&what, "a MeshCollider whose mesh (%s) %s", named.s,
                 reason == MESH_NOT_EXPORTED ? "the editor hasn't exported yet" : "purr can't read as the editor exported it");
            puts_(&why, "so it's left out of this build. The editor will export it and rebuild. If you use purr alone, "
                        "build in the editor first");
            break;
        case MESH_TOO_MANY:
            putf(&what, "a MeshCollider whose mesh (%s) has %u points and %u triangles", named.s, x->points, x->indices / 3);
            puts_(&why, "over the limit of 1,048,576 each, so it's left out of the simulation. Split it, or use a simpler "
                        "collision mesh");
            break;
        }
        if (what.n) physics_warn(e, n, what.s, why.s);
        free(what.s);
        free(why.s);
        free(named.s);
        if (reason != MESH_CARRIED) continue;
        const physics_material m = physics_material_of(e->p, o);
        if (m.missing) {
            physics_warn(e, n, "a MeshCollider whose Physics Material isn't in the project",
                         "so it uses Unity's default (0.6 friction, no bounce). Set it to a material in the project");
        }
    }
    free((void *)all);
}

// A MeshCollider `o` of `n`'s as the package's MeshCollider on `body`'s Body (`n` itself, a static body of its own), or
// Convex its HullCollider on any body: its exported mesh scaled as Unity scales it (Transform.lossyScale, each axis
// with its sign), turned and placed as its object is on the body, and its material's friction and bounce. A Convex
// trigger is a sensor, of no density where the body has a solid collider (`mass` and `solid`, as physics_shape's). A
// scene's meshes are counted toward its room (meshes_take); a hull takes none of it.
static void mesh_shape(emitter *e, const node *n, const owned *o, const node *body, const bool mass, const bool solid,
                       const int depth)
{
    const mesh_export *found;
    mesh_reason_of(n, o, &found, NULL);
    mesh_export *x = &meshes.items[found - meshes.items];
    x->written = true;
    const mesh_placing place = mesh_placing_of(n, o, body); // What a Convex one's hull was built with (mesh_hull_of)
    const double *s = place.scale;
    const physics_placed placed = place.placed;
    text values = {0};
    puts_(&values, "baked = UnityEngine.Meshes.");
    mesh_asset_name(x, &values);
    if (s[0] != 1 || s[1] != 1 || s[2] != 1) physics_put_vector(&values, "scale", s);
    // A hull code may size is cooked in its object's own frame, and moved from there to where that is (unity_moved.inc)
    const bool whole = mesh_convex(o) && resizes(n) && !place.on_bone;
    if (placed.offset[0] != 0 || placed.offset[1] != 0 || placed.offset[2] != 0)
        physics_put_vector(&values, whole ? "moveOffset" : "offset", placed.offset);
    physics_put_turn(&values, whole ? "moveRotation" : "rotation", placed.q);
    if (place.on_bone) {
        double at[3];
        for (int a = 0; a < 3; a++) at[a] = place.bone_at[a];
        physics_put_turn(&values, "moveRotation", place.bone_turn);
        if (physics_clean((float)at[0]) != 0 || physics_clean((float)at[1]) != 0 || physics_clean((float)at[2]) != 0)
            physics_put_vector(&values, "moveOffset", at);
    }
    const physics_material m = physics_material_of(e->p, o);
    if (m.friction != 0.6) physics_put(&values, "friction", m.friction);
    if (m.bounce != 0) physics_put(&values, "bounce", m.bounce);
    if (mesh_convex(o)) {
        if (mass && solid && !physics_switchable(n) && physics_weightless(o)) physics_put(&values, "density", 0); // As Unity's
        if (physics_number(o, "m_IsTrigger", 0) != 0) puts_(&values, ", sensor = true");
        if (clip_shapes_off(n)) puts_(&values, ", off = true");
        indent(&e->out, depth);
        putf(&e->out, "Box3D.HullCollider { %s };\n", values.s);
        free(values.s);
        part_at(e, n, body, "HullCollider", &placed, NULL, depth); // (unity_moved.inc)
        return;
    }
    if (clip_shapes_off(n)) puts_(&values, ", off = true");
    indent(&e->out, depth);
    putf(&e->out, "Box3D.MeshCollider { %s };\n", values.s);
    if (e->scene) {
        // Each of the scene's cooked meshes once: the mesh, where its points go, its material aside
        grow((void **)&meshes.cooked, &meshes.cooked_capacity, meshes.cooked_count, sizeof *meshes.cooked);
        const char *cut = strstr(values.s, ", friction");
        if (!cut) cut = strstr(values.s, ", bounce");
        if (!cut) cut = strstr(values.s, ", off");
        text key = {0};
        put(&key, values.s, cut ? (size_t)(cut - values.s) : values.n);
        meshes.cooked[meshes.cooked_count++] = (mesh_cooked){e->file->local, key.s, mesh_bytes(x)};
    }
    free(values.s);
    if (resizes(n)) part_at(e, n, body, "MeshCollider", &placed, NULL, depth); // (unity_moved.inc)
}

// ---------------------------------------------------------------------------
// TerrainCollider: the package's HeightFieldCollider of the terrain the editor exported,
// MESH_EXPORTS<guid>_<fileID>.terrain, on its object's static body

// A terrain as the editor exported it, read once a bake: its head, how many of its trees have a collider (the line
// after the first of what's beside it), and whether it's older than its TerrainData
static const mesh_export *terrain_export_of(const char *guid, const int64_t id)
{
    for (int i = 0; i < meshes.count; i++) {
        if (meshes.items[i].terrain && meshes.items[i].id == id && strcmp(meshes.items[i].guid, guid) == 0)
            return &meshes.items[i];
    }
    grow((void **)&meshes.items, &meshes.capacity, meshes.count, sizeof *meshes.items);
    mesh_export *x = &meshes.items[meshes.count++];
    *x = (mesh_export){.id = id, .state = MESH_MISSING, .terrain = true};
    snprintf(x->guid, sizeof x->guid, "%s", guid);
    char *path = mesh_path(guid, id, ".terrain");
    FILE *f = disk_open(path);
    if (f) {
        // "PURRTERR", its version, its columns, its rows and its holes, its grid's spacing and height: then its heights
        // and its holes and nothing after
        uint8_t head[36];
        uint32_t words[4];
        const bool whole = fread(head, 1, sizeof head, f) == sizeof head;
        fclose(f);
        memcpy(words, head + 8, sizeof words);
        const uint64_t heights = (uint64_t)words[1] * words[2];
        const int64_t size = disk_size(path);
        x->state = whole && memcmp(head, "PURRTERR", 8) == 0 && words[0] == 1 && words[1] >= 2 && words[2] >= 2
                           && (words[3] == 0 || words[3] == (uint64_t)(words[1] - 1) * (words[2] - 1))
                           && (uint64_t)size == 36 + 4 * heights + words[3]
                       ? MESH_READ
                       : MESH_UNREADABLE;
        x->columns = words[1];
        x->rows = words[2];
        x->holes = words[3];
        char *beside = mesh_path(guid, id, ".txt");
        char *said = disk_read(beside, NULL);
        const char *trees = said ? strstr(said, "\ntrees ") : NULL;
        if (trees) x->trees = (uint32_t)strtoul(trees + 7, NULL, 10);
        free(said);
        free(beside);
        const asset *data = asset_of_kind(meshes.p, guid, META_DATA);
        if (data) {
            text meta = {0};
            putf(&meta, "%s.meta", data->path);
            const int64_t written = disk_mtime(path);
            x->stale = disk_mtime(data->path) > written || disk_mtime(meta.s) > written;
            free(meta.s);
        }
    }
    free(path);
    return x;
}

// About what Box3D keeps of a terrain cooked: two bytes a height, and three a cell (its material and its two triangles')
static double terrain_bytes(const mesh_export *x)
{
    return 256.0 + 2.0 * x->columns * x->rows + 3.0 * (x->columns - 1) * (x->rows - 1);
}

// Its asset's name in UnityEngine.Meshes: T_<guid>_<fileID>
static void terrain_asset_name(const mesh_export *x, text *out)
{
    putf(out, "T_%s_%s%lld", x->guid, x->id < 0 ? "n" : "", (long long)(x->id < 0 ? -x->id : x->id));
}

// The terrain a reference names, as an author knows it: its TerrainData's file
static void terrain_named(const char *guid, const int64_t id, text *out)
{
    const asset *a = asset_of(meshes.p, guid);
    if (a) putf(out, "%s", a->local);
    else putf(out, "the TerrainData %s:%lld, which isn't in the project's Assets", guid, (long long)id);
}

// Why a TerrainCollider is left out, or TERRAIN_CARRIED
typedef enum terrain_reason {
    TERRAIN_CARRIED,
    TERRAIN_NONE,
    TERRAIN_IN_FILE,
    TERRAIN_TRIGGER,
    TERRAIN_ON_BODY,
    TERRAIN_TURNED,
    TERRAIN_NOT_EXPORTED,
    TERRAIN_BAD_EXPORT,
    TERRAIN_TOO_MANY,
} terrain_reason;

static terrain_reason terrain_reason_of(const node *n, const owned *o, const mesh_export **found)
{
    *found = NULL;
    const char *id_text = get_flat(o, "m_TerrainData.fileID"), *guid = get_flat(o, "m_TerrainData.guid");
    const int64_t id = id_text ? strtoll(id_text, NULL, 10) : 0;
    if (id == 0) return TERRAIN_NONE;
    if (!guid || strlen(guid) != 32 || strspn(guid, "0123456789abcdef") != 32) return TERRAIN_IN_FILE;
    if (physics_number(o, "m_IsTrigger", 0) != 0) return TERRAIN_TRIGGER;
    if (physics_body(n)) return TERRAIN_ON_BODY;
    // Unity's terrain is never turned, nor scaled, whatever its Transform says: the simulation's isn't scaled either,
    // and a height field can't be turned against its body, which is turned as the object is
    const physics_frame f = physics_frame_of(n);
    if (fabs(f.turn[0]) > 1e-6 || fabs(f.turn[1]) > 1e-6 || fabs(f.turn[2]) > 1e-6) return TERRAIN_TURNED;
    const mesh_export *x = terrain_export_of(guid, id);
    *found = x;
    if (x->state == MESH_MISSING) return TERRAIN_NOT_EXPORTED;
    if (x->state == MESH_UNREADABLE) return TERRAIN_BAD_EXPORT;
    if ((uint64_t)x->columns * x->rows > BOX3D_HEIGHTS) return TERRAIN_TOO_MANY;
    return TERRAIN_CARRIED;
}

static bool terrain_carried(const node *n, const owned *o)
{
    const mesh_export *x;
    return terrain_reason_of(n, o, &x) == TERRAIN_CARRIED;
}

// What's said of each TerrainCollider of the object's own file that the simulation leaves out, with what to do; of one
// it has from an export older than its TerrainData, or whose trees' colliders it doesn't have; and of its material
static void terrain_unsaid(const emitter *e, const node *n)
{
    const owned **all;
    const int count = physics_colliders(n, PHYSICS_TERRAIN, &all);
    for (int i = 0; i < count; i++) {
        const owned *o = all[i];
        if (!physics_said_here(e, o) || (physics_number(o, "m_Enabled", 1) == 0 && !physics_switchable(n))) continue;
        const mesh_export *x;
        const terrain_reason reason = terrain_reason_of(n, o, &x);
        text what = {0}, why = {0}, named = {0};
        puts_(&what, "");
        puts_(&why, "");
        puts_(&named, "");
        if (x) terrain_named(x->guid, x->id, &named);
        switch (reason) {
        case TERRAIN_CARRIED:
            if (x->stale) {
                putf(&what, "a TerrainCollider whose terrain (%s) was exported before it last changed", named.s);
                puts_(&why, "so the simulation uses the old one. Build in the editor to update it");
            } else if (x->trees && physics_number(o, "m_EnableTreeColliders", 1) != 0) {
                putf(&what, "a TerrainCollider whose terrain (%s) has %u tree%s with a collider", named.s, x->trees,
                     x->trees == 1 ? "" : "s");
                puts_(&why, "which isn't supported yet, so only the ground is simulated. Place trees that should collide as "
                            "separate objects with colliders, or turn off Enable Tree Colliders");
            }
            break;
        case TERRAIN_NONE:
            puts_(&what, "a TerrainCollider with no Terrain Data");
            puts_(&why, "so it's left out of the simulation. Give it the terrain's Terrain Data, or remove it");
            break;
        case TERRAIN_IN_FILE:
            puts_(&what, "a TerrainCollider whose Terrain Data is saved inside the scene or prefab");
            puts_(&why, "so it's left out of the simulation. Save the Terrain Data as its own asset");
            break;
        case TERRAIN_TRIGGER:
            puts_(&what, "a TerrainCollider that is a trigger");
            puts_(&why, "which Unity doesn't support either, so it's left out of the simulation. Turn Is Trigger off, or "
                        "use a BoxCollider");
            break;
        case TERRAIN_ON_BODY:
            puts_(&what, "a TerrainCollider on a PurrRigidbody");
            puts_(&why, "which only works for static scenery, so it's left out of the simulation. Move it to an object with "
                        "no PurrRigidbody on it or above it");
            break;
        case TERRAIN_TURNED:
            puts_(&what, "a TerrainCollider on a rotated object");
            puts_(&why, "which Unity doesn't support either, so it's left out of the simulation. Set the rotation of the "
                        "object and those above it to 0");
            break;
        case TERRAIN_NOT_EXPORTED:
        case TERRAIN_BAD_EXPORT:
            if (meshes.required) {
                char *object = object_said(e, n);
                say_error_at(e->file->local, 0, 0,
                             "%s has a TerrainCollider whose terrain (%s) %s. Build the game in the editor, then "
                             "build the player again (on a build server, first run the editor with -executeMethod "
                             "PurrNet.Cheetah.Editor.PurrBuild.Batch)", object, named.s,
                        reason == TERRAIN_NOT_EXPORTED ? "the editor hasn't exported" : "purr can't read as the editor exported it");
                free(object);
                meshes.p->failed = true;
                break;
            }
            putf(&what, "a TerrainCollider whose terrain (%s) %s", named.s,
                 reason == TERRAIN_NOT_EXPORTED ? "the editor hasn't exported yet" : "purr can't read as the editor exported it");
            puts_(&why, "so it's left out of this build. The editor will export it and rebuild. If you use purr alone, "
                        "build in the editor first");
            break;
        case TERRAIN_TOO_MANY:
            putf(&what, "a TerrainCollider whose terrain (%s) has %u by %u heights", named.s, x->columns, x->rows);
            puts_(&why, "over the limit of 2049 by 2049, so it's left out of the simulation. Lower its Heightmap Resolution "
                        "to 2049");
            break;
        }
        if (what.n) physics_warn(e, n, what.s, why.s);
        free(what.s);
        free(why.s);
        free(named.s);
        if (reason != TERRAIN_CARRIED) continue;
        const physics_material m = physics_material_of(e->p, o);
        if (m.missing) {
            physics_warn(e, n, "a TerrainCollider whose Physics Material isn't in the project",
                         "so it uses Unity's default (0.6 friction, no bounce). Set it to a material in the project");
        }
    }
    free((void *)all);
}

// A TerrainCollider `o` of `n`'s as the package's HeightFieldCollider of its exported terrain, on `n`'s static body:
// unscaled (its grid and height are the export's), and its material's friction and bounce. A scene's terrains are
// counted toward its room with its meshes (meshes_take).
static void terrain_shape(emitter *e, const node *n, const owned *o, const int depth)
{
    const mesh_export *found;
    terrain_reason_of(n, o, &found);
    mesh_export *x = &meshes.items[found - meshes.items];
    x->written = true;
    text values = {0};
    puts_(&values, "baked = UnityEngine.Meshes.");
    terrain_asset_name(x, &values);
    const size_t named = values.n;
    const physics_material m = physics_material_of(e->p, o);
    if (m.friction != 0.6) physics_put(&values, "friction", m.friction);
    if (m.bounce != 0) physics_put(&values, "bounce", m.bounce);
    indent(&e->out, depth);
    putf(&e->out, "Box3D.HeightFieldCollider { %s%s };\n", values.s, clip_shapes_off(n) ? ", off = true" : "");
    if (e->scene) {
        // Cooked once whatever its place: Box3D keeps one terrain for every shape that has the same
        grow((void **)&meshes.cooked, &meshes.cooked_capacity, meshes.cooked_count, sizeof *meshes.cooked);
        text key = {0};
        put(&key, values.s, named);
        meshes.cooked[meshes.cooked_count++] = (mesh_cooked){e->file->local, key.s, terrain_bytes(x)};
    }
    free(values.s);
}

// ---------------------------------------------------------------------------
// A scene's or a prefab's TilemapCollider2D or CompositeCollider2D: the shapes Unity's 2D physics makes of it as it
// loads, which only the editor can say, exported as MESH_EXPORTS<the file's guid>_<the
// collider's fileID there>.shapes2d, a text: "PURRSHAPES2D 1", then a line a shape, "p" a convex polygon or "e" a chain of
// edges, its radius, its points' count and each point's x and y in the collider's object's own space. The bake
// (unity_physics2d.inc) reads it in place of the component, and lists it with the meshes (meshes_take) for the editor
// to export. A composite that merges tiles of the match's too has one of the others it merges alone, a .rest2d
// (unity_tilemaps.inc).

// The export of the collider of `n` that is `as` in the scene or prefab being baked, or its `rest`, read once a bake:
// MESH_READ with its text, or why not; stale where that file is newer than it, or a prefab the collider came from through
// instances
static const mesh_export *shapes2d_export_of(const node *n, const ident *as, const bool rest)
{
    const char *guid = as->guid;
    const int64_t id = as->file_id;
    for (int i = 0; i < meshes.count; i++) {
        if (meshes.items[i].shapes2d && meshes.items[i].rest == rest && meshes.items[i].id == id && strcmp(meshes.items[i].guid, guid) == 0)
            return &meshes.items[i];
    }
    grow((void **)&meshes.items, &meshes.capacity, meshes.count, sizeof *meshes.items);
    mesh_export *x = &meshes.items[meshes.count++];
    *x = (mesh_export){.id = id, .state = MESH_MISSING, .shapes2d = true, .rest = rest};
    snprintf(x->guid, sizeof x->guid, "%s", guid);
    char *path = mesh_path(guid, id, rest ? ".rest2d" : ".shapes2d");
    char *text = disk_read(path, NULL);
    if (text) {
        x->state = strncmp(text, "PURRSHAPES2D 1\n", 15) == 0 || strncmp(text, "PURRSHAPES2D 1\r\n", 16) == 0 ? MESH_READ : MESH_UNREADABLE;
        if (x->state == MESH_READ) x->shapes = text;
        else free(text);
        const int64_t written = disk_mtime(path);
        for (int i = 0; i < n->id_count && !x->stale; i++) {
            const asset *file = n->ids[i].what == 3 && n->ids[i].component == as->component ? asset_of(meshes.p, n->ids[i].guid) : NULL;
            x->stale = file && disk_mtime(file->path) > written;
        }
    }
    free(path);
    return x;
}

static int mesh_compare_cooked(const void *a, const void *b)
{
    const mesh_cooked *x = a, *y = b;
    const int scene = strcmp(x->scene, y->scene);
    return scene ? scene : strcmp(x->key, y->key);
}

// The end of a bake: a scene whose meshes and terrains together pass their room is said, and the meshes and terrains
// it read are what the editor exports (MESH_EXPORTS "wanted.txt": a line `<guid> <fileID>` a mesh, and `<guid> <fileID>
// terrain` a TerrainData); `declarations` the source that names each one written as an asset (UNITY_MESHES_PATH), NULL
// for none.
static char *meshes_take(char **declarations)
{
    if (meshes.cooked_count) qsort(meshes.cooked, (size_t)meshes.cooked_count, sizeof *meshes.cooked, mesh_compare_cooked);
    for (int i = 0; i < meshes.cooked_count;) {
        const char *scene = meshes.cooked[i].scene;
        double total = 0;
        for (; i < meshes.cooked_count && strcmp(meshes.cooked[i].scene, scene) == 0; i++) {
            if (i == 0 || strcmp(meshes.cooked[i - 1].scene, scene) != 0 || strcmp(meshes.cooked[i - 1].key, meshes.cooked[i].key) != 0)
                total += meshes.cooked[i].bytes;
        }
        if (total > MESH_ROOM) {
            say_warning_at(scene, 0, 0,
                           "its MeshColliders and TerrainColliders need about %.1f MiB, over the 1024 MiB limit, so "
                           "some will have no shape. Use simpler collision meshes or lower Heightmap Resolutions, or "
                           "split the scene", total / 1048576.0);
        }
    }
    text wanted = {0}, declared = {0};
    puts_(&wanted, "");
    for (int i = 0; i < meshes.count; i++) {
        const mesh_export *x = &meshes.items[i];
        putf(&wanted, "%s %lld%s\n", x->guid, (long long)x->id, x->terrain ? " terrain" : x->rest ? " rest2d" : x->shapes2d ? " shapes2d" : "");
        if (!x->written) continue;
        if (!declared.n) {
            puts_(&declared, "// The meshes and terrains the project's MeshColliders and TerrainColliders have, as the editor "
                             "exported them\n"
                             "namespace UnityEngine.Meshes\n{\n");
        }
        puts_(&declared, "    asset List<byte> ");
        if (x->terrain) terrain_asset_name(x, &declared);
        else mesh_asset_name(x, &declared);
        putf(&declared, " = \"meshes/%s_%lld%s\";\n", x->guid, (long long)x->id, x->terrain ? ".terrain" : ".mesh");
    }
    if (declared.n) puts_(&declared, "}\n");
    *declarations = declared.s;
    return wanted.s;
}
