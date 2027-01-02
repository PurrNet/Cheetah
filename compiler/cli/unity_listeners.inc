// The Inspector's listeners of simulated scripts' UnityEvents in the bake.
// Included by unity_assets.c.
//
// A UnityEvent of a simulated class that the simulation's code raises has `"listeners": true` in its facts
// (Lowerer.Identity.Events.Inspector.cs). Its persistent calls, as the Inspector wires them in a scene or a prefab, are
// read with the object's other fields (a shape of the bake's own, listeners_shape, so a prefab instance's changes of
// them are read as any field's), and each one that calls a method of a simulated class of the publisher's assembly is
// a pair: `Health.onDeath -> GameManager.GameOver void`, the publisher's class and field, the target's class and
// method, and how it is called (void, dynamic, int, float, string, bool, or object and the object's type).
//
// - The pairs of the publishers whose scripts are in one folder are that folder's `PurrListeners.g.cs`, comments
//   alone, which Unity compiles into the publishers' assembly and no other: the lowering makes each pair a case of
//   the event's raise and lists it in the facts (`"listeners"`: its case, the struct of its list, the field that
//   keeps its argument, or why the simulation doesn't call it).
// - Each object's calls are written into its field's list, in the Inspector's order, as the facts number them:
//   `onHit = [PurrHeard_Health_onHit { who = Boss, which = 6, points6 = 100 }]`, before what code adds as it runs.
// - The editor's build writes a folder's file again where the scenes and prefabs wire other pairs than it lists (or
//   takes it away where none are left), and says each change in a line Unity's Console shows; Unity compiles it, the
//   facts change, and the next build writes the calls. A batch run (`--batch`) writes nothing: a file that is out of
//   date is an error, as is, in a player's build, a call the facts don't have yet. Anything else that reads the
//   assets (purr schedule, the tests) writes and says nothing of the files unless it asks (unity_assets_set_listeners).
// - What isn't compiled is said where it is, and not failed: a call that's off (Unity's Off), one with no object or
//   no method (Unity calls nothing), one the facts say the simulation doesn't call (a [Command], a method the
//   simulation runs itself), one of a simulated class of another assembly. A call of Unity's own (a GameObject's
//   SetActive) or of a plain MonoBehaviour stays Unity's, called on each machine as the raise's shown line plays.
//
// None of this runs for a project with no such UnityEvent: nothing is read or written.

#define LISTENERS_FILE "PurrListeners.g.cs"
#define LISTENERS_WRITTEN "Library/Purr/listeners.txt" // What the editor's last build wrote, for the package to import

static bool listeners_write;  // The editor's build: a file out of date is written again
static bool listeners_held;   // A batch run: a file out of date is an error
static bool listeners_strict; // ...and a player's build: a call the facts don't have yet is an error

void unity_assets_set_listeners(const bool write, const bool held, const bool strict)
{
    listeners_write = write;
    listeners_held = held;
    listeners_strict = strict;
}

// A pair an assembly's facts list: its case (0 for none), its list's struct, the field that keeps its argument, or
// why the simulation doesn't call it
typedef struct listener_fact {
    char *assembly;
    char *pair;
    int which;
    char *structure, *kept, *refused;
} listener_fact;

// A pair the scenes and prefabs wire: the publisher's assembly and script folder (Assets/Scripts/), and where it was
// first seen
typedef struct listener_wired {
    char *assembly;
    char *folder;
    char *pair;
    char *where;
    char *object;
} listener_wired;

static listener_fact *listener_facts;
static int listener_fact_count, listener_fact_capacity;
static listener_wired *listeners_wired;
static int listeners_wired_count, listeners_wired_capacity;
static int listeners_shape_at = -1; // The shape of a UnityEvent's YAML, made at the first

static void listeners_reset(void)
{
    for (int i = 0; i < listener_fact_count; i++) {
        free(listener_facts[i].assembly);
        free(listener_facts[i].pair);
        free(listener_facts[i].structure);
        free(listener_facts[i].kept);
        free(listener_facts[i].refused);
    }
    free(listener_facts);
    listener_facts = NULL;
    listener_fact_count = listener_fact_capacity = 0;
    for (int i = 0; i < listeners_wired_count; i++) {
        free(listeners_wired[i].assembly);
        free(listeners_wired[i].folder);
        free(listeners_wired[i].pair);
        free(listeners_wired[i].where);
        free(listeners_wired[i].object);
    }
    free(listeners_wired);
    listeners_wired = NULL;
    listeners_wired_count = listeners_wired_capacity = 0;
    listeners_shape_at = -1;
}

// An assembly's facts' "listeners"
static void listeners_read(const json *facts)
{
    const json *listed = json_get(facts, "listeners");
    const char *assembly = json_str(json_get(facts, "assembly"));
    for (int i = 0; assembly && listed && listed->kind == JSON_ARRAY && i < listed->count; i++) {
        const json *j = listed->items[i];
        const char *pair = json_str(json_get(j, "pair"));
        if (!pair) continue;
        grow((void **)&listener_facts, &listener_fact_capacity, listener_fact_count, sizeof *listener_facts);
        listener_fact *f = &listener_facts[listener_fact_count++];
        f->assembly = dup(assembly);
        f->pair = dup(pair);
        f->which = json_int(json_get(j, "which"), 0);
        f->structure = json_dup(j, "struct");
        f->kept = json_dup(j, "kept");
        f->refused = json_dup(j, "refused");
    }
}

static const listener_fact *listener_fact_of(const char *assembly, const char *pair)
{
    for (int i = 0; i < listener_fact_count; i++) {
        if (strcmp(listener_facts[i].assembly, assembly) == 0 && strcmp(listener_facts[i].pair, pair) == 0) return &listener_facts[i];
    }
    return NULL;
}

static int listeners_add_shape(project *p, const char *form, const char *type, const int element, map_field *fields, const int field_count)
{
    p->shapes = realloc(p->shapes, sizeof *p->shapes * (size_t)(p->shape_count + 1));
    if (!p->shapes) abort();
    p->shapes[p->shape_count] = (map_shape){.form = dup(form), .type = dup(type), .element = element, .fields = fields, .field_count = field_count};
    return p->shape_count++;
}

static map_field listeners_field(const char *key, const int shape)
{
    return (map_field){dup(key), dup(key), shape, NULL, 0, NULL, 0, NULL, NULL, NULL, NULL, false, false, false, false, NULL, NULL};
}

// What Unity saves of a UnityEvent, as the bake reads it: m_PersistentCalls.m_Calls, each call's object (an entity's
// reference), its class and method, its mode, its arguments and its state
static int listeners_shape(project *p)
{
    if (listeners_shape_at >= 0) return listeners_shape_at;
    const int whole = listeners_add_shape(p, "number", "int", -1, NULL, 0);
    const int real = listeners_add_shape(p, "number", "float", -1, NULL, 0);
    const int words = listeners_add_shape(p, "string", "string", -1, NULL, 0);
    const int object = listeners_add_shape(p, "entity", "Entity", -1, NULL, 0);
    map_field *arguments = grab(sizeof *arguments * 6);
    arguments[0] = listeners_field("m_ObjectArgument", object);
    arguments[1] = listeners_field("m_ObjectArgumentAssemblyTypeName", words);
    arguments[2] = listeners_field("m_IntArgument", whole);
    arguments[3] = listeners_field("m_FloatArgument", real);
    arguments[4] = listeners_field("m_StringArgument", words);
    arguments[5] = listeners_field("m_BoolArgument", whole);
    const int argued = listeners_add_shape(p, "struct", "", -1, arguments, 6);
    map_field *call = grab(sizeof *call * 6);
    call[0] = listeners_field("m_Target", object);
    call[1] = listeners_field("m_TargetAssemblyTypeName", words);
    call[2] = listeners_field("m_MethodName", words);
    call[3] = listeners_field("m_Mode", whole);
    call[4] = listeners_field("m_Arguments", argued);
    call[5] = listeners_field("m_CallState", whole);
    const int one = listeners_add_shape(p, "struct", "", -1, call, 6);
    const int calls = listeners_add_shape(p, "list", "", one, NULL, 0);
    map_field *persistent = grab(sizeof *persistent);
    persistent[0] = listeners_field("m_Calls", calls);
    const int kept = listeners_add_shape(p, "struct", "", -1, persistent, 1);
    map_field *event = grab(sizeof *event);
    event[0] = listeners_field("m_PersistentCalls", kept);
    listeners_shape_at = listeners_add_shape(p, "struct", "", -1, event, 1);
    return listeners_shape_at;
}

// A type as Unity saves it, "Game.Manager, Assembly-CSharp", without its assembly (malloc'd)
static char *listeners_type(const char *saved)
{
    const char *comma = saved ? strchr(saved, ',') : NULL;
    const size_t n = saved ? (comma ? (size_t)(comma - saved) : strlen(saved)) : 0;
    char *type = grab(n + 1);
    if (n) memcpy(type, saved, n);
    while (n && (type[strlen(type) - 1] == ' ')) type[strlen(type) - 1] = '\0';
    return type;
}

// The folder of a script in Assets ("Assets/Scripts/" for Assets/Scripts/Health.cs), malloc'd; NULL for one elsewhere
static char *listeners_folder(const char *file)
{
    if (!file || strncmp(file, "Assets/", 7) != 0) return NULL;
    const char *slash = strrchr(file, '/');
    const size_t n = (size_t)(slash - file) + 1;
    char *folder = grab(n + 1);
    memcpy(folder, file, n);
    return folder;
}

static const map_component *listeners_class(const project *p, const char *type)
{
    for (int i = 0; type[0] && i < p->component_count; i++) {
        if (p->components[i].identity && p->components[i].class_name && strcmp(p->components[i].class_name, type) == 0) return &p->components[i];
    }
    return NULL;
}

static void listeners_wire(const char *assembly, const char *folder, const char *pair, const emitter *e, const node *n)
{
    for (int i = 0; i < listeners_wired_count; i++) {
        if (strcmp(listeners_wired[i].folder, folder) == 0 && strcmp(listeners_wired[i].pair, pair) == 0) return;
    }
    grow((void **)&listeners_wired, &listeners_wired_capacity, listeners_wired_count, sizeof *listeners_wired);
    listeners_wired[listeners_wired_count++] = (listener_wired){dup(assembly), dup(folder), dup(pair), dup(e->file->local), object_said(e, n)};
}

// One call's flat at `call` (`onHit.m_PersistentCalls.m_Calls.Array.data[2]`) and `rest`
static const char *listeners_flat(const owned *o, const char *call, const char *rest)
{
    char path[640];
    snprintf(path, sizeof path, "%s%s", call, rest);
    return get_flat(o, path);
}

static const reference *listeners_reference(const owned *o, const char *v)
{
    const long k = v && v[0] == '@' ? strtol(v + 1, NULL, 10) : -1;
    return k >= 0 && k < o->ref_count ? &o->refs[k] : NULL;
}

// The type of the object a call hands its method, as Unity saved it (malloc'd)
static char *listeners_argument(const owned *o, const char *call)
{
    char *argument = listeners_type(listeners_flat(o, call, ".m_Arguments.m_ObjectArgumentAssemblyTypeName"));
    if (argument[0]) return argument;
    free(argument);
    return dup("UnityEngine.Object");
}

// A call as the facts name it (listener_fact's `pair`)
static void listeners_pair(text *pair, const map_component *publisher, const map_field *f, const char *type, const char *method,
                           const char *mode, const char *argument)
{
    putf(pair, "%s.%s -> %s.%s %s%s%s", publisher->class_name, f->key, type, method, mode, argument ? " " : "", argument ? argument : "");
}

// The value of field `f` of `o`, a UnityEvent the simulation raises: its listeners the facts number, each with its
// object and its argument. False where it has none (its list starts empty).
static bool put_listeners(emitter *e, const node *n, const owned *o, const map_field *f, text *t)
{
    char size_path[512];
    snprintf(size_path, sizeof size_path, "%s.m_PersistentCalls.m_Calls.Array.size", f->key);
    const char *size = get_flat(o, size_path);
    const long count = size ? strtol(size, NULL, 10) : 0;
    if (count <= 0) return false;
    const map_component *publisher = o->component;
    const char *assembly = publisher->assembly ? publisher->assembly : "";
    char *folder = listeners_folder(publisher->file);
    char *object = NULL;
    bool any = false;
    for (long i = 0; i < count && i < 4096; i++) {
        char call[512];
        snprintf(call, sizeof call, "%s.m_PersistentCalls.m_Calls.Array.data[%ld]", f->key, i);
        const char *state = listeners_flat(o, call, ".m_CallState");
        const char *method = listeners_flat(o, call, ".m_MethodName");
        if ((state && strtol(state, NULL, 10) == 0) || !method || !method[0]) continue; // Off, or no function: Unity calls nothing
        char *type = listeners_type(listeners_flat(o, call, ".m_TargetAssemblyTypeName"));
        const map_component *target = listeners_class(e->p, type);
        if (!target) { // Unity's own, or a plain MonoBehaviour's: Unity's, called as the raise's shown line plays
            free(type);
            continue;
        }
        if (!object) object = object_said(e, n);
        const char *mode_number = listeners_flat(o, call, ".m_Mode");
        static const char *const modes[] = {"dynamic", "void", "object", "int", "float", "string", "bool"};
        const long m = mode_number ? strtol(mode_number, NULL, 10) : 1;
        const char *mode = m >= 0 && m <= 6 ? modes[m] : "void";
        char *argument = m == 2 ? listeners_argument(o, call) : NULL;
        text pair = {0};
        listeners_pair(&pair, publisher, f, type, method, mode, argument);
        const reference *r = listeners_reference(o, listeners_flat(o, call, ".m_Target"));
        const char *other = target->assembly ? target->assembly : "";
        if (strcmp(other, assembly) != 0) {
            say_warning_at(e->file->local, 0, 0,
                           "%s's %s.%s calls `%s.%s` in the Inspector, which is in another assembly (%s), so it runs "
                           "on each machine outside the simulation. Move `%s` into %s", object, publisher->name, f->key,
                           type, method, other, target->name, assembly);
        } else if (r && r->object && r->target && !entity_here(e, r->target)) {
            say_warning_at(e->file->local, 0, 0,
                           "%s's %s.%s calls `%s.%s` in the Inspector on an object removed from its prefab "
                           "instance, so it isn't called. Restore the object, or remove the listener", object,
                           publisher->name, f->key, type, method);
        } else if (!r || !r->object || !r->target) {
            say_warning_at(e->file->local, 0, 0,
                           "%s's %s.%s calls `%s.%s` in the Inspector on a missing object, so nothing is called. Pick "
                           "the object again, or remove the listener", object, publisher->name, f->key, type, method);
        } else if (!folder) {
            say_warning_at(e->file->local, 0, 0,
                           "%s's %s.%s calls `%s.%s` in the Inspector, but `%s`'s script (%s) isn't in Assets, so "
                           "it runs on each machine outside the simulation. Move the script into Assets", object,
                           publisher->name, f->key, type, method, publisher->name, publisher->file);
        } else {
            listeners_wire(assembly, folder, pair.s, e, n);
            const listener_fact *fact = listener_fact_of(assembly, pair.s);
            if (fact && fact->which > 0 && fact->structure) {
                text entry = {0};
                putf(&entry, "%s { who = ", fact->structure);
                put_reference(e, n, r, -1, NULL, &entry);
                putf(&entry, ", which = %d", fact->which);
                // The argument the Inspector gives it, kept per object
                text value = {0};
                puts_(&value, "");
                if (fact->kept && m == 3) put_number(&value, listeners_flat(o, call, ".m_Arguments.m_IntArgument"));
                else if (fact->kept && m == 4) put_number(&value, listeners_flat(o, call, ".m_Arguments.m_FloatArgument"));
                else if (fact->kept && m == 5) {
                    const char *words = listeners_flat(o, call, ".m_Arguments.m_StringArgument");
                    put_string(&value, words ? words : "");
                } else if (fact->kept && m == 6) {
                    const char *on = listeners_flat(o, call, ".m_Arguments.m_BoolArgument");
                    puts_(&value, on && strtol(on, NULL, 10) ? "true" : "false");
                } else if (fact->kept && m == 2) {
                    text who = {0};
                    putf(&who, "%s's %s.%s listener `%s.%s`'s object", object, publisher->name, f->key, type, method);
                    put_reference(e, n, listeners_reference(o, listeners_flat(o, call, ".m_Arguments.m_ObjectArgument")), -1, who.s, &value);
                    free(who.s);
                }
                if (fact->kept && value.n) putf(&entry, ", %s = %s", fact->kept, value.s);
                free(value.s);
                puts_(&entry, " }");
                putf(t, "%s%s", any ? ", " : "[", entry.s);
                any = true;
                free(entry.s);
            } else if (fact && fact->refused) {
                say_warning_at(e->file->local, 0, 0, "%s: %s", object, fact->refused);
            }
            // (One the facts don't have is the file's to list and Unity's to compile: listeners_settle says so)
        }
        free(pair.s);
        free(argument);
        free(type);
    }
    if (any) puts_(t, "]");
    free(object);
    free(folder);
    return any;
}

static int listeners_compare(const void *a, const void *b)
{
    const listener_wired *x = a, *y = b;
    const int folder = strcmp(x->folder, y->folder);
    return folder ? folder : strcmp(x->pair, y->pair);
}

// Whether a file's lines list `pair` (`// <pair>`)
static bool listeners_lists(const char *body, const char *pair)
{
    const size_t n = strlen(pair);
    for (const char *at = body; at && (at = strstr(at, pair)) != NULL; at += n) {
        const bool starts = at >= body + 3 && strncmp(at - 3, "// ", 3) == 0 && (at == body + 3 || at[-4] == '\n');
        const bool ends = at[n] == '\n' || at[n] == '\r' || at[n] == '\0';
        if (starts && ends) return true;
    }
    return false;
}

// The text of a folder's file, from its pairs wired[from..to)
static char *listeners_text(const int from, const int to)
{
    text t = {0};
    puts_(&t, "// The listeners the Inspector wires to the UnityEvents of this folder's simulated scripts, which the simulation calls\n"
              "// in the match. Purr's package for Unity writes this file from the scenes and the prefabs, and the build checks it\n"
              "// against them: commit it with them, and don't edit it.\n"
              "//\n");
    for (int i = from; i < to; i++) putf(&t, "// %s\n", listeners_wired[i].pair);
    return t.s;
}

// A pair's publisher and target as a line says them: "`Health.onDeath`" and "`GameManager.GameOver`"
static void listeners_said(const char *pair, text *publisher, text *target)
{
    const char *arrow = strstr(pair, " -> ");
    if (!arrow) return;
    putf(publisher, "`%.*s`", (int)(arrow - pair), pair);
    const char *method = arrow + 4, *space = strchr(method, ' ');
    putf(target, "`%.*s`", space ? (int)(space - method) : (int)strlen(method), method);
}

// The folders' files held to the scenes and the prefabs, once every asset is written: in the editor's build written
// again where they differ, with a line for each change; in a batch run an error. And in a player's build, a pair the
// facts don't have yet is an error; in the editor's, a warning until Unity compiles the file.
static void listeners_settle(project *p)
{
    if (!listeners_write && !listeners_held) return;
    // The folders: each with a pair wired, and each of a publisher's script whose UnityEvent the simulation raises,
    // where a file may list pairs no longer wired
    char **folders = NULL;
    int folder_count = 0, folder_capacity = 0;
    for (int i = 0; i < p->component_count; i++) {
        const map_component *c = &p->components[i];
        bool raised = false;
        for (int k = 0; c->identity && k < c->field_count; k++) raised = raised || c->fields[k].listeners;
        char *folder = raised ? listeners_folder(c->file) : NULL;
        for (int k = 0; folder && k < folder_count; k++) {
            if (strcmp(folders[k], folder) == 0) {
                free(folder);
                folder = NULL;
            }
        }
        if (!folder) continue;
        grow((void **)&folders, &folder_capacity, folder_count, sizeof *folders);
        folders[folder_count++] = folder;
    }
    if (!folder_count) return;
    if (listeners_wired_count) qsort(listeners_wired, (size_t)listeners_wired_count, sizeof *listeners_wired, listeners_compare);
    text written = {0};
    for (int k = 0; k < folder_count; k++) {
        int from = 0;
        while (from < listeners_wired_count && strcmp(listeners_wired[from].folder, folders[k]) != 0) from++;
        int to = from;
        while (to < listeners_wired_count && strcmp(listeners_wired[to].folder, folders[k]) == 0) to++;
        text local = {0}, path = {0};
        putf(&local, "%s%s", folders[k], LISTENERS_FILE);
        put(&path, p->assets, p->project_length);
        puts_(&path, local.s);
        size_t size = 0;
        char *now = disk_read(path.s, &size);
        char *wanted = to > from ? listeners_text(from, to) : NULL;
        // Its pairs, against the scenes' and the prefabs' (the header aside)
        text added = {0}, gone = {0};
        for (int i = from; i < to; i++) {
            if (now && listeners_lists(now, listeners_wired[i].pair)) continue;
            putf(&added, "%s`%s` (wired in %s, %s)", added.n ? "; " : "", listeners_wired[i].pair, listeners_wired[i].where, listeners_wired[i].object);
        }
        for (const char *line = now; line && *line;) {
            const char *end = strchr(line, '\n');
            const size_t n = end ? (size_t)(end - line) : strlen(line);
            char *pair = grab(n + 1);
            memcpy(pair, line, n);
            if (n && pair[n - 1] == '\r') pair[n - 1] = '\0';
            if (strstr(pair, " -> ") && strncmp(pair, "// ", 3) == 0) {
                bool wired = false;
                for (int i = from; i < to && !wired; i++) wired = strcmp(listeners_wired[i].pair, pair + 3) == 0;
                if (!wired) putf(&gone, "%s`%s`", gone.n ? "; " : "", pair + 3);
            }
            free(pair);
            line = end ? end + 1 : NULL;
        }
        const bool stale = added.n || gone.n || (now && !wanted) || (wanted && !now);
        if (stale && listeners_held) {
            say_error_at(local.s, 0, 0,
                         "this file doesn't match the UnityEvent listeners set in the Inspector (%s%s%s%s%s). Open "
                         "the project in the Unity editor to update it, then commit it", added.n ? "missing: " : "",
                         added.n ? added.s : "", added.n && gone.n ? "; " : "",
                    gone.n ? "no longer used: " : "", gone.n ? gone.s : "");
            p->failed = true;
        } else if (stale && listeners_write) {
            if (wanted ? sys_write_text(path.s, wanted) : sys_remove(path.s)) {
                disk_written(path.s);
                putf(&written, "%s\n", local.s);
                for (int i = from; i < to; i++) {
                    if (now && listeners_lists(now, listeners_wired[i].pair)) continue;
                    text publisher = {0}, target = {0};
                    listeners_said(listeners_wired[i].pair, &publisher, &target);
                    say_info_at(local.s, 0, 0,
                                "%s is now wired to %s in the Inspector. Recompiling the simulation with it",
                                publisher.s ? publisher.s : "", target.s ? target.s : "");
                    free(publisher.s);
                    free(target.s);
                }
                for (const char *line = now; line && *line;) {
                    const char *end = strchr(line, '\n');
                    const size_t n = end ? (size_t)(end - line) : strlen(line);
                    char *pair = grab(n + 1);
                    memcpy(pair, line, n);
                    if (n && pair[n - 1] == '\r') pair[n - 1] = '\0';
                    bool wired = false;
                    for (int i = from; i < to && !wired; i++) wired = strcmp(listeners_wired[i].pair, pair + (n >= 3 ? 3 : 0)) == 0;
                    if (!wired && strstr(pair, " -> ") && strncmp(pair, "// ", 3) == 0) {
                        text publisher = {0}, target = {0};
                        listeners_said(pair + 3, &publisher, &target);
                        say_info_at(local.s, 0, 0,
                                    "%s is no longer wired to %s in the Inspector. Recompiling the simulation without it", publisher.s ? publisher.s : "", target.s ? target.s : "");
                        free(publisher.s);
                        free(target.s);
                    }
                    free(pair);
                    line = end ? end + 1 : NULL;
                }
            } else {
                say_error_at(local.s, 0, 0, "can't write this file, which lists the Inspector's listeners for this folder's "
                             "scripts. Check that the folder is writable");
                p->failed = true;
            }
        }
        // Each pair wired that the facts don't have: Unity hasn't compiled the file that lists it
        for (int i = from; i < to && !(stale && listeners_held); i++) {
            if (listener_fact_of(listeners_wired[i].assembly, listeners_wired[i].pair)) continue;
            text publisher = {0}, target = {0};
            listeners_said(listeners_wired[i].pair, &publisher, &target);
            if (listeners_strict) {
                say_error_at(listeners_wired[i].where, 0, 0,
                             "%s's %s listener %s isn't in the simulation yet. Let Unity compile %s, then build "
                             "again", listeners_wired[i].object, publisher.s ? publisher.s : "",
                             target.s ? target.s : "", local.s);
                p->failed = true;
            } else {
                say_warning_at(listeners_wired[i].where, 0, 0,
                               "%s's %s listener %s isn't in the simulation yet. Until Unity compiles %s, it runs "
                               "on each machine outside the simulation", listeners_wired[i].object,
                               publisher.s ? publisher.s : "", target.s ? target.s : "", local.s);
            }
            free(publisher.s);
            free(target.s);
        }
        free(added.s);
        free(gone.s);
        free(now);
        free(wanted);
        free(local.s);
        free(path.s);
        free(folders[k]);
    }
    free(folders);
    // What was written, for the package to have Unity import it (PurrBuild's GeneratedStamp)
    if (written.n) {
        text path = {0};
        put(&path, p->assets, p->project_length);
        puts_(&path, LISTENERS_WRITTEN);
        sys_write_text(path.s, written.s);
        free(path.s);
    }
    free(written.s);
}
