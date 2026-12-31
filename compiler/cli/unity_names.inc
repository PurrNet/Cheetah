// Unity's objects found by their names, in the bake. Included by unity_assets.c.
//
// Each assembly's facts list the names its simulated C# finds objects by ("names", each with the identifier its
// component is named by) and the paths it finds by ("paths": `transform.Find`'s, down from an object; `GameObject.Find`'s,
// "scene", from anywhere in a scene, or "rooted", from its top). An entity whose GameObject has such a name has the
// name's component, UnityEngine.Names.<id> (names_write), which is declared here once for every assembly
// (names_declarations). And the objects on such a path are entities, an empty one too (named_entity): for
// `GameObject.Find`'s, each object that with the objects above and under it makes the path; for `transform.Find`'s, the
// same where the object above the path's first is one whose class finds by name under its own (an identity's facts
// say `"finds": true`), or any entity where some code finds under an object that may be any entity's ("findsOfAny").
// No other object is made an entity for a name, and nothing of a name is kept for an object no code finds by it.
// Where a path is rooted, a scene's own entity, which is no object, has UnityEngine.SceneTop: the objects under it are
// at the top of the scene, which the lowering asks of the one above an object without reading a Transform, which
// would keep every Transform of the match. It has it too where some code asks an object's `transform.parent` or `root`
// (the facts' `"sceneTop": true`), which at the top of a scene are none and the object. An object in a plain GameObject
// that is no entity, with none above it, isn't at the top: it has UnityEngine.Grouped, as Unity has something above it. A
// game whose code does none of these gets nothing of this, and its bytes are what they were.

typedef struct name_found {
    char *name; // Unity's: "Muzzle", "Spawn Point"
    char *id;   // ...as the lowering writes it in a name: Muzzle, Spawn_0020Point
} name_found;

typedef struct path_found {
    char **parts;
    int count;
    bool scene, rooted; // GameObject.Find's, and from the scene's top; else transform.Find's
} path_found;

// What every assembly's facts say, sorted by the name, and the paths in the order read
static name_found *names_found;
static int names_count;
static path_found *paths_found;
static int paths_count;
static bool finds_any;
static bool asks_top; // Some path is from a scene's top, or code asks what is above an object: its own entity has UnityEngine.SceneTop

static int compare_found_names(const void *a, const void *b)
{
    return strcmp(((const name_found *)a)->name, ((const name_found *)b)->name);
}

// Before any assembly's facts are read
static void names_reset(void)
{
    for (int i = 0; i < names_count; i++) {
        free(names_found[i].name);
        free(names_found[i].id);
    }
    for (int i = 0; i < paths_count; i++) {
        for (int k = 0; k < paths_found[i].count; k++) free(paths_found[i].parts[k]);
        free(paths_found[i].parts);
    }
    free(names_found);
    free(paths_found);
    names_found = NULL;
    paths_found = NULL;
    names_count = paths_count = 0;
    finds_any = asks_top = false;
}

// One assembly's names and paths, after those of the assemblies before it: a name or a path two name is one
static void names_read(const json *facts)
{
    const json *names = json_get(facts, "names");
    for (int i = 0; names && names->kind == JSON_ARRAY && i < names->count; i++) {
        const char *name = json_str(json_get(names->items[i], "name")), *id = json_str(json_get(names->items[i], "id"));
        if (!name || !id) continue;
        const name_found key = {(char *)name, NULL};
        if (names_count && bsearch(&key, names_found, (size_t)names_count, sizeof *names_found, compare_found_names)) continue;
        names_found = realloc(names_found, sizeof *names_found * (size_t)(names_count + 1));
        if (!names_found) abort();
        names_found[names_count++] = (name_found){dup(name), dup(id)};
        qsort(names_found, (size_t)names_count, sizeof *names_found, compare_found_names);
    }
    const json *paths = json_get(facts, "paths");
    for (int i = 0; paths && paths->kind == JSON_ARRAY && i < paths->count; i++) {
        const json *parts = json_get(paths->items[i], "path"), *scene = json_get(paths->items[i], "scene"),
                   *rooted = json_get(paths->items[i], "rooted");
        if (!parts || parts->kind != JSON_ARRAY || !parts->count) continue;
        path_found found = {grab(sizeof *found.parts * (size_t)parts->count), 0, scene && scene->kind == JSON_TRUE,
                            rooted && rooted->kind == JSON_TRUE};
        for (int k = 0; k < parts->count; k++) {
            const char *part = json_str(parts->items[k]);
            if (part) found.parts[found.count++] = dup(part);
        }
        asks_top = asks_top || (found.rooted && found.count == parts->count);
        bool known = found.count != parts->count;
        for (int k = 0; k < paths_count && !known; k++) {
            const path_found *other = &paths_found[k];
            known = other->scene == found.scene && other->rooted == found.rooted && other->count == found.count;
            for (int m = 0; known && m < found.count; m++) known = strcmp(other->parts[m], found.parts[m]) == 0;
        }
        if (known) {
            for (int k = 0; k < found.count; k++) free(found.parts[k]);
            free(found.parts);
            continue;
        }
        paths_found = realloc(paths_found, sizeof *paths_found * (size_t)(paths_count + 1));
        if (!paths_found) abort();
        paths_found[paths_count++] = found;
    }
    const json *any = json_get(facts, "findsOfAny"), *top = json_get(facts, "sceneTop");
    finds_any = finds_any || (any && any->kind == JSON_TRUE);
    asks_top = asks_top || (top && top->kind == JSON_TRUE);
}

static const name_found *name_named(const char *name)
{
    if (!name || !names_count) return NULL;
    const name_found key = {(char *)name, NULL};
    return bsearch(&key, names_found, (size_t)names_count, sizeof *names_found, compare_found_names);
}

// The entity of the scene a scene's top objects are under as it is written (write_prefab), which is no GameObject
static bool scene_top(const node *n)
{
    return n && !n->parent && n->id_count == 0;
}

static bool named_entity(const node *n);

// Whether an object has a path's name: its own, or, for a prefab's own top object, the one Unity gives what
// `Instantiate` makes of it, "Gun(Clone)". (An object with nothing above it is a prefab's top one: a scene's are under
// the scene's entity as it is written, and before that only the warning of a tagged object that is no entity reads it.)
static bool named_as(const node *n, const char *name)
{
    if (strcmp(n->name, name) == 0) return true;
    const size_t length = strlen(n->name);
    return !n->parent && strncmp(n->name, name, length) == 0 && strcmp(name + length, "(Clone)") == 0;
}

// An object that `transform.Find` goes down from: one whose class finds by name under its own object, or where some
// code finds under any, an entity
static bool finder(const node *n)
{
    if (!n || scene_top(n)) return false;
    if (finds_any) return emitted_entity(n);
    if (!entity_itself(n) || !in_match(n)) return false;
    // A class's, or its base's (unity_children.inc, children_entity)
    for (int i = 0; i < n->owned_count; i++) {
        if (!n->owned[i].removed && n->owned[i].component->identity && n->owned[i].component->finds) return true;
    }
    return false;
}

// Whether an object under `n` has the path's name at `at`, and one under it the next, to the path's end
static bool path_below(const node *n, const path_found *p, const int at)
{
    if (at == p->count) return true;
    for (int i = 0; i < n->child_count; i++) {
        if (named_as(n->children[i], p->parts[at]) && path_below(n->children[i], p, at + 1)) return true;
    }
    return false;
}

// Whether `n`, named as the path's name at `at`, is on the path: the objects above it have the names before, from
// where the path starts (anywhere, the scene's top, or an object `transform.Find` goes down from), and some under it
// the names after
static bool path_holds(const node *n, const path_found *p, const int at)
{
    const node *first = n;
    for (int i = at - 1; i >= 0; i--) {
        first = first->parent;
        if (!first || scene_top(first) || !named_as(first, p->parts[i])) return false;
    }
    const node *above = first->parent;
    if (p->scene ? p->rooted && above && !scene_top(above) : !finder(above)) return false;
    return path_below(n, p, at + 1);
}

// Whether an object is on a path the code finds by: `off`, on one of `transform.Find`'s, which finds what is off too
static bool on_path(const node *n, const bool off)
{
    for (int i = 0; i < paths_count; i++) {
        if (off && paths_found[i].scene) continue;
        for (int k = 0; k < paths_found[i].count; k++) {
            if (named_as(n, paths_found[i].parts[k]) && path_holds(n, &paths_found[i], k)) return true;
        }
    }
    return false;
}

// Whether an object is an entity for that
static bool named_entity(const node *n) { return on_path(n, false); }

static bool emitted_entity(const node *n);

// Whether an object of a scene is in a GameObject that is no entity, with none above that one
static bool grouped(const emitter *e, const node *n)
{
    const node *up = n->parent;
    if (!e->scene || !up || up == e->root) return false;
    while (up && up != e->root && !emitted_entity(up)) up = up->parent;
    return !up || up == e->root;
}

// An entity's name's component, where the code finds by its object's name. A prefab's own top object is named as
// Unity names what `Instantiate` makes of it, "Name(Clone)"; a scene's own entity, which is no object, has none, and
// has UnityEngine.SceneTop where some code asks for it (and an object in a plain GameObject there UnityEngine.Grouped).
static void names_write(emitter *e, const node *n, const int depth, const bool object)
{
    if (!object) {
        if (asks_top) {
            indent(&e->out, depth);
            puts_(&e->out, "UnityEngine.SceneTop;\n");
        }
        return;
    }
    if (asks_top && grouped(e, n)) {
        indent(&e->out, depth);
        puts_(&e->out, "UnityEngine.Grouped;\n");
    }
    if (!names_count) return;
    text clone = {0};
    if (!e->scene && n == e->root) {
        puts_(&clone, n->name);
        puts_(&clone, "(Clone)");
    }
    const name_found *found = name_named(clone.s ? clone.s : n->name);
    free(clone.s);
    if (!found) return;
    indent(&e->out, depth);
    putf(&e->out, "UnityEngine.Names.%s;\n", found->id);
}

// What the build declares of the names, once for every assembly, after what is before it: each name's component, in
// the names' order; and SceneTop. `before` where the code asks for neither.
static char *names_declarations(char *before)
{
    if (!names_count && !asks_top) return before;
    text t = {0};
    puts_(&t, before ? before : "");
    if (before) puts_(&t, "\n");
    free(before);
    if (names_count) {
        puts_(&t, "// The names the game's C# finds Unity's objects by: an entity has a name's component where its object has the name\n"
                  "namespace UnityEngine.Names\n{\n");
        for (int i = 0; i < names_count; i++) putf(&t, "    component %s { }\n", names_found[i].id);
        puts_(&t, "}\n");
        if (asks_top) puts_(&t, "\n");
    }
    if (asks_top) {
        puts_(&t, "// A scene's own entity, which is no object: the objects under it are at the top of the scene, but for those in a\n"
                  "// GameObject the match has nothing of (Grouped)\n"
                  "namespace UnityEngine\n{\n    component SceneTop { }\n    [Sparse] component Grouped { }\n}\n");
    }
    return t.s;
}
