<!-- Written by the framework's docs tool from its shared page scripts.md: edit that page and write it again, not this file. -->

# Simulated scripts

A script is part of the match when it is a class that derives from `SimulatedIdentity` (or one of the simulated Godot body base classes). Every machine runs the match's code the same way, on
the same ticks, with the same values: it is predicted, rolled back and checked every tick. Every other script (a HUD,
a camera, a sound) stays a plain script and runs on this machine alone.

```csharp
public partial class Enemy : SimulatedIdentity           // in place of Node3D
{
    public int Hp = 3;                                   // the match's: the same on every machine
    [Export] public float Speed = 2f;                    // the match's, set in the Inspector
    public Enemy Leader;                                 // another simulated node
    public static float Rage = 1f;                       // the match's, one for the whole match
    [Local] public float Flash;                          // this machine's
    [Export] public AnimationPlayer Animator;            // one of Godot's nodes: this machine's

    [On<Events.Spawned>]                                 // once it, and what was made with it, is made
    void Placed()
    {
        if (Leader != null) Speed = Leader.Speed;
    }

    [Simulate]                                           // every tick, on every machine
    void Move() => Position -= Basis.Z * Speed * Rage * Match.DeltaTime;

    public override void _Process(double delta)          // Godot's, every frame, this machine
    {
        Flash = Mathf.Max(Flash - (float)delta, 0f);
    }
}
```

## Which class to extend

| Extend | In place of | For |
|---|---|---|
| `SimulatedIdentity` | `Node3D` | Anything in 3D without physics |
| `SimulatedIdentity2D` | `Node2D` | Anything in 2D without physics, and 2D managers |
| `SimulatedRigidBody3D`, `SimulatedRigidBody2D` | `RigidBody3D`, `RigidBody2D` | A body that falls and collides |
| `SimulatedCharacterBody3D`, `SimulatedCharacterBody2D` | `CharacterBody3D`, `CharacterBody2D` | A character moved by its velocity and the slide (see [Physics](physics.md)) |
| `SimulatedAnimatableBody3D`, `SimulatedAnimatableBody2D` | `AnimatableBody3D`, `AnimatableBody2D` | A moving platform or door |
| `SimulatedVehicleBody3D` | `VehicleBody3D` | A car on wheels (see [Cars](cars.md)) |
| `SimulatedArea3D`, `SimulatedArea2D` | `Area3D`, `Area2D` | A zone that notices who enters and leaves |
| `SimulatedComponent` | `Node` | A child that adds data to the simulated node above it |

Walls and floors need no script: plain `StaticBody3D`, `StaticBody2D` and `TileMapLayer` nodes of your main scene are
in the match by themselves. A game is 3D or 2D: its simulated bodies are all of one kind.

Extend the class of the node the script is on. `SimulatedIdentity` on a `RigidBody3D` has no place of its own to move,
because the body has it: the build says so, and which class to extend.

## The match's and this machine's

- **The match's fields** are sent, rolled back and checked every tick, and are the same on every machine. Only the
  match's code changes them.
- **Statics** of a class that derives from `SimulatedIdentity` (or one of the simulated Godot body base classes) are the match's too: one value for the whole match, which starts again at its
  first value when a match starts.
- **A `[Local]` field** is this machine's: never sent, rolled back or checked. This machine's code reads and writes it.
- **This machine's code reads the match.** A plain script, the page or a `[View]` method (or unmarked `_Process`) reads a simulated object's
  fields as this frame shows them, and changes nothing of the match: to change it, send a [command](commands.md). A
  floating-point field is read blended between the last tick and this one, as a moving object is shown gliding, so a
  timer going from 0.1 back to 60 reads the values between for a frame. What must show exactly goes in an integer
  field (whole seconds left), which isn't blended.

- **A field of one of Godot's nodes** that isn't simulated (an `AnimationPlayer`, a `Label3D`, a `Control`) is this
  machine's: the match never holds it. A field of a simulated script's type (`[Export] public Door Other;`, `Door[]`),
  of a physics body's (`RigidBody3D`) or of a [car](cars.md)'s wheel's (`VehicleWheel3D[]`) is the match's: it names that
  node.
- **A `Marker3D` or a `Node3D` needs no script** (`[Export] public Marker3D Muzzle;`, then `Muzzle.GlobalPosition`): where
  simulated code reads the field, the node it's set to comes into the match for its place. It goes with the simulated node
  or body it's under, and one that code moves is shown there. For another kind of node, such as a `MeshInstance3D`, make
  the field a `Node3D`. One on a bone goes with the animation where the match plays it, by a `PurrAnimator`
  ([Where a bone is](animator.md#where-a-bone-is)). What any other `AnimationPlayer` moves can't be such a node, and the
  build says so (PGD0106).
- `IsOwner` is this machine's answer, refused in the match's code (PCS0587): compare `OwnerId` with a player there.

### Wiring a node in a text scene

Dragging a node into an exported node field in the Inspector writes two things to `.tscn`.
If you write the scene by hand, list the field name in the referring node's header as well as
setting its path. For example, a bell with a field named `tower` can refer to its sibling `Tower`.

```
[node name="Bell" type="Node3D" parent="." node_paths=PackedStringArray("tower")]
script = ExtResource("1")
tower = NodePath("../Tower")
```

Use the field's exact spelling in both places. If the exported property is `Tower`, capitalize
both occurrences of `tower`. Without the header entry, Godot can leave the field null even when
the target exists. A field that stores a `NodePath` value itself needs only the path.

## What every simulated node has

The simulated classes give your script these, so your own fields and functions need other names (Godot refuses a
second `alive`, say):

In a GDScript view or test, `player.get("IsOwner")` reads the C# boolean. `OwnerId` is a C# `PlayerID`
struct that Godot cannot pass as a Variant, so `player.get("OwnerId")` returns `null` even for an owned player.
To expose the number to GDScript, add these members to your C# player. After the view runs,
read `player.get("Seat")`. Godot integers are signed, so the cast preserves all 64 bits.

```csharp
[Local] public long Seat;

[View]
void ShowSeat() => Seat = unchecked((long)OwnerId.Id);
```

In an `[On<T>, Local]` handler or a `View(() => ...)` lambda, read `OwnerId.Id` directly.
An ordinary helper on the simulated player can be checked as simulated code (PCS0586).
In simulation, compare `PlayerID` values directly.

Setting a simulated node's `Position` from a plain Godot script changes only the displayed node.
The next view update can overwrite it. Send a [command](commands.md) for a player's edit and
change the position in the handler. For a turn about the Y axis in a simulated method, use
`Rotation += new Vector3(0f, TurnSpeed * Match.DeltaTime, 0f);` with a speed in radians per
second. The simulated method cannot call Godot's `RotateY()`.

| Name | What it is |
|---|---|
| `OwnerId` | The player who owns the node, `default` for nobody ([Owners](spawning.md#owners)) |
| `IsOwner` | Whether this machine's player owns it. For plain code and views |
| `Alive` | Whether the node is still in the match |
| `Entity` | Which of the match's entities the node shows |
| `GiveOwnership(player)`, `RemoveOwnership()` | Change the owner, in simulated code |
| `Send(value)` | Sends an event to this node ([Events](events.md)) |

## Every tick

A `[Simulate]` method runs every tick, on every machine, for every object of its class. Name it as you like. Within a
class, methods run in the order they're written; say otherwise where it matters:

```csharp
public partial class Wolf : SimulatedIdentity
{
    public float Hunger;

    [Simulate] void Move() => Hunger += Match.DeltaTime;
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

Godot's `_Ready`, `_Process` and `_PhysicsProcess` stay Godot's: this machine's code, which reads the match and changes
nothing of it. Marking one of them `[Simulate]` or `[On<T>]` is refused (PGC0001): give the method a name of its own.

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
void Refill() => gold = 100;              // changes the match
void Flash() => animation.Play("Flash");  // uses Godot's objects

[Simulate] void OnTick()
{
    Refill();
    Flash();                 // PCS0548: write View(() => Flash());
}

public override void _Process(double delta) => Refill();  // PCS0506: this runs only on this machine
public override void _ExitTree() => coins.Clear();        // PCS0506

void Buy()
{
    gold -= 5;
    animation.Play("Buy");   // PCS0548: Buy does both. Write View(() => animation.Play("Buy"));
}
```

To change the match from this machine's code, send a [command](commands.md). What an object
does as it goes belongs in the method that hears it destroyed ([When it is made, and destroyed](#when-it-is-made-and-destroyed)).

A helper can sit inside the method that uses it. It may use the class's fields and change the method's locals:

```csharp
public partial class Purse : SimulatedIdentity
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

- Numbers (`int`, `float`, ...), `bool`, `string` and enums.
- Godot's `Vector2`, `Vector3`, `Vector4`, `Vector2I`, `Vector3I`, `Quaternion`, `Color` and `Rect2`, with
  their usual methods, as `Mathf`'s functions.
  In a simulated method you can read an axis such as `Basis.Z`, and turn a direction as the node is with
  `Transform.Basis * direction`. `Quaternion * direction` turns it without the node's scale. A whole `Basis`
  or `Transform` can't be kept in a variable (PCS0510): keep `Quaternion` and `Position`.
- `PlayerID` (see [Spawning](spawning.md)), and another simulated node, `SimulatedIdentity` for one of any script.
- A `Resource` class of yours (see [Read-only data assets](scriptable-objects.md)).
- `List<T>`, arrays, `Dictionary<K, V>` and `HashSet<T>` of those (see [Collections](collections.md)), and LINQ over
  them ([LINQ](linq.md)).
- Your own structs, kept as values, with their methods (see [Logic that several scripts share](modules.md)).
  A struct's operators such as `+`, `*`, `<` and `==` work. A conversion, an indexer, `++` and `operator true` of your
  own are refused (PCS0154): write a method for each, `Fixed.FromInt(3)`.
- `Action` and `Func`, which hold a method or a lambda of a simulated script (see
  [Generic ones, and callbacks](modules.md#generic-ones-and-callbacks)).

Math is the match's own, bit for bit the same on every machine. Random numbers are the match's too: see
[Random numbers](random.md).

A simulated class can extend another (see [Inheritance](inheritance.md)), and the match's code can wait, in the
match's time, which stops while the match is paused (see [Coroutines](coroutines.md)).

## Code over many objects

A static `[Simulate]` method that takes several simulated classes runs once for each object that has them all. Use it in
place of looking up another script of the same object.

```csharp
public partial class Guard : SimulatedIdentity
{
    public float Speed = 3f;

    [Simulate, Before(Stages.Physics)]
    static void Recover(Guard guard, Stunnable stunnable)   // each node with both
    {
        stunnable.SecondsLeft = Mathf.Max(stunnable.SecondsLeft - Match.DeltaTime, 0f);
    }
}
```

## Data with no object

An entity needs no object. A struct of fields, a component, made with `Match.Spawn` has no node: a game of
thousands of bullets pays for none. Static tick methods run over the entities that have the components they take, and
plain code reads them each frame to draw them its own way.

```csharp
public struct Bullet : IComponent
{
    public Vector3 Position;
    public Vector3 Velocity;
}

public partial class Gun : SimulatedIdentity
{
    [Command, WithOwnership]
    public void Fire() => Match.Spawn(new Bullet { Position = Position, Velocity = -Basis.Z * 20f });

    [Simulate]
    static void Fly(ref Bullet bullet) => bullet.Position += bullet.Velocity * Match.DeltaTime;   // each bullet
}
```

### Reading a batch in a view

One view can draw every bullet. Ask for the component each frame to get the same blended values a view would
see. Copy a field into your own buffer for an instanced mesh, or read the batch once to build your own instance
data. Rows can move when entities spawn or disappear. Use the returned count for this frame.

For a sequential component with numeric or vector fields, `Match.FindAll<Bullet>()` copies just its rows
across the Godot boundary. Reuse that result within the frame. `Read` sees the same snapshot as `CopyTo`.
Keep enough space for `Count` elements in your destination.

```csharp
public partial class BulletView : Node
{
    Vector3[] positions = new Vector3[512];

    public int Fill()
    {
        var bullets = Match.FindAll<Bullet>();
        if (positions.Length < bullets.Count) System.Array.Resize(ref positions, bullets.Count * 2);
        return bullets.CopyTo(positions, b => b.Position);
    }
}
```

A game can be all data: no simulated node in the main scene, its first scene named in code, and its systems static.
Plain nodes draw it from the frames `/root/Purr` shows:

```csharp
[assembly: Settings(startScene = typeof(MainScene), title = "MyArena", tickRate = 60, maxPlayers = 4)]

public struct MainScene : IScene { }

public struct PlayerState : IComponent
{
    public Vector3 Position;
    public int Health;
}

[With(typeof(PlayerState))]                             // only a player's entity, whose state isn't read
public struct PlayerRow : IRow
{
    public Entity entity;                               // a row's entity field is named `entity`
    public Owner Owner;
}

public static class ArenaSystems
{
    [On<Events.PlayerJoined>]
    public static void OnJoined(Events.PlayerJoined e, Query<PlayerRow> players)
    {
        foreach (var row in players)
            if (row.Owner.player == e.Player) return;   // they came back, and still have theirs
        Match.Spawn(new PlayerState { Health = 3 }, new Owner { player = e.Player });
    }

    [On<Events.PlayerLeft>]
    public static void OnLeft(Events.PlayerLeft e, Query<PlayerRow> players)
    {
        foreach (var row in players)
            if (row.Owner.player == e.Player) row.entity.Destroy();
    }

    [Simulate]
    public static void Move(ref PlayerState p, in Owner owner, Devices devices)
    {
        if (devices.keyboard.d.pressed) p.Position += Vector3.Right * 8f * Match.DeltaTime;
        if (devices.keyboard.a.pressed) p.Position += Vector3.Left * 8f * Match.DeltaTime;
    }
}
```

`frame_shown` hands each frame's entities, their components by name, and its events, whose `flags` say shown (`& 1`,
for effects at once) and verified by the server (`& 2`):

```csharp
public partial class ArenaView : Node3D
{
    public override void _Ready() =>
        GetNode("/root/Purr").Connect("frame_shown", Callable.From<GodotObject>(OnFrameShown));

    void OnFrameShown(GodotObject packet)
    {
        foreach (var item in packet.Get("entities").AsGodotArray())
        {
            var components = item.AsGodotDictionary()["components"].AsGodotDictionary();
            if (!components.ContainsKey("PlayerState")) continue;
            var player = components["PlayerState"].AsGodotDictionary();
            var at = player["Position"].AsVector3();
            // place this player's model at `at`
        }
    }
}
```

A line the match can't run is refused before Play, at its line, with what to write instead.
