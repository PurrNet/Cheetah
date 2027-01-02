#include "game.h"
#include "purr_test.h"

// What a package's method does where another package replaces it is the same on an object the match has in two places as on
// one it has in one: what replaces it, whoever calls it
PURR_TEST(an_override_runs_on_an_object_too)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
    const Board *const b = &w.Board;
    PURR_CHECK(b->worth == 15);
    PURR_CHECK(b->read == 215);
    PURR_CHECK(b->kept == 22);
    PURR_CHECK(b->twice == 245);
    PURR_CHECK(b->otherWorth == 38);
    PURR_CHECK(b->weighed == 478000);
    PURR_CHECK(b->seen == 2);
    PURR_CHECK(b->aloneRead == 211);
    PURR_CHECK(b->size == 6);
    PURR_CHECK(w.Base_Own.read == 211); // The package's own code runs it
    purr_world_free(&w);
}
