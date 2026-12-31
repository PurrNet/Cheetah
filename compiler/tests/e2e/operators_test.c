#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(operators_do_arithmetic)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Wallet.total.cents == 750);
    PURR_CHECK(world.Wallet.negated.cents == -250);
    PURR_CHECK(world.Wallet.stretched == 6.0f);
}

PURR_TEST(operators_in_constants_and_defaults)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Wallet.twice.cents == 500);
    PURR_CHECK(world.Wallet.other.cents == 21);
    PURR_CHECK(world.Wallet.fee.cents == 13);
}

PURR_TEST(operators_compare)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Wallet.equal);
    PURR_CHECK(world.Wallet.unequal);
    PURR_CHECK(world.Wallet.ordered);
    PURR_CHECK(world.Wallet.calls == 5);
    PURR_CHECK(!world.Wallet.eager);
    PURR_CHECK(world.Wallet.shared == 107 * 100 + 1 * 10 + 9);
}
