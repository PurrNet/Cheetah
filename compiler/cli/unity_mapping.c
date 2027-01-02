// What a package says of its own components in a Unity project (unity_mapping.h).

#include "unity_mapping.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "json.h"
#include "say.h"
#include "sys.h"
#include "unity_reads.h"

DISK_READS_ONLY

static char *copy_n(const char *s, const size_t n)
{
    char *out = malloc(n + 1);
    if (!out) abort();
    memcpy(out, s, n);
    out[n] = '\0';
    return out;
}

static char *copy(const char *s)
{
    return s ? copy_n(s, strlen(s)) : NULL;
}

static void *more(void *items, const int count, const size_t size)
{
    void *grown = realloc(items, size * (size_t)(count + 1));
    if (!grown) abort();
    return grown;
}

static const struct {
    const char *name;
    unity_scale scale;
} scales[] = {
    {"scale", UNITY_SCALE_EACH}, {"absScale", UNITY_SCALE_EACH_ABS}, {"largestScale", UNITY_SCALE_LARGEST},
    {"largestScaleXY", UNITY_SCALE_LARGEST_XY}, {"largestScaleXZ", UNITY_SCALE_LARGEST_XZ}, {"scaleX", UNITY_SCALE_X},
    {"scaleY", UNITY_SCALE_Y}, {"scaleZ", UNITY_SCALE_Z},
};

const char *unity_scale_name(const unity_scale scale)
{
    for (size_t i = 0; i < sizeof scales / sizeof scales[0]; i++) {
        if (scales[i].scale == scale) return scales[i].name;
    }
    return NULL;
}

static double largest(const double a, const double b)
{
    return fabs(a) > fabs(b) ? fabs(a) : fabs(b);
}

double unity_scale_factor(const unity_scale by, const double scale[3], const int axis)
{
    switch (by) {
    case UNITY_SCALE_EACH: return axis >= 0 && axis < 3 ? scale[axis] : 1;
    case UNITY_SCALE_EACH_ABS: return axis >= 0 && axis < 3 ? fabs(scale[axis]) : 1;
    case UNITY_SCALE_LARGEST: return largest(largest(scale[0], scale[1]), scale[2]);
    case UNITY_SCALE_LARGEST_XY: return largest(scale[0], scale[1]);
    case UNITY_SCALE_LARGEST_XZ: return largest(scale[0], scale[2]);
    case UNITY_SCALE_X: return fabs(scale[0]);
    case UNITY_SCALE_Y: return fabs(scale[1]);
    case UNITY_SCALE_Z: return fabs(scale[2]);
    case UNITY_SCALE_NONE: break;
    }
    return 1;
}

// A field's name, or a list of them, into `out`: false for anything else
static bool names(const json *v, char ***out, int *count)
{
    if (json_str(v)) {
        *out = more(*out, *count, sizeof **out);
        (*out)[(*count)++] = copy(json_str(v));
        return true;
    }
    if (!v || v->kind != JSON_ARRAY) return false;
    for (int i = 0; i < v->count; i++) {
        if (!json_str(v->items[i])) return false;
        *out = more(*out, *count, sizeof **out);
        (*out)[(*count)++] = copy(json_str(v->items[i]));
    }
    return true;
}

// One component's rules: false for what isn't one, with `why` said.
static bool read_rules(unity_component_rules *r, const json *spec, const char **why)
{
    const json *hidden = json_get(spec, "hidden"), *scaled = json_get(spec, "scaled"), *shape = json_get(spec, "shape");
    if (hidden && hidden->kind == JSON_TRUE) {
        r->hidden = true;
    } else if (hidden && hidden->kind == JSON_ARRAY) {
        for (int i = 0; i < hidden->count; i++) {
            const char *field = json_str(hidden->items[i]);
            if (!field) return *why = "\"hidden\" must be true or a list of fields", false;
            r->hidden_fields = more(r->hidden_fields, r->hidden_count, sizeof *r->hidden_fields);
            r->hidden_fields[r->hidden_count++] = copy(field);
        }
    } else if (hidden && hidden->kind != JSON_FALSE) {
        return *why = "\"hidden\" must be true or a list of fields", false;
    }
    if (scaled && scaled->kind != JSON_OBJECT) return *why = "\"scaled\" must be an object that gives each field a scale", false;
    for (int i = 0; scaled && i < scaled->count; i++) {
        const char *by = json_str(scaled->items[i]);
        unity_scale scale = UNITY_SCALE_NONE;
        for (size_t k = 0; by && k < sizeof scales / sizeof scales[0]; k++) {
            if (strcmp(by, scales[k].name) == 0) scale = scales[k].scale;
        }
        if (scale == UNITY_SCALE_NONE) {
            return *why = "a scale in \"scaled\" must be scale, absScale, largestScale, largestScaleXY, largestScaleXZ, "
                          "scaleX, scaleY or scaleZ",
                   false;
        }
        r->scaled = more(r->scaled, r->scaled_count, sizeof *r->scaled);
        r->scaled[r->scaled_count++] = (unity_scaled){copy_n(scaled->keys[i], scaled->key_lens[i]), scale};
    }
    if (shape) {
        static const char *const kinds[] = {"box", "sphere", "capsule", "rect", "circle"};
        for (size_t k = 0; k < sizeof kinds / sizeof kinds[0] && !r->shape; k++) {
            const char *size = json_str(json_get(shape, kinds[k]));
            if (!size) continue;
            r->shape = copy(kinds[k]);
            r->size = copy(size);
        }
        r->height = copy(json_str(json_get(shape, "height")));
        r->center = copy(json_str(json_get(shape, "center")));
        if (!r->shape || (strcmp(r->shape, "capsule") == 0) != (r->height != NULL)) {
            return *why = "\"shape\" needs a size field under \"box\", \"sphere\", \"capsule\" (with \"height\"), \"rect\" or "
                          "\"circle\"",
                   false;
        }
    }
    const json *placed = json_get(spec, "placed"), *part = json_get(spec, "part");
    const json *read_back = json_get(spec, "readBack");
    if (placed && !json_str(placed)) return *why = "\"placed\" must be a field's name", false;
    r->placed = copy(placed ? json_str(placed) : r->center);
    if (part) {
        r->part_of = copy(json_str(json_get(part, "of")));
        r->part_body = copy(json_str(json_get(part, "body")));
        if (!r->part_of || !r->part_body) {
            return *why = "\"part\" needs \"of\" (the entity field for the body) and \"body\" (the body's component)", false;
        }
    }
    const json *points = json_get(spec, "points"), *outline = json_get(spec, "outline");
    const json *joint = json_get(spec, "joint");
    if (points && !names(points, &r->points, &r->point_count)) return *why = "\"points\" must be a list of fields", false;
    if (outline) {
        const json *closed = json_get(outline, "closed"), *hull = json_get(outline, "hull");
        r->outline_radius = copy(json_str(json_get(outline, "radius")));
        r->outline_closed = copy(json_str(closed));
        r->outline_loops = closed && closed->kind == JSON_TRUE;
        r->outline_hull = hull && hull->kind == JSON_TRUE;
        if (!names(json_get(outline, "points"), &r->outline, &r->outline_count) || !r->outline_count
            || (json_get(outline, "radius") && !r->outline_radius) || (closed && !r->outline_closed && closed->kind != JSON_TRUE
                                                                       && closed->kind != JSON_FALSE)) {
            return *why = "\"outline\" needs \"points\" (a field or a list of them); \"radius\" must be a field, and "
                          "\"closed\" true, false or a bool field",
                   false;
        }
    }
    if (joint) {
        r->joint_a = copy(json_str(json_get(joint, "a")));
        r->joint_b = copy(json_str(json_get(joint, "b")));
        r->anchor_a = copy(json_str(json_get(joint, "anchorA")));
        r->anchor_b = copy(json_str(json_get(joint, "anchorB")));
        r->rotation_a = copy(json_str(json_get(joint, "rotationA")));
        r->rotation_b = copy(json_str(json_get(joint, "rotationB")));
        if (!r->joint_a || !r->joint_b || !r->anchor_a || !r->anchor_b || (!r->rotation_a) != (!r->rotation_b)) {
            return *why = "\"joint\" needs \"a\", \"b\", \"anchorA\" and \"anchorB\", and \"rotationA\" and \"rotationB\" must be "
                          "set together or not at all",
                   false;
        }
    }
    if (read_back && read_back->kind != JSON_ARRAY) return *why = "\"readBack\" must be a list of fields", false;
    for (int i = 0; read_back && i < read_back->count; i++) {
        const char *field = json_str(read_back->items[i]);
        if (!field) return *why = "\"readBack\" must be a list of fields", false;
        r->read_back = more(r->read_back, r->read_back_count, sizeof *r->read_back);
        r->read_back[r->read_back_count++] = copy(field);
    }
    return true;
}

// `first`, and then each of `lines` (strings) on a line of its own
static char *joined(const char *first, const json *lines)
{
    size_t length = strlen(first) + 1;
    for (int i = 0; i < lines->count; i++) length += (json_str(lines->items[i]) ? strlen(json_str(lines->items[i])) : 0) + 1;
    char *text = malloc(length);
    if (!text) abort();
    int at = snprintf(text, length, "%s", first);
    for (int i = 0; i < lines->count; i++) {
        const char *line = json_str(lines->items[i]);
        at += snprintf(text + at, length - (size_t)at, "%s\n", line ? line : "");
    }
    return text;
}

static bool read_file(unity_mappings *out, const char *path, const char *package)
{
    size_t size = 0;
    char *body = disk_read(path, &size);
    if (!body) return true;
    const json *root = json_parse(body, size);
    const json *components = json_get(root, "components"), *source = json_get(root, "source");
    bool ok = root && root->kind == JSON_OBJECT;
    if (!ok) say_error_at(path, 0, 0, "this file must be a JSON object with \"components\" and \"source\"");
    if (source && source->kind == JSON_ARRAY) {
        const size_t length = strlen(path) + 64;
        char *first = malloc(length);
        if (!first) abort();
        snprintf(first, length, "// From %s: the package's Purr for a Unity project\n", path);
        char *text = joined(first, source);
        free(first);
        // ...and what a game with a part whose object has a script that hears touches has (unity_physics.inc, parts_glue)
        const json *parts = json_get(root, "partsSource");
        char *parts_text = parts && parts->kind == JSON_ARRAY ? joined("\n", parts) : NULL;
        // ...and one with such a part whose collider code may make a trigger, or solid
        const json *switched = json_get(root, "partsSwitchedSource");
        char *switched_text = switched && switched->kind == JSON_ARRAY ? joined("\n", switched) : NULL;
        // ...and one whose code moves objects by their Transforms, colliders on their bodies, their offsets, and their own sizes (unity_moved.inc)
        const json *moved = json_get(root, "movedSource"), *parts_moved = json_get(root, "partsMovedSource"),
                   *parts_offset = json_get(root, "partsOffsetSource"), *parts_sized = json_get(root, "partsSizedSource"),
                   *bone = json_get(root, "boneSource"); // (a body on an animated bone: unity_moved.inc, body_at_bone)
        char *moved_text = moved && moved->kind == JSON_ARRAY ? joined("\n", moved) : NULL;
        char *parts_moved_text = parts_moved && parts_moved->kind == JSON_ARRAY ? joined("\n", parts_moved) : NULL;
        char *parts_offset_text = parts_offset && parts_offset->kind == JSON_ARRAY ? joined("\n", parts_offset) : NULL;
        char *parts_sized_text = parts_sized && parts_sized->kind == JSON_ARRAY ? joined("\n", parts_sized) : NULL;
        char *bone_text = bone && bone->kind == JSON_ARRAY ? joined("\n", bone) : NULL;
        char name[256];
        snprintf(name, sizeof name, "Library/Purr/Unity.%s.purr", package);
        out->glue = more(out->glue, out->glue_count, sizeof *out->glue);
        out->glue[out->glue_count++] = (unity_glue){copy(package), copy(name), text, parts_text, switched_text, moved_text,
                                                      parts_moved_text, parts_offset_text, parts_sized_text, bone_text};
    }
    for (int i = 0; components && components->kind == JSON_OBJECT && i < components->count; i++) {
        unity_component_rules r = {0};
        r.file = copy(path);
        r.name = copy_n(components->keys[i], components->key_lens[i]);
        const char *why = NULL;
        if (!read_rules(&r, components->items[i], &why)) {
            say_error_at(path, 0, 0, "%s's rules aren't valid: %s", r.name, why);
            ok = false;
        }
        out->components = more(out->components, out->component_count, sizeof *out->components);
        out->components[out->component_count++] = r;
    }
    if (root) json_release();
    free(body);
    return ok;
}

bool unity_mappings_read(const unity_package *packages, const int count, unity_mappings *out)
{
    *out = (unity_mappings){0};
    bool ok = true;
    for (int i = 0; i < count; i++) {
        char *path = path_join(packages[i].folder, UNITY_MAPPING_FILE);
        if (disk_exists(path)) ok = read_file(out, path, packages[i].name) && ok;
        free(path);
    }
    return ok;
}

void unity_mappings_free(unity_mappings *m)
{
    for (int i = 0; i < m->component_count; i++) {
        unity_component_rules *r = &m->components[i];
        for (int k = 0; k < r->hidden_count; k++) free(r->hidden_fields[k]);
        free(r->hidden_fields);
        for (int k = 0; k < r->scaled_count; k++) free(r->scaled[k].field);
        free(r->scaled);
        for (int k = 0; k < r->read_back_count; k++) free(r->read_back[k]);
        free(r->read_back);
        free(r->file);
        free(r->name);
        free(r->shape);
        free(r->size);
        free(r->height);
        free(r->center);
        free(r->placed);
        free(r->part_of);
        free(r->part_body);
        for (int k = 0; k < r->point_count; k++) free(r->points[k]);
        free(r->points);
        for (int k = 0; k < r->outline_count; k++) free(r->outline[k]);
        free(r->outline);
        free(r->outline_radius);
        free(r->outline_closed);
        char *const owned[] = {r->joint_a, r->joint_b, r->anchor_a, r->anchor_b, r->rotation_a, r->rotation_b};
        for (size_t k = 0; k < sizeof owned / sizeof owned[0]; k++) free(owned[k]);
    }
    free(m->components);
    for (int i = 0; i < m->glue_count; i++) {
        free(m->glue[i].package);
        free(m->glue[i].path);
        free(m->glue[i].text);
        free(m->glue[i].parts);
        free(m->glue[i].switched);
        free(m->glue[i].moved);
        free(m->glue[i].parts_moved);
        free(m->glue[i].parts_offset);
        free(m->glue[i].parts_sized);
        free(m->glue[i].bone);
    }
    free(m->glue);
    *m = (unity_mappings){0};
}

const unity_component_rules *unity_rules_of(const unity_mappings *m, const char *name)
{
    for (int i = 0; m && name && i < m->component_count; i++) {
        if (strcmp(m->components[i].name, name) == 0) return &m->components[i];
    }
    return NULL;
}

// How long a field's name is, without the ? that says only some games have it
static size_t name_length(const char *name)
{
    const size_t n = strlen(name);
    return n && name[n - 1] == '?' ? n - 1 : n;
}

bool unity_field_hidden(const unity_component_rules *r, const char *field)
{
    for (int i = 0; r && i < r->hidden_count; i++) {
        const char *name = r->hidden_fields[i];
        const size_t n = name_length(name);
        if (strncmp(name, field, n) == 0 && !field[n]) return true;
    }
    return false;
}

unity_scale unity_field_scale(const unity_component_rules *r, const char *field)
{
    for (int i = 0; r && i < r->scaled_count; i++) {
        if (strcmp(r->scaled[i].field, field) == 0) return r->scaled[i].scale;
    }
    return UNITY_SCALE_NONE;
}

bool unity_field_read_back(const unity_component_rules *r, const char *field)
{
    for (int i = 0; r && i < r->read_back_count; i++) {
        if (strcmp(r->read_back[i], field) == 0) return true;
    }
    return false;
}

int unity_rules_fields(const unity_component_rules *r, const char **out, const int capacity)
{
    int n = 0;
#define NAMED(f) do { if ((f) && n < capacity) out[n++] = (f); } while (0)
    for (int i = 0; i < r->hidden_count; i++) {
        if (!r->hidden_fields[i][name_length(r->hidden_fields[i])]) NAMED(r->hidden_fields[i]);
    }
    for (int i = 0; i < r->scaled_count; i++) NAMED(r->scaled[i].field);
    for (int i = 0; i < r->read_back_count; i++) NAMED(r->read_back[i]);
    NAMED(r->size);
    NAMED(r->height);
    NAMED(r->center);
    NAMED(r->placed);
    NAMED(r->part_of);
    for (int i = 0; i < r->point_count; i++) NAMED(r->points[i]);
    for (int i = 0; i < r->outline_count; i++) NAMED(r->outline[i]);
    NAMED(r->outline_radius);
    NAMED(r->outline_closed);
    const char *const more_named[] = {r->joint_a, r->joint_b, r->anchor_a, r->anchor_b, r->rotation_a, r->rotation_b};
    for (size_t i = 0; i < sizeof more_named / sizeof more_named[0]; i++) NAMED(more_named[i]);
#undef NAMED
    return n;
}

bool unity_field_point(const unity_component_rules *r, const char *field)
{
    for (int i = 0; r && i < r->point_count; i++) {
        if (strcmp(r->points[i], field) == 0) return true;
    }
    return false;
}
