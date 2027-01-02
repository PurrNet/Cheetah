// Build code (build_code.c runs it): in the game, the constants it made; and the program
// that runs it (codegen_options.build_program), which is the game's C with a main that calls each asset's and
// constant's code and writes what it returned for purrc to read (build_code.c reads it back).

static void put_c_bytes(sb *o, const uint8_t *data, const size_t size)
{
    for (size_t i = 0; i < size; i++) sb_printf(o, "%s0x%02x", i ? "," : "", (unsigned)data[i]);
    if (!size) sb_put(o, "0");
}

typedef VEC(const char *) text_places;

// Where each text of `place`, a value of type `t`, is: "v.name", "v.tags.at[1]"
static void build_texts_of(const type t, const char *place, text_places *out)
{
    if (t.kind == TY_STRING) {
        vec_push(*out, place);
        return;
    }
    if (!type_has_text(t) || (t.kind != TY_ARRAY && t.kind != TY_STRUCT)) return;
    const int count = t.kind == TY_ARRAY ? t.decl->array_length : t.decl->fields.count;
    for (int i = 0; i < count; i++) {
        const field *f = &t.decl->fields.items[t.kind == TY_ARRAY ? 0 : i];
        sb at = {0};
        if (t.kind == TY_ARRAY) sb_printf(&at, "%s.at[%d]", place, i);
        else sb_printf(&at, "%s.%s", place, field_cname(f));
        build_texts_of(f->type, at.data, out);
    }
}

// The function that gives a struct build code made with its texts, in the scratch area, as a struct written out has them
static void gen_build_whole(sb *o, const decl *d, const char *name)
{
    text_places places = {0};
    build_texts_of(d->return_type, "v", &places);
    sb_printf(o, "static __attribute__((unused)) %s purr_whole_%s(void)\n{\n    %s v = purr_const_%s.value;\n", c_type(d->return_type),
              name, c_type(d->return_type), name);
    const build_value *v = d->built;
    size_t at = 0;
    for (int i = 0; v && i < places.count; i++) {
        uint32_t bytes = 0;
        const bool there = v->texts_size - at >= sizeof bytes;
        if (there) memcpy(&bytes, v->texts + at, sizeof bytes);
        if (!there || bytes > v->texts_size - at - sizeof bytes) {
            diag_error_rule(d->at, "the build code's result for '" STR_FMT "' is invalid; build the game again", STR_ARG(d->qualified));
            break;
        }
        at += sizeof bytes;
        const str text = {(const char *)v->texts + at, (int)bytes};
        at += bytes;
        if (!bytes) continue;
        int chars = 0;
        for (int k = 0; k < text.len; k++) chars += ((unsigned char)text.ptr[k] & 0xC0u) != 0x80u;
        sb_printf(o, "    %s = purr_text_temp((purr_str){", places.items[i]);
        gen_c_raw_literal(o, text);
        sb_printf(o, ", %d, %d});\n", text.len, chars);
    }
    sb_put(o, "    return v;\n}\n");
}

// The constants build code made: what reads them reads these (build_constant_cname).
static void gen_build_constants(gen *g)
{
    sb *o = &g->c;
    bool any = false;
    for (int i = 0; i < g->prog->build_roots.count; i++) {
        const decl *d = g->prog->build_roots.items[i];
        if (d->kind != DECL_CONST || !d->build_fn) continue;
        if (!any) sb_put(o, "// Constants build code made\n");
        any = true;
        const type t = d->return_type;
        const char *name = decl_cname(d);
        if (generating_build) { // Set by main as their code runs, in order
            sb_printf(o, "static %s purr_const_%s; // " STR_FMT "\n", c_type(t), name, STR_ARG(d->qualified));
            continue;
        }
        const build_value *v = d->built;
        if (t.kind == TY_LIST) continue; // The pack's: a hidden asset (build_code.c, build_code_apply)
        if (t.kind == TY_STRING) {
            sb_printf(o, "static const purr_str purr_const_%s __attribute__((unused)) = {", name);
            gen_c_raw_literal(o, (str){v && v->size ? (const char *)v->data : "", v ? (int)v->size : 0});
            sb_printf(o, ", %d, %d}; // " STR_FMT "\n", v ? (int)v->size : 0, v ? (int)v->chars : 0, STR_ARG(d->qualified));
            continue;
        }
        // A plain value: its bytes, as build code left them, which C reads as its type while compiling
        const int size = type_layout(t).size;
        // (Nothing may read it: a match makes its own object of one that has another constant's in it, decl.match_fill)
        sb_printf(o, "static const union { uint8_t bytes[%d]; %s value; } purr_const_%s __attribute__((unused)) = {{", size > 0 ? size : 1, c_type(t), name);
        if (v && (int)v->size == size) put_c_bytes(o, v->data, v->size);
        else put_c_bytes(o, NULL, 0);
        sb_printf(o, "}}; // " STR_FMT "\n", STR_ARG(d->qualified));
        if (type_has_text(t)) gen_build_whole(o, d, name);
    }
    if (any) sb_put(o, "\n");
}

// The build program's main: each root's code, in the order build_code.c put them (what one reads, first), and what
// it returned, written for purrc.
static void gen_build_main(gen *g)
{
    sb *o = &g->c;
    const program *prog = g->prog;
    sb_put(o, "\n// ---------------------------------------------------------------------------\n"
              "// Build code's program (purrc's build_code.c): each asset's and constant's code, and what it made\n\n"
              "#include <stdio.h>\n#include <stdlib.h>\n\n"
              "static FILE *purr_build_out;\n\n"
              "static void purr_build_put(const void *data, const uint64_t size)\n{\n"
              "    fwrite(&size, sizeof size, 1, purr_build_out);\n"
              "    if (size) fwrite(data, 1, (size_t)size, purr_build_out);\n}\n\n"
              "static void purr_build_list(const purr_list l, const uint32_t size)\n{\n"
              "    const int32_t count = purr_list_count(l);\n"
              "    const uint64_t bytes = (uint64_t)(count > 0 ? count : 0) * size;\n"
              "    fwrite(&bytes, sizeof bytes, 1, purr_build_out);\n"
              "    for (int32_t i = 0; i < count; i++) fwrite(purr_list_at(l, i, size), 1, size, purr_build_out);\n}\n\n"
              "static void purr_build_texts(const purr_text *texts, const int32_t count)\n{\n"
              "    uint64_t bytes = 0;\n"
              "    for (int32_t i = 0; i < count; i++) bytes += 4u + (uint64_t)purr_text_view(texts[i]).bytes;\n"
              "    fwrite(&bytes, sizeof bytes, 1, purr_build_out);\n"
              "    for (int32_t i = 0; i < count; i++) {\n"
              "        const purr_str s = purr_text_view(texts[i]);\n"
              "        fwrite(&s.bytes, 4, 1, purr_build_out);\n"
              "        if (s.bytes) fwrite(s.ptr, 1, (size_t)s.bytes, purr_build_out);\n    }\n}\n\n"
              "static void purr_build_grid(const purr_grid g, const purr_grid_shape *s)\n{\n"
              "    int32_t size[3];\n    purr_grid_size(g, size);\n"
              "    const int32_t wh[2] = {size[0] > 0 && size[1] > 0 ? size[0] : 0, size[0] > 0 && size[1] > 0 ? size[1] : 0};\n"
              "    purr_build_put(wh, sizeof wh);\n"
              "    const uint64_t bytes = (uint64_t)wh[0] * (uint64_t)wh[1] * s->cell;\n"
              "    fwrite(&bytes, sizeof bytes, 1, purr_build_out);\n"
              "    static const uint8_t zero[64];\n"
              "    for (int32_t y = 0; y < wh[1]; y++) {\n"
              "        for (int32_t x = 0; x < wh[0]; x++) {\n"
              "            const void *c = purr_grid_peek(g, x, y, 0, s);\n"
              "            fwrite(c ? c : zero, 1, s->cell, purr_build_out);\n"
              "        }\n    }\n}\n\n");
    if (prog->mesh_level->named) { // A mesh's levels, in one blob: each one's error, its count of indices, and them
        const decl *level = prog->mesh_level;
        const char *indices = field_cname(&level->fields.items[0]), *error = field_cname(&level->fields.items[1]);
        sb_printf(o, "static void purr_build_levels(const purr_list levels)\n{\n"
                     "    const int32_t count = purr_list_count(levels);\n    uint64_t bytes = 0;\n"
                     "    for (int32_t i = 0; i < count; i++) {\n"
                     "        const %s *l = purr_list_at(levels, i, sizeof *l);\n"
                     "        bytes += 8u + 4u * (uint64_t)purr_list_count(l->%s);\n    }\n"
                     "    fwrite(&bytes, sizeof bytes, 1, purr_build_out);\n"
                     "    for (int32_t i = 0; i < count; i++) {\n"
                     "        const %s *l = purr_list_at(levels, i, sizeof *l);\n"
                     "        const int32_t n = purr_list_count(l->%s);\n"
                     "        fwrite(&l->%s, 4, 1, purr_build_out);\n        fwrite(&n, 4, 1, purr_build_out);\n"
                     "        for (int32_t k = 0; k < n; k++) fwrite(purr_list_at(l->%s, k, 4u), 4, 1, purr_build_out);\n"
                     "    }\n}\n\n",
                  type_cname(level), indices, type_cname(level), indices, error, indices);
    }
    sb_put(o, "int main(int argc, char **argv)\n{\n"
              "    if (argc != 3) {\n        fprintf(stderr, \"usage: <pack> <results>\\n\");\n        return 2;\n    }\n");
    if (prog->assets.count) {
        sb_put(o, "    FILE *in = fopen(argv[1], \"rb\");\n"
                  "    if (!in) {\n        fprintf(stderr, \"can't read the pack '%s'\\n\", argv[1]);\n        return 2;\n    }\n"
                  "    fseek(in, 0, SEEK_END);\n    const long size = ftell(in);\n    fseek(in, 0, SEEK_SET);\n"
                  "    uint8_t *pack = malloc(size > 0 ? (size_t)size : 1u);\n"
                  "    if (!pack || size < 0 || fread(pack, 1, (size_t)size, in) != (size_t)size) return 2;\n"
                  "    fclose(in);\n"
                  "    if (!purr_assets_load(pack, (size_t)size)) {\n        fprintf(stderr, \"the pack doesn't load\\n\");\n        return 2;\n    }\n");
    }
    sb_put(o, "    static purr_heaps purr_build_heap;\n    purr_text_use(&purr_build_heap, NULL);\n");
    if (prog->assets.count) sb_put(o, "    purr_pack_use();\n");
    sb_put(o, "    purr_build_out = fopen(argv[2], \"wb\");\n"
              "    if (!purr_build_out) {\n        fprintf(stderr, \"can't write '%s'\\n\", argv[2]);\n        return 2;\n    }\n");
    if (prog->uses_shared) { // What its code makes objects in, and the game's constants' ones, each root's once it's made
        sb_printf(o, "    static purr_stores_alone purr_alone;\n    purr_stores_alone_begin(&purr_alone, %du, purr_objects_descs, %s);\n"
                     "    purr_store *const purr_stores = purr_active_stores;\n    (void)purr_stores;\n", prog->shared_structs.count, prog->local_objects ? "true" : "false");
        if (prog->object_constants) sb_put(o, "    purr_constants_alone(&purr_alone);\n");
    }
    for (int i = 0; i < prog->build_roots.count; i++) {
        const decl *d = prog->build_roots.items[i];
        const decl *fn = d->build_fn;
        if (!fn) continue;
        const type t = fn->return_type;
        sb called = {0};
        sb by = {0};
        sb_printf(&by, "UINT64_C(%d)", i + 1);
        sb_printf(&called, "%s(%s)", routine_cname(fn), takes_cause(fn) ? by.data : "");
        const char *call = called.data;
        sb_printf(o, "    { // " STR_FMT "\n", STR_ARG(d->qualified));
        sb_printf(o, "        const uint32_t purr_index = %du;\n        fwrite(&purr_index, sizeof purr_index, 1, purr_build_out);\n", i);
        if (d->kind == DECL_CONST) {
            if (t.kind == TY_STRING) {
                sb_printf(o, "        const purr_str purr_v = %s;\n        purr_build_put(purr_v.ptr, (uint64_t)purr_v.bytes);\n"
                             "        purr_build_put(NULL, 0);\n", call);
            } else if (t.kind == TY_LIST) {
                sb_printf(o, "        const purr_list purr_v = %s;\n        purr_build_list(purr_v, (uint32_t)sizeof(%s));\n"
                             "        purr_build_put(NULL, 0);\n", call, c_type(list_elem(t.decl)));
            } else {
                sb_printf(o, "        %s purr_v;\n        memset(&purr_v, 0, sizeof purr_v);\n        purr_v = %s;\n", c_type(t), call);
                text_places texts = {0};
                build_texts_of(t, "purr_v", &texts);
                if (!texts.count) sb_put(o, "        purr_build_put(&purr_v, sizeof purr_v);\n        purr_build_put(NULL, 0);\n");
                else { // A text is a handle, which means nothing outside this program: zeros for each, then what they say
                    sb_put(o, "        const purr_text purr_texts[] = {");
                    for (int k = 0; k < texts.count; k++) sb_printf(o, "%s%s", k ? ", " : "", texts.items[k]);
                    sb_printf(o, "};\n        %s purr_all = purr_v;\n", c_type(t));
                    for (int k = 0; k < texts.count; k++) sb_printf(o, "        %s = (purr_text){0};\n", texts.items[k]);
                    sb_printf(o, "        purr_build_put(&purr_v, sizeof purr_v);\n        purr_build_texts(purr_texts, %d);\n"
                                 "        purr_v = purr_all;\n", texts.count);
                }
            }
            sb_printf(o, "        purr_const_%s = purr_v;\n", decl_cname(d));
            if (d->match_fill) {
                const bool active = g->stores_active;
                g->stores_active = true;
                g->constants_own = prog->local_objects;
                g->indent = 2;
                const made_by was = gen_by_given(g, by.data);
                gen_stmt(g, d->match_fill);
                g->by = was;
                g->indent = 0;
                g->stores_active = active;
                g->constants_own = false;
            }
            sb_put(o, "    }\n");
            continue;
        }
        const char *global = asset_cname(d);
        switch (d->asset_kind) {
        case ASSET_TEXT:
            sb_printf(o, "        const purr_str purr_v = %s;\n        purr_build_put(purr_v.ptr, (uint64_t)purr_v.bytes);\n"
                         "        %s = purr_v;\n", call, global);
            break;
        case ASSET_BYTES:
            sb_printf(o, "        const purr_list purr_v = %s;\n        purr_build_list(purr_v, 1u);\n        %s = purr_v;\n", call, global);
            break;
        case ASSET_GRID:
            sb_printf(o, "        const purr_grid purr_v = %s;\n        purr_build_grid(purr_v, &%s);\n        %s = purr_v;\n", call,
                      grid_shape_name(t.decl), global);
            break;
        case ASSET_MESH: {
            const decl *ref = t.kind == TY_STRUCT && t.decl->asset_ref_of ? t.decl : NULL;
            const decl *vertex = asset_vertex(d->return_type);
            if (!ref || !vertex) {
                sb_put(o, "        purr_build_put(NULL, 0);\n        purr_build_put(NULL, 0);\n        purr_build_put(NULL, 0);\n    }\n");
                continue;
            }
            sb_printf(o, "        const %s purr_v = %s;\n        const purr_mesh_lists purr_m = purr_resolve_%s(purr_v);\n"
                         "        purr_build_list(purr_m.vertices, (uint32_t)sizeof(%s));\n        purr_build_list(purr_m.indices, 4u);\n",
                      c_type(t), call, type_cname(ref), type_cname(vertex));
            if (build_levels_table) sb_put(o, "        purr_build_levels(purr_build_levels_of(purr_v.id));\n");
            else sb_put(o, "        purr_build_put(NULL, 0);\n");
            sb_printf(o, "        %s = purr_m;\n", global);
            break;
        }
        default: break;
        }
        sb_put(o, "    }\n");
    }
    sb_put(o, "    return fclose(purr_build_out) == 0 ? 0 : 2;\n}\n");
}
