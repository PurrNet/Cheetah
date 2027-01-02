// The objects simulated fields are set to, in the bake, and those that are off that the code finds. Included by unity_assets.c.
//
// A field of a simulated class that the game's code reads as an entity (`public Transform muzzle;`, a list of spawn
// points: its shape's form is "entity") needs an entity to hold, so the object the Inspector set it to is one, an empty
// one with no script or PurrEntity too. So is one a PurrEntity's listed values name, and one the Inspector hands a
// listener the simulation calls and keeps. A field only Unity's side reads isn't the simulation's and isn't here (the
// lowering's facts). What names an object is asked as the values are written
// (put_form, resolve_values, put_listeners): nothing the text won't name is marked.
//
// One that is off, or under one that is, is in the match too, off (unity_active.inc). Where the code turns objects off
// every such object is; where it doesn't, this one is, what is on under it, and the objects above it up to the one
// that is off, so the match has it where Unity does (`leads`). The rest of what is under those stays out. What comes in
// has fields of its own, which are gone through in turn (`held_work`).
//
// So is an object that is off where the code's searches find it, as Unity's find one that is: what `transform.Find` finds by its
// path, what is under an object whose children the code asks (`GetChild`, `childCount`, a loop over its Transform), and every
// entity's where a search for a component takes the ones that are off too (`GetComponentsInChildren<T>(true)`,
// `FindObjectsInactive.Include`: the facts' `"findsOff"`). A game whose code does none of these has none of them.

static node **held_work;
static int held_count, held_capacity;

static void held_push(node *n)
{
    grow((void **)&held_work, &held_capacity, held_count, sizeof *held_work);
    held_work[held_count++] = n;
}

// Keeps an object that is off, or under one that is, in the match, with those above it up to the one that is off
static void held_keep(node *n)
{
    const node *top = NULL; // The highest object that is off, from it up
    for (const node *up = n; up; up = up->parent) {
        if (up->gone) return; // Taken away: in no match, and said as the field is written (put_reference)
        if (saved_off(up)) top = up;
    }
    if (!top) return;
    held_any = held_ever = true;
    held_push(n);
    for (node *up = n; up != top;) {
        up = up->parent;
        if (up->leads) break; // ...and so is every one from it to the top
        up->leads = true;
        held_push(up);
    }
}

static void referenced_set(const reference *r, const bool turned)
{
    if (!r || !r->object || !r->target) return;
    node *n = r->target;
    n->placed |= !turned;
    if (n->referenced) return;
    n->referenced = true;
    if (!active_kept) held_keep(n);
}

// The objects the value of shape `s` at `path` names, through its structs' fields and its lists' elements
static void referenced_form(const project *p, const owned *o, const map_shape *s, const char *path, const bool turned)
{
    if (!s) return;
    char inner[512];
    if (strcmp(s->form, "entity") == 0) {
        referenced_set(listeners_reference(o, get_flat(o, path)), turned);
    } else if (strcmp(s->form, "struct") == 0) {
        if (!worth_a_look(o, s, path)) return;
        for (int i = 0; i < s->field_count; i++) {
            snprintf(inner, sizeof inner, "%s.%s", path, s->fields[i].key);
            referenced_form(p, o, shape_of(p, s->fields[i].shape), inner, turned);
        }
    } else if (strcmp(s->form, "list") == 0 || strcmp(s->form, "array") == 0 || strcmp(s->form, "set") == 0) {
        const map_shape *element = shape_of(p, s->element);
        static const char *const holders[] = {"entity", "struct", "list", "array", "set"};
        bool holds = false;
        for (size_t i = 0; element && i < sizeof holders / sizeof holders[0]; i++) holds |= strcmp(element->form, holders[i]) == 0;
        if (!holds) return; // A mesh's or a terrain's numbers
        const char *items = strcmp(s->form, "set") == 0 ? ".items" : "";
        snprintf(inner, sizeof inner, "%s%s.Array.size", path, items);
        const char *size = get_flat(o, inner);
        long count = size ? strtol(size, NULL, 10) : 0;
        if (s->length > 0 && count > s->length) count = s->length; // An array's own length is all of it that is written
        for (long i = 0; i < count && i < 1000000; i++) {
            snprintf(inner, sizeof inner, "%s%s.Array.data[%ld]", path, items, i);
            referenced_form(p, o, element, inner, turned);
        }
    }
}

// The objects whose methods the Inspector has `f`, a UnityEvent the simulation raises, call, where the simulation does the
// calling (put_listeners), and those it hands them that it keeps. A listener the facts don't have yet counts too: its
// object being in the match is what has it written to be compiled
static void referenced_listeners(const project *p, const owned *o, const map_field *f)
{
    char path[512];
    snprintf(path, sizeof path, "%s.m_PersistentCalls.m_Calls.Array.size", f->key);
    const char *size = get_flat(o, path);
    const long count = size ? strtol(size, NULL, 10) : 0;
    for (long i = 0; i < count && i < 4096; i++) {
        snprintf(path, sizeof path, "%s.m_PersistentCalls.m_Calls.Array.data[%ld]", f->key, i);
        const char *state = listeners_flat(o, path, ".m_CallState"), *mode = listeners_flat(o, path, ".m_Mode");
        const char *method = listeners_flat(o, path, ".m_MethodName");
        if ((state && strtol(state, NULL, 10) == 0) || !method || !method[0]) continue;
        char *type = listeners_type(listeners_flat(o, path, ".m_TargetAssemblyTypeName"));
        const map_component *target = listeners_class(p, type);
        const char *own = o->component->assembly ? o->component->assembly : "";
        if (!target || strcmp(target->assembly ? target->assembly : "", own) != 0) {
            free(type);
            continue;
        }
        referenced_set(listeners_reference(o, listeners_flat(o, path, ".m_Target")), false);
        if (!mode || strtol(mode, NULL, 10) != 2) {
            free(type);
            continue;
        }
        char *argument = listeners_argument(o, path);
        text pair = {0};
        listeners_pair(&pair, o->component, f, type, method, "object", argument);
        const listener_fact *fact = listener_fact_of(own, pair.s);
        if (fact && fact->which > 0 && fact->structure && fact->kept) {
            referenced_set(listeners_reference(o, listeners_flat(o, path, ".m_Arguments.m_ObjectArgument")), false);
        }
        free(pair.s);
        free(argument);
        free(type);
    }
}

// The objects a PurrEntity's listed values name, `@k` its kth reference, outside text (resolve_values)
static void referenced_values(const node *n, const char *values)
{
    char quote = 0;
    for (const char *c = values; *c; c++) {
        if (quote) {
            if (*c == '\\' && c[1]) c++;
            else if (*c == quote) quote = 0;
        } else if (*c == '"' || *c == '\'') {
            quote = *c;
        } else if (*c == '@' && c[1] >= '0' && c[1] <= '9') {
            const long k = strtol(c + 1, NULL, 10);
            if (k < n->ref_count) referenced_set(&n->refs[k], false);
        }
    }
}

// Whether an object is in the match only to be turned on and off, and a canvas's layout places it: a panel in a field the
// simulation asks nothing of but that (the facts' `"turned"`). Its Transform in the file isn't where the layout has it,
// so it has none in the match, and Unity's stays as it is
static bool referenced_unplaced(const node *n)
{
    if (!n->rect || !n->referenced || n->placed || n->purr || physics_entity(n) || physics2d_entity(n)) return false;
    for (int i = 0; i < n->owned_count; i++) {
        if (!n->owned[i].removed && n->owned[i].component->identity) return false;
    }
    return true;
}

static void links_referenced(const node *n, const owned *o); // The objects a link's ends are at (unity_links.inc)

static void referenced_under(const project *p, const node *n)
{
    for (int i = 0; n->purr && i < n->component_count; i++) referenced_values(n, n->components[i].values);
    for (int i = 0; i < n->owned_count; i++) {
        const owned *o = &n->owned[i];
        if (link_component(o->component)) links_referenced(n, o);
        if (o->removed || !o->ref_count || physics_component(o->component)) continue;
        const unity_component_rules *rules = unity_rules_of(&p->mappings, o->component->name);
        if (rules && rules->hidden) continue;
        for (int k = 0; k < o->component->field_count; k++) {
            const map_field *f = &o->component->fields[k];
            if (unity_field_hidden(rules, f->name)) continue;
            if (f->listeners) referenced_listeners(p, o, f);
            else referenced_form(p, o, shape_of(p, f->shape), f->key, f->turned);
        }
    }
    for (int i = 0; i < n->child_count; i++) {
        if (in_match(n->children[i])) referenced_under(p, n->children[i]);
    }
}

// Goes through the fields of the objects that came in, and of those that come in for them
static void held_drain(const project *p)
{
    while (held_count > 0) referenced_under(p, held_work[--held_count]);
}

// Marks the objects from `n` down that are off, or under one that is (`off`), and that the code's searches find. True where
// it marked one: another may be found under that one
static bool found_under(node *n, bool off)
{
    if (n->gone) return false;
    off = off || saved_off(n);
    bool marked = false;
    if (off && !n->found && !n->referenced && ((off_found && entity_itself(n)) || children_entity(n) || on_path(n, true))) {
        n->found = marked = true;
        held_keep(n);
    }
    for (int i = 0; i < n->child_count; i++) marked |= found_under(n->children[i], off);
    return marked;
}

// Marks the objects of an asset, expanded, that its own simulated objects' fields are set to, and the ones that are off
// that the code finds: before anything asks which are entities (write_prefab). A prefab's one root is in the match whether
// or not it was saved on.
static void referenced_mark(const project *p, const asset *a, node **roots, const int count)
{
    held_any = false;
    held_root = count == 1 && ends_with(a->path, ".prefab") ? roots[0] : NULL;
    for (int i = 0; i < count; i++) {
        if (roots[i] == held_root || in_match(roots[i])) referenced_under(p, roots[i]);
    }
    held_drain(p);
    if (!active_kept) {
        bool found = held_any;
        held_any = true; // (What an object is under is asked too: in_match)
        for (bool more = true; more; found |= more) {
            more = false;
            for (int i = 0; i < count; i++) more |= found_under(roots[i], false);
            held_drain(p);
        }
        held_any = found;
    }
    free(held_work);
    held_work = NULL;
    held_capacity = 0;
}
