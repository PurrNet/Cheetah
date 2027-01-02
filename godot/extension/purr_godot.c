// Godot's side of purr/embed.h: a GDExtension in plain C on Godot's C interface (godot/gdextension_interface.h,
// Godot's, MIT), with no godot-cpp. It registers one class, PurrSimulation (an Object), whose methods load the embed
// purr built for the project (purr_embed beside the game's libraries, in the project's .godot/purr), start it, run
// a frame, hand it what Godot's input said, and give back the status, the view packet, the schema and what the game
// logged. The addon's GDScript (addons/purr) drives it once a frame and shows what it gives.
//
// Nothing here calls into GDScript, and Godot is never called from the embed's threads: the embed is polled.
// Every failure is a false return and a sentence in last_error(): what went wrong and what to do about it.

#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <godot/gdextension_interface.h> // Godot's, as a system header: its warnings are Godot's to mend
#include "purr/embed.h"
#include "purr/embed_load.h"
#include "purr/native.h"
#include "purr/embed_shown.h"
#include "purr/embed_view.h"
#if PURR_GODOT_GETS
#include "get_purr.h"
#endif
#ifdef _WIN32
#include "program.h"
#endif

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define PURR_GODOT_IOS 0
#define PURR_GODOT_EXPORT __declspec(dllexport)
#else
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#if defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
#define PURR_GODOT_IOS 1
#else
#include <dlfcn.h>
#define PURR_GODOT_IOS 0
#endif
#define PURR_GODOT_EXPORT __attribute__((visibility("default")))
#endif

// ---------------------------------------------------------------------------
// Godot's interface, as this file uses it

// Godot's values, laid out as its 64-bit builds with 32-bit floats lay them out (extension_api.json's
// builtin_class_sizes, float_64): a Variant is 24 bytes, a String, StringName, Dictionary or Array one pointer, and a
// Packed*Array two.
typedef struct gd_variant {
    _Alignas(8) uint8_t bytes[24];
} gd_variant;
typedef struct gd_ref {
    void *p;
} gd_ref; // String, StringName, Dictionary, Array
typedef struct gd_packed {
    void *p[2];
} gd_packed; // PackedByteArray, PackedStringArray, PackedInt32Array, PackedInt64Array, PackedFloat32Array
typedef struct gd_vec2 { float x, y; } gd_vec2;
typedef struct gd_vec2i { int32_t x, y; } gd_vec2i;
typedef struct gd_vec3 { float x, y, z; } gd_vec3;
typedef struct gd_vec3i { int32_t x, y, z; } gd_vec3i;
typedef struct gd_vec4 { float x, y, z, w; } gd_vec4;
typedef struct gd_vec4i { int32_t x, y, z, w; } gd_vec4i;
typedef struct gd_quat { float x, y, z, w; } gd_quat;
typedef struct gd_color { float r, g, b, a; } gd_color;

_Static_assert(sizeof(gd_variant) == 24 && sizeof(gd_ref) == 8 && sizeof(gd_packed) == 16,
               "Godot's values as its 64-bit builds lay them out");
_Static_assert(sizeof(gd_vec2) == sizeof(purr_float2) && sizeof(purr_float2) == 8, "float2 layout");
_Static_assert(sizeof(gd_vec3) == sizeof(purr_float3) && sizeof(purr_float3) == 12, "float3 layout");
_Static_assert(sizeof(gd_vec4) == sizeof(purr_float4) && sizeof(purr_float4) == 16, "float4 layout");
_Static_assert(sizeof(gd_quat) == sizeof(purr_quaternion) && sizeof(purr_quaternion) == 16, "quaternion layout");
_Static_assert(sizeof(gd_color) == sizeof(purr_color) && sizeof(purr_color) == 16, "color layout");
_Static_assert(sizeof(bool) == 1, "bool layout");

// The builtin methods called by their hashes (extension_api.json of Godot 4.4 on: the hashes are kept across versions)
#define HASH_SIZE 3173160232
#define HASH_RESIZE 848867239

static struct {
    GDExtensionClassLibraryPtr library;
    GDExtensionInterfaceVariantNewNil variant_new_nil;
    GDExtensionInterfaceVariantNewCopy variant_new_copy;
    GDExtensionInterfaceVariantDestroy variant_destroy;
    GDExtensionInterfaceVariantGetType variant_get_type;
    GDExtensionVariantGetInternalPtrFunc internal_ints, internal_floats;
    GDExtensionInterfaceVariantCall variant_call;
    GDExtensionInterfacePrintError print_error;
    GDExtensionInterfaceVariantGetKeyed variant_get_keyed;
    GDExtensionInterfaceStringNewWithUtf8CharsAndLen2 string_new;
    GDExtensionInterfaceStringToUtf8Chars string_to_utf8;
    GDExtensionInterfaceStringNameNewWithUtf8Chars string_name_new;
    GDExtensionInterfacePackedByteArrayOperatorIndex bytes_at;
    GDExtensionInterfacePackedByteArrayOperatorIndexConst bytes_at_const;
    GDExtensionInterfacePackedInt32ArrayOperatorIndex int32s_at;
    GDExtensionInterfacePackedInt32ArrayOperatorIndexConst int32s_at_const;
    GDExtensionInterfacePackedInt64ArrayOperatorIndex int64s_at;
    GDExtensionInterfacePackedInt64ArrayOperatorIndexConst int64s_at_const;
    GDExtensionInterfacePackedFloat32ArrayOperatorIndex floats_at;
    GDExtensionInterfacePackedFloat32ArrayOperatorIndexConst floats_at_const;
    GDExtensionInterfacePackedFloat64ArrayOperatorIndex float64s_at;
    GDExtensionInterfacePackedFloat64ArrayOperatorIndexConst float64s_at_const;
    GDExtensionInterfacePackedVector2ArrayOperatorIndex vec2s_at;
    GDExtensionInterfacePackedVector3ArrayOperatorIndex vec3s_at;
    GDExtensionInterfacePackedVector2ArrayOperatorIndexConst vec2s_at_const;
    GDExtensionInterfacePackedVector3ArrayOperatorIndexConst vec3s_at_const;
    GDExtensionInterfacePackedVector4ArrayOperatorIndex vec4s_at;
    GDExtensionInterfacePackedVector4ArrayOperatorIndexConst vec4s_at_const;
    GDExtensionInterfacePackedColorArrayOperatorIndex colors_at;
    GDExtensionInterfacePackedColorArrayOperatorIndexConst colors_at_const;
    GDExtensionInterfacePackedStringArrayOperatorIndexConst strings_at;
    GDExtensionInterfaceDictionaryOperatorIndex dictionary_at;
    GDExtensionInterfaceDictionaryOperatorIndexConst dictionary_at_const;
    GDExtensionInterfaceArrayOperatorIndex array_at;
    GDExtensionInterfaceArraySetTyped array_set_typed;
    GDExtensionInterfaceArrayOperatorIndexConst array_at_const;
    GDExtensionInterfaceClassdbConstructObject2 construct_object;
    GDExtensionInterfaceObjectSetInstance set_instance;
    // Nodes placed and written from here (_show_here)
    GDExtensionInterfaceObjectMethodBindPtrcall ptrcall;
    GDExtensionInterfaceObjectGetInstanceFromId object_of;
    GDExtensionInterfaceGlobalGetSingleton singleton;
    GDExtensionInterfaceClassdbGetMethodBind method_bind;
    GDExtensionPtrConstructor new_transform2;
    GDExtensionMethodBindPtr object_set, node_parent, node3_global, node3_set_global, node3_set_local, node2_global,
        node2_set_global, node2_set_local, node2_scale, bone_count, bone_position, bone_rotation, bone_scale;
    // Signals emitted from here (_next_events)
    GDExtensionInterfaceObjectMethodBindCall bind_call;
    GDExtensionMethodBindPtr emit_signal, has_signal, has_user_signal, has_meta, get_meta;
    // The scene tree's order (_found)
    GDExtensionInterfaceVariantGetObjectInstanceId object_id_of;
    GDExtensionMethodBindPtr node_index, node_child_count, object_get, get_script;
    GDExtensionInterfaceClassdbRegisterExtensionClass4 register_class;   // Godot 4.5 and 4.6...
    GDExtensionInterfaceClassdbRegisterExtensionClass6 register_class6;  // ...and 4.7 on, where 4's is kept for old ones
    GDExtensionInterfaceClassdbRegisterExtensionClassMethod register_method;
    GDExtensionInterfaceClassdbUnregisterExtensionClass unregister_class;
    GDExtensionVariantFromTypeConstructorFunc from_type[GDEXTENSION_VARIANT_TYPE_VARIANT_MAX];
    GDExtensionTypeFromVariantConstructorFunc to_type[GDEXTENSION_VARIANT_TYPE_VARIANT_MAX];
    GDExtensionPtrDestructor destroy[GDEXTENSION_VARIANT_TYPE_VARIANT_MAX];
    GDExtensionPtrConstructor new_float64s, new_vec2s, new_vec3s, new_vec4s, new_colors;
    GDExtensionPtrBuiltInMethod float64s_resize, vec2s_resize, vec3s_resize, vec4s_resize, colors_resize;
    GDExtensionPtrConstructor new_bytes, new_int32s, new_int64s, new_floats, new_dictionary, new_array, new_string;
    GDExtensionPtrBuiltInMethod bytes_size, bytes_resize, int32s_size, int32s_resize, int64s_size, int64s_resize,
        floats_size, floats_resize, float64s_size, vec2s_size, vec3s_size, vec4s_size, colors_size,
        strings_size, array_size, array_resize, array_assign, array_is_read_only;
} gd;

// Names kept for as long as the class is registered
static gd_ref class_name, parent_name, empty_name;
static gd_ref empty_string;

static gd_ref string_name(const char *text)
{
    gd_ref name;
    gd.string_name_new(&name, text);
    return name;
}

static void make_string(void *out, const char *text, const size_t size)
{
    gd.string_new(out, text, (GDExtensionInt)size);
}

// A String's text as UTF-8 with its NUL, malloc'd
static char *string_text(const gd_ref *s)
{
    const GDExtensionInt size = gd.string_to_utf8(s, NULL, 0);
    char *text = malloc((size_t)size + 1u);
    if (!text) return NULL;
    gd.string_to_utf8(s, text, size);
    text[size] = '\0';
    return text;
}

// ---------------------------------------------------------------------------
// Variants: what a method's arguments arrive as and its result leaves as

static int64_t variant_int(const void *v)
{
    int64_t value = 0;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_INT](&value, (GDExtensionVariantPtr)v);
    return value;
}

static double variant_float(const void *v)
{
    if (gd.variant_get_type(v) == GDEXTENSION_VARIANT_TYPE_INT) return (double)variant_int(v);
    double value = 0;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_FLOAT](&value, (GDExtensionVariantPtr)v);
    return value;
}

static bool variant_bool(const void *v)
{
    GDExtensionBool value = 0;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_BOOL](&value, (GDExtensionVariantPtr)v);
    return value != 0;
}

// Whether a String is `text`
static bool text_is(const void *v, const char *text, const size_t size)
{
    char held[128];
    gd_ref s;
    if (size >= sizeof held) return false;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_STRING](&s, (GDExtensionVariantPtr)v);
    const GDExtensionInt length = gd.string_to_utf8(&s, held, sizeof held);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_STRING](&s);
    return length == (GDExtensionInt)size && memcmp(held, text, size) == 0;
}

static char *variant_text(const void *v)
{
    gd_ref s;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_STRING](&s, (GDExtensionVariantPtr)v);
    char *text = string_text(&s);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_STRING](&s);
    return text;
}

static int64_t packed_size(GDExtensionPtrBuiltInMethod size_of, const gd_packed *array)
{
    int64_t size = 0;
    size_of((GDExtensionTypePtr)array, NULL, &size, 0);
    return size;
}

static void set_int(void *out, const int64_t value)
{
    int64_t v = value;
    gd.from_type[GDEXTENSION_VARIANT_TYPE_INT](out, &v);
}

static void set_float(void *out, const double value)
{
    double v = value;
    gd.from_type[GDEXTENSION_VARIANT_TYPE_FLOAT](out, &v);
}

static void set_bool(void *out, const bool value)
{
    GDExtensionBool v = value;
    gd.from_type[GDEXTENSION_VARIANT_TYPE_BOOL](out, &v);
}

static void set_text(void *out, const char *text, const size_t size)
{
    gd_ref s;
    make_string(&s, text, size);
    gd.from_type[GDEXTENSION_VARIANT_TYPE_STRING](out, &s);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_STRING](&s);
}

static void set_bytes(void *out, const uint8_t *bytes, const uint32_t size)
{
    gd_packed array;
    gd.new_bytes(&array, NULL);
    if (size > 0) {
        int64_t n = size;
        const GDExtensionConstTypePtr args[] = {&n};
        int64_t said = 0;
        gd.bytes_resize(&array, args, &said, 1);
        memcpy(gd.bytes_at(&array, 0), bytes, size);
    }
    gd.from_type[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](out, &array);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](&array);
}

static void set_int32s(void *out, const int32_t *values, const uint32_t count)
{
    gd_packed array;
    gd.new_int32s(&array, NULL);
    if (count > 0) {
        int64_t n = count;
        const GDExtensionConstTypePtr args[] = {&n};
        int64_t said = 0;
        gd.int32s_resize(&array, args, &said, 1);
        memcpy(gd.int32s_at(&array, 0), values, (size_t)count * sizeof *values);
    }
    gd.from_type[GDEXTENSION_VARIANT_TYPE_PACKED_INT32_ARRAY](out, &array);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_INT32_ARRAY](&array);
}

static void set_int64s(void *out, const int64_t *values, const uint32_t count)
{
    gd_packed array;
    gd.new_int64s(&array, NULL);
    if (count > 0) {
        int64_t n = count;
        const GDExtensionConstTypePtr args[] = {&n};
        int64_t said = 0;
        gd.int64s_resize(&array, args, &said, 1);
        memcpy(gd.int64s_at(&array, 0), values, (size_t)count * sizeof *values);
    }
    gd.from_type[GDEXTENSION_VARIANT_TYPE_PACKED_INT64_ARRAY](out, &array);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_INT64_ARRAY](&array);
}

static void set_floats(void *out, const float *values, const uint32_t count)
{
    gd_packed array;
    gd.new_floats(&array, NULL);
    if (count > 0) {
        int64_t n = count;
        const GDExtensionConstTypePtr args[] = {&n};
        int64_t said = 0;
        gd.floats_resize(&array, args, &said, 1);
        memcpy(gd.floats_at(&array, 0), values, (size_t)count * sizeof *values);
    }
    gd.from_type[GDEXTENSION_VARIANT_TYPE_PACKED_FLOAT32_ARRAY](out, &array);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_FLOAT32_ARRAY](&array);
}

static void set_string_name(void *out, const char *text)
{
    gd_ref name = string_name(text);
    gd.from_type[GDEXTENSION_VARIANT_TYPE_STRING_NAME](out, &name);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_STRING_NAME](&name);
}

static void array_resize_to(gd_ref *arr, const int64_t count)
{
    int64_t n = count;
    const GDExtensionConstTypePtr args[] = {&n};
    int64_t said = 0;
    gd.array_resize(arr, args, &said, 1);
}

static int64_t array_size_of(const gd_ref *arr)
{
    int64_t size = 0;
    gd.array_size((GDExtensionTypePtr)arr, NULL, &size, 0);
    return size;
}

static void array_put(gd_ref *arr, const int64_t index, gd_variant *value)
{
    GDExtensionVariantPtr slot = gd.array_at(arr, index);
    gd.variant_destroy(slot);
    memcpy(slot, value, sizeof *value);
}

// `value` (a Variant, moved in: the caller no longer owns it) as `dictionary[key]`
static void dictionary_put(gd_ref *dictionary, const char *key, gd_variant *value)
{
    gd_variant k;
    set_text(&k, key, strlen(key));
    GDExtensionVariantPtr slot = gd.dictionary_at(dictionary, &k);
    gd.variant_destroy(slot);
    memcpy(slot, value, sizeof *value);
    gd.variant_destroy(&k);
}

// `value` as `dictionary[key]` where both `key` and `value` are moved Variants.
static void dictionary_put_variant(gd_ref *dictionary, gd_variant *key, gd_variant *value)
{
    GDExtensionVariantPtr slot = gd.dictionary_at(dictionary, key);
    gd.variant_destroy(slot);
    memcpy(slot, value, sizeof *value);
    gd.variant_destroy(key);
}

static void put_int(gd_ref *d, const char *key, const int64_t value)
{
    gd_variant v;
    set_int(&v, value);
    dictionary_put(d, key, &v);
}

static void put_float(gd_ref *d, const char *key, const float value)
{
    gd_variant v;
    set_float(&v, value);
    dictionary_put(d, key, &v);
}

static void put_bool(gd_ref *d, const char *key, const bool value)
{
    gd_variant v;
    set_bool(&v, value);
    dictionary_put(d, key, &v);
}

static void put_text(gd_ref *d, const char *key, const char *text, const size_t capacity)
{
    size_t n = 0;
    while (n < capacity && text[n]) n++;
    gd_variant v;
    set_text(&v, text, n);
    dictionary_put(d, key, &v);
}

// ---------------------------------------------------------------------------
// The embed: one per process, loaded by purr/embed_load.h

static struct {
    bool loaded;        // For the process's life: its threads and statics are the process's
    char *loaded_from;  // ...the folder it was built in
    purr_embed_api api;
    bool running;       // A PurrSimulation has the embed: it's one per process
    // An exported game's (purr_embed_load_shipped), and its pack, for the process's life. NULL in the editor's, whose
    // embed loads each new build itself
    const purr_host_game *game;
    const uint8_t *pack;
    size_t pack_size;
} process;

// A field the extension writes into a GDScript variable itself
typedef struct own_field {
    void *name;     // Its StringName, NULL for one the runner writes
    uint32_t plain; // What a list's elements are (plain_of), NOT_PLAIN for a field that is no list
} own_field;

typedef struct i32_vec {
    int32_t *data;
    uint32_t count;
    uint32_t cap;
} i32_vec;

typedef struct f32_vec {
    float *data;
    uint32_t count;
    uint32_t cap;
} f32_vec;

// A slot's node as the runner bound it: what the extension places and whose GDScript it writes (_bind_node, _bind_script)
typedef struct shown_component {
    uint64_t id;   // Its node, 0 where that is C#'s
    uint32_t name; // Its class, by class_number
} shown_component;

typedef struct shown_node {
    uint64_t id;     // Godot's instance id, 0 for none: the game can free a node at any time
    uint64_t parent; // How it is placed (NODE_*): under this instance, or as this slot's child
    uint64_t script; // The node whose GDScript has its fields, 0 for the runner's to write
    shown_component *components;
    uint32_t component_count;
    float scale[3]; // A body's, which its row doesn't have
    int32_t order;
    int32_t pose;   // In poses[], -1 for none
    uint8_t space, how;
} shown_node;

typedef struct shown_pose {
    union { float three[12], two[6]; } place;
    int32_t slot, order;
    bool in_world;
} shown_pose;

enum { MOVED_BODY3, MOVED_BODY2, MOVED_TRANSFORM };
typedef struct moved_row {
    const uint8_t *value; // In the shared layer's packet, until the next view_step
    int32_t slot;
    uint8_t kind;
} moved_row;

typedef struct changed_row {
    const uint8_t *value, *before; // As the shared layer says a row (purr_shown_values): `before` NULL where all of it is new
    uint32_t stride;
    uint32_t type, owner; // The component's type or its local companion's, and the component's
    uint32_t first;       // Its first field's place in _field_names
    int32_t slot;
} changed_row;

// An event heard this frame, and the slot of the entity it is sent to (-1 for none)
typedef struct held_event {
    purr_view_event event; // Its bytes are in the raw packet
    int32_t slot;
} held_event;

// Who hears an event of a type, by the schema's type (_next_events)
enum { EVENT_UNREAD, EVENT_RUNNER, EVENT_SIGNAL, EVENT_CSHARP, EVENT_CHANGED };
typedef struct event_kind {
    gd_ref signal;     // EVENT_SIGNAL: its name. EVENT_CHANGED and EVENT_CSHARP: the event's own
    const char *field; // EVENT_CHANGED: the name in the schema's text, up to its `>`, of the field that changed...
    uint32_t field_length, owner; // ...and whose it is, by class_number
    uint32_t was, now; // EVENT_CHANGED: which of its fields the two values are
    uint8_t how;
    bool told;         // Its fields were told to C#
} event_kind;

// What names an entity's node: GodotScene, GodotSource or Godot.ScenePart, the last of them that it has
enum { SHOWN_SCENE, SHOWN_SOURCE, SHOWN_PART, SHOWN_COUNT };

// A controller's bones as GDScript has them: one Array of names, given with every pose of the controller's
typedef struct controller_bones {
    uint32_t controller;
    gd_variant names;
} controller_bones;

typedef struct purr_simulation {
    GDExtensionObjectPtr object;
    purr_embed *embed;
    int32_t menu_level; // 0 outside a menu build
    purr_native_fn native_call;
    bool standalone;
    void *native_library;
    char **argv; // Borrowed by the embed until destroy, including on a restart or checkpoint load.
    purr_embed_input input;
    purr_embed_session_event told; // What became of the session that session_next() gives next, while has_told
    bool has_told;
    char *error; // What last went wrong, as last_error() says it
    char lost[PURR_EMBED_CHECKPOINT_LOST]; // What the checkpoint loaded last had and this build couldn't take
#if PURR_GODOT_GETS
    purr_get *get; // The addon's own purr, in the one of these the editor's PurrToolchain has
#endif
#ifdef _WIN32
    purr_program program; // ...and one the addon started, in one of these of its own (purr_program.gd)
#endif

    // Shared C view-packet schema, frame differ, and command encoder (purr/embed_view.h)
    purr_view_schema *schema;
    uint64_t schema_hash;
    purr_shown *showing; // Which entities have a node to show, each by a slot, and what of them changed
    purr_shown_changes now; // ...the last time it was asked
    purr_step *page;     // What a page's program says instead (_page_step), for godot/tests
    bool follows;        // ...by the schema and the watched names there are now
    uint8_t shown_by[SHOWN_COUNT]; // ...and by which of the three components, in the order they're followed
    purr_view_command_builder cmd_builder;

    // Cached well-known type IDs and field offsets for the current schema (UINT32_MAX = absent)
    uint32_t t_godot_source, f_source_node;
    uint32_t t_godot_scene, f_scene_id;
    uint32_t t_godot_part, f_part_root, f_part_node;
    uint32_t t_transform, f_tr_pos, f_tr_rot, f_tr_scale;
    uint32_t t_owner, f_owner_player;
    uint32_t t_box3d_body, f_b3_pos, f_b3_rot;
    uint32_t t_box2d_body, f_b2_pos, f_b2_angle;
    uint32_t t_wheel_local, f_wheel_pos, f_wheel_rot; // GodotWheel's: a VehicleWheel3D's place on its body
    uint32_t t_kept, f_kept_center, f_kept_axis, f_kept_size, f_kept_moved; // Animator.Kept's: a node's place on its bone
    uint32_t t_animated_local;
    const purr_view_field *f_anim_pose;
    const purr_view_field *f_anim_bones;
    const purr_view_field *f_anim_hash, *f_anim_clips; // What its clips are found by, where the match tells them
    const purr_view_field *f_anim_controller; // Which controller the pose and the names are of
    controller_bones *anim_bones;             // The bones' names of each controller met under this schema
    uint32_t anim_bones_count, anim_bones_cap;

    // Watched script-component names (preserved across hot reload) and resolved type IDs
    char **watched_names;
    uint32_t watched_name_count;
    char **removed_names; // The components it's said of when an entity has none any more (_watch_removed)
    uint32_t removed_name_count;
    uint32_t *watched_types;
    uint32_t watched_count;
    uint32_t *watched_singletons;
    uint32_t watched_singleton_count;

    // Reusable per-frame scratch buffers (zero heap allocations in steady state)
    i32_vec v_gone;
    bool pack_fields;
    i32_vec field_words, event_words;
    i32_vec v_b3_s, v_b2_s, v_tr_s, v_wheel_s, v_kept_s, v_own, v_parents, v_has, v_lost, v_clips;
    f32_vec v_b3_v, v_b2_v, v_tr_v, v_wheel_v, v_kept_v;

    // Nodes placed and written here (_show_here): each slot's, and this frame's rows until their turn
    bool show_here;
    shown_node *nodes;
    uint32_t nodes_cap;
    shown_pose *poses;
    uint32_t pose_count, pose_cap;
    bool poses_sorted;
    moved_row *moved;
    uint32_t moved_count, moved_cap;
    uint32_t moved_stride[3];
    changed_row *changed;
    uint32_t changed_count, changed_cap;
    own_field *own_fields; // By _field_names' place
    uint32_t own_field_count;
    bool own_fields_new; // Told since the rows were kept, whose places are the last table's
    char **class_names;
    uint32_t class_count;
    held_event *held;
    uint32_t held_count, held_cap, held_next;
    event_kind *event_kinds;
    uint32_t event_kind_count;
    gd_ref events_left; // What was held as the packet or its schema was replaced, an Array as view_step's [18]
    uint32_t busy;      // Calls into the game's scripts under way, which may free this
    bool orphaned;      // ...and did: freed once they return

    purr_view_packet raw_pkt; // The frame's packet as the embed has it, whose bytes `raw_current` says are still those
    bool raw_current;
    purr_view_packet asked_pkt; // The one `asked` is of (asked_packet)
    purr_view_index asked;
    uint64_t frames_shown;
} purr_simulation;

// strdup, which Windows' C library spells otherwise
static char *copy_text(const char *text)
{
    const size_t n = strlen(text) + 1;
    char *copy = malloc(n);
    if (copy) memcpy(copy, text, n);
    return copy;
}

// The embed may write its packet again from here on
static void lose_packet(purr_simulation *self)
{
    self->raw_current = false;
    purr_view_index_open(&self->asked, NULL);
}

static void say(purr_simulation *self, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

static void say(purr_simulation *self, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    char fixed[2048];
    vsnprintf(fixed, sizeof fixed, fmt, args);
    va_end(args);
    free(self->error);
    self->error = copy_text(fixed);
}


#if PURR_GODOT_IOS
// On iOS the game and purr/embed.h's host are compiled from the exported sources and linked statically into the app
// (purr unity --ios): no dlopen.
extern const purr_host_game *purr_host_library(void);
extern uint64_t purr_host_library_shape(void);

static bool load_embed(purr_simulation *self, const char *folder)
{
    if (process.loaded) return true;
    const uint32_t abi = purr_embed_abi();
    if (abi != PURR_EMBED_ABI) {
        say(self, "Purr: the game and the Godot extension don't match (embed ABI %u and %u). Update the addon, then export "
                  "the project again.", abi, PURR_EMBED_ABI);
        return false;
    }
    process.game = purr_host_library();
    if (!process.game) {
        say(self, "Purr: the linked iOS game returned no purr_host_library. Export the project again.");
        return false;
    }
    char why[2048] = "";
    uint8_t *pack = NULL;
    if (folder[0] && !purr_embed_read_pack(folder, "Export the project again.", &pack, &process.pack_size, why, sizeof why)) {
        say(self, "Purr: %s", why);
        return false;
    }
    process.pack = pack;
    process.api = (purr_embed_api)PURR_EMBED_LINKED;
    process.loaded_from = copy_text(folder);
    process.loaded = true;
    return true;
}
#elif defined(__ANDROID__)
static gd_variant call_named(const gd_variant *on, const char *method, const GDExtensionConstVariantPtr *args,
                             int64_t count, GDExtensionCallError *error);

// `on`'s `method`, given one text
static gd_variant call_with_text(const gd_variant *on, const char *method, const char *text, GDExtensionCallError *error)
{
    gd_ref s;
    gd_variant given;
    make_string(&s, text, strlen(text));
    gd.from_type[GDEXTENSION_VARIANT_TYPE_STRING](&given, &s);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_STRING](&s);
    const GDExtensionConstVariantPtr args[] = {&given};
    const gd_variant said = call_named(on, method, args, 1, error);
    gd.variant_destroy(&given);
    return said;
}

// Has Java load lib<name>.so, as an app's own code does (System.loadLibrary). Android gives a library the app's Java VM
// only then (its JNI_OnLoad, platform/src/android.c), and dlopen, by which Godot loads an extension and this file the
// game, gives none: the game would run, with no TLS to open a room or fetch a page by (platform/src/rtc/tls.c). Godot
// keeps the VM to itself, so it's asked by its bridge to Java. False when Java couldn't be asked; a library that isn't
// there or won't load is for dlopen to say, which has the system's words for it.
static bool load_by_java(const char *name)
{
    gd_ref bridge = string_name("JavaClassWrapper");
    const GDExtensionObjectPtr object = gd.singleton(&bridge);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_STRING_NAME](&bridge);
    if (!object) return false;
    gd_variant wrapper;
    gd.from_type[GDEXTENSION_VARIANT_TYPE_OBJECT](&wrapper, (GDExtensionTypePtr)&object);
    GDExtensionCallError error;
    gd_variant system = call_with_text(&wrapper, "wrap", "java.lang.System", &error);
    bool asked = error.error == GDEXTENSION_CALL_OK && gd.object_id_of(&system) != 0;
    if (asked) {
        gd_variant said = call_with_text(&system, "loadLibrary", name, &error);
        asked = error.error == GDEXTENSION_CALL_OK;
        gd.variant_destroy(&said);
    }
    gd.variant_destroy(&system);
    gd.variant_destroy(&wrapper);
    return asked;
}

// On Android, purr unity --android builds a single combined libpurr_game.so per ABI containing purr/embed.h's host,
// the game (purr_host_library), and its embedded asset pack (purr_host_library_pack). Loaded directly by name from
// the APK's native library directory with nothing copied or written to disk.
static bool load_embed(purr_simulation *self, const char *folder)
{
    if (process.loaded) return true;
    char why[2048] = "";
    void *library = NULL;
    purr_embed_api api;
    if (!load_by_java("purr_game")) {
        say(self, "Purr: Godot's JavaClassWrapper couldn't call System.loadLibrary(\"purr_game\"), which gives the game "
                  "Android's TLS for online rooms. Export with Godot 4.5 or newer and its own Android templates.");
        return false;
    }
    if (!purr_embed_load_named("libpurr_game.so", "Export the Android project again with the Cheetah plugin enabled.", &api,
                               &library, why, sizeof why)) {
        say(self, "Purr: %s", why);
        return false;
    }
    void (*fn)(void) = purr_embed_find(library, "purr_host_library");
    const purr_host_game *(*entry)(void);
    memcpy(&entry, &fn, sizeof fn);
    const purr_host_game *game = entry ? entry() : NULL;
    if (!game) {
        say(self, "Purr: libpurr_game.so isn't a game library. Export the project again.");
        return false;
    }
    fn = purr_embed_find(library, "purr_host_library_pack");
    const uint8_t *(*pack_fn)(uint64_t *);
    memcpy(&pack_fn, &fn, sizeof fn);
    uint64_t pack_size = 0;
    process.pack = pack_fn ? pack_fn(&pack_size) : NULL;
    process.pack_size = (size_t)pack_size;
    process.game = game;
    process.api = api;
    process.loaded_from = copy_text(folder);
    process.loaded = true;
    return true;
}
#else
// Loads the embed of `folder`, once a process (Godot's game runs in a process of its own, a new one for each Play)
static bool load_embed(purr_simulation *self, const char *folder)
{
    if (process.loaded) {
        if (strcmp(process.loaded_from, folder) == 0) return true;
        say(self, "Purr: this process already runs the game in %s. Run the other game in its own process.",
            process.loaded_from);
        return false;
    }
    char why[2048] = "";
    purr_embed_api api;
    const purr_host_game *game = NULL;
    uint8_t *pack = NULL;
    size_t pack_size = 0;
    if (!purr_embed_load(folder,
                         "Press Play or use Project > Tools > Cheetah: Build, then check the Cheetah panel. For headless "
                         "builds, follow res://addons/purr/docs/testing.md (tests/build_game.gd). For an exported game, "
                         "export the project again.", &api, why, sizeof why)
        || !purr_embed_load_shipped(folder, "Export the project again.", &api, &game, why, sizeof why)
        || (game && !purr_embed_read_pack(folder, "Export the project again.", &pack, &pack_size, why, sizeof why))) {
        say(self, "Purr: %s", why);
        return false;
    }
    process.api = api;
    process.game = game;
    process.pack = pack;
    process.pack_size = pack_size;
    process.loaded_from = copy_text(folder);
    process.loaded = true;
    return true;
}
#endif

// ---------------------------------------------------------------------------
// PurrSimulation's methods. Each takes its arguments as Variants of the types it registered, checked, and writes
// its result as a Variant into `ret` (uninitialized).

typedef void (*method_fn)(purr_simulation *self, const void *const *args, void *ret);

static void free_arguments(char **argv)
{
    if (!argv) return;
    for (size_t i = 0; argv[i]; i++) free(argv[i]);
    free(argv);
}

static void m_open(purr_simulation *self, const void *const *args, void *ret)
{
    if (self->embed) {
        say(self, "Purr: this PurrSimulation is already running a game. Call close() first.");
        set_bool(ret, false);
        return;
    }
    if (process.running) {
        say(self, "Purr: another PurrSimulation is already running a game. Call close() on it, or delete every PurrRunner "
                  "but the `Purr` autoload.");
        set_bool(ret, false);
        return;
    }
    char *folder = variant_text(args[0]);
    int64_t tick_rate = variant_int(args[2]);
    char *project_key = variant_text(args[3]); // PurrLay's project, "" for none
    gd_packed strings;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_PACKED_STRING_ARRAY](&strings, (GDExtensionVariantPtr)args[1]);
    const int64_t count = packed_size(gd.strings_size, &strings);
    bool ok = folder && load_embed(self, folder);
    // argv[0] is the program, as main's
    char **argv = ok && count >= 0 && count < INT32_MAX ? calloc((size_t)count + 2u, sizeof *argv) : NULL;
    if (ok) {
        ok = argv && (argv[0] = copy_text("godot")) != NULL;
        for (int64_t i = 0; ok && i < count; i++) {
            argv[i + 1] = string_text(gd.strings_at(&strings, i));
            ok = argv[i + 1] != NULL;
        }
        if (!ok) say(self, "Purr: couldn't copy the game's command line. Check its size and available memory.");
    }
    if (ok) {
        purr_embed_desc desc = {
            .tick_rate = tick_rate > 0 && tick_rate < 100000 ? (int)tick_rate : 0,
            .argc = (int)count + 1,
            .argv = argv,
            // An exported game's library, linked in; the editor's folder, whose newest build the embed loads and
            // swaps for the next
            .game = process.game,
            .start_held = self->menu_level > 0,
            .pack = process.pack,
            .pack_size = process.pack_size,
            .library_dir = process.game ? NULL : folder,
            .project_key = project_key && project_key[0] ? project_key : NULL,
            .build_hint = "press Play or use Project > Tools > Cheetah: Build (outside the editor, PurrBuild.new().run(true) "
                          "from a script), then check the Cheetah panel",
            .editor = !process.game, // Played from the editor, with the builds purr makes for it
        };
        self->embed = process.api.create(&desc);
        if (!self->embed) {
            const char *problems = process.api.problems(NULL);
            say(self, "Purr: the game in %s didn't start: %s", folder,
                problems[0] ? problems : "no reason given. Build the game again and check the Cheetah panel.");
            ok = false;
        }
    }
    if (ok) self->argv = argv;
    else free_arguments(argv);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_STRING_ARRAY](&strings);
    free(folder);
    free(project_key);
    if (ok) {
        process.running = true;
        memset(&self->input, 0, sizeof self->input);
    }
    set_bool(ret, ok);
}

static void close_view_state(purr_simulation *self);
static void free_simulation(purr_simulation *self);

// The end of a call that ran the game's scripts (busy), one of which may have freed the runner
static void let_go(purr_simulation *self)
{
    if (--self->busy == 0u && self->orphaned) free_simulation(self);
}
static void unbind_nodes(purr_simulation *self);
static void forget_own_fields(purr_simulation *self);

static void close_embed(purr_simulation *self)
{
    close_view_state(self);
    if (!self->embed) return;
    process.api.destroy(self->embed);
    self->embed = NULL;
    free_arguments(self->argv);
    self->argv = NULL;
    if (!self->standalone) process.running = false;
    self->standalone = false;
}

static void m_close(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    close_embed(self);
    gd.variant_new_nil(ret);
}

static void m_is_running(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    set_bool(ret, self->embed != NULL);
}

static void m_last_error(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    set_text(ret, self->error ? self->error : "", self->error ? strlen(self->error) : 0);
}

static bool running(purr_simulation *self, const char *what)
{
    if (self->embed) return true;
    say(self, "Purr: %s needs a running game. Call open() first.", what);
    return false;
}

// What a frame reads once: its scroll, movement, presses, text and touches
static void input_read(purr_embed_input *in)
{
    in->wheel_x = in->wheel_y = in->moved_x = in->moved_y = 0;
    memset(in->keys_pressed, 0, sizeof in->keys_pressed);
    in->mouse_pressed = in->gamepad_pressed = 0;
    in->text_count = 0;
    in->touch_count = 0;
}

static bool refresh_schema(purr_simulation *self);

static void m_menu_level(purr_simulation *self, const void *const *args, void *ret)
{
    gd.variant_new_nil(ret);
    self->menu_level = (int32_t)variant_int(args[0]);
}

static void menu_opening(purr_simulation *self)
{
    if (self->menu_level > 0) {
        purr_embed_status status;
        process.api.status_of(self->embed, &status);
        if (status.start_held && (self->schema || refresh_schema(self))) {
            const purr_view_type *type = purr_view_schema_find_type(self->schema, "Godot.Levels.Begin");
            if (!type || !process.api.opening(self->embed, type->id, &self->menu_level, sizeof self->menu_level))
                say(self, "Purr: could not select the opening level. Rebuild the game.");
        }
    }
}

static void m_frame(purr_simulation *self, const void *const *args, void *ret)
{
    if (!running(self, "frame()")) {
        set_float(ret, 0);
        return;
    }
    const double seconds = variant_float(args[0]);
    const double width = variant_float(args[1]), height = variant_float(args[2]);
    lose_packet(self);
    menu_opening(self);
    const double next = process.api.frame(self->embed, (float)seconds, &self->input, (float)width, (float)height);
    input_read(&self->input);
    set_float(ret, next);
}

// The first half of the frame() that comes next, given the same (purr_embed_frame_first): true where what's in network_out()
// goes out before it
static void m_frame_first(purr_simulation *self, const void *const *args, void *ret)
{
    set_bool(ret, running(self, "frame_first()")
        && process.api.frame_first(self->embed, (float)variant_float(args[0]), &self->input, (float)variant_float(args[1]),
                                   (float)variant_float(args[2])));
}

// frame() on the simulation's own thread (purr_embed_frame_begin). What's read of the match stays the last frame's until
// frame_ready says it ended. False where there's no thread for it: call frame() then
static void m_frame_begin(purr_simulation *self, const void *const *args, void *ret)
{
    if (!running(self, "frame_begin()")) {
        set_bool(ret, false);
        return;
    }
    menu_opening(self);
    const bool begun = process.api.frame_begin(self->embed, (float)variant_float(args[0]), &self->input,
                                               (float)variant_float(args[1]), (float)variant_float(args[2]));
    if (begun) input_read(&self->input);
    set_bool(ret, begun);
}

// Whether the frame that frame_begin started has ended; `wait`: once it has
static void m_frame_ready(purr_simulation *self, const void *const *args, void *ret)
{
    const bool ready = !self->embed || process.api.frame_ready(self->embed, variant_bool(args[0]));
    if (ready) lose_packet(self);
    set_bool(ret, ready);
}

static void m_status(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    gd_ref d;
    gd.new_dictionary(&d, NULL);
    if (self->embed) {
        purr_embed_status s;
        process.api.status_of(self->embed, &s);
        put_int(&d, "state", s.state);
        put_int(&d, "reason", s.reason);
        put_int(&d, "player", s.player);
        put_int(&d, "ping_ms", s.ping_ms);
        put_int(&d, "verified_tick", s.verified_tick);
        put_int(&d, "predicted_tick", s.predicted_tick);
        put_int(&d, "delay_ticks", s.delay_ticks);
        put_int(&d, "resyncs", s.resyncs);
        put_int(&d, "world_resends", s.world_resends);
        put_int(&d, "repairs", s.repairs);
        put_int(&d, "sent_bytes", (int64_t)s.sent_bytes);
        put_int(&d, "received_bytes", (int64_t)s.received_bytes);
        put_bool(&d, "server", s.server != 0);
        put_bool(&d, "open", s.open != 0);
        put_int(&d, "consensus", s.consensus);
        put_text(&d, "room", s.room, sizeof s.room);
        put_text(&d, "region", s.region, sizeof s.region);
        put_text(&d, "message", s.message, sizeof s.message);
        put_bool(&d, "quit", s.quit != 0);
        put_int(&d, "disconnects", s.disconnects);
        put_int(&d, "again_ticks", s.again_ticks);
        put_int(&d, "sent_rate", s.sent_rate);
        put_int(&d, "received_rate", s.received_rate);
        put_int(&d, "again_rate", s.again_rate);
        put_int(&d, "ahead_ticks", s.ahead_ticks);
        put_int(&d, "match", s.match);
        put_float(&d, "join_progress", s.join_progress);
    }
    gd.from_type[GDEXTENSION_VARIANT_TYPE_DICTIONARY](ret, &d);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_DICTIONARY](&d);
}

static void m_view(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    uint32_t size = 0;
    const uint8_t *packet = self->embed ? process.api.view(self->embed, &size) : NULL;
    set_bytes(ret, packet, packet ? size : 0);
}

// The two calls a page's program gives the web's reader (purr_page_shown_follow, purr_page_shown_step), on the schema and
// the packets it's given: godot/tests have that reader read a match without a browser (both_readers.gd, data_only_view.gd)
static void m_page_follow(purr_simulation *self, const void *const *args, void *ret)
{
    char *schema = variant_text(args[0]);
    gd_packed value;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](&value, (GDExtensionVariantPtr)args[1]);
    const size_t size = (size_t)packed_size(gd.bytes_size, &value);
    purr_step_read *reads = malloc(size + 1u);
    if (reads && size) memcpy(reads, gd.bytes_at_const(&value, 0), size);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](&value);
    if (!self->page) self->page = purr_step_new();
    set_bool(ret, schema && reads && purr_step_follow(self->page, schema, (uint32_t)strlen(schema), reads, (uint32_t)(size / sizeof *reads), PURR_SHOWN_LOCAL));
    free(reads);
    free(schema);
}

static void m_page_let_go(purr_simulation *self, const void *const *args, void *ret)
{
    gd.variant_new_nil(ret);
    purr_step_let_go(self->page, (uint32_t)variant_int(args[0]));
}

static void m_page_step(purr_simulation *self, const void *const *args, void *ret)
{
    gd_packed value;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](&value, (GDExtensionVariantPtr)args[0]);
    const int64_t view_size = packed_size(gd.bytes_size, &value);
    uint32_t size = 0;
    const uint8_t *step = view_size > 0 ? purr_step_take(self->page, gd.bytes_at_const(&value, 0), (uint32_t)view_size, &size) : NULL;
    set_bytes(ret, step, step ? size : 0);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](&value);
}

// Never expose a pointer through Variant. Pack just the requested column (or the
// component itself for Read) in one pass, even when its entities have no nodes.
static bool component_column(purr_simulation *self, const void *const *args, purr_view_section *rows,
                             uint32_t *offset, uint32_t *width)
{
    const int64_t id = variant_int(args[0]), field = variant_int(args[1]);
    if (!self->embed || !self->schema || id < 0 || id > UINT32_MAX || field < -1) return false;
    const purr_view_type *t = purr_view_schema_type(self->schema, (uint32_t)id);
    if (!t || t->kind != PURR_VIEW_TYPE_COMPONENT || field >= t->field_count) return false;
    uint32_t size = 0;
    const uint8_t *raw = process.api.view(self->embed, &size);
    if (self->raw_current && raw && raw == self->raw_pkt.bytes && size == self->raw_pkt.size) {
        // view_step already validated this exact packet buffer.
        if (!purr_view_packet_component(&self->raw_pkt, t->id, rows)) return false;
    } else {
        // A first request may have called view_again after view_step. Don't ask what changed twice.
        purr_view_packet packet;
        char err[128];
        if (!raw || !purr_view_packet_open(&packet, raw, size, err, sizeof err) ||
            packet.game_hash != self->schema_hash || !purr_view_packet_component(&packet, t->id, rows)) return false;
    }
    if (rows->stride != t->size || !rows->values || !rows->count) return false;
    *offset = field < 0 ? 0 : t->fields[field].offset;
    *width = field < 0 ? t->size : t->fields[field].size;
    return *width && *offset <= rows->stride && *width <= rows->stride - *offset;
}

static void pack_column(void *dst, const purr_view_section *rows, uint32_t offset, uint32_t width)
{
    if (width == rows->stride) memcpy(dst, rows->values, (size_t)rows->count * width);
    else for (uint32_t i = 0; i < rows->count; i++)
        memcpy((uint8_t *)dst + (size_t)i * width, rows->values + (size_t)i * rows->stride + offset, width);
}

#define COLUMN_METHOD(name, kind, unit) \
static void m_component_##name(purr_simulation *self, const void *const *args, void *ret) \
{ \
    gd_packed out; \
    gd.new_##name(&out, NULL); \
    purr_view_section rows; \
    uint32_t offset, width; \
    if (component_column(self, args, &rows, &offset, &width) && width % (unit) == 0) { \
        int64_t n = (int64_t)rows.count * width / (unit), error = 0; \
        const GDExtensionConstTypePtr argv[] = {&n}; \
        gd.name##_resize(&out, argv, &error, 1); \
        if (!error) pack_column(gd.name##_at(&out, 0), &rows, offset, width); \
    } \
    gd.from_type[GDEXTENSION_VARIANT_TYPE_##kind] (ret, &out); \
    gd.destroy[GDEXTENSION_VARIANT_TYPE_##kind] (&out); \
}
COLUMN_METHOD(bytes, PACKED_BYTE_ARRAY, 1)
COLUMN_METHOD(floats, PACKED_FLOAT32_ARRAY, 4)
COLUMN_METHOD(int32s, PACKED_INT32_ARRAY, 4)
COLUMN_METHOD(vec2s, PACKED_VECTOR2_ARRAY, 8)
COLUMN_METHOD(vec3s, PACKED_VECTOR3_ARRAY, 12)
#undef COLUMN_METHOD

static void m_console(purr_simulation *self, const void *const *args, void *ret)
{
    char *line = variant_text(args[0]);
    const char *text = self->embed && process.api.console && line
        ? process.api.console(self->embed, line, (uint32_t)variant_int(args[1])) : "";
    set_text(ret, text, strlen(text));
    free(line);
}

static void m_schema(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    uint32_t size = 0;
    const char *schema = self->embed ? process.api.schema(self->embed, &size) : NULL;
    if (schema && size > 0 && schema[size - 1] == '\0') size--;
    set_text(ret, schema ? schema : "", schema ? size : 0);
}

// What the game and the host said since the last call: [{kind, weight, text, file, line}], as purr_embed_log_next gives
// them. False, with nothing made, for nothing said
static bool take_said(purr_simulation *self, gd_variant *out)
{
    purr_embed_said one;
    if (!process.loaded || !process.api.log_next(self->embed, &one)) return false;
    gd_ref list;
    gd.new_array(&list, NULL);
    int64_t count = 0;
    do {
        gd_ref record;
        gd.new_dictionary(&record, NULL);
        put_int(&record, "kind", one.kind);
        put_int(&record, "weight", one.weight);
        gd_variant text;
        set_text(&text, one.text, one.size);
        dictionary_put(&record, "text", &text);
        put_text(&record, "file", one.file, SIZE_MAX);
        put_int(&record, "line", one.line);
        array_resize_to(&list, count + 1);
        GDExtensionVariantPtr slot = gd.array_at(&list, count++);
        gd.variant_destroy(slot);
        gd.from_type[GDEXTENSION_VARIANT_TYPE_DICTIONARY](slot, &record);
        gd.destroy[GDEXTENSION_VARIANT_TYPE_DICTIONARY](&record);
    } while (process.api.log_next(self->embed, &one));
    gd.from_type[GDEXTENSION_VARIANT_TYPE_ARRAY](out, &list);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&list);
    return true;
}

static void m_take_log(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    if (take_said(self, ret)) return;
    gd_ref none;
    gd.new_array(&none, NULL);
    gd.from_type[GDEXTENSION_VARIANT_TYPE_ARRAY](ret, &none);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&none);
}

// An error of the game's at its script's line, so that Godot's Errors opens that line: push_error's is the caller's own
static void m_error_at(purr_simulation *self, const void *const *args, void *ret)
{
    (void)self;
    char *text = variant_text(args[0]), *file = variant_text(args[1]);
    gd.print_error(text ? text : "", "simulated code", file ? file : "", (int32_t)variant_int(args[2]), true);
    free(text);
    free(file);
    gd.variant_new_nil(ret);
}

static bool session_told(purr_simulation *self)
{
    if (!self->has_told) self->has_told = self->embed && process.api.session_next(self->embed, &self->told);
    return self->has_told;
}

// The next thing that became of this machine's session (purr_embed_session_next), as [what it was, its number, its text,
// the request it answers, whether that went well, its room]; empty for no more. view_step's [23] says whether there's one
static void m_session_next(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    gd_ref out;
    gd.new_array(&out, NULL);
    if (session_told(self)) {
        const purr_embed_session_event *told = &self->told;
        array_resize_to(&out, 6);
        gd_variant v;
        set_int(&v, told->kind);
        array_put(&out, 0, &v);
        set_int(&v, told->number);
        array_put(&out, 1, &v);
        set_text(&v, told->text, strlen(told->text));
        array_put(&out, 2, &v);
        set_int(&v, told->request);
        array_put(&out, 3, &v);
        set_bool(&v, told->ok != 0);
        array_put(&out, 4, &v);
        set_text(&v, told->room, strlen(told->room));
        array_put(&out, 5, &v);
        self->has_told = false;
    }
    gd.from_type[GDEXTENSION_VARIANT_TYPE_ARRAY](ret, &out);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&out);
}

// Packets between players' machines (purr_embed_send_packet). A type's number, by its name and its fields: 0 where it can't
// have one, last_error() saying why
static void m_packet_type(purr_simulation *self, const void *const *args, void *ret)
{
    if (!running(self, "packet_type()")) {
        set_int(ret, 0);
        return;
    }
    char *name = variant_text(args[0]), *shape = variant_text(args[1]);
    const uint32_t type = process.api.packet_type(self->embed, name, shape);
    if (!type) say(self, "Purr: %s", process.api.refused(self->embed));
    free(name);
    free(shape);
    set_int(ret, type);
}

// The types this machine hears from now on
static void m_hear_packets(purr_simulation *self, const void *const *args, void *ret)
{
    if (!running(self, "hear_packets()")) {
        set_bool(ret, false);
        return;
    }
    gd_packed types;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_PACKED_INT32_ARRAY](&types, (GDExtensionVariantPtr)args[0]);
    const int64_t count = packed_size(gd.int32s_size, &types);
    const bool ok = process.api.hear_packets(self->embed, count > 0 ? (const uint32_t *)gd.int32s_at_const(&types, 0) : NULL,
                                             (uint32_t)count);
    if (!ok) say(self, "Purr: %s", process.api.refused(self->embed));
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_INT32_ARRAY](&types);
    set_bool(ret, ok);
}

// To everyone else in the match, or to `players`, none of them being nobody. False where it wasn't sent: the embed says why
// among what take_log gives, once in a while
static void m_send_packet(purr_simulation *self, const void *const *args, void *ret)
{
    if (!running(self, "send_packet()")) {
        set_bool(ret, false);
        return;
    }
    static const uint32_t nobody = 0;
    gd_packed players, value;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_PACKED_INT32_ARRAY](&players, (GDExtensionVariantPtr)args[2]);
    gd.to_type[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](&value, (GDExtensionVariantPtr)args[3]);
    const int64_t count = packed_size(gd.int32s_size, &players), size = packed_size(gd.bytes_size, &value);
    const uint32_t *to = variant_bool(args[1]) ? NULL : count > 0 ? (const uint32_t *)gd.int32s_at_const(&players, 0) : &nobody;
    const bool ok = process.api.send_packet(self->embed, (uint32_t)variant_int(args[0]), to, to ? (uint32_t)count : 0u,
                                            size > 0 ? gd.bytes_at_const(&value, 0) : NULL,
                                            size < UINT32_MAX ? (uint32_t)size : UINT32_MAX);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](&value);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_INT32_ARRAY](&players);
    set_bool(ret, ok);
}

// The next that came, as [who sent it, its type, its bytes]; empty for no more
static void m_packet_next(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    gd_ref out;
    gd.new_array(&out, NULL);
    uint32_t sender, type, size;
    const uint8_t *bytes = self->embed ? process.api.packet_next(self->embed, &sender, &type, &size) : NULL;
    if (bytes) {
        array_resize_to(&out, 3);
        gd_variant v;
        set_int(&v, sender);
        array_put(&out, 0, &v);
        set_int(&v, type);
        array_put(&out, 1, &v);
        set_bytes(&v, bytes, size);
        array_put(&out, 2, &v);
    }
    gd.from_type[GDEXTENSION_VARIANT_TYPE_ARRAY](ret, &out);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&out);
}

// ---------------------------------------------------------------------------
// Shared C view-packet schema, frame diff, view_want, and command encoder (purr/embed_view.h)

static bool i32_vec_reserve(i32_vec *v, const uint32_t extra)
{
    if (extra > (uint32_t)INT32_MAX - v->count) return false;
    uint32_t next = v->cap ? v->cap : 32u;
    while (next < v->count + extra) next *= 2u;
    if (next == v->cap) return true;
    int32_t *p = realloc(v->data, (size_t)next * sizeof *p);
    if (!p) return false;
    v->data = p;
    v->cap = next;
    return true;
}

static bool i32_vec_push(i32_vec *v, const int32_t val)
{
    if (v->count == v->cap) {
        const uint32_t next = v->cap ? v->cap * 2u : 32u;
        int32_t *p = realloc(v->data, (size_t)next * sizeof *p);
        if (!p) return false;
        v->data = p;
        v->cap = next;
    }
    v->data[v->count++] = val;
    return true;
}

static bool f32_vec_push(f32_vec *v, const float val)
{
    if (v->count == v->cap) {
        const uint32_t next = v->cap ? v->cap * 2u : 64u;
        float *p = realloc(v->data, (size_t)next * sizeof *p);
        if (!p) return false;
        v->data = p;
        v->cap = next;
    }
    v->data[v->count++] = val;
    return true;
}

static uint32_t find_field_offset(const purr_view_type *t, const char *name)
{
    const purr_view_field *f = t ? purr_view_type_find_field(t, name, NULL) : NULL;
    return f ? f->offset : UINT32_MAX;
}

static void resolve_watched_types(purr_simulation *self)
{
    self->pack_fields = self->follows = false;
    forget_own_fields(self);
    self->watched_count = 0;
    self->watched_singleton_count = 0;
    if (!self->schema) return;
    if (self->watched_name_count > 0) {
        uint32_t *ids = realloc(self->watched_types, (size_t)self->watched_name_count * sizeof *ids);
        if (ids) {
            self->watched_types = ids;
            for (uint32_t i = 0; i < self->watched_name_count; i++) {
                const purr_view_type *t = purr_view_schema_find_type(self->schema, self->watched_names[i]);
                if (!t || t->kind != PURR_VIEW_TYPE_COMPONENT) continue;
                bool dup = false;
                for (uint32_t k = 0; k < self->watched_count; k++) {
                    if (self->watched_types[k] == t->id) {
                        dup = true;
                        break;
                    }
                }
                if (!dup) self->watched_types[self->watched_count++] = t->id;
            }
        }
    }
    if (self->schema->singleton_count > 0) {
        uint32_t *sids = realloc(self->watched_singletons, (size_t)self->schema->singleton_count * sizeof *sids);
        if (sids) {
            self->watched_singletons = sids;
            for (uint32_t i = 0; i < self->schema->singleton_count; i++) {
                const purr_view_type *t = purr_view_schema_type(self->schema, self->schema->singletons[i]);
                if (!t || !t->name) continue;
                const size_t nlen = strlen(t->name);
                const bool is_statics = nlen > 7u && strcmp(t->name + nlen - 7u, "Statics") == 0;
                const bool is_time = strcmp(t->name, "Time.Scale") == 0;
                const bool is_scenes = strcmp(t->name, "SceneLoads.Scenes") == 0; // When the scene was opened
                if (is_statics || is_time || is_scenes) {
                    self->watched_singletons[self->watched_singleton_count++] = t->id;
                }
            }
        }
    }
}

static void cache_schema_types(purr_simulation *self)
{
    self->t_godot_source = self->f_source_node = UINT32_MAX;
    self->t_godot_scene = self->f_scene_id = UINT32_MAX;
    self->t_godot_part = self->f_part_root = self->f_part_node = UINT32_MAX;
    self->t_transform = self->f_tr_pos = self->f_tr_rot = self->f_tr_scale = UINT32_MAX;
    self->t_owner = self->f_owner_player = UINT32_MAX;
    self->t_box3d_body = self->f_b3_pos = self->f_b3_rot = UINT32_MAX;
    self->t_box2d_body = self->f_b2_pos = self->f_b2_angle = UINT32_MAX;
    if (!self->schema) return;
    const purr_view_type *t;
    if ((t = purr_view_schema_find_type(self->schema, "GodotSource")) != NULL) {
        self->t_godot_source = t->id;
        self->f_source_node = find_field_offset(t, "node");
    }
    if ((t = purr_view_schema_find_type(self->schema, "GodotScene")) != NULL) {
        self->t_godot_scene = t->id;
        self->f_scene_id = find_field_offset(t, "scene");
    }
    if ((t = purr_view_schema_find_type(self->schema, "Godot.ScenePart")) != NULL
        || (t = purr_view_schema_find_type(self->schema, "GodotPart")) != NULL) { // A match's code from before Godot.ScenePart
        self->t_godot_part = t->id;
        self->f_part_root = find_field_offset(t, "root");
        self->f_part_node = find_field_offset(t, "node");
    }
    if ((t = purr_view_schema_find_type(self->schema, "Transform")) != NULL) {
        self->t_transform = t->id;
        self->f_tr_pos = find_field_offset(t, "localPosition");
        self->f_tr_rot = find_field_offset(t, "localRotation");
        self->f_tr_scale = find_field_offset(t, "localScale");
    }
    if ((t = purr_view_schema_find_type(self->schema, "Owner")) != NULL) {
        self->t_owner = t->id;
        self->f_owner_player = find_field_offset(t, "player");
    }
    if ((t = purr_view_schema_find_type(self->schema, "Box3D.Body")) != NULL) {
        self->t_box3d_body = t->id;
        self->f_b3_pos = find_field_offset(t, "position");
        self->f_b3_rot = find_field_offset(t, "rotation");
    }
    if ((t = purr_view_schema_find_type(self->schema, "Box2D.Body")) != NULL) {
        self->t_box2d_body = t->id;
        self->f_b2_pos = find_field_offset(t, "position");
        self->f_b2_angle = find_field_offset(t, "angle");
    }
    self->t_wheel_local = self->f_wheel_pos = self->f_wheel_rot = UINT32_MAX;
    if ((t = purr_view_schema_find_type(self->schema, "GodotWheel")) != NULL && t->local_type >= 0) {
        const purr_view_type *lt = purr_view_schema_type(self->schema, (uint32_t)t->local_type);
        if (lt) {
            self->f_wheel_pos = find_field_offset(lt, "position");
            self->f_wheel_rot = find_field_offset(lt, "rotation");
            if (self->f_wheel_pos != UINT32_MAX && self->f_wheel_rot != UINT32_MAX) self->t_wheel_local = lt->id;
        }
    }
    self->t_kept = UINT32_MAX;
    if ((t = purr_view_schema_find_type(self->schema, "Animator.Kept")) != NULL) {
        self->f_kept_center = find_field_offset(t, "center");
        self->f_kept_axis = find_field_offset(t, "axis");
        self->f_kept_size = find_field_offset(t, "size");
        self->f_kept_moved = find_field_offset(t, "moved");
        if (self->f_kept_center != UINT32_MAX && self->f_kept_axis != UINT32_MAX && self->f_kept_size != UINT32_MAX
            && self->f_kept_moved != UINT32_MAX) self->t_kept = t->id;
    }
    self->t_animated_local = UINT32_MAX;
    self->f_anim_pose = NULL;
    self->f_anim_bones = NULL;
    self->f_anim_hash = self->f_anim_clips = NULL;
    self->f_anim_controller = NULL;
    if ((t = purr_view_schema_find_type(self->schema, "Animator.Animated")) != NULL && t->local_type >= 0) {
        const purr_view_type *lt = purr_view_schema_type(self->schema, (uint32_t)t->local_type);
        if (lt) {
            self->t_animated_local = lt->id;
            for (uint32_t fi = 0; fi < lt->field_count; fi++) {
                if (strcmp(lt->fields[fi].name, "pose") == 0) self->f_anim_pose = &lt->fields[fi];
                else if (strcmp(lt->fields[fi].name, "boneNames") == 0) self->f_anim_bones = &lt->fields[fi];
                else if (strcmp(lt->fields[fi].name, "shownHash") == 0) self->f_anim_hash = &lt->fields[fi];
                else if (strcmp(lt->fields[fi].name, "shownClips") == 0) self->f_anim_clips = &lt->fields[fi];
                else if (strcmp(lt->fields[fi].name, "shownController") == 0) self->f_anim_controller = &lt->fields[fi];
            }
        }
        if (!self->f_anim_pose || !self->f_anim_bones || !self->f_anim_controller) self->t_animated_local = UINT32_MAX;
    }
    resolve_watched_types(self);
}

static void settle_events(purr_simulation *self);
static void forget_event_kinds(purr_simulation *self);
static void drop_events(purr_simulation *self);

// Another schema may number its controllers otherwise, or have other bones in one
static void forget_anim_bones(purr_simulation *self)
{
    for (uint32_t i = 0; i < self->anim_bones_count; i++) gd.variant_destroy(&self->anim_bones[i].names);
    free(self->anim_bones);
    self->anim_bones = NULL;
    self->anim_bones_count = self->anim_bones_cap = 0;
}

static bool refresh_schema(purr_simulation *self)
{
    if (!self->embed) return false;
    uint32_t size = 0;
    const char *json = process.api.schema(self->embed, &size);
    if (!json || size == 0) return false;
    if (json[size - 1] == '\0') size--;
    char err[256] = "";
    purr_view_schema *parsed = purr_view_schema_parse(json, size, err, sizeof err);
    if (!parsed) {
        say(self, "Purr: can't read the game's schema (%s). Build the game again with this addon's purr.",
            err[0] ? err : "invalid JSON");
        return false;
    }
    settle_events(self);
    forget_event_kinds(self);
    forget_anim_bones(self);
    purr_view_schema_free(self->schema);
    self->schema = parsed;
    self->schema_hash = parsed->hash;
    lose_packet(self);
    cache_schema_types(self);
    return true;
}

static void forget_names(char ***names, uint32_t *count)
{
    for (uint32_t i = 0; i < *count; i++) free((*names)[i]);
    free(*names);
    *names = NULL;
    *count = 0;
}

static void close_view_state(purr_simulation *self)
{
    purr_shown_free(self->showing);
    self->showing = NULL;
    purr_step_free(self->page);
    self->page = NULL;
    lose_packet(self);
    purr_view_index_free(&self->asked);
    self->follows = false;
    drop_events(self);
    forget_event_kinds(self);
    forget_anim_bones(self);
    purr_view_schema_free(self->schema);
    self->schema = NULL;
    self->schema_hash = 0;
    forget_names(&self->watched_names, &self->watched_name_count);
    forget_names(&self->removed_names, &self->removed_name_count);
    free(self->watched_types);
    self->watched_types = NULL;
    self->pack_fields = false;
    self->watched_count = 0;
    free(self->watched_singletons);
    self->watched_singletons = NULL;
    self->watched_singleton_count = 0;
    self->raw_pkt = (purr_view_packet){0};
    unbind_nodes(self);
    forget_own_fields(self);
}

static void free_view_scratch(purr_simulation *self)
{
    purr_view_cmd_free(&self->cmd_builder);
    free(self->v_gone.data);
    free(self->v_b3_s.data);
    free(self->v_b3_v.data);
    free(self->v_b2_s.data);
    free(self->v_b2_v.data);
    free(self->v_tr_s.data);
    free(self->v_tr_v.data);
    free(self->v_wheel_s.data);
    free(self->v_wheel_v.data);
    free(self->v_kept_s.data);
    free(self->v_clips.data);
    free(self->v_kept_v.data);
    free(self->v_own.data);
    free(self->v_has.data);
    free(self->v_lost.data);
    free(self->field_words.data);
    free(self->event_words.data);
    free(self->held);
    free(self->v_parents.data);
    free(self->poses);
    free(self->moved);
    free(self->changed);
    for (uint32_t i = 0; i < self->class_count; i++) free(self->class_names[i]);
    free(self->class_names);
}

// What a list of plain values is in Godot, by its element: a Variant each in an Array, or a Packed*Array of its bytes. The
// frame's C# fields name one by its place here (PurrGodotBridge.Lists.cs).
enum { PLAIN_FLOAT, PLAIN_DOUBLE, PLAIN_INT, PLAIN_LONG, PLAIN_BYTE, PLAIN_BOOL, PLAIN_FLOAT2, PLAIN_FLOAT3, PLAIN_FLOAT4, PLAIN_COLOR, NOT_PLAIN };
static const struct { purr_shape_kind kind; uint32_t dim, size; GDExtensionVariantType type, packed; } plain[NOT_PLAIN] = {
    [PLAIN_FLOAT] = {PURR_SHAPE_FLOAT, 1u, 4u, GDEXTENSION_VARIANT_TYPE_FLOAT, GDEXTENSION_VARIANT_TYPE_PACKED_FLOAT32_ARRAY},
    [PLAIN_DOUBLE] = {PURR_SHAPE_DOUBLE, 1u, 8u, GDEXTENSION_VARIANT_TYPE_FLOAT, GDEXTENSION_VARIANT_TYPE_PACKED_FLOAT64_ARRAY},
    [PLAIN_INT] = {PURR_SHAPE_INT, 1u, 4u, GDEXTENSION_VARIANT_TYPE_INT, GDEXTENSION_VARIANT_TYPE_PACKED_INT32_ARRAY},
    [PLAIN_LONG] = {PURR_SHAPE_LONG, 1u, 8u, GDEXTENSION_VARIANT_TYPE_INT, GDEXTENSION_VARIANT_TYPE_PACKED_INT64_ARRAY},
    [PLAIN_BYTE] = {PURR_SHAPE_BYTE, 1u, 1u, GDEXTENSION_VARIANT_TYPE_INT, GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY},
    [PLAIN_BOOL] = {PURR_SHAPE_BOOL, 0u, 1u, GDEXTENSION_VARIANT_TYPE_BOOL, GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY},
    [PLAIN_FLOAT2] = {PURR_SHAPE_FLOAT, 2u, 8u, GDEXTENSION_VARIANT_TYPE_VECTOR2, GDEXTENSION_VARIANT_TYPE_PACKED_VECTOR2_ARRAY},
    [PLAIN_FLOAT3] = {PURR_SHAPE_FLOAT, 3u, 12u, GDEXTENSION_VARIANT_TYPE_VECTOR3, GDEXTENSION_VARIANT_TYPE_PACKED_VECTOR3_ARRAY},
    [PLAIN_FLOAT4] = {PURR_SHAPE_FLOAT, 4u, 16u, GDEXTENSION_VARIANT_TYPE_VECTOR4, GDEXTENSION_VARIANT_TYPE_PACKED_VECTOR4_ARRAY},
    [PLAIN_COLOR] = {PURR_SHAPE_COLOR, 0u, 16u, GDEXTENSION_VARIANT_TYPE_COLOR, GDEXTENSION_VARIANT_TYPE_PACKED_COLOR_ARRAY},
};

// Which of them a list is of, an enum's by the number it is kept as. NOT_PLAIN for a list of anything else, and no list.
static uint32_t plain_of(const purr_view_field *f)
{
    if (f->shape->kind != PURR_SHAPE_LIST) return NOT_PLAIN;
    const purr_view_shape *item = f->shape->item;
    const bool number = item->kind == PURR_SHAPE_ENUM || item->kind == PURR_SHAPE_PREFAB;
    for (uint32_t k = 0; k < NOT_PLAIN; k++) {
        if (plain[k].size == item->size && (number ? k == PLAIN_INT || k == PLAIN_BYTE : plain[k].kind == item->kind && plain[k].dim == item->dim)) {
            return k;
        }
    }
    return NOT_PLAIN;
}

// One element, as the Variant an Array of them has: an int, a double and a bool are wider in one than in the match
static void set_plain(gd_variant *out, const uint32_t k, const uint8_t *from)
{
    if (k == PLAIN_FLOAT) {
        float v;
        memcpy(&v, from, sizeof v);
        set_float(out, (double)v);
    } else if (k == PLAIN_INT) {
        int32_t v;
        memcpy(&v, from, sizeof v);
        set_int(out, v);
    } else if (k == PLAIN_BYTE) {
        set_int(out, *from);
    } else if (k == PLAIN_BOOL) {
        set_bool(out, *from != 0u);
    } else { // Laid out as Godot's own
        double v[2];
        memcpy(v, from, plain[k].size);
        gd.from_type[plain[k].type](out, v);
    }
}

// Whether a Variant holds that element's very bits
static bool is_plain(const gd_variant *held, const uint32_t k, const uint8_t *from)
{
    if (gd.variant_get_type(held) != plain[k].type) return false;
    double wide[2];
    gd.to_type[plain[k].type](wide, (GDExtensionVariantPtr)held);
    if (k == PLAIN_FLOAT) {
        float v;
        memcpy(&v, from, sizeof v);
        const double said = (double)v;
        return memcmp(wide, &said, sizeof said) == 0;
    }
    if (k == PLAIN_INT || k == PLAIN_BYTE) {
        int32_t v = *from;
        if (k == PLAIN_INT) memcpy(&v, from, sizeof v);
        const int64_t said = v;
        return memcmp(wide, &said, sizeof said) == 0;
    }
    return memcmp(wide, from, plain[k].size) == 0;
}

// The list as the Packed*Array of its bytes: one of bools is bytes, and one of an enum its numbers
static void set_packed_list(gd_variant *out, const uint32_t k, const purr_view_list *list)
{
#define PACKED(name, kind) { \
        gd_packed array; \
        gd.new_##name(&array, NULL); \
        if (list->count > 0u) { \
            int64_t n = list->count, error = 0; \
            const GDExtensionConstTypePtr args[] = {&n}; \
            gd.name##_resize(&array, args, &error, 1); \
            if (!error) memcpy(gd.name##_at(&array, 0), list->data, (size_t)n * plain[k].size); \
        } \
        gd.from_type[GDEXTENSION_VARIANT_TYPE_##kind](out, &array); \
        gd.destroy[GDEXTENSION_VARIANT_TYPE_##kind](&array); \
        return; \
    }
    switch (k) {
    case PLAIN_FLOAT: PACKED(floats, PACKED_FLOAT32_ARRAY)
    case PLAIN_DOUBLE: PACKED(float64s, PACKED_FLOAT64_ARRAY)
    case PLAIN_INT: PACKED(int32s, PACKED_INT32_ARRAY)
    case PLAIN_LONG: PACKED(int64s, PACKED_INT64_ARRAY)
    case PLAIN_FLOAT2: PACKED(vec2s, PACKED_VECTOR2_ARRAY)
    case PLAIN_FLOAT3: PACKED(vec3s, PACKED_VECTOR3_ARRAY)
    case PLAIN_FLOAT4: PACKED(vec4s, PACKED_VECTOR4_ARRAY)
    case PLAIN_COLOR: PACKED(colors, PACKED_COLOR_ARRAY)
    default: PACKED(bytes, PACKED_BYTE_ARRAY)
    }
#undef PACKED
}

// Whether a Packed*Array of the list's type holds its very bytes
static bool is_packed_list(const gd_variant *held, const uint32_t k, const purr_view_list *list)
{
    gd_packed array;
    bool same = false;
#define PACKED(name, kind) \
        gd.to_type[GDEXTENSION_VARIANT_TYPE_##kind](&array, (GDExtensionVariantPtr)held); \
        same = packed_size(gd.name##_size, &array) == (int64_t)list->count \
               && (!list->count || memcmp(gd.name##_at_const(&array, 0), list->data, (size_t)list->count * plain[k].size) == 0); \
        gd.destroy[GDEXTENSION_VARIANT_TYPE_##kind](&array); \
        break;
    switch (k) {
    case PLAIN_FLOAT: PACKED(floats, PACKED_FLOAT32_ARRAY)
    case PLAIN_DOUBLE: PACKED(float64s, PACKED_FLOAT64_ARRAY)
    case PLAIN_INT: PACKED(int32s, PACKED_INT32_ARRAY)
    case PLAIN_LONG: PACKED(int64s, PACKED_INT64_ARRAY)
    case PLAIN_FLOAT2: PACKED(vec2s, PACKED_VECTOR2_ARRAY)
    case PLAIN_FLOAT3: PACKED(vec3s, PACKED_VECTOR3_ARRAY)
    case PLAIN_FLOAT4: PACKED(vec4s, PACKED_VECTOR4_ARRAY)
    case PLAIN_COLOR: PACKED(colors, PACKED_COLOR_ARRAY)
    default: PACKED(bytes, PACKED_BYTE_ARRAY)
    }
#undef PACKED
    return same;
}

// The list as an Array, of the type `of` where that is what its elements are and of any otherwise
static gd_ref array_list(const uint32_t k, const purr_view_list *list, const GDExtensionVariantType of)
{
    gd_ref array;
    gd.new_array(&array, NULL);
    if (of == plain[k].type) {
        gd_variant no_script;
        gd.variant_new_nil(&no_script);
        gd.array_set_typed(&array, of, &empty_name, &no_script);
        gd.variant_destroy(&no_script);
    }
    if (list->count > 0u) {
        array_resize_to(&array, list->count);
        // Its Variants are side by side, and hold nothing to let go of: nil, or their type's zero
        gd_variant *at = gd.array_at(&array, 0);
        const uint8_t *from = list->data;
        for (uint32_t i = 0; i < list->count; i++, at++, from += plain[k].size) set_plain(at, k, from);
    }
    return array;
}

// An enum's number, which is an int's four bytes or, for one that says so (`enum Grip : byte`), one or two
static int32_t enum_at(const uint8_t *at, const uint32_t size)
{
    int32_t v = 0;
    memcpy(&v, at, size < sizeof v ? size : sizeof v); // Never negative in one or two, and every system Godot runs on has the low byte first
    return v;
}

// `packed`: a list of numbers, vectors, colors or an enum is given as its Packed*Array, for what sets a field of that type
// or makes another of it (a node's fields, a worker's result); else as an Array (what a script is handed as it is). One of
// bools is an Array either way, as its bytes say nothing of what they are, but for who knows (WITH_BOOLS)
enum { WITH_BOOLS = 2, DECODE_DEPTH = 32 };

// Godot's rectangles and boxes, which are structs of packages/godot (rects.purr) laid out as Godot's own. NIL for others.
static GDExtensionVariantType rect_of(const purr_view_shape *s)
{
    if (s->kind != PURR_SHAPE_STRUCT) return GDEXTENSION_VARIANT_TYPE_NIL;
    if (s->size == 16u && !strcmp(s->type_name, "Godot.Rect2")) return GDEXTENSION_VARIANT_TYPE_RECT2;
    if (s->size == 16u && !strcmp(s->type_name, "Godot.Rect2i")) return GDEXTENSION_VARIANT_TYPE_RECT2I;
    if (s->size == 24u && !strcmp(s->type_name, "Godot.AABB")) return GDEXTENSION_VARIANT_TYPE_AABB;
    return GDEXTENSION_VARIANT_TYPE_NIL;
}

static void decode_type_dict(const purr_view_schema *schema, const purr_view_packet *pkt, const uint8_t *value,
                             uint32_t value_size, const purr_view_type *t, uint32_t depth, int packed, gd_variant *out);

// Vectors and matrices, whose doubles are Godot's own floats: its vectors have no others
static void decode_lanes(const purr_view_shape *s, const uint8_t *at, gd_variant *out)
{
    static const GDExtensionVariantType vectors[] = {[2] = GDEXTENSION_VARIANT_TYPE_VECTOR2, [3] = GDEXTENSION_VARIANT_TYPE_VECTOR3, [4] = GDEXTENSION_VARIANT_TYPE_VECTOR4};
    const bool matrix = s->kind == PURR_SHAPE_MATRIX || s->kind == PURR_SHAPE_DOUBLE_MATRIX;
    const uint32_t count = matrix ? s->dim * s->dim : s->dim;
    float v[16];
    if (s->kind == PURR_SHAPE_DOUBLE || s->kind == PURR_SHAPE_DOUBLE_MATRIX) {
        double wide[16];
        memcpy(wide, at, count * sizeof *wide);
        for (uint32_t i = 0; i < count; i++) v[i] = (float)wide[i];
    } else {
        memcpy(v, at, count * sizeof *v);
    }
    if (!matrix) {
        gd.from_type[vectors[s->dim]](out, v);
    } else if (s->dim == 2u) { // Its columns, and no origin
        v[4] = v[5] = 0.0f;
        gd.from_type[GDEXTENSION_VARIANT_TYPE_TRANSFORM2D](out, v);
    } else if (s->dim == 3u) { // A Basis is kept by rows, and the match's by columns
        const float rows[9] = {v[0], v[3], v[6], v[1], v[4], v[7], v[2], v[5], v[8]};
        gd.from_type[GDEXTENSION_VARIANT_TYPE_BASIS](out, (GDExtensionTypePtr)(uintptr_t)rows);
    } else {
        gd.from_type[GDEXTENSION_VARIANT_TYPE_PROJECTION](out, v);
    }
}

// The value of `s` at `at`, as Godot has it. `pkt`: the packet its text, lists, maps and sets are in, NULL for none.
static void decode_shape(const purr_view_schema *schema, const purr_view_packet *pkt, const purr_view_shape *s, const uint8_t *at,
                         const uint32_t depth, const int packed, gd_variant *out)
{
    uint32_t number = 0;
    purr_view_bytes held = {0}; // What its handle names
    if (s->kind == PURR_SHAPE_TEXT || s->kind == PURR_SHAPE_LIST || s->kind == PURR_SHAPE_MAP || s->kind == PURR_SHAPE_SET) {
        memcpy(&number, at, sizeof number);
        if (!pkt || depth >= DECODE_DEPTH || !purr_view_packet_string_entry(pkt, number, &held)) held = (purr_view_bytes){0};
    }
    switch (s->kind) {
    case PURR_SHAPE_BOOL: set_bool(out, at[0] != 0u); return;
    case PURR_SHAPE_BYTE: set_int(out, at[0]); return;
    case PURR_SHAPE_ENUM:
    case PURR_SHAPE_PREFAB: set_int(out, enum_at(at, s->size)); return;
    case PURR_SHAPE_CHAR:
    case PURR_SHAPE_PLAYER:
        memcpy(&number, at, sizeof number);
        set_int(out, (int64_t)number);
        return;
    case PURR_SHAPE_LONG:
    case PURR_SHAPE_OBJECT: {
        int64_t v;
        memcpy(&v, at, sizeof v);
        set_int(out, v);
        return;
    }
    case PURR_SHAPE_INT: {
        static const GDExtensionVariantType vectors[] = {[2] = GDEXTENSION_VARIANT_TYPE_VECTOR2I, [3] = GDEXTENSION_VARIANT_TYPE_VECTOR3I, [4] = GDEXTENSION_VARIANT_TYPE_VECTOR4I};
        int32_t v[4];
        memcpy(v, at, s->size);
        if (s->dim == 1u) set_int(out, v[0]);
        else gd.from_type[vectors[s->dim]](out, v);
        return;
    }
    case PURR_SHAPE_FLOAT:
        if (s->dim == 1u) {
            float v;
            memcpy(&v, at, sizeof v);
            set_float(out, (double)v);
            return;
        }
        decode_lanes(s, at, out);
        return;
    case PURR_SHAPE_DOUBLE:
        if (s->dim == 1u) {
            double v;
            memcpy(&v, at, sizeof v);
            set_float(out, v);
            return;
        }
        decode_lanes(s, at, out);
        return;
    case PURR_SHAPE_MATRIX:
    case PURR_SHAPE_DOUBLE_MATRIX: decode_lanes(s, at, out); return;
    case PURR_SHAPE_QUATERNION:
    case PURR_SHAPE_COLOR:
    case PURR_SHAPE_RECT: {
        float v[4];
        memcpy(v, at, sizeof v);
        gd.from_type[s->kind == PURR_SHAPE_QUATERNION ? GDEXTENSION_VARIANT_TYPE_QUATERNION
                     : s->kind == PURR_SHAPE_COLOR    ? GDEXTENSION_VARIANT_TYPE_COLOR : GDEXTENSION_VARIANT_TYPE_RECT2](out, v);
        return;
    }
    case PURR_SHAPE_ENTITY:
    case PURR_SHAPE_LOCAL_ENTITY: {
        int64_t of[2];
        memcpy(of, at, sizeof of);
        gd_ref d;
        gd.new_dictionary(&d, NULL);
        put_int(&d, "birth", of[0]);
        put_int(&d, "lineage", of[1]);
        if (s->kind == PURR_SHAPE_LOCAL_ENTITY) { // This machine's own, which no node of the match is
            gd_variant yes;
            set_bool(&yes, true);
            dictionary_put(&d, "local", &yes);
        }
        gd.from_type[GDEXTENSION_VARIANT_TYPE_DICTIONARY](out, &d);
        gd.destroy[GDEXTENSION_VARIANT_TYPE_DICTIONARY](&d);
        return;
    }
    case PURR_SHAPE_TEXT: set_text(out, held.data ? (const char *)held.data : "", held.size); return;
    case PURR_SHAPE_LIST:
    case PURR_SHAPE_SET:
    case PURR_SHAPE_ARRAY: {
        const purr_view_shape *item = s->item;
        purr_view_list list = {.data = held.data, .count = held.size / item->size, .element_size = item->size};
        if (s->kind == PURR_SHAPE_ARRAY) {
            list.data = at;
            list.count = depth < DECODE_DEPTH ? s->count : 0u;
        } else if (s->kind == PURR_SHAPE_SET) {
            uint32_t count = 0u;
            if (held.size >= 8u) memcpy(&count, held.data, sizeof count);
            list.data = held.data ? held.data + 8u : NULL;
            list.count = held.size >= 8u && count <= (held.size - 8u) / item->size ? count : 0u;
        } else if (packed) {
            const purr_view_field f = {.shape = s};
            const uint32_t k = plain_of(&f);
            if (k != NOT_PLAIN && (k != PLAIN_BOOL || packed == WITH_BOOLS)) {
                set_packed_list(out, k, &list);
                return;
            }
        }
        gd_ref arr;
        gd.new_array(&arr, NULL);
        if (list.count > 0u) array_resize_to(&arr, (int64_t)list.count);
        for (uint32_t i = 0; i < list.count; i++) {
            gd_variant ev;
            decode_shape(schema, pkt, item, list.data + (size_t)i * item->size, depth + 1u, packed, &ev);
            array_put(&arr, (int64_t)i, &ev);
        }
        gd.from_type[GDEXTENSION_VARIANT_TYPE_ARRAY](out, &arr);
        gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&arr);
        return;
    }
    case PURR_SHAPE_MAP: {
        uint32_t count = 0u;
        if (held.size >= 8u) memcpy(&count, held.data, sizeof count);
        const uint64_t values = 8u + (((uint64_t)count * s->item->size + 7u) & ~7ull);
        if (values + (uint64_t)count * s->value->size > held.size) count = 0u;
        gd_ref dict;
        gd.new_dictionary(&dict, NULL);
        for (uint32_t i = 0u; i < count; i++) {
            gd_variant kv, vv;
            decode_shape(schema, pkt, s->item, held.data + 8u + (size_t)i * s->item->size, depth + 1u, packed, &kv);
            decode_shape(schema, pkt, s->value, held.data + (size_t)values + (size_t)i * s->value->size, depth + 1u, packed, &vv);
            dictionary_put_variant(&dict, &kv, &vv);
        }
        gd.from_type[GDEXTENSION_VARIANT_TYPE_DICTIONARY](out, &dict);
        gd.destroy[GDEXTENSION_VARIANT_TYPE_DICTIONARY](&dict);
        return;
    }
    case PURR_SHAPE_STRUCT:
        if (rect_of(s) != GDEXTENSION_VARIANT_TYPE_NIL) {
            float v[6]; // A Rect2i's whole numbers as well: only their bits are carried
            memcpy(v, at, s->size);
            gd.from_type[rect_of(s)](out, v);
            return;
        }
        // Falls through
    case PURR_SHAPE_OPTIONAL:
        decode_type_dict(schema, pkt, at, s->size, &schema->types[s->ref], depth + 1u, packed, out);
        return;
    default: { // A grid, a C library's state: what it is, which is no value of anything
        char what[200];
        const int n = snprintf(what, sizeof what, "<%s: Godot isn't given one>", s->type_name);
        set_text(out, what, n > 0 && (size_t)n < sizeof what ? (size_t)n : 0u);
        return;
    }
    }
}

static void decode_field_variant(const purr_view_schema *schema, const purr_view_packet *pkt, const uint8_t *value,
                                 const uint32_t value_size, const purr_view_field *f, const uint32_t depth, const int packed,
                                 gd_variant *out)
{
    if (f->offset <= value_size && f->size <= value_size - f->offset) decode_shape(schema, pkt, f->shape, value + f->offset, depth, packed, out);
    else gd.variant_new_nil(out);
}

static void decode_type_dict(const purr_view_schema *schema, const purr_view_packet *pkt, const uint8_t *value,
                             const uint32_t value_size, const purr_view_type *t, const uint32_t depth, const int packed,
                             gd_variant *out)
{
    gd_ref d;
    gd.new_dictionary(&d, NULL);
    for (uint32_t i = 0; i < t->field_count; i++) {
        gd_variant v;
        decode_field_variant(schema, pkt, value, value_size, &t->fields[i], depth, packed, &v);
        dictionary_put(&d, t->fields[i].name, &v);
    }
    gd.from_type[GDEXTENSION_VARIANT_TYPE_DICTIONARY](out, &d);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_DICTIONARY](&d);
}

// Writes the elements of an Array that differ from the list's. False for one not known to take them: a read-only one,
// whose Variants aren't side by side, one that was empty, or one with something else in it.
static bool fill_array(gd_ref *array, const uint32_t k, const purr_view_list *list)
{
    const int64_t had = array_size_of(array);
    if (!had && !list->count) return true;
    uint8_t read_only = 0;
    gd.array_is_read_only(array, NULL, &read_only, 0);
    if (!had || read_only || gd.variant_get_type(gd.array_at_const(array, 0)) != plain[k].type) return false;
    if (had != (int64_t)list->count) array_resize_to(array, list->count);
    gd_variant *at = list->count ? gd.array_at(array, 0) : NULL;
    const uint8_t *from = list->data;
    for (uint32_t i = 0; i < list->count; i++, at++, from += plain[k].size) {
        if (is_plain(at, k, from)) continue;
        const GDExtensionVariantType type = gd.variant_get_type(at);
        if (type != plain[k].type && type != GDEXTENSION_VARIANT_TYPE_NIL) return false;
        set_plain(at, k, from); // Over a Variant with nothing to let go of
    }
    return true;
}

// A list written into a node's variable that doesn't hold it already. Any change of a row brings its lists, which are
// seldom what changed, and one that a script of this machine changed is put right. An Array is filled and stays the one
// the script has. False for a variable of another type, which the runner writes.
static bool write_list(const GDExtensionObjectPtr object, const void *const name, const uint32_t k, const purr_view_list *list)
{
    gd_variant held;
    gd.variant_new_nil(&held);
    const GDExtensionConstTypePtr asked[] = {name};
    gd.ptrcall(gd.object_get, object, asked, &held);
    const GDExtensionVariantType type = gd.variant_get_type(&held);
    if (type == GDEXTENSION_VARIANT_TYPE_ARRAY) {
        gd_ref array;
        gd.to_type[GDEXTENSION_VARIANT_TYPE_ARRAY](&array, &held);
        if (!fill_array(&array, k, list)) {
            gd_ref made = array_list(k, list, plain[k].type);
            const GDExtensionConstTypePtr given[] = {&made};
            gd.array_assign(&array, given, NULL, 1);
            gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&made);
        }
        gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&array);
    } else if (type == plain[k].packed) {
        if (!is_packed_list(&held, k, list)) {
            gd_variant made;
            set_packed_list(&made, k, list);
            const GDExtensionConstTypePtr given[] = {name, &made};
            gd.ptrcall(gd.object_set, object, given, NULL);
            gd.variant_destroy(&made);
        }
    }
    gd.variant_destroy(&held);
    return type == GDEXTENSION_VARIANT_TYPE_ARRAY || type == plain[k].packed;
}

// What a worker returned. A mesh's heights are tens of thousands, so a list of numbers is a Packed*Array in one copy, and
// what awaits the worker makes the type it asked for of it (Simulated._made, PurrGodotBridge.FromVariant): `lists` is -1,
// or -2 for C#, which knows a struct's list of bools by its type. Otherwise the value is made an Array, of the Variant
// type `lists` or, for 0, of any.
static void decode_result(const purr_view_schema *schema, const purr_view_packet *pkt, const uint8_t *value,
                          const uint32_t value_size, const purr_view_field *f, const int64_t lists, gd_variant *out)
{
    const uint32_t k = plain_of(f);
    if (k == NOT_PLAIN) {
        decode_field_variant(schema, pkt, value, value_size, f, 0u, lists == -2 ? WITH_BOOLS : 1, out);
        return;
    }
    purr_view_list list = {0};
    if (!purr_view_read_field_list(pkt, value, value_size, f, &list)) list = (purr_view_list){0};
    if (lists < 0) {
        set_packed_list(out, k, &list);
        return;
    }
    gd_ref array = array_list(k, &list, (GDExtensionVariantType)lists);
    gd.from_type[GDEXTENSION_VARIANT_TYPE_ARRAY](out, &array);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&array);
}

static const purr_view_type *component_type(const purr_simulation *self, const int64_t id)
{
    if (!self->schema || id < 0 || id >= (int64_t)self->schema->type_count) return NULL;
    const purr_view_type *t = purr_view_schema_type(self->schema, (uint32_t)id);
    return t && t->kind == PURR_VIEW_TYPE_COMPONENT ? t : NULL;
}

// What the scripts ask of one entity, by the shared index of the packet the embed has now: this frame's, written again
// where a type was asked for the first time. NULL for none
static purr_view_index *asked_packet(purr_simulation *self)
{
    if (!self->embed || !self->schema) return NULL;
    uint32_t size = 0;
    const uint8_t *raw = process.api.view(self->embed, &size);
    if (raw && self->asked.of && raw == self->asked_pkt.bytes && size == self->asked_pkt.size) return &self->asked;
    purr_view_index_open(&self->asked, NULL);
    char err[128];
    // view_step has already looked over the one it had
    if (self->raw_current && raw == self->raw_pkt.bytes && size == self->raw_pkt.size) self->asked_pkt = self->raw_pkt;
    else if (!raw || !purr_view_packet_open(&self->asked_pkt, raw, size, err, sizeof err) || self->asked_pkt.game_hash != self->schema_hash) return NULL;
    if (self->asked.count != self->schema->type_count && !purr_view_index_learn(&self->asked, self->schema->type_count)) return NULL;
    purr_view_index_open(&self->asked, &self->asked_pkt);
    return &self->asked;
}

// A type's value of the entity in a row of it, NULL for none
static const uint8_t *asked_value(const purr_view_index *of, const uint32_t type, const uint32_t entity, uint32_t *size)
{
    const uint32_t at = entity != PURR_PACKET_NONE ? purr_view_index_place(of, type, entity) : PURR_PACKET_NONE;
    const purr_view_section *section = at != PURR_PACKET_NONE ? purr_view_index_section(of, type) : NULL;
    uint32_t row;
    const uint8_t *value;
    if (!section || !purr_view_section_row(section, at, &row, &value)) return NULL;
    *size = section->stride;
    return value;
}

// A component's fields by name: the match's at `value`, then this machine's own
static void asked_fields(const purr_simulation *self, const purr_view_index *of, const purr_view_type *t, const uint32_t entity,
                         const uint8_t *value, uint32_t size, void *out)
{
    gd_ref fields;
    gd.new_dictionary(&fields, NULL);
    while (value) {
        for (uint32_t i = 0; i < t->field_count; i++) {
            gd_variant v;
            decode_field_variant(self->schema, of->of, value, size, &t->fields[i], 0u, WITH_BOOLS, &v);
            dictionary_put(&fields, t->fields[i].name, &v);
        }
        t = t->kind == PURR_VIEW_TYPE_COMPONENT && t->local_type >= 0 ? purr_view_schema_type(self->schema, (uint32_t)t->local_type) : NULL;
        value = t ? asked_value(of, t->id, entity, &size) : NULL;
    }
    gd.from_type[GDEXTENSION_VARIANT_TYPE_DICTIONARY](out, &fields);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_DICTIONARY](&fields);
}

// An entity's component as the frame shows it, NULL where it has none: args are its birth, its lineage and the type
static const uint8_t *asked_component(purr_simulation *self, const void *const *args, const purr_view_index **of, const purr_view_type **t,
                                      uint32_t *entity, uint32_t *size)
{
    *t = component_type(self, variant_int(args[2]));
    purr_view_index *packet = *t ? asked_packet(self) : NULL;
    *of = packet;
    if (!packet) return NULL;
    *entity = purr_view_index_entity(packet, (uint64_t)variant_int(args[0]), (uint64_t)variant_int(args[1]));
    return asked_value(packet, (*t)->id, *entity, size);
}

// What GetComponent<T>() and HasComponent<T>() of plain C# ask (csharp/Api/PurrGodotBridge.Shown.cs): whether an entity
// has a component, its bytes, and its fields by name, the component's local ones too. Nothing where the entity has none.
static void m_shown_has(purr_simulation *self, const void *const *args, void *ret)
{
    const purr_view_index *of;
    const purr_view_type *t;
    uint32_t entity, size;
    set_bool(ret, asked_component(self, args, &of, &t, &entity, &size) != NULL);
}

static void m_shown_bytes(purr_simulation *self, const void *const *args, void *ret)
{
    const purr_view_index *of;
    const purr_view_type *t;
    uint32_t entity, size;
    const uint8_t *value = asked_component(self, args, &of, &t, &entity, &size);
    set_bytes(ret, value, value ? t->size : 0);
}

static void m_shown_fields(purr_simulation *self, const void *const *args, void *ret)
{
    const purr_view_index *of = NULL;
    const purr_view_type *t = NULL;
    uint32_t entity = PURR_PACKET_NONE, size = 0;
    const uint8_t *value = asked_component(self, args, &of, &t, &entity, &size);
    asked_fields(self, of, t, entity, value, size, ret);
}

// How many frames view_step has shown: rows of an older one are not this one's
static void m_frames_shown(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    set_int(ret, (int64_t)self->frames_shown);
}

// Whose rows component_bytes gives, in its order: each one's birth and lineage
static void m_component_entities(purr_simulation *self, const void *const *args, void *ret)
{
    const purr_view_type *t = component_type(self, variant_int(args[0]));
    const purr_view_index *of = t ? asked_packet(self) : NULL;
    const purr_view_section *section = of ? purr_view_index_section(of, t->id) : NULL;
    int64_t count = section ? (int64_t)section->count * 2 : 0, error = 0;
    gd_packed out;
    gd.new_int64s(&out, NULL);
    const GDExtensionConstTypePtr size[] = {&count};
    gd.int64s_resize(&out, size, &error, 1);
    int64_t *at = count && !error ? gd.int64s_at(&out, 0) : NULL;
    for (uint32_t i = 0; at && i < section->count; i++) {
        uint32_t row;
        const uint8_t *value;
        purr_view_entity entity = {0};
        if (purr_view_section_row(section, i, &row, &value)) purr_view_packet_entity(of->of, row, &entity);
        *at++ = (int64_t)entity.birth;
        *at++ = (int64_t)entity.lineage;
    }
    gd.from_type[GDEXTENSION_VARIANT_TYPE_PACKED_INT64_ARRAY](ret, &out);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_INT64_ARRAY](&out);
}

// One field of what the view shows of an entity's component, one of its local fields too: [value], or [] where the entity
// has none. For a machine's own code that asks a match's animator (runtime/animator_shown.gd).
static void m_shown_field(purr_simulation *self, const void *const *args, void *ret)
{
    gd_ref out;
    gd.new_array(&out, NULL);
    const purr_view_type *t = component_type(self, variant_int(args[2]));
    purr_view_index *of = t ? asked_packet(self) : NULL;
    const uint32_t entity = of ? purr_view_index_entity(of, (uint64_t)variant_int(args[0]), (uint64_t)variant_int(args[1])) : PURR_PACKET_NONE;
    char *name = entity != PURR_PACKET_NONE ? variant_text(args[3]) : NULL;
    const purr_view_field *f = name ? purr_view_type_find_field(t, name, NULL) : NULL;
    if (name && !f && t->local_type >= 0) {
        t = purr_view_schema_type(self->schema, (uint32_t)t->local_type);
        f = t ? purr_view_type_find_field(t, name, NULL) : NULL;
    }
    uint32_t size = 0;
    const uint8_t *value = f ? asked_value(of, t->id, entity, &size) : NULL;
    if (value) {
        gd_variant v;
        decode_field_variant(self->schema, of->of, value, size, f, 0u, 1, &v);
        array_resize_to(&out, 1);
        array_put(&out, 0, &v);
    }
    free(name);
    gd.from_type[GDEXTENSION_VARIANT_TYPE_ARRAY](ret, &out);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&out);
}

typedef struct variant_vec {
    gd_variant *data;
    uint32_t count;
    uint32_t cap;
} variant_vec;

static bool variant_vec_reserve(variant_vec *v, const uint32_t extra)
{
    if (extra > UINT32_MAX - v->count) return false;
    const uint32_t need = v->count + extra;
    if (need <= v->cap) return true;
    uint32_t next = v->cap ? v->cap * 2u : 32u;
    while (next < need) {
        if (next > UINT32_MAX / 2u) {
            next = need;
            break;
        }
        next *= 2u;
    }
    gd_variant *p = realloc(v->data, (size_t)next * sizeof *p);
    if (!p) return false;
    v->data = p;
    v->cap = next;
    return true;
}

static void variant_vec_to_array(variant_vec *v, gd_variant *out)
{
    gd_ref arr;
    gd.new_array(&arr, NULL);
    array_resize_to(&arr, (int64_t)v->count);
    for (uint32_t i = 0; i < v->count; i++) array_put(&arr, (int64_t)i, &v->data[i]);
    gd.from_type[GDEXTENSION_VARIANT_TYPE_ARRAY](out, &arr);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&arr);
    free(v->data);
    v->data = NULL;
    v->count = v->cap = 0;
}

// ---------------------------------------------------------------------------
// Which node shows an entity (purr/embed_shown.h)

// What a node is made or found by, the last an entity has: a scene code made, a node of the level's scene, or one under
// another entity's scene. -1 for none; a GodotSource of -2 and below stands for a level itself (_show_level).
static purr_shown_class shown_class(const uint32_t type, const uint32_t node, const uint32_t root)
{
    const bool part = root != UINT32_MAX;
    const uint32_t at = part && root < node ? root : node;
    const uint32_t end = part && root > node ? root + (uint32_t)sizeof(purr_entity) : node + (uint32_t)sizeof(int32_t);
    return (purr_shown_class){.type = type, .absent = true, .absent_at = node, .rooted = part, .root_at = part ? root : 0u,
                              .as_at = at, .as_size = (uint8_t)(end - at)};
}

// Says what the nodes are shown by and what is read of them, once for a schema and what's watched
static bool follow(purr_simulation *self)
{
    if (self->follows) return true;
    if (!self->showing) self->showing = purr_shown_new();
    purr_shown_class *classes = calloc(SHOWN_COUNT + 5u + 2u * ((size_t)self->watched_count + self->watched_singleton_count), sizeof *classes);
    if (!self->showing || !classes) {
        free(classes);
        return false;
    }
    uint32_t count = 0;
    if (self->t_godot_scene != UINT32_MAX && self->f_scene_id != UINT32_MAX) {
        self->shown_by[count] = SHOWN_SCENE;
        classes[count++] = shown_class(self->t_godot_scene, self->f_scene_id, UINT32_MAX);
    }
    if (self->t_godot_source != UINT32_MAX && self->f_source_node != UINT32_MAX) {
        self->shown_by[count] = SHOWN_SOURCE;
        classes[count++] = shown_class(self->t_godot_source, self->f_source_node, UINT32_MAX);
    }
    if (self->t_godot_part != UINT32_MAX && self->f_part_node != UINT32_MAX) {
        self->shown_by[count] = SHOWN_PART;
        classes[count++] = shown_class(self->t_godot_part, self->f_part_node, self->f_part_root);
    }
    const uint32_t read[] = {self->t_box3d_body, self->t_box2d_body, self->t_transform, self->t_wheel_local, self->t_kept,
                             self->f_anim_pose ? self->t_animated_local : UINT32_MAX};
    for (size_t i = 0; i < sizeof read / sizeof *read; i++)
        if (read[i] != UINT32_MAX) classes[count++] = (purr_shown_class){.type = read[i], .part = true};
    for (uint32_t i = 0; i < self->watched_count + self->watched_singleton_count; i++) {
        const uint32_t type = i < self->watched_count ? self->watched_types[i] : self->watched_singletons[i - self->watched_count];
        const purr_view_type *t = purr_view_schema_type(self->schema, type);
        if (!t) continue;
        classes[count++] = (purr_shown_class){.type = type, .part = true};
        if (t->local_type >= 0) classes[count++] = (purr_shown_class){.type = (uint32_t)t->local_type, .part = true};
    }
    self->follows = purr_shown_follow(self->showing, self->schema, classes, count, PURR_SHOWN_LOCAL);
    free(classes);
    return self->follows;
}

// What a slot's entity is shown as
typedef struct shown_as {
    int32_t source, scene, part;
} shown_as;

static shown_as read_as(const purr_simulation *self, const purr_shown_changes *now, const uint32_t slot)
{
    shown_as is = {.source = -1, .scene = -1, .part = -1};
    const uint8_t by = self->shown_by[now->shown[slot].class_index], *as = now->as[slot];
    if (by == SHOWN_PART) {
        const uint32_t at = self->f_part_root < self->f_part_node ? self->f_part_root : self->f_part_node;
        memcpy(&is.part, as + self->f_part_node - at, sizeof is.part);
        return is;
    }
    if (by == SHOWN_SCENE) {
        memcpy(&is.scene, as, sizeof is.scene);
        return is;
    }
    memcpy(&is.source, as, sizeof is.source);
    const uint8_t *scene = self->t_godot_scene == UINT32_MAX ? NULL : purr_shown_value(self->showing, self->t_godot_scene, slot);
    if (scene) memcpy(&is.scene, scene + self->f_scene_id, sizeof is.scene);
    return is;
}

// It stands for a level, and has no node of its own
static bool is_level(const purr_simulation *self, const purr_shown_changes *now, const uint32_t slot)
{
    const uint32_t which = now->shown[slot].class_index; // None, of one that went as a hot reload took its class out
    return which != PURR_PACKET_NONE && self->shown_by[which] == SHOWN_SOURCE && read_as(self, now, slot).source < -1;
}

// -1 for an entity without a node
static int32_t slot_of(const purr_simulation *self, const uint64_t birth, const uint64_t lineage)
{
    const uint32_t slot = purr_shown_slot(self->showing, birth, lineage);
    return slot == PURR_PACKET_NONE || is_level(self, &self->now, slot) ? -1 : (int32_t)slot;
}

// ---------------------------------------------------------------------------
// Nodes placed and written by the extension (_show_here). The runner says once, as it binds a slot, which node it is
// and how that is placed (_bind_node) and whose fields are GDScript's (_bind_script). Rows that change then stay
// here, by their place in the packet, until the runner's turn for them comes: _place, then _write_fields. Nothing of
// a row passes through GDScript. Without _show_here, view_step hands every row out, as the web's adapter does.
// The same as purr_runner.gd's own placing (_apply_step), which the web uses: Godot's own calls, in the same order,
// with the same arithmetic.

typedef struct gd_transform3 { float rows[3][3], origin[3]; } gd_transform3; // Transform3D, its basis by rows
typedef struct gd_transform2 { float columns[3][2]; } gd_transform2;         // Transform2D: x, y, origin
_Static_assert(sizeof(gd_transform3) == 48 && sizeof(gd_transform2) == 24, "Godot's transforms with 32-bit floats");

enum { NODE_WORLD, NODE_UNDER, NODE_FOLLOWS }; // _bind_node's `how`
#define NODE_BODY_UNDER 4                      // ...with this for a body under another of the match's nodes

// `gd_transform3 a * b`, as Godot multiplies them
static gd_transform3 transform3_times(const gd_transform3 *a, const gd_transform3 *b)
{
    gd_transform3 out;
    for (int i = 0; i < 3; i++) {
        const float *r = a->rows[i];
        out.origin[i] = r[0] * b->origin[0] + r[1] * b->origin[1] + r[2] * b->origin[2] + a->origin[i];
        for (int j = 0; j < 3; j++)
            out.rows[i][j] = b->rows[0][j] * r[0] + b->rows[1][j] * r[1] + b->rows[2][j] * r[2];
    }
    return out;
}

static gd_transform2 transform2_times(const gd_transform2 *a, const gd_transform2 *b)
{
    gd_transform2 out;
    for (int c = 0; c < 3; c++) {
        for (int i = 0; i < 2; i++) {
            out.columns[c][i] = a->columns[0][i] * b->columns[c][0] + a->columns[1][i] * b->columns[c][1];
            if (c == 2) out.columns[c][i] += a->columns[2][i];
        }
    }
    return out;
}

static gd_transform3 transform3_of(const float at[3], const float q[4], const float scale[3])
{
    const float s = 2.0f / (q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    const float xs = q[0] * s, ys = q[1] * s, zs = q[2] * s;
    const float wx = q[3] * xs, wy = q[3] * ys, wz = q[3] * zs;
    const float xx = q[0] * xs, xy = q[0] * ys, xz = q[0] * zs;
    const float yy = q[1] * ys, yz = q[1] * zs, zz = q[2] * zs;
    gd_transform3 out = {
        {{1.0f - (yy + zz), xy - wz, xz + wy}, {xy + wz, 1.0f - (xx + zz), yz - wx}, {xz - wy, yz + wx, 1.0f - (xx + yy)}},
        {0.0f, 0.0f, 0.0f},
    };
    const gd_transform3 scaled = {{{scale[0], 0.0f, 0.0f}, {0.0f, scale[1], 0.0f}, {0.0f, 0.0f, scale[2]}}, {0.0f, 0.0f, 0.0f}};
    out = transform3_times(&out, &scaled);
    memcpy(out.origin, at, sizeof out.origin);
    return out;
}

static gd_transform2 transform2_of(const double angle, const float scale[2], const float at[2])
{
    const double skew = 0.0;
    const GDExtensionConstTypePtr args[] = {&angle, scale, &skew, at};
    gd_transform2 out;
    gd.new_transform2(&out, args);
    return out;
}

// Basis.get_scale(): each column's length, all negative for a mirrored one
static void transform3_scale(const gd_transform3 *t, float scale[3])
{
    const float (*r)[3] = t->rows;
    const float det = r[0][0] * (r[1][1] * r[2][2] - r[2][1] * r[1][2]) - r[1][0] * (r[0][1] * r[2][2] - r[2][1] * r[0][2])
                      + r[2][0] * (r[0][1] * r[1][2] - r[1][1] * r[0][2]);
    const float sign = det > 0.0f ? 1.0f : det < 0.0f ? -1.0f : 0.0f;
    for (int j = 0; j < 3; j++) scale[j] = sign * sqrtf(r[0][j] * r[0][j] + r[1][j] * r[1][j] + r[2][j] * r[2][j]);
}

static void node_transform(const uint8_t space, const GDExtensionObjectPtr node, void *out)
{
    gd.ptrcall(space == 3u ? gd.node3_global : gd.node2_global, node, NULL, out);
}

static void node_put(const uint8_t space, const GDExtensionObjectPtr node, const void *transform, const bool local)
{
    const GDExtensionConstTypePtr args[] = {transform};
    gd.ptrcall(space == 3u ? (local ? gd.node3_set_local : gd.node3_set_global)
                           : (local ? gd.node2_set_local : gd.node2_set_global), node, args, NULL);
}

static shown_node *shown_of(const purr_simulation *self, const int32_t slot)
{
    return slot >= 0 && (uint32_t)slot < self->nodes_cap ? &self->nodes[slot] : NULL;
}

// A pose is kept only while its node is bound. The last takes its place, so the order is made again.
static void forget_pose(purr_simulation *self, shown_node *node)
{
    if (node->pose < 0) return;
    const int32_t last = (int32_t)--self->pose_count;
    if (node->pose != last) {
        self->poses[node->pose] = self->poses[last];
        self->nodes[self->poses[last].slot].pose = node->pose;
    }
    node->pose = -1;
    self->poses_sorted = false;
}

static void unbind_node(purr_simulation *self, const int32_t slot)
{
    shown_node *node = shown_of(self, slot);
    if (!node) return;
    forget_pose(self, node);
    free(node->components);
    *node = (shown_node){.pose = -1};
}

static void unbind_nodes(purr_simulation *self)
{
    for (uint32_t i = 0; i < self->nodes_cap; i++) free(self->nodes[i].components);
    free(self->nodes);
    self->nodes = NULL;
    self->nodes_cap = 0;
    self->pose_count = 0;
    self->moved_count = self->changed_count = 0;
}

static void m_show_here(purr_simulation *self, const void *const *args, void *ret)
{
    self->show_here = variant_bool(args[0]) && gd.ptrcall && gd.object_of && gd.new_transform2 && gd.object_set
                      && gd.node_parent && gd.node3_global && gd.node3_set_global && gd.node3_set_local && gd.node2_global
                      && gd.node2_set_global && gd.node2_set_local && gd.node2_scale;
    set_bool(ret, self->show_here);
}

// The slot's node was freed, and not by the runner: its entity comes again with the next view_step (purr_shown_let_go)
static void m_let_go(purr_simulation *self, const void *const *args, void *ret)
{
    gd.variant_new_nil(ret);
    purr_shown_let_go(self->showing, (uint32_t)variant_int(args[0]));
}

// Whether what the next view_step shows is of another build than what is shown now
static void m_rebuilt(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    uint32_t size = 0;
    uint64_t hash = self->schema_hash;
    const uint8_t *raw = self->embed && self->showing && self->schema ? process.api.view(self->embed, &size) : NULL;
    if (raw && size >= PURR_PACKET_HEADER) memcpy(&hash, raw + 8, sizeof hash);
    set_bool(ret, hash != self->schema_hash);
}

// Before that view_step: which number a scene or a part of one had, and which it has in that build, one pair after
// another in the order of those it had. What is shown stays the nodes it is (purr_shown_renumber)
static void m_renumber(purr_simulation *self, const void *const *args, void *ret)
{
    gd.variant_new_nil(ret);
    const uint32_t types[] = {self->t_godot_scene, self->t_godot_part};
    for (int i = 0; i < 2; i++) {
        gd_packed pairs;
        gd.to_type[GDEXTENSION_VARIANT_TYPE_PACKED_INT32_ARRAY](&pairs, (GDExtensionVariantPtr)args[i]);
        const int64_t count = packed_size(gd.int32s_size, &pairs) / 2;
        if (count > 0 && types[i] != UINT32_MAX)
            purr_shown_renumber(self->showing, types[i], (const int32_t (*)[2])(const void *)gd.int32s_at_const(&pairs, 0), (uint32_t)count);
        gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_INT32_ARRAY](&pairs);
    }
}

// slot, node (its instance id, 0 for none), space (3, 2, or 0 for one that isn't placed), how (NODE_*), parent (UNDER: the
// node's instance id; FOLLOWS: the slot), order (parts first, each parent before its children), scale (a body's, not
// finite where the node's own is read)
static void m_bind_node(purr_simulation *self, const void *const *args, void *ret)
{
    gd.variant_new_nil(ret);
    const int64_t slot = variant_int(args[0]);
    if (slot < 0 || slot >= INT32_MAX) return;
    if ((uint64_t)slot >= self->nodes_cap) {
        uint32_t cap = self->nodes_cap ? self->nodes_cap : 64u;
        while (cap <= (uint64_t)slot) cap *= 2u;
        shown_node *p = realloc(self->nodes, (size_t)cap * sizeof *p);
        if (!p) return;
        for (uint32_t i = self->nodes_cap; i < cap; i++) p[i] = (shown_node){.pose = -1};
        self->nodes = p;
        self->nodes_cap = cap;
    }
    shown_node *node = &self->nodes[slot];
    forget_pose(self, node);
    node->id = (uint64_t)variant_int(args[1]);
    node->space = (uint8_t)variant_int(args[2]);
    node->how = (uint8_t)variant_int(args[3]);
    node->parent = (uint64_t)variant_int(args[4]);
    node->order = (int32_t)variant_int(args[5]);
    gd_vec3 scale;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_VECTOR3](&scale, (GDExtensionVariantPtr)args[6]);
    memcpy(node->scale, &scale, sizeof node->scale);
}

static uint32_t class_number(purr_simulation *self, const char *name)
{
    for (uint32_t i = 0; i < self->class_count; i++) {
        if (strcmp(self->class_names[i], name) == 0) return i;
    }
    char **names = realloc(self->class_names, ((size_t)self->class_count + 1u) * sizeof *names);
    if (!names) return UINT32_MAX;
    self->class_names = names;
    const size_t size = strlen(name) + 1u;
    char *copy = malloc(size);
    if (!copy) return UINT32_MAX;
    memcpy(copy, name, size);
    names[self->class_count] = copy;
    return self->class_count++;
}

// slot, the node whose GDScript has the slot's fields (0 where it is C#'s), and its SimulatedComponent children as
// [class, instance id (0 for a C# one), ...]
static void m_bind_script(purr_simulation *self, const void *const *args, void *ret)
{
    gd.variant_new_nil(ret);
    shown_node *node = shown_of(self, (int32_t)variant_int(args[0]));
    if (!node) return;
    node->script = (uint64_t)variant_int(args[1]);
    free(node->components);
    node->components = NULL;
    node->component_count = 0;
    gd_ref list;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_ARRAY](&list, (GDExtensionVariantPtr)args[2]);
    const int64_t count = array_size_of(&list) / 2;
    if (count > 0) node->components = calloc((size_t)count, sizeof *node->components);
    for (int64_t i = 0; node->components && i < count; i++) {
        char *name = variant_text(gd.array_at_const(&list, i * 2));
        if (!name) continue;
        node->components[node->component_count++] = (shown_component){
            .name = class_number(self, name), .id = (uint64_t)variant_int(gd.array_at_const(&list, i * 2 + 1)),
        };
        free(name);
    }
    gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&list);
}

// A row that changed, kept until _place
static void hold_moved(purr_simulation *self, const int32_t slot, const uint8_t *value, const uint32_t stride, const uint8_t kind)
{
    if (self->moved_count == self->moved_cap) {
        const uint32_t cap = self->moved_cap ? self->moved_cap * 2u : 64u;
        moved_row *p = realloc(self->moved, (size_t)cap * sizeof *p);
        if (!p) return;
        self->moved = p;
        self->moved_cap = cap;
    }
    self->moved_stride[kind] = stride;
    self->moved[self->moved_count++] = (moved_row){.value = value, .slot = slot, .kind = kind};
}

static void hold_pose(purr_simulation *self, const int32_t slot, const bool in_world, const void *place, const size_t size)
{
    shown_node *node = &self->nodes[slot];
    if (node->pose < 0) {
        if (self->pose_count == self->pose_cap) {
            const uint32_t cap = self->pose_cap ? self->pose_cap * 2u : 32u;
            shown_pose *p = realloc(self->poses, (size_t)cap * sizeof *p);
            if (!p) return;
            self->poses = p;
            self->pose_cap = cap;
        }
        node->pose = (int32_t)self->pose_count++;
        self->poses[node->pose].slot = slot;
        self->poses[node->pose].order = node->order;
        self->poses_sorted = false;
    }
    shown_pose *pose = &self->poses[node->pose];
    pose->in_world = in_world;
    memcpy(&pose->place, place, size);
}

static int by_order(const void *a, const void *b)
{
    const shown_pose *x = a, *y = b;
    if (x->order != y->order) return x->order < y->order ? -1 : 1;
    return (x->slot > y->slot) - (x->slot < y->slot);
}

// Those under another, each after what it's under: moving that one moved its node
static void apply_poses(purr_simulation *self)
{
    if (!self->poses_sorted) {
        qsort(self->poses, self->pose_count, sizeof *self->poses, by_order);
        for (uint32_t i = 0; i < self->pose_count; i++) self->nodes[self->poses[i].slot].pose = (int32_t)i;
        self->poses_sorted = true;
    }
    for (uint32_t i = 0; i < self->pose_count; i++) {
        const shown_pose *pose = &self->poses[i];
        const shown_node *node = &self->nodes[pose->slot];
        const GDExtensionObjectPtr child = gd.object_of(node->id);
        if (!child) continue;
        if (pose->in_world) {
            if (isfinite(node->scale[0])) {
                node_put(node->space, child, &pose->place, false);
            } else if (node->space == 3u) { // Its node's own scale, now that what it's under has its
                gd_transform3 now;
                float scale[3];
                node_transform(3u, child, &now);
                transform3_scale(&now, scale);
                if (scale[0] * scale[1] * scale[2] == 0.0f) continue; // Under one of no size it has no place of its own
                const gd_transform3 size = {{{scale[0], 0.0f, 0.0f}, {0.0f, scale[1], 0.0f}, {0.0f, 0.0f, scale[2]}}, {0.0f, 0.0f, 0.0f}};
                now = transform3_times((const gd_transform3 *)&pose->place, &size);
                node_put(3u, child, &now, false);
            } else {
                float scale[2];
                gd.ptrcall(gd.node2_scale, child, NULL, scale);
                if (scale[0] * scale[1] == 0.0f) continue;
                const float at[2] = {0.0f, 0.0f};
                const gd_transform2 size = transform2_of(0.0, scale, at);
                const gd_transform2 now = transform2_times((const gd_transform2 *)&pose->place, &size);
                node_put(2u, child, &now, false);
            }
            continue;
        }
        const GDExtensionObjectPtr parent = gd.object_of(node->parent);
        if (!parent) continue;
        if (node->space == 3u) {
            gd_transform3 under;
            node_transform(3u, parent, &under);
            under = transform3_times(&under, (const gd_transform3 *)&pose->place);
            node_put(3u, child, &under, false);
        } else {
            gd_transform2 under;
            node_transform(2u, parent, &under);
            under = transform2_times(&under, (const gd_transform2 *)&pose->place);
            node_put(2u, child, &under, false);
        }
    }
}

// The match's child of another, moved under it in Godot's tree too, or placed as if it were
static void place_following(const purr_simulation *self, const shown_node *node, const GDExtensionObjectPtr object,
                            const void *local)
{
    const shown_node *up = shown_of(self, (int32_t)node->parent);
    const GDExtensionObjectPtr parent = up && up->id ? gd.object_of(up->id) : NULL;
    if (!parent) {
        node_put(node->space, object, local, false);
        return;
    }
    GDExtensionObjectPtr above = NULL;
    gd.ptrcall(gd.node_parent, object, NULL, &above);
    if (above == parent) {
        node_put(node->space, object, local, true);
    } else if (up->space != node->space) {
        node_put(node->space, object, local, false);
    } else if (node->space == 3u) {
        gd_transform3 world;
        node_transform(3u, parent, &world);
        world = transform3_times(&world, local);
        node_put(3u, object, &world, false);
    } else {
        gd_transform2 world;
        node_transform(2u, parent, &world);
        world = transform2_times(&world, local);
        node_put(2u, object, &world, false);
    }
}

static void place_row(purr_simulation *self, const moved_row *row)
{
    const shown_node *node = shown_of(self, row->slot);
    if (!node || !node->id || !node->space) return;
    if (row->kind != MOVED_TRANSFORM && node->space != (row->kind == MOVED_BODY3 ? 3u : 2u)) return;
    const GDExtensionObjectPtr object = gd.object_of(node->id);
    if (!object) return;
    const uint8_t *value = row->value;
    if (row->kind == MOVED_BODY3) {
        float at[3], turn[4], scale[3];
        memcpy(at, value + self->f_b3_pos, sizeof at);
        memcpy(turn, value + self->f_b3_rot, sizeof turn);
        memcpy(scale, node->scale, sizeof scale);
        if (!isfinite(scale[0]) && node->how & NODE_BODY_UNDER) { // (apply_poses gives it one)
            scale[0] = scale[1] = scale[2] = 1.0f;
        } else if (!isfinite(scale[0])) {
            gd_transform3 now;
            node_transform(3u, object, &now);
            transform3_scale(&now, scale);
        }
        const gd_transform3 place = transform3_of(at, turn, scale);
        if (node->how & NODE_BODY_UNDER) hold_pose(self, row->slot, true, &place, sizeof place);
        else node_put(3u, object, &place, false);
        return;
    }
    if (row->kind == MOVED_BODY2) {
        float at[2], angle, scale[2] = {node->scale[0], node->scale[1]};
        memcpy(at, value + self->f_b2_pos, sizeof at);
        memcpy(&angle, value + self->f_b2_angle, sizeof angle);
        if (!isfinite(scale[0]) && node->how & NODE_BODY_UNDER) scale[0] = scale[1] = 1.0f;
        else if (!isfinite(scale[0])) gd.ptrcall(gd.node2_scale, object, NULL, scale);
        const gd_transform2 place = transform2_of((double)angle, scale, at);
        if (node->how & NODE_BODY_UNDER) hold_pose(self, row->slot, true, &place, sizeof place);
        else node_put(2u, object, &place, false);
        return;
    }
    float at[3], turn[4], scale[3];
    memcpy(at, value + self->f_tr_pos, sizeof at);
    memcpy(turn, value + self->f_tr_rot, sizeof turn);
    memcpy(scale, value + self->f_tr_scale, sizeof scale);
    union { gd_transform3 three; gd_transform2 two; } place;
    if (node->space == 3u) {
        place.three = transform3_of(at, turn, scale);
    } else {
        const float size[2] = {scale[0] != 0.0f ? scale[0] : 1.0f, scale[1] != 0.0f ? scale[1] : 1.0f};
        place.two = transform2_of(2.0 * atan2((double)turn[2], (double)turn[3]), size, at);
    }
    switch (node->how & 3u) {
    case NODE_UNDER: hold_pose(self, row->slot, false, &place, node->space == 3u ? sizeof place.three : sizeof place.two); break;
    case NODE_FOLLOWS: place_following(self, node, object, &place); break;
    default: node_put(node->space, object, &place, false); break;
    }
}

// Whether the packet's rows hold the fields place_row reads
static bool moved_fits(const purr_simulation *self, const uint8_t kind)
{
    const uint32_t stride = self->moved_stride[kind];
    const uint32_t ends[3][3] = {
        [MOVED_BODY3] = {self->f_b3_pos + 12u, self->f_b3_rot + 16u, 0u},
        [MOVED_BODY2] = {self->f_b2_pos + 8u, self->f_b2_angle + 4u, 0u},
        [MOVED_TRANSFORM] = {self->f_tr_pos + 12u, self->f_tr_rot + 16u, self->f_tr_scale + 12u},
    };
    return ends[kind][0] <= stride && ends[kind][1] <= stride && ends[kind][2] <= stride;
}

// Places every node whose row changed since the last frame, and then those under another where anything moved (`moved`:
// something came, too).
static void m_place(purr_simulation *self, const void *const *args, void *ret)
{
    gd.variant_new_nil(ret);
    const bool moved = variant_bool(args[0]) || self->moved_count > 0u;
    bool fits[3];
    for (uint8_t kind = 0; kind < 3u; kind++) fits[kind] = moved_fits(self, kind);
    self->busy++; // A node can be told of its transform at once (set_notify_local_transform)
    for (uint32_t i = 0; i < self->moved_count; i++) {
        if (fits[self->moved[i].kind]) place_row(self, &self->moved[i]);
    }
    self->moved_count = 0;
    if (moved && self->pose_count) apply_poses(self);
    let_go(self);
}

// The watched components' fields in order, [class, field, ...]: a component's, then its local companion's
static void watched_field_names(const purr_simulation *self, variant_vec *names)
{
    for (uint32_t i = 0; self->schema && i < self->watched_count; i++) {
        const purr_view_type *owner = purr_view_schema_type(self->schema, self->watched_types[i]);
        if (!owner) continue;
        const purr_view_type *types[] = {owner, owner->local_type < 0 ? NULL :
            purr_view_schema_type(self->schema, (uint32_t)owner->local_type)};
        for (size_t j = 0; j < 2 && types[j]; j++) {
            for (uint32_t f = 0; f < types[j]->field_count; f++) {
                if (!variant_vec_reserve(names, 2u)) return;
                set_text(&names->data[names->count++], owner->name, strlen(owner->name));
                set_text(&names->data[names->count++], types[j]->fields[f].name, strlen(types[j]->fields[f].name));
            }
        }
    }
}

// C# binds names in watch order once, including companion local fields. A new schema or
// selection disables packing until the runner takes the new table. Other hosts keep named writes.
static void m_pack_fields(purr_simulation *self, const void *const *args, void *ret)
{
    self->pack_fields = self->schema && variant_bool(args[0]);
    variant_vec names = {0};
    if (self->pack_fields) watched_field_names(self, &names);
    variant_vec_to_array(&names, ret);
}

static void m_field_names(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    variant_vec names = {0};
    watched_field_names(self, &names);
    variant_vec_to_array(&names, ret);
}

static void forget_own_fields(purr_simulation *self)
{
    for (uint32_t i = 0; i < self->own_field_count; i++) {
        if (self->own_fields[i].name) gd.destroy[GDEXTENSION_VARIANT_TYPE_STRING_NAME](&self->own_fields[i].name);
    }
    free(self->own_fields);
    self->own_fields = NULL;
    self->own_field_count = 0;
    self->own_fields_new = true;
}

// Which of _field_names' fields the extension writes in GDScript itself: a byte each, 1 for one it does. One whose
// variable holds an object is the runner's, and so is a map, a struct, an entity or a list of anything but plain values
// whatever is said here.
static void m_own_fields(purr_simulation *self, const void *const *args, void *ret)
{
    gd.variant_new_nil(ret);
    forget_own_fields(self);
    gd_packed flags;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](&flags, (GDExtensionVariantPtr)args[0]);
    const int64_t count = packed_size(gd.bytes_size, &flags);
    if (self->show_here && count > 0 && count < INT32_MAX) self->own_fields = calloc((size_t)count, sizeof *self->own_fields);
    if (self->own_fields) {
        const uint8_t *own = gd.bytes_at_const(&flags, 0);
        self->own_field_count = (uint32_t)count;
        uint32_t at = 0;
        for (uint32_t i = 0; i < self->watched_count; i++) {
            const purr_view_type *owner = purr_view_schema_type(self->schema, self->watched_types[i]);
            if (!owner) continue;
            const purr_view_type *types[] = {owner, owner->local_type < 0 ? NULL :
                purr_view_schema_type(self->schema, (uint32_t)owner->local_type)};
            for (size_t j = 0; j < 2 && types[j]; j++) {
                for (uint32_t f = 0; f < types[j]->field_count && at < self->own_field_count; f++, at++) {
                    const purr_view_field *field = &types[j]->fields[f];
                    const purr_view_field_kind kind = field->kind;
                    const uint32_t list = plain_of(field);
                    const bool written = kind == PURR_VIEW_FIELD_LIST ? list != NOT_PLAIN && gd.object_get
                        : kind != PURR_VIEW_FIELD_MAP && kind != PURR_VIEW_FIELD_GRID && kind != PURR_VIEW_FIELD_STRUCT
                          && kind != PURR_VIEW_FIELD_ENTITY;
                    if (own[at] && written) self->own_fields[at] = (own_field){.name = string_name(field->name).p, .plain = list};
                }
            }
        }
    }
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](&flags);
}

static void push_named_field(purr_simulation *self, const purr_view_packet *pkt, const char *owner, const int32_t slot,
                             const changed_row *row, const purr_view_field *f, variant_vec *out)
{
    if (!variant_vec_reserve(out, 4u)) return;
    set_int(&out->data[out->count++], (int64_t)slot);
    set_string_name(&out->data[out->count++], owner);
    set_string_name(&out->data[out->count++], f->name);
    decode_field_variant(self->schema, pkt, row->value, row->stride, f, 0u, f->kind == PURR_VIEW_FIELD_LIST, &out->data[out->count++]);
}

static void hold_changed(purr_simulation *self, const changed_row *row)
{
    if (self->changed_count == self->changed_cap) {
        const uint32_t cap = self->changed_cap ? self->changed_cap * 2u : 64u;
        changed_row *p = realloc(self->changed, (size_t)cap * sizeof *p);
        if (!p) return;
        self->changed = p;
        self->changed_cap = cap;
    }
    self->changed[self->changed_count++] = *row;
}

// Whether a changed row's field is said. A text and what holds others comes with any change of its row: a script of this
// machine can have changed the one the node has, which is put right by that
static bool field_changed(const purr_simulation *self, const changed_row *row, const purr_view_field *f, const uint32_t at)
{
    if (f->kind == PURR_VIEW_FIELD_TEXT || f->kind == PURR_VIEW_FIELD_LIST || f->kind == PURR_VIEW_FIELD_MAP
        || f->kind == PURR_VIEW_FIELD_GRID || f->kind == PURR_VIEW_FIELD_STRUCT) {
        return true;
    }
    return purr_shown_field_changed(self->showing, self->schema, row->type, at, row->value, row->before, row->stride);
}

// Writes the changed fields the extension writes itself (_own_fields), and gives back the rest as view_step's [17] has
// them: [slot, class, field, value, ...]
static void m_write_fields(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    variant_vec rest = {0};
    const purr_view_packet *pkt = self->changed_count ? purr_shown_packet(self->showing) : NULL;
    const purr_view_type *owner = NULL;
    uint32_t name = UINT32_MAX;
    for (uint32_t i = 0; pkt && i < self->changed_count; i++) {
        const changed_row *c = &self->changed[i];
        const purr_view_type *type = purr_view_schema_type(self->schema, c->type);
        if (!type || self->schema_hash != pkt->game_hash) break;
        if (!owner || c->owner != owner->id) {
            owner = purr_view_schema_type(self->schema, c->owner);
            if (!owner) break;
            name = class_number(self, owner->name);
        }
        const shown_node *node = shown_of(self, c->slot);
        uint64_t id = node ? node->script : 0u;
        for (uint32_t k = 0; node && k < node->component_count; k++) {
            if (node->components[k].name == name) id = node->components[k].id;
        }
        const GDExtensionObjectPtr object = id ? gd.object_of(id) : NULL;
        for (uint32_t f = 0; f < type->field_count; f++) {
            const purr_view_field *field = &type->fields[f];
            if (!field_changed(self, c, field, f)) continue;
            const uint32_t at = c->first + f;
            if (!id || self->own_fields_new || at >= self->own_field_count || !self->own_fields[at].name) {
                push_named_field(self, pkt, owner->name, c->slot, c, field, &rest);
                continue;
            }
            if (!object) continue; // The game freed it
            const own_field *own = &self->own_fields[at];
            if (own->plain != NOT_PLAIN) {
                purr_view_list list = {0};
                if (!purr_view_read_field_list(pkt, c->value, c->stride, field, &list)) list = (purr_view_list){0};
                if (!write_list(object, &own->name, own->plain, &list)) {
                    push_named_field(self, pkt, owner->name, c->slot, c, field, &rest);
                }
                continue;
            }
            gd_variant value;
            decode_field_variant(self->schema, pkt, c->value, c->stride, field, 0u, false, &value);
            const GDExtensionConstTypePtr set[] = {&own->name, &value};
            gd.ptrcall(gd.object_set, object, set, NULL);
            gd.variant_destroy(&value);
        }
    }
    self->changed_count = 0;
    variant_vec_to_array(&rest, ret);
}

// ---------------------------------------------------------------------------
// The nodes the runner has bound, in the order the scene tree has them: what a walk of the whole tree finds
// (Simulated.find_all, Match.FindAll), by going up from each of them and never past a node that has none of them under it.

#define NO_NODE UINT32_MAX

typedef struct tree_node {
    GDExtensionObjectPtr object;
    uint32_t parent;       // NO_NODE for one with none
    uint32_t first, count; // Its children, in tree_order.children
    int32_t index;         // Among its parent's children
    uint32_t given;        // Its place among the nodes asked about, NO_NODE for one only on the way up
} tree_node;

typedef struct tree_child {
    int32_t index;
    uint32_t node;
} tree_child;

typedef struct tree_order {
    tree_node *nodes;
    uint32_t count, cap;
    uint32_t *table, table_cap; // By object: its place in `nodes`, plus 1
    tree_child *children;
    uint32_t *stack;
} tree_order;

static uint32_t hash_object(const GDExtensionObjectPtr object)
{
    const uint64_t h = (uint64_t)(uintptr_t)object * UINT64_C(0x9E3779B97F4A7C15);
    return (uint32_t)(h >> 32);
}

static uint32_t tree_find(const tree_order *o, const GDExtensionObjectPtr object)
{
    if (!o->table_cap) return NO_NODE;
    const uint32_t mask = o->table_cap - 1u;
    for (uint32_t at = hash_object(object) & mask;; at = (at + 1u) & mask) {
        if (!o->table[at]) return NO_NODE;
        if (o->nodes[o->table[at] - 1u].object == object) return o->table[at] - 1u;
    }
}

static uint32_t tree_put(tree_order *o, const GDExtensionObjectPtr object)
{
    if (o->count == o->cap) {
        const uint32_t cap = o->cap ? o->cap * 2u : 256u;
        tree_node *nodes = realloc(o->nodes, (size_t)cap * sizeof *nodes);
        if (!nodes) return NO_NODE;
        o->nodes = nodes;
        o->cap = cap;
    }
    if ((o->count + 1u) * 2u > o->table_cap) {
        const uint32_t cap = o->table_cap ? o->table_cap * 2u : 512u;
        uint32_t *table = calloc(cap, sizeof *table);
        if (!table) return NO_NODE;
        for (uint32_t i = 0; i < o->count; i++) {
            uint32_t at = hash_object(o->nodes[i].object) & (cap - 1u);
            while (table[at]) at = (at + 1u) & (cap - 1u);
            table[at] = i + 1u;
        }
        free(o->table);
        o->table = table;
        o->table_cap = cap;
    }
    o->nodes[o->count] = (tree_node){.object = object, .parent = NO_NODE, .given = NO_NODE};
    uint32_t at = hash_object(object) & (o->table_cap - 1u);
    while (o->table[at]) at = (at + 1u) & (o->table_cap - 1u);
    o->table[at] = ++o->count;
    return o->count - 1u;
}

static int64_t node_number(const GDExtensionMethodBindPtr method, const GDExtensionObjectPtr node, const bool with_internal)
{
    const GDExtensionBool with = with_internal;
    const GDExtensionConstTypePtr args[] = {&with};
    int64_t said = 0;
    gd.ptrcall(method, node, args, &said);
    return said;
}

static bool tree_add(tree_order *o, GDExtensionObjectPtr object, const uint32_t given)
{
    uint32_t below = NO_NODE;
    while (object) {
        uint32_t at = tree_find(o, object);
        const bool met = at != NO_NODE;
        if (!met && (at = tree_put(o, object)) == NO_NODE) return false;
        if (below != NO_NODE) o->nodes[below].parent = at;
        else if (o->nodes[at].given == NO_NODE) o->nodes[at].given = given;
        if (met) return true;
        GDExtensionObjectPtr parent = NULL;
        gd.ptrcall(gd.node_parent, object, NULL, &parent);
        if (parent) o->nodes[at].index = (int32_t)node_number(gd.node_index, object, true);
        below = at;
        object = parent;
    }
    return true;
}

static int by_index(const void *a, const void *b)
{
    const int32_t x = ((const tree_child *)a)->index, y = ((const tree_child *)b)->index;
    return (x > y) - (x < y);
}

// Each node's children together, in their order. False where a node has internal children, which a walk doesn't see and
// which can't be told from the others here.
static bool tree_sort(tree_order *o)
{
    o->children = malloc((size_t)(o->count ? o->count : 1u) * sizeof *o->children);
    o->stack = malloc((size_t)(o->count ? o->count : 1u) * sizeof *o->stack);
    if (!o->children || !o->stack) return false;
    for (uint32_t i = 0; i < o->count; i++) if (o->nodes[i].parent != NO_NODE) o->nodes[o->nodes[i].parent].count++;
    uint32_t next = 0;
    for (uint32_t i = 0; i < o->count; i++) {
        tree_node *n = &o->nodes[i];
        n->first = next;
        next += n->count;
        if (n->count && node_number(gd.node_child_count, n->object, false) != node_number(gd.node_child_count, n->object, true)) return false;
        n->count = 0;
    }
    for (uint32_t i = 0; i < o->count; i++) {
        if (o->nodes[i].parent == NO_NODE) continue;
        tree_node *up = &o->nodes[o->nodes[i].parent];
        o->children[up->first + up->count++] = (tree_child){.index = o->nodes[i].index, .node = i};
    }
    for (uint32_t i = 0; i < o->count; i++) {
        tree_child *at = &o->children[o->nodes[i].first];
        for (uint32_t k = 1; k < o->nodes[i].count; k++) {
            if (at[k - 1u].index <= at[k].index) continue;
            qsort(at, o->nodes[i].count, sizeof *at, by_index);
            break;
        }
    }
    return true;
}

// The places of the nodes asked about that are `top` or under it, a node before its children
static uint32_t tree_under(tree_order *o, const GDExtensionObjectPtr top, uint32_t *out, uint32_t found)
{
    const uint32_t from = tree_find(o, top);
    if (from == NO_NODE) return found;
    uint32_t left = 0;
    o->stack[left++] = from;
    while (left) {
        tree_node *n = &o->nodes[o->stack[--left]];
        if (n->given != NO_NODE) out[found++] = n->given;
        n->given = NO_NODE;
        for (uint32_t k = n->count; k > 0u; k--) o->stack[left++] = o->children[n->first + k - 1u].node;
    }
    return found;
}

typedef struct bound_node {
    GDExtensionConstVariantPtr value;
    int32_t slot, component; // -1 for the slot's own node
} bound_node;

typedef struct bound_nodes {
    bound_node *data;
    uint32_t count, cap;
} bound_nodes;

static bool bound_add(bound_nodes *v, const gd_ref *list, const int32_t slot)
{
    const int64_t count = array_size_of(list);
    if (count > INT32_MAX - (int64_t)v->count) return false;
    const uint32_t need = v->count + (uint32_t)count;
    if (need > v->cap) {
        bound_node *p = realloc(v->data, (size_t)need * 2u * sizeof *p);
        if (!p) return false;
        v->data = p;
        v->cap = need * 2u;
    }
    for (int64_t i = 0; i < count; i++) {
        const GDExtensionConstVariantPtr value = gd.array_at_const(list, i);
        if (gd.variant_get_type(value) != GDEXTENSION_VARIANT_TYPE_OBJECT) continue;
        v->data[v->count++] = slot < 0 ? (bound_node){value, (int32_t)i, -1} : (bound_node){value, slot, (int32_t)i};
    }
    return true;
}

// Which of the nodes given are under `tops`, in the tree's order: how many, or -1 where only a walk can say
static int64_t bound_in_order(bound_nodes *v, const gd_ref *nodes, const gd_ref *components, const gd_ref *leaving,
                              const gd_ref *tops, uint32_t **out)
{
    *out = NULL;
    if (!gd.node_parent || !gd.node_index || !gd.node_child_count || !bound_add(v, nodes, -1)) return -1;
    const int64_t slots = array_size_of(components);
    for (int64_t s = 0; s < slots; s++) {
        const GDExtensionConstVariantPtr of = gd.array_at_const(components, s);
        if (gd.variant_get_type(of) != GDEXTENSION_VARIANT_TYPE_ARRAY) continue;
        gd_ref list; // Another reference to an array `components` holds: its values stay where they are
        gd.to_type[GDEXTENSION_VARIANT_TYPE_ARRAY](&list, (GDExtensionVariantPtr)of);
        const bool added = bound_add(v, &list, (int32_t)s);
        gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&list);
        if (!added) return -1;
    }
    if (leaving && !bound_add(v, leaving, -1)) return -1;
    tree_order order = {0};
    int64_t found = -1;
    bool all = true;
    for (uint32_t i = 0; all && i < v->count; i++) {
        const GDExtensionObjectPtr object = gd.object_of(gd.object_id_of(v->data[i].value));
        if (object) all = tree_add(&order, object, i);
    }
    *out = all ? malloc((size_t)(v->count ? v->count : 1u) * sizeof **out) : NULL;
    if (*out && tree_sort(&order)) {
        uint32_t n = 0;
        const int64_t top_count = array_size_of(tops);
        for (int64_t i = 0; i < top_count; i++) {
            const GDExtensionObjectPtr top = gd.object_of(gd.object_id_of(gd.array_at_const(tops, i)));
            if (top) n = tree_under(&order, top, *out, n);
        }
        found = n;
    }
    free(order.nodes);
    free(order.table);
    free(order.children);
    free(order.stack);
    return found;
}

// Fills `into` with the nodes that are alive, of those the runner has bound (by slot, each slot's components, and those
// leaving this frame), under `tops` and in the tree's order. False where a walk has to find them.
static void m_found(purr_simulation *self, const void *const *args, void *ret)
{
    (void)self;
    bound_nodes nodes = {0};
    uint32_t *order = NULL;
    gd_ref lists[5];
    for (int i = 0; i < 5; i++) gd.to_type[GDEXTENSION_VARIANT_TYPE_ARRAY](&lists[i], (GDExtensionVariantPtr)args[i]);
    const int64_t count = gd.object_get ? bound_in_order(&nodes, &lists[0], &lists[1], &lists[2], &lists[3], &order) : -1;
    gd_ref alive = string_name("alive");
    const GDExtensionConstTypePtr asked[] = {&alive};
    uint32_t lives = 0;
    for (int64_t i = 0; i < count; i++) {
        gd_variant is;
        gd.variant_new_nil(&is);
        gd.ptrcall(gd.object_get, gd.object_of(gd.object_id_of(nodes.data[order[i]].value)), asked, &is);
        if (gd.variant_get_type(&is) == GDEXTENSION_VARIANT_TYPE_BOOL && variant_bool(&is)) order[lives++] = order[i];
        gd.variant_destroy(&is);
    }
    gd.destroy[GDEXTENSION_VARIANT_TYPE_STRING_NAME](&alive);
    array_resize_to(&lists[4], lives);
    for (uint32_t i = 0; i < lives; i++) {
        gd_variant value;
        gd.variant_new_copy(&value, nodes.data[order[i]].value);
        array_put(&lists[4], i, &value);
    }
    free(order);
    free(nodes.data);
    for (int i = 0; i < 5; i++) gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&lists[i]);
    set_bool(ret, count >= 0);
}

// The same nodes, alive or not, as (slot, component or -1) for C#, which has them by slot. [-1] where a walk has to.
static void m_found_slots(purr_simulation *self, const void *const *args, void *ret)
{
    (void)self;
    bound_nodes nodes = {0};
    uint32_t *order = NULL;
    gd_ref lists[3];
    for (int i = 0; i < 3; i++) gd.to_type[GDEXTENSION_VARIANT_TYPE_ARRAY](&lists[i], (GDExtensionVariantPtr)args[i]);
    const int64_t count = bound_in_order(&nodes, &lists[0], &lists[1], NULL, &lists[2], &order);
    int32_t *slots = count >= 0 ? malloc(((size_t)count * 2u + 1u) * sizeof *slots) : NULL;
    for (int64_t i = 0; slots && i < count; i++) {
        slots[2 * i] = nodes.data[order[i]].slot;
        slots[2 * i + 1] = nodes.data[order[i]].component;
    }
    if (slots) set_int32s(ret, slots, (uint32_t)count * 2u);
    else set_int32s(ret, &(int32_t){-1}, 1u);
    free(slots);
    free(order);
    free(nodes.data);
    for (int i = 0; i < 3; i++) gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&lists[i]);
}

// Whether a script is `type` or extends it. The chain's scripts are kept by one another.
static bool script_is(const gd_variant *script, const GDExtensionObjectPtr type)
{
    gd_variant at;
    gd.variant_new_copy(&at, script);
    gd_ref base = string_name("get_base_script");
    bool is = false;
    while (!is && gd.variant_get_type(&at) == GDEXTENSION_VARIANT_TYPE_OBJECT) {
        const GDExtensionObjectPtr object = gd.object_of(gd.object_id_of(&at));
        if (!object) break;
        is = object == type;
        gd_variant up;
        GDExtensionCallError error;
        gd.variant_call(&at, &base, NULL, 0, &up, &error);
        gd.variant_destroy(&at);
        at = up;
    }
    gd.destroy[GDEXTENSION_VARIANT_TYPE_STRING_NAME](&base);
    gd.variant_destroy(&at);
    return is;
}

#define KNOWN_SCRIPTS 32u

// Those of `nodes` whose script is `type`, or extends it
static void m_of_class(purr_simulation *self, const void *const *args, void *ret)
{
    (void)self;
    gd_ref nodes;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_ARRAY](&nodes, (GDExtensionVariantPtr)args[0]);
    const GDExtensionObjectPtr type = gd.object_of(gd.object_id_of(args[1]));
    const int64_t count = array_size_of(&nodes);
    variant_vec found = {0};
    struct { GDObjectInstanceID script; bool is; } known[KNOWN_SCRIPTS];
    uint32_t known_count = 0;
    for (int64_t i = 0; type && gd.get_script && i < count; i++) {
        const GDExtensionConstVariantPtr value = gd.array_at_const(&nodes, i);
        const GDExtensionObjectPtr node = gd.object_of(gd.object_id_of(value));
        if (!node) continue;
        gd_variant script;
        gd.variant_new_nil(&script);
        gd.ptrcall(gd.get_script, node, NULL, &script);
        const GDObjectInstanceID id = gd.object_id_of(&script);
        uint32_t k = 0;
        while (k < known_count && known[k].script != id) k++;
        const bool is = k < known_count ? known[k].is : script_is(&script, type);
        if (k == known_count && k < KNOWN_SCRIPTS) {
            known[k].script = id;
            known[known_count++].is = is;
        }
        gd.variant_destroy(&script);
        if (is && variant_vec_reserve(&found, 1u)) gd.variant_new_copy(&found.data[found.count++], value);
    }
    variant_vec_to_array(&found, ret);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&nodes);
}

// ---------------------------------------------------------------------------
// Events heard, raised in the packet's order (_next_events): a signal of a GDScript node's is emitted from here, a run of
// those C# nodes hear is given to C# whole, and any other is the runner's (_raise_step).

static void push_event(const purr_simulation *self, const held_event *h, variant_vec *out)
{
    const purr_view_event *ev = &h->event;
    const purr_view_type *t = purr_view_schema_type(self->schema, ev->type_id);
    if (!t || !variant_vec_reserve(out, 7u)) return;
    gd_variant *at = &out->data[out->count];
    set_text(&at[0], t->name, strlen(t->name));
    set_int(&at[1], (int64_t)ev->flags);
    set_int(&at[2], (int64_t)ev->tick);
    set_int(&at[3], (int64_t)ev->target_birth);
    set_int(&at[4], (int64_t)ev->target_lineage);
    set_int(&at[5], (int64_t)h->slot);
    decode_type_dict(self->schema, &self->raw_pkt, ev->value, ev->value_size, t, 0u, false, &at[6]);
    out->count += 7u;
}

static void hold_event(purr_simulation *self, const purr_view_event *event, const int32_t slot)
{
    if (self->held_next == self->held_count) self->held_next = self->held_count = 0; // The last frame's are all raised
    if (self->held_count == self->held_cap) {
        const uint32_t cap = self->held_cap ? self->held_cap * 2u : 64u;
        held_event *p = realloc(self->held, (size_t)cap * sizeof *p);
        if (!p) return;
        self->held = p;
        self->held_cap = cap;
    }
    self->held[self->held_count++] = (held_event){.event = *event, .slot = slot};
}

static void drop_events(purr_simulation *self)
{
    self->held_count = self->held_next = 0;
    if (self->events_left.p) gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&self->events_left);
    self->events_left.p = NULL;
}

// A handler, or a class first shown, can have the packet written again: what is not raised yet is read out of it first
static void settle_events(purr_simulation *self)
{
    if (self->held_next >= self->held_count) return;
    variant_vec left = {0};
    for (uint32_t i = self->held_next; i < self->held_count; i++) push_event(self, &self->held[i], &left);
    drop_events(self);
    gd_variant list;
    variant_vec_to_array(&left, &list);
    gd.to_type[GDEXTENSION_VARIANT_TYPE_ARRAY](&self->events_left, &list);
    gd.variant_destroy(&list);
}

#define MOST_EVENT_FIELDS 16u

static void forget_event_kinds(purr_simulation *self)
{
    for (uint32_t i = 0; i < self->event_kind_count; i++) {
        if (self->event_kinds[i].signal.p) gd.destroy[GDEXTENSION_VARIANT_TYPE_STRING_NAME](&self->event_kinds[i].signal);
    }
    free(self->event_kinds);
    self->event_kinds = NULL;
    self->event_kind_count = 0;
}

static bool starts_with(const char *text, const char *start)
{
    return strncmp(text, start, strlen(start)) == 0;
}

static uint32_t class_number(purr_simulation *self, const char *name);

// `Changed<Game.Unit.health>`: the change of `health`, a field of the class `Unit`. A `static var`'s is the runner's.
static void read_change_kind(purr_simulation *self, const purr_view_type *t, event_kind *kind)
{
    kind->how = EVENT_RUNNER;
    const char *name = t->name + sizeof "Changed<" - 1u;
    const size_t length = strlen(name);
    if (length < 2u || name[length - 1u] != '>' || t->field_count > MOST_EVENT_FIELDS) return;
    const char *dot = strrchr(name, '.');
    if (!dot || dot == name) return;
    const char *owner = dot;
    while (owner > name && owner[-1] != '.') owner--;
    char of[128];
    if ((size_t)(dot - owner) >= sizeof of) return;
    memcpy(of, owner, (size_t)(dot - owner));
    of[dot - owner] = '\0';
    kind->was = kind->now = UINT32_MAX;
    for (uint32_t i = 0; i < t->field_count; i++) {
        const purr_view_field_kind f = t->fields[i].kind;
        // A list's, a map's and a struct's entities are nodes only the runner makes of them
        if (f == PURR_VIEW_FIELD_LIST || f == PURR_VIEW_FIELD_MAP || f == PURR_VIEW_FIELD_GRID || f == PURR_VIEW_FIELD_STRUCT) return;
        if (strcmp(t->fields[i].name, "old") == 0) kind->was = i;
        if (strcmp(t->fields[i].name, "value") == 0) kind->now = i;
    }
    if (kind->was == UINT32_MAX || kind->now == UINT32_MAX) return;
    kind->owner = class_number(self, of);
    kind->field = dot + 1;
    kind->field_length = (uint32_t)(name + length - 1u - kind->field);
    kind->signal = string_name(t->name);
    kind->how = EVENT_CHANGED;
}

static event_kind *event_kind_of(purr_simulation *self, const purr_view_type *t)
{
    if (!self->event_kinds) {
        self->event_kinds = calloc(self->schema->type_count, sizeof *self->event_kinds);
        if (!self->event_kinds) return NULL;
        self->event_kind_count = self->schema->type_count;
    }
    if (t->id >= self->event_kind_count) return NULL;
    event_kind *kind = &self->event_kinds[t->id];
    if (kind->how != EVENT_UNREAD) return kind;
    kind->how = EVENT_CSHARP;
    if (starts_with(t->name, "Godot.Signals.")) {
        kind->how = EVENT_SIGNAL;
        kind->signal = string_name(t->name + sizeof "Godot.Signals." - 1u);
        // A list's, a map's and a struct's entities are nodes only the runner makes of them
        for (uint32_t i = 0; i < t->field_count; i++) {
            const purr_view_field_kind f = t->fields[i].kind;
            if (f == PURR_VIEW_FIELD_LIST || f == PURR_VIEW_FIELD_MAP || f == PURR_VIEW_FIELD_GRID || f == PURR_VIEW_FIELD_STRUCT) {
                kind->how = EVENT_RUNNER;
            }
        }
        return kind;
    }
    if (starts_with(t->name, "Changed<")) {
        read_change_kind(self, t, kind);
        return kind;
    }
    // The events the runner knows by name: a view's, a contact, an agent's, and an entity's own (_raise_step)
    static const char *const starts[] = {"Godot.", "Box3D.", "Box2D.", "Navigation.", "PurrShown_", "PurrShownVerified_"};
    static const char *const names[] = {"PlayerJoined", "PlayerLeft", "Spawned", "Destroyed", "Shown", "Hidden"};
    for (size_t i = 0; i < sizeof starts / sizeof *starts; i++) if (starts_with(t->name, starts[i])) kind->how = EVENT_RUNNER;
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) if (strcmp(t->name, names[i]) == 0) kind->how = EVENT_RUNNER;
    if (kind->how == EVENT_CSHARP) kind->signal = string_name(t->name);
    return kind;
}

// Whether a game's GDScript hears any event through the runner: most C# games' doesn't
static bool runner_listens(const void *systems)
{
    gd_variant none;
    GDExtensionCallError error;
    gd_ref is_empty = string_name("is_empty");
    gd.variant_call((GDExtensionVariantPtr)systems, &is_empty, NULL, 0, &none, &error);
    const bool listens = !variant_bool(&none);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_STRING_NAME](&is_empty);
    gd.variant_destroy(&none);
    return listens;
}

// ...and whether it raises those of a kind itself, as `systems` has its name
static bool runner_hears(const void *systems, const event_kind *kind)
{
    gd_variant name, listened;
    GDExtensionCallError error;
    gd.from_type[GDEXTENSION_VARIANT_TYPE_STRING_NAME](&name, (GDExtensionTypePtr)&kind->signal);
    const GDExtensionConstVariantPtr asked[] = {&name};
    gd_ref has = string_name("has");
    gd.variant_call((GDExtensionVariantPtr)systems, &has, asked, 1, &listened, &error);
    const bool hears = variant_bool(&listened);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_STRING_NAME](&has);
    gd.variant_destroy(&listened);
    gd.variant_destroy(&name);
    return hears;
}

// C# reads a new table of the events' fields (_PurrHear): the runner made a new helper of its
static void m_events_untold(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    gd.variant_new_nil(ret);
    for (uint32_t i = 0; i < self->event_kind_count; i++) self->event_kinds[i].told = false;
}

// Whether a script's own signal goes to the node alone, whose instance the extension has: no C# hears it beside it
static bool emits_here(const shown_node *node)
{
    if (!node || !node->id || node->script != node->id || !gd.bind_call || !gd.emit_signal || !gd.has_signal
        || !gd.has_user_signal || !gd.has_meta || !gd.get_meta) return false;
    for (uint32_t i = 0; i < node->component_count; i++) if (!node->components[i].id) return false;
    return true;
}

static bool any_csharp(const shown_node *node)
{
    if (!node->script) return true;
    for (uint32_t i = 0; i < node->component_count; i++) if (!node->components[i].id) return true;
    return false;
}

static bool object_says(const GDExtensionMethodBindPtr method, const GDExtensionObjectPtr object, const gd_ref *name)
{
    GDExtensionBool said = 0;
    const GDExtensionConstTypePtr args[] = {name};
    gd.ptrcall(method, object, args, &said);
    return said != 0;
}

// The signal's arguments. False for an entity the extension has no node of (one that leaves this frame, say), which the
// runner looks up.
static bool signal_arguments(const purr_simulation *self, const held_event *h, const purr_view_type *t, gd_variant *out)
{
    for (uint32_t i = 0; i < t->field_count; i++) {
        const purr_view_field *f = &t->fields[i];
        bool made = true;
        if (f->kind == PURR_VIEW_FIELD_ENTITY) {
            purr_entity e = {0};
            purr_view_read_entity(h->event.value, h->event.value_size, f->offset, &e);
            const shown_node *node = e.birth || e.lineage ? shown_of(self, slot_of(self, e.birth, e.lineage)) : NULL;
            GDExtensionObjectPtr object = node && node->id ? gd.object_of(node->id) : NULL;
            if (object) gd.from_type[GDEXTENSION_VARIANT_TYPE_OBJECT](&out[i], &object);
            else if (!e.birth && !e.lineage) gd.variant_new_nil(&out[i]);
            else made = false;
        } else {
            decode_field_variant(self->schema, &self->raw_pkt, h->event.value, h->event.value_size, f, 0u, false, &out[i]);
        }
        if (made) continue;
        while (i > 0u) gd.variant_destroy(&out[--i]);
        return false;
    }
    return true;
}

static void emit(const GDExtensionObjectPtr object, const gd_variant *values, const uint32_t count)
{
    const GDExtensionConstVariantPtr args[1u + MOST_EVENT_FIELDS] = {0};
    GDExtensionConstVariantPtr *to = (GDExtensionConstVariantPtr *)args;
    for (uint32_t i = 0; i < count; i++) to[i] = &values[i];
    gd_variant said;
    GDExtensionCallError error;
    gd.bind_call(gd.emit_signal, object, args, (GDExtensionInt)count, &said, &error);
    gd.variant_destroy(&said);
}

// What `object` keeps under a meta's name: false for nothing
static bool meta_of(const GDExtensionObjectPtr object, const char *name, gd_variant *out)
{
    gd_ref meta = string_name(name);
    const bool has = object_says(gd.has_meta, object, &meta);
    if (has) {
        gd_variant none;
        gd.variant_new_nil(&none);
        gd.variant_new_nil(out);
        const GDExtensionConstTypePtr args[] = {&meta, &none};
        gd.ptrcall(gd.get_meta, object, args, out);
    }
    gd.destroy[GDEXTENSION_VARIANT_TYPE_STRING_NAME](&meta);
    return has;
}

// Emits the signal on an object that has it, and on the object's verified copies of it (Simulated._World.verified_of).
// values[0] is its name. A handler can do anything.
static void emit_heard(const uint64_t id, gd_variant *values, const uint32_t count, const uint32_t flags)
{
    if (flags & PURR_VIEW_EVENT_PREDICTED) emit(gd.object_of(id), values, count);
    const GDExtensionObjectPtr still = flags & PURR_VIEW_EVENT_VERIFIED ? gd.object_of(id) : NULL;
    gd_variant held;
    if (still && meta_of(still, "_purr_verified", &held)) {
        GDExtensionObjectPtr copies = NULL;
        if (gd.variant_get_type(&held) == GDEXTENSION_VARIANT_TYPE_OBJECT) {
            gd.to_type[GDEXTENSION_VARIANT_TYPE_OBJECT](&copies, &held);
        }
        gd_ref signal;
        gd.to_type[GDEXTENSION_VARIANT_TYPE_STRING_NAME](&signal, &values[0]);
        if (copies && object_says(gd.has_user_signal, copies, &signal)) emit(copies, values, count);
        gd.destroy[GDEXTENSION_VARIANT_TYPE_STRING_NAME](&signal);
        gd.variant_destroy(&held);
    }
}

// Raises a signal on its node or, where a component declares it, on each component of the node that does. False, with
// nothing emitted, for one that is the runner's after all. Nothing of `self` is held past a handler.
static bool raise_signal(purr_simulation *self, const held_event *h, const purr_view_type *t, const event_kind *kind)
{
    const uint64_t id = self->nodes[h->slot].id;
    const GDExtensionObjectPtr object = gd.object_of(id);
    if (!object) return true;
    const bool own = object_says(gd.has_signal, object, &kind->signal);
    if (!own && !self->nodes[h->slot].component_count) return true;
    gd_variant values[1u + MOST_EVENT_FIELDS];
    if (!signal_arguments(self, h, t, &values[1])) return false;
    const uint32_t count = 1u + t->field_count;
    const uint32_t flags = h->event.flags;
    gd.from_type[GDEXTENSION_VARIANT_TYPE_STRING_NAME](&values[0], (GDExtensionTypePtr)&kind->signal);
    if (own) emit_heard(id, values, count, flags);
    for (uint32_t i = 0; !own; i++) {
        const shown_node *node = shown_of(self, h->slot);
        if (!node || node->id != id || i >= node->component_count) break;
        const uint64_t part = node->components[i].id;
        const GDExtensionObjectPtr component = part ? gd.object_of(part) : NULL;
        if (!component) continue;
        gd_ref signal;
        gd.to_type[GDEXTENSION_VARIANT_TYPE_STRING_NAME](&signal, &values[0]);
        const bool its = object_says(gd.has_signal, component, &signal);
        gd.destroy[GDEXTENSION_VARIANT_TYPE_STRING_NAME](&signal);
        if (its) emit_heard(part, values, count, flags);
    }
    for (uint32_t i = 0; i < count; i++) gd.variant_destroy(&values[i]);
    return true;
}

static gd_variant call_named(const gd_variant *on, const char *method, const GDExtensionConstVariantPtr *args,
                             const int64_t count, GDExtensionCallError *error)
{
    gd_variant said;
    gd_ref name = string_name(method);
    gd.variant_call((GDExtensionVariantPtr)on, &name, args, count, &said, error);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_STRING_NAME](&name);
    return said;
}

// Calls a function with the value the field had and has, with the new one alone, or with none: as many as it takes
static void call_change(const gd_variant *fn, const gd_variant *was, const gd_variant *now, const event_kind *kind)
{
    GDExtensionCallError error;
    gd_variant said = call_named(fn, "is_valid", NULL, 0, &error);
    const bool valid = variant_bool(&said);
    gd.variant_destroy(&said);
    if (!valid) return;
    said = call_named(fn, "get_argument_count", NULL, 0, &error);
    const int64_t takes = variant_int(&said);
    gd.variant_destroy(&said);
    const GDExtensionConstVariantPtr both[] = {was, now};
    if (takes == 0) said = call_named(fn, "call", NULL, 0, &error);
    else if (takes == 1) said = call_named(fn, "call", &both[1], 1, &error);
    else said = call_named(fn, "call", both, 2, &error);
    gd.variant_destroy(&said);
    if (error.error == GDEXTENSION_CALL_OK) return;
    char why[512];
    snprintf(why, sizeof why,
             "Purr: can't call what hears the change of %.*s. The function with `#@on_changed(...) @local` above it (Simulated.changed_local, or "
             "changed_verified) takes nothing, the new value, or the old value and the new one, of the variable's type.",
             (int)kind->field_length, kind->field);
    gd.print_error(why, "Simulated.changed_local", "res://addons/purr/runtime/simulated.gd", 0, true);
}

// Calls what the script whose field changed, the node's or a component's of it, asked to hear of the change
// (`#@on_changed(...) @local` and Simulated.changed_local, kept in the meta of their node), in the order it asked. False,
// with nothing called, for one that is the runner's after all.
static bool raise_change(purr_simulation *self, const held_event *h, const purr_view_type *t, const event_kind *kind)
{
    const shown_node *node = &self->nodes[h->slot];
    uint64_t id = node->id; // Both may have a field of the name
    for (uint32_t i = 0; i < node->component_count; i++) if (node->components[i].name == kind->owner) id = node->components[i].id;
    const GDExtensionObjectPtr object = gd.object_of(id);
    gd_variant held;
    if (!object || !meta_of(object, "_purr_changed", &held)) return true;
    gd_variant values[MOST_EVENT_FIELDS];
    if (!signal_arguments(self, h, t, values)) {
        gd.variant_destroy(&held);
        return false;
    }
    gd_ref handlers;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_ARRAY](&handlers, &held);
    const uint32_t flags = h->event.flags, fields = t->field_count;
    event_kind of = *kind; // A handler can load another game, and the names of this one's fields go with it
    char named[128];
    if (of.field_length < sizeof named) of.field = memcpy(named, of.field, of.field_length); // text_is finds no longer one
    gd_variant field, verified, fn;
    set_text(&field, "field", 5u);
    set_text(&verified, "verified", 8u);
    set_text(&fn, "fn", 2u);
    for (int64_t i = 0; i < array_size_of(&handlers); i++) {
        gd_ref handler;
        gd.to_type[GDEXTENSION_VARIANT_TYPE_DICTIONARY](&handler, (GDExtensionVariantPtr)gd.array_at_const(&handlers, i));
        const GDExtensionConstVariantPtr wants = gd.dictionary_at_const(&handler, &verified);
        const uint32_t wanted = variant_bool(wants) ? PURR_VIEW_EVENT_VERIFIED : PURR_VIEW_EVENT_PREDICTED;
        if ((flags & wanted) && text_is(gd.dictionary_at_const(&handler, &field), of.field, of.field_length)) {
            gd_variant call;
            gd.variant_new_copy(&call, gd.dictionary_at_const(&handler, &fn));
            call_change(&call, &values[of.was], &values[of.now], &of);
            gd.variant_destroy(&call);
        }
        gd.destroy[GDEXTENSION_VARIANT_TYPE_DICTIONARY](&handler);
    }
    gd.variant_destroy(&field);
    gd.variant_destroy(&verified);
    gd.variant_destroy(&fn);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&handlers);
    gd.variant_destroy(&held);
    for (uint32_t i = 0; i < fields; i++) gd.variant_destroy(&values[i]);
    return true;
}

// How C# reads an event's field from its bytes (PurrGodotBridge.Events.cs has the same numbers); 0 for one it is given
// as a value
static int32_t field_code(const purr_view_field *f)
{
    const uint32_t dim = f->shape->dim;
    switch (f->shape->kind) {
    case PURR_SHAPE_INT: return dim == 1u ? 1 : dim == 2u ? 10 : dim == 3u ? 11 : 0;
    case PURR_SHAPE_ENUM:
    case PURR_SHAPE_PREFAB: return f->size == 4u ? 1 : f->size == 1u ? 5 : 0;
    case PURR_SHAPE_FLOAT: return dim == 1u ? 2 : dim == 2u ? 7 : dim == 3u ? 8 : 9;
    case PURR_SHAPE_LONG: return 3;
    case PURR_SHAPE_DOUBLE: return dim == 1u ? 4 : 0;
    case PURR_SHAPE_BYTE: return 5;
    case PURR_SHAPE_BOOL: return 6;
    case PURR_SHAPE_QUATERNION: return 13;
    case PURR_SHAPE_COLOR: return 14;
    case PURR_SHAPE_ENTITY: return 15;
    case PURR_SHAPE_PLAYER: return 16;
    default: return 0;
    }
}

// One event for C#, in event_words: (type, slot, flags, its bytes' words, its first value's place in `values`), then its
// bytes. The first of a type is told of before it: (-1 - type, fields, its name's place), then each field's (code,
// offset, name's place). `values` starts with the words themselves.
static bool pack_event(purr_simulation *self, const held_event *h, const purr_view_type *t, event_kind *kind, variant_vec *values)
{
    const purr_view_event *ev = &h->event;
    const uint32_t bytes = (ev->value_size + 3u) / 4u;
    i32_vec *words = &self->event_words;
    if (bytes > INT32_MAX / 8 || t->field_count > INT32_MAX / 8
        || !variant_vec_reserve(values, 1u + 2u * t->field_count + 1u)
        || !i32_vec_reserve(words, 3u + 3u * t->field_count + 5u + bytes)) {
        return false;
    }
    if (!values->count) gd.variant_new_nil(&values->data[values->count++]);
    if (!kind->told) {
        words->data[words->count++] = -1 - (int32_t)t->id;
        words->data[words->count++] = (int32_t)t->field_count;
        words->data[words->count++] = (int32_t)values->count;
        set_text(&values->data[values->count++], t->name, strlen(t->name));
        for (uint32_t i = 0; i < t->field_count; i++) {
            words->data[words->count++] = field_code(&t->fields[i]);
            words->data[words->count++] = (int32_t)t->fields[i].offset;
            words->data[words->count++] = (int32_t)values->count;
            set_text(&values->data[values->count++], t->fields[i].name, strlen(t->fields[i].name));
        }
        kind->told = true;
    }
    int32_t *at = &words->data[words->count];
    at[0] = (int32_t)t->id;
    at[1] = h->slot;
    at[2] = (int32_t)ev->flags;
    at[3] = (int32_t)bytes;
    at[4] = (int32_t)values->count;
    if (bytes) {
        at[4u + bytes] = 0;
        memcpy(&at[5], ev->value, ev->value_size);
    }
    words->count += 5u + bytes;
    for (uint32_t i = 0; i < t->field_count; i++) {
        if (field_code(&t->fields[i]) != 0) continue;
        decode_field_variant(self->schema, &self->raw_pkt, ev->value, ev->value_size, &t->fields[i], 0u, false, &values->data[values->count++]);
    }
    return true;
}

// Raises the events this frame has left up to the next the extension can't: those are given back, [] when none are left.
// An Array as view_step's [18] is the runner's to raise; one that starts with a PackedInt32Array is C#'s (_PurrHear).
// `systems`: the runner's own listeners by signal, whose signals it raises. `csharp`: C# takes events whole.
static void m_next_events(purr_simulation *self, const void *const *args, void *ret)
{
    if (self->events_left.p) {
        gd.from_type[GDEXTENSION_VARIANT_TYPE_ARRAY](ret, &self->events_left);
        drop_events(self);
        return;
    }
    const bool csharp = variant_bool(args[1]), listens = runner_listens(args[0]);
    variant_vec given = {0};
    uint8_t whose = EVENT_UNREAD;
    self->event_words.count = 0;
    self->busy++;
    while (self->held_next < self->held_count) {
        const held_event h = self->held[self->held_next];
        const purr_view_type *t = purr_view_schema_type(self->schema, h.event.type_id);
        event_kind *kind = t ? event_kind_of(self, t) : NULL;
        const shown_node *node = shown_of(self, h.slot);
        uint8_t how = kind ? kind->how : EVENT_RUNNER;
        if (how == EVENT_SIGNAL && (!emits_here(node) || t->field_count > MOST_EVENT_FIELDS)) how = EVENT_RUNNER;
        // A field's change goes to the node whose field it is: a GDScript one's from here, a C# one's with C#'s own events
        if (how == EVENT_CHANGED && !emits_here(node)) how = node && node->id && !node->script ? EVENT_CSHARP : EVENT_RUNNER;
        const bool everyone = !h.event.target_birth && !h.event.target_lineage; // Sent to the match: C# finds who hears it
        if (how == EVENT_CSHARP && !everyone && (!node || !node->id)) how = EVENT_RUNNER;
        if (listens && (how == EVENT_CSHARP || how == EVENT_SIGNAL || (kind && kind->how == EVENT_CHANGED)) && runner_hears(args[0], kind)) how = EVENT_RUNNER;
        if (how == EVENT_CSHARP && !csharp) {
            if (!everyone && !any_csharp(node)) {
                self->held_next++; // Its node is GDScript's, and none of that hears it
                continue;
            }
            how = EVENT_RUNNER;
        }
        if (how == EVENT_SIGNAL || how == EVENT_CHANGED) {
            if (whose != EVENT_UNREAD) break; // What came before it goes first
            self->held_next++;
            if (how == EVENT_SIGNAL ? raise_signal(self, &h, t, kind) : raise_change(self, &h, t, kind)) continue;
            whose = EVENT_RUNNER;
            push_event(self, &h, &given);
            continue;
        }
        if (whose != EVENT_UNREAD && whose != how) break;
        if (how == EVENT_CSHARP && !pack_event(self, &h, t, kind, &given)) how = EVENT_RUNNER;
        whose = how;
        if (how == EVENT_RUNNER) push_event(self, &h, &given);
        self->held_next++;
    }
    if (whose == EVENT_CSHARP) set_int32s(&given.data[0], self->event_words.data, self->event_words.count);
    if (!given.count && self->events_left.p) { // A handler of the last signal had the packet written again
        gd.from_type[GDEXTENSION_VARIANT_TYPE_ARRAY](ret, &self->events_left);
        drop_events(self);
    } else {
        variant_vec_to_array(&given, ret);
    }
    let_go(self);
}

// A list of plain values after its record: what its elements are (plain_of), how many bytes, and the bytes
static bool pack_list(i32_vec *words, const uint32_t k, const purr_view_list *list)
{
    const uint64_t bytes = (uint64_t)list->count * plain[k].size;
    if (bytes > INT32_MAX - 32u || !i32_vec_reserve(words, 2u + (uint32_t)((bytes + 3u) / 4u))) return false;
    words->data[words->count++] = (int32_t)k;
    words->data[words->count++] = (int32_t)bytes;
    if (bytes & 3u) words->data[words->count + bytes / 4u] = 0;
    if (bytes) memcpy(&words->data[words->count], list->data, (size_t)bytes);
    words->count += (uint32_t)((bytes + 3u) / 4u);
    return true;
}

// A record is (slot, field, kind, value). Ints and floats (1 and 2) travel as their original bits, and the words of a
// list (3), as many as value says, follow it. For other kinds, value indexes a Variant in the same array so setters
// still run in order.
static bool pack_field(purr_simulation *self, const purr_view_packet *pkt, const changed_row *row,
                       const purr_view_field *f, int32_t slot, uint32_t field, variant_vec *changes)
{
    if (!changes->count) {
        if (!variant_vec_reserve(changes, 1u)) return false;
        changes->count = 1u; // Filled with the packed records after the last write.
    }
    int32_t bits = 0, kind = 0;
    i32_vec *words = &self->field_words;
    const uint32_t k = plain_of(f);
    if (!i32_vec_reserve(words, 4u)) return false;
    const uint32_t record = words->count;
    if (k != NOT_PLAIN) {
        purr_view_list list = {0};
        if (!purr_view_read_field_list(pkt, row->value, row->stride, f, &list)) list = (purr_view_list){0};
        words->count += 4u;
        if (!pack_list(words, k, &list)) {
            words->count = record;
            return false;
        }
        kind = 3;
        bits = (int32_t)(words->count - record - 4u);
    } else if (f->dim <= 1u && (f->kind == PURR_VIEW_FIELD_INT || f->kind == PURR_VIEW_FIELD_ENUM
                         || f->kind == PURR_VIEW_FIELD_FLOAT)) {
        kind = f->kind == PURR_VIEW_FIELD_FLOAT ? 2 : 1;
        if (f->kind == PURR_VIEW_FIELD_ENUM) bits = f->offset <= row->stride && f->size <= row->stride - f->offset ? enum_at(row->value + f->offset, f->size) : 0;
        else purr_view_read_i32(row->value, row->stride, f->offset, &bits);
    } else {
        if (!variant_vec_reserve(changes, 1u)) return false;
        bits = (int32_t)changes->count;
        decode_field_variant(self->schema, pkt, row->value, row->stride, f, 0u, f->kind == PURR_VIEW_FIELD_LIST, &changes->data[changes->count++]);
    }
    if (kind != 3) words->count += 4u;
    int32_t *said = &words->data[record];
    said[0] = slot;
    said[1] = (int32_t)field;
    said[2] = kind;
    said[3] = bits;
    return true;
}

static void emit_watched_fields(purr_simulation *self, const purr_view_packet *cpkt, const purr_view_type *t,
                                const char *owner_name, const int32_t slot, const changed_row *row,
                                const uint32_t first_field, variant_vec *fields_out)
{
    for (uint32_t i = 0; i < t->field_count; i++) {
        const purr_view_field *f = &t->fields[i];
        if (!field_changed(self, row, f, i)) continue;
        if (first_field != UINT32_MAX) {
            if (!pack_field(self, cpkt, row, f, slot, first_field + i, fields_out)) return;
            continue;
        }
        push_named_field(self, cpkt, owner_name, slot, row, f, fields_out);
    }
}

static void collect_watched_rows(purr_simulation *self, const purr_view_packet *cpkt,
                                 const uint32_t type_id, const purr_view_type *owner, const bool pack,
                                 uint32_t *field_cursor, variant_vec *fields_out)
{
    const purr_view_type *t = purr_view_schema_type(self->schema, type_id);
    if (!t || t->field_count == 0) return;
    const uint32_t first = *field_cursor;
    *field_cursor += t->field_count;
    const uint32_t first_field = pack ? first : UINT32_MAX;
    purr_shown_values rows;
    purr_shown_values_of(self->showing, type_id, &rows);
    for (uint32_t i = 0; i < rows.count; i++) {
        const changed_row row = {.value = rows.values[i], .before = rows.before[i], .stride = rows.stride, .type = type_id,
                                 .owner = owner->id, .first = first, .slot = (int32_t)rows.slots[i]};
        if (self->show_here && !pack) hold_changed(self, &row);
        else emit_watched_fields(self, cpkt, t, owner->name, row.slot, &row, first_field, fields_out);
    }
}

// Static match fields and their local companions have independent packet sections, but one script owner. All of a class's
// are said with a change of any: one that a script of this machine set is put right by that
static void collect_watched_singleton(purr_simulation *self, const purr_view_packet *cpkt, const purr_view_type *t,
                                      const char *owner_name, variant_vec *out)
{
    if (!t || t->field_count == 0) return;
    uint32_t size = 0;
    const uint8_t *before, *value = purr_shown_singleton(self->showing, t->id, &before, &size);
    if (!value) return;
    for (uint32_t i = 0; i < t->field_count; i++) {
        if (!variant_vec_reserve(out, 3u)) return;
        set_text(&out->data[out->count++], owner_name, strlen(owner_name));
        set_string_name(&out->data[out->count++], t->fields[i].name);
        decode_field_variant(self->schema, cpkt, value, size, &t->fields[i], 0u, t->fields[i].kind == PURR_VIEW_FIELD_LIST, &out->data[out->count++]);
    }
}

// Sets purr_embed_view_want from a PackedInt64Array of 64-bit bitmask words (empty resets to all types).
static void m_view_want(purr_simulation *self, const void *const *args, void *ret)
{
    if (!running(self, "view_want()")) {
        set_bool(ret, false);
        return;
    }
    if (!self->schema) refresh_schema(self);
    gd_packed bits;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_PACKED_INT64_ARRAY](&bits, (GDExtensionVariantPtr)args[0]);
    const int64_t words = packed_size(gd.int64s_size, &bits);
    if (words <= 0) {
        process.api.view_want(self->embed, NULL, 0u, NULL, NULL, 0u);
    } else {
        const uint64_t *raw = (const uint64_t *)gd.int64s_at_const(&bits, 0);
        uint32_t limit = (uint32_t)(words > (int64_t)(UINT32_MAX / 64u) ? UINT32_MAX : (uint64_t)words * 64u);
        if (self->schema && self->schema->type_count < limit) limit = self->schema->type_count;
        process.api.view_want(self->embed, raw, limit, NULL, NULL, 0u);
    }
    lose_packet(self);
    settle_events(self);
    process.api.view_again(self->embed);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_INT64_ARRAY](&bits);
    set_bool(ret, true);
}

static void keep_names(const void *arg, char ***names, uint32_t *count)
{
    gd_packed given;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_PACKED_STRING_ARRAY](&given, (GDExtensionVariantPtr)arg);
    forget_names(names, count);
    const int64_t size = packed_size(gd.strings_size, &given);
    if (size > 0) *names = calloc((size_t)size, sizeof **names);
    for (int64_t i = 0; *names && i < size; i++) {
        char *name = string_text(gd.strings_at(&given, i));
        if (name && name[0]) (*names)[(*count)++] = name;
        else free(name);
    }
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_STRING_ARRAY](&given);
}

// The components that are told of as an entity has none any more (view_step's [29])
static void m_watch_removed(purr_simulation *self, const void *const *args, void *ret)
{
    gd.variant_new_nil(ret);
    keep_names(args[0], &self->removed_names, &self->removed_name_count);
}

// [class, the slots whose entity hasn't it now, those whose entity has it again or for the first time, ...]
static void collect_removed(purr_simulation *self, variant_vec *out)
{
    for (uint32_t i = 0; i < self->removed_name_count; i++) {
        const purr_view_type *t = purr_view_schema_find_type(self->schema, self->removed_names[i]);
        if (!t) continue;
        i32_vec *has = &self->v_has, *lost = &self->v_lost;
        has->count = lost->count = 0;
        purr_shown_values rows;
        purr_shown_values_of(self->showing, t->id, &rows);
        for (uint32_t k = 0; k < rows.count; k++)
            if (!rows.before[k]) i32_vec_push(has, (int32_t)rows.slots[k]);
        const uint32_t *slots;
        const uint32_t count = purr_shown_lost(self->showing, t->id, &slots);
        for (uint32_t k = 0; k < count; k++) i32_vec_push(lost, (int32_t)slots[k]);
        if (!has->count && !lost->count) continue;
        if (!variant_vec_reserve(out, 3u)) return;
        set_string_name(&out->data[out->count++], t->name);
        set_int32s(&out->data[out->count++], lost->data, lost->count);
        set_int32s(&out->data[out->count++], has->data, has->count);
    }
}

// Configures watched script-component names and purr_embed_view_want from schema names (plus all Godot.Signals.* events).
static void m_configure_view(purr_simulation *self, const void *const *args, void *ret)
{
    if (!running(self, "configure_view()")) {
        set_bool(ret, false);
        return;
    }
    refresh_schema(self);
    gd_packed wanted;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_PACKED_STRING_ARRAY](&wanted, (GDExtensionVariantPtr)args[0]);
    const bool want_all = variant_bool(args[2]);

    // Store watched component names so hot reloads re-resolve them automatically.
    keep_names(args[1], &self->watched_names, &self->watched_name_count);
    resolve_watched_types(self);

    if (want_all || !self->schema || self->schema->type_count == 0) {
        process.api.view_want(self->embed, NULL, 0u, NULL, NULL, 0u);
    } else {
        const uint32_t ntypes = self->schema->type_count;
        const uint32_t words = (ntypes + 63u) / 64u;
        uint64_t *bits = calloc(words, sizeof *bits);
        if (bits) {
            const int64_t kcount = packed_size(gd.strings_size, &wanted);
            for (int64_t i = 0; i < kcount; i++) {
                char *name = string_text(gd.strings_at(&wanted, i));
                if (!name) continue;
                const purr_view_type *t = purr_view_schema_find_type(self->schema, name);
                if (t && t->id < ntypes) {
                    bits[t->id / 64u] |= UINT64_C(1) << (t->id % 64u);
                    if (t->local_type >= 0 && (uint32_t)t->local_type < ntypes) {
                        bits[(uint32_t)t->local_type / 64u] |= UINT64_C(1) << ((uint32_t)t->local_type % 64u);
                    }
                }
                const purr_view_type *ev = purr_view_schema_find_event(self->schema, name);
                if (ev && ev->id < ntypes) bits[ev->id / 64u] |= UINT64_C(1) << (ev->id % 64u);
                free(name);
            }
            for (uint32_t i = 0; i < self->watched_count; i++) {
                const uint32_t id = self->watched_types[i];
                if (id < ntypes) bits[id / 64u] |= UINT64_C(1) << (id % 64u);
            }
            for (uint32_t i = 0; i < self->watched_singleton_count; i++) {
                const uint32_t id = self->watched_singletons[i];
                if (id < ntypes) bits[id / 64u] |= UINT64_C(1) << (id % 64u);
            }
            for (uint32_t i = 0; i < self->schema->event_count; i++) {
                const purr_view_named *ev = &self->schema->events[i];
                if (ev->name
                    && (strncmp(ev->name, "Godot.Signals.", 14) == 0 || strncmp(ev->name, "Godot.Views.", 12) == 0)
                    && ev->type_id < ntypes) {
                    bits[ev->type_id / 64u] |= UINT64_C(1) << (ev->type_id % 64u);
                }
            }
            process.api.view_want(self->embed, bits, ntypes, NULL, NULL, 0u);
            free(bits);
        }
    }
    lose_packet(self);
    settle_events(self);
process.api.view_again(self->embed);

    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_STRING_ARRAY](&wanted);
    set_bool(ret, true);
}

// Those that came, for the runner to bind: 8 numbers each, what stands for a level and what has a node by itself before
// the parts under them. With the nodes shown before, where another build's scenes and classes bind them anew.
static uint32_t push_spawned(purr_simulation *self, const purr_shown_changes *now, const uint32_t *slots, const uint32_t count,
                             const bool parts, int64_t *out)
{
    uint32_t words = 0;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t slot = slots[i];
        const purr_shown_entity *e = &now->shown[slot];
        const shown_as is = read_as(self, now, slot);
        const bool level = is.source < -1;
        if ((is.part >= 0) != parts) continue;
        const int64_t said[8] = {level ? -1 : (int64_t)slot, (int64_t)e->birth, (int64_t)e->lineage, is.source, is.scene, is.part,
                                 (int32_t)now->roots[slot], level ? 0 : e->owner}; // No root is PURR_PACKET_NONE: -1
        memcpy(out + words, said, sizeof said);
        words += 8u;
    }
    return words;
}

static void push_parent(purr_simulation *self, const purr_shown_changes *now, const uint32_t slot)
{
    const uint32_t up = now->parents[slot];
    i32_vec_push(&self->v_parents, (int32_t)slot);
    i32_vec_push(&self->v_parents, up == PURR_PACKET_NONE || is_level(self, now, up) ? -1 : (int32_t)up);
}

static void emit_b3_row(purr_simulation *self, const int32_t slot, const uint8_t *val, const uint32_t stride)
{
    purr_float3 p = {0};
    purr_quaternion r = {{0.0f, 0.0f, 0.0f, 1.0f}};
    purr_view_read_float3(val, stride, self->f_b3_pos, &p);
    purr_view_read_quaternion(val, stride, self->f_b3_rot, &r);
    i32_vec_push(&self->v_b3_s, slot);
    f32_vec_push(&self->v_b3_v, p.x); f32_vec_push(&self->v_b3_v, p.y); f32_vec_push(&self->v_b3_v, p.z);
    f32_vec_push(&self->v_b3_v, r.value.x); f32_vec_push(&self->v_b3_v, r.value.y);
    f32_vec_push(&self->v_b3_v, r.value.z); f32_vec_push(&self->v_b3_v, r.value.w);
}

// A wheel's place and turn on its body, as GodotWheel's view left them
static void emit_wheel_row(purr_simulation *self, const int32_t slot, const uint8_t *val, const uint32_t stride)
{
    purr_float3 p = {0};
    purr_quaternion r = {{0.0f, 0.0f, 0.0f, 1.0f}};
    purr_view_read_float3(val, stride, self->f_wheel_pos, &p);
    purr_view_read_quaternion(val, stride, self->f_wheel_rot, &r);
    i32_vec_push(&self->v_wheel_s, slot);
    f32_vec_push(&self->v_wheel_v, p.x); f32_vec_push(&self->v_wheel_v, p.y); f32_vec_push(&self->v_wheel_v, p.z);
    f32_vec_push(&self->v_wheel_v, r.value.x); f32_vec_push(&self->v_wheel_v, r.value.y);
    f32_vec_push(&self->v_wheel_v, r.value.z); f32_vec_push(&self->v_wheel_v, r.value.w);
}

// A node's place on the bone it's kept on, and whether code put it there
static void emit_kept_row(purr_simulation *self, const int32_t slot, const uint8_t *val, const uint32_t stride)
{
    const uint32_t at[] = {self->f_kept_center, self->f_kept_axis, self->f_kept_size, self->f_kept_moved}, floats[] = {3u, 4u, 3u, 1u};
    i32_vec_push(&self->v_kept_s, slot);
    for (int i = 0; i < 4; i++) {
        float v[4] = {0};
        if (at[i] + floats[i] * sizeof(float) <= stride) memcpy(v, val + at[i], floats[i] * sizeof(float));
        for (uint32_t k = 0; k < floats[i]; k++) f32_vec_push(&self->v_kept_v, v[k]);
    }
}

static void emit_b2_row(purr_simulation *self, const int32_t slot, const uint8_t *val, const uint32_t stride)
{
    purr_float2 p = {0};
    float angle = 0.0f;
    purr_view_read_float2(val, stride, self->f_b2_pos, &p);
    purr_view_read_f32(val, stride, self->f_b2_angle, &angle);
    i32_vec_push(&self->v_b2_s, slot);
    f32_vec_push(&self->v_b2_v, p.x); f32_vec_push(&self->v_b2_v, p.y); f32_vec_push(&self->v_b2_v, angle);
}

static void emit_tr_row(purr_simulation *self, const int32_t slot, const uint8_t *val, const uint32_t stride)
{
    purr_float3 p = {0}, s = {1.0f, 1.0f, 1.0f};
    purr_quaternion r = {{0.0f, 0.0f, 0.0f, 1.0f}};
    purr_view_read_float3(val, stride, self->f_tr_pos, &p);
    purr_view_read_quaternion(val, stride, self->f_tr_rot, &r);
    purr_view_read_float3(val, stride, self->f_tr_scale, &s);
    i32_vec_push(&self->v_tr_s, slot);
    f32_vec_push(&self->v_tr_v, p.x); f32_vec_push(&self->v_tr_v, p.y); f32_vec_push(&self->v_tr_v, p.z);
    f32_vec_push(&self->v_tr_v, r.value.x); f32_vec_push(&self->v_tr_v, r.value.y);
    f32_vec_push(&self->v_tr_v, r.value.z); f32_vec_push(&self->v_tr_v, r.value.w);
    f32_vec_push(&self->v_tr_v, s.x); f32_vec_push(&self->v_tr_v, s.y); f32_vec_push(&self->v_tr_v, s.z);
}

static void put_row(purr_simulation *self, const int32_t slot, const uint8_t *value, const uint32_t stride, const uint8_t kind)
{
    if (self->show_here) hold_moved(self, slot, value, stride, kind);
    else if (kind == MOVED_BODY3) emit_b3_row(self, slot, value, stride);
    else if (kind == MOVED_BODY2) emit_b2_row(self, slot, value, stride);
    else emit_tr_row(self, slot, value, stride);
}

// The names of the bones a row's pose is of: the same Array every frame for one controller, decoded once, by which the
// runner knows the skeleton it bound still stands. NULL with no memory for it
static const gd_variant *anim_bones_of(purr_simulation *self, const purr_view_packet *cpkt, const uint8_t *val, const uint32_t stride)
{
    const purr_view_field *f = self->f_anim_controller;
    uint32_t controller = 0u;
    if (!val || f->size > sizeof controller || f->offset > stride || f->size > stride - f->offset) return NULL;
    memcpy(&controller, val + f->offset, f->size);
    for (uint32_t i = 0; i < self->anim_bones_count; i++) {
        if (self->anim_bones[i].controller == controller) return &self->anim_bones[i].names;
    }
    if (self->anim_bones_count == self->anim_bones_cap) {
        const uint32_t next = self->anim_bones_cap ? self->anim_bones_cap * 2u : 8u;
        controller_bones *grown = realloc(self->anim_bones, (size_t)next * sizeof *grown);
        if (!grown) return NULL;
        self->anim_bones = grown;
        self->anim_bones_cap = next;
    }
    controller_bones *is = &self->anim_bones[self->anim_bones_count++];
    is->controller = controller;
    decode_field_variant(self->schema, cpkt, val, stride, self->f_anim_bones, 0u, false, &is->names);
    return &is->names;
}

static bool emit_anim_row(purr_simulation *self, const purr_view_packet *cpkt, const int32_t slot, const uint8_t *val,
                          const uint32_t stride, variant_vec *poses_out)
{
    purr_view_list pose_list = {0};
    if (!purr_view_read_field_list(cpkt, val, stride, self->f_anim_pose, &pose_list)
        || pose_list.count == 0u || pose_list.element_size != 40u) {
        return true;
    }
    const gd_variant *names = anim_bones_of(self, cpkt, val, stride);
    if (!names) return true;
    const uint32_t bcount = pose_list.count;
    float *floats = (float *)malloc((size_t)bcount * 10u * sizeof(float));
    if (!floats) return true;
    memcpy(floats, pose_list.data, (size_t)bcount * 10u * sizeof(float));
    gd_variant vslot, vnames, vfloats;
    set_int(&vslot, slot);
    gd.variant_new_copy(&vnames, names);
    set_floats(&vfloats, floats, bcount * 10u);
    free(floats);
    if (!variant_vec_reserve(poses_out, 3u)) {
        gd.variant_destroy(&vslot);
        gd.variant_destroy(&vnames);
        gd.variant_destroy(&vfloats);
        return false;
    }
    poses_out->data[poses_out->count++] = vslot;
    poses_out->data[poses_out->count++] = vnames;
    poses_out->data[poses_out->count++] = vfloats;
    return true;
}

// The clips an animator shows, of one whose controller has them told: its slot, its controller's hash and how many, then
// each as animator.purr's ShownClip, which has five numbers
static void emit_anim_clips(purr_simulation *self, const purr_view_packet *cpkt, const int32_t slot, const uint8_t *val, const uint32_t stride)
{
    int32_t hash = 0;
    purr_view_list clips = {0};
    if (!self->f_anim_hash || !self->f_anim_clips || !purr_view_read_bytes_(val, stride, self->f_anim_hash->offset, &hash, sizeof hash) || !hash
        || !purr_view_read_field_list(cpkt, val, stride, self->f_anim_clips, &clips) || (clips.count && clips.element_size != 20u)) return;
    i32_vec_push(&self->v_clips, slot);
    i32_vec_push(&self->v_clips, hash);
    i32_vec_push(&self->v_clips, (int32_t)clips.count);
    for (uint32_t i = 0; i < clips.count; i++) {
        int32_t clip[5];
        memcpy(clip, purr_view_list_at(&clips, i), sizeof clip);
        for (size_t k = 0; k < 5; k++) i32_vec_push(&self->v_clips, clip[k]);
    }
}

// Puts a Skeleton3D's bones in a pose: `bones`, each of its numbers in the skeleton (-1 for one it hasn't), `pose`, ten
// numbers each. False where this Godot has other methods for it, and the runner does it
static void m_pose_skeleton(purr_simulation *self, const void *const *args, void *ret)
{
    (void)self;
    const GDExtensionObjectPtr skeleton = gd.object_of(gd.object_id_of(args[0]));
    const bool can = gd.bone_count && gd.bone_position && gd.bone_rotation && gd.bone_scale;
    gd_packed *bones = gd.internal_ints((GDExtensionVariantPtr)args[1]), *pose = gd.internal_floats((GDExtensionVariantPtr)args[2]);
    if (can && skeleton && bones && pose) {
        int64_t count = packed_size(gd.int32s_size, bones), has = 0;
        if (packed_size(gd.floats_size, pose) < count * 10) count = packed_size(gd.floats_size, pose) / 10;
        gd.ptrcall(gd.bone_count, skeleton, NULL, &has);
        const int32_t *to = count > 0 ? gd.int32s_at_const(bones, 0) : NULL;
        const float *at = count > 0 ? gd.floats_at_const(pose, 0) : NULL;
        for (int64_t i = 0; i < count; i++, at += 10) {
            const int64_t bone = to[i];
            if (bone < 0 || bone >= has) continue;
            gd.ptrcall(gd.bone_position, skeleton, (const GDExtensionConstTypePtr[]){&bone, at}, NULL);
            gd.ptrcall(gd.bone_rotation, skeleton, (const GDExtensionConstTypePtr[]){&bone, at + 3}, NULL);
            gd.ptrcall(gd.bone_scale, skeleton, (const GDExtensionConstTypePtr[]){&bone, at + 7}, NULL);
        }
    }
    set_bool(ret, can);
}

// Opens the frame's view packet, asks the shared layer what changed (purr/embed_shown.h), and returns a 31-element Array of
// only that (nil in slots that had no changes, avoiding empty container allocations in steady state):
//   [0] ok, [1] has_packet, [2] tick, [3] verified_tick, [4] alpha, [5] in_match, [6] player, [7] quit,
//   [8] gone_slots (PackedInt32Array|null), [9] spawned (PackedInt64Array stride 8|null),
//   [10] b3_slots (PackedInt32Array|null), [11] b3_vals (PackedFloat32Array stride 7|null),
//   [12] b2_slots (PackedInt32Array|null), [13] b2_vals (PackedFloat32Array stride 3|null),
//   [14] tr_slots (PackedInt32Array|null), [15] tr_vals (PackedFloat32Array stride 10|null),
//   [16] owner_changes (PackedInt32Array stride 2|null), [17] field_changes (named Array stride 4,
//        or for C# [PackedInt32Array records, ...other values], or null),
//   [18] events (Array stride 7|null), [19] logs (take_log's Array|null),
//   [20] singleton_changes (Array stride 3|null: [type_name, field_name, value]),
//   [21] animator_poses (Array stride 3|null: [slot, bone_names, floats]),
//   [22] parent_changes (PackedInt32Array stride 2|null: [child_slot, parent_slot (-1 if none)]),
//   [23] whether something became of the session since (bool: session_next has it),
//   [25] wheel_slots (PackedInt32Array|null), [26] wheel_vals (PackedFloat32Array stride 7|null: a VehicleWheel3D's
//        position and rotation on its body),
//   [27] kept_slots (PackedInt32Array|null), [28] kept_vals (PackedFloat32Array stride 11|null: where a node is on the bone
//        it's kept on, its position, rotation and scale, and 1 where code put it there),
//   [29] removed (Array stride 3|null: [class, slots whose entity hasn't it now, slots whose entity has it, or has it again],
//        of the classes _watch_removed was given),
//   [30] anim_clips (PackedByteArray|null: the clips animators show, as emit_anim_clips has them)
// With _show_here on, [10] to [15] and the changed fields the extension keeps are nil: _place and _write_fields have them.
static void m_view_step(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    self->moved_count = self->changed_count = 0;
    self->own_fields_new = false;
    gd_ref out;
    gd.new_array(&out, NULL);
    array_resize_to(&out, 31);

    if (!self->embed) {
        gd_variant v;
        set_bool(&v, false);
        array_put(&out, 0, &v);
        gd.from_type[GDEXTENSION_VARIANT_TYPE_ARRAY](ret, &out);
        gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&out);
        return;
    }

    // Drain any log records first; nil when empty (99.9% of frames).
    gd_variant said;
    if (take_said(self, &said)) array_put(&out, 19, &said);

    purr_embed_status st = {0};
    process.api.status_of(self->embed, &st);
    gd_variant news;
    set_bool(&news, session_told(self));
    array_put(&out, 23, &news);
    gd_variant guest;
    set_bool(&guest, st.state != 0 && !st.server);
    array_put(&out, 24, &guest);

    uint32_t pkt_size = 0;
    const uint8_t *raw = process.api.view(self->embed, &pkt_size);
    if (!raw || pkt_size == 0) {
        gd_variant v;
        set_bool(&v, true); array_put(&out, 0, &v);
        set_bool(&v, false); array_put(&out, 1, &v);
        set_int(&v, 0); array_put(&out, 2, &v);
        set_int(&v, 0); array_put(&out, 3, &v);
        set_float(&v, 0.0); array_put(&out, 4, &v);
        set_bool(&v, false); array_put(&out, 5, &v);
        set_int(&v, (int64_t)st.player); array_put(&out, 6, &v);
        set_bool(&v, st.quit != 0); array_put(&out, 7, &v);
        gd.from_type[GDEXTENSION_VARIANT_TYPE_ARRAY](ret, &out);
        gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&out);
        return;
    }

    char err[256] = "";
    lose_packet(self);
    if (!purr_shown_open(self->showing, &self->raw_pkt, raw, pkt_size, err, sizeof err)) {
        say(self, "Purr: %s", err[0] ? err : "invalid view packet");
        gd_variant v;
        set_bool(&v, false);
        array_put(&out, 0, &v);
        gd.from_type[GDEXTENSION_VARIANT_TYPE_ARRAY](ret, &out);
        gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&out);
        return;
    }

    bool rebuilt = false; // What is shown is of another build than it was bound by
    if (!self->schema || self->schema_hash != self->raw_pkt.game_hash) {
        rebuilt = self->showing != NULL;
        if (!refresh_schema(self)) {
            gd_variant v;
            set_bool(&v, false);
            array_put(&out, 0, &v);
            gd.from_type[GDEXTENSION_VARIANT_TYPE_ARRAY](ret, &out);
            gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&out);
            return;
        }
    }
    purr_shown_changes now;
    if (!follow(self) || !purr_shown_changes_of(self->showing, self->schema, &self->raw_pkt, &now)) {
        say(self, "Purr: out of memory while updating the view.");
        gd_variant v;
        set_bool(&v, false);
        array_put(&out, 0, &v);
        gd.from_type[GDEXTENSION_VARIANT_TYPE_ARRAY](ret, &out);
        gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&out);
        return;
    }

    self->now = now;
    self->frames_shown++;
    const purr_view_packet *cpkt = purr_shown_packet(self->showing);
    self->raw_current = true;
    gd_variant vh;
    set_bool(&vh, true); array_put(&out, 0, &vh);
    set_bool(&vh, true); array_put(&out, 1, &vh);
    set_int(&vh, (int64_t)cpkt->tick); array_put(&out, 2, &vh);
    set_int(&vh, (int64_t)cpkt->verified_tick); array_put(&out, 3, &vh);
    set_float(&vh, (double)cpkt->alpha); array_put(&out, 4, &vh);
    set_bool(&vh, cpkt->in_match); array_put(&out, 5, &vh);
    set_int(&vh, (int64_t)st.player); array_put(&out, 6, &vh);
    set_bool(&vh, st.quit != 0); array_put(&out, 7, &vh);

    self->v_gone.count = 0;
    self->v_b3_s.count = 0; self->v_b3_v.count = 0;
    self->v_b2_s.count = 0; self->v_b2_v.count = 0;
    self->v_tr_s.count = 0; self->v_tr_v.count = 0;
    self->v_wheel_s.count = 0; self->v_wheel_v.count = 0;
    self->v_kept_s.count = 0; self->v_kept_v.count = 0;
    self->v_clips.count = 0;
    self->v_own.count = 0;
    self->v_parents.count = 0;

    // 1. What goes and what comes. An entity that is shown as something else is both, under two slots.
    for (uint32_t i = 0; i < now.gone_count; i++)
        if (!is_level(self, &now, now.gone[i])) i32_vec_push(&self->v_gone, (int32_t)now.gone[i]);
    const uint32_t *again = rebuilt ? now.owned : NULL; // Every slot it held, as another build's first packet says all
    const uint32_t again_count = rebuilt ? now.owned_count : 0u;
    const size_t spawn_most = ((size_t)now.came_count + again_count) * 8u;
    int64_t *spawn_buf = spawn_most ? malloc(spawn_most * sizeof *spawn_buf) : NULL;
    uint32_t spawn_words = 0;
    for (int parts = 0; spawn_buf && parts < 2; parts++) {
        spawn_words += push_spawned(self, &now, again, again_count, parts != 0, spawn_buf + spawn_words);
        spawn_words += push_spawned(self, &now, now.came, now.came_count, parts != 0, spawn_buf + spawn_words);
    }
    for (uint32_t i = 0; i < now.came_count; i++) {
        purr_shown_hold(self->showing, now.came[i]);
        if (now.parents[now.came[i]] != PURR_PACKET_NONE) push_parent(self, &now, now.came[i]);
    }
    for (uint32_t i = 0; i < again_count; i++)
        if (now.parents[again[i]] != PURR_PACKET_NONE) push_parent(self, &now, again[i]);
    for (uint32_t i = 0; !rebuilt && i < now.parented_count; i++) push_parent(self, &now, now.parented[i]);

    // 2. Where they are. A body takes precedence over Transform, and a 3D body over a 2D one.
    const uint32_t places[] = {
        self->f_b3_pos != UINT32_MAX && self->f_b3_rot != UINT32_MAX ? self->t_box3d_body : UINT32_MAX,
        self->f_b2_pos != UINT32_MAX && self->f_b2_angle != UINT32_MAX ? self->t_box2d_body : UINT32_MAX,
        self->f_tr_pos != UINT32_MAX && self->f_tr_rot != UINT32_MAX && self->f_tr_scale != UINT32_MAX ? self->t_transform : UINT32_MAX,
    };
    for (uint8_t kind = MOVED_BODY3; kind <= MOVED_TRANSFORM; kind++) {
        purr_shown_values rows;
        if (places[kind] == UINT32_MAX) continue;
        purr_shown_first_of(self->showing, places, kind, &rows);
        for (uint32_t i = 0; i < rows.count; i++) put_row(self, (int32_t)rows.slots[i], rows.values[i], rows.stride, kind);
    }
    if (self->t_wheel_local != UINT32_MAX) {
        purr_shown_values rows;
        purr_shown_values_of(self->showing, self->t_wheel_local, &rows);
        for (uint32_t i = 0; i < rows.count; i++) emit_wheel_row(self, (int32_t)rows.slots[i], rows.values[i], rows.stride);
    }
    if (self->t_kept != UINT32_MAX) {
        purr_shown_values rows;
        purr_shown_values_of(self->showing, self->t_kept, &rows);
        for (uint32_t i = 0; i < rows.count; i++) emit_kept_row(self, (int32_t)rows.slots[i], rows.values[i], rows.stride);
    }
    for (uint32_t i = 0; !rebuilt && i < now.owned_count; i++) {
        if (is_level(self, &now, now.owned[i])) continue;
        i32_vec_push(&self->v_own, (int32_t)now.owned[i]);
        i32_vec_push(&self->v_own, now.shown[now.owned[i]].owner);
    }

    // Changed watched script-component fields (and their companion local fields), plus watched singletons.
    variant_vec fields_out = {0};
    // A binding change may introduce GDScript or refresh the selection mid-apply.
    const bool pack = self->pack_fields && !spawn_words && !self->v_gone.count;
    uint32_t field_cursor = 0;
    self->field_words.count = 0;
    for (uint32_t i = 0; i < self->watched_count; i++) {
        const uint32_t tid = self->watched_types[i];
        const purr_view_type *t = purr_view_schema_type(self->schema, tid);
        if (!t) continue;
        collect_watched_rows(self, cpkt, tid, t, pack, &field_cursor, &fields_out);
        if (t->local_type >= 0) collect_watched_rows(self, cpkt, (uint32_t)t->local_type, t, pack, &field_cursor, &fields_out);
    }
    variant_vec removed_out = {0};
    collect_removed(self, &removed_out);
    variant_vec singletons_out = {0};
    for (uint32_t i = 0; i < self->watched_singleton_count; i++) {
        const uint32_t sid = self->watched_singletons[i];
        const purr_view_type *t = purr_view_schema_type(self->schema, sid);
        if (!t) continue;
        collect_watched_singleton(self, cpkt, t, t->name, &singletons_out);
        if (t->local_type >= 0) {
            const purr_view_type *local = purr_view_schema_type(self->schema, (uint32_t)t->local_type);
            collect_watched_singleton(self, cpkt, local, t->name, &singletons_out);
        }
    }

    // Deterministic animator bone poses (Animator.Animated local `pose` and `boneNames`).
    variant_vec poses_out = {0};
    if (self->t_animated_local != UINT32_MAX) {
        purr_shown_values rows;
        purr_shown_values_of(self->showing, self->t_animated_local, &rows);
        for (uint32_t i = 0; i < rows.count; i++) {
            emit_anim_clips(self, cpkt, (int32_t)rows.slots[i], rows.values[i], rows.stride);
            if (!emit_anim_row(self, cpkt, (int32_t)rows.slots[i], rows.values[i], rows.stride, &poses_out)) break;
        }
    }

    // Events, from the embed's own packet. One that goes has its slot still, which its Destroyed is heard by.
    variant_vec events_out = {0};
    if (self->raw_pkt.events_count > 0) {
        purr_view_event_iter eit;
        purr_view_event_iter_begin(&eit, &self->raw_pkt);
        purr_view_event ev;
        while (purr_view_event_iter_next(&eit, &ev)) {
            const purr_view_type *et = purr_view_schema_type(self->schema, ev.type_id);
            if (!et) continue;
            const bool has_target = ev.target_birth != 0u || ev.target_lineage != 0u;
            const int32_t target_slot = has_target ? slot_of(self, ev.target_birth, ev.target_lineage) : -1;
            if (has_target && target_slot < 0) {
                const char *en = et->name ? et->name : "";
                if (strncmp(en, "Godot.Views.", 12) != 0 && strncmp(en, "PurrShown_", 10) != 0
                    && strncmp(en, "PurrShownVerified_", 18) != 0 && strncmp(en, "Changed<", 8) != 0) {
                    continue;
                }
            }
            if (self->show_here) hold_event(self, &ev, target_slot);
            else push_event(self, &(held_event){.event = ev, .slot = target_slot}, &events_out);
        }
    }

    for (uint32_t i = 0; i < self->v_gone.count; i++) unbind_node(self, self->v_gone.data[i]);

    // Pack only non-empty buffers into the return Array (nil elsewhere).
    if (self->v_gone.count > 0) {
        gd_variant v; set_int32s(&v, self->v_gone.data, self->v_gone.count); array_put(&out, 8, &v);
    }
    if (spawn_buf && spawn_words > 0) {
        gd_variant v; set_int64s(&v, spawn_buf, spawn_words); array_put(&out, 9, &v);
    }
    free(spawn_buf);
    if (self->v_b3_s.count > 0) {
        gd_variant vs, vv;
        set_int32s(&vs, self->v_b3_s.data, self->v_b3_s.count); array_put(&out, 10, &vs);
        set_floats(&vv, self->v_b3_v.data, self->v_b3_v.count); array_put(&out, 11, &vv);
    }
    if (self->v_b2_s.count > 0) {
        gd_variant vs, vv;
        set_int32s(&vs, self->v_b2_s.data, self->v_b2_s.count); array_put(&out, 12, &vs);
        set_floats(&vv, self->v_b2_v.data, self->v_b2_v.count); array_put(&out, 13, &vv);
    }
    if (self->v_tr_s.count > 0) {
        gd_variant vs, vv;
        set_int32s(&vs, self->v_tr_s.data, self->v_tr_s.count); array_put(&out, 14, &vs);
        set_floats(&vv, self->v_tr_v.data, self->v_tr_v.count); array_put(&out, 15, &vv);
    }
    if (self->v_own.count > 0) {
        gd_variant v; set_int32s(&v, self->v_own.data, self->v_own.count); array_put(&out, 16, &v);
    }
    if (fields_out.count > 0) {
        if (pack)
            set_int32s(&fields_out.data[0], self->field_words.data, self->field_words.count);
        gd_variant v; variant_vec_to_array(&fields_out, &v); array_put(&out, 17, &v);
    } else {
        free(fields_out.data);
    }
    if (events_out.count > 0) {
        gd_variant v; variant_vec_to_array(&events_out, &v); array_put(&out, 18, &v);
    } else {
        free(events_out.data);
    }
    if (removed_out.count > 0) {
        gd_variant v; variant_vec_to_array(&removed_out, &v); array_put(&out, 29, &v);
    } else {
        free(removed_out.data);
    }
    if (singletons_out.count > 0) {
        gd_variant v; variant_vec_to_array(&singletons_out, &v); array_put(&out, 20, &v);
    } else {
        free(singletons_out.data);
    }
    if (poses_out.count > 0) {
        gd_variant v; variant_vec_to_array(&poses_out, &v); array_put(&out, 21, &v);
    } else {
        free(poses_out.data);
    }
    if (self->v_parents.count > 0) {
        gd_variant v; set_int32s(&v, self->v_parents.data, self->v_parents.count); array_put(&out, 22, &v);
    }
    if (self->v_wheel_s.count > 0) {
        gd_variant vs, vv;
        set_int32s(&vs, self->v_wheel_s.data, self->v_wheel_s.count); array_put(&out, 25, &vs);
        set_floats(&vv, self->v_wheel_v.data, self->v_wheel_v.count); array_put(&out, 26, &vv);
    }
    if (self->v_kept_s.count > 0) {
        gd_variant vs, vv;
        set_int32s(&vs, self->v_kept_s.data, self->v_kept_s.count); array_put(&out, 27, &vs);
        set_floats(&vv, self->v_kept_v.data, self->v_kept_v.count); array_put(&out, 28, &vv);
    }
    if (self->v_clips.count > 0) {
        gd_variant v; set_bytes(&v, (const uint8_t *)self->v_clips.data, self->v_clips.count * 4u); array_put(&out, 30, &v);
    }

    gd.from_type[GDEXTENSION_VARIANT_TYPE_ARRAY](ret, &out);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&out);
}

// What Godot calls a value of the game's, to who gave another
static void godot_label(void *user, const purr_view_shape *s, char *out, const size_t size)
{
    static const char *const floats[] = {"", "a float", "a Vector2", "a Vector3", "a Vector4"}, *const ints[] = {"", "an int", "a Vector2i", "a Vector3i", "a Vector4i"},
                      *const matrices[] = {"", "", "a Transform2D", "a Basis", "a Projection"};
    const char *is = "", *type = s->type_name;
    (void)user;
    switch (s->kind) {
    case PURR_SHAPE_BOOL: is = "a bool"; break;
    case PURR_SHAPE_BYTE:
    case PURR_SHAPE_LONG: is = "an int"; break;
    case PURR_SHAPE_CHAR: is = "a letter's code, an int,"; break;
    case PURR_SHAPE_INT: is = ints[s->dim]; break;
    case PURR_SHAPE_FLOAT:
    case PURR_SHAPE_DOUBLE: is = floats[s->dim]; break;
    case PURR_SHAPE_MATRIX:
    case PURR_SHAPE_DOUBLE_MATRIX: is = matrices[s->dim]; break;
    case PURR_SHAPE_QUATERNION: is = "a Quaternion"; break;
    case PURR_SHAPE_COLOR: is = "a Color"; break;
    case PURR_SHAPE_RECT: is = "a Rect2"; break;
    case PURR_SHAPE_TEXT: is = "a String"; break;
    case PURR_SHAPE_ENTITY: is = "a node in the match"; break;
    case PURR_SHAPE_PLAYER: is = "a player's number"; break;
    case PURR_SHAPE_ENUM: snprintf(out, size, "an int of the enum `%s`", type); return;
    case PURR_SHAPE_PREFAB: snprintf(out, size, "a scene's number (`%s`)", type); return;
    case PURR_SHAPE_STRUCT:
        switch (rect_of(s)) {
        case GDEXTENSION_VARIANT_TYPE_RECT2: snprintf(out, size, "a Rect2"); return;
        case GDEXTENSION_VARIANT_TYPE_RECT2I: snprintf(out, size, "a Rect2i"); return;
        case GDEXTENSION_VARIANT_TYPE_AABB: snprintf(out, size, "an AABB"); return;
        default: break;
        }
        snprintf(out, size, "a Dictionary with the fields of `%s`", type); return;
    case PURR_SHAPE_MAP: snprintf(out, size, "a Dictionary (`%s`)", type); return;
    case PURR_SHAPE_LIST:
    case PURR_SHAPE_SET:
    case PURR_SHAPE_ARRAY: snprintf(out, size, "an Array (`%s`)", type); return;
    default: return;
    }
    snprintf(out, size, "%s", is);
}

static bool dict_get_int(const gd_ref *d, const char *key, int64_t *out)
{
    gd_variant k;
    set_text(&k, key, strlen(key));
    GDExtensionVariantPtr slot = gd.dictionary_at_const(d, &k);
    gd.variant_destroy(&k);
    if (!slot || gd.variant_get_type(slot) != GDEXTENSION_VARIANT_TYPE_INT) return false;
    *out = variant_int(slot);
    return true;
}

static bool give(purr_view_writer *w, GDExtensionConstVariantPtr v);

static bool give_array(purr_view_writer *w, GDExtensionConstVariantPtr v)
{
    gd_ref arr;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_ARRAY](&arr, (GDExtensionVariantPtr)v);
    const int64_t count = array_size_of(&arr);
    bool ok = purr_view_write_items(w, (uint64_t)count);
    for (int64_t i = 0; ok && i < count; i++) ok = give(w, gd.array_at_const(&arr, (GDExtensionInt)i));
    gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&arr);
    return ok;
}

// A rectangle or a box, a Rect2i where a Rect2 is wanted too
static bool give_rect(purr_view_writer *w, GDExtensionConstVariantPtr v, const GDExtensionVariantType tv)
{
    const purr_view_shape *s = purr_view_write_next(w);
    const GDExtensionVariantType wanted = s ? rect_of(s) : GDEXTENSION_VARIANT_TYPE_NIL;
    const bool whole = tv == GDEXTENSION_VARIANT_TYPE_RECT2I;
    float f[6];
    int32_t n[4];
    gd.to_type[tv](whole ? (void *)n : (void *)f, (GDExtensionVariantPtr)v);
    if (wanted == GDEXTENSION_VARIANT_TYPE_RECT2 && whole) {
        for (int i = 0; i < 4; i++) f[i] = (float)n[i];
    } else if (wanted != tv) {
        if (tv == GDEXTENSION_VARIANT_TYPE_RECT2) return purr_view_write_lanes(w, PURR_SHAPE_RECT, 0u, f);
        return purr_view_write_refuse(w, whole ? "a Rect2i" : "an AABB");
    }
    const uint32_t dim = wanted == GDEXTENSION_VARIANT_TYPE_AABB ? 3u : 2u; // Its position, then its size
    if (!purr_view_write_struct(w)) return false;
    if (wanted == GDEXTENSION_VARIANT_TYPE_RECT2I) return purr_view_write_lanes(w, PURR_SHAPE_INT, 2u, n) && purr_view_write_lanes(w, PURR_SHAPE_INT, 2u, n + 2);
    return purr_view_write_lanes(w, PURR_SHAPE_FLOAT, dim, f) && purr_view_write_lanes(w, PURR_SHAPE_FLOAT, dim, f + dim);
}

// An entity, a map or a struct, whichever is wanted
static bool give_dictionary(purr_view_writer *w, GDExtensionConstVariantPtr v)
{
    const purr_view_shape *s = purr_view_write_next(w);
    gd_ref dict;
    bool ok = false;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_DICTIONARY](&dict, (GDExtensionVariantPtr)v);
    if (s && s->kind == PURR_SHAPE_ENTITY) {
        int64_t birth = 0, lineage = 0;
        ok = dict_get_int(&dict, "birth", &birth) && dict_get_int(&dict, "lineage", &lineage)
                 ? purr_view_write_entity(w, (purr_entity){(uint64_t)birth, (uint64_t)lineage})
                 : purr_view_write_refuse(w, "a Dictionary without its `birth` and `lineage`");
    } else if (s && s->kind == PURR_SHAPE_MAP) {
        gd_variant asked;
        gd_ref method = string_name("keys");
        GDExtensionCallError error = {0};
        gd.variant_call((GDExtensionVariantPtr)v, &method, NULL, 0, &asked, &error);
        gd.destroy[GDEXTENSION_VARIANT_TYPE_STRING_NAME](&method);
        if (error.error == GDEXTENSION_CALL_OK && gd.variant_get_type(&asked) == GDEXTENSION_VARIANT_TYPE_ARRAY) {
            gd_ref keys;
            gd.to_type[GDEXTENSION_VARIANT_TYPE_ARRAY](&keys, &asked);
            const int64_t count = array_size_of(&keys);
            ok = purr_view_write_pairs(w, (uint64_t)count);
            for (int64_t i = 0; ok && i < count; i++) {
                const GDExtensionConstVariantPtr key = gd.array_at_const(&keys, (GDExtensionInt)i);
                ok = give(w, key) && give(w, gd.dictionary_at_const(&dict, key));
            }
            gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&keys);
        } else {
            ok = purr_view_write_refuse(w, "a Dictionary whose keys can't be read");
        }
        gd.variant_destroy(&asked);
    } else if (s && s->kind == PURR_SHAPE_STRUCT && rect_of(s) == GDEXTENSION_VARIANT_TYPE_NIL) {
        ok = purr_view_write_struct(w);
        for (uint32_t i = w->b->schema->types[s->ref].field_count; ok && i > 0u; i--) {
            const char *name = purr_view_write_next_field(w)->name;
            gd_variant key, got;
            GDExtensionBool valid = 0;
            set_text(&key, name, strlen(name));
            gd.variant_get_keyed(v, &key, &got, &valid);
            gd.variant_destroy(&key);
            ok = valid ? give(w, &got) : purr_view_write_missing(w);
            gd.variant_destroy(&got);
        }
    } else {
        ok = purr_view_write_refuse(w, "a Dictionary");
    }
    gd.destroy[GDEXTENSION_VARIANT_TYPE_DICTIONARY](&dict);
    return ok;
}

// A Packed*Array, its numbers side by side
static bool give_packed(purr_view_writer *w, GDExtensionConstVariantPtr v, const GDExtensionVariantType tv)
{
#define PACKED(name, type, kind, dim) \
    case GDEXTENSION_VARIANT_TYPE_##type: { \
        gd_packed p; \
        gd.to_type[tv](&p, (GDExtensionVariantPtr)v); \
        const int64_t count = packed_size(gd.name##_size, &p); \
        const bool ok = purr_view_write_packed(w, PURR_SHAPE_##kind, dim, count > 0 ? gd.name##_at_const(&p, 0) : NULL, (uint64_t)count); \
        gd.destroy[tv](&p); \
        return ok; \
    }
    switch (tv) {
    PACKED(bytes, PACKED_BYTE_ARRAY, BYTE, 1u)
    PACKED(int32s, PACKED_INT32_ARRAY, INT, 1u)
    PACKED(int64s, PACKED_INT64_ARRAY, LONG, 1u)
    PACKED(floats, PACKED_FLOAT32_ARRAY, FLOAT, 1u)
    PACKED(float64s, PACKED_FLOAT64_ARRAY, DOUBLE, 1u)
    PACKED(vec2s, PACKED_VECTOR2_ARRAY, FLOAT, 2u)
    PACKED(vec3s, PACKED_VECTOR3_ARRAY, FLOAT, 3u)
    PACKED(vec4s, PACKED_VECTOR4_ARRAY, FLOAT, 4u)
    PACKED(colors, PACKED_COLOR_ARRAY, COLOR, 0u)
    default: return purr_view_write_refuse(w, "a value of another type");
    }
#undef PACKED
}

// A value of Godot's, written where the match wants one (purr/embed_view.h, purr_view_writer). False once one isn't what
// the match takes there: the writer has why
static bool give(purr_view_writer *w, GDExtensionConstVariantPtr v)
{
    float f[16];
    int32_t n[4];
    const GDExtensionVariantType tv = gd.variant_get_type(v);
#define LANES(type, kind, dim, into) \
    case GDEXTENSION_VARIANT_TYPE_##type: \
        gd.to_type[tv](into, (GDExtensionVariantPtr)v); \
        return purr_view_write_lanes(w, PURR_SHAPE_##kind, dim, into);
    switch (tv) {
    case GDEXTENSION_VARIANT_TYPE_NIL: {
        // A null where a command wants its text, its list or its map is a value forgotten, not an empty one
        const purr_view_shape *s = purr_view_write_next(w);
        if (w->depth == 0 && w->b->type->kind == PURR_VIEW_TYPE_COMMAND && s && s->handles && s->kind != PURR_SHAPE_OPTIONAL)
            return purr_view_write_refuse(w, "nothing");
        return purr_view_write_nothing(w);
    }
    case GDEXTENSION_VARIANT_TYPE_BOOL: return purr_view_write_bool(w, variant_bool(v));
    case GDEXTENSION_VARIANT_TYPE_INT: return purr_view_write_int(w, variant_int(v));
    case GDEXTENSION_VARIANT_TYPE_FLOAT: return purr_view_write_float(w, variant_float(v));
    LANES(VECTOR2, FLOAT, 2u, f)
    LANES(VECTOR3, FLOAT, 3u, f)
    LANES(VECTOR4, FLOAT, 4u, f)
    LANES(VECTOR2I, INT, 2u, n)
    LANES(VECTOR3I, INT, 3u, n)
    LANES(VECTOR4I, INT, 4u, n)
    LANES(QUATERNION, QUATERNION, 0u, f)
    LANES(COLOR, COLOR, 0u, f)
    case GDEXTENSION_VARIANT_TYPE_RECT2:
    case GDEXTENSION_VARIANT_TYPE_RECT2I:
    case GDEXTENSION_VARIANT_TYPE_AABB: return give_rect(w, v, tv);
    LANES(PROJECTION, MATRIX, 4u, f)
    case GDEXTENSION_VARIANT_TYPE_BASIS: { // Kept by rows, and the match's by columns
        gd.to_type[tv](f, (GDExtensionVariantPtr)v);
        const float columns[9] = {f[0], f[3], f[6], f[1], f[4], f[7], f[2], f[5], f[8]};
        return purr_view_write_lanes(w, PURR_SHAPE_MATRIX, 3u, columns);
    }
    case GDEXTENSION_VARIANT_TYPE_TRANSFORM2D:
        gd.to_type[tv](f, (GDExtensionVariantPtr)v);
        if (f[4] != 0.0f || f[5] != 0.0f) return purr_view_write_refuse(w, "a Transform2D with an origin, which the match's has no place for");
        return purr_view_write_lanes(w, PURR_SHAPE_MATRIX, 2u, f);
    case GDEXTENSION_VARIANT_TYPE_STRING:
    case GDEXTENSION_VARIANT_TYPE_STRING_NAME: {
        char *text = variant_text(v);
        const bool ok = text && purr_view_write_text(w, text, strlen(text));
        free(text);
        return ok;
    }
    case GDEXTENSION_VARIANT_TYPE_DICTIONARY: return give_dictionary(w, v);
    case GDEXTENSION_VARIANT_TYPE_ARRAY:
    case GDEXTENSION_VARIANT_TYPE_PACKED_STRING_ARRAY: return give_array(w, v);
    case GDEXTENSION_VARIANT_TYPE_OBJECT: return purr_view_write_refuse(w, "an Object that isn't a node of the match");
    default: return give_packed(w, v, tv);
    }
#undef LANES
}

// The values of a command or a worker (`what`), one for each field of the builder's type, begun, in their order. False,
// said, for a count or a value that isn't the type's.
static bool give_values(purr_simulation *self, const char *what, const char *name, const gd_ref *values)
{
    const purr_view_type *t = self->cmd_builder.type;
    const int64_t count = array_size_of(values);
    if (count != (int64_t)t->field_count) {
        char params[512] = "";
        size_t at = 0;
        for (uint32_t i = 0; i < t->field_count && at + 4 < sizeof params; i++) {
            char label[160] = "";
            godot_label(NULL, t->fields[i].shape, label, sizeof label);
            at += (size_t)snprintf(params + at, sizeof params - at, "%s%s: %s", i ? ", " : "", t->fields[i].name, label[0] ? label : t->fields[i].type_name);
        }
        say(self, "Purr: %s `%s` takes %u value%s (%s), but %lld %s passed.",
            what, name, (unsigned)t->field_count, t->field_count == 1u ? "" : "s",
            params[0] ? params : "none", (long long)count, count == 1 ? "was" : "were");
        return false;
    }
    char subject[200];
    purr_view_writer w;
    snprintf(subject, sizeof subject, "%s `%s`", what, name);
    purr_view_write_begin(&w, &self->cmd_builder, subject, godot_label, NULL);
    for (uint32_t i = 0; i < t->field_count; i++) {
        if (purr_view_write_field(&w, i) && give(&w, gd.array_at_const(values, (GDExtensionInt)i))) continue;
        say(self, "Purr: %s.", w.why);
        return false;
    }
    return true;
}

// Encodes and sends a named command via purr_view_cmd_begin_named (defaults + typed fields + UTF-8/list tail).
static void m_send_command(purr_simulation *self, const void *const *args, void *ret)
{
    if (!running(self, "send_command()")) {
        set_bool(ret, false);
        return;
    }
    if (!self->schema && !refresh_schema(self)) {
        set_bool(ret, false);
        return;
    }
    char *cmd_name = variant_text(args[0]);
    const uint64_t birth = (uint64_t)variant_int(args[1]);
    const uint64_t lineage = (uint64_t)variant_int(args[2]);
    gd_ref values;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_ARRAY](&values, (GDExtensionVariantPtr)args[3]);
    bool ok = false;

    if (!cmd_name || !purr_view_cmd_begin_named(&self->cmd_builder, self->schema, cmd_name)) {
        say(self, "Purr: no command `%s`. Write `#@command` above it ([Command] in C#) and build again.",
            cmd_name ? cmd_name : "");
        goto done;
    }
    if (!give_values(self, "command", cmd_name, &values)) goto done;
    const purr_view_type *t = self->cmd_builder.type;

    const uint8_t *payload = NULL;
    uint32_t payload_size = 0;
    if (!purr_view_cmd_finish(&self->cmd_builder, &payload, &payload_size)) {
        say(self, "Purr: couldn't send command `%s`.", cmd_name);
        goto done;
    }
    ok = process.api.command(self->embed, t->id, birth, lineage, payload, payload_size);
    if (!ok) {
        say(self, "Purr: `%s` wasn't sent: %s", cmd_name, process.api.refused(self->embed));
    }

done:
    gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&values);
    free(cmd_name);
    set_bool(ret, ok);
}

// The player's input a script of this machine sets, by its struct's name and a Dictionary
// of its fields: [0] set, [1] kept for a game still starting, [2] refused, and last_error says why. A field the
// Dictionary hasn't is the lowering's own (the camera's, which Sample fills).
enum { INPUT_SET, INPUT_LATER, INPUT_REFUSED };

static int set_input(purr_simulation *self, const char *name, GDExtensionConstVariantPtr fields)
{
    if (!self->embed || (!self->schema && !refresh_schema(self))) return INPUT_LATER;
    const purr_view_type *own = purr_view_schema_find_input(self->schema, name);
    if (!own) {
        char has[512];
        const uint32_t count = purr_view_schema_input_names(self->schema, "GodotInput", has, sizeof has);
        if (count > 1) {
            say(self, "Purr: %s isn't an input of this game's, so setting it did nothing. The game's inputs are %s: pass one of "
                      "those, or build the game again if you just renamed it.", name, has);
        } else if (count) {
            say(self, "Purr: %s isn't this game's input, so setting it did nothing. The game's input is %s: pass that, or build "
                      "the game again if you just renamed it.", name, has);
        } else {
            say(self, "Purr: %s isn't in the running game as its input, so setting it did nothing. Take it as a parameter of a "
                      "simulated function that runs each tick and build the game again.", name);
        }
        return INPUT_REFUSED;
    }
    if (!purr_view_cmd_begin(&self->cmd_builder, self->schema, own->id)) {
        say(self, "Purr: couldn't set the input %s.", name);
        return INPUT_REFUSED;
    }
    char subject[200];
    purr_view_writer w;
    snprintf(subject, sizeof subject, "input `%s`", name);
    purr_view_write_begin(&w, &self->cmd_builder, subject, godot_label, NULL);
    for (uint32_t i = 0; i < own->field_count; i++) {
        gd_variant key, got;
        GDExtensionBool valid = 0;
        set_text(&key, own->fields[i].name, strlen(own->fields[i].name));
        gd.variant_get_keyed(fields, &key, &got, &valid);
        gd.variant_destroy(&key);
        const bool ok = !valid || (purr_view_write_field(&w, i) && give(&w, &got));
        gd.variant_destroy(&got);
        if (!ok) {
            say(self, "Purr: %s.", w.why);
            return INPUT_REFUSED;
        }
    }
    const uint8_t *bytes = NULL;
    uint32_t size = 0;
    if (!purr_view_cmd_finish(&self->cmd_builder, &bytes, &size)) {
        say(self, "Purr: the input %s wasn't set: there is no memory left for it.", name);
        return INPUT_REFUSED;
    }
    if (process.api.local_value(self->embed, own->id, 0u, 0u, bytes, size)) return INPUT_SET;
    say(self, "Purr: the input %s wasn't set: %s", name, process.api.refused(self->embed));
    return INPUT_REFUSED;
}

// Why nothing of the match can be changed from here now, "" where it can: what Godot's Inspector says of the values it shows
// of a played game's nodes (runtime/purr_inspected.gd)
static void m_match_fixed(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    const char *why = self->embed ? process.api.match_fixed(self->embed) : "the game isn't running.";
    set_text(ret, why, strlen(why));
}

// Has a change made there go into the match: of the entity birth/lineage, the field of the type at a place of the schema,
// one of its local fields' too, to the one value in an Array. Gives "", or why it wasn't changed.
static void m_change_field(purr_simulation *self, const void *const *args, void *ret)
{
    char why[1024] = "the game isn't running.";
    const purr_view_type *t = self->embed && (self->schema || refresh_schema(self)) ? purr_view_schema_type(self->schema, (uint32_t)variant_int(args[2])) : NULL;
    char *name = variant_text(args[3]);
    uint32_t at = 0;
    const purr_view_field *f = t && name ? purr_view_type_find_field(t, name, &at) : NULL;
    gd_ref values;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_ARRAY](&values, (GDExtensionVariantPtr)args[4]);
    if (t && (!f || array_size_of(&values) != 1 || !purr_view_cmd_begin_change(&self->cmd_builder, self->schema, t->id))) {
        snprintf(why, sizeof why, "the match has no such value.");
    } else if (t) {
        char subject[200];
        purr_view_writer w;
        const uint8_t *bytes = NULL;
        uint32_t size = 0;
        const uint64_t birth = (uint64_t)variant_int(args[0]), lineage = (uint64_t)variant_int(args[1]);
        snprintf(subject, sizeof subject, "`%s`", t->kind == PURR_VIEW_TYPE_LOCAL && t->owner_type >= 0
                     ? purr_view_schema_type(self->schema, (uint32_t)t->owner_type)->name : t->name);
        purr_view_write_begin(&w, &self->cmd_builder, subject, godot_label, NULL);
        if (!purr_view_write_field(&w, at) || !give(&w, gd.array_at_const(&values, 0))) {
            snprintf(why, sizeof why, "%s.", w.why);
        } else if (!purr_view_cmd_finish_field(&self->cmd_builder, at, &bytes, &size)) {
            snprintf(why, sizeof why, "there is no memory left for it.");
        } else {
            const bool done = (t->kind == PURR_VIEW_TYPE_LOCAL ? process.api.local_field : process.api.match_field)(self->embed, t->id, f->offset, birth, lineage, bytes, size);
            snprintf(why, sizeof why, "%s", done ? "" : process.api.refused(self->embed));
        }
    }
    gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&values);
    free(name);
    set_text(ret, why, strlen(why));
}

static void m_set_input(purr_simulation *self, const void *const *args, void *ret)
{
    char *name = variant_text(args[0]);
    set_int(ret, name ? set_input(self, name, args[1]) : INPUT_REFUSED);
    free(name);
}

// Only borrow a packed array after checking its exact Variant type. Converting the
// Variant to a fresh packed array here would detach it on the first write.
typedef union native_scalar { int32_t i; float f; bool b; } native_scalar;

static bool native_slot(purr_native_arg *slot, native_scalar *value, const int type, GDExtensionVariantPtr v)
{
    slot->address = (uintptr_t)value;
    slot->count = -1;
    slot->stride = 4;
    switch (type) {
    case GDEXTENSION_VARIANT_TYPE_INT:
        slot->shape = 3;
        if (v) value->i = (int32_t)variant_int(v);
        return true;
    case GDEXTENSION_VARIANT_TYPE_FLOAT:
        slot->shape = 5;
        if (v) value->f = (float)variant_float(v);
        return true;
    case GDEXTENSION_VARIANT_TYPE_BOOL:
        slot->shape = 1;
        slot->stride = 1;
        if (v) value->b = variant_bool(v);
        return true;
    case GDEXTENSION_VARIANT_TYPE_PACKED_INT32_ARRAY:
    case GDEXTENSION_VARIANT_TYPE_PACKED_FLOAT32_ARRAY: {
        if (!v) return false;
        const bool floats = type == GDEXTENSION_VARIANT_TYPE_PACKED_FLOAT32_ARRAY;
        gd_packed *p = (floats ? gd.internal_floats : gd.internal_ints)(v);
        if (!p) return false;
        const int64_t n = packed_size(floats ? gd.floats_size : gd.int32s_size, p);
        if (n < 0 || n > INT32_MAX) return false;
        slot->count = (int32_t)n;
        slot->shape = floats ? 5 : 3;
        slot->address = !n ? 0 : floats ? (uintptr_t)gd.floats_at(p, 0) : (uintptr_t)gd.int32s_at(p, 0);
        return true;
    }
    default: return false;
    }
}

#if PURR_GODOT_IOS
extern int32_t purr_native_call(uint32_t, const purr_native_arg *, uint32_t) __attribute__((weak_import));
#endif

static void m_open_workers(purr_simulation *self, const void *const *args, void *ret)
{
    char *folder = variant_text(args[0]);
    bool ok = !self->embed && folder && load_embed(self, folder);
    free(folder);
    if (ok) {
#if PURR_GODOT_IOS
        self->embed = process.api.workers_create(process.game, purr_host_library_shape());
#else
        char why[512] = "";
        char *path = variant_text(args[1]);
        if (!self->native_library && path && *path) self->native_library = purr_embed_open_library(path, why, sizeof why);
        free(path);
        if (self->native_library) {
            const purr_host_game *(*entry)(void) = (const purr_host_game *(*)(void))purr_embed_find(self->native_library, "purr_host_library");
            uint64_t (*shape)(void) = (uint64_t (*)(void))purr_embed_find(self->native_library, "purr_host_library_shape");
            if (entry && shape) self->embed = process.api.workers_create(entry(), shape());
        }
#endif
        self->standalone = self->embed != NULL;
    }
    set_bool(ret, ok && self->standalone);
}

static void m_workers_frame(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    if (self->standalone) process.api.workers_frame(self->embed);
    gd.variant_new_nil(ret);
}

static void m_native_call(purr_simulation *self, const void *const *args, void *ret)
{
    if (!self->native_call && !self->native_library) {
#if PURR_GODOT_IOS
        self->native_call = purr_native_call;
#else
        char why[512] = "";
        char *path = variant_text(args[0]);
        void *library = path && *path ? purr_embed_open_library(path, why, sizeof why) : NULL;
        free(path);
        if (library) {
            self->native_library = library;
            self->native_call = (purr_native_fn)purr_embed_find(library, "purr_native_call");
        }
#endif
    }
    const int result = (int)variant_int(args[2]);
    gd_ref values, list;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_ARRAY](&values, (GDExtensionVariantPtr)args[3]);
    gd.new_array(&list, NULL);
    const int64_t count = array_size_of(&values);
    purr_native_arg slots[9] = {0};
    native_scalar data[9] = {0};
    bool ok = self->native_call && count >= 0 && count <= 8 &&
        (result == GDEXTENSION_VARIANT_TYPE_NIL || native_slot(slots, data, result, NULL));
    for (int i = 1; ok && i <= count; i++) {
        GDExtensionVariantPtr value = gd.array_at(&values, i - 1);
        ok = native_slot(slots + i, data + i, gd.variant_get_type(value), value);
    }
    if (ok && self->native_call((uint32_t)variant_int(args[1]), slots, (uint32_t)count + 1) == 1) {
        gd_variant item;
        if (result == GDEXTENSION_VARIANT_TYPE_INT) set_int(&item, data[0].i);
        else if (result == GDEXTENSION_VARIANT_TYPE_FLOAT) set_float(&item, data[0].f);
        else if (result == GDEXTENSION_VARIANT_TYPE_BOOL) set_bool(&item, data[0].b);
        else gd.variant_new_nil(&item);
        array_resize_to(&list, 1);
        array_put(&list, 0, &item);
    }
    gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&values);
    gd.from_type[GDEXTENSION_VARIANT_TYPE_ARRAY](ret, &list);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&list);
}

// Long work on the game's worker threads (purr/embed.h, purr_embed_work): the game's `[Embed] local worker`s, which
// GDScript's Simulated.worker and C#'s [Worker] methods start. A worker's values
// are written as a command's are (give_values, above), and what it returns is read as a frame's values are.

// A worker's place among the schema's by the name its code has there (`Terrain_build_heights`), or -1 for none
static void m_worker(purr_simulation *self, const void *const *args, void *ret)
{
    int64_t place = -1;
    if (self->embed && (self->schema || refresh_schema(self))) {
        char *name = variant_text(args[0]);
        if (name) place = purr_view_schema_find_worker(self->schema, name);
        free(name);
    }
    set_int(ret, place);
}

// Starts the worker `worker` (its place) at `priority` (0 normal, 1 urgent, 2 background) with `values`, one for each
// of its parameters in their order: the work's number, or 0, said, for values that aren't its and for a game that
// didn't take it
static void m_work(purr_simulation *self, const void *const *args, void *ret)
{
    uint64_t work = 0;
    if (!running(self, "work()") || (!self->schema && !refresh_schema(self))) {
        set_int(ret, 0);
        return;
    }
    const int64_t place = variant_int(args[0]);
    const int64_t priority = variant_int(args[1]);
    gd_ref values;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_ARRAY](&values, (GDExtensionVariantPtr)args[2]);
    if (place < 0 || place >= (int64_t)self->schema->worker_count || priority < 0 || priority > 2) {
        say(self, "Purr: work() was asked for worker %lld at priority %lld, and the game has %u workers and priorities 0 to 2. "
                  "Take the worker's number from worker(name).",
            (long long)place, (long long)priority, (unsigned)self->schema->worker_count);
        goto done;
    }
    const purr_view_worker *w = &self->schema->workers[place];
    const uint8_t *payload = NULL;
    uint32_t payload_size = 0;
    if (w->inputs >= 0) {
        if (!purr_view_cmd_begin(&self->cmd_builder, self->schema, (uint32_t)w->inputs)) {
            say(self, "Purr: couldn't start worker `%s`.", w->name);
            goto done;
        }
        if (!give_values(self, "worker", w->name, &values)) goto done;
        if (!purr_view_cmd_finish(&self->cmd_builder, &payload, &payload_size)) {
            say(self, "Purr: couldn't start worker `%s`.", w->name);
            goto done;
        }
    } else if (array_size_of(&values) != 0) {
        say(self, "Purr: worker `%s` takes no values, but %lld %s passed.", w->name, (long long)array_size_of(&values),
            array_size_of(&values) == 1 ? "was" : "were");
        goto done;
    }
    work = process.api.work(self->embed, (uint32_t)place, (uint32_t)priority, payload, payload_size);
    if (!work) {
        say(self, "Purr: worker `%s` wasn't started: %s", w->name, process.api.refused(self->embed));
    }

done:
    gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&values);
    set_int(ret, (int64_t)work);
}

// The next work that stopped being pending since this was last asked, each given once: 0 for none
static void m_work_next(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    set_int(ret, self->embed ? (int64_t)process.api.work_next(self->embed) : 0);
}

// What became of `work` (purr_embed_work_state: 1 pending, 2 a result, 3 refused, 0 unknown) and, with a result, what
// the worker returned (nothing for one that returns nothing), refused, why: [state, value]. `lists` says how it gives a
// list: -1 packed, 0 as an Array, a Variant type as an Array of it (decode_result).
static void m_work_result(purr_simulation *self, const void *const *args, void *ret)
{
    const uint64_t work = (uint64_t)variant_int(args[0]);
    const int64_t lists = variant_int(args[1]);
    const uint8_t *bytes = NULL;
    uint32_t size = 0;
    purr_embed_work_state state = self->embed ? process.api.work_result(self->embed, work, &bytes, &size) : PURR_EMBED_WORK_UNKNOWN;
    gd_variant items[2];
    bool decoded = false;
    const char *why = state == PURR_EMBED_WORK_REFUSED ? process.api.refused(self->embed) : NULL;
    if (state == PURR_EMBED_WORK_RESULT && (self->schema || refresh_schema(self))) {
        purr_view_packet pkt;
        char error[160] = "";
        if (!bytes || !purr_view_packet_open(&pkt, bytes, size, error, sizeof error)) {
            state = PURR_EMBED_WORK_REFUSED;
            why = "the running game returned what this addon can't read. Build the game again.";
        } else {
            purr_view_section_iter it;
            purr_view_section sec;
            purr_view_section_iter_begin(&it, &pkt);
            while (!decoded && purr_view_section_iter_next(&it, &sec)) {
                if (sec.kind != PURR_PACKET_SINGLETON) continue;
                const purr_view_type *t = purr_view_schema_type(self->schema, sec.type_id);
                uint32_t stride = 0;
                const uint8_t *value = purr_view_section_singleton_value(&sec, &stride);
                const purr_view_field *f = t && t->kind == PURR_VIEW_TYPE_WORK ? purr_view_type_find_field(t, "value", NULL) : NULL;
                if (!value || !f) continue;
                decode_result(self->schema, &pkt, value, stride, f, lists < GDEXTENSION_VARIANT_TYPE_VARIANT_MAX ? lists : 0, &items[1]);
                decoded = true;
            }
        }
    }
    if (why) {
        set_text(&items[1], why, strlen(why));
    } else if (!decoded) {
        gd.variant_new_nil(&items[1]);
    }
    set_int(&items[0], (int64_t)state);
    gd_ref list;
    gd.new_array(&list, NULL);
    array_resize_to(&list, 2);
    for (int i = 0; i < 2; i++) {
        GDExtensionVariantPtr slot = gd.array_at(&list, i);
        gd.variant_destroy(slot);
        memcpy(slot, &items[i], sizeof items[i]); // moved in
    }
    gd.from_type[GDEXTENSION_VARIANT_TYPE_ARRAY](ret, &list);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&list);
}

// Done with `work`: its result is freed, and one still pending is abandoned
static void m_work_end(purr_simulation *self, const void *const *args, void *ret)
{
    if (self->embed) process.api.work_end(self->embed, (uint64_t)variant_int(args[0]));
    gd.variant_new_nil(ret);
}

// Another priority for `work` while it waits for a thread
static void m_work_priority(purr_simulation *self, const void *const *args, void *ret)
{
    const int64_t priority = variant_int(args[1]);
    if (self->embed && priority >= 0 && priority <= 2) {
        process.api.work_priority(self->embed, (uint64_t)variant_int(args[0]), (uint32_t)priority);
    }
    gd.variant_new_nil(ret);
}

// The request's number, which session_next() says how it went by; 0 for one that does nothing. That is said by the embed, in
// the game's words, among what take_log gives; last_error() has it too
static void m_request(purr_simulation *self, const void *const *args, void *ret)
{
    if (!running(self, "request()")) {
        set_int(ret, 0);
        return;
    }
    const int64_t kind = variant_int(args[0]);
    char *text = variant_text(args[1]);
    const int64_t number = variant_int(args[2]);
    menu_opening(self);
    const uint32_t request = process.api.request(self->embed, (purr_session_request_kind)kind, text && text[0] ? text : NULL,
                                                 (uint32_t)number);
    if (!request) say(self, "Purr: %s", process.api.refused(self->embed));
    free(text);
    set_int(ret, request);
}

static void m_command(purr_simulation *self, const void *const *args, void *ret)
{
    if (!running(self, "command()")) {
        set_bool(ret, false);
        return;
    }
    const int64_t type = variant_int(args[0]);
    const uint64_t birth = (uint64_t)variant_int(args[1]), lineage = (uint64_t)variant_int(args[2]);
    gd_packed value;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](&value, (GDExtensionVariantPtr)args[3]);
    const int64_t size = packed_size(gd.bytes_size, &value);
    const uint8_t *bytes = size > 0 ? gd.bytes_at_const(&value, 0) : NULL;
    const bool ok = process.api.command(self->embed, type >= 0 && type < UINT32_MAX ? (uint32_t)type : UINT32_MAX, birth, lineage,
                                        bytes, size < UINT32_MAX ? (uint32_t)size : UINT32_MAX);
    if (!ok) say(self, "Purr: command type %lld wasn't sent: %s", (long long)type, process.api.refused(self->embed));
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](&value);
    set_bool(ret, ok);
}

// What the simulation's code asks of the player's camera and screen, worked out by the runner this frame (its
// sampler, from godot.json's `screen`), written into the game's local singleton of that name, which the input's Sample
// copies. The numbers fill its fields in order: a number, a vector's parts, a struct's fields;
// what's missing is zero. False, writing nothing, where the game has no such singleton or the build no local writes.
static uint32_t local_numbers(const purr_view_schema *schema, const purr_view_field *f, uint8_t *into, uint32_t offset,
                              const float *values, uint32_t at, uint32_t n, int depth)
{
    uint8_t *place = into + offset + f->offset;
    const uint32_t parts = f->dim > 1u ? f->dim : 1u;
    switch (f->kind) {
    case PURR_VIEW_FIELD_FLOAT:
        for (uint32_t d = 0; d < parts && (d + 1u) * 4u <= f->size; d++) {
            const float v = at < n ? values[at++] : 0.0f;
            memcpy(place + d * 4u, &v, 4u);
        }
        return at;
    case PURR_VIEW_FIELD_INT:
        for (uint32_t d = 0; d < parts && (d + 1u) * 4u <= f->size; d++) {
            const int32_t v = at < n ? (int32_t)values[at++] : 0;
            memcpy(place + d * 4u, &v, 4u);
        }
        return at;
    case PURR_VIEW_FIELD_BOOL:
        *place = (uint8_t)(at < n && values[at++] != 0.0f);
        return at;
    case PURR_VIEW_FIELD_STRUCT: {
        const purr_view_type *t = f->ref >= 0 && depth < 8 ? purr_view_schema_type(schema, (uint32_t)f->ref) : NULL;
        for (uint32_t i = 0; t && i < t->field_count; i++)
            at = local_numbers(schema, &t->fields[i], into, offset + f->offset, values, at, n, depth + 1);
        return at;
    }
    default:
        return at;
    }
}

static bool local_write(purr_simulation *self, const char *name, const float *values, int64_t n)
{
    bool ok = false;
    if (self->embed && name && n >= 0 && (self->schema || refresh_schema(self))) {
        const purr_view_type *t = purr_view_schema_find_type(self->schema, name);
        uint8_t *bytes = t && t->size > 0u && t->size <= 65536u ? calloc(1u, t->size) : NULL;
        if (bytes) {
            uint32_t at = 0;
            for (uint32_t i = 0; i < t->field_count; i++)
                at = local_numbers(self->schema, &t->fields[i], bytes, 0u, values, at, (uint32_t)n, 0);
            ok = process.api.local_value(self->embed, t->id, 0u, 0u, bytes, t->size);
            free(bytes);
        }
    }
    return ok;
}

static void m_local_singleton(purr_simulation *self, const void *const *args, void *ret)
{
    char *name = variant_text(args[0]);
    gd_packed values;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_PACKED_FLOAT32_ARRAY](&values, (GDExtensionVariantPtr)args[1]);
    const int64_t n = packed_size(gd.floats_size, &values);
    const bool ok = local_write(self, name, n > 0 ? gd.floats_at_const(&values, 0) : NULL, n);
    free(name);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_FLOAT32_ARRAY](&values);
    set_bool(ret, ok);
}

// purr/embed.h's calls that take and give plain values, passed on as they are
// <embed_api calls>
static void m_player_camera(purr_simulation *self, const void *const *args, void *ret)
{
    if (self->embed) process.api.player_camera(self->embed, variant_float(args[0]), variant_float(args[1]), variant_float(args[2]), variant_float(args[3]), variant_float(args[4]), variant_float(args[5]), (float)variant_float(args[6]), (float)variant_float(args[7]), (float)variant_float(args[8]), (float)variant_float(args[9]), (float)variant_float(args[10]), variant_bool(args[11]));
    gd.variant_new_nil(ret);
}

static void m_hears_verified(purr_simulation *self, const void *const *args, void *ret)
{
    if (self->embed) process.api.hears_verified(self->embed, variant_bool(args[0]));
    gd.variant_new_nil(ret);
}

static void m_player_at(purr_simulation *self, const void *const *args, void *ret)
{
    const int64_t place = variant_int(args[0]);
    set_int(ret, self->embed && place >= 0 && place <= UINT32_MAX ? (int64_t)process.api.player_at(self->embed, (uint32_t)place) : 0);
}

static void m_travel_keep(purr_simulation *self, const void *const *args, void *ret)
{
    if (self->embed) process.api.travel_keep(self->embed, (float)variant_float(args[0]));
    gd.variant_new_nil(ret);
}

static void m_pause(purr_simulation *self, const void *const *args, void *ret)
{
    set_bool(ret, self->embed && process.api.pause(self->embed, variant_bool(args[0])));
}

static void m_step_tick(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    set_bool(ret, self->embed && process.api.step(self->embed));
}

static void m_show_tick(purr_simulation *self, const void *const *args, void *ret)
{
    const int64_t tick = variant_int(args[0]);
    set_bool(ret, self->embed && tick >= 0 && tick <= UINT32_MAX && process.api.show(self->embed, (uint32_t)tick));
}

static void m_continue_from_here(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    set_bool(ret, self->embed && process.api.go_on(self->embed));
}

static void m_replay_end(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    if (self->embed) process.api.replay_end(self->embed);
    gd.variant_new_nil(ret);
}

static void m_background(purr_simulation *self, const void *const *args, void *ret)
{
    if (self->embed) process.api.background(self->embed, variant_bool(args[0]));
    gd.variant_new_nil(ret);
}

static void m_profile(purr_simulation *self, const void *const *args, void *ret)
{
    if (self->embed) process.api.profile(self->embed, variant_bool(args[0]));
    gd.variant_new_nil(ret);
}

static void m_profile_clear(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    if (self->embed) process.api.profile_clear(self->embed);
    gd.variant_new_nil(ret);
}

static void m_desync_check(purr_simulation *self, const void *const *args, void *ret)
{
    if (self->embed) process.api.desync_check(self->embed, variant_bool(args[0]));
    gd.variant_new_nil(ret);
}

static void m_correction_smoothing(purr_simulation *self, const void *const *args, void *ret)
{
    if (self->embed) process.api.correction_smoothing(self->embed, (float)variant_float(args[0]));
    gd.variant_new_nil(ret);
}

static void m_timeout(purr_simulation *self, const void *const *args, void *ret)
{
    const int64_t seconds = variant_int(args[0]);
    if (self->embed && seconds >= 0 && seconds <= UINT32_MAX) process.api.timeout(self->embed, (uint32_t)seconds);
    gd.variant_new_nil(ret);
}

static void m_late_join(purr_simulation *self, const void *const *args, void *ret)
{
    const int64_t how = variant_int(args[0]);
    if (self->embed && how >= INT32_MIN && how <= INT32_MAX) process.api.late_join(self->embed, (int32_t)how);
    gd.variant_new_nil(ret);
}

static void m_network_says_lost(purr_simulation *self, const void *const *args, void *ret)
{
    if (self->embed) process.api.network_says_lost(self->embed, variant_bool(args[0]));
    gd.variant_new_nil(ret);
}

static void m_network_reliable(purr_simulation *self, const void *const *args, void *ret)
{
    const int64_t serial = variant_int(args[0]);
    if (self->embed && serial >= 0 && serial <= UINT32_MAX) process.api.network_reliable(self->embed, (uint32_t)serial, variant_bool(args[1]));
    gd.variant_new_nil(ret);
}

static void m_network_takes_codes(purr_simulation *self, const void *const *args, void *ret)
{
    if (self->embed) process.api.network_takes_codes(self->embed, variant_bool(args[0]));
    gd.variant_new_nil(ret);
}

static void m_consensus_registers(purr_simulation *self, const void *const *args, void *ret)
{
    if (self->embed) process.api.consensus_registers(self->embed, variant_bool(args[0]));
    gd.variant_new_nil(ret);
}

static void m_proof_wanted(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    set_bool(ret, self->embed && process.api.proof_wanted(self->embed));
}
// </embed_api>

// Edits in every editor of a match (purr/embed.h), for a game an editor plays
static void m_edits_next(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    const char *line = self->embed ? process.api.edits_next(self->embed) : NULL;
    set_text(ret, line ? line : "", line ? strlen(line) : 0);
}

static void m_edits_take(purr_simulation *self, const void *const *args, void *ret)
{
    char *line = variant_text(args[0]);
    set_bool(ret, self->embed && line && process.api.edits_take(self->embed, line));
    free(line);
}

static void m_recording(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    uint32_t size = 0;
    const uint8_t *bytes = self->embed ? process.api.recording(self->embed, &size) : NULL;
    set_bytes(ret, bytes, bytes ? size : 0);
}

static void m_replay(purr_simulation *self, const void *const *args, void *ret)
{
    gd_packed value;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](&value, (GDExtensionVariantPtr)args[0]);
    const int64_t size = packed_size(gd.bytes_size, &value);
    const uint8_t *bytes = size > 0 ? gd.bytes_at_const(&value, 0) : NULL;
    const bool ok = self->embed && bytes && size > 0 && size <= UINT32_MAX &&
                    process.api.replay(self->embed, bytes, (uint32_t)size);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](&value);
    set_bool(ret, ok);
}

static void m_save_checkpoint(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    uint32_t size = 0;
    purr_embed_checkpoint made;
    const uint8_t *bytes = running(self, "save_checkpoint()") ? process.api.checkpoint_save_bytes(self->embed, &size, &made) : NULL;
    if (self->embed && !bytes) say(self, "Purr: %s.", made.said);
    set_bytes(ret, bytes, bytes ? size : 0);
}

static void m_load_checkpoint(purr_simulation *self, const void *const *args, void *ret)
{
    gd_packed value;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](&value, (GDExtensionVariantPtr)args[0]);
    const int64_t size = packed_size(gd.bytes_size, &value);
    const uint8_t *bytes = size > 0 ? gd.bytes_at_const(&value, 0) : NULL;
    purr_embed_checkpoint made;
    const bool ok = running(self, "load_checkpoint()") &&
                    process.api.checkpoint_load_bytes(self->embed, bytes, size <= UINT32_MAX ? (uint32_t)size : 0u, &made);
    if (self->embed && !ok) say(self, "Purr: %s.", made.said);
    snprintf(self->lost, sizeof self->lost, "%s", ok ? made.lost : "");
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](&value);
    set_bool(ret, ok);
}

static void m_checkpoint_lost(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    set_text(ret, self->lost, strlen(self->lost));
}

static void m_travel_status(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    gd_ref d;
    gd.new_dictionary(&d, NULL);
    if (self->embed) {
        purr_embed_travel t;
        process.api.travel_of(self->embed, &t);
        put_int(&d, "state", t.state);
        put_int(&d, "first", t.first);
        put_int(&d, "kept", t.kept);
        put_int(&d, "last", t.last);
        put_int(&d, "shown", t.shown);
        put_int(&d, "tick_rate", t.tick_rate);
        put_bool(&d, "paused", t.state == PURR_TRAVEL_PAUSED || (t.state == PURR_TRAVEL_REPLAY && !t.playing));
        put_bool(&d, "replaying", t.state == PURR_TRAVEL_REPLAY);
        put_bool(&d, "playing", t.playing != 0);
        put_int(&d, "checked", t.checked);
        put_int(&d, "differs", t.differs);
        put_int(&d, "unreadable", t.unreadable);
        put_int(&d, "other_build", t.other_build);
        put_bool(&d, "background", t.background != 0);
        put_int(&d, "followed", t.followed);
        char hex[20];
        snprintf(hex, sizeof hex, "%016llx", (unsigned long long)t.hash);
        put_text(&d, "hash", hex, sizeof hex);
        snprintf(hex, sizeof hex, "%016llx", (unsigned long long)t.expected);
        put_text(&d, "expected", hex, sizeof hex);
        snprintf(hex, sizeof hex, "%016llx", (unsigned long long)t.got);
        put_text(&d, "got", hex, sizeof hex);
        put_text(&d, "why", t.why, sizeof t.why);
        put_text(&d, "refused", t.refused, sizeof t.refused);
        put_int(&d, "fields_reset", t.fields_reset);
        put_int(&d, "entities_dropped", t.entities_dropped);
        put_int(&d, "tasks_dropped", t.tasks_dropped);
        put_int(&d, "can", t.can);
        put_text(&d, "words", process.api.words(self->embed, PURR_WORDS_TRAVEL), SIZE_MAX);
        put_text(&d, "note", process.api.words(self->embed, PURR_WORDS_TRAVEL_NOTE), SIZE_MAX);
    }
    gd.from_type[GDEXTENSION_VARIANT_TYPE_DICTIONARY](ret, &d);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_DICTIONARY](&d);
}

static void m_inspect_packet(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    uint32_t size = 0;
    const uint8_t *bytes = self->embed ? process.api.inspect(self->embed, &size) : NULL;
    set_bytes(ret, bytes, bytes ? size : 0);
}

// ...and what the profiler's tab shows of the last seconds, laid out as purr_embed_profile_window says: empty before it
static void m_profile_window(purr_simulation *self, const void *const *args, void *ret)
{
    uint32_t size = 0;
    const uint8_t *shown = self->embed ? process.api.profile_window(self->embed, (float)variant_float(args[0]), &size) : NULL;
    set_bytes(ret, shown, shown ? size : 0);
}

// ---------------------------------------------------------------------------
// The match's network, supplied by Godot (purr/embed.h, "The match's network from the other program"): the runner's
// GDScript carries the datagrams on Godot's sockets, and these hand them across

static void m_network_supply(purr_simulation *self, const void *const *args, void *ret)
{
    const int64_t datagram = variant_int(args[1]);
    if (running(self, "network_supply()"))
        process.api.network_supply(self->embed, variant_bool(args[0]), datagram > 0 && datagram <= UINT32_MAX ? (uint32_t)datagram : 0u);
    gd.variant_new_nil(ret);
}

static void m_network_of(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    gd_ref d;
    gd.new_dictionary(&d, NULL);
    if (self->embed) {
        purr_embed_network n;
        process.api.network_of(self->embed, &n);
        put_int(&d, "ask", n.ask);
        put_int(&d, "serial", n.serial);
        put_int(&d, "port", n.port);
        put_int(&d, "datagram", n.datagram);
        put_bool(&d, "supplied", n.supplied != 0);
        put_bool(&d, "connected", n.connected != 0);
        put_bool(&d, "moved", n.moved != 0);
        put_bool(&d, "migrates", n.migrates != 0);
        put_text(&d, "text", n.text, sizeof n.text);
    }
    gd.from_type[GDEXTENSION_VARIANT_TYPE_DICTIONARY](ret, &d);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_DICTIONARY](&d);
}

static uint32_t serial_of(const void *v)
{
    const int64_t s = variant_int(v);
    return s >= 0 && s <= UINT32_MAX ? (uint32_t)s : 0u;
}

static void m_network_address(purr_simulation *self, const void *const *args, void *ret)
{
    char *text = variant_text(args[1]);
    if (running(self, "network_address()")) process.api.network_address(self->embed, serial_of(args[0]), text ? text : "");
    free(text);
    gd.variant_new_nil(ret);
}

static void m_network_peer(purr_simulation *self, const void *const *args, void *ret)
{
    const int64_t peer = variant_int(args[1]);
    set_bool(ret, running(self, "network_peer()") && peer >= 0 && peer <= UINT32_MAX &&
                      process.api.network_peer(self->embed, serial_of(args[0]), (uint32_t)peer, variant_bool(args[2])));
}

static void m_network_failed(purr_simulation *self, const void *const *args, void *ret)
{
    const int64_t reason = variant_int(args[1]);
    char *message = variant_text(args[2]);
    set_bool(ret, running(self, "network_failed()") && reason >= 0 && reason <= UINT32_MAX &&
                      process.api.network_failed(self->embed, serial_of(args[0]), (uint32_t)reason,
                                                 message && message[0] ? message : NULL));
    free(message);
}

// A batch as purr/embed.h lays it out: records of {u32 peer, u32 size, the datagram padded to 4 bytes}
static void m_network_in(purr_simulation *self, const void *const *args, void *ret)
{
    if (!running(self, "network_in()")) {
        set_int(ret, 0);
        return;
    }
    gd_packed value;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](&value, (GDExtensionVariantPtr)args[1]);
    const int64_t size = packed_size(gd.bytes_size, &value);
    const uint8_t *bytes = size > 0 ? gd.bytes_at_const(&value, 0) : NULL;
    const uint32_t taken = bytes && size <= UINT32_MAX
                               ? process.api.network_in(self->embed, serial_of(args[0]), bytes, (uint32_t)size) : 0u;
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](&value);
    set_int(ret, taken);
}

static void m_network_out(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    uint32_t size = 0;
    const uint8_t *batch = self->embed ? process.api.network_out(self->embed, &size) : NULL;
    set_bytes(ret, batch, batch ? size : 0);
}

// ---------------------------------------------------------------------------
// Who the players are (purr/embed.h): the runner's GDScript asks the game's MatchAuthenticator for a proof as this
// machine joins and for an answer as it hosts (purr_authentication.gd), and these hand both across

static void m_authenticates(purr_simulation *self, const void *const *args, void *ret)
{
    if (running(self, "authenticates()")) {
        process.api.authenticates(self->embed, variant_bool(args[0]) ? PURR_EMBED_WHO_CHECKED : PURR_EMBED_WHO_ANYONE);
    }
    gd.variant_new_nil(ret);
}

static void m_prove(purr_simulation *self, const void *const *args, void *ret)
{
    gd.variant_new_nil(ret);
    if (!running(self, "prove()")) return;
    gd_packed value;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](&value, (GDExtensionVariantPtr)args[0]);
    const int64_t size = packed_size(gd.bytes_size, &value);
    const uint8_t *bytes = size > 0 ? gd.bytes_at_const(&value, 0) : NULL;
    process.api.prove(self->embed, bytes, size > 0 ? size <= UINT32_MAX ? (uint32_t)size : UINT32_MAX : 0u);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](&value);
}

// "" where the game's script said nothing of why: the embed's own words then
static void m_prove_failed(purr_simulation *self, const void *const *args, void *ret)
{
    char *message = variant_text(args[0]);
    if (running(self, "prove_failed()")) process.api.prove_failed(self->embed, message && message[0] ? message : NULL);
    free(message);
    gd.variant_new_nil(ret);
}

// The next proof to check, as [its id, its bytes]; empty with none
static void m_check_next(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    gd_ref out;
    gd.new_array(&out, NULL);
    purr_embed_check check;
    if (self->embed && process.api.check_next(self->embed, &check)) {
        array_resize_to(&out, 2);
        gd_variant v;
        set_int(&v, (int64_t)check.id);
        array_put(&out, 0, &v);
        set_bytes(&v, check.proof, check.size);
        array_put(&out, 1, &v);
    }
    gd.from_type[GDEXTENSION_VARIANT_TYPE_ARRAY](ret, &out);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&out);
}

static void m_check_answer(purr_simulation *self, const void *const *args, void *ret)
{
    const int64_t id = variant_int(args[0]);
    char *account = variant_text(args[1]), *message = variant_text(args[2]);
    const size_t size = account ? strlen(account) : 0;
    set_bool(ret, running(self, "check_answer()") && size <= UINT32_MAX &&
                      process.api.check_answer(self->embed, (uint64_t)id, size ? (const uint8_t *)account : NULL, (uint32_t)size,
                                               message ? message : ""));
    free(account);
    free(message);
}

// A check that broke rather than say no: the player isn't let in, told so in the embed's words
static void m_check_failed(purr_simulation *self, const void *const *args, void *ret)
{
    set_bool(ret, running(self, "check_failed()") &&
                      process.api.check_answer(self->embed, (uint64_t)variant_int(args[0]), NULL, 0u, NULL));
}

// ---------------------------------------------------------------------------
// A Consensus room this machine opens with a build its project doesn't know: the editor
// that runs the game registers it, asked by runtime/purr_consensus.gd.

// [the simulation's ID in hex, its most players] while the room waits for it, [] otherwise
static void m_consensus_unregistered(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    gd_ref out;
    gd.new_array(&out, NULL);
    uint8_t simulation[32];
    uint32_t players = 0;
    if (self->embed &&
        process.api.consensus_unregistered(self->embed, simulation, &players)) {
        char hex[2 * sizeof simulation + 1];
        for (size_t i = 0; i < sizeof simulation; i++) snprintf(hex + 2 * i, 3, "%02x", simulation[i]);
        array_resize_to(&out, 2);
        gd_variant v;
        set_text(&v, hex, sizeof hex - 1);
        array_put(&out, 0, &v);
        set_int(&v, players);
        array_put(&out, 1, &v);
    }
    gd.from_type[GDEXTENSION_VARIANT_TYPE_ARRAY](ret, &out);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&out);
}

// "" once it's registered, or why it couldn't be
static void m_consensus_registered(purr_simulation *self, const void *const *args, void *ret)
{
    char *why = variant_text(args[0]);
    if (self->embed) process.api.consensus_registered(self->embed, why ? why : "");
    free(why);
    gd.variant_new_nil(ret);
}

// ---------------------------------------------------------------------------
// Input: what Godot's window read, as purr/embed.h's purr_embed_input says it

// The keys and the buttons as Godot numbers them, in purr/devices.h's order (tools/keys.mjs has the table). `location`
// is InputEventKey.location (1 left, 2 right) for the keys there are two of.
static int purr_key(const int64_t key, const int64_t location)
{
    switch (key) {
    // <embed_api godotKeys>
    case 65: return 0; // a
    case 66: return 1; // b
    case 67: return 2; // c
    case 68: return 3; // d
    case 69: return 4; // e
    case 70: return 5; // f
    case 71: return 6; // g
    case 72: return 7; // h
    case 73: return 8; // i
    case 74: return 9; // j
    case 75: return 10; // k
    case 76: return 11; // l
    case 77: return 12; // m
    case 78: return 13; // n
    case 79: return 14; // o
    case 80: return 15; // p
    case 81: return 16; // q
    case 82: return 17; // r
    case 83: return 18; // s
    case 84: return 19; // t
    case 85: return 20; // u
    case 86: return 21; // v
    case 87: return 22; // w
    case 88: return 23; // x
    case 89: return 24; // y
    case 90: return 25; // z
    case 48: return 26; // digit0
    case 49: return 27; // digit1
    case 50: return 28; // digit2
    case 51: return 29; // digit3
    case 52: return 30; // digit4
    case 53: return 31; // digit5
    case 54: return 32; // digit6
    case 55: return 33; // digit7
    case 56: return 34; // digit8
    case 57: return 35; // digit9
    case 32: return 36; // space
    case 4194309: return 37; // enter
    case 4194305: return 38; // escape
    case 4194306: return 39; // tab
    case 4194308: return 40; // backspace
    case 4194311: return 41; // insert
    case 4194312: return 42; // delete
    case 4194317: return 43; // home
    case 4194318: return 44; // end
    case 4194323: return 45; // pageUp
    case 4194324: return 46; // pageDown
    case 4194320: return 47; // upArrow
    case 4194322: return 48; // downArrow
    case 4194319: return 49; // leftArrow
    case 4194321: return 50; // rightArrow
    case 4194325: return location == 2 ? 52 : 51; // leftShift, rightShift
    case 4194326: return location == 2 ? 54 : 53; // leftCtrl, rightCtrl
    case 4194328: return location == 2 ? 56 : 55; // leftAlt, rightAlt
    case 4194329: return 57; // capsLock
    case 4194332: return 58; // f1
    case 4194333: return 59; // f2
    case 4194334: return 60; // f3
    case 4194335: return 61; // f4
    case 4194336: return 62; // f5
    case 4194337: return 63; // f6
    case 4194338: return 64; // f7
    case 4194339: return 65; // f8
    case 4194340: return 66; // f9
    case 4194341: return 67; // f10
    case 4194342: return 68; // f11
    case 4194343: return 69; // f12
    case 45: return 70; // minus
    case 61: return 71; // equals
    case 91: return 72; // leftBracket
    case 93: return 73; // rightBracket
    case 92: return 74; // backslash
    case 59: return 75; // semicolon
    case 39: return 76; // quote
    case 44: return 77; // comma
    case 46: return 78; // period
    case 47: return 79; // slash
    case 96: return 80; // backquote
    case 4194438: return 81; // numpad0
    case 4194439: return 82; // numpad1
    case 4194440: return 83; // numpad2
    case 4194441: return 84; // numpad3
    case 4194442: return 85; // numpad4
    case 4194443: return 86; // numpad5
    case 4194444: return 87; // numpad6
    case 4194445: return 88; // numpad7
    case 4194446: return 89; // numpad8
    case 4194447: return 90; // numpad9
    case 4194310: return 91; // numpadEnter
    case 4194437: return 92; // numpadPlus
    case 4194435: return 93; // numpadMinus
    case 4194433: return 94; // numpadMultiply
    case 4194434: return 95; // numpadDivide
    case 4194436: return 96; // numpadPeriod
    // </embed_api>
    default: return -1;
    }
}

// <embed_api godotMouse>
static const uint8_t godot_mouse[] = {1, 2, 3, 8, 9};
// </embed_api>
// <embed_api godotPad>
static const uint8_t godot_pad[] = {0, 1, 2, 3, 9, 10, 7, 8, 6, 4, 11, 12, 13, 14};
// </embed_api>
#define COUNT(array) ((int)(sizeof(array) / sizeof(array)[0]))

// The buttons of `held`, a bit each by Godot's number less `first`
static uint32_t buttons_of(const uint8_t *numbers, const int count, const int first, const int64_t held)
{
    uint32_t buttons = 0;
    for (int i = 0; i < count; i++) buttons |= (uint32_t)((uint64_t)held >> (numbers[i] - first) & 1u) << i;
    return buttons;
}

// Told as it happens: a key that goes down is pressed in the next frame even if it's let go before
static void m_input_key(purr_simulation *self, const void *const *args, void *ret)
{
    const int key = purr_key(variant_int(args[0]), variant_int(args[1]));
    if (key >= 0) {
        uint8_t *held = &self->input.keys[key / 8];
        const uint8_t bit = (uint8_t)(1u << (key % 8));
        if (!variant_bool(args[2])) *held &= (uint8_t)~bit;
        else if (!(*held & bit)) {
            *held |= bit;
            self->input.keys_pressed[key / 8] |= bit;
        }
    }
    set_bool(ret, key >= 0);
}

// ...and a button of the mouse (Godot's MouseButton) and of the pad (JoyButton) that went down
static void m_input_mouse_press(purr_simulation *self, const void *const *args, void *ret)
{
    const int64_t button = variant_int(args[0]);
    if (button >= 1 && button < 63) self->input.mouse_pressed |= buttons_of(godot_mouse, COUNT(godot_mouse), 0, INT64_C(1) << button);
    gd.variant_new_nil(ret);
}

static void m_input_pad_press(purr_simulation *self, const void *const *args, void *ret)
{
    const int64_t button = variant_int(args[0]);
    if (button >= 0 && button < 63) self->input.gamepad_pressed |= buttons_of(godot_pad, COUNT(godot_pad), 0, INT64_C(1) << button);
    gd.variant_new_nil(ret);
}

// `button_mask`: Godot's, bit 0 its button 1
static void m_input_mouse(purr_simulation *self, const void *const *args, void *ret)
{
    self->input.mouse_x = (float)variant_float(args[0]);
    self->input.mouse_y = (float)variant_float(args[1]);
    self->input.mouse_buttons = buttons_of(godot_mouse, COUNT(godot_mouse), 1, variant_int(args[2]));
    self->input.mouse_locked = variant_bool(args[3]);
    gd.variant_new_nil(ret);
}

static void m_input_motion(purr_simulation *self, const void *const *args, void *ret)
{
    self->input.moved_x += (float)variant_float(args[0]);
    self->input.moved_y += (float)variant_float(args[1]);
    self->input.wheel_x += (float)variant_float(args[2]);
    self->input.wheel_y += (float)variant_float(args[3]);
    gd.variant_new_nil(ret);
}

static void m_input_text(purr_simulation *self, const void *const *args, void *ret)
{
    const int64_t c = variant_int(args[0]);
    if (c > 0 && c <= 0x10FFFF && self->input.text_count < PURR_TEXT_MAX) self->input.text[self->input.text_count++] = (uint32_t)c;
    gd.variant_new_nil(ret);
}

// `joy_button_mask`: bit i JoyButton i
static void m_input_gamepad(purr_simulation *self, const void *const *args, void *ret)
{
    purr_embed_input *in = &self->input;
    in->gamepad = variant_bool(args[0]);
    in->left_x = (float)variant_float(args[1]);
    in->left_y = (float)variant_float(args[2]);
    in->right_x = (float)variant_float(args[3]);
    in->right_y = (float)variant_float(args[4]);
    in->left_trigger = (float)variant_float(args[5]);
    in->right_trigger = (float)variant_float(args[6]);
    in->gamepad_buttons = buttons_of(godot_pad, COUNT(godot_pad), 0, variant_int(args[7]));
    gd.variant_new_nil(ret);
}

#if PURR_GODOT_GETS || defined(_WIN32)
static void set_list(void *ret, const gd_variant *items, const int count)
{
    gd_ref list;
    gd.new_array(&list, NULL);
    array_resize_to(&list, count);
    for (int i = 0; i < count; i++) {
        GDExtensionVariantPtr slot = gd.array_at(&list, i);
        gd.variant_destroy(slot);
        memcpy(slot, &items[i], sizeof items[i]); // moved in
    }
    gd.from_type[GDEXTENSION_VARIANT_TYPE_ARRAY](ret, &list);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_ARRAY](&list);
}
#endif

#if PURR_GODOT_GETS
// The fetch of the addon's own purr (platform/editor/get_purr.h), for the editor's PurrToolchain, which has no game: the
// release's purr.json, the addon's version, and a test's first wait before asking again (0)
static void m_get_open(purr_simulation *self, const void *const *args, void *ret)
{
    char *text = variant_text(args[0]), *version = variant_text(args[1]);
    purr_get_free(self->get);
    self->get = purr_get_new(&(purr_get_release){.engine = "godot", .text = text, .version = version, .wait_ms = (uint32_t)variant_int(args[2])});
    free(text);
    free(version);
    gd.variant_new_nil(ret);
}

static void m_get_begin(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    if (self->get) purr_get_begin(self->get);
    gd.variant_new_nil(ret);
}

static void m_get_stop(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    if (self->get) purr_get_stop(self->get);
    gd.variant_new_nil(ret);
}

// [the phase, the bytes there, of how many, what to do]
static void m_get_read(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    purr_get_state is = {0};
    if (self->get) purr_get_read(self->get, &is);
    gd_variant items[4];
    set_int(&items[0], is.phase);
    set_int(&items[1], (int64_t)is.got);
    set_int(&items[2], (int64_t)is.bytes);
    set_text(&items[3], is.words, strlen(is.words));
    set_list(ret, items, 4);
}

// [its folder, its command]
static void m_get_places(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    const char *const places[] = {self->get ? purr_get_folder(self->get) : "", self->get ? purr_get_command(self->get) : ""};
    gd_variant items[2];
    for (int i = 0; i < 2; i++) set_text(&items[i], places[i], strlen(places[i]));
    set_list(ret, items, 2);
}

static void m_get_absent(purr_simulation *self, const void *const *args, void *ret)
{
    char *variable = variant_text(args[0]), *purr = variant_text(args[1]), said[2048] = "";
    if (self->get) purr_get_other(self->get, variable && *variable ? variable : NULL, purr ? purr : "", NULL, said, sizeof said);
    set_text(ret, said, strlen(said));
    free(variable);
    free(purr);
}

static void m_get_other(purr_simulation *self, const void *const *args, void *ret)
{
    char *variable = variant_text(args[0]), *purr = variant_text(args[1]), *answer = variant_text(args[2]), said[2048] = "";
    if (self->get) purr_get_other(self->get, variable && *variable ? variable : NULL, purr ? purr : "", answer ? answer : "", said, sizeof said);
    set_text(ret, said, strlen(said));
    free(variable);
    free(purr);
    free(answer);
}
#endif

#ifdef _WIN32
// Starts what `program` names with `arguments`, in `folder` (program.h). False with why it can't be.
static bool start_program(purr_simulation *self, const void *program, const void *arguments, const void *folder, const purr_program_way way,
                          char *why, const size_t size)
{
    gd_packed strings;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_PACKED_STRING_ARRAY](&strings, (GDExtensionVariantPtr)arguments);
    const int64_t count = packed_size(gd.strings_size, &strings);
    char *where = variant_text(folder), **argv = calloc((size_t)count + 2u, sizeof *argv);
    bool ok = argv && (argv[0] = variant_text(program)) != NULL;
    for (int64_t i = 0; ok && i < count; i++) ok = (argv[i + 1] = string_text(gd.strings_at(&strings, i))) != NULL;
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_STRING_ARRAY](&strings);
    if (!ok) snprintf(why, size, "there's no memory for its command line");
    purr_program_close(&self->program);
    ok = ok && purr_program_start(&self->program, (const char *const *)argv, where, way, why, size);
    for (int64_t i = 0; argv && argv[i]; i++) free(argv[i]);
    free(argv);
    free(where);
    return ok;
}

// Runs a program to its end: what it ended with (-1 where it couldn't start), what it printed, and why it couldn't
static void m_program_run(purr_simulation *self, const void *const *args, void *ret)
{
    char why[1400] = "", *said = NULL;
    size_t size = 0, room = 0;
    int code = -1;
    if (start_program(self, args[0], args[1], args[2], variant_bool(args[3]) ? PURR_PROGRAM_TOGETHER : PURR_PROGRAM_PRINTS, why, sizeof why)) {
        for (;;) {
            if (room - size < 4096u) {
                char *more = realloc(said, room = room * 2u + 16384u);
                if (!more) break;
                said = more;
            }
            const size_t got = purr_program_read(&self->program, false, said + size, room - size);
            if (!got) break;
            size += got;
        }
        code = purr_program_code(&self->program);
        purr_program_close(&self->program);
    }
    char *text = purr_program_text(said, size);
    gd_variant items[3];
    set_int(&items[0], code);
    set_text(&items[1], text ? text : "", text ? strlen(text) : 0);
    set_text(&items[2], why, strlen(why));
    set_list(ret, items, 3);
    free(text);
    free(said);
}

// ...or starts it, for the methods below. "", or why it can't be
static void m_program_start(purr_simulation *self, const void *const *args, void *ret)
{
    char why[1400] = "";
    start_program(self, args[0], args[1], args[2], PURR_PROGRAM_PIPES, why, sizeof why);
    set_text(ret, why, strlen(why));
}

static void m_program_read(purr_simulation *self, const void *const *args, void *ret)
{
    uint8_t said[16384];
    set_bytes(ret, said, (uint32_t)purr_program_read(&self->program, variant_bool(args[0]), said, sizeof said));
}

static void m_program_write(purr_simulation *self, const void *const *args, void *ret)
{
    gd_packed bytes;
    gd.to_type[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](&bytes, (GDExtensionVariantPtr)args[0]);
    const int64_t size = packed_size(gd.bytes_size, &bytes);
    if (size > 0) purr_program_write(&self->program, gd.bytes_at_const(&bytes, 0), (size_t)size);
    gd.destroy[GDEXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY](&bytes);
    gd.variant_new_nil(ret);
}

static void m_program_running(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    set_bool(ret, purr_program_running(&self->program));
}

static void m_program_code(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    set_int(ret, purr_program_code(&self->program));
}

static void m_program_kill(purr_simulation *self, const void *const *args, void *ret)
{
    (void)args;
    purr_program_kill(&self->program);
    gd.variant_new_nil(ret);
}
#endif

// Whether the game runs from an exported folder (its library linked in, never rebuilt), not the editor's
static void m_exported(purr_simulation *self, const void *const *args, void *ret)
{
    (void)self;
    (void)args;
    set_bool(ret, process.game != NULL);
}

static void m_abi(purr_simulation *self, const void *const *args, void *ret)
{
    (void)self;
    (void)args;
    set_int(ret, PURR_EMBED_ABI);
}

// ---------------------------------------------------------------------------
// Registration

#define MAX_ARGS 12

typedef struct method {
    const char *name;
    method_fn fn;
    GDExtensionVariantType result; // NIL: none
    uint32_t count;
    GDExtensionVariantType types[MAX_ARGS];
    const char *names[MAX_ARGS];
} method;

#define T(x) GDEXTENSION_VARIANT_TYPE_##x

static const method methods[] = {
    // <embed_api methods>
    {"player_camera", m_player_camera, T(NIL), 12, {T(FLOAT), T(FLOAT), T(FLOAT), T(FLOAT), T(FLOAT), T(FLOAT), T(FLOAT), T(FLOAT), T(FLOAT), T(FLOAT), T(FLOAT), T(BOOL)}, {"x", "y", "z", "pitch", "yaw", "roll", "field_of_view", "aspect", "near_clip", "far_clip", "half_height", "orthographic"}},
    {"hears_verified", m_hears_verified, T(NIL), 1, {T(BOOL)}, {"hears"}},
    {"player_at", m_player_at, T(INT), 1, {T(INT)}, {"place"}},
    {"travel_keep", m_travel_keep, T(NIL), 1, {T(FLOAT)}, {"seconds"}},
    {"pause", m_pause, T(BOOL), 1, {T(BOOL)}, {"paused"}},
    {"step_tick", m_step_tick, T(BOOL), 0, {0}, {0}},
    {"show_tick", m_show_tick, T(BOOL), 1, {T(INT)}, {"tick"}},
    {"continue_from_here", m_continue_from_here, T(BOOL), 0, {0}, {0}},
    {"replay_end", m_replay_end, T(NIL), 0, {0}, {0}},
    {"background", m_background, T(NIL), 1, {T(BOOL)}, {"on"}},
    {"profile", m_profile, T(NIL), 1, {T(BOOL)}, {"on"}},
    {"profile_clear", m_profile_clear, T(NIL), 0, {0}, {0}},
    {"desync_check", m_desync_check, T(NIL), 1, {T(BOOL)}, {"on"}},
    {"correction_smoothing", m_correction_smoothing, T(NIL), 1, {T(FLOAT)}, {"scale"}},
    {"timeout", m_timeout, T(NIL), 1, {T(INT)}, {"seconds"}},
    {"late_join", m_late_join, T(NIL), 1, {T(INT)}, {"how"}},
    {"network_says_lost", m_network_says_lost, T(NIL), 1, {T(BOOL)}, {"says"}},
    {"network_reliable", m_network_reliable, T(NIL), 2, {T(INT), T(BOOL)}, {"serial", "reliable"}},
    {"network_takes_codes", m_network_takes_codes, T(NIL), 1, {T(BOOL)}, {"takes"}},
    {"consensus_registers", m_consensus_registers, T(NIL), 1, {T(BOOL)}, {"registers"}},
    {"proof_wanted", m_proof_wanted, T(BOOL), 0, {0}, {0}},
    // </embed_api>
    {"open", m_open, T(BOOL), 4, {T(STRING), T(PACKED_STRING_ARRAY), T(INT), T(STRING)},
     {"build_folder", "arguments", "tick_rate", "project_key"}},
    {"close", m_close, T(NIL), 0, {0}, {0}},
    {"is_running", m_is_running, T(BOOL), 0, {0}, {0}},
    {"last_error", m_last_error, T(STRING), 0, {0}, {0}},
    {"frame", m_frame, T(FLOAT), 3, {T(FLOAT), T(FLOAT), T(FLOAT)}, {"seconds", "width", "height"}},
    {"frame_first", m_frame_first, T(BOOL), 3, {T(FLOAT), T(FLOAT), T(FLOAT)}, {"seconds", "width", "height"}},
    {"frame_begin", m_frame_begin, T(BOOL), 3, {T(FLOAT), T(FLOAT), T(FLOAT)}, {"seconds", "width", "height"}},
    {"frame_ready", m_frame_ready, T(BOOL), 1, {T(BOOL)}, {"wait"}},
    {"status", m_status, T(DICTIONARY), 0, {0}, {0}},
    {"view", m_view, T(PACKED_BYTE_ARRAY), 0, {0}, {0}},
    {"_page_follow", m_page_follow, T(BOOL), 2, {T(STRING), T(PACKED_BYTE_ARRAY)}, {"schema", "reads"}},
    {"_page_step", m_page_step, T(PACKED_BYTE_ARRAY), 1, {T(PACKED_BYTE_ARRAY)}, {"view"}},
    {"_page_let_go", m_page_let_go, T(NIL), 1, {T(INT)}, {"slot"}},
    {"component_bytes", m_component_bytes, T(PACKED_BYTE_ARRAY), 2, {T(INT), T(INT)}, {"type", "field"}},
    {"component_floats", m_component_floats, T(PACKED_FLOAT32_ARRAY), 2, {T(INT), T(INT)}, {"type", "field"}},
    {"component_int32s", m_component_int32s, T(PACKED_INT32_ARRAY), 2, {T(INT), T(INT)}, {"type", "field"}},
    {"component_vec2s", m_component_vec2s, T(PACKED_VECTOR2_ARRAY), 2, {T(INT), T(INT)}, {"type", "field"}},
    {"component_vec3s", m_component_vec3s, T(PACKED_VECTOR3_ARRAY), 2, {T(INT), T(INT)}, {"type", "field"}},
    {"_component_entities", m_component_entities, T(PACKED_INT64_ARRAY), 1, {T(INT)}, {"type"}},
    {"_shown_has", m_shown_has, T(BOOL), 3, {T(INT), T(INT), T(INT)}, {"birth", "lineage", "type"}},
    {"_shown_bytes", m_shown_bytes, T(PACKED_BYTE_ARRAY), 3, {T(INT), T(INT), T(INT)}, {"birth", "lineage", "type"}},
    {"_shown_fields", m_shown_fields, T(DICTIONARY), 3, {T(INT), T(INT), T(INT)}, {"birth", "lineage", "type"}},
    {"_frames_shown", m_frames_shown, T(INT), 0, {0}, {0}},
    {"_shown_field", m_shown_field, T(ARRAY), 4, {T(INT), T(INT), T(INT), T(STRING)}, {"birth", "lineage", "type", "field"}},
    {"view_want", m_view_want, T(BOOL), 1, {T(PACKED_INT64_ARRAY)}, {"bits"}},
    {"_watch_removed", m_watch_removed, T(NIL), 1, {T(PACKED_STRING_ARRAY)}, {"names"}},
    {"configure_view", m_configure_view, T(BOOL), 3, {T(PACKED_STRING_ARRAY), T(PACKED_STRING_ARRAY), T(BOOL)},
     {"wanted_names", "watched_names", "want_all"}},
    {"_pack_fields", m_pack_fields, T(ARRAY), 1, {T(BOOL)}, {"enabled"}},
    {"view_step", m_view_step, T(ARRAY), 0, {0}, {0}},
    {"_show_here", m_show_here, T(BOOL), 1, {T(BOOL)}, {"on"}},
    {"_let_go", m_let_go, T(NIL), 1, {T(INT)}, {"slot"}},
    {"_rebuilt", m_rebuilt, T(BOOL), 0, {0}, {0}},
    {"_renumber", m_renumber, T(NIL), 2, {T(PACKED_INT32_ARRAY), T(PACKED_INT32_ARRAY)}, {"scenes", "parts"}},
    {"_bind_node", m_bind_node, T(NIL), 7, {T(INT), T(INT), T(INT), T(INT), T(INT), T(INT), T(VECTOR3)},
     {"slot", "node", "space", "how", "parent", "order", "scale"}},
    {"_bind_script", m_bind_script, T(NIL), 3, {T(INT), T(INT), T(ARRAY)}, {"slot", "node", "components"}},
    {"_place", m_place, T(NIL), 1, {T(BOOL)}, {"moved"}},
    {"_field_names", m_field_names, T(ARRAY), 0, {0}, {0}},
    {"_own_fields", m_own_fields, T(NIL), 1, {T(PACKED_BYTE_ARRAY)}, {"own"}},
    {"_write_fields", m_write_fields, T(ARRAY), 0, {0}, {0}},
    {"_next_events", m_next_events, T(ARRAY), 2, {T(DICTIONARY), T(BOOL)}, {"systems", "csharp"}},
    {"_events_untold", m_events_untold, T(NIL), 0, {0}, {0}},
    {"_found", m_found, T(BOOL), 5, {T(ARRAY), T(ARRAY), T(ARRAY), T(ARRAY), T(ARRAY)},
     {"nodes", "components", "leaving", "tops", "into"}},
    {"_found_slots", m_found_slots, T(PACKED_INT32_ARRAY), 3, {T(ARRAY), T(ARRAY), T(ARRAY)}, {"nodes", "components", "tops"}},
    {"_of_class", m_of_class, T(ARRAY), 2, {T(ARRAY), T(OBJECT)}, {"nodes", "type"}},
    {"_pose_skeleton", m_pose_skeleton, T(BOOL), 3, {T(OBJECT), T(PACKED_INT32_ARRAY), T(PACKED_FLOAT32_ARRAY)}, {"skeleton", "bones", "pose"}},
    {"dev_console", m_console, T(STRING), 2, {T(STRING), T(INT)}, {"line", "mode"}},
    {"schema", m_schema, T(STRING), 0, {0}, {0}},
    {"take_log", m_take_log, T(ARRAY), 0, {0}, {0}},
    {"_error_at", m_error_at, T(NIL), 3, {T(STRING), T(STRING), T(INT)}, {"text", "file", "line"}},
    {"session_next", m_session_next, T(ARRAY), 0, {0}, {0}},
    {"packet_type", m_packet_type, T(INT), 2, {T(STRING), T(STRING)}, {"name", "shape"}},
    {"hear_packets", m_hear_packets, T(BOOL), 1, {T(PACKED_INT32_ARRAY)}, {"types"}},
    {"send_packet", m_send_packet, T(BOOL), 4, {T(INT), T(BOOL), T(PACKED_INT32_ARRAY), T(PACKED_BYTE_ARRAY)},
     {"type", "everyone", "players", "bytes"}},
    {"packet_next", m_packet_next, T(ARRAY), 0, {0}, {0}},
    {"menu_level", m_menu_level, T(NIL), 1, {T(INT)}, {"level"}},
    {"request", m_request, T(INT), 3, {T(INT), T(STRING), T(INT)}, {"kind", "text", "number"}},
    {"command", m_command, T(BOOL), 4, {T(INT), T(INT), T(INT), T(PACKED_BYTE_ARRAY)}, {"type", "birth", "lineage", "value"}},
    {"send_command", m_send_command, T(BOOL), 4, {T(STRING), T(INT), T(INT), T(ARRAY)},
     {"name", "birth", "lineage", "values"}},
    {"worker", m_worker, T(INT), 1, {T(STRING)}, {"name"}},
    {"open_workers", m_open_workers, T(BOOL), 2, {T(STRING), T(STRING)}, {"folder", "path"}},
    {"workers_frame", m_workers_frame, T(NIL), 0, {0}, {0}},
    {"native_call", m_native_call, T(ARRAY), 4, {T(STRING), T(INT), T(INT), T(ARRAY)}, {"path", "method", "result", "values"}},
    {"work", m_work, T(INT), 3, {T(INT), T(INT), T(ARRAY)}, {"worker", "priority", "values"}},
    {"work_next", m_work_next, T(INT), 0, {0}, {0}},
    {"work_result", m_work_result, T(ARRAY), 2, {T(INT), T(INT)}, {"work", "lists"}},
    {"work_end", m_work_end, T(NIL), 1, {T(INT)}, {"work"}},
    {"work_priority", m_work_priority, T(NIL), 2, {T(INT), T(INT)}, {"work", "priority"}},
    {"profile_window", m_profile_window, T(PACKED_BYTE_ARRAY), 1, {T(FLOAT)}, {"seconds"}},
    {"consensus_unregistered", m_consensus_unregistered, T(ARRAY), 0, {0}, {NULL}},
    {"consensus_registered", m_consensus_registered, T(NIL), 1, {T(STRING)}, {"why"}},
    {"edits_next", m_edits_next, T(STRING), 0, {0}, {0}},
    {"edits_take", m_edits_take, T(BOOL), 1, {T(STRING)}, {"line"}},
    {"recording", m_recording, T(PACKED_BYTE_ARRAY), 0, {0}, {0}},
    {"replay", m_replay, T(BOOL), 1, {T(PACKED_BYTE_ARRAY)}, {"bytes"}},
    {"save_checkpoint", m_save_checkpoint, T(PACKED_BYTE_ARRAY), 0, {0}, {0}},
    {"load_checkpoint", m_load_checkpoint, T(BOOL), 1, {T(PACKED_BYTE_ARRAY)}, {"bytes"}},
    {"checkpoint_lost", m_checkpoint_lost, T(STRING), 0, {0}, {0}},
    {"travel_status", m_travel_status, T(DICTIONARY), 0, {0}, {0}},
    {"inspect_packet", m_inspect_packet, T(PACKED_BYTE_ARRAY), 0, {0}, {0}},
    {"network_supply", m_network_supply, T(NIL), 2, {T(BOOL), T(INT)}, {"supplied", "datagram"}},
    {"network_of", m_network_of, T(DICTIONARY), 0, {0}, {0}},
    {"network_address", m_network_address, T(NIL), 2, {T(INT), T(STRING)}, {"serial", "text"}},
    {"network_peer", m_network_peer, T(BOOL), 3, {T(INT), T(INT), T(BOOL)}, {"serial", "peer", "connected"}},
    {"network_failed", m_network_failed, T(BOOL), 3, {T(INT), T(INT), T(STRING)}, {"serial", "reason", "message"}},
    {"network_in", m_network_in, T(INT), 2, {T(INT), T(PACKED_BYTE_ARRAY)}, {"serial", "batch"}},
    {"network_out", m_network_out, T(PACKED_BYTE_ARRAY), 0, {0}, {0}},
    {"authenticates", m_authenticates, T(NIL), 1, {T(BOOL)}, {"on"}},
    {"prove", m_prove, T(NIL), 1, {T(PACKED_BYTE_ARRAY)}, {"proof"}},
    {"prove_failed", m_prove_failed, T(NIL), 1, {T(STRING)}, {"message"}},
    {"check_next", m_check_next, T(ARRAY), 0, {0}, {0}},
    {"check_answer", m_check_answer, T(BOOL), 3, {T(INT), T(STRING), T(STRING)}, {"id", "account", "message"}},
    {"check_failed", m_check_failed, T(BOOL), 1, {T(INT)}, {"id"}},
    {"input_key", m_input_key, T(BOOL), 3, {T(INT), T(INT), T(BOOL)}, {"physical_keycode", "location", "held"}},
    {"local_singleton", m_local_singleton, T(BOOL), 2, {T(STRING), T(PACKED_FLOAT32_ARRAY)}, {"name", "values"}},
    {"set_input", m_set_input, T(INT), 2, {T(STRING), T(DICTIONARY)}, {"name", "fields"}},
    {"_match_fixed", m_match_fixed, T(STRING), 0, {0}, {0}},
    {"_change_field", m_change_field, T(STRING), 5, {T(INT), T(INT), T(INT), T(STRING), T(ARRAY)}, {"birth", "lineage", "type", "field", "value"}},
    {"input_mouse_press", m_input_mouse_press, T(NIL), 1, {T(INT)}, {"button_index"}},
    {"input_pad_press", m_input_pad_press, T(NIL), 1, {T(INT)}, {"button_index"}},
    {"input_mouse", m_input_mouse, T(NIL), 4, {T(FLOAT), T(FLOAT), T(INT), T(BOOL)}, {"x", "y", "button_mask", "locked"}},
    {"input_motion", m_input_motion, T(NIL), 4, {T(FLOAT), T(FLOAT), T(FLOAT), T(FLOAT)}, {"moved_x", "moved_y", "wheel_x", "wheel_y"}},
    {"input_text", m_input_text, T(NIL), 1, {T(INT)}, {"unicode"}},
    {"input_gamepad", m_input_gamepad, T(NIL), 8,
     {T(BOOL), T(FLOAT), T(FLOAT), T(FLOAT), T(FLOAT), T(FLOAT), T(FLOAT), T(INT)},
     {"connected", "left_x", "left_y", "right_x", "right_y", "left_trigger", "right_trigger", "joy_button_mask"}},
#if PURR_GODOT_GETS
    {"_get_open", m_get_open, T(NIL), 3, {T(STRING), T(STRING), T(INT)}, {"release", "version", "wait_ms"}},
    {"_get_begin", m_get_begin, T(NIL), 0, {0}, {0}},
    {"_get_stop", m_get_stop, T(NIL), 0, {0}, {0}},
    {"_get_read", m_get_read, T(ARRAY), 0, {0}, {0}},
    {"_get_places", m_get_places, T(ARRAY), 0, {0}, {0}},
    {"_get_absent", m_get_absent, T(STRING), 2, {T(STRING), T(STRING)}, {"variable", "purr"}},
    {"_get_other", m_get_other, T(STRING), 3, {T(STRING), T(STRING), T(STRING)}, {"variable", "purr", "answer"}},
#endif
#ifdef _WIN32
    {"_program_run", m_program_run, T(ARRAY), 4, {T(STRING), T(PACKED_STRING_ARRAY), T(STRING), T(BOOL)}, {"program", "arguments", "folder", "errors"}},
    {"_program_start", m_program_start, T(STRING), 3, {T(STRING), T(PACKED_STRING_ARRAY), T(STRING)}, {"program", "arguments", "folder"}},
    {"_program_read", m_program_read, T(PACKED_BYTE_ARRAY), 1, {T(BOOL)}, {"errors"}},
    {"_program_write", m_program_write, T(NIL), 1, {T(PACKED_BYTE_ARRAY)}, {"bytes"}},
    {"_program_running", m_program_running, T(BOOL), 0, {0}, {0}},
    {"_program_code", m_program_code, T(INT), 0, {0}, {0}},
    {"_program_kill", m_program_kill, T(NIL), 0, {0}, {0}},
#endif
    {"exported", m_exported, T(BOOL), 0, {0}, {0}},
    {"abi", m_abi, T(INT), 0, {0}, {0}},
};

#define METHOD_COUNT (sizeof methods / sizeof methods[0])

// A Variant call from GDScript: the arguments checked against what the method takes (an int where a float goes is
// taken), then the method
static void call_variant(void *userdata, GDExtensionClassInstancePtr instance, const GDExtensionConstVariantPtr *args,
                         const GDExtensionInt count, GDExtensionVariantPtr ret, GDExtensionCallError *error)
{
    const method *m = userdata;
    if (count < (GDExtensionInt)m->count) {
        error->error = GDEXTENSION_CALL_ERROR_TOO_FEW_ARGUMENTS;
        error->expected = (int32_t)m->count;
        return;
    }
    if (count > (GDExtensionInt)m->count) {
        error->error = GDEXTENSION_CALL_ERROR_TOO_MANY_ARGUMENTS;
        error->expected = (int32_t)m->count;
        return;
    }
    for (uint32_t i = 0; i < m->count; i++) {
        const GDExtensionVariantType got = gd.variant_get_type(args[i]);
        const bool fits = got == m->types[i] || (m->types[i] == T(FLOAT) && got == T(INT));
        if (!fits) {
            error->error = GDEXTENSION_CALL_ERROR_INVALID_ARGUMENT;
            error->argument = (int32_t)i;
            error->expected = (int32_t)m->types[i];
            return;
        }
    }
    gd_variant result;
    m->fn(instance, (const void *const *)args, &result);
    gd.variant_destroy(ret);
    memcpy(ret, &result, sizeof result);
    error->error = GDEXTENSION_CALL_OK;
}

// A typed call (GDScript with the types known): the arguments as the types themselves, made Variants for the method
static void call_typed(void *userdata, GDExtensionClassInstancePtr instance, const GDExtensionConstTypePtr *args,
                       GDExtensionTypePtr ret)
{
    const method *m = userdata;
    gd_variant values[MAX_ARGS];
    const void *pointers[MAX_ARGS];
    for (uint32_t i = 0; i < m->count; i++) {
        gd.from_type[m->types[i]](&values[i], (GDExtensionTypePtr)args[i]);
        pointers[i] = &values[i];
    }
    gd_variant result;
    m->fn(instance, pointers, &result);
    if (m->result != T(NIL)) {
        if (gd.destroy[m->result]) gd.destroy[m->result](ret);
        gd.to_type[m->result](ret, &result);
    }
    gd.variant_destroy(&result);
    for (uint32_t i = 0; i < m->count; i++) gd.variant_destroy(&values[i]);
}

static GDExtensionObjectPtr create_instance(void *userdata, const GDExtensionBool notify)
{
    (void)userdata;
    (void)notify;
    purr_simulation *self = calloc(1, sizeof *self);
    if (!self) return NULL;
    self->object = gd.construct_object(&parent_name);
    gd.set_instance(self->object, &class_name, self);
    return self->object;
}

static void free_simulation(purr_simulation *self)
{
    close_embed(self);
    free_view_scratch(self);
#if defined(_WIN32)
    if (self->native_library) FreeLibrary(self->native_library);
#elif !PURR_GODOT_IOS
    if (self->native_library) dlclose(self->native_library);
#endif
#if PURR_GODOT_GETS
    purr_get_free(self->get);
#endif
#ifdef _WIN32
    purr_program_close(&self->program);
#endif
    free(self->error);
    free(self);
}

static void free_instance(void *userdata, GDExtensionClassInstancePtr instance)
{
    (void)userdata;
    purr_simulation *self = instance;
    if (self->busy) self->orphaned = true;
    else free_simulation(self);
}

// What registration keeps: each method's names and its arguments' descriptions
static gd_ref method_names[METHOD_COUNT];
static gd_ref argument_names[METHOD_COUNT][MAX_ARGS];

static GDExtensionPropertyInfo property(const GDExtensionVariantType type, gd_ref *name)
{
    return (GDExtensionPropertyInfo){
        .type = type, .name = name, .class_name = &empty_name, .hint = 0, .hint_string = &empty_string,
        .usage = 6, // PROPERTY_USAGE_DEFAULT
    };
}

static void register_methods(void)
{
    for (size_t i = 0; i < METHOD_COUNT; i++) {
        const method *m = &methods[i];
        method_names[i] = string_name(m->name);
        GDExtensionPropertyInfo arguments[MAX_ARGS];
        GDExtensionClassMethodArgumentMetadata metadata[MAX_ARGS];
        for (uint32_t a = 0; a < m->count; a++) {
            argument_names[i][a] = string_name(m->names[a]);
            arguments[a] = property(m->types[a], &argument_names[i][a]);
            metadata[a] = m->types[a] == T(FLOAT) ? GDEXTENSION_METHOD_ARGUMENT_METADATA_REAL_IS_DOUBLE
                                                  : GDEXTENSION_METHOD_ARGUMENT_METADATA_NONE;
        }
        GDExtensionPropertyInfo result = property(m->result, &empty_name);
        const GDExtensionClassMethodInfo info = {
            .name = &method_names[i],
            .method_userdata = (void *)m,
            .call_func = call_variant,
            .ptrcall_func = call_typed,
            .method_flags = GDEXTENSION_METHOD_FLAGS_DEFAULT,
            .has_return_value = m->result != T(NIL),
            .return_value_info = &result,
            .return_value_metadata = m->result == T(FLOAT) ? GDEXTENSION_METHOD_ARGUMENT_METADATA_REAL_IS_DOUBLE
                                                           : GDEXTENSION_METHOD_ARGUMENT_METADATA_NONE,
            .argument_count = m->count,
            .arguments_info = arguments,
            .arguments_metadata = metadata,
        };
        gd.register_method(gd.library, &class_name, &info);
    }
}

// The class's answers to what Godot asks of any class: it has no virtual methods, properties or notifications
static GDExtensionClassCallVirtual no_virtual(void *userdata, GDExtensionConstStringNamePtr name, uint32_t hash)
{
    (void)userdata;
    (void)name;
    (void)hash;
    return NULL;
}

static const GDExtensionPropertyInfo *no_properties(GDExtensionClassInstancePtr instance, uint32_t *count)
{
    (void)instance;
    *count = 0;
    return NULL;
}

static void free_no_properties(GDExtensionClassInstancePtr instance, const GDExtensionPropertyInfo *list, uint32_t count)
{
    (void)instance;
    (void)list;
    (void)count;
}

static void no_notification(GDExtensionClassInstancePtr instance, int32_t what, GDExtensionBool reversed)
{
    (void)instance;
    (void)what;
    (void)reversed;
}

static GDExtensionBool no_property(GDExtensionClassInstancePtr instance, GDExtensionConstStringNamePtr name,
                                   GDExtensionVariantPtr value)
{
    (void)instance;
    (void)name;
    (void)value;
    return false;
}

static GDExtensionBool no_set(GDExtensionClassInstancePtr instance, GDExtensionConstStringNamePtr name,
                              GDExtensionConstVariantPtr value)
{
    (void)instance;
    (void)name;
    (void)value;
    return false;
}

// Godot's own methods a node is placed and written with, called with no Variant between (hashes from 4.4's
// extension_api.json on). One a later Godot changed leaves _show_here off, and the runner does its work in GDScript.
static void find_node_methods(void)
{
    static const struct { const char *type, *name; GDExtensionInt hash; GDExtensionMethodBindPtr *to; } found[] = {
        {"Object", "set", 3776071444, &gd.object_set},
        {"Node", "get_parent", 3160264692, &gd.node_parent},
        {"Node3D", "get_global_transform", 3229777777, &gd.node3_global},
        {"Node3D", "set_global_transform", 2952846383, &gd.node3_set_global},
        {"Node3D", "set_transform", 2952846383, &gd.node3_set_local},
        {"CanvasItem", "get_global_transform", 3814499831, &gd.node2_global},
        {"Node2D", "set_global_transform", 2761652528, &gd.node2_set_global},
        {"Node2D", "set_transform", 2761652528, &gd.node2_set_local},
        {"Node2D", "get_global_scale", 3341600327, &gd.node2_scale},
        {"Object", "emit_signal", 4047867050, &gd.emit_signal},
        {"Object", "has_signal", 2619796661, &gd.has_signal},
        {"Object", "has_user_signal", 2619796661, &gd.has_user_signal},
        {"Object", "has_meta", 2619796661, &gd.has_meta},
        {"Object", "get_meta", 3990617847, &gd.get_meta},
        {"Object", "get", 2760726917, &gd.object_get},
        {"Object", "get_script", 1214101251, &gd.get_script},
        {"Node", "get_index", 894402480, &gd.node_index},
        {"Node", "get_child_count", 894402480, &gd.node_child_count},
        {"Skeleton3D", "get_bone_count", 3905245786, &gd.bone_count},
        {"Skeleton3D", "set_bone_pose_position", 1530502735, &gd.bone_position},
        {"Skeleton3D", "set_bone_pose_rotation", 2823819782, &gd.bone_rotation},
        {"Skeleton3D", "set_bone_pose_scale", 1530502735, &gd.bone_scale},
    };
    for (size_t i = 0; i < sizeof found / sizeof *found; i++) {
        gd_ref type = string_name(found[i].type), name = string_name(found[i].name);
        *found[i].to = gd.method_bind(&type, &name, found[i].hash);
        gd.destroy[T(STRING_NAME)](&type);
        gd.destroy[T(STRING_NAME)](&name);
    }
}

static void initialize(void *userdata, const GDExtensionInitializationLevel level)
{
    (void)userdata;
    if (level != GDEXTENSION_INITIALIZATION_SCENE) return;
    class_name = string_name("PurrSimulation");
    parent_name = string_name("Object");
    empty_name = string_name("");
    make_string(&empty_string, "", 0);
    if (gd.register_class6) {
        const GDExtensionClassCreationInfo6 info = {
            .is_exposed = true,
            .icon_path = &empty_string, // The editor reads it as a String: none is "", never NULL
            .set_func = no_set,
            .get_func = no_property,
            .get_property_list_func = no_properties,
            .free_property_list_func = free_no_properties,
            .notification_func = no_notification,
            .create_instance_func = create_instance,
            .free_instance_func = free_instance,
            .get_virtual_func = no_virtual,
            .class_userdata = &class_name,
        };
        gd.register_class6(gd.library, &class_name, &parent_name, &info);
    } else {
        const GDExtensionClassCreationInfo4 info = {
            .is_exposed = true,
            .icon_path = &empty_string,
            .create_instance_func = create_instance,
            .free_instance_func = free_instance,
        };
        gd.register_class(gd.library, &class_name, &parent_name, &info);
    }
    register_methods();
    find_node_methods();
}

static void deinitialize(void *userdata, const GDExtensionInitializationLevel level)
{
    (void)userdata;
    if (level != GDEXTENSION_INITIALIZATION_SCENE) return;
    gd.unregister_class(gd.library, &class_name);
    for (size_t i = 0; i < METHOD_COUNT; i++) {
        gd.destroy[T(STRING_NAME)](&method_names[i]);
        for (uint32_t a = 0; a < methods[i].count; a++) gd.destroy[T(STRING_NAME)](&argument_names[i][a]);
    }
    gd.destroy[T(STRING_NAME)](&class_name);
    gd.destroy[T(STRING_NAME)](&parent_name);
    gd.destroy[T(STRING_NAME)](&empty_name);
    gd.destroy[T(STRING)](&empty_string);
}

#define GET(field, name)                                                                          \
    do {                                                                                          \
        GDExtensionInterfaceFunctionPtr fn_ = get(name);                                          \
        if (!fn_) return false;                                                                   \
        memcpy(&gd.field, &fn_, sizeof fn_);                                                      \
    } while (0)

// The entry point purr.gdextension names
PURR_GODOT_EXPORT GDExtensionBool purr_godot_init(const GDExtensionInterfaceGetProcAddress get,
                                                  const GDExtensionClassLibraryPtr library,
                                                  GDExtensionInitialization *init)
{
    gd.library = library;
    GDExtensionInterfaceGetVariantFromTypeConstructor from_type;
    GDExtensionInterfaceGetVariantToTypeConstructor to_type;
    GDExtensionInterfaceVariantGetPtrDestructor destructor;
    GDExtensionInterfaceVariantGetPtrConstructor constructor;
    GDExtensionInterfaceVariantGetPtrBuiltinMethod builtin;
    GDExtensionInterfaceFunctionPtr fn;
#define LOCAL(var, name)                \
    do {                                \
        fn = get(name);                 \
        if (!fn) return false;          \
        memcpy(&var, &fn, sizeof fn);   \
    } while (0)
    GDExtensionInterfaceGetVariantGetInternalPtrFunc internal;
    LOCAL(internal, "variant_get_ptr_internal_getter");
    gd.internal_ints = internal(GDEXTENSION_VARIANT_TYPE_PACKED_INT32_ARRAY);
    gd.internal_floats = internal(GDEXTENSION_VARIANT_TYPE_PACKED_FLOAT32_ARRAY);
    LOCAL(from_type, "get_variant_from_type_constructor");
    LOCAL(to_type, "get_variant_to_type_constructor");
    LOCAL(destructor, "variant_get_ptr_destructor");
    LOCAL(constructor, "variant_get_ptr_constructor");
    LOCAL(builtin, "variant_get_ptr_builtin_method");
    GET(variant_new_nil, "variant_new_nil");
    GET(variant_new_copy, "variant_new_copy");
    GET(variant_destroy, "variant_destroy");
    GET(variant_get_type, "variant_get_type");
    GET(variant_call, "variant_call");
    GET(print_error, "print_error");
    GET(variant_get_keyed, "variant_get_keyed");
    GET(string_new, "string_new_with_utf8_chars_and_len2");
    GET(string_to_utf8, "string_to_utf8_chars");
    GET(string_name_new, "string_name_new_with_utf8_chars");
    GET(bytes_at, "packed_byte_array_operator_index");
    GET(bytes_at_const, "packed_byte_array_operator_index_const");
    GET(int32s_at, "packed_int32_array_operator_index");
    GET(int32s_at_const, "packed_int32_array_operator_index_const");
    GET(int64s_at, "packed_int64_array_operator_index");
    GET(int64s_at_const, "packed_int64_array_operator_index_const");
    GET(floats_at, "packed_float32_array_operator_index");
    GET(floats_at_const, "packed_float32_array_operator_index_const");
    GET(float64s_at, "packed_float64_array_operator_index");
    GET(float64s_at_const, "packed_float64_array_operator_index_const");
    GET(vec2s_at, "packed_vector2_array_operator_index");
    GET(vec3s_at, "packed_vector3_array_operator_index");
    GET(vec2s_at_const, "packed_vector2_array_operator_index_const");
    GET(vec3s_at_const, "packed_vector3_array_operator_index_const");
    GET(vec4s_at, "packed_vector4_array_operator_index");
    GET(vec4s_at_const, "packed_vector4_array_operator_index_const");
    GET(colors_at, "packed_color_array_operator_index");
    GET(colors_at_const, "packed_color_array_operator_index_const");
    GET(strings_at, "packed_string_array_operator_index_const");
    GET(dictionary_at, "dictionary_operator_index");
    GET(dictionary_at_const, "dictionary_operator_index_const");
    GET(array_set_typed, "array_set_typed");
    GET(array_at, "array_operator_index");
    GET(array_at_const, "array_operator_index_const");
    GET(construct_object, "classdb_construct_object2");
    GET(set_instance, "object_set_instance");
    GET(register_class, "classdb_register_extension_class4");
    // Godot prints an error for a function it doesn't have, so 4.7's is asked for only there
    GDExtensionGodotVersion version = {.major = 4, .minor = 7};
    GDExtensionInterfaceGetGodotVersion get_version;
    fn = get("get_godot_version");
    memcpy(&get_version, &fn, sizeof fn);
    if (get_version) get_version(&version);
    if (version.major > 4 || version.minor >= 7) {
        fn = get("classdb_register_extension_class6");
        memcpy(&gd.register_class6, &fn, sizeof fn);
    }
    GET(register_method, "classdb_register_extension_class_method");
    GET(ptrcall, "object_method_bind_ptrcall");
    GET(bind_call, "object_method_bind_call");
    GET(object_of, "object_get_instance_from_id");
    GET(singleton, "global_get_singleton");
    GET(object_id_of, "variant_get_object_instance_id");
    GET(method_bind, "classdb_get_method_bind");
    GET(unregister_class, "classdb_unregister_extension_class");
    for (int t = 1; t < GDEXTENSION_VARIANT_TYPE_VARIANT_MAX; t++) {
        gd.from_type[t] = from_type((GDExtensionVariantType)t);
        gd.to_type[t] = to_type((GDExtensionVariantType)t);
        gd.destroy[t] = destructor((GDExtensionVariantType)t); // NULL for the plain ones
    }
    gd.new_bytes = constructor(T(PACKED_BYTE_ARRAY), 0);
    gd.new_int32s = constructor(T(PACKED_INT32_ARRAY), 0);
    gd.new_int64s = constructor(T(PACKED_INT64_ARRAY), 0);
    gd.new_floats = constructor(T(PACKED_FLOAT32_ARRAY), 0);
    gd.new_float64s = constructor(T(PACKED_FLOAT64_ARRAY), 0);
    gd.new_vec4s = constructor(T(PACKED_VECTOR4_ARRAY), 0);
    gd.new_colors = constructor(T(PACKED_COLOR_ARRAY), 0);
    gd.new_vec2s = constructor(T(PACKED_VECTOR2_ARRAY), 0);
    gd.new_vec3s = constructor(T(PACKED_VECTOR3_ARRAY), 0);
    gd.new_dictionary = constructor(T(DICTIONARY), 0);
    gd.new_array = constructor(T(ARRAY), 0);
    gd.new_string = constructor(T(STRING), 0);
    gd.new_transform2 = constructor(T(TRANSFORM2D), 3); // rotation, scale, skew, position
    gd_ref size = string_name("size"), resize = string_name("resize"), assign = string_name("assign");
    gd_ref is_read_only = string_name("is_read_only");
    gd.bytes_size = builtin(T(PACKED_BYTE_ARRAY), &size, HASH_SIZE);
    gd.bytes_resize = builtin(T(PACKED_BYTE_ARRAY), &resize, HASH_RESIZE);
    gd.int32s_size = builtin(T(PACKED_INT32_ARRAY), &size, HASH_SIZE);
    gd.int32s_resize = builtin(T(PACKED_INT32_ARRAY), &resize, HASH_RESIZE);
    gd.int64s_size = builtin(T(PACKED_INT64_ARRAY), &size, HASH_SIZE);
    gd.int64s_resize = builtin(T(PACKED_INT64_ARRAY), &resize, HASH_RESIZE);
    gd.floats_size = builtin(T(PACKED_FLOAT32_ARRAY), &size, HASH_SIZE);
    gd.floats_resize = builtin(T(PACKED_FLOAT32_ARRAY), &resize, HASH_RESIZE);
    gd.float64s_size = builtin(T(PACKED_FLOAT64_ARRAY), &size, HASH_SIZE);
    gd.vec2s_size = builtin(T(PACKED_VECTOR2_ARRAY), &size, HASH_SIZE);
    gd.vec3s_size = builtin(T(PACKED_VECTOR3_ARRAY), &size, HASH_SIZE);
    gd.float64s_resize = builtin(T(PACKED_FLOAT64_ARRAY), &resize, HASH_RESIZE);
    gd.vec4s_resize = builtin(T(PACKED_VECTOR4_ARRAY), &resize, HASH_RESIZE);
    gd.colors_resize = builtin(T(PACKED_COLOR_ARRAY), &resize, HASH_RESIZE);
    gd.vec2s_resize = builtin(T(PACKED_VECTOR2_ARRAY), &resize, HASH_RESIZE);
    gd.vec3s_resize = builtin(T(PACKED_VECTOR3_ARRAY), &resize, HASH_RESIZE);
    gd.vec4s_size = builtin(T(PACKED_VECTOR4_ARRAY), &size, HASH_SIZE);
    gd.colors_size = builtin(T(PACKED_COLOR_ARRAY), &size, HASH_SIZE);
    gd.strings_size = builtin(T(PACKED_STRING_ARRAY), &size, HASH_SIZE);
    gd.array_size = builtin(T(ARRAY), &size, HASH_SIZE);
    gd.array_resize = builtin(T(ARRAY), &resize, HASH_RESIZE);
    gd.array_assign = builtin(T(ARRAY), &assign, 2307260970);
    gd.array_is_read_only = builtin(T(ARRAY), &is_read_only, 3918633141);
    gd.destroy[T(STRING_NAME)](&size);
    gd.destroy[T(STRING_NAME)](&resize);
    gd.destroy[T(STRING_NAME)](&assign);
    gd.destroy[T(STRING_NAME)](&is_read_only);
    if (!gd.bytes_size || !gd.bytes_resize || !gd.int32s_size || !gd.int32s_resize || !gd.int64s_size ||
        !gd.int64s_resize || !gd.floats_size || !gd.floats_resize || !gd.float64s_size || !gd.vec2s_size ||
        !gd.new_float64s || !gd.new_vec4s || !gd.new_colors || !gd.float64s_resize || !gd.vec4s_resize || !gd.colors_resize ||
        !gd.new_vec2s || !gd.new_vec3s || !gd.vec2s_resize || !gd.vec3s_resize ||
        !gd.vec3s_size || !gd.vec4s_size || !gd.colors_size || !gd.strings_size || !gd.array_size ||
        !gd.array_resize || !gd.array_assign || !gd.array_is_read_only || !gd.new_bytes || !gd.new_int32s || !gd.new_int64s || !gd.new_floats ||
        !gd.new_dictionary || !gd.new_array)
        return false;
    init->minimum_initialization_level = GDEXTENSION_INITIALIZATION_SCENE;
    init->userdata = NULL;
    init->initialize = initialize;
    init->deinitialize = deinitialize;
    return true;
}
