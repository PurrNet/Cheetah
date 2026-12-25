// Coroutines as the C# front end lowers them (compiler/csharp/tests/identity-coroutines, whose expected Purr this
// game is), run: a coroutine started from Update runs until its first yield inside the call, one kept is stopped,
// a plain method that starts one runs to its end where it is called, and one coroutine waits for another. A tick is
// a tenth of a second and `age` counts them, so a stamp is the tick the code ran in.
#include <inttypes.h>
#include <stddef.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity GUN; // The first entity the scene's Setup spawns: a Reloader, a Turret and its Transform (the second is a Flasher)

static void start(void)
{
    purr_world_init(&world, 0.1f);
    GUN = purr_entity_in_slot(&world.entities, 1);
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

static Arena_Reloader reloader(void)
{
    return purr_get_Arena_Reloader(&world, GUN);
}

// StartCoroutine in Update: the coroutine's first statements are run by the call, and the rest in the match's time.
PURR_TEST(identity_coroutines_one_started_runs_until_its_first_yield)
{
    start();
    PURR_REQUIRE(purr_has_Arena_Reloader(&world, GUN) && purr_has_Arena_Turret(&world, GUN) && purr_has_Transform(&world, GUN));
    ticks(1);
    PURR_CHECK(reloader().startedAt == 1); // `reloading` was set when the line after StartCoroutine read it
    PURR_CHECK(reloader().reloading && reloader().ammo == 0);
    PURR_CHECK(reloader().counted == 1);
    ticks(2);
    PURR_CHECK(reloader().ammo == 0);
    ticks(1); // new WaitForSeconds(reloadTime), 0.3: three ticks after the first
    PURR_CHECK(reloader().ammo == 3 && reloader().reloads == 1 && reloader().doneAt == 4 && !reloader().reloading);
}

// What StartCoroutine returned, kept in a field, tested against null and stopped.
PURR_TEST(identity_coroutines_one_kept_is_stopped)
{
    start();
    ticks(5);
    PURR_CHECK(reloader().counted == 5); // Once in the call, then once a tick
    ticks(1); // The sixth Update stops it, before the tick's tasks go on
    PURR_CHECK(reloader().stoppedAt == 6 && reloader().counted == 5);
    ticks(26); // ...and it never goes on. In tick 30 one that ended and one that is null are stopped: no error
    PURR_CHECK(reloader().counted == 5);
    PURR_CHECK(reloader().age == 32);
}

// `void Hurt() { StartCoroutine(Flash()); hits += 1; }`, called by Update: lowered to a plain function that starts the task.
PURR_TEST(identity_coroutines_a_plain_method_that_starts_one_runs_to_its_end)
{
    start();
    ticks(3);
    PURR_CHECK(reloader().hits == 1);
    PURR_CHECK(reloader().hitsSeen == 1); // The line after the call saw what the method did, and its coroutine begun
    PURR_CHECK(reloader().flashing && reloader().flashedAt == 0);
    ticks(2);
    PURR_CHECK(!reloader().flashing && reloader().flashedAt == 5); // 0.2 seconds
}

// A method called later starts a coroutine that waits for one it kept, one in a local, and one it starts as it waits.
PURR_TEST(identity_coroutines_one_waits_for_another)
{
    start();
    ticks(11); // Invoke(nameof(Fire), 0.1f) in tick 8: Fire in tick 9, which starts the chain and its first reload
    PURR_CHECK(reloader().reloading && reloader().ammo == 3 && reloader().afterKept == 0);
    ticks(1);
    // `yield return reload;` goes on in the tick the kept one ended in, as Unity's does in its frame
    PURR_CHECK(reloader().ammo == 4 && reloader().afterKept == 12);
    ticks(3);
    PURR_CHECK(reloader().ammo == 6 && reloader().afterStarted == 0); // The one in a local
    ticks(3);
    PURR_CHECK(reloader().ammo == 10 && reloader().reloads == 4); // yield return StartCoroutine(Reload(4))
    PURR_CHECK(reloader().afterStarted == 18);
}

// InvokeRepeating of a method that reaches the entity's Transform and another component: the handler written for it
// is handed them, as they are in the tick it calls the method.
PURR_TEST(identity_coroutines_a_method_called_later_is_handed_what_it_reaches)
{
    start();
    ticks(2);
    PURR_CHECK(purr_get_Arena_Turret(&world, GUN).aims == 0);
    ticks(1); // InvokeRepeating("Aim", 0.2f, 0.5f), asked in the first tick
    PURR_CHECK(purr_get_Arena_Turret(&world, GUN).aims == 1 && purr_get_Arena_Turret(&world, GUN).aimed == 0);
    ticks(5);
    PURR_CHECK(purr_get_Arena_Turret(&world, GUN).aims == 2 && purr_get_Arena_Turret(&world, GUN).aimed == 3);
    ticks(15);
    // Tasks go on in the order they started: in tick 18 the turret's reads the ammo before the reload that ends then
    PURR_CHECK(purr_get_Arena_Turret(&world, GUN).aims == 5 && purr_get_Arena_Turret(&world, GUN).aimed == 10);
    // Each call turned it 9 degrees (90 a second, a tenth of a second) about y: five calls, 45 degrees
    const Transform transform = purr_get_Transform(&world, GUN);
    PURR_CHECK(transform.localRotation.value.y > 0.3826f && transform.localRotation.value.y < 0.3828f);
}

// A View and a raise in a coroutine, in a method Invoke calls and in a handler that waits (Flasher.cs): the made
// event is sent in the tick the task passes the line, with the value as it is then, and the task goes on as it would
// without. Built twice, as the C# lowers and from the same C# with every View and raise deleted (WITHOUT_SHOWN, which
// has no made events to hear): what the simulation's fields hold is the same in both.
#ifdef WITHOUT_SHOWN
#define HEARD(plain_, whole_, sum_) true
#else
#define HEARD(plain_, whole_, sum_) (local.ShownHeard.plain == (plain_) && local.ShownHeard.whole == (whole_) && local.ShownHeard.sum == (sum_))
#endif
PURR_TEST(identity_coroutines_a_shown_line_is_sent_where_a_task_passes_it)
{
    static purr_world match;
    static purr_local local;
    static purr_views views;
    purr_event_log events = {0};
    purr_world_init(&match, 0.1f);
    purr_local_init(&local);
    const purr_entity FLASHER = purr_entity_in_slot(&match.entities, 2);
    PURR_REQUIRE(purr_has_Arena_Flasher(&match, FLASHER));
    for (int tick = 1; tick <= 12; tick++) {
        purr_world_tick_events(&match, NULL, &events);
        purr_local_events(&local, &events);
        purr_frame(&match, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        const Arena_Flasher f = purr_get_Arena_Flasher(&match, FLASHER);
        printf("    coroutines %d hash %016" PRIx64 "\n", tick, purr_world_hash(&match));
        // The coroutine, started by the first Update: the Views of `animator.SetTrigger("Hit")` and of the loop's
        // first `sound.Play()` are passed inside the call, before its first wait
        if (tick == 1) PURR_CHECK(HEARD(2, 0, 0) && f.flashes == 1 && f.flashing);
        // The handler that waits ran at the end of the second tick; its View of
        // `animator.SetInteger("Health", health)` is handed the health as the line before it left it (6)
        if (tick == 2) PURR_CHECK(HEARD(2, 1, 6) && f.health == 6);
        // After WaitForSeconds(0.2f): the View and the raise after the wait, two events each handed `flashes` as it
        // was (1), then the loop's second `sound.Play()`
        if (tick == 3) PURR_CHECK(HEARD(3, 3, 6 + 1 + 1) && f.flashes == 2);
        if (tick == 4) PURR_CHECK(HEARD(3, 3, 6 + 1 + 1));
        // The loop's second turn (two handed 2) and third play, and the handler after `await Wait.Ticks(3)`, whose
        // `Changed?.Invoke(health);` is handed the health as the line before it left it (7)
        if (tick == 5) PURR_CHECK(HEARD(4, 6, 8 + 2 + 2 + 7) && f.health == 7 && f.healedAt == 5 && f.flashes == 3);
        // Invoke("Later", 0.5f): the method's `sound.Play()` in the tick it is called
        if (tick == 6) PURR_CHECK(HEARD(5, 6, 19) && f.laterAt == 6);
        // The loop's last turn (two handed 3), then the View of `animator.SetInteger("Flashes", times)` handed the
        // coroutine's own parameter (3), and the coroutine ends as it does without the lines
        if (tick == 7) PURR_CHECK(HEARD(5, 9, 19 + 3 + 3 + 3) && f.flashes == 3 && !f.flashing && f.flashedAt == 7);
#ifndef WITHOUT_SHOWN
        if (tick == 7) PURR_CHECK(local.ShownHeard.last == 3);
#endif
        // ...and nothing after
        if (tick == 12) PURR_CHECK(HEARD(5, 9, 28) && f.flashes == 3 && f.health == 7 && f.laterAt == 6 && f.healedAt == 5 && f.flashedAt == 7);
    }
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&match);
}
