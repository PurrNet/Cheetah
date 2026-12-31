#include <stdio.h>

#include "game.h"
#include "purr_test.h"

// Whatever two or more values meet in gives the object of the arm that's taken (objects_arms.mjs)
#define KIND(name) \
    do { \
        const name##Table *const t = &w.name##Table; \
        if (t->wrong) printf("    " #name ": %d of %d wrong, first %sCase%d(t, %d): %d, not %d\n", t->wrong, t->right + t->wrong, #name, t->first, t->arm, t->got, t->expected); \
        PURR_CHECK(t->wrong == 0 && t->right > 300); \
    } while (0)

PURR_TEST(each_arm_gives_its_own_object)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
    KIND(Cards);
    KIND(Numbers);
    KIND(Places);
    KIND(Rows);
    KIND(Card);
    KIND(Box);
    purr_world_free(&w);
}
