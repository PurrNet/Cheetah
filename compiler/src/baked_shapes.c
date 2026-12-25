#include "baked_shapes.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "../../packages/box3d/box3d_limits.h"
#include "common.h"
#include "constant_lists.h"
#include "purr/refused.h"

// A field and the numbers it takes, as the package refuses the rest (live_primitive, live_hull, cook_mesh and cook_height in
// packages/box3d; b2t_sync_box to chain_plan in packages/box2d)
typedef struct shape_field {
    const char *name;
    int count, may;
} shape_field;

typedef struct shape_kind {
    const char *type, *words, *points; // Its name in Purr, in a message, and the field its points are in
    int least, most;                   // Points
    shape_field fields[8];
} shape_kind;

#define MATERIAL_3D {"density", 1, PURR_NUMBER_LEAST}, {"friction", 1, PURR_NUMBER_LEAST}, {"bounce", 1, PURR_NUMBER_SHARE}
#define MATERIAL_2D {"density", 1, PURR_NUMBER_SPAN}, {"friction", 1, PURR_NUMBER_SPAN}, {"bounce", 1, PURR_NUMBER_SPAN}
static const shape_kind kinds[] = {
    {"Box3D.Box", "box", NULL, 0, 0, {{"size", 3, PURR_NUMBER_SIZE}, {"offset", 3, PURR_NUMBER_PLACE}, MATERIAL_3D}},
    {"Box3D.Sphere", "sphere", NULL, 0, 0, {{"radius", 1, PURR_NUMBER_SIZE}, {"offset", 3, PURR_NUMBER_PLACE}, MATERIAL_3D}},
    {"Box3D.Capsule", "capsule", NULL, 0, 0,
     {{"radius", 1, PURR_NUMBER_SIZE}, {"height", 1, PURR_NUMBER_SPAN}, {"offset", 3, PURR_NUMBER_PLACE}, MATERIAL_3D}},
    {"Box3D.HullCollider", "convex hull", "vertices", 4, BOX3D_HULL_POINTS,
     {{"scale", 3, PURR_NUMBER_SCALE}, {"offset", 3, PURR_NUMBER_PLACE}, MATERIAL_3D}},
    {"Box3D.MeshCollider", "mesh", "vertices", 3, BOX3D_MESH_POINTS,
     {{"scale", 3, PURR_NUMBER_SCALE}, {"offset", 3, PURR_NUMBER_PLACE}, MATERIAL_3D}},
    {"Box3D.HeightFieldCollider", "height field", NULL, 0, 0, {{"scale", 3, PURR_NUMBER_OVER}, MATERIAL_3D}},
    {"Box2D.Box", "box", NULL, 0, 0, {{"size", 2, PURR_NUMBER_SIZE}, {"offset", 2, PURR_NUMBER_PLACE}, MATERIAL_2D}},
    {"Box2D.Circle", "circle", NULL, 0, 0, {{"radius", 1, PURR_NUMBER_SIZE}, {"offset", 2, PURR_NUMBER_PLACE}, MATERIAL_2D}},
    {"Box2D.Capsule", "capsule", NULL, 0, 0,
     {{"a", 2, PURR_NUMBER_PLACE}, {"b", 2, PURR_NUMBER_PLACE}, {"radius", 1, PURR_NUMBER_SIZE}, MATERIAL_2D}},
    {"Box2D.Polygon", "polygon", "points", 3, 8, {{"radius", 1, PURR_NUMBER_SPAN}, MATERIAL_2D}},
    {"Box2D.Chain", "chain", "points", 2, INT32_MAX, {MATERIAL_2D}},
};

static const expr *given(const expr *e, const char *name)
{
    for (int i = 0; i < e->inits.count; i++) {
        if (str_eq_c(e->inits.items[i].name, name)) return e->inits.items[i].value;
    }
    return NULL;
}

// Whether a line is a front end's own rather than a developer's: one with a map to the project's files, or Unreal's level
// (PurrBuild.cpp), which has none
static bool written_by_a_bake(const source *src, const loc at)
{
    if (diag_front_end_own(at)) return true;
    const size_t n = strlen(src->path);
    return n > 10 && strcmp(src->path + n - 10, "level.purr") == 0 && strstr(src->path, "Intermediate") != NULL;
}

// Its object, as the bake names it at the end of the line it writes it on, `Spawn(...); // Level/Crate`: "" where the line
// is a developer's, whose place says it
static void object_named(const loc at, char *out, const size_t room)
{
    out[0] = '\0';
    const source *src = diag_source(at.file);
    if (!src || !src->path || !src->text || !written_by_a_bake(src, at)) return;
    const char *line = src->text;
    for (int n = 1; n < at.line && line; n++) {
        line = strchr(line, '\n');
        if (line) line++;
    }
    if (!line) return;
    size_t length = strcspn(line, "\r\n");
    const char *name = NULL;
    for (size_t i = 0; i + 3 < length; i++) {
        if (memcmp(line + i, " // ", 4) == 0) name = line + i + 4;
    }
    if (name) snprintf(out, room, "%.*s", (int)(length - (size_t)(name - line)), name);
}

static void __attribute__((format(printf, 3, 4))) say(const expr *e, const shape_kind *kind, const char *fmt, ...)
{
    char why[512], object[256];
    va_list args;
    va_start(args, fmt);
    vsnprintf(why, sizeof why, fmt, args);
    va_end(args);
    object_named(e->at, object, sizeof object);
    if (object[0]) diag_warning(e->at, "the %s of %s collides with nothing: %s", kind->words, object, why);
    else diag_warning(e->at, "this %s collides with nothing: %s", kind->words, why);
}

// A mesh as the editors export one ("PURRMESH", packages/box3d/bridge.c, baked_mesh): its points and how many indices
static const float *baked_points(const uint8_t *bytes, const size_t size, size_t *points, size_t *indices)
{
    uint32_t head[4];
    if (!bytes || size < 24 || memcmp(bytes, "PURRMESH", 8) != 0) return NULL;
    memcpy(head, bytes + 8, sizeof head);
    if (head[0] != 1 || head[3] != 0 || 24 + 12 * (uint64_t)head[1] + 4 * (uint64_t)head[2] != size) return NULL;
    *points = head[1];
    *indices = head[2];
    float *xyz = arena_alloc(12 * (size_t)head[1] + 1);
    memcpy(xyz, bytes + 24, 12 * (size_t)head[1]);
    return xyz;
}

static void check_points(const expr *e, const shape_kind *kind, const baked_hull_of hull)
{
    const bool flat = strncmp(kind->type, "Box2D.", 6) == 0;
    const expr *list = given(e, kind->points), *baked = flat ? NULL : given(e, "baked"), *index = flat ? NULL : given(e, "indices");
    if (!list && !baked) return; // Its code gives it its points later
    size_t size = 0, count = 0, indices = 0;
    const float *xyz = NULL;
    if (baked) {
        const uint8_t *bytes = constant_list_bytes(baked, &size);
        if (!bytes || size == 0) return;
        xyz = baked_points(bytes, size, &count, &indices);
        if (!xyz) {
            say(e, kind, "its baked mesh isn't one this purr reads. Bake it again");
            return;
        }
    } else {
        xyz = (const float *)(const void *)constant_list_bytes(list, &size);
        if (!xyz) return; // Not all numbers, or none
        count = size / (flat ? 8 : 12);
        size_t bytes = 0;
        if (index && !constant_list_bytes(index, &bytes)) return;
        indices = bytes / 4;
    }
    if (count < (size_t)kind->least) {
        say(e, kind, "it has %d points, and takes %d or more", (int)count, kind->least);
        return;
    }
    if (count > (size_t)kind->most) {
        say(e, kind, "it has %d points, and takes at most %d. %s", (int)count, kind->most,
            flat ? "Split it into several" : "Use a simpler collision mesh, or split it");
        return;
    }
    if (strcmp(kind->words, "mesh") == 0) {
        if (indices < 3 || indices % 3 != 0) say(e, kind, "it has %d indices, and takes three a triangle", (int)indices);
        else if (indices / 3 > BOX3D_MESH_POINTS) {
            say(e, kind, "it has %d triangles, and takes at most %d. Use a simpler collision mesh, or split it", (int)(indices / 3), BOX3D_MESH_POINTS);
        }
        return;
    }
    if (kind->least != 4 || !hull) return;
    float placed[10] = {1, 1, 1, 0, 0, 0, 0, 0, 0, 1};
    static const char *const by[3] = {"scale", "offset", "rotation"};
    for (int i = 0; i < 3; i++) {
        const expr *value = given(e, by[i]);
        if (value && !constant_vector(value, i == 2 ? 4 : 3, placed + 3 * i)) return;
    }
    int corners = 0;
    const baked_hull made = hull(xyz, (int)count, placed, &corners);
    if (made == BAKED_HULL_FLAT) {
        say(e, kind, "its points are all on one plane or closer than Box3D tells apart. Give it some depth, or use a box");
    } else if (made == BAKED_HULL_FAR) {
        say(e, kind, "a point of it is more than 1000000 from its object, or isn't a number. Bring it nearer");
    } else if (made == BAKED_HULL_CUT) {
        char object[256];
        object_named(e->at, object, sizeof object);
        diag_warning(e->at, "%s%s keeps %d of its %d points: a hull has at most 128 corners, faces and edges, so it's a little smaller. Use a "
                            "simpler one (44 points always fit)", object[0] ? "the convex hull of " : "this convex hull", object, corners, (int)count);
    }
}

static void check_heights(const expr *e, const shape_kind *kind)
{
    float low = 0, high = 1, columns = 0, rows = 0;
    const expr *least = given(e, "minimumHeight"), *most = given(e, "maximumHeight");
    if ((!least || constant_number(least, &low)) && (!most || constant_number(most, &high)) && low > high) {
        say(e, kind, "its minimumHeight, %g, is over its maximumHeight, %g. Swap them", (double)low, (double)high);
        return;
    }
    size_t size = 0;
    if (given(e, "baked")) {
        const uint8_t *bytes = constant_list_bytes(given(e, "baked"), &size);
        uint32_t head[4] = {0};
        if (!bytes || size == 0) return;
        if (size >= 36) memcpy(head, bytes + 8, sizeof head);
        const uint64_t heights = (uint64_t)head[1] * head[2];
        if (size < 36 || memcmp(bytes, "PURRTERR", 8) != 0 || head[0] < 1 || head[0] > 2 || head[1] < 2 || head[2] < 2
            || 36 + 4 * heights + head[3] != size) {
            say(e, kind, "its baked terrain isn't one this purr reads. Bake it again");
        } else if (heights > BOX3D_HEIGHTS) {
            say(e, kind, "it's %u by %u heights, and takes at most %d in all (2049 by 2049). Split it into several", head[1], head[2], BOX3D_HEIGHTS);
        }
        return;
    }
    const expr *heights = given(e, "heights");
    if (!heights || !constant_number(given(e, "columns"), &columns) || !constant_number(given(e, "rows"), &rows)) return;
    if (!constant_list_bytes(heights, &size)) return;
    const double wanted = (double)columns * (double)rows;
    if (columns < 2 || rows < 2 || wanted > BOX3D_HEIGHTS) {
        say(e, kind, "it's %g by %g heights, and takes 2 by 2 up to %d in all", (double)columns, (double)rows, BOX3D_HEIGHTS);
    } else if ((double)(size / 4) != wanted) {
        say(e, kind, "it's %g by %g and has %d heights, not %g. Give it one for each", (double)columns, (double)rows, (int)(size / 4), wanted);
    }
}

void baked_shapes_check(const program *prog, const baked_hull_of hull)
{
    for (int i = 0; i < prog->shape_values.count; i++) {
        const expr *e = prog->shape_values.items[i];
        if (e->authored_unit) continue; // A prefab's value in one made from it, said where it's written
        if (e->passed) continue; // A query's shape: a sphere of radius 0 finds what's at a point
        const shape_kind *kind = NULL;
        for (size_t k = 0; k < sizeof kinds / sizeof kinds[0] && !kind; k++) {
            if (str_eq_c(e->type_decl->qualified, kinds[k].type)) kind = &kinds[k];
        }
        const expr *off = given(e, "off");
        if (!kind || (off && (off->kind != E_BOOL || off->bool_value))) continue; // Off, or so while the game says
        purr_refused_number wrong = {0};
        for (const shape_field *f = kind->fields; f->name && !wrong.name; f++) {
            float v[4];
            const expr *value = given(e, f->name);
            if (!value || !(f->count == 1 ? constant_number(value, v) : constant_vector(value, f->count, v))) continue;
            for (int k = 0; k < f->count && purr_refused_check(&wrong, v[k], f->may, f->name); k++) {
            }
        }
        if (wrong.name) {
            char why[256];
            purr_refused_number_words(why, sizeof why, &wrong);
            say(e, kind, "%s", why);
        } else if (kind->points) check_points(e, kind, hull);
        else if (strcmp(kind->words, "height field") == 0) check_heights(e, kind);
    }
}
