// A model's instance that was never unpacked: a scene or prefab
// that instances an FBX, or another model file Unity imports, and adds something to it (a PurrAnimator, a simulated
// class, a collider: in the instance's m_AddedComponents or m_AddedGameObjects) names the model's GameObjects and
// Transforms by the IDs Unity's import gave them, in a file purr can't read. The editor writes them as a prefab's text,
// MODEL_EXPORTS<guid>.prefab (PurrModels.cs), which the bake reads in the model's place (yaml_of), so the instance
// expands as a prefab's does. Each model so instanced is listed for the editor (models_take: `<guid> 0 model` in
// MESH_EXPORTS "wanted.txt"), which exports what's missing or stale and builds again, as it does a mesh. An instance
// that adds nothing of the match's (nothing, or only what's this machine's: a script of no simulated class, a
// Renderer) is the model's alone, and is left as before: no export, no parse.
//
// Included by unity_assets.c after unity_meshes.inc, whose `meshes.required` (a player's build) it reads.

#define MODEL_EXPORTS "Library/Purr/models/" // From the project's folder

// Models imported as GameObjects, including glTF via a project importer such as glTFast.
static bool is_model_path(const char *path)
{
    static const char *const kinds[] = {".fbx", ".dae", ".3ds", ".dxf", ".obj", ".blend", ".max", ".ma",
                                        ".mb", ".c4d", ".skp", ".lxo", ".jas", ".glb", ".gltf"};
    const char *dot = strrchr(path, '.');
    if (!dot || strchr(dot, '/')) return false;
    for (size_t i = 0; i < sizeof kinds / sizeof kinds[0]; i++) {
        if (extension_is(dot, kinds[i])) return true;
    }
    return false;
}

static bool is_model(const asset *a)
{
    return is_model_path(a->path);
}

// The text of a model's objects as the editor exported them, or NULL where it hasn't
static char *model_export(const project *p, const asset *a, size_t *size)
{
    text t = {0};
    put(&t, p->assets, p->project_length);
    putf(&t, MODEL_EXPORTS "%s.prefab", a->guid);
    char *body = disk_read(t.s, size);
    free(t.s);
    return body;
}

// Whether a component's document holds something of the match's, as `relevant` reads a file's text: a PurrEntity, a
// PurrAnimator, a simulated class of the game's, one of the package's own physics (PurrRigidbody, its joints, the 2D
// ones), or a collider of Unity's physics (3D or 2D: physics_names' keys, not Unity's own Rigidbody or joints)
static bool model_component_held(const project *p, const yaml_document *d)
{
    if (!d || !d->type) return false;
    if (d->class_id == UNITY_MONO_BEHAVIOUR) {
        char guid[33];
        yaml_reference(yaml_get(d->body, "m_Script"), guid);
        if (strcmp(guid, PURR_UNITY_ENTITY_GUID) == 0 || strcmp(guid, PURR_ANIMATOR_GUID) == 0) return true;
        if (p->script_count && bsearch(guid, p->scripts, (size_t)p->script_count, sizeof *p->scripts, compare_guids)) return true;
        for (int i = 0; i < PURR_TWINS; i++) {
            if (strcmp(guid, purr_twins[i].guid) == 0) return true;
        }
        return false;
    }
    if (purr_twin_of(d->type)) return false; // Unity's own Rigidbody and joints are Unity's physics'
    for (int k = 0; k < PHYSICS_RIGIDBODY_2D; k++) {
        if (strcmp(d->type, physics_keys[k]) == 0) return true;
    }
    return physics_2d(d->type);
}

static bool model_instance_holds(project *p, const yaml_file *f, const yaml_node *instance, int depth);

// Whether an object a file adds (its GameObject or its Transform, by its ID in the file `f`), or anything under it,
// holds something of the match's: a component that does (model_component_held), or an instance of a prefab that does
// (relevant), or of a model it adds such a thing to
static bool model_object_holds(project *p, const yaml_file *f, const int64_t id, const int depth)
{
    const yaml_document *d = document(f, id);
    if (!d || depth > 64) return false;
    char unused[33];
    if (d->stripped) { // An instance's object: what the instance's source and changes hold
        const yaml_document *instance = document(f, yaml_reference(yaml_get(d->body, "m_PrefabInstance"), unused));
        if (!instance) return false;
        char guid[33];
        yaml_reference(yaml_get(instance->body, "m_SourcePrefab"), guid);
        asset *source = asset_of(p, guid);
        return source && (relevant(p, source) || model_instance_holds(p, f, instance->body, depth + 1));
    }
    const yaml_document *object = d->class_id == UNITY_GAME_OBJECT ? d
        : document(f, yaml_reference(yaml_get(d->body, "m_GameObject"), unused));
    const yaml_document *transform = is_transform(d) ? d : NULL;
    const yaml_node *list = object ? yaml_get(object->body, "m_Component") : NULL;
    for (int i = 0; list && list->kind == YAML_SEQ && i < list->count; i++) {
        const yaml_document *c = document(f, yaml_reference(yaml_get(list->items[i], "component"), unused));
        if (model_component_held(p, c)) return true;
        if (!transform && is_transform(c)) transform = c;
    }
    const yaml_node *children = transform ? yaml_get(transform->body, "m_Children") : NULL;
    for (int i = 0; children && children->kind == YAML_SEQ && i < children->count; i++) {
        if (model_object_holds(p, f, yaml_reference(children->items[i], unused), depth + 1)) return true;
    }
    return false;
}

// Whether an instance (its PrefabInstance's body, in the file `f`) adds something of the match's to what it instances:
// a component that is (model_component_held), or an object that holds one, itself or under it. What makes an object
// of an unpacked prefab part of the match makes what's added to a model's instance worth reading; an instance that adds
// only what's this machine's (a script of no simulated class, a Renderer, a light) is the model's alone, as one that
// adds nothing
static bool model_instance_holds(project *p, const yaml_file *f, const yaml_node *instance, const int depth)
{
    char guid[33];
    yaml_reference(yaml_get(instance, "m_SourcePrefab"), guid);
    const asset *source = asset_of(p, guid);
    if (!source || !is_model(source) || depth > 64) return false;
    const yaml_node *mod = yaml_get(instance, "m_Modification");
    const yaml_node *components = yaml_get(mod, "m_AddedComponents"), *objects = yaml_get(mod, "m_AddedGameObjects");
    char unused[33];
    for (int i = 0; components && components->kind == YAML_SEQ && i < components->count; i++) {
        if (model_component_held(p, document(f, yaml_reference(yaml_get(components->items[i], "addedObject"), unused)))) return true;
    }
    for (int i = 0; objects && objects->kind == YAML_SEQ && i < objects->count; i++) {
        if (model_object_holds(p, f, yaml_reference(yaml_get(objects->items[i], "addedObject"), unused), depth + 1)) return true;
    }
    return false;
}

// A file's instance of the model `source`: whether it's expanded (the model's objects read from the editor's export).
// One that adds nothing of the match's isn't (model_instance_holds); one the editor hasn't exported yet is said, once a
// model, and left out of this build.
static bool model_expanded(project *p, const asset *file, const yaml_file *f, asset *source, const yaml_node *instance)
{
    if (!model_instance_holds(p, f, instance, 0)) return false;
    source->model_wanted = true;
    if (yaml_of(p, source)) return true;
    if (p->quiet || source->model_said) return false;
    source->model_said = true;
    if (meshes.required) {
        say_error_at(file->local, 0, 0,
                     "this uses the model %s, which the editor hasn't exported. Build the game in the editor, then "
                     "build the player again (on a build server, first run the editor with -executeMethod "
                     "PurrNet.Cheetah.Editor.PurrBuild.Batch)", source->local);
        p->failed = true;
        return false;
    }
    say_warning_at(file->local, 0, 0,
                   "this adds objects to the model %s, which the editor hasn't exported yet, so they're left "
                   "out of this build. The editor will export it and rebuild. If you use purr alone, build in the editor "
                   "first", source->local);
    return false;
}

// The models whose objects the editor is to export, onto the list of what it exports (`wanted`, MESH_EXPORTS
// "wanted.txt")
static void models_take(const project *p, char **wanted)
{
    text t = {0};
    puts_(&t, *wanted ? *wanted : "");
    const asset_group *models = &p->groups[META_MODEL];
    for (int i = 0; i < models->count; i++) {
        if (models->items[i].model_wanted) putf(&t, "%s 0 model\n", models->items[i].guid);
    }
    for (int i = 0; p->packaged && i < p->packaged->count; i++) {
        if (p->packaged->assets[i]->model_wanted) putf(&t, "%s 0 model\n", p->packaged->assets[i]->guid);
    }
    free(*wanted);
    *wanted = t.s;
}
