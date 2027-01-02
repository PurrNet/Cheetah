#include "types.h"

#include <stdarg.h>
#include <stdio.h>

#include "purr/devices.h" // purr_devices' size, which the input holds when match code reads devices
#include "purr/embed_game.h"

#define MASK_BIT(b) [b] = {[MAX_COMPONENTS / 64 - 1] = UINT64_C(1) << (b)}
#define MASK_BITS(b) MASK_BIT(b), MASK_BIT((b) + 1), MASK_BIT((b) + 2), MASK_BIT((b) + 3), MASK_BIT((b) + 4), MASK_BIT((b) + 5), MASK_BIT((b) + 6), MASK_BIT((b) + 7)
const uint64_t mask_bits[64][MAX_COMPONENTS / 64] = {
    MASK_BITS(0), MASK_BITS(8), MASK_BITS(16), MASK_BITS(24), MASK_BITS(32), MASK_BITS(40), MASK_BITS(48), MASK_BITS(56),
};
#undef MASK_BITS
#undef MASK_BIT

static const struct {
    const char *name;
    type_kind kind;
    const char *suffix;
    const char *c_name;
} builtins[] = {
    {"bool", TY_BOOL, "b", "bool"},
    {"byte", TY_BYTE, "i", "uint8_t"},
    {"char", TY_CHAR, "ch", "int32_t"},
    {"int", TY_INT, "i", "int32_t"},
    {"long", TY_LONG, "l", "int64_t"},
    {"int2", TY_INT2, "i2", "purr_int2"},
    {"int3", TY_INT3, "i3", "purr_int3"},
    {"int4", TY_INT4, "i4", "purr_int4"},
    {"float", TY_FLOAT, "f", "float"},
    {"float2", TY_FLOAT2, "f2", "purr_float2"},
    {"float3", TY_FLOAT3, "f3", "purr_float3"},
    {"float4", TY_FLOAT4, "f4", "purr_float4"},
    {"double", TY_DOUBLE, "d", "double"},
    {"double2", TY_DOUBLE2, "d2", "purr_double2"},
    {"double3", TY_DOUBLE3, "d3", "purr_double3"},
    {"double4", TY_DOUBLE4, "d4", "purr_double4"},
    {"double2x2", TY_DOUBLE2X2, "d2x2", "purr_double2x2"},
    {"double3x3", TY_DOUBLE3X3, "d3x3", "purr_double3x3"},
    {"double4x4", TY_DOUBLE4X4, "d4x4", "purr_double4x4"},
    {"quaternion", TY_QUATERNION, "q", "purr_quaternion"},
    {"float2x2", TY_FLOAT2X2, "f2x2", "purr_float2x2"},
    {"float3x3", TY_FLOAT3X3, "f3x3", "purr_float3x3"},
    {"float4x4", TY_FLOAT4X4, "f4x4", "purr_float4x4"},
    {"Entity", TY_ENTITY, "e", "purr_entity"},
    {"LocalEntity", TY_LOCAL_ENTITY, "le", "purr_entity"},
    {"PlayerID", TY_PLAYER, "p", "purr_player_id"},
    {"Color", TY_COLOR, "c", "purr_color"},
    {"Rect", TY_RECT, "r", "purr_rect"},
    {"Resident", TY_RESIDENT, "resident", "purr_resident"},
    {"UnityEngine.Mesh", TY_UNITY_MESH, "unitymesh", "purr_external_ref"},
    {"UnityEngine.Material", TY_UNITY_MATERIAL, "unitymaterial", "purr_external_ref"},
    {"UnityEngine.AudioClip", TY_UNITY_CLIP, "unityclip", "purr_external_ref"},
};

#define BUILTIN_COUNT (sizeof builtins / sizeof builtins[0])

static const generic_form generic_forms[] = {
    {"Task", 1, {GENERIC_VALUE}, {"the task's result type, like 'Task<int>'"}, NULL, "'>' after the task's result"},
    {"LocalTask", 1, {GENERIC_VALUE}, {"the local task's result type, like 'LocalTask<int>'"}, NULL, "'>' after the task's result"},
    {"Asset", 1, {GENERIC_VALUE}, {"the referenced mesh type, like 'Asset<Mesh<Vertex3>>'"}, NULL, "'>' after the referenced mesh type"},
    {"List", 1, {GENERIC_ELEMENT}, {"the list's element type, like 'List<int>'"}, NULL, "'>' after the list's element type"},
    {"Map", 2, {GENERIC_KEY, GENERIC_ELEMENT},
     {"the map's key type, like 'Map<int, string>'", "the map's value type, like 'Map<int, string>'"},
     "',' between the map's key and value types, like 'Map<int, string>'", "'>' after the map's value type"},
    {"Set", 1, {GENERIC_KEY}, {"the set's key type, like 'Set<int>'"}, NULL, "'>' after the set's key type"},
    {"Grid2", 1, {GENERIC_CELL}, {"the grid's cell type, like 'Grid2<int>'"}, NULL, "'>' after the grid's cell type"},
    {"Grid3", 1, {GENERIC_CELL}, {"the grid's cell type, like 'Grid3<int>'"}, NULL, "'>' after the grid's cell type"},
    {"Mesh", 1, {GENERIC_VERTEX}, {"the mesh's vertex type, like 'Mesh<Vertex3>'"}, NULL, "'>' after the mesh's vertex type"},
    {"SkinnedMesh", 2, {GENERIC_VERTEX, GENERIC_ELEMENT},
     {"the mesh's vertex type, like 'SkinnedMesh<Vertex3>'", "an optional animation and bone contract struct"},
     "',' before the contract type", "'>' after the skinned mesh's types"},
};

const generic_form generic_optional = {"?", 1, {GENERIC_VALUE}, {"the type a T? holds"}, NULL, NULL};
const generic_form generic_fails = {"fails", 1, {GENERIC_ERROR}, {"the error it fails with, like 'fails ParseError'"}, NULL, NULL};

const generic_form *generic_form_named(const str name)
{
    for (size_t i = 0; i < sizeof generic_forms / sizeof generic_forms[0]; i++) {
        if (str_eq_c(name, generic_forms[i].name)) return &generic_forms[i];
    }
    return NULL;
}

bool builtin_type_named(const str name, type *out)
{
    for (size_t i = 0; i < BUILTIN_COUNT; i++) {
        if (str_eq_c(name, builtins[i].name)) {
            *out = (type){builtins[i].kind, NULL};
            return true;
        }
    }
    return false;
}

const char *builtin_type_at(const int index, type_kind *kind)
{
    if (index < 0 || (size_t)index >= BUILTIN_COUNT) return NULL;
    *kind = builtins[index].kind;
    return builtins[index].name;
}

const generic_form *generic_form_at(const int index)
{
    if (index < 0 || (size_t)index >= sizeof generic_forms / sizeof generic_forms[0]) return NULL;
    return &generic_forms[index];
}

void suggest_builtin_types(suggestion *s)
{
    for (size_t i = 0; i < BUILTIN_COUNT; i++) suggest_consider_c(s, builtins[i].name);
}

int type_dim(const type t)
{
    switch (t.kind) {
    case TY_BYTE:
    case TY_INT:
    case TY_DOUBLE:
    case TY_FLOAT: return 1;
    case TY_INT2:
    case TY_DOUBLE2:
    case TY_FLOAT2: return 2;
    case TY_INT3:
    case TY_DOUBLE3:
    case TY_FLOAT3: return 3;
    case TY_INT4:
    case TY_DOUBLE4:
    case TY_FLOAT4: return 4;
    default: return 0;
    }
}

bool type_is_float_based(const type t)
{
    return t.kind == TY_FLOAT || t.kind == TY_FLOAT2 || t.kind == TY_FLOAT3 || t.kind == TY_FLOAT4;
}

bool type_is_int_based(const type t)
{
    return t.kind == TY_BYTE || t.kind == TY_INT || t.kind == TY_INT2 || t.kind == TY_INT3 || t.kind == TY_INT4;
}

bool type_is_double_based(const type t)
{
    return t.kind == TY_DOUBLE || t.kind == TY_DOUBLE2 || t.kind == TY_DOUBLE3 || t.kind == TY_DOUBLE4
        || t.kind == TY_DOUBLE2X2 || t.kind == TY_DOUBLE3X3 || t.kind == TY_DOUBLE4X4;
}

type type_scalar(const type t)
{
    if (type_is_double_based(t)) return (type){TY_DOUBLE, NULL};
    if (type_is_float_based(t)) return (type){TY_FLOAT, NULL};
    return (type){t.kind == TY_BYTE ? TY_BYTE : TY_INT, NULL};
}

bool type_is_numeric(const type t)
{
    return type_dim(t) > 0;
}

bool type_is_integer(const type t)
{
    return t.kind == TY_BYTE || t.kind == TY_INT || t.kind == TY_LONG;
}

int matrix_dim(const type t)
{
    switch (t.kind) {
    case TY_DOUBLE2X2: case TY_FLOAT2X2: return 2;
    case TY_DOUBLE3X3: case TY_FLOAT3X3: return 3;
    case TY_DOUBLE4X4: case TY_FLOAT4X4: return 4;
    default: return 0;
    }
}

int type_shape(const type t)
{
    switch (t.kind) {
    case TY_BOOL: return PURR_SHAPE_BOOL;
    case TY_BYTE: return PURR_SHAPE_BYTE;
    case TY_CHAR: return PURR_SHAPE_CHAR;
    case TY_LONG: return PURR_SHAPE_LONG;
    case TY_QUATERNION: return PURR_SHAPE_QUATERNION;
    case TY_COLOR: return PURR_SHAPE_COLOR;
    case TY_RECT: return PURR_SHAPE_RECT;
    case TY_ENUM: return t.decl->prefab_value ? PURR_SHAPE_PREFAB : PURR_SHAPE_ENUM;
    case TY_STRUCT: return t.decl->optional_of ? PURR_SHAPE_OPTIONAL : PURR_SHAPE_STRUCT;
    case TY_STRING: return PURR_SHAPE_TEXT;
    case TY_LIST: return PURR_SHAPE_LIST;
    case TY_MAP: return PURR_SHAPE_MAP;
    case TY_SET: return PURR_SHAPE_SET;
    case TY_GRID: return PURR_SHAPE_GRID;
    case TY_ARRAY: return PURR_SHAPE_ARRAY;
    case TY_ENTITY: return PURR_SHAPE_ENTITY;
    case TY_LOCAL_ENTITY: return PURR_SHAPE_LOCAL_ENTITY;
    case TY_PLAYER: return PURR_SHAPE_PLAYER;
    case TY_UNITY_MESH:
    case TY_UNITY_MATERIAL:
    case TY_UNITY_CLIP: return PURR_SHAPE_OBJECT;
    default: break;
    }
    if (matrix_dim(t)) return type_is_double_based(t) ? PURR_SHAPE_DOUBLE_MATRIX : PURR_SHAPE_MATRIX;
    if (type_is_double_based(t)) return PURR_SHAPE_DOUBLE;
    if (type_is_float_based(t)) return PURR_SHAPE_FLOAT;
    if (type_is_int_based(t)) return PURR_SHAPE_INT;
    return PURR_SHAPE_OTHER;
}

int type_shape_dim(const type t)
{
    if (matrix_dim(t)) return matrix_dim(t);
    if (t.kind == TY_GRID) return t.decl->dims;
    return type_dim(t) > 0 ? type_dim(t) : t.kind == TY_LONG ? 1 : 0;
}

int type_shape_holds(const type t, const type *held[2])
{
    const bool one = t.kind == TY_LIST || t.kind == TY_SET || t.kind == TY_GRID || t.kind == TY_ARRAY || (t.kind == TY_STRUCT && t.decl->optional_of);
    const int count = t.kind == TY_MAP ? 2 : one ? 1 : 0;
    for (int i = 0; i < count; i++) held[i] = &t.decl->fields.items[i].type;
    return count;
}

// A size that's more than an int says is LAYOUT_MOST, never what the int
// would wrap to: structs of arrays of structs of arrays say gigabytes in a few
// lines, and what reads a size to refuse one that's too big has to find it so.
static int saturated(const int64_t size)
{
    return size > LAYOUT_MOST ? LAYOUT_MOST : (int)size;
}

layout type_layout(const type t)
{
    if (t.kind == TY_BOOL || t.kind == TY_BYTE) return (layout){1, 1};
    if (t.kind == TY_STRUCT && t.decl && t.decl->is_shared) return (layout){4, 4}; // uint32_t purr_store handle
    if (t.kind == TY_STRUCT || t.kind == TY_COMPONENT || t.kind == TY_SINGLETON || t.kind == TY_EVENT) return decl_layout(t.decl);
    if (t.kind == TY_RECORD) return (layout){(int)sizeof(purr_devices), 4}; // The input's devices
    if (t.kind == TY_LONG) return (layout){8, 8};
    if (type_is_double_based(t)) return (layout){8 * (matrix_dim(t) ? matrix_dim(t) * matrix_dim(t) : type_dim(t)), 8};
    if (t.kind == TY_UNITY_MESH || t.kind == TY_UNITY_MATERIAL || t.kind == TY_UNITY_CLIP) return (layout){8, 8}; // purr_external_ref
    if (t.kind == TY_RESIDENT) return (layout){32, 8};      // purr_resident: its pages, then what the hash covers
    // Text, lists and grids are a handle each (purr_handle: 64 bits, see purr/text.h)
    if (t.kind == TY_STRING || t.kind == TY_LIST || t.kind == TY_GRID) return (layout){8, 8};
    if (t.kind == TY_MAP || t.kind == TY_SET) return (layout){32, 8}; // purr_map: two lists, count, padding and insertion order
    if (t.kind == TY_MESH) return (layout){16, 8};                    // purr_mesh_lists: two lists
    if (t.kind == TY_ARRAY) {
        const layout e = type_layout(t.decl->fields.items[0].type);
        return (layout){saturated((int64_t)e.size * t.decl->array_length), e.align};
    }
    if (type_dim(t) > 0) return (layout){4 * type_dim(t), 4};
    if (matrix_dim(t) > 0) return (layout){4 * matrix_dim(t) * matrix_dim(t), 4};
    switch (t.kind) {
    case TY_QUATERNION: case TY_COLOR: case TY_RECT: return (layout){16, 4};
    case TY_ENTITY: case TY_LOCAL_ENTITY: return (layout){16, 8};
    case TY_PLAYER: return (layout){4, 4};
    case TY_ENUM: { // A byte or a ushort, as `enum Voxel : byte` says, or an int
        const int width = t.decl->width == 1 || t.decl->width == 2 ? t.decl->width : 4;
        return (layout){width, width};
    }
    default: return (layout){4, 4};
    }
}

static int64_t round_up(const int64_t n, const int align)
{
    return (n + align - 1) / align * align;
}

layout decl_layout_padded(const decl *d, int *pad)
{
    int64_t size = 0;
    int align = 1;
    for (int i = 0; i < d->fields.count; i++) {
        const layout f = type_layout(d->fields.items[i].type);
        const int before = (int)(round_up(size, f.align) - size);
        if (pad) pad[i] = before;
        size += before + f.size;
        if (f.align > align) align = f.align;
    }
    const int after = (int)(round_up(size, align) - size);
    if (pad) pad[d->fields.count] = after;
    size += after;
    if (d->fields.count == 0) size = 1; // purr_empty
    return (layout){saturated(size), align};
}

layout decl_layout(const decl *d)
{
    if (d->laid_size) return (layout){d->laid_size, d->laid_align};
    return decl_layout_padded(d, NULL);
}

void decl_lay_out(decl *d)
{
    const layout whole = decl_layout_padded(d, NULL);
    d->laid_size = whole.size;
    d->laid_align = whole.align;
}

bool type_holds_long_array(const type t)
{
    if (t.kind == TY_ARRAY) {
        int64_t elements = 1;
        type element = t;
        for (; element.kind == TY_ARRAY; element = element.decl->fields.items[0].type) elements *= element.decl->array_length;
        return elements > PURR_ARRAY_MOST || type_holds_long_array(element);
    }
    if (t.kind != TY_STRUCT) return false;
    if (t.decl && t.decl->is_shared) return false;
    if (t.decl->long_arrays == 0) {
        t.decl->long_arrays = 1;
        for (int i = 0; i < t.decl->fields.count && t.decl->long_arrays == 1; i++) {
            if (type_holds_long_array(t.decl->fields.items[i].type)) t.decl->long_arrays = 2;
        }
    }
    return t.decl->long_arrays == 2;
}

bool field_snaps(const field *f)
{
    for (int k = 0; k < f->attributes.count; k++) if (str_eq_c(f->attributes.items[k].name, "Snap")) return true;
    return false;
}

bool type_leads_to_gliding(const type t)
{
    if (t.kind != TY_STRUCT || !t.decl || t.decl->optional_of || t.decl->interpolate) return false;
    if (t.decl->is_shared) return t.decl->leads_to_gliding;
    for (int i = 0; i < t.decl->fields.count; i++) {
        if (!field_snaps(&t.decl->fields.items[i]) && type_leads_to_gliding(t.decl->fields.items[i].type)) return true;
    }
    return false;
}

bool type_blends(const type t)
{
    if (type_is_double_based(t)) return true;
    if (t.kind == TY_FLOAT || t.kind == TY_QUATERNION || t.kind == TY_COLOR || t.kind == TY_RECT) return true;
    if (type_dim(t) >= 2) return type_is_float_based(t);
    if (matrix_dim(t) > 0) return true;
    if (t.kind != TY_STRUCT) return false;
    if (t.decl && t.decl->is_shared) return t.decl->leads_to_gliding; // The object there is, as it says (purr_objects_gliding)
    if (t.decl->optional_of) return false; // A T? field: a value or nothing, which nothing is between
    if (t.decl->interpolate) return true; // Its own way
    for (int i = 0; i < t.decl->fields.count; i++) {
        const field *f = &t.decl->fields.items[i];
        if (!field_snaps(f) && type_blends(f->type)) return true;
    }
    return false;
}

type vector_type(const bool is_float, const int dim)
{
    static const type_kind floats[] = {TY_ERROR, TY_FLOAT, TY_FLOAT2, TY_FLOAT3, TY_FLOAT4};
    static const type_kind ints[] = {TY_ERROR, TY_INT, TY_INT2, TY_INT3, TY_INT4};
    if (dim < 1 || dim > 4) return (type){TY_ERROR, NULL};
    return (type){is_float ? floats[dim] : ints[dim], NULL};
}

type double_vector_type(const int dim)
{
    static const type_kind kinds[] = {TY_ERROR, TY_DOUBLE, TY_DOUBLE2, TY_DOUBLE3, TY_DOUBLE4};
    if (dim < 1 || dim > 4) return (type){TY_ERROR, NULL};
    return (type){kinds[dim], NULL};
}

type double_matrix_type(const int dim)
{
    static const type_kind kinds[] = {TY_ERROR, TY_ERROR, TY_DOUBLE2X2, TY_DOUBLE3X3, TY_DOUBLE4X4};
    if (dim < 2 || dim > 4) return (type){TY_ERROR, NULL};
    return (type){kinds[dim], NULL};
}

type matrix_column(const type t)
{
    return type_is_double_based(t) ? double_vector_type(matrix_dim(t)) : vector_type(true, matrix_dim(t));
}

type matrix_type(const int dim)
{
    static const type_kind kinds[] = {TY_ERROR, TY_ERROR, TY_FLOAT2X2, TY_FLOAT3X3, TY_FLOAT4X4};
    if (dim < 2 || dim > 4) return (type){TY_ERROR, NULL};
    return (type){kinds[dim], NULL};
}

static bool skin_catalog_guarantees(const decl *wanted, const decl *known)
{
    if (known->skin_metadata_status != 1) return false;
    for (int i = 0; i < wanted->skin_catalog.count; i++) {
        const skinned_member *member = &wanted->skin_catalog.items[i];
        if (wanted->skin_kind == SKIN_ANIMATIONS && member->index >= 0) {
            // Inferred clip members are bound to source ordinals, including
            // duplicate names. A conversion must preserve those ordinals.
            if (member->index >= known->skin_sources.count
                || !str_eq(member->source_name, known->skin_sources.items[member->index])) return false;
            continue;
        }
        int matches = 0;
        for (int j = 0; j < known->skin_sources.count; j++) {
            const str source = known->skin_sources.items[j];
            bool equal = source.len == member->source_name.len;
            for (int k = 0; equal && k < source.len; k++) {
                char ch = source.ptr[k];
                if (!member->explicit_name && k == 0 && ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
                equal = ch == member->source_name.ptr[k];
            }
            matches += equal;
        }
        if (matches != 1) return false;
    }
    return true;
}

type type_asset_reference_value(const decl *reference)
{
    const decl *model = reference->asset_ref_of;
    return (type){model->skin_kind == SKIN_MESH ? TY_STRUCT : TY_MESH, (decl *)model};
}

bool type_asset_reference_accepts(const decl *reference, const type asset)
{
    return type_assignable(type_asset_reference_value(reference), asset);
}

bool type_is_entity(const type t)
{
    return t.kind == TY_ENTITY || t.kind == TY_LOCAL_ENTITY;
}

type type_inside(const type outer, const type inner)
{
    type t = inner;
    if (!t.of) t.of = outer.of;
    return t;
}

bool type_assignable(const type to, const type from)
{
    if (to.kind == TY_ERROR || from.kind == TY_ERROR) return true;
    // An Entity<Enemy> takes an Entity<Enemy>, and a list of them a list of them. A plain Entity takes either.
    if (to.of && to.of != from.of && to.kind == from.kind && to.decl == from.decl) return false;
    if (to.kind == from.kind && to.decl == from.decl) return true;
    if (to.kind == TY_STRUCT && from.kind == TY_STRUCT && to.decl->task_handle && from.decl->task_handle
        && to.decl->task_value.kind == from.decl->task_value.kind && to.decl->task_value.decl == from.decl->task_value.decl) {
        const int to_side = to.decl->task_origin ? to.decl->task_origin->task_side : to.decl->task_local ? TASK_LOCAL : TASK_MATCH;
        const int from_side = from.decl->task_origin ? from.decl->task_origin->task_side : from.decl->task_local ? TASK_LOCAL : TASK_MATCH;
        return to_side == TASK_EITHER || from_side == TASK_EITHER || to_side == from_side;
    }
    // An Asset<Mesh<V>> is a Mesh<V>: the same identity, with no geometry of its own
    if (to.kind == TY_STRUCT && from.kind == TY_STRUCT && to.decl->asset_ref_geometry && from.decl->asset_ref_of
        && !from.decl->asset_ref_geometry && from.decl->asset_ref_of == to.decl->asset_ref_of) return true;
    if (to.kind == TY_COMPONENT && from.kind == TY_COMPONENT
        && (to.decl->placement_of ? to.decl->placement_of : to.decl)
            == (from.decl->placement_of ? from.decl->placement_of : from.decl)) return true;
    if (to.kind == TY_STRUCT && from.kind == TY_STRUCT && to.decl->skin_kind == SKIN_ANIMATIONS
        && from.decl->skin_kind == SKIN_ANIMATIONS) {
        // An annotation erases static names; dynamic values cannot gain an
        // inferred catalog's compile-time guarantees.
        return (!to.decl->skin_metadata_status && !to.decl->skin_inferred && !to.decl->skin_catalog.count)
            || skin_catalog_guarantees(to.decl, from.decl);
    }
    if (to.kind == TY_STRUCT && from.kind == TY_STRUCT && to.decl->skin_kind == SKIN_SKELETON
        && from.decl->skin_kind == SKIN_SKELETON) {
        const decl *wanted = to.decl->skin_bones;
        return (!wanted->skin_metadata_status && !wanted->skin_inferred && !wanted->skin_catalog.count)
            || skin_catalog_guarantees(wanted, from.decl->skin_bones);
    }
    if (to.kind == TY_STRUCT && from.kind == TY_STRUCT && to.decl->skin_kind == SKIN_MESH
        && from.decl->skin_kind == SKIN_MESH) {
        if (to.decl->skin_vertex.decl != from.decl->skin_vertex.decl) return false;
        if (to.decl->skin_inferred)
            return skin_catalog_guarantees(to.decl->skin_animations, from.decl->skin_animations)
                && skin_catalog_guarantees(to.decl->skin_skeleton->skin_bones, from.decl->skin_skeleton->skin_bones);
        if (!to.decl->skin_contract || to.decl->skin_contract == from.decl->skin_contract) return true;
        return from.decl->skin_inferred
            && skin_catalog_guarantees(to.decl->skin_animations, from.decl->skin_animations)
            && skin_catalog_guarantees(to.decl->skin_skeleton->skin_bones, from.decl->skin_skeleton->skin_bones);
    }
    // A field declared T?, kept as a struct of the value and whether there is one: what a T? takes
    if (to.kind == TY_STRUCT && to.decl->optional_of) return type_assignable((type){TY_OPTIONAL, to.decl->optional_of, to.of}, from);
    // A value goes where a T? goes: int? best = 5.
    if (to.kind == TY_OPTIONAL && from.kind != TY_OPTIONAL && from.kind != TY_FAILABLE) {
        return type_assignable(type_inside(to, to.decl->fields.items[0].type), from);
    }
    if (from.kind == TY_BYTE && (to.kind == TY_INT || to.kind == TY_LONG || to.kind == TY_FLOAT)) return true;
    // A char goes where an int does, as its code point; an int becomes a char only with char(n)
    if (from.kind == TY_CHAR && (to.kind == TY_INT || to.kind == TY_LONG || to.kind == TY_FLOAT)) return true;
    if (type_is_double_based(to)) {
        if (matrix_dim(to)) return matrix_dim(to) == matrix_dim(from) && !type_is_double_based(from);
        return (type_dim(to) == type_dim(from) && (type_is_int_based(from) || type_is_float_based(from)))
            || (to.kind == TY_DOUBLE && (from.kind == TY_CHAR || from.kind == TY_LONG));
    }
    if (to.kind == TY_LONG) return from.kind == TY_INT; // An int fits a long; floats convert explicitly, both ways
    return type_is_float_based(to) && type_is_int_based(from) && type_dim(to) == type_dim(from);
}

const char *type_suffix(const type t)
{
    for (size_t i = 0; i < BUILTIN_COUNT; i++) {
        if (builtins[i].kind == t.kind) return builtins[i].suffix;
    }
    return "?";
}

int array_length_at(const type element, const char *name)
{
    int own = 0;
    for (type a = element; a.kind == TY_ARRAY; a = a.decl->fields.items[0].type) own += snprintf(NULL, 0, "[%d]", a.decl->array_length);
    const int size = (int)strlen(name);
    return size > own ? size - own : 0;
}

// A type's name, in one of a few buffers its callers read before four more are asked for; one too long for them, as a
// long namespace makes a map's, stays for good
static const char *written(const char *format, ...) __attribute__((format(printf, 1, 2)));
static const char *written(const char *format, ...)
{
    static char buf[4][128];
    static int next;
    char *b = buf[next++ % 4];
    va_list args;
    va_start(args, format);
    const int n = vsnprintf(b, sizeof buf[0], format, args);
    va_end(args);
    if (n < (int)sizeof buf[0]) return b;
    char *whole = arena_alloc((size_t)n + 1);
    va_start(args, format);
    vsnprintf(whole, (size_t)n + 1, format, args);
    va_end(args);
    return whole;
}

const char *type_name(const type t)
{
    if (t.kind == TY_STRUCT && t.decl->callable_display) return t.decl->callable_display;
    if (t.kind == TY_LIST && t.decl->array_length == 1) return written("%s?", type_name(t.decl->fields.items[0].type)); // (plain_one)
    if (t.of) { // Entity<Enemy>, and what holds them: List<Entity<Enemy>>, Entity<Enemy>?, Entity<Enemy>[4], Map<int, Entity<Enemy>>
        const str of = t.of->qualified.len > 0 ? t.of->qualified : t.of->name;
        const type plain = {t.kind, t.decl, NULL};
        if (type_is_entity(t) || (t.kind == TY_ENUM && t.decl->prefab_value)) { // ...and Prefab<Enemy>
            return written("%s<" STR_FMT ">", type_name(plain), STR_ARG(of));
        }
        const bool optional = t.kind == TY_OPTIONAL || (t.kind == TY_STRUCT && t.decl->optional_of);
        if (optional || t.kind == TY_LIST || t.kind == TY_ARRAY || (t.kind == TY_MAP && !t.decl->is_set)) {
            const decl *holder = t.kind == TY_STRUCT ? t.decl->optional_of : t.decl;
            const type held = type_inside(t, holder->fields.items[t.kind == TY_MAP ? 1 : 0].type);
            const char *inside = type_name(held);
            if (optional) return written("%s?", inside);
            if (t.kind == TY_LIST) return written("List<%s>", inside);
            if (t.kind == TY_ARRAY) {
                const int at = array_length_at(held, inside);
                return written("%.*s[%d]%s", at, inside, t.decl->array_length, inside + at);
            }
            return written("Map<%s, %s>", type_name(t.decl->fields.items[0].type), inside);
        }
        return type_name(plain);
    }
    switch (t.kind) {
    case TY_ERROR: return "<error>";
    case TY_VOID: return "nothing";
    case TY_STRING: return "string";
    case TY_ACTION: return "Action";
    case TY_WORLD: return "World";
    case TY_QUERY: return "entity query";
    case TY_COMPONENT:
    case TY_SINGLETON:
    case TY_INPUT:
    case TY_RECORD:
    case TY_STRUCT:
    case TY_EVENT:
    case TY_ENUM:
    case TY_LIST:
    case TY_MAP:
    case TY_SET:
    case TY_GRID:
    case TY_ARRAY:
    case TY_MESH:
    case TY_OPTIONAL:
    case TY_FAILABLE: {
        const str name = t.decl->qualified.len > 0 ? t.decl->qualified : t.decl->name;
        return written(STR_FMT, STR_ARG(name));
    }
    default:
        for (size_t i = 0; i < BUILTIN_COUNT; i++) {
            if (builtins[i].kind == t.kind) return builtins[i].name;
        }
        return "?";
    }
}

const char *type_c_name(const type t)
{
    if (t.kind == TY_STRING) return "purr_str";
    if (t.kind == TY_LIST) return "purr_list";
    if (t.kind == TY_MAP || t.kind == TY_SET) return "purr_map";
    if (t.kind == TY_GRID) return "purr_grid";
    if (t.kind == TY_MESH) return "purr_mesh_lists";
    for (size_t i = 0; i < BUILTIN_COUNT; i++) {
        if (builtins[i].kind == t.kind) return builtins[i].c_name;
    }
    return "void";
}

bool always_object(const decl *d) { return d->is_object && !d->kind_field; }

static bool filled_makes_in(const type t, type_walk *been)
{
    if (!t.decl) return false;
    if (t.kind == TY_ARRAY) return filled_makes_in(t.decl->fields.items[0].type, been);
    if (t.kind != TY_STRUCT && t.kind != TY_COMPONENT && t.kind != TY_EVENT && t.kind != TY_SINGLETON) return false;
    if (always_object(t.decl)) return true;
    if (t.decl->is_shared || t.decl->optional_of) return false;
    if (!type_walk_new(been, t.decl)) return false;
    for (int i = 0; i < t.decl->fields.count; i++) if (filled_makes_in(t.decl->fields.items[i].type, been)) return true;
    return false;
}

bool filled_makes(const type t)
{
    type_walk been = {0};
    return filled_makes_in(t, &been);
}

static bool default_makes_in(type t, type_walk *been);

static bool value_makes_in(const expr *e, type_walk *been)
{
    if (!e) return false;
    if (e->bind == BIND_CONST && e->constant) return !e->constant->kept_as && value_makes_in(e->constant->value, been); // (Else it's the match's own one)
    if (e->kind == E_LITERAL && ((e->type.kind == TY_STRUCT && e->type.decl->is_shared) || (!e->of_value && default_makes_in(e->type, been)))) return true;
    if (e->kind == E_DEFAULT && default_makes_in(e->type, been)) return true;
    if (e->kind == E_LIST && e->sized && default_makes_in(e->type.decl->fields.items[0].type, been)) return true;
    if (e->method && mask_any(e->method->shared_allocs)) return true;
    if (value_makes_in(e->object, been) || value_makes_in(e->lhs, been) || value_makes_in(e->rhs, been) || value_makes_in(e->cond, been)) return true;
    for (int i = 0; i < e->args.count; i++) if (value_makes_in(e->args.items[i], been)) return true;
    for (int i = 0; i < e->inits.count; i++) if (value_makes_in(e->inits.items[i].value, been)) return true;
    return false;
}

static bool default_makes_in(const type t, type_walk *been)
{
    if (t.kind == TY_ARRAY) return filled_makes(t);
    if (!t.decl || (t.kind != TY_STRUCT && t.kind != TY_COMPONENT && t.kind != TY_EVENT && t.kind != TY_SINGLETON)) return false;
    if (always_object(t.decl)) return true;
    if (t.decl->is_shared || t.decl->optional_of) return false;
    if (!type_walk_new(been, t.decl)) return false;
    for (int i = 0; i < t.decl->fields.count; i++) {
        const field *f = &t.decl->fields.items[i];
        const bool said = f->default_value && f->default_value->kind != E_DEFAULT;
        if (said ? value_makes_in(f->default_value, been) : default_makes_in(f->type, been)) return true;
    }
    return false;
}

bool default_makes(const type t)
{
    type_walk been = {0};
    return default_makes_in(t, &been);
}

bool value_makes(const expr *e)
{
    type_walk been = {0};
    return value_makes_in(e, &been);
}
