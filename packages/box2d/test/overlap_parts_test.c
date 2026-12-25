// What OverlapParts gives (overlap_parts.purr; Unity's Physics2D.OverlapCircleAll and the others, which give the
// colliders met): a part's shape is the part's entity, a body's own shape the body's, each once; Overlap gives the
// body's entity for both.

#include <stdbool.h>
#include <stdint.h>
#include "overlapping_parts.h"
#include "purr_test.h"

static bool only(const purr_list list, const purr_entity e)
{
    return purr_list_count(list) == 1 && purr_entity_equal(*(const purr_entity *)purr_list_at(list, 0, sizeof e), e);
}

static bool has(const purr_list list, const purr_entity e)
{
    for (int32_t i = 0; i < purr_list_count(list); i++)
        if (purr_entity_equal(*(const purr_entity *)purr_list_at(list, i, sizeof e), e)) return true;
    return false;
}

PURR_TEST(box2d_overlap_parts_gives_the_part)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    while (w.Asked.tick < 3) purr_world_tick(&w);
    const purr_entity body = w.Asked.body, piece = w.Asked.piece;
    PURR_CHECK(only(w.Asked.bodiesAtPiece, body));
    PURR_CHECK(only(w.Asked.partsAtPiece, piece));
    PURR_CHECK(only(w.Asked.partsAtBody, body));
    PURR_CHECK(purr_list_count(w.Asked.partsAround) == 2 && has(w.Asked.partsAround, body) && has(w.Asked.partsAround, piece));
    PURR_CHECK(only(w.Asked.pointAtPiece, piece));
    purr_world_free(&w);
}
