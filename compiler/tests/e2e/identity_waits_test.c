// What a coroutine's waits take and what becomes of one that is stopped by its own code, as the C# front end lowers
// them (compiler/csharp/tests/identity-waits, whose expected Purr this game is), run. The numbers are the ones Unity's
// own editor gives (unity/Identities, UnityWaitsTests), with a tick where it has a frame.
//
// A tick is a tenth of a second. Every kind of wait takes a tick at least, so a loop round each goes round once a tick:
// one that is so already, one for a coroutine that ends at once, one for a coroutine that has ended. And a coroutine
// told to end by what runs in its own frame goes on to its next `yield`, no further; one that awaits another in the
// same frame stays with it until that one has ended.
#include "game.h"
#include "purr_test.h"

static purr_world world;

// Handles are given as spawns are recorded: the Main scene, then what its Setup spawns
enum { ROUNDS = 1, ASKER = 2, HALTS = 4, NAMES = 10, ALLS = 14, READER = 16, TICKS = 9 };

static purr_entity in_slot(const int slot)
{
    return purr_entity_in_slot(&world.entities, (uint32_t)slot);
}

static void start(void)
{
    purr_world_init(&world, 0.1f);
}

static void ticks(const int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

PURR_TEST(identity_waits_each_takes_a_tick_at_least)
{
    start();
    for (int tick = 1; tick <= 20; tick++) {
        ticks(1);
        const Rounds r = purr_get_Rounds(&world, in_slot(ROUNDS));
        PURR_CHECK(r.nulls == tick - 1 || r.nulls == tick); // `yield return null` in a loop: a round a tick
        PURR_CHECK(tick < 3 || r.nulls >= 2);
        PURR_CHECK(r.untils == r.nulls && r.whiles == r.nulls);         // So as they're yielded
        PURR_CHECK(r.seconds == r.nulls && r.reals == r.nulls);         // No time to wait
        PURR_CHECK(r.nothings == r.nulls && r.insides == r.nulls);      // Another that ends at once, in its frame
        PURR_CHECK(r.ticks == r.nulls && r.startedTicks == r.nulls);    // ...and one that takes a tick takes no more
        PURR_CHECK(r.started == r.nulls && r.named == r.nulls);         // Started, by its call and by its name
        PURR_CHECK(r.overs == r.nulls);                                 // One that ended long ago
        PURR_CHECK(r.passed == r.nulls);
    }
    purr_world_free(&world);
}

// Both ask in the second tick, as they yield. The first is told yes, and goes on in the third without asking again
PURR_TEST(identity_waits_a_test_is_asked_until_it_is_so)
{
    start();
    ticks(TICKS);
    const Asker at_once = purr_get_Asker(&world, in_slot(ASKER));
    PURR_CHECK(at_once.asked == 1 && at_once.wentOn == 3);
    const Asker later = purr_get_Asker(&world, in_slot(ASKER + 1)); // Asked in ticks 2, 3, 4 and 5, and goes on in 5
    PURR_CHECK(later.asked == 4 && later.wentOn == 5);
    purr_world_free(&world);
}

// ...and one that declares a name (`Ready(out int left)`) as often. The second wait begins in the tick the first ends
PURR_TEST(identity_waits_a_test_that_declares_a_name_is_asked_as_often)
{
    start();
    ticks(TICKS);
    const Reader at_once = purr_get_Reader(&world, in_slot(READER)); // Once in tick 2; then in 3, 4 and 5
    PURR_CHECK(at_once.wentOn == 3 && at_once.wentOnAgain == 5 && at_once.asked == 1 + 3);
    PURR_CHECK(at_once.wentOnPast == 7 && at_once.wentOnLast == 9); // `is int past`, `is var now`: each two ticks on
    const Reader later = purr_get_Reader(&world, in_slot(READER + 1)); // In 2, 3, 4 and 5; then in 5, 6, 7 and 8
    PURR_CHECK(later.wentOn == 5 && later.wentOnAgain == 8 && later.asked == 4 + 4);
    // A test that needs a name in the match (`(Other() ?? this).age`, `Past() is 2 or 3`): each two ticks on. Then the waits
    // it keeps in fields, a tick and two
    ticks(20 - TICKS);
    const Reader first = purr_get_Reader(&world, in_slot(READER)), second = purr_get_Reader(&world, in_slot(READER + 1));
    PURR_CHECK(first.wentOnOther == 11 && first.wentOnEither == 13 && first.wentOnBeats == 13 + 1 + 2);
    PURR_CHECK(second.wentOnOther == 14 && second.wentOnEither == 16 && second.wentOnBeats == 16 + 1 + 2);
    PURR_CHECK(first.wentOnTimeout == first.wentOnBeats + 2);
    PURR_CHECK(first.wentOnTold == first.wentOnTimeout + 1 && first.asked == at_once.asked); // C# leaves `Told(asked++)` out
    purr_world_free(&world);
}

static void check_said(const purr_list said, const int *want)
{
    int count = 0;
    while (count < 8 && want[count]) count++;
    PURR_CHECK(purr_list_count(said) == count);
    for (int i = 0; i < count && i < purr_list_count(said); i++)
        PURR_CHECK(*(const int32_t *)purr_list_at(said, i, sizeof(int32_t)) == want[i]);
}

// The tick * 10 + the word, for each way
PURR_TEST(identity_waits_a_coroutine_stopped_by_its_own_code_goes_on_to_its_next_yield)
{
    static const int halts[6][8] = {
        {21, 22},                 // Itself: the line after StopCoroutine runs, and the next yield ends it
        {22},                     // ...and what it would wait for next never begins
        {11, 22, 33, 44},         // Its inner stops it, and goes on to its own end
        {11, 22, 33, 44, 45, 56}, // ...and so does the one between them
        {11, 22, 33, 44},         // An inner it started
        {22},                     // An inner it started, which stops itself: it waits for good
    };
    static const int names[4][8] = {
        {21},                             // Itself, by its name
        {11, 22, 33},                     // Its inner stops it by its name
        {11, 22, 33},                     // ...one started both by its name and by its call
        {11, 11, 22, 22, 33, 33, 34},     // ...and the one its call started goes on past them
    };
    static const int alls[2][8] = {
        {11, 22}, // Its inner stops them all, and ends at its next yield too
        {22},
    };
    start();
    ticks(TICKS);
    for (int i = 0; i < 6; i++) check_said(purr_get_Halts(&world, in_slot(HALTS + i)).said, halts[i]);
    for (int i = 0; i < 4; i++) check_said(purr_get_Names(&world, in_slot(NAMES + i)).said, names[i]);
    for (int i = 0; i < 2; i++) check_said(purr_get_Alls(&world, in_slot(ALLS + i)).said, alls[i]);
    purr_world_free(&world);
}
