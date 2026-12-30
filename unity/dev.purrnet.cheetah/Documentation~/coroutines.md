<!-- Written by the framework's docs tool from its shared page coroutines.md: edit that page and write it again, not this file. -->

# Waiting in the match's time

Simulated code can wait: a mine that arms itself after a moment, a reload, a door that closes three seconds after it
opened. A wait runs in the match's time, the same on every machine. It is rolled back and replayed with the match,
and what the code changes after it is checked every tick like the rest. A wait in seconds counts whole ticks, at least one,
so a loop with a wait of 0 seconds in it goes round once a tick. It holds while the match is paused and slows with it
([The match clock](time-scale.md)).

```csharp
public class TimedMine : SimulatedIdentity
{
    public bool armed;

    [On<Events.Spawned>]
    async PurrTask ArmAndDetonate()
    {
        await Wait.Seconds(0.4f);
        armed = true;
        await Wait.Seconds(0.4f);
        Destroy(gameObject);
    }
}
```

An `async PurrTask` method waits with `await`: an `[On<T>]` handler, or a helper your simulated code calls.
`Wait.Seconds(seconds)` waits in the match's time, and `Wait.Ticks(ticks)` a number of ticks.

To cancel a job while it waits, keep an integer `job` on the object. Increment it on every start and
cancel. Pass the current number to the async helper as `int mine`. After each wait, check
`if (job != mine) return;` before applying the result. The old wait still wakes, but it can't finish
a replacement job. Return any reserved items when you cancel so another player can use them at once.

After a wait, a `FindAll<T>()` loop sees what your code has just changed, in a helper too. If you just
increased your own count, a loop that totals everyone's has the new one.

## Who runs code that waits

Every player's machine runs it, with the rest of the match. A player who joins in the middle goes on from where it is:
a countdown they walk into ends for them on the same tick as for everyone.

If you [hide something](visibility.md), code that waits follows the rule of
[commands](commands.md#who-runs-a-command): it runs on each machine whose player can see its object and the parts of
it that the code uses. A player who sees the object only later goes on with it from then.

A value kept in a local variable over a wait goes only to players who may have it. Where it was read from something a
player can't see, their machine doesn't run the rest, and receives what that changes on the objects they can see. To
keep something of another object over a wait, keep the object and read its field after the wait.

## Coroutines

A coroutine in your simulated code is written as in any Unity script: an `IEnumerator` method, started with
`StartCoroutine`, that waits with `yield return`. It runs in the match's time too. A tick is one step of the match
([its rate](settings.md#the-tick-rate)).

```csharp
using System.Collections;

public class Gun : SimulatedIdentity
{
    public int ammo = 6, reloads;
    Coroutine reloading;

    [Command, WithOwnership]
    public void Fire()
    {
        if (ammo == 0 || reloading != null) return;
        ammo -= 1;
        if (ammo == 0) reloading = StartCoroutine(Reload(0.3f));
    }

    IEnumerator Reload(float seconds)
    {
        yield return new WaitForSeconds(seconds);
        ammo = 6;
        reloads += 1;
        reloading = null;
    }
}
```

As in Unity, `StartCoroutine` runs the coroutine until its first `yield` inside the call, so the line after it sees
what it did; the rest runs after the tick's `[Simulate]` methods, as Unity's coroutines run after its
`Update`s. A coroutine ends with its object.

**The waits**, each at least a tick, as Unity's take at least a frame: `yield return null` waits a tick, and `new WaitForFixedUpdate()` for the next physics step;
`new WaitForSeconds(seconds)` waits in the match's time, in whole ticks; `new WaitUntil(() => ready)` and
`new WaitWhile(() => busy)` test once a tick, and go on a tick later where that is so already; `yield return Other();` runs another coroutine in this one and goes on
when it ends; `yield return routine;` waits for one started before (what `StartCoroutine` returned); `yield break`
ends it. A `WaitForSeconds` can be kept: in a local, or in a field made with a constant
(`readonly WaitForSeconds beat = new WaitForSeconds(0.5f);`). `new WaitForSecondsRealtime(seconds)` waits the ticks' own
time, so it goes on through a pause ([The match clock](time-scale.md)). `WaitForEndOfFrame` is refused, with what to
write: the simulation draws nothing.

**A method that starts one** is an ordinary method, and may return a value:
`void Hurt() { hp -= 1; StartCoroutine(Flash()); }`.

**By its name**, as in Unity: `StartCoroutine(nameof(Flash))`, `StartCoroutine("Flash")`, and
`StartCoroutine(nameof(Blink), 2f)` with one value. The value is handed as Unity hands it, turned into the type the
coroutine takes as C#'s cast turns it: `2` or `2.0` where it takes a `float` is `2f`, and `2.7f` where it takes an
`int` is `2` (toward zero, `-2.7f` is `-2`). A value for a coroutine that takes none, which Unity leaves out, is
refused: start it by its name alone, or give the coroutine a parameter for the value. The name is one written in the code; one worked out while the game runs
(`StartCoroutine(hurt ? "Flash" : "Blink")`) is refused, with the call to write. So are the starts Unity would fail
while the game runs, here when the game is built: a name of no coroutine of the class, and no value for a coroutine
that takes one. A value of another type (a `long` where it takes an `int`, text where it takes a number) is refused
too: hand it the value you mean.

## Stopping one

| What you write | What it stops, here as in Unity |
|---|---|
| `StopCoroutine(routine)`, with what `StartCoroutine` returned | that one |
| `StopCoroutine(nameof(Flash))`, `StopCoroutine("Flash")` | every `Flash` started by its name, `StartCoroutine(nameof(Flash))`, and no other |
| `StopAllCoroutines()` | every coroutine of the object, however it was started, `IEnumerator Start()` among them; none of another script's |
| `other.StopCoroutine(...)`, `other.StopAllCoroutines()` | the same, of `other` |
| `CancelInvoke()`, `CancelInvoke(nameof(Ring))` | the later calls `Invoke` and `InvokeRepeating` asked for, and no coroutine |

A stop by a name doesn't find a `Flash` started by its call, `StartCoroutine(Flash())`, nor one run in another's frame
(`yield return Flash();`): in Unity that stop does nothing. Where your class starts `Flash` only by its call, the build
refuses the stop, with what to write: keep what `StartCoroutine` returned and stop that, or start it by its name. Unity starts `IEnumerator Start()` by its name, so `StopCoroutine("Start")` ends it, here too.

A coroutine stopped while it waits for another in its frame (`yield return Inner();`) ends with that one; one started
with a `StartCoroutine` of its own goes on when the coroutine that started it is stopped; and a coroutine that waits
for one that is stopped waits for ever. A coroutine that stops itself goes on to its next `yield` and ends there; and
one run in another's frame that stops the other goes on to its own end. All of this is Unity's.

**Refused, each with what to write:** a start by a name on another object, `other.StartCoroutine(nameof(Flash))` (keep
what `other.StartCoroutine(other.Flash())` returns, or have the other class start it in a method of its own); a start
or a stop by a name of a coroutine the class above yours declares (start and stop it in a method of that class, and
call that); `StopAllCoroutines()` where a class above yours or under it has coroutines of its own; a stop by a name
that is no statement of its own and stops nothing (`void Halt() => StopCoroutine(nameof(Flash));` of a `Flash`
started only by its call).

## On another object

```csharp
using PurrNet;

public class Striker : SimulatedIdentity
{
    public Target target;
    Coroutine flashing;

    [Command]
    public void Strike([Sender] PlayerID sender = default)
    {
        if (target == null) return;
        target.TakeDamage(3);                                 // a method of Target's that starts a coroutine
        flashing = target.StartCoroutine(target.Flash());     // Target's own coroutine
        if (target.hp < 10) target.StopCoroutine(flashing);
    }
}
```

The coroutine is the other object's, as in Unity: it runs on that object's fields, goes on when the object that
started it is destroyed, and ends with the object it runs on. It works the same on a field, a local, a parameter,
and on each object `foreach (var found in FindAll<Target>())` finds.

Your coroutine can wait for another object's: `yield return other.Flash();` runs it in yours, and
`yield return other.StartCoroutine(other.Flash());` waits for one that is the other object's. What `StartCoroutine`
returns can be kept in a local or a field, and a method that starts one (`hp += other.Bleed();`) can be called anywhere
in a line. A coroutine a class under overrides runs as the object's class has it.

**Refused, with what to write:**

- `StartCoroutine(other.Flash())`, one of your object's coroutines running another object's code, and
  `other.StartCoroutine(Flash())`, the other way round. Start it as the object's whose code it is,
  `other.StartCoroutine(other.Flash())`, or give your class a coroutine handed the other object,
  `IEnumerator FlashOf(Target other) { ... other.hp ... }`, started `StartCoroutine(FlashOf(other))`.
- A start by its name of a coroutine a class under overrides, `StartCoroutine(nameof(Flash))`: start it by its call,
  `StartCoroutine(Flash())`.

## What a start or a stop costs

A `[Simulate]` method that starts a coroutine runs for one object after another, on one thread, since coroutines start
in order: right where few objects start one in a tick. Where many do, send the object an event and make the
coroutine the `[On<T>]` method that hears it (`[On<FlashAsked>] IEnumerator Flash(FlashAsked asked)`); the build's
hint PCS0915 says where.

A coroutine that searches (`FindObjectsOfType<Enemy>()`, `GameObject.FindGameObjectsWithTag("Enemy")`) makes the
method that starts it read what it searches, since its first step runs inside `StartCoroutine`: that method then waits
for every method that changes those objects. Where the coroutine's first line is a wait (`yield return null;`,
`yield return new WaitForFixedUpdate();`, `yield return new WaitForSeconds(delay);`), it searches only after the wait,
and the method that starts it reads nothing for it.

Most stops cost nothing: your own `StopAllCoroutines()`, your own stop by a name of a coroutine you start only by its
name, and `CancelInvoke` are a number the class keeps, and leave the method on every thread. These stops end the
coroutines' tasks and keep the method on one thread, as starts do: another object's `StopCoroutine` and
`StopAllCoroutines`, and your own stop by a name of a coroutine you also start by its call, that waits for another,
or that another waits for. Hint PCS0915 says where, with the count to keep in the class instead where many objects
stop one in a tick. A sharded game can't end another shard's tasks yet, so there those stops are refused, with that
count to write.
