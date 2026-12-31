// The NavMeshes baked in Unity's editor, as packages/navigation's: where the game's simulated C# asks a baked NavMesh
// (`Navigation.FindPath`: the identities' facts, "navigation"), each NavMeshSurface of a scene or a prefab, and the
// NavMesh Unity's older Navigation window baked for a scene, is a Navigation.Surface of the entity it's on. Where no code
// asks, nothing here is of the match, and no scene is in it for a NavMesh alone. So it is with the agents that walk them: the
// package's PurrNavMeshAgent on an object is a Navigation.Agent of its entity where the code uses one ("navigation_agents").
// And with what's in their way: where the match walks a NavMesh, or its code turns an obstacle ("navigation_obstacles"),
// Unity's NavMeshObstacle on an object, scenery too, is a Navigation.Obstacle of its entity. And so are the links from one
// NavMesh to another (unity_links.inc).
//
// Two passes, as a MeshCollider's mesh (unity_meshes.inc): the bake lists each NavMeshData it meets in the meshes' wanted
// list (`<guid> <fileID> navmesh`), the editor exports what's missing or stale beside the meshes (<guid>_<fileID>.navmesh)
// and builds again, and the bake puts each a surface names, once, into a source of the game's (UNITY_NAVMESHES_PATH). An
// export is the triangles and the links Unity made between them, in the NavMesh's own space, with the agent type it was baked for and how large that was: what
// its areas cost, how high the agent type steps and what it's called are the project's settings
// (ProjectSettings/NavMeshAreas.asset), read here.
// The rows are the baker's, of every engine's (compiler/src/bake_navmeshes.h).
//
// Included by unity_assets.c after unity_hides.inc and unity_animators.inc, whose way of hearing the baker it uses.

#include "bake_navmeshes.h"

#define NAVMESH_SETTINGS "ProjectSettings/NavMeshAreas.asset"
#define NAVMESH_FILE "purrFile"

// An object has a NavMeshSurface for each agent type: each is a component of its own here
enum { NAVMESH_SURFACES = 16, NAVMESH_AREAS = 32 };
static const map_component navmesh_components[NAVMESH_SURFACES] = {
    {.name = (char *)"NavMeshSurface"}, {.name = (char *)"NavMeshSurface"}, {.name = (char *)"NavMeshSurface"}, {.name = (char *)"NavMeshSurface"},
    {.name = (char *)"NavMeshSurface"}, {.name = (char *)"NavMeshSurface"}, {.name = (char *)"NavMeshSurface"}, {.name = (char *)"NavMeshSurface"},
    {.name = (char *)"NavMeshSurface"}, {.name = (char *)"NavMeshSurface"}, {.name = (char *)"NavMeshSurface"}, {.name = (char *)"NavMeshSurface"},
    {.name = (char *)"NavMeshSurface"}, {.name = (char *)"NavMeshSurface"}, {.name = (char *)"NavMeshSurface"}, {.name = (char *)"NavMeshSurface"},
};

// A call of the game's that asks a baked NavMesh
typedef struct navmesh_ask {
    char *agent; // The agent type it names, "" for the project's first, NULL for one only the running game knows
    char *said;  // The call: Navigation.For("Large").FindPath
    char *file;
    int line;
} navmesh_ask;

// A NavMeshData as the editor exported it
typedef struct navmesh_export {
    char guid[33];
    int64_t id;
    char *name; // N_<guid>_<fileID>
    int state; // MESH_MISSING, MESH_UNREADABLE or MESH_READ
    bool stale;
    bool written; // A surface names it
    double position[3], rotation[4]; // Where it was baked, which is where a scene's own NavMesh is
    char *text; // What `is` was read from
    const bake_navmesh *is;
    graph_json *sizes[2]; // ...and how large who walks it is in that, which a match without obstacles or links has no use of
    bool links; // Unity made links in it
    int64_t agent; // The agent type it was baked for, by its ID
} navmesh_export;

// A prefab's surface that isn't baked: said at the end, unless something that has the prefab baked it there
typedef struct navmesh_unbaked {
    char *said, *local; // Its object, and the prefab
    char from[33];
} navmesh_unbaked;

// An agent type a PurrNavMeshAgent of the match has: "" for the project's first
typedef struct navmesh_walker {
    char *type;
    char *said, *local; // The first object with one, and its file
} navmesh_walker;

typedef struct navmesh_agent {
    int64_t id;
    char *name;
    double climb, radius, height;
} navmesh_agent;

static struct {
    project *p;
    navmesh_ask *asks;
    int ask_count, ask_capacity;
    navmesh_export *items;
    int count, capacity;
    bool settings_read;
    navmesh_agent *agents; // The project's agent types, the first the one a NavMeshAgent has unless it's changed
    int agent_count, agent_capacity;
    double costs[NAVMESH_AREAS];
    char *areas[NAVMESH_AREAS]; // ...and its areas' names
    int cost_count;
    navmesh_unbaked *unbaked;
    int unbaked_count, unbaked_capacity;
    bool ground; // The code gives objects ground it makes (Navigation.SetGround), which any agent walks
    bool obstacles, links; // The match has an obstacle, a link
    bool names; // The code asks an area's or an agent type's number
    navmesh_walker *walkers;
    int walker_count, walker_capacity;
    char (*placed)[33]; // The prefabs with a surface that something that has them baked, or that was said of there
    int placed_count, placed_capacity;
    baker baker;
} navmeshes;

// ---------------------------------------------------------------------------
// The facts

static void navmeshes_reset(void)
{
    for (int i = 0; i < navmeshes.ask_count; i++) free(navmeshes.asks[i].agent), free(navmeshes.asks[i].said), free(navmeshes.asks[i].file);
    navmeshes.ask_count = 0;
    navmeshes_asked = agents_asked = obstacles_asked = obstacles_turned = links_asked = links_turned = navmeshes.ground = navmeshes.names = false;
}

static void navmeshes_facts_read(const json *facts)
{
    const json *asks = json_get(facts, "navigation");
    for (int i = 0; asks && asks->kind == JSON_ARRAY && i < asks->count; i++) {
        const json *j = asks->items[i];
        const char *said = json_str(json_get(j, "said")), *agent = json_str(json_get(j, "agent")), *file = json_str(json_get(j, "file"));
        if (!said) continue;
        grow((void **)&navmeshes.asks, &navmeshes.ask_capacity, navmeshes.ask_count, sizeof *navmeshes.asks);
        navmeshes.asks[navmeshes.ask_count++] =
            (navmesh_ask){agent ? dup(agent) : NULL, dup(said), file ? dup(file) : NULL, json_int(json_get(j, "line"), 0)};
        navmeshes_asked = true;
    }
    const json *agents = json_get(facts, "navigation_agents"), *ground = json_get(facts, "navigation_ground");
    const json *turned = json_get(facts, "navigation_obstacles"), *linked = json_get(facts, "navigation_links");
    if (agents && agents->kind == JSON_TRUE) navmeshes_asked = agents_asked = true;
    if (turned && turned->kind == JSON_TRUE) obstacles_turned = true;
    if (linked && linked->kind == JSON_TRUE) links_turned = true;
    const json *names = json_get(facts, "navigation_names");
    if (names && names->kind == JSON_TRUE) navmeshes.names = true;
    if (navmeshes_asked || obstacles_turned) obstacles_asked = true;
    if (navmeshes_asked || links_turned) links_asked = true;
    if (ground && ground->kind == JSON_ARRAY && ground->count) navmeshes.ground = true; // Whose code does, which its scenes and prefabs may all have
}

// ---------------------------------------------------------------------------
// The project's settings and the exports

static void links_begin(void); // (unity_links.inc)

static void navmeshes_begin(project *p)
{
    navmeshes.p = p;
    for (int i = 0; i < navmeshes.count; i++) free(navmeshes.items[i].name), free(navmeshes.items[i].text);
    navmeshes.count = 0;
    for (int i = 0; i < navmeshes.agent_count; i++) free(navmeshes.agents[i].name);
    navmeshes.agent_count = 0;
    for (int i = 0; i < navmeshes.unbaked_count; i++) free(navmeshes.unbaked[i].said), free(navmeshes.unbaked[i].local);
    navmeshes.unbaked_count = 0;
    for (int i = 0; i < navmeshes.walker_count; i++) free(navmeshes.walkers[i].type), free(navmeshes.walkers[i].said), free(navmeshes.walkers[i].local);
    navmeshes.walker_count = 0;
    navmeshes.placed_count = 0;
    for (int i = 0; i < navmeshes.cost_count; i++) free(navmeshes.areas[i]);
    navmeshes.cost_count = 0;
    navmeshes.settings_read = false;
    navmeshes.obstacles = navmeshes.links = false;
    links_begin();
    navmeshes.baker = (baker){.path = "", .host = DIAG_HOST_UNITY};
}

// What each area costs, and the agent types: their names, how high each steps, and which is first
static void navmeshes_settings(void)
{
    if (navmeshes.settings_read) return;
    navmeshes.settings_read = true;
    text path = {0};
    put(&path, navmeshes.p->assets, navmeshes.p->project_length);
    puts_(&path, NAVMESH_SETTINGS);
    char *body = disk_read(path.s, NULL);
    free(path.s);
    yaml_file f;
    if (body && yaml_read(body, &f)) {
        for (int d = 0; d < f.count; d++) {
            const yaml_node *areas = yaml_get(f.documents[d].body, "areas"), *all = yaml_get(f.documents[d].body, "m_Settings");
            const yaml_node *names = yaml_get(f.documents[d].body, "m_SettingNames");
            for (int i = 0; areas && areas->kind == YAML_SEQ && i < areas->count && i < NAVMESH_AREAS; i++) {
                if (i < navmeshes.cost_count) free(navmeshes.areas[i]);
                navmeshes.costs[i] = yaml_number(areas->items[i], "cost", 1);
                navmeshes.areas[i] = dup(yaml_text(areas->items[i], "name", ""));
                navmeshes.cost_count = i + 1;
            }
            for (int i = 0; all && all->kind == YAML_SEQ && i < all->count; i++) {
                const char *id = yaml_text(all->items[i], "agentTypeID", "0");
                const char *name = names && names->kind == YAML_SEQ && i < names->count && names->items[i]->text ? names->items[i]->text : "";
                grow((void **)&navmeshes.agents, &navmeshes.agent_capacity, navmeshes.agent_count, sizeof *navmeshes.agents);
                navmeshes.agents[navmeshes.agent_count++] = (navmesh_agent){strtoll(id, NULL, 10), dup(name), yaml_number(all->items[i], "agentClimb", 0.4),
                                                                            yaml_number(all->items[i], "agentRadius", 0.5), yaml_number(all->items[i], "agentHeight", 2)};
            }
        }
        yaml_free(&f);
    }
    free(body);
    // A project that never opened the Navigation window has no such file, and Unity's own one agent type
    if (!navmeshes.agent_count) {
        grow((void **)&navmeshes.agents, &navmeshes.agent_capacity, 0, sizeof *navmeshes.agents);
        navmeshes.agents[navmeshes.agent_count++] = (navmesh_agent){0, dup("Humanoid"), 0.75, 0.5, 2};
    }
}

static bool navmesh_numbers(const graph_json *is, const char *key, double *out, const int count)
{
    const graph_json *list = graph_json_get(is, key);
    if (!list || list->kind != GJ_ARRAY || list->count != count) return false;
    for (int i = 0; i < count; i++) {
        if (list->items[i]->kind != GJ_NUMBER) return false;
        out[i] = list->items[i]->number;
    }
    return true;
}

// The export's triangles with what the project's settings say of them, as the baker reads a NavMesh
static void navmesh_take_in(navmesh_export *x, const char *path, const char *body)
{
    static const char head[] = "{ \"purrnavmesh\": 1,";
    if (strncmp(body, head, sizeof head - 1) != 0) return;
    const graph_json *whole = anim_json(path, body);
    const graph_json *agent = whole ? graph_json_get(whole, "agentTypeID") : NULL;
    const char *rest = strstr(body, "\"vertices\"");
    if (!agent || agent->kind != GJ_NUMBER || !rest || !navmesh_numbers(whole, "position", x->position, 3) || !navmesh_numbers(whole, "rotation", x->rotation, 4))
        return;
    navmeshes_settings();
    const navmesh_agent *of = NULL;
    for (int i = 0; i < navmeshes.agent_count && !of; i++) {
        if (navmeshes.agents[i].id == (int64_t)agent->number) of = &navmeshes.agents[i];
    }
    text t = {0};
    puts_(&t, "{ \"name\": ");
    put_json(&t, x->name);
    puts_(&t, ", \"agent\": ");
    put_json(&t, of ? of->name : ""); // (an agent type taken off the project's list since is asked by no name)
    putf(&t, ", \"first\": %s, \"step\": ", of == navmeshes.agents ? "true" : "false");
    number(&t, of ? of->climb : 0.4);
    const char *const sizes[2] = {"radius", "height"};
    for (int i = 0; i < 2; i++) { // (as it was baked, or as an older export has none, as the project's agent type is now)
        const graph_json *baked = graph_json_get(whole, sizes[i]);
        putf(&t, ", \"%s\": ", sizes[i]);
        number(&t, baked && baked->kind == GJ_NUMBER && baked->number > 0 ? baked->number : i ? of ? of->height : 2 : of ? of->radius : 0.5);
    }
    puts_(&t, ", \"costs\": [");
    for (int i = 0; i < navmeshes.cost_count; i++) {
        if (i) puts_(&t, ", ");
        number(&t, navmeshes.costs[i] > 0.001 ? navmeshes.costs[i] : 1);
    }
    puts_(&t, "],\n");
    puts_(&t, rest);
    x->agent = (int64_t)agent->number;
    x->text = t.s;
    const graph_json *is = anim_json(path, x->text);
    x->is = is ? bake_navmesh_read(&navmeshes.baker, is) : NULL;
    for (int i = 0; i < 2; i++) x->sizes[i] = is ? (graph_json *)graph_json_get(is, sizes[i]) : NULL;
    const graph_json *links = is ? graph_json_get(is, "links") : NULL;
    x->links = links && links->kind == GJ_ARRAY && links->count > 0;
}

static navmesh_export *navmesh_export_of(const char *guid, const int64_t id)
{
    for (int i = 0; i < navmeshes.count; i++) {
        if (navmeshes.items[i].id == id && strcmp(navmeshes.items[i].guid, guid) == 0) return &navmeshes.items[i];
    }
    grow((void **)&navmeshes.items, &navmeshes.capacity, navmeshes.count, sizeof *navmeshes.items);
    navmesh_export *x = &navmeshes.items[navmeshes.count++];
    *x = (navmesh_export){.id = id, .state = MESH_MISSING};
    snprintf(x->guid, sizeof x->guid, "%s", guid);
    text name = {0};
    putf(&name, "N_%s_", guid);
    animator_id(&name, id);
    x->name = name.s;
    char *path = mesh_path(guid, id, ".navmesh");
    char *body = disk_read(path, NULL);
    if (body) {
        anim_listen();
        navmesh_take_in(x, path, body);
        diag_set_sink(NULL, NULL);
        x->state = x->is ? MESH_READ : MESH_UNREADABLE;
        const asset *data = asset_of_kind(navmeshes.p, guid, META_DATA);
        if (data) x->stale = disk_mtime(data->path) > disk_mtime(path);
    }
    free(body);
    free(path);
    return x;
}

// ---------------------------------------------------------------------------
// Reading NavMeshSurface

static int navmesh_place(const map_component *c)
{
    return c >= navmesh_components && c < navmesh_components + NAVMESH_SURFACES ? (int)(c - navmesh_components) : -1;
}

// The file's NavMeshSurfaces, each into a slot of its object's: its NavMeshData and whether it's on, by property path, as a
// prefab instance's changes name them (a prefab placed in a scene and baked there has the scene's NavMeshData)
static void navmesh_read(struct expansion *x)
{
    if (!navmeshes_asked) return;
    const yaml_file *f = x->f;
    for (int i = 0; i < f->count; i++) {
        const yaml_document *d = &f->documents[i];
        if (d->stripped || d->class_id != UNITY_MONO_BEHAVIOUR) continue;
        char guid[33];
        yaml_reference(yaml_get(d->body, "m_Script"), guid);
        if (strcmp(guid, NAVMESH_SURFACE_GUID) != 0) continue;
        char unused[33];
        node *n = node_of(x, yaml_reference(yaml_get(d->body, "m_GameObject"), unused));
        if (!n) continue;
        int place = 0;
        for (int k = 0; k < n->owned_count; k++) {
            if (navmesh_place(n->owned[k].component) >= place) place = navmesh_place(n->owned[k].component) + 1;
        }
        if (place == NAVMESH_SURFACES) {
            say_error_at(x->file->local, 0, 0, "%s has more than %d NavMeshSurfaces. Put some of them on another object", n->name, NAVMESH_SURFACES);
            x->p->failed = true;
            continue;
        }
        const int slot = owned_slot(n, &navmesh_components[place]); // (which may move the object's slots)
        owned *o = &n->owned[slot];
        o->removed = false;
        static const char *const keys[] = {"m_Enabled", "m_NavMeshData"};
        for (size_t k = 0; k < sizeof keys / sizeof keys[0]; k++) flatten(o, keys[k], yaml_get(d->body, keys[k]));
        set_flat(o, NAVMESH_FILE, x->file->guid);
        add_id_indexed(x, n, x->file->guid, d->file_id, 3, &navmesh_components[place]);
    }
}

// ---------------------------------------------------------------------------
// Writing

// What's said of a NavMesh that's left out, or is older than what it was exported from
static void navmesh_unsaid(const emitter *e, const node *n, const navmesh_export *x)
{
    char *object = n ? object_said(e, n) : dup("the scene");
    text named = {0};
    const asset *data = asset_of_kind(navmeshes.p, x->guid, META_DATA);
    if (data) puts_(&named, data->local);
    else putf(&named, "%s, which isn't in the project's Assets", x->guid);
    if (x->state == MESH_READ) {
        if (!x->is->triangles)
            say_warning_at(e->file->local, 0, 0, "%s has a NavMesh (%s) with nowhere to walk, so simulated code finds no path on it. "
                           "Bake it over ground its agent type fits on, or disable its NavMeshSurface", object, named.s);
        else if (x->stale)
            say_warning_at(e->file->local, 0, 0, "%s has a NavMesh (%s) that was baked again since the editor exported it, so simulated code "
                           "walks the old one. Build in the editor to update it", object, named.s);
    } else if (meshes.required) {
        say_error_at(e->file->local, 0, 0,
                     "%s has a NavMesh (%s) %s. Build the game in the editor, then build the player again (on a build server, first "
                     "run the editor with -executeMethod PurrNet.Cheetah.Editor.PurrBuild.Batch)", object, named.s,
                     x->state == MESH_MISSING ? "the editor hasn't exported" : "purr can't read as the editor exported it");
        navmeshes.p->failed = true;
    } else {
        say_warning_at(e->file->local, 0, 0,
                       "%s has a NavMesh (%s) %s, so it's left out of this build. The editor will export it and rebuild. If you use "
                       "purr alone, build in the editor first", object, named.s,
                       x->state == MESH_MISSING ? "the editor hasn't exported yet" : "purr can't read as the editor exported it");
    }
    free(object);
    free(named.s);
}

static void navmesh_put(text *t, const navmesh_export *x, const double position[3], const double rotation[4])
{
    puts_(t, t->n ? ", " : "");
    putf(t, "Navigation.Surface { baked = Navigation.Baked.%s", x->name);
    if (position[0] != 0 || position[1] != 0 || position[2] != 0) {
        puts_(t, ", position = float3(");
        for (int a = 0; a < 3; a++) {
            if (a) puts_(t, ", ");
            number(t, position[a]);
        }
        puts_(t, ")");
    }
    if (fabs(rotation[0]) > 1e-9 || fabs(rotation[1]) > 1e-9 || fabs(rotation[2]) > 1e-9) {
        puts_(t, ", rotation = quaternion(");
        for (int a = 0; a < 4; a++) {
            if (a) puts_(t, ", ");
            number(t, rotation[a]);
        }
        puts_(t, ")");
    }
    puts_(t, " }");
}

static trs placement_under(const node *entity_parent, node *n);
static void links_ground(const emitter *e, const node *n, const navmesh_export *x); // A NavMesh of the file's, for its links (unity_links.inc)
static bool links_write(emitter *e, node *n, int depth);

// The surfaces on `n` and on what is under it that's no entity, each where it is under `entity`
static void navmesh_collect(emitter *e, const node *entity, node *n, text *all)
{
    for (int i = 0; i < n->owned_count; i++) {
        const owned *o = &n->owned[i];
        if (o->removed || navmesh_place(o->component) < 0 || physics_number(o, "m_Enabled", 1) == 0) continue;
        const char *id = get_flat(o, "m_NavMeshData.fileID"), *guid = get_flat(o, "m_NavMeshData.guid"), *from = get_flat(o, NAVMESH_FILE);
        const bool here = from && strcmp(from, e->file->guid) == 0, baked = id && strtoll(id, NULL, 10) != 0;
        if (from && !here && (baked || e->scene)) {
            grow((void **)&navmeshes.placed, &navmeshes.placed_capacity, navmeshes.placed_count, sizeof *navmeshes.placed);
            snprintf(navmeshes.placed[navmeshes.placed_count++], sizeof *navmeshes.placed, "%s", from);
        }
        if (!baked) {
            char *object = object_said(e, n);
            if (e->scene) {
                say_warning_at(e->file->local, 0, 0, "%s has a NavMeshSurface that isn't baked, so simulated code finds no path on it. "
                               "Press Bake on it in the editor and save, or disable it", object);
                free(object);
            } else if (here) {
                grow((void **)&navmeshes.unbaked, &navmeshes.unbaked_capacity, navmeshes.unbaked_count, sizeof *navmeshes.unbaked);
                navmesh_unbaked *u = &navmeshes.unbaked[navmeshes.unbaked_count++];
                *u = (navmesh_unbaked){.said = object, .local = dup(e->file->local)};
                snprintf(u->from, sizeof u->from, "%s", from);
            } else {
                free(object);
            }
            continue;
        }
        if (!animator_guid(guid)) {
            char *object = object_said(e, n);
            say_error_at(e->file->local, 0, 0, "%s has a NavMeshSurface whose NavMesh is saved inside the scene or prefab, where the "
                         "editor can't export it. Press Clear and then Bake on it, which saves the NavMesh as its own asset", object);
            free(object);
            navmeshes.p->failed = true;
            continue;
        }
        navmesh_export *x = navmesh_export_of(guid, strtoll(id, NULL, 10));
        if (here || e->scene) navmesh_unsaid(e, n, x);
        if (x->state != MESH_READ) continue;
        x->written = true;
        const trs at = n == entity ? (trs){{0, 0, 0}, {0, 0, 0, 1}, {1, 1, 1}} : placement_under(entity, n);
        navmesh_put(all, x, at.pos, at.rot);
        links_ground(e, n, x);
    }
    for (int i = 0; i < n->child_count; i++) {
        node *c = n->children[i];
        // (one the match only has the place of holds none itself: unity_plain.inc)
        if (in_match(c) && c->active && (!emitted_entity(c) || plain_unnamed(c))) navmesh_collect(e, entity, c, all);
    }
}

// The NavMesh Unity's Navigation window baked for a scene, which the scene's settings name
static void navmesh_scene(emitter *e, text *all)
{
    if (!e->scene) return;
    const yaml_file *f = yaml_of(e->p, asset_lookup(e->p, e->file->guid));
    for (int i = 0; f && i < f->count; i++) {
        if (f->documents[i].class_id != UNITY_NAVMESH_SETTINGS) continue;
        char guid[33];
        const int64_t id = yaml_reference(yaml_get(f->documents[i].body, "m_NavMeshData"), guid);
        if (id == 0 || !animator_guid(guid)) return;
        navmesh_export *x = navmesh_export_of(guid, id);
        navmesh_unsaid(e, NULL, x);
        if (x->state != MESH_READ) return;
        x->written = true;
        navmesh_put(all, x, x->position, x->rotation);
        links_ground(e, NULL, x);
        return;
    }
}

// The package's Avoidance, as Unity numbers its ObstacleAvoidanceType
static const char *const agent_avoidances[] = {"None", "Low", "Medium", "Good", "High"};

// A PurrNavMeshAgent's settings: the name each is saved under (Unity's NavMeshAgent's), the package's, and what both start as
static const struct {
    const char *key, *field;
    double starts;
    enum { AGENT_NUMBER, AGENT_FLAG, AGENT_AVOIDANCE } is;
} agent_fields[] = {
    {"m_Speed", "speed", 3.5, AGENT_NUMBER},
    {"m_AngularSpeed", "angularSpeed", 120, AGENT_NUMBER},
    {"m_Acceleration", "acceleration", 8, AGENT_NUMBER},
    {"m_StoppingDistance", "stoppingDistance", 0, AGENT_NUMBER},
    {"m_AutoBraking", "autoBraking", 1, AGENT_FLAG},
    {"m_BaseOffset", "baseOffset", 0, AGENT_NUMBER},
    {"m_Radius", "radius", 0.5, AGENT_NUMBER},
    {"m_Height", "height", 2, AGENT_NUMBER},
    {"m_ObstacleAvoidanceType", "avoidance", 4, AGENT_AVOIDANCE},
    {"m_AvoidancePriority", "priority", 50, AGENT_NUMBER}, // (Unity's own saves it as `avoidancePriority`)
    {"m_UpdatePosition", "updatePosition", 1, AGENT_FLAG},
    {"m_UpdateRotation", "updateRotation", 1, AGENT_FLAG},
    {"m_AutoTraverseOffMeshLink", "crossesLinks", 1, AGENT_FLAG},
    {"m_Enabled", "enabled", 1, AGENT_FLAG},
};

static void agent_read(owned *o, const yaml_node *body, const char *file)
{
    set_flat(o, PHYSICS_FROM, file);
    flatten(o, "m_AutoRepath", yaml_get(body, "m_AutoRepath"));
    flatten(o, "m_AgentTypeID", yaml_get(body, "m_AgentTypeID"));
    flatten(o, "m_WalkableMask", yaml_get(body, "m_WalkableMask"));
    for (size_t i = 0; i < sizeof agent_fields / sizeof agent_fields[0]; i++) flatten(o, agent_fields[i].key, yaml_get(body, agent_fields[i].key));
}

// What moves the object of an agent that moves it too: the fault, and what to do
static bool agent_fought(const node *n, const owned *o, const char **by, const char **fix)
{
    if (physics_number(o, "m_Enabled", 1) == 0 || physics_number(o, "m_UpdatePosition", 1) == 0) return false;
    const owned *rb = physics_entity(n) ? physics_owned(n, PHYSICS_RIGIDBODY) : NULL;
    if (rb && physics_number(rb, "m_IsKinematic", 0) == 0) {
        *by = "a PurrRigidbody that isn't kinematic";
        *fix = "Turn on Is Kinematic on the PurrRigidbody";
        return true;
    }
    if (physics2d_has_body(n)) {
        *by = "a PurrRigidbody2D";
        *fix = "Remove the PurrRigidbody2D";
        return true;
    }
    return false;
}

// Areas by their bits. (Area 31 alone is a number past an int's as it's written)
static void navmesh_put_mask(text *t, const int areas)
{
    char said[16];
    snprintf(said, sizeof said, "%d", areas);
    puts_(t, integer_said(said));
}

// An object's PurrNavMeshAgent as the package's Agent: what isn't what that starts as. Its agent type by its name, as the
// Navigation window has it
static bool agent_write(emitter *e, const node *n, const int depth)
{
    const owned *o = purr_extra_owned(n, &agent_component);
    if (!o || has_component(n, AGENT_NEED)) return false;
    const bool here = physics_said_here(e, o);
    if (!agents_asked) {
        if (here) physics_warn(e, n, "a PurrNavMeshAgent", "and no simulated code sends one anywhere, so it stays where it is. Call "
                                     "SetDestination on it in a [Simulate] method of a simulated class");
        return false;
    }
    navmeshes_settings();
    const char *id = get_flat(o, "m_AgentTypeID"), *mask = get_flat(o, "m_WalkableMask");
    const navmesh_agent *of = NULL;
    for (int i = 0; i < navmeshes.agent_count && !of; i++) {
        if (navmeshes.agents[i].id == (id ? strtoll(id, NULL, 10) : 0)) of = &navmeshes.agents[i];
    }
    char *object = object_said(e, n);
    const char *by, *fix;
    if (here && !of) {
        say_error_at(e->file->local, 0, 0, "%s has a PurrNavMeshAgent whose agent type isn't in the Navigation window any more, so no "
                     "NavMesh is for it. Pick another Agent Type in its Inspector", object);
        navmeshes.p->failed = true;
    }
    if (here && agent_fought(n, o, &by, &fix)) { // (one a scene's own changes to a prefab make is said as the match runs)
        say_error_at(e->file->local, 0, 0, "%s has a PurrNavMeshAgent and %s, and both would move it. %s, or turn off Update Position on "
                     "the PurrNavMeshAgent and move the object to its `nextPosition` in a [Simulate] method", object, by, fix);
        navmeshes.p->failed = true;
    }
    const char *type = !of || of == navmeshes.agents ? "" : of->name;
    if (physics_number(o, "m_Enabled", 1) != 0) {
        int k = 0;
        while (k < navmeshes.walker_count && strcmp(navmeshes.walkers[k].type, type) != 0) k++;
        if (k == navmeshes.walker_count) {
            grow((void **)&navmeshes.walkers, &navmeshes.walker_capacity, navmeshes.walker_count, sizeof *navmeshes.walkers);
            navmeshes.walkers[navmeshes.walker_count++] = (navmesh_walker){dup(type), dup(object), dup(e->file->local)};
        }
    }
    free(object);
    text values = {0};
    puts_(&values, "");
    // (Unity's own saves the mask as a number without a sign, and the package's its bits as an int)
    const int areas = mask ? (int)(uint32_t)strtoll(mask, NULL, 10) : -1;
    const bool repaths = physics_number(o, "m_AutoRepath", 1) != 0;
    if (type[0] || areas != -1 || !repaths) {
        puts_(&values, "way = Navigation.Walker { ");
        if (type[0]) {
            puts_(&values, "type = ");
            put_json(&values, type);
        }
        if (areas != -1) {
            puts_(&values, type[0] ? ", mask = " : "mask = ");
            navmesh_put_mask(&values, areas);
        }
        if (!repaths) putf(&values, "%srepaths = false", type[0] || areas != -1 ? ", " : "");
        puts_(&values, " }");
    }
    for (size_t i = 0; i < sizeof agent_fields / sizeof agent_fields[0]; i++) {
        const double v = physics_number(o, agent_fields[i].key, agent_fields[i].starts);
        if (v == agent_fields[i].starts) continue;
        if (agent_fields[i].is == AGENT_FLAG) putf(&values, "%s%s = %s", values.n ? ", " : "", agent_fields[i].field, v != 0 ? "true" : "false");
        else if (agent_fields[i].is == AGENT_AVOIDANCE) putf(&values, "%s%s = Navigation.Avoidance.%s", values.n ? ", " : "", agent_fields[i].field, agent_avoidances[v > 0 && v < 5 ? (int)v : 0]);
        else physics_put(&values, agent_fields[i].field, v);
    }
    indent(&e->out, depth);
    if (values.n) putf(&e->out, "Navigation.Agent { %s };\n", values.s);
    else puts_(&e->out, "Navigation.Agent;\n");
    free(values.s);
    return true;
}

// ---------------------------------------------------------------------------
// What's in their way: Unity's NavMeshObstacle

static void obstacle_read(owned *o, const yaml_node *body, const char *file)
{
    static const char *const keys[] = {"m_Enabled", "m_Shape", "m_Extents", "m_Center", "m_Carve", "m_CarveOnlyStationary", "m_MoveThreshold", "m_TimeToStationary"};
    set_flat(o, PHYSICS_FROM, file);
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) flatten(o, keys[i], yaml_get(body, keys[i]));
}

// The object's NavMeshObstacle: NULL for none, and for one that's off that no code turns on
static const owned *obstacle_owned(const node *n)
{
    const owned *o = obstacles_asked ? purr_extra_owned(n, &obstacle_component) : NULL;
    return o && (obstacles_turned || physics_number(o, "m_Enabled", 1) != 0) ? o : NULL;
}

// The object whose Rigidbody of Unity's own moves `n`, on each machine by itself: NULL for none, and for one the match places
static const node *navigation_adrift(const node *n)
{
    if (!physics_components[0].name) return NULL;
    for (const node *at = n; at; at = at->parent) {
        const owned *body = physics_unitys_own(at);
        if (body && !(strcmp(physics_unitys_type(at), "Rigidbody2D") == 0 ? physics_number(body, "m_BodyType", 0) != 0 : physics_number(body, "m_IsKinematic", 0) != 0))
            return entity_besides(at) ? NULL : at;
    }
    return NULL;
}

static bool obstacle_entity(const node *n) { return obstacle_owned(n) && !navigation_adrift(n); }

// Whether the object's agent and its obstacle are both on, and that carves: the agent would stand in a hole of its own. (One that
// has no hole is in everyone's way but its own agent's)
static bool obstacle_blocks(const node *n)
{
    const owned *o = obstacle_owned(n), *agent = agents_asked ? purr_extra_owned(n, &agent_component) : NULL;
    return o && agent && physics_number(o, "m_Enabled", 1) != 0 && physics_number(o, "m_Carve", 0) != 0 && physics_number(agent, "m_Enabled", 1) != 0;
}

static void obstacle_point(text *values, const char *field, const double p[3])
{
    putf(values, "%s%s = float3(", values->n ? ", " : "", field);
    for (int a = 0; a < 3; a++) {
        if (a) puts_(values, ", ");
        number(values, p[a]);
    }
    puts_(values, ")");
}

// An object's NavMeshObstacle as the package's Obstacle: what isn't what that starts as. Unity keeps one size for every
// shape, half of it, which is each of the package's
static bool obstacle_write(emitter *e, const node *n, const int depth)
{
    const owned *o = obstacle_entity(n) && !has_component(n, OBSTACLE_NEED) ? obstacle_owned(n) : NULL;
    if (!o) return false;
    if (obstacle_blocks(n) && !n->blocked) {
        char *object = object_said(e, n);
        say_error_at(e->file->local, 0, 0, "%s has a PurrNavMeshAgent and a carving NavMeshObstacle that are both on, so the agent would cut away the ground it stands on. "
                     "Turn one of them off in the Inspector, and turn it on in simulated code once the other is off, or turn off Carve", object);
        free(object);
        navmeshes.p->failed = true;
    }
    navmeshes.obstacles = true;
    static const char *const axes[] = {"x", "y", "z"};
    double size[3], center[3];
    for (int a = 0; a < 3; a++) {
        char path[32];
        snprintf(path, sizeof path, "m_Extents.%s", axes[a]);
        size[a] = physics_number(o, path, 0.5) * 2;
        snprintf(path, sizeof path, "m_Center.%s", axes[a]);
        center[a] = physics_number(o, path, 0);
    }
    text values = {0};
    puts_(&values, "");
    if (physics_number(o, "m_Enabled", 1) == 0) puts_(&values, "enabled = false");
    if (physics_number(o, "m_Shape", 1) == 0) putf(&values, "%sshape = Navigation.ObstacleShape.Round", values.n ? ", " : "");
    if (center[0] != 0 || center[1] != 0 || center[2] != 0) obstacle_point(&values, "center", center);
    if (size[0] != 1 || size[1] != 1 || size[2] != 1) obstacle_point(&values, "size", size);
    if (size[0] != 1) physics_put(&values, "radius", size[0] / 2);
    if (size[1] != 1) physics_put(&values, "height", size[1]);
    if (physics_number(o, "m_Carve", 0) != 0) putf(&values, "%scarves = true", values.n ? ", " : "");
    if (physics_number(o, "m_CarveOnlyStationary", 1) == 0) putf(&values, "%sonlyStationary = false", values.n ? ", " : "");
    const double moves = physics_number(o, "m_MoveThreshold", 0.1), stands = physics_number(o, "m_TimeToStationary", 0.5);
    if (moves != 0.1) physics_put(&values, "moveThreshold", moves);
    if (stands != 0.5) physics_put(&values, "timeToStationary", stands);
    indent(&e->out, depth);
    if (values.n) putf(&e->out, "Navigation.Obstacle { %s };\n", values.s);
    else puts_(&e->out, "Navigation.Obstacle;\n");
    free(values.s);
    return true;
}

static const owned *link_first(const node *n); // The object's first link: NULL for none (unity_links.inc)

// Each obstacle and link that Unity's own physics moves, which isn't in the match, but on what UnityOnlyPhysics keeps Unity's
static void obstacles_said(const emitter *e, const node *n)
{
    if ((!obstacles_asked && !links_asked) || !n->active || (physics_components[0].name && physics_owned(n, PHYSICS_UNITY_ONLY))) return;
    const owned *const both[] = {obstacle_owned(n), link_first(n)};
    const node *by = both[0] || both[1] ? navigation_adrift(n) : NULL;
    for (int i = 0; by && !entity_besides(n) && i < 2; i++) {
        if (!both[i] || !physics_said_here(e, both[i])) continue;
        const char *unitys = physics_unitys_type(by);
        char why[480];
        snprintf(why, sizeof why, "which each machine moves by itself, so simulated agents %s. Convert it to a Purr%s (right-click the "
                                  "object > PurrNet Cheetah > Make Bodies Simulated), or add UnityOnlyPhysics to keep Unity's physics",
                 i ? "don't cross it" : "walk through it", unitys);
        char what[96];
        snprintf(what, sizeof what, "a%s %s on a %s of Unity's own", both[i]->component->name[0] == 'O' ? "n" : "", both[i]->component->name, unitys);
        physics_warn(e, n, what, why);
    }
    for (int i = 0; i < n->child_count; i++) obstacles_said(e, n->children[i]);
}

// The entity's surfaces: its object's, those of what is under it that's no entity, and for a scene's own entity
// (`whole`) the scene's. And its agent, its obstacle and its links
static void navmesh_write(emitter *e, node *n, const int depth, const bool whole)
{
    const bool walks = agent_write(e, n, depth), blocks = obstacle_write(e, n, depth), links = links_write(e, n, depth);
    if (!navmeshes_asked) {
        if (blocks || links) active_body(e, n, depth, "Navigation");
        return;
    }
    text all = {0};
    if (whole) navmesh_scene(e, &all);
    navmesh_collect(e, n, n, &all);
    if (all.n) {
        indent(&e->out, depth);
        putf(&e->out, "Navigation.Surfaces { all = [%s] };\n", all.s);
    }
    if (all.n || walks || blocks || links) active_body(e, n, depth, "Navigation");
    free(all.s);
}

// ---------------------------------------------------------------------------
// The end of a bake

static void navmeshes_unbaked(void)
{
    for (int i = 0; i < navmeshes.unbaked_count; i++) {
        const navmesh_unbaked *u = &navmeshes.unbaked[i];
        bool placed = false;
        for (int k = 0; k < navmeshes.placed_count && !placed; k++) placed = strcmp(navmeshes.placed[k], u->from) == 0;
        if (placed) continue;
        say_warning_at(u->local, 0, 0, "%s has a NavMeshSurface that isn't baked, so simulated code finds no path on it where the match "
                       "spawns the prefab. Open the prefab, press Bake on it and save, or disable it", u->said);
    }
}

// The NavMeshes the written surfaces name, each once: NULL for none. And each the bake met, for the editor to export
// (`wanted`, the meshes' list), and each of the code's calls no NavMesh of the match is for, said at its line.
static void links_lost(void); // The links that join no NavMesh (unity_links.inc)

static char *navmeshes_take(char **wanted)
{
    if (!navmeshes_asked) return NULL;
    navmeshes_unbaked();
    text t = {0};
    puts_(&t, *wanted ? *wanted : "");
    bool missing = false;
    baker *b = &navmeshes.baker;
    VEC(str) agents = {0};
    bool sized = navmeshes.obstacles || obstacles_turned || navmeshes.links || links_turned;
    for (int i = 0; i < navmeshes.count; i++) sized |= navmeshes.items[i].written && navmeshes.items[i].links;
    for (int i = 0; i < navmeshes.count; i++) {
        const navmesh_export *x = &navmeshes.items[i];
        putf(&t, "%s %lld navmesh\n", x->guid, (long long)x->id);
        missing = missing || x->state != MESH_READ;
        if (!x->written) continue;
        for (int k = 0; k < 2 && !sized; k++) {
            if (x->sizes[k]) x->sizes[k]->number = 0; // (0 is none)
        }
        anim_listen();
        bake_navmesh_write(b, x->is);
        diag_set_sink(NULL, NULL);
        vec_push(agents, x->is->agent);
        if (x->is->first) vec_push(agents, str_from(""));
    }
    if (!missing && !navmeshes.ground) links_lost();
    free(*wanted);
    *wanted = t.s;
    // While one is still to be exported, which agent type it's for isn't known. Ground the code makes is any's
    for (int i = 0; i < navmeshes.ask_count && !missing && !navmeshes.ground; i++) {
        const navmesh_ask *a = &navmeshes.asks[i];
        sb problem = {0}, fix = {0};
        if (!a->agent && agents.count) continue;
        if (!bake_navmesh_lacks(DIAG_HOST_UNITY, agents.items, agents.count, str_from(a->agent ? a->agent : ""), false, &problem, &fix)) continue;
        say_error_at(a->file ? a->file : UNITY_NAVMESHES_PATH, a->line, 0, "%s %s. %s", a->said, problem.data, fix.data);
        navmeshes.p->failed = true;
    }
    // ...and each agent type none of the match's agents of which has anything to walk
    for (int i = 0; i < navmeshes.walker_count && !missing && !navmeshes.ground; i++) {
        const navmesh_walker *w = &navmeshes.walkers[i];
        sb problem = {0}, fix = {0};
        if (!bake_navmesh_lacks(DIAG_HOST_UNITY, agents.items, agents.count, str_from(w->type), true, &problem, &fix)) continue;
        say_error_at(w->local, 0, 0, "%s has a PurrNavMeshAgent that %s. %s", w->said, problem.data, fix.data);
        navmeshes.p->failed = true;
    }
    if (!b->out.len) return NULL;
    text out = {0};
    puts_(&out, "// The NavMeshes of the project's scenes and prefabs, as the editor exported them\n");
    puts_(&out, b->out.data);
    return out.s;
}

// What the code asks of the project's Navigation window by a number or a name (`link.agentTypeID`, `NavMesh.GetAreaFromName`), after
// `before` (malloc'd, or NULL; taken). An agent type is its name in the match, the first's being none; one the project hasn't is
// its number, which no ground is for
static char *navmesh_names_declarations(project *p, char *before)
{
    static const char *const builtin[] = {"Walkable", "Not Walkable", "Jump"}; // (a project that never opened the window has no more)
    if (!navmeshes.names) return before;
    navmeshes.p = p;
    navmeshes_settings();
    text t = {0};
    puts_(&t, before ? before : "");
    if (before) puts_(&t, "\n");
    free(before);
    puts_(&t, "// The project's agent types and areas, by their numbers and their names in the Navigation window\n"
              "namespace UnityEngine.NavMeshNames\n{\n    string AgentType(int id)\n    {\n");
    for (int i = 0; i < navmeshes.agent_count; i++) {
        putf(&t, "        if (id == %lld) return ", (long long)navmeshes.agents[i].id);
        put_json(&t, i ? navmeshes.agents[i].name : "");
        puts_(&t, ";\n");
    }
    puts_(&t, "        return $\"{id}\";\n    }\n\n    int AgentTypeID(string name)\n    {\n");
    for (int i = 0; i < navmeshes.agent_count; i++) {
        puts_(&t, "        if (name == ");
        put_json(&t, navmeshes.agents[i].name);
        putf(&t, "%s) return %lld;\n", i ? "" : " || name == \"\"", (long long)navmeshes.agents[i].id);
    }
    puts_(&t, "        return -1;\n    }\n\n    int Area(string name)\n    {\n");
    const int areas = navmeshes.cost_count ? navmeshes.cost_count : 3;
    for (int i = 0; i < areas; i++) {
        const char *name = navmeshes.cost_count ? navmeshes.areas[i] : builtin[i];
        if (!name[0]) continue;
        puts_(&t, "        if (name == ");
        put_json(&t, name);
        putf(&t, ") return %d;\n", i);
    }
    puts_(&t, "        return -1;\n    }\n}\n");
    return t.s;
}
