// What an Animator or an Animation of Unity's moves that the match has a collider on. Included by unity_assets.c.
//
// The match plays the package's PurrAnimator, and nothing of Unity's own: a platform a clip takes up and down does so in
// Unity alone, while its collider stays where the scene has it. So the curves of the clips one plays are looked through
// for one that moves a collider's object, or one above it, and that is said with what to write. A warning alone: nothing
// is baked another way. Not known here: the clips in a model's file (.fbx), which only Unity can read, those in an .asset,
// the Animator a model brings with it (PurrModels.cs leaves it out), and what code has one play.

#define ANIMATED_MOST (8 * 1024 * 1024) // How much of a file is read
#define ANIMATED_NEAR 1e-3              // Places and sizes no further apart than this are the same

typedef enum animated_how { ANIMATED_MOVES, ANIMATED_TURNS, ANIMATED_SIZES } animated_how;

// What a clip does to one object
typedef struct animated_curve {
    char *path; // The object's, from the animator's, whose own is ""
    animated_how how;
    double first[4]; // What the curve starts at: a local place, turn or size
    bool varies;     // ...and whether it goes anywhere from there
    bool unknown;    // `first` isn't: angles in another order than the Inspector's
    bool upright;    // A turn about the object's own y alone
} animated_curve;

typedef struct animated_clip {
    int64_t id;
    char *name;
    int legacy; // 1 for one only an Animation plays, 0 for one only an Animator does, -1 where the file doesn't say
    animated_curve *curves; // Those that move, those that turn, those that size
    int count, capacity;
    clip_sets sets; // ...and what it sets that may be the match's (unity_clip_sets.inc)
} animated_clip;

typedef struct animated_id {
    char guid[33];
    int64_t id;
} animated_id;

typedef struct animated_ids {
    animated_id *items;
    int count, capacity;
} animated_ids;

// What a file has of these (asset.animated)
typedef struct animated_file {
    animated_clip *clips;
    int count, capacity;
    animated_ids motions; // What a controller's states and blend trees play
    animated_id over;     // The controller an override controller is of,
    animated_ids instead; // ...and in twos: a clip of that one's, and what's played instead
} animated_file;

static bool animated_component(const map_component *c) { return c == &unitys_animator || c == &unitys_animation; }

static void animated_read(expansion *x, const yaml_document *d)
{
    const map_component *c = d->class_id == UNITY_ANIMATOR ? &unitys_animator : &unitys_animation;
    char unused[33];
    node *n = node_of(x, yaml_reference(yaml_get(d->body, "m_GameObject"), unused));
    if (!n) return;
    const int slot = owned_slot(n, c);
    owned *o = &n->owned[slot];
    o->removed = false;
    static const char *const keys[] = {"m_Enabled", "m_Avatar", "m_Controller", "m_ApplyRootMotion", "m_Animation", "m_Animations"};
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) flatten(o, keys[i], yaml_get(d->body, keys[i]));
    set_flat(o, PHYSICS_FROM, x->file->guid);
    add_id_indexed(x, n, x->file->guid, d->file_id, 4, c);
}

// A prefab instance's change `m` of one, if `target` is one. What it plays from then on is the instance's file's to say
static void animated_modified(const id_table *ids, const char *guid, const int64_t target, const yaml_node *m, const char *file)
{
    node *n = NULL;
    const ident *its = id_table_find_id(ids, guid, target, 4, 0, &n);
    if (!its) return;
    owned *o = &n->owned[owned_slot(n, its->component)];
    const char *path = yaml_text(m, "propertyPath", "");
    const bool plays = strcmp(path, "m_Controller") == 0 || strcmp(path, "m_Animation") == 0 || strncmp(path, "m_Animations.Array.data[", 24) == 0;
    if (plays || strcmp(path, "m_Enabled") == 0 || strcmp(path, "m_ApplyRootMotion") == 0 || strcmp(path, "m_Animations.Array.size") == 0)
        set_flat(o, PHYSICS_FROM, file);
    if (!plays && strcmp(path, "m_Avatar") != 0) {
        set_flat(o, path, yaml_text(m, "value", ""));
        return;
    }
    char at[128], id[32], to[33];
    snprintf(id, sizeof id, "%lld", (long long)yaml_reference(yaml_get(m, "objectReference"), to)); // (0 for none)
    snprintf(at, sizeof at, "%s.fileID", path);
    set_flat(o, at, id);
    snprintf(at, sizeof at, "%s.guid", path);
    set_flat(o, at, to);
}

// ---------------------------------------------------------------------------
// The files

// What a curve that isn't a place, a turn or a size is on, by Unity's number of its class: NULL for what the match has
// nothing of, such as a renderer
static const char *animated_set_on(const long class_id)
{
    static const struct {
        int id;
        const char *name;
    } known[] = {{1, "GameObject"}, {58, "CircleCollider2D"}, {60, "PolygonCollider2D"}, {61, "BoxCollider2D"}, {64, "MeshCollider"}, {65, "BoxCollider"},
                 {66, "CompositeCollider2D"}, {68, "EdgeCollider2D"}, {70, "CapsuleCollider2D"}, {114, "MonoBehaviour"}, {135, "SphereCollider"},
                 {136, "CapsuleCollider"}, {143, "CharacterController"}, {154, "TerrainCollider"}, {19719996, "TilemapCollider2D"}};
    for (size_t i = 0; i < sizeof known / sizeof known[0]; i++) {
        if (known[i].id == class_id) return known[i].name;
    }
    return NULL;
}

// Leaves of a clip's text from `at`, its list of such curves, those on what the match may have: a person's has hundreds of
// others, as long as all the rest
static void animated_text_sets(char *at)
{
    char *to = strchr(at, '\n'), *from = to;
    while (from && strncmp(from, "\n  - ", 5) == 0) {
        char *end = from + 1;
        do end = strchr(end + 1, '\n');
        while (end && strncmp(end, "\n    ", 5) == 0);
        const size_t length = end ? (size_t)(end - from) : strlen(from);
        const char *class_id = strstr(from, "\n    classID: ");
        if (class_id && class_id < from + length && animated_set_on(strtol(class_id + 14, NULL, 10))) {
            memmove(to, from, length);
            to += length;
        }
        from = end;
    }
    if (to && *to) strcpy(to, "\n");
}

// The text of one, NULL where it isn't text. A clip's places, turns and sizes come first in its file, then its other curves,
// and after those the editor's own copy of them all, which isn't read
static char *animated_text(const asset *a)
{
    static const char rest[] = "\n  m_PPtrCurves:";
    FILE *f = disk_open(a->path);
    if (!f) return NULL;
    const bool clip = ends_with(a->path, ".anim");
    enum { PIECE = 1 << 16 };
    char *s = NULL;
    size_t n = 0, got = 0;
    do {
        s = realloc(s, n + PIECE + 1);
        if (!s) abort();
        got = fread(s + n, 1, PIECE, f);
        s[n + got] = '\0';
        if (n == 0 && strncmp(s, "%YAML", 5) != 0) break;
        char *end = clip ? strstr(s + (n > sizeof rest ? n - sizeof rest : 0), rest) : NULL;
        n += got;
        if (end) {
            end[1] = '\0';
            break;
        }
    } while (got == PIECE && n < ANIMATED_MOST);
    fclose(f);
    if (n) {
        char *sets = clip ? strstr(s, "\n  m_FloatCurves:") : NULL;
        if (sets) animated_text_sets(sets + 1);
        return s;
    }
    free(s);
    return NULL;
}

static bool animated_same(const animated_how how, const double a[4], const double b[4])
{
    if (how == ANIMATED_TURNS) return fabs(a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]) > 1 - 1e-6;
    return fabs(a[0] - b[0]) < ANIMATED_NEAR && fabs(a[1] - b[1]) < ANIMATED_NEAR && fabs(a[2] - b[2]) < ANIMATED_NEAR;
}

// The turn the Inspector's three angles are: about z, then x, then y
static void animated_turn(const double degrees[3], double out[4])
{
    const double half = 3.14159265358979323846 / 360;
    const double x[4] = {sin(degrees[0] * half), 0, 0, cos(degrees[0] * half)};
    const double y[4] = {0, sin(degrees[1] * half), 0, cos(degrees[1] * half)};
    const double z[4] = {0, 0, sin(degrees[2] * half), cos(degrees[2] * half)};
    double yx[4];
    anim_mul(y, x, yx);
    anim_mul(yx, z, out);
}

// `angles`: a turn's keys are the Inspector's three angles, whose 0 and 360 are one turn with a whole one between them
static void animated_curves(animated_clip *clip, const yaml_node *list, const animated_how how, const bool angles)
{
    for (int i = 0; list && list->kind == YAML_SEQ && i < list->count; i++) {
        const yaml_node *curve = yaml_get(list->items[i], "curve"), *keys = yaml_get(curve, "m_Curve");
        if (!keys || keys->kind != YAML_SEQ || !keys->count) continue;
        animated_curve c = {.how = how, .upright = true, .unknown = angles && yaml_number(curve, "m_RotationOrder", 4) != 4};
        double start[4] = {0};
        for (int k = 0; k < keys->count; k++) {
            const yaml_node *value = yaml_get(keys->items[k], "value");
            double v[4] = {yaml_number(value, "x", 0), yaml_number(value, "y", 0), yaml_number(value, "z", 0), yaml_number(value, "w", 1)};
            if (k == 0) memcpy(start, v, sizeof start);
            if (angles) c.varies = c.varies || fabs(v[0] - start[0]) > 0.1 || fabs(v[1] - start[1]) > 0.1 || fabs(v[2] - start[2]) > 0.1;
            else c.varies = c.varies || !animated_same(how, v, start);
            c.upright = c.upright && fabs(v[0]) < ANIMATED_NEAR && fabs(v[2]) < ANIMATED_NEAR; // (of angles too: 360 is a whole turn)
            if (angles) animated_turn((const double[3]){v[0], v[1], v[2]}, v);
            if (k == 0) memcpy(c.first, v, sizeof c.first);
        }
        c.path = dup(yaml_text(list->items[i], "path", ""));
        grow((void **)&clip->curves, &clip->capacity, clip->count, sizeof *clip->curves);
        clip->curves[clip->count++] = c;
    }
}

static void animated_sets(animated_clip *clip, const yaml_node *list)
{
    for (int i = 0; list && list->kind == YAML_SEQ && i < list->count; i++) {
        const yaml_node *one = list->items[i], *keys = yaml_get(yaml_get(one, "curve"), "m_Curve");
        const char *on = animated_set_on((long)yaml_number(one, "classID", 0));
        if (!on || !keys || keys->kind != YAML_SEQ || !keys->count) continue;
        char script[33];
        yaml_reference(yaml_get(one, "script"), script);
        clip_set s = {.path = dup(yaml_text(one, "path", "")), .type = dup(script[0] ? script : on), .property = dup(yaml_text(one, "attribute", "")),
                      .least = yaml_number(keys->items[0], "value", 0)};
        s.most = s.least;
        for (int k = 1; k < keys->count; k++) {
            s.least = fmin(s.least, yaml_number(keys->items[k], "value", 0));
            s.most = fmax(s.most, yaml_number(keys->items[k], "value", 0));
        }
        clip_sets_put(&clip->sets, s);
    }
}

static void animated_clip_read(animated_file *f, const yaml_document *d)
{
    grow((void **)&f->clips, &f->capacity, f->count, sizeof *f->clips);
    animated_clip *clip = &f->clips[f->count++];
    const char *legacy = yaml_text(d->body, "m_Legacy", NULL);
    *clip = (animated_clip){.id = d->file_id, .name = dup(yaml_text(d->body, "m_Name", "")), .legacy = legacy ? strcmp(legacy, "0") != 0 : -1};
    animated_curves(clip, yaml_get(d->body, "m_PositionCurves"), ANIMATED_MOVES, false);
    animated_curves(clip, yaml_get(d->body, "m_RotationCurves"), ANIMATED_TURNS, false);
    animated_curves(clip, yaml_get(d->body, "m_EulerCurves"), ANIMATED_TURNS, true);
    animated_curves(clip, yaml_get(d->body, "m_ScaleCurves"), ANIMATED_SIZES, false);
    animated_sets(clip, yaml_get(d->body, "m_FloatCurves"));
}

static void animated_put(animated_ids *ids, const animated_id one)
{
    grow((void **)&ids->items, &ids->capacity, ids->count, sizeof *ids->items);
    ids->items[ids->count++] = one;
}

// What a file names at `reference`, by the file's own GUID where it's in the file itself
static animated_id animated_reference(const asset *a, const yaml_node *reference)
{
    animated_id one;
    one.id = yaml_reference(reference, one.guid);
    if (!one.guid[0]) snprintf(one.guid, sizeof one.guid, "%s", a->guid);
    return one;
}

// Every motion that a document of a controller's names: a state's, a layer's in step with another, a blend tree's each
static void animated_motions(animated_file *f, const asset *a, const yaml_node *n)
{
    for (int i = 0; n && n->kind != YAML_SCALAR && i < n->count; i++) {
        if (n->kind == YAML_MAP && n->keys[i] && strcmp(n->keys[i], "m_Motion") == 0) animated_put(&f->motions, animated_reference(a, n->items[i]));
        else animated_motions(f, a, n->items[i]);
    }
}

// Read the first time it's asked for. NULL where the project has no such clip or controller. It's looked for among those
// alone: asset_of_kind would open the .meta of every file there is for a clip that's in a model's
static const animated_file *animated_file_of(project *p, const char *guid)
{
    load_metas(p, META_ANIMATION);
    asset *a = asset_lookup(p, guid);
    if (!a) a = packaged_asset(p, guid);
    if (!a || meta_kind_of(p, a->path) != META_ANIMATION) return NULL;
    if (a->animated) return a->animated;
    animated_file *f = a->animated = grab(sizeof *f);
    char *s = animated_text(a);
    yaml_file yaml = {0};
    const int count = s && yaml_read(s, &yaml) ? yaml.count : 0;
    for (int i = 0; i < count; i++) {
        const yaml_document *d = &yaml.documents[i];
        if (!d->type) continue;
        if (strcmp(d->type, "AnimationClip") == 0) {
            animated_clip_read(f, d);
        } else if (strcmp(d->type, "AnimatorOverrideController") == 0) {
            f->over = animated_reference(a, yaml_get(d->body, "m_Controller"));
            const yaml_node *clips = yaml_get(d->body, "m_Clips");
            for (int k = 0; clips && clips->kind == YAML_SEQ && k < clips->count; k++) {
                animated_put(&f->instead, animated_reference(a, yaml_get(clips->items[k], "m_OriginalClip")));
                animated_put(&f->instead, animated_reference(a, yaml_get(clips->items[k], "m_OverrideClip")));
            }
        } else {
            animated_motions(f, a, d->body);
        }
    }
    yaml_free(&yaml);
    free(s);
    return f;
}

static void animated_free(asset *a)
{
    animated_file *f = a->animated;
    if (!f) return;
    for (int i = 0; i < f->count; i++) {
        for (int k = 0; k < f->clips[i].count; k++) free(f->clips[i].curves[k].path);
        free(f->clips[i].curves);
        clip_sets_free(&f->clips[i].sets);
        free(f->clips[i].name);
    }
    free(f->clips);
    free(f->motions.items);
    free(f->instead.items);
    free(f);
    a->animated = NULL;
}

// ---------------------------------------------------------------------------
// What one of them plays

// What a component names at `path`
static animated_id animated_named(const owned *o, const char *path)
{
    char at[128];
    snprintf(at, sizeof at, "%s.fileID", path);
    const char *id = get_flat(o, at);
    snprintf(at, sizeof at, "%s.guid", path);
    const char *guid = get_flat(o, at);
    animated_id one = {.id = id ? strtoll(id, NULL, 10) : 0};
    snprintf(one.guid, sizeof one.guid, "%s", guid ? guid : "");
    return one;
}

static void animated_controller(project *p, const animated_id *controller, const int depth, animated_ids *out)
{
    const animated_file *f = controller->id && depth < DEPTH_MOST ? animated_file_of(p, controller->guid) : NULL;
    if (!f) return;
    for (int i = 0; i < f->motions.count; i++) animated_put(out, f->motions.items[i]);
    const int before = out->count;
    animated_controller(p, &f->over, depth + 1, out);
    for (int i = before; i < out->count; i++) {
        for (int k = 0; k + 1 < f->instead.count; k += 2) {
            const animated_id *was = &f->instead.items[k], *now = was + 1;
            if (!now->id || was->id != out->items[i].id || strcmp(was->guid, out->items[i].guid) != 0) continue;
            out->items[i] = *now;
            break;
        }
    }
}

static animated_ids animated_played(project *p, const owned *o)
{
    animated_ids out = {0};
    if (o->component == &unitys_animator) {
        const animated_id controller = animated_named(o, "m_Controller");
        animated_controller(p, &controller, 0, &out);
        return out;
    }
    animated_put(&out, animated_named(o, "m_Animation"));
    const double size = fmin(physics_number(o, "m_Animations.Array.size", 0), o->flat_count); // (an instance's change may say any)
    for (int i = 0; i < size; i++) {
        char path[64];
        snprintf(path, sizeof path, "m_Animations.Array.data[%d]", i);
        animated_put(&out, animated_named(o, path));
    }
    return out;
}

static const animated_clip *animated_clip_of(project *p, const animated_id *at)
{
    const animated_file *f = at->id ? animated_file_of(p, at->guid) : NULL;
    for (int i = 0; f && i < f->count; i++) {
        if (f->clips[i].id == at->id) return &f->clips[i];
    }
    return NULL;
}

// ---------------------------------------------------------------------------
// What a clip does to the match's colliders

typedef struct animated_search {
    const emitter *e;
    bool here;               // Any collider is this file's to say. Else only one it gives, or puts under another prefab's
                             // animator: what one prefab has of both, that says
    int64_t instance;        // ...the animator's
    const node *moved;       // The object the curve is of
    const animated_curve *c; // NULL: any collider will do
    const node *on;          // Found: the collider's object, the collider and its kind
    const owned *collider;
    physics_kind kind;
} animated_search;

// Whether a turn of its own object leaves a collider as it was: a round one, about its middle
static bool animated_round(const animated_search *s, const owned *o, const physics_kind kind)
{
    const node *n = s->moved;
    if (kind == PHYSICS_CIRCLE_2D) return fabs(physics_number(o, "m_Offset.x", 0)) < ANIMATED_NEAR && fabs(physics_number(o, "m_Offset.y", 0)) < ANIMATED_NEAR;
    const bool upright = s->c->upright && fabs(n->rot[0]) < ANIMATED_NEAR && fabs(n->rot[2]) < ANIMATED_NEAR;
    const bool beside = fabs(physics_number(o, "m_Center.x", 0)) > ANIMATED_NEAR || fabs(physics_number(o, "m_Center.z", 0)) > ANIMATED_NEAR;
    if (kind == PHYSICS_CAPSULE) return !beside && upright && physics_axis(o) == 1;
    // (a CharacterController never turns)
    return (kind == PHYSICS_SPHERE || kind == PHYSICS_CONTROLLER) && !beside && (upright || fabs(physics_number(o, "m_Center.y", 0)) < ANIMATED_NEAR);
}

// (A class that turns its own object's collider off says itself when it touches, as in unity_hides.inc)
static bool animated_meets(animated_search *s, const node *n)
{
    static const physics_kind kinds[] = {PHYSICS_BOX, PHYSICS_SPHERE, PHYSICS_CAPSULE, PHYSICS_MESH, PHYSICS_TERRAIN, PHYSICS_CONTROLLER, PHYSICS_BOX_2D,
                                         PHYSICS_CIRCLE_2D, PHYSICS_CAPSULE_2D, PHYSICS_POLYGON_2D, PHYSICS_EDGE_2D, PHYSICS_TILEMAP_2D, PHYSICS_COMPOSITE_2D};
    const bool emitted = n->emitted || n == s->e->root, entity = emitted && physics_entity(n);
    const bool walks = entity && hides_controller(n), solid = entity && !physics_switched(n), flat = emitted && physics2d_entity(n) && !physics2d_switched(n);
    for (size_t k = 0; (solid || flat || walks) && k < sizeof kinds / sizeof kinds[0]; k++) {
        const physics_kind kind = kinds[k];
        const owned **all;
        const int count = physics_colliders(n, kind, &all);
        for (int i = 0; i < count && !s->on; i++) {
            const bool there = kind == PHYSICS_CONTROLLER ? walks
                               : kind <= PHYSICS_TERRAIN  ? solid && physics_carried(n, all[i], kind)
                                                          : flat && physics2d_carried(n, all[i], kind);
            if (!there || !(s->here || n->instance != s->instance || physics_said_here(s->e, all[i]))) continue;
            if (s->c && s->c->how == ANIMATED_TURNS && n == s->moved && animated_round(s, all[i], kind)) continue;
            s->on = n;
            s->collider = all[i];
            s->kind = kind;
        }
        free((void *)all);
    }
    for (int i = 0; i < n->child_count && !s->on; i++) {
        if (in_match(n->children[i])) animated_meets(s, n->children[i]);
    }
    return s->on != NULL;
}

// Says that `clip`, which `o` on `n` plays, does what the search found
static void animated_warn(const node *n, const owned *o, const animated_clip *clip, const animated_search *s)
{
    static const char *const does[] = {"moves", "turns", "resizes"};
    const char *twin = get_flat(s->collider, PHYSICS_TWIN), *named = twin ? twin : physics_keys[s->kind];
    const char *player = o->component == &unitys_animator ? "Animator" : "Animation";
    char what[512], why[768], write[320], it[128] = "it", its[132] = "its";
    if (s->on == n) snprintf(what, sizeof what, "an %s whose clip %s %s its %s", player, clip->name, does[s->c->how], named);
    else snprintf(what, sizeof what, "an %s whose clip %s %s the %s of %s", player, clip->name, does[s->c->how], named, s->on->name);
    // (a lift by its name, where the collider is of one that stands on it)
    if (s->moved != s->on) snprintf(it, sizeof it, "%s", s->moved->name);
    if (s->moved != s->on) snprintf(its, sizeof its, "%s's", s->moved->name);
    // (a PurrAnimator takes its own object along by root motion alone, and never sizes it)
    const bool steps = s->moved == n && physics_number(o, "m_ApplyRootMotion", 0) == 0;
    if (animated_named(o, "m_Avatar").id && !(s->moved == n && s->c->how == ANIMATED_SIZES))
        snprintf(write, sizeof write, "To play it there too, replace the Animator with a PurrAnimator (right-click > Make Simulated)%s", steps ? " with Apply Root Motion on" : "");
    else if (s->c->how == ANIMATED_SIZES) snprintf(write, sizeof write, "Set %s transform.localScale in a [Simulate] method instead", its);
    else if (s->kind == PHYSICS_CONTROLLER && s->on == s->moved && s->c->how == ANIMATED_TURNS) snprintf(write, sizeof write, "Turn its transform in a [Simulate] method instead");
    else if (s->kind == PHYSICS_CONTROLLER && s->on == s->moved) snprintf(write, sizeof write, "Move it in a [Simulate] method with the %s's Move instead", named);
    else snprintf(write, sizeof write, "%s %s in a [Simulate] method with %s on a kinematic PurrRigidbody%s instead", s->c->how == ANIMATED_MOVES ? "Move" : "Turn", it,
                  s->c->how == ANIMATED_MOVES ? "MovePosition" : "MoveRotation", s->kind > PHYSICS_RIGIDBODY_2D ? "2D" : "");
    snprintf(why, sizeof why, "but the simulation doesn't play it, so the collider stays put. %s, or if only its looks should move, animate a child that has no collider", write);
    physics_warn(s->e, n, what, why);
}

// Once for each: the first of its clips that moves a collider. And each clip that sets something of the match's, said at the
// clip itself
static void animated_said_of(const emitter *e, const node *n, const owned *o)
{
    const animated_search any = {.e = e, .here = physics_said_here(e, o), .instance = n->instance};
    animated_search s = any;
    const bool meets = animated_meets(&s, n);
    if (!meets && !clip_sets_matter(n)) return; // (before a file is read for it)
    const bool animator = o->component == &unitys_animator;
    animated_ids plays = animated_played(e->p, o);
    bool said = !meets;
    for (int i = 0; i < plays.count; i++) {
        const animated_clip *clip = animated_clip_of(e->p, &plays.items[i]);
        if (!clip || clip->legacy == animator) continue;
        if (clip->sets.count) clip_sets_said(n, &clip->sets, asset_lookup(e->p, plays.items[i].guid)->local, clip->name, false);
        for (int k = 0; k < clip->count && !said; k++) {
            const animated_curve *c = &clip->curves[k];
            const node *moved = clip_object(n, c->path, false);
            if (!moved) continue;
            // One that stays where it starts still takes the object there, but the animator's own with Apply Root Motion,
            // which goes and turns as far as a clip does from where it is
            const double *own = c->how == ANIMATED_MOVES ? moved->pos : c->how == ANIMATED_TURNS ? moved->rot : moved->scale;
            const bool steps = moved == n && c->how != ANIMATED_SIZES && physics_number(o, "m_ApplyRootMotion", 0) != 0;
            double now[4] = {own[0], own[1], own[2], c->how == ANIMATED_TURNS ? own[3] : 0};
            if (!c->varies && (steps || c->unknown || animated_same(c->how, c->first, now))) continue;
            s = any;
            s.moved = moved;
            s.c = c;
            said = animated_meets(&s, moved);
            if (said) animated_warn(n, o, clip, &s);
        }
    }
    free(plays.items);
}

// Said of each that's on from `n` down, and of each PurrAnimator what its clips set. An Animator beside one is Unity's to show
// what the match plays
static void animated_said(const emitter *e, const node *n)
{
    if (!in_match(n)) return;
    clip_sets_played(n);
    for (int i = 0; i < n->owned_count; i++) {
        const owned *o = &n->owned[i];
        if (!o->removed && animated_component(o->component) && physics_number(o, "m_Enabled", 1) != 0 && !animator_owned(n)) animated_said_of(e, n, o);
    }
    for (int i = 0; i < n->child_count; i++) animated_said(e, n->children[i]);
}
