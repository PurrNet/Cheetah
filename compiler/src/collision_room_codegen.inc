// The room a game's own collision meshes and terrain take, for the physics library to make (purr_collision_room,
// purr/resident.h). Every value of the package's MeshCollider and
// HeightFieldCollider the program writes is counted, whichever host's bake wrote it: each mesh once for each place it
// is cooked at, as Box3D keeps it, by the most its triangles take cooked. The count is of the program and its assets,
// so it's the same in every build that plays together.
//
// All the scenes' are counted together: a match that goes from one to the next keeps what it cooked.
//
// Included by codegen.c.

#include "../../packages/box3d/box3d_limits.h"

// What is written for a field: where the match keeps lists as objects, what the new one is made of
static const expr *collider_written(const expr *e)
{
    while (e && e->kind == E_LITERAL && e->type.kind == TY_STRUCT && e->type.decl->is_box && e->inits.count == 1) e = e->inits.items[0].value;
    return e;
}

// A number the values that cook to the same thing share: what is written, as the checker left it
static uint64_t collider_key(uint64_t h, const expr *e)
{
    e = collider_written(e);
    if (!e) return purr_hash_more(h, "", 1);
    const int32_t kinds[3] = {(int32_t)e->kind, (int32_t)e->op, e->bool_value};
    h = purr_hash_more(h, kinds, sizeof kinds);
    if (e->bind == BIND_ASSET && e->constant && e->constant->asset && e->constant->asset->count == 1)
        return purr_hash_more(h, e->constant->asset->items[0].hash, 32); // Two names of one file are one mesh
    h = purr_hash_more(h, e->text.ptr, (size_t)e->text.len);
    h = purr_hash_more(h, e->name.ptr, (size_t)e->name.len);
    h = purr_hash_more(h, e->member.ptr, (size_t)e->member.len);
    h = purr_hash_more(h, &e->int_value, sizeof e->int_value);
    if (e->object) h = collider_key(h, e->object);
    if (e->lhs) h = collider_key(h, e->lhs);
    if (e->rhs) h = collider_key(h, e->rhs);
    for (int i = 0; i < e->args.count; i++) h = collider_key(h, e->args.items[i]);
    return h;
}

// What a mesh of so many points and triangles is cooked to, at the most: its points, a triangle's corners and what
// Box3D keeps of it, and a tree over them
static double mesh_cooked_bytes(const double points, const double triangles) { return 512.0 + 12.0 * points + 40.0 * triangles; }
static double terrain_cooked_bytes(const double heights) { return 512.0 + 6.0 * heights; }

static double baked_cooked_bytes(const decl *asset)
{
    const asset_value *v = asset ? asset->asset : NULL;
    if (!v || v->count != 1) return 0.0;
    size_t length = 0;
    const uint8_t *bytes = asset_match_bytes(&v->items[0], &length);
    uint32_t head[2];
    if (!bytes || length < 24) return 0.0;
    const double size = (double)length;
    memcpy(head, bytes + 12, sizeof head);
    if (!memcmp(bytes, "PURRMESH", 8) && 24.0 + 12.0 * head[0] + 4.0 * head[1] == size) return mesh_cooked_bytes(head[0], head[1] / 3.0);
    if (!memcmp(bytes, "PURRTERR", 8) && 36.0 + 4.0 * head[0] * head[1] <= size) return terrain_cooked_bytes((double)head[0] * head[1]);
    return 0.0;
}

static double collider_cooked_bytes(const expr *e, uint64_t *key)
{
    double points = 0, triangles = 0, heights = 0, baked = 0;
    for (int i = 0; i < e->inits.count; i++) {
        const field_init *init = &e->inits.items[i];
        if (str_eq_c(init->name, "friction") || str_eq_c(init->name, "bounce") || !init->value) continue;
        const expr *const value = collider_written(init->value);
        *key = purr_hash_more(*key, init->name.ptr, (size_t)init->name.len);
        *key = collider_key(*key, value);
        const asset_value *made = value->bind == BIND_ASSET && value->constant ? value->constant->asset : NULL;
        const double many = made && made->count == 1 && made->items[0].built ? made->items[0].count
                          : value->kind == E_LIST && !value->sized ? value->args.count : 0;
        if (str_eq_c(init->name, "baked") && value->bind == BIND_ASSET) baked = baked_cooked_bytes(value->constant);
        else if (str_eq_c(init->name, "vertices")) points = many;
        else if (str_eq_c(init->name, "indices")) triangles = many / 3.0;
        else if (str_eq_c(init->name, "heights")) heights = many;
    }
    return baked + (triangles > 0 ? mesh_cooked_bytes(points, triangles) : 0.0) + (heights > 0 ? terrain_cooked_bytes(heights) : 0.0);
}

typedef struct cooked_collider {
    uint64_t key;
    double bytes;
} cooked_collider;

static int compare_cooked(const void *a, const void *b)
{
    const cooked_collider *x = a, *y = b;
    return x->key < y->key ? -1 : x->key > y->key;
}

enum {
    COLLISION_SPARE = 64,  // ...and what's left beside the game's own, for the meshes its code makes
    COLLISION_STEP = 32,   // Counted in steps of as many, so an edit of a level seldom makes it another number
};

// Said as the program loads, where its own come to more than the least less the spare
static void gen_collision_room(gen *g)
{
    const program *prog = g->prog;
    if (g->opts->info) g->opts->info->collision_bytes = 0;
    if (!prog->uses_resident || !prog->collider_values.count) return;
    cooked_collider *all = malloc(sizeof *all * (size_t)prog->collider_values.count);
    if (!all) abort();
    int count = 0;
    for (int i = 0; i < prog->collider_values.count; i++) {
        uint64_t key = PURR_HASH_START;
        const double bytes = collider_cooked_bytes(prog->collider_values.items[i], &key);
        if (bytes > 0) all[count++] = (cooked_collider){purr_hash_end(key), bytes};
    }
    qsort(all, (size_t)count, sizeof *all, compare_cooked);
    double total = 0;
    for (int i = 0; i < count; i++) {
        if (i == 0 || all[i].key != all[i - 1].key) total += all[i].bytes;
    }
    free(all);
    if (g->opts->info) g->opts->info->collision_bytes = total;
    double room = total / 1048576.0 + COLLISION_SPARE;
    if (room <= BOX3D_GEOMETRY_LEAST) return;
    room = room > BOX3D_GEOMETRY_MOST ? BOX3D_GEOMETRY_MOST : ceil(room / COLLISION_STEP) * COLLISION_STEP;
    sb_printf(&g->c, "// The game's own collision meshes and terrain come to %.1f MiB cooked: %d MiB is made for them (purr/resident.h)\n"
                     "__attribute__((constructor)) static void purr_game_collision_room(void)\n{\n"
                     "    purr_collision_room_is(%uu);\n}\n\n", total / 1048576.0, (int)room, (unsigned)room << 20);
}
