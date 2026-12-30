---
title: Waiting in the match's time
features: [coroutines-timers]
---

Simulated code can wait: a mine that arms itself after a moment, a reload, a door that closes three seconds after it
opened. A wait runs in the match's time, the same on every machine. It is rolled back and replayed with the match,
and what the code changes after it is checked every tick like the rest. A wait in seconds counts whole ticks, at least one,
so a loop with a wait of 0 seconds in it goes round once a tick. It holds while the match is paused and slows with it
([The match clock](time-scale.md)).

```csharp unity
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

```gdscript godot file=timed_mine.gd
class_name TimedMine
extends SimulatedIdentity

var armed := false


#@on(spawned)
func _on_spawned() -> void:
	arm_and_detonate()


func arm_and_detonate() -> void:
	await get_tree().create_timer(0.4).timeout
	armed = true
	await get_tree().create_timer(0.4).timeout
	queue_free()
```

```csharp godot-csharp file=TimedMine.cs
public partial class TimedMine : SimulatedIdentity
{
    public bool Armed;

    [On<Events.Spawned>]
    async PurrTask ArmAndDetonate()
    {
        await Wait.Seconds(0.4f);
        Armed = true;
        await Wait.Seconds(0.4f);
        QueueFree();
    }
}
```

```ts web
import { Events, Match, on, Simulated } from "@purrnet/cheetah";

export class TimedMine extends Simulated {
    armed = false;

    @on(Events.Spawned) async armAndDetonate() {
        await Match.wait(0.4);
        this.armed = true;
        await Match.wait(0.4);
        this.destroy();
    }
}
```

```cpp unreal
UCLASS()
class ATimedMine : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() bool bArmed = false;

	ON(Spawned) FMatchTask ArmAndDetonate()
	{
		co_await Match::Wait(0.4f);
		bArmed = true;
		co_await Match::Wait(0.4f);
		Destroy();
	}
};
```

:::unity godot-csharp
An `async PurrTask` method waits with `await`: an `[On<T>]` handler, or a helper your simulated code calls.
`Wait.Seconds(seconds)` waits in the match's time, and `Wait.Ticks(ticks)` a number of ticks.

To cancel a job while it waits, keep an integer `job` on the object. Increment it on every start and
cancel. Pass the current number to the async helper as `int mine`. After each wait, check
`if (job != mine) return;` before applying the result. The old wait still wakes, but it can't finish
a replacement job. Return any reserved items when you cancel so another player can use them at once.

After a wait, a `FindAll<T>()` loop sees what your code has just changed, in a helper too. If you just
increased your own count, a loop that totals everyone's has the new one.
:::
:::godot-csharp
`Wait.NextTick()` waits one tick. Godot's own waits are the match's too in simulated code:
`await ToSignal(GetTree().CreateTimer(seconds), SceneTreeTimer.SignalName.Timeout)` waits in the match's time, and
`await ToSignal(GetTree(), SceneTree.SignalName.PhysicsFrame)` waits for the next physics step, a tick away at full speed.
`CreateTimer(seconds, ignoreTimeScale: true)` goes on through a pause.
:::
:::godot
A simulated function waits with Godot's own `await`:

- `await get_tree().create_timer(seconds).timeout` waits in the match's time;
- `await get_tree().create_timer(seconds, true, false, true).timeout` ignores the time scale, as in Godot, and goes on
  through a pause;
- `await get_tree().physics_frame` waits for the next physics step, a tick away at full speed;
- `await` on a function that waits, this script's or another simulated node's (`await door.close()`), runs it and goes on
  when it ends. Where a script under writes the function again, the node's own runs.

A function that waits, called without `await`, runs on by itself while the caller goes on, as `arm_and_detonate()`
does above. Any other `await` is refused (PGD0062).
:::
:::web
An `async` method waits with `await`: an `@on(...)` handler, or a method your simulated code calls.

- `await Match.wait(seconds)` waits in the match's time;
- `await Match.nextTick()` waits one tick;
- `await this.method()` runs an `async` method of the class and goes on when it ends, with what it gives back.

An `async` method called without `await` runs on by itself while the caller goes on. A `@simulate` or `@command`
method can't be `async`: have it call one that is. A generator method (`*method()`) is refused, and so is an `async`
method called on another entity: send that entity an event and wait in its `async @on(...)` method.
:::

:::unreal
A method that returns an `FMatchTask` waits with C++'s own `co_await`: an `ON(...)` handler, or a method your simulated code
calls.

- `co_await Match::Wait(Seconds)` waits in the match's time;
- `co_await Match::NextTick()` waits one tick;
- `co_await Match::WaitUntil([this] { return bReady; })` waits until that is so, asked once a tick, and `WaitWhile` while it is. Where it is
  so already, it goes on a tick later;
- `co_await Reload(4)` runs another such method and goes on when it ends.

Called without `co_await`, one runs on by itself while the caller goes on. A `SIMULATE` or `COMMAND` method can't wait: have
it call one that does. Keep what a call returns to stop it or ask about it:

```cpp unreal
UCLASS()
class AGun : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ammo = 6;
	UPROPERTY() FMatchTask Reloading;

	COMMAND(WithOwnership) void Fire()
	{
		if (Ammo == 0 || Reloading.IsRunning()) return;
		Ammo--;
		if (Ammo == 0) Reloading = Reload();
	}

	COMMAND(WithOwnership) void Holster() { Reloading.Cancel(); }

	FMatchTask Reload()
	{
		co_await Match::Wait(1.5f);
		Ammo = 6;
	}
};
```

A wait ends with its Actor. In a Blueprint's simulated graph, **Delay**, **Delay Until Next Tick** and **Retriggerable
Delay** wait in the match's time.

## Timers

`GetWorldTimerManager()` in simulated code is the match's: a timer set there counts the match's time and is rolled back
with it.

```cpp unreal
UCLASS()
class ATurret : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FTimerHandle Aiming;
	UPROPERTY() int32 Shots = 0;

	ON(Spawned) void Begin() { GetWorldTimerManager().SetTimer(Aiming, this, &ATurret::Shoot, 0.5f, true); }

	void Shoot()
	{
		Shots++;
		if (Shots == 6) GetWorldTimerManager().ClearTimer(Aiming);
	}
};
```

`SetTimerForNextTick`, `PauseTimer`, `UnPauseTimer`, `IsTimerActive` and `GetTimerRemaining` work too, and so do a
Blueprint's **Set Timer by Event** and **Set Timer by Function Name**. A timer calls a method of its own class that takes
nothing; a lambda is refused. `SetLifeSpan(3)` destroys the Actor three seconds of the match later.

## Timelines

A Blueprint's **Timeline** plays in the match when a simulated event is wired to it, so a door is as far open for every player:

1. In your simulated Blueprint's Event Graph, choose **Add Timeline** and draw its tracks as usual.
2. Wire **On Spawned (Simulated)**, or any other simulated event, to its **Play**.
3. Wire its **Update** to what it moves. **Update**, **Finished** and event tracks run in the match.

- For what only the screen shows, like a light's brightness, read the Timeline's tracks in **Event Tick**.
- Leave **AutoPlay** off. A Timeline with it on plays on each machine by itself, and can't change the match.
- **Set Play Rate**, **Set Looping**, **Set New Time** and the rest work on a **Get** of the Timeline.
- C++ has no Timelines in simulated code: keep a time in a variable, and read a [curve](curves.md) at it.
:::

## Who runs code that waits

Every player's machine runs it, with the rest of the match. A player who joins in the middle goes on from where it is:
a countdown they walk into ends for them on the same tick as for everyone.

If you [hide something](visibility.md), code that waits follows the rule of
[commands](commands.md#who-runs-a-command): it runs on each machine whose player can see its object and the parts of
it that the code uses. A player who sees the object only later goes on with it from then.

A value kept in a local variable over a wait goes only to players who may have it. Where it was read from something a
player can't see, their machine doesn't run the rest, and receives what that changes on the objects they can see. To
keep something of another object over a wait, keep the object and read its field after the wait.

:::unity
## Coroutines

A coroutine in your simulated code is written as in any Unity script: an `IEnumerator` method, started with
`StartCoroutine`, that waits with `yield return`. It runs in the match's time too. A tick is one step of the match
([its rate](settings.md#the-tick-rate)).

```csharp unity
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

```csharp unity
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

```csharp unity support
using System.Collections;

public class Target : SimulatedIdentity
{
    public int hp = 20, flashes;

    public void TakeDamage(int amount)
    {
        hp -= amount;
        StartCoroutine(Flash());
    }

    public IEnumerator Flash()
    {
        flashes += 1;
        yield return new WaitForSeconds(0.1f);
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
:::
