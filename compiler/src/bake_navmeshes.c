// The NavMeshes baked in an engine's editor as packages/navigation's rows (bake_navmeshes.h).

#include "bake_navmeshes.h"

#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { AREAS = 32 };

// Two corners nearer than this along a border are one: a piece of it that short is no way through
#define SLIVER 0.001f

// ---------------------------------------------------------------------------
// The mesh as it's worked on

typedef struct triangle {
    int corners[3];
    int area;
    int region; // Of `regions`, where the engine baked in some
} triangle;

typedef VEC(triangle) triangles;
typedef VEC(float) floats;

// An edge no other triangle has, in the way its triangle goes round it
typedef struct border {
    int triangle, edge;
    float ax, ay, az, bx, by, bz;
} border;

typedef VEC(border) borders;

// Where a border is cut: how far along it, 0 to 1
typedef struct cut {
    int border;
    float along;
} cut;

typedef VEC(cut) cuts;

typedef struct work {
    floats xyz;
    triangles all;
    int *neighbors; // Three a triangle
    float reach, step;
    float climb;    // The most that two triangles joined across a border are apart in height
    const bool *apart; // Each region's: nothing is joined across `reach` to it. NULL where the engine has no regions
} work;

static const float *at(const work *w, const int corner)
{
    return w->xyz.items + (size_t)corner * 3;
}

// ---------------------------------------------------------------------------
// Points that are one

typedef struct placed {
    float x, y, z;
    int point;
} placed;

static int by_place(const void *a, const void *b)
{
    const placed *p = a, *q = b;
    if (p->x != q->x) return p->x < q->x ? -1 : 1;
    return (p->point > q->point) - (p->point < q->point);
}

// Each point's: the first of those at the same place, by the package's own tolerance (NavMesh.SamePoints)
static int *same_points(const work *w)
{
    const int count = w->xyz.count / 3;
    int *same = arena_alloc((size_t)(count ? count : 1) * sizeof *same);
    placed *sorted = arena_alloc((size_t)(count ? count : 1) * sizeof *sorted);
    float far = 0;
    for (int i = 0; i < w->xyz.count; i++) far = fmaxf(far, fabsf(w->xyz.items[i]));
    const float tolerance = fmaxf(0.0001f, far * 0.000001f);
    for (int i = 0; i < count; i++) {
        const float *p = at(w, i);
        sorted[i] = (placed){p[0], p[1], p[2], i};
        same[i] = i;
    }
    qsort(sorted, (size_t)count, sizeof *sorted, by_place);
    for (int i = 0; i < count; i++) {
        for (int k = i - 1; k >= 0 && sorted[i].x - sorted[k].x <= tolerance; k--) {
            if (fabsf(sorted[i].y - sorted[k].y) > tolerance || fabsf(sorted[i].z - sorted[k].z) > tolerance) continue;
            const int a = same[sorted[i].point], b = same[sorted[k].point];
            if (b < a) same[sorted[i].point] = b;
            else same[sorted[k].point] = a;
        }
    }
    // The first of each, whatever order they were met in
    for (int i = 0; i < count; i++) {
        int to = i;
        while (same[to] != to) to = same[to];
        same[i] = to;
    }
    return same;
}

// ---------------------------------------------------------------------------
// Neighbors

typedef struct edge {
    int low, high; // Its points
    int of;        // The triangle's place, times three, and its edge's
} edge;

static int by_points(const void *a, const void *b)
{
    const edge *e = a, *f = b;
    if (e->low != f->low) return e->low < f->low ? -1 : 1;
    if (e->high != f->high) return e->high < f->high ? -1 : 1;
    return (e->of > f->of) - (e->of < f->of);
}

// The triangles over each edge with the same two points, as the package's Build joins them: two, and no third
static void join_same(work *w)
{
    const int *same = same_points(w);
    const int count = w->all.count * 3;
    edge *edges = arena_alloc((size_t)(count ? count : 1) * sizeof *edges);
    w->neighbors = arena_alloc((size_t)(count ? count : 1) * sizeof *w->neighbors);
    int held = 0;
    for (int i = 0; i < count; i++) {
        const triangle *t = &w->all.items[i / 3];
        const int a = same[t->corners[i % 3]], b = same[t->corners[(i + 1) % 3]];
        w->neighbors[i] = -1;
        if (a != b) edges[held++] = (edge){a < b ? a : b, a < b ? b : a, i};
    }
    qsort(edges, (size_t)held, sizeof *edges, by_points);
    for (int i = 0; i + 1 < held; i++) {
        if (edges[i].low != edges[i + 1].low || edges[i].high != edges[i + 1].high) continue;
        w->neighbors[edges[i].of] = edges[i + 1].of / 3;
        w->neighbors[edges[i + 1].of] = edges[i].of / 3;
        const edge *first = &edges[i];
        for (i++; i + 1 < held && edges[i + 1].low == first->low && edges[i + 1].high == first->high; i++) {}
    }
}

static int by_side(const void *a, const void *b)
{
    const border *p = a, *q = b;
    const float x = fminf(p->ax, p->bx), y = fminf(q->ax, q->bx);
    if (x != y) return x < y ? -1 : 1;
    const int i = p->triangle * 3 + p->edge, k = q->triangle * 3 + q->edge;
    return (i > k) - (i < k);
}

// The edges nothing is across, by where they start from the side
static borders borders_of(const work *w)
{
    borders all = {0};
    for (int i = 0; i < w->all.count * 3; i++) {
        if (w->neighbors[i] >= 0) continue;
        const triangle *t = &w->all.items[i / 3];
        const float *a = at(w, t->corners[i % 3]), *b = at(w, t->corners[(i + 1) % 3]);
        const border one = {i / 3, i % 3, a[0], a[1], a[2], b[0], b[1], b[2]};
        vec_push(all, one);
    }
    if (all.count) qsort(all.items, (size_t)all.count, sizeof *all.items, by_side);
    return all;
}

static float length_of(const border *e)
{
    return hypotf(e->bx - e->ax, e->bz - e->az);
}

// How far along `e` a point is, 0 to 1, and how far beside it, seen from above
static float along_of(const border *e, const float x, const float z, float *beside)
{
    const float dx = e->bx - e->ax, dz = e->bz - e->az, length = length_of(e);
    *beside = fabsf((x - e->ax) * dz - (z - e->az) * dx) / length;
    return ((x - e->ax) * dx + (z - e->az) * dz) / (length * length);
}

static float height_at(const border *e, const float along)
{
    return e->ay + (e->by - e->ay) * along;
}

// Whether the triangles of two borders are joined across a gap: a region is so to the others, not to itself over a thin wall
static bool joins(const work *w, const border *e, const border *f)
{
    const int a = w->all.items[e->triangle].region, b = w->all.items[f->triangle].region;
    return !w->apart || (a != b && !w->apart[a] && !w->apart[b]);
}

// Whether `f` runs along `e` the other way, and where on `e` (from, to) and on `f` that is
static bool runs_along(const work *w, const border *e, const border *f, float *e_from, float *e_to, float *f_from, float *f_to)
{
    const float e_length = length_of(e), f_length = length_of(f);
    if (e_length < SLIVER || f_length < SLIVER || e->triangle == f->triangle) return false;
    if ((e->bx - e->ax) * (f->bx - f->ax) + (e->bz - e->az) * (f->bz - f->az) >= 0) return false;
    // Rounding: a millionth of how far out they are, as the package has for corners
    const float far = fmaxf(fmaxf(fabsf(e->ax), fabsf(e->az)), fmaxf(fabsf(e->bx), fabsf(e->bz)));
    const bool gap = joins(w, e, f);
    const float reach = fmaxf(gap ? w->reach : 0, fmaxf(SLIVER, far * 0.000002f));
    float beside_a, beside_b;
    const float a = along_of(e, f->ax, f->az, &beside_a), b = along_of(e, f->bx, f->bz, &beside_b);
    if (beside_a > reach || beside_b > reach) return false;
    // `f` goes the other way: its end is first on `e`
    *e_from = fminf(fmaxf(b, 0), 1);
    *e_to = fminf(fmaxf(a, 0), 1);
    if ((*e_to - *e_from) * e_length < SLIVER) return false;
    float beside;
    *f_from = fminf(fmaxf(along_of(f, e->ax + (e->bx - e->ax) * *e_to, e->az + (e->bz - e->az) * *e_to, &beside), 0), 1);
    *f_to = fminf(fmaxf(along_of(f, e->ax + (e->bx - e->ax) * *e_from, e->az + (e->bz - e->az) * *e_from, &beside), 0), 1);
    const float apart = fmaxf(fabsf(height_at(e, *e_from) - height_at(f, *f_to)), fabsf(height_at(e, *e_to) - height_at(f, *f_from)));
    return apart <= fmaxf(gap ? w->step : 0, 0.0001f);
}

static void cut_at(cuts *all, const borders *of, const int border, const float along)
{
    const float length = length_of(&of->items[border]);
    if (along * length < SLIVER || (1 - along) * length < SLIVER) return; // Its own end
    const cut one = {border, along};
    vec_push(*all, one);
}

static int by_border(const void *a, const void *b)
{
    const cut *p = a, *q = b;
    if (p->border != q->border) return p->border < q->border ? -1 : 1;
    return (p->along > q->along) - (p->along < q->along);
}

// Every two borders that run along each other are handed to `met`
typedef void on_met(void *user, int e, int f, float e_from, float e_to, float f_from, float f_to);

static void each_met(const work *w, const borders *all, on_met *met, void *user)
{
    for (int i = 0; i < all->count; i++) {
        const border *e = &all->items[i];
        const float side = fmaxf(e->ax, e->bx) + fmaxf(w->reach, 0.01f);
        const float low = fminf(e->az, e->bz) - fmaxf(w->reach, 0.01f), high = fmaxf(e->az, e->bz) + fmaxf(w->reach, 0.01f);
        for (int k = i + 1; k < all->count && fminf(all->items[k].ax, all->items[k].bx) <= side; k++) {
            const border *f = &all->items[k];
            float e_from, e_to, f_from, f_to;
            if (fmaxf(f->az, f->bz) < low || fminf(f->az, f->bz) > high) continue;
            if (runs_along(w, e, f, &e_from, &e_to, &f_from, &f_to)) met(user, i, k, e_from, e_to, f_from, f_to);
        }
    }
}

typedef struct cutting {
    const borders *of;
    cuts all;
} cutting;

static void met_cut(void *user, const int e, const int f, const float e_from, const float e_to, const float f_from, const float f_to)
{
    cutting *c = user;
    cut_at(&c->all, c->of, e, e_from);
    cut_at(&c->all, c->of, e, e_to);
    cut_at(&c->all, c->of, f, f_from);
    cut_at(&c->all, c->of, f, f_to);
}

// A triangle with points along its edges, as triangles with none: cut from its first to the corner across, until none is left
static void split(work *w, const triangle t, const int *const points[3], const int counts[3], const int into)
{
    for (int e = 0; e < 3; e++) {
        if (!counts[e]) continue;
        const int a = t.corners[e], b = t.corners[(e + 1) % 3], c = t.corners[(e + 2) % 3], p = points[e][0];
        // a, p, c: its edges a to p and p to c have none, c to a its own
        split(w, (triangle){{a, p, c}, t.area, t.region}, (const int *const[3]){NULL, NULL, points[(e + 2) % 3]}, (const int[3]){0, 0, counts[(e + 2) % 3]}, into);
        // p, b, c: the rest of the edge, and b to c its own
        split(w, (triangle){{p, b, c}, t.area, t.region}, (const int *const[3]){points[e] + 1, points[(e + 1) % 3], NULL},
              (const int[3]){counts[e] - 1, counts[(e + 1) % 3], 0}, -1);
        return;
    }
    if (into >= 0) w->all.items[into] = t; // In its own place, so that what isn't cut stays where it was
    else vec_push(w->all, t);
}

// Cuts the borders at each other's corners. False where none runs along another, but for corners the same
static bool cut_borders(work *w)
{
    const borders all = borders_of(w);
    cutting c = {.of = &all};
    each_met(w, &all, met_cut, &c);
    if (!c.all.count) return false;
    qsort(c.all.items, (size_t)c.all.count, sizeof *c.all.items, by_border);
    const int before = w->all.count;
    int *first = arena_alloc((size_t)before * 3 * sizeof *first); // Each edge's points in `points`, and how many
    int *many = arena_alloc((size_t)before * 3 * sizeof *many);
    int *points = arena_alloc((size_t)c.all.count * sizeof *points);
    for (int i = 0, held = 0; i < c.all.count;) {
        const border *e = &all.items[c.all.items[i].border];
        const int edge = e->triangle * 3 + e->edge;
        const float length = length_of(e);
        float last = -1;
        first[edge] = held;
        for (const int of = c.all.items[i].border; i < c.all.count && c.all.items[i].border == of; i++) {
            const float along = c.all.items[i].along;
            if (last >= 0 && (along - last) * length < SLIVER) continue;
            last = along;
            points[held++] = w->xyz.count / 3;
            vec_push(w->xyz, e->ax + (e->bx - e->ax) * along);
            vec_push(w->xyz, height_at(e, along));
            vec_push(w->xyz, e->az + (e->bz - e->az) * along);
        }
        many[edge] = held - first[edge];
    }
    for (int t = 0; t < before; t++) {
        const int *const own[3] = {points + first[t * 3], points + first[t * 3 + 1], points + first[t * 3 + 2]};
        const int counts[3] = {many[t * 3], many[t * 3 + 1], many[t * 3 + 2]};
        if (counts[0] + counts[1] + counts[2]) split(w, w->all.items[t], own, counts, t);
    }
    return true;
}

typedef struct joining {
    work *w;
    const borders *of;
    float *apart; // Each border's, from the one it's joined to
    int *to;
} joining;

// The pieces of two borders cut at each other's corners: as long as each other, to a sliver or two
static void met_join(void *user, const int e, const int f, const float e_from, const float e_to, const float f_from, const float f_to)
{
    joining *j = user;
    const border *a = &j->of->items[e], *b = &j->of->items[f];
    const float a_length = length_of(a), b_length = length_of(b), slack = 3 * SLIVER;
    if (e_from * a_length > slack || (1 - e_to) * a_length > slack || f_from * b_length > slack || (1 - f_to) * b_length > slack) return;
    // The nearest in height, of a floor over another
    const float apart = fabsf(a->ay + a->by - b->ay - b->by);
    if ((j->to[e] >= 0 && j->apart[e] <= apart) || (j->to[f] >= 0 && j->apart[f] <= apart)) return;
    if (j->to[e] >= 0) j->to[j->to[e]] = -1;
    if (j->to[f] >= 0) j->to[j->to[f]] = -1;
    j->to[e] = f;
    j->to[f] = e;
    j->apart[e] = j->apart[f] = apart;
}

static int join_borders(work *w)
{
    const borders all = borders_of(w);
    if (!all.count) return 0;
    joining j = {w, &all, arena_alloc((size_t)all.count * sizeof(float)), arena_alloc((size_t)all.count * sizeof(int))};
    for (int i = 0; i < all.count; i++) j.to[i] = -1;
    each_met(w, &all, met_join, &j);
    int joined = 0;
    for (int i = 0; i < all.count; i++) {
        if (j.to[i] < 0) continue;
        const border *a = &all.items[i], *b = &all.items[j.to[i]];
        w->neighbors[a->triangle * 3 + a->edge] = b->triangle;
        w->climb = fmaxf(w->climb, fmaxf(fabsf(a->ay - b->by), fabsf(a->by - b->ay)));
        joined++;
    }
    return joined;
}

// ---------------------------------------------------------------------------
// Reading

static bool whole(const graph_json *is, const int least, const int most, int *out)
{
    if (is->kind != GJ_NUMBER || is->number != floor(is->number) || is->number < least || is->number > most) return false;
    *out = (int)is->number;
    return true;
}

// A list of the areas': numbers from `least`, or whole ones
static void check_areas(baker *b, const graph_json *is, const char *key, const double least, const bool bits)
{
    const graph_json *list = bake_list(b, is, key);
    if (list && list->count > AREAS) bake_fault(b, list, "'%s' has %d areas, and a NavMesh can have %d", key, list->count, AREAS);
    for (int i = 0; list && i < list->count; i++) {
        const graph_json *one = list->items[i];
        if (one->kind != GJ_NUMBER || !(one->number >= least) || !isfinite((float)one->number) || (bits && one->number != floor(one->number)))
            bake_fault(b, one, "'%s' must have %s from %g", key, bits ? "whole numbers" : "numbers", least);
        else if (!strcmp(key, "costs") && one->number < 0.001) // The search needs a metre of anything to cost something
            bake_fault(b, one, "the area %d costs %g a metre, which is no cost to compare the others with. Give it one of 0.001 or more", i, one->number);
    }
}

// Each triangle's region, of those the engine baked in: a region's triangles follow those of the one before it
static int *read_regions(baker *b, const graph_json *is, work *w, const int triangles)
{
    const graph_json *list = bake_list(b, is, "regions");
    if (!list) return NULL;
    int *of = arena_alloc((size_t)(triangles + 1) * sizeof *of), held = 0;
    bool *apart = arena_alloc((size_t)(list->count + 1) * sizeof *apart);
    for (int i = 0; i < list->count; i++) {
        const graph_json *one = list->items[i], *many = graph_json_get(one, "triangles");
        int count = 0;
        bake_known(b, one, "a region", "triangles apart");
        if (!many || !whole(many, 0, triangles - held, &count)) bake_fault(b, one, "a region's 'triangles' are how many it has, of the %d in 'indices'", triangles);
        apart[i] = bake_flag(b, one, "apart", false);
        for (int k = 0; k < count; k++) of[held++] = i;
    }
    if (held < triangles) bake_fault(b, list, "'regions' have %d of the %d triangles", held, triangles);
    w->apart = apart;
    return of;
}

// Three numbers, a place in the mesh's own space
static bool read_place(baker *b, const graph_json *is, const char *key, float *xyz)
{
    const graph_json *list = bake_list(b, is, key);
    bool good = list && list->count == 3;
    for (int i = 0; good && i < 3; i++) {
        good = list->items[i]->kind == GJ_NUMBER && isfinite((float)list->items[i]->number);
        if (good) xyz[i] = (float)list->items[i]->number;
    }
    if (!good) bake_fault(b, list ? list : is, "a link's '%s' is a place in the mesh's space, of three numbers", key);
    return good;
}

// The links the bake made, held to what the package takes of one (WrongWith in packages/navigation/link.purr), which never
// reads these for faults
static void check_links(baker *b, const graph_json *is)
{
    const graph_json *list = bake_list(b, is, "links");
    for (int i = 0; list && i < list->count; i++) {
        const graph_json *one = list->items[i], *said;
        bake_known(b, one, "a link", "start end width bothWays mask area cost entering reach rise single smart kind at");
        if (one->kind != GJ_OBJECT) continue;
        float start[3], end[3];
        const bool from = read_place(b, one, "start", start), to = read_place(b, one, "end", end);
        if (from && to && start[0] == end[0] && start[1] == end[1] && start[2] == end[2]) bake_fault(b, one, "both ends of a link are in one place. Leave it out, or move one to where it goes");
        static const char *const lengths[] = {"width", "cost", "entering", "reach", "rise"};
        for (int k = 0; k < 5; k++) {
            const double value = bake_number(b, one, lengths[k], 0);
            if (value >= 0 && isfinite((float)value)) continue;
            if (k < 3) bake_fault(b, graph_json_get(one, lengths[k]), "a link's '%s' is 0 or more", lengths[k]);
            else if (value != -1) bake_fault(b, graph_json_get(one, lengths[k]), "a link's '%s' is 0 or more, or -1 for %s", lengths[k], k == 3 ? "the radius of those who walk the mesh" : "as high as they step up");
        }
        int kept = 0;
        if ((said = graph_json_get(one, "area")) && !whole(said, -1, AREAS - 1, &kept)) bake_fault(b, said, "a link's 'area' is 0 to %d, or -1 for a cost of its own", AREAS - 1);
        if ((said = graph_json_get(one, "mask")) && (!whole(said, INT_MIN, INT_MAX, &kept) || !kept)) bake_fault(b, said, "a link's 'mask' is the bits of those who may take it, or -1 for all");
        if ((said = graph_json_get(one, "kind")) && !whole(said, 0, INT_MAX, &kept)) bake_fault(b, said, "a link's 'kind' is a whole number, 0 or more");
        bake_flag(b, one, "bothWays", true);
        bake_flag(b, one, "single", false);
        bake_flag(b, one, "smart", false);
    }
}

bake_navmesh *bake_navmesh_read(baker *b, const graph_json *is)
{
    const bool failed = b->failed;
    b->failed = false;
    bake_known(b, is, "a NavMesh", "name called at agent first radius height step reach regions vertices indices areas costs entering layers links");
    bake_navmesh *mesh = NEW(bake_navmesh);
    mesh->is = is;
    mesh->name = bake_text(b, is, "name", "");
    mesh->called = bake_text(b, is, "called", "");
    mesh->agent = bake_text(b, is, "agent", "");
    mesh->first = bake_flag(b, is, "first", false);
    if (!mesh->name.len) bake_fault(b, is, "a NavMesh needs a 'name'");
    work w = {.reach = (float)bake_number(b, is, "reach", 0), .step = (float)bake_number(b, is, "step", 0)};
    const graph_json *vertices = bake_list(b, is, "vertices"), *indices = bake_list(b, is, "indices"), *areas = bake_list(b, is, "areas");
    check_areas(b, is, "costs", 0, false);
    check_areas(b, is, "entering", 0, false);
    check_areas(b, is, "layers", INT_MIN, true);
    check_links(b, is);
    if (!vertices || !indices || vertices->count % 3 || indices->count % 3) bake_fault(b, is, "'vertices' are three numbers each, and 'indices' three a triangle");
    else if (areas && areas->count * 3 != indices->count) bake_fault(b, areas, "'areas' must have one for each of the %d triangles", indices->count / 3);
    for (int i = 0; !b->failed && i < vertices->count; i++) {
        const graph_json *one = vertices->items[i];
        if (one->kind != GJ_NUMBER || !isfinite((float)one->number)) bake_fault(b, one, "'vertices' must have numbers");
        else vec_push(w.xyz, (float)one->number);
    }
    const int *regions = b->failed ? NULL : read_regions(b, is, &w, indices->count / 3);
    for (int i = 0; !b->failed && i < indices->count; i += 3) {
        triangle t = {.region = regions ? regions[i / 3] : 0};
        for (int k = 0; k < 3; k++) {
            if (!whole(indices->items[i + k], 0, vertices->count / 3 - 1, &t.corners[k]))
                bake_fault(b, indices->items[i + k], "'indices' must have places in 'vertices', of %d points", vertices->count / 3);
        }
        if (areas && !whole(areas->items[i / 3], 0, AREAS - 1, &t.area)) bake_fault(b, areas->items[i / 3], "'areas' must have areas, 0 to %d", AREAS - 1);
        if (b->failed) break;
        // Facing up, as the package walks them. One standing on its edge, or with no size, isn't walked at all
        const float *p = at(&w, t.corners[0]), *q = at(&w, t.corners[1]), *r = at(&w, t.corners[2]);
        const float up = (q[2] - p[2]) * (r[0] - p[0]) - (q[0] - p[0]) * (r[2] - p[2]);
        if (fabsf(up) < 1e-8f) continue;
        if (up < 0) {
            const int kept = t.corners[1];
            t.corners[1] = t.corners[2];
            t.corners[2] = kept;
        }
        vec_push(w.all, t);
    }
    if (!b->failed) {
        join_same(&w);
        if (cut_borders(&w)) join_same(&w);
        mesh->joined = join_borders(&w);
        mesh->climb = w.climb;
        mesh->points = w.xyz.count / 3;
        mesh->triangles = w.all.count;
        mesh->xyz = w.xyz.items;
        mesh->neighbors = w.neighbors;
        mesh->corners = arena_alloc((size_t)(w.all.count + 1) * 3 * sizeof *mesh->corners);
        mesh->areas = arena_alloc((size_t)(w.all.count + 1) * sizeof *mesh->areas);
        for (int i = 0; i < w.all.count; i++) {
            memcpy(mesh->corners + (size_t)i * 3, w.all.items[i].corners, sizeof w.all.items[i].corners);
            mesh->areas[i] = w.all.items[i].area;
        }
    }
    const bool good = !b->failed;
    b->failed |= failed;
    return good ? mesh : NULL;
}

// ---------------------------------------------------------------------------
// The row

static void put_ints(sb *out, const char *key, const int *values, const int count)
{
    sb_printf(out, ", %s = [", key);
    for (int i = 0; i < count; i++) {
        if (i) sb_put(out, i % 30 ? ", " : ",\n");
        bake_put_int(out, values[i]);
    }
    sb_put(out, "]");
}

static void put_points(sb *out, const char *key, const float *xyz, const int count)
{
    sb_printf(out, "%s = [", key);
    for (int i = 0; i < count; i++) {
        if (i) sb_put(out, i % 10 ? ", " : ",\n");
        sb_put(out, "float3(");
        for (int k = 0; k < 3; k++) {
            if (k) sb_put(out, ", ");
            bake_put_float(out, (double)xyz[i * 3 + k]);
        }
        sb_put(out, ")");
    }
    sb_put(out, "]");
}

static float clamped(const float value, const float least, const float most)
{
    return value < least ? least : value > most ? most : value;
}

// What NavMesh.Build works out besides the neighbors, by its own arithmetic: each triangle's middle, and the triangles
// in buckets seen from above (packages/navigation; packages/navigation/test/baked_test.c holds the two together)
static void put_built(sb *out, const bake_navmesh *m)
{
    const int n = m->triangles;
    float *centers = arena_alloc((size_t)(n + 1) * 3 * sizeof *centers);
    for (int i = 0; i < n * 3; i++) {
        const int *t = m->corners + i / 3 * 3;
        const int axis = i % 3;
        centers[i] = (m->xyz[t[0] * 3 + axis] + m->xyz[t[1] * 3 + axis] + m->xyz[t[2] * 3 + axis]) / 3;
    }
    sb_put(out, ", ");
    put_points(out, "centers", centers, n);
    float min_x = m->xyz[0], max_x = min_x, min_z = m->xyz[2], max_z = min_z;
    for (int i = 1; i < m->points; i++) {
        const float x = m->xyz[i * 3], z = m->xyz[i * 3 + 2];
        min_x = x < min_x ? x : min_x;
        max_x = x > max_x ? x : max_x;
        min_z = z < min_z ? z : min_z;
        max_z = z > max_z ? z : max_z;
    }
    const float width = fmaxf(max_x - min_x, 0.001f), height = fmaxf(max_z - min_z, 0.001f);
    float cell = fmaxf(sqrtf(width * height * 2 / (float)n), 0.001f);
    const int cols = (int)clamped(floorf(width / cell) + 1, 1, 1024), rows = (int)clamped(floorf(height / cell) + 1, 1, 1024);
    cell = fmaxf(cell, fmaxf(width / (float)cols, height / (float)rows));
    const float pad = cell * 0.0001f;
#define BUCKET(v, from, most) ((int)clamped(floorf(((v) - (from)) / cell), 0, (float)((most) - 1)))
    int *start = arena_alloc((size_t)(cols * rows + 1) * sizeof *start), *items = NULL;
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 1) {
            int sum = 0;
            for (int i = 0; i <= cols * rows; i++) {
                const int count = start[i];
                start[i] = sum;
                sum += count;
            }
            items = arena_alloc((size_t)(sum + 1) * sizeof *items);
        }
        for (int t = 0; t < n; t++) {
            const float *a = m->xyz + m->corners[t * 3] * 3, *b = m->xyz + m->corners[t * 3 + 1] * 3, *c = m->xyz + m->corners[t * 3 + 2] * 3;
            const int x0 = BUCKET(fminf(a[0], fminf(b[0], c[0])) - pad, min_x, cols), x1 = BUCKET(fmaxf(a[0], fmaxf(b[0], c[0])) + pad, min_x, cols);
            const int z0 = BUCKET(fminf(a[2], fminf(b[2], c[2])) - pad, min_z, rows), z1 = BUCKET(fmaxf(a[2], fmaxf(b[2], c[2])) + pad, min_z, rows);
            for (int z = z0; z <= z1; z++) {
                for (int x = x0; x <= x1; x++) {
                    const int k = z * cols + x;
                    if (pass) items[start[k]] = t;
                    start[k]++;
                }
            }
        }
    }
#undef BUCKET
    for (int i = cols * rows; i > 0; i--) start[i] = start[i - 1];
    start[0] = 0;
    sb_put(out, ", gridX = ");
    bake_put_float(out, (double)min_x);
    sb_put(out, ", gridZ = ");
    bake_put_float(out, (double)min_z);
    sb_put(out, ", gridCell = ");
    bake_put_float(out, (double)cell);
    sb_printf(out, ", gridCols = %d, gridRows = %d", cols, rows);
    put_ints(out, "bucketStart", start, cols * rows + 1);
    put_ints(out, "bucketItems", items, start[cols * rows]);
    sb_put(out, ", built = true");
}

// The areas' numbers. Costs are what a metre of each is to the others, and the package's search needs 1 at the least: all of
// them, and what entering costs, by the dearer way to say the same
static void put_areas(baker *b, const graph_json *is, const char *key, const double by)
{
    const graph_json *list = bake_list(b, is, key);
    if (!list || !list->count) return;
    sb_printf(&b->out, ", %s = [", key);
    for (int i = 0; i < list->count; i++) {
        if (i) sb_put(&b->out, ", ");
        bake_put_float(&b->out, list->items[i]->number * by);
    }
    sb_put(&b->out, "]");
}

// The links the bake made, each with what isn't as the package has it anyway. What they cost is as the engine says it: the
// package scales it as the areas' (`scale`)
static void put_links(baker *b, const graph_json *list)
{
    sb *out = &b->out;
    sb_put(out, ",\n    links = [");
    for (int i = 0; i < list->count; i++) {
        const graph_json *one = list->items[i];
        sb_put(out, i ? ",\n        Navigation.BakedLink { " : "\n        Navigation.BakedLink { ");
        static const char *const ends[] = {"start", "end"};
        for (int k = 0; k < 2; k++) {
            float xyz[3];
            if (!read_place(b, one, ends[k], xyz)) return;
            sb_printf(out, "%s%s = float3(", k ? ", " : "", ends[k]);
            for (int c = 0; c < 3; c++) {
                if (c) sb_put(out, ", ");
                bake_put_float(out, (double)xyz[c]);
            }
            sb_put(out, ")");
        }
        static const struct {
            const char *key;
            double usual;
        } numbers[] = {{"width", 0}, {"cost", 1}, {"entering", 0}, {"reach", 1}};
        for (int k = 0; k < 4; k++) {
            const double value = bake_number(b, one, numbers[k].key, numbers[k].usual);
            if (value == numbers[k].usual) continue;
            sb_printf(out, ", %s = ", numbers[k].key);
            bake_put_float(out, value);
        }
        if (graph_json_get(one, "rise")) {
            sb_put(out, ", rise = ");
            bake_put_float(out, bake_number(b, one, "rise", 0));
        }
        static const char *const wholes[] = {"area", "mask"};
        for (int k = 0; k < 2; k++) {
            const int value = (int)bake_number(b, one, wholes[k], -1);
            if (value == -1) continue;
            sb_printf(out, ", %s = ", wholes[k]);
            bake_put_int(out, value);
        }
        if (!bake_flag(b, one, "bothWays", true)) sb_put(out, ", bothWays = false");
        if (bake_flag(b, one, "single", false)) sb_put(out, ", single = true");
        if (bake_flag(b, one, "smart", false)) sb_put(out, ", smart = true");
        if (graph_json_get(one, "kind")) {
            sb_put(out, ", kind = ");
            bake_put_int(out, (int)bake_number(b, one, "kind", 0));
        }
        sb_put(out, " }");
    }
    sb_put(out, "\n    ]");
}

// Whether a match has links, as packages/navigation asks it (LINKS there): one that has none is built from the same row as if
// it said nothing of them
#define NAMED(word) "PACKAGE_NAMED_" #word " || "
static const char has_links[] = "#if " NAMED(Link) NAMED(LinkInfo) NAMED(SetLinks) NAMED(LinkReached) NAMED(LinkCrossing) NAMED(LinkOf) NAMED(NextLink) NAMED(OnLink)
    NAMED(CompleteLink) NAMED(crossesLinks) NAMED(LinkBusy) NAMED(BakedLink) NAMED(CloseLink) NAMED(LinkCame) NAMED(overLink) "PACKAGE_DECLARED";

// An agent type's name as the match has it: Unreal's names are the same in capitals or small letters, and code's is made
// small as it asks (compiler/unreal/navigation.inc)
static str agent_named(const diag_host host, const str name)
{
    if (host != DIAG_HOST_UNREAL) return name;
    char *const small = str_to_cstr(name);
    for (char *c = small; *c; c++) *c = *c >= 'A' && *c <= 'Z' ? (char)(*c + 32) : *c;
    return str_from(small);
}

void bake_navmesh_write(baker *b, const bake_navmesh *m)
{
    sb *out = &b->out;
    double least = 1; // The least a metre of any area costs, where that's below 1
    sb_printf(out, "data Navigation.Baked " STR_FMT "\n{\n    mesh = Navigation.NavMesh { ", STR_ARG(m->name));
    if (m->triangles) {
        put_points(out, "vertices", m->xyz, m->points);
        put_ints(out, "indices", m->corners, m->triangles * 3);
        bool areas = false;
        for (int i = 0; i < m->triangles && !areas; i++) areas = m->areas[i] != 0;
        if (areas) put_ints(out, "areas", m->areas, m->triangles);
        const graph_json *costs = bake_list(b, m->is, "costs");
        for (int i = 0; costs && i < costs->count; i++) {
            const double cost = costs->items[i]->number;
            if (cost > 0 && cost < least) least = cost;
        }
        put_areas(b, m->is, "costs", 1 / least);
        put_areas(b, m->is, "entering", 1 / least);
        if (m->climb > 0) {
            sb_put(out, ", climb = ");
            bake_put_float(out, m->climb);
        }
        put_ints(out, "neighbors", m->neighbors, m->triangles * 3);
        put_built(out, m);
    }
    sb_put(out, " },\n    agent = ");
    bake_put_string(out, agent_named(b->host, m->agent));
    if (m->first) sb_put(out, ", first = true");
    static const char *const sizes[] = {"radius", "height"};
    for (int i = 0; i < 2; i++) {
        const double size = bake_number(b, m->is, sizes[i], 0);
        if (!(size > 0)) continue;
        sb_printf(out, ", %s = ", sizes[i]);
        bake_put_float(out, size);
    }
    const graph_json *layers = bake_list(b, m->is, "layers");
    if (layers && layers->count) {
        sb_put(out, ", layers = [");
        for (int i = 0; i < layers->count; i++) {
            if (i) sb_put(out, ", ");
            bake_put_int(out, (int)(int64_t)layers->items[i]->number);
        }
        sb_put(out, "]");
    }
    const graph_json *links = bake_list(b, m->is, "links");
    if (links && links->count) put_links(b, links);
    const double step = bake_number(b, m->is, "step", 0);
    if (m->triangles && (step > 0 || least < 1)) { // What a link that joins it asks, one of the game's too
        sb_printf(out, "\n%s\n    ", has_links);
        if (step > 0) {
            sb_put(out, ", step = ");
            bake_put_float(out, step);
        }
        if (least < 1) {
            sb_put(out, ", scale = ");
            bake_put_float(out, 1 / least);
        }
        sb_put(out, "\n#endif");
    }
    sb_put(out, "\n}\n");
}

// ---------------------------------------------------------------------------
// What the game's code asks

// How a NavMesh gets in the match, in each engine's words
static const char *const host_bakes[DIAG_HOST_COUNT] = {
    [DIAG_HOST_PURR] = "Bake one in the engine's editor",
    [DIAG_HOST_UNITY] = "Add a NavMeshSurface to a scene or prefab of the match, press Bake on it and save",
    [DIAG_HOST_GODOT] = "Add a NavigationRegion3D to a scene of the match, press Bake NavigationMesh with it selected and save",
    [DIAG_HOST_GODOT_CSHARP] = "Add a NavigationRegion3D to a scene of the match, press Bake NavigationMesh with it selected and save",
    [DIAG_HOST_UNREAL] = "Add a Nav Mesh Bounds Volume to the match's level, choose Build > Build Paths and save",
};

bool bake_navmesh_lacks(const diag_host host, const str *agents, const int count, const str asked, const bool walks, sb *problem, sb *fix)
{
    for (int i = 0; i < count; i++) {
        if (str_eq(agent_named(host, agents[i]), agent_named(host, asked))) return false;
    }
    if (count && walks && !asked.len && host == DIAG_HOST_UNREAL) return false; // One that names none walks the ground that fits it (AgentThatFits)
    const char *const kind = host == DIAG_HOST_UNREAL ? "agent" : "agent type"; // Project Settings > Navigation System > Agents
    const char *bakes = host_bakes[host] ? host_bakes[host] : host_bakes[DIAG_HOST_PURR];
    sb named = {0};
    for (int i = 0; i < count; i++) {
        bool before = !agents[i].len;
        for (int k = 0; k < i && !before; k++) before = str_eq(agents[k], agents[i]);
        if (!before) sb_printf(&named, "%s\"" STR_FMT "\"", named.len ? ", " : "", STR_ARG(agents[i]));
    }
    const char *const does = walks ? "walks" : "asks";
    if (!count) {
        sb_printf(problem, "%s a baked NavMesh, and the match has none", does);
        sb_printf(fix, "%s, or give %s ground made in code with %s", bakes, host == DIAG_HOST_GODOT || host == DIAG_HOST_GODOT_CSHARP ? "a node" : host == DIAG_HOST_UNREAL ? "an Actor" : "an object", host == DIAG_HOST_GODOT ? "Navigation.set_ground" : host == DIAG_HOST_UNREAL ? "FMatchNavigation::SetGround" : "Navigation.SetGround");
    } else if (asked.len) {
        sb_printf(problem, "%s the NavMesh of the %s \"" STR_FMT "\", and the match has none baked for it", does, kind, STR_ARG(asked));
        sb_printf(fix, "The match has %s. Use one of those, or bake a NavMesh for \"" STR_FMT "\"", named.data, STR_ARG(asked));
    } else {
        const int one = (int)strcspn(named.data, ",");
        sb_printf(problem, "%s the NavMesh of the project's first %s, and the match has none baked for it", does, kind);
        sb_printf(fix, "The match has %s. ", named.data);
        if (walks) sb_put(fix, "Give the agent one of those");
        else if (host == DIAG_HOST_UNREAL) sb_printf(fix, "Name one, as in FMatchNavigation::For(TEXT(%.*s))", one, named.data);
        else sb_printf(fix, "Name one, as in For(%.*s)", one, named.data);
        sb_printf(fix, ", or bake a NavMesh for the first %s", kind);
    }
    return true;
}

void bake_navmeshes(baker *b, const graph_json *is)
{
    bake_known(b, is, "'navmeshes'", "meshes asks ground");
    if (b->failed) return;
    const graph_json *meshes = bake_list(b, is, "meshes"), *asks = bake_list(b, is, "asks");
    VEC(bake_navmesh *) read = {0};
    VEC(str) agents = {0};
    for (int i = 0; meshes && i < meshes->count; i++) {
        bake_navmesh *mesh = bake_navmesh_read(b, meshes->items[i]);
        if (!mesh) continue;
        for (int k = 0; k < read.count; k++) {
            if (str_eq(read.items[k]->name, mesh->name)) bake_fault(b, mesh->is, "two NavMeshes are named '" STR_FMT "'", STR_ARG(mesh->name));
        }
        vec_push(read, mesh);
        vec_push(agents, mesh->agent);
        if (mesh->first) vec_push(agents, str_from(""));
        bake_navmesh_write(b, mesh);
    }
    if (b->failed) return; // An agent type may be one of a NavMesh that wasn't read
    if (bake_flag(b, is, "ground", false)) return; // The game's code gives objects ground it makes, which each of them walks too
    static const char *const codes[DIAG_HOST_COUNT] = {
        [DIAG_HOST_GODOT] = "PGD0205: ", [DIAG_HOST_GODOT_CSHARP] = "PGC0096: ", [DIAG_HOST_UNREAL] = "PUE0088: ",
    };
    for (int i = 0; asks && i < asks->count; i++) {
        const graph_json *one = asks->items[i];
        bake_known(b, one, "an ask", "agent said at anyone walks");
        const bool walks = bake_flag(b, one, "walks", false);
        sb problem = {0}, fix = {0};
        if (!bake_navmesh_lacks(b->host, agents.items, agents.count, bake_text(b, one, "agent", ""), walks, &problem, &fix)) continue;
        // A function any code may call is of every match the project has, and nothing of this one may call it
        const bool maybe = bake_flag(b, one, "anyone", false);
        (maybe ? diag_warning : diag_error_rule)(bake_place(b, one), walks ? "%s" STR_FMT " %s. %s." : "%s`" STR_FMT "` %s. %s.", codes[b->host] ? codes[b->host] : "",
                                              STR_ARG(bake_text(b, one, "said", "this")), problem.data, fix.data);
        b->failed = b->failed || !maybe;
    }
}
