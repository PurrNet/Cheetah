// What the simulation takes of an object, for the editor's hint
// (unity/dev.purrnet.cheetah/Documentation~/index.md, the same).
//
// Two answers, both the bake's own:
// - of a kind of component, by the name Unity's files key its documents by (`purr unity --kinds`, unity_kinds): what
//   the bake does with one, by the same reading it bakes with (physics_kind_of, the left-out table physics_unsaid says,
//   what each kind it takes becomes), so an object not yet saved or built is answered by its components' types;
// - of each object of each prefab and scene it baked (unity_assets_read's `objects`, written by the editor's build as
//   Library/Purr/objects.json): whether it is an entity of the match and why, the body its colliders are on, the
//   kinds it read of it, and every warning said at it (hints_note, from physics_warn), for what only the whole game
//   decides.
//
// Included by unity_assets.c after unity_names.inc, whose types and helpers it uses; hints_note is declared before
// unity_physics.inc, which calls it.

// ---------------------------------------------------------------------------
// Of a kind

// What each kind the bake reads becomes in the match, where physics_left says nothing of it: the words of a line of the
// hint, after "Simulated: ". A kind with neither is a mistake the tests find (unity_kinds_answer_every_kind_the_bake_reads).
static const char *const hints_becomes[PHYSICS_KINDS] = {
    [PHYSICS_RIGIDBODY] = "a physics body in the match (Box3D), with its Mass, drag and gravity",
    [PHYSICS_BOX] = "a box on this object's PurrRigidbody or one above it, or static without one",
    [PHYSICS_SPHERE] = "a sphere on this object's PurrRigidbody or one above it, or static without one",
    [PHYSICS_CAPSULE] = "a capsule on this object's PurrRigidbody or one above it, or static without one",
    [PHYSICS_MESH] = "a mesh exported by the editor. Convex: a hull on this object's PurrRigidbody or one above it, or static without one. Not Convex: static, with no PurrRigidbody above it",
    [PHYSICS_TERRAIN] = "static ground with the terrain's heights and holes, exported by the editor, with no PurrRigidbody above it",
    [PHYSICS_WHEEL] = "a wheel of this object's PurrRigidbody or the one above it: a suspension, and a tire that a motor, a brake and the ground turn",
    [PHYSICS_CONTROLLER] = "a character that code moves with Move: an upright capsule with its slope limit, step offset and skin width",
    [PHYSICS_HINGE] = "a joint that turns around its axis",
    [PHYSICS_FIXED] = "a joint that holds two bodies together",
    [PHYSICS_SPRING] = "a joint that keeps two bodies within a distance",
    [PHYSICS_CHARACTER_JOINT] = "a joint that turns around its anchor within its limits",
    [PHYSICS_CONFIGURABLE] = "the joint its motions describe",
    [PHYSICS_RIGIDBODY_2D] = "a 2D physics body in the match (Box2D), with its Mass, drag and gravity",
    [PHYSICS_BOX_2D] = "a box on this object's PurrRigidbody2D or one above it, or static without one",
    [PHYSICS_CIRCLE_2D] = "a circle on this object's PurrRigidbody2D or one above it, or static without one",
    [PHYSICS_CAPSULE_2D] = "a capsule on this object's PurrRigidbody2D or one above it, or static without one",
    [PHYSICS_POLYGON_2D] = "convex pieces on this object's PurrRigidbody2D or one above it, or static without one",
    [PHYSICS_EDGE_2D] = "segments on this object's PurrRigidbody2D or one above it, or static without one",
    [PHYSICS_HINGE_2D] = "a joint that turns around its anchor",
    [PHYSICS_FIXED_2D] = "a joint that holds two bodies together",
    [PHYSICS_DISTANCE_2D] = "a joint that keeps two bodies at a distance",
    [PHYSICS_SPRING_2D] = "a spring between two bodies",
    [PHYSICS_SLIDER_2D] = "a joint that slides along its angle",
    [PHYSICS_WHEEL_2D] = "a wheel on a suspension",
    [PHYSICS_FRICTION_2D] = "a joint that slows two bodies against each other",
    [PHYSICS_TILEMAP_2D] = "its tiles' shapes, exported by the editor: static polygons, or merged by its CompositeCollider2D",
    [PHYSICS_COMPOSITE_2D] = "its merged shapes, exported by the editor: static polygons or edges, by its Geometry Type",
};

// What a kind of component is to the hint
typedef struct hint_kind {
    const char *type;    // As Unity's files key its documents: "Transform"
    const char *word;    // "simulated": the match has it; "unity": the simulation doesn't see it and doesn't need to;
                         // "left": something one would expect to matter in the match that it leaves out
    const char *becomes; // simulated, and unity's with something to say: what it is
    const char *why;     // left: why, and what to do, as the bake says it ("which ...")
    const char *setting; // left only where this property of the component is on (Unity's serialized name); else always
    bool entity;         // left only on an object that is an entity of the match; Unity's on any other
    bool keeps;          // the physics of the object and of every object under it is Unity's (UnityOnlyPhysics, and a
                         // Rigidbody or Rigidbody2D of Unity's own)
} hint_kind;

// The kinds the bake reads that aren't Unity's physics, and what it does with each. And after them, editorial: kinds
// the bake makes nothing of that a developer would expect to move or stop things in the match, so their falling to
// "Unity's" is a decision: the tests hold that they're none of the bake's kinds
// (unity_kinds_editorial_are_none_of_the_bakes). NavMeshAgent's "Make Simulated (PurrNavMeshAgent)" is what
// the lowering says of one in simulated code too (NavigationWords, compiler/csharp/Lowering/Lowerer.cs): change the two together.
static const hint_kind hints_named[] = {
    {"Transform", "simulated", "the object's position in the match, if the object is in the simulation", NULL, NULL, false, false},
    {"RectTransform", "simulated", "the object's position in the match, if the object is in the simulation", NULL, NULL, false, false},
    {"PurrEntity", "simulated", "puts the object in the match, with the components it lists", NULL, NULL, false, false},
    {"UnityOnlyPhysics", "unity", "keeps Unity's own physics for this object and everything under it", NULL, NULL, false, true},
    {"PlatformEffector2D", "simulated", "a one-way platform made of the colliders with Used By Effector", NULL, NULL, false, false},
    {"PurrNavMeshAgent", "simulated", "walks the match's NavMeshes to where simulated code sends it", NULL, NULL, false, false},
    {"NavMeshObstacle", "simulated", "in the way of the match's agents, where simulated code walks a NavMesh", NULL, NULL, false, false},
    {"NavMeshLink", "simulated", "a way over for the match's agents, where simulated code walks a NavMesh", NULL, NULL, false, false},
    {"OffMeshLink", "simulated", "a way over for the match's agents, where simulated code walks a NavMesh", NULL, NULL, false, false},
    {"Tilemap", "simulated", "its tiles are the match's, and simulated code can change them", NULL, NULL, false, false},
    {"Grid", "simulated", "simulated code can ask where its cells are", NULL, NULL, false, false},
};
static const hint_kind hints_editorial[] = {
    {"NavMeshAgent", "left", NULL,
     "which the match doesn't run, so the agent doesn't move the object. Right-click it in the Inspector and pick Make Simulated "
     "(PurrNavMeshAgent), or remove the object's simulated classes and body to keep it out of the match", NULL, true, false},
    {"Animator", "left", NULL,
     "with Apply Root Motion, which the match doesn't run. Use a PurrAnimator instead, or turn Apply Root Motion off and "
     "move the object from a [Simulate] method", "m_ApplyRootMotion", true, false},
    {"ConstantForce2D", "left", NULL,
     "which isn't supported, so nothing pushes the body. Use AddForce in a [Simulate] method",
     NULL, true, false},
};

// The name Unity's files key a document by, read as the bake reads one: Unity's physics' kind, or -1
static int hints_kind_of(const char *type)
{
    yaml_document d = {0};
    d.type = (char *)type;
    return physics_kind_of(&d);
}

// What the bake says of a kind of Unity's 2D physics it reads no more of than its name (PHYSICS_2D), but the one-way
// platform it does read: what physics2d_unsaid says at the object, but where it names a fix for the one kind, which it
// says there
static const char *hints_left_2d(const char *type)
{
    if (strstr(type, "Joint")) {
        return "which isn't supported yet, so the bodies aren't joined. Build to see what to use instead, or add "
               "UnityOnlyPhysics to keep Unity's physics";
    }
    if (strstr(type, "Effector")) {
        return "which isn't supported yet, so it has no effect. Build to see what to use instead, or add UnityOnlyPhysics "
               "to keep Unity's physics";
    }
    if (strstr(type, "Collider")) {
        return "which isn't supported yet, so it's left out of the simulation. Use another 2D collider (box, circle, capsule, "
               "polygon or edge), or add UnityOnlyPhysics to keep Unity's physics";
    }
    return "which isn't supported yet, so it's left out of the simulation. Add UnityOnlyPhysics to keep Unity's physics";
}

static void hints_put_field(text *t, const char *key, const char *value)
{
    putf(t, ", \"%s\": ", key);
    put_json(t, value ? value : "");
}

// What is said of a kind of Unity's own that the package has its own of (purr_twins): a Rigidbody or Rigidbody2D, which
// keeps its object's physics Unity's, a joint, which is only ever on such a body, and a WheelCollider, which holds the
// match's body up nowhere. `words` holds the sentence
static bool hints_unitys(const char *type, hint_kind *k, char words[320])
{
    const char *ours = purr_twin_of(type);
    if (!ours) return false;
    const bool body = hints_kind_of(type) == PHYSICS_UNITYS_BODY;
    if (body) {
        snprintf(words, 320, "Unity's own physics, which isn't in the match, nor are the colliders on this object and under it. Use %s "
                             "for the match", ours);
    } else if (hints_kind_of(type) == PHYSICS_UNITYS_WHEEL) {
        k->word = "left"; // (under a Rigidbody of Unity's own it's kept Unity's with it, which that one says)
        k->why = physics_unitys_wheel_left;
        return true;
    } else {
        snprintf(words, 320, "a joint in Unity's own physics, which isn't in the match. Use %s on a %s for the match", ours, strstr(type, "2D") ? "PurrRigidbody2D" : "PurrRigidbody");
    }
    k->word = "unity";
    k->becomes = words;
    k->keeps = body;
    return true;
}

// One kind's answer, as an item of the list
static void hints_answer(text *t, const char *type)
{
    hint_kind k = {type, "unity", NULL, NULL, NULL, false, false};
    const int kind = hints_kind_of(type);
    char words[320];
    bool found = hints_unitys(type, &k, words);
    for (size_t i = 0; i < sizeof hints_named / sizeof hints_named[0] && !found; i++) {
        if (strcmp(hints_named[i].type, type) == 0) k = hints_named[i], found = true;
    }
    for (size_t i = 0; i < sizeof hints_editorial / sizeof hints_editorial[0] && !found; i++) {
        if (strcmp(hints_editorial[i].type, type) == 0) k = hints_editorial[i], found = true;
    }
    if (!found && kind == PHYSICS_2D) {
        k.word = "left";
        k.why = hints_left_2d(type);
    } else if (!found && kind >= 0 && kind != PHYSICS_UNITY_ONLY && kind != PHYSICS_UNITYS_BODY) {
        const char *left = physics_left[kind];
        const char *comma = left ? strstr(left, ", ") : NULL;
        if (comma) {
            k.word = "left";
            k.why = comma + 2;
        } else {
            k.word = hints_becomes[kind] ? "simulated" : "unknown"; // The tests say which kind has no words
            k.becomes = hints_becomes[kind];
        }
    }
    // Whether the bake reads a document of the kind at all: any of its physics, a Transform, its package's own two.
    // And whether it is physics, which a UnityOnlyPhysics on the object or above it keeps Unity's (physics_unity_only)
    bool read = kind >= 0;
    for (size_t i = 0; i < sizeof hints_named / sizeof hints_named[0]; i++) read |= strcmp(hints_named[i].type, type) == 0;
    const bool physics = kind >= 0 && kind != PHYSICS_UNITY_ONLY && kind != PHYSICS_UNITYS_BODY;
    puts_(t, "{\"type\": ");
    put_json(t, type);
    hints_put_field(t, "word", k.word);
    hints_put_field(t, "becomes", k.becomes);
    hints_put_field(t, "why", k.why);
    hints_put_field(t, "setting", k.setting);
    putf(t, ", \"entity\": %s, \"keeps\": %s, \"read\": %s, \"physics\": %s}", k.entity ? "true" : "false",
         k.keeps ? "true" : "false", read ? "true" : "false", physics ? "true" : "false");
}

char *unity_kinds(const char *names)
{
    text t = {0};
    puts_(&t, "{\"version\": 1, \"kinds\": [");
    int count = 0;
    for (const char *at = names; at && *at;) {
        const char *end = at + strcspn(at, "\r\n");
        // A name as C# has one: letters, digits and '_' (a namespace's '.' left to the caller)
        size_t n = (size_t)(end - at);
        while (n && (at[n - 1] == ' ' || at[n - 1] == '\t')) n--;
        while (n && (*at == ' ' || *at == '\t')) at++, n--;
        if (n && n < 256) {
            char type[256];
            memcpy(type, at, n);
            type[n] = '\0';
            puts_(&t, count++ ? ",\n  " : "\n  ");
            hints_answer(&t, type);
        }
        at = end;
        while (*at == '\r' || *at == '\n') at++;
    }
    puts_(&t, count ? "\n]}\n" : "]}\n");
    return t.s;
}

int unity_kinds_known(const char **names, const int capacity)
{
    int count = 0;
    for (int k = 0; k < PHYSICS_KINDS; k++) {
        if (k == PHYSICS_2D) continue; // Its name is none of Unity's: any other 2D kind is it, by its own name
        if (k == PHYSICS_UNITYS_BODY || k == PHYSICS_UNITYS_WHEEL) continue; // Unity's own bodies and wheel, by their names, below
        // A kind the package has its own component for is read from that one, by its class's name
        const char *twin = purr_twin_of(physics_keys[k]);
        if (count < capacity) names[count] = twin ? twin : physics_keys[k];
        count++;
    }
    static const char *const unitys[] = {"Rigidbody", "Rigidbody2D", "WheelCollider"};
    for (size_t i = 0; i < sizeof unitys / sizeof unitys[0]; i++) {
        if (count < capacity) names[count] = unitys[i];
        count++;
    }
    for (size_t i = 0; i < sizeof hints_named / sizeof hints_named[0]; i++) {
        if (count < capacity) names[count] = hints_named[i].type;
        count++;
    }
    return count;
}

int unity_kinds_editorial(const char **names, const int capacity)
{
    int count = 0;
    for (size_t i = 0; i < sizeof hints_editorial / sizeof hints_editorial[0]; i++) {
        if (count < capacity) names[count] = hints_editorial[i].type;
        count++;
    }
    return count;
}

// ---------------------------------------------------------------------------
// Of each object

// A warning the bake said at an object, kept until its asset's record is written (hints_asset)
typedef struct hint_note {
    const node *n;
    char guid[33]; // The file it was said in: what it's said of there, and only there
    char *component; // The kind it's of: the word after its "a" or "an", as every physics_warn begins
    char *what, *why;
} hint_note;

static hint_note *hints_notes;
static int hints_note_count, hints_note_capacity;
static text hints_out;   // The record so far: each asset's, as it's written
static int hints_assets; // ...how many

static void hints_note(const emitter *e, const node *n, const char *what, const char *why)
{
    grow((void **)&hints_notes, &hints_note_capacity, hints_note_count, sizeof *hints_notes);
    hint_note *h = &hints_notes[hints_note_count++];
    h->n = n;
    snprintf(h->guid, sizeof h->guid, "%s", e->file ? e->file->guid : "");
    const char *word = strncmp(what, "an ", 3) == 0 ? what + 3 : strncmp(what, "a ", 2) == 0 ? what + 2 : what;
    const size_t length = strcspn(word, " ,");
    h->component = grab(length + 1);
    memcpy(h->component, word, length);
    h->what = dup(what);
    h->why = dup(why);
}

static void hints_list_item(text *t, int *count, const char *value)
{
    puts_(t, (*count)++ ? ", " : "");
    put_json(t, value);
}

// Each kind the bake read of the object, by its component's name: Unity's key (a 2D kind it reads by its name alone by
// that name, and a body of Unity's own by its own), one of the package's own by its class's (PurrRigidbody), and the
// package's two by their names
static void hints_kinds(const node *n, text *t)
{
    int count = 0;
    if (n->purr) hints_list_item(t, &count, "PurrEntity");
    for (int i = 0; i < n->owned_count; i++) {
        const owned *o = &n->owned[i];
        const int kind = o->removed ? -1 : physics_kind_named(o->component);
        if (kind < 0) continue;
        const char *twin = get_flat(o, PHYSICS_TWIN);
        hints_list_item(t, &count, kind == PHYSICS_2D || kind == PHYSICS_UNITYS_BODY || kind == PHYSICS_UNITYS_WHEEL ? get_flat(o, PHYSICS_TYPE) : twin ? twin : physics_keys[kind]);
    }
}

// The object's own simulated classes (its scripts), by their C# names with their namespaces
static void hints_classes(const node *n, text *t)
{
    int count = 0;
    for (int i = 0; i < n->owned_count; i++) {
        const owned *o = &n->owned[i];
        if (!o->removed && o->component->identity && !o->as) {
            hints_list_item(t, &count, o->component->class_name ? o->component->class_name : o->component->name);
        }
    }
}

static bool hints_has_kinds(const node *n)
{
    if (n->purr) return true;
    for (int i = 0; i < n->owned_count; i++) {
        if (!n->owned[i].removed && (physics_kind_named(n->owned[i].component) >= 0 || n->owned[i].component->identity))
            return true;
    }
    return false;
}

static bool hints_physics(const node *n)
{
    for (int i = 0; i < n->owned_count; i++) {
        const int kind = n->owned[i].removed ? -1 : physics_kind_named(n->owned[i].component);
        if (kind >= 0 && kind != PHYSICS_UNITY_ONLY && kind != PHYSICS_UNITYS_BODY) return true;
    }
    return false;
}

// Where the object's colliders are a body: "own" (its PurrRigidbody's), "controller" (its CharacterController's), "above"
// (the Rigidbody's of the object `above` names, by its path), "static" (a static body of their own), or "" (none of
// the simulation's, or a wheel's with no body to hold up)
static const char *hints_body(const emitter *e, const node *n, const bool three, text *above)
{
    if (three ? !physics_entity(n) : !physics2d_entity(n)) return "";
    if (three && physics_controller(n)) return "controller";
    const node *body = three ? physics_body(n) : physics2d_body(n);
    if (!body) return three && !physics_shaped(n) ? "" : "static";
    if (body == n) return "own";
    game_object_path(e, body, above);
    return "above";
}

// One object's record: `reached`, every object above it is in the match
static void hints_object(const emitter *e, const node *n, const bool reached, const bool root, bool *any)
{
    int notes = 0;
    for (int i = 0; i < hints_note_count; i++) notes += hints_notes[i].n == n && strcmp(hints_notes[i].guid, e->file->guid) == 0;
    const bool entity = reached && (root || (emitted_entity(n) && !plain_unnamed(n)));
    if (!entity && !notes && !hints_has_kinds(n)) return;
    bool off = false;
    for (const node *up = n; up; up = up->parent) off |= !turned_on(up); // (a clip turns it on, and not code)
    text path = {0}, above = {0}, above2d = {0};
    puts_(&path, "");
    puts_(&above, "");
    puts_(&above2d, "");
    game_object_path(e, n, &path);
    puts_(&hints_out, *any ? ",\n      {\"path\": " : "\n      {\"path\": ");
    *any = true;
    put_json(&hints_out, path.s);
    putf(&hints_out, ", \"entity\": %s, \"transform\": %s, \"why\": [", entity ? "true" : "false",
         entity && !physics_transformless(e, n) ? "true" : "false");
    int count = 0;
    bool identity = false;
    for (int i = 0; i < n->owned_count; i++) identity |= !n->owned[i].removed && n->owned[i].component->identity;
    if (root) hints_list_item(&hints_out, &count, "prefab");
    if (n->purr) hints_list_item(&hints_out, &count, "PurrEntity");
    if (identity) hints_list_item(&hints_out, &count, "class");
    if (physics_entity(n)) hints_list_item(&hints_out, &count, "body");
    if (physics2d_entity(n)) hints_list_item(&hints_out, &count, "body2d");
    if (purr_extra_owned(n, &agent_component)) hints_list_item(&hints_out, &count, "agent");
    if (obstacle_entity(n)) hints_list_item(&hints_out, &count, "obstacle");
    if (link_entity(n)) hints_list_item(&hints_out, &count, "link");
    if (tilemap_entity(n)) hints_list_item(&hints_out, &count, "tilemap");
    if (children_entity(n)) hints_list_item(&hints_out, &count, "children");
    if (named_entity(n)) hints_list_item(&hints_out, &count, "named");
    if (n->referenced) hints_list_item(&hints_out, &count, "referenced");
    if (n->plain_named) hints_list_item(&hints_out, &count, "above");
    if (!reached) hints_list_item(&hints_out, &count, "off");
    else if (off) hints_list_item(&hints_out, &count, "keptOff");
    if (physics_unity_only(n) && hints_physics(n)) hints_list_item(&hints_out, &count, "unityOnly");
    puts_(&hints_out, "], \"body\": ");
    put_json(&hints_out, hints_body(e, n, true, &above));
    puts_(&hints_out, ", \"bodyAbove\": ");
    put_json(&hints_out, above.s);
    puts_(&hints_out, ", \"body2d\": ");
    put_json(&hints_out, hints_body(e, n, false, &above2d));
    puts_(&hints_out, ", \"body2dAbove\": ");
    put_json(&hints_out, above2d.s);
    puts_(&hints_out, ", \"kinds\": [");
    hints_kinds(n, &hints_out);
    puts_(&hints_out, "], \"classes\": [");
    hints_classes(n, &hints_out);
    puts_(&hints_out, "], \"notes\": [");
    count = 0;
    for (int i = 0; i < hints_note_count; i++) {
        const hint_note *h = &hints_notes[i];
        if (h->n != n || strcmp(h->guid, e->file->guid) != 0) continue;
        puts_(&hints_out, count++ ? ", {\"component\": " : "{\"component\": ");
        put_json(&hints_out, h->component);
        puts_(&hints_out, ", \"what\": ");
        put_json(&hints_out, h->what);
        puts_(&hints_out, ", \"why\": ");
        put_json(&hints_out, h->why);
        puts_(&hints_out, "}");
    }
    puts_(&hints_out, "]}");
    free(path.s);
    free(above.s);
    free(above2d.s);
}

static void hints_walk(const emitter *e, const node *n, const bool reached, bool *any)
{
    if (n->gone) return;
    hints_object(e, n, reached, false, any);
    for (int i = 0; i < n->child_count; i++) hints_walk(e, n->children[i], reached && in_match(n->children[i]), any);
}

// The record of the asset `e` has just written (write_prefab), its warnings said: each object of it the bake has
// something to say of, by its path as unity.json's nodes have it. `top`: e->root is a scene's own entity, which no
// GameObject is, and its objects are those under it; else it is the prefab's root, its entity whatever it holds.
static void hints_asset(const emitter *e, const bool top)
{
    putf(&hints_out, "%s\n    {\"guid\": ", hints_assets++ ? "," : "");
    put_json(&hints_out, e->file->guid);
    puts_(&hints_out, ", \"path\": ");
    put_json(&hints_out, untitled(e->file->local) ? "" : e->file->local);
    putf(&hints_out, ", \"scene\": %s, \"objects\": [", e->scene ? "true" : "false");
    bool any = false;
    if (top) {
        for (int i = 0; i < e->root->child_count; i++) hints_walk(e, e->root->children[i], in_match(e->root->children[i]), &any);
    } else if (!e->root->gone) {
        hints_object(e, e->root, true, true, &any);
        for (int i = 0; i < e->root->child_count; i++) hints_walk(e, e->root->children[i], in_match(e->root->children[i]), &any);
    }
    puts_(&hints_out, any ? "\n    ]}" : "]}");
    for (int i = 0; i < hints_note_count; i++) {
        free(hints_notes[i].component);
        free(hints_notes[i].what);
        free(hints_notes[i].why);
    }
    hints_note_count = 0;
}

// The whole record, and the next read's begins empty
static char *hints_take(void)
{
    text t = {0};
    putf(&t, "{\"version\": 1, \"assets\": [%s%s]}\n", hints_out.s ? hints_out.s : "", hints_assets ? "\n" : "");
    free(hints_out.s);
    hints_out = (text){0};
    hints_assets = 0;
    for (int i = 0; i < hints_note_count; i++) {
        free(hints_notes[i].component);
        free(hints_notes[i].what);
        free(hints_notes[i].why);
    }
    free(hints_notes);
    hints_notes = NULL;
    hints_note_count = hints_note_capacity = 0;
    return t.s;
}
