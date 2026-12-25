// `null` as the C# front end lowers it (compiler/csharp/tests/identity-nulls, whose expected Purr this game is), run:
// `x?.field`, `x?.M()`, `x ?? y` and `x ??= y` for a reference to another entity, each with the entity there and
// gone, and the same for a value that may be missing (`int?`). A tick is a tenth of a second, every Health and every
// Seeker counts its ticks in `age`, and the prey leaves the match at the end of its third tick.
#include <stddef.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// Handles are given as spawns are recorded: the Main scene, then what its Setup spawns. The spare is a Health (hp 9);
// the prey a Health (hp 4) whose `next` is the spare; the seeker names the prey as its `target` and the spare as its
// `spare`, and has no Health of its own; the loner is a Seeker that names nothing, with a Health of its own (hp 7).
static purr_entity SPARE, PREY, SEEKER, LONER;

static void start(void)
{
    purr_world_init(&world, 0.1f);
    SPARE = purr_entity_in_slot(&world.entities, 1);
    PREY = purr_entity_in_slot(&world.entities, 2);
    SEEKER = purr_entity_in_slot(&world.entities, 3);
    LONER = purr_entity_in_slot(&world.entities, 4);
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

static Seeker seeker(void)
{
    return purr_get_Seeker(&world, SEEKER);
}

static Seeker loner(void)
{
    return purr_get_Seeker(&world, LONER);
}

// `target?.hp ?? -1`, `target?.hp > 2`, `target?.hp == null`, `target?.IsDead != true`, a chain, two `?.`, a call
// and `target ?? spare`: the value where the reference names an entity, and what C# gives where it names none.
PURR_TEST(identity_nulls_a_reference_is_read_where_it_names_an_entity)
{
    start();
    PURR_REQUIRE(purr_has_Health(&world, PREY) && purr_has_Health(&world, SPARE) && purr_has_Seeker(&world, SEEKER));
    PURR_REQUIRE(purr_has_Seeker(&world, LONER) && purr_has_Health(&world, LONER) && !purr_has_Health(&world, SEEKER));
    ticks(1);
    Seeker s = seeker();
    PURR_CHECK(s.read == 4 && s.above && !s.nothing && s.something && !s.isNull);
    PURR_CHECK(!s.dead && s.notDead); // IsDead is false: `== true` is false and `!= true` true
    PURR_CHECK(s.x == 4.0f && s.next == 9 && s.peek == 6);
    PURR_CHECK(purr_entity_equal(s.either, PREY) && purr_entity_equal(s.named, PREY));
    // The loner names nothing: each read gives its other value, and a comparison what C# gives for nothing
    Seeker l = loner();
    PURR_CHECK(l.read == -1 && !l.above && l.nothing && !l.something && l.isNull);
    PURR_CHECK(!l.dead && l.notDead); // nothing `== true` is false, and nothing `!= true` is true
    PURR_CHECK(l.x == -1.0f && l.next == -4 && l.peek == -5);
    PURR_CHECK(!purr_has_Health(&world, l.either) && purr_entity_equal(l.named, LONER));
    ticks(3); // The prey left at the end of the third tick
    PURR_REQUIRE(!purr_has_Health(&world, PREY));
    s = seeker();
    PURR_CHECK(s.read == -1 && !s.above && s.nothing && !s.something && s.isNull);
    PURR_CHECK(!s.dead && s.notDead);
    PURR_CHECK(s.x == -1.0f && s.next == -4 && s.peek == -5);
    PURR_CHECK(purr_entity_equal(s.either, SPARE) && purr_entity_equal(s.named, SEEKER));
}

// `target?.hp == spare?.hp`, `!=` and `>`: equal where both are there and equal or neither is there, and nothing is
// more or less than anything.
PURR_TEST(identity_nulls_two_that_may_be_missing_are_compared_as_csharp_compares_them)
{
    start();
    ticks(1); // 4 and 9
    PURR_CHECK(!seeker().same && seeker().differ && seeker().more);
    PURR_CHECK(loner().same && !loner().differ && !loner().more); // Neither is there
    ticks(3); // Nothing and 9
    PURR_CHECK(!seeker().same && seeker().differ && !seeker().more);
    ticks(3); // The seeker's target is the spare since the sixth tick: 9 and 9
    PURR_CHECK(seeker().same && !seeker().differ && !seeker().more);
}

// `kept = target?.hp;`, `int? h = target?.hp;`, `return target?.hp;` and `var following = target?.next;`: a value
// kept as it is, made by statements.
PURR_TEST(identity_nulls_what_may_be_missing_is_kept_as_it_is)
{
    start();
    ticks(1);
    Seeker s = seeker();
    PURR_CHECK(s.kept.ok && s.kept.value == 4 && s.fromLocal == 4 && s.asked == 4 && s.told == 4);
    PURR_CHECK(s.nextThere && s.py == 1.0f && !s.late.ok); // `if (age > 1) late = target?.hp;` not yet
    Seeker l = loner();
    PURR_CHECK(!l.kept.ok && l.fromLocal == -2 && l.asked == -3 && l.told == -3 && !l.nextThere && l.py == -1.0f);
    ticks(2); // The prey was hurt in the second tick
    s = seeker();
    PURR_CHECK(s.kept.ok && s.kept.value == 3 && s.fromLocal == 3 && s.asked == 3 && s.told == 3 && s.py == 3.0f);
    PURR_CHECK(s.late.ok && s.late.value == 3 && !loner().late.ok);
    ticks(1);
    s = seeker();
    PURR_CHECK(!s.kept.ok && s.fromLocal == -2 && s.asked == -3 && s.told == -3 && !s.nextThere && s.py == -1.0f);
    PURR_CHECK(!s.late.ok); // Under its `if`, cleared as `kept` is
}

// `target?.Hurt(1);`: the call where the reference names an entity, and nothing where it names none.
PURR_TEST(identity_nulls_a_call_is_made_where_the_reference_names_an_entity)
{
    start();
    ticks(1);
    PURR_CHECK(purr_get_Health(&world, PREY).hp == 4);
    ticks(1);
    PURR_CHECK(purr_get_Health(&world, PREY).hp == 3);
    PURR_CHECK(purr_get_Health(&world, SPARE).hp == 9 && purr_get_Health(&world, LONER).hp == 7); // The loner's hurt no one
    ticks(7); // `void Hit() => spare?.Hurt(2);` in the ninth tick
    PURR_CHECK(purr_get_Health(&world, SPARE).hp == 7 && purr_get_Health(&world, LONER).hp == 7);
}

// `best == null`, `best > 2`, `best == 2`, `best != worst`, `best == worst`, `3 < best`, `best <= worst`, each a bit
// of `flags` in that order from 1, then GetValueOrDefault(7), `??=` and `test ? value : null`.
PURR_TEST(identity_nulls_a_value_that_may_be_missing_is_compared_as_csharp_compares_it)
{
    start();
    ticks(2); // Neither has a value: equal to null and to each other, and the second tick gives best 2 after
    PURR_CHECK(seeker().flags == 1 + 32 && seeker().given == 7);
    PURR_CHECK(seeker().best.ok && seeker().best.value == 2 && !seeker().worst.ok);
    ticks(1); // 2 and nothing: not null, equal to 2, unequal to nothing, and no more or less than it
    PURR_CHECK(seeker().flags == 2 + 8 + 16 && seeker().given == 2);
    PURR_CHECK(seeker().best.value == 2); // `best ??= 5` leaves a value there is
    ticks(1);
    PURR_CHECK(seeker().worst.ok && seeker().worst.value == 5); // `worst ??= 5` gives one where there is none
    ticks(1); // 2 and 5
    PURR_CHECK(seeker().flags == 2 + 8 + 16 + 128);
    PURR_CHECK(!seeker().best.ok); // `age > 9 ? age : null`
    ticks(1); // Nothing and 5
    PURR_CHECK(seeker().flags == 1 + 16 && seeker().given == 7);
    PURR_CHECK(seeker().best.ok && seeker().best.value == 6); // `age > 9 ? null : (int?)age`
    ticks(1); // 6 and 5
    PURR_CHECK(seeker().flags == 2 + 4 + 16 + 64 && seeker().given == 6);
}

// `aim != null`, `aim?.x ?? -1f` and `pair?.Sum ?? -1` for a `Vector3?` and a struct that may be missing; and
// `aim?.sqrMagnitude ?? -1f` and `aim?.magnitude ?? -1f`, a member of Unity's that is no field.
PURR_TEST(identity_nulls_a_vector_and_a_struct_may_be_missing)
{
    start();
    ticks(2);
    PURR_CHECK(!seeker().aimed && seeker().ax == -1.0f && seeker().sum == -1);
    PURR_CHECK(seeker().far == -1.0f && seeker().length == -1.0f);
    ticks(1); // Given in the second tick: (3, 4, 5)
    PURR_CHECK(seeker().aimed && seeker().ax == 3.0f && seeker().sum == 3);
    PURR_CHECK(seeker().far == 50.0f && seeker().length > 7.07f && seeker().length < 7.08f); // 9 + 16 + 25, and its root
    ticks(2); // Taken in the fourth
    PURR_CHECK(!seeker().aimed && seeker().ax == -1.0f && seeker().sum == -1);
    PURR_CHECK(seeker().far == -1.0f && seeker().length == -1.0f);
}

// A `?.` where nothing takes it at once, and arithmetic on what may be missing: `Half(target?.hp)` and
// `Half(target?.hp + 1)` (Half gives -8 / 2 for nothing), `(target?.hp + 1) ?? -9`,
// `(target?.hp + spare?.hp * 2) ?? -10`, `-target?.hp ?? -13`, `target?.hp * 2 > best`, `target?.hp + best == null`,
// `keptSum = best + 1;`, `if (target?.hp is int hp)`, `target?.next?.Peek(1) ?? -12` and `keptDeep = target?.next?.hp;`.
PURR_TEST(identity_nulls_what_may_be_missing_is_handed_on_and_worked_on)
{
    start();
    ticks(1); // The prey has 4 and the spare 9; `best` has no value
    Seeker s = seeker();
    PURR_CHECK(s.half == 2 && s.halfSum == 2); // Half(4), Half(5)
    PURR_CHECK(s.lifted == 5 && s.liftedBoth == 22 && s.minus == -4);
    PURR_CHECK(!s.liftedAbove && s.liftedNull); // 8 > nothing is false, and 4 + nothing is nothing
    PURR_CHECK(!s.keptSum.ok);
    PURR_CHECK(s.found == 4 && s.chained == 10);
    PURR_CHECK(s.keptDeep.ok && s.keptDeep.value == 9); // The prey's next is the spare
    const Seeker l = loner(); // It names nothing
    PURR_CHECK(l.half == -4 && l.halfSum == -4 && l.lifted == -9 && l.liftedBoth == -10 && l.minus == -13);
    PURR_CHECK(!l.liftedAbove && l.liftedNull && !l.keptSum.ok && l.found == -11 && l.chained == -12 && !l.keptDeep.ok);
    ticks(2); // The prey was hurt in the second tick (3), and `best` is 2 since then
    s = seeker();
    PURR_CHECK(s.half == 1 && s.halfSum == 2 && s.lifted == 4 && s.liftedBoth == 21 && s.minus == -3);
    PURR_CHECK(s.liftedAbove && !s.liftedNull); // 6 > 2, and 3 + 2 is a value
    PURR_CHECK(s.keptSum.ok && s.keptSum.value == 3);
    PURR_CHECK(s.found == 3 && s.chained == 10);
    ticks(1); // The prey is gone
    s = seeker();
    PURR_CHECK(s.half == -4 && s.halfSum == -4 && s.lifted == -9 && s.liftedBoth == -10 && s.minus == -13);
    PURR_CHECK(!s.liftedAbove && s.liftedNull);
    PURR_CHECK(s.keptSum.ok && s.keptSum.value == 3); // `best + 1` asks nothing of the prey
    PURR_CHECK(s.found == -11 && s.chained == -12 && !s.keptDeep.ok);
    ticks(3); // Since the sixth tick the target is the spare, which is there, and whose next names nothing
    PURR_CHECK(!seeker().keptDeep.ok && seeker().chained == -12 && seeker().found == 9);
}

// `target?.next?.Poke(1);`: the call where both references name an entity.
PURR_TEST(identity_nulls_a_call_through_two_references_is_made_where_both_name_an_entity)
{
    start();
    ticks(2);
    PURR_CHECK(purr_get_Health(&world, SPARE).poked == 2); // The prey's next is the spare
    ticks(7); // The prey left after its third tick; from the sixth the target is the spare, whose next names nothing
    PURR_CHECK(purr_get_Health(&world, SPARE).poked == 3);
    PURR_CHECK(purr_get_Health(&world, LONER).poked == 0); // The loner names nothing
}

// `var mine = GetComponent<Health>(); mine?.hp ?? -6` and `GetComponent<Health>()?.hp ?? -7`: the entity's own
// component, which the seeker lacks and the loner has. And a row of a FindAll, which is there.
PURR_TEST(identity_nulls_the_entitys_own_component_is_asked_for)
{
    start();
    ticks(1);
    PURR_CHECK(seeker().own == -6 && !seeker().ownAbove && seeker().ownInline == -7);
    PURR_CHECK(loner().own == 7 && loner().ownAbove && loner().ownInline == 7);
    PURR_CHECK(seeker().total == 9 + 4 + 7);
    ticks(3);
    PURR_CHECK(seeker().total == 9 + 7 && loner().total == 9 + 7);
}

// `if (age == 1 || age == 8) target?.next?.Breed();`, a method that changes nothing of the entity it is called for
// (it spawns a Token): called where both references name an entity, each asked for.
PURR_TEST(identity_nulls_a_call_through_two_references_asks_for_each)
{
    start();
    const uint32_t before = purr_world_entity_count(&world);
    ticks(1); // The seeker's prey names the spare: one Token. The loner names nothing
    PURR_CHECK(purr_world_entity_count(&world) == before + 1u);
    PURR_CHECK(purr_has_Token(&world, purr_entity_in_slot(&world.entities, 5)));
    ticks(8); // In the eighth tick the target is the spare, which is there, and its next names nothing: no call. One
              // Token more than at the start, and one prey fewer
    PURR_CHECK(purr_world_entity_count(&world) == before);
}

// `target ??= spare;` gives the reference a value where it names nothing, and leaves one that names an entity.
PURR_TEST(identity_nulls_a_reference_that_names_nothing_is_filled)
{
    start();
    ticks(5); // `spare ??= target;` in the fifth tick leaves a spare that names an entity, though the target names none
    PURR_CHECK(purr_entity_equal(seeker().target, PREY) && !purr_has_Health(&world, seeker().target));
    PURR_CHECK(purr_entity_equal(seeker().spare, SPARE));
    ticks(1);
    PURR_CHECK(purr_entity_equal(seeker().target, SPARE));
    ticks(1);
    PURR_CHECK(seeker().read == 9 && seeker().x == 9.0f && seeker().next == -4);
    // The loner's two name nothing, and filling one from the other leaves them so
    PURR_CHECK(!purr_has_Health(&world, loner().target) && !purr_has_Health(&world, loner().spare));
}
