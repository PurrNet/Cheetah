// Where step 3a's forms meet a read kept for a run of statements and a Transform's place in the world, as the C#
// front end lowers them (compiler/csharp/tests/identity-joins, whose expected Purr this game is), run: what is read
// through a reference after a property's `set`, after `??=` and after a rotation's angles are set is what C# reads
// there, a read behind `?.` gives what C# gives with the entity there and with none, a Transform's angles are the
// same in each spelling and for the entity's own and another's, and a Transform kept through `?.` and `??` is the
// entity it is of. A tick is a sixtieth of a second.
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// Handles are given as spawns are recorded: the Main scene, then what its Setup spawns: the low mark (worth 10, rank
// 1), the high one (worth 20, rank 2), an idle picker that names nothing, the picker that names both marks and the
// idle picker as its `next`; the north compass, and the compass that sees it.
static purr_entity LOW, HIGH, IDLE, PICKER, NORTH, COMPASS;

static void start(void)
{
    purr_world_init(&world, 1.0f / 60.0f);
    LOW = purr_entity_in_slot(&world.entities, 1);
    HIGH = purr_entity_in_slot(&world.entities, 2);
    IDLE = purr_entity_in_slot(&world.entities, 3);
    PICKER = purr_entity_in_slot(&world.entities, 4);
    NORTH = purr_entity_in_slot(&world.entities, 5);
    COMPASS = purr_entity_in_slot(&world.entities, 6);
}

static float number(uint32_t bits)
{
    float value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

// Two angles in degrees, apart the short way round
static float apart(float a, float b)
{
    float d = fmodf(fabsf(a - b), 360.0f);
    return d > 180.0f ? 360.0f - d : d;
}

static bool same(purr_float3 a, purr_float3 b)
{
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

// `first = marked[cursor].worth; Index = cursor + 1; second = marked[cursor].worth;`: the property's `set` moves the
// cursor, and the second read is of the mark the cursor names then. (`Sure`, after it, adds the low mark's worth to
// the first and its rank to the second.)
PURR_TEST(identity_joins_a_read_after_a_propertys_set_is_another_read)
{
    start();
    PURR_REQUIRE(purr_has_Mark(&world, LOW) && purr_has_Mark(&world, HIGH) && purr_has_Picker(&world, PICKER));
    purr_world_tick(&world);
    purr_world_tick(&world);
    const Picker p = purr_get_Picker(&world, PICKER);
    // (`Picks` does nothing until `Start` has listed the two marks, which leaves the first at 10 and the second at 1)
    PURR_CHECK(p.first == 10 + 10 && p.second == 20 + 1);
    purr_world_free(&world);
}

// `target?.worth ?? 1` and its kin with no target and with one: each gives its other value where the reference names
// nothing, and nothing is above anything.
PURR_TEST(identity_joins_a_read_behind_a_test_gives_what_csharp_gives)
{
    start();
    purr_world_tick(&world);
    Picker p = purr_get_Picker(&world, PICKER);
    // `Guards` ran with no target (`Fills`, after it, names one)
    PURR_CHECK(p.both == 1 + 2 && p.kept == 3 + 4 && p.above == 0);
    purr_world_tick(&world);
    p = purr_get_Picker(&world, PICKER);
    PURR_REQUIRE(purr_entity_equal(p.target, HIGH));
    PURR_CHECK(p.both == 20 + 2 && p.kept == 20 + 2 && p.above == 1);
    // A target that is not above: the low mark
    p.target = LOW;
    PURR_REQUIRE(purr_set_Picker(&world, PICKER, p));
    purr_world_tick(&world);
    p = purr_get_Picker(&world, PICKER);
    PURR_CHECK(p.both == 10 + 1 && p.kept == 10 + 1 && p.above == 0);
    purr_world_free(&world);
}

// `third = target.worth; target ??= high; sure = target.worth;`: the target is named by the `??=`, and what is read
// after it is the high mark's. Where C# throws at the first line with no target, the simulation reads a mark of zeros.
PURR_TEST(identity_joins_a_read_after_a_reference_is_filled_is_another_read)
{
    start();
    purr_world_tick(&world);
    Picker p = purr_get_Picker(&world, PICKER);
    PURR_CHECK(purr_entity_equal(p.target, HIGH) && p.sure == 20);
    // `Sure` adds the low mark's worth to the third, behind a `?.` that shares the read of the line before it
    PURR_CHECK(p.third == 0 + 10);
    purr_world_tick(&world);
    p = purr_get_Picker(&world, PICKER);
    PURR_CHECK(p.third == 20 + 10 && p.sure == 20);
    purr_world_free(&world);
}

// `Vector3 before = next.rotation.eulerAngles; next.rotation.eulerAngles = new Vector3(0f, turn, 0f); Vector3 now =
// next.rotation.eulerAngles;`: `now` is of the rotation just set. And `int had = next.best ?? 0; next.best ??=
// low.rank + 6; int has = next.best ?? 0;`: `has` is the value just given. (The read kept for `now` and `had` has a
// name of its own beside the two changes', which purrc would refuse it without.)
PURR_TEST(identity_joins_a_read_after_a_change_through_the_reference_is_another_read)
{
    start();
    PURR_REQUIRE(purr_has_Picker(&world, IDLE) && purr_has_Picker(&world, PICKER));
    purr_world_tick(&world);
    Picker p = purr_get_Picker(&world, PICKER);
    PURR_REQUIRE(p.turns == 1 && purr_entity_equal(p.next, IDLE) && purr_get_Picker(&world, IDLE).turns == 0);
    // The turn is 10 degrees in the first tick: none before, 10 now
    PURR_CHECK(p.turn == 10.0f && apart(p.angles.y, 0.0f + 10.0f) < 0.001f && p.angles.x == 0.0f && p.angles.z == 0.0f);
    // No value before, 7 now: the other picker's, the picker's own left as it was
    PURR_CHECK(p.after == 0 + 7 && !p.best.ok);
    Picker idle = purr_get_Picker(&world, IDLE);
    PURR_CHECK(idle.best.ok && idle.best.value == 7);
    purr_world_tick(&world);
    purr_world_tick(&world);
    p = purr_get_Picker(&world, PICKER);
    // The third: 20 before, 30 now; and the value that was there stays
    PURR_CHECK(p.turns == 3 && p.turn == 30.0f && apart(p.angles.y, 20.0f + 30.0f) < 0.001f);
    PURR_CHECK(p.after == 7 + 7 && p.cursor == 1);
    // The other's rotation is the one `Quaternion.Euler(0, 30, 0)` gives: half the angle's sine about y
    idle = purr_get_Picker(&world, IDLE);
    PURR_CHECK(fabsf(idle.rotation.value.y - 0.25881905f) < 0.00001f && fabsf(idle.rotation.value.w - 0.9659258f) < 0.00001f);
    PURR_CHECK(idle.rotation.value.x == 0.0f && idle.rotation.value.z == 0.0f && idle.best.value == 7);
    // `next.sure = 5; int sure = next.sure; int rank = next.cursor;`: what was just set, and the other's cursor (its
    // own `Picks` leaves it at 1 once its `Start` has run)
    PURR_CHECK(p.since == 5 * 10 + 1 && idle.sure == 5);
    purr_world_free(&world);
}

// `int from = marked[slot ?? 0].worth; slot ??= 1; int to = marked[slot ?? 0].worth;`: the second is of the mark the
// slot names once it has a value. And `int flat = marked[facing.y > 0.5f ? 1 : 0].rank; facing.eulerAngles = new
// Vector3(0f, 180f, 0f); int turned = ...` (the same words): the second is of the mark the rotation picks once turned.
PURR_TEST(identity_joins_a_read_after_the_codes_own_is_changed_is_another_read)
{
    start();
    purr_world_tick(&world);
    Picker p = purr_get_Picker(&world, PICKER);
    if (p.own == 0) // `Own` does nothing until `Start` has listed the two marks
    {
        purr_world_tick(&world);
        p = purr_get_Picker(&world, PICKER);
    }
    // The low mark's worth, the high one's, the low one's rank and the high one's
    PURR_CHECK(p.own == 10 * 1000 + 20 * 100 + 1 * 10 + 2);
    PURR_CHECK(p.slot.ok && p.slot.value == 1 && fabsf(p.facing.value.y - 1.0f) < 0.00001f);
    purr_world_tick(&world);
    // The slot and the rotation stay: the high mark each time
    PURR_CHECK(purr_get_Picker(&world, PICKER).own == 20 * 1000 + 20 * 100 + 2 * 10 + 2);
    purr_world_free(&world);
}

// `transform.localEulerAngles` is `transform.localRotation.eulerAngles` and `transform.eulerAngles` is
// `transform.rotation.eulerAngles`, of the entity's own Transform and of another's: one rotation Unity gave the
// angles of (e2e/identity_math_unity.h has it among its rows), read each way.
PURR_TEST(identity_joins_a_transforms_angles_are_its_rotations)
{
    start();
    PURR_REQUIRE(purr_has_Compass(&world, NORTH) && purr_has_Compass(&world, COMPASS));
    Transform t = purr_get_Transform(&world, NORTH);
    // Unity's `Quaternion.Euler(30, 40, 50)`, and what its `eulerAngles` are: 30.000002, 39.999996 and 50
    t.localRotation = (purr_quaternion){{number(0x3eb85772u), number(0x3e4958e6u), number(0x3e9b538cu), number(0x3f5c2bb9u)}};
    PURR_REQUIRE(purr_set_Transform(&world, NORTH, t));
    purr_world_tick(&world);
    const Compass north = purr_get_Compass(&world, NORTH);
    PURR_CHECK(apart(north.own.x, 30.0f) < 0.001f && apart(north.own.y, 40.0f) < 0.001f && apart(north.own.z, 50.0f) < 0.001f);
    // The two spellings are one line of the simulation's code each: the same bits
    PURR_CHECK(same(north.own, north.ownLong) && same(north.world, north.worldLong));
    // With nothing above it, the entity's rotation in the world is its own
    PURR_CHECK(apart(north.world.x, 30.0f) < 0.001f && apart(north.world.y, 40.0f) < 0.001f && apart(north.world.z, 50.0f) < 0.001f);
    // It sees no compass: nothing read
    PURR_CHECK(north.others.x == 0.0f && north.othersWorld.x == 0.0f);
    // The compass that sees it reads the same angles, and the world's twice (`=` then `+=`)
    const Compass c = purr_get_Compass(&world, COMPASS);
    PURR_CHECK(same(c.others, north.own));
    PURR_CHECK(apart(c.othersWorld.x, 60.0f) < 0.002f && apart(c.othersWorld.y, 80.0f) < 0.002f && apart(c.othersWorld.z, 100.0f) < 0.002f);
    // ...and tells the one it sees: `seen.told = seen.transform.localEulerAngles.y + seen.transform.eulerAngles.x;`
    PURR_CHECK(apart(north.told, 40.0f + 30.0f) < 0.002f && c.told == 0.0f);
    // Its own rotation is none
    PURR_CHECK(c.own.x == 0.0f && c.own.y == 0.0f && c.own.z == 0.0f && same(c.own, c.world));
    purr_world_free(&world);
}

// `var at = seen?.transform ?? transform; far = at.localPosition.x;`: the place of the one seen, and the entity's
// own where it sees none.
PURR_TEST(identity_joins_a_transform_kept_is_the_entity_it_is_of)
{
    start();
    Transform t = purr_get_Transform(&world, NORTH);
    t.localPosition.x = 3.0f;
    PURR_REQUIRE(purr_set_Transform(&world, NORTH, t));
    t = purr_get_Transform(&world, COMPASS);
    t.localPosition.x = 8.0f;
    PURR_REQUIRE(purr_set_Transform(&world, COMPASS, t));
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Compass(&world, NORTH).far == 3.0f); // It sees none: its own
    PURR_CHECK(purr_get_Compass(&world, COMPASS).far == 3.0f); // The one it sees
    Compass c = purr_get_Compass(&world, COMPASS);
    c.seen = (purr_entity){0};
    PURR_REQUIRE(purr_set_Compass(&world, COMPASS, c));
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Compass(&world, COMPASS).far == 8.0f);
    // One that names an entity with no Compass sees none either
    c = purr_get_Compass(&world, COMPASS);
    c.seen = LOW;
    PURR_REQUIRE(purr_set_Compass(&world, COMPASS, c));
    t = purr_get_Transform(&world, COMPASS);
    t.localPosition.x = 9.0f;
    PURR_REQUIRE(purr_set_Transform(&world, COMPASS, t));
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Compass(&world, COMPASS).far == 9.0f);
    purr_world_free(&world);
}
