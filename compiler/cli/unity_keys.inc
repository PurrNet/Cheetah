// A key set in the Inspector: a `KeyCode` field of a
// simulated class that the game's code reads as a key (`Input.GetKeyDown(useKey)`) is read through a function of the
// field's own, `UnityEngine.Keys.<class>.<field>.Down(devices, key)`, with a `switch` over the keys the field can be,
// so the input sends those keys and no other. The keys are the one the field is declared with and those the code gives
// it by name, which each assembly's facts list ("keys"), and those Unity saved for the field's objects in the
// project's prefabs and scenes, which the bake meets as it writes them (key_seen). Once every asset is written the
// functions are declared in Unity.purr (keys_declarations), as the tags are: the lowering of a folder's C# writes the
// same text for its one assembly (compiler/csharp/Lowering/Lowerer.Identity.Keys.cs, KeyDeclarations).
//
// A tag set in the Inspector is the same for a string field the code reads as a tag (`CompareTag(targetTag)`,
// `tag = alarm`): `UnityEngine.TagFields.<class>.<field>.Has(world, entity, tag)` and `.Set(entity, tag)` test the
// field's text against the tags it can be ("tag_fields": the one it is declared with and those the code gives it, each
// a tag the code names, and those the Inspector gives its objects, tag_seen). The tags' components are given to the
// objects as each asset is written, so a tag the Inspector gives such a field has to be one the game's code names, which
// is known before any is: another is refused with the tags there are (a tag only the Inspector names would
// need every asset read twice).
//
// Such a field whose class an assembly declares is kept as a number by that assembly ("number": the lowering's
// compiler/csharp/Lowering/Lowerer.Identity.TagSearch.cs): `UnityEngine.Tag`, an enum of every tag the code names, which
// this writes with its names (`UnityEngine.TagName`) once any field is one, and an object's value is baked as the tag's
// member. Its functions `switch` on it; a field read as a tag only by another assembly's code stays text and its
// functions test the text. A search by such a field goes through a query of each tag its assembly's code names
// ("searched"), so an object's value has to be one of those.
//
// Included by unity_assets.c, whose types and helpers it uses. A prefab added later, or a key or a tag changed in the
// Inspector, is a change of the project's assets, which the next build bakes: its keys and tags are the functions' then.

static void put_string(text *t, const char *v);

enum { KEY_HELD = 1, KEY_DOWN = 2, KEY_UP = 4 };

typedef struct key_field {
    char *component; // The class's Purr name (Door, Identities.Door): the component its objects have
    char *field;     // ...and the field's
    char *functions; // The namespace its functions are in: UnityEngine.Keys.Identities.Door.useKey
    int *codes;      // The keys it can be, by Unity's KeyCode numbers, sorted, each once and no KeyCode.None
    int code_count, code_capacity;
    unsigned reads;    // KEY_HELD, KEY_DOWN, KEY_UP: how the code reads it, which functions it has
    char *chosen_file; // Where an assembly gives it a key chosen while the game runs (NULL for none), its line,
    int chosen_line;   // ...and the code there
    char *chosen_code;
} key_field;

// A KeyCode the simulation's devices have a button for: its number, its name and the button, after `devices.`
typedef struct key_code {
    int code;
    char *name;
    char *part;
} key_code;

// A string field of a simulated class the code reads as a tag, as key_field is a KeyCode one
typedef struct tag_field {
    char *component, *field, *functions;
    char **tags; // The tags it can be, sorted, each once, each one the code names (p->tags)
    int tag_count;
    bool declared; // Whether an assembly said the tag it is declared with (else its field's default is: keys_resolve)
    bool has, set; // Whether the code asks an entity for it, and sets an object's tag to it
    char *chosen_file;
    int chosen_line;
    char *chosen_code;
    bool number;     // Whether the assembly that declares its class keeps it as a number of the tags (UnityEngine.Tag),
    bool text;       // ...and whether another assembly's code reads it as the text it is there: the two can't meet
    bool searching;  // Whether code searches by it (`FindGameObjectsWithTag(enemyTag)`), which goes through a query of
    char **searched; // ...each of these tags alone, sorted: those every assembly that searches by it names
    int searched_count;
} tag_field;

typedef struct key_fields {
    key_field *items;
    int count;
    key_code *codes; // Every KeyCode the devices have, sorted by number ("key_codes": the same in every assembly)
    int code_count;
    tag_field *tag_items;
    int tag_count;
} key_fields;

// What the devices have, said where a key is one they haven't
#define KEYS_THERE                                                                                                     \
    "a keyboard key (letters, digits, arrows, F1 to F12, keypad, Shift, Ctrl, Alt or punctuation), Mouse0 to Mouse4, " \
    "or JoystickButton0 to JoystickButton9"

static int compare_key_codes(const void *a, const void *b)
{
    const int x = ((const key_code *)a)->code, y = ((const key_code *)b)->code;
    return (x > y) - (x < y);
}

static const key_code *key_code_of(const key_fields *k, const int code)
{
    const key_code wanted = {code, NULL, NULL};
    return k->code_count ? bsearch(&wanted, k->codes, (size_t)k->code_count, sizeof *k->codes, compare_key_codes) : NULL;
}

// A key the field can be, kept in order, once; KeyCode.None is no key
static void key_add(key_field *f, const int code)
{
    if (code == 0) return;
    int at = 0;
    while (at < f->code_count && f->codes[at] < code) at++;
    if (at < f->code_count && f->codes[at] == code) return;
    grow((void **)&f->codes, &f->code_capacity, f->code_count, sizeof *f->codes);
    memmove(f->codes + at + 1, f->codes + at, sizeof *f->codes * (size_t)(f->code_count - at));
    f->codes[at] = code;
    f->code_count++;
}

// A tag the field can be, kept in order, once; the empty text is no tag
static void tag_add(tag_field *f, const char *tag)
{
    if (!tag || !*tag) return;
    int at = 0;
    while (at < f->tag_count && strcmp(f->tags[at], tag) < 0) at++;
    if (at < f->tag_count && strcmp(f->tags[at], tag) == 0) return;
    f->tags = realloc(f->tags, sizeof *f->tags * (size_t)(f->tag_count + 1));
    if (!f->tags) abort();
    memmove(f->tags + at + 1, f->tags + at, sizeof *f->tags * (size_t)(f->tag_count - at));
    f->tags[at] = dup(tag);
    f->tag_count++;
}

// Whether a field searched by may be the tag: one of those every search by it goes through
static bool tag_searchable(const tag_field *f, const char *tag)
{
    if (!f->searching) return true;
    for (int i = 0; i < f->searched_count; i++) {
        if (strcmp(f->searched[i], tag) == 0) return true;
    }
    return false;
}

// The tags an assembly's search by a field goes through, joined with another's: those both have
static void tag_searched(tag_field *f, const json *searched)
{
    if (!searched || searched->kind != JSON_ARRAY) return;
    if (!f->searching) {
        f->searching = true;
        f->searched = grab(sizeof *f->searched * (size_t)(searched->count + 1));
        for (int n = 0; n < searched->count; n++) {
            if (json_str(searched->items[n])) f->searched[f->searched_count++] = dup(json_str(searched->items[n]));
        }
        return;
    }
    int kept = 0;
    for (int i = 0; i < f->searched_count; i++) {
        bool both = false;
        for (int n = 0; n < searched->count && !both; n++) both = json_str(searched->items[n]) && strcmp(json_str(searched->items[n]), f->searched[i]) == 0;
        if (both) f->searched[kept++] = f->searched[i];
        else free(f->searched[i]);
    }
    f->searched_count = kept;
}

// What a search by a field can find, said where it is given a tag outside it: "Boss", "Enemy" (malloc'd)
static char *tags_searched(const tag_field *f)
{
    text t = {0};
    puts_(&t, "");
    for (int i = 0; i < f->searched_count; i++) putf(&t, "%s\"%s\"", i ? ", " : "", f->searched[i]);
    if (!f->searched_count) puts_(&t, "(none)");
    return t.s;
}

// One assembly's string fields read as tags, after those of the assemblies before it, joined as the keys are
static void tag_fields_read(project *p, const json *fields)
{
    if (!fields || fields->kind != JSON_ARRAY || fields->count == 0) return;
    if (!p->keys) p->keys = grab(sizeof *p->keys);
    key_fields *k = p->keys;
    for (int i = 0; i < fields->count; i++) {
        const json *j = fields->items[i];
        const char *component = json_str(json_get(j, "class")), *field = json_str(json_get(j, "field"));
        const char *functions = json_str(json_get(j, "functions"));
        if (!component || !field || !functions) continue;
        tag_field *f = NULL;
        for (int n = 0; n < k->tag_count && !f; n++) {
            if (strcmp(k->tag_items[n].component, component) == 0 && strcmp(k->tag_items[n].field, field) == 0) f = &k->tag_items[n];
        }
        if (!f) {
            k->tag_items = realloc(k->tag_items, sizeof *k->tag_items * (size_t)(k->tag_count + 1));
            if (!k->tag_items) abort();
            f = &k->tag_items[k->tag_count++];
            *f = (tag_field){.component = dup(component), .field = dup(field), .functions = dup(functions)};
        }
        // Kept as a number where its class's assembly reads it as a tag; any other assembly reads the text it is there
        const json *number = json_get(j, "number");
        if (number && number->kind == JSON_TRUE) f->number = true;
        else f->text = true;
        tag_searched(f, json_get(j, "searched"));
        const json *declared = json_get(j, "declared"), *assigned = json_get(j, "assigned"), *reads = json_get(j, "reads");
        if (json_str(declared)) {
            tag_add(f, json_str(declared));
            f->declared = true;
        }
        for (int n = 0; assigned && assigned->kind == JSON_ARRAY && n < assigned->count; n++) tag_add(f, json_str(assigned->items[n]));
        for (int n = 0; reads && reads->kind == JSON_ARRAY && n < reads->count; n++) {
            const char *read = json_str(reads->items[n]);
            f->has = f->has || (read && strcmp(read, "has") == 0);
            f->set = f->set || (read && strcmp(read, "set") == 0);
        }
        const json *chosen = json_get(j, "chosen");
        if (chosen && !f->chosen_file && json_str(json_get(chosen, "file"))) {
            f->chosen_file = json_dup(chosen, "file");
            f->chosen_line = json_int(json_get(chosen, "line"), 0);
            f->chosen_code = json_dup(chosen, "code");
        }
    }
}

// One assembly's KeyCode fields, after those of the assemblies before it: a field two assemblies list (one declares
// it, another reads or gives it a key) is one, with what both say. And its string fields read as tags.
static void keys_read(project *p, const json *facts)
{
    tag_fields_read(p, json_get(facts, "tag_fields"));
    const json *fields = json_get(facts, "keys"), *codes = json_get(facts, "key_codes");
    if (!fields || fields->kind != JSON_ARRAY || fields->count == 0) return;
    if (!p->keys) p->keys = grab(sizeof *p->keys);
    key_fields *k = p->keys;
    for (int i = 0; i < fields->count; i++) {
        const json *j = fields->items[i];
        const char *component = json_str(json_get(j, "class")), *field = json_str(json_get(j, "field"));
        const char *functions = json_str(json_get(j, "functions"));
        if (!component || !field || !functions) continue;
        key_field *f = NULL;
        for (int n = 0; n < k->count && !f; n++) {
            if (strcmp(k->items[n].component, component) == 0 && strcmp(k->items[n].field, field) == 0) f = &k->items[n];
        }
        if (!f) {
            k->items = realloc(k->items, sizeof *k->items * (size_t)(k->count + 1));
            if (!k->items) abort();
            f = &k->items[k->count++];
            *f = (key_field){dup(component), dup(field), dup(functions), NULL, 0, 0, 0, NULL, 0, NULL};
        }
        const json *declared = json_get(j, "declared"), *assigned = json_get(j, "assigned"), *reads = json_get(j, "reads");
        if (declared && declared->kind == JSON_NUMBER) key_add(f, (int)declared->number);
        for (int n = 0; assigned && assigned->kind == JSON_ARRAY && n < assigned->count; n++) {
            if (assigned->items[n]->kind == JSON_NUMBER) key_add(f, (int)assigned->items[n]->number);
        }
        for (int n = 0; reads && reads->kind == JSON_ARRAY && n < reads->count; n++) {
            const char *edge = json_str(reads->items[n]);
            if (!edge) continue;
            f->reads |= strcmp(edge, "pressed") == 0 ? KEY_HELD : strcmp(edge, "down") == 0 ? KEY_DOWN : strcmp(edge, "up") == 0 ? KEY_UP : 0u;
        }
        const json *chosen = json_get(j, "chosen");
        if (chosen && !f->chosen_file && json_str(json_get(chosen, "file"))) {
            f->chosen_file = json_dup(chosen, "file");
            f->chosen_line = json_int(json_get(chosen, "line"), 0);
            f->chosen_code = json_dup(chosen, "code");
        }
    }
    if (k->code_count || !codes || codes->kind != JSON_ARRAY) return;
    k->codes = grab(sizeof *k->codes * (size_t)(codes->count + 1));
    for (int i = 0; i < codes->count; i++) {
        const json *c = codes->items[i];
        if (c->kind != JSON_ARRAY || c->count != 3 || c->items[0]->kind != JSON_NUMBER) continue;
        const char *name = json_str(c->items[1]), *part = json_str(c->items[2]);
        if (!name || !part) continue;
        k->codes[k->code_count++] = (key_code){(int)c->items[0]->number, dup(name), dup(part)};
    }
    qsort(k->codes, (size_t)k->code_count, sizeof *k->codes, compare_key_codes);
}

// The tag of the code's of that name, which the field's objects are given the component of; NULL for none
static map_tag *tag_known(project *p, const char *tag)
{
    return (map_tag *)tag_named(p, tag);
}

// The tags the code names, said where a field is given another: "Dead", "Enemy" (malloc'd)
static char *tags_there(const project *p)
{
    text t = {0};
    puts_(&t, "");
    for (int i = 0; i < p->tag_count; i++) putf(&t, "%s\"%s\"", i ? ", " : "", p->tags[i].tag);
    if (!p->tag_count) puts_(&t, "(none)");
    return t.s;
}

// The tag a field is declared with, from its default as the facts write it (`"Enemy"`, a Purr literal), where no
// assembly said it: one whose class is another assembly's than the code that reads it as a tag. NULL for none.
static char *tag_declared(const map_field *field)
{
    const char *v = field->initial;
    const size_t n = v ? strlen(v) : 0;
    if (n < 3 || v[0] != '"' || v[n - 1] != '"' || memchr(v + 1, '\\', n - 2)) return NULL;
    char *tag = grab(n - 1);
    memcpy(tag, v + 1, n - 2);
    return tag;
}

static void tag_fields_resolve(project *p)
{
    for (int i = 0; i < p->keys->tag_count; i++) {
        tag_field *f = &p->keys->tag_items[i];
        if (!f->has && !f->set && !f->number && !f->searching) continue;
        if (f->number && f->text) {
            say_error_at(NULL, 0, 0, "%s.%s is used as a tag in two assemblies. Use it as a tag only in the assembly that declares "
                         "%s, and call a method there from the other one",
                    f->component, f->field, f->component);
            p->failed = true;
        }
        if (f->chosen_file) {
            say_error_at(f->chosen_file, f->chosen_line, 0,
                         "`%s` sets %s.%s at runtime, but the code uses it as a tag, which must be known when "
                         "compiling. Set it to a constant (`%s = \"Boss\";`), or store an enum and test each tag "
                         "separately", f->chosen_code ? f->chosen_code : f->field, f->component, f->field, f->field);
            p->failed = true;
        }
        for (int c = 0; c < p->component_count; c++) {
            map_component *m = &p->components[c];
            if (!m->identity || strcmp(m->name, f->component) != 0) continue;
            for (int n = 0; n < m->field_count; n++) {
                if (strcmp(m->fields[n].name, f->field) != 0) continue;
                m->fields[n].tagged = f;
                if (f->declared) continue;
                char *tag = tag_declared(&m->fields[n]);
                tag_add(f, tag);
                free(tag);
            }
        }
        for (int t = 0; t < f->tag_count; t++) {
            map_tag *tag = tag_known(p, f->tags[t]);
            if (tag && !tag_searchable(f, f->tags[t])) {
                char *can = tags_searched(f);
                say_error_at(NULL, 0, 0, "%s.%s is set to the tag \"%s\", but the assembly that searches by it only knows these tags: "
                             "%s. Use \"%s\" in its code, like `CompareTag(\"%s\")`",
                        f->component, f->field, f->tags[t], can, f->tags[t], f->tags[t]);
                free(can);
                p->failed = true;
            }
            if (tag) {
                tag->set = tag->set || f->set;
                continue;
            }
            char *there = tags_there(p);
            say_error_at(NULL, 0, 0, "%s.%s is declared with the tag \"%s\", which no simulated code uses. Use it in code, like "
                         "`CompareTag(\"%s\")`, or declare the field with a tag the code uses: %s",
                    f->component, f->field, f->tags[t], f->tags[t], there);
            free(there);
            p->failed = true;
        }
    }
}

// Once every assembly's facts are read: each field the code reads as a key is marked where its class's fields are,
// so writing an object's value of it is where the key is met (key_seen). What an assembly gives a field another reads
// as a key, while the game runs, is said here: the lowering says it where one assembly does both. The same for the
// fields read as tags, after the tags are sorted.
static void keys_resolve(project *p)
{
    if (!p->keys) return;
    tag_fields_resolve(p);
    for (int i = 0; i < p->keys->count; i++) {
        key_field *f = &p->keys->items[i];
        if (!f->reads) continue;
        if (f->chosen_file) {
            say_error_at(f->chosen_file, f->chosen_line, 0,
                         "`%s` sets %s.%s at runtime, but the code uses it as a key, which must be known when "
                         "compiling. Set it to a constant (`%s = KeyCode.F;`). For rebindable keys, read the key in plain "
                         "C# and call a [Command]", f->chosen_code ? f->chosen_code : f->field, f->component, f->field,
                         f->field);
            p->failed = true;
        }
        for (int c = 0; c < p->component_count; c++) {
            map_component *m = &p->components[c];
            if (!m->identity || strcmp(m->name, f->component) != 0) continue;
            for (int n = 0; n < m->field_count; n++) {
                if (strcmp(m->fields[n].name, f->field) == 0) m->fields[n].keyed = f;
            }
        }
    }
}

// The key Unity saved for an object's field the code reads as a key: one the field can be from now on, or an error
// for one the devices have none for. `value` is the YAML's number; KeyCode.None (0) is no key.
static void key_seen(project *p, key_field *f, const char *value, const char *file, const char *object)
{
    if (!value || !*value) return;
    char *end = NULL;
    const long code = strtol(value, &end, 10);
    if (end == value || *end || code == 0) return;
    if (!key_code_of(p->keys, (int)code)) {
        say_error_at(file, 0, 0, "%s has %s.%s set to KeyCode %ld in the Inspector, which isn't supported. Use "
                     KEYS_THERE ", or None for no key", object, f->component, f->field, code);
        p->failed = true;
        return;
    }
    key_add(f, (int)code);
}

// The tag Unity saved for an object's field the code reads as a tag: one the field can be from now on, or an error
// for one the code names nowhere, whose component no object was given. The empty text is no tag.
static void tag_seen(project *p, tag_field *f, const char *value, const char *file, const char *object)
{
    if (!value || !*value) return;
    map_tag *tag = tag_known(p, value);
    if (!tag) {
        char *there = tags_there(p);
        say_error_at(file, 0, 0, "%s has %s.%s set to the tag \"%s\" in the Inspector, which no simulated code uses. Use it "
                     "in code, like `CompareTag(\"%s\")`, or set the field to a tag the code uses: %s", object,
                     f->component, f->field, value, value, there);
        free(there);
        p->failed = true;
        return;
    }
    if (!tag_searchable(f, value)) {
        char *can = tags_searched(f);
        say_error_at(file, 0, 0, "%s has %s.%s set to the tag \"%s\" in the Inspector, but the assembly that searches by it "
                     "(`FindGameObjectsWithTag`) doesn't use that tag. Use it there, like `CompareTag(\"%s\")`, or set "
                     "the field to one it uses: %s", object, f->component, f->field, value, value, can);
        free(can);
        p->failed = true;
        return;
    }
    tag->set = tag->set || f->set;
    tag_add(f, value);
}

// An object's value of a field kept as a number: the tag's member, as Unity saved its name; `default` for none (the
// empty text) and for a tag the code names nowhere, which tag_seen refuses. False where Unity saved none.
static bool put_tag_number(const project *p, const char *value, text *t)
{
    if (!value) return false;
    const map_tag *tag = *value ? tag_named(p, value) : NULL;
    if (tag) putf(t, "UnityEngine.Tag.%s", tag->name);
    else puts_(t, "default");
    return true;
}

// The functions of every field the code reads as a tag, in their names' order, as the lowering writes them
static void tag_fields_declarations(const project *p, text *t, bool *any)
{
    int *order = grab(sizeof *order * (size_t)(p->keys->tag_count + 1));
    int count = 0;
    for (int i = 0; i < p->keys->tag_count; i++) {
        if (!p->keys->tag_items[i].has && !p->keys->tag_items[i].set) continue;
        int at = count++;
        while (at > 0 && strcmp(p->keys->tag_items[order[at - 1]].functions, p->keys->tag_items[i].functions) > 0) {
            order[at] = order[at - 1];
            at--;
        }
        order[at] = i;
    }
    // The tags as numbers, once a field is kept as one (the lowering's TagNumberDeclarations writes the same)
    bool numbered = false;
    for (int i = 0; i < p->keys->tag_count && !numbered; i++) numbered = p->keys->tag_items[i].number;
    if (numbered && p->tag_count > 0) {
        if (*any) puts_(t, "\n");
        *any = true;
        puts_(t, "// A field read as a tag holds which of the tags the code names it is: a number, 0 for none\n"
                 "namespace UnityEngine\n{\n    enum Tag\n    {\n");
        for (int i = 0; i < p->tag_count; i++) putf(t, "        %s%s,\n", p->tags[i].name, i == 0 ? " = 1" : "");
        puts_(t, "    }\n\n    // Its name, read as text: \"\" for none\n    string TagName(Tag tag)\n    {\n        switch (tag)\n        {\n");
        for (int i = 0; i < p->tag_count; i++) {
            putf(t, "            case Tag.%s: return ", p->tags[i].name);
            put_string(t, p->tags[i].tag);
            puts_(t, ";\n");
        }
        puts_(t, "        }\n        return \"\";\n    }\n}\n");
    }
    for (int o = 0; o < count; o++) {
        const tag_field *f = &p->keys->tag_items[order[o]];
        if (o == 0) {
            if (*any) puts_(t, "\n");
            puts_(t, "// The tags a string field of a simulated class read as a tag can be: the one it is declared with, those its code gives it\n"
                     "// and those the Inspector gives its objects; an entity has none of the others\n");
        } else {
            puts_(t, "\n");
        }
        *any = true;
        putf(t, "namespace %s\n{\n", f->functions);
        // A field kept as a number is a `switch` of the tags' members; one read as text tests it
        int known = 0;
        for (int k = 0; k < f->tag_count; k++) known += tag_named(p, f->tags[k]) != NULL;
        const bool cases = f->number && known > 0;
        if (f->has) {
            putf(t, "    bool Has(World world, Entity entity, %s tag)\n    {\n", f->number ? "UnityEngine.Tag" : "string");
            if (cases) puts_(t, "        switch (tag)\n        {\n");
            for (int k = 0; k < f->tag_count; k++) {
                const map_tag *tag = tag_named(p, f->tags[k]);
                if (!tag) continue;
                if (f->number) {
                    putf(t, "            case UnityEngine.Tag.%s: return world.Has<UnityEngine.Tags.%s>(entity);\n", tag->name, tag->name);
                    continue;
                }
                puts_(t, "        if (tag == ");
                put_string(t, f->tags[k]);
                putf(t, ") return world.Has<UnityEngine.Tags.%s>(entity);\n", tag->name);
            }
            if (cases) puts_(t, "        }\n");
            puts_(t, "        return false;\n    }\n");
        }
        if (f->set) {
            putf(t, "%s    void Set(Entity entity, %s tag)\n    {\n", f->has ? "\n" : "", f->number ? "UnityEngine.Tag" : "string");
            if (cases) puts_(t, "        switch (tag)\n        {\n");
            for (int k = 0; k < f->tag_count; k++) {
                const map_tag *tag = tag_named(p, f->tags[k]);
                if (!tag) continue;
                if (f->number) {
                    putf(t, "            case UnityEngine.Tag.%s: UnityEngine.SetTag.%s(entity); break;\n", tag->name, tag->name);
                    continue;
                }
                puts_(t, "        if (tag == ");
                put_string(t, f->tags[k]);
                putf(t, ") UnityEngine.SetTag.%s(entity);\n", tag->name);
            }
            if (cases) puts_(t, "        }\n");
            puts_(t, "    }\n");
        }
        puts_(t, "}\n");
    }
    free(order);
}

// The functions of every field the code reads as a key, in their names' order, as the lowering of a folder's C# writes
// them: after `before` (the tags' text, or NULL), which this frees. NULL where there are neither.
static char *keys_declarations(project *p, char *before)
{
    if (!p->keys) return before;
    text t = {0};
    puts_(&t, before ? before : "");
    bool any = before != NULL, keys = false;
    tag_fields_declarations(p, &t, &any);
    // In the functions' order, which is the same wherever the project is built
    int *order = grab(sizeof *order * (size_t)(p->keys->count + 1));
    int count = 0;
    for (int i = 0; i < p->keys->count; i++) {
        if (!p->keys->items[i].reads) continue;
        int at = count++;
        while (at > 0 && strcmp(p->keys->items[order[at - 1]].functions, p->keys->items[i].functions) > 0) {
            order[at] = order[at - 1];
            at--;
        }
        order[at] = i;
    }
    static const struct { unsigned read; const char *name, *edge; } edges[] = {
        {KEY_HELD, "Held", "pressed"}, {KEY_DOWN, "Down", "down"}, {KEY_UP, "Up", "up"}};
    for (int o = 0; o < count; o++) {
        const key_field *f = &p->keys->items[order[o]];
        if (!keys) {
            if (any) puts_(&t, "\n");
            puts_(&t, "// The keys a KeyCode field of a simulated class can be: the one it is declared with, those its code gives it and\n"
                      "// those the Inspector gives its objects, each read as Unity reads the key; any other is never held\n");
        } else {
            puts_(&t, "\n");
        }
        any = keys = true;
        putf(&t, "namespace %s\n{\n", f->functions);
        bool first = true;
        for (size_t e = 0; e < sizeof edges / sizeof edges[0]; e++) {
            if (!(f->reads & edges[e].read)) continue;
            putf(&t, "%s    bool %s(Devices devices, int key)\n    {\n        switch (key)\n        {\n", first ? "" : "\n", edges[e].name);
            first = false;
            for (int c = 0; c < f->code_count; c++) {
                const key_code *code = key_code_of(p->keys, f->codes[c]);
                if (code) putf(&t, "            case %d: return devices.%s.%s; // KeyCode.%s\n", code->code, code->part, edges[e].edge, code->name);
            }
            puts_(&t, "            default: return false;\n        }\n    }\n");
        }
        puts_(&t, "}\n");
        // A key some assembly's code gives the field by name that the devices have none for: the lowering says it
        // where the same assembly reads the field
        for (int c = 0; c < f->code_count; c++) {
            if (key_code_of(p->keys, f->codes[c])) continue;
            say_error_at(NULL, 0, 0, "the game's code sets %s.%s to KeyCode %d, which isn't supported. Use " KEYS_THERE "",
                    f->component, f->field, f->codes[c]);
            p->failed = true;
        }
    }
    free(order);
    if (!any) {
        free(t.s);
        return before;
    }
    free(before);
    return t.s;
}

static void keys_free(project *p)
{
    if (!p->keys) return;
    for (int i = 0; i < p->keys->count; i++) {
        key_field *f = &p->keys->items[i];
        free(f->component);
        free(f->field);
        free(f->functions);
        free(f->codes);
        free(f->chosen_file);
        free(f->chosen_code);
    }
    free(p->keys->items);
    for (int i = 0; i < p->keys->code_count; i++) {
        free(p->keys->codes[i].name);
        free(p->keys->codes[i].part);
    }
    free(p->keys->codes);
    for (int i = 0; i < p->keys->tag_count; i++) {
        tag_field *f = &p->keys->tag_items[i];
        free(f->component);
        free(f->field);
        free(f->functions);
        for (int k = 0; k < f->tag_count; k++) free(f->tags[k]);
        free(f->tags);
        free(f->chosen_file);
        free(f->chosen_code);
        for (int k = 0; k < f->searched_count; k++) free(f->searched[k]);
        free(f->searched);
    }
    free(p->keys->tag_items);
    free(p->keys);
    p->keys = NULL;
}
