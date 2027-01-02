// A Unity project's prefabs and scenes as Purr prefabs (unity_assets.h).

#include "unity_assets.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/words.h"
#include "json.h"
#include "packages.h"
#include "say.h"
#include "sys.h"
#include "unity_reads.h"
#include "unity_yaml.h"

DISK_READS_ONLY

#define UNITY_GAME_OBJECT 1
#define UNITY_TRANSFORM 4
#define UNITY_ANIMATOR 95
#define UNITY_ANIMATION 111
#define UNITY_MONO_BEHAVIOUR 114
#define UNITY_RECT_TRANSFORM 224
#define UNITY_PREFAB_INSTANCE 1001
#define UNITY_OFF_MESH_LINK 191
#define UNITY_NAVMESH_AGENT 195
#define UNITY_NAVMESH_SETTINGS 196
#define UNITY_NAVMESH_OBSTACLE 208
#define UNITY_SPRITE_RENDERER 212
#define UNITY_GRID 156049354
#define UNITY_TILEMAP 1839735485
#define UNITY_SCENE_ROOTS 1660057539
#define UNITY_PREFAB_ITSELF 100100000 // The ID a reference names a whole prefab asset by (an instance's m_SourcePrefab)
#define DEPTH_MOST 32 // Prefabs inside prefabs, at most

static void *grab(const size_t size)
{
    void *p = calloc(1, size ? size : 1);
    if (!p) abort();
    return p;
}

static char *dup(const char *s)
{
    const size_t n = strlen(s) + 1;
    char *out = grab(n);
    memcpy(out, s, n);
    return out;
}

static void grow(void **items, int *capacity, const int count, const size_t size)
{
    if (count < *capacity) return;
    *capacity = *capacity ? *capacity * 2 : 8;
    *items = realloc(*items, (size_t)*capacity * size);
    if (!*items) abort();
}

typedef struct text {
    char *s;
    size_t n, capacity;
} text;

static void put(text *t, const char *s, const size_t n)
{
    if (t->n + n + 1 > t->capacity) {
        t->capacity = (t->n + n + 1) * 2;
        t->s = realloc(t->s, t->capacity);
        if (!t->s) abort();
    }
    memcpy(t->s + t->n, s, n);
    t->n += n;
    t->s[t->n] = '\0';
}

static void puts_(text *t, const char *s)
{
    put(t, s, strlen(s));
}

static void putf(text *t, const char *format, ...) __attribute__((format(printf, 2, 3)));

static void putf(text *t, const char *format, ...)
{
    char line[1024];
    va_list args;
    va_start(args, format);
    const int n = vsnprintf(line, sizeof line, format, args);
    va_end(args);
    if (n <= 0) return;
    if ((size_t)n < sizeof line) {
        put(t, line, (size_t)n);
        return;
    }
    // Longer than the line (a component of many fields, a list of many items): written again, whole
    char *whole = grab((size_t)n + 1);
    va_start(args, format);
    vsnprintf(whole, (size_t)n + 1, format, args);
    va_end(args);
    put(t, whole, (size_t)n);
    free(whole);
}

// ---------------------------------------------------------------------------
// Assets by GUID, from their .meta files

typedef struct asset {
    char guid[33];
    char *path;  // Absolute
    char *local; // From the project's folder: Assets/..., or Packages/<package>/...
    bool packaged; // ...which a package has (unity_packaged.inc)
    yaml_file yaml;
    bool yaml_loaded, yaml_bad;
    int yaml_pins;
    struct asset *older, *newer; // Unpinned YAML in least-recently-used order
    int relevant; // 0 unknown, 1 holds entities' objects here or in a prefab it instances, -1 not, 2 being worked out
    // A prefab's root, for a field that names the prefab (prefab_root): 0 unknown, 1 known, -1 it has no one root;
    // the components the root has, and what the root's objects are numbered in the prefab's file
    int root;
    struct node **kept; // Its objects, as its next instance has them before it changes any (unity_sources.inc)
    int kept_count, kept_below; // ...and how many files down it goes
    bool instanced;
    char **root_has;
    int root_has_count;
    int64_t *root_ids;
    int root_id_count;
    int simulation; // Whether it holds an object of the simulation's, which an effect's mustn't (unity_effects.inc): as
                    // `relevant`, less Unity's physics
    bool model_wanted, model_said; // A model an instance adds to, whose objects the editor exports (unity_models.inc)
    bool still_said; // A Physics Material whose Static Friction does nothing (physics_material_at)
    struct animated_file *animated; // What its clips move, or what its controller plays, once asked for (unity_animated.inc)
} asset;

// The game's components as Unity has them (UNITY_COMPONENTS_FILE, which purr unity writes with their C#: unity_code.h): each one's script GUID, and how each field of it is serialized, which its YAML is read by. A
// field names its shape, which says what Unity wrote of it (its form), its Purr type, and what it's made of.
// And the game's own simulated classes (Library/Purr/csharp/<assembly>.identities.json, which the lowering of its C#
// writes): each a component the same way, its script the class's own file's.
typedef struct map_field {
    char *name; // Purr's
    char *key;  // Unity's YAML's: the C# field
    int shape;
    char **formerly; // A simulated class's field's earlier keys ([FormerlySerializedAs]), which a file saved then has
    int formerly_count;
    char *spawned; // A simulated class's field that holds a prefab: the C# file whose line makes an entity from it, or
                   // the effect of one, where the field's shape is an effect's (unity_effects.inc),
    int spawned_line; // ...and the line, which an error names; NULL where the facts say none
    struct key_field *keyed; // A simulated class's KeyCode field the code reads as a key (unity_keys.inc), else NULL
    struct tag_field *tagged; // ...and a string field it reads as a tag
    struct axis_field *named; // ...and a string field it reads as one of the Input Manager's names (unity_input.inc)
    char *initial; // A simulated class's string field's default as the facts write it, its Purr literal; else NULL
    bool either; // A prefab's field the Inspector decides: the effect's mark where it holds none of the simulation's
                 // objects (unity_effects.inc)
    bool listeners; // A UnityEvent the simulation raises: its Inspector's listeners (unity_listeners.inc)
    bool player_slots; // A PlayerID array with slots declared in code
    bool turned; // A GameObject the simulation turns on and off and never asks the place of (unity_referenced.inc)
    char *starts; // What the struct in it starts with, `Stats { hp = 3 }`, as the facts write it: what a file saved before
                  // the struct had one of its fields leaves out (start_of); NULL for zeros
    char *said;   // A data type's field that a class under the type's own declares: its name in the row (Sword_edge), else NULL
} map_field;

typedef struct map_shape {
    char *form;        // number, char, bool, float2, float3, float4, int2, int3, quaternion, color, string, enum, entity,
                       // struct, list, set, array, literal; and a simulated class's prefab (a field the code makes
                       // entities from: its value a prefab asset's Purr name)
    char *type;        // Its Purr type: a struct's literal's name, a list's elements' size in Unity's hex
    char *enumeration; // An enum's Purr name
    int element;       // A list's, set's or array's elements' shape, -1 for none
    int length;        // An array's
    map_field *fields; // A struct's authored fields
    int field_count;
    char *of;           // An entity a simulated class's field names: the class its object must have; NULL for any.
                        // A prefab's: the class the prefab's root must have
    char *cs;           // The C# type, where a simulated class's facts give it
    const char *inside; // The key Unity writes its parts under, where it's not the value itself (cs_forms); NULL for none
    const struct cs_value *value; // A literal Unity writes as a map of numbers, and how Purr writes it (cs_values)
    bool unread;        // A C# type whose YAML isn't known: a value Unity has of it is an error, never read as another's
} map_shape;

typedef struct map_component {
    char guid[33]; // "" for a simulated class no object can have: its file is another class's script
    char *name;
    map_field *fields;
    int field_count;
    bool identity;   // A simulated class of the game's own C#, whose object is an entity with no PurrEntity beside it
    char **requires; // ...and the components it needs on its object, by their Purr names
    int require_count;
    char *file;      // ...and its C# file, from the project's folder, with its line there
    int line;
    char *class_name; // ...and its C# name, with its namespaces
    bool unplaced;    // ...which isn't the one its file is named after, as another simulated class is: no object has it
    char *base;       // ...the simulated class it derives from (the facts' `base`), whose component an object of it has
                      // too, its values read from this class's script (Harvester's object is a Unit); NULL for none
    const struct map_component *above; // ...that class, once every class is read (read_components)
    char **interfaces; // ...the interfaces it implements, its own and its bases', that the code reaches entities through
    int interface_count;
    char **disabled;   // ...the components a script of it saved disabled has (the facts' `disabled`, unity_active.inc)
    int disabled_count;
    bool switches_colliders; // ...whose code turns its object's collider off and on, or makes it a trigger or asks (the
                             // facts' `switchesColliders`): each of the object's colliders is an entity of its own, whose
                             // filter is its switch and whose one shape is the trigger (physics_apart)
    bool moves_transform, scales_transform, moves_under; // ...whose objects code moves by their Transforms, or sizes, or what
                                                         // is under them (`movesTransform` and its like): unity_moved.inc
    bool switches_controller; // ...and turns its object's CharacterController off and on (`switchesController`)
    bool children; // ...whose code asks what is under its own object (the facts' `children`): unity_children.inc
    bool finds;    // ...and finds under it by name (the facts' `finds`): unity_names.inc
    bool asks_place, asks_above, asks_siblings; // ...and what the plain GameObjects above it answer: unity_plain.inc
    char *keeps;   // ...and keeps its own object across scene loads (DontDestroyOnLoad(gameObject), the facts' `keeps`):
    int keeps_line; // the C# file and line of the first, which an object not at the top of its scene can't (check_identities)
    bool moves_scene; // ...or code moves its objects to another scene (MoveGameObjectToScene, the facts' `movesScene`)
    bool taken; // ...or puts them under another object, which may be of another scene (SetParent, the facts' `taken`)
    bool leaves_parent; // ...or takes them out from under theirs (SetParent(null), the facts' `leavesParent`)
    char *assembly; // ...and the assembly its facts are of (unity_listeners.inc)
    unsigned touches; // ...and the physics' touches its methods hear (the facts' `touches`, TOUCHES_3D...): physics_hears
    char **collisions; // ...and Unity's 3D collision messages it has (the facts' `collisions`): physics_part_unheard
    int collision_count;
    map_field *hides; // ...and its fields whose objects this machine's own code turns off (the facts' `hides`): unity_hides.inc
    int hide_count;
    bool tile; // A data type whose assets are tiles, of a class under TileBase (the facts' `tile`): unity_tilemaps.inc
    char *family;     // A ScriptableObject class that others extend, or that extends one: the root's name, whose data type its
                      // assets are rows of (the facts' `row`); NULL for a class alone
    int number, last; // ...its number among them, which its rows say, and the last of those under it
    bool abstract;    // ...and whether no asset is of the class itself
} map_component;

// What of the physics' touch events a simulated class's methods hear (map_component.touches): Box3D's Touched or
// Parted, Box3D's Hit, and any of Box2D's Touched, Parted and Hit, each of which has its part
enum { TOUCHES_3D = 1, HITS_3D = 2, TOUCHES_2D = 4 };

typedef struct map_enum {
    char *name;
    char **members;
    long *values;
    int count;
    int size; // The bytes C# stores it in where a simulated class's facts say (1 for `: byte`, 2 for `: ushort`), else 0: an int's
    bool flags; // A `flags enum` (a C# [Flags] one, or one the game's code joins): a value is any of its members together
} map_enum;

// A tag of Unity's that the game's simulated C# names (`CompareTag("Enemy")`, `FindWithTag("Enemy")`), as each
// assembly's facts list them ("tags"): an entity whose GameObject has the tag has the tag's component,
// UnityEngine.Tags.<name>, which is declared here once for every assembly (tag_declarations).
typedef struct map_tag {
    char *tag;  // Unity's: "Enemy", "Player 1"
    char *name; // ...as the lowering writes it in a name: Enemy, Player_00201
    bool set;   // Code gives it to an object (`tag = "Enemy"`): UnityEngine.SetTag.<name> does, taking the others off
} map_tag;

typedef struct scan_guid_entry {
    char guid[33];
    uint32_t flags;
} scan_guid_entry;

typedef struct scan_guid_table {
    scan_guid_entry *slots;
    int capacity; // Power of two
} scan_guid_table;

// Group by likely reference type to avoid opening every importer file on a single GUID miss.
// Each group's assets stay at stable addresses once published to the GUID table.
typedef enum meta_kind {
    META_BAKE, META_MATERIAL, META_ANIMATION, META_MODEL, META_DATA, META_OTHER, META_KINDS
} meta_kind;

typedef struct asset_group {
    char **paths;
    int pending, capacity;
    atomic_int completed; // How many of `items` are done, for the build's progress
    asset *items;
    int count;
} asset_group;

enum { UNITY_LAYERS = 32 }; // A layer is a bit of an int, in a mask and in a row of the Layer Collision Matrix

typedef struct project {
    char *assets;          // Absolute, ending in '/'
    size_t project_length; // Of the project's folder, before "Assets/"
    asset_group groups[META_KINDS];
    int indexed_metas;
    bool profile;
    asset **guid_buckets; // Open-addressed hash table: 32-char GUID -> asset*
    int guid_bucket_capacity, guid_bucket_count;
    bool has_unsaved; // Whether Library/Purr/unsaved exists as a directory
    // Bounded LRU cache of parsed YAML files (scenes evicted on unpin; prefabs bounded to YAML_CACHE_BUDGET)
    asset *oldest, *newest;
    size_t yaml_cache_bytes;
    scan_guid_table scan_guids; // Built-in GUIDs + simulated class script GUIDs for single-pass scanning
    struct ahead *ahead; // Its prefabs and scenes read ahead of the bake (unity_ahead.inc), while it takes them
    struct packaged *packaged; // What its packages have, once an asset isn't in Assets (unity_packaged.inc)
    bool failed;
    int deepest; // How many files down the expansion of a prefab has gone (expand_source)
    bool quiet; // An asset is expanded for what a field of another's needs of it (prefab_root): what is wrong with it is
                // said when its own turn comes, once
    map_component *components;
    int component_count, component_capacity;
    int *comp_buckets; // Open-addressed hash table: component script GUID -> index in components
    int comp_bucket_cap;
    map_shape *shapes;
    int shape_count;
    map_enum *enums;
    int enum_count, enum_capacity;
    unity_mappings mappings; // What the game's packages say of their components (unity_mapping.h)
    char (*scripts)[33];     // The simulated classes' script GUIDs, sorted, which an asset is looked through for
    int script_count, script_capacity;
    struct asset_named *named; // Every prefab and scene by its Purr name, sorted by it: what hides a component's name
    int named_count, named_capacity;
    char **shared; // The game's types written by PurrGame's names for them (written_name), sorted
    int shared_count, shared_capacity;
    map_tag *tags; // The tags the game's simulated C# names, sorted by the tag
    int tag_count, tag_capacity;
    map_component *data; // The game's data types (its ScriptableObject classes: the facts' "data"), each read as a
    int data_count, data_capacity; // component is, its script's GUID what its assets name it by
    int *data_buckets; // Open-addressed hash table: data script GUID -> index in data
    int data_bucket_cap;
    struct map_row *rows; // Their assets, sorted by their files' GUIDs and then their IDs there (read_rows)
    int row_count;
    struct key_fields *keys; // The KeyCode fields of simulated classes and the keys each can be (unity_keys.inc)
    struct map_layer *layers; // The layers the game's simulated C# names (the facts' "layers"), sorted by the layer
    int layer_count, layer_capacity;
    bool object_layers;         // Its C# reads an object's layer (the facts' "objectLayers"): UnityEngine.Layer
    bool layer_matrix;          // ...or the Layer Collision Matrix ("layerMatrix"): UnityEngine.LayerMatrix
    uint32_t layer_rows[UNITY_LAYERS]; // The Layer Collision Matrix (unity_layer_matrix), once read...
    bool layer_rows_read;       // ...which it is
    bool layer_matrix_2d;       // ...or Physics 2D's ("layerMatrix2D"): UnityEngine.LayerMatrix2D
    uint32_t layer_rows_2d[UNITY_LAYERS]; // Physics 2D's Layer Collision Matrix (physics2d_layer_rows), once read...
    bool layer_rows_2d_read;    // ...which it is
    // What the project's settings say of every collider and body, 3D's and 2D's (physics_defaults_of)
    struct physics_defaults { bool read; int64_t material; char guid[33]; double sleep_speed; } physics_defaults[2];
    bool layers_set;            // Its C# sets an object's layer ("layersSet"): UnityEngine.LayerColliders
    bool physics_steps;         // ...or names the physics steps, `[After(Stages.Physics)]` ("physicsSteps"): layer_steps
    bool source_named;          // ...or asks which entity is a shown object ("namesSource"): UnityEngine.Source, where no
                                // asset holds one too
    bool ignores_2d;            // ...or ignores pairs of 2D colliders ("ignoresCollisions2D"): UnityEngine.Physics2DStatics
    bool layers_live_2d;        // ...or changes Physics 2D's matrix ("layerMatrix2DSet"): its rows there, and every 2D
                                // collider baked `layered` (physics2d_filter)
    bool weighs_every_body_2d;  // ...or reads or sets another object's Rigidbody2D's mass or inertia ("weighsEveryBody2D"):
                                // a Weight on every Rigidbody2D's entity, which the Box2D package's Weigh gives Box2D
    bool sends_every_body;      // ...or sends another object's Rigidbody to a place ("sendsEveryBody"), or its Rigidbody2D
    bool sends_every_body_2d;   // ("sendsEveryBody2D"): a Target on every one's entity
    bool locks_every_body;      // ...or reads or sets another object's Rigidbody's constraints ("locksEveryBody"): a
                                // BodySettings on every one's
    bool asks_bodies_2d;        // ...or asks whether an object has a Rigidbody2D ("asksBodies2D"): a Box2D.OwnBody on each
                                // that is Static, or on every one where code may make one so ("setsBodyType2D")
    bool sets_body_type_2d;
    char *matrix_2d_read;       // The first assembly whose code reads Physics 2D's matrix as the project's ("layerMatrix2D")...
    char *matrix_2d_set;        // ...and the first whose code changes it: both is an error (layer_declarations)
    int parts_3d, parts_2d;     // The second colliders of a kind baked, each a part of its own (physics_part_begin)
    bool parts_hear_3d, parts_hear_2d; // A part whose object has a script that hears touches baked (physics_hears): the
                                       // package's "partsSource" is in its glue (parts_glue)
    bool bodies_carried_3d, bodies_carried_2d; // A body under an object that may go with no line that writes its place (body_carried)
    bool parts_moved_3d, parts_moved_2d; // A collider that code may move on its body, or size: its "partsMovedSource" (unity_moved.inc)
    bool parts_offset_2d;                // ...one in 2D whose Offset code may set: its "partsOffsetSource" too
    bool parts_sized_3d, parts_sized_2d; // ...and one whose own size code may set (codes_size): its "partsSizedSource" too
    const asset *tiled_said;             // The last file a box with Auto Tiling was said of whose size code may use
    bool bone_bodies_3d, bone_bodies_2d; // A body on an animated bone, or under one (body_at_bone): its "boneSource"
    bool parts_switch_3d; // ...one in 3D whose collider code may make a trigger, or solid: its "partsSwitchedSource" too
    struct input_names *input; // The Input Manager's names the code reads and what it reads them by (unity_input.inc)
    struct action_limits *action_limits; // ...and the Input System's actions whose values it reads (unity_actions.inc)
} project;

// A layer of Unity's that the game's simulated C# names (`LayerMask.NameToLayer("Ghost")`, `LayerMask.GetMask("Ghost")`),
// as each assembly's facts list them ("layers"): its number and its bit are constants the build declares once for every
// assembly (layer_declarations), from the project's Tags and Layers.
typedef struct map_layer {
    char *layer; // Unity's: "Ghost", "Ignore Raycast"
    char *name;  // ...as the lowering writes it in a name: Ghost, Ignore_00020Raycast
} map_layer;

// A row of a data type: an asset of the class (an object of a .asset file whose script is the class's, the file's
// main asset or one beside it), where Unity has it and as the bake names it.
typedef struct map_row {
    char guid[33];         // Its file's
    int64_t file_id;       // Its object's in the file
    int type;              // Its class, in project's data
    int data;              // ...and its data type, which is the class's root's where that extends another (data_class_row)
    int item;              // Its file, in project's items
    char *unity;           // Its name in Unity (m_Name)
    char *name;            // ...as Purr's, its type's alone
    const yaml_node *body; // What Unity saved of it, in its file's YAML
} map_row;

// The types the build's own declarations have in UnityEngine, which hide the game's of their name from an asset's text
// (written_name). Sorted. The tests hold every declaration to being here (unity_own_name)
static const char *const unity_own[] = {
    "Disabling", "Dormant", "Effect", "Enabling", "Grouped", "Inactive", "InactiveSelf", "Layer", "Physics2DStatics",
    "PhysicsStep2D", "PhysicsStep3D", "SceneContainer", "SceneRequest", "SceneTop", "Settle", "Source", "Tag", "Unawoken", "Unstarted",
};

static int compare_own(const void *name, const void *own)
{
    return strcmp(name, *(const char *const *)own);
}

bool unity_own_name(const char *name)
{
    return bsearch(name, unity_own, sizeof unity_own / sizeof unity_own[0], sizeof unity_own[0], compare_own) != NULL;
}

// A prefab's or a scene's Purr name: its file's, in its folders' namespace
typedef struct asset_named {
    char *name;    // Enemy
    char *folders; // Enemies.Bosses, or "" for one in Assets itself
    bool scene;
} asset_named;

static const map_shape *shape_of(const project *p, const int i)
{
    return i >= 0 && i < p->shape_count ? &p->shapes[i] : NULL;
}

static char *json_dup(const json *object, const char *key)
{
    const char *v = json_str(json_get(object, key));
    return v ? dup(v) : NULL;
}

static char **read_strings(const json *list, int *count);

// Fields of a component or a struct shape, as components.json has them: those with a name, a key and a shape. A
// simulated class's struct's field has the keys it had before too, where it had any (`formerly`), and a data type's
// field that holds a prefab the line that makes entities from it, where the facts say one (`spawned`).
static map_field *read_fields(const json *fields, int *count)
{
    const int n = fields && fields->kind == JSON_ARRAY ? fields->count : 0;
    map_field *out = grab(sizeof *out * (size_t)(n + 1));
    *count = 0;
    for (int k = 0; k < n; k++) {
        const json *f = fields->items[k];
        const json *shape = json_get(f, "shape"), *formerly = json_get(f, "formerly");
        char *name = json_dup(f, "name"), *key = json_dup(f, "key");
        if (name && key && shape && shape->kind == JSON_NUMBER) {
            map_field *to = &out[(*count)++];
            *to = (map_field){name, key, (int)shape->number, NULL, 0, NULL, 0, NULL, NULL, NULL, NULL, false, false, false, false, NULL, NULL};
            to->starts = json_dup(f, "starts");
            to->said = json_dup(f, "said");
            if (formerly) to->formerly = read_strings(formerly, &to->formerly_count);
            const json *spawned = json_get(f, "spawned");
            to->spawned = spawned ? json_dup(spawned, "file") : NULL;
            to->spawned_line = json_int(json_get(spawned, "line"), 0);
        } else {
            free(name);
            free(key);
        }
    }
    return out;
}

static void free_fields_of(map_field *fields, const int count)
{
    for (int k = 0; k < count; k++) {
        free(fields[k].name);
        free(fields[k].key);
        for (int i = 0; i < fields[k].formerly_count; i++) free(fields[k].formerly[i]);
        free(fields[k].formerly);
        free(fields[k].spawned);
        free(fields[k].initial);
        free(fields[k].starts);
        free(fields[k].said);
    }
    free(fields);
}

// A JSON array's strings.
static char **read_strings(const json *list, int *count)
{
    const int n = list && list->kind == JSON_ARRAY ? list->count : 0;
    char **out = grab(sizeof *out * (size_t)(n + 1));
    *count = 0;
    for (int i = 0; i < n; i++) {
        const char *s = json_str(list->items[i]);
        if (s) out[(*count)++] = dup(s);
    }
    return out;
}

static void read_shape(const json *j, map_shape *sh)
{
    memset(sh, 0, sizeof *sh);
    sh->form = json_dup(j, "form");
    if (!sh->form) sh->form = dup("literal");
    sh->type = json_dup(j, "type");
    if (!sh->type) sh->type = dup("");
    sh->enumeration = json_dup(j, "enum");
    const json *element = json_get(j, "element"), *length = json_get(j, "length");
    sh->element = element && element->kind == JSON_NUMBER ? (int)element->number : -1;
    sh->length = length && length->kind == JSON_NUMBER ? (int)length->number : 0;
    sh->fields = read_fields(json_get(j, "fields"), &sh->field_count);
    sh->of = json_dup(j, "of");
    sh->cs = json_dup(j, "cs");
}

static void free_members(map_enum *m)
{
    for (int k = 0; k < m->count; k++) free(m->members[k]);
    free(m->members);
    free(m->values);
}

// An enum as the file being read has it, in place of the same enum of a file read before: components.json is the last
// build's, and a member the C# has renamed since is still there by its old name
static void read_enum(project *p, const json *e)
{
    const json *members = json_get(e, "members"), *values = json_get(e, "values");
    const char *name = json_str(json_get(e, "name"));
    if (!name || !members || !values || members->kind != JSON_ARRAY || values->kind != JSON_ARRAY) return;
    map_enum *m = NULL;
    for (int i = 0; i < p->enum_count && !m; i++) {
        if (strcmp(p->enums[i].name, name) == 0) m = &p->enums[i];
    }
    if (m) {
        free_members(m);
    } else {
        grow((void **)&p->enums, &p->enum_capacity, p->enum_count, sizeof *p->enums);
        m = &p->enums[p->enum_count++];
        m->name = dup(name);
    }
    m->size = json_int(json_get(e, "size"), 0);
    const json *flags = json_get(e, "flags");
    m->flags = flags && flags->kind == JSON_TRUE;
    const int count = members->count < values->count ? members->count : values->count;
    m->members = grab(sizeof *m->members * (size_t)(count + 1));
    m->values = grab(sizeof *m->values * (size_t)(count + 1));
    m->count = 0;
    for (int k = 0; k < count; k++) {
        const char *member = json_str(members->items[k]);
        if (!member || values->items[k]->kind != JSON_NUMBER) continue;
        m->members[m->count] = dup(member);
        m->values[m->count++] = (long)values->items[k]->number;
    }
}

static map_component *add_component(project *p, const char *name)
{
    grow((void **)&p->components, &p->component_capacity, p->component_count, sizeof *p->components);
    map_component *m = &p->components[p->component_count++];
    memset(m, 0, sizeof *m);
    m->name = dup(name);
    return m;
}

// How Unity writes a vector of a C# type, where a simulated class's facts name the type (a shape's "cs"): by the
// keys the generated components' Vector2 to Color have (Unity.Mathematics' the same, a map over lines), or those
// under a key of its own, as quaternion's `value` is. Each as Unity 6000.6 saved a prefab with one field of it. A
// vector of a type that isn't here has no YAML the converter knows, and is never read as another's.
static const struct { const char *form, *cs, *inside; } cs_forms[] = {
    {"float2", "UnityEngine.Vector2", NULL},       {"float2", "Unity.Mathematics.float2", NULL},
    {"float3", "UnityEngine.Vector3", NULL},       {"float3", "Unity.Mathematics.float3", NULL},
    {"float4", "UnityEngine.Vector4", NULL},       {"float4", "Unity.Mathematics.float4", NULL},
    {"int2", "UnityEngine.Vector2Int", NULL},      {"int2", "Unity.Mathematics.int2", NULL},
    {"int3", "UnityEngine.Vector3Int", NULL},      {"int3", "Unity.Mathematics.int3", NULL},
    {"quaternion", "UnityEngine.Quaternion", NULL}, {"quaternion", "Unity.Mathematics.quaternion", "value"},
    {"color", "UnityEngine.Color", NULL},
};

// A value of a C# type the lowering gives a Purr type with no form of its own (a shape's form is `literal`, its "cs"
// the type), which Unity writes as a map of numbers: Purr's constructor of it, and the keys of the constructor's
// numbers in order. A '|' between keys ends a group, each written `group(...)`: a Unity.Mathematics matrix is saved as
// its columns (c0, c1, ...), and Purr's takes a vector for each (spec.md, Constructors). Unity's Matrix4x4 is saved as
// e<row><column>, and Purr's sixteen numbers go row by row. Each as Unity 6000.0 and 6000.6 saved a prefab with a
// field of it (compiler/cli/tests/unity_identities). A literal of a type that isn't here has no YAML the converter
// knows.
typedef struct cs_value {
    const char *cs, *purr, *group, *keys;
    bool doubles; // Its numbers are doubles, which Purr writes with a `d`
} cs_value;

static const cs_value cs_values[] = {
    {"UnityEngine.Rect", "Rect", NULL, "x y width height", false},
    {"UnityEngine.Matrix4x4", "float4x4", NULL, "e00 e01 e02 e03 e10 e11 e12 e13 e20 e21 e22 e23 e30 e31 e32 e33", false},
    {"Unity.Mathematics.int4", "int4", NULL, "x y z w", false},
    {"Unity.Mathematics.double2", "double2", NULL, "x y", true},
    {"Unity.Mathematics.double3", "double3", NULL, "x y z", true},
    {"Unity.Mathematics.double4", "double4", NULL, "x y z w", true},
    {"Unity.Mathematics.float2x2", "float2x2", "float2", "c0.x c0.y|c1.x c1.y", false},
    {"Unity.Mathematics.float3x3", "float3x3", "float3", "c0.x c0.y c0.z|c1.x c1.y c1.z|c2.x c2.y c2.z", false},
    {"Unity.Mathematics.float4x4", "float4x4", "float4",
     "c0.x c0.y c0.z c0.w|c1.x c1.y c1.z c1.w|c2.x c2.y c2.z c2.w|c3.x c3.y c3.z c3.w", false},
    {"Unity.Mathematics.double2x2", "double2x2", "double2", "c0.x c0.y|c1.x c1.y", true},
    {"Unity.Mathematics.double3x3", "double3x3", "double3", "c0.x c0.y c0.z|c1.x c1.y c1.z|c2.x c2.y c2.z", true},
    {"Unity.Mathematics.double4x4", "double4x4", "double4",
     "c0.x c0.y c0.z c0.w|c1.x c1.y c1.z c1.w|c2.x c2.y c2.z c2.w|c3.x c3.y c3.z c3.w", true},
};

// What a field can be in place of a C# type the converter has no reading of, where one thing is plainly it: what the
// error for a value of the type says to use (check_identities)
static const struct { const char *cs, *use; } cs_instead[] = {
    {"UnityEngine.Color32", "a Color"},
    {"UnityEngine.Bounds", "two Vector3 fields (its center and its size)"},
    {"UnityEngine.RectInt", "two Vector2Int fields (its position and its size)"},
    {"UnityEngine.BoundsInt", "two Vector3Int fields (its position and its size)"},
    {"Unity.Mathematics.bool2", "two bool fields"},
    {"Unity.Mathematics.bool3", "three bool fields"},
    {"Unity.Mathematics.bool4", "four bool fields"},
};

// A simulated class's shape: where Unity writes it, or that the converter can't read it (a vector or a literal of
// another C# type, or a form this purr doesn't know). A literal with no C# type is the generated components' own text
// of a value, which no simulated class has.
static void shape_as_authored(map_shape *sh)
{
    static const char *const forms[] = {"number", "char", "bool", "string", "enum", "entity", "prefab", "data", "struct",
                                        "list", "set", "array", "layers", "material2d", NULL};
    bool vector = false, known = false;
    for (size_t i = 0; sh->cs && strcmp(sh->form, "literal") == 0 && i < sizeof cs_values / sizeof cs_values[0]; i++) {
        if (strcmp(cs_values[i].cs, sh->cs) != 0) continue;
        sh->value = &cs_values[i];
        return;
    }
    for (size_t i = 0; i < sizeof cs_forms / sizeof cs_forms[0]; i++) {
        if (strcmp(cs_forms[i].form, sh->form) != 0) continue;
        vector = true;
        if (sh->cs && strcmp(cs_forms[i].cs, sh->cs) == 0) {
            sh->inside = cs_forms[i].inside;
            return;
        }
    }
    for (int i = 0; forms[i]; i++) known |= strcmp(forms[i], sh->form) == 0;
    sh->unread = vector ? sh->cs != NULL : !known;
}

static const char *local_path(const project *p, const char *path)
{
    return strlen(path) > p->project_length && strncmp(path, p->assets, p->project_length) == 0 ? path + p->project_length : path;
}

// ---------------------------------------------------------------------------
// Unity's tags that the game's simulated C# names

static int compare_tags(const void *a, const void *b)
{
    return strcmp(((const map_tag *)a)->tag, ((const map_tag *)b)->tag);
}

// One assembly's tags, after those of the assemblies before it: a tag two assemblies name is one, set where either
// sets it.
static void read_tags(project *p, const json *tags)
{
    for (int i = 0; tags && tags->kind == JSON_ARRAY && i < tags->count; i++) {
        const char *tag = json_str(json_get(tags->items[i], "tag")), *name = json_str(json_get(tags->items[i], "name"));
        const json *set = json_get(tags->items[i], "set");
        if (!tag || !name) continue;
        map_tag *found = NULL;
        for (int k = 0; k < p->tag_count && !found; k++) {
            if (strcmp(p->tags[k].tag, tag) == 0) found = &p->tags[k];
        }
        if (!found) {
            grow((void **)&p->tags, &p->tag_capacity, p->tag_count, sizeof *p->tags);
            found = &p->tags[p->tag_count++];
            *found = (map_tag){dup(tag), dup(name), false};
        }
        found->set = found->set || (set && set->kind == JSON_TRUE);
    }
}

// What the game's code does to colliders no build can name, another object's (the lowering's Unity.Physics.Colliders), by
// which every object's are baked: reset with `active_kept`
static struct {
    bool switches_3d, switches_2d; // Turned off or on, or made a trigger or solid ("switchesEveryCollider", "...2D")
    bool apart_3d, apart_2d;       // ...or asked what one of an object's several is ("collidersApart", "collidersApart2D")
    bool shapes_2d;                // A 2D one's offset or material set ("shapesEveryCollider2D")
    bool mixes_2d;                 // ...any's material, an object's own too, which says how it mixes ("givesMaterials2D")
    bool sizes_3d, sizes_2d;       // A box's, a sphere's or a capsule's own size set or read ("sizesEveryCollider", "...2D")
    bool platforms_2d;             // A PlatformEffector2D turned, or its offset read ("turnsEveryPlatform2D")
    bool marked;                   // The text has UnityColliderPart, the mark of an object's further ones ("namesColliderParts")
    bool kinds_2d;                 // ...or UnityCollider2DKind, which Unity's kind each 2D one is ("namesCollider2DKinds")
} every_collider;

static int compare_layers(const void *a, const void *b)
{
    return strcmp(((const map_layer *)a)->layer, ((const map_layer *)b)->layer);
}

// One assembly's layers, after those of the assemblies before it: a layer two assemblies name is one. And whether its
// code reads an object's layer, which any assembly's doing has every object on a layer other than Default say which,
// and whether it reads either physics' Layer Collision Matrix, 3D's or 2D's, or changes 2D's.
static void read_layers(project *p, const json *facts)
{
    const char *assembly = json_str(json_get(facts, "assembly"));
    const json *layers = json_get(facts, "layers");
    for (int i = 0; layers && layers->kind == JSON_ARRAY && i < layers->count; i++) {
        const char *layer = json_str(json_get(layers->items[i], "layer")), *name = json_str(json_get(layers->items[i], "name"));
        if (!layer || !name) continue;
        bool known = false;
        for (int k = 0; k < p->layer_count && !known; k++) known = strcmp(p->layers[k].layer, layer) == 0;
        if (known) continue;
        grow((void **)&p->layers, &p->layer_capacity, p->layer_count, sizeof *p->layers);
        p->layers[p->layer_count++] = (map_layer){dup(layer), dup(name)};
    }
    const json *reads = json_get(facts, "objectLayers");
    p->object_layers = p->object_layers || (reads && reads->kind == JSON_TRUE);
    const json *matrix = json_get(facts, "layerMatrix");
    p->layer_matrix = p->layer_matrix || (matrix && matrix->kind == JSON_TRUE);
    const json *matrix_2d = json_get(facts, "layerMatrix2D");
    p->layer_matrix_2d = p->layer_matrix_2d || (matrix_2d && matrix_2d->kind == JSON_TRUE);
    if (matrix_2d && matrix_2d->kind == JSON_TRUE && !p->matrix_2d_read) p->matrix_2d_read = dup(assembly ? assembly : "?");
    const json *live_2d = json_get(facts, "layerMatrix2DSet");
    if (live_2d && live_2d->kind == JSON_TRUE) {
        p->layers_live_2d = true;
        if (!p->matrix_2d_set) p->matrix_2d_set = dup(assembly ? assembly : "?");
    }
    const json *set = json_get(facts, "layersSet");
    p->layers_set = p->layers_set || (set && set->kind == JSON_TRUE);
    const json *steps = json_get(facts, "physicsSteps");
    p->physics_steps = p->physics_steps || (steps && steps->kind == JSON_TRUE);
    const json *source = json_get(facts, "namesSource");
    p->source_named = p->source_named || (source && source->kind == JSON_TRUE);
    const json *ignores = json_get(facts, "ignoresCollisions2D");
    p->ignores_2d = p->ignores_2d || (ignores && ignores->kind == JSON_TRUE);
    const json *every = json_get(facts, "weighsEveryBody2D");
    p->weighs_every_body_2d = p->weighs_every_body_2d || (every && every->kind == JSON_TRUE);
    const json *sends = json_get(facts, "sendsEveryBody"), *sends_2d = json_get(facts, "sendsEveryBody2D");
    p->sends_every_body = p->sends_every_body || (sends && sends->kind == JSON_TRUE);
    p->sends_every_body_2d = p->sends_every_body_2d || (sends_2d && sends_2d->kind == JSON_TRUE);
    static const struct {
        const char *fact;
        bool *kept;
    } colliders[] = {{"switchesEveryCollider", &every_collider.switches_3d}, {"switchesEveryCollider2D", &every_collider.switches_2d},
                     {"collidersApart", &every_collider.apart_3d}, {"collidersApart2D", &every_collider.apart_2d},
                     {"shapesEveryCollider2D", &every_collider.shapes_2d}, {"givesMaterials2D", &every_collider.mixes_2d}, {"turnsEveryPlatform2D", &every_collider.platforms_2d},
                     {"namesColliderParts", &every_collider.marked}, {"namesCollider2DKinds", &every_collider.kinds_2d},
                     {"sizesEveryCollider", &every_collider.sizes_3d}, {"sizesEveryCollider2D", &every_collider.sizes_2d}};
    for (size_t i = 0; i < sizeof colliders / sizeof colliders[0]; i++) {
        const json *said = json_get(facts, colliders[i].fact);
        *colliders[i].kept = *colliders[i].kept || (said && said->kind == JSON_TRUE);
    }
    const json *locks = json_get(facts, "locksEveryBody");
    p->locks_every_body = p->locks_every_body || (locks && locks->kind == JSON_TRUE);
    const json *asks = json_get(facts, "asksBodies2D"), *types = json_get(facts, "setsBodyType2D");
    p->asks_bodies_2d = p->asks_bodies_2d || (asks && asks->kind == JSON_TRUE);
    p->sets_body_type_2d = p->sets_body_type_2d || (types && types->kind == JSON_TRUE);
}

// A GameObject's m_Layer as a layer: Unity's are 0 to 31, and anything else (a file no editor wrote) is Default
static int layer_number(const double layer)
{
    return layer >= 0 && layer <= 31 ? (int)layer : 0;
}

// The tag of the code's that a GameObject has, or NULL: for none, and for a tag no code names.
static const map_tag *tag_named(const project *p, const char *tag)
{
    if (!tag || !p->tag_count) return NULL;
    const map_tag key = {(char *)tag, NULL, false};
    return bsearch(&key, p->tags, (size_t)p->tag_count, sizeof *p->tags, compare_tags);
}

// What the build declares of the tags, once for every assembly of the game's (the lowering of a folder's C# writes the
// same for its one text): each tag's component, and for a tag code gives an object the function that gives it, which
// takes every other tag off the entity, as a GameObject has one. A tag code gives is [Sparse], kept in the entity's
// row: code gives it to whatever entity it is handed, so as a component that moves its entity each such tag would
// double the archetypes the game is compiled for. It is [TickEnd]: the tag an object is given and those it loses for it
// turn together, for the code that gives it too. In the
// tags' order, which is the same wherever the project is built. NULL where the code names none. malloc'd.
static char *tag_declarations(const project *p)
{
    if (!p->tag_count) return NULL;
    text t = {0};
    puts_(&t, "// Unity's tags that the game's C# names: an entity has a tag's component while it has the tag\n"
              "namespace UnityEngine.Tags\n{\n");
    bool set = false;
    for (int i = 0; i < p->tag_count; i++) {
        putf(&t, "    %scomponent %s { }\n", p->tags[i].set ? "[Sparse, TickEnd] " : "", p->tags[i].name);
        set = set || p->tags[i].set;
    }
    puts_(&t, "}\n");
    if (!set) return t.s;
    puts_(&t, "\n// `tag = \"...\"`: an object has one tag, so every other is taken off the entity\nnamespace UnityEngine.SetTag\n{\n");
    bool first = true;
    for (int i = 0; i < p->tag_count; i++) {
        if (!p->tags[i].set) continue;
        putf(&t, "%s    void %s(Entity entity)\n    {\n", first ? "" : "\n", p->tags[i].name);
        first = false;
        for (int k = 0; k < p->tag_count; k++) {
            if (k != i) putf(&t, "        entity.Remove(UnityEngine.Tags.%s);\n", p->tags[k].name);
        }
        putf(&t, "        entity.Add(UnityEngine.Tags.%s);\n    }\n", p->tags[i].name);
    }
    puts_(&t, "}\n");
    return t.s;
}

static size_t bake_said; // Where the bake's own warnings start (say_since): what's kept of it has them (unity_kept.inc)

// Whether the game's lowered C# has one of `words` (to a NULL)
static bool csharp_says(const project *p, const char *const *words)
{
    text folder = {0};
    put(&folder, p->assets, p->project_length);
    puts_(&folder, UNITY_CSHARP_FOLDER);
    const bool said = disk_says(folder.s, ".purr", words);
    free(folder.s);
    return said;
}

// What one of Unity's settings files of the project's (ProjectSettings/<file>) says, malloc'd, or NULL where it has none:
// the editor's unsaved copy where there's one (UNITY_UNSAVED_FOLDER), else the file
static char *settings_text(const project *p, const char *file)
{
    static const char *const folders[] = {UNITY_UNSAVED_FOLDER, ""};
    char *body = NULL;
    for (int i = p->has_unsaved ? 0 : 1; i < 2 && !body; i++) {
        text path = {0};
        put(&path, p->assets, p->project_length);
        putf(&path, "%sProjectSettings/%s", folders[i], file);
        body = disk_read(path.s, NULL);
        free(path.s);
    }
    return body;
}

#include "unity_keys.inc"
#include "unity_input.inc"
static void action_limits_read(project *p, const json *facts); // unity_actions.inc
static void action_limits_free(project *p);

// One assembly's simulated classes (UNITY_CSHARP_FOLDER's <assembly>.identities.json, version 1): its shapes and
// enums after the project's, as components.json has them, and each class a component, with its fields Unity serializes
// that are the simulation's state, a prefab the code makes entities from among them (kind "prefab", with the line
// that does as "spawned"). A field of the class's own (local, or Unity's alone) stays in Unity's object, and one Unity
// doesn't serialize has its declared default.
static bool dev_kept = true; // A development build (unity_assets_set_dev)

void unity_assets_set_dev(const bool dev)
{
    dev_kept = dev;
}

// What the facts say is [Dev], a class or a command, in a build that has none of it
static bool dev_left_out(const json *of)
{
    const json *dev = json_get(of, "dev");
    return !dev_kept && dev && dev->kind == JSON_TRUE;
}

// The facts' ScriptableObject classes ("data"), each a data type whose rows are its assets: its name, its C# class,
// its file and line, and its fields as a component's, whose shapes are numbered from the file's first (`base`).
static void read_data(project *p, const json *data, const int base)
{
    for (int i = 0; data && data->kind == JSON_ARRAY && i < data->count; i++) {
        const json *j = data->items[i];
        const char *name = json_str(json_get(j, "name")), *file = json_str(json_get(j, "file"));
        if (!name || !file || dev_left_out(j)) continue;
        grow((void **)&p->data, &p->data_capacity, p->data_count, sizeof *p->data);
        map_component *m = &p->data[p->data_count++];
        memset(m, 0, sizeof *m);
        m->name = dup(name);
        m->identity = true; // The game's own C#: an enum's number with no member is the field's, as a simulated class's
        m->file = dup(file);
        m->line = json_int(json_get(j, "line"), 0);
        m->class_name = json_dup(j, "class");
        if (!m->class_name) m->class_name = dup(name);
        const json *tile = json_get(j, "tile");
        m->tile = tile && tile->kind == JSON_TRUE;
        m->family = json_dup(j, "row");
        m->number = json_int(json_get(j, "number"), 0);
        m->last = json_int(json_get(j, "last"), 0);
        const json *abstract = json_get(j, "abstract");
        m->abstract = abstract && abstract->kind == JSON_TRUE;
        m->fields = read_fields(json_get(j, "fields"), &m->field_count);
        for (int k = 0; k < m->field_count; k++) m->fields[k].shape += base;
    }
}

// The game's code turns objects off, and an object saved off is kept, off (unity_active.inc)
static bool active_kept;
static bool active_left; // ...or an assembly that turns nothing off leaves out of its code what is off all the same
static bool off_found; // An assembly's code searches for objects with a component, the ones that are off too (unity_active.inc)
static bool clips_turn_off, clips_switch_3d; // Whether a clip turns an object with a simulated class off, or a 3D collider (unity_clip_match.inc)
static bool held_ever; // Whether an asset has an object that is off where nothing turns objects off (unity_referenced.inc)
static bool either_kept; // Whether an assembly has a field the Inspector decides, whose mark is declared (unity_effects.inc)
static int active_sent; // ...and of the events its turns send, Enabling (1) and Disabling (2), and Unstarted (4); a clip's, those (16) and (32)
static void active_read(const json *facts);
// The game's code asks what is under an object that may be any entity's (unity_children.inc)
static bool children_any;
static void children_read(const json *facts);
// ...or what the plain GameObjects above one answer (unity_plain.inc)
static void plain_reset(void);
static void plain_read(const json *facts);
static void plain_read_class(map_component *m, const json *identity);
// ...and reads or sets what breaks a joint, or connects one elsewhere (unity_joints.inc)
static bool joints_measured, joints_reconnected, joints_sprung, joints_driven;
static void joints_read(const json *facts);
// ...and sets a Transform's scale: each shaped entity is baked with the scale it's made at (unity_physics.inc, made_at)
static bool scales_set;
// ...and moves objects by their Transforms, or sizes them (unity_moved.inc): any at all, what the Inspector sets a field to,
// or any object there is; and whether it gives one a parent
static struct {
    bool any, held, found;
    bool scales_any, scales_held, scales_found;
    bool parents;
} moves;
static void moves_read(const json *facts);
// ...and the names it finds objects by (unity_names.inc)
static void names_read(const json *facts);
static void names_reset(void);

static int effect_shape(project *p); // A field the code makes an effect of (unity_effects.inc)
static void hides_read(project *p, map_component *c, const json *field, const char *key); // (unity_hides.inc)
// ...and a UnityEvent the simulation raises, whose Inspector's listeners the bake reads (unity_listeners.inc)
static int listeners_shape(project *p);
static void listeners_read(const json *facts);
static void listeners_reset(void);
static void wired_read(const json *facts); // ...and the methods a click can't call (unity_wired.inc)
static void wired_reset(void);

static void animators_facts_read(const json *facts); // The names its code uses of PurrAnimators, and its clips' events (unity_animators.inc)
static void animators_reset(void);
// ...and its calls that ask a baked NavMesh and its use of agents, without which none is of the match (unity_navmeshes.inc),
// and nor are the obstacles in the way and the links between NavMeshes, but where the code turns those (`obstacles_turned`, `links_turned`)
static bool navmeshes_asked, agents_asked, obstacles_asked, obstacles_turned, links_asked, links_turned;
static void navmeshes_facts_read(const json *facts);
static void navmeshes_reset(void);
// ...and whether it uses Tilemaps, without which none is of the match (unity_tilemaps.inc)
static bool tilemaps_asked;
static void tilemaps_facts_read(const json *facts);
static void tilemaps_reset(void);

static void read_identities(void *user, const char *path)
{
    project *p = user;
    const char *said = local_path(p, path);
    size_t size = 0;
    char *body = disk_read_facts(path, &size);
    const json *facts = body ? json_parse(body, size) : NULL;
    const json *identities = json_get(facts, "identities"), *shapes = json_get(facts, "shapes"), *enums = json_get(facts, "enums");
    const int version = json_int(json_get(facts, "version"), 0);
    if (!identities || identities->kind != JSON_ARRAY) {
        say_error_at(said, 0, 0, "this file has no valid list of simulated classes (JSON \"identities\"). Recompile the "
                     "project's C# in Unity");
        p->failed = true;
    } else if (version != 1) {
        say_error_at(said, 0, 0, "this file is version %d, but this purr reads version 1. Update purr and the project's "
                     "package so their versions match", version);
        p->failed = true;
    } else {
        const int base = p->shape_count, shape_count = shapes && shapes->kind == JSON_ARRAY ? shapes->count : 0;
        p->shapes = realloc(p->shapes, sizeof *p->shapes * (size_t)(base + shape_count + 1));
        if (!p->shapes) abort();
        for (int i = 0; i < shape_count; i++) {
            map_shape *sh = &p->shapes[p->shape_count++];
            read_shape(shapes->items[i], sh);
            shape_as_authored(sh);
            // The file's shapes are numbered from its first
            if (sh->element >= 0) sh->element += base;
            for (int k = 0; k < sh->field_count; k++) sh->fields[k].shape += base;
        }
        for (int i = 0; enums && enums->kind == JSON_ARRAY && i < enums->count; i++) read_enum(p, enums->items[i]);
        for (int i = 0; i < identities->count; i++) {
            const json *j = identities->items[i];
            const char *name = json_str(json_get(j, "name")), *file = json_str(json_get(j, "file"));
            if (!name || !file || dev_left_out(j)) continue;
            map_component *m = add_component(p, name);
            m->identity = true;
            m->file = dup(file);
            m->line = json_int(json_get(j, "line"), 0);
            m->class_name = json_dup(j, "class");
            if (!m->class_name) m->class_name = dup(name);
            free(m->assembly);
            m->assembly = json_dup(facts, "assembly");
            m->requires = read_strings(json_get(j, "requires"), &m->require_count);
            m->base = json_dup(j, "base");
            m->interfaces = read_strings(json_get(j, "interfaces"), &m->interface_count);
            m->disabled = read_strings(json_get(j, "disabled"), &m->disabled_count); // (unity_active.inc)
            const json *switches = json_get(j, "switchesColliders");
            m->switches_colliders = switches && switches->kind == JSON_TRUE;
            const json *moved = json_get(j, "movesTransform"), *scaled = json_get(j, "scalesTransform"), *under = json_get(j, "movesUnder");
            m->moves_transform = moved && moved->kind == JSON_TRUE;
            m->scales_transform = scaled && scaled->kind == JSON_TRUE;
            m->moves_under = under && under->kind == JSON_TRUE;
            moves.scales_any = moves.scales_any || m->scales_transform;
            const json *controller = json_get(j, "switchesController");
            m->switches_controller = controller && controller->kind == JSON_TRUE;
            const json *children = json_get(j, "children");
            m->children = children && children->kind == JSON_TRUE;
            const json *finds = json_get(j, "finds");
            m->finds = finds && finds->kind == JSON_TRUE;
            plain_read_class(m, j);
            const json *keeps = json_get(j, "keeps"); // Its code keeps its object across scene loads (check_identities)
            free(m->keeps);
            m->keeps = keeps ? json_dup(keeps, "file") : NULL;
            m->keeps_line = keeps ? json_int(json_get(keeps, "line"), 0) : 0;
            const json *scene = json_get(j, "movesScene");
            m->moves_scene = scene && scene->kind == JSON_TRUE;
            const json *taken = json_get(j, "taken");
            m->taken = taken && taken->kind == JSON_TRUE;
            const json *leaves = json_get(j, "leavesParent");
            m->leaves_parent = leaves && leaves->kind == JSON_TRUE;
            const json *touches = json_get(j, "touches"); // The physics' touch events its methods hear (physics_hears)
            m->touches = 0;
            for (int k = 0; touches && touches->kind == JSON_ARRAY && k < touches->count; k++) {
                const char *heard = json_str(touches->items[k]);
                if (!heard) continue;
                if (strcmp(heard, "Box3D.Touched") == 0 || strcmp(heard, "Box3D.Parted") == 0) m->touches |= TOUCHES_3D;
                else if (strcmp(heard, "Box3D.Hit") == 0) m->touches |= HITS_3D;
                else if (strcmp(heard, "Box2D.Touched") == 0 || strcmp(heard, "Box2D.Parted") == 0 || strcmp(heard, "Box2D.Hit") == 0)
                    m->touches |= TOUCHES_2D;
            }
            for (int k = 0; k < m->collision_count; k++) free(m->collisions[k]);
            free(m->collisions);
            m->collisions = read_strings(json_get(j, "collisions"), &m->collision_count); // (physics_part_unheard)
            const json *fields = json_get(j, "fields");
            const int n = fields && fields->kind == JSON_ARRAY ? fields->count : 0;
            m->fields = grab(sizeof *m->fields * (size_t)(n + 1));
            for (int k = 0; k < n; k++) {
                const json *f = fields->items[k];
                const json *shape = json_get(f, "shape"), *serialized = json_get(f, "serialized");
                const char *field = json_str(json_get(f, "name")), *key = json_str(json_get(f, "key"));
                // A field typed by an interface, which Unity doesn't save: the field the post-processor gives the
                // class for it is what Unity saves the object under (`<mark>k__BackingField`)
                if (json_str(json_get(f, "saved"))) key = json_str(json_get(f, "saved"));
                const char *kind = json_str(json_get(f, "kind"));
                // One of Unity's the code makes an effect of, which has no shape (unity_effects.inc)
                const json *effect = kind && strcmp(kind, "unity") == 0 ? json_get(f, "effect") : NULL;
                // ...and a UnityEvent the simulation raises, whose Inspector's listeners are read (unity_listeners.inc)
                const json *heard = kind && strcmp(kind, "unity") == 0 ? json_get(f, "listeners") : NULL;
                const bool listeners = heard && heard->kind == JSON_TRUE;
                hides_read(p, m, f, key); // ...and one whose object this machine's own code turns off
                if (!field || !key || (!effect && !listeners && (!shape || shape->kind != JSON_NUMBER))) continue;
                if (!serialized || serialized->kind != JSON_TRUE || !kind) continue;
                if (strcmp(kind, "state") != 0 && strcmp(kind, "prefab") != 0 && !effect && !listeners) continue;
                const int at = effect ? effect_shape(p) : listeners ? listeners_shape(p) : (int)shape->number + base;
                map_field *to = &m->fields[m->field_count++];
                *to = (map_field){dup(field), dup(key), at, NULL, 0, NULL, 0, NULL, NULL, NULL, NULL, false, false, false, false, NULL, NULL};
                to->starts = json_dup(f, "starts");
                to->formerly = read_strings(json_get(f, "formerly"), &to->formerly_count);
                const json *turned = json_get(f, "turned");
                to->turned = turned && turned->kind == JSON_TRUE;
                const json *spawned = effect ? effect : json_get(f, "spawned");
                to->spawned = spawned ? json_dup(spawned, "file") : NULL;
                to->spawned_line = json_int(json_get(spawned, "line"), 0);
                const char *initial = json_str(json_get(f, "default"));
                to->initial = initial && initial[0] == '"' ? dup(initial) : NULL; // (a string's: unity_keys.inc)
                const json *slots = json_get(f, "playerSlots");
                to->player_slots = slots && slots->kind == JSON_TRUE;
                const json *either = json_get(f, "either"); // (unity_effects.inc)
                to->either = either && either->kind == JSON_TRUE && strcmp(kind, "prefab") == 0;
                either_kept = either_kept || to->either;
                to->listeners = listeners;
            }
        }
        read_tags(p, json_get(facts, "tags"));
        read_layers(p, facts);
        active_read(facts); // Whether its code turns objects off (unity_active.inc)
        children_read(facts); // ...and asks what is under an object that may be any entity's (unity_children.inc)
        plain_read(facts); // ...and what the plain GameObjects above one answer (unity_plain.inc)
        joints_read(facts); // ...and measures joints or connects them elsewhere (unity_joints.inc)
        const json *scales = json_get(facts, "scalesSet");
        scales_set = scales_set || (scales && scales->kind == JSON_TRUE); // ...and sets a Transform's scale
        moves_read(facts); // ...and whose Transforms it moves or sizes (unity_moved.inc)
        names_read(facts); // ...and the names it finds objects by (unity_names.inc)
        listeners_read(facts); // ...and the pairs of its UnityEvents' Inspector listeners it read (unity_listeners.inc)
        wired_read(facts); // ...and its methods that no other event of the Inspector's may call (unity_wired.inc)
        animators_facts_read(facts); // ...and the names its code uses of PurrAnimators, and its clips' events (unity_animators.inc)
        navmeshes_facts_read(facts); // ...and what it asks a baked NavMesh (unity_navmeshes.inc)
        tilemaps_facts_read(facts); // ...and whether it uses Tilemaps (unity_tilemaps.inc)
        read_data(p, json_get(facts, "data"), base);
        keys_read(p, facts);
        axes_read(p, facts);
        action_limits_read(p, facts);
    }
    if (facts) json_release();
    free(body);
}

// Fast prefix read of a Unity .meta file's GUID (line 2 in every Unity .meta; falls back to full read if longer).
// Returns true iff a "\nguid: " header was found. On any thread: the walk that finds the metas notes each one's stamp.
static bool read_meta_guid(const char *path, char guid[33])
{
    guid[0] = '\0';
    FILE *f = disk_open_noted(path);
    if (!f) return false;
    char head[512];
    const size_t got = fread(head, 1, sizeof head - 1, f);
    fclose(f);
    head[got] = '\0';
    const char *g = strstr(head, "\nguid: ");
    char *body = NULL;
    if (got == sizeof head - 1 && (!g || (size_t)(g - head) + 7 + 32 > got)) {
        body = disk_read_noted(path, NULL);
        g = body ? strstr(body, "\nguid: ") : NULL;
    }
    if (!g) {
        free(body);
        return false;
    }
    g += 7;
    int n = 0;
    while (n < 32 && ((g[n] >= '0' && g[n] <= '9') || (g[n] >= 'a' && g[n] <= 'f'))) n++;
    memcpy(guid, g, (size_t)n);
    memset(guid + n, 0, (size_t)(33 - n));
    free(body);
    return n > 0;
}

static uint32_t guid_hash(const char *guid)
{
    uint32_t h = 2166136261u;
    for (int i = 0; guid[i]; i++) h = (h ^ (uint8_t)guid[i]) * 16777619u;
    return h;
}

// The GUID a file's .meta gives it ("" for none). The file is as the facts have it, which is as Unity names it to the
// compiler: its path from the project's folder (Assets/..., Packages/<package>/... for a package in the project,
// Library/PackageCache/<package>@<hash>/... for one Unity fetched), or its whole path, for a package in a folder
// outside the project (Unity 6000.0 and 6000.6). Another version of a fetched package is in a folder of another hash,
// and Unity doesn't compile an assembly whose files are the same in it, so its facts still name the folder that is
// gone: the file is then looked for in the one the package has now.
static void meta_guid(const project *p, const char *file, char guid[33])
{
    guid[0] = '\0';
    text path = {0};
    const bool whole = file[0] == '/' || file[0] == '\\' || (file[0] && file[1] == ':');
    if (!whole) put(&path, p->assets, p->project_length);
    putf(&path, "%s.meta", file);
    if (!read_meta_guid(path.s, guid)) {
        char *now = disk_package_now(path.s);
        if (now) read_meta_guid(now, guid);
        free(now);
    }
    free(path.s);
    if (strlen(guid) != 32) guid[0] = '\0';
}

// Whether a class is the one its C# file is named after: Game.Enemy in Assets/Units/Enemy.cs.
static bool named_as_its_file(const map_component *c)
{
    const char *base = c->file, *name = c->class_name;
    for (const char *at = c->file; *at; at++) {
        if (*at == '/' || *at == '\\') base = at + 1;
    }
    for (const char *at = c->class_name; *at; at++) {
        if (*at == '.') name = at + 1;
    }
    const size_t n = strlen(name);
    return strncmp(base, name, n) == 0 && strcmp(base + n, ".cs") == 0;
}

// The class a simulated class is declared inside, as C# writes it (Deep.Outer for the facts' Deep.Outer+Inner), or
// NULL where it's inside none. Unity gives a class inside another no script, whatever its file is called (6000.0 and
// 6000.6 save an object given one from code with `m_Script: {fileID: 0}`). malloc'd.
static char *outer_class(const map_component *c)
{
    const char *plus = strrchr(c->class_name, '+');
    if (!plus) return NULL;
    const size_t n = (size_t)(plus - c->class_name);
    char *outer = grab(n + 1);
    memcpy(outer, c->class_name, n);
    for (char *at = outer; *at; at++) {
        if (*at == '+') *at = '.';
    }
    return outer;
}

static int compare_guids(const void *a, const void *b)
{
    return strcmp(a, b);
}

// Each simulated class's script GUID, its C# file's (from the file's .meta, wherever in the project it is: Assets or
// a package's folder). Unity gives a file's script to one class, the one of the file's name where there is one (a
// prefab saved with another class of the file has no script: `m_Script: {fileID: 0}`), so that class has the GUID and
// the file's others none. A file with no simulated class of its name may be another class's script, which the facts
// don't say: an error, as an object's script couldn't be told from it.
static void find_scripts(project *p)
{
    for (int i = 0; i < p->component_count; i++) {
        map_component *c = &p->components[i];
        if (!c->identity) continue;
        bool named = named_as_its_file(c), first = true, any = named;
        for (int k = 0; k < p->component_count; k++) {
            const map_component *other = &p->components[k];
            if (k == i || !other->identity || strcmp(other->file, c->file) != 0) continue;
            any = any || named_as_its_file(other);
            first = first && k > i;
        }
        if (!any) {
            char *outer = first ? outer_class(c) : NULL;
            if (outer) {
                say_error_at(c->file, c->line, 0,
                             "%s is inside another class, %s, so Unity can't add it to objects. Move %s to its "
                             "own file, named after it", c->name, outer, c->name);
                p->failed = true;
            } else if (first) {
                say_error_at(c->file, c->line, 0,
                             "%s is in a file that isn't named after it, so Unity can't add it to objects. Move "
                             "%s to its own file, named after it", c->name, c->name);
                p->failed = true;
            }
            free(outer);
            continue;
        }
        c->unplaced = !named;
        if (!named) continue;
        meta_guid(p, c->file, c->guid);
        if (!c->guid[0]) {
            say_error_at(c->file, c->line, 0,
                         "%s's file has no .meta with a GUID. Open the project in Unity to create it, then "
                         "build again", c->name);
            p->failed = true;
            continue;
        }
        grow((void **)&p->scripts, &p->script_capacity, p->script_count, sizeof *p->scripts);
        memcpy(p->scripts[p->script_count++], c->guid, sizeof c->guid);
    }
    if (p->script_count) qsort(p->scripts, (size_t)p->script_count, sizeof *p->scripts, compare_guids);
}

// Each data type's script GUID, its C# file's, which its assets name it by. Unity makes an asset of the class a file
// is named after and of no other (one of another class is saved with no script, and lost), so a ScriptableObject in a
// file of another name, or inside another class, has no assets: an error, as no asset of it could be made. But an abstract
// class needs none, and one that extends another of the game's may be there for its code alone.
static void find_data_scripts(project *p)
{
    for (int i = 0; i < p->data_count; i++) {
        map_component *c = &p->data[i];
        char *outer = outer_class(c);
        if (c->abstract || (c->number > 1 && (outer || !named_as_its_file(c)))) {
            free(outer);
            continue;
        }
        if (outer) {
            say_error_at(c->file, c->line, 0,
                         "the ScriptableObject %s is inside another class, %s, so Unity can't make assets of "
                         "it. Move %s to its own file, named after it", c->name, outer, c->name);
            p->failed = true;
        } else if (!named_as_its_file(c)) {
            say_error_at(c->file, c->line, 0,
                         "the ScriptableObject %s is in a file that isn't named after it, so Unity can't make "
                         "assets of it. Move %s to its own file, named after it", c->name, c->name);
            p->failed = true;
        } else {
            meta_guid(p, c->file, c->guid);
            if (!c->guid[0]) {
                say_error_at(c->file, c->line, 0,
                             "%s's file has no .meta with a GUID. Open the project in Unity to create it, "
                             "then build again", c->name);
                p->failed = true;
            }
        }
        free(outer);
    }
}

// The data type whose script `guid` is, in project's data; -1 for none
static int data_of_script(const project *p, const char *guid)
{
    if (!guid[0] || !p->data_count) return -1;
    if (p->data_buckets) {
        const uint32_t mask = (uint32_t)p->data_bucket_cap - 1u;
        for (uint32_t at = guid_hash(guid) & mask;; at = (at + 1u) & mask) {
            const int i = p->data_buckets[at];
            if (i < 0) return -1;
            if (strcmp(p->data[i].guid, guid) == 0) return i;
        }
    }
    for (int i = 0; i < p->data_count; i++) {
        if (strcmp(p->data[i].guid, guid) == 0) return i;
    }
    return -1;
}

static void build_scan_guids(scan_guid_table *t, const char (*scripts)[33], int script_count, int more);

static void index_component_guids(project *p)
{
    if (p->component_count > 0) {
        int cap = 16;
        while (cap < p->component_count * 2) cap *= 2;
        p->comp_buckets = malloc(sizeof *p->comp_buckets * (size_t)cap);
        if (!p->comp_buckets) abort();
        for (int i = 0; i < cap; i++) p->comp_buckets[i] = -1;
        p->comp_bucket_cap = cap;
        const uint32_t mask = (uint32_t)cap - 1u;
        for (int i = 0; i < p->component_count; i++) {
            if (!p->components[i].guid[0]) continue;
            uint32_t at = guid_hash(p->components[i].guid) & mask;
            while (p->comp_buckets[at] >= 0) {
                if (strcmp(p->components[p->comp_buckets[at]].guid, p->components[i].guid) == 0) break;
                at = (at + 1u) & mask;
            }
            if (p->comp_buckets[at] < 0) p->comp_buckets[at] = i;
        }
    }
    if (p->data_count > 0) {
        int cap = 16;
        while (cap < p->data_count * 2) cap *= 2;
        p->data_buckets = malloc(sizeof *p->data_buckets * (size_t)cap);
        if (!p->data_buckets) abort();
        for (int i = 0; i < cap; i++) p->data_buckets[i] = -1;
        p->data_bucket_cap = cap;
        const uint32_t mask = (uint32_t)cap - 1u;
        for (int i = 0; i < p->data_count; i++) {
            if (!p->data[i].guid[0]) continue;
            uint32_t at = guid_hash(p->data[i].guid) & mask;
            while (p->data_buckets[at] >= 0) {
                if (strcmp(p->data[p->data_buckets[at]].guid, p->data[i].guid) == 0) break;
                at = (at + 1u) & mask;
            }
            if (p->data_buckets[at] < 0) p->data_buckets[at] = i;
        }
    }
    build_scan_guids(&p->scan_guids, p->scripts, p->script_count, 0);
}

static char *components_file; // unity_assets_set_components

void unity_assets_set_components(const char *path)
{
    free(components_file);
    components_file = path ? dup(path) : NULL;
}

// The components of the components.json at `path`, for the caller to read. With `gone`, only those there are none of yet,
// and by their names alone: the game has them no more, and a prefab that does is told so as it compiles
static void read_components_file(project *p, const char *path, const bool gone)
{
    size_t size = 0;
    char *body = path[0] ? disk_read(path, &size) : NULL;
    const json *map = body ? json_parse(body, size) : NULL;
    const json *components = json_get(map, "components"), *enums = json_get(map, "enums"), *shapes = json_get(map, "shapes");
    if (!gone) {
        const int shape_count = shapes && shapes->kind == JSON_ARRAY ? shapes->count : 0;
        p->shapes = grab(sizeof *p->shapes * (size_t)(shape_count + 1));
        for (int i = 0; i < shape_count; i++) read_shape(shapes->items[i], &p->shapes[p->shape_count++]);
        for (int i = 0; enums && enums->kind == JSON_ARRAY && i < enums->count; i++) read_enum(p, enums->items[i]);
    }
    const int had = p->component_count;
    for (int i = 0; components && components->kind == JSON_ARRAY && i < components->count; i++) {
        const json *c = components->items[i];
        const char *name = json_str(json_get(c, "name")), *guid = json_str(json_get(c, "guid"));
        bool there = !name || !guid;
        for (int k = 0; gone && !there && k < had; k++) there = strcmp(p->components[k].guid, guid) == 0;
        if (there) continue;
        map_component *m = add_component(p, name);
        snprintf(m->guid, sizeof m->guid, "%s", guid);
        m->fields = read_fields(gone ? NULL : json_get(c, "fields"), &m->field_count);
    }
    if (map) json_release();
    free(body);
}

// The game's .purr components, as the build found them (unity_assets_set_components) or the last build left them, and
// its simulated classes, if its C# has been lowered (each assembly's identities.json, in name order).
static void read_components(project *p)
{
    text packaged = {0};
    put(&packaged, p->assets, p->project_length);
    puts_(&packaged, UNITY_COMPONENTS_FILE);
    read_components_file(p, components_file ? components_file : packaged.s, false);
    if (components_file && components_file[0]) read_components_file(p, packaged.s, true);
    free(packaged.s);
    text folder = {0};
    put(&folder, p->assets, p->project_length);
    puts_(&folder, UNITY_CSHARP_FOLDER);
    active_left = off_found = held_ever = false;
    memset(&every_collider, 0, sizeof every_collider);
    active_kept = false; // ...until an assembly's facts say its code turns objects off (unity_active.inc)
    children_any = false; // ...or asks what is under any entity's object (unity_children.inc)
    plain_reset(); // ...or what the plain GameObjects above one answer (unity_plain.inc)
    joints_measured = joints_reconnected = joints_sprung = joints_driven = false; // ...or measures, connects or springs joints (unity_joints.inc)
    scales_set = false; // ...or sets a Transform's scale (unity_physics.inc)
    memset(&moves, 0, sizeof moves); // ...or moves an object by its Transform, or sizes it (unity_moved.inc)
    names_reset(); // ...or finds objects by a name (unity_names.inc)
    active_sent = 0;
    either_kept = false; // ...and has a field the Inspector decides (unity_effects.inc)
    listeners_reset(); // ...and the pairs of the Inspector's listeners it read (unity_listeners.inc)
    wired_reset(); // ...and the methods a click can't call (unity_wired.inc)
    animators_reset(); // ...and uses PurrAnimators' names, or has clips' events (unity_animators.inc)
    navmeshes_reset(); // ...and asks a baked NavMesh (unity_navmeshes.inc)
    tilemaps_reset(); // ...and uses Tilemaps (unity_tilemaps.inc)
    disk_find(folder.s, UNITY_IDENTITIES_SUFFIX, read_identities, p);
    free(folder.s);
    if (p->tag_count) qsort(p->tags, (size_t)p->tag_count, sizeof *p->tags, compare_tags);
    // Each class's base, by its component's name: the lowering refuses a base it can't lower, so every base is a class
    // of the facts (one of another assembly's facts too, read before or after)
    for (int i = 0; i < p->component_count; i++) {
        map_component *c = &p->components[i];
        for (int k = 0; c->identity && c->base && !c->above && k < p->component_count; k++) {
            if (k != i && p->components[k].identity && strcmp(p->components[k].name, c->base) == 0) c->above = &p->components[k];
        }
    }
    if (p->layer_count) qsort(p->layers, (size_t)p->layer_count, sizeof *p->layers, compare_layers);
    keys_resolve(p);
    axes_resolve(p);
    find_scripts(p);
    find_data_scripts(p);
    index_component_guids(p);
}

static void free_component(map_component *c)
{
    free_fields_of(c->fields, c->field_count);
    free(c->name);
    for (int k = 0; k < c->require_count; k++) free(c->requires[k]);
    free(c->requires);
    for (int k = 0; k < c->interface_count; k++) free(c->interfaces[k]);
    free(c->interfaces);
    for (int k = 0; k < c->disabled_count; k++) free(c->disabled[k]);
    free(c->disabled);
    for (int k = 0; k < c->collision_count; k++) free(c->collisions[k]);
    free(c->collisions);
    free_fields_of(c->hides, c->hide_count);
    free(c->base);
    free(c->file);
    free(c->keeps);
    free(c->class_name);
    free(c->assembly);
    free(c->family);
}

static void free_components(project *p)
{
    for (int i = 0; i < p->component_count; i++) free_component(&p->components[i]);
    free(p->components);
    free(p->comp_buckets);
    for (int i = 0; i < p->data_count; i++) free_component(&p->data[i]);
    free(p->data);
    free(p->data_buckets);
    free(p->scan_guids.slots);
    for (int i = 0; i < p->row_count; i++) {
        free(p->rows[i].unity);
        free(p->rows[i].name);
    }
    free(p->rows);
    for (int i = 0; i < p->shape_count; i++) {
        free(p->shapes[i].form);
        free(p->shapes[i].type);
        free(p->shapes[i].enumeration);
        free(p->shapes[i].of);
        free(p->shapes[i].cs);
        free_fields_of(p->shapes[i].fields, p->shapes[i].field_count);
    }
    free(p->shapes);
    for (int i = 0; i < p->enum_count; i++) {
        free_members(&p->enums[i]);
        free(p->enums[i].name);
    }
    free(p->enums);
    free(p->scripts);
    for (int i = 0; i < p->tag_count; i++) {
        free(p->tags[i].tag);
        free(p->tags[i].name);
    }
    free(p->tags);
    for (int i = 0; i < p->layer_count; i++) {
        free(p->layers[i].layer);
        free(p->layers[i].name);
    }
    free(p->layers);
    free(p->matrix_2d_read);
    free(p->matrix_2d_set);
    keys_free(p);
    axes_free(p);
    action_limits_free(p);
}

static bool ends_with(const char *s, const char *end)
{
    const size_t n = strlen(s), m = strlen(end);
    return n >= m && strcmp(s + n - m, end) == 0;
}

static bool is_model(const asset *a);                                     // (unity_models.inc)
static bool is_model_path(const char *path);                              // (unity_models.inc)
static char *model_export(const project *p, const asset *a, size_t *size); // (unity_models.inc)

static void guid_table_insert(project *p, asset *a)
{
    if (!a->guid[0]) return;
    if (p->guid_bucket_count * 2 >= p->guid_bucket_capacity) {
        const int cap = p->guid_bucket_capacity ? p->guid_bucket_capacity * 2 : 256;
        asset **buckets = calloc((size_t)cap, sizeof *buckets);
        if (!buckets) abort();
        const uint32_t mask = (uint32_t)cap - 1u;
        for (int i = 0; i < p->guid_bucket_capacity; i++) {
            asset *old = p->guid_buckets[i];
            if (!old) continue;
            uint32_t at = guid_hash(old->guid) & mask;
            while (buckets[at]) at = (at + 1u) & mask;
            buckets[at] = old;
        }
        free(p->guid_buckets);
        p->guid_buckets = buckets;
        p->guid_bucket_capacity = cap;
    }
    const uint32_t mask = (uint32_t)p->guid_bucket_capacity - 1u;
    uint32_t at = guid_hash(a->guid) & mask;
    while (p->guid_buckets[at]) {
        // Keep the first asset with this GUID, matching linear scan
        if (strcmp(p->guid_buckets[at]->guid, a->guid) == 0) return;
        at = (at + 1u) & mask;
    }
    p->guid_buckets[at] = a;
    p->guid_bucket_count++;
}

static bool extension_is(const char *ext, const char *lower)
{
    while (*lower && tolower((unsigned char)*ext) == *lower) {
        ext++;
        lower++;
    }
    return !*lower && !*ext;
}

static meta_kind meta_kind_of(const project *p, const char *path)
{
    const char *ext = strrchr(path, '.');
    if (!ext) return META_OTHER;
    if (strcmp(ext, ".prefab") == 0 || strcmp(ext, ".unity") == 0) return META_BAKE;
    if (strcmp(ext, ".asset") == 0) return p->data_count ? META_BAKE : META_DATA;
    if (extension_is(ext, ".physicmaterial") || extension_is(ext, ".physicsmaterial") ||
        extension_is(ext, ".physicsmaterial2d")) return META_MATERIAL;
    if (extension_is(ext, ".controller") || extension_is(ext, ".overridecontroller") ||
        extension_is(ext, ".anim")) return META_ANIMATION;
    return is_model_path(path) ? META_MODEL : META_OTHER;
}

static void index_project_entry(void *user, const char *path, const int ext, const uint64_t stamp)
{
    (void)ext;
    (void)stamp;
    project *p = user;
    char *meta = dup(path);
    char *suffix = meta + strlen(meta) - 5;
    *suffix = '\0';
    asset_group *g = &p->groups[meta_kind_of(p, meta)];
    *suffix = '.';
    grow((void **)&g->paths, &g->capacity, g->pending, sizeof *g->paths);
    g->paths[g->pending++] = meta;
}

// Limit the number of concurrent opens, including on high-core-count machines. A worker
// owns every stride-th file. If it cannot start the caller covers that same set.
enum { MAX_READERS = 6 };
typedef struct file_lane {
    void *user;
    int first, stride;
} file_lane;

static void read_in_parallel(const int count, void (*read_lane)(void *), void *user)
{
    int readers = 1;
    if (count >= 128) {
        const char *limit = sys_env("PURR_JOBS");
        const long jobs = limit ? strtol(limit, NULL, 10) : sys_processors();
        while (readers < MAX_READERS && readers < jobs && count >= (readers + 1) * 64) readers++;
    }
    file_lane lanes[MAX_READERS];
    sys_thread *threads[MAX_READERS] = {0};
    for (int i = 0; i < readers; i++) {
        lanes[i] = (file_lane){user, i, readers};
        if (i) threads[i] = sys_thread_start(read_lane, &lanes[i]);
    }
    for (int i = 0; i < readers; i++) {
        if (threads[i]) sys_thread_join(threads[i]);
        else read_lane(&lanes[i]);
    }
}

static void read_metas(void *user)
{
    const file_lane *lane = user;
    asset_group *g = lane->user;
    for (int i = lane->first; i < g->pending; i += lane->stride) {
        read_meta_guid(g->paths[i], g->items[i].guid);
        const int done = atomic_fetch_add_explicit(&g->completed, 1, memory_order_relaxed) + 1;
        if (!lane->first && say_is_json()) say_progress("reading Unity metadata", NULL, done, g->pending, NULL);
    }
}

static void load_metas(project *p, const meta_kind kind)
{
    asset_group *g = &p->groups[kind];
    if (!g->pending && kind != META_BAKE) return;
    const int64_t start = p->profile ? sys_now_ms() : 0;
    p->indexed_metas += g->pending;
    say_progress("reading Unity metadata", NULL, 0, g->pending, NULL);
    // Leave room for the editor's untitled scene without moving published pointers.
    g->items = grab(sizeof *g->items * ((size_t)g->pending + (kind == META_BAKE)));
    read_in_parallel(g->pending, read_metas, g);
    // Compact and publish results in the original walk order.
    for (int i = 0; i < g->pending; i++) {
        char *path = g->paths[i];
        if (!g->items[i].guid[0]) {
            free(path);
            continue;
        }
        asset *a = &g->items[g->count];
        if (i != g->count) memcpy(a->guid, g->items[i].guid, sizeof a->guid);
        const size_t length = strlen(path) - 5;
        path[length] = '\0';
        a->path = path;
        a->local = dup(length > p->project_length ? path + p->project_length : path);
        g->count++;
        guid_table_insert(p, a);
    }
    if (p->profile) {
        static const char *const names[] = {"bake", "material", "animation", "model", "data", "other"};
        say_plain("purr time: Unity %s metadata (%d files) %lld ms", names[kind], g->pending,
                  (long long)(sys_now_ms() - start));
    }
    free(g->paths);
    g->paths = NULL;
    g->pending = 0;
}

// The path to read `a` from: the editor's unsaved copy where `p->has_unsaved` and `a` is a scene that has one, else `a->path`.
static char *unsaved_path_of(const project *p, const asset *a)
{
    if (!p || !p->has_unsaved || !ends_with(a->path, ".unity")) return NULL;
    const size_t path = strlen(a->path), local = strlen(a->local);
    if (path < local) return NULL;
    text copy = {0};
    put(&copy, a->path, path - local); // The project's folder
    puts_(&copy, UNITY_UNSAVED_FOLDER);
    puts_(&copy, a->local);
    return copy.s;
}

// An asset's text: the editor's unsaved copy of it where there's one (UNITY_UNSAVED_FOLDER), else the file.
static char *read_asset(const project *p, const asset *a, size_t *size)
{
    char *copy = unsaved_path_of(p, a);
    if (copy) {
        char *body = disk_read(copy, size);
        free(copy);
        if (body) return body;
    }
    return disk_read(a->path, size);
}

// The editor's untitled scene, as an asset of a GUID Unity never gives one: its copy, when there is one.
static const char untitled_guid[33] = "00000000000000000000000000000000";

static void add_untitled(project *p)
{
    if (!p->has_unsaved) return;
    text copy = {0};
    put(&copy, p->assets, p->project_length);
    puts_(&copy, UNITY_UNSAVED_FOLDER UNITY_UNTITLED_SCENE);
    if (!disk_exists(copy.s)) {
        free(copy.s);
        return;
    }
    asset_group *bake = &p->groups[META_BAKE];
    asset *a = &bake->items[bake->count++];
    memset(a, 0, sizeof *a);
    memcpy(a->guid, untitled_guid, sizeof a->guid);
    a->path = copy.s;
    a->local = dup(UNITY_UNTITLED_SCENE);
    guid_table_insert(p, a);
}

static bool untitled(const char *local)
{
    return strcmp(local, UNITY_UNTITLED_SCENE) == 0;
}

static asset *asset_lookup(const project *p, const char *guid)
{
    if (!p->guid_buckets || !guid || !guid[0]) return NULL;
    const uint32_t mask = (uint32_t)p->guid_bucket_capacity - 1u;
    for (uint32_t at = guid_hash(guid) & mask;; at = (at + 1u) & mask) {
        asset *a = p->guid_buckets[at];
        if (!a) return NULL;
        if (strcmp(a->guid, guid) == 0) return a;
    }
}

static asset *packaged_asset(project *p, const char *guid); // (unity_packaged.inc)

static asset *asset_of_kind(project *p, const char *guid, const meta_kind likely)
{
    if (!guid || !*guid) return NULL;
    asset *a = asset_lookup(p, guid);
    if (!a && p->groups[likely].pending) {
        load_metas(p, likely);
        a = asset_lookup(p, guid);
    }
    if (!a) a = packaged_asset(p, guid);
    // Unusual extensions and references used in diagnostics still resolve. Each group is read at most once.
    for (int k = META_MATERIAL; !a && k < META_KINDS; k++) {
        if (!p->groups[k].pending) continue;
        load_metas(p, (meta_kind)k);
        a = asset_lookup(p, guid);
    }
    return a;
}

static asset *asset_of(project *p, const char *guid)
{
    return asset_of_kind(p, guid, META_MODEL);
}

// Only idle files occupy the cache. Counting an open scene against the budget would
// make a large level evict and reparse its source prefab for every instance.
enum { YAML_CACHE_BUDGET = 32 * 1024 * 1024 };

static void yaml_uncache(project *p, asset *a)
{
    if (a->older) a->older->newer = a->newer;
    else p->oldest = a->newer;
    if (a->newer) a->newer->older = a->older;
    else p->newest = a->older;
    a->older = a->newer = NULL;
    p->yaml_cache_bytes -= a->yaml.approx_bytes;
}

static bool ahead_yaml(const project *p, asset *a); // unity_ahead.inc

static const yaml_file *yaml_acquire_with_body(project *p, asset *a, char *prefetched)
{
    if (a->yaml_loaded) {
        free(prefetched);
        if (a->yaml_pins++ == 0) yaml_uncache(p, a);
        return &a->yaml;
    }
    if (a->yaml_bad) {
        free(prefetched);
        return NULL;
    }
    if (ahead_yaml(p, a)) {
        free(prefetched);
        a->yaml_loaded = true;
        a->yaml_pins = 1;
        return &a->yaml;
    }
    size_t size = 0;
    // A model's objects are read from the editor's export of them, as a prefab's text
    const bool model = is_model(a);
    char *body = prefetched ? prefetched : model ? model_export(p, a, &size) : read_asset(p, a, &size);
    const bool ok = body && yaml_read(body, &a->yaml);
    if (!ok) {
        a->yaml_bad = true;
        if (!body) return NULL; // A missing model export is requested by model_expanded.
        p->failed = true;
        if (model) {
            say_error_at(a->local, 0, 0,
                         "can't read the editor's export of this model (Library/Purr/models/%s.prefab). Build "
                         "from the editor to export it again", a->guid);
        } else if (meta_kind_of(p, a->path) == META_OTHER) {
            say_error_at(a->local, 0, 0, "can't read this format as Unity YAML. If this is an imported model, unpack "
                         "its instance in Unity (Prefab > Unpack) and save the scene or prefab");
        } else if (memchr(body, '\0', size)) {
            say_error_at(a->local, 0, 0, "this asset appears to be binary. Use Force Text serialization in Unity "
                         "and reserialize this asset");
        } else {
            say_error_at(a->local, 0, 0, "expected Unity YAML. Restore this asset or save it again in Unity");
        }
        free(body);
        return NULL;
    }
    free(body);
    a->yaml_loaded = true;
    a->yaml_pins = 1;
    return &a->yaml;
}

static void yaml_release(project *p, asset *a, const bool evict_now)
{
    if (--a->yaml_pins) return;
    if (evict_now) {
        yaml_free(&a->yaml);
        a->yaml_loaded = false;
        return;
    }
    a->older = p->newest;
    if (a->older) a->older->newer = a;
    else p->oldest = a;
    p->newest = a;
    p->yaml_cache_bytes += a->yaml.approx_bytes;
    // Leave the newest entry valid for yaml_of's caller, even for one oversized file.
    while (p->yaml_cache_bytes > YAML_CACHE_BUDGET && p->oldest != a) {
        asset *old = p->oldest;
        yaml_uncache(p, old);
        yaml_free(&old->yaml);
        old->yaml_loaded = false;
    }
}

// For an immediate read of a material or model, valid until the next cache operation.
static const yaml_file *yaml_of(project *p, asset *a)
{
    const yaml_file *f = yaml_acquire_with_body(p, a, NULL);
    if (f) yaml_release(p, a, false);
    return f;
}

// Single-pass text scanner for Unity YAML prefabs and scenes: finds PurrEntity, simulated scripts, Unity/Purr physics,
// PurrAnimator, PurrMeshCollider, PurrChunkViewer, and deduplicated m_SourcePrefab GUIDs in one linear scan.
enum {
    SCAN_PURR_ENTITY = 1u << 0,
    SCAN_SCRIPT = 1u << 1,
    SCAN_PHYSICS_3D = 1u << 2,
    SCAN_PHYSICS_2D = 1u << 3,
    SCAN_ANIMATOR = 1u << 4,
    SCAN_MESH_COLLIDER = 1u << 5,
    SCAN_CHUNK_VIEWER = 1u << 6,
    SCAN_NAVMESH = 1u << 7, // A PurrNavMeshAgent, and where the game's code asks a baked NavMesh, one, a NavMeshObstacle or a link (unity_navmeshes.inc)
    SCAN_TILEMAP = 1u << 8, // ...and where it uses Tilemaps, one of them or a Grid (unity_tilemaps.inc)
    SCAN_PACKAGED = 1u << 9, // A package's prefab, of an instance or in a field (unity_physics.inc, scan_project)
};

#define SCAN_RELEVANT_MASK (SCAN_PURR_ENTITY | SCAN_SCRIPT | SCAN_PHYSICS_3D | SCAN_PHYSICS_2D \
                            | SCAN_ANIMATOR | SCAN_MESH_COLLIDER | SCAN_CHUNK_VIEWER | SCAN_NAVMESH | SCAN_TILEMAP)

static bool physics_2d(const char *type);

static uint32_t scan_guid_lookup(const scan_guid_table *t, const char guid[33])
{
    if (!t || !t->slots) return 0;
    const uint32_t mask = (uint32_t)t->capacity - 1u;
    for (uint32_t at = guid_hash(guid) & mask;; at = (at + 1u) & mask) {
        if (!t->slots[at].guid[0]) return 0;
        if (memcmp(t->slots[at].guid, guid, 32) == 0) return t->slots[at].flags;
    }
}

static bool is_3d_physics_header(const char *line, size_t len); // unity_physics.inc

typedef struct source_list {
    char (*guids)[33];
    int count, capacity;
    int *buckets;
    int bucket_cap;
} source_list;

static void source_list_add(source_list *s, const char guid[33])
{
    if (!guid[0]) return;
    if (!s->buckets) {
        for (int i = 0; i < s->count; i++) if (!strcmp(s->guids[i], guid)) return;
    }
    if (s->count >= 16 && s->count * 2 >= s->bucket_cap) {
        s->bucket_cap = s->bucket_cap ? 2 * s->bucket_cap : 64;
        free(s->buckets);
        s->buckets = grab((size_t)s->bucket_cap * sizeof *s->buckets);
        const uint32_t mask = (uint32_t)s->bucket_cap - 1;
        for (int i = 0; i < s->count; i++) {
            uint32_t at = guid_hash(s->guids[i]) & mask;
            while (s->buckets[at]) at = (at + 1) & mask;
            s->buckets[at] = i + 1;
        }
    }
    if (s->buckets) {
        const uint32_t mask = (uint32_t)s->bucket_cap - 1;
        uint32_t at = guid_hash(guid) & mask;
        while (s->buckets[at]) {
            if (!strcmp(s->guids[s->buckets[at] - 1], guid)) return;
            at = (at + 1) & mask;
        }
        s->buckets[at] = s->count + 1;
    }
    grow((void **)&s->guids, &s->capacity, s->count, sizeof *s->guids);
    memcpy(s->guids[s->count++], guid, 33);
}

// Single-pass scan of `body` (`size` bytes). If `stop_any` is true, stops as soon as any bit in `want_mask` is set;
// otherwise stops once all bits in `want_mask` are set. When `sources` is non-NULL, collects deduplicated
// `m_SourcePrefab` GUIDs (only needed when no `want_mask` hit ends the scan early), or with SCAN_PACKAGED wanted those
// of the packages' prefabs.
static uint32_t scan_unity_text(const char *body, const size_t size, const scan_guid_table *guids,
                                const uint32_t want_mask, const bool stop_any, source_list *sources)
{
    uint32_t flags = 0;
    const char *const end = body + size;
    const bool want_phys = (want_mask & (SCAN_PHYSICS_3D | SCAN_PHYSICS_2D)) != 0;
    const bool want_guids = guids != NULL || sources != NULL;

    const char *line = body;
    while (line < end) {
        const char *nl = memchr(line, '\n', (size_t)(end - line));
        const char *line_end = nl ? nl : end;
        size_t len = (size_t)(line_end - line);
        const bool had_cr = len > 0 && line[len - 1] == '\r';
        if (had_cr) len--;

        // Column-0 Unity document header: "<TypeName>:" followed by '\n' or '\r' (after a prior '\n')
        if (want_phys && line > body && len >= 2 && (unsigned char)(line[0] - 'A') < 26u && line[len - 1] == ':' && (nl || had_cr)) {
            const size_t key_len = len - 1;
            if ((want_mask & SCAN_PHYSICS_3D) && !(flags & SCAN_PHYSICS_3D) && is_3d_physics_header(line, key_len)) {
                flags |= SCAN_PHYSICS_3D;
                if (stop_any || (flags & want_mask) == want_mask) return flags;
            } else if ((want_mask & SCAN_PHYSICS_2D) && !(flags & SCAN_PHYSICS_2D) && key_len > 2 && key_len < 64
                       && line[key_len - 2] == '2' && line[key_len - 1] == 'D' && memchr(line, ' ', key_len) == NULL) {
                char key[64];
                memcpy(key, line, key_len);
                key[key_len] = '\0';
                if (physics_2d(key)) {
                    flags |= SCAN_PHYSICS_2D;
                    if (stop_any || (flags & want_mask) == want_mask) return flags;
                }
            }
        }

        // A NavMesh baked in the editor, a scene's own or a NavMeshSurface's: "  m_NavMeshData: {fileID: 23800000, guid: ..."
        if ((want_mask & SCAN_NAVMESH) && navmeshes_asked && len > 38 && memcmp(line, "  m_NavMeshData: {fileID: ", 26) == 0 && line[26] != '0') {
            flags |= SCAN_NAVMESH;
            if (stop_any || (flags & want_mask) == want_mask) return flags;
        }
        if ((want_mask & SCAN_NAVMESH) && ((obstacles_asked && len == 16 && memcmp(line, "NavMeshObstacle:", 16) == 0)
                                           || (links_asked && len == 12 && memcmp(line, "OffMeshLink:", 12) == 0))) {
            flags |= SCAN_NAVMESH;
            if (stop_any || (flags & want_mask) == want_mask) return flags;
        }

        if ((want_mask & SCAN_TILEMAP) && tilemaps_asked && ((len == 8 && memcmp(line, "Tilemap:", 8) == 0) || (len == 5 && memcmp(line, "Grid:", 5) == 0))) {
            flags |= SCAN_TILEMAP;
            if (stop_any || (flags & want_mask) == want_mask) return flags;
        }

        // GUID references ("guid: <32hex>") and optional m_SourcePrefab extraction
        if (want_guids && len >= 38) {
            const char *cur = line;
            const char *const scan_end = line + len;
            while (scan_end - cur >= 6) {
                const char *g = memchr(cur, 'g', (size_t)(scan_end - cur));
                if (!g || scan_end - g < 6) break;
                if (memcmp(g, "guid: ", 6) == 0) {
                    const char *hex = g + 6;
                    if (guids && scan_end - hex >= 32) {
                        bool is_hex = true;
                        for (int k = 0; k < 32; k++) {
                            const char c = hex[k];
                            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
                                is_hex = false;
                                break;
                            }
                        }
                        if (is_hex) {
                            char guid[33];
                            memcpy(guid, hex, 32);
                            guid[32] = '\0';
                            const uint32_t hit = scan_guid_lookup(guids, guid) & want_mask;
                            if (hit) {
                                flags |= hit;
                                if (hit & SCAN_PACKAGED) source_list_add(sources, guid);
                                if (stop_any || (flags & want_mask) == want_mask) return flags;
                            }
                        }
                    }
                    if (sources && !(want_mask & SCAN_PACKAGED)) {
                        // Match `m_SourcePrefab: { ... guid: <id> ... }` on the line (no `}` between `{` and `guid: `)
                        const char *back = g;
                        while (back > line && back[-1] != '{' && back[-1] != '}') back--;
                        if (back > line && back[-1] == '{') {
                            const char *open = back - 1;
                            if (open >= line + 16 && memcmp(open - 16, "m_SourcePrefab: ", 16) == 0) {
                                char guid[33] = {0};
                                int k = 0;
                                while (k < 32 && hex + k < scan_end && hex[k] != ',' && hex[k] != '}') {
                                    guid[k] = hex[k];
                                    k++;
                                }
                                source_list_add(sources, guid);
                            }
                        }
                    }
                    cur = g + 6;
                } else {
                    cur = g + 1;
                }
            }
        }
        line = nl ? nl + 1 : end;
    }
    return flags;
}

// Fast file scan: skips binary files (!%YAML) after reading a small stack buffer, avoids malloc for small files
// (<= 8 KB), and optionally returns the loaded buffer via `keep_body` when a match is found. On any thread: its caller
// has the file noted.
static uint32_t scan_unity_file(const char *path, const scan_guid_table *guids, const uint32_t want_mask,
                                const bool stop_any, source_list *sources, char **keep_body)
{
    if (keep_body) *keep_body = NULL;
    FILE *f = disk_open_noted(path);
    if (!f) return 0;
    char head[8192];
    const size_t got = fread(head, 1, sizeof head - 1, f);
    if (got < 5 || memcmp(head, "%YAML", 5) != 0) {
        fclose(f);
        return 0; // Binary or non-Unity file
    }
    head[got] = '\0';
    // Only a script's fields name one of the packages' prefabs and nothing else, and a mesh or a lightmap can be huge
    if (want_mask == SCAN_PACKAGED && !strstr(head, "\nMonoBehaviour:")) {
        fclose(f);
        return 0;
    }
    if (got < sizeof head - 1) {
        // Entire file fits in stack buffer: zero heap allocations unless caller wants to keep it
        fclose(f);
        const uint32_t flags = scan_unity_text(head, got, guids, want_mask, stop_any, sources);
        if (keep_body && (flags & want_mask)) {
            char *copy = grab(got + 1);
            memcpy(copy, head, got + 1);
            *keep_body = copy;
        }
        return flags;
    }
    // Package discovery needs only flags. Bound memory per worker even for a huge scene.
    // Carry a complete possible match across reads (38 bytes for a GUID, at most 64
    // for a physics header plus its preceding newline and line ending). Flags are idempotent, and so are the packages'
    // prefabs, which are a GUID each.
    if (!keep_body && (!sources || (want_mask & SCAN_PACKAGED))) {
        enum { OVERLAP = 80 };
        uint32_t flags = 0;
        size_t used = got;
        for (;;) {
            const bool last = used < sizeof head - 1;
            const size_t size = used - (!last && head[used - 1] == '\r');
            flags |= scan_unity_text(head, size, guids, want_mask, stop_any, sources);
            if (last || (stop_any && flags) || (flags & want_mask) == want_mask) break;
            memmove(head, head + used - OVERLAP, OVERLAP);
            used = OVERLAP + fread(head + OVERLAP, 1, sizeof head - 1 - OVERLAP, f);
        }
        fclose(f);
        return flags;
    }
    // Unity can replace or truncate a file while we read it.
    const long total = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
    if (total < (long)got || fseek(f, (long)got, SEEK_SET) != 0) {
        fclose(f);
        return 0;
    }
    const size_t full = (size_t)total;
    char *body = malloc(full + 1);
    if (!body) abort();
    memcpy(body, head, got);
    const size_t rest = fread(body + got, 1, full - got, f);
    fclose(f);
    const size_t n = got + rest;
    body[n] = '\0';
    const uint32_t flags = scan_unity_text(body, n, guids, want_mask, stop_any, sources);
    if (keep_body && (flags & want_mask)) *keep_body = body;
    else free(body);
    return flags;
}

#include "unity_ahead.inc"

static uint32_t scan_asset_file(project *p, asset *a, const uint32_t want_mask, const bool stop_any,
                                source_list *sources, char **keep_body)
{
    uint32_t ahead_flags = 0;
    if (want_mask == SCAN_RELEVANT_MASK && stop_any && sources && ahead_scan(p, a, &ahead_flags, sources)) {
        // Parsed too, it's the newest of the YAML kept, for the bake to take next
        if (!a->yaml_loaded && ahead_yaml(p, a)) {
            a->yaml_loaded = true;
            a->yaml_pins = 1;
            yaml_release(p, a, false);
        }
        return ahead_flags;
    }
    char *copy = unsaved_path_of(p, a);
    if (copy && disk_exists(copy)) {
        disk_note(copy);
        const uint32_t flags = scan_unity_file(copy, &p->scan_guids, want_mask, stop_any, sources, keep_body);
        free(copy);
        return flags;
    }
    free(copy);
    disk_note(a->path);
    return scan_unity_file(a->path, &p->scan_guids, want_mask, stop_any, sources, keep_body);
}

// A scene needs a bake for physics too. An effect is only disqualified by simulated
// code or a PurrEntity. Traverse both kinds of query the same way, memoizing separately.
// The stack retains just outstanding references, never the source files themselves.
static bool asset_contains(project *p, asset *start, const bool simulation, char **keep_body)
{
    typedef struct frame {
        int *state;
        char (*sources)[33];
        int count, next;
    } frame;
    const uint32_t mask = simulation ? SCAN_PURR_ENTITY | SCAN_SCRIPT : SCAN_RELEVANT_MASK;
    frame *stack = NULL;
    int depth = 0, capacity = 0;
    asset *a = start;
    bool found = false;
    for (;;) {
        if (a) {
            int *state = simulation ? &a->simulation : &a->relevant;
            if (*state == 1) {
                found = true;
                break;
            }
            if (!*state) {
                *state = -1;
                if ((!simulation || a->relevant != -1) && (ends_with(a->path, ".prefab") || ends_with(a->path, ".unity"))) {
                    source_list list = {0};
                    found = scan_asset_file(p, a, mask, true, &list, depth ? NULL : keep_body) != 0;
                    free(list.buckets);
                    if (found || !list.count) free(list.guids);
                    if (found) {
                        *state = 1;
                        break;
                    }
                    if (list.count) {
                        *state = 2; // Visiting. Ignore cycles.
                        grow((void **)&stack, &capacity, depth, sizeof *stack);
                        stack[depth++] = (frame){state, list.guids, list.count, 0};
                    }
                }
            }
        }
        while (depth && stack[depth - 1].next == stack[depth - 1].count) {
            frame *done = &stack[--depth];
            *done->state = -1;
            free(done->sources);
        }
        if (!depth) break;
        frame *next = &stack[depth - 1];
        // Only prefabs and scenes can contribute here: the project's, which are indexed, and its packages'.
        const char *source = next->sources[next->next++];
        a = asset_lookup(p, source);
        if (!a) a = packaged_asset(p, source);
    }
    for (int i = 0; i < depth; i++) {
        *stack[i].state = 1;
        free(stack[i].sources);
    }
    free(stack);
    return found;
}

static bool relevant(project *p, asset *a)
{
    return asset_contains(p, a, false, NULL);
}

// ---------------------------------------------------------------------------
// GameObjects as Unity expands them

// Who an object is, at one level of prefab nesting: the asset it's in, and its ID there.
typedef struct ident {
    char guid[33];
    int64_t file_id;
    int what; // 0 its GameObject, 1 its Transform, 2 its PurrEntity, 3 one of its Purr components (`component`), 4 its
              // Animator or Animation of Unity's, which a reference to it doesn't find (unity_animated.inc)
    const map_component *component;
} ident;

typedef struct node node;

typedef struct reference {
    node *target;   // The object referenced, a GameObject of the expansion
    const map_component *part; // ...and which of its components, where the reference is one's
    char guid[33];  // Another asset's GUID, where Unity wrote it as an object of one: with no target, an asset
    int64_t file_id; // ...and the object's ID in that asset
    bool object;    // Something was referenced at all
    const asset *from; // The file that says so: a prefab's own, or one that changes an instance's
    node *on; // Of a field in the class's `hides`, with no target: the object of the component named, whatever its kind
} reference;

// A serialized field's value at a property path ("speed", "position.x", "marks.Array.data[2]"), as Unity's YAML and
// a prefab instance's changes name them; an entity's is "@k", the component's kth reference.
typedef struct flat {
    char *path;
    char *value;
} flat;

// A component a GameObject's PurrEntity lists: its type and its values, a Purr literal.
typedef struct authored {
    char *type;
    char *values;
} authored;

// A Purr component of a GameObject's own (dev.purrnet.cheetah.generated's): what Unity serialized of it, by property path, and the
// objects it references.
typedef struct owned {
    const map_component *component;
    flat *flats;
    int flat_count, flat_capacity;
    reference *refs;
    int ref_count, ref_capacity;
    bool removed; // An instance's m_RemovedComponents took it away
    // Where each path is in `flats`, by its hash (open addressing, -1 for none), once there are many: a mesh's or a
    // terrain's lists are tens of thousands of paths, each read once
    int *index;
    int index_capacity;
    // A simulated class's: what's wrong with it on its object, said once the object's path is known (check_identities)
    bool twice;              // The object has a second of the class, read over this one
    const map_component *as; // A class's above another's (Unit of a Harvester): the class whose script it was read
                             // from, first; NULL where it is the object's own script
    const map_component *again; // ...and the one read over it, where `twice`: NULL for the class's own script
    const map_field *unread; // A field Unity has a value of that the converter can't read (the first such), or NULL
    uint64_t said;           // Which of its faults (identity_faults) the prefab it came from has, and says itself
    bool off;                // A simulated class's script saved disabled (unity_active.inc)
} owned;

typedef struct clip_put clip_put; // unity_clip_match.inc

struct node {
    char *name;
    double pos[3], rot[4], scale[3];
    bool active;
    bool gone; // A prefab's instance took it away (m_RemovedGameObjects), with what's under it: in no match
    bool ordered; // Already taken in the current file's SceneRoots order
    const map_tag *tag; // Its tag, where the game's simulated C# names that tag (tag_named); NULL for any other
    int layer; // Its layer (m_Layer), 0 to 31: its colliders' filter (unity_layer_filter), what code reads of it
    int same_name_before; // Unity's #k in a path, among all GameObjects, even those with no entity
    bool purr; // Has PurrEntity; an object with a simulated class is an entity without one (emitted_entity)
    bool referenced; // A simulated field, or a listener the simulation calls, is set to it (unity_referenced.inc)
    bool found; // Off, or under one that is, and the code's searches find it all the same (unity_referenced.inc)
    bool rect; // Its Transform is a RectTransform, which its canvas's layout places
    bool placed; // ...one of those that are set to it asks its place (unity_referenced.inc, referenced_unplaced)
    const node *posed_by; // The object of the PurrAnimator it's a bone of, or NULL (unity_posed.inc)
    int posed_bone;       // ...which bone
    bool carries_posed;   // ...and an entity that is no bone is on it: it's an entity too
    bool plain;         // An entity for what code asks of a plain GameObject alone (unity_plain.inc)
    bool plain_named;   // ...which code can name
    bool plain_besides; // ...and it would be one without that
    signed char plain_stays; // ...which it can't be, 1, or can, -1: 0 until it's asked
    bool unitys_agent; // Has a NavMeshAgent, Unity's own
    bool blocked; // Its agent and its carving obstacle are both on in the prefab it came from, which says so itself (obstacle_blocks)
    bool leads; // ...or to an object under it, both off where nothing turns objects off: in the match, off (in_match)
    authored *components;
    int component_count, component_capacity;
    owned *owned; // In the order they were first read, which never changes as a pending reference has its index
    int owned_count, owned_capacity;
    reference *refs;
    int ref_count, ref_capacity;
    node **children;
    int child_count, child_capacity;
    node *parent;
    ident *ids;
    int id_count, id_capacity;
    int64_t instance; // The prefab instance it came from, in the file being expanded; 0 for that file's own
    char *emitted;    // Its entity's name, once it has one
    clip_put *puts;   // What a PurrAnimator's clips set of it in the match (unity_clip_match.inc)
    int put_count, put_capacity;
    const node *put_by;  // ...whose
    bool *plays;         // Of a PurrAnimator's object: which of its clips' curves those are
    bool clip_turns;     // A clip turns it on and off,
    bool clip_switches;  // ...or its colliders, or makes one a trigger,
    bool clip_sizes;     // ...or sizes one,
    bool clip_offsets;   // ...or sets a 2D one's Offset
    node *copy;       // Itself in the copy being made of its tree (unity_sources.inc)
};
static bool clip_keeps_off(const node *n), clip_shapes_off(const node *n), clip_turns_shapes(const node *n); // unity_clip_match.inc

// Whether an object is on as it's saved, or a clip turns it on
static bool turned_on(const node *n) { return n->active || n->clip_turns; }

// ...which of them the asset being written has (unity_referenced.inc, unity_active.inc): whether it has one that is off
// where nothing turns objects off, and the root of the prefab being written, which is made on however it was saved
static bool held_any;
static const node *held_root;

static node *new_node(void)
{
    node *n = grab(sizeof *n);
    n->name = dup("GameObject");
    n->rot[3] = 1;
    n->scale[0] = n->scale[1] = n->scale[2] = 1;
    n->active = true;
    return n;
}

static void add_id(node *n, const char *guid, const int64_t file_id, const int what, const map_component *component)
{
    grow((void **)&n->ids, &n->id_capacity, n->id_count, sizeof *n->ids);
    ident *i = &n->ids[n->id_count++];
    size_t length = strlen(guid);
    if (length > sizeof i->guid - 1) length = sizeof i->guid - 1;
    memcpy(i->guid, guid, length);
    i->guid[length] = '\0';
    i->file_id = file_id;
    i->what = what;
    i->component = component;
}

static void add_child(node *parent, node *child)
{
    if (child->parent || child == parent) return;
    grow((void **)&parent->children, &parent->child_capacity, parent->child_count, sizeof *parent->children);
    parent->children[parent->child_count++] = child;
    child->parent = parent;
}

static void free_node(node *n)
{
    if (!n) return;
    for (int i = 0; i < n->child_count; i++) free_node(n->children[i]);
    for (int i = 0; i < n->component_count; i++) {
        free(n->components[i].type);
        free(n->components[i].values);
    }
    free(n->components);
    for (int i = 0; i < n->owned_count; i++) {
        owned *o = &n->owned[i];
        for (int k = 0; k < o->flat_count; k++) {
            free(o->flats[k].path);
            free(o->flats[k].value);
        }
        free(o->flats);
        free(o->index);
        free(o->refs);
    }
    free(n->owned);
    free(n->refs);
    free(n->children);
    free(n->ids);
    free(n->name);
    free(n->emitted);
    free(n->puts);
    free(n->plays);
    free(n);
}

// O(1) lookup index for (guid, file_id, what[, instance]) over expanded nodes.
typedef struct id_entry {
    node *n;
    int id_idx;
    uint32_t hash; // Its key's: another key's entry is passed, and the table grows, without its node being read
} id_entry;

typedef struct id_map {
    id_entry *slots;
    unsigned count, mask;
} id_map;

typedef struct id_table {
    id_map any, scoped;
} id_table;

static uint32_t id_key_hash(const char *guid, const int64_t file_id, const int what, const int64_t instance)
{
    uint64_t x = (uint64_t)file_id ^ ((uint64_t)instance * 0x9E3779B97F4A7C15ull) ^ (uint64_t)(unsigned)what * 0x517cc1b727220a95ull;
    x ^= (uint64_t)guid_hash(guid) * 0xBF58476D1CE4E5B9ull;
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdull;
    x ^= x >> 33;
    return (uint32_t)x;
}

static void id_table_free(id_table *t)
{
    free(t->any.slots);
    free(t->scoped.slots);
    *t = (id_table){0};
}

static id_entry *id_slot(const id_map *map, const uint32_t hash, const char *guid, const int64_t file_id, const int what, const int64_t instance)
{
    unsigned at = hash & map->mask;
    for (; map->slots[at].n; at = (at + 1) & map->mask) {
        const id_entry *e = &map->slots[at];
        if (e->hash != hash) continue;
        const ident *id = &e->n->ids[e->id_idx];
        if (id->file_id == file_id && id->what == what && (!instance || e->n->instance == instance)
            && !strcmp(id->guid, guid)) break;
    }
    return &map->slots[at];
}

// Keep the first match in traversal order. Use the index because adding an alias
// to an instanced object may move the object's array of identifiers.
static void id_map_insert(id_map *map, node *n, const int id_idx, const bool scoped)
{
    if (map->count * 2 >= map->mask) {
        const id_map old = *map;
        map->mask = old.mask ? old.mask * 2 + 1 : 15;
        map->slots = grab((map->mask + 1) * sizeof *map->slots);
        for (unsigned i = 0; old.slots && i <= old.mask; i++) {
            if (!old.slots[i].n) continue;
            unsigned at = old.slots[i].hash & map->mask; // Every key in it is another's
            while (map->slots[at].n) at = (at + 1) & map->mask;
            map->slots[at] = old.slots[i];
        }
        free(old.slots);
    }
    const ident *id = &n->ids[id_idx];
    const int64_t instance = scoped ? n->instance : 0;
    const uint32_t hash = id_key_hash(id->guid, id->file_id, id->what, instance);
    id_entry *slot = id_slot(map, hash, id->guid, id->file_id, id->what, instance);
    if (!slot->n) {
        *slot = (id_entry){n, id_idx, hash};
        map->count++;
    }
}

static void id_table_insert(id_table *t, node *n, const int id_idx)
{
    id_map_insert(&t->any, n, id_idx, false);
    if (n->instance) id_map_insert(&t->scoped, n, id_idx, true);
}

static void id_table_add_tree(id_table *t, node *n)
{
    for (int i = 0; i < n->id_count; i++) id_table_insert(t, n, i);
    for (int i = 0; i < n->child_count; i++) id_table_add_tree(t, n->children[i]);
}

static const ident *id_table_find_id(const id_table *t, const char *guid, const int64_t file_id, const int what,
                                     const int64_t instance, node **owner)
{
    const id_map *map = instance ? &t->scoped : &t->any;
    if (!map->slots) return NULL;
    const id_entry *e = id_slot(map, id_key_hash(guid, file_id, what, instance), guid, file_id, what, instance);
    if (!e->n) return NULL;
    if (owner) *owner = e->n;
    return &e->n->ids[e->id_idx];
}

static node *id_table_find(const id_table *t, const char *guid, const int64_t file_id, const int what, const int64_t instance)
{
    node *owner = NULL;
    return id_table_find_id(t, guid, file_id, what, instance, &owner) ? owner : NULL;
}

static node *id_table_find_any(const id_table *t, const char *guid, const int64_t file_id, const int64_t instance, int *what)
{
    for (int w = 0; w < 4; w++) {
        node *n = id_table_find(t, guid, file_id, w, instance);
        if (n) {
            if (what) *what = w;
            return n;
        }
    }
    return NULL;
}

static void set_instance(node *n, const int64_t instance)
{
    n->instance = instance;
    for (int i = 0; i < n->child_count; i++) set_instance(n->children[i], instance);
}

static void add_instance_ids(node *n, const char *source, const char *file, const int64_t instance)
{
    const int count = n->id_count;
    for (int i = 0; i < count; i++) {
        if (strcmp(n->ids[i].guid, source) != 0) continue;
        const int64_t id = (int64_t)(((uint64_t)instance ^ (uint64_t)n->ids[i].file_id) & 0x7FFFFFFFFFFFFFFFull);
        add_id(n, file, id, n->ids[i].what, n->ids[i].component);
    }
    for (int i = 0; i < n->child_count; i++) add_instance_ids(n->children[i], source, file, instance);
}

// The fields of a Purr component value, "a = 1, b = float3(1, 2, 3)": each as its name and its whole text.
typedef struct value_field {
    char *name;
    char *text;
} value_field;

static int split_fields(const char *values, value_field **out)
{
    int count = 0, capacity = 0;
    *out = NULL;
    const char *start = values;
    int depth = 0;
    char quote = 0;
    for (const char *c = values;; c++) {
        if (quote) {
            if (*c == '\\' && c[1]) c++;
            else if (*c == quote) quote = 0;
            if (*c) continue;
        }
        if (*c == '"' || *c == '\'') quote = *c;
        else if (*c == '(' || *c == '[' || *c == '{') depth++;
        else if (*c == ')' || *c == ']' || *c == '}') depth--;
        if (*c == '\0' || (*c == ',' && depth == 0) || (*c == ';' && depth == 0)) {
            const char *a = start, *b = c;
            while (a < b && (*a == ' ' || *a == '\n' || *a == '\t')) a++;
            while (b > a && (b[-1] == ' ' || b[-1] == '\n' || b[-1] == '\t')) b--;
            if (b > a) {
                grow((void **)out, &capacity, count, sizeof **out);
                value_field *f = &(*out)[count++];
                f->text = grab((size_t)(b - a) + 1);
                memcpy(f->text, a, (size_t)(b - a));
                const char *eq = strchr(f->text, '=');
                size_t name_length = eq ? (size_t)(eq - f->text) : strlen(f->text);
                while (name_length && f->text[name_length - 1] == ' ') name_length--;
                f->name = grab(name_length + 1);
                memcpy(f->name, f->text, name_length);
            }
            if (*c == '\0') break;
            start = c + 1;
        }
    }
    return count;
}

static void free_fields(value_field *fields, const int count)
{
    for (int i = 0; i < count; i++) {
        free(fields[i].name);
        free(fields[i].text);
    }
    free(fields);
}

static char *merge_values(const char *base, const char *patch)
{
    value_field *a, *b;
    const int na = split_fields(base, &a), nb = split_fields(patch, &b);
    text out = {0};
    puts_(&out, "");
    for (int i = 0; i < na; i++) {
        const char *chosen = a[i].text;
        for (int k = 0; k < nb; k++) {
            if (strcmp(a[i].name, b[k].name) == 0) chosen = b[k].text;
        }
        if (out.n) puts_(&out, ", ");
        puts_(&out, chosen);
    }
    for (int k = 0; k < nb; k++) {
        bool there = false;
        for (int i = 0; i < na; i++) there |= strcmp(a[i].name, b[k].name) == 0;
        if (there) continue;
        if (out.n) puts_(&out, ", ");
        puts_(&out, b[k].text);
    }
    free_fields(a, na);
    free_fields(b, nb);
    return out.s;
}

static void set_component(node *n, const int at, const char *type, const char *values, const bool patch)
{
    if (at < 0 || at > 10000) return;
    while (n->component_count <= at) {
        grow((void **)&n->components, &n->component_capacity, n->component_count, sizeof *n->components);
        n->components[n->component_count++] = (authored){dup(""), dup("")};
    }
    authored *c = &n->components[at];
    if (type) {
        free(c->type);
        c->type = dup(type);
    }
    if (values) {
        char *merged = patch ? merge_values(c->values, values) : dup(values);
        free(c->values);
        c->values = merged;
    }
}

static void resize_components(node *n, const int count)
{
    if (count < 0 || count > 10000) return;
    while (n->component_count > count) {
        authored *c = &n->components[--n->component_count];
        free(c->type);
        free(c->values);
    }
    if (count > n->component_count) set_component(n, count - 1, NULL, NULL, false);
}

// The slot of the GameObject's own Purr component `c`, made where it has none.
static int owned_slot(node *n, const map_component *c)
{
    for (int i = 0; i < n->owned_count; i++) {
        if (n->owned[i].component == c) return i;
    }
    grow((void **)&n->owned, &n->owned_capacity, n->owned_count, sizeof *n->owned);
    n->owned[n->owned_count] = (owned){.component = c};
    return n->owned_count++;
}

enum { FLATS_INDEXED = 32 }; // Fewer paths are looked for one by one

static uint32_t path_hash(const char *s)
{
    uint32_t h = 2166136261u;
    for (; *s; s++) h = (h ^ (uint8_t)*s) * 16777619u;
    return h;
}

// Where `path` is in a's flats, -1 for nowhere
static int flat_slot(const owned *a, const char *path)
{
    if (!a->index) {
        for (int i = 0; i < a->flat_count; i++) {
            if (strcmp(a->flats[i].path, path) == 0) return i;
        }
        return -1;
    }
    const uint32_t mask = (uint32_t)a->index_capacity - 1u;
    for (uint32_t at = path_hash(path) & mask;; at = (at + 1u) & mask) {
        const int i = a->index[at];
        if (i < 0) return -1;
        if (strcmp(a->flats[i].path, path) == 0) return i;
    }
}

static void index_flat(owned *a, const int i)
{
    const uint32_t mask = (uint32_t)a->index_capacity - 1u;
    uint32_t at = path_hash(a->flats[i].path) & mask;
    while (a->index[at] >= 0) at = (at + 1u) & mask;
    a->index[at] = i;
}

// The index made again, a power of two at least four times the paths, so it's at most half full until they double
static void reindex_flats(owned *a)
{
    int capacity = 64;
    while (capacity < a->flat_count * 4) capacity *= 2;
    free(a->index);
    a->index = malloc(sizeof *a->index * (size_t)capacity);
    if (!a->index) abort();
    for (int i = 0; i < capacity; i++) a->index[i] = -1;
    a->index_capacity = capacity;
    for (int i = 0; i < a->flat_count; i++) index_flat(a, i);
}

static void set_flat(owned *a, const char *path, const char *value)
{
    const int i = flat_slot(a, path);
    if (i >= 0) {
        free(a->flats[i].value);
        a->flats[i].value = dup(value);
        return;
    }
    grow((void **)&a->flats, &a->flat_capacity, a->flat_count, sizeof *a->flats);
    a->flats[a->flat_count++] = (flat){dup(path), dup(value)};
    if (a->flat_count < FLATS_INDEXED) return;
    if (!a->index || a->flat_count * 2 > a->index_capacity) reindex_flats(a);
    else index_flat(a, a->flat_count - 1);
}

static const char *get_flat(const owned *a, const char *path)
{
    const int i = flat_slot(a, path);
    return i >= 0 ? a->flats[i].value : NULL;
}

// Whether a struct's fields at `path`, of shape `s`, are worth a look. A class with a field of its own kind
// (`Node { Node next; }`) has fields below fields without end, so past the first few only what was saved is followed.
static bool worth_a_look(const owned *a, const map_shape *s, const char *path)
{
    int deep = 0;
    for (const char *c = path; *c; c++) deep += *c == '.';
    if (deep < 4) return true;
    char inner[512];
    for (int i = 0; i < s->field_count; i++) {
        snprintf(inner, sizeof inner, "%s.%s", path, s->fields[i].key);
        if (flat_slot(a, inner) >= 0) return true;
    }
    const size_t n = strlen(path);
    for (int i = 0; i < a->flat_count; i++) {
        if (strncmp(a->flats[i].path, path, n) == 0 && a->flats[i].path[n] == '.') return true;
    }
    return false;
}

// The field a property path's part names: the one of that key, else the one that had it before (a change of an
// instance saved before the rename is still under the old name, and Unity 6000.0 and 6000.6 give it to the field).
static const map_field *field_in(const map_field *fields, const int count, const char *key, const size_t n)
{
    for (int i = 0; i < count; i++) {
        if (strlen(fields[i].key) == n && strncmp(fields[i].key, key, n) == 0) return &fields[i];
    }
    for (int i = 0; i < count; i++) {
        for (int k = 0; k < fields[i].formerly_count; k++) {
            if (strlen(fields[i].formerly[k]) == n && strncmp(fields[i].formerly[k], key, n) == 0) return &fields[i];
        }
    }
    return NULL;
}

// What Unity saved of a field in a component's or a struct's map: under its key, else under one it had before
static const yaml_node *saved_field(const yaml_node *in, const map_field *f)
{
    const yaml_node *v = yaml_get(in, f->key);
    for (int k = 0; !v && k < f->formerly_count; k++) v = yaml_get(in, f->formerly[k]);
    return v;
}

// A property path as the component's values are kept: each field by its key now (path_now)
typedef struct path_now {
    char s[512];
    size_t n;
} path_now;

static void path_put(path_now *t, const char *s, size_t n)
{
    if (n > sizeof t->s - 1 - t->n) n = sizeof t->s - 1 - t->n;
    memcpy(t->s + t->n, s, n);
    t->n += n;
    t->s[t->n] = '\0';
}

// The shape of what a property path names in a component (`stats.Array.data[2].name`, `ids.items.Array.data[0]`),
// NULL for none (a field the component no longer has, a list's size, a vector's part). Unknown: whether the
// component has the field at all (*known). `now`: the path with each field's key in place of a name it had before,
// its own and those of the structs in it (`trail.Array.data[1].was` is `steps.Array.data[1].now`).
static const map_shape *shape_at_path(const project *p, const map_component *c, const char *path, bool *known, path_now *now)
{
    now->n = 0;
    now->s[0] = '\0';
    const char *at = strchr(path, '.');
    const size_t length = at ? (size_t)(at - path) : strlen(path);
    const map_field *f = field_in(c->fields, c->field_count, path, length);
    if (!f) f = field_in(c->hides, c->hide_count, path, length);
    *known = f != NULL;
    if (!f) return NULL;
    path_put(now, f->key, strlen(f->key));
    const map_shape *s = shape_of(p, f->shape);
    while (s && at && *at) {
        const char *next = NULL; // After what this step takes of the path; NULL where the shape has nothing of it
        const map_field *inner = NULL;
        const bool list = strcmp(s->form, "list") == 0 || strcmp(s->form, "array") == 0;
        if ((list && strncmp(at, ".Array.data[", 12) == 0) || (strcmp(s->form, "set") == 0 && strncmp(at, ".items.Array.data[", 18) == 0)) {
            const char *close = strchr(at, ']');
            next = close ? close + 1 : NULL;
        } else if (at[0] == '.' && strcmp(s->form, "struct") == 0) {
            const char *end = strchr(at + 1, '.');
            inner = field_in(s->fields, s->field_count, at + 1, end ? (size_t)(end - at - 1) : strlen(at + 1));
            next = !inner ? NULL : end ? end : at + strlen(at);
        }
        if (!next) break;
        if (inner) {
            path_put(now, ".", 1);
            path_put(now, inner->key, strlen(inner->key));
        } else {
            path_put(now, at, (size_t)(next - at));
        }
        s = shape_of(p, inner ? inner->shape : s->element);
        at = next;
    }
    if (!at || !*at) return s;
    path_put(now, at, strlen(at)); // What the shapes don't name (a list's size, a vector's part): as it's written
    return NULL;
}

static const map_component *component_of(const project *p, const char *guid)
{
    if (!guid[0] || !p->component_count) return NULL;
    if (p->comp_buckets) {
        const uint32_t mask = (uint32_t)p->comp_bucket_cap - 1u;
        for (uint32_t at = guid_hash(guid) & mask;; at = (at + 1u) & mask) {
            const int i = p->comp_buckets[at];
            if (i < 0) return NULL;
            if (strcmp(p->components[i].guid, guid) == 0) return &p->components[i];
        }
    }
    for (int i = 0; i < p->component_count; i++) {
        if (strcmp(p->components[i].guid, guid) == 0) return &p->components[i];
    }
    return NULL;
}

// The simulated class `c` derives from, whose component every object of `c` has too; NULL for none.
static const map_component *base_of(const map_component *c)
{
    return c ? c->above : NULL;
}

// The class at the top of `c`'s tree: `c` where it derives from no simulated class
static const map_component *top_of(const map_component *c)
{
    for (int depth = 0; c && base_of(c) && depth <= DEPTH_MOST; depth++) c = base_of(c);
    return c;
}

// Whether simulated class `below` is `above` or derives from it, however far down
static bool derives(const map_component *below, const map_component *above)
{
    for (int depth = 0; below && depth <= DEPTH_MOST; below = base_of(below), depth++) {
        if (below == above) return true;
    }
    return false;
}

// Whether simulated class `c` implements the interface `name` that the code reaches entities through.
static bool implements(const map_component *c, const char *name)
{
    for (int i = 0; c->identity && i < c->interface_count; i++) {
        if (strcmp(c->interfaces[i], name) == 0) return true;
    }
    return false;
}

// Whether `name` is an interface of the game's, not a component: what a field typed by one names
static bool is_interface(const project *p, const char *name)
{
    bool component = false, implemented = false;
    for (int i = 0; i < p->component_count; i++) {
        component |= strcmp(p->components[i].name, name) == 0;
        implemented |= implements(&p->components[i], name);
    }
    return implemented && !component;
}

// The classes that implement interface `name` themselves (not through a class above them), as an error lists them:
// "Crate or Unit"
static void implementers_said(const project *p, const char *name, text *out)
{
    int count = 0, said = 0;
    for (int i = 0; i < p->component_count; i++) {
        const map_component *c = &p->components[i];
        const map_component *above = base_of(c);
        count += implements(c, name) && !(above && implements(above, name));
    }
    for (int i = 0; i < p->component_count; i++) {
        const map_component *c = &p->components[i];
        const map_component *above = base_of(c);
        if (!implements(c, name) || (above && implements(above, name))) continue;
        putf(out, "%s%s", said == 0 ? "" : said == count - 1 ? " or " : ", ", c->name);
        said++;
    }
}

static void resize_refs(node *n, const int count)
{
    if (count < 0 || count > 10000) return;
    while (n->ref_count < count) {
        grow((void **)&n->refs, &n->ref_capacity, n->ref_count, sizeof *n->refs);
        memset(&n->refs[n->ref_count++], 0, sizeof *n->refs);
    }
    n->ref_count = count;
}

// ---------------------------------------------------------------------------
// One file, expanded

static const yaml_document *document(const yaml_file *f, const int64_t file_id)
{
    return yaml_find_document(f, file_id);
}

static bool is_transform(const yaml_document *d)
{
    return d && (d->class_id == UNITY_TRANSFORM || d->class_id == UNITY_RECT_TRANSFORM);
}

static bool is_purr_entity(const yaml_document *d)
{
    if (!d || d->class_id != UNITY_MONO_BEHAVIOUR || d->stripped) return false;
    char guid[33];
    yaml_reference(yaml_get(d->body, "m_Script"), guid);
    return strcmp(guid, PURR_UNITY_ENTITY_GUID) == 0;
}

// A reference waiting for every node of the file to be there: `n`'s `at`th, to (guid, file_id) of the file `in`.
typedef struct pending {
    node *n;
    int component; // Its own Purr component's slot (node's owned), whose references it's of; -1 for PurrEntity's
    int at;
    char guid[33];
    int64_t file_id;
} pending;

typedef struct expansion {
    project *p;
    asset *file;
    const yaml_file *f;
    node **all; // This file's GameObjects and its instances' roots, each a tree
    int count, capacity;
    pending *refs;
    int ref_count, ref_capacity;
    id_table ids; // O(1) lookup of (guid, file_id, what[, instance]) over `all`
} expansion;

static void add_id_indexed(expansion *x, node *n, const char *guid, const int64_t file_id, const int what,
                           const map_component *component)
{
    add_id(n, guid, file_id, what, component);
    id_table_insert(&x->ids, n, n->id_count - 1);
}

// The node a document of the file (its own object, or a stripped one of an instance) stands for.
static node *node_of(const expansion *x, const int64_t file_id)
{
    const yaml_document *d = document(x->f, file_id);
    if (!d) return NULL;
    if (d->stripped) {
        char source[33], unused[33];
        const int64_t id = yaml_reference(yaml_get(d->body, "m_CorrespondingSourceObject"), source);
        const int64_t instance = yaml_reference(yaml_get(d->body, "m_PrefabInstance"), unused);
        const int what = d->class_id == UNITY_GAME_OBJECT ? 0 : is_transform(d) ? 1 : 2;
        node *n = id_table_find(&x->ids, source, id, what, instance);
        return n ? n : id_table_find_any(&x->ids, source, id, instance, NULL);
    }
    return id_table_find_any(&x->ids, x->file->guid, file_id, 0, NULL);
}

// ...and which of its object's components it is, NULL for none the bake reads
static const map_component *component_named(const expansion *x, const int64_t file_id)
{
    const yaml_document *d = document(x->f, file_id);
    if (!d) return NULL;
    char source[33], unused[33];
    const ident *id;
    if (d->stripped) {
        const int64_t of = yaml_reference(yaml_get(d->body, "m_CorrespondingSourceObject"), source);
        id = id_table_find_id(&x->ids, source, of, 3, yaml_reference(yaml_get(d->body, "m_PrefabInstance"), unused), NULL);
    } else {
        id = id_table_find_id(&x->ids, x->file->guid, file_id, 3, 0, NULL);
    }
    return id ? id->component : NULL;
}

// The object a component of the file is on, one the bake reads nothing of too (a Renderer), which no `ident` names. NULL
// for one of a model's instance, and one of a prefab in the instanced prefab
static node *component_object(const expansion *x, const int64_t file_id)
{
    const yaml_document *d = document(x->f, file_id);
    if (!d) return NULL;
    char guid[33], unused[33];
    const int64_t object = yaml_reference(yaml_get(d->body, "m_GameObject"), unused);
    if (object) return node_of(x, object);
    if (!d->stripped) return NULL;
    // An instance's, which names the prefab's component alone: the prefab says what it's on
    const int64_t id = yaml_reference(yaml_get(d->body, "m_CorrespondingSourceObject"), guid);
    const int64_t instance = yaml_reference(yaml_get(d->body, "m_PrefabInstance"), unused);
    asset *source = asset_of(x->p, guid);
    const yaml_file *f = source && !is_model(source) ? yaml_acquire_with_body(x->p, source, NULL) : NULL;
    if (!f) return NULL;
    const yaml_document *component = document(f, id);
    const int64_t its_object = component ? yaml_reference(yaml_get(component->body, "m_GameObject"), unused) : 0;
    yaml_release(x->p, source, false);
    return its_object ? id_table_find(&x->ids, guid, its_object, 0, instance) : NULL;
}

static void read_trs(node *n, const yaml_node *t)
{
    const yaml_node *pos = yaml_get(t, "m_LocalPosition"), *rot = yaml_get(t, "m_LocalRotation"), *scale = yaml_get(t, "m_LocalScale");
    n->pos[0] = yaml_number(pos, "x", 0);
    n->pos[1] = yaml_number(pos, "y", 0);
    n->pos[2] = yaml_number(pos, "z", 0);
    n->rot[0] = yaml_number(rot, "x", 0);
    n->rot[1] = yaml_number(rot, "y", 0);
    n->rot[2] = yaml_number(rot, "z", 0);
    n->rot[3] = yaml_number(rot, "w", 1);
    n->scale[0] = yaml_number(scale, "x", 1);
    n->scale[1] = yaml_number(scale, "y", 1);
    n->scale[2] = yaml_number(scale, "z", 1);
}

// "components.Array.data[3].values": the index after `prefix`, and what follows it.
static bool array_path(const char *path, const char *prefix, int *index, const char **rest)
{
    const size_t n = strlen(prefix);
    if (strncmp(path, prefix, n) != 0) return false;
    char *end = NULL;
    const long i = strtol(path + n, &end, 10);
    if (end == path + n || *end != ']' || i < 0 || i > 10000) return false;
    *index = (int)i;
    *rest = end + 1;
    return true;
}

static void add_top(expansion *x, node *n)
{
    grow((void **)&x->all, &x->capacity, x->count, sizeof *x->all);
    x->all[x->count++] = n;
    id_table_add_tree(&x->ids, n);
}

static void add_pending(expansion *x, node *n, const int at, const yaml_node *ref)
{
    char guid[33];
    const int64_t id = yaml_reference(ref, guid);
    if (at >= n->ref_count) resize_refs(n, at + 1);
    if (!id && !guid[0]) {
        memset(&n->refs[at], 0, sizeof n->refs[at]);
        return;
    }
    grow((void **)&x->refs, &x->ref_capacity, x->ref_count, sizeof *x->refs);
    pending *r = &x->refs[x->ref_count++];
    r->n = n;
    r->component = -1;
    r->at = at;
    snprintf(r->guid, sizeof r->guid, "%s", guid);
    r->file_id = id;
}

// A Purr component's entity field: its value "@k", k a reference of the component's own, resolved once every node of
// the file is there; nothing referenced is none.
static void component_reference(expansion *x, node *n, const int slot, const char *path, const yaml_node *ref)
{
    owned *a = &n->owned[slot];
    char guid[33];
    const int64_t id = yaml_reference(ref, guid);
    if (!id && !guid[0]) {
        set_flat(a, path, "");
        return;
    }
    grow((void **)&a->refs, &a->ref_capacity, a->ref_count, sizeof *a->refs);
    memset(&a->refs[a->ref_count], 0, sizeof *a->refs);
    char k[24];
    snprintf(k, sizeof k, "@%d", a->ref_count);
    set_flat(a, path, k);
    grow((void **)&x->refs, &x->ref_capacity, x->ref_count, sizeof *x->refs);
    pending *r = &x->refs[x->ref_count++];
    r->n = n;
    r->component = slot;
    r->at = a->ref_count++;
    snprintf(r->guid, sizeof r->guid, "%s", guid);
    r->file_id = id;
}

// The bytes Unity writes an element of a list of numbers in, by the element's shape: a long's 8, a char's 2 (C#'s, a
// UTF-16 unit), a byte's or a bool's 1, an enum's as its facts say C# stores it (`: byte` 1, `: ushort` 2), else an
// int's 4.
static size_t hex_size(const project *p, const map_shape *element)
{
    const char *t = element && element->type ? element->type : "";
    if (element && element->enumeration && strcmp(element->form, "enum") == 0) {
        for (int i = 0; i < p->enum_count; i++) {
            if (strcmp(p->enums[i].name, element->enumeration) != 0) continue;
            return p->enums[i].size == 1 || p->enums[i].size == 2 ? (size_t)p->enums[i].size : 4;
        }
    }
    if (strcmp(t, "double") == 0 || strcmp(t, "long") == 0) return 8;
    if (strcmp(t, "char") == 0) return 2;
    return strcmp(t, "byte") == 0 || strcmp(t, "bool") == 0 ? 1 : 4;
}

// Unity's hex of a list of numbers (List<int>, List<byte>: yaml_packed_count) as the list's paths, the elements of
// shape `element`. False where it's no list of them: a list of floats or doubles has an item to a line in every editor,
// so digits with a letter are none of theirs.
static bool hex_list(const project *p, owned *a, const char *key, const map_shape *element, const char *hex)
{
    const char *t = element && element->type ? element->type : "";
    const size_t size = hex_size(p, element);
    const int64_t count = yaml_packed_count(hex, size);
    if (count < 0) return false;
    if (yaml_packed_letter(hex) && (strcmp(t, "float") == 0 || strcmp(t, "double") == 0)) return false;
    char path[512], value[64];
    snprintf(path, sizeof path, "%s.Array.size", key);
    snprintf(value, sizeof value, "%lld", (long long)count);
    set_flat(a, path, value);
    for (int64_t e = 0; e < count; e++) {
        const uint64_t bits = yaml_packed_at(hex, size, (size_t)e);
        const uint32_t low = (uint32_t)bits;
        if (strcmp(t, "float") == 0) {
            float v;
            memcpy(&v, &low, sizeof v);
            snprintf(value, sizeof value, "%.9g", (double)v);
        } else if (strcmp(t, "double") == 0) {
            double v;
            memcpy(&v, &bits, sizeof v);
            snprintf(value, sizeof value, "%.17g", v);
        } else if (strcmp(t, "long") == 0) {
            snprintf(value, sizeof value, "%lld", (long long)(int64_t)bits);
        } else if (strcmp(t, "PlayerID") == 0) {
            snprintf(value, sizeof value, "%u", (unsigned)low);
        } else {
            // An int, or the one or two bytes of a smaller type with zeros after them, so without a sign (a byte, a char)
            snprintf(value, sizeof value, "%d", (int)(int32_t)low);
        }
        snprintf(path, sizeof path, "%s.Array.data[%lld]", key, (long long)e);
        set_flat(a, path, value);
    }
    return true;
}

// What Unity serialized of a value at `path`, as paths: a map's keys after a '.', a sequence's items as
// path.Array.data[i] with path.Array.size, a scalar as itself.
static void flatten(owned *a, const char *path, const yaml_node *v)
{
    if (!v) return;
    char inner[512];
    if (v->kind == YAML_SCALAR) {
        set_flat(a, path, v->text ? v->text : "");
    } else if (v->kind == YAML_MAP) {
        for (int i = 0; i < v->count; i++) {
            snprintf(inner, sizeof inner, "%s.%s", path, v->keys[i]);
            flatten(a, inner, v->items[i]);
        }
    } else {
        char size[24];
        snprintf(inner, sizeof inner, "%s.Array.size", path);
        snprintf(size, sizeof size, "%d", v->count);
        set_flat(a, inner, size);
        for (int i = 0; i < v->count; i++) {
            snprintf(inner, sizeof inner, "%s.Array.data[%d]", path, i);
            flatten(a, inner, v->items[i]);
        }
    }
}

static void flatten_shaped(expansion *x, node *n, int slot, const char *path, const map_shape *s, const yaml_node *v);

#define LIST_UNREAD ".Array.unread" // After a list's path: what Unity wrote of it, where that's not a list the converter reads

// A list's or array's items of shape `element` at `path` (or Unity's hex of numbers)
static void flatten_list(expansion *x, node *n, const int slot, const char *path, const map_shape *element, const yaml_node *v)
{
    if (!v) return;
    char inner[512], size[24];
    if (v->kind == YAML_SCALAR && hex_list(x->p, &n->owned[slot], path, element, v->text ? v->text : "")) return;
    if (v->kind == YAML_SCALAR) {
        // Digits the converter can't take apart: kept as they are, for put_items to say so
        snprintf(inner, sizeof inner, "%s" LIST_UNREAD, path);
        set_flat(&n->owned[slot], inner, v->text ? v->text : "");
        return;
    }
    if (v->kind != YAML_SEQ) {
        flatten(&n->owned[slot], path, v);
        return;
    }
    snprintf(inner, sizeof inner, "%s.Array.size", path);
    snprintf(size, sizeof size, "%d", v->count);
    set_flat(&n->owned[slot], inner, size);
    for (int i = 0; i < v->count; i++) {
        snprintf(inner, sizeof inner, "%s.Array.data[%d]", path, i);
        flatten_shaped(x, n, slot, inner, element, v->items[i]);
    }
}

// Whether Unity saves a value of shape `s` as a reference ({fileID, guid}), which an instance's change of it has in its
// objectReference, its value empty
static bool reference_shape(const map_shape *s)
{
    static const char *const forms[] = {"entity", "prefab", "data", "effect", "material2d"};
    for (size_t i = 0; i < sizeof forms / sizeof forms[0]; i++) {
        if (strcmp(s->form, forms[i]) == 0) return true;
    }
    return false;
}

// What Unity serialized of a value of shape `s` at `path`, as paths (flatten's): an entity, a prefab, an asset of a
// data type or a PhysicsMaterial2D anywhere in it as a reference of the component's own (component_reference), a struct
// by its fields, a set by its list of items.
static void flatten_shaped(expansion *x, node *n, const int slot, const char *path, const map_shape *s, const yaml_node *v)
{
    if (!v) return;
    if (!s) {
        flatten(&n->owned[slot], path, v);
        return;
    }
    char inner[512];
    if (reference_shape(s)) {
        component_reference(x, n, slot, path, v);
    } else if (strcmp(s->form, "struct") == 0 && v->kind == YAML_MAP) {
        for (int i = 0; i < s->field_count; i++) {
            snprintf(inner, sizeof inner, "%s.%s", path, s->fields[i].key);
            flatten_shaped(x, n, slot, inner, shape_of(x->p, s->fields[i].shape), saved_field(v, &s->fields[i]));
        }
    } else if (strcmp(s->form, "set") == 0 && v->kind == YAML_MAP) {
        snprintf(inner, sizeof inner, "%s.items", path);
        flatten_list(x, n, slot, inner, shape_of(x->p, s->element), yaml_get(v, "items"));
    } else if (strcmp(s->form, "list") == 0 || strcmp(s->form, "array") == 0) {
        flatten_list(x, n, slot, path, shape_of(x->p, s->element), v);
    } else if (strcmp(s->form, "string") == 0 && v->kind != YAML_SCALAR && v->count == 0) {
        set_flat(&n->owned[slot], path, ""); // An empty text among a list's, which Unity writes as `- ` and no more
    } else {
        flatten(&n->owned[slot], path, v);
    }
}

static const map_shape *unread_inside(const project *p, const map_shape *s, bool *seen)
{
    if (!s || seen[s - p->shapes]) return NULL;
    if (s->unread) return s;
    seen[s - p->shapes] = true; // (A class can have its own kind in it)
    const map_shape *inside = unread_inside(p, shape_of(p, s->element), seen);
    for (int i = 0; !inside && i < s->field_count; i++) inside = unread_inside(p, shape_of(p, s->fields[i].shape), seen);
    return inside;
}

// The shape whose YAML the converter doesn't read, `s` or the first inside it; NULL where it reads all of it
static const map_shape *unread_shape(const project *p, const map_shape *s)
{
    if (!s || s->unread || (s->element < 0 && !s->field_count)) return s && s->unread ? s : NULL;
    bool *const seen = calloc((size_t)p->shape_count, sizeof *seen);
    if (!seen) abort();
    const map_shape *inside = unread_inside(p, s, seen);
    free(seen);
    return inside;
}

// The values of some of a component's fields in its document `body`, into its GameObject's slot for it. A simulated
// class's field is read by its key, or by one it had before (as Unity reads a file saved before the rename), and kept by
// its key; so is each field of a struct in it.
static void read_component_fields(expansion *x, node *n, const int slot, const map_component *c, const map_field *fields,
                                  const int count, const yaml_node *body)
{
    for (int i = 0; i < count; i++) {
        const map_field *f = &fields[i];
        const yaml_node *v = saved_field(body, f);
        if (!v) continue; // None: Unity hasn't serialized it yet
        const map_shape *s = shape_of(x->p, f->shape);
        const bool empty = v->kind == YAML_SCALAR && (!v->text || !v->text[0]);
        if (c->identity && !empty && !n->owned[slot].unread && unread_shape(x->p, s)) n->owned[slot].unread = f;
        flatten_shaped(x, n, slot, f->key, s, v);
    }
}

// A Purr component's document: its serialized fields, and those only the build reads (unity_hides.inc)
static void read_component(expansion *x, node *n, const map_component *c, const yaml_node *body)
{
    const int slot = owned_slot(n, c);
    n->owned[slot].removed = false;
    read_component_fields(x, n, slot, c, c->fields, c->field_count, body);
    read_component_fields(x, n, slot, c, c->hides, c->hide_count, body);
}

static bool physics_component(const map_component *c);
static int navmesh_place(const map_component *c); // Which of its object's NavMeshSurfaces, or -1 (unity_navmeshes.inc)
static const map_component animator_component; // The package's PurrAnimator (unity_animators.inc)
static const map_component mesh_collider_component = {.name = (char *)"PurrMeshCollider"};
static const map_component chunk_viewer_component = {.name = (char *)"PurrChunkViewer"};
static const map_component car_component = {.name = (char *)"PurrCar"};
static const map_component controller_2d_component = {.name = (char *)"PurrCharacterController2D"};
static const map_component agent_component = {.name = (char *)"PurrNavMeshAgent"};
static const map_component obstacle_component = {.name = (char *)"NavMeshObstacle"}; // Unity's own
static bool link_component(const map_component *c); // ...its NavMeshLink or OffMeshLink (unity_links.inc)
static bool link_refers(const map_component *c, const char *path); // ...and whether that of it names an object
static const map_component tilemap_component = {.name = (char *)"Tilemap"}, grid_component = {.name = (char *)"Grid"};
// Unity's own Animator and Animation, kept for what their clips move alone, by names no component of a game's has
static const map_component unitys_animator = {.name = (char *)"Unity's Animator"}, unitys_animation = {.name = (char *)"Unity's Animation"};
static bool animated_component(const map_component *c); // Whether it's one of the two (unity_animated.inc)
static void animated_modified(owned *o, const yaml_node *m, const char *file);
static const map_component unitys_sprite = {.name = (char *)"Unity's SpriteRenderer"}; // ...and how this draws, for Auto Tiling
static void physics2d_sprite_modified(owned *o, const yaml_node *m, const char *file); // (unity_physics2d.inc)
static void physics_modified(owned *o, const char *path, const char *value, const yaml_node *reference, const char *file);
// A script saved disabled, with what says it is (unity_active.inc)
static void script_read(node *n, const map_component *c, const yaml_node *body);
static bool script_modified(node *n, const map_component *c, const char *path, double value);

static void apply_modification(expansion *x, const id_table *inner_ids, const yaml_node *m)
{
    char guid[33];
    const int64_t target = yaml_reference(yaml_get(m, "target"), guid);
    const char *path = yaml_text(m, "propertyPath", "");
    const char *value = yaml_text(m, "value", "");
    int what = -1;
    node *n = id_table_find_any(inner_ids, guid, target, 0, &what);
    if (!n) { // Unity's own Animator, Animation or SpriteRenderer, or nothing the bake reads
        const ident *kept = id_table_find_id(inner_ids, guid, target, 4, 0, &n);
        owned *o = kept ? &n->owned[owned_slot(n, kept->component)] : NULL;
        if (o && o->component == &unitys_sprite) physics2d_sprite_modified(o, m, x->file->guid);
        else if (o) animated_modified(o, m, x->file->guid);
        return;
    }
    const double number = strtod(value, NULL);
    if (what == 0) {
        if (strcmp(path, "m_Name") == 0) {
            free(n->name);
            n->name = dup(value);
        } else if (strcmp(path, "m_IsActive") == 0) {
            n->active = number != 0;
        } else if (strcmp(path, "m_TagString") == 0) {
            n->tag = tag_named(x->p, value);
        } else if (strcmp(path, "m_Layer") == 0) {
            n->layer = layer_number(number);
        }
    } else if (what == 1) {
        static const char *const axes[] = {"x", "y", "z", "w"};
        for (int a = 0; a < 4; a++) {
            char p[64];
            snprintf(p, sizeof p, "m_LocalPosition.%s", axes[a]);
            if (a < 3 && strcmp(path, p) == 0) n->pos[a] = number;
            snprintf(p, sizeof p, "m_LocalRotation.%s", axes[a]);
            if (strcmp(path, p) == 0) n->rot[a] = number;
            snprintf(p, sizeof p, "m_LocalScale.%s", axes[a]);
            if (a < 3 && strcmp(path, p) == 0) n->scale[a] = number;
        }
    } else if (what == 2) {
        int index;
        const char *rest;
        if (strcmp(path, "components.Array.size") == 0) {
            resize_components(n, (int)number);
        } else if (array_path(path, "components.Array.data[", &index, &rest)) {
            // An instance's values are a patch: the fields it changed, over its source's
            if (strcmp(rest, ".type") == 0) set_component(n, index, value, NULL, false);
            else if (strcmp(rest, ".values") == 0) set_component(n, index, NULL, value, true);
        } else if (strcmp(path, "references.Array.size") == 0) {
            resize_refs(n, (int)number);
        } else if (array_path(path, "references.Array.data[", &index, &rest) && !*rest) {
            add_pending(x, n, index, yaml_get(m, "objectReference"));
        }
    } else if (what == 3) {
        // A change of a Purr component's field, by its property path: an entity's is the object it references
        node *owner = NULL;
        const ident *id = id_table_find_id(inner_ids, guid, target, 3, 0, &owner);
        if (!id || !id->component || owner != n) return;
        if (script_modified(n, id->component, path, number)) return; // A script's Enabled (unity_active.inc)
        if (physics_component(id->component)) { // Unity's own, by its property path
            const int at = owned_slot(n, id->component);
            // A joint's Connected Body, the object of the Rigidbody it names, which may be an object of this file; and a
            // wheel's Wheel Mesh, and a link's ends
            if (strcmp(path, "m_ConnectedBody") == 0 || strcmp(path, "m_ConnectedRigidBody") == 0 || strcmp(path, "m_WheelMesh") == 0 || link_refers(id->component, path))
                component_reference(x, n, at, path, yaml_get(m, "objectReference"));
            else physics_modified(&n->owned[at], path, value, yaml_get(m, "objectReference"), x->file->guid);
            return;
        }
        // The field is the class's own or one of a class above it (a Harvester's `health` is its Unit's)
        bool known = false;
        path_now now;
        const map_component *of = id->component;
        const map_shape *s = shape_at_path(x->p, of, path, &known, &now);
        for (int depth = 0; !known && of->identity && depth <= DEPTH_MOST && (of = base_of(of)); depth++) {
            s = shape_at_path(x->p, of, path, &known, &now);
        }
        if (!known) return; // A field the component no longer has: left out
        const int slot = owned_slot(n, of);
        if (s && reference_shape(s)) {
            component_reference(x, n, slot, now.s, yaml_get(m, "objectReference"));
        } else {
            set_flat(&n->owned[slot], now.s, value);
        }
    }
}

// The package's own body, 2D body, wheel and joints (unity/dev.purrnet.cheetah/Runtime/Api): each a MonoBehaviour, found
// by its script's GUID, with its fields saved under the names Unity saves its own kind's. So each is read as Unity's
// component of its name is (unity_physics.inc, physics_kind_of), and a class's field of one names that kind
// (has_component).
static const struct purr_twin {
    const char *guid, *name, *as;
    bool replaces; // true: Unity's own `as` stays Unity's; false: both `name` and `as` are simulated
} purr_twins[] = {
    {PURR_RIGIDBODY_GUID, "PurrRigidbody", "Rigidbody", true},
    {PURR_CHARACTER_CONTROLLER_GUID, "PurrCharacterController", "CharacterController", false},
    {PURR_WHEEL_COLLIDER_GUID, "PurrWheelCollider", "WheelCollider", true},
    {PURR_HINGE_JOINT_GUID, "PurrHingeJoint", "HingeJoint", true},
    {PURR_FIXED_JOINT_GUID, "PurrFixedJoint", "FixedJoint", true},
    {PURR_SPRING_JOINT_GUID, "PurrSpringJoint", "SpringJoint", true},
    {PURR_CHARACTER_JOINT_GUID, "PurrCharacterJoint", "CharacterJoint", true},
    {PURR_CONFIGURABLE_JOINT_GUID, "PurrConfigurableJoint", "ConfigurableJoint", true},
    {PURR_RIGIDBODY_2D_GUID, "PurrRigidbody2D", "Rigidbody2D", true},
    {PURR_HINGE_JOINT_2D_GUID, "PurrHingeJoint2D", "HingeJoint2D", true},
    {PURR_FIXED_JOINT_2D_GUID, "PurrFixedJoint2D", "FixedJoint2D", true},
    {PURR_DISTANCE_JOINT_2D_GUID, "PurrDistanceJoint2D", "DistanceJoint2D", true},
    {PURR_SPRING_JOINT_2D_GUID, "PurrSpringJoint2D", "SpringJoint2D", true},
    {PURR_SLIDER_JOINT_2D_GUID, "PurrSliderJoint2D", "SliderJoint2D", true},
    {PURR_WHEEL_JOINT_2D_GUID, "PurrWheelJoint2D", "WheelJoint2D", true},
    {PURR_FRICTION_JOINT_2D_GUID, "PurrFrictionJoint2D", "FrictionJoint2D", true},
};
#define PURR_TWINS ((int)(sizeof purr_twins / sizeof purr_twins[0]))

static void scan_guid_insert(scan_guid_table *t, const char *guid, const uint32_t flag)
{
    if (!guid || strlen(guid) != 32) return;
    const uint32_t mask = (uint32_t)t->capacity - 1u;
    uint32_t at = guid_hash(guid) & mask;
    while (t->slots[at].guid[0]) {
        if (memcmp(t->slots[at].guid, guid, 32) == 0) {
            t->slots[at].flags |= flag;
            return;
        }
        at = (at + 1u) & mask;
    }
    memcpy(t->slots[at].guid, guid, 33);
    t->slots[at].flags = flag;
}

// ...with room for `more` GUIDs
static void build_scan_guids(scan_guid_table *t, const char (*scripts)[33], const int script_count, const int more)
{
    free(t->slots);
    const int total = 9 + PURR_TWINS + script_count + more;
    int cap = 64;
    while (cap < total * 2) cap *= 2;
    t->slots = calloc((size_t)cap, sizeof *t->slots);
    if (!t->slots) abort();
    t->capacity = cap;
    scan_guid_insert(t, PURR_UNITY_ENTITY_GUID, SCAN_PURR_ENTITY);
    scan_guid_insert(t, PURR_ANIMATOR_GUID, SCAN_ANIMATOR);
    scan_guid_insert(t, PURR_MESH_COLLIDER_GUID, SCAN_MESH_COLLIDER);
    scan_guid_insert(t, PURR_CHUNK_VIEWER_GUID, SCAN_CHUNK_VIEWER);
    scan_guid_insert(t, PURR_CAR_GUID, SCAN_PHYSICS_3D);
    scan_guid_insert(t, PURR_CHARACTER_CONTROLLER_2D_GUID, SCAN_PHYSICS_2D);
    if (navmeshes_asked) scan_guid_insert(t, NAVMESH_SURFACE_GUID, SCAN_NAVMESH);
    if (links_asked) scan_guid_insert(t, NAVMESH_LINK_GUID, SCAN_NAVMESH);
    scan_guid_insert(t, PURR_NAVMESH_AGENT_GUID, SCAN_NAVMESH);
    for (int i = 0; i < PURR_TWINS; i++) {
        scan_guid_insert(t, purr_twins[i].guid, physics_2d(purr_twins[i].as) ? SCAN_PHYSICS_2D : SCAN_PHYSICS_3D);
    }
    for (int i = 0; i < script_count; i++) scan_guid_insert(t, scripts[i], SCAN_SCRIPT);
}

// Unity's name of the kind one of them is read as, by its class's name or by its script's GUID: NULL for any other
static const char *purr_twin_named(const char *name)
{
    for (int i = 0; i < PURR_TWINS; i++) {
        if (strcmp(purr_twins[i].name, name) == 0) return purr_twins[i].as;
    }
    return NULL;
}

static const char *purr_twin_scripted(const char *guid)
{
    for (int i = 0; i < PURR_TWINS; i++) {
        if (strcmp(purr_twins[i].guid, guid) == 0) return purr_twins[i].as;
    }
    return NULL;
}

// ...its own class's name, by its script's GUID ("PurrRigidbody")
static const char *purr_twin_class(const char *guid)
{
    for (int i = 0; i < PURR_TWINS; i++) {
        if (strcmp(purr_twins[i].guid, guid) == 0) return purr_twins[i].name;
    }
    return NULL;
}

// The package's class that stands for one of Unity's own, by Unity's name ("PurrRigidbody" for "Rigidbody"): NULL for
// a kind the package has none of
static const char *purr_twin_of(const char *unitys)
{
    for (int i = 0; i < PURR_TWINS; i++) {
        if (purr_twins[i].replaces && strcmp(purr_twins[i].as, unitys) == 0) return purr_twins[i].name;
    }
    return NULL;
}

static bool has_component(const node *n, const char *name);
static bool collider_named(const char *name);
static bool has_collider(const node *n, const char *name);
#define COLLIDER_NAMES 64
static int colliders_had(const node *n, const char *names[COLLIDER_NAMES]);
static bool has_implementer(const node *n, const char *name);
static bool emitted_entity(const node *n);
static bool plain_unnamed(const node *n); // One the match only has the place of, which no code can name (unity_plain.inc)
static bool in_match(const node *n); // On, or kept off (unity_active.inc)
static bool physics_has_body(const node *n);
static const owned *animator_owned(const node *n); // Its PurrAnimator (unity_animators.inc)
static bool animator_lacks(const node *n, const char *need);
static const owned *purr_extra_owned(const node *n, const map_component *c)
{
    for (int i = 0; i < n->owned_count; i++) {
        if (n->owned[i].component == c && !n->owned[i].removed) return &n->owned[i];
    }
    return NULL;
}
static const owned *physics_controller(const node *n);
static const owned *physics_wheel(const node *n);
static bool physics_unity_only(const node *n);
static bool physics_unitys_wheel(const node *n);
static const node *physics_unitys_body(const node *n);
static const char *physics_unitys_type(const node *n);
static bool obstacle_entity(const node *n); // Whether its NavMeshObstacle is the match's (unity_navmeshes.inc)
static bool obstacle_blocks(const node *n); // ...and keeps its own agent out
static bool link_entity(const node *n); // Whether it has a link of the match's (unity_links.inc)
static bool physics2d_has_body(const node *n);

// The package component a class needs that Unity's own component on the object is (unity_physics.inc): a
// Rigidbody is a Box3D.Body, where the C# says GetComponent<Rigidbody>(), and a Rigidbody2D a Box2D.Body
// (unity_physics2d.inc), where it says GetComponent<Rigidbody2D>()
#define PHYSICS_BODY_NEED "Box3D.Body"
#define PHYSICS2D_BODY_NEED "Box2D.Body"
// ...and what a class needs where its code turns its object's collider on and off, or makes it a trigger
// (Lowerer.Unity.Physics2D.Colliders.cs): the object's CollisionFilter, which the 2D bake writes after each of
// its colliders' shapes (physics2d_switched). An object
// with no collider has none, as Unity's GetComponent<Collider2D>() gives none there, and needs none
#define PHYSICS2D_FILTER_NEED "Box2D.CollisionFilter"
// ...and where its code sets its own Collider2D's offset or material, or reads its offset
// (Lowerer.Unity.Physics2D.Materials.cs): the object's UnityCollider2DShape, a collider's Offset and its object's axes
// on its body, which the 2D bake writes after each of its colliders' shapes (physics2d_shaping)
#define PHYSICS2D_SHAPE_NEED "UnityCollider2DShape"
// ...and where its code sets or reads its own collider's size (Lowerer.Unity.Physics.Sizes.cs): marks, for which the bakes
// write a Unity<kind>Shape beside each such collider's shape (codes_size)
#define COLLIDER_SIZE_NEED "UnityColliderSized"
#define COLLIDER2D_SIZE_NEED "UnityColliderSized2D"
// ...and where its code turns its own PlatformEffector2D, or reads its Rotational Offset
// (Lowerer.Unity.Physics2D.Platform.cs): the object's UnityPlatformEffector2D, the offset and its object's turn on its
// body, which the 2D bake writes after the entity's OneWay (physics2d_platform_need_put). An object with no
// one-way platform lacks it (physics2d_platform_unturned)
#define PHYSICS2D_PLATFORM_NEED "UnityPlatformEffector2D"
static const char *physics2d_platform_unturned(const node *n);
// ...and where its code sends its object's Rigidbody to a place over a step (MovePosition, MoveRotation, Move:
// Lowerer.Unity.Physics.Move.cs): the object's Box3D.Target, which the bake writes after its body's (physics_sent). An
// object with no Rigidbody has none, and the class's need of a Box3D.Body says so
#define PHYSICS_TARGET_NEED "Box3D.Target"
// ...and where its code reads or sets its Rigidbody's constraints (Lowerer.Unity.Physics.Constraints.cs): the object's
// Box3D.BodySettings, which the bake writes after its body's with the Inspector's locks, none where it has none
#define PHYSICS_SETTINGS_NEED "Box3D.BodySettings"
// ...and where its code reaches its object's CharacterController (Lowerer.Unity.Controller.cs): the package's controller,
// which the bake makes of Unity's (physics_controller_write), with the capsule and the filter it writes beside it, which
// the controller's moves read. Without the controller, the controller is the one said
#define PHYSICS_CONTROLLER_NEED "Box3D.CharacterController"
#define PHYSICS_CAPSULE_NEED "Box3D.Capsule"
#define PHYSICS_FILTER_NEED "Box3D.CollisionFilter"
// ...and where its code reaches its object's PurrWheelCollider (Lowerer.Unity.Physics.Wheels.cs): the package's wheel,
// which the bake makes of it (physics_wheel_write)
#define PHYSICS_WHEEL_NEED "Box3D.Wheel"
#define PHYSICS_CAR_NEED "Box3D.Car"
#define PHYSICS2D_CONTROLLER_NEED "Box2D.CharacterController" // ...its PurrCharacterController2D (Lowerer.Unity.Agents.cs; physics2d_controller_write)
// ...and its PurrNavMeshAgent (Lowerer.Unity.Agents.cs), which the bake makes the Navigation package's Agent of (navmesh_write)
#define AGENT_NEED "Navigation.Agent"
#define OBSTACLE_NEED "Navigation.Obstacle" // ...and Unity's NavMeshObstacle, its Obstacle (obstacle_write)
#define LINK_NEED "Navigation.Link" // ...and Unity's NavMeshLink, its Link (links_write)
#define TILEMAP_NEED "Tiles.Tilemap" // ...and its Tilemap and its Grid, the Tiles package's (tilemap_write)
#define TILE_GRID_NEED "Tiles.CellGrid"
// ...and its Rigidbody2D (MovePosition, MoveRotation, MovePositionAndRotation: Lowerer.Unity.Physics2D.Move.cs): the
// object's Box2D.Target, which the 2D bake writes after its body's (physics2d_write)
#define PHYSICS2D_TARGET_NEED "Box2D.Target"
// ...and where its code reads or sets its Rigidbody2D's mass or inertia (Lowerer.Unity.Physics2D.Weight.cs): the
// object's Box2D.Weight, which the 2D bake writes after its body's (physics2d_weight_put)
#define PHYSICS2D_WEIGHT_NEED "Box2D.Weight"
// ...and where its code asks whether its object has a PurrRigidbody or a PurrRigidbody2D
// (Lowerer.Unity.Physics.OwnBody.cs): the mark that it has none, which the bakes write beside the Static body of a
// collider alone and beside a character's (physics_write, physics2d_write)
#define PHYSICS_ONLY_NEED "Box3D.ColliderOnly"
#define PHYSICS2D_ONLY_NEED "Box2D.ColliderOnly"

// What's wrong with a simulated class on its object, as bits: a second of it there, a value the converter can't read,
// another class beside it that implements an interface it does, code that keeps its object across scene loads where the object isn't at the top, and one for each
// component it needs that the object hasn't (its first FAULT_NEEDS: one past them is always said)
#define FAULT_TWICE (1ull << 63)
#define FAULT_UNREAD (1ull << 62)
#define FAULT_BOTH (1ull << 61)
#define FAULT_KEEP (1ull << 59)
#define FAULT_NEEDS 59

// The class, or one above it, whose code keeps its own object across scene loads (the facts' `keeps`), or NULL
static const map_component *keeper(const map_component *c)
{
    for (; c; c = c->above) {
        if (c->keeps) return c;
    }
    return NULL;
}

// ...on an object that isn't at the top of its scene or prefab, where Unity keeps nothing. Not where code takes the
// class's objects out from under their parent (`transform.SetParent(null)`, the facts' `leavesParent`): the object may be
// at the top by then, and where it isn't, the match says so as it runs (Scene.Keep's words)
static const map_component *keeps_nested(const map_component *c)
{
    for (const map_component *at = c; at; at = at->above) {
        if (at->leaves_parent) return NULL;
    }
    return keeper(c);
}

// Another class of the object's own (a script of it, not one above another's) that implements an interface the code
// reaches entities through that `o`'s class implements too, and the interface in `face`; NULL for none. The object would
// be both to a call through it, which runs one class's method: Unity's GetComponent<I>() gives the first in the
// Inspector's order, which the simulation doesn't keep, so the bake refuses it (as the lowering refuses a Spawn of both).
// Classes of one tree (one under the other, or two under one) are a second of the class above, said as that.
static const owned *both_with(const node *n, const owned *o, const char **face)
{
    const map_component *c = o->component;
    if (o->removed || !c->identity || o->as) return NULL;
    for (int i = 0; i < n->owned_count; i++) {
        const owned *other = &n->owned[i];
        const map_component *d = other->component;
        if (other == o || other->removed || !d->identity || other->as || top_of(d) == top_of(c)) continue;
        for (int k = 0; k < c->interface_count; k++) {
            if (!implements(d, c->interfaces[k])) continue;
            *face = c->interfaces[k];
            return other;
        }
    }
    return NULL;
}

static bool needs_controller(const map_component *c)
{
    for (int k = 0; k < c->require_count; k++) {
        if (strcmp(c->requires[k], PHYSICS_CONTROLLER_NEED) == 0) return true;
    }
    return false;
}

// Whether the object hasn't the `need`th component its class needs. Every entity of Unity's has Purr's Transform.
static bool lacks(const node *n, const map_component *c, const int need)
{
    const bool beside = strcmp(c->requires[need], PHYSICS_CAPSULE_NEED) == 0 || strcmp(c->requires[need], PHYSICS_FILTER_NEED) == 0;
    if (strcmp(c->requires[need], PHYSICS_CONTROLLER_NEED) == 0 || (beside && needs_controller(c))) return !physics_controller(n);
    if (strcmp(c->requires[need], PHYSICS_BODY_NEED) == 0 && physics_has_body(n)) return false;
    if (strcmp(c->requires[need], PHYSICS_WHEEL_NEED) == 0 && physics_wheel(n)) return false;
    if (strcmp(c->requires[need], PHYSICS2D_BODY_NEED) == 0 && physics2d_has_body(n)) return false;
    if (strcmp(c->requires[need], PHYSICS2D_FILTER_NEED) == 0) return false;
    if (strcmp(c->requires[need], PHYSICS2D_SHAPE_NEED) == 0) return false;
    if (strcmp(c->requires[need], COLLIDER_SIZE_NEED) == 0 || strcmp(c->requires[need], COLLIDER2D_SIZE_NEED) == 0) return false;
    if (strcmp(c->requires[need], PHYSICS2D_PLATFORM_NEED) == 0) return physics2d_platform_unturned(n) != NULL;
    if (strcmp(c->requires[need], PHYSICS_TARGET_NEED) == 0) return false;
    if (strcmp(c->requires[need], PHYSICS_SETTINGS_NEED) == 0) return false;
    if (strcmp(c->requires[need], PHYSICS2D_TARGET_NEED) == 0) return false;
    if (strcmp(c->requires[need], PHYSICS2D_WEIGHT_NEED) == 0) return false;
    if (strcmp(c->requires[need], PHYSICS_ONLY_NEED) == 0 || strcmp(c->requires[need], PHYSICS2D_ONLY_NEED) == 0) return false;
    if (strcmp(c->requires[need], "Animator.Animated") == 0) return animator_lacks(n, c->requires[need]); // (unity_animators.inc)
    if (strcmp(c->requires[need], "Box3D.MeshCollider") == 0)
        return !purr_extra_owned(n, &mesh_collider_component) && !has_component(n, "Box3D.MeshCollider");
    if (strcmp(c->requires[need], "Chunks.Viewer") == 0)
        return !purr_extra_owned(n, &chunk_viewer_component) && !has_component(n, "Chunks.Viewer");
    if (strcmp(c->requires[need], PHYSICS_CAR_NEED) == 0) return !purr_extra_owned(n, &car_component);
    if (strcmp(c->requires[need], PHYSICS2D_CONTROLLER_NEED) == 0) return !purr_extra_owned(n, &controller_2d_component);
    if (strcmp(c->requires[need], AGENT_NEED) == 0) return !purr_extra_owned(n, &agent_component) && !has_component(n, AGENT_NEED);
    if (strcmp(c->requires[need], OBSTACLE_NEED) == 0) return !purr_extra_owned(n, &obstacle_component) && !has_component(n, OBSTACLE_NEED);
    if (strcmp(c->requires[need], LINK_NEED) == 0) return !has_component(n, "NavMeshLink") && !has_component(n, "OffMeshLink") && !has_component(n, LINK_NEED);
    if (strcmp(c->requires[need], TILEMAP_NEED) == 0) return !purr_extra_owned(n, &tilemap_component) && !has_component(n, TILEMAP_NEED);
    if (strcmp(c->requires[need], TILE_GRID_NEED) == 0) return !purr_extra_owned(n, &grid_component) && !has_component(n, TILE_GRID_NEED);
    return strcmp(c->requires[need], "Transform") != 0 && !has_component(n, c->requires[need]);
}

// Whether a class above another's need is the class under it's own too, and said there: the lowering lists what the
// class above's code needs for the class under it as well, since that code is lowered for it (a Harvester whose Unit
// reads the Rigidbody needs one itself), so an object missing it is told once, at the class its script is.
static bool needed_below(const owned *o, const char *need)
{
    for (int k = 0; o->as && k < o->as->require_count; k++) {
        if (strcmp(o->as->requires[k], need) == 0) return true;
    }
    return false;
}

static uint64_t identity_faults(const node *n, const owned *o)
{
    const char *face = NULL;
    uint64_t faults = (o->twice ? FAULT_TWICE : 0) | (o->unread ? FAULT_UNREAD : 0) | (both_with(n, o, &face) ? FAULT_BOTH : 0)
                      | (!o->as && keeps_nested(o->component) && n->parent ? FAULT_KEEP : 0); // Under the prefab's root
    for (int i = 0; i < o->component->require_count && i < FAULT_NEEDS; i++) {
        if (lacks(n, o->component, i) && !needed_below(o, o->component->requires[i])) faults |= 1ull << i;
    }
    return faults;
}

// The faults an instanced prefab's entities have as the prefab alone has them, which the prefab's own asset says at
// its objects: the file instancing it says only those it adds. `entity`: `n` is an entity there, as write_prefab has
// them (its one root whatever it holds, and under it the active objects that are entities, through those that aren't).
static void said_by_source(node *n, const bool entity)
{
    n->blocked = obstacle_blocks(n);
    for (int i = 0; entity && i < n->owned_count; i++) {
        owned *o = &n->owned[i];
        if (!o->removed && o->component->identity) o->said |= identity_faults(n, o);
    }
    for (int i = 0; i < n->child_count; i++) {
        if (in_match(n->children[i])) said_by_source(n->children[i], emitted_entity(n->children[i]));
    }
}

static bool expand(project *p, asset *file, int depth, node ***roots, int *root_count);
static bool expand_with_body(project *p, asset *file, int depth, char *prefetched, node ***roots, int *root_count);
static bool kept_checked(void); // (unity_kept.inc)
#include "unity_sources.inc"
static bool model_expanded(project *p, const asset *file, const yaml_file *f, asset *source,
                           const yaml_node *instance); // (unity_models.inc)
static void physics_read(struct expansion *x);
static void physics_car_read(owned *o, const yaml_node *body, const char *file);
static void physics2d_controller_read(owned *o, const yaml_node *body, const char *file);
static void animator_read(struct expansion *x); // The package's PurrAnimator (unity_animators.inc)
static void navmesh_read(struct expansion *x); // Unity's NavMeshSurface (unity_navmeshes.inc)
static void agent_read(owned *o, const yaml_node *body, const char *file); // ...the package's PurrNavMeshAgent
static void obstacle_read(owned *o, const yaml_node *body, const char *file); // ...Unity's NavMeshObstacle
static bool link_read(struct expansion *x, const yaml_document *d, int at); // ...and its links (unity_links.inc)
static const map_component *tilemap_component_of(int64_t class_id); // ...and its Tilemap and Grid (unity_tilemaps.inc)
static void animated_read(struct expansion *x, const yaml_document *d); // ...its Animator and Animation (unity_animated.inc)
static void physics2d_sprite_read(struct expansion *x, const yaml_document *d); // ...and its SpriteRenderer (unity_physics2d.inc)
static void purr_extras_read(struct expansion *x)
{
    const yaml_file *f = x->f;
    for (int i = 0; i < f->count; i++) {
        const yaml_document *d = &f->documents[i];
        if (!d->stripped && d->class_id == UNITY_NAVMESH_AGENT) {
            char unused[33];
            node *n = node_of(x, yaml_reference(yaml_get(d->body, "m_GameObject"), unused));
            if (n) n->unitys_agent = true;
        }
        if (!d->stripped && d->class_id == UNITY_NAVMESH_OBSTACLE && obstacles_asked) {
            char unused[33];
            node *n = node_of(x, yaml_reference(yaml_get(d->body, "m_GameObject"), unused));
            if (!n) continue;
            const int slot = owned_slot(n, &obstacle_component);
            n->owned[slot].removed = false;
            obstacle_read(&n->owned[slot], d->body, x->file->guid);
            add_id_indexed(x, n, x->file->guid, d->file_id, 3, &obstacle_component);
            continue;
        }
        if (!d->stripped && (d->class_id == UNITY_ANIMATOR || d->class_id == UNITY_ANIMATION)) animated_read(x, d);
        if (!d->stripped && d->class_id == UNITY_SPRITE_RENDERER) physics2d_sprite_read(x, d);
        const map_component *tiles = d->stripped ? NULL : tilemap_component_of(d->class_id);
        if (tiles) {
            char unused[33];
            node *n = node_of(x, yaml_reference(yaml_get(d->body, "m_GameObject"), unused));
            if (!n) continue;
            const int slot = owned_slot(n, tiles);
            n->owned[slot].removed = false;
            add_id_indexed(x, n, x->file->guid, d->file_id, 3, tiles);
            continue;
        }
        if (link_read(x, d, i) || d->stripped || d->class_id != UNITY_MONO_BEHAVIOUR) continue;
        char guid[33];
        yaml_reference(yaml_get(d->body, "m_Script"), guid);
        const map_component *comp = NULL;
        if (strcmp(guid, PURR_MESH_COLLIDER_GUID) == 0) comp = &mesh_collider_component;
        else if (strcmp(guid, PURR_CHUNK_VIEWER_GUID) == 0) comp = &chunk_viewer_component;
        else if (strcmp(guid, PURR_CAR_GUID) == 0) comp = &car_component;
        else if (strcmp(guid, PURR_CHARACTER_CONTROLLER_2D_GUID) == 0) comp = &controller_2d_component;
        else if (strcmp(guid, PURR_NAVMESH_AGENT_GUID) == 0) comp = &agent_component;
        else continue;
        char unused[33];
        node *n = node_of(x, yaml_reference(yaml_get(d->body, "m_GameObject"), unused));
        if (!n) continue;
        const int slot = owned_slot(n, comp);
        owned *o = &n->owned[slot];
        o->removed = false;
        flatten(o, "m_Enabled", yaml_get(d->body, "m_Enabled"));
        if (comp == &chunk_viewer_component) {
            flatten(o, "dimension", yaml_get(d->body, "dimension"));
            flatten(o, "radius", yaml_get(d->body, "radius"));
        }
        if (comp == &car_component) physics_car_read(o, d->body, x->file->guid);
        if (comp == &controller_2d_component) physics2d_controller_read(o, d->body, x->file->guid);
        if (comp == &agent_component) agent_read(o, d->body, x->file->guid);
        add_id_indexed(x, n, x->file->guid, d->file_id, 3, comp);
    }
}

// An instance's roots are consecutive in x.all. Record that range while expanding it so SceneRoots
// and additions to an instance never need a search through all the other instances.
typedef struct instance_roots {
    int64_t id;
    int first, count;
} instance_roots;

static instance_roots *instance_slot(instance_roots *table, const size_t mask, const int64_t id)
{
    uint64_t bits = (uint64_t)id;
    bits = (bits ^ (bits >> 33)) * UINT64_C(0xff51afd7ed558ccd);
    size_t i = (bits ^ (bits >> 33)) & mask;
    while (table[i].count && table[i].id != id) i = (i + 1) & mask;
    return &table[i];
}

static void take_root(node **out, int *count, node *n)
{
    if (!n || n->parent || n->ordered) return;
    n->ordered = true;
    out[(*count)++] = n;
}

static bool expand_with_body(project *p, asset *file, const int depth, char *prefetched, node ***roots, int *root_count)
{
    *roots = NULL;
    *root_count = 0;
    if (p->deepest < depth) p->deepest = depth;
    if (depth > DEPTH_MOST) {
        free(prefetched);
        if (p->quiet) return false;
        say_error_at(file->local, 0, 0, "prefabs here nest more than %d deep, or one contains itself", DEPTH_MOST);
        p->failed = true;
        return false;
    }
    const yaml_file *f = yaml_acquire_with_body(p, file, prefetched);
    if (!f) return false;
    expansion x = {p, file, f, NULL, 0, 0, NULL, 0, 0, {0}};
    // The file's own GameObjects, their Transforms
    int instance_count = 0;
    for (int i = 0; i < f->count; i++) {
        const yaml_document *d = &f->documents[i];
        if (d->class_id == UNITY_PREFAB_INSTANCE && !d->stripped) instance_count++;
        if (d->class_id != UNITY_GAME_OBJECT || d->stripped) continue;
        node *n = new_node();
        free(n->name);
        n->name = dup(yaml_text(d->body, "m_Name", "GameObject"));
        n->active = yaml_number(d->body, "m_IsActive", 1) != 0;
        n->tag = tag_named(p, yaml_text(d->body, "m_TagString", "Untagged"));
        n->layer = layer_number(yaml_number(d->body, "m_Layer", 0));
        add_id(n, file->guid, d->file_id, 0, NULL);
        add_top(&x, n);
    }
    for (int i = 0; i < f->count; i++) {
        const yaml_document *d = &f->documents[i];
        if (!is_transform(d) || d->stripped) continue;
        char unused[33];
        node *n = id_table_find(&x.ids, file->guid, yaml_reference(yaml_get(d->body, "m_GameObject"), unused), 0, 0);
        if (!n) continue;
        read_trs(n, d->body);
        n->rect = d->class_id == UNITY_RECT_TRANSFORM;
        add_id_indexed(&x, n, file->guid, d->file_id, 1, NULL);
    }
    // Its prefab instances, each expanded from its prefab with the instance's changes
    instance_roots *instances = NULL;
    size_t instance_mask = 0;
    for (int i = 0; i < f->count; i++) {
        const yaml_document *d = &f->documents[i];
        if (d->class_id != UNITY_PREFAB_INSTANCE || d->stripped) continue;
        char guid[33];
        yaml_reference(yaml_get(d->body, "m_SourcePrefab"), guid);
        asset *source = asset_of(p, guid);
        if (!source) {
            if (p->quiet) continue;
            say_error_at(file->local, 0, 0,
                         "this has an instance of a prefab that isn't in the project or its packages (GUID %s). Delete "
                         "the instance, or restore the prefab or its package", guid);
            p->failed = true;
            continue;
        }
        // A model's instance, expanded from the editor's export of its objects where it adds to them (unity_models.inc)
        if (is_model(source) && !model_expanded(p, file, f, source, d->body)) continue;
        node **inner;
        int inner_count;
        if (!expand_source(p, source, depth + 1, &inner, &inner_count)) continue;
        for (int k = 0; k < inner_count; k++) set_instance(inner[k], d->file_id);
        // What the instance's objects are in this file: Unity numbers each (instance ^ its ID in the prefab), so a
        // file instancing this one reaches objects nested in it by that
        for (int k = 0; k < inner_count; k++) add_instance_ids(inner[k], source->guid, file->guid, d->file_id);
        const yaml_node *mod = yaml_get(d->body, "m_Modification");
        const yaml_node *changes = yaml_get(mod, "m_Modifications");
        const yaml_node *removed = yaml_get(mod, "m_RemovedComponents");
        const yaml_node *gone = yaml_get(mod, "m_RemovedGameObjects");
        const bool has_mods = (changes && changes->kind == YAML_SEQ && changes->count > 0)
                              || (removed && removed->kind == YAML_SEQ && removed->count > 0)
                              || (gone && gone->kind == YAML_SEQ && gone->count > 0);
        if (has_mods && inner_count > 0) {
            id_table inner_ids = {0};
            for (int k = 0; k < inner_count; k++) id_table_add_tree(&inner_ids, inner[k]);
            for (int k = 0; changes && changes->kind == YAML_SEQ && k < changes->count; k++) {
                apply_modification(&x, &inner_ids, changes->items[k]);
            }
            for (int k = 0; removed && removed->kind == YAML_SEQ && k < removed->count; k++) {
                char g[33];
                const int64_t id = yaml_reference(removed->items[k], g);
                node *owner = NULL;
                const ident *component = id_table_find_id(&inner_ids, g, id, 3, 0, &owner);
                if (!component) component = id_table_find_id(&inner_ids, g, id, 4, 0, &owner);
                if (component && component->component) {
                    owner->owned[owned_slot(owner, component->component)].removed = true;
                    // ...with the classes above it that its script was the object's for
                    for (int j = 0; j < owner->owned_count; j++) {
                        if (owner->owned[j].as == component->component) owner->owned[j].removed = true;
                    }
                    continue;
                }
                node *n = id_table_find(&inner_ids, g, id, 2, 0);
                if (!n) continue;
                n->purr = false;
                resize_components(n, 0);
            }
            for (int k = 0; gone && gone->kind == YAML_SEQ && k < gone->count; k++) {
                char g[33];
                const int64_t id = yaml_reference(gone->items[k], g);
                node *n = id_table_find(&inner_ids, g, id, 0, 0);
                if (n) n->active = false, n->gone = true; // Gone, with what's under it
            }
            id_table_free(&inner_ids);
        }
        if (inner_count) {
            if (!instances) {
                size_t size = 8;
                while (size < (size_t)instance_count * 2) size *= 2;
                instances = grab(size * sizeof *instances);
                instance_mask = size - 1;
            }
            *instance_slot(instances, instance_mask, d->file_id) = (instance_roots){d->file_id, x.count, inner_count};
        }
        for (int k = 0; k < inner_count; k++) add_top(&x, inner[k]);
        free(inner);
    }
    // PurrEntity components: of the file's GameObjects, and those added to its instances' objects
    for (int i = 0; i < f->count; i++) {
        const yaml_document *d = &f->documents[i];
        if (!is_purr_entity(d)) continue;
        char unused[33];
        node *n = node_of(&x, yaml_reference(yaml_get(d->body, "m_GameObject"), unused));
        if (!n) continue;
        n->purr = true;
        resize_components(n, 0);
        const yaml_node *list = yaml_get(d->body, "components");
        for (int k = 0; list && list->kind == YAML_SEQ && k < list->count; k++) {
            set_component(n, k, yaml_text(list->items[k], "type", ""), yaml_text(list->items[k], "values", ""), false);
        }
        resize_refs(n, 0);
        const yaml_node *refs = yaml_get(d->body, "references");
        for (int k = 0; refs && refs->kind == YAML_SEQ && k < refs->count; k++) add_pending(&x, n, k, refs->items[k]);
        add_id_indexed(&x, n, file->guid, d->file_id, 2, NULL);
    }
    // Purr components of their own (dev.purrnet.cheetah.generated's): of the file's GameObjects, and those added to its instances'
    for (int i = 0; i < f->count; i++) {
        const yaml_document *d = &f->documents[i];
        if (d->class_id != UNITY_MONO_BEHAVIOUR || d->stripped) continue;
        char script[33];
        yaml_reference(yaml_get(d->body, "m_Script"), script);
        const map_component *c = component_of(p, script);
        if (!c) continue; // Unity's own, a game's, or a component the game no longer has
        char unused[33];
        node *n = node_of(&x, yaml_reference(yaml_get(d->body, "m_GameObject"), unused));
        if (!n) continue;
        // The class, then each above it: a Harvester's script holds its Unit's values too, under the same keys, and
        // they are Unit's component. A second of a class on one object (two scripts of it, or two classes under one,
        // or one under the other) is found before its values go over the first's.
        int depth_c = 0;
        for (const map_component *k = c; k && depth_c <= DEPTH_MOST; k = base_of(k), depth_c++) {
            bool second = false;
            for (int j = 0; k->identity && j < n->owned_count; j++) second |= n->owned[j].component == k && !n->owned[j].removed;
            read_component(&x, n, k, d->body);
            owned *o = &n->owned[owned_slot(n, k)];
            if (second) {
                o->twice = true;
                o->again = k == c ? NULL : c;
            } else {
                o->as = k == c ? NULL : c;
            }
        }
        script_read(n, c, d->body); // Saved disabled (unity_active.inc)
        add_id_indexed(&x, n, file->guid, d->file_id, 3, c);
    }
    physics_read(&x); // Unity's own physics components (unity_physics.inc)
    animator_read(&x); // ...and the package's PurrAnimator (unity_animators.inc)
    navmesh_read(&x); // ...and its NavMeshSurfaces, where the game's code asks them (unity_navmeshes.inc)
    purr_extras_read(&x); // ...and PurrMeshCollider / PurrChunkViewer
    // Parents: each own Transform's children in its order, then what went under an instance's objects
    for (int i = 0; i < f->count; i++) {
        const yaml_document *d = &f->documents[i];
        if (!is_transform(d) || d->stripped) continue;
        node *parent = node_of(&x, d->file_id);
        const yaml_node *children = yaml_get(d->body, "m_Children");
        for (int k = 0; parent && children && children->kind == YAML_SEQ && k < children->count; k++) {
            char unused[33];
            node *child = node_of(&x, yaml_reference(children->items[k], unused));
            if (child) add_child(parent, child);
        }
    }
    for (int i = 0; i < f->count; i++) {
        const yaml_document *d = &f->documents[i];
        char unused[33];
        if (is_transform(d) && !d->stripped) {
            const int64_t father = yaml_reference(yaml_get(d->body, "m_Father"), unused);
            const yaml_document *fd = father ? document(f, father) : NULL;
            if (fd && fd->stripped) {
                node *parent = node_of(&x, father);
                node *child = node_of(&x, d->file_id);
                if (parent && child) add_child(parent, child);
            }
        } else if (d->class_id == UNITY_PREFAB_INSTANCE && !d->stripped) {
            const int64_t father = yaml_reference(yaml_get(yaml_get(d->body, "m_Modification"), "m_TransformParent"), unused);
            const yaml_document *fd = father ? document(f, father) : NULL;
            if (!fd || !fd->stripped) continue;
            if (!instances) continue;
            const instance_roots *group = instance_slot(instances, instance_mask, d->file_id);
            node *parent = node_of(&x, father);
            for (int k = 0; parent && k < group->count; k++) add_child(parent, x.all[group->first + k]);
        }
    }
    // References, now every node of the file is there
    for (int i = 0; i < x.ref_count; i++) {
        pending *r = &x.refs[i];
        reference *to = r->component >= 0 ? &r->n->owned[r->component].refs[r->at] : &r->n->refs[r->at];
        memset(to, 0, sizeof *to);
        to->object = true;
        to->from = file;
        if (r->guid[0] && strcmp(r->guid, file->guid) != 0) {
            // An object of a prefab it instances, where the file has one; and the asset it's written as an object of,
            // which a field that holds a prefab names whether or not the file instances it too
            to->target = id_table_find_any(&x.ids, r->guid, r->file_id, 0, NULL);
            const ident *part = to->target ? id_table_find_id(&x.ids, r->guid, r->file_id, 3, 0, NULL) : NULL;
            to->part = part ? part->component : NULL;
            snprintf(to->guid, sizeof to->guid, "%s", r->guid);
            to->file_id = r->file_id;
        } else {
            to->target = node_of(&x, r->file_id);
            to->part = to->target ? component_named(&x, r->file_id) : NULL;
            const bool hides = r->component >= 0 && r->n->owned[r->component].component->hide_count;
            if (!to->target && hides) to->on = component_object(&x, r->file_id);
        }
    }
    free(x.refs);
    // The roots: a scene's in its order, else those with no parent in the file's order
    const yaml_node *order = NULL;
    for (int i = 0; i < f->count; i++) {
        if (f->documents[i].class_id == UNITY_SCENE_ROOTS) order = yaml_get(f->documents[i].body, "m_Roots");
    }
    node **out = grab(sizeof *out * (size_t)(x.count + 1));
    int out_count = 0;
    for (int k = 0; order && order->kind == YAML_SEQ && k < order->count; k++) {
        char unused[33];
        const int64_t id = yaml_reference(order->items[k], unused);
        const instance_roots *group = instances ? instance_slot(instances, instance_mask, id) : NULL;
        if (group && group->count) {
            for (int i = 0; i < group->count; i++) take_root(out, &out_count, x.all[group->first + i]);
        } else {
            const yaml_document *d = document(f, id);
            if (d && d->class_id != UNITY_PREFAB_INSTANCE) take_root(out, &out_count, node_of(&x, id));
        }
    }
    for (int k = 0; k < x.count; k++) take_root(out, &out_count, x.all[k]);
    for (int k = 0; k < out_count; k++) out[k]->ordered = false; // May be roots again in an outer prefab
    free(instances);
    id_table_free(&x.ids);
    free(x.all);
    // Scenes are never instanced by other assets, so release their YAML AST immediately to keep peak RSS low.
    yaml_release(p, file, ends_with(file->path, ".unity"));
    *roots = out;
    *root_count = out_count;
    return true;
}

static bool expand(project *p, asset *file, const int depth, node ***roots, int *root_count)
{
    return expand_with_body(p, file, depth, NULL, roots, root_count);
}

// What a field that names a prefab needs of the prefab's root, kept with the asset from its expansion: the components
// the root has, and what its objects are numbered in the prefab's own file. A prefab has one root.
static void keep_root(asset *a, node **roots, const int count)
{
    if (a->root) return;
    a->root = -1;
    if (count != 1) return;
    const node *n = roots[0];
    a->root = 1;
    const char *colliders[COLLIDER_NAMES];
    const int collider_count = colliders_had(n, colliders);
    a->root_has = grab(sizeof *a->root_has * (size_t)(n->owned_count + n->component_count + collider_count + 1));
    for (int i = 0; i < n->owned_count; i++) {
        if (!n->owned[i].removed) a->root_has[a->root_has_count++] = dup(n->owned[i].component->name);
    }
    for (int i = 0; i < n->component_count; i++) a->root_has[a->root_has_count++] = dup(n->components[i].type);
    for (int i = 0; i < collider_count; i++) a->root_has[a->root_has_count++] = dup(colliders[i]);
    a->root_ids = grab(sizeof *a->root_ids * (size_t)(n->id_count + 1));
    for (int i = 0; i < n->id_count; i++) {
        if (n->ids[i].what != 4 && strcmp(n->ids[i].guid, a->guid) == 0) a->root_ids[a->root_id_count++] = n->ids[i].file_id;
    }
}

// Whether a prefab asset has a root, with what keep_root keeps of it: from the asset's own turn where it has had it
// (unity_assets_read), else expanded here, where what is wrong with the asset is left for its turn to say.
static bool prefab_root(project *p, asset *a)
{
    if (!a->root) {
        const bool quiet = p->quiet;
        p->quiet = true;
        node **roots;
        int count;
        if (expand(p, a, 0, &roots, &count)) {
            keep_root(a, roots, count);
            for (int k = 0; k < count; k++) free_node(roots[k]);
            free(roots);
        } else {
            a->root = -1;
        }
        p->quiet = quiet;
    }
    return a->root == 1;
}

// ---------------------------------------------------------------------------
// The Purr prefab

static bool purr_keyword(const char *s)
{
    static const char *const words[] = {"this", "entity", "prefab", "scene", "true", "false", "null", "default", "var", "mut",
                                        "local", "if", "else", "for", "foreach", "while", "return", "namespace", "using",
                                        "component", "singleton", "system", "view", "event", "command", "input", NULL};
    for (int i = 0; words[i]; i++) {
        if (strcmp(s, words[i]) == 0) return true;
    }
    return false;
}

// A GameObject's name as an entity's: letters, digits and _, not starting with a digit nor a keyword. The package's
// PurrPaths does the same, to find each entity's GameObject.
static char *entity_name(const char *name)
{
    const size_t n = strlen(name);
    char *out = grab(n + 3);
    size_t k = 0;
    if (!n || (name[0] >= '0' && name[0] <= '9')) out[k++] = '_';
    for (size_t i = 0; i < n; i++) {
        const char c = name[i];
        out[k++] = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ? c : '_';
    }
    out[k] = '\0';
    if (purr_keyword(out)) out[k++] = '_';
    return out;
}

typedef struct trs {
    double pos[3], rot[4], scale[3];
} trs;

static trs trs_of(const node *n)
{
    trs t;
    memcpy(t.pos, n->pos, sizeof t.pos);
    memcpy(t.rot, n->rot, sizeof t.rot);
    memcpy(t.scale, n->scale, sizeof t.scale);
    return t;
}

static void rotate(const double q[4], const double v[3], double out[3])
{
    // v + 2 * cross(q.xyz, cross(q.xyz, v) + q.w * v)
    const double cx = q[1] * v[2] - q[2] * v[1] + q[3] * v[0];
    const double cy = q[2] * v[0] - q[0] * v[2] + q[3] * v[1];
    const double cz = q[0] * v[1] - q[1] * v[0] + q[3] * v[2];
    out[0] = v[0] + 2 * (q[1] * cz - q[2] * cy);
    out[1] = v[1] + 2 * (q[2] * cx - q[0] * cz);
    out[2] = v[2] + 2 * (q[0] * cy - q[1] * cx);
}

// `child` placed under `parent`: a GameObject that's no entity passes its placement on to the entities under it.
// A turn under what is scaled by `scale`, as Unity has it (Transform.rotation): an axis that's flipped mirrors it
static void mirrored(const double scale[3], double turn[4])
{
    for (int i = 0; i < 3; i++) {
        if (scale[(i + 1) % 3] * scale[(i + 2) % 3] < 0) turn[i] = -turn[i];
    }
}

static trs compose(const trs parent, trs child)
{
    trs t;
    mirrored(parent.scale, child.rot);
    const double scaled[3] = {parent.scale[0] * child.pos[0], parent.scale[1] * child.pos[1], parent.scale[2] * child.pos[2]};
    double turned[3];
    rotate(parent.rot, scaled, turned);
    for (int i = 0; i < 3; i++) {
        t.pos[i] = parent.pos[i] + turned[i];
        t.scale[i] = parent.scale[i] * child.scale[i];
    }
    const double *a = parent.rot, *b = child.rot;
    t.rot[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    t.rot[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    t.rot[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    t.rot[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    return t;
}

static void number(text *t, double v)
{
    if (!isfinite(v)) v = 0;
    if (v == 0) v = 0; // No -0
    char s[64];
    snprintf(s, sizeof s, "%.9g", v);
    puts_(t, s);
}

// What PurrGame.<Name> calls the game's type <Name>: an alias can't have its target's name
static const char *shared_alias(const char *name)
{
    return strcmp(name, "Type") == 0 ? "Named" : "Type";
}

typedef struct emitter {
    project *p;
    const asset *file;
    node *root;
    text out;
    int asset;  // Its number in the map
    text nodes; // The map's nodes: each entity's GameObject, by its path, as JSON strings
    int node_count;
    const map_field *field; // The field of an own component being written, as an error names it
    const char *folders;    // The asset's, as its namespace has them: what its text finds a plain name from
    bool scene;
    bool row; // A data type's row is being written, `root` its asset (write_rows)
    const char *start; // What the value being written starts with (map_field.starts), NULL for zeros
    text carried; // The numbers of a scene's nodes that can outlive it (carried)
    text plain, plain_places, plain_reached; // Those of the plain ones that are entities, where each is, and the ones code can name (unity_plain.inc)
    text numbered; // Each node's key and name, as [Numbered] has a thing's parts (node_numbered)
    size_t line;   // ...and where its last line began
} emitter;

static char *written_name(const emitter *e, const char *name);

static void put_json(text *t, const char *s)
{
    puts_(t, "\"");
    for (const char *c = s; *c; c++) {
        if (*c == '"' || *c == '\\') {
            put(t, "\\", 1);
            put(t, c, 1);
        } else if ((unsigned char)*c < 0x20) {
            putf(t, "\\u%04x", (unsigned)(unsigned char)*c);
        } else {
            put(t, c, 1);
        }
    }
    puts_(t, "\"");
}

// `n`'s GameObject from the asset's: names from its root, "Arm#1" for a second Arm under one parent. A name's own
// '/', '#' and '\' have a '\' before them, so "A#1" named so is "A\#1", and "A/B" one name "A\/B".
static void game_object_path(const emitter *e, const node *n, text *out)
{
    if (!n || n == e->root) return;
    game_object_path(e, n->parent, out);
    if (out->n) puts_(out, "/");
    for (const char *c = n->name; *c; c++) {
        if (*c == '/' || *c == '#' || *c == '\\') put(out, "\\", 1);
        put(out, c, 1);
    }
    if (n->same_name_before) putf(out, "#%d", n->same_name_before);
}

// An object as an error says which it is: its name, then in parentheses its path from its asset as unity.json's nodes
// have it (game_object_path: "" for a prefab's root), a JSON string. An asset's errors begin with the asset's path
// from the project's folder, so the two are what Unity's Console can select the object by. A data type's row is its
// asset's name alone, which the file's path and the name select. malloc'd.
static char *object_said(const emitter *e, const node *n)
{
    if (e->row) return dup(n->name);
    text path = {0}, said = {0};
    puts_(&path, "");
    game_object_path(e, n, &path);
    puts_(&said, n->name);
    puts_(&said, " (");
    put_json(&said, path.s);
    puts_(&said, ")");
    free(path.s);
    return said.s;
}

// An error's way to give an object the component `name`, where that's a simulated class no object can have (one that
// isn't the class its file is named after: find_scripts): why not, and where the class goes, in place of `fix`.
static void never_on_an_object(const project *p, const char *name, text *fix)
{
    for (int i = 0; i < p->component_count; i++) {
        const map_component *c = &p->components[i];
        if (!c->unplaced || strcmp(c->name, name) != 0) continue;
        fix->n = 0;
        char *outer = outer_class(c);
        if (outer) {
            putf(fix, ". %s is inside another class, %s, so Unity can't add it to objects. Move %s to its own file, named "
                      "after it", name, outer, name);
        } else {
            putf(fix, ". %s is in %s, which isn't named after it, so Unity can't add it to objects. Move %s to its own "
                      "file, named after it", name, c->file, name);
        }
        free(outer);
        return;
    }
}

// The field an error names: the component's, as the game's code has it
static void field_said(const emitter *e, const owned *o, const char *path, text *out)
{
    puts_(out, o->component->name);
    puts_(out, ".");
    puts_(out, e->field ? e->field->name : path);
}

// Whether `n` is an entity of the text being written: one with a name there, or a prefab's own root, which has none
static bool entity_here(const emitter *e, const node *n)
{
    return n->emitted || n == e->root;
}

// A path from the prefab's root to `n`, as authored values name entities, or NULL for none.
static char *path_to(const emitter *e, const node *n)
{
    if (!n || !n->emitted || n == e->root) return NULL;
    char *parts[DEPTH_MOST * 8];
    int count = 0;
    for (const node *at = n; at && at != e->root && count < (int)(sizeof parts / sizeof parts[0]); at = at->parent) {
        if (at->emitted) parts[count++] = at->emitted;
    }
    text t = {0};
    puts_(&t, "");
    for (int i = count - 1; i >= 0; i--) {
        if (t.n) puts_(&t, ".");
        puts_(&t, parts[i]);
    }
    return t.s;
}

static void indent(text *t, const int depth);

// What a reference names, as an entity field's value: `this`, an entity's path, or `default`. An error says whose it
// is: `who`, an own component's field at its object, or the object's `k`th reference where its PurrEntity has it.
static void put_reference(emitter *e, const node *n, const reference *r, const long k, const char *who, text *t)
{
    text numbered = {0};
    if (!who) {
        putf(&numbered, "%s's reference @%ld", n->name, k);
        who = numbered.s;
    }
    if (!r || !r->object) {
        puts_(t, "default");
    } else if (r->target == n) {
        puts_(t, "this");
    } else if (r->target && r->target == e->root) {
        // The asset's own entity from an object under it: the root of the prefab whose text this is, which a path
        // starts under and so can't name
        puts_(t, "this.root");
    } else if (r->target && r->target->emitted) {
        char *path = path_to(e, r->target);
        puts_(t, path ? path : "default");
        free(path);
    } else if (r->target) {
        // An object a field is set to is an entity, on or off (unity_referenced.inc), but for one the prefab's instance
        // took away, itself or with one above it
        const node *out = r->target;
        while (out->parent && out->parent != e->root && !out->gone) out = out->parent;
        text why = {0};
        if (out != r->target) putf(&why, "under %s, which is ", out->name);
        say_error_at(e->file->local, 0, 0,
                     "%s is set to %s, which is %sremoved from its prefab instance, so it isn't in the "
                     "simulation. Restore it, or set the field to another object", who, r->target->name, why.s ? why.s : "");
        free(why.s);
        e->p->failed = true;
        puts_(t, "default");
    } else {
        const asset *named = asset_of(e->p, r->guid);
        if (named && ends_with(named->path, ".prefab")) {
            // A prefab where the game's code takes an entity: the field isn't one its lines make entities from
            say_error_at(e->file->local, 0, 0,
                         "%s is set to the prefab %s, but the code never instantiates it. Set it to an object in "
                         "this %s, or use `Instantiate(field)` in the code", who, named->local,
                         e->scene ? "scene" : "prefab");
        } else {
            say_error_at(e->file->local, 0, 0,
                         "%s is set to an asset (%s%s). Simulated fields can only reference objects and "
                         "prefabs", who, named ? "" : "GUID ",
                    named ? named->local : r->guid);
        }
        e->p->failed = true;
        puts_(t, "default");
    }
    free(numbered.s);
}

// A component's values with each `@k` (its PurrEntity's kth reference) as what it names.
static char *resolve_values(emitter *e, const node *n, const char *values)
{
    text t = {0};
    puts_(&t, "");
    char quote = 0;
    for (const char *c = values; *c; c++) {
        if (quote) {
            put(&t, c, 1);
            if (*c == '\\' && c[1]) put(&t, ++c, 1);
            else if (*c == quote) quote = 0;
            continue;
        }
        if (*c == '"' || *c == '\'') quote = *c;
        if (*c != '@' || !(c[1] >= '0' && c[1] <= '9')) {
            put(&t, c, 1);
            continue;
        }
        char *end = NULL;
        const long k = strtol(c + 1, &end, 10);
        c = end - 1;
        put_reference(e, n, k >= 0 && k < n->ref_count ? &n->refs[k] : NULL, k, NULL, &t);
    }
    return t.s;
}

// An integer as Purr reads it as an int, or as a long: the lowest of each is its bits, as Purr's `-2147483648` is the
// long 2147483648 made negative.
static const char *integer_said(const char *v)
{
    return strcmp(v, "-2147483648") == 0 ? "0x80000000" : strcmp(v, "-9223372036854775808") == 0 ? "0x8000000000000000" : v;
}

// A number Unity saved as `Infinity` is the largest float, as `Mathf.Infinity` is in the simulation's code: a field that
// starts at infinity is one value in an entity spawned by code and in one baked. False for any other.
static bool put_infinity(text *t, double d)
{
    if (isinf(d)) puts_(t, d > 0 ? "3.4028235E+38" : "-3.4028235E+38");
    return isinf(d);
}

// A number Unity wrote, as Purr writes it: an integer as itself (integer_said), else as `number` does; false for none.
static bool put_number(text *t, const char *v)
{
    if (!v || !*v) return false;
    const char *c = v + (*v == '-');
    bool integer = *c != '\0';
    for (; *c; c++) integer = integer && *c >= '0' && *c <= '9';
    if (integer) {
        puts_(t, integer_said(v));
        return true;
    }
    char *end = NULL;
    const double d = strtod(v, &end);
    if (end == v) return false;
    if (!put_infinity(t, d)) number(t, d);
    return true;
}

// A double Unity wrote, as Purr reads the same one back: its 17 digits and the `d` of a double's literal, without
// which Purr reads a float's; false for none.
static bool put_double(text *t, const char *v)
{
    char *end = NULL;
    double d = v ? strtod(v, &end) : 0;
    if (!v || end == v) return false;
    if (put_infinity(t, d)) return true;
    if (isnan(d) || d == 0) d = 0; // No -0
    char s[64];
    snprintf(s, sizeof s, "%.17gd", d);
    puts_(t, s);
    return true;
}

static void put_string(text *t, const char *v)
{
    puts_(t, "\"");
    for (const char *c = v; *c; c++) {
        if (*c == '"' || *c == '\\') {
            put(t, "\\", 1);
            put(t, c, 1);
        } else if (*c == '\n') {
            puts_(t, "\\n");
        } else if (*c != '\r') {
            put(t, c, 1);
        }
    }
    puts_(t, "\"");
}

// A char's code point as Purr's literal: the character between quotes, escaped where it has to be.
static void put_char(text *t, const long c)
{
    static const struct { long c; const char *text; } escapes[] = {
        {'\'', "'\\''"}, {'\\', "'\\\\'"}, {'\n', "'\\n'"}, {'\r', "'\\r'"}, {'\t', "'\\t'"}, {0, "'\\0'"},
    };
    for (size_t i = 0; i < sizeof escapes / sizeof escapes[0]; i++) {
        if (escapes[i].c == c) {
            puts_(t, escapes[i].text);
            return;
        }
    }
    if (c < 0x20 || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) {
        putf(t, "char(%ld)", c); // No character, or one a literal doesn't take as itself
        return;
    }
    char utf8[5] = {0};
    if (c < 0x80) utf8[0] = (char)c;
    else if (c < 0x800) {
        utf8[0] = (char)(0xC0 | (c >> 6));
        utf8[1] = (char)(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        utf8[0] = (char)(0xE0 | (c >> 12));
        utf8[1] = (char)(0x80 | ((c >> 6) & 0x3F));
        utf8[2] = (char)(0x80 | (c & 0x3F));
    } else {
        utf8[0] = (char)(0xF0 | (c >> 18));
        utf8[1] = (char)(0x80 | ((c >> 12) & 0x3F));
        utf8[2] = (char)(0x80 | ((c >> 6) & 0x3F));
        utf8[3] = (char)(0x80 | (c & 0x3F));
    }
    putf(t, "'%s'", utf8);
}

// A literal Unity wrote as a map of numbers at `path` (cs_values), as Purr's constructor of it: `Rect(1, 2, 3, 4.5)`,
// `float2x2(float2(0, 10), float2(1, 11))`. A number Unity hasn't is 0; false where it has none of them.
static bool put_cs_value(const owned *o, const cs_value *value, const char *path, text *t)
{
    char inner[512];
    text numbers = {0};
    puts_(&numbers, "");
    bool any = false;
    if (value->group) putf(&numbers, "%s(", value->group);
    for (const char *key = value->keys; *key;) {
        const size_t n = strcspn(key, " |");
        snprintf(inner, sizeof inner, "%s.%.*s", path, (int)n, key);
        const char *v = get_flat(o, inner);
        any = any || v;
        if (!(value->doubles ? put_double(&numbers, v) : put_number(&numbers, v))) puts_(&numbers, value->doubles ? "0d" : "0");
        key += n;
        if (*key == '|') putf(&numbers, "), %s(", value->group);
        else if (*key == ' ') puts_(&numbers, ", ");
        if (*key) key++;
    }
    if (value->group) puts_(&numbers, ")");
    if (any) putf(t, "%s(%s)", value->purr, numbers.s);
    free(numbers.s);
    return any;
}

// ---------------------------------------------------------------------------
// The game's data: its ScriptableObject assets, each a row of its class's data type (unity_assets.h)

static int compare_rows(const void *a, const void *b)
{
    const map_row *x = a, *y = b;
    const int by_file = strcmp(x->guid, y->guid);
    return by_file ? by_file : (x->file_id > y->file_id) - (x->file_id < y->file_id);
}

// The data type a class's rows are of, in project's data: itself, or the root of those it extends
static int data_class_row(const project *p, const int type)
{
    for (int i = 0; p->data[type].family && i < p->data_count; i++) {
        if (strcmp(p->data[i].name, p->data[type].family) == 0) return i;
    }
    return type;
}

// The class whose assets a field of a data type's shape takes: the one its C# type says (`cs`), or the type's own. -1 for none
static int data_taken(const project *p, const map_shape *s)
{
    int named = -1;
    for (int i = 0; i < p->data_count; i++) {
        if (s->cs && p->data[i].class_name && strcmp(p->data[i].class_name, s->cs) == 0) return i;
        if (strcmp(p->data[i].name, s->type) == 0) named = i;
    }
    return named;
}

// Whether an asset of the class `type` is one of `taken`: that class's, or of one under it
static bool data_under(const project *p, const int type, const int taken)
{
    if (type == taken) return true;
    const map_component *a = &p->data[type], *b = &p->data[taken];
    return a->family && b->family && strcmp(a->family, b->family) == 0 && a->number >= b->number && a->number <= b->last;
}

// The row Unity's reference (guid, file_id) is, or NULL
static const map_row *row_at(const project *p, const char *guid, const int64_t file_id)
{
    if (!p->row_count) return NULL;
    map_row key;
    memset(&key, 0, sizeof key);
    snprintf(key.guid, sizeof key.guid, "%s", guid);
    key.file_id = file_id;
    return bsearch(&key, p->rows, (size_t)p->row_count, sizeof *p->rows, compare_rows);
}

// Whether a file's text names a data type's script, before its YAML is read
static bool names_data_script(const project *p, const char *body)
{
    for (const char *at = body; (at = strstr(at, "guid: ")) != NULL; at += 6) {
        char guid[33];
        int n = 0;
        while (n < 32 && ((at[6 + n] >= '0' && at[6 + n] <= '9') || (at[6 + n] >= 'a' && at[6 + n] <= 'f'))) {
            guid[n] = at[6 + n];
            n++;
        }
        guid[n] = '\0';
        if (n == 32 && data_of_script(p, guid) >= 0) return true;
    }
    return false;
}

// A row's name in Purr: its asset's, made a name as an entity's is (entity_name), and none of Purr's words. malloc'd.
static char *row_name(const char *unity)
{
    char *name = entity_name(unity);
    if (!lex_is_keyword(str_from(name))) return name;
    text t = {0};
    putf(&t, "%s_", name);
    free(name);
    return t.s;
}

// Whether a row of `data` before this one has `name`: rows' places in `taken`, by their names' hashes
static bool row_named(const project *p, const int *taken, const uint32_t mask, const int data, const char *name)
{
    for (uint32_t at = (path_hash(name) ^ (uint32_t)data * 0x9E3779B1u) & mask; taken[at] >= 0; at = (at + 1) & mask) {
        const map_row *r = &p->rows[taken[at]];
        if (r->data == data && strcmp(r->name, name) == 0) return true;
    }
    return false;
}

// Each row's name, in the rows' order: its asset's (row_name), with _2, _3 and on after it where an earlier row of its
// type has that one, so a name is its type's alone and the same on every machine.
static void name_rows(project *p)
{
    uint32_t size = 16;
    while (size < (uint32_t)p->row_count * 2) size *= 2;
    int *taken = grab(sizeof *taken * size);
    for (uint32_t i = 0; i < size; i++) taken[i] = -1;
    for (int i = 0; i < p->row_count; i++) {
        map_row *r = &p->rows[i];
        char *base = row_name(r->unity);
        r->name = dup(base);
        for (int k = 2; row_named(p, taken, size - 1, r->data, r->name); k++) {
            free(r->name);
            text t = {0};
            putf(&t, "%s_%d", base, k);
            r->name = t.s;
        }
        free(base);
        uint32_t at = (path_hash(r->name) ^ (uint32_t)r->data * 0x9E3779B1u) & (size - 1);
        while (taken[at] >= 0) at = (at + 1) & (size - 1);
        taken[at] = i;
    }
    free(taken);
}

typedef struct row_bodies {
    const project *p;
    char **bodies; // By the asset's place: the text of a file that names a data type's script, or NULL
} row_bodies;

static void read_row_bodies(void *user)
{
    const file_lane *lane = user;
    const row_bodies *r = lane->user;
    const asset_group *bake = &r->p->groups[META_BAKE];
    for (int i = lane->first; i < bake->count; i += lane->stride) {
        if (!ends_with(bake->items[i].path, ".asset")) continue;
        size_t size = 0;
        char *body = disk_read_noted(bake->items[i].path, &size);
        if (body && names_data_script(r->p, body)) r->bodies[i] = body;
        else free(body);
    }
}

// Every asset of a data type in the project's Assets folder: each object of a .asset file whose script is a data
// type's (the file's asset, and any beside it in the file), sorted by its file's GUID and then its ID there, the same
// order on every machine; and each one's name. A file whose text names no data type's script isn't read as YAML.
static void read_rows(project *p)
{
    if (!p->data_count) return;
    int capacity = 0;
    const row_bodies read = {p, grab(sizeof *read.bodies * ((size_t)p->groups[META_BAKE].count + 1))};
    for (int i = 0; i < p->groups[META_BAKE].count; i++) {
        const char *path = p->groups[META_BAKE].items[i].path;
        if (ends_with(path, ".asset")) disk_note(path);
    }
    read_in_parallel(p->groups[META_BAKE].count, read_row_bodies, (void *)&read);
    for (int i = 0; i < p->groups[META_BAKE].count; i++) {
        asset *a = &p->groups[META_BAKE].items[i];
        if (!read.bodies[i]) continue;
        const yaml_file *f = yaml_acquire_with_body(p, a, read.bodies[i]);
        bool added = false;
        for (int k = 0; f && k < f->count; k++) {
            const yaml_document *d = &f->documents[k];
            if (d->class_id != UNITY_MONO_BEHAVIOUR || d->stripped) continue;
            char script[33];
            yaml_reference(yaml_get(d->body, "m_Script"), script);
            const int type = data_of_script(p, script);
            if (type < 0) continue;
            grow((void **)&p->rows, &capacity, p->row_count, sizeof *p->rows);
            map_row *r = &p->rows[p->row_count++];
            memset(r, 0, sizeof *r);
            memcpy(r->guid, a->guid, sizeof r->guid);
            r->file_id = d->file_id;
            r->type = type;
            r->data = data_class_row(p, type);
            r->item = i;
            r->unity = dup(yaml_text(d->body, "m_Name", ""));
            r->body = d->body;
            added = true;
        }
        // Keep `a->yaml` pinned while rows reference its nodes; release immediately if no matching rows.
        if (f && !added) yaml_release(p, a, true);
    }
    free(read.bodies);
    if (p->row_count) qsort(p->rows, (size_t)p->row_count, sizeof *p->rows, compare_rows);
    name_rows(p);
}

// A field that names an asset of a data type (a ScriptableObject of the game's), as its value: the asset's row,
// `Type.Row`; nothing named is `default`, no row. What it names has to be a row of the field's type, so each of these
// is an error that says the field and what Unity has in it: an object of the prefab or scene itself, which is no
// asset; an asset outside the project's Assets folder, whose rows the build doesn't read; an asset of another class
// (the field's type changed since the file was saved); an asset the build has no row of.
static bool tile_put(emitter *e, const node *n, const owned *o, const map_shape *s, const char *path, const reference *r, text *t); // (unity_tilemaps.inc)
static char *tile_row_of(const char *guid, int64_t id);
static bool put_row(emitter *e, const node *n, const owned *o, const map_shape *s, const char *path, const char *v, text *t)
{
    const long k = v[0] == '@' ? strtol(v + 1, NULL, 10) : -1;
    const reference *r = k >= 0 && k < o->ref_count ? &o->refs[k] : NULL;
    if (!r || !r->object) {
        puts_(t, "default");
        return true;
    }
    if (strcmp(s->type, "Tiles.Tile") == 0) return tile_put(e, n, o, s, path, r, t);
    const map_row *row = r->guid[0] ? row_at(e->p, r->guid, r->file_id) : NULL;
    const int taken = data_taken(e->p, s);
    const char *wanted = taken >= 0 ? e->p->data[taken].name : s->type; // (as an error names it)
    if (row && taken >= 0 && data_under(e->p, row->type, taken)) {
        char *type = written_name(e, s->type);
        putf(t, "%s.%s", type, row->name);
        free(type);
        return true;
    }
    char *object = object_said(e, n);
    text field = {0};
    field_said(e, o, path, &field);
    const asset *named = r->guid[0] ? asset_of(e->p, r->guid) : NULL;
    if (!r->guid[0]) {
        say_error_at(e->file->local, 0, 0, "%s's %s is set to %s in this %s, but it needs an asset. Set it to a %s from the "
                     "Project window", object, field.s,
                r->target ? r->target->name : "a deleted object", e->scene ? "scene" : "prefab", wanted);
    } else if (row) {
        say_error_at(e->file->local, 0, 0, "%s's %s is set to %s, which is a %s. Set it to a %s asset", object,
                field.s, named ? named->local : r->guid, e->p->data[row->type].name, wanted);
    } else if (!named) {
        say_error_at(e->file->local, 0, 0,
                     "%s's %s is set to an asset that isn't in the project's Assets folder (GUID %s). Set it "
                     "to a %s asset in Assets", object, field.s, r->guid, wanted);
    } else if (named->packaged) {
        say_error_at(e->file->local, 0, 0,
                     "%s's %s is set to %s, but the match only has the data assets in the project's Assets folder. Set it "
                     "to a %s asset in Assets, like a copy of this one", object, field.s, named->local, wanted);
    } else {
        say_error_at(e->file->local, 0, 0,
                     "%s's %s is set to %s, which isn't a %s asset saved as text in a .asset file. Set it to a "
                     "%s asset", object, field.s, named->local, wanted, wanted);
    }
    e->p->failed = true;
    free(field.s);
    free(object);
    puts_(t, "default");
    return true;
}

static bool put_form(emitter *e, const node *n, const owned *o, const map_shape *s, const char *path, text *t);
static bool put_collider(const emitter *e, const node *n, const map_component *part, text *t);
static bool put_link(const emitter *e, const node *n, const map_component *part, text *t); // ...and one of its links (unity_links.inc)
static bool put_material2d(emitter *e, const node *n, const owned *o, const map_shape *s, const char *path, const char *v,
                           text *t);
static char *asset_folders(const char *path);
static char *asset_name(const char *path);
static void packaged_field(project *p, asset *a); // (unity_packaged.inc)

#include "unity_curves.inc"
#include "unity_effects.inc"
#include "unity_listeners.inc"
#include "unity_wired.inc"

// A simulated class's field that holds a prefab (the game's code makes entities from it: `Instantiate(enemyPrefab)`),
// as its value: the prefab Unity's reference names, by its whole Purr name (UnityEngine.Prefabs.Enemies.Wolf), which
// is the one its own text declares (write_prefab); nothing referenced is `default`, no prefab. The Inspector has to
// agree with the code, and what it names has to be a prefab the simulation makes entities from, so each of these is an
// error that says the field, what Unity has in it and where the code makes an entity from it:
//   an object of the file itself, which the code would read as an entity and the lines hand to Instantiate;
//   an asset that isn't a prefab, or isn't in the project or its packages;
//   a prefab none of whose objects is an entity: an effect, which the simulation doesn't make;
//   an object inside a prefab, which Unity would copy alone, where the simulation makes a prefab whole;
//   a prefab whose root hasn't the class or the component the field's C# type is (`s->of`).
static bool put_prefab(emitter *e, const node *n, const owned *o, const map_shape *s, const char *path, const char *v, text *t)
{
    const long k = v[0] == '@' ? strtol(v + 1, NULL, 10) : -1;
    const reference *r = k >= 0 && k < o->ref_count ? &o->refs[k] : NULL;
    if (!r || !r->object) {
        puts_(t, "default");
        return true;
    }
    if (put_either(e, r, t)) // A field the Inspector decides, holding an effect: its mark (unity_effects.inc)
        return true;
    char *object = object_said(e, n);
    text field = {0}, makes = {0};
    field_said(e, o, path, &field);
    // Where the code makes an entity from the field: a field of a struct or a list's element has no line of its own
    puts_(&makes, "but the code instantiates that field");
    if (e->field && e->field->spawned) putf(&makes, " (%s:%d)", e->field->spawned, e->field->spawned_line);
    asset *named = r->guid[0] ? asset_of(e->p, r->guid) : NULL;
    bool found = false;
    if (!r->guid[0]) {
        const char *target = r->target ? r->target->name : "a deleted object";
        say_error_at(e->file->local, 0, 0,
                     "%s's %s is set to %s in this %s, %s. Set it to a prefab from the Project window", object, field.s,
                     target, e->scene ? "scene" : "prefab", makes.s);
    } else if (!named) {
        say_error_at(e->file->local, 0, 0,
                     "%s's %s is set to an asset that isn't in the project or its packages (GUID %s), %s. Set it to a "
                     "prefab in the project", object, field.s, r->guid, makes.s);
    } else if (!ends_with(named->path, ".prefab")) {
        say_error_at(e->file->local, 0, 0,
                     "%s's %s is set to %s, which isn't a prefab, %s. Set it to a prefab whose root has a "
                     "simulated class", object, field.s, named->local, makes.s);
    } else if (!relevant(e->p, named)) {
        say_error_at(e->file->local, 0, 0,
                     "%s's %s is set to the prefab %s, which has no simulated class, %s. Add one to the "
                     "prefab's root. For a visual effect, use a GameObject field in a `partial` class and don't keep "
                     "the result: `Instantiate(hitEffect, transform.position, Quaternion.identity);`", object, field.s,
                     named->local, makes.s);
    } else if (!prefab_root(e->p, named)) {
        say_error_at(e->file->local, 0, 0,
                     "%s's %s is set to the prefab %s, which has no single root object, %s. For a Prefab Variant, use Unpack Completely on an instance "
                     "and save it as a new regular prefab. Assign the new prefab to the field", object, field.s,
                     named->local, makes.s);
    } else {
        // The root by any of its objects (its GameObject, its Transform, a component), or the prefab by the ID Unity
        // names a whole prefab by, as an instance's m_SourcePrefab does
        bool root = r->file_id == UNITY_PREFAB_ITSELF, has = !s->of;
        for (int i = 0; i < named->root_id_count; i++) root |= named->root_ids[i] == r->file_id;
        // (a PurrRigidbody's or a PurrCharacterController's is the one it is read as: purr_twins)
        const char *of = s->of && purr_twin_named(s->of) ? purr_twin_named(s->of) : s->of;
        for (int i = 0; i < named->root_has_count; i++) has |= of && strcmp(named->root_has[i], of) == 0;
        if (!root) {
            say_error_at(e->file->local, 0, 0,
                         "%s's %s is set to an object inside the prefab %s, %s. Set it to the prefab's root, or "
                         "make that object its own prefab", object, field.s, named->local, makes.s);
        } else if (!has) {
            text fix = {0};
            putf(&fix, ". Add %s to the root of %s, or set the field to another prefab", s->of, named->local);
            never_on_an_object(e->p, s->of, &fix);
            say_error_at(e->file->local, 0, 0, "%s's %s is set to the prefab %s, whose root has no %s%s", object,
                    field.s, named->local, s->of, fix.s);
            free(fix.s);
        } else {
            found = true;
        }
    }
    free(makes.s);
    free(field.s);
    free(object);
    if (!found) {
        e->p->failed = true;
        puts_(t, "default");
        return true;
    }
    packaged_field(e->p, named);
    char *name = asset_name(named->local), *folders = asset_folders(named->local);
    putf(t, "UnityEngine.Prefabs.%s%s%s", folders, folders[0] ? "." : "", name);
    free(folders);
    free(name);
    return true;
}

// A list's, set's or array's elements of shape `element` at `path` as Purr's `[a, b]`: an array exactly `length` of
// them (0: as many as there are), those Unity hasn't `default`. False where Unity has none of it.
static bool put_items(emitter *e, const node *n, const owned *o, const map_shape *element, const char *path, const int length, text *t)
{
    char inner[512];
    snprintf(inner, sizeof inner, "%s" LIST_UNREAD, path);
    const char *unread = get_flat(o, inner);
    if (unread) {
        char *object = object_said(e, n);
        text field = {0};
        field_said(e, o, path, &field);
        say_error_at(e->file->local, 0, 0,
                     "%s's %s is a list saved as '%.48s', which doesn't match the field's type. Open the file "
                     "in Unity and save it again", object, field.s, unread);
        e->p->failed = true;
        free(field.s);
        free(object);
        return false;
    }
    snprintf(inner, sizeof inner, "%s.Array.size", path);
    const char *size = get_flat(o, inner);
    if (!size) return false;
    long count = strtol(size, NULL, 10);
    if (count < 0) count = 0;
    if (length > 0) count = length;
    puts_(t, "[");
    const char *const started = e->start;
    e->start = NULL; // (an element is Unity's own, made as zeros)
    for (long i = 0; i < count && i < 1000000; i++) {
        if (i) puts_(t, ", ");
        snprintf(inner, sizeof inner, "%s.Array.data[%ld]", path, i);
        text item = {0};
        puts_(&item, "");
        const bool given = element && put_form(e, n, o, element, inner, &item);
        puts_(t, given ? item.s : "default");
        free(item.s);
    }
    e->start = started;
    puts_(t, "]");
    return true;
}

// `start`, what a struct starts with as the facts write it (`Stats { hp = 3, gear = Gear { armor = 5 } }`): the value of its
// field `name`, malloc'd. NULL where it says none, which is a zero.
static char *start_of(const char *start, const char *name)
{
    const char *c = start ? strchr(start, '{') : NULL;
    while (c && *c) {
        c++; // The `{`, or the `,` before the next
        while (*c == ' ' || *c == '@') c++; // (`@view`: a word of Purr's)
        const char *const is = strstr(c, " = ");
        if (!is) return NULL;
        const char *const value = is + 3, *end = value;
        int depth = 0;
        char quote = 0;
        for (; *end && (quote || depth || (*end != ',' && *end != '}')); end++) {
            if (quote) {
                if (*end == '\\' && end[1]) end++;
                else if (*end == quote) quote = 0;
            } else if (*end == '"' || *end == '\'') quote = *end;
            else if (*end == '(' || *end == '[' || *end == '{') depth++;
            else if (*end == ')' || *end == ']' || *end == '}') depth--;
        }
        if ((size_t)(is - c) == strlen(name) && strncmp(c, name, strlen(name)) == 0) {
            const char *last = end;
            while (last > value && last[-1] == ' ') last--;
            text found = {0};
            put(&found, value, (size_t)(last - value));
            return found.s;
        }
        if (*end != ',') return NULL;
        c = end;
    }
    return NULL;
}

// A start's value (start_of) into `t`, each type in it (`Gear { ... }`) by the name this text has it by (written_name)
static void put_start(const emitter *e, const char *value, text *t)
{
    char quote = 0;
    for (const char *c = value; *c;) {
        const bool name = !quote && (*c == '_' || (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z'));
        const char *end = c + 1;
        if (name) {
            while (*end == '_' || *end == '.' || (*end >= '0' && *end <= '9') || (*end >= 'a' && *end <= 'z') || (*end >= 'A' && *end <= 'Z')) end++;
            const char *of = end;
            if (*of == '<') { // `Slot<int> { ... }`
                int depth = 0;
                do {
                    depth += *of == '<' ? 1 : *of == '>' ? -1 : 0;
                    of++;
                } while (depth && *of);
            }
            if (strncmp(of, " {", 2) == 0) {
                text whole = {0};
                put(&whole, c, (size_t)(of - c));
                char *const written = written_name(e, whole.s);
                puts_(t, written);
                free(written);
                free(whole.s);
                c = of;
                continue;
            }
        } else if (quote) {
            if (*c == '\\' && *end) end++;
            else if (*c == quote) quote = 0;
        } else if (*c == '"' || *c == '\'') quote = *c;
        put(t, c, (size_t)(end - c));
        c = end;
    }
}

// A value of shape `s` Unity serialized at `path` of an own component, as a Purr value into `t`: false where Unity has
// nothing of it, which leaves the field its default.
static bool put_form(emitter *e, const node *n, const owned *o, const map_shape *s, const char *path, text *t)
{
    if (!s) return false;
    const char *form = s->form;
    char inner[512];
    static const struct { const char *form, *purr, *axes; } vectors[] = {
        {"float2", "float2", "xy"}, {"float3", "float3", "xyz"}, {"float4", "float4", "xyzw"}, {"int2", "int2", "xy"},
        {"int3", "int3", "xyz"}, {"quaternion", "quaternion", "xyzw"}, {"color", "Color", "rgba"},
    };
    for (size_t i = 0; i < sizeof vectors / sizeof vectors[0]; i++) {
        if (strcmp(form, vectors[i].form) != 0) continue;
        // Its parts' keys, under the key its C# type keeps them in where it has one (cs_forms)
        const char *dot = s->inside ? "." : "", *under = s->inside ? s->inside : "";
        bool any = false;
        for (const char *a = vectors[i].axes; *a; a++) {
            snprintf(inner, sizeof inner, "%s%s%s.%c", path, dot, under, *a);
            any = any || get_flat(o, inner);
        }
        if (!any) return false;
        putf(t, "%s(", vectors[i].purr);
        for (const char *a = vectors[i].axes; *a; a++) {
            snprintf(inner, sizeof inner, "%s%s%s.%c", path, dot, under, *a);
            if (a != vectors[i].axes) puts_(t, ", ");
            if (!put_number(t, get_flat(o, inner))) puts_(t, *a == 'w' && form[0] == 'q' ? "1" : "0");
        }
        puts_(t, ")");
        return true;
    }
    if (strcmp(form, "layers") == 0) {
        // A LayerMask, its bits as an int: Unity saves them as m_Bits, unsigned (Everything is 4294967295, the int -1)
        snprintf(inner, sizeof inner, "%s.m_Bits", path);
        const char *bits = get_flat(o, inner);
        if (!bits) return false;
        snprintf(inner, sizeof inner, "%d", (int)(int32_t)(uint32_t)strtoull(bits, NULL, 10));
        puts_(t, integer_said(inner));
        return true;
    }
    if (strcmp(form, "list") == 0) return put_items(e, n, o, shape_of(e->p, s->element), path, 0, t);
    if (strcmp(form, "array") == 0) return put_items(e, n, o, shape_of(e->p, s->element), path, s->length, t);
    if (strcmp(form, "set") == 0) {
        snprintf(inner, sizeof inner, "%s.items", path);
        return put_items(e, n, o, shape_of(e->p, s->element), inner, 0, t);
    }
    if (strcmp(form, "struct") == 0) {
        // (A curve's or a gradient's the simulation doesn't work out is refused: unity_curves.inc)
        if (!worth_a_look(o, s, path) || !curve_taken(e, n, o, s, path)) return false;
        // Its fields Unity has, by Purr's names, and what those it hasn't start with: none it has is its default
        text fields = {0};
        puts_(&fields, "");
        const char *const started = e->start;
        bool any = false;
        for (int i = 0; i < s->field_count; i++) {
            snprintf(inner, sizeof inner, "%s.%s", path, s->fields[i].key);
            text value = {0};
            puts_(&value, "");
            char *const start = start_of(started, s->fields[i].name);
            e->start = start ? start : s->fields[i].starts;
            const bool has = put_form(e, n, o, shape_of(e->p, s->fields[i].shape), inner, &value);
            any = any || has;
            if (!has && start) put_start(e, start, &value);
            if (has || start) putf(&fields, "%s%s = %s", fields.n ? ", " : "", s->fields[i].name, value.s);
            free(value.s);
            free(start);
        }
        e->start = started;
        if (any) {
            char *type = written_name(e, s->type);
            putf(t, "%s { %s }", type, fields.s);
            free(type);
        }
        free(fields.s);
        return any;
    }
    if (s->value) return put_cs_value(o, s->value, path, t);
    const char *v = get_flat(o, path);
    if (!v) return false;
    if (strcmp(form, "number") == 0) return strcmp(s->type, "double") == 0 ? put_double(t, v) : put_number(t, v);
    if (strcmp(form, "char") == 0) {
        char *end = NULL;
        const long c = strtol(v, &end, 10);
        if (end == v) return false;
        put_char(t, c);
        return true;
    }
    if (strcmp(form, "bool") == 0) {
        puts_(t, strtol(v, NULL, 10) ? "true" : "false");
        return true;
    }
    if (strcmp(form, "string") == 0) {
        // Purr's text holds a new line and no other control character (the \r Unity keeps before one is left out)
        for (const char *c = v; *c; c++) {
            const unsigned char u = (unsigned char)*c;
            if ((u >= ' ' && u != 0x7F) || u == '\n' || u == '\r') continue;
            char *object = object_said(e, n);
            text field = {0};
            field_said(e, o, path, &field);
            say_error_at(e->file->local, 0, 0,
                         "%s's %s contains %s (character %u), which simulated text can't hold. Remove it", object,
                         field.s, u == '\t' ? "a tab" : "a control character", (unsigned)u);
            e->p->failed = true;
            free(field.s);
            free(object);
            return false;
        }
        put_string(t, v);
        return true;
    }
    if (strcmp(form, "literal") == 0) {
        if (!v[0]) return false; // Its default
        puts_(t, v);
        return true;
    }
    if (strcmp(form, "prefab") == 0) return put_prefab(e, n, o, s, path, v, t);
    if (strcmp(form, "data") == 0) return put_row(e, n, o, s, path, v, t);
    if (strcmp(form, "material2d") == 0) return put_material2d(e, n, o, s, path, v, t); // (unity_physics2d.inc)
    if (strcmp(form, "entity") == 0) {
        const long k = v[0] == '@' ? strtol(v + 1, NULL, 10) : -1;
        const reference *r = k >= 0 && k < o->ref_count ? &o->refs[k] : NULL;
        // A simulated class's field of another's type names an object that has that one (or a class under it, whose
        // object has its component too); one of an interface's, an object with a class that implements it
        const bool face = s->of && is_interface(e->p, s->of);
        if (r && r->object && r->target && s->of && !(face ? has_implementer(r->target, s->of) : has_component(r->target, s->of))) {
            char *object = object_said(e, n);
            text field = {0};
            field_said(e, o, path, &field);
            text fix = {0};
            text which = {0};
            if (face) {
                implementers_said(e->p, s->of, &which);
                putf(&fix, ". Set it to an object that has one (%s), or add one to %s", which.s, r->target->name);
            } else {
                putf(&fix, ". Add %s to %s, or set the field to an object that has it", s->of, r->target->name);
                never_on_an_object(e->p, s->of, &fix);
            }
            say_error_at(e->file->local, 0, 0, "%s's %s is set to %s, which has no %s%s%s", object, field.s,
                    r->target->name, face ? "class that implements " : "", s->of, fix.s);
            free(which.s);
            e->p->failed = true;
            free(fix.s);
            free(field.s);
            free(object);
            puts_(t, "default");
            return true;
        }
        // Whose it is, for an error: the field, at its object
        text who = {0};
        if (r && r->object && !(r->target && r->target->emitted && r->target != e->root)) {
            char *object = object_said(e, n);
            putf(&who, "%s's ", object);
            field_said(e, o, path, &who);
            free(object);
        }
        // One of an object's colliders is its own entity's, or a part's under it (unity_physics.inc, put_collider), and so is a link of its
        if (!(r && r->object && s->of && ((collider_named(s->of) && put_collider(e, r->target, r->part, t)) || put_link(e, r->target, r->part, t))))
            put_reference(e, n, r, k, who.s, t);
        free(who.s);
        return true;
    }
    if (strcmp(form, "enum") == 0) {
        const long value = strtol(v, NULL, 10);
        bool flags = false;
        for (int i = 0; s->enumeration && i < e->p->enum_count; i++) {
            const map_enum *m = &e->p->enums[i];
            if (strcmp(m->name, s->enumeration) != 0) continue;
            flags = m->flags;
            for (int k = 0; k < m->count; k++) {
                if (m->values[k] != value) continue;
                char *type = written_name(e, m->name);
                putf(t, "%s.%s", type, m->members[k]);
                free(type);
                return true;
            }
        }
        if ((o->component->identity || flags) && s->enumeration) {
            // The number itself. A flags enum's (a [Flags] one of the C#'s, a `flags enum` of the Purr's) is members
            // together, of which Purr keeps the bits members have: the Inspector's Everything, which Unity saves
            // as -1, is every member. A plain enum of a class's holds the number as the field has it in Unity (a
            // member the enum had when the file was saved): Purr's holds a number none of its members has, as C#'s
            char *type = written_name(e, s->enumeration), number[32];
            snprintf(number, sizeof number, "%ld", value);
            putf(t, "%s(%s)", type, integer_said(number));
            free(type);
            return true;
        }
        return false; // A generated component's value its plain enum has no member of: its default
    }
    return false;
}

// The rows' source (UNITY_DATA_PATH): each asset of a data type a row of it, in the rows' order, with the values Unity
// saved of it, read as a simulated class's fields are (read_component, put_form): its name first, then a prefab as the
// prefab's Purr name, another asset as its row. A field Unity has no value of is the C# initializer's, the type's
// default. NULL where the game has no data type.
static char *write_rows(project *p)
{
    if (!p->data_count) return NULL;
    text out = {0};
    puts_(&out, "// The project's ScriptableObject assets, as Purr's package for Unity bakes them: each a row of its class's "
                "data type,\n// in the order of their files' GUIDs and their IDs in the file\n");
    static char string_form[] = "string", m_name[] = "m_Name", name_key[] = "name";
    map_shape text_shape;
    memset(&text_shape, 0, sizeof text_shape);
    text_shape.form = string_form;
    text_shape.type = string_form;
    text_shape.element = -1;
    const map_field name_field = {name_key, m_name, -1, NULL, 0, NULL, 0, NULL, NULL, NULL, NULL, false, false, false, false, NULL, NULL};
    for (int i = 0; i < p->row_count; i++) {
        const map_row *row = &p->rows[i];
        const map_component *c = &p->data[row->type];
        asset *a = &p->groups[META_BAKE].items[row->item];
        node *n = new_node();
        free(n->name);
        n->name = dup(row->unity);
        expansion x = {p, a, &a->yaml, NULL, 0, 0, NULL, 0, 0, {0}};
        read_component(&x, n, c, row->body);
        // Its references, each to an asset: its own file's where Unity writes no GUID (one beside it in the file)
        for (int k = 0; k < x.ref_count; k++) {
            const pending *r = &x.refs[k];
            reference *to = &r->n->owned[r->component].refs[r->at];
            memset(to, 0, sizeof *to);
            to->object = true;
            snprintf(to->guid, sizeof to->guid, "%s", r->guid[0] ? r->guid : a->guid);
            to->file_id = r->file_id;
        }
        free(x.refs);
        owned *o = &n->owned[0];
        emitter e = {.p = p, .file = a, .root = n, .folders = "", .row = true};
        text values = {0};
        puts_(&values, "");
        // Its name, Object.name, where the class has no field of that name
        bool named = false;
        for (int k = 0; k < c->field_count; k++) named |= !c->fields[k].said && strcmp(c->fields[k].name, "name") == 0;
        if (!named) {
            set_flat(o, m_name, row->unity);
            e.field = &name_field;
            if (put_form(&e, n, o, &text_shape, m_name, &values)) {
                text with = {0};
                putf(&with, "name = %s", values.s);
                free(values.s);
                values = with;
            }
        }
        if (c->family) putf(&values, "%spurrClass = %d", values.n ? ", " : "", c->number);
        for (int k = 0; k < c->field_count; k++) {
            const map_field *f = &c->fields[k];
            e.field = f;
            e.start = f->starts;
            text value = {0};
            puts_(&value, "");
            if (put_form(&e, n, o, shape_of(p, f->shape), f->key, &value)) {
                putf(&values, "%s%s = %s", values.n ? ", " : "", f->said ? f->said : f->name, value.s);
            }
            free(value.s);
        }
        if (c->tile) putf(&values, "%stileItIs = Tiles.Tile.%s", values.n ? ", " : "", tile_row_of(row->guid, row->file_id)); // The tile this asset is
        if (o->unread) {
            const map_shape *s = unread_shape(p, shape_of(p, o->unread->shape));
            const char *use = "a supported type";
            for (size_t k = 0; s && s->cs && k < sizeof cs_instead / sizeof cs_instead[0]; k++) {
                if (strcmp(cs_instead[k].cs, s->cs) == 0) use = cs_instead[k].use;
            }
            say_error_at(a->local, 0, 0,
                         "%s sets %s.%s, but the build can't read a %s from Unity's files yet. Use %s instead",
                         row->unity, c->name, o->unread->name,
                    s && s->cs ? s->cs : s ? s->type : "type", use);
            p->failed = true;
        }
        putf(&out, "\n// %s\ndata %s %s { %s }\n", a->local, p->data[row->data].name, row->name, values.s);
        free(values.s);
        free_node(n);
    }
    return out.s;
}

// The GameObject's scale in the world, each axis's, as Unity's lossyScale is
static void lossy_scale(const node *n, double out[3])
{
    out[0] = out[1] = out[2] = 1;
    for (const node *at = n; at; at = at->parent) {
        for (int a = 0; a < 3; a++) out[a] *= at->scale[a];
    }
}

// A field relative to the GameObject's scale (its package's unity.json says), as the world has it: Unity's value
// times the scale. False for one Unity has none of, or of a form that has no scale.
static bool put_scaled(const node *n, const owned *o, const map_shape *s, const char *path, const unity_scale by, text *t)
{
    double scale[3];
    lossy_scale(n, scale);
    const char *form = s ? s->form : "";
    const char *axes = strcmp(form, "float2") == 0 ? "xy" : strcmp(form, "float3") == 0 ? "xyz" : NULL;
    char key[512];
    if (axes) {
        bool any = false;
        for (const char *a = axes; *a; a++) {
            snprintf(key, sizeof key, "%s.%c", path, *a);
            any = any || get_flat(o, key);
        }
        if (!any) return false;
        putf(t, "%s(", form);
        for (const char *a = axes; *a; a++) {
            snprintf(key, sizeof key, "%s.%c", path, *a);
            const char *v = get_flat(o, key);
            if (a != axes) puts_(t, ", ");
            number(t, (v ? strtod(v, NULL) : 0) * unity_scale_factor(by, scale, (int)(a - axes)));
        }
        puts_(t, ")");
        return true;
    }
    const char *v = get_flat(o, path);
    if (!v || strcmp(form, "number") != 0) return false;
    number(t, strtod(v, NULL) * unity_scale_factor(by, scale, -1));
    return true;
}

// The GameObject's placement in its file's world: through every parent, as Unity's localToWorldMatrix is (a scale
// that isn't uniform under a turn is kept per axis, as compose does)
static trs world_of(const node *n)
{
    return n->parent ? compose(world_of(n->parent), trs_of(n)) : trs_of(n);
}

// Whether the object has a simulated class that implements interface `name`
static bool has_implementer(const node *n, const char *name)
{
    for (int i = 0; i < n->owned_count; i++) {
        if (!n->owned[i].removed && implements(n->owned[i].component, name)) return true;
    }
    return false;
}

static bool has_component(const node *n, const char *name)
{
    // A field of the package's PurrRigidbody names the body it is read as (purr_twins)
    if (purr_twin_named(name)) name = purr_twin_named(name);
    if (collider_named(name)) return has_collider(n, name); // ...and one of Unity's, any of its kind (unity_physics.inc)
    for (int i = 0; i < n->owned_count; i++) {
        if (!n->owned[i].removed && strcmp(n->owned[i].component->name, name) == 0) return true;
    }
    for (int i = 0; i < n->component_count; i++) {
        if (strcmp(n->components[i].type, name) == 0) return true;
    }
    return false;
}

// The GameObject whose body `n`'s shapes are on, where a component of `n`'s makes it a part (its package's unity.json
// says "part"): the one its entity field names, else the nearest above with the body's component, as the package's
// Purr for Unity finds at run time. NULL for no part, or a part of nothing. `part` gets the part's component.
static const node *body_of(const emitter *e, const node *n, const owned **part, const unity_component_rules **rules)
{
    *part = NULL;
    *rules = NULL;
    for (int i = 0; i < n->owned_count && !*part; i++) {
        const unity_component_rules *r = unity_rules_of(&e->p->mappings, n->owned[i].component->name);
        if (n->owned[i].removed || !r || !r->part_of) continue;
        *part = &n->owned[i];
        *rules = r;
    }
    if (!*part) return NULL;
    const map_component *c = (*part)->component;
    for (int i = 0; i < c->field_count; i++) {
        if (strcmp(c->fields[i].name, (*rules)->part_of) != 0) continue;
        const char *v = get_flat(*part, c->fields[i].key);
        const long k = v && v[0] == '@' ? strtol(v + 1, NULL, 10) : -1;
        if (k >= 0 && k < (*part)->ref_count && (*part)->refs[k].object) return (*part)->refs[k].target;
    }
    for (const node *at = n->parent; at; at = at->parent) {
        if (has_component(at, (*rules)->part_body)) return at;
    }
    return NULL;
}

static void conjugate(const double q[4], double out[4])
{
    out[0] = -q[0];
    out[1] = -q[1];
    out[2] = -q[2];
    out[3] = q[3];
}

// A field placing a component on its body (unity.json's "placed"), of an entity that's a part of `body`'s: where the
// GameObject puts it, Unity's value times the scale in the GameObject's world, in the body's frame, which a shape's
// offset is in. False for one Unity has none of, or of a form that isn't a float2 or float3.
static bool put_placed(const node *n, const owned *o, const map_shape *s, const char *path,
                       const unity_scale by, const node *body, text *t)
{
    const char *form = s ? s->form : "";
    const int axes = strcmp(form, "float2") == 0 ? 2 : strcmp(form, "float3") == 0 ? 3 : 0;
    if (!axes) return false;
    double scale[3], local[3] = {0, 0, 0};
    lossy_scale(n, scale);
    char key[512];
    for (int a = 0; a < axes; a++) {
        snprintf(key, sizeof key, "%s.%c", path, "xyz"[a]);
        const char *v = get_flat(o, key);
        local[a] = (v ? strtod(v, NULL) : 0) * (by != UNITY_SCALE_NONE ? unity_scale_factor(by, scale, a) : 1);
    }
    const trs part = world_of(n), frame = world_of(body);
    double turned[3], from[3], at[3], back[4];
    rotate(part.rot, local, turned);
    for (int a = 0; a < 3; a++) from[a] = part.pos[a] + turned[a] - frame.pos[a];
    conjugate(frame.rot, back);
    rotate(back, from, at);
    putf(t, "%s(", form);
    for (int a = 0; a < axes; a++) {
        if (a) puts_(t, ", ");
        number(t, at[a]);
    }
    puts_(t, ")");
    return true;
}

// A point of a shape (unity.json's "points") as the match has it: Unity's value times the GameObject's scale, each
// axis's with its sign, and for a part of `body`'s turned and moved into the body's frame.
static void place_point(const node *n, const node *body, const double scale[3], const double v[3], double out[3])
{
    double local[3];
    for (int a = 0; a < 3; a++) local[a] = v[a] * scale[a];
    if (!body) {
        memcpy(out, local, sizeof local);
        return;
    }
    const trs part = world_of(n), frame = world_of(body);
    double turned[3], from[3], back[4];
    rotate(part.rot, local, turned);
    for (int a = 0; a < 3; a++) from[a] = part.pos[a] + turned[a] - frame.pos[a];
    conjugate(frame.rot, back);
    rotate(back, from, out);
}

// The vector at `path` (`axes` of them) Unity has, false for none
static bool read_vector(const owned *o, const char *path, const int axes, double v[3])
{
    char key[512];
    bool any = false;
    v[0] = v[1] = v[2] = 0;
    for (int a = 0; a < axes; a++) {
        snprintf(key, sizeof key, "%s.%c", path, "xyz"[a]);
        const char *value = get_flat(o, key);
        if (value) v[a] = strtod(value, NULL);
        any = any || value;
    }
    return any;
}

static void put_vector(text *t, const char *form, const int axes, const double v[3])
{
    putf(t, "%s(", form);
    for (int a = 0; a < axes; a++) {
        if (a) puts_(t, ", ");
        number(t, v[a]);
    }
    puts_(t, ")");
}

// A field of a shape's points (unity.json's "points"), a float2 or float3 or a list of them, as the match has them
// (place_point): a list's order reversed where the scale mirrors it, so a chain's sides stay its sides. False for one
// Unity has none of, or of another form.
static bool put_points(emitter *e, const node *n, const owned *o, const map_shape *s, const char *path, const node *body, text *t)
{
    const bool list = s && strcmp(s->form, "list") == 0;
    const map_shape *point = list ? shape_of(e->p, s->element) : s;
    const char *form = point ? point->form : "";
    const int axes = strcmp(form, "float2") == 0 ? 2 : strcmp(form, "float3") == 0 ? 3 : 0;
    if (!axes) return false;
    double scale[3], v[3], at[3];
    lossy_scale(n, scale);
    if (axes == 2) scale[2] = 1; // A flat shape's points are in the GameObject's plane
    if (!list) {
        if (!read_vector(o, path, axes, v)) return false;
        place_point(n, body, scale, v, at);
        put_vector(t, form, axes, at);
        return true;
    }
    char key[512];
    snprintf(key, sizeof key, "%s.Array.size", path);
    const char *size = get_flat(o, key);
    if (!size) return false;
    const long count = strtol(size, NULL, 10);
    const bool mirrored = (axes == 2 ? scale[0] * scale[1] : scale[0] * scale[1] * scale[2]) < 0;
    puts_(t, "[");
    for (long i = 0; i < count && i < 1000000; i++) {
        snprintf(key, sizeof key, "%s.Array.data[%ld]", path, mirrored ? count - 1 - i : i);
        read_vector(o, key, axes, v);
        place_point(n, body, scale, v, at);
        if (i) puts_(t, ", ");
        put_vector(t, form, axes, at);
    }
    puts_(t, "]");
    return true;
}

// Whether a part's GameObject is turned against its body's other than about z, which a flat shape's points can't be
static bool tilted_against(const node *n, const node *body)
{
    const trs part = world_of(n), frame = world_of(body);
    double back[4], relative[3], forward[3] = {0, 0, 1};
    // The part's z in the body's frame: still z where the turn is about z alone
    double turned[3];
    rotate(part.rot, forward, turned);
    conjugate(frame.rot, back);
    rotate(back, turned, relative);
    const double length = sqrt(relative[0] * relative[0] + relative[1] * relative[1] + relative[2] * relative[2]);
    return length > 0 && relative[2] / length < 0.9999999;
}

// Whether a part's GameObject is turned against its body's, which a shape's offset can't say
static bool turned_against(const node *n, const node *body)
{
    const trs part = world_of(n), frame = world_of(body);
    const double *a = frame.rot, *b = part.rot;
    // The relative turn's w: a's conjugate times b
    const double w = a[3] * b[3] + a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    const double length = sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2] + a[3] * a[3]) *
                          sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2] + b[3] * b[3]);
    return length > 0 && fabs(w) / length < 0.9999999; // About a twentieth of a degree
}

static int compare_named(const void *a, const void *b)
{
    return strcmp(((const asset_named *)a)->name, ((const asset_named *)b)->name);
}

static int compare_names(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

// A type's name (a component's, a struct's, an enum's, a data type's) as this asset's text writes it. Purr finds a plain
// name from the text's namespace outwards, and what a namespace declares hides it there: in Enemy.prefab's text (namespace
// UnityEngine.Prefabs, prefab Enemy), and in that of any prefab in its folder or one under it, `Enemy` is the prefab, and the
// game's own Enemy has no name (a scene's contents hide one from scenes the same way). The build's own types in UnityEngine
// (unity_own) hide one from every asset's text. Such a type is written by an alias the declarations have
// (unity_declarations), PurrGame.Enemy.Type, whose namespace is around none of those: its target is the game's.
// A name with a namespace is exact, and hidden by nothing. malloc'd.
static char *written_name(const emitter *e, const char *name)
{
    project *p = e->p;
    if (e->row || strchr(name, '.')) return dup(name); // A row's text is in no namespace
    bool hidden = unity_own_name(name);
    const asset_named key = {(char *)name, NULL, false};
    const asset_named *found = hidden || !p->named_count ? NULL : bsearch(&key, p->named, (size_t)p->named_count, sizeof *p->named, compare_named);
    if (found) {
        // Every asset of the name: one of this asset's kind, in its folders or those around them, hides it
        const asset_named *first = found, *end = p->named + p->named_count;
        while (first > p->named && strcmp(first[-1].name, name) == 0) first--;
        for (const asset_named *m = first; !hidden && m < end && strcmp(m->name, name) == 0; m++) {
            const size_t n = strlen(m->folders);
            hidden = m->scene == e->scene && strncmp(e->folders, m->folders, n) == 0
                     && (n == 0 || e->folders[n] == '\0' || e->folders[n] == '.');
        }
    }
    if (!hidden) return dup(name);
    if (p->shared_count == 0 || !bsearch(&name, p->shared, (size_t)p->shared_count, sizeof *p->shared, compare_names)) {
        grow((void **)&p->shared, &p->shared_capacity, p->shared_count, sizeof *p->shared);
        p->shared[p->shared_count++] = dup(name);
        qsort(p->shared, (size_t)p->shared_count, sizeof *p->shared, compare_names);
    }
    text t = {0};
    putf(&t, "PurrGame.%s.%s", name, shared_alias(name));
    return t.s;
}

void unity_assets_walk_begin(const char *assets)
{
    disk_walk_begin(assets);
}

void unity_assets_walk_end(void)
{
    disk_walk_end();
}

// An own component's declaration of an entity: its type, with the fields Unity serialized, but those its package says
// are its own (hidden), and those by the GameObject's scale times it, a part's placed ones in its body's frame.
// Nothing of a component its package keeps to itself.
static void script_write(emitter *e, const node *n, const owned *o, int depth); // unity_active.inc

static void write_owned(emitter *e, const node *n, const owned *o, const int depth)
{
    const unity_component_rules *rules = unity_rules_of(&e->p->mappings, o->component->name);
    if (rules && rules->hidden) return;
    const owned *part = NULL;
    const unity_component_rules *part_rules = NULL;
    const node *body = body_of(e, n, &part, &part_rules);
    if (body == n) body = NULL; // A part of its own body is no part
    if (part == o && !body) {
        say_warning_at(e->file->local, 0, 0,
                       "%s's %s has no body. Set its '%s' field, or put it under a GameObject with %s", n->name,
                       o->component->name, part_rules->part_of, part_rules->part_body);
    }
    text values = {0};
    puts_(&values, "");
    bool said_tilt = false;
    for (int i = 0; i < o->component->field_count; i++) {
        const map_field *f = &o->component->fields[i];
        if (unity_field_hidden(rules, f->name)) continue;
        e->field = f;
        e->start = f->starts;
        const map_shape *shape = shape_of(e->p, f->shape);
        if (shape && strcmp(shape->form, "effect") == 0) { // An effect's, which the component has no field of
            put_effect(e, n, o, f);
            continue;
        }
        if (f->listeners) { // A UnityEvent the simulation raises: its Inspector's listeners (unity_listeners.inc)
            text heard = {0};
            puts_(&heard, "");
            if (put_listeners(e, n, o, f, &heard)) putf(&values, "%s%s = %s", values.n ? ", " : "", f->name, heard.s);
            free(heard.s);
            continue;
        }
        text value = {0};
        puts_(&value, "");
        if (unity_field_point(rules, f->name)) {
            const map_shape *s = shape_of(e->p, f->shape);
            const map_shape *point = s && strcmp(s->form, "list") == 0 ? shape_of(e->p, s->element) : s;
            if (body && !said_tilt && point && strcmp(point->form, "float2") == 0 && tilted_against(n, body)) {
                said_tilt = true;
                say_warning_at(e->file->local, 0, 0,
                               "%s is tilted relative to %s, the body its %s belongs to, so its shape is "
                               "flattened. Rotate the GameObject around z only", n->name, body->name, o->component->name);
            }
            if (put_points(e, n, o, s, f->key, body, &value)) putf(&values, "%s%s = %s", values.n ? ", " : "", f->name, value.s);
            free(value.s);
            continue;
        }
        const unity_scale by = unity_field_scale(rules, f->name);
        const bool placed = body && rules && rules->placed && strcmp(rules->placed, f->name) == 0;
        if (placed && turned_against(n, body)
            && !(rules->shape && (strcmp(rules->shape, "sphere") == 0 || strcmp(rules->shape, "circle") == 0))) {
            say_warning_at(e->file->local, 0, 0,
                           "%s is rotated relative to %s, the body its %s belongs to, and that rotation is "
                           "ignored. Match the body's rotation, or make it a separate body and join them", n->name,
                           body->name, o->component->name);
        }
        // (a field read as a tag that its class's assembly keeps as a number: the tag's member, unity_keys.inc)
        const bool given = f->tagged && f->tagged->number ? put_tag_number(e->p, get_flat(o, f->key), &value)
                         : placed ? put_placed(n, o, shape_of(e->p, f->shape), f->key, by, body, &value)
                         : by != UNITY_SCALE_NONE ? put_scaled(n, o, shape_of(e->p, f->shape), f->key, by, &value)
                                                  : put_form(e, n, o, shape_of(e->p, f->shape), f->key, &value);
        // PurrNet's readonly PlayerID has no Inspector data. An empty placeholder mustn't
        // erase the slots declared in code: writing players[i] on an empty list does nothing.
        // Keep a saved nonzero size, and respect empty Inspector arrays of other types.
        const bool empty_players = given && f->player_slots && strcmp(value.s, "[]") == 0;
        if (given && !empty_players) putf(&values, "%s%s = %s", values.n ? ", " : "", f->name, value.s);
        // A key the Inspector gives a field the code reads as a key is one its functions know (unity_keys.inc)
        if (given && f->keyed) key_seen(e->p, f->keyed, get_flat(o, f->key), e->file->local, n->name);
        if (given && f->tagged) tag_seen(e->p, f->tagged, get_flat(o, f->key), e->file->local, n->name);
        if (given && f->named) axis_seen(f->named, get_flat(o, f->key), e->file->local, n->name);
        free(value.s);
    }
    e->field = NULL;
    e->start = NULL;
    indent(&e->out, depth);
    char *name = written_name(e, o->component->name);
    if (values.n) putf(&e->out, "%s { %s };\n", name, values.s);
    else putf(&e->out, "%s;\n", name);
    free(name);
    free(values.s);
    script_write(e, n, o, depth); // Off, where its script was saved disabled (unity_active.inc)
}

// "an" before a name said as starting with a vowel (Aura, IDamageable, Elite), else "a" (Unit: a U said as "you" before
// a consonant and a vowel takes "a"); the name's last part, after its namespaces
static const char *an(const char *name)
{
    const char *at = strrchr(name, '.');
    const char *s = at ? at + 1 : name;
    const char first = (char)toupper((unsigned char)s[0]);
    const bool you = first == 'U' && s[1] && s[2] && !strchr("aeiouAEIOU", s[1]) && strchr("aeiouyAEIOUY", s[2]);
    return strchr("AEIOU", first) && first && !you ? "an" : "a";
}

static void animator_need_fix(const emitter *e, const node *n, bool prefab, text *fix); // unity_animators.inc

// What's wrong with an entity's simulated classes, each said at its object: a second of one, a value the converter
// can't read, and a component one needs that the object hasn't. The match would start with a value its author never
// saw, or without a component its code reads, so each is an error and nothing is made up for it. What the entity's
// prefab says itself (said_by_source) isn't said again here.
static void check_identities(emitter *e, const node *n)
{
    const bool prefab = ends_with(e->file->path, ".prefab");
    for (int i = 0; i < n->owned_count; i++) {
        const owned *o = &n->owned[i];
        const map_component *c = o->component;
        if (o->removed || !c->identity) continue;
        char *object = object_said(e, n);
        if (o->twice && !(o->said & FAULT_TWICE) && !o->as && !o->again) {
            say_error_at(e->file->local, 0, 0,
                         "%s has two %s components. An object can have only one, so remove one of them", object,
                         c->name);
            e->p->failed = true;
        } else if (o->twice && !(o->said & FAULT_TWICE) && (!o->as || !o->again)) {
            // The class's own script and one of a class under it: Unit and Harvester
            const map_component *below = o->as ? o->as : o->again;
            say_error_at(e->file->local, 0, 0,
                         "%s has %s and %s, but %s %s is already %s %s. Remove %s from that object", object, c->name,
                         below->name, an(below->name), below->name, an(c->name), c->name, c->name);
            e->p->failed = true;
        } else if (o->twice && !(o->said & FAULT_TWICE) && o->as && o->again && o->as != o->again && !derives(o->as, o->again)
                   && !derives(o->again, o->as)) {
            // Two classes under one: Harvester and Soldier, each a Unit. Two scripts of one class say it at that class,
            // and one under the other (Elite and Harvester) at the one above.
            say_error_at(e->file->local, 0, 0,
                         "%s has %s and %s, which both inherit from %s. An object can have only one of them, so "
                         "move one to another object", object, o->as->name, o->again->name, c->name);
            e->p->failed = true;
        }
        const char *face = NULL;
        const owned *other = both_with(n, o, &face);
        if (other && other > o && !(o->said & FAULT_BOTH)) {
            say_error_at(e->file->local, 0, 0,
                         "%s has %s and %s, which both implement %s, so the code can't tell which one to use. "
                         "Move one to another object, or remove %s from one", object, c->name,
                    other->component->name, face, face);
            e->p->failed = true;
        }
        // DontDestroyOnLoad(gameObject) of an object under another: Unity keeps only an object at the top of its scene, and
        // so does the match (an error, where the bake knows it, not a line as the game runs and nothing)
        const node *top = n;
        while (top->parent && top->parent != e->root) top = top->parent;
        const bool nested = e->scene ? n->parent && n->parent != e->root : n != e->root;
        const map_component *keeps = o->as ? NULL : keeps_nested(c);
        if (keeps && nested && !(o->said & FAULT_KEEP)) {
            const node *over = e->scene ? top : e->root;
            const char *of = e->scene ? "scene" : "prefab";
            char *above = object_said(e, over);
            // (One with no simulated class can keep itself in Unity alone, which the match wouldn't hear of)
            bool simulated = false;
            for (int k = 0; k < over->owned_count; k++) simulated = simulated || (!over->owned[k].removed && over->owned[k].component->identity);
            say_error_at(e->file->local, 0, 0,
                         "%s has %s, whose code calls DontDestroyOnLoad(gameObject) (%s:%d), but the object isn't at "
                         "the top of its %s: it is under %s. Only an object at the top is kept across scene loads, in Unity "
                         "and in the match. Call transform.SetParent(null) before it%s move %s to the top of the %s%s%s%s",
                         object, c->name, keeps->keeps, keeps->keeps_line, of, above, simulated ? "," : ", or", n->name, of,
                         simulated ? ", or call DontDestroyOnLoad on " : "", simulated ? over->name : "", simulated ? " instead" : "");
            free(above);
            e->p->failed = true;
        }
        if (o->unread && !(o->said & FAULT_UNREAD)) {
            const map_shape *s = unread_shape(e->p, shape_of(e->p, o->unread->shape));
            const char *use = "a supported type";
            for (size_t k = 0; s && s->cs && k < sizeof cs_instead / sizeof cs_instead[0]; k++) {
                if (strcmp(cs_instead[k].cs, s->cs) == 0) use = cs_instead[k].use;
            }
            say_error_at(e->file->local, 0, 0,
                         "%s sets %s.%s, but the build can't read a %s from Unity's files yet. Use %s instead, "
                         "or keep the field out of the simulation",
                    object, c->name, o->unread->name, s && s->cs ? s->cs : s ? s->type : "type", use);
            e->p->failed = true;
        }
        for (int need = 0; need < c->require_count; need++) {
            if (!lacks(n, c, need) || (need < FAULT_NEEDS && (o->said >> need & 1)) || needed_below(o, c->requires[need])) continue;
            const bool body2d = strcmp(c->requires[need], PHYSICS2D_BODY_NEED) == 0;
            const bool controller = strcmp(c->requires[need], PHYSICS_CONTROLLER_NEED) == 0;
            const bool wheel = strcmp(c->requires[need], PHYSICS_WHEEL_NEED) == 0;
            if (strcmp(c->requires[need], PHYSICS_CAR_NEED) == 0) {
                say_error_at(e->file->local, 0, 0, "%s has %s, which needs a PurrCar on the same object. Add a PurrCar to it%s", object,
                        c->name, prefab ? ", or open and save the prefab in Unity to add it" : "");
                e->p->failed = true;
                continue;
            }
            if (strcmp(c->requires[need], PHYSICS2D_CONTROLLER_NEED) == 0) {
                say_error_at(e->file->local, 0, 0, "%s has %s, which needs a PurrCharacterController2D on the same object. Add a "
                             "PurrCharacterController2D to it%s", object, c->name, prefab ? ", or open and save the prefab in Unity to add it" : "");
                e->p->failed = true;
                continue;
            }
            if (strcmp(c->requires[need], AGENT_NEED) == 0) {
                say_error_at(e->file->local, 0, 0, "%s has %s, which needs a PurrNavMeshAgent on the same object. %s%s", object, c->name,
                             n->unitys_agent ? "Its NavMeshAgent is Unity's own. To convert it, right-click it in the Inspector and pick "
                                               "Make Simulated (PurrNavMeshAgent)" : "Add a PurrNavMeshAgent to it",
                             prefab && !n->unitys_agent ? ", or open and save the prefab in Unity to add it" : "");
                e->p->failed = true;
                continue;
            }
            if (strcmp(c->requires[need], OBSTACLE_NEED) == 0) {
                say_error_at(e->file->local, 0, 0, "%s has %s, which needs a NavMeshObstacle on the same object. Add a NavMeshObstacle to it%s",
                             object, c->name, prefab ? ", or open and save the prefab in Unity to add it" : "");
                e->p->failed = true;
                continue;
            }
            if (strcmp(c->requires[need], LINK_NEED) == 0) {
                say_error_at(e->file->local, 0, 0, "%s has %s, which needs a NavMeshLink on the same object. Add a NavMeshLink to it%s",
                             object, c->name, prefab ? ", or open and save the prefab in Unity to add it" : "");
                e->p->failed = true;
                continue;
            }
            if (strcmp(c->requires[need], TILEMAP_NEED) == 0 || strcmp(c->requires[need], TILE_GRID_NEED) == 0) {
                const char *is = strcmp(c->requires[need], TILEMAP_NEED) == 0 ? "Tilemap" : "Grid";
                say_error_at(e->file->local, 0, 0, "%s has %s, which needs a %s on the same object. Add a %s to it%s", object, c->name, is, is,
                             prefab ? ", or open and save the prefab in Unity to add it" : "");
                e->p->failed = true;
                continue;
            }
            // The controller's capsule and filter are written with it: a class that needs them needs it, said once
            if ((strcmp(c->requires[need], PHYSICS_CAPSULE_NEED) == 0 || strcmp(c->requires[need], PHYSICS_FILTER_NEED) == 0) && needs_controller(c)) continue;
            if (strcmp(c->requires[need], PHYSICS_BODY_NEED) == 0 || body2d || controller || wheel) {
                // What the C# asked for is the package's PurrRigidbody (or PurrRigidbody2D, or PurrWheelCollider, or
                // Unity's CharacterController), which the simulation's is made from
                const char *rb = body2d ? "PurrRigidbody2D" : controller ? "CharacterController" : wheel ? "PurrWheelCollider" : "PurrRigidbody";
                const node *unitys = physics_unitys_body(n);
                text fix = {0};
                if (unitys) {
                    // A Rigidbody of Unity's own, on the object or above it, keeps its physics Unity's
                    char *above = unitys == n ? NULL : object_said(e, unitys);
                    putf(&fix, ". The %s%s%s is Unity's own. To convert it, right-click the object > PurrNet Cheetah > "
                               "Make Bodies Simulated", physics_unitys_type(unitys), above ? " on " : "", above ? above : "");
                    free(above);
                } else if (physics_unity_only(n))
                    puts_(&fix, ". UnityOnlyPhysics keeps its physics Unity's own. Remove it from the object or the one "
                                "above it");
                else if (wheel && physics_unitys_wheel(n))
                    puts_(&fix, ". Its WheelCollider is Unity's own. To convert it, right-click the object > PurrNet Cheetah > "
                                "Make Bodies Simulated");
                else
                    putf(&fix, ". Add a %s to it%s", rb, prefab ? ", or open and save the prefab in Unity to add it" : "");
                say_error_at(e->file->local, 0, 0, "%s has %s, which needs a %s on the same object%s", object,
                        c->name, rb, fix.s);
                free(fix.s);
                e->p->failed = true;
                continue;
            }
            if (strcmp(c->requires[need], PHYSICS2D_PLATFORM_NEED) == 0) {
                // What the C# turns is Unity's PlatformEffector2D, which the simulation's OneWay is made from
                say_error_at(e->file->local, 0, 0, "%s has %s, whose code sets its PlatformEffector2D, but the object "
                             "%s", object, c->name, physics2d_platform_unturned(n));
                e->p->failed = true;
                continue;
            }
            if (strcmp(c->requires[need], "Animator.Animated") == 0) {
                // What the C# asked for is the package's PurrAnimator, on this object and no other
                text fix = {0};
                animator_need_fix(e, n, prefab, &fix);
                say_error_at(e->file->local, 0, 0, "%s has %s, which needs a PurrAnimator on the same object%s", object,
                        c->name, fix.s);
                free(fix.s);
                e->p->failed = true;
                continue;
            }
            text fix = {0};
            putf(&fix, ". Add %s to it%s", c->requires[need],
                 prefab ? ", or open and save the prefab in Unity to add it" : "");
            never_on_an_object(e->p, c->requires[need], &fix);
            say_error_at(e->file->local, 0, 0, "%s has %s, which needs %s on the same object%s", object, c->name,
                    c->requires[need], fix.s);
            e->p->failed = true;
            free(fix.s);
        }
        free(object);
    }
}

static void active_body(emitter *e, const node *n, int depth, const char *package); // unity_active.inc
static void hints_note(const emitter *e, const node *n, const char *what, const char *why); // unity_hints.inc
static void clip_puts_write(emitter *e, const node *n, const owned *part, int depth); // unity_clip_match.inc

#include "unity_kept.inc"
#include "unity_packaged.inc"
#include "unity_physics.inc"
#include "unity_meshes.inc"
#include "unity_animators.inc"
#include "unity_models.inc"
#include "unity_joints.inc"
#include "unity_moved.inc"
#include "unity_physics2d.inc"
#include "unity_tilemaps.inc"
#include "unity_joints2d.inc"
#include "unity_settings.inc"
#include "unity_match.inc"

static void indent(text *t, const int depth)
{
    for (int i = 0; i < depth; i++) puts_(t, "    ");
}

#include "unity_active.inc"

// An object that is an entity by itself: by what it has, a PurrEntity, a body, or a simulated class of the game's, which
// is the entity's component and needs no PurrEntity beside it (one an instance took away no longer makes it one); or by
// a simulated field being set to it (unity_referenced.inc).
static bool entity_besides(const node *n) // ...by more than a NavMeshObstacle or a link
{
    bool entity = n->purr || n->referenced || physics_entity(n) || physics2d_entity(n) || animator_owned(n)
                  || purr_extra_owned(n, &mesh_collider_component) || purr_extra_owned(n, &chunk_viewer_component)
                  || purr_extra_owned(n, &agent_component) || tilemap_entity(n);
    for (int i = 0; !entity && i < n->owned_count; i++) entity = !n->owned[i].removed && n->owned[i].component->identity;
    return entity;
}

static bool entity_itself(const node *n) { return entity_besides(n) || obstacle_entity(n) || link_entity(n); }

#include "unity_children.inc"
#include "unity_names.inc"
#include "unity_actions.inc"
#include "unity_hints.inc"
#include "unity_referenced.inc"
#include "unity_hides.inc"
#include "unity_clip_sets.inc"
#include "unity_animated.inc"
#include "unity_navmeshes.inc"
#include "unity_links.inc"
#include "unity_clip_match.inc"

// An entity's GameObject: one in the match that is an entity by itself (entity_itself), by being under one whose code asks
// what is under it (unity_children.inc), by being on a path the code finds objects by (unity_names.inc), or by being
// saved off with an entity under it (unity_active.inc), or by being the bone of a PurrAnimator's that one is on
// (unity_posed.inc), or as code asks what a plain one answers (unity_plain.inc).
static bool emitted_besides(const node *n)
{
    return entity_itself(n) || children_entity(n) || named_entity(n) || active_between(n) || n->carries_posed;
}

static bool emitted_entity(const node *n)
{
    return (n->plain || emitted_besides(n)) && in_match(n);
}

#include "unity_posed.inc"
#include "unity_plain.inc"

static void name_children(node *n);
static void write_entity(emitter *e, node *n, trs placement, const int depth, const bool transform);

// The entities under `n`: its children that are, and those under its children that aren't, in order.
static void collect(node *n, node ***out, int *count, int *capacity)
{
    for (int i = 0; i < n->child_count; i++) {
        node *c = n->children[i];
        if (!in_match(c)) continue;
        if (emitted_entity(c)) {
            grow((void **)out, capacity, *count, sizeof **out);
            (*out)[(*count)++] = c;
        } else {
            collect(c, out, count, capacity);
        }
    }
}

// One table per group of siblings. It never grows: at most one name is inserted per child.
typedef struct sibling_name {
    const char *name;
    int number;
} sibling_name;

static size_t sibling_mask(const int count)
{
    size_t size = 8;
    while (size < (size_t)count * 2) size *= 2;
    return size - 1;
}

static sibling_name *sibling_slot(sibling_name *table, const size_t mask, const char *name)
{
    size_t i = path_hash(name) & mask;
    while (table[i].name && strcmp(table[i].name, name) != 0) i = (i + 1) & mask;
    return &table[i];
}

// Unity numbers equal names among the actual GameObjects, after all instance overrides.
static void number_children(node *n)
{
    if (n->child_count > 1) {
        sibling_name local[8] = {0};
        const size_t mask = sibling_mask(n->child_count);
        sibling_name *table = mask < 8 ? local : grab((mask + 1) * sizeof *table);
        for (int i = 0; i < n->child_count; i++) {
            node *child = n->children[i];
            sibling_name *slot = sibling_slot(table, mask, child->name);
            slot->name = child->name;
            child->same_name_before = slot->number++;
        }
        if (table != local) free(table);
    }
    for (int i = 0; i < n->child_count; i++) number_children(n->children[i]);
}

// Entity names are unique among the emitted siblings. Remember the next suffix to try for each
// base, still checking for a literal Bullet_2 or one made by another spelling of the same name.
static void name_children(node *n)
{
    node **kids = NULL;
    int count = 0, capacity = 0;
    collect(n, &kids, &count, &capacity);
    if (!count) return;
    sibling_name local[8] = {0};
    const size_t mask = sibling_mask(count);
    sibling_name *table = mask < 8 ? local : grab((mask + 1) * sizeof *table);
    for (int i = 0; i < count; i++) {
        char *name = entity_name(kids[i]->name);
        sibling_name *slot = sibling_slot(table, mask, name);
        if (slot->name) {
            sibling_name *base = slot;
            const size_t size = strlen(name) + 16;
            free(name);
            name = grab(size);
            do {
                snprintf(name, size, "%s_%d", base->name, ++base->number);
                slot = sibling_slot(table, mask, name);
            } while (slot->name);
        }
        *slot = (sibling_name){name, 1};
        free(kids[i]->emitted);
        kids[i]->emitted = name;
    }
    if (table != local) free(table);
    for (int i = 0; i < count; i++) name_children(kids[i]);
    free(kids);
}

// A node's placement relative to the entity above it: through the GameObjects between them that aren't entities.
static trs placement_under(const node *entity_parent, node *n)
{
    trs t = trs_of(n);
    for (node *at = n->parent; at && at != entity_parent; at = at->parent) t = compose(trs_of(at), t);
    return t;
}

// Whether `n` is an object of its scene that the match can have without the scene: one at the top that its code keeps
// across scene loads or some code moves to another scene, or one anywhere that some code puts under another object. A machine that joins later never had the scene, so the map says
// which they are, and a player's build brings a copy of each (PurrCarried)
static bool carried(const emitter *e, const node *n)
{
    if (!e->scene || n == e->root) return false;
    const bool top = !n->parent || n->parent == e->root;
    for (int i = 0; i < n->owned_count; i++) {
        if (n->owned[i].removed) continue;
        for (const map_component *c = n->owned[i].component; c; c = c->above) { // (One above it can be another assembly's)
            if ((top && (c->keeps || c->moves_scene)) || c->taken) return true;
        }
    }
    return false;
}

// What stays an object's own as others come and go before it, for a match saved in one build and loaded in another: its file
// ID in the asset, or where it is in it. A scene's own entity, which no object shows, has none and is always the first
static void node_numbered(emitter *e, const node *n, const char *path, const bool object)
{
    text *t = &e->numbered;
    const bool wraps = t->n - e->line > 120;
    puts_(t, wraps ? ",\n    " : ", ");
    if (wraps) e->line = t->n;
    const ident *own = NULL;
    for (int i = 0; object && i < n->id_count && !own; i++) {
        if (n->ids[i].what == 0 && strcmp(n->ids[i].guid, e->file->guid) == 0) own = &n->ids[i];
    }
    if (own) putf(t, "\"%lld\", ", (long long)own->file_id);
    else if (object) {
        text key = {0};
        putf(&key, "/%s", path);
        put_string(t, key.s);
        puts_(t, ", ");
        free(key.s);
    } else puts_(t, "\"\", ");
    put_string(t, object ? path : "");
}

static void write_entity(emitter *e, node *n, const trs placement, const int depth, const bool transform)
{
    // Which GameObject shows it
    text path = {0};
    puts_(&path, "");
    if (transform) game_object_path(e, n, &path); // Not a scene's own entity, which none does
    if (e->node_count) puts_(&e->nodes, ", ");
    put_json(&e->nodes, path.s);
    node_numbered(e, n, path.s, transform);
    free(path.s);
    if (carried(e, n)) putf(&e->carried, "%s%d", e->carried.n ? ", " : "", e->node_count);
    indent(&e->out, depth);
    plain_write(e, n, placement, e->node_count); // ...which the match only has the place of (unity_plain.inc)
    putf(&e->out, "UnityEngine.Source { asset = %d, node = %d };\n", e->asset, e->node_count++);
    // Its tag, where the game's simulated C# names it
    if (n->tag) {
        indent(&e->out, depth);
        putf(&e->out, "UnityEngine.Tags.%s;\n", n->tag->name);
    }
    names_write(e, n, depth, transform); // ...and the name the code finds it by (unity_names.inc)
    // Its layer, where it isn't Default and the game's simulated C# reads an object's (`gameObject.layer`)
    if (n->layer && (e->p->object_layers || (n->clip_switches && physics_shaped(n)))) {
        indent(&e->out, depth);
        putf(&e->out, "UnityEngine.Layer { value = %d };\n", n->layer);
    }
    active_write(e, n, depth); // Off, where it was saved off (unity_active.inc)
    // Purr's Transform: Unity's placement, with what the PurrEntity says of it over it
    const char *own_transform = NULL;
    for (int i = 0; i < n->component_count; i++) {
        if (strcmp(n->components[i].type, "Transform") == 0) own_transform = n->components[i].values;
    }
    if (transform && !physics_transformless(e, n) && !referenced_unplaced(n)) {
        text values = {0};
        puts_(&values, "localPosition = float3(");
        number(&values, placement.pos[0]);
        puts_(&values, ", ");
        number(&values, placement.pos[1]);
        puts_(&values, ", ");
        number(&values, placement.pos[2]);
        puts_(&values, "), localRotation = quaternion(");
        for (int i = 0; i < 4; i++) {
            if (i) puts_(&values, ", ");
            number(&values, placement.rot[i]);
        }
        puts_(&values, "), localScale = float3(");
        number(&values, placement.scale[0]);
        puts_(&values, ", ");
        number(&values, placement.scale[1]);
        puts_(&values, ", ");
        number(&values, placement.scale[2]);
        puts_(&values, ")");
        char *merged = own_transform ? merge_values(values.s, own_transform) : dup(values.s);
        char *resolved = resolve_values(e, n, merged);
        indent(&e->out, depth);
        // One no PurrEntity lists is the GameObject's own: offered, and kept where code can reach it
        putf(&e->out, "%sTransform { %s };\n", own_transform ? "" : "offered ", resolved);
        free(resolved);
        free(merged);
        free(values.s);
    }
    for (int i = 0; i < n->component_count; i++) {
        const authored *c = &n->components[i];
        if (!c->type[0] || strcmp(c->type, "Transform") == 0) continue;
        indent(&e->out, depth);
        char *name = written_name(e, c->type);
        if (c->values[0]) {
            char *resolved = resolve_values(e, n, c->values);
            putf(&e->out, "%s { %s };\n", name, resolved);
            free(resolved);
        } else {
            putf(&e->out, "%s;\n", name);
        }
        free(name);
    }
    check_identities(e, n);
    for (int i = 0; i < n->owned_count; i++) {
        if (!n->owned[i].removed && !physics_component(n->owned[i].component)) write_owned(e, n, &n->owned[i], depth);
    }
    physics_write(e, n, depth); // Unity's own Rigidbody and colliders (unity_physics.inc)
    physics2d_write(e, n, depth); // ...and its 2D ones (unity_physics2d.inc)
    animator_write(e, n, depth); // ...and the package's PurrAnimator (unity_animators.inc)
    plain_sized_above(e, n, depth); // ...and an agent's or an obstacle's size where its own Transform doesn't say it (unity_plain.inc)
    navmesh_write(e, n, depth, !transform); // ...the NavMeshes baked for it, its PurrNavMeshAgent, its NavMeshObstacle and its links (unity_navmeshes.inc)
    tilemap_write(e, n, depth); // ...its Tilemap and its Grid, where the code uses those (unity_tilemaps.inc)
    // ...and the bone it is of one (unity_posed.inc)
    if (transform && !physics_transformless(e, n) && !referenced_unplaced(n)) posed_write(e, n, depth);
    clip_puts_write(e, n, NULL, depth); // ...and what clips set of it (unity_clip_match.inc)
    const owned *mc = purr_extra_owned(n, &mesh_collider_component);
    if (mc && physics_number(mc, "m_Enabled", 1) != 0) {
        if (!physics_entity(n) && !has_component(n, "Box3D.Body")) {
            indent(&e->out, depth);
            puts_(&e->out, "Box3D.Body { type = Box3D.BodyType.Static };\n");
            indent(&e->out, depth);
            puts_(&e->out, "Box3D.CollisionFilter;\n");
        }
        if (!has_component(n, "Box3D.MeshCollider")) {
            indent(&e->out, depth);
            puts_(&e->out, "Box3D.MeshCollider;\n");
        }
    }
    const owned *cv = purr_extra_owned(n, &chunk_viewer_component);
    if (cv && physics_number(cv, "m_Enabled", 1) != 0 && !has_component(n, "Chunks.Viewer")) {
        const int dim = (int)physics_number(cv, "dimension", 0);
        const int rx = (int)physics_number(cv, "radius.x", 2);
        const int ry = (int)physics_number(cv, "radius.y", 1);
        const int rz = (int)physics_number(cv, "radius.z", 2);
        indent(&e->out, depth);
        putf(&e->out, "Chunks.Viewer { dimension = %d, radius = int3(%d, %d, %d) };\n", dim, rx, ry, rz);
    }
    node **kids = NULL;
    int count = 0, capacity = 0;
    collect(n, &kids, &count, &capacity);
    for (int i = 0; i < count; i++) {
        node *k = kids[i];
        indent(&e->out, depth);
        putf(&e->out, "entity %s // %s\n", k->emitted, k->name);
        indent(&e->out, depth);
        puts_(&e->out, "{\n");
        write_entity(e, k, placement_under(n, k), depth + 1, true);
        indent(&e->out, depth);
        puts_(&e->out, "}\n");
    }
    free(kids);
}

static char *format_name(const char *first, const char *second)
{
    const size_t n = strlen(first) + strlen(second) + 2;
    char *out = grab(n);
    snprintf(out, n, "%s.%s", first, second);
    return out;
}

// The folders an asset is in under Assets, as the tail of its namespace: "Enemies.Bosses" for
// Assets/Enemies/Bosses/Goblin.prefab, each a name as an entity's is; "" for one in Assets itself. A package's has them
// all, Packages.com_studio_props.Enemies. Purr finds it by its file's name alone too while only one has it
// (find_in_folders in check.c).
static char *asset_folders(const char *path)
{
    const char *start = strncmp(path, "Assets/", 7) == 0 ? path + 7 : path;
    text t = {0};
    puts_(&t, "");
    for (const char *at = start;;) {
        const char *slash = strchr(at, '/');
        if (!slash) break;
        const size_t n = (size_t)(slash - at);
        char *raw = grab(n + 1);
        memcpy(raw, at, n);
        char *part = entity_name(raw);
        putf(&t, "%s%s", t.s[0] ? "." : "", part);
        free(part);
        free(raw);
        at = slash + 1;
    }
    return t.s;
}

// The base of an asset's file name, as a prefab's name.
static char *asset_name(const char *path)
{
    const char *base = path;
    for (const char *c = path; *c; c++) {
        if (*c == '/' || *c == '\\') base = c + 1;
    }
    const char *dot = strrchr(base, '.');
    const size_t n = dot ? (size_t)(dot - base) : strlen(base);
    char *raw = grab(n + 1);
    memcpy(raw, base, n);
    char *name = entity_name(raw);
    free(raw);
    return name;
}

// The objects of `n` and under it that have a tag the game's simulated C# names and are no entities, which that code
// can't find by the tag or ask the tag of: how many of each tag, and the first. `entity`: `n` is an entity, as
// write_prefab has them. An object with no tag has Unity's Untagged, which says nothing of it.
static void count_tagged(const project *p, const node *n, const bool entity, int *counts, const node **firsts)
{
    if (n->tag && !entity && strcmp(n->tag->tag, "Untagged") != 0 && !counts[n->tag - p->tags]++) firsts[n->tag - p->tags] = n;
    for (int i = 0; i < n->child_count; i++) {
        if (in_match(n->children[i])) count_tagged(p, n->children[i], emitted_entity(n->children[i]), counts, firsts);
    }
}

// Says each tag of the code's that objects of an asset have without being entities: once a tag for the asset.
static void warn_tagged(const project *p, const asset *a, node **roots, const int count)
{
    if (!p->tag_count) return;
    int *counts = grab(sizeof *counts * (size_t)p->tag_count);
    const node **firsts = grab(sizeof *firsts * (size_t)p->tag_count);
    for (int i = 0; i < count; i++) {
        if (count == 1 && ends_with(a->path, ".prefab")) count_tagged(p, roots[i], true, counts, firsts);
        else if (in_match(roots[i])) count_tagged(p, roots[i], emitted_entity(roots[i]), counts, firsts);
    }
    for (int i = 0; i < p->tag_count; i++) {
        if (!counts[i]) continue;
        char more[64] = "";
        if (counts[i] > 1) snprintf(more, sizeof more, " (and %d more here)", counts[i] - 1);
        say_warning_at(a->local, 0, 0,
                       "%s has the tag '%s' but isn't in the simulation%s, so simulated code can't find it. Give it "
                       "a PurrEntity, or remove the tag", firsts[i]->name, p->tags[i].tag, more);
    }
    free(counts);
    free((void *)firsts);
}

// What an asset's number in UnityEngine.Source stands for, and its nodes' (`nodes`: `, "key", "name"` of each): a match saved
// in a build that had fewer assets, or more, finds each by them (purrc's numberings.c)
static void put_numbered(text *t, const int number, const asset *a, const char *nodes)
{
    putf(t, "[Numbered(\"UnityEngine.Source\", %d, \"%s\", ", number, a->guid);
    put_string(t, a->local);
    putf(t, "%s)]\n", nodes);
}

static char *write_prefab(project *p, const asset *a, node **roots, const int count, const bool scene, const int number,
                          text *map)
{
    referenced_mark(p, a, roots, count); // (held_any and held_root are this asset's until the end)
    for (int i = 0; i < count; i++) clip_marks(p, roots[i]);
    for (int i = 0; i < count; i++) {
        if (roots[i] == held_root || in_match(roots[i])) posed_marks(roots[i]);
    }
    emitter e = {p, a, roots[0], {0}, number, {0}, 0, NULL, NULL, scene, false};
    const bool under_one = scene || count != 1;
    if (under_one) {
        // A scene's roots go under an entity of its own: the scene's
        e.root = new_node();
        for (int i = 0; i < count; i++) {
            roots[i]->parent = NULL;
            add_child(e.root, roots[i]);
        }
    }
    plain_marks(&e);
    warn_tagged(p, a, roots, count);
    puts_(&e.nodes, "");
    puts_(&e.numbered, "");
    char *name = asset_name(a->local);
    char *folders = asset_folders(a->local);
    e.folders = folders;
    putf(&e.out, "// From %s, as Purr's package for Unity writes it (PurrEntity)\n", a->local);
    // A prefab's is UnityEngine.Prefabs.Folders.Name; a scene's, UnityEngine.SceneContents.Folders.Name, what its
    // scene type, UnityEngine.Scenes.Folders.Name, loads (unity_declarations)
    putf(&e.out, "namespace UnityEngine.%s%s%s;\n\n", scene ? "SceneContents" : "Prefabs", folders[0] ? "." : "", folders);
    const size_t declared = e.out.n;
    putf(&e.out, "prefab %s\n{\n", name);
    if (under_one) {
        node *top = e.root;
        free(top->name);
        top->name = dup(name);
        number_children(top);
        name_children(top);
        write_entity(&e, top, trs_of(top), 1, false);
        physics_said(&e, top); // Unity's own physics components (unity_physics.inc)
        settings_said(&e); // ...and the settings of them that do nothing (unity_settings.inc)
        obstacles_said(&e, top); // ...its NavMeshObstacles and links that aren't the match's (unity_navmeshes.inc)
        tilemaps_said(&e, top); // ...and its Tilemaps the match hasn't got as they are (unity_tilemaps.inc)
        hides_said(&e, top); // ...and a collider on what this machine's code hides (unity_hides.inc)
        animated_said(&e, top); // ...or on what an Animator of Unity's moves (unity_animated.inc)
        hints_asset(&e, true); // ...and the editor's record of each object (unity_hints.inc)
        wired_said(&e); // ...and what a click calls that changes the match (unity_wired.inc)
        top->child_count = 0; // The roots are the caller's
        free_node(top);
    } else {
        e.root = roots[0];
        number_children(roots[0]);
        name_children(roots[0]);
        write_entity(&e, roots[0], trs_of(roots[0]), 1, true);
        physics_said(&e, roots[0]);
        settings_said(&e);
        obstacles_said(&e, roots[0]);
        tilemaps_said(&e, roots[0]);
        hides_said(&e, roots[0]);
        animated_said(&e, roots[0]);
        hints_asset(&e, false);
        wired_said(&e);
    }
    puts_(&e.out, "}\n");
    // Before `prefab`: what its number and its nodes' stand for (numbered)
    text whole = {0};
    put(&whole, e.out.s, declared);
    put_numbered(&whole, number, a, e.numbered.s);
    puts_(&whole, e.out.s + declared);
    free(e.out.s);
    free(e.numbered.s);
    held_any = false;
    held_root = NULL;
    free(name);
    free(folders);
    if (number) puts_(map, ",");
    puts_(map, "\n    {\"guid\": ");
    put_json(map, a->guid);
    puts_(map, ", \"path\": ");
    put_json(map, untitled(a->local) ? "" : a->local);
    putf(map, ", \"scene\": %s, \"nodes\": [%s]", scene ? "true" : "false", e.nodes.s);
    if (e.carried.n) putf(map, ", \"carried\": [%s]", e.carried.s);
    if (e.plain.n) putf(map, ", \"plain\": [%s], \"plainPlaces\": [%s]", e.plain.s, e.plain_places.s);
    if (e.plain_reached.n) putf(map, ", \"plainReached\": [%s]", e.plain_reached.s);
    puts_(map, "}");
    free(e.nodes.s);
    free(e.carried.s);
    free(e.plain.s);
    free(e.plain_places.s);
    free(e.plain_reached.s);
    return whole.s;
}

// ---------------------------------------------------------------------------
// The match's Unity scenes (UNITY_SOURCE_PATH's declarations)

typedef struct unity_scene {
    int number;  // The asset's in the map, as UnityEngine.Source has it
    char *name;  // Its name under UnityEngine.Scenes and UnityEngine.SceneContents: its folders' and its own, "Sample.Bonus"
    char *base;  // ...its own: the file's, "Bonus"
    char *ns;    // ...and its folders', "Sample", or ""
    char *handler; // What its Fill handler is called after: the name, with '_' for each '.'
    // Its Purr scene's name, in UnityEngine.Scenes and its folders' namespace: the file's, but "Main_" for a Unity
    // scene named Main (a new project's first scene, often). A game has one `scene Main`, in whichever namespace,
    // which is where its match starts (check.c), and a Unity scene is none: purr or the game declares that one.
    char *scene;
    char *scene_name; // ...with its folders: "Sample.Bonus", "Scenes.Main_"
    char guid[33];
    char *path;  // Assets/Sample/Bonus.unity
    int build;   // Its index among Build Settings' enabled scenes (SceneManager's buildIndex), or -1
} unity_scene;

// Build Settings' enabled scenes, in their order: what SceneManager.LoadScene finds by index and by name
typedef struct build_scenes {
    char (*guids)[33];
    int count;
} build_scenes;

// The scenes Build Settings has on, as ProjectSettings/EditorBuildSettings.asset says, in order: the first is the one a
// player starts with, and each one's place is its buildIndex.
static build_scenes read_build_scenes(project *p)
{
    build_scenes b = {0};
    int capacity = 0;
    char *body = settings_text(p, "EditorBuildSettings.asset");
    yaml_file f;
    if (!body || !yaml_read(body, &f)) {
        free(body);
        return b;
    }
    free(body);
    for (int d = 0; d < f.count && !b.count; d++) {
        const yaml_node *scenes = yaml_get(f.documents[d].body, "m_Scenes");
        for (int i = 0; scenes && scenes->kind == YAML_SEQ && i < scenes->count; i++) {
            if (yaml_number(scenes->items[i], "enabled", 0) == 0) continue;
            // The editor recognizes the opening scene by path, but Begin loads it by GUID. Recreating
            // the scene can leave the old GUID in the list even after assigning the same path again.
            const char *path = yaml_text(scenes->items[i], "path", "");
            const char *guid = yaml_text(scenes->items[i], "guid", "");
            for (int j = 0; j < p->groups[META_BAKE].count; j++) {
                const asset *a = &p->groups[META_BAKE].items[j];
                if (strcmp(a->local, path) != 0) continue;
                if (strcmp(a->guid, guid) != 0) {
                    say_error_at("ProjectSettings/EditorBuildSettings.asset", 0, 0, "the GUID for %s in the scene list "
                                 "doesn't match its .meta file. Remove the scene from the build list and add it again "
                                 "at the same position, then rebuild", path);
                    p->failed = true;
                }
                break;
            }
            grow((void **)&b.guids, &capacity, b.count, sizeof *b.guids);
            snprintf(b.guids[b.count++], 33, "%s", guid);
        }
    }
    yaml_free(&f);
    return b;
}

// Whether the game's lowered C# loads a scene (SceneManager.LoadScene and the like), or
// reads which the match has: only then are Build Settings' scenes without simulated objects the match's too, and the
// loads' code declared. It reads what the match's scenes are (GetActiveScene().name, sceneCount,
// Match.timeSinceLevelLoad) where it is handed SceneLoads.Scenes, or asks how many scenes Build Settings has.
static bool csharp_loads_scenes(const project *p)
{
    return csharp_says(p, (const char *const[]){"UnityEngine.LoadScene", "UnityEngine.LoadedScene", "SceneLoads.Scenes", "UnityEngine.BuildSceneCount", NULL});
}

// UnityEngine.Source, and with the project's scenes of Purr entities: which the match has loaded (Unity loads and unloads
// them as it does), Build Settings' first as Main starts, as a player build starts with it, and the editor's command
// to have the scenes it has open, which only the match's first player can send: the server's as the match started.
// A scene's name as SceneManager.LoadScene takes it: its file's ("Level2"), its path ("Assets/Scenes/Level2.unity") or
// that without Assets/ and .unity ("Scenes/Level2"), as a Purr condition on `name`
static void name_condition(text *t, const unity_scene *u)
{
    puts_(t, "name == ");
    put_json(t, u->base);
    puts_(t, " || name == ");
    put_json(t, u->path);
    const size_t length = strlen(u->path);
    if (length > 13 && strncmp(u->path, "Assets/", 7) == 0 && strcmp(u->path + length - 6, ".unity") == 0) {
        char *bare = dup(u->path + 7);
        bare[length - 13] = '\0';
        puts_(t, " || name == ");
        put_json(t, bare);
        free(bare);
    }
}

// What simulated code's SceneManager does: a
// request, sent to the world, which SceneLoads.Scenes takes at the end of the tick in its
// turn. A load of one scene alone unloads the others the match loaded (never Main, nor what's in no scene) and has each
// player join the new one again.
// What SceneLoads has a scene by, and what a Scene of simulated code's is: one more than its asset's number, so that 0, a
// Scene no code set, is none, as Unity's default Scene is invalid, with an empty name and path
static int scene_number(const unity_scene *u) { return u->number + 1; }

static void scene_loads(text *t, const unity_scene *scenes, const int count, const int build_count)
{
    puts_(t, "\n    // SceneManager.LoadScene, LoadSceneAsync and UnloadSceneAsync of simulated code: `mode` is 0 to load a scene alone,\n"
             "    // 1 beside the others (LoadSceneMode.Additive) and 2 to unload it; `again` finds it from the active scene's index\n"
             "    event SceneRequest\n    {\n        int index;\n        string name;\n        int mode;\n        bool again;\n    }\n"
             "\n    void LoadSceneAt(int index, int mode)\n    {\n        Send(SceneRequest { index = index, mode = mode });\n    }\n"
             "\n    void LoadSceneNamed(string name, int mode)\n    {\n        Send(SceneRequest { index = -1, name = name, mode = mode });\n    }\n"
             "\n    // The active scene again (offset 0: a restart, even of a scene Build Settings doesn't list), or the one `offset`\n"
             "    // after it in Build Settings\n"
             "    void LoadSceneAgain(int offset, int mode)\n    {\n        Send(SceneRequest { index = offset, mode = mode, again = true });\n    }\n");
    // Build Settings' scenes by their index, and by their names: each its number, 0 for none
    puts_(t, "\n    int BuildScene(int index)\n    {\n");
    for (int i = 0; i < count; i++) {
        if (scenes[i].build >= 0) putf(t, "        if (index == %d) return %d;\n", scenes[i].build, scene_number(&scenes[i]));
    }
    puts_(t, "        return 0;\n    }\n\n    int SceneBuildIndex(int scene)\n    {\n");
    for (int i = 0; i < count; i++) {
        if (scenes[i].build >= 0) putf(t, "        if (scene == %d) return %d;\n", scene_number(&scenes[i]), scenes[i].build);
    }
    puts_(t, "        return -1;\n    }\n\n    int BuildSceneNamed(string name)\n    {\n");
    for (int i = 0; i < count; i++) {
        if (scenes[i].build < 0) continue;
        puts_(t, "        if (");
        name_condition(t, &scenes[i]);
        putf(t, ") return %d;\n", scene_number(&scenes[i]));
    }
    puts_(t, "        return 0;\n    }\n\n    int SceneNamed(string name)\n    {\n");
    for (int i = 0; i < count; i++) {
        puts_(t, "        if (");
        name_condition(t, &scenes[i]);
        putf(t, ") return %d;\n", scene_number(&scenes[i]));
    }
    // What simulated code reads of the match's scenes (Lowerer.Identity.Scenes.cs)
    puts_(t, "        return 0;\n    }\n\n    string SceneName(int scene)\n    {\n");
    for (int i = 0; i < count; i++) {
        putf(t, "        if (scene == %d) return ", scene_number(&scenes[i]));
        put_json(t, scenes[i].base);
        puts_(t, ";\n");
    }
    puts_(t, "        return \"\";\n    }\n\n    string ScenePath(int scene)\n    {\n");
    for (int i = 0; i < count; i++) {
        putf(t, "        if (scene == %d) return ", scene_number(&scenes[i]));
        put_json(t, scenes[i].path);
        puts_(t, ";\n");
    }
    putf(t, "        return \"\";\n    }\n"
            "\n    int BuildSceneCount()\n    {\n        return %d;\n    }\n"
            "\n    int ActiveScene(SceneLoads.Scenes scenes)\n    {\n        return scenes.current;\n    }\n"
            "\n    bool SceneLoaded(SceneLoads.Scenes scenes, int scene)\n    {\n        return scenes.loaded.Has(scene);\n    }\n"
            "\n    // SceneManager.sceneCount, GetSceneAt (in the order the scenes were loaded), GetSceneByName and GetSceneByBuildIndex:\n"
            "    // of the scenes the match has loaded, as Unity's are of the scenes it has\n"
            "    int LoadedSceneCount(SceneLoads.Scenes scenes)\n    {\n        return scenes.loaded.count;\n    }\n"
            "\n    int LoadedSceneAt(SceneLoads.Scenes scenes, int index)\n    {\n        mut int at = 0;\n"
            "        foreach (var entry in scenes.loaded)\n        {\n            if (at == index) return entry.key;\n            at += 1;\n        }\n"
            "        return 0;\n    }\n"
            "\n    int LoadedSceneNamed(SceneLoads.Scenes scenes, string name)\n    {\n        var scene = SceneNamed(name);\n"
            "        return SceneLoaded(scenes, scene) ? scene : 0;\n    }\n"
            "\n    int LoadedSceneIndexed(SceneLoads.Scenes scenes, int index)\n    {\n        var scene = BuildScene(index);\n"
            "        return SceneLoaded(scenes, scene) ? scene : 0;\n    }\n"
            "\n    // The scene's own entity, which SceneManager.MoveGameObjectToScene moves an object to; none for one not loaded\n"
            "    Entity LoadedSceneEntity(SceneLoads.Scenes scenes, int scene)\n    {\n        if (!scenes.loaded.Has(scene)) return default;\n"
            "        return scenes.loaded[scene];\n    }\n", build_count);
    putf(t, "\n    event(SceneRequest request) SceneAsked(mut SceneLoads.Scenes scenes, Time time)\n    {\n"
            "        mut int scene = 0;\n"
            "        if (request.again) scene = request.index == 0 ? scenes.current : BuildScene(SceneBuildIndex(scenes.current) + request.index);\n"
            "        else if (request.index >= 0) scene = BuildScene(request.index);\n"
            "        else scene = BuildSceneNamed(request.name);\n"
            "        // One to unload is open, which one the editor opened is without being in Build Settings\n"
            "        if (scene == 0 && request.mode == 2 && request.index < 0) scene = LoadedSceneNamed(scenes, request.name);\n"
            "        if (scene == 0)\n        {\n"
            "            // As Unity says it, once: a name or an index worked out as the game runs that Build Settings doesn't have\n"
            "            if (request.index >= 0 && !request.again) Debug.Log($\"Cannot load scene: invalid build index {request.index}. Build Settings has %d scenes\");\n"
            "            else if (request.again) Debug.Log($\"Cannot load scene: no scene is at build index {SceneBuildIndex(scenes.current) + request.index}. Build Settings has %d scenes\");\n"
            "            else Debug.Log(\"Scene '\" + request.name + \"' couldn't be loaded because it has not been added to the build settings. Add it in File > Build Profiles\");\n"
            "            return;\n        }\n"
            "        if (request.mode == 2) scenes.Unload(scene);\n"
            "        else if (request.mode == 1) scenes.Beside(scene);\n"
            "        else\n        {\n"
            "            scenes.UnloadOthers(0);\n"
            "            scenes.Opened(scene, SceneLoads.Load(scene), time.now);\n"
            "        }\n    }\n", build_count, build_count);
}

// The scenes Build Settings has, for a message: "Menu (0), Level1 (1)", or "none"
static char *build_list(const unity_scene *scenes, const int count, const int build_count)
{
    text t = {0};
    for (int b = 0; b < build_count; b++) {
        for (int i = 0; i < count; i++) {
            if (scenes[i].build == b) putf(&t, "%s%s (%d)", t.s ? ", " : "", scenes[i].base, b);
        }
    }
    if (!t.s) puts_(&t, "none");
    return t.s;
}

static bool scene_has_name(const unity_scene *u, const char *name)
{
    if (strcmp(name, u->base) == 0 || strcmp(name, u->path) == 0) return true;
    const size_t length = strlen(u->path), given = strlen(name);
    return length > 13 && given == length - 13 && strncmp(u->path, "Assets/", 7) == 0 && strncmp(u->path + 7, name, given) == 0;
}

// The lowered C#'s loads of a scene by a constant, UnityEngine.LoadSceneNamed("Level2", ...) and
// UnityEngine.LoadSceneAt(7, ...): each one Build Settings doesn't have is an error at its line of the lowered file,
// which the editor says at the C# line it came from (its .purr.map). A name or index worked out as the game runs is
// the request's handler's to find (scene_loads), as Unity finds it.
static bool scenes_named(const unity_sources *out, const unity_scene *scenes, const int count, const int build_count)
{
    bool ok = true;
    const size_t folder = strlen(UNITY_CSHARP_FOLDER);
    for (int k = 0; k < out->count; k++) {
        const unity_source *source = &out->items[k];
        if (!source->text || strncmp(source->path, UNITY_CSHARP_FOLDER, folder) != 0) continue;
        static const char *const calls[] = {"UnityEngine.LoadSceneNamed(\"", "UnityEngine.LoadSceneAt("};
        for (int which = 0; which < 2; which++) {
            for (const char *at = strstr(source->text, calls[which]); at; at = strstr(at + 1, calls[which])) {
                const char *v = at + strlen(calls[which]);
                int line = 1, column = 1;
                for (const char *c = source->text; c < at; c++) {
                    if (*c == '\n') {
                        line++;
                        column = 1;
                    } else column++;
                }
                if (which == 0) {
                    text name = {0};
                    for (; *v && *v != '"'; v++) {
                        if (*v == '\\' && v[1]) v++;
                        putf(&name, "%c", *v);
                    }
                    if (*v != '"' || (v[1] != ',' && v[1] != ')')) {
                        free(name.s);
                        continue; // Not a constant alone
                    }
                    bool found = false;
                    for (int i = 0; i < count && !found; i++) found = scenes[i].build >= 0 && scene_has_name(&scenes[i], name.s ? name.s : "");
                    if (!found) {
                        char *list = build_list(scenes, count, build_count);
                        say_error_at(source->path, line, column,
                                     "SceneManager can't load \"%s\": Build Settings has no scene by that name "
                                     "(it has %s). Add the scene in File > Build Profiles, or name one it has",
                                     name.s ? name.s : "", list);
                        free(list);
                        ok = false;
                    }
                    free(name.s);
                } else {
                    if (*v < '0' || *v > '9') continue; // Worked out as the game runs
                    int index = 0;
                    for (; *v >= '0' && *v <= '9' && index < 100000; v++) index = index * 10 + (*v - '0');
                    if (*v != ',' && *v != ')') continue;
                    bool found = false;
                    for (int i = 0; i < count && !found; i++) found = scenes[i].build == index;
                    if (!found) {
                        char *list = build_list(scenes, count, build_count);
                        say_error_at(source->path, line, column,
                                     "SceneManager can't load the scene at build index %d: Build Settings has "
                                     "%d (%s). Add the scene in File > Build Profiles, or use an index it has", index,
                                     build_count, list);
                        free(list);
                        ok = false;
                    }
                }
            }
        }
    }
    return ok;
}

// `whole`: a Unity project's own, whose types are the same with no scene as with any
static char *unity_declarations(const project *p, const unity_scene *scenes, const int count, const char *first, const bool loads,
                                const int build_count, const bool whole)
{
    text t = {0};
    puts_(&t, "// What Purr's package for Unity needs of the match: which of Unity's GameObjects shows an entity, and which of\n"
              "// Unity's scenes the match has\n"
              "namespace UnityEngine\n{\n    component Source\n    {\n        [Number(\"UnityEngine.Source\")] int asset = -1; // -1: none, as of one that's gone\n"
              "        [Number(\"UnityEngine.Source\", 0)] int node = -1; // Which of its objects\n    }\n");
    // Declared whatever the scenes hold: Unity compiles C# written of the game's types (unity_code.c), and would compile
    // it again as a scene's first simulated object came or its last went. A Transform is a component of the game's
    // only where something names it, as the alias at the end does
    // A first import can have scene calls before the editor script creates any assets.
    if (count || loads || whole) {
        bool keeps = false;
        for (int i = 0; i < p->component_count; i++) keeps |= p->components[i].keeps != NULL;
        // (DontDestroyOnLoad and SceneManager.MoveGameObjectToScene take an object out from under its scene's)
        keeps |= csharp_says(p, (const char *const[]){"Scene.Move(", NULL});
        if (keeps) puts_(&t, "\n    [SceneContainer] component SceneContainer { }\n");
        // Which of the project's scenes the match has loaded is SceneLoads.Scenes', each by its number (scene_number). The
        // machine that runs the match chooses them, with a player in it or without ([HostOnly]), or the player who opened it
        for (int i = 0; first && i < count; i++) {
            if (strcmp(scenes[i].name, first) != 0) continue;
            putf(&t, "\n    // Build Settings' first scene, which a player build starts with\n"
                     "    event(EarlySpawned) Begin(with Main, mut SceneLoads.Scenes scenes%s)\n    {\n"
                     "        if (scenes.loaded.count > 0) return; // The editor's, opened before\n"
                     "        scenes.Beside(%d);\n", loads ? ", Time time" : "", scene_number(&scenes[i]));
            if (loads) putf(&t, "        scenes.current = %d;\n        scenes.loadedAt = time.now;\n", scene_number(&scenes[i]));
            puts_(&t, "    }\n");
        }
        putf(&t, "\n    // The editor's, as Play starts there: a scene it has open, by its asset's number, in the match's opening; `only`\n"
                  "    // unloads the others. The first player's, which comes with the match's start, before its PlayerJoined does, or\n"
                  "    // no player's: a scene the network of the machine that runs the match loaded there\n"
                  "    [HostOnly] command(int asset, bool only) OpenScene(mut SceneLoads.Scenes scenes, PlayerID sender%s)\n    {\n"
                  "        if (sender != default && !scenes.Starts(sender)) return;\n", loads ? ", Time time" : "");
        // The active scene: the one opened alone, as Play starts in it, or the first opened
        if (loads) {
            puts_(&t, "        if (only || scenes.current == 0)\n        {\n            scenes.current = asset + 1;\n"
                      "            scenes.loadedAt = time.now;\n        }\n");
        }
        puts_(&t, "        if (only) scenes.UnloadOthers(asset + 1);\n"
                  "        scenes.Beside(asset + 1);\n    }\n");
        // ...and one that machine unloaded through what carries the match there (PurrNet's scene module, in Unity):
        // never a scene closed by hand, which is its own doing
        puts_(&t, "\n    // The same machine's: a scene the network its match is on unloaded there, which the match has no more\n"
                  "    [HostOnly] command(int asset) CloseScene(mut SceneLoads.Scenes scenes, PlayerID sender)\n    {\n"
                  "        if (sender != default && !(scenes.started && sender == scenes.starter)) return;\n"
                  "        scenes.Unload(asset + 1);\n    }\n");
        if (loads) scene_loads(&t, scenes, count, build_count);
        // Each scene's entities, its prefab's, as it loads
        for (int i = 0; i < count; i++) {
            putf(&t, "\n    event(EarlySpawned) Fill%s(with UnityEngine.Scenes.%s)\n    {\n        Spawn(UnityEngine.SceneContents.%s%s);\n    }\n",
                 scenes[i].handler, scenes[i].scene_name, scenes[i].name, keeps ? ", UnityEngine.SceneContainer { }" : "");
        }
    }
    puts_(&t, "}\n");
    // In a namespace of its own, where it hides no class of the game's from a scene's text
    if (whole) puts_(&t, "\nnamespace UnityEngine.Names\n{\n    using Placed = Transform;\n}\n");
    // The scenes, as Purr's: what game code loads (Scene.Load(UnityEngine.Scenes.Level)) and filters by (with scene ...)
    if (count) puts_(&t, "\n// The project's Unity scenes, as Purr's, each in its folders' namespace\n");
    for (int i = 0; i < count; i++) {
        putf(&t, "namespace UnityEngine.Scenes%s%s\n{\n    [SceneNumber(%d, \"%s\", ", scenes[i].ns[0] ? "." : "",
             scenes[i].ns, scene_number(&scenes[i]), scenes[i].guid);
        put_string(&t, scenes[i].path);
        putf(&t, ")] scene %s { } // %s.unity\n}\n", scenes[i].scene, scenes[i].base);
    }
    // The game's types a prefab's or a scene's text can't name plainly (written_name), each by a name of its own: in a
    // namespace that declares nothing else, its target is the game's
    if (p->shared_count) {
        puts_(&t, "\n// The game's types that share a name with one of Unity's prefabs or scenes, or with one of the build's own: an\n"
                  "// asset's text means that one by the name, and writes the game's by its name here\n");
    }
    for (int i = 0; i < p->shared_count; i++) {
        putf(&t, "namespace PurrGame.%s\n{\n    using %s = %s;\n}\n", p->shared[i], shared_alias(p->shared[i]), p->shared[i]);
    }
    return t.s;
}
// ---------------------------------------------------------------------------

static void stamp_file_value(unsigned long long *h, const char *path, const uint64_t stamp)
{
    for (const char *c = path; *c; c++) *h = (*h ^ (unsigned char)*c) * 0x100000001B3ull;
    *h = (*h ^ stamp) * 0x100000001B3ull;
}

static void stamp_file(void *user, const char *path)
{
    stamp_file_value(user, path, disk_stamp(path));
}

typedef struct stamp_entry {
    char *path;
    uint64_t stamp;
} stamp_entry;

typedef struct stamp_bucket {
    stamp_entry *items;
    int count, capacity;
} stamp_bucket;

static void stamp_collect(void *user, const char *path, const int ext, const uint64_t stamp)
{
    stamp_bucket *b = (stamp_bucket *)user + ext;
    grow((void **)&b->items, &b->capacity, b->count, sizeof *b->items);
    b->items[b->count++] = (stamp_entry){dup(path), stamp};
}

static const char *const stamped_extensions[] = {".prefab", ".unity", ".meta", ".asset", ".inputactions"};
#define STAMPED_EXTENSIONS ((int)(sizeof stamped_extensions / sizeof stamped_extensions[0]))

// Build Settings, whose first scene the match starts with; Physics' and Physics 2D's settings, which the match falls by
// (unity_physics.inc, unity_physics2d.inc); Tags and Layers, whose layers the code names (unity_physics.inc); the Input
// Manager's, whose names it reads (unity_input.inc); the NavMeshes' agent types and areas (unity_navmeshes.inc); and the
// package's own page of the match's settings (unity_match.inc). Not the game's components as Unity has them, which their
// YAML is read by: a build writes those, and reads what the .purr files say of them (build.c, find_components)
static const char *const stamped_files[] = {"ProjectSettings/EditorBuildSettings.asset", "ProjectSettings/DynamicsManager.asset",
    "ProjectSettings/Physics2DSettings.asset", "ProjectSettings/TagManager.asset", "ProjectSettings/InputManager.asset",
    "ProjectSettings/NavMeshAreas.asset", UNITY_MATCH_PATH};
#define STAMPED_FILES ((int)(sizeof stamped_files / sizeof stamped_files[0]))

void unity_assets_say_reads(const char *assets)
{
    text kinds = {0};
    for (int i = 0; i < STAMPED_EXTENSIONS; i++) putf(&kinds, "%s%s", i ? " " : "", stamped_extensions[i]);
    char *absolute = path_absolute(assets);
    char *project = path_dir(absolute);
    say_read(absolute, kinds.s);
    for (int i = 0; i < STAMPED_FILES; i++) {
        char *file = path_join(project, stamped_files[i]);
        say_read(file, NULL);
        free(file);
    }
    // ...and the project's packages, but those Unity fetched, which never change
    int count = 0;
    disk_package *packages = disk_packages(project, &count);
    for (int i = 0; i < count; i++) {
        if (!packages[i].fetched) say_read(packages[i].folder, kinds.s);
    }
    disk_packages_free(packages, count);
    free(project);
    free(absolute);
    free(kinds.s);
}

// The files in `dir` that a bake reads
static void stamp_assets_in(unsigned long long *h, const char *dir)
{
    // Each kind's files in one order, whatever the walk's, and stamped by it
    stamp_bucket buckets[STAMPED_EXTENSIONS] = {0};
    disk_find_multi(dir, stamped_extensions, STAMPED_EXTENSIONS, stamp_collect, buckets);
    for (int e = 0; e < STAMPED_EXTENSIONS; e++) {
        for (int i = 0; i < buckets[e].count; i++) {
            stamp_file_value(h, buckets[e].items[i].path, buckets[e].items[i].stamp);
            free(buckets[e].items[i].path);
        }
        free(buckets[e].items);
    }
}

unsigned long long unity_assets_stamp(const char *assets)
{
    unsigned long long h = 0xCBF29CE484222325ull;
    char *dir = path_join(assets, "");
    stamp_assets_in(&h, dir);
    char *absolute = path_absolute(assets);
    char *project = path_dir(absolute);
    for (int i = 0; i < STAMPED_FILES; i++) {
        char *file = path_join(project, stamped_files[i]);
        stamp_file(&h, file);
        free(file);
    }
    // ...and the editor's unsaved copies
    char *unsaved = path_join(project, UNITY_UNSAVED_FOLDER);
    if (disk_is_dir(unsaved)) stamp_assets_in(&h, unsaved);
    free(unsaved);
    // ...and the project's packages: which there are, and what is in those that can change
    int count = 0;
    disk_package *packages = disk_packages(project, &count);
    for (int i = 0; i < count; i++) {
        stamp_file_value(&h, packages[i].name, packages[i].fetched);
        stamp_file_value(&h, packages[i].folder, 0);
        if (!packages[i].fetched) stamp_assets_in(&h, packages[i].folder);
    }
    disk_packages_free(packages, count);
    free(project);
    free(absolute);
    free(dir);
    return h;
}

// The folder the analyzer writes the game's lowered C# to, from the project's
static char *csharp_folder(const char *assets)
{
    char *absolute = path_absolute(assets);
    char *project = path_dir(absolute);
    char *folder = path_join(project, UNITY_CSHARP_FOLDER);
    free(project);
    free(absolute);
    return folder;
}

unsigned long long unity_csharp_stamp(const char *assets)
{
    unsigned long long h = 0xCBF29CE484222325ull;
    char *folder = csharp_folder(assets);
    disk_find(folder, ".purr", stamp_file, &h);
    disk_find(folder, UNITY_IDENTITIES_SUFFIX, stamp_file, &h); // ...and its simulated classes, which assets are read by
    free(folder);
    return h;
}

unsigned long long unity_csharp_maps_stamp(const char *assets)
{
    unsigned long long h = 0xCBF29CE484222325ull;
    char *folder = csharp_folder(assets);
    disk_find(folder, ".map", stamp_file, &h);
    free(folder);
    return h;
}

unsigned long long unity_meshes_stamp(const char *assets)
{
    unsigned long long h = 0xCBF29CE484222325ull;
    char *absolute = path_absolute(assets);
    char *project = path_dir(absolute);
    char *folder = path_join(project, MESH_EXPORTS);
    disk_find(folder, ".mesh", stamp_file, &h);
    disk_find(folder, ".terrain", stamp_file, &h);  // ...and the terrains' (unity_meshes.inc, terrain_shape)
    disk_find(folder, ".shapes2d", stamp_file, &h); // ...and a scene's tilemaps' and composites' (unity_physics2d.inc)
    disk_find(folder, ".navmesh", stamp_file, &h);  // ...and the NavMeshes' (unity_navmeshes.inc)
    disk_find(folder, ".tiles", stamp_file, &h);    // ...and the Tilemaps', their tiles' and what a composite merges besides (unity_tilemaps.inc)
    disk_find(folder, ".tile", stamp_file, &h);
    disk_find(folder, ".rest2d", stamp_file, &h);
    free(folder);
    // ...and the controllers and clips the editor exported for PurrAnimators (unity_animators.inc)
    folder = path_join(project, ANIMATOR_EXPORTS);
    disk_find(folder, ".purr", stamp_file, &h);
    disk_find(folder, ".txt", stamp_file, &h);
    disk_find(folder, ".clip", stamp_file, &h);
    free(folder);
    // ...and the models' objects it exported for their instances (unity_models.inc)
    folder = path_join(project, MODEL_EXPORTS);
    disk_find(folder, ".prefab", stamp_file, &h);
    free(folder);
    free(project);
    free(absolute);
    return h;
}

static void count_file(void *user, const char *path)
{
    (void)path;
    (*(int *)user)++;
}

bool unity_csharp_any(const char *assets)
{
    int count = 0;
    char *folder = csharp_folder(assets);
    disk_find(folder, ".purr", count_file, &count);
    free(folder);
    return count > 0;
}

typedef struct csharp_files {
    unity_sources *out;
    int *capacity;
    bool failed;
} csharp_files;

// One assembly's lowered C#, named as messages say it is: UNITY_CSHARP_FOLDER and its file's name
static void add_csharp(void *user, const char *path)
{
    csharp_files *c = user;
    size_t size = 0;
    char *bytes = disk_read(path, &size);
    if (!bytes) {
        say_error_at(path, 0, 0, "can't read this file, generated from the game's C#. Recompile in Unity");
        c->failed = true;
        return;
    }
    char *source = grab(size + 1);
    memcpy(source, bytes, size);
    free(bytes);
    const char *name = path + strlen(path);
    while (name > path && name[-1] != '/' && name[-1] != '\\') name--;
    text named = {0};
    putf(&named, "%s%s", UNITY_CSHARP_FOLDER, name);
    grow((void **)&c->out->items, c->capacity, c->out->count, sizeof *c->out->items);
    c->out->items[c->out->count++] = (unity_source){named.s, source, NULL};
}

typedef struct dup_key {
    int index;
    bool scene;
    char *folders;
    char *name;
} dup_key;

static int compare_dup_keys(const void *a, const void *b)
{
    const dup_key *x = a, *y = b;
    if (x->scene != y->scene) return x->scene ? 1 : -1;
    int c = strcmp(x->folders, y->folders);
    if (c) return c;
    c = strcmp(x->name, y->name);
    if (c) return c;
    return (x->index > y->index) - (x->index < y->index);
}

#include "unity_kept_bake.inc"

static void free_asset(asset *a)
{
    yaml_free(&a->yaml);
    free(a->path);
    free(a->local);
    for (int j = 0; j < a->root_has_count; j++) free(a->root_has[j]);
    free(a->root_has);
    free(a->root_ids);
    free_kept_source(a);
    animated_free(a);
}

// Reads `p`'s assets into `b`: everything of the project's but its lowered C#. All it reads is read through
// unity_reads.h, which notes it, and all it warns of is kept with it (bake_said). False after saying what's wrong.
static bool bake_assets(const project *of, const unity_package *packages, const int package_count, bake *b)
{
    project p = *of;
    p.assets = dup(of->assets);
    *b = (bake){0};
    unity_sources *const out = &b->out;
    bake_said = say_so_far();
    {
        text unsaved_dir = {0};
        put(&unsaved_dir, p.assets, p.project_length);
        puts_(&unsaved_dir, UNITY_UNSAVED_FOLDER);
        p.has_unsaved = disk_is_dir(unsaved_dir.s);
        free(unsaved_dir.s);
    }
    meshes_begin(&p); // What the MeshColliders it reads name (unity_meshes.inc)
    animators_begin(&p); // ...and the PurrAnimators (unity_animators.inc)
    clip_sets_begin(); // ...and what its clips set
    navmeshes_begin(&p); // ...and the NavMeshSurfaces (unity_navmeshes.inc)
    tilemaps_begin(&p); // ...and the Tilemaps (unity_tilemaps.inc)
    if (!unity_mappings_read(packages, package_count, &p.mappings)) p.failed = true;
    read_components(&p); // Before walking Assets so we know whether ScriptableObject .asset metas are needed
    static const char *const walk_exts[1] = {".meta"};
    disk_find_multi(p.assets, walk_exts, 1, index_project_entry, &p);
    const char *times = sys_env("PURRC_TIMES");
    p.profile = times && times[0] != '0';
    load_metas(&p, META_BAKE);
    add_untitled(&p);
    const asset_group *bake = &p.groups[META_BAKE];
    ahead_begin(&p);
    read_rows(&p); // Before the prefabs and scenes, whose fields may name them
    int capacity = 0;
    text map = {0};
    puts_(&map, "{\"assets\": [");
    grow((void **)&out->items, &capacity, out->count, sizeof *out->items);
    out->items[out->count++] = (unity_source){dup(UNITY_SOURCE_PATH), NULL, NULL}; // Its text once the assets are known
    unity_scene *scenes = NULL;
    int scene_count = 0, scene_capacity = 0;
    build_scenes builds = read_build_scenes(&p);
    const char *first_guid = builds.count ? builds.guids[0] : "";
    const bool loads = csharp_loads_scenes(&p);
    const char *first = NULL;
    int number = 0;
    // Every prefab's and scene's Purr name, whether or not it has an entity: what a component's name is looked up in
    for (int i = 0; i < bake->count; i++) {
        const bool scene = ends_with(bake->items[i].path, ".unity");
        if (!scene && !ends_with(bake->items[i].path, ".prefab")) continue;
        grow((void **)&p.named, &p.named_capacity, p.named_count, sizeof *p.named);
        p.named[p.named_count++] = (asset_named){asset_name(bake->items[i].local), asset_folders(bake->items[i].local), scene};
    }
    if (p.named_count) qsort(p.named, (size_t)p.named_count, sizeof *p.named, compare_named);
    int scanned = 0;
    for (int i = 0; i < bake->count; i++) {
        asset *a = &bake->items[i];
        const bool scene = ends_with(a->path, ".unity");
        if (!scene && !ends_with(a->path, ".prefab")) continue;
        say_progress("reading Unity scenes and prefabs", NULL, scanned++, p.named_count, NULL);
        ahead_at(&p, i);
        char *prefetched = NULL;
        if (!asset_contains(&p, a, false, &prefetched)) {
            free(prefetched);
            continue;
        }
        node **roots;
        int count;
        if (!expand_with_body(&p, a, 0, prefetched, &roots, &count)) continue;
        if (!scene) keep_root(a, roots, count); // For a field of an asset after this one that names the prefab
        if (count > 0) {
            grow((void **)&out->items, &capacity, out->count, sizeof *out->items);
            unity_source *s = &out->items[out->count++];
            s->path = dup(a->local);
            s->package = NULL;
            if (scene) {
                grow((void **)&scenes, &scene_capacity, scene_count, sizeof *scenes);
                unity_scene *u = &scenes[scene_count++];
                u->number = number;
                u->base = asset_name(a->local);
                u->ns = asset_folders(a->local);
                u->name = u->ns[0] ? format_name(u->ns, u->base) : dup(u->base);
                u->scene = strcmp(u->base, "Main") == 0 ? dup("Main_") : dup(u->base);
                u->scene_name = u->ns[0] ? format_name(u->ns, u->scene) : dup(u->scene);
                u->handler = dup(u->name);
                for (char *c = u->handler; *c; c++) {
                    if (*c == '.') *c = '_';
                }
                snprintf(u->guid, sizeof u->guid, "%s", a->guid);
                u->path = dup(a->local);
                u->build = -1;
                for (int b = 0; b < builds.count && u->build < 0; b++) {
                    if (strcmp(builds.guids[b], a->guid) == 0) u->build = b;
                }
                if (strcmp(a->guid, first_guid) == 0) first = u->name;
            }
            s->text = write_prefab(&p, a, roots, count, scene, number++, &map);
        }
        for (int k = 0; k < count; k++) free_node(roots[k]);
        free(roots);
    }
    ahead_end(&p);
    // A game whose code loads scenes can load any of Build Settings' (SceneManager's rule): one without simulated
    // objects (a game over screen, a menu) is a scene of the match too, its entity alone, whose Source the runner loads
    // the Unity scene by. Never Main's start: Build Settings' first is loaded as the match starts only where it has
    // simulated objects, as before.
    for (int b = 0; loads && b < builds.count; b++) {
        bool known = false;
        for (int i = 0; i < scene_count && !known; i++) known = strcmp(scenes[i].guid, builds.guids[b]) == 0;
        asset *a = known ? NULL : asset_lookup(&p, builds.guids[b]);
        if (!a || !ends_with(a->path, ".unity")) continue;
        grow((void **)&scenes, &scene_capacity, scene_count, sizeof *scenes);
        unity_scene *u = &scenes[scene_count++];
        u->number = number;
        u->base = asset_name(a->local);
        u->ns = asset_folders(a->local);
        u->name = u->ns[0] ? format_name(u->ns, u->base) : dup(u->base);
        u->scene = strcmp(u->base, "Main") == 0 ? dup("Main_") : dup(u->base);
        u->scene_name = u->ns[0] ? format_name(u->ns, u->scene) : dup(u->scene);
        u->handler = dup(u->name);
        for (char *c = u->handler; *c; c++) {
            if (*c == '.') *c = '_';
        }
        snprintf(u->guid, sizeof u->guid, "%s", a->guid);
        u->path = dup(a->local);
        u->build = b;
        text prefab = {0};
        putf(&prefab, "// From %s, as Purr's package for Unity writes it: a scene with no simulated objects, which code loads\n"
                      "namespace UnityEngine.SceneContents%s%s;\n\n", a->local, u->ns[0] ? "." : "", u->ns);
        put_numbered(&prefab, number, a, ", \"\", \"\"");
        putf(&prefab, "prefab %s\n{\n    UnityEngine.Source { asset = %d, node = 0 };\n}\n", u->base, number);
        grow((void **)&out->items, &capacity, out->count, sizeof *out->items);
        out->items[out->count++] = (unity_source){dup(a->local), prefab.s, NULL};
        if (number) puts_(&map, ",");
        puts_(&map, "\n    {\"guid\": ");
        put_json(&map, a->guid);
        puts_(&map, ", \"path\": ");
        put_json(&map, a->local);
        puts_(&map, ", \"scene\": true, \"nodes\": [\"\"]}");
        number++;
    }
    char *rows = write_rows(&p);
    // The packages' prefabs that a field of all those holds, and then those that a field of theirs does
    if (p.packaged && p.packaged->held_count) packaged_names(&p);
    for (int i = 0; p.packaged && i < p.packaged->held_count; i++) {
        asset *a = p.packaged->held[i];
        node **roots;
        int count;
        if (!expand(&p, a, 0, &roots, &count)) continue;
        if (count > 0) {
            grow((void **)&out->items, &capacity, out->count, sizeof *out->items);
            out->items[out->count++] = (unity_source){dup(a->local), write_prefab(&p, a, roots, count, false, number++, &map), NULL};
        }
        for (int k = 0; k < count; k++) free_node(roots[k]);
        free(roots);
    }
    puts_(&map, "\n]");
    // The rows of each data type, in order: what Unity's side finds the asset a value names by (a value is its row's
    // place from 1, 0 none)
    if (p.data_count || tilemaps_asked) puts_(&map, ", \"data\": [");
    bool listed = false;
    for (int i = 0; i < p.data_count; i++) {
        if (data_class_row(&p, i) != i) continue; // (its rows are among the root's, by which Unity's side finds them)
        puts_(&map, listed ? ",\n    {\"type\": " : "\n    {\"type\": ");
        listed = true;
        put_json(&map, p.data[i].name);
        puts_(&map, ", \"class\": ");
        put_json(&map, p.data[i].class_name);
        puts_(&map, ", \"rows\": [");
        int said = 0;
        for (int k = 0; k < p.row_count; k++) {
            if (p.rows[k].data != i) continue;
            puts_(&map, said++ ? ", {\"guid\": " : "{\"guid\": ");
            put_json(&map, p.rows[k].guid);
            putf(&map, ", \"file\": %lld, \"name\": ", (long long)p.rows[k].file_id);
            put_json(&map, p.rows[k].name);
            puts_(&map, "}");
        }
        puts_(&map, "]}");
    }
    char *mesh_assets = NULL;
    out->meshes = meshes_take(&mesh_assets); // The meshes its MeshColliders name (unity_meshes.inc)
    char *tile_rows = tilemaps_take(&out->meshes, &map, !p.data_count); // ...and the tiles its Tilemaps have (unity_tilemaps.inc)
    if (p.data_count || tilemaps_asked) puts_(&map, "\n]");
    char *animator_assets = animators_take(&out->meshes, &map); // ...and the controllers its PurrAnimators play (unity_animators.inc)
    puts_(&map, "}\n");
    out->map = map.s;
    out->objects = hints_take(); // What the editor's hint says of each object (unity_hints.inc)
    char *navmesh_rows = navmeshes_take(&out->meshes); // ...and the NavMeshes its code asks (unity_navmeshes.inc)
    models_take(&p, &out->meshes); // ...and the models whose instances it adds to (unity_models.inc)
    const bool whole = packages_unity_assets(p.assets);
    out->items[0].text = unity_declarations(&p, scenes, scene_count, first, loads, builds.count, whole);
    // The tags the game's C# names are declared whatever the assets hold: the code names them
    char *tags = tag_declarations(&p);
    tags = keys_declarations(&p, tags); // ...and the keys of KeyCode fields the code reads as keys (unity_keys.inc)
    tags = layer_declarations(&p, tags); // ...and the layers it names or reads (unity_physics.inc)
    tags = navmesh_names_declarations(&p, tags); // ...and the numbers of the Navigation window's areas and agent types it asks (unity_navmeshes.inc)
    tags = physics2d_statics(&p, tags); // ...and Physics2D's statics, where it ignores pairs or changes the matrix (unity_physics2d.inc)
    tags = axes_declarations(&p, tags); // ...and the Input Manager's names the code reads (unity_input.inc)
    tags = action_limits_declarations(&p, tags); // ...and how far the Input System's actions it reads go (unity_actions.inc)
    tags = active_declarations(&p, tags); // ...and what says an object is off, where its code turns one off (unity_active.inc)
    tags = names_declarations(tags); // ...and the names it finds objects by (unity_names.inc)
    tags = either_declarations(tags); // ...and the mark of an effect in a field the Inspector decides (unity_effects.inc)
    // No asset of a folder that is no Unity project's holds PurrEntity objects: no UnityEngine.Source either, but where
    // the code asks an entity for one (the lowering's UnityColliderObject), which no entity then has
    if (out->count == 1 && !p.source_named && !loads && !whole) {
        free(out->items[0].text);
        out->items[0].text = tags;
        if (!tags) {
            free(out->items[0].path);
            out->count = 0;
        }
    } else if (tags) {
        text both = {0};
        putf(&both, "%s\n%s", out->items[0].text, tags);
        free(out->items[0].text);
        free(tags);
        out->items[0].text = both.s;
    }
    // What the project's settings say of the match, in a Unity project (unity_physics.inc)
    char *settings = packages_unity_assets(p.assets) ? physics_project_source(&p) : NULL;
    if (settings) {
        grow((void **)&out->items, &capacity, out->count, sizeof *out->items);
        out->items[out->count++] = (unity_source){dup(UNITY_PROJECT_PATH), settings, NULL};
    }
    // ...and the package's own page of them (unity_match.inc)
    char *match = packages_unity_assets(p.assets) ? match_settings_source(&p) : NULL;
    if (match) {
        grow((void **)&out->items, &capacity, out->count, sizeof *out->items);
        out->items[out->count++] = (unity_source){dup(UNITY_MATCH_PATH), match, NULL};
    }
    // The meshes its MeshColliders have, as assets of the game's
    if (mesh_assets) {
        grow((void **)&out->items, &capacity, out->count, sizeof *out->items);
        out->items[out->count++] = (unity_source){dup(UNITY_MESHES_PATH), mesh_assets, NULL};
    }
    // ...and the controllers and clips its PurrAnimators play, with what sends their events and applies root motion
    if (animator_assets) {
        grow((void **)&out->items, &capacity, out->count, sizeof *out->items);
        out->items[out->count++] = (unity_source){dup(UNITY_ANIMATORS_PATH), animator_assets, NULL};
    }
    // ...and the NavMeshes baked in the editor, where the game's code asks them
    if (navmesh_rows) {
        grow((void **)&out->items, &capacity, out->count, sizeof *out->items);
        out->items[out->count++] = (unity_source){dup(UNITY_NAVMESHES_PATH), navmesh_rows, NULL};
    }
    // ...and the tiles of its Tilemaps, where the code uses those
    if (tile_rows) {
        grow((void **)&out->items, &capacity, out->count, sizeof *out->items);
        out->items[out->count++] = (unity_source){dup(UNITY_TILES_PATH), tile_rows, NULL};
    }
    // The game's data, its ScriptableObject assets' rows
    if (rows) {
        grow((void **)&out->items, &capacity, out->count, sizeof *out->items);
        out->items[out->count++] = (unity_source){dup(UNITY_DATA_PATH), rows, NULL};
    }
    // The packages' Purr for a Unity project, each a source of its package's
    for (int i = 0; i < p.mappings.glue_count; i++) {
        const unity_glue *g = &p.mappings.glue[i];
        grow((void **)&out->items, &capacity, out->count, sizeof *out->items);
        out->items[out->count++] = (unity_source){dup(g->path), parts_glue(&p, g, dup(g->text)), dup(g->package)}; // (unity_physics.inc)
    }
    // Two prefabs, or two scenes, of one folder whose names are one Purr name (My Level and My_Level, which a name
    // can't tell apart), checked in O(P log P)
    if (out->count > 2) {
        const int n_out = out->count - 1;
        dup_key *keys = grab(sizeof *keys * (size_t)n_out);
        for (int i = 0; i < n_out; i++) {
            const char *path = out->items[i + 1].path;
            keys[i] = (dup_key){i + 1, ends_with(path, ".unity"), asset_folders(path), asset_name(path)};
        }
        qsort(keys, (size_t)n_out, sizeof *keys, compare_dup_keys);
        for (int start = 0; start < n_out;) {
            int end = start + 1;
            while (end < n_out && keys[end].scene == keys[start].scene && strcmp(keys[end].folders, keys[start].folders) == 0
                   && strcmp(keys[end].name, keys[start].name) == 0)
                end++;
            for (int a = start; a < end; a++) {
                for (int b = a + 1; b < end; b++) {
                    const char *pi = out->items[keys[a].index].path, *pk = out->items[keys[b].index].path;
                    const char *named = untitled(pi) ? pk : pi;
                    if (untitled(pi) || untitled(pk)) {
                        say_error_at(named, 0, 0, "the editor's untitled scene has the same name in Purr, %s. Save it under "
                                     "another name, or rename this one", keys[a].name);
                    } else {
                        say_error_at(pk, 0, 0, "%s has the same name in Purr, %s%s%s. Rename one", pi,
                                keys[a].folders, keys[a].folders[0] ? "." : "", keys[a].name);
                    }
                    p.failed = true;
                }
            }
            start = end;
        }
        for (int i = 0; i < n_out; i++) {
            free(keys[i].folders);
            free(keys[i].name);
        }
        free(keys);
    }
    // The folders' files of the Inspector's listeners, held to what the scenes and the prefabs wire (unity_listeners.inc)
    listeners_settle(&p);
    b->capacity = capacity;
    b->scenes = scenes;
    b->scene_count = scene_count;
    b->build_count = builds.count;
    b->loads = loads;
    free(builds.guids);
    for (int k = 0; k < META_KINDS; k++) {
        asset_group *g = &p.groups[k];
        for (int i = 0; i < g->pending; i++) free(g->paths[i]);
        free(g->paths);
        for (int i = 0; i < g->count; i++) free_asset(&g->items[i]);
        free(g->items);
    }
    for (int i = 0; p.packaged && i < p.packaged->count; i++) free_asset(p.packaged->assets[i]);
    packaged_free(p.packaged);
    free(p.guid_buckets);
    for (int i = 0; i < p.named_count; i++) {
        free(p.named[i].name);
        free(p.named[i].folders);
    }
    free(p.named);
    for (int i = 0; i < p.shared_count; i++) free(p.shared[i]);
    free(p.shared);
    free_components(&p);
    unity_mappings_free(&p.mappings);
    free(p.assets);
    out->indexed_metas = p.indexed_metas;
    return !p.failed;
}

// The bake of `p`: the last build's where it would be the same, else made, and kept for the next
static bool bake_project(const project *p, const unity_package *packages, const int package_count, bake *b)
{
    if (!kept_folder) return bake_assets(p, packages, package_count, b);
    if (bake_lent(p, packages, package_count, b)) return true;
    const text key = bake_key(p, packages, package_count);
    const char *name = bake_name();
    if (!kept_checked() && bake_taken(name, &key, b)) {
        free(key.s);
        return true;
    }
    kept k = {0};
    const bool was = kept_checked() && kept_open(name, &key, &k); // Said to be the same: only where that's checked
    const char *made = k.at;
    disk_notes_begin();
    const bool ok = bake_assets(p, packages, package_count, b);
    text now = {0};
    bake_put(&now, b);
    if (was) bake_checked(name, made, (size_t)(k.end - made) - (sizeof "3\n" KEPT_END "\n" - 1), &now);
    kept_save(name, &key, &now, ok);
    free(now.s);
    free(k.body);
    free(key.s);
    return ok;
}

bool unity_assets_read(const char *assets, const unity_package *packages, const int package_count, unity_sources *out)
{
    project p = {0};
    char *absolute = path_absolute(assets);
    p.assets = path_join(absolute, "");
    free(absolute);
    // The project's folder: the one Assets is in
    const size_t length = strlen(p.assets);
    p.project_length = length >= 7 && strcmp(p.assets + length - 7, "Assets/") == 0 ? length - 7 : length;
    disk_walk_begin(p.assets);
    bake b;
    bool ok = bake_project(&p, packages, package_count, &b);
    disk_walk_end();
    // The game's C#, as dev.purrnet.cheetah's analyzer lowered each assembly of it, after everything else
    text lowered = {0};
    put(&lowered, p.assets, p.project_length);
    puts_(&lowered, UNITY_CSHARP_FOLDER);
    csharp_files c = {&b.out, &b.capacity, false};
    disk_find(lowered.s, ".purr", add_csharp, &c);
    // A scene the code names by a constant that Build Settings doesn't have is the build's error, at the line
    ok = !kept_failed && !c.failed && (!b.loads || scenes_named(&b.out, b.scenes, b.scene_count, b.build_count)) && ok;
    free_bake_scenes(&b);
    free(lowered.s);
    free(p.assets);
    *out = b.out;
    return ok;
}

void unity_sources_free(unity_sources *sources)
{
    for (int i = 0; i < sources->count; i++) {
        free(sources->items[i].path);
        free(sources->items[i].text);
        free(sources->items[i].package);
    }
    free(sources->items);
    free(sources->map);
    free(sources->objects);
    free(sources->meshes);
    *sources = (unity_sources){0};
}

// One assembly's simulated classes, as the schema has them: after those of the files before it
typedef struct schema_classes {
    text list;
    int count;
} schema_classes;

static void schema_classes_of(void *user, const char *path)
{
    schema_classes *c = user;
    size_t size = 0;
    char *body = disk_read(path, &size);
    const json *facts = body ? json_parse(body, size) : NULL;
    const json *identities = json_get(facts, "identities");
    const char *assembly = json_str(json_get(facts, "assembly"));
    for (int i = 0; identities && identities->kind == JSON_ARRAY && i < identities->count; i++) {
        const json *j = identities->items[i];
        const char *name = json_str(json_get(j, "name")), *class_name = json_str(json_get(j, "class"));
        if (!name || !class_name || dev_left_out(j)) continue;
        puts_(&c->list, c->count++ ? ",{\"name\":" : "{\"name\":");
        put_json(&c->list, name);
        puts_(&c->list, ",\"class\":");
        put_json(&c->list, class_name);
        puts_(&c->list, ",\"assembly\":");
        put_json(&c->list, assembly ? assembly : "");
        puts_(&c->list, ",\"commands\":[");
        const json *commands = json_get(j, "commands");
        int said = 0;
        for (int k = 0; commands && commands->kind == JSON_ARRAY && k < commands->count; k++) {
            const char *command = json_str(json_get(commands->items[k], "purr"));
            const char *method = json_str(json_get(commands->items[k], "method"));
            if (!command || !method || dev_left_out(commands->items[k])) continue;
            puts_(&c->list, said++ ? ",{\"name\":" : "{\"name\":");
            put_json(&c->list, command);
            puts_(&c->list, ",\"method\":");
            put_json(&c->list, method);
            puts_(&c->list, "}");
        }
        puts_(&c->list, "]}");
    }
    if (facts) json_release();
    free(body);
}

char *unity_identities_schema(const char *assets, const char *schema, const uint32_t size, uint32_t *out_size)
{
    schema_classes c = {{0}, 0};
    puts_(&c.list, "");
    char *folder = csharp_folder(assets);
    disk_find(folder, UNITY_IDENTITIES_SUFFIX, schema_classes_of, &c);
    free(folder);
    // Before the brace that ends the schema
    size_t end = size;
    while (end > 0 && schema[end - 1] != '}') end--;
    text out = {0};
    puts_(&out, "");
    if (c.count && end > 0) {
        put(&out, schema, end - 1);
        puts_(&out, ",\"identities\":[");
        put(&out, c.list.s, c.list.n);
        puts_(&out, "]");
        put(&out, schema + end - 1, size - (end - 1));
    } else {
        put(&out, schema, size);
    }
    free(c.list.s);
    *out_size = (uint32_t)out.n;
    return out.s;
}
