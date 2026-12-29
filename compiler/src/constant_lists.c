#include "constant_lists.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset_files.h"
#include "common.h"
#include "purr/sha256.h"
#include "types.h"

// A component's lists of fewer bytes than this together stay in the code: the pack's pages are 16 KiB, and a few
// numbers cost the match nothing
enum { KEPT_LEAST = 4096 };

// A number as it's written: whole, or a float's
typedef struct number_value {
    bool whole;
    int64_t i;
    float f;
} number_value;

static bool number_of(const expr *e, number_value *n)
{
    bool minus = false;
    while (e->kind == E_UNARY && !e->method && (e->op == T_MINUS || e->op == T_PLUS)) {
        minus ^= e->op == T_MINUS;
        e = e->lhs;
    }
    if (e->kind == E_INT && !e->is_char) {
        *n = (number_value){.whole = true, .i = minus ? -e->int_value : e->int_value};
        return e->int_value >= INT32_MIN && e->int_value <= INT32_MAX;
    }
    if (e->kind != E_FLOAT || e->is_double) return false;
    if (e->is_degrees) {
        n->f = e->float_value;
    } else { // As C reads the same text (gen_float_literal): the float nearest it
        char text[64];
        int length = 0;
        for (int i = 0; i < e->text.len; i++) {
            const char c = e->text.ptr[i];
            if (c == '_' || (i == e->text.len - 1 && (c == 'f' || c == 'F'))) continue;
            if (length + 1 >= (int)sizeof text) return false;
            text[length++] = c;
        }
        text[length] = '\0';
        char *end;
        n->f = strtof(text, &end);
        if (end != text + length || !isfinite(n->f)) return false;
    }
    n->whole = false;
    if (minus) n->f = -n->f;
    return true;
}

static bool put_scalar(const expr *e, const type_kind want, uint8_t *to)
{
    number_value n;
    if (!number_of(e, &n)) return false;
    if (want == TY_FLOAT) {
        const float f = n.whole ? (float)n.i : n.f;
        memcpy(to, &f, sizeof f);
        return true;
    }
    if (!n.whole) return false;
    if (want == TY_INT) {
        const int32_t i = (int32_t)n.i;
        memcpy(to, &i, sizeof i);
        return n.i >= INT32_MIN && n.i <= INT32_MAX;
    }
    *to = (uint8_t)n.i;
    return want == TY_BYTE && n.i >= 0 && n.i <= UINT8_MAX;
}

// How many floats a list's element is, or 0 for one that isn't floats; false for one no list here has
static bool element_known(const type t, int *floats)
{
    *floats = t.kind == TY_FLOAT ? 1 : t.kind == TY_FLOAT2 ? 2 : t.kind == TY_FLOAT3 ? 3 : t.kind == TY_FLOAT4 ? 4 : 0;
    return *floats || t.kind == TY_INT || t.kind == TY_BYTE;
}

static bool put_element(const expr *e, const type want, const int floats, uint8_t *to)
{
    if (floats < 2) return put_scalar(e, want.kind, to);
    if (e->kind != E_CALL || e->call != CALL_CONSTRUCT || e->type.kind != want.kind) return false;
    if (e->ctor == CTOR_SPLAT && e->args.count == 1) {
        for (int i = 0; i < floats; i++) {
            if (!put_scalar(e->args.items[0], TY_FLOAT, to + 4 * i)) return false;
        }
        return true;
    }
    if (e->ctor != CTOR_COMPONENTS || e->args.count != floats) return false;
    for (int i = 0; i < floats; i++) {
        if (!put_scalar(e->args.items[i], TY_FLOAT, to + 4 * i)) return false;
    }
    return true;
}

static type element_of(const expr *list)
{
    return list->type.decl->fields.items[0].type;
}

// The bytes a written list is, `element` each, or NULL for one that isn't all numbers
static uint8_t *bytes_of(const expr *list, const type element, const size_t size)
{
    int floats;
    if (!element_known(element, &floats)) return NULL;
    uint8_t *bytes = arena_alloc((size_t)list->args.count * size);
    for (int i = 0; i < list->args.count; i++) {
        if (!put_element(list->args.items[i], element, floats, bytes + (size_t)i * size)) return NULL;
    }
    return bytes;
}

// The list a field is given, written there or as the constant it names: NULL for any other value
static const expr *written(const field_init *init)
{
    const expr *e = init->value;
    if (!e || !init->field || init->field->type.kind != TY_LIST) return NULL;
    if ((e->kind == E_NAME || e->kind == E_MEMBER) && e->bind == BIND_CONST && e->constant && !e->constant->build_fn)
        e = e->constant->list_literal;
    return e && e->kind == E_LIST && e->type.kind == TY_LIST && !e->sized && !e->entries && e->args.count > 0 ? e : NULL;
}

static void put_asset(decl *d, const char *key, const uint8_t *bytes, const size_t size, const uint32_t element, const uint8_t hash[32])
{
    d->asset_kind = ASSET_VALUES;
    asset_value *v = NEW(asset_value);
    v->kind = ASSET_VALUES;
    v->items = NEW(asset_match);
    v->count = 1;
    v->items[0] = (asset_match){.key = key, .data = bytes, .size = size,
                                .built = true, .element = element, .count = (uint32_t)(size / element)};
    memcpy(v->items[0].hash, hash, 32);
    d->asset = v;
}

static void hash_values(const uint8_t *bytes, const size_t size, const uint32_t element, uint8_t hash[32])
{
    purr_sha256 s;
    purr_sha256_init(&s);
    purr_sha256_add(&s, &element, sizeof element);
    purr_sha256_add(&s, bytes, size);
    purr_sha256_end(&s, hash);
}

bool constant_list_packed(decl *k, const expr *list)
{
    if (list->type.kind != TY_LIST || list->entries) return false;
    const type element = element_of(list);
    const uint32_t each = (uint32_t)type_layout(element).size;
    const uint8_t *bytes = bytes_of(list, element, each);
    if (!bytes) return false;
    const size_t size = (size_t)list->args.count * each;
    uint8_t hash[32];
    hash_values(bytes, size, each, hash);
    char *key = arena_alloc((size_t)k->qualified.len + 1);
    memcpy(key, k->qualified.ptr, (size_t)k->qualified.len);
    key[k->qualified.len] = '\0';
    put_asset(k, key, bytes, size, each, hash);
    return true;
}

// The pack's asset of those bytes, one for all the lists that are the same: named by its type and what's in it, so the
// same level is the same simulation wherever and however often it's built
static decl *asset_of(program *prog, const expr *list, const uint8_t *bytes, const uint32_t element)
{
    const size_t size = (size_t)list->args.count * element;
    const char *of = type_name(list->type);
    uint8_t hash[32], both[32];
    hash_values(bytes, size, element, hash);
    purr_sha256 s;
    purr_sha256_init(&s);
    purr_sha256_add(&s, of, strlen(of));
    purr_sha256_add(&s, hash, sizeof hash);
    purr_sha256_end(&s, both);
    char *name = arena_alloc(sizeof "Written_" + 32);
    memcpy(name, "Written_", sizeof "Written_");
    for (int i = 0; i < 16; i++) snprintf(name + 8 + 2 * i, 3, "%02x", both[i]);
    for (int i = prog->assets.count - 1; i >= 0; i--) {
        if (str_eq_c(prog->assets.items[i]->qualified, name)) return prog->assets.items[i];
    }
    decl *d = NEW(decl);
    d->kind = DECL_ASSET;
    d->at = list->at;
    d->name = d->qualified = str_from(name);
    d->return_type = list->type;
    d->index = 2;
    put_asset(d, name, bytes, size, element, hash);
    vec_push(prog->assets, d);
    return d;
}

// The lists written out in one value, where they're enough together
static void keep_lists(program *prog, const expr *value)
{
    size_t together = 0;
    for (int k = 0; k < value->inits.count; k++) {
        const expr *list = written(&value->inits.items[k]);
        if (list) together += (size_t)list->args.count * type_layout(element_of(list)).size;
    }
    if (together < KEPT_LEAST) return;
    for (int k = 0; k < value->inits.count; k++) {
        const expr *list = written(&value->inits.items[k]);
        if (!list) continue;
        const type element = element_of(list);
        const uint32_t size = (uint32_t)type_layout(element).size;
        const uint8_t *bytes = bytes_of(list, element, size);
        if (!bytes) continue;
        decl *d = asset_of(prog, list, bytes, size);
        // In place, as whatever holds the value holds it: a name of the asset
        expr *held = value->inits.items[k].value;
        const expr was = *held;
        *held = (expr){.kind = E_NAME, .at = was.at, .name = d->name, .bind = BIND_ASSET, .constant = d, .type = was.type};
    }
}

void constant_lists_kept(program *prog)
{
    for (int i = 0; i < prog->list_values.count; i++) keep_lists(prog, prog->list_values.items[i]);
    // A row's own lists are tables of its type's (data_codegen.inc); one in a struct the row holds would be made at each read
    for (int i = 0; i < prog->data_rows.count; i++) {
        const expr *row = prog->data_rows.items[i]->value;
        for (int k = 0; row && k < row->inits.count; k++) {
            const expr *held = row->inits.items[k].value;
            if (held && held->kind == E_LITERAL && held->type.kind == TY_STRUCT) keep_lists(prog, held);
        }
    }
}

bool constant_number(const expr *e, float *out)
{
    number_value n;
    if (!e || !number_of(e, &n)) return false;
    *out = n.whole ? (float)n.i : n.f;
    return true;
}

bool constant_vector(const expr *e, const int count, float *out)
{
    if (!e || e->kind != E_CALL || e->call != CALL_CONSTRUCT) return false;
    const bool splat = e->ctor == CTOR_SPLAT && e->args.count == 1;
    if (!splat && (e->ctor != CTOR_COMPONENTS || e->args.count != count)) return false;
    for (int i = 0; i < count; i++) {
        if (!constant_number(e->args.items[splat ? 0 : i], out + i)) return false;
    }
    return true;
}

const uint8_t *constant_list_bytes(const expr *e, size_t *size)
{
    *size = 0;
    if (!e || e->type.kind != TY_LIST) return NULL;
    if ((e->kind == E_NAME || e->kind == E_MEMBER) && e->bind == BIND_ASSET && e->constant && e->constant->asset)
        return e->constant->asset->count == 1 ? asset_match_bytes(&e->constant->asset->items[0], size) : NULL;
    const field_init init = {.value = (expr *)(uintptr_t)e, .field = &(field){.type = e->type}};
    const expr *list = written(&init);
    if (!list) return NULL;
    const type element = element_of(list);
    const size_t each = type_layout(element).size;
    *size = (size_t)list->args.count * each;
    return bytes_of(list, element, each);
}
