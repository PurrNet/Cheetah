// What a clip sets on the match's objects that isn't a place, a turn or a size. Included by unity_assets.c.
//
// A hitbox a clip turns on for the frames of its swing is off all along in the match, which plays a clip's places, turns and
// sizes alone. So each clip that a PurrAnimator or one of Unity's own plays is looked through for a curve that turns an
// object or its collider on or off, or sets a value of a collider, a body or a simulated class, and that is said at the clip,
// once, with what to write. A warning alone: nothing is baked another way. A PurrAnimator's clips come as the editor lists
// their curves (PurrAnimators.cs's Curves), and Unity's own as their files have them (unity_animated.inc).
//
// The rest of what a PurrAnimator's clips set is the looks' (a sprite, a colour, a renderer's Enabled): each machine plays
// those itself, by copies of the clips that have nothing else (PurrLooks.cs). The map lists them for that (clip_looks_take).

typedef struct clip_set {
    char *path;         // The object's, from the animator's, whose own is ""
    char *type;         // What it's on: GameObject, a component's class, or its script's GUID
    char *property;     // m_IsActive, m_Enabled, m_Size.x
    double least, most; // Of its keys
} clip_set;

typedef struct clip_sets {
    clip_set *items;
    int count, capacity;
} clip_sets;

// The clips said already, a line each: its file, a tab and its name
static text clip_sets_told;

static void clip_sets_free(clip_sets *sets)
{
    for (int i = 0; i < sets->count; i++) free(sets->items[i].path), free(sets->items[i].type), free(sets->items[i].property);
    free(sets->items);
    *sets = (clip_sets){0};
}

static void clip_sets_put(clip_sets *sets, const clip_set one)
{
    grow((void **)&sets->items, &sets->capacity, sets->count, sizeof *sets->items);
    sets->items[sets->count++] = one;
}

// The object a curve is of, as Unity finds it: down from the animator's by the names in its path, the first of each name.
// NULL for none, or, but with `any`, for one the match hasn't
static const node *clip_object(const node *n, const char *path, const bool any)
{
    while (n && *path) {
        const size_t length = strcspn(path, "/");
        const node *found = NULL;
        for (int i = 0; i < n->child_count && !found; i++) {
            if (strncmp(n->children[i]->name, path, length) == 0 && !n->children[i]->name[length]) found = n->children[i];
        }
        n = found && (any ? !found->gone : in_match(found)) ? found : NULL;
        path += length + (path[length] == '/');
    }
    return n;
}

static bool clip_sets_solid(const int kind) { return physics_shape_kind(kind) || kind == PHYSICS_CONTROLLER; }

// Whether the match has something of the object or of one under it, on or off: a collider, but for one a class of its own
// object's turns on and off, or a simulated class
static bool clip_sets_matter(const node *n)
{
    if (n->gone) return false;
    const bool mine = !physics_unity_only(n) && !physics_switched(n) && !physics2d_switched(n);
    for (int i = 0; i < n->owned_count; i++) {
        const owned *o = &n->owned[i];
        if (!o->removed && (o->component->identity || (mine && clip_sets_solid(physics_kind_named(o->component))))) return true;
    }
    for (int i = 0; i < n->child_count; i++) {
        if (clip_sets_matter(n->children[i])) return true;
    }
    return false;
}

// The component a curve is of, where the match has it: a collider, a body or a joint, or a simulated class with that field
static const owned *clip_sets_component(const node *n, const clip_set *s)
{
    const char *twin = purr_twin_scripted(s->type) ? purr_twin_scripted(s->type) : purr_twin_named(s->type);
    const size_t field = strcspn(s->property, ".");
    for (int i = 0; i < n->owned_count; i++) {
        const owned *o = &n->owned[i];
        const map_component *c = o->component;
        const int kind = o->removed ? -1 : physics_kind_named(c);
        if (kind >= 0 && kind < PHYSICS_2D && strcmp(physics_keys[kind], twin ? twin : s->type) == 0) return physics_unity_only(n) ? NULL : o;
        if (o->removed || !c->identity || (strcmp(c->guid, s->type) != 0 && (!c->class_name || strcmp(c->class_name, s->type) != 0))) continue;
        if (strcmp(s->property, "m_Enabled") == 0) return o;
        for (int k = 0; k < c->field_count; k++) {
            const char *key = c->fields[k].key;
            if (key && strlen(key) == field && strncmp(key, s->property, field) == 0) return o;
        }
    }
    return NULL;
}

#define CLIP_NAMES 8 // How many properties of one component are named

// A property as the Inspector has it: "Is Trigger" for m_IsTrigger, "Size" for m_Size.x
static void clip_sets_name(text *t, const char *property)
{
    if (strncmp(property, "m_", 2) == 0) property += 2;
    for (size_t i = 0; property[i] && property[i] != '.'; i++) {
        const char c = property[i];
        if (i && isupper((unsigned char)c) && !isupper((unsigned char)property[i - 1])) puts_(t, " ");
        putf(t, "%c", i ? c : toupper((unsigned char)c));
    }
}

// What a clip does to one object, or to a component of it
typedef struct clip_does {
    const node *on;
    const owned *component; // NULL for the object itself
    bool switches;          // Turns it on or off. Else sets these of it, each once
    const char *names[CLIP_NAMES];
    int name_count;
} clip_does;

static void clip_does_named(text *t, const clip_does *d, const int more)
{
    if (!d->component) puts_(t, d->on->name);
    else {
        const int kind = physics_kind_named(d->component->component);
        putf(t, "%s's %s", d->on->name, kind >= 0 ? physics_said_key(kind) : d->component->component->name);
    }
    if (more) putf(t, " and %d more", more);
}

// Says of a clip that an animator on `n` plays what it sets that the match doesn't. `played`: the animator is a
// PurrAnimator, whose clips' events are the match's
static void clip_sets_said(const node *n, const clip_sets *sets, const char *file, const char *clip, const bool played)
{
    text key = {0};
    putf(&key, "\n%s\t%s\n", file, clip);
    if (clip_sets_told.n && strstr(clip_sets_told.s, key.s)) {
        free(key.s);
        return;
    }
    clip_does *does = NULL;
    int count = 0, capacity = 0, switched = 0;
    bool on = false, off = false;
    for (int i = 0; i < sets->count; i++) {
        const clip_set *s = &sets->items[i];
        const node *to = clip_object(n, s->path, true);
        if (!to) continue;
        const bool object = strcmp(s->type, "GameObject") == 0, switches = strcmp(s->property, object ? "m_IsActive" : "m_Enabled") == 0;
        const owned *o = object ? NULL : clip_sets_component(to, s);
        if (object ? !switches || !clip_sets_matter(to) : !o) continue;
        if (!object && !played && clip_sets_solid(physics_kind_named(o->component)) && !clip_sets_matter(to)) continue;
        // (one that keeps it as it's saved changes nothing)
        if (switches) {
            const bool was = object ? to->active : o->component->identity ? !o->off : physics_number(o, "m_Enabled", 1) != 0;
            if ((s->least != 0) == was && (s->most != 0) == was) continue;
        } else if (get_flat(o, s->property) && fabs(s->least - physics_number(o, s->property, 0)) < 1e-4
                   && fabs(s->most - physics_number(o, s->property, 0)) < 1e-4) {
            continue;
        }
        clip_does *d = NULL;
        for (int k = 0; k < count && !d; k++) {
            if (does[k].on == to && does[k].component == o && does[k].switches == switches) d = &does[k];
        }
        if (!d) {
            grow((void **)&does, &capacity, count, sizeof *does);
            d = &does[count++];
            *d = (clip_does){.on = to, .component = o, .switches = switches};
            switched += switches;
        }
        if (switches) {
            on = on || s->most != 0;
            off = off || s->least == 0;
            continue;
        }
        const size_t length = strcspn(s->property, ".");
        bool had = d->name_count == CLIP_NAMES;
        for (int k = 0; k < d->name_count && !had; k++) had = strcspn(d->names[k], ".") == length && strncmp(d->names[k], s->property, length) == 0;
        if (!had) d->names[d->name_count++] = s->property;
    }
    const clip_does *turns = NULL, *changes = NULL;
    for (int i = count - 1; i >= 0; i--) *(does[i].switches ? &turns : &changes) = &does[i];
    if (count) {
        const char *ways = on && off ? "on and off" : on ? "on" : "off";
        const int changed = count - switched;
        text t = {0};
        putf(&t, "%s ", clip);
        if (turns) {
            puts_(&t, "turns ");
            clip_does_named(&t, turns, switched - 1);
            putf(&t, " %s", ways);
        }
        if (changes) {
            putf(&t, "%schanges the ", turns ? " and " : "");
            for (int i = 0; i < changes->name_count; i++) {
                settings_and(&t, i, changes->name_count);
                clip_sets_name(&t, changes->names[i]);
            }
            puts_(&t, " of ");
            clip_does_named(&t, changes, changed - 1);
        }
        puts_(&t, ", which does nothing in the match. ");
        if (turns && changes) puts_(&t, "Do it");
        else if (turns) putf(&t, "Turn %s %s", switched > 1 ? "them" : "it", ways);
        else putf(&t, "Set %s", changed > 1 || changes->name_count > 1 ? "them" : "it");
        puts_(&t, " in a [Simulate] method");
        puts_(&t, played ? " or with an event of the clip" : " instead");
        say_warning_at(file, 0, 0, "%s", t.s);
        free(t.s);
        puts_(&clip_sets_told, key.s);
    }
    free(does);
    free(key.s);
}

// A curve of a clip that a PurrAnimator plays, as the editor lists it
struct anim_curve {
    char *row;      // The clip's without its C_: <clip guid>_<fileID>_<avatar guid>_<fileID>
    char *clip, *file;
    clip_set set;
    bool swaps;     // It's of things that are one or another: a sprite, a material or an enum's
    bool there;     // An object that plays it has what it's on
    bool simulated; // ...and it's the match's there
    int value;      // Which of the looks' values it is, -1 for one of the match's
};

// The pair's curves, a line each: `curve`, the clip, its file, what it's on, the property, the least and the most of its keys,
// the object's path, the clip's row and whether it swaps things, with a tab between
static void clip_curves_read(anim_pair *x)
{
    if (x->curves || !x->ignored) return;
    enum { CLIP, FROM, TYPE, PROPERTY, LEAST, MOST, PATH, ROW, SWAPS, PARTS };
    int capacity = 0;
    for (const char *line = x->ignored; (line = strstr(line, "\ncurve\t")) != NULL;) {
        line += strlen("\ncurve\t");
        char *part[PARTS];
        const char *at = line;
        for (int i = 0; i < PARTS; i++) {
            const size_t length = strcspn(at, "\t\n");
            text t = {0};
            put(&t, at, length);
            part[i] = t.s;
            at += length + (at[length] == '\t');
        }
        grow((void **)&x->curves, &capacity, x->curve_count, sizeof *x->curves);
        x->curves[x->curve_count++] = (anim_curve){.row = part[ROW], .clip = part[CLIP], .file = part[FROM], .swaps = part[SWAPS][0] == '1', .value = -1,
            .set = {.path = part[PATH], .type = part[TYPE], .property = part[PROPERTY], .least = strtod(part[LEAST], NULL), .most = strtod(part[MOST], NULL)}};
        free(part[LEAST]), free(part[MOST]), free(part[SWAPS]);
    }
}

static void clip_curves_free(anim_pair *x)
{
    for (int i = 0; i < x->curve_count; i++) {
        const anim_curve *c = &x->curves[i];
        free(c->row), free(c->clip), free(c->file), free(c->set.path), free(c->set.type), free(c->set.property);
    }
    free(x->curves);
}

// Whether a curve is of a kind that the match alone has, wherever it's saved: a collider, a body or a joint
static bool clip_sets_physics(const char *type)
{
    return purr_twin_scripted(type) || purr_twin_named(type) || strstr(type, "Collider") || strcmp(type, "CharacterController") == 0;
}

// Of the PurrAnimator on `n`: which of its clips' curves are the match's, and what's said of those
static void clip_sets_played(const node *n)
{
    anim_pair *x;
    const owned *o = animator_owned(n);
    if (!o || animator_reason_of(o, &x) != ANIMATOR_CARRIED) return;
    clip_curves_read(x);
    for (int i = 0; i < x->curve_count;) {
        clip_sets sets = {0};
        const anim_curve *first = &x->curves[i];
        // A clip's curves come one after another
        for (; i < x->curve_count && strcmp(x->curves[i].clip, first->clip) == 0 && strcmp(x->curves[i].file, first->file) == 0; i++) {
            anim_curve *c = &x->curves[i];
            clip_sets_put(&sets, c->set);
            const node *to = clip_object(n, c->set.path, true);
            if (!to) continue;
            c->there = true;
            c->simulated = c->simulated || (strcmp(c->set.type, "GameObject") == 0 ? clip_sets_matter(to) : clip_sets_physics(c->set.type) || clip_sets_component(to, &c->set));
        }
        clip_sets_said(n, &sets, first->file, first->clip, true);
        free(sets.items); // (what's in them is the pair's)
    }
}

// What each machine plays of a pair's clips itself: the controller's row says which has what where one of its states leaves
// the rest as it was, and `map` lists the curves for the copies the editor makes, each with its set
static void clip_looks_take(anim_pair *x, text *map, int *listed)
{
    clip_curves_read(x);
    anim_curve **values = grab(sizeof *values * (size_t)(x->curve_count + 1)); // Each value's first
    int *number = grab(sizeof *number * (size_t)(x->curve_count + 1)), all = 0, count = 0;
    for (int i = 0; i < x->curve_count; i++) {
        anim_curve *c = &x->curves[i];
        for (int k = 0; k < all && c->value < 0; k++) {
            const clip_set *s = &values[k]->set;
            if (strcmp(s->property, c->set.property) == 0 && strcmp(s->path, c->set.path) == 0 && strcmp(s->type, c->set.type) == 0) c->value = k;
        }
        if (c->value < 0) values[c->value = all++] = c;
    }
    // (what's the match's in one object that plays it is so in all of them: each says the same of all its curves of a value)
    for (int i = 0; i < all; i++) {
        number[i] = values[i]->there && !values[i]->simulated ? count : -1;
        if (number[i] >= 0) values[count++] = values[i];
    }
    for (int i = 0; i < x->curve_count; i++) x->curves[i].value = number[x->curves[i].value];
    free(number);
    if (!count) {
        free(values);
        return;
    }
    // The sets: values that the same clips have, those that swap things on their own
    const bake_controller *is = x->is;
    const int clips = is->clips.count;
    bool *has = grab((size_t)(count * clips));
    int *set = grab(sizeof *set * (size_t)count), sets = 0;
    memset(has, 0, (size_t)(count * clips));
    for (int i = 0; i < x->curve_count; i++) {
        const anim_curve *c = &x->curves[i];
        for (int k = 0; c->value >= 0 && k < clips; k++) {
            const str name = is->clips.items[k];
            const int length = (int)strlen(c->row);
            if (name.len < length + 2 || strncmp(name.ptr + 2, c->row, (size_t)length) != 0) continue;
            if (name.len == length + 2 || str_eq_c((str){name.ptr + length + 2, name.len - length - 2}, "_feet")) has[c->value * clips + k] = true;
        }
    }
    x->is->looks.count = 0;
    for (int i = 0; i < count; i++) {
        set[i] = -1;
        for (int k = 0; k < i && set[i] < 0; k++) {
            if (values[k]->swaps == values[i]->swaps && memcmp(has + k * clips, has + i * clips, (size_t)clips) == 0) set[i] = set[k];
        }
        if (set[i] >= 0) continue;
        set[i] = sets++;
        for (int k = 0; k < clips; k++) {
            if (has[i * clips + k]) vec_push(x->is->looks, ((bake_look){is->clips.items[k], set[i], values[i]->swaps}));
        }
    }
    x->is->tells = x->is->mixes = true;
    const bool mixed = bake_controller_leaves(is);
    puts_(map, (*listed)++ ? ",\n    {\"hash\": " : ", \"looks\": [\n    {\"hash\": ");
    putf(map, "%d, \"controller\": \"%s\", \"controllerFile\": %lld, \"avatar\": \"%s\", \"avatarFile\": %lld, \"mixed\": %s, \"curves\": [",
         bake_name_hash(is->name, false), x->controller, (long long)x->controller_id, x->avatar, (long long)x->avatar_id, mixed ? "true" : "false");
    for (int i = 0; i < count; i++) {
        puts_(map, i ? ", {\"path\": " : "{\"path\": ");
        put_json(map, values[i]->set.path);
        puts_(map, ", \"type\": ");
        put_json(map, values[i]->set.type);
        puts_(map, ", \"property\": ");
        put_json(map, values[i]->set.property);
        putf(map, ", \"set\": %d}", mixed ? set[i] : 0);
    }
    puts_(map, "]}");
    free(values), free(has), free(set);
}
