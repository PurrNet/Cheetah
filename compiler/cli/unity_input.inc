// The project's own Input Manager: a button or an
// axis the game's C# reads by name (`Input.GetButtonDown("Sprint")`, `Input.GetAxisRaw("Strafe")`) is read through
// functions of the name's own, `UnityEngine.Axes.<name>.Held/Down/Up/Raw(devices)`, from every entry of that name that
// ProjectSettings/InputManager.asset holds, by its buttons, its axis, its dead zone, its sensitivity and whether it is
// inverted. The lowering writes the calls and lists each name the code reads in its facts ("axes"); this writes the
// functions into Unity.purr after the keys' (axes_declarations), in the words the lowering of a folder's C# writes
// (compiler/csharp/Lowering/Lowerer.Identity.Axes.cs, AxisNamespace), and refuses a name the project has none of.
//
// What the file is read by comes with the facts, so this keeps no table of Unity's: the key names the devices have
// ("axis_keys"), the parts of the devices the mouse's and a joystick's axes are ("axis_parts"), and Unity's defaults
// ("axis_defaults"), for a project with no file. A change of the file is a change the build's stamp sees.
//
// A pad's sticks, triggers and d-pad, where the project reads input with the Input Manager alone, the runner reads by
// entries of its own (Runtime/PurrInputReader.cs, JoystickAxisNames), which the editor adds to the file itself (Editor/
// PurrJoystickAxes.cs): nothing here asks for them.
//
// Included by unity_assets.c, whose types and helpers it uses.

enum { AXIS_HELD = 1, AXIS_DOWN = 2, AXIS_UP = 4, AXIS_RAW = 8 };

typedef struct axis_entry {
    char *name, *negative, *positive, *alt_negative, *alt_positive;
    double dead, sensitivity;
    bool invert;
    int type, axis, joy; // type: 0 a key or a mouse button, 1 the mouse's movement, 2 a joystick's axis
} axis_entry;

typedef struct axis_read {
    char *name, *functions;
    unsigned reads;
    char *file; // Where the code first reads it, which an error names
    int line;
    char *code;
} axis_read;

typedef struct axis_part {
    int type, axis, sign;
    bool compound;
    char *read;
} axis_part;

// A string field of a simulated class the code reads as one of the Input Manager's names (`Input.GetButtonDown(
// fireButton)`), read through functions of the field's own that test its text against the names it can be: the one
// it is declared with and those the code gives it, which each assembly's facts list ("axis_fields"), and those the
// Inspector gives its objects, which the bake meets as it writes them (axis_seen)
typedef struct axis_field {
    char *component, *field, *functions;
    char **names; // The names it can be, sorted, each once
    char **given_file, **given_object; // ...and where the Inspector first gives each (NULL where the code does)
    int name_count;
    bool declared;  // Whether an assembly said the name it is declared with (else its field's default is: axes_resolve)
    unsigned reads; // AXIS_HELD, AXIS_DOWN, AXIS_UP, AXIS_RAW
    char *file;     // Where the code first reads it, its line and the code there
    int line;
    char *code;
    char *chosen_file; // Where an assembly gives it a name chosen while the game runs (NULL for none)
    int chosen_line;
    char *chosen_code;
} axis_field;

typedef struct input_names {
    axis_read *reads;
    int count;
    axis_field *fields;
    int field_count;
    char **key_names, **key_parts; // A key's name as the Input Manager writes it, and the part of the devices it is
    int key_count;
    axis_part *parts;
    int part_count;
    axis_entry *defaults;
    int default_count;
} input_names;

// What the devices have, said where an entry names another (the lowering's words)
#define AXIS_KEYS_THERE                                                                                                \
    "a Unity key name (\"a\", \"1\", \"space\", \"left shift\", \"page up\", \"f1\", or \"[1]\" for the keypad), "      \
    "\"mouse 0\" to \"mouse 4\", or \"joystick button 0\" to \"joystick button 9\""
#define AXIS_MOUSE_THERE "Use X, Y or the 3rd (the wheel)"
#define AXIS_PAD_THERE                                                                                                 \
    "Use X and Y (left stick), the 3rd (both triggers), the 4th and 5th (right stick), the 6th and 7th (d-pad), or "   \
    "the 9th and 10th (left and right trigger)"

static char *axis_text(const json *v)
{
    const char *s = json_str(v);
    return dup(s ? s : "");
}

static unsigned axis_reads_of(const json *how)
{
    unsigned reads = 0;
    for (int n = 0; how && how->kind == JSON_ARRAY && n < how->count; n++) {
        const char *read = json_str(how->items[n]);
        if (!read) continue;
        reads |= strcmp(read, "held") == 0 ? AXIS_HELD : strcmp(read, "down") == 0 ? AXIS_DOWN : strcmp(read, "up") == 0 ? AXIS_UP : strcmp(read, "raw") == 0 ? AXIS_RAW : 0u;
    }
    return reads;
}

// A name a field can be, kept in order, once, with where the Inspector gives it (NULL where the code does); the empty
// text is no name
static void axis_field_add(axis_field *f, const char *name, const char *file, const char *object)
{
    if (!name || !*name) return;
    int at = 0;
    while (at < f->name_count && strcmp(f->names[at], name) < 0) at++;
    if (at < f->name_count && strcmp(f->names[at], name) == 0) return;
    f->names = realloc(f->names, sizeof *f->names * (size_t)(f->name_count + 1));
    f->given_file = realloc(f->given_file, sizeof *f->given_file * (size_t)(f->name_count + 1));
    f->given_object = realloc(f->given_object, sizeof *f->given_object * (size_t)(f->name_count + 1));
    if (!f->names || !f->given_file || !f->given_object) abort();
    const size_t after = sizeof *f->names * (size_t)(f->name_count - at);
    memmove(f->names + at + 1, f->names + at, after);
    memmove(f->given_file + at + 1, f->given_file + at, after);
    memmove(f->given_object + at + 1, f->given_object + at, after);
    f->names[at] = dup(name);
    f->given_file[at] = file ? dup(file) : NULL;
    f->given_object[at] = object ? dup(object) : NULL;
    f->name_count++;
}

// One assembly's fields read as names, after those of the assemblies before it, joined as the names are
static void axis_fields_read(input_names *in, const json *fields)
{
    for (int i = 0; fields && fields->kind == JSON_ARRAY && i < fields->count; i++) {
        const json *j = fields->items[i];
        const char *component = json_str(json_get(j, "class")), *field = json_str(json_get(j, "field"));
        const char *functions = json_str(json_get(j, "functions"));
        if (!component || !field || !functions) continue;
        axis_field *f = NULL;
        for (int n = 0; n < in->field_count && !f; n++) {
            if (strcmp(in->fields[n].component, component) == 0 && strcmp(in->fields[n].field, field) == 0) f = &in->fields[n];
        }
        if (!f) {
            in->fields = realloc(in->fields, sizeof *in->fields * (size_t)(in->field_count + 1));
            if (!in->fields) abort();
            f = &in->fields[in->field_count++];
            *f = (axis_field){dup(component), dup(field), dup(functions), NULL, NULL, NULL, 0, false, 0,
                              json_dup(j, "file"), json_int(json_get(j, "line"), 0), json_dup(j, "code"), NULL, 0, NULL};
        }
        const json *declared = json_get(j, "declared"), *assigned = json_get(j, "assigned");
        if (json_str(declared)) {
            axis_field_add(f, json_str(declared), NULL, NULL);
            f->declared = true;
        }
        for (int n = 0; assigned && assigned->kind == JSON_ARRAY && n < assigned->count; n++) axis_field_add(f, json_str(assigned->items[n]), NULL, NULL);
        f->reads |= axis_reads_of(json_get(j, "reads"));
        if (!f->file) {
            f->file = json_dup(j, "file");
            f->line = json_int(json_get(j, "line"), 0);
            f->code = json_dup(j, "code");
        }
        const json *chosen = json_get(j, "chosen");
        if (chosen && !f->chosen_file && json_str(json_get(chosen, "file"))) {
            f->chosen_file = json_dup(chosen, "file");
            f->chosen_line = json_int(json_get(chosen, "line"), 0);
            f->chosen_code = json_dup(chosen, "code");
        }
    }
}

// One assembly's names, after those of the assemblies before it: a name two read is one, read every way either does
static void axes_read(project *p, const json *facts)
{
    const json *reads = json_get(facts, "axes"), *fields = json_get(facts, "axis_fields");
    const bool any_read = reads && reads->kind == JSON_ARRAY && reads->count > 0, any_field = fields && fields->kind == JSON_ARRAY && fields->count > 0;
    if (!any_read && !any_field) return;
    if (!p->input) p->input = grab(sizeof *p->input);
    input_names *in = p->input;
    axis_fields_read(in, fields);
    for (int i = 0; any_read && i < reads->count; i++) {
        const json *j = reads->items[i];
        const char *name = json_str(json_get(j, "name")), *functions = json_str(json_get(j, "functions"));
        if (!name || !functions) continue;
        axis_read *r = NULL;
        for (int n = 0; n < in->count && !r; n++) {
            if (strcmp(in->reads[n].name, name) == 0) r = &in->reads[n];
        }
        if (!r) {
            in->reads = realloc(in->reads, sizeof *in->reads * (size_t)(in->count + 1));
            if (!in->reads) abort();
            r = &in->reads[in->count++];
            *r = (axis_read){dup(name), dup(functions), 0, json_dup(j, "file"), json_int(json_get(j, "line"), 0), json_dup(j, "code")};
        }
        r->reads |= axis_reads_of(json_get(j, "reads"));
    }
    // What the file is read by: the same in every assembly, taken from the first that has it
    const json *keys = json_get(facts, "axis_keys"), *parts = json_get(facts, "axis_parts"), *defaults = json_get(facts, "axis_defaults");
    if (!in->key_count && keys && keys->kind == JSON_ARRAY) {
        in->key_names = grab(sizeof *in->key_names * (size_t)(keys->count + 1));
        in->key_parts = grab(sizeof *in->key_parts * (size_t)(keys->count + 1));
        for (int i = 0; i < keys->count; i++) {
            const json *k = keys->items[i];
            if (k->kind != JSON_ARRAY || k->count != 2 || !json_str(k->items[0]) || !json_str(k->items[1])) continue;
            in->key_names[in->key_count] = axis_text(k->items[0]);
            in->key_parts[in->key_count++] = axis_text(k->items[1]);
        }
    }
    if (!in->part_count && parts && parts->kind == JSON_ARRAY) {
        in->parts = grab(sizeof *in->parts * (size_t)(parts->count + 1));
        for (int i = 0; i < parts->count; i++) {
            const json *a = parts->items[i];
            if (a->kind != JSON_ARRAY || a->count != 5 || !json_str(a->items[2])) continue;
            in->parts[in->part_count++] = (axis_part){json_int(a->items[0], -1), json_int(a->items[1], -1), json_int(a->items[3], 1),
                                                      a->items[4]->kind == JSON_TRUE, axis_text(a->items[2])};
        }
    }
    if (!in->default_count && defaults && defaults->kind == JSON_ARRAY) {
        in->defaults = grab(sizeof *in->defaults * (size_t)(defaults->count + 1));
        for (int i = 0; i < defaults->count; i++) {
            const json *d = defaults->items[i];
            if (d->kind != JSON_ARRAY || d->count != 11) continue;
            in->defaults[in->default_count++] = (axis_entry){
                axis_text(d->items[0]), axis_text(d->items[1]), axis_text(d->items[2]), axis_text(d->items[3]), axis_text(d->items[4]),
                d->items[5]->number, d->items[6]->number, d->items[7]->kind == JSON_TRUE, json_int(d->items[8], 0), json_int(d->items[9], 0),
                json_int(d->items[10], 0)};
        }
    }
}

// The project's entries, from ProjectSettings/InputManager.asset; Unity's defaults, and `*file` false, with none
static axis_entry *axes_of_project(const project *p, int *count, bool *file)
{
    const input_names *in = p->input;
    char *path = grab(p->project_length + 64);
    memcpy(path, p->assets, p->project_length);
    strcpy(path + p->project_length, "ProjectSettings/InputManager.asset");
    size_t size = 0;
    char *body = disk_read(path, &size);
    free(path);
    yaml_file f;
    memset(&f, 0, sizeof f);
    const yaml_node *axes = NULL;
    if (body && yaml_read(body, &f) && f.count) axes = yaml_get(f.documents[0].body, "m_Axes");
    free(body);
    axis_entry *entries;
    if (!axes || axes->kind != YAML_SEQ) {
        *file = false;
        *count = in->default_count;
        entries = grab(sizeof *entries * (size_t)(in->default_count + 1));
        for (int i = 0; i < in->default_count; i++) {
            const axis_entry *d = &in->defaults[i];
            entries[i] = (axis_entry){dup(d->name), dup(d->negative), dup(d->positive), dup(d->alt_negative), dup(d->alt_positive),
                                      d->dead, d->sensitivity, d->invert, d->type, d->axis, d->joy};
        }
        yaml_free(&f);
        return entries;
    }
    *file = true;
    *count = 0;
    entries = grab(sizeof *entries * (size_t)(axes->count + 1));
    for (int i = 0; i < axes->count; i++) {
        const yaml_node *e = axes->items[i];
        if (!e || e->kind != YAML_MAP) continue;
        entries[(*count)++] = (axis_entry){
            dup(yaml_text(e, "m_Name", "")), dup(yaml_text(e, "negativeButton", "")), dup(yaml_text(e, "positiveButton", "")),
            dup(yaml_text(e, "altNegativeButton", "")), dup(yaml_text(e, "altPositiveButton", "")), yaml_number(e, "dead", 0),
            yaml_number(e, "sensitivity", 1), yaml_number(e, "invert", 0) != 0, (int)yaml_number(e, "type", 0),
            (int)yaml_number(e, "axis", 0), (int)yaml_number(e, "joyNum", 0)};
    }
    yaml_free(&f);
    return entries;
}

static void axis_entries_free(axis_entry *entries, const int count)
{
    for (int i = 0; i < count; i++) {
        free(entries[i].name);
        free(entries[i].negative);
        free(entries[i].positive);
        free(entries[i].alt_negative);
        free(entries[i].alt_positive);
    }
    free(entries);
}

// A number as Purr writes it, the same as the lowering writes it (Lowerer.Identity.Axes.cs, AxisNumber)
static void axis_number(text *t, const double v)
{
    if (v == floor(v) && fabs(v) < 1e9) {
        putf(t, "%lld.0", (long long)v);
        return;
    }
    char s[64];
    snprintf(s, sizeof s, "%.9g", v);
    if (strchr(s, 'e')) {
        snprintf(s, sizeof s, "%.12f", v);
        size_t n = strlen(s);
        while (n > 0 && s[n - 1] == '0') s[--n] = '\0';
        if (n > 0 && s[n - 1] == '.') s[--n] = '\0';
    }
    puts_(t, s);
}

// The part of the devices a key's name is (Unity's names are lowercase), or NULL for one the devices have none of
static const char *axis_key_part(const input_names *in, const char *name)
{
    char lower[64];
    size_t n = strlen(name);
    if (n >= sizeof lower) return NULL;
    for (size_t i = 0; i <= n; i++) lower[i] = (char)(name[i] >= 'A' && name[i] <= 'Z' ? name[i] - 'A' + 'a' : name[i]);
    for (int i = 0; i < in->key_count; i++) {
        if (strcmp(in->key_names[i], lower) == 0) return in->key_parts[i];
    }
    return NULL;
}

// Where a name (or a field read as one) is first read and what has said its faults so far, so each is said once there
typedef struct axis_said {
    const char *at; // The file
    int line;
    bool file; // The project's file, not Unity's defaults
    text faults;
} axis_said;

// A fault of an entry, said at the first read as the lowering of a folder's C# says it (PCS0510)
static void axis_fault(project *p, axis_said *said, const char *fault)
{
    if (said->faults.s && strstr(said->faults.s, fault)) return;
    putf(&said->faults, "%s\n", fault);
    say_error_at(said->at, said->line, 0, "%s %s",
            said->file ? "ProjectSettings/InputManager.asset" : "Unity's default Input Manager", fault);
    p->failed = true;
}

// The parts of the devices two of an entry's buttons are, each once, into `parts` (`count` of them so far)
static int axis_buttons(project *p, axis_said *said, const axis_entry *e, const char *one, const char *other, const char **parts, int count)
{
    const char *names[2] = {one, other};
    for (int i = 0; i < 2; i++) {
        if (!names[i] || !*names[i]) continue;
        const char *part = axis_key_part(p->input, names[i]);
        if (!part) {
            text fault = {0};
            putf(&fault, "gives \"%s\" the button \"%s\", which isn't supported. Use " AXIS_KEYS_THERE, e->name, names[i]);
            axis_fault(p, said, fault.s);
            free(fault.s);
            continue;
        }
        bool seen = false;
        for (int k = 0; k < count && !seen; k++) seen = strcmp(parts[k], part) == 0;
        if (!seen) parts[count++] = part;
    }
    return count;
}

// `devices.a.pressed`, or `(devices.a.pressed || devices.b.pressed)` for several
static void axis_any_held(text *t, const char **parts, const int count)
{
    if (count > 1) puts_(t, "(");
    for (int i = 0; i < count; i++) putf(t, "%sdevices.%s.pressed", i ? " || " : "", parts[i]);
    if (count > 1) puts_(t, ")");
}

static const char *axis_ordinal(const int axis, char *buffer)
{
    if (axis == 0) return "X";
    if (axis == 1) return "Y";
    const int n = axis + 1;
    snprintf(buffer, 16, "%d%s", n, n % 10 == 2 && n != 12 ? "nd" : n % 10 == 3 && n != 13 ? "rd" : "th");
    return buffer;
}

// One entry's value as Unity's GetAxisRaw gives it, into `t`; false for one that gives none
static bool axis_entry_value(project *p, axis_said *said, const axis_entry *e, text *t)
{
    if (e->joy > 1) {
        text fault = {0};
        putf(&fault, "reads \"%s\" from joystick %d, but each player has one gamepad, on their own machine. Set its Joy Num to "
                     "\"Get Motion from all Joysticks\"", e->name, e->joy);
        axis_fault(p, said, fault.s);
        free(fault.s);
        return false;
    }
    if (e->type == 0) {
        const char *up[2], *down[2];
        const int ups = e->invert ? axis_buttons(p, said, e, e->negative, e->alt_negative, up, 0)
                                  : axis_buttons(p, said, e, e->positive, e->alt_positive, up, 0);
        const int downs = e->invert ? axis_buttons(p, said, e, e->positive, e->alt_positive, down, 0)
                                    : axis_buttons(p, said, e, e->negative, e->alt_negative, down, 0);
        if (ups && downs) {
            puts_(t, "(");
            axis_any_held(t, up, ups);
            puts_(t, " ? 1.0 : 0.0) - (");
            axis_any_held(t, down, downs);
            puts_(t, " ? 1.0 : 0.0)");
        } else if (ups) {
            axis_any_held(t, up, ups);
            puts_(t, " ? 1.0 : 0.0");
        } else if (downs) {
            puts_(t, "-(");
            axis_any_held(t, down, downs);
            puts_(t, " ? 1.0 : 0.0)");
        }
        return ups || downs;
    }
    if (e->type != 1 && e->type != 2) {
        text fault = {0};
        putf(&fault, "gives \"%s\" an unsupported type (%d). Use a key or mouse button, mouse movement or a joystick axis", e->name, e->type);
        axis_fault(p, said, fault.s);
        free(fault.s);
        return false;
    }
    const axis_part *part = NULL;
    for (int i = 0; i < p->input->part_count && !part; i++) {
        if (p->input->parts[i].type == e->type && p->input->parts[i].axis == e->axis) part = &p->input->parts[i];
    }
    if (!part) {
        char buffer[16];
        text fault = {0};
        putf(&fault, "gives \"%s\" the %s %s axis, which isn't supported. %s", e->name,
             e->type == 1 ? "mouse's" : "joystick's", axis_ordinal(e->axis, buffer), e->type == 1 ? AXIS_MOUSE_THERE : AXIS_PAD_THERE);
        axis_fault(p, said, fault.s);
        free(fault.s);
        return false;
    }
    const int sign = part->sign * (e->invert ? -1 : 1);
    const bool wrapped = part->compound && (sign < 0 || e->sensitivity != 1);
    if (e->dead > 0) {
        putf(t, "Math.Abs(%s) > ", part->read);
        axis_number(t, e->dead);
        puts_(t, " ? ");
    }
    putf(t, "%s%s%s%s", sign < 0 ? "-" : "", wrapped ? "(" : "", part->read, wrapped ? ")" : "");
    if (e->sensitivity != 1) {
        puts_(t, " * ");
        axis_number(t, e->sensitivity);
    }
    if (e->dead > 0) puts_(t, " : 0.0");
    return true;
}

// Whether a name read as a button is an axis: one of its entries has a button that pulls it down, or none has a button
static bool axis_as_button(const axis_entry *entries, const int count, const char *name)
{
    bool up = false;
    for (int i = 0; i < count; i++) {
        if (strcmp(entries[i].name, name) != 0) continue;
        if (*entries[i].negative || *entries[i].alt_negative) return true;
        up = up || *entries[i].positive || *entries[i].alt_positive;
    }
    return !up;
}

static const struct { unsigned read; const char *name, *edge; } axis_edges[] = {
    {AXIS_HELD, "Held", "pressed"}, {AXIS_DOWN, "Down", "down"}, {AXIS_UP, "Up", "up"}};

// A button read of a name's entries, as the lowering writes it (AxisEdge): any of the buttons that push it up, as it is
// held, goes down or goes up
static void axis_edge(project *p, text *t, axis_said *said, const char *name, const char *edge, const axis_entry *entries, const int count)
{
    const char **buttons = grab(sizeof *buttons * (size_t)(2 * count + 1));
    int button_count = 0;
    for (int i = 0; i < count; i++) {
        if (strcmp(entries[i].name, name) == 0)
            button_count = axis_buttons(p, said, &entries[i], entries[i].positive, entries[i].alt_positive, buttons, button_count);
    }
    if (!button_count) puts_(t, "false");
    for (int b = 0; b < button_count; b++) putf(t, "%sdevices.%s.%s", b ? " || " : "", buttons[b], edge);
    free(buttons);
}

// The raw read of a name's entries, statements at `indent` that return it, as the lowering writes them (AxisRawBody):
// the value furthest from 0, the first where two are as far
static void axis_raw_body(project *p, text *t, axis_said *said, const char *name, const axis_entry *entries, const int count, const char *indent)
{
    text *values = grab(sizeof *values * (size_t)(count + 1));
    int value_count = 0;
    for (int i = 0; i < count; i++) {
        if (strcmp(entries[i].name, name) != 0) continue;
        text v = {0};
        if (axis_entry_value(p, said, &entries[i], &v))
            values[value_count++] = v;
        else
            free(v.s);
    }
    if (value_count <= 1) {
        putf(t, "%sreturn %s;\n", indent, value_count ? values[0].s : "0.0");
    } else {
        putf(t, "%smut float value = %s;\n", indent, values[0].s);
        for (int v = 1; v < value_count; v++)
            putf(t, "%sfloat axis%d = %s;\n%sif (Math.Abs(axis%d) > Math.Abs(value)) value = axis%d;\n", indent, v + 1, values[v].s, indent, v + 1, v + 1);
        putf(t, "%sreturn value;\n", indent);
    }
    for (int v = 0; v < value_count; v++) free(values[v].s);
    free(values);
}

// One name's functions, as the lowering writes them (AxisNamespace): a function for each way the code reads it, from
// every entry of that name in the file's order
static void axis_namespace(project *p, text *t, axis_said *said, const axis_read *r, const axis_entry *entries, const int count)
{
    putf(t, "namespace %s\n{\n", r->functions);
    bool first = true;
    for (size_t e = 0; e < sizeof axis_edges / sizeof axis_edges[0]; e++) {
        if (!(r->reads & axis_edges[e].read)) continue;
        putf(t, "%s    bool %s(Devices devices)\n    {\n        return ", first ? "" : "\n", axis_edges[e].name);
        first = false;
        axis_edge(p, t, said, r->name, axis_edges[e].edge, entries, count);
        puts_(t, ";\n    }\n");
    }
    if (r->reads & AXIS_RAW) {
        putf(t, "%s    float Raw(Devices devices)\n    {\n", first ? "" : "\n");
        axis_raw_body(p, t, said, r->name, entries, count, "        ");
        puts_(t, "    }\n");
    }
    puts_(t, "}\n");
}

static bool axis_known(const axis_entry *entries, const int count, const char *name)
{
    for (int i = 0; i < count; i++) {
        if (strcmp(entries[i].name, name) == 0) return true;
    }
    return false;
}

// One field's functions, as the lowering writes them (AxisFieldNamespace): a function for each way the code reads it,
// testing the text against each name it can be that the project has, in their order, and reading that name there
static void axis_field_namespace(project *p, text *t, axis_said *said, const axis_field *f, const axis_entry *entries, const int count)
{
    putf(t, "namespace %s\n{\n", f->functions);
    bool first = true;
    for (size_t e = 0; e < sizeof axis_edges / sizeof axis_edges[0]; e++) {
        if (!(f->reads & axis_edges[e].read)) continue;
        putf(t, "%s    bool %s(Devices devices, string name)\n    {\n", first ? "" : "\n", axis_edges[e].name);
        first = false;
        for (int n = 0; n < f->name_count; n++) {
            if (!axis_known(entries, count, f->names[n])) continue;
            puts_(t, "        if (name == ");
            put_string(t, f->names[n]);
            puts_(t, ") return ");
            axis_edge(p, t, said, f->names[n], axis_edges[e].edge, entries, count);
            puts_(t, ";\n");
        }
        puts_(t, "        return false;\n    }\n");
    }
    if (f->reads & AXIS_RAW) {
        putf(t, "%s    float Raw(Devices devices, string name)\n    {\n", first ? "" : "\n");
        for (int n = 0; n < f->name_count; n++) {
            if (!axis_known(entries, count, f->names[n])) continue;
            text body = {0};
            axis_raw_body(p, &body, said, f->names[n], entries, count, "            ");
            puts_(t, "        if (name == ");
            put_string(t, f->names[n]);
            if (strchr(body.s, '\n') == body.s + body.n - 1)
                putf(t, ") %s", body.s + 12); // One statement: on the `if`'s line
            else
                putf(t, ")\n        {\n%s        }\n", body.s);
            free(body.s);
        }
        puts_(t, "        return 0.0;\n    }\n");
    }
    puts_(t, "}\n");
}

// The names the project's file has, said where the code reads another: "Horizontal", "Jump" (malloc'd)
static char *axes_there(const axis_entry *entries, const int count)
{
    text t = {0};
    puts_(&t, "");
    int said = 0;
    for (int i = 0; i < count; i++) {
        bool before = false;
        for (int k = 0; k < i && !before; k++) before = strcmp(entries[k].name, entries[i].name) == 0;
        if (!before) putf(&t, "%s\"%s\"", said++ ? ", " : "", entries[i].name);
    }
    if (!said) puts_(&t, "none");
    return t.s;
}

// The functions of every name the code reads, in their names' order, after `before` (the tags' and the keys' text, or
// NULL), which this frees. NULL where there are none and nothing before.
static char *axes_declarations(project *p, char *before)
{
    if (!p->input || (!p->input->count && !p->input->field_count)) return before;
    input_names *in = p->input;
    int count = 0;
    bool file = false;
    axis_entry *entries = axes_of_project(p, &count, &file);
    int *order = grab(sizeof *order * (size_t)(in->count + 1));
    int n = 0;
    for (int i = 0; i < in->count; i++) {
        if (!in->reads[i].reads) continue;
        int at = n++;
        while (at > 0 && strcmp(in->reads[order[at - 1]].functions, in->reads[i].functions) > 0) {
            order[at] = order[at - 1];
            at--;
        }
        order[at] = i;
    }
    text t = {0};
    puts_(&t, before ? before : "");
    bool first = true;
    const char *source = file ? "ProjectSettings/InputManager.asset" : "Unity's default Input Manager (the project has no ProjectSettings/InputManager.asset)";
    for (int o = 0; o < n; o++) {
        const axis_read *r = &in->reads[order[o]];
        bool known = false;
        for (int i = 0; i < count && !known; i++) known = strcmp(entries[i].name, r->name) == 0;
        if (!known) {
            char *there = axes_there(entries, count);
            say_error_at(r->file, r->line, 0,
                         "`%s` reads \"%s\", which isn't in %s. Add it in Project Settings > Input Manager, or "
                         "use one it has: %s", r->code ? r->code : r->name, r->name, source, there);
            free(there);
            p->failed = true;
            continue;
        }
        if ((r->reads & (AXIS_HELD | AXIS_DOWN | AXIS_UP)) && axis_as_button(entries, count, r->name)) {
            say_error_at(r->file, r->line, 0, "`%s` reads \"%s\" as a button, but it's an axis in %s. Use "
                         "`Input.GetAxisRaw(\"%s\") > 0`", r->code ? r->code : r->name, r->name, source, r->name);
            p->failed = true;
            continue;
        }
        // The lowering's header (Lowerer.Identity.Axes.cs, AxisHeader) once, then a blank line between names
        if (first && t.n) puts_(&t, "\n");
        if (first)
            puts_(&t, "// The Input Manager's buttons and axes the game's C# reads by name (ProjectSettings/InputManager.asset, or Unity's\n"
                      "// defaults where there is none), each read from every entry of that name as Unity reads them, with no easing\n");
        else
            puts_(&t, "\n");
        first = false;
        axis_said said = {r->file, r->line, file, {0}};
        axis_namespace(p, &t, &said, r, entries, count);
        free(said.faults.s);
    }
    free(order);
    // ...and those of the fields read as names, in their functions' order (AxisFieldDeclarations)
    order = grab(sizeof *order * (size_t)(in->field_count + 1));
    n = 0;
    for (int i = 0; i < in->field_count; i++) {
        if (!in->fields[i].reads) continue;
        int at = n++;
        while (at > 0 && strcmp(in->fields[order[at - 1]].functions, in->fields[i].functions) > 0) {
            order[at] = order[at - 1];
            at--;
        }
        order[at] = i;
    }
    for (int o = 0; o < n; o++) {
        const axis_field *f = &in->fields[order[o]];
        const char *code = f->code ? f->code : f->field;
        for (int k = 0; k < f->name_count; k++) {
            const char *name = f->names[k], *inspector = f->given_file[k], *object = f->given_object[k];
            if (!axis_known(entries, count, name)) {
                char *there = axes_there(entries, count);
                if (inspector)
                    say_error_at(inspector, 0, 0,
                                 "%s has %s.%s set to \"%s\" in the Inspector, which isn't in %s. Add it in Project "
                                 "Settings > Input Manager, or use one it has: %s", object, f->component, f->field,
                                 name, source, there);
                else
                    say_error_at(f->file, f->line, 0,
                                 "`%s` reads %s.%s, which is set to \"%s\", but that isn't in %s. Add it in "
                                 "Project Settings > Input Manager, or use one it has: %s", code, f->component,
                                 f->field, name, source, there);
                free(there);
                p->failed = true;
            } else if ((f->reads & (AXIS_HELD | AXIS_DOWN | AXIS_UP)) && axis_as_button(entries, count, name)) {
                if (inspector)
                    say_error_at(inspector, 0, 0,
                                 "%s has %s.%s set to \"%s\" in the Inspector, which is an axis, but `%s` reads it "
                                 "as a button. Set it to a button, or use `Input.GetAxisRaw(...) > 0`", object,
                                 f->component, f->field, name, code);
                else
                    say_error_at(f->file, f->line, 0,
                                 "`%s` reads %s.%s as a button, but it's set to \"%s\", which is an axis. Set it "
                                 "to a button, or use `Input.GetAxisRaw(...) > 0`", code, f->component, f->field, name);
                p->failed = true;
            }
        }
        // The lowering's header (Lowerer.Identity.AxisFields.cs, AxisFieldHeader) once, then a blank line between fields
        if (o == 0) {
            if (t.n) puts_(&t, "\n");
            puts_(&t, "// The Input Manager's names a string field of a simulated class read as one can be: the one it is declared with, those\n"
                      "// its code gives it and those the Inspector gives its objects, each read as the name is; any other is never held\n");
        } else {
            puts_(&t, "\n");
        }
        axis_said said = {f->file, f->line, file, {0}};
        axis_field_namespace(p, &t, &said, f, entries, count);
        free(said.faults.s);
    }
    free(order);
    axis_entries_free(entries, count);
    free(before);
    return t.s && t.s[0] ? t.s : (free(t.s), (char *)NULL);
}

// Once every assembly's facts are read: each field read as a name is marked where its class's fields are, so writing
// an object's value of it is where the name is met (axis_seen), and its default is a name it can be where no assembly
// said it (one whose class is another assembly's than the code that reads it). What an assembly gives a field another
// reads as a name, while the game runs, is said here: the lowering says it where one assembly does both.
static void axes_resolve(project *p)
{
    if (!p->input) return;
    for (int i = 0; i < p->input->field_count; i++) {
        axis_field *f = &p->input->fields[i];
        if (!f->reads) continue;
        if (f->chosen_file) {
            say_error_at(f->chosen_file, f->chosen_line, 0,
                         "`%s` sets %s.%s at runtime, but the code uses it as an Input Manager name, which must "
                         "be known when compiling. Set it to a constant (`%s = \"Fire2\";`), or store an enum and read each "
                         "name separately", f->chosen_code ? f->chosen_code : f->field, f->component, f->field, f->field);
            p->failed = true;
        }
        for (int c = 0; c < p->component_count; c++) {
            map_component *m = &p->components[c];
            if (!m->identity || strcmp(m->name, f->component) != 0) continue;
            for (int n = 0; n < m->field_count; n++) {
                if (strcmp(m->fields[n].name, f->field) != 0) continue;
                m->fields[n].named = f;
                if (f->declared) continue;
                char *name = tag_declared(&m->fields[n]);
                axis_field_add(f, name, NULL, NULL);
                free(name);
            }
        }
    }
}

// The name Unity saved for an object's field the code reads as one: one the field can be from now on, which the
// functions' writing finds the project has or refuses. The empty text is no name.
static void axis_seen(axis_field *f, const char *value, const char *file, const char *object)
{
    axis_field_add(f, value, file, object);
}

static void axes_free(project *p)
{
    input_names *in = p->input;
    if (!in) return;
    for (int i = 0; i < in->count; i++) {
        free(in->reads[i].name);
        free(in->reads[i].functions);
        free(in->reads[i].file);
        free(in->reads[i].code);
    }
    free(in->reads);
    for (int i = 0; i < in->field_count; i++) {
        axis_field *f = &in->fields[i];
        for (int k = 0; k < f->name_count; k++) {
            free(f->names[k]);
            free(f->given_file[k]);
            free(f->given_object[k]);
        }
        free(f->names);
        free(f->given_file);
        free(f->given_object);
        free(f->component);
        free(f->field);
        free(f->functions);
        free(f->file);
        free(f->code);
        free(f->chosen_file);
        free(f->chosen_code);
    }
    free(in->fields);
    for (int i = 0; i < in->key_count; i++) {
        free(in->key_names[i]);
        free(in->key_parts[i]);
    }
    free(in->key_names);
    free(in->key_parts);
    for (int i = 0; i < in->part_count; i++) free(in->parts[i].read);
    free(in->parts);
    axis_entries_free(in->defaults, in->default_count);
    free(in);
    p->input = NULL;
}
