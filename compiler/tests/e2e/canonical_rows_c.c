#include <stddef.h>
#include "game.h"
#include "purr/rows.h"
static purr_entity previous;
static int unordered;
void canonical_c_reset(void) { previous = (purr_entity){0}; unordered = 0; }
int canonical_c_unordered(void) { return unordered; }
void canonical_c_step(purr_rows *rows)
{
    const purr_entity *keys = purr_rows_entities(rows);
    int32_t *writes = purr_rows_ints_mut(rows, 0, offsetof(Cell, cWrites));
    for (uint32_t i = 0; i < purr_rows_count(rows); i++) {
        if (!purr_entity_is_null(previous) && purr_entity_compare(previous, keys[i]) >= 0) unordered++;
        previous = keys[i];
        writes[i]++;
    }
}
