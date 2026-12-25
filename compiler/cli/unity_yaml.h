#pragma once

// The YAML Unity writes its text assets in (Force Text serialization): a file
// of documents, each `--- !u!<class> &<fileID>` (and `stripped` for an object
// of a prefab instance), holding one object. Enough of YAML for those: block
// maps and sequences, flow maps and sequences on one line, and plain, single-
// and double-quoted scalars, which can go on over following lines.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum yaml_kind { YAML_SCALAR, YAML_MAP, YAML_SEQ } yaml_kind;

typedef struct yaml_node {
    yaml_kind kind;
    char *text; // A scalar's
    int count;  // A map's keys and values, a sequence's items
    char **keys;
    struct yaml_node **items;
} yaml_node;

typedef struct yaml_document {
    int class_id;     // Unity's class: 1 GameObject, 4 Transform, 114 MonoBehaviour, 224 RectTransform, 1001 PrefabInstance
    int64_t file_id;  // The object's ID in its file
    bool stripped;    // A prefab instance's object, standing in for the source prefab's
    char *type;       // Its one key: "GameObject", "Transform", ...
    yaml_node *body;  // ...and what it holds
} yaml_document;

typedef struct yaml_chunk yaml_chunk;

typedef struct yaml_file {
    yaml_document *documents;
    int count;
    int *index;          // Open-addressed hash table: file_id -> document index (-1 empty)
    int index_capacity;  // Power of two, 0 when empty
    yaml_chunk *arena;   // Bump-allocated chunks owning all yaml_nodes, keys, items, and strings
    size_t approx_bytes; // Heap bytes held by this file (for cache budgeting)
} yaml_file;

// Reads a Unity text asset; false when it isn't one (a binary asset, or text Unity didn't write).
bool yaml_read(const char *text, yaml_file *out);
void yaml_free(yaml_file *file);
// The first document with `file_id`, or NULL, in O(1).
const yaml_document *yaml_find_document(const yaml_file *file, int64_t file_id);

// A map's value for `key`, or NULL.
const yaml_node *yaml_get(const yaml_node *map, const char *key);
// ...as text (a scalar's), or `otherwise`.
const char *yaml_text(const yaml_node *map, const char *key, const char *otherwise);
// A scalar's number, or `otherwise`.
double yaml_number(const yaml_node *map, const char *key, double otherwise);
// A reference ({fileID: n, guid: g, type: t}): its fileID, and its guid into `guid` ("" for this file's).
int64_t yaml_reference(const yaml_node *node, char guid[33]);

// An array or list of whole numbers (an int[], a settings file's matrix), which Unity writes as one scalar: each
// element's bytes, lowest first, in hex. 6000.6 and 7000.0 end the digits with a letter for what they're of, and 6000.0
// and 6000.3 with none: `y` and `n` for one byte (a byte or a bool, and an sbyte), `s` and `t` for two (a short, and a
// ushort or a char), `i` and `u` for four (an int, and a uint), `l` and `q` for eight (a long, and a ulong); an enum's
// is that of what C# stores it in. An empty one is nothing at all in each. The first 6000.6 editors (6000.6.0f1) wrote
// `{_typeName: unsigned int, _data: ffffffff}` instead, which yaml_read gives as the later editors' `ffffffffu`.
//
// The letter `text` ends with, or 0 where it has none (its digits come in pairs, so the letter makes it odd).
char yaml_packed_letter(const char *text);
// How many elements of `size` bytes (1, 2, 4 or 8) `text` holds, or -1 where it isn't an array of them: a character
// that is no digit, a part of an element, a letter of another size or one Unity doesn't write.
int64_t yaml_packed_count(const char *text, size_t size);
// ...and element `i` of it (less than that count): its bytes, with zeros above them.
uint64_t yaml_packed_at(const char *text, size_t size, size_t i);
