<!-- Written by the framework's docs tool from its shared page views.md: edit that page and write it again, not this file. -->

# What only this machine shows

Your simulated code is the match: it runs the same on every machine, rolled back and checked. What a machine shows
(an animation, a sound, a UI panel, particles) is that machine's, and you write it apart from the match. A
class that derives from `SimulatedIdentity` (or one of the simulated Godot body base classes) holds both: the match's fields and code, and beside them what this machine shows of it.

```csharp
public struct Damage : IEvent
{
    public int Amount;
}

public partial class Knight : SimulatedIdentity
{
    public int Hp = 10;
    [Export] public AnimationPlayer Animator;
    [Export] public AudioStreamPlayer3D HitSound;
    [Export] public Control GameOverPanel;
    [Export] public DeathScreen DeathScreen;                     // a plain Godot script of yours

    [On<Damage>] void Hurt(Damage d)                             // the match
    {
        Hp -= d.Amount;
        View(() => Animator.Play("hit"));                        // this machine, once the tick has run there
        if (Hp <= 0) View(verified: true, () => DeathScreen.Open());   // ...once the server confirmed the tick
    }

    [On<Damage>, Local] void ShowHurt(Damage d) => HitSound.Play();    // this machine, when it hears the event

    [View] void UpdateGameOver() => GameOverPanel.Visible = Hp <= 0;       // this machine, every frame
}
```

- **`View(() => ...)`**, where the cause is: each machine runs the lambda once, after the tick has run there, as it
  predicts it; with `verified: true`, once the server has confirmed the tick. What the lambda reads of the match is
  copied at the line it stands on, and it changes nothing of the match. It runs once, so what a machine that joins
  later must see goes in a `[View]` method (or unmarked `_Process`).

- **A method marked `[On<T>, Local]`** hears an event of the match on this machine, as this machine predicted the tick: a rollback
  may take it back, so let it start an effect, not count. A method marked `[On<T>, Local, Verified]` hears it once the server confirmed
  the tick. Network rollback can't take that confirmation back. Playing a [recording](testing.md)
  can deliver the event again.
- **A `[View]` method (or unmarked `_Process`)** runs on this machine every frame, reading the match's fields as this frame has them: a health
  bar, a panel shown while something is true, a model's wobble.
- **A `[Local]` field** is this machine's: never sent, rolled back or checked. Only this machine's code reads and
  writes it.
- A class with a `View(...)` is `partial`: each lambda becomes a method of a part of the class made for you. Your IDE
  offers to add the word.
- Inside `View(...)`, call any helper that only shows: `View(() => Flash());` needs no mark on `Flash`. One that changes
  the match is refused there (PCS0543): call it before the `View`. See [Methods with no mark](scripts.md#methods-with-no-mark).

## Show or hide an object

Keep a field of the match that says which object is seen, and set both from it in a `[View]` method (or unmarked `_Process`):

```csharp
public partial class Racket : SimulatedIdentity
{
    public bool Raised;                  // the match's
    [Export] public Node3D RacketUp;     // two children, one for each pose
    [Export] public Node3D RacketDown;

    [Command, WithOwnership] public void Lift(bool up) => Raised = up;

    [View]
    void ShowPose()                      // this machine, every frame
    {
        RacketUp.Visible = Raised;
        RacketDown.Visible = !Raised;
    }
}
```

Every frame shows the field as it is now: from this machine's first frame, for a player who joins later, and after a
prediction the server didn't agree with. Code that runs once, when the field changes, misses all three. Keep that for what
plays once, such as a sound.

This only shows and hides. When another object has to feel it (a collider that should stop touching, simulated code that
should stop), it's the match's to change, in your simulated code.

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
public partial class ThrownCrate : SimulatedIdentity
{
    public Vector3 Velocity;

    [Simulate]
    void Fly()
    {
        Velocity += Vector3.Down * 9.81f * Match.DeltaTime;
        Position += Velocity * Match.DeltaTime;              // every frame draws it between two ticks
    }
}
```

[Spawn](spawning.md) one when it's thrown, and visit them all with `FindAll<T>()`. A crate that lies still costs little to
keep. A body of the match's [physics](physics.md) is blended the same way.

- **Keep a position in decimal numbers.** One kept as whole millimeters or whole degrees is shown in steps. The match
  gives every machine the same decimal results, so there's no need to round for that.
- **Keep an angle as a rotation**, or [mark the field](#smooth-corrections-on-a-model-you-place-yourself). A plain number
  going from 359 to 1 is blended through 180.
- **A jump on purpose**, like a teleport or a round starting over, is blended too. `Entity.Snap()` shows the new place at once.
- **Collections stay right for what doesn't move**: scores, an inventory, which walls are broken.

## Smooth corrections on a model you place yourself

The simulation already smooths prediction errors on the position and rotation of simulated transforms and physics
bodies. If the engine places the model for you, there's nothing to add. Scale gets ordinary interpolation between ticks.

For a model you place yourself, mark the **match fields** that hold its position and rotation. Suppose your
simulation tracks the tip of a crane. Here's how to place a visual child called Hook at that tip every frame.

```csharp
public partial class Crane : SimulatedIdentity
{
    [Position] public Vector3 Tip;
    [Rotation] public Quaternion Turn = Quaternion.Identity;
    [Export] public Node3D Hook;

    [View] void UpdateHook()
    {
        Hook.Position = Tip;
        Hook.Quaternion = Turn;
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

For a teleport, call `Entity.Snap()` in the match to clear the error and show the new pose immediately.

## Make corrections softer or sharper

The **correction smoothing** says how softly an object moves to its right place after a wrong prediction: `1`, the default,
adapts to the player's ping, `2` takes twice as long and `0` jumps at once. It covers everything the simulation smooths and
changes only what this machine shows, so each player can have their own.

```csharp
public partial class SmoothingOption : Node
{
    // The value_changed signal of a slider in your options menu calls this
    public void Set(double value) => Session.CorrectionSmoothing = (float)value;
}
```

The value it starts with is **Project Settings > Cheetah > Correction Smoothing**.

## Reacting when a field changes

To run code when a simulated field changes, bind a field-change handler instead of polling the previous value. It runs in the match, or on this machine when it hears the change.

```csharp
public partial class Forge : SimulatedIdentity
{
    public float Heat;
    public int Transitions;
    [Export] public AudioStreamPlayer3D OverheatSound;

    [OnChanged(nameof(Heat))]
    void OnHeatChanged(float oldHeat, float newHeat)
    {
        if (newHeat > oldHeat) Transitions++;
    }

    [OnChanged(nameof(Heat)), Local, Verified]
    void OnHeatVerified(float oldHeat, float newHeat)
    {
        if (newHeat >= 100f && oldHeat < 100f) OverheatSound.Play();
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
public partial class Convoy : SimulatedIdentity
{
    public static int Scrap;          // the match's: every machine has the same
    [Local] public static int Shown;  // this machine's own

    [OnChanged(nameof(Scrap))]
    static void ScrapMatch(int now)
    {
        if (now >= 10) Scrap = 0;
    }

    [OnChanged(nameof(Scrap)), Local]
    static void ScrapHere(int now) => Shown = now;
}
```

- The method is static exactly where the field is: a mix is an error that says which to change (PCS0555).
- **An instance `[OnChanged, Local]` method is this machine's C#**, on the object that shows the entity: it reaches
  Godot's nodes or plain C# (an `AnimationPlayer`, an `AudioStreamPlayer3D`, a `Control`, a plain script).
- **A static `[OnChanged, Local]` method has no object**, so it is compiled with the simulation's code and reaches none
  of them (PCS0510). It changes `[Local]` static fields, as above. For a sound, a HUD or a log, read the static field in
  a `[View]` method (or unmarked `_Process`).

## A line left in the match

In the match's code, a line that reaches Godot's nodes or plain C# (an `AnimationPlayer`, an `AudioStreamPlayer3D`, a `Control`, a plain script) is refused at its line.

The error (PCS0548) says where it goes:

```csharp
[On<Damage>] void Hurt(Damage d)
{
    Hp -= d.Amount;
    Animator.Play("hit");   // error (PCS0548): wrap it where it is, View(() => Animator.Play("hit"));
}                           // or write it in an [On<Damage>, Local] method, or in a [View] / _Process
```

## A View with a name

A method marked `[ViewCall]` is a View you call: where the match's code calls it, the call is a `View(() => ...)` around that
call. Write it for an effect several places start, or one with more than a line to it.

- Its body is this machine's, as a View's lambda is: it reaches Godot's nodes or plain C# (an `AnimationPlayer`, an `AudioStreamPlayer3D`, a `Control`, a plain script) and changes nothing of the match.
- Its arguments are worked out in the match, at the call, and handed to it: numbers, bools, text, enums and vectors.
  A parameter's default is sent where the call leaves it out.
- Called on another class that derives from `SimulatedIdentity` (or one of the simulated Godot body base classes)'s object, it runs on that object, on each machine that shows it.
- A static one needs no object: call it from any of the match's code.
- `[ViewCall, Verified]` waits until the server has confirmed the tick, at every call.
- Called from this machine's own code (a `[View]` method (or unmarked `_Process`), a method marked `[On<T>, Local]`, a View's lambda), it is a plain call.
- It returns nothing.

Its class is `partial`, and a class of static ones `static partial`. A class that derives from `SimulatedIdentity` (or one of the simulated Godot body base classes)'s object isn't an argument
it takes: call the method on that object (`rival.Cheer(0.5f)`), or pass the values of it the method needs.

```csharp
public struct Damage : IEvent
{
    public int Amount;
}

public partial class Knight : SimulatedIdentity
{
    public int Hp = 10;
    public string Title = "Knight";
    public Knight Rival;
    [Export] public AnimationPlayer Animator;
    [Export] public AudioStreamPlayer3D CheerSound;
    [Export] public DeathScreen DeathScreen;

    [ViewCall] void PlayHit(int amount) => Animator.Play(amount > 3 ? "stagger" : "hit");
    [ViewCall] public void Cheer(float loud) => CheerSound.Play(loud);
    [ViewCall, Verified] void PlayDeath() => DeathScreen.Open();      // once the server confirmed the tick

    [On<Damage>] void Hurt(Damage d)                                  // the match
    {
        Hp -= d.Amount;
        PlayHit(d.Amount);                          // a View: this knight's node, on each machine
        if (Rival != null) Rival.Cheer(0.5f);       // ...the other knight's node
        Scoreboard.Flash(Title, Hp);                // ...no node
        if (Hp <= 0) PlayDeath();
    }
}

public static partial class Scoreboard
{
    [ViewCall] public static void Flash(string who, int hp) => GD.Print(who, " at ", hp);
}
```

## Static views

A static view runs once per matching entity each frame. All its component parameters come from the same
entity. If one is missing, the view skips that entity. The class containing the method adds no filter.
Keep simulation changes in ticks, commands or simulated events.

`[View] static void DisplayCrate(Crate crate)` receives each shown crate. Use the script class that extends
`SimulatedRigidBody3D` to read the body. A plain static view takes simulated nodes or `Entity`.
To read an `IComponent` struct a crate may have, ask the crate: `if (crate.TryGetComponent(out Loot loot))`.

## What a View is handed

What the lambda reads of the match is handed to it: numbers, bools, enums, vectors, rotations and colors, and an
entity. A line inside the lambda that changes the match is an error; one that calls the match's code says to work its
value out on the line before.

Text and a `char` are handed too, as the line had them.

## Native views and parallel `[Local]` loops (`[View, Native]`)

A plain `[View]` method runs in C# on the main thread. Mark a static view `[View, Native]` to compile it into the native frame loop, where it reads the match and updates `[Local]` fields on threads with zero per-entity C# overhead:

```csharp
[View, Native]
static void Fade(Query<FighterRow> fighters)
{
    foreach (ref var f in fighters.Parallel())
        f.Fighter.Flash = Mathf.Max(0, f.Fighter.Flash - 0.1f);

    Parallel.ForEach(fighters, (ref FighterRow f) =>
    {
        f.Fighter.Flash = Mathf.Max(0, f.Fighter.Flash - 0.1f);
    });
}
```

In `[Simulate]`, `Query<TRow>` rows are read-only. Per-entity `[Simulate]` methods (or static methods taking `ref TComponent`) already run in parallel across entities automatically.

## What a view doesn't do

A view shows; it doesn't move, switch off or make what the match holds.

This machine's code that moves a simulated object, turns one off or makes one is an error: move or turn a child that
only shows (a model with nothing simulated on it), or do it in the match's code.
