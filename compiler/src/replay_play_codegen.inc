// How a replay file's match is played by hand (purr/replay_play.h, purr/consensus_replay.h): what a player can send, their
// input and the game's commands, read from JSON by the names the state has them by, and a schema that says so. As the state
// (replay_state_codegen.inc), for the replay reactor alone: no game has it, and no identity says there is any.

// Whether a value of `t` can be said by hand
static bool play_reads(const type t)
{
    if (t.kind == TY_MAP || t.kind == TY_SET || t.kind == TY_GRID) return false; // No command carries one
    if (t.kind == TY_LIST) return play_reads(list_elem(t.decl));
    if (t.kind == TY_ARRAY) return play_reads(t.decl->fields.items[0].type);
    return replay_says(t);
}

static bool play_field(const field *f)
{
    return !f->hidden && !f->last_of && play_reads(f->type);
}

// A field by the name its author knows it by: what the game's code reads there, where a frontend made the field for that
static str play_name(const field *f)
{
    const attribute *reads = input_reads(f);
    if (!reads) return f->name;
    const str said = reads->values.items[0]->text; // As it's written, its quotes escaped
    sb out = {0};
    for (int i = 0; i < said.len; i++) {
        if (said.ptr[i] == '\\' && i + 1 < said.len) i++;
        sb_putn(&out, &said.ptr[i], 1);
    }
    return (str){out.data, out.len};
}

// The types with a reader of their own, for a struct can hold a list of itself
static void play_reach(decl_list *out, const type t)
{
    if (!play_reads(t) || !t.decl || (t.kind != TY_STRUCT && t.kind != TY_LIST && t.kind != TY_ARRAY)) return;
    for (int i = 0; i < out->count; i++) {
        if (out->items[i] == t.decl) return;
    }
    vec_push(*out, t.decl);
    for (int i = 0; i < t.decl->fields.count; i++) {
        if (t.decl->optional_of || t.kind != TY_STRUCT || play_field(&t.decl->fields.items[i])) play_reach(out, t.decl->fields.items[i].type);
    }
    if (t.kind == TY_LIST) play_reach(out, list_elem(t.decl));
}

static const char *play_reader(const type t)
{
    sb b = {0};
    if (t.kind == TY_LIST) sb_printf(&b, "purr_play_read_list%d", t.decl->index);
    else if (t.kind == TY_ARRAY) sb_printf(&b, "purr_play_read_array%d", t.decl->index);
    else sb_printf(&b, "purr_play_read_%s", type_cname(t.decl));
    return b.data;
}

// The type as the schema has it, whole: a struct's own fields in it, but where it's inside itself
static void play_schema_fields(sb *o, const decl *d, const int depth);
static void play_schema_type(sb *o, const type t, const int depth)
{
    const char *const *places;
    char kind;
    const int parts = json_vector_parts(t, &places, &kind);
    if (t.kind == TY_QUATERNION || t.kind == TY_COLOR || t.kind == TY_RECT) {
        sb_printf(o, "\"type\":\"%s\"", t.kind == TY_QUATERNION ? "quaternion" : t.kind == TY_COLOR ? "color" : "rect");
        return;
    }
    if (parts) {
        sb_printf(o, "\"type\":\"%s%d\"", kind == 'f' ? "float" : kind == 'd' ? "double" : "int", parts);
        return;
    }
    switch (t.kind) {
    case TY_BOOL: sb_put(o, "\"type\":\"bool\""); return;
    case TY_BYTE: sb_put(o, "\"type\":\"byte\""); return;
    case TY_CHAR: sb_put(o, "\"type\":\"char\""); return;
    case TY_INT: sb_put(o, "\"type\":\"int\""); return;
    case TY_LONG: sb_put(o, "\"type\":\"long\""); return;
    case TY_FLOAT: sb_put(o, "\"type\":\"float\""); return;
    case TY_DOUBLE: sb_put(o, "\"type\":\"double\""); return;
    case TY_STRING: sb_put(o, "\"type\":\"string\""); return;
    case TY_PLAYER: sb_put(o, "\"type\":\"player\""); return;
    case TY_ENTITY: sb_put(o, "\"type\":\"entity\""); return;
    case TY_ENUM:
        sb_put(o, t.decl->is_flags ? "\"type\":\"flags\",\"values\":[" : "\"type\":\"enum\",\"values\":[");
        for (int i = 0; i < t.decl->members.count; i++) {
            if (i) sb_put(o, ",");
            replay_json_text(o, t.decl->members.items[i].name.ptr, t.decl->members.items[i].name.len);
        }
        sb_put(o, "]");
        return;
    case TY_LIST:
        sb_put(o, "\"type\":\"list\",\"of\":{");
        play_schema_type(o, list_elem(t.decl), depth + 1);
        sb_put(o, "}");
        return;
    case TY_ARRAY:
        sb_printf(o, "\"type\":\"array\",\"length\":%d,\"of\":{", t.decl->array_length);
        play_schema_type(o, t.decl->fields.items[0].type, depth + 1);
        sb_put(o, "}");
        return;
    default: break;
    }
    if (t.decl->optional_of) {
        play_schema_type(o, t.decl->fields.items[0].type, depth);
        sb_put(o, ",\"optional\":true");
        return;
    }
    sb_put(o, "\"type\":\"struct\",\"fields\":[");
    if (depth < 8) play_schema_fields(o, t.decl, depth + 1);
    sb_put(o, "]");
}

static void play_schema_fields(sb *o, const decl *d, const int depth)
{
    int n = 0;
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (!play_field(f)) continue;
        sb_put(o, n++ ? ",{\"name\":" : "{\"name\":");
        const str name = play_name(f);
        replay_json_text(o, name.ptr, name.len);
        if (input_reads(f)) { // The state has it by the field's own
            sb_put(o, ",\"field\":");
            replay_json_text(o, f->name.ptr, f->name.len);
        }
        sb_put(o, ",");
        play_schema_type(o, f->type, depth);
        sb_put(o, "}");
    }
}

// What reads a value of `t` into `place`, in a function that gives false once anything is wrong
static void play_read(sb *o, const type t, const char *place, const char *in)
{
    static const char *const box[] = {"x", "y", "width", "height"};
    const char *const *places;
    char kind;
    int parts = json_vector_parts(t, &places, &kind);
    if (t.kind == TY_RECT) {
        parts = 4;
        places = box;
        kind = 'f';
    }
    if (parts) {
        sb_printf(o, "%s{\n%s    static const char *const parts[] = {", in, in);
        for (int i = 0; i < parts; i++) {
            const char *part = strrchr(places[i], '.');
            sb_printf(o, "%s\"%s\"", i ? ", " : "", part ? part + 1 : places[i]);
        }
        sb_printf(o, "};\n%s    if (!purr_play_numbers(p, &%s, '%c', %d, parts)) return false;\n%s}\n", in, place, kind, parts, in);
        return;
    }
    switch (t.kind) {
    case TY_BOOL: sb_printf(o, "%sif (!purr_play_bool(p, &%s)) return false;\n", in, place); return;
    case TY_CHAR: sb_printf(o, "%sif (!purr_play_char(p, &%s)) return false;\n", in, place); return;
    case TY_FLOAT: sb_printf(o, "%sif (!purr_play_float(p, &%s)) return false;\n", in, place); return;
    case TY_DOUBLE: sb_printf(o, "%sif (!purr_play_double(p, &%s)) return false;\n", in, place); return;
    case TY_STRING: sb_printf(o, "%sif (!purr_play_text(p, &%s)) return false;\n", in, place); return;
    case TY_ENTITY: sb_printf(o, "%sif (!purr_play_entity(p, &%s)) return false;\n", in, place); return;
    case TY_BYTE:
    case TY_INT:
    case TY_LONG:
    case TY_PLAYER: {
        const char *least = t.kind == TY_INT ? "INT32_MIN" : t.kind == TY_LONG ? "INT64_MIN" : "0";
        const char *most = t.kind == TY_INT ? "INT32_MAX" : t.kind == TY_LONG ? "INT64_MAX" : t.kind == TY_BYTE ? "255" : "PURR_GAME_PLAYERS";
        const char *none = t.kind == TY_PLAYER ? "!purr_json_null(&p->j) && " : ""; // As the state has nobody
        sb_printf(o, "%s{\n%s    int64_t n = 0;\n%s    if (%s!purr_play_int(p, %s, %s, &n)) return false;\n", in, in, in, none, least, most);
        if (t.kind == TY_PLAYER) sb_printf(o, "%s    %s.id = (uint32_t)n;\n%s}\n", in, place, in);
        else sb_printf(o, "%s    %s = (%s)n;\n%s}\n", in, place, c_type(t), in);
        return;
    }
    case TY_ENUM: {
        const decl *d = t.decl;
        sb_printf(o, "%s{\n", in);
        if (d->members.count) {
            sb_printf(o, "%s    static const char *const names[] = {", in);
            for (int i = 0; i < d->members.count; i++) sb_printf(o, "%s\"" STR_FMT "\"", i ? ", " : "", STR_ARG(d->members.items[i].name));
            sb_printf(o, "};\n%s    static const int64_t numbers[] = {", in);
            for (int i = 0; i < d->members.count; i++) sb_printf(o, "%s%lldLL", i ? ", " : "", (long long)d->members.items[i].number);
            sb_put(o, "};\n");
        }
        const char *held = d->members.count ? "names, numbers" : "NULL, NULL";
        sb_printf(o, "%s    int64_t n;\n%s    if (!purr_play_enum(p, %s, %d, %s, %s, %s, &n)) return false;\n", in, in, held, d->members.count,
                  d->width == 1 || d->width == 2 ? "0" : "INT32_MIN", d->width == 1 ? "255" : d->width == 2 ? "65535" : "INT32_MAX",
                  d->is_flags ? "true" : "false");
        if (d->is_flags) sb_printf(o, "%s    n &= %lldLL;\n", in, (long long)d->flags_union);
        sb_printf(o, "%s    %s = (%s)n;\n%s}\n", in, place, c_type(t), in);
        return;
    }
    default: sb_printf(o, "%sif (!%s(p, &%s)) return false;\n", in, play_reader(t), place); return;
    }
}

// The names of what a caller can say, then a case for each: `devices` and the camera are an input's own
static void gen_play_fields(gen *g, sb *o, const decl *d, const char *lv, const bool input)
{
    const program *prog = g->prog;
    sb names = {0}, cases = {0};
    int n = 0;
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        const bool camera = input && prog->camera_sent && f->type.kind == TY_STRUCT && f->type.decl == prog->camera_sent && str_eq_c(f->name, "purrCamera");
        const bool devices = input && f->type.kind == TY_RECORD && f->type.decl == prog->devices;
        sb place = {0};
        sb_printf(&place, "%s%s", lv, field_cname(f));
        if (camera) {
            sb_put(&names, n ? ", \"camera\"" : "\"camera\"");
            sb_printf(&cases, "        case %d:\n            _Static_assert(sizeof %s == sizeof(purr_camera_sent), \"the camera as it's sent\");\n"
                              "            {\n                purr_camera_sent camera;\n                memcpy(&camera, &%s, sizeof camera);\n"
                              "                if (!purr_play_camera(p, &camera)) return false;\n                memcpy(&%s, &camera, sizeof camera);\n"
                              "            }\n            break;\n", n++, place.data, place.data, place.data);
        }
        for (int k = 0; devices && k < prog->device_leaves.count; k++) {
            if (!(prog->device_uses[k / 64] & ((uint64_t)1 << (k % 64)))) continue;
            const device_leaf *leaf = &prog->device_leaves.items[k];
            const bool button = leaf->field->type.kind == TY_RECORD;
            sb at = {0};
            sb_printf(&at, "%s.%s%s", place.data, leaf->path, button ? ".pressed" : "");
            sb_printf(&names, "%s\"%s\"", n ? ", " : "", leaf->path);
            sb_printf(&cases, "        case %d:\n", n++);
            play_read(&cases, button ? (type){TY_BOOL, NULL} : leaf->field->type, at.data, "            ");
            sb_put(&cases, "            break;\n");
        }
        if (camera || devices || !play_field(f)) continue;
        if (n) sb_put(&names, ", ");
        const str name = play_name(f);
        replay_c_text(&names, name.ptr, name.len);
        sb_printf(&cases, "        case %d:\n", n++);
        play_read(&cases, f->type, place.data, "            ");
        sb_put(&cases, "            break;\n");
    }
    if (n) sb_printf(o, "    static const char *const names[] = {%s};\n", names.data);
    sb_printf(o, "    if (!purr_play_object(p)) return false;\n    for (int32_t i; (i = purr_play_field(p, %s, %d)) >= 0;) {\n", n ? "names" : "NULL", n);
    if (n) sb_printf(o, "        const size_t was = purr_play_enter(p, names[i]);\n        switch (i) {\n%s        default: break;\n        }\n"
                        "        purr_play_exit(p, was);\n", cases.data);
    sb_put(o, "    }\n");
}

static void gen_play_reader(gen *g, const decl *d)
{
    sb *o = &g->c;
    const type t = {d->kind == DECL_LIST ? TY_LIST : d->array_length && d->kind != DECL_STRUCT ? TY_ARRAY : TY_STRUCT, (decl *)d};
    sb_printf(o, "PURR_HELPER bool %s(purr_play_reader *p, %s *v)\n{\n", play_reader(t), t.kind == TY_LIST ? "purr_list" : c_type(t));
    if (t.kind == TY_LIST) {
        const type e = list_elem(d);
        sb_printf(o, "    *v = (purr_list){0};\n    if (!purr_play_array(p)) return false;\n"
                     "    for (int32_t i = 0; purr_json_item(&p->j, (uint32_t)sizeof(%s)); i++) {\n"
                     "        const size_t was = purr_play_enter_item(p, i);\n        %s e = ", elem_ctype(e), elem_ctype(e));
        gen_json_default(g, o, e);
        sb_put(o, ";\n");
        play_read(o, e, "e", "        ");
        sb_printf(o, "        %s *kept = purr_list_add(v, (uint32_t)sizeof e, PURR_IN_SCRATCH);\n"
                     "        if (!kept) return false;\n        *kept = e;\n        purr_play_exit(p, was);\n    }\n"
                     "    return !p->j.failed || purr_play_wants(p, \"a list\");\n}\n\n", elem_ctype(e));
        return;
    }
    if (t.kind == TY_ARRAY) {
        sb_printf(o, "    if (!purr_play_array(p)) return false;\n    for (int32_t i = 0; purr_json_item(&p->j, 0); i++) {\n"
                     "        if (i == %d) return purr_play_wants(p, \"%d values at most\");\n        const size_t was = purr_play_enter_item(p, i);\n",
                  d->array_length, d->array_length);
        play_read(o, d->fields.items[0].type, "v->at[i]", "        ");
        sb_put(o, "        purr_play_exit(p, was);\n    }\n    return !p->j.failed || purr_play_wants(p, \"a list\");\n}\n\n");
        return;
    }
    if (d->optional_of) {
        sb value = {0};
        sb_printf(&value, "v->%s", field_cname(&d->fields.items[0]));
        sb_printf(o, "    if (purr_json_null(&p->j)) {\n        *v = (%s){0};\n        return true;\n    }\n", type_cname(d));
        play_read(o, d->fields.items[0].type, value.data, "    ");
        sb_printf(o, "    v->%s = true;\n    return true;\n}\n\n", field_cname(&d->fields.items[1]));
        return;
    }
    sb_put(o, "    (void)v;\n");
    gen_play_fields(g, o, d, "v->", false);
    sb_put(o, "    return !p->j.failed;\n}\n\n");
}

// What a player who takes a seat, or whose recording ends, holds: the input's defaults, but for its [Absolute] fields and
// the camera, which are as they were (its buttons let go of too)
static void gen_play_let_go(gen *g, const decl *input)
{
    sb *o = &g->c;
    const char *name = type_cname(input);
    sb_printf(o, "void purr_play_let_go(void *input, const void *held)\n{\n    const %s *in = held;\n    %s purr_declared = ", name, name);
    gen_value(g, o, input, NULL, 0);
    sb_put(o, ";\n    if (in) {\n");
    const sent_fields sent = sent_fields_of(g->prog);
    for (int i = 0; i < sent.count; i++) {
        if (field_absolute(sent.items[i].f)) gen_keep_input(o, sent.items[i].at, sent.items[i].f->type, 0, "in->");
    }
    sb_put(o, "    }\n    memcpy(input, &purr_declared, sizeof purr_declared);\n}\n\n");
}

static void gen_replay_play(gen *g)
{
    const program *prog = g->prog;
    const decl *input = prog->input;
    sb *o = &g->c;
    sb schema = {0};
    decl_list read = {0};
    sb_put(&g->h, "\n#define PURR_REPLAY_PLAY 1\n#include \"purr/replay_play.h\"\nconst void *purr_play_schema_text(void);\n");
    if (input) sb_put(&g->h, "#define PURR_PLAY_INPUTS 1\nvoid purr_play_let_go(void *input, const void *held);\n"
                             "bool purr_play_read_input(purr_play_reader *p, void *input);\n");
    if (prog->command_types.count) sb_put(&g->h, "#define PURR_PLAY_COMMANDS 1\n"
                                                 "uint32_t purr_play_read_command(purr_play_reader *p, uint8_t *out, uint32_t capacity);\n");
    sb_put(o, "// The match played by hand (purr/replay_play.h)\n\n");
    for (int i = 0; input && i < input->fields.count; i++) if (play_field(&input->fields.items[i])) play_reach(&read, input->fields.items[i].type);
    for (int k = 0; k < prog->command_types.count; k++) {
        const decl *d = prog->command_types.items[k];
        if (d == prog->prepared_ack) continue;
        for (int i = 0; i < d->fields.count; i++) if (play_field(&d->fields.items[i])) play_reach(&read, d->fields.items[i].type);
    }
    for (int i = 0; i < read.count; i++) {
        const decl *d = read.items[i];
        const type t = {d->kind == DECL_LIST ? TY_LIST : d->array_length && d->kind != DECL_STRUCT ? TY_ARRAY : TY_STRUCT, (decl *)d};
        sb_printf(o, "PURR_HELPER bool %s(purr_play_reader *p, %s *v);\n", play_reader(t), t.kind == TY_LIST ? "purr_list" : c_type(t));
    }
    sb_put(o, "\n");
    for (int i = 0; i < read.count; i++) gen_play_reader(g, read.items[i]);

    sb_printf(&schema, "{\"version\":1,\"players\":%u,\"tickRate\":%u,\"world\":{\"meter\":%.9g,\"zUp\":%s,\"rightHanded\":%s,\"yDown\":%s},\"input\":",
              (unsigned)(prog->max_players ? prog->max_players : PURR_PLAYERS_DEFAULT), (unsigned)(prog->tick_rate ? prog->tick_rate : 60u),
              (double)prog->meter, prog->z_up ? "true" : "false", prog->right_handed ? "true" : "false", prog->y_down ? "true" : "false");
    if (input) {
        gen_play_let_go(g, input);
        sb_printf(o, "bool purr_play_read_input(purr_play_reader *p, void *input)\n{\n    %s *in = input;\n    (void)in;\n", type_cname(input));
        gen_play_fields(g, o, input, "in->", true);
        sb_put(o, "    return !p->j.failed;\n}\n\n");
        sb own = {0};
        play_schema_fields(&own, input, 0);
        sb_printf(&schema, "[%s", own.data ? own.data : "");
        bool some = own.len > 0;
        for (int i = 0; i < input->fields.count; i++) {
            const field *f = &input->fields.items[i];
            if (prog->camera_sent && f->type.kind == TY_STRUCT && f->type.decl == prog->camera_sent) {
                static const char *const floats[] = {"fieldOfView", "aspect", "nearClipPlane", "farClipPlane", "orthographicSize"};
                sb_printf(&schema, "%s{\"name\":\"camera\",\"type\":\"camera\",\"fields\":[{\"name\":\"position\",\"type\":\"double3\"},"
                                   "{\"name\":\"angles\",\"type\":\"double3\"}", some ? "," : "");
                for (int k = 0; k < 5; k++) sb_printf(&schema, ",{\"name\":\"%s\",\"type\":\"float\"}", floats[k]);
                sb_put(&schema, ",{\"name\":\"orthographic\",\"type\":\"bool\"}]}");
                some = true;
            }
            for (int k = 0; f->type.kind == TY_RECORD && f->type.decl == prog->devices && k < prog->device_leaves.count; k++) {
                if (!(prog->device_uses[k / 64] & ((uint64_t)1 << (k % 64)))) continue;
                const device_leaf *leaf = &prog->device_leaves.items[k];
                sb_printf(&schema, "%s{\"name\":\"%s\",", some ? "," : "", leaf->path);
                play_schema_type(&schema, leaf->field->type.kind == TY_RECORD ? (type){TY_BOOL, NULL} : leaf->field->type, 0);
                sb_put(&schema, "}");
                some = true;
            }
        }
        sb_put(&schema, "]");
    } else {
        sb_put(&schema, "null");
    }
    sb_put(&schema, ",\"commands\":[");
    // ["Name", target, {its values}], in that order: the name says what the rest is
    if (prog->command_types.count) {
        sb names = {0}, cases = {0};
        int n = 0;
        for (int k = 0; k < prog->command_types.count; k++) {
            const decl *d = prog->command_types.items[k];
            if (d == prog->prepared_ack) continue; // The engine's own
            const char *name = type_cname(d);
            if (n) {
                sb_put(&names, ", ");
                sb_put(&schema, ",");
            }
            replay_c_text(&names, d->qualified.ptr, d->qualified.len);
            sb_put(&schema, "{\"name\":");
            replay_json_text(&schema, d->qualified.ptr, d->qualified.len);
            sb_put(&schema, ",\"fields\":[");
            play_schema_fields(&schema, d, 0);
            sb_put(&schema, "]}");
            sb_printf(o, "static uint32_t purr_write_command_%s(purr_entity target, %s value, uint8_t *out, uint32_t capacity);\n", name, name);
            sb_printf(o, "PURR_HELPER bool purr_play_read_command_%s(purr_play_reader *p, %s *v)\n{\n    (void)v;\n", name, name);
            gen_play_fields(g, o, d, "v->", false);
            sb_put(o, "    return !p->j.failed;\n}\n\n");
            sb_printf(&cases, "    case %d: {\n        %s v = ", n++, name);
            gen_value(g, &cases, d, NULL, 0);
            sb_printf(&cases, ";\n        if (!purr_play_read_command_%s(p, &v)) return 0;\n        size = purr_write_command_%s(target, v, out, capacity);\n"
                              "        break;\n    }\n", name, name);
        }
        sb_put(o, "uint32_t purr_play_read_command(purr_play_reader *p, uint8_t *out, uint32_t capacity)\n{\n");
        if (n) sb_printf(o, "    static const char *const names[] = {%s};\n", names.data);
        else sb_put(o, "    static const char *const *const names = NULL;\n");
        sb_printf(o, "    purr_text text;\n    purr_entity target;\n    uint32_t size = 0;\n    int32_t command = -1;\n"
                     "    if (!purr_play_array(p) || !purr_json_item(&p->j, 0) || !purr_play_text(p, &text)) return 0;\n"
                     "    const purr_str name = purr_text_view(text);\n"
                     "    for (int32_t i = 0; i < %d; i++) if (strlen(names[i]) == (size_t)name.bytes && !memcmp(names[i], name.ptr, (size_t)name.bytes)) command = i;\n"
                     "    if (command < 0) {\n        purr_play_wrong(p, \"This game has no command \\\"%%.*s\\\". The schema lists those it has.\", (int)(name.bytes > 64 ? 64 : name.bytes), name.ptr);\n"
                     "        return 0;\n    }\n"
                     "    purr_play_enter(p, \"target\");\n    if (!purr_json_item(&p->j, 0) || !purr_play_entity(p, &target)) return 0;\n    purr_play_exit(p, 0);\n"
                     "    if (names) purr_play_enter(p, names[command]);\n    if (!purr_json_item(&p->j, 0)) return 0;\n    switch (command) {\n%s    default: return 0;\n    }\n"
                     "    if (!size) purr_play_wrong(p, \"%%s has more in it than a command can hold.\", p->at);\n    return size;\n}\n\n", n, cases.data ? cases.data : "");
    }
    sb_put(&schema, "]}");
    sb_printf(o, "const void *purr_play_schema_text(void)\n{\n    static const struct {\n        uint32_t size;\n        char json[%d];\n    } schema = {%du,\n        ",
              schema.len + 1, schema.len);
    replay_c_text(o, schema.data, schema.len);
    sb_put(o, "};\n    return &schema;\n}\n\n");
}
