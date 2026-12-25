// grid.Decode(bytes): a PNG into a Grid2<Color> field of a world, with the
// engine's own reader (purr/png.h), so it's the same pixels on every machine.
// Apart from the reader, which purrc compiles too to pack a game's assets and
// needs nothing of the worlds.

#include "purr/png.h"
#include "purr/internal/count_text.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>


typedef struct grid_rows {
    purr_grid grid; // The new grid, in the world's heap, until it's done
    const purr_grid_shape *shape;
    uint32_t where;
    char why[PURR_PNG_WHY]; // Which limit refused it, if one did
} grid_rows;

static bool grid_began(void *user, const uint32_t width, const uint32_t height)
{
    grid_rows *g = user;
    if ((uint64_t)width * height > PURR_GRID_DECODE_MAX_PIXELS) { // Before any cell is made
        char all[32], most[32];
        snprintf(g->why, sizeof g->why, "it's %u by %u pixels, %s in all, over the limit of %s (PURR_GRID_DECODE_MAX_PIXELS)",
                 width, height, purr_count_text((uint64_t)width * height, all), purr_count_text(PURR_GRID_DECODE_MAX_PIXELS, most));
        return false;
    }
    g->grid = purr_grid_new(2, (int32_t)width, (int32_t)height, 0);
    purr_grid_own(&g->grid, g->shape, g->where);
    return g->grid.at != 0;
}

static inline bool color_is_zero(const purr_color *c)
{
    uint32_t bits[4];
    memcpy(bits, c, sizeof bits);
    return !(bits[0] | bits[1] | bits[2] | bits[3]);
}

static bool grid_row(void *user, const purr_png_row *row)
{
    grid_rows *g = user;
    const int32_t y = (int32_t)row->y;
    if (row->dx != 1) { // An interlaced pass: its pixels are apart
        for (uint32_t i = 0; i < row->count; i++) {
            const purr_color *c = &row->pixels[i];
            if (color_is_zero(c)) continue;
            void *cell = purr_grid_poke(&g->grid, (int32_t)(row->x0 + i * row->dx), y, 0, g->shape, true, g->where);
            if (!cell) return false;
            memcpy(cell, c, sizeof *c);
        }
        return true;
    }
    // A whole row: the cells of one chunk are side by side, so each chunk's
    // span goes in one copy, and a span of zeros makes no chunk
    const uint32_t across = 1u << g->shape->shift[0];
    for (uint32_t x = 0; x < row->count;) {
        uint32_t n = across - x % across;
        if (n > row->count - x) n = row->count - x;
        bool any = false;
        for (uint32_t i = 0; i < n && !any; i++) any = !color_is_zero(&row->pixels[x + i]);
        if (any) {
            void *cell = purr_grid_poke(&g->grid, (int32_t)x, y, 0, g->shape, true, g->where);
            if (!cell) return false;
            memcpy(cell, row->pixels + x, (size_t)n * sizeof(purr_color));
        }
        x += n;
    }
    return true;
}

purr_io_error purr_grid_decode(purr_grid *g, const purr_grid_shape *s, const uint32_t where, const purr_list bytes)
{
    if (s->dims != 2 || s->cell != sizeof(purr_color) || !purr_heap_of(where)) return PURR_IO_INVALID_DATA;
    const int32_t count = purr_list_count(bytes);
    bool copied = false;
    const uint8_t *data = count ? purr_list_flatten(bytes, 1, false, &copied) : NULL;
    grid_rows rows = {.shape = s, .where = where};
    char limit[PURR_PNG_WHY];
    const bool ok = purr_png_decode_rows(data, (size_t)(count > 0 ? count : 0), grid_began, grid_row, &rows, limit);
    if (count) purr_list_unflatten(bytes, (void *)data, 1, false, copied);
    if (!ok) {
        // A limit says why on this machine's log, so a refused picture is known for what it is
        const char *why = rows.why[0] ? rows.why : limit;
        if (why[0]) fprintf(stderr, "purr: grid.Decode can't read a PNG: %s\n", why);
        purr_grid_release(&rows.grid, s, where);
        return PURR_IO_INVALID_DATA;
    }
    purr_grid_release(g, s, where);
    *g = rows.grid;
    return PURR_IO_NONE;
}
