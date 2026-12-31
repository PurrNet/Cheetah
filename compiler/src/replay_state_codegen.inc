// The match's state as its replay file says it (purr/replay_state.h): a schema, and a function that writes every
// singleton's, player's input and entity's component's fields by it. Only for the replay reactor, whose C comes after
// the simulation's identity is known: a game's own build has none of it, and no identity says there is any. The match's
// alone, so what only views or the local world have never changes the file. A player's camera, which their input carries
// beside the game's own fields, is an input of its own, and as a recording has one (purr/replay_world.h).

#define REPLAY_COLUMNS 512 // A row's, at most: the fields past them aren't said
#define REPLAY_MEMBERS 512 // An enum's whose names the schema has

static bool embed_component_kept(const gen *g, const int c); // embed_codegen.inc

// Text as JSON, and JSON as C: names of the game's code, with nothing of either's escapes left in
static void replay_json_text(sb *o, const char *text, const int len)
{
    sb_put(o, "\"");
    for (int i = 0; i < len; i++) {
        const unsigned char c = (unsigned char)text[i];
        if (c == '"' || c == '\\') sb_printf(o, "\\%c", c);
        else if (c < 0x20) sb_printf(o, "\\u%04x", c);
        else sb_putn(o, &text[i], 1);
    }
    sb_put(o, "\"");
}

static void replay_c_text(sb *o, const char *text, const int len)
{
    sb_put(o, "\"");
    for (int i = 0; i < len; i++) {
        const unsigned char c = (unsigned char)text[i];
        if (i && i % 4096 == 0) sb_put(o, "\"\n        \""); // Before an escape, so none is cut
        if (c == '"' || c == '\\' || c == '?') sb_printf(o, "\\%c", c);
        else if (c < 0x20 || c >= 0x7F) sb_printf(o, "\\%03o", c);
        else sb_putn(o, &text[i], 1);
    }
    sb_put(o, "\"");
}

// Whether a value of `t` is one the replay can say: not C's resident state, a mesh, a function, or the engine's own
// structs (Random...), as for another program (embed_kept)
static bool replay_says(const type t)
{
    switch (t.kind) {
    case TY_BOOL: case TY_BYTE: case TY_CHAR: case TY_INT: case TY_LONG: case TY_FLOAT: case TY_DOUBLE:
    case TY_INT2: case TY_INT3: case TY_INT4: case TY_FLOAT2: case TY_FLOAT3: case TY_FLOAT4:
    case TY_DOUBLE2: case TY_DOUBLE3: case TY_DOUBLE4: case TY_QUATERNION: case TY_COLOR: case TY_RECT:
    case TY_ENTITY: case TY_PLAYER: case TY_STRING: case TY_ENUM:
    case TY_LIST: case TY_MAP: case TY_SET: case TY_GRID:
        return true;
    case TY_ARRAY:
        return replay_says(t.decl->fields.items[0].type);
    case TY_STRUCT:
        return t.decl->is_box ? replay_says(t.decl->fields.items[0].type) : !t.decl->builtin || t.decl->optional_of;
    default:
        return false;
    }
}

// The types a tagged value holds, each with a function that writes one (purr_replay_say_...)
static void replay_reach(decl_list *out, const type t)
{
    if (!replay_says(t) || !t.decl) return;
    if (t.kind == TY_ARRAY) {
        replay_reach(out, t.decl->fields.items[0].type);
        return;
    }
    if (t.kind != TY_STRUCT && t.kind != TY_ENUM && t.kind != TY_LIST && t.kind != TY_MAP && t.kind != TY_SET) return;
    for (int i = 0; i < out->count; i++) {
        if (out->items[i] == t.decl) return;
    }
    vec_push(*out, t.decl);
    if (t.kind == TY_ENUM) return;
    for (int i = 0; i < t.decl->fields.count; i++) {
        if (!t.decl->fields.items[i].hidden) replay_reach(out, t.decl->fields.items[i].type);
    }
}

// Where the field `f` of `d` is to read, in C: of the object `v`, whose fields are in its store, or of the value `v`
static void replay_part(sb *o, const decl *d, const field *f, const char *v)
{
    if (!d->is_shared) sb_printf(o, "%s.%s", v, field_cname(f));
    else sb_printf(o, "(*purr_sref_%s_%s(purr_objects_active(%du), %s))", type_cname(d), field_cname(f), d->shared_index, v);
}

// The tagged value of `lv`, a value of `t` in C as it's kept
static void replay_say(sb *o, const type t, const char *lv, const char *in, const int depth)
{
    const char *const *places;
    char kind;
    const int parts = json_vector_parts(t, &places, &kind);
    if (parts) {
        sb_printf(o, "%spurr_replay_list(o, %d);\n", in, parts);
        for (int i = 0; i < parts; i++) {
            sb_printf(o, "%spurr_replay_%s(o, %s.%s);\n", in, kind == 'f' ? "float" : kind == 'd' ? "double" : "int", lv, places[i]);
        }
        return;
    }
    switch (t.kind) {
    case TY_BOOL: sb_printf(o, "%spurr_replay_bool(o, %s);\n", in, lv); return;
    case TY_BYTE: case TY_CHAR: case TY_INT: case TY_LONG: sb_printf(o, "%spurr_replay_int(o, %s);\n", in, lv); return;
    case TY_FLOAT: sb_printf(o, "%spurr_replay_float(o, %s);\n", in, lv); return;
    case TY_DOUBLE: sb_printf(o, "%spurr_replay_double(o, %s);\n", in, lv); return;
    case TY_PLAYER: sb_printf(o, "%spurr_replay_int(o, %s.id);\n", in, lv); return;
    case TY_ENTITY: sb_printf(o, "%spurr_replay_entity(o, %s);\n", in, lv); return;
    case TY_RECT:
        sb_printf(o, "%spurr_replay_list(o, 4);\n%spurr_replay_float(o, %s.x);\n%spurr_replay_float(o, %s.y);\n"
                     "%spurr_replay_float(o, %s.width);\n%spurr_replay_float(o, %s.height);\n", in, in, lv, in, lv, in, lv, in, lv);
        return;
    case TY_STRING:
        sb_printf(o, "%s{\n%s    const purr_str text = purr_text_view(%s);\n%s    purr_replay_text(o, text.ptr, (int32_t)text.bytes);\n%s}\n",
                  in, in, lv, in, in);
        return;
    case TY_GRID: // Which chunks it has, not their cells
        sb_printf(o, "%s{\n%s    const purr_grid_dir *grid = purr_grid_dir_of(%s);\n%s    purr_replay_map(o, 1);\n"
                     "%s    purr_replay_said(o, \"chunks\");\n%s    purr_replay_int(o, grid ? (int64_t)grid->records : 0);\n%s}\n",
                  in, in, lv, in, in, in, in);
        return;
    case TY_ARRAY: {
        const int count = t.decl->array_length, most = count > 64 ? 64 : count;
        const type element = t.decl->fields.items[0].type;
        sb inner = {0}, item = {0};
        sb_printf(&inner, "%s    ", in);
        sb_printf(&item, "%s.at[i%d]", lv, depth);
        sb_printf(o, "%spurr_replay_list(o, %d);\n%sfor (int32_t i%d = 0; i%d < %d && !o->full; i%d++) {\n", in, most + (count > most), in, depth,
                  depth, most, depth);
        replay_say(o, element, item.data, inner.data, depth + 1);
        sb_printf(o, "%s}\n", in);
        if (count > most) sb_printf(o, "%spurr_replay_more(o, %d);\n", in, count - most);
        return;
    }
    case TY_LIST: sb_printf(o, "%spurr_replay_say_list%d(o, %s);\n", in, t.decl->index, lv); return;
    case TY_MAP:
    case TY_SET: sb_printf(o, "%spurr_replay_say_map%d(o, %s);\n", in, t.decl->index, lv); return;
    case TY_ENUM: sb_printf(o, "%spurr_replay_say_%s(o, (int64_t)%s);\n", in, type_cname(t.decl), lv); return;
    case TY_STRUCT:
        if (replay_says(t)) {
            sb_printf(o, "%spurr_replay_say_%s(o, &%s);\n", in, type_cname(t.decl), lv);
            return;
        }
        break;
    default: break;
    }
    sb_printf(o, "%spurr_replay_tag(o, 12u, NULL, 0u);\n", in);
}

// A struct, or one of a game's several inputs, which are structs in the one a player sends (send_inputs)
static bool replay_struct(const decl *d) { return d->kind == DECL_STRUCT || d->kind == DECL_INPUT; }

static void replay_say_head(sb *o, const decl *d)
{
    if (d->kind == DECL_ENUM) sb_printf(o, "PURR_HELPER void purr_replay_say_%s(purr_replay_writer *o, const int64_t v)", type_cname(d));
    else if (replay_struct(d)) sb_printf(o, "PURR_HELPER void purr_replay_say_%s(purr_replay_writer *o, const %s *v)", type_cname(d), type_cname(d));
    else if (d->kind == DECL_LIST) sb_printf(o, "PURR_HELPER void purr_replay_say_list%d(purr_replay_writer *o, const purr_list l)", d->index);
    else sb_printf(o, "PURR_HELPER void purr_replay_say_map%d(purr_replay_writer *o, const purr_map m)", d->index);
}

static void gen_replay_say(sb *o, const decl *d)
{
    replay_say_head(o, d);
    sb_put(o, "\n{\n");
    if (d->kind == DECL_ENUM) {
        for (int k = 0; k < d->members.count && k < REPLAY_MEMBERS; k++) {
            bool named = false;
            for (int before = 0; before < k; before++) named |= d->members.items[before].number == d->members.items[k].number;
            if (named) continue;
            sb_printf(o, "    if (v == %lldLL) {\n        purr_replay_said(o, ", (long long)d->members.items[k].number);
            replay_c_text(o, d->members.items[k].name.ptr, d->members.items[k].name.len);
            sb_put(o, ");\n        return;\n    }\n");
        }
        sb_put(o, "    purr_replay_int(o, v);\n");
    } else if (replay_struct(d) && d->optional_of) {
        sb value = {0};
        sb_printf(&value, "v->%s", field_cname(&d->fields.items[0]));
        sb_printf(o, "    if (!v->%s) {\n        purr_replay_tag(o, 0u, NULL, 0u);\n        return;\n    }\n", field_cname(&d->fields.items[1]));
        replay_say(o, d->fields.items[0].type, value.data, "    ", 0);
    } else if (replay_struct(d)) {
        // An object is said as the value it is, but for one that's in itself: that's not said again inside it
        if (d->is_shared) sb_printf(o, "    if (!purr_replay_into(o, %du, v->id)) return;\n", d->shared_index);
        if (d->is_box) {
            sb held = {0};
            replay_part(&held, d, &d->fields.items[0], "(*v)");
            replay_say(o, d->fields.items[0].type, held.data, "    ", 0);
            sb_put(o, "    purr_replay_out(o);\n}\n\n");
            return;
        }
        int fields = 0;
        for (int i = 0; i < d->fields.count; i++) fields += !d->fields.items[i].hidden;
        sb_printf(o, "    (void)v;\n    purr_replay_map(o, %d);\n", fields);
        for (int i = 0; i < d->fields.count; i++) {
            const field *f = &d->fields.items[i];
            if (f->hidden) continue;
            sb value = {0};
            if (d->is_shared) replay_part(&value, d, f, "(*v)");
            else sb_printf(&value, "v->%s", field_cname(f));
            sb_put(o, "    purr_replay_said(o, ");
            replay_c_text(o, f->name.ptr, f->name.len);
            sb_put(o, ");\n");
            replay_say(o, f->type, value.data, "    ", 0);
        }
        if (d->is_shared) sb_put(o, "    purr_replay_out(o);\n");
    } else if (d->kind == DECL_LIST) {
        const type element = list_elem(d);
        sb_printf(o, "    const int32_t count = purr_list_count(l), most = count > PURR_REPLAY_ITEMS ? PURR_REPLAY_ITEMS : count;\n"
                     "    purr_replay_list(o, most + (count > most));\n"
                     "    for (int32_t i = 0; i < most && !o->full; i++) {\n        %s e;\n"
                     "        const void *at = purr_list_at(l, i, (uint32_t)sizeof e);\n"
                     "        if (at) memcpy(&e, at, sizeof e);\n        else memset(&e, 0, sizeof e);\n", elem_ctype(element));
        replay_say(o, element, "e", "        ", 0);
        sb_put(o, "    }\n    if (count > most) purr_replay_more(o, count - most);\n");
    } else {
        // A set as a list, and a map as one where its keys aren't text or a number to name each value by
        const type key = d->fields.items[0].type;
        const bool plain = !d->is_set && key.kind != TY_STRUCT;
        sb_printf(o, "    const int32_t count = purr_map_count(m), most = count > PURR_REPLAY_ITEMS ? PURR_REPLAY_ITEMS : count;\n"
                     "    purr_replay_%s(o, most + (count > most));\n    int64_t order = 0;\n    int32_t next = 0;\n"
                     "    for (int32_t n = 0, i; n < most && !o->full && (i = purr_map_next(m, &purr_map%d_kind, &order, &next)) >= 0; n++) {\n"
                     "        const purr_map%d_entry *entry = purr_map_entry(m, i, &purr_map%d_kind);\n        %s k = entry->%s;\n",
                  plain ? "map" : "list", d->index, d->index, d->index, elem_ctype(key), field_cname(&d->fields.items[0]));
        if (!plain && !d->is_set) sb_put(o, "        purr_replay_map(o, 2);\n        purr_replay_said(o, \"key\");\n");
        replay_say(o, key, "k", "        ", 0);
        if (!d->is_set) {
            const type value = d->fields.items[1].type;
            if (!plain) sb_put(o, "        purr_replay_said(o, \"value\");\n");
            sb_printf(o, "        %s v = entry->%s;\n", elem_ctype(value), field_cname(&d->fields.items[1]));
            replay_say(o, value, "v", "        ", 0);
        }
        sb_put(o, "    }\n    if (count > most) {\n");
        if (plain) sb_put(o, "        purr_replay_said(o, \"...\");\n");
        sb_put(o, "        purr_replay_more(o, count - most);\n    }\n");
    }
    sb_put(o, "}\n\n");
}

// A row being made: its columns and tagged values, in the schema's JSON and in C
typedef struct replay_row {
    sb columns, managed, row, values;
    int count, size, tagged;
    decl_list in; // The classes whose object's fields are being made columns
} replay_row;

static void replay_column(replay_row *r, const char *name, const char *kind, const char *ctype, const int size, const char *value,
                          const decl *members)
{
    if (r->count == REPLAY_COLUMNS) return;
    sb_printf(&r->columns, "%s{\"name\":", r->count++ ? "," : "");
    replay_json_text(&r->columns, name, (int)strlen(name));
    sb_printf(&r->columns, ",\"type\":\"%s\",\"offset\":%d", kind, r->size);
    if (members && members->members.count <= REPLAY_MEMBERS) {
        sb_put(&r->columns, ",\"values\":{");
        for (int k = 0, n = 0; k < members->members.count; k++) {
            bool named = false;
            for (int before = 0; before < k; before++) named |= members->members.items[before].number == members->members.items[k].number;
            if (named) continue;
            sb_printf(&r->columns, "%s\"%lld\":", n++ ? "," : "", (long long)members->members.items[k].number);
            replay_json_text(&r->columns, members->members.items[k].name.ptr, members->members.items[k].name.len);
        }
        sb_put(&r->columns, "}");
    }
    sb_put(&r->columns, "}");
    sb_printf(&r->row, "    {\n        const %s x = %s;\n        memcpy(r + %d, &x, %d);\n    }\n", ctype, value, r->size, size);
    r->size += size;
}

static void replay_field(replay_row *r, const type t, const char *name, const char *lv)
{
    if (!replay_says(t)) return;
    const char *const *places;
    char kind;
    static const char *const box[] = {"x", "y", "width", "height"};
    int parts = json_vector_parts(t, &places, &kind);
    if (t.kind == TY_RECT) {
        parts = 4;
        places = box;
        kind = 'f';
    }
    for (int i = 0; i < parts; i++) {
        const char *part = strrchr(places[i], '.');
        sb column = {0}, value = {0};
        sb_printf(&column, "%s.%s", name, part ? part + 1 : places[i]);
        sb_printf(&value, "%s.%s", lv, places[i]);
        replay_column(r, column.data, kind == 'f' ? "f32" : kind == 'd' ? "f64" : "i32", kind == 'f' ? "float" : kind == 'd' ? "double" : "int32_t",
                      kind == 'd' ? 8 : 4, value.data, NULL);
    }
    if (parts) return;
    sb value = {0};
    switch (t.kind) {
    case TY_BOOL:
        sb_printf(&value, "%s ? 1u : 0u", lv);
        replay_column(r, name, "bool", "uint8_t", 1, value.data, NULL);
        return;
    case TY_BYTE: replay_column(r, name, "u8", "uint8_t", 1, lv, NULL); return;
    case TY_CHAR: replay_column(r, name, "i32", "int32_t", 4, lv, NULL); return;
    case TY_INT: replay_column(r, name, "i32", "int32_t", 4, lv, NULL); return;
    case TY_LONG: replay_column(r, name, "i64", "int64_t", 8, lv, NULL); return;
    case TY_FLOAT: replay_column(r, name, "f32", "float", 4, lv, NULL); return;
    case TY_DOUBLE: replay_column(r, name, "f64", "double", 8, lv, NULL); return;
    case TY_PLAYER:
        sb_printf(&value, "%s.id", lv);
        replay_column(r, name, "player", "uint32_t", 4, value.data, NULL);
        return;
    case TY_ENTITY: replay_column(r, name, "entity", "purr_entity", 16, lv, NULL); return;
    case TY_ENUM:
        sb_printf(&value, "(int32_t)%s", lv);
        replay_column(r, name, "i32", "int32_t", 4, value.data, t.decl);
        return;
    case TY_STRUCT: {
        if (t.decl->is_box) { // The collection, as where it's a value
            replay_part(&value, t.decl, &t.decl->fields.items[0], lv);
            replay_field(r, t.decl->fields.items[0].type, name, value.data);
            return;
        }
        bool again = false; // One that can have another of its class has no end of columns: a tagged value
        for (int i = 0; i < r->in.count; i++) again |= r->in.items[i] == t.decl;
        if (again) break;
        if (t.decl->is_shared) vec_push(r->in, t.decl);
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            if (f->hidden) continue;
            sb column = {0}, part = {0};
            sb_printf(&column, "%s." STR_FMT, name, STR_ARG(f->name));
            if (t.decl->optional_of) { // As a recording says a value that may not be there
                column = (sb){0};
                sb_printf(&column, "%s.%s", name, i ? "hasValue" : "value");
            }
            replay_part(&part, t.decl, f, lv);
            replay_field(r, f->type, column.data, part.data);
        }
        if (t.decl->is_shared) r->in.count--;
        return;
    }
    default: break;
    }
    // Text and what holds others
    if (r->tagged == REPLAY_COLUMNS) return;
    sb_printf(&r->managed, "%s{\"name\":", r->tagged++ ? "," : "");
    replay_json_text(&r->managed, name, (int)strlen(name));
    sb_put(&r->managed, "}");
    sb_put(&r->values, "    purr_replay_value(o);\n");
    replay_say(&r->values, t, lv, "    ", 0);
    sb_put(&r->values, "    purr_replay_value_end(o);\n");
}

// Whether the match has component `c` and a person has a use for it: the language's own (Transform, Owner...) a
// recording has already
static bool replay_component(const gen *g, const int c)
{
    const decl *d = g->prog->components.items[c];
    return !d->is_local && !d->builtin && !d->placement_of && !d->part_of && embed_component_kept(g, c);
}

static bool replay_singleton(const decl *d)
{
    // (The players another program numbers, compile.c's own of a game built for one)
    return !d->is_local && !d->builtin && !d->part_of && !str_eq_c(d->qualified, "PurrEmbedPlayers");
}

// The function that writes `d`'s entry (purr_replay_row_...), and its type in the schema
static void gen_replay_row(sb *o, sb *schema, const decl *d, const int type, const char *kind, const char *tag)
{
    const char *name = type_cname(d);
    const bool several = d->kind == DECL_INPUT && d->builtin; // The one a game's several inputs are sent as, which has no name in it
    const source *from = d->unit ? d->unit->src : NULL;
    const bool package = !several && from && from->package && !from->authored;
    replay_row r = {0};
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        // A package's [Native] fields are what its C keeps for itself: nothing to look at, and most of what physics has
        if (f->hidden || (package && f->native)) continue;
        sb column = {0}, value = {0};
        sb_printf(&column, STR_FMT, STR_ARG(f->name));
        sb_printf(&value, "v->%s", field_cname(f));
        replay_field(&r, f->type, column.data, value.data);
    }
    if (!r.count && !r.tagged) replay_column(&r, "present", "bool", "uint8_t", 1, "1u", NULL); // A tag, whose row is that it's there
    sb_printf(schema, "%s{\"kind\":\"%s\",\"name\":", type ? "," : "", kind);
    if (several) sb_put(schema, "\"Inputs\"");
    else replay_json_text(schema, d->qualified.ptr, d->qualified.len);
    if (package) sb_put(schema, ",\"package\":true");
    sb_printf(schema, ",\"rowSize\":%d,\"columns\":[%s],\"managed\":[%s]}", r.size, r.columns.data ? r.columns.data : "", r.managed.data ? r.managed.data : "");
    sb_printf(o, "PURR_HELPER void purr_replay_row_%s(purr_replay_writer *o, const purr_entity e, const %s *v)\n{\n    (void)v;\n"
                 "    uint8_t *r = purr_replay_entry(o, %s, %du, e, %du);\n    if (!r) return;\n%s%s    purr_replay_entry_end(o);\n}\n\n",
              name, name, tag, type, r.size, r.row.data ? r.row.data : "", r.values.data ? r.values.data : "");
}

// The camera every input carries (add_player_camera), of a game whose program can say one: its type in the schema, and the
// function that writes a player's (purr_replay_camera_row). NULL: the inputs carry none
static const field *replay_camera(const program *prog)
{
    for (int i = 0; prog->input && prog->camera_sent && i < prog->input->fields.count; i++) {
        const field *f = &prog->input->fields.items[i];
        if (f->type.kind == TY_STRUCT && f->type.decl == prog->camera_sent && str_eq_c(f->name, "purrCamera")) return f;
    }
    return NULL;
}

static void gen_replay_camera(sb *o, sb *schema, const program *prog, const field *camera, const int type)
{
    static const char *const floats[][2] = {{"position.x", "c.position.x"}, {"position.y", "c.position.y"}, {"position.z", "c.position.z"},
        {"rotation.x", "c.rotation.value.x"}, {"rotation.y", "c.rotation.value.y"}, {"rotation.z", "c.rotation.value.z"},
        {"rotation.w", "c.rotation.value.w"}, {"fieldOfView", "c.field_of_view"}, {"aspect", "c.aspect"},
        {"nearClipPlane", "c.near_clip"}, {"farClipPlane", "c.far_clip"}, {"orthographicSize", "c.half_height"}};
    replay_row r = {0};
    for (size_t i = 0; i < sizeof floats / sizeof floats[0]; i++) replay_column(&r, floats[i][0], "f32", "float", 4, floats[i][1], NULL);
    replay_column(&r, "orthographic", "bool", "uint8_t", 1, "c.orthographic ? 1u : 0u", NULL);
    sb_printf(schema, "%s{\"kind\":\"input\",\"name\":\"PurrPlayerCamera\",\"package\":true,\"camera\":true,\"rowSize\":%d,\"columns\":[%s],\"managed\":[]}",
              type ? "," : "", r.size, r.columns.data);
    sb_printf(o, "PURR_HELPER void purr_replay_camera_row(purr_replay_writer *o, const purr_entity e, const %s *in)\n{\n"
                 "    _Static_assert(sizeof in->%s == sizeof(purr_camera_sent), \"the camera as it's sent\");\n"
                 "    purr_camera_sent sent;\n    memcpy(&sent, &in->%s, sizeof sent);\n"
                 "    purr_replay_camera c;\n    if (!purr_replay_camera_of(PURR_REPLAY_WORLD, &sent, &c)) return;\n"
                 "    uint8_t *r = purr_replay_entry(o, PURR_REPLAY_INPUT, %du, e, %du);\n    if (!r) return;\n%s    purr_replay_entry_end(o);\n}\n\n",
              type_cname(prog->input), field_cname(camera), field_cname(camera), type, r.size, r.row.data);
}

static void gen_replay_state(gen *g)
{
    const program *prog = g->prog;
    const field *camera = replay_camera(prog);
    // (A game with no input of its own has one of the engine's devices, check.c: nothing of the game's)
    const decl *input = prog->input && !str_eq_c(prog->input->name, "purr_devices_input") ? prog->input : NULL;
    sb *o = &g->c;
    sb schema = {0}, singletons = {0}, components = {0};
    decl_list held = {0};
    int types = 0;
    sb_printf(&g->h, "\n#include \"purr/replay_world.h\"\n"
                     "#define PURR_REPLAY_WORLD ((purr_replay_world){.meter = (float)%.9g, .z_up = %s, .right_handed = %s, .y_down = %s})\n",
              (double)prog->meter, prog->z_up ? "true" : "false", prog->right_handed ? "true" : "false", prog->y_down ? "true" : "false");
    sb_put(&g->h, "\n#define PURR_REPLAY_STATE 1\n#include \"purr/replay_state.h\"\n"
                  "const void *purr_replay_schema_text(void);\n"
                  "void purr_replay_write_state(purr_world *w, purr_replay_writer *o);\n");
    sb_put(o, "// The match's state, for its replay to say (purr/replay_state.h)\n\n");
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        for (int k = 0; replay_singleton(d) && k < d->fields.count; k++) replay_reach(&held, d->fields.items[k].type);
    }
    for (int c = 0; c < prog->components.count; c++) {
        const decl *d = prog->components.items[c];
        for (int k = 0; replay_component(g, c) && k < d->fields.count; k++) replay_reach(&held, d->fields.items[k].type);
    }
    for (int k = 0; input && k < input->fields.count; k++) replay_reach(&held, input->fields.items[k].type);
    for (int i = 0; i < held.count; i++) {
        replay_say_head(o, held.items[i]);
        sb_put(o, ";\n");
    }
    sb_put(o, "\n");
    for (int i = 0; i < held.count; i++) gen_replay_say(o, held.items[i]);

    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (!replay_singleton(d)) continue;
        gen_replay_row(o, &schema, d, types++, "singleton", "PURR_REPLAY_SINGLETON");
        sb_printf(&singletons, "    purr_replay_row_%s(o, (purr_entity){0}, &w->%s);\n", type_cname(d), type_cname(d));
    }
    if (input || camera) {
        // By their type in the schema, a player's after another's (purr_replay_state_order)
        sb_put(&g->h, "#define PURR_REPLAY_INPUTS 1\nvoid purr_replay_write_input(purr_world *w, purr_replay_writer *o, uint32_t seat, const void *input);\n");
        if (input) gen_replay_row(o, &schema, input, types++, "input", "PURR_REPLAY_INPUT");
        if (camera) gen_replay_camera(o, &schema, prog, camera, types++);
        sb_put(o, "void purr_replay_write_input(purr_world *w, purr_replay_writer *o, uint32_t seat, const void *input)\n{\n    (void)w;\n");
        if (input) sb_printf(o, "    purr_replay_row_%s(o, (purr_entity){.birth = seat}, input);\n", type_cname(input));
        if (camera) sb_put(o, "    purr_replay_camera_row(o, (purr_entity){.birth = seat}, input);\n");
        sb_put(o, "}\n\n");
    }
    for (int c = 0; c < prog->components.count; c++) {
        if (!replay_component(g, c)) continue;
        const decl *d = prog->components.items[c];
        const char *name = type_cname(d);
        gen_replay_row(o, &schema, d, types++, "component", "PURR_REPLAY_COMPONENT");
        sb_printf(&components, "        {\n            %s v;\n            if (purr_load_%s_at(w, loc, &v)) purr_replay_row_%s(o, e, &v);\n        }\n",
                  name, name, name);
    }

    sb json = {0};
    sb_printf(&json, "{\"version\":1,\"types\":[%s]}", schema.data ? schema.data : "");
    sb_printf(o, "const void *purr_replay_schema_text(void)\n{\n    static const struct {\n        uint32_t size;\n        char json[%d];\n    } schema = {%du,\n        ",
              json.len + 1, json.len);
    replay_c_text(o, json.data, json.len);
    sb_put(o, "};\n    return &schema;\n}\n\n");

    // Singletons, then the entities in their order: that of purr_replay_state_order, with the inputs between the two
    sb_put(o, "void purr_replay_write_state(purr_world *w, purr_replay_writer *o)\n{\n");
    if (prog->uses_heap) sb_put(o, "    purr_heaps *match = purr_world_heaps[PURR_IN_MATCH], *local = purr_world_heaps[PURR_IN_LOCAL];\n"
                                   "    purr_text_use(&w->heap, local);\n");
    if (prog->uses_shared) sb_put(o, "    purr_store *const stores = purr_active_stores;\n    purr_stores_use(w->purr_stores);\n");
    sb_put(o, "    const uint64_t mark = purr_scratch_mark();\n");
    if (singletons.data) sb_put(o, singletons.data);
    if (input || camera) sb_put(o, "    purr_replay_write_inputs(w, o);\n");
    if (components.data) {
        sb_put(o, "    uint32_t count;\n    const purr_entity *entities = purr_entities_ordered(&w->entities, &count);\n"
                  "    for (uint32_t i = 0; i < count && !o->failed; i++) {\n        const purr_entity e = entities[i];\n"
                  "        const purr_location loc = purr_entity_location(&w->entities, e);\n");
        sb_put(o, components.data);
        sb_put(o, "    }\n");
    }
    if (prog->uses_heap) sb_put(o, "    purr_text_use(match, local);\n");
    if (prog->uses_shared) sb_put(o, "    purr_stores_use(stores);\n");
    sb_put(o, "    purr_scratch_reset(mark);\n}\n\n");
    if (input || camera) sb_put(&g->h, "void purr_replay_write_inputs(purr_world *w, purr_replay_writer *o); // consensus_replay.h's\n");
}
