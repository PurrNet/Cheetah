<!-- Written by the framework's docs tool from its shared page scripts.md: edit that page and write it again, not this file. -->

# Simulated scripts

A script is part of the match when it is a class that derives from `SimulatedIdentity`. Every machine runs the match's code the same way, on
the same ticks, with the same values: it is predicted, rolled back and checked every tick. Every other script (a HUD,
a camera, a sound) stays a plain script and runs on this machine alone.

```csharp
public class Enemy : SimulatedIdentity                   // in place of MonoBehaviour, on a prefab or a scene's object
{
    public int hp = 3;                                   // the match's: the same on every machine
    public float speed = 2;                              // the match's, set in the Inspector
    public Enemy leader;                                 // another simulated object
    public static float rage = 1;                        // the match's, one for the whole match
    [Local] public float flash;                          // this machine's
    public Animator animator;                            // one of Unity's objects: this machine's

    [On<Events.Spawned>]                                 // once it, and what was made with it, is made
    void Ready()
    {
        if (leader != null) speed = leader.speed;
    }

    [Simulate]                                           // every tick, on every machine
    void Move() => transform.localPosition += transform.localRotation * Vector3.forward * speed * rage * Match.deltaTime;

    void Update() => flash = Mathf.Max(0, flash - Time.deltaTime);   // Unity's, every frame, this machine
}
```

## Which class to extend

Derive from `SimulatedIdentity` in place of `MonoBehaviour`, and put the script on a prefab or an object of a scene as
usual. Your colliders are the match's as you made them; a body the match moves is a `PurrRigidbody` (2D:
`PurrRigidbody2D`) beside your script, in place of Unity's `Rigidbody` (see [Physics](physics.md),
[2D physics](physics2d.md)).

### When C# reports an ambiguous name (CS0104)

In a test, editor script or HUD, put aliases above the class for the names you use. For example, to read
a log with `System.IO` and regular expressions while finding players, use these imports.

```csharp
using PurrNet.Cheetah;
using Directory = System.IO.Directory;
using File = System.IO.File;
using Path = System.IO.Path;
using Math = System.Math;
using Match = PurrNet.Cheetah.Match;
using Regex = System.Text.RegularExpressions.Regex;
```

The `Math` alias selects `System.Math` in this plain script when both `System` and `PurrNet.Cheetah` are imported.
Spell out `PurrNet.Cheetah.Math` if you mean the match's type.

`Match.FindAll<Player>()` finds the match's players. Use `var hit = Regex.Match(line, pattern);` for a regex result
or spell its type `System.Text.RegularExpressions.Match`. The same approach works for
`using Button = UnityEngine.UI.Button;` and `using Scene = UnityEngine.SceneManagement.Scene;`.

## The match's and this machine's

- **The match's fields** are sent, rolled back and checked every tick, and are the same on every machine. Only the
  match's code changes them.
- **Statics** of a class that derives from `SimulatedIdentity` are the match's too: one value for the whole match, which starts again at its
  first value when a match starts.
- **A `[Local]` field** is this machine's: never sent, rolled back or checked. This machine's code reads and writes it.
- **This machine's code reads the match.** A plain script, the page or a `[View]` method reads a simulated object's
  fields as this frame shows them, and changes nothing of the match: to change it, send a [command](commands.md). A
  floating-point field is read blended between the last tick and this one, as a moving object is shown gliding, so a
  timer going from 0.1 back to 60 reads the values between for a frame. What must show exactly goes in an integer
  field (whole seconds left), which isn't blended.

- **A field of one of Unity's objects** (an `Animator`, a `Material`, an `AudioSource`, a `ParticleSystem`) is this
  machine's: the match never holds it. A field of a simulated script's type, a `GameObject` or a `Transform` set in the
  Inspector is the match's: it names that object.
- **A static only plain C# uses** stays plain C#'s, this machine's own.
- A plain script that writes a match field is refused (PCS0506): make the write a `[Command]`, or the field `[Local]`.
  One that calls a `[Simulate]`, `[On<T>]` or `[View]` method is refused (PCS0507): call a `[Command]`.
- `isOwner` is this machine's answer, read in a `[View]`, an `[On<T>, Local]` and plain C#, and refused in the match's
  code (PCS0587): compare `owner` with a player there (see [Spawning](spawning.md)).

## Every tick

A `[Simulate]` method runs every tick, on every machine, for every object of its class. Name it as you like. Within a
class, methods run in the order they're written; say otherwise where it matters:

```csharp
public class Wolf : SimulatedIdentity
{
    public float hunger;

    [Simulate] void Move() => hunger += Match.deltaTime;
    [Simulate, After(nameof(Move))] void Bite() { }      // after another method of this class
    [Simulate, After<Enemy>] void Chase() { }            // after Enemy's methods
    [Simulate, Before(Stages.Tick)] void Prep() { }      // before every other tick method
    [Simulate, After(Stages.Tick)] void Clamp() { }      // after every other tick method
    [Simulate, After(Stages.Physics)] void Land() { }    // after the physics step
    [Simulate, After(Stages.Animation)] void Aim() { }   // after the animator step, before the physics
}
```

A tick that changes a body or queries physics runs before the physics step. A tick that sets its animator runs
before the animator step. One that only reads its animator, or [where a bone is](animator.md#where-a-bone-is), runs after
it. One that [moves a bone](animator.md#move-a-bone) runs after it too, and before the physics step.
Ordering ticks against each other
keeps those defaults unless the order puts a tick on the other side of a step. One set to
run after every other tick runs after those that follow the physics step too. If it changes a body, it still
runs before that step, and skips the ticks after it.

A simulated method can write another live simulated object's match fields through a reference.
For example, a crane can set `tool.Holder = this` and increment `tool.Grabs`. The compiler accounts
for those writes when it schedules work, so changing the worker count gives the same result.
If two cranes can reach one tool, check that it is still free before claiming it. If a particular crane
should win, encode that rule in the game. `After<Crane>` orders methods across classes, without choosing
which instance of a class goes first.

The match's clock (its tick, the tick's length, pausing) is on `Match`: see
[The match clock, pausing and slow motion](time-scale.md).

## When it is made, and destroyed

Two events start an object. The first comes as it is made; the second once everything made with it (the scene's
objects, a prefab's parts) has had its first, so another object it names is ready. Then the object ticks until it is
destroyed.

| Moment | Mark |
|---|---|
| As it is made | `[On<Events.EarlySpawned>]` |
| Everything made with it is ready | `[On<Events.Spawned>]` |
| Destroyed | `[On<Events.Destroyed>]` |

Unity's `Awake`, `Start`, `OnEnable`, `Update`, `OnDisable` and `OnDestroy` stay Unity's: unmarked, they are plain C#
on this machine, which read the match and change nothing of it. Marking one of them for the match is refused
(PCS0584), with the name to write instead, and your IDE's fix writes it:

```csharp
[Simulate] void Update() { }                    // error: write [Simulate] void OnTick()
[On<Events.EarlySpawned>] void Awake() { }      // error: write [On<Events.EarlySpawned>] void OnEarlySpawned()
[On<Events.Spawned>] void Start() { }           // error: write [On<Events.Spawned>] void OnSpawned()
```

A simulated script has no constructor (PCS0503): set starting values on the fields, or in an `[On<Events.EarlySpawned>]`
method. Objects turned off and on have `Events.Enabled` and `Events.Disabled` (see [Turning objects off](active.md)).

## Methods with no mark

A method with no mark is a helper: it runs where it's called. What it does says who may call it:

| The helper | Who may call it |
|---|---|
| changes nothing and shows nothing: maths, a question about the match | both the match's code and this machine's |
| changes the match | the match's code |
| uses what only this machine has: the engine's objects, a label, a sound | this machine's code. It may read the match |

A helper that nothing calls yet is fine, whichever it is. It can call another object's methods through a reference (see
[Spawning](spawning.md)).

An error is where the two sides meet: at the call that crosses, or at the line that shows something in a helper that also
changes the match.

```csharp
void Refill() => gold = 100;                     // changes the match
void Flash() => animator.SetTrigger("Flash");    // uses Unity's objects

[Simulate] void OnTick()
{
    Refill();
    Flash();                 // PCS0548: write View(() => Flash());
}

void OnMouseDown() => Refill();     // PCS0506: this runs only on this machine. Send a command
void OnDestroy() => coins.Clear();  // PCS0506: Unity calls OnDestroy on this machine

void Buy()
{
    gold -= 5;
    animator.SetTrigger("Buy");     // PCS0548: Buy does both. Write View(() => animator.SetTrigger("Buy"));
}
```

To change the match from this machine's code, send a [command](commands.md). What an object
does as it goes belongs in the method that hears it destroyed ([When it is made, and destroyed](#when-it-is-made-and-destroyed)).

A helper can sit inside the method that uses it. It may use the class's fields and change the method's locals:

```csharp
public class Purse : SimulatedIdentity
{
    public int gold = 10, spent;

    [Simulate]
    void Shop()
    {
        int left = 5;
        void Buy(int price)
        {
            if (left < price || gold < price) return;
            left -= price;
            gold -= price;
            spent += price;
        }
        Buy(3);
        Buy(2);
    }
}
```

## The types a field may have

- Numbers (`int`, `float`, ...), `bool`, `string` (see [Text](text.md)) and enums, `[Flags]` ones too.
- `Vector2`, `Vector3`, `Vector4`, `Quaternion`, `Color` and Unity's other values, with their usual methods, as
  `Mathf`'s functions.
- `PlayerID`, a player of the match (see [Spawning](spawning.md)). Add `using PurrNet;` even in a standalone Unity project.
- Another simulated object: a field of a simulated script's type, `SimulatedIdentity` for one of any script, a
  `GameObject`, a `Transform`, or its
  `PurrRigidbody`, `PurrRigidbody2D` or `PurrWheelCollider`; a prefab (see
  [Spawning](spawning.md)); a `ScriptableObject` asset (see [Read-only data assets](scriptable-objects.md)).
- `List<T>`, arrays, `Dictionary<K, V>`, `HashSet<T>`, `Queue<T>` and `Stack<T>` of those (see
  [Collections](collections.md)), and LINQ over them ([LINQ](linq.md)).
- Your own structs and plain classes, kept as values, with their methods (see
  [Logic that several scripts share](modules.md)).
  A struct's operators such as `+`, `*`, `<` and `==` work. A conversion, an indexer, `++` and `operator true` of your
  own are refused (PCS0154): write a method for each, `Fixed.FromInt(3)`.
- `Action` and `Func` (see [Events](events.md)).

A HUD, or any other plain C#, reads them as the match has them now. The one thing it can't see is which method an
`Action` in a struct or a class holds: see [Reading a collection from a HUD](collections.md#reading-a-collection-from-a-hud).

Math is the match's own, bit for bit the same on every machine. Random numbers are the match's too: see
[Random numbers](random.md).

A simulated class can extend another (see [Inheritance](inheritance.md)), and the match's code can wait, in the
match's time, which stops while the match is paused (see [Coroutines](coroutines.md)).

## Code over many objects

A static `[Simulate]` method that takes several simulated classes runs once for each object that has them all. Use it in
place of looking up another script of the same object.

```csharp
public class Guard : SimulatedIdentity
{
    public float speed = 3;

    [Simulate, Before(Stages.Physics)]
    static void Recover(Guard guard, Stunnable stunnable)   // each object with both
    {
        stunnable.secondsLeft = Mathf.Max(0, stunnable.secondsLeft - Match.deltaTime);
    }
}
```

## Data with no object

An entity needs no object. A struct of fields, a component, made with `Match.Spawn` has no GameObject: a game of
thousands of bullets pays for none. Static tick methods run over the entities that have the components they take, and
plain code reads them each frame to draw them its own way.

```csharp
public struct Bullet : IComponent
{
    public Vector3 position;
    public Vector3 velocity;
}

public class Gun : SimulatedIdentity
{
    [Command, WithOwnership]
    public void Fire() => Match.Spawn(new Bullet { position = transform.localPosition, velocity = transform.forward * 20 });

    [Simulate]
    static void Fly(ref Bullet bullet) => bullet.position += bullet.velocity * Match.deltaTime;   // each bullet
}
```

### Reading a batch in a view

One view can draw every bullet. Ask for the component each frame to get the same blended values a view would
see. Copy a field into your own buffer for an instanced mesh, or read the batch once to build your own instance
data. Rows can move when entities spawn or disappear. Use the returned count for this frame.

For a position buffer, use `bullets.CopyTo(positions, b => b.position)`. For whole components use
`bullets.CopyTo(buffer)`. Both accept arrays and spans, including `nativeArray.AsSpan()`. Give the destination
room for `bullets.Count` elements. The following view converts each row directly into a matrix, then draws
in groups small enough for Unity's default instancing settings.

```csharp
public class BulletDrawer : MonoBehaviour
{
    public Mesh mesh;
    public Material material;
    Matrix4x4[] at = new Matrix4x4[512];

    void LateUpdate()
    {
        var bullets = Match.FindAll<Bullet>();
        if (at.Length < bullets.Count) System.Array.Resize(ref at, bullets.Count * 2);
        int count = bullets.CopyTo(at, b => Matrix4x4.Translate(b.position));
        for (int start = 0; start < count; start += 511)
            Graphics.RenderMeshInstanced(new RenderParams(material), mesh, 0, at, Mathf.Min(511, count - start), start);
    }
}
```

For several fields or a custom layout, read the rows inside one callback. A matching unmanaged struct reads
directly from the frame. Finish before returning. Request any other component batches before entering the callback.

```csharp
bullets.Read(rows =>
{
    int i = 0;
    foreach (ref readonly var b in rows)
        at[i++] = Matrix4x4.Translate(b.position);
});
```

## What a simulated script can't be

Each is refused at its line, with what to write instead:

- **A constructor** (PCS0503): set starting values on the fields, or in `[On<Events.EarlySpawned>]`.
- **A generic class** (PCS0500): write a class for each type, and put what they share in a base class (see
  [Inheritance](inheritance.md)).
- **Two script classes in one file** (PCS0526): Unity saves one script class a file, so move each to its own file,
  named after it.

A line the match can't run is refused before Play, at its line, with what to write instead.
