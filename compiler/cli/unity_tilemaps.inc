// Unity's Tilemaps as packages/tiles': where the game's simulated C# uses one (the identities' facts, "tilemaps"), each Tilemap
// of a scene or a prefab is a Tiles.Tilemap of its entity, each Grid a Tiles.CellGrid, and the TilemapCollider2D on a map, or
// the CompositeCollider2D it merges into, the package's Tiles.TileColliders, which makes its shapes of what's in the map as
// that changes. Where no code uses one, nothing here is of the match, and a tilemap's collider is the shapes the editor
// exported (unity_physics2d.inc, physics2d_exported).
//
// Two passes, as a MeshCollider's mesh (unity_meshes.inc): the bake lists each map, each Grid and each tile it meets in the
// meshes' wanted list, the editor exports what's missing or stale beside the meshes and builds again. Each export is a text:
// - <the file's guid>_<the component's fileID there>.tiles, a map's or a Grid's: "PURRTILES 2", where its cells are, and what's
//   in them (tilemap_take_in). An instance of a prefab has one of its own, as its tiles may be painted over.
// - <guid>_<fileID>.tile, a tile asset's: "PURRTILE 1", its classes, and how it lies and collides (tile_take_in).
// - <guid>_<fileID>.rest2d, a composite's that merges other colliders than tilemaps': the shapes of those alone, as a .shapes2d is.
// A build puts the tiles, and what the maps are made of, each once, into a source of the game's (UNITY_TILES_PATH), and lists
// the tiles in the map of assets as one data type's rows, by which this machine's own code gets a tile's asset back.
//
// Included by unity_assets.c after unity_physics2d.inc, whose shapes these are one more of.

#define TILE_CHUNK 256 // A chunk's cells: the package's SIDE by SIDE
enum { TILE_OWN_SHAPE = 1, TILE_OWN_COLLIDER = 2, TILE_OWN_TURN = 4, TILE_OWN_COLOR = 8, TILE_OWN_FLAGS = 16 }; // The package's Looks

// How a tile lies and collides
typedef struct tile_look {
    int collider; // The package's TileCollider, which Unity's Tile.ColliderType is numbered as
    double turn[4], move[3];
    double (*points)[2];
    int point_count, point_capacity;
    struct tile_ring { int from, count; bool piece; } *rings; // Its outlines, and what they're cut in
    int ring_count, ring_capacity;
} tile_look;

typedef struct tile_export {
    char guid[33];
    int64_t id;
    int state; // MESH_MISSING, MESH_UNREADABLE or MESH_READ
    bool stale;
    char *row, *name; // Its row's name, and its own
    char **classes;   // Its C# class and those above it up to TileBase, that not in them
    int class_count, class_capacity;
    double color[4];
    int flags, drawn; // Unity's TileFlags, and whether it has a sprite
    tile_look *looks; // The first as it is alone, the others where that depends on the tiles around it
    int look_count, look_capacity;
    int *around;
    int around_count;
} tile_export;

// What a cell of a map has: its tile, and what's its own
typedef struct tile_kind {
    int tile; // Which of `tiles`
    int own;
    tile_look look;
    double color[4];
    int flags;
} tile_kind;

typedef struct tilemap_export {
    char guid[33];
    int64_t id;
    int state;
    bool stale;
    const char *layout, *cells; // Its rows' names, NULL for none
    int least[3], most[3];
    double moments[6]; // What its solid tiles are, in its own units (moments_add)
} tilemap_export;

static struct {
    project *p;
    tile_export **tiles;
    int tile_count, tile_capacity;
    tilemap_export **maps;
    int map_count, map_capacity;
    struct tiles_row { const char *type; char *name, *values, *said; } *rows; // The Layouts, Shapes and Cells, each once, and what the map of assets says of it
    int row_count, row_capacity;
} tilemaps;

// ---------------------------------------------------------------------------
// The facts, and the start of a bake
// ---------------------------------------------------------------------------

static void tilemaps_reset(void) { tilemaps_asked = false; }

static void tilemaps_facts_read(const json *facts)
{
    const json *asked = json_get(facts, "tilemaps");
    if (asked && asked->kind == JSON_TRUE) tilemaps_asked = true;
}

static void tile_look_free(tile_look *l)
{
    free(l->points);
    free(l->rings);
}

static void tilemaps_begin(project *p)
{
    tilemaps.p = p;
    for (int i = 0; i < tilemaps.tile_count; i++) {
        tile_export *x = tilemaps.tiles[i];
        for (int k = 0; k < x->class_count; k++) free(x->classes[k]);
        for (int k = 0; k < x->look_count; k++) tile_look_free(&x->looks[k]);
        free(x->classes), free(x->looks), free(x->around), free(x->row), free(x->name), free(x);
    }
    tilemaps.tile_count = 0;
    for (int i = 0; i < tilemaps.map_count; i++) free(tilemaps.maps[i]);
    tilemaps.map_count = 0;
    for (int i = 0; i < tilemaps.row_count; i++) free(tilemaps.rows[i].name), free(tilemaps.rows[i].values), free(tilemaps.rows[i].said);
    tilemaps.row_count = 0;
}

// ---------------------------------------------------------------------------
// Reading an export
// ---------------------------------------------------------------------------

// Whether the line at `at` is `word`'s, whose values `at` is then at
static bool tiles_word(const char **at, const char *word)
{
    const size_t n = strlen(word);
    if (strncmp(*at, word, n) != 0 || ((*at)[n] != ' ' && (*at)[n] != '\n' && (*at)[n] != '\r')) return false;
    *at += n;
    return true;
}

static bool tiles_number(const char **at, double *out)
{
    while (**at == ' ') ++*at;
    if (!**at || **at == '\n' || **at == '\r') return false;
    char *end;
    *out = strtod(*at, &end);
    if (end == *at || !isfinite(*out)) return false;
    *at = end;
    return true;
}

static bool tiles_numbers(const char **at, double *out, const int count)
{
    for (int i = 0; i < count; i++) {
        if (!tiles_number(at, &out[i])) return false;
    }
    return true;
}

static bool tiles_integer(const char **at, int *out)
{
    double v;
    if (!tiles_number(at, &v) || v < INT32_MIN || v > INT32_MAX || v != floor(v)) return false;
    *out = (int)v;
    return true;
}

static bool tiles_integers(const char **at, int *out, const int count)
{
    for (int i = 0; i < count; i++) {
        if (!tiles_integer(at, &out[i])) return false;
    }
    return true;
}

// The version after an export's first word, the only one there is
static bool tiles_line_end(const char **at);
static bool tiles_first(const char **at, const int now)
{
    int version;
    return tiles_integer(at, &version) && version == now && tiles_line_end(at);
}

// ...what's left of the line, malloc'd
static char *tiles_text(const char **at)
{
    while (**at == ' ') ++*at;
    const size_t n = strcspn(*at, "\r\n");
    char *out = grab(n + 1);
    memcpy(out, *at, n);
    *at += n;
    return out;
}

// Ends a line that is read whole, false for one with more on it
static bool tiles_line_end(const char **at)
{
    while (**at == ' ' || **at == '\r') ++*at;
    if (**at == '\n') ++*at;
    else if (**at) return false;
    return true;
}

// "ring" or "piece", its points' count, and each one's x and y
static bool tiles_ring(const char **at, tile_look *l, const bool piece)
{
    int count;
    if (!tiles_integer(at, &count) || count < 3 || count > 100000 || (piece && count > PHYSICS2D_CORNERS)) return false;
    grow((void **)&l->rings, &l->ring_capacity, l->ring_count, sizeof *l->rings);
    l->rings[l->ring_count++] = (struct tile_ring){l->point_count, count, piece};
    for (int i = 0; i < count; i++) {
        double p[2];
        if (!tiles_numbers(at, p, 2)) return false;
        grow((void **)&l->points, &l->point_capacity, l->point_count, sizeof *l->points);
        memcpy(l->points[l->point_count++], p, sizeof p);
    }
    return true;
}

static tile_look tile_look_new(void)
{
    return (tile_look){.turn = {1, 0, 0, 1}};
}

static tile_look *tile_look_add(tile_export *x)
{
    grow((void **)&x->looks, &x->look_capacity, x->look_count, sizeof *x->looks);
    x->looks[x->look_count] = tile_look_new();
    return &x->looks[x->look_count++];
}

// A tile's export: "PURRTILE 1", then a line each:
//   name <its asset's>
//   class <one, by its whole name>          the most derived first
//   collider <Tile.ColliderType>
//   turn <where its x goes: x y> <its y> <how far from its place: x y z>
//   color <r g b a>
//   flags <TileFlags>
//   drawn 0|1                               whether it has a sprite
//   ring|piece <points> <x y>...            of its shape: an outline, counterclockwise round what's solid, or a convex piece
//   look                                    one more way it is: the collider, turn, ring and piece after it are that one's
//   around <looks counted from 0>...        256 or 512 of them (the package's Tile.around)
static bool tile_take_in(tile_export *x, const char *at)
{
    if (!tiles_word(&at, "PURRTILE") || !tiles_first(&at, 1)) return false;
    tile_look *l = &x->looks[0];
    while (*at) {
        bool read;
        if (tiles_word(&at, "name")) {
            free(x->name);
            x->name = tiles_text(&at);
            read = true;
        } else if (tiles_word(&at, "class")) {
            grow((void **)&x->classes, &x->class_capacity, x->class_count, sizeof *x->classes);
            x->classes[x->class_count++] = tiles_text(&at);
            read = true;
        } else if (tiles_word(&at, "collider")) {
            read = tiles_integer(&at, &l->collider) && l->collider >= 0 && l->collider <= 2;
        } else if (tiles_word(&at, "turn")) {
            read = tiles_numbers(&at, l->turn, 4) && tiles_numbers(&at, l->move, 3);
        } else if (tiles_word(&at, "color")) {
            read = tiles_numbers(&at, x->color, 4);
        } else if (tiles_word(&at, "flags")) {
            read = tiles_integer(&at, &x->flags);
        } else if (tiles_word(&at, "drawn")) {
            read = tiles_integer(&at, &x->drawn);
        } else if (tiles_word(&at, "ring")) {
            read = tiles_ring(&at, l, false);
        } else if (tiles_word(&at, "piece")) {
            read = tiles_ring(&at, l, true);
        } else if (tiles_word(&at, "look")) {
            l = tile_look_add(x);
            read = true;
        } else if (tiles_word(&at, "around")) {
            x->around = grab(512 * sizeof *x->around);
            while (x->around_count < 512 && tiles_integer(&at, &x->around[x->around_count])) {
                const int look = x->around[x->around_count++];
                if (look < 0 || look >= x->look_count - 1) return false;
            }
            read = x->around_count == 256 || x->around_count == 512;
        } else {
            return false;
        }
        if (!read || !tiles_line_end(&at)) return false;
    }
    return x->around_count > 0 || x->look_count == 1;
}

// The name of the row that is `values`, one more of `type`'s or the one that was: each by what's in it, so the same in
// every build
static const char *tiles_row(const char *type, const char *start, text *values)
{
    uint64_t h = 14695981039346656037ull;
    for (const char *c = values->s; *c; c++) h = (h ^ (uint64_t)(unsigned char)*c) * 1099511628211ull;
    text name = {0};
    putf(&name, "%s_%08x%08x", start, (unsigned)(h >> 32), (unsigned)h);
    for (int i = 0; i < tilemaps.row_count; i++) {
        if (strcmp(tilemaps.rows[i].name, name.s) != 0) continue;
        free(name.s);
        free(values->s);
        return tilemaps.rows[i].name;
    }
    grow((void **)&tilemaps.rows, &tilemaps.row_capacity, tilemaps.row_count, sizeof *tilemaps.rows);
    tilemaps.rows[tilemaps.row_count++] = (struct tiles_row){type, name.s, values->s, NULL};
    return name.s;
}

static void tiles_put(text *t, const char *name)
{
    putf(t, "%s%s = ", t->n ? ", " : "", name);
}

static void tiles_put_points(text *t, const char *name, const double (*points)[2], const int count)
{
    tiles_put(t, name);
    for (int i = 0; i < count; i++) {
        puts_(t, i ? ", " : "[");
        put_vector(t, "float2", 2, points[i]);
    }
    puts_(t, "]");
}

static bool tile_turned(const double turn[4]) { return turn[0] != 1 || turn[1] != 0 || turn[2] != 0 || turn[3] != 1; }

static void tiles_put_turn(text *t, const double turn[4], const double move[3])
{
    if (tile_turned(turn)) tiles_put(t, "turn"), put_vector(t, "float4", 4, turn);
    if (move[0] != 0 || move[1] != 0 || move[2] != 0) tiles_put(t, "move"), put_vector(t, "float3", 3, move);
}

static void tiles_put_color(text *t, const double color[4])
{
    tiles_put(t, "color");
    put_vector(t, "Color", 4, color);
}

// The Tiles.Shape a look has, as its `shape`: nothing for none
static void tiles_put_shape(text *t, const tile_look *l)
{
    if (!l->ring_count) return;
    text values = {0};
    tiles_put_points(&values, "points", (const double (*)[2])l->points, l->point_count);
    for (int piece = 0; piece < 2; piece++) {
        bool any = false;
        for (int i = 0; i < l->ring_count; i++) {
            if (l->rings[i].piece != (piece != 0)) continue;
            if (!any) tiles_put(&values, piece ? "pieces" : "rings");
            putf(&values, "%sTiles.Ring { from = %d, count = %d }", any ? ", " : "[", l->rings[i].from, l->rings[i].count);
            any = true;
        }
        if (any) puts_(&values, "]");
    }
    tiles_put(t, "shape");
    putf(t, "Tiles.Shape.%s", tiles_row("Shape", "S", &values));
}

static const char *const tile_colliders[] = {"None", "Shape", "Cell"};

static void tiles_put_look(text *t, const tile_look *l)
{
    if (l->collider) {
        tiles_put(t, "collider");
        putf(t, "Tiles.TileCollider.%s", tile_colliders[l->collider]);
    }
    tiles_put_shape(t, l);
    tiles_put_turn(t, l->turn, l->move);
}

// The tile that is object `id` of the asset `guid`, read once a bake: one that isn't exported yet is there all the same, by
// its file's name, and collides with nothing
static tile_export *tile_export_of(const char *guid, const int64_t id)
{
    for (int i = 0; i < tilemaps.tile_count; i++) {
        if (tilemaps.tiles[i]->id == id && strcmp(tilemaps.tiles[i]->guid, guid) == 0) return tilemaps.tiles[i];
    }
    grow((void **)&tilemaps.tiles, &tilemaps.tile_capacity, tilemaps.tile_count, sizeof *tilemaps.tiles);
    tile_export *x = tilemaps.tiles[tilemaps.tile_count++] = grab(sizeof *x);
    snprintf(x->guid, sizeof x->guid, "%s", guid);
    x->id = id;
    x->state = MESH_MISSING;
    tile_look_add(x);
    for (int i = 0; i < 4; i++) x->color[i] = 1;
    const asset *file = asset_of_kind(tilemaps.p, guid, META_DATA);
    char *path = mesh_path(guid, id, ".tile"), *body = disk_read(path, NULL);
    if (body) {
        x->state = tile_take_in(x, body) ? MESH_READ : MESH_UNREADABLE;
        x->stale = file && disk_mtime(file->path) > disk_mtime(path);
    }
    if (x->state != MESH_READ) { // (what was read of it before a line that can't be is none of it)
        while (x->look_count > 1) tile_look_free(&x->looks[--x->look_count]);
        tile_look_free(&x->looks[0]);
        x->looks[0] = tile_look_new();
        x->around_count = 0;
    }
    if (!x->name || !x->name[0]) {
        free(x->name);
        x->name = file ? asset_name(file->local) : dup("Tile");
    }
    // Its row is named by which it is, too: as tiles of one name are, whichever of them a build meets first
    uint32_t h = path_hash(guid);
    for (int i = 0; i < 64; i += 8) h = (h ^ (uint32_t)((uint64_t)id >> i & 255u)) * 16777619u;
    char *name = entity_name(x->name);
    text row = {0};
    putf(&row, "%s_%08x", name, (unsigned)h);
    x->row = row.s;
    free(name);
    free(body);
    free(path);
    return x;
}

// The row of the tile a data type's asset is (write_rows)
static char *tile_row_of(const char *guid, const int64_t id) { return tile_export_of(guid, id)->row; }

// ---------------------------------------------------------------------------
// What a map's tiles weigh
// ---------------------------------------------------------------------------

// Adds a polygon to `out`: how much there is of it, how much times x and y, and times xx, xy and yy
static void moments_add(double out[6], const double (*p)[2], const int count)
{
    double sum[6] = {0};
    for (int i = 0; i < count; i++) {
        const double *a = p[i], *b = p[(i + 1) % count];
        const double cross = a[0] * b[1] - a[1] * b[0];
        sum[0] += cross / 2;
        for (int k = 0; k < 2; k++) sum[1 + k] += cross * (a[k] + b[k]) / 6;
        sum[3] += cross * (a[0] * a[0] + a[0] * b[0] + b[0] * b[0]) / 12;
        sum[4] += cross * (a[0] * b[1] + 2 * a[0] * a[1] + 2 * b[0] * b[1] + b[0] * a[1]) / 24;
        sum[5] += cross * (a[1] * a[1] + a[1] * b[1] + b[1] * b[1]) / 12;
    }
    for (int k = 0; k < 6; k++) out[k] += sum[0] < 0 ? -sum[k] : sum[k];
}

// ...and adds what `m` (where x goes, and y) and `d` make of what's in `in`
static void moments_moved(double out[6], const double in[6], const double m[4], const double d[2])
{
    const double size = fabs(m[0] * m[3] - m[1] * m[2]), a = in[0];
    const double s[2] = {m[0] * in[1] + m[2] * in[2], m[1] * in[1] + m[3] * in[2]};
    const double xx = m[0] * m[0] * in[3] + 2 * m[0] * m[2] * in[4] + m[2] * m[2] * in[5];
    const double xy = m[0] * m[1] * in[3] + (m[0] * m[3] + m[2] * m[1]) * in[4] + m[2] * m[3] * in[5];
    const double yy = m[1] * m[1] * in[3] + 2 * m[1] * m[3] * in[4] + m[3] * m[3] * in[5];
    out[0] += size * a;
    out[1] += size * (s[0] + a * d[0]);
    out[2] += size * (s[1] + a * d[1]);
    out[3] += size * (xx + 2 * s[0] * d[0] + a * d[0] * d[0]);
    out[4] += size * (xy + s[0] * d[1] + s[1] * d[0] + a * d[0] * d[1]);
    out[5] += size * (yy + 2 * s[1] * d[1] + a * d[1] * d[1]);
}

// ---------------------------------------------------------------------------
// A map's export
// ---------------------------------------------------------------------------

// Where a map's cells are: the package's Layout
typedef struct tilemap_layout {
    double steps[10]; // From a cell to the one after it along x, y and z, and how much further an odd row's and an odd column's are
    double (*outline)[2];
    int outline_count, outline_capacity;
    int lattice, axes[3];
    double aside[2], anchor[2], middle[3], depth, size[3], gap[3];
} tilemap_layout;

static const char *tilemap_layout_row(const tilemap_layout *l)
{
    static const struct { const char *name; double usual[2]; } steps[5] =
        {{"stepX", {1, 0}}, {"stepY", {0, 1}}, {"stepZ", {0, 0}}, {"oddRow", {0, 0}}, {"oddColumn", {0, 0}}};
    text t = {0};
    puts_(&t, "");
    for (int i = 0; i < 5; i++) {
        const double *v = &l->steps[2 * i];
        if (v[0] != steps[i].usual[0] || v[1] != steps[i].usual[1]) tiles_put(&t, steps[i].name), put_vector(&t, "float2", 2, v);
    }
    if (l->outline_count) tiles_put_points(&t, "outline", (const double (*)[2])l->outline, l->outline_count);
    if (l->aside[0] != 0 || l->aside[1] != 0) tiles_put(&t, "aside"), put_vector(&t, "float2", 2, l->aside);
    if (l->lattice) tiles_put(&t, "lattice"), puts_(&t, "true");
    if (l->anchor[0] != 0 || l->anchor[1] != 0) tiles_put(&t, "anchor"), put_vector(&t, "float2", 2, l->anchor);
    if (l->middle[0] != 0 || l->middle[1] != 0 || l->middle[2] != 0) tiles_put(&t, "middle"), put_vector(&t, "float3", 3, l->middle);
    if (l->depth != 0) tiles_put(&t, "depth"), number(&t, l->depth);
    if (l->axes[0] != 0 || l->axes[1] != 1 || l->axes[2] != 2) {
        tiles_put(&t, "axes");
        putf(&t, "int3(%d, %d, %d)", l->axes[0], l->axes[1], l->axes[2]);
    }
    if (l->size[0] != 1 || l->size[1] != 1 || l->size[2] != 0) tiles_put(&t, "size"), put_vector(&t, "float3", 3, l->size);
    if (l->gap[0] != 0 || l->gap[1] != 0 || l->gap[2] != 0) tiles_put(&t, "gap"), put_vector(&t, "float3", 3, l->gap);
    return tiles_row("Layout", "L", &t);
}

// What a cell with a kind of tile in it is solid with, about its place: a whole cell, or its tile's shape, turned about what
// the tile is placed by (the package's FormOf)
static void tilemap_kind_moments(const tilemap_layout *l, const tile_export *tile, const tile_kind *k, double out[6])
{
    static const double as_it_is[4] = {1, 0, 0, 1};
    memset(out, 0, 6 * sizeof *out);
    const tile_look *own = &k->look, *as = &tile->looks[0];
    const int collider = k->own & TILE_OWN_COLLIDER ? own->collider : as->collider;
    const tile_look *shape = k->own & TILE_OWN_SHAPE ? own : as, *lies = k->own & TILE_OWN_TURN ? own : as;
    double alone[6] = {0}, turned[6] = {0};
    if (collider == 2 && l->axes[2] == 2) {
        const double back[2] = {l->aside[0] - l->anchor[0], l->aside[1] - l->anchor[1]};
        double cell[6] = {0};
        moments_add(cell, (const double (*)[2])l->outline, l->outline_count);
        moments_moved(alone, cell, as_it_is, back);
    }
    for (int i = 0; i < shape->ring_count && collider == 1; i++) {
        if (shape->rings[i].piece) moments_add(alone, (const double (*)[2])&shape->points[shape->rings[i].from], shape->rings[i].count);
    }
    static const double nowhere[2] = {0, 0};
    const bool still = collider == 2 && !tile->drawn && !(k->own & TILE_OWN_SHAPE);
    moments_moved(turned, alone, still ? as_it_is : lies->turn, still ? nowhere : lies->move);
    moments_moved(out, turned, as_it_is, l->anchor);
}

static void tiles_said_numbers(text *t, const char *name, const double *v, const int count)
{
    putf(t, ", \"%s\": [", name);
    for (int i = 0; i < count; i++) putf(t, i ? ", %.9g" : "%.9g", v[i]);
    puts_(t, "]");
}

// What a map's cells have, once each, for the map of assets, by which this machine's own code puts one on a Tilemap that
// shows the match (PurrRunner.Tiles.cs): the tile's row, and what's the cell's own but its shape, which only a sprite says
static char *tilemap_kinds_said(tile_export *const *tiles, const tile_kind *kinds, const int count)
{
    text t = {0};
    puts_(&t, "");
    for (int i = 0; i < count; i++) {
        const tile_kind *k = &kinds[i];
        puts_(&t, i ? ", {\"tile\": " : "{\"tile\": ");
        put_json(&t, tiles[k->tile]->row);
        if (k->own) putf(&t, ", \"own\": %d", k->own);
        if (k->own & TILE_OWN_COLLIDER) putf(&t, ", \"collider\": %d", k->look.collider);
        if (k->own & TILE_OWN_TURN) tiles_said_numbers(&t, "turn", k->look.turn, 4), tiles_said_numbers(&t, "move", k->look.move, 3);
        if (k->own & TILE_OWN_COLOR) tiles_said_numbers(&t, "color", k->color, 4);
        if (k->own & TILE_OWN_FLAGS) putf(&t, ", \"flags\": %d", k->flags);
        puts_(&t, "}");
    }
    return t.s;
}

static bool tilemap_in_order(const int a[3], const int b[3]) // (the package's BakedChunk finds one so)
{
    return a[2] != b[2] ? a[2] < b[2] : a[1] != b[1] ? a[1] < b[1] : a[0] < b[0];
}

// A map's or a Grid's export: "PURRTILES 2", then a line each:
//   layout <x and y of each of the package's stepX, stepY, stepZ, oddRow and oddColumn>
//   outline <points> <x y>...
//   aside <x y>                             (or not said)
//   lattice 0|1
//   anchor <x y>
//   middle <x y z>
//   depth <each z's>
//   axes <three of 0, 1 and 2>
//   size <x y z>
//   gap <x y z>
//   bounds <the first cell> <the one past the last>
//   tile <guid> <fileID>                    each of its tiles, counted from 0
//   kind <tile> <what's its own>            what cells have, counted from 1; and after it, of what is, each in a line as a
//                                           tile's export has it: collider, turn, color, flags, ring and piece
//   chunk <x y z> <kinds>...                256 cells, 0 for one with none, in the order of z, y and x
static bool tilemap_take_in(tilemap_export *x, const char *at)
{
    if (!tiles_word(&at, "PURRTILES") || !tiles_first(&at, 2)) return false;
    tilemap_layout l = {.steps = {1, 0, 0, 1}, .axes = {0, 1, 2}, .size = {1, 1, 0}};
    tile_export **tiles = NULL;
    tile_kind *kinds = NULL;
    int tile_count = 0, tile_capacity = 0, kind_count = 0, kind_capacity = 0, chunk_count = 0;
    double (*solid)[6] = NULL;
    text chunks = {0}, cells = {0};
    int before[3] = {0};
    bool read = true;
    while (*at && read) {
        tile_kind *k = kind_count ? &kinds[kind_count - 1] : NULL;
        if (tiles_word(&at, "layout")) {
            read = tiles_numbers(&at, l.steps, 10);
        } else if (tiles_word(&at, "outline")) {
            int count = 0;
            read = tiles_integer(&at, &count) && count >= 0 && count <= 64;
            for (int i = 0; i < count && read; i++) {
                grow((void **)&l.outline, &l.outline_capacity, l.outline_count, sizeof *l.outline);
                read = tiles_numbers(&at, l.outline[l.outline_count++], 2);
            }
        } else if (tiles_word(&at, "aside")) {
            read = tiles_numbers(&at, l.aside, 2);
        } else if (tiles_word(&at, "lattice")) {
            read = tiles_integer(&at, &l.lattice);
        } else if (tiles_word(&at, "anchor")) {
            read = tiles_numbers(&at, l.anchor, 2);
        } else if (tiles_word(&at, "middle")) {
            read = tiles_numbers(&at, l.middle, 3);
        } else if (tiles_word(&at, "depth")) {
            read = tiles_number(&at, &l.depth);
        } else if (tiles_word(&at, "axes")) {
            read = tiles_integers(&at, l.axes, 3);
            for (int i = 0; i < 3; i++) read = read && l.axes[i] >= 0 && l.axes[i] <= 2;
        } else if (tiles_word(&at, "size")) {
            read = tiles_numbers(&at, l.size, 3);
        } else if (tiles_word(&at, "gap")) {
            read = tiles_numbers(&at, l.gap, 3);
        } else if (tiles_word(&at, "bounds")) {
            read = tiles_integers(&at, x->least, 3) && tiles_integers(&at, x->most, 3);
        } else if (tiles_word(&at, "tile")) {
            while (*at == ' ') at++;
            char guid[33] = {0};
            const size_t n = strcspn(at, " \r\n");
            read = n == 32;
            if (read) memcpy(guid, at, 32);
            at += n;
            char *end;
            const int64_t id = strtoll(at, &end, 10);
            read = read && end != at;
            at = end;
            if (read) {
                grow((void **)&tiles, &tile_capacity, tile_count, sizeof *tiles);
                tiles[tile_count++] = tile_export_of(guid, id);
            }
        } else if (tiles_word(&at, "kind")) {
            tile_kind one = {.look = tile_look_new()};
            read = tiles_integer(&at, &one.tile) && tiles_integer(&at, &one.own)
                   && one.tile >= 0 && one.tile < tile_count;
            if (read) {
                grow((void **)&kinds, &kind_capacity, kind_count, sizeof *kinds);
                kinds[kind_count++] = one;
            }
        } else if (k && tiles_word(&at, "collider")) {
            read = tiles_integer(&at, &k->look.collider) && k->look.collider >= 0 && k->look.collider <= 2;
        } else if (k && tiles_word(&at, "turn")) {
            read = tiles_numbers(&at, k->look.turn, 4) && tiles_numbers(&at, k->look.move, 3);
        } else if (k && tiles_word(&at, "color")) {
            read = tiles_numbers(&at, k->color, 4);
        } else if (k && tiles_word(&at, "flags")) {
            read = tiles_integer(&at, &k->flags);
        } else if (k && tiles_word(&at, "ring")) {
            read = tiles_ring(&at, &k->look, false);
        } else if (k && tiles_word(&at, "piece")) {
            read = tiles_ring(&at, &k->look, true);
        } else if (tiles_word(&at, "chunk")) {
            if (!solid) {
                solid = grab(sizeof *solid * (size_t)(kind_count + 1));
                for (int i = 0; i < kind_count; i++) tilemap_kind_moments(&l, tiles[kinds[i].tile], &kinds[i], solid[i]);
            }
            int place[3];
            read = tiles_integers(&at, place, 3) && (!chunk_count || tilemap_in_order(before, place));
            if (read) putf(&chunks, "%sint3(%d, %d, %d)", chunk_count ? ", " : "", place[0], place[1], place[2]);
            for (int i = 0; i < TILE_CHUNK && read; i++) {
                int kind;
                read = tiles_integer(&at, &kind) && kind >= 0 && kind <= kind_count;
                if (!read) break;
                putf(&cells, cells.n ? ", %d" : "%d", kind);
                if (!kind || solid[kind - 1][0] == 0) continue;
                static const double as_it_is[4] = {1, 0, 0, 1};
                const double cx = place[0] * 16.0 + i % 16, cy = place[1] * 16.0 + i / 16;
                double at_cell[3] = {0, 0, l.depth * place[2]}; // Along the cells' own axes,
                for (int a = 0; a < 2; a++) {
                    at_cell[a] = l.steps[a] * cx + l.steps[2 + a] * cy + l.steps[4 + a] * place[2];
                    if (fmod(cy, 2) != 0) at_cell[a] += l.steps[6 + a];
                    if (fmod(cx, 2) != 0) at_cell[a] += l.steps[8 + a];
                }
                const double d[2] = {at_cell[l.axes[0]], at_cell[l.axes[1]]}; // ...and the map's
                moments_moved(x->moments, solid[kind - 1], as_it_is, d);
            }
            memcpy(before, place, sizeof before);
            chunk_count++;
        } else {
            read = false;
        }
        read = read && tiles_line_end(&at);
    }
    if (read) x->layout = tilemap_layout_row(&l);
    if (read && chunk_count) {
        text values = {0};
        putf(&values, "chunks = [%s], kinds = [", chunks.s);
        for (int i = 0; i < kind_count; i++) {
            const tile_kind *k = &kinds[i];
            text of = {0};
            putf(&of, "tile = Tiles.Tile.%s", tiles[k->tile]->row);
            if (k->own) putf(&of, ", own = %d", k->own);
            if (k->own & TILE_OWN_SHAPE) tiles_put_shape(&of, &k->look);
            if (k->own & TILE_OWN_COLLIDER) tiles_put(&of, "collider"), putf(&of, "Tiles.TileCollider.%s", tile_colliders[k->look.collider]);
            if (k->own & TILE_OWN_TURN) { // (a cell's own has no other to go by where it's left out)
                tiles_put(&of, "turn"), put_vector(&of, "float4", 4, k->look.turn);
                tiles_put(&of, "move"), put_vector(&of, "float3", 3, k->look.move);
            }
            if (k->own & TILE_OWN_COLOR) tiles_put_color(&of, k->color);
            if (k->own & TILE_OWN_FLAGS) tiles_put(&of, "flags"), putf(&of, "%d", k->flags);
            putf(&values, "%sTiles.CellKind { %s }", i ? ", " : "", of.s);
            free(of.s);
        }
        puts_(&values, "], cells = [");
        put(&values, cells.s, cells.n);
        puts_(&values, "]");
        x->cells = tiles_row("Cells", "C", &values);
        for (int i = 0; i < tilemaps.row_count; i++) {
            if (tilemaps.rows[i].name == x->cells && !tilemaps.rows[i].said) tilemaps.rows[i].said = tilemap_kinds_said(tiles, kinds, kind_count);
        }
    }
    for (int i = 0; i < kind_count; i++) tile_look_free(&kinds[i].look);
    free(tiles), free(kinds), free(solid), free(l.outline), free(chunks.s), free(cells.s);
    return read;
}

static const tilemap_export *tilemap_export_of(const node *n, const ident *as)
{
    for (int i = 0; i < tilemaps.map_count; i++) {
        if (tilemaps.maps[i]->id == as->file_id && strcmp(tilemaps.maps[i]->guid, as->guid) == 0) return tilemaps.maps[i];
    }
    grow((void **)&tilemaps.maps, &tilemaps.map_capacity, tilemaps.map_count, sizeof *tilemaps.maps);
    tilemap_export *x = tilemaps.maps[tilemaps.map_count++] = grab(sizeof *x);
    snprintf(x->guid, sizeof x->guid, "%s", as->guid);
    x->id = as->file_id;
    x->state = MESH_MISSING;
    x->most[2] = 1;
    char *path = mesh_path(x->guid, x->id, ".tiles"), *body = disk_read(path, NULL);
    if (body) {
        x->state = tilemap_take_in(x, body) ? MESH_READ : MESH_UNREADABLE;
        const int64_t written = disk_mtime(path);
        for (int i = 0; i < n->id_count && !x->stale; i++) {
            const asset *file = n->ids[i].what == 3 && n->ids[i].component == as->component ? asset_of(tilemaps.p, n->ids[i].guid) : NULL;
            x->stale = file && disk_mtime(file->path) > written;
        }
    }
    free(body);
    free(path);
    return x;
}

// ---------------------------------------------------------------------------
// Reading Tilemap and Grid
// ---------------------------------------------------------------------------

static const map_component *tilemap_component_of(const int64_t class_id)
{
    if (!tilemaps_asked) return NULL;
    return class_id == UNITY_TILEMAP ? &tilemap_component : class_id == UNITY_GRID ? &grid_component : NULL;
}

static bool tilemap_on(const node *n) { return tilemaps_asked && purr_extra_owned(n, &tilemap_component); }
static bool tilemap_entity(const node *n) { return tilemap_on(n) || (tilemaps_asked && purr_extra_owned(n, &grid_component)); }

// The export of the object's Tilemap or Grid as it is in the file being baked (physics2d_export)
static const tilemap_export *tilemap_of(const node *n, const map_component *c)
{
    for (int i = n->id_count - 1; i >= 0; i--) {
        if (n->ids[i].what == 3 && n->ids[i].component == c) return tilemap_export_of(n, &n->ids[i]);
    }
    return NULL;
}

// ---------------------------------------------------------------------------
// The colliders
// ---------------------------------------------------------------------------

typedef struct tiles_source {
    const node *n;
    const owned *o; // Its TilemapCollider2D
} tiles_source;

typedef struct tiles_sources {
    tiles_source *all;
    int count, capacity;
    bool rest; // It merges other colliders too
} tiles_sources;

// What of `at` and what's under it a composite on `body` merges
static void tiles_merged(const node *at, const node *body, tiles_sources *out)
{
    if (at != body && (physics_owned(at, PHYSICS_RIGIDBODY_2D) || physics_owned(at, PHYSICS_UNITYS_BODY))) return;
    if (!in_match(at)) return;
    for (int k = 0; k < PHYSICS2D_KINDS; k++) {
        if (physics2d_kinds[k] == PHYSICS_COMPOSITE_2D) continue;
        const owned **all;
        const int count = physics_colliders(at, physics2d_kinds[k], &all);
        for (int i = 0; i < count; i++) {
            if (!physics2d_merged(at, all[i]) || physics_number(all[i], "m_Enabled", 1) == 0) continue;
            if (physics2d_kinds[k] != PHYSICS_TILEMAP_2D || !tilemap_on(at)) {
                out->rest = true;
                continue;
            }
            grow((void **)&out->all, &out->capacity, out->count, sizeof *out->all);
            out->all[out->count++] = (tiles_source){at, all[i]};
        }
        free((void *)all);
    }
    for (int i = 0; i < at->child_count; i++) tiles_merged(at->children[i], body, out);
}

// The maps a collider `o` of `n`'s has its shapes of: a TilemapCollider2D's own, or those a CompositeCollider2D merges
static tiles_sources tiles_sources_of(const node *n, const owned *o, const physics_kind kind)
{
    tiles_sources out = {0};
    if (!tilemaps_asked) return out;
    if (kind == PHYSICS_COMPOSITE_2D) {
        tiles_merged(n, n, &out);
    } else if (kind == PHYSICS_TILEMAP_2D && tilemap_on(n)) {
        grow((void **)&out.all, &out.capacity, 0, sizeof *out.all);
        out.all[out.count++] = (tiles_source){n, o};
    }
    return out;
}

static bool tiles_collide(const node *n, const owned *o, const physics_kind kind)
{
    const tiles_sources of = tiles_sources_of(n, o, kind);
    free(of.all);
    return of.count > 0;
}

static bool tiles_outlined(const owned *o, const physics_kind kind)
{
    return kind == PHYSICS_COMPOSITE_2D && physics_number(o, "m_GeometryType", 0) == 0; // Outlines, else Polygons
}

// Where a map is on the body whose frame is `b`, for the collider `o` of `n`'s that has its shapes, with the Offset of that:
// Unity's composite counts its own, and not what a TilemapCollider2D it merges has
static physics2d_place tiles_place(const tiles_source *s, const node *n, const owned *o, const physics2d_frame *b)
{
    physics2d_place at = physics2d_place_on(s->n, b);
    const physics2d_place with = physics2d_place_on(n, b);
    double offset[3];
    read_vector(o, "m_Offset", 2, offset);
    for (int i = 0; i < 2; i++) at.d[i] += with.m[i][0] * offset[0] + with.m[i][1] * offset[1];
    return at;
}

// What a composite `o` merges besides its maps, as the editor exported that: NULL for nothing
static const mesh_export *tiles_rest_export(const node *n, const owned *o, const physics_kind kind)
{
    const tiles_sources of = tiles_sources_of(n, o, kind);
    free(of.all);
    for (int i = n->id_count - 1; i >= 0 && of.rest; i--) {
        if (n->ids[i].what == 3 && n->ids[i].component == o->component) return shapes2d_export_of(n, &n->ids[i], true);
    }
    return NULL;
}

// ...and those shapes on the body whose frame is `b`
static int tiles_rest(const node *n, const owned *o, const physics_kind kind, const physics2d_frame *b, physics2d_collider **out)
{
    *out = NULL;
    int count = 0, capacity = 0;
    const mesh_export *x = tiles_rest_export(n, o, kind);
    if (x) physics2d_exported_in(x, n, o, kind, 1, b, out, &count, &capacity);
    return count;
}

// The one shape those colliders are, on the body whose frame is `b`
static physics2d_shape tiles_shape(const node *n, const owned *o, const physics_kind kind, const physics2d_frame *b)
{
    physics2d_shape sh;
    memset(&sh, 0, sizeof sh);
    sh.form = PHYSICS2D_PIECES;
    sh.sensor = physics_number(o, "m_IsTrigger", 0) != 0;
    sh.density = physics_number(o, "m_Density", 1);
    if (tiles_outlined(o, kind)) return sh; // Edges, which weigh nothing
    const tiles_sources of = tiles_sources_of(n, o, kind);
    for (int i = 0; i < of.count; i++) {
        const tilemap_export *x = tilemap_of(of.all[i].n, &tilemap_component);
        const physics2d_place at = tiles_place(&of.all[i], n, o, b);
        if (x) moments_moved(sh.moments, x->moments, (const double[4]){at.m[0][0], at.m[1][0], at.m[0][1], at.m[1][1]}, at.d);
    }
    physics2d_collider *rest = NULL;
    const int count = tiles_rest(n, o, kind, b, &rest);
    for (int i = 0; i < count; i++) {
        if (rest[i].shape.form == PHYSICS2D_POLYGON) moments_add(sh.moments, (const double (*)[2])rest[i].shape.points, rest[i].shape.count);
    }
    free(rest);
    free(of.all);
    sh.unity_area = sh.area = sh.moments[0];
    return sh;
}

static physics2d_mass_data tiles_mass(const physics2d_shape *sh, const double density)
{
    physics2d_mass_data m = {0, {0, 0}, 0};
    if (!(density > 0) || !(sh->moments[0] > 0)) return m;
    m.mass = density * sh->moments[0];
    for (int i = 0; i < 2; i++) m.center[i] = sh->moments[1 + i] / sh->moments[0];
    m.inertia = density * (sh->moments[3] + sh->moments[5]) - m.mass * (m.center[0] * m.center[0] + m.center[1] * m.center[1]);
    return m;
}

// The points of what a composite merges besides, as the first group of its Pieces
static void tiles_rest_put(const physics2d_collider *rest, const int count, text *t)
{
    static const char *const kinds[PHYSICS2D_FORMS] = {[PHYSICS2D_POLYGON] = "Polygon", [PHYSICS2D_SEGMENT] = "Segment", [PHYSICS2D_CAPSULE] = "Capsule"};
    text points = {0}, all = {0};
    int end = 0;
    for (int i = 0; i < count; i++) {
        const physics2d_shape *sh = &rest[i].shape;
        if (!kinds[sh->form]) continue;
        const double ends[2][2] = {{sh->a[0], sh->a[1]}, {sh->b[0], sh->b[1]}};
        const double (*p)[2] = sh->form == PHYSICS2D_POLYGON ? (const double (*)[2])sh->points : ends;
        const int corners = sh->form == PHYSICS2D_POLYGON ? sh->count : 2;
        for (int k = 0; k < corners; k++) {
            if (points.n) puts_(&points, ", ");
            put_vector(&points, "float2", 2, p[k]);
        }
        end += corners;
        putf(&all, "%sBox2D.Piece { kind = Box2D.PieceKind.%s, end = %d", all.n ? ", " : "", kinds[sh->form], end);
        if (sh->radius != 0) puts_(&all, ", radius = "), number(&all, sh->radius);
        puts_(&all, " }");
    }
    if (end) putf(t, "%sgroups = [Box2D.PieceGroup { points = [%s], all = [%s] }]", t->n ? ", " : "", points.s, all.s);
    free(points.s);
    free(all.s);
}

// Whether what a map's colliders are on may go on its body as the match runs, or be sized
static bool tiles_go(const node *n, const tiles_sources *of)
{
    bool goes = physics2d_goes(n);
    for (int i = 0; i < of->count && !goes; i++) goes = physics2d_goes(of->all[i].n);
    return goes;
}

static void tiles_put_entity(const emitter *e, const node *n, text *t)
{
    char *path = n == e->root ? NULL : path_to(e, n);
    puts_(t, path ? path : "this.root");
    free(path);
}

// A collider that is a map's, or several's (`own`: on `n`'s own entity, or a part's under it), on the body whose frame is `b`:
// its Pieces, and what the package makes them of
static void tiles_put_collider(emitter *e, const node *n, const physics2d_collider *c, const physics2d_material *m, const bool weighed,
                               const double density, const physics2d_frame *b, const bool own, const int depth)
{
    const tiles_sources of = tiles_sources_of(n, c->o, c->kind);
    physics2d_collider *rest = NULL;
    const int count = tiles_rest(n, c->o, c->kind, b, &rest);
    text values = {0};
    puts_(&values, "");
    tiles_rest_put(rest, count, &values);
    if (weighed && density != 1) physics_put(&values, "density", density);
    physics_put(&values, "friction", m->friction);
    if (m->bounce != 0) physics_put(&values, "bounce", m->bounce);
    if (c->shape.sensor) physics2d_flag(&values, "sensor");
    indent(&e->out, depth);
    putf(&e->out, "Box2D.Pieces { %s };\n", values.s);
    free(values.s);

    const bool goes = tiles_go(n, &of);
    text all = {0};
    for (int i = 0; i < of.count; i++) {
        const physics2d_place at = tiles_place(&of.all[i], n, c->o, b);
        double turn[4] = {at.m[0][0], at.m[1][0], at.m[0][1], at.m[1][1]}, move[2] = {at.d[0], at.d[1]};
        physics2d_tidy(turn, 4);
        physics2d_tidy(move, 2);
        text one = {0};
        puts_(&one, "");
        if (of.all[i].n != n || !own) tiles_put(&one, "map"), tiles_put_entity(e, of.all[i].n, &one);
        if (tile_turned(turn)) tiles_put(&one, "turn"), put_vector(&one, "float4", 4, turn);
        if (move[0] != 0 || move[1] != 0) physics2d_put_vector(&one, "move", move);
        putf(&all, one.n ? "%sTiles.TileSource { %s }" : "%sTiles.TileSource { }", i ? ", " : "", one.s);
        free(one.s);
    }
    text t = {0};
    putf(&t, "all = [%s]", all.s);
    if (c->kind == PHYSICS_COMPOSITE_2D) putf(&t, ", join = Tiles.TileJoin.%s", tiles_outlined(c->o, c->kind) ? "Outline" : "Solid");
    const double radius = tiles_outlined(c->o, c->kind) ? fabs(physics_number(c->o, "m_EdgeRadius", 0)) : 0;
    if (radius > 0) physics_put(&t, "radius", radius);
    if (goes) {
        puts_(&t, ", follows = true");
    } else {
        const physics_frame f = physics_frame_of(n);
        double scale[3];
        physics_lossy(n, &f, scale);
        for (int a = 0; a < 3; a++) scale[a] = physics_clean(scale[a]);
        if (scale[0] != 1 || scale[1] != 1 || scale[2] != 1) tiles_put(&t, "scale"), put_vector(&t, "float3", 3, scale);
    }
    indent(&e->out, depth);
    putf(&e->out, "Tiles.TileColliders { %s };\n", t.s);
    if (goes) {
        // ...and what else says where they are, by which the package's Purr for Unity works those out as it goes
        text on = {0};
        puts_(&on, "");
        double offset[3];
        read_vector(c->o, "m_Offset", 2, offset);
        if (offset[0] != 0 || offset[1] != 0) physics2d_put_vector(&on, "offset", offset);
        const physics2d_place at = physics2d_place_on(n, b);
        const double size = at.m[0][0] * at.m[1][1] - at.m[0][1] * at.m[1][0];
        text points = {0};
        for (int i = 0; i < count && fabs(size) > 1e-12; i++) {
            const physics2d_shape *sh = &rest[i].shape;
            const double ends[2][2] = {{sh->a[0], sh->a[1]}, {sh->b[0], sh->b[1]}};
            const double (*p)[2] = sh->form == PHYSICS2D_POLYGON ? (const double (*)[2])sh->points : ends;
            for (int k = 0; k < (sh->form == PHYSICS2D_POLYGON ? sh->count : 2); k++) {
                const double x = p[k][0] - at.d[0], y = p[k][1] - at.d[1];
                double back[2] = {(at.m[1][1] * x - at.m[0][1] * y) / size, (at.m[0][0] * y - at.m[1][0] * x) / size};
                physics2d_tidy(back, 2);
                if (points.n) puts_(&points, ", ");
                put_vector(&points, "float2", 2, back);
            }
        }
        if (points.n) tiles_put(&on, "rest"), putf(&on, "[%s]", points.s);
        free(points.s);
        e->p->parts_moved_2d = true;
        part_at_put(e, "Box2D.TilesAt", &on, depth);
        physics2d_offset_at(e, n, c->o, depth);
    }
    free(t.s), free(all.s), free(rest), free(of.all);
}

// ---------------------------------------------------------------------------
// Writing
// ---------------------------------------------------------------------------

static void tilemap_write(emitter *e, const node *n, const int depth)
{
    if (tilemap_on(n) && !has_component(n, TILEMAP_NEED)) {
        const tilemap_export *x = tilemap_of(n, &tilemap_component);
        text t = {0};
        puts_(&t, "");
        if (x && x->layout) tiles_put(&t, "layout"), putf(&t, "Tiles.Layout.%s", x->layout);
        if (x && x->cells) tiles_put(&t, "baked"), putf(&t, "Tiles.Cells.%s", x->cells);
        if (x && (x->least[0] || x->least[1] || x->least[2])) putf(&t, ", least = int3(%d, %d, %d)", x->least[0], x->least[1], x->least[2]);
        if (x && (x->most[0] || x->most[1] || x->most[2] != 1)) putf(&t, ", most = int3(%d, %d, %d)", x->most[0], x->most[1], x->most[2]);
        part_at_put(e, TILEMAP_NEED, &t, depth);
    }
    if (tilemap_entity(n) && purr_extra_owned(n, &grid_component) && !has_component(n, TILE_GRID_NEED)) {
        const tilemap_export *x = tilemap_of(n, &grid_component);
        text t = {0};
        puts_(&t, "");
        if (x && x->layout) putf(&t, "layout = Tiles.Layout.%s", x->layout);
        part_at_put(e, TILE_GRID_NEED, &t, depth);
    }
}

// What the match has of a map isn't the map, and what to do: said in each file that has it, as each has an export of its own
static void tilemap_unsaid(const emitter *e, const node *n, const char *what, const int state, const bool stale)
{
    const char *why = state == MESH_MISSING ? "the editor hasn't exported" : "purr can't read as the editor exported it";
    if (state != MESH_READ && meshes.required) {
        char *object = object_said(e, n);
        say_error_at(e->file->local, 0, 0,
                     "%s has %s that %s. Build the game in the editor, then build the player again (on a build server, first run the "
                     "editor with -executeMethod PurrNet.Cheetah.Editor.PurrBuild.Batch)", object, what, why);
        free(object);
        tilemaps.p->failed = true;
    } else if (state != MESH_READ) {
        char *object = object_said(e, n);
        say_warning_at(e->file->local, 0, 0, "%s has %s that %s%s, so the match has it without tiles in this build. The editor will export it "
                       "and rebuild. If you use purr alone, build in the editor first", object, what, why, state == MESH_MISSING ? " yet" : "");
        free(object);
    } else if (stale) {
        char *object = object_said(e, n);
        say_warning_at(e->file->local, 0, 0, "%s has %s that was exported before its scene or prefab last changed, so the match has the old one. "
                       "Build in the editor to update it", object, what);
        free(object);
    }
}

static void tilemaps_said(const emitter *e, const node *n)
{
    if (!tilemaps_asked || !in_match(n)) return;
    const tilemap_export *map = tilemap_on(n) ? tilemap_of(n, &tilemap_component) : NULL;
    if (map) tilemap_unsaid(e, n, "a Tilemap", map->state, map->stale);
    const tilemap_export *grid = !map && purr_extra_owned(n, &grid_component) ? tilemap_of(n, &grid_component) : NULL;
    if (grid) tilemap_unsaid(e, n, "a Grid", grid->state, grid->stale);
    const owned *o = map ? physics_owned(n, PHYSICS_TILEMAP_2D) : NULL;
    if (o && !physics_unity_only(n) && physics2d_merged(n, o) && physics_number(o, "m_CompositeOperation", 1) > 1 && physics_said_here(e, o)) {
        static const char *const named[] = {"Intersect", "Difference", "Flip"};
        const int operation = (int)physics_number(o, "m_CompositeOperation", 1) - 2;
        char what[128];
        snprintf(what, sizeof what, "a TilemapCollider2D whose Composite Operation is %s", operation < 3 ? named[operation] : "one purr doesn't know");
        physics_warn(e, n, what, "but the match merges a Tilemap's tiles as Merge does. Set it to Merge");
    }
    for (int i = 0; i < n->child_count; i++) tilemaps_said(e, n->children[i]);
}

// A field that names a tile asset, as its value (put_row): the tile's row
static bool tile_put(emitter *e, const node *n, const owned *o, const map_shape *s, const char *path, const reference *r, text *t)
{
    const tile_export *x = r->guid[0] ? tile_export_of(r->guid, r->file_id) : NULL;
    bool is = !s->cs || strcmp(s->cs, "UnityEngine.Tilemaps.TileBase") == 0;
    for (int i = 0; x && i < x->class_count && !is; i++) is = strcmp(x->classes[i], s->cs) == 0;
    if (x && (is || x->state != MESH_READ)) {
        putf(t, "Tiles.Tile.%s", x->row);
        return true;
    }
    char *object = object_said(e, n);
    text field = {0};
    field_said(e, o, path, &field);
    if (!x)
        say_error_at(e->file->local, 0, 0, "%s's %s is set to a tile that isn't saved in the project, but it needs an asset. Save the tile as "
                     "an asset (AssetDatabase.CreateAsset) and set the field to that", object, field.s);
    else
        say_error_at(e->file->local, 0, 0, "%s's %s is set to %s, which is a %s. Set it to a %s asset", object, field.s, x->name,
                     x->class_count ? x->classes[0] : "tile of no class", s->cs);
    e->p->failed = true;
    free(field.s);
    free(object);
    puts_(t, "default");
    return true;
}

// ---------------------------------------------------------------------------
// The end of a bake
// ---------------------------------------------------------------------------

static int tile_compare(const void *a, const void *b)
{
    const tile_export *x = *(tile_export *const *)a, *y = *(tile_export *const *)b;
    const int by_file = strcmp(x->guid, y->guid);
    return by_file ? by_file : (x->id > y->id) - (x->id < y->id);
}

static int tiles_row_compare(const void *a, const void *b)
{
    const struct tiles_row *x = a, *y = b;
    return strcmp(x->name, y->name);
}

// The tiles the match has, whose rows are in the order of their files and IDs, and what they and its maps are made of: NULL for
// none. And each the bake met, for the editor to export (`wanted`, the meshes' list), and in the map of assets (`map`) the tiles
// as a data type's rows, `first` of its types or not, and after them what each of the Cells' rows has in it
static char *tilemaps_take(char **wanted, text *map, const bool first)
{
    if (!tilemaps_asked) return NULL;
    text t = {0};
    puts_(&t, *wanted ? *wanted : "");
    for (int i = 0; i < tilemaps.map_count; i++) putf(&t, "%s %lld tiles\n", tilemaps.maps[i]->guid, (long long)tilemaps.maps[i]->id);
    if (tilemaps.tile_count) qsort(tilemaps.tiles, (size_t)tilemaps.tile_count, sizeof *tilemaps.tiles, tile_compare);
    puts_(map, first ? "\n    {\"type\": " : ",\n    {\"type\": ");
    puts_(map, "\"Tiles.Tile\", \"class\": \"UnityEngine.Tilemaps.TileBase\", \"rows\": [");
    text out = {0};
    puts_(&out, "// The project's tiles that the match has, and what its Tilemaps are made of, as the editor exported them\n");
    for (int i = 0; i < tilemaps.tile_count; i++) {
        const tile_export *x = tilemaps.tiles[i];
        putf(&t, "%s %lld tile\n", x->guid, (long long)x->id);
        puts_(map, i ? ", {\"guid\": " : "{\"guid\": ");
        put_json(map, x->guid);
        putf(map, ", \"file\": %lld, \"name\": ", (long long)x->id);
        put_json(map, x->row);
        puts_(map, "}");
        text of = {0};
        puts_(&of, "name = ");
        put_string(&of, x->name);
        for (int k = 0; k < x->class_count; k++) {
            if (!k) tiles_put(&of, "classes");
            puts_(&of, k ? ", " : "[");
            put_string(&of, x->classes[k]);
        }
        if (x->class_count) puts_(&of, "]");
        tiles_put_look(&of, &x->looks[0]);
        for (int k = 1; k < x->look_count; k++) {
            text look = {0};
            puts_(&look, "");
            tiles_put_look(&look, &x->looks[k]);
            if (k == 1) tiles_put(&of, "looks");
            putf(&of, "%sTiles.Look { %s }", k > 1 ? ", " : "[", look.s);
            free(look.s);
        }
        if (x->look_count > 1) puts_(&of, "]");
        for (int k = 0; k < x->around_count; k++) {
            if (!k) tiles_put(&of, "around");
            putf(&of, k ? ", %d" : "[%d", x->around[k]);
        }
        if (x->around_count) puts_(&of, "]");
        if (x->color[0] != 1 || x->color[1] != 1 || x->color[2] != 1 || x->color[3] != 1) tiles_put_color(&of, x->color);
        if (x->flags) tiles_put(&of, "flags"), putf(&of, "%d", x->flags);
        if (x->drawn) tiles_put(&of, "drawn"), puts_(&of, "true");
        putf(&out, "data Tiles.Tile %s { %s }\n", x->row, of.s);
        free(of.s);
        if (x->state == MESH_READ && !x->stale) continue;
        const asset *file = asset_of_kind(tilemaps.p, x->guid, META_DATA);
        const char *local = file ? file->local : UNITY_TILES_PATH;
        if (x->state == MESH_READ) {
            say_warning_at(local, 0, 0, "this tile changed since the editor exported it, so the match has the old one. Build in the editor to update it");
        } else if (meshes.required) {
            say_error_at(local, 0, 0, "the match has this tile, which %s. Build the game in the editor, then build the player again (on a build "
                         "server, first run the editor with -executeMethod PurrNet.Cheetah.Editor.PurrBuild.Batch)",
                         x->state == MESH_MISSING ? "the editor hasn't exported" : "purr can't read as the editor exported it");
            tilemaps.p->failed = true;
        } else {
            say_warning_at(local, 0, 0, "the match has this tile, which %s, so it collides with nothing in this build. The editor will export it and "
                           "rebuild. If you use purr alone, build in the editor first",
                           x->state == MESH_MISSING ? "the editor hasn't exported yet" : "purr can't read as the editor exported it");
        }
    }
    puts_(map, "]}\n], \"tilemaps\": [");
    free(*wanted);
    *wanted = t.s;
    int cells = 0;
    if (tilemaps.row_count) qsort(tilemaps.rows, (size_t)tilemaps.row_count, sizeof *tilemaps.rows, tiles_row_compare);
    for (int i = 0; i < tilemaps.row_count; i++) {
        const struct tiles_row *r = &tilemaps.rows[i];
        putf(&out, "data Tiles.%s %s { %s }\n", r->type, r->name, r->values);
        if (!r->said) continue;
        putf(map, "%s\n    {\"kinds\": [%s]}", cells++ ? "," : "", r->said);
    }
    if (tilemaps.tile_count || tilemaps.row_count) return out.s;
    free(out.s);
    return NULL;
}
