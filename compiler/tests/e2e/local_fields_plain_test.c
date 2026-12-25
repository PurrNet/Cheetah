#include "local_fields_same.h"

static purr_world world;
static purr_world base;

// The game without local fields: the same world as with them
PURR_TEST(local_fields_plain_match_is_the_same)
{
    same_match_check(&world, &base, NULL);
    purr_world_free(&world);
    purr_world_free(&base);
}
