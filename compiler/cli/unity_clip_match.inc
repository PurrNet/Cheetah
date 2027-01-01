// What a PurrAnimator's clips set of the match beside bones, as the match plays it. Included by unity_assets.c.
//
// A hitbox a clip turns on for the frames of its swing, a collider's Enabled, Is Trigger or size, and a number, a switch, an
// enum, a vector's or a colour's part of a simulated class's field. Before an asset is written (clip_marks) each such curve is
// found its object, which then says what of it is a clip's (struct node's `puts`): the bake keeps a collider a clip turns on
// in the match, off, as it keeps one that code does. The object's entity, and each collider's that is a part of its own, has
// Animator.SetByClips with them (clip_puts_write). Each thing they set is a case of one system (clip_things_text), written
// into the animators' source, which runs after the animator's step and before the physics'. What the curves come to is the
// package's (packages/animator/curves.purr).
//
// An object's Active is played by what's under it:
// - Where the game's code turns objects off (active_kept) it's turned as that does (InactiveSelf, Settle).
// - Anywhere else nothing of the lowering's knows of a turn, but its methods leave out what's Inactive. So each collider under
//   the object is turned by its shapes' own `off`, each body that moves by itself by the package's Off, which comes a tick
//   later, and each class by Inactive. Its OnEnable and OnDisable hear that: the lowering writes them for a game whose Purr
//   says ClipTurns (Lowerer.Identity.Active.cs, active_declarations).
// What can't be turned so stays as it was, and is said (unity_clip_sets.inc).

enum { CLIP_SHAPE_3D, CLIP_SHAPE_2D, CLIP_BODY_3D, CLIP_MOVER_3D, CLIP_BODY_2D, CLIP_INACTIVE, CLIP_SELF, CLIP_ON_3D, CLIP_ON_PART_3D, CLIP_ON_2D,
       CLIP_TRIGGER_3D, CLIP_TRIGGER_2D, CLIP_FIELD };

// One thing the clips of the game set, each once: a case of the system
typedef struct clip_thing {
    int kind;
    char *component, *field; // A field's: of which component, and its path there
    char *value;             // ...and what it's set to, of `value` and `on`
} clip_thing;

struct clip_put {
    int thing, curve; // `curve`: its place in the controller's
    const owned *of;  // The collider whose entity it's on; NULL for the object's own, and every collider's of a CLIP_SHAPE_
    double rest;      // What it is where no clip sets it
};

static struct {
    clip_thing *items;
    int count, capacity;
    bool meshes; // A MeshCollider or a TerrainCollider is turned, which most games haven't
} clip_things;

static void clip_things_reset(void)
{
    for (int i = 0; i < clip_things.count; i++) free(clip_things.items[i].component), free(clip_things.items[i].field), free(clip_things.items[i].value);
    clip_things.count = 0;
    clip_things.meshes = clips_turn_off = clips_switch_3d = false;
}

static int clip_thing_of(const int kind, const char *component, const char *field, const char *value)
{
    for (int i = 0; i < clip_things.count; i++) {
        const clip_thing *t = &clip_things.items[i];
        if (t->kind == kind && (kind != CLIP_FIELD || (strcmp(t->component, component) == 0 && strcmp(t->field, field) == 0))) return i;
    }
    grow((void **)&clip_things.items, &clip_things.capacity, clip_things.count, sizeof *clip_things.items);
    clip_things.items[clip_things.count] = (clip_thing){kind, component ? dup(component) : NULL, field ? dup(field) : NULL, value ? dup(value) : NULL};
    return clip_things.count++;
}

// Whether an object is one the clips of the PurrAnimator on `by` may set something of: another's clips have it already else
static bool clip_taken(node *n, const node *by)
{
    if (n->put_by && n->put_by != by) return false;
    n->put_by = by;
    return true;
}

static void clip_put_on(node *n, const int thing, const int curve, const owned *of, const double rest)
{
    grow((void **)&n->puts, &n->put_capacity, n->put_count, sizeof *n->puts);
    n->puts[n->put_count++] = (clip_put){thing, curve, of, rest};
}

// Whether what's under an object is all turned with it where no code turns objects off: a NavMesh's and an exported 2D
// collider aren't
static bool clip_turns_whole(const node *n, const node *by)
{
    if (n->gone) return true;
    if (n->put_by && n->put_by != by) return false;
    if (obstacle_owned(n) || purr_extra_owned(n, &agent_component) || physics2d_composite_of(n) || physics_owned(n, PHYSICS_TILEMAP_2D)) return false;
    for (int i = 0; i < n->owned_count; i++) {
        if (!n->owned[i].removed && navmesh_place(n->owned[i].component) >= 0) return false;
    }
    for (int i = 0; i < n->child_count; i++) {
        if (!clip_turns_whole(n->children[i], by)) return false;
    }
    return true;
}

// Whether an object has a collider of these kinds, on or off
static bool clip_collides(const node *n, const int first, const int last)
{
    for (int i = 0; i < n->owned_count; i++) {
        const int kind = n->owned[i].removed ? -1 : physics_kind_named(n->owned[i].component);
        if (kind >= first && kind <= last) return true;
    }
    return false;
}

static void clip_turn_under(node *n, const node *by, const int curve, const double rest)
{
    if (n->gone) return;
    if (!physics_unity_only(n)) {
        if (clip_collides(n, PHYSICS_BOX, PHYSICS_TERRAIN)) clip_put_on(n, clip_thing_of(CLIP_SHAPE_3D, NULL, NULL, NULL), curve, NULL, rest);
        if (clip_collides(n, PHYSICS_BOX_2D, PHYSICS_EDGE_2D)) clip_put_on(n, clip_thing_of(CLIP_SHAPE_2D, NULL, NULL, NULL), curve, NULL, rest);
        if (physics_controller(n) || physics_wheel(n)) clip_put_on(n, clip_thing_of(CLIP_MOVER_3D, NULL, NULL, NULL), curve, NULL, rest);
        else if (physics_owned(n, PHYSICS_RIGIDBODY)) clip_put_on(n, clip_thing_of(CLIP_BODY_3D, NULL, NULL, NULL), curve, NULL, rest);
        if (physics2d_rigidbody(n)) clip_put_on(n, clip_thing_of(CLIP_BODY_2D, NULL, NULL, NULL), curve, NULL, rest);
        clip_things.meshes = clip_things.meshes || clip_collides(n, PHYSICS_MESH, PHYSICS_TERRAIN);
    }
    bool simulated = false;
    for (int i = 0; i < n->owned_count; i++) simulated = simulated || (!n->owned[i].removed && n->owned[i].component->identity);
    if (simulated) {
        clips_turn_off = true;
        clip_put_on(n, clip_thing_of(CLIP_INACTIVE, NULL, NULL, NULL), curve, NULL, rest);
    }
    n->put_by = by;
    for (int i = 0; i < n->child_count; i++) clip_turn_under(n->children[i], by, curve, rest);
}

// Whether a clip turns what an object has of these kinds, and with `off`, whether that's off as the match starts
static bool clip_turns_its(const node *n, const int kind, const int other, const bool off)
{
    for (int i = 0; i < n->put_count; i++) {
        const int is = clip_things.items[n->puts[i].thing].kind;
        if ((is == kind || is == other) && (!off || n->puts[i].rest == 0)) return true;
    }
    return false;
}

static bool clip_keeps_off(const node *n) { return clip_turns_its(n, CLIP_INACTIVE, CLIP_INACTIVE, true); } // (active_write)
static bool clip_shapes_off(const node *n) { return clip_turns_its(n, CLIP_SHAPE_3D, CLIP_SHAPE_2D, true); }
static bool clip_turns_shapes(const node *n) { return clip_turns_its(n, CLIP_SHAPE_3D, CLIP_SHAPE_2D, false); }

// Where a curve's property is in a class's fields, and what it's set to: `aim.x` of a Vector3, `stats.speed` of a struct
static bool clip_field(const project *p, const map_field *fields, const int count, const char *property, text *path, char *value, const size_t size,
                       const char **mixes)
{
    const size_t n = strcspn(property, ".");
    const map_field *f = field_in(fields, count, property, n);
    const map_shape *s = f ? shape_of(p, f->shape) : NULL;
    if (!s || f->keyed || f->tagged || f->named || f->listeners) return false;
    const char *rest = property + n + (property[n] == '.');
    putf(path, "%s%s", path->n ? "." : "", f->name);
    if (strcmp(s->form, "struct") == 0) return clip_field(p, s->fields, s->field_count, rest, path, value, size, mixes);
    static const struct { const char *form, *axes; bool whole; } vectors[] = {
        {"float2", "xy", false}, {"float3", "xyz", false}, {"float4", "xyzw", false}, {"int2", "xy", true}, {"int3", "xyz", true}, {"color", "rgba", false},
    };
    for (size_t i = 0; i < sizeof vectors / sizeof vectors[0]; i++) {
        if (strcmp(s->form, vectors[i].form) != 0) continue;
        if (s->inside) {
            const size_t inside = strlen(s->inside);
            if (strncmp(rest, s->inside, inside) != 0 || rest[inside] != '.') return false;
            rest += inside + 1;
        }
        if (!rest[0] || rest[1] || !strchr(vectors[i].axes, rest[0])) return false;
        putf(path, ".%c", rest[0]);
        *mixes = vectors[i].whole ? "Whole" : "Evenly";
        snprintf(value, size, "%s", vectors[i].whole ? "int(value)" : "value");
        return true;
    }
    if (rest[0]) return false;
    if (strcmp(s->form, "bool") == 0) {
        *mixes = "Any";
        snprintf(value, size, "on");
        return true;
    }
    if (strcmp(s->form, "enum") == 0 && s->enumeration) {
        *mixes = "Most";
        snprintf(value, size, "%s(int(value))", s->enumeration);
        return true;
    }
    if (strcmp(s->form, "number") != 0 || !s->type) return false;
    const bool whole = strcmp(s->type, "float") != 0 && strcmp(s->type, "double") != 0;
    *mixes = whole ? "Whole" : "Evenly";
    if (strcmp(s->type, "float") == 0) snprintf(value, size, "value");
    else snprintf(value, size, "%s(value)", s->type);
    return true;
}

// A collider's own size as code sets one (Lowerer.Unity.Physics.Sizes.cs): `m_Size.x` is `size.x` of its Unity<kind>Shape,
// within what Unity's 2D collider keeps. And a 2D one's Offset, which the package then moves its shape by (Box2D.OffsetAt)
static bool clip_size(const int kind, const char *property, char component[40], char field[16], const char **value)
{
    static const struct { int kind; const char *key, *field, *axes, *value; } sizes[] = {
        {PHYSICS_BOX, "m_Size", "size", "xyz", "value"}, {PHYSICS_BOX, "m_Center", "center", "xyz", "value"},
        {PHYSICS_SPHERE, "m_Radius", "radius", NULL, "value"}, {PHYSICS_SPHERE, "m_Center", "center", "xyz", "value"},
        {PHYSICS_CAPSULE, "m_Radius", "radius", NULL, "value"}, {PHYSICS_CAPSULE, "m_Height", "height", NULL, "value"},
        {PHYSICS_CAPSULE, "m_Center", "center", "xyz", "value"},
        {PHYSICS_BOX_2D, "m_Size", "size", "xy", "Math.Max(value, 0.0001)"},
        {PHYSICS_BOX_2D, "m_EdgeRadius", "edgeRadius", NULL, "Math.Clamp(value, 0, 1000000)"},
        {PHYSICS_CIRCLE_2D, "m_Radius", "radius", NULL, "Math.Clamp(value, 0.0001, 1000000)"},
        {PHYSICS_CAPSULE_2D, "m_Size", "size", "xy", "Math.Max(value, 0.0001)"},
    };
    if (kind >= PHYSICS_BOX_2D && kind <= PHYSICS_EDGE_2D && (strcmp(property, "m_Offset.x") == 0 || strcmp(property, "m_Offset.y") == 0)) {
        snprintf(component, 40, PHYSICS2D_SHAPE_NEED);
        snprintf(field, 16, "offset.%c", property[9]);
        *value = "Math.Clamp(value, -1000000, 1000000)";
        return true;
    }
    for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
        const size_t n = strlen(sizes[i].key);
        if (sizes[i].kind != kind || strncmp(property, sizes[i].key, n) != 0) continue;
        const char *axis = property + n;
        if (sizes[i].axes ? axis[0] != '.' || !axis[1] || axis[2] || !strchr(sizes[i].axes, axis[1]) : axis[0] != '\0') continue;
        snprintf(component, 40, "Unity%sShape", physics_keys[kind]);
        snprintf(field, 16, "%s%s", sizes[i].field, axis);
        *value = sizes[i].value;
        return true;
    }
    return false;
}

// The simulated class on the object whose field a curve sets: the class it names, or one that derives from, whose fields its
// script has too and the match keeps in a component of their own
static const owned *clip_class(const project *p, const node *n, const clip_set *s, text *path, char *value, const size_t size, const char **mixes)
{
    for (int i = 0; i < n->owned_count; i++) {
        const map_component *is = n->owned[i].component;
        if (n->owned[i].removed || !is->identity || (strcmp(is->guid, s->type) != 0 && (!is->class_name || strcmp(is->class_name, s->type) != 0))) continue;
        for (const map_component *c = is; c; c = c->above) {
            for (int k = 0; k < n->owned_count; k++) {
                const owned *o = &n->owned[k];
                if (o->removed || o->component != c || !field_in(c->fields, c->field_count, s->property, strcspn(s->property, "."))) continue;
                path->n = 0;
                return clip_field(p, c->fields, c->field_count, s->property, path, value, size, mixes) ? o : NULL;
            }
        }
    }
    return NULL;
}

// A curve's place among those of its controller that the match plays, given as the first object that plays it is met
static int clip_curve_of(anim_pair *x, const int curve, const char *mixes)
{
    anim_curve *first = &x->curves[x->curves[curve].first];
    if (first->played < 0) {
        first->played = x->played_count++;
        first->mixes = first->swaps ? "Most" : mixes;
    }
    return first->played;
}

// Whether a clip changes what a curve sets from what the object is saved with
static bool clip_changes(const anim_pair *x, const int curve, const double was)
{
    for (int i = 0; i < x->curve_count; i++) {
        const anim_curve *c = &x->curves[i];
        if (c->first == x->curves[curve].first && (fabs(c->set.least - was) >= 1e-4 || fabs(c->set.most - was) >= 1e-4)) return true;
    }
    return false;
}

// Whether an object or one under it has a collider of the match's
static bool clip_hits(const node *n)
{
    if (n->gone) return false;
    if (!physics_unity_only(n) && (clip_collides(n, PHYSICS_BOX, PHYSICS_TERRAIN) || clip_collides(n, PHYSICS_BOX_2D, PHYSICS_EDGE_2D))) return true;
    for (int i = 0; i < n->child_count; i++) {
        if (clip_hits(n->children[i])) return true;
    }
    return false;
}

// Has the match play a curve of the PurrAnimator on `n`, where it can. Whether it does
static bool clip_mark(const project *p, node *n, anim_pair *x, const int i)
{
    const clip_set *s = &x->curves[i].set;
    node *to = (node *)clip_object(n, s->path, true);
    if (!to || !x->curves[i].keys[0]) return false;
    if (strcmp(s->type, "GameObject") == 0) {
        const double was = to->active;
        if (to == n || strcmp(s->property, "m_IsActive") != 0 || !clip_sets_matter(to) || !clip_changes(x, i, was)) return false;
        if (active_kept) {
            if (!clip_taken(to, n)) return false;
            active_sent |= 8;
            clip_put_on(to, clip_thing_of(CLIP_SELF, NULL, NULL, NULL), clip_curve_of(x, i, "Any"), NULL, was);
        } else {
            if (!clip_turns_whole(to, n)) return false;
            clip_turn_under(to, n, clip_curve_of(x, i, "Any"), was);
        }
        to->clip_turns = true;
        if (!x->curves[i].hits && clip_hits(to)) x->curves[i].hits = dup(to->name);
        return true;
    }
    text path = {0};
    char value[160];
    const char *mixes = NULL;
    puts_(&path, "");
    const owned *o = clip_class(p, to, s, &path, value, sizeof value, &mixes);
    if (o) {
        const bool has = get_flat(o, s->property) && clip_taken(to, n);
        if (has) clip_put_on(to, clip_thing_of(CLIP_FIELD, o->component->name, path.s, value), clip_curve_of(x, i, mixes), NULL, physics_number(o, s->property, 0));
        free(path.s);
        return has;
    }
    free(path.s);
    o = clip_sets_component(to, s);
    const int kind = o ? physics_kind_named(o->component) : -1;
    const bool three = kind >= PHYSICS_BOX && kind <= PHYSICS_TERRAIN, flat = kind >= PHYSICS_BOX_2D && kind <= PHYSICS_EDGE_2D;
    if (!three && !flat) return false;
    const bool on = strcmp(s->property, "m_Enabled") == 0, trigger = strcmp(s->property, "m_IsTrigger") == 0;
    if (on || trigger) {
        const double was = physics_number(o, s->property, on);
        if (!clip_changes(x, i, was) || !clip_taken(to, n)) return false;
        const int as = on ? (three ? CLIP_ON_3D : CLIP_ON_2D) : three ? CLIP_TRIGGER_3D : CLIP_TRIGGER_2D;
        clip_put_on(to, clip_thing_of(as, NULL, NULL, NULL), clip_curve_of(x, i, "Any"), o, was);
        clip_things.meshes = clip_things.meshes || kind == PHYSICS_MESH;
        to->clip_switches = true;
        clips_switch_3d = clips_switch_3d || (on && three);
        if (on && !x->curves[i].hits) {
            text hits = {0};
            putf(&hits, "%s's %s", to->name, physics_said_key(kind));
            x->curves[i].hits = hits.s;
        }
        return true;
    }
    char component[40], field[16];
    const char *to_value;
    if (!clip_size(kind, s->property, component, field, &to_value)) return false;
    const double was = physics_number(o, s->property, strncmp(s->property, "m_Size", 6) == 0 ? 1 : strcmp(s->property, "m_Radius") == 0 ? 0.5 : strcmp(s->property, "m_Height") == 0 ? 2 : 0);
    if (!clip_changes(x, i, was) || !clip_taken(to, n)) return false;
    clip_put_on(to, clip_thing_of(CLIP_FIELD, component, field, to_value), clip_curve_of(x, i, "Evenly"), o, was);
    if (strcmp(component, PHYSICS2D_SHAPE_NEED) == 0) to->clip_offsets = true;
    else to->clip_sizes = true;
    return true;
}

// Of an asset's objects, before any is written: what the clips of each PurrAnimator set of the match
static void clip_marks(const project *p, node *n)
{
    if (n->gone) return;
    anim_pair *x;
    const owned *o = animator_owned(n);
    if (o && animator_reason_of(o, &x) == ANIMATOR_CARRIED) {
        clip_curves_read(x);
        if (x->curve_count) n->plays = grab(sizeof *n->plays * (size_t)x->curve_count);
        for (int i = 0; i < x->curve_count; i++) {
            const int first = x->curves[i].first;
            n->plays[i] = first == i ? clip_mark(p, n, x, i) : n->plays[first];
        }
    }
    for (int i = 0; i < n->child_count; i++) clip_marks(p, n->children[i]);
}

// The collider that is an object's own entity's, where each is an entity of its own (physics_apart, physics2d_apart)
static const owned *clip_own(const node *n, const bool flat)
{
    const owned *own = NULL;
    if (flat) {
        const physics2d_frame frame = physics2d_frame_for(n);
        physics2d_collider *all;
        if (physics2d_colliders_of(n, &frame, &all) > 0) own = all[0].o;
        free(all);
        return own;
    }
    physics_laid *all;
    const int count = physics_lay(n, &all);
    for (int i = 0; i < count && !own; i++) own = all[i].own ? all[i].o : NULL;
    free(all);
    return own;
}

// What clips set of an object's entity, or of `part`, a collider of its that is an entity under it
static void clip_puts_write(emitter *e, const node *n, const owned *part, const int depth)
{
    if (!n->put_count) return;
    const bool part_flat = part && physics_kind_named(part->component) >= PHYSICS_RIGIDBODY_2D;
    const owned *own[2] = {NULL, NULL};
    for (int i = 0; i < n->put_count && !part; i++) {
        if (!n->puts[i].of) continue;
        const bool flat = physics_kind_named(n->puts[i].of->component) >= PHYSICS_RIGIDBODY_2D;
        if (!own[flat]) own[flat] = clip_own(n, flat);
    }
    text sets = {0};
    puts_(&sets, "");
    // Those of one thing after one another: on is where all of them say so (clip_things_text)
    for (int thing = 0; thing < clip_things.count; thing++) {
        const int kind = clip_things.items[thing].kind;
        for (int i = 0; i < n->put_count; i++) {
            const clip_put *put = &n->puts[i];
            if (put->thing != thing) continue;
            const bool shape = kind == CLIP_SHAPE_3D || kind == CLIP_SHAPE_2D;
            if (part ? (shape ? part_flat != (kind == CLIP_SHAPE_2D) : put->of != part) : put->of && put->of != own[0] && put->of != own[1]) continue;
            const int as = part && kind == CLIP_ON_3D ? clip_thing_of(CLIP_ON_PART_3D, NULL, NULL, NULL) : thing;
            putf(&sets, "%sAnimator.SetByClip { curve = %d, thing = %d", sets.n ? ", " : "", put->curve, as);
            if (put->rest != 0) physics_put(&sets, "rest", put->rest);
            puts_(&sets, " }");
        }
    }
    if (sets.n) {
        char *animated = joint_path(e, n->put_by);
        indent(&e->out, depth);
        putf(&e->out, "Animator.SetByClips { animated = %s, sets = [%s] };\n", n->put_by == n && !part ? "this" : animated, sets.s);
        free(animated);
    }
    free(sets.s);
}

// Whether some class of the game's sizes a collider, whose lowering then declares what it reads and sets
static bool clip_sizes_declared(const project *p, const bool every, const char *need)
{
    if (every) return true;
    for (int i = 0; i < p->component_count; i++) {
        const map_component *c = &p->components[i];
        for (int k = 0; k < c->require_count; k++) {
            if (strcmp(c->requires[k], need) == 0) return true;
        }
    }
    return false;
}

static void clip_sizes_text(const project *p, text *t)
{
    bool sized[2] = {false, false}, moved = false;
    for (int i = 0; i < clip_things.count; i++) {
        const char *component = clip_things.items[i].component;
        if (component && strcmp(component, PHYSICS2D_SHAPE_NEED) == 0) moved = true;
        else if (component && strncmp(component, "Unity", 5) == 0 && ends_with(component, "Shape")) sized[strstr(component, "2DShape") != NULL] = true;
    }
    if (sized[0] && !clip_sizes_declared(p, every_collider.sizes_3d, COLLIDER_SIZE_NEED)) {
        puts_(t, "component UnityBoxColliderShape\n{\n    float3 center;\n    float3 size = float3(1, 1, 1);\n}\n"
                 "component UnitySphereColliderShape\n{\n    float3 center;\n    float radius = 0.5;\n}\n"
                 "component UnityCapsuleColliderShape\n{\n    float3 center;\n    float radius = 0.5;\n    float height = 2;\n    int direction = 1;\n}\n");
    }
    if (sized[1] && !clip_sizes_declared(p, every_collider.sizes_2d, COLLIDER2D_SIZE_NEED)) {
        puts_(t, "component UnityBoxCollider2DShape\n{\n    float2 size = float2(1, 1);\n    float edgeRadius;\n}\n"
                 "component UnityCircleCollider2DShape\n{\n    float radius = 0.5;\n}\n"
                 "component UnityCapsuleCollider2DShape\n{\n    float2 size = float2(0.5, 1);\n    int direction;\n}\n");
    }
    if (moved && !clip_sizes_declared(p, every_collider.shapes_2d, PHYSICS2D_SHAPE_NEED)) {
        puts_(t, "component " PHYSICS2D_SHAPE_NEED "\n{\n    float2 offset;\n    float2 x = float2(1, 0);\n    float2 y = float2(0, 1);\n    float friction = 0.4;\n"
                 "    float bounce;\n    int frictionCombine = 1;\n    int bounceCombine = 4;\n    int combines = 33;\n    long material;\n}\n");
    }
}

// A case that has each of these shapes' `field` be `to`, where the entity has one
static void clip_shapes_text(text *t, const char *package, const char *const *shapes, const char *field, const char *to)
{
    for (int i = 0; shapes[i]; i++) {
        putf(t, "            if (world.TryGet<%s.%s>(entity, out var the%s) && the%s.%s != %s)\n"
                "                world.Edit<%s.%s>(entity, shape) { shape.%s = %s; }\n",
             package, shapes[i], shapes[i], shapes[i], field, to, package, shapes[i], field, to);
    }
}

// What the clips of the game's PurrAnimators set of the match, each tick: the last of the animator's step, so that a hitbox is
// on where and while its clip has it so and code that's [After(Stages.Animation)] finds it set, and before the physics'
static void clip_things_text(text *t)
{
    if (!clip_things.count) return;
    static const char *const solid_3d[] = {"Box", "Sphere", "Capsule", NULL}, *const all_3d[] = {"Box", "Sphere", "Capsule", "MeshCollider", "HullCollider", "HeightFieldCollider", NULL},
                      *const sensor_3d[] = {"Box", "Sphere", "Capsule", "HullCollider", NULL},
                      *const all_2d[] = {"Box", "Circle", "Capsule", "Polygon", "Segment", NULL};
    bool three = false, flat = false, edits = false, keeps = false;
    for (int i = 0; i < animators.pair_count; i++) keeps = keeps || (animators.pairs[i].played_count && bake_controller_keeps(animators.pairs[i].is));
    for (int i = 0; i < clip_things.count; i++) {
        const clip_thing *is = &clip_things.items[i];
        edits = edits || (is->kind != CLIP_BODY_3D && is->kind != CLIP_MOVER_3D && is->kind != CLIP_BODY_2D && is->kind != CLIP_INACTIVE && is->kind != CLIP_SELF);
        three = three || is->kind == CLIP_SHAPE_3D || is->kind == CLIP_BODY_3D || is->kind == CLIP_MOVER_3D || is->kind == CLIP_ON_3D || is->kind == CLIP_ON_PART_3D || is->kind == CLIP_TRIGGER_3D
              || (is->kind == CLIP_FIELD && ends_with(is->component, "ColliderShape"));
        flat = flat || is->kind == CLIP_SHAPE_2D || is->kind == CLIP_BODY_2D || is->kind == CLIP_ON_2D || is->kind == CLIP_TRIGGER_2D
             || (is->kind == CLIP_FIELD && ends_with(is->component, "Collider2DShape"));
    }
    putf(t, "\n// What the clips set of the match beside bones, by what plays (Animator.SetByClips). Several of one thing, an object and those\n"
            "// above it, have it on where all of them do\n"
            "[Stage(Animator.AnimatorStages.Step, 4)%s%s]\n"
            "system SetWhatClipsSet(%sAnimator.SetByClips by, %sWorld world)\n{\n"
            "    if (!world.TryGet<Animator.Animated>(by.animated, out var a)) return;\n"
            "    mut bool on = true;\n"
            "    for (var i = 0; i < by.sets.count; i++)\n    {\n"
            "        var one = by.sets[i];\n"
            "        var value = Animator.CurveOf(a, one.curve, one.rest%s);\n"
            "        on = on && value != 0;\n"
            "        if (i + 1 < by.sets.count && by.sets[i + 1].thing == one.thing) continue;\n"
            "        SetByClip(world, this, one.thing, value, on);\n"
            "        on = true;\n    }\n}\n\n"
            "void SetByClip(%sWorld world, Entity entity, int thing, float value, bool on)\n{\n    switch (thing)\n    {\n",
         three ? ", Before(Box3D.PhysicsStages.Step)" : "", flat ? ", Before(Box2D.PhysicsStages.Step)" : "",
         keeps ? "mut " : "", edits ? "mut " : "", keeps ? ", by.sets[i].moved" : "", edits ? "mut " : "");
    for (int i = 0; i < clip_things.count; i++) {
        const clip_thing *is = &clip_things.items[i];
        putf(t, "        case %d:\n", i);
        switch (is->kind) {
        case CLIP_SHAPE_3D: clip_shapes_text(t, "Box3D", clip_things.meshes ? all_3d : solid_3d, "off", "!on"); break;
        case CLIP_SHAPE_2D: clip_shapes_text(t, "Box2D", all_2d, "off", "!on"); break;
        case CLIP_TRIGGER_3D: clip_shapes_text(t, "Box3D", clip_things.meshes ? sensor_3d : solid_3d, "sensor", "on"); break;
        case CLIP_TRIGGER_2D: clip_shapes_text(t, "Box2D", all_2d, "sensor", "on"); break;
        case CLIP_BODY_3D:
        case CLIP_BODY_2D: {
            // (one that's Kinematic stays: it has no shape while it's off, and is there the tick it's turned on)
            const char *package = is->kind == CLIP_BODY_3D ? "Box3D" : "Box2D";
            putf(t, "            if (on && world.Has<%s.Off>(entity)) entity.Remove(%s.Off);\n"
                    "            else if (!on && !world.Has<%s.Off>(entity) && world.TryGet<%s.Body>(entity, out var its%d) && its%d.type == %s.BodyType.Dynamic) entity.Add(%s.Off);\n",
                 package, package, package, package, i, i, package, package);
            break;
        }
        case CLIP_MOVER_3D:
            puts_(t, "            if (on && world.Has<Box3D.Off>(entity)) entity.Remove(Box3D.Off);\n"
                     "            else if (!on && !world.Has<Box3D.Off>(entity)) entity.Add(Box3D.Off);\n");
            break;
        case CLIP_INACTIVE:
            putf(t, "            if (on == !world.Has<UnityEngine.Inactive>(entity)) break;\n"
                    "            if (on)\n            {\n%s                entity.Remove(UnityEngine.Inactive);\n            }\n"
                    "            else\n            {\n%s                entity.Add(UnityEngine.Inactive);\n            }\n",
                 active_sent & 16 ? "                entity.Send(UnityEngine.Enabling { });\n" : "",
                 active_sent & 32 ? "                entity.Send(UnityEngine.Disabling { });\n" : "");
            break;
        case CLIP_SELF:
            puts_(t, "            if (on != world.Has<UnityEngine.InactiveSelf>(entity)) break;\n"
                     "            if (on) entity.Remove(UnityEngine.InactiveSelf);\n"
                     "            else entity.Add(UnityEngine.InactiveSelf);\n"
                     "            entity.Send(UnityEngine.Settle { of = entity });\n");
            break;
        case CLIP_ON_3D:
        case CLIP_ON_PART_3D:
            putf(t, "            if (!world.TryGet<Box3D.CollisionFilter>(entity, out var filter) || (filter.category != 0) == on) break;\n"
                    "            var layer = world.TryGet<UnityEngine.Layer>(%s, out var its) ? its.value : 0;\n"
                    "            world.Edit<Box3D.CollisionFilter>(entity, changed)\n            {\n"
                    "                changed.category = on ? 1L << layer : 0;\n"
                    "                changed.mask = on ? (long(UnityEngine.LayerMatrix.COLLIDES[layer]) & 0xFFFFFFFFL) | 0x100000000L : 0;\n            }\n",
                 is->kind == CLIP_ON_3D ? "entity" : "world.Parent(entity)");
            break;
        case CLIP_ON_2D:
            puts_(t, "            if (world.TryGet<Box2D.CollisionFilter>(entity, out var flat) && flat.off == on)\n"
                     "                world.Edit<Box2D.CollisionFilter>(entity, changed) { changed.off = !on; }\n");
            break;
        default:
            putf(t, "            if (world.TryGet<%s>(entity, out var has%d) && has%d.%s != %s)\n"
                    "                world.Edit<%s>(entity, set) { set.%s = %s; }\n",
                 is->component, i, i, is->field, is->value, is->component, is->field, is->value);
        }
        puts_(t, "            break;\n");
    }
    puts_(t, "    }\n}\n");
}
