<!-- Written by the framework's docs tool from its shared page views.md: edit that page and write it again, not this file. -->

# What only this machine shows

Your simulated code is the match: it runs the same on every machine, rolled back and checked. What a machine shows
(an animation, a sound, a UI panel, particles) is that machine's, and you write it apart from the match. A
class that derives from `SimulatedIdentity` holds both: the match's fields and code, and beside them what this machine shows of it.

```csharp
public struct Damage : IEvent
{
    public int amount;
}

public partial class Knight : SimulatedIdentity
{
    public int hp = 10;
    public Animator animator;
    public AudioSource hitSound;
    public GameObject gameOverPanel;
    public DeathScreen deathScreen;                              // a plain script of yours

    [On<Damage>] void Hurt(Damage d)                             // the match
    {
        hp -= d.amount;
        View(() => animator.SetTrigger("Hit"));                  // this machine, once the tick has run there
        if (hp <= 0) View(verified: true, () => deathScreen.Open());   // ...once the server confirmed the tick
    }

    [On<Damage>, Local] void ShowHurt(Damage d) => hitSound.Play();    // this machine, when it hears the event

    [View] void Show() => gameOverPanel.SetActive(hp <= 0);      // this machine, every frame
}
```

- **`View(() => ...)`**, where the cause is: each machine runs the lambda once, after the tick has run there, as it
  predicts it; with `verified: true`, once the server has confirmed the tick. What the lambda reads of the match is
  copied at the line it stands on, and it changes nothing of the match. It runs once, so what a machine that joins
  later must see goes in a `[View]` method.

- **A method marked `[On<T>, Local]`** hears an event of the match on this machine, as this machine predicted the tick: a rollback
  may take it back, so let it start an effect, not count. A method marked `[On<T>, Local, Verified]` hears it once the server confirmed
  the tick. Network rollback can't take that confirmation back. Playing a [recording](testing.md)
  can deliver the event again.
- **A `[View]` method** runs on this machine every frame, reading the match's fields as this frame has them: a health
  bar, a panel shown while something is true, a model's wobble.
- **A `[Local]` field** is this machine's: never sent, rolled back or checked. Only this machine's code reads and
  writes it.
- **One GameObject shows several entities over a match.** When an entity goes, its object goes to sleep in a pool,
  and the next entity of that prefab wakes it again: `Awake` runs once, `OnEnable` and `OnDisable` each time, and
  `OnDestroy` not at all until the match stops. An instance `[Local]` field keeps its value across frames, even
  when only a `[View]` uses it. After `OnDisable` sees the departing entity, the pool clears the field to its
  type's default before the next entity wakes. For example, `[Local] public List<int> log = new List<int>();`
  becomes `null`. Reusing the object skips both the field initializer and `Awake`. In a `[View]` or
  `[On<Damage>, Local]` handler, use `log ??= new List<int>();` before `log.Add(d.amount);` so each entity
  gets its own list.
- A plain `MonoBehaviour` beside it on the object keeps what the last entity left. Reset it in
  `OnEnable`, and let go of what it made (a material, a mesh, a subscription) in `OnDisable`, which still knows the
  entity that went.
- A class with a `View(...)` is `partial`: each lambda becomes a method of a part of the class made for you. Your IDE
  offers to add the word.
- Inside `View(...)`, call any helper that only shows: `View(() => Flash());` needs no mark on `Flash`. One that changes
  the match is refused there (PCS0543): call it before the `View`. See [Methods with no mark](scripts.md#methods-with-no-mark).

## Show or hide an object

Keep a field of the match that says which object is seen, and set both from it in a `[View]` method:

```csharp
public class Racket : SimulatedIdentity
{
    public bool raised;              // the match's
    public GameObject racketUp;      // two children, one for each pose
    public GameObject racketDown;

    [Command, WithOwnership] public void Lift(bool up) => raised = up;

    [View]
    void ShowPose()                  // this machine, every frame
    {
        racketUp.SetActive(raised);
        racketDown.SetActive(!raised);
    }
}
```

Every frame shows the field as it is now: from this machine's first frame, for a player who joins later, and after a
prediction the server didn't agree with. Code that runs once, when the field changes, misses all three. Keep that for what
plays once, such as a sound.

That goes for `View(() => racketUp.SetActive(raised))`, a `[ViewCall]` method and an `[OnChanged(nameof(raised)), Local]`
one: each runs once.

This only shows and hides. When another object has to feel it (a collider that should stop touching, simulated code that
should stop), it's the match's to change, in your simulated code.

There, call `SetActive` in your simulated code: see [Turning objects off](active.md#show-or-hide-a-child).
The build warns when an object you hide this way has a collider that still touches. If that's what you want, turn off its
`Renderer` instead of the object.

## Motion between ticks is drawn for you

The match runs a fixed number of ticks a second, and the screen draws more frames than that. Each frame, what you read of
the match is already blended between its last two ticks, so you never write that smoothing yourself:

| Where the value is | What a frame sees |
|---|---|
| A simulated object's position, rotation and scale | Blended. After a wrong prediction, position and rotation also ease to the right place |
| A field with a decimal number, a vector of them, a rotation or a color | Blended |
| Such a field inside a struct that is itself a field | Blended |
| A whole number or a vector of them, a bool, an enum or text | The latest tick's value |
| **Anything in a list, an array, a map or a set**, decimal numbers and vectors too | The latest tick's value |

**So a whole number or a bool changes before the object gets there.** On the frame where `grounded` turns true, the character
is still drawn a little above the floor, up to a tick behind. A landing effect placed at the object's position, or a test that
reads both, sees them disagree. Compare the two in simulated code, where they are of the same tick, and keep the answer
in a field.

**What another player spawns is drawn from where it began.** Their input reaches your machine a moment late, so a ball they
kicked has already flown some way when you first hear of it. It still appears where they kicked it, then catches up with
where the match has it, 180 ms at most. It takes the straight way there, so a ball that bounced meanwhile cuts that corner.
To show one where it already is instead, [snap it](spawning.md#teleporting) as it spawns, in the match's early spawned event.

A collection isn't blended because its items come and go: item 3 may be another thing than item 3 of the tick before.
Something that moves and is kept in one is therefore drawn in steps, 30 times a second at 30 ticks.

A [state that is a class](state-machines.md) is blended while it's of the same class. When it changes to another, a frame
sees the new state's own values at once.

**Make each thing that moves a simulated object of its own.** Thrown crates are the usual case. Instead of one list with
every crate's position, spawn a crate for each:

```csharp
public class ThrownCrate : SimulatedIdentity
{
    public Vector3 velocity;

    [Simulate]
    void Fly()
    {
        velocity += Vector3.down * 9.81f * Match.deltaTime;
        transform.localPosition += velocity * Match.deltaTime;   // every frame draws it between two ticks
    }
}
```

[Spawn](spawning.md) one when it's thrown, and visit them all with `FindAll<T>()`. A crate that lies still costs little to
keep. A body of the match's [physics](physics.md) is blended the same way.

- **Keep a position in decimal numbers.** One kept as whole millimeters or whole degrees is shown in steps. The match
  gives every machine the same decimal results, so there's no need to round for that.
- **Keep an angle as a rotation**, or [mark the field](#smooth-corrections-on-a-model-you-place-yourself). A plain number
  going from 359 to 1 is blended through 180.
- **A jump on purpose**, like a teleport or a round starting over, is blended too. `entity.Snap()` shows the new place at once.
- **Collections stay right for what doesn't move**: scores, an inventory, which walls are broken.

## Smooth corrections on a model you place yourself

The simulation already smooths prediction errors on the position and rotation of simulated transforms and physics
bodies. If the engine places the model for you, there's nothing to add. Scale gets ordinary interpolation between ticks.

For a model you place yourself, mark the **match fields** that hold its position and rotation. Suppose your
simulation tracks the tip of a crane. Here's how to place a visual child called Hook at that tip every frame.

```csharp
public class Crane : SimulatedIdentity
{
    [Position] public Vector3 tip;
    [Rotation] public Quaternion turn = Quaternion.identity;
    public Transform hook;

    [View] void Show()
    {
        hook.localPosition = tip;
        hook.localRotation = turn;
    }
}
```

Use a floating-point number or vector for position, and a quaternion or an angle in radians for rotation.
Rotations take the shorter arc. A field's name alone has no effect.

When a prediction is wrong, the match corrects immediately. The next frame keeps the hook where you saw it
and eases out the difference. How long that takes follows the connection: half the error is gone in about 0.7 of the time
your machine runs ahead of the server, so some 25 ms at a ping of 10, and never more than 75 ms. The rest goes at a steady speed, so the hook is where the match has
it after about 2.4 times that, 180 ms at most, unless another one adds to it. New motion still shows up as usual.
Read the marked fields directly each frame. Adding another smoothing step would make the hook lag.
Unmarked floating-point fields still blend between ticks but can jump on a correction.

An object that another player's late input spawned eases the same way, from the values the marked fields had in the tick
that made it.

If you use sharding or a prediction range, a marked 2D or 3D position can also determine where the entity is.
The first eligible position takes priority over the transform. Mark the entity's world position first if you
also track a local offset like the crane tip.

For a teleport, call `entity.Snap()` in the match to clear the error and show the new pose immediately.
A `[Verified]` component or singleton in a view still blends between confirmed ticks. It never picks up the
predicted view's remaining error.

## Make corrections softer or sharper

The **correction smoothing** says how softly an object moves to its right place after a wrong prediction: `1`, the default,
adapts to the player's ping, `2` takes twice as long and `0` jumps at once. It covers everything the simulation smooths and
changes only what this machine shows, so each player can have their own.

```csharp
using PurrNet.Cheetah.Unity;
using UnityEngine;

public class SmoothingOption : MonoBehaviour
{
    // A slider in your options menu calls this
    public void Set(float value) => PurrRunner.current.correctionSmoothing = value;
}
```

The value it starts with is **Correction Smoothing** on the `PurrRunner`, under **Advanced Settings**.

## Reacting when a field changes

To run code when a simulated field changes, bind a field-change handler instead of polling the previous value. It runs in the match, or on this machine when it hears the change.

```csharp
public partial class Forge : SimulatedIdentity
{
    public float heat;
    public int transitions;
    public AudioSource overheatSound;

    [OnChanged(nameof(heat))]
    void OnHeatChanged(float oldHeat, float newHeat)
    {
        if (newHeat > oldHeat) transitions++;
    }

    [OnChanged(nameof(heat)), Local, Verified]
    void OnHeatVerified(float oldHeat, float newHeat)
    {
        if (newHeat >= 100f && oldHeat < 100f) overheatSound.Play();
    }
}
```

A field-change handler accepts `()`, `(newValue)`, or `(oldValue, newValue)` matching the watched field's type (numbers, booleans, enums, vectors, rotations, colors, entities, or plain structs).

The field can also be an object of your own class, such as a [state](state-machines.md#showing-the-state).

The analyzer checks the field's name and the handler's signature as you type.

### Watching a static field

A static field of a simulated class is one value for the whole match. A static `[OnChanged]` method watches it, with
the same three signatures:

```csharp
public class Convoy : SimulatedIdentity
{
    public static int scrap;          // the match's: every machine has the same
    [Local] public static int shown;  // this machine's own

    [OnChanged(nameof(scrap))]
    static void ScrapMatch(int now)
    {
        if (now >= 10) scrap = 0;
    }

    [OnChanged(nameof(scrap)), Local]
    static void ScrapHere(int now) => shown = now;
}
```

- The method is static exactly where the field is: a mix is an error that says which to change (PCS0555).
- **An instance `[OnChanged, Local]` method is this machine's C#**, on the object that shows the entity: it reaches
  Unity's objects or plain C# (an `Animator`, an `AudioSource`, a UI panel, a plain script).
- **A static `[OnChanged, Local]` method has no object**, so it is compiled with the simulation's code and reaches none
  of them (PCS0510). It changes `[Local]` static fields, as above. For a sound, a HUD or a log, read the static field in
  a `[View]` method.

## A line left in the match

In the match's code, a line that reaches Unity's objects or plain C# (an `Animator`, an `AudioSource`, a UI panel, a plain script) is refused at its line.

The error (PCS0548) says where it goes:

```csharp
[On<Damage>] void Hurt(Damage d)
{
    hp -= d.amount;
    animator.SetTrigger("Hit");   // error: wrap it where it is, View(() => animator.SetTrigger("Hit"));
}                                 // or write it in an [On<Damage>, Local] method that hears Damage, or in a [View]
```

Your IDE's fix wraps it where it stands, and **Make Simulated** wraps such lines when it ports a script (see
[Making your scripts simulated](porting.md)). An effect, an `Instantiate` of particles or a sound, is written the
same way (see [Effects](effects.md)). A wrapped line runs once: one that should always match a field
(`bar.value = hp;`) goes in a `[View]` method instead (see [Show or hide an object](#show-or-hide-an-object)).

## A View with a name

A method marked `[ViewCall]` is a View you call: where the match's code calls it, the call is a `View(() => ...)` around that
call. Write it for an effect several places start, or one with more than a line to it.

- Its body is this machine's, as a View's lambda is: it reaches Unity's objects or plain C# (an `Animator`, an `AudioSource`, a UI panel, a plain script) and changes nothing of the match.
- Its arguments are worked out in the match, at the call, and handed to it: numbers, bools, text, enums and vectors.
  A parameter's default is sent where the call leaves it out.
- Called on another class that derives from `SimulatedIdentity`'s object, it runs on that object, on each machine that shows it.
- A static one needs no object: call it from any of the match's code.
- `[ViewCall, Verified]` waits until the server has confirmed the tick, at every call.
- Called from this machine's own code (a `[View]` method, a method marked `[On<T>, Local]`, a View's lambda), it is a plain call.
- It returns nothing.

Its class is `partial`, and a class of static ones `static partial`. A class that derives from `SimulatedIdentity`'s object isn't an argument
it takes: call the method on that object (`rival.Cheer(0.5f)`), or pass the values of it the method needs.

```csharp
public struct Damage : IEvent
{
    public int amount;
}

public partial class Knight : SimulatedIdentity
{
    public int hp = 10;
    public string title = "Knight";
    public Knight rival;
    public Animator animator;
    public AudioSource cheer;
    public DeathScreen deathScreen;

    [ViewCall] void PlayHit(int amount) => animator.SetTrigger(amount > 3 ? "Stagger" : "Hit");
    [ViewCall] public void Cheer(float loud) => cheer.PlayOneShot(cheer.clip, loud);
    [ViewCall, Verified] void PlayDeath() => deathScreen.Open();      // once the server confirmed the tick

    [On<Damage>] void Hurt(Damage d)                                  // the match
    {
        hp -= d.amount;
        PlayHit(d.amount);                          // a View: this knight's object, on each machine
        if (rival != null) rival.Cheer(0.5f);       // ...the other knight's object
        Scoreboard.Flash(title, hp);                // ...no object
        if (hp <= 0) PlayDeath();
    }
}

public static partial class Scoreboard
{
    [ViewCall] public static void Flash(string who, int hp) => Debug.Log(who + " at " + hp);
}
```

## Static views

A static view runs once per matching entity each frame. All its component parameters come from the same
entity. If one is missing, the view skips that entity. The class containing the method adds no filter.
Keep simulation changes in ticks, commands or simulated events.

`[View] static void Show(Knight knight, PurrRigidbody body)` receives each shown knight with a body.
You can also take just `PurrRigidbody body` to see every shown body.

## What a View is handed

What the lambda reads of the match is handed to it: numbers, bools, enums, vectors, rotations and colors, and an
entity. A line inside the lambda that changes the match is an error; one that calls the match's code says to work its
value out on the line before.

Text and a `char` are handed too, as the line had them.

Your `ScriptableObject` assets are handed too.

## Native views and parallel `[Local]` loops (`[View, Native]`)

A plain `[View]` method runs in C# on the main thread. Mark a static view `[View, Native]` to compile it into the native frame loop, where it reads the match and updates `[Local]` fields on threads with zero per-entity C# overhead:

```csharp
[View, Native]
static void Fade(Query<FighterRow> fighters)
{
    foreach (ref var f in fighters.Parallel())
        f.fighter.flash = Mathf.Max(0, f.fighter.flash - 0.1f);

    Parallel.ForEach(fighters, (ref FighterRow f) =>
    {
        f.fighter.flash = Mathf.Max(0, f.fighter.flash - 0.1f);
    });
}
```

In `[Simulate]`, `Query<TRow>` rows are read-only. Per-entity `[Simulate]` methods (or static methods taking `ref TComponent`) already run in parallel across entities automatically.

## What a view doesn't do

A view shows; it doesn't move, switch off or make what the match holds.

This machine's code that moves a simulated object, turns one off or makes one is an error: move or turn a child that
only shows (a model with nothing simulated on it), or do it in the match's code.

That is moving a simulated object, turning one off, switching a simulated script off or instantiating a simulated
prefab in a `[View]`, an `[On<T>, Local]` or a `View(...)`. A child that only shows has no simulated script,
`PurrRigidbody` or collider.

In a plain `Update`, or a click's method, moving a simulated object or spawning a simulated prefab is a warning
(PCS0948): it happens on this machine only, and the match never sees it. Do it in a `[Simulate]`, `[On<T>]` or
`[Command]` method. A copy that only shows, such as a preview of where a crate would go, is fine: keep it in a field.

## Still taken out for you

Until they are decided, two kinds of line stay where you wrote them and are taken out of the match for you: a raise of
a C# event, a delegate or a `UnityEvent` (`OnChanged?.Invoke(hp)`), whose plain C# listeners hear it on each machine
once the tick has run (see [C# events between scripts](events.md)); and an `Instantiate` whose field the
Inspector decides (see [Effects](effects.md)).
