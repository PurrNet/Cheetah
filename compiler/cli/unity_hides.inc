// The objects this machine's own code turns off, where a collider of theirs goes on touching in the match. Included by
// unity_assets.c.
//
// `stickUp.SetActive(raised);` in a [View] is Unity's line on Unity's object: the match knows nothing of it, so a
// collider on the object, or on one under it, touches as before, where Unity's own would stop. The class's facts name
// each field so used (`hides`, the lowering's Identity.Hides) and the Inspector says which object is in it, so it is
// said here, where both are known, with what to write. A warning alone: nothing is
// baked another way.

#define HIDES_LIST "list" // A field's `hides` where it holds many objects ("object" where one)

// The shapes these fields are read by, one pair for every assembly's: a reference to an object, and a list of them
static int hides_shape(project *p, const bool list)
{
    static const char type[] = "Hidden";
    const char *form = list ? "list" : "entity";
    for (int i = 0; i < p->shape_count; i++) {
        if (strcmp(p->shapes[i].type, type) == 0 && strcmp(p->shapes[i].form, form) == 0) return i;
    }
    return listeners_add_shape(p, form, type, list ? hides_shape(p, false) : -1, NULL, 0);
}

// Keeps a class's field that its facts say it hides the object of. It's kept apart from the class's `fields`, which are
// the match's: this one is read from the Inspector, and written nowhere
static void hides_read(project *p, map_component *c, const json *field, const char *key)
{
    const char *hides = json_str(json_get(field, "hides")), *name = json_str(json_get(field, "name"));
    const json *serialized = json_get(field, "serialized");
    if (!hides || !name || !key || !serialized || serialized->kind != JSON_TRUE) return;
    c->hides = realloc(c->hides, sizeof *c->hides * (size_t)(c->hide_count + 1));
    if (!c->hides) abort();
    map_field *f = &c->hides[c->hide_count++];
    *f = (map_field){.name = dup(name), .key = dup(key), .shape = hides_shape(p, strcmp(hides, HIDES_LIST) == 0)};
    f->formerly = read_strings(json_get(field, "formerly"), &f->formerly_count);
}

// Whether the object has a CharacterController in the match that none of its own simulated classes turns off and on
static bool hides_controller(const node *n)
{
    const owned *controller = physics_controller(n);
    if (!controller || physics_number(controller, "m_Enabled", 1) == 0) return false;
    for (int i = 0; i < n->owned_count; i++) {
        if (!n->owned[i].removed && n->owned[i].component->switches_controller) return false;
    }
    return true;
}

// ...or any collider: a class that turns it off itself says when it touches. (A prefab's root is an entity with no name in
// its file)
static bool hides_touching(const emitter *e, const node *n)
{
    const bool entity = n->emitted || n == e->root;
    const bool solid = physics_entity(n) && physics_shaped(n) && !physics_switched(n);
    const bool flat = physics2d_entity(n) && physics2d_shaped(n) && !physics2d_switched(n);
    return entity && (solid || flat || hides_controller(n));
}

// Whether the file being written is the one that gives the object a collider: a prefab's variant, or its instance's scene
static bool hides_collider_here(const emitter *e, const node *n)
{
    for (int i = 0; i < n->owned_count; i++) {
        const owned *o = &n->owned[i];
        const int kind = physics_kind_named(o->component);
        if (!o->removed && (physics_shape_kind(kind) || kind == PHYSICS_CONTROLLER) && physics_said_here(e, o)) return true;
    }
    return false;
}

// The first such object from `n` down that this file is the one to say: any where the field is set `here`, and else one it
// gives a collider. NULL for none, and for one saved off, whose collider is off with it
static const node *hides_touching_from(const emitter *e, const node *n, const bool here)
{
    if (!in_match(n) || saved_off(n)) return NULL;
    const node *found = hides_touching(e, n) && (here || hides_collider_here(e, n)) ? n : NULL;
    for (int i = 0; i < n->child_count && !found; i++) found = hides_touching_from(e, n->children[i], here);
    return found;
}

// ...from the object a value of `o` names. A prefab's own is said at the prefab, not at each instance of it
static const node *hides_touching_at(const emitter *e, const owned *o, const char *value)
{
    const reference *r = listeners_reference(o, value);
    const node *held = r ? (r->target ? r->target : r->on) : NULL;
    return held ? hides_touching_from(e, held, r->from == e->file) : NULL;
}

// ...of all that field `f` of `o` holds
static const node *hides_touching_in(const emitter *e, const owned *o, const map_field *f)
{
    if (shape_of(e->p, f->shape)->element < 0) return hides_touching_at(e, o, get_flat(o, f->key));
    char path[512];
    snprintf(path, sizeof path, "%s.Array.size", f->key);
    const char *size = get_flat(o, path);
    const long count = size ? strtol(size, NULL, 10) : 0;
    snprintf(path, sizeof path, "%s.Array.data[", f->key);
    const size_t before = strlen(path);
    const node *found = NULL;
    // Those it has, not each number to its size, which an instance's change may set to any; one past its size is left
    // from when it was longer
    for (int i = 0; i < o->flat_count && !found; i++) {
        const flat *item = &o->flats[i];
        if (strncmp(item->path, path, before) != 0 || strtol(item->path + before, NULL, 10) >= count) continue;
        found = hides_touching_at(e, o, item->value);
    }
    return found;
}

// Said of each simulated class in the match on the objects from `n` down, once a field
static void hides_said(const emitter *e, const node *n)
{
    if (!in_match(n)) return;
    for (int i = 0; i < n->owned_count; i++) {
        const owned *o = &n->owned[i];
        for (int k = 0; !o->removed && k < o->component->hide_count; k++) {
            const map_field *f = &o->component->hides[k];
            const node *touching = hides_touching_in(e, o, f);
            if (!touching) continue;
            char *object = object_said(e, n);
            say_warning_at(e->file->local, 0, 0,
                           "%s's %s.%s can be turned off outside simulated code, but the simulation still collides with "
                           "%s. Turn off the object and its collider in a simulated class on it, or turn off only its Renderer to "
                           "keep the collider", object, o->component->name, f->name, touching->name);
            free(object);
        }
    }
    for (int i = 0; i < n->child_count; i++) hides_said(e, n->children[i]);
}
