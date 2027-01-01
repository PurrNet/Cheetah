// What a function's root form makes is what the function as it's written makes (position_makes.purr): each of its
// lines has a place of its own, whatever the lines before it did.

#include "game.h"
#include "purr_test.h"

static purr_world plain, extra;

static bool same(const purr_entity a, const purr_entity b)
{
    return a.birth == b.birth && a.lineage == b.lineage;
}

PURR_TEST(position_makes_the_same_shell)
{
    purr_world_init(&plain, 1.0f);
    purr_world_init(&extra, 1.0f);
    extra.Seen.extra = true;
    purr_world_tick(&plain);
    purr_world_tick(&extra);
    PURR_CHECK(purr_has_Shell(&plain, plain.Seen.turrets) && purr_get_Shell(&plain, plain.Seen.turrets).by == 3);
    PURR_CHECK(purr_has_Shell(&plain, plain.Seen.buoys) && purr_get_Shell(&plain, plain.Seen.buoys).by == 3);
    PURR_CHECK(purr_has_Shell(&extra, extra.Seen.turrets) && purr_get_Shell(&extra, extra.Seen.turrets).by == 3);
    PURR_CHECK(purr_has_Shell(&extra, extra.Seen.buoys) && purr_get_Shell(&extra, extra.Seen.buoys).by == 3);
    PURR_CHECK(!same(plain.Seen.turrets, plain.Seen.buoys));
    PURR_CHECK(same(plain.Seen.turrets, extra.Seen.turrets)); // As it's written
    PURR_CHECK(same(plain.Seen.buoys, extra.Seen.buoys));     // Its root form
    purr_world_free(&plain);
    purr_world_free(&extra);
}
