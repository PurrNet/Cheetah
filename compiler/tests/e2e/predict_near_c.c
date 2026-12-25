// The C side of predict_near.purr: a system written in C, handed the runs of
// rows its predicted ticks run (the far ones left out between them).

#include <stddef.h>
#include <stdint.h>

#include "purr/math.h"
#include "purr/rows.h"

// Body, field for field
typedef struct body {
    purr_float2 position;
    int32_t ran;
    int32_t aged;
} body;

void Age(purr_rows *rows)
{
    int32_t *aged = purr_rows_ints_mut(rows, 0, offsetof(body, aged));
    for (uint32_t i = 0; i < purr_rows_count(rows); i++) aged[i] += 1;
}
