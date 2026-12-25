// How far the Input System's actions go.
//
// A value the simulation's code reads of an action (`move.ReadValue<Vector2>()`) is a field of the player's input held
// to a constant, `UnityEngine.ActionLimits.<name>`, which the lowering names with the actions it can be
// (compiler/csharp/Lowering/Lowerer.Identity.ActionLimits.cs; "action_limits" in the facts). This writes the constants
// into Unity.purr: 1 where every binding of every one of them stays within it, and the largest float where one doesn't
// (a mouse's movement, a place on the screen, a Scale past 1) or isn't known. So a changed client moves no faster than
// a stick, and nothing honest is cut.
//
// An action is looked for by its name in every .inputactions under Assets: a name two assets have is both. A field the
// Inspector sets is every value any object, asset or prefab override has under that field's name, whatever its class.
// Both can only find too many, which can only take a limit away.
//
// Included by unity_assets.c, whose types and helpers it uses.

typedef struct action_limit {
    char *name;
    char **actions, **fields;
    int action_count, field_count;
} action_limit;

typedef struct action_limits {
    action_limit *items;
    int count;
} action_limits;

// One action of a project's: its map's and its own names, the ID a reference to it is found by, and whether it stays within 1
typedef struct input_action {
    char *map, *name;
    int64_t file_id, old_file_id;
    char guid[33];
    bool within;
} input_action;

typedef struct input_actions {
    input_action *items;
    int count, capacity;
} input_actions;

static char **strings_of(const json *list, int *count)
{
    *count = 0;
    const int most = list && list->kind == JSON_ARRAY ? list->count : 0;
    char **out = grab(sizeof *out * (size_t)(most + 1));
    for (int i = 0; i < most; i++) {
        const char *s = json_str(list->items[i]);
        if (s) out[(*count)++] = dup(s);
    }
    return out;
}

// One assembly's limits, after those of the assemblies before it: a name two have is of the same actions
static void action_limits_read(project *p, const json *facts)
{
    const json *limits = json_get(facts, "action_limits");
    if (!limits || limits->kind != JSON_ARRAY || !limits->count) return;
    if (!p->action_limits) p->action_limits = grab(sizeof *p->action_limits);
    action_limits *all = p->action_limits;
    for (int i = 0; i < limits->count; i++) {
        const char *name = json_str(json_get(limits->items[i], "name"));
        bool had = !name;
        for (int k = 0; k < all->count && !had; k++) had = strcmp(all->items[k].name, name) == 0;
        if (had) continue;
        all->items = realloc(all->items, sizeof *all->items * (size_t)(all->count + 1));
        if (!all->items) abort();
        action_limit *a = &all->items[all->count++];
        a->name = dup(name);
        a->actions = strings_of(json_get(limits->items[i], "actions"), &a->action_count);
        a->fields = strings_of(json_get(limits->items[i], "fields"), &a->field_count);
    }
}

static void action_limits_free(project *p)
{
    action_limits *all = p->action_limits;
    if (!all) return;
    for (int i = 0; i < all->count; i++) {
        action_limit *a = &all->items[i];
        for (int k = 0; k < a->action_count; k++) free(a->actions[k]);
        for (int k = 0; k < a->field_count; k++) free(a->fields[k]);
        free(a->actions);
        free(a->fields);
        free(a->name);
    }
    free(all->items);
    free(all);
    p->action_limits = NULL;
}

// ---- What a binding gives ----

static bool same_word(const char *s, const size_t n, const char *word)
{
    if (strlen(word) != n) return false;
    for (size_t i = 0; i < n; i++) {
        if (tolower((unsigned char)s[i]) != tolower((unsigned char)word[i])) return false;
    }
    return true;
}

static bool one_of(const char *s, const size_t n, const char *const *words, const int count)
{
    for (int i = 0; i < count; i++) {
        if (same_word(s, n, words[i])) return true;
    }
    return false;
}
#define ONE_OF(s, n, words) one_of(s, n, words, (int)(sizeof(words) / sizeof *(words)))

static bool ends_word(const char *s, const size_t n, const char *end)
{
    const size_t m = strlen(end);
    return n >= m && same_word(s + n - m, m, end);
}

// Whether a control never says a number past 1: `<Gamepad>/leftStick`, `<Keyboard>/w`, `<Mouse>/leftButton`. A device or
// a control not known here isn't said to.
static bool control_within(const char *path)
{
    static const char *const whole[] = {"Keyboard", "Gamepad", "XInputController", "XInputControllerWindows", "XInputControllerMacOS",
        "XboxOneGamepadMacOSWireless", "XboxGamepadMacOS", "DualShockGamepad", "DualShock3GamepadHID", "DualShock4GamepadHID", "DualSenseGamepadHID",
        "DualShock4GamepadiOS", "DualShock4GamepadAndroid", "XboxOneGamepadiOS", "XboxOneGamepadAndroid", "iOSGameController", "AndroidGamepad",
        "AndroidGamepadWithDpadAxes", "AndroidGamepadWithDpadButtons", "SwitchProControllerHID", "NPad", "WebGLGamepad", "PS5DualSenseGamepad",
        "PS4DualShockGamepad", "Joystick"};
    static const char *const usages[] = {"{Primary2DMotion}", "{Primary2DAxis}", "{Secondary2DAxis}", "{Submit}", "{Cancel}", "{Back}",
        "{Forward}", "{Menu}", "{PrimaryAction}", "{SecondaryAction}", "{PrimaryTrigger}", "{SecondaryTrigger}", "{TriggerButton}", "{Trigger}", "{Grip}",
        "{GripButton}", "{PrimaryButton}", "{SecondaryButton}", "{MenuButton}", "{Primary2DAxisClick}", "{Primary2DAxisTouch}",
        "{Modifier}", "{Hatswitch}"};
    static const char *const tracked[] = {"thumbstick", "joystick", "trackpad", "touchpad", "trigger", "grip", "squeeze", "primary2DAxis", "secondary2DAxis"};
    static const char *const pressed[] = {"tap", "press", "tip", "eraser", "pressure", "inRange", "indirectTouch"};
    if (*path == '/') path++; // `/Keyboard/w`, one device by its name
    const char *slash = strchr(path, '/');
    if (!slash || !slash[1]) return false;
    // The device: `<XRController>{LeftHand}`, `<Gamepad>`, `Keyboard`, `*`
    const char *device = path, *control = slash + 1;
    size_t n = (size_t)(slash - path);
    if (*device == '<') {
        const char *end = memchr(device, '>', n);
        if (!end) return false;
        device++;
        n = (size_t)(end - device);
    }
    const char *last = strrchr(control, '/');
    last = last ? last + 1 : control;
    const size_t m = strlen(last);
    if (ONE_OF(device, n, whole)) return true;
    // A button of any device, and what every device calls one thing by. ({Secondary2DMotion} is a mouse's movement too)
    if (ends_word(last, m, "Button") || ends_word(last, m, "Pressed") || ends_word(last, m, "Touched") || ends_word(last, m, "Clicked") || ONE_OF(last, m, usages)) return true;
    if (same_word(device, n, "Mouse") || same_word(device, n, "Pen") || same_word(device, n, "Touchscreen") || same_word(device, n, "Pointer")) return ONE_OF(last, m, pressed);
    // A tracked controller's stick and triggers, or one part of a stick (`thumbstick/x`), and not where it is
    const char *first_end = strchr(control, '/');
    return ONE_OF(control, first_end ? (size_t)(first_end - control) : strlen(control), tracked);
}

// The number a processor or a composite is given by name: `Scale(factor=2)`; `otherwise` where it isn't given
static double given_number(const char *from, const char *end, const char *name, const double otherwise)
{
    const size_t n = strlen(name);
    for (const char *at = from; at < end; at++) {
        if ((size_t)(end - at) <= n || !same_word(at, n, name) || (at > from && isalnum((unsigned char)at[-1]))) continue;
        const char *value = at + n;
        while (value < end && *value == ' ') value++;
        if (value < end && *value == '=') return strtod(value + 1, NULL);
    }
    return otherwise;
}

// Whether a value within 1 (or not, `within`) is after `processors`, in their order: `invert,scale(factor=0.5)`
static bool processed_within(const char *processors, bool within)
{
    static const char *const keep[] = {"Invert", "InvertVector2", "InvertVector3", "AxisDeadzone", "StickDeadzone"};
    static const char *const unit[] = {"NormalizeVector2", "NormalizeVector3"};
    for (const char *at = processors ? processors : ""; *at;) {
        while (*at == ' ' || *at == ',' || *at == ';') at++;
        const char *name = at;
        while (*at && *at != '(' && *at != ',' && *at != ';') at++;
        size_t n = (size_t)(at - name);
        while (n && name[n - 1] == ' ') n--;
        const char *from = at, *end = at;
        if (*at == '(') {
            from = at + 1;
            end = strchr(at, ')');
            if (!end) return false;
            at = end + 1;
        }
        if (!n || ONE_OF(name, n, keep)) continue;
        if (ONE_OF(name, n, unit)) within = true;
        else if (same_word(name, n, "Clamp")) within = within || (fabs(given_number(from, end, "min", 0)) <= 1 && fabs(given_number(from, end, "max", 0)) <= 1);
        else if (same_word(name, n, "Scale")) within = within && fabs(given_number(from, end, "factor", 1)) <= 1;
        else if (same_word(name, n, "ScaleVector2") || same_word(name, n, "ScaleVector3"))
            within = within && fabs(given_number(from, end, "x", 1)) <= 1 && fabs(given_number(from, end, "y", 1)) <= 1 && fabs(given_number(from, end, "z", 1)) <= 1;
        else within = false; // One of the game's own, or a Normalize, which leaves what is past its range past 1
    }
    return within;
}

// Whether a composite gives nothing past 1 of parts that don't: `2DVector(mode=2)`, `1DAxis(minValue=0,maxValue=2)`
static bool composite_in(const char *path)
{
    static const char *const known[] = {"2DVector", "3DVector", "Dpad", "OneModifier", "TwoModifiers", "ButtonWithOneModifier", "ButtonWithTwoModifiers"};
    const char *open = strchr(path, '(');
    const size_t n = open ? (size_t)(open - path) : strlen(path);
    if (ONE_OF(path, n, known)) return true;
    if (!same_word(path, n, "1DAxis") && !same_word(path, n, "Axis")) return false;
    const char *end = open ? open + strlen(open) : path + n;
    return !open || (fabs(given_number(open + 1, end, "minValue", -1)) <= 1 && fabs(given_number(open + 1, end, "maxValue", 1)) <= 1);
}

// A binding and what comes of it so far. A composite's parts follow it
typedef struct bound_so_far {
    bool any, within;
} bound_so_far;

static void take_binding(bound_so_far *b, const char *path, const char *processors, const bool composite)
{
    if (!path || !*path) return; // Not bound
    b->any = b->any || !composite;
    b->within = b->within && processed_within(processors, composite ? composite_in(path) : control_within(path));
}

// ---- The project's actions ----

static uint64_t xx_round(const uint64_t lane, const uint64_t word)
{
    const uint64_t v = lane + word * 0xC2B2AE3D27D4EB4Full;
    return (v << 31 | v >> 33) * 0x9E3779B185EBCA87ull;
}

static uint64_t xx_word(const unsigned char *s, const int bytes)
{
    uint64_t v = 0;
    for (int i = 0; i < bytes; i++) v |= (uint64_t)s[i] << (8 * i);
    return v;
}

// xxHash64, seed 0
static uint64_t xx_hash64(const char *text)
{
    const uint64_t p1 = 0x9E3779B185EBCA87ull, p2 = 0xC2B2AE3D27D4EB4Full, p3 = 0x165667B19E3779F9ull, p4 = 0x85EBCA77C2B2AE63ull, p5 = 0x27D4EB2F165667C5ull;
    const unsigned char *s = (const unsigned char *)text;
    size_t n = strlen(text);
    uint64_t h = p5;
    const uint64_t length = n;
    if (n >= 32) {
        uint64_t v[4] = {p1 + p2, p2, 0, 0 - p1};
        for (; n >= 32; n -= 32, s += 32) {
            for (int i = 0; i < 4; i++) v[i] = xx_round(v[i], xx_word(s + 8 * i, 8));
        }
        h = (v[0] << 1 | v[0] >> 63) + (v[1] << 7 | v[1] >> 57) + (v[2] << 12 | v[2] >> 52) + (v[3] << 18 | v[3] >> 46);
        for (int i = 0; i < 4; i++) h = (h ^ xx_round(0, v[i])) * p1 + p4;
    }
    h += length;
    for (; n >= 8; n -= 8, s += 8) {
        h ^= xx_round(0, xx_word(s, 8));
        h = (h << 27 | h >> 37) * p1 + p4;
    }
    if (n >= 4) {
        h ^= xx_word(s, 4) * p1;
        h = (h << 23 | h >> 41) * p2 + p3;
        n -= 4;
        s += 4;
    }
    for (; n; n--, s++) {
        h ^= *s * p5;
        h = (h << 11 | h >> 53) * p1;
    }
    h = (h ^ h >> 33) * p2;
    h = (h ^ h >> 29) * p3;
    return h ^ h >> 32;
}

// The number Unity gives an object an importer adds to an asset, by the name the importer adds it under: the Input
// System's adds a reference to each action under the action's ID, and one under "Map/Action" as old projects have it
static int64_t imported_id(const char *named)
{
    text t = {0};
    putf(&t, "Type:MonoBehaviour->%s0", named);
    const uint64_t hash = xx_hash64(t.s);
    free(t.s);
    int64_t id;
    memcpy(&id, &hash, sizeof id);
    return id;
}

static const char *word_of(const json *object, const char *key)
{
    const char *s = json_str(json_get(object, key));
    return s ? s : "";
}

static bool is_true(const json *v)
{
    return v && v->kind == JSON_TRUE;
}

static void read_input_actions(void *user, const char *path)
{
    input_actions *all = user;
    size_t size = 0;
    char *body = disk_read(path, &size);
    const char *start = body;
    if (size >= 3 && memcmp(body, "\xEF\xBB\xBF", 3) == 0) {
        start += 3;
        size -= 3;
    }
    const json *asset = body ? json_parse(start, size) : NULL;
    const json *maps = json_get(asset, "maps");
    char *meta = grab(strlen(path) + 6), guid[33] = "";
    strcpy(meta, path);
    strcat(meta, ".meta");
    read_meta_guid(meta, guid);
    free(meta);
    for (int i = 0; maps && maps->kind == JSON_ARRAY && i < maps->count; i++) {
        const json *map = maps->items[i], *actions = json_get(map, "actions"), *bindings = json_get(map, "bindings");
        for (int k = 0; actions && actions->kind == JSON_ARRAY && k < actions->count; k++) {
            const json *action = actions->items[k];
            const char *name = word_of(action, "name"), *id = word_of(action, "id");
            bound_so_far b = {false, true};
            for (int n = 0; bindings && bindings->kind == JSON_ARRAY && n < bindings->count; n++) {
                const json *binding = bindings->items[n];
                const char *of = word_of(binding, "action");
                if (!same_word(of, strlen(of), name) && !(*id && same_word(of, strlen(of), id))) continue;
                take_binding(&b, word_of(binding, "path"), word_of(binding, "processors"), is_true(json_get(binding, "isComposite")));
            }
            // An action with no binding is bound as the game runs, by who knows what
            grow((void **)&all->items, &all->capacity, all->count, sizeof *all->items);
            input_action *a = &all->items[all->count++];
            text old = {0};
            putf(&old, "%s/%s", word_of(map, "name"), name);
            *a = (input_action){dup(word_of(map, "name")), dup(name), imported_id(id), imported_id(old.s), "", b.any && processed_within(word_of(action, "processors"), b.within)};
            memcpy(a->guid, guid, sizeof guid);
            free(old.s);
        }
    }
    if (asset) json_release();
    free(body);
}

// Names compared as the class Unity generates has them: letters and digits alone, and FindAction takes any case
static bool same_name(const char *a, const char *b, const size_t n)
{
    const char *end = b + n;
    for (;;) {
        while (*a && !isalnum((unsigned char)*a) && (unsigned char)*a < 128) a++;
        while (b < end && !isalnum((unsigned char)*b) && (unsigned char)*b < 128) b++;
        if (!*a || b == end) return !*a && b == end;
        if (tolower((unsigned char)*a++) != tolower((unsigned char)*b++)) return false;
    }
}

static void take_named(const input_actions *all, const char *said, bound_so_far *b)
{
    const char *slash = strchr(said, '/');
    const char *name = slash ? slash + 1 : said;
    bool found = false;
    for (int i = 0; i < all->count; i++) {
        const input_action *a = &all->items[i];
        if (!same_name(a->name, name, strlen(name)) || (slash && !same_name(a->map, said, (size_t)(slash - said)))) continue;
        found = true;
        b->within = b->within && a->within;
    }
    b->any = b->any || found;
    b->within = b->within && found; // One no asset has: made in code
}

// ---- What the Inspector sets ----

typedef struct saved_action {
    const input_actions *all;
    const char *key;
    bound_so_far *b;
} saved_action;

static void take_reference(const saved_action *f, const yaml_node *reference)
{
    const char *id = yaml_text(reference, "fileID", "0"), *guid = yaml_text(reference, "guid", "");
    const int64_t number = strtoll(id, NULL, 10);
    if (!number) return; // None
    f->b->any = true;
    for (int i = 0; i < f->all->count; i++) {
        const input_action *a = &f->all->items[i];
        if (strcmp(a->guid, guid) != 0 || (a->file_id != number && a->old_file_id != number)) continue;
        f->b->within = f->b->within && a->within;
        return;
    }
    f->b->within = false; // A package's, or no .inputactions's
}

// `public InputAction fire;`: its own bindings, as Unity saves them
static void take_own_action(const saved_action *f, const yaml_node *action)
{
    const yaml_node *bindings = yaml_get(action, "m_SingletonActionBindings");
    bound_so_far b = {false, true};
    for (int i = 0; bindings && bindings->kind == YAML_SEQ && i < bindings->count; i++) {
        const yaml_node *one = bindings->items[i];
        take_binding(&b, yaml_text(one, "m_Path", ""), yaml_text(one, "m_Processors", ""), (int)yaml_number(one, "m_Flags", 0) & 4);
    }
    if (!b.any) {
        // No binding saved: nothing here, or bound as the game runs
        f->b->within = false;
        return;
    }
    f->b->any = true;
    f->b->within = f->b->within && processed_within(yaml_text(action, "m_Processors", ""), b.within);
}

static void take_saved(const saved_action *f, const yaml_node *value)
{
    if (!value || value->kind != YAML_MAP) return; // Another class's field of the name
    if (yaml_get(value, "m_UseReference")) { // An InputActionProperty
        if (yaml_number(value, "m_UseReference", 0) != 0) take_reference(f, yaml_get(value, "m_Reference"));
        else take_own_action(f, yaml_get(value, "m_Action"));
    } else if (yaml_get(value, "m_SingletonActionBindings")) {
        take_own_action(f, value);
    } else if (yaml_get(value, "fileID")) {
        // (a field of the name that holds something else, an object of the scene's, has no action's asset's guid)
        take_reference(f, value);
    }
}

static void walk_saved(const saved_action *f, const yaml_node *n)
{
    if (!n || (n->kind != YAML_MAP && n->kind != YAML_SEQ)) return;
    if (n->kind == YAML_MAP) {
        // A prefab instance's change: the whole reference, or a part of an action saved in the field
        const char *path = yaml_text(n, "propertyPath", NULL);
        if (path) {
            const size_t length = strlen(f->key);
            for (const char *at = strstr(path, f->key); at; at = strstr(at + 1, f->key)) {
                if ((at != path && at[-1] != '.') || (at[length] && at[length] != '.')) continue;
                const yaml_node *reference = yaml_get(n, "objectReference");
                if (!at[length] || ends_with(path, ".m_Reference")) take_reference(f, reference);
                else f->b->within = false;
            }
        }
    }
    for (int i = 0; i < n->count; i++) {
        if (n->kind == YAML_MAP && strcmp(n->keys[i], f->key) == 0) take_saved(f, n->items[i]);
        walk_saved(f, n->items[i]);
    }
}

typedef struct saved_search {
    project *p;
    const input_actions *all;
    bound_so_far *bounds; // One a limit
} saved_search;

// `key` where a file has it as a field or as a change of one
static bool holds_key(const char *body, const char *key)
{
    const size_t n = strlen(key);
    for (const char *at = strstr(body, key); at; at = strstr(at + 1, key)) {
        if (at > body && (at[-1] == ' ' || at[-1] == '.') && (at[n] == ':' || at[n] == '.' || at[n] == '\n' || at[n] == '\r')) return true;
    }
    return false;
}

// The project's prefabs, scenes and .asset files, SEARCHED_AT_ONCE of them in memory at most, and the text of those that
// have some field
enum { SEARCHED_AT_ONCE = 512 };
typedef struct saved_files {
    const saved_search *search;
    char **paths, **bodies;
    int count, capacity;
    int from, to; // Those read now
} saved_files;

static void add_saved(void *user, const char *path)
{
    saved_files *files = user;
    const project *p = files->search->p;
    const asset a = {.path = (char *)(uintptr_t)path, .local = (char *)(uintptr_t)local_path(p, path)};
    char *copy = unsaved_path_of(p, &a); // Where the editor's copy of a scene not saved yet would be
    if (copy && !disk_exists(copy)) {
        free(copy);
        copy = NULL;
    }
    grow((void **)&files->paths, &files->capacity, files->count, sizeof *files->paths);
    files->paths[files->count++] = copy ? copy : dup(path);
}

// On any thread, once they're noted
static void read_saved(void *user)
{
    const file_lane *lane = user;
    const saved_files *files = lane->user;
    const action_limits *limits = files->search->p->action_limits;
    for (int at = files->from + lane->first; at < files->to; at += lane->stride) {
        char *body = disk_read_noted(files->paths[at], NULL);
        bool holds = false;
        for (int i = 0; body && i < limits->count && !holds; i++) {
            for (int k = 0; k < limits->items[i].field_count && !holds; k++) {
                holds = files->search->bounds[i].within && holds_key(body, limits->items[i].fields[k]);
            }
        }
        if (holds) files->bodies[at - files->from] = body;
        else free(body);
    }
}

static void search_saved(const saved_search *s, const char *body)
{
    yaml_file file;
    bool read = false, tried = false;
    const action_limits *limits = s->p->action_limits;
    for (int i = 0; i < limits->count; i++) {
        for (int k = 0; k < limits->items[i].field_count; k++) {
            const char *key = limits->items[i].fields[k];
            if (!s->bounds[i].within || !holds_key(body, key)) continue;
            if (!tried) {
                memset(&file, 0, sizeof file);
                read = yaml_read(body, &file);
                tried = true;
            }
            const saved_action f = {s->all, key, &s->bounds[i]};
            for (int d = 0; read && d < file.count; d++) walk_saved(&f, file.documents[d].body);
        }
    }
    if (tried) yaml_free(&file);
}

static void search_all_saved(const saved_search *s)
{
    static const char *const kinds[] = {".prefab", ".unity", ".asset"};
    char *bodies[SEARCHED_AT_ONCE] = {0};
    saved_files files = {.search = s, .bodies = bodies};
    for (int i = 0; i < 3; i++) disk_find(s->p->assets, kinds[i], add_saved, &files);
    text untitled = {0}; // ...and the editor's scene that has no file yet
    put(&untitled, s->p->assets, s->p->project_length);
    puts_(&untitled, UNITY_UNSAVED_FOLDER UNITY_UNTITLED_SCENE);
    if (s->p->has_unsaved && disk_exists(untitled.s)) add_saved(&files, untitled.s);
    free(untitled.s);
    for (; files.from < files.count; files.from = files.to) {
        files.to = files.count - files.from > SEARCHED_AT_ONCE ? files.from + SEARCHED_AT_ONCE : files.count;
        for (int i = files.from; i < files.to; i++) disk_note(files.paths[i]);
        read_in_parallel(files.to - files.from, read_saved, &files);
        for (int i = files.from; i < files.to; i++) {
            char *body = bodies[i - files.from];
            bodies[i - files.from] = NULL;
            if (body) search_saved(s, body);
            free(body);
            free(files.paths[i]);
        }
    }
    free(files.paths);
}

// The constants, in their names' order, after `before` (or NULL), which this frees
static char *action_limits_declarations(project *p, char *before)
{
    const action_limits *limits = p->action_limits;
    if (!limits || !limits->count) return before;
    input_actions all = {0};
    disk_find(p->assets, ".inputactions", read_input_actions, &all);
    bound_so_far *bounds = grab(sizeof *bounds * (size_t)limits->count);
    bool saved = false;
    for (int i = 0; i < limits->count; i++) {
        bounds[i] = (bound_so_far){false, true};
        for (int k = 0; k < limits->items[i].action_count; k++) take_named(&all, limits->items[i].actions[k], &bounds[i]);
        saved = saved || (limits->items[i].field_count && bounds[i].within);
    }
    if (saved) { // Only the games that set an action in the Inspector have every file looked through
        search_all_saved(&(saved_search){p, &all, bounds});
    }
    int *order = grab(sizeof *order * (size_t)limits->count);
    for (int i = 0; i < limits->count; i++) {
        int at = i;
        for (; at > 0 && strcmp(limits->items[order[at - 1]].name, limits->items[i].name) > 0; at--) order[at] = order[at - 1];
        order[at] = i;
    }
    text t = {0};
    puts_(&t, before ? before : "");
    if (t.n) puts_(&t, "\n");
    puts_(&t, "// How far each Input System action's value can go, by its bindings in the project's .inputactions: 1 for sticks, keys\n"
              "// and buttons, any number for one that can be more, like a mouse's movement\nnamespace UnityEngine.ActionLimits\n{\n");
    for (int i = 0; i < limits->count; i++) {
        const char *name = limits->items[order[i]].name;
        const bool within = bounds[order[i]].any && bounds[order[i]].within;
        putf(&t, "    const float %s = %s;\n    const int %s_whole = %s;\n", name, within ? "1.0" : "340282346638528859811704183484516925440.0", name, within ? "1" : "2147483647");
    }
    puts_(&t, "}\n");
    for (int i = 0; i < all.count; i++) {
        free(all.items[i].map);
        free(all.items[i].name);
    }
    free(all.items);
    free(bounds);
    free(order);
    free(before);
    return t.s;
}
