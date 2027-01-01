// What a clip sets on the match's objects that isn't a place, a turn or a size. Included by unity_assets.c.
//
// A hitbox a clip turns on for the frames of its swing is off all along in the match, which plays a clip's places, turns and
// sizes alone. So each clip that a PurrAnimator or one of Unity's own plays is looked through for a curve that turns an
// object or its collider on or off, or sets a value of a collider, a body or a simulated class, and that is said at the clip,
// once, with what to write. Nothing plays what a PurrAnimator's clip does to the looks alone either, as a sprite's swap or a
// renderer's Enabled, and that is said with it. A warning alone: nothing is baked another way. A PurrAnimator's clips come as
// the editor lists their curves (PurrAnimators.cs's Curves), and Unity's own as their files have them (unity_animated.inc).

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

// Whether a curve is of something the match has no part in: the looks', or a script's that isn't simulated. One that holds a
// number may hold what was saved, which nothing here has
static bool clip_sets_looks(const node *n, const clip_set *s)
{
    if (purr_twin_scripted(s->type) || purr_twin_named(s->type) || strstr(s->type, "Collider") || strcmp(s->type, "CharacterController") == 0) return false;
    for (int i = 0; i < n->owned_count; i++) {
        const map_component *c = n->owned[i].component;
        if (c->identity && c->class_name && strcmp(c->class_name, s->type) == 0) return false;
    }
    return s->least != s->most;
}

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
    const char *looks;      // The class of one that the match has no part in
    bool switches;          // Turns it on or off. Else sets these of it, each once
    const char *names[CLIP_NAMES];
    int name_count;
} clip_does;

static void clip_does_named(text *t, const clip_does *d, const int more)
{
    if (d->looks) putf(t, "%s's %s", d->on->name, strrchr(d->looks, '.') ? strrchr(d->looks, '.') + 1 : d->looks);
    else if (!d->component) puts_(t, d->on->name);
    else {
        const int kind = physics_kind_named(d->component->component);
        putf(t, "%s's %s", d->on->name, kind >= 0 ? physics_said_key(kind) : d->component->component->name);
    }
    if (more) putf(t, " and %d more", more);
}

// Says of a clip that an animator on `n` plays what it sets that the match doesn't. `played`: the animator is a
// PurrAnimator, whose clips' events are the match's, and which shows none of it on the screen either
static void clip_sets_said(const node *n, const clip_sets *sets, const char *file, const char *clip, const bool played)
{
    text key = {0};
    putf(&key, "\n%s\t%s\n", file, clip);
    if (clip_sets_told.n && strstr(clip_sets_told.s, key.s)) {
        free(key.s);
        return;
    }
    clip_does *does = NULL;
    int count = 0, capacity = 0, switched = 0, seen = 0;
    bool on = false, off = false;
    for (int i = 0; i < sets->count; i++) {
        const clip_set *s = &sets->items[i];
        const node *to = clip_object(n, s->path, true);
        if (!to) continue;
        const bool object = strcmp(s->type, "GameObject") == 0, switches = strcmp(s->property, object ? "m_IsActive" : "m_Enabled") == 0;
        const owned *o = object ? NULL : clip_sets_component(to, s);
        const char *looks = played && !object && !o && clip_sets_looks(to, s) ? s->type : NULL;
        if (object ? !switches || (!played && !clip_sets_matter(to)) : !o && !looks) continue;
        if (!object && !played && clip_sets_solid(physics_kind_named(o->component)) && !clip_sets_matter(to)) continue;
        // (one that keeps it as it's saved changes nothing)
        if (switches && !looks) {
            const bool was = object ? to->active : o->component->identity ? !o->off : physics_number(o, "m_Enabled", 1) != 0;
            if ((s->least != 0) == was && (s->most != 0) == was) continue;
        } else if (!looks && get_flat(o, s->property) && fabs(s->least - physics_number(o, s->property, 0)) < 1e-4
                   && fabs(s->most - physics_number(o, s->property, 0)) < 1e-4) {
            continue;
        }
        clip_does *d = NULL;
        for (int k = 0; k < count && !d; k++) {
            if (does[k].on == to && does[k].component == o && does[k].switches == switches && !does[k].looks == !looks
                && (!looks || strcmp(does[k].looks, looks) == 0)) {
                d = &does[k];
            }
        }
        if (!d) {
            grow((void **)&does, &capacity, count, sizeof *does);
            d = &does[count++];
            *d = (clip_does){.on = to, .component = o, .looks = looks, .switches = switches};
            switched += switches;
            seen += looks != NULL;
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
    for (int looks = 1; looks >= 0; looks--) { // The match's first
        for (int i = count - 1; i >= 0; i--) {
            if (!does[i].looks == !looks) *(does[i].switches ? &turns : &changes) = &does[i];
        }
    }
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
        if (seen == count) putf(&t, ", which a PurrAnimator doesn't play. Play %s with one of Unity's own Animators", count > 1 || (changes && changes->name_count > 1) ? "them" : "it");
        else if (seen) puts_(&t, ", which does nothing under a PurrAnimator. Do it with an event of the clip");
        else {
            puts_(&t, ", which does nothing in the match. ");
            if (turns && changes) puts_(&t, "Do it");
            else if (turns) putf(&t, "Turn %s %s", switched > 1 ? "them" : "it", ways);
            else putf(&t, "Set %s", changed > 1 || changes->name_count > 1 ? "them" : "it");
            puts_(&t, " in a [Simulate] method");
            puts_(&t, played ? " or with an event of the clip" : " instead");
        }
        say_warning_at(file, 0, 0, "%s", t.s);
        free(t.s);
        puts_(&clip_sets_told, key.s);
    }
    free(does);
    free(key.s);
}

// Of the PurrAnimator on `n`, whose curves are its pair's lines: `curve`, the clip, its file, what it's on, the property, the
// least and the most of its keys and the object's path, with a tab between
static void clip_sets_played(const node *n)
{
    anim_pair *x;
    const owned *o = animator_owned(n);
    if (!o || animator_reason_of(o, &x) != ANIMATOR_CARRIED || !x->ignored) return;
    enum { CLIP, FROM, TYPE, PROPERTY, LEAST, MOST, PATH, PARTS };
    clip_sets sets = {0};
    char *file = NULL, *clip = NULL;
    const char *line = x->ignored;
    for (bool more = true; more;) {
        line = strstr(line, "\ncurve\t");
        char *part[PARTS] = {0};
        int parts = 0;
        if (line) {
            line += strlen("\ncurve\t");
            for (const char *at = line; parts < PARTS; parts++) {
                const size_t length = strcspn(at, "\t\n");
                text t = {0};
                put(&t, at, length);
                part[parts] = t.s;
                at += length + (at[length] == '\t');
            }
        }
        // A clip's curves come one after another
        if (clip && (!line || strcmp(part[CLIP], clip) != 0 || strcmp(part[FROM], file) != 0)) {
            clip_sets_said(n, &sets, file, clip, true);
            clip_sets_free(&sets);
            free(file), free(clip);
            file = clip = NULL;
        }
        more = line != NULL;
        if (!more) break;
        clip_sets_put(&sets, (clip_set){.path = part[PATH], .type = part[TYPE], .property = part[PROPERTY],
                                        .least = strtod(part[LEAST], NULL), .most = strtod(part[MOST], NULL)});
        free(part[LEAST]), free(part[MOST]);
        if (clip) free(part[CLIP]), free(part[FROM]);
        else clip = part[CLIP], file = part[FROM];
    }
}
