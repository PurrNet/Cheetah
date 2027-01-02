// What a clip sets on the match's objects that isn't a place, a turn or a size. Included by unity_assets.c.
//
// The match plays what it can of a PurrAnimator's (unity_clip_match.inc), and none of one of Unity's own. So each clip that
// either plays is looked through for what's left: a curve that turns an object or its collider on or off, or sets a value of
// a collider, a body or a simulated class. That is said at the clip, once, with what to write. A PurrAnimator's clips come as
// the editor lists their curves (PurrAnimators.cs's Curves), and Unity's own as their files have them (unity_animated.inc).
//
// The rest of what a PurrAnimator's clips set is the looks' (a sprite, a colour, a renderer's Enabled): each machine plays
// those itself, by copies of the clips that have nothing else (PurrLooks.cs). The map lists them for that (clip_looks_take).

typedef struct clip_set {
    char *path;         // The object's, from the animator's, whose own is ""
    char *type;         // What it's on: GameObject, a component's class, or its script's GUID
    char *property;     // m_IsActive, m_Enabled, m_Size.x
    double least, most; // Of its keys
    bool played;        // The match has it so (unity_clip_match.inc)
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
        const node *to = s->played ? NULL : clip_object(n, s->path, true);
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
        if (played || (turns && changes)) puts_(&t, "Do it");
        else if (turns) putf(&t, "Turn %s %s", switched > 1 ? "them" : "it", ways);
        else putf(&t, "Set %s", changed > 1 || changes->name_count > 1 ? "them" : "it");
        puts_(&t, played ? " with an event of the clip" : " in a [Simulate] method instead");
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
    char *keys;     // `<time>:<value>:<whether it holds>` each, a space between: "" for one that can't be the match's
    int first;      // The first of the pair's curves that's of the same thing
    int played;     // ...of which: its place among the controller's that the match plays, -1 for none
    const char *mixes; // ...and how it blends there (Animator.Mixes)
    char *hits;     // ...and the object whose colliders it turns on and off
};

static bool clip_set_alike(const clip_set *a, const clip_set *b)
{
    return strcmp(a->property, b->property) == 0 && strcmp(a->path, b->path) == 0 && strcmp(a->type, b->type) == 0;
}

// The pair's curves, a line each: `curve`, the clip, its file, what it's on, the property, the least and the most of its keys,
// the object's path, the clip's row, whether it swaps things and its keys, with a tab between
static void clip_curves_read(anim_pair *x)
{
    if (x->curves || !x->ignored) return;
    enum { CLIP, FROM, TYPE, PROPERTY, LEAST, MOST, PATH, ROW, SWAPS, KEYS, PARTS };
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
        x->curves[x->curve_count++] = (anim_curve){.row = part[ROW], .clip = part[CLIP], .file = part[FROM], .swaps = part[SWAPS][0] == '1', .value = -1, .keys = part[KEYS], .played = -1,
            .set = {.path = part[PATH], .type = part[TYPE], .property = part[PROPERTY], .least = strtod(part[LEAST], NULL), .most = strtod(part[MOST], NULL)}};
        free(part[LEAST]), free(part[MOST]), free(part[SWAPS]);
        anim_curve *c = &x->curves[x->curve_count - 1];
        while (c->first < x->curve_count - 1 && !clip_set_alike(&x->curves[c->first].set, &c->set)) c->first++;
    }
}

static void clip_curves_free(anim_pair *x)
{
    for (int i = 0; i < x->curve_count; i++) {
        const anim_curve *c = &x->curves[i];
        free(c->row), free(c->clip), free(c->file), free(c->set.path), free(c->set.type), free(c->set.property), free(c->keys), free(c->hits);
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
            c->set.played = n->plays && n->plays[i];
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

// Whether a clip of the controller's is the one `row` names, or the same with its feet's own samples
static bool clip_of_row(const str name, const char *row)
{
    const int length = (int)strlen(row);
    if (name.len < length + 2 || strncmp(name.ptr + 2, row, (size_t)length) != 0) return false;
    return name.len == length + 2 || str_eq_c((str){name.ptr + length + 2, name.len - length - 2}, "_feet");
}

// The sets of `count` values that the pair's curves are of (`of`, a curve each, -1 for none): values that the same clips
// have, those that swap things on their own. Which set each is in (`set`), and a row of each for every clip that has it
typedef struct clip_grouping {
    int *set;
    int sets;
    VEC(bake_look) rows;
} clip_grouping;

static clip_grouping clip_grouped(const anim_pair *x, const int *of, const int count)
{
    const bake_controller *is = x->is;
    const int clips = is->clips.count;
    clip_grouping g = {.set = grab(sizeof *g.set * (size_t)(count + 1))};
    bool *has = grab((size_t)(count * clips + 1)), *swaps = grab((size_t)(count + 1));
    memset(has, 0, (size_t)(count * clips));
    for (int i = 0; i < x->curve_count; i++) {
        if (of[i] < 0) continue;
        swaps[of[i]] = x->curves[x->curves[i].first].swaps;
        for (int k = 0; k < clips; k++) {
            if (clip_of_row(is->clips.items[k], x->curves[i].row)) has[of[i] * clips + k] = true;
        }
    }
    for (int i = 0; i < count; i++) {
        g.set[i] = -1;
        for (int k = 0; k < i && g.set[i] < 0; k++) {
            if (swaps[k] == swaps[i] && memcmp(has + k * clips, has + i * clips, (size_t)clips) == 0) g.set[i] = g.set[k];
        }
        if (g.set[i] >= 0) continue;
        g.set[i] = g.sets++;
        for (int k = 0; k < clips; k++) {
            if (has[i * clips + k]) vec_push(g.rows, ((bake_look){is->clips.items[k], g.set[i], swaps[i]}));
        }
    }
    free(has), free(swaps);
    return g;
}

static str clip_told(const char *s) { return str_from(str_to_cstr(str_from(s))); } // (in the compiler's memory, as the baker keeps it)

// A clip's keys of what the match plays, as the editor wrote them
static const bake_clip_curve *clip_keys_take(bake_clip *clip, const str name, const char *keys)
{
    for (int i = 0; i < clip->curves.count; i++) {
        if (str_eq(clip->curves.items[i].name, name)) return &clip->curves.items[i]; // (another controller plays the clip too)
    }
    bake_clip_curve curve = {.name = name};
    for (const char *at = keys; *at;) {
        char *end;
        bake_curve_key key = {.time = strtod(at, &end)};
        if (*end == ':') key.value = strtod(end + 1, &end);
        if (*end == ':') key.holds = end[1] == '1', end += 2;
        vec_push(curve.keys, key);
        at = end + strcspn(end, " ");
        at += *at == ' ';
    }
    vec_push(clip->curves, curve);
    return &clip->curves.items[clip->curves.count - 1];
}

// How many ticks a second the matches of a scene run at: its PurrRunner's Tick Rate, or where that doesn't override it,
// PurrNet's NetworkManager's. 0 where it says neither
static double clip_scene_rate(const char *body)
{
    double own = 0, manager = 0;
    bool over = false;
    // (`  _tickRate: 30`, and in a prefab's instance `propertyPath: _tickRate` with its value on the next line)
    for (const char *at = body; (at = strstr(at, "ickRate")) != NULL; at += strlen("ickRate")) {
        const char *name = at, *value = at + strlen("ickRate");
        while (name > body && (isalnum((unsigned char)name[-1]) || name[-1] == '_')) name--;
        value += strspn(value, "\r\n ");
        if (strncmp(value, "value", 5) == 0) value += 5;
        if (*value != ':') continue;
        const double is = strtod(value + 1, NULL);
        if (strncmp(name, "_tickRate", 9) == 0) manager = fmax(manager, is);
        else if (strncmp(name, "ownTickRate", 11) == 0) own = fmax(own, is);
        else if (strncmp(name, "overrideTickRate", 16) == 0) over = over || is != 0;
    }
    return over || manager == 0 ? own : manager;
}

static double clip_rate = -1; // The most of any scene of the project's, read once a clip needs it (clip_sets_begin)

static void clip_sets_begin(void)
{
    clip_sets_told.n = 0;
    clip_rate = -1;
}

// Says of a hitbox that a clip has on for less than a tick, which the match may step over
static void clip_short_said(const anim_pair *x, const anim_curve *c, const char *hits, const bake_clip *clip, const bake_clip_curve *curve)
{
    const double speed = bake_clip_speed(x->is, clip->name), on = speed > 0 ? bake_curve_on(clip, curve) / speed : 0;
    if (on == 0 || on > 0.2) return; // (no scene is read for one that's on for long)
    const project *p = animators.p;
    const asset_group *all = &p->groups[META_BAKE];
    if (clip_rate < 0) {
        clip_rate = 0;
        for (int i = 0; i < all->count; i++) {
            char *body = ends_with(all->items[i].path, ".unity") ? read_asset(p, &all->items[i], NULL) : NULL;
            if (body) clip_rate = fmax(clip_rate, clip_scene_rate(body));
            free(body);
        }
    }
    if (clip_rate == 0 || on > 1 / clip_rate - 1e-4) return;
    text key = {0};
    putf(&key, "\n%s\t%s\t%s\n", c->file, c->clip, hits);
    if (!clip_sets_told.n || !strstr(clip_sets_told.s, key.s)) {
        say_warning_at(c->file, 0, 0, "%s has %s on for %.2g s, less than a tick (%.2g s), so it can hit nothing. Make it longer, or raise the tick rate",
                       c->clip, hits, on, 1 / clip_rate);
        puts_(&clip_sets_told, key.s);
    }
    free(key.s);
}

// What the match plays of a pair's clips beside bones (unity_clip_match.inc): the controller's row says what each is, which
// clip has it and how it blends, and each clip's has its keys
static void clip_values_take(const anim_pair *x)
{
    if (!x->played_count) return;
    x->is->mixes = true;
    int *of = grab(sizeof *of * (size_t)(x->curve_count + 1));
    for (int i = 0; i < x->curve_count; i++) of[i] = x->curves[x->curves[i].first].played;
    const clip_grouping g = clip_grouped(x, of, x->played_count);
    for (int k = 0; k < x->played_count; k++) {
        for (int i = 0; i < x->curve_count; i++) {
            const anim_curve *c = &x->curves[i];
            if (of[i] != k) continue;
            text name = {0};
            putf(&name, "%s/%s.%s", c->set.path, c->set.type, c->set.property);
            const str told = clip_told(name.s);
            free(name.s);
            if (c->first == i) vec_push(x->is->curves, ((bake_curve){told, g.set[k], clip_told(c->mixes)}));
            for (int m = 0; m < x->clip_count; m++) {
                bake_clip *clip = animators.clips[x->clips[m]].is;
                if (!clip || !clip_of_row(clip->name, c->row)) continue;
                const bake_clip_curve *curve = clip_keys_take(clip, told, c->keys);
                if (x->curves[c->first].hits) clip_short_said(x, c, x->curves[c->first].hits, clip, curve);
            }
        }
    }
    for (int i = 0; i < g.rows.count; i++) vec_push(x->is->curve_looks, g.rows.items[i]);
    free(g.set), free(of);
}

// What each machine plays of a pair's clips itself: the controller's row says which has what where one of its states leaves
// the rest as it was, and `map` lists the curves for the copies the editor makes, each with its set
static void clip_looks_take(anim_pair *x, text *map, int *listed)
{
    clip_curves_read(x);
    clip_values_take(x);
    anim_curve **values = grab(sizeof *values * (size_t)(x->curve_count + 1)); // Each value's first
    int *of = grab(sizeof *of * (size_t)(x->curve_count + 1)), count = 0;
    // (what's the match's in one object that plays it is so in all of them: each says the same of all its curves of a value)
    for (int i = 0; i < x->curve_count; i++) {
        anim_curve *c = &x->curves[i], *first = &x->curves[c->first];
        if (first == c && c->there && !c->simulated) {
            c->value = count;
            values[count++] = c;
        }
        of[i] = c->value = first->value;
    }
    if (!count) {
        free(values), free(of);
        return;
    }
    const clip_grouping g = clip_grouped(x, of, count);
    const int *set = g.set;
    const bake_controller *is = x->is;
    x->is->looks.count = 0;
    for (int i = 0; i < g.rows.count; i++) vec_push(x->is->looks, g.rows.items[i]);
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
    free(values), free(of), free(g.set);
}
