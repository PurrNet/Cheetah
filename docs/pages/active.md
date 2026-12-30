---
title: Turning objects off
engines: [unity, godot, godot-csharp]
---

:::godot godot-csharp
Set a node's `process_mode` (`ProcessMode` in C#) in your simulated code, as you would in Godot. The node goes off on every machine: it stays,
with every value it has, and its simulated code doesn't run until it is on again. The mode is the match's: it is rolled
back and replayed with the match, like any field.

```gdscript godot file=lamp.gd
class_name Lamp
extends SimulatedIdentity

@export var partner: Lamp
var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 30:
		process_mode = Node.PROCESS_MODE_DISABLED           # this node
	if ticks == 60 and not partner.can_process():
		partner.process_mode = Node.PROCESS_MODE_INHERIT    # another, on again
```

```csharp godot-csharp file=Lamp.cs
public partial class Lamp : SimulatedIdentity
{
    [Export] public Lamp Partner;
    public int Ticks;

    [Simulate]
    void Step()
    {
        Ticks++;
        if (Ticks == 30)
            ProcessMode = ProcessModeEnum.Disabled;             // this node
        if (Ticks == 60 && !Partner.CanProcess())
            Partner.ProcessMode = ProcessModeEnum.Inherit;      // another, on again
    }
}
```

`set_deferred("process_mode", ...)` does the same. A node that turned itself off can't turn itself on: its ticks don't
run. Have another node do it.

While a node is off:

- its ticks don't run, and neither do those of the nodes under it. One under it set to Always keeps running,
  as in Godot;
- its events and commands still arrive, other nodes can still call its functions and read its fields, and
  `Simulated.find_all` (`FindAll` in C#) still finds it;
- it is still drawn, as in Godot. To hide it, set `visible` in a [view](views.md).

**It takes effect at the end of the tick.** `process_mode` reads as what you set at once, while `can_process()`
(`CanProcess()` in C#) changes in the next tick.

If only this machine should see something go, use `visible` in a view and leave `process_mode` alone. Setting
`process_mode` in a view or in plain code turns the node off on that machine only.

## Physics

A body that is off, or under a node that is off, leaves the physics: nothing touches it and it doesn't fall. On again, it
is where it was. A 3D body goes on at the speed it had, and a 2D body starts still, unless your code pushes it or sets its
velocity in the tick that turns it on. To keep a body solid while its node is off, set its **Disable Mode** in the Inspector
to anything but Remove.

A `RayCast3D` or `RayCast2D` that is off stops looking and keeps what it last met.

## Nodes saved off

A node you save with **Process > Mode** on Disabled starts off, and so does everything under it, until your code turns it
on. That works for a scene's root too.

## A pool

Turn a node off before you add it, and it never runs a tick:

```gdscript godot file=shot.gd
class_name Shot
extends SimulatedIdentity

var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 60:
		ticks = 0
		process_mode = Node.PROCESS_MODE_DISABLED   # back in the pool
```

```csharp godot-csharp file=Shot.cs
public partial class Shot : SimulatedIdentity
{
    public int Ticks;

    [Simulate]
    void Step()
    {
        Ticks++;
        if (Ticks == 60)
        {
            Ticks = 0;
            ProcessMode = ProcessModeEnum.Disabled;   // back in the pool
        }
    }
}
```

```tscn godot support file=shot.tscn
[gd_scene format=3]

[ext_resource type="Script" path="res://shot.gd" id="1"]

[node name="Shot" type="Node3D"]
script = ExtResource("1")
```

```tscn godot support file=main.tscn
[gd_scene format=3]

[ext_resource type="Script" path="res://shooter.gd" id="1"]
[ext_resource type="PackedScene" path="res://shot.tscn" id="2"]

[node name="Main" type="Node3D"]

[node name="Shooter" type="Node3D" parent="."]
script = ExtResource("1")
shot = ExtResource("2")
```

The shooter fills the pool in its first ten ticks, then turns on one that is off every 20 ticks:

```gdscript godot file=shooter.gd
class_name Shooter
extends SimulatedIdentity

@export var shot: PackedScene
var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks <= 10:
		var made := shot.instantiate() as Shot
		made.process_mode = Node.PROCESS_MODE_DISABLED
		get_parent().add_child(made)
	elif ticks % 20 == 0:
		for one: Shot in Simulated.find_all(Shot):
			if one.process_mode == Node.PROCESS_MODE_DISABLED:
				one.process_mode = Node.PROCESS_MODE_INHERIT
				break
```

```csharp godot-csharp file=Shooter.cs
public partial class Shooter : SimulatedIdentity
{
    [Export] public PackedScene Shot;
    public int Ticks;

    [Simulate]
    void Step()
    {
        Ticks++;
        if (Ticks <= 10)
        {
            var made = Shot.Instantiate<Shot>();
            made.ProcessMode = ProcessModeEnum.Disabled;
            GetParent().AddChild(made);
        }
        else if (Ticks % 20 == 0)
        {
            foreach (var one in Match.FindAll<Shot>())
            {
                if (one.ProcessMode == ProcessModeEnum.Disabled)
                {
                    one.ProcessMode = ProcessModeEnum.Inherit;
                    break;
                }
            }
        }
    }
}
```

## What isn't carried

- `PROCESS_MODE_WHEN_PAUSED` is refused (PGD0131; PGC0014 in C#): pausing the tree doesn't pause the match.
- A `SimulatedComponent` has no `process_mode` of its own: set it on the node it is under (PGD0131; PGC0014 in C#).
- A physics body your code adds under a node that is off isn't turned off with it. Set the body's own `process_mode`.
:::

:::unity
`gameObject.SetActive(false)` in your simulated code turns the object off as Unity does, on every machine: the
object stays, with every value it has, and none of its `[Simulate]` or `[View]` methods run until it is on
again. Unity's own object is off too, so it is not drawn and its plain scripts' `Update` isn't called. The state is the
match's: it is rolled back and replayed with the match, kept in a snapshot and checked every tick, like any field. A
tick is one step of the match ([its rate](settings.md#the-tick-rate)).

A script can be turned off on its own too, with `enabled = false`, as in Unity (see "Turning a script off").

This page says what is taken, what is refused and what to write instead, where the simulation behaves differently
from Unity, and what isn't carried yet (see "Not yet"). It starts with the case that needs none of this: a child you
only show or hide.

## Show or hide a child

Two poses of a racket, a lamp, a panel: if only players see it, it isn't the match's to turn off. Keep a field that says
which one is seen, and call `SetActive` in a `[View]` method:

```csharp unity
public class Racket : SimulatedIdentity
{
    public bool raised;              // the match's, changed in your simulated code
    public GameObject racketUp;      // two children of the prefab, one for each pose
    public GameObject racketDown;

    [Simulate]
    void Swing()
    {
        if (Input.GetKeyDown(KeyCode.Mouse0)) raised = !raised;
    }

    [View]
    void ShowPose()
    {
        racketUp.SetActive(raised);
        racketDown.SetActive(!raised);
    }
}
```

The `[View]` runs on each machine every frame, so the pose is right from the first frame and for a player who joins later.
An `[OnChanged(nameof(raised)), Local]` method runs only when the field changes: use it for a sound, not for the pose (see
[What only this machine shows](views.md#show-or-hide-an-object)).

**It's the match's when another object has to feel it**: the child has a collider that should stop touching, or
`[Simulate]` methods that should stop. A `[View]` would only hide it, and its collider would still touch, so the build
warns when a field a `[View]` turns off holds an object with a collider. Make the same calls in your simulated code:

```csharp unity
public class SolidRacket : SimulatedIdentity
{
    public bool raised;
    public GameObject poseUp;        // two children, each with a collider
    public GameObject poseDown;

    [On<Events.Spawned>] void Begin() => TurnPoses();
    [OnChanged(nameof(raised))] void OnRaised() => TurnPoses();

    void TurnPoses()
    {
        poseUp.SetActive(raised);
        poseDown.SetActive(!raised);
    }
}
```

The poses need no script. The one that is off isn't drawn and touches nothing, also where its collider is part of a
`PurrRigidbody` above it. The rest of this page is about objects the match turns off.

## Turning one off and on

```csharp unity
public class Lamp : SimulatedIdentity
{
    public int ticks;
    public Lamp partner;

    [Simulate]
    void OnTick()
    {
        ticks += 1;
        if (ticks == 30) gameObject.SetActive(false);         // this object
        if (ticks == 60) partner.gameObject.SetActive(true);  // another, through a reference
    }
}
```

`SetActive` works on the object's own `gameObject`, on another simulated object's (`partner.gameObject`, `GetComponent`
of one), and on what is in a `GameObject` field, or in an array or a list of them. `SetActive(true)` puts the object
back as it was left: every field as it is.

The line can be in any method your simulated code calls: one of the script's own, one of another simulated object's, or a
static helper or extension method:

```csharp unity
public static class Turns
{
    public static void Hide(this GameObject obj) => obj.SetActive(false);
}
```

Called from a simulated method, both of these turn the lamp for every machine:

```csharp unity
public class Fuse : SimulatedIdentity
{
    public Lamp lamp;
    public int ticks;

    [Simulate]
    void OnTick()
    {
        ticks += 1;
        if (ticks == 30) lamp.gameObject.Hide();
        if (ticks == 60) Relight();
    }

    void Relight() => lamp.gameObject.SetActive(true);
}
```

The object can be a `GameObject`, a `Transform` or its simulated class (`public Lamp lamp;`), in a field, a local, a struct
of yours and as a helper's parameter. You can set one to another, pick one of two, look for one in a list, move it and ask
whether it is on, as in Unity:

```csharp unity
public class Rack : SimulatedIdentity
{
    public GameObject up, down;
    public GameObject shown;
    public bool raised;

    [Simulate]
    void OnTick()
    {
        shown = raised ? up : down;
        if (shown == null || shown.activeSelf) return;
        shown.SetActive(true);
    }
}
```

A parameter that can be any `Component` or `MonoBehaviour` is refused (PCS0510). So is a helper that also uses what only
Unity has, such as a `Renderer`: put that in a method of its own and call it in a `View`.

While an object is off:

- its `[Simulate]` and `[View]` methods don't run;
- other objects still read and write its fields through references, and call its methods, which run, as in Unity;
- a message sent to it (`[On<T>]`) and a player's command to it still run: they are calls of its methods;
- Unity's object is off on every machine.

## An object's moments as it turns

Your `[On<T>]` methods of an object's moments run as Unity runs its messages when an object turns: `Events.EarlySpawned` as
Unity's `Awake`, `Events.Enabled` as its `OnEnable`, `Events.Spawned` as its `Start`, `Events.Disabled` as its `OnDisable` and `Events.Destroyed`
as its `OnDestroy`.

- **Off**: `Disabled` comes, and every coroutine its scripts started stops, as `StopAllCoroutines` would. A call
  `Invoke` or `InvokeRepeating` put off still runs later, as in Unity.
- **On**: `Enabled` comes. An object that was never on (saved off in a scene or a prefab, or made off) gets
  `EarlySpawned`, `Enabled` and then `Spawned` the first time it comes on, and none of them before.
- **Destroyed**: `Disabled` comes only if the object was on, and `Destroyed` only if it was ever woken.

```csharp unity
using System.Collections;

public class Torch : SimulatedIdentity
{
    public int lit, doused, flickers;

    [On<Events.Enabled>] void OnEnabled() => lit += 1;
    [On<Events.Disabled>] void OnDisabled() => doused += 1;
    [On<Events.Spawned>] void OnSpawned() => StartCoroutine(Flicker());   // stops while the torch is off, as Unity's does

    IEnumerator Flicker()
    {
        while (true) { flickers += 1; yield return new WaitForSeconds(0.5f); }
    }
}
```

Turning an object off and on in one tick runs `OnDisabled` and then `OnEnabled`, each once. Turning off an object that
is already off runs nothing.

## Asking whether one is on

`activeSelf` and `activeInHierarchy` read the match's state, of the object's own `gameObject` or another's:

```csharp unity fragment
if (!partner.gameObject.activeSelf) waited += 1;
```

## Turning a script off

`enabled = false` turns one script off, its own or another simulated object's, as in Unity:

```csharp unity
public class Switch : SimulatedIdentity
{
    public Torch torch;
    public int ticks;

    [Simulate]
    void OnTick()
    {
        ticks += 1;
        if (ticks == 30) torch.enabled = false;            // another script, through a reference
        if (ticks == 60) GetComponent<Torch>().enabled = true;
        if (!torch.enabled) Debug.Log("dark");             // reading it
    }
}
```

While a script is off:

- its `[Simulate]` and `[View]` methods don't run; its object's other scripts go on;
- turning it off sends it `Disabled`, and on again `Enabled`;
- its coroutines and its `Invoke`s go on, its `[On<T>]` messages and commands still reach it, and other objects still
  read its fields and call its methods, as in Unity;
- `EarlySpawned` has come if its object is on; `Spawned` waits until it is first enabled, and then comes once.

`isActiveAndEnabled` is the two together: the object is on and the script is enabled.

Writing `enabled` is a statement of its own, as `SetActive` is: `torch.enabled = !torch.enabled;` works, and so does
`torch.enabled = ticks < 30;`, but `enabled ^= true;` and `was = torch.enabled = false;` are refused (PCS0510) with the
line to write instead. A class and the classes derived from it have one `enabled` between them: an object has one
script of each such family.

## Scripts saved disabled

A simulated script you saved disabled in the Inspector is in the match, off, with every value it has, until your code
enables it. That needs the code to say that class's `enabled` somewhere: where no line reads or writes it, nothing could
keep the script off, so it runs, on, and the build warns, naming the object and the line that would keep it off until
then.

## Searches

As in Unity, the searches leave objects that are off out: `FindObjectsOfType<T>()`, `FindObjectsByType<T>(...)`,
`FindFirstObjectByType<T>()`, `FindAnyObjectByType<T>()`, `FindAll<T>()` and the tag searches. The forms that ask for
them find them too: `FindObjectsOfType<T>(true)` and `FindObjectsInactive.Include`.

Whether a search takes in what is off has to be known when the code is compiled, in every project. `FindObjectsOfType<T>(includeOff)` with
a variable is refused (PCS0538): write `true` or `FindObjectsInactive.Include`, or two searches under an `if`.

## Objects under others

Turning an object off turns off everything under it, as in Unity: each keeps its own `activeSelf`, and
`activeInHierarchy` is false for all of them. Each that was on hears `Disabled`, as Unity's hear `OnDisable`: what is
under an object before the object itself, in the hierarchy's order, so the object you turned off hears it last. Its
`[Simulate]` and `[View]` methods stop and its body leaves the physics. One already off by its own flag, and
what is under it, hears nothing.

Turning it on again turns on each under it whose own flag, and every flag between it and the object, is on: each
hears `Enabled` (and `EarlySpawned` before it, and `Spawned` after, if it was never on), the object first and then
what is under it. One you turn on by itself under an object that is off stays off, and comes on with that object.

```csharp unity
public class Door : SimulatedIdentity
{
    public Transform hinge;     // the door's panel and handle are under it
    public Transform shelf;     // saved off in the scene
    public Transform crate;
    public int ticks;

    [Simulate]
    void OnTick()
    {
        ticks += 1;
        if (ticks == 30) hinge.gameObject.SetActive(false);   // the panel and handle go off too
        if (ticks == 60) crate.SetParent(shelf);               // off while the shelf is
        if (ticks == 90) shelf.gameObject.SetActive(true);    // the shelf on, and the crate with it
    }
}
```

Moving an object with `SetParent` (or `transform.parent = ...`) under an object that is off turns it off, with its
`Disabled`; moving it out from under one turns it on again. `DetachChildren` and `Instantiate` with a parent do the
same. A turn and a move in one tick apply in the order your code ran them, as Unity's do.

## Objects saved off

An object you saved off in a scene or a prefab is in the match, off, with every value the Inspector gave it, and comes
on when your code turns it on.

In a game whose code never turns objects off or asks whether they are, an object saved off is left out of the match,
unless a simulated field (or a `UnityEvent` listener the simulation calls) is set to it. Then it is in the match, off,
with what is on under it: other objects read its fields and its place, and call its methods.

```csharp unity
public class Barracks : SimulatedIdentity
{
    public Transform rally;      // an inactive empty object: its place is read all the same
    public int soldiersAt;

    [Simulate]
    void OnTick() => soldiersAt = (int)rally.position.x;
}
```

## Physics

An object you turn off leaves the physics world with its `PurrRigidbody` (or `PurrRigidbody2D`) and colliders, as
Unity's does: nothing hits it, it doesn't fall, and a body sent to a place (`MovePosition`, `MoveRotation`) doesn't
move, the place forgotten. `FindObjectsOfType<PurrRigidbody>()` leaves it out, as Unity's does, and
`FindObjectsOfType<PurrRigidbody>(true)` finds it. Turned on, it is back where it was:

- **3D**: it keeps its speeds while off and comes back moving with them, or with what your code set while it was off.
  Neither it nor what it touched hears `OnCollisionExit` or `OnTriggerExit` as it goes off, as in Unity.
- **2D**: it comes back still. Both it and what it touched hear `OnCollisionExit2D` and `OnTriggerExit2D` as it goes
  off, as in Unity (`Physics2D.callbacksOnDisable`).

Both hear the enter again as it comes back touching. An object saved off in a scene or prefab is out of the physics until
your code turns it on.

Turn an object on and push it in the same method (`shot.SetActive(true);`, then `AddForce` or a velocity on its body), and
it comes back with that push. A push on an object that stays off does nothing.

A child with a collider and no `PurrRigidbody` of its own is part of the body above it. Turned off, or under an object
turned off, its collider is out of that body until it is on again, and the body goes on without it.

## A pool

A pool that fills itself works as in Unity:

```csharp unity fragment
var made = Instantiate(shotPrefab);
made.SetActive(false);
var shot = made.GetComponent<Shot>();
if (shot != null) shot.speed = 5;
pool.Add(shot);
```

Each object hears `EarlySpawned` and `Enabled` as it is made and `Disabled` as it is turned off, and its `Spawned` waits
until you first turn it on. What the lines after the `Instantiate` set (here `speed`) is what it is made with, the
`SetActive(false)` among them or not.

**`activeSelf` changes at the end of the tick.** Two requests in the same tick can
both pick the same inactive shot. Give `Shot` a simulated field `public bool reserved;` and claim it before turning it on:

```csharp unity fragment
foreach (var shot in pool)
{
    if (shot.reserved || shot.gameObject.activeSelf) continue;
    shot.reserved = true;
    shot.gameObject.SetActive(true);
    break;
}
```

When returning the shot, set `shot.reserved = false;` alongside `shot.gameObject.SetActive(false);`. An active
shot still reads as active for the rest of that tick.

A method that takes the object back works too:

```csharp unity fragment
public void Return(GameObject obj)
{
    if (!obj.activeSelf) return;
    obj.SetActive(false);
}
```

`obj` is the simulation's object where every call hands it one: `Return(pool[i])`, `Return(shot.gameObject)`, what
`Instantiate` made. Where a call hands it one of Unity's own objects (one your code asks Unity's own things of, such as
its `Light`), `obj` is Unity's object, and the error at `obj.activeSelf` names that call. A `Transform` or a simulated
script handed in (`Hide(shot.transform)`, `Mute(shot)`) is the simulation's object always.

A lambda that a list's own `ForEach` or search, or LINQ, hands each object of a list the simulation keeps is handed the
simulation's objects, as a `foreach` over it is: `pool.ForEach(o => o.SetActive(false))`, `pool.Count(o =>
o.activeSelf)`, and `pool.Find(o => !o.activeSelf)`, whose answer is one of them (or `null`). So are `Where`, `OrderBy`
and the other steps that only pick or order them, `Union`, `Except` and `Intersect` of two such lists, a `Select` that
gives the objects (`shots.Select(s => s.gameObject)`), and `Zip` and `Join`, whose lambdas are handed the objects of
each list (`pool.Zip(shots, (o, s) => o.activeSelf && s != null)`).

## Where it behaves differently from Unity

- **A turn happens at the end of the tick**, as `Destroy` does: Unity's is at once. So after
  `SetActive(false)`, `activeSelf` still reads `true` in the rest of that tick, and another object's `[Simulate]` method
  later in the same tick still runs for it. From the next tick it is off everywhere.
- **`SetActive` is a statement of its own** (`x.SetActive(false);`), not part of a longer expression.
- **Not in a `[View]` method**: a view shows the match and changes nothing of it, and an object turned off is off on
  every machine. Turn it off in a `[Simulate]` method, an `[On<T>]` method or a `[Command]`. The same goes for `enabled`,
  and for a method the view calls that turns one.
- **Not in plain C#**: a `SetActive` in Unity's `Update`, in a method no simulated code calls, or in a script that
  isn't simulated turns the object on that machine only, until the match next updates it. The build warns of it
  (PCS0944) where it can tell that the object is simulated: call it from a `[Simulate]`, `[On<T>]` or `[Command]`
  method. An object that only shows, such as a UI panel, is yours to turn there. So are a prefab and a copy your plain
  C# made of one, which aren't in the match.
- **A script turned off is turned at the end of the tick too**: `enabled` reads `true` for the rest of that tick.
- **A `Spawned` already on its way still comes**: an object turned off, or a script disabled, in the tick it was made
  still gets its `Spawned` (and a script that disables itself as it hears `EarlySpawned` gets `Enabled` and `Spawned`
  that tick). Unity's gets neither `OnEnable` nor `Start`.
- **Unity's own script follows `enabled`**: in the frame that shows the turn, Unity's script is disabled or enabled as
  the match has it, so its `[View]` methods and its plain `Update` stop and go on with it. Plain C# that
  turns it turns it on this machine alone, until the match next does.
- **One object's scripts hear a turn in the order their classes are written**, not the order of the scripts on the
  object.
- **An object turned off in its `Update` still runs its own `LateUpdate` that tick**, as the turn is at the end of the
  tick.
- **With 2D physics, the exit and the enter come a tick later than Unity's.**
- **A pooled object's `Spawned` waits only where the `SetActive(false)` surely runs in the same block as its
  `Instantiate`**, with nothing between them but the lines that set it and keep it in a list (`pool.Add(b);`): turned
  off under an `if`, in another block, or after a line that hands it to a method, it gets its `Spawned` as it is made.
- **A child destroyed in the tick its parent is turned off**, before or after: the child hears its `Disabled` and
  `Destroyed` as your code destroys it, and the parent its `Disabled` after. Unity's child is still there until the
  frame ends: it hears its `OnDisable` as the parent goes off, before the parent's, and its `OnDestroy` at the frame's
  end.
- **An object made under one that is off** (`Instantiate(prefab, parent)` with the parent off) hears `EarlySpawned`
  and `Enabled` as it is made, then `Disabled`; its `Spawned` waits until it is on. Unity's hears nothing until it
  comes on.
- **A parent changed by your own C** (an `extern` function) doesn't turn what it moves: change parents in C#.
- **A list a class keeps of itself** (a static list it adds to as it hears `Enabled` and removes from at `Disabled`, or
  in a plain `OnEnable` and `OnDisable`) is the objects that are on, which is Unity's for that idiom. One kept at
  `EarlySpawned` and `Destroyed` would have the objects that are off too in Unity and doesn't here, and neither leaves
  out a script that is disabled.

## Unity's own objects

A `GameObject` field that only a `View` turns (a UI panel: `View(() => gameOver.SetActive(true));`, or a `[View]`) is
Unity's object, not the match's: the line runs on each machine (see [What only this machine shows](views.md)), and turns
off nothing of the match. Don't point such a field at a simulated object: its object follows the match, and comes back on
the next frame.

A `SetActive` in your simulated code outside a `View` makes what is in the field the match's, a UI panel too: it is then
off or on for every player. For a panel only one player should see, use a `View`.

The same goes for a field your simulated code sets to one of the match's objects, moves, or sets the `layer` or `tag` of.
One it only asks `activeSelf` of, while a `View` or a plain script turns it, stays Unity's: each machine may have its own
answer, so the match can't use it.

What else a line asks of a field (its `Renderer`, its `AudioSource`, its `name`) is Unity's, and in a simulated method it
goes in a `View` (PCS0548).

## Not yet

- `Instantiate` of a prefab saved off is made off and waits for your code to turn it on, but no test runs one yet.
- One assembly turning off another assembly's objects: put the code that turns objects off in the same assembly as
  their classes.
:::
