// Effect prefabs in the bake. Included by unity_assets.c.
//
// A simulated class's field whose `Instantiate` the lowering made a shown line (Lowerer.Identity.Effects.cs) is an
// effect field: kind "unity" in its facts, with "effect", the file and line that make the effect. The simulation keeps
// nothing of it: Unity's runner makes what it names on each machine as that line runs. So what the Inspector sets it to
// must hold no object of the simulation's, as a copy of one would be no entity: a prefab (or a component of one) none of
// whose objects has a PurrEntity or a simulated class, itself or through a prefab it instances, or an object of the
// file's own with none at it or under it. Each other is an error at the object, with the field, what Unity has in it,
// the line, and what to write instead: the prefab's class as the field's type, which makes the line the simulation's
// spawn of it. Unity's own components (particles, sounds, lights, a Rigidbody) are what an effect is made of, and no
// error. Nothing set is none: the line's own test of the field, or Unity's, as it runs.
//
// The field is read as a reference (its shape's form is "effect", one shape for every assembly's: effect_shape) and
// written nowhere, as the class's component has no field of it.

static const char *an(const char *name); // "an" or "a" before a name (unity_assets.c)

// The shape every effect field has, made at the first
static int effect_shape(project *p)
{
    for (int i = 0; i < p->shape_count; i++) {
        if (strcmp(p->shapes[i].form, "effect") == 0) return i;
    }
    p->shapes = realloc(p->shapes, sizeof *p->shapes * (size_t)(p->shape_count + 1));
    if (!p->shapes) abort();
    p->shapes[p->shape_count] = (map_shape){.form = dup("effect"), .type = dup("Effect"), .element = -1};
    return p->shape_count++;
}

// Effects may contain Unity physics, but no PurrEntity or simulated class, including in nested prefabs.
static bool holds_simulation(project *p, asset *a)
{
    return asset_contains(p, a, true, NULL);
}

// Whether an object of the file, or one under it, is the simulation's
static bool holds_entity(const node *n)
{
    bool entity = n->purr;
    for (int i = 0; !entity && i < n->owned_count; i++) entity = !n->owned[i].removed && n->owned[i].component->identity;
    for (int i = 0; !entity && i < n->child_count; i++) entity = holds_entity(n->children[i]);
    return entity;
}

// The simulated class a prefab's root has, or NULL for none
static const map_component *effect_root_class(project *p, asset *a)
{
    if (!prefab_root(p, a)) return NULL;
    for (int i = 0; i < a->root_has_count; i++) {
        for (int k = 0; k < p->component_count; k++) {
            const map_component *c = &p->components[k];
            if (c->identity && !c->unplaced && strcmp(c->name, a->root_has[i]) == 0) return c;
        }
    }
    return NULL;
}

// What an effect field `f` of `o` holds, said where it holds an object of the simulation's
static void put_effect(emitter *e, const node *n, const owned *o, const map_field *f)
{
    const char *v = get_flat(o, f->key);
    const long k = v && v[0] == '@' ? strtol(v + 1, NULL, 10) : -1;
    const reference *r = k >= 0 && k < o->ref_count ? &o->refs[k] : NULL;
    if (!r || !r->object || (!r->guid[0] && !r->target)) return;
    asset *named = r->guid[0] ? asset_of(e->p, r->guid) : NULL;
    if (r->guid[0] ? !named || !ends_with(named->path, ".prefab") || !holds_simulation(e->p, named) : !holds_entity(r->target))
        return;
    char *object = object_said(e, n);
    text field = {0}, makes = {0};
    field_said(e, o, f->key, &field);
    putf(&makes, "but the code makes a visual effect from that field (%s:%d)", f->spawned ? f->spawned : o->component->file, f->spawned ? f->spawned_line : o->component->line);
    if (!named) {
        say_error_at(e->file->local, 0, 0,
                     "%s's %s is set to %s, a simulated object in this %s, %s. Set it to a prefab with no "
                     "simulated class from the Project window", object, field.s, r->target->name,
                     e->scene ? "scene" : "prefab", makes.s);
    } else {
        const map_component *root = effect_root_class(e->p, named);
        const char *dot = root ? strrchr(root->class_name, '.') : NULL;
        if (root) {
            say_error_at(e->file->local, 0, 0,
                         "%s's %s is set to the prefab %s, whose root is %s %s, %s. Set it to a prefab with no "
                         "simulated class, or to simulate the prefab, change the field's type: `public %s %s;`", object,
                         field.s, named->local, an(root->name), root->name, makes.s,
                    dot ? dot + 1 : root->class_name, f->key);
        } else {
            say_error_at(e->file->local, 0, 0,
                         "%s's %s is set to the prefab %s, which has simulated objects, %s. Set it to a prefab "
                         "with no simulated class, or to simulate the prefab, keep the result in a field (`public "
                         "GameObject made;` and `made = Instantiate(%s, ...);`)", object, field.s, named->local,
                         makes.s, f->key);
        }
    }
    e->p->failed = true;
    free(makes.s);
    free(field.s);
    free(object);
}

// ---- A field the Inspector decides ----
//
// A simulated class's GameObject or Transform field whose every `Instantiate` makes an object asked nothing, or only
// Unity's Destroy of it after a time (the facts' `"either": true` on a prefab's field: Lowerer.Identity.Effects.cs), is
// written both ways: the line spawns where the field holds a prefab and is the shown line where it holds the mark,
// `UnityEngine.Effect`, an empty prefab no line makes. So the bake writes the prefab where what the Inspector set
// holds the simulation's objects, as for any prefab's field (put_prefab), the mark where it holds none (a prefab
// relevant() says no entity is made of, or an object of the file with none at it or under it), and nothing where it
// holds nothing. Unity's runner plays the shown line with the object's own field, as Unity saved it.

#define EFFECT_MARK "UnityEngine.Effect"

// The mark, where a field the Inspector decides holds an effect: true where it wrote it
static bool put_either(emitter *e, const reference *r, text *t)
{
    if (!e->field || !e->field->either) return false;
    if (!r->guid[0]) {
        if (!r->target || holds_entity(r->target)) return false;
    } else {
        asset *named = asset_of(e->p, r->guid);
        if (!named || !ends_with(named->path, ".prefab") || relevant(e->p, named)) return false;
    }
    puts_(t, EFFECT_MARK);
    return true;
}

// What the build declares of the mark, after `before` (malloc'd, or NULL; taken), as the lowering writes it where the
// C# is a folder's (Lowerer.Identity.Effects.cs, EitherDeclarations): once, where an assembly's facts have a field the
// Inspector decides. NULL where nothing is declared and nothing was before.
static char *either_declarations(char *before)
{
    if (!either_kept) return before;
    text t = {0};
    puts_(&t, before ? before : "");
    if (before) puts_(&t, "\n");
    free(before);
    puts_(&t, "// The prefab Unity's bake writes in a field the Inspector decides where it holds none of the simulation's objects\n"
              "// (an effect, which each machine shows): no line makes it\n"
              "namespace UnityEngine\n{\n    prefab Effect { }\n}\n");
    return t.s;
}
