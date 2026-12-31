// Value codecs shared by recipient state and recorded local-event fields.
static int client_codec_type(client_codec *codec, const type t)
{
    for (int i = 0; i < codec->count; i++) {
        if (codec->items[i].kind == t.kind && codec->items[i].decl == t.decl) return i;
    }
    const int id = codec->count;
    vec_push(*codec, t);
    if (t.kind == TY_STRUCT && t.decl && t.decl->is_shared) { // The fields read of an object: its number says which it is
        for (int i = 0; i < t.decl->fields.count; i++) if (t.decl->fields.items[i].heard || t.decl->key_field) client_codec_type(codec, t.decl->fields.items[i].type);
        return id;
    }
    if (t.kind == TY_STRUCT || t.kind == TY_COMPONENT || t.kind == TY_SINGLETON || t.kind == TY_INPUT || t.kind == TY_EVENT || t.kind == TY_RECORD
        || t.kind == TY_LIST || t.kind == TY_MAP || t.kind == TY_SET
        || t.kind == TY_ARRAY || t.kind == TY_GRID) {
        if (t.decl->array_of) client_codec_type(codec, (type){TY_RECORD, t.decl->array_of});
        for (int i = 0; i < t.decl->fields.count; i++) if (!t.decl->fields.items[i].typed)
            client_codec_type(codec, t.decl->fields.items[i].type);
    }
    return id;
}

// A value local code or a player's machine is given a copy of, at `at`, has an object in it that the match has in another
// place too, and a copy can't have one yet: `what` is it, and `who` it can't be given to
static void refuse_kept(const loc at, const char *what, const char *who)
{
    diag_error_rule(at, "'%s' is an object the match has in another place too, and %s can't be given one of those yet", what, who);
    diag_note("give it one of its own with '.Copy()', or keep the index of the one it means");
}

// ...as is one `fn` has as it waits, in a `t`, for `who`, who is sent its tasks. Whether there is one
static bool refuse_waiting(const decl *fn, const type t, const char *who)
{
    if (!type_has_shared(t)) return false;
    diag_error_rule(fn->at, "'" STR_FMT "' has %s as it waits, an object the match has in another place too, and %s can't be given one of those yet",
               STR_ARG(fn->name), type_name(t), who);
    diag_note("read what it needs of it before the wait, or give the task one of its own with '.Copy()'");
    return true;
}

// ...as is one in a field of `d` that's sent to `who`. Whether there is one
static bool refuse_fields(const decl *d, const char *who)
{
    bool kept = false;
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        // (A singleton's [Native] field stays on each shard)
        if (!type_has_shared(f->type) || (d->native_state && (f->native || f->hidden || f->is_local))) continue;
        sb what = {0};
        sb_printf(&what, STR_FMT "." STR_FMT, STR_ARG(d->name), STR_ARG(f->name));
        refuse_kept(f->at, what.data, who);
        kept = true;
    }
    return kept;
}

// The codec of a component, a singleton or an event that `who` is sent
static void sent_codec(gen *g, const type t, const char *who)
{
    if (!refuse_fields(t.decl, who)) client_codec_type(&g->value_codec, t);
}

static int client_codec_id(const client_codec *codec, const type t)
{
    for (int i = 0; i < codec->count; i++) {
        if (codec->items[i].kind == t.kind && codec->items[i].decl == t.decl) return i;
    }
    abort();
    return 0;
}

static uint64_t client_codec_minbytes(const program *prog, const type t)
{
    if (t.kind == TY_STRING || t.kind == TY_LIST) return 1;
    if (t.kind == TY_MAP || t.kind == TY_SET) return 9;
    if (t.kind == TY_GRID) return 13;
    if (t.kind == TY_RESIDENT) return 0;
    if (t.kind == TY_ARRAY) return (uint64_t)t.decl->array_length * client_codec_minbytes(prog, t.decl->fields.items[0].type);
    if (t.kind == TY_RECORD && t.decl->array_of)
        return (uint64_t)t.decl->array_length * client_codec_minbytes(prog, (type){TY_RECORD, t.decl->array_of});
    if (t.kind == TY_STRUCT && t.decl && t.decl->is_shared) return 1;
    if (t.kind == TY_STRUCT || t.kind == TY_COMPONENT || t.kind == TY_SINGLETON || t.kind == TY_INPUT || t.kind == TY_EVENT || t.kind == TY_RECORD) {
        uint64_t bytes = 0;
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            if (f->typed || recipient_private_field(prog, t.decl, f)) continue;
            bytes += client_codec_minbytes(prog, f->type);
        }
        return bytes;
    }
    return (uint64_t)type_layout(t).size;
}

// Whether the codec's bytes for `t` are its memory, byte for byte: plain
// numbers, vectors, entities, players and enums, and structs and arrays of them
// with no padding (their fields side by side, in order). A run of such list
// elements goes in and out as one copy, the same bytes as one at a time.
// Bools aren't (a read checks for 0 or 1), nor are T?, text or containers.
static bool client_codec_raw(const program *prog, const type t)
{
    switch (t.kind) {
    case TY_BYTE: case TY_CHAR: case TY_INT: case TY_LONG: case TY_INT2: case TY_INT3: case TY_INT4:
    case TY_FLOAT: case TY_FLOAT2: case TY_FLOAT3: case TY_FLOAT4: case TY_QUATERNION:
    case TY_FLOAT2X2: case TY_FLOAT3X3: case TY_FLOAT4X4:
    case TY_DOUBLE: case TY_DOUBLE2: case TY_DOUBLE3: case TY_DOUBLE4:
    case TY_DOUBLE2X2: case TY_DOUBLE3X3: case TY_DOUBLE4X4:
    case TY_COLOR: case TY_RECT: case TY_ENTITY: case TY_LOCAL_ENTITY: case TY_PLAYER: case TY_ENUM: return true;
    case TY_ARRAY: return client_codec_raw(prog, t.decl->fields.items[0].type);
    case TY_STRUCT: {
        if (t.decl && t.decl->is_shared) return false;
        int64_t bytes = 0;
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            if (f->typed || recipient_private_field(prog, t.decl, f) || !client_codec_raw(prog, f->type)) return false;
            bytes += type_layout(f->type).size;
        }
        return t.decl->fields.count && bytes == type_layout(t).size && bytes < LAYOUT_MOST;
    }
    default: return false;
    }
}

// A run of `t`s (client_codec_raw) into the writer `out`, as its memory but for
// NaNs, each the one it is on every CPU (purr/nan.h): what a server and a
// recipient each make of the same state are the same bytes.
static void gen_client_write_raw(sb *o, const type t, const char *out, const char *from, const char *bytes, const char *indent)
{
    sb table = {0};
    char inner[64];
    snprintf(inner, sizeof inner, "%s    ", indent);
    const int runs = gen_floats(&table, t, inner, "floats");
    if (!runs) sb_printf(o, "%spurr_client_write(%s, %s, %s);\n", indent, out, from, bytes);
    else sb_printf(o, "%s{\n%s%spurr_client_write_floats(%s, %s, %s, (uint32_t)sizeof(%s), floats, %du);\n%s}\n", indent, table.data, inner, out,
                   from, bytes, elem_ctype(t), runs, indent);
}

static void gen_client_codec_value(gen *g, const client_codec *codec, const int id)
{
    const type t = codec->items[id];
    const char *ct = elem_ctype(t);
    sb *o = &g->c;
    sb_printf(o, "PURR_HELPER void purr_client_put%d(purr_writer *out, const %s *v, uint32_t depth)\n{\n", id, ct);
    sb_put(o, "    (void)out; (void)v;\n    if (depth > 256u) { fputs(\"purr: visibility value nesting exceeds 256; split recursive data across entities\\n\", stderr); abort(); }\n");
    if (t.kind == TY_STRING) {
        sb_put(o, "    const purr_str text = purr_text_view(*v);\n"
                  "    purr_write_varint(out, text.bytes);\n"
                  "    purr_client_write(out, text.ptr, (uint32_t)text.bytes);\n");
    } else if (t.kind == TY_RECORD && t.decl->array_of) {
        sb_printf(o, "    for (uint32_t i = 0; i < %du; i++) purr_client_put%d(out, &v->at[i], depth + 1u);\n",
                  t.decl->array_length, client_codec_id(codec, (type){TY_RECORD, t.decl->array_of}));
    } else if (t.kind == TY_STRUCT && t.decl->is_shared) {
        const int s = t.decl->shared_index;
        if (t.decl->key_field) { // In what a player is told of the match (client_objects_codegen.inc)
            sb_printf(o, "    if (purr_value_by) {\n        if (purr_value_by == PURR_VALUE_KEYS) purr_write_u64(out, v->id ? (uint64_t)purr_sget_%s_%s(purr_objects_active(%du), *v) : 0u);\n"
                         "        return;\n    }\n", type_cname(t.decl), field_cname(&t.decl->fields.items[t.decl->key_field - 1]), s);
        }
        if (!t.decl->made_field) sb_printf(o, "    purr_write_varint(out, v->id ? purr_object_refs_number(&purr_value_objects, %du, v->id) : 0u);\n", s);
        else { // ...with which of the match's it is, as this machine's code can keep it (purr_objects_origin)
            const field *made = &t.decl->fields.items[t.decl->made_field - 1];
            sb_printf(o, "    const uint32_t met = purr_value_objects.count, number = v->id ? purr_object_refs_number(&purr_value_objects, %du, v->id) : 0u;\n"
                         "    purr_write_varint(out, number);\n    if (number <= met) return;\n%s"
                         "    purr_write_%s(out, (%s)purr_sget_%s_%s(purr_objects_active(%du), *v));\n",
                      s, t.decl->key_field ? "" : "    purr_write_u32(out, purr_objects_itself(v->id) & ~PURR_STORE_CONFIRMED);\n", // (Its number would say how many others there are)
                      t.decl->key_field ? "u64" : "u32", t.decl->key_field ? "uint64_t" : "uint32_t", type_cname(t.decl), field_cname(made), s);
        }
    } else if (t.kind == TY_STRUCT || t.kind == TY_COMPONENT || t.kind == TY_SINGLETON || t.kind == TY_INPUT || t.kind == TY_EVENT || t.kind == TY_RECORD) {
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            if (f->typed || recipient_private_field(g->prog, t.decl, f)) continue;
            sb_printf(o, "    purr_client_put%d(out, &v->%s, depth + 1u);\n", client_codec_id(codec, f->type), field_cname(f));
        }
        if (t.decl->task_handle && handles_by_start(g, t.decl->task_local)) sb_put(o, "    if (purr_client_noting) purr_client_handles_add(purr_client_noting, v->purr_id);\n");
        if (!t.decl->fields.count) sb_put(o, "    (void)out; (void)v;\n");
    } else if (t.kind == TY_ARRAY) {
        const type et = t.decl->fields.items[0].type;
        sb_printf(o, "    for (uint32_t i = 0; i < %du; i++) purr_client_put%d(out, &v->at[i], depth + 1u);\n",
                  t.decl->array_length, client_codec_id(codec, et));
    } else if (t.kind == TY_LIST) {
        const type et = t.decl->fields.items[0].type;
        sb_put(o, "    const uint32_t count = (uint32_t)purr_list_count(*v);\n"
                  "    purr_write_varint(out, count);\n"
                  "    purr_list_cache cache = {0};\n");
        if (client_codec_raw(g->prog, et)) {
            // Each run of elements side by side as one copy of its bytes
            sb_printf(o, "    _Static_assert(sizeof(%s) == %d, \"a list element's codec bytes are its memory\");\n",
                      elem_ctype(et), type_layout(et).size);
            sb_printf(o, "    for (uint32_t i = 0; i < count;) {\n"
                         "        const %s *element = purr_list_cached_at(&cache, *v, (int32_t)i, sizeof *element);\n"
                         "        uint32_t n = cache.at == v->at && cache.at && i - cache.first < cache.count ? cache.first + cache.count - i : 1u;\n"
                         "        if (n > count - i) n = count - i;\n"
                         "        if (n > (1u << 30) / sizeof *element) n = (uint32_t)((1u << 30) / sizeof *element);\n", elem_ctype(et));
            gen_client_write_raw(o, et, "out", "element", "(uint32_t)(n * sizeof *element)", "        ");
            sb_put(o, "        i += n;\n    }\n");
        } else {
            sb_printf(o, "    for (uint32_t i = 0; i < count; i++) purr_client_put%d(out, purr_list_cached_at(&cache, *v, (int32_t)i, sizeof(%s)), depth + 1u);\n",
                      client_codec_id(codec, et), elem_ctype(et));
        }
    } else if (t.kind == TY_MAP || t.kind == TY_SET) {
        const int map = t.decl->index;
        sb_put(o, "    purr_write_varint(out, v->live);\n"
                  "    purr_write_u64(out, (uint64_t)v->last_order);\n"
                  "    int64_t order = 0;\n    int32_t next = 0;\n    int32_t i;\n");
        sb_printf(o, "    while ((i = purr_map_next(*v, &purr_map%d_kind, &order, &next)) >= 0) {\n", map);
        sb_printf(o, "        const purr_map%d_entry *entry = purr_map_entry(*v, i, &purr_map%d_kind);\n", map, map);
        sb_put(o, "        purr_write_u64(out, (uint64_t)order);\n");
        sb_printf(o, "        purr_client_put%d(out, &entry->key, depth + 1u);\n", client_codec_id(codec, t.decl->fields.items[0].type));
        if (t.kind == TY_MAP) sb_printf(o, "        purr_client_put%d(out, &entry->value, depth + 1u);\n", client_codec_id(codec, t.decl->fields.items[1].type));
        sb_put(o, "    }\n");
    } else if (t.kind == TY_GRID) {
        const type cell = t.decl->fields.items[0].type;
        sb_put(o, "    const purr_grid_dir *dir = purr_grid_dir_of(*v);\n"
                  "    int32_t size[3] = {0};\n    purr_grid_size(*v, size);\n"
                  "    purr_write_bytes(out, size, sizeof size);\n"
                  "    purr_write_varint(out, dir ? dir->records : 0u);\n"
                  "    if (dir) {\n"
                  "        if ((uint64_t)dir->records * sizeof(purr_grid_record) > SIZE_MAX) purr_out_of_memory();\n"
                  "        purr_grid_record *records = malloc((size_t)dir->records * sizeof *records);\n"
                  "        if (!records && dir->records) purr_out_of_memory();\n"
                  "        if (dir->records) memcpy(records, purr_grid_records(dir), (size_t)dir->records * sizeof *records);\n"
                  "        if (dir->records > 1u) qsort(records, dir->records, sizeof *records, purr_client_grid_compare);\n"
                  "        for (uint32_t i = 0; i < dir->records; i++) {\n"
                  "            purr_write_bytes(out, records[i].chunk, sizeof records[i].chunk);\n");
        sb_put(o, "            const uint8_t *cells = purr_grid_chunk_at(purr_heap_read(purr_handle_where(v->at)), records[i].block);\n");
        if (client_codec_raw(g->prog, cell)) {
            // Cells whose bytes are their codec's go as they are, a chunk at once: the bytes a cell at a time made
            // (a view's worth of chunks arriving was a call a block)
            sb bytes = {0};
            sb_printf(&bytes, "(uint32_t)(purr_grid_chunk_bytes(&%s) / sizeof(%s) * sizeof(%s))", grid_shape_name(t.decl), elem_ctype(cell),
                      elem_ctype(cell));
            gen_client_write_raw(o, cell, "out", "cells", bytes.data, "            ");
        } else {
            sb_printf(o, "            for (uint32_t k = 0; k < purr_grid_chunk_bytes(&%s) / sizeof(%s); k++)\n"
                         "                purr_client_put%d(out, (const %s *)(const void *)(cells + (size_t)k * sizeof(%s)), depth + 1u);\n",
                      grid_shape_name(t.decl), elem_ctype(cell), client_codec_id(codec, cell), elem_ctype(cell), elem_ctype(cell));
        }
        sb_put(o, "        }\n        free(records);\n    }\n");
    } else if (t.kind == TY_RESIDENT) {
        // Opaque C state may cache hidden entities; only its visible ordinary
        // component outcomes belong in a recipient's projection.
        sb_put(o, "    // Opaque resident storage remains authoritative server state.\n");
    } else {
        const int runs = gen_floats(o, t, "    ", "floats");
        if (runs) sb_printf(o, "    %s one = *v;\n    purr_nan_one(&one, floats, %du);\n    purr_client_write(out, &one, (uint32_t)sizeof one);\n", ct, runs);
        else sb_put(o, "    purr_client_write(out, v, (uint32_t)sizeof *v);\n");
    }
    sb_put(o, "}\n\n");

    sb_printf(o, "PURR_HELPER bool purr_client_get%d(purr_reader *in, %s *v, uint32_t where, uint32_t depth, uint64_t *budget)\n{\n", id, ct);
    sb_put(o, "    if (in->failed || depth > 256u) return false;\n    (void)where; (void)v; (void)budget;\n");
    if (t.kind == TY_STRING) {
        sb_put(o, "    const uint32_t size = purr_read_varint(in);\n"
                  "    const uint8_t *bytes = purr_client_read(in, size);\n"
                  "    if (!bytes || !purr_client_budget(budget, (uint64_t)size + 64u)) return false;\n"
                  "    if (size > INT32_MAX || !purr_utf8_valid((const char *)bytes, (int32_t)size)) return false;\n"
                  "    const purr_str text = {(const char *)bytes, (int32_t)size, purr_utf8_chars((const char *)bytes, (int32_t)size)};\n"
                  "    purr_text_set(v, text, where);\n");
    } else if (t.kind == TY_RECORD && t.decl->array_of) {
        sb_printf(o, "    for (uint32_t i = 0; i < %du; i++) if (!purr_client_get%d(in, &v->at[i], where, depth + 1u, budget)) return false;\n",
                  t.decl->array_length, client_codec_id(codec, (type){TY_RECORD, t.decl->array_of}));
    } else if (t.kind == TY_STRUCT && t.decl->is_shared) {
        // One met before, of the same type, or the next, which is made here and gets its fields after (purr_client_get_objects).
        // This machine's own code tells it from one of its own, and from one of the match's that it kept
        const char *heard = g->prog->local_objects ? " | PURR_STORE_HEARD" : "";
        if (t.decl->key_field) {
            sb_printf(o, "    if (purr_value_by) {\n        const uint64_t key = purr_read_u64(in);\n        v->id = 0u;\n        if (!key) return !in->failed;\n"
                         "        v->id = purr_object_keys_find(purr_value_keys, key, %du);\n        if (!v->id) return false;\n"
                         "        purr_own_%s(v, where);\n        return true;\n    }\n", t.decl->shared_index, type_cname(t.decl));
        }
        sb_printf(o, "    const uint32_t number = purr_read_varint(in);\n"
                     "    v->id = 0u;\n"
                     "    if (!number) return !in->failed;\n"
                     "    if (number <= purr_value_objects.count) {\n"
                     "        if (purr_value_objects.items[number - 1u].store != %du) return false;\n"
                     "        v->id = purr_value_objects.items[number - 1u].id%s;\n"
                     "        return true;\n    }\n"
                     "    if (number != purr_value_objects.count + 1u || !purr_client_budget(budget, sizeof(purr_shared_data_%s) + 64u)) return false;\n"
                     "    v->id = purr_objects_alloc_raw(purr_objects_active(%du), &purr_objects_desc_%s, false);\n"
                     "    purr_object_refs_add(&purr_value_objects, %du, v->id);\n", t.decl->shared_index, heard, type_cname(t.decl),
                  t.decl->shared_index, type_cname(t.decl), t.decl->shared_index);
        if (t.decl->made_field) sb_printf(o, "    const uint32_t of = %s;\n    const uint64_t made = purr_read_%s(in);\n    if (in->failed) return false;\n"
                                             "    purr_objects_copy_of(purr_objects_active(%du), v->id, of, made);\n", t.decl->key_field ? "1u" : "purr_read_u32(in)",
                                          t.decl->key_field ? "u64" : "u32", t.decl->shared_index);
        if (g->prog->local_objects) sb_put(o, "    v->id |= PURR_STORE_HEARD;\n");
    } else if (t.kind == TY_STRUCT || t.kind == TY_COMPONENT || t.kind == TY_SINGLETON || t.kind == TY_INPUT || t.kind == TY_EVENT || t.kind == TY_RECORD) {
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            if (f->typed || recipient_private_field(g->prog, t.decl, f)) continue;
            sb_printf(o, "    if (!purr_client_get%d(in, &v->%s, where, depth + 1u, budget)) return false;\n",
                      client_codec_id(codec, f->type), field_cname(f));
        }
        if (!t.decl->fields.count) sb_put(o, "    (void)v;\n");
    } else if (t.kind == TY_ARRAY) {
        const type et = t.decl->fields.items[0].type;
        sb_printf(o, "    for (uint32_t i = 0; i < %du; i++) if (!purr_client_get%d(in, &v->at[i], where, depth + 1u, budget)) return false;\n",
                  t.decl->array_length, client_codec_id(codec, et));
    } else if (t.kind == TY_LIST) {
        const type et = t.decl->fields.items[0].type;
        sb_put(o, "    const uint32_t count = purr_read_varint(in);\n"
                  "    if (count > INT32_MAX) return false;\n");
        const uint64_t minbytes = client_codec_minbytes(g->prog, et);
        if (minbytes) sb_printf(o, "    if (count > (in->size - in->at) / %lluULL) return false;\n", (unsigned long long)minbytes);
        sb_printf(o, "    if (!purr_client_budget(budget, (uint64_t)count * (sizeof(%s) + 64u))) return false;\n", elem_ctype(et));
        // Added as purr_list_add would, one at a time (purr_client_list_grow), so the heap comes out the same
        sb_put(o, "    const uint32_t base = (uint32_t)purr_list_count(*v);\n"
                  "    if (count > (uint32_t)INT32_MAX - base) return false;\n"
                  "    purr_list_cache cache = {0};\n");
        if (client_codec_raw(g->prog, et)) {
            // The room the list has is filled, a run at a time, before it grows: a block it outgrows is let go
            // of with its elements in it, as adding them one by one leaves it, and the heap's bytes are hashed
            sb_printf(o, "    _Static_assert(sizeof(%s) == %d, \"a list element's codec bytes are its memory\");\n",
                      elem_ctype(et), type_layout(et).size);
            sb_printf(o, "    for (uint32_t i = 0; i < count;) {\n"
                         "        if (!purr_client_list_grow(v, base + i + 1u, base + count, sizeof(%s), where)) return false;\n"
                         "        const uint32_t room = (uint32_t)purr_list_count(*v) - base;\n"
                         "        while (i < room) {\n"
                         "            %s *element = purr_list_cached_at_mut(&cache, *v, (int32_t)(base + i), sizeof *element);\n"
                         "            if (!element) return false;\n"
                         "            uint32_t n = cache.at == v->at && cache.at && base + i - cache.first < cache.count ? cache.first + cache.count - (base + i) : 1u;\n"
                         "            if (n > room - i) n = room - i;\n"
                         "            if (n > (1u << 30) / sizeof *element) n = (uint32_t)((1u << 30) / sizeof *element);\n"
                         "            const uint8_t *bytes = purr_client_read(in, (uint32_t)(n * sizeof *element));\n"
                         "            if (!bytes) return false;\n"
                         "            memcpy(element, bytes, (size_t)n * sizeof *element);\n"
                         "            i += n;\n        }\n    }\n", elem_ctype(et), elem_ctype(et));
        } else {
            sb_printf(o, "    for (uint32_t i = 0; i < count; i++) {\n"
                         "        if (!purr_client_list_grow(v, base + i + 1u, base + count, sizeof(%s), where)) return false;\n"
                         "        %s *element = purr_list_cached_at_mut(&cache, *v, (int32_t)(base + i), sizeof *element);\n", elem_ctype(et), elem_ctype(et));
            sb_printf(o, "        if (!element || !purr_client_get%d(in, element, where, depth + 1u, budget)) return false;\n    }\n", client_codec_id(codec, et));
        }
    } else if (t.kind == TY_MAP || t.kind == TY_SET) {
        const int map = t.decl->index;
        const type kt = t.decl->fields.items[0].type;
        sb_put(o, "    const uint32_t count = purr_read_varint(in);\n"
                  "    const int64_t last = (int64_t)purr_read_u64(in);\n"
                  "    if (last < 0 || count > INT32_MAX || count > (in->size - in->at) / 8u) return false;\n");
        sb_printf(o, "    if (!purr_client_budget(budget, (uint64_t)count * (sizeof(purr_map%d_entry) + 64u))) return false;\n", map);
        sb_put(o, "    int64_t previous = 0;\n"
                  "    for (uint32_t i = 0; i < count; i++) {\n"
                  "        const int64_t order = (int64_t)purr_read_u64(in);\n"
                  "        if (order <= previous || order > last) return false;\n"
                  "        previous = order;\n");
        sb_printf(o, "        %s key = {0};\n        if (!purr_client_get%d(in, &key, where, depth + 1u, budget)) return false;\n", elem_ctype(kt), client_codec_id(codec, kt));
        sb_put(o, "        bool added = false;\n");
        if (kt.kind == TY_STRING) {
            sb_put(o, "        const purr_str probe = purr_text_view(key);\n");
            sb_printf(o, "        purr_map%d_entry *entry = purr_map_insert(v, &purr_map%d_kind, &probe, where, &added);\n", map, map);
        } else sb_printf(o, "        purr_map%d_entry *entry = purr_map_insert(v, &purr_map%d_kind, &key, where, &added);\n", map, map);
        sb_put(o, "        if (!entry || !added) return false;\n"
                  "        entry->key = key;\n        entry->purr_order = order;\n");
        if (t.kind == TY_MAP) sb_printf(o, "        if (!purr_client_get%d(in, &entry->value, where, depth + 1u, budget)) return false;\n", client_codec_id(codec, t.decl->fields.items[1].type));
        sb_put(o, "    }\n    v->last_order = last;\n");
    } else if (t.kind == TY_GRID) {
        const type cell = t.decl->fields.items[0].type;
        const uint64_t cell_min = client_codec_minbytes(g->prog, cell);
        sb_put(o, "    const uint8_t *sizes = purr_read_bytes(in, 3u * sizeof(int32_t));\n"
                  "    if (!sizes) return false;\n"
                  "    int32_t size[3];\n    memcpy(size, sizes, sizeof size);\n"
                  "    if (size[0] < 0 || size[1] < 0 || size[2] < 0) return false;\n");
        if (t.decl->dims == 2) sb_put(o, "    if (size[2]) return false;\n");
        // The grid is made in the scratch area and taken into the heap: what it was made in goes back at once, as
        // nothing after a load, a repair or a message does (64 bytes a grid read, on that thread for good).
        // One read where there's no heap is the scratch area's own, and stays
        sb_printf(o, "    const uint64_t made = purr_scratch_mark();\n"
                     "    *v = purr_grid_new(%du, size[0], size[1], size[2]);\n", t.decl->dims);
        sb_printf(o, "    purr_grid_own(v, &%s, where);\n"
                     "    if (purr_handle_where(v->at) != PURR_IN_SCRATCH) purr_scratch_reset(made);\n", grid_shape_name(t.decl));
        sb_put(o, "    const uint32_t count = purr_read_varint(in);\n");
        sb_printf(o, "    const purr_grid_shape *shape = &%s;\n", grid_shape_name(t.decl));
        sb_put(o, "    const uint32_t bytes = purr_grid_chunk_bytes(shape);\n");
        sb_printf(o, "    if (count > (in->size - in->at) / (12u + (uint64_t)(bytes / sizeof(%s)) * %lluULL)) return false;\n",
                  elem_ctype(cell), (unsigned long long)cell_min);
        sb_put(o, "    if (!purr_client_budget(budget, (uint64_t)count * ((uint64_t)bytes + 128u))) return false;\n"
                  "    int32_t previous[3] = {0};\n"
                  "    for (uint32_t i = 0; i < count; i++) {\n"
                  "        const uint8_t *position = purr_read_bytes(in, 12);\n"
                  "        if (!position) return false;\n"
                  "        int32_t chunk[3];\n        memcpy(chunk, position, sizeof chunk);\n"
                  "        if (i && purr_client_grid_position_compare(previous, chunk) >= 0) return false;\n"
                  "        memcpy(previous, chunk, sizeof previous);\n"
                  "        if (shape->dims == 2u && chunk[2]) return false;\n"
                  "        int64_t first[3];\n"
                  "        for (uint32_t k = 0; k < 3; k++) {\n"
                  "            first[k] = (int64_t)chunk[k] * ((int64_t)1 << shape->shift[k]);\n"
                  "            if (first[k] < INT32_MIN || first[k] > INT32_MAX) return false;\n"
                  "        }\n"
                  "        uint8_t *target = purr_grid_poke(v, (int32_t)first[0], (int32_t)first[1], (int32_t)first[2], shape, true, where);\n"
                  "        if (!target) return false;\n");
        if (client_codec_raw(g->prog, cell)) {
            // As a list's elements: a chunk's cells at once where their bytes are their codec's. (A cell's own
            // reader refuses one nested too deep, so this does.)
            sb_printf(o, "        _Static_assert(sizeof(%s) == %d, \"a grid cell's codec bytes are its memory\");\n"
                         "        const uint8_t *cells = depth < 256u ? purr_client_read(in, (uint32_t)(bytes / sizeof(%s) * sizeof(%s))) : NULL;\n"
                         "        if (!cells) return false;\n"
                         "        memcpy(target, cells, bytes / sizeof(%s) * sizeof(%s));\n    }\n",
                      elem_ctype(cell), type_layout(cell).size, elem_ctype(cell), elem_ctype(cell), elem_ctype(cell), elem_ctype(cell));
        } else {
            sb_printf(o, "        for (uint32_t k = 0; k < bytes / sizeof(%s); k++)\n"
                         "            if (!purr_client_get%d(in, (%s *)(void *)(target + (size_t)k * sizeof(%s)), where, depth + 1u, budget)) return false;\n    }\n",
                      elem_ctype(cell), client_codec_id(codec, cell), elem_ctype(cell), elem_ctype(cell));
        }
    } else if (t.kind == TY_RESIDENT) {
        sb_put(o, "    *v = (purr_resident){0};\n");
    } else if (t.kind == TY_BOOL) {
        sb_put(o, "    const uint8_t *bytes = purr_client_read(in, 1u);\n"
                  "    if (!bytes || *bytes > 1u) return false;\n    *v = *bytes != 0;\n");
    } else {
        sb_put(o, "    const uint8_t *bytes = purr_client_read(in, (uint32_t)sizeof *v);\n"
                  "    if (!bytes) return false;\n    memcpy(v, bytes, sizeof *v);\n");
    }
    sb_put(o, "    return !in->failed;\n}\n\n");
}

// Goes past a value's bytes as purr_client_get%d reads them, making nothing:
// where a value's bytes end, to compare them with another's
// (reload_client_state). For bytes the reader accepts it goes exactly as far;
// for others it stops, bounds checked, failing or not, and the reader decides.
static void gen_client_codec_skip(gen *g, const client_codec *codec, const int id)
{
    const type t = codec->items[id];
    sb *o = &g->c;
    sb_printf(o, "PURR_HELPER bool purr_client_skip%d(purr_reader *in, uint32_t depth)\n{\n", id);
    sb_put(o, "    if (in->failed || depth > 256u) return false;\n");
    if (t.kind == TY_STRING) {
        sb_put(o, "    if (!purr_client_read(in, purr_read_varint(in))) return false;\n");
    } else if (t.kind == TY_RECORD && t.decl->array_of) {
        sb_printf(o, "    for (uint32_t i = 0; i < %du; i++) if (!purr_client_skip%d(in, depth + 1u)) return false;\n",
                  t.decl->array_length, client_codec_id(codec, (type){TY_RECORD, t.decl->array_of}));
    } else if (t.kind == TY_STRUCT && t.decl->is_shared) {
        sb_put(o, t.decl->key_field ? "    purr_read_u64(in);\n" : "    purr_read_varint(in);\n");
    } else if (t.kind == TY_STRUCT || t.kind == TY_COMPONENT || t.kind == TY_SINGLETON || t.kind == TY_INPUT || t.kind == TY_EVENT || t.kind == TY_RECORD) {
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            if (f->typed || recipient_private_field(g->prog, t.decl, f)) continue;
            sb_printf(o, "    if (!purr_client_skip%d(in, depth + 1u)) return false;\n", client_codec_id(codec, f->type));
        }
    } else if (t.kind == TY_ARRAY) {
        sb_printf(o, "    for (uint32_t i = 0; i < %du; i++) if (!purr_client_skip%d(in, depth + 1u)) return false;\n",
                  t.decl->array_length, client_codec_id(codec, t.decl->fields.items[0].type));
    } else if (t.kind == TY_LIST) {
        const type et = t.decl->fields.items[0].type;
        const uint64_t minbytes = client_codec_minbytes(g->prog, et);
        sb_put(o, "    const uint32_t count = purr_read_varint(in);\n    if (count > INT32_MAX) return false;\n");
        if (minbytes) sb_printf(o, "    if (count > (in->size - in->at) / %lluULL) return false;\n", (unsigned long long)minbytes);
        if (client_codec_raw(g->prog, et)) {
            // Bounded by the bytes left just above
            sb_printf(o, "    if (!purr_client_read(in, (uint32_t)((uint64_t)count * %dull))) return false;\n", type_layout(et).size);
        } else {
            sb_printf(o, "    for (uint32_t i = 0; i < count; i++) if (!purr_client_skip%d(in, depth + 1u)) return false;\n",
                      client_codec_id(codec, et));
        }
    } else if (t.kind == TY_MAP || t.kind == TY_SET) {
        sb_put(o, "    const uint32_t count = purr_read_varint(in);\n    purr_read_u64(in);\n"
                  "    if (count > INT32_MAX || count > (in->size - in->at) / 8u) return false;\n"
                  "    for (uint32_t i = 0; i < count; i++) {\n        purr_read_u64(in);\n");
        sb_printf(o, "        if (!purr_client_skip%d(in, depth + 1u)) return false;\n", client_codec_id(codec, t.decl->fields.items[0].type));
        if (t.kind == TY_MAP) sb_printf(o, "        if (!purr_client_skip%d(in, depth + 1u)) return false;\n", client_codec_id(codec, t.decl->fields.items[1].type));
        sb_put(o, "    }\n");
    } else if (t.kind == TY_GRID) {
        const type cell = t.decl->fields.items[0].type;
        const uint64_t cell_min = client_codec_minbytes(g->prog, cell);
        sb_printf(o, "    if (!purr_client_read(in, 3u * sizeof(int32_t))) return false;\n"
                     "    const uint32_t count = purr_read_varint(in);\n"
                     "    const uint32_t cells = purr_grid_chunk_bytes(&%s) / sizeof(%s);\n"
                     "    if (count > (in->size - in->at) / (12u + (uint64_t)cells * %lluULL)) return false;\n"
                     "    for (uint32_t i = 0; i < count; i++) {\n"
                     "        if (!purr_client_read(in, 12u)) return false;\n",
                  grid_shape_name(t.decl), elem_ctype(cell), (unsigned long long)cell_min);
        if (client_codec_raw(g->prog, cell)) {
            sb_printf(o, "        if (depth >= 256u || !purr_client_read(in, (uint32_t)((uint64_t)cells * %dull))) return false;\n    }\n",
                      type_layout(cell).size);
        } else {
            sb_printf(o, "        for (uint32_t k = 0; k < cells; k++) if (!purr_client_skip%d(in, depth + 1u)) return false;\n    }\n",
                      client_codec_id(codec, cell));
        }
    } else if (t.kind == TY_RESIDENT) {
        sb_put(o, "    (void)in;\n");
    } else if (t.kind == TY_BOOL) {
        sb_put(o, "    if (!purr_client_read(in, 1u)) return false;\n");
    } else {
        sb_printf(o, "    if (!purr_client_read(in, (uint32_t)sizeof(%s))) return false;\n", elem_ctype(t));
    }
    sb_put(o, "    return !in->failed;\n}\n\n");
}

static bool client_codec_objects(const client_codec *codec)
{
    for (int i = 0; i < codec->count; i++) if (codec->items[i].kind == TY_STRUCT && codec->items[i].decl->is_shared) return true;
    return false;
}

// The objects a value refers to, after it: what's read of each, which can refer to more. A list of them isn't gone
// through by calls within calls, so a long chain of objects takes no more of the stack than one
static void gen_client_codec_objects(gen *g, const client_codec *codec)
{
    if (!client_codec_objects(codec)) return;
    sb *o = &g->c;
    for (int get = 0; get < 2; get++) {
        sb_put(o, get ? "PURR_HELPER bool purr_client_get_objects(purr_reader *in, uint64_t *budget)\n{\n    (void)in; (void)budget;\n"
                      : "PURR_HELPER void purr_client_put_objects(purr_writer *out)\n{\n    (void)out;\n");
        sb_put(o, "    for (; purr_value_objects.done < purr_value_objects.count; purr_value_objects.done++) {\n"
                  "        const purr_object_ref one = purr_value_objects.items[purr_value_objects.done];\n"
                  "        switch (one.store) {\n");
        for (int i = 0; i < codec->count; i++) {
            const decl *d = codec->items[i].decl;
            if (codec->items[i].kind != TY_STRUCT || !d->is_shared) continue;
            bool any = false;
            for (int k = 0; k < d->fields.count; k++) {
                const field *f = &d->fields.items[k];
                if (!f->heard) continue;
                if (!any) sb_printf(o, "        case %du: { // " STR_FMT "\n            purr_store *const st = purr_objects_active(%du);\n", d->shared_index,
                                    STR_ARG((d->value_of ? d->value_of : d)->qualified), d->shared_index);
                any = true;
                const int id = client_codec_id(codec, f->type);
                const char *name = type_cname(d), *fn = field_cname(f);
                if (get) sb_printf(o, "            { %s v = {0}; if (!purr_client_get%d(in, &v, %s, 0u, budget)) return false; *purr_smut_%s_%s(st, (%s){one.id}) = v; }\n",
                                   shared_column_type(f->type), id, heard_where(g), name, fn, name);
                else sb_printf(o, "            purr_client_put%d(out, purr_sref_%s_%s(st, (%s){one.id}), 0u);\n", id, name, fn, name);
            }
            if (any) sb_put(o, "            break;\n        }\n");
        }
        sb_printf(o, "        default: break;\n        }\n    }\n%s}\n\n", get ? "    return true;\n" : "");
    }
}

// The order a grid's chunks are written in, before the first of the codec's types that is one: of those from `first` on, where
// the ones before have their code already
static void gen_client_grid_order(sb *o, const client_codec *codec, const int first)
{
    int at = 0;
    while (at < codec->count && codec->items[at].kind != TY_GRID) at++;
    if (at < first || at == codec->count) return;
    sb_put(o, "PURR_HELPER int purr_client_grid_position_compare(const int32_t a[3], const int32_t b[3])\n{\n"
              "    for (int k = 2; k >= 0; k--) { if (a[k] < b[k]) return -1; if (a[k] > b[k]) return 1; }\n"
              "    return 0;\n}\n\n"
              "static int purr_client_grid_compare(const void *left, const void *right)\n{\n"
              "    const purr_grid_record *a = left, *b = right;\n"
              "    return purr_client_grid_position_compare(a->chunk, b->chunk);\n}\n\n");
}

static void gen_client_codecs(gen *g, client_codec *codec)
{
    sb *o = &g->c;
    if (client_codec_objects(codec)) sb_put(o, "// The objects in the value being written or read, which it says by their numbers here\nstatic _Thread_local purr_object_refs purr_value_objects;\n\n");
    if (objects_keyed(g->prog)) {
        sb_put(o, "// ...but in what a player is told of the match, where it says them by their keys; and in what a player's hash is of, which\n"
                  "// has them apart (client_objects_codegen.inc)\n"
                  "#define PURR_VALUE_KEYS 1u\n#define PURR_VALUE_NONE 2u\nstatic _Thread_local uint8_t purr_value_by;\n"
                  "static _Thread_local const purr_object_keys *purr_value_keys; // Which one each key is, in the world being read into\n\n");
    }
    sb_put(o, "PURR_HELPER bool purr_client_budget(uint64_t *remaining, uint64_t bytes)\n{\n"
              "    if (bytes > *remaining) return false;\n    *remaining -= bytes;\n    return true;\n}\n\n");
    // purr_write_bytes and purr_read_bytes with their usual case (room, no
    // failure) inline: the codecs go field by field, a call each otherwise
    sb_put(o, "PURR_HELPER void purr_client_write(purr_writer *out, const void *v, const uint32_t size)\n{\n"
              "    if (!out->overflow && out->capacity - out->size >= size) {\n"
              "        if (size) memcpy(out->data + out->size, v, size);\n        out->size += size;\n"
              "    } else purr_write_bytes(out, v, size);\n}\n\n"
              "PURR_HELPER void purr_client_write_floats(purr_writer *out, const void *v, const uint32_t size, const uint32_t stride,\n"
              "                                          const purr_floats *floats, const uint32_t runs)\n{\n"
              "    const uint32_t at = out->size;\n"
              "    purr_client_write(out, v, size);\n"
              "    if (out->size - at == size) purr_nan_each(out->data + at, size, stride, floats, runs);\n}\n\n"
              "PURR_HELPER const uint8_t *purr_client_read(purr_reader *in, const uint32_t size)\n{\n"
              "    if (in->failed || in->size - in->at < size) return purr_read_bytes(in, size);\n"
              "    const uint8_t *at = in->data + in->at;\n    in->at += size;\n    return at;\n}\n\n");
    // A list read element by element grows as purr_list_add grows it: an add
    // that finds no room left (or a block that isn't the list's own) takes
    // room as that add would, through the same reserve; adds that find room
    // take nothing, so they're done at once, as far as `most`. The heap gets
    // the same blocks in the same order, and callers fill the room they have
    // before asking for more, so it comes out byte for byte the same.
    sb_put(o, "PURR_HELPER bool purr_client_list_grow(purr_list *v, const uint32_t need, const uint32_t most, const uint32_t size, const uint32_t where)\n{\n"
              "    uint32_t count = (uint32_t)purr_list_count(*v);\n"
              "    while (count < need) {\n"
              "        const purr_block *b = purr_block_at(v->at);\n"
              "        uint32_t to = count + 1u;\n"
              "        if (b && b->b != PURR_LIST_ASSET && !purr_pack_holds(v->at) && purr_handle_in(v->at, where)) {\n"
              "            const uint64_t room = b->b & PURR_LIST_CHUNKED ? (uint64_t)(b->b & ~PURR_LIST_CHUNKED) * (PURR_LIST_CHUNK / size) : b->b;\n"
              "            if (room > count) to = room < most ? (uint32_t)room : most;\n"
              "        }\n"
              "        purr_list_resize(v, (int32_t)to, size, where);\n"
              "        if ((uint32_t)purr_list_count(*v) != to) return false;\n"
              "        count = to;\n"
              "    }\n    return true;\n}\n\n");
    gen_client_grid_order(o, codec, 0);
    if (g->prog->visibility_state && g->prog->task_slots[0])
        sb_put(o, "#include \"purr/client_waits.h\"\n\n"
                  "// Where the handles of tasks in the values being written are noted, for what a player is told of them after\n"
                  "static _Thread_local purr_client_handles *purr_client_noting;\n\n");
    for (int i = 0; i < codec->count; i++) {
        const char *ct = elem_ctype(codec->items[i]);
        sb_printf(o, "PURR_HELPER void purr_client_put%d(purr_writer *, const %s *, uint32_t);\n", i, ct);
        sb_printf(o, "PURR_HELPER bool purr_client_get%d(purr_reader *, %s *, uint32_t, uint32_t, uint64_t *);\n", i, ct);
        sb_printf(o, "PURR_HELPER bool purr_client_skip%d(purr_reader *, uint32_t);\n", i);
    }
    sb_put(o, "\n");
    for (int i = 0; i < codec->count; i++) {
        gen_client_codec_value(g, codec, i);
        gen_client_codec_skip(g, codec, i);
    }
    gen_client_codec_objects(g, codec);
}

// Whether a value of `t` holds anything in the heap (text, lists, maps, sets,
// grids), which its projection hash reaches through: purr_client_hv<id>.
static bool client_codec_heapy_in(const program *prog, const type t, type_walk *been)
{
    switch (t.kind) {
    case TY_STRING: case TY_LIST: case TY_MAP: case TY_SET: case TY_GRID: return true;
    case TY_ARRAY: return client_codec_heapy_in(prog, t.decl->fields.items[0].type, been);
    case TY_STRUCT: case TY_COMPONENT: case TY_SINGLETON: case TY_INPUT: case TY_EVENT: case TY_RECORD:
        if (t.kind == TY_STRUCT && t.decl && t.decl->is_shared) return false;
        if (t.kind == TY_RECORD && t.decl->array_of) return client_codec_heapy_in(prog, (type){TY_RECORD, t.decl->array_of}, been);
        if (!type_walk_new(been, t.decl)) return false;
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            if (f->typed || recipient_private_field(prog, t.decl, f)) continue;
            if (client_codec_heapy_in(prog, f->type, been)) return true;
        }
        return false;
    default: return false;
    }
}

static bool client_codec_heapy(const program *prog, const type t)
{
    type_walk been = {0};
    return client_codec_heapy_in(prog, t, &been);
}
