// A chain of 400 'else if' branches, each as deep in code as the ones before it: it's built, by the compiler and by clang

#include "game.h"
#include "purr_test.h"

PURR_TEST(deep_code_takes_its_branch)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    PURR_CHECK(world.Took.first == 7 && world.Took.last == 399 && world.Took.none == -1);
    PURR_CHECK(world.Took.sum == 300);
    purr_world_free(&world);
}
