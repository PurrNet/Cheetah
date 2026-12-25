// A closed hierarchy of the game's own data as one tagged value, for a game written in C#
// (compiler/csharp/tests/identity-orders, whose lowered Purr this is). An interface, an abstract class under it, the
// classes under that and one class that implements the interface alone are one struct, `IOrder`: a `kind` (0 for
// null, then each class that can be made, in the files' order: Haul 1, Rush 2, Mend 3, Wait 4) and every class's
// fields side by side, the ones of another class zero. A call through the interface runs the body of the value's
// class. Every number below is worked out by hand from the C#, with an object's meaning.
//
// The scene: two workers (stamina 100 and 50) and a board whose `way` is 1. In its second tick the board fills its
// list with a Haul of 3 in 2 trips, a Mend of 4, a Rush of 2 and a Wait of 5 ticks; each tick it has each order
// carried by the first worker with the second as the helper, adds their costs and counts the Hauls (a Rush is one)
// and the Waits, then ages each order. Its `current` is null until the third tick makes it a Mend of 6, which the
// second worker carries until the fifth tick makes it null again.

#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// The scene is made in the first tick, and everything in it has run once by the end of it
static void start(purr_world *w)
{
    purr_world_init(w, 1.0f / 30.0f);
    purr_world_tick(w);
}

static void ticks(purr_world *w, const int count)
{
    for (int i = 0; i < count; i++) purr_world_tick(w);
}

static purr_entity the_board(const purr_world *w)
{
    purr_entity found = {0};
    uint32_t count = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Board(w, e)) continue;
        found = e;
        count++;
    }
    PURR_CHECK(count == 1);
    return found;
}

// A list read from its world's own heap: two worlds are read here side by side
static const IOrder *order_at(const purr_world *w, const purr_list list, const int32_t i)
{
    return purr_list_read(&w->heap, list, i, sizeof(IOrder));
}

static int32_t orders_in(const purr_world *w, const purr_list list)
{
    return purr_list_read_count(&w->heap, list);
}

// One value: its kind and every field, the other classes' zero
static bool order_is(const IOrder *order, const int32_t kind, const int32_t weight, const int32_t trips, const int32_t bonus,
    const int32_t waited)
{
    return order && order->kind == kind && order->weight == weight && order->trips == trips && order->bonus == bonus
        && order->ticks == waited;
}

static bool worker_is(const purr_world *w, const purr_entity e, const int32_t stamina, const int32_t healed)
{
    const Worker worker = purr_get_Worker(w, e);
    return worker.stamina == stamina && worker.healed == healed;
}

// Each class runs its own body, the class above's where it has none, and `base.` the one above; `is` asks the kind;
// a null value runs nothing
PURR_TEST(identity_orders_run_each_class_runs_its_own)
{
    start(&world);
    const purr_entity board = the_board(&world);
    Board b = purr_get_Board(&world, board);
    // The first tick: no orders yet, and `current` null
    PURR_CHECK(b.ticks == 1 && b.nulls == 1 && b.total == 0 && orders_in(&world, b.orders) == 0);
    PURR_CHECK(order_is(&b.current, 0, 0, 0, 0, 0));
    PURR_CHECK(worker_is(&world, b.first, 100, 0) && worker_is(&world, b.second, 50, 0));
    ticks(&world, 1);
    b = purr_get_Board(&world, board);
    // The second: the Haul tires the first worker by 3 twice, the Mend heals it by 4, the Rush runs Haul's body
    // (one trip of 2) and tires the helper by its bonus of 2, the Wait has 5 ticks left. Costs 3 * 2 + 4 + 2 * 1 + 0.
    // Then each ages: the Rush's bonus is 3, the Wait has 4 left, the Haul and the Mend run Order's empty body
    PURR_CHECK(b.ticks == 2 && b.way == 0 && b.total == 12 && b.hauls == 2 && b.waits == 1 && b.nulls == 2 && b.heavy == 0);
    PURR_CHECK(orders_in(&world, b.orders) == 4);
    PURR_CHECK(order_is(order_at(&world, b.orders, 0), 1, 3, 2, 0, 0));
    PURR_CHECK(order_is(order_at(&world, b.orders, 1), 3, 4, 0, 0, 0));
    PURR_CHECK(order_is(order_at(&world, b.orders, 2), 2, 2, 1, 3, 0));
    PURR_CHECK(order_is(order_at(&world, b.orders, 3), 4, 0, 0, 0, 4));
    PURR_CHECK(worker_is(&world, b.first, 92, 4) && worker_is(&world, b.second, 48, 0));
    ticks(&world, 1);
    b = purr_get_Board(&world, board);
    // The third: the same, the helper tired by 3; `current` is still null, and then a Mend of 6
    PURR_CHECK(b.total == 12 && b.hauls == 4 && b.waits == 2 && b.nulls == 3 && b.heavy == 0);
    PURR_CHECK(order_is(&b.current, 3, 6, 0, 0, 0));
    PURR_CHECK(order_is(order_at(&world, b.orders, 2), 2, 2, 1, 4, 0) && order_is(order_at(&world, b.orders, 3), 4, 0, 0, 0, 3));
    PURR_CHECK(worker_is(&world, b.first, 84, 8) && worker_is(&world, b.second, 45, 0));
    ticks(&world, 1);
    b = purr_get_Board(&world, board);
    // The fourth: `current` heals the second worker by 6, and is heavy (Order's property, 6 > 5)
    PURR_CHECK(b.hauls == 6 && b.waits == 3 && b.nulls == 3 && b.heavy == 1);
    PURR_CHECK(worker_is(&world, b.first, 76, 12) && worker_is(&world, b.second, 41, 6));
    ticks(&world, 1);
    b = purr_get_Board(&world, board);
    // The fifth: once more, and then `current` is null: kind 0, every field zero
    PURR_CHECK(b.hauls == 8 && b.waits == 4 && b.nulls == 3 && b.heavy == 2);
    PURR_CHECK(order_is(&b.current, 0, 0, 0, 0, 0));
    PURR_CHECK(worker_is(&world, b.first, 68, 16) && worker_is(&world, b.second, 36, 12));
    ticks(&world, 1);
    b = purr_get_Board(&world, board);
    // The sixth: null again, which runs nothing; the Wait has none left after it
    PURR_CHECK(b.hauls == 10 && b.waits == 5 && b.nulls == 4 && b.heavy == 2);
    PURR_CHECK(order_is(order_at(&world, b.orders, 2), 2, 2, 1, 7, 0) && order_is(order_at(&world, b.orders, 3), 4, 0, 0, 0, 0));
    PURR_CHECK(worker_is(&world, b.first, 60, 20) && worker_is(&world, b.second, 30, 12));
    ticks(&world, 1);
    b = purr_get_Board(&world, board);
    // The seventh: the Wait with none left heals the helper by 1
    PURR_CHECK(b.total == 12 && b.hauls == 12 && b.waits == 6 && b.nulls == 5);
    PURR_CHECK(order_is(order_at(&world, b.orders, 2), 2, 2, 1, 8, 0) && order_is(order_at(&world, b.orders, 3), 4, 0, 0, 0, 0));
    PURR_CHECK(worker_is(&world, b.first, 52, 24) && worker_is(&world, b.second, 23, 13));
    purr_world_free(&world);
}

// The bytes are one way for one value: a list filled straight, and one whose places first held values of other
// classes (a Rush of 9, a Wait of 7, Hauls of 5 and 1) before the same four, are the same world
PURR_TEST(identity_orders_run_a_value_is_one_way)
{
    static purr_world other;
    start(&world);
    start(&other);
    const purr_entity board = the_board(&other);
    Board b = purr_get_Board(&other, board);
    b.way = 2;
    PURR_REQUIRE(purr_set_Board(&other, board, b));
    PURR_CHECK(purr_world_hash(&other) != purr_world_hash(&world));
    ticks(&world, 1);
    ticks(&other, 1);
    const Board one = purr_get_Board(&world, the_board(&world)), two = purr_get_Board(&other, board);
    PURR_REQUIRE(orders_in(&world, one.orders) == 4 && orders_in(&other, two.orders) == 4);
    for (int32_t i = 0; i < 4; i++) {
        const IOrder *x = order_at(&world, one.orders, i), *y = order_at(&other, two.orders, i);
        PURR_CHECK(x && y && memcmp(x, y, sizeof(IOrder)) == 0);
    }
    PURR_CHECK(purr_world_hash(&other) == purr_world_hash(&world));
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    PURR_REQUIRE(size != 0 && size == purr_world_pack(&other, NULL, 0));
    uint8_t *a = malloc(size), *c = malloc(size);
    PURR_REQUIRE(a && c);
    purr_world_pack(&world, a, size);
    purr_world_pack(&other, c, size);
    PURR_CHECK(memcmp(a, c, size) == 0);
    free(a);
    free(c);
    ticks(&world, 5);
    ticks(&other, 5);
    PURR_CHECK(purr_world_hash(&other) == purr_world_hash(&world));
    purr_world_free(&other);
    purr_world_free(&world);
}

// A kind no class has, as a restored or a packed value could bring: a call runs no body and a value's call gives 0,
// `is` is false for every class, and it is no null. Nothing else changes, and nothing is read or written past the
// value (the sanitizers' build holds that)
PURR_TEST(identity_orders_run_a_kind_no_class_has_does_nothing)
{
    static purr_world restored;
    start(&world);
    ticks(&world, 1);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes);
    purr_world_pack(&world, bytes, size);
    memset(&restored, 0, sizeof restored);
    PURR_REQUIRE(purr_world_unpack(&restored, bytes, size));
    free(bytes);
    purr_world_free(&world);
    const purr_entity board = the_board(&restored);
    Board b = purr_get_Board(&restored, board);
    static const int32_t wrong[] = {99, -1, INT32_MAX, INT32_MIN};
    purr_text_use(&restored.heap, NULL); // The heap a list's element is written in is the one in use
    for (int32_t i = 0; i < 4; i++) {
        IOrder *order = purr_list_at_mut(b.orders, i, sizeof(IOrder));
        PURR_REQUIRE(order);
        order->kind = wrong[i];
    }
    b.current.kind = 5;
    PURR_REQUIRE(purr_set_Board(&restored, board, b));
    // (the third and the fourth tick: the fifth makes `current` null, as it should)
    for (int tick = 0; tick < 2; tick++) {
        ticks(&restored, 1);
        b = purr_get_Board(&restored, board);
        PURR_CHECK(b.total == 0 && b.hauls == 2 && b.waits == 1 && b.nulls == 2 && b.heavy == 0);
        PURR_CHECK(order_is(order_at(&restored, b.orders, 0), 99, 3, 2, 0, 0));
        PURR_CHECK(order_is(order_at(&restored, b.orders, 1), -1, 4, 0, 0, 0));
        PURR_CHECK(order_is(order_at(&restored, b.orders, 2), INT32_MAX, 2, 1, 3, 0));
        PURR_CHECK(order_is(order_at(&restored, b.orders, 3), INT32_MIN, 0, 0, 0, 4));
        PURR_CHECK(order_is(&b.current, 5, 0, 0, 0, 0));
        PURR_CHECK(worker_is(&restored, b.first, 92, 4) && worker_is(&restored, b.second, 48, 0));
    }
    purr_world_free(&restored);
}
